// Cloud Keys: clouds of grains and standing spectra on keys, after the Tasty Chips GR-MEGA.
//
// Grains: every key throws short pieces of a recording, each with a place, a pitch, a direction and a seat of its own.
// They start between the samples, so that a clock at the pitch of the key gives a clean tone of that pitch whatever
// the recording is. One voice after the other gives grains up when all 48 are in use.
//
// Spectral: a phase vocoder. Two spectra one step apart say how fast every partial turns, so the place in the recording
// may move at any speed or stand still while the partials go on turning. The phases around a peak keep to the peak, as
// Laroche and Dolson described it in 1999. The transform back gives a pair of signals 90 degrees apart, which makes
// Shift an exact shift in hertz.
//
// The recording is a WAV of the player's, one of 14 made here, or the last eight seconds of what comes into the block.
#include "Instrument.h"

#include "../../blocks/FileSupport.h"
#include "../../blocks/WavFile.h"
#include "../../core/Dsp.h"
#include "../pitch/Simd.h"

#include <atomic>
#include <random>

namespace mr::synth
{
namespace
{
using pitch::Vec;
constexpr double kPi = dsp::kPi;
constexpr int kTick = 16;                   // samples between two looks at the controls
constexpr double kLongest = 30.0, kLive = 8.0;      // seconds of a file; of the memory of what comes in

// --- Fourier transform --------------------------------------------------------------------
// Complex, powers of two from 64: passes of four that sort themselves, one of two at the end where needed.
class Fourier
{
public:
    void prepare (int n)
    {
        n_ = n; ar_.assign ((size_t) n, 0.0f); ai_ = ar_; turns_.clear();
        for (int m = n; m >= 4; m /= 4) for (int p = 0; p < m / 4; ++p) for (int k = 1; k <= 3; ++k) { const double a = -2.0 * kPi * p * k / m; turns_.push_back ((float) std::cos (a)); turns_.push_back ((float) std::sin (a)); }
    }
    int size() const noexcept { return n_; }
    // In place. With re and im exchanged it is the inverse, n times too large.
    void forward (float* re, float* im) noexcept
    {
        float* xr = re; float* xi = im; float* yr = ar_.data(); float* yi = ai_.data(); const float* w = turns_.data(); int m = n_, s = 1;
        for (; m >= 4; m /= 4, s *= 4)
        {
            const int q4 = m / 4, a = s * q4, b = 2 * a, c = 3 * a;
            for (int p = 0; p < q4; ++p, w += 6)
            {
                const float* r = xr + s * p; const float* i = xi + s * p; float* u = yr + 4 * s * p; float* v = yi + 4 * s * p; int q = 0;
                if (s >= 8)
                {
                    const Vec w1r (w[0]), w1i (w[1]), w2r (w[2]), w2i (w[3]), w3r (w[4]), w3i (w[5]);
                    for (; q < s; q += 8)
                    {
                        const Vec r0 = Vec::load (r + q), r1 = Vec::load (r + q + a), r2 = Vec::load (r + q + b), r3 = Vec::load (r + q + c), i0 = Vec::load (i + q), i1 = Vec::load (i + q + a), i2 = Vec::load (i + q + b), i3 = Vec::load (i + q + c);
                        const Vec ar = r0 + r2, br = r0 - r2, cr = r1 + r3, dr = r1 - r3, ai = i0 + i2, bi = i0 - i2, ci = i1 + i3, di = i1 - i3;
                        (ar + cr).store (u + q); (ai + ci).store (v + q); const Vec x1 = br + di, y1 = bi - dr, x2 = ar - cr, y2 = ai - ci, x3 = br - di, y3 = bi + dr;
                        (x1 * w1r - y1 * w1i).store (u + q + s); (x1 * w1i + y1 * w1r).store (v + q + s); (x2 * w2r - y2 * w2i).store (u + q + 2 * s); (x2 * w2i + y2 * w2r).store (v + q + 2 * s); (x3 * w3r - y3 * w3i).store (u + q + 3 * s); (x3 * w3i + y3 * w3r).store (v + q + 3 * s);
                    }
                }
                for (; q < s; ++q)
                {
                    const float ar = r[q] + r[q + b], br = r[q] - r[q + b], cr = r[q + a] + r[q + c], dr = r[q + a] - r[q + c], ai = i[q] + i[q + b], bi = i[q] - i[q + b], ci = i[q + a] + i[q + c], di = i[q + a] - i[q + c];
                    u[q] = ar + cr; v[q] = ai + ci; const float x1 = br + di, y1 = bi - dr, x2 = ar - cr, y2 = ai - ci, x3 = br - di, y3 = bi + dr;
                    u[q + s] = x1 * w[0] - y1 * w[1]; v[q + s] = x1 * w[1] + y1 * w[0]; u[q + 2 * s] = x2 * w[2] - y2 * w[3]; v[q + 2 * s] = x2 * w[3] + y2 * w[2]; u[q + 3 * s] = x3 * w[4] - y3 * w[5]; v[q + 3 * s] = x3 * w[5] + y3 * w[4];
                }
            }
            std::swap (xr, yr); std::swap (xi, yi);
        }
        if (m == 2) { for (int q = 0; q < s; ++q) { const float r = xr[q], i = xi[q]; yr[q] = r + xr[q + s]; yi[q] = i + xi[q + s]; yr[q + s] = r - xr[q + s]; yi[q + s] = i - xi[q + s]; } std::swap (xr, yr); std::swap (xi, yi); }
        if (xr != re) { std::copy (xr, xr + n_, re); std::copy (xi, xi + n_, im); }
    }
private:
    int n_ = 0; std::vector<float> ar_, ai_, turns_;
};

// --- reading between the samples ----------------------------------------------------------
double bessel (double x) noexcept { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; }
double lowpass (double t, double cut, double half, double beta) noexcept { const double u = t / half, x = 2.0 * kPi * cut * t; return std::abs (u) >= 1.0 ? 0.0 : 2.0 * cut * (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (x) / x) * bessel (beta * std::sqrt (1.0 - u * u)) / bessel (beta); }
constexpr int kTaps = 24, kPhases = 128, kCuts = 7, kLevels = 9, kPad = 48;     // corners a sixth of an octave apart
struct Kernel
{
    std::vector<float> rows = std::vector<float> ((size_t) (kCuts * (kPhases + 1) * kTaps));
    Kernel() { for (int c = 0; c < kCuts; ++c) for (int p = 0; p <= kPhases; ++p) { float* r = rows.data() + (c * (kPhases + 1) + p) * kTaps; double sum = 0.0; for (int j = 0; j < kTaps; ++j) { r[j] = (float) lowpass (j - (kTaps / 2 - 1) - (double) p / kPhases, 0.43 * std::exp2 (-c / 6.0), kTaps / 2, 6.8); sum += r[j]; } for (int j = 0; j < kTaps; ++j) r[j] = (float) (r[j] / sum); } }
};
// Every block makes it when it is built, and the audio thread only follows the pointer: a static object inside a function takes a lock the first time a thread comes by.
std::atomic<const Kernel*> kernelMade { nullptr }; const Kernel& kernel() noexcept { return *kernelMade.load (std::memory_order_relaxed); }
struct Place { int level = 0, cut = 0; double scale = 1.0; };
Place placeFor (double ratio, int levels) noexcept { const double o = std::log2 (std::max (ratio, 1.0)); Place p; p.level = std::min (levels - 1, (int) o); p.cut = std::clamp ((int) std::ceil ((o - p.level) * 6.0 - 1.0e-6), 0, kCuts - 1); p.scale = std::exp2 (-p.level); return p; }
// The halving filter, for recordings and for what comes in.
constexpr int kHalf = 24;
const std::array<float, 2 * kHalf + 1>& makeHalving() { static const auto h = [] { std::array<float, 2 * kHalf + 1> a {}; double s = 0.0; for (int j = -kHalf; j <= kHalf; ++j) { a[(size_t) (j + kHalf)] = (float) lowpass (j, 0.225, kHalf + 1, 6.8); s += a[(size_t) (j + kHalf)]; } for (auto& v : a) v = (float) (v / s); return a; }(); return h; }
std::atomic<const std::array<float, 2 * kHalf + 1>*> halvingMade { nullptr }; const std::array<float, 2 * kHalf + 1>& halving() noexcept { return *halvingMade.load (std::memory_order_relaxed); }

struct Material
{
    double rate = 32000.0, root = 60.0; float loud = 1.0f; int length = 0, sides = 1; std::vector<float> data[kLevels][2];
    void set (std::vector<std::vector<float>> c, double r)
    {
        rate = r; sides = (int) c.size(); length = (int) c.front().size(); const auto& h = halving();
        for (int s = 0; s < sides; ++s)
        {
            auto x = std::move (c[(size_t) s]);
            for (int l = 0; l < kLevels; ++l)
            {
                auto& d = data[l][s]; d.assign (x.size() + 2 * kPad, 0.0f); std::copy (x.begin(), x.end(), d.begin() + kPad); std::vector<float> next ((x.size() + 1) / 2); const int n = (int) x.size();
                for (int i = 0; i < (int) next.size(); ++i) { float v = 0.0f; for (int j = std::max (-kHalf, -2 * i), last = std::min (kHalf, n - 1 - 2 * i); j <= last; ++j) v += h[(size_t) (j + kHalf)] * x[(size_t) (2 * i + j)]; next[(size_t) i] = v; } x = std::move (next);
            }
        }
        const int span = std::max (1, std::min (length, (int) (0.3 * rate))); double most = 0.0, sum = 0.0; float peak = 0.0f;
        for (int i = 0; i < length; ++i) for (int s = 0; s < sides; ++s) { const double v = data[0][s][(size_t) (i + kPad)]; peak = std::max (peak, (float) std::abs (v)); sum += v * v / sides; if (i >= span) { const double w = data[0][s][(size_t) (i - span + kPad)]; sum -= w * w / sides; } most = std::max (most, sum / span); }
        loud = (float) std::min (0.17 / (std::sqrt (most) + 1.0e-9), 0.9 / (peak + 1.0e-9));
    }
    void read (double at, const Place& p, float* out) const noexcept
    {
        const double x = at * p.scale; const int n = (int) data[p.level][0].size(), i = (int) std::floor (x), first = i - (kTaps / 2 - 1) + kPad; if (first < 0 || first + kTaps > n) { out[0] = out[1] = 0.0f; return; }
        const double f = (x - i) * kPhases; const int q = std::min (kPhases - 1, (int) f); const Vec w ((float) (f - q)); const float* a = kernel().rows.data() + (p.cut * (kPhases + 1) + q) * kTaps; const float* b = a + kTaps; const float* l = data[p.level][0].data() + first; const float* r = sides > 1 ? data[p.level][1].data() + first : nullptr; Vec sl, sr;
        for (int j = 0; j < kTaps; j += 8) { const Vec u = Vec::load (a + j), k = pitch::mulAdd (w, Vec::load (b + j) - u, u); sl = pitch::mulAdd (k, Vec::load (l + j), sl); if (r != nullptr) sr = pitch::mulAdd (k, Vec::load (r + j), sr); }
        out[0] = pitch::sum (sl); out[1] = r != nullptr ? pitch::sum (sr) : out[0];
    }
};

// The last seconds of what came in, at three rates. The start of each memory is repeated behind its end.
constexpr int kLiveLevels = 3, kMargin = 288;          // samples that have to be there behind the newest one that is read
class Ears
{
public:
    void prepare (double rate) { int n = 65536; while (n < kLive * rate + 8192) n *= 2; size_ = n; for (int l = 0; l < kLiveLevels; ++l) for (auto& d : data_[l]) d.assign ((size_t) (n >> l) + kTaps, 0.0f); step_ = 1.0 / (0.005 * rate); clear(); }
    void clear() noexcept { for (auto& l : data_) for (auto& d : l) std::fill (d.begin(), d.end(), 0.0f); head = size_; gate_ = 0.0; }
    void hear (const float* l, const float* r, int n, bool shut) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            gate_ = std::clamp (gate_ + (shut ? -step_ : step_), 0.0, 1.0); if (gate_ <= 0.0 && shut) continue;
            const float g = (float) gate_; put (0, 0, head, g * file::clean (l[i])); put (0, 1, head, g * file::clean (r[i])); halve (0, head); ++head;
        }
    }
    bool running() const noexcept { return gate_ > 0.0; }
    int size() const noexcept { return size_; }
    long long head = 0;                     // samples written; the newest one is head - 1
    void read (double at, const Place& p, float* out) const noexcept
    {
        const double x = at * p.scale; const auto i = (long long) std::floor (x); const int first = (int) ((i - (kTaps / 2 - 1)) & ((size_ >> p.level) - 1));
        const double f = (x - (double) i) * kPhases; const int q = std::min (kPhases - 1, (int) f); const Vec w ((float) (f - q)); const float* a = kernel().rows.data() + (p.cut * (kPhases + 1) + q) * kTaps; const float* b = a + kTaps; const float* l = data_[p.level][0].data() + first; const float* r = data_[p.level][1].data() + first; Vec sl, sr;
        for (int j = 0; j < kTaps; j += 8) { const Vec u = Vec::load (a + j), k = pitch::mulAdd (w, Vec::load (b + j) - u, u); sl = pitch::mulAdd (k, Vec::load (l + j), sl); sr = pitch::mulAdd (k, Vec::load (r + j), sr); }
        out[0] = pitch::sum (sl); out[1] = pitch::sum (sr);
    }
private:
    void put (int level, int side, long long at, float v) noexcept { const int n = size_ >> level, i = (int) (at & (n - 1)); auto& d = data_[level][side]; d[(size_t) i] = v; if (i < kTaps) d[(size_t) (n + i)] = v; }
    void halve (int level, long long at) noexcept
    {
        if (level + 1 >= kLiveLevels || (at & 1) != 0) return; const auto& h = halving(); const int mask = (size_ >> level) - 1;
        for (int s = 0; s < 2; ++s) { const auto& d = data_[level][s]; float v = 0.0f; for (int j = 0; j <= 2 * kHalf; ++j) v += h[(size_t) j] * d[(size_t) ((at - j) & mask)]; put (level + 1, s, (at - kHalf) >> 1, v); }     // kHalf is even: the place is exact
        halve (level + 1, (at - kHalf) >> 1);
    }
    std::vector<float> data_[kLiveLevels][2]; int size_ = 0; double gate_ = 0.0, step_ = 0.01;
};

// --- the key of a file --------------------------------------------------------------------
// Autocorrelation of a windowed piece, divided by that of the window (Boersma 1993), in up to 20 places; the middle answer.
double findRoot (const Material& m)
{
    int level = 0; double rate = m.rate; while (rate > 24000.0) { rate *= 0.5; ++level; } const int n = (int) m.data[level][0].size() - 2 * kPad, size = 8192, w = std::min ({ n, size / 2, (int) (0.13 * rate) }), longest = w / 2; if (w < 256) return 60.0;
    Fourier f; f.prepare (size); std::vector<float> re ((size_t) size), im ((size_t) size), window ((size_t) size, 0.0f), own; for (int i = 0; i < w; ++i) window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / w));
    const auto match = [&] { f.forward (re.data(), im.data()); for (int i = 0; i < size; ++i) { re[(size_t) i] = re[(size_t) i] * re[(size_t) i] + im[(size_t) i] * im[(size_t) i]; im[(size_t) i] = 0.0f; } f.forward (re.data(), im.data()); };
    re = window; match(); own = re; struct Heard { double power, note; }; std::vector<Heard> all; const int places = std::min (20, 1 + (n - w) / std::max (1, w / 2)); double top = 0.0;
    for (int k = 0; k < places; ++k)
    {
        const int at = places > 1 ? (int) ((double) (n - w) * k / (places - 1)) : 0; std::fill (im.begin(), im.end(), 0.0f); std::fill (re.begin(), re.end(), 0.0f); double mean = 0.0; const auto x = [&] (int i) { float v = 0.0f; for (int s = 0; s < m.sides; ++s) v += m.data[level][s][(size_t) (at + i + kPad)]; return v; };
        for (int i = 0; i < w; ++i) mean += x (i); mean /= w; for (int i = 0; i < w; ++i) re[(size_t) i] = window[(size_t) i] * (float) (x (i) - mean); match(); const double power = re[0]; top = std::max (top, power); if (power <= 0.0) continue;
        std::vector<double> c ((size_t) longest); for (int i = 0; i < longest; ++i) c[(size_t) i] = re[(size_t) i] / power * own[0] / own[(size_t) i]; int from = 1; while (from < longest && c[(size_t) from] > 0.0) ++from; double best = 0.0; for (int i = from; i < longest; ++i) best = std::max (best, c[(size_t) i]); double lag = 0.0;
        const auto exact = [&] (int i) { const double p = c[(size_t) i - 1], q = c[(size_t) i], r = c[(size_t) i + 1], d = p - 2 * q + r; return i + (std::abs (d) > 1.0e-12 ? 0.5 * (p - r) / d : 0.0); };
        if (best >= 0.6) for (int i = std::max (2, from); i + 1 < longest; ++i) if (c[(size_t) i] >= 0.88 * best && c[(size_t) i] >= c[(size_t) i - 1] && c[(size_t) i] >= c[(size_t) i + 1]) { lag = exact (i); break; }
        if (lag > 0.0) for (int j = 2; j * lag < 0.7 * longest; ++j) { int i = (int) std::lround (j * lag); for (int g = 0; g < 2; ++g) { if (c[(size_t) i + 1] > c[(size_t) i]) ++i; else if (c[(size_t) i - 1] > c[(size_t) i]) --i; } if (c[(size_t) i] < 0.8 * best) break; lag = exact (i) / j; }
        all.push_back ({ power, lag > 0.0 ? 69.0 + 12.0 * std::log2 (rate / lag / 440.0) : -1.0 });
    }
    std::vector<double> notes; int loud = 0; for (const auto& h : all) if (h.power > 0.03 * top) { ++loud; if (h.note > 0.0) notes.push_back (h.note); } if (notes.empty() || 2 * (int) notes.size() < loud) return 60.0;
    std::sort (notes.begin(), notes.end()); const double middle = notes[notes.size() / 2]; int near = 0; for (const double v : notes) near += std::abs (v - middle) < 0.6 ? 1 : 0; return 2 * near > (int) notes.size() ? middle : 60.0;
}

// --- materials of our own, computed once for all blocks -----------------------------------
constexpr int kSounds = 14; constexpr double kOwnRate = 32000.0, kOwnSeconds = 4.0;
const char* const kSoundNames[kSounds] { "Glass Choir", "Slow Bows", "Reed Weather", "Bowl Field", "Rain on Tin", "Broken Speech", "Rusty Gears", "Wire Garden", "Night Radio", "Deep Engine", "Paper and Dust", "Sung Scale", "Bright Sweep", "Struck Row" };
struct Loom
{
    std::vector<float> x = std::vector<float> ((size_t) (kOwnRate * kOwnSeconds)); std::mt19937 q; explicit Loom (unsigned seed) : q (seed) {}
    double chance() { return (double) (q() >> 5) / 134217728.0; } double either() { return 2.0 * chance() - 1.0; }
    template <typename Hz, typename Amp> void tone (double from, double to, Hz hz, Amp amp)
    {
        const double phase = 2 * kPi * chance(); double re = std::cos (phase), im = std::sin (phase), a = amp (0.0); const int start = (int) (from * kOwnRate), stop = std::min ((int) x.size(), (int) (to * kOwnRate));
        for (int i = start; i < stop; i += 32) { const double t = (i - start) / kOwnRate, f = hz (t), w = 2 * kPi * f / kOwnRate, c = std::cos (w), s = std::sin (w), next = f < 14500.0 ? amp (t + 32 / kOwnRate) : 0.0, d = (next - a) / 32; const int n = std::min (32, stop - i); for (int k = 0; k < n; ++k) { x[(size_t) (i + k)] += (float) (a * im); const double z = re * c - im * s; im = re * s + im * c; re = z; a += d; } a = next; }
    }
    template <typename Amp> void hiss (double from, double to, double hz, double width, Amp amp) { dsp::Biquad a, b; a.bandpass (kOwnRate, hz, width); b.bandpass (kOwnRate, hz, width); const int start = (int) (from * kOwnRate), stop = std::min ((int) x.size(), (int) (to * kOwnRate)); for (int i = start; i < stop; ++i) x[(size_t) i] += (float) (amp ((i - start) / kOwnRate) * b.process (a.process (either()))); }
};
double hill (double f, double centre, double width) noexcept { const double d = (f - centre) / width; return 1.0 / (1.0 + d * d); }
double swell (double t, double in) noexcept { return t >= in ? 1.0 : 0.5 - 0.5 * std::cos (kPi * t / in); }
struct Library
{
    std::array<Material, kSounds> all;
    Library() { for (int i = 0; i < kSounds; ++i) { Loom m (100u + (unsigned) i); const double root = make (i, m); const int e = 320, n = (int) m.x.size(); for (int k = 0; k < e; ++k) { m.x[(size_t) k] *= (float) k / e; m.x[(size_t) (n - 1 - k)] *= (float) k / e; } all[(size_t) i].root = root; all[(size_t) i].set ({ m.x }, kOwnRate); } }
    static double wave (double t, double hz, double at) noexcept { return std::sin (2 * kPi * (hz * t + at)); }
    static double make (int which, Loom& m)
    {
        constexpr double T = kOwnSeconds; const int penta[] { 0, 3, 5, 7, 10, 12, 15, 17, 19, 22 };
        switch (which)
        {
            case 0:     // held voices whose mouth opens and closes
                for (int p = 0; p < 2; ++p) for (int k = 1; k * hertz (57) < 12000.0; ++k) { const double f = k * hertz (57), off = 1.0 + (p - 0.5) * 0.0012, ph = m.chance(); m.tone (0, T, [=] (double) { return f * off; }, [=] (double t) { const double o = 0.5 - 0.5 * std::cos (2 * kPi * t / T); return (0.04 + hill (f, 420 + 420 * o, 130) + 0.7 * hill (f, 1900 - 700 * o, 170) + 0.5 * hill (f, 3300 + 900 * o, 400) + 0.25 * hill (f, 7200, 1500)) / std::pow (k, 0.6) * (1.0 + 0.15 * wave (t, 0.7, ph)); }); }
                m.hiss (0, T, 4200, 0.8, [] (double t) { return 0.06 + 0.04 * wave (t, 0.5, 0.0); }); return 57;
            case 1:
                for (int p = 0; p < 4; ++p) for (int k = 1; k * hertz (50) < 9000.0; ++k) { const double f = k * hertz (50), off = 1.0 + (p - 1.5) * 0.0015, v = 4.6 + 0.4 * p, ph = m.chance(); m.tone (0, T, [=] (double t) { return f * off * (1.0 + 0.0014 * wave (t, v, ph)); }, [=] (double t) { const double bow = 0.6 + 0.4 * wave (t, 0.25, 0.1 * p); return (0.4 + hill (f, 520, 170) + 0.7 * hill (f, 1200, 350) + 0.7 * hill (f, 2900, 900)) / k * std::exp (-0.03 * k * (1.0 - bow)) * bow; }); }
                m.hiss (0, T, 3600, 0.7, [] (double t) { return 0.14 * (0.6 + 0.4 * wave (t, 0.25, 0.0)); }); return 50;
            case 2:
                for (int k = 1; k * hertz (52) < 9000.0; ++k) { const double f = k * hertz (52), ph = m.chance(); m.tone (0, T, [=] (double t) { return f * (1.0 + 0.002 * wave (t, 0.8, 0.0)); }, [=] (double t) { return (k % 2 == 1 ? 1.0 : 0.3) / std::pow (k, 0.9) * (0.6 + 0.4 * wave (t, 0.4 + 0.07 * k, ph)); }); }
                for (const double f : { 500.0, 1300.0, 3600.0 }) m.hiss (0, T, f, 1.2, [=] (double t) { return 0.35 * (0.5 + 0.5 * wave (t, 0.6, f * 0.001)); }); return 52;
            case 3:
                for (int b = 0; b < 7; ++b) { const double at = 0.5 * b + 0.05 * m.chance(), f0 = hertz (45 + penta[(b * 3) % 8]); const double r[] { 1.0, 2.83, 5.3, 8.4 }; for (int i = 0; i < 4; ++i) for (int s = 0; s < 2; ++s) { const double f = f0 * r[i] + (s == 0 ? -0.6 : 0.6), d = 1.8 / (1.0 + i); m.tone (at, T, [=] (double) { return f; }, [=] (double t) { return std::pow (0.5, i) * swell (t, 0.004) * std::exp (-t / d); }); } } return 57;
            case 4:
                for (int d = 0; d < 170; ++d) { const double at = (T - 0.1) * m.chance(), f = 700.0 * std::pow (12.0, m.chance()), v = 0.15 + std::pow (m.chance(), 3.0), len = 0.012 + 0.05 * m.chance(); m.tone (at, at + 0.4, [=] (double t) { return f * (1.0 + 0.15 * std::exp (-t / 0.004)); }, [=] (double t) { return v * swell (t, 0.0006) * std::exp (-t / len); }); }
                m.hiss (0, T, 5200, 0.6, [] (double t) { return 0.10 + 0.04 * wave (t, 0.6, 0.2); }); return 60;
            case 5:
            {
                double at = 0.05; const double v[5][3] { { 730, 1150, 2500 }, { 300, 2200, 2950 }, { 480, 860, 2450 }, { 330, 760, 2350 }, { 560, 1750, 2550 } };
                for (int s = 0; at < T - 0.3; ++s) { const double len = 0.13 + 0.14 * m.chance(), hz = 105.0 * std::exp2 (0.5 * m.chance()), slide = 0.10 * m.either(); const int a = (int) (4.99 * m.chance()), b = (int) (4.99 * m.chance()); if (m.chance() < 0.7) m.hiss (at, at + 0.07, 2500.0 + 5000.0 * m.chance(), 0.9, [] (double t) { return 1.4 * swell (t, 0.01) * std::exp (-t / 0.02); }); at += 0.045; for (int k = 1; k * hz < 6500.0; ++k) m.tone (at, at + len, [=] (double t) { return k * hz * (1.0 + slide * t / len); }, [=] (double t) { const double u = swell (t, 0.7 * len), f = k * hz; double y = 0.02; for (int i = 0; i < 3; ++i) y += (i == 0 ? 1.0 : 0.5) * hill (f, v[a][i] + (v[b][i] - v[a][i]) * u, 70.0 + 40.0 * i); return y * std::pow (k, -0.7) * swell (t, 0.015) * swell (std::max (0.0, len - t), 0.03); }); at += len + 0.05 * m.chance(); } return 47;
            }
            case 6:
                for (double at = 0.02, gap = 0.16; at < T - 0.15; at += gap) { gap = std::clamp (gap * (0.8 + 0.42 * m.chance()), 0.028, 0.22); const double f = 380.0 + 900.0 * m.chance(); for (const double r : { 1.0, 1.73, 2.9, 4.4 }) m.tone (at, at + 0.15, [=] (double) { return f * r; }, [=] (double t) { return 0.7 / r * swell (t, 0.0005) * std::exp (-t * r / 0.022); }); m.hiss (at, at + 0.05, 3300, 0.7, [] (double t) { return 2.0 * std::exp (-t / 0.004); }); }
                m.tone (0, T, [] (double t) { return 840.0 + 260.0 * wave (t, 0.9, 0.0) + 40.0 * wave (t, 7.0, 0.0); }, [] (double t) { return 0.12 * (0.5 + 0.5 * wave (t, 0.9, 0.25)); }); return 60;
            case 7:
                for (int b = 0; b < 26; ++b) { const double at = 0.145 * b + 0.03 * m.chance(), f0 = hertz (48 + penta[(int) (9.99 * m.chance())]), v = 0.4 + 0.6 * m.chance(); for (int k = 1; k <= 24 && k * f0 < 12000.0; ++k) m.tone (at, at + 1.2, [=] (double) { return k * f0 * std::sqrt (1.0 + 0.0002 * k * k); }, [=] (double t) { return v * std::abs (std::sin (0.6 * k)) / k * swell (t, 0.001) * std::exp (-t * (1.0 + 0.3 * k) / 0.6) * swell (std::max (0.0, 1.2 - t), 0.1); }); } return 48;
            case 8:
                for (int b = 0; b < 9; ++b) { const double at = 0.42 * b + 0.05 * m.chance(), f = 500.0 + 1800.0 * m.chance(), g = 400.0 + 2600.0 * m.chance(), len = 0.2 + 0.4 * m.chance(); m.tone (at, at + len, [=] (double t) { return f + (g - f) * t / len; }, [=] (double t) { return 0.7 * swell (t, 0.02) * swell (std::max (0.0, len - t), 0.03) * (b % 3 == 0 ? 0.5 + 0.5 * wave (t, 21.0, 0.0) : 1.0); }); }
                for (int b = 0; b < 40; ++b) m.hiss (0.095 * b, 0.095 * b + 0.09, 900.0 + 5000.0 * m.chance(), 1.6, [v = m.chance()] (double t) { return 0.8 * v * swell (t, 0.01) * swell (std::max (0.0, 0.09 - t), 0.01); }); m.hiss (0, T, 1500, 0.4, [] (double) { return 0.10; }); return 60;
            case 9:
                for (int k = 1; k <= 60; ++k) { const double f = k * hertz (33), ph = m.chance(), sp = 0.3 + 1.7 * m.chance(); m.tone (0, T, [=] (double) { return f; }, [=] (double t) { return (1.0 / k + 0.25 * hill (k, 9.0 + 6.0 * wave (t, 0.25, 0.0), 2.0)) * (0.7 + 0.3 * wave (t, sp, ph)) * (0.75 + 0.25 * wave (t, 6.9, 0.0)); }); }
                m.hiss (0, T, 180, 0.8, [] (double t) { return 0.8 + 0.3 * wave (t, 6.9, 0.0); }); return 33;
            case 10:
                for (int d = 0; d < 420; ++d) { const double at = (T - 0.03) * m.chance(), v = std::pow (m.chance(), 2.5); m.hiss (at, at + 0.02, 1200.0 + 9000.0 * m.chance(), 0.8, [=] (double t) { return 4.0 * v * swell (t, 0.0004) * std::exp (-t / 0.0022); }); } m.hiss (0, T, 2600, 0.5, [] (double t) { return 0.12 * (0.5 + 0.5 * wave (t, 1.25, 0.0)); }); return 60;
            case 11:
            {
                const int steps[] { 0, 2, 4, 5, 7, 9, 11, 12 }; for (int s = 0; s < 8; ++s) { const double f0 = hertz (57 + steps[s]), at = 0.5 * s; for (int k = 1; k * f0 < 8000.0; ++k) { const double f = k * f0; m.tone (at, at + 0.5, [=] (double t) { return f * (1.0 - 0.02 * std::exp (-t / 0.03) + 0.004 * swell (t, 0.3) * wave (t, 5.3, 0.0)); }, [=] (double t) { return (0.03 + hill (f, 640, 120) + 0.6 * hill (f, 1250, 150) + 0.4 * hill (f, 2850, 260)) / std::pow (k, 0.7) * swell (t, 0.05) * swell (std::max (0.0, 0.5 - t), 0.06); }); } m.hiss (at, at + 0.5, 3000, 1.0, [] (double t) { return 0.05 + 0.2 * std::exp (-t / 0.04); }); } return 57;
            }
            case 12:
                for (int k = 1; k * hertz (45) < 13000.0; ++k) { const double f = k * hertz (45); m.tone (0, T, [=] (double) { return f; }, [=] (double t) { const double peak = 250.0 * std::exp2 (5.2 * (0.5 - 0.5 * std::cos (2 * kPi * t / T))); return (0.15 / k + hill (std::log2 (f), std::log2 (peak), 0.16)) / std::sqrt (k); }); } return 45;
            default:
                for (int s = 0; s < 16; ++s) { const double at = 0.25 * s, f0 = hertz (60 + penta[(s * 7) % 10]); const double r[] { 1.0, 3.98, 9.3 }; for (int i = 0; i < 3; ++i) m.tone (at, at + 0.8, [=] (double) { return f0 * r[i]; }, [=] (double t) { return std::pow (0.35, i) * swell (t, 0.0008) * std::exp (-t * (1.0 + 1.6 * i) / 0.2) * swell (std::max (0.0, 0.8 - t), 0.1); }); m.hiss (at, at + 0.05, 1700, 0.9, [] (double t) { return 1.2 * std::exp (-t / 0.005); }); } return 60;
        }
    }
};
const Library& makeAll() { static const Kernel k; kernelMade = &k; halvingMade = &makeHalving(); static const Library l; return l; }

// --- the instrument -----------------------------------------------------------------------
constexpr int kVoices = 6, kSlots = 9, kGrains = 48, kPoints = 1024, kSizes = 4;
enum Param { sound, engine, source, position, scan, freeze, grainSize, density, clock, spray, pitchBy, pitchSpray, pitchSteps, backwards, panSpray, sides, tilt, curve, blur, shift, spectralTilt, fftSize, lowPass, highPass, rootKey, attack, decay, sustainLevel, releaseTime, hardLevel, wheelTo, level, numParams };
enum Clock { steady, irregular, keyPitch };
enum Wheel { toPosition, toSpray, toSize, toBlur, toFilter };

struct Grain
{
    int voice = -1; const Material* from = nullptr;     // null: what came in
    double at = 0.0, step = 1.0, age = 0.0, life = 1.0; Place place; float gl = 0.0f, gr = 0.0f, fade = 1.0f, fadeStep = 0.0f; int wait = 0; unsigned long long born = 0;
};
struct Voice
{
    enum Stage : unsigned char { idle, attacking, held, releasing };
    Stage stage = idle; bool down = false, pedal = false, leaves = false; int key = 60; float hard = 0.0f; unsigned long long born = 0; double env = 0.0, dying = 1.0; float amp = 0.0f, ampTo = 0.0f;
    double moved = 0.0, due = 0.0, mix = 0.0; int grains = 0; std::minstd_rand q { 1 };       // moved: seconds the scan has come along
    double gl = 0.5, glTo = 0.5, gh = 0.01, ghTo = 0.01, low[2][2] {}, high[2][2] {};
    // spectral
    int order = -1, frames = 0; long long time = 0; bool runs = false, ready = false; double turnRe = 1.0, turnIm = 0.0;
    std::array<std::vector<float>, 4> out; std::vector<float> re, im, size, wayRe, wayIm;     // left and right with their quadratures; phases, levels and turning of the partials so far
    double chance() noexcept { return (double) q() / 2147483647.0; } double either() noexcept { return 2.0 * chance() - 1.0; }
};

class CloudKeys final : public Instrument
{
public:
    static std::vector<ParamSpec> controls()
    {
        std::vector<std::string> keys { "Found" }; const char* const names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; for (int n = 24; n <= 108; ++n) keys.push_back (names[n % 12] + std::to_string (n / 12 - 1));
        return {
            { "sound",       "Sound",         Unit::choice,       0.0f, (float) (kSounds - 1), 0.0f, 1.0f, std::vector<std::string> (kSoundNames, kSoundNames + kSounds) },
            { "engine",      "Engine",        Unit::choice,       0.0f, 1.0f, 0.0f, 1.0f, { "Grains", "Spectral" } },
            { "source",      "Source",        Unit::choice,       0.0f, 1.0f, 0.0f, 1.0f, { "Sound or File", "Live Input" } },
            { "position",    "Position",      Unit::percent,      0.0f, 100.0f, 20.0f },
            { "scan",        "Scan",          Unit::percent,      -200.0f, 200.0f, 12.0f },
            { "freeze",      "Freeze",        Unit::onOff,        0.0f, 1.0f, 0.0f },
            { "size",        "Size",          Unit::milliseconds, 5.0f, 5000.0f, 220.0f, 0.3f },
            { "density",     "Density",       Unit::hertz,        0.2f, 1000.0f, 24.0f, 0.3f },
            { "clock",       "Grain Clock",   Unit::choice,       0.0f, 2.0f, 0.0f, 1.0f, { "Steady", "Irregular", "Key Pitch" } },
            { "spray",       "Spray",         Unit::milliseconds, 0.0f, 2000.0f, 40.0f, 0.35f },
            { "pitch",       "Pitch",         Unit::semitones,    -24.0f, 24.0f, 0.0f },
            { "pitchspray",  "Pitch Spray",   Unit::semitones,    0.0f, 24.0f, 0.0f, 0.4f },
            { "pitchsteps",  "Pitch Steps",   Unit::choice,       0.0f, 3.0f, 0.0f, 1.0f, { "Free", "Semitones", "Fifths, Octaves", "Octaves" } },
            { "direction",   "Backwards",     Unit::percent,      0.0f, 100.0f, 0.0f },
            { "panspray",    "Pan Spray",     Unit::percent,      0.0f, 100.0f, 50.0f },
            { "sides",       "Sides",         Unit::percent,      0.0f, 100.0f, 100.0f },
            { "tilt",        "Tilt",          Unit::percent,      -100.0f, 100.0f, 0.0f },
            { "curve",       "Curve",         Unit::percent,      -100.0f, 100.0f, 0.0f },
            { "blur",        "Blur",          Unit::percent,      0.0f, 100.0f, 0.0f },
            { "shift",       "Spectral Shift", Unit::hertz,       -1000.0f, 1000.0f, 0.0f },
            { "spectraltilt", "Spectral Tilt", Unit::decibel,     -12.0f, 12.0f, 0.0f },
            { "fft",         "FFT Size",      Unit::choice,       0.0f, 3.0f, 2.0f, 1.0f, { "1024", "2048", "4096", "8192" } },
            { "lowpass",     "Low Pass",      Unit::hertz,        60.0f, 20000.0f, 14000.0f, 0.3f },
            { "highpass",    "High Pass",     Unit::hertz,        10.0f, 5000.0f, 20.0f, 0.3f },
            { "root",        "Root Key",      Unit::choice,       0.0f, (float) (keys.size() - 1), 0.0f, 1.0f, keys },
            { "attack",      "Attack",        Unit::milliseconds, 1.0f, 10000.0f, 30.0f, 0.3f },
            { "decay",       "Decay",         Unit::seconds,      0.03f, 20.0f, 4.0f, 0.4f },
            { "sustain",     "Sustain",       Unit::percent,      0.0f, 100.0f, 100.0f },
            { "release",     "Release",       Unit::milliseconds, 5.0f, 10000.0f, 700.0f, 0.3f },
            { "keylevel",    "Key to Level",  Unit::percent,      0.0f, 100.0f, 60.0f },
            { "wheel",       "Wheel to",      Unit::choice,       0.0f, 4.0f, 0.0f, 1.0f, { "Position", "Spray", "Size", "Blur", "Filter" } },
            { "level",       "Level",         Unit::decibel,      -40.0f, 6.0f, 0.0f },
        };
    }
    const Library& library_ = makeAll();
    CloudKeys() { const auto c = controls(); for (int i = 0; i < numParams; ++i) { low_[(size_t) i] = c[(size_t) i].min; high_[(size_t) i] = c[(size_t) i].max; p_[(size_t) i] = c[(size_t) i].def; } now_ = p_; }

    void prepare (double rate, int) override
    {
        fs_ = rate; int first = 1024; while (first < 0.0146 * rate) first *= 2; biggest_ = first << (kSizes - 1);        // the same times at every rate
        for (int k = 0; k < kSizes; ++k) { const int n = first << k; fourier_[(size_t) k].prepare (n); auto& w = hann_[(size_t) k]; w.resize ((size_t) n); for (int i = 0; i < n; ++i) w[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / n)); }
        const auto most = (size_t) biggest_; for (auto& v : voices_) { for (auto& o : v.out) o.assign (2 * most, 0.0f); v.re.assign (most / 2 + 1, 0.0f); v.im = v.size = v.wayRe = v.wayIm = v.re; }
        for (auto* b : { &zr_, &zi_ }) b->assign (most, 0.0f); piece_.assign (most + most / 4, 0.0f); for (auto* b : { &br_, &bi_, &mag_, &ar_, &ai_ }) b->assign (most / 2 + 1, 0.0f);
        
        octaves_.resize (most / 2 + 1); for (size_t i = 1; i < octaves_.size(); ++i) octaves_[i] = (float) std::log2 ((double) i); octaves_[0] = 0.0f;
        ears_.prepare (rate); shaped_[0] = -1000.0f; reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        for (auto& v : voices_) stop (v); for (auto& g : grains_) g.voice = -1; ears_.clear(); clock_ = 0; count_ = 0; pedal_ = false; bend_ = bendTo_ = wheel_ = breath_ = press_ = mod_ = pressNow_ = 0.0; keyPress_.fill (0.0f); now_ = p_; shape(); takeOver();
    }
    void setParameter (int i, float v) noexcept override { if (i >= 0 && i < numParams && std::isfinite (v)) p_[(size_t) i] = std::clamp (v, low_[(size_t) i], high_[(size_t) i]); }
    double tailSeconds() const noexcept override { return 0.004 * p_[releaseTime]; }

    bool loadResource (const std::string& path, std::string& error) override
    {
        try
        {
            auto next = std::make_unique<File>();
            if (! path.empty())
            {
                const std::string name = file::fileName (path) + ": "; file::Recording r; std::string why;
                if (! file::readWav (file::toPath (path), kLongest, r, why)) { error = name + why; return false; }
                if (r.shortened) { error = name + "the recording is longer than 30 seconds. Cut it first."; return false; }
                if (r.channels.size() > 2) { error = name + "the file has " + std::to_string (r.channels.size()) + " channels. Only mono and stereo recordings can be used."; return false; }
                if (r.length() < 256) { error = name + "the recording is too short for grains."; return false; }
                float peak = 0.0f; for (const auto& c : r.channels) for (const float x : c) peak = std::max (peak, std::abs (x));
                if (peak < 1.0e-5f) { error = name + "the file contains only silence."; return false; }
                next->material.set (std::move (r.channels), r.sampleRate); next->material.root = findRoot (next->material); next->there = true;
            }
            swap_.reclaim(); swap_.publish (std::move (next)); return true;
        }
        catch (const std::bad_alloc&)   { error = "There is not enough memory for this file."; }
        catch (const std::exception& e) { error = std::string ("The file could not be loaded: ") + e.what(); }
        return false;
    }
    void collectGarbage() override { swap_.reclaim(); }

    int numReadouts() const noexcept override { return 3; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Grains" : i == 1 ? "Position" : "Root key"; }
    float readout (int i) const noexcept override { return i >= 0 && i < 3 ? shown_[(size_t) i].load (std::memory_order_relaxed) : 0.0f; }

protected:
    struct File { Material material; bool there = false; };
    void begin (const Block&) noexcept override { if (swap_.waiting() || leaving_ != nullptr) takeOver(); }
    KeyTouch perKey_;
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
            case K::sustain:     pedal_ = e.value >= 0.5f; if (! pedal_) for (auto& v : voices_) if (v.pedal) { v.pedal = false; if (! v.down && v.stage != Voice::idle) v.stage = Voice::releasing; } break;
            case K::allOff:      pedal_ = false; for (auto& v : voices_) { v.down = v.pedal = false; if (v.stage != Voice::idle) v.leaves = true; } break;
            default: break;
        }
    }
    void render (float* left, float* right, int n) noexcept override
    {
        const file::FlushTiny flush;
        for (int done = 0; done < n;)
        {
            const int part = std::min (n - done, kTick - (int) (clock_ % kTick)); ears_.hear (left + done, right + done, part, p_[freeze] >= 0.5f);      // before anything is added
            if (clock_ % kTick == 0) control();
            for (auto& v : voices_) if (v.stage != Voice::idle) voice (v, left + done, right + done, part);
            clock_ += (unsigned long long) part; done += part;
        }
    }

private:
    int chosen (Param i) const noexcept { return (int) std::lround (p_[i]); }
    bool live() const noexcept { return chosen (source) == 1; }
    const Material& current() const noexcept { return file_ != nullptr && file_->there ? file_->material : library_.all[(size_t) std::clamp (chosen (sound), 0, kSounds - 1)]; }
    double root() const noexcept { return chosen (rootKey) > 0 ? 23.0 + chosen (rootKey) : live() ? 60.0 : current().root; }

    void takeOver() noexcept
    {
        if (leaving_ != nullptr) { for (const auto& g : grains_) if (g.voice >= 0 && g.from == &leaving_->material) return; if (! swap_.canRetire()) return; swap_.retire (leaving_.release()); }
        if (! swap_.waiting()) return;
        if (File* next = swap_.take()) { leaving_ = std::move (file_); file_.reset (next); if (leaving_ != nullptr) for (auto& g : grains_) if (g.voice >= 0 && g.from == &leaving_->material) let (g, 0.005); }
    }
    void let (Grain& g, double seconds) const noexcept { const auto s = (float) (1.0 / std::max (1.0, seconds * fs_)); g.fadeStep = std::max (g.fadeStep, s); }

    // --- keys ---
    void stop (Voice& v) noexcept { v.stage = Voice::idle; v.leaves = v.down = v.pedal = false; v.runs = v.ready = false; v.mix = 0.0; const auto me = (int) (&v - voices_.data()); for (auto& g : grains_) if (g.voice == me) g.voice = -1; v.grains = 0; }
    void press (int note, float hard) noexcept
    {
        if (std::all_of (voices_.begin(), voices_.end(), [] (const Voice& v) { return v.stage == Voice::idle; })) { now_ = p_; bend_ = bendTo_; shape(); }        // nothing sounds: nothing has to glide
        int busy = 0; for (const auto& v : voices_) busy += v.stage != Voice::idle && ! v.leaves ? 1 : 0;
        while (busy >= kVoices)
        {
            Voice* worst = nullptr; for (auto& v : voices_) { if (v.stage == Voice::idle || v.leaves) continue; if (worst == nullptr) { worst = &v; continue; } const bool a = v.stage == Voice::releasing, b = worst->stage == Voice::releasing; if (a != b ? a : a ? v.env * v.amp < worst->env * worst->amp : v.born < worst->born) worst = &v; }
            worst->leaves = true; --busy;
        }
        Voice* v = nullptr; for (auto& c : voices_) if (c.stage == Voice::idle) { v = &c; break; }
        if (v == nullptr) for (auto& c : voices_) if (c.leaves && (v == nullptr || c.dying < v->dying)) v = &c;
        if (v == nullptr) return;
        stop (*v); v->stage = Voice::attacking; v->down = true; v->key = note; v->hard = hard; v->born = ++count_; v->env = 0.0; v->dying = 1.0; v->moved = v->due = 0.0; v->mix = chosen (engine); v->q.seed ((unsigned) (count_ * 7919u + 1u)); for (auto* s : { &v->low, &v->high }) for (auto& c : *s) c[0] = c[1] = 0.0;
        steer (*v); v->amp = v->ampTo; v->gl = v->glTo; v->gh = v->ghTo;
    }
    void lift (int note) noexcept { for (auto& v : voices_) if (v.stage != Voice::idle && v.down && v.key == note) { v.down = false; if (pedal_) v.pedal = true; else v.stage = Voice::releasing; } }

    // --- controls ---
    double pushed (Wheel w) const noexcept { return chosen (wheelTo) == w ? mod_ : 0.0; }
    void control() noexcept
    {
        const double quick = 1.0 - std::exp (-kTick / (0.005 * fs_)); for (int i = 0; i < numParams; ++i) now_[(size_t) i] += (float) quick * (p_[(size_t) i] - now_[(size_t) i]);
        bend_ += quick * (bendTo_ - bend_); mod_ += quick * (std::max (wheel_, breath_) - mod_); pressNow_ += quick * (press_ - pressNow_); if ((clock_ & 63) == 0) shape();
        perKey_.glide (quick);
        busy_ = 0; for (const auto& v : voices_) busy_ += v.stage != Voice::idle && ! v.leaves ? 1 : 0; budget_ = std::min (32, kGrains / std::max (1, busy_));
        // When the memory of what came in is shut, grains that would run past its end have to go.
        const bool shut = p_[freeze] >= 0.5f; if (shut && ! shut_) for (auto& g : grains_) if (g.voice >= 0 && g.from == nullptr && g.step > 0.0 && g.at + g.step * (g.life - g.age) > (double) ears_.head - 64.0) let (g, std::min (0.005, std::max (0.0, ((double) ears_.head - g.at - 64.0) / g.step / fs_))); shut_ = shut;
        int grains = 0; double place = 0.0; unsigned long long newest = 0; const double seconds = kTick / fs_;
        for (auto& v : voices_)
        {
            if (v.stage == Voice::idle) continue;
            steer (v); if (! shut) v.moved += seconds * 0.01 * now_[scan]; grains += v.grains; if (v.born > newest) { newest = v.born; place = whereIs (v); }
            if (v.grains > budget_ && ! v.leaves) { const auto me = (int) (&v - voices_.data()); Grain* old = nullptr; int staying = 0; for (auto& g : grains_) if (g.voice == me && g.fadeStep == 0.0f) { ++staying; if (old == nullptr || g.born < old->born) old = &g; } if (staying > budget_ && old != nullptr) let (*old, 0.005); }
        }
        spectra(); shown_[0].store ((float) grains, std::memory_order_relaxed); shown_[1].store ((float) (100.0 * place), std::memory_order_relaxed); shown_[2].store ((float) root(), std::memory_order_relaxed);
    }
    // 0 .. 1 of the recording; of what came in 0 is now and 1 is eight seconds ago.
    double whereIs (const Voice& v) const noexcept { const double all = live() ? kLive : current().length / current().rate, p = 0.01 * now_[position] + pushed (toPosition) + (live() ? -v.moved : v.moved) / all; return p == 1.0 ? 1.0 : p - std::floor (p); }
    void steer (Voice& v) noexcept
    {
        const double open = 4.0 * pushed (toFilter) + 2.0 * std::max (pressNow_, (double) keyPress_[v.key & 127]);
        v.glTo = std::tan (kPi * std::clamp (now_[lowPass] * std::exp2 (open + 3.0 * perKey_.bright (v.key)), 20.0, 0.46 * fs_) / fs_); v.ghTo = std::tan (kPi * std::clamp ((double) now_[highPass], 5.0, 0.4 * fs_) / fs_);
        v.ampTo = (float) ((1.0 + 0.01 * now_[hardLevel] * (std::pow (v.hard, 1.4) - 1.0)) * dsp::dbToGain (now_[level]));
    }
    // The window of the grains: how much of it is slope, how it leans, and how the slopes bend.
    void shape() noexcept
    {
        const float s = now_[sides], t = now_[tilt], c = now_[curve]; if (std::abs (s - shaped_[0]) < 0.02f && std::abs (t - shaped_[1]) < 0.02f && std::abs (c - shaped_[2]) < 0.02f) return; shaped_ = { s, t, c };
        const double slopes = std::max (0.004, 0.01 * s), up = std::clamp (slopes * 0.5 * (1.0 + 0.01 * t), 0.002, 0.998), down = std::clamp (slopes - up, 0.002, 1.0 - up), bend = std::exp2 (0.02 * c); double sum = 0.0;
        for (int i = 0; i <= kPoints; ++i) { const double x = (double) i / kPoints, r = std::min ({ 1.0, x / up, (1.0 - x) / down }), y = r >= 1.0 ? 1.0 : r <= 0.0 ? 0.0 : std::pow (0.5 - 0.5 * std::cos (kPi * r), bend); window_[(size_t) i] = (float) y; sum += y * y; } window_[kPoints + 1] = 0.0f; power_ = std::max (0.05, sum / (kPoints + 1));
    }

    // --- grains ---
    double turned (Voice& v) noexcept           // what one grain is off by, semitones
    {
        const double s = now_[pitchSpray] * v.either(); if (now_[pitchSpray] < 0.005f) return 0.0;
        switch (chosen (pitchSteps)) { case 1: return std::round (s); case 2: { const double o = 12.0 * std::floor (s / 12.0), r = s - o; return o + (r < 3.5 ? 0.0 : r < 9.5 ? 7.0 : 12.0); } case 3: return 12.0 * std::round (s / 12.0); default: return s; }
    }
    double interval (const Voice& v, double life) const noexcept { return chosen (clock) == keyPitch ? fs_ / std::clamp (hertz (v.key + bend_ + perKey_.bend (v.key)), 4.0, 0.25 * fs_) : std::max (fs_ / std::max (0.1, (double) now_[density]), life / budget_); }
    double lifeOf (const Voice& v) const noexcept { const double wanted = std::max (0.004, 0.001 * now_[grainSize] * std::exp2 (-4.0 * pushed (toSize))) * fs_; return chosen (clock) == keyPitch ? std::min (wanted, budget_ * interval (v, 0.0)) : wanted; }
    // True when there was room for one.
    bool spawn (Voice& v, double late, int wait) noexcept
    {
        Grain* g = nullptr; for (auto& c : grains_) if (c.voice < 0) { g = &c; break; } if (g == nullptr) return false;
        const bool ear = live(); const Material& m = current(); const bool keyed = chosen (clock) == keyPitch; double life = lifeOf (v); const double every = interval (v, life);
        const double step = std::exp2 (((keyed ? 0.0 : v.key - root() + bend_ + perKey_.bend (v.key)) + now_[pitchBy] + turned (v)) / 12.0) * (ear ? 1.0 : m.rate / fs_), ratio = std::clamp (step, 1.0e-3, 200.0); const bool back = 100.0 * v.chance() < p_[backwards]; const double off = 0.001 * (now_[spray] + 1500.0 * pushed (toSpray)) * v.either();
        *g = Grain {}; g->born = ++count_; g->wait = wait; g->voice = (int) (&v - voices_.data()); g->step = back ? -ratio : ratio;
        if (ear)
        {
            g->from = nullptr; g->place = placeFor (ratio, kLiveLevels); const double room = std::min ((double) ears_.size() - 4096.0, kLive * fs_), span = std::min (life * ratio, 0.9 * room); life = span / ratio; const bool still = shut_ || ! ears_.running();
            const double least = kMargin + (back ? 0.0 : still ? span : std::max (0.0, span - life)), most = room - (back ? span + (still ? 0.0 : life) : still ? 0.0 : std::max (0.0, life - span)); const double way = std::max (1.0, most - least), past = std::max (0.0, whereIs (v) * room + off * fs_ - least); g->at = (double) ears_.head - least - (past - way * std::floor (past / way));
        }
        else
        {
            g->from = &m; g->place = placeFor (ratio, kLevels); const double span = std::min (life * ratio, (double) m.length); life = span / ratio; const double way = m.length - span; double at = whereIs (v) * m.length + off * m.rate; if (way > 1.0) { at = at < 0.0 ? -at : at; at -= way * std::floor (at / way); } else at = 0.0; g->at = back ? at + span : at;
        }
        g->life = std::max (8.0, life); g->age = late; g->at += late * g->step;
        const double over = std::max (1.0, life / every), seat = 0.25 * kPi * (1.0 + 0.01 * now_[panSpray] * v.either()), gain = 1.41421356 * (ear ? 1.0 : m.loud) / std::pow (over * power_, keyed ? 0.7 : 0.5); g->gl = (float) (gain * std::cos (seat)); g->gr = (float) (gain * std::sin (seat)); ++v.grains; return true;
    }
    void cloud (Voice& v, float* l, float* r, int n) noexcept
    {
        if (chosen (engine) == 0 && ! v.leaves)
        {
            while (v.due <= n - 1) { const double first = std::ceil (std::max (0.0, v.due)); if (! spawn (v, first - v.due, (int) first)) { v.due = first + 0.001 * fs_; continue; } const double every = interval (v, lifeOf (v)); v.due += chosen (clock) == irregular ? 1.0 + every * 2.0 * v.chance() : every; }
            v.due -= n;
        }
        else v.due = 0.0;
        const auto me = (int) (&v - voices_.data()); if (v.grains > 0) for (auto& g : grains_) if (g.voice == me) play (v, g, l, r, n);
    }
    void play (Voice& v, Grain& g, float* l, float* r, int n) noexcept
    {
        const double inverse = kPoints / g.life, edge = 1.0 / (0.0005 * fs_); int i = g.wait; g.wait = 0;
        for (; i < n; ++i)
        {
            const double left = g.life - g.age; if (left <= 0.0 || g.fade <= 0.0f) { g.voice = -1; --v.grains; return; }
            const double p = g.age * inverse; const int k = (int) p; const float w = (window_[(size_t) k] + (float) (p - k) * (window_[(size_t) k + 1] - window_[(size_t) k])) * (float) std::min ({ 1.0, g.age * edge, left * edge }) * g.fade;
            float x[2]; if (g.from != nullptr) g.from->read (g.at, g.place, x); else ears_.read (g.at, g.place, x);
            l[i] += w * g.gl * x[0]; r[i] += w * g.gr * x[1]; g.at += g.step; g.age += 1.0; g.fade -= g.fadeStep;
        }
    }

    // --- spectra ---
    // At most one is made every 16 samples (32 at size 4096, 64 at 8192), the most urgent one, so that a chord does not come down on one block.
    void spectra() noexcept
    {
        const bool on = chosen (engine) == 1; const int wanted = std::clamp (chosen (fftSize), 0, kSizes - 1); const int apart = wanted < 2 ? 1 : wanted == 2 ? 2 : 4; if ((clock_ / kTick) % (unsigned) apart != 0) return; Voice* next = nullptr; long long least = 64 + kTick * apart * (kVoices + 1);
        for (auto& v : voices_)
        {
            if (v.stage == Voice::idle) continue;
            if (v.runs && v.mix <= 0.0 && (! on || v.order != wanted)) v.runs = false;
            if (on && ! v.runs && ! v.leaves) { v.runs = true; v.ready = false; v.order = wanted; v.frames = 0; v.time = 0; v.turnRe = 1.0; v.turnIm = 0.0; for (auto& o : v.out) std::fill (o.begin(), o.end(), 0.0f); }
            if (! v.runs) continue;
            const int n = fourier_[(size_t) v.order].size(); const long long slack = v.ready ? (long long) (v.frames - 1) * (n / 4) - n / 2 - v.time : 0; if (slack < least) { least = slack; next = &v; }
        }
        if (next != nullptr) { frame (*next); if (! next->ready && next->frames == 3) { next->ready = true; next->time = 0; } }
    }
    void frame (Voice& v) noexcept
    {
        auto& f = fourier_[(size_t) v.order]; const float* w = hann_[(size_t) v.order].data(); const int n = f.size(), hop = n / 4, half = n / 2; const long long centre = (long long) (v.frames - 1) * hop; const bool first = v.frames++ == 0;
        // Read at the pitch of the key: the second of two pieces, one step apart, has the place at its middle.
        const bool ear = live(); const Material& m = current(); const double turn = std::exp2 ((v.key - root() + bend_ + perKey_.bend (v.key) + now_[pitchBy]) / 12.0), step = std::clamp (turn * (ear ? 1.0 : m.rate / fs_), 1.0e-3, 200.0), lead = shut_ ? 0.0 : 0.01 * now_[scan] * (double) (centre - v.time) / fs_; const Place place = placeFor (step, ear ? kLiveLevels : kLevels);
        double at;
        if (ear) { const double room = std::min ((double) ears_.size() - 4096.0, kLive * fs_), least = kMargin + half * step, most = std::max (least, room - (half + hop) * step); at = (double) ears_.head - std::clamp (whereIs (v) * room - lead * fs_, least, most); }
        else { const double low = (half + hop) * step, high = m.length - half * step; at = whereIs (v) * m.length + lead * m.rate; at = high > low ? std::clamp (at, low, high) : 0.5 * m.length; }
        const float loud = 0.5f * (ear ? 1.0f : m.loud); double x = at - (half + hop) * step; for (int i = 0; i < n + hop; ++i, x += step) { float s[2]; if (ear) ears_.read (x, place, s); else m.read (x, place, s); piece_[(size_t) i] = loud * (s[0] + s[1]); }
        float* zr = zr_.data(); float* zi = zi_.data(); for (int i = 0; i < n; ++i) { zr[i] = w[i] * piece_[(size_t) i]; zi[i] = w[i] * piece_[(size_t) (i + hop)]; } f.forward (zr, zi);
        float* ar = ar_.data(); float* ai = ai_.data(); float* br = br_.data(); float* bi = bi_.data(); float* mag = mag_.data(); float* size = v.size.data(); float* yr = v.re.data(); float* yi = v.im.data();
        ar[0] = zr[0]; br[0] = zi[0]; ai[0] = bi[0] = 0.0f; for (int k = 1; k <= half; ++k) { const int j = n - k; ar[k] = 0.5f * (zr[k] + zr[j]); ai[k] = 0.5f * (zi[k] - zi[j]); br[k] = 0.5f * (zi[k] + zi[j]); bi[k] = 0.5f * (zr[j] - zr[k]); } for (int k = 0; k <= half; ++k) mag[k] = std::sqrt (br[k] * br[k] + bi[k] * bi[k]);
        const double smear = std::min (1.0, 0.01 * now_[blur] + pushed (toBlur)), slow = 5.0 * smear * smear; const auto keep = (float) (first || slow < 1.0e-4 ? 1.0 : 1.0 - std::exp (-hop / (slow * fs_))); float* wr = v.wayRe.data(); float* wi = v.wayIm.data(); for (int k = 0; k <= half; ++k) { size[k] += keep * (mag[k] - size[k]); wr[k] += keep * (br[k] * ar[k] + bi[k] * ai[k] - wr[k]); wi[k] += keep * (bi[k] * ar[k] - br[k] * ai[k] - wi[k]); }
        const double loose = 0.9 * kPi * smear * smear, aside = 0.5 * kPi * 0.01 * now_[panSpray]; const bool wide = now_[panSpray] > 0.5f; constexpr float tiny = 1.0e-12f;
        // From peak to peak. What lies around a peak turns with it.
        const auto peakFrom = [&] (int k) { for (; k < half - 1; ++k) if (size[k] > size[k - 1] && size[k] >= size[k + 1] && size[k] > size[k - 2] && size[k] >= size[k + 2]) return k; return half; };
        int from = 0, peak = peakFrom (2); if (peak >= half) peak = 2;
        while (from <= half)
        {
            const int then = peakFrom (peak + 1); int to = half; if (then < half) { to = peak + 1; for (int k = peak + 1; k < then; ++k) if (size[k] < size[to]) to = k; }
            float re = 1.0f, im = 0.0f; const bool there = first || mag[peak] > 0.3f * size[peak];     // otherwise only the memory of it sounds, and turns as it did
            if (! first)
            {
                const float dr = wr[peak], di = wi[peak]; float ur = dr, ui = di; if (there) { const float tr = yr[peak] * dr - yi[peak] * di, ti = yr[peak] * di + yi[peak] * dr; ur = tr * br[peak] + ti * bi[peak]; ui = ti * br[peak] - tr * bi[peak]; } const float l = std::sqrt (ur * ur + ui * ui);
                if (l > 1.0e-30f) { re = ur / l; im = ui / l; }
                if (loose > 1.0e-4) { const double a = loose * v.either(); const auto c = (float) std::cos (a), s = (float) std::sin (a); const float z = re * c - im * s; im = re * s + im * c; re = z; }
            }
            const double a = wide ? aside * std::sin (0.3 * peak + 2.0 * std::sin (0.05 * peak)) : 0.0; const auto c = (float) std::cos (a), s = (float) std::sin (a);
            for (int k = from; k <= to; ++k) { const float pr = there ? br[k] : yr[k], pi = there ? bi[k] : yi[k], g = size[k] / ((there ? mag[k] : std::sqrt (pr * pr + pi * pi)) + tiny); yr[k] = g * (re * pr - im * pi); yi[k] = g * (re * pi + im * pr); ar[k] = c; ai[k] = s; }
            from = to + 1; peak = then < half ? then : half - 1; if (then >= half) break;
        }
        // Tilt around 500 Hz, and nothing that the shift would throw over either end.
        const double bin = fs_ / n, lift = now_[spectralTilt] / 6.0206; const auto mid = (float) std::log2 (500.0 / bin); for (int k = 0; k <= half; ++k) { const double hz = k * bin + now_[shift]; mag[k] = k > 0 && k < half && hz > 15.0 && hz < 0.47 * fs_ ? (float) (4.0 / 3.0 / n) : 0.0f; }
        if (std::abs (lift) > 1.0e-3) for (int k = 1; k < half; ++k) mag[k] *= std::min (30.0f, std::exp2 ((float) lift * (octaves_[(size_t) k] - mid)));
        const int mask = (int) v.out[0].size() - 1;
        for (int side = 0; side < (wide ? 2 : 1); ++side)
        {
            for (int k = 0; k <= half; ++k) { const float g = mag[k]; zr[k] = g * (side == 0 ? yr[k] : yr[k] * ar[k] - yi[k] * ai[k]); zi[k] = g * (side == 0 ? yi[k] : yi[k] * ar[k] + yr[k] * ai[k]); } std::fill (zr + half + 1, zr + n, 0.0f); std::fill (zi + half + 1, zi + n, 0.0f); f.forward (zi, zr);
            for (int to = side; to < (wide ? side + 1 : 2); ++to) { float* p = v.out[(size_t) (2 * to)].data(); float* q = v.out[(size_t) (2 * to + 1)].data(); for (int i = (int) std::max (0LL, half - centre); i < n; ++i) { const auto t = (size_t) ((centre - half + i) & mask); p[t] += w[i] * zr[i]; q[t] += w[i] * zi[i]; } }
        }
    }

    void voice (Voice& v, float* left, float* right, int n) noexcept
    {
        if (v.mix >= 1.0 && ! v.ready && chosen (engine) == 1 && v.env == 0.0 && ! v.leaves) return;       // its first spectra are on their way
        std::array<float, kTick> l {}, r {}; cloud (v, l.data(), r.data(), n);
        const bool on = chosen (engine) == 1 && v.runs && v.ready && v.order == std::clamp (chosen (fftSize), 0, kSizes - 1); const double step = 1.0 / (0.02 * fs_);
        if (on || v.mix > 0.0)
        {
            const double a = 2.0 * kPi * now_[shift] / fs_, c = std::cos (a), s = std::sin (a); const auto mask = (long long) v.out[0].size() - 1;
            for (int i = 0; i < n; ++i)
            {
                v.mix = std::clamp (v.mix + (on ? step : -step), 0.0, 1.0); const auto m = (float) v.mix; l[(size_t) i] *= 1.0f - m; r[(size_t) i] *= 1.0f - m; if (! v.runs || ! v.ready) continue;
                const auto t = (size_t) (v.time++ & mask); const auto re = (float) v.turnRe, im = (float) v.turnIm; l[(size_t) i] += m * (v.out[0][t] * re - v.out[1][t] * im); r[(size_t) i] += m * (v.out[2][t] * re - v.out[3][t] * im); for (auto& o : v.out) o[t] = 0.0f;
                const double z = v.turnRe * c - v.turnIm * s; v.turnIm = v.turnRe * s + v.turnIm * c; v.turnRe = z;
            }
            const double z = 1.0 / std::sqrt (v.turnRe * v.turnRe + v.turnIm * v.turnIm); v.turnRe *= z; v.turnIm *= z;
        }
        const double fall = std::exp (-1.0 / (0.36 * p_[decay] * fs_)), hold = 0.01 * p_[sustainLevel], damp = std::exp (-1000.0 / (0.2 * p_[releaseTime] * fs_)), up = 1000.0 / (std::max (1.0, (double) p_[attack]) * fs_), away = 1000.0 / (8.0 * fs_), dl = (v.glTo - v.gl) / n, dh = (v.ghTo - v.gh) / n; const float da = (v.ampTo - v.amp) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            v.gl += dl; v.gh += dh; v.amp += da; const double g = v.gl, h = v.gh, k = 1.41421356, d = 1.0 / (1.0 + g * (g + k)), e = 1.0 / (1.0 + h * (h + k)); double y[2] { l[(size_t) i], r[(size_t) i] };
            for (int c = 0; c < 2; ++c) { double* s = v.high[c]; double hp = (y[c] - (h + k) * s[0] - s[1]) * e, bp = h * hp + s[0], lp = h * bp + s[1]; s[0] = h * hp + bp; s[1] = h * bp + lp; y[c] = hp; s = v.low[c]; hp = (y[c] - (g + k) * s[0] - s[1]) * d; bp = g * hp + s[0]; lp = g * bp + s[1]; s[0] = g * hp + bp; s[1] = g * bp + lp; y[c] = lp; }
            if (v.stage == Voice::attacking) { v.env += up; if (v.env >= 1.0) { v.env = 1.0; v.stage = Voice::held; } } else if (v.stage == Voice::held) v.env = hold + (v.env - hold) * fall; else v.env *= damp;
            if (v.leaves) v.dying -= away; const auto a = (float) (v.env * std::max (0.0, v.dying)) * v.amp; left[i] += a * (float) y[0]; right[i] += a * (float) y[1];
        }
        if (v.dying <= 0.0 || (v.stage != Voice::attacking && v.env < 1.0e-5)) stop (v);
    }

    double fs_ = 48000.0; std::array<float, numParams> p_ {}, now_ {}, low_ {}, high_ {}; std::array<float, 3> shaped_ {}; std::array<float, kPoints + 2> window_ {}; double power_ = 0.4;
    std::array<Voice, kSlots> voices_; std::array<Grain, kGrains> grains_; std::array<float, 128> keyPress_ {}; Ears ears_; unsigned long long clock_ = 0, count_ = 0; int busy_ = 0, budget_ = 32; bool shut_ = false, pedal_ = false;
    double bend_ = 0.0, bendTo_ = 0.0, wheel_ = 0.0, breath_ = 0.0, press_ = 0.0, mod_ = 0.0, pressNow_ = 0.0;
    std::array<Fourier, kSizes> fourier_; std::array<std::vector<float>, kSizes> hann_; std::vector<float> zr_, zi_, piece_, ar_, ai_, br_, bi_, mag_, octaves_; int biggest_ = 8192;
    file::Swap<File> swap_; std::unique_ptr<File> file_, leaving_; std::array<std::atomic<float>, 3> shown_ {};
};
} // namespace

void addCloudKeys (Registry& r)
{
    EffectInfo i; i.id = "synth.cloud-keys"; i.name = "Cloud Keys"; i.category = "Instrument"; i.reference = "Tasty Chips GR-MEGA"; i.instrument = true; i.method = Method::behavioural;
    i.note = "Grains or a standing spectrum on six voices, from your own WAV (mono or stereo, up to 30 seconds), 14 materials made for it, or the last eight seconds of what comes into the block. "
             "48 grains in all where the original has thousands, one layer, and none of its tape, slice, sequencer and effect sections; the spectral voice hears a stereo recording in mono and does not treat attacks separately.";
    i.params = CloudKeys::controls();
    r.add ({ i, [] { return std::make_unique<CloudKeys>(); } });
}
} // namespace mr::synth
