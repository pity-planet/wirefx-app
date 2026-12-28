// Checks the blocks of the microphone channel against answers that do not come from
// their own code: transfer functions, static curves and time constants worked out by
// hand, Fourier series of the published formulas, and a simulated room with a
// loudspeaker in it.
//
//   VocalChannelTest           everything
//   VocalChannelTest pop       only the parts whose name contains "pop"
//
// There is no recording of a voice in this project. Everything that is called a
// voice here is synthetic, see TestVoice.h; no real voice and no real microphone
// has been tested.
#include "bench/AllocationHooks.h"
#include "../Source/dsp/effects/vocal/TestVoice.h"
#include "../Source/dsp/effects/vocal/register.h"

#include <limits>
#include <set>

using namespace mr;
using namespace mr::testvoice;
using bench::Complex;

namespace
{
int failed = 0, total = 0;

bool between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-72s %-11.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
    return ok;
}
bool about (const std::string& name, double got, double want, double tolerance) { return between (name, got, want - tolerance, want + tolerance); }
bool below (const std::string& name, double got, double limit) { return between (name, got, -1.0e9, limit); }
bool above (const std::string& name, double got, double limit) { return between (name, got, limit, 1.0e9); }
bool yes (const std::string& name, bool ok) { return between (name, ok ? 1 : 0, 1, 1); }
void part (const char* name) { std::printf ("\n%s\n", name); }
template <typename... Args> std::string text (const char* f, Args... a) { return bench::text (f, a...); }

double db (double gain) { return 20.0 * std::log10 (std::max (std::abs (gain), 1.0e-15)); }
double fromDb (double d) { return std::pow (10.0, d / 20.0); }

const char* const kIds[] { "vocal.strip", "vocal.mic-stage", "vocal.howl-guard", "vocal.pop-guard", "vocal.breath-gate",
                           "vocal.de-esser", "vocal.leveller", "vocal.voice-eq", "vocal.exciter", "vocal.small-speaker" };

const Registry& registry()
{
    static const Registry* r = [] { auto* n = new Registry; registerVocal (*n); return n; }();
    return *r;
}

struct Two { Sound l, r; };
std::vector<float> floats (const Sound& x) { std::vector<float> f (x.size()); for (size_t i = 0; i < x.size(); ++i) f[i] = (float) x[i]; return f; }

// A block with its parameters by name.
class Unit
{
public:
    explicit Unit (const std::string& id, double fs = 48000.0, int block = 64) : def_ (registry().find (id)), block_ (block)
    {
        if (def_ == nullptr) { std::printf ("FAIL  no block %s\n", id.c_str()); std::exit (1); }
        fx_ = def_->create();
        fx_->prepare (fs, 4096);
    }
    int index (const std::string& id) const
    {
        for (size_t i = 0; i < def_->info.params.size(); ++i) if (def_->info.params[i].id == id) return (int) i;
        std::printf ("FAIL  %s has no parameter %s\n", def_->info.id.c_str(), id.c_str());
        std::exit (1);
    }
    Unit& set (const std::string& id, double v)                                     { fx_->setParameter (index (id), (float) v); return *this; }
    Unit& set (std::initializer_list<std::pair<const char*, double>> all)           { for (const auto& [id, v] : all) set (id, v); return *this; }
    Unit& settle()                                                                  { fx_->reset(); return *this; }
    double shows (int i) const                                                      { return fx_->readout (i); }
    Effect& fx()                                                                    { return *fx_; }
    const EffectInfo& info() const                                                  { return def_->info; }

    void play (float* l, float* r, int n)
    {
        const bench::FlushToZero audioThread (true);
        for (int i = 0; i < n; i += block_)
        {
            Block b;
            b.left = l + i; b.right = r + i; b.numSamples = std::min (block_, n - i);
            const bench::AllocationWatch watch;
            fx_->process (b);
            allocations += watch.count();
        }
    }
    Two run (const Sound& left, const Sound& right)
    {
        std::vector<float> l = floats (left), r = floats (right);
        play (l.data(), r.data(), (int) l.size());
        return { Sound (l.begin(), l.end()), Sound (r.begin(), r.end()) };
    }
    Sound run (const Sound& mono) { return run (mono, mono).l; }

    long long allocations = 0;

private:
    const EffectDef* def_;
    int block_;
    std::unique_ptr<Effect> fx_;
};

Sound sine (double fs, double seconds, double hz, double amplitude, double phase = 0.0)
{
    Sound x (silence (fs, seconds));
    for (size_t i = 0; i < x.size(); ++i) x[i] = amplitude * std::sin (2.0 * kPi * hz * (double) i / fs + phase);
    return x;
}
// Amplitude and phase of one sine, Hann window.
Complex tone (const Sound& x, double fs, double hz, size_t from, size_t n)
{
    const Complex turn = std::polar (1.0, -2.0 * kPi * hz / fs);
    Complex sum = 0.0, p = std::polar (1.0, -2.0 * kPi * hz * (double) from / fs);
    double weight = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * ((double) i + 0.5) / (double) n);
        sum += w * x[from + i] * p; p *= turn; weight += w;
    }
    return 2.0 * sum / weight;
}
double toneDb (const Sound& x, double fs, double hz, size_t from, size_t n) { return db (std::abs (tone (x, fs, hz, from, n))); }

// Gain of a block for a small sine, in the last part of `seconds`.
double gainAt (Unit& u, double fs, double hz, double levelDb = -60.0, double seconds = 0.6)
{
    u.settle();
    const Sound y = u.run (sine (fs, seconds, hz, fromDb (levelDb)));
    const auto n = (size_t) (0.4 * seconds * fs);
    return toneDb (y, fs, hz, y.size() - n, n) - levelDb;
}

// Largest difference between two sounds, dBFS.
double apart (const Sound& a, const Sound& b, size_t from = 0)
{
    double p = 0.0;
    for (size_t i = from; i < std::min (a.size(), b.size()); ++i) p = std::max (p, std::abs (a[i] - b[i]));
    return db (p);
}
double change (const Sound& out, const Sound& in, double fs, double from, double to) // dB, over a stretch in seconds
{
    const auto a = (size_t) (from * fs), b = (size_t) (to * fs);
    return db (rms (out, a, b)) - db (rms (in, a, b));
}
std::vector<float> powers (const Sound& x, size_t from, int n) // Hann, squared amplitudes of sines
{
    std::vector<Complex> d ((size_t) n);
    for (size_t i = 0; i < (size_t) n && from + i < x.size(); ++i) d[i] = x[from + i] * (0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / n));
    bench::Fft::of (n).forward (d);
    std::vector<float> p ((size_t) n / 2);
    for (size_t k = 0; k < p.size(); ++k) p[k] = (float) (std::norm (d[k]) * 16.0 / ((double) n * n));
    return p;
}
double bandDb (const std::vector<float>& p, double fs, double lo, double hi) // power between two frequencies
{
    const double bin = 0.5 * fs / (double) p.size();
    double sum = 0.0;
    for (size_t k = (size_t) std::ceil (lo / bin); (double) k * bin <= hi && k < p.size(); ++k) sum += p[k];
    return 10.0 * std::log10 (sum + 1.0e-30);
}
// The strongest line that is no harmonic of the tone, dB against the tone. The bin is
// a prime number, so folded harmonics do not land on true ones.
double strangest (Unit& u, double fs, int bin, double levelDb)
{
    constexpr int n = 32768;
    u.settle();
    const Sound y = u.run (sine (fs, 1.8, bin * fs / n, fromDb (levelDb)));
    std::vector<Complex> z ((size_t) n);
    for (size_t i = 0; i < z.size(); ++i) z[i] = y[48000 + i];
    bench::Fft::of (n).forward (z);
    double rest = 0.0;
    for (int k = 1; k < n / 2; ++k) if (k % bin != 0) rest = std::max (rest, std::abs (z[(size_t) k]));
    return db (rest / std::abs (z[(size_t) bin]));
}
struct Harmonics { double gain, h2, h3, dc; };
Harmonics harmonics (Unit& u, double fs, double hz, double levelDb)
{
    u.settle();
    const Sound y = u.run (sine (fs, 2.0, hz, fromDb (levelDb)));
    const auto n = (size_t) fs;
    const double a = toneDb (y, fs, hz, n, n);
    double dc = 0.0;
    for (size_t i = n; i < 2 * n; ++i) dc += y[i] / fs;
    return { a - levelDb, toneDb (y, fs, 2.0 * hz, n, n) - a, toneDb (y, fs, 3.0 * hz, n, n) - a, dc };
}

// --- the same demands on every block ----------------------------------------------------
Sound scene (double fs)
{
    Vowel v; v.vibratoCents = 20.0;
    Vowel e = v; e.name = "e"; e.hz = 220.0; e.tract = 1.17;
    return join ({ silence (fs, 0.05), faded (vowel (fs, 0.25, v), fs, 5.0), faded (sibilant (fs, 0.12, true, -24.0), fs, 5.0), faded (vowel (fs, 0.2, e), fs, 5.0),
                   breath (fs, 0.2, -42.0), plosive (fs, 0.15, 35.0, 25.0), faded (sibilant (fs, 0.1, false, -24.0), fs, 5.0), silence (fs, 0.05) });
}

void everyBlock()
{
    part ("Every block");
    std::set<std::string> names;
    for (const char* id : kIds)
    {
        const EffectDef* def = registry().find (id);
        if (! yes (text ("%s is registered", id), def != nullptr)) continue;
        const EffectInfo& info = def->info;
        bool sane = info.category == "Vocal" && info.reference.empty() && names.insert (info.name).second && info.method != Method::circuit && info.params.size() <= 10;
        for (const auto& p : info.params) sane = sane && p.def >= p.min && p.def <= p.max && ! p.tempoSync && ! p.id.empty() && ! p.name.empty();
        yes (text ("%s: identity and parameters", id), sane);

        // Every dial at both ends and in the middle of a scene, four rates, three block sizes.
        double loudest = 0.0; long long allocations = 0; bool finite = true;
        for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            const Sound x = scene (fs), other = scaled (x, -0.7);
            for (int block : { 1, 32, 512 })
                for (int end = 0; end < 2; ++end)
                {
                    if (fs > 100000.0 && (block == 1 || end == 1)) continue;
                    Unit u (id, fs, block);
                    for (const auto& p : info.params) u.fx().setParameter (u.index (p.id), end == 0 ? p.min : p.max);
                    const Two y = u.run (x, end == 0 ? x : other);
                    for (const Sound* s : { &y.l, &y.r }) for (double q : *s) { finite = finite && std::isfinite (q); loudest = std::max (loudest, std::abs (q)); }
                    allocations += u.allocations;
                }
        }
        yes (text ("%s: finite at every rate, block size and end of the dials", id), finite);
        between (text ("%s: loudest sample of all that, dBFS", id), db (loudest), -300.0, 40.0);
        between (text ("%s: allocations while processing", id), (double) allocations, 0, 0);

        const double fs = 48000.0;
        const Sound x = scene (fs);
        // A voice with a consonant on the other side, so that the two really differ.
        Sound side = x; std::reverse (side.begin(), side.end());
        Sound first; double worst = -400.0;
        for (int block : { 1, 8, 64, 512, 777 })
        {
            Unit u (id, fs, block);
            const Two y = u.run (x, side);
            Sound both = y.l; both.insert (both.end(), y.r.begin(), y.r.end());
            if (first.empty()) first = both; else worst = std::max (worst, apart (both, first));
        }
        below (text ("%s: blocks of 1, 8, 64, 512 and 777 samples differ by, dB", id), worst, -120.0);

        Unit u (id, fs);
        const Two mono = u.run (x, x);
        below (text ("%s: one voice on both sides stays in the middle, dB", id), apart (mono.l, mono.r), -290.0);
        u.run (scaled (x, 4.0)); u.settle();
        below (text ("%s: silence after loud sound and reset(), dBFS", id), db (bench::power (std::vector<float> (4800, 0.0f)) + rms (u.run (silence (fs, 0.2)))), -100.0);
        // The same again after reset() as in a new block.
        below (text ("%s: reset() leaves nothing behind, dB", id), apart (u.settle().run (x), Unit (id, fs).run (x)), -120.0);
    }
}

// The whole family, voices included, as registerVocal() hands it over.
void family()
{
    part ("The whole family");
    const std::set<std::string> want { "vocal.strip", "vocal.mic-stage", "vocal.howl-guard", "vocal.pop-guard", "vocal.breath-gate", "vocal.de-esser", "vocal.leveller", "vocal.voice-eq",
                                       "vocal.exciter", "vocal.small-speaker", "vocal.tune", "vocal.harmony", "vocal.doubler", "vocal.register", "vocal.vocoder", "vocal.choir", "vocal.whisper", "vocal.robot" };
    std::set<std::string> ids, names;
    size_t mistakes = 0;
    for (const auto& d : registry().all())
    {
        ids.insert (d->info.id); names.insert (d->info.name);
        std::vector<bench::Problem> wrong; bench::checkInfo (d->info, wrong);
        for (const auto& w : wrong) std::printf ("      %s: %s\n", d->info.id.c_str(), w.text.c_str());
        mistakes += wrong.size();
    }
    yes ("registerVocal() adds the eighteen blocks and nothing else", ids == want && registry().all().size() == 18);
    between ("different names", (double) names.size(), 18, 18);
    between ("mistakes in descriptions and parameters", (double) mistakes, 0, 0);

    double again = -300.0, one = -300.0; std::string sick, long_, unsilent; double loudest = 0.0; long long allocations = 0; std::string which;
    for (const auto& d : registry().all())
    {
        const std::string& id = d->info.id;
        // Full scale: a square, noise, a sine, a constant, single impulses.
        for (double fs : { 44100.0, 48000.0, 192000.0 }) for (int kind = 0; kind < 5; ++kind)
        {
            if (fs > 48000.0 && kind > 1) continue;
            Sound x = silence (fs, 0.4); dsp::Noise noise (3);
            for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / fs; x[i] = kind == 0 ? (std::fmod (110.0 * t, 1.0) < 0.5 ? 1.0 : -1.0) : (kind == 1 ? noise.next() : (kind == 2 ? std::sin (2.0 * kPi * 1000.0 * t) : (kind == 3 || i % 4000 == 0 ? 1.0 : 0.0))); }
            Unit u (id, fs);
            const Two y = u.run (x, x);
            for (const Sound* s : { &y.l, &y.r }) for (double v : *s) if (! (std::abs (v) <= loudest)) { loudest = std::isfinite (v) ? std::abs (v) : 1.0e9; which = id; }
            allocations += u.allocations;
            if (db (rms (u.settle().run (silence (fs, 0.1)))) > -100.0) unsilent += " " + id;
        }
        // Prepared for another rate after some use: the same as a new one.
        {
            Unit used (id, 48000.0), fresh (id, 96000.0);
            const Sound a = scene (48000.0), b = scene (96000.0);
            used.run (a, scaled (a, -0.5));
            used.fx().prepare (96000.0, 4096);
            again = std::max (again, apart (used.run (b), fresh.run (b)));
        }
        {
            Unit p (id, 48000.0, 1), q (id, 48000.0, 64);
            const Sound x = scene (48000.0), side = scaled (x, 0.6);
            const Two a = p.run (x, side), b = q.run (x, side);
            one = std::max (one, std::max (apart (a.l, b.l), apart (a.r, b.r)));
        }
        // One bad sample must not silence a block for the rest of the evening.
        static const Sound sung = [] { const Sound s = vowel (48000.0, 0.7, {}); return join ({ s, s, s, s, s }); }();
        const double normal = db (rms (Unit (id, 48000.0).run (sung), 153600));
        for (float bad : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1.0e30f })
        {
            // As loud as it can get this is a click of +36 dBFS, which compressors and level
            // matches take a while to forget.
            Sound broken = sung; broken[4800] = bad;
            const double after = db (rms (Unit (id, 48000.0).run (broken), 153600));
            if (! (std::abs (after - normal) < 1.0)) { sick += text (" %s (%.1f dB)", id.c_str(), after - normal); break; }
        }
        // 60 dB down after tailSeconds(), at the defaults and at forty other settings.
        bench::Random random (77);
        for (int k = 0; k < 41; ++k)
        {
            const double fs = 48000.0;
            Unit u (id, fs);
            const auto values = k == 0 ? bench::defaults (d->info) : random.settings (d->info);
            for (size_t i = 0; i < values.size(); ++i) u.fx().setParameter ((int) i, values[i]);
            u.settle();
            const double told = u.fx().tailSeconds();
            Sound x = k % 2 == 0 ? atLevel (whiteNoise (19200, 5), -18.0) : sine (fs, 0.4, 440.0, 0.2);
            const size_t end = x.size(), quiet = end + (size_t) ((told + 0.03) * fs);
            x.resize (quiet + 24000, 0.0);
            const Two y = u.run (x, x);
            const auto level = [&] (size_t at) { return std::max (rms (y.l, at, at + 480), rms (y.r, at, at + 480)); };
            double top = 0.0, rest = 0.0, idle = 0.0;
            for (size_t i = 0; i < end; i += 480) top = std::max (top, level (i));
            for (size_t i = quiet; i < quiet + 9600; i += 480) rest = std::max (rest, level (i));
            for (size_t i = quiet + 14400; i + 480 <= y.l.size(); i += 480) idle = std::max (idle, level (i));   // a block may have a hiss of its own
            if (rest > std::max ({ 0.001 * top, 2.0 * idle, 1.0e-6 })) { long_ += text (" %s (setting %d: %.0f dB after %.2f s)", id.c_str(), k, db (rest / top), told); break; }
        }
    }
    between (text ("full scale at the defaults, four signals and a constant: loudest sample, dBFS (%s)", which.c_str()), db (loudest), -20.0, 12.0);
    between ("   allocations", (double) allocations, 0, 0);
    yes ("   silent after reset()" + unsilent, unsilent.empty());
    below ("prepare() for another rate after use, against a new block, dB", again, -200.0);
    below ("blocks of one sample against 64, two different sides, dB", one, -200.0);
    yes ("NaN, infinity and 1e30 for one sample: back to normal within 3 s" + sick, sick.empty());
    yes ("60 dB down after tailSeconds(), 41 settings each" + long_, long_.empty());
}

// Where an impulse comes out. Nothing in this part of the family looks ahead.
void latency()
{
    part ("Latency");
    for (const char* id : kIds)
    {
        const bool resampled = id == std::string ("vocal.mic-stage") || id == std::string ("vocal.exciter") || id == std::string ("vocal.strip");
        const bool speaker = id == std::string ("vocal.small-speaker");
        int late = 0; bool zero = true; std::string all;
        for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            Unit u (id, fs);
            zero = zero && u.fx().latencySamples() == 0;
            Sound x = silence (fs, 0.3);
            const auto at = (size_t) (0.1 * fs);
            x[at] = 0.25;
            const Sound y = u.run (x);
            double top = 0.0; for (double v : y) top = std::max (top, std::abs (v));
            size_t first = 0; while (first < y.size() && std::abs (y[first]) < 0.5 * top) ++first;
            const int here = (int) first - (int) at;
            all += text (" %d", here);
            // The bands of a small speaker need their time, whatever the rate.
            late = std::max (late, speaker ? (int) std::ceil (here * 48000.0 / fs) : here);
        }
        yes (text ("%s: reports 0 samples at 44.1, 48, 96 and 192 kHz", id), zero);
        between (text ("%s: half of the impulse is out after samples (%s )", id, all.c_str()), late, 0, speaker ? 26 : (resampled ? 6 : 0));
    }
}

// --- vocal.mic-stage ------------------------------------------------------------------------
void micStage()
{
    part ("Mic Stage");
    const double fs = 48000.0;
    Unit u ("vocal.mic-stage", fs);
    double worst = 0.0;
    for (int c = 0; c < 3; ++c) for (double gain : { 0.0, 20.0, 40.0 }) for (double drive : { 0.0, 100.0 })
    {
        u.set ({ { "character", c }, { "gain", gain }, { "drive", drive } });
        worst = std::max (worst, std::abs (gainAt (u, fs, 1000.0, -45.0 - gain - 0.3 * drive) - gain));
    }
    between ("small-signal gain is Gain, whatever Drive says: error, dB (18 points)", worst, 0, 0.1);

    // Second harmonic of (tanh (k v + b) - tanh b) / k / (1 - tanh^2 b) for a small
    // sine: the Taylor series gives tanh (b) k A / 2, k = 0.3 and b = 0.35.
    u.set ({ { "character", 2 }, { "gain", 0 }, { "drive", 0 } });
    const Harmonics soft = harmonics (u, fs, 1000.0, -15.0), loud = harmonics (u, fs, 1000.0, -5.0);
    about ("tube, -15 dBFS: second harmonic, dB", soft.h2, db (std::tanh (0.35) * 0.3 * fromDb (-15.0) / 2.0), 0.5);
    about ("tube, -15 dBFS: third harmonic, dB", soft.h3, -76.1, 1.5);
    about ("tube, -5 dBFS: second harmonic, dB", loud.h2, -31.0, 0.5);
    about ("tube, -5 dBFS: third harmonic, dB", loud.h3, -56.1, 1.5);
    below ("tube, -5 dBFS: DC", std::abs (loud.dc), 0.001);
    u.set ("drive", 50);
    const Harmonics driven = harmonics (u, fs, 1000.0, -30.0);
    about ("Drive 50 with 15 dB less input: second harmonic against Drive 0, dB", driven.h2 - soft.h2, 0.0, 0.3);
    about ("Drive 50 with 15 dB less input: third harmonic against Drive 0, dB", driven.h3 - soft.h3, 0.0, 0.3);

    u.set ({ { "character", 1 }, { "drive", 0 } });
    double last = 0.0;
    for (const auto& [hz, want] : { std::pair { 50.0, -40.2 }, { 100.0, -58.1 }, { 200.0, -76.1 } })
    {
        last = harmonics (u, fs, hz, 0.0).h3;
        about (text ("transformer, %.0f Hz at 0 dBFS: third harmonic, dB", hz), last, want, 1.5);
    }
    below ("transformer, 1 kHz at 0 dBFS: third harmonic, dB", harmonics (u, fs, 1000.0, 0.0).h3, -95.0);

    u.set ("character", 0);
    const Harmonics clean = harmonics (u, fs, 1000.0, 0.0);
    below ("clean, 0 dBFS: strongest harmonic, dB", std::max (clean.h2, clean.h3), -100.0);
    u.set ("gain", 24).settle();
    const Sound square = u.run (sine (fs, 0.5, 1000.0, 1.0));
    double top = 0.0; for (size_t i = 12000; i < square.size(); ++i) top = std::max (top, std::abs (square[i]));
    between ("clean, 24 dB too much: peak, dBFS", db (top), 11.5, 13.5);

    // Aliases. Without oversampling the last one would be near -30 dB.
    Unit d ("vocal.mic-stage", fs);
    below ("default, 1 kHz at -20 dBFS: strongest alias, dB", strangest (d, fs, 683, -20.0), -80.0);
    d.set ("drive", 60);
    below ("tube 18 dB into the stage, 3 kHz at -10 dBFS: strongest alias, dB", strangest (d, fs, 2053, -10.0), -80.0);
    d.set ({ { "character", 0 }, { "drive", 0 }, { "gain", 20 } });
    below ("clean, 11 dB over the bend, 3 kHz: strongest alias, dB", strangest (d, fs, 2053, 0.0), -60.0);

    // Second-order Butterworth at 100 Hz.
    Unit cut ("vocal.mic-stage", fs);
    cut.set ({ { "character", 0 }, { "lowCut", 100 } });
    for (double hz : { 50.0, 100.0, 200.0 })
        about (text ("Low Cut 100 Hz: gain at %.0f Hz, dB", hz), gainAt (cut, fs, hz, -30.0, 2.0), -10.0 * std::log10 (1.0 + std::pow (100.0 / hz, 4.0)) - 10.0 * std::log10 (1.0 + std::pow (5.0 / hz, 2.0)), 0.1);
    Unit inv ("vocal.mic-stage", fs);
    inv.set ({ { "character", 0 }, { "polarity", 1 } }).settle();
    Unit normal ("vocal.mic-stage", fs);
    normal.set ("character", 0).settle();
    const Sound x = scene (fs), a = inv.run (x), b = normal.run (x);
    below ("Polarity turns the wave over exactly, dB", apart (a, scaled (b, -1.0)), -120.0);
}

// --- vocal.pop-guard -------------------------------------------------------------------------
double butterworthCut (double hz, double corner, int order) { return -10.0 * std::log10 (1.0 + std::pow (corner / hz, 2.0 * order)); }
double lowBand (Sound x, double fs, double from, double to) { dsp::Biquad q; q.lowpass (fs, 150.0, 0.7071); filter (x, q); return db (rms (x, (size_t) (from * fs), (size_t) (to * fs))); }

void popGuard()
{
    part ("Pop Guard");
    const double fs = 48000.0;
    Unit u ("vocal.pop-guard", fs);
    u.set ("pop", 0);
    for (const auto& [hz, want] : { std::pair { 20.0, -43.53 }, { 50.0, -11.98 }, { 70.0, -3.01 }, { 82.41, -1.04 }, { 110.0, -0.12 } })
        about (text ("Low Cut 70 Hz, 24 dB per octave: gain at %.2f Hz, dB", hz), gainAt (u, fs, hz, -20.0, 2.0), want, 0.1);
    u.set ("slope", 0);
    about ("Low Cut 70 Hz, 12 dB per octave: gain at 35 Hz, dB", gainAt (u, fs, 35.0, -20.0, 2.0), butterworthCut (35.0, 70.0, 2), 0.1);

    // A cardioid at the distance r: sqrt (1 + (c / (4 pi f r))^2). The block has to undo
    // what is added on the way from 30 cm to 5 cm.
    u.set ({ { "slope", 1 }, { "distance", 5 }, { "lowCut", 20 } });
    const auto rise = [] (double hz, double metres) { return 10.0 * std::log10 (1.0 + std::pow (343.0 / (4.0 * kPi * hz * metres), 2.0)); };
    for (double hz : { 100.0, 200.0, 400.0, 1000.0 })
        about (text ("Distance 5 cm: gain at %.0f Hz, dB", hz), gainAt (u, fs, hz, -20.0, 1.0) - butterworthCut (hz, 20.0, 4), rise (hz, 0.30) - rise (hz, 0.05), 0.15);

    for (const auto& [hz, ms, least] : { std::tuple { 35.0, 25.0, 12.0 }, { 20.0, 40.0, 12.0 }, { 60.0, 15.0, 8.0 } })
    {
        const Sound x = join ({ silence (fs, 0.1), plosive (fs, 0.3, hz, ms), silence (fs, 0.2) });
        Unit on ("vocal.pop-guard", fs), off ("vocal.pop-guard", fs);
        on.set ({ { "lowCut", 20 }, { "pop", 80 } }).settle(); off.set ({ { "lowCut", 20 }, { "pop", 0 } }).settle();
        const double with = lowBand (on.run (x), fs, 0.1, 0.4), without = lowBand (off.run (x), fs, 0.1, 0.4);
        above (text ("a %.0f Hz thump: what the guard takes below 150 Hz, dB", hz), without - with, least);
        // How soon it notices.
        Unit watch ("vocal.pop-guard", fs, 1);
        watch.set ("lowCut", 20).settle();
        int found = -1;
        for (size_t i = 0; i < x.size() && found < 0; ++i) { float l = (float) x[i], r = l; watch.play (&l, &r, 1); if (watch.shows (1) > 0.0) found = (int) i; }
        between (text ("a %.0f Hz thump: found after ms", hz), found / 48.0 - 100.0, 0.0, 5.0);
    }

    // Pop Cut is where the low cut goes, Recovery how long it takes to come back.
    {
        const Sound x = join ({ silence (fs, 0.1), plosive (fs, 0.3, 35.0, 25.0), silence (fs, 1.2) });
        double kept[2] {}; int k = 0;
        for (const auto& [cut, back] : { std::pair { 120.0, 60.0 }, { 400.0, 300.0 } })
        {
            Unit w ("vocal.pop-guard", fs, 4);
            w.set ({ { "lowCut", 20 }, { "popCut", cut }, { "recovery", back } }).settle();
            std::vector<float> l = floats (x), r = l;
            double top = 0.0, high = -1.0, low = -1.0;
            for (size_t i = 0; i < l.size(); i += 4)
            {
                w.play (l.data() + i, r.data() + i, 4);
                top = std::max (top, w.shows (0));
                if (w.shows (1) > 0.9) high = (double) i / 48.0;                     // the last time
                if (high > 0.0 && low < 0.0 && w.shows (1) < 0.9 * std::exp (-1.0) && (double) i / 48.0 > high + 1.0) low = (double) i / 48.0;
            }
            about (text ("Pop Cut %.0f Hz: highest cutoff during a thump, Hz", cut), top, cut, 0.02 * cut);
            about (text ("Recovery %.0f ms: from 90 to 33 %% of the way back after ms", back), low - high, back, 0.05 * back);
            kept[k++] = lowBand (Sound (l.begin(), l.end()), fs, 0.1, 0.4);
        }
        above ("Pop Cut 400 Hz against 120 Hz: more of the thump goes, dB", kept[0] - kept[1], 1.5);
    }

    int alarms = 0, cases = 0;
    const auto listen = [&] (const Sound& x)
    {
        Unit w ("vocal.pop-guard", fs);
        w.set ("lowCut", 20).settle();
        ++cases;
        bool rang = false;
        std::vector<float> l = floats (x), r = l;
        for (size_t i = 0; i + 64 <= l.size(); i += 64) { w.play (l.data() + i, r.data() + i, 64); rang = rang || w.shows (1) > 0.0; }
        if (rang) ++alarms;
    };
    for (const auto& name : vowelNames()) for (double hz : { 82.4, 110.0, 165.0, 220.0, 330.0 })
    {
        Vowel v; v.name = name; v.hz = hz; v.jitter = 0.005; v.vibratoCents = 30.0; v.shimmer = 0.0;
        listen (join ({ silence (fs, 0.1), faded (vowel (fs, 1.0, v), fs, 3.0) }));
    }
    for (double hz : { 73.4, 82.4, 110.0, 196.0, 330.0 }) for (double pick : { 0.08, 0.18, 0.35 }) listen (join ({ silence (fs, 0.1), string (fs, 1.0, hz, -18.0, pick) }));
    between (text ("false alarms on %d vowels and guitar strings", cases), alarms, 0, 0);

    // A low B looks like a thump. After 150 ms the block has to understand.
    const Sound low = join ({ silence (fs, 0.1), string (fs, 1.0, 30.87, -18.0, 0.18) });
    Unit all ("vocal.pop-guard", fs), none ("vocal.pop-guard", fs);
    all.set ({ { "lowCut", 20 }, { "pop", 100 } }).settle(); none.set ({ { "lowCut", 20 }, { "pop", 0 } }).settle();
    const Sound a = all.run (low), b = none.run (low);
    about ("the low B of a bass, 0.4 to 0.6 s after the stroke, against Pop 0, dB", change (a, b, fs, 0.5, 0.7), 0.0, 0.5);

    // A voice close to a directional microphone has its lows lifted by up to 20 dB. With
    // Distance set to where the mouth is, a deep note is still no thump.
    alarms = cases = 0;
    for (double cm : { 10.0, 3.0 }) for (const auto& name : vowelNames()) for (double hz : { 75.0, 98.0, 147.0 })
    {
        Vowel v; v.name = name; v.hz = hz; v.vibratoCents = 20.0;
        Sound x = join ({ silence (fs, 0.1), faded (vowel (fs, 0.6, v), fs, 3.0) });
        // (s + w1) / (s + w2) with w = c / (2 r), trapezoidal rule.
        const double w1 = 343.0 / (0.02 * cm), w2 = 343.0 / 0.6, h = 0.5 / fs, n = 1.0 / (1.0 + w2 * h);
        double z = 0.0;
        for (double& s : x) { const double y = (1.0 + w1 * h) * n * s + z; z = (w1 * h - 1.0) * n * s - (w2 * h - 1.0) * n * y; s = y; }
        x = scaled (x, fromDb (-18.0) / rms (x, 4800));
        Unit w ("vocal.pop-guard", fs);
        w.set ({ { "lowCut", 20 }, { "distance", cm } }).settle();
        std::vector<float> l = floats (x), r = l; bool rang = false;
        for (size_t i = 0; i + 64 <= l.size(); i += 64) { w.play (l.data() + i, r.data() + i, 64); rang = rang || w.shows (1) > 0.0; }
        ++cases; alarms += rang;
    }
    between (text ("false alarms on %d vowels 3 and 10 cm from the microphone, Distance set", cases), alarms, 0, 0);

    // Low Cut turned from end to end in 20 ms under a sine.
    {
        Unit z ("vocal.pop-guard", fs, 48);
        z.set ({ { "lowCut", 20 }, { "pop", 0 } }).settle();
        const Sound x = sine (fs, 1.4, 1000.0, 0.25);
        std::vector<float> l = floats (x), r = l;
        for (int i = 0; i < (int) l.size() / 48; ++i)
        {
            if (i >= 700 && i <= 720) z.set ("lowCut", 20.0 * std::pow (12.5, (i - 700) / 20.0));
            z.play (l.data() + i * 48, r.data() + i * 48, 48);
        }
        const auto p = powers (Sound (l.begin(), l.end()), 9600, 32768);
        double worst = 0.0; const double bin = fs / 32768.0;
        for (size_t k = 8; k < p.size(); ++k) if (std::abs ((double) k * bin - 1000.0) > 100.0) worst = std::max (worst, (double) p[k]);
        below ("Low Cut moved from 20 to 250 Hz in 20 ms: strongest line beside the tone, dB", 10.0 * std::log10 (worst / (0.25 * 0.25)), -70.0);
        // The same while it moves: everything above 3 kHz together, 43 ms around the sweep.
        const auto q = powers (Sound (l.begin(), l.end()), 33600 + 480 - 1024, 2048);
        below ("the same during the sweep: all above 3 kHz together, dB", bandDb (q, fs, 3000.0, 24000.0) - db (0.25), -100.0);
    }
}

// --- vocal.breath-gate ------------------------------------------------------------------------
void breathKeeper()
{
    part ("Breath Keeper");
    const double fs = 48000.0;
    Unit u ("vocal.breath-gate", fs);
    u.set ({ { "breath", 0 }, { "hold", 0 } });
    // Threshold -52, ratio 3, knee 6 dB, range 20 dB.
    for (const auto& [in, want] : { std::pair { -46.0, 0.0 }, { -52.0, -1.5 }, { -54.0, -4.17 }, { -58.0, -12.0 }, { -62.0, -20.0 }, { -70.0, -20.0 } })
        about (text ("static curve: gain at %.0f dBFS rms, dB", in), gainAt (u, fs, 500.0, in + 3.01, 2.0), want, 0.6);

    // The scene: two vowels, a breath between them, a quiet room.
    const auto held = [&] (const char* name) { Vowel v; v.name = name; v.jitter = 0.005; v.shimmer = 0.0; v.vibratoCents = 20.0; return faded (vowel (fs, 0.8, v), fs, 15.0); };
    Sound x = atLevel (whiteNoise ((size_t) (4 * fs), 8), -65.0);
    mix (x, held ("e"), 9600); mix (x, breath (fs, 0.5, -42.0), 52800); mix (x, held ("a"), 81600);
    Unit d ("vocal.breath-gate", fs);
    const Sound y = d.run (x);
    between ("scene: change of the breath, dB", change (y, x, fs, 1.1, 1.6), -13.0, -10.0);
    about ("scene: change of the first vowel, dB", change (y, x, fs, 0.3, 0.95), 0.0, 0.1);
    about ("scene: change of the second vowel, dB", change (y, x, fs, 1.75, 2.4), 0.0, 0.1);
    about ("scene: first 20 ms of the second vowel, dB", change (y, x, fs, 1.7, 1.72), 0.0, 0.5);
    about ("scene: the room one second later, dB", change (y, x, fs, 3.5, 4.0), -20.0, 0.5);
    Unit keep ("vocal.breath-gate", fs);
    keep.set ("breath", 0);
    about ("scene, Breath 0: the breath stays, dB", change (keep.run (x), x, fs, 1.2, 1.5), 0.0, 0.5);

    // Sounds that are no breath.
    double most = 0.0;
    const auto listen = [&] (const Sound& s)
    {
        Unit w ("vocal.breath-gate", fs);
        w.set ("threshold", -70).settle();
        std::vector<float> l = floats (s), r = l;
        for (size_t i = 0; i + 64 <= l.size(); i += 64) { w.play (l.data() + i, r.data() + i, 64); if (i > 2400) most = std::max (most, w.shows (1)); }
    };
    for (const auto& name : vowelNames()) for (double level : { -18.0, -34.0 })
    {
        Vowel v; v.name = name; v.hz = 200.0; v.jitter = 0.005; v.shimmer = 0.0;
        Vowel soft = v; soft.level = level;
        listen (join ({ faded (vowel (fs, 0.5, v), fs, 5.0), faded (vowel (fs, 0.7, soft), fs, 5.0) }));
    }
    for (bool sharp : { true, false }) for (double level : { -26.0, -34.0 }) { Vowel v; v.hz = 200.0; const Sound a = vowel (fs, 0.5, v); listen (join ({ a, sibilant (fs, 0.2, sharp, level), a })); }
    for (double hz : { 41.2, 82.4, 196.0, 329.6, 659.0 }) listen (string (fs, 3.0, hz, -24.0, 0.12));
    below ("ten vowels, four sibilants, five strings: largest breath weight", most, 0.05);

    // One-pole times on the dB value.
    Unit t ("vocal.breath-gate", fs, 16);
    t.set ({ { "breath", 0 }, { "hold", 0 } }).settle();
    const auto step = [&] (double fromLevel, double toLevel)
    {
        Sound s = join ({ sine (fs, 1.5, 500.0, fromDb (fromLevel + 3.01)), sine (fs, 1.5, 500.0, fromDb (toLevel + 3.01)) });
        std::vector<float> l = floats (s), r = l;
        std::vector<double> path;
        for (size_t i = 0; i < l.size(); i += 16) { t.play (l.data() + i, r.data() + i, 16); if (i >= 72000) path.push_back (t.shows (0)); }
        return path;
    };
    const auto closing = step (-12.0, -70.0);
    double at63 = 0.0; while (at63 < (double) closing.size() && closing[(size_t) at63] < 0.632 * 20.0) at63 += 1.0;
    // 120 ms, and the 3 ms detector first has to fall by the 40 dB to the threshold: 3 ms * ln (10^4).
    about ("release: 63 % of 20 dB after ms", at63 * 16.0 / 48.0, 120.0 + 3.0 * std::log (1.0e4), 0.15 * 148.0);
    const auto opening = step (-70.0, -18.0);
    below ("attack: reduction left 4 ms after the voice starts, dB", opening[(size_t) (4.0 * 48.0 / 16.0)], 2.0);

    // Hold keeps the gain up for its time.
    Unit h ("vocal.breath-gate", fs, 16);
    h.set ({ { "breath", 0 }, { "hold", 200 } }).settle();
    {
        Sound s = join ({ sine (fs, 1.0, 500.0, 0.2), silence (fs, 0.6) });
        std::vector<float> l = floats (s), r = l;
        double began = -1.0;
        for (size_t i = 0; i < l.size(); i += 16) { h.play (l.data() + i, r.data() + i, 16); if (began < 0.0 && i > 48000 && h.shows (0) > 0.5) began = (double) i / 48.0 - 1000.0; }
        between ("Hold 200 ms: the gain starts to fall after ms", began, 200.0, 240.0);
    }
    Unit floor ("vocal.breath-gate", fs);
    floor.set ("range", 60).settle();
    const Sound hush = atLevel (whiteNoise ((size_t) (3 * fs), 4), -90.0);
    about ("Range 60 dB on noise of -90 dBFS, dB", change (floor.run (hush), hush, fs, 2.0, 3.0), -60.0, 0.5);
}

// --- vocal.de-esser -----------------------------------------------------------------------------
void sibilanceTamer()
{
    part ("Sibilance Tamer");
    const double fs = 48000.0;
    Vowel a; a.hz = 120.0; a.jitter = 0.005; a.shimmer = 0.0; a.vibratoCents = 20.0;
    const Sound v = vowel (fs, 0.5, a);
    for (int wide : { 0, 1 }) for (bool sharp : { true, false })
    {
        const Sound x = join ({ v, sibilant (fs, 0.2, sharp, -24.0), v });
        Unit u ("vocal.de-esser", fs);
        u.set ("mode", wide).settle();
        const Sound y = u.run (x);
        const double here = change (y, x, fs, 0.52, 0.7);
        about (text ("%s, /%s/: change, dB", wide ? "Wide" : "Split", sharp ? "s" : "sh"), here, wide ? -8.0 : (sharp ? -7.0 : -3.65), sharp ? 0.7 : 0.8);
        about (text ("%s, /%s/: change of the vowel before it, dB", wide ? "Wide" : "Split", sharp ? "s" : "sh"), change (y, x, fs, 0.05, 0.49), 0.0, 0.05);
        const Sound quiet = scaled (x, 0.1);
        about (text ("%s, /%s/: the same 20 dB lower, difference in dB", wide ? "Wide" : "Split", sharp ? "s" : "sh"), change (u.settle().run (quiet), quiet, fs, 0.52, 0.7) - here, 0.0, 0.1);
    }

    // Where the reduction happens: octaves of a sibilant and of what sounds with it.
    {
        const Sound x = join ({ v, sibilant (fs, 0.6, true, -24.0) });
        Unit u ("vocal.de-esser", fs);
        const auto in = powers (x, 26400, 16384), out = powers (u.run (x), 26400, 16384);
        between ("Split, /s/: change between 5 and 9 kHz, dB", bandDb (out, fs, 5000.0, 9000.0) - bandDb (in, fs, 5000.0, 9000.0), -8.0, -6.3);
        about ("Split, /s/: change below 2 kHz, dB", bandDb (out, fs, 100.0, 2000.0) - bandDb (in, fs, 100.0, 2000.0), 0.0, 0.35);
    }
    double worst = 0.0;
    for (const auto& name : vowelNames()) for (double hz : { 110.0, 220.0, 440.0 })
    {
        Vowel w; w.name = name; w.hz = hz; w.tract = hz > 250.0 ? 1.17 : 1.0;
        const Sound x = vowel (fs, 0.6, w);
        Unit u ("vocal.de-esser", fs);
        worst = std::max (worst, std::abs (change (u.run (x), x, fs, 0.05, 0.6)));
    }
    below ("fifteen vowels: largest change, dB", worst, 0.05);

    // The shelf by itself: a 9 kHz tone holds the reduction at 8 dB, small tones measure
    // it. Second-order shelf of -8 dB, Q 0.7071, around 4.4 kHz, with the bend of the
    // bilinear transform: |H|^2 = G (1 + G' r^4) / (1 + r^4 / G') in w = tan (f) / tan (f0).
    {
        Sound x = sine (fs, 1.0, 9000.0, 0.1);
        const std::pair<double, double> want[] { { 1000.0, -0.02 }, { 3000.0, -1.45 }, { 4400.0, -4.0 }, { 6000.0, -6.24 }, { 12000.0, -7.93 } };
        for (const auto& w : want) mix (x, sine (fs, 1.0, w.first, 0.001));
        Unit u ("vocal.de-esser", fs);
        const Sound y = u.run (x);
        for (const auto& [hz, gain] : want) about (text ("shelf at 8 dB: gain at %.0f Hz, dB", hz), toneDb (y, fs, hz, 24000, 24000) + 60.0, gain, 0.25);
    }
    // The threshold: a 9 kHz tone and one of 500 Hz. The detector's Butterworth high-pass
    // leaves 1 / (1 + (tan (pi 5.5 / 48) / tan (pi 9 / 48))^4) of the power of the first.
    {
        const double pass = 1.0 / (1.0 + std::pow (std::tan (kPi * 5.5 / 48.0) / std::tan (kPi * 9.0 / 48.0), 4.0));
        for (double under : { 12.0, 9.0, 6.0 })
        {
            Unit u ("vocal.de-esser", fs);
            Sound x = sine (fs, 0.5, 500.0, 0.2); mix (x, sine (fs, 0.5, 9000.0, 0.2 * fromDb (-under)));
            u.run (x);
            const double p = std::pow (10.0, -0.1 * under), highs = 10.0 * std::log10 (p * pass / (1.0 + p));
            about (text ("highs %.0f dB below the lows, threshold -12 dB: reduction, dB", under), u.shows (0), std::max (0.0, highs + 12.0), 0.35);
        }
    }
    // Speed on a sibilant after a vowel, and after its end.
    {
        const Sound x = join ({ Sound (v.begin(), v.begin() + 4800), sibilant (fs, 0.3, true, -24.0), v });
        Unit u ("vocal.de-esser", fs, 4);
        std::vector<float> l = floats (x), r = l;
        double on = -1.0, off = -1.0;
        for (size_t i = 0; i < l.size(); i += 4)
        {
            u.play (l.data() + i, r.data() + i, 4);
            if (on < 0.0 && u.shows (0) > 7.2) on = (double) i / 48.0 - 100.0;
            if (off < 0.0 && i > 19200 && u.shows (0) < 8.0 * std::exp (-1.0)) off = (double) i / 48.0 - 400.0;
        }
        between ("/s/ after a vowel: 90 % of the reduction after ms", on, 0.5, 5.0);
        between ("after /s/: the reduction has fallen to 37 % after ms (Release 25)", off, 25.0, 36.0);
    }
    const auto phrase = bench::guitarPhrase (fs);
    const Sound guitar (phrase.begin(), phrase.end());
    Unit g ("vocal.de-esser", fs), off ("vocal.de-esser", fs);
    off.set ("amount", 0).settle();
    {
        // Only the noise of the pick, out of silence, counts as a consonant for a moment.
        Sound d = g.run (guitar);
        for (size_t i = 0; i < d.size(); ++i) d[i] -= guitar[i];
        below ("guitar phrase: energy of the change against the phrase, dB", db (rms (d)) - db (rms (guitar)), -45.0);
        below ("guitar phrase: the same from 20 ms after the first stroke on, dB", db (rms (d, 1440)) - db (rms (guitar, 1440)), -50.0);
    }
    below ("Amount 0: output against input, dB", apart (off.run (scene (fs)), scene (fs)), -140.0);

    // Listen.
    const Sound x = join ({ v, sibilant (fs, 0.2, true, -24.0), v });
    Unit plain ("vocal.de-esser", fs), taken ("vocal.de-esser", fs), ear ("vocal.de-esser", fs);
    taken.set ("listen", 2).settle(); ear.set ("listen", 1).settle();
    Sound sum = plain.run (x); mix (sum, taken.run (x));
    below ("Removed plus output against the input, dB", apart (sum, x), -120.0);
    const auto heard = powers (ear.run (x), 26400, 4096), whole = powers (x, 26400, 4096);
    about ("Detector: 7 to 9 kHz passes, dB", bandDb (heard, fs, 7000.0, 9000.0) - bandDb (whole, fs, 7000.0, 9000.0), -0.8, 0.5);
}

// --- vocal.leveller ---------------------------------------------------------------------------------
struct Curve { double threshold, ratio, knee; };
double taken (const Curve& c, double level)
{
    const double over = level - c.threshold;
    if (over < -c.knee / 2) return 0.0;
    if (over <= c.knee / 2) return (1.0 - 1.0 / c.ratio) * std::pow (over + c.knee / 2, 2.0) / (2.0 * c.knee);
    return (1.0 - 1.0 / c.ratio) * over;
}
void steadyVoice()
{
    part ("Steady Voice");
    const double fs = 48000.0;
    Unit u ("vocal.leveller", fs);
    for (const auto& [in, want] : { std::pair { -40.0, -35.33 }, { -30.0, -25.33 }, { -24.0, -20.53 }, { -18.0, -18.0 }, { -12.0, -16.03 }, { -6.0, -15.34 } })
        about (text ("static curve: %.0f dBFS rms becomes, dBFS", in), in + gainAt (u, fs, 500.0, in + 3.01, 5.0), want, 0.2);
    u.set ("amount", 100);
    for (const auto& [in, want] : { std::pair { -40.0, -26.17 }, { -30.0, -22.0 }, { -18.0, -18.0 }, { -6.0, -15.34 } })
        about (text ("Amount 100: %.0f dBFS rms becomes, dBFS", in), in + gainAt (u, fs, 500.0, in + 3.01, 5.0), want, 0.2);
    u.set ({ { "amount", 50 }, { "autoGain", 0 } });
    about ("Auto Gain off: -40 dBFS stays, dB", gainAt (u, fs, 500.0, -37.0, 2.0), 0.0, 0.1);

    // Release of the phrase stage: the mean of two exponentials, 80 and 900 ms. After
    // half a second only the slow one is left; its line back to the start gives its
    // share, and what lies above that line is the quick one.
    for (double faster : { 1.0, 2.0 })
    {
        Unit r ("vocal.leveller", fs, 16);
        r.set ({ { "peaks", 0 }, { "speed", 100.0 * faster } }).settle();
        std::vector<float> l = floats (join ({ sine (fs, 4.0, 500.0, fromDb (-9.0)), sine (fs, 1.5, 500.0, fromDb (-47.0)) })), q = l;
        std::vector<double> path;
        for (size_t i = 0; i < l.size(); i += 16) { r.play (l.data() + i, q.data() + i, 16); if (i >= 192000 - 16) path.push_back (r.shows (1)); }
        const auto at = [&] (double ms) { return path[(size_t) (3.0 * ms)]; };
        const double slow = 700.0 / faster / std::log (at (500.0) / at (500.0 + 700.0 / faster));
        const auto line = [&] (double ms) { return at (500.0) * std::exp ((500.0 - ms) / slow); };
        const double t1 = 50.0, t2 = 50.0 + 100.0 / faster, quick = (t2 - t1) / std::log ((at (t1) - line (t1)) / (at (t2) - line (t2)));
        // The sound does what the display says. Auto Gain is 4.67 dB here.
        double off = 0.0;
        for (int ms : { 60, 150, 400, 900 })
        {
            const auto middle = (size_t) (192000 + 48 * ms);
            const double heard = toneDb (Sound (l.begin(), l.end()), fs, 500.0, middle - 480, 960) + 47.0;
            off = std::max (off, std::abs (heard - (4.667 - at (ms))));
        }
        below (text ("Speed %.0f: gain of the sound against the display during the release, dB", 100.0 * faster), off, 0.1);
        about (text ("Speed %.0f: long release of the phrase stage, ms", 100.0 * faster), slow, 900.0 / faster, 30.0 / faster);
        about (text ("Speed %.0f: short release of the phrase stage, ms", 100.0 * faster), quick, 80.0 / faster, 6.0 / faster);
        // The detector needs 10 ms * ln (dB to the knee) or so before anything falls: about 25 ms.
        about (text ("Speed %.0f: part of the reduction that goes slowly", 100.0 * faster), line (25.0) / at (0.0), 0.5, 0.03);
        if (faster == 1.0) for (const auto& [ms, left] : { std::pair { 100.0, 0.59 }, { 300.0, 0.37 }, { 900.0, 0.184 } })
            about (text ("Speed 100: part of the reduction left after %.0f ms", ms), at (25.0 + ms) / at (0.0), left, 0.05);
    }

    // Stage 1: 10 ms at 0 dBFS peak inside a quiet tone, threshold -8 dBFS, 5 : 1.
    {
        Unit s ("vocal.leveller", fs, 1);
        s.set ("amount", 0).settle();
        Sound x = sine (fs, 0.6, 1000.0, fromDb (-18.0));
        for (size_t i = 14400; i < 14880; ++i) x[i] *= fromDb (18.0);
        double top = 0.0; std::vector<double> path;
        for (size_t i = 0; i < x.size(); ++i) { float l = (float) x[i], r = l; s.play (&l, &r, 1); path.push_back (s.shows (0)); if (i < 14880) top = std::max (top, path.back()); }
        about ("a syllable of 0 dBFS: largest reduction, dB", top, taken ({ -8.0, 5.0, 4.0 }, 0.0), 0.6);
        size_t i = 14400; while (path[i] < 0.9 * 6.4) ++i;
        between ("a syllable of 0 dBFS: 90 % of it after ms", (double) (i - 14400) / 48.0, 1.8, 2.6);
        size_t k = 14880; while (path[k] > top * std::exp (-1.0)) ++k;
        // 60 ms, after the peak follower of 10 ms has fallen the 10 dB to the bottom of the knee.
        about ("after the syllable: down to 37 % after ms", (double) (k - 14880) / 48.0, 60.0 + 5.0, 12.0);
    }

    // Syllables between -30 and -10 dBFS.
    {
        Sound x; std::vector<std::pair<double, double>> places;
        for (int k = 0; k < 11; ++k)
        {
            Vowel v; v.name = vowelNames()[(size_t) (k % 5)]; v.hz = 120.0 + 12.0 * (k % 4); v.level = -30.0 + 20.0 * ((k * 4) % 11) / 10.0; v.vibratoCents = 20.0; v.seed = 77u + (uint32_t) k;
            const double at = (double) x.size() / fs;
            const Sound s = faded (vowel (fs, 0.6, v), fs, 10.0); x.insert (x.end(), s.begin(), s.end());
            places.push_back ({ at + 0.3, at + 0.55 });
        }
        Unit s ("vocal.leveller", fs);
        const Sound y = s.run (x);
        const auto spread = [&] (const Sound& z) { double lo = 1.0e9, hi = -1.0e9; for (const auto& [from, to] : places) { const double e = db (rms (z, (size_t) (from * fs), (size_t) (to * fs))); lo = std::min (lo, e); hi = std::max (hi, e); } return hi - lo; };
        about ("a phrase: loudest against softest syllable before, dB", spread (x), 20.0, 0.7);
        between ("a phrase: loudest against softest syllable after, dB", spread (y), 8.0, 13.0);
    }
    Unit off ("vocal.leveller", fs);
    off.set ({ { "amount", 0 }, { "peaks", 0 } }).settle();
    below ("Amount 0 and Peaks 0: output against input, dB", apart (off.run (scene (fs)), scene (fs)), -140.0);
    // Detector Low Cut: 41 Hz sits 15 dB down a second-order cut at 100 Hz.
    Unit bass ("vocal.leveller", fs);
    bass.set ({ { "scLow", 20 }, { "autoGain", 0 } });
    const double full = gainAt (bass, fs, 41.2, -9.0, 5.0);
    bass.set ("scLow", 100);
    const double thin = gainAt (bass, fs, 41.2, -9.0, 5.0);
    about ("low E of a bass at -12 dBFS, detector from 20 Hz: gain, dB", full, -taken ({ -25.0, 3.0, 10.0 }, -12.1), 0.6);
    about ("low E of a bass at -12 dBFS, detector from 100 Hz: gain, dB", thin, -taken ({ -25.0, 3.0, 10.0 }, -12.0 + butterworthCut (41.2, 100.0, 2)), 0.6);
}

// --- vocal.voice-eq -------------------------------------------------------------------------------------
double airGain (double hz, double corner, double top) { const double g = fromDb (top); return 10.0 * std::log10 ((g * g * hz * hz + corner * corner) / (hz * hz + corner * corner)); }
void voiceShaper()
{
    part ("Voice Shaper");
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (double corner : { 16000.0, 40000.0 })
        {
            Unit u ("vocal.voice-eq", fs);
            u.set ({ { "air", 6 }, { "airFreq", corner } });
            double worst = 0.0;
            for (double hz : { 1000.0, 5000.0, 10000.0, 15000.0, 20000.0 }) worst = std::max (worst, std::abs (gainAt (u, fs, hz, -40.0, 0.3) - airGain (hz, corner, 6.0)));
            below (text ("Air +6 dB at %.0f kHz, %.1f kHz rate: largest error up to 20 kHz, dB", corner / 1000.0, fs / 1000.0), worst, fs == 48000.0 ? 0.25 : 0.5);
        }
    const double fs = 48000.0;
    Unit plain ("vocal.voice-eq", fs);
    for (double d : { 6.0, -6.0 })
        for (const auto& [band, hz, want] : { std::tuple { "body", 160.0, 0.5 }, { "mud", 350.0, 1.0 }, { "presence", 3500.0, 1.0 } })
        {
            Unit u ("vocal.voice-eq", fs);
            u.set (band, d);
            about (text ("%s %+.0f dB: gain at its frequency, dB", band, d), gainAt (u, fs, hz, -30.0, 1.0), want * d, 0.1);
        }
    // A bell of Q 1.2 at +6 dB: |H|^2 = (d^2 + (A / Q)^2) / (d^2 + (1 / (A Q))^2), d = f / f0 - f0 / f.
    Unit mud ("vocal.voice-eq", fs);
    mud.set ("mud", 6);
    const double d = 0.5 - 2.0, a = fromDb (3.0);
    about ("mud +6 dB: gain an octave above, dB", gainAt (mud, fs, 700.0, -30.0, 1.0), 10.0 * std::log10 ((d * d + std::pow (a / 1.2, 2.0)) / (d * d + std::pow (1.0 / (a * 1.2), 2.0))), 0.1);
    below ("flat: output against input, dB", apart (plain.run (scene (fs)), scene (fs)), -140.0);
    Unit cut ("vocal.voice-eq", fs);
    cut.set ("lowCut", 70);
    for (double hz : { 35.0, 70.0, 110.0 }) about (text ("Low Cut 70 Hz: gain at %.0f Hz, dB", hz), gainAt (cut, fs, hz, -20.0, 2.0), butterworthCut (hz, 70.0, 4), 0.1);
    // A band that goes back to 0 dB falls asleep without a click.
    {
        Unit u ("vocal.voice-eq", fs, 48);
        u.set ("body", 12).settle();
        const Sound x = sine (fs, 2.0, 150.0, 0.1);
        std::vector<float> l = floats (x), r = l;
        for (size_t i = 0; i < l.size(); i += 48) { if (i == 24000) u.set ("body", 0); u.play (l.data() + i, r.data() + i, 48); }
        below ("Body back at 0 dB: output against input a second later, dB", apart (Sound (l.begin(), l.end()), x, 72000), -140.0);
        Sound y (l.begin(), l.end());
        const auto p = powers (y, 20000, 16384);
        below ("Body from 12 to 0 dB in one step: what is heard above 1 kHz, dB", bandDb (p, fs, 1000.0, 24000.0) + 20.0, -65.0);
    }
}

// --- vocal.exciter ------------------------------------------------------------------------------------------
void sheen()
{
    part ("Sheen");
    const double fs = 48000.0;
    Unit u ("vocal.exciter", fs);
    u.set ({ { "amount", 100 }, { "texture", -100 }, { "hissGuard", 0 } });
    const auto lines = [&] (double hz, double level) { u.settle(); const Sound y = u.run (sine (fs, 1.5, hz, fromDb (level))); const double a = toneDb (y, fs, hz, 24000, 48000);
                                                       return std::pair { toneDb (y, fs, 2.0 * hz, 24000, 48000) - a, toneDb (y, fs, 3.0 * hz, 24000, 48000) - a }; };
    // Band filters 0.898 and 0.979, the factor 0.5 and a high-pass of 0.992 at 10 kHz.
    const auto even = lines (5000.0, -20.0);
    about ("Texture -100, 5 kHz: second harmonic, dB", even.first, -7.2, 0.5);
    below ("Texture -100, 5 kHz: third harmonic, dB", even.second, -60.0);
    about ("the same 20 dB lower: second harmonic, difference in dB", lines (5000.0, -40.0).first - even.first, 0.0, 0.3);
    about ("Texture -100, 1 kHz: second harmonic, dB", lines (1000.0, -20.0).first, -38.1, 1.5);
    u.set ("texture", 100);
    const auto odd = lines (5000.0, -20.0);
    about ("Texture 100, 5 kHz: third harmonic, dB", odd.second, -7.1, 0.5);
    below ("Texture 100, 5 kHz: second harmonic, dB", odd.first, -60.0);

    below ("5 kHz at -6 dBFS: strongest line that is no harmonic, dB", strangest (u, fs, 3413, -6.0), -80.0);
    {
        // The level s it goes by comes from a mean square of 5 ms. The second harmonic of
        // s (2 (b / s)^2 - 1) is b^2 / s, and 5 ms after a tone has grown by 20 dB the level
        // is sqrt (1 - 1 / e) = 0.795 of the new one: the harmonic is 1.26 times too strong.
        Unit g ("vocal.exciter", fs);
        g.set ({ { "amount", 100 }, { "texture", -100 }, { "hissGuard", 0 }, { "listen", 1 } }).settle();
        Sound x = sine (fs, 1.0, 5000.0, 0.01);
        for (size_t i = 24000; i < x.size(); ++i) x[i] *= 10.0;
        const Sound y = g.run (x);
        about ("5 ms after a step of 20 dB: size of the second harmonic", std::abs (tone (y, fs, 10000.0, 24000 + 240 - 48 + 4, 96)) / std::abs (tone (y, fs, 10000.0, 40000, 4800)), 1.0 / 0.795, 0.06);
    }

    const Sound s = join ({ silence (fs, 0.1), sibilant (fs, 0.5, true, -24.0) });
    const auto added = [&] (double guard) { Unit g ("vocal.exciter", fs); g.set ({ { "amount", 100 }, { "hissGuard", guard } }).settle(); Sound d = g.run (s); for (size_t i = 0; i < d.size(); ++i) d[i] -= s[i]; return db (rms (d, 7200)) - db (rms (s, 7200)); };
    below ("/s/ with Hiss Guard 100: what is added, dB against /s/", added (100.0), -25.0);
    above ("/s/ with Hiss Guard 0: what is added, dB against /s/", added (0.0), -20.0);
    Unit off ("vocal.exciter", fs), alone ("vocal.exciter", fs), whole ("vocal.exciter", fs);
    off.set ("amount", 0).settle(); alone.set ("listen", 1).settle();
    const Sound x = scene (fs);
    below ("Amount 0: output against input, dB", apart (off.run (x), x), -140.0);
    Sound sum = alone.run (x); mix (sum, x);
    below ("Listen plus input against the output, dB", apart (sum, whole.run (x)), -120.0);
}

// --- vocal.howl-guard -----------------------------------------------------------------------------------------
// A loudspeaker (120 Hz to 9 kHz) in a random room, scaled so that a loop gain of
// 0 dB is just the edge. The nearest path takes 8 ms.
struct Room { std::vector<std::pair<int, double>> taps; };
Room room (uint32_t seed)
{
    const double fs = 48000.0;
    dsp::Noise random (seed);
    Room r { { { 384, 1.0 } } };
    for (int i = 0; i < 60; ++i)
    {
        const int t = 384 + (int) std::floor ((random.next() * 0.5 + 0.5) * 11000.0);
        r.taps.push_back ({ t, 0.5 * random.next() * std::exp (-6.9 * t / fs / 0.35) });
    }
    const int n = 131072;
    std::vector<Complex> h ((size_t) n);
    for (const auto& [t, a] : r.taps) h[(size_t) t] += a;
    bench::Fft::of (n).forward (h);
    dsp::Biquad lo, hi; lo.highpass (fs, 120.0, 0.707); hi.lowpass (fs, 9000.0, 0.707);
    double top = 0.0;
    for (int k = 1; k < n / 2; ++k) { const double f = k * fs / n; top = std::max (top, std::abs (h[(size_t) k]) * lo.magnitude (fs, f) * hi.magnitude (fs, f)); }
    for (auto& [t, a] : r.taps) a /= top;
    return r;
}
struct Loop { Sound out; double firstNotch = -1.0, levelThen = -200.0, heardFrom = -1.0; };
// `gain` in dB over seconds. The amplifier clips softly at 0 dBFS.
Loop playInRoom (const Room& r, const std::function<double (double)>& gain, double seconds, Unit* guard, const Sound& source)
{
    constexpr int block = 64, size = 16384;
    const double fs = 48000.0;
    dsp::Biquad lo, hi; lo.highpass (fs, 120.0, 0.707); hi.lowpass (fs, 9000.0, 0.707);
    std::vector<double> air ((size_t) size, 0.0);
    size_t w = 0;
    Loop result;
    const auto count = (size_t) (seconds * fs);
    result.out.reserve (count);
    std::vector<float> l ((size_t) block), q ((size_t) block);
    for (size_t at = 0; at < count; at += block)
    {
        for (int i = 0; i < block; ++i)
        {
            double back = 0.0;
            for (const auto& [t, a] : r.taps) back += a * air[(w + (size_t) i - (size_t) t - 1) & (size - 1)];
            back = hi.process (lo.process (back));
            l[(size_t) i] = q[(size_t) i] = (float) (source[(at + (size_t) i) % source.size()] + fromDb (gain ((double) (at + (size_t) i) / fs)) * back);
        }
        if (guard != nullptr)
        {
            guard->play (l.data(), q.data(), block);
            if (result.firstNotch < 0.0 && guard->shows (0) > 0.0)
            {
                result.firstNotch = (double) at / fs;
                result.levelThen = result.out.size() > 2400 ? db (rms (result.out, result.out.size() - 2400)) : -200.0;
            }
        }
        if (result.heardFrom < 0.0 && result.out.size() > 2400 && db (rms (result.out, result.out.size() - 2400)) > -35.0) result.heardFrom = (double) at / fs;
        for (int i = 0; i < block; ++i) { const double y = std::tanh ((double) l[(size_t) i]); air[(w + (size_t) i) & (size - 1)] = y; result.out.push_back (y); }
        w = (w + block) & (size - 1);
    }
    return result;
}
// The first moment from which the level stays above -15 dBFS for a second and a half.
double howlsFrom (const Sound& x)
{
    const double fs = 48000.0, end = (double) x.size() / fs;
    for (double s = 0.0; s < end - 0.5; s += 0.25)
    {
        bool on = true;
        for (double t = s; on && t < std::min (end - 0.1, s + 1.5); t += 0.25) on = db (rms (x, (size_t) (t * fs), (size_t) ((t + 0.1) * fs))) > -15.0;
        if (on) return s;
    }
    return end;
}

void howlGuard()
{
    part ("Howl Guard");
    const double fs = 48000.0;

    // 1. What it must not touch.
    int notes = 0, touched = 0; std::string which;
    const auto leave = [&] (const Sound& x, const std::string& name)
    {
        Unit u ("vocal.howl-guard", fs);
        ++notes;
        const std::vector<float> in = floats (x);
        if (apart (u.run (x), Sound (in.begin(), in.end())) > -200.0 || u.shows (0) > 0.0) { ++touched; which += " " + name; }
    };
    for (const auto& name : vowelNames()) for (double hz : { 110.0, 220.0, 330.0, 440.0, 587.0, 880.0 }) for (double vibrato : { 0.0, 40.0 })
    {
        Vowel v; v.name = name; v.vibratoCents = vibrato; v.jitter = vibrato > 0.0 ? 0.004 : 0.002; v.shimmer = 0.02; v.tract = hz > 250.0 ? 1.17 : 1.0;
        v.melody = [hz] (double t) { return hz * std::exp2 (4.0 * std::sin (2.0 * kPi * 0.4 * t) / 1200.0); };
        leave (vowel (fs, 3.0, v), name + text ("%.0f", hz));
    }
    between (text ("%d sung notes of 3 s: how many got a notch%s", notes, which.c_str()), touched, 0, 0);
    notes = touched = 0; which.clear();
    for (double hz : { 41.2, 82.4, 196.0, 329.6, 659.0, 987.8 }) leave (string (fs, 3.0, hz, -18.0), text ("string %.0f", hz));
    Sound chord = silence (fs, 3.0);
    for (double hz : { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 }) mix (chord, string (fs, 3.0, hz, -26.0));
    leave (chord, "chord"); leave (scaled (chord, 5.0), "loud chord");
    leave (sibilant (fs, 3.0, true, -24.0), "/s/"); leave (atLevel (whiteNoise (144000, 2), -30.0), "noise");
    between (text ("%d strings, chords and noises: how many got a notch%s", notes, which.c_str()), touched, 0, 0);

    // Straight tones: hardly any vibrato, jitter or drift, over the whole range. The
    // upper formants of a low voice lift single partials between 2 and 4 kHz.
    notes = touched = 0; which.clear();
    for (const auto& name : vowelNames()) for (double tract : { 1.0, 1.17 }) for (int midi = 45; midi <= 81; midi += 2)
    {
        Vowel v; v.name = name; v.tract = tract; v.jitter = 0.002; v.shimmer = 0.02; v.hz = 440.0 * std::exp2 ((midi - 69) / 12.0); v.seed = 4;
        leave (vowel (fs, 1.6, v), name + text ("%.0f", v.hz));
    }
    between (text ("%d straight tones of 1.6 s: how many got a notch%s", notes, which.c_str()), touched, 0, 0);
    // The same string behind a hard compressor stands still and is loud.
    notes = touched = 0; which.clear();
    for (double hz : { 41.2, 61.7, 82.4, 110.0, 196.0, 329.6, 440.0 }) for (double pick : { 0.1, 0.25 })
    {
        Sound x = string (fs, 3.0, hz, -18.0, pick);
        double e = 0.0;
        for (double& s : x) { e = std::max (std::abs (s), e * std::exp (-1.0 / (0.05 * fs))); s *= 0.6 / (e + 0.003); }
        leave (x, text ("%.0f/%.2f", hz, pick));
    }
    // A string with the treble turned off, nearly a sine, but one that dies away.
    for (double hz : { 110.0, 220.0, 440.0 }) for (double fall : { 6.0, 12.0 })
    {
        Sound x = silence (fs, 3.0);
        for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / fs, p = 2.0 * kPi * hz * t; x[i] = 0.2 * fromDb (-fall * t) * std::min (1.0, t / 0.003) * (std::sin (p) + 0.0056 * std::sin (2.0 * p)); }
        leave (x, text ("%.0f falling %.0f", hz, fall));
    }
    between (text ("%d compressed and dark strings: how many got a notch%s", notes, which.c_str()), touched, 0, 0);

    // 2. A tone that grows by 60 dB per second.
    const auto find = [&] (double hz, double lowest, double rise, double* after)
    {
        Unit u ("vocal.howl-guard", fs);
        u.set ("lowest", lowest).settle();
        dsp::Noise r (3);
        std::vector<float> l (64), q;
        for (int at = 0; at < 96000; at += 64)
        {
            for (int i = 0; i < 64; ++i) { const double t = (at + i) / fs; l[(size_t) i] = (float) (fromDb (rise > 0.0 ? std::min (-12.0, -60.0 + rise * t) : -20.0) * std::sin (2.0 * kPi * hz * t) + 1.0e-5 * r.next()); }
            q = l;
            u.play (l.data(), q.data(), 64);
            if (u.shows (0) > 0.0) { *after = (at + 64) / fs; return u.shows (1); }
        }
        *after = 99.0;
        return 0.0;
    };
    double after = 0.0;
    for (double hz : { 250.0, 1000.0, 3150.0 })
    {
        const double found = find (hz, 100.0, 60.0, &after);
        about (text ("a tone of %.0f Hz that grows: frequency found, %%", hz), 100.0 * (found / hz - 1.0), 0.0, 1.0);
        between (text ("a tone of %.0f Hz that grows: found after seconds", hz), after, 0.0, 0.4);
    }
    find (1000.0, 100.0, 0.0, &after);
    between ("a steady tone of 1 kHz: found after seconds", after, 0.0, 0.45);
    double worst = 0.0; std::string all;
    for (double hz : { 82.41, 98.0, 110.0, 130.81, 164.81, 196.0, 246.94, 329.63, 440.0, 587.33, 783.99, 1000.0 })
    {
        const double cents = 1200.0 * std::log2 (std::max (find (hz, 80.0, 60.0, &after), 1.0) / hz);
        all += text (" %.1f", cents); worst = std::max (worst, std::abs (cents));
    }
    below (text ("frequency of the notch, 82 to 1000 Hz: largest error in cents (%s )", all.c_str()), worst, 5.0);
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        Unit u ("vocal.howl-guard", rate);
        u.run (sine (rate, 1.0, 1000.0, 0.1));
        about (text ("at %.1f kHz: a steady 1 kHz tone is found at, Hz", rate / 1000.0), u.shows (1), 1000.0, 1.0);
    }

    // 3. The notch. A steady tone puts it there, much smaller tones measure it.
    const auto shape = [&] (Unit& u, std::initializer_list<double> at)
    {
        u.settle();
        Sound x = join ({ sine (fs, 1.2, 1000.0, 0.1), silence (fs, 0.2) });
        Sound small = silence (fs, 1.0);
        for (double hz : at) mix (small, sine (fs, 1.0, hz, 1.0e-4));
        x.insert (x.end(), small.begin(), small.end());
        const Sound y = u.run (x);
        std::vector<double> g;
        for (double hz : at) g.push_back (toneDb (y, fs, hz, (size_t) (1.6 * fs), 38400) + 80.0);
        return g;
    };
    // Peaking filter, Q 14.42: |H|^2 = (d^2 + (A / Q)^2) / (d^2 + (1 / (A Q))^2).
    const auto notchGain = [] (double hz, double depth, double octaves) { const double e = hz / 1000.0 - 1000.0 / hz, b = 2.0 * std::sinh (0.5 * std::log (2.0) * octaves), k = fromDb (-0.5 * depth);
                                                                         return 10.0 * std::log10 ((e * e + k * k * b * b) / (e * e + b * b / (k * k))); };
    {
        Unit u ("vocal.howl-guard", fs);
        const std::initializer_list<double> at { 1000.0, 1035.3, 1122.0, 700.0 };
        const auto g = shape (u, at);
        size_t k = 0;
        for (double hz : at) { about (text ("Depth 18, Width 0.1: gain at %.1f Hz, dB", hz), g[k], notchGain (hz, 18.0, 0.1), 0.3); ++k; }
        Unit v ("vocal.howl-guard", fs);
        v.set ({ { "depth", 30 }, { "width", 0.33 } });
        const auto h = shape (v, { 1000.0, 1100.0 });
        about ("Depth 30, Width 0.33: gain at 1000 Hz, dB", h[0], -30.0, 0.5);
        about ("Depth 30, Width 0.33: gain at 1100 Hz, dB", h[1], notchGain (1100.0, 30.0, 0.33), 0.5);
    }
    {
        Unit u ("vocal.howl-guard", fs);
        u.set ("hold", 2).settle();
        u.run (sine (fs, 1.2, 1000.0, 0.1));
        above ("the notch is there: depth, dB", -u.shows (2), 17.5);
        double seconds = 0.0;
        while (u.shows (0) > 0.0 && seconds < 30.0) { u.run (silence (fs, 0.1)); seconds += 0.1; }
        about ("Hold 2: the last notch is gone after seconds", seconds, 20.0, 1.0);
    }
    {
        // Three tones that grow together, no multiples of each other.
        const auto together = [&] (double limit) { Unit u ("vocal.howl-guard", fs); u.set ("notches", limit).settle();
            Sound x = silence (fs, 1.5); for (double hz : { 517.0, 1373.0, 3331.0 }) mix (x, sine (fs, 1.5, hz, 0.05)); u.run (x); return u.shows (0); };
        between ("three howls, Notches 12: notches in use", together (12.0), 3, 3);
        between ("three howls, Notches 1: notches in use", together (1.0), 1, 2);
        Unit u ("vocal.howl-guard", fs);
        u.run (sine (fs, 1.0, 1000.0, 0.1));
        u.set ("clear", 1); u.run (silence (fs, 0.3));
        between ("Clear: notches in use 0.3 s later", u.shows (0), 0, 0);
        Unit low ("vocal.howl-guard", fs);
        low.set ("lowest", 500).settle();
        low.run (sine (fs, 1.0, 400.0, 0.1));
        between ("Lowest 500: notches for a tone of 400 Hz", low.shows (0), 0, 0);
        // A tone whose second harmonic is 43 dB weaker is lonely enough at 40 dB, not at 46.
        const auto strict = [&] (double s) { Unit k ("vocal.howl-guard", fs); k.set ("sensitivity", s).settle(); Sound x = sine (fs, 1.0, 700.0, 0.1); mix (x, sine (fs, 1.0, 1400.0, 0.1 * fromDb (-43.0))); k.run (x); return k.shows (0); };
        between ("Sensitivity 50: a tone with a weak harmonic is a howl", strict (50.0), 1, 1);
        between ("Sensitivity 0: the same tone is not", strict (0.0), 0, 0);
    }

    // 4. In the room.
    const Sound hum = atLevel (whiteNoise (192000, 3), -50.0);
    double sum = 0.0; bool never = true; double slowest = 0.0;
    for (uint32_t seed : { 11u, 22u, 33u, 44u })
    {
        const Room r = room (seed);
        Unit a ("vocal.howl-guard", fs), b ("vocal.howl-guard", fs);
        const Sound bare = playInRoom (r, [] (double) { return 2.0; }, 6.0, nullptr, hum).out;
        const Loop safe = playInRoom (r, [] (double) { return 2.0; }, 6.0, &a, hum);
        double top = -200.0; for (int s = 3; s < 6; ++s) top = std::max (top, db (rms (safe.out, (size_t) (s * fs), (size_t) ((s + 1) * fs))));
        between (text ("room %u, 2 dB too much, without the block: level from 3 s on, dBFS", seed), db (rms (bare, 144000)), -12.0, -3.0);
        below (text ("room %u, 2 dB too much, with the block: loudest second from 3 s on, dBFS", seed), top, -25.0);
        // The noise alone is at -50 dBFS; from -35 dBFS on the howl is what one hears.
        const double wait = safe.firstNotch < 0.0 ? 99.0 : safe.firstNotch - safe.heardFrom;
        std::printf ("      room %u: louder than -35 dBFS after %.2f s, first notch after %.2f s at a level of %.1f dBFS, %.0f notches in the end\n", seed, safe.heardFrom, safe.firstNotch, safe.levelThen, a.shows (0));
        slowest = std::max (slowest, wait);
        const auto ramp = [] (double t) { return -4.0 + t; };
        const double without = howlsFrom (playInRoom (r, ramp, 18.0, nullptr, hum).out) - 4.0, with = howlsFrom (playInRoom (r, ramp, 18.0, &b, hum).out) - 4.0;
        std::printf ("      room %u: howls for good at a loop gain of %.2f dB without and %.2f dB with the block\n", seed, without, with);
        sum += (with - without) / 4.0; never = never && with >= without;
    }
    below ("four rooms, 2 dB too much: longest time from -35 dBFS to the first notch, seconds", slowest, 0.8);
    above ("four rooms: gain before howling won, mean in dB", sum, 1.5);
    yes ("four rooms: never worse than without", never);
    // The same with somebody singing into it. Below the edge nothing may happen.
    {
        Sound song;
        for (int k = 0; k < 16; ++k) { Vowel v; v.name = vowelNames()[(size_t) (k % 5)]; v.hz = 140.0 + 20.0 * ((k * 3) % 7); v.vibratoCents = 25.0; v.seed = 7u + (uint32_t) k; v.level = -20.0; const Sound s = join ({ faded (vowel (fs, 0.45, v), fs, 10.0), silence (fs, 0.05) }); song.insert (song.end(), s.begin(), s.end()); }
        double latest = 0.0, loudest = -200.0; int early = 0;
        for (uint32_t seed : { 11u, 44u, 55u })
        {
            const Room r = room (seed);
            Unit a ("vocal.howl-guard", fs), b ("vocal.howl-guard", fs);
            early += playInRoom (r, [] (double) { return -3.0; }, 5.0, &a, song).firstNotch >= 0.0;
            const Loop loop = playInRoom (r, [] (double) { return 3.0; }, 6.0, &b, song);
            latest = std::max (latest, loop.firstNotch < 0.0 ? 99.0 : loop.firstNotch);
            loudest = std::max (loudest, db (rms (loop.out, 192000)));
        }
        between ("singing, 3 dB below the edge, three rooms: notches", early, 0, 0);
        below ("singing, 3 dB too much: first notch after seconds, latest of three", latest, 1.2);
        below ("   voice and room together from 4 s on, dBFS, loudest of three", loudest, -10.0);
    }
    // Depth in the loop: 6 dB notches cannot hold what 18 dB notches hold.
    {
        const Room r = room (11);
        Unit weak ("vocal.howl-guard", fs), strong ("vocal.howl-guard", fs);
        weak.set ({ { "depth", 6 }, { "notches", 1 } }).settle(); strong.set ({ { "depth", 18 }, { "notches", 12 } }).settle();
        const double w = db (rms (playInRoom (r, [] (double) { return 3.0; }, 6.0, &weak, hum).out, 192000)), s = db (rms (playInRoom (r, [] (double) { return 3.0; }, 6.0, &strong, hum).out, 192000));
        above ("room 11, 3 dB too much: one 6 dB notch is louder than twelve of 18 dB by, dB", w - s, 10.0);
    }
}

// --- vocal.small-speaker -------------------------------------------------------------------------------------
void smallSpeaker()
{
    part ("Small Speaker");
    const double fs = 48000.0;
    // Relative to a pilot near 1 kHz that holds the level match and, not being a
    // fraction of 8 kHz, spreads the steps of the quantiser evenly.
    {
        constexpr double hold = 1013.67;
        Unit u ("vocal.small-speaker", fs);
        u.set ("grit", 0);
        const auto relative = [&] (double hz)
        {
            u.settle();
            Sound x = sine (fs, 3.0, hold, 0.1); mix (x, sine (fs, 3.0, hz, 0.02));
            const Sound y = u.run (x);
            return toneDb (y, fs, hz, 48000, 96000) - toneDb (y, fs, hold, 48000, 96000) + db (0.1 / 0.02);
        };
        about ("telephone: gain at 300 Hz against 1 kHz, dB", relative (300.0), butterworthCut (300.0, 300.0, 4), 0.7);
        about ("telephone: gain at 200 Hz against 1 kHz, dB", relative (200.0), butterworthCut (200.0, 300.0, 4), 0.7);
        // The upper edge counts twice; the held samples lose sin (x) / x on top.
        const double x = kPi * 3400.0 / 8000.0, x1 = kPi * 1000.0 / 8000.0;
        about ("telephone: gain at 3400 Hz against 1 kHz, dB", relative (3400.0), -6.02 + db (std::sin (x) / x) - db (std::sin (x1) / x1), 0.7);
    }
    {
        Unit u ("vocal.small-speaker", fs);
        const auto p = powers (u.run (atLevel (whiteNoise (96000, 21), -18.0)), 24000, 65536);
        below ("telephone, noise: 4.6 to 12 kHz against 1 to 3 kHz, dB", bandDb (p, fs, 4600.0, 12000.0) - bandDb (p, fs, 1000.0, 3000.0), -35.0);
    }
    // Quantiser: 128 or 8 levels per polarity on the mu-law curve
    // ln (1 + 255 |x|) / ln 256, zero included, applied to a sine of -10 dBFS. The noise
    // reaches from 0 to 4 kHz; counted are 300 to 3400 Hz.
    for (const auto& [grit, levels] : { std::pair { 0.0, 128.0 }, { 100.0, 8.0 } })
    {
        double signal = 0.0, wrong = 0.0;
        for (int i = 0; i < 100000; ++i)
        {
            const double v = fromDb (-10.0) * std::sin (0.6180339887 * i), step = std::round (std::log (1.0 + 255.0 * std::abs (v)) / std::log (256.0) * levels) / levels;
            const double q = std::copysign ((std::pow (256.0, step) - 1.0) / 255.0, v);
            signal += v * v; wrong += (q - v) * (q - v);
        }
        const double want = 10.0 * std::log10 (signal / wrong) + 10.0 * std::log10 (4000.0 / 3100.0);
        Unit u ("vocal.small-speaker", fs);
        u.set ("grit", grit).settle();
        const Sound y = u.run (sine (fs, 3.0, 1013.67, fromDb (-10.0)));
        const auto p = powers (y, 48000, 65536);
        double tonePower = 0.0, rest = 0.0; const double bin = fs / 65536.0;
        for (size_t k = 0; k < p.size(); ++k) { const double hz = (double) k * bin; if (std::abs (hz - 1013.67) < 6.0) tonePower += p[k]; else if (hz > 300.0 && hz < 3400.0) rest += p[k]; }
        about (text ("telephone, Grit %.0f: sine against noise, dB", grit), 10.0 * std::log10 (tonePower / rest), want, 2.0);
    }
    const char* const types[] { "telephone", "megaphone", "AM radio", "two-way radio" };
    Sound voice;
    for (int k = 0; k < 8; ++k) { Vowel v; v.name = vowelNames()[(size_t) (k % 5)]; v.hz = 120.0 + 15.0 * (k % 3); v.seed = 5u + (uint32_t) k; const Sound s = faded (vowel (fs, 0.5, v), fs, 10.0); voice.insert (voice.end(), s.begin(), s.end()); }
    const auto phrase = bench::guitarPhrase (fs);
    bench::Stereo dry; dry.l = dry.r = phrase;
    std::vector<bench::Picture> pictures;
    for (int t = 0; t < 4; ++t)
    {
        for (double grit : { 0.0, 40.0, 100.0 })
        {
            Unit u ("vocal.small-speaker", fs);
            u.set ({ { "type", t }, { "grit", grit } }).settle();
            const Sound y = u.run (voice);
            about (text ("%s, Grit %.0f: voice of -18 dBFS after 2 s, dBFS", types[t], grit), db (rms (y, 96000)), db (rms (voice, 96000)), grit == 40.0 ? 1.0 : 1.5);
        }
        Unit g ("vocal.small-speaker", fs);
        g.set ("type", t).settle();
        bench::Stereo s = dry;
        g.play (s.l.data(), s.r.data(), s.size());
        about (text ("%s: loudness of the guitar phrase against bypass, dB", types[t]), bench::loudnessDb (s) - bench::loudnessDb (dry), 0.0, 3.0);
        pictures.push_back (bench::picture (s));
        // Silence stays silent, also after a voice.
        const Sound tail = g.run (silence (fs, 1.0));
        below (text ("%s: a second after the sound, dBFS", types[t]), db (rms (tail, 24000)), -100.0);
    }
    double nearest = 1.0e9;
    for (size_t i = 0; i < 4; ++i) for (size_t k = i + 1; k < 4; ++k) nearest = std::min (nearest, bench::compare (pictures[i], pictures[k], true).mean);
    above ("the two types that are most alike: mean difference, dB", nearest, 2.0);

    // Bands of the other types, small and clean: grit 0, one tone at a time, against 1 kHz.
    for (const auto& [t, hz, want] : { std::tuple { 1, 100.0, -62.4 }, { 1, 2400.0, -0.1 - 0.33 }, { 2, 100.0, -2.2 }, { 2, 6000.0, -11.2 }, { 3, 200.0, -14.3 }, { 3, 3000.0, -6.0 } })
    {
        Unit u ("vocal.small-speaker", fs);
        u.set ({ { "type", t }, { "grit", 0 } });
        const auto level = [&] (double f) { u.settle(); Sound x = sine (fs, 1.5, 1000.0, 2.0e-3); if (f != 1000.0) mix (x, sine (fs, 1.5, f, 2.0e-4)); const Sound y = u.run (x); return toneDb (y, fs, f, 24000, 48000) - (f != 1000.0 ? toneDb (y, fs, 1000.0, 24000, 48000) - 20.0 : 0.0); };
        about (text ("%s: gain at %.0f Hz against 1 kHz, dB", types[t], hz), level (hz), want, 1.0);
    }

    // Noise: off at 0, -36 dBFS at 100, and the two-way radio closes after the voice.
    for (int t = 0; t < 3; ++t)
    {
        Unit u ("vocal.small-speaker", fs);
        u.set ({ { "type", t }, { "noise", 100 } }).settle();
        about (text ("%s, Noise 100: level without a voice, dBFS", types[t]), db (rms (u.run (silence (fs, 4.0)), 9600)), -36.0, 3.0);
    }
    {
        Unit u ("vocal.small-speaker", fs);
        u.set ({ { "type", 3 }, { "noise", 100 } }).settle();
        const Sound y = u.run (join ({ silence (fs, 0.2), scaled (Sound (voice.begin(), voice.begin() + 24000), 1.0), silence (fs, 0.6) }));
        const double closed = db (rms (y, 0, 9000)), open = db (rms (y, 37000, 38400)), burst = db (rms (y, 39700, 41000)), shut = db (rms (y, 48000, 60000));
        below ("two-way radio: noise before the voice, dBFS", closed, -100.0);
        about ("two-way radio: noise 60 to 90 ms after the voice, dBFS", open, -36.0, 2.0);
        above ("two-way radio: the burst at the end against it, dB", burst - open, 4.0);
        below ("two-way radio: noise 300 ms after the voice, dBFS", shut, -100.0);
    }
}

// --- vocal.strip ----------------------------------------------------------------------------------------------
Unit bareStrip (double fs, int block = 64)
{
    Unit u ("vocal.strip", fs, block);
    u.set ({ { "lowCut", 20 }, { "gate", 0 }, { "deEss", 0 }, { "level", 0 }, { "body", 0 }, { "air", 0 }, { "presence", 0 }, { "warmth", 0 } }).settle();
    return u;
}
double share (const char* id, const Sound& x) // of one core at 48 kHz, best of several passes, in percent
{
    double best = 1.0e9;
    Unit u (id, 48000.0);
    for (int pass = 0; pass < 7; ++pass)
    {
        std::vector<float> l = floats (x), r = l;
        u.settle();
        const auto t0 = std::chrono::steady_clock::now();
        u.play (l.data(), r.data(), (int) l.size());
        best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    }
    return 100.0 * best * 48000.0 / (double) x.size();
}
void voiceStrip()
{
    part ("Voice Strip");
    const double fs = 48000.0;
    {
        Unit u = bareStrip (fs);
        u.set ("level", 50);
        for (const auto& [in, want] : { std::pair { -30.0, -25.33 }, { -18.0, -18.0 }, { -6.0, -15.34 } })
            about (text ("Level 50: %.0f dBFS rms becomes, dBFS", in), in + gainAt (u, fs, 500.0, in + 3.01, 5.0), want, 0.7);
    }
    {
        Unit u = bareStrip (fs);
        u.set ("gate", 60);
        // Threshold -50, 2 : 1, never more than 15 dB.
        about ("Gate 60: gain at -56 dBFS rms, dB", gainAt (u, fs, 500.0, -53.0, 2.0), -6.0, 0.8);
        about ("Gate 60: gain at -80 dBFS rms, dB", gainAt (u, fs, 500.0, -77.0, 2.0), -15.0, 0.8);
        about ("Gate 60: gain at -40 dBFS rms, dB", gainAt (u, fs, 500.0, -37.0, 2.0), 0.0, 0.05);
    }
    {
        Unit u = bareStrip (fs);
        u.set ("deEss", 50).settle();
        Vowel v; v.hz = 120.0;
        const Sound x = join ({ vowel (fs, 0.5, v), sibilant (fs, 0.2, true, -24.0) });
        const Sound y = u.run (x);
        about ("De-ess 50: change of /s/, dB", change (y, x, fs, 0.52, 0.7), -7.0, 1.0);
        about ("De-ess 50: change of the vowel, dB", change (y, x, fs, 0.05, 0.49), 0.0, 0.05);
    }
    const double air = 10.0 * std::log10 ((std::pow (fromDb (6.0), 2.0) + 1.0) / 2.0);
    const double places[3][3] { { 160.0, 3500.0, 16000.0 }, { 180.0, 2500.0, 9000.0 }, { 80.0, 1200.0, 5000.0 } };
    for (int s = 0; s < 3; ++s)
        for (const auto& [band, hz, want] : { std::tuple { "body", places[s][0], 3.0 }, { "presence", places[s][1], 6.0 }, { "air", places[s][2], air } })
        {
            Unit u = bareStrip (fs);
            u.set ({ { "source", s }, { band, 6 } });
            about (text ("Source %d, %s +6 dB: gain at %.0f Hz, dB", s, band, hz), gainAt (u, fs, hz, -40.0, 1.0), want, 0.3);
        }
    {
        Unit u = bareStrip (fs);
        below ("all off: output against input, dB", apart (u.run (scene (fs)), scene (fs)), -140.0);
        // v - h v^2 + h v^3 / 3 with h = 0.15 for a sine of 0.5: second harmonic h A / 2.
        u.set ("warmth", 100);
        const Harmonics h = harmonics (u, fs, 1000.0, -6.02);
        about ("Warmth 100, -6 dBFS: second harmonic, dB", h.h2, db (0.15 * 0.5 / 2.0), 0.3);
        about ("Warmth 100, -6 dBFS: third harmonic, dB", h.h3, db (0.15 * 0.25 / 12.0), 0.5);
        below ("Warmth 100, -6 dBFS: DC", std::abs (h.dc), 0.001);
    }
    {
        // The gains move every 8 samples. Straight lines leave little of that at 6 kHz.
        Unit u ("vocal.strip", fs);
        const Sound y = u.set ("warmth", 0).settle().run (join ({ silence (fs, 0.2), sine (fs, 1.2, 100.0, fromDb (-10.0)) }));
        const auto p = powers (y, 24000, 32768);
        double top = 0.0; for (size_t k = 0; k < p.size(); ++k) if (std::abs ((double) k * fs / 32768.0 - 6000.0) < 700.0) top = std::max (top, (double) p[k]);
        below ("100 Hz: strongest line around 6 kHz, dB against the tone", 10.0 * std::log10 (top) - toneDb (y, fs, 100.0, 24000, 24000), -80.0);
    }
    {
        Sound x = scene (fs); for (int i = 0; i < 1; ++i) x = join ({ x, x });
        double sum = 0.0;
        for (const char* id : { "vocal.pop-guard", "vocal.breath-gate", "vocal.de-esser", "vocal.leveller", "vocal.voice-eq", "vocal.mic-stage" }) sum += share (id, x);
        const double own = share ("vocal.strip", x);
        std::printf ("      processor time at 48 kHz, one voice, share of a core in %%:");
        for (const char* id : kIds) std::printf (" %s %.2f", id + 6, share (id, x));
        std::printf ("\n");
        between ("processor time, % of a core", own, 0, 1.0);
        between ("processor time against the six single blocks", own / sum, 0, 0.6);
    }
}

// --- one figure of every block at the other sample rates ----------------------------------------------------------
void rates()
{
    part ("Other sample rates");
    for (double fs : { 44100.0, 96000.0, 192000.0 })
    {
        const std::string at = text (" at %.1f kHz", fs / 1000.0);
        { Unit u ("vocal.leveller", fs); about ("Steady Voice" + at + ": -12 dBFS rms becomes, dBFS", -12.0 + gainAt (u, fs, 500.0, -9.0, 4.0), -16.03, 0.2); }
        { Unit u ("vocal.breath-gate", fs); u.set ({ { "breath", 0 }, { "hold", 0 } }); about ("Breath Keeper" + at + ": gain at -58 dBFS rms, dB", gainAt (u, fs, 500.0, -55.0, 2.0), -12.0, 0.6); }
        { Unit u ("vocal.mic-stage", fs); u.set ("drive", 0); about ("Mic Stage" + at + ": second harmonic at -15 dBFS, dB", harmonics (u, fs, 1000.0, -15.0).h2, -41.0, 0.5); }
        { Unit u ("vocal.pop-guard", fs); u.set ("pop", 0); about ("Pop Guard" + at + ": gain at 50 Hz, dB", gainAt (u, fs, 50.0, -20.0, 2.0), butterworthCut (50.0, 70.0, 4), 0.1); }
        { Unit u ("vocal.voice-eq", fs); u.set ("body", 6); about ("Voice Shaper" + at + ": Body +6 dB at 160 Hz, dB", gainAt (u, fs, 160.0, -20.0, 1.0), 3.0, 0.1); }
        {
            Unit u ("vocal.exciter", fs);
            u.set ({ { "amount", 100 }, { "texture", -100 }, { "hissGuard", 0 } });
            about ("Sheen" + at + ": second harmonic of 5 kHz, dB", harmonics (u, fs, 5000.0, -20.0).h2, -7.2, 0.5);
        }
        {
            const Sound s = join ({ silence (fs, 0.1), sibilant (fs, 0.5, true, -24.0) });
            Unit u ("vocal.de-esser", fs), v ("vocal.strip", fs), w ("vocal.small-speaker", fs);
            about ("Sibilance Tamer" + at + ": change of /s/, dB", change (u.run (s), s, fs, 0.12, 0.6), -7.0, 0.7);
            v.set ({ { "gate", 0 }, { "level", 50 }, { "deEss", 0 }, { "air", 0 }, { "presence", 0 }, { "warmth", 0 } });
            about ("Voice Strip" + at + ": -6 dBFS rms becomes, dBFS", -6.0 + gainAt (v, fs, 500.0, -3.0, 4.0), -15.34, 0.7);
            Vowel a; const Sound x = vowel (fs, 3.0, a);
            about ("Small Speaker" + at + ": voice after 2 s against bypass, dB", change (w.run (x), x, fs, 2.0, 3.0), 0.0, 1.0);
        }
    }
}

// --- where a vowel meets a consonant ---------------------------------------------------------------------------
// Blocks whose gain moves with the sound are linear in the sound itself. So the right
// side gets the same scene plus a quiet pilot tone, and right minus left is that
// pilot with the gains of the block on it. A click would be a burst beside the tone.
void borders()
{
    part ("Borders between voiced and unvoiced sounds");
    const double fs = 48000.0;
    Vowel a; a.vibratoCents = 20.0;
    Vowel e = a; e.name = "e"; e.hz = 220.0;
    Sound x;
    std::vector<size_t> places;
    const auto then = [&] (const Sound& s) { places.push_back (x.size()); x.insert (x.end(), s.begin(), s.end()); };
    then (vowel (fs, 0.3, a)); then (sibilant (fs, 0.15, true, -22.0)); then (vowel (fs, 0.3, e)); then (sibilant (fs, 0.15, false, -22.0));
    then (vowel (fs, 0.3, a)); then (breath (fs, 0.3, -40.0)); then (vowel (fs, 0.3, e)); then (plosive (fs, 0.2, 35.0, 25.0)); then (vowel (fs, 0.3, a));
    const double pilot = 1.0e-3;
    Sound with = x; mix (with, sine (fs, (double) x.size() / fs, 1000.0, pilot));
    for (const char* id : { "vocal.breath-gate", "vocal.de-esser", "vocal.leveller", "vocal.pop-guard", "vocal.voice-eq", "vocal.howl-guard", "vocal.strip" })
    {
        Unit u (id, fs);
        if (id == std::string ("vocal.strip")) u.set ("warmth", 0);                       // its curve is not linear
        u.settle();
        const Two y = u.run (x, with);
        Sound d (x.size());
        for (size_t i = 0; i < d.size(); ++i) d[i] = y.r[i] - y.l[i];
        // 5 ms around every border, more than 1.5 kHz away from the pilot.
        double worst = -300.0;
        for (size_t k = 1; k < places.size(); ++k)
            for (int shift = -480; shift <= 960; shift += 240)
            {
                const auto p = powers (d, (size_t) ((long long) places[k] + shift - 256), 512);
                worst = std::max (worst, bandDb (p, fs, 2500.0, 24000.0) - db (pilot));
            }
        below (text ("%s: splatter of the pilot at eight borders, dB", id), worst, -50.0);
    }
    // The other blocks do not follow the sound, or only the harmonics of the exciter do.
    // There the sharpest corner of the output may not exceed that of the input by much.
    const auto corner = [&] (const Sound& s, size_t at) { double c = 0.0; for (size_t i = at - 480; i < at + 480; ++i) c = std::max (c, std::abs (s[i + 1] - 2.0 * s[i] + s[i - 1])); return c; };
    for (const char* id : { "vocal.mic-stage", "vocal.exciter" })
    {
        Unit u (id, fs);
        const Sound y = u.run (x);
        double worst = 0.0;
        for (size_t k = 1; k < places.size(); ++k) worst = std::max (worst, corner (y, places[k]) / corner (x, places[k]));
        below (text ("%s: sharpest corner at a border, output against input", id), worst, 1.6);
    }
}

// The same blocks on a guitar and on a bass, which is the phrase an octave lower. The
// dials stand where the notes of the blocks put them for a bass.
void instruments()
{
    part ("Guitar and bass");
    const double fs = 48000.0;
    const auto two = [] (const std::vector<float>& x) { bench::Stereo s; s.l = s.r = x; return s; };
    const bench::Stereo guitar = two (bench::guitarPhrase (fs)), bass = two (bench::guitarPhrase (2.0 * fs));
    const std::vector<std::tuple<const char*, std::vector<std::pair<const char*, double>>, double>> all {
        { "vocal.strip", { { "source", 2 }, { "lowCut", 25 } }, 3.0 }, { "vocal.mic-stage", {}, 3.0 }, { "vocal.howl-guard", {}, 0.01 },
        { "vocal.pop-guard", { { "lowCut", 25 }, { "pop", 15 } }, 3.0 }, { "vocal.breath-gate", { { "release", 300 } }, 3.0 }, { "vocal.de-esser", {}, 3.0 },
        { "vocal.leveller", { { "scLow", 20 } }, 3.0 }, { "vocal.voice-eq", {}, 0.01 }, { "vocal.exciter", { { "frequency", 1500 } }, 3.0 }, { "vocal.small-speaker", {}, 6.0 } };
    for (const auto& [id, dials, most] : all)
        for (const bool low : { false, true })
        {
            Unit u (id, fs);
            if (low) for (const auto& [name, v] : dials) u.set (name, v);
            u.settle();
            const bench::Stereo& dry = low ? bass : guitar;
            bench::Stereo wet = dry;
            u.play (wet.l.data(), wet.r.data(), wet.size());
            about (text ("%s, %s: level against bypass, dB", id, low ? "bass" : "guitar"), bench::loudestSideDb (wet) - bench::loudestSideDb (dry), 0.0, low ? most : std::min (most, 3.0));
            const size_t end = wet.l.size(), rest = (size_t) (0.2 * fs);
            below (text ("%s, %s: the pause after the last note, dBFS", id, low ? "bass" : "guitar"), bench::powerDb (bench::power (wet.l, end - rest)), -100.0);
        }
    // A bass through the strip keeps its lowest octave.
    Unit u ("vocal.strip", fs);
    u.set ({ { "source", 2 }, { "lowCut", 25 }, { "level", 0 }, { "gate", 0 } });
    about ("strip, Source Bass: gain at 41.2 Hz, dB", gainAt (u, fs, 41.2, -20.0, 2.0), butterworthCut (41.2, 25.0, 2), 0.3);
}

// Every dial turned from end to end in one step while a low note sounds: nothing may
// jump that the dial does not touch.
void turning()
{
    part ("Dials turned while a note sounds");
    const double fs = 48000.0;
    for (const char* id : kIds)
    {
        const EffectInfo& info = registry().find (id)->info;
        double worst = 0.0; std::string which;
        const Sound x = sine (fs, 0.6, 200.0, 0.1);
        for (size_t p = 0; p < 2 * info.params.size(); ++p)       // up, then down
        {
            const auto& spec = info.params[p / 2];
            const float from = p % 2 == 0 ? spec.min : spec.max, to = p % 2 == 0 ? spec.max : spec.min;
            if (spec.id == "noise") continue;                 // hiss is all corners
            Unit u (id, fs, 48);
            u.fx().setParameter ((int) p / 2, from); u.settle();
            std::vector<float> l = floats (x), r = l;
            for (size_t i = 0; i < l.size(); i += 48) { if (i == 14400) u.fx().setParameter ((int) p / 2, to); u.play (l.data() + i, r.data() + i, 48); }
            // A corner in the wave against the peak: a jump of 1 % counts 0.01, a 200 Hz sine only 0.0007.
            double c = 0.0, top = 0.0, before = 0.0;
            for (size_t i = 9600; i < 24000; ++i)
            {
                top = std::max (top, (double) std::abs (l[i]));
                const double v = std::abs ((double) l[i + 1] - 2.0 * l[i] + l[i - 1]);
                if (i < 14300 || i > 22000) before = std::max (before, v); else c = std::max (c, v);
            }
            const double extra = (c - before) / std::max (top, 1.0e-9);
            if (extra > worst) { worst = extra; which = spec.id; }
        }
        below (text ("%s: largest jump, part of the peak (%s)", id, which.c_str()), worst, 0.006);
    }
    // The makeup of a compressor may not arrive before the reduction it makes up for.
    for (const auto& [id, name] : { std::pair { "vocal.leveller", "amount" }, { "vocal.strip", "level" } })
    {
        Unit u (id, fs);
        u.set (name, 0).settle();
        Vowel v; v.vibratoCents = 20.0;
        const Sound x = vowel (fs, 1.6, v);
        std::vector<float> l = floats (x), r = l;
        for (size_t i = 0; i < l.size(); i += 64) { if (i == 38400) u.set (name, 100); u.play (l.data() + i, r.data() + i, 64); }
        double before = 0.0, turned = 0.0, after = 0.0;
        for (size_t i = 19200; i < l.size(); ++i) { double& p = i < 38400 ? before : (i < 57600 ? turned : after); p = std::max (p, (double) std::abs (l[i])); }
        below (text ("%s, %s from 0 to 100 under a vowel: peak against before and after, dB", id, name), db (turned / std::max (before, after)), 3.0);
    }
}
} // namespace

int main (int argc, char** argv)
{
    std::printf ("Synthetic voice only: no recording of a real voice was available.\n");
    const std::pair<const char*, void (*)()> parts[] {
        { "every", everyBlock }, { "family", family }, { "latency", latency }, { "mic", micStage }, { "pop", popGuard }, { "breath", breathKeeper }, { "ess", sibilanceTamer }, { "leveller", steadyVoice },
        { "eq", voiceShaper }, { "exciter", sheen }, { "howl", howlGuard }, { "speaker", smallSpeaker }, { "strip", voiceStrip }, { "rates", rates }, { "borders", borders }, { "instruments", instruments }, { "turning", turning } };
    for (const auto& [name, run] : parts) if (argc < 2 || std::string (name).find (argv[1]) != std::string::npos) run();
    if (total == 0) { std::printf ("No part is called %s.\n", argv[1]); return 2; }
    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
