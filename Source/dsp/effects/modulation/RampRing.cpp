// A ring modulator that a held switch winds up: a carrier that switches four diodes, and
// an octave above the note.
#include "Movement.h"

namespace mr::modulation
{
namespace
{
using namespace movement;

class RampRing : public ModEffect
{
public:
    enum Param { hold, freq, rise, fall, ring, octave, direct, level };
    explicit RampRing (const EffectInfo& i) : ModEffect (i, 2) {}

private:
    static constexpr double kStart = 20.0;       // Hz of the carrier at the foot of the ramp

    void build() override
    {
        for (auto& s : side_)
        {
            s.over.setFactor (factor());
            for (auto& f : s.low) f.set (rate(), 1300.0, 0.7071);
        }
    }
    void clear() noexcept override { way_ = 0.0; asleep(); }
    void asleep() noexcept { carrier_.phase = 0.0; for (auto& s : side_) s.reset(); }
    void unlink() noexcept override { side_[1] = side_[0]; }
    void dials() noexcept override
    {
        // The ramp is S-shaped and passes 90 % at 0.804 of its length.
        up_ = 0.8042 / (value (rise) * fs()); down_ = 1.0 / (value (fall) * fs());
        top_ = std::log2 (60.0) + value (freq) / 100.0 * std::log2 (50.0); // 60 Hz to 3 kHz
        to (ring_, value (ring) / 100.0); to (octave_, value (octave) / 100.0); to (direct_, value (direct) / 100.0); to (level_, dsp::dbToGain (value (level)));
    }
    void frame (double& l, double& r) noexcept override
    {
        const bool was = way_ > 0.0;
        way_ = picked (hold) == 1 ? std::min (1.0, way_ + up_) : std::max (0.0, way_ - down_);
        const double ring = ring_.next(), octave = octave_.next(), direct = direct_.next(), level = level_.next();
        if (way_ <= 0.0) { if (was) asleep(); return; } // out of the way, to the last bit

        const double a = way_ * way_ * (3.0 - 2.0 * way_);
        const double dry = 1.0 + a * (level * direct - 1.0), rings = a * level * ring, sings = a * level * octave;
        carrier_.step = std::exp2 (std::log2 (kStart) + a * (top_ - std::log2 (kStart))) / rate();
        std::array<double, 2> c {};
        // Four diodes that a strong carrier throws over: its corners get steep, and a third, a fifth
        // and a seventh of it ring along, as far as they stay well below the top of the band.
        const double top = 0.25 * fs(), hz = carrier_.step * rate();
        const auto share = [&] (double n, double size) noexcept { return size * std::clamp (2.0 - n * hz / top, 0.0, 1.0); };
        const double third = share (3.0, 0.31), fifth = share (5.0, 0.16), seventh = share (7.0, 0.09);
        for (int k = 0; k < factor(); ++k)
        {
            const double p = carrier_.phase;
            c[(size_t) k] = sine (p) + third * sine (3.0 * p) + fifth * sine (5.0 * p) + seventh * sine (7.0 * p);
            carrier_.phase += carrier_.step; carrier_.phase -= std::floor (carrier_.phase);
        }
        const auto run = [&] (Side& s, double x) noexcept
        {
            size_t k = 0;
            return dry * x + s.over.process (x, [&] (double v) noexcept
            {
                // The octave squares the signal together with its copy a quarter cycle away and
                // divides by their size: twice the angle, the same level, nothing constant.
                const Quadrature::Pair p = s.pair.process (s.low[1].process (s.low[0].process (v).low).low);
                const double size = std::sqrt (p.i * p.i + p.q * p.q) + 1.0e-9;
                return rings * v * c[k++] + sings * (p.i * p.i - p.q * p.q) / size;
            });
        };
        l = run (side_[0], l);
        r = linked() ? l : run (side_[1], r);
    }

    struct Side
    {
        void reset() noexcept { over.reset(); for (auto& f : low) f.reset(); pair.reset(); }
        dsp::Oversampler over;
        std::array<dsp::Svf, 2> low;
        Quadrature pair;
    };
    std::array<Side, 2> side_;
    struct { double phase = 0.0, step = 0.0; } carrier_;
    Ramp ring_, octave_, direct_, level_;
    double way_ = 0.0, up_ = 0.0, down_ = 0.0, top_ = 8.7;
};
} // namespace

void addRampRing (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.ramp-ring";
    i.name = "Ramp Ring";
    i.method = Method::behavioural;
    i.note = "Follows the published control list. While Hold is on, the carrier climbs from 20 Hz to its frequency (60 Hz to 3 kHz) and the levels with it; Rise Time is the way to 90 %, Fall Time the way back to the untouched input. "
             "The multiplier is a ring of diodes in outline: the carrier switches it and brings its odd partials along. S-shaped ramp, range and the octave method are our choice: the octave is exact for single notes and rough for chords. Level is an addition.";
    i.params = {
        toggle ("hold", "Hold", true),
        percent ("freq", "Frequency", 50.0f),
        dial ("rise", "Rise Time", Unit::seconds, 0.02f, 5.0f, 0.8f, 0.246f, true),
        dial ("fall", "Fall Time", Unit::seconds, 0.02f, 5.0f, 0.5f, 0.246f, true),
        percent ("ring", "Ring Level", 100.0f),
        percent ("octave", "Octave Level", 45.0f),
        percent ("direct", "Direct Mix", 35.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
    };
    addBlock<RampRing> (r, i);
}
} // namespace mr::modulation
