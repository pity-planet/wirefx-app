// Five overdrives against figures of the REAL ones: measured responses, the parts and pots found in units and what
// circuit analyses give. None of the numbers comes from the drawing a block was made from.
//
//   [m]  measured on a unit         BD-2 of 2009, BD-2W and SD-1W: kanengomibako.github.io, pages 00291 and 00335, read off the plots
//   [t]  a tracing of a unit        TS9 of 2023 and SD-1, page 00336 of the same site: its curves, read off
//   [p]  parts lists of the pots    generalguitargadgets.com (TS808, SD-1), aionfx.com (Stratus, Stratus Deluxe)
//   [a]  circuit analyses           electrosmash.com, musicradar.com and coda-effects.com on the Klon; electricdruid.net on the two others
// What may be done with the figures of the first site: Docs/open-source/BD-2-SOURCES.md.
#include "DriveTestTools.h"

using namespace drivetest;

namespace
{
using Set = std::vector<std::pair<const char*, double>>;
struct Point { double hz, db; };

std::vector<double> response (Subject& s, const Set& set, const std::vector<double>& hz)
{
    s.defaults(); for (const auto& [k, v] : set) s.set (k, v);
    std::vector<double> r; for (const auto& g : gains (s, hz)) r.push_back (db (std::abs (g)));
    return r;
}
double at (Subject& s, const Set& set, double hz) { return response (s, set, { hz })[0]; }

// Largest distance from a published curve. `free`: only the shape counts, its middle is laid on ours.
double apart (Subject& s, const Set& set, const std::vector<Point>& curve, bool free = false)
{
    std::vector<double> hz; for (const auto& p : curve) hz.push_back (p.hz);
    const auto r = response (s, set, hz);
    double shift = 0.0, worst = 0.0;
    if (free) for (size_t i = 0; i < r.size(); ++i) shift += (r[i] - curve[i].db) / (double) r.size();
    for (size_t i = 0; i < r.size(); ++i)
    {
        const double off = r[i] - curve[i].db - shift;
        if (std::abs (off) > 1.0) std::printf ("      %.0f Hz: %.1f dB, published %.1f\n", curve[i].hz, r[i] - shift, curve[i].db);
        worst = std::max (worst, std::abs (off));
    }
    return worst;
}
struct Tone { double h[8] {}; };
Tone tone (Subject& s, const Set& set, double dbfs, double hz)
{
    s.defaults(); for (const auto& [k, v] : set) s.set (k, v);
    s.reset(); Samples x (36000);
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (std::pow (10.0, dbfs / 20.0) * std::sin (2.0 * kPi * hz * (double) i / kFs));
    const Samples y = s.run (x); Tone t;
    for (int k = 1; k < 8; ++k) t.h[k] = db (std::abs (line (y, k * hz, 19200)));
    return t;
}
// Amplitude of a node over that of the input, for a tone far below the diodes.
double inside (Subject& s, const Set& set, const std::string& node, double hz)
{
    s.defaults(); for (const auto& [k, v] : set) s.set (k, v);
    auto& p = s.pedal(); p.observe ({ node }); p.prepare (kFs, 1); p.reset();
    const double volts = 1.0e-5; Samples in, out;
    for (int i = 0; i < 28800; ++i)
    {
        const float x = (float) (volts / kFullScaleVolts * std::sin (2.0 * kPi * hz * i / kFs)); float l = x, r = x;
        Block b; b.left = &l; b.right = &r; b.numSamples = 1; s.fx().process (b);
        in.push_back ((float) (x * kFullScaleVolts * 1.0e5)); out.push_back ((float) (1.0e5 * (p.net().voltage (p.state(), node) - 4.5)));
    }
    double mean = 0.0; for (size_t i = out.size() - 9600; i < out.size(); ++i) mean += out[i] / 9600.0;
    for (auto& v : out) v -= (float) mean;
    return db (std::abs (line (out, hz, 9600)) / std::abs (line (in, hz, 9600)));
}
} // namespace

int main()
{
    section ("TS808 and TS9");
    for (const char* id : { "drive.moss", "drive.tansy" })
    {
        Subject s (id); const std::string n = std::string (id) + ": ";
        within (n + "Drive 0, Tone and Level as in the tracing, largest distance, dB [t]", apart (s, { { "drive", 0 }, { "tone", 5 }, { "level", 10 } }, { { 60, 0.8 }, { 100, 3.9 }, { 200, 8.8 }, { 500, 14.1 }, { 1100, 14.5 }, { 2000, 11.8 }, { 5000, 4.8 } }), 0.0, 1.0);
        within (n + "Drive 5: an audio track, dB [t]", apart (s, { { "drive", 5 }, { "tone", 5 }, { "level", 10 } }, { { 60, 5.6 }, { 100, 10.1 }, { 200, 15.8 }, { 500, 21.4 }, { 1100, 21.9 }, { 2000, 19.0 }, { 5000, 11.9 }, { 9500, 5.8 } }), 0.0, 1.0);
        within (n + "Drive 10: the op-amp runs out of bandwidth, dB [t]", apart (s, { { "drive", 10 }, { "tone", 5 }, { "level", 10 } }, { { 60, 16.9 }, { 100, 21.8 }, { 200, 27.5 }, { 5000, 20.8 }, { 9500, 11.2 } }), 0.0, 1.5);
        within (n + "Tone 0, dB [t]", apart (s, { { "drive", 5 }, { "tone", 0 }, { "level", 10 } }, { { 200, 14.9 }, { 500, 18.3 }, { 1100, 16.5 }, { 2000, 13.3 }, { 5000, 8.0 }, { 9500, 3.6 } }), 0.0, 1.0);
        within (n + "Tone 10 at 9.5 kHz, dB [t]", at (s, { { "drive", 5 }, { "tone", 10 }, { "level", 10 } }, 9500), 18.3, 20.3);
        // The pot of an equaliser, 20 k W or G [p, t]: a straight one of the same value moves each of these by 0.7 dB.
        const Set low { { "drive", 5 }, { "tone", 2.5 }, { "level", 10 } }, middle { { "drive", 5 }, { "tone", 5 }, { "level", 10 } }, high { { "drive", 5 }, { "tone", 7.5 }, { "level", 10 } };
        within (n + "Tone from 5 to 7.5 is heard, dB at 2 kHz", at (s, high, 2000) - at (s, middle, 2000), 1.6, 5.0);
        within (n + "  and to 2.5, dB at 700 Hz", at (s, middle, 700) - at (s, low, 700), 1.6, 5.0);
        // 100 k straight [p, t]: half of the way is half of the voltage. The audio track that stood here left 15 % of it.
        within (n + "Level 5 against 10, dB", at (s, { { "drive", 0 }, { "level", 5 } }, 1000) - at (s, { { "drive", 0 }, { "level", 10 } }, 1000), -7.0, -5.5);
        const Tone t = tone (s, { { "drive", 5 } }, -24.0, 220.0);
        within (n + "one diode each way: the second harmonic under the third, dB [a]", t.h[2] - t.h[3], -300.0, -40.0);
    }

    section ("BOSS SD-1");
    {
        Subject s ("drive.maple");
        within ("Drive 0, Tone 10: shape measured on an SD-1W in Standard, largest distance, dB [m]", apart (s, { { "drive", 0 }, { "tone", 10 }, { "level", 10 } },
            { { 95, -19.3 }, { 120, -17.3 }, { 170, -14.0 }, { 250, -10.3 }, { 350, -7.3 }, { 500, -4.3 }, { 700, -2.0 }, { 1000, -0.7 }, { 1300, 0.0 }, { 2000, -1.0 }, { 3000, -2.8 }, { 4500, -6.0 }, { 8000, -11.1 }, { 10000, -13.6 } }, true), 0.0, 1.0);
        within ("Drive 0.9, shape, dB [t]", apart (s, { { "drive", 0.9 }, { "level", 10 } }, { { 60, 0.9 }, { 100, 7.5 }, { 200, 14.5 }, { 500, 20.8 }, { 1100, 22.1 }, { 2000, 20.0 }, { 5000, 12.5 }, { 9500, 6.5 } }, true), 0.0, 1.0);
        // No capacitor lies across the diodes [t, and the first parts list; Aion's adaptation prints 47 pF]. With the 47 pF that stood here 9.5 kHz is 5 dB lower.
        within ("Drive 5.2 keeps its top, shape, dB [t]", apart (s, { { "drive", 5.2 }, { "level", 10 } }, { { 60, 12.0 }, { 100, 19.1 }, { 200, 26.4 }, { 5000, 24.5 }, { 9500, 17.9 } }, true), 0.0, 1.2);
        // 1 M straight [t, and Aion after it; the kit of the other parts list has an audio track]: 12.3 dB lie between 9 and 52 % and 7.2 dB between 2 and 9 %.
        const auto drive = [&] (double d) { return at (s, { { "drive", d }, { "level", 10 } }, 1100); };
        // The SD-1W has the same pot and no such capacitor either (tracing of one made in December 2023, page 00335): its Standard follows the same curve.
        Subject waza ("drive.rowan");
        within ("SD-1W, Standard: Drive 5.2, shape, dB [t]", apart (waza, { { "mode", 0 }, { "drive", 5.2 }, { "level", 10 } }, { { 60, 12.0 }, { 100, 19.1 }, { 200, 26.4 }, { 5000, 24.5 }, { 9500, 17.9 } }, true), 0.0, 1.2);
        within ("SD-1W, Standard: Drive 0.9, shape, dB [t]", apart (waza, { { "mode", 0 }, { "drive", 0.9 }, { "level", 10 } }, { { 100, 7.5 }, { 200, 14.5 }, { 500, 20.8 }, { 1100, 22.1 }, { 2000, 20.0 }, { 5000, 12.5 }, { 9500, 6.5 } }, true), 0.0, 1.0);
        close ("Drive from 0.2 to 0.9, dB [t]", drive (0.9) - drive (0.2), 7.2, 0.7);
        within ("Drive 1 gives what a Tube Screamer has in the middle: clipper, dB [t]", inside (s, { { "drive", 0.9 } }, "e", 1000), 25.5, 28.5);
        const Tone t = tone (s, { { "drive", 0.5 } }, -30.0, 220.0);
        within ("two diodes against one: second harmonic of a soft note against the third, dB [a]", t.h[2] - t.h[3], -3.0, 12.0);
        Subject ts ("drive.tansy");
        within ("less bass than the TS9 at the same drive, dB at 100 Hz against 1.1 kHz [t]: 2.8", (at (ts, { { "drive", 5 } }, 100) - at (ts, { { "drive", 5 } }, 1100)) - (at (s, { { "drive", 0.9 } }, 100) - at (s, { { "drive", 0.9 } }, 1100)), 1.8, 3.8);
    }

    section ("Klon Centaur");
    {
        Subject s ("drive.amber");
        close ("clipping amplifier at full Gain, 1 kHz, dB [a]: 40", inside (s, { { "gain", 10 } }, "o", 1000) - inside (s, { { "gain", 10 } }, "p", 1000), 40.0, 1.0);
        close ("  with the caps out of the way, 1 + 422 / 17, dB [a]", inside (s, { { "gain", 10 } }, "o", 40) - inside (s, { { "gain", 10 } }, "p", 40), 28.2, 1.0);
        // Captures of an original: no hump with Gain at zero, one between 500 and 1200 Hz at nine o'clock; both roll off above.
        const auto flat = response (s, { { "gain", 0 } }, { 100, 300, 700, 1000, 2000, 4000, 8000 }), nine = response (s, { { "gain", 2.5 } }, { 100, 300, 700, 1000, 2000, 4000, 8000 });
        double widest = 0.0; for (int i = 0; i < 6; ++i) widest = std::max (widest, std::abs (flat[(size_t) i] - flat[1]));
        within ("Gain 0 is a clean lift, 100 Hz to 4 kHz, dB from flat", widest, 0.0, 1.5);
        within ("  and rolls off at 8 kHz, dB", flat[6] - flat[3], -6.0, -2.0);
        within ("Gain 2.5 has the hump, dB at 1 kHz against 100 Hz", nine[3] - nine[0], 5.0, 10.0);
        within ("  and falls above it, dB at 4 kHz", nine[5] - nine[3], -13.0, -7.0);
        // The summing amplifier is a low-pass at 495 Hz, and nothing behind it brings the top back [a].
        // Treble: a shelf that begins above 400 Hz; 18.2 dB up and 8.0 down at the very top by its parts [a].
        const auto up = response (s, { { "treble", 10 } }, { 100, 1000, 10000 }), down = response (s, { { "treble", 0 } }, { 100, 1000, 10000 });
        within ("Treble leaves 100 Hz alone, dB", up[0] - down[0], 0.0, 1.0); within ("  moves 1 kHz, dB", up[1] - down[1], 9.0, 14.0); close ("  and 10 kHz by, dB", up[2] - down[2], 25.0, 2.0);
        const auto one = tone (s, { { "gain", 10 }, { "level", 10 } }, -40.0, 1000.0), clean = tone (s, { { "gain", 0 }, { "level", 2.7 } }, -12.0, 220.0);
        within ("Gain 10: two germanium diodes, odd harmonics, third against the first, dB", one.h[3] - one.h[1], -24.0, -10.0);
        within ("Gain 0 stays clean under a hard stroke, dB", clean.h[3] - clean.h[1], -300.0, -40.0);
    }

    section ("BOSS BD-2");
    {
        Subject s ("drive.cedar");
        // The step under 120 Hz is real: the gyrator of the last stage, and nothing below it.
        const auto r = response (s, { { "gain", 0 } }, { 60, 80, 100, 128, 185, 1000 });
        close ("from 128 down to 60 Hz it falls by, dB [m]: 12.3", r[3] - r[0], 12.3, 1.5);
        close ("the hump at 128 Hz stands over the dip at 185 Hz by, dB [m]: 1.5", r[3] - r[4], 1.5, 0.8);
        within ("Gain 5 against a BD-2W in Standard at 50 %, shape, dB [m]", apart (s, { { "gain", 5 } }, { { 60, -16.4 }, { 80, -11.7 }, { 100, -7.4 }, { 125, -3.4 }, { 500, -1.0 }, { 5000, -0.8 }, { 10000, -1.7 }, { 15000, -3.3 } }, true), 0.0, 1.0);
        within ("the top stays: 10 kHz against 1 kHz at Gain 0, dB [m]: -0.3", at (s, { { "gain", 0 } }, 10000) - r[5], -1.5, 0.5);
    }
    return finish();
}
