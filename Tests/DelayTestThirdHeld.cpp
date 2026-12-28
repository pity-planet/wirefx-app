// The held chord, delay.held, against the specification.
#include "DelayTestThirdTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;
void held()
{
    std::printf ("--- delay.held\n");
    Unit u ("delay.held");
    const auto still = [] (Unit& v) -> Unit& { return v.set ("moddepth", 0).set ("attack", 5).set ("effect", 0).set ("operation", 1); };
    const auto levels = [&] (const Signal& y, double from, double to, double wide = 0.1)
    {
        double lo = 1e9, hi = 0;
        for (double t = from; t + wide < to; t += wide) { const double v = rms (y, (int) (t * fs), (int) (wide * fs)); lo = std::min (lo, v); hi = std::max (hi, v); }
        return std::pair (db (lo), db (hi));
    };
    still (u);
    const auto a220 = tones (48000, { { 220, 0.2 } });
    auto y = press (u, a220, silence (60)).l;
    auto [lo, hi] = levels (y, 0.2, 60);
    const double in = db (0.2 / std::sqrt (2.0));
    between ("220 Hz for 60 s: quietest tenth of a second against the tone, dB", lo - in, -1.5, 1.5); between ("loudest, dB", hi - in, -1.5, 1.5);
    for (double t : { 1.0, 20.0, 50.0 }) near ("pitch after " + std::to_string ((int) t) + " s, cents", cents (line (y, (int) (t * fs), 96000, 220, 80), 220), 0, 3);
    u.defaults().set ("attack", 5).set ("operation", 1).set ("effect", 0);
    y = press (u, a220, silence (30)).l; std::tie (lo, hi) = levels (y, 0.2, 30);
    between ("the same with modulation and chance at their defaults, dB", lo - in, -2, 2); between ("loudest, dB", hi - in, -2, 2);

    // Attack: a straight line. Decay: -60 dB.
    still (u.defaults()).set ("attack", 250).set ("randdepth", 0);
    y = press (u, a220, silence (1)).l;
    const auto envelope = [&] (const Signal& s, double ms) { return rms (s, (int) (ms * 48) - 109, 218); }; // one period of 220 Hz
    const double full = rms (y, 24000, 21800);
    double when = 0; for (double ms = 10; ms < 400; ms += 1) if (envelope (y, ms) < full * std::sqrt (0.5)) when = ms;
    near ("Attack 250 ms: 3 dB below the end after, ms", when, 0.7071 * 250, 17.7);
    near ("half way at half of the time, dB", db (envelope (y, 125) / full), db (0.5), 0.4);
    u.set ("decay", 900); u.set ("hold", 0);
    y = u.quiet ((int) (3 * fs)).l;
    double end = 0; for (double ms = 100; ms < 2500; ms += 1) if (envelope (y, ms) > full * 0.001) end = ms;
    near ("Decay 900 ms: 60 dB below after, ms", end, 900, 90);
    between ("and silent in the end", peak (y, (int) (2 * fs)), 0, 0);

    for (const auto& [step, want] : std::vector<std::pair<double, double>> { { 7, 329.628 }, { -12, 110 }, { 12, 440 }, { 24, 880 }, { -24, 55 } })
    {
        still (u.defaults()).set ("interval", step).set ("randdepth", 25);
        y = press (u, a220, silence (4)).l;
        near ("Interval " + std::to_string ((int) step) + ": Hz", line (y, 48000, 120000, want, 80), want, want * (std::exp2 (5.0 / 1200) - 1));
        std::tie (lo, hi) = levels (y, 0.2, 4);
        between ("  quietest against the tone, dB", lo - in, -2, 2);
    }

    // Chords: every note keeps its share.
    const std::vector<std::vector<std::pair<double, double>>> chords { { { 130.81, 0.1 }, { 164.81, 0.07 }, { 196.0, 0.1 } }, { { 220, 0.1 }, { 277.18, 0.1 }, { 329.63, 0.05 } }, { { 82.41, 0.08 }, { 123.47, 0.08 }, { 164.81, 0.06 }, { 207.65, 0.06 }, { 246.94, 0.05 }, { 329.63, 0.05 } } };
    for (const auto& chord : chords)
    {
        still (u.defaults()).set ("autoeq", 0);
        y = press (u, tones (48000, chord), silence (12)).l;
        double worst = 0;
        std::string text;
        for (const auto& [hz, amp] : chord)
        {
            double power = 0; for (int k = 0; k < 10; ++k) power += std::pow (std::abs (tone (y, 24000 + 48000 * k, 48000, fs, hz)), 2) / 10;
            const double off = 10 * std::log10 (power) - db (amp);
            text += " " + std::to_string (off).substr (0, 5); worst = std::max (worst, std::abs (off));
        }
        std::tie (lo, hi) = levels (y, 0.5, 12, 0.25);
        std::printf ("      notes against the input, dB:%s; level moves by %.1f dB\n", text.c_str(), hi - lo);
        between ("chord of " + std::to_string (chord.size()) + ": largest change of a note, dB", worst, 0, 3);
    }
    // Auto EQ: a string that sticks out comes back in line.
    double apart[2];
    for (int k : { 0, 1 })
    {
        still (u.defaults()).set ("autoeq", 100 * k);
        y = press (u, tones (48000, { { 110, 0.2 }, { 554.37, 0.05 } }), silence (6)).l;
        double p[2] {}; for (int i = 0; i < 5; ++i) { p[0] += std::pow (std::abs (tone (y, 24000 + 48000 * i, 48000, fs, 110)), 2); p[1] += std::pow (std::abs (tone (y, 24000 + 48000 * i, 48000, fs, 554.37)), 2); }
        apart[k] = 10 * std::log10 (p[0] / p[1]);
    }
    near ("Auto EQ 0: 110 Hz above 554 Hz by, dB", apart[0], db (4), 1.5);
    near ("Auto EQ 100 takes 60 % of that: only by, dB", apart[1], 0.4 * db (4), 0.5);

    // The pick is not held, and a note that dies away is held where it is.
    auto picked = tones (48000, { { 220, 0.1 } });
    for (int i = 0; i < 20; ++i) picked[(size_t) (48000 - 14400 + i)] += i & 1 ? 0.7f : -0.7f; // 300 ms before the switch
    still (u.defaults());
    y = press (u, picked, silence (5)).l;
    between ("a click 300 ms before the switch: largest sample afterwards against the tone", peak (y, 4800) / 0.1, 0.8, 1.4);
    const auto string = pluck (28800, fs, 196, 0.4);
    y = press (u, string, silence (20)).l; std::tie (lo, hi) = levels (y, 0.3, 20);
    between ("plucked string held for 20 s: level moves by, dB", hi - lo, 0, 1.5);
    between ("between its level 400 ms before the switch and that at the switch, dBFS", 0.5 * (lo + hi), db (rms (string, 28800 - 1920, 1920)), db (rms (string, 28800 - 19200, 1920)));
    // Random Depth moves it, 0 leaves it alone.
    still (u.defaults()).set ("randdepth", 100); y = press (u, string, silence (20)).l; const auto wide = levels (y, 0.3, 20);
    still (u.defaults()).set ("randdepth", 0); y = press (u, string, silence (20)).l; const auto calm = levels (y, 0.3, 20);
    std::printf ("      level moves by %.2f dB at Random Depth 100, by %.2f dB at 0\n", wide.second - wide.first, calm.second - calm.first);
    between ("Random Depth 100 moves more than 0 by, dB", (wide.second - wide.first) - (calm.second - calm.first), 0.2, 12);
    // Slow modulation: half a semitone to either side.
    still (u.defaults()).set ("moddepth", 100).set ("modrate", 0.5).set ("randdepth", 0);
    y = press (u, tones (48000, { { 500, 0.2 } }), silence (6)).l;
    double top = 0, low = 1e9; for (double f : track (y, (int) fs, (int) (4.5 * fs), fs, 500, 2400)) { top = std::max (top, f); low = std::min (low, f); }
    near ("Mod Depth 100: highest pitch, cents", cents (top, 500), 50, 6); near ("lowest, cents", cents (low, 500), -50, 6);

    // Operation, and the next press takes the next sound.
    const auto live = tones (96000, { { 700, 0.1 } });
    const char* names[] { "Mute All", "Dry Kill", "Normal" };
    for (int op = 0; op < 3; ++op)
    {
        still (u.defaults()).set ("operation", op);
        y = press (u, a220, live).l;
        between (std::string (names[op]) + ": live sound while holding, dB", level (y, 24000, 48000, fs, 700) - db (0.1), op == 2 ? -0.1 : -400, op == 2 ? 0.1 : -60);
        between ("  held sound, dB", level (y, 24000, 48000, fs, 220) - db (0.2), op == 0 ? -400 : -1.5, op == 0 ? -60 : 1.5);
    }
    u.set ("decay", 50).set ("hold", 0); y = u.run (live).l;
    double off = 0; for (size_t i = 24000; i < y.size(); ++i) off = std::max (off, (double) std::abs (y[i] - live[i]));
    between ("off: the input passes untouched, largest error", off, 0, 1e-6);
    u.set ("hold", 1); y = u.run (silence (1)).l;
    near ("pressed again it holds the new sound, Hz", line (y, 9600, 24000, 700, 80), 700, 2);
    y = press (still (u.defaults()), silence (1), silence (1)).l;
    between ("nothing to hold: silent", peak (y), 0, 0);
    // Pressed in silence it waits: here for 440 Hz that begin half a second later.
    auto later = silence (2.5); const auto tone440 = tones (28800, { { 440, 0.2 } }); std::copy (tone440.begin(), tone440.end(), later.begin() + 24000);
    y = press (still (u.defaults()), silence (1), later).l;
    near ("switch on before the sound: held afterwards, dB", level (y, 72000, 36000, fs, 440) - db (0.2), 0, 1.5);
    // Speed jumps while grains are under way: from two octaves down to two up and back.
    still (u.defaults()).set ("interval", -24); press (u, a220, silence (1));
    double loudest = 0;
    for (int k = 0; k < 20; ++k) { u.set ("interval", k & 1 ? -24 : 24); loudest = std::max (loudest, peak (u.quiet (3000 + 700 * k).l)); }
    between ("Interval thrown between -24 and 24: largest sample against the tone", loudest / 0.2, 0.8, 1.6);
    for (double rate : { 44100.0, 96000.0 })
    {
        Unit v ("delay.held", rate); still (v).set ("interval", 7);
        v.settle(); v.run (sine ((int) rate, rate, 220, 0.2)); v.set ("hold", 1);
        const auto z = v.quiet ((int) (3 * rate)).l;
        near ("Interval 7 at " + std::to_string ((int) rate) + " Hz, Hz", pitch (z, (int) rate, (int) (1.5 * rate), rate, 329.6), 329.628, 1);
    }
}

// Load while it holds a chord of six strings, which is not what the common check plays.
void load()
{
    Unit u ("delay.held");
    Signal chord = tones (48000, { { 82.41, 0.08 }, { 123.47, 0.08 }, { 164.81, 0.06 }, { 207.65, 0.06 }, { 246.94, 0.05 }, { 329.63, 0.05 }, { 659.26, 0.02 }, { 987.8, 0.02 }, { 1318.5, 0.01 } });
    std::vector<double> best (90, 1e9);
    for (int pass = 0; pass < 10; ++pass)
    {
        Signal a = chord, b = chord;
        press (u, chord, silence (0.2)); // behind the moment of the switch
        for (int i = 0; i < 90; ++i)
        {
            const auto t0 = std::chrono::steady_clock::now();
            u.run (a.data() + 512 * i, b.data() + 512 * i, 512);
            best[(size_t) i] = std::min (best[(size_t) i], std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
        }
    }
    double sum = 0; for (double t : best) sum += t;
    between ("CPU share of one core while a chord is held, %", 100 * sum / (90 * 512 / fs), 0, 2);
}
} // namespace

int main()
{
    held(); load();
    common ("delay.held", { .loud = 20.0 });
    return finish();
}
