#pragma once
// Preamplifier, phase splitter and two rectifier diodes on one resistor: the octave
// maker of the flocked fuzz, which a later swell pedal took over with its sound.
#include "IconParts.h"

namespace mr::fuzz::icon
{
struct Splitter
{
    int octave = 0, sustain = 0;

    // Output: the wiper of the Sustain pot, loaded with what the next transistor takes.
    void build (Net& n, Front& front)
    {
        const BjtModel q = silicon (300.0);
        front.addTo (n);
        n.supply ("va", "0", kBattery);
        n.R ("jack", "0", 1.0e6); n.C ("jack", "b1", 100.0e-9);
        n.bjt ("c1", "b1", "e1", q); n.R ("va", "c1", 47.0e3); n.R ("e1", "0", 1.0e3);
        n.R ("b1", "m", 47.0e3); n.R ("m", "0", 100.0e3); n.C ("m", "0", 100.0e-9); n.R ("m", "e2", 100.0e3); n.C ("b1", "e2", 1.0e-9);
        n.bjt ("c2", "c1", "e2", q); n.R ("va", "c2", 4.7e3); n.R ("e2", "0", 4.7e3);
        n.C ("c2", "x", 10.0e-6); n.R ("x", "0", 100.0e3); n.C ("e2", "y", 10.0e-6); n.R ("y", "0", 100.0e3);
        // Both diodes pull the junction down: it follows the lower of the two halves.
        n.R ("va", "j", 100.0e3); n.diode ("j", "x", kGeDiode); octave = n.diode ("j", "y", kGeDiode);
        n.C ("j", "s", 10.0e-6); sustain = n.pot ("0", "w", "s", 50.0e3, Taper::audio, 0.8);
        // What the next transistor takes: its bias, and its emitter seen from the base, where the capacitor lets go below 100 Hz.
        n.C ("w", "load", 10.0e-6); n.R ("load", "0", 13.6e3); n.R ("load", "far", 26.0e3); n.C ("far", "0", 33.0e-9); n.R ("far", "0", 300.0e3);
        n.output ("w");
    }
};

// The two stages behind it: gain into germanium diodes, a tone control that fades
// between a high-pass and a low-pass, and the last transistor.
struct SplitterClipper
{
    int tone = 0, volume = 0;

    void build (Net& n)
    {
        const BjtModel q = silicon (300.0);
        n.supply ("va", "0", kBattery);
        n.input ("w"); n.C ("w", "b3", 10.0e-6); n.R ("va", "b3", 150.0e3); n.R ("b3", "0", 15.0e3);
        n.bjtForward ("c3", "b3", "e3", q); n.R ("va", "c3", 10.0e3); n.R ("e3", "0", 1.0e3); n.C ("e3", "0", 10.0e-6);
        n.C ("c3", "d", 10.0e-6); n.diodePair ("d", "0", kGeDiode, kGeDiode);
        n.C ("d", "h", 3.0e-9); n.R ("d", "l", 22.0e3); n.C ("l", "0", 47.0e-9); n.R ("l", "f", 4.7e3);
        tone = n.pot ("f", "tw", "h", 50.0e3, Taper::linear, 0.4);
        n.C ("tw", "b4", 10.0e-6); n.R ("va", "b4", 470.0e3); n.R ("b4", "0", 47.0e3);
        n.bjtForward ("c4", "b4", "e4", q); n.R ("va", "c4", 10.0e3); n.R ("e4", "0", 1.5e3);
        n.C ("c4", "o", 10.0e-6); volume = n.pot ("0", "out", "o", 50.0e3, Taper::audio, 1.0);
        n.output ("out"); n.output ("c3");
        n.resolvePairs (0.01); n.watch (0, 0.0015);
    }
};
} // namespace mr::fuzz::icon
