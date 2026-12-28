// A whole workstation in one box: an op-amp fuzz, and beside it a small digital engine that is an echo with four heads, or a flanger that turns into a
// rotary speaker, or a phaser that turns into a vibe. Either half may come first.
//
//   Fuzz    solved from the values of a published trace of its maker's other fuzz with the same circuit (three knobs and the same three-way switch):
//             TL074, eleven times from 15 Hz up                                       straight, then the supply
//             a low-pass of the second order at 1.56 kHz that lifts 3.7 times         straight, then the supply
//             an inverter with two red LEDs in its loop; Fuzz is the resistance in front, down to 220 ohms, where 1 uF lets only 720 Hz and up through
//             two filters with the Filter pot across them; the switch hangs 3.9k (Flat), nothing (Full) or 1.5k (Scoop) under the upper one
//   Echo    four heads at even steps round a drum, twelve programs as printed on the maker's card, repeats from all heads that play
//   Flange / Rotary, Phase / U-Vibe    Blend goes from the one to the other, as the card says; both hear the same oscillator, so what lies between is one movement
//
// The inside of the digital half is not published. Its filters, times and depths are ours.
#include "../drive/Desk.h"
#include "../drive/Linear.h"
#include "../drive/Voice.h"
#include "../../core/CircuitEffect.h"

#include <array>
#include <bit>

namespace mr::fuzz
{
namespace
{
using drive::Linear; using drive::Curve; using drive::Clipper; using drive::Ramp;

constexpr double kLoopStart = 0.030, kLoopEnd = 0.250;               // seconds from one head to the next at both ends of Time
constexpr int kHeads = 4, kPrograms = 12, kLook = 16;                 // samples between two looks at what moves
constexpr std::array<int, kPrograms> kProgram { 1, 2, 4, 8, 1 | 2, 2 | 4, 4 | 8, 1 | 4, 2 | 8, 1 | 2 | 4, 2 | 4 | 8, 15 };  // the maker's table, head 1 is the first bit

// A value that is worked out now and then and walks there in between.
struct Walk
{
    double now = 0.0, step = 0.0;
    void to (double x) noexcept   { step = (x - now) / kLook; }
    void snap (double x) noexcept { now = x; step = 0.0; }
    double next() noexcept        { return now += step; }
};
// First-order all-pass whose place moves with every sample: k = (1 - w) / (1 + w), w = tan (pi f / fs).
struct Turn { double s = 0.0; double next (double x, double k) noexcept { const double y = s - k * x; s = x + k * y; return y; } };

struct Side
{
    // fuzz
    dsp::Oversampler over; Linear::State in, lift, tone; Curve::Memory first, second; double before = 0.0, inFront = 0.0, beside = 0.0;
    // what glides: levels, blend, how much is fed back, the two foot switches
    Ramp fuzzOn, modOn, level, blend, back; std::array<Ramp, kHeads> head;
    // the digital half
    dsp::DelayLine drum, flange, horn, bass; Walk span, sweep, front, rear, low, louder, behind, deeper, throb; std::array<Walk, 5> place;
    std::array<Turn, 4> four, cells; dsp::OnePole loopLow, loopHigh, bump, wetLow, flangeLow, split1, split2, box;
    double held = 0.0, fed = 0.0, turning = 0.0, slowTurning = 0.0, phase = 0.0, slow = 0.0, wow = 0.0, flutter = 0.0, light = 0.5, rateHorn = 0.0, rateBass = 0.0, period = 0.0; int look = 0;
};

class Penumbra : public drive::Desk<Side>
{
    enum { level, blend, depth, speed, mode, filter, amount, volume, middle, modOn, fuzzOn, order };
    enum { flangeRotary, echo, phaseVibe };
public:
    Penumbra() : Desk (describe()) {}
    static EffectInfo describe()
    {
        using namespace drive;
        auto i = behaves ("fuzz.penumbra", "Penumbra", "Keeley Dark Side Workstation",
            "The whole pedal: fuzz, echo and modulation, both foot switches, and the switch of the later version that puts either half first. The fuzz is solved from the values of a published trace of the maker's Rotten Apple, which he calls the same root and which has the same knobs and the same three-way switch; that the values in this box are the same is our assumption. "
            "Both pages of the maker's card were read: the twelve programs with their heads at even steps, what Blend, Depth and Rate do in each position, Flanger to Rotary and Phaser to U-Vibe. As on the pedal three knobs have two names each, and the card calls the two modulations Rotary and Vibe mode. "
            "He describes the echo as a magnetic drum with many small filters and a very slight movement, the flanger as an Electric Lady, the phaser as four stages and the vibe as deep. Nothing says how the program does it, so times (last head 0.12 to 1 s), filters, sweeps and rates are ours. "
            "Level lifts the repeats beside the dry signal, or the whole of the modulation. The jacks for an expression pedal and an insert are left out.",
            { dial ("level", "Mod Level", 0, 10, 4), dial ("blend", "Blend / Head", 0, 10, 5.4), dial ("depth", "Depth / Time", 0, 10, 4.5), dial ("rate", "Rate / Feedback", 0, 10, 3.5),
              picker ("mode", "Mode", 1, { "Rotary", "Delay", "Vibe" }),
              dial ("filter", "Filter", 0, 10, 4), dial ("fuzz", "Fuzz", 0, 10, 5), dial ("volume", "Fuzz Level", 0, 10, 4.5), picker ("mid", "Fuzz Mid", 1, { "Flat", "Full", "Scoop" }),
              toggle ("mod", "Mod", true), toggle ("fuzz-on", "Fuzz On", true), picker ("order", "Order", 0, { "Fuzz > Mod", "Mod > Fuzz" }) });
        i.category = "Fuzz";
        return i;
    }
    double tailSeconds() const noexcept override { return 12.0; }

private:
    static constexpr int kOver = 4, kFine = 3;

    void setUp() override
    {
        const double fast = kOver * rate();
        // TL074 between 8.7 V and ground, bias in the middle: it comes 1.1 V near the upper and 1.4 V near the lower one.
        supply_.set ([] (double x) { const double room = x >= 0.0 ? 3.25 : 2.95, a = std::abs (x) / room; return std::copysign (room * (a < 0.8 ? a : 0.8 + 0.2 * std::tanh ((a - 0.8) / 0.2)), x); }, 60.0);
        { auto& n = in_; n.start(); n.source (1); n.c (1, 2, 10.0e-9); n.r (2, 0, 235.0e3); n.ideal (2, 3, 4); n.r (3, 4, 220.0e3); n.r (3, 5, 22.0e3); n.c (5, 0, 470.0e-9); n.sense (4); n.at (fast); n.work(); }
        { auto& n = lift_; n.start(); n.source (1); n.r (1, 2, 10.0e3); n.c (2, 5, 4.7e-9); n.r (2, 3, 47.0e3); n.c (3, 0, 4.7e-9); n.ideal (3, 4, 5); n.r (4, 5, 15.0e3); n.r (4, 6, 5.6e3); n.c (6, 0, 10.0e-6); n.sense (5); n.at (fast); n.work(); }
        // The inverter: 1 uF and the Fuzz pot in front, 100k, 330 pF and the LEDs in its loop, by the trapezoidal rule.
        charge_ = 0.5 / (kFine * fast * 1.0e-6); loop_ = 2.0 * kFine * fast * 330.0e-12; falls_ = 1.0 / (1.0 / 100.0e3 + loop_);
        leds_.fit (falls_, { 2.8e-19, 1.9 * 0.02585, 2.8e-19, 1.9 * 0.02585 });
        { auto& n = tone_; n.start(); n.source (1); n.c (1, 2, 1.0e-6); n.r (2, 3, 5.6e3); n.c (3, 0, 100.0e-9); n.c (1, 4, 100.0e-9); under_ = n.r (4, 0, 27.0e3); pan_ = n.pot (3, 5, 4, 10.0e3); n.c (5, 6, 1.0e-6); loud_ = n.pot (0, 7, 6, 50.0e3); n.r (7, 0, 1.0e6); n.sense (7); n.at (fast); }
        both ([&] (Side& s)
        {
            s.over.setFactor (kOver);
            s.drum.prepare ((int) (1.08 * rate())); s.flange.prepare ((int) (0.020 * rate())); s.horn.prepare ((int) (0.006 * rate())); s.bass.prepare ((int) (0.006 * rate()));
            s.loopLow.set (rate(), 4300.0); s.loopHigh.set (rate(), 95.0); s.bump.set (rate(), 210.0); s.wetLow.set (rate(), 6200.0); s.flangeLow.set (rate(), 8500.0);
            s.split1.set (rate(), 800.0); s.split2.set (rate(), 800.0); s.box.set (rate(), 5200.0);
        });
        motor_ = 1.0 - std::exp (-1.0 / (0.110 * rate()));
    }

    int program() const noexcept { return std::clamp ((int) (0.1 * value (blend) * kPrograms), 0, kPrograms - 1); }
    void tune (bool now) noexcept override
    {
        // Fuzz is a resistance that goes away.
        feed_ = 1.0 / (221.0 + 100.0e3 * (1.0 - 0.1 * value (amount)) + charge_);
        tone_.set (under_, picked (middle) == 0 ? 1.0 / (1.0 / 27.0e3 + 1.0 / 3.9e3) : picked (middle) == 1 ? 27.0e3 : 1.0 / (1.0 / 27.0e3 + 1.0 / 1.5e3));
        tone_.turn (pan_, 10.0e3, 0.1 * value (filter)); tone_.turn (loud_, 50.0e3, circuit::taperFraction (circuit::Taper::audio, 0.1 * value (volume))); tone_.work();

        const double far = 0.1 * value (depth), quick = 0.1 * value (speed);
        depth_ = far; span_ = kLoopStart * std::pow (kLoopEnd / kLoopStart, far) * rate();
        hz_ = 0.10 * std::pow (80.0, quick);
        const int heads = kProgram[(size_t) program()], n = std::popcount ((unsigned) heads);
        // All heads that play are fed back together: more of them run away sooner, as on the machines with a drum, but not four times as soon.
        const double fed = 1.12 * quick * std::pow ((double) n, -0.75), g = 0.2 * value (level);
        const auto foot = [] (double v) { return v < 1.0e-4 ? 0.0 : v > 0.9999 ? 1.0 : v; };
        both ([&] (Side& s)
        {
            const auto go = [now] (Ramp& r, double x) { r.to (x, kInterval, now); };
            go (s.fuzzOn, foot (value (fuzzOn))); go (s.modOn, foot (value (modOn))); go (s.level, g * g); go (s.blend, 0.1 * value (blend)); go (s.back, fed);
            for (int h = 0; h < kHeads; ++h) go (s.head[(size_t) h], (heads >> h & 1) != 0 ? std::pow ((double) n, -0.35) : 0.0);
        });
    }
    void clear (Side& s) noexcept override
    {
        s.over.reset(); s.in = {}; s.lift = {}; s.tone = {}; s.first = s.second = supply_.rest(); s.before = s.inFront = s.beside = 0.0;
        for (auto* d : { &s.drum, &s.flange, &s.horn, &s.bass }) d->reset();
        for (auto* f : { &s.loopLow, &s.loopHigh, &s.bump, &s.wetLow, &s.flangeLow, &s.split1, &s.split2, &s.box }) f->reset();
        for (auto& a : s.four) a = {}; for (auto& a : s.cells) a = {};
        s.held = span_; s.fed = s.phase = s.slow = s.wow = s.flutter = s.turning = s.slowTurning = 0.0; s.light = 0.5; s.rateHorn = s.rateBass = hz_; s.look = 0;
        look (s, true);
    }

    double fuzz (Side& s, double x) const noexcept
    {
        return s.over.process (kFullScaleVolts * std::clamp (x, -4.0, 4.0), [&] (double v)
        {
            v = supply_.process (s.first, in_.run (s.in, v));
            v = supply_.process (s.second, lift_.run (s.lift, v));
            // With Fuzz far up the LEDs are reached in no time: that one stage takes four small steps, and what goes on is their mean.
            const double by = (v - s.before) / kFine; double sum = 0.0, u = s.before; s.before = v;
            for (int i = 0; i < kFine; ++i)
            {
                // The capacitor in front as a resistor with a source, the one in the loop as well; the inverting input stands still.
                u += by; const double amps = (u - s.inFront) * feed_; s.inFront += 2.0 * charge_ * amps;
                const double open = (amps + s.beside) * falls_, across = std::abs (open) < 0.9 ? open : open - falls_ * leds_.amps (open);
                s.beside = 2.0 * loop_ * across - s.beside; sum -= across;
            }
            return tone_.run (s.tone, sum / kFine);
        }) / kFullScaleVolts;
    }

    // Once in a while: oscillators, and where everything that moves has to be by the next time.
    void look (Side& s, bool now) noexcept
    {
        const double pace = kLook / rate(), turn = 2.0 * dsp::kPi; const auto go = [now] (Walk& w, double x) { if (now) w.snap (x); else w.to (x); };
        const auto round = [] (double& p, double by) { p += by; p -= std::floor (p); };
        const auto hold = [&] (double hz) { const double w = std::tan (dsp::kPi * std::clamp (hz, 5.0, 0.45 * rate()) / rate()); return (1.0 - w) / (1.0 + w); };
        if (mode_() == echo)
        {
            // An idler that is not quite round and a drum that is not quite centred: a thousandth, no more.
            round (s.wow, 1.17 * pace); round (s.flutter, 6.3 * pace);
            go (s.span, 1.0 + 0.0009 * std::sin (turn * s.wow) + 0.00025 * std::sin (turn * s.flutter)); return;
        }
        if (mode_() == phaseVibe)
        {
            round (s.phase, hz_ * pace);
            const double tri = s.phase < 0.5 ? 4.0 * s.phase - 1.0 : 3.0 - 4.0 * s.phase;
            // Four equal stages, 180 Hz to 2.6 kHz at the most, even in octaves.
            go (s.place[0], hold (684.0 * std::exp2 (1.93 * depth_ * tri)));
            // A lamp behind four cells: quick to brighten, slow to fade, and a cell that answers in decades.
            const double bright = std::pow (0.5 + 0.5 * depth_ * std::sin (turn * s.phase), 1.6), lag = bright > s.light ? 0.013 : 0.048; if (now) s.light = bright; else s.light += (1.0 - std::exp (-pace / lag)) * (bright - s.light);
            const double ohms = 5.0e3 * std::pow (46.0, 1.0 - s.light); static constexpr double farads[] { 15.0e-9, 220.0e-9, 470.0e-12, 4.7e-9 };
            for (size_t i = 0; i < 4; ++i) go (s.place[i + 1], hold (1.0 / (turn * ohms * farads[i])));
            go (s.throb, 1.0 + 0.45 * depth_ * (s.light - 0.42)); return;
        }
        // The flanger takes four times as long as the speaker for its way.
        round (s.slow, 0.25 * hz_ * pace); const double tri = s.slow < 0.5 ? 4.0 * s.slow - 1.0 : 3.0 - 4.0 * s.slow;
        // A clock that runs evenly, so the delay lingers at its long end: 0.7 to 9 ms at the most.
        const double quickest = 1.0 / 0.0007, slowest = 1.0 / 0.0090, centre = 1.0 / 0.0025, clock = tri > 0.0 ? centre + depth_ * tri * (quickest - centre) : centre + depth_ * tri * (centre - slowest);
        go (s.sweep, rate() / clock);
        // Horn and drum take their time to follow the knob.
        const auto follow = [&] (double& have, double want, double seconds) { have += (1.0 - std::exp (-pace / seconds)) * (want - have); };
        follow (s.rateHorn, hz_, 0.45); follow (s.rateBass, 0.86 * hz_, 1.6); round (s.turning, s.rateHorn * pace); round (s.slowTurning, s.rateBass * pace);
        const double a = turn * s.turning, b = turn * s.slowTurning, ms = 0.001 * rate();
        go (s.front, ms * (1.30 + 0.42 * depth_ * std::sin (a))); go (s.rear, ms * (1.75 - 0.42 * depth_ * std::sin (a))); go (s.low, ms * (1.10 + 0.30 * depth_ * std::sin (b)));
        go (s.louder, 1.0 - 0.55 * depth_ * (0.5 - 0.5 * std::cos (a))); go (s.behind, 0.55 * (1.0 - 0.55 * depth_ * (0.5 + 0.5 * std::cos (a)))); go (s.deeper, 1.0 - 0.38 * depth_ * (0.5 - 0.5 * std::cos (b)));
    }
    int mode_() const noexcept { return picked (mode); }

    double modulated (Side& s, double x) noexcept
    {
        if (--s.look < 0) { s.look = kLook - 1; look (s, false); }
        const double gain = s.level.next(), way = s.blend.next(), back = s.back.next();
        if (mode_() == echo)
        {
            for (auto& h : s.head) h.next();
            s.held += motor_ * (span_ - s.held);
            const double step = s.held * s.span.next(); double heard = 0.0;
            for (int h = 0; h < kHeads; ++h) if (const double g = s.head[(size_t) h].value(); g > 1.0e-5) heard += g * s.drum.read (step * (h + 1));
            // What goes round again: a little less at both ends, a little more at the turn of the drum, and a layer that takes only so much.
            double again = s.loopLow.low (heard); again -= s.loopHigh.low (again); again += 0.22 * s.bump.low (again);
            const double sum = x + back * again; s.drum.push (0.9 * std::tanh (sum / 0.9));
            return x + gain * s.wetLow.low (heard) * 1.15;
        }
        if (mode_() == phaseVibe)
        {
            const double k = s.place[0].next(); double p = x + 0.18 * s.fed; for (auto& a : s.four) p = -a.next (p, k); s.fed = p;
            double v = x; for (size_t i = 0; i < 4; ++i) v = -s.cells[i].next (v, s.place[i + 1].next());
            const double phaser = 0.72 * (x + p), vibe = 0.75 * s.throb.next() * (x + 0.96 * v);
            return gain * (phaser + way * (vibe - phaser));
        }
        const double t = s.flange.read (std::max (1.0, s.sweep.next())), w = s.flangeLow.low (t); s.flange.push (x + 0.45 * w);
        const double flanger = 0.62 * (x + 0.88 * w);                          // in phase: the bass stays
        const double low = s.split2.low (s.split1.low (x)); s.horn.push (x - low); s.bass.push (low);
        const double horn = s.louder.next() * s.horn.read (s.front.next()) + s.behind.next() * s.horn.read (s.rear.next());
        const double rotary = s.box.low (1.05 * horn) * 0.72 + 0.13 * horn + 0.92 * s.deeper.next() * s.bass.read (s.low.next());
        return gain * (flanger + way * (rotary - flanger));
    }

    double run (Side& s, double x) noexcept override
    {
        x = x > -8.0 ? (x < 8.0 ? x : 8.0) : (x <= -8.0 ? -8.0 : 0.0);        // what is not a number is nothing
        const double f = s.fuzzOn.next(), m = s.modOn.next();
        const auto a = [&] (double z) { return f > 0.0 ? z + f * (fuzz (s, z) - z) : z; };
        const auto b = [&] (double z) { return m > 0.0 ? z + m * (modulated (s, z) - z) : z; };
        return picked (order) == 0 ? b (a (x)) : a (b (x));
    }

    Curve supply_; Linear in_, lift_, tone_; Clipper leds_; double feed_ = 1.0e-5, charge_ = 1.0, loop_ = 1.0, falls_ = 1.0; int under_ = 0, pan_ = 0, loud_ = 0;
    double motor_ = 0.01, span_ = 4800.0, depth_ = 0.5, hz_ = 1.0;
};
} // namespace

void addPenumbra (Registry& r) { drive::enter<Penumbra> (r); }
} // namespace mr::fuzz
