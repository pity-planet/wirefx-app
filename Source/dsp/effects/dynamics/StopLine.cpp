// A studio compressor that lets the player set how many decibels its gain may move in a millisecond, with a stop behind it that
// rounds a peak and then holds it. Built from the maker's service manual: block diagram, curves, test procedure with its voltages, and the sheet.
//
//   ears --- mean square, a small capacitor (Manual) or a hundred times as much (Auto) --- log --- threshold --- one diode: the soft bend ---+
//                                                                                                                                            |
//             +---- share taken away: Compression ----+---- Auto: up as it is, down at a pace that the playing sets --------------------------+
//             |                                       +---- Manual: a stage that follows, but never faster than Attack up and Release down --+
//             |
//   in --- gain cell, which takes Output Gain on the same wire --- PeakStop: two diodes, then a hold --- output amplifier, +23 dBm --- out
//
// What the voltages of the test procedure tell, and what is built on them:
//   -300 mV in half a second at 10 dB per second           the wire behind the bend carries 60 mV for each dB
//   red lamp at 380 mV, threshold set to where it lights   6.3 dB of reduction there, and the text says 6 at infinity to one: the bend is no
//                                                          corner with a width, it is a diode's curve with its asymptote 5 dB below the threshold
//   80 mV of ripple at 100 Hz in Manual, under 3 in Auto   0.36 ms and 36 ms (6 mV per dB at the detector's own pin)
//   +10 dB into a stop of 0: +3 dB +-1, rounded            the diodes bend over 0.3 V and more, so a low stop is soft and a high one is hard
//
// In Manual the detector hears each half-wave of a low string. Quick up and slow down holds its tops, and the RMS compressor limits peaks;
// quick up and quick down follows the wave, and the low string growls.
//
// Two things are ours. In Auto a second, quicker ear tells a note that dies away from one that is stopped: while it rings, the gain goes back at 1.5 dB
// in a second; when a hand lands on the string, at the 120 of the sheet, until a third is left, which goes at 5 and remembers how hard that was. And what the diodes of PeakStop have to carry fills a hold. It answers to the
// stroke: the harder it lands, the more is taken behind the pick, 5 dB at 10 dB over the stop; after 110 ms that goes back at an even pace and the note swells into its
// place. What goes on standing over the stop keeps 2 dB of it and is rounded for as long as it lasts. While the hold stands, the cell in front of it does
// not let go either, so a low string that is struck hard has no ripple in its gain.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class StopLine final : public DynBlock
{
public:
    enum Param { threshold, compression, attack, automatic, release, output, stop, link, mix };
    static constexpr double kFullScaleDbu = 12.0;                // digital full scale, peak of a sine
    static constexpr double kVolts = 4.3629;                     // the same as a peak voltage
    static constexpr double kSmall = 3.6e-4, kLarge = 4.342944819 / 120.0, kQuick = 8.0e-3;
    static constexpr double kRings = 1.5, kStopped = 120.0, kRest = 5.0, kMemory = 0.33;     // Auto on its way back: dB per second while it rings, when it is stopped and for the last third
    // The hold of PeakStop: dB for what stands and for a stroke, amps, seconds in which a stroke turns into something that stands, and in which it is forgotten.
    static constexpr double kStands = 2.0, kStroke = 5.0, kCarried = 6.0e-5, kGripTime = 4.0e-4, kTurns = 0.080, kForgets = 0.040, kHoldTime = 0.110, kGiveBack = 30.0;
    static constexpr double kBend = 4.0, kBelow = 5.0;           // dB: 6.0 taken at the threshold when all is taken
    explicit StopLine (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const int factor = factorFor (fs, 4);
        rate_ = fs * factor;
        for (int c = 0; c < 2; ++c) { over_[c].setFactor (factor); dry_[c].setFactor (factor); in_[c].set (rate_, 5.0); air_[c].set (rate_, 55000.0); }
        key_.setFactor (factor); ear_.set (rate_, 5.0);
        for (auto* g : { &threshold_, &share_, &output_, &stop_, &mix_ }) g->prepare (fs, 12.0);
        small_ = 1.0 - std::exp (-1.0 / (kSmall * rate_)); large_ = 1.0 - std::exp (-1.0 / (kLarge * rate_)); quick_ = 1.0 - std::exp (-1.0 / (kQuick * rate_));
        grip_ = 1.0 - std::exp (-1.0 / (kGripTime * rate_)); turns_ = 1.0 - std::exp (-1.0 / (kTurns * rate_)); forgets_ = 1.0 - std::exp (-1.0 / (kForgets * rate_)); hold_ = (int) std::lround (kHoldTime * rate_); giveBack_ = kGiveBack / rate_;
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (int c = 0; c < 2; ++c) { over_[c].reset(); dry_[c].reset(); in_[c].reset(); air_[c].reset(); power_[c] = 0.0; near_[c] = 0.0; held_[c] = 0.0; diode_[c] = 0.0; more_[c] = 0.0; full_[c] = 0.0; stood_[c] = 0.0; wait_[c] = 0; goes_[c] = false; rest_[c] = 0.0; }
        for (auto* g : { &threshold_, &share_, &output_, &stop_, &mix_ }) g->snap();
        key_.reset(); ear_.reset(); keyed_ = false;
        dryRuns_ = false;
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        const int factor = over_[0].factor();
        // What is plugged into Detector Input is what the detector hears; the strap to the signal is gone.
        if (b.sidechain != nullptr && ! keyed_) { key_.reset(); ear_.reset(); }
        keyed_ = b.sidechain != nullptr;
        double taken[2] {}, carried[2] {}, key[Resampler::kMost] {};
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double raw[2] { b.left[i], b.right[i] };
            const double foot = threshold_.next() - kBelow, share = share_.next(), wet = mix_.next(), gain = output_.next();
            const double top = stop_.next(), ears = byItself_ ? large_ : small_;
            if (wet < 1.0 && ! dryRuns_) for (auto& d : dry_) d.reset();
            dryRuns_ = wet < 1.0;
            double x[2][Resampler::kMost];
            for (int c = 0; c < 2; ++c) over_[c].up (raw[c], x[c]);
            if (keyed_) key_.up (b.sidechain[i], key);
            for (int n = 0; n < factor; ++n)
            {
                double u[2];
                const double k = keyed_ ? ear_.high (key[n]) : 0.0;
                for (int c = 0; c < 2; ++c) { u[c] = in_[c].high (x[c][n]); const double heard = keyed_ ? k : u[c]; const double s = heard * heard; power_[c] += ears * (s - power_[c]); near_[c] += quick_ * (s - near_[c]); }
                for (int c = 0; c < (linked_ ? 1 : 2); ++c)
                {
                    const double slow = linked_ ? 0.5 * (power_[0] + power_[1]) : power_[c], want = bend (slow, foot);
                    // While PeakStop holds, the cell in front of it does not let go either. What was stopped lets go of two thirds at once, also when
                    // both ears have come together again, and of the rest without haste: Auto remembers for a while how hard the last note was.
                    const double back = byItself_ && want < held_[c] ? goesBack (slow, linked_ ? 0.5 * (near_[0] + near_[1]) : near_[c]) : 0.0;
                    if (want >= held_[c]) { goes_[c] = false; rest_[c] = kMemory * want; } else if (back >= 0.99 * kStopped / rate_) goes_[c] = true;
                    if (wait_[c] > 0 && want <= held_[c]) {}
                    else if (byItself_) held_[c] = want > held_[c] ? want : std::max (want, held_[c] - (goes_[c] ? (held_[c] > rest_[c] ? kStopped : kRest) / rate_ : back));
                    else held_[c] = want > held_[c] ? want - rise_.left (want - held_[c]) : want + fall_.left (held_[c] - want);
                    taken[c] = share * held_[c];
                }
                if (linked_) { taken[1] = taken[0]; held_[1] = held_[0]; goes_[1] = goes_[0]; rest_[1] = rest_[0]; }
                const double g0 = gain * fastExp (taken[0] * (-1.0 / kDbPerNeper)), g[2] { g0, linked_ ? g0 : gain * fastExp (taken[1] * (-1.0 / kDbPerNeper)) };
                for (int c = 0; c < 2; ++c)
                {
                    const double more = more_[linked_ ? 0 : c], y = g[c] * cell (u[c]) * (more > 0.0 ? fastExp (more * (-1.0 / kDbPerNeper)) : 1.0);
                    x[c][n] = air_[c].low (amplifier (stopped (diode_[c], y, top, carried[c])));
                }
                if (linked_) carried[0] = std::max (carried[0], carried[1]);
                for (int c = 0; c < (linked_ ? 1 : 2); ++c) holdOn (c, carried[c]);
                if (linked_) { more_[1] = more_[0]; full_[1] = full_[0]; stood_[1] = stood_[0]; wait_[1] = wait_[0]; }
            }
            for (int c = 0; c < 2; ++c)
            {
                double y = wet * over_[c].down (x[c]);
                if (dryRuns_) { double d[Resampler::kMost]; dry_[c].up (raw[c], d); y += (1.0 - wet) * dry_[c].down (d); }
                (c == 0 ? b.left : b.right)[i] = toFloat (y);
            }
        }
        show (std::max (taken[0] + more_[0], taken[1] + more_[1]));
    }

protected:
    void update (int index) noexcept override
    {
        // The five marks on each dial, evenly spaced as they are printed.
        static constexpr double attackMarks[5] { 400.0e3, 100.0e3, 40.0e3, 10.0e3, 1.0e3 }, releaseMarks[5] { 4000.0, 1000.0, 400.0, 100.0, 10.0 };   // dB per second
        const auto dial = [] (const double* marks, double position) { const double p = 0.4 * position; const int k = std::clamp ((int) p, 0, 3); return marks[k] * std::pow (marks[k + 1] / marks[k], p - k); };
        switch (index)
        {
            case threshold:   threshold_.set (value (threshold)); break;
            case compression: share_.set (0.01 * value (compression)); break;
            case attack:      rise_.set (dial (attackMarks, value (attack)) / rate_); break;
            case release:     fall_.set (dial (releaseMarks, value (release)) / rate_); break;
            case automatic:   byItself_ = isOn (automatic); break;
            case output:      output_.set (dsp::dbToGain (value (output))); break;
            case stop:        stop_.set (1.09602 * dsp::dbToGain (value (stop)) - kFirst); break;    // peak volts of a sine at the level printed
            case link:        linked_ = isOn (link); break;
            case mix:         mix_.set (0.01 * value (mix)); break;
            default:          break;
        }
    }

private:
    // The slow stage gives a current to a capacitor: all it has while the goal is more than 2 dB away (120 mV on its wire), and less and less from
    // there on. That is why a steady tone keeps its ripple small and the sheet can say 0.2 % of third harmonic with both dials in the middle.
    struct Pace
    {
        static constexpr double kSoft = 2.0;
        double all = 1.0, p = 1.0, q = 1.0;
        void set (double dbPerStep) noexcept { all = dbPerStep; p = 1.0 + 2.0 * all / kSoft; q = 4.0 * all / (kSoft * kSoft); }
        // What is left of a distance after one step; the parabola of the last 2 dB is solved for the end of the step, so nothing overshoots.
        double left (double away) const noexcept { return away - all > kSoft ? away - all : 2.0 * away / (p + std::sqrt (std::max (p * p - q * away, 0.0))); }
    };
    // Level against the foot of the curve in dB, through a diode: what would be taken away at infinity to one.
    static double bend (double power, double foot) noexcept
    {
        const double over = (power > 1.0e-20 ? 0.5 * kDbPerNeper * std::log (2.0 * power) + kFullScaleDbu : -190.0) - foot;
        if (over < -12.0 * kBend) return 0.0;
        return over > 12.0 * kBend ? over : kBend * std::log1p (fastExp (over / kBend));
    }
    // Two halves of a log and antilog cell, trimmed until 0.05 % of second harmonic is left at any level.
    static double cell (double x) noexcept { return kVolts * (x + 0.00118 * (std::sqrt (x * x + 1.0e-7) - 3.1623e-4)); }
    // 4.7k into a diode and 680 ohms that stand on the stop voltage, one for each half. They are not quite alike, so the first thing to be seen is a
    // second harmonic. Set so that 0.775 V into a stop of 0 has 0.1 % of it, and 3.2 V of it come out as 1.4.
    double stopped (double& v, double x, double top, double& amps) noexcept
    {
        amps = 0.0;
        const double room = x > 0.0 ? x - top - kUnlike : -x - top;
        if (room <= 0.0) { v = 0.0; return x; }
        v = solvePort (room, -(4.7e3 + 680.0), std::max (v, 0.0), diodeKind_.vt, amps, count_, [this] (double a, double& i, double& d) { diodeKind_.eval (a, i, d); });
        return x > 0.0 ? x - 4.7e3 * amps : x + 4.7e3 * amps;
    }
    // The hold behind the diodes: what they carry fills it, more and more slowly towards its end; then it stands, and then it empties evenly.
    void holdOn (int c, double amps) noexcept
    {
        const double now = amps / (amps + kCarried);
        full_[c] = now > full_[c] ? now : full_[c] - forgets_ * full_[c]; stood_[c] += turns_ * (full_[c] - stood_[c]);
        const double stroke = std::max (0.0, full_[c] - stood_[c]), want = full_[c] > 1.0e-3 ? kStands * full_[c] + kStroke * stroke : 0.0;
        if (want > more_[c]) more_[c] += grip_ * (want - more_[c]);
        if (want > 0.0 && want > more_[c] - 0.3) wait_[c] = hold_;
        else if (wait_[c] > 0) --wait_[c];
        else if (more_[c] > 0.0) more_[c] = std::max (0.0, more_[c] - giveBack_);
    }
    // Auto on its way back, dB for one step. The quick ear stands under the slow one by what the string has just lost: under 2 dB it rings, over 5 it was stopped.
    double goesBack (double slow, double quick) const noexcept
    {
        constexpr double low = 1.5849, high = 3.1623;            // powers of 2 and 5 dB
        const double u = std::clamp ((slow / std::max (quick, 1.0e-20) - low) / (high - low), 0.0, 1.0);
        return (kRings + (kStopped - kRings) * u * u * (3.0 - 2.0 * u)) / rate_;
    }
    static double amplifier (double x) noexcept
    {
        constexpr double most = 15.6, soft = 0.4;                // 11 V rms from supplies of 20 V
        const double a = std::abs (x); if (a > most - soft) x = std::copysign (most - soft + soft * std::tanh ((a - most + soft) / soft), x);
        return x / kVolts;
    }
    static constexpr double kFirst = 0.333, kUnlike = 0.030;
    double fs_ = 48000.0, rate_ = 192000.0, small_ = 1.0, large_ = 1.0, quick_ = 1.0, grip_ = 1.0, turns_ = 1.0, forgets_ = 1.0, giveBack_ = 0.0;
    double power_[2] {}, near_[2] {}, held_[2] {}, diode_[2] {}, more_[2] {}, full_[2] {}, stood_[2] {}, rest_[2] {};
    int hold_ = 1, wait_[2] {};
    bool goes_[2] {}, linked_ = true, byItself_ = false, dryRuns_ = false, keyed_ = false;
    Pace rise_, fall_;
    Junction diodeKind_;
    SolverCount count_;
    Resampler over_[2], dry_[2], key_;
    dsp::OnePole in_[2], air_[2], ear_;
    Glide threshold_, share_, output_, stop_, mix_;
};
} // namespace

void addStopLine (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.stop-line"; i.name = "Stop Line"; i.reference = "dbx 165A"; i.method = Method::behavioural;
    i.note = "Follows the maker's service manual: block diagram, curves and the voltages of the test procedure. Compression is the share taken away: 50 % is 2:1, 75 % is 4:1, 90 % is 10:1, 100 % is infinite. In Manual, Attack runs over the printed 400, 100, 40, 10 and 1 dB per millisecond (0, 2.5, 5, 7.5, 10) and Release over 4000, 1000, 400, 100 and 10 dB per second; both count at 100 %. "
             "In Auto both rest, and the detector's own window works: 15 ms for 10 dB, 5 for 20, 3 for 30. How Auto lets go is ours: 1.5 dB per second while a note rings, the printed 120 as soon as it is stopped, and the last third of the grip at 5, so that soft notes behind a hard one come up gently. PeakStop, behind Output Gain, rounds off what goes over Stop Level. What it does behind the pick is ours as well: a hard stroke is held about 5 dB lower for a tenth of a second, while the compressor stands still too, and then swells back; what goes on standing over the stop keeps 2 dB of it. "
             "No drawing with values was legible: the diodes and the resistor of PeakStop, how the slow stage closes in on its goal, and the ends of the frequency response are estimates. "
             "The meter, its three buttons and the calibration are not here; the stereo coupler listens to the mean power of both sides, and a row given to the block as its side chain goes into Detector Input. Mix is an addition.";
    auto share = linear ("compression", "Compression", Unit::percent, 0.0f, 100.0f, 75.0f); share.skew = 2.0f;   // the printed marks: 2:1 at a quarter, 4:1 in the middle, 10:1 at four fifths
    i.params = { linear ("threshold", "Threshold", Unit::decibel, -40.0f, 10.0f, -6.0f), share, knob ("attack", "Attack", 9.5f), toggle ("auto", "Auto", false), knob ("release", "Release", 8.3f),
                 linear ("output", "Output Gain", Unit::decibel, -20.0f, 20.0f, 7.5f), linear ("stop", "Stop Level", Unit::decibel, -2.0f, 24.0f, 0.5f), toggle ("link", "Stereo Coupler", true), mixParam() };
    addBlock<StopLine> (r, i);
}
} // namespace mr::dynamics
