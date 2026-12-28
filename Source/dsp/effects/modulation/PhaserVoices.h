#pragma once
// The audio paths of the circuit phasers, one struct per pedal, with everything that
// moves handed in from outside. The blocks steer them with their oscillators; the
// tests hold them still and compare them with a nodal solution.

#include "Modulation.h"
#include "Networks.h"
#include "Stages.h"

namespace mr::modulation
{
// --- orange phasers ---------------------------------------------------------------------
struct AmberControl { double gate, dry, wet; bool two = false, regeneration = false; };

struct AmberVoice
{
    static constexpr double kReference = 4.32;     // volts at the op-amps of the four-stage circuit
    static constexpr double kBesideFour = 1.0 / 24.0e3, kBesideTwo = 1.0 / 20.0e3; // resistor beside each channel
    static constexpr double kRegeneration = 10.0 / 24.0; // stage 4 into the inverting input of stage 2
    static constexpr double kSwing = 3.2;

    void prepare (double rate, int)
    {
        *this = AmberVoice();
        input.set (rate, 1.0 / (2.0 * kPi * 480.0e3 * 10.0e-9));
        output.set (rate, 1.0 / (2.0 * kPi * 150.0e3 * 47.0e-9));
        for (auto& s : stage) s.prepare (rate, 47.0e-9);
    }
    void reset() noexcept { input.reset(); output.reset(); for (auto& s : stage) s.reset(); }

    double run (double x, const AmberControl& c) noexcept
    {
        const double in = input.high (x) * 470.0 / 480.0;
        return c.two ? twoStages (in, c) : fourStages (in, c);
    }

    double fourStages (double x, const AmberControl& c) noexcept
    {
        const double dry = rail (x, kSwing);
        const double a = stage[0].runFet (dry, kBesideFour, c.gate);
        double b;
        if (c.regeneration)
        {
            // Stage 2 hears stage 4 without delay. Stages 3 and 4 are taken as straight
            // lines at the present gate voltage to find its output, then run as they are.
            const double g = kBesideFour + FetStage::conductance (c.gate);
            const double s3 = stage[2].slope (g), s4 = stage[3].slope (g);
            const double offset = s4 * stage[2].offset (g) + stage[3].offset (g);
            const double pin = stage[1].fetPin (a, kBesideFour, c.gate);
            stage[1].settle (a, pin);
            b = ((2.0 + kRegeneration) * pin - a - kRegeneration * offset) / (1.0 + kRegeneration * s3 * s4);
        }
        else b = stage[1].runFet (a, kBesideFour, c.gate);
        const double wet = rail (stage[3].runFet (stage[2].runFet (b, kBesideFour, c.gate), kBesideFour, c.gate), kSwing);
        return output.high ((*mixer) (0.5 * (c.dry * dry + c.wet * wet)));
    }

    double twoStages (double x, const AmberControl& c) noexcept
    {
        // Half of the drain signal goes back to the gate, which cancels the bend of the
        // channel: these stages are linear. The mixer is two 10k resistors.
        const double dry = rail (1.5 * x, kSwing), g = kBesideTwo + FetStage::conductance (c.gate);
        const double wet = rail (stage[1].run (stage[0].run (dry, g), g), kSwing);
        return output.high (0.5 * (c.dry * dry + c.wet * wet));
    }

    dsp::OnePole input, output;
    std::array<FetStage, 4> stage;
    const Curve* mixer = nullptr;
};

// One-transistor inverting mixer: 150k in, 150k from collector to base, 56k load.
// The curve is output against the mean of both inputs.
inline void traceMixer (Curve& curve)
{
    const auto stage = [] (circuit::Circuit& c)
    {
        c.supply ("ref", "0", AmberVoice::kReference);
        c.R ("b", "c", 150.0e3);
        c.R ("c", "0", 56.0e3);
        c.bjt ("c", "b", "ref", { 1.0e-14, 350.0, 4.0, true });
    };
    circuit::Circuit rest;
    stage (rest);
    rest.R ("ref", "b", 75.0e3);
    rest.output ("c");
    [[maybe_unused]] const bool ok = rest.prepare (48000.0);
    assert (ok);
    rest.process (0.0);

    circuit::Circuit c;
    c.input ("s");
    stage (c);
    c.supply ("t", "s", AmberVoice::kReference); c.R ("t", "b", 75.0e3);
    c.supply ("load", "0", rest.out (0)); c.R ("load", "c", 150.0e3); // through the output capacitor
    c.output ("c");
    traceStage<1> (c, -4.0, 4.0, { &curve });
}

// --- transconductance phaser --------------------------------------------------------------
struct CurrentControl { double bias, dry, wet; bool colour; };

struct CurrentVoice
{
    static constexpr double kSwing = 2.8;                // 9 V supply, amplifier output resting at 6 V

    void prepare (double rate, int)
    {
        *this = CurrentVoice();
        colour = networks::currentInput (input);
        [[maybe_unused]] const bool ok = input.prepare (rate);
        assert (ok);
        for (size_t s = 0; s < 4; ++s) stage[s].prepare (rate, s == 0 ? 30.0e3 : 27.0e3);
        output.set (rate, 1.0 / (2.0 * kPi * 484.0e3 * 100.0e-9));
    }
    void reset() noexcept { input.reset(); for (auto& s : stage) s.reset(); output.reset(); }
    double run (double x, const CurrentControl& c) noexcept
    {
        double amplified;
        if (c.colour)
        {
            // The loop from the last stage back to the input has no delay: solve it with
            // the stages as straight lines, then run them as they are.
            double slope = 1.0, offset = 0.0;
            for (auto& s : stage) { const double k = s.slope (c.bias); offset = k * offset + s.offset (c.bias); slope *= k; }
            const double open = input.held (0) + input.direct (0, 0) * x, back = input.direct (0, 1);
            amplified = 2.0 * (open + back * offset) / (1.0 - 2.0 * back * slope);
        }
        else amplified = 2.0 * (input.held (0) + input.direct (0, 0) * x);
        amplified = rail (amplified, kSwing);

        double y = amplified;
        for (auto& s : stage) y = s.run (y, c.bias);
        input.process (x, y);
        return output.high ((c.dry * amplified / 30.0e3 + c.wet * y / 27.0e3) / (1.0 / 30.0e3 + 1.0 / 27.0e3 + 1.0 / 470.0e3));
    }
    Net input;
    networks::ColourSwitch colour {};
    std::array<CurrentStage, 4> stage;
    dsp::OnePole output;
};

// --- lamp and photocell vibe -----------------------------------------------------------------
// Transfer curves of the transistor stages, output against base voltage.
struct VibeCurves
{
    static constexpr double kSupply = 16.0;

    Curve upper, lower;                   // preamp: collector and emitter of its third transistor
    Curve collector, emitter;             // Darlington splitters between the stages

    void trace()
    {
        const circuit::BjtModel t { 1.0e-14, 300.0, 4.0 };
        const auto check = [] (circuit::Circuit& c) { [[maybe_unused]] const bool ok = c.prepare (48000.0); assert (ok); c.process (0.0); };
        const auto preamp = [&t] (circuit::Circuit& c)
        {
            c.supply ("v", "0", kSupply);
            c.R ("f", "c1", 1.2e6);
            c.R ("v", "c2", 47.0e3);
            c.R ("v", "c3", 4.7e3);  c.R ("e3", "k", 3.3e3);  c.R ("k", "0", 1.2e3);
            c.bjt ("c1", "b1", "k", t); c.bjt ("c2", "c1", "e2", t); c.bjt ("c3", "c2", "e3", t);
        };
        {
            circuit::Circuit rest;
            preamp (rest);
            rest.R ("v", "f", 100.0e3); rest.R ("e2", "0", 6.8e3); rest.R ("e2", "b1", 1.2e6);
            for (const char* n : { "f", "e2", "b1" }) rest.output (n);
            check (rest);
            // The electrolytics hold these three nodes still.
            circuit::Circuit c;
            c.input ("s");
            preamp (c);
            c.supply ("f", "0", rest.out (0)); c.supply ("e2", "0", rest.out (1));
            c.supply ("t", "s", rest.out (2)); c.R ("t", "b1", 15.0e3); // both input resistors in parallel
            c.output ("c3"); c.output ("e3");
            traceStage<2> (c, -4.0, 4.0, { &upper, &lower });
        }
        const double bias = kSupply * 47.0 / 147.0;
        const auto splitter = [&t] (circuit::Circuit& c)
        {
            c.supply ("v", "0", kSupply);
            c.R ("v", "c", 4.7e3); c.R ("e", "0", 4.7e3);
            c.bjt ("v", "b", "m", t); c.bjt ("c", "m", "e", t);
        };
        circuit::Circuit rest;
        splitter (rest);
        rest.supply ("b", "0", bias); rest.output ("e");
        check (rest);
        circuit::Circuit c;
        c.input ("s");
        splitter (c);
        c.supply ("t", "s", bias); c.R ("t", "b", 10.0e3);
        c.supply ("w", "0", rest.out (0)); c.R ("w", "e", 100.0e3 * 47.0e3 / 147.0e3); // bias divider, bootstrapped
        c.output ("c"); c.output ("e");
        traceStage<2> (c, -12.0, 12.0, { &collector, &emitter });
    }
};

struct VibeControl { double cell, dry, wet, feedback; bool apart = false; }; // apart: the four cells differ

struct VibeVoice
{
    static constexpr double kStageFarads[4] { 15.0e-9, 220.0e-9, 470.0e-12, 4.7e-9 };
    static constexpr double kCells[4] { 1.5, 0.83, 0.97, 0.80 }; // of an original, against their mean (DAFx-19)

    void prepare (double rate, int)
    {
        *this = VibeVoice();
        for (size_t i = 0; i < 4; ++i) stage[i].prepare (rate, kStageFarads[i]);
        input.set (rate, 0.13);           // 1 uF into 1.2M
        coupling.set (rate, 1.6);
    }
    void reset() noexcept { for (auto& s : stage) s.reset(); input.reset(); coupling.reset(); last = 0.0; }
    double run (double x, const VibeControl& c) noexcept
    {
        // 22k into 47k at the jack.
        const double base = input.high (x) * 47.0 / 69.0 + c.feedback * last;
        const double dry = curves->lower (base);
        double up = curves->upper (base), down = dry;
        for (size_t i = 0; i < 3; ++i)
        {
            const double v = stage[i].run (up, down, c.apart ? c.cell * kCells[i] : c.cell);
            up = curves->collector (v); down = curves->emitter (v);
        }
        last = stage[3].run (up, down, c.apart ? c.cell * kCells[3] : c.cell);
        return coupling.high (c.dry * dry + c.wet * last);
    }
    std::array<VibeStage, 4> stage;
    dsp::OnePole input, coupling;
    const VibeCurves* curves = nullptr;
    double last = 0.0;
};

// --- six-stage photocell phaser ----------------------------------------------------------------
// One phasor.
struct Tower
{
    static constexpr double kStages = 6;
    static constexpr double kSwing = 13.0; // 15 V supplies

    void prepare (double rate) noexcept
    {
        *this = Tower();
        input.set (rate, 1.0 / (2.0 * kPi * 390.0e3 * 47.0e-9));
        networks::towerSum (sum);
        parts = networks::towerOutput (mix);
        [[maybe_unused]] const bool ok = sum.prepare (rate) && mix.prepare (rate);
        assert (ok);
        for (auto& s : stage) s.prepare (rate, 6.8e-9);
    }
    void reset() noexcept { input.reset(); sum.reset(); mix.reset(); for (auto& s : stage) s.reset(); }
    double run (double x, double conductance) noexcept
    {
        // Feedback runs around all six stages without delay. Everything is linear, so
        // the loop is solved outright.
        const double dry = input.high (x), slope = std::pow (stage[0].slope (conductance), kStages);
        double offset = 0.0;
        for (auto& s : stage) offset = s.slope (conductance) * offset + s.offset (conductance);
        const double plus = mix.held (1) + mix.direct (1, 1) * dry, loop = mix.direct (1, 0);
        const double into = sum.direct (0, 1);
        const double first = (sum.held (0) + sum.direct (0, 0) * dry + into * (plus + loop * offset)) / (1.0 - into * loop * slope);
        double y = rail (first, kSwing);
        for (auto& s : stage) y = s.run (y, conductance);
        const double u[2] { y, dry };
        mix.processAll (u);
        const double v[2] { dry, mix.out (1) };
        sum.processAll (v);
        return mix.out (0);
    }
    dsp::OnePole input;
    Net sum, mix;
    networks::TowerMix parts {};
    std::array<AllPass, 6> stage;
};
} // namespace mr::modulation
