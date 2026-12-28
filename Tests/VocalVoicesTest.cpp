// The voices of the vocal family against answers that do not come from their code:
// scale tables, the ratio a knob asks for, the formant filter a test vowel was made
// with, the delay in samples, distances given by a formula.
//
// No recording of a voice was available. Everything here is the calculated voice of
// TestVoice.h and calculated strings; a real microphone may ask for other settings.
#include "../Source/dsp/effects/vocal/TestVoice.h"
#include "../Source/dsp/effects/vocal/VoiceBlocks.h"
#include "../Source/dsp/effects/vocal/VoiceEngine.h"
#include "bench/AllocationHooks.h"

#include <cstring>
#include <map>
#include <utility>

using namespace mr;
using namespace mr::testvoice;
using bench::Complex;
using bench::Stereo;

namespace
{
int failed = 0, total = 0;
void between (const char* name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-74s %-11.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name, got, lo, hi);
}
void section (const char* name) { std::printf ("\n%s\n", name); }

constexpr double kFs = 48000.0;
double db (double gain)               { return gain > 1.0e-15 ? 20.0 * std::log10 (gain) : -300.0; }
double centsOf (double hz)            { return 6900.0 + 1200.0 * std::log2 (hz / 440.0); }
double hzOf (double cents)            { return 440.0 * std::exp2 ((cents - 6900.0) / 1200.0); }
double loudness (const Sound& x, double from, double to, double fs = kFs) { return db (rms (x, (size_t) (from * fs), (size_t) (to * fs))); }

// --- running a block ---------------------------------------------------------------------
const Registry& blocks() { static const Registry all = [] { Registry r; addVocalVoices (r); return r; }(); return all; }

using Settings = std::vector<std::pair<const char*, double>>;
struct Out { Sound l, r; Sound power() const { Sound p (l.size()); for (size_t i = 0; i < p.size(); ++i) p[i] = std::sqrt (l[i] * l[i] + r[i] * r[i]); return p; } };

class Player
{
public:
    Player (const char* id, const Settings& s, double fs = kFs) : info_ (blocks().find (id)->info), fx_ (blocks().find (id)->create())
    {
        fx_->prepare (fs, 512);
        for (const auto& [name, value] : s) set (name, value);
        fx_->reset();
    }
    void set (const char* name, double value)
    {
        for (size_t i = 0; i < info_.params.size(); ++i) if (info_.params[i].id == name) { fx_->setParameter ((int) i, (float) value); return; }
        std::printf ("no parameter %s\n", name); std::exit (2);
    }
    Out play (const Sound& left, const Sound* right = nullptr, const Sound* side = nullptr, int block = 64)
    {
        const size_t n = left.size();
        std::vector<float> l (n), r (n), s (side != nullptr ? n : 0);
        for (size_t i = 0; i < n; ++i) { l[i] = (float) left[i]; r[i] = (float) (right != nullptr ? (*right)[i] : left[i]); if (side != nullptr) s[i] = (float) (*side)[i]; }
        for (size_t i = 0; i < n; i += (size_t) block)
        {
            Block b;
            b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min ((size_t) block, n - i);
            b.sidechain = side != nullptr ? s.data() + i : nullptr;
            fx_->process (b);
        }
        return { Sound (l.begin(), l.end()), Sound (r.begin(), r.end()) };
    }
    Effect& effect() { return *fx_; }
    double readout (int i) const { return fx_->readout (i); }

private:
    const EffectInfo& info_;
    std::unique_ptr<Effect> fx_;
};
Out run (const char* id, const Settings& s, const Sound& x, double fs = kFs) { return Player (id, s, fs).play (x); }

// Level of the difference to the input `delay` samples earlier, against the input.
double differenceDb (const Sound& y, const Sound& x, long long delay, double from, double to, double fs = kFs)
{
    double e = 0.0, p = 0.0;
    for (long long i = (long long) (from * fs); i < (long long) (to * fs) && i < (long long) y.size(); ++i)
    {
        const double want = i >= delay ? x[(size_t) (i - delay)] : 0.0;
        e += (y[(size_t) i] - want) * (y[(size_t) i] - want); p += want * want;
    }
    return e > 0.0 ? 10.0 * std::log10 (e / p) : -300.0;
}

// --- measuring --------------------------------------------------------------------------------
Complex line (const Sound& x, double centre, double hz, double length, double fs)
{
    const long long n = (long long) length, first = std::llround (centre) - n / 2;
    const Complex turn = std::polar (1.0, -2.0 * kPi * hz / fs), sweep = std::polar (1.0, 2.0 * kPi / (double) n);
    Complex p (1.0), w = std::polar (1.0, kPi / (double) n), sum;
    for (long long i = 0; i < n; ++i)
    {
        const long long at = first + i;
        if (at >= 0 && at < (long long) x.size()) sum += (0.5 - 0.5 * w.real()) * x[(size_t) at] * p;
        p *= turn; w *= sweep;
    }
    return 4.0 * sum / (double) n; // amplitude of a sine
}

// Pitch in cents from how fast the phases of the harmonics turn. The tracker of the
// blocks compares periods; this looks at the spectrum, so they cannot err together.
double pitchAt (const Sound& x, double seconds, double guessHz, double fs = kFs, double periods = 5.0)
{
    double f = guessHz;
    for (int most : { 1, 2, 4, 8 })
    {
        const double step = std::round (fs / f), c = seconds * fs;
        double top = 0.0, bottom = 0.0;
        for (int k = 1; k <= most && k * f < 0.4 * fs; ++k)
        {
            const Complex a = line (x, c - 0.5 * step, k * f, periods * fs / f, fs), b = line (x, c + 0.5 * step, k * f, periods * fs / f, fs);
            // How much further the phase came over `step` than it would at k f.
            const double away = std::arg (b * std::conj (a) * std::polar (1.0, -2.0 * kPi * k * f * step / fs)), weight = std::abs (a) * std::abs (b) * k * k;
            top += weight * (f + away * fs / (2.0 * kPi * step * k)); bottom += weight;
        }
        if (bottom > 0.0) f = top / bottom;
    }
    return centsOf (f);
}
// The same from the best match of a sound with itself some periods later, for strings:
// their upper partials are sharp, and the ear and a tuner go by the whole wave.
double periodAt (const Sound& x, double seconds, double guessHz)
{
    const double t = kFs / guessHz;
    const auto n = (long long) (2.5 * t), centre = std::llround (seconds * kFs);
    const auto match = [&] (long long lag)
    {
        double p = 0.0, e = 0.0; const long long first = centre - (n + lag) / 2;
        for (long long i = first; i < first + n; ++i) { const double a = x[(size_t) i], b = x[(size_t) (i + lag)]; p += a * b; e += a * a + b * b; }
        return 2.0 * p / e;
    };
    long long best = 0; double top = -2.0;
    for (long long lag = (long long) (0.9 * t); lag <= (long long) (1.1 * t) + 1; ++lag) { const double m = match (lag); if (m > top) { top = m; best = lag; } }
    const double a = match (best - 1), c = match (best + 1);
    return centsOf (kFs / ((double) best + 0.5 * (a - c) / (a - 2.0 * top + c)));
}
struct Curve { double mean = 0.0, spread = 0.0, worst = 0.0; std::vector<double> at; };
// The meter follows whatever it is told to look for. A sound an octave below or above
// `hz` has lines of its own between these or lacks every second one.
bool octaveRight (const Sound& x, double seconds, double hz, double fs)
{
    double odd = 0.0, even = 0.0, half = 0.0;
    for (int k = 1; k <= 8 && k * hz < 0.4 * fs; ++k)
    {
        (k % 2 == 1 ? odd : even) += std::norm (line (x, seconds * fs, k * hz, 8.0 * fs / hz, fs));
        half += std::norm (line (x, seconds * fs, (k - 0.5) * hz, 8.0 * fs / hz, fs));
    }
    return odd > 0.001 * even && half < 0.1 * (odd + even);
}
Curve curve (const Sound& x, double from, double to, double guessHz, double step = 0.01, double fs = kFs)
{
    Curve c;
    if (! octaveRight (x, 0.5 * (from + to), hzOf (pitchAt (x, 0.5 * (from + to), guessHz, fs)), fs)) { std::printf ("      another octave than %.1f Hz\n", guessHz); c.mean = c.spread = c.worst = 1.0e6; return c; }
    for (double t = from; t < to; t += step) c.at.push_back (pitchAt (x, t, guessHz, fs));
    for (double v : c.at) c.mean += v / (double) c.at.size();
    for (double v : c.at) { c.spread += (v - c.mean) * (v - c.mean) / (double) c.at.size(); c.worst = std::max (c.worst, std::abs (v - c.mean)); }
    c.spread = std::sqrt (c.spread);
    return c;
}

// Size of the vowel's formant filter at a frequency, solved from the resonators.
double mouth (double hz, const std::string& name, double tract, double fs)
{
    constexpr double widths[5] { 60.0, 90.0, 150.0, 200.0, 200.0 };
    double size = 1.0;
    const auto f = formants (name);
    for (size_t k = 0; k < 5; ++k)
    {
        const double r = std::exp (-kPi * widths[k] * tract / fs), c = 2.0 * r * std::cos (2.0 * kPi * f[k] * tract / fs), d = -r * r;
        size *= (1.0 - c - d) / std::abs (1.0 - c * std::polar (1.0, -2.0 * kPi * hz / fs) - d * std::polar (1.0, -4.0 * kPi * hz / fs));
    }
    return size;
}
// Level of every harmonic below 3.8 kHz with the slope of the vocal cords taken off.
struct Harmonics { std::vector<double> hz, level; };
Harmonics harmonics (const Sound& y, double hz, double seconds, double fs = kFs)
{
    static std::map<std::pair<int, int>, Sound> cords;
    Sound& source = cords[{ (int) std::lround (hz * 1000.0), (int) fs }];
    if (source.empty()) { Vowel v; v.hz = hz; v.jitter = v.shimmer = 0.0; source = glottis (fs, 0.7, v); }
    Harmonics h;
    for (int k = 1; k * hz < 3800.0; ++k)
    {
        h.hz.push_back (k * hz);
        h.level.push_back (db (std::abs (line (y, seconds * fs, k * hz, 0.34 * fs, fs))) - db (std::abs (line (source, 0.4 * fs, k * hz, 0.34 * fs, fs))));
    }
    return h;
}
double envelopeError (const Harmonics& h, const std::string& vowelName, double tract, double fs = kFs, double range = 30.0)
{
    std::vector<double> want; double top = -300.0, mean = 0.0, e = 0.0; int n = 0;
    for (double f : h.hz) { want.push_back (db (mouth (f, vowelName, tract, fs))); top = std::max (top, want.back()); }
    for (size_t i = 0; i < want.size(); ++i) if (want[i] > top - range) { mean += h.level[i] - want[i]; ++n; }
    mean /= n;
    for (size_t i = 0; i < want.size(); ++i) if (want[i] > top - range) e += std::pow (h.level[i] - want[i] - mean, 2.0);
    return std::sqrt (e / n);
}
// Where the formants are: the size of the mouth, in semitones, that explains the harmonics best.
double formantShift (const Harmonics& h, const std::string& vowelName, double fs = kFs)
{
    double best = 0.0, least = 1.0e9;
    for (double s = -9.0; s <= 9.0; s += 0.05) { const double e = envelopeError (h, vowelName, std::exp2 (s / 12.0), fs); if (e < least) { least = e; best = s; } }
    return best;
}

std::vector<double> bandLevels (const Sound& x, double from, double lowest = 250.0, double highest = 8000.0, double fs = kFs) // third octaves, dB
{
    constexpr int n = 16384;
    std::vector<Complex> d ((size_t) n);
    for (int i = 0; i < n; ++i) { const size_t at = (size_t) (from * fs) + (size_t) i; d[(size_t) i] = at < x.size() ? x[at] * (0.5 - 0.5 * std::cos (2.0 * kPi * i / n)) : 0.0; }
    bench::Fft::of (n).forward (d);
    std::vector<double> out;
    for (double f = lowest; f < highest; f *= std::exp2 (1.0 / 3.0))
    {
        double s = 1.0e-20;
        for (int k = (int) std::lround (f * std::exp2 (-1.0 / 6.0) * n / fs); k < f * std::exp2 (1.0 / 6.0) * n / fs; ++k) s += std::norm (d[(size_t) k]) * 16.0 / 3.0 / ((double) n * n) / 2.0;
        out.push_back (10.0 * std::log10 (s));
    }
    return out;
}
double bandError (const Sound& x, const Sound& y, double from) // rms difference of the shape within 22 dB of the top
{
    const auto a = bandLevels (x, from), b = bandLevels (y, from);
    const double top = *std::max_element (a.begin(), a.end());
    double mean = 0.0, e = 0.0; int n = 0;
    for (size_t i = 0; i < a.size(); ++i) if (a[i] > top - 22.0) { mean += b[i] - a[i]; ++n; }
    mean /= n;
    for (size_t i = 0; i < a.size(); ++i) if (a[i] > top - 22.0) e += std::pow (b[i] - a[i] - mean, 2.0);
    return std::sqrt (e / n);
}
// 1 for a perfectly periodic sound: best normalised correlation with itself, 70 to 400 Hz.
double periodicity (const Sound& x, double seconds)
{
    const size_t at = (size_t) (seconds * kFs), n = 1400;
    double best = 0.0;
    for (size_t lag = (size_t) (kFs / 400.0); lag <= (size_t) (kFs / 70.0); ++lag)
    {
        double p = 0.0, e = 0.0;
        for (size_t i = 0; i < n; ++i) { const double a = x[at + i], b = x[at + i + lag]; p += a * b; e += a * a + b * b; }
        best = std::max (best, 2.0 * p / e);
    }
    return best;
}

Sound voice (const std::string& name, double hz, double seconds, double fs = kFs, double vibrato = 0.0, double jitter = 0.0)
{
    Vowel v; v.name = name; v.hz = hz; v.vibratoCents = vibrato; v.jitter = jitter; v.shimmer = jitter > 0.0 ? 0.03 : 0.0;
    return vowel (fs, seconds, v);
}
// The same vowels as a sum of harmonics. glottis() has edges that fold back a little,
// which is worth 2 cents at 1 kHz; this has none, so it serves where cents are counted.
Sound pureVoice (const std::string& name, double hz, double seconds, double level = -18.0)
{
    Sound x = silence (kFs, seconds);
    const auto f = formants (name);
    for (int k = 1; k * hz < 8000.0; ++k)
    {
        Complex size (1.0 / (k * k));
        for (size_t i = 0; i < 5; ++i)
        {
            constexpr double widths[5] { 60.0, 90.0, 150.0, 200.0, 200.0 };
            const double r = std::exp (-kPi * widths[i] / kFs), c = 2.0 * r * std::cos (2.0 * kPi * f[i] / kFs), d = -r * r;
            size *= (1.0 - c - d) / (1.0 - c * std::polar (1.0, -2.0 * kPi * k * hz / kFs) - d * std::polar (1.0, -4.0 * kPi * k * hz / kFs));
        }
        const Complex turn = std::polar (1.0, 2.0 * kPi * k * hz / kFs);
        for (double& v : x) { v += size.real(); size *= turn; }
    }
    return atLevel (std::move (x), level);
}
Sound guitarChord (double seconds, double fs = kFs)
{
    Sound x = silence (fs, seconds);
    for (double hz : { 110.0, 138.59, 164.81, 220.0 }) mix (x, string (fs, seconds, hz, -24.0));
    return x;
}
const char* const kRangeNames[] { "High", "Mid", "Low", "Bass" };
constexpr double kLowest[] { 160.0, 106.0, 71.0, 30.0 };
int delayOf (double fs, int range) { return (int) std::ceil (fs / kLowest[range]) + 4; } // the formula of the specification
std::string label (const char* format, auto... args) { char t[160]; std::snprintf (t, sizeof t, format, args...); return t; }

// --- the pitch tracker ----------------------------------------------------------------------------
void testTracker()
{
    section ("Pitch tracker");
    // How far off is it, and does it ever hear another octave?
    const auto listen = [] (const Sound& x, int range, double from, auto&& each)
    {
        vocal::History h; h.prepare (16384);
        vocal::PitchTracker t; t.prepare (kFs); t.setRange (range); t.reset();
        const double start = (double) h.newest();
        for (size_t i = 0; i < x.size(); ++i) { h.push (x[i]); if (t.push (h) && i > from * kFs) each (t.latest(), (t.latest().position - start - 1.0) / kFs); }
    };
    for (int range = 0; range < 4; ++range)
    {
        double worst = 0.0; int missed = 0, heard = 0;
        for (double factor : { 1.03, 1.9, 3.7, 6.5 })
        {
            const double hz = kLowest[range] * factor;
            if (hz > 1050.0) continue;
            listen (pureVoice ("a", hz, 0.4), range, range == 3 ? 0.12 : 0.06, [&] (const auto& e, double) { if (e.note) { ++heard; worst = std::max (worst, std::abs (1200.0 * std::log2 (kFs / e.period / hz))); } else ++missed; });
        }
        between (label ("%s: steady vowels, largest error, cents", kRangeNames[range]).c_str(), worst, 0.0, 1.0);
        between ("   estimates without a note", missed, 0, 0);
    }
    // Every vowel on every note: where the first formant lies on the second harmonic, as in
    // an "aw" on D4, half the period repeats nearly as well as the whole one. A low cut
    // before the block takes the first harmonic away and makes it harder.
    int octaves = 0, notes = 0; std::string which;
    for (int midi = 24; midi <= 84; ++midi) for (const std::string& name : vowelNames()) for (double tract : { 1.0, 1.17 })
    {
        const double hz = hzOf (100.0 * midi);
        Vowel v; v.name = name; v.hz = hz; v.tract = tract;
        const Sound plain = vowel (kFs, 0.3, v);
        Sound thin = plain; dsp::Biquad q; q.highpass (kFs, 200.0, 0.7071); filter (thin, q);
        for (int range = 0; range < 4; ++range) for (const Sound* x : { &std::as_const (plain), &std::as_const (thin) })
        {
            if (hz < kLowest[range]) continue;
            ++notes;
            bool bad = false;
            listen (*x, range, 0.13, [&] (const auto& e, double) { if (! e.note || std::abs (1200.0 * std::log2 (kFs / e.period / hz)) > 50.0) bad = true; });
            if (bad && octaves++ < 12) which += label (" %s%.0f", name.c_str(), hz);
        }
    }
    between (label ("notes with a wrong octave or none, of %d up to C6%s", notes, which.c_str()).c_str(), octaves, 0, 0);
    {
        // A hoarse voice: every pulse has another length and another height.
        int wrong = 0, all = 0;
        for (const std::string& name : vowelNames()) for (int midi = 40; midi <= 72; midi += 2)
        {
            Vowel v; v.name = name; v.hz = hzOf (100.0 * midi); v.jitter = 0.015; v.shimmer = 0.12;
            listen (vowel (kFs, 0.4, v), 2, 0.13, [&] (const auto& e, double) { ++all; wrong += ! e.note || std::abs (1200.0 * std::log2 (kFs / e.period / v.hz)) > 100.0; });
        }
        between ("jitter 1.5 %, shimmer 12 %: wrong estimates, %", 100.0 * wrong / all, 0, 1);
    }

    const auto taken = [&] (const Sound& x) { int yes = 0, all = 0; listen (x, 2, 0.1, [&] (const auto& e, double) { ++all; yes += e.note; }); return 100.0 * yes / all; };
    between ("white noise taken for a note, % of the estimates", taken (atLevel (whiteNoise (48000, 3), -18.0)), 0, 5);
    between ("/s/ taken for a note, %", taken (sibilant (kFs, 1.0, true, -24.0)), 0, 5);
    between ("guitar chord taken for a note, %", taken (guitarChord (2.0)), 0, 5);

    {
        Sound breathy = pureVoice ("a", 205.0, 1.0); mix (breathy, atLevel (whiteNoise (breathy.size(), 31), -30.0));
        int yes = 0, all = 0; double sum = 0.0;
        listen (breathy, 2, 0.1, [&] (const auto& e, double) { ++all; if (e.note) { ++yes; sum += std::pow (1200.0 * std::log2 (kFs / e.period / 205.0), 2.0); } });
        between ("a voice with noise 12 dB below it: heard, % of the estimates", 100.0 * yes / all, 99, 100);
        between ("   rms error, cents", std::sqrt (sum / std::max (1, yes)), 0, 5);
    }
    // The estimate belongs to a moment: with vibrato a wrong moment is a wrong pitch.
    double sum = 0.0; int n = 0;
    listen (voice ("a", 142.0, 1.0, kFs, 40.0), 2, 0.1, [&] (const auto& e, double t)
    {
        const double hz = 142.0 * std::exp2 (40.0 * std::sin (2.0 * kPi * 5.5 * t) / 1200.0), off = 1200.0 * std::log2 (kFs / e.period / hz);
        if (e.note) { sum += off * off; ++n; }
    });
    between ("vibrato of 40 cents: rms error against the sung pitch, cents", std::sqrt (sum / n), 0.0, 4.0);
}

// --- True Note ----------------------------------------------------------------------------------------
void testTune()
{
    section ("True Note");
    const auto mixture = [] (double fs) { return join ({ voice ("e", 185.0, 0.25, fs, 40.0, 0.004), sibilant (fs, 0.1, true, -24.0), voice ("a", 240.0, 0.25, fs, 20.0, 0.004) }); };
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const Sound x = mixture (fs);
        double worst = -300.0; int wrong = 0;
        for (int range = 0; range < 4; ++range)
        {
            Player p ("vocal.tune", { { "amount", 0 }, { "range", range } }, fs);
            wrong += p.effect().latencySamples() != delayOf (fs, range);
            worst = std::max (worst, differenceDb (p.play (x).l, x, delayOf (fs, range), 0.0, 0.6, fs));
        }
        between (label ("Amount 0 at %.1f kHz, four Ranges: change against the delayed input, dB", fs / 1000.0).c_str(), worst, -300.0, -100.0);
        between ("   Ranges with a wrong latencySamples()", wrong, 0, 0);
    }

    // Five notes in C major, sung 25 to 45 cents off with 40 cents of vibrato.
    constexpr double note[] { 4800, 5200, 5500, 5300, 5000 }, off[] { 35, -40, 30, -25, 45 }, length = 0.6;
    Vowel v; v.vibratoCents = 40.0; v.jitter = 0.003; v.shimmer = 0.02;
    v.melody = [&] (double t) { const size_t i = std::min<size_t> (4, (size_t) (t / length)); return hzOf (note[i] + off[i]); };
    const Sound song = vowel (kFs, 5 * length + 0.05, v);
    const double late = delayOf (kFs, 2) / kFs;
    struct Song { double meanError = 0.0, kept = 0.0, least = 1.0e9, most = 0.0; };
    const auto sing = [&] (const Settings& s, double share)
    {
        Song r;
        const Sound y = run ("vocal.tune", s, song).l;
        for (size_t i = 0; i < 5; ++i)
        {
            const double from = (double) i * length + 0.2, to = from + 2.0 / 5.5; // two whole vibrato periods
            const Curve in = curve (song, from, to, hzOf (note[i])), out = curve (y, from + late, to + late, hzOf (note[i]));
            r.meanError = std::max (r.meanError, std::abs (out.mean - note[i] - share * off[i]));
            const double k = 100.0 * out.spread / in.spread;
            r.least = std::min (r.least, k); r.most = std::max (r.most, k);
        }
        return r;
    };
    const Settings inC { { "key", 0 }, { "scale", 1 }, { "speed", 0 } };
    const auto with = [&] (std::initializer_list<std::pair<const char*, double>> more) { Settings s = inC; s.insert (s.end(), more); return s; };
    Song r = sing (inC, 0.0);
    between ("melody, Speed 0: largest error of a note, cents", r.meanError, 0, 3);
    between ("   vibrato kept, least, %", r.least, 90, 110);
    between ("   vibrato kept, most, %", r.most, 90, 110);
    r = sing (with ({ { "speed", 40 } }), 0.0);
    between ("melody, Speed 40: largest error, cents", r.meanError, 0, 3);
    r = sing (with ({ { "vibrato", 0 } }), 0.0);
    between ("Vibrato 0: left, most, %", r.most, 0, 30);
    r = sing (with ({ { "vibrato", 200 } }), 0.0);
    between ("Vibrato 200: least, %", r.least, 185, 215);
    r = sing (with ({ { "amount", 50 } }), 0.5);
    between ("Amount 50: distance from half the error, cents", r.meanError, 0, 2.5);

    // The display says which note is aimed at. In the melody every note is found within
    // 60 ms, without a stop at a wrong one after that.
    {
        Player p ("vocal.tune", with ({ { "speed", 40 } }));
        double slowest = 0.0;
        for (size_t at = 0; at + 64 <= song.size(); at += 64)
        {
            p.play (Sound (song.begin() + (std::ptrdiff_t) at, song.begin() + (std::ptrdiff_t) at + 64));
            const double t = (double) (at + 64) / kFs - late;
            const size_t i = std::min<size_t> (4, (size_t) (std::max (0.0, t) / length));
            const double here = t - (double) i * length;       // in the last 20 ms the next note is heard already
            if (t > 0.0 && here < length - 0.02 && std::abs (100.0 * p.readout (1) - note[i]) > 1.0) slowest = std::max (slowest, here);
        }
        between ("melody: last moment of a note with another target, ms after its start", 1000.0 * slowest, 0, 60);
    }
    // One held note may not be taken for two, whatever the vibrato does and however far
    // off it is sung. With a window of fixed length some of these swung from semitone to
    // semitone with every cycle.
    {
        int changes = 0; double least = 1.0e9, most = 0.0; std::string where;
        for (double depth : { 30.0, 60.0, 100.0 }) for (double rate : { 4.4, 5.0, 6.5, 7.5 }) for (double away : { -40.0, 0.0, 35.0 })
        {
            Vowel w; w.hz = hzOf (5700.0 + away); w.vibratoCents = depth; w.vibratoHz = rate; w.jitter = 0.003; w.shimmer = 0.02;
            const Sound held = vowel (kFs, 1.6, w);
            Player p ("vocal.tune", { { "speed", 0 } });
            Sound y; double last = 0.0; int here = 0;
            for (size_t at = 0; at + 64 <= held.size(); at += 64)
            {
                const Sound part = p.play (Sound (held.begin() + (std::ptrdiff_t) at, held.begin() + (std::ptrdiff_t) at + 64)).l;
                y.insert (y.end(), part.begin(), part.end());
                if (at < 33600) continue;                    // 0.7 s: the length of a cycle is known
                const double target = p.readout (1);
                here += last != 0.0 && target != last; last = target;
            }
            changes += here;
            if (here > 0) { where += label (" %.0f/%.1f%+.0f", depth, rate, away); continue; }
            const double from = 0.75, to = from + 3.0 / rate, k = 100.0 * curve (y, from + late, to + late, 220.0).spread / curve (held, from, to, 220.0).spread;
            least = std::min (least, k); most = std::max (most, k);
        }
        between (label ("36 held notes, vibrato 30 to 100 cents, 4.4 to 7.5 Hz: changes of the target%s", where.c_str()).c_str(), changes, 0, 0);
        between ("   vibrato kept, least, %", least, 90, 110);
        between ("   vibrato kept, most, %", most, 90, 110);
    }

    // 30 cents sharp, then the next note 30 cents flat.
    Vowel j; j.jitter = j.shimmer = 0.0; j.melody = [] (double t) { return hzOf (t < 0.8 ? 4830.0 : 5170.0); };
    const Sound jump = vowel (kFs, 1.8, j);
    const auto reached = [&] (double speed)
    {
        const Sound y = run ("vocal.tune", with ({ { "speed", speed } }), jump).l;
        for (double t = 0.012; t < 0.9; t += 0.004) if (std::abs (pitchAt (y, 0.8 + late + t, hzOf (5200.0)) - 5200.0) < 60.0 / std::exp (1.0)) return 1000.0 * t;
        return 1.0e4;
    };
    between ("Speed 0: next note reached to a third, ms", reached (0.0), 0, 45);
    between ("Speed 150: the same, ms", reached (150.0), 140, 200);

    const Sound sharp = pureVoice ("a", hzOf (7010.0), 0.8);
    const auto settled = [&] (const Settings& s) { return curve (run ("vocal.tune", s, sharp).l, 0.4, 0.7, 480.0).mean; };
    between ("A#4 plus 10 cents in C major is B4, cents from it", settled (inC) - 7100.0, -3, 3);
    between ("A#4 plus 10 cents, Chromatic, cents from A#4", settled ({ { "scale", 0 }, { "speed", 0 } }) - 7000.0, -3, 3);
    between ("Reference 432: A4 at 440 Hz goes to, cents from 432 Hz", curve (run ("vocal.tune", { { "speed", 0 }, { "reference", 432 } }, pureVoice ("a", 436.0, 0.8)).l, 0.4, 0.7, 432.0).mean - centsOf (432.0), -3, 3);

    // 80 to 1000 Hz, voice and Range as a singer would choose them.
    double worst = 0.0;
    for (double hz : { 82.4, 98.0, 123.5, 164.8, 220.0, 311.1, 440.0, 622.3, 830.6, 987.8 })
    {
        const double target = 100.0 * std::round (centsOf (hz) / 100.0);
        const Sound x = pureVoice (hz < 300.0 ? "a" : "e", hzOf (target - 35.0), 0.8);
        const double e = curve (run ("vocal.tune", { { "speed", 0 }, { "range", 2 } }, x).l, 0.35, 0.75, hzOf (target)).mean - target;
        std::printf ("      %6.1f Hz sung 35 cents flat: %+.2f cents left\n", hz, e);
        worst = std::max (worst, std::abs (e));
    }
    between ("80 to 1000 Hz: largest error, cents", worst, 0, 2);

    {
        const Sound e = voice ("e", 131.5, 1.2);
        between ("Formant +4: formants move by, semitones", formantShift (harmonics (run ("vocal.tune", { { "speed", 0 }, { "formant", 4 } }, e).l, hzOf (4800.0), 0.8), "e"), 3.4, 4.6);
        // An A1 lies below the lowest note of the Range and has to be left alone.
        const Sound deep = voice ("a", 55.0, 0.8, kFs, 0.0, 0.003);
        between ("55 Hz in Range Mid: change against the delayed input, dB", differenceDb (run ("vocal.tune", { { "speed", 0 }, { "range", 1 }, { "key", 1 }, { "scale", 9 } }, deep).l, deep, delayOf (kFs, 1), 0.1, 0.8), -300, -60);
    }
    // Strings, and what is not a note.
    worst = 0.0;
    const struct { double cents; int range; } strings[] { { 4000, 2 }, { 5500, 2 }, { 7600, 2 }, { 2800, 3 }, { 2300, 3 }, { 4300, 3 } };
    for (const auto& s : strings)
    {
        const Sound y = run ("vocal.tune", { { "speed", 0 }, { "range", s.range } }, string (kFs, 1.4, hzOf (s.cents - 30.0), -18.0)).l;
        double e = 0.0;
        for (int k = 0; k < 14; ++k) e += (periodAt (y, 0.5 + 0.05 * k, hzOf (s.cents)) - s.cents) / 14.0;
        std::printf ("      string at %.1f Hz: %+.2f cents left\n", hzOf (s.cents - 30.0), e);
        worst = std::max (worst, std::abs (e));
    }
    between ("strings 30 cents flat, E2 G3 E5, E1 B0 G2: largest error, cents", worst, 0, 2);
    const Sound chord = guitarChord (2.0);
    const Sound passed = run ("vocal.tune", { { "speed", 0 } }, chord).l;
    int same = 0, frames = 0;
    for (double t = 0.05; t < 1.9; t += 0.02) { ++frames; same += differenceDb (passed, chord, delayOf (kFs, 2), t, t + 0.02) < -60.0; }
    between ("guitar chord: unchanged, % of the time", 100.0 * same / frames, 95, 100);
}

// --- Register Shift --------------------------------------------------------------------------------------
void testRegister()
{
    section ("Register Shift");
    const Sound e = voice ("e", 130.0, 1.2), s = join ({ e, sibilant (kFs, 0.3, true, -24.0) });
    double identity = -300.0;
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 }) for (int range = 0; range < 4; ++range)
    {
        const Sound x = join ({ voice ("e", 185.0, 0.3, fs, 40.0, 0.004), sibilant (fs, 0.1, true, -24.0) });
        Player p ("vocal.register", { { "formant", 0 }, { "range", range } }, fs);
        if (p.effect().latencySamples() != delayOf (fs, range)) identity = 0.0;
        identity = std::max (identity, differenceDb (p.play (x).l, x, delayOf (fs, range), 0.0, 0.4, fs));
    }
    between ("all at 0, 16 rates and Ranges: change against the delayed input, dB", identity, -300, -100);

    double pitchError = 0.0, shape = 0.0, place = 0.0, level = 0.0;
    for (double shift : { -12.0, -5.0, 2.0, 7.0, 12.0 })
    {
        const Sound y = run ("vocal.register", { { "pitch", shift }, { "formant", 0 } }, e).l;
        const double hz = 130.0 * std::exp2 (shift / 12.0), cents = curve (y, 0.5, 1.0, hz, 0.05).mean - centsOf (hz);
        const Harmonics h = harmonics (y, hz, 0.8);
        const double error = envelopeError (h, "e", 1.0), moved = formantShift (h, "e"), loud = loudness (y, 0.5, 1.1) - loudness (e, 0.5, 1.1);
        std::printf ("      Pitch %+3.0f: %+.2f cents, envelope error %.2f dB, formants at %+.2f semitones, level %+.2f dB\n", shift, cents, error, moved, loud);
        pitchError = std::max (pitchError, std::abs (cents)); shape = std::max (shape, error); place = std::max (place, std::abs (moved)); level = std::max (level, std::abs (loud));
    }
    between ("Pitch -12 to +12: largest pitch error, cents", pitchError, 0, 3);
    between ("   formants stay: envelope error, dB rms", shape, 0, 3.5);
    between ("   formants stay: largest move, semitones", place, 0, 0.6);
    between ("   level against the input, dB", level, 0, 1);

    pitchError = shape = place = 0.0;
    for (double shift : { -4.0, 4.0 })
    {
        const Sound y = run ("vocal.register", { { "formant", shift } }, e).l;
        const Harmonics h = harmonics (y, 130.0, 0.8);
        const double cents = curve (y, 0.5, 1.0, 130.0, 0.05).mean - centsOf (130.0), error = envelopeError (h, "e", std::exp2 (shift / 12.0)), moved = formantShift (h, "e");
        std::printf ("      Formant %+2.0f: %+.2f cents, envelope error %.2f dB, formants at %+.2f semitones\n", shift, cents, error, moved);
        pitchError = std::max (pitchError, std::abs (cents)); shape = std::max (shape, error); place = std::max (place, std::abs (moved - shift));
    }
    between ("Formant -4 and +4: pitch error, cents", pitchError, 0, 2);
    between ("   envelope error against the moved filter, dB rms", shape, 0, 3.5);
    between ("   formants away from where they should be, semitones", place, 0, 0.6);
    between ("Fine +37, cents", curve (run ("vocal.register", { { "fine", 37 }, { "formant", 0 } }, e).l, 0.5, 1.0, 130.0, 0.05).mean - centsOf (130.0), 36, 38);
    {
        const Sound y = run ("vocal.register", { { "pitch", 3 }, { "formant", 0 }, { "link", 1 } }, e).l;
        between ("Link, Pitch +3: formants go along, semitones", formantShift (harmonics (y, 130.0 * std::exp2 (0.25), 0.8), "e"), 2.4, 3.6);
        const Sound hiss = run ("vocal.register", { { "pitch", -6 }, { "formant", 0 }, { "link", 1 } }, s).l, plain = run ("vocal.register", { { "pitch", -6 }, { "formant", 0 } }, s).l;
        const auto centre = [] (const Sound& x) { double a = 0.0, b = 0.0, f = 1000.0; for (double v : bandLevels (x, 1.21 - 0.05, 1000.0, 20000.0)) { const double p = std::pow (10.0, 0.1 * v); a += p * std::log2 (f); b += p; f *= std::exp2 (1.0 / 3.0); } return 12.0 * a / b; };
        between ("   /s/ with Link against without, semitones", centre (hiss) - centre (plain), -7, -3);
    }

    // The same without any idea of what the mouth is like: a voice that glides over a
    // third fills the gaps between its harmonics, and the mean spectrum of the output is
    // moved until its slopes fit those of the input.
    {
        const auto slopes = [] (const Sound& x)
        {
            constexpr int n = 4096;
            std::vector<double> p ((size_t) n / 2, 0.0), level, slope;
            for (size_t at = 9600; at + n < x.size(); at += n / 4)
            {
                std::vector<Complex> d ((size_t) n);
                for (int i = 0; i < n; ++i) d[(size_t) i] = x[at + (size_t) i] * (0.5 - 0.5 * std::cos (2.0 * kPi * i / n));
                bench::Fft::of (n).forward (d);
                for (size_t k = 0; k < p.size(); ++k) p[k] += std::norm (d[k]);
            }
            for (int j = 0; j < 240; ++j)                     // 150 Hz upwards, 48 places in an octave
            {
                const double f = 150.0 * std::exp2 (j / 48.0) * n / kFs;
                double s = 1.0e-20, w = 1.0e-9;
                for (int k = (int) (0.88 * f); k <= (int) (1.13 * f) + 1; ++k) { const double u = std::log2 (std::max (k, 1) / f) / 0.18; if (std::abs (u) < 1.0) { const double g = 0.5 + 0.5 * std::cos (kPi * u); s += g * p[(size_t) k]; w += g; } }
                level.push_back (10.0 * std::log10 (s / w));
            }
            for (size_t j = 0; j < level.size(); ++j) slope.push_back (j == 0 || j + 1 == level.size() ? 0.0 : std::clamp (level[j + 1] - level[j - 1], -3.0, 3.0));
            return slope;
        };
        double worstPlace = 0.0; std::string all;
        for (const char* name : { "a", "e", "i", "u" })
        {
            Vowel v; v.name = name; v.jitter = 0.003; v.melody = [] (double t) { return 100.0 * std::exp2 (0.33 * std::sin (kPi * t / 1.5)); };
            const Sound x = vowel (kFs, 3.2, v);
            const auto before = slopes (x);
            for (const auto& [formant, shift] : { std::pair { -7.0, 0.0 }, { -3.0, 0.0 }, { 3.0, 0.0 }, { 7.0, 0.0 }, { 0.0, -7.0 }, { 0.0, 5.0 }, { 0.0, 12.0 }, { -3.0, -7.0 }, { 7.0, 5.0 } })
            {
                const auto after = slopes (run ("vocal.register", { { "pitch", shift }, { "formant", formant } }, x).l);
                double best = -2.0; int at = 0;
                for (int move = -40; move <= 40; ++move)
                {
                    double ab = 0.0, aa = 1.0e-9, bb = 1.0e-9;
                    for (int j = 20; j < 212; ++j) { if (j + move < 0 || j + move >= 240) continue; const double a = before[(size_t) j], b = after[(size_t) (j + move)]; ab += a * b; aa += a * a; bb += b * b; }
                    if (ab / std::sqrt (aa * bb) > best) { best = ab / std::sqrt (aa * bb); at = move; }
                }
                const double off = 0.25 * at - formant;
                if (std::abs (off) > 0.5) all += label (" /%s/ %+.0f at pitch %+.0f: %+.2f", name, formant, shift, 0.25 * at);
                worstPlace = std::max (worstPlace, std::abs (off));
            }
        }
        between (label ("four vowels, nine settings: formants away from where they should be, semitones%s", all.c_str()).c_str(), worstPlace, 0, 0.8);
    }
    // From moment to moment as well: vibrato of 100 cents, shifted by less than a semitone,
    // where a grain has to be left out or repeated now and then.
    {
        double sum = 0.0; int n = 0;
        for (double hz : { 146.8, 220.0 }) for (double shift : { -40.0, 40.0 })
        {
            const Sound y = run ("vocal.register", { { "fine", shift }, { "formant", 0 } }, voice ("a", hz, 1.3, kFs, 100.0)).l;
            for (double t = 0.3; t < 1.2; t += 0.004)
            {
                const double sung = centsOf (hz) + 100.0 * std::sin (2.0 * kPi * 5.5 * (t - delayOf (kFs, 2) / kFs));
                sum += std::pow (pitchAt (y, t, hzOf (sung + shift), kFs, 3.0) - sung - shift, 2.0); ++n;
            }
        }
        between ("vibrato of 100 cents, Fine -40 and +40: rms distance from the sung curve, cents", std::sqrt (sum / n), 0, 6.5);
    }

    // Every pitch from 80 to 1000 Hz, a fifth of a tone off the grid.
    double worst = 0.0;
    for (double hz : { 80.0, 113.0, 160.0, 226.0, 320.0, 453.0, 640.0, 800.0, 1000.0 }) for (double shift : { -3.4, 4.7 })
    {
        const double want = centsOf (hz) + 100.0 * shift;
        const double got = curve (run ("vocal.register", { { "pitch", shift }, { "formant", 0 } }, pureVoice ("a", hz, 0.7)).l, 0.4, 0.6, hzOf (want), 0.05).mean;
        if (std::abs (got - want) > 1.0) std::printf ("      %.0f Hz by %+.1f semitones: %+.2f cents\n", hz, shift, got - want);
        worst = std::max (worst, std::abs (got - want));
    }
    between ("80 to 1000 Hz, -3.4 and +4.7 semitones: largest error, cents", worst, 0, 3);
}

// --- borders between note and no note ------------------------------------------------------------------------
void testBorders()
{
    section ("Borders");
    // Everything in here lies below 4 kHz, so whatever appears above 9 kHz is a click.
    Sound dull = atLevel (whiteNoise ((size_t) (0.25 * kFs), 21), -20.0);
    dsp::Biquad low; low.lowpass (kFs, 1500.0, 0.54); filter (dull, low); low.lowpass (kFs, 1500.0, 1.31); filter (dull, low); low.lowpass (kFs, 1500.0, 0.7); filter (dull, low);
    // Round fades: a straight one has corners, and those are clicks of their own.
    const auto round = [] (Sound s)
    {
        const size_t n = (size_t) (0.012 * kFs);
        for (size_t i = 0; i < n; ++i) { const double g = std::pow (std::sin (0.5 * kPi * ((double) i + 0.5) / (double) n), 4.0); s[i] *= g; s[s.size() - 1 - i] *= g; }
        return s;
    };
    dull = round (atLevel (dull, -22.0));
    const auto word = [&round] (double hz) { return round (voice ("u", hz, 0.35, kFs, 30.0, 0.003)); };
    const Sound x = join ({ word (146.0), dull, word (196.0), silence (kFs, 0.12), word (146.0), dull, word (110.0), silence (kFs, 0.1) });
    const double borders[] { 0.0, 0.35, 0.60, 0.95, 1.07, 1.42, 1.67, 2.02 };
    const auto clicks = [&] (Sound y, double late, double& steady)
    {
        dsp::Biquad q;
        for (double Q : { 0.54, 1.31 }) { q.highpass (kFs, 9000.0, Q); filter (y, q); }
        double worst = 0.0; steady = 0.0;
        const auto peak = [&] (double from, double to) { double p = 0.0; for (size_t i = (size_t) (std::max (0.0, from) * kFs); i < (size_t) (to * kFs) && i < y.size(); ++i) p = std::max (p, std::abs (y[i])); return p; };
        for (double b : borders) worst = std::max (worst, peak (b + late - 0.04, b + late + 0.05));
        for (double middle : { 0.18, 0.78, 1.25, 1.85 }) steady = std::max (steady, peak (middle + late - 0.08, middle + late + 0.08));
        return worst;
    };
    const double late = delayOf (kFs, 2) / kFs;
    const struct { const char* name; const char* id; Settings s; } cases[] {
        { "True Note, half a semitone away", "vocal.tune", { { "speed", 0 }, { "vibrato", 0 }, { "key", 1 }, { "scale", 9 } } },
        { "Register Shift +5", "vocal.register", { { "pitch", 5 }, { "formant", 0 } } },
        { "Register Shift -5, Formant -3", "vocal.register", { { "pitch", -5 }, { "formant", -3 } } },
        { "Chord Voices, 3rd and 5th", "vocal.harmony", { { "level2", -6 }, { "timing2", 0 }, { "lead", -60 } } },
        { "Shadow Take", "vocal.doubler", { { "dry", -60 }, { "time", 5 } } },
    };
    double ownSteady = 0.0;
    const double own = db (clicks (x, 0.0, ownSteady));
    std::printf ("      the input itself: %.0f dBFS at the borders", own);
    std::printf (", %.0f in the notes\n", db (ownSteady));
    for (const auto& c : cases)
    {
        double steady = 0.0;
        const double worst = clicks (run (c.id, c.s, x).l, late, steady);
        between (label ("%s: peak above 9 kHz at a border, dBFS (in the notes %.0f)", c.name, db (steady)).c_str(), db (worst), -300.0, std::max (own, db (steady)) + 3.0);
    }
    {
        // Turning the Range changes the delay in the middle of a note.
        Player p ("vocal.register", { { "pitch", 3 }, { "formant", 0 }, { "range", 1 } });
        const Sound u = voice ("u", 146.0, 1.3, kFs, 30.0, 0.003);
        Sound y = p.play (Sound (u.begin(), u.begin() + 19200)).l;
        double steady = 0.0;
        for (int k = 0; k < 3; ++k)
        {
            p.set ("range", 3 - k);
            const Sound more = p.play (Sound (u.begin() + 19200 + 14400 * k, u.begin() + 33600 + 14400 * k)).l;
            y.insert (y.end(), more.begin(), more.end());
        }
        dsp::Biquad q; for (double Q : { 0.54, 1.31 }) { q.highpass (kFs, 9000.0, Q); filter (y, q); }
        double worst = 0.0;
        for (size_t i = 2400; i < y.size(); ++i) { const double t = (double) i / kFs; const bool turned = (t > 0.4 && t < 0.5) || (t > 0.7 && t < 0.8) || (t > 1.0 && t < 1.1); (turned ? worst : steady) = std::max (turned ? worst : steady, std::abs (y[i])); }
        between ("Range turned in the middle of a note: above 9 kHz against the rest, dB", db (worst) - db (steady), -300, 6);
    }
    {
        // Would a click be found? The same shift, switched at the borders without a fade.
        const Sound shifted = run ("vocal.register", { { "pitch", 5 }, { "formant", 0 } }, x).l;
        Sound hard = shifted;
        for (size_t i = 0; i < hard.size(); ++i)
        {
            const double t = (double) i / kFs - late - 0.02;
            const bool note = (t >= 0.0 && t < 0.31) || (t >= 0.60 && t < 0.91) || (t >= 1.07 && t < 1.38) || (t >= 1.67 && t < 1.98);
            if (! note) hard[i] = i >= (size_t) delayOf (kFs, 2) ? x[i - (size_t) delayOf (kFs, 2)] : 0.0;
        }
        double steady = 0.0;
        const double worst = clicks (hard, late, steady);
        between ("the same with hard switches: border above the notes, dB", db (worst) - db (steady), 12, 200);
    }
}

// --- Chord Voices ----------------------------------------------------------------------------------------------
void testHarmony()
{
    section ("Chord Voices");
    constexpr int lead[8] { 48, 50, 52, 53, 55, 57, 59, 60 };
    const struct { const char* name; int choice; int note[8]; } want[] {
        { "3rd up",      9,  { 52, 53, 55, 57, 59, 60, 62, 64 } },
        { "5th up",      11, { 55, 57, 59, 60, 62, 64, 65, 67 } },
        { "4th down",    4,  { 43, 45, 47, 48, 50, 52, 53, 55 } },
        { "Octave down", 0,  { 36, 38, 40, 41, 43, 45, 47, 48 } },
        { "Octave up",   14, { 60, 62, 64, 65, 67, 69, 71, 72 } },
    };
    constexpr double length = 0.55;
    Vowel v; v.vibratoCents = 35.0; v.jitter = 0.003; v.shimmer = 0.02;
    v.melody = [&] (double t) { return hzOf (100.0 * lead[std::min<size_t> (7, (size_t) (t / length))] + 12.0); };
    const Sound song = vowel (kFs, 8 * length + 0.05, v);
    const double late = delayOf (kFs, 2) / kFs;
    const Settings alone { { "lead", -60 }, { "level1", 0 }, { "tune", 0 }, { "loose", 0 } };
    const auto with = [&] (std::initializer_list<std::pair<const char*, double>> more) { Settings s = alone; s.insert (s.end(), more); return s; };
    double levelError = 0.0;
    for (const auto& w : want)
    {
        const Out y = run ("vocal.harmony", with ({ { "interval1", w.choice } }), song);
        double worst = 0.0, levels[8] {};
        for (size_t i = 0; i < 8; ++i)
        {
            const double from = (double) i * length + 0.17 + late, to = from + 2.0 / 5.5;
            worst = std::max (worst, std::abs (curve (y.l, from, to, hzOf (100.0 * w.note[i])).mean - 100.0 * w.note[i] - 12.0));
            levels[i] = loudness (y.power(), from, to) - loudness (song, from - late, to - late);
            levelError = std::max (levelError, std::abs (levels[i]));
        }
        between (label ("C major scale, %s: largest error, cents", w.name).c_str(), worst, 0, 4);
        std::printf ("      level against the lead, dB:"); for (double l : levels) std::printf (" %+.2f", l); std::printf ("\n");
    }
    between ("level of a voice at 0 dB against the lead, both sides together, dB", levelError, 0, 1);
    const auto single = [&] (double sung, std::initializer_list<std::pair<const char*, double>> more, double guess) { return curve (run ("vocal.harmony", with (more), voice ("a", hzOf (sung), 0.8)).l, 0.4, 0.7, hzOf (guess), 0.02).mean; };
    between ("A minor, A3, 3rd up: C4, cents from it", single (5700, { { "key", 9 }, { "scale", 1 } }, 6000) - 6000, -4, 4);
    between ("E minor, E3, 6th up: C4, cents from it", single (5200, { { "key", 4 }, { "scale", 1 }, { "interval1", 12 } }, 6000) - 6000, -4, 4);
    between ("Parallel, C#4, 3rd up: F4, cents from it", single (6100, { { "scale", 10 } }, 6500) - 6500, -4, 4);
    between ("C major pentatonic, E3, 5th up: C4, cents from it", single (5200, { { "scale", 8 }, { "interval1", 11 } }, 6000) - 6000, -4, 4);
    between ("   Octave up: E4, cents from it", single (5200, { { "scale", 8 }, { "interval1", 14 } }, 6400) - 6400, -4, 4);
    between ("Tune 100, sung 30 cents sharp: cents from the note", single (5730, { { "tune", 100 } }, 6000) - 6000, -4, 4);
    between ("Tune 0, sung 30 cents sharp: cents from the note", single (5730, {}, 6000) - 6000, 26, 34);

    {
        const Curve c = curve (run ("vocal.harmony", with ({ { "interval1", 7 }, { "loose", 100 } }), voice ("e", 130.81, 30.5)).l, 0.5, 30.2, 130.81, 0.1);
        between ("Loose 100: rms of the pitch over 30 s, cents", c.spread, 7.4, 8.6);
        const Sound y = run ("vocal.harmony", with ({ { "interval1", 7 }, { "formant", 3 } }), voice ("e", 130.81, 1.2)).l;
        between ("Formant +3: formants of the voice move by, semitones", formantShift (harmonics (y, 130.81, 0.8), "e"), 2.4, 3.6);
    }
    const Sound x = join ({ voice ("e", 185.0, 0.4, kFs, 30.0, 0.004), sibilant (kFs, 0.2, true, -24.0) });
    {
        Player p ("vocal.harmony", {});
        const Sound impulse = [] { Sound s = silence (kFs, 0.2); s[100] = 0.5; return s; }();
        const Sound y = p.play (impulse).l;
        double before = 0.0; for (size_t i = 0; i < 100; ++i) before = std::max (before, std::abs (y[i]));
        between ("Direct: the lead at sample 0", std::abs (y[100] - 0.5) + before, 0, 1.0e-6);
        between ("   latencySamples()", p.effect().latencySamples(), 0, 0);
        between ("   readout: delay of the voice, ms", p.readout (0), 14.18, 14.2);
    }
    for (int range = 0; range < 4; ++range)
    {
        Player p ("vocal.harmony", with ({ { "interval1", 7 }, { "pan1", 0 }, { "leadPath", 1 }, { "range", range }, { "consonants", 0 } }));
        const Sound y = scaled (p.play (x).l, std::sqrt (2.0));
        between (label ("Aligned, %s, Unison alone: change against the delayed input, dB", kRangeNames[range]).c_str(), differenceDb (y, x, p.effect().latencySamples(), 0.0, 0.6), -300, -60);
    }
    {
        Player p ("vocal.harmony", { { "level1", -60 }, { "leadPath", 1 } });
        between ("Aligned: the lead alone against the delayed input, dB", differenceDb (p.play (x).l, x, delayOf (kFs, 2), 0.0, 0.6), -300, -120);
    }
    {
        const Sound burst = join ({ silence (kFs, 0.1), atLevel (whiteNoise (4800, 5), -18.0), silence (kFs, 0.2) });
        const auto start = [&] (double ms) { const Sound y = run ("vocal.harmony", with ({ { "timing1", ms } }), burst).l; for (size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > 0.02) return 1000.0 * (double) i / kFs; return 0.0; };
        between ("Timing 40 against 0, ms", start (40.0) - start (0.0), 39.5, 40.5);
    }
    between ("Pan -100: right side, dBFS", loudness (run ("vocal.harmony", with ({ { "pan1", -100 } }), x).r, 0.1, 0.6), -300, -100);
    between ("all voices off: change of the input, dB", differenceDb (run ("vocal.harmony", { { "level1", -60 } }, x).l, x, 0, 0.0, 0.6), -300, -120);
    {
        const Sound hiss = sibilant (kFs, 0.5, true, -24.0);
        const auto level = [&] (double c) { return loudness (run ("vocal.harmony", with ({ { "consonants", c } }), hiss).l, 0.2, 0.45); };
        between ("Consonants -24 against 0 on /s/, dB", level (-24.0) - level (0.0), -25, -23);
    }
}

// --- Shadow Take ---------------------------------------------------------------------------------------------------
void testDoubler()
{
    section ("Shadow Take");
    const Settings alone { { "voices", 1 }, { "dry", -60 }, { "level", 0 }, { "width", 100 }, { "bodies", 0 }, { "ownVibrato", 0 }, { "scatter", 0 }, { "consonants", 0 } };
    const auto with = [&] (std::initializer_list<std::pair<const char*, double>> more) { Settings s = alone; s.insert (s.end(), more); return s; };
    const Sound longVowel = voice ("e", 130.81, 30.5);
    for (double cents : { 4.0, 8.0, 25.0 })
    {
        const Curve c = curve (run ("vocal.doubler", with ({ { "detune", cents } }), longVowel).l, 0.5, 30.2, 130.81, 0.1);
        between (label ("Detune %.0f: rms of the pitch over 30 s, cents", cents).c_str(), std::sqrt (c.spread * c.spread + std::pow (c.mean - centsOf (130.81), 2.0)), 0.94 * cents, 1.06 * cents);
    }
    {
        // Two sides of four takes, and two takes that are known: the other two follow.
        const Settings four = with ({ { "voices", 4 } }), two = with ({ { "voices", 2 } });
        const Out a = run ("vocal.doubler", two, longVowel), b = run ("vocal.doubler", four, longVowel);
        const double p = std::cos (kPi / 6.0), q = std::cos (kPi / 3.0), g2 = std::sqrt (2.0);
        std::array<Sound, 4> take; for (auto& t : take) t.resize (longVowel.size());
        for (size_t i = 0; i < longVowel.size(); ++i)
        {
            take[0][i] = g2 * a.l[i]; take[1][i] = g2 * a.r[i];
            take[2][i] = (2.0 * b.l[i] - take[0][i] - p * take[1][i]) / q;
            take[3][i] = 2.0 * b.r[i] - q * take[1][i] - p * take[2][i];
        }
        std::array<Curve, 4> c;
        for (size_t k = 0; k < 4; ++k) c[k] = curve (take[k], 0.5, 30.2, 130.81, 0.1);
        double most = 0.0, uneven = 0.0;
        for (size_t i = 0; i < 4; ++i)
        {
            uneven = std::max (uneven, std::abs (c[i].spread - 8.0));
            for (size_t j = 0; j < i; ++j)
            {
                double s = 0.0;
                for (size_t k = 0; k < c[i].at.size(); ++k) s += (c[i].at[k] - c[i].mean) * (c[j].at[k] - c[j].mean);
                most = std::max (most, std::abs (s / (double) c[i].at.size() / (c[i].spread * c[j].spread)));
            }
        }
        between ("four takes: largest correlation of two pitch curves", most, 0, 0.5);
        between ("   largest distance of a take from 8 cents rms", uneven, 0, 0.8);
    }
    {
        const Sound burst = join ({ silence (kFs, 0.05), atLevel (whiteNoise (4800, 5), -18.0), silence (kFs, 0.15) });
        Sound cut = burst; dsp::Biquad high; high.highpass (kFs, 120.0, std::sqrt (0.5)); filter (cut, high);
        const auto delayed = [&] (double time, double range, int samples)
        {
            Player p ("vocal.doubler", with ({ { "detune", 0 }, { "time", time }, { "range", range } }));
            const Sound y = scaled (p.play (burst).l, std::sqrt (2.0));
            between (label ("   change against the dry sound %d samples later, dB", samples).c_str(), differenceDb (y, cut, samples, 0.0, 0.25), -300, -60);
            return p.readout (0);
        };
        between ("Time 40: readout, ms", delayed (40.0, 0, 1920), 39.95, 40.05);
        between ("Time 5, Range Low: readout, ms", delayed (5.0, 2, 681), 14.1, 14.3);
    }
    {
        Player p ("vocal.doubler", {});
        Sound impulse = silence (kFs, 0.1); impulse[50] = 0.5;
        const Sound y = p.play (impulse).l;
        double early = 0.0; for (size_t i = 0; i < 680; ++i) early = std::max (early, std::abs (y[i] - impulse[i]));
        between ("impulse: the dry sound first and unchanged, latency 0", early + p.effect().latencySamples(), 0, 1.0e-6);
    }
    const Sound e = voice ("e", 130.81, 1.5);
    for (int n : { 1, 2, 4 })
        between (label ("%d takes at -6 dB: both sides together, dBFS", n).c_str(), loudness (run ("vocal.doubler", { { "voices", n }, { "dry", -60 } }, e).power(), 0.4, 1.4), -25.5, -22.5);
    {
        const Sound s = sibilant (kFs, 0.6, true, -24.0);
        const auto level = [&] (double c) { return loudness (run ("vocal.doubler", with ({ { "consonants", c } }), s).l, 0.2, 0.55); };
        between ("Consonants -24 against 0 on /s/, dB", level (-24.0) - level (0.0), -25.5, -22.5);
        const Out m = run ("vocal.doubler", { { "voices", 3 }, { "width", 0 } }, e);
        between ("Width 0: left equals right", std::memcmp (m.l.data(), m.r.data(), sizeof (double) * m.l.size()) == 0, 1, 1);
    }
    {
        // First take: b = -0.6, so the factor is 1 - 0.06 * 0.6, -0.63 semitones.
        const Sound y = run ("vocal.doubler", with ({ { "bodies", 100 }, { "detune", 0 } }), voice ("e", 130.81, 1.2)).l;
        between ("Bodies 100: formants of the first take move by, semitones", formantShift (harmonics (y, 130.81, 0.8), "e"), -0.9, -0.4);
    }
    {
        // Eight words with pauses between them: after every pause the take has another place.
        Sound words; const Sound burst = atLevel (whiteNoise (2400, 5), -18.0);
        for (int k = 0; k < 8; ++k) { const Sound part = join ({ burst, silence (kFs, 0.35) }); words.insert (words.end(), part.begin(), part.end()); }
        const Sound y = run ("vocal.doubler", with ({ { "detune", 0 }, { "time", 30 }, { "scatter", 20 } }), words).l;
        std::vector<double> late;
        for (size_t k = 0; k < 8; ++k)
        {
            const size_t start = k * (2400 + 16800); double top = 0.0; size_t best = 0;
            for (size_t d = 1300; d < 2600; ++d) { double s = 0.0; for (size_t i = 0; i < 2400; i += 3) s += words[start + i] * y[start + i + d]; if (s > top) { top = s; best = d; } }
            late.push_back (1000.0 * (double) best / kFs);
        }
        std::printf ("      places of the take, ms:"); for (double v : late) std::printf (" %.1f", v); std::printf ("\n");
        std::vector<double> sorted = late; std::sort (sorted.begin(), sorted.end());
        double closest = 100.0; for (size_t k = 1; k < 8; ++k) closest = std::min (closest, sorted[k] - sorted[k - 1]);
        between ("Scatter 20: earliest place, ms", sorted.front(), 30, 40);
        between ("   latest place, ms", sorted.back(), 40, 50);
        between ("   two equal places are at least this far apart, ms", closest, 0.02, 20);
    }
    {
        const Sound sung = voice ("e", 130.81, 2.2, kFs, 40.0);
        const double kept = curve (run ("vocal.doubler", with ({ { "detune", 0 } }), sung).l, 0.8, 0.8 + 6.0 / 5.5, 130.81).spread;
        // The take's own vibrato is 20 cents at 4.9 Hz, 14.1 rms.
        const double own = curve (run ("vocal.doubler", with ({ { "detune", 0 }, { "ownVibrato", 100 } }), voice ("e", 130.81, 2.2)).l, 0.8, 0.8 + 6.0 / 4.9, 130.81).spread;
        between ("Own Vibrato 0: the singer's 40 cents, rms", kept, 26, 30);
        between ("Own Vibrato 100 on a steady note: cents rms", own, 12.7, 15.5);
    }
    {
        const Sound chord = guitarChord (3.0), y = run ("vocal.doubler", { { "voices", 1 }, { "dry", -60 }, { "level", 0 } }, chord).power();
        const Sound side = run ("vocal.doubler", { { "voices", 1 }, { "dry", -60 }, { "level", 0 } }, chord).l;
        between ("guitar chord: level of the take, dB", loudness (y, 0.5, 2.8) - loudness (chord, 0.5, 2.8), -2, 2);
        const auto between_ = [] (const Sound& x)
        {
            constexpr int n = 65536; std::vector<Complex> d ((size_t) n);
            for (int i = 0; i < n; ++i) d[(size_t) i] = x[(size_t) i + 30000] * (0.5 - 0.5 * std::cos (2.0 * kPi * i / n));
            bench::Fft::of (n).forward (d);
            double on = 0.0, off = 0.0;
            for (int k = 100; k < 800; ++k)
            {
                bool near = false;
                for (double f : { 110.0, 138.59, 164.81, 220.0 }) for (int h = 1; h < 6; ++h) near = near || std::abs (k * kFs / n - h * f) < 6.0;
                (near ? on : off) += std::norm (d[(size_t) k]);
            }
            return 10.0 * std::log10 (off / on);
        };
        between (label ("   energy between the lines of the chord, dB (input %.0f)", between_ (chord)).c_str(), between_ (side), -300, -40);
    }
}

// --- Side Stage -------------------------------------------------------------------------------------------------------
void testChoir()
{
    section ("Side Stage");
    const Settings alone { { "lead", -60 }, { "vibrato", 0 }, { "level", 0 } };
    const auto with = [&] (std::initializer_list<std::pair<const char*, double>> more) { Settings s = alone; s.insert (s.end(), more); return s; };
    const Sound steady = voice ("e", 130.0, 31.0), e = voice ("e", 130.0, 6.0);
    between ("one singer, Spread 20: mean over 30 s, cents", curve (run ("vocal.choir", with ({ { "singers", 1 }, { "spread", 20 } }), steady).l, 0.5, 30.5, 130.0, 0.1).mean - centsOf (130.0), -13, -9);
    {
        // The pan of the second singer is -1: the left side has it alone, the other is at +0.5.
        const Out y = run ("vocal.choir", with ({ { "singers", 2 }, { "sections", 1 }, { "spread", 0 }, { "width", 100 } }), voice ("e", 130.0, 2.0));
        Sound low (y.l.size());
        const double a = std::cos (kPi / 4.0 * 1.5), b = std::cos (kPi / 4.0 * 0.5);
        for (size_t i = 0; i < low.size(); ++i) low[i] = y.l[i] - y.r[i] * a / b;
        between ("With low: second singer, cents from the octave below", curve (low, 0.6, 1.6, 65.0, 0.1).mean - centsOf (65.0), -4, 4);
        between ("   and really an octave below: the line at 195 Hz against the one at 130 Hz, dB", db (std::abs (line (low, 1.1 * kFs, 195.0, 24000, kFs))) - db (std::abs (line (low, 1.1 * kFs, 130.0, 24000, kFs))), -15, 25);
        between ("   first singer, cents from the lead", curve (y.r, 0.6, 1.6, 130.0, 0.1).mean - centsOf (130.0), -4, 4);
    }
    {
        // First singer: b = 0.3, factor 1 + 0.12 * 0.3 = 0.61 semitones; vibrato of 35 cents, 24.7 rms.
        const Sound s = voice ("e", 130.0, 2.0);
        between ("Bodies 100: formants of the first singer move by, semitones", formantShift (harmonics (run ("vocal.choir", with ({ { "singers", 1 }, { "spread", 0 }, { "bodies", 100 } }), s).l, 130.0, 1.2), "e"), 0.35, 0.9);
        between ("Vibrato 100: cents rms", curve (run ("vocal.choir", with ({ { "singers", 1 }, { "spread", 0 }, { "vibrato", 100 } }), s).l, 0.6, 0.6 + 5.0 / 4.9, 130.0).spread, 22, 27);
    }
    for (int n : { 1, 4, 8, 16 })
        between (label ("%d singers: both sides together against the input, dB", n).c_str(), loudness (run ("vocal.choir", with ({ { "singers", n } }), e).power(), 0.7, 5.7) - loudness (e, 0.7, 5.7), -2, 2);
    const auto widthOfThird = [] (const Sound& x)
    {
        constexpr int n = 1 << 17; std::vector<Complex> d ((size_t) n);
        for (int i = 0; i < n; ++i) d[(size_t) i] = x[(size_t) i + 40000] * (0.5 - 0.5 * std::cos (2.0 * kPi * i / n));
        bench::Fft::of (n).forward (d);
        const int first = (int) (370.0 * n / kFs), last = (int) (410.0 * n / kFs);
        double top = 0.0; for (int k = first; k <= last; ++k) top = std::max (top, std::abs (d[(size_t) k]));
        int lo = last, hi = first; for (int k = first; k <= last; ++k) if (std::abs (d[(size_t) k]) > 0.1 * top) { lo = std::min (lo, k); hi = std::max (hi, k); }
        return 1200.0 * std::log2 ((double) (hi + 1) / lo);
    };
    between ("8 singers, Spread 20: third harmonic at -20 dB is wide, cents", widthOfThird (run ("vocal.choir", with ({ { "spread", 20 } }), e).l), 25, 200);
    between ("   the same of the input, cents", widthOfThird (e), 0, 8);

    const Sound x = join ({ voice ("e", 185.0, 0.4, kFs, 30.0, 0.004), sibilant (kFs, 0.2, true, -24.0) });
    {
        Player p ("vocal.choir", {});
        Sound impulse = silence (kFs, 0.1); impulse[50] = 0.5;
        const Sound y = p.play (impulse).l;
        double early = 0.0; for (size_t i = 0; i < 680; ++i) early = std::max (early, std::abs (y[i] - impulse[i]));
        between ("Direct: the lead first and unchanged, latency 0", early + p.effect().latencySamples(), 0, 1.0e-6);
    }
    for (int range = 0; range < 4; ++range)
    {
        // The quietest choir there is, far below the lead, and taken off by a second run.
        Player p ("vocal.choir", { { "leadPath", 1 }, { "range", range }, { "level", -40 } }), q ("vocal.choir", { { "leadPath", 1 }, { "range", range }, { "level", -40 }, { "lead", -60 } });
        const Sound a = p.play (x).l, b = q.play (x).l; Sound d (a.size());
        for (size_t i = 0; i < d.size(); ++i) d[i] = a[i] - b[i];
        between (label ("Aligned, %s: the lead against the delayed input, dB", kRangeNames[range]).c_str(), differenceDb (d, x, delayOf (kFs, range), 0.0, 0.6) + (p.effect().latencySamples() == delayOf (kFs, range) ? 0.0 : 500.0), -300, -120);
    }
    {
        const auto mono = [&] (double width) { const Out y = run ("vocal.choir", with ({ { "width", width } }), e); Sound m (y.l.size()); for (size_t i = 0; i < m.size(); ++i) m[i] = 0.5 * (y.l[i] + y.r[i]); return loudness (m, 0.7, 5.7); };
        between ("left plus right, Width 100 against 0, dB", mono (100.0) - mono (0.0), -3, 3);
    }
    {
        const Sound chord = guitarChord (3.0), y = run ("vocal.choir", with ({ { "vibrato", 35 } }), chord).l;
        double worst = 0.0;
        for (double f : { 110.0, 138.59, 164.81, 220.0 })
        {
            // Strongest line near each note of the chord.
            double best = 0.0, at = 0.0;
            for (double c = -100.0; c <= 100.0; c += 5.0) { const double a = std::abs (line (y, 1.6 * kFs, f * std::exp2 (c / 1200.0), 65536, kFs)); if (a > best) { best = a; at = c; } }
            worst = std::max (worst, std::abs (at));
        }
        between ("guitar chord: largest move of a line, cents", worst, 0, 30);
    }
}

// --- Talking Bands -------------------------------------------------------------------------------------------------------
std::vector<double> loudnessOverTime (const Sound& x, double hz) // dB every 20 ms, one band
{
    dsp::Biquad a, b; a.bandpass (kFs, hz, 3.0); b = a;
    double e = 0.0; std::vector<double> out;
    for (size_t i = 0; i < x.size(); ++i) { const double y = b.process (a.process (x[i])); e += 0.0016 * (y * y - e); if (i % 960 == 0 && i > 4800) out.push_back (10.0 * std::log10 (e + 1.0e-9)); }
    return out;
}
// Powers from 16384 samples, bins 0 .. 8191.
std::vector<double> powers (const Sound& x, double from)
{
    constexpr int n = 16384; std::vector<Complex> d ((size_t) n);
    for (int i = 0; i < n; ++i) { const double u = 2.0 * kPi * i / n; d[(size_t) i] = x[(size_t) (from * kFs) + (size_t) i] * (0.42 - 0.5 * std::cos (u) + 0.08 * std::cos (2.0 * u)); }
    bench::Fft::of (n).forward (d);
    std::vector<double> p ((size_t) n / 2); for (size_t k = 0; k < p.size(); ++k) p[k] = std::norm (d[k]);
    return p;
}
double middleOf (const Sound& x, double from, double lowest, double highest) // of the power, in octaves above 1 Hz
{
    const auto p = powers (x, from);
    double a = 0.0, b = 0.0;
    for (size_t k = 1; k < p.size(); ++k) { const double hz = (double) k * kFs / 16384.0; if (hz > lowest && hz < highest) { a += p[k] * std::log2 (hz) / hz; b += p[k] / hz; } }
    return a / b;
}
double offTheLines (const Sound& x, double from, double hz, double highest) // power between the harmonics against that on them, dB
{
    const auto p = powers (x, from);
    double on = 0.0, off = 0.0;
    for (size_t k = 1; k < p.size(); ++k)
    {
        const double f = (double) k * kFs / 16384.0;
        if (f > 0.5 * hz && f < highest) (std::abs (f - hz * std::round (f / hz)) < 15.0 ? on : off) += p[k];
    }
    return 10.0 * std::log10 (off / on);
}
double correlation (const std::vector<double>& a, const std::vector<double>& b)
{
    double ma = 0, mb = 0, ab = 0, aa = 0, bb = 0; const double n = (double) a.size();
    for (size_t i = 0; i < a.size(); ++i) { ma += a[i] / n; mb += b[i] / n; }
    for (size_t i = 0; i < a.size(); ++i) { ab += (a[i] - ma) * (b[i] - mb); aa += (a[i] - ma) * (a[i] - ma); bb += (b[i] - mb) * (b[i] - mb); }
    return ab / std::sqrt (aa * bb);
}
double tonality (const Sound& x, double from, double lowest, double highest) // strongest line against the middle one, dB
{
    const auto all = powers (x, from);
    std::vector<double> p (all.begin() + (std::ptrdiff_t) (lowest * 16384.0 / kFs), all.begin() + (std::ptrdiff_t) (highest * 16384.0 / kFs));
    const double top = *std::max_element (p.begin(), p.end());
    std::nth_element (p.begin(), p.begin() + (std::ptrdiff_t) p.size() / 2, p.end());
    return 10.0 * std::log10 (top / p[p.size() / 2]);
}
void testVocoder()
{
    section ("Talking Bands");
    Sound words;
    for (const char* name : { "a", "i", "u", "e", "o" })
    {
        const Sound part = join ({ faded (voice (name, 140.0, 0.35, kFs, 20.0), kFs, 8.0), faded (sibilant (kFs, 0.15, name[0] != 'i', -26.0), kFs, 8.0), silence (kFs, 0.1) });
        words.insert (words.end(), part.begin(), part.end());
    }
    const auto speaks = [&] (const Sound& y) { double least = 1.0; for (double f : { 250.0, 500.0, 1000.0, 2000.0, 4000.0, 7000.0 }) { const double c = correlation (loudnessOverTime (words, f), loudnessOverTime (y, f)); std::printf ("      %5.0f Hz: %.2f\n", f, c); least = std::min (least, c); } return least; };
    const Sound spoken = run ("vocal.vocoder", { { "chord", 3 } }, words).l;
    between ("loudness of six bands follows the voice, least correlation", speaks (spoken), 0.85, 1);
    const double whole = (double) words.size() / kFs;
    for (int n : { 0, 2, 4 }) between (label ("level against the voice, Bands choice %d, dB", n).c_str(), loudness (run ("vocal.vocoder", { { "bands", n } }, words).l, 0.0, whole) - loudness (words, 0.0, whole), -3, 3);
    between ("   Flatten 0, dB", loudness (run ("vocal.vocoder", { { "flatten", 0 } }, words).l, 0.0, whole) - loudness (words, 0.0, whole), -8, 8);

    const Sound held = run ("vocal.vocoder", { { "chord", 3 } }, voice ("a", 140.0, 1.0)).l;
    between ("singer's 140 Hz against the chord's E3, dB", db (std::abs (line (held, 0.6 * kFs, 140.0, 24000, kFs))) - db (std::abs (line (held, 0.6 * kFs, 164.81, 24000, kFs))), -300, -30);

    const Sound guitar = guitarChord (whole);
    {
        Player a ("vocal.vocoder", { { "carrier", 0 } }), b ("vocal.vocoder", { { "carrier", 2 } });
        const Sound p = a.play (words, nullptr, &guitar).l, q = b.play (words, nullptr, &guitar).l;
        between ("sidechain: Auto equals Sidechain", p == q, 1, 1);
        between ("   readout", a.readout (1), 1, 1);
        Player c ("vocal.vocoder", {});
        const Sound g = c.play (voice ("a", 140.0, 1.0), nullptr, &guitar).l;
        between ("   the guitar's C#3 stands out over the gap at 150 Hz, dB", db (std::abs (line (g, 0.6 * kFs, 138.59, 24000, kFs))) - db (std::abs (line (g, 0.6 * kFs, 151.0, 24000, kFs))), 15, 200);
    }
    between ("Auto without a sidechain is the chord", run ("vocal.vocoder", { { "carrier", 0 } }, words).l == run ("vocal.vocoder", { { "carrier", 1 } }, words).l, 1, 1);
    between ("Sidechain without one: dBFS", loudness (run ("vocal.vocoder", { { "carrier", 2 } }, words).l, 0.0, whole), -300, -100);
    between ("silent voice: dBFS", loudness (run ("vocal.vocoder", {}, silence (kFs, 1.0)).l, 0.0, 1.0), -300, -100);
    {
        Player p ("vocal.vocoder", {});
        const Sound none = silence (kFs, whole);
        between ("silent sidechain: dBFS", loudness (p.play (words, nullptr, &none).l, 0.0, whole), -300, -100);
    }
    {
        const Sound s = sibilant (kFs, 0.8, true, -24.0);
        const double noisy = tonality (run ("vocal.vocoder", { { "unvoiced", 100 } }, s).l, 0.3, 4000, 9000), half = tonality (run ("vocal.vocoder", { { "unvoiced", 50 } }, s).l, 0.3, 4000, 9000), tonal = tonality (run ("vocal.vocoder", { { "unvoiced", 0 } }, s).l, 0.3, 4000, 9000);
        between (label ("/s/ 4 to 9 kHz: strongest line over the middle, Unvoiced 100 against 0 (%.0f), dB", tonal).c_str(), noisy - tonal, -300, -10);
        between ("   Unvoiced 50: noise as loud as the carrier hides part of the lines, dB", half - tonal, -30, -10);
        between ("   level of /s/ with Unvoiced 100, dB", loudness (run ("vocal.vocoder", { { "unvoiced", 100 } }, s).l, 0.2, 0.75) - loudness (s, 0.2, 0.75), -2, 2);
        // The vowel after a consonant must not be duller than without it.
        const Sound a = voice ("a", 140.0, 0.4), after = join ({ s, a }), alone = join ({ silence (kFs, 0.8), a });
        const auto bright = [] (Sound y) { dsp::Biquad q; q.bandpass (kFs, 4000.0, 1.0); filter (y, q); return loudness (y, 0.82, 0.86); };
        between ("   treble of /a/ 20 to 60 ms after /s/ against after silence, dB", bright (run ("vocal.vocoder", {}, after).l) - bright (run ("vocal.vocoder", {}, alone).l), -3, 6);
    }
    {
        // Spread puts every second band on the other side. On its centre a sine opens one band
        // fully and its neighbours by a fifth each: at least 11 dB between the sides, none between two centres.
        double least = 100.0, most = 0.0;
        const Sound wide = atLevel (whiteNoise (72000, 12), -18.0);
        const auto passed = [&] (double hz)
        {
            Sound tone (wide.size()); for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.1 * std::sin (2.0 * kPi * hz * (double) i / kFs);
            Player p ("vocal.vocoder", { { "unvoiced", 0 }, { "spread", 100 } });
            const Out y = p.play (tone, nullptr, &wide);
            return loudness (y.l, 0.3, 1.5) - loudness (y.r, 0.3, 1.5);
        };
        for (int k : { 13, 16, 19, 22 })
        {
            least = std::min (least, passed (100.0 * std::pow (90.0, k / 23.0)) * (k % 2 == 0 ? 1.0 : -1.0));
            most = std::max (most, std::abs (passed (100.0 * std::pow (90.0, (k - 0.5) / 23.0))));
        }
        between ("bands 14, 17, 20 and 23 of 24: on the centre one side is louder by at least, dB", least, 9.5, 16);
        between ("   half a step below the centre by at most, dB", most, 0, 2);
        // A sine on the centre of a band, noise as the carrier: sound comes out there.
        double worst = 0.0;
        const Sound noise = atLevel (whiteNoise (38400, 11), -18.0);
        for (int k : { 3, 8, 13, 18, 22 })
        {
            const double f = 100.0 * std::pow (90.0, k / 23.0);
            Sound tone (38400); for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.1 * std::sin (2.0 * kPi * f * (double) i / kFs);
            Player p ("vocal.vocoder", { { "unvoiced", 0 } });
            const double off = middleOf (p.play (tone, nullptr, &noise).l, 0.4, 0.5 * f, 2.0 * f) - std::log2 (f);
            std::printf ("      band %d, %.0f Hz: %+.3f octaves\n", k + 1, f, off);
            worst = std::max (worst, std::abs (off));
        }
        between ("band centres: middle of the sound away from the sine, octaves", worst, 0, 0.1);
        Player p ("vocal.vocoder", { { "unvoiced", 0 }, { "formant", 12 } });
        Sound tone (38400); for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.1 * std::sin (2.0 * kPi * 1000.0 * (double) i / kFs);
        const auto bands = bandLevels (p.play (tone, nullptr, &noise).l, 0.4, 250.0, 4100.0);
        between ("Formant +12: 1 kHz comes out at 2 kHz, third octaves above", (double) (std::max_element (bands.begin(), bands.end()) - bands.begin()) - 6.0, 3, 3);
    }
    {
        Player p ("vocal.vocoder", {});
        Sound click = silence (kFs, 0.3); click[9600] = 1.0;
        const Sound noise = atLevel (whiteNoise (click.size(), 13), -18.0), y = p.play (click, nullptr, &noise).l;
        double top = 0.0; for (double v : y) top = std::max (top, std::abs (v));
        size_t first = 0; while (std::abs (y[first]) < 0.03 * top) ++first;
        between ("impulse as the voice: sound starts after, ms", 1000.0 * ((double) first - 9600.0) / kFs, 0, 0.5);
        between ("   latencySamples()", p.effect().latencySamples(), 0, 0);
    }
    {
        const Out y = run ("vocal.vocoder", { { "spread", 100 } }, words);
        double lr = 0, l = 0, r = 0; for (size_t i = 0; i < y.l.size(); ++i) { lr += y.l[i] * y.r[i]; l += y.l[i] * y.l[i]; r += y.r[i] * y.r[i]; }
        between ("Spread 100: correlation of the sides", lr / std::sqrt (l * r), -0.6, 0.6);
        const Out m = run ("vocal.vocoder", {}, words);
        between ("Spread 0: left equals right", m.l == m.r, 1, 1);
    }
    {
        // A carrier that sets in under a held vowel must not jump out.
        const Sound a = voice ("a", 140.0, 1.0); Sound late = guitarChord (1.0);
        for (size_t i = 0; i < 24000; ++i) late[i] = 0.0;
        Player p ("vocal.vocoder", {});
        const Sound y = p.play (a, nullptr, &late).l;
        double burst = 0.0, settled = 0.0;
        for (size_t i = 24000; i < y.size(); ++i) (i < 26400 ? burst : settled) = std::max (i < 26400 ? burst : settled, std::abs (y[i]));
        between ("carrier sets in: peak of the first 50 ms against later, dB", db (burst) - db (settled), -20, 1);
    }
}

// --- Night Whisper and Tin Voice --------------------------------------------------------------------------------------------
void testWhisperAndRobot()
{
    section ("Night Whisper");
    const struct { const char* name; double hz; } vowels[] { { "a", 120.0 }, { "i", 120.0 }, { "e", 220.0 }, { "u", 220.0 } };
    double shape = 0.0, level = 0.0, robotShape = 0.0, robotLevel = 0.0, metalLevel = 0.0;
    for (const auto& v : vowels)
    {
        const Sound x = voice (v.name, v.hz, 1.2, kFs, 30.0, 0.004);
        const Sound w = run ("vocal.whisper", { { "lowCut", 50 } }, x).l, r = run ("vocal.robot", { { "metal", 0 } }, x).l, m = run ("vocal.robot", { { "metal", 100 } }, x).l;
        const double we = bandError (x, w, 0.6), re = bandError (x, r, 0.6), wl = loudness (w, 0.4, 1.1) - loudness (x, 0.4, 1.1), rl = loudness (r, 0.4, 1.1) - loudness (x, 0.4, 1.1), ml = loudness (m, 0.4, 1.1) - loudness (x, 0.4, 1.1);
        std::printf ("      /%s/ %.0f Hz: whisper %.1f dB off, level %+.1f; robot %.1f dB off, level %+.1f, with Metal %+.1f\n", v.name, v.hz, we, wl, re, rl, ml);
        shape = std::max (shape, we); level = std::max (level, std::abs (wl));
        robotShape = std::max (robotShape, re); robotLevel = std::max (robotLevel, std::abs (rl)); metalLevel = std::max (metalLevel, std::abs (ml));
    }
    const Sound a = voice ("a", 120.0, 1.0);
    const Sound whispered = run ("vocal.whisper", {}, a).l;
    double left = 0.0; for (double t : { 0.4, 0.55, 0.7, 0.85 }) left = std::max (left, periodicity (whispered, t));
    between ("periodicity of /a/ before", periodicity (a, 0.6), 0.98, 1);
    between ("   and after, largest of four places", left, 0, 0.7);
    between ("vowels stay: error of the third octaves, dB rms", shape, 0, 5);
    between ("level of the vowels, dB", level, 0, 1.5);

    const Sound words = join ({ voice ("a", 120.0, 0.4), sibilant (kFs, 0.4, true, -24.0), sibilant (kFs, 0.3, false, -24.0) });
    between ("/s/ after 60 ms: change, dB", differenceDb (run ("vocal.whisper", {}, words).l, words, 0, 0.46, 0.8), -300, -40);
    double nothing = -300.0;
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const Sound x = join ({ voice ("a", 120.0, 0.2, fs), sibilant (fs, 0.1, true, -24.0), scaled (whiteNoise ((size_t) (0.1 * fs), 3), 0.9) });
        nothing = std::max (nothing, differenceDb (run ("vocal.whisper", { { "whisper", 0 } }, x, fs).l, x, 0, 0.0, 0.4, fs));
        nothing = std::max (nothing, differenceDb (run ("vocal.robot", { { "robot", 0 } }, x, fs).l, x, 0, 0.0, 0.4, fs));
    }
    between ("Whisper 0 and Robot 0 at four rates: change of the input, dB", nothing, -300, -90);
    Sound impulse = silence (kFs, 0.1); impulse[500] = 0.5;
    for (const char* id : { "vocal.whisper", "vocal.robot" })
    {
        Player p (id, { { id[6] == 'w' ? "whisper" : "robot", 0 } });
        const Sound y = p.play (impulse).l;
        size_t first = 0; while (first < y.size() && std::abs (y[first]) < 0.01) ++first;
        between (label ("%s: an impulse comes out after, samples", id).c_str(), (double) first - 500.0 + p.effect().latencySamples(), 0, 0);
    }
    const auto share = [&] (double brightness) { const auto b = bandLevels (run ("vocal.whisper", { { "brightness", brightness } }, a).l, 0.5); return b[12] - b[1]; };
    between ("Brightness 100 against 0: 4 kHz against 315 Hz, dB", share (100.0) - share (0.0), 7, 13);
    for (const char* id : { "vocal.whisper", "vocal.robot" }) for (double c : { -24.0, 12.0 })
        between (label ("%s, Consonants %+.0f: change of /s/, dB", id, c).c_str(), loudness (run (id, { { "consonants", c } }, words).l, 0.46, 0.8) - loudness (words, 0.46, 0.8), c - 1.0, c + 1.0);
    {
        const auto low = [&] (double hz) { return bandLevels (run ("vocal.whisper", { { "lowCut", hz } }, a).l, 0.4)[1]; }; // 315 Hz
        // Second order at 800 Hz: -16.3 dB there.
        between ("Low Cut 800 against 50 at 315 Hz, dB", low (800.0) - low (50.0), -20, -13);
        const Sound stop = join ({ voice ("a", 120.0, 0.8), silence (kFs, 0.6) });
        const auto left_ = [&] (double smear) { const Sound y = run ("vocal.whisper", { { "smear", smear } }, stop).l; return loudness (y, 0.98, 1.02) - loudness (y, 0.6, 0.8); };
        between ("Smear 200: breath left 0.2 s after the end, dB", left_ (200.0), -30, -8);
        between ("Smear 3: the same, dB", left_ (3.0), -300, -80);
    }
    {
        const Sound chord = guitarChord (1.5), bass = string (kFs, 1.5, 41.2, -18.0);
        between ("guitar chord, level, dB", loudness (run ("vocal.whisper", { { "lowCut", 50 } }, chord).l, 0.5, 1.4) - loudness (chord, 0.5, 1.4), -1.5, 1.5);
        between ("bass E1, level, dB", loudness (run ("vocal.whisper", { { "lowCut", 50 } }, bass).l, 0.5, 1.4) - loudness (bass, 0.5, 1.4), -2.5, 1.5);
    }
    {
        double worst = 0.0;
        for (double fs : { 96000.0, 192000.0 })
        {
            const Sound x = voice ("e", 120.0, 0.9, fs), y = run ("vocal.whisper", { { "lowCut", 50 } }, x, fs).l;
            const auto p = bandLevels (x, 0.5, 250.0, 8000.0, fs), q = bandLevels (y, 0.5, 250.0, 8000.0, fs);
            double mean = 0.0, e = 0.0; int n = 0; const double top = *std::max_element (p.begin(), p.end());
            for (size_t i = 0; i < p.size(); ++i) if (p[i] > top - 22.0) { mean += q[i] - p[i]; ++n; }
            mean /= n;
            for (size_t i = 0; i < p.size(); ++i) if (p[i] > top - 22.0) e += std::pow (q[i] - p[i] - mean, 2.0);
            std::printf ("      /e/ at %.0f kHz: %.1f dB off\n", fs / 1000.0, std::sqrt (e / n));
            worst = std::max (worst, std::sqrt (e / n));
        }
        between ("vowel at 96 and 192 kHz: error of the third octaves, dB rms", worst, 0, 5);
    }

    for (const char* id : { "vocal.whisper", "vocal.robot" })
    {
        double top = 0.0;
        for (double hz : { 110.0, 5000.0 })
        {
            Sound square (72000); for (size_t i = 0; i < square.size(); ++i) square[i] = std::fmod ((double) i * hz / kFs, 1.0) < 0.5 ? 1.0 : -1.0;
            for (double v : run (id, id[6] == 'r' ? Settings { { "metal", 100 } } : Settings {}, square).l) top = std::max (top, std::isfinite (v) ? std::abs (v) : 1.0e9);
        }
        between (label ("%s: full-scale squares, peak, dBFS", id).c_str(), db (top), -20, 20);
    }

    section ("Tin Voice");
    Vowel glide; glide.name = "e"; glide.jitter = glide.shimmer = 0.0; glide.melody = [] (double t) { return 120.0 * std::exp2 (t / 1.2); };
    const Sound gliding = vowel (kFs, 1.2, glide), flat = run ("vocal.robot", { { "metal", 0 } }, gliding).l;
    // A mouth that moves turns the phases a little; over the whole glide that averages out.
    const Curve still = curve (flat, 0.3, 1.0, 110.0, 0.05), held = curve (run ("vocal.robot", { { "metal", 0 } }, voice ("e", 150.0, 1.0)).l, 0.3, 0.9, 110.0, 0.05);
    between ("sung 120 to 240 Hz: mean distance from A2, cents", still.mean - centsOf (110.0), -1, 1);
    between ("   largest swing around it, cents", still.worst, 0, 6);
    between ("sung on one note: largest distance from A2, cents", std::abs (held.mean - centsOf (110.0)) + held.worst, 0, 1);
    between ("vowels stay: error of the third octaves, dB rms", robotShape, 0, 5);
    between ("level of the vowels, dB", robotLevel, 0, 3);
    between ("   with Metal 100, dB", metalLevel, 0, 3);
    {
        const Sound buzz = run ("vocal.robot", { { "metal", 0 } }, a).l, hollow = run ("vocal.robot", { { "metal", 0 }, { "voice", 1 } }, a).l, two = run ("vocal.robot", { { "metal", 0 }, { "voice", 2 } }, a).l;
        const auto at = [] (const Sound& x, double hz) { return db (std::abs (line (x, 0.65 * kFs, hz, 24000, kFs))); };
        double even = -300.0, odd = 300.0;
        for (int k = 1; k < 24; ++k) { const double d = at (hollow, 110.0 * k) - at (buzz, 110.0 * k); if (k % 2 == 0) even = std::max (even, d); else odd = std::min (odd, d); }
        between ("Hollow: strongest even harmonic against the weakest odd one, dB", even - odd, -300, -30);
        const double fifth = 110.0 * std::exp2 (7.0 / 12.0);
        between ("Two-Tone: a line on the fifth, against the same place in Buzz, dB", at (two, fifth) - at (buzz, fifth), 25, 300);
        // Both trains have the same power, so a line of the higher one is stronger by the root
        // of the ratio, 1.75 dB. What the mouth adds is seen at the lines of A1, 110 and 165 Hz.
        const Sound deep = run ("vocal.robot", { { "metal", 0 }, { "octave", 0 } }, a).l;
        between ("   the fifth against the root, without the mouth, dB", at (two, fifth) - at (two, 110.0) - (at (deep, 165.0) - at (deep, 110.0)), 1.25, 2.25);
        between ("   as loud as Buzz, dB", loudness (two, 0.4, 0.9) - loudness (buzz, 0.4, 0.9), -1.5, 1.5);
        // Every note is as loud as the singer, whether a harmonic meets a formant or not, and
        // a mouth that jumps does not bang. Pulses 30 ms apart stand 20 dB above their rms.
        double loudest = -100.0, softest = 100.0, high_ = 100.0, peak = -100.0; std::string bang;
        for (double kind : { 0.0, 1.0, 2.0, 3.0 }) for (double octave : { 0.0, 1.0, 2.0, 3.0 }) for (double note : { 0.0, 2.0, 4.0, 7.0, 9.0, 11.0 }) for (const char* name : { "a", "i", "u" })
        {
            Vowel v; v.name = name; v.hz = 140.0; v.vibratoCents = 30.0;
            static std::map<std::string, Sound> sung; Sound& x = sung[name]; if (x.empty()) x = vowel (kFs, 0.8, v);
            const Sound y = run ("vocal.robot", { { "voice", kind }, { "octave", octave }, { "note", note }, { "steps", kind == 0.0 ? 10.0 : 0.0 } }, x).l;
            const double d = loudness (y, 0.25, 0.8) - loudness (x, 0.25, 0.8);
            loudest = std::max (loudest, d); (octave < 3.0 ? softest : high_) = std::min (octave < 3.0 ? softest : high_, d);
            double top = 0.0; for (double s : y) top = std::max (top, std::abs (s));
            if (db (top) > peak) { peak = db (top); bang = label ("voice %.0f, octave %.0f, note %.0f, /%s/", kind, octave + 1.0, note, name); }
        }
        between ("288 notes of all four voices: loudest against the singer, dB", loudest, -1, 2);
        between ("   softest in octaves 1 to 3, dB", softest, -4, 1);
        between ("   softest in octave 4, dB", high_, -9, 1);
        between (label ("   highest peak for a voice of -18 dBFS, dBFS (%s)", bang.c_str()).c_str(), peak, -10, 4);
        // Pulses between two samples: nothing may fold back between the harmonics.
        // The voice at 200 Hz gives the same mouth every 5 ms, so that it stands still.
        const Sound high = run ("vocal.robot", { { "metal", 0 }, { "octave", 3 }, { "note", 8 } }, pureVoice ("a", 200.0, 1.0)).l; // 415.3 Hz, no divisor of the rate
        const double f = hzOf (6800.0);
        double folded = -300.0, top = -300.0;
        for (int k = 1; k < 45; ++k) { top = std::max (top, at (high, k * f)); for (double u : { 0.25, 0.5, 0.75 }) folded = std::max (folded, at (high, (k + u) * f)); }
        between ("between the harmonics of G#4 against the strongest, dB", folded - top, -300, -55);
        between ("   all power between them up to 16 kHz against theirs, dB", offTheLines (high, 0.5, f, 16000.0), -300, -40);
    }
    {
        // /a/ becomes /i/ while the note stays: with 10 steps per second the mouth jumps.
        Sound change = voice ("a", 120.0, 0.95); const Sound i = voice ("i", 120.0, 0.95);
        for (size_t n = 0; n < change.size(); ++n) { const double u = std::clamp (((double) n / kFs - 0.42) / 0.3, 0.0, 1.0); change[n] = (1.0 - u) * change[n] + u * i[n]; }
        const Sound y = run ("vocal.robot", { { "metal", 0 }, { "octave", 3 }, { "steps", 10 } }, change).l;
        std::vector<double> jumps; std::vector<std::vector<double>> frames;
        const double step = 0.0025;
        for (double t = 0.3; t < 0.9; t += step) { std::vector<double> f; for (int k = 1; k <= 8; ++k) f.push_back (db (std::abs (line (y, t * kFs, 440.0 * k, 4.0 * kFs / 440.0, kFs)))); frames.push_back (f); }
        std::vector<double> moved (frames.size(), 0.0);
        for (size_t k = 2; k + 2 < frames.size(); ++k) for (size_t h = 0; h < 8; ++h) moved[k] += std::abs (frames[k + 2][h] - frames[k - 2][h]) / 8.0;
        for (size_t k = 6; k + 6 < moved.size(); ++k) if (moved[k] > 1.5 && moved[k] >= *std::max_element (moved.begin() + (std::ptrdiff_t) k - 6, moved.begin() + (std::ptrdiff_t) k + 7)) jumps.push_back (0.3 + (double) k * step);
        double worst = 0.0;
        for (size_t k = 1; k < jumps.size(); ++k) worst = std::max (worst, std::abs (jumps[k] - jumps[k - 1] - 0.1));
        between ("Steps 10, vowel changing for 300 ms: jumps", (double) jumps.size(), 3, 4);
        between ("   distance from 100 ms, ms", 1000.0 * worst, 0, 5);
    }
    between ("/s/ after 60 ms, Metal 0: change, dB", differenceDb (run ("vocal.robot", { { "metal", 0 } }, words).l, words, 0, 0.46, 0.8), -300, -40);
}

// --- dials turned under a held note -------------------------------------------------------------------------------------------------
// From end to end in one step, choices from each to the next. The vowel has nothing above
// 4 kHz, so what appears above 9 kHz is a click; a peak far above the sound before and
// after it is a bang.
void testTurning()
{
    section ("Dials turned under a held vowel");
    Vowel v; v.name = "u"; v.hz = 150.0; v.vibratoCents = 20.0;
    const Sound x = vowel (kFs, 1.5, v);
    const auto peak = [] (const Sound& y, size_t from, size_t to) { double p = 0.0; for (size_t i = from; i < std::min (to, y.size()); ++i) p = std::max (p, std::abs (y[i])); return p; };
    for (const auto& def : blocks().all())
    {
        const EffectInfo& info = def->info;
        double bang = -100.0, click = -100.0; std::string loud = "-", sharp = "-";
        for (const ParamSpec& s : info.params)
        {
            std::vector<std::pair<double, double>> moves;
            if (s.unit == Unit::choice) for (int c = 0; c < (int) s.max; ++c) { moves.push_back ({ c, c + 1 }); moves.push_back ({ c + 1, c }); }
            else moves = { { s.min, s.max }, { s.max, s.min } };
            // How bad it is may depend on where in a period it happens.
            for (const auto& [from, to] : moves) for (int late = 0; late < (s.unit == Unit::choice && s.max < 5.0f ? 3 : 1); ++late)
            {
                const Sound first (x.begin(), x.begin() + 36864 + 107 * late), rest (x.begin() + 36864 + 107 * late, x.end());
                Player p (info.id.c_str(), { { s.id.c_str(), from } });
                Sound y = p.play (first).l;
                p.set (s.id.c_str(), to);
                const Sound more = p.play (rest).l; y.insert (y.end(), more.begin(), more.end());
                Sound high = y; dsp::Biquad q; for (double Q : { 0.54, 1.31 }) { q.highpass (kFs, 9000.0, Q); filter (high, q); }
                const auto against = [&] (const Sound& z, double floor) { return db (peak (z, 36864, 55000)) - db (std::max ({ peak (z, 19200, 36800), peak (z, 55000, z.size()), floor })); };
                const double b = against (y, 1.0e-4), c = against (high, 0.001 * std::max (peak (y, 19200, 36800), peak (y, 55000, y.size())));
                if (b > bang) { bang = b; loud = label ("%s %.3g to %.3g", s.id.c_str(), from, to); }
                if (c > click) { click = c; sharp = label ("%s %.3g to %.3g", s.id.c_str(), from, to); }
            }
        }
        between (label ("%s: peak against before and after, dB (%s)", info.id.c_str(), loud.c_str()).c_str(), bang, -100, 9);
        between (label ("   above 9 kHz against before and after, dB (%s)", sharp.c_str()).c_str(), click, -100, 11);
    }
}

// --- what every block has to do --------------------------------------------------------------------------------------------------
void testEverywhere()
{
    section ("All blocks");
    const std::vector<float> phrase = bench::guitarPhrase (kFs);
    Stereo guitar; guitar.l = guitar.r = phrase;
    // An octave lower: the same notes read at half the speed.
    Sound low; for (size_t i = 0; i < phrase.size() * 2 - 2; ++i) low.push_back (i % 2 == 0 ? phrase[i / 2] : 0.5 * (phrase[i / 2] + phrase[i / 2 + 1]));
    const Sound high (phrase.begin(), phrase.end());

    for (const auto& def : blocks().all())
    {
        const EffectInfo& info = def->info;
        std::printf ("   %s, %s\n", info.id.c_str(), info.name.c_str());
        std::vector<bench::Problem> wrong; bench::checkInfo (info, wrong);
        between ("description: mistakes", (double) wrong.size() + (info.category != "Vocal") + ! info.reference.empty(), 0, 0);

        const bench::Setup setup { def.get(), {} };
        const bench::Stability st = bench::measureStability (setup);
        double loudest = -300.0;
        for (const auto& f : st.faults) std::printf ("      %s at %.0f, block %d: %lld not finite, %lld subnormal, peak %.0f dBFS\n", f.signal.c_str(), f.fs, f.block, f.health.nonFinite, f.health.subnormal, db (f.health.peak));
        loudest = std::max (loudest, db (st.loudest.health.peak));
        between ("not finite, subnormal or running away: cases", (double) st.faults.size() + st.subnormalTail, 0, 0);
        between ("loudest output of all signals and settings, dBFS", loudest, -300, 40);
        between ("allocations in process()", (double) st.allocations, 0, 0);
        between ("after reset(): dBFS", st.afterResetDb, -200, -100);
        between ("silence: dBFS", bench::measureIdle (setup).rmsDb, -200, -100);
        between ("block sizes 1, 32 and 512 against each other, dB", st.blockSizeDb, -200, -100);

        // On a real sound with its notes, consonants and borders as well.
        const Sound x = join ({ voice ("a", 150.0, 0.3, kFs, 30.0, 0.004), sibilant (kFs, 0.1, true, -24.0), voice ("i", 220.0, 0.2, kFs, 30.0, 0.004) });
        Player one (info.id.c_str(), {}), odd (info.id.c_str(), {});
        const Out p = one.play (x, nullptr, nullptr, 8), q = odd.play (x, nullptr, nullptr, 333);
        between ("a voice in blocks of 8 and 333, dB", std::max (differenceDb (p.l, q.l, 0, 0.0, 0.6), differenceDb (p.r, q.r, 0, 0.0, 0.6)), -300, -100);

        // One microphone on both sides comes out on both sides; a quieter right side stays
        // as much quieter in the blocks that take the place of the sound.
        if (info.id != "vocal.harmony" && info.id != "vocal.doubler" && info.id != "vocal.choir" && info.id != "vocal.vocoder")
        {
            const Sound half = scaled (x, 0.5);
            Player both (info.id.c_str(), {}), apart (info.id.c_str(), {});
            const Out a = both.play (x), b = apart.play (x, &half);
            between ("mono in, mono out", a.l == a.r, 1, 1);
            between ("right side at half the level: difference to half the left side, dB", differenceDb (b.r, scaled (b.l, 0.5), 0, 0.0, 0.6), -300, -50);
        }

        // Settings made before prepare() count as well.
        {
            auto early = def->create();
            for (size_t i = 0; i < info.params.size(); ++i) early->setParameter ((int) i, bench::atPosition (info.params[i], 0.4));
            early->prepare (kFs, 64);
            Player late (info.id.c_str(), {});
            for (size_t i = 0; i < info.params.size(); ++i) late.effect().setParameter ((int) i, bench::atPosition (info.params[i], 0.4));
            late.effect().reset();
            std::vector<float> a (4096), b; for (size_t i = 0; i < a.size(); ++i) a[i] = (float) x[i + 2000];
            std::vector<float> a2 = a, b2; b = b2 = a;
            Block one_, two_; one_.left = a.data(); one_.right = a2.data(); two_.left = b.data(); two_.right = b2.data(); one_.numSamples = two_.numSamples = 512;
            for (int i = 0; i < 8; ++i) { early->process (one_); late.effect().process (two_); one_.left += 512; one_.right += 512; two_.left += 512; two_.right += 512; }
            between ("parameters set before prepare()", a == b && a2 == b2, 1, 1);
        }
        // A dial turned while the sound runs ends where it would have been from the start.
        {
            const Sound sung = join ({ voice ("a", 150.0, 1.5), sibilant (kFs, 0.4, true, -24.0) }), first (sung.begin(), sung.begin() + 9600), rest (sung.begin() + 9600, sung.end());
            double level = 0.0, shape = 0.0; std::string which = "-", bent = "-";
            for (const ParamSpec& s : info.params)
            {
                const double v = s.def - s.min > s.max - s.def ? s.min : s.max;
                Player from (info.id.c_str(), { { s.id.c_str(), v } }), later (info.id.c_str(), {});
                const Out a = from.play (sung); Out b = later.play (first);
                later.set (s.id.c_str(), v);
                const Out more = later.play (rest);
                b.l.insert (b.l.end(), more.l.begin(), more.l.end()); b.r.insert (b.r.end(), more.r.begin(), more.r.end());
                const Sound one_ = a.power(), other = b.power();
                for (double at : { 1.2, 1.6 })
                {
                    const double off = std::abs (std::max (loudness (one_, at, at + 0.25), -90.0) - std::max (loudness (other, at, at + 0.25), -90.0));
                    if (off > level) { level = off; which = s.id; }
                }
                if (loudness (one_, 1.1, 1.45) > -60.0) { const double e = bandError (a.l, b.l, 1.1); if (e > shape) { shape = e; bent = s.id; } }
            }
            // Several voices meet with other phases, which is worth a decibel or two in all and
            // more in a single third octave; Smear takes a second to arrive.
            between (label ("every dial turned in a note: level a second later, largest change (%s), dB", which.c_str()).c_str(), level, 0, 2.5);
            between (label ("   and the shape of the vowel (%s), dB rms", bent.c_str()).c_str(), shape, 0, 5);
        }
        // An offset of the output, at a few tones and all positions of the dials together.
        {
            double worst = 0.0;
            for (double place : { 0.0, 0.25, 0.75, 1.0 }) for (double hz : { 220.0, 1000.0 })
            {
                Player turned (info.id.c_str(), {});
                for (size_t i = 0; i < info.params.size(); ++i) turned.effect().setParameter ((int) i, bench::atPosition (info.params[i], place));
                turned.effect().reset();
                Sound tone (62400); for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.25 * std::sin (2.0 * kPi * hz * (double) i / kFs);
                const Out y = turned.play (tone);
                double l = 0.0, r = 0.0; for (size_t i = 38400; i < y.l.size(); ++i) { l += y.l[i] / 24000.0; r += y.r[i] / 24000.0; }
                worst = std::max (worst, std::max (std::abs (l), std::abs (r)));
            }
            between ("offset of the output for a tone of -12 dBFS", worst, 0, 0.005);
        }
        const auto side = [] (const Out& y) { Stereo s ((int) y.l.size()); for (size_t i = 0; i < y.l.size(); ++i) { s.l[i] = (float) y.l[i]; s.r[i] = (float) y.r[i]; } return s; };
        between ("guitar phrase at the defaults, dB against bypass", bench::loudnessDb (side (run (info.id.c_str(), {}, high))) - bench::loudnessDb (guitar), -3, 3);
        // As a player sets it: the Range for a bass, the Low Cut out of the way.
        Settings deep;
        for (const auto& s : info.params) { if (s.id == "range") deep.push_back ({ "range", 3 }); if (s.id == "lowCut") deep.push_back ({ "lowCut", 50 }); }
        Stereo bass ((int) low.size()); for (size_t i = 0; i < low.size(); ++i) bass.l[i] = bass.r[i] = (float) low[i];
        between ("the same an octave lower for a bass, dB", bench::loudnessDb (side (run (info.id.c_str(), deep, low))) - bench::loudnessDb (bass), -3, 3);

        const bench::FlushToZero audio (true);
        const bench::Cpu cpu = bench::measureCpu (setup, guitar, guitar, 3);
        std::printf ("      processor: %.2f %% of a core, worst block of 64: %.1f %%\n", cpu.monoPercent, cpu.worstBlockPercent);
        between ("processor time, % of a core", cpu.monoPercent, 0, 4);
    }
}
} // namespace

int main (int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    const auto t0 = std::chrono::steady_clock::now();
    const std::pair<const char*, void (*)()> parts[] { { "tracker", testTracker }, { "tune", testTune }, { "register", testRegister }, { "borders", testBorders }, { "harmony", testHarmony },
                                                       { "doubler", testDoubler }, { "choir", testChoir }, { "vocoder", testVocoder }, { "whisper", testWhisperAndRobot }, { "turning", testTurning }, { "all", testEverywhere } };
    for (const auto& [name, part] : parts)
    {
        if (! only.empty() && only != name) continue;
        const auto t = std::chrono::steady_clock::now();
        part();
        std::printf ("      (%.1f s)\n", std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count());
    }
    std::printf ("\n%d checks, %d failed, %.1f s. A calculated voice and calculated strings; no recording of a real voice was used.\n", total, failed, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    return failed ? 1 : 0;
}
