// Warm Echo Hall. A soft echo whose two sides sway against each other runs into a hall made of
// one loop with nested all-passes: a wave goes through a room inside a room. For Shimmer an
// octave is added inside that loop, so every round climbs once more; for Modulated the loop
// itself sways; Spring is a coil that is struck instead.
//   in + repeats > round curve, low-pass > line > out, repeats;   in + echo > hall or coil > warmth > out
#include "BoutiqueBits.h"

namespace mr::delay
{
namespace
{
using namespace boutique;
class WarmHall : public EchoBlock
{
public:
    enum Param { time, feedback, echo, kind, hall, decay, warmth, hallrate, echorate, sway, division, note, direct };
    enum Kind { spring, shimmer, modulated };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return std::min (kLongestTail, 1.4 * value (decay) + loopTail (0.001 * timeMs (time, note), 1.05 * share (feedback))); }

private:
    struct Nest                                                  // an all-pass whose line runs through another one
    {
        dsp::DelayLine line; Pass inner; int n = 1; double g = 0.5;
        void prepare (double outer, double in, double gain, double room) { n = (int) outer; g = gain; line.prepare (n + 8); inner.prepare (in, 0.45, room); }
        void clear() noexcept { line.reset(); inner.clear(); }
        double process (double x, double sway) noexcept { const double d = inner.process (line.tap (n - 1), sway), v = x - g * d; line.push (quiet (v)); return d + g * v; }
    };
    static constexpr int kCoil = 26;
    void setup() override
    {
        const double fs = sampleRate();
        line_.prepare (0.75 * fs);
        for (size_t k = 0; k < 2; ++k) { soft_[k].set (fs, k == 0 ? 3900.0 : 5200.0); early_[k].prepare ((k == 0 ? 0.0071 : 0.0113) * fs, 0.6); late_[k].prepare ((k == 0 ? 0.0173 : 0.0139) * fs, 0.55); warm_[k].set (fs, 4000.0); }
        thin_.set (fs, 65.0); floor_.set (fs, 90.0);
        nest_[0].prepare (0.0867 * fs, 0.0371 * fs, 0.50, 0.006 * fs); nest_[1].prepare (0.0713 * fs, 0.0293 * fs, 0.50, 0.006 * fs); nest_[2].prepare (0.1019 * fs, 0.0449 * fs, 0.42, 0.006 * fs);
        constexpr double ms[3] { 63.1, 91.7, 47.9 };
        for (size_t k = 0; k < 3; ++k) { n_[k] = (int) (0.001 * ms[k] * fs); between_[k].prepare (n_[k] + 8); hand_[k].prepare (fs, 0.5 + 0.15 * (double) k); hand_[k].set (0.0004 * fs, true); }
        ring_.prepare ((int) (0.12 * fs)); window_ = 0.085 * fs; edge_.set (fs, 0.20 * fs, 0.6); glint_.set (fs, 5200.0, 0.6);
        stretch_ = std::max (1, (int) std::lround (fs / 12000.0)); coil_.assign ((size_t) (kCoil * stretch_), 0.0f); bounce_.prepare ((int) (0.05 * fs)); rebound_ = (int) (0.0382 * fs);
        for (auto* f : { &strike_, &pick_[0], &pick_[1] }) f->lowpass (fs, 4200.0, 0.85);
        time_.prepare (fs, 110.0); kind_.prepare (fs);
        for (auto* g : { &fb_, &echo_, &hall_, &reach_, &octave_, &wide_, &direct_ }) g->prepare (fs, 25.0);
        keep_.prepare (fs, 40.0); dark_.prepare (fs / kFilterStep, 25.0);
    }
    void clear() noexcept override
    {
        line_.clear(); curve_.clear(); thin_.reset(); floor_.reset(); ring_.reset(); edge_.reset(); glint_.reset(); bounce_.reset(); strike_.reset();
        for (size_t k = 0; k < 2; ++k) { soft_[k].reset(); early_[k].clear(); late_[k].clear(); warm_[k].reset(); pick_[k].reset(); }
        for (size_t k = 0; k < 3; ++k) { nest_[k].clear(); between_[k].reset(); hand_[k].clear(); }
        damp_.reset(); std::fill (coil_.begin(), coil_.end(), 0.0f); at_ = 0; swing_ = turn_ = grain_ = last_ = 0.0; count_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        constexpr double part[6] { 1.0, 0.75, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25 };
        const double t = std::max (0.03, 0.001 * timeMs (time, note) * part[choice (division)]);
        time_.to (t * fs, now); fb_.to (1.05 * share (feedback), now); direct_.to (share (direct), now); echo_.to (0.95 * share (echo), now); hall_.to (1.15 * share (hall), now);
        constexpr double reach[3] { 0.0, 0.00075, 0.0027 };
        reach_.to (std::min (reach[choice (sway)], 0.1 * t) * fs, now); echoStep_ = value (echorate) / fs;
        const double rate = share (hallrate);                    // Rate: the share of the octave, or how fast and far the hall sways
        kind_.to (choice (kind), now);
        octave_.to (choice (kind) == shimmer ? 0.25 + 0.75 * rate : 0.0, now);
        wide_.to ((choice (kind) == modulated ? 0.0016 * (0.4 + 0.6 * rate) : 0.0) * fs, now); hallStep_ = 0.12 * std::pow (30.0, rate) / fs;
        decay_ = value (decay); keep_.to (std::pow (10.0, -3.0 * 0.574 / decay_), now);
        bite_ = -std::pow (10.0, -3.0 * 0.050 / std::min (decay_, 6.0));
        dark_.to (std::log (11000.0 * std::pow (0.12, share (warmth))), now); tune();
    }
    void tune() noexcept { const double f = std::exp (dark_.value()), fs = sampleRate(); for (auto& w : warm_) w.set (fs, f); damp_.set (fs, std::min (1.6 * f, 0.45 * fs)); }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            if (dark_.moving() && --count_ <= 0) { count_ = kFilterStep; dark_.next(); tune(); }
            const double dip = kind_.next(), x = 0.5 * ((double) l[i] + r[i]);
            // --- the echo
            swing_ += echoStep_; swing_ -= std::floor (swing_);
            const double s = std::sin (2.0 * kPi * swing_), sway = reach_.next() * (s - 0.18 * std::sin (6.0 * kPi * swing_)), t = time_.next() - 9.0;
            const double a = line_.read (t + sway), b = line_.read (t - sway), echo = echo_.next();
            const double back = thin_.high (soft_[1].low (soft_[0].low (0.5 * (a + b))));
            line_.write (quiet (0.8 * curve_.process ((x + fb_.next() * back) / 0.8, 0.12)));
            // --- the hall
            double hl = 0.0, hr = 0.0;
            const double in = early_[1].process (early_[0].process (floor_.high (x + 0.7 * echo * back))), hall = hall_.next(), keep = keep_.next(), octave = octave_.next(), wide = wide_.next();
            if (kind_.value() == spring)
            {
                float v = (float) (strike_.process (in) + bite_ * bounce_.tap (rebound_ - 1)), middle = 0.0f;
                float* z = coil_.data() + at_ * kCoil;
                for (int k = 0; k < kCoil; ++k) { const float u = v - 0.60f * z[k]; v = 0.60f * u + z[k]; z[k] = u; if (k == kCoil / 2) middle = v; }
                if (++at_ >= stretch_) at_ = 0;
                bounce_.push (quiet (v));
                hl = 1.3 * pick_[0].process (v + 0.5 * middle); hr = 1.3 * pick_[1].process (v - 0.7 * middle);
            }
            else
            {
                double v = in + keep * damp_.low (last_);
                turn_ += hallStep_; turn_ -= std::floor (turn_);
                for (size_t k = 0; k < 3; ++k)
                {
                    v = nest_[k].process (v, hand_[k].next() + wide * (1.0 + std::sin (2.0 * kPi * (turn_ + 0.333 * (double) k))));
                    between_[k].push (quiet (v));
                    v = between_[k].tap (n_[k] - 1);
                }
                if (octave > 0.0)                                // two windows read the tail twice as fast and take turns
                {
                    ring_.push (edge_.process (v).low);
                    grain_ += 1.0 / window_; grain_ -= std::floor (grain_);
                    const double second = grain_ < 0.5 ? grain_ + 0.5 : grain_ - 0.5, w = std::sin (kPi * grain_);
                    const double up = glint_.process (w * w * ring_.read (2.0 + (1.0 - grain_) * window_) + (1.0 - w * w) * ring_.read (2.0 + (1.0 - second) * window_)).low;
                    v += octave * (0.80 * up - 0.45 * v);
                }
                last_ = v;
                hl = 0.85 * late_[0].process (between_[0].tap (n_[0] / 3) + 0.7 * between_[1].tap (n_[1] / 2) - 0.6 * between_[2].tap (n_[2] / 5));
                hr = 0.85 * late_[1].process (between_[2].tap (n_[2] / 3) - 0.7 * between_[1].tap (n_[1] / 4) + 0.6 * between_[0].tap (3 * n_[0] / 4));
            }
            const double dry = direct_.next(); l[i] = (float) (dry * l[i] + echo * a + dip * hall * warm_[0].low (hl)); r[i] = (float) (dry * r[i] + echo * b + dip * hall * warm_[1].low (hr));
        }
    }

    Line line_;
    Round curve_;
    std::array<dsp::OnePole, 2> soft_, warm_;
    dsp::OnePole thin_, floor_, damp_;
    std::array<Pass, 2> early_, late_;
    std::array<Nest, 3> nest_;
    std::array<dsp::DelayLine, 3> between_;
    std::array<int, 3> n_ {};
    std::array<Wander, 3> hand_ { Wander (0x6A267E96u), Wander (0xBA7C9045u), Wander (0xF12C7F99u) };
    dsp::DelayLine ring_, bounce_;
    dsp::Svf edge_, glint_;
    dsp::Biquad strike_;
    std::array<dsp::Biquad, 2> pick_;
    std::vector<float> coil_;
    Glide time_, fb_, echo_, hall_, reach_, octave_, wide_, direct_, keep_, dark_;
    Dip kind_;
    int stretch_ = 4, at_ = 0, rebound_ = 1000, count_ = 0;
    double window_ = 4000.0, grain_ = 0.0, swing_ = 0.0, turn_ = 0.0, echoStep_ = 0.0, hallStep_ = 0.0, last_ = 0.0, bite_ = -0.8, decay_ = 3.0;
};
} // namespace

void addWarmHall (Registry& r)
{
    EffectInfo i;
    i.id = "delay.warmhall"; i.name = "Warm Echo Hall";
    i.reference = "Keeley Caverns V2";
    i.note = "A warm, swaying echo that runs into a hall with an octave climbing inside it, a swaying hall or a spring. Our own design after the published controls and behaviour.";
    i.params = {
        timeParam ("time", "Time", 30.0, 650.0, 430.0), percentParam ("feedback", "Repeats", 45.0), percentParam ("echo", "Echo Blend", 55.0), choiceParam ("kind", "Reverb", { "Spring", "Shimmer", "Modulated" }, 1),
        percentParam ("hall", "Reverb Blend", 50.0), secondsParam ("decay", "Reverb Decay", 0.5, 15.0, 5.0), percentParam ("warmth", "Warmth", 40.0), percentParam ("hallrate", "Reverb Rate", 55.0),
        hertzParam ("echorate", "Echo Rate", 0.05, 8.0, 0.7, 0.35, true), choiceParam ("sway", "Echo Modulation", { "None", "Light", "Deep" }, 2),
        choiceParam ("division", "Division", { "1/4", "1/8D", "1/4T", "1/8", "1/8T", "1/16" }, 0), noteParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<WarmHall> (r, i);
}
} // namespace mr::delay
