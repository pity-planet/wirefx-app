// Eight notches an octave apart that climb or sink for ever. A notch that leaves at
// one end has long faded out there and comes back, still silent, at the other.
#include "Movement.h"

namespace mr::modulation
{
namespace
{
using namespace movement;

constexpr int kBands = 8;
constexpr double kLowest = 40.0; // Hz; the eight octaves end at 10.24 kHz

// Where the notches stand on one side at one moment.
struct Ladder
{
    std::array<Tuned::Tuning, kBands> tuning;   // by filter, not by height
    std::array<double, kBands> depth {};

    // `height` is the way travelled in octaves, 0 to 8.
    void set (double height, double fs, double q) noexcept
    {
        const int whole = std::min ((int) height, kBands - 1);
        const double part = height - whole;
        double t = std::tan (kPi * kLowest * std::exp2 (part) / fs);
        for (int k = 0; k < kBands; ++k)
        {
            const size_t filter = (size_t) ((k - whole + kBands) % kBands);
            tuning[filter] = Tuned::Tuning (t, q);
            depth[filter] = 0.5 - 0.5 * std::cos (2.0 * kPi * (part + k) / kBands);
            t = 2.0 * t / (1.0 - t * t); // the tangent one octave up
        }
    }
};

struct Chain
{
    void reset() noexcept { for (auto& f : filter) f.reset(); }
    // The phase-turning half of the effect, 2 * notches - 1: added to the direct sound
    // it leaves the notches, alone it is loud everywhere, as in any phaser. The loop
    // around it is solved, and the direct sound is taken behind its input mixer.
    double run (const Ladder& a, double x, double feedback, double dry, double wet) noexcept
    {
        double slope = 1.0, offset = 0.0;
        for (size_t k = 0; k < kBands; ++k)
        {
            const double m = 1.0 - a.depth[k] * filter[k].slope (a.tuning[k]);
            offset = m * offset - a.depth[k] * filter[k].offset (a.tuning[k]);
            slope *= m;
        }
        const double e = (x + 2.0 * feedback * offset) / (1.0 - feedback * (2.0 * slope - 1.0));
        double y = e;
        for (size_t k = 0; k < kBands; ++k) y -= a.depth[k] * filter[k].band (a.tuning[k], y);
        return dry * e + wet * (2.0 * y - e);
    }
    std::array<Tuned, kBands> filter;
};

class EndlessPhaser : public ModEffect
{
public:
    enum Param { speed, feedback, direction, mix, width, level, notes };
    explicit EndlessPhaser (const EffectInfo& i) : ModEffect (i, 1) {}

private:
    void build() override { travel_.prepare (fs()); way_.prepare (fs()); }
    void clear() noexcept override { travel_.reset(); way_.snap (picked (direction)); for (auto& c : chain_) c.reset(); }
    void unlink() noexcept override { chain_[1] = chain_[0]; }
    bool mayLink() const noexcept override { return picked (direction) != 2 && way_.now() != 2; }
    void dials() noexcept override
    {
        travel_.setHz (sweepHz (notes, value (speed), 0.01, 3.0) / kBands); // an octave per period
        const double loop = 0.9 * value (feedback) / 100.0;
        to (loop_, loop); to (q_, 6.0 * std::pow (0.8 / 6.0, value (width) / 100.0));
        const EvenBlend b (value (mix));
        const double trim = 1.2 * std::sqrt (1.0 - loop * loop);
        to (dry_, trim * b.dry); to (wet_, trim * b.wet); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (travel_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        const double p = travel_.at(), up = kBands * p, down = kBands * (1.0 - p);
        // The notches cannot be in two places at once: they go, turn, and come back.
        if (way_.step (picked (direction))) for (auto& c : chain_) c.reset();
        const double there = way_.gain(), q = q_.next(), loop = loop_.next();
        const bool falls = way_.now() == 1, both = way_.now() == 2;
        ladder_[0].set (falls ? down : up, fs(), q);
        if (both) ladder_[1].set (down, fs(), q);
        travel_.advance();
        const double level = level_.next(), dry = level * dry_.next(), wet = level * wet_.next();
        l += there * (chain_[0].run (ladder_[0], l, loop, dry, wet) - l);
        r = linked() ? l : r + there * (chain_[1].run (ladder_[both ? 1 : 0], r, loop, dry, wet) - r);
    }

    Phase travel_;
    std::array<Ladder, 2> ladder_;
    std::array<Chain, 2> chain_;
    parts::Changeover way_;
    Ramp dry_, wet_, level_, loop_, q_;
};
} // namespace

void addEndlessPhaser (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.endless-phaser";
    i.name = "Endless Phaser";
    i.method = Method::behavioural;
    i.note = "Follows the published behaviour: notches that rise, sink, or do both on either side without ever turning back. "
             "Eight notches between 40 Hz and 10 kHz, their fade with a raised cosine over the octaves, one octave per period and the loop around them are our choice. Width, Level and Note are additions.";
    i.params = {
        hertz ("speed", "Speed", 0.01f, 3.0f, 0.15f, 0.238f, true),
        percent ("feedback", "Feedback", 40.0f),
        choice ("direction", "Direction", { "Up", "Down", "Stereo" }, 0),
        percent ("mix", "Mix", 50.0f),
        percent ("width", "Width", 60.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        note(),
    };
    addBlock<EndlessPhaser> (r, i);
}
} // namespace mr::modulation
