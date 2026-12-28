// Eleven Moons: flanging, doubling and detuning from one line per side and up to four reading
// places on it. What makes the eleven different is the law by which the places move and are heard:
//
//   around a still place (through zero), in endless overlapping ramps (rising, falling, both),
//   in steady ramps (detuning), wandering at random (doubling), or in a circle (ensemble)
//
//   per side: in + way back -> [ four all-passes, for the liquid kinds ] -> line -> places -> out
#include "../reverb/StudioParts.h"

namespace mr::modulation
{
namespace
{
using namespace reverb;
using namespace reverb::studio;

enum Law { around, ramps, detune, wander, circle };
struct Moon
{
    const char* name; Law law;
    double nearMs, farMs;                                   // Manual at its ends
    double reachMs;                                         // Depth at the top
    double left, right;                                     // direction or phase of the sides
    float still, sign;                                      // of the place that does not move; of the way back
    float smear;                                            // gain of the all-passes
    double speed;
};
constexpr Moon kMoons[]
{
    { "Zero Crossing", around, 1.5, 9.0,  1.0, 0.00, 0.25,  1.0f,  1.0f, 0.00f, 1.0 },   // reach against Manual
    { "Zero Negative", around, 1.5, 9.0,  1.0, 0.00, 0.50, -1.0f, -1.0f, 0.00f, 1.0 },
    { "Rising",        ramps,  0.4, 6.0,  9.0, -1.0, -1.0,  0.8f,  1.0f, 0.00f, 1.0 },
    { "Falling",       ramps,  0.4, 6.0,  9.0, 1.0, 1.0,    0.8f,  1.0f, 0.00f, 1.0 },
    { "Rise and Fall", ramps,  0.4, 6.0,  9.0, -1.0, 1.0,   0.8f,  1.0f, 0.00f, 1.0 },
    { "Detune",        detune, 6.0, 40.0, 0.0, 1.0, -1.0,   0.0f,  1.0f, 0.00f, 1.0 },
    { "Double",        wander, 14.0, 60.0, 3.5, 1.0, -1.0,  0.0f,  1.0f, 0.00f, 1.0 },
    { "Four Voices",   wander, 9.0, 45.0, 5.0, 1.0, -1.0,   0.0f,  1.0f, 0.30f, 1.4 },
    { "Ensemble",      circle, 4.0, 22.0, 4.5, 0.0, 0.17,   0.0f, -1.0f, 0.00f, 1.0 },
    { "Liquid",        around, 2.0, 12.0, 1.0, 0.00, 0.33,  1.0f,  1.0f, 0.62f, 0.7 },
    { "Deep Orbit",    circle, 30.0, 160.0, 7.0, 0.0, 0.25, 0.0f,  1.0f, 0.70f, 0.6 }
};

class ElevenMoons : public ReverbBlock
{
public:
    enum { modeP, rateP, depthP, feedbackP, manualP, mixP };
    using ReverbBlock::ReverbBlock;
    int numReadouts() const noexcept override { return 0; }
protected:
    void build() override
    {
        for (auto& s : side_)
        {
            s.line.prepare (0.26 * fs_);
            static constexpr double kSmear[4] { 0.0023, 0.0041, 0.0067, 0.0103 };
            for (size_t k = 0; k < 4; ++k) { s.smear[k].line.prepare (0.012 * fs_); s.smear[k].delay = (int) (kSmear[k] * fs_ * (&s == &side_[0] ? 1.0 : 1.07)); }
        }
        for (Glide* g : { &back_, &depth_, &manual_ }) g->prepare (fs_, 40.0);
        wander_.prepare (fs_, 0x4C19u); scene_.prepare (fs_);
    }
    void clear() noexcept override
    {
        forget(); wander_.reset(); scene_.rest(); phase_ = 0.0;
        moon_ = choice (modeP);
    }
    void settings (bool now) noexcept override
    {
        if (now) moon_ = choice (modeP); else if (choice (modeP) != moon_) scene_.ask();
        back_.set (0.0094 * value (feedbackP)); depth_.set (0.01 * value (depthP)); manual_.set (0.01 * value (manualP));
        if (now) { for (Glide* g : { &back_, &depth_, &manual_ }) g->snap(); move (true); }
        mix (value (mixP), 1.0);
        trails (true, 0.3 + 6.0 * std::pow (0.01 * std::abs (value (feedbackP)), 6.0));
    }
    void tick() noexcept override
    {
        if (scene_.due()) { moon_ = choice (modeP); forget(); move (true); }
        for (Glide* g : { &back_, &depth_, &manual_ }) g->tick();
        const double hz = value (rateP) * kMoons[moon_].speed;
        phase_ += hz * kGrid / fs_; if (phase_ >= 64.0) phase_ -= 64.0;
        wander_.pace (0.5 / std::max (0.02, hz)); wander_.tick();
        move (false);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const Moon& m = kMoons[moon_];
        const float* const in[2] { l, r }; float* const out[2] { outL, outR };
        float g[kGrid], gate[kGrid], come[kGrid];
        for (int t = 0; t < n; ++t) { g[t] = m.sign * back_.next(); gate[t] = scene_.next(); come[t] = scene_.enter(); }
        for (size_t c = 0; c < 2; ++c)
        {
            Side& s = side_[c];
            for (int t = 0; t < n; ++t)
            {
                float y = 0.0f;
                for (auto& p : s.places) { const float w = p.heard + p.rise * (float) (phaseInGrid_ + t); y += w * s.line.read (p.at.now); p.at.now += p.at.step; }
                float x = come[t] * in[c][t] + 1.6f * soften (0.625f * g[t] * (y - s.block)) ;
                s.block += 0.0008f * (y - s.block);          // no constant part goes round
                if (m.smear > 0.0f) for (auto& a : s.smear) x = a.process (x, m.smear);
                if (m.still != 0.0f) y = 0.7071f * (y + m.still * s.line.read (s.still.now)); 
                s.still.now += s.still.step;
                s.line.write (x);
                out[c][t] = gate[t] * y;
            }
        }
        phaseInGrid_ = (phaseInGrid_ + n) % kGrid;
    }
private:
    struct Tap { Place at; float heard = 0.0f, rise = 0.0f, end = 0.0f; };
    struct Side { Line line; std::array<Still, 4> smear; std::array<Tap, 4> places; Place still; float block = 0.0f; };

    void forget() noexcept { for (auto& s : side_) { s.line.reset(); s.block = 0.0f; for (auto& a : s.smear) a.reset(); } }
    static double turn (double p) noexcept { return p - std::floor (p); }
    void move (bool now) noexcept
    {
        const Moon& m = kMoons[moon_];
        const double base = m.nearMs * std::pow (m.farMs / m.nearMs, manual_.end()), depth = depth_.end(), ms = 0.001 * fs_;
        phaseInGrid_ = 0;
        for (size_t c = 0; c < 2; ++c)
        {
            Side& s = side_[c];
            const double way = c == 0 ? m.left : m.right;
            for (size_t k = 0; k < 4; ++k)
            {
                Tap& p = s.places[k];
                double at = base, w = 0.0;
                bool jumped = false;
                switch (m.law)
                {
                    case around:                             // one place swings through the still one
                        w = k == 0 ? 1.0 : 0.0; at = base * (1.0 + 0.97 * depth * std::sin (2.0 * kPi * (phase_ + way))); break;
                    case ramps:                              // four sweeps a quarter apart, each silent at its ends
                    {
                        const double x = turn (0.25 * (double) k + (way > 0.0 ? 0.25 : -0.25) * phase_ + (c == 1 ? 0.125 : 0.0));
                        w = 1.2 * std::sin (kPi * x) * std::sin (kPi * x); at = base * std::pow (1.0 + m.reachMs * depth, x); jumped = w < 0.002; break;
                    }
                    case detune:                             // steady ramps: up to 50 cents, up on one side, down on the other
                    {
                        const double cents = 50.0 * depth * depth, window = 45.0, x = turn (0.25 * (double) k + way * phase0 (cents, window));
                        w = k % 2 == 0 ? std::sin (kPi * x) * std::sin (kPi * x) : 0.0; at = base + window * x; jumped = w < 0.002; break;
                    }
                    case wander: w = k < (moon_ == 7 ? 4u : 2u) ? (moon_ == 7 ? 0.55 : 0.72) : 0.0; at = base * (1.0 + 0.37 * (double) k + (c == 1 ? 0.13 : 0.0)) + m.reachMs * depth * (1.0 + wander_.at ((int) (4 * c + k))); break;
                    case circle: w = k < 3 ? 0.6 : 0.0; at = base * (1.0 + 0.21 * (double) k) + m.reachMs * depth * (1.05 + 0.8 * std::sin (2.0 * kPi * (phase_ + way + (double) k / 3.0)) + 0.2 * std::sin (2.0 * kPi * (6.7 * phase_ + (double) k / 3.0))); break;
                }
                const double samples = std::clamp (at * ms + 5.0, 5.0, 0.25 * fs_);
                if (now || (jumped && std::abs (samples - p.at.now) > 0.002 * fs_)) { p.at.now = samples; p.at.step = 0.0; }
                else p.at.step = (samples - p.at.now) / kGrid;
                p.heard = now ? (float) w : p.end; p.end = (float) w; p.rise = (p.end - p.heard) / kGrid;
            }
            const double still = m.law == ramps ? 5.0 : base * ms + 5.0;
            if (now) { s.still.now = still; s.still.step = 0.0; } else s.still.step = (still - s.still.now) / kGrid;
        }
    }
    // Ramps for a detuning by `cents`: how often a window of `ms` passes, counted by the rate-free clock.
    double phase0 (double cents, double window) noexcept
    {
        if (++calls_ % 8 == 1) clock_ = turn (clock_ + kGrid / fs_ * (std::exp2 (cents / 1200.0) - 1.0) / (0.001 * window));
        return clock_;
    }
    std::array<Side, 2> side_;
    Glide back_, depth_, manual_;
    Drift<8> wander_;
    Scene scene_;
    double phase_ = 0.0, clock_ = 0.0;
    unsigned calls_ = 0;
    int moon_ = 0, phaseInGrid_ = 0;
};
} // namespace

void addStudioFlanges (Registry& r)
{
    std::vector<std::string> names;
    for (const auto& m : kMoons) names.push_back (m.name);
    addTo<ElevenMoons> (r, "Modulation", { "modulation.eleven-moons", "Eleven Moons", "", "Valhalla DSP Space Modulator",
        "Eleven laws of motion for the reading places of one line: flanging through zero, endless ramps, detuning, doubling and deeper orbits. Our own design after the published behaviour.",
        Method::behavioural,
        { choices ("mode", "Mode", names, 0), logParam ("rate", "Rate", Unit::hertz, 0.01f, 10.0f, 0.16f, true), percent ("depth", "Depth", 75.0f), percent ("feedback", "Feedback", 45.0f, -100.0f, 100.0f),
          percent ("manual", "Manual", 45.0f), percent ("mix", "Mix", 100.0f) } });
}
} // namespace mr::modulation
