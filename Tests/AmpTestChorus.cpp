// The combo with two loudspeakers: what its chorus and vibrato do to the second one,
// compared with the arithmetic of a delay line whose clock swings.
#include "AmpTestTools.h"

#include "../Source/dsp/effects/amp/register.h"
#include "../Source/dsp/effects/amp/SecondSide.h"

#include <array>

using namespace amptest;

namespace
{
constexpr double kRate = 48000.0;
using Side = mr::amp::SecondSide;
using Stereo = std::array<std::vector<double>, 2>;

struct Player
{
    mr::Registry registry;
    const mr::EffectDef* def = nullptr;
    std::unique_ptr<mr::Effect> fx;
    explicit Player (const char* id)
    {
        mr::registerAmp (registry);
        def = registry.find (id);
        fx = def->create(); fx->prepare (kRate, 64); fx->reset();
    }
    void set (const char* id, double value) { for (size_t p = 0; p < def->info.params.size(); ++p) if (def->info.params[p].id == id) { fx->setParameter ((int) p, (float) value); return; } std::printf ("no control %s\n", id); ++failed; }
    // Plays `in (sample)`; `right` below zero turns the second input off.
    template <typename Fn> Stereo play (int length, Fn&& in, double right = 1.0, int changeAt = -1, double changeTo = 0.0)
    {
        Stereo out;
        float l[64], r[64];
        for (int i = 0; i < length; i += 64)
        {
            if (i == changeAt) set ("chorus", changeTo);
            for (int k = 0; k < 64; ++k) { l[k] = (float) in (i + k); r[k] = (float) (right * l[k]); }
            mr::Block b; b.left = l; b.right = r; b.numSamples = 64;
            fx->process (b);
            for (int k = 0; k < 64; ++k) { out[0].push_back (l[k]); out[1].push_back (r[k]); }
        }
        return out;
    }
};

double rms (const std::vector<double>& x, int from, int to) { double s = 0.0; for (int i = from; i < to; ++i) s += x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / (to - from)); }
double differ (const std::vector<double>& a, const std::vector<double>& b) { double w = 0.0; for (size_t i = 0; i < a.size(); ++i) w = std::max (w, std::abs (a[i] - b[i])); return w; }

// Phase of a tone of `hz` in both signals over short windows: how far one lags the other, in ms.
std::vector<double> lag (const std::vector<double>& a, const std::vector<double>& b, double hz, int from, int window)
{
    std::vector<double> out;
    double last = 0.0;
    for (int at = from; at + window <= (int) a.size(); at += window)
    {
        double ar = 0, ai = 0, br = 0, bi = 0;
        for (int i = at; i < at + window; ++i)
        {
            const double p = 2.0 * kPi * hz * i / kRate, w = 1.0 - std::cos (2.0 * kPi * (i - at) / window);
            ar += w * a[(size_t) i] * std::cos (p); ai -= w * a[(size_t) i] * std::sin (p);
            br += w * b[(size_t) i] * std::cos (p); bi -= w * b[(size_t) i] * std::sin (p);
        }
        double turn = std::remainder (std::atan2 (ai, ar) - std::atan2 (bi, br), 2.0 * kPi);
        if (out.empty() && turn < 0.0) turn += 2.0 * kPi;
        if (! out.empty()) turn = last + std::remainder (turn - last, 2.0 * kPi);
        last = turn;
        out.push_back (1000.0 * turn / (2.0 * kPi * hz));
    }
    return out;
}
} // namespace

int main()
{
    FlushDenormals quiet;
    const char* id = "amp.transistor-chorus-120";
    const auto sine = [] (double hz, double level) { return [=] (int i) { return level * std::sin (2.0 * kPi * hz * i / kRate); }; };

    // Off: both loudspeakers the same.
    Player p (id);
    p.set ("chorus", 1);
    p.fx->reset();
    const Stereo off = p.play ((int) kRate, sine (100.0, 0.1));
    between ("off: difference between the loudspeakers", differ (off[0], off[1]), 0, 0);

    // Chorus: the first loudspeaker plays as before, the second one lags by the delay of the line.
    p.set ("chorus", 2); p.fx->reset();
    const Stereo plain = p.play ((int) kRate, sine (100.0, 0.1));
    between ("chorus: what it changes at the first loudspeaker", differ (off[0], plain[0]), 0, 0);
    p.fx->reset();
    const int length = 64 * 2250;                             // 3 s
    const Stereo wet = p.play (length, sine (100.0, 0.05));
    const auto late = lag (wet[0], wet[1], 100.0, 4800, 480); // one value every 10 ms
    const double least = *std::min_element (late.begin(), late.end()), most = *std::max_element (late.begin(), late.end());
    // The filters of the line and the second oversampler add a fraction of a millisecond.
    const double shortest = 512.0 / Side::kFastClock * 1000.0, longest = 512.0 / Side::kSlowClock * 1000.0;
    between ("chorus: shortest delay, ms", least, shortest, shortest + 0.6);
    between ("chorus: longest delay, ms", most, longest, longest + 0.6);
    between ("chorus: swing of the delay, ms", most - least, longest - shortest - 0.15, longest - shortest + 0.05);
    // Time from one longest delay to the next.
    const double middle = 0.5 * (least + most);
    std::vector<double> ups;
    for (size_t i = 1; i < late.size(); ++i) if (late[i - 1] < middle && late[i] >= middle) ups.push_back ((i - 1 + (middle - late[i - 1]) / (late[i] - late[i - 1])) * 0.01);
    between ("chorus: sweeps a second", ups.size() > 1 ? (ups.size() - 1) / (ups.back() - ups.front()) : 0.0, 0.99 * Side::kChorusHz, 1.01 * Side::kChorusHz);

    // Loud and bright enough: the second loudspeaker against the first. The filters: two of
    // third order at 9 kHz, 6 dB together there.
    for (const auto& [hz, lo, hi] : { std::array<double, 3> { 200.0, -0.3, 0.3 }, { 1000.0, -0.3, 0.3 }, { 4000.0, -1.0, 0.2 }, { 9000.0, -8.0, -5.5 } })
    {
        p.fx->reset();
        const Stereo s = p.play (64 * 750, sine (hz, 0.02));
        between ("chorus: second against first loudspeaker at " + std::to_string ((int) hz) + " Hz, dB", 20.0 * std::log10 (rms (s[1], 24000, 48000) / rms (s[0], 24000, 48000)), lo, hi);
    }

    // Vibrato: both play the same bent tone. Pitch: ratio of the clock now to the clock when
    // the sample went in.
    for (const auto& [speed, depth] : { std::array<double, 2> { 5.0, 5.0 }, { 2.0, 10.0 }, { 8.0, 3.0 } })
    {
        p.set ("chorus", 0); p.set ("chorusSpeed", speed); p.set ("chorusDepth", depth); p.fx->reset();
        const double hz = 1000.0, sweep = Side::vibratoHz (speed);
        const Stereo s = p.play (64 * 1500, sine (hz, 0.02));
        between ("vibrato: difference between the loudspeakers", differ (s[0], s[1]), 0, 0);
        // Time between upward crossings of eight periods.
        std::vector<double> cross;
        for (size_t i = 24000; i < s[0].size(); ++i) if (s[0][i - 1] < 0.0 && s[0][i] >= 0.0) cross.push_back (i - 1 + s[0][i - 1] / (s[0][i - 1] - s[0][i]));
        double top = -1.0e9, bottom = 1.0e9;
        for (size_t i = 8; i < cross.size(); ++i) { const double cents = 1200.0 * std::log2 (8.0 * kRate / (cross[i] - cross[i - 8]) / hz); top = std::max (top, cents); bottom = std::min (bottom, cents); }
        const auto clock = [&, d = depth] (double t) { double x = sweep * t; x -= std::floor (x); const double tri = x < 0.25 ? 4 * x : (x < 0.75 ? 2 - 4 * x : 4 * x - 4); return 0.5 * (Side::kFastClock + Side::kSlowClock) + 0.5 * (Side::kFastClock - Side::kSlowClock) * d / 10.0 * tri; };
        double high = -1.0e9, low = 1.0e9;
        for (double t = 0.0; t < 1.0 / sweep; t += 1.0e-4)
        {
            // When did what comes out now go in? 512 ticks ago.
            double ticks = 0.0, before = t; const double dt = 1.0e-5;
            while (ticks < 512.0) { before -= dt; ticks += clock (before) * dt; }
            const double cents = 1200.0 * std::log2 (clock (t) / clock (before));
            high = std::max (high, cents); low = std::min (low, cents);
        }
        const std::string at = "vibrato, speed " + std::to_string ((int) speed) + ", depth " + std::to_string ((int) depth);
        between (at + ": highest pitch, cents", top, 0.85 * high, 1.05 * high);
        between (at + ": lowest pitch, cents", bottom, 1.05 * low, 0.85 * low);
    }

    // Only the left input carries a signal: the second loudspeaker of that side stays its own.
    p.set ("chorus", 0); p.fx->reset();
    const Stereo one = p.play (48000, sine (200.0, 0.05), 0.0);
    between ("two inputs: what the silent one plays", rms (one[1], 24000, 48000), 0, 1.0e-4);
    between ("two inputs: the other one", rms (one[0], 24000, 48000), 0.01, 0.5);

    // The switch moves without a jump: no step larger than the tone itself makes.
    for (const double from : { 0.0, 1.0, 2.0 }) for (const double to : { 0.0, 1.0, 2.0 })
    {
        if (from == to) continue;
        p.set ("chorus", from); p.fx->reset();
        const Stereo s = p.play (64 * 600, sine (200.0, 0.05), 1.0, 64 * 375, to);
        double steps[2] {};
        for (size_t side = 0; side < 2; ++side) for (size_t i = 12000; i < s[side].size(); ++i) { double& w = steps[i < 24000 ? 0 : 1]; w = std::max (w, std::abs (s[side][i] - s[side][i - 1])); }
        between ("switch from " + std::to_string ((int) from) + " to " + std::to_string ((int) to) + ": steepest step against before", steps[1] / steps[0], 0, 1.6);
    }

    // Afterwards it is quiet, and the preamplifier alone has the chorus too.
    p.set ("chorus", 2); p.set ("powerAmp", 0); p.fx->reset();
    const Stereo pre = p.play (64 * 1500, [] (int i) { return i < 24000 ? 0.05 * std::sin (2.0 * kPi * 200.0 * i / kRate) : 0.0; });
    between ("preamplifier alone: second against first output, dB", 20.0 * std::log10 (rms (pre[1], 12000, 24000) / rms (pre[0], 12000, 24000)), -0.3, 0.3);
    between ("preamplifier alone: rest after the tone", rms (pre[1], 86400, 96000), 0, 1.0e-4);
    return finish();
}
