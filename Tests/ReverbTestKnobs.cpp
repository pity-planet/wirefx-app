// Every knob does what its scale says, on every block that has it. The laws are those of
// the specification, written down once more here; what is compared is the sound of the
// block with the knob in two places, or the decay on its display.
#include "ReverbTestTools.h"

using namespace reverbtest;

namespace
{
bool has (const Unit& u, const char* knob) { return u.find (knob) >= 0; }

// The reverb alone, shortest pre-delay, nothing that depends on level or time.
void still (Unit& u)
{
    plain (u);
    if (has (u, "predelay")) u.set ("predelay", u.info().params[(size_t) u.index ("predelay")].min);
    for (const char* knob : { "moddepth", "modulation", "motion", "motrange", "depth", "mod", "drip", "dwell", "orbit", "intensity" }) if (has (u, knob)) u.set (knob, 0);
    if (has (u, "motrate")) u.set ("motrate", 0.02);
    if (u.info().id == "reverb.grain-pad") u.set ("dwell", 50);
}
bool linear (const std::string& id) { return id != "reverb.brown-tank" && id != "reverb.grain-pad"; }

double bandDb (const Pair& p, double hz) { return powerDb (energy (third (p.l, p.fs, hz), p.fs, 0.0, 99.0) + energy (third (p.r, p.fs, hz), p.fs, 0.0, 99.0)); }
Pair answer (const std::string& id, const std::vector<std::pair<const char*, double>>& knobs, double seconds = 3.0)
{
    Unit u (id); still (u);
    for (const auto& [k, v] : knobs) u.set (k, v);
    return u.impulse (seconds, 0.05);
}

// --- filters around the network -------------------------------------------------------
void filters()
{
    for (const auto& id : all())
    {
        Unit u (id);
        if (id == "reverb.two-spaces" || ! linear (id)) continue;
        const Pair open = answer (id, has (u, "highcut") ? std::vector<std::pair<const char*, double>> { { "highcut", 20000 } } : std::vector<std::pair<const char*, double>> {});
        const auto change = [&] (const Pair& p, double hz) { return bandDb (p, hz) - bandDb (open, hz); };
        const auto butter = [] (double x) { return -10.0 * std::log10 (1.0 + x * x * x * x); };          // second order, x beyond the corner
        if (has (u, "lowcut") && has (u, "highcut"))
        {
            const Pair p = answer (id, { { "lowcut", 500 }, { "highcut", 20000 } });
            close (id + ": Low Cut 500 Hz, at 500 Hz, dB", change (p, 500.0), butter (1.0), 0.6);
            close (id + ": and at 250 Hz, dB", change (p, 250.0), butter (2.0), 1.2);
            const Pair q = answer (id, { { "highcut", 2000 } });
            close (id + ": High Cut 2 kHz, at 2 kHz, dB", change (q, 2000.0), butter (1.0), 0.6);
            close (id + ": and at 4 kHz, dB", change (q, 4000.0), butter (2.0), 1.2);
        }
        if (has (u, "locut"))
        {
            // 25 to 600 Hz and 18 to 1.5 kHz, evenly on a logarithmic scale; 0 is open.
            const double low = 25.0 * std::pow (24.0, 0.7), high = 18000.0 * std::pow (1.0 / 12.0, 0.8);
            const Pair p = answer (id, { { "locut", 7 } }), q = answer (id, { { "hicut", 8 } });
            close (id + ": Lo Cut 7 at " + std::to_string ((int) low) + " Hz, dB", change (p, low), butter (1.0), 0.6);
            close (id + ": Hi Cut 8 at " + std::to_string ((int) high) + " Hz, dB", change (q, high), butter (1.0), 0.6);
            close (id + ": Hi Cut 8 two octaves below, dB", change (q, high / 4.0), 0.0, 0.3);
        }
        if (has (u, "tone") && u.info().params[(size_t) u.index ("tone")].min < 0.0f)
        {
            // A first-order tilt around 1 kHz, 6 dB at each end of the band.
            for (double sign : { -1.0, 1.0 })
            {
                const Pair p = answer (id, { { "tone", 50.0 * sign } });
                const double g = fromDb (6.0 * sign);
                for (double hz : { 125.0, 1000.0, 4000.0 })
                {
                    const double r = hz / 1000.0, want = db (std::hypot (1.0, g * r) / std::hypot (g, r));
                    char text[96]; std::snprintf (text, sizeof text, "%s: Tone %+.0f at %.0f Hz, dB", id.c_str(), 50.0 * sign, hz);
                    close (text, change (p, hz), want, 0.5);
                }
            }
        }
    }
    // Loose Coil: a low-pass from 1.5 to 8 kHz behind the springs.
    const Pair a = answer ("reverb.loose-coil", { { "tone", 0 } }), b = answer ("reverb.loose-coil", { { "tone", 10 } });
    const auto low = [] (double hz, double corner) { return -10.0 * std::log10 (1.0 + std::pow (hz / corner, 4.0)); };
    close ("reverb.loose-coil: Tone 0 against 10 at 3 kHz, dB", bandDb (a, 3000.0) - bandDb (b, 3000.0), low (3000.0, 1500.0) - low (3000.0, 8000.0), 1.0);
    // Studio Plate: 3.5 to 17.5 kHz, open at the end, besides the longer treble.
    const Pair c = answer ("reverb.studio-plate", { { "tone", 0 }, { "highcut", 20000 } }), d = answer ("reverb.studio-plate", { { "tone", 10 }, { "highcut", 20000 } });
    const auto first = [] (const Pair& p, double hz) { const Signal l = third (p.l, p.fs, hz), r = third (p.r, p.fs, hz); return powerDb (energy (l, p.fs, 0.0, 0.06) + energy (r, p.fs, 0.0, 0.06)); };
    close ("reverb.studio-plate: first 40 ms, Tone 0 against 10 at 6 kHz, dB", first (c, 6000.0) - first (d, 6000.0), low (6000.0, 3500.0), 2.5);
}

// --- how long each part of the spectrum lasts -------------------------------------------
// The aim of the specification: T(f) from the middle, two ratios and two corners.
struct Law { double mid, low, lowHz, high, highHz; };
double aimed (const Law& c, double f) { return c.mid / (1.0 + (1.0 / c.low - 1.0) / (1.0 + std::pow (f / c.lowHz, 2.0)) + (1.0 / c.high - 1.0) * (1.0 - 1.0 / (1.0 + std::pow (f / c.highHz, 2.0)))); }

void decays()
{
    const auto check = [] (const std::string& id, const std::string& what, const std::vector<std::pair<const char*, double>>& knobs, const Law& law, std::initializer_list<int> bands, int offset = 0)
    {
        Unit u (id); still (u); for (const auto& [k, v] : knobs) u.set (k, v); u.reset();
        double worst = 0.0;
        for (int b : bands) worst = std::max (worst, std::abs (u.fx().readout (b + offset) / aimed (law, kBand[b]) - 1.0));
        between (id + ": " + what + ", display against the law, worst", worst, 0.0, 0.16);
        return u.fx().readout (5 + offset);
    };
    // Low Damp and High Damp: twice as long at -50, half as long at +50.
    const std::vector<std::pair<std::string, Law>> studio { { "reverb.open-hall", { 2.4, 1.15, 250, 0.5, 4000 } }, { "reverb.mellow-hall", { 2.4, 1.3, 250, 0.3, 2800 } }, { "reverb.bright-sheet", { 2.1, 0.85, 250, 0.6, 7000 } },
        { "reverb.warm-room", { 0.45, 1.15, 200, 0.55, 3500 } }, { "reverb.off-mic", { 0.6, 1.0, 200, 0.7, 6000 } }, { "reverb.twin-voice", { 3.5, 1.05, 250, 0.55, 5000 } } };
    for (const auto& [id, law] : studio) for (double x : { -50.0, 50.0 })
    {
        Law l = law, h = law; l.low *= std::exp2 (-x / 50.0); h.high *= std::exp2 (-x / 50.0);
        char text[40]; std::snprintf (text, sizeof text, "Low Damp %+.0f", x); check (id, text, { { "lowdamp", x } }, l, { 0, 1, 2, 3 });
        std::snprintf (text, sizeof text, "High Damp %+.0f", x); check (id, text, { { "highdamp", x } }, h, { 3, 4, 5, 6 });
    }
    // The two of Two Spaces share them.
    check ("reverb.two-spaces", "High Damp +50, reverb 1", { { "type1", 0 }, { "time1", 2.4 }, { "highdamp", 50 } }, { 2.4, 1.15, 250, 0.25, 4000 }, { 3, 4, 5, 6 });
    check ("reverb.two-spaces", "Low Damp -50, reverb 2", { { "type2", 0 }, { "time2", 2.4 }, { "lowdamp", -50 } }, { 2.4, 2.3, 250, 0.5, 4000 }, { 0, 1, 2, 3 }, 7);

    // Tone 0 to 10: the treble lasts 0.25 to 1.6 times the listed ratio.
    const std::vector<std::pair<std::string, Law>> plainTone { { "reverb.big-space", { 4.5, 1.2, 250, 0.32, 3000 } }, { "reverb.studio-plate", { 1.6, 0.8, 200, 0.6, 6000 } }, { "reverb.echo-chamber", { 1.1, 0.8, 180, 0.6, 4500 } },
        { "reverb.stairwell", { 2.6, 1.1, 250, 0.5, 4000 } }, { "reverb.tiled-bath", { 0.9, 0.75, 250, 0.85, 7000 } }, { "reverb.octave-haze", { 5.0, 0.85, 300, 0.45, 4000 } }, { "reverb.repeat-haze", { 2.6, 1.0, 250, 0.45, 3500 } } };
    for (const auto& [id, law] : plainTone) for (const auto& [x, factor] : { std::pair { 0.0, 0.25 }, std::pair { 2.5, 0.5 }, std::pair { 10.0, 1.6 } })
    {
        Law l = law; l.high *= factor;
        char text[40]; std::snprintf (text, sizeof text, "Tone %.1f", x); check (id, text, { { "tone", x } }, l, { 3, 4, 5, 6 });
    }
    // Twice the length for four steps, 6 in the middle.
    for (double x : { 0.0, 10.0 })
    {
        char text[40]; std::snprintf (text, sizeof text, "Tone %.0f", x);
        check ("reverb.orbit-hall", text, { { "tone", x } }, { 3.2, 1.1, 250, 0.42 * std::exp2 (0.25 * (x - 6.0)), 3500 }, { 3, 4, 5, 6 });
        check ("reverb.interval-tank", text, { { "tone", x } }, { 4.5, 1.0, 250, 0.5 * std::exp2 (0.25 * (x - 6.0)), 4500 }, { 3, 4, 5, 6 });
    }
    // Damping in Hz moves the corner in proportion; its usual place is the listed corner.
    struct Hertz { const char* id; Law law; double usual; };
    for (const Hertz& h : { Hertz { "reverb.motion-hall", { 3.0, 1.2, 250, 0.45, 4000 }, 6000 }, Hertz { "reverb.motion-plate", { 3.0, 1.1, 250, 0.55, 5500 }, 7000 }, Hertz { "reverb.motion-room", { 0.8, 1.1, 200, 0.6, 4500 }, 5000 },
                            Hertz { "reverb.near-air", { 0.35, 1.0, 200, 0.7, 5000 }, 7000 }, Hertz { "reverb.slow-bloom", { 4.0, 1.15, 250, 0.4, 3500 }, 4500 }, Hertz { "reverb.halo", { 5.0, 1.0, 250, 0.5, 4500 }, 6000 }, Hertz { "reverb.twin-loop", { 2.5, 1.0, 250, 0.45, 4500 }, 4500 } })
        for (double hz : { 1500.0, 12000.0 })
        {
            Law l = h.law; l.highHz *= hz / h.usual;
            check (h.id, "Damping " + std::to_string ((int) hz) + " Hz", { { "damping", hz } }, l, { 3, 4, 5, 6 });
        }
    // Damping 0 to 10 moves it between two ends.
    struct Ten { const char* id; Law law; double open, closed; };
    for (const Ten& t : { Ten { "reverb.small-space", { 0.6, 1.05, 200, 0.5, 3800 }, 11000, 1200 }, Ten { "reverb.quick-sheet", { 2.0, 0.9, 250, 0.65, 6500 }, 14000, 2000 },
                          Ten { "reverb.long-space", { 3.0, 1.15, 250, 0.4, 3500 }, 10000, 1200 }, Ten { "reverb.overtone", { 4.0, 0.95, 250, 0.45, 4000 }, 11000, 1200 } })
    {
        Law a = t.law, b = t.law; a.highHz = t.open; b.highHz = t.closed;
        check (t.id, "Damping 0", { { "damping", 0 } }, a, { 3, 4, 5, 6 }); check (t.id, "Damping 10", { { "damping", 10 } }, b, { 3, 4, 5, 6 });
    }
    // Low Freq is the corner below which Low Gain works.
    for (const auto& [id, law] : { std::pair<std::string, Law> { "reverb.motion-hall", { 3.0, 1.2, 250, 0.45, 4000 } }, { "reverb.motion-plate", { 3.0, 1.1, 250, 0.55, 5500 } }, { "reverb.slow-bloom", { 4.0, 1.15, 250, 0.4, 3500 } } })
        for (double hz : { 100.0, 800.0 }) { Law l = law; l.low *= 2.0; l.lowHz = hz; check (id, "Low Freq " + std::to_string ((int) hz) + " Hz, Low Gain +6", { { "lowfreq", hz }, { "lowgain", 6 } }, l, { 1, 2, 3 }); }
}

// --- levels and times ----------------------------------------------------------------------
void levels()
{
    const Signal x = noise (1.2, 48000.0, 0.02, 8);
    for (const auto& id : all())
    {
        const auto play = [&] (const std::vector<std::pair<const char*, double>>& knobs) { Unit u (id); still (u); for (const auto& [k, v] : knobs) u.set (k, v); u.reset(); return u.run (x); };
        const auto level = [] (const Pair& p) { return powerDb (energy (p, 0.2, 1.2)); };
        const auto rest = [&x] (const Pair& p, double dry) { double e = 0.0, all = 0.0; for (size_t i = 0; i < x.size(); ++i) { const double d = p.l[i] - dry * x[i]; e += d * d; all += x[i] * x[i]; } return powerDb (e / all); };
        Unit u (id);
        if (id == "reverb.brown-tank") continue;             // its mixer is part of the circuit and tested with it
        const double wet = level (play ({}));
        if (has (u, "mix"))
        {
            const Pair half = play ({ { "mix", 50 } }), alone = play ({});
            Pair sum = half; for (size_t i = 0; i < x.size(); ++i) { sum.l[i] -= alone.l[i]; sum.r[i] -= alone.r[i]; }
            between (id + ": Mix 0 is the dry sound, rest in dB", rest (play ({ { "mix", 0 } }), 1.0), -400.0, -100.0);
            between (id + ": Mix 50 is the dry sound and all of the reverb, rest in dB", rest (sum, 1.0), -400.0, -80.0);
            close (id + ": Mix 25, the reverb at half its height, dB", level ([&] { Pair p = play ({ { "mix", 25 } }); for (size_t i = 0; i < x.size(); ++i) { p.l[i] -= x[i]; p.r[i] -= x[i]; } return p; }()) - wet, db (0.5), 0.1);
            if (has (u, "level")) close (id + ": Level -6 dB", level (play ({ { "level", -6 } })) - wet, -6.0, 0.1);
        }
        else if (has (u, "direct"))
        {
            const char* knob = has (u, "level") ? "level" : "level1";
            const std::vector<std::pair<const char*, double>> quarter = std::string (knob) == "level" ? std::vector<std::pair<const char*, double>> { { "level", 25 } } : std::vector<std::pair<const char*, double>> { { "level1", 25 }, { "level2", 25 } };
            close (id + ": Effect Level 25, dB", level (play (quarter)) - wet, db (0.25), 0.1);
            const std::vector<std::pair<const char*, double>> dry = std::string (knob) == "level" ? std::vector<std::pair<const char*, double>> { { "level", 0 }, { "direct", 50 } } : std::vector<std::pair<const char*, double>> { { "level1", 0 }, { "level2", 0 }, { "direct", 50 } };
            between (id + ": Direct Level 50 is half the dry sound, rest in dB", rest (play (dry), 0.5), -400.0, -100.0);
        }
        else if (has (u, "dry"))
        {
            if (linear (id)) close (id + ": Wet 5 against 10, dB", level (play ({ { "wet", 5 } })) - wet, db (0.5), 0.1);
            between (id + ": Dry 5 is half the dry sound, rest in dB", rest (play ({ { "wet", 0 }, { "dry", 5 } }), 0.5), -400.0, -100.0);
        }
        // The same answer, as much later as the pre-delay says.
        if (! has (u, "predelay") || id == "reverb.repeat-haze") continue;
        const auto first = [&id] (double ms) { Unit v (id); still (v); v.set ("predelay", ms); return v.impulse (0.6, 0.05); };
        const Pair a = first (40.0), b = first (150.0);
        double e = 0.0, d = 0.0; const size_t shift = 5280;   // 110 ms
        for (size_t i = 0; i + shift < a.size(); ++i) { d += std::pow (a.l[i] - b.l[i + shift], 2.0); e += a.l[i] * a.l[i]; }
        // The walls of Motion Room and four lines of Tiled Bath never stand quite still.
        const bool moves = id == "reverb.motion-room" || id == "reverb.tiled-bath";
        between (id + ": Pre-Delay 150 against 40 ms: the same 110 ms later, rest in dB", powerDb (d / e), -400.0, moves ? -25.0 : -60.0);
    }
}

// Spread of Two Spaces: constant power for any place between the sides.
void places()
{
    const std::string id = "reverb.two-spaces";
    for (double spread : { 0.0, 30.0, 80.0 }) for (int which = 0; which < 2; ++which)
    {
        // Both sides hear the same input, so what differs between them is the place.
        Unit u (id); still (u); u.set ("type1", 2).set ("type2", 2).set ("spread", spread).set (which == 0 ? "level2" : "level1", 0); u.reset();
        const Pair p = u.run (noise (4.0, 48000.0, 0.05, 12));
        const double s = 0.01 * spread * (which == 0 ? 1.0 : -1.0);
        Unit v (id); still (v); v.set ("type1", 2).set ("type2", 2).set ("spread", 0).set (which == 0 ? "level2" : "level1", 0); v.reset();
        const Pair q = v.run (noise (4.0, 48000.0, 0.05, 12));
        close (id + ": Spread " + std::to_string ((int) spread) + ", reverb " + std::to_string (which + 1) + ", left against the middle, dB", powerDb (energy (p.l, 48000.0, 0.5, 4.0) / energy (q.l, 48000.0, 0.5, 4.0)), powerDb (1.0 + s), 0.1);
        close (id + ": and right, dB", powerDb (energy (p.r, 48000.0, 0.5, 4.0) / energy (q.r, 48000.0, 0.5, 4.0)), powerDb (1.0 - s), 0.1);
    }
}

// Thicker from one end of the knob to the other.
void densities()
{
    for (const auto& id : all())
    {
        Unit u (id);
        const char* knob = has (u, "density") ? "density" : (has (u, "diffusion") ? "diffusion" : nullptr);
        if (knob == nullptr || id == "reverb.combo-spring") continue;
        const auto& p = u.info().params[(size_t) u.index (knob)];
        double at[2];
        for (int k = 0; k < 2; ++k)
        {
            const Pair h = answer (id, { { knob, k == 0 ? p.min : p.max } }, 0.9);
            double sum = 0.0; int n = 0; // from the first sound on, over 80 ms; long rows of all-passes take longer
            double start = 0.0; while (std::abs (h.l[(size_t) (48.0 * start)]) < 1.0e-4 && start < 800.0) start += 0.25;
            const double from = start + (id == "reverb.sky-wash" ? 20.0 : 0.0), span = 80.0;
            for (const auto& [ms, d] : density (h.l, 48000.0)) if (ms > from && ms < from + span) { sum += d; ++n; }
            at[k] = sum / std::max (n, 1);
        }
        between (id + ": density of the echoes, " + knob + " at its end against its beginning", at[1] / at[0], 1.12, 100.0);
    }
    // Room Size of Halo: all delays at 0.45, 0.75 and 1 times the listed ones. With Diffusion
    // at 0 the first sound is the way through three delays and the first line.
    for (const auto& [size, scale] : { std::pair { 0.0, 0.45 }, std::pair { 1.0, 0.75 }, std::pair { 2.0, 1.0 } })
    {
        const Pair h = answer ("reverb.halo", { { "size", size }, { "diffusion", 0 } }, 0.4);
        size_t i = 0; while (std::abs (h.l[i]) < 1.0e-3) ++i;
        share ("reverb.halo: first sound in room " + std::to_string ((int) size) + ", ms", (double) i / 48.0, scale * (379 + 613 + 919 + 2027) / 48.0, 0.015);
    }
}

// Duck Sens: threshold from -10 to -60 dBFS; the ducker comes in over the last 6 dB below it.
void sensitivity()
{
    for (const auto& id : all())
    {
        if (Unit (id).find ("ducksens") < 0) continue;
        const auto down = [&id] (double sens)
        {
            double e[2];
            for (int k = 0; k < 2; ++k) { Unit u (id); u.wet().set ("ducksens", sens).set ("duckpost", 50 * k); u.reset(); e[k] = powerDb (energy (u.run (sine (1.2, 48000.0, 440.0, fromDb (-30.0))), 0.6, 1.2)); }
            return e[1] - e[0];
        };
        close (id + ": -30 dBFS with Duck Sens 27, 6.5 dB below the threshold, dB", down (27.0), 0.0, 0.3);
        close (id + ": with Duck Sens 41, just above it, dB", down (41.0), -15.0, 1.0);
    }
}
} // namespace

int main (int argc, char** argv)
{
    const std::string part = argc > 1 ? argv[1] : "";
    const auto wanted = [&part] (const char* name) { return part.empty() || part == name; };
    if (wanted ("filters")) filters();
    if (wanted ("decays")) decays();
    if (wanted ("levels")) levels();
    if (wanted ("places")) places();
    if (wanted ("densities")) densities();
    if (wanted ("sensitivity")) sensitivity();
    return finish();
}
