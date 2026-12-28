// Three echoes and a spring against figures of the real machines, not against the drawings
// the blocks were made from.
//   delay.orbit        service notes of 30 July 1978: tone controls, where Intensity runs away, the
//                      waveform drawn behind the playback heads; times of the heads as published
//   delay.longbucket   alignment procedure of 1978: response at the first chip and at the expander
//   delay.nightbucket  the maker's specifications, and what several reviews agree on
//   reverb.brown-tank  data of the pan (type 4, long decay), measured behavior of such springs
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/effects/delay/LongCircuit.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace
{
using Signal = std::vector<float>;
constexpr double kRate = 48000.0, kTurn = 6.28318530717958647692;
int failed = 0, total = 0;

void between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-84s %-10.4g range %.4g .. %.4g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
}
void near (const std::string& name, double got, double want, double off) { between (name, got, want - off, want + off); }
double db (double gain) { return 20.0 * std::log10 (std::max (std::abs (gain), 1.0e-12)); }

using Dials = std::vector<std::pair<const char*, double>>;
class Machine
{
public:
    Machine (const mr::Registry& all, const char* id, const Dials& dials = {}, double rate = kRate) : def_ (*all.find (id)), rate_ (rate)
    {
        fx_ = def_.create(); fx_->prepare (rate, 64);
        for (const auto& p : def_.info.params) values_.push_back (p.def);
        set (dials);
    }
    void set (const Dials& dials)
    {
        for (const auto& [name, v] : dials) { bool known = false; for (size_t i = 0; i < values_.size(); ++i) if (def_.info.params[i].id == name) { values_[i] = (float) v; known = true; } if (! known) { std::printf ("FAIL  no dial %s\n", name); ++failed; } }
        for (size_t i = 0; i < values_.size(); ++i) fx_->setParameter ((int) i, values_[i]);
        fx_->reset();
    }
    Signal play (Signal l)
    {
        fx_->reset(); l.resize ((l.size() + 63) / 64 * 64); Signal r = l;
        for (size_t a = 0; a < l.size(); a += 64) { mr::Block b; b.left = l.data() + a; b.right = r.data() + a; b.numSamples = 64; b.transport.bpm = 120; fx_->process (b); }
        return l;
    }
    // Gain for a steady tone, once an echo of up to 0.65 s has come round.
    double gain (double hz, double level = -50.0)
    {
        const double a = std::pow (10.0, level / 20.0); Signal x ((size_t) (1.4 * rate_)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (a * std::sin (kTurn * hz * (double) i / rate_));
        return db (tone (play (std::move (x)), 0.95, 0.4, hz) / a);
    }
    double tone (const Signal& s, double from, double length, double hz) const
    {
        const size_t a = (size_t) (from * rate_), n = (size_t) (length * rate_); std::complex<double> z = 0.0; double w = 0.0;
        for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (kTurn * ((double) i + 0.5) / (double) n); z += h * (double) s[a + i] * std::polar (1.0, -kTurn * hz * (double) (a + i) / rate_); w += h; }
        return 2.0 * std::abs (z) / w;
    }
private:
    const mr::EffectDef& def_; double rate_; std::unique_ptr<mr::Effect> fx_; std::vector<float> values_;
};
double level (const Signal& s, double from, double to) { double e = 0; const size_t a = (size_t) (from * kRate), b = (size_t) (to * kRate); for (size_t i = a; i < b; ++i) e += (double) s[i] * s[i]; return 0.5 * 10.0 * std::log10 ((e / (double) (b - a)) * (e / (double) (b - a)) + 1.0e-30); }
double centreMs (const Signal& s, double from, double to) { double e = 0, t = 0; for (size_t i = (size_t) (from * 48.0); i < (size_t) (to * 48.0); ++i) { const double p = (double) s[i] * s[i]; e += p; t += p * (double) i; } return t / e / 48.0; }
Signal click (double seconds, float height = 0.05f) { Signal s ((size_t) (seconds * kRate)); s[0] = height; return s; }
// Where on a dial a loop begins to feed itself: the level of what a short tone left, at 8 s against 5 s.
double runaway (Machine& m, const char* dial, double lo, double hi)
{
    for (int k = 0; k < 7; ++k)
    {
        const double at = 0.5 * (lo + hi); m.set ({ { dial, at } });
        Signal x ((size_t) (9 * kRate)); for (int i = 0; i < 2400; ++i) x[(size_t) i] = (float) (0.1 * std::sin (kTurn * 400.0 * i / kRate) * std::sin (0.5 * kTurn * i / 2400.0));
        const auto y = m.play (std::move (x)); const double late = level (y, 8, 9), early = level (y, 5, 6);
        (late > early && late > -90.0 ? hi : lo) = at;
    }
    return 0.5 * (lo + hi);
}

void spaceEcho (const mr::Registry& all)
{
    std::printf ("--- delay.orbit\n");
    const Dials echo { { "mix", 100 }, { "intensity", 0 }, { "wow", 0 }, { "echo", 10 }, { "age", 0 } };
    Machine m (all, "delay.orbit", echo);
    // The heads at both ends of Repeat Rate, as published: 69 to 177, 131 to 337, 189 to 489 ms.
    const double times[2][3] { { 69, 131, 189 }, { 177, 337, 489 } };
    for (const auto& row : times) for (int h = 0; h < 3; ++h) { m.set ({ { "time", row[0] }, { "heads", h } }); near ("head " + std::to_string (h + 1) + " with head 1 at " + std::to_string ((int) row[0]) + " ms, ms", centreMs (m.play (click (0.7)), 0.8 * row[h], 1.2 * row[h]), row[h], 0.02 * row[h]); }
    // Service notes, other reference data: treble +-10 dB at 5 kHz, bass +-10 dB at 100 Hz.
    m.set ({ { "time", 106 }, { "heads", 0 } });
    const double high = m.gain (5000), low = m.gain (100);
    m.set ({ { "treble", 10 } }); near ("Treble at the end, 5 kHz, dB", m.gain (5000) - high, 10, 2.5);
    m.set ({ { "treble", 0 } });  near ("Treble at the start, 5 kHz, dB", m.gain (5000) - high, -10, 2.5);
    m.set ({ { "treble", 5 }, { "bass", 10 } }); near ("Bass at the end, 100 Hz, dB", m.gain (100) - low, 10, 2.5);
    m.set ({ { "bass", 0 } });    near ("Bass at the start, 100 Hz, dB", m.gain (100) - low, -10, 2.5);
    // The notes draw a 1 kHz square wave as it leaves the playback amplifier, at the middle of
    // Repeat Rate: 0.3 ms after its top it has lost 13 to 19 % of the whole height, and from that
    // knee it falls to the bottom within 0.18 to 0.23 ms. The bass corner and the treble of the first
    // echo are both in it; 8 % more tilt is about 1 dB of treble.
    Machine fine (all, "delay.orbit", echo, 96000.0); fine.set ({ { "time", 106 }, { "heads", 0 }, { "age", 20 } });
    Signal x (96000); for (size_t i = 0; i < x.size(); ++i) x[i] = i / 48 % 2 != 0 ? -0.089f : 0.089f;
    const auto y = fine.play (std::move (x)); double turn[96] {}; for (int i = 0; i < 96; ++i) for (int t = 0; t < 100; ++t) turn[i] += 0.01 * (double) y[(size_t) (72000 + 96 * t + i)];
    const int top = (int) (std::max_element (turn, turn + 96) - turn), foot = (int) (std::min_element (turn, turn + 96) - turn); const double height = turn[top] - turn[foot];
    near ("square wave: lost 0.3 ms after its top, % of the height", 100.0 * (turn[top] - turn[(top + 29) % 96]) / height, 19, 9);
    near ("square wave: from there to the bottom, ms", ((foot - top + 96) % 96 - 29) / 96.0, 0.2, 0.05);
    // Intensity is trimmed until noises repeat many times with the knob where the notes draw it: 7.5 of 10.
    // One division of the knob is 1.2 dB of loop gain there.
    Machine loop (all, "delay.orbit", { { "mix", 100 }, { "wow", 0 }, { "heads", 0 }, { "time", 106 } });
    near ("Intensity: the loop feeds itself from", runaway (loop, "intensity", 5, 10), 7.5, 1.0);
}

// Volts at pin 7 of the first chip and at the expander's input, for a tone at the jack.
struct Bench { double chip, expander, out; };
Bench bench (double hz, double clock, double amp)
{
    using namespace mr::delay; using L = LongCircuit; Net pre, lift, before, after; const int volume = L::preamp (pre), back = L::lift (lift); L::before (before); L::after (after);
    for (auto* n : { &pre, &lift, &before, &after }) if (! n->prepare (kRate)) return {};
    pre.setPot (volume, 0.33); lift.setPot (back, 0.0);
    Compander press, open; press.prepare (kRate, L::kRectifier); open.prepare (kRate, L::kRectifier); Bucket chain; chain.prepare (kRate, 8192); chain.setChip (8192, L::kChainLimit, 0.0, 2);
    double held = 0.0, w = 0.0; std::complex<double> z[3]; const int n = (int) (1.2 * kRate), from = n / 2 + 4800;
    for (int i = 0; i < n; ++i)
    {
        const double v[3] { held, after.process (-chain.process (held, clock)), 0.0 }, echo = open.expand (v[1], L::kOpenLoad * L::kLeak), in[] { pre.process (amp * std::sin (kTurn * hz * i / kRate)), echo };
        lift.process (in); held = before.process (press.compress (lift.out() / L::kPressLoad));
        if (i >= from) { const double h = 0.5 - 0.5 * std::cos (kTurn * (i - from) / (n - from)); const auto e = std::polar (h, -kTurn * hz * i / kRate); w += h; z[0] += v[0] * e; z[1] += v[1] * e; z[2] += echo * e; }
    }
    return { 2.0 * std::abs (z[0]) / w, 2.0 * std::abs (z[1]) / w, 2.0 * std::abs (z[2]) / w };
}
void memoryMan (const mr::Registry& all)
{
    std::printf ("--- delay.longbucket\n");
    // Flat to 900 Hz, 2 V against 1.5 V at 2.5 kHz, back at 3.8 kHz.
    constexpr double fast = 75000.0, slow = 8400.0; // a unit with its Delay at the ends
    const Bench q = bench (250, fast, 0.1), l = bench (250, slow, 0.1);
    near ("first chip, 900 Hz against 250, dB", db (bench (900, fast, 0.1).chip / q.chip), 0, 1); near ("first chip, 2.5 kHz, dB", db (bench (2500, fast, 0.1).chip / q.chip), 2.5, 1); near ("first chip, 3.8 kHz, dB", db (bench (3800, fast, 0.1).chip / q.chip), 0, 1);
    near ("expander, shortest delay: 2.5 kHz, dB", db (bench (2500, fast, 0.1).expander / q.expander), 3, 1);
    near ("expander, longest delay: 2.5 kHz, dB", db (bench (2500, slow, 0.1).expander / l.expander), 0, 1); near ("expander, longest delay: 3.2 kHz, dB", db (bench (3200, slow, 0.1).expander / l.expander), -3, 1);
    // One volt from peak to peak in front of the expander leaves 0.6 to 0.8 behind it.
    double lo = 0.01, hi = 0.5; for (int k = 0; k < 12; ++k) { const double a = std::sqrt (lo * hi); (2.0 * bench (250, slow, a).expander > 1.0 ? hi : lo) = a; }
    between ("behind the expander with 1 V in front, V peak to peak", 2.0 * bench (250, slow, lo).out, 0.6, 0.8);
    Machine loop (all, "delay.longbucket", { { "blend", 10 }, { "mod", 0 }, { "time", 490 } });
    between ("Feedback: the loop feeds itself from (between one half and three quarters)", runaway (loop, "feedback", 3, 10), 5.0, 7.5);
}

void carbonCopy (const mr::Registry& all)
{
    std::printf ("--- delay.nightbucket\n");
    const Dials echo { { "mix", 100 }, { "regen", 0 }, { "mod", 0 } }; Machine m (all, "delay.nightbucket", echo);
    // Specifications: 20 to 600 ms; distortion of the delay below 1 % at 1 kHz and -5 dBV, which is -14.8 dBFS.
    for (double ms : { 20.0, 600.0 }) { m.set ({ { "time", ms } }); near ("echo at " + std::to_string ((int) ms) + " ms", centreMs (m.play (click (0.8)), 0.6 * ms, 1.3 * ms), ms, std::max (0.5, 0.01 * ms)); }
    m.set ({ { "time", 300 } }); { Signal x ((size_t) (1.4 * kRate)); const double a = std::pow (10.0, -14.8 / 20.0); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (a * std::sin (kTurn * 1000.0 * (double) i / kRate)); const auto y = m.play (std::move (x)); double e = 0; for (int h = 2; h < 10; ++h) { const double p = m.tone (y, 0.95, 0.4, 1000.0 * h); e += p * p; } between ("distortion of the echo at 1 kHz, -5 dBV, %", 100.0 * std::sqrt (e) / m.tone (y, 0.95, 0.4, 1000.0), 0, 1); }
    // Reviews agree: longer is duller; duller than the other big one, with fewer upper mids, at any time; but
    // 600 ms are still an echo of a guitar. The slow clock alone takes some 6 dB at 2 kHz behind the expander.
    const auto dull = [&] (double ms) { m.set ({ { "time", ms } }); return m.gain (2000) - m.gain (500); }; const double shortest = dull (20), middle = dull (380), longest = dull (600);
    between ("2 kHz against 500 Hz, 600 ms against 20, dB", longest - shortest, -9, -3); between ("2 kHz against 500 Hz at 600 ms, dB", longest, -12, -5);
    Machine other (all, "delay.longbucket", { { "blend", 10 }, { "feedback", 0 }, { "mod", 0 }, { "time", 380 } });
    between ("the same at 380 ms against delay.longbucket, dB", middle - (other.gain (2000) - other.gain (500)), -10, -4);
    m.set ({ { "time", 380 }, { "bright", 1 } }); between ("Bright at 380 ms: 2.8 kHz more, dB", (m.gain (2800) - m.gain (500)) - [&] { m.set ({ { "bright", 0 } }); return m.gain (2800) - m.gain (500); }(), 5, 14);
    // Players: it runs away a little past the middle of Regen.
    Machine loop (all, "delay.nightbucket", { { "mix", 100 }, { "mod", 0 }, { "time", 310 } }); between ("Regen: the loop feeds itself from, %", runaway (loop, "regen", 30, 100), 50, 67);
}

void springUnit (const mr::Registry& all)
{
    std::printf ("--- reverb.brown-tank\n");
    Machine m (all, "reverb.brown-tank", { { "mixer", 10 } }); const auto h = m.play (click (6.0, 0.5f));
    const auto envelope = [&] (double hz, double ms) { const int c = (int) (ms * 48), n = 288; std::complex<double> z = 0; for (int k = -n; k <= n; ++k) if (c + k > 120) z += (0.5 + 0.5 * std::cos (0.5 * kTurn * k / n)) * (double) h[(size_t) (c + k)] * std::polar (1.0, -kTurn * hz * k / kRate); return std::abs (z); };
    const auto top = [&] (double hz, double from, double to) { double best = 0, at = 0; for (double t = from; t < to; t += 0.25) if (const double e = envelope (hz, t); e > best) { best = e; at = t; } return at; };
    // Data of the pan: springs of 33 and 41 ms, decay long: 2.75 to 4 s.
    near ("first spring at 800 Hz, ms", top (800, 28, 38), 33, 1.5); near ("second spring at 800 Hz, ms", top (800, 38, 47), 41, 1.5);
    near ("first spring, second time, after there, back and there, ms", top (800, 92, 108), 99, 3);
    // Close to the transition near 4 kHz the wave travels slower: the chirp.
    between ("3.4 kHz comes later than 800 Hz, ms", top (3400, 30, 41) - top (800, 28, 38), 2.5, 9);
    { double e[2] {}; for (int k = 0; k < 400; ++k) { const double t = 200.0 + k; const double a = envelope (1000, t), b = envelope (1000, t + 1500.0); e[0] += a * a; e[1] += b * b; } between ("decay at 1 kHz, s", 1.5 * 60.0 / (10.0 * std::log10 (e[0] / e[1])), 2.75, 4.0); }
    // The harder the stroke, the less the springs follow: at -6 dBFS they are driven into their limit.
    const auto follow = [&] (double dbfs) { Signal x ((size_t) (1.0 * kRate)); float p = 0; for (int i = 0; i < 3000; ++i) { const double t = i / kRate; double y = 0; for (int k = 1; k < 14; ++k) y += std::sin (kTurn * 330.0 * k * t) / std::pow (k, 0.7); x[(size_t) i] = (float) (y * std::exp (-t / 0.012)); p = std::max (p, std::abs (x[(size_t) i])); } for (auto& v : x) v *= (float) (std::pow (10.0, dbfs / 20.0) / p); return level (m.play (std::move (x)), 0.07, 0.3) - dbfs; };
    between ("a stroke at -30 against one at -6 dBFS: springs louder by, dB", follow (-30) - follow (-6), 3, 9);
    // Three valves only: the wet side loads the dry one, which loses treble as Mixer goes up.
    m.set ({ { "mixer", 5 }, { "dwell", 0 } }); between ("Mixer 5 without Dwell: 8 kHz against 250 Hz, dB", m.gain (8000) - m.gain (250), -7, -2);
}
} // namespace

int main()
{
    mr::Registry all; mr::registerAll (all);
    spaceEcho (all); memoryMan (all); carbonCopy (all); springUnit (all);
    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed != 0;
}
