// The digital blocks without a converter model: delay.clear, driftduck, ripple,
// chorale, tilt and felt, against the numbers of the specification.
#include "DelayTestTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;
Unit& bare (Unit& u) // one repeat, wet only, nothing moving
{
    return u.maybe ("mix", 100).maybe ("feedback", 0).maybe ("moddepth", 0).maybe ("duckpre", 0).maybe ("duckpost", 0);
}

void times()
{
    std::printf ("--- delay times\n");
    struct T { const char* id; double ms, tolerance; };
    for (const T& t : { T { "delay.clear", 400, 0.05 }, T { "delay.driftduck", 400, 0.05 }, T { "delay.ripple", 590, 0.05 }, T { "delay.chorale", 430, 7.5 }, T { "delay.tilt", 450, 0.05 }, T { "delay.felt", 400, 0.2 } })
    {
        // The filters of the ripple line are part of its sound, not of its time.
        const auto plain = [&] (Unit& u) { bare (u).set ("time", t.ms); if (std::string (t.id) == "delay.ripple") u.set ("highcut", 20000).set ("lowcut", 20); };
        for (double rate : { 44100.0, 48000.0, 96000.0 }) near (std::string (t.id) + ": energy centre of the repeat at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs (t.id, t.ms, 120, plain, rate), t.ms, t.tolerance);
        const auto synced = [&] (Unit& u) { plain (u); u.set ("note", 10); };
        // The chorus voice lies behind the direct repeat, so only the direct half is timed there.
        if (std::string (t.id) == "delay.chorale")
        {
            Unit u (t.id); u.tempo (150); synced (u); u.settle();
            const auto h = u.run (pulse (24000, 0.25)).l;
            near ("delay.chorale: 1/4 at 150 bpm, first arrival, ms", (double) (std::find_if (h.begin(), h.end(), [] (float x) { return std::abs (x) > 0.01f; }) - h.begin()) * 1000 / fs, 400, 0.1);
        }
        else near (std::string (t.id) + ": 1/4 at 150 bpm, ms", firstRepeatMs (t.id, 400, 150, synced), 400, 0.1 + (std::string (t.id) == "delay.felt" ? 0.1 : 0.0));
    }
    // Octave rule: 1/1 at 60 bpm is 4 s, halved to 2 s for a control that ends at 2 s.
    near ("delay.clear: 1/1 at 60 bpm is moved down an octave, ms", firstRepeatMs ("delay.clear", 2000, 60, [] (Unit& u) { bare (u).set ("note", 16); }), 2000, 0.05);
}

void clear()
{
    std::printf ("--- delay.clear\n");
    Unit u ("delay.clear");
    bare (u).set ("time", 100).settle();
    auto h = u.run (pulse (9600, 0.5)).l;
    double worst = 0.0;
    for (double f : { 20.0, 100.0, 1000.0, 5000.0, 12000.0, 18000.0 }) worst = std::max (worst, std::abs (response (h, 4000, 4000, fs, f) - db (0.5)));
    between ("wet response, 20 Hz to 18 kHz, dB from flat", worst, 0, 0.1);

    u.set ("feedback", 50).settle();
    const auto b = u.run (burst (48000, fs, 1000, 0.2, 0, 3000, 200)).l;
    for (int k = 1; k < 4; ++k) near ("repeat " + std::to_string (k + 1) + " against repeat " + std::to_string (k) + ", dB", level (b, 4800 * (k + 1), 3000, fs, 1000) - level (b, 4800 * k, 3000, fs, 1000), 20 * std::log10 (0.5), 0.3);

    // 500 ms and 50 %: -60 dB after T ln (0.001) / ln (0.5) = 4.98 s, read from the slope.
    u.set ("time", 500).settle();
    const auto d = u.run (burst ((int) (4 * fs), fs, 1000, 0.2, 0, 3000, 200)).l;
    const double slope = (level (d, 24000 * 7, 3000, fs, 1000) - level (d, 24000, 3000, fs, 1000)) / 3.0;
    near ("time to fall by 60 dB, s", -60 / slope, 0.5 * std::log (0.001) / std::log (0.5), 0.02 * 4.98);
    near ("tailSeconds() agrees (one delay longer)", u.fx().tailSeconds(), 0.5 * std::log (0.001) / std::log (0.5) + 0.5, 0.05);

    // No pitch bend when the time moves.
    u.set ("feedback", 0).set ("time", 400).settle();
    auto x = sine ((int) (3 * fs), fs, 1000, 0.25);
    Signal l = x, r = x;
    u.run (l.data(), r.data(), (int) fs);
    u.set ("time", 600);
    u.run (l.data() + (int) fs, r.data() + (int) fs, (int) (2 * fs));
    double other = -200;
    for (double f = 1010; f <= 2000; f += 9.7) other = std::max (other, level (l, (int) (1.05 * fs), 24000, fs, f) - level (l, (int) (1.05 * fs), 24000, fs, 1000));
    between ("400 to 600 ms under a tone: anything from 1010 to 2000 Hz after the fade, dB", other, -300, -50);
    // 40 ms long: the output is the old delay before and the new one after.
    double before = 0, after = 0;
    for (int i = 0; i < 48; ++i)
    {
        before = std::max (before, (double) std::abs (l[(size_t) ((int) fs - 100 + i)] - x[(size_t) ((int) fs - 100 + i - 19200)]));
        const int at = (int) (fs * 1.041) + i;
        after = std::max (after, (double) std::abs (l[(size_t) at] - x[(size_t) (at - 28800)]));
    }
    between ("before the turn the old delay, 41 ms after it the new one, largest error", std::max (before, after), 0, 1.0e-6);

    // Holds for a minute.
    u.set ("feedback", 100).set ("time", 400).settle();
    const auto start = u.run (burst ((int) fs, fs, 1000, 0.5, 0, 9600, 400)).l;
    Pair last;
    for (int s = 0; s < 59; ++s) last = u.quiet ((int) fs);
    near ("60 s at 100 % feedback: level against the start, dB", db (rms (last.l, 0, 19200) / rms (start, 19200, 19200)), 0, 0.01);
    // Both shelves lifted at full feedback: held, not growing.
    u.set ("bass", 12).set ("treble", 12).settle();
    double early = 0, late = 0;
    for (int s = 0; s < 20; ++s) { const auto o = u.run (s == 0 ? noise ((int) fs, 0.1, 3) : Signal ((size_t) fs)); (s < 3 ? early : late) = std::max (s < 3 ? early : late, peak (o.l)); }
    between ("bass and treble +12 dB at 100 % feedback: later peak against early peak", late / early, 0, 1.0001);

    // Shelf corners: half of the lift at 200 Hz and 3 kHz, all of it at the ends.
    u.defaults(); bare (u).set ("time", 100).set ("bass", 12).settle();
    h = u.run (pulse (14400, 0.1)).l;
    near ("bass +12 dB at 200 Hz, dB", response (h, 4700, 9600, fs, 200) - db (0.1), 6, 0.3);
    near ("bass +12 dB at 25 Hz, dB", response (h, 4700, 9600, fs, 25) - db (0.1), 12, 0.3);
    u.set ("bass", 0).set ("treble", -12).settle();
    h = u.run (pulse (14400, 0.1)).l;
    near ("treble -12 dB at 3 kHz, dB", response (h, 4700, 9600, fs, 3000) - db (0.1), -6, 0.3);
    u.set ("treble", 0).set ("scale", 50).settle();
    const auto two = u.run (pulse (14400, 0.1));
    near ("Time Scale 50 %: right repeat, ms", centre (two.r, 0, 14400) / 48, 50, 0.05);
    near ("Time Scale 50 %: left repeat, ms", centre (two.l, 0, 14400) / 48, 100, 0.05);
}

void driftduck()
{
    std::printf ("--- delay.driftduck\n");
    Unit u ("delay.driftduck");
    bare (u).set ("time", 400).set ("mode", 3).set ("tap", 50).settle();
    auto o = u.run (pulse (24000, 0.25));
    near ("Pan: right repeat, ms", centre (o.r, 100, 23000) / 48, 200, 0.1);
    near ("Pan: left repeat, ms", centre (o.l, 100, 23000) / 48, 400, 0.1);

    u.defaults().set ("mode", 1).set ("mix", 50).set ("moddepth", 0).settle();
    const auto s = sine (48000, fs, 440, 0.25);
    o = u.run (s, s);
    double dry = 0, wet = 0;
    for (int i = 0; i < 48000; ++i) { dry = std::max (dry, (double) std::abs (o.l[(size_t) i] - s[(size_t) i])); if (i < 19000) wet = std::max (wet, (double) std::abs (o.r[(size_t) i])); }
    between ("Direct / Effect: anything but dry sound on the left, dBFS", db (dry), -400, -90);
    between ("Direct / Effect: dry sound on the right, dBFS", db (wet), -400, -90);
    between ("Direct / Effect: repeats on the right, dBFS", level (o.r, 24000, 12000, fs, 440), -14, -10);

    // Ducking behind the line: repeats of an earlier note under a new one.
    const auto rms5 = [] (const Signal& x, int at) { return rms (x, at, 240); };
    Unit v ("delay.driftduck");
    bare (v).set ("time", 1000).set ("ducksens", 50).set ("mode", 1);
    auto in = burst ((int) (2.6 * fs), fs, 1000, 0.25, 0, (int) (1.5 * fs), 100); // on the left dry, on the right the echo
    v.settle(); const auto open = v.run (in);
    v.set ("duckpost", 100).settle(); const auto ducked = v.run (in);
    near ("Duck Post 100: repeats 30 ms after they meet the input, dB", db (rms5 (ducked.r, (int) (1.0 * fs) + 1440) / rms5 (open.r, (int) (1.0 * fs) + 1440)), -40, 3);
    near ("Duck Post 100: 400 ms after the input stopped, dB", db (rms5 (ducked.r, (int) (1.9 * fs)) / rms5 (open.r, (int) (1.9 * fs))), 0, 3);
    between ("Duck Post 100: 30 ms after the input stopped it is still down, dB", db (rms5 (ducked.r, (int) (1.53 * fs)) / rms5 (open.r, (int) (1.53 * fs))), -41, -20);

    // Ducking in front: the loud note leaves nothing, a soft one behind it repeats.
    v.set ("duckpost", 0).set ("duckpre", 100).settle();
    in = burst ((int) (3 * fs), fs, 1000, 0.25, 0, (int) (0.4 * fs), 40);
    const auto soft = burst ((int) (3 * fs), fs, 1000, 0.01, (int) (1.2 * fs), (int) (0.4 * fs), 40); // below the threshold
    for (size_t i = 0; i < in.size(); ++i) in[i] += soft[i];
    const auto pre = v.run (in);
    between ("Duck Pre 100: repeat of the loud note against the note, peak dB", db (peak (pre.r, (int) (0.99 * fs), (int) (0.45 * fs)) / 0.25), -200, -39.5);
    near ("Duck Pre 100: repeat of the soft note, dB against the note", db (rms (pre.r, (int) (2.3 * fs), 4800) / rms (soft, (int) (1.3 * fs), 4800)), 0, 0.5);

    // 4 ms of sweep at 1 Hz bend the pitch by 2 pi x 0.004 = 2.5 %, 43 cents.
    Unit m ("delay.driftduck");
    bare (m).set ("time", 100).set ("modrate", 1).set ("moddepth", 100).set ("highcut", 20000).settle();
    const auto t = m.run (sine ((int) (3 * fs), fs, 1000, 0.25)).l;
    const auto hz = track (t, (int) fs, (int) (2 * fs), fs, 1000, 960);
    near ("Mod Depth 100 at 1 Hz: highest pitch, cents", cents (*std::max_element (hz.begin(), hz.end()), 1000), 1200 * std::log2 (1 + 2 * kPi * 0.004), 4.3);
    near ("Mod Depth 100 at 1 Hz: lowest pitch, cents", cents (*std::min_element (hz.begin(), hz.end()), 1000), 1200 * std::log2 (1 - 2 * kPi * 0.004), 4.3);

    u.defaults(); bare (u).set ("time", 100).set ("feedback", 50).set ("highcut", 20000).settle();
    const auto b = u.run (burst (24000, fs, 1000, 0.2, 0, 3000, 200)).l;
    near ("repeat 2 against repeat 1, dB", level (b, 9600, 3000, fs, 1000) - level (b, 4800, 3000, fs, 1000), 20 * std::log10 (0.5), 0.3);
    // Stereo keeps the sides apart, Mono does not.
    u.set ("mode", 2).settle();
    o = u.run (pulse (24000, 0.25), Signal (24000));
    between ("Stereo: left pulse on the right side", peak (o.r), 0, 0);
    u.set ("mode", 0).settle();
    o = u.run (pulse (24000, 0.25), Signal (24000));
    yes ("Mono: both sides carry the same repeats", o.l[4800] == o.r[4800] && std::abs (o.l[4800] - 0.125f) < 1.0e-4f);
}

void ripple()
{
    std::printf ("--- delay.ripple\n");
    Unit u ("delay.ripple");
    u.set ("mix", 100).set ("moddepth", 0).set ("feedback", 100).settle();
    const auto h = u.run (pulse ((int) (1.8 * fs), 0.1)).l;
    const int t = 28320; // 590 ms
    // Butterworth of second order, once and twice.
    for (double f : { 91.0, 3981.0 })
    {
        near ("first repeat at " + std::to_string ((int) f) + " Hz, dB", response (h, t - 50, 14000, fs, f) - db (0.1), -3.01, 0.4);
        near ("second repeat at " + std::to_string ((int) f) + " Hz, dB", response (h, 2 * t - 50, 14000, fs, f) - db (0.1), -6.02, 0.5);
    }
    near ("first repeat at 1 kHz, dB", response (h, t - 50, 14000, fs, 1000) - db (0.1), 0, 0.1);

    // Sweeps of successive passes add as vectors, turned by 360 x rate x time each.
    u.set ("moddepth", 33).set ("feedback", 100).set ("highcut", 20000).set ("lowcut", 20);
    const auto swings = [&] (double rate, double (&out)[3])
    {
        u.set ("modrate", rate).settle();
        // Repeat k of a steady tone cannot be heard alone: feed one delay's worth and listen to it going round.
        // Each pass covers less than a turn, so the deviation is found by fitting a sine to the pitch over all starts.
        double top[3] {}, low[3] { 1.0e9, 1.0e9, 1.0e9 };
        for (int start = 0; start < 8; ++start)
        {
            u.settle();
            const int lead = (int) (start * fs / rate / 8);
            const auto x = burst (lead + 4 * t, fs, 1000, 0.25, lead, t - 480, 480);
            const auto y = u.run (x).l;
            for (int k = 0; k < 3; ++k)
            {
                const auto hz = track (y, lead + (k + 1) * t + 1200, t - 480 - 2400, fs, 1000, 960);
                top[k] = std::max (top[k], *std::max_element (hz.begin(), hz.end())); low[k] = std::min (low[k], *std::min_element (hz.begin(), hz.end()));
            }
        }
        for (int k = 0; k < 3; ++k) out[k] = 0.5 * (top[k] - low[k]);
    };
    double in[3], against[3];
    swings (1.0 / 0.59, in);
    near ("one turn per delay: swing of repeat 2 against repeat 1", in[1] / in[0], 2, 0.16);
    near ("one turn per delay: swing of repeat 3 against repeat 1", in[2] / in[0], 3, 0.24);
    near ("swing of repeat 1: 2 pi x 1.695 Hz x 1.98 ms of 1 kHz, Hz", in[0], 2 * kPi / 0.59 * 0.00198 * 1000, 0.8);
    swings (0.794, against);
    const double step = 2 * kPi * 0.794 * 0.59;
    near ("0.794 Hz: swing of repeat 2 against repeat 1", against[1] / against[0], std::abs (1.0 + std::polar (1.0, step)), 0.1);
    near ("0.794 Hz: swing of repeat 3 against repeat 1", against[2] / against[0], std::abs (1.0 + std::polar (1.0, step) + std::polar (1.0, 2 * step)), 0.1);
}

void chorale()
{
    std::printf ("--- delay.chorale\n");
    Unit u ("delay.chorale");
    u.set ("mix", 0).settle();
    const auto x = noise (48000, 0.3, 5);
    const auto o = u.run (x);
    yes ("Repeats, mix 0: output equals input", o.l == x && o.r == x);

    // Vibrato: every repeat swings by the same 2 pi f x 3 ms.
    u.defaults().set ("mix", 100).set ("feedback", 100).set ("mode", 1).set ("moddepth", 100).set ("modrate", 4).set ("time", 1000).settle();
    const auto y = u.run (burst ((int) (5 * fs), fs, 1000, 0.25, 0, (int) (0.95 * fs), 480)).l;
    double swing[5] {};
    for (int k = 1; k <= 4; ++k)
    {
        const auto hz = track (y, (int) (k * fs) + 2400, (int) (0.8 * fs), fs, 1000, 480);
        swing[k] = 0.5 * (*std::max_element (hz.begin(), hz.end()) - *std::min_element (hz.begin(), hz.end()));
    }
    near ("swing of repeat 4 against repeat 1", swing[4] / swing[1], 1, 0.1);
    near ("swing of repeat 1 at 4 Hz, Hz of 1 kHz", swing[1], 2 * kPi * 4 * 0.003 * 1000, 7.5);

    u.set ("modrate", 1).set ("feedback", 0).set ("time", 100).settle();
    const auto one = u.run (sine ((int) (3 * fs), fs, 1000, 0.25)).l;
    const auto hz = track (one, (int) fs, (int) (2 * fs), fs, 1000, 960);
    near ("1 Hz, depth 100: highest pitch, cents", cents (*std::max_element (hz.begin(), hz.end()), 1000), 1200 * std::log2 (1 + 2 * kPi * 0.003), 3.2);

    // Chorus: half direct, half 7 ms behind, on everything with Applies To = All.
    u.defaults().set ("mix", 0).set ("scope", 1).set ("moddepth", 0).settle();
    const auto h = u.run (pulse (4800, 0.5)).l;
    near ("All: direct half", h[0], 0.25, 1.0e-4);
    near ("All: voice 7 ms behind", h[336], 0.25, 1.0e-4);
}

void tilt()
{
    std::printf ("--- delay.tilt\n");
    {
        Unit u ("delay.tilt");
        bare (u).set ("time", 23000).settle();
        const auto h = u.run (pulse ((int) (23.2 * fs), 0.25)).l;
        near ("longest time: energy centre, ms", centre (h, 4800, (int) h.size() - 4800) * 1000 / fs, 23000, 0.1);
        near ("and nothing lost on the way, dB", db (peak (h, 4800) / 0.25), 0, 0.01);
    }
    Unit u ("delay.tilt");
    bare (u).set ("time", 100);
    const auto at = [&] (double f) { u.settle(); const auto h = u.run (pulse (14400, 0.05)).l; return response (h, 4700, 9000, fs, f) - db (0.05); };
    double worst = 0;
    for (double f : { 20.0, 200.0, 2000.0, 8000.0, 18000.0 }) worst = std::max (worst, std::abs (at (f)));
    between ("Tone 50, Standard, 20 Hz to 18 kHz, dB from flat", worst, 0, 0.1);
    u.set ("tone", 0);   near ("Tone 0 at 8 kHz, dB", at (8000), -11.5, 1);
    u.set ("tone", 100); near ("Tone 100 at 8 kHz, dB", at (8000), 11.5, 1);
    near ("Tone 100 at 2 kHz: half of it, dB", at (2000), 6, 0.3);
    u.set ("tone", 50).set ("mode", 1);
    near ("Analog voice at 3 kHz, dB", at (3000), -3.01, 0.3);
    near ("Analog voice at 6 kHz: fourth order, dB", at (6000), -10 * std::log10 (1 + std::pow (std::tan (kPi * 6000 / fs) / std::tan (kPi * 3000 / fs), 8)), 0.3);
    near ("Analog voice at 300 Hz, dB", at (300), 0, 0.1);
}

void felt()
{
    std::printf ("--- delay.felt\n");
    Unit u ("delay.felt");
    bare (u).set ("time", 100).settle();
    const auto small = u.run (pulse (14400, 0.01)).l;
    const auto at = [&] (double f) { return response (small, 4700, 9000, fs, f) - db (0.01); };
    // One pole at 5 kHz; the lift at 300 Hz has died away there.
    double lo = 3000, hi = 9000;
    for (int i = 0; i < 40; ++i) { const double m = std::sqrt (lo * hi); (at (m) > -3.0103 ? lo : hi) = m; }
    near ("corner of the first repeat, Hz", lo, 5000, 250);
    near ("lift at 300 Hz, dB", at (300) - at (20), 1.5, 0.15);
    // A click of -6 dBFS lies 14 dB above the threshold; 3:1 takes 9.3 dB of that.
    u.settle();
    const auto big = u.run (pulse (14400, 0.5)).l;
    const double less = db (peak (small, 4700, 4000) / 0.01) - db (peak (big, 4700, 4000) / 0.5);
    between ("a click of -6 dBFS comes back this much lower than a soft one, dB", less, 4, 9.4);
    // Steady tone 12 dB above the threshold: 8 dB less, a tone below it untouched.
    const auto gain = [&] (double amp) { u.settle(); return level (u.run (sine (48000, fs, 1000, amp)).l, 24000, 12000, fs, 1000) - db (amp); };
    near ("steady tone at -8 dBFS against one at -30 dBFS, dB", gain (fromDb (-8)) - gain (fromDb (-30)), -8, 0.8);
}
} // namespace

int main()
{
    times(); clear(); driftduck(); ripple(); chorale(); tilt(); felt();
    // With Level at +12 dB and noise of -6 dBFS going in, the clear line with both shelves up reaches 0.5 x 4 x 4 and its loop.
    common ("delay.clear", { .loud = 24.0 });
    for (const char* id : { "delay.driftduck", "delay.ripple", "delay.tilt", "delay.felt" }) common (id, { .loud = 8.0 });
    common ("delay.chorale", { .loud = 8.0, .centred = false }); // its voice swings against itself on the other side
    return finish();
}
