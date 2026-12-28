#pragma once
// Electronics of the two free-running loop machines, from the service notes. The bigger
// one has a bass and treble stage in the echo, the smaller one a plain transistor.

#include "Net.h"

namespace mr::delay
{
struct LoopCircuit
{
    enum class Model { tone, plain };                         // with and without the tone stage
    static constexpr double kSupply = 17.0;
    static circuit::BjtModel npn() { return { 1.0e-14, 250.0, 2.0 }; }
    static circuit::BjtModel pnp() { return { 1.0e-14, 200.0, 2.0, true }; }

    // Two equal amplifiers: a low-noise pair with a follower, feedback to 270 ohm.
    static void amplifier (Net& n, const char* in, double emitterCap)
    {
        const auto small = Net::Use::smallSignal;
        n.supply ("v17", kSupply);  n.R ("v17", "v", 820.0);    n.C ("v", "0", 100.0e-6);
        n.C (in, "a", 1.0e-6);      n.R ("a", "b", 1.0e3);
        n.R ("v", "sv", 15.0e3);    n.C ("sv", "0", 100.0e-6);
        n.R ("sv", "p", 82.0e3);    n.R ("p", "0", 56.0e3);     n.R ("p", "b", 47.0e3);
        n.C ("c1", "b", 100.0e-12);
        n.bjt ("c1", "b", "e1", npn(), small);
        n.R ("c1", "v", 15.0e3);    n.R ("e1", "0", 39.0e3);    n.C ("e1", "f", emitterCap);  n.R ("f", "0", 270.0);
        n.bjt ("c2", "c1", "e2", pnp(), small);
        n.R ("e2", "k2", 180.0);    n.R ("k2", "v", 1.5e3);     n.C ("k2", "v", 100.0e-6);
        n.R ("c2", "0", 10.0e3);    n.C ("c2", "0", 470.0e-12);
        n.bjt ("v", "c2", "o", npn(), small);
        n.R ("o", "0", 5.6e3);
    }
    // Input: the instrument jack. Output: J, the dry signal. The microphone inputs are shut.
    static int preamp (Net& n)
    {
        n.input ("in");
        n.R ("in", "v3", 8.2e3);    n.C ("in", "v3", 1.0e-9);
        const int volume = n.pot ("0", "w3", "v3", 10.0e3, circuit::Taper::linear);
        n.R ("w3", "n6", 47.0e3);
        n.R ("n6", "0", 4.7e3);     n.R ("n6", "0", 4.7e3);     n.R ("n6", "0", 100.0e3);
        amplifier (n, "n6", 100.0e-6);
        n.C ("c1", "c2", 47.0e-12); n.R ("f", "o", 120.0e3);
        n.C ("o", "j", 10.0e-6);    n.R ("j", "0", 17.0e3);
        n.output ("j");
        return volume;
    }
    // Input: the heads. Outputs: the amplifier, and the same behind its coupling capacitor into 20k.
    static void playback (Net& n)
    {
        n.input ("in");
        amplifier (n, "in", 22.0e-6);
        n.C ("p", "e1", 47.0e-6);                               // bootstrap of the bias
        n.C ("o", "f", 6.8e-9);                                 // the playback equaliser
        n.C ("o", "x", 0.1e-6);     n.R ("x", "0", 20.0e3);
        n.output ("o"); n.output ("x");
    }
    // Echo pot and what it feeds, up to the base of the next transistor.
    static int echoPot (Net& n, Model model)
    {
        const int pot = n.pot ("0", "w6", "pb", 20.0e3, circuit::Taper::linear);
        if (model == Model::tone)
        {
            n.R ("w6", "a6", 1.0e3); n.C ("a6", "echo", 0.47e-6); n.C ("echo", "0", 4.7e-9);
            n.R ("echo", "0", 47.0e3 * 100.0e3 / 147.0e3);
        }
        else
        {
            n.R ("w6", "a6", 22.0e3); n.C ("a6", "echo", 0.47e-6);
            n.R ("echo", "0", 27.0e3 * 68.0e3 / 95.0e3); n.R ("echo", "0", 550.0e3);
        }
        n.output ("echo");
        return pot;
    }
    // Mixing node, both record stages, the repeat path and the echo pot. Inputs: J and the
    // playback amplifier. Outputs: volts over the 6.8k in front of the record head, echo.
    // Both transistors are on their full curves: they are what clips.
    struct Pots { int intensity, echo; };
    static Pots record (Net& n, Model model)
    {
        n.supply ("v", kSupply);
        n.input ("j"); n.input ("play");
        Pots p {};
        n.C ("play", "pb", 0.1e-6);
        n.R ("pb", "n19", 10.0e3 + kIntensityTrim); n.C ("n19", "0", 2.2e-9);
        // The wiper is driven, the ends lie at the mixing node and at ground.
        p.intensity = n.pot ("0", "n19", "n12", 20.0e3, circuit::Taper::linear, 0.4);
        n.R ("j", "n12", 27.0e3);
        n.C ("n12", "a3", 1.0e-6);  n.R ("a3", "b3", 1.0e3);
        n.R ("b3", "0", 470.0e3);   n.R ("b3", "c3", 1.0e6);    n.C ("b3", "c3", 100.0e-12);
        n.bjt ("c3", "b3", "e3", npn(), Net::Use::full);
        n.R ("c3", "v", 10.0e3);    n.R ("e3", "0", 1.0e3);
        n.C ("c3", "r1", 10.0e-6);  n.R ("r1", "w11", 10.0e3);  n.R ("w11", "0", 32.0e3); // trimmer in the middle, 22k at its foot
        n.R ("w11", "a4", 27.0e3);  n.C ("a4", "b4", 1.0e-6);
        n.R ("b4", "v", 150.0e3);   n.R ("b4", "0", 22.0e3);
        n.bjt ("c4", "b4", "e4", npn(), Net::Use::full);
        n.R ("c4", "v", 4.7e3);     n.R ("e4", "0", 1.0e3);     n.C ("e4", "0", 68.0e-9);
        n.C ("c4", "h", 1.0e-6);    n.R ("h", "0", 6.8e3);      // the bias trap and the head are small beside it
        n.output ("h");
        p.echo = echoPot (n, model);
        return p;
    }
    // The echo pot alone, for a second channel of heads.
    static int sideEcho (Net& n, Model model)
    {
        n.input ("play");
        n.C ("play", "pb", 0.1e-6); n.R ("pb", "0", 20.0e3 + kIntensityTrim);
        return echoPot (n, model);
    }
    // Inputs: echo, dry signal J. Output: jack.
    struct Tone { int bass, treble; };
    static Tone output (Net& n, Model model)
    {
        const auto small = Net::Use::smallSignal;
        n.supply ("v", kSupply);
        n.input ("echo", model == Model::tone ? 11.0 : 4.5); n.input ("j");
        Tone t { -1, -1 };
        if (model == Model::tone)
        {
            n.bjt ("v", "echo", "e7", npn(), small);
            n.R ("e7", "0", 39.0e3);    n.C ("e7", "l", 1.0e-6);    n.R ("l", "0", 1.0e6);
            n.R ("l", "bl", 10.0e3);    n.C ("bl", "bw", 39.0e-9);  n.C ("bw", "br", 39.0e-9);  n.R ("br", "oa", 10.0e3);
            t.bass = n.pot ("br", "bw", "bl", 100.0e3, circuit::Taper::linear);
            n.R ("bw", "s", 10.0e3);
            t.treble = n.pot ("oa", "tw", "l", 100.0e3, circuit::Taper::linear);
            n.C ("tw", "t2", 3.9e-9);   n.R ("t2", "s", 4.7e3);
            n.C ("s", "b8", 4.7e-6);    n.R ("b8", "0", 27.0e3);    n.R ("b8", "v", 68.0e3);
            n.bjt ("c8", "b8", "e8", npn(), small);
            n.R ("e8", "0", 2.2e3);     n.C ("e8", "0", 47.0e-6);   n.C ("c8", "oa", 4.7e-6);
        }
        else
        {
            n.bjt ("c8", "echo", "e8", npn(), small);
            n.R ("e8", "0", 2.2e3);     n.C ("b9", "v", 470.0e-12);
        }
        n.R ("c8", "v", 3.9e3);     n.R ("c8", "b9", 22.0e3);
        n.C ("j", "d1", 0.33e-6);   n.R ("d1", "b9", 15.0e3);
        n.R ("b9", "d2", 37.0e3);   n.C ("d2", "0", 0.47e-6);   // the idle direct amplifier
        n.bjt ("v", "b9", "e9", npn(), small);
        n.R ("e9", "0", 4.7e3);     n.C ("e9", "out", 10.0e-6); n.R ("out", "0", 1.0e6);
        n.output ("out"); n.output ("c8");
        return t;
    }

    // Levels at 0 VU: 390 mV rms at J, 550 mV rms behind the playback amplifier at 1 kHz.
    static constexpr double kPad = 0.273;                     // jack to VR3: -18 dBFS is 0 VU with Input Volume at 5
    static constexpr double kFluxPerVolt = 0.391 / 1.0245;    // record head: 1.02 V at 1 kHz over the 6.8k
    static constexpr double kHeadVolts = 11.1e-3 / 0.391;     // per unit of flux at 1 kHz, before losses: the 550 mV with 5 um at 276 mm/s
    static constexpr double kDryGain = 2.15;                  // makes up for the passive mixer in front of the last transistor
    static constexpr double kIntensityTrim = 5.0e3;           // of 50k: the loop starts by itself near 7.5 of 10
    static constexpr double kOnset = 7.5;
    // Transport: 27.6 mm from the record head to the first playback head, loop of 4.5 m,
    // 120 to 400 mm/s. The loss model stays at the slowest speed for longer times.
    static constexpr double kFirstHead = 27.6, kLoop = 4500.0, kSlowest = 120.0;
};
} // namespace mr::delay
