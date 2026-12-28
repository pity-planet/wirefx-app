// The five plain equalisers, Tone Contour and Attack Enhancer. Curves are compared with
// the usual definitions of bells and shelves, written down here a second time, and with
// the numbers of research/specs/filter.json.
#include "FilterTestTools.h"

using namespace filtertest;

namespace
{
// Definitions, u = frequency over centre or corner.
double bellDb (double u, double q, double gain)
{
    const double a = std::pow (10.0, gain / 40.0);
    return db (std::abs (Complex (1.0 - u * u, u * a / q) / Complex (1.0 - u * u, u / (a * q))));
}
double lowShelfDb (double u, double q, double gain)
{
    const double a = std::pow (10.0, gain / 40.0), r = std::sqrt (a) * u / q;
    return db (a * std::abs (Complex (a - u * u, r) / Complex (1.0 - a * u * u, r)));
}
double highShelfDb (double u, double q, double gain) { return lowShelfDb (1.0 / u, q, gain); }
double lowPassDb (double u)  { return -10.0 * std::log10 (1.0 + u * u * u * u); }       // Butterworth, second order
double highPassDb (double u) { return lowPassDb (1.0 / u); }

using Curve = std::function<double (double)>;
double worst (const Response& r, const Curve& want, double lo = 20.0, double hi = 20000.0)
{
    double most = 0.0;
    for (double hz = lo; hz <= hi * 1.0001; hz *= std::pow (2.0, 0.25)) most = std::max (most, std::abs (r.gainDb (hz) - want (hz)));
    return most;
}
void curve (const std::string& name, Subject& u, const Curve& want, double tolerance = 0.25) { between (name + ": worst error 20 Hz to 20 kHz, dB", worst (Response (u), want), 0.0, tolerance); }

void toneThree()
{
    std::puts ("--- filter.eq-tone3");
    Subject u ("filter.eq-tone3");
    curve ("all knobs at 50", u, [] (double) { return 0.0; }, 0.1);
    u.set ("middle", 99.0);
    const Response r (u);
    near ("Middle at 99, 700 Hz, dB", r.gainDb (700.0), 15.0, 0.3);
    near ("Middle at 99, 1.4 kHz, dB", r.gainDb (1400.0), 8.1, 0.3);
    curve ("bass 0, middle 75, treble 99, against the formulas", u.set ("bass", 0.0).set ("middle", 75.0).set ("treble", 99.0),
           [] (double f) { return lowShelfDb (f / 100.0, 0.7071, -15.0) + bellDb (f / 700.0, 0.6, 15.0 * 25.0 / 49.0) + highShelfDb (f / 3000.0, 0.7071, 15.0); });
    near ("Level at 99 against 50, dB", Response (u.set ("level", 99.0)).gainDb (200.0) - Response (u.set ("level", 50.0)).gainDb (200.0), 15.0, 0.05);
    u.set ("bass", 50.0).set ("treble", 50.0).set ("middle", 99.0);
    for (double f : { 100.0, 2500.0 }) share ("Mid Freq: peak at the " + std::string (f < 200.0 ? "lower" : "upper") + " end, Hz", Response (u.set ("midFreq", f)).peak (f * 0.5, f * 2.0).hz, f, 3.0);
}

void quickThree()
{
    std::puts ("--- filter.eq-quick3");
    Subject u ("filter.eq-quick3");
    curve ("flat", u, [] (double) { return 0.0; }, 0.01);
    for (double f : { 125.0, 800.0, 8000.0 })
        for (double g : { 12.0, -12.0 })
        {
            u.set ("midFreq", f).set ("mid", g);
            const Response r (u);
            const std::string at = std::to_string ((int) f) + " Hz, " + (g > 0.0 ? "+12: " : "-12: ");
            near (at + "gain at the centre, dB", r.gainDb (f), g, 0.3);
            near (at + "an octave off, dB", r.gainDb (f * (f > 5000.0 ? 0.5 : 2.0)), g > 0.0 ? 5.1 : -5.1, 0.2);
            between (at + "worst error against the formula, dB", worst (r, [&] (double x) { return bellDb (x / f, 0.8, g); }), 0.0, 0.25);
        }
    curve ("shelves -12 and +9", u.set ("mid", 0.0).set ("low", -12.0).set ("high", 9.0), [] (double f) { return lowShelfDb (f / 150.0, 0.7071, -12.0) + highShelfDb (f / 2500.0, 0.7071, 9.0); });
}

void twinShelf()
{
    std::puts ("--- filter.eq-twinshelf");
    Subject u ("filter.eq-twinshelf");
    u.set ("lowGain", 12.0).set ("lowFreq", 400.0);
    Response r (u);
    near ("low shelf at its corner, dB", r.gainDb (400.0), 6.0, 0.1);
    near ("four octaves below, dB", r.gainDb (25.0), 12.0, 0.1);
    u.set ("lowGain", 0.0).set ("highGain", 12.0).set ("highFreq", 3000.0);
    r = Response (u);
    near ("high shelf at its corner, dB", r.gainDb (3000.0), 6.0, 0.2);
    near ("two octaves above, dB", r.gainDb (12000.0), 11.9, 0.2);
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Subject v ("filter.eq-twinshelf", fs);
        curve ("40 Hz +15 and 12 kHz -15 at " + std::to_string ((int) fs), v.set ("lowGain", 15.0).set ("lowFreq", 40.0).set ("highGain", -15.0).set ("highFreq", 12000.0),
               [] (double f) { return lowShelfDb (f / 40.0, 0.7071, 15.0) + highShelfDb (f / 12000.0, 0.7071, -15.0); });
    }
}

void tripleParametric()
{
    std::puts ("--- filter.eq-param3");
    Subject u ("filter.eq-param3");
    curve ("flat, cuts off", u, [] (double) { return 0.0; }, 0.01);
    const std::pair<const char*, std::array<double, 2>> bands[] { { "low", { 20.0, 500.0 } }, { "mid", { 125.0, 5000.0 } }, { "high", { 500.0, 16000.0 } } };
    for (const auto& [name, range] : bands)
    {
        const std::string gain = std::string (name) + "Gain", freq = std::string (name) + "Freq", q = std::string (name) + "Q";
        for (double f : range)
        {
            u.set (gain, 15.0).set (freq, f);
            near (freq + " " + std::to_string ((int) f) + ": gain at the centre, dB", Response (u).gainDb (f), 15.0, 0.3);
            for (double width : { 0.1, 0.7, 10.0 })
            {
                u.set (q, width).set (gain, -15.0);
                char text[80]; std::snprintf (text, sizeof text, "%s %.0f, Q %.1f, -15 dB", freq.c_str(), f, width);
                curve (text, u, [&] (double x) { return bellDb (x / f, width, -15.0); });
            }
            u.set (q, 0.7);
        }
        u.set (gain, 0.0);
    }
    u.set ("midGain", 12.0).set ("midFreq", 1000.0);
    near ("an octave off the centre at Q 0.7 and +12 dB, dB", Response (u).gainDb (2000.0), 5.7, 0.2);
    curve ("cuts at 80 Hz and 6 kHz", u.set ("midGain", 0.0).set ("lowCut", 80.0).set ("highCut", 6000.0), [] (double f) { return highPassDb (f / 80.0) + lowPassDb (f / 6000.0); }, 0.3);
    // The upper end of the high cut means off; one step below it is a real filter.
    near ("high cut just inside its range, 19 kHz, dB at 19 kHz", Response (u.set ("lowCut", 20.0).set ("highCut", 19000.0)).gainDb (19000.0), -3.0, 0.2);
    near ("back at the end, dB at 19 kHz", Response (u.set ("highCut", 20000.0)).gainDb (19000.0), 0.0, 0.01);
}

void tilt()
{
    std::puts ("--- filter.eq-tilt");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Subject u ("filter.eq-tilt", fs);
        const std::string at = std::to_string ((int) fs) + ": ";
        double off = 0.0;
        for (double pivot : { 150.0, 700.0, 3000.0 }) for (double t : { -6.0, -2.0, 4.0, 6.0 }) off = std::max (off, std::abs (Response (u.set ("center", pivot).set ("tilt", t)).gainDb (pivot)));
        between (at + "gain at the pivot, worst of twelve settings, dB", off, 0.0, 0.05);
        const Response r (u.set ("center", 700.0).set ("tilt", 6.0));
        const double want[] { -5.75, -3.26, 3.26, 5.75 }, place[] { 0.125, 0.5, 2.0, 8.0 };
        for (int i = 0; i < 4; ++i) near (at + "pivot x " + std::to_string (place[i]).substr (0, 5) + ", dB", r.gainDb (700.0 * place[i]), want[i], 0.1);
        near (at + "20 Hz, dB", r.gainDb (20.0), -6.0, 0.2);
        near (at + "20 kHz, dB", r.gainDb (20000.0), 6.0, 0.2);
        const double g = fromDb (6.0);
        double most = worst (Response (u.set ("center", 3000.0)), [g] (double f) { return db (std::abs (Complex (1.0, f / 3000.0 * g) / Complex (1.0, f / 3000.0 / g)) / g); });
        between (at + "pivot 3 kHz: worst error against the formula, dB", most, 0.0, 0.25);
    }
}

void contour()
{
    std::puts ("--- filter.tone-contour");
    Subject u ("filter.tone-contour");
    u.set ("resonance", 100.0);
    struct Row { const char* name; double want[4]; int band; };     // band: the one the manual names, and its sign
    const Row rows[] {
        { "Fat",         {  0.4,  5.0,  0.3, -1.7 },  1 }, { "Presence",    { -1.6,  0.4,  6.0,  1.0 },  2 }, { "Mild",        {  0.0, -0.1, -3.5, -6.7 }, -3 },
        { "Tight",       { -7.4, -0.3,  0.0,  0.0 }, 10 }, { "Enhance",     {  0.0,  0.1,  2.2,  5.6 },  3 },
        { "Resonator 1", {  5.6,  2.4,  0.0,  0.0 }, 20 }, { "Resonator 2", {  3.0,  0.6,  0.0,  0.0 }, 20 }, { "Resonator 3", {  1.2,  2.6,  0.1,  0.0 }, 20 } };
    const double hz[] { 100.0, 500.0, 2500.0, 8000.0 };
    for (int t = 0; t < 8; ++t)
    {
        u.set ("type", t).settle();
        double got[4];
        for (int i = 0; i < 4; ++i)
        {
            // A sine, because the harmonics of Enhance would count as gain in an impulse.
            const Signal out = u.settle().run (sine (28800, 48000.0, hz[i], 0.05)).l;
            got[i] = db (amplitude (out, 14400, 14400, 48000.0, hz[i]) / 0.05);
            near (std::string (rows[t].name) + " at " + std::to_string ((int) hz[i]) + " Hz, dB", got[i], rows[t].want[i], 0.4);
        }
        if (t == 0) yes ("Fat lifts the middle", got[1] > 1.0);
        if (t == 1) yes ("Presence lifts the upper middle", got[2] > 1.0);
        if (t == 2) yes ("Mild takes off the top", got[3] < -1.0);
        if (t == 3) yes ("Tight takes off the lows", got[0] < -1.0);
        if (t == 4) yes ("Enhance lifts the top", got[3] > 1.0);
    }
    u.set ("type", 5).set ("resonance", 0.0);
    between ("Resonator 1 at Resonance 0: largest change, dB", worst (Response (u), [] (double) { return 0.0; }), 0.0, 0.01);
    u.set ("resonance", 50.0);
    curve ("Resonator 1 at Resonance 50, against the formula", u, [] (double f) { return bellDb (f / 110.0, 4.0, 4.5) + bellDb (f / 420.0, 3.0, 2.5); });
    u.set ("resonance", 0.0).set ("low", 50.0).set ("high", -50.0);
    curve ("Low +50, High -50", u, [] (double f) { return lowShelfDb (f / 120.0, 0.7071, 10.0) + highShelfDb (f / 4000.0, 0.7071, -10.0); });
    // Enhance adds the octave of what lies above 3 kHz, at the same level for soft and loud.
    u.set ("low", 0.0).set ("high", 0.0).set ("type", 4);
    for (double level : { -40.0, -10.0 })
    {
        const Signal out = u.settle().run (sine (28800, 48000.0, 6000.0, fromDb (level))).l;
        near ("Enhance: 12 kHz from a 6 kHz tone at " + std::to_string ((int) level) + " dBFS, dB against the band", db (amplitude (out, 14400, 14400, 48000.0, 12000.0)) - level, -26.0, 1.0);
    }
    between ("Enhance: strongest folded harmonic of a 5 kHz tone, dB", aliasDb (u, 5000.0, -12.0), -300.0, -80.0);
    // A change of type while playing: the step from one curve to the other must not click.
    u.set ("type", 0).set ("resonance", 100.0).settle();
    Signal l = sine (24000, 48000.0, 110.0, 0.2), r = l;
    u.run (l.data(), r.data(), 12000);
    u.set ("type", 5);
    u.run (l.data() + 12000, r.data() + 12000, 12000);
    const auto bend = [&l] (size_t from, size_t to) { double most = 0.0; for (size_t i = from; i < to; ++i) most = std::max (most, (double) std::abs (l[i] - 2.0f * l[i - 1] + l[i - 2])); return most; };
    between ("change of type under a 110 Hz tone: sharpest bend against the tone's own", bend (12000, 14400) / std::max (bend (6000, 12000), bend (20000, 24000)), 0.0, 1.3);
}

void enhancer()
{
    std::puts ("--- filter.attack-enhancer");
    Subject u ("filter.attack-enhancer");
    u.set ("low", 100.0).set ("high", 100.0);
    double off = 0.0;
    for (double f : { 40.0, 63.0, 100.0, 400.0, 1000.0, 3000.0, 10000.0 })
    {
        const Signal out = u.settle().run (sine (33600, 48000.0, f, 0.2)).l;
        off = std::max (off, std::abs (db (rms (out, 24000, 9600) / rms (sine (33600, 48000.0, f, 0.2), 24000, 9600))));
    }
    between ("steady tones after 500 ms, 40 Hz to 10 kHz: largest change, dB", off, 0.0, 0.5);

    // Level of a tone burst in short windows against the same burst without boost.
    const auto boost = [&] (double hz, double level, double fromMs, double ms)
    {
        Signal in ((size_t) 24000, 0.0f);
        const Signal tone = sine (24000, 48000.0, hz, fromDb (level));
        for (size_t i = 4800; i < in.size(); ++i) in[i] = tone[i - 4800];
        const Signal out = u.settle().run (in).l;
        const int from = 4800 + (int) (48.0 * fromMs), n = (int) (48.0 * ms);
        return amplitude (out, from, n, 48000.0, hz) / amplitude (in, from, n, 48000.0, hz);
    };
    u.set ("low", 0.0).set ("highFreq", 2500.0);
    double top = 0.0;
    for (double t = 0.0; t < 20.0; t += 0.5) top = std::max (top, boost (5000.0, -10.0, t, 3.0));
    near ("burst at 5 kHz, High 100, High Freq 2.5 kHz: peak boost, dB", db (top), 12.0, 2.0);
    const double soft = [&] { double most = 0.0; for (double t = 0.0; t < 20.0; t += 0.5) most = std::max (most, boost (5000.0, -22.0, t, 3.0)); return most; }();
    near ("the same 12 dB softer: difference, dB", db (soft) - db (top), 0.0, 0.3);     // -22 dBFS is 13 dB over the threshold of Sens 50
    // The added part, not the sum in dB, falls to 37 % within 45 ms.
    const double early = boost (5000.0, -10.0, 4.0, 3.0) - 1.0, late = boost (5000.0, -10.0, 49.0, 3.0) - 1.0;
    near ("boost 45 ms later, share", late / early, 0.37, 0.05);
    // Sens 50 puts the threshold at -35 dBFS.
    double under = 0.0;
    for (double t = 0.0; t < 40.0; t += 2.0) under = std::max (under, std::abs (db (boost (5000.0, -45.0, t, 4.0))));
    between ("notes 10 dB under the threshold: largest change, dB", under, 0.0, 0.5);
    yes ("Sens 100 reaches the same note", db (boost (5000.0, -45.0, 3.0, 4.0) / 1.0) < 0.5 && (u.set ("sens", 100.0), db (boost (5000.0, -45.0, 3.0, 4.0)) > 5.0));
    // The threshold travels from -15 to -55 dBFS.
    const auto most = [&] (double level) { double m = 0.0; for (double t = 0.0; t < 20.0; t += 1.0) m = std::max (m, std::abs (db (boost (5000.0, level, t, 3.0)))); return m; };
    between ("Sens 100, a note at -58 dBFS: change, dB", most (-58.0), 0.0, 0.5);
    between ("  at -51 dBFS", most (-51.0), 1.0, 12.0);
    u.set ("sens", 0.0);
    between ("Sens 0, a note at -17 dBFS: change, dB", most (-17.0), 0.0, 0.5);
    between ("  at -11 dBFS", most (-11.0), 1.0, 12.0);
    u.set ("sens", 50.0);

    // Corners. A 1 kHz burst opens the bands; a faint probe that has been there all along
    // shows what they let through. It dies away with the attack, by e in 45 ms, which the
    // measurement undoes. Two probes an octave apart fix the corner of a Butterworth pair.
    const auto passed = [&] (double hz)
    {
        Signal with = sine (24000, 48000.0, 1000.0, 0.3), probe = sine (24000, 48000.0, hz, 0.0003);
        for (size_t i = 0; i < 9600; ++i) with[i] = 0.0f;
        const Signal without = with;
        for (size_t i = 0; i < with.size(); ++i) with[i] += probe[i];
        const Signal a = u.settle().run (with).l, b = u.settle().run (without).l;
        Signal added (24000);
        for (size_t i = 9600; i < added.size(); ++i) added[i] = (float) (((double) a[i] - b[i] - probe[i]) * std::exp (((double) i - 9600.0) / (0.045 * 48000.0)));
        return amplitude (added, 9600 + 480, 6720, 48000.0, hz);        // 140 ms
    };
    for (double f : { 800.0, 8000.0 })
    {
        u.set ("highFreq", f);
        const double r2 = std::pow (passed (f) / passed (2.0 * f), 2.0);
        share ("High Freq " + std::to_string ((int) f) + ": corner, Hz", f * std::pow ((1.0 - r2) / (r2 - 1.0 / 16.0), 0.25), f, 3.0);
    }
    {
        // The colour in the highs: a second harmonic 14 dB under what the band adds of the tone.
        u.set ("highFreq", 2500.0);
        Signal s = sine (24000, 48000.0, 5000.0, 0.2);
        for (size_t i = 0; i < 9600; ++i) s[i] = 0.0f;
        const Signal out = u.settle().run (s).l;
        const double added = amplitude (out, 9600 + 240, 960, 48000.0, 5000.0) - 0.2, second = amplitude (out, 9600 + 240, 960, 48000.0, 10000.0);
        near ("second harmonic of the added part, dB", db (second / added), -14.0, 1.0);
    }
    u.set ("high", 0.0).set ("low", 100.0);
    for (double f : { 31.5, 125.0 })
    {
        u.set ("lowFreq", f);
        const double r2 = std::pow (passed (2.0 * f) / passed (f), 2.0);
        share ("Low Freq " + std::to_string (f).substr (0, 5) + ": corner, Hz", f / std::pow ((1.0 - r2) / (16.0 * r2 - 1.0), 0.25), f, 3.0);
    }
    u.set ("high", 100.0).set ("low", 0.0).set ("highFreq", 2500.0);
    between ("strongest folded harmonic of a 1 kHz tone, dB", aliasDb (u, 1000.0, -12.0), -300.0, -80.0);
}
} // namespace

int main()
{
    toneThree(); quickThree(); twinShelf(); tripleParametric(); tilt(); contour(); enhancer();
    std::puts ("--- contract");
    for (const char* id : { "filter.eq-tone3", "filter.eq-quick3", "filter.eq-twinshelf", "filter.eq-param3", "filter.eq-tilt", "filter.tone-contour", "filter.attack-enhancer" }) contract (id);
    return finish();
}
