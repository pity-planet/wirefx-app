// The three echoes behind an automatic fade-in: delay.swelldigital, swellbucket and
// swelltape, against the specification, the arithmetic of a converter and our own solved
// bucket brigade.
#include "DelayTestThirdTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;
double steady (Unit& u, double hz, double amp, double of = 1)
{
    u.settle();
    return level (u.run (sine (96000, fs, hz, amp)).l, 60000, 30000, fs, hz * of) - db (amp);
}

// The fade itself is the same in all three: heard in the dry sound.
void swell (const std::string& id)
{
    Unit u (id);
    u.set ("mix", 0).set ("level", 0).set ("swell", 350).settle();
    const auto x = burst ((int) (3 * fs), fs, 1000, 0.25, 9600, (int) (2.5 * fs), 24);
    const auto y = u.run (x).l;
    const auto gain = [&] (double ms) { return rms (y, 9600 + (int) (ms * 48) - 48, 96) / rms (x, 9600 + (int) (ms * 48) - 48, 96); };
    for (double ms : { 87.5, 175.0, 262.5 }) near (id + ": gain " + std::to_string (ms).substr (0, 5) + " ms after the pick", gain (ms), std::pow (ms / 350, 2), 0.05 * std::pow (ms / 350, 2) + 0.004);
    near (id + ": all of it after 350 ms", gain (352), 1, 0.01);
    between (id + ": what is left of the pick, 5 ms after it, dB", db (gain (5)), -400, -30);
    // A louder note 200 ms into the ramp.
    auto two = burst ((int) (2 * fs), fs, 1000, 0.05, 9600, (int) (1.5 * fs), 24);
    const auto second = burst ((int) (2 * fs), fs, 1000, 0.25, 19200, (int) (1.0 * fs), 24);
    for (size_t i = 0; i < two.size(); ++i) two[i] += second[i];
    u.settle(); const auto z = u.run (two).l;
    const auto later = [&] (double ms) { return rms (z, 19200 + (int) (ms * 48) - 48, 96) / rms (two, 19200 + (int) (ms * 48) - 48, 96); };
    between (id + ": a second pick during the ramp: gain 10 ms after it", later (10), 0, 0.02);
    near (id + ": and 175 ms after it", later (175), 0.25, 0.0125);
    // Below the threshold nothing happens.
    u.set ("sens", -20).settle();
    const auto soft = burst (48000, fs, 1000, 0.05, 4800, 40000, 24);
    const auto q = u.run (soft).l;
    double off = 0; for (size_t i = 0; i < q.size(); ++i) off = std::max (off, (double) std::abs (q[i] - soft[i]));
    between (id + ": a note below the threshold passes, largest difference", off, 0, 1e-6);
}

void digital()
{
    std::printf ("--- delay.swelldigital\n");
    const std::string id = "delay.swelldigital";
    swell (id);
    // A lone pulse would be faded away, so it stays below the threshold.
    const auto still = [] (Unit& v) -> Unit& { return v.set ("mix", 100).set ("feedback", 0).set ("sens", -10).set ("level", 0); };
    // One sample alone may fall between two instants of the converter, so it hears a burst.
    for (double rate : { 44100.0, 48000.0, 96000.0 }) near ("450 ms at " + std::to_string ((int) rate) + " Hz, ms", burstRepeatMs (id, 450, 120, [&] (Unit& v) { still (v).set ("highcut", 20000); }, rate), 450, 0.1);
    near ("450 ms with the converter at 6000 Hz, ms", burstRepeatMs (id, 450, 120, [&] (Unit& v) { still (v).set ("highcut", 20000).set ("rate", 6000).set ("bits", 24); }), 450, 0.1);
    near ("450 ms with the converter open, a pulse, ms", firstRepeatMs (id, 450, 120, [&] (Unit& v) { still (v).set ("highcut", 20000).set ("rate", 48000).set ("bits", 24); }), 450, 0.001);
    near ("1 ms, ms", firstRepeatMs (id, 1, 120, [&] (Unit& v) { still (v).set ("time", 1).set ("highcut", 20000).set ("rate", 48000); }), 1, 0.05);
    sameAs400 (id, "time", "note", [] (Unit& v) { v.set ("sens", -10); });

    // Sample and hold at 8 kHz: a tone of 1 kHz has images at 7 and 9 kHz, as strong as sin (x) / x says.
    Unit u (id);
    still (u).set ("highcut", 20000).set ("bits", 24).set ("rate", 8000).set ("time", 100);
    const auto hold = [] (double f, double rate) { const double x = kPi * f / rate, y = kPi * f / 48000; return db (std::sin (x) / x) + 2 * db (std::sin (y) / y); }; // the second: steps of the host
    near ("8 kHz: 1 kHz itself, dB", steady (u, 1000, 0.1), hold (1000, 8000), 0.1);
    near ("8 kHz: image at 7 kHz, dB", steady (u, 1000, 0.1, 7), hold (7000, 8000), 0.3);
    near ("8 kHz: image at 9 kHz, dB", steady (u, 1000, 0.1, 9), hold (9000, 8000), 0.3);
    near ("8 kHz: 5 kHz folds down to 3 kHz, dB", steady (u, 5000, 0.1, 0.6), hold (3000, 8000), 0.3);
    // Rounding: the error is a step over the root of twelve.
    for (double bits : { 6.0, 8.0, 12.0 })
    {
        u.set ("rate", 48000).set ("bits", bits).settle();
        const auto x = noise (96000, 0.3, 9);
        const auto y = u.run (x).l;
        double e = 0; for (int i = 24000; i < 90000; ++i) e += std::pow ((double) y[(size_t) i] - x[(size_t) (i - 4800)], 2);
        near (std::to_string ((int) bits) + " bits: rounding error, dBFS rms", 10 * std::log10 (e / 66000), db (std::exp2 (1 - bits) / std::sqrt (12.0)), 0.3);
    }
    u.set ("bits", 24).settle();
    {
        const auto x = noise (96000, 0.3, 9); const auto y = u.run (x).l;
        double off = 0; for (int i = 4800; i < 96000; ++i) off = std::max (off, (double) std::abs (y[(size_t) i] - x[(size_t) (i - 4800)]));
        between ("24 bits at 48 kHz: largest error, dBFS", db (off), -400, -110);
    }
    // The bits hang below full scale, so headroom moves them.
    for (double head : { 12.0, -12.0 })
    {
        u.set ("bits", 8).set ("headroom", head).settle();
        const auto x = noise (96000, 0.1, 9); const auto y = u.run (x).l;
        double e = 0; for (int i = 24000; i < 90000; ++i) e += std::pow ((double) y[(size_t) i] - x[(size_t) (i - 4800)], 2);
        near ("8 bits, Headroom " + std::to_string ((int) head) + ": rounding error, dBFS rms", 10 * std::log10 (e / 66000), db (std::exp2 (-7.0) / std::sqrt (12.0)) + head, 0.3);
    }
    u.set ("bits", 24).set ("headroom", -18);
    between ("Headroom -18: third harmonic of 500 Hz at -6 dBFS, dB", steady (u, 500, 0.5, 3) - steady (u, 500, 0.5), -25, -8);
    u.set ("headroom", 0);
    between ("Headroom 0: the same, dB", steady (u, 500, 0.5, 3) - steady (u, 500, 0.5), -400, -110);

    // Clock follows the dial: what is stored bends for one pass, 400 to 200 ms by an octave, then it is over.
    still (u.defaults()).set ("time", 400).set ("rate", 48000).set ("highcut", 20000).settle();
    Signal l = sine ((int) (3 * fs), fs, 500, 0.1), r = l;
    u.run (l.data(), r.data(), (int) fs); u.set ("time", 200); u.run (l.data() + (int) fs, r.data() + (int) fs, (int) (2 * fs));
    double top = 0; for (double f : track (l, (int) (1.02 * fs), (int) (0.25 * fs), fs, 900, 480)) top = std::max (top, f);
    between ("400 to 200 ms: highest pitch of what was stored, Hz", top, 900, 1001);
    near ("after one pass the pitch is back, Hz", pitch (l, (int) (1.8 * fs), 24000, fs, 500), 500, 0.05);

    still (u.defaults()).set ("feedback", 100).set ("highcut", 20000).set ("bits", 24).set ("rate", 48000).set ("time", 400).settle();
    const auto first = u.run (burst ((int) fs, fs, 1000, 0.3, 0, 9600, 400)).l;
    Pair last; for (int s = 0; s < 59; ++s) last = u.quiet ((int) fs);
    near ("100 % with an open converter: level after 60 s, dB", db (rms (last.l, 0, 19200) / rms (first, 19200, 19200)), 0, 0.05);
    u.set ("feedback", 50).settle();
    const auto b = u.run (burst (96000, fs, 1000, 0.05, 0, 4800, 400)).l;
    near ("50 %: second repeat against the first, dB", level (b, 38400, 4800, fs, 1000) - level (b, 19200, 4800, fs, 1000), db (0.5), 0.1);
    // A trail that rounding would hold up at the height of a step comes to its end.
    still (u.defaults()).set ("feedback", 90).set ("bits", 6).set ("time", 200).settle();
    u.run (burst ((int) fs, fs, 300, 0.3, 0, 9600, 400));
    for (int s = 0; s < 24; ++s) last = u.quiet ((int) fs);
    between ("6 bits, 90 % feedback: 25 s after the note, peak", peak (last.l), 0, 0);
    still (u.defaults()).set ("moddepth", 100).set ("modrate", 1).set ("rate", 48000).set ("bits", 24).settle();
    const auto y = u.run (sine ((int) (4 * fs), fs, 1000, 0.1)).l;
    top = 0; for (double f : track (y, (int) fs, (int) (2.5 * fs), fs, 1000, 960)) top = std::max (top, f);
    near ("Mod Depth 100, 1 Hz: pitch swing, 4 ms, Hz", top - 1000, 1000 * 2 * kPi * 0.004, 0.8);
}

void bucket()
{
    std::printf ("--- delay.swellbucket\n");
    const std::string id = "delay.swellbucket";
    swell (id);
    const auto still = [] (Unit& v) -> Unit& { return v.set ("mix", 100).set ("feedback", 0).set ("sens", -10).set ("level", 0).set ("moddepth", 0).set ("noise", 0); };
    for (double rate : { 44100.0, 48000.0, 96000.0 }) near ("420 ms at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs (id, 420, 120, still, rate), 420, 0.1);
    for (double ms : { 40.0, 150.0, 1500.0 }) near (std::to_string ((int) ms) + " ms, ms", firstRepeatMs (id, ms, 120, [&] (Unit& v) { still (v).set ("time", ms); }), ms, 0.5);
    sameAs400 (id, "time", "note", [] (Unit& v) { v.set ("sens", -10); });

    // The voice against the solved pedal, same chip, 300 ms, both 300 ms and wet.
    Unit u (id), dusk ("delay.dusk");
    still (u).set ("time", 300).set ("stages", 0);
    dusk.set ("mix", 100).set ("intensity", 0).set ("noise", 0).set ("time", 300);
    const double here = steady (u, 200, 0.02), there = steady (dusk, 200, 0.02);
    double worst = 0;
    for (double f : { 50.0, 80.0, 400.0, 800.0, 1200.0, 1600.0, 2000.0, 2500.0, 3000.0 })
    {
        const double a = steady (u, f, 0.02) - here, b = steady (dusk, f, 0.02) - there;
        std::printf ("      %5.0f Hz: %7.2f dB against %7.2f dB\n", f, a, b);
        worst = std::max (worst, std::abs (a - b));
    }
    between ("response re 200 Hz against delay.dusk, 50 Hz to 3 kHz, largest difference, dB", worst, 0, 2);
    near ("500 Hz passes at, dB", steady (u, 500, 0.02), 0, 0.5);
    near ("loud and soft: 2:1 in, 1:2 out leaves the level straight, dB", steady (u, 500, 0.002) - steady (u, 500, 0.02), 0, 1.0);
    // The chip's own ceiling: third harmonic of 200 Hz rises like the pedal's.
    for (double a : { -12.0, -6.0 }) near ("third harmonic of 200 Hz at " + std::to_string ((int) a) + " dBFS against delay.dusk, dB", steady (u, 200, fromDb (a), 3) - steady (u, 200, fromDb (a)), steady (dusk, 200, fromDb (a), 3) - steady (dusk, 200, fromDb (a)), 6);
    u.set ("headroom", -12);
    const double driven = steady (u, 200, fromDb (-18), 3) - steady (u, 200, fromDb (-18));
    u.set ("headroom", 0);
    near ("Headroom -12: -18 dBFS bend like -6 dBFS, dB", driven, steady (u, 200, fromDb (-6), 3) - steady (u, 200, fromDb (-6)), 0.5);

    // Clock: half the time while the sound is inside gives an octave.
    still (u.defaults()).set ("time", 800).settle();
    Signal l = sine ((int) (2 * fs), fs, 400, 0.1), r = l;
    u.run (l.data(), r.data(), (int) fs); u.set ("time", 400); u.run (l.data() + (int) fs, r.data() + (int) fs, (int) fs);
    near ("800 to 400 ms: pitch of what was in the chain, Hz", pitch (l, (int) (1.1 * fs), 7000, fs, 800), 800, 4);
    // Triangle on the clock: 8 ms and never more than 6 %, so the pitch steps between two values.
    still (u.defaults()).set ("moddepth", 100).set ("modrate", 1).settle();
    const auto y = u.run (sine ((int) (4 * fs), fs, 1000, 0.05)).l;
    double top = 0, low = 1e9; for (double f : track (y, (int) fs, (int) (2.5 * fs), fs, 1000, 1440)) { top = std::max (top, f); low = std::min (low, f); }
    // The chain follows with its own delay: written and read 420 ms apart, the two slopes of 32 ms/s add at most.
    between ("Mod Depth 100, 1 Hz: highest pitch, Hz", top, 1015, 1068); between ("lowest pitch, Hz", low, 936, 985);
    // Bounded where it howls, and nothing below the onset.
    for (double fb : { 100.0, 50.0 })
    {
        still (u.defaults()).set ("feedback", fb).set ("noise", 40).settle();
        u.run (noise ((int) (2 * fs), 0.1, 3));
        Pair late; for (int s = 0; s < 28; ++s) late = u.quiet ((int) fs);
        const double p = db (peak (late.l));
        if (fb > 80) between ("Feedback 100: howls and is held, peak after 30 s, dBFS", p, -30, 6);
        else         between ("Feedback 50: gone after 30 s, peak dBFS", p, -400, -60);
    }
    still (u.defaults()).set ("noise", 100).settle();
    const auto hiss = u.quiet (48000);
    between ("Noise 100: hiss in silence, dBFS rms", db (rms (hiss.l, 24000, 24000)), -90, -40);
    still (u.defaults()).set ("scale", 50).settle();
    const auto two = u.run (pulse (48000, 0.25));
    near ("Time Scale 50 %: right side, ms", centre (two.r, 4800, 12000) / 48, 210, 0.5);
}

void tape()
{
    std::printf ("--- delay.swelltape\n");
    const std::string id = "delay.swelltape";
    swell (id);
    const auto still = [] (Unit& v) -> Unit& { return v.set ("mix", 100).set ("feedback", 0).set ("sens", -10).set ("level", 0).set ("moddepth", 0); };
    for (double rate : { 44100.0, 48000.0, 96000.0 }) near ("390 ms at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs (id, 390, 120, still, rate), 390, 0.2);
    near ("20 ms, ms", firstRepeatMs (id, 20, 120, [&] (Unit& v) { still (v).set ("time", 20); }), 20, 0.2);
    sameAs400 (id, "time", "note", [] (Unit& v) { v.set ("sens", -10); });

    // Losses at the head against reproduce theory, with the two shelves of the machine as formulas.
    Unit u (id);
    still (u).set ("highcut", 20000);
    const auto theory = [] (double f)
    {
        const double wave = 190 * 1000 / f, t = 2 * kPi * 10 / wave, x = kPi * 3 / wave, w = f / 4000, a = std::pow (10.0, 3.0 / 40), q = std::sqrt (0.5);
        const Complex s (0, w), shelf = a * (a * s * s + std::sqrt (a) / q * s + 1.0) / (s * s + std::sqrt (a) / q * s + a);
        const double b = std::pow (10.0, 6.0 / 40); const Complex p (0, f / 6000);
        const Complex body = (p * p + p * (b / 0.5) + 1.0) / (p * p + p / (b * 0.5) + 1.0);
        return -54.6 * 5 / wave + db ((1 - std::exp (-t)) / t) + db (std::sin (x) / x) + db (std::abs (shelf)) + db (std::abs (body));
    };
    double worst = 0;
    for (double f : { 100.0, 1000.0, 2000.0, 4000.0, 7000.0 }) worst = std::max (worst, std::abs (steady (u, f, 0.01) - theory (f)));
    between ("response against reproduce theory and two shelves, 100 Hz to 7 kHz, largest error, dB", worst, 0, 0.5);
    near ("soft curve: third harmonic of 400 Hz at -18 dBFS is 1 %, dB", steady (u, 400, fromDb (-18), 3) - steady (u, 400, fromDb (-18)), -40, 1.5);

    // Wobble: 1 % rms at 100, whatever the time.
    for (double ms : { 390.0, 700.0 })
    {
        still (u.defaults()).set ("moddepth", 100).set ("time", ms).settle();
        const auto w = u.run (sine ((int) (40 * fs), fs, 1000, 0.05)).l;
        const auto hz = track (w, (int) (2 * fs), (int) (37 * fs), fs, 1000, 960);
        double sum = 0; for (double f : hz) sum += std::pow (f / 1000 - 1, 2);
        near ("Mod Depth 100, " + std::to_string ((int) ms) + " ms: pitch error, % rms", 100 * std::sqrt (sum / (double) hz.size()), 1.0, ms == 390.0 ? 0.2 : 0.3);
    }
    // The motor needs 0.8 s: pitch now is speed now over speed when written.
    still (u.defaults()).set ("time", 400).settle();
    Signal l = sine ((int) (5 * fs), fs, 500, 0.1), r = l;
    u.run (l.data(), r.data(), (int) fs); u.set ("time", 200); u.run (l.data() + (int) fs, r.data() + (int) fs, (int) (4 * fs));
    const auto speed = [] (double t) { return t < 0 ? 2.5 : 5.0 - 2.5 * std::exp (-t / 0.8); };
    const auto way = [] (double t) { return t < 0 ? 2.5 * t : 5.0 * t - 2.0 * (1 - std::exp (-t / 0.8)); };
    const auto hz = track (l, (int) fs, (int) (3 * fs), fs, 600, 480);
    double off = 0;
    for (size_t i = 0; i < hz.size(); ++i)
    {
        const double t = (16.0 * (double) (i + 1) + 240 - 8) / fs;
        double a = t - 0.5, b = t;
        for (int k = 0; k < 50; ++k) { const double m = 0.5 * (a + b); (way (t) - way (m) > 1 ? a : b) = m; }
        off = std::max (off, std::abs (hz[i] - 500 * speed (t) / speed (a)));
    }
    between ("400 to 200 ms: pitch against the 0.8 s law all the way, largest error, Hz", off, 0, 4);
    u.defaults().set ("feedback", 100).set ("mix", 100).set ("sens", -10).settle();
    double early = 0, late = 0;
    for (int s = 0; s < 30; ++s) { const double p = peak (u.run (s < 2 ? noise ((int) fs, 0.3, 3) : Signal ((size_t) fs)).l); (s < 4 ? early : late) = std::max (s < 4 ? early : late, p); }
    between ("100 % feedback: later peak against early peak", late / early, 0.001, 1);
}
} // namespace

int main()
{
    digital(); bucket(); tape();
    common ("delay.swelldigital", { .loud = 8.0 });
    common ("delay.swellbucket", { .loud = 8.0, .tiltDb = 1.2 }); // 22 dB down at 3 kHz, on a slope of 60 dB per octave
    common ("delay.swelltape", { .loud = 8.0 });
    return finish();
}
