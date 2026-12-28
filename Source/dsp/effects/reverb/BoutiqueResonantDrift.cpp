// Resonant Drift: one endless corridor of all-passes with a singing filter at its end.
//
//   left  -> (+) -> pass 1 .. pass 5 -> (+) -> pass 6 .. pass 10 -> line -> loss --+
//             ^                          ^ right                                   |
//             +--------------------------------------------------------------------+
//   sides: every other doorway -> resonant low-pass and band-pass -> out
//   one slow hand, Rate and Warp, bends the corridor and sweeps the filter
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

class ResonantDrift : public ReverbBlock
{
public:
    enum { decayP, darknessP, freqP, warpP, rateP, mixP, resonanceP, spreadP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr int kPasses = 10;
    static constexpr double kMs[kPasses] { 17.3, 43.7, 29.9, 71.3, 37.1, 97.9, 23.3, 59.3, 83.1, 113.7 }, kLineMs = 141.3;

protected:
    void build() override
    {
        for (int i = 0; i < kPasses; ++i) { pass_[i].prepare (0.001 * kMs[i] * fs_ + 0.007 * fs_ + 16.0); length_[i] = prime (0.001 * kMs[i] * fs_); pass_[i].length (length_[i]); }
        line_.prepare (0.001 * kLineMs * fs_ + 8.0); round_ = prime (0.001 * kLineMs * fs_);
        low_.prepare (fs_); band_.prepare (fs_); warp_.prepare (fs_, 60.0); dark_.prepare (fs_, 40.0); sing_.prepare (fs_, 30.0);
        for (auto& t : thin_) t.set (fs_, 80.0);
    }
    void clear() noexcept override
    {
        for (int i = 0; i < kPasses; ++i) { pass_[i].clear(); place_[i].jump (length_[i]); }
        line_.clear(); low_.clear(); band_.clear(); drift_ = 0.0; dull_.s = 0.0f;
        for (auto& t : thin_) t.reset();
    }
    void settings (bool now) noexcept override
    {
        const double decay = atMax (decayP) ? kNever : value (decayP), res = 0.01 * value (resonanceP);
        warp_.set (0.01 * value (warpP)); dark_.set (between (12000.0, 700.0, 0.01 * value (darknessP))); sing_.set (0.35 + 0.65 * res);
        low_.set (value (freqP), between (0.8, 9.0, res), now); band_.set (value (freqP), between (2.0, 16.0, res), now);
        double all = round_; for (int n : length_) all += n;
        keep_ = (float) fading (all, decay, fs_);
        trim (kTrim * std::pow (evened (all / fs_, value (decayP)), 0.8)); mix (value (mixP), dsp::dbToGain (value (levelP)));
        trails (isOn (trailsP), decay >= kNever ? kNever : decay + 1.2);
        for (int b = 0; b < kBands; ++b) show (b, decay >= kNever ? kNever : decay / (1.0 + 0.3 * std::pow (kBandHz[b] / dark_.goal(), 2.0)));
        if (now) { warp_.snap(); dark_.snap(); sing_.snap(); }
    }
    void tick() noexcept override
    {
        warp_.tick(); dark_.tick(); sing_.tick();
        const double hz = value (rateP), w = warp_.end(); drift_ += hz * kGrid / fs_; drift_ -= std::floor (drift_);
        const auto wave = [this] (double shift) { return std::sin (2.0 * kPi * (drift_ + shift)); };
        // All moved doorways together bend the pitch by a good quarter tone at most, whatever the rate.
        const double reach = std::min (0.0032, 0.0042 * w / hz) * w * fs_ + 0.00015 * fs_;
        for (int i = 1; i < kPasses; i += 2) place_[i].aim (length_[i] + reach * (1.0 + wave (0.21 * i)));
        const double side = 0.0025 * value (spreadP), sweep = 1.9 * w;
        low_.push (sweep * wave (0.0), sweep * wave (side)); band_.push (sweep * wave (0.0) + 0.58, sweep * wave (side) + 0.58);
        low_.tick(); band_.tick(); dull_.k = (float) Dull::of (dark_.end(), fs_);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float bl[kGrid], br[kGrid];
        for (int i = 0; i < n; ++i)
        {
            float v = keep_ * dull_.run (line_.at (round_)) + 0.8f * (float) thin_[0].high (l[i]), y[2] {};
            for (int k = 0; k < kPasses; ++k)
            {
                if (k == 5) v += 0.8f * (float) thin_[1].high (r[i]);
                v = (k & 1) ? pass_[k].run (v, 0.6f, place_[k].next()) : pass_[k].run (v, -0.62f);
                y[k & 1] += (k & 2) ? -v : v;
            }
            line_.write (v); outL[i] = bl[i] = 0.5f * y[0]; outR[i] = br[i] = 0.5f * y[1];
        }
        low_.process (outL, outR, n, Tone::Kind::low); band_.process (bl, br, n, Tone::Kind::band);
        for (int i = 0; i < n; ++i) { const float s = sing_.next(); outL[i] = (1.1f - 0.75f * s) * outL[i] + 2.2f * s * bl[i]; outR[i] = (1.1f - 0.75f * s) * outR[i] + 2.2f * s * br[i]; }
    }
private:
    static constexpr double kTrim = 1.0;
    Pass pass_[kPasses];
    Ring line_;
    Mover place_[kPasses];
    Dull dull_;
    Tone low_, band_;
    Glide warp_, dark_, sing_;
    dsp::OnePole thin_[2];
    int length_[kPasses] {}, round_ = 0;
    float keep_ = 0.0f;
    double drift_ = 0.0;
};
} // namespace

void addResonantDrift (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.resonant-drift"; i.name = "Resonant Drift"; i.reference = "EarthQuaker Devices Transmisser";
    i.note = "A very long reverb, one loop of ten all-passes, that is heard through a resonant filter; Warp and Rate bend the tail and sweep the filter together. Resonance and Spread are additions. "
             "Our own design after the published controls and behaviour.";
    i.params = { logParam ("decay", "Decay", Unit::seconds, 2, 60, 16), percent ("darkness", "Darkness", 35), logParam ("freq", "Freq", Unit::hertz, 90, 6000, 720), percent ("warp", "Warp", 55),
                 logParam ("rate", "Rate", Unit::hertz, 0.05f, 10, 0.33f, true), percent ("mix", "Mix", 52), percent ("resonance", "Resonance", 60), percent ("spread", "Spread", 60), outLevel(), tailSwitch() };
    addBlock<ResonantDrift> (r, i);
}
} // namespace mr::reverb
