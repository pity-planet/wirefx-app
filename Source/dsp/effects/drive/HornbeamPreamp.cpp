// Hornbeam Preamp: a fuzz, a preamplifier, a movable midrange and two pairs of diodes in one box, each with its own place in the row.
//
//   in > fuzz (open or gated) > [ mids ] > three JFETs with Gain, Bass, Treble > diodes to ground > Volume > [ mids ] > out
//
// The fuzz: two silicon transistors, each with its bias from its own collector, which makes the input low. Gated takes that bias
// away from the second one: it sleeps until a note is large enough to wake it. The mids: a resonant filter whose peak is lifted or
// sunk by the same amount, between the supplies of an op-amp, in front of the JFETs or behind them.
#include "../../core/CircuitEffect.h"
#include "Desk.h"
#include "Net.h"

namespace mr::drive
{
namespace
{
constexpr double kVolts = kFullScaleVolts;

const char* const kFuzz = R"(
V VC vc 0 9;  IN in;  R RS in s 6.8k;  C C1 s b1 2.2u;
R R1 c1 b1 2.2M;  R R2 vc c1 10k;  R R3 e1 0 100;  Q Q1 c1 b1 e1 2N5088;
C C2 c1 a 100n;  P FGAIN 0 w a 100k A;  C C3 w x 220n;  R R4 x b2 2.2k;  C C4 b2 0 470p;
[fuzz=open] R R5 c2 b2 1.5M;
[fuzz=gated] R R6 b2 0 100k;  [fuzz=gated] P GATE t b2 b2 5M B;  [fuzz=gated] R R7 vc t 1.6M;
Q Q2 c2 b2 e2 2N5088;  R R8 vc c2 8.2k;  R R9 e2 0 47;
C C5 c2 k 68n;  R R10 k q 10k;  C C6 q 0 2.2n;  P FLEVEL 0 out q 50k A;  R RL out 0 1M;  OUT out;
)";
// The front of the amplifier with JFETs for its tubes, from the published trace of the small pedal that its builder says is in here.
const char* const kFront = R"(
V VC vc 0 8.8;  IN in;  R R1 in 0 1M;  C C1 in a 100n;  R R2 a g1 220k;  R R3 g1 0 1M;
J Q1 d1 g1 s1 J201;  R R4 s1 0 1k;  R R5 vc d1 13.5k;
C C2 d1 k 22n;  R R6 k n1 470k;  C C3 n1 n2 250p;  P BASS n2 n2 n1 2M B;
C C4 n2 y 470p;  R R7 y g2 470k;  P GAIN 0 g2 n2 1M A;
J Q2 d2 g2 s2 J201;  R R8 s2 0 1k;  C C5 s2 0 10u;  R R9 vc d2 18k;
C C6 d2 g3 22n;  R R10 g3 0 100k;  J Q3 d3 g3 s3 J201;  R R11 s3 0 1k;  C C10 s3 0 10u;  R R12 vc d3 18k;
C C7 d3 z 22n;  P TREBLE z 0 0 250k A;
C C8 d3 q 22n;  R R13 q p 47k;  C C9 p 0 2.2n;
[diode=silicon] D D1 p 0 1N914;  [diode=silicon] D D2 0 p 1N914;
[diode=germanium] D D3 p 0 1N34A;  [diode=germanium] D D4 0 h 1N34A;  [diode=germanium] D D5 h p 1N34A;
P VOLUME 0 out p 100k A;  R RL out 0 1M;  OUT out;
)";

struct HornbeamSide { dsp::Oversampler over; Net::State fuzz, front; dsp::Biquad mids; dsp::OnePole rest; double woken = 0.0; };
class Hornbeam : public Desk<HornbeamSide>
{
    enum { volume, treble, mids, frequency, bass, gain, place, resonance, diode, fuzz, fuzzGain, fuzzLevel, gate };
public:
    Hornbeam() : Desk (describe()) {}
    static EffectInfo describe()
    {
        auto i = behaves ("drive.hornbeam", "Hornbeam Preamp", "Chase Bliss Automatone Preamp MkII",
            "Made together with Benson Amps. All six faders and the four sound buttons of the manual: the JFET front end of a tube amplifier with Gain, Bass, Treble and Volume, the parametric Mids, plus or minus 18 dB from 150 Hz to a little over 4 kHz with three widths, in front of it, behind it or out of the way, two sorts of diodes, and a silicon fuzz with a low input in front of everything, open or gated. "
            "The front end is, in the words of its makers, the one of the Benson Preamp, so it is solved from the published trace of that pedal, as the Alder Preamp here is. The course of Freq follows the pedal the filter comes from: 1250 Hz in the middle. "
            "Not published are the fuzz, the place of the diodes and the widths. The fuzz is our own circuit of two transistors, the diodes stand in front of Volume, the widths are Q 0.55, 1.5 and 4.5. "
            "Fuzz Gain, Fuzz Level and Gate Threshold are trimmers inside the box; here they are dials. Jump only chooses between presets and is left out.",
            { dial ("volume", "Volume", 0, 10, 5.0), dial ("treble", "Treble", 0, 10, 6.0), dial ("mids", "Mids", -18, 18, 4, mr::Unit::decibel), sweep ("freq", "Freq", 150, 4100, 800), dial ("bass", "Bass", 0, 10, 6.0), dial ("gain", "Gain", 0, 10, 2.0),
              picker ("place", "Mids Button", 1, { "Off", "Pre", "Post" }), picker ("q", "Q", 0, { "Low", "Mid", "High" }), picker ("diode", "Diode", 0, { "Off", "Silicon", "Germanium" }), picker ("fuzz", "Fuzz", 0, { "Off", "Open", "Gated" }),
              dial ("fuzz-gain", "Fuzz Gain (inside)", 0, 10, 6.0), dial ("fuzz-level", "Fuzz Level (inside)", 0, 10, 5.0), dial ("gate", "Gate Threshold (inside)", 0, 10, 4.0) });
        i.params[frequency].skew = 0.542f;                         // 1250 Hz in the middle
        return i;
    }
    double tailSeconds() const noexcept override { return 0.6; }

private:
    static constexpr int kFactor = 4;
    void setUp() override
    {
        const double fast = kFactor * rate(); wake_ = 1.0 / (0.009 * fast);
        [[maybe_unused]] bool fine = fuzz_.compile (kFuzz, { { "fuzz", { "open", "gated" } } }) && front_.compile (kFront, { { "diode", { "off", "silicon", "germanium" } } });
        both ([&] (HornbeamSide& s) { s.over.setFactor (kFactor); fine = fuzz_.prepare (fast, s.fuzz) && front_.prepare (fast, s.front) && fine; s.rest.set (rate(), 6.0); }); ok_ = fine;
        kind_ = fuzz_.selector ("fuzz"); clip_ = front_.selector ("diode");
        pots_ = { front_.pot ("VOLUME"), front_.pot ("TREBLE"), front_.pot ("BASS"), front_.pot ("GAIN"), fuzz_.pot ("FGAIN"), fuzz_.pot ("FLEVEL"), fuzz_.pot ("GATE") };
    }
    void tune (bool) noexcept override
    {
        const double at[] { value (volume), value (treble), value (bass), value (gain) }, inside[] { value (fuzzGain), value (fuzzLevel), value (gate) };
        for (size_t k = 0; k < 4; ++k) front_.setPot (pots_[k], 0.1 * at[k]); if (picked (fuzz) > 0) for (size_t k = 0; k < 3; ++k) fuzz_.setPot (pots_[4 + k], 0.1 * inside[k]);
        static constexpr double widths[] { 0.55, 1.5, 4.5 }; const double hz = value (frequency), db = value (mids);
        if (picked (place) > 0) both ([&] (HornbeamSide& s) { s.mids.peak (kFactor * rate(), hz, widths[picked (resonance)], db); });
    }
    void clear (HornbeamSide& s) noexcept override
    {
        s.over.reset(); s.mids.reset(); s.rest.reset(); s.woken = 0.0; front_.setSelector (clip_, picked (diode)); (void) front_.settle (s.front);
        fuzz_.setSelector (kind_, picked (fuzz) == 2 ? 1 : 0); (void) fuzz_.settle (s.fuzz);
    }
    // An op-amp on 9 V.
    static double held (double v) noexcept { return 3.6 * shapes::hard (v / 3.6, 0.12); }
    double run (HornbeamSide& s, double x) noexcept override
    {
        if (! ok_) return x;
        const int where = picked (place); const bool dirt = picked (fuzz) > 0;
        return s.rest.high (s.over.process (kVolts * (std::isfinite (x) ? x : 0.0), [&] (double v)
        {
            v = std::clamp (v, -20.0, 20.0);
            // The fuzz is let in within a few milliseconds: thrown into the middle of a note it would answer with a crack.
            if (dirt) { const double f = fuzz_.process (s.fuzz, v), w = s.woken = std::min (1.0, s.woken + wake_); v += w * w * (3.0 - 2.0 * w) * (f - v); }
            if (where == 1) v = held (s.mids.process (v));
            v = front_.process (s.front, v);
            return where == 2 ? held (s.mids.process (v)) : v;
        })) / kVolts;
    }
    Net fuzz_, front_; std::array<int, 7> pots_ {}; int kind_ = -1, clip_ = -1; double wake_ = 0.001; bool ok_ = false;
};
} // namespace

void addHornbeamPreamp (Registry& r) { enter<Hornbeam> (r); }
} // namespace mr::drive
