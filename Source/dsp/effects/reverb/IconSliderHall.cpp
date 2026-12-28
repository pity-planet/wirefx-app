// Slider Hall: the hall of 1978, a desk of sliders in front of a machine that counts at half of today's rate. Its two
// halves hand each other everything they hold; bass and middle have decays of their own in every half.
//   in > slow clock, coarse converter > pre-delay > five all-passes per side
//      > left:  all-pass that moves > delay > split decay > two all-passes > delay > right half
//      > right: the same with other lengths > left half
//      > taps near the way in and far behind it, Depth walks from the first to the last
#include "IconCells.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

struct Program { const char* name; double size, spread, build, move, colour; };   // against the large hall; share of the all-passes; how much the places move; corner of the way in, Hz
constexpr Program kPrograms[8]
{
    { "Small Concert Hall B", 0.72, 1.00, 0.90, 1.0, 6200.0 }, { "Vocal Plate", 0.58, 0.80, 1.20, 0.7, 8000.0 }, { "Large Concert Hall B", 1.15, 1.10, 0.85, 1.2, 5400.0 }, { "Acoustic Chamber", 0.64, 0.92, 1.05, 0.5, 6600.0 },
    { "Percussion Plate A", 0.52, 0.72, 1.28, 0.4, 8300.0 }, { "Small Concert Hall A", 0.80, 1.18, 0.70, 1.1, 5600.0 }, { "Room A", 0.48, 0.86, 1.10, 0.3, 6800.0 }, { "Constant Density Plate A", 0.60, 0.75, 1.32, 0.8, 8200.0 },
};

class SliderHall : public ReverbBlock
{
public:
    enum Param { program, bass, mid, crossover, treble, depth, predelay, diffusion, enhance, mix, converter, level, trails };
    using ReverbBlock::ReverbBlock;

protected:
    static constexpr double kMs[2][5] { { 24.9, 83.7, 61.3, 97.9, 37.1 }, { 31.3, 74.9, 53.3, 107.1, 43.7 } };
    static constexpr int kTaps = 7;
    void build() override
    {
        clock_.prepare (fs_, 21000.0, 8600.0); const double fs = clock_.rate();
        for (int c = 0; c < 2; ++c)
        {
            in_[c].prepare (fs, c == 0 ? std::array<double, 5> { 2.9, 5.3, 9.7, 17.1, 27.3 } : std::array<double, 5> { 3.3, 6.1, 11.3, 15.7, 29.9 }, 1.3); early_[c].prepare (0.30 * fs);
            for (int k = 0; k < 5; ++k) part_[c][k].prepare (0.001 * kMs[c][k] * 1.45 * fs + 0.004 * fs + 8.0);
        }
        drift_.prepare (fs_, 0x1F83D9ABu); drift_.pace (0.55); change_.prepare (fs_); loss_.clear();
    }
    void clear() noexcept override { clock_.clear(); for (int c = 0; c < 2; ++c) { in_[c].clear(); early_[c].clear(); tone_[c].reset(); for (auto& p : part_[c]) p.clear(); } loss_.clear(); drift_.reset(); }
    void settings (bool now) noexcept override
    {
        change_.ask (choice (program), now); reverb::ReverbBlock::mix (value (mix), dsp::dbToGain (value (level))); aim (now); reverb::ReverbBlock::trails (isOn (trails), 1.1 * std::max (value (bass), value (mid)));
    }
    void aim (bool now) noexcept
    {
        const auto& p = kPrograms[change_.program()]; const double fs = clock_.rate(), t = value (mid); double all = 0.0;
        for (int c = 0; c < 2; ++c)
        {
            in_[c].scale (0.6 + 0.6 * p.size); tone_[c].set (fs, std::min (p.colour, 0.42 * fs)); double sum = 0.0;
            for (int k = 0; k < 5; ++k) { n_[c][k] = prime (0.001 * kMs[c][k] * p.size * (k % 2 == 0 ? p.spread : 1.0) * fs); sum += n_[c][k] * (k % 2 == 0 ? 1.12 : 1.0); }
            half_[c] = sum; all += sum;
        }
        loss_.corners (fs, value (crossover), value (treble)); for (int c = 0; c < 2; ++c) loss_.set (c, half_[c], t, value (bass) / t, 0.16); if (now) loss_.jump();
        g_ = (float) std::clamp (value (diffusion) / 63.0 * 0.60 * p.build + 0.10, 0.0, 0.74); in2_ = (float) (0.52 + 0.10 * p.build); swing_ = isOn (enhance) ? 0.0011 * p.move * fs : 0.0; wait_ = 1 + (int) (0.001 * value (predelay) * fs);
        const double d = 0.01 * value (depth); nearTo_ = (float) (1.0 - 0.9 * d); farTo_ = (float) (0.25 + 0.95 * d); if (now) { g_.jump(); near_ = nearTo_; far_ = farTo_; }
        trim (1.45 * evened (0.5 * all / fs, t) / std::sqrt (0.5 * (nearTo_ * nearTo_ + farTo_ * farTo_)) * 0.62);
        for (int b = 0; b < kBands; ++b) show (b, loss_.decay (0, half_[0], kBandHz[b]));
        // Where the outputs listen, in shares of each delay: the first three near the way in.
        coarse_ = isOn (converter);
    }
    void tick() noexcept override
    {
        if (change_.tick()) { emptied(); clear(); aim (true); }
        loss_.tick(); g_.tick(); drift_.tick(); near_ += 0.03f * (nearTo_ - near_); far_ += 0.03f * (farTo_ - far_); const double k = 0.09; for (int c = 0; c < 2; ++c) at_[c] += k * (n_[c][0] + swing_ * drift_.at (c) - at_[c]); if (at_[0] < 8.0) { at_[0] = n_[0][0]; at_[1] = n_[1][0]; }
    }
    // Twelve bits and a range that follows the sound: the noise is never far below it, and gone in silence.
    static float coarse (float x) noexcept { const float a = std::abs (x); if (a < 1.0e-5f) return 0.0f; int e = 0; (void) std::frexp (a, &e); const float step = std::ldexp (1.0f, std::max (e, -9) - 11); return step * std::nearbyint (x / step); }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        clock_.process (l, r, outL, outR, n, [this] (float a, float b, float& x, float& y)
        {
            const float in[2] { coarse_ ? coarse (a) : a, coarse_ ? coarse (b) : b }; float feed[2], v[2];
            for (int c = 0; c < 2; ++c) { early_[c].write (in[c]); feed[c] = in_[c].process ((float) tone_[c].low (early_[c].at (wait_)), g_); }
            for (int c = 0; c < 2; ++c) v[c] = part_[c ^ 1][3].at (n_[c ^ 1][3]);
            loss_.process (v);
            for (int c = 0; c < 2; ++c)
            {
                auto& p = part_[c]; const float d = p[0].read (at_[c]), u = feed[c] + v[c] + g_ * d; p[0].write (u); const float s = d - g_ * u;
                const float e = p[1].at (n_[c][1]); p[1].write (s); const float f = p[2].at (n_[c][2]), w = e - in2_ * f; p[2].write (w); const float h = f + in2_ * w, j = p[4].at (n_[c][4]), q = h - 0.5f * j; p[4].write (q); p[3].write (j + 0.5f * q);
            }
            const auto tap = [this] (int c, int k, float share) { return part_[c][k].at (1 + (int) (share * n_[c][k])); };
            x = near_ * (0.9f * tap (0, 1, 0.05f) + 0.6f * tap (0, 1, 0.31f) - 0.45f * tap (1, 1, 0.22f)) + far_ * (0.55f * tap (0, 3, 0.11f) - 0.5f * tap (1, 2, 0.37f) + 0.45f * tap (1, 3, 0.83f) - 0.42f * tap (0, 1, 0.89f) + 0.4f * tap (0, 2, 0.71f));
            y = near_ * (0.9f * tap (1, 1, 0.07f) + 0.6f * tap (1, 1, 0.35f) - 0.45f * tap (0, 1, 0.19f)) + far_ * (0.55f * tap (1, 3, 0.13f) - 0.5f * tap (0, 2, 0.33f) + 0.45f * tap (0, 3, 0.77f) - 0.42f * tap (1, 1, 0.93f) + 0.4f * tap (1, 2, 0.67f));
            if (coarse_) { x = coarse (x); y = coarse (y); }
        });
        change_.process (outL, outR, n);
    }

private:
    SlowClock clock_;
    Chain<5> in_[2];
    Line early_[2], part_[2][5];
    Losses<2> loss_;
    Drift<2> drift_;
    Change change_;
    dsp::OnePole tone_[2];
    int n_[2][5] {}, wait_ = 1; double half_[2] {}, at_[2] {}, swing_ = 0.0;
    Ease g_ { 0.5 }; float in2_ = 0.6f, near_ = 0.5f, far_ = 0.5f, nearTo_ = 0.5f, farTo_ = 0.5f; bool coarse_ = true;
};
} // namespace

void addSliderHall (Registry& r)
{
    std::vector<std::string> names; for (const auto& p : kPrograms) names.push_back (p.name);
    EffectInfo i;
    i.id = "reverb.slider-hall"; i.name = "Slider Hall";
    i.reference = "Lexicon 224 Digital Reverb";
    i.note = "The eight reverb programs of its last firmware by name, and all sliders with their ranges: two decays, crossover, treble decay, depth, pre-delay, diffusion, mode enhancement. The rate and the 8 kHz of the original, a converter of twelve bits with a moving range. "
             "The programs themselves are not published: two halves that feed each other is what is known of the family, every length is our own. Mix, Converter, Level and Trails are added.";
    i.params = {
        choices ("program", "Program", names, 2), logParam ("bass", "Bass", Unit::seconds, 0.6f, 70.0f, 3.2f), logParam ("mid", "Mid", Unit::seconds, 0.6f, 70.0f, 2.4f), logParam ("crossover", "Crossover", Unit::hertz, 100.0f, 10000.0f, 500.0f), logParam ("treble", "Treble Decay", Unit::hertz, 170.0f, 10000.0f, 4200.0f),
        icon::percent ("depth", "Depth", 60.0f), linear ("predelay", "Pre-Delay", Unit::milliseconds, 0.0f, 255.0f, 24.0f), linear ("diffusion", "Diffusion", Unit::none, 0.0f, 63.0f, 42.0f), icon::toggle ("enhance", "Mode Enhancement", true),
        icon::percent ("mix", "Mix", 24.0f), icon::toggle ("converter", "Converter", true), icon::outLevel(), icon::tailSwitch(),
    };
    addBlock<SliderHall> (r, i);
}
} // namespace mr::reverb
