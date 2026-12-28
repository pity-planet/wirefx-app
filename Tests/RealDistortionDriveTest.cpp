// The RAT and the DS-1 against what is published about the sound of the real ones, from sources that do not
// depend on the drawings the blocks were made from.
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

// Measured and calculated in "Simplified, physically-informed models of distortion and overdrive guitar effects pedals",
// DAFx-07: figures 7 (op-amp stage), 12 (tone circuit) and 18 (spectrum of a real pedal, 220 Hz at 100 mV).
void ds1 (const mr::Registry& r)
{
    std::printf ("\ndrive.slate\n"); Unit u (r, "drive.slate"); constexpr double loud = 0.14;
    // Hard into the diodes the tone circuit alone is left. Its curve lies 0 dB at the lows with Tone at 0.
    const auto at = [&u] (float tone, double hz) { return u.gain ({ { "dist", 10.0f }, { "tone", tone }, { "level", 10.0f } }, hz, loud); };
    const double zero = at (0.0f, 90.0);
    double where = 0.0, least = 1000.0; for (double hz = 300.0; hz < 1500.0; hz *= 1.04) if (const double g = at (5.0f, hz); g < least) { least = g; where = hz; }
    between ("Tone at 5: the hollow, 680 Hz", where, 600.0, 780.0);
    between ("Tone at 5: depth of the hollow, -12.1 dB", least - zero, -13.6, -10.6);
    between ("Tone at 5: lows, -4.3 dB", at (5.0f, 90.0) - zero, -5.3, -3.3);
    between ("Tone at 5: 8 kHz, -7.2 dB", at (5.0f, 8000.0) - zero, -8.7, -5.7);
    between ("Tone at 10: lows, -12 dB", at (10.0f, 90.0) - zero, -13.5, -10.5);
    between ("Tone at 10: 8 kHz, -0.8 dB", at (10.0f, 8000.0) - zero, -2.3, 0.7);
    between ("Tone at 0: 2 kHz, -14.8 dB", at (0.0f, 2000.0) - zero, -16.8, -12.8);
    between ("Distortion from 0 to 10: 26.9 dB more", u.gain ({ { "dist", 10.0f } }, 700.0, 1.0e-5) - u.gain ({ { "dist", 0.0f } }, 700.0, 1.0e-5), 25.4, 28.4);
    // Where its dials stood is not said: at 7 and 7 all odd ones fall into place.
    const auto t = u.play ({ { "dist", 7.0f }, { "tone", 7.0f } }, 220.0, 0.1); const double real[] { -12.0, -14.5, -16.5, -20.0, -22.0, -25.0 }; double most = 0.0;
    for (int k = 0; k < 6; ++k) most = std::max (most, std::abs (dB (t.h[2 * k + 3] / t.h[1]) - real[k]));
    between ("harmonics 3 to 13 of 220 Hz at 0.1 V: farthest from the real ones, dB", most, 0.0, 2.0);
    between ("its second harmonic, -43 dB", dB (t.h[2] / t.h[1]), -50.0, -33.0);
}

// 67 dB on paper with Distortion at 10, less in practice for the slow chip, strongest around 1 kHz; 1 at 0; Filter from
// 475 Hz to 32 kHz; diodes at 0.65 V (cushychicken.github.io, musicradar.com, csguitars.squarespace.com).
void rat (const mr::Registry& r)
{
    std::printf ("\ndrive.flint\n"); Unit u (r, "drive.flint"); constexpr double soft = 1.0e-5;
    const auto at = [&u] (float distortion, float filter, double hz) { return u.gain ({ { "distortion", distortion }, { "filter", filter }, { "level", 10.0f } }, hz, soft); };
    between ("Distortion at 0: gain at 1 kHz, 0 dB", at (0.0f, 0.0f, 1000.0), -3.0, 1.0);
    double where = 0.0, most = -100.0; for (double hz = 200.0; hz < 4000.0; hz *= 1.05) if (const double g = at (10.0f, 0.0f, hz); g > most) { most = g; where = hz; }
    between ("Distortion at 10: highest gain, dB", most, 58.0, 67.0);
    between ("Distortion at 10: where, Hz", where, 550.0, 1500.0);
    const double low = at (0.0f, 10.0f, 80.0); double lo = 200.0, hi = 2000.0; for (int k = 0; k < 14; ++k) { const double mid = std::sqrt (lo * hi); (at (0.0f, 10.0f, mid) > low - 3.01 ? lo : hi) = mid; }
    between ("Filter at 10: 3 dB down at 475 Hz", lo, 400.0, 560.0);
    between ("Filter at 0: 16 kHz against 1 kHz, dB", at (0.0f, 0.0f, 16000.0) - at (0.0f, 0.0f, 1000.0), -3.0, 0.5);
    const auto t = u.play ({ { "distortion", 5.0f }, { "filter", 0.0f }, { "level", 10.0f } }, 220.0, 0.5);
    // A square of 0.65 V has a fundamental of 0.83 V.
    between ("diodes: fundamental at the output, V", t.h[1], 0.65, 1.0);
    between ("both ways alike: second harmonic, dB", dB (t.h[2] / t.h[1]), -120.0, -45.0);
}
} // namespace

int main()
{
    mr::Registry r; mr::registerAll (r);
    ds1 (r);
    rat (r);
    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
