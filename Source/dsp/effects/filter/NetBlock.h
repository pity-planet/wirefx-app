#pragma once
// A block that is one netlist per side, in volts, oversampled.

#include "../../core/CircuitEffect.h"       // kFullScaleVolts
#include "FilterBlock.h"
#include "Network.h"

namespace mr::filter
{
class NetBlock : public FilterBlock
{
public:
    NetBlock (const EffectInfo& info, int oversampling) : FilterBlock (info, oversampling) {}

    bool solved() const noexcept                 { return side_[0].net.ready() && side_[1].net.ready(); }
    const SolveStats& solveStats() const noexcept { return side_[0].net.stats(); }

protected:
    // The circuit: one input, output 0 is what is heard.
    virtual void describe (Netlist&) = 0;
    // Controls to resistances. Called for every sample while something moves, so that a
    // thrown treadle does not leave audible steps, else once per control tick; t runs to 1
    // through the tick, for between(). Setting a value that has not changed costs nothing.
    virtual void adjust (Network&, double t) noexcept = 0;
    virtual bool restless() const noexcept { return false; } // true: moves without any control being turned
    // Samples between two calls while something moves: 1, 2, 4, 8 or 16. A move costs about
    // 0.3 us with two movable resistors and 3 us with twenty.
    virtual int pace() const noexcept { return 1; }

    void start() override
    {
        for (auto& s : side_)
        {
            Netlist list;
            describe (list);
            s.net.prepare (list, rate() * oversampling());
            s.over.setFactor (oversampling());
        }
    }
    void clear() noexcept override { for (auto& s : side_) { s.net.reset(); s.over.reset(); } }
    void control() noexcept override {}
    void follow() noexcept override { side_[1] = side_[0]; } // same circuit, same sizes: does not allocate
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        const bool moving = turning() || restless();
        const int every = moving ? pace() : kTick;
        for (int i = 0; i < n; ++i)
        {
            if ((place() + i) % every == 0) adjust (s.net, (double) (place() + i + every) / kTick);
            out[i] = s.over.process (in[i] * kFullScaleVolts, [&s] (double v) { return s.net.process (v); }) / kFullScaleVolts;
        }
    }

    Network& net (int side) noexcept { return side_[(size_t) side].net; }

private:
    struct Side { Network net; dsp::Oversampler over; };
    std::array<Side, 2> side_;
};
} // namespace mr::filter
