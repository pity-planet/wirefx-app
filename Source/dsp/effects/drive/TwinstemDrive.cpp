// Twinstem Drive: two channels that have nothing in common but the way out. A is made of JFETs, B of op-amps; each is three
// circuits, boost, drive and fuzz, with a tone control that all three of them share. Beside each other, A into B, or B into A.
//
//   A  boost   one JFET whose source is freed step by step (Gain) and that never clips by itself before the supply ends
//      drive   two JFETs on top of each other, the upper one the load of the lower, then a third that is driven into its gate
//      fuzz    three JFETs behind each other, two diodes and a capacitor between the second and the third
//   B  boost   an op-amp whose feedback gives way through two germanium diodes and a resistor: it bends, it does not cut
//      drive   buffer, then an op-amp that is fed at its virtual ground, one diode one way and two the other
//      fuzz    an op-amp that goes from rail to rail, a dark low-pass, and a second one that rounds what is left
#include "../../core/CircuitEffect.h"
#include "Desk.h"
#include "Linear.h"
#include "Net.h"

namespace mr::drive
{
namespace
{
constexpr double kVolts = kFullScaleVolts;

const char* const kStem[2][3] { { R"(
V VA va 0 9;  IN in;  C C1 in g1 22n;  R R1 g1 0 1M;  J Q1 d1 g1 s1 2N5457;  R R2 va d1 5.6k;
R R3 s1 0 1.2k;  C C2 s1 x 47u;  R R4 x y 56;  P GAIN 0 0 y 5k C;
C C3 d1 out 220n;  R RL out 0 220k;  OUT out;
)", R"(
V VA va 0 9;  IN in;  C C1 in a 10n;  R R1 a 0 1M;  R R9 a g1 22k;  J Q1 d1 g1 s1 2N5457;  R R2 s1 0 1.5k;  R R10 s1 s0 2.2k;  C C2 s0 0 470n;
R R3 u d1 1.5k;  J Q2 va g2 u 2N5457;  R R4 va g2 2.2M;  R R5 g2 0 2.2M;  C C3 d1 g2 100n;  C C9 d1 g1 68p;
C C11 u l 1u;  R R11 l 0 22k;  C C4 u p 15n;  P GAIN 0 w p 500k A;  C C5 w p 220p;  R R6 w g3 47k;  C C10 g3 0 150p;
J Q3 d3 g3 s3 J201;  R R7 va d3 12k;  R R8 s3 0 820;  C C6 s3 0 2.2u;  C C7 d3 0 1n;
C C8 d3 out 100n;  R RL out 0 220k;  OUT out;
)", R"(
V VA va 0 9;  IN in;  C C1 in g1 22n;  R R1 g1 0 1M;  J Q1 d1 g1 s1 J201;  R R2 s1 0 1.5k;  C C2 s1 0 22u;  R R3 va d1 22k;
C C3 d1 a 47n;  P GAIN 0 w a 1M A;  R R4 w g2 68k;  C C4 g2 0 47p;
J Q2 d2 g2 s2 2N5457;  R R5 va d2 4.7k;  R R6 s2 0 1k;  C C5 s2 0 10u;
C C6 d2 b 100n;  R R7 b k 4.7k;  D D1 k 0 1N914;  D D2 0 k 1N914;  C C7 k 0 10n;  R R8 k g3 100k;
J Q3 d3 g3 s3 J201;  R R9 va d3 15k;  R R10 s3 0 1k;  C C8 s3 0 10u;  C C9 d3 out 47n;  R RL out 0 220k;  OUT out;
)" }, { R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in p 100n;  R R1 p vb 1M;  U U1 p m o TL072 7.7 1.3;
R R2 m g 4.7k;  C C2 g vb 2.2u;  P GAIN m o o 100k A;  C C3 m o 100p;
R R3 m k 22k;  D D1 k o 1N34A;  D D2 o k 1N34A;
C C4 o out 1u;  R RL out 0 100k;  OUT out;
)", R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in p 22n;  R R1 p vb 1M;  U U1 p b b TL072 7.7 1.3;
C C2 b c 33n;  R R2 c m 10k;  R R3 b d 100k;  C C3 d m 470n;  U U2 vb m o TL072 7.7 1.3;
R R4 o f 22k;  P GAIN m f f 470k A;  C C4 m o 100p;  D D1 m o 1N914;  D D2 o e 1N914;  D D3 e m 1N914;
R R5 o q 1k;  C C5 q vb 15n;  C C6 q out 1u;  R RL out 0 100k;  OUT out;
)", R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in p 47n;  R R1 p vb 1M;  U U1 p m o TL072 7.7 1.3;  R R2 o m 470k;  C C2 o m 47p;
P GAIN l l m 50k C;  R R3 l g 470;  C C3 g vb 4.7u;
C C4 o a 1u;  R R4 a b 22k;  C C5 b vb 10n;  R R5 b n 47k;  U U2 vb n q TL072 7.7 1.3;
R R6 n q 330k;  C C6 n q 680p;  D D1 n q 1N914;  D D2 q n 1N914;  C C7 q out 1u;  R RL out 0 100k;  OUT out;
)" } };
// Turns the wave over or not: in the end all of them point the same way, so that two beside each other add up. And how loud each is at its output.
constexpr double kWay[2][3] { { -1.0, 1.0, -1.0 }, { 1.0, -1.0, -1.0 } };

struct TwinstemSide { dsp::Oversampler over; Net::State stem[2][3]; Linear::State tone[2]; dsp::OnePole rest; };
class Twinstem : public Desk<TwinstemSide>
{
    enum { gainA, master, gainB, toneA, stack, toneB, kindA, route, kindB, onA, onB };
public:
    Twinstem() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.twinstem", "Twinstem Drive", "Chase Bliss Brothers",
            "Made together with Resonant Electronic Design. Both channels with everything the manual lists: A from JFETs, B from op-amps, each a boost, a drive and a fuzz, a gain and a tone for each, one Master, and the middle knob that is Mix when they stand side by side and Stack, the level between them, when one feeds the other: thirty-three ways. "
            "Printed are 9 V, 1 M at the input, JFET and IC, a tone on A that keeps the sound as it is and one on B that leans on the middle; a published review names the TL072. Others describe A as the tighter and denser one, its fuzz as nearer to a distortion, the boost of B as clean at first and gritty later, its fuzz as fat. "
            "The circuits themselves are not published. All six are our own, drawn to that description and solved part by part; their values, what Gain does in each and how loud they are against each other are ours.",
            { dial ("gain-a", "Gain A", 0, 10, 3.0), dial ("master", "Master", 0, 10, 4.5), dial ("gain-b", "Gain B", 0, 10, 3.0), dial ("tone-a", "Tone A", 0, 10, 5), dial ("stack", "Mix / Stack", 0, 10, 5), dial ("tone-b", "Tone B", 0, 10, 5),
              picker ("kind-a", "Channel A", 1, { "Boost", "Drive", "Fuzz" }), picker ("route", "PARA / A > B / B > A", 1, { "PARA", "A > B", "B > A" }), picker ("kind-b", "Channel B", 1, { "Fuzz", "Drive", "Boost" }), toggle ("on-a", "A", true), toggle ("on-b", "B", false) });
    }
    double tailSeconds() const noexcept override { return 0.6; }

private:
    static constexpr int kFactor = 4;
    static double audio (double knob) noexcept { return circuit::taperFraction (circuit::Taper::audio, 0.1 * knob); }
    // A computer turns the pots and leaves out what is of no use: the gain is never nothing.
    static double least (double knob) noexcept { return 0.10 + 0.090 * knob; }
    int kind (int channel) const noexcept { return channel == 0 ? picked (kindA) : 2 - picked (kindB); }
    void setUp() override
    {
        const double fast = kFactor * rate(); bool fine = true;
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) { net_[c][k] = Net(); fine = net_[c][k].compile (kStem[c][k], {}) && fine; pot_[c][k] = net_[c][k].pot ("GAIN"); }
        both ([&] (TwinstemSide& s) { s.over.setFactor (kFactor); s.rest.set (rate(), 6.0); for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) fine = net_[c][k].prepare (fast, s.stem[c][k]) && fine; }); ok_ = fine;
        // A: one pot between a way past the resistor for the treble and a way to ground for it. Straight in the middle.
        { auto& b = tone_[0]; b.start(); b.source (1); b.r (1, 2, 22.0e3); b.c (1, 3, 3.3e-9); b.c (4, 0, 10.0e-9); at_[0] = b.pot (4, 2, 3, 250.0e3); b.r (2, 0, 47.0e3); b.sense (2); b.at (fast); }
        // B: a low-pass at 2.3 kHz and a high-pass at 340 Hz that overlap, and a pot from the one to the other: what both let through stands out.
        { auto& b = tone_[1]; b.start(); b.source (1); b.r (1, 2, 10.0e3); b.c (2, 0, 6.8e-9); b.c (1, 3, 10.0e-9); b.r (3, 0, 47.0e3); at_[1] = b.pot (2, 4, 3, 100.0e3); b.r (4, 0, 470.0e3); b.sense (4); b.at (fast); }
    }
    void tune (bool) noexcept override
    {
        net_[0][kind (0)].setPot (pot_[0][kind (0)], least (value (gainA))); net_[1][kind (1)].setPot (pot_[1][kind (1)], least (value (gainB)));
        tone_[0].turn (at_[0], 250.0e3, 0.1 * value (toneA)); tone_[1].turn (at_[1], 100.0e3, 0.1 * value (toneB)); for (auto& t : tone_) t.work();
        for (int c = 0; c < 2; ++c) { way_[c] = std::clamp (value (c == 0 ? onA : onB), 0.0, 1.0); if (way_[c] < 1.0e-4) way_[c] = 0.0; }
        out_ = 1.35 * audio (value (master)); mix_ = 0.1 * value (stack); push_ = 1.6 * audio (value (stack));
    }
    void clear (TwinstemSide& s) noexcept override { s.over.reset(); s.rest.reset(); for (auto& t : s.tone) t = {}; for (int c = 0; c < 2; ++c) (void) net_[c][kind (c)].settle (s.stem[c][kind (c)]); }
    double stem (TwinstemSide& s, int c, double v) noexcept { const int k = kind (c); return tone_[c].run (s.tone[c], kWay[c][k] * kLoud[c][k] * net_[c][k].process (s.stem[c][k], v)); }
    double run (TwinstemSide& s, double x) noexcept override
    {
        if (! ok_) return x;
        const double a = way_[0], b = way_[1]; if (a == 0.0 && b == 0.0) return s.rest.high (x);
        return s.rest.high (s.over.process (kVolts * (std::isfinite (x) ? x : 0.0), [&] (double v)
        {
            v = std::clamp (v, -20.0, 20.0);
            if (picked (route) == 0)
            {
                // Side by side: each alone at its end of Mix, half and half in the middle. With one of them asleep the other is heard alone.
                const double one = a > 0.0 ? stem (s, 0, v) : 0.0, two = b > 0.0 ? stem (s, 1, v) : 0.0, shareB = b * (1.0 - a * (1.0 - mix_)), shareA = a * (1.0 - b * mix_), left = std::max (0.0, 1.0 - std::max (a, b));
                return out_ * (shareA * one + shareB * two) + left * v;
            }
            const int first = picked (route) == 1 ? 0 : 1, second = 1 - first; const double f = way_[first], g = way_[second];
            const double one = f > 0.0 ? stem (s, first, v) : 0.0; if (g == 0.0) return f * out_ * one + (1.0 - f) * v;
            const double two = stem (s, second, f * push_ * one + (1.0 - f) * v); return g * out_ * two + (1.0 - g) * (f * out_ * one + (1.0 - f) * v);
        })) / kVolts;
    }
    static constexpr double kLoud[2][3] { { 2.15, 0.75, 0.52 }, { 3.5, 7.0, 5.4 } };
    Net net_[2][3]; int pot_[2][3] {}, at_[2] {}; Linear tone_[2]; double way_[2] { 1.0, 0.0 }, out_ = 1.0, mix_ = 0.5, push_ = 1.0; bool ok_ = false;
};
} // namespace

void addTwinstemDrive (Registry& r) { enter<Twinstem> (r); }
} // namespace mr::drive
