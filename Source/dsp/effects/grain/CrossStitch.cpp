// Cross Stitch: two threads, left and right or present and past. Each is a single playing
// point that may fall behind its input; when it has to move, it looks for the place where the
// wave fits best and is spliced there. How far each thread falls behind, or what else happens
// to it, is decided by the loudness of the other one.
#include "Parts.h"

namespace mr::grain
{
namespace
{
class CrossStitch : public EchoBlock
{
public:
    enum Param { left, right, control, grain, mix, mode, source, past, who, outputs, hold, level, note, pastnote };
    enum Mode { stretch, weave, repeat, tape, pitch, glide, gate, ring };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (hold) ? kLongestTail : 4.0 + 0.001 * timeMs (past, pastnote); }

private:
    struct Thread
    {
        double at = 0.0, old = 0.0, fade = 1.0;   // playing point, and the one it was spliced away from
        double want = 0.0;                        // where it should be
        double loop = 0.0, push = 0.0, open = 1.0; bool pushed = false, asleep = false;
    };

    void setup() override
    {
        const double fs = sampleRate();
        cloth_.prepare (fs, 16.0); mixer_.prepare (fs); ctrl_.prepare (fs, 20.0); goesBack_.prepare (fs, 12.0);
        for (auto& m : meter_) { m.prepare (fs); m.set (2.0, 90.0); }
        fadeStep_ = 1.0 / (0.006 * fs); stride_ = std::max (1, (int) std::lround (fs / 8000.0)); soft_ = 1.0 - std::exp (-1.0 / (0.003 * fs));
        reach_ = 76.0 * stride_ + 8.0;
    }
    void clear() noexcept override
    {
        cloth_.reset(); for (auto& m : meter_) m.reset();
        thread_ = {}; turn_ = 0; left_ = 0.0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        mode_ = choice (mode); ctrl_.to (share (control), now);
        floor_ = { dsp::dbToGain (value (left)), dsp::dbToGain (value (right)) };
        grain_ = std::max (0.012 * fs, 0.001 * timeMs (grain, note) * fs);
        past_ = std::max (cloth_.margin(), 0.001 * timeMs (past, pastnote) * fs);
        goesBack_.to (choice (source) == 1 ? 1.0 : 0.0, now); apart_ = choice (outputs) == 0; frozen_ = on (hold); if (now) { pastAt_ = past_; pastMix_ = 1.0; }
        mixer_.set (share (mix), value (level), mode_ == ring ? 1.3 : (mode_ == weave ? 1.15 : 0.7), now);
    }

    double sound (int c, double place) const noexcept { const Pair p = cloth_.read (place); return c == 0 ? p.l : p.r; }
    double raw (int c, double place) const noexcept   { const Pair p = cloth_.exact ((int64_t) place); return c == 0 ? p.l : p.r; }
    // Splices the thread to the spot near `target` whose wave goes on like the one it leaves.
    void splice (int c, double target) noexcept
    {
        Thread& t = thread_[(size_t) c];
        if (t.fade < 1.0) return;
        constexpr int points = 40, side = 32;
        std::array<double, points> ref;
        for (int k = 0; k < points; ++k) ref[(size_t) k] = raw (c, t.at + k * stride_);
        double best = -1.0e30, found = target;
        for (int j = -side; j <= side; ++j)
        {
            double cross = 0.0, power = 1.0e-9;
            for (int k = 0; k < points; ++k) { const double v = raw (c, target + (j + k) * stride_); cross += v * ref[(size_t) k]; power += v * v; }
            if (const double fit = cross / std::sqrt (power); fit > best) { best = fit; found = target + j * stride_; }
        }
        t.old = t.at; t.at = found; t.fade = 0.0;
    }
    // One sample of a thread: the wanted place moves by `travel`, the sound runs at `rate`.
    double pull (int c, double travel, double rate, double newest) noexcept
    {
        Thread& t = thread_[(size_t) c];
        t.want = std::min (t.want + travel, newest);
        if (t.want < newest - 8.0 * sampleRate()) t.want = newest;
        t.at += rate; t.old += rate;
        if (std::abs (t.at - t.want) > std::max (0.02 * sampleRate(), 0.35 * grain_) || t.at > newest + reach_ - 8.0) splice (c, t.want);
        double s = sound (c, t.at);
        if (t.fade < 1.0) { const double f = rise (t.fade); s = f * s + (1.0 - f) * sound (c, t.old); t.fade = std::min (1.0, t.fade + fadeStep_); }
        return s;
    }

    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        const int side = choice (who);
        for (int i = 0; i < n; ++i)
        {
            const double ctrl = ctrl_.next();
            Pair in { l[i], r[i] };
            // The second thread is the first one some time ago. Another time comes up beside the last one, and so does the other source.
            if (pastMix_ < 1.0) pastMix_ = std::min (1.0, pastMix_ + 0.3 * fadeStep_); else if (past_ != pastAt_) { pastWas_ = pastAt_; pastAt_ = past_; pastMix_ = 0.0; }
            const double turned = goesBack_.next();
            if (turned > 0.0)
            {
                const double now = in.mid(); double then = cloth_.read (cloth_.now() - pastAt_).l; if (pastMix_ < 1.0) then = dsp::lerp (cloth_.read (cloth_.now() - pastWas_).l, then, pastMix_);
                in = turned >= 1.0 ? Pair { now, then } : Pair { dsp::lerp (in.l, now, turned), dsp::lerp (in.r, then, turned) };
            }
            cloth_.record (in, ! frozen_);
            const double level[2] { meter_[0].process (std::abs (in.l)), meter_[1].process (std::abs (in.r)) };
            const double newest = cloth_.now() - reach_ - 2.0 * fs * 0.006;

            if ((left_ -= 1.0) <= 0.0) { left_ += grain_; if (left_ < 1.0) left_ = grain_; turn_ ^= 1; }
            double out[2];
            for (int c = 0; c < 2; ++c)
            {
                Thread& t = thread_[(size_t) c];
                const int other = 1 - c;
                const bool may = side == 0 || side == c + 1;
                // 0..1 over the 18 dB above the other thread's threshold.
                const double over = level[other] / floor_[(size_t) other], push = may && over > 1.0 ? std::min (1.0, std::log (over) / 2.07) : 0.0;
                t.push += soft_ * (push - t.push);
                const bool pushed = push > 0.0;
                double travel = 1.0, rate = 1.0, open = 1.0, s = 0.0;
                switch (mode_)
                {
                    case stretch: travel = 1.0 / (1.0 + 7.0 * ctrl * t.push); if (! pushed && t.push < 0.01) t.want = newest; s = pull (c, travel, rate, newest); break;
                    case weave:
                    {
                        // While the other thread sounds this one waits, and nothing it has to say is lost.
                        const bool mine = turn_ == c || ! may;
                        open = mine ? 1.0 : 0.0;
                        t.asleep = ! mine && t.open < 1.0e-3;
                        s = t.asleep ? 0.0 : pull (c, 1.0, 1.0, newest);
                        if (t.asleep)
                        {
                            t.want = std::min (t.want + 1.0 - ctrl, newest);
                            if (t.want < newest - 3.0 * fs) t.want = newest;
                            t.at = t.want; t.fade = 1.0;
                        }
                        break;
                    }
                    case repeat:
                    {
                        if (pushed && ! t.pushed) { t.loop = newest - grain_; splice (c, t.loop); }
                        if (pushed)
                        {
                            const double size = grain_ * (1.25 - ctrl);
                            t.want = t.at;
                            if (t.at >= t.loop + size) splice (c, t.loop);
                        }
                        else t.want = newest;
                        s = pull (c, 1.0, 1.0, newest);
                        break;
                    }
                    case tape:  rate = 1.0 - std::min (1.0, 2.0 * ctrl * t.push); if (rate < 0.999) t.want = t.at; else t.want = newest; s = pull (c, rate, rate, newest); open = std::min (1.0, 10.0 * rate); break;
                    case pitch: rate = semitones (std::round (24.0 * ctrl - 12.0) * (pushed ? 1.0 : 0.0)); t.want = newest; s = pull (c, 1.0, rate, newest); break;
                    case glide: rate = semitones ((24.0 * ctrl - 12.0) * t.push); t.want = newest; s = pull (c, 1.0, rate, newest); break;
                    case gate:  open = may ? dsp::lerp (1.0, std::min (1.0, 4.0 * t.push), std::min (1.0, 2.0 * ctrl)) : 1.0; t.want = newest; s = pull (c, 1.0, 1.0, newest); break;
                    default:
                    {
                        t.want = newest; s = pull (c, 1.0, 1.0, newest);
                        const double carrier = raw (other, newest) / (level[other] + 0.02);
                        s = dsp::lerp (s, 1.8 * s * carrier, std::min (1.0, 2.0 * ctrl * t.push));
                        break;
                    }
                }
                t.pushed = pushed;
                t.open += soft_ * (open - t.open);
                out[c] = s * t.open;
            }
            const Pair wet = apart_ ? Pair { 1.15 * out[0] + 0.25 * out[1], 1.15 * out[1] + 0.25 * out[0] } : Pair { out[0] + out[1], out[0] + out[1] };
            mixer_.mix (l[i], r[i], wet);
        }
    }

    Memory<float> cloth_;                    // left: first thread, right: second thread
    std::array<dsp::Envelope, 2> meter_;
    std::array<Thread, 2> thread_ {};
    std::array<double, 2> floor_ { 0.01, 0.01 };
    Mixer mixer_;
    Glide ctrl_, goesBack_;
    double fadeStep_ = 0.01, soft_ = 0.01, reach_ = 100.0, grain_ = 6000.0, past_ = 24000.0, left_ = 0.0, pastAt_ = 24000.0, pastWas_ = 24000.0, pastMix_ = 1.0;
    int mode_ = 0, stride_ = 6, turn_ = 0;
    bool apart_ = true, frozen_ = false;
};
} // namespace

void addCrossStitch (Registry& r)
{
    EffectInfo i;
    i.id = "grain.crossstitch"; i.name = "Cross Stitch";
    i.reference = "Drolo Stretch Weaver";
    i.note = "Two threads, left and right or present and past, in which the loudness of one stretches, interrupts, repeats, bends or gates the other. "
             "Our own design after the published modes and controls. Splices are laid where the waves fit; how the original weaves is not public.";
    i.params = {
        decibelParam ("left", "First Threshold", -60.0, 0.0, -38.0), decibelParam ("right", "Second Threshold", -60.0, 0.0, -38.0), percentParam ("control", "Control", 60.0),
        timeParam ("grain", "Slice", 20.0, 1000.0, 125.0), mixParam (75.0),
        choiceParam ("mode", "Mode", { "Stretch", "Weave", "Repeat", "Tape", "Pitch", "Glide", "Gate", "Ring" }, 1),
        choiceParam ("source", "Threads", { "Left and Right", "Present and Past" }, 1), timeParam ("past", "Past", 50.0, 4000.0, 750.0),
        choiceParam ("who", "Who Yields", { "Both", "First", "Second" }, 0), choiceParam ("outputs", "Outputs", { "Separate", "Mixed" }, 0),
        switchParam ("hold", "Hold", false), levelParam(), noteParam(), noteParam ("pastnote", "Past Note"),
    };
    addGrain<CrossStitch> (r, i);
}
} // namespace mr::grain
