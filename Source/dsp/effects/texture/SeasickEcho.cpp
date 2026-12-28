// An echo made of bits. One bit per tick says up or down, forty-four thousand of them wait in a
// ring, and a second integrator turns them back into sound. The store never changes its size:
// a longer time is a slower clock, and a slower clock is a rougher sound. The wave moves that clock.
#include "Parts.h"

namespace mr::texture
{
namespace
{
class SeasickEcho : public EchoBlock
{
public:
    enum Param { sway, tide, hangover, backwash, cheer, love, wave, dregs, note, tideNote };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return delay::loopTail (0.001 * timeMs (hangover, note), std::min (1.0, 1.1 * share (backwash))); }

private:
    static constexpr int kCells = 44000;
    // The integrator on either side. Three equal bits in a row: too slow, take larger steps.
    struct Slope
    {
        double level = 0.0, step = 0.0005;
        unsigned past = 5;
        double next (bool up) noexcept
        {
            past = ((past << 1) | (up ? 1u : 0u)) & 7u;
            step += past == 0u || past == 7u ? 0.02 * (0.06 - step) : 0.012 * (0.0004 - step);
            level = 0.9995 * level + (up ? step : -step);
            return level;
        }
    };

    void setup() override
    {
        const double fs = sampleRate();
        bit_.assign (kCells, 0);
        keep_.highpass (fs, 70.0, 0.7); in_[0].lowpass (fs, 5200.0, 0.5412); in_[1].lowpass (fs, 5200.0, 1.3066);
        time_.prepare (fs, 110.0); swing_.prepare (fs, 6.0); wave_.prepare (fs);
        for (auto* g : { &depth_, &back_, &dry_, &out_, &wet_, &tone_ }) g->prepare (fs, 20.0);
    }
    void clear() noexcept override
    {
        for (size_t i = 0; i < bit_.size(); ++i) bit_[i] = (char) (i & 1); // silence is up, down, up, down
        write_ = read_ = Slope(); keep_.reset(); for (auto& b : in_) b.reset(); for (auto& s : low_) s.reset();
        wave_.reset(); swing_.snap (0.0); at_ = count_ = 0; phase_ = last_ = heard_ = echo_ = 0.0;
    }
    void update (bool now) noexcept override
    {
        constexpr std::array<dsp::Lfo::Shape, 4> shapes { dsp::Lfo::Shape::sine, dsp::Lfo::Shape::triangle, dsp::Lfo::Shape::square, dsp::Lfo::Shape::drift };
        const double t = 0.001 * timeMs (hangover, note);
        time_.to (std::log2 (t), now); depth_.to (0.3 * std::pow (share (sway), 1.5), now);
        wave_.setShape (shapes[(size_t) choice (wave)]); wave_.setRate (noteHz (choice (tideNote), value (tide), bpm(), 0.05, 12.0));
        back_.to (1.1 * share (backwash), now); dry_.to (share (cheer), now); wet_.to (0.85, now); out_.to (dsp::dbToGain (value (love)), now);
        tone_.to (std::log2 (on (dregs) ? 1100.0 : std::clamp (0.05 * kCells / t, 1500.0, 6000.0)), now);
        if (now) color();
    }
    void color() noexcept { const double f = std::exp2 (tone_.value()); low_[0].set (sampleRate(), f, 0.5412); low_[1].set (sampleRate(), f, 1.3066); }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            for (auto* g : { &depth_, &back_, &dry_, &out_, &wet_, &tone_, &time_ }) g->next();
            if ((++count_ & 15) == 0 && tone_.moving()) color();
            swing_.set (wave_.next());
            const double ticks = std::min (64.0, kCells / fs * std::exp2 (depth_.value() * swing_.next() - time_.value()));
            const double x = keep_.process (0.5 * ((double) l[i] + r[i]) + back_.value() * echo_);
            const double y = 0.8 * soft (1.25 * in_[1].process (in_[0].process (x)));
            phase_ += ticks;
            double sum = 0.0; int many = 0;
            while (phase_ >= 1.0)
            {
                phase_ -= 1.0;
                char& cell = bit_[(size_t) at_];
                sum += read_.next (cell != 0); ++many;
                const bool up = last_ + (y - last_) * std::clamp (1.0 - phase_ / ticks, 0.0, 1.0) > write_.level;
                write_.next (up); cell = up ? 1 : 0;
                if (++at_ == kCells) at_ = 0;
            }
            last_ = y;
            if (many > 0) heard_ = sum / many;
            echo_ = low_[1].process (low_[0].process (heard_).low).low;
            const double w = wet_.value() * echo_;
            l[i] = (float) (out_.value() * (dry_.value() * l[i] + w)); r[i] = (float) (out_.value() * (dry_.value() * r[i] + w));
        }
    }

    std::vector<char> bit_ = std::vector<char> (4, 0);
    Slope write_, read_;
    dsp::Biquad keep_;
    std::array<dsp::Biquad, 2> in_;
    std::array<dsp::Svf, 2> low_;
    dsp::Lfo wave_;
    Glide time_, swing_, depth_, back_, dry_, out_, wet_, tone_;
    int at_ = 0;
    unsigned count_ = 0;
    double phase_ = 0, last_ = 0, heard_ = 0, echo_ = 0;
};
} // namespace

void addSeasickEcho (Registry& r)
{
    EffectInfo i;
    i.id = "texture.seasick-echo"; i.name = "Seasick Echo"; i.reference = "Champion Leccy The Woozy";
    i.note = "A one-bit delay whose clock is rocked by a wave: longer times get rougher, and every repeat bends again. Our own design after the published controls; the original's circuit is not known to us.";
    i.params = { percentParam ("sway", "Sway", 50.0), hertzParam ("tide", "Tide", 0.05, 12.0, 0.9, 0.4, true), timeParam ("hangover", "Hangover", 30.0, 700.0, 230.0), percentParam ("backwash", "Backwash", 42.0),
        percentParam ("cheer", "Cheer (Dry)", 65.0), decibelParam ("love", "Love (Volume)", -24.0, 12.0, 0.0), choiceParam ("wave", "Wave", { "Sine", "Triangle", "Square", "Random" }, 0), switchParam ("dregs", "Dregs", false),
        noteParam(), noteParam ("tidenote", "Tide Note") };
    addBlock<SeasickEcho> (r, i);
}
} // namespace mr::texture
