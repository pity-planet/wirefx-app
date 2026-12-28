// Plain full-band digital delay: a line per channel, and in its loop two cuts and two shelves.
// With Repeat Width the middle of the sound is thrown to the left and the loops change places,
// so that every repeat comes from the other side; the sum of both stays what it was.
#include "Lines.h"

namespace mr::delay
{
namespace
{
class ClearLine : public EchoBlock
{
public:
    enum Param { time, feedback, mix, highcut, bass, treble, note, lowcut, scale, level, width };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    struct Channel
    {
        Line line;
        FadeTap tap;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
        Shelf bass { Shelf::Kind::low, 200.0 }, treble { Shelf::Kind::high, 3000.0 };
        double hear() noexcept { return treble.process (bass.process (high.process (low.process (tap.read (line))))); }
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_)
        {
            c.line.prepare (2.0 * fs); c.tap.prepare (fs);
            c.low.prepare (fs); c.high.prepare (fs); c.bass.prepare (fs); c.treble.prepare (fs);
        }
        fb_.prepare (fs, 10.0); throw_.prepare (fs, 25.0); balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.line.clear(); c.low.clear(); c.high.clear(); c.bass.clear(); c.treble.clear(); }
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), samples = 0.001 * timeMs (time, note) * fs;
        for (int c = 0; c < 2; ++c)
        {
            auto& q = ch_[(size_t) c];
            q.tap.to (std::max (samples * (c == 0 ? 1.0 : share (scale)) - 1.0, (double) Line::kNearest), now);
            q.low.set (value (lowcut), ! atMin (lowcut), now);
            q.high.set (value (highcut), ! atMax (highcut), now);
            q.bass.set (value (bass), now); q.treble.set (value (treble), now);
        }
        // A lifted band comes round louder each time. The loop stays at or below one.
        const double most = 1.0 / shelvesPeak (ch_[0].bass, value (bass), ch_[0].treble, value (treble), fs);
        fb_.to (std::min (share (feedback), most), now);
        balance_.set (share (mix), value (level), now);
        throw_.to (0.92 * share (width), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), far = throw_.next(), cross = std::min (1.0, 4.0 * far), away = 0.5 * far * ((double) l[i] + r[i]);
            balance_.next();
            const double left = ch_[0].hear(), right = ch_[1].hear();
            ch_[0].line.write (l[i] + away + loopLimit (fb * (left + cross * (right - left))));
            ch_[1].line.write (r[i] - away + loopLimit (fb * (right + cross * (left - right))));
            l[i] = (float) (balance_.dry.value() * l[i] + balance_.wet.value() * left);
            r[i] = (float) (balance_.dry.value() * r[i] + balance_.wet.value() * right);
        }
    }

    std::array<Channel, 2> ch_;
    Glide fb_, throw_;
    Balance balance_;
};
} // namespace

void addClearLine (Registry& r)
{
    EffectInfo i;
    i.id = "delay.clear"; i.name = "Clear Line";
    i.note = "Our own design of a common type. No particular unit is modelled. When a shelf is lifted, the feedback stops where the lifted band would start to grow.";
    i.params = {
        timeParam ("time", "Time", 1.0, 2000.0, 540.0), feedbackParam (54.0), mixParam (36.0), highCutParam(),
        decibelParam ("bass", "Bass", -12.0, 12.0, 0.0), decibelParam ("treble", "Treble", -12.0, 12.0, 0.0), noteParam(),
        hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35), scaleParam(), levelParam(),
        widthParam(),
    };
    addBlock<ClearLine> (r, i);
}
} // namespace mr::delay
