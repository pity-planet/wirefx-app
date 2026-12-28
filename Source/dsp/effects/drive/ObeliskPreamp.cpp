// drive.obelisk: Darkglass Microtubes B7K V2, whole: the driven side beside a clean one, and the equaliser of the second version with its two frequency switches.
//
// What this one is built around is how its grit follows the pick and lets go. The clipper is one inverter of a CD4049UB, used as an amplifier: both of its transistors conduct at rest and
// draw some milliamperes, and the chip hangs on the battery behind a resistor. Here that resistor has a capacitor behind it, and the voltage of the chip is something that moves:
//
//   at rest      both transistors conduct, and the chip has pulled itself down to 5.3 V.
//   the stroke   the output slams from end to end, so one of the two is always shut and the current stops. For the first moment the note is held between ground and the old 5.3 V, small and dense;
//                then the capacitor fills and the note opens up.
//   letting go   the note falls back into the middle, the current comes back and pulls the chip down again: what follows a stroke is louder for a moment.
//
// Grunt is the capacitor on the way into the inverter. Attack takes highs away right there, with more capacitor across it, so that it gives them up itself. It cannot add any there: the
// inverter has no gain left to give. So it adds them in front of Drive, with 220 pF over the 470k that lead there, where the rebuild has them. The two transistors, the way in, the way back and
// the rail are solved together at every step.
//
// Known: the parts around the inverter (6.8k, 330k and 220 pF, 1k to the battery, 4.7, 47 and 220 nF), the stage in front of it and the low-passes behind it, from a published rebuild of this
// preamp; Clean at unity, the names, ranges and frequencies of the equaliser from the manual of the V2. Ours: the capacitor behind the 1k and so the time of all this, the law of the two
// transistors, where Attack cuts and how much, the width of the four bands.
#include "../../core/CircuitEffect.h"
#include "Desk.h"
#include "Linear.h"

#include <algorithm>
#include <cmath>

namespace mr::drive
{
namespace
{
constexpr double kVolts = kFullScaleVolts, kBattery = 9.0, kToBattery = 1.0e3, kRailFarads = 150.0e-6;
double within (double v, double most) noexcept { return v > -most ? (v < most ? v : most) : (v <= -most ? -most : 0.0); }     // what is not a number is nothing

// A transistor as the difference of what its two ends let through, one smooth law from shut to fully open: `open` volts of the gate above its threshold, `across` volts from end to end.
struct Flow { double amps, byGate, byDrain; };
Flow channel (double strength, double open, double across) noexcept
{
    constexpr double soft = 0.09; const auto end = [] (double v, double& slope) { const double x = v / (2.0 * soft); if (x > 30.0) { slope = v; return 0.5 * v * v; } const double e = std::exp (x), l = std::log1p (e); slope = 2.0 * soft * l * e / (1.0 + e); return 2.0 * soft * soft * l * l; };
    double a, b; const double in = end (open, a), out = end (open - across, b), more = 1.0 + 0.02 * std::max (across, 0.0); return { strength * (in - out) * more, strength * (a - b) * more, strength * b * more + 1.0e-7 };
}

struct ObeliskSide
{
    dsp::Oversampler over; Linear::State front, notch, lift, after; dsp::Biquad low, lowMid, highMid, treble; dsp::OnePole rest;
    double source = 0.0, swing = 0.0;                                       // of the stage in front
    double out = 3.0, rail = 5.0, grunt = 0.0, back = 0.0, flow = 0.0;   // of the inverter: volts at its output and at the chip; across Grunt and the way back, and what flows there
};
class Obelisk final : public Desk<ObeliskSide>
{
    enum { blend, level, drive, low, lowMid, highMid, treble, grunt, attack, lowMidAt, highMidAt };
public:
    Obelisk() : Desk (describe()) {}
    static EffectInfo describe()
    {
        const auto db = [] (const char* id, const char* name) { return dial (id, name, -12, 12, 0, mr::Unit::decibel); };
        return behaves ("drive.obelisk", "Obelisk Bass Preamp", "Darkglass Microtubes B7K V2",
            "Drive, blend and equaliser in one, as in the pedal. Its clipper is one CMOS inverter used as an amplifier, solved with its two transistors, its way back and its own supply: at rest the chip draws current and pulls itself down, a hard stroke stops that current, so the note starts small and dense and opens up, and closes again when it is let go. Parts around it, the stage in front and the low-passes follow a published rebuild of this preamp. The capacitor that gives the supply its time is ours. Attack adds highs in front of Drive, as in the rebuild, and takes them away at the inverter itself, which is ours. "
            "Clean stays at unity and only the driven side has a level, as the manual says. The equaliser is built to the manual: 12 dB either way at 100 Hz and 5 kHz, at 500 Hz or 1 kHz and at 1.5 or 3 kHz by the two switches of this version; how wide its bands are is ours. The parallel and the balanced output carry nothing of their own and are left out.",
            { dial ("blend", "Blend", 0, 10, 5), dial ("level", "Level", 0, 10, 7), dial ("drive", "Drive", 0, 10, 4), db ("low", "Low"), db ("low-mid", "Low Mids"), db ("high-mid", "Hi Mids"), db ("treble", "Treble"),
              picker ("grunt", "Grunt", 1, { "Thin", "Raw", "Fat" }), picker ("attack", "Attack", 1, { "Cut", "Flat", "Boost" }), picker ("low-mid-at", "Low Mids Switch", 1, { "500 Hz", "1 kHz" }), picker ("high-mid-at", "Hi Mids Switch", 1, { "1.5 kHz", "3 kHz" }) });
    }
    double tailSeconds() const noexcept override { return 0.4; }

private:
    // The J201 with a J201 above it: the law of a junction transistor, 0.6 mA and -0.8 V.
    static Flow jfet (double gate, double drain) noexcept
    {
        constexpr double most = 6.0e-4 / 0.64, rise = 0.01; const double open = std::min (gate, 0.5) + 0.8;
        if (open <= 0.0) return { 1.0e-12 * drain, 0.0, 1.0e-12 };
        const double more = 1.0 + rise * drain; if (drain >= open) return { most * open * open * more, 0.0, most * open * open * rise };
        const double flat = most * drain * (2.0 * open - drain); return { flat * more, 0.0, 2.0 * most * (open - drain) * more + flat * rise };
    }
    static Flow upper (double in, double out, double rail) noexcept { return channel (kUp, rail - in - 1.5, rail - out); }
    static Flow lower (double in, double out) noexcept              { return channel (kDown, in - 1.5, out); }

    void setUp() override
    {
        const double fast = 4.0 * rate();
        auto& f = front_; f.start(); f.source (1); f.c (1, 2, 100.0e-9); f.r (2, 0, 1.0e6); f.r (2, 3, 10.0e3); f.ideal (3, 4, 4); f.c (4, 5, 1.0e-9); f.r (5, 6, 100.0e3); f.r (6, 0, 1.0e6); f.sense (4); f.sense (6);
        // Everything that hangs on the drain; the gate of the upper transistor follows its source through 22 nF.
        auto& n = notch_; n.start(); n.source (20); n.device (1, 0); n.c (1, 2, 22.0e-9); n.r (2, 0, 500.0e3); n.r (1, 3, 200.0e3); n.c (1, 4, 22.0e-9); n.r (4, 0, 6.8e3); n.c (4, 5, 22.0e-9); n.r (5, 0, 22.0e3); n.c (5, 3, 22.0e-9);
        n.r (3, 6, 470.0e3); edge_ = n.c (3, 6, kNoEdge); n.r (6, 0, 470.0e3); n.c (6, 7, 100.0e-9); n.r (7, 0, 1.0e6); n.r (20, 0, 1.0e6); n.sense (7); n.sense (1); n.sense (2, 1);
        auto& l = lift_; l.start(); l.source (1); l.amp (1, 2, 3, 3.0e6); l.device (Linear::carrier(), 0); leg_ = l.r (2, 0, 4.3e3); l.r (2, 3, 330.0e3); l.c (2, 3, 47.0e-12); l.sense (3);
        auto& a = after_; a.start(); a.source (1); a.source (2); a.c (1, 3, 2.2e-6); a.r (3, 4, 10.0e3); a.r (4, 0, 1.0e6); a.ideal (4, 5, 5); a.r (5, 6, 100.0e3); a.c (6, 0, 22.0e-9); a.r (6, 7, 33.0e3); a.c (5, 7, 680.0e-12);
        a.r (7, 8, 10.0e3); a.c (8, 9, 1.0e-9); a.r (8, 10, 22.0e3); a.c (10, 0, 1.0e-9); a.ideal (10, 9, 9); a.r (9, 11, 22.0e3); a.c (11, 12, 2.2e-9); a.r (11, 13, 47.0e3); a.c (13, 0, 1.0e-9); a.ideal (13, 12, 12);
        loud_ = a.pot (0, 14, 12, 100.0e3); mix_ = a.pot (2, 15, 14, 100.0e3); a.sense (15);
        for (auto* p : { &front_, &notch_, &lift_, &after_ }) p->at (fast);
        double lo = 0.0, hi = 0.8; for (int k = 0; k < 50; ++k) { const double v = 0.5 * (lo + hi); (jfet (-v, 4.5).amps * 3.3e3 > v ? lo : hi) = v; } under_ = 0.5 * (lo + hi); drain_ = 4.5 + under_;
        idle_ = jfet (-under_, drain_ - under_).amps - jfet (-under_, 9.0 - drain_).amps;
        // The inverter with its output on its input: both carry the same, and the chip has fallen by what that costs in the resistor.
        double least = 0.0, most = kBattery; for (int k = 0; k < 60; ++k)
        {
            const double v = 0.5 * (least + most), amps = lower (v, v).amps, rail = kBattery - kToBattery * amps; (rail > v && upper (v, v, rail).amps > amps ? least : most) = v;
        }
        middle_ = 0.5 * (least + most); still_ = kBattery - kToBattery * lower (middle_, middle_).amps; half_ = 2.0 * fast;
        both ([&] (ObeliskSide& s) { s.over.setFactor (4); s.rest.set (rate(), 2.0); });
    }
    void tune (bool) noexcept override
    {
        static constexpr double bass[] { 4.7e-9, 51.7e-9, 224.7e-9 }, across[] { 1.1e-9, 220.0e-12, 220.0e-12 };
        const double turn = 0.1 * value (drive), taper = circuit::taperFraction (circuit::Taper::reverseAudio, turn);
        lift_.set (leg_, 4.3e3 + 100.0e3 * (1.0 - taper)); after_.turn (loud_, 100.0e3, circuit::taperFraction (circuit::Taper::audio, 0.1 * value (level))); after_.turn (mix_, 100.0e3, 0.1 * value (blend)); notch_.setCap (edge_, picked (attack) == 2 ? 220.0e-12 : kNoEdge); for (auto* p : { &front_, &notch_, &lift_, &after_ }) p->work();
        gruntKept_ = 1.0 / (half_ * bass[picked (grunt)]); gruntFlow_ = 1.0 / (6.8e3 + gruntKept_);
        backFlow_ = half_ * across[picked (attack)];
        both ([&] (ObeliskSide& s)
        {
            // The shelves reach their 12 dB at the frequency of the manual, so they turn at more than twice that and at less than half of it.
            s.low.lowShelf (rate(), 230.0, 0.7, 1.02 * value (low)); s.lowMid.peak (rate(), picked (lowMidAt) == 0 ? 500.0 : 1000.0, 0.9, value (lowMid)); s.highMid.peak (rate(), picked (highMidAt) == 0 ? 1500.0 : 3000.0, 0.9, value (highMid)); s.treble.highShelf (rate(), 2300.0, 0.7, 1.02 * value (treble));
        });
    }
    void clear (ObeliskSide& s) noexcept override
    {
        s.over.reset(); s.rest.reset(); s.front = s.notch = s.lift = s.after = {}; for (auto* q : { &s.low, &s.lowMid, &s.highMid, &s.treble }) q->reset();
        s.source = s.swing = 0.0; s.out = middle_; s.rail = still_; s.grunt = -middle_; s.back = s.flow = 0.0;
    }
    // One step of the inverter: volts in from the stage before, volts out. `in` follows from `out` along a straight line, so one equation is left: what the upper transistor brings, the lower one and the way back take.
    double invert (ObeliskSide& s, double push) const noexcept
    {
        const double way = 1.0 / 330.0e3 + backFlow_, all = gruntFlow_ + way, from = (gruntFlow_ * (push - s.grunt) - (backFlow_ * s.back + s.flow)) / all, share = way / all;
        double out = s.out, least = -0.5, most = kBattery + 0.5, in = 0.0, brought = 0.0;
        for (int k = 0; k < 24; ++k)
        {
            in = from + share * out; double slope = share; if (in > s.rail + 0.6) { in = s.rail + 0.6; slope = 0.0; } else if (in < -0.6) { in = -0.6; slope = 0.0; }        // the diodes of the chip
            const Flow up = upper (in, out, s.rail), down = lower (in, out); brought = up.amps; const double left = up.amps - down.amps - way * (out - in) + backFlow_ * s.back + s.flow, by = left / (up.byGate * slope + up.byDrain + down.byGate * slope + down.byDrain + way * (1.0 - slope));
            (left > 0.0 ? least : most) = out; const double next = out + by, to = next > least && next < most ? next : 0.5 * (least + most); const bool done = std::abs (to - out) < 1.0e-6; out = to; if (done) break;
        }
        in = std::clamp (from + share * out, -0.6, s.rail + 0.6); s.out = out;
        s.grunt += 2.0 * gruntKept_ * gruntFlow_ * (push - s.grunt - in);
        const double flow = backFlow_ * (out - in - s.back) - s.flow; s.back = out - in; s.flow = flow;
        s.rail += 2.0 / half_ * ((kBattery - s.rail) / kToBattery - std::max (brought, 0.0)) / kRailFarads; return out - middle_;
    }
    double run (ObeliskSide& s, double x) noexcept override
    {
        const double y = s.over.process (kVolts * x, [&] (double v)
        {
            auto f = front_.open (s.front, within (v, 4.4)); front_.close (s.front, f); const double clean = front_.sensed (f, 0), grid = front_.sensed (f, 1);
            // Two transistors on one node. What their gates see moves slowly beside it; the node itself is found with them.
            auto n = notch_.open (s.notch, 0.0); const double open = notch_.sensed (n, 1), falls = notch_.falls (1), above = notch_.sensed (n, 2) - under_; double swing = s.swing, amps = 0.0, lo = -drain_ - 1.0, hi = 10.0 - drain_;
            for (int k = 0; k < 16; ++k)
            {
                const auto lowerOne = jfet (grid - s.source - under_, drain_ + swing - s.source - under_), upperOne = jfet (above, 9.0 - drain_ - swing); amps = lowerOne.amps - upperOne.amps - idle_;
                const double off = swing - open + falls * amps, by = off / (1.0 + falls * (lowerOne.byDrain + upperOne.byDrain)); if (std::abs (by) < 1.0e-6) break; (off > 0.0 ? hi : lo) = swing;
                const double next = swing - by; swing = next > lo && next < hi ? next : 0.5 * (lo + hi);
            }
            s.swing = swing = std::clamp (swing, -drain_, 9.0 - drain_); amps = (open - swing) / falls;
            s.source += (jfet (grid - s.source - under_, drain_ + swing - s.source - under_).amps - (s.source + under_) / 3.3e3) / (0.5 * half_ * 220.0e-9); notch_.close (s.notch, n, amps);
            auto l = lift_.open (s.lift, notch_.sensed (n, 0)); lift_.close (s.lift, l, lift_.kept (l, 0, -4.4, 4.4));
            return after_.run (s.after, invert (s, lift_.sensed (l, 0)), clean);
        });
        return s.treble.process (s.highMid.process (s.lowMid.process (s.low.process (s.rest.high (y))))) / kVolts;
    }

    static constexpr double kUp = 0.0045, kDown = 0.0066, kNoEdge = 1.0e-13;                   // amperes for a volt squared; farads of an Attack that adds nothing
    Linear front_, notch_, lift_, after_; int leg_ = 0, loud_ = 0, mix_ = 0, edge_ = 0;
    double under_ = 0.4, drain_ = 4.9, idle_ = 0.0, middle_ = 3.0, still_ = 5.0, half_ = 384000.0, gruntFlow_ = 0.0, gruntKept_ = 0.0, backFlow_ = 0.0;
};
} // namespace

void addObeliskPreamp (Registry& r) { enter<Obelisk> (r); }
} // namespace mr::drive
