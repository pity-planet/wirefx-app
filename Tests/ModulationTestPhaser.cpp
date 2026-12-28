// The phasers. Their audio paths stand still here and are compared with complete
// netlists; the blocks are then checked for speed, sweep and signal flow.
#include "ModulationTestTools.h"

#include "../Source/dsp/effects/modulation/PhaserVoices.h"

using namespace modulationtest;
namespace mod = mr::modulation;

namespace
{
constexpr double kRate = 96000.0;
using Path = std::function<double (double)>;

double measured (const Path& run, double hz, double amp = 1.0e-3)
{
    const int skip = (int) (0.25 * kRate), n = (int) std::lround (std::max (4.0, std::round (0.06 * hz)) * kRate / hz);
    Complex sum = 0.0; double weight = 0.0;
    for (int i = 0; i < skip + n; ++i)
    {
        const double y = run (amp * std::sin (2.0 * kPi * hz * i / kRate));
        if (i < skip) continue;
        const double w = 1.0 - std::cos (2.0 * kPi * (i - skip + 0.5) / n);
        sum += w * y * std::polar (1.0, -2.0 * kPi * hz * i / kRate); weight += w;
    }
    return db (std::abs (sum) * 2.0 / weight / amp);
}
double lowest (const std::function<double (double)>& level, double about, double width = 1.35)
{
    double lo = about / width, hi = about * width;
    for (int round = 0; round < 3; ++round)
    {
        double best = 1.0e9, at = lo;
        const double step = std::pow (hi / lo, 1.0 / 14.0);
        for (int i = 0; i <= 14; ++i) { const double f = lo * std::pow (step, i), g = level (f); if (g < best) { best = g; at = f; } }
        lo = at / step; hi = at * step;
    }
    return std::sqrt (lo * hi);
}
// Same shape as the solved circuit, whatever the overall gain: spread of the difference.
void shape (const std::string& name, const std::function<double (double)>& got, const std::function<double (double)>& want, double tolerance, double* gain = nullptr, double last = 9000.0)
{
    double low = 1.0e9, high = -1.0e9, top = -1.0e9;
    for (double f = 60.0; f < last; f *= 1.17) top = std::max (top, want (f));
    for (double f = 60.0; f < last; f *= 1.17)
    {
        if (want (f) < top - 12.0) continue; // the flanks of a notch are compared by its place
        const double e = got (f) - want (f);
        low = std::min (low, e); high = std::max (high, e);
    }
    if (gain != nullptr) *gain = 0.5 * (low + high);
    between (name + ", spread of the error in dB", high - low, 0.0, tolerance);
}
std::string value (double v) { char s[40]; std::snprintf (s, sizeof s, "%.8g", v); return s; }
double beside (double a, double b) { return a * b / (a + b); }

// Two op-amp resistors of `r`, a capacitor to the + pin and `ohms` from there to ground.
std::string stage (const std::string& in, const std::string& out, const std::string& id, const char* r, const char* c, double ohms)
{
    return "R " + in + " m" + id + " " + r + "\nR m" + id + " " + out + " " + r + "\nC " + in + " p" + id + " " + c + "\nR p" + id + " 0 " + value (ohms) + "\nO p" + id + " m" + id + " " + out + "\n";
}
std::string fourStages (double ohms) { return stage ("e", "s1", "1", "10k", "47n", ohms) + stage ("s1", "s2", "2", "10k", "47n", ohms) + stage ("s2", "s3", "3", "10k", "47n", ohms) + stage ("s3", "s4", "4", "10k", "47n", ohms); }

void amber()
{
    std::printf ("--- orange phasers\n");
    mod::Curve mixer; mod::traceMixer (mixer);
    mod::AmberVoice v; v.prepare (kRate, 0); v.mixer = &mixer;
    const auto gateFor = [] (double ohms) { return ohms <= 0.0 ? 0.0 : 1.0 / ohms / (2.0 * mod::FetStage::kBeta); }; // small-signal resistance of the channel
    const auto level = [&] (mod::AmberControl c) { return [&v, c] (double f) { v.reset(); return measured ([&] (double x) { return v.run (x, c); }, f, 1.0e-4); }; };
    const std::string in = "V in\nR in a 10k\nC a b 10n\nR b 0 470k\nF b e\n", sum = "R e x 150k\nR s4 x 150k\nR x y 150k\nO 0 x y\nC y o 47n\nR o 0 150k\n";

    const double notches[3][3] { { 0.0, 58.43, 340.6 }, { 10.0e3, 198.7, 1158.0 }, { 1.5e3, 993.8, 5793.0 } }; // channel, specification
    for (const auto& n : notches)
    {
        const auto l = level ({ gateFor (n[0]), 1.0, 1.0 });
        const double first = lowest (l, n[1]), second = lowest (l, n[2]);
        within (text ("90: lower notch with the channel at %.1fk, Hz (specification)", n[0] / 1000.0), first, n[1], 3.0);
        within (text ("90: upper notch with the channel at %.1fk, Hz (specification)", n[0] / 1000.0), second, n[2], 3.0);
        between ("90: depth of the lower notch, dB", l (first) - l (1.0e4 * 0.9), -120.0, -30.0);
    }
    for (double ohms : { 10.0e3, 2.0e3 })
    {
        const Nodal paper (in + fourStages (beside (24.0e3, ohms)) + sum);
        shape (text ("90: response with the channel at %.0fk", ohms / 1000.0), level ({ gateFor (ohms), 1.0, 1.0 }), [&paper] (double f) { return paper.gain (f, "o"); }, 0.6);
    }
    {
        const auto l = level ({ gateFor (10.0e3), 1.0, 1.0, false, true });
        const Nodal paper (in + fourStages (beside (24.0e3, 10.0e3)) + "R s4 m2 24k\n" + sum);
        shape ("90 with regeneration: response with the channel at 10k", l, [&paper] (double f) { return paper.gain (f, "o"); }, 0.6);
        within ("90 with regeneration: lower notch, Hz (specification)", lowest (l, 216.9), 216.9, 4.0);
        within ("90 with regeneration: upper notch, Hz (specification)", lowest (l, 988.1), 988.1, 4.0);
    }
    for (auto [ohms, want] : { std::pair (0.0, 169.3), std::pair (5.0e3, 846.8) })
        within (text ("45: notch with the channel at %.0fk, Hz (specification)", ohms / 1000.0), lowest (level ({ gateFor (ohms), 1.0, 1.0, true }), want), want, 3.0);
    {
        const Nodal paper ("V in\nR in a 10k\nC a b 10n\nR b 0 470k\nO b g e\nR g e 10k\nR g 0 20k\n" + stage ("e", "s1", "1", "10k", "47n", beside (20.0e3, 5.0e3)) + stage ("s1", "s2", "2", "10k", "47n", beside (20.0e3, 5.0e3)) + "R e x 10k\nR s2 x 10k\nF x y\nC y o 47n\nR o 0 150k");
        double gain = 0.0;
        shape ("45: response with the channel at 5k", level ({ gateFor (5.0e3), 1.0, 1.0, true }), [&paper] (double f) { return paper.gain (f, "o"); }, 0.4, &gain);
        near ("45: level against the solved circuit, dB", gain, 0.0, 0.3);
    }
    // Mixer transistor: collector at rest and gain against a hand calculation.
    {
        mr::circuit::Circuit c;
        c.supply ("ref", "0", 4.32); c.R ("ref", "b", 75.0e3); c.R ("b", "c", 150.0e3); c.R ("c", "0", 56.0e3); c.bjt ("c", "b", "ref", { 1.0e-14, 350.0, 4.0, true }); c.output ("c");
        yes ("mixer: bias found", c.prepare (48000.0)); c.process (0.0);
        between ("mixer: collector voltage (2.65 V measured on a clone)", c.out (0), 2.2, 3.4);
        const double current = c.out (0) / 56.0e3, load = 1.0 / (1.0 / 56.0e3 + 1.0 / 150.0e3 + 1.0 / 150.0e3), open = current / 0.02585 * load; // open-loop gain
        within ("mixer: gain for the mean of both inputs", (mixer (0.001) - mixer (-0.001)) / 0.002, -2.0 * open / (open + 3.0 + 150.0e3 / (350.0 / (current / 0.02585)) * 1.0), 3.0);
    }
    // The square law of the channel: with little overdrive it bends a positive signal
    // more than a negative one, and the second harmonic grows with the level.
    double last = -1.0e9;
    bool rising = true;
    for (double amp : { 0.003, 0.01, 0.03, 0.1 })
    {
        Signal y (48000); v.reset();
        for (size_t i = 0; i < y.size(); ++i) y[i] = (float) v.run (amp * std::sin (2.0 * kPi * 500.0 * (double) i / kRate), { 0.1, 1.0, 1.0 });
        const double second = db (std::abs (tone (y, 24000, 24000, kRate, 1000.0)) / std::abs (tone (y, 24000, 24000, kRate, 500.0)));
        std::printf ("      second harmonic at %3.0f mV: %.1f dB\n", 1000.0 * amp, second);
        rising = rising && second > last + 6.0; last = second;
    }
    yes ("90: second harmonic grows with the level, as with a square law", rising);
    {
        Signal y (48000); v.reset();
        for (size_t i = 0; i < y.size(); ++i) y[i] = (float) v.run (0.1 * std::sin (2.0 * kPi * 500.0 * (double) i / kRate), { 0.1, 1.0, 1.0, true });
        between ("45: second harmonic at 100 mV, linear stages, dB", db (std::abs (tone (y, 24000, 24000, kRate, 1000.0)) / std::abs (tone (y, 24000, 24000, kRate, 500.0))), -400.0, -90.0);
    }
}

void current()
{
    std::printf ("--- transconductance phaser\n");
    within ("control current for a corner of 500 Hz, uA (specification)", 1.0e6 * mod::CurrentStage::currentFor (500.0), 32.0, 5.0);
    mod::CurrentStage s; s.prepare (kRate, 27.0e3);
    const double bias = mod::CurrentStage::currentFor (500.0);
    double worst = 0.0;
    for (double f : { 50.0, 200.0, 500.0, 1500.0, 6000.0 }) { s.reset(); worst = std::max (worst, std::abs (measured ([&] (double x) { return s.run (x, bias); }, f))); }
    between ("one stage passes everything, error in dB (specification 0.3)", worst, 0.0, 0.1);

    mod::CurrentVoice v; v.prepare (kRate, 0);
    // The whole circuit: the transconductor as a controlled source, gm = I / 2 Vt.
    const auto paper = [] (double amps, bool colour, bool wetOnly = false)
    {
        const std::string gm = value (amps / (2.0 * 0.02585));
        std::string n = "V in\nR in a 100k\nC a b 6.8n\nR b 0 470k\nO b k s0\nR k 0 4.7k\nR k s0 4.7k\n";
        for (int i = 0; i < 4; ++i)
        {
            const std::string from = "s" + std::to_string (i), to = "s" + std::to_string (i + 1), id = std::to_string (i);
            n += "R " + from + " q" + id + (i == 0 ? " 30k\n" : " 27k\n") + "R q" + id + " 0 1k\nR q" + id + " " + to + " 27k\nC " + from + " t" + id + " 6.8n\nG t" + id + " 0 q" + id + " 0 " + gm + "\nF t" + id + " " + to + "\n";
        }
        n += "R s4 d 3.3k\nR d 0 4.7k\nR d f 27k\nC f g 100n\nR g a 270k\n" + std::string (colour ? "R g a 1\n" : "R g 0 1\n");
        n += std::string (wetOnly ? "" : "R s0 o 30k\n") + "R s4 o 27k\nC o y 100n\nR y 0 470k\n";
        return Nodal (n);
    };
    for (bool colour : { false, true })
    {
        v.input.set (v.colour.through, colour ? 1.0 : 1.0e9); v.input.set (v.colour.ground, colour ? 1.0e9 : 1.0);
        const auto level = [&] (double f) { v.reset(); return measured ([&] (double x) { return v.run (x, { bias, 1.0, 1.0, colour }); }, f); };
        const Nodal n = paper (bias, colour);
        double gain = 0.0;
        shape (colour ? "Color on: response with the corner at 500 Hz" : "Color off: response with the corner at 500 Hz", level, [&n] (double f) { return n.gain (f, "y"); }, 0.5, &gain);
        near ("level against the solved circuit, dB", gain, 0.0, 0.3);
        if (colour) continue;
        within ("lower notch against the corner (specification)", lowest (level, 207.0) / 500.0, 0.4142, 3.0);
        within ("upper notch against the corner (specification)", lowest (level, 1207.0) / 500.0, 2.414, 3.0);
    }
}

void vibe()
{
    std::printf ("--- lamp and photocell vibe\n");
    // Ideal splitters first: both phases at full size and without source resistance.
    const double farads[4] { 15.0e-9, 220.0e-9, 470.0e-12, 4.7e-9 };
    const double notches[3][3] { { 10.0e3, 161.0, 8526.0 }, { 30.0e3, 68.24, 3608.0 }, { 100.0e3, 22.61, 1197.0 } };
    for (const auto& n : notches)
    {
        std::array<mod::VibeStage, 4> s;
        for (size_t i = 0; i < 4; ++i) s[i].prepare (kRate, farads[i]);
        const auto level = [&] (double f) { for (auto& x : s) x.reset(); return measured ([&] (double x) { double y = x; for (auto& t : s) y = t.run (-y, y, n[0], 0.0); return x + y; }, f); };
        if (n[1] > 40.0) within (text ("ideal splitters, cells at %.0fk: lower notch, Hz (specification)", n[0] / 1000.0), lowest (level, n[1]), n[1], 4.0);
        within (text ("ideal splitters, cells at %.0fk: upper notch, Hz (specification)", n[0] / 1000.0), lowest (level, n[2], 1.2), n[2], 4.0);
    }
    // The real stages: collector resistance of 4.7k ahead of each capacitor.
    mod::VibeCurves curves; curves.trace();
    mod::VibeVoice v; v.prepare (kRate, 0); v.curves = &curves;
    const auto slope = [] (const mod::Curve& c) { return (c (0.001) - c (-0.001)) / 0.002; };
    const double up = slope (curves.upper), down = slope (curves.lower), ec = slope (curves.collector), ee = slope (curves.emitter);
    // Feedback from the 1.2k at the third emitter to the first: a gain of (3.3 + 1.2) / 1.2, less the finite loop gain.
    within ("preamp: gain to the lower phase", down, 3.75, 6.0);
    within ("preamp: gain to the upper phase", up, -3.75 * 4.7 / 4.5, 6.0);
    within ("splitter: gain to the emitter", ee, 0.98, 1.5);
    between ("splitter: collector against emitter, 4.7k each and the bias divider", -ec / ee, 1.0, 1.2);
    for (double cell : { 15.0e3, 60.0e3 })
    {
        const auto theory = [&] (double f)
        {
            const Complex s (0.0, 2.0 * kPi * f);
            Complex a = up, b = down;
            for (int i = 0; i < 4; ++i)
            {
                const Complex y1 = 1.0 / (4700.0 + 1.0 / (s * farads[i])), y2 = 1.0 / (cell + 4700.0 + 1.0 / (s * 1.0e-6)), node = (y1 * a + y2 * b) / (y1 + y2);
                a = ec * node; b = ee * node;
                if (i == 3) return db (std::abs ((down + node) / 3.0 * 47.0 / 69.0));
            }
            return 0.0;
        };
        double gain = 0.0;
        shape (text ("cells at %.0fk: response of the whole path", cell / 1000.0), [&] (double f) { v.reset(); return measured ([&] (double x) { return v.run (x, { cell, 1.0 / 3.0, 1.0 / 3.0, 0.0 }); }, f); }, theory, 0.6, &gain);
        near ("level against the solved circuit, dB", gain, 0.0, 0.3);
    }
    // Clipping: the third transistor cuts off when its emitter has lost its 3 V of bias.
    between ("preamp: emitter for +3 V at the base, volts", curves.lower (3.0), 2.5, 6.0);
    between ("preamp: emitter for -3 V at the base, volts", curves.lower (-3.0), -4.6, -2.4);
}

void tower()
{
    std::printf ("--- six-stage phasor\n");
    for (auto [ohms, want] : { std::pair (220.0e3, 106.4), std::pair (beside (220.0e3, 10.0e3), 2447.0) })
    {
        // Corner of one stage: input and output a quarter turn apart.
        mod::AllPass s; s.prepare (kRate, 6.8e-9);
        const auto lag = [&, o = ohms] (double f)
        {
            s.reset(); Complex sum = 0.0;
            for (int i = 0; i < 96000; ++i) { const double y = s.run (std::sin (2.0 * kPi * f * i / kRate), 1.0 / o); if (i >= 48000) sum += y * std::polar (1.0, -2.0 * kPi * f * i / kRate); }
            return std::arg (sum * Complex (0.0, 1.0));
        };
        double lo = want / 1.3, hi = want * 1.3;
        for (int k = 0; k < 20; ++k) { const double f = std::sqrt (lo * hi); (std::abs (lag (f)) > 0.5 * kPi ? lo : hi) = f; }
        within (text ("stage corner with %.1fk, Hz (specification)", ohms / 1000.0), std::sqrt (lo * hi), want, 3.0);
    }
    mod::Tower t; t.prepare (kRate);
    const double r = beside (220.0e3, 10.0e3);
    for (double feedback : { 0.0, 1.0 })
    {
        t.mix.set (t.parts.feedback.low, 10.0e3 * feedback + 1.0); t.mix.set (t.parts.feedback.high, 10.0e3 * (1.0 - feedback) + 1.0);
        std::string n = "V in\nC in a 47n\nR a 0 390k\nF a e\nR e m 4.7k\nR m s0 4.7k\nC m s0 1n\nO v m s0\n";
        for (int i = 0; i < 6; ++i) n += stage ("s" + std::to_string (i), "s" + std::to_string (i + 1), "x" + std::to_string (i), "4.7k", "6.8n", r);
        n += "C s6 w 0.47u\nR w k " + value (10.0e3 * (1.0 - feedback) + 1.0) + "\nR k 0 " + value (10.0e3 * feedback + 1.0) + "\nR k v 6.2k\nR v 0 4.7k\nC v 0 3.3n\nR w i 4.7k\nR i z 4.7k\nC i z 1n\nO 0 i z\nC z y 0.15u\nR y o 12k\nR e o 12k\nC o 0 470p\n";
        const Nodal paper (n);
        const auto level = [&] (double f) { t.reset(); return measured ([&] (double x) { return t.run (x, 1.0 / r); }, f); };
        double gain = 0.0;
        shape (text ("Feedback at %.0f: response with cells at 10k", 10.0 * feedback), level, [&paper] (double f) { return paper.gain (f, "o"); }, 1.0, &gain, 5500.0);
        near ("level against the solved circuit, dB", gain, 0.0, 0.5);
        if (feedback > 0.0) continue;
        const auto solved = [&paper] (double f) { return paper.gain (f, "o"); };
        // The figures of the specification are those of six stages alone; couplings and
        // small capacitors around them move the outer notches of the complete circuit.
        std::array<mod::AllPass, 6> six; for (auto& s : six) s.prepare (kRate, 6.8e-9);
        const auto alone = [&] (double f) { for (auto& s : six) s.reset(); return measured ([&] (double x) { double y = x; for (auto& s : six) y = s.run (y, 1.0 / r); return x + y; }, f); };
        for (double ratio : { 0.2679, 1.0, 3.732 })
        {
            within (text ("six stages alone: notch at %.3f of the corner (specification)", ratio), lowest (alone, 2447.0 * ratio, 1.2) / 2447.0, ratio, 3.0);
            const double about = 2447.0 * (ratio > 2.0 ? 3.2 : ratio);
            within (text ("complete phasor: the same notch, Hz, against the solved circuit"), lowest (level, about, 1.25), lowest (solved, about, 1.25), ratio > 2.0 ? 2.5 : 1.0); // the trapezoidal rule bends the top
        }
        double top = -100.0;
        for (double f = 60.0; f < 6000.0; f *= 1.1) top = std::max (top, level (f));
        between ("insertion loss at the peaks, dB (owner's manual: below 1)", -top, -0.3, 1.0);
    }
}

// --- the blocks -------------------------------------------------------------------------------
double repeatHz (Unit& u, double guess, double tone0 = 700.0, double amp = 0.003)
{
    // Turning points of the envelope of a tone: how long until the pattern repeats.
    const double fs = 48000.0;
    const int from = (int) (std::max (0.3 / guess, 0.6) * fs);
    const double seconds = from / fs + 2.3 / guess;
    u.settle();
    const Track t = follow (u.run (sine ((int) (seconds * fs), fs, tone0, amp)).l, fs, tone0, 2, 48, from);
    std::vector<double> y; for (const auto& v : t.v) y.push_back (std::abs (v));
    const int lo = (int) (0.7e3 / guess), hi = (int) (1.4e3 / guess), n = (int) (0.75e3 / guess);
    double best = 1.0e30; int at = 0; std::vector<double> miss;
    for (int lag = lo; lag <= hi; ++lag) { double e = 0.0; for (int i = 0; i < n && i + lag < (int) y.size(); ++i) e += std::pow (y[(size_t) i] - y[(size_t) (i + lag)], 2.0); miss.push_back (e); if (e < best) { best = e; at = lag; } }
    double lag = at; const size_t k = (size_t) (at - lo);
    if (k > 0 && k + 1 < miss.size() && miss[k - 1] + miss[k + 1] > 2.0 * miss[k]) lag += 0.5 * (miss[k - 1] - miss[k + 1]) / (miss[k - 1] - 2.0 * miss[k] + miss[k + 1]);
    return 1000.0 / lag;
}

void blocks()
{
    std::printf ("--- blocks: oscillator speeds\n");
    const auto speeds = [] (Unit& u, const char* knob, std::initializer_list<std::pair<double, double>> table, double percent)
    {
        for (auto [at, want] : table) { u.set (knob, at); within (u.info().name + text (": oscillator at %.1f, Hz", at), repeatHz (u, want), want, percent); }
    };
    // Resistors and capacitor alone would give 14.4 Hz at the top. A unit built with these parts was
    // measured at 4.7 Hz (DAFx-14, figure 7: eight turns in 1.7 s) and at one turn in 6 to 7 s.
    { Unit u ("amber-phaser"); speeds (u, "speed", { { 0.0, 0.1314 }, { 10.0, 4.80 } }, 2.0); }
    { Unit u ("amber-twin-phaser"); speeds (u, "speed", { { 0.0, 0.1314 }, { 10.0, 4.80 } }, 2.0); u.set ("voice", 0); speeds (u, "speed", { { 0.0, 0.1421 }, { 10.0, 9.618 } }, 2.0); }
    { Unit u ("current-phaser"); speeds (u, "rate", { { 0.0, 0.05 }, { 10.0, 8.0 } }, 2.0); }
    { Unit u ("lamplight-vibe"); speeds (u, "speed", { { 0.0, 0.915 }, { 10.0, 7.60 } }, 3.0); } // top: measured on an original (DAFx-19)
    { Unit u ("two-tower-phaser"); u.set ("feedbackA", 0).set ("feedbackB", 0); speeds (u, "rateA", { { 0.0, 0.094 }, { 10.0, 19.7 } }, 3.0); }
    { Unit u ("swing-phaser"); speeds (u, "speed", { { 0.05, 0.05 }, { 0.6, 0.6 }, { 8.0, 8.0 } }, 1.0); }

    std::printf ("--- blocks: sweeps and signal flow\n");
    {
        // A tone at 1 kHz goes dark when the corner passes 1000 / 2.385 and 1000 / 0.409, the
        // notches found above (30k at the first stage moves them a little). On an exponential sweep from 100 Hz to 3 kHz these moments are a known time apart.
        Unit u ("current-phaser"); u.set ("rate", 0);
        const Track t = follow (u.settle().run (sine ((int) (26.0 * 48000), 48000.0, 1000.0, 0.003)).l, 48000.0, 1000.0, 10, 48, 48000);
        std::vector<double> dips;
        for (size_t i = 200; i + 200 < t.v.size(); ++i) { bool low = true; for (size_t k = i - 200; k <= i + 200 && low; ++k) low = std::abs (t.v[k]) >= std::abs (t.v[i]); if (low) dips.push_back ((double) i * t.step); }
        // Three or more dips; the short gap lies between the two notches of one pass.
        double gap = 1.0e9; for (size_t i = 1; i < dips.size(); ++i) gap = std::min (gap, dips[i] - dips[i - 1]);
        const double low = std::log (2445.0 / 419.3) / std::log (30.0) * 10.0, over = 2.0 * std::log (3000.0 / 2445.0) / std::log (30.0) * 10.0, under = 2.0 * std::log (419.3 / 100.0) / std::log (30.0) * 10.0;
        within ("current phaser: shortest time between two dips, s", gap, std::min ({ low, over, under }), 3.0);
    }
    {
        // Photocell and lamp are slower downwards: the dips do not sit evenly in the turn,
        // and a fast sweep is a smaller one.
        Unit u ("lamplight-vibe");
        u.set ("mode", 1);
        const auto wobble = [&u] (double speed) { u.set ("speed", speed).settle(); const Track t = follow (u.run (sine (48000 * 4, 48000.0, 900.0, 0.003)).l, 48000.0, 900.0, 3, 48, 48000 * 2); std::vector<double> a; double last = 0.0; for (const auto& v : t.v) { double x = std::arg (v); x += 2.0 * kPi * std::round ((last - x) / (2.0 * kPi)); a.push_back (last = x); } return swing (a, t.step); };
        const Swing slow = wobble (0.0), fast = wobble (10.0);
        between ("vibe: phase sweep at full speed against the slowest", (fast.high - fast.low) / (slow.high - slow.low), 0.15, 0.85);
        u.set ("intensity", 0);
        const Swing none = wobble (4.0);
        between ("vibe: phase sweep with Intensity at 0, radians", none.high - none.low, 0.0, 0.02);
    }
    {
        // Phase 90 with Depth at 0 stands still: notches in the ratio of four equal stages.
        Unit u ("amber-phaser"); u.set ("depth", 0);
        const auto level = [&u] (double f) { return db (std::abs (response (u, f, 1.0e-4))); };
        const double ratio = lowest (level, 3520.0, 1.6) / lowest (level, 604.0, 1.6);
        within ("amber: ratio of the notches at rest (specification 5.83)", ratio, 5.83, 3.0);
        u.set ("mix", 0);
        between ("amber: Mix at 0 leaves a flat direct sound, dB", std::abs (level (300.0) - level (3000.0)), 0.0, 0.2);
    }
    {
        Unit u ("two-tower-phaser");
        u.set ("feedbackA", 0).set ("feedbackB", 0).set ("routing", 1).set ("rateA", 0).settle();
        Stereo same = u.run (noise (48000, 0.1));
        double e = 0.0, p = 0.0; for (size_t i = 24000; i < same.l.size(); ++i) { e += std::pow (same.l[i] - same.r[i], 2.0); p += std::pow (same.l[i], 2.0); }
        between ("two tower, Parallel: equal settings give equal sides, dB", 10.0 * std::log10 (e / p + 1.0e-20), -200.0, -80.0);
        u.set ("sync", 1).settle();
        Stereo apart = u.run (noise (48000, 0.1));
        e = p = 0.0; for (size_t i = 24000; i < apart.l.size(); ++i) { e += std::pow (apart.l[i] - apart.r[i], 2.0); p += std::pow (apart.l[i], 2.0); }
        between ("two tower, Reverse: the sides part, dB", 10.0 * std::log10 (e / p), -20.0, 6.0);
        u.set ("routing", 2).settle();
        Stereo dual = u.run (noise (24000, 0.1), Signal (24000));
        between ("two tower, Dual Input: silence on the right stays there", peak (dual.r), 0.0, 1.0e-6);
    }
    {
        // Panner: off centre the power of both sides together does not move. Judged with a
        // tone that four stages at 600 Hz turn by a quarter: 600 tan (11.25 degrees).
        Unit u ("swing-phaser");
        u.set ("output", 0).set ("mix", 100).set ("feedback", 0).set ("depth", 0).set ("panspeed", 1.0).settle();
        const Stereo s = u.run (sine (48000 * 4, 48000.0, 119.35, 0.1));
        double low = 1.0e9, high = -1.0e9;
        const int n = (int) std::lround (4.0 * 48000.0 / 119.35);
        for (int i = 24000; i + n <= (int) s.l.size(); i += 480)
        {
            const double d = 10.0 * std::log10 (std::norm (tone (s.l, i, n, 48000.0, 119.35)) + std::norm (tone (s.r, i, n, 48000.0, 119.35)));
            low = std::min (low, d); high = std::max (high, d);
        }
        between ("swing: power of both sides, highest against lowest, dB (design: 1)", high - low, 0.0, 1.0);
        u.set ("mix", 50).set ("output", 1).set ("depth", 0).settle();
        const auto level = [&u] (double f) { return db (std::abs (response (u, f, 1.0e-3))); };
        within ("swing, Centre: ratio of the notches (specification 5.83)", lowest (level, 1448.0, 1.3) / lowest (level, 248.5, 1.3), 5.83, 4.0);
        // Pan speed: the phased sound visits the left once per turn.
        u.set ("output", 0).set ("mix", 100).set ("depth", 0).set ("panspeed", 2.0).settle();
        const Stereo t = u.run (sine (48000 * 5, 48000.0, 150.0, 0.05));
        std::vector<double> ratio;
        for (int i = 24000; i + 640 <= (int) t.l.size(); i += 240) ratio.push_back (std::arg (tone (t.l, i, 640, 48000.0, 150.0) / tone (t.r, i, 640, 48000.0, 150.0)));
        within ("swing: pan speed, Hz", swing (ratio, 0.005).hz, 2.0, 1.0);
    }
}
} // namespace

int main()
{
    amber(); current(); vibe(); tower(); blocks();
    return finish();
}
