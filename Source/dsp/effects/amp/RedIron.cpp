// A-Designs REDDI, the tube direct box: one 6N1P with both halves side by side, one output transformer with their current through it, and one dial.
//
// The makers publish 1 Mohm, 600 ohm, 16 dB, +22 dBu, 20 Hz to 60 kHz, no feedback, 6N1P. Builders have traced and measured one: 169 V behind the supply, 154 V at the plates,
// 220 ohm and 1.84 V at each cathode, so 16.8 mA for both halves; 890 ohm of winding, 3.67 to 1; 300 ohm in each leg of the output, and the dial a rheostat of 1k across the secondary.
//
// So the dial is no volume control behind an amplifier, it is what the tube has to pull. This block is made around that one place, where tube and iron meet, and solves
// it anew at every step:
//
//   tube     current for its grid and its plate. Turned down the dial is a short: the plate can hardly move, the tube has to give all of it as current, and its curve comes out
//            whole, second harmonic first. Turned up it sees a load ten times as large and is nearly straight.
//   iron     the winding keeps volts times seconds. How much current that costs is the curve of the core: straight at first, steep where the iron is full. The current of the
//            tube stands in it all the time, so one side fills first. A low note needs more of it than a high one for the same volts: the lows bend and are held, the rest stays clear.
//   stray    not all of one winding reaches the other: a coil in the way of the highs. Into the short of a dial turned down it takes the top off, into an open one it does not.
//   memory   iron does not come back the way it went. Six small pieces of it stick and slip, each at its own strain, so even a soft low note brings a little third harmonic with it.
//   cathode  220 ohm and a capacitor: a loud stroke moves the working point, and that comes back in some hundredths of a second.
//   supply   a resistor and a capacitor in the way of the same current. Both together are a few tenths of a decibel; what holds a hard stroke is the grid.
//
// Ours: how hot the instrument arrives (2.6 times the volts that the other blocks take full scale for: a bass with a preamplifier of its own), all of the core (its size, its curve, its memory), how much of one winding misses the other, the capacitors, the resistor of the supply, the curve of the tube fitted to its data sheet, a pickup of 10k in front and a line input of 10k behind.
#include "RedIron.h"

#include "Tubes.h"
#include "../../core/CircuitEffect.h"
#include "../../core/Dsp.h"
#include "../drive/Desk.h"

#include <algorithm>
#include <cmath>

namespace mr::amp::iron
{
namespace
{
constexpr double kSupply = 248.0, kFeed = 4700.0, kFeedFarads = 22.0e-6;            // volts in front of the feed resistor: 169 behind it
constexpr double kWinding = 890.0, kTurns = 3.67, kSecondary = 60.0, kLegs = 600.0, kLine = 10.0e3;
constexpr double kStray = 0.08;                                                      // henry between the two windings
constexpr double kCathode = 110.0, kCathodeFarads = 440.0e-6;                      // both halves together
constexpr double kHenry = 60.0, kFull = 1.10;                                      // of the iron while it is straight; volt seconds where it is full
constexpr int kPieces = 6;

struct Side
{
    dsp::Oversampler over;
    double flux = 0.0, volts = 0.0, amps = 0.0, rail = 0.0, under = 0.0, grid = 0.0, gain = 1.0, piece[kPieces] {}; dsp::OnePole rest;
};

class RedIron final : public drive::Desk<Side>
{
    enum { output, trim };
public:
    RedIron() : Desk (describe()) {}
    static EffectInfo describe()
    {
        auto i = drive::behaves ("amp.red-brick", "Red Brick", "A-Designs REDDI tube direct box",
            "One tube with both halves side by side straight into an output transformer, without feedback. Voltages, resistors and the ratio are those that builders have measured in one: 169 V, 220 ohm at each cathode, 890 ohm of winding, 3.67 to 1. Level is a rheostat across the secondary, as in the original, so it is the load and not a volume control behind it: turned down the tube has to work into a short and gets thick, turned up it is open and the iron holds the lowest notes. "
            "The core is ours: its size, its curve, which one side reaches first, and its memory; so are the stray between its windings, the capacitors, the feed of the supply, a bass with a preamplifier of its own in front, which reaches the grid's end on a hard stroke, and a line input behind. The thru jack and the ground lift are left out. Trim is added.",
            { drive::dial ("output", "Level", 0, 10, 2), drive::dial ("level", "Trim", -60, 20, 0, Unit::decibel) });
        i.category = "Amp"; return i;
    }
    double tailSeconds() const noexcept override { return 0.5; }

private:
    struct Amps { double value, byPlate; };
    // Both halves
    Amps tube (double grid, double plate) const noexcept
    {
        const auto& t = *tube_; plate = std::max (plate, 0.01);
        const double root = std::sqrt (t.kvb + plate * plate), x = t.kp * (1.0 / t.mu + grid / root), e = std::exp (std::min (x, 60.0)), soft = x > 60.0 ? x : std::log1p (e), share = e / (1.0 + e);
        const double v = std::max (plate / t.kp * soft, 1.0e-9), amps = 4.0 / t.kg1 * std::pow (v, t.ex);
        return { amps, t.ex * amps / v * (soft / t.kp - plate * plate * share * grid / (root * root * root)) + 1.0e-9 };
    }
    // The current that the core asks for, and how it grows with what it holds
    static Amps core (double flux) noexcept { const double x = flux / kFull, a = x * x, b = a * a * a; return { flux / kHenry * (1.0 + b), (1.0 + 7.0 * b) / kHenry }; }

    void setUp() override
    {
        tube_ = findTube ("6N1P"); step_ = 1.0 / (4.0 * rate()); glide_ = 1.0 - std::exp (-1.0 / (0.004 * rate()));
        double lo = 0.0, hi = 0.05;                                          // at rest: the current that makes its own bias
        for (int k = 0; k < 60; ++k) { const double i = 0.5 * (lo + hi), under = i * kCathode, plate = kSupply - i * (kFeed + kWinding) - under; (tube (-under, plate).value > i ? lo : hi) = i; }
        idle_ = 0.5 * (lo + hi); double a = 0.0, b = 3.0; for (int k = 0; k < 60; ++k) { const double f = 0.5 * (a + b); (core (f).value < idle_ ? a : b) = f; } full_ = 0.5 * (a + b);
        both ([&] (Side& s) { s.over.setFactor (4); s.rest.set (rate(), 2.0); });
    }
    void tune (bool) noexcept override
    {
        const double dial = 1000.0 * circuit::taperFraction (circuit::Taper::audio, 0.1 * value (output)) + 1.0, load = dial * (kLegs + kLine) / (dial + kLegs + kLine);
        across_ = 1.0 / (kTurns * kTurns * (kSecondary + load)); out_ = load / (kSecondary + load) / kTurns * kLine / (kLine + kLegs);
        level_ = kMakeUp * dsp::dbToGain (value (trim)) / (kHot * kFullScaleVolts);
    }
    void clear (Side& s) noexcept override
    {
        s.over.reset(); s.rest.reset(); s.flux = full_; s.volts = 0.0; s.amps = idle_; s.rail = kSupply - idle_ * kFeed; s.under = idle_ * kCathode; s.grid = 0.0; s.gain = level_; for (double& p : s.piece) p = 0.0;
    }
    double run (Side& s, double x) noexcept override
    {
        if (! (std::abs (x) < 100.0)) x = 0.0;
        const double y = s.over.process (kHot * kFullScaleVolts * x, [&] (double in)
        {
            // The grid takes current as soon as it comes near the cathode, and the pickup gives way.
            double grid = std::min (s.grid, in); for (int k = 0; k < 4; ++k) { const double open = std::max (grid - s.under + 0.25, 0.0), root = std::sqrt (open), amps = kGrid * open * root, off = grid - in + kPickup * amps, by = off / (1.0 + kPickup * 1.5 * kGrid * root); grid -= by; if (std::abs (by) < 1.0e-5) break; }
            s.grid = grid;
            // Volts at the core: what the tube gives is what the iron takes and what goes on to the load.
            const double way = kWinding + kStray / step_, kept = s.amps * kStray / step_; double volts = s.volts, low = -400.0, high = 400.0, amps = 0.0;
            for (int k = 0; k < 48; ++k)
            {
                const double flux = s.flux + step_ * volts; auto need = core (flux);
                for (int p = 0; p < kPieces; ++p) { const double strain = s.piece[p] + step_ * volts, held = std::clamp (strain, -slips_[p], slips_[p]); need.value += stiff_[p] * held; if (held == strain) need.byPlate += stiff_[p]; }
                amps = need.value + volts * across_; const double slope = need.byPlate * step_ + across_, plate = s.rail + kept - way * amps - volts - s.under; const auto i = tube (grid - s.under, plate);
                const double off = amps - i.value, by = off / (slope + i.byPlate * (1.0 + way * slope)); (off > 0.0 ? high : low) = volts;
                const double next = volts - by; const double to = next > low && next < high ? next : 0.5 * (low + high); const bool done = std::abs (to - volts) < 1.0e-5; volts = to; if (done) break;
            }
            s.volts = volts; s.amps = amps; s.flux += step_ * volts; for (int p = 0; p < kPieces; ++p) s.piece[p] = std::clamp (s.piece[p] + step_ * volts, -slips_[p], slips_[p]);
            s.rail += step_ * ((kSupply - s.rail) / kFeed - amps) / kFeedFarads; s.under += step_ * (amps - s.under / kCathode) / kCathodeFarads;
            return volts * out_;
        });
        s.gain += glide_ * (level_ - s.gain); return s.rest.high (y) * s.gain;
    }

    static constexpr double kPickup = 11.0e3, kGrid = 1.2e-3, kMakeUp = 0.96, kHot = 2.6;
    static constexpr double slips_[kPieces] { 0.0008, 0.0025, 0.008, 0.03, 0.09, 0.25 }, stiff_[kPieces] { 0.120, 0.060, 0.020, 0.007, 0.004, 0.002 };      // volt seconds; amperes for one of them
    const TubeConstants* tube_ = nullptr; double step_ = 1.0 / 192000.0, idle_ = 0.0168, full_ = 1.0, across_ = 1.0e-4, out_ = 0.2, level_ = 1.0, glide_ = 0.005;
};
} // namespace

void registerRedIron (Registry& r) { r.add ({ RedIron::describe(), [] { return std::make_unique<RedIron>(); } }); }
} // namespace mr::amp::iron
