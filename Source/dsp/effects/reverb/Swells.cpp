// Five reverbs whose loudness over time is the effect: one that opens slowly and steps
// back while you play, one whose build-up feeds on itself, one with a drawn envelope
// and then silence, one with regular repeats inside the tail, one made of grains.
#include "HallSets.h"
#include "Panel.h"
#include "Sections.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

double longestDecay (const Curve& c) noexcept { return c.mid * std::max ({ 1.0, c.low, c.high }); }

// Five delays in a circle: each hears all five through the same weights, turned on by one
// place. The weights come from five phases, so the circle keeps the energy exactly.
class CircleOfFive : public own::Engine
{
public:
    static constexpr int kLines = 5, kDeep = 2;
    static constexpr double kWay[kLines] { 71.3, 83.9, 97.7, 109.1, 123.7 }, kInner[kLines][kDeep] { { 19.3, 37.9 }, { 23.9, 31.1 }, { 17.3, 43.7 }, { 29.3, 41.3 }, { 21.7, 34.9 } };
    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float v[kLines], w[kLines]; const float x[2] { xl[i], xr[i] }, g = loudness();
            for (int k = 0; k < kLines; ++k) { v[k] = loss_[k].run (way_[k].read()); for (int j = 0; j < kDeep; ++j) v[k] = inner_[k][j].pass (v[k], (j + k) & 1 ? -0.56f : 0.56f); }
            outL[i] = g * (0.7f * (v[0] - v[2] + 0.7f * v[4]) + 0.4f * way_[3].tap (0.37f)); outR[i] = g * (0.7f * (v[1] - v[3] - 0.7f * v[4]) + 0.4f * way_[2].tap (0.41f));
            for (int k = 0; k < 5; ++k) { w[k] = 0.0f; for (int j = 0; j < 5; ++j) w[k] += weight_[(size_t) ((k - j + 5) % 5)] * v[j]; }
            for (int k = 0; k < 5; ++k) way_[k].push (w[k] + 0.6325f * (k & 2 ? -1.0f : 1.0f) * x[k & 1]);
        }
    }
protected:
    void build() override
    {
        for (int k = 0; k < kLines; ++k) { add (way_[k], kWay[k], 0.45); for (int j = 0; j < kDeep; ++j) add (inner_[k][j], kInner[k][j], j ? 0.0 : 0.25); }
        static constexpr double phase[3] { 0.0, 1.9, 2.7 };
        for (int j = 0; j < 5; ++j) { double sum = 1.0; for (int k = 1; k < 3; ++k) sum += 2.0 * std::cos (phase[k] + 2.0 * kPi * j * k / 5.0); weight_[(size_t) j] = (float) (sum / 5.0); }
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); }
    void design() noexcept override
    {
        fit (130);
        for (int k = 0; k < kLines; ++k) { double t = kWay[k]; for (double ms : kInner[k]) t += ms; lose (loss_[k], t); }
        even (1.32, 1.1 * 130);
    }
private:
    own::Line way_[kLines], inner_[kLines][kDeep];
    own::Loss loss_[kLines];
    std::array<float, 5> weight_ {};
};

// --- Glint Bloom ------------------------------------------------------------------------------
// A row of long all-passes closed to a loop, so that its swell comes back on itself
// every 359 ms, feeds a tank. A crossover behind the tank keeps the bass of the tail
// still; the part above it goes through a delay and four moving voices.
class GlintBloom : public ReverbBlock
{
public:
    enum { decayP, depthP, rateP, modmixP, xoverP, mixP, delayP, predelayP, feedbackP, lowcutP, highcutP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr const auto& kBloom = kGlintBloomRow;
    static constexpr Curve kCurve { 4.0, 1.1, 250.0, 0.45, 4000.0 };

protected:
    void build() override
    {
        section_.prepare (fs_);
        wobble_.prepare ((int) (0.004 * fs_) + 32); wobble_.allMoving();
        for (int c = 0; c < 2; ++c) wobble_.aim (c, std::max (8, (int) (0.0015 * fs_)));
        wobble_.arrive();
        bloom_.prepare (fs_, kBloom, 1.0, true, kEarlyMs);
        tank_.start (fs_);
        late_.prepare (fs_, 500.0);
        voices_.prepare ((int) (0.02 * fs_) + 32); voices_.allMoving();
        for (int k = 0; k < 4; ++k) voices_.aim (k, (int) ((6.0 + 1.3 * k) * 0.001 * fs_));
        voices_.arrive();
        turn_.prepare (fs_); depth_.prepare (fs_, 60.0); feedback_.prepare (fs_, 20.0); cross_.prepare (fs_, 20.0);
        for (auto* g : { &moved_, &plain_ }) g->prepare (fs_, 20.0);
    }
    void clear() noexcept override
    {
        section_.clear(); wobble_.reset(); bloom_.reset(); tank_.forget(); late_.clear(); voices_.reset(); turn_.reset();
        for (auto& side : split_) for (auto& f : side) f.reset();
        back_[0] = back_[1] = 0.0f;
    }
    void settings (bool now) noexcept override
    {
        section_.set (*this, { predelayP, lowcutP, highcutP }, now);
        mix (value (mixP), LineSection::gain (value (levelP)));
        bloom_.density (kBloom, 1.0, now);
        turn_.rate (value (rateP));
        depth_.set (0.01 * value (depthP)); if (now) depth_.snap();
        const double back = 0.01 * value (feedbackP);
        feedback_.set (kBack * back); if (now) feedback_.snap();
        cross_.set (std::log (value (xoverP))); if (now) { cross_.snap(); cut(); }
        const double m = 0.005 * kPi * value (modmixP);
        moved_.set (std::sin (m)); plain_.set (std::cos (m)); if (now) { moved_.snap(); plain_.snap(); }
        late_.set (value (delayP), now);
        curve_ = kCurve; curve_.mid = value (decayP);
        // With feedback the build-up has a life of its own and may outlast the tank.
        bloomCurve_ = curve_; bloomCurve_.mid = dsp::lerp (curve_.mid, std::max (curve_.mid, 8.0), std::min (1.0, 4.0 * back));
        trails (isOn (trailsP), std::max (longestDecay (curve_), back > 0.0 ? 60.0 / (60.0 / bloomCurve_.mid - 20.0 * std::log10 (kBack * back) / 0.359) + 1.2 : 0.0) + 0.001 * (value (predelayP) + value (delayP)) + 0.6);
        { own::Space t; t.decay = curve_.mid; t.low = curve_.low; t.lowHz = curve_.lowHz; t.high = curve_.high; t.highHz = curve_.highHz; t.depth = 0.01 * value (depthP); t.rate = value (rateP); tank_.aim (t, now); }
        for (int b = 0; b < kBands; ++b) show (b, tank_.shown (kBandHz[b]));
        due_ = true;
        if (now) design (true);
    }
    void tick() noexcept override
    {
        section_.tick(); bloom_.tick(); tank_.tick(); turn_.tick(); depth_.tick(); feedback_.tick(); moved_.tick(); plain_.tick();
        if (! cross_.resting()) { cross_.tick(); cut(); } else cross_.tick();
        // One oscillator, sixteen phases.
        const double early = kEarlyMs * 0.001 * fs_ * depth_.end(), late = kLateMs * 0.001 * fs_ * depth_.end();
        for (int c = 0; c < 2; ++c) wobble_.sway (c, (float) (0.3e-3 * fs_ * depth_.end() * turn_.at (0.5 * c)));
        for (int k = 0; k < 5; ++k) for (int c = 0; c < 2; ++c) bloom_.stage (k).delay.sway (c, (float) (early * turn_.at (k / 16.0 + 0.5 * c)));
        for (int k = 0; k < 4; ++k) voices_.sway (k, (float) (late * turn_.at (0.25 * k + 0.125)));
        if (due_ && ! bloom_.busy()) design (false);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float xl[kGrid], xr[kGrid], hl[kGrid], hr[kGrid], pl[kGrid], pr[kGrid], sl[kGrid], sr[kGrid];
        section_.in (l, r, xl, xr, n);
        for (int i = 0; i < n; ++i)
        {
            alignas (32) float w[2], x[2] { xl[i], xr[i] };
            wobble_.read (w, 0.0f); wobble_.write (x);
            const float f = feedback_.next();
            float a = w[0] + f * back_[1], b = w[1] + f * back_[0];
            bloom_.process (a, b);
            back_[0] = sl[i] = a; back_[1] = sr[i] = b;
        }
        tank_.process (sl, sr, xl, xr, n);
        for (int i = 0; i < n; ++i)
        {
            const float a = xl[i], b = xr[i], la = low (0, a), lb = low (1, b);
            outL[i] = la; outR[i] = lb;
            pl[i] = hl[i] = high (0, a); pr[i] = hr[i] = high (1, b);
        }
        late_.process (hl, hr, n);
        for (int i = 0; i < n; ++i)
        {
            alignas (32) float v[8] {}, x[8] { hl[i], hr[i], hl[i], hr[i] };
            voices_.read (v, 0.0f); voices_.write (x);
            const float m = 0.70710678f * moved_.next(), p = plain_.next();
            outL[i] = outL[i] + p * pl[i] + m * (v[0] - v[2]);
            outR[i] = outR[i] + p * pr[i] + m * (v[1] - v[3]);
        }
        section_.out (outL, outR, n);
    }

private:
    // A sound meets six moving delays on its way, so each of them moves a sixth of 1.2 ms.
    static constexpr double kEarlyMs = 0.2, kLateMs = 3.0, kBack = 0.8;
    // Fourth-order Linkwitz-Riley: two equal Butterworth sections each way, flat in sum.
    void cut() noexcept { const double hz = std::exp ((double) cross_.end()); for (auto& side : split_) for (auto& f : side) f.set (fs_, hz, 0.70710678); }
    float low (size_t c, float x) noexcept { return (float) split_[c][1].process (split_[c][0].process (x).low).low; }
    float high (size_t c, float x) noexcept { return (float) split_[c][3].process (split_[c][2].process (x).high).high; }
    void design (bool now) noexcept
    {
        due_ = false;
        const double size = std::min (1.0, curve_.mid / 1.2);
        const Plan front (bloomCurve_, fs_, dsp::lerp (rowSize (size, curve_.mid), 1.0, std::min (1.0, 0.04 * value (feedbackP))));
        Primes others;
        const double peak = kEarlyMs * 0.001 * fs_ * depth_.goal();
        bloom_.design (kBloom, front, others, now, peak);
    }
    LineSection section_;
    DelayBank<2> wobble_;
    Diffuser<5> bloom_;
    CircleOfFive tank_;
    PreDelay late_;
    DelayBank<4> voices_;
    Turn turn_;
    Glide depth_, feedback_, cross_, moved_, plain_;
    std::array<std::array<dsp::Svf, 4>, 2> split_;
    Curve curve_, bloomCurve_;
    float back_[2] {};
    bool due_ = false;
};

// --- Shaped Tail ----------------------------------------------------------------------------------
// Nothing goes round. Ninety-six taps per side on an uneven grid, signs at random,
// gains drawn by a formula, then four all-passes that are shorter than the ear's
// memory. After the last tap there is silence.
class ShapedTail : public ReverbBlock
{
public:
    enum { decayP, shapeP, mixP, diffusionP, latedryP, predelayP, modP, rateP, spreadP, lowcutP, highcutP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr int kTaps = 96;

    static double shapeAt (int shape, double u) noexcept
    {
        const double bell = std::exp (-0.5 * (u - 0.5) * (u - 0.5) / (0.18 * 0.18)), roof = 1.0 - std::abs (2.0 * u - 1.0);
        switch (shape)
        {
            case 0: return u;
            case 1: return (std::pow (100.0, u) - 1.0) / 99.0;
            case 2: return 0.5 * std::log10 (1.0 + 99.0 * u);
            case 3: return bell;
            case 4: return 1.0 - bell;
            case 5: return roof;
            case 6: return 1.0 - roof;
            default: return 1.0;
        }
    }

    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Length" : ""; }

protected:
    void build() override
    {
        section_.prepare (fs_);
        int size = 256;
        while (size < (int) (2.02 * fs_) + 2 * kGrid) size <<= 1;
        mask_ = (uint32_t) size - 1;
        for (auto& h : past_) h.assign ((size_t) size + kGrid, 0.0f);
        for (auto& a : smear_) a.prepare (fs_, (int) (0.042 * fs_) + 16, false);
        morph_.prepare (fs_); step_ = (float) (1.0 / (0.04 * fs_));
        turn_.prepare (fs_); depth_.prepare (fs_, 60.0); spread_.prepare (fs_, 15.0); last_.prepare (fs_, 10.0);
        dsp::Noise noise (0x5AFEu);
        for (auto& side : draw_) for (auto& d : side) { d.jitter = 0.45 * noise.next(); d.sign = noise.next() < 0.0 ? -1.0f : 1.0f; }
    }
    void clear() noexcept override
    {
        section_.clear(); turn_.reset(); morph_.reset();
        for (auto& h : past_) std::fill (h.begin(), h.end(), 0.0f);
        for (auto& a : smear_) a.reset();
        at_ = 0; fade_ = 0.0f; fading_ = false;
    }
    void settings (bool now) noexcept override
    {
        section_.set (*this, { predelayP, lowcutP, highcutP }, now);
        mix (value (mixP), LineSection::gain (value (levelP)));
        static constexpr double gains[4] { 0.7, 0.65, 0.6, 0.5 };
        for (size_t k = 0; k < 4; ++k) { smear_[k].gain ((float) (gains[k] * 0.01 * value (diffusionP))); if (now) smear_[k].snap(); }
        turn_.rate (value (rateP));
        depth_.set (0.01 * value (modP) * kSwayMs * 0.001 * fs_); spread_.set (0.1 * value (spreadP)); last_.set (0.01 * value (latedryP));
        if (now) { depth_.snap(); spread_.snap(); last_.snap(); }
        trails (isOn (trailsP), value (decayP) + 0.001 * value (predelayP) + 0.12 + 0.0025 * value (diffusionP));
        due_ = true;
        if (now) { aim (true); draw (sets_[0]); active_ = 0; }
    }
    void tick() noexcept override
    {
        section_.tick(); turn_.tick(); depth_.tick(); spread_.tick(); last_.tick();
        for (auto& a : smear_) a.tick();
        for (int k = 0; k < kMoving; ++k) sway_[k] = depth_.end() * (float) turn_.at (k / (double) kMoving);
        if (due_ && ! fading_ && ! morph_.busy())
        {
            aim (false);
            draw (sets_[1 - active_]); fading_ = true; fade_ = 0.0f;
        }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid], y[2][kGrid] {}, z[2][kGrid] {}, d[2][kGrid], e[2][kGrid] {};
        section_.in (l, r, x[0], x[1], n);
        for (size_t c = 0; c < 2; ++c) for (int i = 0; i < n; ++i)
        {
            const uint32_t p = (at_ + (uint32_t) i) & mask_;
            past_[c][p] = x[c][i]; if (p < kGrid) past_[c][p + mask_ + 1] = x[c][i];
        }
        // The last tap of a set is the input itself.
        const auto last = [&] (const Set& s, float (&to)[2][kGrid]) { for (size_t c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) to[c][i] = past_[c][(at_ + (uint32_t) i - (uint32_t) s.end) & mask_]; };
        play (sets_[active_], y, n); last (sets_[active_], d);
        if (fading_) { play (sets_[1 - active_], z, n); last (sets_[1 - active_], e); }
        at_ += (uint32_t) n;
        for (int i = 0; i < n; ++i)
        {
            float a = y[0][i], b = y[1][i], da = d[0][i], db = d[1][i];
            if (fading_)
            {
                a += fade_ * (z[0][i] - a); b += fade_ * (z[1][i] - b);
                da += fade_ * (e[0][i] - da); db += fade_ * (e[1][i] - db);
                if ((fade_ += step_) >= 1.0f) { fading_ = false; active_ = 1 - active_; std::swap (y, z); std::swap (d, e); }
            }
            alignas (32) float v[2] { a, b };
            const float share = morph_.place();
            for (auto& s : smear_) s.process (v, share);
            if (morph_.advance()) for (auto& s : smear_) s.delay.arrive();
            const float k = spread_.next(), late = last_.next();
            outL[i] = kLevel * v[0] + late * da;
            outR[i] = kLevel * (k * v[1] + std::sqrt (std::max (0.0f, 1.0f - k * k)) * v[0]) + late * db;
        }
        section_.out (outL, outR, n);
    }

private:
    static constexpr double kSwayMs = 3.0;
    static constexpr float kLevel = 0.91f;
    static constexpr int kMoving = 12;                      // every eighth tap
    struct Draw { double jitter = 0.0; float sign = 1.0f; };
    struct Tap { int at = 0; float gain = 0.0f; };
    struct Set { std::array<std::array<Tap, kTaps>, 2> tap {}; int end = 1; };

    void draw (Set& s) noexcept
    {
        due_ = false;
        // An all-pass of any gain holds a sound back by its own length on average. The taps
        // end that much earlier, so that the reverb ends where Decay says.
        const double length = value (decayP) * fs_ - held_;
        const int shape = choice (shapeP);
        for (size_t c = 0; c < 2; ++c)
        {
            double power = 1.0e-12;
            for (size_t k = 0; k < kTaps; ++k)
            {
                const double u = std::clamp (((double) k + 0.5 + draw_[c][k].jitter) / kTaps, 0.0, 1.0), g = shapeAt (shape, u);
                s.tap[c][k] = { (int) (u * length), (float) g * draw_[c][k].sign };
                power += g * g;
            }
            const auto even = (float) (1.0 / std::sqrt (power)); // equal loudness for every shape
            for (auto& t : s.tap[c]) t.gain *= even;
        }
        s.end = std::clamp ((int) std::lround (value (decayP) * fs_), 0, (int) mask_ - kGrid);
        show (0, value (decayP));
    }
    // All-pass lengths follow the distance of the taps, up to 40 ms, and shrink to nothing
    // with the last part of Diffusion.
    void aim (bool now) noexcept
    {
        static constexpr double relative[4] { 0.4, 0.9, 1.6, 2.6 };
        Primes primes; bool moves = false;
        const double part = std::min (1.0, value (diffusionP) / 60.0);
        held_ = 0;
        for (size_t k = 0; k < 4; ++k)
        {
            const int d = primes.take (part * std::min (0.040, relative[k] * value (decayP) / kTaps) * fs_, 2);
            held_ = std::min (held_ + d, (int) (0.5 * value (decayP) * fs_));
            for (int c = 0; c < 2; ++c) smear_[k].delay.aim (c, d);
            moves = moves || smear_[k].delay.moves();
        }
        if (now) { for (auto& a : smear_) a.delay.arrive(); morph_.reset(); } else morph_.start (moves);
    }
    void play (const Set& s, float (&out)[2][kGrid], int n) noexcept
    {
        for (size_t c = 0; c < 2; ++c)
        {
            const float* const h = past_[c].data();
            for (size_t k = 0; k < kTaps; ++k)
            {
                const Tap& t = s.tap[c][k];
                float* const __restrict to = out[c];
                if (k % 8 == 5) // these move between the samples
                {
                    const double place = std::max (1.0, t.at + (double) sway_[k / 8] * (c == 0 ? 1.0 : -1.0));
                    const int whole = (int) place; const float f = (float) (place - whole);
                    const uint32_t from = at_ - (uint32_t) whole;
                    for (int i = 0; i < n; ++i)
                    {
                        const float a = h[(from + (uint32_t) i) & mask_], b = h[(from + (uint32_t) i - 1) & mask_];
                        to[i] += t.gain * (a + f * (b - a));
                    }
                    continue;
                }
                addScaled (to, h + ((at_ - (uint32_t) t.at) & mask_), t.gain, n);
            }
        }
    }

    LineSection section_;
    std::vector<float> past_[2];
    uint32_t mask_ = 255, at_ = 0;
    std::array<std::array<Draw, kTaps>, 2> draw_ {};
    std::array<Set, 2> sets_ {};
    std::array<AllpassBank<2>, 4> smear_;
    Morph morph_;
    Turn turn_;
    Glide depth_, spread_, last_;
    float sway_[kMoving] {}, fade_ = 0.0f, step_ = 0.001f;
    int active_ = 0, held_ = 0;
    bool fading_ = false, due_ = false;
};

// Three delays with three all-passes each, around one reflection: few ways, but deep ones,
// which leave the echoes in front of them alone.
class ThreeDeep : public own::Engine
{
public:
    static constexpr int kLines = 3, kDeep = 3;
    static constexpr double kWay[kLines] { 67.3, 83.7, 101.9 }, kInner[kLines][kDeep] { { 17.9, 31.3, 47.3 }, { 21.1, 27.7, 53.9 }, { 14.3, 37.1, 43.9 } };
    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float v[kLines], w[kLines]; const float x[2] { xl[i], xr[i] }, g = loudness();
            for (int k = 0; k < kLines; ++k) { v[k] = loss_[k].run (way_[k].read()); for (int j = 0; j < kDeep; ++j) v[k] = inner_[k][j].pass (v[k], (j + k) & 1 ? -0.56f : 0.56f); }
            outL[i] = g * (0.8f * (v[0] - 0.6f * v[2]) + 0.45f * (inner_[1][2].tap (0.5f) - way_[2].tap (0.31f))); outR[i] = g * (0.8f * (v[1] + 0.6f * v[2]) + 0.45f * (inner_[0][2].tap (0.45f) - way_[1].tap (0.36f)));
            const float s = 0.66666667f * (v[0] + v[1] + v[2]);
            for (int k = 0; k < 3; ++k) w[k] = v[(k + 1) % 3] - s;
            way_[0].push (w[0] + 0.7f * x[0]); way_[1].push (w[1] - 0.7f * x[1]); way_[2].push (w[2] + 0.5f * (x[0] - x[1]) + 0.35f * (x[0] + x[1]));
        }
    }
protected:
    void build() override
    {
        for (int k = 0; k < kLines; ++k) { add (way_[k], kWay[k], 0.45); for (int j = 0; j < kDeep; ++j) add (inner_[k][j], kInner[k][j], j ? 0.0 : 0.25); }
    }
    void empty() noexcept override { for (auto& f : loss_) f.clear(); }
    void design() noexcept override
    {
        fit (150);
        for (int k = 0; k < kLines; ++k) { double t = kWay[k]; for (double ms : kInner[k]) t += ms; lose (loss_[k], t); }
        even (2.0, 1.1 * 150);
    }
private:
    own::Line way_[kLines], inner_[kLines][kDeep];
    own::Loss loss_[kLines];
};

// --- Repeat Haze ----------------------------------------------------------------------------------------
// The pre-delay is the distance of the echoes. They go round through a loss and two
// short all-passes, a little softer every time, and each one also feeds a tank.
// Echoes and tank fade at the same rate.
class RepeatHaze : public ReverbBlock
{
public:
    enum { decayP, predelayP, mixP, toneP, lowcutP, highcutP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr DiffuserSet<2> kSoft { { 149, 257 }, { 0.4, 0.4 } }; // 3.1 and 5.3 ms

protected:
    void build() override
    {
        section_.prepare (fs_, 1.0); tail_.prepare (fs_, 20.0);
        echo_.prepare ((int) (0.21 * fs_) + 64);
        soft_.prepare (fs_, kSoft, 1.0, true);
        tank_.start (fs_);
        morph_.prepare (fs_);
    }
    void clear() noexcept override { section_.clear(); echo_.reset(); loss_.reset(); soft_.reset(); tank_.forget(); morph_.reset(); }
    void settings (bool now) noexcept override
    {
        section_.set (*this, { -1, lowcutP, highcutP }, now);
        mix (value (mixP), LineSection::gain (value (levelP)));
        soft_.density (kSoft, 1.0, now);
        curve_ = kRepeatHazeCurve; curve_.mid = value (decayP); curve_.high = trebleRatio (kRepeatHazeCurve.high, value (toneP));
        trails (isOn (trailsP), longestDecay (curve_) + 0.001 * value (predelayP) + 0.1);
        { own::Space t; t.decay = kTankShare * curve_.mid; t.low = curve_.low; t.lowHz = curve_.lowHz; t.high = curve_.high; t.highHz = curve_.highHz; t.depth = 0.5; t.rate = 0.4; tank_.aim (t, now); }
        due_ = true;
        if (now) design (true);
    }
    void tick() noexcept override
    {
        section_.tick(); tail_.tick(); soft_.tick(); tank_.tick();
        if (due_ && ! soft_.busy() && ! morph_.busy()) design (false);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float sl[kGrid], sr[kGrid], tl[kGrid], tr[kGrid];
        for (int i = 0; i < n; ++i)
        {
            alignas (32) float e[2], x[2];
            echo_.read (e, morph_.place());
            float a = e[0], b = e[1];
            // One turn: the loss of the delay, then the two all-passes with theirs.
            loss_.process (e);
            x[0] = e[0]; x[1] = e[1];
            soft_.process (x[0], x[1]);
            x[0] += l[i]; x[1] += r[i];
            echo_.write (x);
            if (morph_.advance()) echo_.arrive();
            sl[i] = a; sr[i] = b;
        }
        tank_.process (sl, sr, tl, tr, n);
        for (int i = 0; i < n; ++i) { const float t = tail_.next(); outL[i] = kEcho * sl[i] + t * tl[i]; outR[i] = kEcho * sr[i] + t * tr[i]; }
        section_.out (outL, outR, n);
    }

private:
    static constexpr float kEcho = 0.616f;
    static constexpr double kTail = 0.396, kTankShare = 0.6;
    void design (bool now) noexcept
    {
        due_ = false;
        // The tank is fed again and again while it fades. With the decay of the echoes the
        // two together would fall more slowly than either, so the tank gets a little less.
        
        const Plan whole (curve_, fs_, 1.0);
        Primes others;
        soft_.design (kSoft, whole, others, now);
        const int turn = std::max (32, (int) std::lround (0.001 * value (predelayP) * fs_ - soft_.seconds() * fs_));
        for (int c = 0; c < 2; ++c) { echo_.aim (c, turn); loss_.set (c, whole.decay.at (turn / fs_)); }
        if (now) { echo_.arrive(); morph_.reset(); loss_.go (0); } else { morph_.start (echo_.moves()); loss_.go (morph_.length()); }
        Balance turnOnly;
        turnOnly.add (whole.decay, turn / fs_, loss_.goal (0));
        for (int b = 0; b < kBands; ++b) show (b, turnOnly.decay (b));
        tail_.set (kTail * evened (curve_.mid, kRepeatHazeCurve.mid)); if (now) tail_.snap();
    }
    LineSection section_;
    DelayBank<2> echo_;
    LossBank<2> loss_;
    Diffuser<2> soft_;
    ThreeDeep tank_;
    Morph morph_;
    Curve curve_;
    Glide tail_;
    bool due_ = false;
};

// The bed under the grains of Grain Pad: a corridor of six stretches bent into a ring. Sound
// goes round it both ways at once, and at every joint a part of each way changes over to the
// other. Nothing is lost there, so the stretches alone set the decay, and no wave ever comes
// back the way it left.
class RoundBed
{
public:
    static constexpr size_t kParts = 6;
    static constexpr double kMs[kParts] { 31.3, 47.9, 37.1, 58.7, 43.3, 53.1 }, kDoorMs[2][3] { { 5.3, 11.9, 19.7 }, { 6.1, 10.3, 21.1 } };
    void prepare (double fs, const Curve& c)
    {
        fs_ = fs;
        for (size_t i = 0; i < kParts; ++i) for (size_t d = 0; d < 2; ++d)
        {
            way_[i][d].prepare (fs, kMs[i] + 4.0);
            loss_[i][d].corners (fs, c.lowHz, c.highHz); loss_[i][d].set (0.001 * kMs[i], c.mid, c.low, c.high);
        }
        for (size_t s = 0; s < 2; ++s) for (size_t k = 0; k < 3; ++k) door_[s][k].prepare (fs, kDoorMs[s][k] + 2.0);
    }
    void clear() noexcept
    {
        for (auto& p : way_) for (auto& w : p) w.clear();
        for (auto& p : loss_) for (auto& l : p) l.clear();
        for (auto& s : door_) for (auto& d : s) d.clear();
        phase_ = 0.0; lay (true);
    }
    void tick() noexcept { phase_ += 0.23 * kGrid / fs_; if (phase_ >= 1.0) phase_ -= 1.0; lay (false); }
    double decay (int band) const noexcept { return loss_[0][0].decay (kBandHz[band], fs_, 0.001 * kMs[0]); }
    void process (float& l, float& r) noexcept
    {
        for (auto& d : door_[0]) l = d.pass (l, 0.62f);
        for (auto& d : door_[1]) r = d.pass (r, 0.62f);
        float a[kParts], b[kParts];                                // ends of the stretches, one way round and the other
        for (size_t i = 0; i < kParts; ++i) { a[i] = loss_[i][0].run (way_[i][0].read()); b[i] = loss_[i][1].run (way_[i][1].read()); }
        constexpr float s = 0.6f, c = 0.8f;
        for (size_t i = 0; i < kParts; ++i)
        {
            const size_t next = i + 1 == kParts ? 0 : i + 1;
            const float on = c * a[i] - s * b[next], back = s * a[i] + c * b[next];
            way_[next][0].push (on + (next == 0 ? l : (next == 3 ? -r : 0.0f)));
            way_[i][1].push (back + (i == 2 ? r : (i == 5 ? l : 0.0f)));
        }
        l = a[0] - a[2] + a[4] + b[1] - b[3] - b[5]; r = a[1] - a[3] + a[5] - b[0] + b[2] + b[4];
    }
private:
    void lay (bool now) noexcept
    {
        const auto put = [now] (own::Line& line, double to) { if (now) line.jump (to); else line.to (to); };
        for (size_t i = 0; i < kParts; ++i) for (size_t d = 0; d < 2; ++d)
        {
            const double rest = std::round (0.001 * kMs[i] * fs_);
            put (way_[i][d], (i + d) % 3 == 0 ? rest + 0.0004 * fs_ * std::sin (2.0 * kPi * (phase_ + 0.17 * (double) i + 0.5 * (double) d)) : rest);   // four of twelve move
        }
        for (size_t s = 0; s < 2; ++s) for (size_t k = 0; k < 3; ++k) put (door_[s][k], std::round (0.001 * kDoorMs[s][k] * fs_));
    }
    std::array<std::array<own::Line, 2>, kParts> way_;
    std::array<std::array<own::Loss, 2>, kParts> loss_;
    std::array<std::array<own::Line, 3>, 2> door_;
    double fs_ = 48000.0, phase_ = 0.0;
};

// --- Grain Pad ---------------------------------------------------------------------------------------------
// The last second and a half of sound, taken apart into thirty-two overlapping grains
// that play it back from random places. What they play goes into the memory again, so
// a chord stands still as a moving pad; Dwell sets for how long. A tank behind the
// grains makes them one sound.
class GrainPad : public ReverbBlock
{
public:
    enum { dwellP, conditionP, mixP, gainP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;

protected:
    void build() override
    {
        int size = 256;
        while (size < (int) (1.5 * fs_)) size <<= 1;
        mask_ = (uint32_t) size - 1;
        memory_.assign ((size_t) size, 0.0f);
        bed_.prepare (fs_, kGrainPadCurve);
        gain_.prepare (fs_, 20.0); return_.prepare (fs_, 30.0);
        release_ = (float) (1.0 - std::exp (-1.0 / (0.15 * fs_)));
        low_.highpass (fs_, 45.0, 0.70710678);
    }
    void clear() noexcept override
    {
        std::fill (memory_.begin(), memory_.end(), 0.0f);
        bed_.clear(); low_.reset();
        noise_ = dsp::Noise (0x6A41u); at_ = 0; peak_ = 0.0f; tank_ = 0.0f;
        for (size_t g = 0; g < grains_.size(); ++g)
        {
            start (grains_[g]);
            // At the beginning they are already spread over their lives.
            Grain& x = grains_[g];
            const int done = (int) (x.left * (double) g / (double) grains_.size());
            const double turn = 2.0 * kPi * done / x.left;
            x.c = (float) std::cos (turn); x.s = (float) std::sin (turn); x.delay += x.step * done; x.left -= done;
        }
    }
    void settings (bool now) noexcept override
    {
        mix (value (mixP), LineSection::gain (value (levelP)));
        condition_ = choice (conditionP);
        gain_.set (dsp::dbToGain (-24.0 + 0.36 * value (gainP)));
        // 0.3 to 8 s for 60 dB; Hazard gives nearly everything back.
        const double memory = 0.3 * std::pow (8.0 / 0.3, 0.01 * value (dwellP));
        return_.set (condition_ == 2 ? dsp::lerp (0.75, 0.98, 0.01 * value (dwellP)) : std::pow (10.0, -3.0 * kTurn / memory));
        if (now) { gain_.snap(); return_.snap(); }
        trails (isOn (trailsP), (condition_ == 2 ? 40.0 : memory + 0.7) + kGrainPadCurve.mid);
        if (now) for (int b = 0; b < kBands; ++b) show (b, bed_.decay (b));
    }
    void tick() noexcept override
    {
        bed_.tick(); gain_.tick(); return_.tick();
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            float a = 0.0f, b = 0.0f;
            for (auto& g : grains_)
            {
                if (g.left <= 0) start (g);
                const float y = (0.5f - 0.5f * g.c) * read (g.delay);
                a += g.toLeft * y; b += g.toRight * y;
                const float c = g.c * g.turnC - g.s * g.turnS; g.s = g.s * g.turnC + g.c * g.turnS; g.c = c;
                g.delay += g.step;
                --g.left;
            }
            a *= kCloud; b *= kCloud;
            // Back into the memory: the input, the cloud, and a little of the tank.
            float x = gain_.next() * 0.5f * (l[i] + r[i]) + return_.next() * 0.70710678f * (a + b) + kFromTank * tank_;
            x = (float) low_.process (x);
            const float level = std::abs (x);
            peak_ = level > peak_ ? level : peak_ + release_ * (level - peak_);
            if (peak_ > kCeiling) x *= kCeiling / peak_;     // never louder than this, however much comes back
            memory_[at_ & mask_] = settled (x);
            ++at_;

            float c = a, d = b;
            bed_.process (c, d);
            c *= kBed; d *= kBed;
            tank_ = 0.5f * (c - d);
            outL[i] = kOut * (0.5f * a + 0.7f * c); outR[i] = kOut * (0.5f * b + 0.7f * d);
        }
    }

private:
    static constexpr double kTurn = 0.45;             // mean time from the memory through a grain
    static constexpr float kOut = 2.8f, kCloud = 0.29f, kFromTank = 0.05f, kCeiling = 0.35f, kBed = 0.34f;
    struct Grain { double delay = 0.0, step = 0.0; float c = 1.0f, s = 0.0f, turnC = 1.0f, turnS = 0.0f, toLeft = 0.0f, toRight = 0.0f; int left = 0; };

    double random() noexcept { return 0.5 + 0.5 * noise_.next(); }
    void start (Grain& g) noexcept
    {
        g.left = std::max (16, (int) ((0.09 + 0.17 * random()) * fs_));
        double cents = 0.0; bool backwards = false;
        const double from = 0.7 * random();                  // seconds ago
        if (condition_ == 0) cents = 8.0 * random() - 4.0;
        else if (condition_ == 1) cents = kClimb * from + 3.0 * random() - 1.5;
        else
        {
            static constexpr double steps[5] { -1200.0, 0.0, 700.0, 1200.0, 1900.0 };
            cents = steps[std::min (4, (int) (5.0 * random()))];
            backwards = random() < 0.25;
        }
        const double speed = std::exp2 (cents / 1200.0) * (backwards ? -1.0 : 1.0);
        g.step = 1.0 - speed;                                // growth of the delay per sample
        const double most = (double) mask_ - 8.0, ahead = std::max (0.0, -g.step * g.left) + 4.0;
        g.delay = std::min (ahead + from * fs_, most - std::max (0.0, g.step * g.left));
        const double turn = 2.0 * kPi / g.left, pan = 0.5 * kPi * random();
        g.turnC = (float) std::cos (turn); g.turnS = (float) std::sin (turn); g.c = 1.0f; g.s = 0.0f;
        const float sign = random() < 0.5 ? -1.0f : 1.0f;
        g.toLeft = sign * (float) std::cos (pan); g.toRight = sign * (float) std::sin (pan);
    }
    float read (double delay) const noexcept
    {
        const int i = (int) delay; const auto f = (float) (delay - i);
        const uint32_t t = at_ - (uint32_t) i;
        const float a = memory_[(t + 1) & mask_], b = memory_[t & mask_], c = memory_[(t - 1) & mask_], e = memory_[(t - 2) & mask_];
        const float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
    static constexpr double kClimb = 12.0;                   // cents per second of age

    std::vector<float> memory_;
    uint32_t mask_ = 255, at_ = 0;
    std::array<Grain, 32> grains_ {};
    RoundBed bed_;
    Glide gain_, return_;
    dsp::Biquad low_;
    dsp::Noise noise_;
    float peak_ = 0.0f, release_ = 0.001f, tank_ = 0.0f;
    int condition_ = 0;
};
} // namespace

void addGlintBloom (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.glint-bloom"; i.name = "Glint Bloom"; i.reference = "Line 6 Helix Glitz";
    i.note = "The original algorithm is closed and its ranges are unpublished. Follows its controls, what users found out about them, and the published idea of a build-up stage in front of a tank. Network and ranges are our own; Feedback is an addition, "
             "and with it the build-up can outlast the decay on the display.";
    i.params = { decay (0.5f, 20, 5), percent ("depth", "Depth", 35), logParam ("rate", "Rate", Unit::hertz, 0.05f, 5, 0.6f, true), percent ("modmix", "Mod Mix", 50), logParam ("xover", "Xover", Unit::hertz, 100, 8000, 700), knob::mix (36),
                 linear ("delay", "Delay", Unit::milliseconds, 0, 500, 40, true), predelay (0, 250, 0), percent ("feedback", "Feedback", 30), outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<GlintBloom> (r, i);
}
void addShapedTail (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.shaped-tail"; i.name = "Shaped Tail"; i.reference = "Line 6 Helix Nonlinear";
    i.note = "The original algorithm is closed. Follows its controls, the published decay range and the names and descriptions of its eight shapes. The formulas of the shapes, the taps and the all-passes are our own.";
    i.params = { logParam ("decay", "Decay", Unit::seconds, 0.001f, 2, 0.6f, true), choices ("shape", "Shape", { "Linear", "Log", "Inverse Log", "Gauss", "Inverse Gauss", "Triangle", "Inverse Triangle", "Full" }, 0), knob::mix (35),
                 diffusion (60), percent ("latedry", "Late Dry", 0), predelay (0, 250, 0), percent ("mod", "Mod", 15), logParam ("rate", "Rate", Unit::hertz, 0.05f, 5, 0.4f, true), linear ("spread", "Spread", Unit::none, 0, 10, 10),
                 outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<ShapedTail> (r, i);
}
void addRepeatHaze (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.repeat-haze"; i.name = "Repeat Haze"; i.reference = "Line 6 M9/M13 and Helix Legacy Echo";
    i.note = "The original algorithm is closed and its decay times are unpublished. Follows its controls, the published pre-delay range and the description of distinct repeats inside a reverb. Loop and tank are our own.";
    i.params = { decay (0.2f, 12, 3.4f), predelay (20, 200, 110), knob::mix (30), toneKnob (5), outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<RepeatHaze> (r, i);
}
void addGrainPad (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.grain-pad"; i.name = "Grain Pad"; i.reference = "Line 6 M9/M13 and Helix Legacy Particle Verb";
    i.note = "The original algorithm is closed; grain sizes, pitch slope and memory are unpublished. Follows its controls and the description of its three conditions. Grains and laws are our own, and so is the tank under them: a corridor bent into a ring that the sound goes round both ways. "
             "The decay on the display is that of the tank; the pad itself lasts as long as Dwell says.";
    i.params = { percent ("dwell", "Dwell", 50), choices ("condition", "Condition", { "Stable", "Critical", "Hazard" }, 0), knob::mix (40), percent ("gain", "Gain", 50), levelDb(), knob::trails() };
    addBlock<GrainPad> (r, i);
}
} // namespace mr::reverb
