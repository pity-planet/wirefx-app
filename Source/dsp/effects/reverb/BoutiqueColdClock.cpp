// Cold Clock: a small digital machine that makes no secret of being one.
//
//   in ~ taken as it is at each tick of the clock, without a filter: what is too high folds back
//      -> two all-passes a side -> four lines, sums and differences, soft walls, few bits -> held until the next tick -> AM -> tone
//   the clock itself runs at Clock, and FM shakes it: length, colour and pitch of the space move together
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

class ColdClock : public ReverbBlock
{
public:
    enum { decayP, clockP, fmP, amP, textureP, mixP, toneP, rateP, holdP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr int kLength[4] { 1187, 1451, 1693, 1987 }, kInner[4] { 239, 311, 383, 173 }, kIn[2][2] { { 113, 277 }, { 131, 251 } };

protected:
    void build() override
    {
        for (int k = 0; k < 4; ++k) { line_[k].prepare (kLength[k]); inner_[k].prepare (kInner[k]); inner_[k].length (kInner[k]); }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 2; ++k) { in_[c][k].prepare (kIn[c][k]); in_[c][k].length (kIn[c][k]); }
        clock_.prepare (fs_, 90.0); for (auto* g : { &am_, &open_, &grain_ }) g->prepare (fs_, 25.0);
        tone_.prepare (fs_); for (auto& t : thin_) t.set (fs_, 70.0);
    }
    void clear() noexcept override
    {
        for (int k = 0; k < 4; ++k) { line_[k].clear(); inner_[k].clear(); dull_[k].s = 0.0f; }
        for (auto& s : in_) for (auto& p : s) p.clear();
        for (auto& t : thin_) t.reset();
        tone_.clear(); drift_.clear(); phase_ = turn_ = wave_ = 0.0; noise_ = dsp::Noise (0xC01Du); for (int c = 0; c < 2; ++c) held_[c] = last_[c] = 0.0f; loud_ = 0.0f;
    }
    void settings (bool now) noexcept override
    {
        const bool held = isOn (holdP); const double hz = 1000.0 * value (clockP), decay = held || atMax (decayP) ? kNever : value (decayP), t = 0.01 * value (textureP);
        clock_.set (std::log2 (std::min (hz, 0.92 * fs_) / fs_)); am_.set (0.01 * value (amP)); open_.set (held ? 0.0 : 1.0); grain_.set (t);
        for (int k = 0; k < 4; ++k) { keep_[k] = (float) fading (kLength[k] + kInner[k], decay, std::min (hz, 0.92 * fs_)); dull_[k].k = held ? 1.0f : (float) between (0.93, 0.45, t); }
        unit_ = (float) std::exp2 (-13.0 + 7.0 * t); wall_ = (float) between (0.6, 5.0, t); tone_.set (value (toneP), 0.8, now);
        if (! held || now) trim (1.15 * evened (1600.0 / hz, value (decayP)));
        mix (value (mixP), dsp::dbToGain (value (levelP)));
        trails (isOn (trailsP), decay >= kNever ? kNever : 1.6 * decay + 0.5);
        for (int b = 0; b < kBands; ++b) show (b, decay >= kNever ? kNever : decay);
        if (now) { clock_.snap(); for (auto* g : { &am_, &open_, &grain_ }) g->snap(); }
    }
    void tick() noexcept override
    {
        clock_.tick(); for (auto* g : { &am_, &open_, &grain_ }) g->tick();
        tone_.tick(); drift_.tick (0.23, fs_);
        const double hz = value (rateP), f = 0.01 * value (fmP); turn_ += hz * kGrid / fs_; turn_ -= std::floor (turn_);
        // Up to a fifth at slow rates; in the audio range it becomes a second voice.
        const double shake = 0.45 * f * f * std::sin (2.0 * kPi * turn_) + 0.07 * f * drift_.at[0], want = std::min (0.95, std::exp2 (clock_.end() + shake));
        slope_ = (want - speed_) / kGrid; if (speed_ <= 0.0) { speed_ = want; slope_ = 0.0; }
        const double wave = 0.5 - 0.5 * std::sin (2.0 * kPi * (turn_ * 1.0 + 0.25)); amStep_ = (wave - wave_) / kGrid;
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float o = open_.next(), x[2] { o * (float) thin_[0].high (l[i]), o * (float) thin_[1].high (r[i]) };
            speed_ += slope_; phase_ += speed_; float y[2] { held_[0], held_[1] };
            if (phase_ >= 1.0)
            {
                phase_ -= 1.0; const auto late = (float) (phase_ / speed_);  // the step begins between two samples; the mean over the sample keeps it from folding again
                core (x[0], x[1]); for (int c = 0; c < 2; ++c) y[c] += late * (held_[c] - y[c]);
            }
            wave_ += amStep_; const float a = am_.next(), left = 1.0f - a * (float) wave_, right = 1.0f - a * (float) (0.8 * wave_ + 0.2 * (1.0 - wave_));
            outL[i] = left * 0.5f * (y[0] + last_[0]); outR[i] = right * 0.5f * (y[1] + last_[1]); last_[0] = y[0]; last_[1] = y[1];
        }
        tone_.process (outL, outR, n, Tone::Kind::low);
    }
private:
    void core (float l, float r) noexcept
    {
        float x[2] { l, r }, v[4]; for (int c = 0; c < 2; ++c) for (auto& p : in_[c]) x[c] = p.run (x[c], 0.6f);
        for (int k = 0; k < 4; ++k) v[k] = keep_[k] * inner_[k].run (dull_[k].run (line_[k].at (kLength[k])), 0.52f);
        const float a = v[0] + v[1], b = v[0] - v[1], c = v[2] + v[3], d = v[2] - v[3];
        const auto wall = [this] (float z) { return tame (wall_ * z) / wall_; };
        line_[0].write (wall (0.5f * (a + c) + 0.7f * x[0])); line_[1].write (wall (0.5f * (b + d) + 0.7f * x[1])); line_[2].write (wall (0.5f * (a - c) + 0.4f * (x[0] - x[1]))); line_[3].write (wall (0.5f * (b - d) - 0.5f * (x[0] + x[1])));
        const float t = grain_.end(); loud_ += 0.002f * (std::abs (v[0]) - loud_);
        const float grit = 0.35f * t * t * loud_; float w[2] { v[0] + 0.8f * v[2] - 0.4f * v[3], v[1] - 0.8f * v[3] + 0.4f * v[2] };
        for (int k = 0; k < 2; ++k) held_[k] = unit_ * std::trunc ((w[k] + grit * (float) noise_.next()) / unit_);
    }
    Ring line_[4];
    Pass inner_[4], in_[2][2];
    Dull dull_[4];
    Sways<1> drift_;
    Tone tone_;
    Glide clock_, am_, open_, grain_;
    dsp::OnePole thin_[2];
    dsp::Noise noise_;
    float keep_[4] {}, held_[2] {}, last_[2] {}, unit_ = 0.001f, wall_ = 1.0f, loud_ = 0.0f;
    double phase_ = 0.0, turn_ = 0.0, speed_ = 0.0, slope_ = 0.0, wave_ = 0.0, amStep_ = 0.0;
};
} // namespace

void addColdClock (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.cold-clock"; i.name = "Cold Clock"; i.reference = "Pladask Elektrisk Draume";
    i.note = "A reverb on a slow clock of its own, with no filter to hide it: highs fold back, the steps are heard, and shaking the clock bends length, colour and pitch together. "
             "Our own design after the published knobs; what is behind them is not published in detail and is our reading.";
    i.params = { logParam ("decay", "Decay", Unit::seconds, 0.4f, 40, 7), logParam ("clock", "Clock (kHz)", Unit::none, 1.5f, 40, 11), percent ("fm", "FM", 32), percent ("am", "AM", 30), percent ("texture", "Texture", 40), percent ("mix", "Mix", 52),
                 logParam ("tone", "Tone", Unit::hertz, 400, 16000, 6500), logParam ("rate", "Rate", Unit::hertz, 0.05f, 80, 0.45f, true), toggle ("hold", "Hold"), outLevel(), tailSwitch() };
    addBlock<ColdClock> (r, i);
}
} // namespace mr::reverb
