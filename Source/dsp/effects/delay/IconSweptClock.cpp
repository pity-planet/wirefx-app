// Swept Clock: a studio delay of 1981 whose memory runs at a clock that can be turned from half to one and a half,
// by hand, by an oscillator between sine and square, or by the player's own level. What is in the memory bends with it.
// A knee in front of the converter takes the place of a limiter, and Infinite Repeat closes the memory.
//   in > knee > filter > words + (feedback, polarity, hi-cut) > filter > polarity > mix
#include "Words.h"
#include "IconParts.h"
#include "Stage.h"

namespace mr::delay
{
namespace
{
class SweptClock : public EchoBlock
{
public:
    enum Param { time, feedback, mix, depth, rate, wave, sweep, twice, hold, delayphase, fbphase, hicut, input, note, level };
    static constexpr double kClock = 40.0e3, kMost = 0.8;                      // samples per second at the middle of the sweep, half of it with x2; seconds in the memory
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (hold) ? kLongestTail : loopTail (value (sweep) * seconds(), share (feedback)); }

private:
    double span() const noexcept { return on (twice) ? 2.0 : 1.0; }
    double seconds() const noexcept { return 0.001 * timeMs (time, note, 2.0, 800.0) * span(); }

    struct Side
    {
        Words words; Steep in, out; Cut dull { Cut::Kind::high }; double gain = 1.0;
        void clear() noexcept { words.clear(); in.clear(); out.clear(); dull.clear(); gain = 1.0; }
    };
    void setup() override
    {
        const double fs = sampleRate();
        for (auto& s : side_) { s.words.prepare (kClock * kMost * 1.1); s.dull.prepare (fs); }
        passes_.prepare (fs, 45.0); manual_.prepare (fs, 45.0); span_.prepare (fs, 45.0); depth_.prepare (fs, 25.0); smooth_.prepare (fs, 0.8); listen_.prepare (fs); listen_.set (6.0, 160.0); peak_.prepare (fs); peak_.set (0.4, 90.0);
        for (auto* g : { &fb_, &sign_, &open_, &into_ }) g->prepare (fs, 12.0);
        balance_.prepare (fs);
    }
    void clear() noexcept override { for (auto& s : side_) s.clear(); listen_.reset(); peak_.reset(); smooth_.snap (0.0); phase_ = 0.0; count_ = 0; }
    void tune() noexcept
    {
        // 16 kHz, or 6 kHz with twice the time. Slower clocks need lower filters; those of the original stayed where they were.
        edge_ = span_.value() > 1.0 ? std::exp (dsp::lerp (std::log (16000.0), std::log (6000.0), span_.value() - 1.0)) : 16000.0;
        for (auto& s : side_) { s.in.set (sampleRate(), edge_); s.out.set (sampleRate(), edge_); }
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        passes_.to (seconds() * fs, now); span_.to (span(), now); manual_.to (value (sweep), now); depth_.to (0.5 * std::pow (share (depth), 1.7), now); step_ = value (rate) / fs;
        fb_.to (on (hold) ? 1.0 : share (feedback) * (choice (fbphase) == 1 ? -1.0 : 1.0), now); open_.to (on (hold) ? 0.0 : 1.0, now); sign_.to (choice (delayphase) == 1 ? -1.0 : 1.0, now); into_.to (dsp::dbToGain (value (input)), now);
        for (auto& s : side_) s.dull.set (3300.0, on (hicut) && ! on (hold), now);
        balance_.set (share (mix), value (level), now);
        if (now) tune();
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), lag = 1.8445 / edge_ * fs + Words::kIn;
        for (int i = 0; i < n; ++i)
        {
            if (span_.moving()) { span_.next(); if (--count_ <= 0 || ! span_.moving()) { count_ = kFilterStep; tune(); } }
            balance_.next(); const double fb = fb_.next(), sign = sign_.next(), open = open_.next(), g = into_.next();
            const double level = listen_.process (std::max (std::abs (l[i]), std::abs (r[i])));
            phase_ += step_; phase_ -= std::floor (phase_);
            // One knob for the wave: the player's level at the left end, a sine in the middle, a square at the right end.
            const double w = share (wave), sine = std::sin (2.0 * kPi * phase_), square = phase_ < 0.5 ? 1.0 : -1.0, follow = 2.0 * std::min (1.0, 4.0 * level) - 1.0;
            smooth_.set (w < 0.5 ? dsp::lerp (follow, sine, 2.0 * w) : dsp::lerp (sine, square, 2.0 * w - 1.0));
            const double clock = std::clamp ((1.0 + depth_.next() * smooth_.next()) / manual_.next(), 0.33, 3.0);
            const double samples = std::max (passes_.next() - lag, 24.0 * fs * span_.value() / kClock), words = kClock / span_.value() * clock / fs, step = clock / samples;
            // The knee: untouched below -9 dBFS, 3 to 1 above it.
            const double top = peak_.process (g * std::max (std::abs (l[i]), std::abs (r[i]))), over = top / 0.35, tame = over > 1.0 ? std::pow (over, -0.667) : 1.0;
            for (size_t c = 0; c < 2; ++c)
            {
                auto& s = side_[c]; float& x = c == 0 ? l[i] : r[i];
                const double y = s.out.process (s.words.smooth (1.0));
                const double in = s.in.process (open * tame * g * x);
                s.words.write (loopLimit (in + fb * s.dull.process (y)), words, step, [] (double v) { return std::nearbyint (std::clamp (v, -1.0, 1.0) * 32768.0) / 32768.0; });
                x = (float) (balance_.dry.value() * x + sign * balance_.wet.value() * y / g);
            }
        }
    }

    std::array<Side, 2> side_;
    Pull passes_;
    Glide manual_, span_, depth_, fb_, sign_, open_, into_;
    dsp::Envelope listen_, peak_;
    dsp::Smoother smooth_;
    Balance balance_;
    double phase_ = 0.0, step_ = 0.0, edge_ = 16000.0;
    int count_ = 0;
};
} // namespace

void addSweptClock (Registry& r)
{
    EffectInfo i;
    i.id = "delay.swept-clock"; i.name = "Swept Clock";
    i.reference = "Lexicon PCM 42";
    i.note = "Published: up to 1.2 s with 16 kHz and 2.4 s with 6 kHz of bandwidth, a sweep that makes the time half to one and a half as long, a knee instead of a limiter, both polarity switches, the hi-cut in the feedback and Infinite Repeat. "
             "Waveform goes from the player's level over a sine to a square. The depth of the modulation, the knee and the corner of the hi-cut are our own. Two channels instead of one; Note and Level are added.";
    i.params = {
        timeParam ("time", "Delay", 2.0, 800.0, 330.0), feedbackParam (46.0), mixParam (20.0), percentParam ("depth", "Mod Depth", 24.0), hertzParam ("rate", "Mod Rate", 0.05, 25.0, 0.5, 0.3, true), percentParam ("wave", "Waveform", 50.0),
        { "sweep", "Manual Sweep", Unit::ratio, 0.5f, 1.5f, 1.0f }, switchParam ("twice", "Delay x2", false), switchParam ("hold", "Infinite Repeat", false), choiceParam ("delayphase", "Delay Phase", { "Normal", "Inverted" }, 0),
        choiceParam ("fbphase", "Feedback Phase", { "Normal", "Inverted" }, 0), switchParam ("hicut", "Feedback Hi-Cut", true), decibelParam ("input", "Input Level", -12.0, 24.0, 0.0), noteParam(), levelParam(),
    };
    addBlock<SweptClock> (r, i);
}
} // namespace mr::delay
