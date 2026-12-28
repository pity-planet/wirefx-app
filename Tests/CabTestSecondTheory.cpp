// Cabinets 42 to 82 of the specification against the equations calculated a second time
// (CabTestTheory.h, CabTestHorn.h) at settings the specification has no table for, and
// what physics demands of a port, of dividing walls and of a horn.
#include "CabTestHorn.h"

#include "../Source/dsp/effects/cab/CabBlock.h"

using namespace cabtest;
namespace cab = mr::cab;

namespace
{
const auto kBlocks = cabinetsFrom (42, 41);

// One microphone set at random, and the same place for the second calculation.
Stand randomStand (Unit& u, const SpecCabinet& c, Random& r)
{
    Stand s;
    const int mic = r.below ((int) kSpecMics.size());
    s.mic = &kSpecMics[(size_t) mic];
    const double position = r.in (0, 10), cm = std::pow (60.0, r.next()), degrees = r.in (0, 60), room = r.in (0, 100), damping = std::pow (50.0, r.next());
    u.defaults();
    u.set ("mic", mic).set ("position", position).set ("distance", cm).set ("angle", degrees).set ("reflections", room).set ("damping", damping);
    if (c.hornFrom > 0) { s.horn = r.next() < 0.15 ? -30.0 : r.in (-29.5, 6.0); u.set ("horn", s.horn); }
    s.position = position / 10; s.distance = cm / 100; s.angle = degrees * kPi / 180; s.reflections = room / 100; s.damping = damping;
    return s;
}

double apart (const Signal& got, const std::vector<double>& want) // energy of the difference, dB
{
    double off = 0, all = 0;
    for (size_t i = 0; i < want.size(); ++i) { off += std::pow (got[i] - want[i], 2); all += want[i] * want[i]; }
    return 10 * std::log10 (off / all);
}

void randomSettings()
{
    std::printf ("Every block at eight random settings of one microphone and of the horn\n");
    Random r; r.s = 20261225;
    double worst = -200, sum = 0, early = -200, worstDb = 0, squares = 0, worstLevel = 0, turned = 0, magnitude = 0; int n = 0, points = 0; std::string where, whereDb, whereEarly;
    for (const auto& c : kBlocks)
    {
        Unit u (c.id);
        const HornTheory theory (c);
        for (int k = 0; k < 8; ++k)
        {
            const Stand s = randomStand (u, c, r);
            const Signal h = u.impulse (2048).first;
            // On a circle as long as the block's: the specification asks for 8192 samples.
            const auto want = HornTheory::cut (theory.circle (s, 8192));
            const double e = apart (h, want);
            sum += std::pow (10, e / 10); ++n;
            if (e > worst) { worst = e; where = c.id; }
            worstLevel = std::max (worstLevel, std::abs (db (pinkLevel ([&] (double f) { return std::abs (gain (h, 48000, f)); }))));
            for (double f = 40; f < 16000; f *= std::pow (2.0, 1.0 / 12.0))
            {
                const double w = db (std::abs (HornTheory::gain (want, f)));
                if (w < -15) continue;
                const double d = std::abs (db (std::abs (gain (h, 48000, f))) - w);
                squares += d * d; ++points;
                if (d > worstDb) { worstDb = d; whereDb = std::string (c.id) + " at " + std::to_string ((int) f) + " Hz"; }
            }
        }

        // As a new block stands: nothing arrives before the direct sound, and a circle four
        // times as long changes little. It turns the phase at the bottom by a few degrees.
        Stand s { &byKey (kSpecMics, c.mic) }; s.distance = c.distance / 100;
        const auto circle = theory.circle (s, 32768);
        double before = 0, whole = 0;
        for (size_t i = 0; i < circle.size(); ++i) { whole += circle[i] * circle[i]; if (i > circle.size() * 3 / 4) before += circle[i] * circle[i]; }
        if (10 * std::log10 (before / whole) > early) { early = 10 * std::log10 (before / whole); whereEarly = c.id; }
        const Signal h = u.defaults().impulse (2048).first;
        const auto exact = HornTheory::cut (circle);
        for (double f : { 40.0, 63.0, 100.0, 1000.0, 8000.0 }) { const Complex q = gain (h, 48000, f) / HornTheory::gain (exact, f); turned = std::max (turned, std::abs (std::arg (q)) * 180 / kPi); magnitude = std::max (magnitude, std::abs (db (std::abs (q)))); }
    }
    between ("sample by sample, largest difference as energy (" + where + "), dB", worst, -200, -70);
    between ("mean difference, dB", 10 * std::log10 (sum / n), -200, -85);
    between ("40 Hz to 16 kHz above -15 dB, largest error (" + whereDb + "), dB", worstDb, 0, 0.05);
    between ("the same, RMS, dB", std::sqrt (squares / points), 0, 0.005);
    between ("default settings: energy before the direct sound (" + whereEarly + "), dB", early, -200, -55);
    between ("default settings against a circle four times as long, 40 Hz to 8 kHz, dB", magnitude, 0, 0.05);
    between ("the same, degrees", turned, 0, 5);
    between ("loudness, largest distance from 0 dB", worstLevel, 0, 0.5);
}

void allControls()
{
    std::printf ("\nEvery block at twenty random settings of all microphone controls\n");
    Random r; r.s = 4242;
    double worst = 0, tail = 0; std::string where; bool finite = true;
    for (const auto& c : kBlocks)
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
            const auto [left, right] = u.impulse (3072);
            Signal both (left.size());
            for (size_t i = 0; i < both.size(); ++i) { both[i] = 0.5f * (left[i] + right[i]); finite = finite && std::isfinite (left[i]) && std::isfinite (right[i]); }
            for (size_t i = 2048; i < both.size(); ++i) tail = std::max ({ tail, (double) std::abs (left[i]), (double) std::abs (right[i]) });
            const double e = std::abs (db (pinkLevel ([&] (double f) { return std::abs (gain (both, 48000, f)); })));
            if (e > worst) { worst = e; where = c.id; }
        }
    }
    yes ("no number that is not one", finite);
    between ("loudness, largest distance from 0 dB (" + where + ")", worst, 0, 0.5);
    between ("anything after 42.7 ms, the reported tail", tail, 0, 1.0e-7);
}

// --- parts of the engine with the numbers of these cabinets ------------------------------
cab::Cabinet cabinetOf (const SpecCabinet& s)
{
    const std::string type = s.type;
    cab::Cabinet c;
    c.id = s.id; c.driver = s.driver; c.resonance = s.resonance; c.upper = s.upper; c.compliance = s.vas;
    c.box = type == "open" ? cab::Box::open : (type == "vented" ? cab::Box::vented : cab::Box::closed);
    c.columns = s.columns; c.rows = s.rows; c.frame = s.frame; c.width = s.width; c.height = s.height; c.depth = s.depth;
    c.chassis = s.chassis; c.litres = s.litres; c.sections = s.sections; c.tuning = s.tuning; c.openness = s.openness; c.rearPort = s.rearPort; c.lined = s.lined;
    c.panel = s.panel; c.particleBoard = s.particle; c.brace = s.brace; c.frontLoaded = s.front; c.grille = s.grille;
    c.hornFrom = s.hornFrom; c.hornAt = s.hornAt; c.hornSign = s.hornSign;
    return c;
}

void ports()
{
    // Laws of a tuned box that need no simulation: at the tuning the cone rests and the
    // port takes over; far below, both cancel and the box falls by 24 dB per octave; the
    // two resonances of the box without losses have fs times fb as their product.
    std::printf ("\nWhat a box has to do\n");
    double rest = 0, slope = 0, sealedSlope = 0, product = 0;
    for (const auto& c : kBlocks)
    {
        const std::string type = c.type;
        const cab::Source source (cabinetOf (c), false);
        const auto low = source.lowEnd (50);
        const auto cone = [&] (double f) { const auto x = low.at (f); return Complex (x.coneRe, x.coneIm); };
        const auto port = [&] (double f) { const auto x = low.at (f); return Complex (x.portRe, x.portIm); };
        const auto octave = [&] { return db (std::abs (cone (2) + port (2)) / std::abs (cone (1) + port (1))); };
        if (type == "closed") sealedSlope = std::max (sealedSlope, std::abs (octave() - 20 * std::log10 (4.0)));
        if (type != "vented") continue;
        // With s = j fb the port term is s fb / 7 + fb^2, and the cone keeps only the loss s fb / 7.
        rest = std::max (rest, std::abs (std::abs (cone (c.tuning) / port (c.tuning)) - 1 / std::sqrt (50.0)));
        slope = std::max (slope, std::abs (octave() - 20 * std::log10 (16.0)));
        // Resonances: where a driver without losses turns its phase, (fs^2 - f^2)(fb^2 - f^2) = load fs^2 f^2.
        const double fs = source.unit.resonance, fb = c.tuning, load = source.unit.compliance / (c.litres / source.count);
        const auto turn = [&] (double f) { return (fs * fs - f * f) * (fb * fb - f * f) - load * fs * fs * f * f; };
        const auto root = [&] (double lo, double hi) { for (int i = 0; i < 80; ++i) { const double m = (lo + hi) / 2; (turn (lo) * turn (m) <= 0 ? hi : lo) = m; } return lo; };
        product = std::max (product, std::abs (root (1, std::min (fs, fb)) * root (std::max (fs, fb), 400) / (fs * fb) - 1));
    }
    between ("cone against port at the tuning: 1 / sqrt (50) with a loss of 7, largest error", rest, 0, 1.0e-6);
    between ("ported boxes fall by 24 dB per octave at the bottom, largest error dB", slope, 0, 0.3);
    between ("sealed boxes by 12 dB, largest error dB", sealedSlope, 0, 0.05);
    between ("product of the two resonances against fs times fb, largest error", product, 0, 1.0e-6);
}

// Cabinets that are divided inside, against the drawing: 18 mm of wood outside and
// between the chambers, drivers 1.15 frames apart or as far as there is room.
void walls()
{
    std::printf ("\nDividing walls, against values worked out by hand\n");
    struct Drawing { const char* id; double inside, height; double others[7]; double lowest; int waves; };
    const Drawing drawings[] {
        // height of a chamber, of the driver with the microphone, distances to the others, lowest standing wave
        { "cab.plain-812",  0.7330, 1.31318, { 0.35535, 0.35535, 0.50254, 0.75100, 0.83083, 1.10635, 1.16202 }, 233.97, 7 },
        { "cab.plain-b810", 0.5930, 1.07270, { 0.29200, 0.29440, 0.41465, 0.61100, 0.67719, 0.90540, 0.95132 }, 289.21, 7 },
        { "cab.amber-b810", 0.2900, 1.08700, { 0.29440, 0.30800, 0.42607, 0.61600, 0.68273, 0.92400, 0.96977 }, 288.72, 5 },
        { "cab.flag-b810",  0.28225, 1.05988, { 0.29440, 0.30025, 0.42050, 0.60050, 0.66878, 0.90075, 0.94764 }, 274.84, 5 },
    };
    for (const auto& d : drawings)
    {
        const cab::Source source (cabinetOf (specOf (d.id)), false);
        const auto& g = source.geometry;
        double off = std::max (std::abs (g.inside[1] - d.inside), std::abs (g.driverHeight - d.height));
        for (int i = 0; i < 7; ++i) off = std::max (off, std::abs (g.others[i] - d.others[i]));
        between (std::string (d.id) + ": drivers and chamber, largest error mm", 1000 * off, 0, 0.02);
        double lowest = 1e9;
        for (int i = 0; i < g.numWaves; ++i) lowest = std::min (lowest, g.waves[i].hz);
        near (std::string (d.id) + ": lowest standing wave, Hz", lowest, d.lowest, 0.02);
        between (std::string (d.id) + ": standing waves below 1500 Hz", g.numWaves, d.waves, d.waves);
    }
}

// --- horn -----------------------------------------------------------------------------------
class OneMetre : public cab::CabBlock // reference microphone on the axis, no room
{
public:
    explicit OneMetre (const cab::Cabinet& c) : CabBlock ({ cab::Source (c, false) }, {}) {}
protected:
    void describe (cab::Scene& s) const noexcept override { s.part[0].microphone = cab::microphone ("flat"); s.part[0].distance = 1.0; s.part[0].horn = 0.0; }
};

void horns()
{
    std::printf ("\nHorns, from the sound of every block that has one\n");
    double crossover = 0, law = 0; int n = 0, better = 0; std::string where;
    for (const auto& c : kBlocks)
    {
        if (c.hornFrom <= 0) continue;
        ++n;
        Unit u (c.id);
        // At 10 cm the horn is late by eight samples and more, which leaves room for what a
        // delay of a broken number of samples sends ahead; further away that is cut off at zero.
        u.mic ("mic", "flat").set ("position", 0).set ("reflections", 0).set ("distance", 10);
        // Far below the crossover the horn is silent; there both responses are made equal,
        // and what is left of the difference is the horn.
        const Signal none = u.set ("horn", -30).impulse (2048).first;
        const auto added = [&] (double dB)
        {
            const Signal with = u.set ("horn", dB).impulse (2048).first;
            const Complex scale = gain (none, 48000, 90) / gain (with, 48000, 90);
            return [=] (double f) { return std::abs (gain (with, 48000, f) * scale - gain (none, 48000, f)); };
        };
        const auto normal = added (0), louder = added (6), softer = added (-12);
        // Butterworth: 0.7071 at the crossover and 0.9701 an octave above; the low-pass at 16 kHz takes its share.
        const auto low = [] (double f) { return 1 / std::sqrt (1 + std::pow (f / 16000, 4)); };
        const double ratio = normal (c.hornFrom) / normal (2 * c.hornFrom) / (std::sqrt (17.0 / 32.0) * low (c.hornFrom) / low (2 * c.hornFrom));
        if (std::abs (ratio - 1) > crossover) { crossover = std::abs (ratio - 1); where = c.id; }
        for (double f : { c.hornFrom, 9000.0, 13000.0 }) law = std::max ({ law, std::abs (db (louder (f) / normal (f)) - 6), std::abs (db (softer (f) / normal (f)) + 12) });

        // Polarity: the specification takes the one with the smaller ripple round the crossover at one metre.
        double ripple[2];
        for (int turned = 0; turned < 2; ++turned)
        {
            cab::Cabinet box = cabinetOf (c);
            if (turned == 1) box.hornSign = -box.hornSign;
            OneMetre fx (box);
            fx.prepare (48000, 4096);
            Signal l (4096), r; l[0] = 1; r = l;
            mr::Block b; b.left = l.data(); b.right = r.data(); b.numSamples = 4096;
            fx.process (b);
            double most = -99, least = 99;
            for (double f = c.hornFrom / 1.6; f <= c.hornFrom * 1.6; f *= 1.03) { const double v = db (std::abs (gain (l, 48000, f))); most = std::max (most, v); least = std::min (least, v); }
            ripple[turned] = most - least;
        }
        if (ripple[0] <= ripple[1]) ++better; else std::printf ("      %s: ripple %.2f dB, turned over %.2f dB\n", c.id, ripple[0], ripple[1]);
    }
    between ("blocks with a horn", n, 17, 17);
    between ("level at the crossover against an octave above (" + where + "), largest error", crossover, 0, 0.01);
    between ("6 dB more and 12 dB less on the control: what the horn adds, largest error dB", law, 0, 0.05);
    between ("horns with the polarity that gives the smaller ripple at one metre", better, n, n);
}
} // namespace

int main()
{
    randomSettings();
    allControls();
    ports();
    walls();
    horns();
    return finish();
}
