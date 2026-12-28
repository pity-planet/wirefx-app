// Lever Room: the red tower of 1976 with four long levers. Eight long lines are mixed by a matrix that never stands
// still: four slow turns rotate pairs of lines into each other, all the time and each at a pace of its own. No tone of
// the room lasts long enough to ring, and nothing is bent in pitch to get there. The other programs of the tower use the same memory.
//   in > slow clock (25 kHz) > pre-delay 0, 20, 40, 60 > two all-passes > 8 lines, losses > fixed mix > four turning pairs > back
#include "IconCells.h"
#include "Networks.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

class LeverRoom : public ReverbBlock
{
public:
    enum Param { decay, low, high, predelay, program, mix, level, trails };
    enum Program { reverb_, delay_, phase_, chorus_, echo_, space_ };
    static constexpr int N = 8;
    using ReverbBlock::ReverbBlock;

protected:
    static constexpr double kMs[N] { 47.3, 56.9, 65.3, 71.9, 52.7, 61.1, 79.3, 86.7 };
    static constexpr double kLow[4] { 0.5, 1.0, 1.5, 2.0 }, kHigh[4] { 0.25, 0.33, 0.5, 1.0 }, kWait[4] { 0.0, 20.0, 40.0, 60.0 };
    void build() override
    {
        clock_.prepare (fs_, 25000.0, 10800.0); const double fs = clock_.rate(); lines_.prepare (0.001 * 88.0 * fs + 8.0); memory_.prepare (0.62 * fs);
        for (int c = 0; c < 2; ++c) { soft_[c].prepare (fs, c == 0 ? std::array<double, 3> { 3.9, 8.3, 14.1 } : std::array<double, 3> { 4.7, 7.1, 15.7 }); }
        for (int k = 0; k < 4; ++k) turn_[k].prepare (fs_); lfo_.prepare (fs_); change_.prepare (fs_); for (int i = 0; i < N; ++i) lines_.length (i, prime (0.001 * kMs[i] * fs));
    }
    void clear() noexcept override
    {
        clock_.clear(); lines_.clear(); loss_.clear(); memory_.clear(); for (auto& s : soft_) s.clear(); for (int k = 0; k < 4; ++k) { turn_[k].reset(); c_[k] = 1.0f; s_[k] = 0.0f; } lfo_.reset(); for (auto& a : stage_) for (float& v : a) v = 0.0f; dull_ = 0.0f; for (auto& m : move_) m = 200.0; back_ = 0.0f; heard_[0] = heard_[1] = 0.0f;
    }
    // The first lever has sixteen notches, like the original.
    double seconds() const noexcept { const int m = change_.program(); if (m == space_) return 10.0; const double x = std::round (15.0 * std::log (value (decay) / 0.4) / std::log (4.5 / 0.4)) / 15.0; return 0.4 * std::pow (4.5 / 0.4, x); }
    void settings (bool now) noexcept override { change_.ask (choice (program), now); reverb::ReverbBlock::mix (value (mix), dsp::dbToGain (value (level))); aim (now); }
    void aim (bool now) noexcept
    {
        const int m = change_.program(); const double fs = clock_.rate(), t = seconds(); double mean = 0.0;
        // At its last notch the third lever takes nothing away; above 3 s the original fades the treble all the same.
        const double top = choice (high) == 3 ? std::min (0.9, 2.6 / t) : kHigh[choice (high)];
        loss_.corners (fs, 330.0, 4200.0); for (int i = 0; i < N; ++i) { mean += lines_.goal (i) / N; loss_.set (i, lines_.goal (i), t, kLow[choice (low)], top); } if (now) { loss_.jump(); lines_.jump(); }
        wait_ = 1 + (int) (0.001 * kWait[choice (predelay)] * fs); for (int k = 0; k < 4; ++k) turn_[k].rate (0.19 + 0.083 * k + 0.021 * ((k * 5) % 3));
        const double x = std::log (value (decay) / 0.4) / std::log (4.5 / 0.4); step_ = (int) ((0.012 + 0.303 * x) * fs); feed_ = (float) (m == echo_ ? 0.25 + 0.55 * 0.3333 * choice (low) : 0.0); damp_ = (float) (1.0 - std::exp (-2.0 * kPi * 9500.0 * kHigh[choice (high)] / fs)); lfo_.rate (m == phase_ ? 0.09 * std::pow (12.0, x) : 0.35 + 0.9 * x);
        trim (m == reverb_ || m == space_ ? 2.45 * evened (mean / fs, t) : 0.8); reverb::ReverbBlock::trails (isOn (trails), m == reverb_ || m == space_ ? 1.1 * t * std::max (1.0, kLow[choice (low)]) : m == echo_ ? 4.0 : 0.8);
        for (int b = 0; b < kBands; ++b) show (b, loss_.decay (0, lines_.goal (0), kBandHz[b]));
    }
    void tick() noexcept override
    {
        if (change_.tick()) { emptied(); clear(); aim (true); }
        loss_.tick(); lines_.tick(); lfo_.tick(); for (int k = 0; k < 4; ++k) { turn_[k].tick(); const double a = 2.6 * turn_[k].at (0.23 * k); c_[k] = (float) std::cos (a); s_[k] = (float) std::sin (a); }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const int m = change_.program();
        clock_.process (l, r, outL, outR, n, [this, m] (float a, float b, float& x, float& y)
        {
            const float mono = 0.5f * (a + b);
            if (m == reverb_ || m == space_)
            {
                memory_.write (mono); const float in = memory_.at (wait_); const float feed[2] { soft_[0].process (in, 0.62f), soft_[1].process (in, 0.62f) };
                alignas (32) float v[N]; lines_.read (v); loss_.process (v);
                x = 0.42f * (v[0] - v[3] + v[5] - v[6]) + 0.10f * feed[0]; y = 0.42f * (v[1] - v[2] + v[4] - v[7]) + 0.10f * feed[1];
                hadamard<N> (v);
                // Pairs that turn: energy is only handed over, so whatever the angle, nothing grows.
                for (int k = 0; k < 4; ++k) { const int p = k, q = 4 + ((k + 1) & 3); const float u = v[p], w = v[q]; v[p] = c_[k] * u - s_[k] * w; v[q] = s_[k] * u + c_[k] * w; }
                for (int k = 0; k < N; ++k) v[k] += (k & 2 ? -0.5f : 0.5f) * feed[k & 1];
                lines_.write (v); return;
            }
            memory_.write (mono + back_); const double fs = clock_.rate(); back_ = 0.0f;
            const auto place = [this] (int k, double want) { move_[k] += 0.004 * (want - move_[k]); return move_[k]; };
            if (m == delay_) { x = memory_.read (place (0, std::max (4.0, step_ * 0.5) + wait_)); y = memory_.read (place (1, std::max (5.0, (double) step_) + wait_)); }
            else if (m == echo_) { const float d = memory_.read (place (0, std::max (8.0, (double) step_) + wait_)); dull_ += damp_ * (d - dull_); back_ = feed_ * dull_; x = dull_; y = memory_.read (place (1, std::max (8.0, step_ * 0.985) + wait_)); }
            else if (m == chorus_)
            {
                x = y = 0.0f; for (int k = 0; k < 6; ++k) { const float d = memory_.read (place (k, fs * (0.011 + 0.0031 * k + 0.0030 * lfo_.at (k / 6.0 + 0.04 * (k & 1))))); (k & 1 ? y : x) += 0.55f * d; }
            }
            else
            {
                // A comb whose delay sweeps from nothing to a few milliseconds and back, the two sides against each other.
                const double w = 0.5 + 0.5 * lfo_.at(), w2 = 0.5 + 0.5 * lfo_.at (0.5); const float still = memory_.at (1 + (int) (0.0012 * fs)); x = 0.7f * (still + memory_.read (place (0, 4.0 + 0.0050 * fs * w * w))); y = 0.7f * (still + memory_.read (place (1, 4.0 + 0.0050 * fs * w2 * w2)));
            }
        });
        change_.process (outL, outR, n);
    }

private:
    SlowClock clock_;
    Bank<N> lines_;
    Losses<N> loss_;
    Line memory_;
    Chain<3> soft_[2];
    Turn turn_[4], lfo_;
    Change change_;
    float c_[4] {}, s_[4] {}, stage_[2][4] {}, dull_ = 0.0f, back_ = 0.0f, feed_ = 0.0f, damp_ = 1.0f, heard_[2] {}; double move_[6] {};
    int wait_ = 1, step_ = 100;
};
} // namespace

void addLeverRoom (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.lever-room"; i.name = "Lever Room";
    i.reference = "EMT 250 Electronic Reverberator";
    i.note = "The four levers with their notches: 0.4 to 4.5 s in sixteen steps, bass times 0.5 to 2, treble times 0.25, 0.33, 0.5 or free, pre-delay 0, 20, 40 or 60 ms; the clock of 25 kHz; the six programs, Space with its ten seconds. "
             "In Delay, Echo, Phase and Chorus the first lever is the time or the speed, in Echo the second one the number of repeats. The network of the original is not published; the matrix that turns is our own. Mix, Level and Trails are added.";
    i.params = {
        logParam ("decay", "Decay", Unit::seconds, 0.4f, 4.5f, 2.0f), choices ("low", "Low Frequency", { "x 0.5", "x 1", "x 1.5", "x 2" }, 1), choices ("high", "High Frequency", { "x 0.25", "x 0.33", "x 0.5", "Max" }, 2), choices ("predelay", "Pre-Delay", { "0 ms", "20 ms", "40 ms", "60 ms" }, 1),
        choices ("program", "Program", { "Reverb", "Delay", "Phase", "Chorus", "Echo", "Space" }, 0), icon::percent ("mix", "Mix", 32.0f), icon::outLevel(), icon::tailSwitch(),
    };
    addBlock<LeverRoom> (r, i);
}
} // namespace mr::reverb
