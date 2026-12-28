// Three pedals that are more than one circuit, each whole: the Precision Drive with its gate, both sides of the Life Pedal,
// both sides of the Box of Rock. Everything straight between two bends is one matrix (Linear.h), every bend is solved with it.
#include "../../core/CircuitEffect.h"
#include "Desk.h"
#include "Linear.h"
#include "Voice.h"

#include <atomic>

namespace mr::drive
{
namespace
{
constexpr double kVolts = kFullScaleVolts;
double audio (double knob) noexcept   { return circuit::taperFraction (circuit::Taper::audio, 0.1 * knob); }
double reverse (double knob) noexcept { return circuit::taperFraction (circuit::Taper::reverseAudio, 0.1 * knob); }
double within (double v, double most) noexcept { return v > -most ? (v < most ? v : most) : (v <= -most ? -most : 0.0); }     // what is not a number is nothing
// A MOSFET stage at rest with a fixed voltage in front of it: gate and drain stand at senses 1 and 2. Returns what stands at sense 0.
double settle (const Linear& n, Linear::State& s, MosMemory& m, double in) noexcept
{
    n.rest (s, in, 9.0, [&m] (const double* open, const double* falls) { return m.amps = mosAmps (open[1], open[2], falls[1], falls[2]); });
    auto step = n.open (s, in, 9.0); m.gate = n.sensed (step, 1); m.drain = n.sensed (step, 2); auto copy = s; n.close (copy, step, m.amps); return n.sensed (step, 0);
}
EffectInfo solved (EffectInfo i) { i.method = Method::circuit; return i; }

// --- drive.plumbline: Horizon Devices Precision Drive ---------------------------------------------
// The gate. It hears the guitar before the drive makes everything equally loud, and closes behind the output. The knob is one
// movement from "off" to "hard": threshold, slope, depth and speed go together.
class PickGate
{
public:
    void prepare (double fs) noexcept { half_ = std::max (1, (int) (0.012 * fs)); fs_ = fs; reset(); }
    void reset() noexcept             { now_ = before_ = seen_ = 0.0; at_ = 0; db_ = 0.0; gain_ = 1.0; heard_ = 0.0; }
    void set (double knob) noexcept
    {
        const double k = 0.1 * knob; on_ = knob > 0.02; threshold_ = -76.0 + 44.0 * k; slope_ = 0.5 + 11.0 * k * k; depth_ = 20.0 + 80.0 * k;
        opens_ = 1.0 - std::exp (-kEvery / (0.0004 * fs_)); shuts_ = 1.0 - std::exp (-kEvery / ((0.12 * std::pow (0.03, k)) * fs_));
    }
    // The loudest of the last 12 to 24 ms: half a period of the lowest note fits in, so it does not flutter with the string.
    double process (double x) noexcept
    {
        now_ = std::max (now_, std::abs (x));
        if (++at_ >= half_) { at_ = 0; before_ = now_; now_ = 0.0; }
        if (++every_ >= kEvery)
        {
            every_ = 0;
            const double most = std::max (now_, before_); if (most != seen_) { seen_ = most; heard_ = 20.0 * std::log10 (most + 1.0e-7); }
            const double want = ! on_ ? 0.0 : std::max (-depth_, std::min (0.0, slope_ * (heard_ - threshold_)));
            db_ += (want > db_ ? opens_ : shuts_) * (want - db_); if (db_ > -1.0e-4) db_ = 0.0;
            to_ = db_ == 0.0 ? 1.0 : std::pow (10.0, 0.05 * db_);
        }
        return gain_ += 0.2 * (to_ - gain_);
    }
    double db() const noexcept { return db_; }
private:
    static constexpr int kEvery = 8;
    double fs_ = 48000.0, now_ = 0.0, before_ = 0.0, seen_ = 0.0, heard_ = -140.0, db_ = 0.0, gain_ = 1.0, to_ = 1.0, threshold_ = -76.0, slope_ = 1.0, depth_ = 20.0, opens_ = 1.0, shuts_ = 1.0;
    int half_ = 576, at_ = 0, every_ = 0; bool on_ = false;
};

struct PlumbSide { dsp::Oversampler over; Linear::State board; PickGate gate; };
class Plumbline : public Desk<PlumbSide>
{
    enum { volume, drive, attack, bright, gate };
public:
    Plumbline() : Desk (describe()) {}
    static EffectInfo describe()
    {
        auto i = solved (behaves ("drive.plumbline", "Plumbline Drive", "Horizon Devices Precision Drive",
            "The whole pedal: drive and gate in one. From the values of a published rebuild the way from jack to jack is one matrix with the two diodes in it: 27 nF at the input, 4558 with its real bandwidth, the capacitor that Attack picks in the leg of the clipper "
            "(330, 220, 100, 82, 68 and 47 nF; the rebuild has eight, the pedal six, so which six is our reading), the 720 Hz low-pass and the stage of Bright. "
            "The gate is not published. Said is that its knob goes from off to a hard gate that stops feedback at once. Ours hears the guitar in front of the drive and closes behind it; threshold -76 to -32 dBFS, slope, depth and speed move together, and those numbers are ours.",
            { dial ("volume", "Volume", 0, 10, 6), dial ("drive", "Drive", 0, 10, 1.2), picker ("attack", "Attack", 2, { "1", "2", "3", "4", "5", "6" }), dial ("bright", "Bright", 0, 10, 5), dial ("gate", "Gate", 0, 10, 2.5) }));
        return i;
    }
    double tailSeconds() const noexcept override { return 0.3; }
    int   numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Gain"; }
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }

private:
    void setUp() override
    {
        auto& b = board_; b.start(); b.source (1);
        b.c (1, 2, 27.0e-9); b.r (2, 3, 1.0e3); b.r (3, 0, 510.0e3); b.ideal (3, 4, 4); b.c (4, 5, 1.0e-6); b.r (5, 0, 10.0e3);
        b.amp (5, 6, 7, 3.0e6); b.c (6, 7, 47.0e-12); gain_ = b.r (6, 7, 10.0e3); leg_ = b.c (6, 8, 100.0e-9); b.r (8, 0, 1.0e3); b.device (7, 6);
        b.r (7, 9, 1.0e3); b.c (9, 0, 220.0e-9); b.r (9, 0, 10.0e3); b.amp (9, 10, 11, 3.0e6); shine_ = b.pot (9, 12, 10, 5.0e3); b.c (12, 13, 220.0e-9); b.r (13, 0, 220.0); b.r (10, 11, 3.9e3);
        b.c (11, 14, 1.0e-6); b.r (14, 15, 1.0e3); loud_ = b.pot (0, 16, 15, 100.0e3); b.c (16, 17, 100.0e-9); b.r (17, 0, 510.0e3); b.sense (17); b.sense (7, 6);
        b.at (4.0 * rate());
        both ([&] (PlumbSide& s) { s.over.setFactor (4); s.gate.prepare (rate()); });
    }
    void tune (bool) noexcept override
    {
        static constexpr double legs[] { 330.0e-9, 220.0e-9, 100.0e-9, 82.0e-9, 68.0e-9, 47.0e-9 };
        board_.setCap (leg_, legs[picked (attack)] + 120.0e-12); board_.set (gain_, 10.0e3 + 500.0e3 * audio (value (drive)));
        board_.turn (shine_, 5.0e3, 0.1 * value (bright)); board_.turn (loud_, 100.0e3, audio (value (volume))); board_.work(); clip_.fit (board_.falls (1), {});
        both ([&] (PlumbSide& s) { s.gate.set (value (gate)); });
        shown_.store ((float) lowest_, std::memory_order_relaxed); lowest_ = 0.0;
    }
    void clear (PlumbSide& s) noexcept override { s.over.reset(); s.board = {}; s.gate.reset(); }
    double run (PlumbSide& s, double x) noexcept override
    {
        const double open = s.gate.process (x); lowest_ = std::min (lowest_, s.gate.db());
        return open / kVolts * s.over.process (kVolts * x, [&] (double v)
        {
            auto step = board_.open (s.board, within (v, 4.0)); board_.close (s.board, step, clip_.amps (board_.sensed (step, 1)));
            return board_.sensed (step, 0);
        });
    }
    Linear board_; Clipper clip_; int gain_ = 0, leg_ = 0, shine_ = 0, loud_ = 0; double lowest_ = 0.0; std::atomic<float> shown_ { 0.0f };
};

// --- drive.cathedral: EarthQuaker Devices Life Pedal V2 ---------------------------------------------
// A JFET follower with 10 k below it, gate on ground: it runs dry one volt below. PF5102: 10 mA, -1.1 V.
double follower (double gate) noexcept
{
    constexpr double most = 0.010 / (1.1 * 1.1), below = 10.0e3, r = below * most; const double up = gate + 1.1;
    if (up <= 0.0) return 0.0;
    const double u = (std::sqrt (1.0 + 4.0 * r * up) - 1.0) / (2.0 * r); return r * u * u;
}
struct CathedralSide
{
    dsp::Oversampler over; Linear::State front, halves, blend, chip, clip, boost; Curve::Memory emitter, collector, second, higher, chipped; Clipper::Memory diodes; MosMemory lift; dsp::OnePole input, base, coupled; dsp::HalfBand<4> up { 0.18 }, down { 0.18 }; double fed = 0.0, chipBefore = 0.0;
};
class Cathedral : public Desk<CathedralSide>
{
    enum { octave, distortion, filter, amplitude, clipping, magnitude, first, second };
public:
    Cathedral() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return solved (behaves ("drive.cathedral", "Cathedral Distortion", "EarthQuaker Devices Life Pedal V2",
            "The whole pedal in the order of its manual: octave, distortion, boost. From the values of a published rebuild: JFET followers that run dry one volt below ground, an NPN and a PNP transistor that split the wave in two halves and clip each its own way, two germanium diodes that take the higher of the two, "
            "an LM308 with 1 MHz and 0.3 V/us between its rails, three kinds of clipping, a low-pass from 480 Hz to 30 kHz that opens clockwise as the manual says, and the MOSFET stage of the boost, which the pot in front of it loads as in the pedal. "
            "The manual calls the input of the boost 500 k; with the feedback resistor of the rebuild it is lower, and that is what is solved. The jack for a pedal on Octave is a knob here.",
            { dial ("octave", "Octave", 0, 10, 3), dial ("distortion", "Distortion", 0, 10, 3), dial ("filter", "Filter", 0, 10, 6.5), dial ("amplitude", "Amplitude", 0, 10, 5.2),
              picker ("clipping", "Clipping", 2, { "Op-Amp", "Asymmetric", "Symmetric" }), dial ("magnitude", "Magnitude", 0, 10, 5.2), toggle ("octave-distortion", "Octave Distortion", true), toggle ("booster", "Booster", false) }));
    }
    double tailSeconds() const noexcept override { return 0.5; }

private:
    static constexpr double kRest = 4.5;
    void setUp() override
    {
        const double fast = 4.0 * rate(); both ([&] (CathedralSide& s) { s.over.setFactor (4); s.input.set (fast, 1.59); s.base.set (fast, 38.3); s.coupled.set (fast, 1.6); });
        quiet_ = follower (0.0);
        source_.set ([] (double v) { return follower (v) - follower (0.0); }, 6.0);
        // Both transistors of the octave hang on each other without a capacitor: what the base sees gives both halves at once.
        const auto halves = [] (double v, double top, double ohms)
        {
            constexpr double vt = 0.02585, is = 6.0e-15; const double base = 0.818 + v; double lo = 0.0, hi = 9.0 / 24.2e3;
            for (int k = 0; k < 50; ++k) { const double i = 0.5 * (lo + hi); if (2.2e3 * i + vt * std::log1p (i / is) > base) hi = i; else lo = i; }
            const double plate = std::max (9.0 - 22.0e3 * lo, 2.2e3 * lo + 0.08); double a = 0.0, b = top / ohms;                              // collector of the first
            for (int k = 0; k < 50; ++k) { const double i = 0.5 * (a + b); if (top - ohms * i - vt * std::log1p (i / is) < plate) b = i; else a = i; }
            return top - ohms * a; 
        };
        // The emitter of the second, and its collector: the same current through as much resistance, so the one goes up as far as the other goes down, until they meet.
        // What the bases take makes the second half 1.4 % smaller: that much of the straight tone is left between the octaves.
        const double still = halves (0.0, 9.0, 10.0e3);
        const auto emitter = [&] (double v) { return halves (v, (9.0 + 0.1 * still) / 1.1, 10.0e3 / 1.1); };                                 // with the 100 k behind the capacitor beside its own 10 k
        upper_.set ([&] (double v) { return emitter (v) - still; }, 4.0); lower_.set ([&] (double v) { const double up = emitter (v); return 0.986 * std::min (still - up, up - 0.06 - (9.0 - still)); }, 4.0);

        rails_.set ([] (double v) { return 3.5 * shapes::hard (v / 3.5, 0.15); }, 4.1);                                                                    // the output of the chip comes to its end a little softly
        higher_.set ([] (double v) { constexpr double slope = 1.35 * 0.02585; const double x = std::abs (v); return 0.5 * x + slope * (std::log1p (std::exp (-x / slope)) - 0.69314718); }, 12.0);
        auto& h = halves_; h.start(); h.source (1); h.source (2); h.c (1, 3, 100.0e-9); h.r (2, 4, 100.0); h.c (4, 5, 100.0e-9); h.r (3, 6, 100.0e3); h.r (5, 6, 100.0e3); h.r (6, 0, 23.5e3); h.sense (3); h.sense (5); h.at (fast);
        auto& m = blend_; m.start(); m.source (1); m.source (2); m.r (1, 3, 100.0); m.c (3, 4, 1.0e-6); m.r (2, 5, 100.0); m.c (5, 6, 1.0e-6); mix_ = m.pot (4, 7, 6, 50.0e3); m.c (7, 8, 22.0e-9); m.r (8, 0, 1.0e6); m.r (8, 9, 1.0e3); m.c (9, 0, 1.0e-9); m.sense (9); m.at (fast);
        // The LM308: what it can give its own capacitor at most is the slew rate.
        auto& c = chip_; c.start(); c.source (1); c.c (3, 0, kCore); c.r (3, 0, 3.0e5 / (kSlope * kCore)); c.ideal (3, 4, 4); c.c (2, 4, 100.0e-12); gain_ = c.r (2, 4, 100.0e3); c.r (2, 5, 47.0); c.c (5, 0, 2.2e-6); c.r (2, 6, 560.0); c.c (6, 0, 4.7e-6);
        c.device (0, 3); c.sense (4); c.sense (1, 2); c.at (4.0 * fast);
        auto& d = clip_; d.start(); d.source (1); d.c (1, 2, 4.7e-6); d.r (2, 3, 1.0e3); d.device (3, 0); cut_ = d.r (3, 4, 50.0e3); d.c (4, 0, 3.3e-9); d.c (4, 5, 22.0e-9); d.r (5, 0, 1.0e6); d.sense (5); d.sense (3); d.at (2.0 * fast);
        // The boost loads the pot in front of it: its share of the track stands here in series.
        auto& b = boost_; b.start(); b.source (1); b.source (2); feed_ = b.r (1, 3, 1.0e3); b.c (3, 4, 1.0e-6); b.r (4, 6, 1.0); b.r (6, 7, 470.0e3); b.r (6, 0, 470.0e3); b.r (2, 7, 10.0e3); b.r (8, 0, 470.0);
        b.device (7, 8); b.c (7, 9, 10.0e-6); far_ = b.pot (0, 10, 9, 100.0e3); b.r (10, 0, 1.0e6); b.sense (10); b.sense (6, 8); b.sense (7, 8); b.at (fast);
    }
    void tune (bool) noexcept override
    {
        blend_.turn (mix_, 50.0e3, 0.1 * value (octave)); chip_.set (gain_, 1.0 + 100.0e3 * audio (value (distortion))); clip_.set (cut_, 1.5e3 + 100.0e3 * audio (10.0 - value (filter)));
        way_ = std::clamp (value (first), 0.0, 1.0); const bool slept = loud_ <= 0.0; loud_ = std::clamp (value (second), 0.0, 1.0); if (loud_ < 1.0e-4) loud_ = 0.0; share_ = audio (value (amplitude)); const bool mute = ! rings_; rings_ = value (octave) > 1.0e-3;
        if (mute && rings_) both ([this] (CathedralSide& s) { s.halves = {}; s.emitter = upper_.rest(); s.collector = lower_.rest(); s.higher = higher_.rest(); });
        boost_.set (feed_, 1.0e3 + way_ * 100.0e3 * share_ * (1.0 - share_)); boost_.turn (far_, 100.0e3, audio (value (magnitude))); halves_.work(); blend_.work(); chip_.work(); clip_.work(); boost_.work(); if (slept && loud_ > 0.0) both ([this] (CathedralSide& s) { still (s); });       // a side that is off costs nothing and begins from its rest
        // One silicon diode against one with a red LED in series, or against its like.
        static constexpr Diodes like {}, uneven { 2.52e-9, 1.752 * 0.02585, 1.66e-14, 3.652 * 0.02585 }; diodes_.fit (clip_.falls (1), picked (clipping) == 1 ? uneven : like);
    }
    void clear (CathedralSide& s) noexcept override
    {
        s.over.reset(); s.halves = s.blend = s.chip = s.clip = {}; s.input.reset(); s.base.reset(); s.coupled.reset(); s.up.reset(); s.down.reset(); s.emitter = upper_.rest(); s.collector = lower_.rest(); s.second = source_.rest(); s.higher = higher_.rest(); s.chipped = rails_.rest(); s.diodes = {}; s.fed = s.chipBefore = 0.0; still (s);
    }
    void still (CathedralSide& s) noexcept
    {
        (void) settle (boost_, s.boost, s.lift, 0.0);
    }
    double run (CathedralSide& s, double x) noexcept override
    {
        const bool distorts = way_ > 0.0;
        return s.over.process (kVolts * x, [&] (double in)
        {
            in = within (in, 4.4); double v = in;
            if (distorts)
            {
                const double dry = follower (within (s.input.high (in), 5.0)) - quiet_, base = s.base.high (dry);
                double octave = 0.0;
                if (rings_)
                {
                auto h = halves_.open (s.halves, upper_.process (s.emitter, base), lower_.process (s.collector, base)); halves_.close (s.halves, h);
                // Two germanium diodes into one base: the higher of the two halves, the bend between them as wide as their slope.
                const double a = halves_.sensed (h, 0), b = halves_.sensed (h, 1); octave = 0.5 * (a + b) + higher_.process (s.higher, within (a - b, 11.9));
                }
                const double y = blend_.run (s.blend, dry, octave);
                double w[2], z[2]; s.up.up (y, w[0], w[1]);          // chip and diodes at twice the rate of everything else: they have the steepest edges
                for (int half = 0; half < 2; ++half)
                {
                // The chip itself in two steps for each of those: when it leaves its slew rate or its rails has to be told to a part of a microsecond.
                double chip = 0.0; const double from = s.fed, way = 0.5 * (w[half] - from); s.fed = w[half];
                for (int part = 1; part <= 2; ++part)
                {
                    auto c = chip_.open (s.chip, from + part * way); constexpr double most = 0.3e6 * kCore, slope = kSlope * kCore;
                    chip_.close (s.chip, c, chip_.kept (c, 0, -4.1, 4.1, std::clamp (chip_.sensed (c, 1) * slope / (1.0 + chip_.falls (1) * slope), -most, most))); chip += 0.5 * chip_.sensed (c, 0);
                }
                chip = rails_.process (s.chipped, chip);
                const double later = 0.5 * (chip - s.chipBefore); auto d = clip_.open (s.clip, chip - later); s.chipBefore = chip; const double across = clip_.sensed (d, 1);
                const int kind = picked (clipping); clip_.close (s.clip, d, kind == 0 ? 0.0 : diodes_.mean (s.diodes, across + later * clip_.follows (1), across));
                z[half] = source_.process (s.second, clip_.sensed (d, 0));
                }
                v += way_ * (share_ * s.coupled.high (s.down.down (z[0], z[1])) - in);
            }
            if (loud_ <= 0.0) return v / kVolts;
            auto b = boost_.open (s.boost, v, 9.0); boost_.close (s.boost, b, mosMean (s.lift, boost_.sensed (b, 1), boost_.sensed (b, 2), boost_.falls (1), boost_.falls (2)));
            return (v + loud_ * (boost_.sensed (b, 0) - v)) / kVolts;
        });
    }
    static constexpr double kCore = 1.0e-9, kSlope = 2.0 * 3.14159265358979 * 1.0e6;
    Linear halves_, blend_, chip_, clip_, boost_; Clipper diodes_; Curve source_, rails_, upper_, lower_, higher_; int mix_ = 0, gain_ = 0, cut_ = 0, feed_ = 0, far_ = 0; double quiet_ = 0.0, way_ = 1.0, loud_ = 0.0, share_ = 0.0; bool rings_ = true;
};

// --- drive.escarpment: Z.Vex Box of Rock --------------------------------------------------------------
struct EscarpmentSide { dsp::Oversampler over; Linear::State stage[3], boost; MosMemory mos[4]; dsp::OnePole rest; };
class Escarpment : public Desk<EscarpmentSide>
{
    enum { volume, tone, drive, boost, driveOn, boostOn, gain, subs, order };
public:
    Escarpment() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return solved (behaves ("drive.escarpment", "Escarpment Drive", "Z.Vex Box of Rock",
            "The whole pedal: three MOSFET stages in a row, tone, volume, and the fourth behind them that boosts, each side with its switch, the boost after the drive as in the original. From the values of a published trace; every BS170 biases itself from its own drain and is solved in closed form, square law and knee, "
            "so there is no diode and no op-amp in it. Drive and Boost are the resistors under the sources: they move gain and bias together, without the crackle of the original, because our knobs glide. The boost loads the volume pot in front of it, as it does in the box. "
            "Added at the end: Gain and Subs, the two switches of its sister Distortron (the middle positions are our reading of the Box of Rock), and the order of the two sides.",
            { dial ("volume", "Volume", 0, 10, 1), dial ("tone", "Tone", 0, 10, 5), dial ("drive", "Drive", 0, 10, 1.5), dial ("boost", "Boost", 0, 10, 2), toggle ("drive-on", "Drive Switch", true), toggle ("boost-on", "Boost Switch", false),
              picker ("gain", "Gain (added)", 1, { "Low", "Middle", "High" }), picker ("subs", "Subs (added)", 1, { "Tight", "Middle", "Full" }), picker ("order", "Order (added)", 0, { "Drive > Boost", "Boost > Drive" }) }));
    }
    double tailSeconds() const noexcept override { return 0.5; }

private:
    static constexpr double kFed = 5.1e3, kMeg = 1.0e6;
    // Input at 1 through `couple`, gate 3, drain 4, source 5; the supply at 2.
    static int stage (Linear& n, double couple, double below)
    {
        n.start(); n.source (1); n.source (2); n.c (1, 6, couple); const int feed = n.r (6, 3, 1.0); n.r (3, 0, kMeg); n.r (3, 4, kMeg); n.r (2, 4, kFed); const int source = n.r (5, 0, below); n.device (4, 5); (void) feed; return source;
    }
    void setUp() override
    {
        const double fast = 4.0 * rate();
        auto& a = stage_[0]; source_ = stage (a, 100.0e-9, 1.0e3); a.c (4, 7, 22.0e-9); a.r (7, 0, 470.0e3); a.c (7, 0, 470.0e-12); a.sense (4); a.sense (3, 5); a.sense (4, 5);
        auto& b = stage_[1]; b.start(); b.source (1); b.source (2); b.c (1, 6, 22.0e-9); b.r (6, 3, 470.0e3); b.c (6, 3, 470.0e-12); b.r (3, 0, kMeg); b.r (3, 4, kMeg); b.r (2, 4, kFed); b.r (5, 0, 180.0); b.device (4, 5);
        b.c (4, 7, 22.0e-9); load_ = b.r (7, 0, 42.0e3); b.sense (4); b.sense (3, 5); b.sense (4, 5);
        auto& c = stage_[2]; third_ = stage (c, 22.0e-9, 180.0); subs_ = c.c (4, 8, 103.0e-9); c.r (8, 9, 47.0e3); c.c (9, 0, 22.0e-9); c.c (8, 10, 100.0e-9); c.r (10, 0, 82.0e3); tone_ = c.pot (9, 11, 10, 100.0e3);
        c.r (11, 12, 10.0e3); c.c (12, 0, 2.0e-9); c.r (12, 13, 10.0e3); c.c (13, 0, 2.0e-9); loud_ = c.pot (0, 14, 13, 100.0e3); c.r (14, 0, 10.0e6); c.sense (14); c.sense (3, 5); c.sense (4, 5);
        auto& d = last_; boost_ = stage (d, 100.0e-9, 1.0e3); d.set (feed_, 1.0); d.c (4, 7, 11.0e-6); d.r (7, 0, 45.0e3); d.sense (7); d.sense (3, 5); d.sense (4, 5);
        for (auto* n : { &a, &b, &c, &d }) n->at (fast);
        both ([&] (EscarpmentSide& s) { s.over.setFactor (4); s.rest.set (rate(), 2.0); });
    }
    void tune (bool) noexcept override
    {
        static constexpr double under[] { 330.0, 178.75, 1.0 }, takes[] { 67.0e3, 42.0e3, 11.0e3 }, lets[] { 56.0e-9, 103.0e-9, 876.0e-9 };
        const double share = 0.1 * value (volume); const bool dirtSlept = way_ <= 0.0, liftSlept = lift_ <= 0.0; way_ = std::clamp (value (driveOn), 0.0, 1.0); lift_ = std::clamp (value (boostOn), 0.0, 1.0); if (way_ < 1.0e-4) way_ = 0.0; if (lift_ < 1.0e-4) lift_ = 0.0;
        stage_[0].set (source_, 5.0 + 5.0e3 * (1.0 - reverse (value (drive)))); stage_[1].set (load_, takes[picked (gain)]); stage_[2].set (third_, under[picked (gain)]); stage_[2].setCap (subs_, lets[picked (subs)]);
        stage_[2].turn (tone_, 100.0e3, 0.1 * value (tone)); stage_[2].turn (loud_, 100.0e3, share); last_.set (boost_, 5.0 + 5.0e3 * (1.0 - reverse (value (boost))));
        last_.set (feed_, 1.0 + (picked (order) == 0 ? way_ * share * (130.0e3 - 100.0e3 * share) : 0.0)); for (auto& n : stage_) n.work(); last_.work();
        if (dirtSlept && way_ > 0.0) both ([this] (EscarpmentSide& s) { stillDirt (s); }); if (liftSlept && lift_ > 0.0) both ([this] (EscarpmentSide& s) { stillLift (s); });       // a side that is off costs nothing and begins from its rest
    }
    void clear (EscarpmentSide& s) noexcept override
    {
        s.over.reset(); s.rest.reset(); stillDirt (s); stillLift (s); }
    void stillDirt (EscarpmentSide& s) noexcept
    {
        double v = 0.0;
        // Each stage rests on what the one before it gives at rest.
        for (int i = 0; i < 3; ++i) v = settle (stage_[i], s.stage[i], s.mos[i], v);
    }
    void stillLift (EscarpmentSide& s) noexcept
    {
        (void) settle (last_, s.boost, s.mos[3], 0.0);
    }
    static double through (const Linear& n, Linear::State& s, MosMemory& m, double v) noexcept
    {
        auto step = n.open (s, v, 9.0); n.close (s, step, mosMean (m, n.sensed (step, 1), n.sensed (step, 2), n.falls (1), n.falls (2))); return n.sensed (step, 0);
    }
    double run (EscarpmentSide& s, double x) noexcept override
    {
        const bool before = picked (order) == 1;
        const auto dirt = [&] (double v) { if (way_ <= 0.0) return v; const double y = through (stage_[2], s.stage[2], s.mos[2], through (stage_[1], s.stage[1], s.mos[1], through (stage_[0], s.stage[0], s.mos[0], v))); return v + way_ * (y - v); };
        const auto lift = [&] (double v) { if (lift_ <= 0.0) return v; const double y = through (last_, s.boost, s.mos[3], v); return v + lift_ * (y - v); };
        return s.rest.high (s.over.process (kVolts * x, [&] (double v) { v = within (v, 9.0); return before ? dirt (lift (v)) : lift (dirt (v)); })) / kVolts;
    }
    Linear stage_[3], last_; int source_ = 0, load_ = 0, third_ = 0, subs_ = 0, tone_ = 0, loud_ = 0, boost_ = 0, feed_ = 0; double way_ = 1.0, lift_ = 0.0;
};
} // namespace

void addPlumblineDrive (Registry& r)      { enter<Plumbline> (r); }
void addCathedralDistortion (Registry& r) { enter<Cathedral> (r); }
void addEscarpmentDrive (Registry& r)     { enter<Escarpment> (r); }
} // namespace mr::drive
