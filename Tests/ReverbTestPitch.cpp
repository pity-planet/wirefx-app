// The reverbs with pitch voices against equal temperament and the numbers of their
// specification.
#include "ReverbTestTools.h"
#include "../Source/dsp/effects/reverb/Networks.h"
#include "../Source/dsp/effects/reverb/PitchVoice.h"

using namespace reverbtest;

namespace
{
// Pitch of a voice on a steady tone, from the mean turn of the phase over a time much
// shorter than a window: whatever the splices do, this is what the ear follows.
double sungBy (mr::reverb::PitchVoice& voice, double hz, double expected, double seconds)
{
    Signal out;
    for (int i = 0; i < (int) (48000 * seconds); ++i) out.push_back (voice.process ((float) (0.3 * std::sin (2.0 * reverbtest::kPi * hz * i / 48000.0))));
    const auto e = envelope (out, 48000.0, expected, 40.0, 48);
    Complex turn = 0.0;
    for (size_t i = 400; i < e.size(); ++i) turn += e[i] * std::conj (e[i - 1]);
    return expected + std::arg (turn) / (2.0 * reverbtest::kPi) * 1000.0;
}
void accuracy (const std::string& what, const mr::reverb::PitchVoice::Shape& shape, double hz, std::initializer_list<double> steps)
{
    for (double st : steps)
    {
        mr::reverb::PitchVoice v; v.prepare (48000.0, shape, 4.2, 77); v.tune (mr::reverb::PitchVoice::ratioOf (st), 9000.0);
        const double want = hz * std::exp2 (st / 12.0);
        char text[80]; std::snprintf (text, sizeof text, "%s: %.0f Hz by %+.1f semitones, cents off", what.c_str(), hz, st);
        close (text, cents (sungBy (v, hz, want, 6.0), want), 0.0, 3.0);
    }
}
// Level of a tone and its neighbourhood in a stretch of both sides.
double levelAt (const Pair& p, double start, double hz) { return powerDb (std::pow (10.0, 0.1 * toneDb (p.l, p.fs, start, 16384, hz, 0.02)) + std::pow (10.0, 0.1 * toneDb (p.r, p.fs, start, 16384, hz, 0.02))); }

// A burst of noise, then silence: the level must never rise again.
void settles (const std::string& what, Unit& u, double from, double to)
{
    u.reset(); u.run (noise (1.0, 48000.0, 0.1));
    const Pair p = u.run (Signal ((size_t) (48000 * to), 0.0));
    const double e1 = energy (p, from, from + 1.0), e2 = energy (p, to - 1.0, to);
    double top = 0.0, last = 0.0;
    for (double t = from; t + 1.0 <= to; t += 0.5) { const double e = powerDb (energy (p, t, t + 1.0)); if (t > from) top = std::max (top, e - last); last = e; }
    between (what + ": level from " + std::to_string ((int) from) + " to " + std::to_string ((int) to) + " s, dB", powerDb (e2 / e1), -400.0, 0.0);
    between (what + ": largest rise from second to second, dB", top, -100.0, 0.5);
}

void twinVoice()
{
    const std::string id = "reverb.twin-voice";
    checkTank ({ id, { 3.64, 3.58, 3.51, 3.41, 3.16, 2.66, 2.18 }, 260.0 });
    {
        // The first thing that comes back shifted: one voice at a time on a burst of 440 Hz.
        const double want[2] { 880.0, 440.0 * std::exp2 (7.0 / 12.0) };
        for (int k = 0; k < 2; ++k)
        {
            Unit u (id); u.wet().set ("pitch1", k == 0 ? 12 : 7).set ("level1", 100).set ("level2", 0).set ("moddepth", 0).set ("predelay", 0); u.reset();
            const Pair p = u.run (sine (2.2, 48000.0, 440.0, 0.3, 0.5));
            const auto e = envelope (p.l, 48000.0, want[k], 25.0, 48);
            Complex turn = 0.0; for (size_t i = 350; i < 900; ++i) turn += e[i] * std::conj (e[i - 1]);
            close (id + ": 440 Hz comes back at, cents from " + std::to_string (want[k]).substr (0, 6), 1200.0 * std::log2 (1.0 + std::arg (turn) / (2.0 * reverbtest::kPi) * 1000.0 / want[k]), 0.0, 5.0);
        }
    }
    {
        Unit a (id), b (id);
        a.wet().set ("level1", 0).set ("level2", 0); b.wet().set ("level1", 0).set ("level2", 0).set ("pitch1", -9).set ("pitch2", 20);
        const Pair x = a.impulse (2.0), y = b.impulse (2.0); double d = 0.0, e = 0.0;
        for (size_t i = 0; i < x.size(); ++i) { d += (x.l[i] - y.l[i]) * (x.l[i] - y.l[i]); e += x.l[i] * x.l[i]; }
        between (id + ": both levels 0, the voices are not there, dB", powerDb (d / e), -400.0, -100.0);
    }
    for (double t : { 3.5, 10.0 }) for (const auto& [p1, p2] : { std::pair { 0.0, 0.0 }, std::pair { 7.0, -7.0 }, std::pair { -12.0, 12.0 }, std::pair { 0.1, -0.1 } })
    {
        Unit u (id); u.wet().set ("time", t).set ("pitch1", p1).set ("pitch2", p2).set ("level1", 100).set ("level2", 100).set ("lowdamp", -50).set ("highdamp", -50);
        char text[96]; std::snprintf (text, sizeof text, "%s: both voices at full, Time %.1f, %+.1f and %+.1f", id.c_str(), t, p1, p2);
        settles (text, u, 4.0, 10.0);
    }
    checkDucker (id);
}

void halo()
{
    const std::string id = "reverb.halo";
    checkTank ({ id, { 5.00, 4.99, 4.94, 4.79, 4.32, 3.48, 2.80 }, 250.0, 0.0, 0.2, false, [] (Unit& u) { u.set ("feedback", 0).set ("intensity", 0); } });
    // Four readers with random starts and two that look for a place: both sing in tune.
    accuracy (id + ", Sheen", { 4, 140.0, 0.0, 35.0 }, 440.0, { 12.0, 7.0, -12.0, 0.1 });
    accuracy (id + ", Luster", { 2, 45.0, 10.0, 0.0 }, 440.0, { 12.0, 7.0, -12.0, 0.1 });
    for (int type = 0; type < 2; ++type)
    {
        // The tank itself. With the long windows and all-passes of Sheen every step takes
        // a third of a second longer, so it is looked at a second later.
        Unit u (id); u.wet().set ("feedback", 60).set ("type", type).set ("intensity", 0); u.reset();
        const Pair p = u.run (sine (4.0, 48000.0, 220.0, 0.3, 0.4));
        // Four looks a tenth of a second apart: single resonances come and go.
        const auto mean = [&] (double hz) { double e = 0.0; for (int k = 0; k < 4; ++k) e += std::pow (10.0, 0.1 * levelAt (p, 1.10 + type + 0.1 * k, hz)); return powerDb (e); };
        const double a = mean (220.0), b = mean (440.0), c = mean (880.0), d = mean (1760.0);
        const std::string t = type == 0 ? ", Luster" : ", Sheen";
        std::printf ("      %s: 220, 440, 880, 1760 Hz after the note: 0, %.1f, %.1f, %.1f dB\n", t.c_str() + 2, b - a, c - a, d - a);
        between (id + t + ": from 440 to 880 Hz, dB", c - b, -12.0, -4.0);
        between (id + t + ": from 880 to 1760 Hz, dB", d - c, -12.0, -4.0);
    }
    {
        double at[2];
        for (int type = 0; type < 2; ++type)
        {
            Unit u (id); u.wet().set ("feedback", 0).set ("intensity", 100).set ("type", type).set ("predelay", 0).set ("motion", 0); u.reset();
            const Pair p = u.run (sine (2.0, 48000.0, 440.0, 0.3, 0.1));
            const auto l = envelope (p.l, 48000.0, 880.0, 15.0, 480), r = envelope (p.r, 48000.0, 880.0, 15.0, 480);
            // Loudness over a quarter of a second, or a chance beat decides.
            double top = 0.0; at[type] = 0.0;
            for (size_t i = 12; i + 12 < l.size(); ++i) { double e = 0.0; for (size_t k = i - 12; k < i + 12; ++k) e += std::norm (l[k]) + std::norm (r[k]); if (e > top) { top = e; at[type] = 10.0 * (double) i; } }
        }
        between (id + ": the octave is loudest later with Sheen by, ms", at[1] - at[0], 120.0, 700.0);
    }
    for (const auto& [p1, p2] : { std::pair { 12.0, 12.0 }, std::pair { 0.0, 0.0 }, std::pair { 7.0, -7.0 } })
    {
        Unit u (id); u.wet().set ("feedback", 100).set ("decay", 45).set ("damping", 16000).set ("pitch1", p1).set ("pitch2", p2);
        char text[96]; std::snprintf (text, sizeof text, "%s: Feedback 100, Decay 45, %+.0f and %+.0f", id.c_str(), p1, p2);
        settles (text, u, 2.0, 14.0);
    }
    Unit u (id); u.wet().reset(); u.run (noise (2.0, 48000.0, 0.1)); u.set ("hold", 1); u.run (Signal (48000, 0.0));
    const Pair a = u.run (Signal (96000, 0.0));
    for (int i = 0; i < 28; ++i) u.run (Signal (96000, 0.0));
    const Pair b = u.run (Signal (96000, 0.0));
    close (id + ": Infinite, level after a minute, dB", powerDb (energy (b, 0, 2) / energy (a, 0, 2)), 0.0, 0.5);
}

void intervalTank()
{
    const std::string id = "reverb.interval-tank";
    checkTank ({ id, { 4.50, 4.49, 4.45, 4.31, 3.88, 3.13, 2.52 }, 290.0, 0.0, 0.2, false, [] (Unit& u) { u.set ("pitchmix", 0); } });
    accuracy (id, { 2, 60.0, 8.0, 0.0 }, 220.0, { 19.0, 19.2, 12.0, 24.0, -12.0 });
    for (double detune : { 0.0, 20.0 })
    {
        // The knobs themselves: a fifth above the octave and some cents, shifted once on the way in.
        Unit u (id); u.wet().set ("mode", 0).set ("pitch1", 19).set ("pitch2", 19).set ("cents1", detune).set ("cents2", detune).set ("pitchmix", 100).set ("modulation", 0).set ("predelay", 0); u.reset();
        const Pair p = u.run (sine (2.5, 48000.0, 220.0, 0.3, 1.5));
        const double want = 220.0 * std::exp2 (19.0 / 12.0 + detune / 1200.0);
        const auto e = envelope (p.l, 48000.0, want, 25.0, 48);
        Complex turn = 0.0; for (size_t i = 600; i < 1450; ++i) turn += e[i] * std::conj (e[i - 1]);
        close (id + ": 220 Hz, Pitch +19, Cents " + std::to_string ((int) detune) + ", cents off", 1200.0 * std::log2 (1.0 + std::arg (turn) / (2.0 * reverbtest::kPi) * 1000.0 / want), 0.0, 3.0);
    }
    double level[2];
    for (int mode = 0; mode < 2; ++mode)
    {
        Unit u (id); u.wet().set ("mode", mode).set ("pitch1", 12).set ("pitch2", 12).set ("pitchmix", 100); u.reset();
        const Pair p = u.run (sine (3.0, 48000.0, 220.0, 0.3, 0.4));
        level[mode] = levelAt (p, 1.25, 880.0) - levelAt (p, 1.25, 440.0);
    }
    between (id + ": Input, two octaves against one, dB", level[0], -200.0, -40.0);
    between (id + ": Tank, two octaves against one, dB", level[1], -15.0, 6.0);
    for (const auto& [p1, p2] : { std::pair { 12.0, 19.0 }, std::pair { 0.0, 0.0 }, std::pair { 12.0, -12.0 } })
    {
        Unit u (id); u.wet().set ("mode", 1).set ("pitchmix", 100).set ("decay", 20).set ("pitch1", p1).set ("pitch2", p2).set ("tone", 10);
        char text[96]; std::snprintf (text, sizeof text, "%s: Tank at full, Decay 20, %+.0f and %+.0f", id.c_str(), p1, p2);
        settles (text, u, 2.0, 12.0);
    }
}

void octaveHaze()
{
    const std::string id = "reverb.octave-haze";
    checkTank ({ id, { 4.34, 4.51, 4.70, 4.61, 4.03, 3.10, 2.49 }, 280.0, 0.0, 0.2, false, [] (Unit& u) { u.set ("intensity", 0); } });
    Unit u (id); u.wet().reset();
    const Pair p = u.run (sine (3.0, 48000.0, 220.0, 0.3, 0.5));
    const double a = levelAt (p, 1.83, 220.0);
    for (double hz : { 220.0, 440.0, 880.0 })
    {
        close (id + ": partial near " + std::to_string ((int) hz) + " Hz, cents off", cents (centre (p.l, 48000.0, 1.6, 65536, hz, 0.012), hz), 0.0, 5.0);
        if (hz > 400.0) between (id + ": " + std::to_string ((int) hz) + " against 220 Hz 1.5 s after the note, dB", levelAt (p, 1.83, hz) - a, hz > 500.0 ? -24.0 : -10.0, 3.0);
    }
    Unit v (id); v.wet().set ("decay", 20).set ("intensity", 100).set ("tone", 10);
    settles (id + ": Decay 20, Intensity 100", v, 5.0, 12.0);
}

void overtone()
{
    using namespace mr::reverb;
    const std::string id = "reverb.overtone";
    const std::array<double, 7> table { 3.83, 3.88, 3.89, 3.73, 3.23, 2.48, 1.99 };
    // The two tanks alone, without the voice.
    static constexpr TankSet set { { { { 1399, 1619 }, { 631, 757 } } }, { { { 2939, 3217 }, { 1151, 1009 } } }, { 5147, 5431 }, { 4657, 4273 }, 0.6, 0.55, { { { 485, 3792, 1968, 2832, 2256, 686, 1488 }, { 706, 4368, 1776, 2064, 3024, 946, 533 } } } };
    static constexpr DiffuserSet<3> front { { 283, 401, 659 }, { 0.7, 0.7, 0.6 } };
    TankPair pair; pair.prepare (48000.0, set, 1.0, 1.0);
    Diffuser<3> row; row.prepare (48000.0, front, 1.0, false);
    Primes primes; const Plan plan ({ 4.0, 0.95, 250.0, 0.45, 4000.0 }, 48000.0, 1.0);
    row.design (front, plan, primes, true); row.density (front, 1.0, true);
    pair.design (set, plan, primes, true, 0, 0.0);
    Pair h { Signal (48000 * 5), Signal (48000 * 5), 48000.0 };
    for (size_t i = 0; i < h.size(); ++i) { float l = i == 0 ? 1.0f : 0.0f, r = l; row.process (l, r); pair.process (l, r, pair.handover (1), pair.handover (0), l, r); h.l[i] = l; h.r[i] = r; }
    double heard = 0.0; for (size_t b = 0; b < 7; ++b) heard = std::max (heard, std::abs (bandDecay (h, kBand[b]) / table[b] - 1.0));
    between (id + ": voice off, decay of the sound, worst band", heard, 0.0, 0.10);
    between (id + ": voice off, dense after, ms", dense (h.l, 48000.0), 0.0, 280.0);
    const Flat f = flatness (h.l, 48000.0, 0.7, 0.68);
    between (id + ": voice off, spread of the late spectrum, dB", f.spread, 0.0, 7.5); between (id + ": voice off, highest peak, dB", f.peak, 0.0, 15.0);
    between (id + ": voice off, correlation of the sides", std::abs (correlation (h, 0.1, 0.6)), 0.0, 0.2);

    Pair bright, dark, noisy[2];
    for (int pitch = 0; pitch < 2; ++pitch)
    {
        Unit u (id); u.wet().set ("pitch", pitch); u.reset();
        if (pitch == 1) for (int b = 0; b < 7; ++b) share (id + ": display at " + std::to_string ((int) kBand[b]) + " Hz, s", u.fx().readout (b), table[(size_t) b], 0.10);
        (pitch == 1 ? bright : dark) = u.run (sine (3.0, 48000.0, 220.0, 0.3, 0.5));
        // Noise without a top of its own: what is above 3 kHz afterwards, the voice has put there.
        Signal n = noise (3.0, 48000.0, 0.1, 5, 0.3);
        for (double q : { 0.541196, 1.306563, 0.541196, 1.306563 }) Biquad::make (Biquad::low, 48000.0, 1800.0, q).run (n);
        u.reset(); noisy[pitch] = u.run (n);
    }
    between (id + ": Bright, 440 against 220 Hz after 1 s, dB", levelAt (bright, 1.33, 440.0) - levelAt (bright, 1.33, 220.0), -14.0, 0.0);
    between (id + ": Dark, 110 against 220 Hz after 1 s, dB", levelAt (dark, 1.33, 110.0) - levelAt (dark, 1.33, 220.0), -20.0, 3.0);
    const auto top = [] (const Pair& p) { Signal l = p.l; for (double q : { 0.541196, 1.306563 }) Biquad::make (Biquad::high, 48000.0, 3000.0, q).run (l); return powerDb (energy (l, 48000.0, 1.0, 2.5)); };
    between (id + ": Dark against Bright above 3 kHz in the tail, dB", top (noisy[0]) - top (noisy[1]), -60.0, -8.0);
    Unit v (id); v.wet().set ("decay", 15).set ("damping", 0);
    settles (id + ": Decay 15", v, 2.0, 12.0);
}
} // namespace

int main()
{
    twinVoice(); halo(); intervalTank(); octaveHaze(); overtone();
    return finish();
}
