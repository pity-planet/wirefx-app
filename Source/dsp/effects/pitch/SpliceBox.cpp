// The studio harmonizer of 1977: one memory, one voice, eight things to do with it.
#include "BlockTools.h"
#include "SpliceReader.h"

namespace mr::pitch
{
namespace
{
class SpliceBox : public PitchBlock
{
public:
    enum Param { manual, function, algorithm, mainDelay, feedMain, feedDelay, lowEq, highEq, onlyDelay, repeat, mainLevel, delayLevel, outputs, mix };
    enum Function { norm, extend, sharp, flat, delay, random, flange, reverse };
    using PitchBlock::PitchBlock;
    double tailSeconds() const noexcept override { const double loop = 0.98 * std::max (share (feedMain), share (feedDelay)); return isOn (repeat) ? 60.0 : 0.9 * (loop > 0.01 ? 1.0 + 6.9 / -std::log (loop) : 1.0); }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Pitch ratio"; }
    float readout (int) const noexcept override { return ratio_.load (std::memory_order_relaxed); }

    void reset() noexcept override
    {
        memory_.reset(); voice_.reset(); back_.reset(); only_.reset(); in_[0].reset(); in_[1].reset(); out_.reset(); low_.reset(); high_.reset();
        for (auto* g : { &manual_, &feedA_, &feedB_, &levelA_, &levelB_, &apart_, &mix_ }) g->snap();
        lastA_ = lastB_ = 0.0; sweep_ = 0.0; place_ = 200.0; aim_ = 600.0; mode_ = whole (function); fade_ = 1.0; noise_ = dsp::Noise (0x949u); loopAt_ = 0; loopLength_ = (int) (0.4 * fs()); count_ = 0; tune(); voice_.reset();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double dryL = b.left[i], dryR = b.right[i], x = 0.5 * (dryL + dryR);
            // --- what goes into the memory: 15 kHz wide, and never beyond what the converter takes
            low_.next(); high_.next();
            const double feed = high_.process (0, low_.process (0, feedA_.next() * lastA_ + feedB_.next() * lastB_));
            double w = in_[1].process (in_[0].process (x + feed)); w = std::abs (w) < 0.9 ? w : std::copysign (0.9 + 0.1 * std::tanh ((std::abs (w) - 0.9) / 0.1), w);
            const bool hold = isOn (repeat);
            // Repeat: the last 400 ms go round, a short fade over the seam.
            if (hold)
            {
                const double t = (double) loopAt_ / loopLength_, edge = std::min (1.0, std::min (t, 1.0 - t) * 100.0);
                const float* past = memory_.newest(); w = past[-(loopLength_ - 1)] * (0.3 + 0.7 * edge); if (++loopAt_ >= loopLength_) loopAt_ = 0;
            }
            else loopAt_ = 0;
            memory_.push ((float) w);
            const float* newest = memory_.newest();

            if (whole (function) != mode_) { fade_ -= edge_; if (fade_ <= 0.0) { fade_ = 0.0; mode_ = whole (function); tune(); voice_.reset(); back_.reset(); } } else fade_ = std::min (1.0, fade_ + edge_);
            const double m = manual_.next();
            if (--count_ <= 0) { count_ = 16; tune (m); }
            double y = 0.0;
            if (mode_ == reverse) y = back_.next (newest, std::max (0.0125, 0.001 * step (mainDelay)) * fs(), 1.0, memory_.size());
            else if (mode_ == delay || mode_ == random || mode_ == flange)
            {
                place_ += std::clamp (aim_ - place_, -slope_, slope_);
                if (mode_ == random && std::abs (aim_ - place_) < 1.0) aim_ = 40.0 + (0.5 + 0.5 * noise_.next()) * 0.025 * fs();
                if (mode_ == flange && std::abs (aim_ - place_) < 1.0) aim_ = aim_ > 200.0 ? 2.0 : 0.010 * fs();
                const double p = place_ + base_; const int k = (int) p; const double f = p - k;
                // Third order between four neighbours: the place moves slowly.
                const double a = newest[-k + 1 > 0 ? 0 : -k + 1], c = newest[-k], d = newest[-k - 1], e = newest[-k - 2];
                y = ((((0.5 * (e - a) + 1.5 * (c - d)) * f + (a - 2.5 * c + 2.0 * d - 0.5 * e)) * f) + 0.5 * (d - a)) * f + c;
            }
            else y = voice_.next (newest);
            y = out_.process (y) * fade_;
            const double plain = only_.process (w);
            lastA_ = y; lastB_ = plain;
            const double a = levelA_.next() * y, d = levelB_.next() * plain, s = apart_.next(), q = mix_.next();
            b.left[i] = (float) ((1.0 - q) * dryL + q * (a + (1.0 - s) * d)); b.right[i] = (float) ((1.0 - q) * dryR + q * (d + (1.0 - s) * a));
        }
        showVoiceDelay (0.0);
    }

private:
    static double grid (double ms) noexcept { return 6.25 * std::round (ms / 6.25); }
    double step (int index) const noexcept { return grid (value (index)); }
    void tune() noexcept { tune (manual_.value()); }
    void tune (double p) noexcept
    {
        double r = 1.0; const double wait = 0.001 * step (mainDelay) * fs();
        switch (mode_)
        {
            case norm: case extend: r = 0.25 * std::pow (8.0, p / 10.0); if (std::abs (r - 1.0) < 0.0035) r = 1.0; break;
            case sharp: r = 1.0 + 0.007 * p; break;
            case flat:  r = 1.0 - 0.007 * p; break;
            default: break;
        }
        ratio_.store ((float) r, std::memory_order_relaxed);
        // Extend gives the voice a longer piece of sound instead of a delay.
        voice_.setSpeed (r); voice_.setSegment (mode_ == extend ? std::max (0.0125, 0.001 * step (mainDelay)) : 0.026); voice_.setBase (mode_ == extend ? 0.0 : wait);
        voice_.setSeam (whole (algorithm) == 0 ? SpliceReader::Seam::hard : whole (algorithm) == 1 ? SpliceReader::Seam::soft : SpliceReader::Seam::smart);
        base_ = mode_ == delay ? wait : mode_ == random ? wait : mode_ == flange ? 2.0 : 0.0;
        if (mode_ == delay) { aim_ = 40.0; slope_ = 0.5; }
        else if (mode_ == random) slope_ = 0.0008 * std::pow (30.0, p / 10.0);
        else if (mode_ == flange) slope_ = 0.0004 * std::pow (120.0, p / 10.0);
    }
    void setUp (int) override
    {
        memory_.prepare ((int) (1.25 * fs()) + 2048); voice_.prepare (fs()); back_.prepare (fs()); only_.prepare (fs(), 400.0);
        const double top = std::min (15000.0, 0.45 * fs()); in_[0].lowpass (fs(), top, 0.5412); in_[1].lowpass (fs(), top, 1.3066); out_.lowpass (fs(), top, 0.7071);
        low_.prepare (fs(), Shelf::Side::low, 250.0, 0.7071); high_.prepare (fs(), Shelf::Side::high, 3000.0, 0.7071);
        manual_.prepare (fs(), 12.0); for (auto* g : { &feedA_, &feedB_, &levelA_, &levelB_, &apart_, &mix_ }) g->prepare (fs(), 12.0);
        edge_ = 1.0 / (0.004 * fs()); mode_ = whole (function);
    }
    void changed (int) noexcept override
    {
        manual_.set (value (manual)); feedA_.set (0.98 * share (feedMain)); feedB_.set (0.98 * share (feedDelay)); low_.set (value (lowEq)); high_.set (value (highEq));
        levelA_.set (share (mainLevel)); levelB_.set (share (delayLevel)); apart_.set (whole (outputs) == 1 ? 1.0 : 0.0); mix_.set (share (mix)); only_.setSamples (0.001 * step (onlyDelay) * fs());
    }

    History memory_;
    SpliceReader voice_;
    ReverseReader back_;
    FadeDelay only_;
    dsp::Biquad in_[2], out_;
    Shelf low_, high_;
    Glide manual_, feedA_, feedB_, levelA_, levelB_, apart_, mix_;
    dsp::Noise noise_;
    std::atomic<float> ratio_ { 1.0f };
    double lastA_ = 0.0, lastB_ = 0.0, sweep_ = 0.0, place_ = 200.0, aim_ = 600.0, slope_ = 0.001, base_ = 0.0, fade_ = 1.0, edge_ = 0.005;
    int mode_ = sharp, count_ = 0, loopAt_ = 0, loopLength_ = 19200;
};
} // namespace

void addSpliceBox (Registry& r)
{
    const auto time = [] (const char* id, const char* name, float def) { return knob (id, name, Unit::milliseconds, 0.0f, 393.75f, def, 0.5f, true); };
    EffectInfo i;
    i.id = "pitch.splice-box"; i.name = "Splice Box"; i.category = "Pitch"; i.reference = "Eventide H949 Harmonizer"; i.method = Method::behavioural;
    i.note = "After the maker's manual: the eight functions, delays in steps of 6.25 ms up to 393.75, 400 ms that repeat, ratios from 0.25 to 2, micro shifts up to 7 %, feedback of both outputs through two shelves, a band of 15 kHz. "
             "Algorithm 1 fades slowly from piece to piece, 2 looks for a place where the wave fits; Hard cuts, as the H910 before it did. Lengths of pieces and fades, the corners of the shelves and the speeds of Random and Flange are ours. "
             "Hard, the levels, Outputs and Mix are additions.";
    i.params = { knob ("manual", "Manual", Unit::none, 0.0f, 10.0f, 1.2f), pick ("function", "Function", { "Normal", "Extend", "Micro Sharp", "Micro Flat", "Delay", "Random", "Flange", "Reverse" }, 2),
                 pick ("algorithm", "Algorithm", { "Hard", "1", "2" }, 2), time ("mainDelay", "Main Delay", 18.75f), knob ("feedMain", "Main Feedback", Unit::percent, 0.0f, 100.0f, 0.0f), knob ("feedDelay", "Dly Only Feedback", Unit::percent, 0.0f, 100.0f, 0.0f),
                 knob ("lowEq", "Low EQ", Unit::decibel, -12.0f, 12.0f, 0.0f), knob ("highEq", "High EQ", Unit::decibel, -12.0f, 12.0f, 0.0f), time ("onlyDelay", "Delay Only", 0.0f), toggle ("repeat", "Repeat", false),
                 knob ("mainLevel", "Main Level", Unit::percent, 0.0f, 100.0f, 100.0f), knob ("delayLevel", "Delay Level", Unit::percent, 0.0f, 100.0f, 0.0f), pick ("outputs", "Outputs", { "Together", "Main left, delay right" }, 0), knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 45.0f) };
    addBlock<SpliceBox> (r, i);
}
} // namespace mr::pitch
