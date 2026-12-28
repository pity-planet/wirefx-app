// Short Catch: a very small sample chip. It stores twelve-bit words at a slow clock, and an
// address counter runs over them again and again. The counter's clock and the number of words
// it counts are what is modulated; the converter behind it holds each word until the next.
#include "Parts.h"

namespace mr::grain
{
namespace
{
class ShortCatch : public EchoBlock
{
public:
    enum Param { rate, length, modrate, moddepth, mix, sense, automatic, mode, source, shape, range, reverse, hold, level, note };
    enum Auto { onTouch, always, duck };
    enum Mode { soundOnSound, muteAndLoop, mute };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (hold) ? kLongestTail : 2.0; }

private:
    static constexpr int kWords = 16384;

    void setup() override
    {
        const double fs = sampleRate();
        chip_.assign ((size_t) (2 * kWords), 0.0f);
        onset_.prepare (fs); mixer_.prepare (fs); meter_.prepare (fs); meter_.set (2.0, 160.0);
        dry_.prepare (fs, 1.5); gain_.prepare (fs, 2.0); turn_.prepare (fs, 10.0);
    }
    void clear() noexcept override
    {
        onset_.reset(); meter_.reset();
        for (auto& f : in_) f.reset();
        for (auto& f : out_) f.reset();
        words_ = 0; pen_ = -1; count_ = 0.0; tick_ = 0.0; wave_ = 0.0; age_ = 1.0e9; loops_ = 0; gain_.snap (0.0); dry_.snap (1.0);
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        constexpr double clocks[] { 32000.0, 24000.0, 12000.0 }, scale[] { 0.35, 1.0, 3.0 };
        const auto k = (size_t) choice (range);
        clock_ = clocks[k];
        long_ = std::clamp (0.001 * timeMs (length, note) * scale[k] * clock_, 48.0, kWords - 2.0);
        for (auto& f : in_) f.lowpass (fs, std::min (0.42 * clock_, 0.45 * fs), 0.7071);
        for (auto& f : out_) f.set (fs, std::min (11000.0, 0.45 * fs));
        turn_.to (0.02 * value (rate), now);
        depth_ = share (moddepth); step_ = value (modrate) / fs; onset_.set (share (sense));
        mixer_.set (share (mix), value (level), 1.05, now);
        if (on (hold) != held_) { held_ = on (hold); if (held_ && words_ == 0) capture(); }
    }
    void capture() noexcept { if (pen_ >= 0) return; pen_ = 0; tick_ = 0.0; goal_ = (int) long_; }

    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        const int when = choice (automatic), what = choice (mode), who = choice (source), form = choice (shape);
        const bool back = on (reverse);
        for (int i = 0; i < n; ++i)
        {
            const Pair in { l[i], r[i] };
            const bool hit = onset_.step (in);
            const double loud = meter_.process (in.peak());
            const Pair soft { in_[0].process (in.l), in_[1].process (in.r) };
            age_ += 1.0;
            if (! held_)
            {
                if (hit) capture();
                else if (onset_.sounding() && (words_ == 0 || (loops_ >= 8 && when != duck))) capture(); // nothing stays longer than it is fresh
            }
            // The old sound is gone before the pen starts: it writes over the same words.
            const bool writing = pen_ >= 0;
            if (writing && gain_.value() < 0.002)
            {
                tick_ += clock_ / fs;
                while (tick_ >= 1.0 && pen_ >= 0)
                {
                    tick_ -= 1.0;
                    const auto word = [] (double x) { return (float) (std::round (std::clamp (x, -1.0, 1.0) * 2047.0) / 2047.0); };
                    chip_[(size_t) (2 * pen_)] = word (soft.l); chip_[(size_t) (2 * pen_ + 1)] = word (soft.r);
                    if (++pen_ >= goal_) { words_ = goal_; pen_ = -1; count_ = 0.0; loops_ = 0; age_ = 0.0; wave_ = 0.0; }
                }
            }

            wave_ += step_; if (wave_ >= 1.0) wave_ -= 1.0;
            const double lfo = form == 0 ? 2.0 * wave_ - 1.0 : (form == 2 ? 1.0 - 2.0 * wave_ : std::sin (2.0 * kPi * wave_));
            const double decay = std::exp (-age_ / (0.35 * fs)), slope = form == 0 ? 1.0 - 2.0 * decay : (form == 2 ? 2.0 * decay - 1.0 : 1.0 - 2.0 * std::min (1.0, 3.0 * loud));
            const double m = depth_ * (who == 0 ? lfo : (who == 2 ? slope : 0.5 * (lfo + slope)));

            Pair wet;
            double part = 0.0;
            const double speed = turn_.next();
            if (words_ > 0)
            {
                const double size = std::max (24.0, words_ * std::exp2 (-1.6 * std::max (0.0, depth_ - m)));   // shorter loops as the modulation falls
                count_ += speed * std::exp2 (1.2 * m) * clock_ / fs;
                while (count_ >= size) { count_ -= size; ++loops_; }
                part = count_ / size;
                const int k = std::clamp ((int) (back ? size - 1.0 - count_ : count_), 0, words_ - 1);
                const double seam = std::min (8.0, 0.1 * size), g = std::min (1.0, std::min (count_ + 1.0, size - count_) / seam);
                wet = Pair { chip_[(size_t) (2 * k)], chip_[(size_t) (2 * k + 1)] } * std::max (0.0, g);
            }
            const bool sounds = words_ > 0 && ! writing && (held_ || when == duck || onset_.sounding());
            double wanted = sounds && what != mute ? 1.0 : 0.0;
            if (when == duck && ! held_) wanted *= std::clamp (1.0 - 6.0 * loud, 0.0, 1.0) * std::exp (-age_ / (3.0 * fs));
            gain_.set (wanted);
            dry_.set (! sounds || what == soundOnSound || when == duck ? 1.0 : (what == muteAndLoop ? 0.0 : (part < 0.5 ? 1.0 : 0.0)));
            wet = wet * gain_.next();
            wet = { out_[0].low (wet.l), out_[1].low (wet.r) };
            mixer_.mix (l[i], r[i], wet, dry_.next());
        }
    }

    std::vector<float> chip_;
    std::array<dsp::Biquad, 2> in_;
    std::array<dsp::OnePole, 2> out_;
    Onset onset_;
    dsp::Envelope meter_;
    Mixer mixer_;
    Glide dry_, gain_, turn_;
    double clock_ = 24000.0, long_ = 1000.0, count_ = 0.0, tick_ = 0.0, wave_ = 0.0, step_ = 0.0, depth_ = 0.0, age_ = 0.0;
    int words_ = 0, goal_ = 0, pen_ = -1, loops_ = 0;
    bool held_ = false;
};
} // namespace

void addShortCatch (Registry& r)
{
    EffectInfo i;
    i.id = "grain.shortcatch"; i.name = "Short Catch";
    i.reference = "MWFX Judder";
    i.note = "A tiny sample chip that catches 27 to 300 milliseconds and runs over them again and again, as rhythm, tone or noise. "
             "Our own design after the published controls; Rate 50 is the original pitch and Reverse is an addition of ours.";
    i.params = {
        percentParam ("rate", "Rate", 50.0, 1.0, 100.0), timeParam ("length", "Length", 27.0, 300.0, 90.0), hertzParam ("modrate", "Mod Rate", 0.05, 15.0, 1.2, 0.35, true),
        percentParam ("moddepth", "Mod Depth", 45.0), mixParam (50.0), percentParam ("sense", "Trigger", 60.0),
        choiceParam ("automatic", "Auto", { "On Touch", "Always", "Duck" }, 0), choiceParam ("mode", "Mode", { "Sound on Sound", "Mute and Loop", "Mute" }, 1),
        choiceParam ("source", "Modulation", { "LFO", "Mixed", "Envelope" }, 1), choiceParam ("shape", "Mod Shape", { "Up", "Smooth", "Down" }, 2),
        choiceParam ("range", "Range", { "Short", "Medium", "Long" }, 1), switchParam ("reverse", "Reverse", false), switchParam ("hold", "Hold", false), levelParam(), noteParam(),
    };
    addGrain<ShortCatch> (r, i);
}
} // namespace mr::grain
