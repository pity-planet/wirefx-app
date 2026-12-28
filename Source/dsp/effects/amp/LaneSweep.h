#pragma once
// The slow half of an amplifier with tremolo: an oscillator and what it drives, solved from its parts two thousand times a second beside
// the signal, see Sweep in LaneAmp.h. It is not a wave from a table: the pedal starts it with the jump that the circuit gives it, it takes
// its time to swell, its speed follows the resistor in its ladder, and its wave is bent where the grids conduct.
#include "LaneAmp.h"
#include "Tubes.h"

#include <array>

namespace mr::amp::lane
{
// A handful of nodes with resistors, capacitors and triodes. Everything lies in place: a copy is the whole state.
class SlowNet
{
public:
    static constexpr int kFree = 14, kGiven = 5;
    int  add() noexcept { return free_++; }                    // a node to be solved
    int  given (double volts) noexcept { v_[(size_t) (kFree + given_)] = volts; return kFree + given_++; }
    int  R (int a, int b, double ohms) noexcept { r_[(size_t) rs_] = { a, b, 1.0 / ohms }; return rs_++; }
    void C (int a, int b, double farads) noexcept { c_[(size_t) cs_++] = { a, b, farads, 0.0 }; }
    void triode (int p, int g, int k) noexcept { t_[(size_t) ts_++] = { p, g, k }; }
    void ohms (int resistor, double ohms) noexcept { r_[(size_t) resistor].g = 1.0 / ohms; }
    double volts (int node) const noexcept { return v_[(size_t) node]; }
    void hold (int node, double volts) noexcept { v_[(size_t) node] = volts; }      // of a node that is given
    void rest() noexcept { step (1.0e9); }                     // where it stands when nothing moves
    void step (double seconds) noexcept;                       // backward Euler: calm at any step
private:
    struct Two { int a, b; double g; }; struct Cap { int a, b; double farads, volts; }; struct Tri { int p, g, k; };
    std::array<double, kFree + kGiven> v_ {}; std::array<Two, 24> r_ {}; std::array<Cap, 12> c_ {}; std::array<Tri, 2> t_ {};
    int free_ = 0, given_ = 0, rs_ = 0, cs_ = 0, ts_ = 0;
};

// The combos with a photocell: one half of a 12AX7 swings, the other lights a neon lamp for a part of every turn.
struct LampParts { double plate, bias; int speed, pedal; };    // volts at the 220k and at the 2.2M; dials
std::unique_ptr<Sweep> makeLampSweep (const LampParts&);

// The British ones: a 12AX7 half with three speeds, a low-pass, the depth preset and a splitter that moves two grids against each other.
struct SplitterParts { double supply, series, shunt; int speed, depth, pedal, channel, played; };   // volts; ohms and farads in front of the preset; dials; place of `channel` that has it
std::unique_ptr<Sweep> makeSplitterSweep (const SplitterParts&);
void readyTubes();                                               // looks the tube of a SlowNet up: once before the first step, not on the audio thread
} // namespace mr::amp::lane
