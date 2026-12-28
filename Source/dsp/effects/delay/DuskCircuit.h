#pragma once
// The single-chip pedal as four netlists, cut where an op-amp or the chips stand
// between two halves. Tests solve the same parts one by one.

#include "Bucket.h"
#include "Net.h"

namespace mr::delay
{
struct DuskCircuit
{
    static constexpr double kSupply = 9.0, kBias = 4.7;       // volts, the bias as measured
    static constexpr double kCompressorRest = 3.03, kChainRest = 4.69;
    static constexpr double kRectifier = 0.22e-6;
    // Limits, volts from rest. The op-amp swings to about 1.5 V from its rails; the
    // chip's 1.9 V at 15 V are scaled to 9 V.
    static constexpr double kOpampLow = -3.2, kOpampHigh = 2.8, kCellLow = -2.5, kCellHigh = 4.5, kChainLimit = 1.14;
    static circuit::BjtModel follower() { return { 1.0e-14, 300.0, 2.0 }; }

    // Input follower and treble lift. Input: volts at the jack. Output: op-amp.
    static void front (Net& n)
    {
        n.supply ("vb", kBias); n.supply ("vc", kSupply);
        n.input ("in");
        n.R ("in", "0", 1.0e6);     n.R ("in", "c1", 10.0e3);   n.C ("c1", "b", 47.0e-9);
        n.R ("b", "vb", 470.0e3);
        n.bjt ("vc", "b", "e", follower(), Net::Use::smallSignal);
        n.R ("e", "0", 10.0e3);     n.C ("e", "a", 1.0e-6);
        n.C ("a", "x", 6.8e-9);     n.R ("x", "m", 10.0e3);     n.R ("a", "m", 47.0e3);
        n.R ("m", "o", 47.0e3);     n.C ("m", "o", 100.0e-12);
        n.opamp ("vb", "m", "o");
        n.output ("o");
    }
    // Three poles in front of the chain. Input: compressor output.
    static void before (Net& n)
    {
        n.supply ("vc", kSupply);
        n.input ("i", kCompressorRest);
        n.R ("i", "a", 10.0e3);     n.C ("a", "0", 6.8e-9);
        n.R ("a", "b", 10.0e3);     n.C ("b", "e", 82.0e-9);
        n.R ("b", "c", 10.0e3);     n.C ("c", "0", 330.0e-12);
        n.bjt ("vc", "c", "e", follower(), Net::Use::full);
        n.R ("e", "0", 10.0e3);     n.C ("e", "o", 1.0e-6);     n.R ("o", "0", 100.0e3);
        n.output ("o");
    }
    // Three and two poles behind it. Input: the chain's two outputs, joined by the middle
    // of the 10k balance trimmer. Output: the expander's input pins, 10k and 20k to its reference.
    static void after (Net& n)
    {
        n.supply ("vc", kSupply);
        n.input ("i", kChainRest);
        n.R ("i", "a", 12.5e3);     n.C ("a", "0", 2.2e-9);
        n.R ("a", "b", 10.0e3);     n.C ("b", "e", 33.0e-9);
        n.R ("b", "c", 10.0e3);     n.C ("c", "0", 1.0e-9);
        n.bjt ("vc", "c", "e", follower(), Net::Use::full);
        n.R ("e", "0", 10.0e3);
        n.R ("e", "x", 10.0e3);     n.C ("x", "y", 39.0e-9);
        n.R ("x", "z", 10.0e3);     n.C ("z", "0", 330.0e-12);
        n.bjt ("vc", "z", "y", follower(), Net::Use::full);
        n.R ("y", "0", 10.0e3);     n.C ("y", "o", 1.0e-6);     n.R ("o", "0", 6.667e3);
        n.output ("o");
    }
    // Both pots, the summing node of the compressor and the output mixer. The expander's
    // coupling capacitor feeds two equal pots; it is split between them so that the
    // echo can have its own gain.
    // Inputs: lifted signal to the compressor, the same to the mixer, expander to the
    // repeat pot, expander to the echo pot. Outputs: mixer, then the volts over the two
    // resistors into the summing node (20k and 22k).
    struct Pots { int intensity, echo; };
    static Pots mixer (Net& n)
    {
        for (const char* name : { "lift", "dry", "repeat", "wet" }) n.input (name);
        n.C ("lift", "s1", 10.0e-6);   n.R ("s1", "0", 20.0e3);
        Pots p {};
        n.C ("repeat", "r3", 0.5e-6);
        p.intensity = n.pot ("0", "r2", "r3", 50.0e3, circuit::Taper::linear);
        n.C ("r2", "s2", 0.1e-6);      n.R ("s2", "0", 22.0e3);
        n.C ("wet", "e3", 0.5e-6);
        p.echo = n.pot ("0", "e2", "e3", 50.0e3, circuit::Taper::linear);
        n.C ("e2", "e1", 1.0e-6);      n.R ("e1", "m", 47.0e3);
        n.R ("dry", "m", 47.0e3);
        n.R ("m", "o", 47.0e3);        n.C ("m", "o", 100.0e-12);
        n.C ("m", "t", 6.8e-9);        n.R ("t", "o", 10.0e3);
        n.opamp ("0", "m", "o");
        n.R ("o", "q", 470.0);         n.C ("q", "out", 1.0e-6);  n.R ("out", "0", 100.0e3);
        n.output ("out"); n.output ("s1"); n.output ("s2");
        return p;
    }
    // Share of the expander's output that reaches the summing node, against the 20k of
    // the input: the pot, loaded by 22k.
    static double repeatGain (double turn) noexcept { return turn * 20.0 / (22.0 + 50.0 * turn * (1.0 - turn)); }
    static constexpr double kOnset = 7.0;                    // Intensity at which the loop starts by itself, near 200 ms
};
} // namespace mr::delay
