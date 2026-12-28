// Can the Darkglass Microtubes Infinity be put together from blocks that are there? Its manual names a compressor with
// five ratios, five preamp modes of which two distort only what lies above the lows, a blend, impulse responses and a graphic
// equalizer with six bands. Here is that chain as a rig, held against those words. The crossover is not published.
#include "../Source/dsp/Catalog.h"
#include "../Source/engine/Engine.h"
#include "../Source/plugin/RigMaker.h"

#include <complex>
#include <cstdio>

using namespace mr;
namespace
{
int total = 0, wrong = 0;
void within (const char* what, double got, double lo, double hi) { const bool ok = std::isfinite (got) && got >= lo && got <= hi; ++total; wrong += ! ok; std::printf ("%s  %-78s %9.2f  range %g .. %g\n", ok ? "ok  " : "FAIL", what, got, lo, hi); }
constexpr double kRate = 48000.0, kTwoPi = 6.283185307179586; constexpr int kBlock = 256;
struct Tone { double hz, amp; };

// The levels of the wanted frequencies behind the rig, in dB against full scale.
std::vector<double> play (const Registry& r, const RigState& rig, const std::vector<Tone>& in, const std::vector<double>& want)
{
    Engine e (r); GlobalSettings g; g.limiter = false; e.setGlobals (g); e.prepare (kRate, kBlock); e.load (rig);
    const int before = 96000 / kBlock * kBlock, length = 48000; std::vector<std::complex<double>> sum (want.size());
    std::vector<float> x (kBlock), none (kBlock, 0.0f), l (kBlock), right (kBlock), send (kBlock);
    for (int at = 0; at < before + length; at += kBlock)
    {
        for (int i = 0; i < kBlock; ++i) { double v = 0.0; for (const auto& t : in) v += t.amp * std::sin (kTwoPi * t.hz * (at + i) / kRate); x[(size_t) i] = (float) v; }
        const float* ins[] { x.data(), x.data(), x.data(), none.data(), none.data(), none.data() }; float* outs[] { l.data(), right.data(), send.data(), send.data() };
        AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = kBlock; e.process (io); e.collectGarbage();
        for (int i = 0; i < kBlock; ++i) if (const int n = at + i - before; n >= 0 && n < length) for (size_t k = 0; k < want.size(); ++k) sum[k] += (double) l[(size_t) i] * (0.5 - 0.5 * std::cos (kTwoPi * n / length)) * std::polar (1.0, -kTwoPi * want[k] * n / kRate);
    }
    std::vector<double> db; for (const auto& s : sum) db.push_back (20.0 * std::log10 (std::abs (s) * 4.0 / length + 1.0e-12)); return db;
}
// Compressor, two bands that meet again, equalizer. `drive`: B3K, Vintage Microtubes, or nothing at all.
RigState infinity (const Registry& r, const char* drive, bool bands, const rigs::Sets& eq = {}, bool squeeze = false)
{
    rigs::Make m (r, "", "", "", 120.0, {}); m.instrument(); m.path (1);
    m.add (0, 0, "dynamics.fet-limiter", { { "input", 5 }, { "output", 5 }, { "ratio", 0 } }, squeeze);
    if (bands) m.split (1, 0, 1, 250); else { m.cut (1, 0); m.link (1, 0, 1); }
    if (drive != nullptr) m.add (1, 2, drive, { { "drive", 6 }, { "blend", 10 } });
    m.cut (3, 1); m.link (3, 1, 0);
    m.add (0, 4, "filter.eq-bass6", eq);
    return m.done().rig;
}
}
int main()
{
    Registry r; registerAll (r);
    const auto* comp = r.find ("dynamics.fet-limiter"); const std::vector<std::string> ratios { "4:1", "8:1", "12:1", "20:1", "All" };
    bool same = false; if (comp != nullptr) for (const auto& p : comp->info.params) same = same || (p.id == "ratio" && p.choices == ratios);
    within ("compressor: the five ratios of the manual, 1 for yes", same, 1, 1);

    const std::vector<double> hz { 41, 80, 160, 250, 400, 1000, 3000 }; std::vector<Tone> weak; for (double f : hz) weak.push_back ({ f, 0.001 });
    const auto whole = play (r, infinity (r, nullptr, true), weak, hz); double ripple = 0.0; for (double v : whole) ripple = std::max (ripple, std::abs (v - whole[5]));
    within ("two bands without a drive are the bass again: ripple, dB", ripple, 0.0, 0.3);

    // The lowest string alone, hard: with bands it stays clean, without it breaks up.
    for (const auto& [name, id] : { std::pair { "B3K", "drive.copper" }, std::pair { "Vintage Microtubes", "drive.umber" } })
    {
        const auto dirt = [&] (bool bands, double f) { const auto y = play (r, infinity (r, id, bands), { { f, 0.2 } }, { f, 2 * f, 3 * f, 4 * f, 5 * f }); double s = 0.0; for (size_t i = 1; i < y.size(); ++i) s += std::pow (10.0, (y[i] - y[0]) / 10.0); return 10.0 * std::log10 (s); };
        std::printf ("      %s\n", name);
        within ("  multi-band, 60 Hz: what the drive adds, dB", dirt (true, 60.0), -200.0, -20.0);
        within ("  full range, 60 Hz", dirt (false, 60.0), -20.0, 10.0);
        within ("  multi-band, 700 Hz: distorted like in full range, dB apart", dirt (true, 700.0) - dirt (false, 700.0), -3.0, 3.0);
        // A chord of low and high: the low note does not modulate the high one.
        const auto mixed = [&] (bool bands) { const auto y = play (r, infinity (r, id, bands), { { 50.0, 0.2 }, { 900.0, 0.05 } }, { 900.0, 850.0, 950.0, 800.0, 1000.0 }); double s = 0.0; for (size_t i = 1; i < y.size(); ++i) s += std::pow (10.0, (y[i] - y[0]) / 10.0); return 10.0 * std::log10 (s); };
        within ("  and the low string shakes the high one less, dB", mixed (true) - mixed (false), -100.0, -6.0);
    }

    // Six bands: low shelf, 250, 500, 1500, 3000, high shelf, 12 dB either way.
    const std::vector<double> centre { 60, 250, 500, 1500, 3000, 9000 }; const char* const band[] { "low", "b1", "b2", "b3", "b4", "high" }; std::vector<Tone> six; for (double f : centre) six.push_back ({ f, 0.001 });
    const auto flat = play (r, infinity (r, nullptr, true), six, centre);
    for (size_t i = 0; i < 6; ++i) { const auto y = play (r, infinity (r, nullptr, true, { { band[i], 12 } }), six, centre); size_t most = 0; for (size_t k = 1; k < 6; ++k) if (y[k] - flat[k] > y[most] - flat[most]) most = k; char text[80]; std::snprintf (text, sizeof text, "equalizer: slider %d lifts its own place most, at %.0f Hz, dB", (int) i + 1, centre[i]); within (text, most == i ? y[i] - flat[i] : -99.0, 8.0, 13.0); }

    // Compression with one knob: more input, less output. The app does it with a macro on both knobs.
    { rigs::Make m (r, "", "", "", 120.0, {}); m.instrument(); const auto c = m.add (0, 0, "dynamics.fet-limiter", { { "ratio", 0 } }); m.macro (1, c, "input", 2, 8); m.macro (1, c, "output", 9, 3); within ("one knob for compression: controls on one macro", (double) m.done().rig.bindings.size(), 2, 2); }
    std::printf ("%d checks, %d failed\n", total, wrong); return wrong != 0;
}
