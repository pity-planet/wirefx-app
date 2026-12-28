// A triangle, twenty-two times too large for its supply, drives a light behind a photocell:
// a tremolo that fades quickly and then stays on or off for a while.
#include "MoreStages.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
struct PorchlightControl { double cell, tap, dry, wet; };

struct PorchlightVoice
{
    static constexpr double kPot = 50.0e3, kUp = 3.4, kDown = 3.4;     // op-amp on 9 V

    void prepare (double rate, int) { *this = PorchlightVoice(); input.set (rate, 1.0 / (2.0 * kPi * 1.0e6 * 47.0e-9)); output.set (rate, 1.0 / (2.0 * kPi * 40.0e3 * 1.0e-6)); }
    void reset() noexcept { input.reset(); output.reset(); }
    // 1.8k into 100k, and across that the DEPTH pot with the cell below it. The jack sits on
    // the wiper: at the top the cell has 50k in front of it, at the bottom it is the output.
    static double gain (double cell, double tap) noexcept
    {
        const double branch = kPot + cell, z = 100.0e3 * branch / (100.0e3 + branch);
        return z / (1.8e3 + z) * ((1.0 - tap) * kPot + cell) / branch;
    }
    double run (double x, const PorchlightControl& c) noexcept
    {
        const double v = output.high (rail (2.0 * input.high (x), kUp, kDown));
        return v * (0.5 * c.dry + c.wet * gain (c.cell, c.tap));
    }
    dsp::OnePole input, output;
};

class PorchlightTremolo : public SweptPedal<PorchlightVoice, PorchlightControl>
{
public:
    enum Param { speed_, depth, mix, level, spread, notes };
    explicit PorchlightTremolo (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}

private:
    static constexpr double kTriangle = 4.9 * 8.2 / 100.0;    // volts to each side: two zener diodes and a divider
    static constexpr double kTimes = 1.0 + 100.0 / 4.7;       // the amplifier behind it
    static constexpr double kLow = 1.0, kHigh = 8.0, kLight = 1.6, kOhms = 1.5e3; // its reach on 9 V, the diode, 1k and the trimmer

    // Data sheet of the cell: 20k at 1 mA, 600 ohms at 10 mA, 50M in the dark.
    static double steady (double p) noexcept
    {
        const double v = std::clamp (4.5 + kTimes * kTriangle * triangle (p), kLow, kHigh), milliamperes = 1.0e3 * std::max (0.0, v - kLight) / kOhms;
        return std::min (std::log (50.0e6), std::log (20.0e3) - 1.52 * std::log (std::max (milliamperes, 1.0e-4)));
    }
    void build() override
    {
        SweptPedal::build();
        wave_.fill (0.0, 1.0, [] (double p) { return steady (std::clamp (p, 0.0, 1.0)); });
        for (auto& c : cell_) c.prepare (fs(), 0.0025, 0.055, 10.0e3);      // 2.5 ms, and 35 ms back to 100k
        tap_.seconds (fs(), 0.012);
    }
    void panel() noexcept override
    {
        const double ohms = 33.0e3 + speedPot (500.0e3, value (speed_) / 10.0);
        speed (integratorHz (100.0e3, 8.2e3, 1.0, ohms, 4.7e-6), 0.05, 20.0);
        tapTo_ = value (depth) / 10.0;
    }
    void clear() noexcept override { tap_.snap (tapTo_); SweptPedal::clear(); }
    void start (size_t s, double p) noexcept override { cell_[s].snap (wave_ (p)); ohms_[s] = std::exp (cell_[s].logOhms()); }
    void move (size_t s, double p) noexcept override { if (s == 0) tap_.next (tapTo_); ohms_[s] = std::exp (cell_[s].next (wave_ (p))); }
    PorchlightControl control (int s) noexcept override { return { ohms_[(size_t) s], tap_.value(), dryNow_, wetNow_ }; }

    Curve wave_;
    std::array<LitCell, 2> cell_;
    std::array<double, 2> ohms_ { 1.0e6, 1.0e6 };
    Lag tap_;
    double tapTo_ = 0.7;
};
} // namespace

void addPorchlightTremolo (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.porchlight-tremolo";
    i.name = "Porchlight Tremolo";
    i.reference = "Demeter TRM-1 Tremulator";
    i.method = Method::circuit;
    i.note = "The amplifier of two, the Depth pot with the photocell under it, the oscillator between its zener diodes and the amplifier that overdrives the light follow a corrected trace of the pedal. The cell is the one of its data sheet. "
             "The oscillator runs from 1.2 to 20 Hz with a Speed pot of 500k; the trace does not say what it is. The trimmer at the light is taken at 0.5k. "
             "Its loud half is 6 dB above the guitar. Mix, Level, Spread and Note are additions.";
    i.params = { speedKnob ("speed", "Speed", 5.0f), knob ("depth", "Depth", 7.0f) };
    addExtras (i.params, 0.0f, 100.0f);
    addBlock<PorchlightTremolo> (r, i);
}
} // namespace mr::modulation
