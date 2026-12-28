#pragma once
// A solver for small netlists, fed with the same calls as circuit::Circuit.
//
// The dividers of this family are chains of small circuits that hold one or two diodes
// or one op-amp that can hit its supply. The core solves any netlist by iteration; here
// the single junction has an answer in closed form (the Wright omega function), so a
// part costs a tenth and can run at a higher rate. The tests solve the same netlists
// with both and compare.
//
// Capacitors follow the trapezoidal rule. prepare() may allocate, the rest does not.

#include "../../core/Circuit.h"

#include <array>

namespace mr::pitch
{
class SmallNet
{
public:
    // --- netlist: "0" is ground, every other name makes a node ---
    void R (const char* a, const char* b, double ohms)      { parts_.push_back ({ node (a), node (b), 1.0 / ohms }); }
    void C (const char* a, const char* b, double farads)    { capacitors_.push_back ({ node (a), node (b), farads }); }
    int  variable (const char* a, const char* b, double ohms) { variables_.push_back ({ node (a), node (b), ohms }); return (int) variables_.size() - 1; }
    int  pot (const char* low, const char* wiper, const char* high, double ohms, circuit::Taper taper, double initial = 0.5);
    void supply (const char* p, const char* n, double volts) { sources_.push_back ({ node (p), node (n), volts, -1 }); }
    int  input (const char* p, const char* n = "0")          { sources_.push_back ({ node (p), node (n), 0.0, inputs_ }); return inputs_++; }
    int  output (const char* p, const char* n = "0")         { outputs_.push_back ({ node (p), node (n) }); return (int) outputs_.size() - 1; }
    void diode (const char* anode, const char* cathode, const circuit::DiodeModel& m);
    void opampIdeal (const char* plus, const char* minus, const char* out) { amps_.push_back ({ node (plus), node (minus), node (out), 0.0 }); }
    void opamp (const char* plus, const char* minus, const char* out, const circuit::OpAmpModel& m);

    // --- running ---
    bool prepare (double sampleRate);                        // false: too large, or a node hangs in the air
    void reset() noexcept;                                   // back to the resting voltages
    void setPot (int id, double position) noexcept;
    void setVariable (int id, double ohms) noexcept;
    double process (double in) noexcept                      { processMulti (&in); return y_[0]; }
    void   processMulti (const double* in) noexcept;
    double out (int index) const noexcept                    { return y_[(size_t) index]; }
    const circuit::SolverStats& stats() const noexcept       { return stats_; }

    static constexpr int kStates = 8, kSources = 5, kPorts = 2, kOutputs = 3;

private:
    // Rows: ports, outputs, states. Columns: states, sources, port currents.
    static constexpr int kGroups = 4, kRows = 4 * kGroups, kColumns = kStates + kSources + kPorts;
    struct Part      { int a, b; double g; };
    struct Capacitor { int a, b; double farads; };
    struct Variable  { int a, b; double ohms; };
    struct Pot       { int low, wiper, high; double ohms; circuit::Taper taper; double position; };
    struct Source    { int p, n; double volts; int input; };
    struct Amp       { int plus, minus, out; double inverseGain; };
    struct Out       { int p, n; };
    // A diode from a to b, or, with rails, the supply that holds node a between them.
    struct Port      { int a, b; double is, vt; bool rails; double high, low, knee; };
    struct Junction  { double volts = 0.0, older = 0.0, x = 0.0, w = 0.0; }; // the last answers, where the next search starts

    // Everything linear for one position of the switches and pots.
    struct Reduced
    {
        alignas (32) double cell[kGroups][kColumns][4] {};                    // four rows lie together
        double back[kPorts][kPorts] {};                                        // port voltage per port current, [row][column]
        double scale[kPorts] {};                                               // ln (ohms seen by the junction * is / vt)
        double ohms = -1.0;                                                    // the switch position it belongs to
    };

    int  node (const std::string& name);
    bool reduce (Reduced& r, bool resting) noexcept;
    bool solvePorts (const Reduced& r, const double* open, double* current) noexcept;
    static double current (const Port& p, Junction& last, double open, double ohms, double scale) noexcept;
    template <int Groups> void step (const double* in) noexcept;

    std::vector<std::string> names_;
    std::vector<Part> parts_;
    std::vector<Capacitor> capacitors_;
    std::vector<Variable> variables_;
    std::vector<Pot> pots_;
    std::vector<Source> sources_;
    std::vector<Amp> amps_;
    std::vector<Out> outputs_;
    std::vector<Port> ports_;
    std::vector<double> work_;
    int inputs_ = 0, size_ = 0, groups_ = 1, columns_ = 1, states_ = 0, numPorts_ = 0, numOutputs_ = 0;
    std::array<double, kSources> volts_ {};                  // of the sources that do not change
    std::array<int, kSources> feed_ {};                      // which input drives a source, -1 for none
    double rate_ = 48000.0;
    bool ready_ = false, turned_ = false;                    // turned: a pot has moved since the last sample

    std::array<Reduced, 4> reduced_;                         // the last positions of a switch
    std::array<int, 4> used_ {};
    int now_ = 0, turns_ = 0;
    std::array<double, kStates> x_ {}, rest_ {};             // currents of the capacitors' past
    std::array<Junction, kPorts> junctions_ {}, restJunctions_ {};
    std::array<double, kOutputs> y_ {};
    circuit::SolverStats stats_;
};
} // namespace mr::pitch
