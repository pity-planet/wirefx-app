#include "DividerParts.h"

#include <algorithm>

namespace mr::pitch::parts
{
using circuit::Taper;
namespace
{
constexpr circuit::DiodeModel kGermanium { 2.0e-7, 1.3 };

// Third-order low-pass behind each multiplier, and in front of the detector.
template <typename N>
void lowpass (N& c, const char* from, double c1, double c2, double c3)
{
    c.R (from, "f1", 22.0e3);    c.C ("f1", "0", c1);
    c.R ("f1", "f2", 330.0e3);   c.R ("f2", "f3", 330.0e3);
    c.C ("f2", "out", c2);       c.C ("f3", "0", c3);
    c.opampIdeal ("f3", "out", "out");
}
} // namespace

double between (double from, double to, double old, double series, double shunt) noexcept
{
    const auto share = [&] (double ohms) { const double r = 1.0 / (1.0 / ohms + 1.0 / shunt); return r / (r + series); };
    const double k = old * share (from) + (1.0 - old) * share (to), r = series * k / (1.0 - k);
    return std::clamp (1.0 / std::max (1.0 / r - 1.0 / shunt, 1.0e-12), std::min (from, to), std::max (from, to));
}

template <typename N>
void stairFront (N& c)
{
    c.input ("in");
    c.R ("in", "a", 10.0e3);       c.C ("a", "gate", 22.0e-9);  c.R ("gate", "0", 1.0e6);
    c.opampIdeal ("gate", "source", "source");                   // the JFET follower
    c.C ("source", "p", 1.0e-6);   c.R ("p", "0", 1.0e6);
    // How near the op-amp comes to either end of the 9 V supply is not in the notes. With
    // 1.6 V to spare the largest clean input is the published one.
    c.opamp ("p", "n", "out", { 2.0e4, 9.0 - 1.6 - kStairReference, 1.6 - kStairReference });
    c.R ("n", "out", 10.0e3);      c.R ("n", "leg", 2.7e3);     c.C ("leg", "0", 10.0e-6);
    c.output ("out");
}

template <typename N>
void stairDetector (N& c)
{
    c.input ("in");
    lowpass (c, "in", 10.0e-9, 2.2e-9, 220.0e-12);
    c.R ("out", "s", 33.0e3);      c.C ("s", "0", 330.0e-12);
    c.R ("s", "m", 33.0e3);        c.C ("m", "lead", 10.0e-9);  c.R ("lead", "0", 68.0e3);
    c.output ("s"); c.output ("m");
}

template <typename N>
int stairOctave (N& c, int octave)
{
    c.input ("in");
    c.C ("in", "x", 1.0e-6);
    c.diode ("0", "x", kGermanium);                              // holds the troughs near the reference
    c.R ("x", "inv", 47.0e3);      c.R ("inv", "m", 27.0e3);
    c.R ("x", "non", 47.0e3);      c.R ("non", "0", 100.0e3);
    const int turn = c.variable ("non", "0", kOpen);
    c.opampIdeal ("non", "inv", "m");
    if (octave == 1) lowpass (c, "m", 22.0e-9, 4.7e-9, 470.0e-12); else lowpass (c, "m", 47.0e-9, 10.0e-9, 1.0e-9);
    c.output ("out"); c.output ("m");
    return turn;
}

template <typename N>
void stairMixer (N& c, int pots[3])
{
    const char *in[3] { "d", "o1", "o2" }, *wiper[3] { "wd", "w1", "w2" };
    for (int k = 0; k < 3; ++k)
    {
        c.input (in[k]);
        pots[k] = c.pot ("0", wiper[k], in[k], 100.0e3, Taper::linear);
        c.R (wiper[k], "bus", 100.0e3);
    }
    c.C ("bus", "b2", 1.0e-6);     c.R ("b2", "0", 1.0e6);      c.R ("b2", "0", 1.0e6);
    c.C ("b2", "base", 47.0e-9);   c.R ("base", "0", 1.0e6);
    c.opampIdeal ("base", "e", "e");                              // the emitter follower
    c.C ("e", "c", 1.0e-6);        c.R ("c", "out", 1.0e3);      c.R ("out", "0", 100.0e3);
    c.output ("out");
}

template <typename N>
void lockFront (N& c)
{
    c.input ("in");
    c.C ("in", "a", 100.0e-9);     c.R ("a", "p", 4.7e3);
    c.R ("p", "0", 390.0e3);       c.C ("p", "0", 1.0e-9);
    c.opamp ("p", "n", "out", { 2.0e4, kLockSupply - 1.5, 1.5 - kLockSupply });
    c.R ("n", "out", 390.0e3);     c.C ("n", "out", 20.0e-12);
    c.R ("n", "leg", 100.0e3);     c.C ("leg", "0", 100.0e-9);
    c.output ("out");
}

template <typename N>
void lockClamp (N& c)
{
    c.input ("in");
    c.C ("in", "a", 220.0e-9);     c.R ("a", "0", 180.0e3);
    c.diode ("0", "a", kGermanium);
    c.output ("a");
}

template <typename N>
void lockHolder (N& c)
{
    c.input ("a");
    c.diode ("a", "e", kGermanium);
    c.C ("e", "0", 220.0e-9);      c.R ("e", "0", 100.0e3);
    c.C ("e", "hp", 47.0e-9);      c.R ("hp", "0", 100.0e3);
    c.R ("e", "lp", 180.0e3);      c.C ("lp", "0", 150.0e-9);
    c.output ("e"); c.output ("hp"); c.output ("lp");
}

template <typename N>
int lockMultiplier (N& c)
{
    c.input ("a");
    c.R ("a", "inv", 12.0e3);      c.R ("inv", "m", 22.0e3);
    c.R ("a", "non", 22.0e3);      c.C ("non", "0", 2.2e-9);
    const int turn = c.variable ("non", "0", kOpen);
    c.opampIdeal ("non", "inv", "m");
    c.R ("m", "d", 2.2e3);         c.R ("d", "0", 4.7e3);
    c.R ("d", "e", 47.0e3);        c.C ("e", "0", 10.0e-9);
    c.R ("e", "f", 130.0e3);       c.R ("f", "g", 51.0e3);
    c.C ("g", "0", 390.0e-12);     c.C ("f", "o1", 15.0e-9);
    c.opampIdeal ("g", "o1", "o1");
    c.R ("o1", "h", 51.0e3);       c.R ("h", "k", 180.0e3);
    c.C ("k", "0", 2.2e-9);        c.C ("h", "o2", 22.0e-9);
    c.opampIdeal ("k", "o2", "o2");
    c.output ("o1"); c.output ("o2"); c.output ("m");
    return turn;
}

// Octave up, first half: what reaches the base of the transistor.
template <typename N>
void lockBase (N& c)
{
    c.input ("in");
    c.R ("in", "a", 4.7e3);        c.C ("a", "0", 33.0e-9);     c.C ("a", "b", 470.0e-9);
    c.R ("b", "0", 22.0e3);        c.R ("b", "0", 47.0e3);      // the second one goes to the supply
    c.R ("b", "0", 200.0 * 15.0e3);                              // the transistor's own load
    c.output ("b");
}

// The transistor gives the wave twice: at the emitter as it is, at the collector
// upside down. It runs out of room where the two meet, or when it shuts off.
SplitWave lockTransistor (double base) noexcept
{
    constexpr double bias = kSplitSupply * 22.0 / 69.0 - 0.62, most = kSplitSupply / 2.0 - bias;
    const double e = base < -bias ? -bias : (base > most ? most : base);
    return { e, -0.995 * e };
}

// Second half: two diodes take whichever wave is higher. The follower behind them is
// ideal but for the load it puts on the diodes.
template <typename N>
void lockRectifier (N& c)
{
    // Emitter and collector see the same loads and carry the same current, so the wave
    // at the collector is as firm as the one at the emitter.
    c.input ("e"); c.input ("c");
    c.supply ("s", "0", kSplitSupply);
    c.C ("c", "d2", 47.0e-9);      c.C ("e", "d3", 47.0e-9);
    c.R ("s", "half", 15.0e3);     c.R ("half", "0", 15.0e3);
    c.R ("d2", "half", 56.0e3);    c.R ("d3", "half", 56.0e3);
    c.diode ("d2", "top", {});     c.diode ("d3", "top", {});
    c.R ("top", "0", 200.0 * 10.0e3);
    c.opampIdeal ("top", "q", "q");
    c.C ("q", "x", 100.0e-9);      c.R ("x", "0", 390.0e3);
    c.R ("x", "y", 10.0e3);        c.C ("y", "0", 10.0e-9);
    c.R ("y", "0", 82.0e3);                                      // into the summer's virtual ground
    c.output ("y");
}

template <typename N>
void lockMixer (N& c, int& tone, int& mix)
{
    c.input ("v"); c.input ("o1"); c.input ("o2"); c.input ("ring");
    c.C ("v", "clean", 1.0e-6);
    c.R ("clean", "0", 12.2e3);                                  // R37 and R38 of the second output
    c.C ("o1", "t1", 1.0e-6);      c.C ("o2", "t2", 1.0e-6);
    tone = c.pot ("t2", "w", "t1", 10.0e3, Taper::linear);
    c.R ("w", "only", 33.0e3);     c.R ("only", "0", 6.8e3);
    mix = c.pot ("w", "mw", "clean", 50.0e3, Taper::linear);
    c.C ("mw", "z", 100.0e-9);     c.R ("z", "n", 220.0e3);
    c.R ("ring", "n", 82.0e3);
    c.opampIdeal ("0", "n", "sum");
    c.R ("n", "sum", 68.0e3);      c.C ("n", "sum", 33.0e-12);
    c.C ("sum", "l", 10.0e-6);     c.R ("l", "0", 22.0e3);
    c.R ("l", "out", 560.0);       c.R ("out", "0", 1.0e6);
    c.output ("out"); c.output ("only");
}

#define MR_PARTS(N) \
    template void stairFront (N&); template void stairDetector (N&); template int stairOctave (N&, int); template void stairMixer (N&, int[3]); \
    template void lockFront (N&); template void lockClamp (N&); template void lockHolder (N&); template int lockMultiplier (N&); \
    template void lockBase (N&); template void lockRectifier (N&); template void lockMixer (N&, int&, int&);
MR_PARTS (SmallNet)
MR_PARTS (circuit::Circuit)
#undef MR_PARTS
} // namespace mr::pitch::parts
