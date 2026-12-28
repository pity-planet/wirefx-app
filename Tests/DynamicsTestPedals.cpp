// The five pedal circuits against their complete netlists and against published voltages.
//
// The blocks cut each circuit into halves with a solver of their own. Here the
// same circuits run uncut, with every transistor and diode, in core/Circuit.
#include "DynamicsTestTools.h"
#include "../Source/dsp/effects/dynamics/JfetPedal.h"
#include "../Source/dsp/effects/dynamics/OtaPedal.h"
#include "../Source/dsp/effects/dynamics/PhotoPedal.h"
#include "../Source/dsp/effects/dynamics/SwellPedal.h"
#include "../Source/dsp/effects/dynamics/VcaPedal.h"

using namespace dyntest;
using circuit::Circuit;
using circuit::Taper;

namespace
{
constexpr double kRate = 192000.0;

// Everything around the OTA. Its output current comes back as the drop over R9.
struct OtaReference
{
    Circuit front, back;
    double bias = 0.0, rf = 0.0;
    OtaReference (double sustain, double level)
    {
        const circuit::BjtModel q {};
        const circuit::DiodeModel d {};
        auto& c = front;
        c.input ("in"); c.supply ("vc", "0", 9.26); c.supply ("vb", "0", 9.26 * 27.0 / 83.0);
        c.C ("in", "a", 10e-9); c.R ("a", "b", 10e3); c.R ("b", "vb", 1e6);
        c.bjt ("vc", "b", "e", q); c.R ("e", "0", 10e3);
        c.C ("e", "m", 1e-6); c.R ("m", "0", 1e6); c.R ("m", "w", 1e3); c.R ("w", "p", 1e3); c.R ("w", "vc", 470e3);
        c.R ("p", "0", 1e6); c.R ("p", "q", 15e3); c.C ("p", "q", 10e-9); c.C ("q", "0", 1e-6);
        c.output ("p", "m"); c.output ("b"); c.output ("e");
        yes ("reference: input half solves", front.prepare (kRate));

        auto& k = back;
        k.input ("drive"); k.supply ("vc", "0", 9.26); k.supply ("vb", "0", 9.26 * 27.0 / 83.0);
        k.supply ("top", "vb", 0.0);
        // Norton current into R9 written as a voltage behind it: drive is added to VB.
        k.opampIdeal ("n", "o1", "o1"); k.R ("drive", "n0", 1e3); k.R ("n0", "0", 1e12); k.R ("n0", "n", 1.0);
        k.C ("o1", "sum", 1.0); k.R ("sum", "vb", 1e3); // a battery: 1 F keeps VB for the length of the test
        k.R ("sum", "base", 150e3); k.C ("base", "vb", 1e-9);
        // The OTA cannot pull its output below its own negative rail: held near 0.15 V.
        k.supply ("low", "0", 0.27); k.diode ("low", "base", { 1.0e-14, 0.2 });
        k.bjt ("coll", "base", "emit", q); k.R ("vc", "coll", 10e3); k.R ("emit", "0", 10e3);
        k.C ("emit", "x", 47e-9); k.R ("x", "t", 10e3); const int pot = k.pot ("0", "out", "t", 50e3, Taper::audio, level);
        (void) pot;
        k.C ("emit", "b4", 10e-9); k.R ("b4", "0", 1e6); k.diode ("0", "b4", d); k.bjt ("mem", "b4", "0", q);
        k.C ("coll", "b3", 10e-9); k.R ("b3", "0", 1e6); k.diode ("0", "b3", d); k.bjt ("mem", "b3", "0", q);
        k.R ("vc", "mem", 150e3); k.C ("mem", "0", 10e-6);
        k.bjt ("vc", "mem", "e5", q);
        k.R ("e5", "r16", 500e3 * (1.0 - sustain) + 1.0); k.R ("r16", "abc", 27e3); k.diode ("abc", "0", { 2.3e-16, 1.0 });
        k.output ("out"); k.output ("r16", "abc"); k.output ("emit"); k.output ("coll"); k.output ("mem"); k.output ("e5"); k.output ("base");
        yes ("reference: detector half solves", back.prepare (kRate));
        back.process (0.0);
        bias = back.out (1) / 27e3;
    }
    double tick (double v)
    {
        const double vd = front.process (v), i = bias * std::tanh (vd / (2.0 * circuit::kVt));
        const double o = back.process (i * 150e3);
        bias = back.out (1) / 27e3;
        return -o;
    }
};

void otaPedal()
{
    section ("Velvet Clamp: operating point");
    {
        dynamics::OtaModel m;
        m.prepare (kRate); m.setSustain (0.5); m.setLevel (0.15); m.setAttack (0.0); m.reset();
        const auto v = m.volts();
        // Printed for a replica of the seventies pedal with 56k and 27k, on 9.3 V and with
        // transistors of higher gain, whose base currents pull the 1M and 150k down less.
        close ("splitter base, V (published 3.1)", v.base2, 3.1, 0.35);
        close ("splitter emitter, V (published 2.6)", v.emitter2, 2.6, 0.4);
        close ("splitter collector, V (published 7.0)", v.collector2, 7.0, 0.2);
        close ("bias follower emitter, V (published 8.6)", v.emitter5, 8.6, 0.2);
        // A clone with 22k instead: the input follower stands in proportion to the divider.
        close ("input follower emitter, V (published 1.27 with 22k)", v.emitter1 - 9.26 * (27.0 / 83.0 - 22.0 / 78.0), 1.27, 0.15);
        const double want[3] { 15.1, 28.8, 296.0 };
        for (int i = 0; i < 3; ++i) { m.setSustain (0.5 * i); m.reset(); share ("OTA bias current, uA, Sustain " + std::to_string (5 * i), 1e6 * m.biasNow(), want[i], 0.10); }
    }

    section ("Velvet Clamp: against the complete netlist");
    for (double sustain : { 0.3, 1.0 })
    {
        dynamics::OtaModel m;
        m.prepare (kRate); m.setSustain (sustain); m.setLevel (circuit::taperFraction (Taper::audio, 0.9)); m.setAttack (0.0); m.reset();
        OtaReference ref (sustain, 0.9);
        // Quiet, a hard pick, then quiet again.
        double worstQuiet = 0, errorPick = 0, powerPick = 0, errorLoud = 0, powerLoud = 0, errorEnd = 0, powerEnd = 0, biasMine = 0, biasRef = 0;
        const int n = (int) (0.30 * kRate);
        for (int i = 0; i < n; ++i)
        {
            const double t = i / kRate, a = t < 0.05 ? 0.002 : (t < 0.20 ? 0.8 : 0.02);
            const double x = a * std::sin (2.0 * kPi * 330.0 * t), y = m.tick (x), z = ref.tick (x);
            if (t < 0.05) worstQuiet = std::max (worstQuiet, std::abs (y - z));
            else if (t < 0.07) { errorPick += (y - z) * (y - z); powerPick += z * z; }
            else if (t < 0.20) { errorLoud += (y - z) * (y - z); powerLoud += z * z; }
            else { errorEnd += (y - z) * (y - z); powerEnd += z * z; }
            if (i == (int) (0.19 * kRate)) { biasMine = m.biasNow(); biasRef = ref.bias; }
        }
        const std::string s = ", Sustain " + std::to_string ((int) (10 * sustain));
        within ("difference of a quiet tone, mV peak" + s, 1e3 * worstQuiet, 0.0, 1.5);
        within ("difference in the first 20 ms of a loud note, dB" + s, 10 * std::log10 (errorPick / powerPick), -200, -18);
        within ("difference during the rest of it, dB" + s, 10 * std::log10 (errorLoud / powerLoud), -200, -25);
        within ("difference after it, dB" + s, 10 * std::log10 (errorEnd / powerEnd), -200, -25);
        share ("bias current at the end of the loud note, uA" + s, 1e6 * biasMine, 1e6 * biasRef, 0.05);
        yes ("no solver failures", m.failures() == 0 && ref.front.stats().failures == 0 && ref.back.stats().failures == 0);
    }
}

Cx cap (double f, double c) { return 1.0 / Cx (0.0, 2.0 * kPi * f * c); }

void otaBlock()
{
    section ("Velvet Clamp: the block");
    Rig u ("dynamics.ota-squash");
    // Small-signal gain up to the splitter's emitter: take the output network and the trim off again.
    const Cx s (0.0, 2.0 * kPi * 1000.0);
    const double out = db (std::abs (50.0e3 / (60.0e3 + 1.0 / (s * 47.0e-9)))) + 8.0;
    // Transconductance times the load and the divider in front. The splitter's base, 200 times
    // its emitter load, loads R9 as well.
    const double amps[3] { 15.1e-6, 28.8e-6, 296.0e-6 };
    double want[3];
    for (int i = 0; i < 3; ++i)
    {
        const double load = std::abs (1.0 / (1.0 / 150.0e3 + 1.0 / (200.0 * 8.57e3) + 1.0 / cap (1000, 1.0e-9)));
        const Cx zp = 1.0 / (1.0 / 1.0e6 + 1.0 / (1.0 / (1.0 / 15.0e3 + 1.0 / cap (1000, 10.0e-9)) + cap (1000, 1.0e-6)));
        want[i] = db (amps[i] / (2.0 * circuit::kVt) * load * std::abs (2.0e3 / (2.0e3 + zp)));
    }
    for (int i = 0; i < 3; ++i)
    {
        u.set ("level", 10).set ("sustain", 5.0 * i);
        const auto o = u.run (sine (1000, 1.0e-5, 0.4));
        close ("gain at 1 kHz, dB, Sustain " + std::to_string (5 * i), db (level (o.l, 1000, 0.1, 0.4) / 1.0e-5) - out, want[i], 1.0);
    }
    u.set ("sustain", 10);
    const auto gain = [&u] (double hz) { return db (level (u.run (sine (hz, 1.0e-5, 0.5)).l, hz, 0.2, 0.5) / 1.0e-5); };
    // The whole path by hand: input coupling, emitter follower (193 ohm) into C2, divider to the
    // OTA, load with the splitter's base, output coupling.
    const auto path = [] (double f)
    {
        const Cx zp = 1.0 / (1.0 / 1.0e6 + 1.0 / (1.0 / (1.0 / 15.0e3 + 1.0 / cap (f, 10.0e-9)) + cap (f, 1.0e-6)));
        const Cx zm = 1.0 / (1.0 / 1.0e6 + 1.0 / (2.0e3 + zp)), emitter = 1.0 / (1.0e-4 + 1.0 / (cap (f, 1.0e-6) + zm));
        const Cx base = 1.0 / (1.0 / 1.0e6 + 1.0 / (201.0 * emitter));
        return base / (base + 10.0e3 + cap (f, 10.0e-9)) * emitter / (emitter + 193.0) * zm / (zm + cap (f, 1.0e-6)) * 2.0e3 / (2.0e3 + zp)
             * 1.0 / (1.0 / 150.0e3 + 1.0 / (200.0 * 8.57e3) + 1.0 / cap (f, 1.0e-9)) * 50.0e3 / (60.0e3 + cap (f, 47.0e-9));
    };
    for (double f : { 50.0, 200.0, 5000.0 }) close (std::to_string ((int) f) + " Hz against 1 kHz, dB, by hand", gain (f) - gain (1000), db (std::abs (path (f) / path (1000))), 0.25);
    double lo = 4000, hi = 14000;
    const double flat = gain (1000);
    for (int n = 0; n < 12; ++n) { const double f = 0.5 * (lo + hi); (gain (f) > flat - 3.0 ? lo : hi) = f; }
    share ("-3 dB bandwidth, Hz", lo, 9000, 0.10);
    // Level at the splitter's emitter while the detector holds it.
    const auto o = u.run (sine (1000, 0.1, 1.0));
    close ("limited level at the splitter, V peak", level (o.l, 1000, 0.7, 1.0) * kFullScaleVolts / dbToGain (out), 0.55, 0.12);

    // Recovery: the memory capacitor's voltage gap closes with R15 C9.
    dynamics::OtaModel m;
    m.prepare (kRate); m.setSustain (0.5); m.setLevel (1.0); m.reset();
    const double rest = m.memoryVolts();
    for (int i = 0; i < (int) kRate; ++i) m.tick (1.0 * std::sin (2.0 * kPi * 440.0 * i / kRate));
    const double gap = rest - m.memoryVolts(); int n = 0;
    while (rest - m.memoryVolts() > gap * std::exp (-1.0) && n < (int) (5 * kRate)) { m.tick (0.0); ++n; }
    share ("recovery time constant, s", n / kRate, 1.5, 0.10);

    u.set ("sustain", 5).set ("level", 9);
    const auto pass = [&u] (double attack) { u.set ("attack", attack); const auto q = u.run (sine (330, 0.25, 0.3)); return rms (q.l, 0.0, 0.02) / rms (q.l, 0.2, 0.3); };
    const double stock = pass (0), slow = pass (10);
    within ("Attack lets more of the pick through, dB", db (slow / stock), 1.0, 20.0);
}

// ------------------------------------------------------------------------------------------
struct JfetReference
{
    Circuit c;
    JfetReference (double bias, double level)
    {
        const circuit::JfetModel fet { 1.3e-3, -1.1, 0.01 };
        c.input ("in"); c.supply ("vcc", "0", 9.0);
        c.C ("in", "a", 47e-9); c.R ("a", "d", 82e3); c.C ("d", "p", 47e-9); c.R ("p", "vcc", 390e3); c.R ("p", "0", 470e3);
        c.C ("d", "x", 2.2e-9); c.R ("x", "g", 470e3); c.R ("g", "h", 470e3); c.R ("h", "0", 100e3); c.C ("h", "0", 4.7e-6);
        c.jfet ("d", "g", "s", fet); c.jfet ("vcc", "s", "s1", fet); c.R ("s1", "s", 2.4e3);
        c.C ("s", "0", 4.7e-6); c.R ("s", "0", bias / 0.2600e-3); // trimmed like the pedal: until the bias is right
        c.opamp ("p", "m", "o", { 2.0e4, 8.0, 1.5 }); c.R ("m", "o", 220e3); c.R ("m", "q", 10e3); c.C ("q", "0", 4.7e-6);
        c.C ("o", "y", 4.7e-6); c.R ("y", "z", 1.5e3); c.diode ("z", "h", { 2.0e-7, 1.3 });
        c.pot ("0", "w", "y", 10e3, Taper::linear, level);
        c.output ("w"); c.output ("h"); c.output ("s"); c.output ("p");
        yes ("reference solves", c.prepare (kRate));
    }
};

void jfetPedal()
{
    section ("Small Hours: against the complete netlist");
    for (double bias : { 1.5, 1.1 })
    {
        dynamics::JfetModel m;
        m.prepare (kRate); m.setBias (bias); m.setLevel (0.6); m.setAttackOhms (1500); m.reset();
        JfetReference ref (bias, 0.6);
        ref.c.process (0.0);
        const std::string s = ", bias " + std::to_string (bias).substr (0, 3) + " V";
        close ("source of the FET, V" + s, m.sourceVolts(), bias, 0.02);
        close ("the same in the netlist with its current source, V" + s, ref.c.out (2), bias, 0.05);
        close ("DC at the op-amp, V" + s, m.inputBias(), 4.92, 0.05);
        double error = 0, power = 0, quiet = 0, hold = 0;
        for (int i = 0; i < (int) (0.6 * kRate); ++i)
        {
            const double t = i / kRate, a = t < 0.05 ? 0.002 : (t < 0.4 ? 0.5 : 0.01), x = a * std::sin (2.0 * kPi * 330.0 * t);
            const double y = m.tick (x), z = ref.c.process (x);
            // The netlist keeps the DC of its output pot, the block takes it away with a 3 Hz corner.
            if (t < 0.05) quiet = std::max (quiet, std::abs (y - z));
            else if (t > 0.2) { static double my = 0, mz = 0; my += (y - my) * 2.0e-4; mz += (z - mz) * 2.0e-4; error += (y - my - z + mz) * (y - my - z + mz); power += (z - mz) * (z - mz); }
            if (i == (int) (0.39 * kRate)) hold = ref.c.out (1);
            if (i == (int) (0.39 * kRate)) share ("memory voltage at the end of a loud note, V" + s, m.memoryVolts(), hold, 0.03);
        }
        within ("difference of a quiet tone, mV" + s, 1e3 * quiet, 0, 2.0);
        within ("difference during and after a loud note, dB" + s, 10 * std::log10 (error / power), -200, -25);
        yes ("no solver failures", m.failures() == 0 && ref.c.stats().failures == 0);
    }

    section ("Small Hours: the block");
    Rig u ("dynamics.shunt-jfet");
    u.set ("level", 10).set ("sustain", 0);
    const auto o = u.run (sine (1000, 1.0e-5, 0.6));
    // 23 times the divider. The gate network, 940k from the drain, loads it too.
    const double node = 1.0 / (1.0 / 390e3 + 1.0 / 470e3 + 1.0 / 940e3), gain = db (23.0 * node / (82e3 + node));
    close ("small-signal gain, FET closed, dB (4 dB trim taken off)", db (level (o.l, 1000, 0.3, 0.6) / 1.0e-5) - 4.0, gain, 0.15);
    // C1 and C4 in series with 295k, the gain leg's 3.4 Hz, output coupling 3.4 Hz and the 3 Hz corner.
    const auto low = u.run (sine (23, 1.0e-5, 2.0));
    const auto hp = [] (double f, double fc) { return Cx (0, f / fc) / Cx (1, f / fc); };
    const Cx leg = (1.0 + 22.0 * hp (23, 3.386)) / 23.0;
    close ("23 Hz against 1 kHz, dB", db (level (low.l, 23, 1.0, 2.0) / level (o.l, 1000, 0.3, 0.6)), db (std::abs (hp (23, 22.95) * leg * hp (23, 3.386) * hp (23, 3.0))), 0.4);

    // Display against what is heard, and the release of the memory capacitor.
    u.set ("sustain", 5);
    const auto a = u.run (steps (1000, { { 1.0e-4, 0.2 }, { 0.1, 0.6 }, { 1.0e-4, 1.5 } }), 16);
    const double heard = db (level (a.l, 1000, 0.1, 0.2) / 1.0e-4) - db (level (a.l, 1000, 0.6, 0.8) / 0.1);
    close ("display against measured reduction, dB", a.shownAt (0.79), heard, 0.6);
    dynamics::JfetModel m;
    m.prepare (kRate); m.setBias (1.5); m.setLevel (0.6); m.setAttackOhms (1500); m.reset();
    for (int i = 0; i < (int) (0.5 * kRate); ++i) m.tick (0.3 * std::sin (2.0 * kPi * 440.0 * i / kRate));
    const double top = m.memoryVolts(); int n = 0;
    while (m.memoryVolts() > top * std::exp (-1.0) && n < (int) (2 * kRate)) { m.tick (0.0); ++n; }
    share ("release time constant, ms", 1e3 * n / kRate, 470, 0.10);
    // Charging: R11 and the diode's own resistance into C7.
    const auto rise = [] (double ohms)
    {
        dynamics::JfetModel q; q.prepare (kRate); q.setBias (2.0); q.setLevel (0.6); q.setAttackOhms (ohms); q.reset();
        double last = 0; int k = 0;
        for (int i = 0; i < (int) (0.4 * kRate); ++i) { q.tick (0.5 * std::sin (2.0 * kPi * 2000.0 * i / kRate)); if (i == (int) (0.39 * kRate)) last = q.memoryVolts(); }
        q.reset();
        while (q.memoryVolts() < 0.632 * last) { q.tick (0.5 * std::sin (2.0 * kPi * 2000.0 * k / kRate)); ++k; }
        return 1e3 * k / kRate;
    };
    const double fast = rise (300), stock = rise (1500), slow = rise (15e3);
    within ("Attack: charging time grows with R11, 1.5k against 0.3k", stock / fast, 1.5, 8);
    within ("Attack: 15k against 1.5k, at least four times", slow / stock, 4, 100);
}

// ------------------------------------------------------------------------------------------
void vcaPedal()
{
    section ("Long Thread: control side");
    dynamics::VcaModel m;
    m.prepare (96000); m.setRecharge (circuit::taperFraction (Taper::reverseAudio, 0.5)); m.setSustain (0.5); m.setTone (0.5); m.setLevel (1.0); m.reset();
    close ("follower at half, V (published 6.26)", m.followerVolts(), 6.26, 0.15);
    close ("memory capacitor at half, V (published 6.72)", m.memoryVolts(), 6.72, 0.15);
    close ("control port at half, V (published 4.71)", m.controlVolts(), 4.71, 0.03);
    const double want[3] { 2.4, 22.7, 42.9 };
    for (int i = 0; i < 3; ++i) { m.setSustain (0.5 * i); m.reset(); close ("maximum gain, dB, Sustain " + std::to_string (5 * i), m.gainDb(), want[i], 3.0); }
    for (int i = 0; i < 2; ++i)
    {
        // Between a pulled-down and the clamped voltage the capacitor charges towards the supply.
        m.setSustain (1.0); m.setRecharge (i); m.reset();
        for (int k = 0; k < 96000; ++k) m.tick (0.5 * std::sin (2.0 * kPi * 440.0 * k / 96000.0));
        const double from = m.memoryVolts(), goal = 9.24 - (9.24 - from) * std::exp (-0.4); int n = 0;
        while (m.memoryVolts() < goal && n < 960000) { m.tick (0.0); ++n; }
        share ("recharge time constant, ms, Attack " + std::to_string (10 * i), 1e3 * n / 96000.0 / 0.4, i == 0 ? 103.4 : 1278.4, 0.10);
    }

    section ("Long Thread: detector against its netlist, with the loop closed");
    {
        m.setSustain (0.5); m.setRecharge (0.5); m.reset();
        Circuit c;
        c.input ("v"); c.supply ("vc", "0", 9.24); c.supply ("vb", "0", 4.6); c.supply ("sus", "0", 9.24 * 32.0 / 46.7);
        c.C ("v", "c1", 1e-6); c.R ("c1", "n", 100e3); c.opampIdeal ("0", "n", "flip"); c.R ("n", "flip", 100e3);
        c.R ("v", "a1", 47e3); c.C ("a1", "b3", 10e-9); c.R ("b3", "0", 1e6); c.diode ("0", "b3", {}); c.bjt ("mem", "b3", "0", {});
        c.R ("flip", "a2", 47e3); c.C ("a2", "b4", 10e-9); c.R ("b4", "0", 1e6); c.diode ("0", "b4", {}); c.bjt ("mem", "b4", "0", {});
        c.R ("vc", "mem", 147e3); c.C ("mem", "0", 4.7e-6); c.diode ("mem", "sus", {});
        c.jfet ("vc", "mem", "s", { 0.85e-3, -0.8, 0.0 }); c.R ("s", "0", 10e3); c.R ("s", "port", 15e3); c.R ("port", "vb", 1e3);
        c.output ("mem"); c.output ("port");
        yes ("reference solves", c.prepare (96000));
        c.process (0.0);
        close ("control port at rest, V, netlist", c.out (1), m.controlVolts(), 0.01);
        double hp1 = 0, hp2 = 0, stage = 0, error = 0, power = 0;
        const double k1 = 1.0 / (22e-9 * 1.01e6 * 96000.0), k2 = 1.0 / (1e-6 * 10e3 * 96000.0), g = std::tan (kPi * 8841.94 / 96000.0), pole = g / (1.0 + g);
        double gain = std::pow (10.0, (c.out (1) - 4.6) / 0.0061 / 20.0);
        for (int i = 0; i < 48000; ++i)
        {
            const double t = i / 96000.0, x = (t < 0.05 ? 0.01 : (t < 0.3 ? 0.3 : 0.02)) * std::sin (2.0 * kPi * 440.0 * t);
            hp1 += k1 * (x * 1.0e6 / 1.01e6 - hp1); hp2 += k2 * (x - hp2);            // the two input corners, 7 and 16 Hz
            const double in = x - hp1 - hp2, d = (in * gain - stage) * pole, v = stage + d; stage = v + d;
            c.process (v);
            gain = std::pow (10.0, (c.out (1) - 4.6) / 0.0061 / 20.0);
            m.tick (x);
            const double mine = m.gainDb(), ref = db (gain);
            if (t > 0.06) { error = std::max (error, std::abs (mine - ref)); power = std::max (power, std::abs (ref)); }
        }
        within ("largest difference of the gain through a loud note, dB", error, 0, 0.5);
        yes ("no solver failures", m.failures() == 0 && c.stats().failures == 0);
    }

    section ("Long Thread: the block");
    Rig u ("dynamics.vca-sustain");
    u.set ("level", 10).set ("sustain", 0);
    const auto gain = [&u] (double f) { return db (level (u.run (sine (f, 1.0e-5, 0.4)).l, f, 0.15, 0.4) / 1.0e-5); };
    const auto tone = [] (double k, double f)
    {
        // Pot from the plus node to the minus node, wiper into 4.7k and 27 nF. k = 1: wiper at the minus node.
        const double a = 1.0 / (20e3 * k + 1.0), b = 1.0 / (20e3 * (1.0 - k) + 1.0);
        const Cx w = (a + b) / (a + b + 1.0 / (4.7e3 + cap (f, 27e-9)));               // wiper per volt at the op-amp's inputs
        const Cx v = 1.0 / (1.0 + 10e3 * a * (1.0 - w));
        return v * (1.0 + 10e3 * b * (1.0 - w));
    };
    double worst = 0;
    u.set ("tone", 5); double mid[2] { gain (1000), gain (10000) };
    for (double k : { 0.0, 0.25, 0.75, 1.0 }) for (int i = 0; i < 2; ++i)
    {
        const double f = i == 0 ? 1000 : 10000;
        u.set ("tone", 10 * k);
        worst = std::max (worst, std::abs (gain (f) - mid[i] - db (std::abs (tone (k, f) / tone (0.5, f)))));
    }
    within ("tone stage against its transfer function, worst error, dB", worst, 0, 0.25);
    for (int end = 0; end < 2; ++end)
    {
        u.set ("tone", 10 * end); const double sign = end ? 1 : -1;
        close (std::string ("tone at ") + (end ? "10" : "0") + " against 5, 1 kHz, dB (specification 6.45)", gain (1000) - mid[0], sign * 6.45, 0.4);
        close (std::string ("tone at ") + (end ? "10" : "0") + " against 5, 10 kHz, dB (specification 9.84)", gain (10000) - mid[1], sign * 9.84, 0.4);
    }
    u.set ("tone", 5);
    close ("8.84 kHz against 1 kHz, dB: one pole", gain (8841) - gain (1000), -10 * std::log10 (2.0) + 10 * std::log10 (1 + 1 / 78.17), 0.35);
    const auto o = u.set ("sustain", 5).run (sine (440, 0.1, 1.0));
    within ("distortion of the clean gain cell at work, %", 100 * thd (o.l, 440, 0.6, 1.0), 0, 0.5);
}

// ------------------------------------------------------------------------------------------
void photoPedal()
{
    section ("Lantern: detector and LED driver against the netlist");
    for (double a : { 0.8, 1.6 })
    {
        dynamics::PhotoModel m;
        m.prepare (96000); m.setSustain (1.0); m.setTreble (false); m.setLevel (1.0); m.reset();
        // The model's detector is reached through its input: op-amp gain is followed here by the same tone at its output.
        Circuit c;
        const circuit::BjtModel q { 1.0e-14, 180.0, 2.0 };
        c.input ("o"); c.supply ("vc", "0", 9.0);
        c.C ("o", "b3", 1e-6); c.R ("vc", "b3", 220e3); c.R ("b3", "0", 100e3); c.R ("vc", "c3", 10e3); c.R ("e3", "0", 10e3); c.bjt ("c3", "b3", "e3", q);
        c.C ("c3", "b4", 47e-9); c.R ("b4", "0", 100e3); c.C ("e3", "b5", 47e-9); c.R ("b5", "0", 100e3);
        c.bjt ("hold", "b4", "e", q); c.bjt ("hold", "b5", "e", q); c.R ("e", "0", 220.0);
        c.R ("vc", "z", 4.7e3); c.diode ("z", "led", { 5.2e-17, 2.0 }); c.diode ("led", "hold", { 5.2e-17, 2.0 });
        c.diode ("z", "zz", { 1.0e-15, 0.4 }); c.supply ("zz", "0", 5.1 - 0.28);            // the 5.1 V zener as a steep diode
        c.C ("hold", "0", 1e-6); c.R ("hold", "0", 330e3);
        c.output ("hold"); c.output ("z");
        yes ("reference solves", c.prepare (96000));
        c.process (0.0);
        if (a < 1.0) close ("hold capacitor at rest, V", m.holdVolts(), c.out (0), 0.10);
        double mine = 0, ref = 0; int n = 0;
        dynamics::PhotoDetector d; d.prepare (96000); d.reset();
        for (int i = 0; i < 48000; ++i)
        {
            const double x = a * std::sin (2.0 * kPi * 1000.0 * i / 96000.0);
            d.tick (x); c.process (x);
            if (i > 24000) { mine += d.current(); ref += (c.out (1) - c.out (0)) > 0 ? 5.2e-17 * std::exp ((c.out (1) - c.out (0)) / (4.0 * circuit::kVt)) : 0.0; ++n; }
        }
        share ("mean LED current, uA, op-amp at " + std::to_string (a).substr (0, 3) + " V peak", 1e6 * mine / n, 1e6 * ref / n, 0.15);
    }

    section ("Lantern: small signals against the transfer function by hand");
    {
        // The cells at rest. Both gain legs are always connected: the one that is not chosen ends in
        // its bleed resistor instead of ground, 10k in the Normal leg and 100k in the Treble leg.
        const auto theory = [] (double f, bool treble, double sustainOhms)
        {
            const double cell = dynamics::Cell::kIdle;
            const Cx normalLeg = 2.2e3 + (treble ? 10e3 : 0.0) + cap (f, 1e-6), trebleLeg = 560.0 + (treble ? 0.0 : 100e3) + cap (f, 0.15e-6);
            const Cx back = 1.0 / 2.2e6 + 1.0 / (15e3 + sustainOhms) + 1.0 / cell + 1.0 / cap (f, 220e-12);
            const Cx shunt = cell + cap (f, 0.47e-6), in = 220e3 / (221e3 + cap (f, 0.1e-6)) * shunt / (shunt + 100e3);
            return in * (1.0 + (1.0 / normalLeg + 1.0 / trebleLeg) / back) * 50e3 / (97e3 + cap (f, 33e-9));
        };
        double worst = 0;
        for (int treble = 0; treble < 2; ++treble) for (double sustain : { 0.0, 10.0 }) for (double f : { 60.0, 150.0, 400.0, 1000.0, 3000.0 })
        {
            Rig u ("dynamics.photo-sustain"); u.set ("level", 10).set ("sustain", sustain).set ("mode", treble);
            const double got = db (level (u.run (sine (f, 1e-6, 1.0)).l, f, 0.4, 1.0) / 1e-6) - 8.0;
            worst = std::max (worst, std::abs (got - db (std::abs (theory (f, treble > 0, sustain > 5 ? 1e6 : 0.0)))));
        }
        within ("five frequencies, both modes, both ends of Sustain: worst error, dB", worst, 0, 0.25);
    }

    section ("Lantern: the factory level table, Level and Sustain at their ends");
    // 0 dBm is 0.775 V rms. The 8 dB trim of the block is taken off.
    const auto row = [] (double in, double hz, double sustain, int mode)
    {
        Rig u ("dynamics.photo-sustain");
        u.set ("level", 10).set ("sustain", sustain).set ("mode", mode);
        const double a = 0.775 * std::sqrt (2.0) * dbToGain (in) / kFullScaleVolts;
        const auto o = u.run (sine (hz, a, 1.6));
        return db (rms (o.l, 1.2, 1.6) * kFullScaleVolts / 0.775) - 8.0;
    };
    struct Row { double in, hz, sustain; double want[2]; };
    for (const Row& r : { Row { 0, 1000, 10, { -8, -7.5 } }, { -20, 1000, 10, { -10, -10.5 } }, { -40, 1000, 10, { -11, -11 } }, { -40, 1000, 0, { -30, -24 } }, { -55, 100, 10, { -17, -29 } }, { -55, 2000, 10, { -20, -12 } } })
        for (int mode = 0; mode < 2; ++mode)
            close ("output, dBm, for " + std::to_string ((int) r.in) + " dBm at " + std::to_string ((int) r.hz) + " Hz, Sustain " + (r.sustain > 5 ? "max" : "min") + (mode ? ", Treble" : ", Normal"), row (r.in, r.hz, r.sustain, mode), r.want[mode], 3.0);
    for (int mode = 0; mode < 2; ++mode) within ("output for +10 dBm at 1 kHz, dBm: at most -5, tolerance 3", row (10, 1000, 10, mode), -20, -2);
    within ("output change over 60 dB of input, -50 to +10 dBm, dB", row (10, 1000, 10, 0) - row (-50, 1000, 10, 0), 0, 12);
    Rig u ("dynamics.photo-sustain");
    const auto t = [&u] (double attack) { u.set ("attack", attack); const auto o = u.run (steps (1000, { { 1.0e-4, 0.1 }, { 0.1, 0.8 } }), 16); return 1e3 * timeTo (o, 0.1, 0.85, 0.632); };
    const double fast = t (0), slow = t (10);
    within ("attack inside the loop with the stock cell of 9 ms, ms", fast, 0.2, 9);
    within ("Attack at 10 slows it by", slow / fast, 3, 12);
}

// ------------------------------------------------------------------------------------------
void swellPedal()
{
    section ("Bow Arm: against the complete netlist");
    const double rate = 96000.0;
    for (double rise : { 0.02, 0.3, 1.0 })
    {
        dynamics::SwellModel m;
        m.prepare (rate); m.setSens (0.15); m.setRise (rise); m.setRange (1.0); m.reset();
        Circuit c;
        const circuit::BjtModel q {};
        c.input ("in"); c.supply ("v9", "0", 9.0); c.supply ("vb", "0", 4.5); c.supply ("z", "0", 5.6);
        c.R ("in", "a", 1e3); c.C ("a", "b", 47e-9); c.R ("b", "vb", 470e3); c.opampIdeal ("b", "e1", "e1");
        c.R ("e1", "d0", 22e3); c.C ("d0", "d", 1e-6); c.R ("d", "z", 470e3); c.jfet ("d", "g", "z", { 2.0e-3, -1.5, 0.01 });
        c.C ("d", "b2", 1e-6); c.R ("b2", "v9", 1e6); c.opampIdeal ("b2", "e2", "e2");
        c.R ("e2", "m", 1e6); c.C ("m", "g", 33e-9); c.R ("g", "w", 1e6); c.C ("w", "0", 0.47e-6); c.R ("w", "z", 47e3);
        c.R ("e2", "x", 1e3); c.C ("x", "o", 1e-6); c.R ("o", "0", 100e3);
        c.C ("e1", "s", 1e-6); c.pot ("r14", "sw", "s", 100e3, Taper::audio, 0.5); c.R ("r14", "0", 1e3);
        c.C ("sw", "p", 22e-9); c.R ("p", "vb", 220e3); c.opamp ("p", "n", "ic", { 3.0e4, 7.0, 1.9 }); c.R ("n", "ic", 1e6); c.R ("n", "leg", 3.9e3); c.C ("leg", "0", 1e-6);
        c.R ("ic", "b4", 390e3); c.C ("ic", "b4", 1e-9); c.bjt ("c4", "b4", "e4", { 1.0e-14, 400.0, 2.0 }); c.R ("v9", "c4", 4.7e3); c.R ("e4", "0", 4.7e3);
        c.C ("c4", "b5", 1e-6); c.R ("b5", "e", 100e3); c.diode ("e", "b5", {}); c.bjt ("k", "b5", "e", q);
        c.C ("e4", "b6", 1e-6); c.R ("b6", "e", 100e3); c.diode ("e", "b6", {}); c.bjt ("k", "b6", "e", q);
        c.diode ("e", "t", {}); c.C ("k", "t", 47e-9); c.C ("t", "0", 10e-6);
        c.R ("z", "t", 10e3 + 25e3 * (1.0 - dynamics::SwellModel::kTrimmer)); c.R ("t", "0", 25e3 * dynamics::SwellModel::kTrimmer);
        c.R ("w", "k", 20e3 * rise + 1.0); c.R ("e", "0", 1e9);
        c.output ("o"); c.output ("w"); c.output ("t");
        yes ("reference solves", c.prepare (rate));
        const std::string s = rise < 0.1 ? ", Rise 0.2" : (rise < 0.5 ? ", Rise 3" : ", Rise 10");
        double mine = 0, ref = 0, gateMine = 0, gateRef = 0;
        for (int i = 0; i < (int) (0.45 * rate); ++i)
        {
            const double t = i / rate, x = t < 0.05 ? 0.0 : (t < 0.25 ? 0.3 : 0.0) * std::sin (2.0 * kPi * 220.0 * (t - 0.05));
            const double y = m.tick (x), z = c.process (x);
            // Swell: when the output passes half of its later level.
            if (t > 0.05 && mine == 0 && std::abs (y) > 0.15) mine = t - 0.05;
            if (t > 0.05 && ref == 0 && std::abs (z) > 0.15) ref = t - 0.05;
            if (i == (int) (0.24 * rate)) { gateMine = m.gateVolts(); gateRef = c.out (1); }
        }
        close ("gate at the end of the note, V" + s, gateMine, gateRef, 0.35);
        close ("time to half level, ms" + s, 1e3 * mine, 1e3 * ref, std::max (3.0, 250.0 * ref));    // half a period is 2.3 ms
        yes ("no solver failures in the block", m.failures() == 0);
        within ("samples the reference gave up on, of 43200", (double) c.stats().failures, 0, 100);
    }

    section ("Bow Arm: the block");
    Rig u ("dynamics.slow-bow");
    {
        dynamics::SwellModel m; m.prepare (rate); m.setSens (0.15); m.setRise (0.5); m.reset();
        close ("gate at rest, V", m.gateVolts(), 5.6, 0.2);
        for (int i = 0; i < 48000; ++i) m.tick (0.3 * std::sin (2.0 * kPi * 440.0 * i / rate));
        const double gap = 5.6 - m.gateVolts(); int n = 0;
        // The 47 nF on the collector side holds on for a moment; count from a tenth of the way.
        while (5.6 - m.gateVolts() > 0.9 * gap) { m.tick (0.0); ++n; }
        const int from = n;
        while (5.6 - m.gateVolts() > 0.9 * gap * std::exp (-1.0)) { m.tick (0.0); ++n; }
        share ("return time constant, ms", 1e3 * (n - from) / rate, 22.1, 0.15);
    }
    const auto shut = u.run (sine (1000, 1.0e-5, 0.3));
    within ("muted attenuation, dB", db (level (shut.l, 1000, 0.1, 0.3) / 1.0e-5), -41, -29);
    const auto open = u.run (sine (1000, 0.05, 0.6));
    close ("open gain at 1 kHz, dB", db (level (open.l, 1000, 0.3, 0.6) / 0.05), 0.0, 0.8);
    // What is heard, not what the display says: when a 440 Hz tone comes within 6 dB of its full
    // level for good, and what is left of it in the end.
    double late = 0, shownLate = 0, end = 0;
    const auto swell = [&] (double seconds)
    {
        const auto o = u.run (sine (440, 0.08, seconds), 16);
        std::vector<double> e; for (size_t i = 0; i + 109 <= o.l.size(); i += 109) { double p = 0; for (size_t k = i; k < i + 109; ++k) p = std::max (p, (double) std::abs (o.l[k])); e.push_back (db (p / 0.08)); }
        size_t k = e.size(); while (k > 0 && e[k - 1] > -6.0) --k;
        size_t n = o.shown.size(); while (n > 0 && o.shown[n - 1] > -6.0) --n;
        late = 1e3 * 109.0 * (double) k / kFs; shownLate = 1e3 * 16.0 * (double) n / kFs; end = e.back();
        return late;
    };
    double last = -1, off = 0, lowest = 0; bool grows = true;
    std::printf ("      time to -6 dB, ms:");
    for (double a : { 0.0, 2.5, 5.0, 7.5, 10.0 })
    {
        u.set ("attack", a);
        const double t = swell (0.5);
        std::printf (" %.1f", t);
        grows = grows && t > last; last = t; off = std::max (off, std::abs (shownLate - t)); lowest = std::min (lowest, end);
    }
    std::printf ("\n");
    yes ("the swell gets longer with the Rise time control", grows);
    within ("with every setting the note is open in the end, lowest gain, dB", lowest, -1.5, 0.0);
    within ("the display opens when the note does, largest distance, ms", off, 0, 20);
    within ("longest swell of the pedal, ms", last, 60, 250);
    u.set ("riseScale", 20);
    within ("Rise range at 20 stretches it by", swell (3.0) / last, 4, 30);
}
} // namespace

int main()
{
    otaPedal();
    otaBlock();
    jfetPedal();
    vcaPedal();
    photoPedal();
    swellPedal();
    return finish();
}
