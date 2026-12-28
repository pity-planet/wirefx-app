// The room around TephraEngine: volts, four times the rate, smooth knobs, stereo.
#include "TephraDistortion.h"

namespace mr::drive
{
namespace
{
class TephraDistortion : public Effect
{
public:
    explicit TephraDistortion (const EffectInfo& info) { for (size_t i = 0; i < value_.size(); ++i) value_[i] = info.params[i].def; }

    void prepare (double sampleRate, int) override
    {
        for (auto& o : over_) o.setFactor (4);
        for (auto& c : couple_) c.set (sampleRate, 2.0);
        for (auto& s : smooth_) s.prepare (sampleRate / kLook, 12.0);
        engine_.prepare (sampleRate * 4.0);
        reset();
    }
    void reset() noexcept override
    {
        look (true);
        for (auto& s : state_) engine_.settle (s);
        for (auto& o : over_) o.reset();
        for (auto& c : couple_) c.reset();
        count_ = 0; stereo_ = false;
    }
    void setParameter (int index, float value) noexcept override { if (index >= 0 && (size_t) index < value_.size() && std::isfinite (value)) value_[(size_t) index] = value; }
    double tailSeconds() const noexcept override { return 0.6; }

    void process (Block& b) noexcept override
    {
        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
        if (! same && ! stereo_) { state_[1] = state_[0]; over_[1] = over_[0]; couple_[1] = couple_[0]; }
        stereo_ = ! same;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--count_ <= 0) { count_ = kLook; look (false); }
            const float l = channel (0, b.left[i]), r = stereo_ ? channel (1, b.right[i]) : l;
            b.left[i] = l; b.right[i] = r;
        }
    }

private:
    static constexpr int kLook = 16;              // samples between two looks at the knobs

    float channel (int c, float x) noexcept
    {
        const double volts = (std::abs (x) < 32.0f ? x : x > 0.0f ? 32.0f : x < 0.0f ? -32.0f : 0.0f) * kFullScaleVolts;       // and nothing for what is not a number
        auto& s = state_[c];
        return (float) (couple_[c].high (over_[c].process (volts, [&] (double v) { return engine_.run (s, v); })) / kFullScaleVolts);
    }
    void look (bool snap) noexcept
    {
        bool moved = snap; std::array<double, TephraEngine::numKnobs> share {};
        for (size_t i = 0; i < value_.size(); ++i)
        {
            auto& s = smooth_[i]; s.set (value_[i]);
            if (snap) s.snap (s.target()); else if (s.moving()) { s.next(); moved = true; }
            share[i] = s.value() / 10.0;
        }
        if (moved) engine_.knobs (share);
        for (int c = 0; c < 2; ++c) if (! engine_.tidy (state_[c])) { engine_.settle (state_[c]); over_[c].reset(); couple_[c].reset(); }
    }

    TephraEngine engine_;
    TephraEngine::State state_[2] {};
    dsp::Oversampler over_[2];
    dsp::OnePole couple_[2];                      // the coupling capacitor of whatever comes next
    dsp::Smoother smooth_[TephraEngine::numKnobs];
    std::array<float, TephraEngine::numKnobs> value_ {};
    int count_ = 0;
    bool stereo_ = false;
};
} // namespace

void addTephraDistortion (Registry& r)
{
    EffectInfo i;
    i.id = "drive.tephra"; i.name = "Tephra Distortion"; i.category = "Drive"; i.reference = "Friedman BE-OD"; i.method = Method::circuit;
    i.note = "Seven op-amp stages and three clippers in a row, solved from the values of a published trace: LEDs in the loop of the gain stage, pairs of silicon diodes in the loop of the next, LEDs across the signal behind the third. "
             "Tight cuts the bass before the first of them, Presence the highs before the last. Gain Trim is the trimmer inside the original. "
             "The op-amps are ideal up to the ends of their supply, and the last one is taken as the follower it is without the middle control of its sister pedal.";
    const auto knob = [&] (const char* id, const char* name, float def) { i.params.push_back ({ id, name, mr::Unit::none, 0.0f, 10.0f, def }); };
    knob ("volume", "Volume", 2.0f); knob ("gain", "Gain", 1.5f); knob ("tight", "Tight", 4.0f); knob ("bass", "Bass", 5.0f); knob ("treble", "Treble", 5.0f); knob ("presence", "Presence", 5.0f); knob ("trim", "Gain Trim", 5.0f);
    [[maybe_unused]] const bool added = r.add ({ i, [i] { return std::make_unique<TephraDistortion> (i); } });
}
} // namespace mr::drive
