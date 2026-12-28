// Gates and expanders. Each has its own idea of when and how to close.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
constexpr double kShut = -100.0;            // dB; below this the gate is silent

inline double gateGain (double db) noexcept { return db >= 0.0 ? 1.0 : (db <= kShut ? 0.0 : fromDb (db)); }
inline double louder (const Block& b, int i) noexcept { return std::max (std::abs ((double) b.left[i]), std::abs ((double) b.right[i])); }

// Peak of the last few milliseconds in dB, computed only when it changes.
class HeldLevel
{
public:
    void prepare (double fs, double ms)       { hold_.prepare ((int) std::ceil (0.001 * ms * fs)); reset(); }
    void reset() noexcept                     { hold_.reset(); last_ = -1.0; db_ = -180.0; }
    double process (double magnitude) noexcept
    {
        const double p = hold_.process (magnitude);
        if (p != last_) { last_ = p; db_ = toDb (p); }
        return db_;
    }
private:
    SlidingMax hold_;
    double last_ = -1.0, db_ = -180.0;
};

class GateBlock : public DynBlock
{
public:
    explicit GateBlock (const EffectInfo& info) : DynBlock (info, "Gain") {}
protected:
    void write (Block& b, int i, double g) noexcept { b.left[i] = toFloat (g * b.left[i]); b.right[i] = toFloat (g * b.right[i]); }
    double fs_ = 48000.0;
};

// --- plain fade ------------------------------------------------------------------------
class QuietFloor final : public GateBlock
{
public:
    enum Param { threshold, decay, level };
    using GateBlock::GateBlock;
    void prepare (double fs, int) override { fs_ = fs; heard_.prepare (fs, 10.0); level_.prepare (fs, 12.0); updateAll(); reset(); }
    void reset() noexcept override { heard_.reset(); level_.snap(); open_ = false; db_ = kShut; show (db_); }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double l = heard_.process (louder (b, i));
            if (l >= threshold_) open_ = true; else if (l < threshold_ - 3.0) open_ = false;
            // Opening is a straight line in gain over one millisecond, closing one in dB.
            if (open_) { if (db_ < 0.0) { gain_ = std::min (1.0, gateGain (db_) + 1.0 / (0.001 * fs_)); db_ = gain_ >= 1.0 ? 0.0 : toDb (gain_); } }
            else db_ = std::max (kShut, db_ - fall_);
            write (b, i, gateGain (db_) * level_.next());
        }
        show (db_);
    }
protected:
    void update (int index) noexcept override
    {
        if (index == threshold) threshold_ = value (threshold);
        if (index == decay)     fall_ = 60.0 / (0.001 * value (decay) * fs_);
        if (index == level)     level_.set (dsp::dbToGain (value (level)));
    }
private:
    HeldLevel heard_;
    Glide level_;
    double threshold_ = -60.0, fall_ = 0.01, db_ = kShut, gain_ = 0.0;
    bool open_ = false;
};

// --- two thresholds and a hold --------------------------------------------------------------
class LatchDoor final : public GateBlock
{
public:
    enum Param { open, close, hold, decay, level, scLow, scHigh, range, sidechain };
    using GateBlock::GateBlock;
    void prepare (double fs, int) override
    {
        fs_ = fs;
        release_ = std::exp (-1000.0 / (5.0 * fs));
        level_.prepare (fs, 12.0);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (auto& f : low_) f.reset();
        for (auto& f : high_) f.reset();
        peak_ = 0.0; open_ = false; held_ = 0; db_ = floor_; edge_ = 1.0; from_ = 0.0;
        level_.snap();
        show (db_);
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            double k;
            if (external_ && b.sidechain != nullptr) k = std::abs (filtered (0, b.sidechain[i]));
            else k = std::max (std::abs (filtered (0, b.left[i])), std::abs (filtered (1, b.right[i])));
            peak_ = std::max (k, peak_ * release_);
            if (peak_ >= openAt_)
            {
                if (! open_) { open_ = true; from_ = gateGain (db_); edge_ = 0.0; }
                held_ = holdFor_;
            }
            else if (open_)
            {
                if (peak_ >= closeAt_) held_ = holdFor_;       // between the thresholds it keeps its state
                else if (--held_ < 0) open_ = false;
            }
            double g;
            if (open_)
            {
                edge_ = std::min (1.0, edge_ + 1.0 / (0.0002 * fs_));
                g = from_ + (1.0 - from_) * (0.5 - 0.5 * std::cos (kPi * edge_));
                db_ = g >= 1.0 ? 0.0 : toDb (g);
            }
            else { db_ = std::max (floor_, db_ - fall_); g = gateGain (db_); }
            write (b, i, g * level_.next());
        }
        show (db_);
    }
protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case open: case close:
                openAt_ = dsp::dbToGain (value (open));
                closeAt_ = std::min (openAt_, dsp::dbToGain (value (close)));     // Close above Open counts as equal
                break;
            case hold:   holdFor_ = (int) std::lround (0.001 * value (hold) * fs_); break;
            case decay:  fall_ = 60.0 / (0.001 * value (decay) * fs_); break;
            case level:  level_.set (dsp::dbToGain (value (level))); break;
            case scLow:  lowOn_ = value (scLow) > 20.5; for (auto& f : low_) f.highpass (fs_, value (scLow), kButterworth); break;
            case scHigh: highOn_ = value (scHigh) < 19900.0; for (auto& f : high_) f.lowpass (fs_, value (scHigh), kButterworth); break;
            case range:  floor_ = atMin (range) ? kShut : value (range); break;
            case sidechain: external_ = choice (sidechain) == 1; break;
            default: break;
        }
    }
private:
    double filtered (int c, double x) noexcept { if (lowOn_) x = low_[c].process (x); return highOn_ ? high_[c].process (x) : x; }
    dsp::Biquad low_[2], high_[2];
    Glide level_;
    double release_ = 0.99, peak_ = 0.0, openAt_ = 0.003, closeAt_ = 0.0015, fall_ = 0.01, floor_ = kShut, db_ = kShut, edge_ = 1.0, from_ = 0.0;
    int holdFor_ = 0, held_ = 0;
    bool open_ = false, external_ = false, lowOn_ = false, highOn_ = false;
};

// --- expanders -------------------------------------------------------------------------------
// Below the threshold every dB of level costs `slope` dB of gain, down to a floor.
class ExpanderBlock : public GateBlock
{
public:
    using GateBlock::GateBlock;
    void prepare (double fs, int) override { fs_ = fs; heard_.prepare (fs, 12.0); level_.prepare (fs, 12.0); level_.set (1.0); updateAll(); reset(); }
    void reset() noexcept override { heard_.reset(); level_.snap(); db_ = floor_; show (db_); }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double under = threshold_ - heard_.process (louder (b, i));
            const double goal = under > 0.0 ? std::max (floor_, -slope_ * under) : 0.0;
            db_ += (goal > db_ ? up_ : down_) * (goal - db_);
            if (goal == 0.0 && db_ > -1.0e-6) db_ = 0.0;
            write (b, i, gateGain (db_) * level_.next());
        }
        show (db_);
    }
protected:
    void times (double openMs, double closeMs) noexcept { up_ = 1.0 - std::exp (-1000.0 / (openMs * fs_)); down_ = 1.0 - std::exp (-1000.0 / (closeMs * fs_)); }
    HeldLevel heard_;
    Glide level_;
    double threshold_ = -40.0, slope_ = 1.0, floor_ = kShut, up_ = 1.0, down_ = 0.001, db_ = kShut;
};

class PalmShutter final : public ExpanderBlock
{
public:
    enum Param { gate, range, level };
    using ExpanderBlock::ExpanderBlock;
protected:
    void update (int index) noexcept override
    {
        if (index == level) { level_.set (dsp::dbToGain (value (level))); return; }
        const double k = 0.1 * value (gate), low = choice (range) == 1 ? -90.0 : -70.0;
        threshold_ = low + (-20.0 - low) * k;
        slope_ = 2.0 * std::pow (10.0, k) - 1.0;                    // 1:2 to 1:20
        floor_ = kShut;
        times (0.3, 180.0 * std::pow (12.0 / 180.0, k));
    }
};

class TwoStepHush final : public ExpanderBlock
{
public:
    enum Param { threshold, amount };
    using ExpanderBlock::ExpanderBlock;
protected:
    void update (int) noexcept override
    {
        const bool more = choice (amount) == 1;
        threshold_ = value (threshold);
        slope_ = more ? 3.0 : 1.0;                                  // 1:4 and 1:2
        floor_ = more ? -60.0 : -20.0;
        times (1.0, 120.0);
    }
};

// --- follows the end of the note ---------------------------------------------------------------
class DecayKeeper final : public GateBlock
{
public:
    enum Param { threshold, release, detect };
    static constexpr double kBlend = 12.0;
    using GateBlock::GateBlock;
    void prepare (double fs, int) override
    {
        fs_ = fs;
        heard_.prepare (fs, 14.0);
        window_ = std::max (1, (int) std::lround (0.05 * fs / kEvery));
        past_.assign ((size_t) window_, -180.0);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        heard_.reset(); std::fill (past_.begin(), past_.end(), -180.0);
        at_ = 0; every_ = 0; speed_ = 0.0; smooth_ = -180.0; time_ = 1.0; db_ = on_ ? kShut : 0.0; closing_ = true;
        show (db_);
    }
    void process (Block& b) noexcept override
    {
        const double ease = 1.0 - std::exp (-1.0 / (0.004 * fs_)), quick = 1.0 - std::exp (-1.0 / (0.0007 * fs_));
        for (int i = 0; i < b.numSamples; ++i)
        {
            // Without a side chain from the host the rig input is taken to be this block's own.
            const double k = rig_ && b.sidechain != nullptr ? std::abs ((double) b.sidechain[i]) : louder (b, i);
            const double l = heard_.process (k);
            smooth_ += (l > smooth_ ? quick : ease) * (l - smooth_);
            if (--every_ <= 0)
            {
                every_ = kEvery;
                speed_ = std::max (0.0, past_[(size_t) at_] - smooth_) / 0.05;       // dB per second over 50 ms
                past_[(size_t) at_] = smooth_;
                if (++at_ >= window_) at_ = 0;
            }
            double goal = 0.0;
            if (on_)
            {
                const double above = smooth_ - threshold_;
                if (closing_ ? above < 2.0 : above < 0.0)
                {
                    // Silence after the Release time. A note that was cut off ends faster than that.
                    if (! closing_) { closing_ = true; time_ = 0.0; rush_ = 1.0; }
                    rush_ = std::max (rush_, speed_ * seconds_ / 120.0);
                    time_ = std::min (1.0, time_ + rush_ / (seconds_ * fs_));
                    goal = time_ >= 1.0 ? kShut : -0.5 * kBlend - 54.0 * time_ * time_;
                }
                else
                {
                    closing_ = false;
                    // The gain bends down until it falls as fast as the note itself.
                    if (above < kBlend) { const double d = kBlend - above; goal = -d * d / (2.0 * kBlend); }
                }
            }
            db_ = goal > db_ ? db_ + quick * (goal - db_) : goal;
            if (goal == 0.0 && db_ > -1.0e-6) db_ = 0.0;
            write (b, i, gateGain (db_));
        }
        show (db_);
    }
protected:
    void update (int index) noexcept override
    {
        if (index == threshold) { on_ = value (threshold) > 0.05; threshold_ = -90.0 + 0.6 * value (threshold); }
        if (index == release)   seconds_ = 0.02 * std::pow (100.0, 0.01 * value (release));
        if (index == detect)    rig_ = choice (detect) == 0;
    }
private:
    static constexpr int kEvery = 32;
    HeldLevel heard_;
    std::vector<double> past_;
    int window_ = 1, at_ = 0, every_ = 0;
    double threshold_ = -72.0, seconds_ = 0.08, speed_ = 0.0, smooth_ = -180.0, time_ = 1.0, rush_ = 1.0, db_ = kShut;
    bool on_ = true, rig_ = true, closing_ = true;
};

// --- range and colour ------------------------------------------------------------------------------
class RackShutter final : public GateBlock
{
public:
    enum Param { threshold, range, gate, colour };
    using GateBlock::GateBlock;
    void prepare (double fs, int) override
    {
        fs_ = fs;
        heard_.prepare (fs, 14.0);
        tint_.prepare (fs, 12.0);
        const int factor = factorFor (fs, 2);
        for (int c = 0; c < 2; ++c) { over_[c].setFactor (factor); block_[c].set (fs, 5.0); }
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        heard_.reset(); tint_.snap();
        for (int c = 0; c < 2; ++c) { over_[c].reset(); block_[c].reset(); }
        open_ = false; db_ = -range_;
        show (db_);
    }
    void process (Block& b) noexcept override
    {
        const double up = 1.0 - std::exp (-1.0 / (0.0005 * fs_));
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double l = heard_.process (louder (b, i));
            if (l >= threshold_) open_ = true; else if (l < threshold_ - gap_) open_ = false;
            const double goal = open_ ? 0.0 : -range_;
            db_ += (goal > db_ ? up : down_) * (goal - db_);
            if (goal == 0.0 && db_ > -1.0e-6) db_ = 0.0;
            const double g = db_ >= 0.0 ? 1.0 : fromDb (db_), t = tint_.next();
            double x[2] { g * b.left[i], g * b.right[i] };
            if (t > 0.0)
                for (int c = 0; c < 2; ++c)
                    // A one-sided bend: twice the frequency, 40 dB below a -12 dBFS tone and growing with it.
                    x[c] += t * block_[c].high (over_[c].process (x[c], [] (double v) { const double q = v * v; return 0.0796 * q / (1.0 + 0.5 * q); }));
            b.left[i] = toFloat (x[0]); b.right[i] = toFloat (x[1]);
        }
        show (db_);
    }
protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case threshold: threshold_ = value (threshold); break;
            case range:     range_ = value (range); break;
            case gate:
            {
                const double k = 0.01 * value (gate);
                down_ = 1.0 - std::exp (-1000.0 / (400.0 * std::pow (0.01, k) * fs_));   // 400 to 4 ms
                gap_ = 6.0 - 5.0 * k;
                break;
            }
            case colour: tint_.set (isOn (colour) ? 1.0 : 0.0); break;
            default: break;
        }
    }
private:
    HeldLevel heard_;
    Glide tint_;
    dsp::Oversampler over_[2];
    dsp::OnePole block_[2];
    double threshold_ = -90.0, range_ = 40.5, gap_ = 4.0, down_ = 0.001, db_ = 0.0;
    bool open_ = false;
};
} // namespace

void addGates (Registry& r)
{
    const auto db = [] (const char* id, const char* name, float min, float max, float def) { return linear (id, name, Unit::decibel, min, max, def); };
    EffectInfo i;
    i.method = Method::behavioural;

    i.id = "dynamics.soft-gate"; i.name = "Quiet Floor"; i.reference = "Line 6 Noise Gate";
    i.note = "Closed effect with three controls and one published sentence: it attenuates below the threshold, Decay sets the fade. Opening time and the 3 dB between opening and closing are ours. Decay is the time to -60 dB.";
    i.params = { db ("threshold", "Threshold", -96, 0, -60), logParam ("decay", "Decay", Unit::milliseconds, 5, 2000, 150, 150), db ("level", "Level", -24, 12, 0) };
    addBlock<QuietFloor> (r, i);

    i.id = "dynamics.hard-gate"; i.name = "Latch Door"; i.reference = "Line 6 Hard Gate";
    i.note = "Closed effect; its two thresholds, hold, decay and level are published, ranges and opening time are not. Side chain filter, range and external input are additions. With nothing routed to the external side chain the gate listens to its own input.";
    i.params = { db ("open", "Open Threshold", -96, 0, -50), db ("close", "Close Threshold", -96, 0, -56), logParam ("hold", "Hold", Unit::milliseconds, 0, 500, 40, 40), logParam ("decay", "Decay", Unit::milliseconds, 1, 2000, 50, 100),
                 db ("level", "Level", -24, 12, 0), logParam ("scLow", "Side chain low cut", Unit::hertz, 20, 1000, 20, 150), logParam ("scHigh", "Side chain high cut", Unit::hertz, 500, 20000, 20000, 4000),
                 db ("range", "Range", -100, 0, -100), choices ("sidechain", "Side chain", { "Internal", "External" }, 0) };
    addBlock<LatchDoor> (r, i);

    i.id = "dynamics.tight-gate"; i.name = "Palm Shutter"; i.reference = "Horizon Devices Precision Drive, gate section";
    i.note = "One knob is described by its two ends, loose and subtle to fast and hard, and the extended range by its floor of -90 dB. No circuit or other numbers are published: threshold travel, slope and times are ours.";
    i.params = { knob ("gate", "Gate", 3.0f), choices ("range", "Gate Range", { "Normal", "Extended" }, 0), db ("level", "Level", -24, 12, 0) };
    addBlock<PalmShutter> (r, i);

    i.id = "dynamics.two-step-expander"; i.name = "Two Step Hush"; i.reference = "Darkglass Anagram Noise Suppressor";
    i.note = "Closed effect with a threshold and two strengths; neither ratio nor reduction is published. Less is 1:2 down to -20 dB, More 1:4 down to -60 dB.";
    i.params = { db ("threshold", "Threshold", -80, 0, -40), choices ("amount", "Amount", { "Less", "More" }, 1) };
    addBlock<TwoStepHush> (r, i);

    i.id = "dynamics.decay-keeper"; i.name = "Decay Keeper"; i.reference = "BOSS NOISE SUPPRESSOR (GX-100, GT-1000)";
    i.note = "Published: suppression follows the envelope of the guitar, Release is the time until the noise reaches zero, and the detector can listen elsewhere. The law is ours. "
             "Rig input listens to the side chain; when the host routes nothing there, the block listens to its own input.";
    i.params = { linear ("threshold", "Threshold", Unit::percent, 0, 100, 30), linear ("release", "Release", Unit::percent, 0, 100, 30), choices ("detect", "Detect", { "Rig input", "Block input" }, 0) };
    addBlock<DecayKeeper> (r, i);

    i.id = "dynamics.rack-shutter"; i.name = "Rack Shutter"; i.reference = "Nembrini Audio Analog Rack Noise Gate";
    i.note = "Third-party plug-in; ranges, defaults and the meaning of each knob are published, its tube stage is mentioned without data. Closing times, hysteresis and the amount of colour are ours.";
    i.params = { db ("threshold", "Threshold", -120, 0, -90), db ("range", "Range", 0, 100, 40.5f), linear ("gate", "Gate", Unit::percent, 0, 100, 38.7f), toggle ("colour", "Colour", true) };
    addBlock<RackShutter> (r, i);
}
} // namespace mr::dynamics
