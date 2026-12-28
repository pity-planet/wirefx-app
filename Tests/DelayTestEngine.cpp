// The shared parts of the delay family, each against theory or against core/Circuit.
#include "DelayTestTools.h"
#include "../Source/dsp/effects/delay/Bucket.h"
#include "../Source/dsp/effects/delay/Net.h"
#include "../Source/dsp/effects/delay/Pitch.h"
#include "../Source/dsp/effects/delay/Space.h"
#include "../Source/dsp/effects/delay/Swell.h"
#include "../Source/dsp/effects/delay/Tape.h"
using namespace delaytest;
namespace d = mr::delay;
namespace c = mr::circuit;

namespace
{
const double fs = 48000.0;
using Use = d::Net::Use;

template <typename Fn> Signal render (int n, Fn&& fn) { Signal s ((size_t) n); for (int i = 0; i < n; ++i) s[(size_t) i] = (float) fn (i); return s; }
double wave (int i, double hz, double rate = fs) { return std::sin (2 * kPi * hz * i / rate); }

void solver()
{
    std::printf ("--- circuit solver\n");
    {   // Second-order RLC low-pass with a pot, against the transfer function.
        d::Net n;
        n.input ("in"); n.R ("in", "a", 100.0); n.L ("a", "b", 0.018); n.C ("b", "0", 3.0e-9); n.R ("b", "0", 3300.0);
        const int p = n.pot ("0", "w", "b", 1.0e5, c::Taper::linear, 0.25); n.R ("w", "0", 47.0e3); n.output ("w");
        const double rate = 192000.0;
        yes ("RLC net solves", n.prepare (rate));
        double worst = 0;
        for (double x : { 0.25, 0.8 }) for (double f : { 100.0, 4000.0, 12000.0 })
        {
            n.setPot (p, x); n.reset();
            const auto y = render (96000, [&] (int i) { return n.process (wave (i, f, rate)); });
            const double w = 2 * rate * std::tan (kPi * f / rate); // the trapezoidal rule bends the frequency axis
            const Complex s (0, w);
            const double low = 1.0e5 * x + 1, high = 1.0e5 * (1 - x) + 1, foot = 1 / (1 / low + 1 / 47.0e3);
            const Complex load = 1.0 / (s * 3.0e-9 + 1.0 / 3300.0 + 1.0 / (high + foot));
            const Complex h = load / (load + 100.0 + s * 0.018) * foot / (foot + high);
            worst = std::max (worst, std::abs (db (std::abs (tone (y, 48000, 48000, rate, f))) - db (std::abs (h))));
        }
        between ("RLC with a pot, largest error against theory, dB", worst, 0, 0.01);
    }
    // Two emitter followers inside filters, full and as tangents, against core/Circuit.
    const c::BjtModel q { 1.0e-14, 300.0, 2.0 };
    const auto parts = [] (auto& n, auto&& follower)
    {
        n.R ("i", "a", 12.5e3); n.C ("a", "0", 2.2e-9); n.R ("a", "b", 10e3); n.C ("b", "e", 33e-9); n.R ("b", "c", 10e3); n.C ("c", "0", 1e-9); follower ("c", "e");
        n.R ("e", "0", 10e3); n.R ("e", "x", 10e3); n.C ("x", "y", 39e-9); n.R ("x", "z", 10e3); n.C ("z", "0", 330e-12); follower ("z", "y"); n.R ("y", "0", 10e3);
        n.C ("y", "q", 1e-6); n.R ("q", "0", 6.67e3); n.output ("q");
    };
    c::Circuit ref; ref.supply ("v", "0", 9.0); ref.supply ("i", "g", 4.69); ref.input ("g");
    parts (ref, [&] (const char* b, const char* e) { ref.bjt ("v", b, e, q); });
    d::Net full, tangent;
    for (auto* n : { &full, &tangent })
    {
        const Use use = n == &full ? Use::full : Use::smallSignal;
        n->supply ("v", 9.0); n->input ("i", 4.69);
        parts (*n, [&] (const char* b, const char* e) { n->bjt ("v", b, e, q, use); });
    }
    yes ("followers solve", ref.prepare (fs) && full.prepare (fs) && tangent.prepare (fs));
    for (double amp : { 0.005, 1.0 })
    {
        ref.reset(); full.reset(); tangent.reset();
        double a = 0, b = 0;
        for (int i = 0; i < 24000; ++i)
        {
            const double x = amp * (wave (i, 700) + 0.4 * wave (i, 1900)), want = ref.process (x);
            a = std::max (a, std::abs (full.process (x) - want)); b = std::max (b, std::abs (tangent.process (x) - want));
        }
        between ("full devices against core/Circuit at " + std::to_string (amp).substr (0, 5) + " V, V", a, 0, 1.0e-5);
        if (amp < 0.01) between ("tangents against core/Circuit at 0.005 V, V", b, 0, 1.0e-5);
        else            between ("at 1 V the tangents must not hide the slewing, V", b, 0.05, 10);
    }
    {   // Triode and FET stages against core/Circuit, driven into curvature.
        c::Circuit a; d::Net n;
        const auto stage = [] (auto& s)
        {
            s.C ("in", "g", 47e-9); s.R ("g", "0", 1e6); s.R ("b", "p", 100e3); s.R ("k", "0", 1.5e3); s.C ("k", "0", 22e-9); s.C ("p", "o", 47e-9); s.R ("o", "0", 220e3);
            s.C ("o", "f", 1e-7); s.R ("f", "0", 1e6); s.R ("s", "0", 3300.0); s.R ("r", "h", 22e3); s.output ("h");
        };
        a.supply ("b", "0", 250.0); a.supply ("r", "0", 22.0); a.input ("in"); stage (a); a.triode ("p", "g", "k", {}); a.jfet ("h", "f", "s", { 3.41e-3, -1.6, 0.01 });
        n.supply ("b", 250.0); n.supply ("r", 22.0); n.input ("in"); stage (n); n.triode ("p", "g", "k", {}, Use::full); n.jfet ("h", "f", "s", { 3.41e-3, -1.6, 0.01 }, Use::full);
        yes ("triode and FET solve", a.prepare (4 * fs) && n.prepare (4 * fs));
        double worst = 0, rest = n.dc ("h");
        for (int i = 0; i < 48000; ++i) { const double x = 0.5 * wave (i, 220, 4 * fs); worst = std::max (worst, std::abs (a.process (x) - rest - n.process (x))); }
        between ("triode into FET at 0.5 V against core/Circuit, V", worst, 0, 2.0e-3);
        between ("solver failures", (double) (full.failures() + n.failures()), 0, 0);
    }
    {   // The clipping correction adds nothing below the rail and folds less above it.
        d::Rails r; r.set (-1.0, 1.0);
        double diff = 0;
        for (int i = 0; i < 4800; ++i) { const double x = 0.99 * wave (i, 997); diff = std::max (diff, std::abs (r.process (x) - x)); }
        between ("Rails: below the rail nothing changes", diff, 0, 0);
        const double f = 3210.0; // the ninth harmonic folds to 19110, the eleventh to 12690 Hz
        const auto naive = render (48000, [&] (int i) { return std::clamp (3.0 * wave (i, f), -1.0, 1.0); });
        const auto good = render (48000, [&] (int i) { return r.process (3.0 * wave (i, f)); });
        between ("Rails: a folded harmonic against plain clipping, dB", level (good, 9600, 36000, fs, 12690) - level (naive, 9600, 36000, fs, 12690), -60, -6);
    }
}

void lines()
{
    std::printf ("--- lines\n");
    d::Line line; line.prepare (24000);
    double worst = 0;
    for (double f : { 100.0, 5000.0, 15000.0, 18000.0 })
    {
        line.clear();
        for (int i = 0; i < 30000; ++i) line.write (wave (i, f));
        for (double t = 100; t < 101; t += 0.017) worst = std::max (worst, std::abs (line.read (t) - std::sin (2 * kPi * f * (29999 - t) / fs)));
    }
    between ("reading between samples up to 18 kHz, largest error", worst, 0, 2.0e-3);
    // 100 passes through a loop of 500.5 samples, the worst place between two samples.
    d::Line loop; loop.prepare (2000);
    double first = 0, last = 0;
    std::vector<float> y;
    const auto x = burst (60000, fs, 15000, 0.5, 0, 480, 100);
    for (int i = 0; i < 60000; ++i) { const double w = loop.read (499.5); loop.write (x[(size_t) i] + w); y.push_back ((float) w); }
    first = rms (y, 501, 500); last = rms (y, 501 + 100 * 500 + 50, 500);
    near ("15 kHz after 100 more passes, dB", db (last / first), 0, 0.3);
}

void bucket()
{
    std::printf ("--- bucket brigade\n");
    d::Bucket b; b.prepare (fs, 16384);
    b.setChip (4096, 1.9, 0.0);
    near ("4096 stages at 200 ms: clock, Hz", b.clockFor (0.2), 10240, 0.005 * 10240);
    for (double ms : { 20.0, 200.0, 300.0 })
    {
        b.clear();
        const double clock = b.clockFor (0.001 * ms);
        // A pulse falls between two ticks of a slow clock; a short round bump does not.
        const auto y = render (24000, [&] (int i) { return b.process (i < 96 ? 0.2 * (0.5 - 0.5 * std::cos (2 * kPi * i / 96)) : 0.0, clock); });
        near ("energy centre at " + std::to_string ((int) ms) + " ms, ms", (centre (y, 200, 23000) - 48) * 1000 / fs, ms, 0.03);
    }
    // Hold and charge loss together: 3 dB at 0.36 of the clock.
    const double clock = 20000.0;
    const auto gain = [&] (double f, double amp) { b.clear(); return level (render (48000, [&] (int i) { return b.process (amp * wave (i, f), clock); }), 24000, 24000, fs, f) - db (amp); };
    near ("gain at 100 Hz, dB", gain (100, 0.1), 0, 0.02);
    // The host's own triangle costs sinc^2, which is not the chip's.
    const double x = kPi * 0.36 * clock / fs, host = 2 * db (std::sin (x) / x);
    near ("gain at 0.36 of the clock, dB", gain (0.36 * clock, 0.1) - host, -3, 0.25);
    // What lies above half the clock folds back.
    const auto fold = render (48000, [&] (int i) { return b.process (0.1 * wave (i, 13000), clock); });
    between ("13 kHz into a 20 kHz clock comes out at 7 kHz, dB", level (fold, 24000, 24000, fs, 7000) - db (0.1), -8, -2);
    // Data sheet: 1 % at 0.78 V rms, 2.5 % at 1.0 V rms at most.
    for (auto [volts, lo, hi] : { std::array<double, 3> { 0.78, 0.7, 1.2 }, std::array<double, 3> { 1.0, 1.8, 2.6 } })
    {
        b.clear();
        const auto y = render (48000, [&] (int i) { return b.process (volts * std::sqrt (2.0) * wave (i, 500), 60000.0); });
        between ("distortion at " + std::to_string (volts).substr (0, 4) + " V rms, %", 100 * std::pow (10, (level (y, 24000, 24000, fs, 1500) - level (y, 24000, 24000, fs, 500)) / 20), lo, hi);
    }
    // Clock doubled while a tone is inside: it comes out an octave higher until the chain is through.
    b.clear();
    const auto bent = render (48000, [&] (int i) { return b.process (0.1 * wave (i, 500), i < 24000 ? 10240.0 : 20480.0); });
    near ("clock doubled: pitch of what was inside, Hz", pitch (bent, 24500, 3600, fs, 1000), 1000, 2);
    near ("clock doubled: pitch afterwards, Hz", pitch (bent, 36000, 9600, fs, 500), 500, 0.5);
    // Two chips on one clock clip twice and lose twice the charge.
    b.setChip (8192, 1.9, 0.0, 2);
    near ("two chips at 400 ms: clock, Hz", b.clockFor (0.4), 10240, 0.005 * 10240);
}

void compander()
{
    std::printf ("--- compander\n");
    d::Compander press, open;
    const auto settle = [&] (double volts, bool first) // rms at the input; gain in dB
    {
        press.prepare (fs, 0.22e-6); open.prepare (fs, 0.22e-6);
        const auto y = render (48000, [&] (int i) { const double x = volts * std::sqrt (2.0) * wave (i, 1000); return first ? press.compress (x / 20.0e3) : open.expand (x, 20.0e3); });
        return db (rms (y, 24000, 24000) / volts);
    };
    near ("compressor at 0.7775 V rms, dB", settle (0.7775, true), 0, 0.3);
    near ("expander at 0.7775 V rms, dB", settle (0.7775, false), 0, 0.3);
    near ("20 dB less in, change at the compressor's output, dB", settle (0.07775, true) - 20 - settle (0.7775, true), -10, 0.3);
    near ("20 dB less in, change at the expander's output, dB", settle (0.07775, false) - 20 - settle (0.7775, false), -40, 0.6);
    // Rectifier: 63 % after 10k x 0.22 uF = 2.2 ms.
    open.prepare (fs, 0.22e-6);
    int at = 0;
    for (; at < 4800; ++at) { open.expand (1.0, 20.0e3); if (open.mean() >= 1 - std::exp (-1.0)) break; }
    near ("rectifier: 63 % after, ms", (at + 1) * 1000 / fs, 2.2, 0.05);
    // One after the other they undo each other.
    press.prepare (fs, 0.22e-6); open.prepare (fs, 0.22e-6);
    double worst = 0;
    for (int i = 0; i < 48000; ++i)
    {
        const double x = 0.3 * std::exp (-i / 9600.0) * wave (i, 330), y = open.expand (press.compress (x / 20.0e3), 20.0e3);
        worst = std::max (worst, std::abs (y - x));
    }
    between ("compressed and expanded, largest error on a 0.3 V note, V", worst, 0, 1.0e-3);
}

// Reproduce losses as the specification states them, dB.
double losses (double f, double speed, double away, double coating, double gap)
{
    const double wave = speed * 1000 / f, t = 2 * kPi * coating / wave, x = kPi * gap / wave;
    return -54.6 * away / wave + (coating > 0 ? db ((1 - std::exp (-t)) / t) : 0.0) + (gap > 0 ? db (std::sin (x) / x) : 0.0);
}

void medium()
{
    std::printf ("--- medium and heads\n");
    d::HeadShape s; d::Head h;
    for (auto out : { d::HeadShape::Out::voltage, d::HeadShape::Out::flux })
        for (double rate : { 48000.0, 96000.0 })
        {
            const bool volts = out == d::HeadShape::Out::voltage;
            s.prepare (rate, out); h.prepare (s);
            double worst = 0;
            for (double speed : { 120.0, 203.2, 400.0 }) for (double away : { 5.0, 15.0 }) for (double f : { 60.0, 200.0, 1000.0, 5000.0, 10000.0 })
            {
                const double want = losses (f, speed, away, 10, 3) + (volts ? db (f / 1000) : 0.0);
                if (want < -50) continue; // below what a filter of this length can show
                s.set (away, 10, 3, speed); h.clear();
                const auto y = render (9600, [&] (int i) { return h.process (s, wave (i, f, rate)); });
                worst = std::max (worst, std::abs (level (y, 4800, 4800, rate, f) - want));
            }
            between (std::string (volts ? "voltage" : "flux") + " of the head at " + std::to_string ((int) rate) + " Hz against theory, largest error, dB", worst, 0, 0.75);
        }
    s.prepare (fs, d::HeadShape::Out::flux); s.set (10, 0.001, 0.001, 380); h.prepare (s);
    const auto y = render (9600, [&] (int i) { return h.process (s, wave (i, 5000)); });
    near ("spacing alone: 10 um, 380 mm/s, 5 kHz, dB", level (y, 4800, 4800, fs, 5000), -54.6 * 10 / 76, 0.3);
    h.clear();
    const auto p = render (400, [&] (int i) { return h.process (s, i == 0 ? 1.0 : 0.0); });
    near ("its delay, samples", centre (p, 0, 400), s.lag(), 1.0e-3);

    d::Pen pen;
    const auto q = render (400, [&] (int i) { return pen.process (i == 50 ? 0.001 : 0.0); });
    // The half-band filters turn the phase of high frequencies; the low end decides.
    Complex a = 0, b = 0;
    for (int i = 0; i < 400; ++i) { a += (double) q[(size_t) i]; b += (double) q[(size_t) i] * (double) (i - 50); }
    near ("pen: delay at low frequencies, samples", (b / a).real(), d::Pen::kLag, 0.05);
    pen.clear();
    const auto third = render (48000, [&] (int i) { return pen.process (d::kZeroVu * wave (i, 1000)); });
    near ("third harmonic at 0 VU, %", 100 * std::pow (10, (level (third, 24000, 24000, fs, 3000) - level (third, 24000, 24000, fs, 1000)) / 20), 1, 0.05);
}

void motion()
{
    std::printf ("--- motion\n");
    // Constant speed: distance 1, one unit per 0.1 s.
    d::Track t; t.prepare (0.6 * fs);
    const double step = 1.0 / (0.1 * fs);
    auto y = render (24000, [&] (int i) { t.advance (step); const double v = t.play (0, 1.0) + 0.5 * t.play (1, 1.9); t.record (i == 10 ? 1.0 : 0.0); return v; });
    near ("first head, samples", centre (y, 0, 7000) - 10, 4800, 0.01);
    near ("second head at 1.9, samples", centre (y, 7000, 10000) - 10, 9120, 0.01);
    // Speed doubled under way: what is on the medium comes out an octave higher, then all is as before.
    t.clear();
    y = render (48000, [&] (int i) { t.advance (i < 24000 ? step : 2 * step); const double v = t.play (0, 1.0); t.record (wave (i, 700)); return v; });
    near ("speed doubled: pitch of what was on the medium, Hz", pitch (y, 24100, 2200, fs, 1400), 1400, 2);
    near ("speed doubled: pitch afterwards, Hz", pitch (y, 30000, 9600, fs, 700), 700, 0.2);
    near ("speed doubled: the delay is halved", std::remainder (std::arg (tone (y, 30000, 9600, fs, 700)) + 2 * kPi * 700 * 0.05, 2 * kPi), 0, 0.01);
    // A record head sliding away against the medium: distance grows 0.2 s per second.
    t.clear();
    y = render (96000, [&] (int i)
    {
        const double seconds = 0.2 + 0.2 * std::clamp ((i - 24000) / fs, 0.0, 1.0);
        t.advance (1.0 / fs, seconds); const double v = t.play (0, 0.0); t.record (wave (i, 1000)); return v;
    });
    near ("sliding head: nothing bends before the piece arrives, Hz", pitch (y, 24000, 9000, fs, 1000), 1000, 0.2);
    near ("sliding head: pitch of the piece, Hz", pitch (y, 40000, 24000, fs, 833), 1000 / 1.2, 0.2);
    near ("sliding head: pitch after the stop, Hz", pitch (y, 93000, 2900, fs, 1000), 1000, 2);

    d::Motor m; m.prepare (fs); m.times (1.07, 1.89); m.to (1.0, true); m.to (2.0, false);
    int up = 0; while (m.next() < 2 - std::exp (-1.0)) ++up;
    near ("motor: 63 % of the way up, s", up / fs, 1.07, 0.01);
    m.to (2.0, true); m.to (1.0, false);
    int down = 0; while (m.next() > 1 + std::exp (-1.0)) ++down;
    near ("motor: 63 % of the way down, s", down / fs, 1.89, 0.01);

    d::Unsteady u; u.prepare (fs, 0.7, { { 1.2, 0.5 }, { 11.0, 0.4 } });
    u.set (d::Unsteady::dial (1.0), true);
    double sum = 0; const int n = (int) (300 * fs);
    for (int i = 0; i < n; ++i) { const double e = u.next (1.0); sum += e * e; }
    near ("dial at 100: speed error over five minutes, % rms", 100 * std::sqrt (sum / n), 1, 0.12);
    near ("dial at 30, % rms", 100 * d::Unsteady::dial (0.3), 0.1, 0.001);
}

void shifting()
{
    std::printf ("--- pitch\n");
    d::Shifter s; s.prepare (fs, 45);
    for (auto [semitones, hz] : { std::pair { 12.0, 440.0 }, std::pair { 7.0, 220.0 }, std::pair { -12.0, 220.0 }, std::pair { 3.0, 987.0 }, std::pair { -5.0, 110.0 } })
    {
        s.clear(); s.set (semitones);
        const auto y = render (96000, [&] (int i) { return s.process (0.25 * wave (i, hz)); });
        const double want = hz * std::exp2 (semitones / 12);
        const std::string name = std::to_string ((int) hz) + " Hz " + std::to_string ((int) semitones) + " semitones";
        near (name + ": pitch, cents off", cents (pitch (y, 24000, 48000, fs, want), want), 0, 3);
        near (name + ": level, dB", level (y, 24000, 48000, fs, want) - db (0.25), 0, 0.5);
        double lo = 1e9, hi = 0;
        for (int i = 24000; i < 90000; i += 480) { const double p = rms (y, i, (int) (4 * fs / want)); lo = std::min (lo, p); hi = std::max (hi, p); }
        between (name + ": ripple of the level, dB", db (hi / lo), 0, 1.5);
    }
    s.clear(); s.set (0);
    const auto same = render (24000, [&] (int i) { return s.process (i == 0 ? 1.0 : 0.0); });
    near ("no shift: a pulse comes back whole after the stated latency, samples", centre (same, 0, 24000), s.latency(), 0.6);
    s.clear(); s.set (12);
    const auto chord = render (96000, [&] (int i) { return s.process (0.1 * (wave (i, 220) + wave (i, 277.2) + wave (i, 329.6))); });
    // Splices fit the whole chord, so single partials land a few cents beside their place.
    for (double hz : { 440.0, 554.4, 659.2 })
    {
        double top = -200, at = hz;
        for (double q = hz * 0.98; q < hz * 1.02; q += 0.25) if (const double v = level (chord, 24000, 66000, fs, q); v > top) { top = v; at = q; }
        near ("chord an octave up: strongest line near " + std::to_string ((int) hz) + " Hz, dB", top - db (0.1), 0, 3);
        near ("chord an octave up: its place, cents", cents (at, hz), 0, 25);
    }

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        d::Tracker t; t.prepare (rate);
        double worst = 0;
        for (double hz : { 65.4, 82.4, 110.0, 196.0, 329.6, 659.3, 1100.0 })
        {
            t.clear();
            for (int i = 0; i < (int) (0.3 * rate); ++i) t.process (0.2 * (wave (i, hz, rate) + 0.7 * wave (i, 2 * hz, rate) + 0.5 * wave (i, 3 * hz, rate)));
            worst = std::max (worst, std::abs (cents (std::max (t.pitch(), 1.0), hz)));
        }
        between ("tracker at " + std::to_string ((int) rate) + " Hz, 65 to 1100 Hz with overtones, largest error, cents", worst, 0, 8);
    }
    d::Tracker t; t.prepare (fs);
    for (int i = 0; i < 14400; ++i) t.process (0.1 * (wave (i, 220) + wave (i, 277.2) + wave (i, 329.6)));
    between ("tracker on a triad: says it is not one note", t.pitch(), 0, 0);
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 96000; ++i) t.process (0.1 * wave (i, 110));
    between ("tracker: CPU share, %", 50 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(), 0, 1);
}

void space()
{
    std::printf ("--- diffusion and swell\n");
    d::Smear a; a.prepare (337, 0.6);
    const auto h = render (24000, [&] (int i) { return a.process (i == 0 ? 1.0 : 0.0); });
    double worst = 0;
    for (double f : { 100.0, 777.0, 3000.0, 15000.0 }) worst = std::max (worst, std::abs (response (h, 0, 24000, fs, f)));
    between ("all-pass: largest deviation from flat, dB", worst, 0, 0.01);

    d::Tank<8> tank; tank.prepare (fs, 1.0);
    for (double seconds : { 0.8, 2.0 })
    {
        tank.clear(); tank.set (seconds, 6000.0);
        Signal l (144000), r (144000);
        const auto x = noise (4800, 0.3, 21);
        for (int i = 0; i < 144000; ++i) { double p, q; tank.process (i < 4800 ? x[(size_t) i] : 0.0, p, q); l[(size_t) i] = (float) p; r[(size_t) i] = (float) q; }
        // Decay below 1.5 kHz, from the slope between two stretches.
        mr::dsp::Biquad low; low.lowpass (fs, 1500, 0.7); Signal m (l.size()); for (size_t i = 0; i < l.size(); ++i) m[i] = (float) low.process (l[i]);
        const int from = 9600, to = from + (int) (0.5 * seconds * fs);
        near ("tank set to " + std::to_string (seconds).substr (0, 3) + " s: time to fall by 60 dB, s", -60 / (db (rms (m, to, 9600) / rms (m, from, 9600)) / (0.5 * seconds)), seconds, 0.1 * seconds);
        double lr = 0, ll = 0, rr = 0; for (int i = 9600; i < 48000; ++i) { lr += (double) l[(size_t) i] * r[(size_t) i]; ll += std::pow (l[(size_t) i], 2); rr += std::pow (r[(size_t) i], 2); }
        between ("its sides: correlation", std::abs (lr / std::sqrt (ll * rr)), 0, 0.3);
    }
    tank.clear(); tank.set (1.0e6, 20000.0); double early = 0, late = 0;
    for (int i = 0; i < 480000; ++i) { double p, q; tank.process (i == 0 ? 1.0 : 0.0, p, q); (i < 96000 ? early : late) += (p * p + q * q) / (i < 96000 ? 96000 : 384000); }
    between ("tank without loss: energy later against early, dB", 10 * std::log10 (late / early), -3, 0.5);

    d::Swell w; w.prepare (fs); w.set (350, -40);
    Signal g (72000);
    for (int i = 0; i < 72000; ++i) { const double e = i < 4800 ? 0 : (i < 38400 ? 0.2 * std::exp (-(i - 4800) / 12000.0) : 0.3); g[(size_t) i] = (float) w.next (e * wave (i, 440)); }
    int start = 4800; while (start < 6000 && g[(size_t) start] > 0.5f) ++start; // found within the first period
    between ("swell: attack recognised after, ms", (start - 4800) / 48.0, 0, 4);
    near ("swell of 350 ms: gain after half of it", g[4800 + 8400], 0.25, 0.02);
    near ("swell of 350 ms: gain at its end", g[4800 + 16900], 1, 0.01);
    int again = 38400; while (again < 40000 && g[(size_t) again] > 0.5f) ++again;
    between ("swell: a louder note starts it again after, ms", (again - 38400) / 48.0, 0, 10);
}
} // namespace

int main()
{
    solver(); lines(); bucket(); compander(); medium(); motion(); shifting(); space();
    return finish();
}
