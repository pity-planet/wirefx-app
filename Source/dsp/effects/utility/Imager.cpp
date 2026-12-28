// Spreads a stereo signal beyond its own width, or makes width from a mono one.
#include "UtilityDsp.h"

namespace mr::utility
{
namespace
{
class FieldWidener : public ParamBlock
{
public:
    enum Param { width, mode, pan, level, method, time };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        line_.prepare ((int) (0.030 * fs) + 4);
        for (auto* g : { &midL_, &midR_, &side_, &comb_, &late_, &left_, &right_ }) g->prepare (fs, 10.0);
        for (auto& t : taps_) t.offset.prepare (fs, 50.0);
        change_.prepare (fs, 30.0);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        for (auto* g : { &midL_, &midR_, &side_, &comb_, &late_, &left_, &right_ }) g->snap();
        line_.reset();
        taps_[now_].ms = value (time);
        aim (taps_[now_]);
        taps_[now_].offset.snap();
        change_.snap (1.0);
    }

    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double l = b.left[i], r = b.right[i], m = 0.5 * (l + r), s = 0.5 * (l - r);
            line_.push (m);

            // Another Time fades over to a second pair of taps. One change at a time.
            if (! change_.moving() && taps_[now_].ms != value (time))
            {
                now_ ^= 1;
                taps_[now_].ms = value (time);
                aim (taps_[now_]);
                taps_[now_].offset.snap();
                change_.snap (0.0); change_.set (1.0);
            }
            const double x = change_.next();
            double echo = echoOf (taps_[now_]), late = lateOf (taps_[now_]);
            if (x < 1.0)
            {
                echo += (1.0 - x) * (echoOf (taps_[now_ ^ 1]) - echo);
                late += (1.0 - x) * (lateOf (taps_[now_ ^ 1]) - late);
            }

            const double wide = side_.next() * s + comb_.next() * echo;
            const double outL = midL_.next() * m + wide, outR = midR_.next() * m - wide + late_.next() * late;
            b.left[i] = (float) (left_.next() * outL);
            b.right[i] = (float) (right_.next() * outR);
        }
    }

    double tailSeconds() const noexcept override { return isOn (mode) ? 0.001 * value (time) : 0.0; }

protected:
    void update (int index) noexcept override
    {
        if (index == pan || index == level)
        {
            const double x = 0.01 * value (pan), k = dsp::dbToGain (value (level));
            left_.set (k * (x > 0.0 ? 1.0 - x : 1.0));
            right_.set (k * (x < 0.0 ? 1.0 + x : 1.0));
            return;
        }
        if (index == time) return;          // process() starts the change

        const double w = 0.01 * value (width);
        beyond_ = std::max (0.0, w - 1.0);
        for (auto& t : taps_) aim (t);
        if (! isOn (mode))
        {
            // Up to 100 % the difference grows, above it the common part is taken away.
            side_.set (std::min (w, 1.0));
            midL_.set (1.0 - 0.75 * beyond_); midR_.set (1.0 - 0.75 * beyond_);
            comb_.set (0.0); late_.set (0.0);
            return;
        }
        side_.set (0.0);
        if (isOn (method))
        {
            // Two combs that fill each other's gaps: their sum is the plain signal.
            const double amount = 0.7 * beyond_, n = 1.0 / std::sqrt (1.0 + amount * amount);
            midL_.set (n); midR_.set (n);
            comb_.set (n * amount); late_.set (0.0);
        }
        else
        {
            midL_.set (1.0); midR_.set (0.0);
            comb_.set (0.0); late_.set (1.0);
        }
    }

private:
    // One value of Time. The offset of the right side follows Width; it comes to
    // rest on whole samples, where reading between samples costs no treble.
    struct Tap { double ms = 12.0; int echo = 0; Glide offset; };

    void aim (Tap& t) noexcept
    {
        const double samples = 0.001 * t.ms * fs_;
        t.echo = (int) std::lround (samples);
        t.offset.set ((double) std::lround (beyond_ * samples));
    }
    double echoOf (const Tap& t) const noexcept { return line_.tap (t.echo); }
    double lateOf (Tap& t) const noexcept
    {
        const double d = t.offset.next();
        if (d < 1.0) return line_.readLinear (d); // the cubic read starts at one sample
        return line_.read (d);
    }

    double fs_ = 48000.0, beyond_ = 0.0;
    dsp::DelayLine line_;
    std::array<Tap, 2> taps_;
    size_t now_ = 0;
    Line change_;
    Glide midL_, midR_, side_, comb_, late_, left_, right_;
};
} // namespace

void addFieldWidener (Registry& r)
{
    EffectInfo i;
    i.id = "utility.imager";
    i.name = "Field Widener";
    i.reference = "Line 6 HX Stereo Imager";
    i.method = Method::behavioural;
    i.note = "The original's algorithm is not published. The controls follow a user's description of it; how width is made from a mono signal, "
             "the largest width and the delay time are our own. Offset turns hollow when both sides are summed to mono, Mono-safe does not.";
    i.params = {
        dial ("width", "Width", Unit::percent, 0.0f, 200.0f, 130.0f),
        choiceParam ("mode", "Mode", { "Stereo In", "Mono In" }, 0),
        dial ("pan", "Pan", Unit::percent, -100.0f, 100.0f, 0.0f),
        dial ("level", "Level", Unit::decibel, -60.0f, 12.0f, 0.0f),
        choiceParam ("method", "Mono Method", { "Offset", "Mono-safe" }, 1),
        dial ("time", "Time", Unit::milliseconds, 1.0f, 30.0f, 12.0f, 0.6f),
    };
    addBlock<FieldWidener> (r, i);
}
} // namespace mr::utility
