#pragma once
// Component-level circuit simulation (nodal state-space / "DK" form).
//
// A circuit is described as a netlist. The linear part is reduced once per
// control change to small matrices; each audio sample then solves only the
// nonlinear device ports with a damped Newton iteration.
//
//   S z = Bx x + Bu u + Bn i        z: node voltages and source currents
//   v   = p + K i(v)                v: nonlinear port voltages
//
// Building and prepare() allocate. setPot(), reset() and process() do not.

#include <map>
#include <string>
#include <vector>

namespace mr::circuit
{
constexpr double kVt = 0.02585; // thermal voltage near 27 C

enum class Taper { linear, audio, reverseAudio };

// Fraction of the track between the "low" end and the wiper at a position 0..1.
double taperFraction (Taper taper, double position) noexcept;

struct DiodeModel  { double is = 2.52e-9; double n = 1.752; };              // small-signal silicon
struct BjtModel    { double is = 1.0e-14; double bf = 200.0; double br = 2.0; bool pnp = false; };
struct JfetModel   { double idss = 5.0e-3; double vp = -2.0; double lambda = 0.01; bool pChannel = false; };
struct TriodeModel { double mu = 100.0, ex = 1.4, kg1 = 1060.0, kp = 600.0, kvb = 300.0; double gridG = 6.0e-4; };
struct OpAmpModel  { double gain = 2.0e4; double hi = 1.0e9, lo = -1.0e9; };
struct SlewOpAmpModel
{
    double gbw = 1.0e6;      // Hz
    double slew = 0.5e6;     // V/s
    double dcGain = 1.0e5;
    double hi = 9.0, lo = 0.0;
};

struct SolverStats
{
    long long samples = 0;
    long long iterations = 0;
    long long failures = 0;  // samples that hit the iteration limit
    int maxIterations = 0;
    int nonFinite = 0;       // times the state had to be restored
};

class Circuit
{
public:
    // --- netlist -----------------------------------------------------------
    // "0" and "gnd" are ground. Every other name creates a node on first use.
    int  node (const std::string& name);

    void R (const char* a, const char* b, double ohms);
    void C (const char* a, const char* b, double farads);
    void L (const char* a, const char* b, double henries);

    // Three-terminal pot. Position 1 puts the wiper at `high`.
    int  pot (const char* low, const char* wiper, const char* high, double ohms, Taper taper, double initial = 0.5);
    // Two-terminal rheostat. Position 1 gives the full resistance.
    int  rheostat (const char* a, const char* b, double ohms, Taper taper, double initial = 0.5);
    // A resistance set directly in ohms (LDRs, FET switches, selector switches).
    int  variable (const char* a, const char* b, double ohms);

    void supply (const char* p, const char* n, double volts);
    int  input  (const char* p, const char* n = "0");
    int  output (const char* p, const char* n = "0");

    void diode  (const char* anode, const char* cathode, const DiodeModel& m);
    // Antiparallel clipping diodes solved as one port: `forward` conducts a -> b.
    // For diodes in series multiply n by their number.
    void diodePair (const char* a, const char* b, const DiodeModel& forward, const DiodeModel& reverse);
    void bjt    (const char* c, const char* b, const char* e, const BjtModel& m);
    void jfet   (const char* d, const char* g, const char* s, const JfetModel& m);
    void triode (const char* p, const char* g, const char* k, const TriodeModel& m);
    void opampIdeal (const char* plus, const char* minus, const char* out);
    void opamp      (const char* plus, const char* minus, const char* out, const OpAmpModel& m);
    void opampSlew  (const char* plus, const char* minus, const char* out, const SlewOpAmpModel& m);

    // --- running -----------------------------------------------------------
    // Returns false when the netlist is singular (for example a floating node).
    bool prepare (double sampleRate);
    void reset() noexcept;                       // back to the DC operating point
    void setPot (int id, double position) noexcept;
    void setVariable (int id, double ohms) noexcept;

    double process (double in) noexcept          { const double u[1] { in }; processMulti (u); return y_[0]; }
    void   processMulti (const double* in) noexcept;
    double out (int index) const noexcept        { return y_[(size_t) index]; }

    const SolverStats& stats() const noexcept    { return stats_; }
    void  clearStats() noexcept                  { stats_ = {}; }
    int   numPorts() const noexcept              { return (int) ports_.size(); }
    int   numStates() const noexcept             { return (int) reactive_.size(); }
    // Port voltages at the operating point: used to check bias against a schematic.
    const std::vector<double>& operatingPoint() const noexcept { return vDc_; }

private:
    enum class Kind { diode, diodePair, bjt, jfet, triode, clamp, transconductor };
    enum class Limit { none, junction, pair, clamp };

    struct Resistor { int a, b; double g; };
    struct Pot      { int low, wiper, high; double ohms; Taper taper; double pos; bool two; };
    struct Var      { int a, b; double ohms; };
    struct Reactive { int a, b; double value; bool inductor; double g = 0.0; double sign = 1.0; };
    struct Source   { int p, n; double volts; int inputIndex; };  // inputIndex < 0: constant
    struct Ideal    { int plus, minus, out; double inverseGain; };   // 0: ideal
    struct Out      { int p, n; };
    // A port senses (sa - sb) and draws a current ia -> ib.
    struct Port     { int sa, sb, ia, ib; double tol; Limit limit; double vt, vcrit, polarity, hi, lo; };
    struct Device   { Kind kind; int port; double p[8]; };

    bool   buildReduced (bool dc) noexcept;
    bool   solveDc() noexcept;
    bool   newton (int maxIterations) noexcept;
    void   evaluate (const double* v, double* i, double* jac) const noexcept;
    double residual (const double* v, const double* i, double* r) const noexcept;

    int  addPort (int sa, int sb, int ia, int ib, double tol, Limit limit = Limit::none, double vt = 0.0, double is = 1.0, double polarity = 1.0);
    void addClamp (int nodeIndex, double hi, double lo, double referenceCurrent);
    static double limited (const Port& port, double next, double old) noexcept;
    int  numNodes() const noexcept { return (int) names_.size(); }

    std::map<std::string, int> names_;
    std::vector<Resistor> resistors_;
    std::vector<Pot> pots_;
    std::vector<Var> vars_;
    std::vector<Reactive> reactive_;
    std::vector<Source> sources_;
    std::vector<Ideal> ideals_;
    std::vector<Out> outputs_;
    std::vector<Port> ports_;
    std::vector<Device> devices_;
    int numInputs_ = 0;

    double fs_ = 48000.0;
    bool prepared_ = false, dirty_ = false;

    int nz_ = 0, nx_ = 0, nu_ = 0, nn_ = 0, ny_ = 0, nr_ = 0;
    std::vector<double> work_;                   // [S | Bx Bu Bn], row-major
    // Branch (b), port (p) and output (y) rows against x, u and i.
    std::vector<double> bx_, bu_, bn_, px_, pu_, k_, yx_, yu_, yn_;

    std::vector<double> x_, xDc_, u_, v_, vDc_, i_, p_, y_;
    std::vector<double> jac_, sys_, r_, rTry_, vTry_, iTry_, dv_;
    SolverStats stats_;
};
} // namespace mr::circuit
