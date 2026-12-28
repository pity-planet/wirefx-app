// Full-band delay whose repeats step back while something is played and return in the
// gaps, or the other way round. The filters sit in the feedback path only. The width comes from
// a second place on the line, 14 ms further back: added on the left and taken away on the right.
#include "Lines.h"

namespace mr::delay
{
namespace
{
// Tells whether the input lies above a threshold, and turns that into a gain with an
// attack and a release in dB. The level is the highest peak of the last 16 to 20 ms:
// half a period of the lowest string, so the gain does not follow single waves.
class Steward
{
public:
    void prepare (double fs) noexcept { fs_ = fs; slot_ = std::max (1, (int) (0.004 * fs)); depth_.prepare (fs, 10.0); flip_.prepare (fs, 10.0); }
    void clear() noexcept { peaks_.fill (0.0); at_ = count_ = 0; busy_ = false; away_ = 0.0; }
    void set (double thresholdDb, double depthDb, double attackMs, double releaseMs, bool gate, bool now) noexcept
    {
        above_ = dsp::dbToGain (thresholdDb); below_ = 0.708 * above_; // 3 dB of hysteresis
        attack_ = 1.0 - std::exp (-1000.0 / (attackMs * fs_)); release_ = 1.0 - std::exp (-1000.0 / (releaseMs * fs_));
        depth_.to (depthDb / 8.685889638, now); flip_.to (gate ? 1.0 : 0.0, now);
    }
    double next (double left, double right) noexcept
    {
        peaks_[at_] = std::max ({ peaks_[at_], std::abs (left), std::abs (right) });
        const double top = *std::max_element (peaks_.begin(), peaks_.end());
        if (++count_ >= slot_) { count_ = 0; at_ = (at_ + 1) % peaks_.size(); peaks_[at_] = 0.0; }
        if (top > above_) busy_ = true; else if (top < below_) busy_ = false;
        const double want = busy_ ? 1.0 : 0.0;
        away_ += (busy_ ? attack_ : release_) * (want - away_);
        if (std::abs (want - away_) < 1.0e-6) away_ = want;
        const double flip = flip_.next(), depth = depth_.next();
        return std::exp (-depth * (flip + away_ * (1.0 - 2.0 * flip)));
    }

private:
    std::array<double, 5> peaks_ {};
    size_t at_ = 0;
    int slot_ = 192, count_ = 0;
    bool busy_ = false;
    double fs_ = 48000.0, above_ = 0.02, below_ = 0.014, attack_ = 1.0, release_ = 1.0, away_ = 0.0;
    Glide depth_, flip_;
};

class CourtesyEcho : public EchoBlock
{
public:
    enum Param { time, feedback, mix, threshold, ducking, release, attack, type, highcut, lowcut, note, scale, level, invert, width };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    struct Channel
    {
        Line line;
        FadeTap tap, late;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
    };
    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_) { c.line.prepare (4.02 * fs); c.tap.prepare (fs); c.late.prepare (fs); c.low.prepare (fs); c.high.prepare (fs); }
        fb_.prepare (fs, 10.0); open_.prepare (fs, 15.0); balance_.prepare (fs); steward_.prepare (fs); thin_.set (fs, 190.0);
    }
    void clear() noexcept override
    {
        thin_.reset();
        for (auto& c : ch_) { c.line.clear(); c.low.clear(); c.high.clear(); }
        steward_.clear();
    }
    void update (bool now) noexcept override
    {
        const double samples = 0.001 * timeMs (time, note) * sampleRate();
        for (int c = 0; c < 2; ++c)
        {
            auto& q = ch_[(size_t) c];
            const double place = std::max (samples * (c == 0 ? 1.0 : share (scale)) - 1.0, (double) Line::kNearest);
            q.tap.to (place, now); q.late.to (place + 0.0143 * sampleRate(), now);
            q.low.set (value (lowcut), ! atMin (lowcut), now);
            q.high.set (value (highcut), ! atMax (highcut), now);
        }
        fb_.to (share (feedback) * (choice (invert) == 1 ? -1.0 : 1.0), now);
        balance_.set (share (mix), value (level), now);
        open_.to (share (width), now);
        steward_.set (value (threshold), value (ducking), value (attack), value (release), choice (type) == 1, now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), gain = steward_.next (l[i], r[i]);
            balance_.next();
            double heard[2] {}, behind = 0.0;
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double w = q.tap.read (q.line);
                behind += 0.5 * q.late.read (q.line);
                q.line.write (x + loopLimit (fb * q.high.process (q.low.process (w))));
                heard[c] = balance_.wet.value() * gain * w;
            }
            const double side = open_.next() * balance_.wet.value() * gain * thin_.high (behind);
            heard[0] += side; heard[1] -= side;
            l[i] = (float) (balance_.dry.value() * l[i] + heard[0]); r[i] = (float) (balance_.dry.value() * r[i] + heard[1]);
        }
    }

    std::array<Channel, 2> ch_;
    Glide fb_, open_;
    dsp::OnePole thin_;
    Balance balance_;
    Steward steward_;
};
} // namespace

void addCourtesyEcho (Registry& r)
{
    EffectInfo i;
    i.id = "delay.courtesy"; i.name = "Courtesy Echo";
    i.reference = "TC Electronic TC 2290";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The detector and its times are ours. Panning, tremolo and sampling of the original are other effects.";
    i.params = {
        timeParam ("time", "Time", 1.0, 4000.0, 600.0), feedbackParam (36.0), mixParam (50.0), decibelParam ("threshold", "Threshold", -60.0, 0.0, -34.0),
        decibelParam ("ducking", "Ducking", 0.0, 40.0, 9.0), { "release", "Release", Unit::milliseconds, 20.0f, 3000.0f, 300.0f, 0.4f, {} },
        { "attack", "Attack", Unit::milliseconds, 1.0f, 300.0f, 15.0f, 0.4f, {} }, choiceParam ("type", "Dynamics", { "Duck", "Gate" }, 0),
        hertzParam ("highcut", "Feedback High Cut", 1000.0, 20000.0, 20000.0, 0.35), hertzParam ("lowcut", "Feedback Low Cut", 20.0, 800.0, 20.0, 0.4),
        noteParam(), scaleParam(), levelParam(), choiceParam ("invert", "Feedback Phase", { "Normal", "Invert" }, 0),
        widthParam(),
    };
    addBlock<CourtesyEcho> (r, i);
}
} // namespace mr::delay
