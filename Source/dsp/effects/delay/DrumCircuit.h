#pragma once
// Electronics of the tube machine with the magnetic drum, from a restorer's redraw.

#include "Net.h"

#include <cmath>

namespace mr::delay
{
struct DrumCircuit
{
    // The redraw numbers its three supplies but gives no volts. These meet the printed
    // plate voltages within a fifth.
    static constexpr double kSupply1 = 250.0, kSupply2 = 240.0, kSupply3 = 172.0;
    static circuit::TriodeModel high() { return { 100.0, 1.4, 1060.0, 600.0, 300.0, 0.05 }; }  // 12AX7; grid current as in the other tube machine
    static circuit::TriodeModel low()  { return { 21.5, 1.3, 1180.0, 84.0, 300.0, 0.01 }; }    // 12AU7

    // Input stage. Input: jack behind the pad. Output: the dry signal.
    static void input (Net& n)
    {
        n.supply ("b", kSupply3);
        n.input ("in");
        n.C ("in", "g", 47.0e-9);   n.R ("g", "0", 1.0e6);
        n.triode ("p", "g", "0", high(), Net::Use::smallSignal);
        n.R ("p", "b", 100.0e3);    n.C ("p", "dry", 47.0e-9);
        n.R ("dry", "0", 500.0e3);  n.R ("dry", "0", 1.0e6);
        n.output ("dry");
    }
    // Two triodes on one plate resistor. Inputs: dry, delayed. Output: into the record stage's 330k.
    struct Mixer { int input, length; };
    static Mixer mixer (Net& n)
    {
        n.supply ("b", kSupply2);
        n.input ("dry"); n.input ("late");
        Mixer m {};
        m.input = n.pot ("0", "w", "dry", 500.0e3, circuit::Taper::linear);
        n.C ("w", "g1", 10.0e-9);   n.R ("g1", "0", 1.0e6);
        n.triode ("p", "g1", "k1", high(), Net::Use::full);
        n.R ("k1", "0", 560.0);
        m.length = n.pot ("foot", "lw", "late", 250.0e3, circuit::Taper::linear, 0.4);
        n.R ("foot", "0", 47.0e3);
        n.C ("lw", "g2", 10.0e-9);  n.R ("g2", "0", 1.0e6);     n.C ("g2", "0", 470.0e-12);
        n.triode ("p", "g2", "k2", high(), Net::Use::full);
        n.R ("k2", "0", 560.0);
        n.R ("p", "b", 47.0e3);     n.C ("p", "o", 47.0e-9);    n.R ("o", "0", 450.0e3);
        n.output ("o");
        return m;
    }
    // Input: mixer. Outputs: volts over 27k and the head (2k), grid.
    static void record (Net& n)
    {
        n.supply ("b", kSupply1);
        n.input ("i");
        n.R ("i", "g", 330.0e3);    n.C ("i", "g", 150.0e-12);
        n.R ("g", "m", 120.0e3);    n.R ("m", "0", 560.0e3);    n.C ("m", "0", 10.0e-9);
        n.triode ("p", "g", "k", low(), Net::Use::full);
        n.R ("k", "0", 1.5e3);      n.C ("k", "0", 22.0e-9);
        n.R ("p", "b", 47.0e3);     n.C ("p", "q", 47.0e-9);    n.R ("q", "0", 29.0e3);
        n.output ("q"); n.output ("g");
    }
    // Input: electromotive force of the head, 0.9 H and 600 ohm with 220 pF across it. Its iron
    // losses, 150k beside the coil, are an estimate. Output: behind the coupling capacitor.
    // The trapezoidal rule would lower the resonance at 11.3 kHz; coil and capacitor are
    // made smaller by what it bends at the rate the netlist runs at.
    static int playback (Net& n, double rate)
    {
        const double turn = 3.14159265358979 * 11300.0 / rate, warp = turn / std::tan (turn);
        n.supply ("b", kSupply3);
        n.input ("emf");
        n.R ("emf", "h1", 600.0);   n.L ("h1", "h", 0.9 * warp); n.R ("h1", "h", 150.0e3); n.C ("h", "0", 220.0e-12 * warp);
        n.C ("h", "g", 2.2e-9);     n.R ("g", "0", 10.0e6);
        n.triode ("p", "g", "0", high(), Net::Use::smallSignal);
        n.R ("p", "b", 47.0e3);     n.C ("p", "a", 22.0e-9);
        const int treble = n.resistor ("a", "0", kTrebleTrim);
        n.C ("p", "0", 330.0e-12);  n.C ("p", "o", 10.0e-9);    n.R ("o", "0", 500.0e3);
        n.output ("o"); n.output ("h");
        return treble;
    }
    // Tone stage, volume, output mixer and follower. Inputs: heads behind their level
    // trimmers, dry. Output: jack.
    struct Output { int tone, volume; };
    static Output output (Net& n)
    {
        const auto small = Net::Use::smallSignal;
        n.supply ("b2", kSupply2);  n.supply ("b3", kSupply3);
        n.input ("heads"); n.input ("dry");
        Output o {};
        n.R ("heads", "g3", 350.0e3);                            // mixing resistor and trimmer
        n.C ("g3", "p3", 1.7e-12);                               // the tube's own, multiplied by its gain
        n.triode ("p3", "g3", "k3", high(), small);
        n.R ("k3", "0", 1.5e3);     n.C ("k3", "0", 22.0e-9);   n.R ("p3", "b2", 47.0e3);
        n.C ("p3", "a", 22.0e-9);
        o.tone = n.pot ("0", "w", "a", 1.0e6, circuit::Taper::linear);
        n.C ("a", "w", 2.2e-9);     n.R ("w", "0", 47.0e3);
        o.volume = n.pot ("0", "v", "a", 500.0e3, circuit::Taper::audio, 0.6);
        n.R ("v", "s", 470.0e3);    n.R ("dry", "s", 330.0e3);  n.R ("s", "0", 47.0e3);
        n.C ("s", "g4", 10.0e-9);   n.R ("g4", "t4", 1.0e6);
        n.triode ("b3", "g4", "k4", high(), small);
        n.R ("k4", "t4", 1.5e3);    n.R ("t4", "0", 47.0e3);
        n.C ("k4", "out", 270.0e-9); n.R ("out", "0", 47.0e3);
        n.output ("out"); n.output ("a");
        return o;
    }
    // Levels at 0 VU as printed: 800 mV rms into the record stage, 500 mV behind the playback
    // stages and at the volume pot.
    static constexpr double kPad = 0.0033;                    // jack to the first grid: -18 dBFS is 0 VU with Input Volume at 5
    static constexpr double kFluxPerVolt = 0.391 / 1.778;
    static constexpr double kHeadVolts = 0.152;               // per unit of flux at 1 kHz, before losses
    static constexpr double kLevelTrim = 0.0813;              // T4
    static constexpr double kMakeUp = 45.0;                   // 32 dB lost in the pad and the passive mixer
    static constexpr double kOnset = 9.0;                     // Length of Swell at which one head starts to sing
    // Heads 34 mm apart on a drum of 453 mm/s. With 12 um between head and wire and the treble
    // trimmers T5 nearly shut the path from head to head is flat within 1.5 dB from 500 Hz
    // to 10 kHz and 3 dB down at 12 kHz, the published limit of the machine.
    static constexpr double kLastHead = 136.0, kAway = 12.0, kTrebleTrim = 200.0;
};
} // namespace mr::delay
