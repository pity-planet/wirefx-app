// Held Breath: the tail lets go while somebody plays and holds on when nobody does.
//
//   in x openness --> station 1 -> station 2 -> ... -> station 5 --+   one ring; a station is
//        ^                ^--------- x keeping --------------------+   a moving all-pass and a line
//        |                                          |
//   ear -+--> keeping: short while playing,         +-> six taps -> Tape | Comb | Pass -> out
//              up to endless at rest
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

class HeldBreath : public ReverbBlock
{
public:
    enum { inputP, decayP, rateP, depthP, mixP, modeP, holdP, toneP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr int kStations = 5;
    static constexpr double kPassMs[kStations] { 13.7, 19.9, 29.3, 23.1, 36.7 }, kLineMs[kStations] { 41.9, 61.3, 53.7, 78.1, 67.9 };

protected:
    void build() override
    {
        for (int i = 0; i < kStations; ++i)
        {
            pass_[i].prepare (0.001 * kPassMs[i] * fs_ + 60.0); line_[i].prepare (0.001 * kLineMs[i] * fs_ + 8.0); smear_[i].prepare (0.00031 * kLineMs[i] * fs_);
            inner_[i] = prime (0.001 * kPassMs[i] * fs_); length_[i] = prime (0.001 * kLineMs[i] * fs_);
        }
        ear_.prepare (fs_, 2.0, 180.0); wow_.prepare (fs_, 51u); steps_.prepare (fs_, 9.0); tone_.prepare (fs_); change_.prepare (fs_);
        for (auto& c : comb_) c.prepare (0.09 * fs_);
        for (auto* g : { &open_, &depth_ }) g->prepare (fs_, 12.0);
        for (auto& g : keep_) g.prepare (fs_, 25.0);
        for (auto& t : thin_) t.set (fs_, 60.0);
    }
    void clear() noexcept override
    {
        for (int i = 0; i < kStations; ++i) { pass_[i].clear(); line_[i].clear(); smear_[i].clear(); place_[i].jump (inner_[i]); }
        for (auto& c : comb_) c.clear();
        for (auto& t : thin_) t.reset();
        ear_.clear(); wow_.clear(); steps_.clear(); tone_.clear(); sway_.clear(); noise_ = dsp::Noise (0x5A17u); ring_ = 0.0f; at_ = 1.0; softness_ = 1.0;
    }
    void settings (bool now) noexcept override
    {
        change_.ask (choice (modeP), now); aftercare (now);
        tone_.set (value (toneP), 0.75, now);
        trim (kTrim); mix (value (mixP), dsp::dbToGain (value (levelP)));
        const double rest = resting(); trails (isOn (trailsP), rest + 0.4);
        for (int b = 0; b < kBands; ++b) show (b, rest);
        if (now) { open_.snap (0.0); for (int i = 0; i < kStations; ++i) keep_[i].snap (fading (inner_[i] + length_[i], rest, fs_)); }
    }
    double resting() const noexcept { const double d = 0.01 * value (decayP); return isOn (holdP) || d >= 0.93 ? kNever : between (0.8, 60.0, d / 0.93); }
    void aftercare (bool now) noexcept
    {
        const double hz = value (rateP), d = 0.01 * value (depthP);
        depth_.set (d); if (now) depth_.snap();
        wow_.set (hz, 95.0 * d * d + 8.0 * d, 0.35, now);
        const double base = between (0.034, 0.0011, std::log (hz / 0.05) / std::log (240.0));       // Rate sets the time of all four
        const double part[4] { 1.0, 0.7937, 0.6674, 0.5297 };
        for (int k = 0; k < 4; ++k) { combGoal_[k].set (base * part[k] * fs_, now); if (now) combAt_[k].jump (combGoal_[k].now); }
    }
    void tick() noexcept override
    {
        if (change_.tick()) { emptied(); wow_.clear(); for (auto& c : comb_) c.clear(); steps_.clear(); aftercare (true); }
        // 14 dB between holding everything and letting go.
        const bool hold = isOn (holdP);
        const double over = (ear_.db() + 14.0 + 0.42 * value (inputP)) / 14.0, wants = hold ? 0.0 : smooth (over);
        softness_ += (wants > softness_ ? 0.25 : 0.012) * (wants - softness_);
        const double rest = resting(), play = 0.5 + 0.035 * value (decayP), seconds = between (std::min (rest, 200.0), std::min (play, rest), softness_);
        for (int i = 0; i < kStations; ++i) { keep_[i].set (softness_ < 0.02 && rest >= kNever ? 1.0 : fading (inner_[i] + length_[i], seconds, fs_)); keep_[i].tick(); }
        open_.set (hold ? 0.0 : 0.05 + 0.95 * softness_); open_.tick(); depth_.tick(); tone_.tick();
        sway_.tick (0.17, fs_);
        for (int i = 0; i < kStations; ++i) place_[i].aim (inner_[i] + 0.0002 * fs_ * sway_.at[i]);
        wow_.tick();
        for (int k = 0; k < 4; ++k) combAt_[k].aim (std::max (4.0, combGoal_[k].tick()));
        if (change_.program() == 2)
        {
            at_ += value (rateP) * kGrid / fs_;
            if (at_ >= 1.0) { at_ -= std::floor (at_); jump_[0] = noise_.next(); jump_[1] = 0.7 * jump_[0] + 0.3 * noise_.next(); steps_.set (900.0, 1.0 + 4.5 * depth_.end(), false); }
            steps_.push (2.6 * depth_.end() * jump_[0], 2.6 * depth_.end() * jump_[1]); steps_.tick();
        }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        ear_.listen (l, r, n);
        for (int i = 0; i < n; ++i)
        {
            const float o = open_.next(), xl = o * (float) thin_[0].high (l[i]), xr = o * (float) thin_[1].high (r[i]);
            float v = ring_, y[2] {};
            for (int k = 0; k < kStations; ++k)
            {
                if (k == 0) v += 0.7f * xl; else if (k == 2) v += 0.7f * xr;
                v = smear_[k].run (pass_[k].run (v, 0.58f, place_[k].next()), -0.5f);
                const float d = line_[k].at (length_[k]); line_[k].write (v);
                y[k & 1] += d; y[(k + 1) & 1] += 0.7f * ((k & 1) ? -1.0f : 1.0f) * line_[k].at (length_[k] * 3 / 7);
                v = keep_[k].next() * d;
            }
            ring_ = settled (v);
            outL[i] = y[0]; outR[i] = y[1];
        }
        switch (change_.program())
        {
            case 0: wow_.process (outL, outR, n); break;
            case 1: combs (outL, outR, n); break;
            default: steps_.process (outL, outR, n, Tone::Kind::low, true); break;
        }
        tone_.process (outL, outR, n, Tone::Kind::low);
        change_.process (outL, outR, n);
    }
private:
    void combs (float* l, float* r, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float back = 0.95f * std::sqrt (depth_.next()), even = std::sqrt (1.0f - back * back) * 0.66f;
            float y[2] {};
            for (int k = 0; k < 4; ++k) { const float d = comb_[k].read (combAt_[k].next()), v = (k & 1 ? r[i] : l[i]) + back * d; comb_[k].write (v); y[k & 1] += v; y[1 - (k & 1)] += 0.35f * d; }
            l[i] = even * y[0]; r[i] = even * y[1];
        }
    }
    static constexpr double kTrim = 1.0;
    Pass pass_[kStations], smear_[kStations];
    Ring line_[kStations], comb_[4];
    Mover place_[kStations], combAt_[4];
    Stretch combGoal_[4];
    Glide keep_[kStations], open_, depth_;
    Sways<kStations> sway_;
    Ear ear_;
    Wow wow_;
    Tone steps_, tone_;
    Changeover change_;
    dsp::OnePole thin_[2];
    dsp::Noise noise_;
    int inner_[kStations] {}, length_[kStations] {};
    float ring_ = 0.0f;
    double at_ = 1.0, softness_ = 1.0, jump_[2] {};
};
} // namespace

void addHeldBreath (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.held-breath"; i.name = "Held Breath"; i.reference = "Old Blood Noise Endeavors Sunlight";
    i.note = "The tail gives way while you play and stands still when you stop; Tape bends it, Comb makes four resonant echoes ring, Pass steps a filter at random. "
             "Our own design after the published controls and behaviour.";
    i.params = { percent ("input", "Input", 55), percent ("decay", "Decay", 80), logParam ("rate", "Rate", Unit::hertz, 0.05f, 12, 0.7f, true), percent ("depth", "Depth", 45), percent ("mix", "Mix", 55),
                 choices ("mode", "Mode", { "Tape", "Comb", "Pass" }, 0), toggle ("hold", "Hold"), logParam ("tone", "Tone", Unit::hertz, 400, 16000, 7000), outLevel(), tailSwitch() };
    addBlock<HeldBreath> (r, i);
}
} // namespace mr::reverb
