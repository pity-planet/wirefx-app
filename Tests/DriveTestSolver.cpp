// The circuit solver of the drive family, part by part, against textbook formulas and
// against currents that have to add up to nothing at every node.
#include "DriveTestTools.h"

#include "../Source/dsp/effects/drive/Parts.h"

using namespace drivetest;
using drive::Net;
using circuit::kVt;

namespace
{
struct Rig
{
    Net net;
    Net::State state;
    bool ok = false;
    double fs;
    Rig (const std::string& text, double rate = 192000.0, std::vector<drive::Selector> selectors = {}, bool whole = false) : fs (rate)
    {
        ok = net.compile (text, selectors, whole) && net.prepare (rate, state);
        if (! ok) std::printf ("      %s\n", net.error().c_str());
    }
    double at (const char* node) const { return node[0] == '0' && node[1] == 0 ? 0.0 : net.voltage (state, node); }
    void turn (const char* pot, double position) { net.setPot (net.pot (pot), position); net.settle (state); }
    // Gain and phase at one frequency.
    Cx gain (double hz, double volts = 1.0e-3)
    {
        net.settle (state);
        const double rest = net.process (state, 0.0);
        const auto n = (size_t) std::lround (fs / hz * std::max (10.0, std::ceil (hz * 0.02)));
        Cx in = 0.0, out = 0.0;
        for (size_t i = 0; i < 3 * n; ++i)
        {
            const double x = volts * std::sin (2.0 * kPi * hz * (double) i / fs), y = net.process (state, x) - rest;
            if (i < 2 * n) continue;
            const Cx turn = std::polar (1.0, -2.0 * kPi * hz * (double) i / fs);
            in += x * turn; out += y * turn;
        }
        return out / in;
    }
};

// Root of a rising function.
template <typename Fn>
double root (double lo, double hi, Fn&& f) { for (int i = 0; i < 200; ++i) { const double m = 0.5 * (lo + hi); (f (m) < 0.0 ? lo : hi) = m; } return 0.5 * (lo + hi); }

double junction (double v, double is, double n = 1.0) { return is * (std::exp (v / (n * kVt)) - 1.0); }

// Ebers-Moll currents into collector and base of an npn; for a pnp turn all signs round.
void ebersMoll (double vb, double vc, double ve, const drive::parts::Bipolar& m, double& ic, double& ib)
{
    const double s = m.pnp ? -1.0 : 1.0, f = junction (s * (vb - ve), m.is), r = junction (s * (vb - vc), m.is);
    ic = s * (f - r * (1.0 + 1.0 / m.br));
    ib = s * (f / m.bf + r / m.br);
}
double squareLaw (double vgs, double vds, double beta, double vt, double lambda)
{
    const double over = vgs - vt;
    if (over <= 0.0) return 0.0;
    return (vds < over ? beta * (2.0 * over * vds - vds * vds) : beta * over * over) * (1.0 + lambda * vds);
}
} // namespace

int main()
{
    using namespace drive::parts;

    section ("Linear parts");
    {
        Rig r ("IN in; R R1 in out 10k; C C1 out 0 10n; OUT out");
        for (double hz : { 100.0, 1591.5, 8000.0 }) close ("RC low-pass at " + std::to_string ((int) hz) + " Hz, dB", db (std::abs (r.gain (hz))), -10.0 * std::log10 (1.0 + std::pow (2.0 * kPi * hz * 1.0e-4, 2.0)), 0.03);
        const struct { char taper; double low, mid, high; } tapers[] { { 'A', 0.075, 0.15, 0.575 }, { 'B', 0.25, 0.5, 0.75 }, { 'C', 0.425, 0.85, 0.925 }, { 'S', 0.075, 0.5, 0.925 }, { 'W', 0.075, 0.5, 0.925 } };
        for (const auto& t : tapers)
        {
            Rig p (std::string ("IN in; V V1 top 0 1; R R0 in x 1k; P POT 0 out top 1M ") + t.taper + "; R R9 out x 1000M; OUT out");
            double off = 0.0;
            for (auto [x, want] : { std::pair (0.25, t.low), std::pair (0.5, t.mid), std::pair (0.75, t.high) }) { p.turn ("POT", x); off = std::max (off, std::abs (p.at ("out") - want)); }
            within (std::string ("track ") + t.taper + " at 25, 50 and 75 %, largest error", off, 0.0, 6.0e-4);
        }
        Rig sw ("IN in; V V1 top 0 1; R R0 in 0 1k; [s=a|c] R R1 top out 1k; [s=b] R R2 top out 3k; R R3 out 0 1k; OUT out", 48000.0, { { "s", { "a", "b", "c" } } });
        double v[3]; for (int i = 0; i < 3; ++i) { sw.net.setSelector (0, i); sw.net.settle (sw.state); v[i] = sw.at ("out"); }
        close ("switched parts: choice a, V", v[0], 0.5, 1.0e-6); close ("switched parts: choice b, V", v[1], 0.25, 1.0e-6); close ("switched parts: choice c, V", v[2], 0.5, 1.0e-6);
    }

    section ("Diodes");
    {
        const Diode si = *find (kDiodes, "1N4148"), led = *find (kDiodes, "LEDRED"), ge = *find (kDiodes, "1N34A");
        const auto level = [] (const char* text) { Rig r (std::string ("V V1 top 0 3; IN in; R R0 in 0 1k; R R1 top out 1k; OUT out; ") + text); return r.at ("out"); };
        close ("one, V", level ("D D1 out 0 1N4148"), root (0, 3, [&] (double v) { return junction (v, si.is, si.n) - (3 - v) / 1000; }), 1.0e-5);
        close ("two in series, V", level ("D D1 out m 1N4148; D D2 m 0 1N4148"), root (0, 3, [&] (double v) { return junction (v / 2, si.is, si.n) - (3 - v) / 1000; }), 1.0e-5);
        close ("germanium, reversed one beside it, V", level ("D D1 out 0 1N34A; D D2 0 out 1N34A"), root (0, 3, [&] (double v) { return junction (v, ge.is, ge.n) - junction (-v, ge.is, ge.n) - (3 - v) / 1000; }), 1.0e-5);
        const double i = root (0, 3.0e-3, [&] (double c) { return si.n * kVt * std::log (c / si.is + 1) + led.n * kVt * std::log (c / led.is + 1) - (3 - 1000 * c); });
        close ("silicon and LED in series, V", level ("D D1 out m 1N4148; D D2 m 0 LEDRED"), 3 - 1000 * i, 1.0e-4);
        const Diode z = *find (kZeners, "BZB984C3V3");
        close ("back-to-back zeners, V", level ("Z Z1 out 0 BZB984C3V3"), root (0, 3, [&] (double v) { return 2 * z.is * std::sinh (v / (z.n * kVt)) - (3 - v) / 1000; }), 1.0e-5);

        // The mean over a step, against the same clipper calculated in 400 pieces per step.
        Rig c ("IN in; R R1 in out 2.2k; D D1 out 0 1N4148; D D2 0 out 1N4148; OUT out", 384000.0);
        double last = 0.0, off = 0.0, sum = 0.0;
        for (int n = 1; n < 2000; ++n)
        {
            const double a = 8.0 * std::sin (2.0 * kPi * 7000.0 * (n - 1) / 384000.0), b = 8.0 * std::sin (2.0 * kPi * 7000.0 * n / 384000.0);
            const double y = c.net.process (c.state, b), mean = (y + 0.5 * last) / 1.5; last = y; // the filter behind it, backwards
            double exact = 0.0;
            for (int k = 0; k < 400; ++k) { const double p = a + (b - a) * (k + 0.5) / 400.0; exact += root (-1.5, 1.5, [&] (double v) { return junction (v, si.is, si.n) - junction (-v, si.is, si.n) - (p - v) / 2200.0; }) / 400.0; }
            if (n > 1) { off += (mean - exact) * (mean - exact); sum += exact * exact; }
        }
        within ("mean of a hard-driven clipper over each step, error, dB", 10.0 * std::log10 (off / sum), -200.0, -60.0);
    }

    section ("Transistors: currents at the nodes, from the textbook law and the voltages found");
    {
        // Collector, base and emitter fed through resistors; what the law says flows in has to come through them.
        const auto kirchhoff = [] (const char* model, const char* kind, double supply, double rb, double rc, double re)
        {
            char text[256];
            std::snprintf (text, sizeof text, "V V1 s 0 %g; IN in; R R0 in 0 1k; R RB s b %g; R RC s c %g; R RE e 0 %g; %s Q1 c b e %s; OUT c", supply, rb, rc, re, kind, model);
            Rig r (text);
            const Bipolar m = *find (kBipolars, model);
            const double vc = r.at ("c"), vb = r.at ("b"), ve = r.at ("e");
            double ic, ib;
            ebersMoll (vb, vc, ve, m, ic, ib);
            const double leak = m.leakage * (m.pnp ? -1.0 : 1.0) * (1.0 - std::exp (-std::max (m.pnp ? vb - vc : vc - vb, 0.0) / kVt)); // from collector to base
            const double emitter = std::abs (ve / re);
            return std::max (std::abs ((supply - vc) / rc - ic - leak), std::abs ((supply - vb) / rb - ib + leak)) / emitter;
        };
        within ("npn in its normal range, error / emitter current", kirchhoff ("2SC2240", "Q", 9, 2.0e6, 4700, 1000), 0, 1.0e-4);
        within ("npn saturated", kirchhoff ("2SC2240", "Q", 9, 2.0e4, 10000, 100), 0, 1.0e-4);
        within ("pnp", kirchhoff ("2SA970", "Q", -9, 1.0e6, 4700, 1000), 0, 1.0e-4);
        within ("germanium pnp with leakage", kirchhoff ("OC44", "Q", -9, 4.7e5, 10000, 3900), 0, 1.0e-4);

        Rig d ("V V1 s 0 9; IN in; R R0 in 0 1k; R RB s b 4.7M; R RC s c 4.7k; R RE e 0 1k; Q Q1 c b e 2N5306; OUT c");
        const Bipolar m = *find (kBipolars, "2N5306");
        double ic1, ib1, ic2, ib2; ebersMoll (d.at ("b"), d.at ("c"), d.at ("Q1_middle"), m, ic1, ib1); ebersMoll (d.at ("Q1_middle"), d.at ("c"), d.at ("e"), m, ic2, ib2);
        const double leak = (d.at ("Q1_middle") - d.at ("e")) / kDarlingtonLeak;
        within ("darlington: the inner emitter feeds the second base and the leak", std::abs (ic1 + ib1 - ib2 - leak) / ib2, 0, 1.0e-3);
        within ("darlington: collector current", std::abs ((9 - d.at ("c")) / 4700 - ic1 - ic2) / ic2, 0, 1.0e-3);

        for (double rd : { 1000.0, 47000.0 })
        {
            const Jfet j = *find (kJfets, "2N5457");
            char text[200]; std::snprintf (text, sizeof text, "V V1 s 0 9; IN in; R R0 in g 1k; R RD s d %g; R RS k 0 470; J Q1 d g k 2N5457; OUT d", rd);
            Rig r (text);
            const double id = r.at ("k") / 470.0;
            within (rd < 5000 ? "jfet saturated: drain current off the law" : "jfet in its triode region", std::abs (squareLaw (-r.at ("k"), r.at ("d") - r.at ("k"), j.idss / (j.vp * j.vp), j.vp, j.lambda) / id - 1.0), 0, 1.0e-4);
        }
        const Mosfet f = *find (kMosfets, "BS170");
        Rig mos ("V V1 s 0 9; IN in; R R0 in 0 1k; R R1 d g 470k; R R2 g 0 470k; R RD s d 10k; R RS k 0 470; M Q1 d g k BS170; OUT d");
        within ("mosfet: drain current off the law", std::abs (squareLaw (mos.at ("g") - mos.at ("k"), mos.at ("d") - mos.at ("k"), 0.5 * f.k, f.vt, f.lambda) / (mos.at ("k") / 470.0) - 1.0), 0, 1.0e-3);
        Rig body ("V V1 s 0 -3; IN in; R R0 in 0 1k; R RD s d 1k; M Q1 d 0 0 BS170; OUT d");
        close ("mosfet: body diode, V", body.at ("d"), -root (0, 3, [&] (double v) { return junction (v, f.bodyIs) - (3 - v) / 1000; }), 1.0e-4);

        const Inverter c = *find (kInverters, "CD4049UB");
        Rig inv ("V V1 s 0 5; IN in; R R0 in 0 1k; R R1 x y 1M; I IC1 x y s 0 CD4049UB; OUT y");
        const double same = root (0, 5, [&] (double v) { return squareLaw (v, v, 0.5 * c.kn, c.vtn, c.lambda) - squareLaw (5 - v, 5 - v, 0.5 * c.kp, c.vtp, c.lambda); });
        close ("cmos inverter: rest between the rails, V", inv.at ("y"), same, 1.0e-4);

        const Triode t = *find (kTriodes, "12AX7");
        Rig tube ("V V1 s 0 250; IN in; R R0 in g 1k; R RP s p 100k; R RK k 0 1.5k; T V1 p g k 12AX7; OUT p");
        const double vk = tube.at ("k"), vp = tube.at ("p") - vk, e1 = vp / t.kp * std::log (1.0 + std::exp (t.kp * (1.0 / t.mu - vk / std::sqrt (t.kvb + vp * vp))));
        close ("triode: plate current against its law, mA", 1000.0 * vk / 1500.0, 1000.0 * 2.0 * std::pow (e1, t.ex) / t.kg1, 1.0e-3);
    }

    section ("Op-amps");
    {
        Rig r ("IN in; U U1 in m out TL072 12 -12; R R1 m 0 1k; R R2 m out 99k; OUT out", 384000.0);
        for (double hz : { 1000.0, 20000.0 }) close ("gain of 100 at " + std::to_string ((int) hz) + " Hz with 3 MHz bandwidth, dB", db (std::abs (r.gain (hz))), db (std::abs (1.0 / (0.01 + Cx (1.0 / 2.0e5, hz / 3.0e6)))), 0.1);
        Rig slow ("IN in; U U1 in m out LM308 8 -8; R R1 m out 10k; OUT out", 1.0e6);
        double y = 0.0, before = 0.0, steepest = 0.0;
        for (int i = 0; i < 200; ++i) { y = slow.net.process (slow.state, i < 10 ? 0.0 : 5.0); steepest = std::max (steepest, (y - before) * 1.0e6); before = y; }
        close ("steepest slope after a step, V/us", steepest / 1.0e6, 0.3, 0.003);
        close ("and where it ends, V", y, 5.0, 0.01);
        for (double in : { 20.0, -20.0 }) { for (int i = 0; i < 400; ++i) y = slow.net.process (slow.state, in); within (in > 0 ? "upper rail 8 V: output" : "lower rail -8 V: output", y * (in > 0 ? 1 : -1), 7.8, 8.1); }
        Rig buffer ("IN in; U U1 in out out TL072 8 1; OUT out");
        close ("buffer inside its rails, V", buffer.net.process (buffer.state, 4.0), 4.0, 1.0e-6); within ("buffer beyond them, V", buffer.net.process (buffer.state, 12.0), 7.9, 8.1);
    }

    section ("Transformer");
    {
        Rig r ("IN in; X T1 a 0 b in 0 42TM018; R R1 a 0 1M; R R2 b 0 1M; R R3 a out 1M; R R4 out 0 1000M; OUT out", 192000.0);
        close ("half winding against the driven one at 1 kHz, dB", db (std::abs (r.gain (1000.0))), db (0.5), 0.1);
        const double corner = 1000.0 / (2.0 * kPi * 5.3); // winding resistance against magnetising inductance
        close ("at the frequency where the inductance equals the winding, dB", db (std::abs (r.gain (std::round (corner)))), db (0.5) - 3.01, 0.15);
        close ("one half in phase, degrees", std::arg (r.gain (1000.0)) * 180.0 / kPi, 0.0, 3.0);
        Rig other ("IN in; X T1 a 0 b in 0 42TM018; R R1 a 0 1M; R R2 b 0 1M; R R3 b out 1M; R R4 out 0 1000M; OUT out", 192000.0);
        close ("the other half opposite, degrees", std::abs (std::arg (other.gain (1000.0))) * 180.0 / kPi, 180.0, 3.0);
    }

    section ("Cuts and rest");
    {
        const char* text = "V V1 va 0 9; V V2 vb 0 4.5; IN in; C C1 in a 47n; R R1 a vb 470k; QB Q1 va a b 2SC2240; R R2 b 0 10k; R> R3 b c 10k; C C2 c 0 10n; D D1 c d 1N4148; D D2 d m 1N4148; D D3 m c LEDRED; R R4 d vb 1k; OUT c";
        Rig cut (text), whole (text, 192000.0, {}, true);
        yes ("the text's cuts make more pieces", cut.net.numPieces() > whole.net.numPieces());
        double off = 0.0, sum = 0.0, creep = 0.0;
        const double rest = whole.at ("c");
        for (int i = 0; i < 4000; ++i) creep = std::max (creep, std::abs (cut.net.process (cut.state, 0.0) - rest));
        within ("no thump after settle(), V", creep, 0.0, 1.0e-5);
        for (int i = 0; i < 40000; ++i) { const double x = 2.0 * std::sin (i * 0.02) + 0.3 * std::sin (i * 0.31), a = cut.net.process (cut.state, x), b = whole.net.process (whole.state, x); if (i > 4000) { off += (a - b) * (a - b); sum += (b - rest) * (b - rest); } }
        within ("cut against whole, dB", 10.0 * std::log10 (off / sum), -200.0, -60.0);
        yes ("no failures", cut.state.stats.failures == 0 && whole.state.stats.failures == 0);
    }

    section ("Mistakes in the text are named");
    for (const char* text : { "IN in; R R1 in out 10x; OUT out", "IN in; D D1 in out 1N9999; OUT out", "R R1 a b 1k; OUT a", "IN in; W W1 in out 1k; OUT out", "IN in; [no=one] R R1 in out 1k; OUT out", "IN in; P P1 in out out 10k Q; OUT out" })
    {
        Net n;
        const bool refused = ! n.compile (text, {});
        yes ("\"" + n.error() + "\"", refused && ! n.error().empty());
    }
    return finish();
}
