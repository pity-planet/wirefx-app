// Sustain fuzz with every part of the clipping on the panel or on a trimmer: the first
// stage fades between lamps and small diodes, the second has a resistance in front of
// its diodes, and the tone stage can be scooped until only the ends are left.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { loudness, filter, sustain, scoop, crunch, clip, voice };

class BrineVoice : public Chain<2>
{
public:
    void prepare (double rate)
    {
        begin();
        const BjtModel q = silicon (180.0);                  // four of them in one case
        const auto stage = [&q] (Net& n, const char* b, const char* c, const char* e, const char* supply)
        {
            n.R (b, "0", 100.0e3); n.R (b, c, 470.0e3); n.C (b, c, 470.0e-12); n.bjt (c, b, e, q); n.R (e, "0", 100.0);
            n.R ("va", supply, 4.7e3); n.C (supply, "0", 1.0e-6); n.R (supply, c, 10.0e3);
        };
        {
            Net& n = nets_[0];
            front_.addTo (n);
            n.supply ("va", "0", kBattery);
            n.R ("jack", "0", 1.0e6); n.R ("jack", "n1", 33.0e3); n.C ("n1", "b1", 100.0e-9);
            stage (n, "b1", "c1", "e1", "v1");
            n.C ("c1", "s", 1.0e-6); n.R ("foot", "0", 1.0e3); sustain_ = n.pot ("foot", "w", "s", 100.0e3, Taper::linear, 0.7);
            // What the next stage takes: 10 k and its base, which the 470 k and 470 p from the collector pull down by its gain of about 40.
            n.C ("w", "load", 1.0e-6); n.R ("load", "base", 10.0e3); n.R ("base", "0", 7.8e3); n.C ("base", "0", 19.0e-9);
            n.output ("w");
            n.prepare (rate);
        }
        {
            Net& n = nets_[1];
            n.supply ("va", "0", kBattery);
            n.input ("w"); n.C ("w", "n2", 1.0e-6); n.R ("n2", "b2", 10.0e3);
            stage (n, "b2", "c2", "e2", "v2");
            clip_ = n.pot ("small", "b2", "lamp", 500.0e3, Taper::linear, 0.3);
            n.diodePair ("lamp", "k1", kLed, kLed); n.C ("k1", "c2", 47.0e-9);
            n.diodePair ("small", "k2", {}, {}); n.C ("k2", "c2", 100.0e-9);
            n.C ("c2", "n3", 1.0e-6); n.R ("n3", "b3", 10.0e3);
            stage (n, "b3", "c3", "e3", "v3");
            crunch_ = n.variable ("b3", "k3", 5.0e3); n.diodePair ("k3", "k4", {}, {}); n.C ("k4", "c3", 100.0e-9);
            n.C ("c3", "t", 1.0e-6); n.R ("t", "lp", 33.0e3); n.C ("lp", "0", 100.0e-9);
            // Voice fades between two capacitors in front of the high-pass, Scoop is its resistor.
            n.C ("t", "big", 33.0e-9); n.C ("t", "small2", 3.3e-9); voice_ = n.pot ("small2", "hp", "big", 500.0e3, Taper::linear, 0.7);
            scoop_ = n.variable ("hp", "0", 25.0e3);
            filter_ = n.pot ("lp", "tw", "hp", 100.0e3, Taper::linear, 0.5);
            n.C ("tw", "b4", 1.0e-6); n.R ("b4", "0", 100.0e3); n.R ("va", "b4", 470.0e3);
            n.bjtForward ("c4", "b4", "e4", q); n.R ("va", "c4", 10.0e3); n.R ("e4", "0", 1.5e3);
            n.C ("c4", "o", 47.0e-6); n.R ("o", "p", 150.0); loudness_ = n.pot ("0", "out", "p", 100.0e3, Taper::linear, 1.0);
            n.output ("out"); n.output ("c2"); n.output ("c3");
            n.resolvePairs (0.05);
            n.prepare (0.5 * rate);
        }
        block_.set (rate, 10.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        Net& n = nets_[1];
        const double x = fraction (value);
        switch (role)
        {
            case loudness: n.setPot (loudness_, x); break;
            case filter:   n.setPot (filter_, x); break;
            case sustain:  nets_[0].setPot (sustain_, x); break;
            case scoop:    n.setOhms (scoop_, 1.5e3 + 50.0e3 * (1.0 - x)); break;
            case crunch:   n.setOhms (crunch_, 1.0 + 500.0e3 * circuit::taperFraction (Taper::audio, x)); break;
            case clip:     n.setPot (clip_, x); break;
            case voice:    n.setPot (voice_, x); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return block_.high (solve (volts * front_.share())); }

private:
    int loudness_ = 0, filter_ = 0, sustain_ = 0, scoop_ = 0, crunch_ = 0, clip_ = 0, voice_ = 0;
};
} // namespace

void addBrine (Registry& r)
{
    addPedal<BrineVoice> (r, Method::circuit, "fuzz.brine", "Brine Sustainer", "Way Huge Swollen Pickle MkII",
        "All four transistors, the three pairs of diodes and the five knobs, from one published layout; eight resistors that are a tenth too small there "
        "have the value with which builders got it to work. Clip and Voice are the two trimmers inside: small diodes to lamps, and how deep the scoop goes. "
        "Which way Clip and Voice turn is a guess. Pickup, equaliser and Direct are additions.",
        { dial (loudness, "loudness", "Loudness", 2.3f), dial (filter, "filter", "Filter", 5.0f), dial (sustain, "sustain", "Sustain", 7.0f), dial (scoop, "scoop", "Scoop", 4.0f),
          dial (crunch, "crunch", "Crunch", 3.0f), dial (clip, "clip", "Clip", 2.0f), dial (voice, "voice", "Voice", 7.0f),
          icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (-4.0f) });
}
} // namespace mr::fuzz
