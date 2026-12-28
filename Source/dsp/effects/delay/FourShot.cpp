// Held, it catches the last quarter of Time and fires it four times, then catches the
// next piece. The first shot of a group is the sound just played, on its way into the piece.
// Each of the four lands in a place of its own between the sides.
#include "Lines.h"

namespace mr::delay
{
namespace
{
class FourShot : public EchoBlock
{
public:
    enum Param { time, duty, trigger, effect, feedback, highcut, direct, note, width };
    static constexpr double kLongest = 1.6; // seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        return on (trigger) ? loopTail (0.001 * timeMs (time, note), share (feedback)) + 0.001 * timeMs (time, note) : 0.02;
    }

private:
    struct Channel
    {
        Line line;
        std::array<std::vector<float>, 2> piece; // the one that sounds, and the one before it
        Cut high { Cut::Kind::high };
    };
    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_)
        {
            c.line.prepare (0.25 * kLongest * fs + 2.0); c.high.prepare (fs);
            for (auto& p : c.piece) p.assign ((size_t) (0.25 * kLongest * fs) + 2, 0.0f);
        }
        for (auto* g : { &wet_, &dry_, &duty_, &wide_ }) g->prepare (fs, 10.0);
        away_ = 1.0 / (0.005 * fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.line.clear(); c.high.clear(); for (auto& p : c.piece) std::fill (p.begin(), p.end(), 0.0f); }
        running_ = false; at_ = shot_ = 0; length_ = before_ = 0; now_ = 0; gate_ = 0.0;
    }
    void update (bool now) noexcept override
    {
        want_ = 0.25 * 0.001 * timeMs (time, note) * sampleRate();
        // At the very start of the dial a tick remains; nothing at all would be of no use.
        duty_.to (std::max (0.04, share (duty)), now);
        wet_.to (loudTop (share (effect), 1.0, 2.5, 1.2), now); dry_.to (share (direct), now); wide_.to (share (width), now);
        keep_ = share (feedback);
        for (auto& c : ch_) c.high.set (value (highcut), ! atMax (highcut), now);
    }
    void group() noexcept // four shots begin: a new piece, and a new time if there is one
    {
        before_ = running_ ? length_ : 0;
        if (! running_) { over_ = 0.0; running_ = true; }
        quarter_ = want_;
        length_ = (int) std::floor (quarter_);
        part_ = quarter_ - length_;
        now_ ^= 1;
        shot_ = at_ = 0;
        // The new and what stays of the old one keep the loudness; at 100 % the first piece stays for ever.
        fresh_ = before_ > 0 ? std::sqrt (1.0 - keep_ * keep_) : 1.0;
        stays_ = before_ > 0 ? keep_ : 0.0;
        this_ = length_;
    }
    // A shorter piece that has to fill a longer one is heard more than once: it closes and
    // opens within 2 ms where it begins again.
    double seam (int at) const noexcept
    {
        if (before_ >= length_) return 1.0;
        const double p = std::min (at, before_ - at) / (0.002 * sampleRate());
        return p >= 1.0 ? 1.0 : 0.5 - 0.5 * std::cos (kPi * p);
    }
    // Loudness of a shot, `at` samples after its start: open for the share `duty`, measured at
    // half height. The longer the shots, the harder their edges.
    double window (double duty) const noexcept
    {
        const double fs = sampleRate(), open = duty * quarter_, edge = std::min ((0.0007 + 0.006 * (1.0 - duty)) * fs, open), at = at_ + 0.5;
        const double lead = std::min ({ at, open + edge - at, this_ - at }) / edge;
        return lead <= 0.0 ? 0.0 : (lead >= 1.0 ? 1.0 : 0.5 - 0.5 * std::cos (kPi * lead));
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const bool held = on (trigger);
        for (int i = 0; i < n; ++i)
        {
            if (held && gate_ <= 0.0) { running_ = false; group(); }
            gate_ = held ? std::min (1.0, gate_ + away_ * 8.0) : std::max (0.0, gate_ - away_);
            const double wet = wet_.next(), dry = dry_.next(), duty = duty_.next();
            const bool sounds = gate_ > 0.0;
            const double w = sounds ? gate_ * window (duty) : 0.0;
            double heard[2] {};
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                double y = 0.0;
                if (sounds)
                {
                    auto& piece = q.piece[(size_t) now_];
                    if (shot_ == 0 && at_ < length_)
                    {
                        // Reading before writing: the sample `length` ago is one place nearer.
                        double v = fresh_ * q.line.at (length_ - 1);
                        if (stays_ > 0.0) v += stays_ * seam (at_ % before_) * q.piece[(size_t) (now_ ^ 1)][(size_t) (at_ % before_)];
                        piece[(size_t) at_] = (float) loopLimit (v);
                    }
                    y = w * piece[(size_t) std::min (at_, length_ - 1)];
                }
                q.line.write (x);
                y = q.high.process (y);
                heard[c] = wet * y;
            }
            constexpr double kLands[4] { -0.95, 0.95, -0.5, 0.5 };
            const double off = 0.5 * wide_.next() * kLands[shot_ & 3] * (heard[0] + heard[1]);
            heard[0] -= off; heard[1] += off;
            l[i] = (float) (dry * l[i] + heard[0]); r[i] = (float) (dry * r[i] + heard[1]);
            if (sounds && ++at_ >= this_)
            {
                at_ = 0;
                if (++shot_ >= 4) group();
                // The fraction of a sample that a quarter of the time leaves over is saved up.
                over_ += part_;
                this_ = length_;
                if (over_ >= 1.0) { over_ -= 1.0; ++this_; }
            }
            if (! sounds) running_ = false;
        }
    }

    std::array<Channel, 2> ch_;
    Glide wet_, dry_, duty_, wide_;
    double want_ = 6000.0, quarter_ = 6000.0, part_ = 0.0, over_ = 0.0, keep_ = 0.0, fresh_ = 1.0, stays_ = 0.0, gate_ = 0.0, away_ = 0.01;
    int length_ = 0, before_ = 0, this_ = 0, at_ = 0, shot_ = 0, now_ = 0;
    bool running_ = false;
};
} // namespace

void addFourShot (Registry& r)
{
    EffectInfo i;
    i.id = "delay.fourshot"; i.name = "Four Shot";
    i.reference = "BOSS DD-8 Glitch mode; BOSS GX-1 Glitch";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "What Duty does exactly is not published; here it is the share of a shot that sounds, and longer shots have harder edges. Feedback is how much of the old piece stays when the next one is caught.";
    i.params = {
        timeParam ("time", "Time", 40.0, 1600.0, 500.0), percentParam ("duty", "Duty", 75.0), switchParam ("trigger", "Trigger", true), percentParam ("effect", "Effect Level", 100.0, 0.0, 120.0),
        feedbackParam (60.0), highCutParam(), percentParam ("direct", "Direct Level", 100.0), noteParam(),
        widthParam(),
    };
    addBlock<FourShot> (r, i);
}
} // namespace mr::delay
