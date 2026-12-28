// Three bands that belong to the rig, for the end of the chain.
#include "UtilityDsp.h"

namespace mr::utility
{
namespace
{
// A shelf or a bell as the input plus shares of the three outputs of a state-variable
// filter. It has the response of the usual bilinear designs, but its state is the
// signal itself: the dials may fly from end to end without a click. Between two
// settings all numbers move in a straight line, sample by sample.
class Band
{
public:
    enum class Shape { lowShelf, bell, highShelf };

    void reset() noexcept { s_ = {}; }

    void aim (Shape shape, double fs, double hz, double q, double db, bool now) noexcept
    {
        const double a = std::pow (10.0, db / 40.0), root = std::sqrt (a), g = std::tan (kPi * std::min (hz, 0.49 * fs) / fs);
        switch (shape)
        {
            case Shape::lowShelf:  goal_ = { g / root, 1.0 / q, 0.0, (a - 1.0) / q, a * a - 1.0 }; break;
            case Shape::bell:      goal_ = { g, 1.0 / (a * q), 0.0, (a - 1.0 / a) / q, 0.0 }; break;
            case Shape::highShelf: goal_ = { g * root, 1.0 / q, a * a - 1.0, (a - 1.0) / q, 0.0 }; break;
        }
        for (size_t i = 0; i < at_.size(); ++i) step_[i] = (goal_[i] - at_[i]) / kControlStep;
        left_ = kControlStep;
        if (now) { left_ = 0; at_ = goal_; solve(); }
    }

    void process (double& l, double& r) noexcept
    {
        if (left_ > 0)
        {
            if (--left_ == 0) at_ = goal_; else for (size_t i = 0; i < at_.size(); ++i) at_[i] += step_[i];
            solve();
        }
        l += side (s_[0], l);
        r += side (s_[1], r);
    }

private:
    struct State { double band = 0.0, low = 0.0; };

    void solve() noexcept { d_ = 1.0 / (1.0 + at_[0] * (at_[0] + at_[1])); }
    double side (State& s, double x) const noexcept
    {
        const double g = at_[0], high = (x - (g + at_[1]) * s.band - s.low) * d_;
        const double band = g * high + s.band, low = g * band + s.low;
        s.band = g * high + band;
        s.low = g * band + low;
        return at_[2] * high + at_[3] * band + at_[4] * low;
    }

    std::array<double, 5> at_ { 0.1, 1.0, 0.0, 0.0, 0.0 }, goal_ = at_, step_ {}; // tangent of the corner, damping, shares of high, band, low
    int left_ = 0;
    double d_ = 1.0;
    std::array<State, 2> s_;
};

class ExitEq : public ParamBlock
{
public:
    enum Param { low, mid, high, midFreq, midQ };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        for (auto& g : dials_) g.prepare (fs / kControlStep, 15.0);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        for (auto& g : dials_) g.snap();
        for (auto& b : bands_) b.reset();
        clock_ = 0;
        aim (true);
    }

    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (clock_ == 0)
            {
                bool moved = false;
                for (auto& g : dials_) if (g.moving()) { g.next(); moved = true; }
                if (moved) aim (false);
            }
            clock_ = (clock_ + 1) % kControlStep;
            double l = b.left[i], r = b.right[i];
            for (auto& band : bands_) band.process (l, r);
            b.left[i] = (float) l;
            b.right[i] = (float) r;
        }
    }

    // Until the slowest pole has fallen by 60 dB. A boost sharpens the bell's poles, a
    // cut pulls them apart; a boost of the low shelf or a cut of the high one moves
    // theirs down.
    double tailSeconds() const noexcept override
    {
        double t = value (low) != 0.0 ? ring (125.0 * std::pow (10.0, -value (low) / 80.0), kButterworth) : 0.0;
        if (value (high) != 0.0) t = std::max (t, ring (4000.0 * std::pow (10.0, value (high) / 80.0), kButterworth));
        if (value (mid) != 0.0) t = std::max (t, ring (value (midFreq), value (midQ) * std::pow (10.0, value (mid) / 40.0)));
        return t;
    }

protected:
    void update (int index) noexcept override
    {
        dials_[(size_t) index].set (index >= midFreq ? std::log (value (index)) : value (index));
    }

private:
    // Two poles at hz with this q. Below q = 0.5 they are real and the lower one is the slow
    // one. The second term is for poles close together, which start to fall later.
    static double ring (double hz, double q) noexcept
    {
        const double k = 1.0 / q, fall = k <= 2.0 ? 0.5 * k : 0.5 * (k - std::sqrt (k * k - 4.0));
        return (6.91 / fall + 2.3) / (2.0 * kPi * hz);
    }

    void aim (bool now) noexcept
    {
        bands_[0].aim (Band::Shape::lowShelf, fs_, 125.0, kButterworth, dials_[low].value(), now);
        bands_[1].aim (Band::Shape::bell, fs_, std::exp (dials_[midFreq].value()), std::exp (dials_[midQ].value()), dials_[mid].value(), now);
        bands_[2].aim (Band::Shape::highShelf, fs_, 4000.0, kButterworth, dials_[high].value(), now);
    }

    double fs_ = 48000.0;
    std::array<Glide, 5> dials_;            // dB, dB, dB, log Hz, log Q
    std::array<Band, 3> bands_;
    int clock_ = 0;
};
} // namespace

void addExitEq (Registry& r)
{
    EffectInfo i;
    i.id = "utility.exit-eq";
    i.name = "Exit EQ";
    i.reference = "BOSS GT-1 MASTER EQ";
    i.method = Method::behavioural;
    i.note = "Belongs into the last column and is stored with the rig. Bands, ranges and the movable middle follow the published controls. "
             "The corners of the two shelves, 125 Hz and 4 kHz, are not published and are our choice.";
    i.params = {
        dial ("low", "Low", Unit::decibel, -20.0f, 20.0f, 0.0f),
        dial ("mid", "Mid", Unit::decibel, -20.0f, 20.0f, 0.0f),
        dial ("high", "High", Unit::decibel, -20.0f, 20.0f, 0.0f),
        dial ("midFreq", "Mid Freq", Unit::hertz, 20.0f, 10000.0f, 800.0f, 0.25f),
        dial ("midQ", "Mid Q", Unit::none, 0.5f, 16.0f, 1.0f, 0.4f),
    };
    addBlock<ExitEq> (r, i);
}
} // namespace mr::utility
