// Two delays that feed themselves and each other, each through its own converter.
#include "Grit.h"
#include "TapWork.h"

namespace mr::delay
{
namespace
{
class Lattice : public EchoBlock
{
public:
    enum Param { time, timeb, feedback, feedbackb, cross, mix, pana, panb, modrate, moddepth, shape, phase, bits, rate, lowcut, highcut, headroom, noteTime, noteTimeb, level };
    static constexpr double kDepth = 0.004;         // seconds at Mod Depth 100
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        return loopTail (0.001 * std::max (timeMs (time, noteTime), timeMs (timeb, noteTimeb)), std::min (1.0, strongest()));
    }

private:
    struct Channel
    {
        Line line;
        FadeTap tap;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
        GritStage grit;
        Glide sway;                                 // share of the sweep that fits in front of the tap
    };
    // Largest gain of the matrix [a x; x b] for any mixture of the two lines.
    double strongest() const noexcept
    {
        const double a = share (feedback), b = share (feedbackb);
        return 0.5 * (a + b) + std::hypot (0.5 * (a - b), share (cross));
    }

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_) { c.line.prepare ((2.0 + kDepth) * fs); c.tap.prepare (fs); c.low.prepare (fs); c.high.prepare (fs); c.grit.prepare (fs); c.sway.prepare (fs, 15.0); }
        for (auto& s : seat_) s.prepare (fs);
        for (auto* g : { &a_, &b_, &x_, &corners_ }) g->prepare (fs, 10.0);
        balance_.prepare (fs); sweep_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.line.clear(); c.low.clear(); c.high.clear(); c.grit.clear(); }
        sweep_.clear();
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), least = Line::kNearest, depth = share (moddepth) * kDepth * fs;
        const double ms[2] { timeMs (time, noteTime), timeMs (timeb, noteTimeb) };
        for (int k = 0; k < 2; ++k)
        {
            auto& c = ch_[(size_t) k];
            c.grit.set (value (headroom), value (bits), value (rate), ! atMax (rate), now);
            const double place = std::max (0.001 * ms[k] * fs - 1.0 - c.grit.lag(), least);
            c.tap.to (place, now);
            if (now || depth > 0.0) c.sway.to (depth > 0.0 ? std::min (1.0, 0.95 * (place - least) / depth) : 0.0, now);        // without depth nothing hangs on it: it stays, while the sweep dies away
            c.low.set (value (lowcut), ! atMin (lowcut), now); c.high.set (value (highcut), ! atMax (highcut), now);
            // Constant power, and 0 dB at the sides, where a line has a speaker to itself.
            seat_[(size_t) k].set (std::sqrt (0.5), share (k == 0 ? pana : panb), now);
        }
        const double scale = 1.0 / std::max (1.0, strongest());
        a_.to (scale * share (feedback), now); b_.to (scale * share (feedbackb), now); x_.to (scale * share (cross), now);
        corners_.to (choice (shape) == 1 ? 1.0 : 0.0, now);
        balance_.set (share (mix), value (level), now); sweep_.set (value (modrate), depth, now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double turn = value (phase) / 360.0;
        for (int i = 0; i < n; ++i)
        {
            const double a = a_.next(), b = b_.next(), x = x_.next(), k = corners_.next();
            balance_.next(); sweep_.next();
            const auto swing = [&] (double at) noexcept { return (k < 1.0 ? (1.0 - k) * sweep_.sine (at) : 0.0) + (k > 0.0 ? k * sweep_.triangle (at) : 0.0); };
            const double wa = ch_[0].tap.read (ch_[0].line, swing (0.0) * ch_[0].sway.next()), wb = ch_[1].tap.read (ch_[1].line, swing (turn) * ch_[1].sway.next());
            const double in[2] { l[i] + a * wa + x * wb, r[i] + x * wa + b * wb };
            const double live[2] { l[i], r[i] };
            for (size_t c = 0; c < 2; ++c)
            {
                auto& q = ch_[c];
                q.line.write (q.grit.process (q.high.process (q.low.process (in[c])), live[c]));
            }
            double outL = 0.0, outR = 0.0;
            seat_[0].next(); seat_[1].next();
            seat_[0].add (wa, wa, outL, outR); seat_[1].add (wb, wb, outL, outR);
            l[i] = (float) (balance_.dry.value() * l[i] + balance_.wet.value() * outL);
            r[i] = (float) (balance_.dry.value() * r[i] + balance_.wet.value() * outR);
        }
    }

    std::array<Channel, 2> ch_;
    std::array<Seat, 2> seat_;
    Glide a_, b_, x_, corners_;
    Balance balance_;
    Sweep sweep_;
};
} // namespace

void addLattice (Registry& r)
{
    EffectInfo i;
    i.id = "delay.lattice"; i.name = "Lattice";
    i.reference = "Line 6 HX Crisscross";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "When feedbacks and crossfeed together would grow, all three are scaled down in proportion. The left input feeds line A, the right one line B.";
    i.params = {
        timeParam ("time", "Time A", 10.0, 2000.0, 280.0), timeParam ("timeb", "Time B", 10.0, 2000.0, 465.0), percentParam ("feedback", "Feedback A", 30.0), percentParam ("feedbackb", "Feedback B", 30.0),
        percentParam ("cross", "Crossfeed", 30.0), mixParam (40.0), percentParam ("pana", "Pan A", -100.0, -100.0, 100.0), percentParam ("panb", "Pan B", 100.0, -100.0, 100.0),
        hertzParam ("modrate", "Mod Rate", 0.05, 10.0, 0.6, 0.35, true), modDepthParam (10.0), choiceParam ("shape", "Shape", { "Sine", "Triangle" }, 0),
        { "phase", "Phase", Unit::degrees, 0.0f, 180.0f, 90.0f }, { "bits", "Bit Depth", Unit::none, 4.0f, 24.0f, 24.0f }, hertzParam ("rate", "Sample Rate", 4000.0, 48000.0, 48000.0, 0.5),
        hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35), highCutParam(), decibelParam ("headroom", "Headroom", -18.0, 18.0, 0.0),
        noteParam ("note_time", "Time A Note"), noteParam ("note_timeb", "Time B Note"), levelParam(),
    };
    addBlock<Lattice> (r, i);
}
} // namespace mr::delay
