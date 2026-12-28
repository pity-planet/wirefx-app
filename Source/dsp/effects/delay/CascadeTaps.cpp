// Six delays one behind the other. Each has its own output, its own place between the
// speakers and its own slow triangle, so a sound that reaches the last one has been bent
// and smeared by all of them. Behind them: a flanger that listens to the playing, and a
// phaser that climbs for ever.
#include "Stage.h"

namespace mr::delay
{
namespace
{
constexpr int kStages = 6;
constexpr double kLengths[kStages] { 1.0, 0.5, 0.25, 0.75, 0.5, 0.5 };      // of Time
constexpr double kSmearMs[kStages] { 5.3, 7.1, 9.7, 8.3, 12.1, 14.9 };
constexpr double kPace[kStages] { 1.0, 1.13, 0.83, 1.31, 0.71, 1.21 };

// Notches that climb without end: four of them share the range evenly, and each fades in at
// the bottom and out at the top.
class ClimbingNotches
{
public:
    void prepare (double fs) noexcept { fs_ = fs; amount_.prepare (fs, 25.0); clear(); }
    void clear() noexcept { for (auto& s : svf_) for (auto& f : s) f.reset(); place_ = 0.0; count_ = 0; }
    void set (double hz, bool active, bool now) noexcept { if (active) step_ = hz * kFilterStep / fs_; amount_.to (active ? 1.0 : 0.0, now); }
    void process (double& l, double& r) noexcept
    {
        const double a = amount_.next();
        if (a == 0.0 && ! amount_.moving()) return;
        if (--count_ <= 0)
        {
            count_ = kFilterStep; place_ += 0.25 * step_; place_ -= std::floor (place_);
            for (size_t c = 0; c < 2; ++c)
                for (size_t k = 0; k < 4; ++k)
                {
                    double p = place_ + 0.25 * (double) k + (c == 0 ? 0.0 : 0.125); p -= std::floor (p); // the sides are half a notch apart
                    svf_[c][k].set (fs_, 180.0 * std::pow (28.0, p), 0.75);
                    const double s = std::sin (kPi * p);
                    depth_[c][k] = 1.55 * s * s / 0.75;
                }
        }
        double* side[2] { &l, &r };
        for (size_t c = 0; c < 2; ++c)
        {
            double v = *side[c];
            for (size_t k = 0; k < 4; ++k) v -= depth_[c][k] * svf_[c][k].process (v).band;
            *side[c] += a * (1.12 * v - *side[c]);
        }
    }

private:
    std::array<std::array<dsp::Svf, 4>, 2> svf_;
    std::array<std::array<double, 4>, 2> depth_ {};
    Glide amount_;
    double fs_ = 48000.0, place_ = 0.0, step_ = 0.0;
    int count_ = 0;
};

class CascadeTaps : public EchoBlock
{
public:
    enum Param { time, feedback, mix, multiply, dimension, dynamics, early, late, modrate, phaser, flanger, filter, note, level };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return std::min (kLongestTail, 3.6 * 0.001 * timeMs (time, note) + loopTail (0.002 * timeMs (time, note), share (feedback))); }

private:
    static constexpr double kReach = 0.0065;        // seconds the triangles move a tap at the most

    struct Stage { Line line, blur; FadeTap tap; dsp::OnePole top; };
    struct Chain { std::array<Stage, kStages> stage; Line comb; dsp::OnePole tilt; double back = 0.0, ring = 0.0; };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : chain_)
        {
            for (size_t k = 0; k < kStages; ++k)
            {
                auto& s = c.stage[k];
                smear_[k] = (int) std::lround (0.001 * kSmearMs[k] * fs);
                s.line.prepare ((1.2 * kLengths[k] + 2.0 * kReach) * fs + 64.0); s.blur.prepare (smear_[k] + 64.0); s.tap.prepare (fs); s.top.set (fs, 9500.0 - 700.0 * (double) k);
            }
            c.comb.prepare (0.012 * fs + 64.0); c.tilt.set (fs, 900.0);
        }
        for (auto& g : gain_) g.prepare (fs, 25.0);
        for (auto* g : { &fb_, &blur_, &first_, &last_, &low_, &high_, &squeeze_, &flange_ }) g->prepare (fs, 25.0);
        place_.prepare (fs, 18.0); press_.prepare (fs, 2.0);
        up_ = 1.0 - std::exp (-1.0 / (0.004 * fs)); down_ = 1.0 - std::exp (-1.0 / (0.140 * fs));
        notches_.prepare (fs); balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : chain_) { for (auto& s : c.stage) { s.line.clear(); s.blur.clear(); s.top.reset(); } c.comb.clear(); c.tilt.reset(); c.back = c.ring = 0.0; }
        for (size_t k = 0; k < kStages; ++k) phase_[k] = 0.17 * (double) k;
        notches_.clear(); env_ = heard_ = 0.0; press_.snap (1.0); weigh_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), seconds = 0.001 * timeMs (time, note), many = 5.0 * share (multiply);
        double power = 0.0, shares[kStages];
        for (int k = 0; k < kStages; ++k) { shares[k] = std::clamp (1.0 + many - k, 0.0, 1.0) * std::pow (0.86, k); power += shares[k] * shares[k]; }
        const double even = 1.4 / std::sqrt (std::max (1.0, power));
        for (int k = 0; k < kStages; ++k)
        {
            const auto n = (size_t) k;
            // The diffuser of a stage takes time of its own, so its line is that much shorter.
            const double samples = std::max (kLengths[k] * seconds * fs - 1.0 - smear_[n], Line::kNearest + 2.0);
            for (auto& c : chain_) c.stage[n].tap.to (samples, now);
            const double least = samples - Line::kNearest - 1.0;
            sway_[n] = std::min (kReach * fs, 0.9 * least);
            gain_[n].to (even * shares[k], now);
            step_[n] = value (modrate) * kPace[k] / fs;
        }
        // What stands behind the last output that is heard does not run. It starts again empty.
        const int used = std::max (1, (int) std::ceil (std::min (6.0, 1.0 + many)));
        for (int k = used_; k < used; ++k) for (auto& c : chain_) { auto& s = c.stage[(size_t) k]; s.line.clear(); s.blur.clear(); s.top.reset(); }
        if (used >= used_ || now) { used_ = used; rest_ = 0; } else { want_ = used; rest_ = (int) (0.4 * fs); }
        first_.to (share (early) * share (early), now); last_.to (share (late) * share (late), now);
        blur_.to (0.72 * share (dimension), now); fb_.to (share (feedback), now); squeeze_.to (share (dynamics), now);
        const double t = share (filter); low_.to (std::min (1.0, 1.0 - 0.75 * t), now); high_.to (std::min (1.0, 1.0 + 0.85 * t), now);
        const int p = choice (phaser);
        notches_.set (p == 1 ? 0.1 : (p == 2 ? 1.0 / seconds : 0.25 / seconds), p != 0, now);
        flange_.to (choice (flanger) == 0 ? 0.0 : 1.0, now);
        balance_.set (share (mix), value (level), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        const int kind = choice (flanger);
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), blur = blur_.next(), first = first_.next(), last = last_.next(), low = low_.next(), high = high_.next(), squeeze = squeeze_.next(), flange = flange_.next();
            balance_.next();
            const double loud = std::max (std::abs (l[i]), std::abs (r[i]));
            env_ += (loud > env_ ? up_ : down_) * (loud - env_);
            double swing[kStages], amount[kStages];
            for (size_t k = 0; k < kStages; ++k)
            {
                phase_[k] += step_[k]; if (phase_[k] >= 1.0) phase_[k] -= std::floor (phase_[k]);
                swing[k] = sway_[k] * (k < 3 ? first : last); amount[k] = gain_[k].next();
            }
            if (rest_ > 0 && --rest_ == 0) used_ = want_;   // the outputs have faded by now
            const auto used = (size_t) used_;
            double out[2] {};
            for (size_t c = 0; c < 2; ++c)
            {
                auto& q = chain_[c];
                double x = (c == 0 ? l[i] : r[i]) + loopLimit (fb * q.back), one = 0.0;
                for (size_t k = 0; k < used; ++k)
                {
                    auto& s = q.stage[k];
                    double p = phase_[k] + (c == 0 ? 0.0 : 0.31 + 0.07 * (double) k); p -= std::floor (p);
                    const double tri = p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p;
                    const double v = s.top.low (s.tap.read (s.line, swing[k] * tri));
                    s.line.write (x);
                    const double d = s.blur.at (smear_[k] - 1), u = v - blur * d;
                    s.blur.write (u);
                    x = d + blur * u;
                    if (k == 0) one = x;
                    // Every other tap leans to the other side; the first stays near the middle.
                    const bool own = (k % 2 == 0) == (c == 0);
                    const double lean = k == 0 ? 0.25 : 0.8, here = amount[k] * x;
                    out[c] += here * (own ? 1.0 : 1.0 - lean);
                }
                const double back = 0.72 * one + 0.28 * x, lows = q.tilt.low (back);
                q.back = low * lows + high * (back - lows);
            }
            if (flange > 0.0)
            {
                // One rises with the attack, one falls, one follows how loud it is.
                const double e = std::min (1.0, 4.0 * env_), want = kind == 1 ? 1.0 - e : (kind == 2 ? e : 0.5 + 0.5 * std::sin (9.0 * e));
                place_.set (want);
                const double at = Line::kNearest + 2.0 + 0.0055 * fs * place_.next();
                for (size_t c = 0; c < 2; ++c)
                {
                    auto& q = chain_[c];
                    q.comb.write (out[c] + 0.55 * q.ring);
                    q.ring = q.comb.read (c == 0 ? at : 1.13 * at);
                    out[c] += flange * (0.75 * (out[c] - 0.8 * q.ring) - out[c]);
                }
            }
            notches_.process (out[0], out[1]);
            if (squeeze > 0.0)
            {
                // Quiet repeats are lifted and loud ones pressed, until the trail is a pad.
                const double h = std::max (std::abs (out[0]), std::abs (out[1]));
                heard_ += (h > heard_ ? up_ : 0.6 * down_) * (h - heard_);
                if (--weigh_ <= 0) { weigh_ = kFilterStep; press_.set (std::min (5.0, std::exp (-0.62 * squeeze * std::log (std::max (heard_, 1.0e-3) / 0.14)))); }
                const double g = press_.next();
                for (double& o : out) { const double v = g * o; o = v / std::sqrt (1.0 + squeeze * v * v); }
            }
            l[i] = (float) (balance_.dry.value() * l[i] + balance_.wet.value() * out[0]);
            r[i] = (float) (balance_.dry.value() * r[i] + balance_.wet.value() * out[1]);
        }
    }

    std::array<Chain, 2> chain_;
    std::array<int, kStages> smear_ {};
    std::array<double, kStages> phase_ {}, step_ {}, sway_ {};
    std::array<Glide, kStages> gain_;
    Glide fb_, blur_, first_, last_, low_, high_, squeeze_, flange_, place_, press_;
    ClimbingNotches notches_;
    Balance balance_;
    int weigh_ = 0, used_ = 0, want_ = 0, rest_ = 0;
    double env_ = 0.0, heard_ = 0.0, up_ = 1.0, down_ = 1.0;
};
} // namespace

void addCascadeTaps (Registry& r)
{
    EffectInfo i;
    i.id = "delay.cascade"; i.name = "Cascade Taps";
    i.reference = "Meris Polymoon";
    i.note = "Six modulated delays in a row, each with an output of its own, then a flanger that follows the playing and a phaser that climbs for ever. "
             "Our own design after the published controls and behavior; what Dynamics and the three flangers do in detail is our choice.";
    i.params = {
        timeParam ("time", "Time", 40.0, 1200.0, 400.0), feedbackParam (45.0), mixParam (52.0), percentParam ("multiply", "Multiply", 60.0), percentParam ("dimension", "Dimension", 45.0), percentParam ("dynamics", "Dynamics", 30.0),
        percentParam ("early", "Early Modulation", 25.0), percentParam ("late", "Late Modulation", 40.0), hertzParam ("modrate", "Mod Rate", 0.05, 8.0, 0.4, 0.35, true),
        choiceParam ("phaser", "Phaser", { "Off", "Slow", "Every Beat", "Every Bar" }, 1), choiceParam ("flanger", "Flanger", { "Off", "Rising", "Falling", "Touch" }, 0),
        percentParam ("filter", "Filter", -15.0, -100.0, 100.0), noteParam(), levelParam(),
    };
    addBlock<CascadeTaps> (r, i);
}
} // namespace mr::delay
