// Two feed-forward blocks with exact curves and times: a compressor with every control, and
// a limiter that sees its peaks coming.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
// Peak of both channels, one curve, one gain for both.
class CleanComp final : public DynBlock
{
public:
    enum Param { threshold, ratio, attack, release, knee, level, mix, sidechain, scHp };
    explicit CleanComp (const EffectInfo& info) : DynBlock (info) {}
    void prepare (double fs, int) override
    {
        fs_ = fs;
        follower_.prepare (fs);
        level_.prepare (fs, 12.0); mix_.prepare (fs, 12.0); threshold_.prepare (fs, 12.0); slope_.prepare (fs, 12.0);
        mix_.set (1.0);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        follower_.reset();
        for (auto& c : cut_) c.reset();
        for (auto* g : { &level_, &mix_, &threshold_, &slope_ }) g->snap();
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double l = b.left[i], r = b.right[i];
            const double heard = external_ && b.sidechain != nullptr ? std::abs (cut_[0].process (b.sidechain[i]))
                                                                      : std::max (std::abs (cut_[0].process (l)), std::abs (cut_[1].process (r)));
            const double wanted = kneeReduction (follower_.levelDb (heard), threshold_.next(), slope_.next(), knee_);
            const double gr = follower_.follow (wanted);
            const double wet = mix_.next(), g = (gr > 0.0 ? fromDb (-gr) : 1.0) * level_.next() * wet + (1.0 - wet);
            b.left[i] = toFloat (g * l); b.right[i] = toFloat (g * r);
        }
        show (follower_.value());
    }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case threshold: threshold_.set (value (threshold)); break;
            case ratio:     slope_.set (1.0 - 1.0 / value (ratio)); break;
            case attack:
            case release:   follower_.setTimes (value (attack), value (release)); break;
            case knee:      knee_ = value (knee); break;
            case level:     level_.set (dsp::dbToGain (value (level))); break;
            case mix:       mix_.set (0.01 * value (mix)); break;
            case sidechain: external_ = choice (sidechain) == 1; break;
            case scHp:      for (auto& c : cut_) c.set (fs_, value (scHp)); break;
            default:        break;
        }
    }

private:
    double fs_ = 48000.0, knee_ = 6.0;
    bool external_ = false;
    DbFollower follower_;
    SideCut cut_[2];
    Glide level_, mix_, threshold_, slope_;
};
} // namespace

// ------------------------------------------------------------------------------------------
namespace
{
// Peak between the samples: three points between each pair, by a windowed sinc of
// sixteen taps. The answer belongs to the pair eight samples ago.
class BetweenSamples
{
public:
    static constexpr int kTaps = 16, kDelay = kTaps / 2;
    BetweenSamples() noexcept
    {
        for (int p = 0; p < 3; ++p)
        {
            double sum = 0.0;
            for (int k = 0; k < kTaps; ++k)
            {
                const double t = k - (kTaps / 2 - 1) - 0.25 * (p + 1), w = 0.5 + 0.5 * std::cos (kPi * t / (kTaps / 2));
                h_[p][k] = std::sin (kPi * t) / (kPi * t) * w; sum += h_[p][k];
            }
            for (double& v : h_[p]) v /= sum;
        }
        reset();
    }
    void reset() noexcept { x_.fill (0.0); at_ = 0; }
    double process (double x) noexcept
    {
        at_ = (at_ + kTaps - 1) % kTaps;                     // newest first, written twice so that a run of taps never wraps
        x_[(size_t) at_] = x_[(size_t) (at_ + kTaps)] = x;
        const double* p = x_.data() + at_;
        double most = std::max (std::abs (p[kDelay]), std::abs (p[kDelay - 1]));
        for (const auto& h : h_)
        {
            double s = 0.0;
            for (int k = 0; k < kTaps; ++k) s += h[k] * p[kTaps - 1 - k];
            most = std::max (most, std::abs (s));
        }
        return most;
    }
private:
    double h_[3][kTaps];
    std::array<double, 2 * kTaps> x_;
    int at_ = 0;
};
} // namespace

// Reduction that is complete when the peak leaves the delay line: the largest need
// of the look-ahead time, a release, then three running means whose lengths add up
// to it. Whole numbers keep the means free of drift, and zero stays exactly zero.
void PeakPlanner::prepare (int longest)
{
    hold_.prepare (longest + 1);
    for (auto& m : means_) m.data.assign ((size_t) longest + 2, 0);
    setLength (longest);
}

void PeakPlanner::setLength (int samples) noexcept
{
    length_ = std::max (samples, 0);
    hold_.setWindow (length_ + 1);
    // Lengths a, b, c with a + b + c - 2 = length + 1.
    const int total = length_ + 3, a = total / 3, b = (total - a) / 2;
    const int n[3] { a, b, total - a - b };
    for (int k = 0; k < 3; ++k) means_[k].n = std::max (1, n[k]);
    reset();
}

void PeakPlanner::reset() noexcept
{
    hold_.reset(); falling_ = 0.0;
    for (auto& m : means_) { std::fill (m.data.begin(), m.data.end(), 0); m.sum = 0; m.at = 0; }
}

double PeakPlanner::process (double need) noexcept
{
    const double held = hold_.process (need);
    falling_ = held >= falling_ ? held : falling_ + release_ * (held - falling_);
    if (falling_ < 1.0e-6) falling_ = 0.0;
    constexpr double scale = 4294967296.0;
    auto v = (int64_t) std::ceil (falling_ * scale);
    for (auto& m : means_)
    {
        m.sum += v - m.data[(size_t) m.at];
        m.data[(size_t) m.at] = v;
        if (++m.at >= m.n) m.at = 0;
        v = m.sum / m.n;
    }
    return (double) v / scale;
}

namespace
{
class EarlyLimiter final : public DynBlock
{
public:
    enum Param { threshold, ratio, attack, release, level, lookahead, link };
    explicit EarlyLimiter (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const int longest = samplesOf (3);
        for (auto& s : sides_) { s.delay.prepare (longest); s.planner.prepare (longest); s.follower.prepare (fs); }
        level_.prepare (fs, 12.0); threshold_.prepare (fs, 12.0); slope_.prepare (fs, 12.0);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        step_ = wanted_; fade_ = 1.0;
        for (auto* g : { &level_, &threshold_, &slope_ }) g->snap();
        for (auto& s : sides_) { s.delay.reset(); s.between.reset(); s.follower.reset(); }
        useStep();
        show (0.0);
    }
    int latencySamples() const noexcept override { return latency_.load (std::memory_order_relaxed); }

    void process (Block& b) noexcept override
    {
        const double change = 1.0 / (0.003 * fs_);
        const int channels = linked_ ? 1 : 2;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (step_ != wanted_)                                      // fade out, take the new delay, fade in
            {
                fade_ -= change;
                if (fade_ <= 0.0) { fade_ = 0.0; step_ = wanted_; useStep(); }
            }
            else if (fade_ < 1.0) fade_ = std::min (1.0, fade_ + change);

            const double t = threshold_.next(), s = slope_.next(), g = level_.next() * fade_;
            if (t != limitDb_) { limitDb_ = t; limit_ = fromDb (t); }
            double x[2] { b.left[i], b.right[i] }, gr[2];
            if (length_ == 0)
            {
                const double m[2] { std::abs (x[0]), std::abs (x[1]) };
                for (int c = 0; c < channels; ++c)
                    gr[c] = sides_[c].follower.follow (kneeReduction (sides_[c].follower.levelDb (linked_ ? std::max (m[0], m[1]) : m[c]), t, s, 0.0));
            }
            else
            {
                double peak[2] { sides_[0].between.process (x[0]), sides_[1].between.process (x[1]) };
                if (linked_) peak[0] = std::max (peak[0], peak[1]);
                for (int c = 0; c < channels; ++c)
                    gr[c] = sides_[c].planner.process (peak[c] > limit_ ? s * std::max (0.0, toDb (peak[c]) - t) : 0.0);
                for (int c = 0; c < 2; ++c) { sides_[c].delay.push (x[c]); x[c] = sides_[c].delay.tap (length_); }
            }
            if (linked_) gr[1] = gr[0];
            b.left[i]  = toFloat (x[0] * (gr[0] > 0.0 ? fromDb (-gr[0]) : 1.0) * g);
            b.right[i] = toFloat (x[1] * (gr[1] > 0.0 ? fromDb (-gr[1]) : 1.0) * g);
            shown_ = std::max (gr[0], gr[1]);
        }
        show (shown_);
    }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case threshold: threshold_.set (value (threshold)); break;
            case ratio:     slope_.set (ratioSlope (choice (ratio))); break;
            case attack:
            case release:
                for (auto& s : sides_) { s.follower.setTimes (value (attack), value (release)); s.planner.setRelease (fs_, value (release)); }
                break;
            case level:     level_.set (dsp::dbToGain (value (level))); break;
            case lookahead: wanted_ = choice (lookahead); latency_.store (samplesOf (wanted_), std::memory_order_relaxed); break;
            case link:      linked_ = isOn (link); if (! linked_) { sides_[1].planner = sides_[0].planner; sides_[1].follower = sides_[0].follower; } break;
            default:        break;
        }
    }

private:
    struct Side { dsp::DelayLine delay; BetweenSamples between; PeakPlanner planner; DbFollower follower; };
    int samplesOf (int step) const noexcept { constexpr double ms[4] { 0.0, 1.0, 3.0, 6.0 }; return (int) std::lround (0.001 * ms[(size_t) std::clamp (step, 0, 3)] * fs_); }
    void useStep() noexcept
    {
        length_ = samplesOf (step_);
        // The peak finder is eight samples late, so the plan has that much less time.
        for (auto& s : sides_) s.planner.setLength (std::max (length_ - BetweenSamples::kDelay, 0));
    }

    double fs_ = 48000.0, fade_ = 1.0, limitDb_ = 0.0, limit_ = 1.0, shown_ = 0.0;
    int wanted_ = 2, step_ = 2, length_ = 0;
    bool linked_ = true;
    std::atomic<int> latency_ { 0 };
    std::array<Side, 2> sides_;
    Glide level_, threshold_, slope_;
};
} // namespace

void addCleanCompressors (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.clean-comp";
    i.name = "Plain Ratio";
    i.method = Method::behavioural;
    i.note = "Covers two closed digital compressors that share a control set and have no published measurement to tell them apart. "
             "Exact curve, exact times, no colour. With nothing routed to the external side chain the block listens to its own input.";
    i.params = { linear ("threshold", "Threshold", Unit::decibel, -60.0f, 0.0f, -20.0f), logParam ("ratio", "Ratio", Unit::ratio, 1.0f, 100.0f, 4.0f, 6.0f),
                 logParam ("attack", "Attack", Unit::milliseconds, 0.01f, 100.0f, 5.0f, 5.0f), logParam ("release", "Release", Unit::milliseconds, 1.0f, 2000.0f, 200.0f, 200.0f),
                 linear ("knee", "Knee", Unit::decibel, 0.0f, 12.0f, 6.0f), linear ("level", "Level", Unit::decibel, -24.0f, 24.0f, 8.0f), mixParam(),
                 choices ("sidechain", "Side chain", { "Internal", "External" }, 0), sideLowCut() };
    addBlock<CleanComp> (r, i);
}

void addEarlyLimiter (Registry& r)
{
    EffectInfo l;
    l.id = "dynamics.lookahead-limiter";
    l.name = "Early Warning";
    l.reference = "BOSS LIMITER (type BOSS)";
    l.method = Method::behavioural;
    l.note = "The original is a closed stereo limiter with five published controls. The look-ahead is ours and is not claimed for the original; set it to Off for zero latency. "
             "Attack only works with Look-ahead off. The latency follows the Look-ahead control.";
    l.params = { linear ("threshold", "Threshold", Unit::decibel, -40.0f, 0.0f, -10.0f), choices ("ratio", "Ratio", ratioSteps(), 17),
                 logParam ("attack", "Attack", Unit::milliseconds, 0.05f, 50.0f, 1.0f, 2.0f), logParam ("release", "Release", Unit::milliseconds, 10.0f, 1000.0f, 100.0f, 100.0f),
                 linear ("level", "Level", Unit::decibel, -24.0f, 24.0f, 0.0f), choices ("lookahead", "Look-ahead", { "Off", "1 ms", "3 ms", "6 ms" }, 2), toggle ("link", "Stereo link", true) };
    addBlock<EarlyLimiter> (r, l);
}
} // namespace mr::dynamics
