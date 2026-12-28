// The large spaces against the numbers of their specification.
#include "ReverbTestTools.h"
#include "../Source/dsp/effects/reverb/Loops.h"
#include "../Source/dsp/effects/reverb/Parts.h"

using namespace reverbtest;

namespace
{
// Largest deviation of a 1 kHz sine that is read from a delay line on the move, in cents.
double swing (double rate, double peakMs)
{
    const double fs = 48000.0;
    mr::reverb::DelayBank<1> line; line.prepare (4000); line.allMoving(); line.aim (0, 1500); line.arrive();
    mr::reverb::Turn turn; turn.prepare (fs); turn.rate (rate);
    Signal out;
    const int n = (int) (fs * std::max (3.0, 1.5 / rate));
    for (int i = 0; i < n; ++i)
    {
        if (i % mr::reverb::kGrid == 0) { turn.tick(); line.sway (0, (float) (0.001 * peakMs * fs * turn.at())); }
        float y = 0.0f; line.read (&y, 0.0f);
        const auto x = (float) std::sin (2.0 * kPi * 1000.0 * i / fs);
        line.write (&x);
        out.push_back (y);
    }
    const auto e = envelope (out, fs, 1000.0, 60.0, 480);
    double most = 0.0;
    for (size_t i = 50; i < e.size(); ++i) { const double hz = std::arg (e[i] * std::conj (e[i - 1])) / (2.0 * kPi) * 100.0; most = std::max (most, std::abs (cents (1000.0 + hz, 1000.0))); }
    return most;
}

void openHall()
{
    const std::string id = "reverb.open-hall";
    checkTank ({ id, { 2.68, 2.56, 2.43, 2.29, 2.01, 1.60, 1.32 }, 150.0 });
    Unit u (id); u.wet().set ("predelay", 0);
    const Pair h = u.impulse (0.2);
    const double want[2] { 24.69, 31.47 };
    for (double ms : want) close (id + ": side reflection, left, ms", arrival (h.l, 48000.0, ms), ms, 0.05);
    close (id + ": pitch swing of one read at 0.5 Hz and 0.35 ms, cents", swing (0.5, 0.35), 1200.0 * std::log2 (1.0 + 2.0 * kPi * 0.5 * 0.35e-3), 0.38);
    const Pair whole = u.set ("time", 2.4).impulse (4.0);
    close (id + ": first 80 ms against the rest, dB", powerDb (energy (whole, 0.0, 0.08) / energy (whole, 0.08, 4.0)), 0.0, 2.0);
    checkDucker (id);
}

void mellowHall()
{
    const std::string id = "reverb.mellow-hall";
    const Pair h = checkTank ({ id, { 2.93, 2.66, 2.34, 1.92, 1.35, 0.93, 0.77 }, 230.0 });
    between (id + ": largest 1 ms step, 45 to 125 ms, dB", step (h, 0.045, 0.125), -20.0, 6.0);
    between (id + ": loudest 20 ms end at, ms", buildUp (h, 0.02).peak, 110.0, 200.0);
    checkDucker (id);
}

void swirlHall()
{
    const std::string id = "reverb.swirl-hall";
    checkTank ({ id, { 3.01, 2.91, 2.78, 2.58, 2.16, 1.65, 1.37 }, 250.0 });
    close (id + ": pitch swing of one read at 0.8 Hz and 0.4 ms, cents", swing (0.8, 0.4), 3.5, 0.7);
    // Eight notes that meet the oscillators in different places, their spectra added up.
    std::vector<double> early (8192), late (8192);
    for (int k = 0; k < 8; ++k)
    {
        Unit u (id); u.wet().set ("time", 3.0).set ("moddepth", 100); u.reset();
        u.run (Signal ((size_t) (9000 * k), 0.0));
        const Pair p = u.run (sine (2.8, 48000.0, 1000.0, 0.3, 0.3));
        for (const Signal* s : { &p.l, &p.r })
        {
            const auto a = spectrum (*s, 48000.0, 0.3 + 0.5 - 0.17, 16384), b = spectrum (*s, 48000.0, 0.3 + 2.0 - 0.17, 16384);
            for (size_t i = 0; i < a.size(); ++i) { early[i] += a[i]; late[i] += b[i]; }
        }
    }
    between (id + ": -20 dB width of a note at full depth, 2 s after it against 0.5 s", width20 (late, 48000.0 / 16384, 1000.0) / width20 (early, 48000.0 / 16384, 1000.0), 1.5, 8.0);
    Unit u (id); u.wet().set ("time", 5.0); u.reset();
    const Pair p = u.run (sine (4.0, 48000.0, 1000.0, 0.3, 1.0));
    close (id + ": centre of the tail, cents", cents (centre (p.l, 48000.0, 1.5, 65536, 1000.0, 0.06), 1000.0), 0.0, 2.0);
}

void motionHall()
{
    const std::string id = "reverb.motion-hall";
    checkTank ({ id, { 3.46, 3.26, 3.05, 2.83, 2.43, 1.86, 1.50 }, 130.0 });
    double last = 0.0; const double most[3] { 80.0, 130.0, 230.0 };
    for (int size = 0; size < 3; ++size)
    {
        Unit u (id); u.wet().set ("predelay", 0).set ("size", size);
        const double t = dense (u.impulse (0.6).l, 48000.0);
        between (id + ": dense after in size " + std::to_string (size) + ", ms", t, last, most[size]);
        last = t;
    }
    for (double db : { -6.0, 6.0 })
    {
        Unit u (id); u.wet().set ("lowgain", db);
        const Pair h = u.impulse (9.0);
        share (id + ": bass (63 to 100 Hz) against 1 kHz, Low Gain " + std::to_string ((int) db), bandDecay (h, 80.0) / bandDecay (h, 1000.0), std::exp2 (db / 6.0), 0.15);
    }
    {
        // Held for a minute.
        Unit u (id); u.wet().reset();
        u.run (noise (2.0, 48000.0, 0.1));
        u.set ("hold", 1);
        u.run (Signal (24000, 0.0));
        const Pair a = u.run (Signal (48000, 0.0));
        for (int i = 0; i < 58; ++i) u.run (Signal (48000, 0.0));
        const Pair b = u.run (Signal (48000, 0.0));
        close (id + ": Infinite, level after a minute, dB", powerDb (energy (b, 0, 1) / energy (a, 0, 1)), 0.0, 0.5);
        const Pair c = u.run (noise (1.0, 48000.0, 0.3));
        close (id + ": Infinite, nothing gets in, dB", powerDb (energy (c, 0, 1) / energy (a, 0, 1)), 0.0, 0.5);
    }
    double peak[2];
    for (int k = 0; k < 2; ++k)
    {
        Unit u (id); u.wet().set ("decay", 20).set ("motion", k == 0 ? 0 : 35).set ("damping", 16000).set ("highcut", 20000);
        const Pair h = u.impulse (8.0);
        peak[k] = flatness (h.l, 48000.0, 1.5, 5.0).peak;
    }
    between (id + ": highest resonance at 20 s, moving against still, dB", peak[1] - peak[0], -20.0, -1.5);
}

void bigSpace()
{
    const std::string id = "reverb.big-space";
    const Pair h = checkTank ({ id, { 5.17, 4.83, 4.40, 3.75, 2.73, 1.90, 1.55 }, 270.0 });
    // From 10 ms after the first arrival on; it comes at 74 ms, with the shortest pre-delay.
    between (id + ": largest 1 ms step, 85 to 165 ms, dB", step (h, 0.085, 0.165), -20.0, 6.0);
    Unit open (id), ducked (id);
    open.wet(); ducked.wet().set ("ducking", 100); open.reset(); ducked.reset();
    const Signal in = sine (4.0, 48000.0, 440.0, fromDb (-20.0), 2.0);
    const Pair a = open.run (in), b = ducked.run (in);
    const auto down = [&] (double from, double to) { return powerDb (energy (b, from, to) / energy (a, from, to)); };
    close (id + ": Ducking 100 while playing, dB", down (1.0, 1.9), -20.0, 2.0);
    double t = 2.0;
    while (t < 3.5 && down (t, t + 0.01) < -20.0 * std::exp (-1.0)) t += 0.005;
    share (id + ": 63 % of the way back after, ms", 1000.0 * (t - 2.0), 350.0, 0.20);
}

void longSpace()
{
    const std::string id = "reverb.long-space";
    const Pair h = checkTank ({ id, { 3.34, 3.18, 2.99, 2.72, 2.20, 1.62, 1.31 }, 240.0 });
    between (id + ": largest 1 ms step, 90 to 170 ms, dB", step (h, 0.090, 0.170), -20.0, 6.0); // the first arrival is at 78 ms
    const Build b = buildUp (h, 0.02);
    share (id + ": half of the largest energy after, ms", b.half, 101.0, 0.20);
    share (id + ": largest energy after, ms", b.peak, 126.0, 0.20);
}

void orbitHall()
{
    const std::string id = "reverb.orbit-hall";
    checkTank ({ id, { 3.44, 3.33, 3.17, 2.92, 2.40, 1.79, 1.46 }, 160.0 });
    close (id + ": pitch swing of one read at 0.45 Hz and 1.35 ms, cents", swing (0.45, 1.35), 6.6, 1.32);
    Unit u (id); u.wet().set ("decay", 6.0); u.reset();
    const Pair p = u.run (sine (5.0, 48000.0, 1000.0, 0.3, 1.0));
    // 2.2 s apart, one turn of the readers, so that both windows see the same motion.
    share (id + ": width of a tone 2.7 s after it against 0.5 s", lineWidth (p, 1.3, 65536, 1000.0, 60.0) / lineWidth (p, 1.3 + 1.0 / 0.45, 65536, 1000.0, 60.0), 1.0, 0.15);
    // The image of a steady tone circles: strongest line in what the sides differ by.
    Unit v (id); v.wet().set ("modulation", 0).set ("orbit", 100); v.reset();
    const Pair q = v.run (sine (28.0, 48000.0, 500.0, 0.2));
    const auto a = envelope (q.l, 48000.0, 500.0, 8.0, 4800), b = envelope (q.r, 48000.0, 500.0, 8.0, 4800);
    double best = 0.0, at = 0.0;
    for (double hz = 0.2; hz < 1.2; hz += 0.001)
    {
        Complex s = 0.0; double mean = 0.0; const size_t from = 60, n = a.size() - from;
        for (size_t i = from; i < a.size(); ++i) mean += (std::norm (a[i]) - std::norm (b[i])) / (double) n;
        for (size_t i = from; i < a.size(); ++i) s += (std::norm (a[i]) - std::norm (b[i]) - mean) * (0.5 - 0.5 * std::cos (2.0 * kPi * (double) (i - from) / (double) n)) * std::polar (1.0, -2.0 * kPi * hz * 0.1 * (double) i);
        if (std::abs (s) > best) { best = std::abs (s); at = hz; }
    }
    share (id + ": the image circles at, Hz", at, 0.45, 0.02);
}

void skyWash()
{
    const std::string id = "reverb.sky-wash";
    checkTank ({ id, { 8.29, 8.09, 7.69, 6.78, 5.11, 3.64, 3.01 }, 430.0, 0.0, 0.2, true });
    {
        Unit u (id); u.wet().set ("highcut", 20000);
        const Build b = buildUp (u.impulse (12.0), 0.05);
        share (id + ": within 10 dB of the loudest after, ms", b.tenth, 110.0, 0.20);
        share (id + ": within 3 dB, ms", b.half, 240.0, 0.20);
        share (id + ": half of all energy, ms", b.energyHalf, 618.0, 0.20);
    }
    {
        Unit u (id); u.wet().set ("decay", 30);
        const Pair h = u.impulse (20.0);
        share (id + ": decay at 1 kHz with Decay 30, s", bandDecay (h, 1000.0, -8.0, -30.0), u.fx().readout (3), 0.10);
        share (id + ": and at 250 Hz, s", bandDecay (h, 250.0, -8.0, -30.0), 30.0, 0.10);
    }
    // With Diffusion at 0 the row of all-passes is a plain delay that moves. When the
    // first echo of a pulse comes, on either side, tells where the oscillators stand.
    for (double spread : { 0.0, 5.0, 10.0 })
    {
        const double rate = 1.0; Complex l = 0.0, r = 0.0;
        for (int k = 0; k < 8; ++k)
        {
            Unit u (id, 48000.0, 480); u.wet().set ("diffusion", 0).set ("modulation", 0).set ("speedrate", rate).set ("intensity", 100).set ("spread", spread).set ("decay", 8.0).set ("highcut", 20000);
            u.reset();
            Signal in ((size_t) (48000 * (0.80 + 0.125 * k)), 0.0);
            const auto at = (size_t) (6000 * k + 480); in[at] = 0.5;
            const Pair h = u.run (in);
            const double when = 1000.0 * (double) at / 48000.0, turn = 2.0 * kPi * rate * 0.125 * k;
            l += (largest (h.l, 48000.0, when + 592.0, when + 599.0).ms - when) * std::polar (1.0, -turn);
            r += (largest (h.r, 48000.0, when + 596.0, when + 603.0).ms - when) * std::polar (1.0, -turn);
        }
        close (id + ": right against left at Spread " + std::to_string ((int) spread) + ", degrees", std::abs (std::arg (r * std::conj (l))) * 180.0 / kPi, 18.0 * spread, 2.0);
    }
}
} // namespace

int main()
{
    openHall(); mellowHall(); swirlHall(); motionHall(); bigSpace(); longSpace(); orbitHall(); skyWash();
    return finish();
}
