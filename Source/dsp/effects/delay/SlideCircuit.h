#pragma once
// Electronics of the transistor machine with the sliding head, from the factory drawing.

#include "Net.h"

namespace mr::delay
{
struct SlideCircuit
{
    static constexpr double kSupply = 22.0, kFiltered = 21.3; // the second one behind 1k
    static constexpr double kBright = 350.0e-12;
    static circuit::BjtModel npn() { return { 1.0e-14, 150.0, 2.0 }; }
    // No data sheet was found for the FET. This pair meets the printed 14.4 V and 1.1 V.
    static circuit::JfetModel fet() { return { 3.41e-3, -1.6, 0.005 }; }

    // From the FET's coupling capacitor "n" to the record amplifier's input "n20": 500k
    // trimmer, 47k from its wiper, a small capacitor from its top. The print reads 2n. With that the
    // dry sound loses 3 dB at 4 kHz and the first echo has 14 dB more at 4 kHz than at 200 Hz: a dull
    // guitar with a thin, quacking echo, the opposite of what this machine is loved for. 350p gives the
    // sweet top it is known for, 1 dB less at 4 kHz and 3 at 10, and an echo with a body.
    static int recordLevel (Net& n)
    {
        const int trimmer = n.pot ("0", "rw", "n", 500.0e3, circuit::Taper::linear);
        n.R ("rw", "n20", 47.0e3);  n.C ("n", "n20", kBright);
        return trimmer;
    }
    // The passive mixer at the output. Its pot has the wiper at ground: it fades from
    // dry ("n") to echo ("pb").
    static int balance (Net& n)
    {
        n.R ("n", "m", 100.0e3);    n.R ("m", "o", 100.0e3);
        const int volume = n.pot ("t", "0", "m", 500.0e3, circuit::Taper::linear, 0.4);
        n.R ("t", "o", 100.0e3);    n.R ("t", "0", 100.0e3);    n.C ("t", "0", 470.0e-12);
        n.R ("pb", "t", 220.0e3);
        n.R ("o", "0", 1.0e6);
        return volume;
    }
    // The FET with everything that loads it. Input: jack. Output: "n", behind the coupling
    // capacitor. `loaded` false leaves the record amplifier off, for the test.
    struct Pots { int record, volume; };
    static Pots preamp (Net& n, bool loaded = true)
    {
        n.supply ("v", kFiltered);
        n.input ("in");
        n.C ("in", "a", 47.0e-9);   n.R ("a", "g", 100.0e3);    n.C ("g", "0", 100.0e-12);  n.R ("g", "0", 1.0e6);
        n.jfet ("d", "g", "s", fet(), Net::Use::full);
        n.R ("s", "0", 3.3e3);      n.R ("d", "v", 22.0e3);     n.C ("d", "n", 0.1e-6);
        Pots p {};
        p.record = recordLevel (n);
        // Input resistance of Q3 with its 470k from the collector: 2.1k.
        n.C ("n20", "q3", 0.1e-6);  n.R ("q3", "0", loaded ? 2.1e3 : 1.0e9);
        n.R ("pb", "0", 10.0e3);    // the playback amplifier, silent here
        p.volume = balance (n);
        n.output ("n"); n.output ("o");
        return p;
    }
    // Inputs: "n" and the echo behind the playback amplifier. Output: jack.
    static int output (Net& n) { n.input ("n"); n.input ("pb"); const int p = balance (n); n.output ("o"); return p; }

    // Record amplifier on full curves. Inputs: "n" and the playback amplifier. Output: volts
    // over 470 ohm in place of the head, which is driven by a current.
    struct Record { int level, sustain; };
    static Record record (Net& n)
    {
        n.supply ("v1", kFiltered); n.supply ("v2", kSupply);
        n.input ("n"); n.input ("pb");
        Record r {};
        r.level = recordLevel (n);
        r.sustain = n.pot ("0", "w", "pb", 500.0e3, circuit::Taper::linear, 0.35);
        n.C ("w", "0", 100.0e-12);  n.C ("w", "f1", 1.5e-9);    n.R ("f1", "n20", 470.0e3);
        n.C ("n20", "b3", 0.1e-6);  n.R ("b3", "0", 47.0e3);    n.R ("b3", "c3", 470.0e3);
        n.bjt ("c3", "b3", "e3", npn(), Net::Use::full);
        n.R ("e3", "0", 1.0e3);     n.C ("e3", "0", 100.0e-6);  n.R ("c3", "v1", 22.0e3);
        n.C ("c3", "k", 0.1e-6);    n.C ("k", "b4", 2.0e-9);    n.R ("k", "b4", 22.0e3);
        n.R ("b4", "v2", 4.7e6);    n.C ("b4", "q", 0.33e-6);   n.R ("q", "0", 10.0e3);
        n.bjt ("c4", "b4", "e4", npn(), Net::Use::full);
        n.R ("e4", "0", 2.2e3);     n.C ("e4", "z", 3.0e-9);    n.L ("z", "0", 18.0e-3);    n.R ("z", "0", 3.3e3);
        n.R ("c4", "v2", 10.0e3);   n.C ("c4", "h", 1.0e-6);    n.R ("h", "0", 470.0);
        n.output ("h");
        return r;
    }
    // Input: playback head. Output: "pb" with its loads.
    static void playback (Net& n)
    {
        const auto small = Net::Use::smallSignal;
        n.supply ("v2", kSupply);
        n.input ("i");
        n.C ("i", "b", 1.0e-6);     n.R ("b", "e2", 470.0e3);
        n.bjt ("c1", "b", "e1", npn(), small);
        n.R ("v2", "vf", 10.0e3);   n.C ("vf", "0", 35.0e-6);   n.R ("c1", "vf", 22.0e3);
        n.R ("e1", "f", 1.0e3);     n.C ("e1", "f", 100.0e-6);  n.R ("f", "0", 100.0);
        n.bjt ("c2", "c1", "e2", npn(), small);
        n.R ("e2", "0", 3.3e3);     n.C ("e2", "0", 100.0e-6);  n.R ("c2", "v2", 10.0e3);
        n.C ("c2", "y", 3.0e-9);    n.R ("y", "f", 18.0e3);     // the equaliser: 54 us
        n.C ("c2", "pb", 20.0e-9);  n.R ("pb", "0", 130.0e3);   // sustain, balance and the unused sound-on-sound control
        n.output ("pb");
    }
    // Efficiency of the heads is not printed. The repeats run away before the end of the Sustain pot, here
    // at 9. The trimmer stands where a hard stroke of a guitar (-12 dBFS) just begins to round on the tape:
    // 0.4 of what the preamp gives, which the mixer has back as kWet. An echo at full Echo Mix and
    // Echo Volume 2 is then 2 dB softer than the sound itself.
    static constexpr double kFluxPerVolt = 3.5, kHeadVolts = 0.0190, kOnset = 9.0, kTrim = 0.4, kWet = 3.2;
    static constexpr double kPlaybackLow = -10.0, kPlaybackHigh = 7.0;   // Q2's collector from rest
};
} // namespace mr::delay
