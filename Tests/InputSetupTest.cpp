// Channel mapping, gain, polarity and low cut of the input stage.
#include "../Source/engine/InputSetup.h"

#include <chrono>
#include <cstdio>
#include <limits>

using namespace mr;

namespace
{
int failed = 0, total = 0;
void between (const char* name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-52s %-11.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name, got, lo, hi);
}

constexpr double fs = 48000.0;
constexpr int block = 64;

// Two device channels with different tones; returns level and largest step per engine input.
struct Result { double peak[kNumInputs] {}, step[kNumInputs] {}, sign[kNumInputs] {}; };
Result run (InputStage& s, double f0, double f1, int numDevice, int blocks, int settle, long long& t)
{
    Result r; std::vector<float> a (block), b (block); static float last[kNumInputs] {};
    for (int k = 0; k < blocks; ++k)
    {
        const long long t0 = t;
        for (int i = 0; i < block; ++i, ++t) { a[(size_t) i] = (float) (0.5 * std::sin (2 * dsp::kPi * f0 * (double) t / fs)); b[(size_t) i] = (float) (0.25 * std::sin (2 * dsp::kPi * f1 * (double) t / fs)); }
        const float* dev[2] { a.data(), b.data() };
        const float* const* out = s.process (dev, numDevice, block);
        for (int c = 0; c < kNumInputs; ++c) for (int i = 0; i < block; ++i)
        {
            const float v = out[c][i];
            if (t0 + i > 0) r.step[c] = std::max (r.step[c], (double) std::abs (v - last[c]));
            last[c] = v;
            if (k >= settle) { r.peak[c] = std::max (r.peak[c], (double) std::abs (v)); r.sign[c] += v * a[(size_t) i]; }
        }
    }
    return r;
}
} // namespace

int main()
{
    long long t = 0;
    InputStage s;
    s.set (makeInputSetup (InputPreset::bassAndMic, 2));
    s.prepare (fs, block);

    // 31 Hz is the low B of a five-string bass; the voice is a 1 kHz tone.
    Result r = run (s, 31.0, 1000.0, 2, 1500, 500, t);
    between ("bass, left side", r.peak[0], 0.498, 0.502);
    between ("bass, right side: mono sits in the middle", r.peak[1], 0.498, 0.502);
    between ("microphone on the second channel", r.peak[2], 0.249, 0.251);
    between ("aux is not connected", r.peak[3], 0.0, 1.0e-9);

    // Swap the cables: the low cut takes 80 Hz down by 3 dB on the microphone only.
    InputSetup x = makeInputSetup (InputPreset::bassAndMic, 2);
    r = run (s, 1000.0, 80.0, 2, 1500, 750, t);
    between ("microphone low cut at 80 Hz, dB", dsp::gainToDb (r.peak[2] / 0.25), -3.1, -2.9);
    r = run (s, 1000.0, 25.0, 2, 1500, 750, t);
    between ("rumble at 25 Hz on the microphone, dB", dsp::gainToDb (r.peak[2] / 0.25), -21.0, -19.5);

    x[0].gainDb = 6.0f; x[1].invert = true; x[2].mute = true; s.set (x);
    r = run (s, 200.0, 1000.0, 2, 1500, 500, t);
    between ("gain +6 dB", r.peak[0] / 0.5, 1.98, 2.01);
    between ("polarity stays in phase", r.sign[0] > 0, 1, 1);
    between ("polarity inverted", r.sign[1] < 0, 1, 1);
    between ("muted microphone", r.peak[2], 0.0, 1.0e-6);

    // Moving an input to another channel must not click. A 200 Hz tone at 0.5
    // steps by at most 0.0131 per sample; the 5 ms fade adds a little.
    x = makeInputSetup (InputPreset::bassAndMic, 2); s.set (x); run (s, 200.0, 200.0, 2, 400, 0, t);
    x[0].device = 1; s.set (x);
    r = run (s, 200.0, 200.0, 2, 400, 300, t);
    between ("largest step while switching channels", r.step[0], 0.0, 0.016);
    between ("level after switching", r.peak[0], 0.249, 0.251);

    // The low cut is switched in silence as well: a bass note must not jump.
    x = makeInputSetup (InputPreset::bassAndMic, 2); s.set (x); run (s, 40.0, 40.0, 2, 400, 0, t);
    double worst = 0.0;
    for (float hz : { 80.0f, 0.0f, 300.0f, 60.0f, 0.0f }) { x[0].lowCutHz = hz; s.set (x); worst = std::max (worst, run (s, 40.0, 40.0, 2, 201, 0, t).step[0]); }
    between ("largest step while changing the low cut", worst, 0.0, 0.006);
    r = run (s, 40.0, 40.0, 2, 400, 200, t);
    between ("  and off means off: level", r.peak[0], 0.4999, 0.5001);

    {
        // One broken sample from a driver must not end the input.
        InputSetup mic = makeInputSetup (InputPreset::microphone, 1);
        InputStage broken; broken.set (mic); broken.prepare (fs, block);
        std::vector<float> in (block); const float* dev[1] { in.data() }; double level = 0.0;
        for (int k = 0; k < 1500; ++k)
        {
            for (int i = 0; i < block; ++i) in[(size_t) i] = (float) (0.5 * std::sin (0.13 * (k * block + i)));
            if (k == 400) { in[7] = std::numeric_limits<float>::quiet_NaN(); in[9] = std::numeric_limits<float>::infinity(); }
            const float* const* out = broken.process (dev, 1, block);
            for (int i = 0; i < block; ++i) level = ! std::isfinite (out[2][i]) ? 1.0e9 : (k > 1000 ? std::max (level, (double) std::abs (out[2][i])) : level);
        }
        between ("microphone after one NaN and one infinity, level", level, 0.499, 0.501);
    }

    // A host may hand over more than it announced. All of it has to come back.
    {
        InputStage big; big.set (makeInputSetup (InputPreset::guitar, 1)); big.prepare (fs, 32);
        std::vector<float> in (2048, 0.25f); const float* dev[1] { in.data() };
        for (int k = 0; k < 20; ++k) big.process (dev, 1, 2048);
        const float* const* out = big.process (dev, 1, 2048);
        double lowest = 1.0; for (int i = 0; i < 2048; ++i) lowest = std::min (lowest, (double) out[0][i]);
        between ("block of 2048 after announcing 32, lowest sample", lowest, 0.2499, 0.2501);
        between ("  the header says how long a block may be", big.maxBlock(), 2048, 1.0e6);
    }
    {
        // Inputs that fall silent must not get expensive: no denormal numbers in the filters.
        InputSetup all = makeInputSetup (InputPreset::workstation, 6);
        for (auto& c : all) c.lowCutHz = 40.0f;
        InputStage quiet; quiet.set (all); quiet.prepare (fs, block);
        std::vector<float> loud (block, 0.5f), none (block, 0.0f);
        const float* a[6]; const float* z[6]; for (int i = 0; i < 6; ++i) { a[i] = loud.data(); z[i] = none.data(); }
        const auto cost = [&] (const float* const* dev) { const auto from = std::chrono::steady_clock::now(); for (int k = 0; k < 750; ++k) quiet.process (dev, 6, block); return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - from).count(); };
        const double busy = std::min ({ cost (a), cost (a), cost (a) });
        double slowest = 0.0;
        for (int second = 0; second < 12; ++second) slowest = std::max (slowest, std::min (cost (z), cost (z)));
        between ("silence against signal, time of the slowest second", slowest / busy, 0.0, 2.5);
    }

    const InputSetup one = makeInputSetup (InputPreset::bassAndMic, 1);
    between ("one-channel interface: no microphone", one[2].device, -1, -1);
    s.set (makeInputSetup (InputPreset::workstation, 6));
    r = run (s, 500.0, 500.0, 2, 400, 300, t);
    between ("missing device channels are silent", r.peak[2] + r.peak[3] + r.peak[4] + r.peak[5], 0.0, 1.0e-6);
    between ("tuner reaches the low B", hintsFor (SourceKind::bass).tunerLowestHz, 0.0, 30.87);

    std::printf ("\n%d checks, %d failed\n", total, failed);
    return failed ? 1 : 0;
}
