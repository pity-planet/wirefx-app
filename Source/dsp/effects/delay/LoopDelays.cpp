// Delays that are half a looper.
//
//   Four Head Rail   one loop of tape with four heads: a knob moves them along the rail, another
//                    says how much the later ones give. With Keep the tape is not erased any more
//   Turned Solo      a loop that keeps its place and its direction, and beside it the hands: while
//                    the switch is down, what is played now comes back to front, and only that
#include "Backward.h"
#include "EchoBlock.h"

namespace mr::delay
{
namespace
{
// ------------------------------------------------------------------------------------------
class HeadRail : public EchoBlock
{
public:
    enum { time, gap, ratio, feedback, damp, mix, keep, spread, flutter, note, levelP };
    static constexpr double kMost = 5900.0;
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (keep) ? kLongestTail : loopTail (0.001 * timeMs (time, note), loopGain()); }

private:
    double loopGain() const noexcept { return 0.97 * share (feedback); }
    void setup() override
    {
        const double fs = sampleRate();
        for (auto& l : tape_) l.prepare (0.001 * kMost * fs + 0.01 * fs + 64.0);
        for (auto& side : tap_) for (auto& t : side) t.prepare (fs, 60.0);
        for (auto& d : dull_) d.prepare (fs);
        for (auto* g : { &back_, &dry_, &wet_, &open_, &sway_, &thin_ }) g->prepare (fs, 15.0);
        for (auto& g : head_) for (auto& s : g) s.prepare (fs, 15.0);
        for (auto& f : low_) f.set (fs, 40.0);
    }
    void clear() noexcept override { for (auto& l : tape_) l.clear(); for (auto& d : dull_) d.clear(); for (auto& f : low_) f.reset(); dirty_ = 0; last_ = 0; drift_ = dsp::Lfo(); drift_.prepare (sampleRate()); drift_.setShape (dsp::Lfo::Shape::drift); drift_.setRate (1.7); }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), longest = 0.001 * timeMs (time, note, 60.0, kMost) * fs, bend = std::exp2 ((50.0 - value (gap)) / 25.0), q = 0.35 + 0.65 * share (ratio);
        double power = 0.0; double g[4];
        for (int k = 0; k < 4; ++k) { g[k] = std::pow (q, k); power += g[k] * g[k]; }
        for (int k = 0; k < 4; ++k)
        {
            // Even at the middle; crowded at the start on the left, crowded at the last head on the right.
            const double place = std::max (24.0, longest * std::pow (0.25 * (k + 1), bend));
            const double pan = share (spread) * ((k & 1) != 0 ? 1.0 : -1.0) * (k < 2 ? 1.0 : 0.55), level = 1.05 * g[k] / std::sqrt (power);
            for (int c = 0; c < 2; ++c) { tap_[c][k].to (place, now); head_[c][k].to (level * std::sqrt (std::max (0.0, 1.0 + (c == 0 ? -pan : pan))), now); }
        }
        if (now) grows_ = false;
        else if (longest > last_ && ! grows_)
        {
            // What is wiped ends in a hard edge just behind the last head. Now that the head moves back it will be heard: it gets a slope.
            grows_ = true; constexpr int slope = kBehind - 24; for (auto& t : tape_) for (int k = 0; k < slope && last_ + kBehind - k > 24; ++k) { const int d = std::min (last_ + kBehind - k, (int) t.longest() - 1); const double x = (k + 0.5) / slope; t.add (d, (x * x * (3.0 - 2.0 * x) - 1.0) * t.at (d)); }
        }
        if (now) before_ = 0; else if (longest > last_) before_ = 0; else if (longest < last_) before_ = std::max (before_, last_);
        last_ = (int) std::ceil (longest);
        const bool kept = on (keep);
        back_.to (kept ? 1.0 : loopGain(), now); open_.to (1.0, now); thin_.to (kept ? 0.0 : 1.0, now);
        for (auto& d : dull_) d.set (blend (value (damp)), ! kept && value (damp) > 0.5, now);
        const double m = share (mix), level = dsp::dbToGain (value (levelP));
        dry_.to (level * dryGain (m), now); wet_.to (level * wetGain (m), now); sway_.to (kept ? 0.0 : 0.00045 * fs * share (flutter), now);
    }
    static double blend (double percent) noexcept { return 14000.0 * std::pow (900.0 / 14000.0, 0.01 * percent); }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double sway = sway_.next(), wave = sway > 1.0e-6 ? sway * (1.0 + drift_.at()) : 0.0; drift_.advance();
            const double fb = back_.next(), t = thin_.next(), d = dry_.next(), w = wet_.next();
            float* const side[2] { l + i, r + i };
            for (int c = 0; c < 2; ++c)
            {
                double y = 0.0, last = 0.0;
                for (int k = 0; k < 4; ++k) { const double v = tap_[c][k].read (tape_[c], wave); y += head_[c][k].next() * v; if (k == 3) last = v; }
                const double x = *side[c], again = dull_[c].process (last), cut = low_[c].high (again);
                // The last head feeds the tape. Kept, it passes round without a filter and without a loss.
                tape_[c].write (loopLimit (x + fb * (again + t * (cut - again))));
                *side[c] = (float) (d * x + w * y);
            }
            erase();
        }
    }
    // Behind the last head the tape is wiped, so that a longer time finds nothing old. After the time
    // was made shorter there is more to wipe: a few steps with every sample.
    void erase() noexcept
    {
        if (! tap_[0][3].moving()) { before_ = 0; grows_ = false; }
        const int end = std::max (last_, before_) + kBehind; dirty_ = std::min (dirty_ + 1, (int) tape_[0].longest() - 1);
        for (int k = 0; k < 64 && dirty_ > end; ++k, --dirty_) for (auto& t : tape_) t.add (dirty_, -t.at (dirty_));
    }
    static constexpr int kBehind = 200;       // samples: room for the flutter and the kernel
    int last_ = 0, before_ = 0, dirty_ = 0; bool grows_ = false;
    Line tape_[2];
    FadeTap tap_[2][4];
    Glide head_[2][4], back_, dry_, wet_, open_, sway_, thin_;
    Cut dull_[2] { Cut (Cut::Kind::high), Cut (Cut::Kind::high) };
    dsp::OnePole low_[2];
    dsp::Lfo drift_;
};

// ------------------------------------------------------------------------------------------
class TurnedSolo : public EchoBlock
{
public:
    enum { solo, stretch, record, play, overdub, soloLevel, loopLevel, beside, print, note, levelP };
    static constexpr double kLongest = 24.0;        // seconds of loop
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return length_ > 0 && on (play) ? kLongestTail : 0.0022 * timeMs (stretch, note); }
    int numReadouts() const noexcept override { return 2; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Loop length" : "Loop place"; }  // seconds, percent
    float readout (int i) const noexcept override { return shown_[i == 0 ? 0 : 1].load (std::memory_order_relaxed); }

private:
    void setup() override
    {
        const double fs = sampleRate();
        seam_ = std::max (16, (int) (0.006 * fs)); room_ = (int) (kLongest * fs);
        for (auto& d : loop_) d.assign ((size_t) (room_ + seam_ + 8), 0.0f);
        for (auto& l : line_) l.prepare (Backward::reach (2.02 * fs, fs) + 64.0);
        back_.prepare (fs);
        for (auto* g : { &turned_, &live_, &loud_, &keep_, &level_ }) g->prepare (fs, 5.0);
        rolling_.prepare (fs, 5.0); adding_.prepare (fs, 5.0);
    }
    void clear() noexcept override
    {
        for (auto& l : line_) l.clear(); back_.clear();
        length_ = recorded_ = place_ = 0; recording_ = first_ = false; wasRecord_ = wasSolo_ = false; now_ = false; rolling_.snap (0.0); adding_.snap (0.0); write_ = 0; tell();
    }
    void update (bool now) noexcept override
    {
        const double g = dsp::dbToGain (value (levelP));
        back_.length (0.001 * timeMs (stretch, note) * sampleRate());
        if (on (solo) != wasSolo_) { wasSolo_ = on (solo); if (wasSolo_ && ! now) now_ = true; }
        turned_.to (on (solo) ? 1.12 * share (soloLevel) : 0.0, now); live_.to (on (solo) ? share (beside) : 1.0, now);
        loud_.to (share (loopLevel), now); level_.to (g, now); keep_.to (on (print) ? 1.0 : 0.0, now);
        if (on (record) != wasRecord_)
        {
            wasRecord_ = on (record);
            if (wasRecord_) { recording_ = true; recorded_ = 0; length_ = 0; rolling_.snap (0.0); }
            else close();
        }
        const bool goes = length_ > 0 && on (play);
        if (goes && rolling_.value() <= 0.0) { place_ = 0; first_ = true; }
        rolling_.to (goes ? 1.0 : 0.0, false); adding_.to (goes && on (overdub) && ! recording_ ? 1.0 : 0.0, false);
    }
    // The loop starts on the sample on which the switch is let go, and its last few milliseconds are
    // still written: they are what its beginning is blended with.
    void close() noexcept
    {
        if (! recording_) return;
        if (recorded_ < 4 * seam_) { recording_ = false; length_ = recorded_ = 0; return; }
        length_ = recorded_; place_ = 0; first_ = true; recording_ = false; write_ = seam_; rolling_.snap (on (play) ? 1.0 : 0.0);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double x[2] { l[i], r[i] };
            back_.step (line_[0], line_[1], now_); now_ = false;
            const double t = turned_.next(), d = live_.next(), g = level_.next(), roll = rolling_.next(), add = adding_.next(), u = loud_.next(), p = keep_.next();
            double hand[2], y[2];
            for (int c = 0; c < 2; ++c)
            {
                line_[c].write (x[c]);
                hand[c] = d * x[c] + (t > 0.0 ? t * back_.read (line_[c], 0.0) : 0.0);
                const double kept = x[c] + p * (hand[c] - x[c]);
                auto& m = loop_[(size_t) c];
                if (recording_) m[(size_t) recorded_] = (float) kept;
                else if (write_ > 0) m[(size_t) (length_ + seam_ - write_)] = (float) kept;
                y[c] = 0.0;
                if (length_ > 0 && (roll > 0.0 || rolling_.moving()))
                {
                    double v = m[(size_t) place_];
                    if (place_ < seam_) { const double up = 0.5 - 0.5 * std::cos (kPi * (place_ + 0.5) / seam_); v = up * v + (first_ ? 0.0 : (1.0 - up) * m[(size_t) (length_ + place_)]); }
                    if (add > 0.0)
                    {
                        m[(size_t) place_] = (float) loopLimit (m[(size_t) place_] + add * kept);
                        if (place_ < seam_) m[(size_t) (length_ + place_)] = (float) loopLimit (m[(size_t) (length_ + place_)] + add * kept);
                    }
                    y[c] = roll * u * v;
                }
            }
            if (recording_ && ++recorded_ >= room_) { close(); }
            else if (! recording_ && write_ > 0) --write_;
            if (length_ > 0 && (roll > 0.0 || rolling_.moving())) { if (++place_ >= length_) { place_ = 0; first_ = false; } }
            l[i] = (float) (g * (hand[0] + y[0])); r[i] = (float) (g * (hand[1] + y[1]));
        }
        tell();
    }
    void tell() noexcept
    {
        shown_[0].store ((float) ((recording_ ? recorded_ : length_) / sampleRate()), std::memory_order_relaxed);
        shown_[1].store (length_ > 0 ? 100.0f * (float) place_ / (float) length_ : 0.0f, std::memory_order_relaxed);
    }
    std::array<std::vector<float>, 2> loop_ { std::vector<float> (8, 0.0f), std::vector<float> (8, 0.0f) };
    Line line_[2];
    Backward back_;
    Glide turned_, live_, loud_, keep_, level_, rolling_, adding_;
    int seam_ = 16, room_ = 0, length_ = 0, recorded_ = 0, place_ = 0, write_ = 0;
    bool recording_ = false, first_ = false, wasRecord_ = false, wasSolo_ = false, now_ = false;
    std::atomic<float> shown_[2] { 0.0f, 0.0f };
};
} // namespace

void addLoopDelays (Registry& r)
{
    EffectInfo i;
    i.method = Method::behavioural;
    i.id = "delay.head-rail"; i.name = "Four Head Rail"; i.reference = "Akai Headrush E2, tape echo mode";
    i.note = "One loop of tape up to 5.9 s with four heads. Head Gap slides them along the rail, Ratio sets how much the later ones give, the last one feeds the tape, and High Damp dulls every turn. Keep stops the erasing: what is on the tape stays, "
             "what is played is added, and it fades again when Keep is let go. Our own design after the published controls; the laws of the knobs are ours.";
    i.params = { timeParam ("time", "Time", 60.0, 5900.0, 900.0, 0.4), percentParam ("gap", "Head Gap", 50.0), percentParam ("ratio", "Head Ratio", 78.0), feedbackParam (38.0), percentParam ("damp", "High Damp", 45.0), mixParam (45.0),
                 switchParam ("keep", "Keep", false), percentParam ("spread", "Spread", 60.0), percentParam ("flutter", "Flutter", 20.0), noteParam(), levelParam() };
    addBlock<HeadRail> (r, i);

    i.id = "delay.turned-solo"; i.name = "Turned Solo"; i.reference = "Boomerang III Phrase Sampler, reverse solo";
    i.note = "While Reverse Solo is down, what is played now comes back to front, stretch by stretch; a loop recorded with Record keeps its place, its beat and its direction meanwhile. Let the switch go and the hands are heard forward again at once. "
             "Overdub adds to the loop, forward or as it is heard. Our own design after the published functions. The loop holds up to 24 s and is not stored with the preset.";
    i.params = { switchParam ("solo", "Reverse Solo", true), timeParam ("stretch", "Stretch", 80.0, 2000.0, 560.0), switchParam ("record", "Record", false), switchParam ("play", "Play", true), switchParam ("overdub", "Overdub", false),
                 percentParam ("sololevel", "Solo Level", 100.0), percentParam ("looplevel", "Loop Level", 90.0), percentParam ("beside", "Forward Beside", 0.0), switchParam ("print", "Record as Heard", false), noteParam(), levelParam() };
    addBlock<TurnedSolo> (r, i);
}
} // namespace mr::delay
