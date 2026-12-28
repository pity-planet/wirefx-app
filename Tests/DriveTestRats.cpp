// Chert, Loess and Gabbro: the hand-written engines against answers that do not come from them.
// Transfer functions by hand, the laws of the parts, the op-amp's slopes, and what the player feels.
#include "DriveTestFormulas.h"
#include "DriveTestFoldingCheck.h"
#include "../Source/dsp/effects/drive/ChertDistortion.h"
#include "../Source/dsp/effects/drive/GabbroDistortion.h"
#include "../Source/dsp/effects/drive/LoessDistortion.h"

using namespace drivetest;
namespace
{
struct Chip { double gain, gbw; };
constexpr Chip kOld { 3.0e5, 1.0e6 }, kNew { 4.0e5, 0.6e6 };
// The whole pedal for small signals. `diodes`: their resistance at rest; onLeg and onGate: the parts of the Fat switch.
Cx whole (const Knobs& k, Chip chip, double diodes, double onLeg, double onGate, double supply)
{
    const Cx shunt = par (1.0e6, 1.0e3 + cap (1.0e-9)), in = shunt / (shunt + cap (22.0e-9)) * cap (1.0e-9) / (1.0e3 + cap (1.0e-9));
    const Cx gain = plusStage (par (cap (100.0e-12), pot (100.0e3, audio (k[0]))), par (47.0 + cap (2.2e-6 + onLeg), 560.0 + cap (4.7e-6)), open (chip.gain, chip.gbw));
    const Cx leak = onGate > 0.0 ? par (Cx (1.0e6), cap (onGate)) : Cx (1.0e6), gate = leak + cap (22.0e-9), filter = par (cap (3.3e-9), gate), path = pot (100.0e3, audio (k[1])) + 1.5e3;
    const Cx clip = par (diodes, path + filter), mid = clip / (clip + 1.0e3 + cap (4.7e-6)) * filter / (filter + path) * leak / gate;
    const double low = pot (100.0e3, audio (k[2])), high = pot (100.0e3, 1.0 - audio (k[2])); (void) supply;
    Cx follower; jfetFollower (6.0e-3, -2.9, 10.0e3, low + high + cap (1.0e-6), follower);
    return in * gain * mid * follower * low / (low + high + cap (1.0e-6));
}
void theory (const char* id, const char* what, double trim, const std::vector<std::pair<const char*, double>>& set, const std::function<Cx (const Knobs&)>& by)
{
    const std::vector<double> hz { 60.0, 250.0, 700.0, 2000.0, 6000.0 }; Subject x (id); for (const auto& [k, v] : set) x.set (k, v); double worst = 0.0;
    for (double p : { 0.1, 0.5, 0.9 }) { const Knobs k { p, 1.0 - p, p }; x.set ("distortion", 10 * k[0]); x.set ("filter", 10 * k[1]); x.set ("level", 10 * k[2]); const auto g = gains (x, hz); for (size_t i = 0; i < hz.size(); ++i) { jw = Cx (0.0, 2.0 * kPi * hz[i]); worst = std::max (worst, std::abs (db (std::abs (g[i])) - trim - db (std::abs (by (k))))); } }
    within (std::string (id) + " " + what + ": largest error, dB", worst, 0.0, 0.25);
}
double harmonic (Subject& s, double volts, int n, double hz = 200.0) { Samples x (24000); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (volts / kFullScaleVolts * std::sin (2 * kPi * hz * i / kFs)); s.reset(); const Samples y = s.run (x); if (n > 0) return db (std::abs (line (y, n * hz, 9600)) / std::abs (line (y, hz, 9600))); double sum = 0; for (int k = 2; k < 12; ++k) sum += std::norm (line (y, k * hz, 9600)); return 100 * std::sqrt (sum) / std::abs (line (y, hz, 9600)); }
}
int main()
{
    using namespace mr::drive::chip;
    section ("Transfer functions by hand, 15 frequencies and settings each");
    theory ("drive.chert", "", 0.0, {}, [] (const Knobs& k) { return whole (k, kOld, 1.0e12, 0, 0, 9); });
    theory ("drive.loess", "", 6.0, {}, [] (const Knobs& k) { return whole (k, kNew, 1.35 * kVt / 2.0e-7 / 2.0, 0, 0, 9); });
    for (int fat = 0; fat < 2; ++fat) for (int chip = 0; chip < 2; ++chip) for (int mos = 0; mos < 2; ++mos)
        theory ("drive.gabbro", (std::string (mos ? "MOSFET" : "silicon") + (fat ? ", Fat" : "") + (chip ? ", LM308" : ", OP07")).c_str(), 4.0, { { "clipping", mos }, { "fat", fat }, { "opamp", chip } }, [=] (const Knobs& k) { return whole (k, chip ? kOld : kNew, 1.0e7, fat ? 6.8e-6 : 0.0, fat ? 2.2e-9 : 0.0, 8.75); });

    section ("What the clippers hold when the op-amp stands at its rail, volts");
    {
        const auto drop = [] (double i, double is, double n, double r) { return n * kVt * std::log (i / is + 1.0) + r * i; };
        const auto held = [&] (double reach, double is, double n, double r) { double v = 0.5; for (int i = 0; i < 80; ++i) v = drop ((reach - v) / 1.0e3, is, n, r); return v; };
        const auto drive = [] (auto& e, auto&& at) { using S = typename std::decay_t<decltype (e)>::State; S s {}; e.prepare (384000.0); e.knobs (1.0, 0.12, 0.3); double hi = 0, lo = 0; for (int i = 0; i < 192000; ++i) { e.run (s, 0.5 * std::sin (2 * kPi * 300.0 * i / 384000.0)); if (i > 96000) { hi = std::max (hi, at (s)); lo = std::min (lo, at (s)); } } return std::pair { hi, lo }; };
        ChertEngine c; const auto a = drive (c, [] (auto& s) { return s.v; }); close ("LEDs", a.first, held (3.5, 2.8e-19, 1.9, 0), 0.06); close ("  and below", -a.second, held (3.5, 2.8e-19, 1.9, 0), 0.06);
        LoessEngine l; const auto b = drive (l, [] (auto& s) { return s.y * 1.35 * kVt; }); close ("germanium", b.first, held (2.45, 2.0e-7, 1.35, 0), 0.03); close ("  and below", -b.second, b.first, 0.01);
        GabbroEngine g; const auto d = drive (g, [] (auto& s) { return s.y > 0 ? s.y * kVt : s.y * 1.02 * kVt + 55.0 * s.amps; }); close ("the MOSFET's body diode", d.first, held (2.3, 1.6e-14, 1.0, 0), 0.05); close ("the Schottky diode", -d.second, held (2.3, 2.3e-9, 1.02, 55), 0.05);
        close ("BAT41 at 0.1 mA: 0.29 on the data sheet", drop (1e-4, 2.3e-9, 1.02, 55), 0.288, 0.01); close ("  at 1 mA: 0.40", drop (1e-3, 2.3e-9, 1.02, 55), 0.40, 0.01); close ("  at 2 mA: 0.47", drop (2e-3, 2.3e-9, 1.02, 55), 0.471, 0.01);
    }

    section ("How fast the op-amps move, V/us");
    {
        const auto fastest = [] (auto& e, const char* name, double up, double down) { using S = typename std::decay_t<decltype (e)>::State; S s {}; e.prepare (384000.0); e.knobs (1.0, 0.12, 0.3); double before = 0, hi = 0, lo = 0; for (int i = 0; i < 40000; ++i) { const double y = e.amplify (s, (i / 960) % 2 ? 1.0 : -1.0), v = (y - before) * 0.384; before = y; if (i > 20000) { hi = std::max (hi, v); lo = std::min (lo, v); } } close (std::string (name) + " up", hi, up, 0.005); close (std::string (name) + " down", -lo, down, 0.005); };
        ChertEngine c; fastest (c, "older chip", 0.2, 0.286); LoessEngine l; fastest (l, "later chip", 0.3, 0.3);
    }

    section ("What the player feels: 200 Hz, 0.03 V soft and 0.5 V hard");
    for (const auto& [id, gain] : { std::pair { "drive.chert", 1.25 }, std::pair { "drive.loess", 0.25 }, std::pair { "drive.gabbro", 0.25 } })
    {
        Subject s (id); s.set ("distortion", gain); within (std::string (id) + " low gain, soft: distortion %", harmonic (s, 0.03, 0), 0.0, 1.0); within ("  hard", harmonic (s, 0.5, 0), 20.0, 60.0);
        double last = 1e9; bool falls = true; for (double g = 0.0; g <= 10.0; g += 1.0) { s.set ("distortion", g); double lo = 1e-5, hi = 4.0; for (int k = 0; k < 12; ++k) { const double m = std::sqrt (lo * hi); (harmonic (s, m, 0) > 5.0 ? hi : lo) = m; } falls = falls && lo < 0.95 * last; last = lo; } yes ("  every step of Distortion moves the point of break-up", falls);
    }
    {
        Subject c ("drive.chert"), l ("drive.loess"), g ("drive.gabbro");
        within ("older chip driven hard leans the wave: second harmonic, dB", harmonic (c, 0.5, 2, 1000.0), -45.0, -15.0); within ("  the later one hardly", harmonic (l, 0.5, 2, 1000.0), -200.0, -45.0);
        for (int mos = 0; mos < 2; ++mos) { g.set ("clipping", mos); g.set ("distortion", 0.5); std::printf ("      gabbro %s at the edge, second harmonic %.1f dB, third %.1f dB\n", mos ? "MOSFET" : "silicon", harmonic (g, 0.03, 2), harmonic (g, 0.03, 3)); }
    }
    size_t at = 0; while (Subject::all()[at]->info.id != "drive.chert") ++at;
    return checkFolding (at, at + 3);
}
