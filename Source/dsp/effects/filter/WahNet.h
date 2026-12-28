#pragma once
// The two-transistor wah with a coil, as a netlist. One topology, one set of values
// per pedal. The tests build it as well, to look at nodes the block does not show.

#include "Network.h"

namespace mr::filter
{
struct WahValues
{
    // Input: optional follower, then a resistor and a capacitor into the first base.
    bool   follower = false;                // 10 nF, 2.2 M and 1.8 M, 22 pF, then a Darlington
    double inputR = 68.0e3, inputC = 10.0e-9;
    double baseR = 1.5e3;                   // base to the tuned node
    // First transistor.
    double gain = 290.0;                    // current gain of both transistors
    double collectorR = 22.0e3, emitterR = 470.0;   // 0: emitter on ground
    double feedbackR = 470.0e3;             // collector to the cold end of the coil
    double dividerR = 100.0e3;              // cold end of the coil to ground, 0: not fitted
    double coldC = 4.7e-6;                  // the same point for alternating current
    // Resonator.
    double coil = 0.5, coilR = 40.0, dampingR = 33.0e3;
    double sweepC = 10.0e-9;
    // Output, treadle pot, follower.
    double outputC = 0.22e-6;
    double seriesR = 0.0, loadR = 0.0;      // attenuator before the pot, 0: not fitted
    double pot = 100.0e3, wiperC = 0.22e-6;
    double secondBaseR = 470.0e3;
    bool   secondFromSupply = false;        // the second base is fed from the supply instead of the first collector
    double secondCollectorR = 1.0e3;        // 0: collector on the supply
    double secondEmitterR = 10.0e3;
};

struct WahParts { int pot = 0, damping = 0; };

// Nodes: in, b1, c1, e1, cold, t (tuned node), top (output, upper end of the pot),
// w (wiper), b2, c2, e2, vcc.
// A damping resistor that never moves costs nothing when the treadle does: say so.
inline WahParts describeWah (Netlist& n, const WahValues& v, bool dampingMoves = true)
{
    WahParts parts;
    const Transistor q { 1.0e-14, v.gain, 2.0 };
    n.supply ("vcc", 9.0);

    const char* source = "in";
    if (v.follower)
    {
        n.C ("in", "b0", 10.0e-9); n.R ("b0", "0", 2.2e6); n.R ("b0", "vcc", 1.8e6 + 1.0e3); n.C ("b0", "0", 22.0e-12);
        n.opamp ("b0", "e0", "e0");
        source = "e0";
    }
    n.R (source, "i1", v.inputR);   n.C ("i1", "b1", v.inputC);
    n.R ("b1", "t", v.baseR);
    n.R ("vcc", "c1", v.collectorR);
    n.R ("c1", "cold", v.feedbackR);
    n.C ("cold", "0", v.coldC);
    if (v.dividerR > 0.0) n.R ("cold", "0", v.dividerR);
    n.R ("cold", "coil", v.coilR);  n.L ("coil", "t", v.coil);
    if (dampingMoves) parts.damping = n.movable ("cold", "t", v.dampingR); else n.R ("cold", "t", v.dampingR);
    if (v.emitterR > 0.0) { n.npn ("c1", "b1", "e1", q); n.R ("e1", "0", v.emitterR); }
    else                    n.npn ("c1", "b1", "0", q);

    if (v.seriesR > 0.0) { n.C ("c1", "x1", v.outputC); n.R ("x1", "top", v.seriesR); }
    else                   n.C ("c1", "top", v.outputC);
    if (v.loadR > 0.0) n.R ("top", "0", v.loadR);
    parts.pot = n.pot ("0", "w", "top", v.pot);
    n.C ("w", "b2", v.wiperC);
    n.R (v.secondFromSupply ? "vcc" : "c1", "b2", v.secondBaseR);
    if (v.secondCollectorR > 0.0) { n.R ("vcc", "c2", v.secondCollectorR); n.npn ("c2", "b2", "e2", q); }
    else                            n.npn ("vcc", "b2", "e2", q);
    n.R ("e2", "0", v.secondEmitterR);
    n.C ("e2", "t", v.sweepC);
    return parts;
}

// The parts of each pedal. Everything not named is the default above.
namespace wahs
{
inline WahValues ringCore()   { WahValues v; v.coil = 0.530; v.coilR = 35.5; v.coldC = 4.0e-6; return v; }
inline WahValues cubeCore()   { WahValues v; v.coil = 0.511; v.coilR = 39.5; v.gain = 300.0; return v; }
inline WahValues cupCore()    { WahValues v; v.coil = 0.566; v.coilR = 32.6; v.coldC = 4.0e-6; return v; }
inline WahValues buffered()   { WahValues v; v.follower = true; v.gain = 600.0; v.emitterR = 390.0; v.dividerR = 82.0e3; v.coil = 0.487; v.coilR = 40.0; v.dampingR = 20.0e3; return v; } // 33 k as printed and, fitted, 51 k for the losses of the core: with the 33 k alone the middle is half as wide as measured (Q 9.4, 4.0, 1.9)
inline WahValues bright()     { WahValues v; v.gain = 600.0; v.emitterR = 510.0; return v; }
inline WahValues deep()       { WahValues v = bright(); v.emitterR = 390.0; v.baseR = 2.0e3; v.dampingR = 39.0e3; v.sweepC = 13.3e-9; return v; }
inline WahValues lowSwing()
{
    WahValues v;
    v.inputR = 48.0e3; v.inputC = 47.0e-9; v.baseR = 4.7e3; v.gain = 225.0; v.collectorR = 10.0e3; v.emitterR = 120.0;
    v.feedbackR = 1.5e6; v.dividerR = 0.0; v.coldC = 6.0e-6; v.coilR = 38.0; v.dampingR = 47.0e3;
    v.outputC = 1.0e-6; v.pot = 25.0e3; v.wiperC = 1.0e-6; v.secondBaseR = 620.0e3; v.secondFromSupply = true;
    v.secondCollectorR = 0.0; v.secondEmitterR = 8.2e3;
    return v;
}
inline WahValues longThrow()
{
    WahValues v;
    v.inputR = 100.0e3; v.gain = 350.0; v.emitterR = 0.0; v.dividerR = 0.0; v.coldC = 10.0e-6; v.coilR = 28.1;
    v.seriesR = 100.0e3; v.loadR = 100.0e3; v.secondCollectorR = 0.0;
    return v;
}
} // namespace wahs
} // namespace mr::filter
