// Octave Sky: a reverb whose way back leads through pitch shifters, so that every round climbs.
//
//   per side: in + way back -> six long moving all-passes in a row -> line -> cuts -> grain shifters
//             -> back into the row, partly on the other side; heard behind the third and the sixth all-pass
//
// There is no matrix: all decay comes from the all-passes (Diffusion) and from the one great loop
// (Feedback). The shifter plays overlapping grains, forwards or backwards, each from a slightly
// different place, which is what makes the sound bow like strings instead of buzzing.
#include "StudioParts.h"

namespace mr::reverb
{
namespace
{
using namespace studio;

// Two voices of overlapping grains out of one line.
class Climber
{
public:
    void prepare (double fs, uint32_t seed) { fs_ = fs; seed_ = seed; line_.prepare (0.95 * fs); length_ = 0.11 * fs; clear(); }
    void clear() noexcept
    {
        line_.reset(); noise_ = dsp::Noise (seed_); smooth_[0].reset(); smooth_[1].reset();
        for (size_t i = 0; i < grain_.size(); ++i) { start (grain_[i], i); grain_[i].at = 0.25 * (double) (i % 2) + (i >= 2 ? 0.5 : 0.0); } // two grains per voice, half a grain apart
    }
    void set (double first, double second, bool backwards) noexcept
    {
        speed_[0] = first; speed_[1] = second; backwards_ = backwards;
        const double most = std::max (first, second);
        for (auto& f : smooth_) f.set (fs_, std::min (0.42 * fs_, 0.40 * fs_ / std::max (1.0, most)), 0.6);
    }
    float process (float x) noexcept
    {
        line_.write ((float) smooth_[1].process (smooth_[0].process (x).low).low);
        float y = 0.0f;
        for (size_t i = 0; i < grain_.size(); ++i)
        {
            Grain& g = grain_[i];
            g.at += 1.0 / length_;
            if (g.at >= 1.0) { g.at -= 1.0; start (g, i); }
            const double along = g.at * length_, d = g.backwards ? g.from + (1.0 + g.speed) * along : g.from + (1.0 - g.speed) * along;
            const double w = 4.0 * g.at * (1.0 - g.at);           // a parabola bent into a sine squared
            y += (float) (w * w * (3.0 - 2.0 * w) * 0.98) * line_.soft (d);
        }
        return 0.72f * y;                                          // the two voices are strangers to each other
    }
private:
    struct Grain { double at = 0.0, from = 10.0, speed = 1.0; bool backwards = false; };
    void start (Grain& g, size_t i) noexcept
    {
        g.speed = speed_[i % 2]; g.backwards = backwards_;
        const double jitter = 8.0 + 0.007 * fs_ * (1.0 + noise_.next());
        g.from = g.backwards ? jitter : jitter + std::max (0.0, g.speed - 1.0) * length_;
    }
    double fs_ = 48000.0, length_ = 5000.0;
    uint32_t seed_ = 1;
    Line line_;
    std::array<dsp::Svf, 2> smooth_;
    std::array<Grain, 4> grain_;
    std::array<double, 2> speed_ { 1.0, 0.0 };
    bool backwards_ = false;
    dsp::Noise noise_;
};

class OctaveRow
{
public:
    enum Way { single, dual, singleBack, dualBack, straight };
    struct Dials { int way = 0, shape = 1; double semitones = 12, feedback = 0.6, size = 0.5, diffusion = 0.75, rate = 0.5, depth = 0.4; bool dark = false; double lowHz = 80, highHz = 8000; };
    void prepare (double fs)
    {
        fs_ = fs;
        for (auto& s : side_) { for (auto& p : s.row) p.line.prepare (0.131 * 2.0 * fs + 600.0); s.end.prepare (0.09 * 2.0 * fs + 600.0); }
        side_[0].climb.prepare (fs, 0x1F23u); side_[1].climb.prepare (fs, 0x77A1u);
        drift_.prepare (fs, 0xB00Cu); low_.prepare (fs); high_.prepare (fs); scene_.prepare (fs);
        for (Glide* g : { &g_, &feedback_, &cross_, &level_ }) g->prepare (fs, 40.0);
        glide_ = 1.0 - std::exp (-kGrid / (0.1 * fs));
    }
    void clear() noexcept
    {
        for (auto& s : side_) { for (auto& p : s.row) p.line.reset(); s.end.reset(); s.climb.clear(); s.back = 0.0f; s.shade.reset(); }
        for (int c = 0; c < 2; ++c) for (float& v : held_[c]) v = 0.0f;
        drift_.reset(); low_.clear(); high_.clear(); scene_.rest();
    }
    void set (const Dials& d, bool now) noexcept
    {
        const bool other = d.way != d_.way;
        d_ = d;
        if (other && ! now) scene_.ask(); else if (now || ! other) voices();
        static constexpr double kRow[2][6] { { 41.3, 67.9, 89.7, 53.1, 113.9, 31.7 }, { 43.7, 64.3, 95.1, 49.9, 108.7, 34.9 } }, kEnd[2] { 71.9, 77.3 };
        for (size_t c = 0; c < 2; ++c)
        {
            for (size_t k = 0; k < 6; ++k) side_[c].row[k].at.set (0.002 * d.size * fs_ * kRow[c][k] + 30.0, now);
            side_[c].at.set (0.002 * d.size * fs_ * kEnd[c] + 30.0, now);
            side_[c].shade.set (fs_, d.dark ? 3200.0 : std::min (16000.0, 0.45 * fs_));
        }
        low_.set (d.lowHz, d.lowHz > 10.5, now); high_.set (std::min (d.highHz, 0.45 * fs_), d.highHz < 19900.0, now);
        g_.set (0.86 * d.diffusion); feedback_.set (0.97 * d.feedback); cross_.set (d.shape == 0 ? 1.0 : (d.shape == 1 ? 0.55 : 0.18));
        // the row by itself gives back all it gets; the loop adds up
        level_.set (1.10 * std::pow (1.0 - 0.9 * d.feedback * d.feedback, 0.35));
        if (now) for (Glide* g : { &g_, &feedback_, &cross_, &level_ }) g->snap();
    }
    void tick() noexcept
    {
        if (scene_.due()) { voices(); for (auto& s : side_) s.climb.clear(); }
        for (Glide* g : { &g_, &feedback_, &cross_, &level_ }) g->tick();
        low_.tick(); high_.tick();
        drift_.pace (0.4 / d_.rate); drift_.tick();
        const double reach = 0.0022 * fs_ * d_.depth * std::pow (0.4 / std::max (0.1, d_.rate), 0.6);
        for (size_t c = 0; c < 2; ++c)
        {
            for (size_t k = 0; k < 6; ++k) side_[c].row[k].at.tick (glide_, reach * drift_.at ((int) (6 * c + k)) * (0.6 + 0.1 * (double) k));
            side_[c].at.tick (glide_);
        }
    }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept
    {
        const float* const in[2] { l, r };
        float heard[2][kGrid], round[2][kGrid], gate[kGrid];
        for (int t = 0; t < n; ++t) gate[t] = scene_.next();
        float g[kGrid], back[kGrid], cross[kGrid];
        for (int t = 0; t < n; ++t) { g[t] = g_.next(); back[t] = feedback_.next(); cross[t] = cross_.next(); }
        // The way back is one stretch late, which the line in the loop hides.
        for (size_t c = 0; c < 2; ++c)
        {
            Side& s = side_[c];
            for (int t = 0; t < n; ++t)
            {
                float x = 0.7071f * in[c][t] + back[t] * held_[c][(phase_ + t) % kGrid], tap = 0.0f;
                for (size_t k = 0; k < 6; ++k) { x = s.row[k].process (x, k % 2 == 0 ? g[t] : -g[t]); if (k == 2) tap = x; }
                const float e = s.end.read (s.at.next());
                s.end.write (x);
                heard[c][t] = 0.8f * x + 0.55f * tap;
                round[c][t] = (float) s.shade.low (e);
            }
        }
        low_.process (round[0], round[1], n); high_.process (round[0], round[1], n);
        for (int t = 0; t < n; ++t)
        {
            float a = round[0][t], b = round[1][t];
            if (d_.way != straight) { a = side_[0].climb.process (a); b = side_[1].climb.process (b); }
            const float k = 0.5f * cross[t], p = (1.0f - k) * a + k * b, q = (1.0f - k) * b + k * a, w = 1.0f / std::sqrt ((1.0f - k) * (1.0f - k) + k * k);
            // heard again one stretch later
            held_[0][(phase_ + t) % kGrid] = gate[t] * soften (0.25f * std::min (w, 1.3f) * p) * 4.0f;
            held_[1][(phase_ + t) % kGrid] = gate[t] * soften (0.25f * std::min (w, 1.3f) * q) * 4.0f;
            const float v = level_.next();
            const float m = cross[t] >= 0.99f ? 0.5f * (heard[0][t] + heard[1][t]) : 0.0f;
            outL[t] = v * (cross[t] >= 0.99f ? m : heard[0][t]); outR[t] = v * (cross[t] >= 0.99f ? m : heard[1][t]);
        }
        phase_ = (phase_ + n) % kGrid;
    }
    double tail() const noexcept
    {
        const double loop = 0.002 * d_.size * 0.47 + 0.1, g = std::max (0.05, 0.97 * d_.feedback);
        return std::min (60.0, 2.0 + loop * 3.0 / std::max (0.013, -std::log10 (g)) + 12.0 * d_.size * d_.diffusion);
    }

private:
    struct Side { std::array<Pass, 6> row; Line end; Place at; Climber climb; dsp::OnePole shade; float back = 0.0f; };
    void voices() noexcept
    {
        const double up = std::exp2 (d_.semitones / 12.0), down = std::exp2 (-d_.semitones / 12.0);
        const bool two = d_.way == dual || d_.way == dualBack;
        for (auto& s : side_) s.climb.set (up, two ? down : up, d_.way == singleBack || d_.way == dualBack);
    }
    double fs_ = 48000.0, glide_ = 0.01;
    Dials d_;
    std::array<Side, 2> side_;
    Drift<12> drift_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
    Glide g_, feedback_, cross_, level_;
    Scene scene_;
    float held_[2][kGrid] {};
    int phase_ = 0;
};

class StudioShimmer : public ReverbBlock
{
public:
    enum { modeP, mixP, shiftP, feedbackP, sizeP, diffusionP, colourP, depthP, rateP, shapeP, lowcutP, highcutP };
    using ReverbBlock::ReverbBlock;
    int numReadouts() const noexcept override { return 0; }
protected:
    void build() override          { row_.prepare (fs_); }
    void clear() noexcept override { row_.clear(); }
    void settings (bool now) noexcept override
    {
        OctaveRow::Dials d;
        d.way = choice (modeP); d.shape = choice (shapeP); d.semitones = value (shiftP); d.feedback = 0.01 * value (feedbackP); d.size = 0.01 * std::max (5.0, value (sizeP));
        d.diffusion = 0.01 * value (diffusionP); d.rate = value (rateP); d.depth = 0.01 * value (depthP); d.dark = choice (colourP) == 1; d.lowHz = value (lowcutP); d.highHz = value (highcutP);
        row_.set (d, now);
        levels (std::min (1.0, 2.0 - 0.02 * value (mixP)), 1.7 * std::min (1.0, 0.02 * value (mixP)));   // the room may be louder than the note
        trails (true, row_.tail());
    }
    void tick() noexcept override { row_.tick(); }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override { row_.run (l, r, outL, outR, n); }
private:
    OctaveRow row_;
};
} // namespace

void addStudioShimmer (Registry& r)
{
    addTo<StudioShimmer> (r, "Reverb", { "reverb.octave-sky", "Octave Sky", "", "Valhalla DSP Shimmer",
        "A long all-pass reverb with grain pitch shifters in its feedback path, so that chords climb into an orchestra. Our own design after the published behaviour.",
        Method::behavioural,
        { choices ("mode", "Pitch Mode", { "Single", "Dual", "Single Reverse", "Dual Reverse", "Bypass" }, 0), percent ("mix", "Mix", 45.0f), linear ("shift", "Shift", Unit::semitones, -12.0f, 12.0f, 12.0f),
          percent ("feedback", "Feedback", 72.0f), percent ("size", "Size", 55.0f), percent ("diffusion", "Diffusion", 80.0f), choices ("color", "Color", { "Bright", "Dark" }, 0),
          percent ("moddepth", "Mod Depth", 45.0f), logParam ("modrate", "Mod Rate", Unit::hertz, 0.05f, 6.0f, 0.5f, true), choices ("shape", "Space", { "Mono", "Stereo", "Wide" }, 1),
          lowCutParam (150.0f), highCutParam (7500.0f) } });
}
} // namespace mr::reverb
