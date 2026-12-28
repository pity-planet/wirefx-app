// Two compressors for one bass: the lows and the highs overlap, and a knob crosses from one to the other.
//
// The manual gives the figures, page 9 and 10 of it; the circuit is not published:
//
//   high pass at 225 Hz and low pass at 900 Hz, both Butterworth with 12 dB per octave, so between them both hear the string. One is turned
//     round, as such a pair wants it: the manual calls the sum flat. At 350 Hz they are equally loud, which makes the low way a little weaker
//   highs    attack 1 ms, decay 70 ms        lows    attack 22 ms, decay 122 ms        both up to 8:1
//   a Compression knob takes the loudness back by itself: the curve turns round the level the pedal is made for, 600 mV. What is softer
//     comes up, with the hiss of an active bass, as the manual warns; at the left nothing happens to the level at all
//   EQ Balance fades from the lows over flat to the highs, and each end is a sound of its own
//   18 volts, 6 V at the input at the most; the second foot switch takes the compression of the highs out
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class BroadCrossingModel
{
public:
    void prepare (double rate) noexcept
    {
        in_.set (rate, 14.0); dull_.set (rate, 11000.0); high_.highpass (rate, 225.0, 1.0 / 1.4); low_.lowpass (rate, 900.0, 1.0 / 1.4);
        const auto part = [rate] (double ms) { return 1.0 - std::exp (-1000.0 / (ms * rate)); };
        way_[0].grip = part (22.0); way_[0].ease = part (122.0); way_[1].grip = part (1.0); way_[1].ease = part (70.0);
        setBalance (0.5); reset();
    }
    void reset() noexcept { in_.reset(); dull_.reset(); high_.reset(); low_.reset(); for (auto& w : way_) { w.level = 0.0; w.last = -1.0; w.gain = fromDb (w.slope * kBelow); w.down = 0.0; } }
    void setIn (double g) noexcept       { drive_ = g; }
    void setOut (double g) noexcept      { level_ = g; }
    void setBalance (double p) noexcept  { share_[0] = 2.0 * (1.0 - p) * kLowShare; share_[1] = -2.0 * p; }
    void setAmount (int k, double p) noexcept { knob_[k] = p; slopes(); }
    void setHighs (bool on) noexcept     { highs_ = on; slopes(); }
    double tick (double volts) noexcept
    {
        const double x = ends (drive_ * in_.high (volts));
        const double y = share_[0] * squeezed (way_[0], low_.process (x)) + share_[1] * squeezed (way_[1], high_.process (x));
        return ends (level_ * dull_.low (y));
    }
    double reduction (int k) const noexcept { return way_[k].down; }
    double reduction() const noexcept       { return std::max (way_[0].down, way_[1].down); }
private:
    // dB against a volt of peak: 600 mV of effective value, and where the curve ends below it. The detector is a mean that leans to the peaks, more so in the quick band:
    // that is why the two do not read the same from one wave.
    static constexpr double kMade[2] { -3.1, -1.7 }, kBelow = 26.0, kLowShare = 0.924 / 0.9887;
    struct Way { double grip = 0.1, ease = 0.01, slope = 0.0, start = -29.0, level = 0.0, last = -1.0, gain = 1.0, down = 0.0; };
    void slopes() noexcept
    {
        for (int k = 0; k < 2; ++k) { way_[k].slope = k == 1 && ! highs_ ? 0.0 : knob_[k] * (1.0 - 1.0 / 8.0); way_[k].last = -1.0; way_[k].start = kMade[k] - kBelow; }
    }
    static double squeezed (Way& w, double x) noexcept
    {
        const double a = std::abs (x); w.level += (a > w.level ? w.grip : w.ease) * (a - w.level);
        // A new gain when the level has moved by a two-hundredth of a dB.
        if (std::abs (w.level - w.last) > 0.0006 * w.level)
        {
            w.last = w.level; const double over = std::max (0.0, toDb (w.level) - w.start);
            w.down = w.slope * over; w.gain = fromDb (w.slope * kBelow - w.down);
        }
        return w.gain * x;
    }
    // Op-amps on 18 volts.
    static double ends (double x) noexcept { const double a = std::abs (x); return a < 7.6 ? x : std::copysign (7.6 + 0.5 * std::tanh ((a - 7.6) / 0.5), x); }
    dsp::OnePole in_, dull_;
    dsp::Biquad high_, low_;
    Way way_[2];
    double drive_ = 1.0, level_ = 1.0, share_[2] { 1.0, 1.0 }, knob_[2] {};
    bool highs_ = true;
};

class BroadCrossing final : public PedalBlock<BroadCrossingModel>
{
public:
    enum Param { input, lows, highs, balance, output, highOn };
    explicit BroadCrossing (const EffectInfo& info) : PedalBlock (info, { 2, -1, -1, 1500.0, 0.0 }) {}
    void prepare (double fs, int most) override { hasBands (2); PedalBlock::prepare (fs, most); }
    void process (Block& b) noexcept override
    {
        PedalBlock::process (b);
        const double most = readout (0); const auto& m = std::abs (model (1).reduction() - most) < std::abs (model (0).reduction() - most) ? model (1) : model (0);
        show (most, m.reduction (0), m.reduction (1));
    }
protected:
    void control (BroadCrossingModel& m, int index, double x) noexcept override
    {
        switch (index)
        {
            case input:   m.setIn (dsp::dbToGain (-12.0 + 3.0 * x)); break;
            case lows:    m.setAmount (0, 0.1 * x); break;
            case highs:   m.setAmount (1, 0.1 * x); break;
            case balance: m.setBalance (0.1 * x); break;
            case output:  m.setOut (x < 0.01 ? 0.0 : dsp::dbToGain (-30.0 + 4.0 * x)); break;
            default:      m.setHighs (x > 0.5); break;
        }
    }
};
} // namespace

void addBroadCrossing (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.broad-crossing"; i.name = "Broad Crossing"; i.reference = "Trace Elliot SMX Dual Compressor"; i.method = Method::behavioural;
    i.note = "Both compressors after the figures of the manual: highs above 225 Hz with 1 ms and 70 ms, lows below 900 Hz with 22 ms and 122 ms, 12 dB per octave each, up to 8:1. The two overlap, and EQ Balance fades from one to the other with flat in between. "
             "A Compression knob takes the loudness back by itself: soft notes come up, and so does the hiss of an active bass. High Comp Active is the second foot switch. "
             "The circuit is not published: the level round which the curve turns is the nominal one of the manual, where it ends below, the detector, the ranges of Input and Output and the small losses at both ends of the spectrum are ours.";
    i.params = { knob ("input", "Input", 4.5f), knob ("lows", "Low Comp", 5.0f), knob ("highs", "High Comp", 3.5f), knob ("balance", "EQ Balance", 5.0f), knob ("output", "Output", 6.5f), toggle ("highon", "High Comp Active", true) };
    addBlock<BroadCrossing> (r, i);
}
} // namespace mr::dynamics
