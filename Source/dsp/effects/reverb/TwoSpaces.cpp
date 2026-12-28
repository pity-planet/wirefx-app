// Two complete reverbs in one block. Each is a hall, a plate or a room with a network,
// decay, tone, density, pre-delay and filters of its own; damping, modulation, ducking
// and the dry level belong to both. The networks are those of Open Hall without its
// walls, of Bright Sheet without the path across the sheet, and of the smaller room of
// Warm Room. The second reverb takes the next larger prime for every delay, so that
// two equal types do not add up in step.
#include "HallSets.h"
#include "Sections.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class HallTank
{
public:
    void prepare (double fs) { diffuser_.prepare (fs, kOpenHallDiffuser); net_.prepare (fs, kOpenHallLines.longest(), 1.0, 0.35); net_.lines.moving ({ 0, 4, 8, 12 }); }
    void reset() noexcept { diffuser_.reset(); net_.reset(); }
    bool busy() const noexcept { return net_.busy() || diffuser_.busy(); }
    void density (double v, bool now) noexcept { diffuser_.density (kOpenHallDiffuser, densityOf (v, 1, 10, 7), now); }
    static Curve usual() noexcept { return kOpenHallCurve; }
    void design (const Curve& c, double fs, bool larger, bool now, double depthMs) noexcept
    {
        const Plan plan (c, fs, kOpenHallLines.size (c.mid, kOpenHallCurve.mid));
        Primes primes (larger);
        diffuser_.design (kOpenHallDiffuser, plan, primes, now);
        net_.design (kOpenHallLines, plan, primes, now, 0.35 * depthMs * 0.001 * fs);
    }
    void tick (const Turn& turn, double depth, double fs) noexcept
    {
        diffuser_.tick();
        for (int i = 0; i < 4; ++i) net_.lines.sway (4 * i, (float) (0.35e-3 * fs * depth * turn.at (0.25 * i)));
    }
    void process (float& l, float& r) noexcept
    {
        alignas (32) float in[16], v[16];
        diffuser_.process (l, r);
        spreadIn<16> (in, l, r);
        net_.process (in, v);
        spreadOut<16> (v, l, r);
        l *= 0.72f; r *= 0.72f;
    }
    double decay (int b) const noexcept { return net_.balance().decay (b); }
private:
    Diffuser<4> diffuser_;
    LineNetwork<16, 0, HadamardMix<16>> net_;
};

class PlateTank
{
public:
    void prepare (double fs)
    {
        diffuser_.prepare (fs, kBrightSheetDiffuser); net_.prepare (fs, kBrightSheetLines.longest(), 1.0, 0.35); net_.lines.moving ({ 0, 3, 6, 9 });
        const Shelf s = Shelf::high (std::tan (kPi * 4000.0 / fs), 3.0);
        shelf_[0] = (float) s.b0; shelf_[1] = (float) s.b1; shelf_[2] = (float) s.a1;
    }
    void reset() noexcept { diffuser_.reset(); net_.reset(); z_[0] = z_[1] = 0.0f; }
    bool busy() const noexcept { return net_.busy() || diffuser_.busy(); }
    void density (double v, bool now) noexcept { diffuser_.density (kBrightSheetDiffuser, densityOf (v, 1, 10, 7), now); net_.allpassGain (0, kBrightSheetLines.gain[0], now); }
    static Curve usual() noexcept { return kBrightSheetCurve; }
    void design (const Curve& c, double fs, bool larger, bool now, double depthMs) noexcept
    {
        const Plan plan (c, fs, kBrightSheetLines.size (c.mid, kBrightSheetCurve.mid));
        Primes primes (larger);
        diffuser_.design (kBrightSheetDiffuser, plan, primes, now);
        net_.design (kBrightSheetLines, plan, primes, now, 0.35 * depthMs * 0.001 * fs);
    }
    void tick (const Turn& turn, double depth, double fs) noexcept
    {
        diffuser_.tick(); net_.tick();
        for (int i = 0; i < 4; ++i) net_.lines.sway (3 * i, (float) (0.35e-3 * fs * depth * turn.at (0.25 * i)));
    }
    void process (float& l, float& r) noexcept
    {
        alignas (32) float in[16] {}, v[16];
        diffuser_.process (l, r);
        spreadIn<12> (in, l, r);
        net_.process (in, v);
        spreadOut<12> (v, l, r);
        l = lift (0, 1.6f * l); r = lift (1, 1.6f * r);
    }
    double decay (int b) const noexcept { return net_.balance().decay (b); }
private:
    float lift (int c, float x) noexcept { const float y = shelf_[0] * x + z_[c]; z_[c] = settled (shelf_[1] * x - shelf_[2] * y); return y; }
    Diffuser<3> diffuser_;
    LineNetwork<12, 1, TurnedMix<12>, SheetSections> net_;
    float shelf_[3] {}, z_[2] {};
};

class RoomTank
{
public:
    void prepare (double fs) { diffuser_.prepare (fs, kWarmRoomDiffuser); room_.prepare (fs, kSmallRoom.longest(), 2.5, 0.12); room_.place (kSmallRoom); }
    void reset() noexcept { diffuser_.reset(); room_.reset(); }
    bool busy() const noexcept { return room_.busy() || diffuser_.busy(); }
    void density (double v, bool now) noexcept { diffuser_.density (kWarmRoomDiffuser, densityOf (v, 1, 10, 6), now); }
    static Curve usual() noexcept { return kWarmRoomCurve; }
    void design (const Curve& c, double fs, bool larger, bool now, double depthMs) noexcept
    {
        Primes primes (larger);
        diffuser_.design (kWarmRoomDiffuser, Plan (c, fs, 1.0), primes, now);
        room_.design (kSmallRoom, Decay (c, fs), kWarmRoomCurve.mid, kSmallRoom.size (c.mid, kWarmRoomCurve.mid), larger, now, 0.12 * depthMs * 0.001 * fs);
    }
    void tick (const Turn& turn, double depth, double fs) noexcept
    {
        diffuser_.tick();
        for (int i = 0; i < 3; ++i) room_.sway (i, (float) (0.12e-3 * fs * depth * turn.at (i / 3.0)));
    }
    void process (float& l, float& r) noexcept
    {
        const float plain = 0.5f * (l + r);
        diffuser_.process (l, r);
        room_.process (plain, 0.5f * (l + r), l, r);
        l *= kWarmRoomGain; r *= kWarmRoomGain;
    }
    double decay (int b) const noexcept { return room_.balance().decay (b); }
private:
    Diffuser<2> diffuser_;
    WallRoom room_;
};

// One of the two reverbs: three tanks that are always ready, one that plays, and
// for 30 ms after a change of type a second one that fades away.
class Space
{
public:
    void prepare (double fs)
    {
        fs_ = fs;
        hall_.prepare (fs); plate_.prepare (fs); room_.prepare (fs);
        low_.prepare (fs); high_.prepare (fs); delay_.prepare (fs, 200.0); tilt_.prepare (fs); level_.prepare (fs, 12.0);
        fadeStep_ = (float) (1.0 / (0.03 * fs));
    }
    void clear() noexcept { hall_.reset(); plate_.reset(); room_.reset(); low_.clear(); high_.clear(); delay_.clear(); tilt_.clear(); leaving_ = -1; }

    struct Knobs { int type; double time, level, tone, density, predelay, lowcut, highcut; bool lowOn, highOn; double lowdamp, highdamp, depth; };
    void set (const Knobs& k, bool larger, bool now) noexcept
    {
        knobs_ = k; larger_ = larger; due_ = true;
        low_.set (k.lowcut, k.lowOn, now); high_.set (k.highcut, k.highOn, now);
        delay_.set (k.predelay, now); tilt_.set (6.0 / 50.0 * k.tone, now);
        level_.set (0.01 * k.level); if (now) level_.snap();
        hall_.density (k.density, now); plate_.density (k.density, now); room_.density (k.density, now);
        if (now) { type_ = k.type; leaving_ = -1; design (true); }
    }
    void tick (const Turn& turn, double depth) noexcept
    {
        low_.tick(); high_.tick(); tilt_.tick(); level_.tick();
        if (knobs_.type != type_ && leaving_ < 0) // the new tank starts empty
        {
            leaving_ = type_; type_ = knobs_.type; fade_ = 1.0f;
            if (type_ == 0) hall_.reset(); else if (type_ == 1) plate_.reset(); else room_.reset();
            design (true);
        }
        else if (due_ && ! (type_ == 0 ? hall_.busy() : (type_ == 1 ? plate_.busy() : room_.busy()))) design (false);
        for (int t : { type_, leaving_ })
            if (t == 0) hall_.tick (turn, depth, fs_); else if (t == 1) plate_.tick (turn, depth, fs_); else if (t == 2) room_.tick (turn, depth, fs_);
    }
    // Adds itself to the output with constant energy for any place between the sides.
    void process (const float* l, const float* r, float* outL, float* outR, int n, float toLeft, float toRight) noexcept
    {
        float xl[kGrid], xr[kGrid], yl[kGrid], yr[kGrid];
        for (int i = 0; i < n; ++i) { xl[i] = l[i]; xr[i] = r[i]; }
        low_.process (xl, xr, n); high_.process (xl, xr, n); delay_.process (xl, xr, n);
        for (int i = 0; i < n; ++i)
        {
            const float in = leaving_ >= 0 ? 1.0f - fade_ : 1.0f;    // the one that comes starts from nothing
            float a = in * xl[i], b = in * xr[i];
            play (type_, a, b);
            if (leaving_ >= 0)
            {
                float c = xl[i] * fade_, d = xr[i] * fade_;
                play (leaving_, c, d);
                a += fade_ * c; b += fade_ * d;
                if ((fade_ -= fadeStep_) <= 0.0f) leaving_ = -1;
            }
            yl[i] = a; yr[i] = b;
        }
        tilt_.process (yl, yr, n);
        for (int i = 0; i < n; ++i) { const float g = level_.next(); outL[i] += toLeft * g * yl[i]; outR[i] += toRight * g * yr[i]; }
    }
    double decay (int band) const noexcept { return type_ == 0 ? hall_.decay (band) : (type_ == 1 ? plate_.decay (band) : room_.decay (band)); }
    double longest() const noexcept { const Curve c = curve(); return c.mid * std::max ({ 1.0, c.low, c.high }) + 0.001 * knobs_.predelay + 0.08; }

private:
    void play (int type, float& l, float& r) noexcept { if (type == 0) hall_.process (l, r); else if (type == 1) plate_.process (l, r); else room_.process (l, r); }
    Curve curve() const noexcept
    {
        Curve c = type_ == 0 ? HallTank::usual() : (type_ == 1 ? PlateTank::usual() : RoomTank::usual());
        c.mid = knobs_.time; c.low = StudioSection::damped (c.low, knobs_.lowdamp); c.high = StudioSection::damped (c.high, knobs_.highdamp);
        return c;
    }
    void design (bool now) noexcept
    {
        due_ = false;
        if (type_ == 0) hall_.design (curve(), fs_, larger_, now, knobs_.depth); else if (type_ == 1) plate_.design (curve(), fs_, larger_, now, knobs_.depth);
        else room_.design (curve(), fs_, larger_, now, knobs_.depth);
    }
    HallTank hall_;
    PlateTank plate_;
    RoomTank room_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
    PreDelay delay_;
    Tilt tilt_;
    Glide level_;
    Knobs knobs_ {};
    double fs_ = 48000.0;
    float fade_ = 0.0f, fadeStep_ = 0.001f;
    int type_ = 0, leaving_ = -1;
    bool larger_ = false, due_ = false;
};

class TwoSpaces : public ReverbBlock
{
public:
    enum { type1P, time1P, level1P, type2P, time2P, level2P, tone1P, density1P, predelay1P, lowcut1P, highcut1P, tone2P, density2P, predelay2P, lowcut2P, highcut2P,
           depthP, rateP, lowdampP, highdampP, sensP, preP, postP, directP, carryP, spreadP };
    using ReverbBlock::ReverbBlock;

protected:
    void build() override
    {
        for (auto& s : space_) s.prepare (fs_);
        turn_.prepare (fs_); depth_.prepare (fs_, 60.0); ducker_.prepare (fs_, 5.0, 180.0);
        for (auto* g : { &place_[0], &place_[1], &pre_, &post_ }) g->prepare (fs_, 25.0);
    }
    void clear() noexcept override { for (auto& s : space_) s.clear(); turn_.reset(); ducker_.clear(); before_.snap (1.0); after_.snap (1.0); }
    void settings (bool now) noexcept override
    {
        const auto knobs = [this] (int type, int time, int level, int tone, int density, int delay, int low, int high)
        {
            return Space::Knobs { choice (type), value (time), value (level), value (tone), value (density), value (delay), value (low), value (high), ! atMin (low), ! atMax (high),
                                  value (lowdampP), value (highdampP), 0.01 * value (depthP) };
        };
        space_[0].set (knobs (type1P, time1P, level1P, tone1P, density1P, predelay1P, lowcut1P, highcut1P), false, now);
        space_[1].set (knobs (type2P, time2P, level2P, tone2P, density2P, predelay2P, lowcut2P, highcut2P), true, now);
        levels (0.01 * value (directP), 1.0);
        turn_.rate (value (rateP)); depth_.set (0.01 * value (depthP)); if (now) depth_.snap();
        ducker_.threshold (-10.0 - 0.5 * value (sensP));
        place_[0].set (std::sqrt (1.0 + 0.01 * value (spreadP))); place_[1].set (std::sqrt (std::max (0.0, 1.0 - 0.01 * value (spreadP))));
        pre_.set (0.3 * value (preP)); post_.set (0.3 * value (postP));
        if (now) for (auto* g : { &place_[0], &place_[1], &pre_, &post_ }) g->snap();
        trails (isOn (carryP), std::max (space_[0].longest(), space_[1].longest()));
        display();
    }
    void tick() noexcept override
    {
        turn_.tick(); depth_.tick(); ducker_.tick();
        for (auto* g : { &place_[0], &place_[1], &pre_, &post_ }) g->tick();
        for (auto& s : space_) s.tick (turn_, depth_.end());
        before_.set (ducker_.gain (pre_.end())); before_.tick(); after_.set (ducker_.gain (post_.end())); after_.tick();
        if (++since_ % 128 == 0) display();
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float xl[kGrid], xr[kGrid];
        ducker_.listen (l, r, n);
        for (int i = 0; i < n; ++i) { const float g = before_.next(); xl[i] = g * l[i]; xr[i] = g * r[i]; }
        const float wide = place_[0].end(), narrow = place_[1].end();
        space_[0].process (xl, xr, outL, outR, n, wide, narrow);
        space_[1].process (xl, xr, outL, outR, n, narrow, wide);
        for (int i = 0; i < n; ++i) { const float g = after_.next(); outL[i] *= g; outR[i] *= g; }
    }
    int numReadouts() const noexcept override { return 2 * kBands; }
    const char* readoutName (int i) const noexcept override
    {
        static constexpr const char* names[2 * kBands] { "1: T60 125 Hz", "1: T60 250 Hz", "1: T60 500 Hz", "1: T60 1 kHz", "1: T60 2 kHz", "1: T60 4 kHz", "1: T60 8 kHz",
                                                         "2: T60 125 Hz", "2: T60 250 Hz", "2: T60 500 Hz", "2: T60 1 kHz", "2: T60 2 kHz", "2: T60 4 kHz", "2: T60 8 kHz" };
        return i >= 0 && i < 2 * kBands ? names[i] : "";
    }
    float readout (int i) const noexcept override { return i >= 0 && i < 2 * kBands ? both_[(size_t) i].load (std::memory_order_relaxed) : 0.0f; }

private:
    void display() noexcept { for (int i = 0; i < 2 * kBands; ++i) both_[(size_t) i].store ((float) space_[(size_t) (i / kBands)].decay (i % kBands), std::memory_order_relaxed); }
    std::array<Space, 2> space_;
    Turn turn_;
    Glide depth_, before_, after_, pre_, post_;             // of the ducker: gains and depths in dB
    std::array<Glide, 2> place_;
    Ducker ducker_;
    std::array<std::atomic<float>, 2 * kBands> both_ {};
    int since_ = 0;
};
} // namespace

void addTwoSpaces (Registry& r)
{
    const auto type = [] (const char* id, const char* name, int def) { return choices (id, name, { "Hall", "Plate", "Room" }, def); };
    const auto cut = [] (const char* id, const char* name, float def) { return logParam (id, name, Unit::hertz, 20, 20000, def); };
    EffectInfo i;
    i.id = "reverb.two-spaces"; i.name = "Two Spaces"; i.reference = "BOSS GT-1000 DUAL";
    i.note = "The original algorithm is closed. Follows its controls, ranges and the three types it offers twice. The networks are those of our own hall, plate and room blocks; Spread is an addition.";
    i.params = { type ("type1", "Type 1", 2), logParam ("time1", "Time 1", Unit::seconds, 0.1f, 10, 0.8f), percent ("level1", "Level 1", 30), type ("type2", "Type 2", 0),
                 logParam ("time2", "Time 2", Unit::seconds, 0.1f, 10, 3.6f), percent ("level2", "Level 2", 30),
                 linear ("tone1", "Tone 1", Unit::none, -50, 50, 0), linear ("density1", "Density 1", Unit::none, 1, 10, 7), linear ("predelay1", "Pre-Delay 1", Unit::milliseconds, 0, 200, 0, true),
                 cut ("lowcut1", "Low Cut 1", 20), cut ("highcut1", "High Cut 1", 20000),
                 linear ("tone2", "Tone 2", Unit::none, -50, 50, 0), linear ("density2", "Density 2", Unit::none, 1, 10, 7), linear ("predelay2", "Pre-Delay 2", Unit::milliseconds, 0, 200, 30, true),
                 cut ("lowcut2", "Low Cut 2", 20), cut ("highcut2", "High Cut 2", 20000),
                 modDepth (20), modRate(), linear ("lowdamp", "Low Damp", Unit::none, -50, 50, 0), linear ("highdamp", "High Damp", Unit::none, -50, 50, 0),
                 percent ("ducksens", "Duck Sens", 50), percent ("duckpre", "Duck Pre", 0), percent ("duckpost", "Duck Post", 0), percent ("direct", "Direct Level", 100),
                 choices ("carryover", "Carryover", { "Off", "On" }, 1), percent ("spread", "Spread", 30) };
    addBlock<TwoSpaces> (r, i);
}
} // namespace mr::reverb
