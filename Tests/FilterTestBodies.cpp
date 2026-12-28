// Pickup and body conversions, acoustic voicings and the upright bass. The expected
// numbers are those of research/specs/filter.json, which come from a solver of its own,
// and formulas written down here a second time.
#include "FilterTestTools.h"
#include "../Source/dsp/effects/filter/BodyModes.h"
#include "../Source/dsp/effects/filter/PickupModel.h"

using namespace filtertest;
namespace voicing = mr::filter::voicing;

namespace
{
double bellDb (double u, double q, double gain)
{
    const double a = std::pow (10.0, gain / 40.0);
    return db (std::abs (Complex (1.0 - u * u, u * a / q) / Complex (1.0 - u * u, u / (a * q))));
}
double lowShelfDb (double u, double gain)
{
    const double a = std::pow (10.0, gain / 40.0), r = std::sqrt (a) * u / 0.7071;
    return db (a * std::abs (Complex (a - u * u, r) / Complex (1.0 - a * u * u, r)));
}
double highShelfDb (double u, double gain) { return lowShelfDb (1.0 / u, gain); }

// A pickup with everything around it, tone control and capacitor included.
double pickupDb (double henry, double ohm, double coil, double volume, double tone, double hz)
{
    const Complex s (0.0, 2.0 * kPi * hz);
    const Complex load = 1.0 / volume + 1.0e-6 + s * (coil + 500.0e-12) + 1.0 / (tone + 1.0 / (s * 22.0e-9));
    return -db (std::abs (1.0 + (ohm + s * henry) * load));
}
double bassActiveDb (double hz)
{
    const Complex s (0.0, 2.0 * kPi * hz);
    return -db (std::abs (1.0 + (8000.0 + s * 3.6) * (1.0 / 250.0e3 + s * 190.0e-12)));
}

void peaks (const std::string& who, const Response& r, double lower, double upper, double percent)
{
    share (who + ": air mode, Hz", r.peak (lower * 0.85, lower * 1.18).hz, lower, percent);
    share (who + ": top mode, Hz", r.peak (upper * 0.85, upper * 1.18).hz, upper, percent);
}

// Frequency, width and level of the peaks of a body's radiated sound, read off the curve
// in steps of 0.1 Hz. That is how the table in the specification was made.
struct Reading { double hz, q, db; };
std::vector<Reading> readOff (const voicing::AirAndTop& b)
{
    std::vector<double> v;
    for (double f = 30.0; f <= 400.0; f += 0.1) v.push_back (db (b.radiated (f)));
    std::vector<Reading> out;
    for (size_t i = 1; i + 1 < v.size(); ++i) if (v[i] > v[i - 1] && v[i] >= v[i + 1])
    {
        size_t l = i, r = i;
        while (l > 0 && v[l] > v[i] - 3.01) --l;
        while (r + 1 < v.size() && v[r] > v[i] - 3.01) ++r;
        const double hz = 30.0 + 0.1 * (double) i;
        out.push_back ({ hz, hz / (0.1 * (double) (r - l)), v[i] });
    }
    return out;
}

// Modes worked out in the block's header against the table of the separate solver.
void model()
{
    std::puts ("--- bodies from their sizes");
    struct Row { const char* name; voicing::Geometry g; double air, top, hz[2], q[2], airDb, plate[4]; };
    using namespace voicing::bodies;
    const Row rows[] {
        { "small",         small,        136.6, 217.7, { 124.5, 239.7 }, { 17.5, 11.7 },  -7.5, { 450, 692,  874, 1236 } },
        { "standard",      standard,     118.6, 195.2, { 108.5, 214.1 }, { 16.4, 10.4 },  -7.5, { 403, 621,  784, 1108 } },
        { "dreadnought",   dreadnought,  109.7, 191.5, { 101.5, 207.8 }, { 15.9,  9.9 },  -8.0, { 396, 609,  769, 1087 } },
        { "jumbo",         jumbo,        104.2, 175.1, {  95.3, 192.3 }, { 14.7,  9.3 },  -7.8, { 362, 557,  703,  994 } },
        { "hollow",        hollow,        81.9, 273.4, {  80.9, 280.4 }, {  7.6,  9.2 }, -22.0, { 565, 870, 1098, 1552 } },
        { "hollow bass",   hollowBass,    74.6, 326.1, {  74.6, 330.3 }, {  7.0, 10.8 }, -28.4, { 674, 1037, 1310, 1851 } },
        { "acoustic bass", acousticBass,  92.7, 191.1, {  88.2, 201.8 }, { 15.2,  9.5 },  -9.7, { 395, 608,  768, 1085 } } };
    for (const Row& row : rows)
    {
        const auto pair = voicing::airAndTop (row.g);
        const auto modes = voicing::modesOf (row.g);
        const std::string who = row.name;
        share (who + ": air alone, Hz", pair.airHz(), row.air, 0.3);
        share (who + ": top alone, Hz", pair.topHz(), row.top, 0.3);
        const auto seen = readOff (pair);
        near (who + ": peaks of the radiated sound", (double) seen.size(), 2.0, 0.0);
        // The block uses the modes themselves. On the curve the weak air mode sits on the flank
        // of the top mode and looks a little wider than it is.
        for (size_t i = 0; i < std::min<size_t> (seen.size(), 2); ++i)
        {
            const std::string which = i == 0 ? ": air mode, " : ": top mode, ";
            share (who + which + "Hz on the curve", seen[i].hz, row.hz[i], 0.3); share (who + which + "Q on the curve", seen[i].q, row.q[i], 2.0);
            share (who + which + "Hz in the block", modes[i].hz, row.hz[i], 1.3); share (who + which + "Q in the block", modes[i].q, row.q[i], 18.0);
        }
        near (who + ": air against top on the curve, dB", seen[0].db - seen[1].db, row.airDb, 0.15);
        near (who + ": air against top in the block, dB", db (modes[0].gain), row.airDb, 1.0);
        double off = 0.0;
        for (size_t i = 0; i < 4; ++i) off = std::max (off, std::abs (modes[i + 2].hz / row.plate[i] - 1.0) * 100.0);
        between (who + ": plate modes, worst error in %", off, 0.0, 0.3);
    }
    const auto bass = voicing::uprightAirAndTop();
    const auto modes = voicing::uprightModes();
    share ("upright: air alone, Hz", bass.airHz(), 68.8, 0.5);
    share ("upright: air mode, Hz", modes[0].hz, 65.4, 1.2);
    share ("upright: top mode, Hz", modes[1].hz, 109.8, 1.2);
    near ("upright: air against top, dB", db (modes[0].gain), -8.5, 1.0);
    near ("upright: the top mode is the measure of the others, dB", db (modes[1].gain), 0.0, 1.0e-9);
    static constexpr double wood[4][3] { { 150, 16, -6 }, { 196, 18, -7 }, { 257, 20, -8 }, { 336, 20, -9 } };
    double off = 0.0;
    for (size_t i = 0; i < 4; ++i) off = std::max ({ off, std::abs (modes[i + 2].hz - wood[i][0]), std::abs (modes[i + 2].q - wood[i][1]), std::abs (db (modes[i + 2].gain) - wood[i][2]) });
    between ("upright: plate modes against the table: Hz, Q and dB off by", off, 0.0, 1.0e-6);

    // Field above 1.5 kHz: energy left after a while, by summing it backwards.
    voicing::DenseField field;
    field.prepare (48000.0);
    std::vector<double> h (9600);
    for (size_t i = 0; i < h.size(); ++i) h[i] = field.process (i == 0 ? 1.0 : 0.0);
    double all = 0.0; for (double x : h) all += x * x;
    double left = all; double at20 = 0.0, at60 = 0.0;
    for (size_t i = 0; i < h.size(); ++i) { left -= h[i] * h[i]; if (at20 == 0.0 && left < all * 1.0e-2) at20 = (double) i / 48.0; if (at60 == 0.0 && left < all * 1.0e-6) at60 = (double) i / 48.0; }
    between ("dense field: ms to lose 60 dB", at60, 13.0, 30.0);
    between ("dense field: ms to lose 20 dB", at20, 4.0, 13.0);
    Signal f (h.size()); for (size_t i = 0; i < f.size(); ++i) f[i] = (float) h[i];
    const Response r (f, 48000.0);
    near ("dense field: 5 kHz, dB", r.gainDb (5000.0), 0.0, 0.1);
    between ("dense field: 200 Hz, dB", r.gainDb (200.0), -60.0, -30.0);
}

void pickups()
{
    std::puts ("--- pickups");
    // Measured: 2.2 H with 470 pF and 200 k peaks near 4.5 kHz. The coil's own 110 pF count.
    const voicing::Pickup measured { 2.2, 6000.0, 470.0e-12 + 110.0e-12, 200.0e3 };
    share ("2.2 H with 470 pF and 200 k: resonance, Hz", measured.peakHz(), 4500.0, 5.0);
    using namespace voicing::pickups;
    share ("coils before their controls: Q of the single, by hand", single.q(), std::sqrt (2.2 * 610.0e-12 * 1.054) / (6000.0 * 610.0e-12 + 2.2 * 9.0e-6), 0.5);
    const std::pair<const char*, std::array<double, 2>> rows[] { { "single", { single.peakHz(), 3998 } }, { "humbucker", { humbucker.peakHz(), 2974 } }, { "two singles", { halfTone.peakHz(), 5258 } },
        { "bass single", { bassSingle.peakHz(), 2915 } }, { "bass humbucker", { bassHumbucker.peakHz(), 2000 } }, { "bass active", { bassActive.peakHz(), 5599 } } };
    for (const auto& [name, v] : rows) share (std::string (name) + ": resonance, Hz", v[0], v[1], 0.7);
    // Height of the resonance over the lows: q / sqrt (1 - 1 / 4 q^2).
    const auto height = [] (const voicing::Pickup& p) { const double q = p.q(); return db (q / std::sqrt (1.0 - 0.25 / (q * q))); };
    near ("single: height, dB", height (single), 4.5, 0.15);           near ("humbucker: height, dB", height (humbucker), 6.3, 0.15);
    near ("two singles: height, dB", height (halfTone), 5.1, 0.15);    near ("bass single: height, dB", height (bassSingle), 3.0, 0.15);
    near ("bass humbucker: height, dB", height (bassHumbucker), 1.6, 0.15); near ("bass active: height, dB", height (bassActive), 4.9, 0.15);
}

// A body written down from the table of the specification: frequency, Q and level of six
// modes. The field above them has no formula, so its response is measured on its own.
struct Table { double hz[6], q[6], db[6]; };
constexpr Table kStandard    { { 108.5, 214.1, 403, 621, 784, 1108 }, { 16.4, 10.4, 25, 28, 30, 32 }, { -7.5, 0, -9, -12, -6, -12 } };
constexpr Table kDreadnought { { 101.5, 207.8, 396, 609, 769, 1087 }, { 15.9,  9.9, 25, 28, 30, 32 }, { -8.0, 0, -9, -12, -6, -12 } };
constexpr Table kAcousticBass { { 88.2, 201.8, 395, 608, 768, 1085 }, { 15.2,  9.5, 25, 28, 30, 32 }, { -9.7, 0, -9, -12, -6, -12 } };
Complex modesAt (const Table& t, double hz, bool inTurn)
{
    Complex sum = 0.0;
    for (int i = 0; i < 6; ++i) { const Complex h = fromDb (t.db[i]) / Complex (1.0, t.q[i] * (hz / t.hz[i] - t.hz[i] / hz)); sum += inTurn && i % 2 == 1 ? -h : h; }
    return sum;
}
const Response& fieldAlone()
{
    static const Response r = []
    {
        voicing::DenseField field; field.prepare (48000.0);
        Signal h (9600); for (size_t i = 0; i < h.size(); ++i) h[i] = (float) field.process (i == 0 ? 1.0 : 0.0);
        return Response (h, 48000.0);
    }();
    return r;
}
// What a dense field of half the size of the direct sound adds to it, in dB. Four all-pass
// loops pass the product of their gains at once, in step with the direct sound; the rest of
// the field has every phase.
double fieldLift()
{
    double at = 1.0;
    for (double ms : { 0.53, 0.83, 1.27, 1.90 }) at *= std::pow (10.0, -3.0 * ms / 15.0);
    return 10.0 * std::log10 ((1.0 + 0.5 * at) * (1.0 + 0.5 * at) + 0.25 * (1.0 - at * at));
}
// Whole curve against direct sound, modes and field, after taking out one overall gain.
// The resonances are 1 % narrower or lower than the table's, so their flanks may differ a little.
void wholeBody (const std::string& name, const Response& r, const Table& t, double direct, double modes, double field, bool inTurn, const std::function<double (double)>& front, double tolerance)
{
    std::vector<double> off;
    for (double f = 60.0; f < 10000.0; f *= 1.02) off.push_back (r.gainDb (f) - front (f) - db (std::abs (direct + modes * modesAt (t, f, inTurn) + field * fieldAlone().at (f))));
    std::vector<double> sorted = off; std::sort (sorted.begin(), sorted.end());
    const double middle = sorted[sorted.size() / 2];
    double sum = 0.0; for (double x : off) sum += (x - middle) * (x - middle);
    between (name + ": whole curve against the table, rms error in dB", std::sqrt (sum / (double) off.size()), 0.0, tolerance);
}

// Gains of a block against its gain at one frequency, less what is known to come on top.
void ratio (const std::string& who, Subject& u, double reference, const std::vector<double>& hz, const std::vector<double>& want, const std::function<double (double)>& extra, double tolerance)
{
    const Response r (u);
    for (size_t i = 0; i < hz.size(); ++i)
        near (who + " at " + std::to_string ((int) hz[i]) + " Hz, dB", r.gainDb (hz[i]) - r.gainDb (reference) - extra (hz[i]) + extra (reference), std::clamp (want[i], -12.0, 12.0), tolerance);
}

using voicing::pickups::single;
void guitar()
{
    std::puts ("--- filter.guitar-recast");
    Subject u ("filter.guitar-recast");
    const std::vector<double> at { 1000, 2000, 3000, 4000, 6000, 8000 };
    const auto coil = [] (double f) { return bellDb (f / 5000.0, 0.8, -4.0); };
    ratio ("Single to Humbucker", u.set ("type", 0), 200.0, at, { 0.4, 1.9, 3.1, -3.2, -7.4, -6.9 }, coil, 0.7);
    ratio ("Humbucker to Single", u.set ("type", 1), 200.0, at, { -0.4, -1.9, -3.1, 3.2, 7.4, 6.9 }, [] (double f) { return bellDb (f / 6000.0, 0.8, 2.0); }, 0.7);
    // The same against the whole circuit of both pickups, finer.
    const auto s = [] (double f) { return pickupDb (2.2, 6000.0, 110.0e-12, 250.0e3, 250.0e3, f); };
    const auto h = [] (double f) { return pickupDb (4.2, 7800.0, 120.0e-12, 500.0e3, 500.0e3, f); };
    const auto p = [] (double f) { return pickupDb (1.1, 3000.0, 220.0e-12, 250.0e3, 125.0e3, f); };
    const auto worst = [] (const Response& r, const std::function<double (double)>& want, double from, double to)
    {
        double most = 0.0;
        for (double f = from; f < to; f *= 1.06) most = std::max (most, std::abs (r.gainDb (f) - r.gainDb (200.0) - want (f) + want (200.0)));
        return most;
    };
    const Response one (u.set ("type", 0)), two (u.set ("type", 1)), three (u.set ("type", 2));
    between ("Single to Humbucker against both circuits, 100 Hz to 12 kHz, worst dB", worst (one, [&] (double f) { return h (f) - s (f) + coil (f); }, 100.0, 12000.0), 0.0, 0.25);
    const auto pair = [&] (double f) { return bellDb (f / 1900.0, 0.7, -7.0) + lowShelfDb (f / 200.0, -2.0); };
    between ("Humbucker to Half Tone against both circuits, 100 Hz to 3.5 kHz, worst dB", worst (three, [&] (double f) { return p (f) - h (f) + pair (f); }, 100.0, 3500.0), 0.0, 0.25);
    double lift = -100.0; for (double f = 1000.0; f < 15000.0; f *= 1.01) lift = std::max (lift, three.gainDb (f) - three.gainDb (200.0) - pair (f) + pair (200.0));
    near ("Humbucker to Half Tone: highest lift by the pickup part, dB", lift, 12.0, 0.4);
    double back = 0.0;
    for (double f = 200.0; f <= 3000.0; f *= 1.1) back = std::max (back, std::abs (one.gainDb (f) + two.gainDb (f) - coil (f) - bellDb (f / 6000.0, 0.8, 2.0)));
    between ("type 1 followed by type 2, dips off, 200 Hz to 3 kHz, worst dB", back, 0.0, 1.0);
    near ("Single to Humbucker: louder by, dB at 200 Hz", one.gainDb (200.0), 2.5, 0.1);

    u.set ("body", 100.0);
    for (int t : { 5, 6, 7 }) peaks ("type " + std::to_string (t + 1) + ", acoustic", Response (u.set ("type", t)), 101.5, 207.8, 3.0);
    for (int t : { 3, 4 }) peaks ("type " + std::to_string (t + 1) + ", hollow", Response (u.set ("type", t)), 80.9, 280.4, 3.0);
    wholeBody ("Piezo to Acoustic", Response (u.set ("type", 7)), kDreadnought, 1.0, 3.0, 0.5, false, [] (double f) { return bellDb (f / 1800.0, 0.7, -5.0); }, 0.12);
    // Pickup resonance out, up to 12 dB, then the shelf of a bridge.
    const auto flat = [] (double hz, double q, double f) { const Complex s (0.0, f / hz), a = s * s + s / q + 1.0, w = 0.5 * s, b = w * w + w / 0.7071 + 1.0; return db (std::abs (a / b)); };
    wholeBody ("Single to Acoustic", Response (u.set ("type", 5)), kDreadnought, 1.0, 3.0, 0.5, false, [&] (double f) { return flat (single.hz(), single.q(), f) + highShelfDb (f / 4000.0, 8.0); }, 0.12);
    // Without a body only the pickup part is left. What a body of the least amount adds is
    // compared with silence through the difference of two runs.
    u.set ("type", 7).set ("body", 0.0);
    double rest = 0.0;
    const Response none (u);
    for (double f = 40.0; f < 15000.0; f *= 1.05) rest = std::max (rest, std::abs (none.gainDb (f) - none.gainDb (40.0) - bellDb (f / 1800.0, 0.7, -5.0) + bellDb (40.0 / 1800.0, 0.7, -5.0)));
    between ("Body 0, type 8: anything but the pickup correction, dB", rest, 0.0, 0.05);
    // What still rings 60 ms after an impulse can only be a body.
    const auto ringing = [&] (double amount) { Signal in (24000, 0.0f); in[0] = 0.5f; const Signal out = u.set ("body", amount).settle().run (in).l; return peakOf (out, 2880) / peakOf (out); };
    const double rings = db (ringing (100.0)), rest60 = db (ringing (0.0));
    between ("still ringing after 60 ms at Body 100, dB against the impulse", rings, -80.0, -40.0);
    between ("the same at Body 0, dB against Body 100", rest60 - rings, -400.0, -60.0);
    near ("Low +50 at 40 Hz, dB", Response (u.set ("low", 50.0)).gainDb (40.0) - none.gainDb (40.0), lowShelfDb (40.0 / 120.0, 10.0), 0.05);
    near ("High -50 at 12 kHz, dB", Response (u.set ("low", 0.0).set ("high", -50.0)).gainDb (12000.0) - none.gainDb (12000.0), highShelfDb (3.0, -10.0), 0.1);
    u.set ("high", 0.0);

    // Acoustic types take lows out of the attack: a 200 Hz burst starts softer than it goes on.
    const auto start = [&] (int type)
    {
        Signal in (24000, 0.0f);
        const Signal tone = sine (24000, 48000.0, 150.0, 0.2);
        for (size_t i = 4800; i < in.size(); ++i) in[i] = tone[i - 4800];
        const Signal out = u.set ("type", type).settle().run (in).l;
        return db (amplitude (out, 4800 + 240, 640, 48000.0, 150.0) / amplitude (out, 19200, 640, 48000.0, 150.0));
    };
    near ("Piezo to Acoustic: 150 Hz at the start of a note, dB", start (7), 0.0, 0.5);
    between ("Single to Acoustic: 150 Hz at the start of a note, dB", start (5), -7.0, -2.5);
}

void bass()
{
    std::puts ("--- filter.bass-recast");
    Subject u ("filter.bass-recast");
    const std::vector<double> at { 500, 1000, 2000, 3000, 4000, 6000 };
    const auto shelves = [] (double f) { return lowShelfDb (f / 80.0, 2.0) + highShelfDb (f / 4000.0, 2.0); };
    const auto coil = [] (double f) { return bellDb (f / 3000.0, 0.8, -4.0); };
    ratio ("Passive to Active", u.set ("type", 0), 100.0, at, { -0.1, -0.3, -1.2, -1.3, 2.6, 12.3 }, shelves, 0.7);
    ratio ("Active to Passive", u.set ("type", 1), 100.0, at, { 0.1, 0.3, 1.2, 1.3, -2.6, -12.3 }, [&] (double f) { return -shelves (f); }, 0.7);
    ratio ("Single to Humbucker", u.set ("type", 2), 100.0, at, { 0.0, 0.1, -0.3, -3.8, -6.0, -5.6 }, coil, 0.7);
    // A humbucker is the louder pickup: 3 dB either way, read below everything else.
    near ("Single to Humbucker, level at 100 Hz, dB", Response (Subject ("filter.bass-recast").set ("type", 2)).gainDb (100.0), 3.0, 0.1);
    near ("Humbucker to Single, level at 100 Hz, dB", Response (Subject ("filter.bass-recast").set ("type", 3)).gainDb (100.0), -3.0, 0.1);
    ratio ("Humbucker to Single", u.set ("type", 3), 100.0, at, { 0.0, -0.1, 0.3, 3.8, 6.0, 5.6 }, [&] (double f) { return -coil (f); }, 0.7);
    const Response active (u.set ("type", 0));
    double most = 0.0, top = -100.0;
    for (double f = 60.0; f < 4000.0; f *= 1.06)
        most = std::max (most, std::abs (active.gainDb (f) - active.gainDb (100.0) - shelves (f) + shelves (100.0) - (bassActiveDb (f) - pickupDb (3.6, 8000.0, 130.0e-12, 250.0e3, 250.0e3, f)) + bassActiveDb (100.0) - pickupDb (3.6, 8000.0, 130.0e-12, 250.0e3, 250.0e3, 100.0)));
    for (double f = 4000.0; f < 20000.0; f *= 1.01) top = std::max (top, active.gainDb (f) - shelves (f));
    between ("Passive to Active against both circuits, 60 Hz to 4 kHz, worst dB", most, 0.0, 0.35);
    near ("Passive to Active: highest lift by the pickup part, dB", top, 12.0, 0.4);
    u.set ("body", 100.0);
    peaks ("Solid to Hollow", Response (u.set ("type", 4)), 74.6, 330.3, 3.0);
    const auto coilOut = [] (double hz, double q, double f) { const Complex s (0.0, f / hz), a = s * s + s / q + 1.0, w = 0.5 * s, b = w * w + w / 0.7071 + 1.0; return db (std::abs (a / b)); };
    wholeBody ("Humbucker to Acoustic", Response (u.set ("type", 6)), kAcousticBass, 1.0, 3.0, 0.5, false, [&] (double f) { return coilOut (voicing::pickups::bassHumbucker.hz(), voicing::pickups::bassHumbucker.q(), f) + highShelfDb (f / 3000.0, 5.0); }, 0.12);
    for (int t : { 5, 6 }) peaks ("type " + std::to_string (t + 1) + ", acoustic", Response (u.set ("type", t)), 88.2, 201.8, 3.0);
}

void acoustic()
{
    std::puts ("--- filter.acoustic-recast");
    Subject u ("filter.acoustic-recast");
    const Response full (u.set ("body", 100.0)), none (u.set ("body", 0.0));
    peaks ("Body 100", full, 108.5, 214.1, 3.0);
    {
        // The dense field at Body 100 is half as large as the direct sound. The make-up keeps the block as loud at any Body.
        double above[2], loud[3]; int k = 0;
        for (double body : { 0.0, 100.0, 50.0 })
        {
            Subject v ("filter.acoustic-recast");
            const Response r (v.set ("body", body), false, 1.0, 5.0e-4);
            double sum = 0.0, all = 0.0; int n = 0;
            for (double f = 3000.0; f < 9000.0; f *= 1.002, ++n) sum += std::norm (r.at (f));
            if (k < 2) above[k] = 10.0 * std::log10 (sum / n) - r.gainDb (20.0);
            sum = 0.0;
            for (double f = 80.0; f < 12000.0; f *= 1.01) { const double w = f < 700.0 ? 1.0 : std::pow (700.0 / f, 3.0); sum += w * std::norm (r.at (f)); all += w; }
            loud[k++] = 10.0 * std::log10 (sum / all);
        }
        near ("Body 100: 3 to 9 kHz against the direct sound alone, dB", above[1] - above[0], fieldLift(), 0.25);
        between ("loudness over Body, spread in dB", std::max ({ loud[0], loud[1], loud[2] }) - std::min ({ loud[0], loud[1], loud[2] }), 0.0, 1.0);
    }
    for (double fs : { 44100.0, 96000.0, 192000.0 }) { Subject other ("filter.acoustic-recast", fs); peaks (std::to_string ((int) fs), Response (other.set ("body", 100.0)), 108.5, 214.1, 3.0); }
    between ("Body 0 to 100 at the top mode, dB more", full.gainDb (214.1) - none.gainDb (214.1), 6.0, 20.0);
    // It listens: noise with a resonance at 3.2 kHz loses more there than dull noise.
    const auto removed = [&] (double resonance)
    {
        mr::dsp::Biquad colour, dull;
        colour.peak (48000.0, 3200.0, 1.0, resonance); dull.lowpass (48000.0, 900.0, 0.6);
        Signal in = noise (192000, 0.3, 7);
        for (float& x : in) x = (float) colour.process (dull.process (x));
        const Signal probe = sine (192000, 48000.0, 3200.0, 1.0e-3);
        Signal with = in; for (size_t i = 96000; i < with.size(); ++i) with[i] += probe[i];
        const Signal a = u.settle().run (with).l, b = u.settle().run (in).l;
        Signal d (a.size()); for (size_t i = 0; i < d.size(); ++i) d[i] = a[i] - b[i];
        return db (amplitude (d, 120000, 48000, 48000.0, 3200.0) / 1.0e-3);
    };
    const double dullest = removed (-6.0), brightest = removed (15.0);
    between ("resonance taken out of a bright pickup against a dull one, dB", brightest - dullest, -8.5, -6.0);
    // In between it takes 1.6 dB for every dB by which 3.3 kHz stands above -17 dB against
    // 700 Hz: the balance of the same noise, summed up from the formulas of both bands.
    const auto expected = [] (double resonance)
    {
        // Colour and bands are plain bilinear sections, whose axis is tan (pi f / fs).
        const auto over = [] (double f, double centre) { return std::tan (kPi * f / 48000.0) / std::tan (kPi * centre / 48000.0); };
        const auto pass = [&] (double f, double centre, double q) { return 1.0 / (1.0 + std::pow (q * (over (f, centre) - over (centre, f)), 2.0)); };
        double middle = 0.0, upper = 0.0;
        for (double f = 20.0; f < 20000.0; f += 5.0)
        {
            const double x = over (f, 900.0), p = std::pow (10.0, bellDb (over (f, 3200.0), 1.0, resonance) / 10.0) / (std::pow (1.0 - x * x, 2.0) + x * x / 0.36);
            middle += p * pass (f, 700.0, 0.7); upper += p * std::pow (pass (f, 3300.0, 1.2), 2.0);
        }
        return std::clamp (1.6 * (10.0 * std::log10 (upper / middle) + 17.0), 0.0, 8.0);
    };
    for (double resonance : { 0.5, 2.5 })
        near ("resonance of " + std::to_string (resonance).substr (0, 3) + " dB: taken out, dB (" + std::to_string (expected (resonance)).substr (0, 4) + " by formula)", dullest - removed (resonance), expected (resonance), 0.6);
    // Exciter: a burst of 4 kHz brings 8 kHz, more at its start than later.
    Signal in (48000, 0.0f);
    const Signal tone = sine (48000, 48000.0, 4000.0, 0.2);
    for (size_t i = 4800; i < in.size(); ++i) in[i] = tone[i - 4800];
    const Signal out = u.settle().run (in).l;
    const double early = db (amplitude (out, 5100, 960, 48000.0, 8000.0) / amplitude (out, 5100, 960, 48000.0, 4000.0)), late = db (amplitude (out, 33600, 9600, 48000.0, 8000.0) / amplitude (out, 33600, 9600, 48000.0, 4000.0));
    between ("octave of a 4 kHz tone, late, dB against it", late, -34.0, -14.0);
    between ("more of it while the note starts, dB", early - late, 4.0, 11.0);
}

void mic()
{
    std::puts ("--- filter.acoustic-mic");
    Subject u ("filter.acoustic-mic");
    const double air[] { 124.5, 108.5, 108.5, 95.3 }, top[] { 239.7, 214.1, 214.1, 192.3 };
    const char* const names[] { "Small", "Medium", "Bright", "Power" };
    for (int t = 0; t < 4; ++t) peaks (names[t], Response (u.set ("type", t)), air[t], top[t], 3.0);
    u.set ("type", 1);
    wholeBody ("Medium", Response (u), kStandard, 1.0, 2.0, 0.6, false, [] (double f) { return bellDb (f / 1800.0, 0.7, -5.0) + highShelfDb (f / 8000.0, 3.0); }, 0.12);
    for (double f : { 20.0, 630.0, 10000.0 })
    {
        const double flat = Response (u.set ("middleFreq", f).set ("middle", 0.0)).gainDb (f), up = Response (u.set ("middle", 50.0)).gainDb (f);
        near ("Middle at +50, " + std::to_string ((int) f) + " Hz, dB", up - flat, 12.0, 0.3);
    }
    u.set ("middle", 0.0);
    const Response medium (u);
    const std::pair<const char*, std::function<double (double)>> tones[] {
        { "bass",     [] (double f) { return lowShelfDb (f / 120.0, -12.0); } }, { "treble", [] (double f) { return highShelfDb (f / 3000.0, -12.0); } }, { "presence", [] (double f) { return highShelfDb (f / 8000.0, -12.0); } } };
    for (const auto& [name, want] : tones)
    {
        const Response r (u.set (name, -50.0));
        double most = 0.0;
        for (double f = 40.0; f < 15000.0; f *= 1.3) most = std::max (most, std::abs (r.gainDb (f) - medium.gainDb (f) - want (f)));
        between (std::string (name) + " at -50 against the formula, worst dB", most, 0.0, 0.25);
        u.set (name, 0.0);
    }
    const Response bright (u.set ("type", 2));
    double most = 0.0;
    for (double f = 40.0; f < 15000.0; f *= 1.3) most = std::max (most, std::abs (bright.gainDb (f) - medium.gainDb (f) - bright.gainDb (1000.0) + medium.gainDb (1000.0) - highShelfDb (f / 5000.0, 4.0) - lowShelfDb (f / 150.0, -3.0) + highShelfDb (0.2, 4.0) + lowShelfDb (1000.0 / 150.0, -3.0)));
    between ("Bright minus Medium against its two shelves, worst dB", most, 0.0, 0.25);
    // Power squeezes 2:1 above -18 dBFS: 12 dB more in, 6 dB more out.
    const auto level = [&] (double in) { return db (amplitude (u.settle().run (sine (48000, 48000.0, 500.0, fromDb (in))).l, 24000, 24000, 48000.0, 500.0)); };
    u.set ("type", 3);
    const double offset = level (-50.0) + 50.0;
    near ("Power: 12 dB more above the threshold come out as, dB", level (6.0 - offset) - level (-6.0 - offset), 6.0, 0.3);
    near ("Power: 12 dB more under the threshold, dB", level (-28.0 - offset) - level (-40.0 - offset), 12.0, 0.1);
    u.set ("type", 1);
    near ("Medium does not squeeze, dB", level (0.0) - level (-12.0), 12.0, 0.01);
}

void blend()
{
    std::puts ("--- filter.body-blend");
    Subject u ("filter.body-blend");
    u.set ("resonance", 0.0);
    for (int t = 0; t < 3; ++t)
    {
        const Signal in = noise (24000, 0.4, 11), out = u.set ("type", t).settle().run (in).l;
        double off = 0.0; for (size_t i = 0; i < in.size(); ++i) off = std::max (off, (double) std::abs (in[i] - out[i]));
        between ("Resonance 0, type " + std::to_string (t) + ": largest difference to the input", off, 0.0, 1.0e-6);
    }
    u.set ("resonance", 100.0);
    const Response natural (u.set ("type", 0)), bright (u.set ("type", 2)), wideLeft (u.set ("type", 1)), wideRight (u, true);
    peaks ("Natural", natural, 108.5, 214.1, 3.0);
    peaks ("Wide", wideLeft, 101.5, 207.8, 3.0);
    wholeBody ("Natural", natural, kStandard, 0.0, 1.0, 0.35, true, [] (double) { return 0.0; }, 1.0);
    near ("Bright minus Natural at 10 kHz, dB against 1 kHz", bright.gainDb (10000.0) - natural.gainDb (10000.0) - bright.gainDb (1000.0) + natural.gainDb (1000.0), 4.4, 0.7);
    // Half way both parts are 3 dB down. Far below the body only the direct one is left.
    near ("Resonance 50: direct sound at 20 Hz, dB", Response (Subject ("filter.body-blend").set ("resonance", 50.0), false, 2.0).gainDb (20.0), -3.01, 0.35);
    // The body alone: nothing under the air mode, no direct sound.
    between ("Natural at 30 Hz against the top mode, dB", natural.gainDb (30.0) - natural.gainDb (214.0), -80.0, -20.0);
    // Wide spreads the plate modes and keeps the two low ones in the middle.
    near ("Wide, 396 Hz: left minus right, dB", wideLeft.gainDb (396.0) - wideRight.gainDb (396.0), 7.36, 1.5);
    near ("Wide, 609 Hz: left minus right, dB", wideLeft.gainDb (609.0) - wideRight.gainDb (609.0), -7.36, 1.5);
    near ("Wide, 208 Hz: left minus right, dB", wideLeft.gainDb (207.8) - wideRight.gainDb (207.8), 0.0, 1.0);
    // Modes against the dense field above them.
    const auto balance = [] (const Response& r, double top) { double sum = 0.0; int n = 0; for (double f = 3000.0; f < 9000.0; f *= 1.01, ++n) sum += std::norm (r.at (f)); return r.gainDb (top) - 10.0 * std::log10 (sum / n); };
    near ("Wide: modes stronger against the field above, dB", balance (wideLeft, 207.8) - balance (natural, 214.1), 3.0, 0.7);
    // Equal loudness all the way, for a spectrum like that of a plucked string.
    double lo = 100.0, hi = -100.0;
    for (int t = 0; t < 3; ++t) for (double x : { 0.0, 25.0, 50.0, 75.0, 100.0 })
    {
        const Response r (u.set ("type", t).set ("resonance", x));
        double sum = 0.0, all = 0.0;
        for (double f = 80.0; f < 12000.0; f *= 1.01) { const double w = f < 700.0 ? 1.0 : std::pow (700.0 / f, 3.0); sum += w * std::norm (r.at (f)); all += w; }
        lo = std::min (lo, 10.0 * std::log10 (sum / all)); hi = std::max (hi, 10.0 * std::log10 (sum / all));
    }
    between ("loudness over Resonance and Type, spread in dB", hi - lo, 0.0, 2.0);
    u.set ("type", 0).set ("resonance", 0.0);
    const Response up (u.set ("tone", 50.0)), down (u.set ("tone", -50.0));
    near ("Tone +50 at 40 Hz, dB", up.gainDb (40.0), lowShelfDb (40.0 / 250.0, -4.0) + highShelfDb (40.0 / 2500.0, 8.0), 0.1);
    near ("Tone +50 at 12 kHz, dB", up.gainDb (12000.0), 8.0, 0.2);
    near ("Tone -50 at 40 Hz, dB", down.gainDb (40.0), 4.0, 0.2);
    near ("Tone -50 at 12 kHz, dB", down.gainDb (12000.0), -8.0, 0.2);
}

void shimmer()
{
    std::puts ("--- filter.acoustic-shimmer");
    Subject u ("filter.acoustic-shimmer");
    u.set ("shimmer", 0.0);
    const Response body (u.set ("body", 10.0).set ("top", 0.0)), plain (u.set ("body", 0.0));
    peaks ("Body 10", body, 101.5, 207.8, 3.0);
    near ("pickup correction at 3.5 kHz, dB", plain.gainDb (3500.0) - plain.gainDb (100.0), -6.0, 0.2);
    const auto tone = [&] (double hz) { return amplitude (u.settle().run (sine (48000, 48000.0, hz, 0.05)).l, 24000, 24000, 48000.0, hz) / 0.05; };
    const double before = tone (6000.0);
    u.set ("top", 10.0);
    near ("Top 10 at 6 kHz, dB more", db (tone (6000.0) / before), 10.0, 0.3);
    u.set ("shimmer", 10.0);
    // Peak pitch deviation from the phase of a steady tone: a sine of 0.7 Hz fitted to it.
    const auto cents = [&] (double hz, bool right)
    {
        const double fs = 48000.0; const int n = (int) (fs * 20.0 / 0.7 / 4.0);     // five cycles
        const Pair out = u.settle().run (sine (n + 24000, fs, hz, 0.1));
        const Signal& s = right ? out.r : out.l;
        std::vector<double> phase;
        double last = 0.0, turns = 0.0;
        for (int at = 24000; at + 480 <= (int) s.size(); at += 96)
        {
            Complex sum = 0.0;
            for (int i = 0; i < 480; ++i) sum += (0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / 480)) * (double) s[(size_t) (at + i)] * std::polar (1.0, -2.0 * kPi * std::fmod (hz * (at + i) / fs, 1.0));
            const double p = std::arg (sum);
            if (! phase.empty()) { double d = p - last; d -= 2.0 * kPi * std::round (d / (2.0 * kPi)); turns += d; }
            last = p; phase.push_back (turns);
        }
        Complex sum = 0.0; double mean = 0.0;
        for (double p : phase) mean += p / (double) phase.size();
        for (size_t i = 0; i < phase.size(); ++i) sum += (phase[i] - mean) * std::polar (1.0, -2.0 * kPi * 0.7 * (double) i * 96.0 / fs);
        const double swing = 2.0 * std::abs (sum) / (double) phase.size();          // radians
        return 1200.0 * std::log2 (1.0 + swing * 0.7 / hz);                         // d phase / dt = 2 pi 0.7 swing
    };
    between ("pitch deviation at 200 Hz, cents", cents (200.0, false), 0.0, 0.5);
    share ("pitch deviation at 5 kHz, left, cents", cents (5000.0, false), 3.0, 15.0);
    share ("pitch deviation at 5 kHz, right, cents", cents (5000.0, true), 3.0, 15.0);
    // Shimmer at 0 leaves the block flat but for its fixed parts: both halves of the split add up.
    u.set ("shimmer", 0.0).set ("top", 0.0).set ("body", 0.0);
    const Response again (u);
    double most = 0.0;
    for (double f = 40.0; f < 15000.0; f *= 1.1) most = std::max (most, std::abs (again.gainDb (f) - again.gainDb (40.0) - bellDb (f / 3500.0, 1.0, -6.0)));
    between ("everything at 0: anything but the pickup correction, dB", most, 0.0, 0.1);

    {
        // The dense field: half the direct sound at Body 10.
        double above[2];
        for (int k = 0; k < 2; ++k)
        {
            const Response r (u.set ("body", 10.0 * k), false, 1.0, 5.0e-4);
            double sum = 0.0; int n = 0;
            for (double f = 4000.0; f < 16000.0; f *= 1.002, ++n) sum += std::norm (r.at (f));
            above[k] = 10.0 * std::log10 (sum / n) - r.gainDb (20.0);
        }
        near ("Body 10: 4 to 16 kHz against the direct sound alone, dB", above[1] - above[0], fieldLift(), 0.25);
    }

    // The four modes. Jumbo is a bigger body, Enhanced answers the pick, Piezo is mostly string.
    u.set ("body", 10.0);
    peaks ("Jumbo", Response (u.set ("mode", 1)), 95.3, 192.3, 3.0);
    {
        Subject a ("filter.acoustic-shimmer"), b ("filter.acoustic-shimmer");
        const Response big (a.set ("mode", 1).set ("body", 0.0)), plainOne (b.set ("body", 0.0));
        near ("  and its lows 3 dB up: 30 Hz against 1 kHz, dB more than Standard", big.gainDb (30.0) - big.gainDb (1000.0) - plainOne.gainDb (30.0) + plainOne.gainDb (1000.0), lowShelfDb (30.0 / 150.0, 3.0) - lowShelfDb (1000.0 / 150.0, 3.0), 0.05);
    }
    const auto stands = [&] (int mode) { const Response r (u.set ("mode", mode)); return r.gainDb (207.8) - r.gainDb (290.0); };
    const double normal = stands (0), direct = stands (3);
    between ("Piezo: the top mode stands out less than in Standard, dB", normal - direct, 3.0, 12.0);
    u.set ("body", 0.0);
    const Response nearly (u.set ("mode", 3));
    most = 0.0;
    for (double f = 40.0; f < 15000.0; f *= 1.1) most = std::max (most, std::abs (nearly.gainDb (f) - nearly.gainDb (40.0) - bellDb (f / 3500.0, 1.0, -3.0) - bellDb (f / 1800.0, 0.7, 5.0) + bellDb (40.0 / 1800.0, 0.7, 5.0)));
    between ("Piezo with everything at 0 against its two bells, dB", most, 0.0, 0.1);
    const auto pick = [&] (int mode)
    {
        Signal s (48000, 0.0f); for (size_t i = 24000; i < s.size(); ++i) s[i] = (float) (0.1 * std::sin (2.0 * kPi * 1000.0 * (double) i / 48000.0));
        const Signal out = u.set ("mode", mode).settle().run (s).l;
        return db (amplitude (out, 24048, 480, 48000.0, 1000.0) / amplitude (out, 43200, 4800, 48000.0, 1000.0));
    };
    between ("Standard: the start of a note against the rest, dB", pick (0), -0.7, 0.7);
    between ("Enhanced: the same, dB", pick (2), 2.0, 5.5);
    // No mode is louder than another by more than a player would put up with.
    double lo = 100.0, hi = -100.0;
    u.set ("body", 5.0).set ("top", 5.0);
    for (int mode = 0; mode < 4; ++mode)
    {
        const Response r (u.set ("mode", mode));
        double sum = 0.0, all = 0.0;
        for (double f = 80.0; f < 12000.0; f *= 1.01) { const double w = f < 700.0 ? 1.0 : std::pow (700.0 / f, 3.0); sum += w * std::norm (r.at (f)); all += w; }
        lo = std::min (lo, 10.0 * std::log10 (sum / all)); hi = std::max (hi, 10.0 * std::log10 (sum / all));
    }
    between ("loudness of the four modes, spread in dB", hi - lo, 0.0, 2.0);
}

void upright()
{
    std::puts ("--- filter.upright-bass");
    Subject u ("filter.upright-bass");
    const Response r (u, false, 2.0);
    const auto a = r.peak (56.0, 76.0), t = r.peak (95.0, 125.0);
    share ("air mode against the published average, Hz", a.hz, 65.0, 3.0);
    share ("top mode against the published average, Hz", t.hz, 110.0, 3.0);
    share ("air mode of the model, Hz", a.hz, 65.4, 2.0);
    share ("top mode of the model, Hz", t.hz, 109.8, 2.0);
    int tops = 0; std::string where;
    for (double f = 140.0; f <= 400.0; f += 0.5) if (r.gainDb (f) > r.gainDb (f - 0.5) && r.gainDb (f) >= r.gainDb (f + 0.5)) { ++tops; where += " " + std::to_string ((int) f); }
    near ("peaks between 140 and 400 Hz (" + where + " )", tops, 4.0, 0.0);
    const auto held = [&] (double hz) { return db (amplitude (u.settle().run (sine (96000, 48000.0, hz, 0.2)).l, 72000, 24000, 48000.0, hz) / 0.2); };
    between ("sustained 5 kHz against 100 Hz, dB", held (5000.0) - held (100.0), -90.0, -15.0);
    // The note gets darker within 350 ms.
    const auto during = [&] (double hz, double ms)
    {
        Signal in (48000, 0.0f);
        const Signal tone = sine (48000, 48000.0, 55.0, 0.3), probe = sine (48000, 48000.0, hz, 1.0e-4);
        for (size_t i = 9600; i < in.size(); ++i) in[i] = tone[i - 9600];
        Signal with = in; for (size_t i = 0; i < in.size(); ++i) with[i] += probe[i];
        const Signal x = u.settle().run (with).l, y = u.settle().run (in).l;
        Signal d (x.size()); for (size_t i = 0; i < d.size(); ++i) d[i] = x[i] - y[i];
        return db (amplitude (d, 9600 + (int) (48.0 * ms) - 480, 960, 48000.0, hz) / 1.0e-4);
    };
    between ("2 kHz, 60 ms after the pick against 500 ms after, dB", during (2000.0, 60.0) - during (2000.0, 500.0), 6.0, 20.0);
    // The string comes in late, the knock does not: 110 Hz against 600 Hz in the first milliseconds.
    between ("110 Hz, 5 ms after the pick against 300 ms after, dB", during (110.0, 5.0) - during (110.0, 300.0), -12.0, -1.5);
    between ("600 Hz, the same, dB", during (600.0, 6.0) - during (600.0, 300.0), 2.0, 14.0);
    const Signal in = noise (24000, 0.3, 3), out = u.set ("mix", 0.0).settle().run (in).l;
    double off = 0.0; for (size_t i = 0; i < in.size(); ++i) off = std::max (off, (double) std::abs (in[i] - out[i]));
    between ("Mix 0: difference to the input", off, 0.0, 1.0e-6);
    u.set ("mix", 100.0);
    near ("Low at 100, 30 Hz, dB more", Response (u.set ("low", 100.0)).gainDb (30.0) - r.gainDb (30.0), lowShelfDb (0.3, 10.0), 0.1);
}
} // namespace

int main()
{
    model(); pickups(); guitar(); bass(); acoustic(); mic(); blend(); shimmer(); upright();
    std::puts ("--- contract");
    for (const char* id : { "filter.guitar-recast", "filter.bass-recast", "filter.acoustic-recast", "filter.acoustic-mic", "filter.body-blend", "filter.acoustic-shimmer", "filter.upright-bass" }) contract (id);
    return finish();
}
