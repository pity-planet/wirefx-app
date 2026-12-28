// Rack Eight: one memory, many places to read it, as the first digital racks did it.
//
//   in -> old converter -> (+) -> four all-passes a side -> memory --+-> 24 places by table -> dynamics -> out
//                           ^                                       |   (falling, even, rising) or grains
//                           +-- crossed <- bass and treble loss <---+   two late places go round
//   an echo with feedback beside it, and Balance between the two
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

class RackEight : public ReverbBlock
{
public:
    enum { blendP, decayP, preP, highP, lowP, modeP, delayMixP, delayTimeP, delayBackP, dynamicsP, characterP, modDepthP, modRateP, infiniteP, levelP, trailsP };
    enum { room, hall, cathedral, gated, reverse, plate, spring, granular };
    using ReverbBlock::ReverbBlock;
    static constexpr int kTaps = 24, kGrains = 10;
    static constexpr double kIn[2][4] { { 6.1, 14.3, 25.7, 37.9 }, { 7.3, 12.7, 28.1, 34.7 } }, kLoopMs[2] { 91.7, 107.9 };

protected:
    void build() override
    {
        for (int c = 0; c < 2; ++c)
        {
            memory_[c].prepare (1.5 * fs_ + 64.0); echo_[c].prepare (1.55 * fs_); for (int k = 0; k < 4; ++k) in_[c][k].prepare (0.001 * kIn[c][k] * fs_);
            coil_[c].prepare (fs_, c ? 4600.0 : 4200.0, 50, 0.6);
        }
        dsp::Noise noise (0x1981u);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < kTaps; ++k) { place_[c][k] = (k + 0.5 + 0.46 * noise.next()) / kTaps; sign_[c][k] = noise.next() < 0.0 ? -1.0f : 1.0f; }
        pre_.prepare (fs_, 500.0); old_.prepare (fs_); top_.prepare (fs_); change_.prepare (fs_); ear_.prepare (fs_, 5.0, 200.0);
        for (auto* g : { &open_, &balance_, &again_, &dyn_ }) g->prepare (fs_, 20.0);
    }
    void clear() noexcept override
    {
        for (int c = 0; c < 2; ++c) { memory_[c].clear(); echo_[c].clear(); coil_[c].clear(); for (auto& p : in_[c]) p.clear(); dull_[c].s = bass_[c].s = 0.0f; }
        for (auto& g : grain_) g = {};
        pre_.clear(); old_.clear(); top_.clear(); ear_.clear(); sway_.clear(); noise_ = dsp::Noise (0x6EAu); due_ = 0; free_ = 0;
        for (int c = 0; c < 2; ++c) loop_[c].jump (loopLength_[c]);
        echoAt_.jump (echoGoal_.now);
    }
    void settings (bool now) noexcept override
    {
        change_.ask (choice (modeP), now); if (now) shape();
        const bool held = isOn (infiniteP);
        open_.set (held ? 0.0 : 1.0); balance_.set (0.01 * value (delayMixP)); again_.set (0.0095 * value (delayBackP)); pre_.set (value (preP), now);
        old_.set (0.42 * 0.01 * value (characterP), now); top_.set (between (17000.0, 6500.0, 0.01 * value (characterP)), 0.8, now);
        echoGoal_.set (0.001 * value (delayTimeP) * fs_, now); if (now) echoAt_.jump (echoGoal_.now);
        table (now); mix (value (blendP), dsp::dbToGain (value (levelP)));
        trails (isOn (trailsP), held ? kNever : value (decayP) + 0.001 * value (preP) + 0.003 * value (delayTimeP) / std::max (0.02, -std::log10 (std::max (0.01, 0.0095 * value (delayBackP)))) + 1.6);
        for (int b = 0; b < kBands; ++b) show (b, held ? kNever : value (decayP) / (1.0 + std::pow (kBandHz[b] / damp(), 2.0)));
        if (now) for (auto* g : { &open_, &balance_, &again_, &dyn_ }) g->snap();
    }
    double damp() const noexcept { return between (14000.0, 1100.0, 0.01 * value (highP)); }
    void table (bool now) noexcept
    {
        //                          room  hall  cath. gated reverse plate spring granular
        static constexpr double span[8]  { 0.075, 0.21, 0.52, 0.0, 0.0, 0.038, 0.13, 0.3 }, falls[8] { 14, 12, 7, 1.5, 0, 6, 10, 9 }, loud[8] { 0.78, 1.0, 1.1, 0.95, 0.95, 0.58, 0.95, 1.05 };
        const int m = change_.program(); const double gate = std::clamp (0.09 + 0.11 * value (decayP), 0.12, 1.15), window = m == gated || m == reverse ? gate : span[m];
        const bool other = window != window_ || m != tabled_; late_ = other && ! now && age_ < 1.0f;       // the last places are still coming up: these come after them
        if (now || (other && ! late_))
        {
            if (! now) { was_ = is_; age_ = 0.0f; }
            window_ = window; tabled_ = m;
            for (int c = 0; c < 2; ++c)
            {
                double power = 0.0;
                for (int k = 0; k < kTaps; ++k)
                {
                    double p = place_[c][k]; if (m == spring) p = (k / 4 + 0.16 * (p * kTaps - k / 4 * 4) / 4.0) * 4.0 / kTaps;   // in six groups
                    const double g = m == reverse ? std::pow (p, 1.6) : dsp::dbToGain (-falls[m] * p);
                    is_.at[c][k] = 1 + (int) (p * window * fs_); is_.gain[c][k] = (float) g * sign_[c][k]; power += g * g;
                }
                for (float& g : is_.gain[c]) g *= (float) (loud[m] / std::sqrt (power));
            }
            if (now) { was_ = is_; age_ = 1.0f; }
        }
        const bool round = m != gated && m != reverse, held = isOn (infiniteP);
        for (int c = 0; c < 2; ++c)
        {
            double all = loopLength_[c]; for (auto& p : in_[c]) all += p.length(); if (m == spring) all += coil_[c].delay();
            keep_[c] = held ? 1.0f : round ? (float) fading (all, value (decayP), fs_) : 0.0f;
            dull_[c].k = held ? 1.0f : (float) Dull::of (damp(), fs_); bass_[c].k = held ? 0.0f : (float) Dull::of (between (12.0, 420.0, 0.01 * value (lowP)), fs_);
        }
        if (! held || now) trim (round ? 1.15 * std::pow (evened (0.17, value (decayP)), 0.75) : 1.0);
    }
    void tick() noexcept override
    {
        if (change_.tick()) { emptied(); shape(); table (true); for (auto& m : memory_) m.clear(); for (auto& g : grain_) g = {}; }
        const double x = 0.01 * value (dynamicsP), loud = smooth ((ear_.db() + 46.0) / 30.0); // below zero it ducks, above it follows
        dyn_.set (x < 0.0 ? dsp::dbToGain (26.0 * x * loud) : dsp::dbToGain (-34.0 * x * (1.0 - loud)));
        for (auto* g : { &open_, &balance_, &again_, &dyn_ }) g->tick();
        old_.tick(); top_.tick(); echoAt_.aim (std::max (20.0, echoGoal_.tick())); sway_.tick (value (modRateP), fs_);
        const double depth = std::min (0.0035, 0.006 / (6.0 * value (modRateP))) * 0.01 * value (modDepthP) + 0.00006;
        for (int c = 0; c < 2; ++c) loop_[c].aim (loopLength_[c] + (isOn (infiniteP) ? 0.0 : depth * fs_ * (1.0 + sway_.at[c])));
        age_ = std::min (1.0f, age_ + (float) (kGrid / (0.03 * fs_))); if (late_ && age_ >= 1.0f) table (false);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid], e[2][kGrid]; const int m = change_.program();
        ear_.listen (l, r, n); std::copy (l, l + n, x[0]); std::copy (r, r + n, x[1]);
        old_.process (x[0], x[1], n);
        for (int i = 0; i < n; ++i)
        {
            const double at = echoAt_.next(); const float g = again_.next(), a = echo_[0].read (at), b = echo_[1].read (at);
            echo_[0].write (x[0][i] + g * b); echo_[1].write (x[1][i] + g * a); e[0][i] = a; e[1][i] = b;
        }
        pre_.process (x[0], x[1], n);
        for (int i = 0; i < n; ++i)
        {
            const float o = open_.next(); float back[2];
            for (int c = 0; c < 2; ++c) { float d = dull_[c].run (memory_[c].read (loop_[c].next())); bass_[c].s += bass_[c].k * (d - bass_[c].s); d -= bass_[c].s; back[c] = keep_[c] * (m == spring ? coil_[c].run (d) : d); }
            const float turned[2] { 0.8f * back[0] - 0.6f * back[1], 0.6f * back[0] + 0.8f * back[1] };
            for (int c = 0; c < 2; ++c) { float v = 0.75f * o * x[c][i] + turned[c]; for (auto& p : in_[c]) v = p.run (v, 0.58f); memory_[c].write (v); }
            float y[2] {};
            if (m == granular) grains (y[0], y[1]);
            else for (int c = 0; c < 2; ++c)
            {
                for (int k = 0; k < kTaps; ++k) y[c] += is_.gain[c][k] * memory_[c].at (is_.at[c][k]);
                if (age_ < 1.0f) { float z = 0.0f; for (int k = 0; k < kTaps; ++k) z += was_.gain[c][k] * memory_[c].at (was_.at[c][k]); y[c] = z + age_ * (y[c] - z); }
            }
            const float w = balance_.next(), d = dyn_.next(), a = std::min (1.0f, 2.0f - 2.0f * w), b = std::min (1.0f, 2.0f * w);
            outL[i] = d * (a * 1.3f * y[0] + b * e[0][i]); outR[i] = d * (a * 1.3f * y[1] + b * e[1][i]);
        }
        top_.process (outL, outR, n, Tone::Kind::low); change_.process (outL, outR, n);
    }
private:
    struct Taps { int at[2][kTaps] {}; float gain[2][kTaps] {}; };
    struct Grain { double at = 8.0, step = 0.0, phase = 0.0, turn = 0.0; float pan = 0.5f; bool on = false; };
    // Small pieces of the memory, some an octave up or down, thrown to the sides.
    void grains (float& l, float& r) noexcept
    {
        if (--due_ <= 0)
        {
            const double size = (0.075 + 0.055 * noise_.next()) * fs_; due_ = std::max (1, (int) (0.021 * fs_ * (1.0 + 0.5 * noise_.next())));
            const double dice = 0.5 + 0.5 * noise_.next(), speed = dice < 0.30 ? 2.0 : dice < 0.44 ? 0.5 : 1.0;
            grain_[free_] = { 8.0 + 0.24 * fs_ * (1.0 + noise_.next()) + std::max (0.0, speed - 1.0) * size, 1.0 - speed, 0.0, 1.0 / size, (float) (0.5 + 0.48 * noise_.next()), true }; free_ = (free_ + 1) % kGrains;
        }
        for (auto& g : grain_)
        {
            if (! g.on) continue;
            const auto p = (float) g.phase; const float w = 16.0f * p * p * (1.0f - p) * (1.0f - p), v = w * (memory_[0].read (g.at) * (1.0f - g.pan) + memory_[1].read (g.at) * g.pan) * 1.5f;
            l += v * (1.0f - g.pan); r += v * g.pan; g.at += g.step; g.phase += g.turn; if (g.phase >= 1.0) g.on = false;
        }
    }
    void shape() noexcept
    {
        static constexpr double size[8] { 0.55, 1.25, 2.3, 1.0, 1.0, 0.42, 0.4, 1.5 };
        for (int c = 0; c < 2; ++c) { loopLength_[c] = prime (0.001 * kLoopMs[c] * size[change_.program()] * fs_); loop_[c].jump (loopLength_[c]); }
    }
    Ring memory_[2], echo_[2];
    Pass in_[2][4];
    Chirp coil_[2];
    Mover loop_[2], echoAt_;
    Stretch echoGoal_;
    Dull dull_[2], bass_[2];
    Sways<2> sway_;
    PreDelay pre_;
    Crush old_;
    Tone top_;
    Changeover change_;
    Ear ear_;
    Glide open_, balance_, again_, dyn_;
    Taps is_, was_;
    Grain grain_[kGrains];
    dsp::Noise noise_;
    double place_[2][kTaps] {}, window_ = -1.0;
    float sign_[2][kTaps] {}, keep_[2] {}, age_ = 1.0f; bool late_ = false;
    int loopLength_[2] { 4000, 4700 }, tabled_ = -1, due_ = 0, free_ = 0;
};
} // namespace

void addRackEight (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.rack-eight"; i.name = "Rack Eight"; i.reference = "Red Panda Context 2";
    i.note = "One memory read at many places by eight tables, with early converters, an echo beside it and dynamics that duck or follow. Published modes include a spring and no gravity mode, so there is none here. "
             "Our own design after the published controls and behaviour.";
    i.params = { percent ("blend", "Blend", 52), logParam ("decay", "Decay", Unit::seconds, 0.3f, 25, 4.5f), linear ("predelay", "Pre-Delay", Unit::milliseconds, 0, 500, 15, true), percent ("highdamp", "High Damp", 35), percent ("lowdamp", "Low Damp", 25),
                 choices ("mode", "Mode", { "Room", "Hall", "Cathedral", "Gated", "Reverse", "Plate", "Spring", "Granular" }, 7), percent ("balance", "Delay Balance", 22), linear ("delaytime", "Delay Time", Unit::milliseconds, 20, 1500, 380, true), percent ("delayfeedback", "Delay Feedback", 35),
                 linear ("dynamics", "Dynamics", Unit::percent, -100, 100, 0), percent ("character", "Character", 40), percent ("moddepth", "Mod Depth", 35), logParam ("modrate", "Mod Rate", Unit::hertz, 0.05f, 8, 0.6f, true),
                 toggle ("infinite", "Infinite"), outLevel(), tailSwitch() };
    addBlock<RackEight> (r, i);
}
} // namespace mr::reverb
