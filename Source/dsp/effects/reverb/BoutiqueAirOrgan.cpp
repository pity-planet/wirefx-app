// Air Organ: a reverberant space with a keyboard. The whole network runs on a clock of its
// own; what is inside it changes pitch when the clock does.
//
//   in -> glimmer -> | sampled at the clock                                      played back | -> drive -> filter -> out
//                    | -> front (sparse: five echoes, dense: four short all-passes,          |
//                    |           diffuse: three long ones more) -> eight lines, Hadamard -+->|
//                    |                                               ^---- pitch reader <-+  |
//   Pitch, steps, glide, modulation -> clock
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

class AirOrgan : public ReverbBlock
{
public:
    enum { lengthP, pitchP, filterP, resonanceP, shimmerP, mixP, intervalP, textureP, sequenceP, stepRateP, glideP, scaleP, stepsP, step1P,
           infiniteP = step1P + 8, driveP, glimmerP, lowCutP, speedP, depthP, targetP, shapeP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr int kLines = 8;
    static constexpr double kMs[kLines] { 33.1, 38.9, 44.3, 51.7, 59.3, 68.1, 77.9, 87.7 }, kShort[2][4] { { 3.7, 7.3, 12.7, 20.9 }, { 4.3, 6.7, 13.9, 19.3 } },
                            kLong[2][3] { { 61.1, 97.3, 139.7 }, { 67.9, 89.3, 149.3 } }, kEcho[2][5] { { 0, 83, 171, 262, 367 }, { 0, 97, 158, 281, 349 } };

protected:
    void build() override
    {
        fold_ = std::max (1, (int) std::lround (fs_ / 48000.0)); inner_ = fs_ / fold_;
        for (int i = 0; i < kLines; ++i) line_[i].prepare (0.0016 * kMs[i] * inner_ + 60.0);
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 4; ++k) short_[c][k].prepare (0.001 * kShort[c][k] * inner_);
            for (int k = 0; k < 3; ++k) long_[c][k].prepare (0.001 * kLong[c][k] * inner_);
            echo_[c].prepare (0.4 * inner_); played_[c].prepare (256.0); over_[c].setFactor (2);
        }
        voice_.prepare (inner_, { 2, 88.0, 9.0, 0.0 }, 2.01, 0xA17u); ear_.prepare (fs_, 4.0, 220.0);
        filter_.prepare (fs_, 14.0); change_.prepare (fs_);
        for (auto* g : { &open_, &shimmer_, &drive_, &glimmer_ }) g->prepare (fs_, 25.0);
        keep_.prepare (fs_, 30.0);
        for (auto& f : bright_) f.set (fs_, 2200.0);
    }
    void clear() noexcept override
    {
        for (auto& l : line_) l.clear();
        for (int c = 0; c < 2; ++c)
        {
            for (auto& p : short_[c]) p.clear();
            for (auto& p : long_[c]) p.clear();
            echo_[c].clear(); played_[c].clear(); over_[c].reset(); fence_[c].reset(); after_[c].reset(); bright_[c].reset(); thin_[c].reset();
            for (float& h : heard_[c]) h = 0.0f;
        }
        for (auto& d : dull_) d.s = 0.0f;
        voice_.reset(); ear_.clear(); filter_.clear(); sway_.clear(); noise_ = dsp::Noise (0xB0B5u);
        phase_ = 0.0; turn_ = lean_ = lean2_ = 0.0; stepAt_ = 0.0; step_ = 0; held_ = 0.0; sung_ = 0.0f;
    }
    void settings (bool now) noexcept override
    {
        change_.ask (choice (textureP), now); if (now) shape();
        const bool held = isOn (infiniteP); const double decay = held || atMax (lengthP) ? kNever : value (lengthP);
        decayNow_ = decay; open_.set (held ? 0.0 : 1.0); shimmer_.set (held ? 0.0 : 0.0082 * value (shimmerP));
        voice_.tune (PitchVoice::ratioOf (value (intervalP)), std::min (12500.0, 0.4 * inner_));
        drive_.set (0.01 * value (driveP)); glimmer_.set (0.02 * value (glimmerP));
        for (auto& t : thin_) t.set (fs_, value (lowCutP));
        filter_.set (value (filterP), between (0.6, 12.0, 0.01 * value (resonanceP)), now);
        if (! held || now) trim (kTrim * evened (0.055, value (lengthP)) / std::pow (1.0 + 0.03 * value (resonanceP), 0.3));
        mix (value (mixP), dsp::dbToGain (value (levelP)));
        trails (isOn (trailsP), decay >= kNever ? kNever : 2.2 * decay + 0.8);
        for (int b = 0; b < kBands; ++b) show (b, decay >= kNever ? kNever : decay);
        if (now) { for (auto* g : { &open_, &shimmer_, &drive_, &glimmer_ }) g->snap(); semis_ = sum(); clock_ = std::exp2 (semis_ / 12.0) / fold_; pace(); keep_.snap (1.0); }
    }
    // The clock's place in semitones: Pitch and the step, on the chosen scale.
    double sum() const noexcept
    {
        static constexpr uint16_t scales[] { 0, 0xFFF, 0x4A9, 0xAB5, 0x6AD, 0x555 };   // minor pentatonic, major, dorian, whole tones; bit 0 is the root
        double s = value (pitchP); if (isOn (sequenceP)) s += value (step1P + step_);
        const int scale = choice (scaleP);
        if (scale > 0) { int k = (int) std::lround (s); while (! (scales[scale] >> (((k % 12) + 12) % 12) & 1)) --k; s = k; }
        return std::clamp (s, -14.0, 14.0);
    }
    void tick() noexcept override
    {
        if (change_.tick()) shape();
        for (auto* g : { &open_, &shimmer_, &drive_, &glimmer_ }) g->tick();
        if (isOn (sequenceP))
        {
            stepAt_ += value (stepRateP) * kGrid / fs_;
            if (stepAt_ >= 1.0) { stepAt_ -= std::floor (stepAt_); step_ = (step_ + 1) % std::max (1, choice (stepsP)); }
        }
        else { step_ = 0; stepAt_ = 0.0; }
        // The hand of the modulation.
        turn_ += value (speedP) * kGrid / fs_; if (turn_ >= 1.0) { turn_ -= std::floor (turn_); held_ = noise_.next(); }
        const auto wave = [this] (double p) noexcept
        {
            p -= std::floor (p);
            switch (choice (shapeP))
            {
                case 0: return p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p;
                case 1: return std::clamp (12.0 * std::sin (2.0 * kPi * p), -1.0, 1.0);
                case 2: return 2.0 * std::min (p, (1.0 - p) * 24.0) - 1.0;
                case 3: return 1.0 - 2.0 * std::min (1.0 - p, p * 24.0);
                case 4: return held_;
                default: return 2.0 * smooth ((ear_.db() + 48.0) / 36.0) - 1.0;
            }
        };
        const double d = 0.01 * value (depthP), m = wave (turn_), side = wave (turn_ + 0.2); const int target = choice (targetP);
        const double want = sum() + (target == 1 ? 1.5 * d * d * m : 0.0), glide = 0.002 + 0.0008 * value (glideP);
        semis_ += (1.0 - std::exp (-kGrid / (glide * fs_))) * (want - semis_); if (std::abs (want - semis_) < 1.0e-4) semis_ = want;
        clock_ = std::exp2 (semis_ / 12.0) / fold_; pace();
        lean_ += 0.06 * ((target == 2 ? 2.2 * d * m : 0.0) - lean_); lean2_ += 0.06 * ((target == 2 ? 2.2 * d * side : 0.0) - lean2_);
        filter_.push (lean_, lean2_); filter_.tick(); keep_.tick();
        const double sway = 0.00022 + (target == 0 ? 0.0011 * d : 0.0);
        sway_.tick (target == 0 ? 0.25 * value (speedP) + 0.1 : 0.29, fs_);
        for (int i = 0; i < kLines; ++i) place_[i].step = (length_[i] + sway * inner_ * (1.0 + sway_.at[i]) - place_[i].at) / (kGrid * clock_);
        const float s = shimmer_.end();
        for (int i = 0; i < kLines; ++i)
        {
            keeps_[i] += 0.05f * ((float) (fading (length_[i], decayNow_, inner_) * std::sqrt (1.0 - 0.35 * s * s)) - keeps_[i]);
            dull_[i].k += 0.05f * ((decayNow_ >= kNever ? 1.0f : (float) Dull::of (8200.0, inner_)) - dull_[i].k);
        }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const float* const in[2] { l, r }; float* const out[2] { outL, outR };
        ear_.listen (l, r, n);
        for (int i = 0; i < n; ++i)
        {
            const float o = open_.next(), sheen = glimmer_.next();
            for (int c = 0; c < 2; ++c)
            {
                float x = in[c][i]; const float top = (float) bright_[c].high (x); x += sheen * top * (1.0f + 8.0f * std::abs (top));
                float* h = heard_[c]; h[0] = h[1]; h[1] = h[2]; h[2] = h[3]; h[3] = o * (float) fence_[c].process (thin_[c].high (x)).low;
            }
            phase_ += clock_;
            while (phase_ >= 1.0)
            {
                phase_ -= 1.0; const float u = (float) (1.0 - phase_ / clock_);
                core (curve (heard_[0], u), curve (heard_[1], u));
            }
            const float grit = drive_.next();
            for (int c = 0; c < 2; ++c)
            {
                // Three samples of the clock behind, so that the curve has all its points.
                float y = (float) after_[c].process (played_[c].read (4.0 - phase_)).low;
                if (grit > 0.001f)
                {
                    const float g = 1.0f + 18.0f * grit * grit;
                    const auto driven = (float) over_[c].process (g * y, [] (double v) { return v / std::sqrt (1.0 + v * v); }) / std::sqrt (g);
                    y += std::min (1.0f, 6.0f * grit) * (driven - y);
                }
                out[c][i] = y;
            }
        }
        filter_.process (outL, outR, n, Tone::Kind::low);
        change_.process (outL, outR, n);
    }
private:
    static float curve (const float* h, float f) noexcept
    {
        const float c1 = 0.5f * (h[2] - h[0]), c2 = h[0] - 2.5f * h[1] + 2.0f * h[2] - 0.5f * h[3], c3 = 0.5f * (h[3] - h[0]) + 1.5f * (h[1] - h[2]);
        return ((c3 * f + c2) * f + c1) * f + h[1];
    }
    void pace() noexcept { const double hz = 0.45 * std::min (fs_, inner_ * clock_ * fold_); for (int c = 0; c < 2; ++c) { fence_[c].set (fs_, hz, 0.7071); after_[c].set (fs_, hz, 0.7071); } }
    void shape() noexcept
    {
        const double size[3] { 1.55, 0.5, 1.0 };
        for (int i = 0; i < kLines; ++i)
        {
            length_[i] = prime (0.001 * kMs[i] * size[change_.program()] * inner_); place_[i].jump (length_[i] + 12.0);
            keeps_[i] = (float) fading (length_[i], decayNow_, inner_); dull_[i].k = decayNow_ >= kNever ? 1.0f : (float) Dull::of (8200.0, inner_);
        }
    }
    void core (float xl, float xr) noexcept
    {
        float x[2] { xl, xr }; const int kind = change_.program();
        for (int c = 0; c < 2; ++c)
        {
            if (kind == 0)
            {
                const float now = x[c]; float y = now, g = 0.86f;
                for (int k = 1; k < 5; ++k, g *= 0.86f) y += ((k & 1) ? -g : g) * echo_[c].at ((int) (0.001 * kEcho[c][k] * inner_));
                echo_[c].write (now); x[c] = short_[c][0].run (0.6f * y, 0.45f);
            }
            else
            {
                for (auto& p : short_[c]) x[c] = p.run (x[c], 0.64f);
                if (kind == 2) for (auto& p : long_[c]) x[c] = p.run (x[c], 0.7f);
            }
        }
        float v[kLines];
        for (int i = 0; i < kLines; ++i) v[i] = keeps_[i] * dull_[i].run (line_[i].read (place_[i].next()));
        const float even = kind == 1 ? 0.5f : 0.7f; played_[0].write (even * (v[0] - v[2] + v[4] - v[6])); played_[1].write (even * (v[1] - v[3] + v[5] - v[7]));
        const float s = shimmer_.end();
        sung_ = s > 1.0e-4f ? s * tame (0.8f * voice_.process (0.5f * (v[0] + v[3] - v[5] + v[6]))) : (voice_.hear (0.5f * (v[0] + v[3] - v[5] + v[6])), 0.0f);
        for (int h = 1; h < kLines; h <<= 1) for (int i = 0; i < kLines; i += 2 * h) for (int j = i; j < i + h; ++j) { const float p = v[j], q = v[j + h]; v[j] = p + q; v[j + h] = p - q; }
        for (int i = 0; i < kLines; ++i) line_[i].write (0.35355339f * v[i] + ((i & 2) ? -0.5f : 0.5f) * x[i & 1] + ((i & 4) ? sung_ : -sung_) * 0.6f);
    }
    static constexpr double kTrim = 1.75;
    Ring line_[kLines], echo_[2], played_[2];
    Pass short_[2][4], long_[2][3];
    Mover place_[kLines];
    Dull dull_[kLines];
    Sways<kLines> sway_;
    PitchVoice voice_;
    Ear ear_;
    Tone filter_;
    Changeover change_;
    dsp::Oversampler over_[2];
    dsp::Svf fence_[2], after_[2];
    dsp::OnePole bright_[2], thin_[2];
    dsp::Noise noise_;
    Glide open_, shimmer_, drive_, glimmer_, keep_;
    float heard_[2][4] {}, keeps_[kLines] {}, sung_ = 0.0f;
    int length_[kLines] {}, step_ = 0, fold_ = 1;
    double inner_ = 48000.0, clock_ = 1.0, phase_ = 0.0, semis_ = 0.0, stepAt_ = 0.0, turn_ = 0.0, held_ = 0.0, lean_ = 0.0, lean2_ = 0.0, decayNow_ = 5.0;
};
} // namespace

void addAirOrgan (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.air-organ"; i.name = "Air Organ"; i.reference = "Strymon NightSky";
    i.note = "The reverb runs on a clock of its own, so Pitch, its modulation and an eight-step sequence play the sound inside it like a keyboard; with shimmer in the loop, drive and a resonant filter behind. "
             "Our own design after the published controls and behaviour. Without Infinite a step bends what is already ringing; new notes come in at their own pitch.";
    i.params = { logParam ("length", "Length", Unit::seconds, 0.4f, 60, 9), linear ("pitch", "Size/Pitch", Unit::semitones, -12, 12, 0), logParam ("filter", "Filter", Unit::hertz, 100, 16000, 2600),
                 percent ("resonance", "Resonance", 45), percent ("shimmer", "Shimmer", 45), percent ("mix", "Mix", 50), linear ("interval", "Interval", Unit::semitones, -12, 12, 12),
                 choices ("texture", "Texture", { "Sparse", "Dense", "Diffuse" }, 2), toggle ("sequence", "Sequence"), logParam ("steprate", "Step Rate", Unit::hertz, 0.1f, 16, 2, true),
                 percent ("glide", "Glide", 6), choices ("scale", "Scale", { "Smooth", "Half Steps", "Minor Pentatonic", "Major", "Dorian", "Whole Tones" }, 1),
                 linear ("steps", "Steps", Unit::none, 1, 8, 8) };
    const float tune[8] { 0, 7, 12, 3, 10, 7, 5, -5 };
    for (int k = 0; k < 8; ++k) i.params.push_back (linear ("step" + std::to_string (k + 1), "Step " + std::to_string (k + 1), Unit::semitones, -12, 12, tune[k]));
    for (auto& p : { toggle ("infinite", "Infinite"), percent ("drive", "Drive", 12), percent ("glimmer", "Glimmer", 20), logParam ("lowcut", "Low Cut", Unit::hertz, 20, 800, 90),
                     logParam ("modspeed", "Mod Speed", Unit::hertz, 0.06f, 12, 0.22f, true), percent ("moddepth", "Mod Depth", 40), choices ("modtarget", "Mod Target", { "Verb", "Pitch", "Filter" }, 2),
                     choices ("modshape", "Mod Shape", { "Triangle", "Square", "Ramp", "Saw", "Random", "Envelope" }, 0), outLevel(), tailSwitch() }) i.params.push_back (p);
    addBlock<AirOrgan> (r, i);
}
} // namespace mr::reverb
