// Star Field: huge echoes that melt into huge reverbs.
//
//   in -> three short all-passes, as strong as Density -> swell (two long all-passes, for the slow skies) -> eight long lines, up to two seconds,
//         each [ line, air, all-pass as long as a good part of it ] -> a chain of plane rotations -> back
//
// Warp pulls the eight lengths apart: at 0 all are the same and the web is one echo. Density is the
// angle of the rotations: at 0 every line keeps to itself, at the top all feed all. The skies differ
// in which lines hear the input and which are heard: the longer the way between them, the slower
// the sound comes up, and the more the feedback decides when.
#include "StudioParts.h"

namespace mr::reverb
{
namespace
{
using namespace studio;
constexpr size_t L = 8;

struct Sky
{
    const char* name;
    std::array<float, L> in, out;                           // which lines hear and which are heard; signs for the sides below
    float gain;                                             // of the all-passes in the lines
    double length;                                          // of them, against their line
    float least;                                            // smallest rotation, so that sound arrives at all
    float swell;                                            // gain of the all-passes in front
    double speed, depth, air;                               // movement; Hz above which the highs get lost
};
constexpr std::array<float, L> kAll { 1, 1, 1, 1, 1, 1, 1, 1 }, kLow { 1, 1, 1, 1, 0, 0, 0, 0 }, kHigh { 0, 0, 0, 0, 1, 1, 1, 1 }, kOne { 1, 1, 0, 0, 0, 0, 0, 0 }, kLast { 0, 0, 0, 0, 0, 0, 1, 1 };
constexpr Sky kSkies[]
{
    { "Near Star",    kAll,  kAll,  0.45f, 0.13, 0.00f, 0.00f, 1.0, 0.8, 14000 },
    { "Echo Lattice", kAll,  kAll,  0.00f, 0.10, 0.00f, 0.00f, 1.0, 0.7, 12000 },
    { "Twin Suns",    kLow,  kAll,  0.60f, 0.23, 0.15f, 0.00f, 0.8, 1.0, 11000 },
    { "Rising Moon",  kLow,  kHigh, 0.55f, 0.31, 0.30f, 0.00f, 0.7, 1.0, 10000 },
    { "Long Dawn",    kOne,  kLast, 0.62f, 0.43, 0.42f, 0.55f, 0.6, 1.2, 9000 },
    { "Dust Cloud",   kAll,  kHigh, 0.72f, 0.37, 0.25f, 0.50f, 1.4, 1.6, 9000 },
    { "Dark Matter",  kLow,  kHigh, 0.66f, 0.29, 0.30f, 0.45f, 0.5, 1.0, 3800 },
    { "Pulsar",       kOne,  kAll,  0.25f, 0.07, 0.10f, 0.00f, 1.2, 0.8, 13000 },
    { "Comet Tail",   kAll,  kOne,  0.70f, 0.19, 0.20f, 0.00f, 2.2, 2.4, 12000 },
    { "Event Wall",   kAll,  kAll,  0.75f, 0.47, 0.35f, 0.68f, 0.9, 1.4, 8000 },
    { "Drift Field",  kLow,  kAll,  0.68f, 0.41, 0.30f, 0.30f, 0.4, 3.0, 10000 },
    { "Slow Gravity", kOne,  kLast, 0.74f, 0.53, 0.45f, 0.72f, 0.4, 1.4, 7000 }
};
constexpr float kInL[L] { 1, 0, 1, 0, -1, 0, 1, 0 }, kInR[L] { 0, 1, 0, -1, 0, 1, 0, 1 };
constexpr float kOutL[L] { 1, 0.1f, -1, 0.1f, 1, -0.1f, 1, 0.1f }, kOutR[L] { 0.1f, 1, 0.1f, 1, -0.1f, -1, -0.1f, 1 };
constexpr double kPull[L] { 0.0, 0.123, 0.617, 0.274, 0.439, 0.533, 0.746, 0.368 };          // how far warp shortens each line

class StarWeb
{
public:
    void prepare (double fs)
    {
        fs_ = fs;
        for (size_t i = 0; i < L; ++i) { line_[i].prepare (2.05 * fs + 600.0); pass_[i].line.prepare (1.12 * fs + 600.0); turn_[i].prepare (fs); air_[i].reset(); }
        for (auto& c : swell_) for (auto& s : c) s.line.prepare (0.5 * fs);
        static constexpr double kMist[2][3] { { 0.0117, 0.0229, 0.0371 }, { 0.0131, 0.0211, 0.0397 } };
        for (size_t c = 0; c < 2; ++c) for (size_t k = 0; k < 3; ++k) { mist_[c][k].line.prepare (0.05 * fs); mist_[c][k].delay = (int) (kMist[c][k] * fs); }
        for (Glide* g : { &feedback_, &cos_, &sin_, &level_, &gain_, &thick_ }) g->prepare (fs, 50.0);
        scene_.prepare (fs); depth_.prepare (fs, 150.0);
        glide_ = 1.0 - std::exp (-kGrid / (0.12 * fs));
    }
    void clear() noexcept { forget(); scene_.rest(); for (size_t i = 0; i < L; ++i) { turn_[i].reset(); for (size_t k = 0; k < i; ++k) turn_[i].tick(); } }
    void set (int sky, double ms, double warp, double feedback, double density, double rate, double depth, bool now) noexcept
    {
        if (now) sky_ = sky; else if (sky != wanted_) scene_.ask();
        wanted_ = sky; ms_ = ms; warp_ = warp; loop_ = feedback; density_ = density; rate_ = rate; reach_ = depth;
        design (now);
    }
    void tick() noexcept
    {
        if (scene_.due()) { sky_ = wanted_; forget(); design (true); }
        // Without loss the sky would fill up for ever: near full scale the web gives way.
        feedback_.set (loop_ * (1.0 - 0.15 * std::clamp (std::sqrt (ring_) * 2.5 * level_.end() - 1.0, 0.0, 1.0)));
        for (Glide* g : { &feedback_, &cos_, &sin_, &level_, &gain_, &depth_, &thick_ }) g->tick();
        const Sky& s = kSkies[sky_];
        static constexpr double kRates[L] { 0.71, 1.19, 0.83, 1.37, 0.94, 1.07, 0.77, 1.28 };
        for (size_t i = 0; i < L; ++i)
        {
            turn_[i].rate (kRates[i] * rate_ * s.speed); turn_[i].tick();
            at_[i].tick (glide_, depth_.end() * turn_[i].at());
            pass_[i].at.tick (glide_, 0.4 * depth_.end() * turn_[i].at (0.27));
        }
    }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept
    {
        const Sky& s = kSkies[sky_];
        float inL[L], inR[L], toL[L], toR[L];
        for (size_t i = 0; i < L; ++i) { inL[i] = s.in[i] * kInL[i]; inR[i] = s.in[i] * kInR[i]; toL[i] = s.out[i] * kOutL[i]; toR[i] = s.out[i] * kOutR[i]; }
        float sum = 0.0f;
        for (int t = 0; t < n; ++t)
        {
            const float come = scene_.enter(); float x = come * l[t], y = come * r[t];
            const float m = thick_.next();
            float p = x, q = y;
            for (size_t k = 0; k < 3; ++k) { p = mist_[0][k].process (p, m); q = mist_[1][k].process (q, m); }
            const float mist = std::min (1.0f, 3.0f * m);     // none at Density 0, where the echo has to be on time
            x += mist * (p - x); y += mist * (q - y);
            if (s.swell > 0.0f) for (size_t k = 0; k < 2; ++k) { x = swell_[0][k].process (x, s.swell); y = swell_[1][k].process (y, s.swell); }
            const float g = gain_.next(), c = cos_.next(), d = sin_.next(), back = feedback_.next(), w = scene_.next() * level_.next();
            float v[L], a = 0.0f, b = 0.0f;
            for (size_t i = 0; i < L; ++i)
            {
                v[i] = line_[i].read (at_[i].next());
                v[i] = (float) air_[i].low (v[i]);
                v[i] = pass_[i].process (v[i], g);
                a += toL[i] * v[i]; b += toR[i] * v[i];
            }
            for (size_t h = 1; h < L; h *= 2)
                for (size_t i = 0; i < L; i += 2 * h)
                    for (size_t j = i; j < i + h; ++j) { const float e = v[j], f = v[j + h]; v[j] = c * e - d * f; v[j + h] = d * e + c * f; }
            for (size_t i = 0; i < L; ++i) { v[i] = back * v[i] + inL[i] * x + inR[i] * y; line_[i].write (v[i]); }
            sum += v[0] * v[0] + v[3] * v[3] + v[5] * v[5] + v[6] * v[6];
            outL[t] = w * a; outR[t] = w * b;
        }
        ring_ += 0.01 * (0.25 * sum / (float) n - ring_);
    }
    double tail() const noexcept
    {
        const double pass = 0.001 * ms_ * (1.0 + kSkies[wanted_].length);
        return loop_ > 0.9999 ? 3600.0 : pass * (2.0 + 3.0 / std::max (1.0e-4, -std::log10 (std::max (loop_, 0.001))));
    }

private:
    void forget() noexcept
    {
        for (size_t i = 0; i < L; ++i) { line_[i].reset(); pass_[i].line.reset(); air_[i].reset(); }
        for (auto& c : swell_) for (auto& s : c) s.reset();
        for (auto& c : mist_) for (auto& s : c) s.reset();
        ring_ = 0.0;
    }
    void design (bool now) noexcept
    {
        const Sky& s = kSkies[sky_];
        const double samples = std::max (0.001 * ms_ * fs_, 40.0);
        double heard = 0.0, hears = 0.0;
        for (size_t i = 0; i < L; ++i)
        {
            const double own = samples * (1.0 - 0.92 * warp_ * kPull[i]) * (1.0 + 0.004 * (double) i * std::min (1.0, 8.0 * density_));
            at_[i].set (std::min (own, line_[i].longest() - 500.0), now);
            pass_[i].at.set (std::max (30.0, own * s.length * (0.8 + 0.37 * kPull[L - 1 - i])), now);
            air_[i].set (fs_, s.air);
            heard += s.out[i]; hears += s.in[i];
        }
        for (size_t c = 0; c < 2; ++c) for (size_t k = 0; k < 2; ++k) swell_[c][k].delay = std::clamp ((int) (samples * (k == 0 ? 0.37 : 0.59) * (c == 0 ? 1.0 : 1.06)), 40, (int) (0.48 * fs_));
        const double angle = std::max ((double) s.least, density_) * 0.25 * kPi;
        gain_.set (s.gain * std::min (1.0, 0.25 + 1.5 * density_)); cos_.set (std::cos (angle)); sin_.set (std::sin (angle));
        thick_.set (0.66 * density_);
        depth_.set (0.0018 * fs_ * reach_ * s.depth * std::pow (0.4 / std::max (0.1, rate_ * s.speed), 0.6) * std::clamp (samples / (0.05 * fs_), 0.05, 1.0));
        level_.set (1.45 * std::pow (1.0 - std::min (loop_ * loop_, 0.985), 0.4) * std::sqrt (8.0 / (heard * hears)) * std::sqrt (hears / 8.0) * (heard < 7.0 ? 1.25 : 1.0));
        if (now) { for (Glide* g : { &cos_, &sin_, &level_, &gain_, &depth_, &thick_ }) g->snap(); feedback_.snap (loop_); }
    }
    double fs_ = 48000.0, glide_ = 0.01, ms_ = 300.0, warp_ = 0.0, loop_ = 0.5, density_ = 0.0, rate_ = 0.5, reach_ = 0.0, ring_ = 0.0;
    int sky_ = 0, wanted_ = 0;
    std::array<Line, L> line_;
    std::array<Place, L> at_;
    std::array<Pass, L> pass_;
    std::array<dsp::OnePole, L> air_;
    std::array<std::array<Still, 2>, 2> swell_;
    std::array<std::array<Still, 3>, 2> mist_;
    std::array<Turn, L> turn_;
    Glide feedback_, cos_, sin_, level_, gain_, depth_, thick_;
    Scene scene_;
};

class StudioMassive : public ReverbBlock
{
public:
    enum { modeP, mixP, delayP, warpP, feedbackP, densityP, depthP, rateP, widthP, lowcutP, highcutP };
    using ReverbBlock::ReverbBlock;
    int numReadouts() const noexcept override { return 0; }
protected:
    void build() override          { web_.prepare (fs_); low_.prepare (fs_); high_.prepare (fs_); width_.prepare (fs_, 20.0); }
    void clear() noexcept override { web_.clear(); low_.clear(); high_.clear(); }
    void settings (bool now) noexcept override
    {
        web_.set (choice (modeP), value (delayP), 0.01 * value (warpP), 0.01 * value (feedbackP), 0.01 * value (densityP), value (rateP), 0.01 * value (depthP), now);
        low_.set (value (lowcutP), ! atMin (lowcutP), now); high_.set (std::min (value (highcutP), 0.45 * fs_), ! atMax (highcutP), now);
        width_.set (0.01 * value (widthP)); if (now) width_.snap();
        levels (std::min (1.0, 2.0 - 0.02 * value (mixP)), 1.7 * std::min (1.0, 0.02 * value (mixP)));   // the room may be louder than the note
        trails (true, web_.tail());
    }
    void tick() noexcept override { web_.tick(); low_.tick(); high_.tick(); width_.tick(); }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        web_.run (l, r, outL, outR, n);
        low_.process (outL, outR, n); high_.process (outL, outR, n);
        for (int i = 0; i < n; ++i) { const float w = width_.next(), m = 0.5f * (outL[i] + outR[i]), s = 0.5f * w * (outL[i] - outR[i]); outL[i] = m + s; outR[i] = m - s; }
    }
private:
    StarWeb web_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
    Glide width_;
};
} // namespace

void addStudioMassive (Registry& r)
{
    std::vector<std::string> names;
    for (const auto& s : kSkies) names.push_back (s.name);
    addTo<StudioMassive> (r, "Reverb", { "reverb.star-field", "Star Field", "", "Valhalla DSP Supermassive",
        "Echoes of up to two seconds that Warp and Density melt into vast, slowly rising reverbs. Our own design, eight long lines joined by rotations, after the published behaviour.",
        Method::behavioural,
        { choices ("mode", "Mode", names, 2), percent ("mix", "Mix", 45.0f), logParam ("delay", "Delay", Unit::milliseconds, 10.0f, 2000.0f, 380.0f, true), percent ("warp", "Warp", 62.0f),
          percent ("feedback", "Feedback", 72.0f), percent ("density", "Density", 85.0f), percent ("moddepth", "Mod Depth", 40.0f), logParam ("modrate", "Mod Rate", Unit::hertz, 0.02f, 8.0f, 0.4f, true),
          percent ("width", "Width", 100.0f), lowCutParam (90.0f), highCutParam (11000.0f) } });
}
} // namespace mr::reverb
