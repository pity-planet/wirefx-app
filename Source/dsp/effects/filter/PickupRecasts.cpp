// One pickup or body turned into another, for guitar and for bass. The pickup part is
// the ratio of two loaded coils, the body part comes from BodyModes.h.
#include "Attack.h"
#include "BodyModes.h"
#include "PickupModel.h"

namespace mr::filter::voicing
{
namespace
{
constexpr double kTopMode = 3.0;            // gain of the top mode against the direct sound at Body 100
constexpr double kField = 0.5;              // the same for the dense range above it
constexpr double kLimitDb = 12.0;           // no pickup is lifted further than this

// One conversion, worked out once when the rate is known.
struct Conversion
{
    std::array<Shape, 4> section { flat(), flat(), flat(), flat() };
    int body = -1;                          // which of the two bodies, or none
    double levelDb = 0.0;
    double softer = 0.0;                    // share of the lows under 400 Hz that the attack loses
    double snapDb = 0.0;                    // lift or cut of the whole attack
    EvenLoudness loudness;                  // with a body only
};

struct Instrument
{
    std::vector<Conversion> list;
    std::array<Modes, 2> body;
    double lowest, knee;                    // where its strings have their power, for the make-up
};

class RecastVoice
{
public:
    void prepare (double sampleRate, const Instrument& instrument)      // allocates
    {
        fs_ = sampleRate; from_ = &instrument;
        for (auto& f : section_) f.prepare (fs_);
        for (size_t i = 0; i < 2; ++i) bank_[i].prepare (fs_, instrument.body[i], false);
        lows_.lowpass (fs_, 400.0, 0.7071);
        field_.prepare (fs_);
    }
    void reset() noexcept { for (auto& f : section_) f.reset(); for (auto& b : bank_) b.reset(); lows_.reset(); field_.reset(); }
    void become (int type) noexcept
    {
        plan_ = &from_->list[(size_t) type];
        for (size_t i = 0; i < section_.size(); ++i) section_[i].aim (fitted (plan_->section[i], fs_), 0);
        fresh_ = true;
    }
    void tune (double body, int samples) noexcept
    {
        if (plan_ == nullptr) return;
        const int n = fresh_ ? 0 : samples;
        fresh_ = false;
        const bool has = plan_->body >= 0;
        body_.aim (has ? body : 0.0, n);
        level_.aim (dsp::dbToGain (plan_->levelDb) * (has ? plan_->loudness.gain (body) : 1.0), n);
    }
    double process (double x, double attack) noexcept
    {
        for (auto& f : section_) x = f.process (x);
        if (plan_->softer != 0.0) x -= plan_->softer * attack * lows_.process (x);
        if (plan_->snapDb != 0.0) x *= std::exp (plan_->snapDb * 0.11512925 * attack);
        const double amount = body_.next(), level = level_.next();
        if (plan_->body < 0) return level * x;
        return level * (x + amount * (kTopMode * bank_[(size_t) plan_->body].process (x) + kField * field_.process (x)));
    }

private:
    double fs_ = 48000.0;
    const Instrument* from_ = nullptr;
    const Conversion* plan_ = nullptr;
    std::array<SweptFilter, 4> section_;
    std::array<ModeBank, 2> bank_;
    dsp::Biquad lows_;
    DenseField field_;
    Ramp body_, level_;
    bool fresh_ = true;
};

class Recast : public FilterBlock
{
public:
    enum Param { type, body, low, high, level };
    explicit Recast (const EffectInfo& i) : FilterBlock (i) {}
    double tailSeconds() const noexcept override { return 0.5; }

protected:
    virtual Instrument instrument() const = 0;

    void start() override
    {
        now_ = instrument();
        for (auto& c : now_.list) if (c.body >= 0) c.loudness.measure ([&] (double t)
        {
            const auto direct = [&c] (double hz) { Complex h = 1.0; for (const auto& s : c.section) h *= responseOf (s, hz); return h; };
            const double close = typicalGain ([&] (double hz) { return direct (hz) * (1.0 + t * kTopMode * responseOf (now_.body[(size_t) c.body], hz, false)); }, now_.lowest, now_.knee);
            const double dense = typicalGain ([&] (double hz) { return direct (hz) * t * kField * responseOf (highPass (DenseField::kFrom, 0.7071), hz); }, now_.lowest, now_.knee);
            return close * close + dense * dense;       // the field has no fixed phase against the rest
        });
        for (auto& s : side_)
        {
            s.voice.prepare (rate());
            s.voice.both ([this] (RecastVoice& v) { v.prepare (rate(), now_); });
            s.attack.prepare (rate(), 25.0); s.attack.setThreshold (-50.0);
            s.low.prepare (rate()); s.high.prepare (rate());
        }
    }
    void clear() noexcept override { for (auto& s : side_) { s.voice.reset(); s.attack.reset(); s.low.reset(); s.high.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }        // same sizes: does not allocate
    Blend blend() const noexcept override { return { levelGain (value (level), 50.0), 0.0 }; }
    void control() noexcept override
    {
        const int n = fresh() ? 0 : kTick;
        for (auto& s : side_)
        {
            s.voice.choose (selected (type), fresh());
            s.voice.both ([&] (RecastVoice& v) { v.tune (value (body) / 100.0, n); });
            if (! turning()) continue;
            s.low.aim (lowShelf (120.0, 0.7071, toneDb (value (low), 10.0)), n);
            s.high.aim (fitted (highShelf (4000.0, 0.7071, toneDb (value (high), 10.0)), rate()), n);
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.high.process (s.low.process (s.voice.process (in[i], s.attack.process (in[i]))));
    }

private:
    struct Side { Switched<RecastVoice> voice; AttackSense attack; SweptFilter low, high; };
    std::array<Side, 2> side_;
    Instrument now_;
};

// --- Guitar Recast ---------------------------------------------------------------------------
class GuitarRecast final : public Recast
{
public:
    using Recast::Recast;
protected:
    Instrument instrument() const override
    {
        using namespace pickups;
        enum { hollowBody, flatTop };
        const Shape toHumbucker = change (single, humbucker), toSingle = change (humbucker, single), toPair = change (humbucker, halfTone);
        const Shape secondCoil = bell (5000.0, 0.8, -4.0);          // where two coils 18 mm apart cancel on the upper strings
        const Shape darker = highShelf (3000.0, 0.7071, -4.0), bridge = highShelf (4000.0, 0.7071, 8.0);
        Instrument g;
        g.body = { modesOf (bodies::hollow), modesOf (bodies::dreadnought) };
        g.lowest = 80.0; g.knee = 700.0;
        g.list.resize (8);
        g.list[0].section = { toHumbucker, secondCoil, flat(), flat() };  g.list[0].levelDb = 2.5;
        g.list[1].section = { toSingle, bell (6000.0, 0.8, 2.0), flat(), flat() };  g.list[1].levelDb = -2.5;
        // Two single coils in parallel, 55 mm apart: they cancel from 1 to 3.9 kHz, string by string.
        g.list[2].section = { toPair, trim (toPair, kLimitDb), bell (1900.0, 0.7, -7.0), lowShelf (200.0, 0.7071, -2.0) };
        g.list[2].levelDb = -2.5;
        g.list[3].section = { toHumbucker, secondCoil, darker, flat() };  g.list[3].body = hollowBody;
        g.list[4].section = { darker, flat(), flat(), flat() };  g.list[4].body = hollowBody;
        g.list[5].section = { flatten (single), bridge, flat(), flat() };  g.list[5].body = flatTop;  g.list[5].softer = 0.5;
        g.list[6].section = { flatten (humbucker), bridge, flat(), flat() };  g.list[6].body = flatTop;  g.list[6].softer = 0.5;
        g.list[7].section = { bell (1800.0, 0.7, -5.0), flat(), flat(), flat() };  g.list[7].body = flatTop;
        return g;
    }
};

// --- Bass Recast --------------------------------------------------------------------------------
class BassRecast final : public Recast
{
public:
    using Recast::Recast;
protected:
    Instrument instrument() const override
    {
        using namespace pickups;
        enum { hollowBody, acousticBody };
        const Shape toActive = change (bassSingle, bassActive), tip = trim (toActive, kLimitDb), toHumbucker = change (bassSingle, bassHumbucker);
        const Shape bottom = lowShelf (80.0, 0.7071, 2.0), top = highShelf (4000.0, 0.7071, 2.0), secondCoil = bell (3000.0, 0.8, -4.0), bridge = highShelf (3000.0, 0.7071, 5.0);
        Instrument b;
        b.body = { modesOf (bodies::hollowBass), modesOf (bodies::acousticBass) };
        b.lowest = 40.0; b.knee = 400.0;
        b.list.resize (7);
        b.list[0].section = { toActive, tip, bottom, top };  b.list[0].snapDb = 1.5;
        b.list[1].section = { upsideDown (toActive), upsideDown (tip), upsideDown (bottom), upsideDown (top) };  b.list[1].snapDb = -1.5;
        b.list[2].section = { toHumbucker, secondCoil, flat(), flat() };  b.list[2].levelDb = 3.0;
        b.list[3].section = { upsideDown (toHumbucker), upsideDown (secondCoil), flat(), flat() };  b.list[3].levelDb = -3.0;
        b.list[4].section = { highShelf (1500.0, 0.7071, -5.0), flat(), flat(), flat() };  b.list[4].body = hollowBody;
        b.list[5].section = { flatten (bassSingle), bridge, flat(), flat() };  b.list[5].body = acousticBody;
        b.list[6].section = { flatten (bassHumbucker), bridge, flat(), flat() };  b.list[6].body = acousticBody;
        return b;
    }
};
} // namespace

void addPickupRecasts (Registry& r)
{
    const std::vector<ParamSpec> rest { percent ("body", "Body", 50.0f), tone ("low", "Low"), tone ("high", "High"), percent ("level", "Level", 50.0f) };
    std::vector<ParamSpec> guitar { choice ("type", "Type", { "Single to Humbucker", "Humbucker to Single", "Humbucker to Half Tone", "Single to Hollow", "Humbucker to Hollow", "Single to Acoustic", "Humbucker to Acoustic", "Piezo to Acoustic" }, 0) };
    std::vector<ParamSpec> bass { choice ("type", "Type", { "Passive to Active", "Active to Passive", "Single to Humbucker", "Humbucker to Single", "Solid to Hollow", "Single to Acoustic", "Humbucker to Acoustic" }, 0) };
    guitar.insert (guitar.end(), rest.begin(), rest.end());
    bass.insert (bass.end(), rest.begin(), rest.end());

    addBlock<GuitarRecast> (r, describe ("filter.guitar-recast", "Guitar Recast", "EQ", "BOSS GT-100 / GT-1 / ME-90 Guitar Simulator",
        "Has the published conversions and controls; the maker prints no curves. Pickups are two measured inductances with ordinary loads, "
        "bodies are resonances calculated from sizes of our own. The notch of a second coil or pickup differs from string to string; here it is one broad dip.", Method::behavioural, guitar));
    addBlock<BassRecast> (r, describe ("filter.bass-recast", "Bass Recast", "EQ", "BOSS GT-1B / ME-90B Bass Simulator",
        "Has the published conversions and controls; the maker prints no curves. Pickups are two measured inductances with ordinary loads, "
        "bodies are resonances calculated from sizes of our own. The notch of a second coil differs from string to string; here it is one broad dip.", Method::behavioural, bass));
}
} // namespace mr::filter::voicing
