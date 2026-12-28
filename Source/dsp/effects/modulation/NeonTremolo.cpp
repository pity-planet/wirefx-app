// Tremolo of the American combo amplifiers: a valve oscillator lights a neon lamp
// for a part of each cycle, and a photocell behind it shorts the signal.
#include "Modulation.h"
#include "Neon.h"

#include <complex>

namespace mr::modulation
{
namespace
{
void describe (circuit::Circuit& c, double speedOhms)
{
    const circuit::TriodeModel valve {};
    c.input ("kick");                                     // starts the oscillation
    c.supply ("b", "0", 415.0);
    c.R ("b", "p", 220.0e3);
    c.triode ("p", "g", "k", valve);
    c.R ("k", "0", 2.7e3);     c.C ("k", "0", 25.0e-6);
    c.C ("p", "n1", 20.0e-9);  c.R ("n1", "0", speedOhms);
    c.C ("n1", "n2", 10.0e-9); c.R ("n2", "0", 1.0e6);
    c.C ("n2", "g", 10.0e-9);  c.R ("g", "kick", 1.0e6);
    c.triode ("q", "n2", "h", valve);                     // lamp driver, biased by its own peaks
    c.R ("h", "0", 100.0e3);   c.C ("h", "0", 25.0e-6);
    c.R ("b", "q", 10.0e6);
    c.R ("b", "a", 100.0e3);   c.diode ("a", "d", {}); c.supply ("d", "q", 60.0);
    c.output ("a"); c.output ("p"); c.output ("k"); c.output ("h"); c.output ("q");
}

void solve (NeonCycle& cycle, size_t end, double speedOhms)
{
    constexpr double rate = 2000.0;
    circuit::Circuit c;
    describe (c, speedOhms);
    [[maybe_unused]] const bool ok = c.prepare (rate);
    assert (ok);
    constexpr int kSettle = (int) (12.0 * rate), kKeep = (int) (1.0 * rate);
    std::vector<double> lamp, plate;
    NeonCycle::Volts& v = cycle.volts[end];
    for (int i = 0; i < kSettle + kKeep; ++i)
    {
        c.process (i < 20 ? 1.0 : 0.0);
        if (i >= kSettle) { lamp.push_back ((415.0 - c.out (0)) / 100.0); plate.push_back (c.out (1));
                            v.plate += c.out (1) / kKeep; v.cathode += c.out (2) / kKeep; v.driverCathode += c.out (3) / kKeep; v.driverPlate += c.out (4) / kKeep; }
    }
    // From one downward crossing of the mean to the next but as many as there are.
    double mean = 0.0;
    for (double p : plate) mean += p / (double) plate.size();
    std::vector<double> crossing;
    for (size_t i = 1; i < plate.size(); ++i)
        if (plate[i - 1] >= mean && plate[i] < mean) crossing.push_back ((double) i - 1.0 + (plate[i - 1] - mean) / (plate[i - 1] - plate[i]));
    assert (crossing.size() >= 2);
    const double from = crossing[0], length = (crossing.back() - from) / (double) (crossing.size() - 1);
    cycle.hertz[end] = rate / length;
    for (int k = 0; k <= NeonCycle::kPoints; ++k)
    {
        const double x = from + length * k / NeonCycle::kPoints; const size_t i = (size_t) x; const double f = x - (double) i;
        cycle.milliamps[end][(size_t) k] = std::max (0.0, lamp[i] + f * (lamp[i + 1] - lamp[i]));
    }
}
} // namespace

const NeonCycle& neonCycle()
{
    static const NeonCycle solved = [] { NeonCycle c; solve (c, 0, 3.1e6); solve (c, 1, 100.0e3); return c; }();
    return solved;
}

namespace
{
// Speed of the oscillator from the phase of its ladder, 48k of source resistance.
double ladderHz (double speedOhms) noexcept
{
    double low = 0.5, high = 50.0;
    for (int k = 0; k < 40; ++k)
    {
        const double f = std::sqrt (low * high);
        const std::complex<double> s (0.0, 2.0 * kPi * f), z1 = 1.0 / (s * 20.0e-9) + 48.0e3, z2 = 1.0 / (s * 10.0e-9);
        // From the grid backwards: voltages and currents for one volt at the grid.
        const std::complex<double> i3 = 1.0e-6, v2 = 1.0 + z2 * i3, i2 = i3 + v2 * 1.0e-6, v1 = v2 + z2 * i2, i1 = i2 + v1 / speedOhms, v0 = v1 + z1 * i1;
        (v0.imag() > 0.0 ? low : high) = f; // too slow while the three leads make more than half a turn
    }
    return std::sqrt (low * high);
}

class NeonTremolo : public ModEffect
{
public:
    enum Param { speed, intensity, level, shape, follow, mix, spread, notes };
    explicit NeonTremolo (const EffectInfo& i) : ModEffect (i, 2) {}

private:
    static constexpr double kSource = 38.0e3, kPot = 50.0e3; // last preamp stage, INTENSITY

    void build() override
    {
        cycle_ = &neonCycle();
        peak_ = 1.0e-6;
        for (double v : cycle_->milliamps[1]) peak_ = std::max (peak_, v);
        speeds_.fill (0.0, 1.0, [] (double x) { return ladderHz (100.0e3 + speedPot (3.0e6, x)); });
        for (auto& c : cell_) c.prepare (fs(), 0.002, 0.050);
        turn_.prepare (fs()); player_.prepare (fs());
        traceValve();
        for (auto& s : stage_) { s.over.setFactor (factor()); s.flat.set (fs(), 20.0); }
        for (auto& c : coupling_) c.set (fs(), 1.0 / (2.0 * kPi * (kSource + kPot) * 0.1e-6));
    }
    void clear() noexcept override
    {
        turn_.reset(); player_.reset();
        for (size_t s = 0; s < 2; ++s) { cell_[s].snap (steady ((double) s * offset_)); coupling_[s].reset(); stage_[s].over.reset(); stage_[s].flat.reset(); }
    }
    void unlink() noexcept override { cell_[1] = cell_[0]; coupling_[1] = coupling_[0]; stage_[1] = stage_[0]; }
    // The valve in front of the cell, 100k in its plate and 1.5k under its cathode: what it adds
    // to a signal, as a share of its gain. Off the audio thread.
    void traceValve()
    {
        const auto stage = [] (circuit::Circuit& c) { c.supply ("b", "0", 270.0); c.R ("b", "p", 100.0e3); c.triode ("p", "g", "k", {}); };
        circuit::Circuit rest;
        stage (rest); rest.R ("g", "0", 1.0e6); rest.R ("k", "0", 1.5e3); rest.output ("k");
        [[maybe_unused]] const bool ok = rest.prepare (48000.0);
        assert (ok);
        rest.process (0.0);
        circuit::Circuit c;
        c.input ("s"); stage (c); c.R ("s", "g", 68.0e3);
        c.supply ("k", "0", rest.out (0));                   // held by its 25 uF
        c.R ("p", "0", 180.0e3); c.output ("p");
        Curve plate;
        traceStage<1> (c, -6.0, 6.0, { &plate });
        const double gain = (plate (0.05) - plate (-0.05)) / 0.1;
        added_.fill (-6.0, 6.0, [&] (double v) { return plate (v) / gain - v; });
    }
    struct Stage { dsp::Oversampler over; dsp::OnePole flat; };
    double drive (Stage& s, double x) noexcept { return x + s.flat.high (s.over.process (x, [this] (double v) noexcept { return added_ (std::clamp (kPush * v, -6.0, 6.0)) / kPush; })); }
    static constexpr double kPush = 1.3;                     // volts at its grid for one at the block's input
    std::array<Stage, 2> stage_;
    Curve added_;

    bool mayLink() const noexcept override { return target (spread) == 0.0f; }
    void dials() noexcept override
    {
        position_ = value (speed) / 10.0;
        turn_.setHz (sweepHz (notes, speeds_ (position_), 0.05, 20.0));
        tap_ = taperFraction (Taper::reverseAudio, value (intensity) / 10.0);
        square_ = value (shape) / 100.0; chase_ = value (follow) / 100.0;
        offset_ = value (spread) / 360.0;
        to (wet_, value (mix) / 100.0); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    // Photocell once it has caught up with the lamp: 2.5k in full light, an assumed law.
    double steady (double offset) const noexcept
    {
        const double p = turn_.at (offset);
        const double light = cycle_->at (p, position_) / peak_ * (1.0 - square_) + square_ * (p < 0.5 ? 1.0 : 0.0);
        return 2.5e3 / (std::pow (std::max (light, 0.0), 0.8) + 2.5e-4);
    }
    // The pot lies across the signal, its wiper goes to ground through the cell.
    double gain (double cell) const noexcept
    {
        const double low = tap_ * kPot + 1.0, z = (1.0 - tap_) * kPot + low * cell / (low + cell);
        return z / (kSource + z) * (kSource + kPot) / kPot;
    }
    void frame (double& l, double& r) noexcept override
    {
        const double wet = wet_.next(), level = level_.next(), faster = player_.factor (std::max (std::abs (l), std::abs (r)), chase_);
        const double a = 1.0 + wet * (gain (cell_[0].next (steady (0.0))) - 1.0);
        l = level * a * coupling_[0].high (l + wet * (drive (stage_[0], l) - l));
        if (linked()) r = l;
        else r = level * (1.0 + wet * (gain (cell_[1].next (steady (offset_))) - 1.0)) * coupling_[1].high (r + wet * (drive (stage_[1], r) - r));
        turn_.advance (faster);
    }

    const NeonCycle* cycle_ = nullptr;
    Curve speeds_;
    std::array<Photocell, 2> cell_;
    std::array<dsp::OnePole, 2> coupling_;
    LevelFollower player_;
    Phase turn_;
    Ramp wet_, level_;
    double position_ = 0.5, tap_ = 0.5, square_ = 0.0, chase_ = 0.0, offset_ = 0.0, peak_ = 1.0;
};
} // namespace

void addNeonTremolo (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.neon-tremolo";
    i.name = "Neon Tremolo";
    i.reference = "Fender Deluxe Reverb AB763 tremolo";
    i.method = Method::circuit;
    i.note = "The wave of the light is solved from the netlist of oscillator, driver and neon lamp, the speed from the phase of the ladder, the volume from the Intensity pot and its surroundings. "
             "The lamp is a fixed 60 V drop; the photocell's 2.5k in full light and its reaction times are typical values, not measured ones. Of the amplifier only the valve in front of the cell is there, solved from its parts and driven as with the volume half up. "
             "Level, Shape, Follow, Mix, Spread and Note are additions.";
    i.params = {
        speedKnob ("speed", "Speed", 5.0f),
        knob ("intensity", "Intensity", 8.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 2.0f),
        percent ("shape", "Shape", 0.0f),
        percent ("follow", "Follow", 0.0f),
        percent ("mix", "Mix", 100.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<NeonTremolo> (r, i);
}
} // namespace mr::modulation
