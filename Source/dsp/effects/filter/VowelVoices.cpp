// Three ways to make a guitar speak: a formant filter between two vowels, a talk box,
// and a word on every note.
#include "Speech.h"

namespace mr::filter::voicing
{
namespace
{
constexpr double kSnapMs = 6.0;             // a new note brings the mouth back to the first vowel in this time

// What the blocks have in common: a pair of vowels that never jumps.
class VowelBlock : public FilterBlock
{
public:
    using FilterBlock::FilterBlock;
protected:
    void choose (int first, int second) noexcept { pair_.aim (first, second, fresh() ? 1.0 : 1.0 - std::exp (-1000.0 / (8.0 * tickRate()))); }
    double tickMs() const noexcept { return 1000.0 / tickRate(); }
    VowelPair pair_;
};

// Raised cosine from 0 to 1.
inline double eased (double t) noexcept { t = std::clamp (t, 0.0, 1.0); return 0.5 - 0.5 * std::cos (kPi * t); }

// --- Vowel Shift ---------------------------------------------------------------------------
class VowelShift final : public VowelBlock
{
public:
    enum Param { vowel1, vowel2, rateHz, mode, sens, depth, manual, level };
    enum Mode { picking, automatic };
    explicit VowelShift (const EffectInfo& i) : VowelBlock (i) {}
    double tailSeconds() const noexcept override { return 0.1; }

protected:
    void start() override { watch_.prepare (rate()); for (auto& s : side_) s.prepare (rate()); }
    void clear() noexcept override { watch_.reset(); for (auto& s : side_) s.reset(); phase_ = 0.0; at_ = from_ = shown_ = gap_ = 0.0; age_ = -1.0; begun_ = false; }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { 3.4 * levelGain (value (level), 80.0), 0.0 }; }

    // One detector for both sides: they have to speak the same vowel.
    void listen (const double* left, const double* right, int n) noexcept override
    {
        for (int i = 0; i < n; ++i) if (watch_.process (std::max (std::abs (left[i]), std::abs (right[i])))) begun_ = true;
    }
    void control() noexcept override
    {
        choose (selected (vowel1), selected (vowel2));
        watch_.setThreshold (-20.0 - 0.4 * value (sens));
        const bool picks = selected (mode) == picking;
        const double before = shown_, wanted = picks ? picked() : cycled();
        if (picks) at_ = wanted;
        // The two modes rarely agree on the place when one takes over from the other.
        if (fresh()) gap_ = 0.0; else if (picks != picks_) gap_ = before - wanted; else gap_ *= std::exp (-tickMs() / 8.0);
        picks_ = picks;
        shown_ = wanted + gap_;
        const Mouth m = pair_.at (shown_);
        for (auto& s : side_) s.aim (m, fresh() ? 0 : kTick);
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        for (int i = 0; i < n; ++i) out[i] = side_[(size_t) side].process (in[i]);
    }

private:
    // The first `share` of the cycle belongs to vowel 1, the rest to vowel 2.
    double cycled() noexcept
    {
        if (! fresh()) phase_ += value (rateHz) / tickRate();
        phase_ -= std::floor (phase_);
        const double share = 0.1 + 0.008 * value (manual), t = phase_ + 0.5 * share, now = t < 1.0 ? t : t - 1.0;   // starts at vowel 1
        const double turn = now < share ? -0.25 + 0.5 * now / share : 0.25 + 0.5 * (now - share) / (1.0 - share);
        return value (depth) / 100.0 * (0.5 - 0.5 * std::cos (2.0 * kPi * turn));
    }
    // A note starts the way to vowel 2; when it has died the mouth goes back.
    double picked() noexcept
    {
        if (begun_) { begun_ = false; from_ = at_; age_ = 0.0; }
        if (age_ < 0.0) return at_ * std::exp (-tickMs() / 80.0);
        age_ += tickMs();
        if (! watch_.alive()) age_ = -1.0;
        // 0.1 to 10 Hz stand for 2000 to 40 ms.
        const double way = 2000.0 * std::pow (value (rateHz) / 0.1, std::log (0.02) / std::log (100.0));
        return std::min (1.0, from_ * std::max (0.0, 1.0 - age_ / kSnapMs) + eased (age_ / way));
    }
    std::array<ParallelMouth, 2> side_;
    NoteWatch watch_;
    double phase_ = 0.0, at_ = 0.0, from_ = 0.0, age_ = -1.0;   // age_: ms since the note began, negative without one
    double shown_ = 0.0, gap_ = 0.0;                            // where the mouth is, and what is left of a jump
    bool begun_ = false, picks_ = false;
};

// --- Tube Talk -----------------------------------------------------------------------------
class TubeTalk final : public VowelBlock
{
public:
    enum Param { first, second, speed, pattern, position, mix, level };
    enum Pattern { thereAndBack, slowThere, twoWords, holds, pedal };
    static constexpr double kMakeUp = 3.6;
    explicit TubeTalk (const EffectInfo& i) : VowelBlock (i, 2) {}
    double tailSeconds() const noexcept override { return 0.15; }

protected:
    void start() override { clock_.prepare (tickRate()); for (auto& s : side_) { s.driver.prepare (rate()); s.mouth.prepare (rate()); } }
    void clear() noexcept override
    {
        clock_.reset(); dice_ = dsp::Noise (0x5EEDu); at_ = held_ = 0.0;
        for (auto& s : side_) { s.driver.reset(); s.mouth.reset(); }
    }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { Blend b = mixAndLevel (mix, level); b.wet *= kMakeUp; return b; }
    void control() noexcept override
    {
        choose (selected (first), selected (second));
        const Pattern p = (Pattern) selected (pattern);
        clock_.setRate (p == holds ? 2.0 * value (speed) : value (speed));      // two holds per cycle
        if (! fresh() && clock_.advance()) held_ = dice_.next() > 0.0 ? 1.0 : 0.0;
        // Position is the mouth itself in Pedal mode and the place the patterns return to.
        const double rest = value (position) / 100.0, goal = rest + (1.0 - rest) * course (p, clock_.phase());
        // Patterns change without a jump. Holds are 25 ms apart from vowel to vowel.
        const double ms = p == holds ? std::min (25.0, 100.0 / value (speed)) : 3.0;
        at_ = fresh() ? goal : at_ + (1.0 - std::exp (-tickMs() / ms)) * (goal - at_);
        const Mouth m = pair_.at (at_);
        for (auto& s : side_) s.mouth.aim (m, fresh() ? 0 : kTick);
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.mouth.process (s.driver.process (in[i]));
    }

private:
    double course (Pattern p, double t) const noexcept
    {
        switch (p)
        {
            case thereAndBack: return 0.5 - 0.5 * std::cos (2.0 * kPi * t);
            case slowThere:    return t < 0.9 ? eased (t / 0.9) : eased ((1.0 - t) / 0.1);
            case twoWords:     return t < 0.32 ? 0.5 - 0.5 * std::cos (2.0 * kPi * t / 0.32) : (t > 0.4 && t < 0.62 ? 0.5 - 0.5 * std::cos (2.0 * kPi * (t - 0.4) / 0.22) : 0.0);
            case holds:        return held_;
            case pedal:        break;
        }
        return 0.0;
    }
    struct Side { DriverAndTube driver; SerialMouth mouth; };
    std::array<Side, 2> side_;
    StepClock clock_;
    dsp::Noise dice_;
    double at_ = 0.0, held_ = 0.0;
};

// --- Vowel Pluck ------------------------------------------------------------------------------
class VowelPluck final : public VowelBlock
{
public:
    enum Param { first, second, speed, mode, mix, level };
    enum Mode { up, upAndDown };
    static constexpr double kTurn = 0.97, kBack = 1.6;     // where the way back begins, and how much slower it is
    explicit VowelPluck (const EffectInfo& i) : VowelBlock (i) {}
    double tailSeconds() const noexcept override { return 0.1; }

protected:
    void start() override { watch_.prepare (rate()); watch_.setThreshold (-45.0); for (auto& s : side_) { s.mouth.prepare (rate()); s.open.prepare (rate()); } }
    void clear() noexcept override
    {
        watch_.reset(); at_ = from_ = open_ = 0.0; age_ = -1.0; going_ = begun_ = false; since_ = 0;
        for (auto& s : side_) { s.mouth.reset(); s.open.reset(); }
    }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { Blend b = mixAndLevel (mix, level); b.wet *= 4.2; return b; }
    void listen (const double* left, const double* right, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            if (begun_) ++since_;
            if (watch_.process (std::max (std::abs (left[i]), std::abs (right[i])))) { begun_ = true; since_ = 0; }
        }
    }
    void control() noexcept override
    {
        choose (selected (first), selected (second));
        // Charge and discharge of a capacitor: 90 % of the way after Speed.
        const double tau = value (speed) / std::log (10.0);
        double step = tickMs();
        if (begun_) { begun_ = false; from_ = at_; age_ = 0.0; going_ = true; step += 1000.0 * since_ / rate(); }
        if (age_ >= 0.0)
        {
            age_ += step;
            if (going_)
            {
                const double risen = 1.0 - std::exp (-age_ / tau);
                at_ = std::min (1.0, from_ * std::max (0.0, 1.0 - age_ / kSnapMs) + risen);
                if (selected (mode) == upAndDown && risen >= kTurn) going_ = false;
            }
        }
        if (! going_ && selected (mode) == upAndDown) at_ *= std::exp (-step / (kBack * tau));
        // The low-pass opens with the word. In the mode without a way back it closes when
        // the note has died.
        if (selected (mode) == upAndDown || watch_.alive()) open_ = std::max (at_, open_ * std::exp (-step / (kBack * tau)));
        else open_ *= std::exp (-step / (kBack * tau));

        const Mouth m = pair_.at (at_);
        const Shape low = lowPass (blendLog (900.0, 6000.0, open_), 0.8);
        for (auto& s : side_) { s.mouth.aim (m, fresh() ? 0 : kTick); s.open.aim (low, fresh() ? 0 : kTick); }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.open.process (s.mouth.process (in[i]));
    }

private:
    struct Side { ParallelMouth mouth; SweptFilter open; };
    std::array<Side, 2> side_;
    NoteWatch watch_;
    double at_ = 0.0, from_ = 0.0, open_ = 0.0, age_ = -1.0;    // age_ in ms
    int since_ = 0;                                             // samples between the onset and the next tick
    bool going_ = false, begun_ = false;
};
} // namespace

void addVowelVoices (Registry& r)
{
    const char* const kTable = "Vowels are the first three formants of a published study of speech; their widths and a lift of 6 dB per formant are our own. ";
    addBlock<VowelShift> (r, describe ("filter.vowel-shift", "Vowel Shift", "Filter", "BOSS GX-100 / GT-1000 Humanizer",
        std::string (kTable) + "Has the published controls and modes. Times, rates and thresholds are not published and are our own.", Method::behavioural,
        { choice ("vowel1", "Vowel 1", vowelNames(), 0), choice ("vowel2", "Vowel 2", vowelNames(), 2), logDial ("rate", "Rate", Unit::hertz, 0.1f, 10.0f, 1.5f, true),
          choice ("mode", "Mode", { "Picking", "Auto" }, 1), percent ("sens", "Sens", 50.0f), percent ("depth", "Depth", 100.0f), percent ("manual", "Manual", 50.0f), percent ("level", "Level", 80.0f) }));

    addBlock<TubeTalk> (r, describe ("filter.tube-talk", "Tube Talk", "Filter", "Line 6 Voice Box (talk-box type)",
        std::string (kTable) + "A driver that saturates, a tube of one metre with its ripples, and the mouth. The maker says that there are four automatic patterns but not which; "
        "patterns, driver and tube are our own. Position moves the mouth in Pedal mode; in the patterns it is the place they return to. The travel time through the tube is left out.", Method::behavioural,
        { choice ("start", "Start Vowel", vowelNames(), 0), choice ("end", "End Vowel", vowelNames(), 3), logDial ("speed", "Speed", Unit::hertz, 0.1f, 10.0f, 2.0f, true),
          choice ("auto", "Auto", { "1", "2", "3", "4", "Pedal" }, 0), percent ("position", "Position", 0.0f), percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, 0.0f) }));

    ParamSpec speed = logDial ("speed", "Speed", Unit::milliseconds, 20.0f, 1500.0f, 180.0f, true);
    addBlock<VowelPluck> (r, describe ("filter.vowel-pluck", "Vowel Pluck", "Filter", "Line 6 V Tron",
        std::string (kTable) + "Only the control names are published. Speed is the time to 90 % of the way; its range, the opening low-pass and the slower way back are our own.", Method::behavioural,
        { choice ("start", "Start Vowel", vowelNames(), 4), choice ("end", "End Vowel", vowelNames(), 0), speed, choice ("mode", "Mode", { "Up", "Up/Down" }, 1),
          percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, 0.0f) }));
}
} // namespace mr::filter::voicing
