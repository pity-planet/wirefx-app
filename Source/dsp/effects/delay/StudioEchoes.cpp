// Echo House: nine kinds of echo machine, each worn as much as Age says, with a cloud of
// all-passes in the loop that turns repeats into a reverb.
//
//   per side: in + way back -> what the machine does to sound going in (tape curve, buckets, words)
//             -> line -> reading head (straight, grains, grains backwards) -> diffusion -> cuts
//             -> [ frequency shifter ] -> out and back, straight or across
#include "../modulation/Movement.h"
#include "../reverb/StudioParts.h"

namespace mr::delay
{
void addStudioShiftEcho (Registry&);        // StudioShiftEcho.cpp

namespace
{
using namespace reverb;
using namespace reverb::studio;

enum Head { straight, grains, backwards };
enum Going { clean, tape, buckets, words };
struct Machine
{
    const char* name; Head head; Going going;
    double top, worn;                                       // Hz the repeats lose above, new and worn out
    double bottom;                                          // Hz they lose below
    double wow, flutter;                                    // ms at Age 100
    float hiss, cloud;                                      // noise at Age 100; diffusion it has by nature
    bool turns;                                             // frequency shifter
};
constexpr Machine kMachines[]
{
    { "Tape",          straight,  tape,    6200, 2100, 70,  1.10, 0.090, 0.0016f, 0.00f, false },
    { "Studio Tape",   straight,  tape,    12500, 5200, 35, 0.40, 0.025, 0.0004f, 0.00f, false },
    { "Bucket",        straight,  buckets, 4300, 1700, 60,  0.12, 0.000, 0.0030f, 0.00f, false },
    { "Digital",       straight,  words,   16000, 9000, 20, 0.00, 0.000, 0.0000f, 0.00f, false },
    { "Clear",         straight,  clean,   20000, 9000, 15, 0.00, 0.000, 0.0000f, 0.00f, false },
    { "Ghost",         straight,  tape,    5200, 2000, 140, 0.80, 0.030, 0.0008f, 0.45f, true },
    { "Pitch",         grains,    clean,   11000, 4000, 80, 0.00, 0.000, 0.0000f, 0.10f, false },
    { "Reverse Pitch", backwards, clean,   11000, 4000, 60, 0.00, 0.000, 0.0000f, 0.10f, false },
    { "Reverse Tape",  backwards, tape,    5600, 2100, 80,  0.70, 0.050, 0.0010f, 0.30f, false }
};

class EchoHouse : public ReverbBlock
{
public:
    enum { modeP, mixP, delayP, feedbackP, ageP, diffusionP, styleP, ratioP, shiftP, detuneP, cloudP, depthP, rateP, lowcutP, highcutP, widthP, duckP };
    enum { single, dual, unequal, pingPong, fourHeads };
    using ReverbBlock::ReverbBlock;
    int numReadouts() const noexcept override { return 0; }
protected:
    void build() override
    {
        static constexpr double kCloud[2][4] { { 0.0113, 0.0197, 0.0311, 0.0473 }, { 0.0121, 0.0187, 0.0331, 0.0449 } };
        for (size_t c = 0; c < 2; ++c)
        {
            side_[c].line.prepare (4.3 * fs_);
            for (size_t k = 0; k < 4; ++k) { side_[c].cloud[k].line.prepare (kCloud[c][k] * 3.1 * fs_); cloud_[c][k] = kCloud[c][k]; }
        }
        for (Glide* g : { &back_, &smear_, &width_, &hiss_, &duck_ }) g->prepare (fs_, 30.0);
        low_.prepare (fs_); high_.prepare (fs_); turn_.prepare (fs_); flutter_.prepare (fs_); wow_.prepare (fs_, 0x6D21u); scene_.prepare (fs_); ducker_.prepare (fs_, 12.0, 260.0);
        glide_ = 1.0 - std::exp (-kGrid / (0.16 * fs_));
        fall_ = (float) std::exp (-1.0 / (0.06 * fs_));
    }
    void clear() noexcept override { forget(); low_.clear(); high_.clear(); turn_.reset(); flutter_.reset(); wow_.reset(); ducker_.clear(); scene_.rest(); playing_ = choice (modeP); style_ = choice (styleP); }
    void settings (bool now) noexcept override
    {
        if (now) playing_ = choice (modeP); else if (choice (modeP) != playing_ || choice (styleP) != style_) scene_.ask(); if (now) style_ = choice (styleP);
        design (now);
        mix (value (mixP), 1.0);
        const double g = 0.01 * value (feedbackP), t = 0.001 * value (delayP);
        trails (true, g > 0.985 ? 60.0 : 0.6 + 2.2 * t * (1.0 + 3.0 / std::max (0.0065, -std::log10 (std::max (g, 0.001)))) * (kMachines[choice (modeP)].head == backwards ? 1.6 : 0.6));
    }
    void tick() noexcept override
    {
        if (scene_.due()) { style_ = choice (styleP); if (playing_ != choice (modeP)) { playing_ = choice (modeP); forget(); } design (true); }
        const Machine& m = kMachines[playing_];
        ducker_.tick(); duck_.set (ducker_.gain (0.18 * value (duckP)));
        for (Glide* g : { &back_, &smear_, &width_, &hiss_, &duck_ }) g->tick();
        low_.tick(); high_.tick();
        turn_.rate (value (rateP)); turn_.tick(); flutter_.rate (7.3); flutter_.tick(); wow_.pace (0.55); wow_.tick();
        const double age = 0.01 * value (ageP), ms = 0.001 * fs_, reach = 0.035 * value (depthP) * std::pow (0.6 / std::max (0.1, (double) value (rateP)), 0.7);
        for (size_t c = 0; c < 2; ++c)
        {
            Side& s = side_[c];
            const double other = c == 0 ? 0.0 : (style_ == single ? 0.0 : (style_ == dual ? 0.25 : 0.5));
            const double sway = reach * turn_.at (other) + (0.15 + age) * (m.wow * wow_.at (style_ == single ? 0 : (int) c) + m.flutter * flutter_.at (other));
            s.at.tick (glide_, std::max (sway * ms, -0.8 * s.at.base));
            if (m.turns)
            {
                const double hz = value (shiftP) + 0.02 * value (detuneP) * (c == 0 ? 1.0 : -1.0), w = 2.0 * kPi * hz / fs_, k = 1.5 - 0.5 * (s.x * s.x + s.y * s.y);
                s.c = std::cos (w); s.d = std::sin (w); s.x *= k; s.y *= k;
            }
            else s.speed = std::exp2 (((m.going == clean ? value (shiftP) : 0.0) + 0.01 * value (detuneP) * (c == 0 ? 0.5 : -0.5)) / 12.0);
        }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const Machine& m = kMachines[playing_];
        const int style = style_;
        ducker_.listen (l, r, n);
        float gate[kGrid], back[kGrid], smear[kGrid], hiss[kGrid], come[kGrid];
        for (int t = 0; t < n; ++t) { gate[t] = scene_.next(); come[t] = scene_.enter(); back[t] = back_.next(); smear[t] = smear_.next(); hiss[t] = hiss_.next(); }
        float* const out[2] { outL, outR };
        for (size_t c = 0; c < 2; ++c)
        {
            Side& s = side_[c]; const Side& o = side_[1 - c];
            for (int t = 0; t < n; ++t)
            {
                const size_t h = (size_t) ((at_ + t) % kGrid);
                const float in = style == pingPong ? (c == 0 ? 0.7071f * (l[t] + r[t]) : 0.0f) : (c == 0 ? l[t] : r[t]);
                float x = come[t] * in + back[t] * gate[t] * (style == pingPong ? o.held[h] : s.held[h]);
                s.level = settled (std::max (s.level * fall_, std::abs (x)));
                if (m.going == tape) { x = 1.8f * soften (0.62f * x + hiss[t] * std::min (1.0f, 6.0f * s.level) * (float) noise_.next()) * 0.9f; }
                else if (m.going == buckets) x = 1.4f * soften (0.74f * x) + hiss[t] * s.level * (float) noise_.next() * 4.0f;
                else if (m.going == words && step_ > 0.0f) x = step_ * std::round (x / step_);
                else x = 3.0f * soften (x / 3.0f);          // only so that the loop stays bounded
                const double d = s.at.next();
                float y;
                if (m.head == straight)
                {
                    if (style == fourHeads)                  // the last head feeds back, all four are heard
                    {
                        const float e = s.line.soft (d);
                        y = e; s.heads = c == 0 ? 0.8f * s.line.soft (0.25 * d) + 0.3f * s.line.soft (0.5 * d) + 0.7f * s.line.soft (0.75 * d) : 0.3f * s.line.soft (0.25 * d) + 0.8f * s.line.soft (0.5 * d) + 0.5f * s.line.soft (0.75 * d);
                    }
                    else y = m.going == tape || m.going == buckets ? s.line.soft (d) : s.line.read (d);
                }
                else y = grain (s, d, m.head == backwards);
                s.line.write (x);
                if (smear[t] > 0.0f) for (auto& a : s.cloud) y = a.process (y, smear[t]);
                out[c][t] = y;
            }
        }
        low_.process (outL, outR, n); high_.process (outL, outR, n);
        for (int t = 0; t < n; ++t)
        {
            const size_t h = (size_t) ((at_ + t) % kGrid);
            for (size_t c = 0; c < 2; ++c)
            {
                Side& s = side_[c];
                float y = out[c][t];
                if (m.turns)
                {
                    const auto p = s.pair.process (y);
                    const double x = s.c * s.x - s.d * s.y; s.y = s.d * s.x + s.c * s.y; s.x = x;
                    y = (float) (p.i * s.x - p.q * s.y);
                }
                s.held[h] = y;
                if (style == fourHeads && m.head == straight) y = 0.72f * (y * (c == 0 ? 0.6f : 1.0f) + s.heads);
                out[c][t] = y;
            }
            const float g = gate[t] * duck_.next(), w = width_.next(), a = 0.5f * (outL[t] + outR[t]), b = 0.5f * w * (outL[t] - outR[t]);
            outL[t] = g * (a + b); outR[t] = g * (a - b);
        }
        at_ = (at_ + n) % kGrid;
    }
private:
    struct Side
    {
        Line line; Place at; std::array<Still, 4> cloud; modulation::movement::Quadrature pair;
        double x = 1.0, y = 0.0, c = 1.0, d = 0.0, speed = 1.0;
        std::array<double, 2> along { 0.0, 0.5 }; std::array<double, 2> pace { 1.0, 1.0 };   // of the two grains
        float held[kGrid] {}; float level = 0.0f, heads = 0.0f;
    };
    // Two grains that take turns. Backwards they are as long as the echo.
    float grain (Side& s, double d, bool back) noexcept
    {
        const double length = back ? std::max (d, 0.03 * fs_) : 0.085 * fs_;
        float y = 0.0f;
        for (size_t k = 0; k < 2; ++k)
        {
            double& a = s.along[k];
            a += 1.0 / length;
            if (a >= 1.0) { a -= 1.0; s.pace[k] = s.speed; }
            const double v = s.pace[k], w = std::clamp (back ? 3.0 * std::min (a, 1.0 - a) - 0.25 : 2.0 * std::min (a, 1.0 - a), 0.0, 1.0);
            const double from = back ? 8.0 + (1.0 + v) * a * length : d + (v > 1.0 ? (v - 1.0) * (1.0 - a) : (1.0 - v) * a) * length;
            y += (float) (w * w * (3.0 - 2.0 * w)) * s.line.soft (from);
        }
        return y;
    }
    void forget() noexcept
    {
        for (auto& s : side_)
        {
            s.line.reset(); s.pair.reset(); s.x = 1.0; s.y = 0.0; s.level = s.heads = 0.0f; s.along = { 0.0, 0.5 }; s.pace = { s.speed, s.speed };
            for (auto& a : s.cloud) a.reset();
            for (float& v : s.held) v = 0.0f;
        }
        at_ = 0;
    }
    void design (bool now) noexcept
    {
        const Machine& m = kMachines[playing_];
        const double age = 0.01 * value (ageP), t = std::max (0.001 * value (delayP) * fs_ - kGrid, 6.0);
        side_[0].at.set (t, now); side_[1].at.set (style_ == unequal ? std::max (6.0, 0.01 * value (ratioP) * t) : t, now);
        for (size_t c = 0; c < 2; ++c) for (size_t k = 0; k < 4; ++k) side_[c].cloud[k].delay = std::max (20, (int) (cloud_[c][k] * fs_ * 0.03 * std::max (value (cloudP), 3.0)));
        back_.set (0.01 * value (feedbackP)); smear_.set (std::min (0.72, 0.72 * (0.01 * value (diffusionP) + m.cloud))); width_.set (0.01 * value (widthP));
        hiss_.set (m.hiss * age); step_ = m.going == words ? (float) std::exp2 (-15.0 + 10.0 * age) : 0.0f;
        const double top = std::min ({ m.top * std::pow (m.worn / m.top, age), (double) value (highcutP), 0.45 * fs_ });
        low_.set (std::max (m.bottom, (double) value (lowcutP)), true, now); high_.set (top, top < 19900.0, now);
        if (now) for (Glide* g : { &back_, &smear_, &width_, &hiss_ }) g->snap();
    }
    std::array<Side, 2> side_;
    double cloud_[2][4] {};
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
    Turn turn_, flutter_;
    Drift<2> wow_;
    Ducker ducker_;
    dsp::Noise noise_ { 0x5519u };
    Glide back_, smear_, width_, hiss_, duck_;
    Scene scene_;
    int style_ = 0;
    double glide_ = 0.01;
    float fall_ = 0.99f, step_ = 0.0f;
    int playing_ = 0, at_ = 0;
};
} // namespace

// Both studio echoes.
void addStudioEchoes (Registry& r)
{
    std::vector<std::string> names;
    for (const auto& m : kMachines) names.push_back (m.name);
    addTo<EchoHouse> (r, "Delay", { "delay.echo-house", "Echo House", "", "Valhalla DSP Delay",
        "Nine echo machines from worn tape to backward grains, with an age control and diffusion inside the loop. Shift is for the two Pitch machines; in Ghost it counts hertz. Our own design after the published behaviour.",
        Method::behavioural,
        { choices ("mode", "Mode", names, 0), percent ("mix", "Mix", 42.0f), logParam ("delay", "Delay", Unit::milliseconds, 5.0f, 2000.0f, 420.0f, true), percent ("feedback", "Feedback", 48.0f, 0.0f, 108.0f),
          percent ("age", "Age", 35.0f), percent ("diffusion", "Diffusion", 22.0f), choices ("style", "Style", { "Single", "Dual", "Ratio", "Ping-Pong", "Four Heads" }, 3), percent ("ratio", "Ratio", 75.0f, 20.0f, 100.0f),
          linear ("shift", "Shift", Unit::semitones, -12.0f, 12.0f, 12.0f), linear ("detune", "Detune", Unit::cents, 0.0f, 100.0f, 12.0f), percent ("diffsize", "Diff Size", 40.0f),
          percent ("moddepth", "Mod Depth", 25.0f), logParam ("modrate", "Mod Rate", Unit::hertz, 0.05f, 8.0f, 0.6f, true), lowCutParam (60.0f), highCutParam (20000.0f), percent ("width", "Width", 100.0f), percent ("duck", "Ducking", 0.0f) } });
    addStudioShiftEcho (r);
}
} // namespace mr::delay
