#pragma once
// A linear network described by its parts: resistors, capacitors, op-amps and
// followers, plus at most one pair of antiparallel diodes.
//
// The core's Circuit solves any mixture of devices. Most of a modulation effect
// is linear filtering between op-amps, though, and several such networks run per
// channel, so this class keeps everything in fixed arrays: no allocation, plain
// copies of the state, and one small matrix times vector per sample.
//
//   [ x' ]   [ .... ]   [ x ]
//   [ y  ] = [ M    ] * [ u ]     x: capacitors, u: inputs, i: diode current
//   [ v  ]   [ .... ]   [ i ]     y: outputs, v: voltage across the diodes
//
// Trapezoidal rule. It bends the frequency axis; `exactHz` in prepare() is the
// frequency at which it does not (0: exact towards zero hertz).
//
// Node names are string literals. "0" is the signal reference: bias voltages are
// left out, because they only shift every node by a constant.

#include <array>

namespace mr::modulation
{
class Net
{
public:
    static constexpr int kStates = 12, kInputs = 6, kOutputs = 3;

    // --- description -------------------------------------------------------------
    void R (const char* a, const char* b, double ohms) noexcept   { add (Kind::resistor, node (a), node (b), ohms); }
    int  variable (const char* a, const char* b, double ohms) noexcept { R (a, b, ohms); return count_ - 1; }
    void C (const char* a, const char* b, double farads) noexcept { add (Kind::capacitor, node (a), node (b), farads); }
    // Ideal: the inputs take no current and stay at the same voltage.
    void opamp (const char* plus, const char* minus, const char* out) noexcept { add (Kind::opamp, node (plus), node (minus), 0.0, node (out)); }
    // An emitter follower that never runs out of current: a gain of one.
    void follower (const char* base, const char* emitter) noexcept { opamp (base, emitter, emitter); }
    // Antiparallel diodes from a to b with saturation current `is` and slope `nVt`.
    void diodes (const char* a, const char* b, double is, double nVt) noexcept { add (Kind::diodes, node (a), node (b), is); nVt_ = nVt; is_ = is; }
    int  input (const char* a) noexcept  { add (Kind::input, node (a), -1, 0.0); return inputs_++; }
    int  output (const char* a) noexcept { add (Kind::output, node (a), -1, 0.0); return outputs_++; }

    // --- running -------------------------------------------------------------------
    // Returns false when a node floats.
    bool prepare (double sampleRate, double exactHz = 0.0) noexcept;
    void reset() noexcept { x_.fill (0.0); v_ = 0.0; }
    void set (int variable, double ohms) noexcept { auto& e = parts_[(size_t) variable]; if (e.value != ohms) { e.value = ohms; dirty_ = true; } }

    double process (double in) noexcept { const double u[1] { in }; processAll (u); return y_[0]; }
    double process (double a, double b) noexcept { const double u[2] { a, b }; processAll (u); return y_[0]; }
    void   processAll (const double* u) noexcept;
    double out (int i) const noexcept { return y_[(size_t) i]; }

    // For a loop that closes around this network within one sample: output i will be
    // held (i) plus the sum of direct (i, j) * u[j]. Without diodes only.
    double held (int outputIndex) noexcept;
    double direct (int outputIndex, int inputIndex) noexcept { if (dirty_) build(); return m_[(size_t) (states_ + inputIndex)][(size_t) (states_ + outputIndex)]; }

    int states() const noexcept { return states_; }

private:
    enum class Kind { resistor, capacitor, opamp, diodes, input, output };
    struct Part { Kind kind = Kind::resistor; int a = -1, b = -1, c = -1; double value = 0.0; };
    static constexpr int kParts = 48, kNodes = 26, kRows = 16, kColumns = kStates + kInputs + 1;

    int  node (const char* name) noexcept;
    void add (Kind kind, int a, int b, double value, int c = -1) noexcept;
    bool build() noexcept;
    double diodeCurrent (double open) noexcept;
    template <int Rows> void addColumns (const double* u, double* sum) const noexcept;

    std::array<Part, kParts> parts_ {};
    std::array<const char*, kNodes> names_ {};
    int count_ = 0, nodes_ = 0, inputs_ = 0, outputs_ = 0, states_ = 0, rows_ = 0, padded_ = 0;
    bool hasDiodes_ = false, dirty_ = true, ok_ = false;
    double rate_ = 48000.0, nVt_ = 0.026, is_ = 1.0e-9, series_ = 0.0;

    // Column-major: one column per state, input and diode current.
    alignas (32) std::array<std::array<double, kRows>, kColumns> m_ {};
    alignas (32) std::array<double, kStates> x_ {};
    std::array<double, kOutputs> y_ {};
    double v_ = 0.0;
};
} // namespace mr::modulation
