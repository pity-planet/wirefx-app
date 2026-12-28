// Cuts the delay into slices and deals them out again: in another order, backwards or
// an octave off. The deal can stay as it is or change from pass to pass.
#include "Stage.h"

#include <cstdint>

namespace mr::delay
{
namespace
{
constexpr int kMostSlices = 16;
constexpr std::array<int, 7> kDivisions { 2, 3, 4, 6, 8, 12, 16 };

class Shards : public EchoBlock
{
public:
    enum Param { time, div, mix, feedback, shuffle, octaves, reverse, drift, slicefb, smooth, interval1, interval2, lowcut, highcut, note, level, width };
    static constexpr double kLongest = 2.0; // seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.002 * timeMs (time, note), std::min (1.0, share (feedback) + share (slicefb))); }

private:
    struct Channel
    {
        Line ring, dull, own; // what is cut up, the same for fast readers, and each slot's own last turn
        Steep edge;
        FadeTap tap;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
    };
    // Five numbers from 0 to 1 per slot. The controls are thresholds for them, so turning a
    // control moves slices in and out of the pattern without dealing it anew.
    struct Card { double move = 1.0, from = 0.0, turn = 1.0, shift = 1.0, which = 0.0; };
    struct Grain { double place = 0.0, speed = 1.0, side = 0.0; bool alive = false; }; // side: -1 left, 1 right

    void setup() override
    {
        const double fs = sampleRate();
        // Two slices per pass, four times as fast and overlapping in full read eight half passes.
        for (auto& c : ch_) { c.ring.prepare (6.2 * kLongest * fs); c.dull.prepare (6.2 * kLongest * fs); c.own.prepare (kLongest * fs + 2.0); c.tap.prepare (fs, 5.0); c.low.prepare (fs); c.high.prepare (fs); }
        for (auto* g : { &fb_, &slice_, &wide_ }) g->prepare (fs, 10.0);
        balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.ring.clear(); c.dull.clear(); c.edge.clear(); c.own.clear(); c.low.clear(); c.high.clear(); }
        noise_ = dsp::Noise (0x3C6EF372u);
        deal();
        grain_[0] = grain_[1] = {};
        pen_ = begin_ = 0; pass_ = last_ = 0; at_ = 0; slot_ = 0; started_ = false; fade_ = 1.0;
    }
    double chance() noexcept { return 0.5 + 0.5 * noise_.next(); }
    void deal() noexcept { for (auto& c : cards_) c = { chance(), chance(), chance(), chance(), chance() }; }

    void update (bool now) noexcept override
    {
        for (auto& c : ch_) { c.low.set (value (lowcut), ! atMin (lowcut), now); c.high.set (value (highcut), ! atMax (highcut), now); }
        const double sum = share (feedback) + share (slicefb), scale = sum > 1.0 ? 1.0 / sum : 1.0;
        // Slices that have nothing to do with each other meet at equal power, which can lift a
        // wave by 3 dB where they do. The more comes back, the more the edges add up to one
        // instead: then the loop cannot grow, whatever is dealt.
        even_ = std::min (1.0, sum * sum);
        fb_.to (scale * share (feedback), now); slice_.to (scale * share (slicefb), now);
        balance_.set (share (mix), value (level), now);
        wide_.to (share (width), now);
        // A slice read faster than it was written must hold nothing that would end above half the rate.
        const double fastest = std::exp2 (std::max ({ 0.0, value (interval1), value (interval2) }) / 12.0);
        for (auto& c : ch_) c.edge.set (sampleRate(), 0.42 * sampleRate() / fastest);
        want_ = (int) std::lround (0.001 * timeMs (time, note) * sampleRate());
    }
    // First sample of slot k in a pass of `length` samples.
    int start (int k, int length) const noexcept { return (int) ((int64_t) length * k / slices_); }

    void pass (bool first) noexcept
    {
        last_ = first ? want_ : pass_;                          // the pass that is being cut up
        pass_ = want_;
        slices_ = kDivisions[(size_t) std::clamp (choice (div), 0, (int) kDivisions.size() - 1)];
        at_ = 0; slot_ = 0; begin_ = pen_;
        if (! first && share (drift) > 0.0 && chance() <= share (drift)) deal();
        for (auto& c : ch_) c.tap.to (pass_ - 1, first);
    }
    void slot() noexcept
    {
        const Card& c = cards_[(size_t) slot_];
        const int length = start (slot_ + 1, pass_) - start (slot_, pass_);
        int source = slot_;
        if (c.move < share (shuffle)) source = (slot_ + 1 + std::min ((int) (c.from * (slices_ - 1)), slices_ - 2)) % slices_;
        const bool back = c.turn < share (reverse), moved = c.shift < share (octaves);
        const double pace = moved ? std::exp2 (value (c.which < 0.5 ? interval1 : interval2) / 12.0) : 1.0;

        // From 2 ms at the edges to a fade as long as the slice.
        const int edge = std::clamp ((int) dsp::lerp (0.002 * sampleRate(), length, share (smooth)), 1, length);
        const double begin = (double) (begin_ - last_) + start (source, last_), whole = start (source + 1, last_) - start (source, last_);
        Grain g;
        g.alive = true; g.speed = back ? -pace : pace;
        g.side = (slot_ % 2 == 0 ? -1.0 : 1.0) * (0.35 + 0.65 * c.from);   // by turns, never twice as far
        g.place = back ? begin + whole - 1.0 : begin;
        if (pace != 1.0) g.place = begin + 0.5 * whole + (back ? 0.5 : -0.5) * pace * length; // around the middle of the slice
        // Nothing can be read before it is written: a fast slice begins further back.
        const double ahead = (g.speed > 1.0 ? (g.speed - 1.0) * (length + edge) : 0.0) + Line::kNearest + 2.0;
        if (pace != 1.0) g.place = std::min (g.place, (double) pen_ - ahead);

        const Grain& old = grain_[0];
        joined_ = old.alive && old.speed == g.speed && std::abs (old.place - g.place) < 0.5; // the old one would simply go on
        grain_[1] = old; grain_[0] = g;
        fade_ = started_ ? 0.0 : 1.0; step_ = 1.0 / edge; started_ = true;
    }
    double read (const Channel& c, const Grain& g) const noexcept
    {
        if (! g.alive) return 0.0;
        const Line& l = std::abs (g.speed) > 1.0 ? c.dull : c.ring;
        const double d = (double) (pen_ - 1) - g.place;         // the line's newest sample is pen_ - 1
        if (d < 0.0 || d >= l.longest()) return 0.0;
        return std::abs (g.speed) == 1.0 ? l.at ((int) std::lround (d)) : l.read (d);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            if (at_ == 0 || at_ >= pass_) pass (! started_);
            if (at_ == start (slot_, pass_)) { slot(); ++slot_; }
            ++at_;

            double in = 1.0, out = 0.0;
            if (fade_ < 1.0)
            {
                fade_ = std::min (1.0, fade_ + step_);
                in = 0.5 - 0.5 * std::cos (kPi * fade_); out = 1.0 - in;
                if (! joined_)
                {
                    const double turn = 0.5 * kPi * in;     // begins and ends without a bend
                    in = dsp::lerp (std::sin (turn), in, even_);
                    out = dsp::lerp (std::cos (turn), out, even_);
                }
                if (fade_ >= 1.0) { in = 1.0; out = 0.0; grain_[1].alive = false; }
            }
            const double fb = fb_.next(), slice = slice_.next();
            balance_.next();
            double heard[2] {};
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                double y = in * read (q, grain_[0]);
                if (out > 0.0) y += out * read (q, grain_[1]);
                y += loopLimit (slice * q.tap.read (q.own));
                q.own.write (y);
                const double w = q.high.process (q.low.process (y));
                const double fresh = x + loopLimit (fb * w);
                q.ring.write (fresh); q.dull.write (q.edge.process (fresh));
                heard[c] = balance_.wet.value() * w;
            }
            const double off = 0.5 * wide_.next() * (in * in * grain_[0].side + out * out * grain_[1].side) * (heard[0] + heard[1]);
            heard[0] -= off; heard[1] += off;
            l[i] = (float) (balance_.dry.value() * l[i] + heard[0]); r[i] = (float) (balance_.dry.value() * r[i] + heard[1]);
            for (auto& g : grain_) g.place += g.speed;
            ++pen_;
        }
    }

    std::array<Channel, 2> ch_;
    std::array<Card, kMostSlices> cards_ {};
    std::array<Grain, 2> grain_ {};  // the one that sounds, and the one that fades out
    Glide fb_, slice_, wide_;
    Balance balance_;
    dsp::Noise noise_;
    int64_t pen_ = 0, begin_ = 0;    // samples written so far, and at the start of the pass
    int want_ = 24000, pass_ = 24000, last_ = 24000, slices_ = 8, at_ = 0, slot_ = 0;
    double fade_ = 1.0, step_ = 1.0, even_ = 0.0;
    bool started_ = false, joined_ = false;
};
} // namespace

void addShards (Registry& r)
{
    EffectInfo i;
    i.id = "delay.shards"; i.name = "Shards";
    i.reference = "Line 6 HX Glitch Delay";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The law of chance of the original is not published. Slice Feedback repeats what a slot has played in the same slot of the next pass; both feedbacks together never exceed 100 %.";
    i.params = {
        timeParam ("time", "Time", 50.0, 2000.0, 500.0), choiceParam ("div", "Divisions", { "2", "3", "4", "6", "8", "12", "16" }, 4), mixParam (38.0), feedbackParam (40.0),
        percentParam ("shuffle", "Shuffle", 50.0), percentParam ("octaves", "Octaves", 20.0), percentParam ("reverse", "Reverse", 25.0), percentParam ("drift", "Seq Drift", 30.0),
        percentParam ("slicefb", "Slice Feedback", 0.0), percentParam ("smooth", "Smoothing", 15.0), { "interval1", "Interval 1", Unit::semitones, -24.0f, 24.0f, 12.0f, 1.0f, {} },
        { "interval2", "Interval 2", Unit::semitones, -24.0f, 24.0f, -12.0f, 1.0f, {} }, hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35), highCutParam(), noteParam(), levelParam(),
        widthParam(),
    };
    addBlock<Shards> (r, i);
}
} // namespace mr::delay
