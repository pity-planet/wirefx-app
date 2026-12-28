// A compressor that knows no mercy feeds a cheap voice recorder: a row of analog cells filled
// eight thousand times a second. A second hand turns the read-out clock, so the wave chosen is the
// wave of the pitch, and a square one trills between two notes. Compressed and recorded are blended.
#include "Parts.h"

namespace mr::texture
{
namespace
{
class SqueezedCylinder : public EchoBlock
{
public:
    enum Param { blend, speed, depth, tone, level, wave, squeeze, note };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return 0.1; }
    int numReadouts() const noexcept override             { return 1; }
    const char* readoutName (int) const noexcept override { return "Gain reduction"; }
    float readout (int) const noexcept override           { return shown_.load (std::memory_order_relaxed); }

private:
    static constexpr double kClock = 8000.0, kSwing = 0.013, kBase = 0.0155; // Hz, seconds
    static constexpr int kCells = 512;

    void setup() override
    {
        const double fs = sampleRate();
        in_[0].lowpass (fs, 3300.0, 0.5412); in_[1].lowpass (fs, 3300.0, 1.3066); low_.highpass (fs, 190.0, 0.8); honk_.peak (fs, 1150.0, 0.9, 5.0);
        smooth_[0].lowpass (fs, 3000.0, 0.5412); smooth_[1].lowpass (fs, 3000.0, 1.3066);
        for (auto* g : { &one_, &two_, &out_, &amount_, &tone_ }) g->prepare (fs, 20.0);
        for (auto& g : shape_) g.prepare (fs, 20.0);
        depth_.prepare (fs, 60.0); rate_.prepare (fs, 60.0);
        round_ = pole (70.0, fs); fall_ = std::exp (-1.0 / (0.012 * fs)); down_ = pole (90.0, fs); up_ = pole (1.1, fs);
    }
    void clear() noexcept override
    {
        for (auto& b : in_) b.reset();
        for (auto& b : smooth_) b.reset();
        low_.reset(); honk_.reset(); dark_.reset(); cell_.fill (0.0f); noise_ = dsp::Noise (0x85EBCA6Bu);
        written_ = 0; clock_ = phase_ = place_ = last_ = peak_ = 0.0; db_ = 0.0; count_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double b = share (blend), hz = noteHz (choice (note), value (speed), bpm(), 0.1, 10.0);
        one_.to (std::sqrt (1.0 - b), now); two_.to (std::sqrt (b), now);
        rate_.to (hz, now); depth_.to (0.075 * std::pow (share (depth), 1.4), now);
        for (int i = 0; i < 3; ++i) shape_[(size_t) i].to (i == choice (wave) ? 1.0 : 0.0, now);
        amount_.to (share (squeeze), now); tone_.to (std::log2 (between (500.0, 5200.0, 0.1 * value (tone))), now); out_.to (dsp::dbToGain (value (level)), now);
        if (now) color();
    }
    void color() noexcept { const double f = std::exp2 (tone_.value()); dark_.set (sampleRate(), f, 0.8); }
    // The lag that makes the pitch follow a sine, a triangle or a square: the integral of each.
    static double sine (double p) noexcept     { return -std::cos (2.0 * kPi * p) / (2.0 * kPi); }
    static double triangle (double p) noexcept { p = wrap (p + 0.25); return p < 0.5 ? 2.0 * p * p - p : 3.0 * p - 2.0 * p * p - 1.0; }
    static double square (double p) noexcept   { return (p < 0.5 ? p : 1.0 - p) - 0.25; }

    double cell (int64_t i) const noexcept { return cell_[(size_t) (i & (kCells - 1))]; }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            for (auto* g : { &one_, &two_, &out_, &amount_, &tone_, &depth_, &rate_ }) g->next();
            for (auto& g : shape_) g.next();
            if ((++count_ & 15) == 0 && tone_.moving()) color();
            // It listens to its own output and works in decibels: any note ends at the same level.
            const double x = 0.5 * ((double) l[i] + r[i]), pressed = x * dsp::dbToGain (db_);
            peak_ = std::max (std::abs (pressed), peak_ * fall_);
            const double over = dsp::gainToDb (peak_ / 0.23);
            db_ += over > 0.0 ? -down_ * over : up_ * std::min (24.0, -over);
            db_ = std::clamp (db_, -34.0, 42.0 * amount_.value());
            const double hard = 0.7 * soft (pressed / 0.7);

            // Recording: band, then one cell per tick, in 256 steps of a curved scale.
            const double y = low_.process (in_[1].process (in_[0].process (hard)));
            clock_ += kClock / fs;
            if (clock_ >= 1.0)
            {
                clock_ -= 1.0;
                const double t = clock_ * fs / kClock, v = std::clamp (y + (last_ - y) * std::min (1.0, t), -1.0, 1.0);
                const double bent = std::copysign (std::sqrt (std::abs (v)), v), step = std::floor (bent * 60.0 + 0.5 + 0.35 * noise_.next()) / 60.0;
                cell_[(size_t) (++written_ & (kCells - 1))] = (float) (step * std::abs (step));
            }
            last_ = y;
            // Playing: the place moves with the wave, and the cells are heard as steps, half smoothed.
            const double hz = rate_.value();
            phase_ = wrap (phase_ + hz / fs);
            const double path = shape_[0].value() * sine (phase_) + shape_[1].value() * 1.25 * triangle (phase_) + shape_[2].value() * 0.55 * square (phase_);
            place_ += round_ * (std::min (kSwing / 0.17, depth_.value() / hz) * path - place_);
            const double at = (double) written_ + clock_ - kClock * (kBase + std::clamp (place_, -kSwing, kSwing));
            const auto whole = (int64_t) std::floor (at); const double f = at - (double) whole;
            const double step = cell (whole), line = step + f * (cell (whole + 1) - step);
            double w = smooth_[1].process (smooth_[0].process (0.35 * step + 0.65 * line));
            w = dark_.process (honk_.process (w)).low;
            const double out = kMake * out_.value() * (one_.value() * hard + 1.15 * two_.value() * w);
            l[i] = r[i] = (float) out;
        }
        shown_.store ((float) std::max (0.0, 42.0 * amount_.value() - db_), std::memory_order_relaxed);      // against the gain it has in silence
    }

    static constexpr double kMake = 0.85;
    std::array<dsp::Biquad, 2> in_, smooth_;
    dsp::Biquad low_, honk_;
    dsp::Svf dark_;
    std::array<float, kCells> cell_ {};
    std::array<Glide, 3> shape_;
    Glide one_, two_, out_, amount_, tone_, depth_, rate_;
    dsp::Noise noise_;
    int64_t written_ = 0;
    double clock_ = 0, phase_ = 0, place_ = 0, last_ = 0, peak_ = 0, db_ = 0, round_ = 0, fall_ = 0, down_ = 0, up_ = 0;
    unsigned count_ = 0;
    std::atomic<float> shown_ { 0.0f };
};
} // namespace

void addSqueezedCylinder (Registry& r)
{
    EffectInfo i;
    i.id = "texture.squeezed-cylinder"; i.name = "Squeezed Cylinder"; i.reference = "ZVEX Instant Lo-Fi Junky";
    i.note = "Extreme compression blended with the wavering playback of a small voice recorder; between the two lies a chorus. Our own design after the published behaviour. Mono, like the original.";
    i.params = { percentParam ("blend", "Comp / Lo-Fi", 66.0), hertzParam ("speed", "Speed", 0.1, 10.0, 1.1, 0.4, true), percentParam ("depth", "Depth", 55.0), { "tone", "Tone", Unit::none, 0.0f, 10.0f, 6.5f },
        decibelParam ("level", "Volume", -24.0, 12.0, 4.0), choiceParam ("wave", "Wave", { "Sine", "Triangle", "Square" }, 1), percentParam ("squeeze", "Squeeze", 100.0), noteParam() };
    addBlock<SqueezedCylinder> (r, i);
}
} // namespace mr::texture
