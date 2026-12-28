#pragma once
// Circuit solver for swept filters.
//
// core/Circuit.h solves any netlist, but it inverts the whole circuit again when a
// resistance moves, has no transconductance amplifier, and cannot be copied on the
// audio thread. A wah moves a resistance all the time. Here the circuit is reduced
// once, off the audio thread, to
//
//     r = Mx x + m0 + Mu u + Mi i + Mj j        x: capacitor and coil memories
//                                               u: inputs    i: device currents
//                                               j: currents of the movable resistors
//
// with one row r for every branch, device port, movable resistor and output. A
// movable resistor only adds j = dG v on top of its nominal value, so turning any
// number of them costs a solve of that small size instead of the full matrix:
//
//     j = dG (I - Mjj dG)^-1 (Mjx x + ...)
//
// Integration is by the trapezoidal rule, devices are solved by Newton's method.
// Netlist describes, Network computes. A Network holds nothing but plain numbers in
// vectors whose size is fixed by prepare(), so copying one onto another of the same
// circuit does not allocate.

#include "FilterDsp.h"

namespace mr::filter
{
struct Transistor { double is = 1.0e-14, bf = 200.0, br = 2.0; };   // NPN, Ebers-Moll
struct Junction   { double is = 2.52e-9, n = 1.752; };              // small-signal silicon diode

struct SolveStats
{
    long long samples = 0, iterations = 0;
    long long failures = 0;                 // samples that ran out of iterations
    int worst = 0, notFinite = 0;           // most iterations; times the state had to be restored
};

class Netlist
{
public:
    // "0" is ground. Any other name makes a node the first time it is used.
    void R (const char* a, const char* b, double ohms)    { fixed_.push_back ({ node (a), node (b), 1.0 / ohms }); }
    void C (const char* a, const char* b, double farads)  { stores_.push_back ({ node (a), node (b), farads, false }); }
    void L (const char* a, const char* b, double henries) { stores_.push_back ({ node (a), node (b), henries, true }); }
    void supply (const char* a, double volts)             { sources_.push_back ({ node (a), volts, -1 }); }
    int  input  (const char* a)                           { sources_.push_back ({ node (a), 0.0, inputs_ }); return inputs_++; }
    int  output (const char* a, const char* b = "0")      { outputs_.push_back ({ node (a), node (b) }); return (int) outputs_.size() - 1; }

    // A resistance that may move while the circuit runs. `ohms` is where it starts;
    // choose a value from the middle of its range.
    int  movable (const char* a, const char* b, double ohms) { movable_.push_back ({ node (a), node (b), 1.0 / ohms }); return (int) movable_.size() - 1; }
    // Pot as two movable resistors, numbered k (low to wiper) and k + 1 (wiper to
    // high). Set it with Network::setPot().
    int  pot (const char* low, const char* wiper, const char* high, double ohms)
    {
        const int k = movable (low, wiper, 0.5 * ohms);
        movable (wiper, high, 0.5 * ohms);
        return k;
    }

    void npn (const char* c, const char* b, const char* e, const Transistor& t)
    {
        const int nc = node (c), nb = node (b), ne = node (e), first = (int) ports_.size();
        ports_.push_back ({ nb, ne, nb, ne }); ports_.push_back ({ nb, nc, nb, nc });
        devices_.push_back ({ Kind::npn, first, { t.is, t.is / t.bf, t.is / t.br } });
    }
    // Two diodes in opposite directions, solved as one port. For several in series
    // multiply n by their number.
    void diodePair (const char* a, const char* b, const Junction& forward, const Junction& backward)
    {
        const int na = node (a), nb = node (b);
        devices_.push_back ({ Kind::diodes, (int) ports_.size(), { forward.is, forward.n * kVt, backward.is, backward.n * kVt } });
        ports_.push_back ({ na, nb, na, nb });
    }
    // Transconductance amplifier: pushes bias * tanh ((plus - minus) / 2 Vt) into
    // `out`. The bias current is set with Network::setBias().
    int  ota (const char* plus, const char* minus, const char* out, double bias)
    {
        const int p = node (plus), m = node (minus), o = node (out);
        devices_.push_back ({ Kind::ota, (int) ports_.size(), { bias } });
        ports_.push_back ({ p, m, -1, o });
        return (int) devices_.size() - 1;
    }
    // Op-amp with unlimited gain and swing. With `minus` tied to `out`: an ideal follower.
    void opamp (const char* plus, const char* minus, const char* out) { amps_.push_back ({ node (plus), node (minus), node (out), 0.0 }); }
    // Op-amp with a gain of 20000, 100 ohm of output resistance and supply rails.
    void opampWithRails (const char* plus, const char* minus, const char* out, double low, double high)
    {
        const int p = node (plus), m = node (minus), o = node (out);
        const int inner = nodes_; ++nodes_; names_.push_back ("");
        amps_.push_back ({ p, m, inner, 1.0 / 2.0e4 });
        fixed_.push_back ({ inner, o, 1.0 / 100.0 });
        devices_.push_back ({ Kind::rails, (int) ports_.size(), { low, high } });
        ports_.push_back ({ o, -1, o, -1 });
    }

private:
    friend class Network;
    enum class Kind { npn, diodes, ota, rails };
    struct Conductor { int a, b; double g; };
    struct Store     { int a, b; double value; bool coil; };
    struct Source    { int a; double volts; int input; };
    struct Pair      { int a, b; };
    struct Amp       { int plus, minus, out; double inverseGain; };
    struct Port      { int sa, sb, ia, ib; };          // senses sa - sb, draws its current from ia to ib
    struct Device    { Kind kind; int port; double p[4]; };

    int node (const std::string& name)
    {
        if (name == "0") return -1;
        for (int i = 0; i < nodes_; ++i) if (names_[(size_t) i] == name) return i;
        names_.push_back (name);
        return nodes_++;
    }

    std::vector<std::string> names_;
    std::vector<Conductor> fixed_, movable_;
    std::vector<Store> stores_;
    std::vector<Source> sources_;
    std::vector<Pair> outputs_;
    std::vector<Amp> amps_;
    std::vector<Port> ports_;
    std::vector<Device> devices_;
    int nodes_ = 0, inputs_ = 0;
};

class Network
{
public:
    static constexpr int kMaxPorts = 8;

    // Reduces the circuit and finds its operating point. False when it has none, for
    // example because a node hangs in the air. Allocates.
    bool prepare (const Netlist& list, double sampleRate);

    // --- real time ----------------------------------------------------------------
    void reset() noexcept;                             // back to the operating point
    void setOhms (int movable, double ohms) noexcept
    {
        const double g = 1.0 / std::max (ohms, 0.1);
        if (g != g_[(size_t) movable]) { g_[(size_t) movable] = g; stale_ = true; }
    }
    // Fraction of the track between `low` and the wiper. One ohm stays at each end.
    void setPot (int pot, double ohms, double fraction) noexcept
    {
        setOhms (pot, ohms * fraction + 1.0);
        setOhms (pot + 1, ohms * (1.0 - fraction) + 1.0);
    }
    void setBias (int ota, double amps) noexcept
    {
        double& now = devices_[(size_t) ota].p[0];
        if (now != amps) { now = amps; changed_ = true; }
    }

    void process (const double* in) noexcept;
    double process (double in) noexcept          { process (&in); return y_[0]; }
    double out (int index) const noexcept        { return y_[(size_t) index]; }
    double rest (int output) const noexcept      { return yRest_[(size_t) output]; } // at the operating point
    bool ready() const noexcept                  { return ready_; }
    const SolveStats& stats() const noexcept     { return stats_; }

private:
    using Kind = Netlist::Kind;
    struct Partial { double own, cross; };             // di of this port by its own voltage and by its partner's

    double& m (int row, int col) noexcept        { return m_[(size_t) (col * rows_ + row)]; }
    bool   reduce (const Netlist&, bool atRest);
    void   assemble (bool branches) noexcept;          // m_ and the movable resistors to f_ and k_
    void   evaluate (const double* v, double* i, Partial* d) const noexcept;
    void   look() noexcept { changed_ = false; seen_ = v_; evaluate (v_.data(), iSeen_.data(), slope_.data()); i_ = iSeen_; }
    bool   solve (const double* p) noexcept;
    template <int N> bool newton (const double* p, int most) noexcept;
    template <int N> bool creep (const double* p, const std::array<double, kMaxPorts>& from) noexcept;
    template <int N> bool solveFor (const double* p) noexcept;
    double limited (int port, double next, double old) const noexcept;

    int nx_ = 0, nu_ = 0, nn_ = 0, ny_ = 0, nj_ = 0;   // memories, inputs, ports, outputs, movable resistors
    int rows_ = 0, cols_ = 0, stride_ = 0;
    // Rows of m_:  branches, ports, outputs, movable.   Columns: x, constant, u, i, j.
    std::vector<double> m_;                            // as reduced, column after column
    std::vector<double> f_;                            // with the movable resistors applied; next x, ports, outputs
    std::vector<double> gx_, sign_, g_, g0_, small_;
    std::vector<double> x_, xRest_, y_, yRest_, sum_;
    std::vector<Netlist::Device> devices_;
    std::array<double, kMaxPorts> v_ {}, vRest_ {}, i_ {};
    std::array<double, kMaxPorts> seen_ {}, iSeen_ {}; // where the devices were last looked at, and what they drew
    std::array<Partial, kMaxPorts> slope_ {};
    std::array<double, kMaxPorts * kMaxPorts> k_ {};   // port voltages by port currents, row after row
    std::array<int, kMaxPorts> partner_ {}, owner_ {};  // the transistor's other port; the port's device
    bool ready_ = false, stale_ = false;               // stale_: a resistor moved since f_ was assembled
    bool changed_ = false;                             // a device changed since it was last looked at
    SolveStats stats_;
};
} // namespace mr::filter
