// Blocks that catch a piece and repeat it: delay.tiles and delay.catch, against the
// specification.
#include "DelayTestThirdTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;
void tiles()
{
    std::printf ("--- delay.tiles\n");
    Unit u ("delay.tiles");
    const auto clickAt = [] (double msBeforeTheEnd) { return pulse (48000, 0.5, 48000 - (int) std::lround (msBeforeTheEnd * 48)); };
    const auto steps = [&] (double ms, double seconds = 3) { return clicks (press (u, clickAt (ms), silence (seconds)).l); };
    u.set ("first", 500).set ("last", 500).set ("steps", 1);
    auto at = steps (100);
    near ("click 100 ms before the switch: heard at, ms", at[0], 400, 1);
    near ("and again one step later, ms", at[1], 900, 1);

    // 500 to 62.5 ms in four steps. The click lies 10 ms behind the start of the piece.
    u.set ("last", 62.5).set ("steps", 4);
    at = steps (490);
    const double forward[] { 10, 510, 760, 885, 947.5, 1010 };
    for (size_t k = 0; k < 6; ++k) near ("lengths 500, 250, 125, 62.5 ms: click " + std::to_string (k + 1) + ", ms", at[k], forward[k], 1);
    u.set ("boomerang", 1);
    at = steps (490, 4);
    const double back[] { 10, 510, 760, 885, 947.5, 1072.5, 1322.5, 1822.5, 2072.5 };
    for (size_t k = 4; k < 9; ++k) near ("Boomerang: click " + std::to_string (k + 1) + ", ms", at[k], back[k], 1);
    // Reverse, and both in turn.
    u.defaults().set ("first", 500).set ("last", 500).set ("direction", 1); at = steps (100);
    near ("Reverse: the click 100 ms before the end comes after, ms", at[0], 100, 1); near ("then, ms", at[1], 600, 1);
    u.set ("direction", 2); at = steps (100);
    near ("Forward / Reverse, ms", at[0], 400, 1); near ("then backwards, ms", at[1], 600, 1); near ("then forward, ms", at[2], 1400, 1);
    // A last step longer than the piece goes round in it.
    u.defaults().set ("first", 200).set ("last", 800).set ("steps", 2); at = steps (190, 1.6);
    const double longer[] { 10, 210, 410, 610, 810, 1010 };
    for (size_t k = 0; k < 6; ++k) near ("200 to 800 ms: click " + std::to_string (k + 1) + ", ms", at[k], longer[k], 1);

    // Speed 200 %: an octave up, half as long. The click 100 ms into the piece comes after 50.
    u.defaults().set ("first", 400).set ("last", 400).set ("steps", 2).set ("speed", 200); at = steps (300);
    near ("End Speed 200 %: second step, ms", at[1], 450, 1); near ("third, 200 ms later, ms", at[2], 650, 1);
    u.set ("first", 1000).set ("last", 1000);
    auto y = press (u, tones (96000, { { 440, 0.2 } }), silence (3)).l;
    near ("its pitch, Hz", line (y, 48000 + 1000, 22000, 880, 60), 880, 2.5);
    u.set ("speed", 50); y = press (u, tones (96000, { { 440, 0.2 } }), silence (3)).l;
    near ("End Speed 50 %: pitch, Hz", line (y, 48000 + 2000, 90000, 220, 60), 220, 0.6);
    u.set ("speed", 0); y = press (u, tones (96000, { { 440, 0.2 } }), silence (3)).l;
    between ("End Speed 0 %: the tape stands, peak", peak (y, 50000), 0, 1e-6);
    // Pitch keeps the length: the click stays where it was, a tone goes up.
    for (const auto& [step, want] : std::vector<std::pair<double, double>> { { 12, 880 }, { 7, 659.255 }, { -12, 220 } }) for (int way : { 0, 1 })
    {
        u.defaults().set ("ramp", 1).set ("pitch", step).set ("first", 1000).set ("last", 1000).set ("steps", 2).set ("direction", way);
        y = press (u, tones (96000, { { 440, 0.2 } }), silence (3)).l;
        near (std::string (way ? "Reverse, " : "") + "End Pitch " + std::to_string ((int) step) + ": Hz", line (y, 48000 + 2000, 44000, want, 60), want, want * (std::exp2 (5.0 / 1200) - 1));
    }
    u.defaults().set ("ramp", 1).set ("pitch", 12).set ("first", 500).set ("last", 500).set ("steps", 2);
    // A burst of 60 ms in the middle of the piece stays in the middle of the step.
    const auto sung = burst (48000, fs, 600, 0.3, 48000 - 13440, 2880, 480);
    y = press (u, sung, silence (1.5)).l;
    near ("End Pitch 12: a burst in the middle of the piece stays there, ms", centre (y, 24000, 24000) / 48 - 500, 250, 26);

    // Tone of the last step.
    for (int k : { 0, 1 })
    {
        u.defaults().set ("first", 1000).set ("last", 1000).set ("steps", 2).set (k == 0 ? "lp" : "hp", 1000);
        y = press (u, tones (96000, { { 1000, 0.2 } }), silence (2.5)).l;
        near (std::string (k == 0 ? "End Low-Pass" : "End High-Pass") + " 1 kHz: that frequency in the first step, dB", level (y, 4800, 36000, fs, 1000) - db (0.2), 0, 0.1);
        near ("  in the last step, dB", level (y, 57600, 36000, fs, 1000) - db (0.2), -3.01, 0.15);
    }
    // Joints do not click: the largest bend of the output against that of the tone.
    const auto bend = [] (const Signal& s, int from) { double m = 0; for (size_t i = (size_t) from; i < s.size(); ++i) m = std::max (m, std::abs ((double) s[i] - 2.0 * s[i - 1] + s[i - 2])); return m; };
    u.defaults().set ("first", 333).set ("last", 41).set ("steps", 7);
    const auto in = tones (96000, { { 311, 0.2 } });
    y = press (u, in, tones (144000, { { 311, 0.2 } }, 96000)).l;
    between ("joints of a 311 Hz tone: largest bend against the tone's own", bend (y, 2400) / bend (in, 2), 0, 2.5);

    u.defaults().settle();
    const auto x = noise (48000, 0.3, 8);
    yes ("off: the output is the input", u.run (x).l == x);
    const char* names[] { "Mute All", "Dry Kill", "Normal" };
    for (int op = 0; op < 3; ++op)
    {
        u.defaults().set ("operation", op);
        y = press (u, tones (48000, { { 220, 0.2 } }), tones (48000, { { 700, 0.1 } })).l;
        // What the live sound adds to a run without it.
        auto live = y; const auto alone = press (u, tones (48000, { { 220, 0.2 } }), silence (1)).l; for (size_t i = 0; i < live.size(); ++i) live[i] -= alone[i];
        between (std::string (names[op]) + ": live sound, dB", level (live, 28800, 19200, fs, 700) - db (0.1), op == 2 ? -0.1 : -400, op == 2 ? 0.1 : -100); // behind the first joint, which fades into it
        between ("  caught sound, dBFS", db (rms (y, 9600, 36000)), op == 0 ? -400 : -30, op == 0 ? -100 : 0);
    }
    u.set ("hold", 0); y = u.run (x).l;
    double off = 0; for (size_t i = 720; i < y.size(); ++i) off = std::max (off, (double) std::abs (y[i] - x[i]));
    between ("let go: 15 ms later the input alone, largest error", off, 0, 1e-6);
    // Pressed in silence it waits for a sound as long as the first step.
    u.defaults().set ("first", 500).set ("last", 500);
    auto later = silence (3); later[24000] = 0.5f; later[24000 + 9600] = 0.25f;
    at = clicks (press (u, silence (1), later).l);
    const double waited[] { 500, 700, 1000, 1200, 1500, 1700 };
    for (size_t k = 0; k < 6; ++k) near ("switch on before the sound: click " + std::to_string (k + 1) + ", ms", at[k], waited[k], 1);
    // Notes on both dials.
    u.defaults().tempo (150).set ("note_first", 10).set ("note_last", 4).set ("steps", 2);
    at = steps (390); // the piece is 400 ms, the last step 100
    near ("First Step 1/4 at 150 bpm: second step after, ms", at[1] - at[0], 400, 0.1);
    near ("Last Step 1/16: third after, ms", at[2] - at[1], 100, 0.1);
}

void caught()
{
    std::printf ("--- delay.catch\n");
    Unit u ("delay.catch");
    const auto before = noise (48000, 0.3, 31), after = noise ((int) (30 * fs), 0.3, 32);
    auto y = press (u, before, after).l;
    // Autocorrelation around the period, between samples by a parabola.
    const auto corr = [&] (int lag) { double s = 0; for (int i = 48000; i < 48000 + 96000; ++i) s += (double) y[(size_t) i] * y[(size_t) (i + lag)]; return s; };
    int best = 0; double top = -1e9; for (int lag = 4000; lag < 14000; ++lag) if (lag % 7 == 0 || std::abs (lag - 12000) < 50) if (const double c = corr (lag); c > top) { top = c; best = lag; }
    const double a = corr (best - 1), c = corr (best + 1);
    near ("250 ms: autocorrelation peak, ms", (best + 0.5 * (a - c) / (a - 2 * top + c)) * 1000 / fs, 250, 0.05);
    double off = 0; for (int i = 0; i < 12000; ++i) off = std::max (off, (double) std::abs (y[(size_t) (24000 + i)] - y[(size_t) (24000 + 98 * 12000 + i)]));
    between ("turn 2 against turn 100: largest difference, dBFS", db (off), -400, -90);
    off = 0; for (int i = 144; i < 12000; ++i) off = std::max (off, (double) std::abs (y[(size_t) (12000 + i)] - after[(size_t) i]));
    between ("the loop is what came after the switch, largest error behind the seam", off, 0, 0);
    off = 0; for (int i = 0; i < 12000; ++i) off = std::max (off, (double) std::abs (y[(size_t) i] - after[(size_t) i]));
    between ("while it records, the input passes, largest error", off, 0, 0);
    off = 0; for (int i = 0; i < 144; ++i) off = std::max (off, (double) std::abs (y[(size_t) (12000 + i)] - (std::pow (std::cos (kPi / 2 * (i + 0.5) / 144), 2) * after[(size_t) (12000 + i)] + std::pow (std::sin (kPi / 2 * (i + 0.5) / 144), 2) * after[(size_t) i])));
    between ("the seam is a 3 ms cross-fade, largest error", off, 0, 1e-6);

    for (const auto& [note, bpm, want] : std::vector<std::tuple<int, double, double>> { { 1, 120, 62.5 }, { 10, 150, 400 }, { 16, 120, 2000 } })
    {
        u.defaults().tempo (bpm).set ("note", note);
        auto click = pulse ((int) (7 * fs), 0.5, 1200);
        const auto at = clicks (press (u, silence (1), click).l);
        near ("note " + std::to_string (note) + " at " + std::to_string ((int) bpm) + " bpm: one turn, ms", at[2] - at[1], want, 0.05);
    }
    u.tempo (120).defaults();
    auto at = clicks (press (u, pulse (48000, 0.5, 48000 - 480), pulse (48000, 0.5, 4800)).l);
    near ("a click 100 ms after the switch is in the loop, ms", at[1], 350, 0.05);
    yes ("one before the switch is not: four clicks in a second", at.size() == 4);

    // Shorter: cut at once. Longer than what was caught: only the next press.
    const Signal gap = silence (1);
    u.set ("hold", 0).settle(); u.run (gap); u.set ("hold", 1);
    u.run (pulse (48000, 0.5, 480));
    u.set ("time", 100); at = clicks (u.quiet (48000).l);
    near ("cut to 100 ms: turns of, ms", at[2] - at[1], 100, 0.05);
    u.set ("time", 200); at = clicks (u.quiet (48000).l);
    near ("back to 200 ms, which was caught: turns of, ms", at[2] - at[1], 200, 0.05);
    u.set ("time", 600); at = clicks (u.quiet (48000).l);
    near ("600 ms were not caught: still, ms", at[2] - at[1], 200, 0.05);
    u.set ("hold", 0); u.run (gap); u.set ("hold", 1); at = clicks (u.run (pulse (96000, 0.5, 480)).l);
    near ("the next press takes 600 ms, ms", at[2] - at[1], 600, 0.05);

    // A tone that does not fit the loop: seam and cuts without a click.
    const auto bend = [] (const Signal& s, int from, int to) { double m = 0; for (int i = from; i < to; ++i) m = std::max (m, std::abs ((double) s[(size_t) i] - 2.0 * s[(size_t) i - 1] + s[(size_t) i - 2])); return m; };
    u.defaults().set ("time", 77).set ("hold", 0).settle();
    const auto in = tones (96000, { { 311, 0.2 } });
    u.set ("hold", 1); y = u.run (in).l;
    u.set ("time", 41); const auto cut = u.quiet (24000).l;
    y.insert (y.end(), cut.begin(), cut.end());
    between ("311 Hz in a loop of 77, then 41 ms: largest bend against the tone's own", bend (y, 10, (int) y.size()) / bend (in, 2, 96000), 0, 2.5);

    const char* names[] { "Mute All", "Dry Kill", "Normal" };
    for (int op = 0; op < 3; ++op)
    {
        u.defaults().set ("operation", op);
        Signal then = tones (96000, { { 220, 0.2 } }); // caught
        const auto live = tones (96000 - 12200, { { 700, 0.1 } }); // after the 250 ms
        std::copy (live.begin(), live.end(), then.begin() + 12000 + 200);
        for (size_t i = 12000; i < 12200; ++i) then[i] = 0;
        y = press (u, silence (1), then).l;
        // What the live sound adds to a run without it.
        auto heard = y; std::fill (then.begin() + 12200, then.end(), 0.0f);
        const auto alone = press (u, silence (1), then).l; for (size_t i = 0; i < heard.size(); ++i) heard[i] -= alone[i];
        between (std::string (names[op]) + ": live sound during the loop, dB", level (heard, 24000, 60000, fs, 700) - db (0.1), op == 2 ? -0.1 : -400, op == 2 ? 0.1 : -100);
        between ("  the loop, dB", level (y, 24000, 60000, fs, 220) - db (0.2), op == 0 ? -400 : -1, op == 0 ? -100 : 1);
    }
    u.defaults(); press (u, before, after);
    u.set ("hold", 0);
    const auto x = noise (48000, 0.3, 8); y = u.run (x).l;
    off = 0; for (size_t i = 241; i < y.size(); ++i) off = std::max (off, (double) std::abs (y[i] - x[i]));
    between ("let go: after 5 ms the input alone, largest error", off, 0, 1e-6);
}
} // namespace

int main()
{
    tiles(); caught();
    common ("delay.tiles", { .loud = 17.0 });
    common ("delay.catch", { .loud = 17.0 });
    return finish();
}
