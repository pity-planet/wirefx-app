// One Knob: a small box with one dial and a switch. Three rooms that share nothing but the way in.
//   Spring   three springs in a frame, each a chain of all-passes that sends the low notes first; the frame passes
//            every bounce on to the other two, so the bounces soon stop to be counted
//   Hall     four all-passes, then two halves of a tank that feed each other
//   Flerb    the same tank, shorter, with a flanger behind it whose own feedback runs through the tank's output
#include "BoutiqueParts.h"
#include "IconCells.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

class OneKnob : public ReverbBlock
{
public:
    enum Param { mix, mode, decay, width, trails };
    enum Mode { spring, hall, flerb };
    using ReverbBlock::ReverbBlock;

protected:
    struct Half { Line moved, first, still, second; boutique::Mover place; float dull = 0.0f; };
    void build() override
    {
        boil_.prepare (fs_, { 4.77, 3.59, 12.73, 9.31 }); constexpr double ms[2][4] { { 22.6, 88.0, 60.5, 74.4 }, { 30.5, 84.4, 53.3, 63.4 } };
        for (int h = 0; h < 2; ++h)
        {
            auto& t = tank_[h]; for (int k = 0; k < 4; ++k) n_[h][k] = prime (0.001 * ms[h][k] * fs_);
            t.moved.prepare (n_[h][0] + 0.002 * fs_ + 8.0); t.first.prepare (n_[h][1] + 4.0); t.still.prepare (n_[h][2] + 4.0); t.second.prepare (n_[h][3] + 4.0);
        }
        for (int c = 0; c < 3; ++c) { coil_[c].prepare (fs_, 3700.0 + 550.0 * c, 40 + 7 * c, 0.58 + 0.025 * c); back_[c].prepare (0.062 * fs_); knot_[c].prepare (0.016 * fs_); bounce_[c] = prime ((c == 0 ? 0.0293 : c == 1 ? 0.0371 : 0.0437) * fs_); tie_[c] = prime ((c == 0 ? 0.0083 : c == 1 ? 0.0119 : 0.0101) * fs_); }
        for (auto& l : sweep_) l.prepare (0.012 * fs_); turn_.prepare (fs_); lfo_.prepare (fs_); change_.prepare (fs_); wide_.prepare (fs_, 25.0); hp_.set (fs_, 110.0); thin_.set (fs_, 190.0); top_.set (fs_, 6800.0);
        for (auto& f : edge_) f.lowpass (fs_, 4300.0, 0.6); for (auto& p : low_) p.set (fs_, 60.0);
        lossTank_ = (float) (1.0 - std::exp (-2.0 * kPi * 4200.0 / fs_)); lossCoil_ = (float) (1.0 - std::exp (-2.0 * kPi * 2600.0 / fs_));
    }
    void clear() noexcept override
    {
        boil_.clear(); for (int h = 0; h < 2; ++h) { auto& t = tank_[h]; t.moved.clear(); t.first.clear(); t.still.clear(); t.second.clear(); t.dull = 0.0f; sweep_[h].clear(); edge_[(size_t) h].reset(); wave_[h].jump (0.004 * fs_); t.place.jump (n_[h][0]); }
        for (int c = 0; c < 3; ++c) { coil_[c].clear(); back_[c].clear(); knot_[c].clear(); damp_[c] = 0.0f; low_[c].reset(); }
        turn_.reset(); lfo_.reset(); hp_.clear(); thin_.clear(); top_.clear();
    }
    void settings (bool now) noexcept override
    {
        change_.ask (choice (mode), now); const double a = 0.1 * value (mix); levels (std::min (1.0, 2.2 * (1.0 - a)), std::min (1.0, 1.25 * a * (0.4 + 0.6 * a) + 0.35 * a)); aim (now);
        reverb::ReverbBlock::trails (isOn (trails), seconds() * 1.2);
    }
    double seconds() const noexcept { constexpr double t[3] { 2.3, 3.4, 2.6 }; return t[change_.program()] * value (decay); }
    void aim (bool now) noexcept
    {
        const int m = change_.program(); const double t = seconds(); const auto pass = [this, t] (double samples) { return toGain (samples / fs_, t); };
        for (int h = 0; h < 2; ++h) { loop_[h] = (float) pass (n_[h][0] + n_[h][1] + n_[h][2] + n_[h][3]); }
        for (int c = 0; c < 3; ++c) ring_[c] = (float) pass (bounce_[c] + tie_[c] + 0.6 * coil_[c].delay());
        turn_.rate (0.9); lfo_.rate (0.23); wide_.set (0.01 * value (width)); if (now) wide_.snap();
        const double mid = m == spring ? 0.052 : 0.31; trim ((m == spring ? 3.6 : m == hall ? 1.55 : 1.35) * evened (mid, t) * std::pow (2.0, m == spring ? 0.0 : 0.3));
        for (int b = 0; b < kBands; ++b) { const double loop = m == spring ? (bounce_[1] + tie_[1] + 0.6 * coil_[1].delay()) / fs_ : (n_[0][0] + n_[0][1] + n_[0][2] + n_[0][3]) / fs_; show (b, decayOf (loop, m == spring ? ring_[1] * shelfed (0.40, lossCoil_, kBandHz[b], fs_) : loop_[0] * shelfed (0.30, lossTank_, kBandHz[b], fs_))); }
    }
    void tick() noexcept override
    {
        if (change_.tick()) { emptied(); clear(); aim (true); }
        turn_.tick(); lfo_.tick(); wide_.tick();
        for (int h = 0; h < 2; ++h) { tank_[h].place.aim (n_[h][0] + 0.00045 * fs_ * turn_.at (0.27 * h)); wave_[h].aim (fs_ * (0.0036 + 0.0029 * lfo_.at (0.09 * h))); }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const int m = change_.program();
        for (int i = 0; i < n; ++i)
        {
            const float side_ = wide_.next(), s = 0.5f * side_; float x = hp_.high (0, 0.5f * (l[i] + r[i])), a = 0.0f, b = 0.0f;
            if (m == spring)
            {
                x = (float) edge_[0].process (x);
                float v[3], y[3]; for (int c = 0; c < 3; ++c) { const float d = back_[c].at (bounce_[c]); damp_[c] = settled (damp_[c] + lossCoil_ * (d - damp_[c])); v[c] = ring_[c] * (0.40f * d + 0.60f * damp_[c]); }
                const float all = 0.6666667f * (v[0] + v[1] + v[2]); for (int c = 0; c < 3; ++c)
                {
                    const float u = coil_[c].run ((float) low_[c].high ((c == 1 ? -0.6f : 0.6f) * x + v[c] - all)), e = knot_[c].at (tie_[c]), w = u - 0.55f * e; knot_[c].write (w); y[c] = e + 0.55f * w; back_[c].write (y[c]); y[c] = 0.5f * (y[c] + u);
                }
                a = thin_.high (0, y[0] + 0.6f * y[2]); b = thin_.high (1, y[1] - 0.6f * y[2]);
                const float mid = 0.7f * (a + b), side = 0.7f * (a - b); a = (float) edge_[1].process (mid); b = side;
                outL[i] = a + s * b; outR[i] = a - s * b; continue;
            }
            x = boil_.process (x, 0.68f); float in[2];
            for (int h = 0; h < 2; ++h) { auto& t = tank_[h ^ 1]; in[h] = x + loop_[h] * t.second.at (n_[h ^ 1][3]); }
            for (int h = 0; h < 2; ++h)
            {
                auto& t = tank_[h]; const float d = t.moved.read (t.place.next()), v = in[h] + 0.68f * d; t.moved.write (v); float y = d - 0.68f * v;
                const float e = t.first.at (n_[h][1]); t.first.write (y); t.dull = settled (t.dull + lossTank_ * (e - t.dull)); y = 0.30f * e + 0.70f * t.dull;
                const float f = t.still.at (n_[h][2]), w = y - 0.5f * f; t.still.write (w); t.second.write (f + 0.5f * w);
            }
            const auto part = [this] (int h, int k, float share) { const auto& t = tank_[h]; const int at = (int) (share * n_[h][k]) + 1; return k == 1 ? t.first.at (at) : k == 2 ? t.still.at (at) : t.second.at (at); };
            a = part (1, 1, 0.06f) + part (1, 1, 0.67f) - part (1, 2, 0.43f) + part (1, 3, 0.55f) - part (0, 1, 0.45f) - part (0, 2, 0.10f) - part (0, 3, 0.29f);
            b = part (0, 1, 0.08f) + part (0, 1, 0.81f) - part (0, 2, 0.68f) + part (0, 3, 0.72f) - part (1, 1, 0.47f) - part (1, 2, 0.13f) - part (1, 3, 0.04f);
            a = 0.33f * top_.low (0, a); b = 0.33f * top_.low (1, b);
            if (m == flerb)
            {
                float* const side[2] { &a, &b };
                for (int h = 0; h < 2; ++h) { const float d = sweep_[h].read (wave_[h].next()), x2 = *side[h] + 0.62f * d; sweep_[h].write (tame (x2)); *side[h] = 0.62f * *side[h] + 0.85f * d; }
            }
            const float mid = 0.5f * (a + b), side = side_ * 0.5f * (a - b); outL[i] = mid + side; outR[i] = mid - side;
        }
        change_.process (outL, outR, n);
    }
    static float tame (float x) noexcept { return x / std::sqrt (1.0f + 0.3f * x * x); }

private:

    Chain<4> boil_;
    Half tank_[2];
    boutique::Chirp coil_[3];
    Line back_[3], knot_[3], sweep_[2];
    dsp::OnePole low_[3];
    boutique::Mover wave_[2];
    Turn turn_, lfo_;
    Change change_;
    Corner hp_, thin_, top_;
    std::array<dsp::Biquad, 2> edge_;
    int n_[2][4] {}, bounce_[3] {}, tie_[3] {};
    float loop_[2] {}, ring_[3] {}, damp_[3] {}, lossTank_ = 1.0f, lossCoil_ = 1.0f;
    Glide wide_;
};
} // namespace

void addOneKnob (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.one-knob"; i.name = "One Knob";
    i.reference = "Electro-Harmonix Holy Grail";
    i.note = "Spring, Hall and Flerb behind one dial, as on the pedal: up to the middle the reverb comes in, above it the dry sound goes. Nothing is published about the inside; springs, tank and flanger are our own. "
             "The original has one output. Decay, Width and Trails are added.";
    i.params = {
        icon::knob ("mix", "Reverb", 3.1f), choices ("mode", "Mode", { "Spring", "Hall", "Flerb" }, 0), linear ("decay", "Decay", Unit::ratio, 0.4f, 2.5f, 1.0f), icon::percent ("width", "Width", 45.0f), icon::tailSwitch(),
    };
    addBlock<OneKnob> (r, i);
}
} // namespace mr::reverb
