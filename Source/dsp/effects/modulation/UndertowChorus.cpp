// Chorus whose delay in the middle of the sweep is a knob: tight at one end, noisy and far
// out of tune at the other. One more knob goes from dry over chorus to vibrato.
#include "Bucket.h"
#include "SweptPedal.h"
#include "Voices.h"

namespace mr::modulation
{
namespace
{
struct UndertowControl { double clock, dry, wet; };

struct UndertowVoice
{
    static constexpr double kInto = 0.4;                      // of the signal into a line on 5 V

    void prepare (double rate, int side)
    {
        *this = UndertowVoice();
        input.set (rate, 10.0); lift.set (rate, 1800.0); drop.set (rate, 1800.0);
        for (size_t i = 0; i < 2; ++i) { const double q = i == 0 ? 0.541 : 1.307; before[i].lowpass (rate, 6800.0, q); after[i].lowpass (rate, 6800.0, q); }
        line.prepare ({ 1024, 0.93, 0.2e-3 }, rate, 0x1A11u + (uint32_t) side);
    }
    void reset() noexcept { input.reset(); lift.reset(); drop.reset(); for (auto& f : before) f.reset(); for (auto& f : after) f.reset(); line.reset(); }
    double run (double x, const UndertowControl& c) noexcept
    {
        const double in = rail (input.high (x), 3.6);
        const double lifted = in + 1.2 * lift.high (in);
        const double out = after[1].process (after[0].process (line.process (kInto * before[1].process (before[0].process (lifted)), c.clock))) / kInto;
        const double wet = out - 1.2 / 2.2 * drop.high (out);
        return rail (c.dry * in + c.wet * wet, 3.6);
    }
    dsp::OnePole input, lift, drop;
    std::array<dsp::Biquad, 2> before, after;
    Bucket line;
};

class UndertowChorus : public SweptPedal<UndertowVoice, UndertowControl>
{
public:
    enum Param { rate_, depth, lag, blend, shape, level, spread, notes };
    explicit UndertowChorus (const EffectInfo& i) : SweptPedal (i, { blend, level, spread, notes }) {}

private:
    void build() override { SweptPedal::build(); for (auto& w : wave_) w.prepare (fs()); middle_.seconds (fs(), 0.060); half_.seconds (fs(), 0.040); }
    void panel() noexcept override
    {
        const double hz = 0.1 * std::pow (90.0, value (rate_) / 10.0);
        speed (hz, 0.05, 20.0);
        middleTo_ = std::log (2.5e-3) + 0.208 * value (lag);  // to 20 ms
        halfTo_ = 0.055 * value (depth) / (1.0 + hertz() / 2.5);
    }
    void clear() noexcept override { middle_.snap (middleTo_); half_.snap (halfTo_); for (auto& w : wave_) w.snap (1 - picked (shape)); SweptPedal::clear(); }
    double clockNow (size_t s, double p) const noexcept { return 512.0 * std::exp (-middle_.value() - half_.value() * wave_[s] (p)); }
    void start (size_t s, double p) noexcept override { clock_[s] = clockNow (s, p); }
    void move (size_t s, double p) noexcept override
    {
        if (s == 0) { middle_.next (middleTo_); half_.next (halfTo_); }
        wave_[s].step (1 - picked (shape));
        clock_[s] = clockNow (s, p);
    }
    UndertowControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_, wetNow_ }; }

    std::array<parts::Waver, 2> wave_;
    std::array<double, 2> clock_ { 1.0e5, 1.0e5 };
    Lag middle_, half_;
    double middleTo_ = -5.0, halfTo_ = 0.0;
};
} // namespace

void addUndertowChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.undertow-chorus";
    i.name = "Undertow Chorus";
    i.reference = "Walrus Audio Julia";
    i.method = Method::behavioural;
    i.note = "No schematic was found. The manual gives what the knobs do: Lag is the delay the sweep turns around, D-C-V goes from dry over equal parts to the wet sound alone, the wave is a sine or a triangle, and the longest Lag is noisy. "
             "The rest is ours: a 1024-stage delay line on 5 V with the figures of its data sheet, 2.5 to 20 ms, 0.1 to 9 Hz, a sweep in proportion to the delay that narrows when it is fast, and filters at 6.8 kHz. "
             "Level, Spread and Note are additions.";
    i.params = {
        speedKnob ("rate", "Rate", 4.0f),
        knob ("depth", "Depth", 5.0f),
        knob ("lag", "Lag", 4.0f),
        percent ("blend", "D-C-V", 50.0f),
        choice ("shape", "Shape", { "Sine", "Triangle" }, 0),
        decibels ("level", "Level", -12.0f, 12.0f, -3.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<UndertowChorus> (r, i);
}
} // namespace mr::modulation
