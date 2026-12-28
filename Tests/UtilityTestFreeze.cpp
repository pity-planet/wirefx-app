// utility.freeze
#include "UtilityTestTools.h"
#include "bench/Signals.h"
#include "../Source/dsp/effects/utility/Fft.h"

using namespace utilitytest;

namespace
{
constexpr double fs = 48000.0;
constexpr int second = 48000, press = 40000;
const char* const kWindows[3] { "Short", "Medium", "Long" };
constexpr int kLength[3] { 2048, 4096, 8192 };

struct Note { double hz, amp; };
using Chord = std::vector<Note>;
const Chord kA2 { { 110, 0.3 }, { 220, 0.2 }, { 330, 0.1 }, { 440, 0.05 } };
const Chord kE { { 82.41, 0.2 }, { 123.47, 0.2 }, { 164.81, 0.2 }, { 207.65, 0.15 }, { 246.94, 0.15 }, { 329.63, 0.15 } };
const Chord kLowE { { 41.2, 0.3 }, { 82.4, 0.2 }, { 123.6, 0.1 } };

Signal play (const Chord& c, int n, double rate = fs)
{
    std::vector<double> x ((size_t) n, 0.0);
    for (const auto& [hz, amp] : c) for (int i = 0; i < n; ++i) x[(size_t) i] += amp * std::sin (2.0 * kPi * hz * i / rate + hz);
    Signal s ((size_t) n);
    for (size_t i = 0; i < s.size(); ++i) s[i] = (float) x[i];
    return s;
}

// The family's transform against the sum that defines it, for even and odd numbers of stages.
void transform()
{
    std::printf ("\nthe transform\n");
    double worst = 0.0;
    for (int n = 4; n <= 1024; n *= 2)
    {
        mr::utility::Fft fft;
        fft.prepare (n);
        const Signal a = noise (n, 1.0, 91), b = noise (n, 1.0, 92);
        Signal re = a, im = b;
        fft.forward (re.data(), im.data());
        for (int k = 0; k < n; ++k)
        {
            Complex sum = 0.0;
            for (int i = 0; i < n; ++i) sum += Complex (a[(size_t) i], b[(size_t) i]) * std::polar (1.0, -2.0 * kPi * ((i * k) % n) / n);
            worst = std::max (worst, std::abs (sum - Complex (re[(size_t) k], im[(size_t) k])) / std::sqrt ((double) n));
        }
    }
    between ("largest error for 4 to 1024 points", worst, 0, 2.0e-6);
}

// What is held after `press` samples of the input, without the input itself.
struct Held { Pair out; double before; }; // before: rms of the last window ahead of the press
Held hold (Unit& u, const Signal& l, const Signal& r, int window, int length)
{
    u.set ("freeze", 0).set ("window", window).settle();
    Signal a = l, b = r;
    u.run (a.data(), b.data(), (int) a.size());
    u.set ("freeze", 1);
    return { u.quiet (length), std::sqrt (0.5 * (std::pow (rms (l, (int) l.size() - kLength[window], kLength[window]), 2.0) + std::pow (rms (r, (int) r.size() - kLength[window], kLength[window]), 2.0))) };
}

void held (const char* name, const Chord& chord, int window, double centsAllowed, double onsetAllowed)
{
    Unit u ("utility.freeze");
    u.set ("fadeIn", 0);
    const Signal in = play (chord, press);
    const auto [out, before] = hold (u, in, in, window, 20 * second);
    std::printf ("  %s, %s\n", name, kWindows[window]);
    double worst = 0.0, low = 1.0e9, high = -1.0e9;
    for (const auto& note : chord) worst = std::max (worst, std::abs (cents (pitch (out.l, 10 * second, second, fs, note.hz), note.hz)));
    between ("pitch after 10 s, largest error in cents", worst, 0, centsAllowed);
    between ("level in the first second against the input, dB", db (rms (out.l, 0, second) / before), -0.5, 0.5);
    between ("  in the twentieth", db (rms (out.l, 19 * second, second) / before), -0.5, 0.5);
    for (int i = 0; i + 4800 <= 20 * second; i += 4800) { const double v = db (rms (out.l, i, 4800)); low = std::min (low, v); high = std::max (high, v); }
    between ("  spread of 200 windows of 100 ms, dB", high - low, 0, 1);
    between ("first 10 ms against the final level, dB", db (rms (out.l, 0, 480) / rms (out.l, second, second)), -onsetAllowed, onsetAllowed);
    double partials = 0.0;
    for (const auto& note : chord) partials = std::max (partials, std::abs (level (out.l, 10 * second, second, fs, note.hz) - db (note.amp)));
    std::printf ("      single partials are off by up to %.2f dB\n", partials);
}

void sound()
{
    std::printf ("\nutility.freeze: the held sound\n");
    held ("A2 with four partials", kA2, 1, 1, 3);
    held ("E major chord", kE, 1, 5, 3);
    held ("E major chord", kE, 2, 1, 3);
    held ("bass note, 41.2 Hz", kLowE, 1, 5, 3);
    held ("bass note, 41.2 Hz", kLowE, 2, 1, 3);
    {
        // Noise is not a note: nothing in it has a frequency to keep. The level has to stay.
        Unit u ("utility.freeze");
        for (int w = 0; w < 3; ++w)
        {
            double worst = 0.0;
            for (uint32_t seed : { 31u, 32u, 33u })
            {
                const Signal in = noise (press, 0.3, seed);
                const auto [out, before] = hold (u, in, in, w, 4 * second);
                const double off = db (rms (out.l, second, 3 * second) / before);
                if (std::abs (off) > std::abs (worst)) worst = off;
            }
            between (std::string ("white noise, ") + kWindows[w] + ": largest level error over three seeds, dB", worst, -2, 2);
        }
    }
    {
        // Hiss more than 60 dB below a note, bin by bin, is not taken for partials and gets
        // new phases in every frame. Power from 5 to 15 kHz, before and after the press.
        const auto hiss = [] (const Signal& s, int from)
        {
            constexpr int n = 65536;
            std::vector<Complex> z ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                const double p = 2.0 * kPi * (i + 0.5) / n;
                z[(size_t) i] = (double) s[(size_t) (from + i)] * (0.35875 - 0.48829 * std::cos (p) + 0.14128 * std::cos (2 * p) - 0.01168 * std::cos (3 * p));
            }
            mr::bench::Fft::of (n).forward (z);
            double sum = 0.0;
            for (int k = (int) (5000.0 * n / fs); k < (int) (15000.0 * n / fs); ++k) sum += std::norm (z[(size_t) k]);
            return 10.0 * std::log10 (sum);
        };
        Unit u ("utility.freeze");
        for (int w = 0; w < 3; ++w)
        {
            Signal in = noise (70000, 0.003, 39);
            const Signal note = play ({ { 440, 0.5 } }, 70000);
            for (size_t i = 0; i < in.size(); ++i) in[i] += note[i];
            const auto out = hold (u, in, in, w, 80000).out;
            near (std::string ("faint hiss beside a note, ") + kWindows[w] + ": level error, dB", hiss (out.l, 10000) - hiss (in, 2000), 0.0, 1.0);
        }
    }
    {
        // A partial 40 dB below the strongest one is still a partial: it stands still.
        Unit u ("utility.freeze");
        const auto out = hold (u, play ({ { 440, 0.3 }, { 1100, 0.003 } }, press), play ({ { 440, 0.3 }, { 1100, 0.003 } }, press), 1, 5 * second).out;
        double low = 1.0e9, high = -1.0e9;
        for (int i = 4800; i + 4800 <= 5 * second; i += 4800) { const double v = level (out.l, i, 4800, fs, 1100); low = std::min (low, v); high = std::max (high, v); }
        near ("a partial at -40 dB: its level, dBFS", 0.5 * (low + high), db (0.003), 0.5);
        between ("  how far it moves in 48 windows of 100 ms, dB", high - low, 0, 0.5);
        near ("  its pitch, cents", cents (pitch (out.l, second, 2 * second, fs, 1100), 1100), 0, 1);
    }
    {
        // The held tone goes on where the input stopped: no jump, no phase step.
        Unit u ("utility.freeze");
        u.set ("fadeIn", 0).set ("dry", -60).set ("window", 1).settle();
        const Chord tone { { 440, 0.3 } };
        Signal in = play (tone, 2 * second);
        Take t (u, in);
        t.play (press + 37); // between two spectra
        u.set ("freeze", 1);
        t.rest();
        double worst = 0.0;
        const int begun = (int) (0.0033 * fs) + 1 + 96; // the sound begins 3.3 ms after the press, with a fade of 2 ms
        for (int i = press + 37 + begun; i < 2 * second; ++i) worst = std::max (worst, std::abs ((double) t.l[(size_t) i] - in[(size_t) i]));
        between ("a steady tone goes on in phase for 1 s, error against its height, dB", db (worst / 0.3), -400, -30);
    }
}

// Pressed soon after the attack: the chosen window would reach back into the silence before it.
void youngNotes()
{
    std::printf ("\nutility.freeze: pressed soon after an attack\n");
    for (int w = 1; w < 3; ++w) for (int ms : { 35, 50, 70, 100, 140 })
    {
        double worst = 0.0, off = 0.0;
        for (const Chord& chord : { kA2, kE })
        {
            Unit u ("utility.freeze");
            Signal in = play (chord, second + ms * 48);
            for (int i = 0; i < second; ++i) in[(size_t) i] = 0.0f;
            const auto out = hold (u, in, in, w, 3 * second).out;
            const int n = std::min (ms * 48, 4096);
            const double v = db (rms (out.l, 4800, 2 * second) / rms (in, (int) in.size() - n, n));
            if (std::abs (v) > std::abs (worst)) worst = v;
            off = std::max (off, std::abs (cents (pitch (out.l, second, second / 2, fs, chord.back().hz), chord.back().hz)));
        }
        near (std::string (kWindows[w]) + ", note " + std::to_string (ms) + " ms old: worst level of two chords, dB", worst, 0.0, 2.5);
        between ("  highest note, error in cents", off, 0, 12);
    }
    {
        // An old, soft note under the new one: 26 dB weaker, it must not count as the window's content.
        Unit u ("utility.freeze");
        Signal in = play ({ { 440, 0.3 } }, second + 2400);
        const Signal old = play ({ { 165, 0.015 } }, second + 2400);
        for (int i = 0; i < (int) in.size(); ++i) in[(size_t) i] = (i < second ? 0.0f : in[(size_t) i]) + old[(size_t) i];
        near ("new note 50 ms old over a soft one, Long: level of the new one, dBFS", level (hold (u, in, in, 2, 2 * second).out.l, second / 2, second, fs, 440), db (0.3), 2.0);
        // The other way round, a loud note that has just been damped to a soft one, the window stays long.
        in = play ({ { 440, 0.3 } }, second + 2400);
        for (int i = second; i < (int) in.size(); ++i) in[(size_t) i] = old[(size_t) i];
        between ("  a damped note 50 ms after its end is still held, dBFS", level (hold (u, in, in, 2, 2 * second).out.l, second / 2, second, fs, 440), db (0.3) - 6.0, db (0.3));
    }
    {
        Unit u ("utility.freeze");
        u.set ("dry", -60).set ("fadeIn", 0).set ("window", 2).settle();
        Take t (u, play ({ { 440, 0.3 } }, 2 * second));
        t.play (second); u.set ("freeze", 1); t.rest();
        int first = -1;
        for (int i = second; i < 2 * second && first < 0; ++i) if (std::abs (t.l[(size_t) i]) > 1.0e-6f) first = i - second;
        near ("the held sound begins, ms after the press", first / 48.0, 3.33, 0.1);
        between ("  and nothing is heard before", peak (t.l, second, first), 0, 1.0e-6);
        // Let go before that: nothing comes at all.
        u.set ("freeze", 0).settle();
        Signal l = play (kA2, press), r = l;
        u.run (l.data(), r.data(), press);
        u.set ("freeze", 1); u.quiet (64); u.set ("freeze", 0);
        between ("a tap of 1.3 ms holds nothing", peak (u.quiet (4800).l), 0, 0);
        between ("  tail then, s", u.fx().tailSeconds(), 0, 0);
    }
}

void behaviour()
{
    std::printf ("\nutility.freeze: behaviour\n");
    const Signal a = noise (second, 0.5, 34), b = noise (second, 0.5, 35);
    Unit u ("utility.freeze");
    {
        const auto out = u.run (a, b);
        between ("not pressed: output minus input, dBFS", std::max (apart (out.l, a), apart (out.r, b)), -400, -120);
        between ("  tail reported, s", u.fx().tailSeconds(), 0, 0);
    }
    {
        // New notes after the press.
        u.set ("dry", -60).settle();
        Signal in = play ({ { 220, 0.3 } }, press + 4 * second);
        const Signal later = play ({ { 330, 0.3 } }, press + 4 * second);
        for (size_t i = press; i < in.size(); ++i) in[i] = later[i];
        Take t (u, in);
        t.play (press); u.set ("freeze", 1); t.rest();
        const double at220 = level (t.l, press + second, 2 * second, fs, 220), at330 = level (t.l, press + second, 2 * second, fs, 330);
        between ("330 Hz played after the press against the held 220 Hz, dB", at330 - at220, -400, -60);
        near ("  220 Hz is held at, dBFS", at220, db (0.3), 0.5);
    }
    {
        u.set ("dry", 0).set ("fadeOut", 300).set ("freeze", 0).settle();
        const Signal in = play (kA2, press);
        Signal l = in, r = in;
        u.run (l.data(), r.data(), press);
        u.set ("freeze", 1);
        u.quiet (second);
        near ("tailSeconds() while held", u.fx().tailSeconds(), 0.3, 1.0e-6);
        u.set ("freeze", 0);
        const auto out = u.quiet (second);
        int last = -1;
        for (int i = 0; i < second; ++i) if (out.l[(size_t) i] != 0.0f) last = i;
        near ("release with Fade Out 300: silent after ms", last / 48.0, 300.0, 10.0);
        // Equal power: half way through, the level has dropped by 3 dB.
        near ("  level half way, dB", db (rms (out.l, 7200 - 1200, 2400) / rms (in, press - 4096, 4096)), -3.01, 0.7);
        between ("  tail after that, s", u.fx().tailSeconds(), 0, 0);
    }
    {
        u.set ("fadeIn", 1000).set ("freeze", 0).settle();
        Signal l = play (kA2, press), r = l;
        const double before = rms (l, press - 4096, 4096);
        u.run (l.data(), r.data(), press);
        u.set ("freeze", 1);
        const auto out = u.quiet (2 * second);
        near ("Fade In 1000: after 500 ms, dB", db (rms (out.l, 24000 - 1200, 2400) / before), -3.01, 0.7);
        near ("  after 1000 ms, dB", db (rms (out.l, second, 4800) / before), 0.0, 0.5);
        u.set ("fadeIn", 10);
    }
    {
        // Pressed again while the first sound still fades.
        u.set ("fadeOut", 2000).set ("freeze", 0).settle();
        Signal l = play ({ { 220, 0.3 } }, press), r = l;
        u.run (l.data(), r.data(), press);
        u.set ("freeze", 1); u.quiet (4800); u.set ("freeze", 0);
        l = play ({ { 330, 0.3 } }, 9600); r = l;
        u.run (l.data(), r.data(), 9600);
        u.set ("freeze", 1);
        const auto out = u.quiet (3 * second);
        near ("second press while the first fades: new sound, dBFS", level (out.l, 0, 9600, fs, 330), db (0.3), 0.5);
        near ("  old sound 0.2 to 0.4 s into its fade, dBFS", level (out.l, 0, 9600, fs, 220), db (0.3 * std::sin (0.5 * kPi * (1.0 - 0.3 / 2.0))), 0.5);
        between ("  old sound 2.4 s later, against the new one, dB", level (out.l, 2 * second + 9600, 9600, fs, 220) - level (out.l, 2 * second + 9600, 9600, fs, 330), -400, -60);
        double worst = 0.0;
        u.set ("fadeOut", 10000);
        for (int i = 0; i < 12; ++i) // a restless foot
        {
            u.set ("freeze", 0); l = play ({ { 200.0 + 20 * i, 0.1 } }, 4800); r = l; u.run (l.data(), r.data(), 4800);
            u.set ("freeze", 1); const auto x = u.quiet (4800);
            worst = std::max (worst, corner (x.l));
        }
        between ("  twelve presses in 2.4 s with Fade Out 10 s: largest corner", worst, 0, 0.02);
        u.set ("fadeOut", 300);
    }
    {
        // Sides: a mono signal stays mono, a stereo one keeps its picture.
        u.set ("freeze", 0).settle();
        const Signal in = play (kE, press);
        Signal dirty = noise (press, 0.02, 36);
        for (size_t i = 0; i < dirty.size(); ++i) dirty[i] += in[i];
        const auto mono = hold (u, dirty, dirty, 1, second).out;
        between ("mono in: left minus right of the held sound, dBFS", apart (mono.l, mono.r), -400, -120);
        const auto pan = hold (u, play ({ { 220, 0.3 }, { 500, 0.05 } }, press), play ({ { 220, 0.05 }, { 500, 0.3 } }, press), 1, 2 * second).out;
        near ("220 Hz, 15.56 dB louder on the left, dB", level (pan.l, second, second, fs, 220) - level (pan.r, second, second, fs, 220), 15.56, 0.2);
        near ("500 Hz, 15.56 dB louder on the right, dB", level (pan.r, second, second, fs, 500) - level (pan.l, second, second, fs, 500), 15.56, 0.2);
    }
    {
        u.set ("level", -10).set ("tone", 1000);
        const auto [out, before] = hold (u, play ({ { 200, 0.2 }, { 4000, 0.2 } }, press), play ({ { 200, 0.2 }, { 4000, 0.2 } }, press), 1, 2 * second);
        near ("Level -10: 200 Hz, dBFS", level (out.l, second, second, fs, 200), db (0.2) - 10.0, 0.3);
        const double x = std::tan (kPi * 4000.0 / fs) / std::tan (kPi * 1000.0 / fs);
        near ("Tone 1000: 4 kHz against 200 Hz, dB", level (out.l, second, second, fs, 4000) - level (out.l, second, second, fs, 200), -10.0 * std::log10 (1.0 + x * x * x * x), 0.5);
        u.set ("level", 0).set ("tone", 20000);
    }
    {
        u.set ("freeze", 0).settle();
        Signal l = play (kA2, press), r = l;
        u.run (l.data(), r.data(), press);
        u.set ("freeze", 1);
        u.quiet (4800);
        u.fx().reset();
        const auto out = u.quiet (second);
        between ("reset() while holding, then silence: loudest sample", peak (out.l), 0, 0);
        // The switch is still down. The first sound that fills the window is held.
        l = play (kA2, second); r = l;
        u.run (l.data(), r.data(), second);
        const auto first = u.quiet (second);
        near ("  switch down from the start: the first sound is held, dB", db (rms (first.l, 4800, 38400) / rms (play (kA2, second), second - 4096, 4096)), 0.0, 0.5);
        near ("    at the right pitch, cents", cents (pitch (first.l, 4800, 38400, fs, 110), 110), 0, 1);
    }
    {
        // Another window just before the press: both spectra have to be made at once.
        u.set ("freeze", 0).set ("window", 2).settle();
        Signal l = play (kA2, press), r = l;
        u.run (l.data(), r.data(), press - 100);
        u.set ("window", 1);
        u.run (l.data() + press - 100, r.data() + press - 100, 100);
        u.set ("freeze", 1);
        const auto out = u.quiet (2 * second);
        near ("Window turned 2 ms before the press: pitch after 1 s, cents", cents (pitch (out.l, second, second, fs, 110), 110), 0, 1);
    }
}

void speed()
{
    std::printf ("\nutility.freeze: processor time\n");
    for (int w = 0; w < 3; ++w)
    {
        Unit u ("utility.freeze", 48000.0, 128);
        const Signal in = noise (second, 0.3, 37);
        u.set ("window", w).settle();
        const double idle = cpuPercent (u, in, in, 3);
        u.set ("freeze", 1);
        const double held = cpuPercent (u, in, in, 3);
        between (std::string (kWindows[w]) + ", not pressed, % of a core", idle, 0, 0.1);
        between ("  held, % of a core", held, 0.02, 2);
        near ("  and something was held, %", u.fx().readout (0), 100, 0);
    }
    // The press is the hard moment. Of the blocks that follow it the most expensive one, as a
    // share of its time; the best of several tries, as other programs use the machine, too, and
    // of more of them while it is busy.
    struct Rig { double rate; int block, window; };
    for (const Rig& rig : { Rig { 48000, 32, 1 }, { 48000, 32, 2 }, { 48000, 64, 1 }, { 48000, 64, 2 }, { 48000, 128, 2 }, { 96000, 64, 1 }, { 96000, 64, 2 }, { 96000, 128, 2 } })
    {
        Unit u ("utility.freeze", rig.rate, rig.block);
        const Signal in = noise (second + 4096, 0.3, 38);
        double best = 1.0e9;
        for (int pass = 0; pass < 15 || (pass < 300 && best * rig.rate > 0.5 * rig.block); ++pass)
        {
            u.set ("window", rig.window).set ("freeze", 0).settle();
            Signal l = in, r = in;
            int at = 40960;
            u.run (l.data(), r.data(), at);
            u.set ("freeze", 1);
            double most = 0.0;
            for (; at < 40960 + (int) (0.005 * rig.rate); at += rig.block)
            {
                const auto t0 = std::chrono::steady_clock::now();
                u.run (l.data() + at, r.data() + at, rig.block);
                most = std::max (most, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
            }
            best = std::min (best, most);
        }
        char name[96]; std::snprintf (name, sizeof name, "%s, %g kHz, blocks of %d: worst block after the press, %% of its time", kWindows[rig.window], rig.rate / 1000.0, rig.block);
        between (name, 100.0 * best * rig.rate / rig.block, 0, 75);
    }
}
} // namespace

int main()
{
    transform();
    sound();
    youngNotes();
    behaviour();
    speed();
    return finish();
}
