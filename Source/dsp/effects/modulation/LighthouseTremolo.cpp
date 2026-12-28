// The large optical tremolo: a preamp with room for a boost, a wave that is round or hard, a
// switch for half the speed, and a photocell that falls dark in its own time.
#include "MoreStages.h"
#include "SweptPedal.h"
#include "Voices.h"

namespace mr::modulation
{
namespace
{
struct LighthouseControl { double pass, dry, wet; };

struct LighthouseVoice
{
    void prepare (double rate, int) { *this = LighthouseVoice(); input.set (rate, 6.0); behind.set (rate, 6.0); }
    void reset() noexcept { input.reset(); behind.reset(); }
    // A transistor preamp on 9 V: the lower half gives in first, and softly.
    static double preamp (double v) noexcept { return v >= 0.0 ? rail (v, 4.2) : 3.4 * soft (v / 3.4); }
    double run (double x, const LighthouseControl& c) noexcept { return behind.high (preamp (input.high (x))) * (c.dry + c.wet * c.pass); }
    dsp::OnePole input, behind;                               // the capacitor behind the preamp: the cell would turn an offset into a thump
};

class LighthouseTremolo : public SweptPedal<LighthouseVoice, LighthouseControl>
{
public:
    enum Param { speed_, amount, volume, wave, range, mix, spread, notes };
    explicit LighthouseTremolo (const EffectInfo& i) : SweptPedal (i, { mix, volume, spread, notes }) {}

private:
    static constexpr double kAhead = 33.0e3;                  // ohms in front of the cell: a guess
    void build() override
    {
        SweptPedal::build();
        for (auto& c : cell_) c.prepare (fs(), 0.006, 0.060, 20.0e3);
        for (auto& e : edge_) e.rise (fs(), 0.004);
        for (auto* l : { &depth_, &hard_ }) l->seconds (fs(), 0.012);
    }
    void panel() noexcept override
    {
        const double full = 0.6 * std::pow (20.0, value (speed_) / 10.0);
        speed (picked (range) == 1 ? 0.5 * full : full, 0.05, 20.0);
        depthTo_ = value (amount) / 10.0; hardTo_ = picked (wave);
        to (in_, dsp::dbToGain (value (volume))); levelTo_ = 1.0;
    }
    void clear() noexcept override { depth_.snap (depthTo_); hard_.snap (hardTo_); SweptPedal::clear(); }
    double light (size_t s, double p) noexcept
    {
        const double round = 0.5 - 0.5 * std::cos (2.0 * kPi * p), square = edge_[s].next (p < 0.5 ? 0.0 : 1.0);
        return round + hard_.value() * (square - round);
    }
    static double steady (double light) noexcept { return std::log (1.2e3 / (std::pow (std::max (light, 0.0), 1.3) + 4.0e-4)); }
    void start (size_t s, double p) noexcept override { edge_[s].snap (p < 0.5 ? 0.0 : 1.0); cell_[s].snap (steady (light (s, p))); move (s, p); }
    void move (size_t s, double p) noexcept override
    {
        if (s == 0) { depth_.next (depthTo_); hard_.next (hardTo_); }
        const double ohms = std::exp (cell_[s].next (steady (light (s, p))));
        pass_[s] = 1.0 - depth_.value() * kAhead / (kAhead + ohms);
    }
    LighthouseControl control (int s) noexcept override { return { pass_[(size_t) s], dryNow_, wetNow_ }; }

    std::array<LitCell, 2> cell_;
    std::array<parts::Edge, 2> edge_;
    std::array<double, 2> pass_ { 1.0, 1.0 };
    Lag depth_, hard_;
    double depthTo_ = 1.0, hardTo_ = 0.0;
};
} // namespace

void addLighthouseTremolo (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.lighthouse-tremolo";
    i.name = "Lighthouse Tremolo";
    i.reference = "Fulltone Supa-Trem";
    i.method = Method::behavioural;
    i.note = "No schematic was found. Published are the photocell in its case, the transistor preamp with about 15 dB to spare, the round or hard wave, the switch for half the speed and the Mix knob for how much of it one hears. "
             "The rest is ours: 33k in front of a cell from 1.2k to 3M that brightens in 6 ms and takes ten times as long to darken, 0.6 to 12 Hz, and a preamp whose lower half gives in first. "
             "Dry Blend, Spread and Note are additions.";
    i.params = {
        speedKnob ("speed", "Speed", 5.0f),
        knob ("amount", "Mix", 8.0f),
        decibels ("volume", "Volume", -15.0f, 15.0f, 9.0f),
        choice ("wave", "Wave", { "Soft", "Hard" }, 0),
        choice ("range", "Range", { "Full", "Half" }, 0),
        percent ("mix", "Dry Blend", 100.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<LighthouseTremolo> (r, i);
}
} // namespace mr::modulation
