// Spiral Echo: an echo with a frequency shifter in its loop. Every repeat moves on by the same
// number of hertz, so harmonies come apart, climb or sink; a few hertz and a short time give a
// flanger that rises for ever.
//
//   per side: in + way back -> soft curve -> line -> cuts -> single-sideband shifter -> out and back
#include "../modulation/Movement.h"
#include "../reverb/StudioParts.h"

namespace mr::delay
{
namespace
{
using namespace reverb;
using namespace reverb::studio;

class SpiralEcho : public ReverbBlock
{
public:
    enum { mixP, shiftP, rangeP, delayP, feedbackP, sidesP, lowcutP, highcutP, driveP };
    using ReverbBlock::ReverbBlock;
    int numReadouts() const noexcept override { return 0; }
protected:
    void build() override
    {
        for (auto& s : side_) s.line.prepare (2.1 * fs_);
        low_.prepare (fs_); high_.prepare (fs_);
        for (Glide* g : { &back_, &drive_ }) g->prepare (fs_, 25.0);
        for (Glide& g : hertz_) g.prepare (fs_, 40.0);
        glide_ = 1.0 - std::exp (-kGrid / (0.09 * fs_));
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { s.line.reset(); s.pair.reset(); s.x = 1.0; s.y = 0.0; for (float& v : s.held) v = 0.0f; }
        low_.clear(); high_.clear(); at_ = 0;
    }
    void settings (bool now) noexcept override
    {
        static constexpr double kRange[3] { 1.0, 10.0, 100.0 };
        const double hz = value (shiftP) * kRange[choice (rangeP)];
        hertz_[0].set (hz); hertz_[1].set (choice (sidesP) == 0 ? hz : (choice (sidesP) == 1 ? -hz : 0.5 * hz));
        for (auto& s : side_) s.place.set (std::max (0.001 * value (delayP) * fs_ - kGrid, 5.0), now);
        back_.set (0.01 * value (feedbackP)); drive_.set (dsp::dbToGain (value (driveP)));
        if (now) for (Glide* g : { &back_, &drive_, &hertz_[0], &hertz_[1] }) g->snap();
        low_.set (value (lowcutP), ! atMin (lowcutP), now); high_.set (std::min (value (highcutP), 0.45 * fs_), ! atMax (highcutP), now);
        mix (value (mixP), 1.0);
        const double g = 0.01 * value (feedbackP);
        trails (true, g > 0.985 ? 60.0 : 0.1 + 0.001 * value (delayP) * (1.0 + 3.0 / std::max (0.0065, -std::log10 (std::max (g, 0.001)))));
    }
    void tick() noexcept override
    {
        low_.tick(); high_.tick(); back_.tick(); drive_.tick();
        for (size_t c = 0; c < 2; ++c)
        {
            Side& s = side_[c];
            hertz_[c].tick(); s.place.tick (glide_);
            const double w = 2.0 * kPi * hertz_[c].end() / fs_, k = 1.5 - 0.5 * (s.x * s.x + s.y * s.y);
            s.c = std::cos (w); s.d = std::sin (w); s.x *= k; s.y *= k;
        }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const float* const in[2] { l, r }; float* const out[2] { outL, outR };
        float g[kGrid], v[kGrid];
        for (int t = 0; t < n; ++t) { g[t] = back_.next(); v[t] = drive_.next(); }
        for (size_t c = 0; c < 2; ++c)
        {
            Side& s = side_[c];
            for (int t = 0; t < n; ++t)
            {
                const float x = in[c][t] + g[t] * s.held[(at_ + t) % kGrid];
                out[c][t] = s.line.read (s.place.next());
                s.line.write (2.0f * soften (0.5f * v[t] * x) / v[t]);
            }
        }
        low_.process (outL, outR, n); high_.process (outL, outR, n);
        for (size_t c = 0; c < 2; ++c)
        {
            Side& s = side_[c];
            for (int t = 0; t < n; ++t)
            {
                const auto p = s.pair.process (out[c][t]);
                const double x = s.c * s.x - s.d * s.y; s.y = s.d * s.x + s.c * s.y; s.x = x;
                out[c][t] = s.held[(at_ + t) % kGrid] = (float) (p.i * s.x - p.q * s.y);
            }
        }
        at_ = (at_ + n) % kGrid;
    }
private:
    struct Side { Line line; Place place; modulation::movement::Quadrature pair; double x = 1.0, y = 0.0, c = 1.0, d = 0.0; float held[kGrid] {}; };
    std::array<Side, 2> side_;
    std::array<Glide, 2> hertz_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
    Glide back_, drive_;
    double glide_ = 0.01;
    int at_ = 0;
};
} // namespace

void addStudioShiftEcho (Registry& r)
{
    addTo<SpiralEcho> (r, "Delay", { "delay.spiral-echo", "Spiral Echo", "", "Valhalla DSP FreqEcho",
        "An analog-style echo with a frequency shifter in its loop: each repeat drifts further away. Our own design after the published behaviour.",
        Method::behavioural,
        { percent ("mix", "Mix", 45.0f), linear ("shift", "Shift", Unit::hertz, -10.0f, 10.0f, 2.2f), choices ("range", "Range", { "x1", "x10", "x100" }, 0),
          logParam ("delay", "Delay", Unit::milliseconds, 1.0f, 2000.0f, 340.0f, true), percent ("feedback", "Feedback", 66.0f, 0.0f, 108.0f), choices ("sides", "Right Side", { "Same", "Opposite", "Half" }, 1),
          lowCutParam (120.0f), highCutParam (5200.0f), linear ("drive", "Drive", Unit::decibel, 0.0f, 24.0f, 6.0f) } });
}
} // namespace mr::delay
