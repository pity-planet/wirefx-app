#pragma once
// Frame for the behavioural types that have controls of their own: smooth knobs, silent
// switches, and one channel instead of two while left and right are the same.
//
// A block derives from Desk<Channel>. Channel holds everything that belongs to one side,
// filters with their coefficients included, and can be copied without allocating. The block
// supplies tune(), clear() and run(); what depends on a control is set in tune(), for both
// channels alike.

#include "../../core/Effect.h"
#include "Shapes.h"

#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace mr::drive
{
inline ParamSpec dial (std::string id, std::string name, double min, double max, double def, mr::Unit unit = mr::Unit::none)
{
    return { std::move (id), std::move (name), unit, (float) min, (float) max, (float) def };
}
// A frequency: the geometric mean of the range lies in the middle of the knob.
inline ParamSpec sweep (std::string id, std::string name, double min, double max, double def)
{
    ParamSpec p { std::move (id), std::move (name), mr::Unit::hertz, (float) min, (float) max, (float) def };
    p.skew = (float) (std::log (0.5) / std::log ((std::sqrt (min * max) - min) / (max - min)));
    return p;
}
inline ParamSpec toggle (std::string id, std::string name, bool on) { return { std::move (id), std::move (name), mr::Unit::onOff, 0.0f, 1.0f, on ? 1.0f : 0.0f }; }
inline ParamSpec picker (std::string id, std::string name, int def, std::vector<std::string> words)
{
    ParamSpec p { std::move (id), std::move (name), mr::Unit::choice, 0.0f, (float) words.size() - 1.0f, (float) def };
    p.choices = std::move (words);
    return p;
}
inline EffectInfo behaves (std::string id, std::string name, std::string reference, std::string note, std::vector<ParamSpec> params)
{
    EffectInfo i;
    i.id = std::move (id); i.name = std::move (name); i.category = "Drive"; i.reference = std::move (reference); i.note = std::move (note);
    i.method = Method::behavioural; i.params = std::move (params);
    return i;
}
// The block has a static describe().
template <class T> void enter (Registry& r) { r.add ({ T::describe(), [] { return std::make_unique<T>(); } }); }

// A level control with an audio-like law: silence at 0, 0 dB at `unity`.
inline double levelGain (double knob, double unity) noexcept { const double g = knob / unity; return g * g; }

template <class Channel>
class Desk : public Effect
{
public:
    static constexpr int kInterval = 32;               // samples between two looks at the controls

    explicit Desk (const EffectInfo& info) : unit_ (info.params.size()), smooth_ (info.params.size())
    {
        for (size_t i = 0; i < unit_.size(); ++i) { unit_[i] = info.params[i].unit; smooth_[i].snap (info.params[i].def); }
        picked_.resize (unit_.size());
        for (size_t i = 0; i < unit_.size(); ++i) picked_[i] = (int) std::lround (info.params[i].def);
    }

    void prepare (double sampleRate, int) final
    {
        fs_ = sampleRate;
        for (auto& s : smooth_) s.prepare (sampleRate / kInterval, 12.0);
        fadeOut_ = 1.0 / (0.003 * sampleRate);
        fadeIn_ = 1.0 / (0.008 * sampleRate);
        setUp();
        reset();
    }
    void reset() noexcept final
    {
        for (auto& s : smooth_) s.snap (s.target());
        pick();
        tune (true);
        for (auto& c : channel_) clear (c);
        counter_ = 0; same_ = 1 << 30; fade_ = 1.0;
    }
    // Lists fade out, change and fade in again; everything else, on/off included, glides.
    void setParameter (int index, float value) noexcept final
    {
        const bool list = unit_[(size_t) index] == mr::Unit::choice;
        smooth_[(size_t) index].set (list ? std::round (value) : value);
        changed_ = changed_ || list;
    }

    void process (Block& b) noexcept final
    {
        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
        const bool shared = same_ >= (int) (0.25 * fs_), one = same && shared; // nothing is left of any difference by then
        if (shared && ! same) channel_[1] = channel_[0];
        same_ = same ? std::min (same_ + b.numSamples, 1 << 30) : 0;

        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0)
            {
                counter_ = kInterval;
                for (size_t p = 0; p < smooth_.size(); ++p) if (unit_[p] != mr::Unit::choice) smooth_[p].next();
                tune (false);
            }
            if (changed_ || fade_ < 1.0)
            {
                const bool wrong = changed_ = differs();
                if (wrong && fade_ > 0.0) fade_ = std::max (0.0, fade_ - fadeOut_);
                else if (wrong) { pick(); tune (true); for (auto& c : channel_) clear (c); }
                else fade_ = std::min (1.0, fade_ + fadeIn_);
            }
            // The constant keeps a dying filter from filling the output with subnormal numbers.
            const float l = (float) (fade_ * run (channel_[0], b.left[i]) + 1.0e-20), r = one ? l : (float) (fade_ * run (channel_[1], b.right[i]) + 1.0e-20);
            b.left[i] = l; b.right[i] = r;
        }
    }

protected:
    double rate() const noexcept             { return fs_; }
    double value (int p) const noexcept      { return smooth_[(size_t) p].value(); }     // a knob on its way, or a switch between 0 and 1
    int    picked (int p) const noexcept     { return picked_[(size_t) p]; }             // position of a list
    template <typename Fn> void both (Fn&& fn) noexcept { for (auto& c : channel_) fn (c); }

    virtual void setUp() {}                                // off the audio thread: tables, fixed filters, allocations
    virtual void tune (bool now) noexcept = 0;             // every kInterval samples; `now`: jump instead of gliding
    virtual void clear (Channel&) noexcept = 0;            // forget all sound; after tune()
    virtual double run (Channel&, double x) noexcept = 0;  // one sample

private:
    bool differs() const noexcept { for (size_t p = 0; p < unit_.size(); ++p) if (unit_[p] == mr::Unit::choice && picked_[p] != (int) smooth_[p].target()) return true; return false; }
    void pick() noexcept          { for (size_t p = 0; p < unit_.size(); ++p) { picked_[p] = (int) std::lround (smooth_[p].target()); if (unit_[p] == mr::Unit::choice) smooth_[p].snap (smooth_[p].target()); } }

    std::vector<mr::Unit> unit_;
    std::vector<dsp::Smoother> smooth_;
    std::vector<int> picked_;
    Channel channel_[2];
    double fs_ = 48000.0, fade_ = 1.0, fadeOut_ = 0.01, fadeIn_ = 0.01;
    int counter_ = 0, same_ = 0;
    bool changed_ = false;
};
} // namespace mr::drive
