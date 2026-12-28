#pragma once
// Electronics of the tube machine with the sliding head: two double triodes, from the
// factory drawing of serials 5500 to 5938.

#include "Net.h"

namespace mr::delay
{
struct ValveCircuit
{
    static constexpr double kPlateSupply = 165.0;
    // Amplification 100, 1.6 mS at 250 V. The onset of grid current is estimated: 5 uA at
    // -0.3 V, which biases the stage without a cathode resistor near the printed plate voltage.
    static circuit::TriodeModel tube() { return { 100.0, 1.4, 1060.0, 600.0, 300.0, 0.05 }; }

    // The output mixer: 220k everywhere, pot with the wiper at ground.
    static int balance (Net& n)
    {
        n.R ("n", "m", 220.0e3);    n.C ("n", "m", 30.0e-12);   n.R ("m", "o", 220.0e3);
        const int volume = n.pot ("t", "0", "m", 500.0e3, circuit::Taper::linear, 0.45);
        n.R ("t", "o", 220.0e3);    n.R ("pb", "t", 220.0e3);
        n.R ("o", "0", 1.0e6);
        return volume;
    }
    // The print reads 50n at the cathode, which makes a treble booster of the way the dry sound takes:
    // 9 dB more at 10 kHz and 4 dB less bass. 25u, as at the first playback tube, leaves it round and even.
    // Inputs: jack. Outputs: "n" behind the coupling capacitor, jack with silent echo.
    struct Pots { int record, volume; };
    static Pots preamp (Net& n)
    {
        n.supply ("b", kPlateSupply);
        n.input ("in");
        n.R ("in", "g", 100.0e3);   n.R ("g", "0", 100.0e3);    n.C ("g", "0", 150.0e-12);   // the tube's own capacitance
        n.triode ("p", "g", "k", tube(), Net::Use::full);
        n.R ("p", "b", 221.0e3);    n.R ("k", "0", 4.7e3);      n.C ("k", "0", 25.0e-6);
        n.C ("p", "n", 0.2e-6);
        Pots p {};
        p.record = n.pot ("0", "rw", "n", 500.0e3, circuit::Taper::linear);
        n.R ("rw", "0", 420.0e3);                                // 220k and the grid network of the record stage
        n.R ("pb", "0", 100.0e3);
        p.volume = balance (n);
        n.output ("n"); n.output ("o");
        return p;
    }
    static int output (Net& n) { n.input ("n"); n.input ("pb"); const int p = balance (n); n.output ("o"); return p; }

    // Inputs: "n" and the playback amplifier. Output: volts over 4.7k at the record head.
    struct Record { int level, repeats; };
    static Record record (Net& n)
    {
        n.supply ("b", kPlateSupply);
        n.input ("n"); n.input ("pb");
        Record r {};
        r.level = n.pot ("0", "rw", "n", 500.0e3, circuit::Taper::linear);
        n.R ("rw", "g", 220.0e3);   n.C ("rw", "g", 220.0e-12);
        r.repeats = n.pot ("0", "w", "pb", 500.0e3, circuit::Taper::linear, 0.35);
        n.R ("w", "g", 1.0e6);
        n.R ("g", "x", 100.0e3);    n.R ("x", "0", 100.0e3);    n.C ("x", "0", 10.0e-9);
        n.triode ("p", "g", "k", tube(), Net::Use::full);
        n.R ("p", "b", 100.0e3);    n.C ("p", "0", 470.0e-12);  n.R ("k", "0", 2.2e3);      n.C ("k", "0", 50.0e-9);
        n.C ("p", "h", 0.1e-6);     n.R ("h", "0", 4.7e3);
        n.output ("h");
        return r;
    }
    // Input: playback head. Output: "pb". The second triode has no cathode resistor: its
    // grid current through 3.3M is the bias, and grows with loud repeats.
    static void playback (Net& n)
    {
        n.supply ("b", kPlateSupply);
        n.input ("i");
        n.R ("b", "b1", 47.0e3);     // 47k on one sheet, 470k on the other; 90 V at the first plate belong to 47k
        n.triode ("p1", "i", "k1", tube(), Net::Use::smallSignal);
        n.R ("k1", "0", 4.7e3);     n.C ("k1", "0", 25.0e-6);
        n.R ("p1", "s", 220.0e3);   n.C ("s", "0", 0.1e-6);     n.R ("s", "b1", 100.0e3);
        n.C ("p1", "q", 10.0e-9);   n.R ("q", "0", 2.2e3);      // the equaliser: 22 us
        n.C ("p1", "g2", 20.0e-9);  n.R ("g2", "0", 3.3e6);
        n.triode ("p2", "g2", "0", tube(), Net::Use::full);
        n.R ("p2", "b1", 220.0e3);  n.C ("p2", "0", 470.0e-12);
        n.C ("p2", "pb", 20.0e-9);  n.R ("pb", "0", 295.0e3);
        n.output ("pb");
    }
    // Efficiency of the heads is not printed. 0 VU is -12 dBFS at the jack (2.66 V at the
    // record head), so that the record tube bends before the tape does; the playback head's
    // output makes the repeats run away near 8.5 of the pot, as the maker's text says.
    static constexpr double kFluxPerVolt = 0.391 / 2.664, kHeadVolts = 0.0784, kOnset = 8.8;
    // What reaches the first grid of a sound at the jack, and what brings it back behind the mixer: a guitar
    // warms the tube, 3 % of second harmonic at -12 dBFS, and does not bend it. kWet: the echo 2 dB softer than the sound at full Mix.
    static constexpr double kGrid = 0.3, kBack = 1.95, kWet = 0.64;
};
} // namespace mr::delay
