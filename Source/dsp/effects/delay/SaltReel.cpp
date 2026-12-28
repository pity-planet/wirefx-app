// Echo on two memory chips that keep one bit at a time.
//
// The kind of chip in this pedal has no samples. It asks the sound over and over whether it is above or below a guess, keeps the answer,
// a single bit, in a ring of 44 thousand of them, and moves the guess up or down; how far depends on how often the same answer has
// come in a row. What comes out of the ring moves a second guess in the same way, and that is the echo. The clock decides how long a bit
// is on its way. A slow clock means a long echo and few questions: the guess lags behind loud high notes, which is the soft distortion
// of long delays, and the grain between the steps comes down to where it is heard. All of this happens here bit by bit, for both chips.
//
// The clock is what the reel switch of the pedal moves: an oscillator that never has the same speed twice, because playing pushes it.
#include "EchoBlock.h"

#include <cstring>

namespace mr::delay
{
namespace
{
constexpr int kBits = 45056;
constexpr double kUsual = 0.0005 * 350.0 / kBits;             // seconds of a bit at 12 o'clock
constexpr double kReach = 1.35;                               // volts the chip takes to each side, on its own 5 V

// Low-pass of the second order whose corner stays where it is while its own rate moves with the clock.
struct Smooth
{
    double a = 0.0, b = 0.0;
    void reset() noexcept { a = b = 0.0; }
    double run (double x, double g) noexcept { b += g * a; a += g * (x - b - 1.35 * a); return b; }
};

class BitChip
{
public:
    void prepare() { ring_.assign (kBits, 0); }
    void reset() noexcept { for (size_t i = 0; i < ring_.size(); ++i) ring_[i] = (unsigned char) (i & 1); at_ = 0; run_ = told_ = 0; before_ = 0.0; phase_ = 0.0; in_ = {}; out_ = {}; near_.reset(); far_.reset(); }
    // One sample of the host. rate: bits per sample; step: seconds of one bit; push: seconds the guess is driven for each of them.
    double process (double x, double rate, double step, double push) noexcept
    {
        const double g = 2.0 * kPi * 5200.0 * step, leak = std::min (0.5, 420.0 * step), slow = std::min (0.5, 750.0 * step), from = before_, gain = (x - from) / rate; before_ = x;
        double at = from + gain * (1.0 - phase_); phase_ += rate; const int n = (int) phase_; phase_ -= n;
        double y = far_.b;
        for (int i = 0; i < n; ++i)
        {
            const double want = near_.run (std::clamp (at, -kReach, kReach), g); at += gain;
            const unsigned bit = want > in_.guess ? 1u : 0u;
            const unsigned was = ring_[(size_t) at_]; ring_[(size_t) at_] = (unsigned char) bit; if (++at_ == kBits) at_ = 0;
            in_.move (bit, run_, push, leak, slow); out_.move (was, told_, push, leak, slow);
            y = far_.run (out_.guess, g);
        }
        return y;
    }
private:
    // The guess and how fast it may go: four equal bits in a row open it, anything else lets it fall back.
    struct Follower
    {
        double guess = 0.0, slope = kLeast;
        static constexpr double kLeast = 90.0, kMost = 2.6e4;  // volts a second
        void move (unsigned bit, unsigned& past, double push, double leak, double slow) noexcept
        {
            past = ((past << 1) | bit) & 15u;
            slope += slow * ((past == 0u || past == 15u ? kMost : kLeast) - slope);
            guess += (bit != 0u ? slope : -slope) * push - leak * guess;
        }
    };
    std::vector<unsigned char> ring_;
    int at_ = 0;
    unsigned run_ = 0, told_ = 0;
    double before_ = 0.0, phase_ = 0.0;
    Follower in_, out_;
    Smooth near_, far_;
};

class SaltReel : public EchoBlock
{
public:
    enum Param { rate, tone, repeats, mix, depth, divide, time, notes, level, direct };
    explicit SaltReel (const EffectInfo& i) : EchoBlock (i) {}
    double tailSeconds() const noexcept override { return value (repeats) > 7.4 ? kLongestTail : 0.3 + loopTail (0.001 * goal_, 0.12 * value (repeats)); }

private:
    void setup() override
    {
        for (auto& s : side_) for (auto& c : s.chip) c.prepare();
        const double fs = sampleRate();
        time_.prepare (fs, 90.0, 1000.0); for (auto* g : { &wet_, &back_, &tone_, &far_, &level_, &dry_ }) g->prepare (fs, 12.0);
        hear_[0] = 1.0 - std::exp (-1.0 / (0.004 * fs));
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { for (auto& c : s.chip) c.reset(); s.couple.reset(); s.dull = s.dull2 = s.last = 0.0; s.couple.set (sampleRate(), 60.0); s.out.reset(); s.out.set (sampleRate(), 25.0); }
        env_ = hold_ = 0.0; turn_ = 0.13; drift_ = goalDrift_ = 0.0; pull_ = 0.0; dice_ = dsp::Noise (0x7A9Eu); apart_ = false;
    }
    void update (bool now) noexcept override
    {
        static constexpr double kPart[] { 1.0, 0.5, 0.75, 1.0 / 3.0 };
        goal_ = std::clamp (timeMs (time, notes) * kPart[(size_t) std::clamp (choice (divide), 0, 3)], 60.0, 800.0);
        time_.to (goal_, now);
        const double m = value (mix) / 10.0; wet_.to (2.1 * m * std::sqrt (m), now);
        back_.to (0.125 * value (repeats), now);
        const double hz = 900.0 * std::pow (9.0, value (tone) / 10.0); tone_.to (1.0 - std::exp (-2.0 * kPi * hz / sampleRate()), now);
        // With both knobs at the left stop the original takes the modulation out.
        const double r = value (rate) / 10.0; far_.to (atMin (rate) && atMin (depth) ? 0.0 : 0.0015 + 0.022 * std::pow (value (depth) / 10.0, 1.5), now);
        hz_ = 0.25 * std::pow (18.0, r); hear_[1] = 1.0 - std::exp (-1.0 / ((0.9 * std::pow (0.05, r)) * sampleRate()));
        level_.to (dsp::dbToGain (value (level)), now); dry_.to (0.01 * value (direct), now);
    }
    // How far the clock is off, as a share of the time.
    double wander (double x) noexcept
    {
        const double loud = std::min (1.0, std::abs (x) / 0.35);
        env_ += (loud > env_ ? hear_[0] : 0.15 * hear_[1]) * (loud - env_); hold_ += hear_[1] * (env_ - hold_);
        // Playing pushes the oscillator to twice its speed and more; without it, it drifts.
        turn_ += hz_ * (0.55 + 1.6 * hold_ + 0.45 * drift_) / sampleRate();
        if (turn_ >= 1.0) { turn_ -= 1.0; goalDrift_ = dice_.next(); }
        drift_ += 2.0 * hz_ / sampleRate() * (goalDrift_ - drift_);
        const double wave = std::sin (2.0 * kPi * turn_) + 0.35 * std::sin (2.0 * kPi * 2.0 * turn_ + 1.1);
        pull_ += 8.0 / sampleRate() * (0.9 * (hold_ - 0.25) - pull_);
        return (0.45 + 0.75 * hold_) * wave * (0.75 + 0.25 * drift_) + pull_;
    }
    struct Side { BitChip chip[2]; dsp::OnePole couple, out; double dull = 0.0, dull2 = 0.0, last = 0.0; };
    double repeat (Side& s, double x, double bits, double step, double push, double t, double b) noexcept
    {
        double y = s.chip[0].process (x + b * s.last, bits, step, push);
        y = s.chip[1].process (1.04 * y, bits, step, push);
        s.dull += t * (y - s.dull); s.dull2 += std::min (1.0, 2.2 * t) * (s.dull - s.dull2);
        s.last = s.couple.high (s.dull2);
        return s.last;
    }
    void run (float* left, float* right, int n) noexcept override
    {
        const bool same = std::memcmp (left, right, sizeof (float) * (size_t) n) == 0;
        if (! same && ! apart_) { side_[1] = side_[0]; apart_ = true; }
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            const double l = std::isfinite (left[i]) ? std::clamp (left[i], -4.0f, 4.0f) * kFullScaleVolts : 0.0, r = std::isfinite (right[i]) ? std::clamp (right[i], -4.0f, 4.0f) * kFullScaleVolts : 0.0;
            const double off = wander (0.5 * (l + r)), ms = std::max (55.0, time_.next() * (1.0 + far_.next() * off));
            // Each chip has half of the time.
            // The push of one bit gets longer with the clock, but not in full: what was written with one clock would come back much louder or
            // softer with another.
            const double step = 0.0005 * ms / kBits, push = kUsual * std::pow (step / kUsual, 0.25), bits = 1.0 / (fs * step), w = wet_.next(), b = back_.next(), t = tone_.next(), g = level_.next(), d = dry_.next();
            const double a = side_[0].out.high (w * repeat (side_[0], l, bits, step, push, t, b)), c = apart_ ? side_[1].out.high (w * repeat (side_[1], r, bits, step, push, t, b)) : a;
            left[i] = (float) (g * (d * l + a) / kFullScaleVolts); right[i] = (float) (g * (d * r + c) / kFullScaleVolts);
        }
    }

    Side side_[2];
    TimeGlide time_;
    Glide wet_, back_, tone_, far_, level_, dry_;
    dsp::Noise dice_ { 0x7A9Eu };
    double goal_ = 350.0, hz_ = 1.0, hear_[2] { 0.01, 0.001 }, env_ = 0.0, hold_ = 0.0, turn_ = 0.0, drift_ = 0.0, goalDrift_ = 0.0, pull_ = 0.0;
    bool apart_ = false;
};
} // namespace

void addSaltReel (Registry& r)
{
    EffectInfo i;
    i.id = "delay.saltreel";
    i.name = "Salt Reel";
    i.reference = "Wampler Faux Tape Echo V2";
    i.method = Method::behavioural;
    i.note = "The second version, with Rate, Tone, Repeats, Delay Mix, Depth and Delay, four subdivisions and a tempo to tap, which is Note here. Published are PT2399 chips behind a dry path that no converter touches, about 800 ms, 300 to 350 ms at 12 o'clock, distortion that grows with the time and with Tone, and a modulation that answers to playing, never repeats and is out when Rate and Depth are at the left stop. "
             "The chips are worked out bit by bit: one bit deep, 44 thousand bits, a guess that speeds up after four equal bits. That there are two, half of the time each, and every value around them are our reading; no drawing was found. "
             "Longer echoes than about 600 ms get grainy, as with the original. Level, Note and Direct Level are additions.";
    i.params = {
        knobParam ("rate", "Rate", 3.0),
        knobParam ("tone", "Tone", 5.5),
        knobParam ("repeats", "Repeats", 3.5),
        knobParam ("mix", "Delay Mix", 5.0),
        knobParam ("depth", "Depth", 3.0),
        choiceParam ("divide", "Subdivision", { "Quarter", "Eighth", "Dotted Eighth", "Triplet" }, 0),
        timeParam ("delay", "Delay", 60.0, 800.0, 350.0, 0.72),
        noteParam(),
        levelParam(),
        percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<SaltReel> (r, i);
}
} // namespace mr::delay
