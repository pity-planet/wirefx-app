// Four boxes with springs in them, and four ways to build one:
//
//   Combo Spring    the long pan of an amplifier: up to three springs, each a waveguide both ways (Springs.h)
//   Drip Tank       a short pan: every spring is two halves joined in the middle, and the joint sends a part back
//   Boxed Springs   four springs that hang in one frame and pass a part of what they carry on to each other
//   Loose Coil      a pair of slack coils that knock against their neighbours when they swing far
#include "Sections.h"
#include "Springs.h"
#include "Wires.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

// Every spring has a pickup of its own. The left side hears their sum, the right side has
// the second and the third one turned round: with more than one spring the tail is wide,
// and each side has the density of the whole tank.
template <typename Pickup>
void toSides (float (&y)[2], Pickup&& pickup) noexcept
{
    for (size_t k = 0; k < 3; ++k) { const float p = pickup (k); y[0] += p; y[1] += k == 0 ? p : -p; }
}

// What the treble loses at an end of a spring beyond the even decay, as a shelf near the transition.
struct Rust
{
    dsp::Biquad shelf;
    double db = 0.0;
    void set (double rate, double transition, double loss) noexcept { db = loss; shelf.highShelf (rate, std::min (0.88 * transition, 0.44 * rate), 0.7, -2.0 * loss); }
    float run (float x) noexcept { return settled ((float) shelf.process (x)); }
};
// Decibels at the transition for a treble that lasts `high` times as long, over `samples` of way.
inline double rusted (const wire::Stretch& s, double decaySamples, double high) noexcept { return 60.0 * s.delay (0.88 * s.angle) / decaySamples * std::max (0.0, 1.0 / high - 1.0) * 0.8; }

// The pan of Drip Tank. A real spring is often two, wound in opposite directions and hooked
// together: the hook sends a third of the wave back. So a second, shorter drip falls into the first.
class HookedPan
{
public:
    static constexpr int kSprings = 3, kWays = 4 * kSprings;       // there, on, back, home
    static constexpr double kHook = 0.33, kPlace = 0.46;          // sine of what turns round; where the hook sits
    void prepare (double fs, const Coil (&coils)[kSprings])
    {
        rate_.prepare (fs); const double r = rate_.rate();
        for (size_t i = 0; i < kSprings; ++i)
        {
            coil_[i] = coils[i];
            for (size_t k = 0; k < 4; ++k)
            {
                auto& s = part_[4 * i + k];
                s.fit (coils[i].seconds * r * (k == 0 || k == 3 ? kPlace : 1.0 - kPlace), coils[i].transition, r, Row::kSections, 2, 1.25);
                s.plain = std::round (s.plain); line_[4 * i + k].prepare (s.plain);
            }
        }
    }
    void clear() noexcept { rate_.clear(); row_.clear(); for (auto& l : line_) l.clear(); for (auto& e : end_) e.shelf.reset(); }
    void decay (double seconds, double high) noexcept
    {
        const double d = seconds * rate_.rate(); seconds_ = seconds;
        for (int w = 0; w < kWays; ++w) { auto& s = part_[(size_t) w]; s.last (d); row_.set (w, s.angle, s.radius, s.keep); }
        for (size_t i = 0; i < kSprings; ++i) for (size_t e = 0; e < 2; ++e) end_[2 * i + e].set (rate_.rate(), coil_[i].transition, rusted (part_[4 * i], d, high) + rusted (part_[4 * i + 1], d, high));
    }
    double shown (double hz) const noexcept
    {
        const double r = rate_.rate(), w = 2.0 * kPi * hz / r, there = part_[0].delay (w) + part_[1].delay (w), lost = 60.0 * there / (seconds_ * r);
        return 60.0 * there / r / (lost - dsp::gainToDb (end_[0].shelf.magnitude (r, hz)));
    }
    void process (float drive, float* pickup) noexcept
    {
        for (int i = 0; i < kSprings; ++i) pickup[i] = rate_.next (i);
        float x; if (! rate_.feed (drive, x)) return;
        float in[kWays], out[kWays];
        for (size_t w = 0; w < kWays; ++w) in[w] = (float) part_[w].held * line_[w].at ((int) part_[w].plain - 1);
        row_.run (in, out);
        constexpr float s = (float) kHook; const float c = std::sqrt (1.0f - s * s);
        for (size_t i = 0; i < kSprings; ++i)
        {
            const float* o = out + 4 * i; Wire* l = line_.data() + 4 * i;
            const float end = end_[2 * i].run (o[1]), home = end_[2 * i + 1].run (o[3]);
            l[0].push (x - home); l[1].push (c * o[0] - s * o[2]); l[2].push (-end); l[3].push (s * o[0] + c * o[2]);
            rate_.give ((int) i, end);
        }
    }
private:
    using Row = wire::Chirps<kWays, 2, 10>; using Wire = wire::Wire;
    wire::LowRate<kSprings> rate_;
    Row row_;
    std::array<wire::Stretch, kWays> part_;
    std::array<Wire, kWays> line_;
    std::array<Rust, 2 * kSprings> end_;
    std::array<Coil, kSprings> coil_;
    double seconds_ = 2.8;
};

// The box of Boxed Springs. Each spring is one closed way, lightly stretched; the frame turns
// the four ends a little into each other, which loses nothing and ties them to one dense tail.
class SprungFrame
{
public:
    static constexpr int kSprings = 4;                             // left, right, left, right
    void prepare (double fs, const Coil (&coils)[kSprings])
    {
        for (auto& l : rate_) l.prepare (fs);
        const double r = rate_[0].rate();
        for (size_t i = 0; i < kSprings; ++i)
        {
            coil_[i] = coils[i];
            auto& s = part_[i]; s.fit (2.0 * coils[i].seconds * r, coils[i].transition, r, Row::kSections, 2, 0.6);
            s.plain = std::round (s.plain); line_[i].prepare (s.plain);
            static constexpr double places[4] { 0.29, 0.44, 0.66, 0.87 };
            for (size_t k = 0; k < 4; ++k) tap_[i][k] = std::max (0, (int) (places[k] * s.plain * (1.0 + 0.021 * (double) i)) - 1);
        }
    }
    void clear() noexcept { for (auto& l : rate_) l.clear(); row_.clear(); for (auto& l : line_) l.clear(); for (auto& e : end_) e.shelf.reset(); }
    void decay (double seconds, double high) noexcept
    {
        const double d = seconds * rate_[0].rate(); seconds_ = seconds;
        for (size_t i = 0; i < kSprings; ++i) { auto& s = part_[i]; s.last (d); row_.set ((int) i, s.angle, s.radius, s.keep); end_[i].set (rate_[0].rate(), coil_[i].transition, rusted (s, d, high)); }
    }
    double shown (double hz) const noexcept
    {
        const double r = rate_[0].rate(), there = part_[1].delay (2.0 * kPi * std::min (hz, 0.95 * coil_[1].transition) / r), lost = 60.0 * there / (seconds_ * r);
        return 60.0 * there / r / (lost - dsp::gainToDb (end_[1].shelf.magnitude (r, std::min (hz, 0.95 * coil_[1].transition))));
    }
    void process (float inL, float inR, float& outL, float& outR) noexcept
    {
        outL = rate_[0].next (0); outR = rate_[1].next (0);
        float l = 0.0f, r = 0.0f;
        const bool due = rate_[0].feed (inL, l); rate_[1].feed (inR, r);
        if (! due) return;
        float in[kSprings], v[kSprings];
        for (size_t i = 0; i < kSprings; ++i) in[i] = (float) part_[i].held * line_[i].at ((int) part_[i].plain - 1);
        row_.run (in, v);
        for (size_t i = 0; i < kSprings; ++i) v[i] = end_[i].run (v[i]);
        const auto far = [this] (size_t i, size_t k) { return line_[i].at (tap_[i][k]); };
        // Heard where the wave passes the middle, at the end, and faintly at the clamps on the way.
        rate_[0].give (0, 0.8f * (far (0, 1) - far (2, 1)) + 0.55f * (v[0] + v[2]) + 0.30f * (far (1, 0) - far (3, 2)) - 0.26f * (far (0, 3) + far (2, 0)));
        rate_[1].give (0, 0.8f * (far (1, 1) - far (3, 1)) + 0.55f * (v[1] + v[3]) - 0.30f * (far (0, 2) - far (2, 3)) + 0.26f * (far (1, 3) + far (3, 0)));
        const auto lean = [&v] (size_t a, size_t b) { constexpr float s = 0.342f, c = 0.9397f; const float x = v[a], y = v[b]; v[a] = c * x - s * y; v[b] = s * x + c * y; };
        lean (0, 1); lean (2, 3); lean (0, 3); lean (1, 2);
        line_[0].push (l - v[0]); line_[1].push (r - v[1]); line_[2].push (l + v[2]); line_[3].push (r + v[3]);
    }
private:
    using Row = wire::Chirps<kSprings, 2, 14>;
    std::array<wire::LowRate<1>, 2> rate_;
    Row row_;
    std::array<wire::Stretch, kSprings> part_;
    std::array<wire::Wire, kSprings> line_;
    std::array<Rust, kSprings> end_;
    std::array<Coil, kSprings> coil_;
    std::array<std::array<int, 4>, kSprings> tap_ {};
    double seconds_ = 3.0;
};

// The coils of Loose Coil: there and back for each of two, and at the far end a gap. A swing
// wider than the gap meets the next turn: the wave loses its tip there, and what is lost
// comes out as a short buzz of metal. Only a coil that is hung slack and struck hard gets that far.
class SlackPair
{
public:
    static constexpr double kKnocks = 1.0;
    void prepare (double fs, double longest)
    {
        rate_.prepare (fs); for (auto& l : line_) l.prepare (longest * rate_.rate());
    }
    void clear() noexcept { rate_.clear(); row_.clear(); for (auto& l : line_) l.clear(); for (auto& e : end_) e.shelf.reset(); for (auto& b : buzz_) b.reset(); sway_[0] = sway_[1] = 0.0; noise_ = dsp::Noise (0x71E5u); }
    // `trips`: round trips until a spring has faded by 60 dB.
    void hang (const Coil (&coils)[2], double trips, double high, double slack) noexcept
    {
        const double r = rate_.rate();
        for (size_t i = 0; i < 2; ++i)
        {
            coil_[i] = coils[i]; seconds_[i] = kKnocks * trips * 2.0 * coils[i].seconds;
            auto& s = part_[i]; s.fit (coils[i].seconds * r, coils[i].transition, r, Row::kSections, 4, 1.0); s.plain = std::round (s.plain); s.last (seconds_[i] * r);
            for (size_t w = 0; w < 2; ++w) { row_.set ((int) (2 * i + w), s.angle, s.radius, s.keep); end_[2 * i + w].set (r, coils[i].transition, rusted (s, seconds_[i] * r, high)); }
            buzz_[i].set (r, std::min (0.40 * r, (i == 0 ? 0.62 : 0.74) * coils[i].transition), 3.5);
        }
        gap_ = (float) (1.6 - 1.2 * slack); metal_ = (float) (0.25 + 0.6 * slack);
    }
    void sway (int i, double ms) noexcept { sway_[(size_t) i] = 0.001 * ms * rate_.rate(); }
    double shown (double hz) const noexcept
    {
        const double r = rate_.rate(), there = part_[0].delay (2.0 * kPi * hz / r), lost = 60.0 * there / (seconds_[0] * r);
        return 60.0 * there / r / (lost - dsp::gainToDb (end_[0].shelf.magnitude (r, hz))) / kKnocks;
    }
    void process (float drive, float* pickup) noexcept
    {
        pickup[0] = rate_.next (0); pickup[1] = rate_.next (1);
        float x; if (! rate_.feed (drive, x)) return;
        float in[4], out[4];
        for (size_t w = 0; w < 4; ++w) { const auto& s = part_[w / 2]; in[w] = (float) s.held * line_[w].read (std::max (1.0, s.plain - 1.0 + sway_[w / 2])); }
        row_.run (in, out);
        for (size_t i = 0; i < 2; ++i)
        {
            float there = end_[2 * i].run (out[2 * i]);
            const float home = end_[2 * i + 1].run (out[2 * i + 1]), size = std::abs (there);
            const float over = std::max (0.0f, size - gap_), hit = over * (float) noise_.next();
            there += (there < 0.0f ? 0.45f : -0.45f) * over;
            const float metal = (float) buzz_[i].process (hit).band;
            line_[2 * i].push (x - home); line_[2 * i + 1].push (0.35f * hit - there);
            rate_.give ((int) i, there + metal_ * metal);
        }
    }
private:
    using Row = wire::Chirps<4, 4, 14>;
    wire::LowRate<2> rate_;
    Row row_;
    std::array<wire::Wire, 4> line_;
    std::array<wire::Stretch, 2> part_;
    std::array<Rust, 4> end_;
    std::array<Coil, 2> coil_;
    std::array<dsp::Svf, 2> buzz_;
    dsp::Noise noise_ { 0x71E5u };
    double seconds_[2] { 2.7, 2.2 }, sway_[2] {};
    float gap_ = 1.0f, metal_ = 0.5f;
};

// --- Combo Spring ---------------------------------------------------------------------------
// Two long springs between the thin drive and return stages of a combo amplifier.
// Density fades in the second and then a third spring.
class ComboSpring : public ReverbBlock
{
public:
    enum { timeP, levelP, toneP, densityP, predelayP, depthP, rateP, restP };
    using ReverbBlock::ReverbBlock;
    static constexpr Coil kCoils[3] { { 0.033, 4100.0 }, { 0.041, 4500.0 }, { 0.037, 4300.0 } };

protected:
    void build() override
    {
        section_.prepare (fs_);
        bank_.prepare (fs_, 0.045, 3); bank_.set (kCoils, 3);
        for (auto& h : high_) h.prepare (fs_, 0.045);
        driver_.prepare(); driver_.set (0.4, false);
        thinIn_.set (fs_, 306.7); for (auto& f : thinOut_) f.set (fs_, 384.4); for (auto& f : dull_) f.lowpass (fs_, 5000.0, 0.70710678);
        turn_.prepare (fs_); depth_.prepare (fs_, 60.0);
        for (auto& g : share_) g.prepare (fs_, 20.0);
    }
    void clear() noexcept override { section_.clear(); bank_.clear(); for (auto& h : high_) h.clear(); driver_.clear(); thinIn_.reset(); for (auto& f : thinOut_) f.reset(); for (auto& f : dull_) f.reset(); turn_.reset(); }
    void settings (bool now) noexcept override
    {
        section_.set (*this, { toneP, predelayP, restP }, now);
        levels (0.01 * value (restP + StudioSection::direct), 0.01 * value (levelP));
        const double d = value (densityP), second = std::clamp ((d - 1.0) / 4.0, 0.0, 1.0), third = std::clamp ((d - 5.0) / 5.0, 0.0, 1.0);
        const double even = 1.0 / std::sqrt (1.0 + second + third);
        share_[0].set (even); share_[1].set (even * std::sqrt (second)); share_[2].set (even * std::sqrt (third));
        turn_.rate (value (rateP)); depth_.set (0.01 * value (depthP) * kSwayMs);
        if (now) { depth_.snap(); for (auto& g : share_) g.snap(); }
        const std::array<double, 3> last { time_, low_, treble_ };
        time_ = value (timeP); low_ = StudioSection::damped (1.0, value (restP + StudioSection::lowdamp)); treble_ = std::min (0.98, StudioSection::damped (0.5, value (restP + StudioSection::highdamp)));
        trails (isOn (restP + StudioSection::carry), time_ * std::max (1.0, low_) + 0.001 * value (predelayP) + 0.1);
        if (due_ == 0 && last != std::array<double, 3> { time_, low_, treble_ }) due_ = 1;
        if (now) { design(); bank_.settle(); }
    }
    void tick() noexcept override
    {
        section_.tick(); turn_.tick(); depth_.tick();
        for (auto& g : share_) g.tick();
        for (int i = 0; i < 3; ++i) bank_.sway (i, depth_.end() * turn_.at (i / 3.0));
        if (due_ > 0 && ++due_ > kPause) design();
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float xl[kGrid], xr[kGrid];
        section_.in (l, r, xl, xr, n);
        for (int i = 0; i < n; ++i)
        {
            float pickup[SpringBank::kMost] {};
            const float drive = driver_.process (thinIn_.high (0.5 * (xl[i] + xr[i])));
            bank_.process (drive, pickup);
            float y[2] {};
            toSides (y, [&] (size_t k) { return share_[k].next() * (pickup[k] + kHigh * high_[k].process (drive)); });
            outL[i] = kGain * (float) dull_[0].process (thinOut_[0].high (y[0]));
            outR[i] = kGain * (float) dull_[1].process (thinOut_[1].high (y[1]));
        }
        section_.out (outL, outR, n);
    }

private:
    static constexpr double kSwayMs = 0.3;
    static constexpr float kHigh = 0.063f, kGain = 2.04f; // the wave above the transition is 24 dB weaker
    static constexpr int kPause = 30;                    // grid steps between two designs, 10 ms
    void design() noexcept
    {
        due_ = 0;
        bank_.decay (time_, low_, treble_);
        for (size_t i = 0; i < 3; ++i) high_[i].set (kCoils[i], 0.5 * time_ * treble_);
        for (int b = 0; b < kBands; ++b) show (b, kBandHz[b] < kCoils[0].transition ? bank_.shown (0, kBandHz[b]) : 0.5 * time_ * treble_);
    }
    StudioSection section_;
    SpringBank bank_;
    std::array<HighPath, 3> high_;
    CoilDriver driver_;
    dsp::OnePole thinIn_;
    std::array<dsp::OnePole, 2> thinOut_;
    std::array<dsp::Biquad, 2> dull_;
    Turn turn_;
    Glide depth_;
    std::array<Glide, 3> share_;
    double time_ = 3.2, low_ = 1.0, treble_ = 0.5;
    int due_ = 0;
};

// --- Drip Tank ----------------------------------------------------------------------------------
// One to three springs and anything in between, a drive that runs into its limit, and
// a lift for the part of an attack that arrives last in every chirp.
class DripTank : public ReverbBlock
{
public:
    enum { dwellP, springsP, dripP, mixP, lowcutP, highcutP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr Coil kCoils[3] { { 0.0205, 3500.0 }, { 0.0267, 3900.0 }, { 0.0236, 3700.0 } }; // short and slack; the third one comes last

protected:
    void build() override
    {
        section_.prepare (fs_, 1.0);
        pan_.prepare (fs_, kCoils);
        for (auto& h : high_) h.prepare (fs_, 0.045);
        driver_.prepare(); driver_.set (kLimit, false);
        thin_.set (fs_, 100.0);
        for (auto& f : splash_) f.bandpass (fs_, 2750.0, 1.4);
        fast_ = (float) (1.0 - std::exp (-1.0 / (0.004 * fs_))); slow_ = (float) (1.0 - std::exp (-1.0 / (0.120 * fs_)));
        for (auto& g : share_) g.prepare (fs_, 20.0);
        dwell_.prepare (fs_, 20.0); drip_.prepare (fs_, 20.0);
    }
    void clear() noexcept override
    {
        section_.clear(); pan_.clear(); for (auto& h : high_) h.clear(); driver_.clear(); thin_.reset(); for (auto& f : splash_) f.reset();
        now_ = past_ = 0.0f;
    }
    void settings (bool now) noexcept override
    {
        section_.set (*this, { -1, lowcutP, highcutP }, now);
        mix (value (mixP), LineSection::gain (value (levelP)));
        const double count = value (springsP), second = std::clamp (count - 1.0, 0.0, 1.0), third = std::clamp (count - 2.0, 0.0, 1.0);
        share_[0].set (1.0); share_[1].set (std::sqrt (second)); share_[2].set (std::sqrt (third));
        dwell_.set (dsp::dbToGain (0.3 * value (dwellP))); drip_.set (0.01 * value (dripP));
        if (now) { for (auto& g : share_) g.snap(); dwell_.snap(); drip_.snap(); }
        trails (isOn (trailsP), kDecay * (1.0 + 0.004 * value (dwellP)) + 0.1);
        const double treble = 0.6 + 0.3 * 0.01 * value (dripP); // more drip rings on longer up there
        if (due_ == 0 && treble != treble_) due_ = 1;
        treble_ = treble;
        if (now) design();
    }
    void tick() noexcept override
    {
        section_.tick(); dwell_.tick(); drip_.tick();
        for (auto& g : share_) g.tick();
        if (due_ > 0 && ++due_ > kPause) design();
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            float pickup[HookedPan::kSprings] {};
            const auto x = (float) thin_.high (0.5 * (l[i] + r[i]));
            // An attack: the last milliseconds against the last tenth of a second.
            const float level = std::abs (x);
            now_ = settled (now_ + fast_ * (level - now_)); past_ = settled (past_ + slow_ * (level - past_));
            const float attack = std::clamp (0.5f * now_ / (past_ + 1.0e-5f) - 0.5f, 0.0f, 1.0f), d = drip_.next();
            const auto band = (float) splash_[1].process (splash_[0].process (x));
            const float drive = driver_.process (dwell_.next() * (x + d * (kSteady + (kSplash - kSteady) * attack) * band));
            pan_.process (drive, pickup);
            float y[2] {};
            toSides (y, [&] (size_t k) { return share_[k].next() * (pickup[k] + kHigh * high_[k].process (drive)); });
            outL[i] = kGain * y[0]; outR[i] = kGain * y[1];
        }
        section_.out (outL, outR, n);
    }

private:
    static constexpr double kDecay = 2.8, kLimit = 1.05;
    static constexpr float kSplash = 5.0f, kSteady = 1.5f, kHigh = 0.063f, kGain = 0.21f;
    static constexpr int kPause = 30;
    void design() noexcept
    {
        due_ = 0;
        pan_.decay (kDecay, treble_);
        for (size_t i = 0; i < 3; ++i) high_[i].set (kCoils[i], 0.5 * kDecay * treble_);
        for (int b = 0; b < kBands; ++b) show (b, kBandHz[b] < kCoils[0].transition ? pan_.shown (kBandHz[b]) : 0.5 * kDecay * treble_);
    }
    LineSection section_;
    HookedPan pan_;
    std::array<HighPath, 3> high_;
    CoilDriver driver_;
    dsp::OnePole thin_;
    std::array<dsp::Biquad, 2> splash_;
    std::array<Glide, 3> share_;
    Glide dwell_, drip_;
    double treble_ = 0.75;
    float fast_ = 0.1f, slow_ = 0.01f, now_ = 0.0f, past_ = 0.0f;
    int due_ = 0;
};

// --- Boxed Springs ---------------------------------------------------------------------------------
// Four springs hung in a box, two for each side, with full bass, a clean drive and an
// electric brake at the driven end that shortens all frequencies alike.
class BoxedSprings : public ReverbBlock
{
public:
    enum { decayP, predelayP, mixP, toneP, lowcutP, highcutP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr Coil kCoils[4] { { 0.024, 5200.0 }, { 0.031, 5600.0 }, { 0.038, 5000.0 }, { 0.046, 5400.0 } }; // left, right, left, right

protected:
    void build() override
    {
        section_.prepare (fs_); frame_.prepare (fs_, kCoils);
        for (size_t c = 0; c < 2; ++c)
        {
            driver_[c].prepare(); driver_[c].set (1.0, true);
            deep_[c].highpass (fs_, 38.0, 0.6); top_[c].lowpass (fs_, 5000.0, 0.70710678);
        }
    }
    void clear() noexcept override { section_.clear(); frame_.clear(); for (size_t c = 0; c < 2; ++c) { driver_[c].clear(); deep_[c].reset(); top_[c].reset(); } }
    void settings (bool now) noexcept override
    {
        section_.set (*this, { predelayP, lowcutP, highcutP }, now);
        mix (value (mixP), LineSection::gain (value (levelP)));
        trails (isOn (trailsP), value (decayP) * 1.05 + 0.001 * value (predelayP) + 0.1);
        const std::array<double, 2> want { value (decayP), std::min (0.98, trebleRatio (0.8, value (toneP))) };
        if (due_ == 0 && want != want_) due_ = 1;
        want_ = want;
        if (now) design();
    }
    void tick() noexcept override
    {
        section_.tick();
        if (due_ > 0 && ++due_ > kPause) design();
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid];
        section_.in (l, r, x[0], x[1], n);
        for (int i = 0; i < n; ++i)
        {
            float a, b;
            frame_.process (driver_[0].process (deep_[0].process (x[0][i])), driver_[1].process (deep_[1].process (x[1][i])), a, b);
            outL[i] = (float) top_[0].process (a); outR[i] = (float) top_[1].process (b);
        }
        section_.out (outL, outR, n);
    }

private:
    static constexpr double kGain = 0.345;
    static constexpr int kPause = 30;
    void design() noexcept
    {
        due_ = 0;
        frame_.decay (want_[0], want_[1]);
        for (int b = 0; b < kBands; ++b) show (b, frame_.shown (kBandHz[b]));
        trim (kGain * evened (want_[0], 3.0));
    }
    LineSection section_;
    SprungFrame frame_;
    std::array<CoilDriver, 2> driver_;
    std::array<dsp::Biquad, 2> deep_, top_;
    std::array<double, 2> want_ {};
    int due_ = 0;
};

// --- Loose Coil ----------------------------------------------------------------------------------------
// Length is the number of turns, Tension the transition frequency. More turns: a longer
// delay and the same colour. Tighter: a brighter chirp and, in the same proportion, a
// shorter delay. A spring rings for a number of trips, so a longer one rings longer.
// A change hangs in a new pair of springs; the old pair rings out while they start.
class LooseCoil : public ReverbBlock
{
public:
    enum { wetP, lengthP, tensionP, toneP, modulationP, dryP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr double kSecond = 0.81;              // turns of the second spring against the first

    static double turns (double knob) noexcept      { return 200.0 + 50.0 * knob; }
    static double transition (double knob) noexcept { return 2600.0 + 280.0 * knob; }

protected:
    void build() override
    {
        for (auto& p : pair_)
        {
            p.bank.prepare (fs_, kCoilConstant * turns (10.0) / transition (0.0) + 0.002);
            for (auto& h : p.high) h.prepare (fs_, kCoilConstant * turns (10.0) / transition (0.0));
            p.level.prepare (fs_, 20.0); p.feed.prepare (fs_, 20.0);
        }
        driver_.prepare(); driver_.set (0.5, false);
        thin_.set (fs_, 90.0); soft_.prepare (fs_);
        turn_.prepare (fs_); turn_.rate (0.37); depth_.prepare (fs_, 60.0);
    }
    void clear() noexcept override { for (auto& p : pair_) { p.bank.clear(); for (auto& h : p.high) h.clear(); } driver_.clear(); thin_.reset(); soft_.clear(); turn_.reset(); }
    void settings (bool now) noexcept override
    {
        levels (0.1 * value (dryP), 0.1 * value (wetP));
        soft_.set (1500.0 * std::pow (8000.0 / 1500.0, 0.1 * value (toneP)), true, now);
        depth_.set (0.1 * value (modulationP) * kSwayMs); if (now) depth_.snap();
        const double fc = transition (value (tensionP)), t = kCoilConstant * turns (value (lengthP)) / fc;
        want_ = { t, fc };
        trails (isOn (trailsP), kTrips * 2.0 * t + 0.1);
        if (now)
        {
            active_ = 0; hang (pair_[0]);
            pair_[0].level.snap (1.0); pair_[0].feed.snap (1.0); pair_[1].level.snap (0.0); pair_[1].feed.snap (0.0);
            waited_ = 0;
        }
    }
    void tick() noexcept override
    {
        soft_.tick(); turn_.tick(); depth_.tick();
        for (auto& p : pair_)
        {
            p.level.tick(); p.feed.tick();
            for (int i = 0; i < 2; ++i) p.bank.sway (i, depth_.end() * turn_.at (0.35 * i));
        }
        // The knobs have to rest for a moment, and the other pair has to be silent enough.
        const bool other = ! (pair_[active_].coil == want_);
        waited_ = other ? waited_ + 1 : 0;
        if (! other || waited_ < (int) (0.03 * fs_ / kGrid)) return;
        Pair& next = pair_[1 - active_];
        if (next.level.end() > 0.001f) { next.level.set (0.0); return; } // hurry the old pair out
        hang (next);
        next.level.snap (1.0); next.feed.snap (0.0); next.feed.set (1.0);
        pair_[active_].feed.set (0.0);
        active_ = 1 - active_; waited_ = 0;
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float drive = driver_.process (thin_.high (0.5 * (l[i] + r[i])));
            float left = 0.0f, right = 0.0f;                  // the second spring is turned round on the right
            for (auto& p : pair_)
            {
                const float in = p.feed.next(), out = p.level.next();
                if (out <= 0.0f && in <= 0.0f) continue;
                float pickup[2] {};
                p.bank.process (in * drive, pickup);
                const float a = pickup[0] + kHigh * p.high[0].process (in * drive), b = pickup[1] + kHigh * p.high[1].process (in * drive);
                left += out * (a + b); right += out * (a - b);
            }
            outL[i] = kGain * left; outR[i] = kGain * right;
        }
        soft_.process (outL, outR, n);
    }

private:
    static constexpr double kSwayMs = 0.6, kTrips = 42.0; // round trips for 60 dB
    static constexpr float kHigh = 0.063f, kGain = 1.04f;
    struct Pair { SlackPair bank; Coil coil; std::array<HighPath, 2> high; Glide level, feed; };

    void hang (Pair& p) noexcept
    {
        const Coil coils[2] { want_, { want_.seconds * kSecond, want_.transition } };
        p.coil = want_; p.bank.clear();
        p.bank.hang (coils, kTrips, 0.6, std::clamp ((5400.0 - want_.transition) / 2800.0, 0.0, 1.0));
        for (size_t i = 0; i < 2; ++i) { p.high[i].clear(); p.high[i].set (coils[i], 0.3 * kTrips * 2.0 * coils[i].seconds); }
        for (int b = 0; b < kBands; ++b) show (b, kBandHz[b] < want_.transition ? p.bank.shown (kBandHz[b]) : 0.3 * kTrips * 2.0 * want_.seconds);
    }
    std::array<Pair, 2> pair_;
    size_t active_ = 0;
    Coil want_;
    CoilDriver driver_;
    dsp::OnePole thin_;
    Cut soft_ { Cut::Kind::high };
    Turn turn_;
    Glide depth_;
    int waited_ = 0;
};
} // namespace

void addComboSpring (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.combo-spring"; i.name = "Combo Spring"; i.reference = "BOSS GT-1000 and GX-100 SPRING";
    i.note = "The original algorithm is closed. Follows its controls, ranges and description of an amplifier's spring tank. Delays and decay are those of a common long tank, the filters those of a common amplifier circuit; "
             "the transition frequencies are our choice. Below 5 Density fades out the second spring, above 5 it adds a third.";
    i.params = { knob::time (3.2f), effectLevel (30), tone(), density (5), preDelay (200, 0), modDepth (0), modRate() };
    studioRest (i.params);
    addBlock<ComboSpring> (r, i);
}
void addDripTank (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.drip-tank"; i.name = "Drip Tank"; i.reference = "Line 6 Helix Hot Springs";
    i.note = "The original algorithm is closed. Follows its controls and their descriptions, including a spring count between whole numbers. The pan is a short one of our own: every spring is two coils hooked together, and the hook sends a third of the wave back, so a second drip falls into the first.";
    i.params = { percent ("dwell", "Dwell", 45), linear ("springs", "Spring Count", Unit::none, 1, 3, 2), percent ("drip", "Drip", 50), knob::mix (30), outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<DripTank> (r, i);
}
void addBoxedSprings (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.boxed-springs"; i.name = "Boxed Springs"; i.reference = "Line 6 M9/M13 and Helix Legacy Spring";
    i.note = "The original algorithm is closed and its decay times are unpublished. Follows its controls and the description of a studio spring unit. Four springs hang in one frame that passes a part of each on to the others. Delays, transition frequencies and the frame are our own.";
    i.params = { decay (0.2f, 6, 3), predelay (20, 200, 20), knob::mix (30), toneKnob (5), outLowCut(), outHighCut(), levelDb(), knob::trails() };
    addBlock<BoxedSprings> (r, i);
}
void addLooseCoil (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.loose-coil"; i.name = "Loose Coil"; i.reference = "Darkglass Anagram Spring Reverb";
    i.note = "The original algorithm is closed; what its Length and Tension change is not published. Here Length is the number of turns and Tension the transition frequency of the coil, by the physics of a helical spring. A coil that swings wide knocks against its next turn and buzzes, the more the slacker it is. "
             "Trails is on here: without it the tail ends 10 ms after the input goes completely silent.";
    i.params = { ten ("wet", "Wet", 2.5f), ten ("length", "Length", 5), ten ("tension", "Tension", 8), ten ("tone", "Tone", 5), ten ("modulation", "Modulation", 0), ten ("dry", "Dry", 10), knob::trails() };
    addBlock<LooseCoil> (r, i);
}
} // namespace mr::reverb
