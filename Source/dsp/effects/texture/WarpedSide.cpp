// A clean analog delay line in a noise-reducing pair: compressed by its own output on the way in,
// expanded by the same law on the way out. The clock follows the height of a warped record under the
// arm: one bump per turn, and Warp decides where in the turn its top lies.
#include "Parts.h"

namespace mr::texture
{
namespace
{
class WarpedSide : public EchoBlock
{
public:
    enum Param { tone, lag, mix, rpm, depth, warp, level, spread, second, note };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return 0.1; }

private:
    struct Side
    {
        dsp::DelayLine line;
        dsp::Biquad in, out, out2;
        dsp::OnePole split;
        double squeeze = 0.05, expand = 0.05;   // the two averages of the pair
        dsp::Noise noise;
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& s : side_) { s.line.prepare ((int) (0.06 * fs)); s.in.lowpass (fs, 11500.0, 0.7071); s.out.lowpass (fs, 11500.0, 0.5412); s.out2.lowpass (fs, 11500.0, 1.3066); s.split.set (fs, 1400.0); }
        for (auto* g : { &dry_, &wet_, &out_, &dark_, &bright_, &depth_, &warp_, &spread_, &second_ }) g->prepare (fs, 25.0);
        lag_.prepare (fs, 90.0); rate_.prepare (fs, 90.0); average_ = pole (16.0, fs); ease_ = pole (60.0, fs);
    }
    void clear() noexcept override
    {
        uint32_t seed = 0x9FB21C65u;
        for (auto& s : side_) { s.line.reset(); s.in.reset(); s.out.reset(); s.out2.reset(); s.split.reset(); s.squeeze = s.expand = 0.05; s.noise = dsp::Noise (seed); seed ^= 0x5A5A17u; }
        angle_ = 0.0; late_ = {};
    }
    void update (bool now) noexcept override
    {
        const double m = share (mix), t = 0.02 * value (tone) - 1.0; // -1 dark .. 1 bright
        dry_.to (std::cos (0.5 * kPi * m), now); wet_.to (std::sin (0.5 * kPi * m), now); out_.to (dsp::dbToGain (value (level)), now);
        dark_.to (dsp::dbToGain (t > 0.0 ? -4.0 * t : 0.0), now); bright_.to (dsp::dbToGain (t > 0.0 ? 6.0 * t : 22.0 * t), now);
        lag_.to (0.001 * value (lag), now);
        rate_.to (noteHz (choice (note), value (rpm) / 60.0, bpm(), 0.08, 10.0), now);
        depth_.to (0.075 * std::pow (share (depth), 1.3), now); warp_.to (0.07 + 0.86 * share (warp), now);
        spread_.to (0.35 * share (spread), now); second_.to (share (second), now);
    }
    // Height at an angle: up to the top at `top`, down again, no corner anywhere.
    static double height (double angle, double top) noexcept
    {
        const double a = wrap (angle);
        return a < top ? 0.5 - 0.5 * std::cos (kPi * a / top) : 0.5 + 0.5 * std::cos (kPi * (a - top) / (1.0 - top));
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            for (auto* g : { &dry_, &wet_, &out_, &dark_, &bright_, &depth_, &warp_, &spread_, &second_, &lag_, &rate_ }) g->next();
            const double hz = rate_.value(), top = warp_.value();
            angle_ = wrap (angle_ + hz / fs);
            const double travel = std::min (0.011, depth_.value() / (kPi * hz));
            const std::array<float*, 2> io { l + i, r + i };
            for (size_t s = 0; s < 2; ++s)
            {
                auto& c = side_[s];
                const double angle = angle_ + (s == 0 ? 0.0 : spread_.value()), bump = second_.value();
                const double rise = (height (angle, top) + 0.45 * bump * height (3.0 * angle + 0.2, 0.5)) / (1.0 + 0.45 * bump);
                late_[s] += ease_ * (lag_.value() + travel * rise - late_[s]);
                const double x = *io[s];
                // Two to one in decibels, around -14 dBFS.
                const double packed = c.in.process (x) * 0.2 / std::max (c.squeeze, 0.03);
                c.squeeze += average_ * (std::abs (packed) - c.squeeze);
                c.line.push (1.6 * soft (packed / 1.6) + 0.0004 * c.noise.next());
                const double heard = c.out2.process (c.out.process (c.line.read (1.0 + fs * late_[s])));
                c.expand += average_ * (std::abs (heard) - c.expand);
                const double y = heard * c.expand / 0.2, low = c.split.low (y);
                *io[s] = (float) (out_.value() * (dry_.value() * x + kMake * wet_.value() * (dark_.value() * low + bright_.value() * (y - low))));
            }
        }
    }

    static constexpr double kMake = 1.0;
    std::array<Side, 2> side_;
    Glide dry_, wet_, out_, dark_, bright_, depth_, warp_, spread_, second_, lag_, rate_;
    std::array<double, 2> late_ {};
    double angle_ = 0, average_ = 0, ease_ = 0;
};
} // namespace

void addWarpedSide (Registry& r)
{
    EffectInfo i;
    i.id = "texture.warped-side"; i.name = "Warped Side"; i.reference = "Chase Bliss Warped Vinyl HiFi";
    i.note = "Vibrato and chorus of a warped record through a clean, companded analog delay. Our own design after the published controls.";
    i.params = { percentParam ("tone", "Tone", 50.0), timeParam ("lag", "Lag", 1.0, 30.0, 5.0), percentParam ("mix", "Mix", 68.0), { "rpm", "RPM", Unit::none, 5.0f, 600.0f, 45.0f, 0.4f, {}, true }, percentParam ("depth", "Depth", 65.0),
        percentParam ("warp", "Warp", 80.0), decibelParam ("level", "Level", -24.0, 12.0, 0.0), percentParam ("spread", "Spread", 60.0), percentParam ("ripple", "Ripple", 20.0), noteParam() };
    i.params[1].tempoSync = false;
    addBlock<WarpedSide> (r, i);
}
} // namespace mr::texture
