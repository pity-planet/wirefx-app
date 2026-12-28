// Card Sampler: a short recording on eight voice cards, after the Fairlight CMI.
//
// What makes the original itself is that no card ever computes a sample in between: the recording lies in the memory
// of the card as bytes, and a key is played by running through it with another clock. The output of the converter is
// therefore a staircase whose steps get longer with lower keys. Its images lie around multiples of the clock and move
// with the key, and so does the four-pole filter behind it.
//
// Here the staircase is computed as what it is. Every tick of a card's clock fetches one byte; where it changes, a
// step without content above half the host's rate is added to the output. So the images are all there, and nothing is
// folded that the original would not fold. The bytes are made while playing, always the same ones for the same place,
// so that Sample Rate and Sampling Level can be turned under a held key.
//
// A map says which recording is played by which key: an SFZ file, several files at once, or what the player has drawn
// (KeyMap.h). The recordings are shared by all maps made of them, so that a border can be pulled under a held key.
#include "Instrument.h"
#include "KeyMap.h"
#include "KeyOfSample.h"

#include "../../blocks/FileSupport.h"
#include "../../blocks/WavFile.h"
#include "../../core/Dsp.h"
#include "../pitch/Simd.h"

#include <atomic>
#include <cstring>
#include <random>
#include <thread>

namespace mr::synth
{
namespace
{
using pitch::Vec;
constexpr double kPi = dsp::kPi;
constexpr int kTick = 16;                   // samples between two looks at the controls
constexpr double kLongest = 30.0;           // seconds of a file
constexpr double kCard = 16384.0;           // bytes on one card
constexpr double kMostMemory = 512.0e6;     // bytes of a map, all recordings with their halved copies

double bessel (double x) noexcept { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; }
// Low-pass with its corner at `cut` of the rate, half `half` samples long, 80 dB down outside.
double sinc (double t, double cut, double half) noexcept
{
    const double u = t / half; if (std::abs (u) >= 1.0) return 0.0;
    const double x = 2.0 * kPi * cut * t; return 2.0 * cut * (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (x) / x) * bessel (7.86 * std::sqrt (1.0 - u * u)) / bessel (7.86);
}

// --- reading between the samples ----------------------------------------------------------
constexpr int kTaps = 48, kPhases = 128, kCuts = 9;         // corners an eighth of an octave apart
struct Reading
{
    std::vector<float> rows = std::vector<float> ((size_t) (kCuts * (kPhases + 1) * kTaps));
    Reading()
    {
        for (int c = 0; c < kCuts; ++c)
            for (int p = 0; p <= kPhases; ++p)
            {
                float* r = rows.data() + (c * (kPhases + 1) + p) * kTaps; double sum = 0.0;
                for (int j = 0; j < kTaps; ++j) { const double v = sinc (j - (kTaps / 2 - 1) - (double) p / kPhases, 0.4465 * std::exp2 (-c / 8.0), kTaps / 2); r[j] = (float) v; sum += v; }
                for (int j = 0; j < kTaps; ++j) r[j] = (float) (r[j] / sum);
            }
    }
};
// Every block makes it when it is built, and the audio thread only follows the pointer: a static object inside a function takes a lock the first time a thread comes by.
std::atomic<const Reading*> readingMade { nullptr }; const Reading& reading() noexcept { return *readingMade.load (std::memory_order_relaxed); }

// --- a step without folding ---------------------------------------------------------------
constexpr int kStep = 40, kFine = 256, kRing = 64;
struct Steps            // what has to be added to a plain step that comes kStep / 2 samples late
{
    std::vector<float> rows = std::vector<float> ((size_t) ((kFine + 1) * kStep));
    Steps()
    {
        std::vector<double> area ((size_t) (kStep * kFine + 1)); double sum = 0.0, before = 0.0;
        for (int i = 1; i <= kStep * kFine; ++i) { const double now = sinc ((double) i / kFine - kStep / 2, 0.45, kStep / 2); sum += 0.5 * (before + now); before = now; area[(size_t) i] = sum; }
        for (int p = 0; p <= kFine; ++p) for (int i = 0; i < kStep; ++i) rows[(size_t) (p * kStep + i)] = (float) (area[(size_t) std::min (kStep * kFine, i * kFine + p)] / sum - (i >= kStep / 2 ? 1.0 : 0.0));
    }
};
std::atomic<const Steps*> stepsMade { nullptr }; const Steps& steps() noexcept { return *stepsMade.load (std::memory_order_relaxed); }

// --- a recording as the cards read it -----------------------------------------------------
constexpr int kLevels = 9, kPad = 64;
struct Take
{
    double rate = 44100.0, root = 60.0, period = 0.0;       // period in samples; 0: no pitch was found
    bool loops = false;
    double likeness = 0.0;                                  // of two places a loop apart: how they add when they cross
    float gain = 1.0f, loud = 1.0f;                         // to the full range of the converter; from there to the same loudness for all
    int length = 0, sides = 1;
    std::vector<float> data[kLevels][2];                    // every level has half the rate of the one before
    file::WavMarks marks;                                   // what the file says about its loop

    // beyond: how many samples at the end are not part of the recording but the loop, written on
    void set (std::vector<std::vector<float>> channels, double r, int beyond = 0)
    {
        rate = r; sides = (int) channels.size(); length = (int) channels.front().size() - beyond;
        std::array<double, 97> h {}; double sum = 0.0; for (int j = 0; j < 97; ++j) { h[(size_t) j] = sinc (j - 48, 0.225, 49.0); sum += h[(size_t) j]; } for (auto& v : h) v /= sum;
        for (int s = 0; s < sides; ++s)
        {
            auto x = std::move (channels[(size_t) s]);
            for (int l = 0; l < kLevels; ++l)
            {
                auto& d = data[l][s]; d.assign (x.size() + 2 * kPad, 0.0f); std::copy (x.begin(), x.end(), d.begin() + kPad);
                std::vector<float> next ((x.size() + 1) / 2); const int n = (int) x.size();
                for (int i = 0; i < (int) next.size(); ++i) { double v = 0.0; for (int j = std::max (0, 48 - 2 * i), last = std::min (96, n - 1 - 2 * i + 48); j <= last; ++j) v += h[(size_t) j] * x[(size_t) (2 * i + j - 48)]; next[(size_t) i] = (float) v; }
                x = std::move (next);
            }
        }
    }
    float at (int i) const noexcept { float v = 0.0f; for (int s = 0; s < sides; ++s) v += data[0][s][(size_t) (i + kPad)]; return v / (float) sides; }
    // Levels, and what a loop of half the recording would do.
    void measure()
    {
        float peak = 0.0f; for (int s = 0; s < sides; ++s) for (const float v : data[0][s]) peak = std::max (peak, std::abs (v));
        gain = 0.98f / std::max (peak, 1.0e-6f);
        const int span = std::max (1, std::min (length, (int) (0.25 * rate))); double most = 0.0, sum = 0.0;
        for (int i = 0; i < length; ++i) { const double v = at (i); sum += v * v; if (i >= span) { const double w = at (i - span); sum -= w * w; } most = std::max (most, sum / span); }
        loud = (float) std::clamp (0.17 / (gain * std::sqrt (most) + 1.0e-9), 0.2, 0.85);
        if (period > 0.0)
        {
            const int away = (int) std::lround (std::max (1.0, std::round (0.5 * length / period)) * period); double a = 0.0, b = 0.0, c = 0.0;
            for (int i = away; i < length; ++i) { const double u = at (i), v = at (i - away); a += u * u; b += v * v; c += u * v; }
            likeness = std::clamp (c / std::sqrt (a * b + 1.0e-20), 0.0, 1.0);
        }
    }
};

// Reads at `ratio` recorded samples per tick, without what would fold at that distance.
struct Place { int level = 0, cut = 0; double scale = 1.0; };
Place placeFor (double ratio) noexcept
{
    const double o = std::log2 (std::max (ratio, 1.0)); Place p; p.level = std::min (kLevels - 1, (int) o); p.cut = std::clamp ((int) std::ceil ((o - p.level) * 8.0 - 1.0e-6), 0, kCuts - 1); p.scale = std::exp2 (-p.level); return p;
}
inline void read (const Take& t, double at, const Place& p, float* out) noexcept
{
    const double x = at * p.scale; const int n = (int) t.data[p.level][0].size();
    const int i = (int) std::floor (x), first = i - (kTaps / 2 - 1) + kPad; if (first < 0 || first + kTaps > n) { out[0] = out[1] = 0.0f; return; }
    const double f = (x - i) * kPhases; const int q = std::min (kPhases - 1, (int) f); const Vec w ((float) (f - q));
    const float* a = reading().rows.data() + (p.cut * (kPhases + 1) + q) * kTaps; const float* b = a + kTaps;
    const float* l = t.data[p.level][0].data() + first; const float* r = t.sides > 1 ? t.data[p.level][1].data() + first : nullptr; Vec sl, sr;
    for (int j = 0; j < kTaps; j += 8) { const Vec u = Vec::load (a + j), k = pitch::mulAdd (w, Vec::load (b + j) - u, u); sl = pitch::mulAdd (k, Vec::load (l + j), sl); if (r != nullptr) sr = pitch::mulAdd (k, Vec::load (r + j), sr); }
    out[0] = pitch::sum (sl); out[1] = r != nullptr ? pitch::sum (sr) : out[0];
}

void findKey (Take& t)
{
    int level = 0; double rate = t.rate; while (rate > 24000.0) { rate *= 0.5; ++level; }
    std::vector<float> x ((size_t) std::max (0, (int) t.data[level][0].size() - 2 * kPad), 0.0f); for (int s = 0; s < t.sides; ++s) for (size_t i = 0; i < x.size(); ++i) x[i] += t.data[level][s][i + kPad];
    const auto f = synth::findKey (x, rate); t.root = f.key; t.period = f.period * t.rate / rate;
}

// --- sounds of our own, computed once for all blocks --------------------------------------
class Maker
{
public:
    Maker (double seconds, unsigned seed) : x ((size_t) (seconds * kRate)), q (seed) {}
    static constexpr double kRate = 44100.0;
    std::vector<float> x; std::mt19937 q;
    double chance() { return (double) (q() >> 5) / 134217728.0; }
    double either() { return 2.0 * chance() - 1.0; }
    // One partial: hz and amp are asked every 32 samples, by the time in seconds.
    template <typename Hz, typename Amp> void partial (double from, double phase, Hz hz, Amp amp)
    {
        double a = amp (0.0), re = std::cos (2 * kPi * phase), im = std::sin (2 * kPi * phase);
        for (int i = (int) (from * kRate), start = i; i < (int) x.size(); i += 32)
        {
            const double t = (i - start) / kRate, f = hz (t), w = 2 * kPi * f / kRate, c = std::cos (w), s = std::sin (w), next = f < 0.45 * kRate ? amp (t + 32 / kRate) : 0.0, d = (next - a) / 32; const int n = std::min (32, (int) x.size() - i);
            for (int k = 0; k < n; ++k) { x[(size_t) (i + k)] += (float) (a * im); const double z = re * c - im * s; im = re * s + im * c; re = z; a += d; }
            a = next; const double m = 1.0 / std::sqrt (re * re + im * im); re *= m; im *= m; if (t > 0.05 && a < 1.0e-7 && a >= 0.0) break;
        }
    }
    // Noise through a band; the level is a function of time.
    template <typename Amp> void noise (double from, double hz, double width, Amp amp)
    {
        dsp::Biquad b1, b2; b1.bandpass (kRate, hz, width); b2.bandpass (kRate, hz, width); const int start = (int) (from * kRate);
        for (int i = start; i < (int) x.size(); ++i) x[(size_t) i] += (float) (amp ((i - start) / kRate) * b2.process (b1.process (either())));
    }
    void finish (Take& t, double root, bool pitched, bool loops, double fadeOut)
    {
        const int n = (int) x.size(), f = (int) (fadeOut * kRate); for (int i = 0; i < f; ++i) x[(size_t) (n - 1 - i)] *= (float) i / (float) f;
        t.root = root; t.period = pitched ? kRate / hertz (root) : 0.0; t.loops = loops; t.set ({ x }, kRate); t.measure();
    }
};
double bump (double f, double centre, double width) noexcept { const double d = (f - centre) / width; return 1.0 / (1.0 + d * d); }
double rise (double t, double time) noexcept { return t >= time ? 1.0 : 0.5 - 0.5 * std::cos (kPi * t / time); }

constexpr int kSounds = 16;
const char* const kSoundNames[kSounds] { "Breath Choir", "Low Hums", "Grand Strike", "Bottle Wind", "Broken Pane", "Plucked Wire", "Metal Bars", "Wood Bars", "Section Bows", "Brass Rise", "Tower Bell", "Skin Drum", "Knock and Dust", "Reed Box", "Drawn Wave", "Talking Vowels" };
struct Library
{
    std::array<Take, kSounds> takes;
    Library()
    {
        choir (takes[0], 57, 3, false); choir (takes[1], 45, 2, true); strike (takes[2]); bottle (takes[3]); pane (takes[4]); wire (takes[5]); bars (takes[6], true); bars (takes[7], false);
        bows (takes[8]); brass (takes[9]); bell (takes[10]); drum (takes[11]); knock (takes[12]); reeds (takes[13]); drawn (takes[14]); vowels (takes[15]);
    }
    static void choir (Take& t, int root, int people, bool dark)
    {
        Maker m (2.4, 11u + (unsigned) root); const double f0 = hertz (root);
        for (int p = 0; p < people; ++p)
        {
            const double off = 1.0 + (p - 0.5 * (people - 1)) * 0.0014, slow = 0.31 + 0.13 * p, ph = m.chance();
            for (int k = 1; k * f0 < 9500.0; ++k)
            {
                const double f = k * f0, a = std::pow (k, dark ? -1.5 : -0.9) * (dark ? 0.12 + bump (f, 320, 90) + 0.4 * bump (f, 800, 130) + 0.05 * bump (f, 2500, 250) : 0.05 + bump (f, 720, 110) + 0.8 * bump (f, 1150, 130) + 0.35 * bump (f, 2750, 260) + 0.2 * bump (f, 3600, 350));
                m.partial (0.0, m.chance(), [=] (double s) { return f * off * (1.0 + 0.0011 * std::sin (2 * kPi * (slow * s + ph))); }, [=] (double s) { return a * rise (s, 0.09 + 0.02 * p) * (1.0 + 0.12 * std::sin (2 * kPi * (slow * 1.7 * s + 0.1 * k))); });
            }
        }
        const double air = dark ? 0.03 : 0.10; const auto breath = [=] (double s) { return air * rise (s, 0.05) * (1.0 + 1.6 * std::exp (-s / 0.12)); };
        if (dark) { m.noise (0.0, 420, 2.5, breath); m.noise (0.0, 2300, 3.0, [=] (double s) { return 0.3 * breath (s); }); } else { m.noise (0.0, 1100, 3.0, breath); m.noise (0.0, 3000, 2.5, [=] (double s) { return 0.7 * breath (s); }); m.noise (0.0, 7000, 1.5, [=] (double s) { return 0.35 * breath (s); }); }
        m.finish (t, root, true, true, 0.05);
    }
    static void strike (Take& t)            // everybody at once, short: a minor chord over five octaves, a drum and the bows' scrape
    {
        Maker m (1.3, 5); const double f0 = hertz (48); const double parts[] { 0.5, 1.0, 1.0, 1.4983, 2.0, 2.3784, 2.9966, 4.0, 4.7568, 5.9932, 8.0 };
        for (const double part : parts) for (int player = 0; player < 2; ++player)
        {
            const double f1 = f0 * part * (1.0 + 0.0022 * m.either()), late = 0.006 * m.chance(), hold = 0.30 + 0.16 * m.chance(), sharp = 0.8 + 0.5 * m.chance();
            for (int k = 1; k <= 40 && k * f1 < 12000.0; ++k)
            {
                const double a = std::pow (k, -sharp) * std::pow (part, -0.35) * (1.0 + 0.8 * bump (k * f1, 1300, 500)), d = hold / (1.0 + 0.05 * k);
                m.partial (late, m.chance(), [=] (double s) { return k * f1 * (1.0 + 0.006 * std::exp (-s / 0.03)); }, [=] (double s) { return a * rise (s, 0.008) * (s < 0.16 ? 1.0 : std::exp (-(s - 0.16) / d)); });
            }
        }
        m.partial (0.0, 0.0, [] (double s) { return 65.4 * (1.0 + 0.5 * std::exp (-s / 0.02)); }, [] (double s) { return 5.0 * std::exp (-s / 0.35); });
        m.noise (0.0, 1800, 0.6, [] (double s) { return 7.0 * std::exp (-s / 0.05); }); m.noise (0.0, 5200, 0.8, [] (double s) { return 2.5 * std::exp (-s / 0.12); });
        m.finish (t, 48, true, false, 0.25);
    }
    static void bottle (Take& t)
    {
        Maker m (2.0, 21); const double f0 = hertz (60); const double a[] { 1.0, 0.05, 0.16, 0.02, 0.05, 0.01, 0.015 };
        for (int k = 1; k <= 7; ++k) { const double v = a[k - 1]; m.partial (0.0, m.chance(), [=] (double s) { return k * f0 * (1.0 - 0.02 * std::exp (-s / 0.03)); }, [=] (double s) { return v * rise (s, 0.05) * (1.0 + 0.06 * std::sin (2 * kPi * 4.6 * s)); }); }
        m.noise (0.0, f0, 9.0, [] (double s) { return 0.7 * rise (s, 0.02); }); m.noise (0.0, 3 * f0, 6.0, [] (double s) { return 0.35 * rise (s, 0.02); }); m.noise (0.0, 3800, 0.7, [] (double s) { return 0.10 * rise (s, 0.01) + 0.9 * std::exp (-s / 0.025); });
        m.finish (t, 60, true, true, 0.05);
    }
    static void pane (Take& t)
    {
        Maker m (1.6, 33);
        for (int i = 0; i < 90; ++i) { const double f = 900.0 * std::pow (12.0, m.chance()), at = i < 25 ? 0.0 : 0.55 * std::pow (m.chance(), 1.6), a = (0.3 + m.chance()) * std::exp (-at * 2.2), d = 0.03 + 0.20 * m.chance() * 1500.0 / f + 0.06 * m.chance(); m.partial (at, m.chance(), [=] (double) { return f; }, [=] (double s) { return a * std::exp (-s / d) * rise (s, 0.0008); }); }
        m.noise (0.0, 6500, 0.6, [] (double s) { return 9.0 * std::exp (-s / 0.03) + 0.8 * std::exp (-s / 0.3); });
        m.finish (t, 72, false, false, 0.2);
    }
    static void wire (Take& t)
    {
        Maker m (2.2, 8); const double f0 = hertz (52), stiff = 0.00012; const double tune = std::sqrt (1.0 + stiff);
        for (int k = 1; k <= 70 && k * f0 < 12500.0; ++k) { const double f = k * f0 * std::sqrt (1.0 + stiff * k * k) / tune, a = std::abs (std::sin (kPi * k * 0.137)) / k * (1.0 + 2.0 * bump (f, 2400, 900)), d = 1.1 / (1.0 + 0.012 * k * k * 0.35 + 0.05 * k); m.partial (0.0, 0.25, [=] (double s) { return f * (1.0 + 0.0025 * std::exp (-s / 0.03)); }, [=] (double s) { return a * std::exp (-s / d) * rise (s, 0.0012); }); }
        m.noise (0.0, 3100, 1.0, [] (double s) { return 1.1 * std::exp (-s / 0.006); });
        m.finish (t, 52, true, false, 0.4);
    }
    static void bars (Take& t, bool metal)
    {
        Maker m (metal ? 2.4 : 0.9, metal ? 17u : 18u); const double f0 = hertz (60);
        const double rm[] { 1.0, 2.0, 2.71, 4.13, 5.41, 6.9, 8.9, 11.3 }, am[] { 1.0, 0.35, 0.55, 0.28, 0.35, 0.16, 0.14, 0.08 }, rw[] { 1.0, 3.98, 9.4, 16.1 }, aw[] { 1.0, 0.33, 0.12, 0.05 };
        for (int i = 0; i < (metal ? 8 : 4); ++i) for (int twin = 0; twin < (metal ? 2 : 1); ++twin) { const double f = f0 * (metal ? rm[i] : rw[i]) + (metal ? (twin - 0.5) * 1.1 : 0.0), a = metal ? am[i] * 0.5 : aw[i], d = metal ? 1.0 / (1.0 + 0.55 * i) : 0.16 / (1.0 + 1.9 * i); m.partial (0.0, 0.0, [=] (double) { return f; }, [=] (double s) { return a * std::exp (-s / d) * rise (s, 0.0007); }); }
        m.noise (0.0, metal ? 5200 : 1500, 0.9, [=] (double s) { return (metal ? 0.8 : 1.6) * std::exp (-s / (metal ? 0.004 : 0.008)); });
        m.finish (t, 60, true, false, metal ? 0.5 : 0.2);
    }
    static void bows (Take& t)
    {
        Maker m (2.6, 41); const double f0 = hertz (55);
        for (int p = 0; p < 6; ++p) { const double off = 1.0 + (p - 2.5) * 0.0012, v = 4.7 + 0.35 * p, ph = m.chance(), in = 0.07 + 0.05 * m.chance(); for (int k = 1; k * f0 < 10500.0; ++k) { const double f = k * f0, a = (0.55 + bump (f, 480, 160) + 0.6 * bump (f, 1100, 300) + 0.8 * bump (f, 2700, 900)) / k; m.partial (0.0, m.chance(), [=] (double s) { return f * off * (1.0 + 0.0016 * rise (s, 0.5) * std::sin (2 * kPi * (v * s + ph))); }, [=] (double s) { return a * rise (s, in); }); } }
        m.noise (0.0, 4200, 0.7, [] (double s) { return 0.35 * rise (s, 0.04) + 0.8 * std::exp (-s / 0.05); });
        m.finish (t, 55, true, true, 0.05);
    }
    static void brass (Take& t)
    {
        Maker m (2.0, 51); const double f0 = hertz (50);
        for (int p = 0; p < 3; ++p) { const double off = 1.0 + (p - 1) * 0.0013; for (int k = 1; k * f0 < 11000.0; ++k) { const double a = (1.0 + 1.5 * bump (k * f0, 1250, 600)) / std::pow (k, 0.7), edge = 0.030 * k; m.partial (0.0, m.chance(), [=] (double s) { return k * f0 * off * (1.0 - 0.012 * std::exp (-s / 0.025)); }, [=] (double s) { const double open = 0.35 + 0.95 * rise (s, 0.16) - 0.35 * rise (std::max (0.0, s - 0.2), 0.7); return a * rise (s, 0.03) * std::exp (-edge * k * 0.10 / (open * open)); }); } }
        m.noise (0.0, 1700, 1.2, [] (double s) { return 0.7 * std::exp (-s / 0.03); });
        m.finish (t, 50, true, true, 0.05);
    }
    static void bell (Take& t)
    {
        Maker m (3.0, 61); const double f0 = hertz (60); const double r[] { 0.5, 1.0, 1.19, 1.5, 2.0, 2.51, 2.66, 3.01, 4.17, 5.43, 6.8, 8.2 }, a[] { 0.5, 0.9, 0.55, 0.35, 1.0, 0.3, 0.3, 0.4, 0.35, 0.22, 0.14, 0.1 };
        for (int i = 0; i < 12; ++i) { const double f = f0 * r[i], d = 2.2 / (1.0 + 0.6 * r[i]), v = a[i], beat = 0.4 + 0.7 * m.chance(); m.partial (0.0, m.chance(), [=] (double) { return f; }, [=] (double s) { return v * std::exp (-s / d) * rise (s, 0.001) * (1.0 + 0.25 * std::sin (2 * kPi * beat * s)); }); }
        m.noise (0.0, 3000, 0.8, [] (double s) { return 1.2 * std::exp (-s / 0.01); });
        m.finish (t, 60, true, false, 0.8);
    }
    static void drum (Take& t)
    {
        Maker m (1.1, 71); const double f0 = hertz (43); const double r[] { 1.0, 1.59, 2.14, 2.65, 2.92, 3.5 }, a[] { 1.0, 0.45, 0.3, 0.18, 0.12, 0.08 };
        for (int i = 0; i < 6; ++i) { const double f = f0 * r[i], v = a[i], d = 0.32 / (1.0 + 0.7 * i); m.partial (0.0, 0.0, [=] (double s) { return f * (1.0 + 0.16 * std::exp (-s / 0.035)); }, [=] (double s) { return v * std::exp (-s / d) * rise (s, 0.001); }); }
        m.noise (0.0, 900, 0.7, [] (double s) { return 2.6 * std::exp (-s / 0.012); }); m.noise (0.0, 4300, 0.8, [] (double s) { return 0.7 * std::exp (-s / 0.02); });
        m.finish (t, 43, true, false, 0.25);
    }
    static void knock (Take& t)
    {
        Maker m (0.7, 81);
        for (const double f : { 310.0, 512.0, 845.0, 1370.0 }) m.partial (0.0, 0.0, [=] (double) { return f; }, [=] (double s) { return (310.0 / f) * std::exp (-s / (12.0 / f)); });
        for (int i = 0; i < 14; ++i) { const double at = 0.018 + 0.028 * i + 0.012 * m.chance(), v = std::exp (-at * 7.0) * (0.5 + m.chance()); m.noise (at, 2600.0 + 3500.0 * m.chance(), 1.3, [=] (double s) { return 1.6 * v * std::exp (-s / 0.006); }); }
        m.noise (0.0, 6800, 0.6, [] (double s) { return 1.8 * std::exp (-s / 0.05); });
        m.finish (t, 60, false, false, 0.15);
    }
    static void reeds (Take& t)
    {
        Maker m (1.8, 91); const double f0 = hertz (57);
        for (int p = 0; p < 2; ++p) { const double oct = p == 0 ? 1.0 : 2.0; for (int k = 1; k * f0 * oct < 11000.0; ++k) { const double f = k * f0 * oct * (p == 0 ? 1.0 : 1.0009), a = (p == 0 ? 1.0 : 0.45) * (k % 2 == 1 ? 1.0 : 0.55) / std::pow (k, 0.85) * (0.6 + bump (f, 900, 400) + 0.5 * bump (f, 3100, 700)); m.partial (0.0, m.chance(), [=] (double s) { return f * (1.0 - 0.005 * std::exp (-s / 0.05)); }, [=] (double s) { return a * rise (s, 0.035 + 0.0006 * k); }); } }
        m.noise (0.0, 2400, 0.8, [] (double s) { return 0.10 + 0.5 * std::exp (-s / 0.02); });
        m.finish (t, 57, true, true, 0.05);
    }
    static void drawn (Take& t)             // 32 waves of 32 harmonics, one after the other, as they were drawn on the screen
    {
        Maker m (2.0, 95); const double f0 = hertz (48); const double wave = 2.0 / 32;
        for (int k = 1; k <= 32; ++k)
        {
            std::array<double, 34> h {}; for (int s = 0; s < 34; ++s) { const double centre = 3.0 + 14.0 * (0.5 - 0.5 * std::cos (2 * kPi * s / 16.0)), comb = 0.35 + 0.65 * std::abs (std::cos (kPi * k * (0.11 + 0.012 * s))); h[(size_t) s] = comb * (std::pow (k, -1.3) + 0.5 * bump (k, centre, 1.6) / std::sqrt (k)); }
            m.partial (0.0, 0.0, [=] (double) { return k * f0; }, [=] (double s) { const double p = s / wave; const int i = std::min (32, (int) p); return rise (s, 0.004) * (h[(size_t) i] + (h[(size_t) i + 1] - h[(size_t) i]) * std::min (1.0, p - i)); });
        }
        m.finish (t, 48, true, true, 0.02);
    }
    static void vowels (Take& t)            // "ya-ee-oh" on one note
    {
        Maker m (1.5, 99); const double f0 = hertz (50); struct V { double a, b, c; }; const V way[] { { 300, 2100, 2800 }, { 740, 1180, 2600 }, { 310, 2200, 2950 }, { 480, 850, 2500 }, { 420, 780, 2450 } };
        for (int k = 1; k * f0 < 9000.0; ++k) { const double f = k * f0; m.partial (0.0, 0.1 * k * k, [=] (double s) { return f * (1.0 + 0.012 * std::exp (-s / 0.08) + 0.003 * std::sin (2 * kPi * 5.0 * s)); }, [=] (double s) { const double p = std::min (3.999, s / 0.26); const int i = (int) p; const double u = rise (p - i, 1.0); const V& x = way[i]; const V& y = way[i + 1]; const double a = x.a + (y.a - x.a) * u, b = x.b + (y.b - x.b) * u, c = x.c + (y.c - x.c) * u; return std::pow (k, -0.85) * rise (s, 0.03) * (bump (f, a, 70) + 0.65 * bump (f, b, 100) + 0.35 * bump (f, c, 160) + 0.02) * (s > 1.1 ? std::exp (-(s - 1.1) / 0.15) : 1.0); }); }
        m.noise (0.0, 2600, 1.2, [] (double s) { return 0.03 + 0.1 * std::exp (-s / 0.05); });
        m.finish (t, 50, true, false, 0.15);
    }
};
const Library& makeAll() { static const Reading r; readingMade = &r; static const Steps s; stepsMade = &s; static const Library l; return l; }

// --- the instrument -----------------------------------------------------------------------
constexpr int kVoices = 8, kSlots = 16;     // the other eight fade out what had to give way
enum Param { sound, converter, sampleRate, memory, sampling, filter, track, rootKey, tune, fine, start, end, reverse, loop, loopStart, loopLength, crossfade, attack, decay, sustainLevel, damping, hardLevel, hardAttack, vibratoRate, vibratoDepth, wheelTo, nphony, slur, glide, spread, level, loopPoints, numParams };
enum Converter { eightBit, sixteenBit, clean };
enum Wheel { toVibrato, toFilter, toLoop, toLevel };

// The recordings of a map, and what is played with which key.
struct Bank { std::vector<std::unique_ptr<Take>> takes; std::vector<std::string> paths; };
struct Part
{
    Zone z; const Take* take = nullptr; bool exact = false;         // exact: it loops from `ls` to `le`, in samples of the take
    double ls = 0.0, le = 0.0, cross = 0.0, like = 0.0;
};
struct Map
{
    std::shared_ptr<const Bank> bank; std::vector<Part> parts; std::vector<int> count;      // count: how often a zone was asked, for those that take turns
    int switchLow = -1, switchHigh = -1, switchFirst = -1; bool single = false;             // single: one file over all keys, which the dials of the root and the loop belong to
};

struct Voice
{
    enum Stage : unsigned char { idle, attacking, held, releasing };
    Stage stage = idle; bool down = false, pedal = false; int key = 60, slot = 0; float hard = 0.0f; unsigned long long born = 0;
    double dying = 1.0; bool leaves = false;
    const Take* take = nullptr; bool back = false; double from = 0.0, to = 0.0, u = 0.0;       // u: recorded samples since the start of the part that is played
    bool loops = false, crossing = false; double ls = 0.0, le = 0.0, cross = 0.0, crossFrom = 0.0, crossLength = 0.0, into = 0.0;
    double note = 60.0, noteStep = 0.0, aim = 60.0;
    double wait = 0.0, every = 1.0, stride = 1.0, ratio = 1.0; Place tickPlace, plainPlace; int mode = eightBit;     // clock of the card
    std::array<std::array<float, kRing + kStep>, 2> extra {}; std::array<std::array<float, kRing>, 2> plain {}; float last[2] {}, out[2] {}, gap[2] {}; int w = 0;
    double env = 0.0, attackStep = 1.0;
    double g = 0.1, gTo = 0.1, s[2][4] {};
    float amp = 0.0f, ampTo = 0.0f, panL = 1.0f, panR = 1.0f;
    // From the zone it plays: copies, because the map may be another one before the voice ends.
    const Map* map = nullptr; bool own = false, exact = false, oneShot = false; double root = 60.0, perKey = 1.0, tune = 0.0, xs = 0.0, xe = 0.0, xc = 0.0, like = 0.0, showFrom = 0.0, showTo = 0.0; float gain = 1.0f, pan = 0.0f, touch = 1.0f, release = -1.0f; int group = 0, offBy = 0; bool silent = false; double xl = 0.0, alike = 0.0;
};

class SampleKeys final : public Instrument, public OwnWork, public HasKeyMap, public TakesSample
{
public:
    static std::vector<ParamSpec> controls()
    {
        std::vector<std::string> sounds (kSoundNames, kSoundNames + kSounds), keys { "Found" }, voices; const char* const names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        for (int n = 24; n <= 108; ++n) keys.push_back (names[n % 12] + std::to_string (n / 12 - 1)); for (int n = 1; n <= kVoices; ++n) voices.push_back (std::to_string (n));
        return {
            { "sound",       "Sound",          Unit::choice,       0.0f, (float) (kSounds - 1), 0.0f, 1.0f, sounds },
            { "converter",   "Converter",      Unit::choice,       0.0f, 2.0f, 0.0f, 1.0f, { "8 bit, own clock", "16 bit, own clock", "Clean" } },
            { "rate",        "Sample Rate",    Unit::hertz,        2000.0f, 32000.0f, 24000.0f, 0.5f },
            { "memory",      "Memory",         Unit::choice,       0.0f, 1.0f, 0.0f, 1.0f, { "Whole Recording", "16 kB Card" } },
            { "sampling",    "Sampling Level", Unit::decibel,      -30.0f, 12.0f, 0.0f },
            { "filter",      "Filter",         Unit::hertz,        100.0f, 20000.0f, 11000.0f, 0.35f },
            { "track",       "Filter Track",   Unit::percent,      0.0f, 100.0f, 100.0f },
            { "root",        "Root Key",       Unit::choice,       0.0f, (float) (keys.size() - 1), 0.0f, 1.0f, keys },
            { "tune",        "Tune",           Unit::semitones,    -24.0f, 24.0f, 0.0f },
            { "fine",        "Fine",           Unit::cents,        -100.0f, 100.0f, 0.0f },
            { "start",       "Start",          Unit::percent,      0.0f, 99.0f, 0.0f },
            { "end",         "End",            Unit::percent,      1.0f, 100.0f, 100.0f },
            { "reverse",     "Reverse",        Unit::onOff,        0.0f, 1.0f, 0.0f },
            { "loop",        "Loop",           Unit::choice,       0.0f, 2.0f, 0.0f, 1.0f, { "As the Sound", "Off", "On" } },
            { "loopstart",   "Loop Start",     Unit::percent,      0.0f, 95.0f, 40.0f },
            { "looplength",  "Loop Length",    Unit::percent,      0.2f, 100.0f, 50.0f, 0.4f },
            { "crossfade",   "Loop Crossfade", Unit::percent,      0.0f, 100.0f, 60.0f },
            { "attack",      "Attack",         Unit::milliseconds, 0.3f, 3000.0f, 1.0f, 0.3f },
            { "decay",       "Decay",          Unit::seconds,      0.03f, 20.0f, 20.0f, 0.4f },
            { "sustain",     "Sustain",        Unit::percent,      0.0f, 100.0f, 100.0f },
            { "damping",     "Damping",        Unit::milliseconds, 5.0f, 5000.0f, 250.0f, 0.35f },
            { "keylevel",    "Key to Level",   Unit::percent,      0.0f, 100.0f, 60.0f },
            { "keyattack",   "Key to Attack",  Unit::percent,      0.0f, 100.0f, 0.0f },
            { "vibspeed",    "Vibrato Speed",  Unit::hertz,        0.1f, 12.0f, 5.2f, 0.6f },
            { "vibdepth",    "Vibrato Depth",  Unit::cents,        0.0f, 100.0f, 0.0f, 0.6f },
            { "wheel",       "Wheel to",       Unit::choice,       0.0f, 3.0f, 0.0f, 1.0f, { "Vibrato", "Filter", "Loop Start", "Level" } },
            { "nphony",      "Nphony",         Unit::choice,       0.0f, (float) (kVoices - 1), (float) (kVoices - 1), 1.0f, voices },
            { "slur",        "Slur",           Unit::onOff,        0.0f, 1.0f, 0.0f },
            { "portamento",  "Portamento",     Unit::milliseconds, 0.0f, 2000.0f, 0.0f, 0.4f },
            { "spread",      "Spread",         Unit::percent,      0.0f, 100.0f, 30.0f },
            { "level",       "Level",          Unit::decibel,      -40.0f, 12.0f, 0.0f },
            { "looppoints",  "Loop Points",    Unit::choice,       0.0f, 1.0f, 0.0f, 1.0f, { "Dials", "File" } },
        };
    }
    const Library& library_ = makeAll();
    SampleKeys() { const auto c = controls(); for (int i = 0; i < numParams; ++i) { low_[(size_t) i] = c[(size_t) i].min; high_[(size_t) i] = c[(size_t) i].max; p_[(size_t) i] = c[(size_t) i].def; } now_ = p_; }

    void prepare (double rate, int) override { fs_ = rate; reset(); }
    void reset() noexcept override
    {
        perKey_.clear();
        for (auto& v : voices_) v = Voice {}; keys_.clear(); clock_ = 0; pedal_ = false; bend_ = bendTo_ = wheel_ = breath_ = press_ = mod_ = pressNow_ = 0.0; keyPress_.fill (0.0f); vibrato_ = 0.0; lastNote_ = -1.0; now_ = p_; lastZone_.store (-1, std::memory_order_relaxed); takeOver();
    }
    void setParameter (int i, float v) noexcept override { if (i >= 0 && i < numParams && std::isfinite (v)) p_[(size_t) i] = std::clamp (v, low_[(size_t) i], high_[(size_t) i]); }
    double tailSeconds() const noexcept override { return std::max (0.005 * p_[damping], 0.005 * p_[damping] * 4.0 * longest_.load (std::memory_order_relaxed)); }

    bool loadResource (const std::string& path, std::string& error) override
    {
        try
        {
            std::vector<std::string> files; for (size_t from = 0; from <= path.size();) { const size_t to = std::min (path.find ('\n', from), path.size()); if (to > from) files.push_back (path.substr (from, to - from)); from = to + 1; }
            Loaded next; if (files.size() == 1 && isSfz (files[0]) ? ! loadSfz (files[0], next, error) : ! files.empty() && ! loadFiles (files, next, error)) return false;
            loaded_ = std::move (next); hand(); return true;
        }
        catch (const std::bad_alloc&)   { error = "There is not enough memory for this file."; }
        catch (const std::exception& e) { error = std::string ("The file could not be loaded: ") + e.what(); }
        return false;
    }
    void collectGarbage() override { swap_.reclaim(); }

    // What the player has pulled on the map lies over what the files say.
    bool loadData (const std::string& text, std::string& error) override { std::vector<ZoneEdit> next; if (! fromText (text, next, error)) return false; edits_ = std::move (next); hand(); return true; }
    std::string remarks() const override { return loaded_.remarks; }
    MapView mapView() const override
    {
        MapView v; v.sfz = loaded_.sfz; v.remarks = loaded_.remarks; v.own = loaded_.bank != nullptr; v.map = { {}, loaded_.map.switchLow, loaded_.map.switchHigh, loaded_.map.switchFirst };
        const auto file = [&v] (const Take& t, const std::string& name, const std::string& path) { MapView::File f; f.name = name; f.path = path; f.rate = t.rate; f.seconds = t.length / t.rate; f.root = t.root; f.pitched = t.period > 0.0; f.marks = t.marks.loops; if (f.marks) { f.loopFrom = t.marks.from / t.length; f.loopTo = std::min (1.0, t.marks.to / t.length); } v.files.push_back (std::move (f)); };
        if (! v.own) { const int s = std::clamp (chosen (sound), 0, kSounds - 1); file (library_.takes[(size_t) s], kSoundNames[s], {}); Zone z; z.root = v.files[0].root; v.map.zones.push_back (z); v.muted.push_back (false); return v; }
        for (size_t i = 0; i < loaded_.bank->takes.size(); ++i) file (*loaded_.bank->takes[i], file::fileName (loaded_.bank->paths[i]), loaded_.bank->paths[i]);
        for (size_t i = 0; i < loaded_.map.zones.size(); ++i) { Zone z = loaded_.map.zones[i]; bool mute = false; apply ((int) i, z, mute); v.map.zones.push_back (z); v.muted.push_back (mute); }
        return v;
    }
    const Take* takeOf (int file) const { return loaded_.bank == nullptr ? &library_.takes[(size_t) std::clamp (chosen (sound), 0, kSounds - 1)] : file >= 0 && file < (int) loaded_.bank->takes.size() ? loaded_.bank->takes[(size_t) file].get() : nullptr; }
    bool rings (int file) const override { const Take* t = takeOf (file); return t != nullptr && t->loops; }
    std::vector<float> piece (int file, double at, double seconds, int points) const override
    {
        const Take* t = takeOf (file); std::vector<float> o; if (t == nullptr) return o; const double from = std::clamp (at, 0.0, 1.0) * t->length; for (int i = 0; i < points; ++i) { const double x = from + seconds * t->rate * i / std::max (1, points); const int k = (int) x; const float f = (float) (x - k); o.push_back (k + 1 < t->length ? t->gain * (t->at (k) + f * (t->at (k + 1) - t->at (k))) : 0.0f); } return o;
    }
    std::vector<float> outline (int file, int points) const override
    {
        const Take* t = takeOf (file); std::vector<float> o; if (t == nullptr || points < 1) return o;
        for (int p = 0; p < points; ++p) { const int a = (int) ((long long) t->length * p / points), b = std::max (a + 1, (int) ((long long) t->length * (p + 1) / points)), step = std::max (1, (b - a) / 64); float lo = 1.0f, hi = -1.0f; for (int i = a; i < b && i < t->length; i += step) { const float x = t->at (i) * t->gain; lo = std::min (lo, x); hi = std::max (hi, x); } o.push_back (lo); o.push_back (hi); }
        return o;
    }
    int lastZone() const noexcept override { return lastZone_.load (std::memory_order_relaxed); }

    // --- a sample of what comes in ---
    bool listen (double most) override
    {
        if (reelNow_.load (std::memory_order_acquire) != nullptr) return false;
        try { auto r = std::make_unique<Reel>(); const auto n = (size_t) (std::clamp (most, 0.1, kLongest) * fs_); r->l.assign (n, 0.0f); r->r.assign (n, 0.0f); r->rate = fs_; reel_ = std::move (r); } catch (const std::bad_alloc&) { return false; }
        heard_.store (0.0f, std::memory_order_relaxed); reelNow_.store (reel_.get(), std::memory_order_release); return true;
    }
    void stopListening() override { if (reel_ != nullptr) reel_->stop.store (true, std::memory_order_release); }
    double listened() const noexcept override { return reelNow_.load (std::memory_order_acquire) != nullptr && reel_ != nullptr ? reel_->at.load (std::memory_order_relaxed) / reel_->rate : -1.0; }
    float heard() const noexcept override { return heard_.exchange (0.0f, std::memory_order_relaxed); }
    bool collect (std::vector<std::vector<float>>& channels, double& rate) override
    {
        if (reel_ == nullptr || reelNow_.load (std::memory_order_acquire) != nullptr) return false; const auto r = std::move (reel_); const int n = r->at.load (std::memory_order_relaxed);
        float top = 0.0f; bool two = false; for (int i = 0; i < n; ++i) { const float a = std::abs (r->l[(size_t) i]), b = std::abs (r->r[(size_t) i]); top = std::max ({ top, a, b }); two = two || std::abs (r->l[(size_t) i] - r->r[(size_t) i]) > 1.0e-6f; } if (top < 1.0e-3f) return false;
        // From just before the first sound to a little after the last.
        const auto loud = [&] (int i, float over) { return std::max (std::abs (r->l[(size_t) i]), std::abs (r->r[(size_t) i])) > over; };
        int a = 0, b = n - 1; while (a < b && ! loud (a, 0.02f * top)) ++a; while (b > a && ! loud (b, 0.004f * top)) --b; a = std::max (0, a - (int) (0.004 * r->rate)); b = std::min (n, b + (int) (0.03 * r->rate)); if (b - a < 64) return false;
        channels.assign (two ? 2 : 1, {}); for (size_t c = 0; c < channels.size(); ++c) { const auto& x = c == 0 ? r->l : r->r; channels[c].assign (x.begin() + a, x.begin() + b); const int f = std::min ((b - a) / 4, (int) (0.002 * r->rate)); for (int i = 0; i < f; ++i) { const float g = (float) i / (float) f; channels[c][(size_t) i] *= g; channels[c][channels[c].size() - 1 - (size_t) i] *= g; } }
        rate = r->rate; return true;
    }

    int numReadouts() const noexcept override { return 3; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Root key" : i == 1 ? "Voices" : "Place"; }
    float readout (int i) const noexcept override { return i >= 0 && i < 3 ? shown_[(size_t) i].load (std::memory_order_relaxed) : 0.0f; }

protected:
    KeyTouch perKey_;
    void begin (const Block& b) noexcept override
    {
        if (swap_.waiting() || leaving_ != nullptr) takeOver();
        if (Reel* r = reelNow_.load (std::memory_order_acquire))
        {
            const int at = r->at.load (std::memory_order_relaxed), n = std::min (b.numSamples, (int) r->l.size() - at); float top = 0.0f;
            for (int i = 0; i < n; ++i) { r->l[(size_t) (at + i)] = b.left[i]; r->r[(size_t) (at + i)] = b.right[i]; top = std::max ({ top, std::abs (b.left[i]), std::abs (b.right[i]) }); }
            if (top > heard_.load (std::memory_order_relaxed)) heard_.store (top, std::memory_order_relaxed);
            r->at.store (at + n, std::memory_order_relaxed); if (at + n >= (int) r->l.size() || r->stop.load (std::memory_order_acquire)) reelNow_.store (nullptr, std::memory_order_release);      // from here on it belongs to the control thread again
        }
    }
    void event (const NoteEvent& e) noexcept override
    {
        perKey_.event (e);
        using K = NoteEvent::Kind;
        switch (e.kind)
        {
            case K::on:          if (e.value <= 0.0f) lift (e.note); else press (e.note, std::min (1.0f, e.value)); break;
            case K::off:         lift (e.note); break;
            case K::bend:        bendTo_ = std::clamp (e.value, -48.0f, 48.0f); break;
            case K::pressure:    press_ = std::clamp (e.value, 0.0f, 1.0f); break;
            case K::keyPressure: keyPress_[e.note & 127] = std::clamp (e.value, 0.0f, 1.0f); break;
            case K::modulation:  wheel_ = std::clamp (e.value, 0.0f, 1.0f); break;
            case K::breath:      breath_ = std::clamp (e.value, 0.0f, 1.0f); break;
            case K::sustain:     pedal_ = e.value >= 0.5f; if (! pedal_) for (auto& v : voices_) if (v.pedal) { v.pedal = false; if (! v.down) release (v); } break;
            case K::allOff:      keys_.clear(); pedal_ = false; for (auto& v : voices_) { v.down = v.pedal = false; if (v.stage != Voice::idle) v.leaves = true; } break;
            default: break;
        }
    }
    void render (float* left, float* right, int n) noexcept override
    {
        const file::FlushTiny flush;
        for (int done = 0; done < n;)
        {
            if (clock_ % kTick == 0) control();
            const int part = std::min (n - done, kTick - (int) (clock_ % kTick));
            for (auto& v : voices_) if (v.stage != Voice::idle) voice (v, left + done, right + done, part);
            clock_ += (unsigned long long) part; done += part;
        }
    }

private:
    int chosen (Param i) const noexcept { return (int) std::lround (p_[i]); }
    const Take& builtIn() const noexcept { return library_.takes[(size_t) std::clamp (chosen (sound), 0, kSounds - 1)]; }
    // The dial of the root belongs to one recording over all keys, not to a map of several.
    double rootOf (const Voice& v) const noexcept { return v.own ? v.root : chosen (rootKey) > 0 ? 23.0 + chosen (rootKey) : v.root; }
    double rootNow() const noexcept { if (map_ != nullptr && ! map_->parts.empty()) { const auto& p = map_->parts.front(); return map_->single && chosen (rootKey) > 0 ? 23.0 + chosen (rootKey) : p.z.root; } return chosen (rootKey) > 0 ? 23.0 + chosen (rootKey) : builtIn().root; }

    // A new recording plays from the next key on; what the old one still sounds fades before it goes back. Another map of
    // the same recordings only changes hands.
    void takeOver() noexcept
    {
        if (leaving_ != nullptr) { for (const auto& v : voices_) if (v.stage != Voice::idle && v.map == leaving_.get()) return; if (! swap_.canRetire()) return; swap_.retire (leaving_.release()); }
        if (! swap_.waiting()) return;
        if (Map* next = swap_.take())
        {
            leaving_ = std::move (map_); map_.reset (next); switched_ = next->switchFirst;
            if (leaving_ != nullptr) for (auto& v : voices_) if (v.stage != Voice::idle && v.map == leaving_.get()) { if (leaving_->bank == next->bank) v.map = next; else v.leaves = true; }
        }
    }

    // --- files, on the control thread ---
    struct Loaded { std::shared_ptr<Bank> bank; KeyMap map; bool sfz = false; std::string remarks; };
    struct Reel { std::vector<float> l, r; double rate = 48000.0; std::atomic<int> at { 0 }; std::atomic<bool> stop { false }; };
    static bool isSfz (const std::string& p) { return p.size() > 4 && file::sfz::lower (p.substr (p.size() - 4)) == ".sfz"; }
    static bool readTake (const std::string& path, Take& t, std::string& why, bool cut, bool& wasCut)
    {
        file::Recording r; if (! file::readWav (file::toPath (path), kLongest, r, why)) return false;
        if (r.shortened && ! cut) { why = "the recording is longer than 30 seconds. Cut it first."; return false; }
        if (r.channels.size() > 2) { why = "the file has " + std::to_string (r.channels.size()) + " channels. Only mono and stereo recordings can be played."; return false; }
        if (r.length() < 32) { why = "the recording is too short to be played."; return false; }
        float peak = 0.0f; for (const auto& c : r.channels) for (const float x : c) peak = std::max (peak, std::abs (x));
        if (peak < 1.0e-5f) { why = "the file contains only silence."; return false; }
        wasCut = r.shortened; file::WavMarks m; file::readMarks (file::toPath (path), m); const auto n = (double) r.length(); if (m.loops) { m.to = std::min (m.to, n); m.loops = m.to - m.from >= 8.0; }
        writeOn (r.channels, m.loops ? m.from : 0.0, m.loops ? m.to : 0.0, r.sampleRate, t); t.marks = m; return true;
    }
    // A loop that begins or ends where the file does has nothing to read before or behind it: there the loop itself is written on.
    static constexpr int kBeyond = 8192;
    static bool needsMore (double from, double to, double n) { return to > from && (from < 2048.0 || n - to < 64.0); }
    static void writeOn (std::vector<std::vector<float>> channels, double from, double to, double rate, Take& t)
    {
        const int n = (int) channels.front().size(); int beyond = 0;
        if (needsMore (from, to, n)) { const int a = (int) from, length = std::max (1, (int) (to - from)), passes = 1 + kBeyond / length, last = (int) to + passes * length + kBeyond; beyond = std::max (0, last - n); for (auto& c : channels) { c.resize ((size_t) std::max (n, last)); for (int i = (int) to; i < last; ++i) c[(size_t) i] = c[(size_t) (a + (i - a) % length)]; } }
        t.set (std::move (channels), rate, beyond);
    }
    static bool loadFiles (const std::vector<std::string>& files, Loaded& to, std::string& error)
    {
        auto bank = std::make_shared<Bank>(); std::string first; int gone = 0;
        for (const auto& f : files)
        {
            auto t = std::make_unique<Take>(); std::string why; bool cut = false; const std::string here = files.size() > 1 ? file::find (f) : f; if (! readTake (here.empty() ? f : here, *t, why, false, cut)) { why = file::fileName (f) + ": " + why; if (files.size() == 1) { error = why; return false; } first += (first.empty() ? "" : "\n") + why; ++gone; continue; }
            if (t->marks.loops && t->marks.to > t->length) t->marks.to = t->length;
            findKey (*t); if (t->period <= 0.0 && t->marks.key >= 0.0) t->root = t->marks.key; t->measure();
            // It asks for a loop when it is still sounding at its end.
            double all = 0.0, last = 0.0; const int tail = std::max (1, t->length / 8); for (int i = 0; i < t->length; ++i) { const double v = t->at (i); all += v * v; if (i >= t->length - tail) last += v * v; }
            t->loops = last / tail > 0.03 * all / t->length; bank->takes.push_back (std::move (t)); bank->paths.push_back (f);
        }
        if (bank->takes.empty()) { error = first; return false; }
        if (gone > 0) to.remarks = std::to_string (gone) + " of " + std::to_string (files.size()) + " files cannot be played.\n" + first;
        to.map = spreadOut (*bank); to.bank = std::move (bank); return true;
    }
    // Several files without a map: each one around the key it was found at, those of one key by how hard they are struck, and what has no pitch side by side from C2 on.
    static KeyMap spreadOut (const Bank& b)
    {
        KeyMap m; const int n = (int) b.takes.size(); if (n == 1) { Zone z; z.root = b.takes[0]->root; m.zones.push_back (z); return m; }
        m.zones.resize ((size_t) n); std::vector<int> tuned; int next = 36;
        for (int i = 0; i < n; ++i) { Zone& z = m.zones[(size_t) i]; z.take = i; const Take& t = *b.takes[(size_t) i]; z.root = t.root; z.loop = t.marks.loops ? Zone::Loop::on : Zone::Loop::asFile; if (t.period > 0.0) tuned.push_back (i); else { z.low = z.high = std::min (127, next++); z.root = z.low; } }
        std::sort (tuned.begin(), tuned.end(), [&] (int a, int c) { return m.zones[(size_t) a].root < m.zones[(size_t) c].root; }); int low = tuned.size() < (size_t) n ? std::min (127, next) : 0;
        for (size_t i = 0; i < tuned.size();)
        {
            size_t e = i + 1; while (e < tuned.size() && m.zones[(size_t) tuned[e]].root - m.zones[(size_t) tuned[i]].root < 0.6) ++e; const double here = m.zones[(size_t) tuned[i]].root, there = e < tuned.size() ? m.zones[(size_t) tuned[e]].root : 999.0;
            const int high = std::clamp (e < tuned.size() ? (int) std::floor (0.5 * (here + there) + 0.1) : 127, low, 127); std::vector<int> same (tuned.begin() + (std::ptrdiff_t) i, tuned.begin() + (std::ptrdiff_t) e); std::sort (same.begin(), same.end(), [&] (int a, int c) { return b.takes[(size_t) a]->gain * b.takes[(size_t) a]->loud > b.takes[(size_t) c]->gain * b.takes[(size_t) c]->loud; });
            for (size_t k = 0; k < same.size(); ++k) { Zone& z = m.zones[(size_t) same[k]]; z.low = low; z.high = high; z.soft = (int) (128 * k / same.size()); z.hard = (int) (128 * (k + 1) / same.size()) - 1; }
            low = std::min (127, high + 1); i = e;
        }
        return m;
    }
    static bool loadSfz (const std::string& path, Loaded& to, std::string& error)
    {
        const std::string name = file::fileName (path) + ": "; file::SfzMap s; std::string why; if (! file::readSfz (file::toPath (path), s, why)) { error = name + why; return false; }
        const auto home = file::toPath (path).parent_path(); auto bank = std::make_shared<Bank>(); to.sfz = true; to.map.switchLow = s.switchLow; to.map.switchHigh = s.switchHigh; to.map.switchFirst = s.switchFirst;
        // Every recording once, unless two zones loop it differently at its ends.
        struct Wanted { std::string written, path; double from = 0.0, to = 0.0; std::unique_ptr<Take> take; std::string why; bool cut = false; }; std::vector<Wanted> wanted; std::map<std::string, int> known; std::vector<int> takes;
        for (const auto& z : s.zones)
        {
            const std::string key = file::sfz::lower (z.sample) + (z.loopTo > 0.0 || z.loopFrom > 0.0 ? "|" + std::to_string (z.loopFrom) + "|" + std::to_string (z.loopTo) : "");
            const auto [i, fresh] = known.try_emplace (key, (int) wanted.size()); if (fresh) { Wanted w; w.written = z.sample; w.from = std::max (0.0, z.loopFrom); w.to = z.loopTo; wanted.push_back (std::move (w)); } takes.push_back (i->second);
        }
        std::atomic<size_t> next { 0 }; std::atomic<double> bytes { 0.0 }; std::atomic<bool> full { false };
        const auto work = [&]
        {
            for (size_t i; (i = next.fetch_add (1)) < wanted.size() && ! full.load();)
            {
                Wanted& w = wanted[i];
                try
                {
                    const auto u = file::toText (file::sfz::Reader::inFolder (home, w.written)); w.path = file::find (u); if (w.path.empty()) { w.why = "?"; w.path = u; continue; }
                    auto t = std::make_unique<Take>(); if (! readTake (w.path, *t, w.why, true, w.cut)) continue;
                    // Points of the zone instead of those of the file.
                    if (w.to > 0.0 || w.from > 0.0) { const double n = t->length; double a = std::min (w.from, n - 1.0), b = w.to > 0.0 ? std::min (w.to, n) : t->marks.loops ? t->marks.to : n; if (b - a < 8.0) { a = 0.0; b = n; } if (! t->marks.loops || t->marks.from != a || t->marks.to != b) { std::vector<std::vector<float>> c; for (int side = 0; side < t->sides; ++side) c.emplace_back (t->data[0][side].begin() + kPad, t->data[0][side].begin() + kPad + t->length); auto again = std::make_unique<Take>(); writeOn (std::move (c), a, b, t->rate, *again); again->marks = { true, a, b, t->marks.key }; t = std::move (again); } }
                    t->measure(); double now = 0.0; for (const auto& level_ : t->data) for (const auto& side : level_) now += 4.0 * (double) side.size(); double before = bytes.load(); while (! bytes.compare_exchange_weak (before, before + now)) {} if (before + now > kMostMemory) full.store (true); w.take = std::move (t);
                }
                catch (const std::exception& e) { w.why = e.what(); if (w.path.empty()) w.path = w.written; }
            }
        };
        { std::vector<std::thread> hands; const int n = (int) std::min<size_t> ({ wanted.size(), 6, std::max<size_t> (1, std::thread::hardware_concurrency()) }) - 1; for (int i = 0; i < n; ++i) { try { hands.emplace_back (work); } catch (const std::exception&) { break; } } work(); for (auto& h : hands) h.join(); }
        if (full.load()) { error = name + "its recordings need more than " + std::to_string ((int) (kMostMemory / 1.0e6)) + " MB of memory."; return false; }
        std::vector<int> place (wanted.size(), -1); std::vector<std::string> gone, broken; int cut = 0;
        for (size_t i = 0; i < wanted.size(); ++i) { auto& w = wanted[i]; cut += w.cut ? 1 : 0; if (w.take != nullptr) { place[i] = (int) bank->takes.size(); bank->takes.push_back (std::move (w.take)); bank->paths.push_back (w.path); } else if (w.why == "?") gone.push_back (w.written); else broken.push_back (w.written + ": " + w.why); }
        const auto list = [] (const std::vector<std::string>& all) { std::string t; for (size_t i = 0; i < all.size() && i < 12; ++i) t += (i > 0 ? ", " : "") + all[i]; if (all.size() > 12) t += " and " + std::to_string (all.size() - 12) + " more"; return t; };
        if (bank->takes.empty()) { error = name + (gone.empty() ? "no recording can be read. " + list (broken) : "its recordings are missing: " + list (gone)); return false; }
        // The levels of the recordings against each other belong to the map.
        float common = 1.0e9f; for (const auto& t : bank->takes) common = std::min (common, t->gain * t->loud); for (auto& t : bank->takes) t->loud = common / t->gain;
        for (size_t i = 0; i < s.zones.size(); ++i)
        {
            const auto& f = s.zones[i]; const int take = place[(size_t) takes[i]]; if (take < 0) continue; Take& t = *bank->takes[(size_t) take]; Zone z; z.take = take;
            z.low = f.lowKey; z.high = f.highKey; z.soft = f.softest; z.hard = f.hardest; z.switchKey = f.switchKey; z.root = f.rootFromFile && t.marks.key >= 0.0 ? t.marks.key : f.root; z.perKey = f.perKey; z.tune = f.tune; z.gainDb = f.gainDb; z.pan = f.pan; z.touch = f.touch;
            z.from = std::min (f.from, (double) t.length - 16.0); z.to = f.to > z.from + 16.0 ? std::min (f.to, (double) t.length) : -1.0; z.cross = f.crossSeconds * t.rate; z.attack = f.attack; z.release = f.release; z.turns = f.turns; z.turn = std::min (f.turn, f.turns); z.chanceLow = f.chanceLow; z.chanceHigh = f.chanceHigh; z.group = f.group; z.offBy = f.offBy; z.when = f.when;
            z.loop = f.loop == Zone::Loop::asFile ? t.marks.loops ? Zone::Loop::on : Zone::Loop::off : f.loop; if (z.loop == Zone::Loop::on || z.loop == Zone::Loop::held) { z.loopFrom = t.marks.loops ? t.marks.from : 0.0; z.loopTo = t.marks.loops ? t.marks.to : t.length; }
            if (t.period <= 0.0) t.period = t.rate / hertz (z.root - z.tune); to.map.zones.push_back (z);
        }
        std::string& r = to.remarks; const auto say = [&r] (const std::string& line) { r += (r.empty() ? "" : "\n") + line; };
        if (! gone.empty()) say (std::to_string (gone.size()) + " of " + std::to_string (wanted.size()) + " recordings are missing: " + list (gone)); if (! broken.empty()) say ("Cannot be read: " + list (broken)); if (! s.missing.empty()) say ("Included files are missing: " + list (s.missing));
        if (cut > 0) say (std::to_string (cut) + (cut == 1 ? " recording is" : " recordings are") + " longer than 30 seconds and end there."); if (s.left > 0) say (std::to_string (s.left) + (s.left == 1 ? " region is" : " regions are") + " left out: played by a pedal, a release or a tone generator."); if (! s.unknown.empty()) say ("Not used: " + list ({ s.unknown.begin(), s.unknown.end() }));
        to.bank = std::move (bank); return true;
    }
    void apply (int zone, Zone& z, bool& mute) const { for (const auto& e : edits_) if (e.zone == zone) { z.low = e.low; z.high = e.high; z.soft = e.soft; z.hard = e.hard; z.root = e.root; z.gainDb = (float) e.gainDb; mute = e.mute; } }
    // Files and changes together, for the audio thread.
    void hand()
    {
        auto m = std::make_unique<Map>(); m->bank = loaded_.bank; m->switchLow = loaded_.map.switchLow; m->switchHigh = loaded_.map.switchHigh; m->switchFirst = loaded_.map.switchFirst; double longest = 0.0;
        if (loaded_.bank != nullptr)
        {
            m->single = loaded_.map.zones.size() == 1 && ! loaded_.sfz; int first = 999;
            for (size_t i = 0; i < loaded_.map.zones.size(); ++i)
            {
                Part p; p.z = loaded_.map.zones[i]; bool mute = false; apply ((int) i, p.z, mute); if (mute) { p.z.low = 200; p.z.high = 199; } p.take = loaded_.bank->takes[(size_t) p.z.take].get(); const Take& t = *p.take; if (p.z.switchKey >= 0) first = std::min (first, p.z.switchKey);
                double a = p.z.loopFrom, b = p.z.loopTo; if (b <= a && t.marks.loops) { a = t.marks.from; b = t.marks.to; }
                if (b > a && p.z.loop != Zone::Loop::off && p.z.loop != Zone::Loop::oneShot)
                {
                    p.exact = true; p.ls = p.z.loopFrom = a; p.le = p.z.loopTo = b;
                    if (needsMore (a, b, t.length) && t.marks.loops && t.marks.from == a && t.marks.to == b) { const double shift = (1 + kBeyond / std::max (1, (int) (b - a))) * std::floor (b - a); p.ls += shift; p.le += shift; }
                    p.cross = std::min ({ std::max (p.z.cross, 0.0015 * t.rate), p.ls, 0.5 * (b - a) }); p.like = alike (t, p.ls, p.le, p.cross);
                }
                if (p.z.release > 0.0f) longest = std::max (longest, (double) p.z.release); m->parts.push_back (p);
            }
            m->count.assign (m->parts.size(), 0); if (m->switchFirst < 0 && first < 999) m->switchFirst = first;
        }
        longest_.store ((float) longest, std::memory_order_relaxed); swap_.reclaim(); swap_.publish (std::move (m));
    }
    static double alike (const Take& t, double ls, double le, double cross)
    {
        double a = 0.0, b = 0.0, c = 0.0; const int n = (int) cross; const auto& x = t.data[0][0]; for (int i = 0; i < n; ++i) { const auto p = (size_t) (ls - cross + i + kPad), q = (size_t) (le - cross + i + kPad); if (q >= x.size()) break; const double u = x[p], v = x[q]; a += u * u; b += v * v; c += u * v; } return std::clamp (c / std::sqrt (a * b + 1.0e-20), 0.0, 1.0);
    }

    // --- keys ---
    void press (int note, float hard) noexcept
    {
        const int most = chosen (nphony) + 1; const double glideFrom = lastNote_; const bool more = keys_.any(); keys_.on (note, hard); lastNote_ = note;
        if (most == 1 && more && p_[slur] >= 0.5f)              // slurred: the card plays on, only its clock changes
            for (auto& v : voices_) if (v.stage != Voice::idle && v.down && ! v.leaves) { v.key = note; head (v, note); return; }
        // Cards that sound, the quietest that was let go first, then the oldest.
        if (std::all_of (voices_.begin(), voices_.end(), [] (const Voice& v) { return v.stage == Voice::idle; })) { now_ = p_; bend_ = bendTo_; }        // nothing sounds: nothing has to glide
        if (map_ == nullptr || map_->parts.empty()) { start (note, hard, most, glideFrom, nullptr); return; }
        Map& m = *map_; if (note >= m.switchLow && note <= m.switchHigh) switched_ = note;
        const int velocity = std::clamp ((int) std::lround (hard * 127.0f), 1, 127); chance_ = chance_ * 1664525u + 1013904223u; const float luck = (float) (chance_ >> 8) / 16777216.0f; int layers = 0;
        for (size_t i = 0; i < m.parts.size() && layers < std::min (4, most); ++i)
        {
            const Zone& z = m.parts[i].z; if (! z.plays (note, velocity) || (z.switchKey >= 0 && z.switchKey != switched_) || luck < z.chanceLow || luck >= z.chanceHigh || (z.when == Zone::When::first && more) || (z.when == Zone::When::legato && ! more)) continue;
            if (z.turns > 1 && (m.count[i]++ % z.turns) != z.turn - 1) continue;
            if (z.group != 0) for (auto& v : voices_) if (v.stage != Voice::idle && v.map != nullptr && v.offBy == z.group && v.born <= keysFrom_) v.leaves = true;
            start (note, hard, most, glideFrom, &m.parts[i]); ++layers; lastZone_.store ((int) i, std::memory_order_relaxed);
        }
        keysFrom_ = count_;
    }
    void start (int note, float hard, int most, double glideFrom, const Part* part) noexcept
    {
        int busy = 0; for (const auto& v : voices_) busy += v.stage != Voice::idle && ! v.leaves ? 1 : 0;
        while (busy >= most)
        {
            Voice* worst = nullptr; for (auto& v : voices_) { if (v.stage == Voice::idle || v.leaves) continue; if (worst == nullptr) { worst = &v; continue; } const bool a = v.stage == Voice::releasing, b = worst->stage == Voice::releasing; if (a != b ? a : a ? v.env * v.amp < worst->env * worst->amp : v.born < worst->born) worst = &v; }
            worst->leaves = true; --busy;
        }
        Voice* v = nullptr; for (auto& c : voices_) if (c.stage == Voice::idle) { v = &c; break; }
        if (v == nullptr) for (auto& c : voices_) if (c.leaves && (v == nullptr || c.dying < v->dying)) v = &c;
        if (v == nullptr) return;
        *v = Voice {}; v->stage = Voice::attacking; v->down = true; v->key = note; v->hard = hard; v->born = ++count_; v->slot = (int) (count_ % kVoices);
        const Take& t = part != nullptr ? *part->take : builtIn(); v->take = &t; v->back = p_[reverse] >= 0.5f; v->mode = chosen (converter); v->root = t.root; v->like = t.likeness; double first = 0.0, last = t.length;
        if (part != nullptr)
        {
            const Zone& z = part->z; v->map = map_.get(); v->own = ! map_->single; v->root = z.root; v->perKey = z.perKey; v->tune = z.tune; v->gain = (float) dsp::dbToGain (z.gainDb); v->pan = z.pan; v->touch = z.touch; v->group = z.group; v->offBy = z.offBy; v->release = z.release; v->oneShot = z.loop == Zone::Loop::oneShot; v->silent = z.loop == Zone::Loop::off || v->oneShot; first = z.from; if (z.to > first) last = z.to;
            // The points of the file, unless the dials have them: with one recording the player chooses.
            if (part->exact && (z.loop != Zone::Loop::asFile || chosen (loopPoints) == 1)) { v->exact = true; v->xs = v->back ? z.loopFrom : part->ls; v->xe = v->back ? z.loopTo : part->le; v->xc = part->cross; v->xl = part->like; v->showFrom = z.loopFrom; v->showTo = z.loopTo; }
        }
        double a = first + 0.01 * p_[Param::start] * (last - first), b = first + 0.01 * p_[end] * (last - first); if (b < a + 32.0) { b = std::min ((double) t.length, a + 32.0); a = b - std::min (32.0, b); }
        if (chosen (memory) == 1) { const double fits = kCard * t.rate / p_[sampleRate]; if (b - a > fits) { if (v->back) a = b - fits; else b = a + fits; } }
        v->from = a; v->to = b;
        v->note = v->aim = note; if (p_[glide] > 1.0f && glideFrom >= 0.0) { v->note = glideFrom; head (*v, note); }
        const double ms = std::max ((double) p_[attack], part != nullptr ? 1000.0 * part->z.attack : 0.0) * std::exp2 (0.01 * p_[hardAttack] * 6.0 * (1.0 - hard)); v->attackStep = 1000.0 / (std::max (0.3, ms) * fs_);
        loopOf (*v, true); steer (*v); v->g = v->gTo; v->amp = v->ampTo;
    }
    void head (Voice& v, double note) noexcept { v.aim = note; const double ticks = std::max (1.0, 0.001 * p_[glide] * fs_ / kTick); v.noteStep = (note - v.note) / ticks; }
    void lift (int note) noexcept
    {
        const bool was = keys_.any(); keys_.off (note);
        if (was && keys_.any() && chosen (nphony) == 0)         // one card: back to the key that is still down
        {
            for (auto& v : voices_) if (v.stage != Voice::idle && v.down && v.key == note && ! v.leaves) { v.key = keys_.last(); lastNote_ = v.key; head (v, v.key); if (p_[glide] <= 1.0f) v.note = v.aim; }
            return;
        }
        for (auto& v : voices_) if (v.stage != Voice::idle && v.down && v.key == note) { v.down = false; if (pedal_) v.pedal = true; else release (v); }
    }
    void release (Voice& v) noexcept { if (v.stage != Voice::idle && ! v.oneShot) v.stage = Voice::releasing; }

    // --- loop: always a whole number of periods, so that short ones stay in tune ---
    void loopOf (Voice& v, bool first) noexcept
    {
        const Take& t = *v.take; const double all = v.to - v.from; const int choice = chosen (loop); const bool exact = v.exact && choice == 0; v.loops = choice == 2 || (choice == 0 && (exact || (t.loops && ! v.silent))); if (! v.loops || v.crossing) return;
        const double period = t.period > 0.0 ? t.period : 0.0, unit = period > 0.0 ? period : 1.0;
        const double shift = chosen (wheelTo) == toLoop ? 60.0 * mod_ : 0.0;
        v.alike = exact ? v.xl : v.like;
        if (exact)
        {
            double from = v.back ? v.to - v.xe : v.xs - v.from, to = v.back ? v.to - v.xs : v.xe - v.from; const double by = std::min (0.01 * shift * all, std::max (0.0, (double) t.data[0][0].size() - 2 * kPad - v.from - to - 1.0)); from += by; to += by;
            if (from < 0.0 || to - from < 1.0) { v.loops = false; return; } const double over = std::min (v.xc, from);
            if (first || v.u < to - over) { v.ls = from; v.le = to; v.cross = over; } return;
        }
        double ls = 0.01 * std::min (95.0, now_[loopStart] + shift) * all, length = std::max (0.01 * now_[loopLength] * all, std::max (unit, 0.002 * t.rate)), cross = 0.01 * now_[crossfade] * std::min (length, 0.5 * all);
        length = std::max (1.0, std::round (length / unit)) * unit; if (length > all - cross) length = std::floor ((all - cross) / unit) * unit;
        if (length < unit) { cross = 0.0; length = std::max (1.0, std::floor (all / unit)) * unit; if (length > all) length = all; }
        cross = std::min (cross, length); ls = std::clamp (ls, cross, std::max (cross, all - length)); const double le = ls + length;
        if (first || v.u < le - cross) { v.ls = ls; v.le = le; v.cross = cross; return; }
        if (std::abs (ls - v.ls) < 1.0 && std::abs (le - v.le) < 1.0) return;
        // The new loop lies behind: cross over to it from here.
        const double room = std::max (0.0, all - v.u), blend = std::min ({ std::max (cross, 0.004 * t.rate), room, ls > 0.0 ? ls : 0.0 });
        v.ls = ls; v.le = le; v.cross = cross; v.crossing = true; v.crossFrom = v.u; v.crossLength = blend; v.into = ls;
    }

    // --- controls ---
    void control() noexcept
    {
        const double quick = 1.0 - std::exp (-kTick / (0.004 * fs_)); for (int i = 0; i < numParams; ++i) now_[(size_t) i] += (float) quick * (p_[(size_t) i] - now_[(size_t) i]);
        bend_ += quick * (bendTo_ - bend_); mod_ += quick * (std::max (wheel_, breath_) - mod_); pressNow_ += quick * (press_ - pressNow_);
        perKey_.glide (quick);
        vibrato_ += p_[vibratoRate] * kTick / fs_; vibrato_ -= std::floor (vibrato_);
        int busy = 0; double place = 0.0; unsigned long long newest = 0;
        for (auto& v : voices_) if (v.stage != Voice::idle) { loopOf (v, false); steer (v); ++busy; if (v.born > newest) { newest = v.born; double at = v.back ? v.to - v.u : v.from + v.u; if (v.exact && at > v.showTo && v.loops && ! v.back) at = v.showFrom + std::fmod (at - v.showFrom, v.showTo - v.showFrom); place = at / std::max (1, v.take->length); } }
        shown_[0].store ((float) rootNow(), std::memory_order_relaxed); shown_[1].store ((float) busy, std::memory_order_relaxed); shown_[2].store ((float) (100.0 * place), std::memory_order_relaxed);
    }
    void steer (Voice& v) noexcept
    {
        const Take& t = *v.take; const int wheelIs = chosen (wheelTo);
        if (v.noteStep != 0.0) { v.note += v.noteStep; if ((v.aim - v.note) * v.noteStep <= 0.0) { v.note = v.aim; v.noteStep = 0.0; } }
        const double shake = now_[vibratoDepth] + (wheelIs == toVibrato ? 60.0 * mod_ : 0.0) + 60.0 * std::max (pressNow_, (double) keyPress_[v.key & 127]);
        const double away = (v.note - rootOf (v)) * v.perKey + v.tune + now_[tune] + 0.01 * now_[fine] + bend_ + perKey_.bend (v.key) + 0.01 * shake * std::sin (2 * kPi * vibrato_), turn = std::exp2 (std::clamp (away, -96.0, 96.0) / 12.0);
        v.ratio = std::min (turn * t.rate / fs_, 250.0); v.plainPlace = placeFor (v.ratio);
        // The card's clock. Far above the host's rate every second byte says the same.
        double clock = now_[sampleRate] * turn; v.stride = t.rate / now_[sampleRate]; while (clock > 4.0 * fs_) { clock *= 0.5; v.stride *= 2.0; } v.every = fs_ / clock; v.tickPlace = placeFor (v.stride);
        const double fc = std::clamp (now_[filter] * std::exp2 (0.01 * now_[track] * away / 12.0 + (wheelIs == toFilter ? 4.0 * mod_ : 0.0) + 3.0 * perKey_.bright (v.key)), 20.0, 0.46 * fs_); v.gTo = std::tan (kPi * fc / fs_);
        const double touch = 1.0 + 0.01 * now_[hardLevel] * v.touch * (std::pow (v.hard, 1.4) - 1.0), swell = wheelIs == toLevel ? 0.2 + 0.8 * mod_ : 1.0;
        v.ampTo = (float) (t.loud * v.gain * touch * swell * dsp::dbToGain (now_[level]));
        static constexpr double seats[kVoices] { -0.35, 0.35, -0.8, 0.8, -0.1, 0.1, -0.6, 0.6 }; const double seat = 0.25 * kPi * std::clamp (1.0 + 0.01 * now_[spread] * seats[v.slot] + v.pan, 0.0, 2.0);
        v.panL = (float) (1.41421356 * std::cos (seat)); v.panR = (float) (1.41421356 * std::sin (seat));
        const double in = dsp::dbToGain (now_[sampling]); in_ = (float) in; back_ = (float) (in < 1.0 ? 1.0 / in : 1.0 / std::sqrt (in));
    }

    // --- sound ---
    // What the memory holds at u, both ends of a loop crossed.
    void fetch (const Voice& v, const Place& p, float* out) const noexcept
    {
        const Take& t = *v.take; const auto where = [&v] (double u) { return v.back ? v.to - 1.0 - u : v.from + u; };
        read (t, where (v.u), p, out);
        if (v.crossing && v.crossLength > 0.0)
        {
            const double w = std::clamp ((v.u - v.crossFrom) / v.crossLength, 0.0, 1.0), a = std::cos (0.5 * kPi * w), b = std::sin (0.5 * kPi * w), even = 1.0 / std::sqrt (1.0 + 2.0 * v.alike * a * b);
            float other[2]; read (t, where (v.into - v.crossLength + v.u - v.crossFrom), p, other); for (int c = 0; c < 2; ++c) out[c] = (float) (even * (a * out[c] + b * other[c]));
        }
        if (! v.loops) { const double left = (v.to - v.from - v.u) / (0.002 * t.rate); if (left < 1.0) { const float g = (float) std::max (0.0, left); out[0] *= g; out[1] *= g; } }
    }
    void advance (Voice& v, double by) const noexcept
    {
        v.u += by; if (! v.loops && ! v.crossing) return;
        for (int guard = 0; guard < 8; ++guard)
        {
            if (! v.crossing && v.u >= v.le - v.cross) { v.crossing = true; v.crossFrom = v.le - v.cross; v.crossLength = v.cross; v.into = v.ls; }
            if (! v.crossing || v.u < v.crossFrom + v.crossLength) return;
            v.u += v.into - v.crossFrom - v.crossLength; v.crossing = false; if (! v.loops) return;
        }
        v.u = v.ls;             // a loop shorter than one stride
    }
    void tick (Voice& v, double late) noexcept             // `late`: how long before the coming sample the clock ticked, 0 .. 1
    {
        float x[2]; fetch (v, v.tickPlace, x); const float gain = v.take->gain * in_, full = v.mode == eightBit ? 128.0f : 32768.0f;
        const double f = std::clamp (late, 0.0, 1.0) * kFine; const int q = std::min (kFine - 1, (int) f); const Vec w ((float) (f - q)); const float* a = steps().rows.data() + q * kStep; const float* b = a + kStep;
        for (int c = 0; c < (v.take->sides > 1 ? 2 : 1); ++c)
        {
            const float byte = std::clamp (std::floor (x[c] * gain * full + 0.5f), -full, full - 1.0f) / full * back_, d = byte - v.last[c]; if (d == 0.0f) continue; v.last[c] = byte;
            float* e = v.extra[(size_t) c].data() + v.w; const Vec by (d); for (int i = 0; i < kStep; i += 8) { const Vec u = Vec::load (a + i); pitch::mulAdd (by, pitch::mulAdd (w, Vec::load (b + i) - u, u), Vec::load (e + i)).store (e + i); }
        }
        advance (v, v.stride);
    }
    void voice (Voice& v, float* left, float* right, int n) noexcept
    {
        const Take& t = *v.take; const bool stereo = t.sides > 1; const int mode = chosen (converter); const double all = v.to - v.from;
        const double fall = std::exp (-1.0 / (0.36 * p_[decay] * fs_)), hold = 0.01 * p_[sustainLevel], damp = std::exp (-1000.0 / (0.25 * p_[damping] * (v.release > 0.0f ? 4.0 * v.release : 1.0) * fs_)), away = 1000.0 / (5.0 * fs_), gStep = (v.gTo - v.g) / n; const float ampStep = (v.ampTo - v.amp) / (float) n, settle = (float) std::exp (-1000.0 / (1.5 * fs_));
        const bool changed = mode != v.mode; if (changed) { v.mode = mode; if (mode != clean) { v.wait = 0.0; for (int c = 0; c < 2; ++c) { v.extra[(size_t) c].fill (0.0f); v.plain[(size_t) c].fill (v.out[c]); v.last[c] = v.out[c]; } } }
        const float direct = t.gain;
        for (int i = 0; i < n; ++i)
        {
            float y[2];
            if (v.mode == clean) { fetch (v, v.plainPlace, y); y[0] *= direct; y[1] *= direct; advance (v, v.ratio); if (changed && i == 0) for (int c = 0; c < 2; ++c) v.gap[c] = v.out[c] - y[c]; }
            else
            {
                while (v.wait <= 0.0) { tick (v, -v.wait); v.wait += v.every; } v.wait -= 1.0;
                for (int c = 0; c < (stereo ? 2 : 1); ++c) { auto& e = v.extra[(size_t) c]; auto& d = v.plain[(size_t) c]; d[(size_t) ((v.w + kStep / 2) & (kRing - 1))] = v.last[c]; y[c] = d[(size_t) v.w] + e[(size_t) v.w]; e[(size_t) v.w] = 0.0f; } if (! stereo) y[1] = y[0];
                if (++v.w == kRing) { v.w = 0; for (auto& e : v.extra) { std::copy (e.begin() + kRing, e.end(), e.begin()); std::fill (e.begin() + kRing, e.end(), 0.0f); } }
            }
            for (int c = 0; c < 2; ++c) { y[c] += v.gap[c]; v.gap[c] *= settle; v.out[c] = y[c]; }
            // Four poles, flat up to the corner. Trapezoidal, solved without a delay in the loop.
            v.g += gStep; const double g = v.g; double z[2] { y[0], y[1] };
            for (int stage = 0; stage < 2; ++stage) { const double k = stage == 0 ? 1.84775907 : 0.76536686, d = 1.0 / (1.0 + g * (g + k)); for (int c = 0; c < (stereo ? 2 : 1); ++c) { double* s = v.s[c] + 2 * stage; const double hp = (z[c] - (g + k) * s[0] - s[1]) * d, bp = g * hp + s[0], lp = g * bp + s[1]; s[0] = g * hp + bp; s[1] = g * bp + lp; z[c] = lp; } } if (! stereo) z[1] = z[0];
            if (v.stage == Voice::attacking) { v.env += v.attackStep; if (v.env >= 1.0) { v.env = 1.0; v.stage = Voice::held; } } else if (v.stage == Voice::held) v.env = hold + (v.env - hold) * fall; else v.env *= damp;
            if (v.leaves) v.dying -= away; v.amp += ampStep;
            const float e = (float) (v.env * std::max (0.0, v.dying)) * v.amp; left[i] += e * v.panL * (float) z[0]; right[i] += e * v.panR * (float) z[1];
        }
        if (v.dying <= 0.0 || (v.stage == Voice::releasing && v.env < 1.0e-5) || (v.stage == Voice::held && v.env < 1.0e-5) || (! v.loops && ! v.crossing && v.u > all + 0.02 * t.rate)) v.stage = Voice::idle;
    }

    double fs_ = 48000.0; std::array<float, numParams> p_ {}, now_ {}, low_ {}, high_ {};
    std::array<Voice, kSlots> voices_; Keys keys_; std::array<float, 128> keyPress_ {}; unsigned long long clock_ = 0, count_ = 0;
    bool pedal_ = false; double bend_ = 0.0, bendTo_ = 0.0, wheel_ = 0.0, breath_ = 0.0, press_ = 0.0, mod_ = 0.0, pressNow_ = 0.0, vibrato_ = 0.0, lastNote_ = -1.0; float in_ = 1.0f, back_ = 1.0f;
    file::Swap<Map> swap_; std::unique_ptr<Map> map_, leaving_; std::array<std::atomic<float>, 3> shown_ {};
    int switched_ = -1; unsigned chance_ = 20260101u; unsigned long long keysFrom_ = 0; std::atomic<int> lastZone_ { -1 }; std::atomic<float> longest_ { 0.0f };
    Loaded loaded_; std::vector<ZoneEdit> edits_;                                                   // control thread
    std::unique_ptr<Reel> reel_; std::atomic<Reel*> reelNow_ { nullptr }; mutable std::atomic<float> heard_ { 0.0f };       // the first belongs to the control thread while the second is empty
};
} // namespace

void addSampleKeys (Registry& r)
{
    EffectInfo i; i.id = "synth.sample-keys"; i.name = "Card Sampler"; i.category = "Instrument"; i.reference = "Fairlight CMI"; i.instrument = true; i.method = Method::behavioural;
    i.note = "Plays your own WAV (mono or stereo, up to 30 seconds), a map of several as SFZ, or one of 16 sounds made for it on eight voice cards: bytes at a clock that follows the key, with all images, and a four-pole filter that follows too. "
             "The jitter of the original's clock, its converter and its exact filter curve are not modelled; loops keep to whole periods of the sound instead of pages of 128 bytes.";
    i.params = SampleKeys::controls();
    r.add ({ i, [] { return std::make_unique<SampleKeys>(); } });
}
} // namespace mr::synth
