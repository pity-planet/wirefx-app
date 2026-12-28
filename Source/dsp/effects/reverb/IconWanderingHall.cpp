// Wandering Hall: the large studio hall of 1986. How the sound comes up is a thing of its own here: Shape and Spread
// lay twelve arrivals over the first moment, from an explosion to a long rise. Behind them sixteen lines, each with
// an all-pass whose length strolls about on its own, never twice the same way, so no tone of the hall stands still.
//   in > pre-delay > twelve arrivals per side > 16 x [ line, losses, wandering all-pass ] around four groups > two sums per side > low-pass
#include "IconCells.h"
#include "Networks.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

class WanderingHall : public ReverbBlock
{
public:
    enum Param { rtmid, shape, spread, size, cutoff, predelay, bass, crossover, hfcut, diffusion, optimize, spin, wander, mix, level, trails };
    static constexpr int N = 16, kArrivals = 12;
    using ReverbBlock::ReverbBlock;

protected:
    // Milliseconds at a size of 38 m. No two share a factor worth hearing.
    static constexpr double kLine[N] { 41.3, 47.9, 53.1, 58.7, 63.3, 69.1, 74.9, 80.3, 44.1, 50.7, 55.9, 61.1, 66.7, 72.3, 77.9, 83.7 };
    static constexpr double kPass[N] { 13.7, 9.1, 17.9, 11.3, 15.1, 8.3, 19.3, 12.1, 10.7, 16.3, 7.9, 18.1, 14.3, 9.7, 12.9, 17.3 };
    void build() override
    {
        line_.prepare (0.001 * 84.0 * kMost * fs_); pass_.line.prepare (0.001 * 20.0 * kMost * fs_ + 0.03 * fs_);
        for (auto& w : wait_) w.prepare (1.10 * fs_); for (int c = 0; c < 2; ++c) soft_[c].prepare (fs_, c == 0 ? std::array<double, 4> { 3.1, 5.3, 8.7, 13.3 } : std::array<double, 4> { 3.7, 4.9, 9.5, 12.1 });
        stroll_.prepare (fs_, 0x6A09E667u); top_.prepare (fs_);
    }
    static constexpr double kMost = 2.3;
    void clear() noexcept override { line_.clear(); pass_.clear(); loss_.clear(); for (auto& w : wait_) w.clear(); for (auto& s : soft_) s.clear(); top_.clear(); stroll_.reset(); level_ = 0.0; held_ = 1.0; }
    void settings (bool now) noexcept override
    {
        const double metres = value (size), k = std::pow (metres / 38.0, 0.72), t = value (rtmid);
        for (int i = 0; i < N; ++i) { line_.length (i, prime (0.001 * kLine[i] * k * fs_)); pass_.line.length (i, prime (0.001 * kPass[i] * k * fs_)); }
        reach_ = 0.001 * value (wander) * 0.12 * fs_ * std::min (1.0, k); stroll_.pace (2.2 * std::pow (0.045, 0.01 * value (spin)));
        loss_.corners (fs_, value (crossover), value (hfcut)); double mean = 0.0; for (int i = 0; i < N; ++i) { const double len = line_.goal (i) + 1.12 * pass_.line.goal (i); mean += len / N; loss_.set (i, len, t, value (bass), 0.14); }
        g_ = 0.30 + 0.0040 * value (diffusion); soften_ = 0.0072 * value (diffusion);
        if (now) { line_.jump(); pass_.line.jump(); loss_.jump(); g_.jump(); soften_.jump(); } top_.set (value (cutoff), now); optimum_ = value (optimize) / 9.0;
        // The arrivals. Shape 0: all at once. A quarter: a hold. Half: a second sound at the end of Spread. Up: the end is the loudest.
        const double s = value (shape) / 255.0, reach = 0.001 * value (predelay) * fs_, span = value (spread) / 255.0 * 0.30 * std::sqrt (k) * fs_; double power = 0.0;
        for (int a = 0; a < kArrivals; ++a)
        {
            const double x = (double) a / (kArrivals - 1), early = std::exp (-x * (s < 0.03 ? 90.0 : 0.55 / (s + 0.04))), late = std::pow (x, 3.0) * std::max (0.0, 2.2 * (s - 0.25)), h = early * (1.0 - 0.75 * std::max (0.0, 2.0 * s - 1.0)) + late;
            for (int c = 0; c < 2; ++c) { const double jitter = 1.0 + 0.16 * std::sin (5.1 * a + 2.3 * c); place_[c][a] = std::clamp ((int) (reach + span * std::pow (x, 1.25) * jitter) + 1, 1, wait_[c].room()); }
            height_[a] = (float) h; power += h * h;
        }
        for (float& h : height_) h *= (float) (1.0 / std::sqrt (power));
        reverb::ReverbBlock::mix (value (mix), dsp::dbToGain (value (level))); trim (2.9 * evened (mean / fs_, t)); reverb::ReverbBlock::trails (isOn (trails), 1.1 * t * std::max (1.0, value (bass)));
        for (int b = 0; b < kBands; ++b) show (b, loss_.decay (0, line_.goal (0) + 1.12 * pass_.line.goal (0), kBandHz[b]));
    }
    void tick() noexcept override
    {
        loss_.tick(); g_.tick(); soften_.tick(); stroll_.tick(); top_.tick(); for (int i = 0; i < N; ++i) pass_.line.sway (i, reach_ * stroll_.at (i)); line_.tick(); pass_.line.tick();
        // Decay optimisation: when the level falls the tail gets shorter in its loud part and is left alone at its end.
        const double want = 1.0 - 0.10 * optimum_ * std::clamp ((dsp::gainToDb (level_) + 46.0) / 30.0, 0.0, 1.0); held_ += 0.01 * (want - held_);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const float hold = (float) held_, g = g_;
        for (int i = 0; i < n; ++i)
        {
            wait_[0].write (l[i]); wait_[1].write (r[i]); alignas (32) float v[N], in[N] {};
            float side[2][4] {}; for (int a = 0; a < kArrivals; ++a) for (int c = 0; c < 2; ++c) side[c][a & 3] += height_[a] * wait_[c].at (place_[c][a]);
            for (int c = 0; c < 2; ++c)
            {
                // Four streams per side, so that arrivals do not meet in the same lines.
                const float whole = side[c][0] + side[c][1] + side[c][2] + side[c][3], blur = soft_[c].process (whole, soften_) - whole;
                for (int k = 0; k < 8; ++k) in[c * 8 + k] = ((k * 5 & 3) == 0 ? -0.36f : 0.36f) * (side[c][k & 3] * 1.6f + 0.5f * blur + 0.25f * whole);
            }
            line_.read (v); loss_.process (v); pass_.process (v, g);
            const float a = v[0] - v[2] + v[5] - v[7] + v[9] + v[11] - v[12] - v[14], b = v[1] - v[3] + v[4] - v[6] - v[8] - v[10] + v[13] + v[15];
            level_ = std::max (level_ * 0.99992, 0.36 * std::abs ((double) a + b)); GroupedMix() (v);
            // The groups pass on to the next one, so every sound goes round all of them.
            alignas (32) float w[N]; for (int k = 0; k < N; ++k) w[k] = hold * v[(k + 5) & 15] + in[k];
            line_.write (w); outL[i] = top_.low (0, 0.36f * a); outR[i] = top_.low (1, 0.36f * b);
        }
    }

private:
    Bank<N> line_;
    Passes<N> pass_;
    Losses<N> loss_;
    Line wait_[2];
    Chain<4> soft_[2];
    Drift<N> stroll_;
    SoftPole top_;
    int place_[2][kArrivals] {}; float height_[kArrivals] {}; Ease g_ { 0.5 }, soften_ { 0.5 };
    double reach_ = 0.0, level_ = 0.0, held_ = 1.0, optimum_ = 0.0;
};
} // namespace

void addWanderingHall (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.wandering-hall"; i.name = "Wandering Hall";
    i.reference = "Lexicon 480L, Random Hall";
    i.note = "The parameters of the Random Hall with their meaning from the manual: Shape and Spread as the envelope of the first moment, size in metres, decay with bass multiply, crossover and high cut, Spin and Wander as pace and reach of the random movement, decay optimization. "
             "The algorithm is not published; twelve arrivals and sixteen lines are our own, and so are the times behind the scales of Spread, Spin and Wander. The pre-echoes are left out. Mix goes as on our other reverbs; Level and Trails are added.";
    i.params = {
        logParam ("rtmid", "Reverb Time Mid", Unit::seconds, 0.2f, 60.0f, 2.2f), linear ("shape", "Shape", Unit::none, 0.0f, 255.0f, 92.0f), linear ("spread", "Spread", Unit::none, 0.0f, 255.0f, 110.0f), logParam ("size", "Size m", Unit::none, 4.0f, 90.0f, 37.0f),
        logParam ("cutoff", "HF Cutoff", Unit::hertz, 500.0f, 19000.0f, 7000.0f), linear ("predelay", "Pre-Delay", Unit::milliseconds, 0.0f, 500.0f, 20.0f), logParam ("bass", "Bass Multiply", Unit::ratio, 0.2f, 4.0f, 1.2f), logParam ("crossover", "Crossover", Unit::hertz, 60.0f, 15000.0f, 520.0f),
        logParam ("hfcut", "RT HF Cut", Unit::hertz, 500.0f, 19000.0f, 4600.0f), linear ("diffusion", "Diffusion", Unit::none, 0.0f, 99.0f, 75.0f), linear ("optimize", "Decay Optimization", Unit::none, 0.0f, 9.0f, 5.0f), icon::percent ("spin", "Spin", 45.0f), icon::percent ("wander", "Wander", 45.0f),
        icon::percent ("mix", "Mix", 31.0f), icon::outLevel(), icon::tailSwitch(),
    };
    addBlock<WanderingHall> (r, i);
}
} // namespace mr::reverb
