// Eight Modes: a compact digital echo with one time knob that belongs to the mode: four ranges that touch each
// other, an echo with a chorus in it, one that sounds like buckets, one that plays backwards, and a hold that records.
//   in + feedback > 24-bit line > (chorus of two voices | bucket voice | backwards) > tone > out, feedback
#include "Backward.h"
#include "Grit.h"
#include "IconParts.h"
#include "IconTake.h"
#include "Stage.h"

namespace mr::delay
{
namespace
{
class EightModes : public EchoBlock
{
public:
    enum Param { echo, feedback, time, mode, note, transport, width, level, direct };
    enum Mode { ms50, ms200, ms800, ms3200, hold, modulate, analog, reverse };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return choice (mode) == hold && choice (transport) != 0 ? kLongestTail : loopTail (seconds(), loopGain()); }
    int numReadouts() const noexcept override              { return 1; }
    const char* readoutName (int) const noexcept override  { return "Time ms"; }
    float readout (int) const noexcept override            { return shown_.load (std::memory_order_relaxed); }

private:
    struct Range { double low, high; };
    Range range() const noexcept { constexpr Range r[8] { { 1.0, 50.0 }, { 50.0, 200.0 }, { 200.0, 800.0 }, { 800.0, 3200.0 }, { 200.0, 800.0 }, { 20.0, 800.0 }, { 20.0, 800.0 }, { 300.0, 3200.0 } }; return r[choice (mode)]; }
    double seconds() const noexcept
    {
        const auto r = range(); if (choice (note) > 0) return 0.001 * noteMs (choice (note), bpm(), r.low, r.high);
        return 0.001 * (r.low + (r.high - r.low) * std::pow (0.1 * value (time), r.low < 10.0 ? 1.0 : 1.4));
    }
    double loopGain() const noexcept { const int m = choice (mode); return 0.1 * value (feedback) * (m == analog ? 1.12 : m == reverse ? 0.92 : 1.0); }

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& l : line_) l.prepare (Backward::reach (3.2 * fs, fs) + 64.0);
        for (auto& t : tap_) t.prepare (fs, 30.0);
        for (auto& d : dark_) d.prepare (fs);
        turned_.prepare (fs); take_.prepare (fs, 20.0); dip_.prepare (fs); entry_.prepare (fs); sway_.prepare (fs); glide_.prepare (fs, 70.0);
        for (auto* g : { &fb_, &wet_, &all_, &wide_, &chorus_, &direct_ }) g->prepare (fs, 12.0);
        for (auto& s : smooth_) s.set (fs, 11000.0);
    }
    void clear() noexcept override { for (auto& l : line_) l.clear(); for (auto& d : dark_) d.clear(); for (auto& s : smooth_) s.reset(); turned_.clear(); take_.clear(); sway_.clear(); }
    void update (bool now) noexcept override { dip_.to (choice (mode), now); wet_.to (loudTop (0.1 * value (echo), 0.7, 3.0), now); direct_.to (share (direct), now); all_.to (dsp::dbToGain (value (level)), now); wide_.to (share (width), now); settle (now); take_.ask (dip_.value() == hold ? choice (transport) : 0); shown_.store ((float) (1000.0 * seconds()), std::memory_order_relaxed); }
    void settle (bool now) noexcept
    {
        const double fs = sampleRate(), t = seconds() * fs; const int m = dip_.value();
        for (auto& p : tap_) p.to (t, now); glide_.to (t, now); turned_.length (t); turned_.loop (loopGain()); fb_.to (loopGain(), now);
        chorus_.to (m == modulate ? 1.0 : 0.0, now); sway_.set (0.85, m == modulate ? 0.0021 * fs : 0.0, now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const int had = dip_.value(); const double heard = dip_.next(); if (dip_.value() != had) { for (auto& q : line_) q.clear(); turned_.clear(); entry_.shut(); settle (true); take_.ask (0); }
            const int m = dip_.value(); const double fb = fb_.next(), wet = wet_.next() * heard, all = all_.next(), dry = direct_.next(), wide = wide_.next(), more = chorus_.next(); sway_.next();
            const double gate = entry_.next(), in[2] { gate * l[i], gate * r[i] }; double y[2] {};
            if (m == hold) take_.step (in[0], in[1], false, false, 0.999, y[0], y[1]);
            else
            {
                if (m == reverse) turned_.step (line_[0], line_[1], false);
                const double t = glide_.next();
                for (size_t c = 0; c < 2; ++c)
                {
                    const Line& q = line_[c];
                    if (m == reverse) y[c] = turned_.read (q, 0.0);
                    else if (m == analog) y[c] = 1.08 * dark_[c].process (q.read (std::max (t - dark_[c].lag(), 16.0)));
                    else if (m == modulate)
                    {
                        // Two voices a third of a turn apart next to the straight one, darker than it.
                        const double a = tap_[c].read (q), b = q.read (std::max (16.0, t + sway_.sine (0.5 * (double) c * wide) + sway_.depth())), d = q.read (std::max (16.0, t + sway_.sine (0.33 + 0.5 * (double) c * wide) + sway_.depth()));
                        y[c] = a + more * (0.62 * a + 0.55 * smooth_[c].low (b + d) - a);
                    }
                    else y[c] = tap_[c].read (q);
                }
                for (size_t c = 0; c < 2; ++c)
                {
                    const double x = in[c] + loopLimit (fb * y[c]);
                    line_[c].write (std::nearbyint (std::clamp (x, -2.0, 2.0) * 8388608.0) / 8388608.0);
                }
            }
            l[i] = (float) (all * (dry * l[i] + wet * y[0])); r[i] = (float) (all * (dry * r[i] + wet * y[1]));
        }
    }

    std::array<Line, 2> line_;
    std::array<FadeTap, 2> tap_;
    std::array<DarkVoice, 2> dark_ { DarkVoice (3300.0), DarkVoice (3300.0) };
    std::array<dsp::OnePole, 2> smooth_;
    Backward turned_;
    LoopTake take_;
    Dip dip_;
    Entry entry_;
    Sweep sway_;
    Glide fb_, wet_, all_, wide_, chorus_, direct_;
    Pull glide_;
    std::atomic<float> shown_ { 0.0f };
};
} // namespace

void addEightModes (Registry& r)
{
    EffectInfo i;
    i.id = "delay.eight-modes"; i.name = "Eight Modes";
    i.reference = "BOSS DD-7 Digital Delay";
    i.note = "The eight modes and the range of the time knob in each of them follow the manual: 1 to 50, 50 to 200, 200 to 800 and 800 to 3200 ms, 20 to 800 ms with Modulate and Analog, 300 to 3200 ms with Reverse, 20 seconds of Hold in stereo. "
             "The chorus, the bucket voice and the way it turns the sound round are our own. Loop stands for the pedal in the Hold mode; Note, Width, Level and Direct Level are added.";
    i.params = {
        knobParam ("echo", "E.Level", 3.9), knobParam ("feedback", "F.Back", 3.8), knobParam ("time", "D.Time", 5.5), choiceParam ("mode", "Mode", { "50 ms", "200 ms", "800 ms", "3200 ms", "Hold", "Modulate", "Analog", "Reverse" }, EightModes::ms800),
        noteParam(), choiceParam ("transport", "Loop", { "Stop", "Record", "Play", "Overdub" }, 0), percentParam ("width", "Width", 50.0), levelParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<EightModes> (r, i);
}
} // namespace mr::delay
