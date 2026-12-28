// Repeats at another pitch: delay.halo, stair and harmony, against the numbers of
// the specification.
#include "DelayTestSecondTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;
// A plucked note, and the time at which its attack is first heard above a fifth of its height.
Signal struck (int n, int at, double hz)
{
    Signal s ((size_t) n);
    const auto p = pluck (n - at, fs, hz, 0.3);
    for (size_t i = 0; i < p.size(); ++i) s[(size_t) at + i] = p[i] * (float) std::exp (-(double) i / 4800);
    return s;
}
double attack (const Signal& s, int from, int n)
{
    const double top = peak (s, from, n);
    for (int i = from; i < from + n; ++i) if (std::abs (s[(size_t) i]) > 0.2 * top) return i * 1000 / fs;
    return std::nan ("");
}
int ms (double t) { return (int) std::lround (0.001 * t * fs); }
double midi (double note) { return 440.0 * std::exp2 ((note - 69) / 12); }

void halo()
{
    std::printf ("--- delay.halo\n");
    Unit u ("delay.halo");
    const auto bare = [&]() -> Unit& { u.defaults(); return single (u).set ("pitchfb", 0); };
    bare().set ("pitchbal", 100).settle();
    auto y = u.run (sine ((int) (3 * fs), fs, 440, 0.2)).l;
    near ("+12 semitones, balance 100, 440 Hz: pitch, cents from 880", cents (pitch (y, (int) fs, (int) (1.8 * fs), fs, 880), 880), 0, 3);
    between ("what is left at 440 Hz against 880, dB", level (y, (int) fs, (int) (1.8 * fs), fs, 440) - level (y, (int) fs, (int) (1.8 * fs), fs, 880), -300, -30);
    near ("level of the shifted sound, dB", db (rms (y, (int) fs, (int) fs) * std::sqrt (2.0) / 0.2), 0, 1);
    for (double p : { -24.0, -5.0, 0.0, 7.0, 24.0 })
    {
        bare().set ("pitchbal", 100).set ("pitch", p).settle();
        const double want = 440 * std::exp2 (p / 12);
        y = u.run (sine ((int) (3 * fs), fs, 440, 0.2)).l;
        near (std::to_string ((int) p) + " semitones, cents", cents (pitch (y, (int) fs, (int) (1.8 * fs), fs, want), want), 0, 3);
    }
    bare().set ("pitchbal", 0).settle();
    y = u.run (sine ((int) (2 * fs), fs, 440, 0.2)).l;
    between ("balance 0, no feedback: 880 Hz against 440, dB", level (y, (int) fs, 43200, fs, 880) - level (y, (int) fs, 43200, fs, 440), -500, -70);
    for (double rate : { 44100.0, 48000.0, 96000.0 }) near ("balance 0: repeat at 500 ms at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs ("delay.halo", 500, 120, [] (Unit& v) { single (v).set ("pitchbal", 0).set ("pitchfb", 0); }, rate), 500, 0.1);
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.halo", 400, 150, [] (Unit& v) { single (v).set ("pitchbal", 0).set ("pitchfb", 0).set ("note", 10); }), 400, 0.1);

    // What would end above half the rate is taken away first: 15 kHz would come back at 48 - 30 = 18 kHz.
    bare().set ("pitchbal", 100).settle();
    y = u.run (sine ((int) (2 * fs), fs, 15000, 0.2)).l;
    between ("+12, 15 kHz in: 18 kHz out, dB", level (y, (int) fs, 43200, fs, 18000) - db (0.2), -300, -40);
    // The shifted copy is where the plain one is, although the shifter is slow.
    bare().set ("pitchbal", 100).settle();
    for (double p : { 12.0, -12.0, 7.0 })
    {
        u.set ("pitch", p).settle();
        double worst = 0;
        for (int lead : { 100, 113, 127, 141 }) // wherever the grains happen to be
        {
            u.run (sine (ms (300), fs, 200, 0.2)); u.quiet (ms (900 + lead));
            const auto x = struck (ms (900), ms (100), 330);
            const auto z = u.run (x).l;
            worst = std::max (worst, std::abs (attack (z, 0, ms (900)) - attack (x, 0, ms (900)) - 500));
        }
        between (std::to_string ((int) p) + " semitones: attack of the shifted repeat, off by ms", worst, 0, 9); // most of the sound leaves the all-passes 5 to 14 ms behind the first arrival
    }

    // The stack: 880 from the input, 1760 from the shifted feedback in the second repeat.
    bare().set ("pitchbal", 100).set ("pitchfb", 50).settle();
    y = u.run (burst ((int) (2 * fs), fs, 440, 0.2, 0, ms (400), ms (20))).l;
    const auto at = [&] (double t, double hz) { return level (y, ms (t), ms (250), fs, hz) - db (0.2); };
    between ("Pitch Feedback 50: repeat 1 at 1760 Hz, dB", at (560, 1760), -300, -30);
    near ("Pitch Feedback 50: repeat 2 at 1760 Hz, dB", at (1060, 1760), -6, 1.5);
    between ("and at 880 Hz against it, dB", at (1060, 880) - at (1060, 1760), -300, -25);
    bare().set ("pitchbal", 0).set ("feedback", 60).set ("pitchfb", 30).settle();
    y = u.run (burst ((int) (2 * fs), fs, 440, 0.2, 0, ms (400), ms (20))).l;
    near ("Feedback 60: plain part of repeat 2, dB", at (1060, 440), db (0.6), 0.1);
    near ("Pitch Feedback 30: shifted part of repeat 2, dB", at (1060, 880), db (0.3), 1);

    // Both feedbacks at 100: scaled to 50 and 50, so nothing grows.
    for (double p : { 12.0, -12.0, 0.0, 7.0 })
    {
        u.defaults().set ("mix", 100).set ("feedback", 100).set ("pitchfb", 100).set ("pitch", p).set ("highcut", 20000).settle();
        double early = 0, late = 0;
        for (int s = 0; s < 30; ++s) { const auto o = u.run (s < 1 ? noise ((int) fs, 0.3, 5) : Signal ((size_t) fs)); (s < 3 ? early : late) = std::max (s < 3 ? early : late, peak (o.l)); }
        between ("both at 100, " + std::to_string ((int) p) + " semitones, 30 s: later peak against early peak", late / early, 0, 1.0);
    }
    // High Cut belongs to the shifted sound.
    bare().set ("pitchbal", 100).set ("pitch", 0).set ("highcut", 1000).settle();
    near ("High Cut 1 kHz on the shifted sound at 1 kHz, dB", level (u.run (sine ((int) (2 * fs), fs, 1000, 0.1)).l, (int) fs, 43200, fs, 1000) - db (0.1), -3.01, 0.2);
    u.set ("pitchbal", 0).settle();
    near ("and not on the plain one, dB", level (u.run (sine ((int) (2 * fs), fs, 1000, 0.1)).l, (int) fs, 43200, fs, 1000) - db (0.1), 0, 0.05);
    // Ducking in front holds back both.
    bare().set ("pitchbal", 50).set ("duckpre", 100).settle();
    between ("Duck Pre 100: repeat of a loud note, dB", db (peak (u.run (burst ((int) (2 * fs), fs, 1000, 0.25, ms (50), ms (300), 40)).l, ms (400)) / 0.25), -200, -36);
}

void stair()
{
    std::printf ("--- delay.stair\n");
    Unit u ("delay.stair");
    const auto climb = [&] (double interval, double cent, double hz, double time)
    {
        u.defaults(); single (u).set ("interval", interval).set ("cents", cent).set ("feedback", 90).set ("time", time).settle();
        return u.run (burst ((int) (2.5 * fs), fs, hz, 0.2, 0, ms (time - 15), ms (15))).l;
    };
    auto y = climb (7, 0, 220, 350);
    for (int k = 1; k <= 3; ++k)
    {
        const double want = 220 * std::exp2 (7.0 * k / 12);
        near ("+7, 220 Hz: repeat " + std::to_string (k) + ", cents from " + std::to_string (want).substr (0, 6) + " Hz", cents (pitch (y, ms (350.0 * k + 50), ms (240), fs, want), want), 0, 5);
    }
    near ("repeat 2 against repeat 1, dB", level (y, ms (750), ms (240), fs, 493.88) - level (y, ms (400), ms (240), fs, 329.63), db (0.9), 1);
    y = climb (-12, 0, 220, 350);
    for (int k = 1; k <= 2; ++k) near ("-12: repeat " + std::to_string (k) + ", cents", cents (pitch (y, ms (350.0 * k + 50), ms (240), fs, 220 / std::exp2 (k)), 220 / std::exp2 (k)), 0, 5);
    y = climb (0, 50, 440, 350);
    for (int k = 1; k <= 3; ++k) near ("Cents +50: repeat " + std::to_string (k) + ", cents", cents (pitch (y, ms (350.0 * k + 50), ms (240), fs, 440 * std::exp2 (k / 24.0)), 440), 50 * k, 5);

    for (double rate : { 44100.0, 48000.0, 96000.0 }) near ("interval 0: 350 ms at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs ("delay.stair", 350, 120, [] (Unit& v) { single (v).set ("interval", 0); }, rate), 350, 1);
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.stair", 400, 150, [] (Unit& v) { single (v).set ("interval", 0).set ("note", 10); }), 400, 0.1);
    for (double t : { 49.0, 40.0, 23.0 }) near ("short grains: " + std::to_string ((int) t) + " ms, ms", firstRepeatMs ("delay.stair", t, 120, [&] (Unit& v) { single (v).set ("interval", 0).set ("time", t); }), t, 0.1);
    {   // The short grains keep the pitch as well.
        u.defaults(); single (u).set ("interval", 7).set ("time", 40).settle();
        for (double hz : { 110.0, 440.0 })
        {
            u.settle();
            const auto s = u.run (sine ((int) (2 * fs), fs, hz, 0.2)).l;
            near ("40 ms, " + std::to_string ((int) hz) + " Hz, +7: cents", cents (pitch (s, 24000, 60000, fs, hz * std::exp2 (7 / 12.0)), hz * std::exp2 (7 / 12.0)), 0, 5);
        }
    }
    // The repeats of a shifted note come in time as well.
    u.defaults(); single (u).set ("scale", 50).set ("feedback", 100);
    for (double p : { 7.0, 12.0, -12.0, -3.0 })
    {
        u.set ("interval", p).settle();
        double worst[3] {};
        for (int lead : { 0, 11, 23, 37 })
        {
            u.settle(); u.run (sine (ms (40 + lead), fs, 300, 0.001));
            const auto x = struck (ms (1300), ms (100), 330);
            const auto z = u.run (x);
            const double t0 = attack (x, 0, ms (400));
            worst[0] = std::max (worst[0], std::abs (attack (z.l, ms (300), ms (300)) - t0 - 350));
            worst[1] = std::max (worst[1], std::abs (attack (z.l, ms (650), ms (300)) - t0 - 700));
            worst[2] = std::max (worst[2], std::abs (attack (z.r, 0, ms (400)) - t0 - 175));
        }
        between (std::to_string ((int) p) + " semitones: attack of repeat 1, off by ms", worst[0], 0, 3);
        between ("attack of repeat 2, off by ms", worst[1], 0, 5);
        between ("Time Scale 50 %: attack on the right, off by ms", worst[2], 0, 3);
    }

    u.defaults(); single (u).set ("feedback", 100).set ("interval", 0).settle();
    const auto first = u.run (burst ((int) (2 * fs), fs, 1000, 0.2, 0, ms (330), 300)).l;
    Pair last; for (int k = 0; k < 28; ++k) last = u.quiet ((int) fs);
    near ("interval 0 at 100 %: 30 s later, dB", db (rms (last.l, 0, ms (700)) / rms (first, ms (350), ms (700))), 0, 0.05);
}

// The scales once more, as steps between neighbouring notes, to check the table in the block.
double wanted (const std::vector<int>& steps, int key, int note, int by)
{
    std::vector<int> notes;                 // all notes of the scale from far below to far above
    for (int n = key - 60; n < 140;) for (int s : steps) { notes.push_back (n); n += s; }
    size_t at = 0;
    while (notes[at] != note) ++at;
    return notes[(size_t) ((int) at + by)];
}

void harmony()
{
    std::printf ("--- delay.harmony\n");
    Unit u ("delay.harmony");
    const auto bare = [&]() -> Unit& { u.defaults(); return single (u).set ("level2", 0).set ("pan1", 0).set ("level1", 100); };
    // One steady note in, the pitch of voice 1 out.
    const auto voice = [&] (double note, double guess)
    {
        u.settle();
        const auto y = u.run (sine ((int) (2.4 * fs), fs, midi (note), 0.2)).l;
        return pitch (y, (int) fs, (int) (1.3 * fs), fs, midi (guess));
    };
    bare().set ("voice1", 2);
    near ("C major, E in, +2: cents from G (392.0 Hz)", cents (voice (64, 67), 391.995), 0, 8);
    near ("C major, C in, +2: cents from E (329.6 Hz)", cents (voice (60, 64), 329.628), 0, 8);

    // Every scale, two keys, notes and steps against intervals counted by hand.
    const std::vector<std::pair<std::string, std::vector<int>>> scales {
        { "Major", { 2, 2, 1, 2, 2, 2, 1 } }, { "Minor", { 2, 1, 2, 2, 1, 2, 2 } }, { "Harmonic Minor", { 2, 1, 2, 2, 1, 3, 1 } }, { "Melodic Minor", { 2, 1, 2, 2, 2, 2, 1 } },
        { "Dorian", { 2, 1, 2, 2, 2, 1, 2 } }, { "Mixolydian", { 2, 2, 1, 2, 2, 1, 2 } }, { "Minor Pentatonic", { 3, 2, 2, 3, 2 } }, { "Major Pentatonic", { 2, 2, 3, 2, 3 } } };
    for (size_t s = 0; s < scales.size(); ++s)
    {
        double worst = 0;
        const int key = s % 2 == 0 ? 9 : 4;             // A and E
        int note = 48 + key;                            // up the scale from there
        for (size_t d = 0; d < scales[s].second.size(); note += scales[s].second[d], ++d) for (int by : { -7, -3, -1, 1, 2, 5 }) // a step of one passes every note of the scale
        {
            bare().set ("scale", (double) s).set ("key", key).set ("voice1", by).set ("time", 100);
            const double want = wanted (scales[s].second, key, note, by);
            u.settle();
            const auto y = u.run (sine ((int) (0.9 * fs), fs, midi (note), 0.2)).l;
            worst = std::max (worst, std::abs (cents (pitch (y, (int) (0.4 * fs), (int) (0.48 * fs), fs, midi (want)), midi (want))));
        }
        between (scales[s].first + ": all notes, steps from -7 to 7, largest error, cents", worst, 0, 8);
    }
    bare().set ("voice1", 2);
    near ("C sharp in C major counts as C: +4 semitones, cents", cents (voice (61, 65), midi (65)), 0, 8);

    // Times: voice 1 at 400, voice 2 at 75 % of it, the root at 400 ms.
    u.defaults(); single (u).set ("time", 400).set ("pan1", -100).set ("pan2", 100).settle();
    double off[2] {};
    for (int lead : { 0, 9, 19, 31 })
    {
        u.settle(); u.run (sine ((int) fs, fs, midi (60), 0.2)); u.quiet ((int) (1.5 * fs) + ms (lead));
        const auto x = struck (ms (900), ms (100), midi (60));
        const auto o = u.run (x);
        const double t0 = attack (x, 0, ms (900));
        off[0] = std::max (off[0], std::abs (attack (o.l, 0, ms (900)) - t0 - 400)); off[1] = std::max (off[1], std::abs (attack (o.r, 0, ms (900)) - t0 - 300));
    }
    between ("voice 1, left, at 400 ms, off by ms", off[0], 0, 3);
    between ("voice 2, right, at 300 ms, off by ms", off[1], 0, 3);
    near ("root, ms", firstRepeatMs ("delay.harmony", 400, 120, [] (Unit& v) { single (v).set ("rootlevel", 100).set ("level1", 0).set ("level2", 0); }), 400, 0.05);
    near ("root as 1/4 at 150 bpm, ms", firstRepeatMs ("delay.harmony", 400, 150, [] (Unit& v) { single (v).set ("time", 700).set ("note", 10).set ("rootlevel", 100).set ("level1", 0).set ("level2", 0); }), 400, 0.1);
    near ("Root Level 50 % at Pan 50: left, dB", [] { Unit v ("delay.harmony"); single (v).set ("rootlevel", 50).set ("rootpan", 50).set ("level1", 0).set ("level2", 0).settle(); return db (peak (v.run (pulse (24000, 0.2)).l) / 0.2); }(), db (0.25), 0.01);

    // What is in the line keeps its interval: C, then E, 500 ms each, times 1000 ms.
    bare().set ("time", 1000).set ("feedback", 90).settle();
    Signal two ((size_t) (3.2 * fs));
    for (int i = 0; i < ms (1000); ++i)
    {
        const double hz = i < ms (500) ? midi (60) : midi (64), e = std::min ({ 1.0, (i % ms (500)) / 480.0, (ms (500) - i % ms (500)) / 480.0 });
        two[(size_t) i] = (float) (0.2 * e * std::sin (2 * kPi * hz * i / fs));
    }
    const auto y = u.run (two).l;
    near ("echo of C while E is played: cents from E4", cents (pitch (y, ms (1120), ms (330), fs, midi (64)), midi (64)), 0, 8);
    near ("echo of E: cents from G4", cents (pitch (y, ms (1640), ms (330), fs, midi (67)), midi (67)), 0, 8);
    near ("second echo of C: the same note again", cents (pitch (y, ms (2120), ms (330), fs, midi (64)), midi (64)), 0, 8);

    // A slip of 25 ms to a note with another interval (D sharp counts as D: 3 semitones) is too short to count.
    bare().set ("time", 100).settle();
    Signal slip ((size_t) (1.4 * fs));
    double turn = 0;
    for (int i = 0; i < (int) slip.size(); ++i) { turn += 2 * kPi * (i >= ms (700) && i < ms (725) ? midi (63) : midi (60)) / fs; slip[(size_t) i] = (float) (0.2 * std::sin (turn)); }
    const auto s = u.run (slip).l;
    near ("C with a slip of 25 ms: level of E right behind it, dB", level (s, ms (830), ms (200), fs, midi (64)) - db (0.2), 0, 1);
    between ("and of D sharp, dB", level (s, ms (830), ms (200), fs, midi (63)) - db (0.2), -300, -30);

    // A triad after a single note: the interval of that note stays, so the whole chord moves by 4 semitones.
    bare().set ("time", 300).settle();
    Signal chord ((size_t) (3 * fs));
    for (int i = 0; i < (int) chord.size(); ++i)
    {
        const double t = i / fs;
        chord[(size_t) i] = (float) (t < 1 ? 0.2 * std::sin (2 * kPi * midi (60) * t) : 0.1 * (std::sin (2 * kPi * midi (60) * t) + std::sin (2 * kPi * midi (64) * t) + std::sin (2 * kPi * midi (67) * t)));
    }
    const auto z = u.run (chord).l;
    double least = 0;
    for (double n : { 64.0, 68.0, 71.0 }) least = std::min (least, level (z, (int) (1.6 * fs), (int) (1.3 * fs), fs, midi (n)) - db (0.1));
    between ("C major chord after C: weakest of the three notes 4 semitones up, dB", least, -4, 0.5);
    double wrong = -300;
    for (double n : { 63.0, 67.0, 70.0 }) wrong = std::max (wrong, level (z, (int) (1.6 * fs), (int) (1.3 * fs), fs, midi (n)) - db (0.1));
    between ("the same 3 semitones up, dB", wrong, -300, -15);
}
} // namespace

// With any argument only the numbers of the specification, without the general checks.
int main (int argc, char**)
{
    halo(); stair(); harmony();
    if (argc > 1) return finish();
    fades ("delay.halo", [] (Unit& u) { single (u).set ("pitchbal", 0).set ("pitchfb", 0); });
    fades ("delay.stair", [] (Unit& u) { single (u).set ("interval", 0); });
    fades ("delay.harmony", [] (Unit& u) { single (u).set ("rootlevel", 100).set ("level1", 0).set ("level2", 0); });
    ducksPost ("delay.halo", [] (Unit& u) { single (u).set ("time", 800).set ("pitchbal", 0).set ("pitchfb", 0); }, 800);
    health ("delay.halo", { .steady = [] (Unit& u) { single (u).set ("pitchbal", 0).set ("pitchfb", 0); } });
    health ("delay.stair", { .steady = [] (Unit& u) { single (u).set ("interval", 0); } });
    health ("delay.harmony", { .steady = [] (Unit& u) { single (u).set ("level1", 0).set ("level2", 0).set ("rootlevel", 100); }, .loud = 20.0, .centred = false }); // three voices with Level at +12 dB
    return finish();
}
