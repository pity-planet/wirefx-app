// Level and grain of a bass.
//
//   Low Control   the detector listens behind the gain cell, through a low cut of its own; dry sound beside it
//   Split Grain   low band: compressor only;  above it up to seven bands, each bent for itself
//   Bow In        every note swells; in the second mode the notes before it ring on while it does
#include "DynamicsDsp.h"
#include "../filter/Strikes.h"
#include "../reverb/HeldGrains.h"

namespace mr::dynamics
{
namespace
{
// ------------------------------------------------------------------------------------------
class LowControl : public DynBlock
{
public:
    enum { pInput, pAttack, pRelease, pMix, pLowCut, pOutput, pRatio, pTone, pColour, kCount };
    using DynBlock::DynBlock;
    void prepare (double fs, int) override
    {
        fs_ = fs; for (auto* g : { &in_, &out_, &mix_, &colour_, &corner_ }) g->prepare (fs, 12.0);
        for (auto& s : side_) { s.over.setFactor (factorFor (fs, 2)); s.dry.prepare (factorFor (fs, 2)); }
        dip_.prepare (fs); updateAll(); reset();
    }
    void reset() noexcept override
    {
        for (auto* g : { &in_, &out_, &mix_, &colour_, &corner_ }) g->snap();
        for (auto& s : side_) { s.over.reset(); s.dry.reset(); s.tone.reset(); }
        tone_ = choice (pTone); setTone(); cut_.reset(); cut_.highpass (fs_, corner_.value(), kButterworth); cutLate_ = 0;
        reduction_ = level_ = 0.0; dip_.reset(); show (0.0);
    }
    void process (Block& b) noexcept override
    {
        constexpr double kThreshold = -27.0;
        const double slope[3] { 1.0, 3.0, 9.0 }, k = slope[choice (pRatio)];       // of the reduction against the level behind the cell: ratio - 1
        double most = 0.0;
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double gi = in_.next(), go = out_.next(), m = mix_.next(), c = colour_.next(); corner_.next();
            if (corner_.moving() && ++cutLate_ >= 16) { cutLate_ = 0; cut_.highpass (fs_, corner_.value(), kButterworth); }
            if (dip_.next (tone_ != choice (pTone))) { tone_ = choice (pTone); setTone(); }
            const double g = gi * fromDb (-reduction_);
            double y[2] { g * b.left[i], g * b.right[i] };
            // What leaves the cell is what the detector hears: the louder side of both, without the lows.
            const double heard = std::abs (cut_.process (std::abs (y[0]) > std::abs (y[1]) ? y[0] : y[1]));
            level_ = heard > level_ ? heard : level_ * hold_;
            // In the loop the time constant shrinks by the slope; that is taken out again so that the knobs say what they do.
            const double goal = std::max (0.0, k * (toDb (level_) - kThreshold)), rate = goal > reduction_ ? up_ / (1.0 + k) : down_;
            reduction_ = std::min (40.0, reduction_ + rate * (goal - reduction_));
            most = std::max (most, reduction_);
            for (int s = 0; s < 2; ++s)
            {
                Side& q = side_[(size_t) s];
                const double x = s == 0 ? b.left[i] : b.right[i];
                double v = q.over.process (y[s], [c] (double u) noexcept
                {
                    if (c <= 0.0) return u;
                    const double p = 2.6 * u + 0.35;                             // a little lopsided: second harmonic first
                    return u + c * ((p / std::sqrt (1.0 + 0.36 * p * p) - 0.3425287238) / 2.44 - u);
                });
                v = dip_.gain() * q.tone.process (v);
                v = go * (m * v + (1.0 - m) * q.dry.process (x));
                (s == 0 ? b.left[i] : b.right[i]) = toFloat (v);
            }
        }
        show (most);
    }
protected:
    void update (int) noexcept override
    {
        in_.set (dsp::dbToGain (value (pInput))); out_.set (dsp::dbToGain (value (pOutput))); mix_.set (0.01 * value (pMix)); colour_.set (choice (pTone) == 1 || ! isOn (pColour) ? 0.0 : 1.0); corner_.set (value (pLowCut));
        up_ = 1.0 - std::exp (-1000.0 / (value (pAttack) * fs_)); down_ = 1.0 - std::exp (-1000.0 / (value (pRelease) * fs_)); hold_ = std::exp (-1.0 / (0.012 * fs_));
    }
private:
    struct Side { dsp::Oversampler over; DryPath dry; dsp::Biquad tone; };
    void setTone() noexcept
    {
        for (auto& s : side_) { s.tone.reset(); if (tone_ == 0) s.tone.peak (fs_, 500.0, 0.6, -7.0); else if (tone_ == 2) s.tone.peak (fs_, 2000.0, 0.6, 7.0); else s.tone.bypass(); }
    }
    Glide in_, out_, mix_, colour_, corner_;
    std::array<Side, 2> side_;
    dsp::Biquad cut_;
    SwitchDip dip_;
    double fs_ = 48000.0, up_ = 0.1, down_ = 0.01, hold_ = 0.99, reduction_ = 0.0, level_ = 0.0;
    int tone_ = 1, cutLate_ = 0;
};

// ------------------------------------------------------------------------------------------
class SplitGrain : public DynBlock
{
public:
    enum { pDrive, pHigh, pLow, pSplit, pShape, pBands, pSqueezeLow, pSqueezeHigh, pMotion, pRate, pTone, pLevel, kCount };
    static constexpr int kMost = 7;
    using DynBlock::DynBlock;
    void prepare (double fs, int) override
    {
        hasBands (2);
        fs_ = fs; for (auto* g : { &drive_, &high_, &low_, &split_, &shape_, &tone_, &out_, &motion_ }) g->prepare (fs, 12.0);
        for (auto& s : side_) { s.over.setFactor (factorFor (fs, 4)); }
        dip_.prepare (fs); watch_.prepare (fs); updateAll(); reset();
    }
    void reset() noexcept override
    {
        for (auto* g : { &drive_, &high_, &low_, &split_, &shape_, &tone_, &out_, &motion_ }) g->snap();
        bands_ = choice (pBands); for (auto& s : side_) clearSide (s); dip_.reset(); watch_.reset(); turn_ = 0.0; wait_ = 0; corners(); for (auto& s : side_) for (int k = 0; k < 2; ++k) s.gain[k] = s.want[k]; show (0.0, 0.0, 0.0);
    }
    void process (Block& b) noexcept override
    {
        if (watch_.starts (b)) side_[1] = side_[0];
        const bool two = watch_.two();
        double most = 0.0, high = 0.0;
        for (int i = 0; i < b.numSamples; ++i)
        {
            for (auto* g : { &drive_, &high_, &low_, &split_, &shape_, &tone_, &out_, &motion_ }) g->next();
            if (dip_.next (bands_ != choice (pBands))) { bands_ = choice (pBands); for (auto& s : side_) for (auto& e : s.edge) e.reset(); corners(); }
            if (--wait_ <= 0) { wait_ = 16; corners(); }
            const float l = toFloat (run (side_[0], b.left[i]));
            b.right[i] = two ? toFloat (run (side_[1], b.right[i])) : l; b.left[i] = l;
            most = std::max (most, side_[0].down[0]); high = std::max (high, side_[0].down[1]);
        }
        show (std::max (most, high), most, high);
    }
protected:
    void update (int) noexcept override
    {
        drive_.set (dsp::dbToGain (4.6 * value (pDrive))); high_.set (dsp::dbToGain (value (pHigh))); low_.set (dsp::dbToGain (value (pLow))); split_.set (std::log2 (value (pSplit)));
        shape_.set (0.01 * value (pShape)); tone_.set (std::log2 (value (pTone) > 11990.0 ? 0.45 * fs_ : value (pTone)));      // at its end it is out of the way
        out_.set (dsp::dbToGain (value (pLevel))); motion_.set (0.01 * value (pMotion)); step_ = 16.0 * value (pRate) / fs_;
        for (int k = 0; k < 2; ++k) squeeze_[k] = 0.01 * value (k == 0 ? pSqueezeLow : pSqueezeHigh);
        up_ = 1.0 - std::exp (-1.0 / (0.006 * fs_)); fall_ = std::exp (-1.0 / (0.02 * fs_)); let_ = 1.0 - std::exp (-1.0 / (0.12 * fs_)); smooth_ = 1.0 - std::exp (-1.0 / (0.002 * fs_));
    }
private:
    struct Side
    {
        SplitPole split; dsp::Biquad edge[kMost - 1], dull; dsp::Oversampler over; dsp::OnePole block; DryPath align; double top[2] {}, down[2] {}; double gain[2] { 1.0, 1.0 }, want[2] { 1.0, 1.0 }, trim = 1.0;
        dsp::Oversampler late;
    };
    void clearSide (Side& s) noexcept
    {
        s.split.reset(); for (auto& e : s.edge) e.reset(); s.dull.reset(); s.over.reset(); s.block.reset(); s.late.setFactor (s.over.factor()); s.late.reset();
        for (int k = 0; k < 2; ++k) { s.top[k] = s.down[k] = 0.0; s.gain[k] = 1.0; } s.trim = 1.0;
    }
    int inner() const noexcept { return bands_ == 0 ? 1 : (bands_ == 1 ? 3 : 7); }
    void corners() noexcept
    {
        const double low = std::exp2 (split_.value()), high = fs_ * factorFor (fs_, 4); const int n = inner();
        // The upper region is cut in equal steps of pitch up to 5 kHz.
        if (split_.moving() || fresh_ != bands_ || lowAt_ != low) { lowAt_ = low; fresh_ = bands_; for (auto& s : side_) { s.split.set (fs_, low); for (int k = 0; k + 1 < n; ++k) s.edge[k].lowpass (high, low * std::pow (5000.0 / low, (k + 1.0) / n), kButterworth); s.block.set (fs_, 25.0); } }
        for (auto& s : side_) s.dull.lowpass (fs_, std::exp2 (tone_.value()), kButterworth);
        turn_ += step_; turn_ -= std::floor (turn_);
        bend_ = std::clamp (shape_.value() + motion_.value() * 0.5 * std::sin (2.0 * kPi * turn_), 0.0, 1.0);
        for (auto& s : side_) for (int k = 0; k < 2; ++k) s.want[k] = fromDb (-s.down[k]) * (1.0 + squeeze_[k] * 0.9);
    }
    // Soft at 0, hard at one half, folded over at 1.
    static double bent (double x, double t) noexcept
    {
        const double soft = x / std::sqrt (1.0 + x * x), w = x * x, hard = x / std::sqrt (std::sqrt (1.0 + w * w));
        if (t <= 0.5) return soft + 2.0 * t * (hard - soft);
        // Folded: past the top it comes back down, and out again on the other side. Round corners keep the partials within reach.
        return hard + (2.0 * t - 1.0) * (std::sin (0.5 * kPi * x) - hard);
    }
    double squeezed (Side& s, int k, double x) noexcept
    {
        const double a = std::abs (x); s.top[k] = std::max (a, s.top[k] * fall_);
        const double goal = squeeze_[k] > 0.0 ? squeeze_[k] * std::max (0.0, 0.85 * (toDb (s.top[k]) + 30.0)) : 0.0;
        s.down[k] += (goal > s.down[k] ? up_ : let_) * (goal - s.down[k]);
        s.gain[k] += smooth_ * (s.want[k] - s.gain[k]);
        return x * s.gain[k];
    }
    double run (Side& s, double x) noexcept
    {
        double lo, hi; s.split.process (x, lo, hi);
        lo = s.late.process (squeezed (s, 0, lo), [] (double v) { return v; });
        hi = squeezed (s, 1, hi);
        const int n = inner(); const double g = drive_.value(), t = bend_, clean = drive_.value() <= 1.0001 ? 1.0 : 0.0;
        // With Drive at zero nothing is bent, and the bands add up to what went in.
        const double back = clean > 0.0 ? 1.0 : 0.30 / std::pow (g, 0.28) * (1.0 + 0.12 * (n - 1)) / std::sqrt ((double) n);
        s.trim += 0.002 * (back - s.trim);
        const double pre = 3.0 * g;
        hi = s.over.process (hi, [&] (double v) noexcept
        {
            if (clean > 0.0) { for (int k = 0; k + 1 < n; ++k) s.edge[k].process (v); return v; }
            double sum = 0.0, before = 0.0;
            for (int k = 0; k < n; ++k)
            {
                const double upTo = k + 1 < n ? s.edge[k].process (v) : v;
                sum += bent (pre * (upTo - before), t); before = upTo;
            }
            return sum;
        });
        const double level = s.block.high (hi); if (clean <= 0.0) hi = level;      // it listens all the time, or it would bring old sound back
        return out_.value() * (low_.value() * lo + dip_.gain() * high_.value() * s.trim * s.dull.process (hi));
    }
    Glide drive_, high_, low_, split_, shape_, tone_, out_, motion_;
    std::array<Side, 2> side_;
    SwitchDip dip_;
    SideWatch watch_;
    double fs_ = 48000.0, squeeze_[2] {}, up_ = 0.1, fall_ = 0.9, let_ = 0.1, smooth_ = 0.01, turn_ = 0.0, step_ = 0.0, bend_ = 0.0, lowAt_ = 0.0;
    int bands_ = 0, wait_ = 0, fresh_ = -1;
};

// ------------------------------------------------------------------------------------------
class BowIn : public DynBlock
{
public:
    enum { pAttack, pDecay, pSens, pMode, pCarry, pMix, pLevel, kCount };
    explicit BowIn (const EffectInfo& info) : DynBlock (info, "Swell") {}
    void prepare (double fs, int) override
    {
        fs_ = fs; watch_.prepare (fs); cloud_.prepare (fs, 0.24); level_.prepare (fs, 12.0); mix_.prepare (fs, 12.0); updateAll(); reset();
    }
    void reset() noexcept override { watch_.reset(); cloud_.clear(); level_.snap(); mix_.snap(); swell_ = carried_ = 0.0; since_ = 1 << 28; show (-60.0); }
    double tailSeconds() const noexcept override { return choice (pMode) == 1 ? 0.2 + 0.007 * value (pCarry) : 0.2; }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double l = b.left[i], r = b.right[i];
            if (watch_.process (0.5 * (l + r)) && since_ > (int) (0.05 * fs_))
            {
                // Each Note: all that rang until now is caught and goes on by itself, at the height it had.
                if (choice (pMode) == 1) { cloud_.take (4.0, since_ / fs_ - 0.004); carried_ = 1.0; }
                since_ = 0;
            }
            if (since_ < (1 << 28)) ++since_;
            // Shut within a millisecond, then the swell. Between two notes it rests shut.
            const bool shut = since_ < (int) (0.003 * fs_);
            const double goal = shut || ! watch_.alive() ? 0.0 : swellAt (since_ / fs_);
            swell_ += (shut ? quick_ : (goal < swell_ ? calm_ : rise_)) * (goal - swell_);
            float cl = 0.0f, cr = 0.0f;
            if (carried_ > 3.0e-5) { cloud_.play (cl, cr); carried_ *= let_; } else carried_ = 0.0;
            const double wl = swell_ * l + carried_ * cl, wr = swell_ * r + carried_ * cr, m = mix_.next(), g = level_.next();
            cloud_.hear ((float) wl, (float) wr);
            b.left[i]  = toFloat (g * ((1.0 - m) * l + m * wl));
            b.right[i] = toFloat (g * ((1.0 - m) * r + m * wr));
        }
        show (std::max (-60.0, toDb (swell_)));
    }
protected:
    void update (int) noexcept override
    {
        watch_.setThreshold (-20.0 - 0.4 * value (pSens)); level_.set (dsp::dbToGain (value (pLevel))); mix_.set (0.01 * value (pMix));
        attack_ = 0.001 * value (pAttack); decay_ = value (pDecay) > 3990.0 ? 0.0 : 0.001 * value (pDecay); let_ = std::exp (-1000.0 / (value (pCarry) * fs_)); quick_ = 1.0 - std::exp (-1.0 / (0.0009 * fs_)); calm_ = 1.0 - std::exp (-1.0 / (0.03 * fs_)); rise_ = 1.0 - std::exp (-1.0 / (0.003 * fs_));
    }
private:
    // The rise bends upwards; after the top it falls again unless Decay stands at its end.
    double swellAt (double t) const noexcept
    {
        const double u = t / attack_;
        if (u < 1.0) return 0.18 * u + 0.82 * u * u * u;
        return decay_ <= 0.0 ? 1.0 : std::exp (-(t - attack_) / decay_);
    }
    filter::Strikes watch_;
    reverb::HeldGrains cloud_;
    Glide level_, mix_;
    double fs_ = 48000.0, attack_ = 0.3, decay_ = 0.0, let_ = 1.0, quick_ = 0.1, calm_ = 0.01, rise_ = 0.01, swell_ = 0.0, carried_ = 0.0;
    int since_ = 1 << 28;
};
} // namespace

void addBassControl (Registry& r)
{
    EffectInfo i;
    i.method = Method::behavioural;
    i.id = "dynamics.low-control"; i.name = "Low Control"; i.reference = "Empress Bass Compressor";
    i.note = "The detector sits behind the gain cell and hears it through a low cut from 20 to 400 Hz, so a low string does not pull the rest down. Ratios, attack, release, the low cut and the two tone "
             "positions follow the manual; threshold, detector, curves and the colour stage are ours. The colour works in both tone positions, as published, and can be switched off.";
    i.params = { linear ("input", "Input", Unit::decibel, -12, 24, 9), logParam ("attack", "Attack", Unit::milliseconds, 0.05f, 50, 12, 3), logParam ("release", "Release", Unit::milliseconds, 50, 1000, 180, 220), linear ("mix", "Mix", Unit::percent, 0, 100, 80),
                 logParam ("sclowcut", "Side Chain Low Cut", Unit::hertz, 20, 400, 130, 90), linear ("output", "Output", Unit::decibel, -24, 18, 4), choices ("ratio", "Ratio", { "2:1", "4:1", "10:1" }, 1),
                 choices ("tone", "Tone", { "Mid Cut", "Flat", "Upper Mid" }, 0), toggle ("colour", "Color", true) };
    addBlock<LowControl> (r, i);

    i.id = "dynamics.split-grain"; i.name = "Split Grain"; i.reference = "Source Audio Ultrawave Bass";
    i.note = "The low band goes round the distortion with a compressor of its own; everything above it is cut in one, three or seven bands that are bent separately, so chords stay clear. Shape moves from soft over hard to folded, "
             "by hand or by a slow wave. With Drive at zero the bands add up flat. Our own design after the published idea; the number of bands, the curves and the ranges are ours.";
    i.params = { knob ("drive", "Drive", 5.5f), linear ("high", "High Level", Unit::decibel, -24, 12, 0), linear ("low", "Low Level", Unit::decibel, -24, 12, 0), logParam ("split", "Split", Unit::hertz, 60, 800, 200, 220),
                 linear ("shape", "Shape", Unit::percent, 0, 100, 60), choices ("bands", "Bands", { "2", "4", "8" }, 1), linear ("squeezelow", "Low Compression", Unit::percent, 0, 100, 50), linear ("squeezehigh", "High Compression", Unit::percent, 0, 100, 30),
                 linear ("motion", "Shape Motion", Unit::percent, 0, 100, 0), logParam ("rate", "Motion Rate", Unit::hertz, 0.05f, 12, 1, 0.8f), logParam ("tone", "Tone", Unit::hertz, 800, 12000, 6500, 3500), linear ("level", "Level", Unit::decibel, -24, 12, 0) };
    i.params[9].tempoSync = true;
    addBlock<SplitGrain> (r, i);

    i.id = "dynamics.bow-in"; i.name = "Bow In"; i.reference = "Electro-Harmonix Attack Decay";
    i.note = "Every note swells like a tape played backwards. Whole starts the level of everything again; Each Note catches what still rings and lets it fade by itself while the new note grows. "
             "Our own design after the published functions; note detection, the caught sound and all ranges are ours. Put it in front of a reverb.";
    i.params = { logParam ("attack", "Attack", Unit::milliseconds, 10, 3000, 320, 300), logParam ("decay", "Decay", Unit::milliseconds, 20, 4000, 4000, 500), linear ("sens", "Sensitivity", Unit::percent, 0, 100, 60),
                 choices ("mode", "Swell", { "Whole", "Each Note" }, 1), logParam ("carry", "Ring On", Unit::milliseconds, 50, 4000, 700, 600), linear ("mix", "Mix", Unit::percent, 0, 100, 100), linear ("level", "Level", Unit::decibel, -24, 12, 3) };
    addBlock<BowIn> (r, i);
}
} // namespace mr::dynamics
