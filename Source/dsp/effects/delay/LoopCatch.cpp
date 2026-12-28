// Records the first stretch after the switch and repeats it until the switch is let go. While
// Hold is off every attack is a switch of its own: its first stretch comes back again and
// again beside the live sound, softer each time, until the next one is ready.
#include "Caught.h"
#include "Swell.h"

namespace mr::delay
{
namespace
{
class LoopCatch : public EchoBlock
{
public:
    enum Param { hold, time, operation, effect, level, note, direct };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return on (hold) ? kLongestTail : 0.001 * timeMs (time, note) * (2.0 + std::log (kGone / kBeside) / std::log (kFalls)); }

private:
    static constexpr double kBeside = 0.45, kFalls = 0.74, kGone = 0.004; // by itself: first repeat, from one to the next, the end
    // One press of the switch: what it recorded and where its loop stands. Two of them,
    // so that a new press can record while the last one still fades out.
    struct Take
    {
        std::array<std::vector<float>, 2> data { std::vector<float> (1, 0.0f), std::vector<float> (1, 0.0f) };
        int length = 0, recorded = 0, place = 0;    // samples; `place` -1: not looping yet
        int old = -1, fade = 0;                     // a second reader while the loop is cut shorter
        bool first = true;                          // the first turn has no end to fade out of
        bool alone = false;                         // caught by an attack, not by the switch
        double size = 0.0;
        Ramp gain;
    };

    void setup() override
    {
        const double fs = sampleRate();
        onset_.prepare (fs); onset_.set (-44.0);
        seam_ = std::max (8, (int) std::lround (0.003 * fs));
        for (auto& t : take_)
        {
            for (auto& d : t.data) d.assign ((size_t) std::ceil (8.0 * fs) + (size_t) seam_ + 8, 0.0f);
            t.gain.prepare (fs, 5.0);
        }
        dry_.prepare (fs, 5.0); effect_.prepare (fs, 10.0); direct_.prepare (fs, 10.0); level_.prepare (fs, 10.0);
    }
    void clear() noexcept override
    {
        for (auto& t : take_) { t.length = t.recorded = 0; t.place = t.old = -1; t.gain.to (0.0, true); t.alone = false; }
        onset_.clear(); held_ = false; now_ = 0; takeOver_ = -1;
    }
    int wanted() const noexcept { return std::max (2 * seam_, (int) std::lround (0.001 * timeMs (time, note) * sampleRate())); }
    void update (bool now) noexcept override
    {
        const auto op = (Operation) choice (operation);
        effect_.to (op == Operation::muteAll || value (effect) <= -59.99 ? 0.0 : dsp::dbToGain (value (effect)), now);
        level_.to (dsp::dbToGain (value (level)), now); direct_.to (share (direct), now);
        if (on (hold) != held_)
        {
            held_ = on (hold);
            if (held_)
            {
                now_ ^= 1;
                auto& t = take_[(size_t) now_];
                t.recorded = 0; t.place = t.old = -1; t.first = true; t.length = wanted(); t.alone = false;
                t.gain.to (1.0, true);
                take_[(size_t) (now_ ^ 1)].gain.to (0.0, false);
            }
            else for (auto& t : take_) t.gain.to (0.0, false);
        }
        auto& t = take_[(size_t) now_];
        if (held_)
        {
            const int length = wanted();
            if (t.place < 0) t.length = std::max (length, std::min (t.recorded + 1, t.length)); // still recording: any later end will do
            else if (length + seam_ <= t.recorded && length != t.length)
            {
                // Shorter: cut at once, same start. Longer than what was caught: waits for the next press.
                t.length = length;
                if (t.place >= length) { t.old = t.place; t.fade = 0; t.place %= length; t.first = false; }
            }
        }
        // Dry sound: gone while muted, or once the loop has taken over.
        const bool looping = held_ && t.place >= 0;
        dry_.to (held_ && (op == Operation::muteAll || (op == Operation::dryKill && looping)) ? 0.0 : 1.0, now);
    }
    // Rising half of a cosine: the two sides of a seam add up to one.
    double rise (int k) const noexcept { return k >= seam_ ? 1.0 : 0.5 - 0.5 * std::cos (kPi * (k + 0.5) / seam_); }
    // The loop at a place. Its start is mixed with what came after its end.
    double play (const Take& t, size_t c, int place) const noexcept
    {
        const auto& d = t.data[c];
        const double up = rise (place);
        if (up == 1.0) return d[(size_t) place];
        return up * d[(size_t) place] + (t.first ? 0.0 : (1.0 - up) * d[(size_t) (t.length + place)]);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            if (! held_ && onset_.step (std::max (std::abs (l[i]), std::abs (r[i]))))
            {
                // The take before the last has to be silent, and the last one done.
                auto& next = take_[(size_t) (now_ ^ 1)]; const auto& last = take_[(size_t) now_];
                if (next.gain.value() == 0.0 && (! last.alone || last.place >= 0))
                {
                    now_ ^= 1;
                    next.recorded = 0; next.place = next.old = -1; next.first = true; next.length = wanted(); next.alone = true; next.size = kBeside;
                    next.gain.to (kBeside, true);
                }
            }
            auto& t = take_[(size_t) now_];
            if (held_ || t.alone)
            {
                if (t.recorded < (int) t.data[0].size() && (t.place < 0 || t.recorded < t.length + seam_))
                {
                    t.data[0][(size_t) t.recorded] = l[i]; t.data[1][(size_t) t.recorded] = r[i];
                    ++t.recorded;
                }
                if (t.place < 0 && t.recorded > t.length) { t.place = 0; if (t.alone) take_[(size_t) (now_ ^ 1)].gain.to (0.0, false); else if ((Operation) choice (operation) == Operation::dryKill) takeOver_ = 0; }
            }
            double w[2] {};
            for (auto& q : take_)
            {
                const double g = q.gain.next();
                if (q.place < 0 || g == 0.0) continue;
                const double fade = q.old >= 0 ? rise (q.fade) : 1.0;
                for (size_t c = 0; c < 2; ++c) w[c] += g * (fade * play (q, c, q.place) + (fade < 1.0 ? (1.0 - fade) * q.data[c][(size_t) q.old] : 0.0));
                if (++q.place >= q.length)
                {
                    q.place = 0; q.first = false;
                    if (q.alone && (q.size *= kFalls) < kGone) q.size = 0.0;
                    if (q.alone && q.gain.value() > 0.0 && (&q == &t || t.place < 0)) q.gain.to (q.size, false);
                }
                if (q.old >= 0 && (++q.fade >= seam_ || ++q.old >= q.recorded)) q.old = -1;
            }
            double dry = dry_.next();
            if (takeOver_ >= 0)                     // the live sound leaves exactly as the loop comes in
            {
                dry = 1.0 - rise (takeOver_);
                if (++takeOver_ >= seam_ || ! held_) { takeOver_ = -1; dry_.to (dry, true); dry_.to (held_ ? 0.0 : 1.0, false); }
            }
            const double g = level_.next(), e = effect_.next(), own = dry * direct_.next();
            l[i] = (float) (g * (own * l[i] + e * w[0])); r[i] = (float) (g * (own * r[i] + e * w[1]));
        }
    }

    std::array<Take, 2> take_;
    Ramp dry_;
    Onset onset_;
    Glide effect_, direct_, level_;
    bool held_ = false;
    int now_ = 0, seam_ = 144, takeOver_ = -1;
};
} // namespace

void addLoopCatch (Registry& r)
{
    EffectInfo i;
    i.id = "delay.catch"; i.name = "Loop Catch";
    i.reference = "Line 6 HX Ratchet";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The seam is a 3 ms cross-fade with the sound that followed the loop. A longer time waits for the next press. While Hold is off every attack catches its own first stretch, which comes back softer each time.";
    i.params = {
        holdParam(), timeParam ("time", "Time", 15.0, 8000.0, 250.0, 0.35), operationParam (1), effectParam (0.0), levelParam(), noteParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<LoopCatch> (r, i);
}
} // namespace mr::delay
