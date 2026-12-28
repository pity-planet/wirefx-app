// The bass types with a second path beside the distortion, and the preamps without one:
// Lagoon, Strata, Delta, Harbor, Velvet and Boulder against their numbers.
#include "DriveTestLate.h"

using namespace drivetest;

namespace
{
const std::vector<double> kFrequencies { 41.0, 90.0, 180.0, 400.0, 1000.0, 2500.0, 6000.0 };
Cx plus (Cx a, Cx b) { return a * b / (a + b); } // in parallel
} // namespace

int main()
{
    using namespace paper;
    section ("drive.lagoon");
    {
        Subject s ("drive.lagoon");
        s.set ("mix", 0.0); s.set ("bass", 10.0); s.set ("drive", 10.0);
        for (double hz : { 41.0, 1000.0, 9000.0 }) close ("Mix 0: the input itself at " + std::to_string ((int) hz) + " Hz, dB", gainDb (s, hz), 0.0, 0.2);
        s.set ("mix", 10.0); s.set ("bass", 5.0);
        for (double mix : { 10.0, 5.0 }) for (double drive : { 0.0, 5.0, 10.0 })
        {
            // In the middle of Mix both paths have to arrive at the same time.
            s.set ("mix", mix); s.set ("drive", drive);
            against ("Mix " + std::to_string ((int) mix) + ", clipping stage by hand at Drive " + std::to_string ((int) drive), s, kFrequencies, 0.25, [&] (double hz)
            {
                const Cx jw (0.0, 2.0 * kPi * hz);
                const double pot = drive == 0.0 ? 0.0 : (drive == 5.0 ? 0.15 : 1.0), diodes = 1.752 * 0.02585 / (2.0 * 2.52e-9);
                const Cx back = plus (plus (51.0e3 + 500.0e3 * pot, 1.0 / (jw * 51.0e-12)), diodes), leg = 4.7e3 + 1.0 / (jw * 141.0e-9);
                const Cx ideal = 1.0 + back / leg, real = ideal / (1.0 + ideal * Cx (0.0, hz / 3.0e6)); // 3 MHz of bandwidth
                const Cx in = 1.0 / (1.0 + 1.0 / (jw * 100.0e3 * 1.0e-6)), out = 47.0 / 48.0 / (1.0 + 1.0 / (jw * 48.0e3 * 1.0e-6)); // coupling capacitors
                const Cx wet = in * real / (1.0 + jw * 1.0e3 * 100.0e-9) * out * high1 (hz, 5.0);
                return db (std::abs (1.0 + 0.1 * mix * (wet - 1.0)));
            });
        }
        s.set ("mix", 10.0);
        s.set ("drive", 0.0);
        const double low = gainDb (s, 41.0), high = gainDb (s, 9000.0);
        s.set ("bass", 10.0); s.set ("treble", 0.0);
        close ("Bass at 10, 41 Hz, dB", gainDb (s, 41.0) - low, db (std::abs (lowShelf (41.0, 120.0, 0.7071, 12.0))), 0.1);
        close ("Treble at 0, 9 kHz, dB", gainDb (s, 9000.0) - high, db (std::abs (highShelf (9000.0, 2200.0, 0.7071, -12.0))), 0.1);
        s.set ("bass", 5.0); s.set ("treble", 5.0); s.set ("drive", 5.0);
        within ("symmetric: second harmonic below the third, dB", play (s, 440.0, -18.0).h[3] - play (s, 440.0, -18.0).h[2], 15.0, 400.0);
    }

    section ("drive.strata");
    {
        Subject s ("drive.strata");
        s.set ("high-level", 0.0); s.set ("low-comp", 0.0);
        for (double hz : { 50.0, 158.0, 500.0 })
        {
            s.set ("low-pass", hz); s.set ("mids", 0.0);
            const double flat = gainDb (s, 10.0);
            close ("Low Pass " + std::to_string ((int) hz) + ": 3 dB down at, Hz", crossing (0.5 * hz, 2.0 * hz, flat - 3.01, [&] (double f) { return gainDb (s, f); }), hz, 0.05 * hz);
        }
        s.set ("high-level", 5.0); s.set ("low-level", 0.0); s.set ("high-drive", 0.0);
        for (double hz : { 100.0, 316.0, 1000.0 })
        {
            s.set ("high-pass", hz);
            // The loss above 6 kHz belongs to the clipper, not to this filter.
            const auto bare = [&] (double f) { return gainDb (s, f) - db (std::abs (low2 (f, 6000.0, kFs, 0.5412) * low2 (f, 6000.0, kFs, 1.3066))); };
            close ("High Pass " + std::to_string ((int) hz) + ": 3 dB down at, Hz", crossing (0.5 * hz, 2.0 * hz, 15.0 - 3.01, bare), hz, 0.05 * hz);
        }
        s.defaults(); s.set ("low-comp", 0.0); s.set ("mids", 12.0); s.set ("high-drive", 0.0);
        against ("both bands together, Mids at +12", s, kFrequencies, 0.25, [&] (double hz)
        { return db (std::abs (peak (hz, 500.0, 0.7, 12.0) * (low2 (hz, 250.0) + std::pow (10.0, 0.75) * high2 (hz, 500.0) * low2 (hz, 6000.0, kFs, 0.5412) * low2 (hz, 6000.0, kFs, 1.3066)))); });
        s.defaults();
        within ("distortion of 50 Hz at the defaults, percent", play (s, 50.0, -18.0).thd, 0.0, 1.0);
        s.set ("high-level", 0.0);
        const double usual = play (s, 80.0, -18.0).level;
        close ("the compressor leaves -18 dBFS alone, dB", usual - (s.set ("low-comp", 0.0), play (s, 80.0, -18.0).level), 0.0, 0.3);
        s.set ("low-comp", 5.0);
        close ("80 Hz from -18 to -6 dBFS at 4:1 from -25: rise, dB", play (s, 80.0, -6.0).level - usual, 3.0, 0.3);
        close ("80 Hz at -40 dBFS: make-up, dB", play (s, 80.0, -40.0).level - (-40.0 + db (std::abs (low2 (80.0, 250.0)))), 0.75 * 7.0, 0.3);
    }

    section ("drive.delta");
    {
        Subject s ("drive.delta");
        const auto open = [&s] { s.set ("mid-type", 0.0); s.set ("high-type", 0.0); s.set ("comp-type", 0.0); s.set ("low-lp", 20000.0); s.set ("mid-hp", 20.0); s.set ("mid-lp", 20000.0); s.set ("high-hp", 20.0); s.set ("high-lp", 20000.0); };
        open();
        against ("no drives, no compressor, filters open: three times the input", s, { 41.0, 90.0, 400.0, 2500.0, 6000.0 }, 0.3, [] (double) { return db (3.0); });
        struct Filter { const char* id; double hz; const char* band; };
        for (const Filter f : { Filter { "low-lp", 250.0, "low" }, Filter { "mid-hp", 250.0, "mid" }, Filter { "mid-lp", 800.0, "mid" }, Filter { "high-hp", 800.0, "high" }, Filter { "high-lp", 3000.0, "high" } })
        {
            open(); s.set (f.id, f.hz);
            for (const char* band : { "low", "mid", "high" }) s.set (std::string (band) + "-mute", std::strcmp (band, f.band) == 0 ? 0.0 : 1.0);
            close (std::string (f.id) + " at " + std::to_string ((int) f.hz) + ": 3 dB down at, Hz", crossing (0.5 * f.hz, 2.0 * f.hz, -3.01, [&] (double x) { return gainDb (s, x); }), f.hz, 0.05 * f.hz);
        }
        open(); s.set ("mid-mute", 1.0); s.set ("high-mute", 1.0); s.set ("low-mute", 0.0); s.set ("comp-type", 2.0);
        constexpr double ratio[4] { 4.0, 8.0, 12.0, 20.0 };
        for (int r = 0; r < 4; ++r) { s.set ("comp-ratio", r); s.set ("low-comp", 10.0); close ("SCI at " + std::to_string ((int) ratio[r]) + ":1, 100 Hz from -18 to -6 dBFS: rise, dB", play (s, 100.0, -6.0).level - play (s, 100.0, -18.0).level, 12.0 / ratio[r], 0.3); }
        // One of the drives alone is the block it comes from.
        open(); s.set ("comp-type", 0.0); s.set ("low-mute", 1.0); s.set ("high-mute", 1.0); s.set ("mid-mute", 0.0); s.set ("mid-type", 2.0); s.set ("mid-voice", 0.0); s.set ("turbo", 0.0);
        Subject own ("drive.umber"); own.set ("blend", 10.0); own.reset();
        const auto a = play (s, 220.0, -18.0), b = play (own, 220.0, -18.0);
        double worst = 0.0; for (int k = 2; k < 8; ++k) worst = std::max (worst, std::abs (a.h[k] - b.h[k]));
        within ("Umber in the mid band against Umber itself, harmonics 2 to 7, dB", worst, 0.0, 0.7);
        const double weak = gainDb (s, 1000.0); s.set ("turbo", 1.0);
        close ("Turbo, dB", gainDb (s, 1000.0) - weak, 12.0, 0.1);
    }

    section ("drive.harbor");
    {
        Subject s ("drive.harbor");
        s.set ("distortion", 0.0); s.set ("color", 0.0);
        close ("no distortion, no Color, Level 6: the input, dB", gainDb (s, 1000.0), 0.0, 0.1);
        struct Band { const char* id; double hz, most; };
        for (const Band b : { Band { "bass", 60.0, 18.0 }, Band { "mid", 850.0, 10.0 }, Band { "treble", 4000.0, 12.0 } })
        {
            s.set (b.id, b.most);
            const double at = summit (0.5 * b.hz, 2.0 * b.hz, [&] (double f) { return gainDb (s, f); });
            close (std::string (b.id) + ": highest at, Hz", at, b.hz, 0.05 * b.hz); close (std::string (b.id) + ": there, dB", gainDb (s, b.hz), b.most, 1.0);
            s.set (b.id, -b.most); close (std::string (b.id) + " turned down, dB", gainDb (s, b.hz), -b.most, 1.0);
            s.set (b.id, 0.0);
        }
        s.set ("color", 1.0);
        against ("Color", s, kFrequencies, 0.1, [] (double hz) { return db (std::abs (peak (hz, 80.0, 0.7, 4.0) * peak (hz, 500.0, 0.6, -6.0) * peak (hz, 3000.0, 0.7, 4.0))); });
        s.set ("distortion", 1.0); s.set ("gain", 0.0);
        against ("clean and distorted channel together", s, kFrequencies, 0.25, [] (double hz)
        { return db (std::abs (0.575 * peak (hz, 80.0, 0.7, 4.0) * peak (hz, 500.0, 0.6, -6.0) * peak (hz, 3000.0, 0.7, 4.0) + 0.5 * 10.0 * high2 (hz, 150.0) * low2 (hz, 5000.0))); });
        s.set ("distortion", 0.0); s.set ("level", 10.0); const double top = gainDb (s, 1000.0); s.set ("level", 0.2);
        close ("range of Level, dB", top - gainDb (s, 1000.0), 40.0, 1.0);
        s.defaults(); s.set ("blend", 10.0); s.set ("gate", 1.0);
        // Where the gate lets go, in dBFS peak, at both ends of Trigger.
        double from[2];
        for (int end = 0; end < 2; ++end)
        {
            s.set ("trigger", 10.0 * end);
            double lo = -70.0, hi = -10.0;
            for (int i = 0; i < 9; ++i) { const double m = 0.5 * (lo + hi); if (play (s, 1000.0, m - 3.01, 0.2).thd > 5.0) hi = m; else lo = m; }
            from[end] = 0.5 * (lo + hi);
        }
        std::printf ("      the gate opens at %.1f and %.1f dBFS\n", from[0], from[1]);
        close ("range of Trigger, dB", from[1] - from[0], 28.0, 1.5);
        s.set ("trigger", 10.0); within ("closed gate: the clean signal stays, dB", play (s, 1000.0, -40.0).level + 40.0, -25.0, -5.0);
        within ("  and is all there is: distortion, percent", play (s, 1000.0, -40.0).thd, 0.0, 0.5);
        s.defaults(); within ("open: distortion of 440 Hz at the defaults, percent", play (s, 440.0, -18.0).thd, 10.0, 80.0);
    }

    section ("drive.velvet");
    {
        Subject s ("drive.velvet");
        s.set ("bass", 0.0); s.set ("treble", 0.0);
        const auto flat = gains (s, kFrequencies);
        double least = 1.0e9, most = -1.0e9; for (const auto& g : flat) { least = std::min (least, db (std::abs (g))); most = std::max (most, db (std::abs (g))); }
        within ("Bass and Treble at 0: 41 Hz to 6 kHz within, dB", most - least, 0.0, 0.5);
        const auto l = play (s, 1000.0, -18.0);
        close ("second harmonic at -18 dBFS, dBc", l.h[2], -50.0, 2.0); close ("third harmonic at -18 dBFS, dBc", l.h[3], -65.0, 3.0);
        close ("the core: third harmonic from 40 down to 20 Hz, dB per octave", play (s, 20.0, -18.0, 1.6).h[3] - play (s, 40.0, -18.0, 1.6).h[3], 12.0, 1.5);
        s.set ("low-cut", 1.0);
        const double whole = gainDb (s, 5000.0);
        close ("Low Cut: 3 dB down at, Hz", crossing (45.0, 180.0, whole - 3.01, [&] (double f) { return gainDb (s, f); }), 90.0, 4.5);
        close ("  slope from 22 to 11 Hz, dB", gainDb (s, 22.0) - gainDb (s, 11.0), 6.0, 0.5);
        s.set ("low-cut", 0.0); s.set ("bass", 10.0); s.set ("treble", 10.0);
        const double middle = db (std::abs (flat[4]));
        close ("Bass at 10: half its 15 dB at 150 Hz", gainDb (s, 150.0) - middle, db (std::abs (lowShelf (150.0, 150.0, 0.5, 15.0) * highShelf (150.0, 3500.0, 0.5, 15.0))), 0.25);
        close ("Treble at 10: half its 15 dB at 3.5 kHz", gainDb (s, 3500.0) - middle, db (std::abs (lowShelf (3500.0, 150.0, 0.5, 15.0) * highShelf (3500.0, 3500.0, 0.5, 15.0))), 0.25);
    }

    section ("drive.boulder");
    {
        Subject s ("drive.boulder");
        const auto phrase = [] { Samples x (48000); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs; x[i] = (float) (0.3 * std::exp (-2.0 * t) * (std::sin (2.0 * kPi * 82.4 * t) + 0.5 * std::sin (2.0 * kPi * 247.0 * t))); } return x; }();
        const auto run = [&] { s.reset(); return s.run (phrase); };
        const Samples both = run(); s.set ("level", 0.0); const Samples fuzz = run(); s.defaults(); s.set ("fuzz", 0.0); const Samples drive = run();
        double off = 0.0, all = 0.0; for (size_t i = 0; i < both.size(); ++i) { const double d = (double) both[i] - fuzz[i] - drive[i]; off += d * d; all += (double) drive[i] * drive[i]; }
        within ("the fuzz leaves the overdrive alone: null, dB", 10.0 * std::log10 (off / all), -400.0, -80.0);
        s.set ("drive", 0.0); within ("clean at Drive 0: distortion at -18 dBFS, percent", play (s, 220.0, -18.0).thd, 0.0, 1.0);
        const double least = gainDb (s, 1000.0); s.set ("drive", 10.0); close ("overdrive: gain from Drive 0 to 10, dB", gainDb (s, 1000.0) - least, 34.0, 0.3);
        s.set ("drive", 5.0); within ("uneven: second harmonic of the overdrive, dBc", play (s, 220.0, -18.0).h[2], -30.0, -10.0);
        s.set ("drive", 0.0); const auto plain = gains (s, { 41.0, 9000.0 }); s.set ("low", 10.0); s.set ("high", 0.0); const auto turned = gains (s, { 41.0, 9000.0 });
        close ("Low at 10, 41 Hz, dB", db (std::abs (turned[0] / plain[0])), db (std::abs (lowShelf (41.0, 100.0, 0.7071, 12.0))), 0.1); close ("High at 0, 9 kHz, dB", db (std::abs (turned[1] / plain[1])), db (std::abs (highShelf (9000.0, 2500.0, 0.7071, -12.0))), 0.1);
        s.defaults(); s.set ("level", 0.0); s.set ("fuzz-tone", 0.0);
        const auto weak = [&s] (double hz) { return db (std::abs (gains (s, { hz }, kFs, 1.0e-6)[0])); };
        s.set ("sustain", 0.0); const double low = weak (250.0); s.set ("sustain", 10.0); close ("fuzz: gain from Sustain 0 to 10, dB", weak (250.0) - low, 35.0, 0.5);
        s.set ("sustain", 5.0); s.set ("fuzz-tone", 5.0);
        const double dip = play (s, 750.0, -18.0).level; within ("Fuzz Tone in the middle: 750 Hz below 150 Hz, dB", play (s, 150.0, -18.0).level - dip, 3.0, 20.0); within ("  and below 3 kHz, dB", play (s, 3000.0, -18.0).level - dip, 3.0, 20.0);
        s.set ("octave", 1.0); s.set ("fuzz-tone", 0.0); within ("Octave: twice the frequency above the frequency itself, dB", play (s, 220.0, -18.0).h[2], 15.0, 400.0);
    }
    return finish();
}
