// The first 42 cabinets, which have no horn, against the equations calculated a second time (CabTestTheory.h),
// at settings the specification has no table for, and the general tests of the
// specification: port model, near field, proximity effect, causality, two microphones.
#include "CabTestTheory.h"

#include "../Source/dsp/effects/cab/Model.h"

using namespace cabtest;

namespace
{
std::vector<double> audible() // 24 per octave from 50 Hz to 10 kHz
{
    std::vector<double> v;
    for (double f = 50.0; f <= 10000.0; f *= std::pow (2.0, 1.0 / 24.0)) v.push_back (f);
    return v;
}

// One microphone set at random; the same position is returned for the theory.
Stand randomStand (Unit& u, const SpecCabinet& c, Random& r)
{
    Stand s;
    const int mic = r.below ((int) kSpecMics.size());
    s.mic = &kSpecMics[(size_t) mic];
    const double position = r.in (0, 10), cm = std::pow (60.0, r.next()), degrees = r.in (0, 60), room = r.in (0, 100), damping = std::pow (50.0, r.next());
    u.defaults();
    u.set ("mic", mic).set ("position", position).set ("distance", cm).set ("angle", degrees).set ("reflections", room).set ("damping", damping);
    if (c.option[0] != 0) u.set (c.option, c.optionIndex);
    s.position = position / 10; s.distance = cm / 100; s.angle = degrees * kPi / 180; s.reflections = room / 100; s.damping = damping;
    return s;
}

void everyBlock()
{
    std::printf ("Every block at ten random settings of one microphone, 50 Hz to 10 kHz\n");
    const auto grid = audible();
    Random r;
    double worst = 0, worstLow = 0, sum = 0, worstLevel = 0; int n = 0; std::string where;
    for (const auto& c : cabinetsFrom (0, 42))
    {
        Unit u (c.id);
        const Theory theory (c);
        double high = 0, low = 0;
        for (int k = 0; k < 10; ++k)
        {
            const Stand s = randomStand (u, c, r);
            const Signal h = u.impulse (4096).first;
            const double level = theory.level (s);
            worstLevel = std::max (worstLevel, std::abs (db (pinkLevel ([&] (double f) { return std::abs (gain (h, 48000, f)); }))));
            for (double f : grid)
            {
                const double want = db (theory.response (s, f) / level), got = db (std::abs (gain (h, 48000, f))), e = std::abs (got - want);
                if (want > -15.0) { high = std::max (high, e); sum += e * e; ++n; }
                else if (want > -40.0) low = std::max (low, e);
                if (want > -15.0 && e > worst) { worst = e; where = std::string (c.id) + " at " + std::to_string ((int) f) + " Hz, microphone " + s.mic->key; }
            }
        }
        worstLow = std::max (worstLow, low);
    }
    std::printf ("      largest error: %s\n", where.c_str());
    // Both sides differ in one thing: the block cuts its response after 42.7 ms.
    between ("RMS error where the response is above -15 dB, dB", std::sqrt (sum / n), 0, 0.10);
    between ("largest error above -15 dB, dB", worst, 0, 1.2); // a loose amplifier on a high-Q driver rings longer
    between ("largest error between -40 and -15 dB, dB", worstLow, 0, 2.0);
    between ("loudness, largest distance from 0 dB", worstLevel, 0, 0.5);
}

// The same in time: sample by sample against the second calculation, which is done on a
// circle twice as long.
void sampleBySample()
{
    std::printf ("\nEvery block in time at three random settings, difference as energy against the whole\n");
    Random r; r.s = 4711;
    double worst = -200, early = -200, sum = 0; int n = 0; std::string where, whereEarly;
    for (const auto& c : cabinetsFrom (0, 42))
    {
        Unit u (c.id);
        const Theory theory (c);
        for (int k = 0; k < 3; ++k)
        {
            Stand s = randomStand (u, c, r);
            if (k == 0) { u.defaults(); if (c.option[0] != 0) u.set (c.option, c.optionIndex); s = { &byKey (kSpecMics, c.mic) }; s.distance = c.distance / 100; }
            const Signal h = u.impulse (2048).first;
            const auto want = theory.impulse (s);
            double off = 0, all = 0;
            for (size_t i = 0; i < want.size(); ++i) { off += std::pow (h[i] - want[i], 2); all += want[i] * want[i]; }
            const double e = 10 * std::log10 (off / all);
            sum += off / all; ++n;
            if (e > worst) { worst = e; where = c.id; }
            if (k == 0)
            {
                const auto circle = theory.circle (s);
                double before = 0, whole = 0;
                for (size_t i = 0; i < circle.size(); ++i) { whole += circle[i] * circle[i]; if (i > circle.size() * 3 / 4) before += circle[i] * circle[i]; }
                const double b = 10 * std::log10 (before / whole);
                if (b > early) { early = b; whereEarly = c.id; }
            }
        }
    }
    // The block's circle is half as long, which turns the phase near the resonance by a degree or two.
    between ("largest difference (" + where + "), dB", worst, -200, -40);
    between ("mean difference, dB", 10 * std::log10 (sum / n), -200, -50);
    between ("energy before the direct sound (" + whereEarly + "), dB", early, -200, -55);
}

void allControls()
{
    std::printf ("\nLoudness of every block at twenty random settings of all microphone controls\n");
    Random r; r.s = 77;
    double worst = 0; std::string where;
    for (const auto& c : cabinetsFrom (0, 42))
    {
        Unit u (c.id);
        for (int k = 0; k < 20; ++k)
        {
            u.defaults();
            for (size_t i = 0; i < u.info().params.size(); ++i)
            {
                const auto& p = u.info().params[i];
                if (p.id == "lowcut" || p.id == "highcut" || p.id == "mix" || p.id == "level") continue;
                u.fx().setParameter ((int) i, (float) r.in (p.min, p.max));
            }
            const auto [left, right] = u.impulse (4096);
            Signal both (left.size());
            for (size_t i = 0; i < both.size(); ++i) both[i] = 0.5f * (left[i] + right[i]);
            const double e = std::abs (db (pinkLevel ([&] (double f) { return std::abs (gain (both, 48000, f)); })));
            if (e > worst) { worst = e; where = c.id; }
        }
    }
    between ("largest distance from 0 dB (" + where + ")", worst, 0, 0.5);
}

void otherOptions()
{
    std::printf ("\nControls that only some cabinets have\n");
    const auto grid = audible();
    const auto apart = [&] (const Signal& h, const auto& want) { double w = 0; for (double f : grid) if (want (f) > fromDb (-15)) w = std::max (w, std::abs (db (std::abs (gain (h, 48000, f)) / want (f)))); return w; };
    const Stand s { &kSpecMics[0] };
    for (const auto& [id, other] : { std::pair<const char*, const char*> { "cab.mixed-212", "g12m25" }, { "cab.cross-412", "g12t75" } })
    {
        Unit u (id);
        const Theory second (specOf (id), other);
        const double b = second.level (s);
        between (std::string (id) + ": Speaker at the second type, largest error dB", apart (u.set ("speaker", 1).impulse (4096).first, [&] (double f) { return second.response (s, f) / b; }), 0, 0.7);
        // Both: equal parts of the two responses, each levelled, and the sum levelled again.
        const Signal h1 = u.set ("speaker", 0).impulse (4096).first, h2 = u.set ("speaker", 1).impulse (4096).first, both = u.set ("speaker", 2).impulse (4096).first;
        const double level = pinkLevel ([&] (double f) { return 0.5 * std::abs (gain (h1, 48000, f) + gain (h2, 48000, f)); });
        double off = 0;
        for (size_t i = 0; i < both.size(); ++i) off = std::max (off, std::abs (both[i] - 0.5 * ((double) h1[i] + h2[i]) / level));
        between (std::string (id) + ": Both is the levelled mean of the two, dB of the difference", db (off), -200, -100);
        between (std::string (id) + ": default of Speaker", u.info().params[(size_t) u.index ("speaker")].def, std::string (id) == "cab.mixed-212" ? 2 : 0, std::string (id) == "cab.mixed-212" ? 2 : 0);
    }
    Unit u ("cab.modern-412t");
    const Theory t (specOf ("cab.modern-412t"));
    Stand lean = s; lean.angled = true;
    const double level = t.level (lean);
    between ("cab.modern-412t: Front at Angled, largest error dB", apart (u.set ("front", 0).impulse (4096).first, [&] (double f) { return t.response (lean, f) / level; }), 0, 0.7);
}

void portModel()
{
    // Maker's graph of a 12-inch driver in a 36.8 l box tuned to 74 Hz, against 250 Hz.
    std::printf ("\nPort model against the published graph\n");
    const double hz[] { 45, 50, 56, 63, 71, 80, 90, 100, 125, 160, 200 }, sheet[] { -18, -14.9, -11.5, -7.9, -4.7, -2.7, -1.3, -0.8, -0.6, -0.2, -0.1 };
    mr::cab::Cabinet box;
    box.box = mr::cab::Box::vented; box.driver = "evm12l"; box.litres = 36.8; box.tuning = 74; box.width = 500; box.height = 400; box.depth = 300;
    const auto low = mr::cab::Source (box, false).lowEnd (50);
    const auto far = [&] (double f) { const auto x = low.at (f); return db (std::hypot (x.coneRe + x.portRe, x.coneIm + x.portIm)); };
    double worst = 0, sum = 0;
    for (int i = 0; i < 11; ++i) { const double e = far (hz[i]) - far (250) - sheet[i]; worst = std::max (worst, std::abs (e)); sum += e * e; }
    between ("largest distance from the sheet, 45 to 200 Hz, dB", worst, 0, 1.0);
    between ("RMS distance, dB", std::sqrt (sum / 11), 0, 0.40);
}

void nearField()
{
    std::printf ("\nNear field and proximity effect\n");
    // Before levelling, at 30 Hz and on the axis, the pressure of a cone goes as
    // sqrt (d^2 + a^2) - d. A block levels its response, so the law is checked on the
    // second calculation and the block is held against that one.
    Unit u ("cab.weave-412m");
    const SpecCabinet& c = specOf ("cab.weave-412m");
    const Theory t (c);
    u.mic ("mic", "flat").set ("position", 0).set ("reflections", 0);
    Stand s; s.mic = &byKey (kSpecMics, "flat"); s.position = 0; s.reflections = 0;
    const double a = t.radius(), d1 = 0.01 + c.grille, d2 = 1.0 + c.grille;
    s.distance = 0.01; const double nearBy = t.magnitude (s, 30) / d1;  // magnitude() is relative to a point source,
    s.distance = 1.0;  const double away = t.magnitude (s, 30) / d2;    // whose pressure goes as 1 / d
    near ("pressure at 30 Hz, 1 cm against 1 m, dB", db (nearBy / away), db ((std::hypot (d1, a) - d1) / (std::hypot (d2, a) - d2)), 0.2);
    const auto balance = [&] (double cm, bool block)
    {
        s.distance = cm / 100;
        Signal h;
        if (block) h = u.set ("distance", cm).impulse (2048).first;
        else for (double x : t.impulse (s)) h.push_back ((float) x);
        return db (std::abs (gain (h, 48000, 60)) / std::abs (gain (h, 48000, 1000)));
    };
    near ("block: 60 Hz against 1 kHz, 1 cm against 60 cm, dB", balance (1, true) - balance (60, true), balance (1, false) - balance (60, false), 0.1);

    // A figure of eight against a pressure microphone, both without colour, at 100 Hz.
    // In the block the quotient of the two microphones leaves nothing but their curves
    // and patterns; re = sqrt ((d + depth)^2 + a^2).
    const SpecMic& ribbon = byKey (kSpecMics, "r4038");
    const double re = std::hypot (0.05 + c.grille + ribbon.depth, a), k = 2 * kPi * 100 / kC;
    const double kPub = 1.0 / (k * (ribbon.curveAt + ribbon.depth));
    const Signal eight = u.set ("distance", 5).mic ("mic", "r4038").impulse (8192).first, flat = u.mic ("mic", "flat").impulse (8192).first;
    const auto lift = [&] (double f) { return db (std::abs (gain (eight, 48000, f)) / std::abs (gain (flat, 48000, f))) - curveDb (ribbon, f); };
    const double k5 = 2 * kPi * 2000 / kC;
    const double boost = lift (100) - lift (2000) + db (std::hypot (1, kPub)) - db (std::hypot (1, 1.0 / (k5 * (ribbon.curveAt + ribbon.depth))));
    near ("proximity effect of a figure of eight at 100 Hz in the block, dB", boost, db (std::hypot (1, 1 / (k * re))) - db (std::hypot (1, 1 / (k5 * re))), 0.3);
    near ("the law at 13 cm, dB", db (std::hypot (1.0, 1.0 / (k * 0.13))), 12.7, 0.3);
}

void noDelay()
{
    std::printf ("\nNo added delay\n");
    Unit u ("cab.deep-412");
    const Signal h = u.impulse (4096).first;
    double peak = 0; int at = 0;
    for (int i = 0; i < 4096; ++i) if (std::abs (h[(size_t) i]) > peak) { peak = std::abs (h[(size_t) i]); at = i; }
    between ("samples to the first peak", at, 0, 12);
    between ("reported latency", u.fx().latencySamples(), 0, 0);
    double after = 0;
    for (size_t i = 2048; i < h.size(); ++i) after = std::max (after, (double) std::abs (h[i]));
    between ("largest sample after 42.7 ms", after, 0, 1.0e-7);
    near ("reported tail, ms", 1000 * u.fx().tailSeconds(), 43, 0.5);
}

void twoMicrophones()
{
    std::printf ("\nTwo microphones\n");
    Unit u ("cab.weave-412m");
    const double fs = 48000;
    u.set ("position", 0).set ("position2", 0).set ("reflections", 0).set ("distance", 2.5);
    const Signal a = u.impulse (4096).first;
    const Signal b = u.set ("distance", 10).impulse (4096).first;
    u.set ("distance", 2.5).set ("distance2", 10).mic ("mic2", "m57").set ("blend", 50);
    const Signal apart = u.set ("align", 0).impulse (4096).first, together = u.set ("align", 1).impulse (4096).first;
    const auto notch = [&] (const Signal& h) // deepest cancellation against the two microphones added without phase
    {
        double least = 99, at = 0;
        for (double f = 1500; f < 3200; f *= 1.002)
        {
            const double v = db (std::abs (gain (h, fs, f)) / (0.5 * std::abs (gain (a, fs, f)) + 0.5 * std::abs (gain (b, fs, f))));
            if (v < least) { least = v; at = f; }
        }
        return std::pair<double, double> { at, least };
    };
    double lift = 0; // the sum is levelled again: undo it
    { double s = 0, m = 0; for (double f : kLevelHz) { s += std::norm (0.5 * (gain (a, fs, f) + gain (b, fs, f) * std::polar (1.0, -2 * kPi * f * 0.075 / kC))); m += std::norm (gain (apart, fs, f)); } lift = 0.5 * 10 * std::log10 (m / s); }
    const auto [at, depth] = notch (apart);
    near ("Align off, 2.5 and 10 cm: first notch, Hz", at, kC / (2 * 0.075), 0.05 * kC / (2 * 0.075));
    between ("its depth, dB", depth - lift, -99, -15);
    between ("Align on: deepest dip there, dB", notch (together).second, -1, 1);

    // Any setting: (1 - blend) A + blend B, delayed or turned over, levelled again.
    Random r; r.s = 5;
    double worst[2] { -200, -200 };
    for (int k = 0; k < 24; ++k)
    {
        const int m1 = r.below (30), m2 = r.below (30);
        const double p1 = r.in (0, 10), p2 = r.in (0, 10), d1 = r.in (1, 60), d2 = r.in (1, 60), g1 = r.in (0, 60), g2 = r.in (0, 60), blend = r.in (0, 1), spread = k % 3 == 0 ? 0.0 : r.in (0, 1);
        const bool align = k % 2 == 0, invert = k % 5 == 1;
        u.defaults();
        u.set ("mic", m1).set ("position", p1).set ("distance", d1).set ("angle", g1);
        const Signal one = u.impulse (4096).first;
        u.set ("mic", m2).set ("position", p2).set ("distance", d2).set ("angle", g2);
        const Signal two = u.impulse (4096).first;
        u.set ("mic", m1).set ("position", p1).set ("distance", d1).set ("angle", g1).set ("mic2", m2 + 1).set ("position2", p2).set ("distance2", d2).set ("angle2", g2)
         .set ("blend", 100 * blend).set ("spread", 100 * spread).set ("align", align).set ("invert2", invert);
        const auto [left, right] = u.impulse (4096);
        const double late = align ? 0.0 : (d2 - d1) / 100 / kC;
        const auto sum = [&] (double f, double w1, double w2)
        {
            return w1 * (1 - blend) * gain (one, fs, f) * std::polar (1.0, -2 * kPi * f * std::max (0.0, -late))
                 + w2 * (invert ? -blend : blend) * gain (two, fs, f) * std::polar (1.0, -2 * kPi * f * std::max (0.0, late));
        };
        const double level = pinkLevel ([&] (double f) { return std::abs (sum (f, 1, 1)); });
        for (double f : kLevelHz)
        {
            worst[align] = std::max (worst[align], db (std::abs (gain (left, fs, f) - sum (f, 1 + spread, 1 - spread) / level)));
            worst[align] = std::max (worst[align], db (std::abs (gain (right, fs, f) - sum (f, 1 - spread, 1 + spread) / level)));
        }
    }
    between ("12 random pairs, Align on, against the sum of the single responses, dB", worst[1], -200, -90);
    // A delayed response loses a little more of its end to the cut after 42.7 ms.
    between ("12 random pairs, Align off, dB", worst[0], -200, -35);
}

void parts()
{
    std::printf ("\nParts of the model\n");
    const auto& table = mr::cab::DiscTable::get();
    double worst = 0;
    for (double x = 0; x < 63.9; x += 0.0137) worst = std::max (worst, std::abs (table.squared (x) - disc (x) * disc (x)));
    between ("table of a disc's directivity against Miller's recurrence, largest error", worst, 0, 1.0e-5);
    // Values of J1 from any table of functions.
    near ("J1 (1)", besselJ1 (1.0), 0.4400505857, 1.0e-9);
    near ("J1 (10)", besselJ1 (10.0), 0.0434727462, 1.0e-9);
}
} // namespace

int main()
{
    parts();
    portModel();
    nearField();
    everyBlock();
    sampleBySample();
    otherOptions();
    allControls();
    noDelay();
    twoMicrophones();
    return finish();
}
