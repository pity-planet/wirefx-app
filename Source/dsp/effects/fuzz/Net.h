#pragma once
// Circuit solver of the fuzz family. Same netlist vocabulary and device models as
// core/Circuit, with what these circuits need on top of it:
//
//   - a DC operating point for the current control positions at every reset(),
//     without allocating (starved and self-oscillating circuits move a lot);
//   - supplies, coils, capacitors and device leakage that change while running;
//   - an ideal transformer, and several inputs;
//   - junctions that are switched off cost nothing, and matrix columns are summed
//     with vector instructions, so that four transistors and four diodes run eight
//     times oversampled at the cost of a small circuit in the shared solver;
//   - steps in which a circuit snaps over are taken again in small parts.
//
// The linear part is reduced to   v = p + K i(v),   p = c + X x + U u
// and only the port voltages v are solved per sample.
//
// Building and prepare() allocate, nothing else does.

#include "../../core/Circuit.h"

#include <array>

namespace mr::fuzz
{
using circuit::BjtModel;
using circuit::DiodeModel;
using circuit::JfetModel;
using circuit::OpAmpModel;
using circuit::SlewOpAmpModel;
using circuit::Taper;

class Net
{
public:
    Net() = default;
    Net (const Net&) = default;
    // Between two copies of the same netlist this neither allocates nor copies names.
    Net& operator= (const Net&);

    // --- netlist: "0" is ground, other names create nodes ----------------------
    int  node (const std::string& name);

    void R (const char* a, const char* b, double ohms);
    int  variable (const char* a, const char* b, double ohms);
    // Position 1 puts the wiper at `high`.
    int  pot (const char* low, const char* wiper, const char* high, double ohms, Taper taper, double position = 0.5);
    int  C (const char* a, const char* b, double farads);
    int  L (const char* a, const char* b, double henries);
    int  supply (const char* p, const char* n, double volts);
    int  input (const char* p, const char* n = "0");
    int  output (const char* p, const char* n = "0");
    // v(s1) - v(s2) = ratio * (v(p1) - v(p2)), power in equals power out.
    void transformer (const char* p1, const char* p2, const char* s1, const char* s2, double ratio);
    void follower (const char* in, const char* out);

    int  diode (const char* anode, const char* cathode, const DiodeModel& m);
    int  diodePair (const char* a, const char* b, const DiodeModel& forward, const DiodeModel& reverse);
    int  bjt (const char* c, const char* b, const char* e, const BjtModel& m);
    // One that never saturates, such as a follower or a stage whose load is clamped:
    // half the cost, and the same result as long as that holds.
    int  bjtForward (const char* c, const char* b, const char* e, const BjtModel& m);
    int  jfet (const char* d, const char* g, const char* s, const JfetModel& m);
    int  opamp (const char* plus, const char* minus, const char* out, const OpAmpModel& m);
    int  opampSlew (const char* plus, const char* minus, const char* out, const SlewOpAmpModel& m);

    // --- running -----------------------------------------------------------------
    bool prepare (double sampleRate);
    // To the operating point of the present control positions.
    void reset() noexcept;

    void setPot (int id, double position) noexcept;
    void setOhms (int id, double ohms) noexcept;
    void setFarads (int id, double value) noexcept { setReactive (id, value); }
    void setHenries (int id, double value) noexcept { setReactive (id, value); }
    void setVolts (int supplyId, double volts) noexcept;
    // Multiplies the current of a diode: 0 takes it out of the circuit.
    void setDiodeScale (int id, double scale) noexcept;
    // Reverse current of the collector junction relative to the model's.
    void setLeakage (int bjtId, double factor) noexcept;

    double process (double in) noexcept { processMulti (&in); return out (0); }
    void   processMulti (const double* in) noexcept;
    double processResolved (double in) noexcept { processMulti (&in); return average (0); } // see resolveEdges()
    double out (int index) const noexcept { return rows_[(size_t) (outRow_ + index)]; }

    // Circuits that switch within a microsecond fold back audibly even at eight times
    // the host rate. With a threshold in volts set before prepare(), a step whose output
    // leaves its course by more than that is done again in eight parts, and average()
    // gives the mean over the step instead of its end point.
    void   resolveEdges (double volts) noexcept { edge_ = volts; }
    double average (int index) const noexcept   { return average_[(size_t) index]; }

    // Two samples in, two samples out, one step: for circuits that run at half the rate of
    // what feeds them. Every output comes as two means, one for each half of the step, with a
    // bell-shaped weight over three halves, so that a jump folds back from around twice the
    // rate of the steps and not from the rate itself. A step with an edge is taken again in
    // eight parts, and those of them that hold a jump once more in eight. `first` and
    // `second` hold one value for each input. Needs resolvePairs() in place of resolveEdges().
    void   processPair (const double* first, const double* second) noexcept;
    void   resolvePairs (double volts) noexcept { edge_ = volts; pairs_ = true; }
    // A limit of its own for one output, small where the output is small. Before prepare().
    void   watch (int output, double volts) { watch_.resize ((size_t) std::max ((int) watch_.size(), output + 1), 0.0); watch_[(size_t) output] = volts; }
    bool   resolvesPairs() const noexcept { return pairs_; }
    double paired (int index, int half) const noexcept { return pair_[(size_t) (2 * index + half)]; }

    // Voltage of any node after the last process() or reset(). For tests and meters.
    double voltage (const std::string& name) const;

    const circuit::SolverStats& stats() const noexcept { return stats_; }
    void clearStats() noexcept { stats_ = {}; }
    double rate() const noexcept { return fs_; }
    int  numPorts() const noexcept { return np_; }
    int  numStates() const noexcept { return nx_; }

private:
    enum class Kind { diode, pair, bjt, jfet, clamp, transconductor };
    enum class Limit { none, junction, pair, clamp };

    struct Resistor { int a, b; double g; };
    struct Variable { int a, b; double ohms; };
    struct Pot      { int low, wiper, high; double ohms; Taper taper; double position; };
    struct Reactive { int a, b; double value; bool coil; double g; };
    struct Source   { int p, n; double volts; int input; };
    struct Gain     { int plus, minus, out; double inverse; };
    struct Coupled  { int p1, p2, s1, s2; double ratio; };
    struct Port
    {
        double perTolerance, easy, off, polarity, hi, lo, vt, vcrit;
        Limit limit;
        int partner, sa, sb, ia, ib; // senses sa - sb, draws its current from ia to ib
        int third; double share;     // of a transistor: the collector, and the base current as part of it
    };
    struct Device   { Kind kind; int port; double p[6]; };

    // The linear part, column by column: rows are ports, branches and outputs.
    struct Reduced { std::vector<double> x, u, i, constant, g2; };
    Reduced&       now() noexcept       { return reduced_[(size_t) set_]; }
    const Reduced& now() const noexcept { return reduced_[(size_t) set_]; }

    void   setReactive (int id, double value) noexcept;
    int    addPort (int sa, int sb, int ia, int ib, Limit limit, double vt, double is, double tolerance, double polarity = 1.0);
    void   addClamp (int node, double hi, double lo, double current);
    bool   build (Reduced& to, double fs, bool dc) noexcept;
    bool   buildAll() noexcept;
    void   sumSupplies (Reduced& r, double scale) noexcept;
    void   sumAll() noexcept;
    bool   step (const double* in) noexcept;
    void   changeStep (int to) noexcept;
    double bell (size_t output, double mean, double first, double second) noexcept;
    void   evaluate() noexcept;
    template <int N> double residual() noexcept;
    template <int N> bool solveStep() noexcept;
    template <int N> bool advance() noexcept;
    template <int N> bool newtonOf (int maxIterations) noexcept;
    bool   newton (int maxIterations) noexcept;
    bool   walk (bool fromRest) noexcept;
    bool   settle() noexcept;
    static double limited (const Port&, double next, double old) noexcept;
    int    numNodes() const noexcept { return (int) names_.size(); }
    static constexpr int kPlainSteps = 14, kMaxPorts = 12, kMaxInputs = 4, kCoarse = 0, kFine = 1, kFinest = 2, kParts = 8, kNone = -2;

    std::map<std::string, int> names_;
    std::vector<Resistor> resistors_;
    std::vector<Variable> variables_;
    std::vector<Pot> pots_;
    std::vector<Reactive> reactive_;
    std::vector<Source> sources_;
    std::vector<Gain> gains_;
    std::vector<Coupled> coupled_;
    std::vector<std::pair<int, int>> outputs_;
    std::vector<Port> ports_;
    std::vector<Device> devices_;
    int inputs_ = 0, activeCount_ = 0, restingCount_ = 0;

    double fs_ = 48000.0;
    bool ready_ = false, dirty_ = false, moved_ = false, ahead_ = true, unsaturated_ = false;
    int nz_ = 0, np_ = 0, nx_ = 0, nu_ = 0, ny_ = 0;
    int portRows_ = 0, stateRow_ = 0, outRow_ = 0, stride_ = 0; // rows: ports, branches, outputs, each padded to 4

    std::vector<double> work_;               // [S | states sources ports], row by row
    std::array<Reduced, 3> reduced_;
    int set_ = 0;
    std::vector<double> rows_;
    std::vector<double> x_, u_, v_, vOld_, i_, jd_, jo_, r_, lhs_, unit_, vTry_, guess_;
    std::vector<double> sign_;
    std::vector<double> xDc_, vDc_, iDc_, branchDc_, outDc_;
    double edge_ = 0.0;
    static constexpr int kMaxOutputs = 6;
    static constexpr double kJump = 3.0;     // times the limit of an edge
    bool pairs_ = false;
    std::vector<double> watch_, xPart_, branchPart_, vPart_, lastPart_;
    std::array<double, kMaxInputs> sag_ {};
    std::array<std::array<double, 3>, kMaxOutputs> moment_ {};
    std::vector<double> xBefore_, branchBefore_, vBefore_, uBefore_, last_, slope_, average_, pair_, soon_, later_; // soon_, later_: what the next two bell means already have
    std::vector<double> from_, target_, vWalk_;
    std::vector<int> active_, resting_;
    std::vector<double> perTolerance_, perEasy_;
    std::vector<int> place_;                 // two exponentials for each device: of (v_[place] - from) * by
    std::vector<double> from2_, by_;
    circuit::SolverStats stats_;
};
} // namespace mr::fuzz
