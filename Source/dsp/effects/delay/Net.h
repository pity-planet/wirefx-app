#pragma once
// Circuit solver of the echo machines. Same netlist and device models as
// core/Circuit, with what a machine of ten transistors needs to stay affordable:
//
//   - a device can be `smallSignal`: its curve is replaced by the tangent at the
//     operating point, which is solved first with every device on its full curve.
//     Right for stages that never come near clipping, such as playback amplifiers;
//   - several inputs with their own bias, outputs measured from their resting value;
//   - the linear part runs column by column, which compilers turn into vector code.
//
//   S z = Bx x + Bu u + B1 + Bn i     z: node voltages and source currents
//   v   = p + K i (v)                 v: voltages at the ports of the full devices
//
// prepare() allocates. Everything marked noexcept does not.

#include "../../core/Circuit.h"

#include <string>
#include <vector>

namespace mr::delay
{
struct TubeCurves;

class Net
{
public:
    enum class Use { full, smallSignal };

    // --- netlist; "0" is ground ---------------------------------------------------
    void R (const char* a, const char* b, double ohms);
    void C (const char* a, const char* b, double farads);
    void L (const char* a, const char* b, double henries);
    int  pot (const char* low, const char* wiper, const char* high, double ohms, circuit::Taper taper, double position = 0.5);
    int  resistor (const char* a, const char* b, double ohms);        // set in ohms while running
    void supply (const char* node, double volts);
    int  input (const char* node, double bias = 0.0);                 // ideal source to ground, signal added to the bias
    int  output (const char* p, const char* n = "0");                 // measured from its resting value
    void opamp (const char* plus, const char* minus, const char* out); // ideal; use Rails on its output
    void bjt (const char* c, const char* b, const char* e, const circuit::BjtModel& m, Use use);
    void jfet (const char* d, const char* g, const char* s, const circuit::JfetModel& m, Use use);
    void triode (const char* p, const char* g, const char* k, const circuit::TriodeModel& m, Use use);

    // --- running ------------------------------------------------------------------------
    bool prepare (double sampleRate);            // false when the netlist cannot be solved
    void reset() noexcept;                       // back to rest
    void setPot (int id, double position) noexcept;
    void setResistor (int id, double ohms) noexcept;

    double process (double in) noexcept          { process (&in); return y_[0]; }
    void   process (const double* in) noexcept;  // one value per input
    double out (int index = 0) const noexcept    { return y_[(size_t) index]; }

    double dc (const char* node) const;          // volts at rest, for checks against a drawing
    long long failures() const noexcept          { return failures_; }
    long long rounds() const noexcept            { return rounds_; }   // Newton steps so far, for tuning
    int ports() const noexcept                   { return nn_; }
    int states() const noexcept                  { return nx_; }

private:
    enum class Kind { bjt, jfet, triode };
    struct Resistor { int a, b; double g; };
    struct Pot      { int low, wiper, high; double ohms; circuit::Taper taper; double position; };
    struct Variable { int a, b; double ohms; };
    struct Reactive { int a, b; double value; bool coil; double g = 0.0; };
    struct Source   { int node; double volts; int input; };       // input < 0: supply
    struct Ideal    { int plus, minus, out; };
    struct Out      { int p, n; };
    struct Port     { int sa, sb, ia, ib; double tol; bool junction, alone; double polarity, vcrit; }; // alone: a junction that steers nothing else
    struct Device   { Kind kind; Use use; int port; int live; double p[6]; double g[4], rest[2]; double scale; const TubeCurves* curves; };

    int  node (const std::string& name);
    void addDevice (Kind kind, Use use, int sa, int sb, int sc, bool junctionA, bool junctionB, double tolA, double tolB, const double (&p)[6]);
    bool assemble (bool dc) noexcept;            // fills work_ and reduces it
    bool solveRest();
    static void evaluate (const Device& d, const double* v, double* i, double* j) noexcept; // j: 2 x 2, row-major
    template <int Fixed> bool newton (const double* p, int limit, double exact) noexcept; // exact: factor on the tolerances
    static double limited (const Port& port, double next, double old) noexcept;

    std::vector<std::string> names_;
    std::vector<Resistor> resistors_;
    std::vector<Pot> pots_;
    std::vector<Variable> variables_;
    std::vector<Reactive> reactive_;
    std::vector<Source> sources_;
    std::vector<Ideal> ideals_;
    std::vector<Out> outputs_;
    std::vector<Port> ports_, livePorts_;
    std::vector<Device> devices_, live_;

    double fs_ = 48000.0;
    bool ready_ = false, stale_ = false, resting_ = false;
    int nz_ = 0, nx_ = 0, nu_ = 0, nn_ = 0, ny_ = 0, rows_ = 0;
    long long failures_ = 0, rounds_ = 0;
    int last_ = 0;

    std::vector<double> work_, zRest_, yRest_;
    std::vector<double> m_, one_, n_, k_;        // columns for x and u, for the constant, for i; and K by rows
    std::vector<double> x_, xRest_, v_, vRest_, before_, i_, r_, y_;
    std::vector<double> a_, dv_, rest_, jac_;
    std::vector<int> used_;
};
} // namespace mr::delay
