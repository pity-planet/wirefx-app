// Two jacks and a switch: chorus from both of them, one with the wet signal upside down, or
// chorus from the first and the plain guitar from the second.
#include "Bucket.h"
#include "SweptPedal.h"
#include "Voices.h"

namespace mr::modulation
{
namespace
{
struct MarinaControl { double clock, dry, wet; };

// No drawing with values was at hand: filters by their corners instead of their parts.
struct MarinaVoice
{
    static constexpr double kSwing = 3.4;                     // op-amps on 9 V
    static constexpr double kIntoLine = 0.5;                  // the delay line runs on 5 V and gets half

    void prepare (double rate, int side)
    {
        *this = MarinaVoice();
        input.set (rate, 7.2);
        lift.set (rate, 420.0, 2300.0); drop.set (rate, 2300.0, 420.0);
        before.lowpass (rate, 7200.0, 0.62); after[0].lowpass (rate, 7200.0, 0.54); after[1].lowpass (rate, 7200.0, 1.31);
        // Data sheet of the 5 V type: 2.5 % distortion at 0.36 V rms, 0.2 mV of noise.
        line.prepare ({ 1024, 0.93, 0.2e-3 }, rate, 0xCE03u + (uint32_t) side);
    }
    void reset() noexcept { input.reset(); lift.reset(); drop.reset(); before.reset(); for (auto& f : after) f.reset(); line.reset(); }
    double run (double x, const MarinaControl& c) noexcept
    {
        const double p = rail (lift.process (input.high (x)), kSwing);
        const double held = line.process (kIntoLine * before.process (p), c.clock) / kIntoLine;
        const double wet = after[1].process (after[0].process (held));
        return drop.process (rail (c.dry * p + c.wet * wet, kSwing));
    }
    // First-order shelf: 0 dB below `from`, up or down at the slope of one pole until `to`.
    struct Shelf
    {
        void set (double rate, double from, double to) noexcept
        {
            const double z = std::tan (kPi * from / rate), p = std::tan (kPi * to / rate), k = p / z;
            b0 = k * (1.0 + z) / (1.0 + p); b1 = -k * (1.0 - z) / (1.0 + p); a1 = -(1.0 - p) / (1.0 + p);
        }
        void reset() noexcept { s = 0.0; }
        double process (double x) noexcept { const double y = b0 * x + s; s = b1 * x - a1 * y + 1.0e-30; return y; }
        double b0 = 1.0, b1 = 0.0, a1 = 0.0, s = 0.0;
    };
    dsp::OnePole input;
    Shelf lift, drop;
    dsp::Biquad before;
    std::array<dsp::Biquad, 2> after;
    Bucket line;
};

class MarinaChorus : public SweptPedal<MarinaVoice, MarinaControl>
{
public:
    enum Param { rate_, depth, mode, output, mix, level, spread, notes };
    explicit MarinaChorus (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}

private:
    void build() override { SweptPedal::build(); for (auto& l : lag_) l.prepare (fs(), 40.0); for (auto& s : side_) s.seconds (fs(), 0.012); }
    void panel() noexcept override
    {
        // Slow even with RATE up, say those who own one: 0.25 to 2.6 Hz.
        speed (0.25 * std::pow (10.4, value (rate_) / 10.0), 0.05, 20.0);
        reach_ = 1.9e-3 * value (depth) / 10.0;
        second_ = picked (output) == 0 ? 1.0 : (picked (mode) == 0 ? -1.0 : 0.0);
    }
    bool mayLink() const noexcept override { return SweptPedal::mayLink() && target (output) == 0.0f && side_[1].value() > 0.9999; }
    void clear() noexcept override { side_[0].snap (1.0); side_[1].snap (second_); SweptPedal::clear(); }
    double seconds (double p) const noexcept { return 5.4e-3 + reach_ * triangle (p); }
    void start (size_t s, double p) noexcept override { lag_[s].snap (seconds (p)); clock_[s] = 512.0 / lag_[s].value(); }
    void move (size_t s, double p) noexcept override { clock_[s] = 512.0 / lag_[s].next (seconds (p)); side_[s].next (s == 0 ? 1.0 : second_); }
    MarinaControl control (int s) noexcept override { return { clock_[(size_t) s], dryNow_, wetNow_ * side_[(size_t) s].value() }; }

    std::array<Lag, 2> lag_, side_;
    std::array<double, 2> clock_ { 1.0e5, 1.0e5 };
    double reach_ = 1.0e-3, second_ = 1.0;
};
} // namespace

void addMarinaChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.marina-chorus";
    i.name = "Marina Chorus";
    i.reference = "BOSS CE-3";
    i.method = Method::behavioural;
    i.note = "No schematic with values was at hand. Known are the 1024-stage delay line on 5 V with its data sheet, the kind of oscillator, the order of the stages and what the two jacks carry in each mode. "
             "The lift and cut of the treble are taken from the model before it; filter corners, 3.5 to 7.3 ms of delay and 0.25 to 2.6 Hz are ours. "
             "Stereo stands for a cable in both jacks: in mode I the right side carries dry minus wet, in mode II only the dry sound. Summed to mono, mode I would leave no chorus, so Output starts at Mono. Output, Mix, Level, Spread and Note are additions.";
    i.params = { speedKnob ("rate", "Rate", 5.0f), knob ("depth", "Depth", 6.0f), choice ("mode", "Mode", { "I", "II" }, 0), choice ("output", "Output", { "Mono", "Stereo" }, 0) };
    addExtras (i.params, -2.5f);
    addBlock<MarinaChorus> (r, i);
}
} // namespace mr::modulation
