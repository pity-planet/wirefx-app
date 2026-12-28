// The enclosed spaces against the numbers of their specification.
#include "ReverbTestTools.h"
#include "../Source/dsp/effects/reverb/Networks.h"

using namespace reverbtest;

namespace
{
void arrivals (const std::string& id, const std::string& what, const Signal& h, std::initializer_list<double> times, double wait = 0.0)
{
    for (double ms : times) { char text[64]; std::snprintf (text, sizeof text, " at %.2f ms", ms); close (id + ": " + what + text, arrival (h, 48000.0, ms + wait) - wait, ms, 0.05); }
}
double ratio (const Pair& h, double at) { return powerDb (energy (h, 0.0, at) / energy (h, at, 99.0)); }

void warmRoom()
{
    const std::string id = "reverb.warm-room";
    checkTank ({ id, { 0.50, 0.47, 0.45, 0.43, 0.38, 0.31, 0.26 }, 45.0, 0.0, 0.5, false, [] (Unit&) {}, -10.0, -40.0 });
    checkTank ({ id, { 0.99, 0.94, 0.90, 0.85, 0.75, 0.61, 0.53 }, 0.0, 0.0, 0.5, false, [] (Unit& u) { u.set ("size", 1).set ("time", 0.9); } });
    {
        // Two receivers 0.25 m apart hear the same bass and different treble; in a diffuse
        // field the sides go together as sin (kd) / kd. Over the whole band the number depends
        // on what lies below hearing, and there the room must have nothing: an offset at the
        // input may not fill it.
        for (int size = 0; size < 2; ++size)
        {
            Unit r (id); r.wet().set ("size", size).set ("time", size == 0 ? 0.45 : 0.9);
            const Pair h = r.impulse (1.5);
            const auto sides = [&h] (double hz) { return correlation ({ octave (h.l, 48000.0, hz), octave (h.r, 48000.0, hz), 48000.0 }, 0.05, 0.6); };
            const std::string which = size == 0 ? ": small" : ": large";
            close (id + which + ", the sides at 125 Hz", sides (125.0), 0.95, 0.12); close (id + which + ", at 250 Hz", sides (250.0), 0.80, 0.30); close (id + which + ", at 2 kHz", sides (2000.0), 0.0, 0.2);
        }
        for (const char* room : { "reverb.warm-room", "reverb.two-spaces" })
        {
            Unit r (room); r.wet(); if (std::string (room) == id) r.set ("time", 10); else r.set ("time1", 10).set ("level2", 0);
            r.reset();
            const Pair p = r.run (Signal (48000 * 4, 0.2));
            double top = 0.0; for (double v : p.l) top = std::max (top, std::abs (v));
            between (std::string (room) + ": Time 10 s, an offset of 0.2 at the input, largest sample", top, 0.0, 1.0);
        }
    }
    Unit u (id); u.wet().set ("moddepth", 0);
    arrivals (id, "small, left,", u.impulse (0.05).l, { 2.91, 3.81, 4.99, 6.04, 7.48, 8.60 });
    u.set ("size", 1);
    arrivals (id, "large, left,", u.impulse (0.05).l, { 2.59, 4.48, 8.18, 9.72, 12.48, 14.74 });
    checkDucker (id);
}

void offMic()
{
    const std::string id = "reverb.off-mic";
    // The reflections hold most of the energy, so the tail is looked at below them.
    const Pair h = checkTank ({ id, { 0.60, 0.60, 0.60, 0.59, 0.58, 0.53, 0.47 }, 60.0, 0.0, 0.2, false, [] (Unit&) {}, -15.0, -45.0 });
    between (id + ": first 50 ms against the rest, dB", ratio (h, 0.05), 7.0, 12.0);
    arrivals (id, "left,", h.l, { 2.60, 8.29, 10.16, 15.00, 15.89, 19.07 });
    arrivals (id, "right,", h.r, { 2.51, 8.09, 12.25, 12.77, 14.73, 18.76 });
    checkDucker (id);
}

void motionRoom()
{
    const std::string id = "reverb.motion-room";
    checkTank ({ id, { 0.86, 0.83, 0.80, 0.78, 0.72, 0.62, 0.53 }, 90.0, 0.0, 0.2, false, [] (Unit&) {}, -10.0, -40.0 });
    Unit u (id); u.wet().set ("motrate", 0.02).set ("highcut", 20000); // the walls start where they were drawn and hardly move in 15 ms
    arrivals (id, "left,", u.impulse (0.05).l, { 3.06, 4.32, 8.02, 9.55, 10.33, 12.07 });
    // And they do move: the same reflection, looked at for 40 s.
    Unit v (id); v.wet().set ("motrate", 1.0).set ("highcut", 20000); v.reset();
    double lo = 1.0e9, hi = 0.0;
    for (int k = 0; k < 40; ++k) { Signal x (24000, 0.0); x[0] = 0.5; const double t = largest (v.run (x).l, 48000.0, 2.6, 3.6).ms; lo = std::min (lo, t); hi = std::max (hi, t); }
    between (id + ": travel of one reflection, ms", hi - lo, 0.1, 0.7); // two walls' worth of 6 cm, there and back
    Pair by[2];
    for (int k = 0; k < 2; ++k) { Unit w (id); w.wet().set ("early", 100 * k); by[k] = w.impulse (1.5); }
    between (id + ": EarlyReflc 0 against 100, first 25 ms, dB", powerDb (energy (by[0], 0.0, 0.025) / energy (by[1], 0.0, 0.025)), -1.0e3, -40.0);
    close (id + ": and after 100 ms, dB", powerDb (energy (by[0], 0.1, 1.5) / energy (by[1], 0.1, 1.5)), 0.0, 0.5);
}

void nearAir()
{
    const std::string id = "reverb.near-air";
    const Pair h = checkTank ({ id, { 0.35, 0.35, 0.35, 0.34, 0.33, 0.30, 0.27 }, 70.0, 0.0, 0.2, false, [] (Unit& u) { u.set ("shape", 0); }, -10.0, -40.0 });
    const Signal n = noise (4.0, 48000.0, 0.1);
    double loud[3];
    for (int k = 0; k < 3; ++k)
    {
        Unit u (id); u.wet().set ("shape", 100 * (k - 1));
        const double r = ratio (u.impulse (1.0), 0.03);
        if (k == 0) between (id + ": Shape -100, before against after 30 ms, dB", r, 20.0, 1.0e3);
        else if (k == 1) close (id + ": Shape 0, before against after 30 ms, dB", r, 0.0, 1.5);
        else between (id + ": Shape +100, before against after 30 ms, dB", r, -100.0, -10.0);
        u.reset();
        const Pair p = u.run (n);
        loud[k] = powerDb (energy (p, 1.0, 4.0));
    }
    between (id + ": loudness over the range of Shape, dB", std::max ({ loud[0], loud[1], loud[2] }) - std::min ({ loud[0], loud[1], loud[2] }), 0.0, 1.0);
    for (int size : { 0, 2 })
        checkTank ({ id, size == 0 ? std::array<double, 7> { 0.28, 0.28, 0.28, 0.27, 0.26, 0.24, 0.21 } : std::array<double, 7> { 0.42, 0.42, 0.42, 0.41, 0.39, 0.36, 0.32 }, 0.0, 0.0, 0.2, false,
                     [size] (Unit& u) { u.set ("size", size).set ("shape", 100); }, -10.0, -40.0, false });
}

void echoChamber()
{
    const std::string id = "reverb.echo-chamber";
    const Pair h = checkTank ({ id, { 0.94, 1.01, 1.06, 1.06, 0.99, 0.85, 0.72 }, 200.0, 0.0, 0.2, false, [] (Unit&) {}, -15.0, -45.0 });
    between (id + ": first 80 ms against the rest, dB", ratio (h, 0.10), 6.0, 10.0);  // 20 ms of pre-delay on top
    Unit u (id); u.wet().set ("highcut", 20000);
    arrivals (id, "left,", u.impulse (0.06).l, { 2.02, 4.57, 5.81, 6.60 }, 20.0); // the sixth wall, 8.28, falls together with an edge at 8.30
}

void stairwell()
{
    const std::string id = "reverb.stairwell";
    const Pair h = checkTank ({ id, { 2.80, 2.71, 2.61, 2.47, 2.18, 1.73, 1.43 }, 140.0 });
    arrivals (id, "end walls, left,", h.l, { 17.49, 58.30 }, 20.0);
    // The two groups of lines fade together, wherever the sound starts.
    using namespace mr::reverb;
    static constexpr LineSet<12, 0> lines { { 349, 419, 479, 557, 653, 787, 967, 1151, 3499, 4253, 5039, 5953 }, {}, {} };
    double t[2];
    for (int group = 0; group < 2; ++group)
    {
        LineNetwork<12, 0, CoupledMix<8, 4>> net; net.prepare (48000.0, 5953, 1.0); net.mix.angle (0.6);
        Primes primes; net.design (lines, Plan ({ 2.6, 1.1, 250.0, 0.5, 4000.0 }, 48000.0, 1.0), primes, true);
        Pair p { Signal (48000 * 3), Signal (48000 * 3), 48000.0 };
        for (size_t i = 0; i < p.size(); ++i)
        {
            alignas (32) float in[16] {}, v[16];
            if (i == 0) for (int k = group * 8; k < 8 + group * 4; ++k) in[k] = k % 2 ? -0.3f : 0.3f;
            net.process (in, v);
            float l, r; spreadOut<12> (v, l, r); p.l[i] = l; p.r[i] = r;
        }
        t[group] = bandDecay (p, 1000.0);
    }
    share (id + ": decay at 1 kHz, started in the long lines against the short ones", t[1] / t[0], 1.0, 0.05);
}

void tiledBath()
{
    const std::string id = "reverb.tiled-bath";
    const Pair h = checkTank ({ id, { 0.71, 0.77, 0.84, 0.88, 0.89, 0.86, 0.82 }, 130.0, 0.0, 0.2, false, [] (Unit& u) { u.set ("highcut", 20000); }, -15.0, -45.0 });
    // Peaks that stand by themselves and are less than 12 dB below the largest one.
    double top = 0.0; int count = 0;
    const size_t from = 960 + 60, to = 960 + 576;
    for (size_t i = from; i < to; ++i) top = std::max (top, std::abs (h.l[i]));
    for (size_t i = from; i < to; ++i)
    {
        bool largestNear = std::abs (h.l[i]) > 0.25 * top;
        for (size_t j = i - 4; j <= i + 4 && largestNear; ++j) largestNear = std::abs (h.l[j]) <= std::abs (h.l[i]);
        count += largestNear;
    }
    between (id + ": separate peaks in the first 12 ms", count, 12, 40);
    between (id + ": decay at 8 kHz against 1 kHz", bandDecay (h, 8000.0, -15.0, -45.0) / bandDecay (h, 1000.0, -15.0, -45.0), 0.8, 1.2);
}

void deepCavern()
{
    const std::string id = "reverb.deep-cavern";
    // Near part narrow, deep part wide: the sides belong together at first and drift apart.
    const Pair h = checkTank ({ id, { 7.44, 6.67, 5.71, 4.45, 3.06, 2.26, 1.99 }, 300.0, 0.0, 0.8, true });
    between (id + ": correlation of the sides, 4 to 6 s", std::abs (correlation (h, 4.0, 6.0)), 0.0, 0.2);
    const double first = bandDecay (h, 1000.0, -0.5, -10.0), last = bandDecay (h, 1000.0, -25.0, -50.0);
    between (id + ": first slope against the last at 1 kHz", last / first, 2.0, 6.0);
    using namespace mr::reverb;
    static constexpr LineSet<16, 0> lines { { 1531, 1721, 1901, 2081, 2333, 2677, 3109, 3511, 4783, 5347, 5839, 6343, 7057, 8069, 9277, 10427 }, {}, {} };
    LineNetwork<16, 0, CoupledMix<8, 8>> net; net.prepare (48000.0, 10427, 1.0); net.mix.angle (0.16);
    Primes primes; const Plan deep ({ 6.5, 1.35, 250.0, 0.3, 2200.0 }, 48000.0, 1.0);
    net.design (lines, Plan ({ 1.6, 1.2, 250.0, 0.4, 3000.0 }, 48000.0, 1.0), primes, true, 0.0, 0.0, &deep, 8);
    Pair p { Signal (48000), Signal (48000), 48000.0 };
    for (size_t i = 0; i < p.size(); ++i)
    {
        alignas (32) float in[16] {}, v[16];
        if (i == 0) for (int k = 0; k < 8; ++k) in[k] = k % 2 ? -0.35f : 0.35f;
        net.process (in, v);
        float l, r; spreadOut<8> (v + 8, l, r); p.l[i] = l; p.r[i] = r;
    }
    between (id + ": the deep part alone is loudest after, ms", buildUp (p, 0.05).peak, 150.0, 350.0);
}

void smallSpace()
{
    const std::string id = "reverb.small-space";
    checkTank ({ id, { 0.62, 0.61, 0.59, 0.57, 0.49, 0.39, 0.33 }, 100.0, 0.0, 0.2, false, [] (Unit&) {}, -10.0, -40.0 });
    Unit u (id); u.wet();
    const Pair h = u.impulse (1.5);
    Signal sum = h.l;
    const double times[8] { 3.1, 5.9, 8.3, 11.9, 14.2, 18.7, 23.1, 28.9 };
    for (int k = 0; k < 8; ++k) arrivals (id, k % 2 ? "right," : "left,", k % 2 ? h.r : h.l, { times[k] });
    // Below 120 Hz both sides carry the same.
    u.reset();
    Pair p = u.run (noise (6.0, 48000.0, 0.1));
    for (Signal* s : { &p.l, &p.r }) for (double q : { 0.541196, 1.306563, 0.541196, 1.306563 }) Biquad::make (Biquad::low, 48000.0, 100.0, q).run (*s);
    between (id + ": correlation of the sides below 120 Hz", correlation (p, 0.5, 6.0), 0.95, 1.0);
}
} // namespace

int main()
{
    warmRoom(); offMic(); motionRoom(); nearAir(); echoChamber(); stairwell(); tiledBath(); deepCavern(); smallSpace();
    return finish();
}
