// A construction kit: seven base sounds as seven settings of one two-stage distortion,
// filters before and after it, and a control that makes its last stage softer or harder.
#include "Desk.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
// What makes a base sound: how thin and how nasal it goes in, how uneven the first stage
// is, how much of it the second stage gets, and what is taken away behind them.
struct Base
{
    const char* name;
    double thinHz, focusHz, focusDb;         // in front
    double leastDb, rangeDb;                 // gain at Drive 0, and how much 120 adds
    double below;                            // ceiling of the lower half in the first stage, the upper one is 1
    double knee;                             // of the first stage, see shapes::rounded
    double pushDb, coupleHz, roundHz;        // into the second stage, and the filters between them
    double hollowHz, hollowDb, topHz;        // behind
    double ceiling;
};
constexpr int kBases = 7;
constexpr Base kBase[kBases] {
    { "Early",       260.0,  800.0, 5.0,  8.0, 34.0, 0.40, 1.4,  2.0,  40.0, 9000.0,  260.0,  0.0, 6000.0, 0.205 },
    { "Turbo",       110.0,  850.0, 6.0, 12.0, 36.0, 0.60, 2.0,  6.0,  90.0, 6500.0,  900.0,  2.0, 4200.0, 0.188 },
    { "Grain",        80.0, 2200.0, 4.0,  8.0, 34.0, 0.75, 1.2,  4.0, 160.0, 9000.0,  400.0, -3.0, 6000.0, 0.250 },
    { "Orange",       95.0, 1200.0, 3.0, 16.0, 34.0, 0.55, 2.5,  9.0,  60.0, 7000.0,  520.0, -8.0, 5200.0, 0.210 },
    { "Orange Turbo", 130.0, 950.0, 9.0, 20.0, 36.0, 0.80, 3.0, 10.0, 120.0, 6000.0, 1000.0,  5.0, 4000.0, 0.153 },
    { "Metal A",     250.0,  900.0, 2.0, 34.0, 26.0, 1.00, 3.0, 14.0,  80.0, 6500.0,  600.0,  1.5, 5000.0, 0.168 },
    { "Metal B",     180.0, 1500.0, 0.0, 36.0, 30.0, 1.00, 3.0, 14.0,  80.0, 6500.0,  600.0, -8.0, 6500.0, 0.172 },
};

struct WorkshopSide
{
    dsp::Oversampler over, dry;
    dsp::Biquad bottom, preBottom, preTop, focus, hollow, top, tilt, postLow, postHigh, tone, solo;
    dsp::OnePole thin, couple, round, rest;
    Curve::Memory first, plain, soft, hard;
    Ramp gain, bend, out, direct;
};

class Workshop final : public Desk<WorkshopSide>
{
    enum { drive, type, tone, level, character, direct, bottom, preBottom, preTop, postLow, postHigh, solo, soloLevel };
public:
    Workshop() : Desk (describe()) {}
    static EffectInfo describe()
    {
        const auto turn = [] (const char* id, const char* name) { return dial (id, name, -50, 50, 0); };
        std::vector<std::string> names;
        for (const auto& b : kBase) names.push_back (b.name);
        return behaves ("drive.workshop", "Workshop Drive", "BOSS CUSTOM OD/DS (GT-100, ME series)",
                        "The controls, their ranges and the names of the base sounds are published; what happens inside is not. Every base sound is a setting of one distortion of our own: a filter and an uneven first stage, a second stage behind a coupling filter, and what is lifted or taken out behind them. "
                        "The shelves and what Character does are ours: it fades the second stage from a rounded one to one that never stops giving way (soft, darker) or to one with corners (hard, brighter).",
                        { dial ("drive", "Drive", 0, 120, 50), picker ("type", "Type", 0, std::move (names)), turn ("tone", "Tone"), dial ("level", "Level", 0, 100, 50), turn ("character", "Character"),
                          dial ("direct", "Direct Mix", 0, 100, 0, mr::Unit::percent), turn ("bottom", "Bottom"), turn ("pre-bottom", "Pre Bottom"), turn ("pre-top", "Pre Top"), turn ("post-low", "Post Low"), turn ("post-high", "Post High"),
                          toggle ("solo", "Solo", false), dial ("solo-level", "Solo Level", 0, 100, 50) });
    }

private:
    static constexpr int kFactor = 4;
    void setUp() override
    {
        for (int i = 0; i < kBases; ++i)
        {
            const double below = kBase[i].below, knee = kBase[i].knee;
            first_[i].set ([below, knee] (double x) { return shapes::lopsided (x, 1.0, below, [knee] (double v) { return shapes::rounded (v, knee); }); }, 60.0);
        }
        plain_.set ([] (double x) { return shapes::rounded (x, 3.0); }, 12.0);
        soft_.set ([] (double x) { return 0.42 * std::asinh (x / 0.42); }, 12.0);
        hard_.set ([] (double x) { return shapes::hard (1.5 * x, 0.08); }, 1.0);
        both ([this] (WorkshopSide& s) { s.over.setFactor (kFactor); s.dry.setFactor (kFactor); s.rest.set (rate(), 14.0); });
    }
    void tune (bool now) noexcept override
    {
        const auto& b = kBase[picked (type)];
        const auto turned = [this] (int p) { return value (p) / 50.0; };
        const double lift = value (solo), fast = kFactor * rate(), push = dsp::dbToGain (b.pushDb);
        both ([&] (WorkshopSide& s)
        {
            if (now)
            {
                s.thin.set (rate(), b.thinHz); s.focus.peak (rate(), b.focusHz, 0.7, b.focusDb); s.couple.set (fast, b.coupleHz); s.round.set (fast, b.roundHz);
                s.hollow.peak (rate(), b.hollowHz, 0.7, b.hollowDb); s.top.lowpass (rate(), b.topHz, 0.6);
            }
            s.bottom.peak (rate(), 110.0, 0.7, 12.0 * turned (bottom)); s.preBottom.lowShelf (rate(), 150.0, 0.7071, 12.0 * turned (preBottom)); s.preTop.highShelf (rate(), 2500.0, 0.7071, 12.0 * turned (preTop));
            s.tilt.highShelf (rate(), 1400.0, 0.6, 6.0 * turned (character));
            s.postLow.lowShelf (rate(), 120.0, 0.7071, 12.0 * turned (postLow)); s.postHigh.highShelf (rate(), 3500.0, 0.7071, 12.0 * turned (postHigh));
            s.tone.peak (rate(), 3200.0, 0.5, 12.0 * turned (tone)); s.solo.peak (rate(), 900.0, 0.5, 3.0 * lift);
            s.gain.to (dsp::dbToGain (b.leastDb + b.rangeDb * value (drive) / 120.0) / (b.ceiling * push), kInterval, now);
            s.bend.to (turned (character), kInterval, now);
            s.out.to (levelGain (value (level), 50.0) * dsp::dbToGain (lift * 0.12 * value (soloLevel)), kInterval, now);
            s.direct.to (value (direct) / 100.0, kInterval, now);
        });
        push_ = push; ceiling_ = b.ceiling; at_ = picked (type);
    }
    void clear (WorkshopSide& s) noexcept override
    {
        s.over.reset(); s.dry.reset();
        for (auto* f : { &s.bottom, &s.preBottom, &s.preTop, &s.focus, &s.hollow, &s.top, &s.tilt, &s.postLow, &s.postHigh, &s.tone, &s.solo }) f->reset();
        for (auto* f : { &s.thin, &s.couple, &s.round, &s.rest }) f->reset();
        s.first = first_[at_].rest(); s.plain = plain_.rest(); s.soft = soft_.rest(); s.hard = hard_.rest();
    }
    double run (WorkshopSide& s, double x) noexcept override
    {
        const double gain = s.gain.next(), bend = s.bend.next(), amount = std::min (1.0, std::abs (bend));
        double y = s.focus.process (s.thin.high (s.preTop.process (s.preBottom.process (s.bottom.process (x)))));
        y = ceiling_ * s.over.process (gain * y, [&] (double v)
        {
            v = push_ * s.couple.high (s.round.low (first_[at_].process (s.first, v)));
            const double plain = plain_.process (s.plain, v), soft = soft_.process (s.soft, v), hard = hard_.process (s.hard, v);
            return plain + amount * ((bend < 0.0 ? soft : hard) - plain);
        });
        y = s.tilt.process (s.top.process (s.hollow.process (s.rest.high (y))));
        y = s.solo.process (s.tone.process (s.postHigh.process (s.postLow.process (y))));
        const double clean = s.dry.process (x, [] (double v) { return v; });
        return s.out.next() * (y + s.direct.next() * (clean - y));
    }

    Curve first_[kBases], plain_, soft_, hard_;
    double push_ = 1.0, ceiling_ = 0.1;
    int at_ = 0;
};
} // namespace

void addWorkshopDrive (Registry& r) { enter<Workshop> (r); }
} // namespace mr::drive
