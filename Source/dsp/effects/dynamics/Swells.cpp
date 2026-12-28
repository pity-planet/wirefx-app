// Two digital swells: one restarts on every note, one opens and closes with the level.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
inline double louder (const Block& b, int i) noexcept { return std::max (std::abs ((double) b.left[i]), std::abs ((double) b.right[i])); }

class LowBow final : public DynBlock
{
public:
    enum Param { sens, rise, level, mix };
    explicit LowBow (const EffectInfo& info) : DynBlock (info, "Gain") {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        // One period of 31 Hz: the peak of a low B stands still in it.
        hold_.prepare ((int) std::ceil (0.0323 * fs));
        lag_ = 1.0 - std::exp (-1.0 / (0.060 * fs));
        for (auto* g : { &level_, &mix_ }) g->prepare (fs, 12.0);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        hold_.reset(); last_ = -1.0; fast_ = -120.0; slow_ = -120.0;
        time_ = 1.0; gain_ = 1.0; muting_ = 0.0; since_ = 1.0e9;
        for (auto* g : { &level_, &mix_ }) g->snap();
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double p = hold_.process (louder (b, i));
            if (p != last_) { last_ = p; fast_ = std::max (-120.0, toDb (p)); }
            since_ += 1.0 / fs_;
            // An onset is a jump of the peak against its own recent past.
            if (fast_ > slow_ + 5.0 && fast_ > onset_ && since_ > 0.08) { since_ = 0.0; muting_ = 0.003; start_ = gain_; }
            // While the new note builds up it is the reference for the next one.
            if (since_ < 0.08) slow_ = std::max (slow_, fast_);
            else slow_ += (fast_ < slow_ ? 3.0 : 1.0) * lag_ * (fast_ - slow_);

            if (muting_ > 0.0)
            {
                muting_ -= 1.0 / fs_;
                gain_ = start_ * std::max (0.0, muting_ / 0.003);
                time_ = 0.0;
            }
            else if (time_ < 1.0) { time_ = std::min (1.0, time_ + 1.0 / (seconds_ * fs_)); gain_ = time_ * time_; }
            const double wet = mix_.next(), g = level_.next() * (wet * gain_ + 1.0 - wet);
            b.left[i] = toFloat (g * b.left[i]); b.right[i] = toFloat (g * b.right[i]);
        }
        show (std::max (-100.0, toDb (gain_)));
    }

protected:
    void update (int index) noexcept override
    {
        if (index == sens)  onset_ = -10.0 - 0.45 * value (sens);
        if (index == rise)  seconds_ = 0.03 * std::pow (100.0, 0.01 * value (rise));
        if (index == level) level_.set (dsp::dbToGain (value (level)));
        if (index == mix)   mix_.set (0.01 * value (mix));
    }

private:
    double fs_ = 48000.0, lag_ = 0.001, last_ = -1.0, fast_ = -120.0, slow_ = -120.0, onset_ = -32.0, seconds_ = 0.3;
    double time_ = 1.0, gain_ = 1.0, muting_ = 0.0, start_ = 1.0, since_ = 1.0e9;
    SlidingMax hold_;
    Glide level_, mix_;
};

class TideIn final : public DynBlock
{
public:
    enum Param { threshold, attack, decay, level };
    explicit TideIn (const EffectInfo& info) : DynBlock (info, "Gain") {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        hold_.prepare ((int) std::ceil (0.016 * fs));
        jump_.assign ((size_t) std::max (1, (int) std::lround (0.010 * fs / kEvery)), -120.0);
        level_.prepare (fs, 12.0);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        hold_.reset(); std::fill (jump_.begin(), jump_.end(), -120.0);
        last_ = -1.0; db_ = -120.0; at_ = every_ = 0; open_ = false; phase_ = 0.0; dip_ = 1.0; since_ = 1.0;
        level_.snap();
        show (-100.0);
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double p = hold_.process (louder (b, i));
            if (p != last_) { last_ = p; db_ = std::max (-120.0, toDb (p)); }
            since_ += 1.0 / fs_;
            bool again = false;
            if (--every_ <= 0)
            {
                every_ = kEvery;
                const double before = jump_[(size_t) at_];
                jump_[(size_t) at_] = db_;
                if (++at_ >= (int) jump_.size()) at_ = 0;
                // A new note inside a held one starts the fade again, after a short dip.
                again = open_ && db_ > before + 6.0 && since_ > 0.06;
            }
            if (db_ >= threshold_) { if (! open_) { open_ = true; since_ = 0.0; } }
            else if (db_ < threshold_ - 4.0) open_ = false;
            if (again) { since_ = 0.0; dip_ = 0.0; }

            if (dip_ < 1.0)
            {
                dip_ += 1.0 / (0.004 * fs_);
                phase_ *= std::max (0.0, 1.0 - 1.0 / (0.0008 * fs_));
                if (dip_ >= 1.0) { dip_ = 1.0; phase_ = 0.0; }
            }
            else phase_ = open_ ? std::min (1.0, phase_ + up_) : std::max (0.0, phase_ - down_);
            const double g = level_.next() * std::sin (0.5 * kPi * phase_);
            b.left[i] = toFloat (g * b.left[i]); b.right[i] = toFloat (g * b.right[i]);
        }
        show (std::max (-100.0, toDb (std::sin (0.5 * kPi * phase_))));
    }

protected:
    void update (int index) noexcept override
    {
        if (index == threshold) threshold_ = value (threshold);
        if (index == attack)    up_ = 1000.0 / (value (attack) * fs_);
        if (index == decay)     down_ = 1000.0 / (value (decay) * fs_);
        if (index == level)     level_.set (dsp::dbToGain (value (level)));
    }

private:
    static constexpr int kEvery = 16;
    double fs_ = 48000.0, last_ = -1.0, db_ = -120.0, threshold_ = -45.0, up_ = 0.001, down_ = 0.001, phase_ = 0.0, dip_ = 1.0, since_ = 1.0;
    int at_ = 0, every_ = 0;
    bool open_ = false;
    std::vector<double> jump_;
    SlidingMax hold_;
    Glide level_;
};
} // namespace

void addSwells (Registry& r)
{
    EffectInfo i;
    i.method = Method::behavioural;
    i.id = "dynamics.slow-bow-bass"; i.name = "Low Bow"; i.reference = "BOSS BASS SLOW GEAR";
    i.note = "The bass version has no analogue original. Published: a sensitivity, a rise time up to the maximum, a level. Onset detection, the curve and all numbers are ours. Mix is an addition.";
    i.params = { linear ("sens", "Sens", Unit::percent, 0, 100, 50), linear ("rise", "Rise Time", Unit::percent, 0, 100, 20), linear ("level", "Level", Unit::decibel, -24, 12, 2), mixParam() };
    addBlock<LowBow> (r, i);

    i.id = "dynamics.auto-swell"; i.name = "Tide In"; i.reference = "Line 6 Autoswell";
    i.note = "Closed effect; its four controls are published without ranges. Fade shape, the 4 dB between opening and closing and the restart on a 6 dB jump are ours.";
    i.params = { linear ("threshold", "Threshold", Unit::decibel, -80, 0, -45), logParam ("attack", "Attack", Unit::milliseconds, 10, 8000, 300, 500), logParam ("decay", "Decay", Unit::milliseconds, 10, 8000, 400, 500),
                 linear ("level", "Level", Unit::decibel, -24, 12, 1) };
    addBlock<TideIn> (r, i);
}
} // namespace mr::dynamics
