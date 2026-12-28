// A clean boost solved from its values, followed by two shelves and a soft sustainer.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class FrontPush final : public DynBlock
{
public:
    enum Param { drive, bass, comp, treble, output };
    explicit FrontPush (const EffectInfo& info) : DynBlock (info) {}
    double tailSeconds() const noexcept override { return 0.25; }   // coupling capacitors

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const int factor = factorFor (fs, 4);
        rate_ = fs * factor;
        for (auto& s : sides_) { s.over.setFactor (factor); s.follower.prepare (fs); s.follower.setTimes (4.0, 600.0); s.middle.set (fs, 650.0, 0.9); }
        // Output coupling into 470 ohm and 10k.
        Net<3, 1, 1, 1, 1> n;
        n.source (1, 0); n.c (1, 2, 15.0e-6); n.r (2, 3, 470.0); n.r (3, 0, 10.0e3); n.out (0, 3);
        Net<3, 1, 1, 1, 1>::Model m {};
        n.reduce (rate_, m);
        for (auto& s : sides_) s.coupling = m;
        for (auto* g : { &drive_, &bass_, &treble_ }) g->prepare (fs / kStep, 12.0);
        for (auto* g : { &most_, &output_ }) g->prepare (fs, 12.0);
        watch_.prepare (fs);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (auto* g : { &drive_, &bass_, &treble_, &most_, &output_ }) g->snap();
        const double zero[1] { 0.0 };
        place (true); shelves();
        for (auto& s : sides_) { s.boost.settle (zero); s.coupling.settle (zero); s.over.reset(); s.follower.reset(); s.low.reset(); s.high.reset(); s.middle.reset(); }
        counter_ = 0; watch_.reset();
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        if (watch_.starts (b)) sides_[1] = sides_[0];
        const bool stereo = watch_.two();
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0)
            {
                counter_ = kStep;
                if (drive_.moving()) { drive_.next(); place (false); }
                if (bass_.moving() || treble_.moving()) { bass_.next(); treble_.next(); shelves(); }
            }
            const double most = most_.next(), o = output_.next();
            const auto run = [&] (Side& s, double x)
            {
                double y = s.over.process (x * kFullScaleVolts, [&s] (double v)
                {
                    const double u[1] { v }, a[1] { std::clamp (starved (s.boost.out (0, u)), -kSwing, kSwing) };
                    s.boost.advance (u);
                    const double q = s.coupling.out (0, a);
                    s.coupling.advance (a);
                    return q;
                }) / kFullScaleVolts;
                y = s.high.process (s.low.process (y));
                // Turned down to nothing, it still lets go of what it holds in its own time.
                if (most > 0.0 || s.follower.value() > 1.0e-3)
                {
                    // Holds the level near -20 dBFS as long as the knob's share of 18 dB lasts, and gives half of it back.
                    const double need = kneeReduction (s.follower.levelDb (std::abs (y)), -20.0, 0.9, 10.0);
                    const double gr = s.follower.follow (most > 0.0 ? need / std::sqrt (std::sqrt (1.0 + std::pow (need / most, 4.0))) : 0.0);
                    y *= fromDb (0.45 * most - gr);
                    // The middle comes forward while it holds.
                    const double worked = gr / (2.0 + gr);
                    y = (1.0 - 0.32 * worked) * (y + 1.35 * worked * s.middle.process (y).band);
                }
                else s.follower.follow (0.0);
                return toFloat (o * y);
            };
            const float l = run (sides_[0], b.left[i]);
            b.right[i] = stereo ? run (sides_[1], b.right[i]) : l;
            b.left[i] = l;
        }
        show (stereo ? std::max (sides_[0].follower.value(), sides_[1].follower.value()) : sides_[0].follower.value());
    }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case drive:  drive_.set (0.1 * value (drive)); break;
            case bass:   bass_.set (value (bass)); break;
            case comp:   most_.set (1.8 * value (comp)); break;
            case treble: treble_.set (value (treble)); break;
            case output: output_.set (gainOrOff (output)); break;
            default:     break;
        }
    }

private:
    static constexpr int kStep = 8;
    static constexpr double kSwing = 3.4;                     // TL061 on 9 V, around half the supply
    // The low-power op-amp has little current to push with and more to pull with: the upper half of the wave droops.
    static double starved (double v) noexcept { return v > 0.0 ? v * (1.0 - 0.22 * v / (v + 2.0)) : v; }
    using BoostNet = Net<6, 2, 3, 1, 1>;
    struct Side
    {
        BoostNet::Model boost {};
        Net<3, 1, 1, 1, 1>::Model coupling {};
        dsp::Oversampler over;
        DbFollower follower;
        dsp::Biquad low, high;
        dsp::Svf middle;
    };
    void place (bool rest) noexcept
    {
        enum { in = 1, p, m, o, a, c };
        BoostNet n;
        n.source (in, 0); n.c (in, p, 0.1e-6); n.r (p, 0, 10.0e6);
        n.opamp (p, m, o);
        n.r (m, o, 56.0e3); n.c (m, o, 50.0e-12);
        n.r (m, a, 500.0e3 * (1.0 - circuit::taperFraction (circuit::Taper::reverseAudio, drive_.value())) + 0.01);
        n.r (a, c, 2.7e3); n.c (c, 0, 4.7e-6);
        n.out (0, o);
        for (auto& s : sides_) if (rest) n.reduce (rate_, s.boost); else n.reduceMoving (rate_, s.boost);
    }
    void shelves() noexcept { for (auto& s : sides_) { s.low.lowShelf (fs_, 120.0, kButterworth, bass_.value()); s.high.highShelf (fs_, 3000.0, kButterworth, treble_.value()); } }

    double fs_ = 48000.0, rate_ = 192000.0;
    std::array<Side, 2> sides_;
    Glide drive_, bass_, treble_, most_, output_;
    SideWatch watch_;
    int counter_ = 0;
};
} // namespace

void addBoostComp (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.boost-comp";
    i.name = "Front Push";
    i.reference = "MXR Micro Amp, as extended by Line 6 (Boost Comp)";
    i.method = Method::behavioural;
    i.note = "Only the boost stage has a public circuit, and it is solved from its values with an op-amp and its supply limits; that it pushes less than it pulls is ours. The tone controls and the added compression are closed, "
             "so they and the lift around 650 Hz that comes with the compression are ours and the block as a whole is behavioural.";
    i.params = { knob ("drive", "Drive", 3.0f), linear ("bass", "Bass", Unit::decibel, -12, 12, 0), knob ("comp", "Comp", 3.0f), linear ("treble", "Treble", Unit::decibel, -12, 12, 0), linear ("output", "Output", Unit::decibel, -40, 12, 0) };
    addBlock<FrontPush> (r, i);
}
} // namespace mr::dynamics
