// Scatter Cave: a swarm of short echoes instead of a room.
//
//   in -> (+) -> all-passes -> twelve lines -> rotations between neighbours -+-> out
//          ^                       ^------------------------------------------+
//          +--------- limiter <- sides crossed <- Reflect <-------------------+
//
// Drag pulls all echoes apart or together while they sound, so their pitch bends and the
// cluster breaks up. The rotations keep the energy, so Length alone decides how long the
// swarm lives; Reflect sends the whole cluster through once more and, near its end,
// starts to sing by itself. The limiter in that path keeps it in bounds.
#include "Extras.h"
#include "Networks.h"
#include "Parts.h"
#include "Sections.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class ScatterCave : public ReverbBlock
{
public:
    enum { lengthP, diffuseP, dampenP, dragP, reflectP, mixP, stepsP, slewP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr int kVoices = 12;
    static constexpr double kMs[kVoices] { 17.9, 23.3, 29.7, 37.1, 44.9, 53.9, 64.3, 75.7, 87.1, 99.7, 112.3, 127.9 };
    static constexpr double kApart[kVoices] { 0.13, -0.21, 0.31, -0.09, -0.33, 0.24, 0.05, -0.27, 0.35, -0.15, 0.19, -0.05 };
    static constexpr double kLeast = 0.35, kMost = 5.0;       // Drag, as a factor on the times above

protected:
    void build() override
    {
        lines_.prepare ((int) (0.001 * kMs[kVoices - 1] * kMost * 1.4 * fs_) + 64);
        lines_.allMoving();
        for (int i = 0; i < kVoices; ++i) lines_.aim (i, kBase);
        lines_.arrive();
        const int place[3][2] { { 113, 127 }, { 239, 211 }, { 401, 433 } };
        Primes primes;
        for (size_t k = 0; k < 3; ++k)
        {
            entry_[k].prepare (fs_, (int) (0.012 * fs_) + 64, false);
            for (int c = 0; c < 2; ++c) entry_[k].delay.aim (c, primes.take (place[k][c] / 48000.0 * fs_));
            entry_[k].delay.arrive();
        }
        drift_.prepare (fs_, 0xCA7Eu); drift_.pace (0.9);
        for (auto* g : { &length_, &dampen_, &angle_, &reflect_ }) g->prepare (fs_, 40.0);
        for (auto& c : thin_) c.set (fs_, 70.0);
    }
    void clear() noexcept override
    {
        lines_.reset(); drift_.reset(); thin_[0].clear(); thin_[1].clear();
        for (auto& a : entry_) a.reset();
        for (float& d : damped_) d = 0.0f;
        round_[0] = round_[1] = 0.0f;
    }
    void settings (bool now) noexcept override
    {
        mix (value (mixP), LineSection::gain (value (levelP)));
        for (auto& a : entry_) { a.gain ((float) (0.0072 * value (diffuseP))); if (now) a.snap(); }
        angle_.set (0.12 + 0.0065 * value (diffuseP));
        length_.set (std::log (value (lengthP)));
        dampen_.set (std::log (16000.0 * std::pow (0.05, 0.01 * value (dampenP))));
        const double x = 0.01 * value (reflectP);
        reflect_.set (0.22 * x + 0.75 * std::pow (x, 8.0));
        // Drag, free or held at octaves, or at octaves and fifths, of the middle.
        double o = std::log2 (kLeast) + (std::log2 (kMost) - std::log2 (kLeast)) * 0.01 * value (dragP);
        if (choice (stepsP) == 1) { const double w = std::floor (o), f = o - w; o = w + (f < 0.29 ? 0.0 : (f < 0.79 ? 7.0 / 12.0 : 1.0)); }
        if (choice (stepsP) == 2) o = std::round (o);
        goal_ = o; far_ = 0.01 * value (dragP);
        follow_ = 1.0 - std::exp (-kGrid / (0.001 * value (slewP) * fs_));
        if (now) { for (auto* g : { &length_, &dampen_, &angle_, &reflect_ }) g->snap(); drag_ = goal_; spread_ = far_; place (true); }

        const double scale = std::exp2 (goal_), t = 0.001 * kMs[6] * scale, last = std::max (value (lengthP), 3.0 * t), pass = std::pow (10.0, -3.0 * t / last);
        const double hz = std::exp ((double) dampen_.goal()), a = std::exp (-2.0 * kPi * hz / fs_);
        for (int b = 0; b < kBands; ++b)
        {
            const double lp = (1.0 - a) / std::sqrt (1.0 - 2.0 * a * std::cos (2.0 * kPi * kBandHz[b] / fs_) + a * a);
            show (b, -3.0 * t / std::log10 (pass * lp));
        }
        trails (isOn (trailsP), x > 0.75 ? kNever : (value (lengthP) + 0.4 * scale) * (1.0 + 3.0 * x) + 0.2);
    }
    void tick() noexcept override
    {
        for (auto& a : entry_) a.tick();
        for (auto* g : { &length_, &dampen_, &angle_, &reflect_ }) g->tick();
        drift_.tick();
        drag_ += follow_ * (goal_ - drag_); spread_ += follow_ * (far_ - spread_);
        place (false);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float again = reflect_.next() * even_, turn = angle_.next();
            // Rational sine and cosine: they fit each other exactly, so nothing grows.
            const float h = 0.5f * turn, k = 1.0f / (1.0f + h * h), c = (1.0f - h * h) * k, s = 2.0f * h * k;
            alignas (32) float x[2] { l[i] + limit (thin_[0].high (0, again * round_[1])), r[i] + limit (thin_[0].high (1, again * round_[0])) };
            for (auto& a : entry_) a.process (x, 0.0f);
            alignas (32) float in[16] {}, v[16] {};
            spreadIn<kVoices> (in, x[0], x[1]);
            lines_.read (v, 0.0f);
            float left, right;
            spreadOut<kVoices> (v, left, right);
            for (int j = 0; j < kVoices; ++j) { damped_[j] = settled (damped_[j] + soft_ * (v[j] - damped_[j])); v[j] = loss_[j] * damped_[j]; }
            for (int j = 0; j < kVoices; j += 2)     { const float a = v[j], b = v[j + 1]; v[j] = c * a - s * b; v[j + 1] = s * a + c * b; }
            for (int j = 1; j < kVoices - 1; j += 2) { const float a = v[j], b = v[j + 1]; v[j] = c * a - s * b; v[j + 1] = s * a + c * b; }
            const float first = v[0];
            for (int j = 0; j + 1 < kVoices; ++j) v[j] = v[j + 1] + in[j];
            v[kVoices - 1] = in[kVoices - 1] - first;
            lines_.write (v);
            round_[0] = left; round_[1] = right;
            outL[i] = thin_[1].high (0, left); outR[i] = thin_[1].high (1, right);
        }
    }

private:
    static constexpr int kBase = 8;                       // samples; the rest of a time is an offset that glides
    static constexpr float kFull = 0.6f;
    static float limit (float x) noexcept { return kFull * std::tanh (x / kFull); }
    void place (bool now) noexcept
    {
        const double scale = std::exp2 (drag_), last = std::exp ((double) length_.end());
        double energy = 0.0;
        for (int i = 0; i < kVoices; ++i)
        {
            const double t = 0.001 * kMs[i] * scale * (1.0 + 0.9 * spread_ * kApart[i]) + 0.0004 * (1.0 + 4.0 * spread_) * (1.0 + drift_.at (i));
            double to = std::max (t * fs_ - kBase, 0.0);
            if (now) lines_.swayNow (i, (float) to);
            else
            {
                const double at = lines_.offset (i);      // no echo is pulled faster than two octaves up or to a stop
                to = std::clamp (to, at - 2.5 * kGrid, at + 0.8 * kGrid);
                lines_.sway (i, (float) to);
            }
            const double g = std::pow (10.0, -3.0 * (to + kBase) / (fs_ * std::max (last, 0.05)));
            loss_[i] = (float) g; energy += (1.0 - g * g) / kVoices;
        }
        soft_ = (float) (1.0 - std::exp (-2.0 * kPi * std::exp ((double) dampen_.end()) / fs_));
        even_ = (float) std::sqrt (energy);
        trim (kGain * std::pow (energy, 0.32));
    }
    static constexpr double kGain = 1.5;
    DelayBank<kVoices> lines_;
    std::array<AllpassBank<2>, 3> entry_;
    std::array<Corner, 2> thin_;
    Drift<kVoices> drift_;
    Glide length_, dampen_, angle_, reflect_;
    double goal_ = 0.0, drag_ = 0.0, far_ = 0.5, spread_ = 0.5, follow_ = 1.0;
    float loss_[kVoices] {}, damped_[kVoices] {}, round_[2] {}, soft_ = 1.0f, even_ = 1.0f;
};
} // namespace

void addScatterCave (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.scatter-cave"; i.name = "Scatter Cave"; i.reference = "EarthQuaker Devices Afterneath";
    i.note = "A swarm of short echoes that Drag pulls apart and bends while they sound, and that Reflect feeds back until it sings by itself. Our own design after the published controls; Drag Steps holds Drag at octaves or fifths.";
    i.params = { logParam ("length", "Length", Unit::seconds, 0.2f, 20, 3.5f), percent ("diffuse", "Diffuse", 55), percent ("dampen", "Dampen", 35), percent ("drag", "Drag", 50), percent ("reflect", "Reflect", 35), knob::mix (37),
                 choices ("steps", "Drag Steps", { "Smooth", "Fifths", "Octaves" }, 0), logParam ("slew", "Slew", Unit::milliseconds, 30, 2000, 220), levelDb(), knob::trails() };
    addBlock<ScatterCave> (r, i);
}
} // namespace mr::reverb
