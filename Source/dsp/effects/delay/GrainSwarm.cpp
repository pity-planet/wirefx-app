// A swarm of grains. Up to fourteen pieces of the last seconds sound at once, each with its
// own place between the speakers, its own direction and an interval that fits the note.
#include "Lines.h"

namespace mr::delay
{
namespace
{
class GrainSwarm : public EchoBlock
{
public:
    enum Param { time, chop, density, mode, amount, feedback, mix, pitch, reverse, spread, note, choppednote, highcut, level };
    enum Mode { thin, wave, scatter, intervals, backwards };
    static constexpr int kGrains = 14, kPoints = 16;
    static constexpr double kLongest = 2.0, kLongestChop = 0.5;
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * (timeMs (time, note) + 2.0 * timeMs (chop, choppednote)), share (feedback)); }

private:
    struct Grain { double place = 0.0, speed = 1.0, at = 1.0, slope = 0.0; float left = 0.0f, right = 0.0f; bool alive = false, dull = false; };

    void setup() override
    {
        const double fs = sampleRate();
        Kernel<kPoints>::get();
        size_t n = 1024; while ((double) n < (2.0 * kLongest + 4.0 * kLongestChop) * fs) n <<= 1; // backwards and at twice the speed a grain reaches far
        for (auto& m : memory_) m.assign (n + kPoints, 0.0f);
        mask_ = n - 1;
        for (auto& e : edge_) e.set (fs, 0.21 * fs, kButterworth);
        fb_.prepare (fs, 15.0); norm_.prepare (fs, 60.0); balance_.prepare (fs); high_.prepare (fs); floor_.set (fs, 45.0);
    }
    void clear() noexcept override
    {
        for (auto& m : memory_) std::fill (m.begin(), m.end(), 0.0f);
        for (auto& e : edge_) e.reset();
        for (auto& g : grain_) g.alive = false;
        dice_ = dsp::Noise (0x6F4A7C15u); high_.clear(); floor_.reset(); pen_ = 0; wait_ = 0.0; turn_ = 0.0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        delay_ = 0.001 * timeMs (time, note) * fs; length_ = std::max (0.001 * timeMs (chop, choppednote) * fs, 32.0);
        over_ = 1.6 + 9.4 * share (density) * share (density) + 1.0 * share (density);  // grains that sound together
        mode_ = choice (mode); amount_ = share (amount);
        // Neighbors that read the same place add up in step, scattered ones only in power.
        const double apart = mode_ == scatter || mode_ == intervals ? std::min (1.0, 2.0 * amount_) : 0.25;
        norm_.to (dsp::lerp (2.0 / over_, 1.55 / std::sqrt (over_), apart) * (mode_ == thin ? 1.0 + 0.6 * amount_ : 1.0), now);
        fb_.to (share (feedback), now); balance_.set (share (mix), value (level), now);
        high_.set (value (highcut), ! atMax (highcut), now);
    }
    double chance() noexcept { return 0.5 + 0.5 * dice_.next(); }

    void begin() noexcept
    {
        const double fs = sampleRate(), a = chance(), b = chance(), c = chance(), d = chance(), e = chance(); // always five, so that a knob does not deal anew
        Grain* g = nullptr;
        for (auto& k : grain_) if (! k.alive) { g = &k; break; }
        if (g == nullptr || (mode_ == thin && a < 0.85 * amount_)) return;
        double semis = value (pitch), back = delay_ + 0.004 * fs * (2.0 * b - 1.0), size = length_ * (0.85 + 0.3 * d);
        if (mode_ == wave)    back *= 1.0 - 0.45 * amount_ * (1.0 + std::sin (2.0 * kPi * turn_));
        if (mode_ == scatter) back *= 1.0 - 0.92 * amount_ * b;
        if (mode_ == intervals && a < amount_)
        {
            constexpr double steps[6] { 12.0, 7.0, -12.0, 12.0, 5.0, 19.0 };
            semis += steps[std::min (5, (int) (c * 6.0))];
        }
        const bool turned = mode_ == backwards ? c < amount_ || amount_ > 0.999 : c < share (reverse);
        g->speed = std::exp2 (std::clamp (semis, -12.0, 12.0) / 12.0);
        g->dull = g->speed > 1.06;
        // It begins so far back that its middle lies at the wanted place and it never meets the pen.
        double start;
        if (turned) { g->speed = -g->speed; start = std::max (back - 0.5 * size, kPoints + 0.0); }
        else start = std::max (back + 0.5 * (g->speed - 1.0) * size, kPoints + std::max (0.0, g->speed - 1.0) * size);
        g->place = (double) pen_ - std::min (start, (double) mask_ - 2.2 * size - 64.0);
        g->at = 0.0; g->slope = 1.0 / size;
        const double pan = share (spread) * (2.0 * e - 1.0), turn = 0.25 * kPi * (1.0 + pan);
        g->left = (float) (std::sqrt (2.0) * std::cos (turn)); g->right = (float) (std::sqrt (2.0) * std::sin (turn));
        g->alive = true;
    }
    void store (std::vector<float>& m, double x) const noexcept
    {
        const size_t at = (size_t) pen_ & mask_;
        m[at] = (float) x;
        if (at < kPoints) m[mask_ + 1 + at] = (float) x;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), pace = (0.05 + 1.2 * amount_) / fs;
        const auto& kernel = Kernel<kPoints>::get();
        for (int i = 0; i < n; ++i)
        {
            turn_ += pace; if (turn_ >= 1.0) turn_ -= 1.0;
            if (--wait_ <= 0.0) { begin(); wait_ += std::max (8.0, length_ / over_ * (0.7 + 0.6 * chance())); if (wait_ < 1.0) wait_ = 1.0; }
            double left = 0.0, right = 0.0, sum = 0.0;
            for (auto& g : grain_)
            {
                if (! g.alive) continue;
                const double whole = std::floor (g.place), part = g.place - whole;
                const float* m = memory_[g.dull ? 1 : 0].data() + (((size_t) (int64_t) whole + 1 - kPoints / 2) & mask_);
                const double bow = 4.0 * g.at * (1.0 - g.at), v = bow * bow * kernel.read (m, 1.0 - part);
                sum += v; left += g.left * v; right += g.right * v;
                g.place += g.speed; g.at += g.slope;
                if (g.at >= 1.0) g.alive = false;
            }
            const double even = norm_.next();
            const double back = floor_.high (high_.process (even * sum));
            const double fresh = 0.5 * ((double) l[i] + r[i]) + loopLimit (fb_.next() * back);
            ++pen_;
            store (memory_[0], fresh); store (memory_[1], edge_[1].process (edge_[0].process (fresh).low).low);
            balance_.next();
            l[i] = (float) (balance_.dry.value() * l[i] + balance_.wet.value() * even * left);
            r[i] = (float) (balance_.dry.value() * r[i] + balance_.wet.value() * even * right);
        }
    }

    std::array<std::vector<float>, 2> memory_;      // as it came, and without what twice the speed would fold
    std::array<dsp::Svf, 2> edge_;
    std::array<Grain, kGrains> grain_ {};
    dsp::Noise dice_;
    dsp::OnePole floor_;
    Cut high_ { Cut::Kind::high };
    Glide fb_, norm_;
    Balance balance_;
    size_t mask_ = 1023;
    int64_t pen_ = 0;
    int mode_ = 0;
    double delay_ = 20000.0, length_ = 4000.0, over_ = 4.0, amount_ = 0.5, wait_ = 0.0, turn_ = 0.0;
};
} // namespace

void addGrainSwarm (Registry& r)
{
    EffectInfo i;
    i.id = "delay.swarm"; i.name = "Grain Swarm";
    i.reference = "Red Panda Particle V2";
    i.note = "Up to fourteen grains at once from the last seconds of playing, spread between the speakers, thinned, scattered, turned round or moved to fifths and octaves. "
             "Our own design after the published modes and controls; Grain Drift is the plainer one with two grains that hand over to each other.";
    i.params = {
        timeParam ("time", "Time", 20.0, 2000.0, 380.0), timeParam ("chop", "Chop", 15.0, 500.0, 160.0), percentParam ("density", "Density", 45.0),
        choiceParam ("mode", "Delay Mode", { "Density", "LFO", "Random", "Random Pitch", "Reverse" }, 3), percentParam ("amount", "Param", 45.0), feedbackParam (45.0), mixParam (45.0),
        { "pitch", "Pitch", Unit::semitones, -12.0f, 12.0f, 0.0f }, percentParam ("reverse", "Reverse Chance", 15.0), percentParam ("spread", "Spread", 85.0), noteParam(), noteParam ("choppednote", "Chop Note"),
        highCutParam (9000.0), levelParam(),
    };
    addBlock<GrainSwarm> (r, i);
}
} // namespace mr::delay
