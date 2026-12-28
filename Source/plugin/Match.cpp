#include "Match.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <numeric>

namespace match
{
namespace
{
using Cx = std::complex<double>;
constexpr double kPi = 3.14159265358979323846;

void fft (std::vector<Cx>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
    std::vector<Cx> w (n / 2); for (size_t i = 0; i < n / 2; ++i) w[i] = std::polar (1.0, -2.0 * kPi * (double) i / (double) n);
    for (size_t len = 2; len <= n; len <<= 1)
        for (size_t i = 0, step = n / len; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k) { const Cx u = a[i + k], v = a[i + k + len / 2] * w[k * step]; a[i + k] = u + v; a[i + k + len / 2] = u - v; }
}
double db (double power)                     { return 10.0 * std::log10 (power + 1e-14); }
float at (std::vector<float> v, double part) { if (v.empty()) return 0.0f; const size_t i = std::min (v.size() - 1, (size_t) (part * (double) v.size())); std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) i, v.end()); return v[i]; }

constexpr size_t kFrame = 480;               // 10 ms
std::vector<float> levels (const std::vector<float>& x)
{
    std::vector<float> e (x.size() / kFrame);
    for (size_t i = 0; i < e.size(); ++i) { double s = 0; for (size_t k = 0; k < kFrame; ++k) s += (double) x[i * kFrame + k] * x[i * kFrame + k]; e[i] = (float) db (s / (double) kFrame); }
    return e;
}
std::vector<float> middle (const Sound& s)
{
    std::vector<float> m (s[0]); for (size_t i = 0; i < m.size() && i < s[1].size(); ++i) m[i] = 0.5f * (m[i] + s[1][i]); return m;
}
// The loudest stretch of a long recording.
Sound part (const Sound& s, double seconds)
{
    const size_t n = s[0].size(), want = (size_t) (seconds * kRate); if (n <= want) return s;
    const auto e = levels (middle (s)); const size_t w = want / kFrame; double sum = 0, best = -1; size_t from = 0; const auto p = [&] (size_t i) { return std::pow (10.0, 0.05 * (double) e[i]); };
    for (size_t i = 0; i < e.size(); ++i) { sum += p (i); if (i >= w) sum -= p (i - w); if (i + 1 >= w && sum > best * 1.0001) { best = sum; from = i + 1 - w; } }
    Sound o; for (size_t c = 0; c < 2; ++c) { const auto& x = s[c].size() == n ? s[c] : s[0]; o[c].assign (x.begin() + (std::ptrdiff_t) (from * kFrame), x.begin() + (std::ptrdiff_t) std::min (n, from * kFrame + want)); } return o;
}
void scale (Sound& s, double byDb) { const float g = (float) std::pow (10.0, byDb / 20.0); for (auto& c : s) for (auto& v : c) v *= g; }
float loudness (const Sound& s) { auto e = levels (middle (s)); const float top = at (e, 0.95); double sum = 0; int n = 0; for (float v : e) if (v > top - 25.0f) { sum += std::pow (10.0, 0.1 * (double) v); ++n; } return n > 0 ? (float) db (sum / n) : -99.0f; }

// An echo is the same sound once more, exactly so many samples later; playing never repeats itself that
// exactly. So the recording is laid over itself, with its own colour taken out first.
void findEcho (const std::vector<float>& x, Tone& t)
{
    size_t n = 1; while (n < x.size() * 2) n <<= 1; std::vector<Cx> a (n); for (size_t i = 0; i < x.size(); ++i) a[i] = x[i]; fft (a);
    const double hz = kRate / (double) n; const size_t half = n / 2; std::vector<double> p (half + 1), run (half + 2, 0.0); for (size_t i = 0; i <= half; ++i) { p[i] = std::norm (a[i]); run[i + 1] = run[i] + p[i]; }
    const size_t w = (size_t) (16.0 / hz); std::vector<Cx> y (n); double all = 0;
    for (size_t i = (size_t) (150.0 / hz); i < (size_t) (5000.0 / hz); ++i) { const size_t lo = i > w ? i - w : 0, hi = std::min (half, i + w); const double v = p[i] / ((run[hi + 1] - run[lo]) / (double) (hi + 1 - lo) + 1e-9 * run.back() / (double) half + 1e-20); const double m = std::min (v, 12.0); const Cx c = std::conj (a[i]) * std::sqrt (m / (p[i] + 1e-30)); y[i] = c; y[n - i] = std::conj (c); all += 2.0 * m; }
    if (all <= 0) return; for (size_t i = 0; i < n; ++i) a[i] = std::norm (y[i]); fft (a); fft (y); const size_t from = (size_t) (0.07 * kRate), to = std::min (x.size() * 3 / 4, (size_t) (1.6 * kRate)); if (to <= from + 9600) return;
    std::vector<float> r (to); for (size_t i = 0; i < to; ++i) r[i] = (float) (a[i].real() / all * (double) x.size() / (double) (x.size() - i));
    // How far a place stands out from what lies around it. A held note repeats itself too, but with every
    // period: then the neighbours are as high. An echo stands alone.
    const auto stands = [&] (size_t i)
    {
        double sum = 0, most = 0; int k = 0; for (size_t j = i > 1300 ? i - 1300 : 0; j < std::min (to, i + 1300); ++j) if (j + 72 < i || j > i + 72) { sum += (double) r[j] * r[j]; most = std::max (most, (double) r[j]); ++k; }
        return r[i] < 1.22 * most ? 0.0 : (double) r[i] / (std::sqrt (sum / std::max (1, k)) + 1e-6);
    };
    const auto top = [&] (size_t i) { for (size_t j = i - 12; j < std::min (to, i + 13); ++j) if (r[j] > r[i]) return false; return true; };
    // A chord repeats itself for as long as it is held; an echo is there all the way through.
    const auto always = [&] (size_t i)
    {
        std::vector<float> parts; constexpr size_t piece = 14400; double loud = 0; for (size_t j = 0; j < x.size(); ++j) loud += y[j].real() * y[j].real(); loud *= (double) piece / (double) x.size();
        for (size_t b = i; b + piece <= x.size(); b += piece) { double xy = 0, xx = 0, yy = 0; for (size_t j = b; j < b + piece; ++j) { const double u = y[j].real(), v = y[j - i].real(); xy += u * v; xx += u * u; yy += v * v; } if (xx > 0.05 * loud && yy > 0.05 * loud) parts.push_back ((float) (xy / std::sqrt (xx * yy))); }
        return parts.size() >= 4 && at (parts, 0.3) > 0.4f * r[i];
    };
    double best = 0; for (size_t i = from; i < to; ++i) if (r[i] > 0.035f && r[i] > best && top (i) && stands (i) > 5.5 && always (i)) best = std::max (best, (double) r[i]);
    if (best <= 0) return;
    for (size_t i = from; i < to; ++i) if (r[i] >= 0.62 * best && top (i) && stands (i) > 5.5 && always (i))
    {
        size_t k = i; for (size_t j = i; j < std::min (to, i + 48); ++j) if (r[j] > r[k]) k = j;
        t.echoMs = (float) ((double) k * 1000.0 / kRate); t.echo = r[k]; float two = 0; for (size_t j = 2 * k - 60; j < std::min (to, 2 * k + 60); ++j) two = std::max (two, r[j]); t.repeats = std::clamp (two / t.echo, 0.0f, 0.95f); return;
    }
}
// Where the sound falls fastest, over a fifth of a second: with a room around it nothing falls faster than the room.
float dying (const std::vector<float>& e, float top)
{
    std::vector<float> steep; constexpr int n = 20;
    for (size_t i = 0; i + n < e.size(); ++i)
    {
        if (e[i] > top - 6.0f || e[i] < top - 42.0f || e[i + n - 1] < top - 62.0f || e[i + n - 1] < -88.0f) continue; double sx = 0, sy = 0, sxy = 0, sxx = 0, syy = 0;
        for (int k = 0; k < n; ++k) { const double y = e[i + (size_t) k]; sx += k; sy += y; sxy += k * y; sxx += k * k; syy += y * y; }
        const double cov = sxy - sx * sy / n, vx = sxx - sx * sx / n, vy = syy - sy * sy / n; const double slope = cov / vx * 100.0; if (slope < -6.0 && cov * cov > 0.8 * vx * vy) steep.push_back ((float) -slope);
    }
    return steep.size() < 6 ? 0.0f : 60.0f / std::max (6.0f, at (steep, 0.85));
}
} // namespace

float bandHz (int i) { return (float) (80.0 * std::pow (100.0, ((double) i + 0.5) / kBands)); }

Tone analyse (const Sound& all, Instrument instrument, bool target, bool echoes)
{
    Tone t; if (all[0].empty()) { t.fault = Fault::silent; return t; }
    const Sound s = part (all, kMost); const auto x = middle (s); const auto e = levels (x); const float top = at (e, 0.95), peak = e.empty() ? -99.0f : *std::max_element (e.begin(), e.end());
    if (peak < -60.0f) { t.fault = Fault::silent; return t; }
    std::vector<float> sounding; for (float v : e) if (v > top - 30.0f) sounding.push_back (v); t.seconds = (float) sounding.size() * 0.01f; t.loudness = loudness (s); if (t.seconds < 3.0f) { t.fault = Fault::tooShort; return t; }
    t.spread = at (sounding, 0.9) - at (sounding, 0.2);
    { std::vector<float> c; for (size_t i = 0; i + 10 <= e.size(); i += 10) { double p = 0, m = 0; for (size_t k = i * kFrame; k < (i + 10) * kFrame; ++k) { const double v = x[k]; p += v * v; m = std::max (m, v * v); } p /= 10.0 * kFrame; if (db (p) > top - 20.0f) c.push_back ((float) (db (m) - db (p))); } t.crest = at (c, 0.5); }

    // Spectra of a twelfth of a second. What is loud tells most.
    constexpr size_t n = 4096; std::vector<Cx> a (n); std::array<double, kBands> power {}; std::vector<float> fills, high, low; double body = 0, deep = 0;
    for (size_t i = 0; i + n <= x.size(); i += n / 2)
    {
        double in = 0; for (size_t k = 0; k < n; ++k) { const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) k / n); a[k] = w * x[i + k]; in += (double) x[i + k] * x[i + k]; } if (db (in / n) < top - 22.0f) continue; fft (a);
        std::array<double, n / 2> p; for (size_t k = 0; k < n / 2; ++k) p[k] = std::norm (a[k]); const auto sum = [&] (double f0, double f1) { double q = 0; for (size_t k = (size_t) (f0 * n / kRate) + 1; k <= (size_t) (f1 * n / kRate) && k < n / 2; ++k) q += p[k]; return q; };
        for (int b = 0; b < kBands; ++b) power[(size_t) b] += sum (80.0 * std::pow (100.0, (double) b / kBands), 80.0 * std::pow (100.0, (double) (b + 1) / kBands));
        const double whole = sum (30, 16000); double weight = 0, filled = 0;       // the geometric mean next to the plain one, in thirds of an octave
        for (double f = 300.0; f < 3200.0; f *= 1.26) { const size_t k0 = (size_t) (f * n / kRate) + 1, k1 = (size_t) (f * 1.26 * n / kRate); double m = 0, g = 0; for (size_t k = k0; k <= k1; ++k) { m += p[k]; g += db (p[k]); } const double c = (double) (k1 - k0 + 1); m /= c; if (db (m * c) < db (whole) - 45.0) continue; filled += g / c - db (m); weight += 1.0; }
        if (weight > 2) fills.push_back ((float) (filled / weight)); high.push_back ((float) (db (sum (7500, 15000)) - db (sum (300, 4000)))); deep += sum (28, 72); body += whole;
    }
    if (fills.size() < 8) { t.fault = Fault::tooShort; return t; }
    double mean = 0; for (int b = 0; b < kBands; ++b) { t.bands[(size_t) b] = (float) std::max (db (power[(size_t) b]), db (*std::max_element (power.begin(), power.end())) - 60.0); mean += t.bands[(size_t) b] / kBands; } for (auto& b : t.bands) b -= (float) mean;
    t.fill = at (fills, 0.85);
    { std::vector<float> falls; constexpr int w = 20; for (size_t i = 0; i + w < e.size(); i += 4) { if (e[i] < top - 22.0f || e[i + w - 1] < top - 28.0f) continue; double sx = 0, sy = 0, sxy = 0, sxx = 0, syy = 0; for (int k = 0; k < w; ++k) { const double v = e[i + (size_t) k]; sx += k; sy += v; sxy += k * v; sxx += k * k; syy += v * v; } const double slope = (sxy - sx * sy / w) / (sxx - sx * sx / w) * 100.0; if (slope < 0.0 && slope > -80.0) falls.push_back ((float) -slope); } t.fall = at (falls, 0.4); }
    if (echoes) findEcho (x, t); t.length = dying (e, top);
    // Cymbals and snares reach where no guitar speaker does, a kick and a bass lie under the lowest string.
    if (target) { const float bright = at (high, 0.85), hiss = at (high, 0.5); const double under = db (deep) - db (body); const bool cymbals = bright > -17.0f && bright - at (high, 0.15) > 6.0f, bassToo = instrument == Instrument::guitar && under > -9.0; if ((cymbals && (bassToo || hiss > -22.0f || under > -16.0)) || (bassToo && bright > -30.0f)) t.fault = Fault::mix; }
    return t;
}

const char* explain (Fault f, bool dry)
{
    switch (f)
    {
        case Fault::silent:    return dry ? "Your own recording is silent. Check the input and record again." : "The recording is silent here. Choose another part.";
        case Fault::tooShort:  return dry ? "Your own recording is too short. Play for at least three seconds." : "This part is too short. At least three seconds of playing are needed.";
        case Fault::mix:       return "Drums or other instruments play here too, so no single guitar can be judged. Choose a part where it plays alone.";
        case Fault::dryNotDry: return "Your own recording already has an echo on it. Record the plain input, without effects.";
        case Fault::stopped:   return "Stopped. Nothing was changed.";
        case Fault::noBlocks:  return "The blocks for this are missing in this version.";
        default:               return "";
    }
}
const char* name (Kind k) { static const char* n[] { "Clean amp", "Edge of break-up", "Crunch amp", "High gain amp", "Clean amp with a drive", "Clean amp with a fuzz" }; return n[(int) k]; }

Sound render (const mr::Registry& registry, const mr::RigState& rig, const Sound& dry, double tail, const std::atomic<bool>* stop)
{
    constexpr size_t block = 256; auto engine = std::make_unique<mr::Engine> (registry); mr::GlobalSettings g; g.limiter = false; engine->setGlobals (g); engine->prepare (kRate, (int) block); engine->load (rig);
    const size_t lead = 38, late = (size_t) engine->latencySamples(), n = dry[0].size() + (size_t) (tail * kRate); Sound out; for (auto& o : out) o.assign (n, 0.0f);       // lead: blocks of rest in which the supplies of the amps settle
    std::vector<float> in (block), none (block, 0.0f), send (block), l (block), r (block);
    for (size_t b = 0; b * block < n + late + lead * block; ++b)
    {
        if (stop != nullptr && *stop) return {}; const auto from = (std::ptrdiff_t) (b * block) - (std::ptrdiff_t) (lead * block); for (size_t i = 0; i < block; ++i) { const auto k = from + (std::ptrdiff_t) i; in[i] = k >= 0 && k < (std::ptrdiff_t) dry[0].size() ? dry[0][(size_t) k] : 0.0f; }
        const float* ins[] { in.data(), in.data(), none.data(), none.data(), none.data(), none.data() }; float* outs[] { l.data(), r.data(), send.data(), send.data() }; mr::AudioIO io; io.unhurried = true; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = (int) block; engine->process (io);
        for (size_t i = 0; i < block; ++i) { const auto k = from + (std::ptrdiff_t) i - (std::ptrdiff_t) late; if (k >= 0 && k < (std::ptrdiff_t) n) { out[0][(size_t) k] = l[i]; out[1][(size_t) k] = r[i]; } } if (b % 64 == 0) engine->collectGarbage();
    }
    return out;
}

namespace
{
struct Start { Kind kind; const char* title; const char* drive; const char* driveKnob; const char* amp; const char* gain; std::array<float, 3> gains; const char* cab; };
const std::vector<Start>& starts (Instrument i)
{
    static const std::vector<Start> guitar {
        { Kind::clean,    "Clean transistor amp",            "", "", "amp.transistor-chorus-120", "volume", { 1.0f, 2.0f, 3.0f }, "cab.solid-212" },
        { Kind::clean,    "Big American clean",              "", "", "amp.black-panel-85", "volume", { 2.5f, 3.6f, 4.8f }, "cab.stage-212k" },
        { Kind::edge,     "American combo, turned up",       "", "", "amp.black-panel-22", "volume", { 6.0f, 7.2f, 8.5f }, "cab.delta-112k" },
        { Kind::edge,     "British combo, top boost",        "", "", "amp.top-boost-30", "volume", { 4.5f, 5.8f, 7.0f }, "cab.chapel-212" },
        { Kind::crunch,   "Early British stack",             "", "", "amp.london-45", "volumeb", { 7.0f, 8.4f, 10.0f }, "cab.weave-412m" },
        { Kind::crunch,   "British master volume stack",     "", "", "amp.master-lead-100", "gain", { 4.5f, 6.0f, 8.0f }, "cab.modern-412v" },
        { Kind::highGain, "American high gain stack",        "", "", "amp.twin-rectifier-100", "gain", { 4.0f, 6.0f, 8.0f }, "cab.deep-412" },
        { Kind::highGain, "Tight high gain stack",           "", "", "amp.block-letter-120", "gain", { 3.5f, 5.5f, 7.5f }, "cab.tall-412" },
        { Kind::drive,    "Drive into an American clean",    "drive.tansy", "drive", "amp.black-panel-85", "volume", { 2.5f, 5.0f, 8.0f }, "cab.stage-212k" },
        { Kind::fuzz,     "Fuzz into a loud clean amp",      "fuzz.loam", "sustain", "amp.high-headroom-100", "volumeb", { 3.0f, 5.5f, 8.0f }, "cab.head-412" } };
    static const std::vector<Start> bass {
        { Kind::clean,    "Clean bass amp",                  "", "", "amp.silver-panel-100", "volume", { 3.0f, 5.0f, 7.0f }, "cab.flag-b410" },
        { Kind::edge,     "Tube bass amp",                   "", "", "amp.flip-top-30", "volume", { 4.0f, 6.0f, 8.0f }, "cab.flip-b115" },
        { Kind::crunch,   "Big tube bass stack",             "", "", "amp.stadium-300", "volume", { 5.0f, 7.0f, 9.0f }, "cab.flag-b810" },
        { Kind::drive,    "Drive into a clean bass amp",     "drive.lagoon", "drive", "amp.silver-panel-100", "volume", { 2.5f, 5.0f, 8.0f }, "cab.flag-b410" } };
    return i == Instrument::bass ? bass : guitar;
}
struct Plan { const Start* start = nullptr; float gain = 5; std::array<float, 4> eq {}; float echoMs = 0, echoMix = 0, echoBack = 0, room = 0, roomLevel = 0, levelDb = 0; };

// Written by the engine itself, so that every block comes with the settings it has when it is added by hand.
mr::RigState build (const mr::Registry& registry, const Plan& p)
{
    auto e = std::make_unique<mr::Engine> (registry); e->prepare (kRate, 256); mr::RigState empty; empty.name = p.start == nullptr ? std::string() : std::string ("Found: ") + p.start->title; empty.rows[0] = { mr::RowSource::guitarLeft, mr::RowSink::main, 0.0f, p.levelDb, 0.0f, false, false }; e->load (empty); int column = 0;
    const auto add = [&] (const char* id) { return registry.find (id) != nullptr ? e->addBlock (id, { 0, column++ }) : 0u; };
    const auto set = [&] (mr::BlockId b, const char* effect, const char* param, float v) { if (b == 0) return; const auto& ps = registry.find (effect)->info.params; for (size_t i = 0; i < ps.size(); ++i) if (ps[i].id == param) e->setParameter (b, (int) i, std::clamp (v, ps[i].min, ps[i].max)); };
    if (p.start != nullptr)
    {
    const bool pedal = p.start->drive[0] != 0; if (pedal) { const auto b = add (p.start->drive); set (b, p.start->drive, p.start->driveKnob, p.gain); }
    const auto amp = add (p.start->amp); set (amp, p.start->amp, p.start->gain, pedal ? (p.start->kind == Kind::fuzz ? 4.0f : 3.4f) : p.gain); add (p.start->cab);
    }
    if (std::any_of (p.eq.begin(), p.eq.end(), [] (float v) { return std::abs (v) >= 0.5f; })) { const char* q = "filter.eq-param2"; const auto b = add (q); const char* ids[] { "low", "lowMid", "highMid", "high" }; for (size_t i = 0; i < 4; ++i) set (b, q, ids[i], p.eq[i]); }
    if (p.echoMs > 0 && p.echoMix > 0) { const char* d = "delay.clear"; const auto b = add (d); set (b, d, "time", p.echoMs); set (b, d, "mix", p.echoMix); set (b, d, "feedback", p.echoBack); }
    if (p.room > 0) { const char* r = p.room > 1.6f ? "reverb.open-hall" : "reverb.warm-room"; const auto b = add (r); set (b, r, "time", p.room); set (b, r, "level", p.roomLevel); }
    auto s = e->state(); s.scenes[0] = {}; return s;
}
float away (const std::array<float, kBands>& a, const std::array<float, kBands>& b) { double s = 0, w = 0; for (int i = 1; i < kBands - 1; ++i) { const double d = (double) a[(size_t) i] - b[(size_t) i], k = bandHz (i) > 5500.0f ? 0.4 : 1.0; s += k * std::min (d * d, 400.0); w += k; } return (float) std::sqrt (s / w); }
// Weighed by how little each number changes from one performance to another (eleven amps, six performances): how fast a held
// note loses level tells most, then the gaps between the partials of a chord. Single notes tell nothing about break-up.
float held (const Tone& a, const Tone& b) { return a.fall > 0 && b.fall > 0 ? std::log2 (a.fall / b.fall) : 0.0f; }
float character (const Tone& a, const Tone& b) { return 0.8f * std::abs (a.fill - b.fill) + 2.2f * std::abs (held (a, b)) + 0.25f * std::abs (a.spread - b.spread) + 0.6f * std::abs (a.crest - b.crest); }
std::string say (const char* format, double a, double b = 0) { char t[160]; std::snprintf (t, sizeof t, format, a, b); return t; }
} // namespace

Result find (const mr::Registry& registry, const Sound& wanted, const Sound& played, Instrument instrument, const std::function<bool (float)>& progress)
{
    Result out; std::atomic<bool> halt { false }; const auto go = [&] (float p) { if (progress && ! progress (p)) halt = true; return ! halt; };
    const auto stopped = [&] { out.found.clear(); out.fault = Fault::stopped; return out; };
    if (! go (0.01f)) return stopped();
    out.target = analyse (wanted, instrument, true); if (out.target.fault != Fault::none) { out.fault = out.target.fault; return out; }
    if (! go (0.05f)) return stopped();
    out.dry = analyse (played, instrument, false); if (out.dry.fault != Fault::none) { out.fault = out.dry.fault; out.faultInDry = true; return out; }
    const Tone& t = out.target; if (out.dry.echo > 0.12f) { out.fault = Fault::dryNotDry; out.faultInDry = true; return out; }
    const Sound shortDry = part (played, 4.0), dry = part (played, kMost); if (! go (0.08f)) return stopped();

    // 1. Every kind of amp with three settings of its gain, without space. A third of the processor's cores: the app goes on playing meanwhile.
    std::vector<const Start*> list; for (const auto& s : starts (instrument)) if (registry.find (s.amp) != nullptr && registry.find (s.cab) != nullptr && (s.drive[0] == 0 || registry.find (s.drive) != nullptr)) list.push_back (&s);
    if (list.empty()) { out.fault = Fault::noBlocks; return out; }
    struct Try { Plan plan; Tone tone; float distance = 1e9f; Sound bare; }; std::vector<Try> tries; for (const auto* s : list) for (float g : s->gains) { Try x; x.plan.start = s; x.plan.gain = g; tries.push_back (x); }
    const auto each = [&] (size_t count, float from, float to, const std::function<void (size_t)>& work)
    {
        std::atomic<size_t> next { 0 }, done { 0 }; const size_t helpers = std::clamp (std::thread::hardware_concurrency() / 3u, 1u, 3u); const auto run = [&] { for (size_t i; ! halt && (i = next++) < count; ++done) work (i); }; std::vector<std::thread> others; for (size_t i = 0; i < helpers; ++i) others.emplace_back (run);
        for (size_t i; ! halt && (i = next++) < count;) { work (i); ++done; go (from + (to - from) * (float) done / (float) count); }
        while (! halt && done < count) { std::this_thread::sleep_for (std::chrono::milliseconds (20)); go (from + (to - from) * (float) done / (float) count); } for (auto& o : others) o.join(); return ! halt;
    };
    const auto rate = [&] (Try& x, const Sound& y) { x.tone = analyse (y, instrument, false, false); x.distance = x.tone.fault == Fault::none ? character (x.tone, t) + 0.3f * away (x.tone.bands, t.bands) : 1e9f; };
    if (! each (tries.size(), 0.08f, 0.55f, [&] (size_t i) { auto& x = tries[i]; x.bare = render (registry, build (registry, x.plan), shortDry, 0.3, &halt); if (! x.bare[0].empty()) rate (x, x.bare); })) return stopped();

    // An echo and a room fill the gaps between the notes, which looks like more break-up. So the space of the recording
    // is put behind every amp before they are compared again.
    Plan space; if (t.echoMs > 0) { space.echoMs = t.echoMs; space.echoMix = std::clamp (t.echo * 100.0f, 8.0f, 50.0f); space.echoBack = std::clamp (t.repeats * 100.0f, 5.0f, 70.0f); }
    {
        const auto& nearest = *std::min_element (tries.begin(), tries.end(), [] (const Try& a, const Try& b) { return a.distance < b.distance; }); if (nearest.distance > 1e8f) { out.fault = Fault::noBlocks; return out; }
        // A room only when the recording dies away clearly slower than the playing does through the amp.
        const std::array<float, 5> rooms { 0.0f, 0.6f, 1.2f, 2.4f, 4.5f }; std::array<float, 5> lengths {}; if (! each (rooms.size(), 0.55f, 0.6f, [&] (size_t i) { Plan p = space; p.room = rooms[i]; p.roomLevel = 34.0f; const auto y = render (registry, build (registry, p), nearest.bare, 1.0, &halt); if (! y[0].empty()) lengths[i] = analyse (y, instrument, false, false).length; })) return stopped();
        if (t.length > 0 && lengths[0] > 0 && t.length > 1.7f * lengths[0]) { float gap = 99.0f; for (size_t i = 1; i < rooms.size(); ++i) if (const float g = lengths[i] > 0 ? std::abs (std::log2 (t.length / lengths[i])) : 9.0f; g < gap) { gap = g; space.room = rooms[i]; space.roomLevel = 34.0f; } }
    }
    if ((space.echoMs > 0 || space.room > 0) && ! each (tries.size(), 0.6f, 0.7f, [&] (size_t i) { auto& x = tries[i]; const auto y = render (registry, build (registry, space), x.bare, 1.0, &halt); if (! y[0].empty()) rate (x, y); x.plan.echoMs = space.echoMs; x.plan.echoMix = space.echoMix; x.plan.echoBack = space.echoBack; x.plan.room = space.room; x.plan.roomLevel = space.roomLevel; })) return stopped();
    for (auto& x : tries) x.bare = {};

    // 2. The best setting of each amp; at most two amps of a kind, five in all.
    std::vector<Try> best; for (const auto* s : list) { const Try* b = nullptr; for (const auto& x : tries) if (x.plan.start == s && x.distance < 1e8f && (b == nullptr || x.distance < b->distance)) b = &x; if (b != nullptr) best.push_back (*b); }
    std::sort (best.begin(), best.end(), [] (const Try& a, const Try& b) { return a.distance < b.distance; }); if (best.empty()) { out.fault = Fault::noBlocks; return out; }
    // Nothing is added to fill the list: what is far behind the best is left out, down to three.
    std::vector<Try> kept; for (const auto& x : best) { const auto same = std::count_if (kept.begin(), kept.end(), [&] (const Try& k) { return k.plan.start->kind == x.plan.start->kind; }); if (same < 2 && kept.size() < 5 && (kept.size() < 3 || x.distance < best[0].distance + 2.5f)) kept.push_back (x); }

    // 3. Tone controls, echo and room, each from what is still missing.
    std::vector<Candidate> found (kept.size());
    if (! each (kept.size(), 0.7f, 0.98f, [&] (size_t i)
    {
        Plan p = kept[i].plan; Tone now = kept[i].tone; const auto hear = [&] { auto y = render (registry, build (registry, p), shortDry, 1.2, &halt); if (! y[0].empty()) now = analyse (y, instrument, false); return ! halt; };
        for (int round = 0; round < 2; ++round)
        {
            const auto miss = [&] (float lo, float hi) { double s = 0; int n = 0; for (int b = 0; b < kBands; ++b) if (bandHz (b) >= lo && bandHz (b) < hi) { s += t.bands[(size_t) b] - now.bands[(size_t) b]; ++n; } return n > 0 ? (float) (s / n) : 0.0f; };
            const float centre = miss (120, 5000); const std::array<std::pair<float, float>, 4> where { { { 75.0f, 200.0f }, { 260.0f, 620.0f }, { 1200.0f, 3200.0f }, { 3800.0f, 7000.0f } } }; for (size_t k = 0; k < 4; ++k) p.eq[k] = std::clamp (p.eq[k] + 0.8f * (miss (where[k].first, where[k].second) - centre), -12.0f, 12.0f);
            if (round > 0 && t.echoMs > 0 && now.echo > 0) p.echoMix = std::clamp (p.echoMix * std::clamp (t.echo / now.echo, 0.4f, 2.5f), 5.0f, 60.0f);
            if (! hear()) return;
        }
        auto y = render (registry, build (registry, p), dry, 1.5, &halt); if (y[0].empty()) return; const float target = std::clamp (out.dry.loudness, -30.0f, -16.0f), is = loudness (y); p.levelDb = std::clamp (target - is, -40.0f, 24.0f); scale (y, target - is);
        auto& c = found[i]; c.kind = p.start->kind; c.title = p.start->title; c.rig = build (registry, p); c.tone = analyse (y, instrument, false); c.heard = std::move (y);
        const auto grade = [] (double d, double close, double near) { return d <= close ? 2 : d <= near ? 1 : 0; }; const float f = away (c.tone.bands, t.bands), d = c.tone.spread - t.spread, k = c.tone.fill - t.fill;
        c.reasons.push_back ({ "Level over frequency", say ("%.1f dB off on average", f), grade (f, 3.0, 6.0) }); c.reasons.push_back ({ "Dynamics", say ("%.0f dB between loud and soft, wanted %.0f", c.tone.spread, t.spread), grade (std::abs (d), 2.5, 6.0) });
        c.reasons.push_back ({ "Break-up", std::abs (k) < 1.0f ? "as much" : k > 0 ? say ("dirtier, by %.1f", k) : say ("cleaner, by %.1f", -k), grade (std::abs (k), 1.0, 2.5) });
        c.reasons.push_back ({ "Echo", t.echoMs <= 0 ? "none found" : c.tone.echoMs > 0 ? say ("%.0f ms, wanted %.0f", c.tone.echoMs, t.echoMs) : say ("set to %.0f ms", p.echoMs), t.echoMs <= 0 ? 2 : grade (std::abs ((c.tone.echoMs > 0 ? c.tone.echoMs : p.echoMs) - t.echoMs), 5.0, 25.0) });
        const double r = t.length > 0 && c.tone.length > 0 ? std::abs (std::log2 (t.length / c.tone.length)) : 1.0; c.reasons.push_back ({ "Length of the room", t.length <= 0 ? "could not be judged: no note ends in the open" : say ("dies away in %.1f s, wanted %.1f", c.tone.length, t.length), t.length <= 0 ? 0 : grade (r, 0.4, 1.0) });
        float bent = 0; for (float v : p.eq) bent += 0.25f * std::abs (v); c.distance = character (c.tone, t) + 0.2f * f + 0.4f * (float) r + 0.15f * bent;       // an amp that has to be bent less is the likelier one
        std::string good, off; for (const auto& q : c.reasons) { auto w = q.what; w[0] = (char) std::tolower (w[0]); auto& to = q.near == 2 ? good : q.near == 0 ? off : good; if (q.near != 1) to += (to.empty() ? "" : ", ") + w; }
        c.line = (good.empty() ? std::string ("Nothing is close yet") : "Close: " + good) + (off.empty() ? "" : ". Away: " + off);
    })) return stopped();
    for (auto& c : found) if (! c.heard[0].empty()) out.found.push_back (std::move (c)); std::stable_sort (out.found.begin(), out.found.end(), [] (const Candidate& a, const Candidate& b) { return a.distance < b.distance; });
    out.before = dry; out.wanted = part (wanted, kMost); const float level = std::clamp (out.dry.loudness, -30.0f, -16.0f); scale (out.before, level - loudness (out.before)); scale (out.wanted, level - loudness (out.wanted));
    // One gain for all of them if one would clip, so that they stay equally loud.
    { float peak = 0; const auto look = [&] (const Sound& s) { for (const auto& c : s) for (float v : c) peak = std::max (peak, std::abs (v)); }; look (out.before); look (out.wanted); for (const auto& c : out.found) look (c.heard); if (peak > 0.9f) { const double by = 20.0 * std::log10 (0.9 / peak); scale (out.before, by); scale (out.wanted, by); for (auto& c : out.found) scale (c.heard, by); } }
    out.note = "Two different performances were compared, so break-up and dynamics are estimates. Trust your ears."; go (1.0f); return out;
}

void Search::start (const mr::Registry& registry, Sound target, Sound dry, Instrument instrument)
{
    stop(); stop_ = false; ready_ = false; progress_ = 0.0f; running_ = true;
    thread_ = std::thread ([this, &registry, target = std::move (target), dry = std::move (dry), instrument]
    {
        Result r; try { r = find (registry, target, dry, instrument, [this] (float p) { progress_ = p; return ! stop_; }); } catch (...) { r = {}; r.fault = Fault::noBlocks; }
        { const std::lock_guard<std::mutex> lock (mutex_); result_ = std::move (r); } ready_ = true; running_ = false;
    });
}
void Search::stop() { stop_ = true; if (thread_.joinable()) thread_.join(); running_ = false; }
bool Search::take (Result& r) { if (! ready_.exchange (false)) return false; if (thread_.joinable()) thread_.join(); const std::lock_guard<std::mutex> lock (mutex_); r = std::move (result_); result_ = {}; return true; }
} // namespace match
