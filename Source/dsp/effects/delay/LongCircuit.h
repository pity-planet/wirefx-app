#pragma once
// The two-chip machine as netlists. All of it is op-amps, so every part is linear up
// to the rails; the chips and the compander stand between the parts.

#include "Bucket.h"
#include "Net.h"

namespace mr::delay
{
struct LongCircuit
{
    static constexpr double kRail = 6.0;                      // volts around the middle of -15 V
    static constexpr double kRectifier = 1.0e-6;
    static constexpr double kPressLoad = 20.0e3 * 68.0e3 / 88.0e3, kOpenLoad = 27.5e3; // 68k beside, 7.5k in front of the internal 20k
    static constexpr double kLeak = 1.5e6 / 1.51e6;           // 1.5M across the expander's rectifier capacitor
    static constexpr double kChainLimit = 1.9;                // 3.8 V peak to peak
    // Triangle oscillator: R50 / (4 R51 R52 C).
    static constexpr double rate (double farads) noexcept { return 910.0e3 / (4.0 * 910.0e3 * 120.0e3 * farads); }

    // Input: jack. Output: op-amp, which is also the dry signal.
    static int preamp (Net& n)
    {
        n.input ("in");
        n.R ("in", "0", 2.2e6);     n.C ("in", "a", 100.0e-9);  n.R ("a", "m", 100.0e3);
        n.C ("m", "o", 27.0e-12);   n.R ("m", "x", 22.0e3);
        const int level = n.pot ("x", "o", "o", 1.0e6, circuit::Taper::audio, 0.33);
        n.opamp ("0", "m", "o");
        n.output ("o");
        return level;
    }
    // Inputs: preamp, expander. Outputs: volts over the compressor's input resistor,
    // and the x2 stage in front of it.
    static int lift (Net& n)
    {
        n.input ("pre"); n.input ("echo");
        n.C ("pre", "n", 1.2e-9);   n.R ("pre", "n", 100.0e3);
        n.C ("echo", "t1", 0.47e-6); n.R ("t1", "t", 1.0e3);    n.C ("t", "0", 47.0e-9);
        const int feedback = n.pot ("0", "w", "t", 10.0e3, circuit::Taper::audio, 0.35);
        n.C ("w", "w1", 22.0e-9);   n.R ("w1", "n", 100.0e3);
        n.R ("m", "y", 200.0e3);    n.R ("m", "g", 200.0e3);    n.C ("g", "0", 1.0e-6);
        n.opamp ("n", "m", "y");
        n.C ("y", "s", 0.22e-6);    n.R ("s", "0", kPressLoad);
        n.output ("s"); n.output ("y");
        return feedback;
    }
    // Input: compressor. Output: pin of the first chip.
    static void before (Net& n)
    {
        n.input ("i");
        n.R ("i", "a", 24.0e3);     n.R ("a", "0", 51.0e3);     n.R ("a", "b", 16.0e3);
        n.C ("a", "o", 2.7e-9);     n.C ("b", "0", 2.7e-9);
        n.R ("m", "0", 33.0e3);     n.R ("m", "o", 33.0e3);     n.opamp ("b", "m", "o");
        n.R ("o", "r", 1.0e3);      n.C ("r", "0", 33.0e-9);
        n.C ("r", "p", 1.0e-6);     n.R ("p", "0", 107.0e3);
        n.output ("p");
    }
    // Input: second chip. Output: the expander's input pins. The trimmer in the second gain
    // stage stands where the loop starts by itself between one half and three quarters
    // of the Feedback pot, as the published procedure asks.
    static constexpr double kGain2 = 85.0e3;
    static void after (Net& n)
    {
        n.input ("i");
        n.R ("i", "p", 1.25e3);     n.R ("p", "0", 100.0e3);    n.C ("p", "q", 0.22e-6);
        n.R ("q", "m1", 680.0e3);   n.R ("m1", "a", 100.0e3 + kGain2); n.opamp ("0", "m1", "a");
        n.R ("a", "b", 16.0e3);     n.R ("b", "c", 16.0e3);     n.C ("b", "d", 2.7e-9);  n.C ("c", "0", 2.7e-9);
        n.R ("m2", "g2", 24.3e3);   n.C ("g2", "0", 4.7e-6);    n.R ("m2", "d", 33.2e3); n.opamp ("c", "m2", "d");
        n.R ("d", "e", 470.0);      n.C ("e", "0", 47.0e-9);
        n.R ("e", "f", 15.0e3);     n.R ("f", "g", 16.0e3);     n.C ("f", "h", 2.7e-9);  n.C ("g", "0", 2.7e-9);
        n.R ("m3", "g3", 39.0e3);   n.C ("g3", "0", 4.7e-6);    n.R ("m3", "h", 15.0e3); n.opamp ("g", "m3", "h");
        n.C ("h", "o", 1.0e-6);     n.R ("o", "0", 6.667e3);
        n.output ("o");
    }
    // Inputs: preamp, expander. Output: jack.
    static int mixer (Net& n)
    {
        n.input ("pre"); n.input ("echo");
        n.R ("echo", "m", 240.0e3); n.R ("m", "o", 180.0e3);    n.C ("m", "o", 150.0e-12);
        n.R ("m", "x", 330.0e3);    n.C ("x", "o", 120.0e-12);  n.opamp ("0", "m", "o");
        n.C ("o", "wet", 10.0e-6);
        n.C ("pre", "dry", 47.0e-6); n.R ("dry", "0", 47.0e3);
        const int blend = n.pot ("dry", "w", "wet", 10.0e3, circuit::Taper::linear, 0.45);
        n.R ("w", "out", 150.0);    n.R ("out", "0", 1.0e6);
        n.output ("out");
        return blend;
    }
    static constexpr double kOnset = 7.1;                     // Feedback at which the loop starts by itself
};
} // namespace mr::delay
