// Twelve drives, fifteen boosters in front of them or beside them, and a gate. The voices are in Orchard.h.
#include "Desk.h"
#include "Orchard.h"

namespace mr::drive
{
namespace
{
struct ArboretumSide
{
    dsp::Oversampler over;
    dsp::OnePole rest;
    dsp::Biquad low, middle, high;
    Listening ear;
    orchard::Strand main, booster;
    Ramp boost, pre, post, out;
    double level = 0.0, open = 1.0; bool passes = true;
};

class Arboretum final : public Desk<ArboretumSide>
{
    enum { mode, drive, level, low, middle, high, boost, boostType, boostPre, boostPost, structure, gate, decay };
public:
    Arboretum() : Desk (describe()) {}
    static EffectInfo describe()
    {
        std::vector<std::string> drives, boosters;
        for (int i = 0; i < orchard::kDrives; ++i) drives.push_back (orchard::kVoicings[i].name);
        for (int i : orchard::kBoosters) boosters.push_back (orchard::kVoicings[i].name);
        return behaves ("drive.arboretum", "Arboretum Drive", "BOSS OD-200 Hybrid Drive",
                        "Published and followed: the twelve drives and fifteen boosters with a sentence about each, the booster in front of the drive (Series: Boost Pre pushes the drive, Boost Post is its volume) or beside it (Parallel: its own gain and volume), the three tone controls, which act on both when they stand side by side, and a gate at the end with threshold and decay. "
                        "For the voices that the maker says follow a pedal (OD-1, BD-2, TS-808, Klon Centaur, DS-1, MT-2, ML-2, Big Muff) the figures were laid through the response of our own blocks of these pedals; the others, all ranges and the way the three X voices listen to the playing are ours. "
                        "Its own circuitry is not public, so this is not a set of those pedals but one engine with a table, and their blocks stay closer to them. Memories and pedal inputs are left out: the app has its own.",
                        { picker ("mode", "Mode", 0, std::move (drives)), dial ("drive", "Drive", 0, 10, 4), dial ("level", "Level", 0, 10, 5), dial ("low", "Low", 0, 10, 5), dial ("middle", "Middle", 0, 10, 5), dial ("high", "High", 0, 10, 5),
                          toggle ("boost", "Boost", false), picker ("boost-type", "Boost Type", 0, std::move (boosters)), dial ("boost-pre", "Boost Pre", 0, 10, 5), dial ("boost-post", "Boost Post", 0, 10, 5),
                          picker ("structure", "Structure", 0, { "Series", "Parallel" }), dial ("gate-thresh", "Gate", 0, 10, 0), dial ("gate-decay", "Gate Decay", 0, 10, 5) });
    }

private:
    static constexpr int kTimes = 8;
    void setUp() override { both ([this] (ArboretumSide& s) { s.over.setFactor (kTimes); s.rest.set (rate(), 12.0); s.ear.prepare (rate()); s.main.prepare (kTimes * rate()); s.booster.prepare (kTimes * rate()); }); }
    void tune (bool now) noexcept override
    {
        const auto& voice = orchard::kVoicings[picked (mode)]; const auto& lift = orchard::kVoicings[orchard::kBoosters[picked (boostType)]];
        const bool beside = picked (structure) == 1;
        const auto db = [this] (int p) { return 3.0 * (value (p) - 5.0); };
        both ([&] (ArboretumSide& s)
        {
            if (now) s.ear.reset(); else s.ear.think (kInterval);
            s.main.set (voice, value (drive) / 10.0, &s.ear, kInterval, now);
            // In front of the drive the booster colours with a fixed gain of its own; beside it Boost Pre is that gain.
            s.booster.set (lift, beside ? value (boostPre) / 10.0 : 0.25, &s.ear, kInterval, now);
            s.boost.to (value (boost), kInterval, now);
            s.pre.to (beside ? 1.0 : dsp::dbToGain (2.4 * value (boostPre) - 6.0), kInterval, now);
            s.post.to (dsp::dbToGain (2.4 * (value (boostPost) - 5.0)) * std::min (1.0, value (boostPost)), kInterval, now);
            s.low.lowShelf (rate(), 130.0, 0.7, db (low)); s.middle.peak (rate(), 700.0, 0.6, db (middle)); s.high.highShelf (rate(), 2800.0, 0.65, db (high));
            s.out.to (levelGain (value (level), 5.0), kInterval, now);
        });
        beside_ = beside;
        shut_ = value (gate) > 0.05 ? dsp::dbToGain (-74.0 + 4.4 * value (gate)) : 0.0;
        const double ms = 6.0 * std::pow (60.0, value (decay) / 10.0);
        close_ = 1.0 - std::exp (-1000.0 / (ms * rate())); fall_ = std::exp (-1000.0 / (18.0 * rate())); swing_ = 1.0 - std::exp (-1000.0 / (0.4 * rate()));
    }
    void clear (ArboretumSide& s) noexcept override
    {
        s.over.reset(); s.rest.reset(); for (auto* f : { &s.low, &s.middle, &s.high }) f->reset();
        s.ear.reset(); s.main.clear(); s.booster.clear(); s.level = 0.0; s.open = 1.0; s.passes = true;
    }
    double run (ArboretumSide& s, double x) noexcept override
    {
        s.ear.hear (x);
        s.main.step(); s.booster.step();
        const double on = s.boost.next(), pre = s.pre.next(), post = s.post.next();
        const bool lifted = on > 1.0e-5;
        double y = s.over.process (x, [&] (double v)
        {
            if (! lifted) return s.main.run (v);
            const double up = s.booster.run (v);
            return beside_ ? s.main.run (v) + on * post * up : s.main.run (v + on * (pre * up - v)) * (1.0 + on * (post - 1.0));
        });
        y = s.high.process (s.middle.process (s.low.process (s.rest.high (y))));

        // The gate hears the guitar and closes the output.
        s.level = std::max (std::abs (x), s.level * fall_);
        s.passes = shut_ <= 0.0 || s.level >= (s.passes ? 0.63 : 1.0) * shut_;
        s.open += (s.passes ? swing_ : close_) * ((s.passes ? 1.0 : 0.0) - s.open);
        return s.out.next() * s.open * y;
    }
    bool beside_ = false;
    double shut_ = 0.0, close_ = 1.0, fall_ = 0.0, swing_ = 1.0;
};
} // namespace

void addArboretumDrive (Registry& r) { enter<Arboretum> (r); }
} // namespace mr::drive
