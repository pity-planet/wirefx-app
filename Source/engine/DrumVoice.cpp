#include "DrumVoice.h"

#if defined (_M_X64) || defined (__SSE2__)
 #include <emmintrin.h>
#elif defined (__ARM_NEON)
 #include <arm_neon.h>
#endif

namespace mr::drums
{
namespace
{
constexpr double kSilence = 2.0e-6;     // partials below this amplitude are dropped (-114 dB)
constexpr int kMaxSegment = 16;
constexpr double kAir = 13000.0;        // noise is this dull at least: skin, wires and air swallow the rest

double decayFactor (double t60, double fs) noexcept { return std::pow (10.0, -3.0 / (std::max (t60, 1.0e-4) * fs)); }
double smoothing (double seconds, double fs) noexcept { return 1.0 - std::exp (-1.0 / (std::max (seconds, 1.0e-7) * fs)); }

// x / sqrt (1 + x^2), averaged exactly over the straight line between two samples.
// That is first-order antiderivative anti-aliasing, and for this curve it has a
// closed form without the usual division by a small difference.
double softClip (double x, double& previous) noexcept
{
    const double y = (x + previous) / (std::sqrt (1.0 + x * x) + std::sqrt (1.0 + previous * previous));
    previous = x;
    return y;
}

// Four floats at once. The last version is plain C++ for everything else.
#if defined (_M_X64) || defined (__SSE2__)
struct Vec4
{
    __m128 v;
    static Vec4 load (const float* p) noexcept { return { _mm_loadu_ps (p) }; }
    static Vec4 all (float x) noexcept         { return { _mm_set1_ps (x) }; }
    void store (float* p) const noexcept       { _mm_storeu_ps (p, v); }
    friend Vec4 operator+ (Vec4 a, Vec4 b) noexcept { return { _mm_add_ps (a.v, b.v) }; }
    friend Vec4 operator- (Vec4 a, Vec4 b) noexcept { return { _mm_sub_ps (a.v, b.v) }; }
    friend Vec4 operator* (Vec4 a, Vec4 b) noexcept { return { _mm_mul_ps (a.v, b.v) }; }
};
#elif defined (__ARM_NEON)
struct Vec4
{
    float32x4_t v;
    static Vec4 load (const float* p) noexcept { return { vld1q_f32 (p) }; }
    static Vec4 all (float x) noexcept         { return { vdupq_n_f32 (x) }; }
    void store (float* p) const noexcept       { vst1q_f32 (p, v); }
    friend Vec4 operator+ (Vec4 a, Vec4 b) noexcept { return { vaddq_f32 (a.v, b.v) }; }
    friend Vec4 operator- (Vec4 a, Vec4 b) noexcept { return { vsubq_f32 (a.v, b.v) }; }
    friend Vec4 operator* (Vec4 a, Vec4 b) noexcept { return { vmulq_f32 (a.v, b.v) }; }
};
#else
struct Vec4
{
    float v[4];
    static Vec4 load (const float* p) noexcept { return { { p[0], p[1], p[2], p[3] } }; }
    static Vec4 all (float x) noexcept         { return { { x, x, x, x } }; }
    void store (float* p) const noexcept       { for (int i = 0; i < 4; ++i) p[i] = v[i]; }
    friend Vec4 operator+ (Vec4 a, Vec4 b) noexcept { for (int i = 0; i < 4; ++i) a.v[i] += b.v[i]; return a; }
    friend Vec4 operator- (Vec4 a, Vec4 b) noexcept { for (int i = 0; i < 4; ++i) a.v[i] -= b.v[i]; return a; }
    friend Vec4 operator* (Vec4 a, Vec4 b) noexcept { for (int i = 0; i < 4; ++i) a.v[i] *= b.v[i]; return a; }
};
#endif

struct Bank { float *re, *im; const float *c, *s, *pulse, *burst, *left, *right; };

// Turns and shrinks the state of every partial, four partials at a time through
// the whole segment, so that their state stays in registers.
template <bool Driven>
void runBank (const Bank& bank, int count, const float* force, const float* noise, float* outL, float* outR, int n) noexcept
{
    Vec4 sumL[kMaxSegment], sumR[kMaxSegment];
    for (int i = 0; i < n; ++i) sumL[i] = sumR[i] = Vec4::all (0.0f);
    for (int k = 0; k < count; k += 4)
    {
        Vec4 re = Vec4::load (bank.re + k), im = Vec4::load (bank.im + k);
        const Vec4 c = Vec4::load (bank.c + k), s = Vec4::load (bank.s + k), pg = Vec4::load (bank.pulse + k), bg = Vec4::load (bank.burst + k);
        const Vec4 gl = Vec4::load (bank.left + k), gr = Vec4::load (bank.right + k);
        for (int i = 0; i < n; ++i)
        {
            if constexpr (Driven) re = re + pg * Vec4::all (force[i]) + bg * Vec4::all (noise[i]);
            const Vec4 q = re * s + im * c;
            re = re * c - im * s;
            im = q;
            sumL[i] = sumL[i] + gl * q;
            sumR[i] = sumR[i] + gr * q;
        }
        re.store (bank.re + k);
        im.store (bank.im + k);
    }
    for (int i = 0; i < n; ++i)
    {
        float l[4], r[4];
        sumL[i].store (l); sumR[i].store (r);
        outL[i] = (l[0] + l[1]) + (l[2] + l[3]);
        outR[i] = (r[0] + r[1]) + (r[2] + r[3]);
    }
}
} // namespace

void DrumVoice::prepare (double sampleRate, uint32_t seed) noexcept
{
    fs_ = sampleRate;
    dice_ = dsp::Noise (seed);
    burstNoise_ = dsp::Noise (seed * 2654435761u + 77u);
    for (size_t i = 0; i < layers_.size(); ++i)
    {
        layers_[i].noise = dsp::Noise (seed * 40503u + 7919u * (uint32_t) (i + 1));
        layers_[i].crowd = dsp::Noise (seed * 7177u + 104729u * (uint32_t) (i + 1));
    }
    // White noise spreads its power up to half the sample rate. These keep the
    // level inside the audible band the same at every rate.
    layerScale_ = std::sqrt (fs_ / 48000.0);
    burstScale_ = std::sqrt (48000.0 / fs_);
    buzzLowK_ = smoothing (1.0 / (2.0 * dsp::kPi * 450.0), fs_);
    buzzFall_ = decayFactor (0.12, fs_);
    gainL_.prepare (fs_, 5.0); gainR_.prepare (fs_, 5.0); tone_.prepare (fs_, 5.0);
    tiltL_.set (fs_, 900.0); tiltR_.set (fs_, 900.0);
    gainL_.snap (1.0); gainR_.snap (1.0); tone_.snap (0.0);
    // The metal oscillators run free, so no two strokes are cut from the same place.
    for (auto& p : metalPhase_) p = 0.5 * (dice_.next() + 1.0);
    spec_ = nullptr;
    total_ = 0;
    reset();
}

void DrumVoice::reset() noexcept
{
    active_ = false;
    tick_ = housekeeping_ = count_ = 0;
    re_.fill (0.0f); im_.fill (0.0f);
    pulseA_ = pulseB_ = burstLow_ = sweepEnv_ = sweepNow_ = 0.0;
    burstEnv_.clear();
    for (auto& l : layers_)
    {
        l.env.clear();
        for (auto& f : l.filter) f.reset();
        for (auto& f : l.floor) f.reset();
        for (auto& f : l.air) f.reset();
        l.strokesLeft = 0;
    }
    buzzLow_ = buzzPeak_ = 0.0;
    shapeXL_ = shapeXR_ = 0.0; heldL_ = heldR_ = 0.0f; holdPhase_ = 1.0;
    cutL_.reset(); cutR_.reset(); tiltL_.reset(); tiltR_.reset();
    driven_ = noisy_ = metal_ = false;
    if (damp_ < 1.0) { damp_ = 1.0; madeDecay_ = 0.0; }
}

void DrumVoice::load (const VoiceSpec& spec) noexcept
{
    reset();
    spec_ = &spec;
    const int used = std::min ((int) spec.partials.size(), kMaxPartials);
    total_ = std::min ((used + 7) / 8 * 8, kMaxPartials);

    double reference = 0.0;
    const double tau = spec.contactMs * 0.001;
    for (int k = 0; k < total_; ++k)
    {
        const size_t i = (size_t) k;
        const Partial p = k < used ? spec.partials[i] : Partial { 100.0f, 0.001f, 0.0f, 0.0f, 0.0f, 0.0f };
        omega_[i] = (float) (2.0 * dsp::kPi * p.hz / fs_);
        t60_[i] = p.t60;
        // Driving a mode with the slope of the force instead of the force itself
        // keeps its level but takes away what lies below its own frequency.
        pulse_[i] = spec.radiates ? p.pulse / std::max (omega_[i], 1.0e-4f) : p.pulse;
        burst_[i] = p.burst;
        left_[i] = p.left * spec.body; right_[i] = p.right * spec.body;
        const double w = 2.0 * dsp::kPi * p.hz * tau, a = p.pulse * 0.5 * (p.left + p.right) / (1.0 + w * w);
        reference += a * a;
    }
    energyRef_ = std::max (reference, 1.0e-12);

    buzzing_ = false;
    for (size_t i = 0; i < layers_.size(); ++i)
    {
        auto& l = layers_[i];
        l.spec = &spec.layers[i];
        l.hz = l.spec->hz;
        l.env.ka = smoothing (l.spec->attackMs * 0.001, fs_);
        for (auto& f : l.air) f.set (fs_, kAir);
        l.grainChance = std::clamp (l.spec->density / fs_, 1.0e-5, 1.0);
        l.grainGain = std::sqrt (1.0 / l.grainChance);
        buzzing_ = buzzing_ || (l.spec->source != LayerSpec::Source::none && l.spec->buzz > 0.0f);
    }
    burstEnv_.ka = smoothing (spec.burstAttackMs * 0.001, fs_);
    sweepK_ = std::exp (-kTick * 1000.0 / (std::max (spec.sweepMs, 0.1f) * fs_));
    if (spec.cutoffHz > 0.0f) { cutL_.set (fs_, spec.cutoffHz, 0.707); cutR_.set (fs_, spec.cutoffHz, 0.707); }
    roomSend_ = spec.room;
    madeDecay_ = pitch_ = 0.0;            // makes the next tick work out all coefficients
}

void DrumVoice::set (double levelGain, double pan, double tuneRatio, double decayScale, double tone) noexcept
{
    if (spec_ == nullptr) return;
    // Equal-power balance, unity in the centre.
    const double angle = (std::clamp (pan + spec_->pan, -1.0, 1.0) + 1.0) * dsp::kPi / 4.0;
    const double gain = levelGain * dsp::dbToGain (spec_->trimDb) * std::sqrt (2.0);
    gainL_.set (gain * std::cos (angle));
    gainR_.set (gain * std::sin (angle));
    tone_.set (tone);
    tune_ = tuneRatio;
    decay_ = decayScale;
    if (! active_) { gainL_.snap (gainL_.target()); gainR_.snap (gainR_.target()); tone_.snap (tone); }
}

void DrumVoice::updateDecays() noexcept
{
    // Choking is part of the decay: it takes the energy out of everything that
    // stores some, so a new stroke can follow at any moment without a jump.
    madeDecay_ = decay_;
    for (size_t k = 0; k < (size_t) total_; ++k) radius_[k] = (float) (damp_ * decayFactor (t60_[k] * decay_, fs_));
    burstEnv_.kf = burstEnv_.ks = damp_ * decayFactor (spec_->burstDecay, fs_);
    for (auto& l : layers_)
    {
        l.env.kf = damp_ * decayFactor (l.spec->decay * decay_, fs_);
        l.env.ks = damp_ * decayFactor (l.spec->tailDecay * decay_, fs_);
    }
}

void DrumVoice::updatePitch (double ratio) noexcept
{
    pitch_ = ratio;
    for (size_t k = 0; k < (size_t) total_; ++k)
    {
        const double w = omega_[k] * ratio;
        // A partial tuned past the top of the band goes silent instead of folding back.
        const double r = w < 0.92 * dsp::kPi ? radius_[k] : 0.0;
        c_[k] = (float) (r * std::cos (w));
        s_[k] = (float) (r * std::sin (w));
    }
}

void DrumVoice::tuneLayers() noexcept
{
    // Noise has no pitch to follow exactly; moving it most of the way sounds natural.
    const double shift = std::pow (tune_, 0.7);
    for (auto& l : layers_)
    {
        if (l.spec->source == LayerSpec::Source::none) continue;
        for (auto& f : l.filter) f.set (fs_, l.hz * shift, l.spec->q);
        for (auto& f : l.floor)  f.set (fs_, std::max (20.0, l.spec->floorHz * shift), 0.707);
    }
    for (size_t i = 0; i < metalInc_.size(); ++i) metalInc_[i] = (float) (spec_->metalHz[i] * tune_ / fs_);
}

void DrumVoice::trigger (double velocity) noexcept
{
    if (spec_ == nullptr || velocity <= 0.0) return;
    const double v = std::min (velocity, 1.0);
    if (! active_)
    {
        gainL_.snap (gainL_.target()); gainR_.snap (gainR_.target()); tone_.snap (tone_.target());
        holdPhase_ = 1.0;                 // the crusher takes its first sample right away
    }

    const double amount = std::pow (v, spec_->curve);
    // Two strokes this close share one contact; the stronger one decides how hard it is.
    if (amount >= pulseA_) pulseK_ = smoothing (std::min (0.012, spec_->contactMs * 0.001 * std::pow (v, -spec_->contactCurve)), fs_);
    pulseA_ += amount;
    // A light stroke must not dull what a harder one before it left ringing, so the
    // colour only follows the stroke that is on top.
    if (amount >= burstEnv_.out)
        burstK_ = smoothing (1.0 / (2.0 * dsp::kPi * std::min (spec_->burstHz * std::pow (v, spec_->burstBrightness), 0.45 * fs_)), fs_);
    burstEnv_.hit (amount, 0.0);
    for (size_t k = 0; k < (size_t) total_; ++k) hit_[k] = pulse_[k] * (float) (1.0 + spec_->scatter * chance());
    if (spec_->sweep != 0.0f)
    {
        // The pitch belongs to the whole resonator: only a stroke that can compete
        // with what is ringing may bend it again.
        const double share = 2.25 * amount * amount / std::max (ringing(), 1.0e-12);
        sweepEnv_ = std::max (sweepEnv_, (0.6 + 0.4 * v) * std::min (1.0, share));
        if (! active_) sweepNow_ = sweepEnv_;
    }

    for (auto& l : layers_)
    {
        const auto& s = *l.spec;
        if (s.source == LayerSpec::Source::none || s.level <= 0.0f) continue;
        const double peak = s.level * std::pow (v, s.curve);
        if (l.strokesLeft > 0 && peak < l.strokePeak) continue;   // lost among the louder hands that are still coming
        l.strokePeak = peak;
        if (l.strokePeak >= l.env.out) l.hz = s.hz * std::pow (v, s.brightness);
        l.strokesLeft = s.strokes - 1;
        l.untilStroke = (int) (s.strokeMs * 0.001 * fs_ * (1.0 + 0.2 * chance()));
        l.env.hit (s.strokes > 1 ? l.strokePeak * 0.8 : l.strokePeak, l.strokesLeft > 0 ? 0.0 : s.tail);
    }

    if (damp_ < 1.0) { damp_ = 1.0; madeDecay_ = 0.0; }
    count_ = total_;
    housekeeping_ = 0;
    if (! active_) tick_ = 0;             // a ringing voice keeps its rhythm of updates
    active_ = true;
    tuneLayers();
    lookAround();
}

void DrumVoice::choke (double t60) noexcept
{
    if (! active_) return;
    const double d = decayFactor (t60, fs_);
    if (d == damp_) return;
    damp_ = d;
    madeDecay_ = 0.0;
    tick_ = 0;
    for (auto& l : layers_) l.strokesLeft = 0;
}

double DrumVoice::ringing() const noexcept
{
    double e = 0.0;
    for (size_t k = 0; k < (size_t) count_; ++k)
    {
        const double g = 0.5 * (left_[k] + right_[k]);
        e += g * g * ((double) re_[k] * re_[k] + (double) im_[k] * im_[k]);
    }
    return e / (energyRef_ * std::max (1.0e-9, (double) spec_->body * spec_->body));
}

// Runs every kTick samples: pitch follows the tension of the head, and what has
// died away is taken out of the loops.
void DrumVoice::control() noexcept
{
    const bool newDecay = madeDecay_ != decay_;
    if (newDecay) updateDecays();

    double ratio = tune_;
    if (spec_->tension > 0.0f) ratio *= std::sqrt (1.0 + 2.0 * spec_->tension * std::min (ringing(), 1.5));
    if (sweepEnv_ > 1.0e-5)
    {
        // Bent again while it rings, the pitch climbs within a millisecond instead of jumping.
        sweepNow_ = sweepNow_ < sweepEnv_ ? sweepNow_ + 0.3 * (sweepEnv_ - sweepNow_) : sweepEnv_;
        ratio *= 1.0 + spec_->sweep * sweepNow_;
        sweepEnv_ *= sweepK_;
    }
    else sweepEnv_ = sweepNow_ = 0.0;
    if (newDecay || std::abs (ratio - pitch_) > 1.0e-6 * pitch_) updatePitch (ratio);

    lookAround();
    if (++housekeeping_ < 8) return;
    housekeeping_ = 0;
    if (! driven_)
    {
        while (count_ > 0)
        {
            double top = 0.0;
            for (size_t k = (size_t) count_ - 8; k < (size_t) count_; ++k)
            {
                const double g = std::max (std::abs (left_[k]), std::abs (right_[k]));
                top = std::max (top, g * g * ((double) re_[k] * re_[k] + (double) im_[k] * im_[k]));
            }
            if (top > kSilence * kSilence) break;
            for (size_t k = (size_t) count_ - 8; k < (size_t) count_; ++k) re_[k] = im_[k] = 0.0f;
            count_ -= 8;
        }
        bool sounding = count_ > 0;
        for (const auto& l : layers_) sounding = sounding || l.on;
        if (! sounding) reset();
    }
}

// Decided at strokes and ticks and not per block, so that the result does not
// depend on the way the host cuts up time.
void DrumVoice::lookAround() noexcept
{
    noisy_ = ! burstEnv_.idle();
    driven_ = noisy_ || pulseA_ > 1.0e-7 || pulseB_ > 1.0e-7;
    if (! driven_) pulseA_ = pulseB_ = burstLow_ = 0.0;
    metal_ = false;
    for (auto& l : layers_)
    {
        l.on = l.spec->source != LayerSpec::Source::none && (l.strokesLeft > 0 || ! l.env.idle());
        metal_ = metal_ || (l.on && l.spec->source == LayerSpec::Source::metal);
    }
}

bool DrumVoice::renderBody (float* l, float* r, int n) noexcept
{
    if (count_ == 0) return false;
    float force[kTick] {}, burst[kTick] {};
    if (driven_)
    {
        for (int i = 0; i < n; ++i)
        {
            const double rise = pulseK_ * (pulseA_ - pulseB_);
            pulseB_ += rise;
            pulseA_ -= pulseK_ * pulseA_;
            force[i] = (float) (pulseK_ * (spec_->radiates ? rise : pulseB_));
            if (noisy_)
            {
                burstLow_ += burstK_ * (burstNoise_.next() * burstEnv_.next() * burstScale_ - burstLow_);
                burst[i] = (float) burstLow_;
            }
        }
    }

    const Bank bank { re_.data(), im_.data(), c_.data(), s_.data(), hit_.data(), burst_.data(), left_.data(), right_.data() };
    if (driven_) runBank<true> (bank, count_, force, burst, l, r, n);
    else         runBank<false> (bank, count_, force, burst, l, r, n);
    return true;
}

// Six pulse waves at unrelated pitches, with the steps rounded off (polyBLEP).
double DrumVoice::nextMetal() noexcept
{
    double sum = 0.0;
    for (size_t i = 0; i < metalPhase_.size(); ++i)
    {
        const double inc = metalInc_[i];
        if (inc <= 0.0 || inc > 0.4) continue;
        double& p = metalPhase_[i];
        p += inc; if (p >= 1.0) p -= 1.0;
        const auto blep = [inc] (double t) noexcept
        {
            if (t < inc)       { t /= inc; return t + t - t * t - 1.0; }
            if (t > 1.0 - inc) { t = (t - 1.0) / inc; return t * t + t + t + 1.0; }
            return 0.0;
        };
        double half = p + 0.5; if (half >= 1.0) half -= 1.0;
        sum += (p < 0.5 ? 1.0 : -1.0) + blep (p) - blep (half);
    }
    return sum / 6.0;
}

void DrumVoice::renderLayers (float* l, float* r, int n) noexcept
{
    float swell[kTick];
    if (buzzing_)
    {
        // Snare wires only rattle while the head pushes against them, which chops
        // the noise twice per cycle of the drum.
        for (int i = 0; i < n; ++i)
        {
            buzzLow_ += buzzLowK_ * (0.5 * (l[i] + r[i]) - buzzLow_);
            const double h = std::abs (buzzLow_);
            buzzPeak_ = std::max (h, buzzPeak_ * buzzFall_);
            swell[i] = (float) (buzzPeak_ > 1.0e-6 ? 1.5 * h / buzzPeak_ : 1.0);
        }
    }

    double metal[kTick];
    if (metal_) for (int i = 0; i < n; ++i) metal[i] = nextMetal();

    for (auto& layer : layers_)
    {
        const auto& s = *layer.spec;
        if (! layer.on) continue;
        const bool wide = s.width > 0.0f;
        const double own = std::sin (0.5 * dsp::kPi * s.width), shared = std::cos (0.5 * dsp::kPi * s.width);
        const auto source = [&]() noexcept
        {
            if (s.source == LayerSpec::Source::noise) return layer.noise.next() * layerScale_;
            return 0.5 * (layer.noise.next() + 1.0) < layer.grainChance ? layer.noise.next() * layer.grainGain * layerScale_ : 0.0;
        };
        const auto filtered = [&] (size_t ch, double x) noexcept
        {
            const auto o = layer.filter[ch].process (x);
            double y = s.shape == LayerSpec::Shape::lowpass ? o.low : (s.shape == LayerSpec::Shape::bandpass ? o.band / s.q : o.high);
            if (s.floorHz > 0.0f) y = layer.floor[ch].process (y).high;
            return s.shape == LayerSpec::Shape::lowpass ? y : layer.air[ch].low (y);
        };
        for (int i = 0; i < n; ++i)
        {
            if (layer.strokesLeft > 0 && --layer.untilStroke <= 0)
            {
                const bool last = --layer.strokesLeft == 0;
                layer.env.hit (layer.strokePeak * (last ? 1.0 : 0.75 + 0.2 * layer.crowd.next()), last ? s.tail : 0.0);
                layer.untilStroke = (int) (s.strokeMs * 0.001 * fs_ * (1.0 + 0.25 * layer.crowd.next()));
            }
            double e = layer.env.next();
            if (s.buzz > 0.0f) e *= 1.0 - s.buzz + s.buzz * swell[i];
            const double x = s.source == LayerSpec::Source::metal ? metal[i] : source(), a = filtered (0, x) * e;
            if (! wide) { l[i] += (float) a; r[i] += (float) a; continue; }
            const double b = filtered (1, s.source == LayerSpec::Source::metal ? x : shared * x + own * source()) * e;
            l[i] += (float) a; r[i] += (float) b;
        }
    }
}

void DrumVoice::colour (float* l, float* r, int n) noexcept
{
    if (spec_->drive > 0.0f)
    {
        const double d = 1.0 + spec_->drive, level = std::sqrt (1.0 + d * d) / d;
        for (int i = 0; i < n; ++i)
        {
            l[i] = (float) (level * softClip (d * l[i], shapeXL_));
            r[i] = (float) (level * softClip (d * r[i], shapeXR_));
        }
    }
    if (spec_->crushHz > 0.0f)
    {
        const double inc = std::min (1.0, spec_->crushHz / fs_);
        const float steps = spec_->crushBits > 0 ? (float) (1 << (spec_->crushBits - 1)) : 0.0f;
        for (int i = 0; i < n; ++i)
        {
            if (holdPhase_ >= 1.0)
            {
                holdPhase_ -= 1.0;
                heldL_ = steps > 0.0f ? std::round (l[i] * steps) / steps : l[i];
                heldR_ = steps > 0.0f ? std::round (r[i] * steps) / steps : r[i];
            }
            holdPhase_ += inc;
            l[i] = heldL_; r[i] = heldR_;
        }
    }
    if (spec_->cutoffHz > 0.0f)
        for (int i = 0; i < n; ++i) { l[i] = (float) cutL_.process (l[i]).low; r[i] = (float) cutR_.process (r[i]).low; }
}

void DrumVoice::segment (float* l, float* r, int n) noexcept
{
    if (! renderBody (l, r, n)) { std::fill (l, l + n, 0.0f); std::fill (r, r + n, 0.0f); }
    renderLayers (l, r, n);
    colour (l, r, n);
}

void DrumVoice::render (float* dryL, float* dryR, float* roomL, float* roomR, int n) noexcept
{
    float l[kTick], r[kTick];
    for (int done = 0; done < n && active_;)
    {
        if (tick_ == 0) { control(); tick_ = kTick; if (! active_) break; }
        const int m = std::min (tick_, n - done);
        segment (l, r, m);
        for (int i = 0; i < m; ++i)
        {
            // A tilt around 900 Hz: +-1 is +-9 dB at the two ends of the spectrum.
            double x = l[i], y = r[i];
            const double t = tone_.moving() ? tone_.next() : tone_.target(), lowL = tiltL_.low (x), lowR = tiltR_.low (y);
            if (t != toneMade_) { toneMade_ = t; toneUp_ = std::pow (10.0, 0.45 * t); toneDown_ = 1.0 / toneUp_; }
            if (t != 0.0)
            {
                x = toneDown_ * lowL + toneUp_ * (x - lowL);
                y = toneDown_ * lowR + toneUp_ * (y - lowR);
            }
            const float a = (float) (x * gainL_.next()), b = (float) (y * gainR_.next());
            const int at = done + i;
            dryL[at] += a; dryR[at] += b;
            roomL[at] += a * roomSend_; roomR[at] += b * roomSend_;
        }
        tick_ -= m;
        done += m;
    }
}
} // namespace mr::drums
