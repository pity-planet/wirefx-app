// Six Chambers: rooms made of all-passes with all-passes inside them, between two amplifiers.
//
//   in -> before the room -> (+) -> [ all-pass ( all-pass, all-pass ) -> line ] x 3 --+-> after the room -> FX --(+)--> output
//                             ^                                                       |                    Dry --^      stage that
//                             +------------------- loss <- crossed <------------------+                                gives way
//   Room  pre-delay, tone of the decay      Digit  two crossing echoes in front    Peak  a narrow band before and after
//   Gate  the room shut by the player       Wave   the room at sea                 Gong  struck metal in front, ring behind
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

// An all-pass whose memory passes through two smaller ones.
struct Nest
{
    Ring ring; Pass inner[2]; int length = 100;
    void prepare (double fs, double ms, double a, double b) { length = prime (0.001 * ms * fs); ring.prepare (length); inner[0].prepare (0.001 * a * fs); inner[1].prepare (0.001 * b * fs); }
    void clear() noexcept { ring.clear(); for (auto& p : inner) p.clear(); }
    double all() const noexcept { return length + inner[0].length() + inner[1].length(); }
    float run (float x, float g) noexcept { const float d = inner[1].run (inner[0].run (ring.at (length), 0.42f), -0.38f), v = x - g * d; ring.write (v); return d + g * v; }
};

class SixChambers : public ReverbBlock
{
public:
    enum { dryP, fxP, timeP, freqP, depthP, modeP, trailsP };
    enum { room, digit, peak, gate, wave, gong };
    using ReverbBlock::ReverbBlock;
    static constexpr double kNest[2][3][3] { { { 31.7, 8.3, 13.1 }, { 41.9, 11.7, 17.9 }, { 59.3, 14.9, 23.7 } }, { { 34.3, 7.9, 12.3 }, { 38.9, 12.7, 19.1 }, { 63.1, 13.7, 25.9 } } };
    static constexpr double kLine[2][3] { { 23.3, 37.9, 47.3 }, { 26.1, 35.3, 51.1 } };

protected:
    void build() override
    {
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 3; ++k) { nest_[c][k].prepare (fs_, kNest[c][k][0], kNest[c][k][1], kNest[c][k][2]); line_[c][k].prepare (0.001 * kLine[c][k] * fs_ + 64.0); lineLength_[c][k] = prime (0.001 * kLine[c][k] * fs_); }
            echo_[c].prepare (0.75 * fs_ + 16.0); thin_[c].set (fs_, 55.0); out_[c].setFactor (fs_ > 80000.0 ? 2 : 4);
        }
        before_.prepare (fs_, 250.0); wow_.prepare (fs_, 0x5EAu); front_.prepare (fs_); behind_.prepare (fs_); change_.prepare (fs_); ear_.prepare (fs_, 1.5, 60.0);
        for (auto* g : { &dry_, &fx_, &again_, &ring_, &door_ }) g->prepare (fs_, 15.0);
    }
    void clear() noexcept override
    {
        for (int c = 0; c < 2; ++c) { for (int k = 0; k < 3; ++k) { nest_[c][k].clear(); line_[c][k].clear(); } echo_[c].clear(); thin_[c].reset(); out_[c].reset(); dull_[c].s = 0.0f; back_[c] = 0.0f; at_[c].jump (lineLength_[c][2]); for (auto& b : bar_[c]) b.reset(); }
        before_.clear(); wow_.clear(); front_.clear(); behind_.clear(); ear_.clear(); sway_.clear(); echoAt_.jump (echoGoal_.now); phase_ = 0.0; since_ = 10.0;
    }
    void settings (bool now) noexcept override
    {
        change_.ask (choice (modeP), now); program (now);
        dry_.set (atMin (dryP) ? 0.0 : dsp::dbToGain (value (dryP))); fx_.set (atMin (fxP) ? 0.0 : dsp::dbToGain (value (fxP))); levels (0.0, 1.0);   // both pass the output stage
        const double back = change_.program() == digit ? 3.0 * 0.7 / std::max (0.03, -std::log10 (std::max (0.01, 0.0092 * value (depthP)))) : 0.0;
        trails (isOn (trailsP), value (timeP) + back + 0.8);
        for (int b = 0; b < kBands; ++b) show (b, value (timeP));
        if (now) for (auto* g : { &dry_, &fx_, &again_, &ring_, &door_ }) g->snap();
    }
    void program (bool now) noexcept
    {
        const int m = change_.program(); const double f = 0.01 * value (freqP), d = 0.01 * value (depthP), time = value (timeP);
        before_.set (m == room ? 230.0 * d * d : 0.0, now);
        corner_ = m == room ? between (700.0, 15000.0, f) : m == digit ? 12000.0 : m == gate ? 7000.0 : m == gong ? 4200.0 : 6000.0;
        echoGoal_.set (between (0.02, 0.7, f) * fs_, now); if (now) echoAt_.jump (echoGoal_.now);
        again_.set (0.92 * d);
        const double centre = between (120.0, 5000.0, f); front_.set (centre, between (0.8, 14.0, d), now); behind_.set (centre, between (0.8, 9.0, d), now);
        wow_.set (between (0.1, 9.0, f), 260.0 * d * d + 4.0, 0.12, now);
        // Gong: what a struck plate answers, no two in a whole ratio.
        static constexpr double ratio[5] { 1.0, 1.483, 2.137, 2.709, 3.671 }; base_ = between (70.0, 900.0, f);
        for (int c = 0; c < 2; ++c) for (size_t k = 0; k < 5; ++k) bar_[c][k].bandpass (fs_, base_ * ratio[k] * (c ? 1.006 : 1.0), 26.0);
        ring_.set (m == gong ? d : 0.0);
        const double gains[6] { 1.0, 0.85, 1.9 + 1.6 * d, 1.5, 1.15, 0.8 }; made_ = (float) (kTrim * gains[m] * evened (0.36, time));
        for (int c = 0; c < 2; ++c) { double all = 0.0; for (int k = 0; k < 3; ++k) all += nest_[c][k].all() + lineLength_[c][k]; keep_[c] = (float) fading (all, time, fs_); }
    }
    void tick() noexcept override
    {
        // The dry sound passes through here as well, so only the room is emptied, and only what goes into the room comes up slowly.
        if (change_.tick()) { for (int c = 0; c < 2; ++c) { for (int k = 0; k < 3; ++k) { nest_[c][k].clear(); line_[c][k].clear(); } dull_[c].s = 0.0f; back_[c] = 0.0f; } before_.clear(); wow_.clear(); front_.clear(); behind_.clear(); come_ = 0.0f; program (true); again_.snap(); ring_.snap(); for (auto& e : echo_) e.clear(); }
        const int m = change_.program();
        since_ = ear_.db() > -46.0 ? 0.0 : since_ + kGrid / fs_;
        const double stays = between (0.04, 0.7, 0.01 * value (freqP)), shut = 1.0 - 0.01 * value (depthP) * smooth ((since_ - stays) / 0.02);
        door_.set (m == gate ? shut * shut * shut : 1.0);
        for (auto* g : { &dry_, &fx_, &again_, &ring_, &door_ }) g->tick();
        front_.tick(); behind_.tick(); wow_.tick(); sway_.tick (0.37, fs_); echoAt_.aim (std::max (12.0, echoGoal_.tick()));
        for (int c = 0; c < 2; ++c) { at_[c].aim (lineLength_[c][2] + 0.00035 * fs_ * sway_.at[c]); dull_[c].k = (float) Dull::of (corner_, fs_); }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid]; const int m = change_.program();
        ear_.listen (l, r, n);
        for (int i = 0; i < n; ++i) { x[0][i] = (float) thin_[0].high (l[i]); x[1][i] = (float) thin_[1].high (r[i]); }
        if (come_ < 1.0f) for (int i = 0; i < n; ++i) { come_ = std::min (1.0f, come_ + (float) (1.0 / (0.012 * fs_))); const float g = come_ * come_ * (3.0f - 2.0f * come_); x[0][i] *= g; x[1][i] *= g; }
        if (m == room) before_.process (x[0], x[1], n);
        else if (m == peak) front_.process (x[0], x[1], n, Tone::Kind::band);
        else if (m == digit)
            for (int i = 0; i < n; ++i)
            {
                const double at = echoAt_.next(); const float g = again_.next(), a = echo_[0].read (at), b = echo_[1].read (at);
                echo_[0].write (x[0][i] + g * b); echo_[1].write (0.75f * x[1][i] + g * a); x[0][i] = 0.4f * x[0][i] + a; x[1][i] = 0.4f * x[1][i] + b;
            }
        else if (m == gong)
            for (int i = 0; i < n; ++i)
            {
                const float d = ring_.next();
                for (int c = 0; c < 2; ++c)
                {
                    double v = 0.0; for (size_t k = 0; k < 5; ++k) v += bar_[c][k].process (x[c][i]) * (k & 1 ? -1.0 : 1.0);
                    x[c][i] = (1.0f - 0.7f * d) * x[c][i] + 0.45f * d * tame (22.0f * (float) v);
                }
            }
        for (int i = 0; i < n; ++i)
        {
            const float back[2] { 0.6f * back_[0] - 0.8f * back_[1], 0.8f * back_[0] + 0.6f * back_[1] };
            float y[2];
            for (int c = 0; c < 2; ++c)
            {
                float v = 0.75f * x[c][i] + keep_[c] * dull_[c].run (back[c]);
                v = nest_[c][0].run (v, 0.46f); const float a = line_[c][0].at (lineLength_[c][0]); line_[c][0].write (v);
                v = nest_[c][1].run (a, 0.44f); const float b = line_[c][1].at (lineLength_[c][1]); line_[c][1].write (v);
                v = nest_[c][2].run (b, 0.4f);  const float e = line_[c][2].read (at_[c].next()); line_[c][2].write (v);
                back_[c] = settled (e); y[c] = 0.75f * a - 0.65f * b + 0.55f * v;
            }
            x[0][i] = made_ * y[0]; x[1][i] = made_ * y[1];
        }
        if (m == peak) behind_.process (x[0], x[1], n, Tone::Kind::band);
        else if (m == wave) wow_.process (x[0], x[1], n);
        else if (m == gong)
        {
            const double step = base_ * 1.27 / fs_, d = 0.01 * value (depthP);
            for (int i = 0; i < n; ++i) { phase_ += step; if (phase_ >= 1.0) phase_ -= 1.0; const auto s = (float) std::sin (2.0 * kPi * phase_), c = (float) std::cos (2.0 * kPi * phase_); x[0][i] *= (float) (1.0 - 0.55 * d) + (float) (0.8 * d) * s; x[1][i] *= (float) (1.0 - 0.55 * d) + (float) (0.8 * d) * c; }
        }
        for (int i = 0; i < n; ++i) { const float g = door_.next(); x[0][i] *= g; x[1][i] *= g; }
        change_.process (x[0], x[1], n);
        for (int i = 0; i < n; ++i)
        {
            const float a = dry_.next(), b = fx_.next(); const float* in[2] { l, r }; float* const o[2] { outL, outR };
            // Clean to about full scale, a wall above it.
            for (int c = 0; c < 2; ++c) o[c][i] = (float) out_[c].process (a * in[c][i] + b * x[c][i], [] (double v) { const double q = v * v; return v / std::sqrt (std::sqrt (1.0 + q * q)); });
        }
    }
private:
    static constexpr double kTrim = 1.0;
    Nest nest_[2][3];
    Ring line_[2][3], echo_[2];
    Mover at_[2], echoAt_;
    Stretch echoGoal_;
    Dull dull_[2];
    Sways<2> sway_;
    PreDelay before_;
    Wow wow_; float come_ = 1.0f;
    Tone front_, behind_;
    std::array<dsp::Biquad, 5> bar_[2];
    dsp::Oversampler out_[2];
    Changeover change_;
    Ear ear_;
    Glide dry_, fx_, again_, ring_, door_;
    dsp::OnePole thin_[2];
    int lineLength_[2][3] {};
    float keep_[2] {}, back_[2] {}, made_ = 1.0f;
    double corner_ = 6000.0, base_ = 200.0, phase_ = 0.0, since_ = 10.0;
};
} // namespace

void addSixChambers (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.six-chambers"; i.name = "Six Chambers"; i.reference = "Death By Audio Rooms";
    i.note = "Six spaces from plain room to struck metal, with separate gains of up to 26 dB for the dry sound and the effect and an output stage that gives way; Freq and Depth change their work with the mode. "
             "Our own design after the published controls; what the two do in Gate and Wave is our own choice.";
    i.params = { linear ("dry", "Dry", Unit::decibel, -60, 26, 0), linear ("fx", "FX", Unit::decibel, -60, 26, 2), logParam ("time", "Time", Unit::seconds, 0.3f, 30, 3.5f), percent ("freq", "Freq", 38), percent ("depth", "Depth", 65),
                 choices ("mode", "Mode", { "Room", "Digit", "Peak", "Gate", "Wave", "Gong" }, 5), tailSwitch() };
    addBlock<SixChambers> (r, i);
}
} // namespace mr::reverb
