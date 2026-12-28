// Crescent Bucket. Two bucket chips one behind the other, each with a way out of its own: what leaves the first is filtered back
// into a wave before the second samples it again. S listens behind the first, L behind the second, B to both at once.
//
//   in + regen > compressor > low-pass > chip 1 > low-pass +-> chip 2 ----(L, B)--+> steep low-pass > expander > low cut > Tone +-> made up > mixer
//                                                          +--------------(S, B)--+                                             |
//   regen: Regen x a tape: even on both sides, and duller the louder it is <--------------------------------------------------------------------+
//
// One clock moves both chips, and the oscillator moves the clock. The dips can turn five of the dials (RampDips.h); Tone then sets
// how fast, and the low-pass stands open.
#include "BoutiqueBits.h"
#include "Bucket.h"
#include "../modulation/RampDips.h"

namespace mr::delay
{
namespace
{
using namespace boutique;
constexpr double kLeastMs = 40.0, kMostMs = 550.0;                 // of both chips together

class CrescentBucket : public EchoBlock
{
public:
    enum Param { tone, mix, rate, time, regen, depth, chips, wave, hold, dipMix, dipRate, dipTime, dipRegen, dipDepth, bounce, sweep, trails, note, version, level };
    explicit CrescentBucket (const EffectInfo& i) : EchoBlock (i) { for (int k = 0; k < 6; ++k) dial_[k] = dips::Dial::of (i.params[(size_t) k]); }
    double tailSeconds() const noexcept override
    {
        if (! on (trails)) return 0.03;
        const double most = on (hold) || choice (dipRegen) != dips::off ? 2.0 : round (0.1 * value (regen)) * (choice (chips) == 2 ? 2.0 * kBoth : 1.0);
        return loopTail (longest (choice (version)) * 0.001 * value (time) / kMostMs + 0.1, most);
    }

private:
    static constexpr int kStages = 4096, kStep = 16;               // of one chip; samples between two looks at the dials
    static constexpr double kNoise = 1.4e-4, kLimit = 1.9, kIn = 3300.0, kBetween = 3900.0, kOut = 3700.0, kBend = 2.4, kBoth = 0.62;
    static double longest (int version) noexcept { return version == 1 ? 1100.0 : 550.0; }
    // How much goes round. The loop starts by itself at three quarters of the dial.
    static double round (double place) noexcept { return std::pow (place / 0.75, 1.35); }

    void setup() override
    {
        const double fs = sampleRate();
        first_.prepare (fs, kStages); second_.prepare (fs, 3 * kStages); first_.setChip (kStages, kLimit, kNoise);
        press_.prepare (fs, 0.8e-6); open_.prepare (fs, 0.8e-6);
        in_[0].set (fs, kIn, 0.54119610); in_[1].set (fs, kIn, 1.30656296); between_.set (fs, kBetween, kButterworth);
        out_[0].set (fs, kOut, 0.54119610); out_[1].set (fs, kOut, 1.30656296); thin_.set (fs, 38.0);
        for (auto* g : { &span_, &back_, &one_, &two_, &swing_ }) g->prepare (fs, 45.0);
        span_.prepare (fs, 70.0); for (auto* g : { &dry_, &wet_ }) g->prepare (fs, 12.0); corner_.prepare (fs / kStep, 20.0);
        calm_ = 1.0 - std::exp (-1.0 / (0.0025 * fs)); rise_ = 1.0 - std::exp (-1.0 / (0.006 * fs)); fall_ = 1.0 - std::exp (-1.0 / (0.090 * fs)); wide_ = 1.0 - std::exp (-2.0 * kPi * std::min (9000.0, 0.3 * fs) / fs); switched_.prepare (fs); door_ = 1.0 / (0.010 * fs);
    }
    void clear() noexcept override
    {
        first_.clear(); second_.clear(); press_.clear(); open_.clear(); for (auto* f : { &in_[0], &in_[1], &between_, &out_[0], &out_[1], &low_ }) f->reset();
        thin_.reset(); bend_.clear(); full_ = worn_ = went_ = turned_ = 0.0; phase_ = 0.0; count_ = 0; hand_.begin(); switched_.clear(); gate_ = 1.0; made_ = -1; fade_ = 1.0;
    }
    bool ramps() const noexcept { for (int k = dipMix; k <= dipDepth; ++k) if (choice (k) != dips::off) return true; return false; }
    void update (bool now) noexcept override { if (now) { made_ = choice (version); second_.setChip (kStages * (made_ == 1 ? 3 : 1), kLimit, kNoise, made_ == 1 ? 3 : 1); turn (true); } }
    // Every kStep samples: the dials, or where the hand has them.
    void turn (bool now) noexcept
    {
        const bool ramped = ramps(), top = choice (sweep) == 1; const double own = 0.1 * value (tone); if (ramped) hand_.speed (own);
        const auto at = [&] (int p, int dip) { return hand_.turned (dial_[p].place (value (p)), choice (dip), top); };
        const double m = at (mix, dipMix), g = at (regen, dipRegen), d = at (depth, dipDepth);
        // Even at three quarters, as the manual says; at the end only the echo is left, and louder.
        dry_.to (dsp::dbToGain (value (level)) * (m <= 0.75 ? 1.0 : 4.0 * (1.0 - m)), now); wet_.to (dsp::dbToGain (value (level)) * (m <= 0.75 ? std::pow (m / 0.75, 1.6) : 1.0 + 1.6 * (m - 0.75)), now);
        const int way = choice (chips); one_.to (way == 0 ? 1.0 : way == 1 ? 0.0 : kBoth, now); two_.to (way == 0 ? 0.0 : way == 1 ? 1.0 : kBoth, now);
        back_.to (on (hold) ? round (1.0) : round (g), now); swing_.to (0.05 * d * d, now); hz_ = dial_[rate].value (at (rate, dipRate));
        // Seconds in one chip. With four of them the long way is twice as long at the same place of the dial.
        const int count = made_ == 1 ? 4 : 2; double one = 0.0005 * dial_[time].value (at (time, dipTime));
        if (choice (note) > 0 && choice (dipTime) == dips::off) { const double all = way == 0 ? 1.0 : count; one = 0.001 * noteMs (choice (note), bpm(), 20.0 * all, 275.0 * all) / all; }
        span_.to (one, now);
        const double open = ramped ? 1.0 : own; corner_.to (std::log (240.0 * std::pow (4900.0 / 240.0, open)), now); if (now) voice();
        level_ = count;
    }
    // Two poles, and behind the loop what they took is partly given back.
    void voice() noexcept { const double hz = std::exp (corner_.value()); low_.set (sampleRate(), hz, 0.78); up_ = std::pow (4900.0 / hz, 0.32); }
    double wander() noexcept
    {
        phase_ += hz_ / sampleRate(); phase_ -= std::floor (phase_);
        const double p = phase_; const int w = choice (wave);
        const double v = w == 0 ? 1.0 - 4.0 * std::abs (p - 0.5) : w == 1 ? -std::cos (2.0 * kPi * p) : p < 0.5 ? 1.0 : -1.0;
        return turned_ += calm_ * (v - turned_);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double top = 14.0 * sampleRate();
        for (int i = 0; i < n; ++i)
        {
            if (switched_.hear (l[i], r[i])) hand_.begin();
            if (--count_ <= 0)
            {
                count_ = kStep;
                if (choice (version) != made_) { if (fade_ <= 0.0) { made_ = choice (version); second_.setChip (kStages * (made_ == 1 ? 3 : 1), kLimit, kNoise, made_ == 1 ? 3 : 1); second_.clear(); } falling_ = true; } else falling_ = false;
                hand_.move (kStep / sampleRate(), on (bounce)); turn (false); if (corner_.moving()) { corner_.next(); voice(); }
            }
            fade_ = std::clamp (fade_ + (falling_ ? -door_ : door_), 0.0, 1.0);
            // Without trails the echo is gone when the pedal is switched off.
            if (! on (trails) && switched_.resting()) { gate_ = std::max (0.0, gate_ - door_); if (gate_ == 0.0) { first_.clear(); second_.clear(); went_ = 0.0; } } else gate_ = std::min (1.0, gate_ + door_);

            const double one = span_.next() * (1.0 + swing_.next() * wander()), clock = std::min (first_.clockFor (one - lag()), top);
            const double x = 0.5 * kFullScaleVolts * ((double) l[i] + r[i]) + back_.next() * tape (went_);
            const double pressed = press_.compress (x / 20.0e3);
            const double a = between_.process (first_.process (in_[1].process (in_[0].process (pressed).low).low, clock)).low;
            const double b = second_.process (a, clock), heard = one_.next() * a + two_.next() * b * fade_;
            const double opened = open_.expand (out_[1].process (out_[0].process (heard).low).low, 20.0e3);
            went_ = quiet (low_.process (thin_.high (opened)).low);
            const double dry = dry_.next(), wet = wet_.next() * up_ * went_ * gate_ / kFullScaleVolts;
            l[i] = (float) (dry * l[i] + wet); r[i] = (float) (dry * r[i] + wet);
        }
    }
    // What comes back is dulled by its own loudness, as a tape erases its highs when it is full: loud repeats lose their edge first,
    // and a loop that howls ends as a soft, blurred tone.
    double tape (double v) noexcept
    {
        const double loud = std::abs (v); full_ += (loud > full_ ? rise_ : fall_) * (loud - full_);
        const double f = full_ / 0.7, open = wide_ / (1.0 + f * f); worn_ += open * (v - worn_); worn_ = quiet (worn_);
        return kBend * bend_.process (worn_ / kBend);
    }
    // What the filters hold back, shared out over the chips that are heard.
    double lag() const noexcept { const double all = 2.6131 / (2.0 * kPi) * (1.0 / kIn + 1.0 / kOut) + 0.22 / kBetween + 0.00012; return choice (chips) == 0 ? all : all / level_; }

    Bucket first_, second_;
    Compander press_, open_;
    dsp::Svf in_[2], between_, out_[2], low_;
    dsp::OnePole thin_;
    Round bend_;
    Glide span_, back_, one_, two_, swing_, dry_, wet_, corner_;
    dips::Hand hand_; dips::SwitchedOn switched_; dips::Dial dial_[6];
    double full_ = 0.0, worn_ = 0.0, rise_ = 0.01, fall_ = 0.001, wide_ = 0.7, went_ = 0.0, turned_ = 0.0, phase_ = 0.0, hz_ = 1.0, calm_ = 1.0, up_ = 1.0, door_ = 0.002, gate_ = 1.0, fade_ = 1.0, level_ = 2.0;
    int count_ = 0, made_ = 0; bool falling_ = false;
};
} // namespace

void addCrescentBucket (Registry& r)
{
    EffectInfo i;
    i.id = "delay.crescent-bucket"; i.name = "Crescent Bucket";
    i.reference = "Chase Bliss Tonal Recall";
    i.note = "Two MN3005 chips of 4096 stages behind each other, with a way out behind each: S is one chip, 20 to 275 ms, L both, 40 to 550 ms, B both ways at once. Time shows the whole length, so S gives half of what stands there. "
             "From the manual: Mix is even at three quarters and ends in the echo alone, a little louder; Tone gives back part of what it takes; Hold is Regen fully up; triangle, sine and square on the clock; the dip switches that turn Mix, Rate, Time, Regen and Depth once or to and fro, with Tone as their speed; the note values, which are Note here. "
             "Not published are the filters around the chips, the compander, the tape-like curve of the loop, the depth and the range of Rate (0.1 to 12 Hz) and of the ramp (15 to 0.2 s): those are ours. The dials also move by hand with Time turned: the pitch bends as in the pedal. "
             "Added: the four chips of the Red Knob Mod, where L is 80 to 1100 ms, twice what Time shows, and Level.";
    const auto dial = [] (const char* id, const char* name, double def) { return knobParam (id, name, def); };
    i.params = {
        dial ("tone", "Tone (Ramp)", 7.5), dial ("mix", "Mix", 4.6), hertzParam ("rate", "Rate", 0.1, 12.0, 0.9, 0.30, true), timeParam ("time", "Time", kLeastMs, kMostMs, 380.0, 0.6), dial ("regen", "Regen", 4.2), dial ("depth", "Depth", 3.0),
        choiceParam ("chips", "S / L / B", { "S", "L", "B" }, 1), choiceParam ("wave", "Wave Shape", { "Triangle", "Sine", "Square" }, 1), switchParam ("hold", "Hold", false),
        dips::way ("dip-mix", "Ramp Mix"), dips::way ("dip-rate", "Ramp Rate"), dips::way ("dip-time", "Ramp Time"), dips::way ("dip-regen", "Ramp Regen"), dips::way ("dip-depth", "Ramp Depth"), dips::bounce(), dips::sweep(), switchParam ("trails", "Trails", true),
        noteParam(), choiceParam ("version", "Knobs (added)", { "Blue, two chips", "Red, four chips" }, 0), levelParam(),
    };
    addBlock<CrescentBucket> (r, i);
}
} // namespace mr::delay
