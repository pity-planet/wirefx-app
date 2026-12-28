// Echoes cut into slices, each slice played at another speed from where it was cut. What
// comes back is cut again, so every repeat stands one interval further away. The slices of
// the right side begin in the middle of those on the left.
#include "Stage.h"

namespace mr::delay
{
namespace
{
class FrostSlices : public EchoBlock
{
public:
    enum Param { time, feedback, mix, interval, slice, blend, smear, highcut, modrate, moddepth, note, level };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note) + 0.1, share (feedback)); }

private:
    struct Slice { double at = 0.0, turn = 1.0; };  // place behind the pen, share of its life
    struct Side
    {
        Line raw, thin;                             // as it came, and without what a fast reader would fold
        Steep edge;
        FadeTap tap;
        std::array<Slice, 2> cut;
        std::array<Line, 2> glass;
        Cut high { Cut::Kind::high };
        double next = 0.0;
        int turn = 0;
    };

    void setup() override
    {
        const double fs = sampleRate();
        constexpr double ms[2][2] { { 11.3, 23.9 }, { 13.7, 20.3 } };
        for (size_t c = 0; c < 2; ++c)
        {
            auto& s = side_[c];
            s.raw.prepare (3.6 * fs); s.thin.prepare (3.6 * fs); s.tap.prepare (fs); s.high.prepare (fs);
            for (size_t k = 0; k < 2; ++k) { glass_[c][k] = (int) std::lround (0.001 * ms[c][k] * fs); s.glass[k].prepare (glass_[c][k] + 64.0); }
        }
        for (auto* g : { &fb_, &blend_, &smear_ }) g->prepare (fs, 20.0);
        sweep_.prepare (fs); balance_.prepare (fs); wander_.prepare (fs); wander_.setShape (dsp::Lfo::Shape::drift);
    }
    void clear() noexcept override
    {
        for (size_t c = 0; c < 2; ++c)
        {
            auto& s = side_[c];
            s.raw.clear(); s.thin.clear(); s.edge.clear(); s.high.clear(); s.cut.fill ({}); s.turn = 0;
            for (auto& g : s.glass) g.clear();
            s.next = c == 0 ? 0.0 : 0.5;
        }
        sweep_.clear(); wander_.reset();
    }
    void update (bool now) noexcept override
    {
        constexpr double steps[9] { -12.0, -5.0, -0.18, 0.18, 5.0, 7.0, 12.0, 19.0, 24.0 }, seconds[3] { 0.065, 0.150, 0.320 };
        const double fs = sampleRate();
        delay_ = 0.001 * timeMs (time, note) * fs;
        speed_ = std::exp2 (steps[choice (interval)] / 12.0);
        length_ = seconds[choice (slice)] * fs;
        for (auto& s : side_) { s.edge.set (fs, std::min (0.42 * fs / std::max (1.0, speed_), 17000.0)); s.tap.to (std::max (delay_ - 1.0, (double) Line::kNearest), now); s.high.set (value (highcut), ! atMax (highcut), now); }
        fb_.to (share (feedback), now); blend_.to (share (blend), now); smear_.to (0.68 * share (smear), now);
        sweep_.set (value (modrate), 0.0022 * share (moddepth) * fs, now); wander_.setRate (1.7 * value (modrate));
        balance_.set (share (mix), value (level), now);
    }
    void begin (Side& s) noexcept
    {
        s.turn ^= 1;
        // A fast slice starts so far back that it ends where the plain echo is; a slow one starts there.
        const double all = (1.0 + kLap) * length_, start = std::max (delay_ - 0.02 * sampleRate(), 0.0) + std::max (0.0, speed_ - 1.0) * all;
        s.cut[(size_t) s.turn] = { std::max (start, Line::kNearest + 110.0 + std::max (0.0, speed_ - 1.0) * all), 0.0 };
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double pace = 1.0 / length_, life = pace / (1.0 + kLap), rise = (1.0 + kLap) / kLap, drift = 1.0 - speed_;
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), b = blend_.next(), g = smear_.next();
            sweep_.next(); balance_.next();
            const double even = 1.0 / std::sqrt ((1.0 - b) * (1.0 - b) + b * b); // the two parts do not add up in step
            const double loose = 0.4 * sweep_.depth() * wander_.next();
            for (size_t c = 0; c < 2; ++c)
            {
                auto& s = side_[c];
                float& x = c == 0 ? l[i] : r[i];
                if ((s.next -= pace) <= 0.0) { s.next += 1.0; begin (s); }
                const double sway = c == 0 ? sweep_.sine() + loose : sweep_.sine (0.37) - loose;
                double ice = 0.0;
                for (auto& q : s.cut)
                {
                    if (q.turn >= 1.0) continue;
                    const double up = std::min (1.0, q.turn * rise), down = std::min (1.0, (1.0 - q.turn) * rise), w = std::min (up, down);
                    ice += std::sin (0.5 * kPi * w * w * (3.0 - 2.0 * w)) * s.thin.read (q.at + sway); // equal power, the pieces have nothing in common
                    q.at += drift; q.turn += life;
                }
                if (g > 0.0) for (size_t k = 0; k < 2; ++k)   // a thin sheet of glass over the slices
                {
                    const double d = s.glass[k].at (glass_[c][k] - 1), v = ice - g * d;
                    s.glass[k].write (v); ice = d + g * v;
                }
                const double w = s.high.process ((1.0 - b) * s.tap.read (s.raw) + b * ice), in = x + loopLimit (fb * w);
                s.raw.write (in); s.thin.write (s.edge.process (in));
                x = (float) (balance_.dry.value() * x + even * balance_.wet.value() * w);
            }
        }
    }

    static constexpr double kLap = 0.22;            // of a slice, in which it hands over to the next
    std::array<Side, 2> side_;
    std::array<std::array<int, 2>, 2> glass_ {};
    Glide fb_, blend_, smear_;
    Sweep sweep_;
    dsp::Lfo wander_;
    Balance balance_;
    double delay_ = 20000.0, speed_ = 2.0, length_ = 7000.0;
};
} // namespace

void addFrostSlices (Registry& r)
{
    EffectInfo i;
    i.id = "delay.frost"; i.name = "Frost Slices";
    i.reference = "Strymon TimeLine (Ice)";
    i.note = "Cuts the echo into slices and plays them back an interval away, and again an interval further on every repeat. Our own design after the published controls and behavior; "
             "slice lengths and the glassy smear are our choice.";
    i.params = {
        timeParam ("time", "Time", 60.0, 2000.0, 420.0), feedbackParam (50.0), mixParam (46.0),
        choiceParam ("interval", "Interval", { "Octave Down", "Fourth Down", "Detune Down", "Detune Up", "Fourth", "Fifth", "Octave", "Octave + Fifth", "Two Octaves" }, 6),
        choiceParam ("slice", "Slice", { "Short", "Medium", "Long" }, 1), percentParam ("blend", "Blend", 65.0), percentParam ("smear", "Smear", 45.0), highCutParam (9000.0),
        modRateParam(), modDepthParam (25.0), noteParam(), levelParam(),
    };
    addBlock<FrostSlices> (r, i);
}
} // namespace mr::delay
