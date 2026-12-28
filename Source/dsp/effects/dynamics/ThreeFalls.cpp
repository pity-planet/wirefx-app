// A small stereo compressor for the studio whose gain is analogue and whose mind is a program.
//
// A processor reads the level, works out a gain and hands it to the cell, some thousand times a second. That makes it itself:
//
//   Normal       one cell and a sharp knee, and a program that counts. After a note has crossed the threshold it goes through untouched for most of the
//                Attack, then the gain drops in one swing: the pick stands in front of the note. On the way back it waits, opens the deep part of the
//                grip in a stride and gives the last 3 dB back at the pace of Release. At the quick end of Release it does not wait, the gain
//                follows the wave of a low string, and it bites
//   Super Nice   three stereo compressors, one behind the other, as the maker says. They do not share evenly: the first is slow, hears the effective
//                value and does more than half of the work; the second hears both, the last is quick and hears peaks, and each of them does a fifth.
//                And they let go one after the other, the last first. While it still holds, the second waits, and the first waits for both; then it
//                goes in one swing. A single peak is forgotten soon, a loud passage stays held between its notes. The knee is long, so
//                Threshold has to go lower for the same reduction, as a reviewer found
//
// Both sides always share one gain. The path itself adds nothing but the end of its supply.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class ThreeFalls final : public DynBlock
{
public:
    enum Param { threshold, ratio, attack, release, gain, nice };
    explicit ThreeFalls (const EffectInfo& info) : DynBlock (info) {}
    void prepare (double fs, int) override
    {
        fs_ = fs; turn_ = std::max (1, (int) std::lround (fs / kReads)); second_ = turn_ / fs;
        gain_.prepare (fs, 12.0); threshold_.prepare (fs / turn_, 12.0); slope_.prepare (fs / turn_, 12.0); layers_.prepare (fs / turn_, 25.0);
        for (auto& c : couple_) c.set (fs, 2.0);
        for (auto& m : recent_) m.prepare (kKept);
        updateAll(); reset();
    }
    void reset() noexcept override
    {
        for (auto* g : { &gain_, &threshold_, &slope_, &layers_ }) g->snap();
        for (auto& c : couple_) c.reset();
        for (auto& f : falls_) f = Fall {}; for (auto& m : recent_) m.reset(); since_ = calm_ = quiet_ = 0.0;
        wait_ = turn_; show (0.0);
    }
    void process (Block& b) noexcept override
    {
        double most = 0.0;
        for (int i = 0; i < b.numSamples; ++i)
        {
            double l = couple_[0].high (b.left[i]), r = couple_[1].high (b.right[i]);
            const double side = b.sidechain != nullptr ? b.sidechain[i] : 0.0; double before = 1.0;
            for (auto& f : falls_)
            {
                // What goes in is heard, what the program said last time is on its way to the cell.
                const double a = b.sidechain != nullptr ? std::abs (side) * before : std::max (std::abs (l), std::abs (r)), p = b.sidechain != nullptr ? a * a : 0.5 * (l * l + r * r);
                f.peak = std::max (f.peak, a); f.power += p;
                f.now += f.pace; l *= f.now; r *= f.now; before *= f.now;
            }
            if (--wait_ <= 0) { wait_ = turn_; most = std::max (most, think()); }
            const double g = gain_.next(); l *= g; r *= g;
            b.left[i] = toFloat (ends (l)); b.right[i] = toFloat (ends (r));
        }
        if (most > 0.0 || b.numSamples >= turn_) show (most);
    }
protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case threshold: threshold_.set (value (threshold) - 12.0); break;                  // dBu against full scale
            case ratio:     slope_.set (-std::log (value (ratio))); break;                    // what is kept of a decibel, as a logarithm
            case gain:      gain_.set (dsp::dbToGain (value (gain))); break;
            case nice:      layers_.set (isOn (nice) ? 1.0 : 0.0); break;
            default: break;
        }
        // In Super Nice the first is twice as slow on its way up as the dial says and three times as quick on its way back, once it may go.
        constexpr double slower[3] { 2.0, 1.0, 0.4 }, later[3] { 0.3, 1.0, 0.9 };
        const double second = 1000.0 * second_;
        for (int k = 0; k < 3; ++k) { up_[k] = second / (slower[k] * value (attack)); back_[k] = second / (later[k] * value (release)); }
        attack_ = 0.001 * value (attack); release_ = 0.001 * value (release);
        blur_ = 1.0 - std::exp (-second_ / 0.030);
    }
private:
    static constexpr double kReads = 12000.0;
    static constexpr int kKept = 32;
    struct Fall { double peak = 0.0, power = 0.0, mean = 0.0, down = 0.0, now = 1.0, pace = 0.0; };
    static double ends (double x) noexcept { const double a = std::abs (x); return a < 2.8 ? x : std::copysign (2.8 + 0.36 * std::tanh ((a - 2.8) / 0.36), x); }     // +22 dBu
    // One turn of the program: three times the same question, with other ears, another share and another right to let go.
    double think() noexcept
    {
        const double t = threshold_.next(), keep = slope_.next(), n = layers_.next(); double all = 0.0, open = 1.0;
        constexpr double above[3] { 3.0, 5.0, 5.0 }, work[3] { 0.62, 0.18, 0.2 };
        for (int k = 2; k >= 0; --k)
        {
            Fall& f = falls_[k]; f.mean += blur_ * (f.power / turn_ - f.mean);
            const double top = recent_[k].process (f.peak), effective = std::sqrt (2.0 * f.mean), ear = k == 2 ? top : (k == 0 ? effective : 0.5 * (effective + top));
            const double part = 1.0 - std::exp (keep * (k == 2 ? 1.0 + n * (work[2] - 1.0) : n * work[k]));
            const double over = part > 0.0 && ear > 1.0e-6 ? toDb (ear) - (t + n * above[k]) : 0.0, want = over > 0.0 ? part * over : 0.0, way = want - f.down;
            // One cell alone goes by the count below. Three of them move evenly, but each waits for the one behind it.
            const double single = k == 2 ? 1.0 - n : 0.0;
            const double up = single * (k == 2 ? counted (way) : 0.0) + (1.0 - single) * up_[k], back = single * (k == 2 ? given (way) : 0.0) + (1.0 - single) * back_[k] * open;
            const double step = way > 0.0 ? up : back;
            f.down += way * step / (1.0 + step); if (f.down < 1.0e-7) f.down = 0.0;
            const double rest = f.down * f.down; open *= 1.0 / (1.0 + 6.0 * rest * rest);
            f.pace = (fromDb (-f.down) - f.now) / turn_; f.peak = 0.0; f.power = 0.0; all += f.down;
        }
        return all;
    }
    // Attack as a program counts it: the note goes through for most of the time, then the gain drops within the rest of it. What is under 1 dB is just followed.
    double counted (double way) noexcept
    {
        if (way > 1.0) { calm_ = 0.0; since_ += second_; }
        else if ((calm_ += second_) > 0.030) since_ = 0.0;
        const double x = std::clamp ((since_ / attack_ - 0.7) / 0.3, 0.0, 1.0);          // it takes hold with a swing, so the drop makes no tick of its own
        return second_ / attack_ * (x > 0.0 ? 1.0 + 11.0 * x * x : (way > 1.0 ? 0.0 : 1.0));
    }
    // And Release: first it waits, less than half of the time and not at all at the quick end, then it goes back in stairs, sixteen and four times
    // as fast while more than 6 and 3 dB are left. Half a dB is never waited for.
    double given (double way) noexcept
    {
        const bool less = way < -0.5; quiet_ = less ? quiet_ + second_ : 0.0;
        return less && quiet_ < 0.5 * (release_ - 0.060) ? 0.0 : second_ / release_ * (way < -6.0 ? 16.0 : (way < -3.0 ? 4.0 : 1.0));
    }
    Glide gain_, threshold_, slope_, layers_;
    dsp::OnePole couple_[2];
    Fall falls_[3];
    double fs_ = 48000.0, second_ = 1.0 / 12000.0, up_[3] {}, back_[3] {}, blur_ = 0.1, attack_ = 0.012, release_ = 0.26, since_ = 0.0, calm_ = 0.0, quiet_ = 0.0;
    SlidingMax recent_[3];
    int turn_ = 4, wait_ = 4;
};
} // namespace

void addThreeFalls (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.three-falls"; i.name = "Three Falls"; i.reference = "FMR Audio RNC 1773 Really Nice Compressor"; i.method = Method::behavioural;
    i.note = "A stereo compressor with one gain for both sides: an analogue cell and a program that steers it. Super Nice puts three compressors behind one another, as the maker describes it, for a long knee and a later way back. Threshold of -40 to +20 dBu, ratios up to 25:1 and 15 dB of gain both ways are published. "
             "The program is ours. In Normal it counts: the pick goes through for most of the Attack, then the gain drops in one swing; Release waits, opens the deep part in a stride and gives the last 3 dB back slowly, and at its quick end a low string growls, as players of basses report. "
             "In Super Nice the slow first one does more than half of the work, and they let go one after the other, the last one first: a loud chord keeps its own way of dying, and the gain comes back when it is over. The times, 0.2 to 200 ms and 50 ms to 5 s, are estimates. The insert for the side chain is the block's own side input.";
    i.params = { linear ("threshold", "Threshold", Unit::decibel, -40.0f, 20.0f, -16.0f), logParam ("ratio", "Ratio", Unit::ratio, 1.0f, 25.0f, 4.0f, 4.0f), logParam ("attack", "Attack", Unit::milliseconds, 0.2f, 200.0f, 10.0f, 6.0f),
                 logParam ("release", "Release", Unit::milliseconds, 50.0f, 5000.0f, 220.0f, 500.0f), linear ("gain", "Gain", Unit::decibel, -15.0f, 15.0f, 5.5f), toggle ("nice", "Super Nice", true) };
    addBlock<ThreeFalls> (r, i);
}
} // namespace mr::dynamics
