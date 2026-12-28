// The Fuzz Face and the Ram's Head Big Muff against what is published about the sound of the real ones,
// from sources that do not depend on the drawings the blocks were made from.
#include "../Source/dsp/Catalog.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846, kRate = 48000.0, kVolts = 4.36; // kVolts: a full-scale peak
int total = 0, failed = 0;
void between (const std::string& what, double got, double low, double high)
{
    const bool ok = std::isfinite (got) && got >= low && got <= high; ++total; if (! ok) ++failed;
    std::printf ("%s  %-86s %8.2f  range %.2f .. %.2f\n", ok ? "ok  " : "FAIL", what.c_str(), got, low, high);
}
double dB (double g) { return 20.0 * std::log10 (std::max (g, 1.0e-12)); }

using Dials = std::vector<std::pair<std::string, float>>;
class Unit
{
public:
    Unit (const mr::Registry& r, const char* id) : def_ (r.find (id)), fx_ (def_->create()) { fx_->prepare (kRate, 64); }
    // A sine once it has settled: harmonics 1 to 13 in volts.
    struct Tone { double h[14] {}; };
    Tone play (const Dials& dials, double hz, double volts)
    {
        for (size_t i = 0; i < def_->info.params.size(); ++i)
        {
            float v = def_->info.params[i].def;
            for (const auto& [id, value] : dials) if (def_->info.params[i].id == id) v = value;
            fx_->setParameter ((int) i, v);
        }
        fx_->reset();
        std::vector<float> l (43200), r; for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (volts / kVolts * std::sin (2.0 * kPi * hz * (double) i / kRate)); r = l;
        for (size_t a = 0; a < l.size(); a += 64) { mr::Block b; b.left = l.data() + a; b.right = r.data() + a; b.numSamples = 64; b.transport.bpm = 120; fx_->process (b); }
        Tone t; const size_t from = 21600, n = 19200;
        for (int h = 1; h < 14 && hz * h < 0.45 * kRate; ++h)
        {
            std::complex<double> z = 0; double w = 0;
            for (size_t i = 0; i < n; ++i) { const double k = 0.5 - 0.5 * std::cos (2.0 * kPi * ((double) i + 0.5) / (double) n); z += k * (double) l[from + i] * std::polar (1.0, -2.0 * kPi * hz * h * (double) i / kRate); w += k; }
            t.h[h] = 2.0 * std::abs (z) / w * kVolts;
        }
        return t;
    }
    double gain (const Dials& dials, double hz, double volts = 1.0e-4) { return dB (play (dials, hz, volts).h[1] / volts); }

private:
    const mr::EffectDef* def_;
    std::unique_ptr<mr::Effect> fx_;
};

// Volume at 10 costs treble and level at the pickup, turned down the treble comes back: en.wikipedia.org/wiki/Fuzz_Face.
// A load of 10 to 50 kohm takes the resonance of a pickup away altogether (US 4545278), so into 5 to 8 kohm (electrosmash.com)
// nothing may stick out or be missing up there: neither a hole nor a rise behind it.
void fuzzFace (const mr::Registry& r, const char* id, double outLow, double outHigh)
{
    std::printf ("\n%s\n", id); Unit u (r, id);
    const double low = u.gain ({}, 250.0), full = u.gain ({}, 4000.0);
    // Coils of 2 to 3.2 H in front of 5.2 to 8.4 kohm: -12 to -21 dB at 4 kHz, less the 3 to 6 dB that a recording has there already.
    between ("guitar at 10: 4 kHz against 250 Hz, dB", full - low, -21.0, -12.0);
    double least = 0.0, most = -200.0; for (double hz : { 2800.0, 3400.0, 4000.0, 4800.0, 5600.0, 6800.0, 8000.0, 11000.0, 16000.0 }) { const double g = u.gain ({}, hz) - low; least = std::min (least, g); if (hz > 5000.0) most = std::max (most, g); }
    between ("guitar at 10: what comes back above the lowest place up to 16 kHz, dB", most - least, 0.0, 3.0);
    const Dials down { { "guitar", 7.0f } };
    between ("guitar at 7: 4 kHz against 250 Hz, dB", u.gain (down, 4000.0) - u.gain (down, 250.0), -2.0, 4.0);
    between ("guitar at 5: distortion of a stroke of 0.1 V, %", [&] { const auto t = u.play ({ { "guitar", 5.0f } }, 220.0, 0.1); double s = 0; for (int h = 2; h < 14; ++h) s += t.h[h] * t.h[h]; return 100.0 * std::sqrt (s) / t.h[1]; }(), 0.0, 3.0);
    // 0.43 V from top to bottom for 0.2 V in with 470 ohm at the tap (simulated, vero-p2p.blogspot.com/2022/10): a square of
    // that size has a fundamental of 0.27 V, and with the 330 ohm of the silicon version 0.19 V.
    between ("output, Volume at 10: fundamental, V", u.play ({ { "fuzz", 10.0f }, { "trim", 0.0f } }, 220.0, 0.1).h[1], outLow, outHigh);
    // One side meets its limit before the other (siliconchip.com.au, December 2024).
    const auto s = u.play ({}, 220.0, 1.0); between ("a hard stroke: second harmonic, dB", dB (s.h[2] / s.h[1]), -12.0, -3.0);
}

// Tone corners of a 1973 unit 482 and 1206 Hz (coda-effects.com), middle 762 Hz; diodes both ways, so odd harmonics only while the
// diodes do the clipping; feedback capacitors of 470 to 680 pF and current gains of 161 to 204 (kitrae.net) make the top dark at soft playing.
void ramsHead (const mr::Registry& r)
{
    std::printf ("\nfuzz.heather\n"); Unit u (r, "fuzz.heather"); constexpr double loud = 0.14;
    const auto curve = [&u] (float tone, double hz) { return u.gain ({ { "tone", tone }, { "pickup", 2.0f } }, hz, loud); };
    double where = 0.0, least = 1000.0; for (double hz = 400.0; hz < 1600.0; hz *= 1.04) if (const double g = curve (5.0f, hz); g < least) { least = g; where = hz; }
    between ("Tone at 5: the hollow, Hz", where, 650.0, 880.0);
    between ("Tone at 5: it lies under the lows (100 Hz), dB", curve (5.0f, 100.0) - least, 4.0, 9.0);
    between ("Tone at 5: it lies under the top (4 kHz), dB", curve (5.0f, 4000.0) - least, 3.5, 7.5);
    between ("Tone at 0: 1 kHz against 100 Hz, dB", curve (0.0f, 1000.0) - curve (0.0f, 100.0), -9.0, -3.0);
    between ("Tone at 10: 4 kHz against 100 Hz, dB", curve (10.0f, 4000.0) - curve (10.0f, 100.0), 9.0, 17.0);
    const auto t = u.play ({}, 220.0, loud); between ("a stroke of 0.14 V: second harmonic under the third, dB", dB (t.h[3] / t.h[2]), 20.0, 90.0);
    // Behind a guitar: about 45 kohm take 2 to 6 dB between 2.8 and 4 kHz off a pickup, and that part of the circuit 7 dB.
    between ("a guitar in front, soft: 4 kHz against 2.8 kHz, dB", u.gain ({}, 4000.0) - u.gain ({}, 2800.0), -11.0, -6.0);
}
} // namespace

int main()
{
    mr::Registry r; mr::registerAll (r);
    fuzzFace (r, "fuzz.shale", 0.15, 0.24);
    fuzzFace (r, "fuzz.clay", 0.21, 0.34);
    ramsHead (r);
    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
