// The eight treadle wahs that are solved from schematics.
//
// Two references that share no code with the blocks: the peaks, widths and voltages of
// research/specs/filter.json, which came from a separate small-signal solver, and the
// same schematics typed in again from the parts lists and solved by core/Circuit.
#include "FilterTestTools.h"
#include "../Source/dsp/effects/filter/WahNet.h"

#include <sstream>

using namespace filtertest;
using namespace mr;

namespace
{
struct Point { double hz, db, q, at100, at5k; };
struct Expected { const char* id; Point heel, middle, toe; double collector, base, secondEmitter, up, down; };
const Expected expected[] {
    { "filter.wah-ring",     { 424, 18.5, 11.9, -12.0, -25.6 }, { 565, 18.0, 8.9, -12.0, -20.2 }, { 1696, 17.6, 3.2, -12.2, -0.3 },  4.37, 0.708, 3.22, 4.63, 4.18 },
    { "filter.wah-cube",     { 429, 18.2, 11.4, -12.0, -25.6 }, { 903, 17.7, 5.9, -12.1, -12.2 }, { 1727, 17.6, 3.2, -12.2, -0.2 },  4.36, 0.709, 3.23, 4.64, 4.17 },
    { "filter.wah-cup",      { 410, 18.7, 11.9, -12.0, -25.6 }, { 546, 18.1, 8.9, -12.0, -20.2 }, { 1641, 17.6, 3.1, -12.2, -0.3 },  4.37, 0.708, 3.22, 4.63, 4.18 },
    // Coil, end stops and the curve of the pot from a measured pedal, see RealFilterTest.
    { "filter.wah-buffered", { 451, 17.2, 8.8, -11.0, -23.9 },  { 830, 16.7, 5.2, -11.1, -13.0 }, { 2187, 16.5, 2.0, -11.2, 5.1 },  4.75, 0.683, 3.82, 4.25, 4.57 },
    { "filter.wah-bright",   { 450, 18.1, 11.6, -12.4, -25.4 }, { 920, 17.7, 6.3, -12.6, -12.5 }, { 1600, 17.6, 3.8, -12.6, -2.4 },  4.27, 0.720, 3.38, 4.73, 4.06 },
    { "filter.wah-deep",     { 359, 21.5, 13.5, -8.1, -26.6 },  { 733, 20.5, 7.9, -8.3, -13.6 },  { 1316, 19.8, 4.7, -8.4, -3.0 },   4.15, 0.698, 3.27, 4.85, 3.97 },
    { "filter.wah-low",      { 398, 29.8, 9.6, 8.9, -19.4 },    { 882, 25.8, 5.4, 8.9, -4.7 },    { 1723, 22.5, 2.9, 8.9, 7.8 },     4.02, 0.696, 6.26, 4.98, 3.86 },
    { "filter.wah-wide",     { 257, 24.2, 13.5, -2.1, -27.9 },  { 518, 19.8, 5.8, -3.6, -15.9 },  { 1219, 17.7, 2.4, -4.0, -0.8 },   1.11, 0.628, 0.47, 7.89, 1.01 },
};

// Kind, nodes, value: R, C, L; P pot (low, wiper, high); Q transistor (collector, base,
// emitter, current gain); F ideal follower; V supply.
struct Parts { const char* id; double heel, toe; bool audio; const char* list; bool measured = false; };
const Parts partsLists[] {
    { "filter.wah-ring", 0.98, 0.02, false,
      "R in i1 68000; C i1 b1 1e-8; R b1 t 1500; Q c1 b1 e1 290; "
      "R vcc c1 22000; R e1 0 470; "
      "R c1 cold 470000; R cold 0 100000; C cold 0 4e-6; "
      "L cold lx 0.53; R lx t 35.5; R cold t 33000; C c1 o1 2.2e-7; "
      "P 0 w o1 100000; "
      "C w b2 2.2e-7; R c1 b2 470000; R vcc c2 1000; Q c2 b2 e2 290; R e2 0 10000; C e2 t 1e-8; V vcc 9" },
    { "filter.wah-cube", 0.98, 0.02, true,
      "R in i1 68000; C i1 b1 1e-8; R b1 t 1500; Q c1 b1 e1 300; "
      "R vcc c1 22000; R e1 0 470; "
      "R c1 cold 470000; R cold 0 100000; C cold 0 4.7e-6; "
      "L cold lx 0.511; R lx t 39.5; R cold t 33000; C c1 o1 2.2e-7; "
      "P 0 w o1 100000; "
      "C w b2 2.2e-7; R c1 b2 470000; R vcc c2 1000; Q c2 b2 e2 300; R e2 0 10000; C e2 t 1e-8; V vcc 9" },
    { "filter.wah-cup", 0.98, 0.02, false,
      "R in i1 68000; C i1 b1 1e-8; R b1 t 1500; Q c1 b1 e1 290; "
      "R vcc c1 22000; R e1 0 470; "
      "R c1 cold 470000; R cold 0 100000; C cold 0 4e-6; "
      "L cold lx 0.566; R lx t 32.6; R cold t 33000; C c1 o1 2.2e-7; "
      "P 0 w o1 100000; "
      "C w b2 2.2e-7; R c1 b2 470000; R vcc c2 1000; Q c2 b2 e2 290; R e2 0 10000; C e2 t 1e-8; V vcc 9" },
    { "filter.wah-buffered", 0.811, 0.002, true,
      "C in b0 1e-8; R b0 0 2200000; R b0 c0 1800000; C b0 0 2.2e-11; R vcc c0 1000; F b0 e0; R e0 0 10000; R e0 i1 68000; C i1 b1 1e-8; R b1 t 1500; Q c1 b1 e1 600; "
      "R vcc c1 22000; R e1 0 390; "
      "R c1 cold 470000; R cold 0 82000; C cold 0 4.7e-6; "
      "L cold lx 0.487; R lx t 40; R cold t 20000; C c1 o1 2.2e-7; "
      "P 0 w o1 100000; "
      "C w b2 2.2e-7; R c1 b2 470000; R vcc c2 1000; Q c2 b2 e2 600; R e2 0 10000; C e2 t 1e-8; V vcc 9", true },
    { "filter.wah-bright", 0.953, 0.0315, true,
      "R in i1 68000; C i1 b1 1e-8; R b1 t 1500; Q c1 b1 e1 600; "
      "R vcc c1 22000; R e1 0 510; "
      "R c1 cold 470000; R cold 0 100000; C cold 0 4.7e-6; "
      "L cold lx 0.5; R lx t 40; R cold t 33000; C c1 o1 2.2e-7; "
      "P 0 w o1 100000; "
      "C w b2 2.2e-7; R c1 b2 470000; R vcc c2 1000; Q c2 b2 e2 600; R e2 0 10000; C e2 t 1e-8; V vcc 9" },
    { "filter.wah-deep", 0.953, 0.0315, true,
      "R in i1 68000; C i1 b1 1e-8; R b1 t 2000; Q c1 b1 e1 600; "
      "R vcc c1 22000; R e1 0 390; "
      "R c1 cold 470000; R cold 0 100000; C cold 0 4.7e-6; "
      "L cold lx 0.5; R lx t 40; R cold t 39000; C c1 o1 2.2e-7; "
      "P 0 w o1 100000; "
      "C w b2 2.2e-7; R c1 b2 470000; R vcc c2 1000; Q c2 b2 e2 600; R e2 0 10000; C e2 t 1.33e-8; V vcc 9" },
    { "filter.wah-low", 0.98, 0.02, true,
      "R in i1 48000; C i1 b1 4.7e-8; R b1 t 4700; Q c1 b1 e1 225; "
      "R vcc c1 10000; R e1 0 120; "
      "R c1 cold 1500000; C cold 0 6e-6; "
      "L cold lx 0.5; R lx t 38; R cold t 47000; C c1 o1 1e-6; "
      "P 0 w o1 25000; "
      "C w b2 1e-6; R vcc b2 620000; Q vcc b2 e2 225; R e2 0 8200; C e2 t 1e-8; V vcc 9" },
    { "filter.wah-wide", 0.98, 0.02, true,
      "R in i1 100000; C i1 b1 1e-8; R b1 t 1500; Q c1 b1 0 350; "
      "R vcc c1 22000; "
      "R c1 cold 470000; C cold 0 1e-5; "
      "L cold lx 0.5; R lx t 28.1; R cold t 33000; C c1 x1 2.2e-7; R x1 o1 100000; R o1 0 100000; "
      "P 0 w o1 100000; "
      "C w b2 2.2e-7; R c1 b2 470000; Q vcc b2 e2 350; R e2 0 10000; C e2 t 1e-8; V vcc 9" },
};

bool buildFromList (circuit::Circuit& c, const Parts& p, double travel)
{
    c.input ("in");
    // The treadle turns the pot backwards: 0 is the heel and nearly all of the track.
    const double back = 1.0 - travel, taper = p.measured ? (back < 0.25 ? 0.2 * back : (back < 0.5 ? 0.05 + 0.72 * (back - 0.25) : 0.23 + 1.54 * (back - 0.5))) : p.audio ? (back < 0.5 ? 0.3 * back : 0.15 + 1.7 * (back - 0.5)) : 0.35 * back + 0.65 * (3.0 * back * back - 2.0 * back * back * back);
    std::stringstream all (p.list);
    for (std::string one; std::getline (all, one, ';');)
    {
        std::stringstream s (one);
        std::string kind, a, b, d; double v = 0.0;
        s >> kind >> a;
        if (kind == "V") { s >> v; c.supply (a.c_str(), "0", v); continue; }
        s >> b;
        if (kind == "F") { c.opampIdeal (a.c_str(), b.c_str(), b.c_str()); continue; }
        if (kind == "P" || kind == "Q") s >> d;
        s >> v;
        if (kind == "R") c.R (a.c_str(), b.c_str(), v);
        if (kind == "C") c.C (a.c_str(), b.c_str(), v);
        if (kind == "L") c.L (a.c_str(), b.c_str(), v);
        if (kind == "P") c.pot (a.c_str(), b.c_str(), d.c_str(), v, circuit::Taper::linear, p.toe + (p.heel - p.toe) * taper);
        if (kind == "Q") { circuit::BjtModel q; q.is = 1.0e-14; q.bf = v; q.br = 2.0; c.bjt (a.c_str(), b.c_str(), d.c_str(), q); }
    }
    c.output ("o1");
    return c.prepare (96000.0);
}

filter::WahValues valuesOf (const std::string& id)
{
    using namespace filter::wahs;
    if (id == "filter.wah-ring") return ringCore();
    if (id == "filter.wah-cube") return cubeCore();
    if (id == "filter.wah-cup") return cupCore();
    if (id == "filter.wah-buffered") return buffered();
    if (id == "filter.wah-bright") return bright();
    if (id == "filter.wah-deep") return deep();
    if (id == "filter.wah-low") return lowSwing();
    return longThrow();
}

// The family's own netlist on the bench, for nodes and pot positions the block hides.
struct Bench
{
    filter::Network net;
    Bench (const filter::WahValues& v, double pot, const char* second = "c1", double sourceOhms = 0.0)
    {
        filter::Netlist list;
        const auto parts = describeWah (list, v);
        if (sourceOhms > 0.0) { list.input ("source"); list.R ("source", "in", sourceOhms); } else list.input ("in");
        list.output ("top"); list.output (second); list.output ("b1"); list.output ("e2");
        net.prepare (list, 96000.0);
        net.setPot (parts.pot, v.pot, pot);
    }
    Response response (int output = 0)
    {
        net.reset();
        const double rest = net.rest (output);
        Signal h (96000);
        for (size_t i = 0; i < h.size(); ++i) { net.process (i == 0 ? 0.01 : 0.0); h[i] = (float) ((net.out (output) - rest) / 0.01); }
        return { std::move (h), 96000.0 };
    }
};

// Largest violation of the small-signal numbers, as a share of what is allowed.
double violation (const Response::Peak& p, double at100, double at5k, const Point& want)
{
    return std::max ({ std::abs (p.hz / want.hz - 1.0) / 0.03, std::abs (p.db - want.db) / 0.3, std::abs (p.q / want.q - 1.0) / 0.08,
                       std::abs (at100 - want.at100) / 0.3, std::abs (at5k - want.at5k) / 0.4 });
}

void smallSignal (const Expected& e)
{
    Subject u (e.id);
    u.set ("level", 0.0);
    const std::string who = std::string (e.id) + ", ";
    const std::pair<const char*, const Point*> places[] { { "heel", &e.heel }, { "middle", &e.middle }, { "toe", &e.toe } };
    for (int k = 0; k < 3; ++k)
    {
        const Point& want = *places[k].second;
        u.set ("position", 5.0 * k);
        const Response r (u);
        const auto p = r.peak (want.hz * 0.6, want.hz * 1.7);
        const std::string at = who + places[k].first + ": ";
        share (at + "peak, Hz", p.hz, want.hz, 3.0);
        near (at + "peak, dB", p.db, want.db, 0.3);
        share (at + "Q", p.q, want.q, 8.0);
        near (at + "100 Hz, dB", r.gainDb (100.0), want.at100, 0.3);
        near (at + "5 kHz, dB", r.gainDb (5000.0), want.at5k, 0.4);
    }
}

void voltages (const Expected& e)
{
    const std::string who = std::string (e.id) + ", ";
    const auto values = valuesOf (e.id);
    Bench b (values, 0.5);
    const double collector = b.net.rest (1);
    near (who + "first collector at rest, V", collector, e.collector, 0.1);
    near (who + "first base at rest, V", b.net.rest (2), e.base, 0.02);
    near (who + "second emitter at rest, V", b.net.rest (3), e.secondEmitter, 0.1);
    near (who + "room above the collector, V", 9.0 - collector, e.up, 0.15);
    // Two periods of a hard 700 Hz: short enough to leave the bias where it was.
    double lowest = 9.0;
    b.net.reset();
    for (int i = 0; i < 280; ++i) { b.net.process (4.0 * std::sin (2.0 * kPi * 700.0 * i / 96000.0)); lowest = std::min (lowest, b.net.out (1)); }
    near (who + "room below the collector, V", collector - lowest, e.down, 0.2);
}

// Loud signals through the block and through the core solver with the parts list.
void againstCore (const Parts& p)
{
    for (double travel : { 0.0, 0.4, 1.0 })
    {
        circuit::Circuit c;
        if (! buildFromList (c, p, travel)) { yes (std::string (p.id) + ": core circuit has an operating point", false); return; }
        Subject u (p.id);
        u.set ("level", 0.0).set ("position", 10.0 * travel).settle();
        Signal in (24000);
        for (size_t i = 0; i < in.size(); ++i) { const double t = (double) i / 48000.0; in[i] = (float) (0.16 * std::sin (2.0 * kPi * 196.0 * t) + 0.12 * std::sin (2.0 * kPi * 830.0 * t)); }
        const Signal got = u.run (in).l;
        dsp::Oversampler over; over.setFactor (2);
        double error = 0.0, power = 0.0, top = 0.0;
        for (size_t i = 0; i < in.size(); ++i)
        {
            const double want = over.process (in[i] * kVolts, [&] (double x) { return c.process (x); }) / kVolts;
            error += (got[i] - want) * (got[i] - want); power += want * want; top = std::max (top, std::abs (want));
        }
        char name[160];
        std::snprintf (name, sizeof name, "%s, travel %.1f, peak %.1f V: error against core/Circuit, dB", p.id, travel, top * kVolts);
        between (name, 10.0 * std::log10 (error / power), -400.0, -70.0);
    }
}
} // namespace

int main()
{
    for (const auto& e : expected) { smallSignal (e); voltages (e); }
    for (const auto& p : partsLists) againstCore (p);

    std::puts ("--- cup core: the other damping resistor");
    {
        Subject u ("filter.wah-cup");
        u.set ("level", 0.0).set ("damping", 1);
        const double want[3][3] { { 410, 22.6, 19.2 }, { 546, 21.8, 13.9 }, { 1641, 21.4, 4.9 } };
        for (int k = 0; k < 3; ++k)
        {
            u.set ("position", 5.0 * k);
            const auto p = Response (u).peak (want[k][0] * 0.7, want[k][0] * 1.5);
            const std::string at = "100 k, position " + std::to_string (5 * k) + ": ";
            near (at + "peak, dB", p.db, want[k][1], 0.3);
            share (at + "Q", p.q, want[k][2], 8.0);
        }
    }

    std::puts ("--- published measurements");
    // Measured on originals with coils of 510 mH: 2220 Hz with the pot at ground, 433 Hz
    // with all of it, Q about 10 and 2.5. Another coil moves both by the square root.
    for (const char* id : { "filter.wah-ring", "filter.wah-cube", "filter.wah-cup" })
    {
        const auto v = valuesOf (id);
        const double scale = std::sqrt (0.510 / v.coil);
        const auto high = Bench (v, 0.0).response().peak (1200.0, 4000.0), low = Bench (v, 1.0).response().peak (250.0, 700.0);
        share (std::string (id) + ", pot at ground, Hz", high.hz, 2220.0 * scale, 3.0);
        share (std::string (id) + ", pot full, Hz", low.hz, 433.0 * scale, 4.0);
        share (std::string (id) + ", pot at ground, Q", high.q, 2.5, 25.0);
        share (std::string (id) + ", pot full, Q", low.q, 10.0, 25.0);
    }
    for (const char* id : { "filter.wah-buffered", "filter.wah-bright" })
    {
        Subject u (id);
        double highest = -100.0, ends[2] {};
        u.set ("level", 0.0);
        for (int k = 0; k <= 10; ++k) { u.set ("position", k); const auto p = Response (u).peak (300.0, 2600.0); highest = std::max (highest, p.db); if (k == 0) ends[0] = p.hz; if (k == 10) ends[1] = p.hz; }
        share (std::string (id) + ", sweep from, Hz", ends[0], 450.0, 4.0);
        share (std::string (id) + ", sweep to, Hz", ends[1], std::string (id) == "filter.wah-bright" ? 1600.0 : 2200.0, 4.0);     // the maker prints 2.2 kHz for the GCB-95, a measured one had 2252
        if (std::string (id) == "filter.wah-bright") near (std::string (id) + ", highest peak, dB", highest, 18.0, 1.0); else near (std::string (id) + ", highest peak, dB", highest, 19.0, 2.0);
    }
    {
        Bench b (filter::wahs::bright(), 0.5, "e1");
        share ("filter.wah-bright, first collector, printed voltage", Bench (filter::wahs::bright(), 0.5).net.rest (1), 4.48, 6.0);
        share ("filter.wah-bright, first base, printed voltage", b.net.rest (2), 0.72, 6.0);
        near ("filter.wah-bright, first emitter, printed to one digit", b.net.rest (1), 0.10, 0.01);
        share ("filter.wah-bright, second emitter, printed voltage", b.net.rest (3), 3.3, 6.0);
        // Input impedance from the voltage left behind 70 k: v = z / (z + 70 k).
        Bench z (filter::wahs::bright(), 0.5, "in", 70.0e3);
        const Complex v = z.response (1).at (1000.0);
        share ("filter.wah-bright, input impedance at 1 kHz, ohm", std::abs (70.0e3 * v / (1.0 - v)), 69700.0, 5.0);
    }

    std::puts ("--- would a wrong part be noticed?");
    {
        const Point& want = expected[4].toe;
        const auto look = [&] (const filter::WahValues& v) { const Response r = Bench (v, 0.0315).response(); return violation (r.peak (want.hz * 0.6, want.hz * 1.7), r.gainDb (100.0), r.gainDb (5000.0), want); };
        auto coil = filter::wahs::bright(), emitter = coil, sweep = coil, damping = coil;
        coil.coil *= 1.1; emitter.emitterR = 470.0; sweep.sweepC = 12.0e-9; damping.dampingR = 39.0e3;
        between ("right parts, largest deviation over what is allowed", look (filter::wahs::bright()), 0.0, 1.0);
        between ("coil 10 % too large", look (coil), 1.05, 100.0);
        between ("emitter resistor 470 instead of 510 ohm", look (emitter), 1.05, 100.0);
        between ("sweep capacitor 12 instead of 10 nF", look (sweep), 1.05, 100.0);
        between ("damping resistor 39 instead of 33 k", look (damping), 1.05, 100.0);
    }

    std::puts ("--- extras, movement, cost");
    {
        Subject u ("filter.wah-bright");
        u.set ("level", 0.0).set ("position", 5.0);
        const Response wet (u);
        const Response dry (u.set ("mix", 0.0)), half (u.set ("mix", 50.0));
        double worst = 0.0, flat = 0.0;
        for (double hz : { 60.0, 400.0, 920.0, 2500.0, 9000.0, 18000.0 }) { worst = std::max (worst, std::abs (half.at (hz) - 0.5 * (wet.at (hz) + dry.at (hz)))); flat = std::max (flat, std::abs (dry.gainDb (hz))); }
        between ("half a mix is the mean of both ends, error", worst, 0.0, 2.0e-3);
        between ("dry signal, largest deviation, dB", flat, 0.0, 0.02);
        u.set ("mix", 100.0);
        // Pedal Min and Pedal Max move the two ends of the travel.
        for (const char* id : { "filter.wah-bright", "filter.wah-cup" })
        {
            Subject a (id), b (id);
            const auto apart = [&] { const Response x (a), y (b); double most = 0.0; for (double hz : { 100.0, 400.0, 900.0, 1600.0, 5000.0 }) most = std::max (most, std::abs (x.gainDb (hz) - y.gainDb (hz))); return most; };
            a.set ("min", 30.0).set ("max", 60.0).set ("position", 0.0); b.set ("position", 3.0);
            between (std::string (id) + ": heel with Pedal Min at 30 is position 3, dB apart", apart(), 0.0, 1.0e-4);
            a.set ("position", 10.0); b.set ("position", 6.0);
            between ("  toe with Pedal Max at 60 is position 6, dB apart", apart(), 0.0, 1.0e-4);
        }
        near ("Level at -6 dB", Response (u.set ("level", -6.0)).gainDb (920.0) - wet.gainDb (920.0), -6.0, 0.01);

        // The treadle thrown from heel to toe under a low tone must not click.
        u.set ("level", 0.0).set ("position", 0.0).settle();
        Signal s = sine (48000, 48000.0, 110.0, 0.05);
        u.run (s.data(), s.data(), 16000); u.set ("position", 10.0); u.run (s.data() + 16000, s.data() + 16000, 32000);
        double click = 0.0;
        for (double hz = 9000.0; hz < 20000.0; hz += 150.0) for (int at = 15900; at < 18500; at += 300) click = std::max (click, amplitude (s, at, 1200, 48000.0, hz));
        between ("9 to 20 kHz while the treadle is thrown, dB under the tone", db (click / 0.05), -300.0, -100.0);
    }
    for (const auto& e : expected)
    {
        Subject u (e.id);
        double folded = -300.0;
        for (double at : { 0.0, 5.0, 10.0 }) folded = std::max (folded, aliasDb (u.set ("position", at), 1000.0, -20.0));
        between (std::string (e.id) + ", folded harmonics of 1 kHz at -20 dBFS, dB", folded, -400.0, -80.0);
        u.set ("position", 5.0).settle();
        const Signal guitar = noise (48000, 0.3, 5);
        between (std::string (e.id) + ", share of one core, %", cost (u), 0.0, 6.0);
        double best = 1.0e9;
        // A wah is there to be moved: the same with the treadle on its way all the time.
        // Many short runs: on a busy machine some of them are left alone.
        for (int pass = 0; pass < 20; ++pass)
        {
            Signal l (guitar.begin(), guitar.begin() + 9600), r = l;
            const auto t0 = std::chrono::steady_clock::now();
            for (int at = 0; at < 9600; at += 480) { u.set ("position", 5.0 + 5.0 * std::sin (at * 0.0007)); u.run (l.data() + at, r.data() + at, 480); }
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
        }
        between ("  with the treadle moving, %", 500.0 * best, 0.0, 6.0);
    }
    {
        // Every sample found its solution, whatever the treadle did.
        long long failures = 0, broken = 0;
        for (const auto& e : expected)
        {
            const auto v = valuesOf (e.id);
            Bench b (v, 0.5);
            const Signal loud = noise (60000, 6.0, 8);
            for (int i = 0; i < 60000; ++i) { if (i % 16 == 0) b.net.setPot (1, v.pot, 0.5 + 0.48 * std::sin (i * 0.0021)); b.net.process (loud[(size_t) i]); }
            failures += b.net.stats().failures; broken += b.net.stats().notFinite;
        }
        between ("samples without a solution under 6 V of noise and a moving pot", (double) failures, 0, 0);
        between ("samples that were not finite", (double) broken, 0, 0);
    }
    for (const auto& e : expected) contract (e.id);
    return finish();
}
