// Voices beside the direct sound: free intervals, harmonies in a key and in a scale.
#include "PitchTestTools.h"
using namespace pitchtest;

namespace
{
const double fs = 48000.0;
const int sec = 48000;

// Shift of a voice in cents against the note played. The note is a sine, so the only
// line of the voice is its own. With `shift` wrong by a semitone the search finds
// nothing at the expected place.
double off (Unit& u, double hz, double semitones, bool right = false)
{
    u.settle();
    const Pair p = u.run (sine ((int) (1.6 * sec), fs, hz, 0.1));
    return error (right ? p.r : p.l, (int) (0.4 * sec), (int) (1.1 * sec), fs, hz * std::pow (2.0, semitones / 12.0));
}
} // namespace

int main()
{
    // --- two free intervals ------------------------------------------------------------------------
    {
        Unit u ("pitch.twin-shift");
        u.set ("direct", 0).set ("level1", 100);
        double worst = 0.0;
        for (const char* mode : { "Fast", "Medium", "Slow", "Mono" })
            for (int semis : { 7, -12, 24, -24, 1 })
            {
                u.pick ("mode1", mode).set ("pitch1", semis);
                worst = std::max (worst, std::abs (off (u, 220.0, semis)));
            }
        between ("twin shift: largest error, 5 intervals in 4 modes, cents", worst, 0, 3);
        u.set ("pitch1", 0).set ("fine1", 50);
        for (const char* mode : { "Medium", "Mono" }) { u.pick ("mode1", mode); near (std::string ("twin shift, Fine +50, ") + mode + ", cents", off (u, 220.0, 0.5), 0, 1); }

        // Which mode answers first.
        u.set ("fine1", 0).set ("pitch1", 3);
        Signal pick = silence (sec);
        addPluck (pick, fs, 440.0, 0.4, 10000, 30000, 4);
        double arrival[4];
        const char* order[4] { "Mono", "Fast", "Medium", "Slow" };
        const double promised[4] { 5.0, 10.667, 21.333, 32.0 };
        for (int k = 0; k < 4; ++k)
        {
            u.pick ("mode1", order[k]);
            const Signal y = u.fresh (pick);
            arrival[k] = 1000.0 * (onset (y, 0.3 * peak (y)) - onset (pick, 0.3 * peak (pick))) / fs;
            near (std::string ("twin shift, ") + order[k] + ": readout, ms", u.fx().readout (0), promised[k], 0.01);
            near (std::string ("twin shift, ") + order[k] + ": arrival of a pick, ms", arrival[k], promised[k], 4.0);
        }
        yes ("twin shift: Mono before Fast before Medium before Slow", arrival[0] < arrival[1] && arrival[1] < arrival[2] && arrival[2] < arrival[3]);

        // Pre-delay, at unison so that the pick keeps its shape.
        u.pick ("mode1", "Mono").set ("pitch1", 0).set ("delay1", 0);
        const Signal a = u.fresh (pick);
        const Signal b = u.set ("delay1", 300).fresh (pick);
        between ("twin shift, Pre-delay 300 ms: difference to the voice moved by 14400 samples, dB", db (apart (b, a, 0, sec - 14400, 14400)), -400, -80);

        // Feedback: every repeat one step higher.
        for (const char* mode : { "Mono", "Fast" })
        {
            u.pick ("mode1", mode).set ("pitch1", 2).set ("delay1", 100).set ("feedback", 50);
            Signal burst = silence (sec);
            for (int i = 0; i < 3360; ++i) burst[(size_t) (4800 + i)] = (float) (0.3 * std::sin (2.0 * kPi * 440.0 * i / fs) * std::sin (kPi * i / 3360.0));
            const Signal y = u.fresh (burst);
            // The single-note heads stand between the base delay and one splice more, which
            // is 4 ms and up to a period of 2.3 ms.
            const bool notes = std::string (mode) == "Mono";
            const double engine = notes ? 240 : 512, slack = notes ? 6.3 : 0.5;
            double worstPitch = 0.0, soonest = 1.0e9, latest = 0.0, first = 0.0, worstLevel = 0.0, last = 0.0;
            for (int n = 1; n <= 3; ++n)
            {
                const double want = 440.0 * std::pow (2.0, 2.0 * n / 12.0);
                const int middle = (int) (4800 + 1680 + n * (4800 + engine));
                worstPitch = std::max (worstPitch, std::abs (cents (momentary (y, middle, 1600, fs, want), want)));
                // Centre of the repeat's energy.
                double e = 0.0, t = 0.0;
                for (int i = middle - 2400; i < middle + 2400; ++i) { const double p = (double) y[(size_t) i] * y[(size_t) i]; e += p; t += p * i; }
                const double centre = t / e;
                if (n > 1) { soonest = std::min (soonest, centre - last); latest = std::max (latest, centre - last); }
                last = centre;
                if (n == 1) first = std::sqrt (e); else worstLevel = std::max (worstLevel, std::abs (db (std::sqrt (e) / first) + 6.4 * (n - 1)));
            }
            between (std::string ("twin shift, Feedback, ") + mode + ": error of the repeats at +2 +4 +6, cents", worstPitch, 0, 5);
            const double apart = 100.0 + 1000.0 * engine / fs;
            between (std::string ("twin shift, Feedback, ") + mode + ": shortest time between repeats, ms", 1000.0 * soonest / fs, apart - 0.5, apart + slack);
            between (std::string ("twin shift, Feedback, ") + mode + ": longest time between repeats, ms", 1000.0 * latest / fs, apart - 0.5, apart + slack);
            // 50 % is a loop gain of 0.475, 6.5 dB per turn.
            between (std::string ("twin shift, Feedback, ") + mode + ": level of the repeats off 6.4 dB steps, dB", worstLevel, 0, 1.2);
        }
        u.set ("feedback", 0).set ("delay1", 0);

        // Sides.
        u.pick ("mode1", "Mono").pick ("mode2", "Mono").set ("pitch1", 7).set ("pitch2", -12).set ("level2", 100).pick ("voices", "2 Stereo").settle();
        const Pair p = u.run (sine (2 * sec, fs, 220.0, 0.1));
        between ("twin shift, 2 Stereo: voice 1 on the right, dB", db (level (p.r, sec / 2, sec, fs, 329.6276) / level (p.l, sec / 2, sec, fs, 329.6276)), -400, -60);
        between ("twin shift, 2 Stereo: voice 2 on the left, dB", db (level (p.l, sec / 2, sec, fs, 110.0) / level (p.r, sec / 2, sec, fs, 110.0)), -400, -60);
        u.pick ("voices", "2 Mono").set ("pan1", -100).set ("pan2", 100).settle();
        const Pair q = u.run (sine (2 * sec, fs, 220.0, 0.1));
        between ("twin shift, Pan 1 at -100: voice 1 on the right, dB", db (level (q.r, sec / 2, sec, fs, 329.6276) / level (q.l, sec / 2, sec, fs, 329.6276)), -400, -60);
        // Direct sound without delay.
        u.set ("level1", 0).set ("level2", 0).set ("direct", 100);
        const Signal n = noise (sec, 0.3, 2);
        between ("twin shift: direct sound against the input, dB", db (apart (u.fresh (n), n, 0, sec)), -400, -100);
    }

    // --- in a key -----------------------------------------------------------------------------------------
    // The major scale, written out: whole, whole, half, whole, whole, whole, half.
    const int major[7] { 0, 2, 4, 5, 7, 9, 11 };
    const auto step = [&] (int degree, int steps) { const int to = degree + steps + 70; return major[to % 7] + 12 * (to / 7) - 120 - major[degree]; };
    {
        Unit u ("pitch.key-voices");
        u.set ("direct", 0).set ("level1", 100).pick ("key", "C (Am)");
        struct Case { const char* name; int steps; int table[7]; };
        const Case cases[] { { "+3rd", 2, { 4, 3, 3, 4, 4, 3, 3 } }, { "-3rd", -2, { -3, -3, -4, -3, -3, -4, -4 } }, { "+4th", 3, { 5, 5, 5, 6, 5, 5, 5 } },
                             { "+5th", 4, { 7, 7, 7, 7, 7, 7, 6 } }, { "+6th", 5, { 9, 9, 8, 9, 9, 8, 8 } }, { "+10th", 9, { 16, 15, 15, 16, 16, 15, 15 } } };
        for (const Case& c : cases)
        {
            u.pick ("harmony1", c.name);
            double worst = 0.0; bool agrees = true;
            for (int d = 0; d < 7; ++d)
            {
                agrees = agrees && step (d, c.steps) == c.table[d];
                worst = std::max (worst, std::abs (off (u, noteHz (60 + major[d]), c.table[d])));
            }
            between (std::string ("key voices, C, ") + c.name + ", seven notes from C4: largest error, cents", worst, 0, 3);
            yes (std::string ("table of ") + c.name + " follows from the scale", agrees);
        }
        u.pick ("key", "G (Em)").pick ("harmony1", "+3rd");
        near ("key voices, G, +3rd on B3: cents off D4 293.66 Hz", off (u, 246.9417, 3), 0, 3);
        // Two octaves of names, one note each: D4 in C major.
        u.pick ("key", "C (Am)");
        double worst = 0.0;
        for (int k = 0; k < 29; ++k) { u.set ("harmony1", k); worst = std::max (worst, std::abs (off (u, noteHz (62), step (1, k - 14)))); }
        between ("key voices, 29 intervals above and below D4: largest error, cents", worst, 0, 3);

        // The table of twelve notes.
        u.pick ("harmony1", "User").set ("user1A", -5);
        near ("key voices, User A = -5: cents off E3 for A3", off (u, 220.0, -5), 0, 3);
        near ("key voices, User A = -5: B3 stays", off (u, 246.9417, 0), 0, 3);
        // A chromatic note moves like the scale note below it: F#4 like F4, +4.
        u.pick ("harmony1", "+3rd");
        near ("key voices, C, +3rd on F#4: moves by 4 like F", off (u, noteHz (66), 4), 0, 3);
        // A bend goes along: A3 a quarter tone sharp, still a minor third above.
        near ("key voices, bend of 50 cents on A3: harmony above the bent note", off (u, 220.0 * std::pow (2.0, 0.5 / 12.0), 3), 0, 5);

        // Slow bend up to the middle and beyond: the harmony follows without a step until the note flips.
        u.settle();
        Signal glide = silence (3 * sec);
        double ph = 0.0;
        for (int i = 0; i < 3 * sec; ++i) { const double c = std::clamp ((i - sec) / (double) sec, 0.0, 1.0) * 60.0; ph += 220.0 * std::pow (2.0, c / 1200.0) / fs; glide[(size_t) i] = (float) (0.1 * std::sin (2.0 * kPi * ph)); }
        const Signal y = u.run (glide).l;
        near ("key voices, slow bend of 60 cents: harmony at the end, cents above A3", cents (pitch (y, (int) (2.2 * sec), (int) (0.7 * sec), fs, 270.8), 220.0), 360, 5);

        u.pick ("instrument", "Bass").pick ("harmony1", "+5th").pick ("key", "E (C#m)");
        near ("key voices, Bass, E, +5th on E1: cents off B1", off (u, 41.2034, 7), 0, 3);
        // Sides and pre-delay.
        u.pick ("instrument", "Guitar").pick ("key", "C (Am)").pick ("harmony1", "+3rd").pick ("harmony2", "-4th").pick ("voices", "2 Stereo").set ("level2", 100).settle();
        const Pair p = u.run (sine (2 * sec, fs, noteHz (60), 0.1));
        near ("key voices, 2 Stereo: left, cents off E4", error (p.l, sec / 2, sec, fs, noteHz (64)), 0, 3);
        near ("key voices, 2 Stereo: right, cents off G3", error (p.r, sec / 2, sec, fs, noteHz (55)), 0, 3);
        between ("key voices, 2 Stereo: left voice on the right, dB", db (level (p.r, sec / 2, sec, fs, noteHz (64)) / level (p.l, sec / 2, sec, fs, noteHz (64))), -400, -50);
    }

    // --- in a scale -------------------------------------------------------------------------------------------
    {
        Unit u ("pitch.scale-pair");
        u.set ("mix", 100).pick ("voices", "Shift 1 only").pick ("shift1", "+3rd");
        near ("scale pair, C major, +3rd on D4: F4", off (u, noteHz (62), 3), 0, 3);
        near ("scale pair, C major, +3rd on C4: E4", off (u, noteHz (60), 4), 0, 3);
        u.pick ("key", "A").pick ("scale", "Minor");
        const int minor[7] { 57, 59, 60, 62, 64, 65, 67 }, wanted[7] { 3, 3, 4, 3, 3, 4, 4 };
        double worst = 0.0;
        for (int k = 0; k < 7; ++k) worst = std::max (worst, std::abs (off (u, noteHz (minor[k]), wanted[k])));
        between ("scale pair, A minor, +3rd on A B C D E F G: largest error, cents", worst, 0, 3);
        // A scale of five notes: a third is two notes on. A C D E G from A: C D, D E, ...
        u.pick ("scale", "Minor pentatonic");
        near ("scale pair, A minor pentatonic, +3rd on A3: D4", off (u, noteHz (57), 5), 0, 3);
        near ("scale pair, A minor pentatonic, +3rd on D4: G4", off (u, noteHz (62), 5), 0, 3);

        // All fourteen scales in D, written as the steps from note to note: two notes up and
        // three notes down from every degree.
        const struct { const char *name, *steps; } scales[14] { { "Major", "2212221" }, { "Dorian", "2122212" }, { "Phrygian", "1222122" }, { "Lydian", "2221221" }, { "Mixolydian", "2212212" },
            { "Minor", "2122122" }, { "Locrian", "1221222" }, { "Harmonic minor", "2122131" }, { "Melodic minor", "2122221" }, { "Major pentatonic", "22323" }, { "Minor pentatonic", "32232" },
            { "Blues", "321132" }, { "Whole tone", "222222" }, { "Diminished", "21212121" } };
        double furthest = 0.0;
        for (const auto& s : scales)
        {
            const std::string steps = s.steps;
            const int count = (int) steps.size();
            const auto climb = [&] (int degree) { int sum = 0; for (int k = 0; k < std::abs (degree); ++k) sum += degree > 0 ? steps[(size_t) (k % count)] - '0' : -(steps[(size_t) (count - 1 - k % count)] - '0'); return sum; };
            for (int degree = 0; degree < count; ++degree)
                for (int way : { 2, -3 })
                {
                    u.pick ("key", "D").pick ("scale", s.name).pick ("shift1", way > 0 ? "+3rd" : "-4th");
                    const double e = std::abs (off (u, noteHz (62 + climb (degree)), climb (degree + way) - climb (degree)));
                    if (e > 3.0) std::printf ("      %s, degree %d, %d notes: %.0f cents\n", s.name, degree + 1, way, e);
                    furthest = std::max (furthest, e);
                }
        }
        between ("scale pair, 14 scales in D, every degree, a third up and a fourth down: largest error, cents", furthest, 0, 3);

        u.pick ("key", "C").pick ("scale", "Major").pick ("shift1", "Dominant pedal");
        double pedal = 0.0;
        for (int midi : { 57, 59, 60, 62, 64, 65, 67, 70 })
        {
            // The G nearest to the note, found by trying.
            double best = 1.0e9, hz = noteHz (midi);
            for (int g = 7; g < 128; g += 12) if (std::abs (g - midi) < std::abs (best - midi)) best = g;
            pedal = std::max (pedal, std::abs (off (u, hz, best - midi)));
        }
        between ("scale pair, Dominant pedal in C under eight notes: largest distance to a G, cents", pedal, 0, 3);
        u.pick ("shift1", "Unison").set ("quantize", 1);
        near ("scale pair, Quantise, A3 30 cents sharp: cents off 220 Hz", off (u, 220.0 * std::pow (2.0, 0.3 / 12.0), -0.3), 0, 3);
        u.set ("quantize", 0).pick ("shift1", "User 1").set ("user1D", 9).set ("user1E", -2);
        near ("scale pair, User 1, D = 9", off (u, noteHz (62), 9), 0, 3);
        near ("scale pair, User 1, E = -2", off (u, noteHz (64), -2), 0, 3);

        // Second voice in its own key.
        u.pick ("voices", "Stereo pair").pick ("shift1", "+3rd").pick ("shift2", "+3rd").pick ("key2", "D").pick ("scale2", "Major").settle();
        const Pair p = u.run (sine (2 * sec, fs, noteHz (62), 0.1));
        near ("scale pair, D4: voice 1 in C, cents off F4", error (p.l, sec / 2, sec, fs, noteHz (65)), 0, 3);
        near ("scale pair, D4: voice 2 in D, cents off F#4", error (p.r, sec / 2, sec, fs, noteHz (66)), 0, 3);
        between ("scale pair, Stereo pair: voice 1 on the right, dB", db (level (p.r, sec / 2, sec, fs, noteHz (65)) / level (p.l, sec / 2, sec, fs, noteHz (65))), -400, -50);

        u.pick ("voices", "Shift 1 only").pick ("shift1", "Unison").pick ("key2", "As voice 1").set ("delay", 0);
        Signal pick = silence (2 * sec);
        addPluck (pick, fs, 220.0, 0.4, 10000, 30000, 4);
        const Signal a = u.fresh (pick), b = u.set ("delay", 1000).fresh (pick);
        between ("scale pair, Delay 1000 ms: difference to the voice moved by 48000 samples, dB", db (apart (b, a, 0, sec, sec)), -400, -80);
        for (const char* source : { "Mid", "Polyphonic" })
        {
            u.set ("delay", 0).pick ("source", source).pick ("shift1", "+5th").pick ("key", "C");
            near (std::string ("scale pair, Source ") + source + ", one note: cents off G4 for C4", off (u, noteHz (60), 7), 0, 3);
        }
    }
    return finish();
}
