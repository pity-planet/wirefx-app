// Two pedals in one box, and six ways through it: either one alone, one of them by a switch, one into the other in
// both orders, and side by side.
#include "BluesEngine.h"
#include "CoreDrive.h"
#include "Net.h"

namespace mr::drive
{
namespace
{
enum Control { twoMode, twoSide, twoDrive, twoTone, twoLevel, twoJhsDrive, twoJhsTone, twoJhsLevel };
enum Way { jhsAlone, bossAlone, bySwitch, jhsFirst, bossFirst, sideBySide };

EffectInfo twinflower()
{
    EffectInfo i;
    i.id = "drive.twinflower"; i.name = "Twinflower Drive"; i.category = "Drive"; i.reference = "BOSS JB-2 Angry Driver";
    i.note = "Two circuits with Drive, Tone and Level of their own, and the six modes of the maker's manual. The BOSS side is the BD-2, solved from its known values; the JHS side is the Angry Charlie of a published tracing "
             "with the single Tone of its first versions, because the original has one knob there. The JB-2 itself has no published drawing: what BOSS changed in either circuit is unknown. "
             "In parallel both keep their own Level and are added in phase, which is our reading. Side says which one JHS / BOSS plays.";
    i.method = Method::behavioural;
    i.params = { { "mode", "Mode", mr::Unit::choice, 0.0f, 5.0f, 1.0f, 1.0f, { "JHS", "BOSS", "JHS / BOSS", "JHS > BOSS", "BOSS > JHS", "Parallel" } },
                 { "side", "Side", mr::Unit::choice, 0.0f, 1.0f, 0.0f, 1.0f, { "JHS", "BOSS" } },
                 { "drive", "BOSS Drive", mr::Unit::none, 0.0f, 10.0f, 2.5f }, { "tone", "BOSS Tone", mr::Unit::none, 0.0f, 10.0f, 5.0f }, { "level", "BOSS Level", mr::Unit::none, 0.0f, 10.0f, 6.0f },
                 { "jhs-drive", "JHS Drive", mr::Unit::none, 0.0f, 10.0f, 0.6f }, { "jhs-tone", "JHS Tone", mr::Unit::none, 0.0f, 10.0f, 5.0f }, { "jhs-level", "JHS Level", mr::Unit::none, 0.0f, 10.0f, 8.0f } };
    return i;
}

// Drive shares its track between two stages; two LEDs to ground behind them; a treble cut whose second half is a trimmer inside the box.
constexpr const char* kJhs = R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a1 22n;  R R2 a1 a 1k;  R R10 a vb 1M;  C C3 a 0 1n;
U IC1A a b c LM833 8 1;  C C4 b c 100p;  R R3 b d 1k;  C C5 d 0 220n;  P DRIVE b c g 100k B;
C C6 g h 100n;  R R5 h i 10k;  U IC1B vb i j LM833 8 1;  C C7 i j 100p;  R R6 i j 1M;
C C11 j k 2.2u;  R R11 k l 470;  D D2 0 l LEDRED;  D D3 l 0 LEDRED;
P TONE m m l 10k C;  C C8 m 0 22n;  R RP1 m w 12.5k;  R RP2 w w1 12.5k;  C C9 w1 0 122n;
P VOLUME 0 out w 100k A;  R RL out 0 1M;  OUT out;
)";

class TwinflowerEngine
{
public:
    static constexpr int kOver = 8;
    struct State { blues::Engine::State boss; Net::State jhs; dsp::OnePole first, second; double kept = 0.0, before = 0.0, now = 0.0; bool half = false; };

    void prepare (double rate)
    {
        rate_ = rate;
        boss_.prepare (rate); boss_.values ({});
        ok_ = jhs_.compile (kJhs, {});
        drive_ = jhs_.pot ("DRIVE"); tone_ = jhs_.pot ("TONE"); volume_ = jhs_.pot ("VOLUME");
        ok_ = ok_ && drive_ >= 0 && tone_ >= 0 && volume_ >= 0 && jhs_.prepare (0.5 * rate, rested_);
    }
    bool solved() const noexcept { return ok_; }
    void choose (const double* p) noexcept
    {
        way_ = (int) p[twoMode];
        if (way_ == bySwitch) way_ = p[twoSide] > 0.5 ? bossAlone : jhsAlone;
    }
    void knobs (const double* p) noexcept
    {
        const double l = p[twoLevel] / 10.0;
        boss_.gain (blues::BluesEffect::share (p[twoDrive] / 10.0));
        boss_.tone (p[twoTone] / 10.0, l < 0.5 ? 0.3 * l : 0.15 + 1.7 * (l - 0.5));
        if (! ok_) return;
        jhs_.setPot (drive_, p[twoJhsDrive] / 10.0); jhs_.setPot (tone_, p[twoJhsTone] / 10.0); jhs_.setPot (volume_, p[twoJhsLevel] / 10.0);
    }
    void settle (State& s) noexcept
    {
        boss_.settle (s.boss);
        s.first.set (rate_, 1.59); s.second.set (rate_, 1.59); s.first.reset(); s.second.reset(); s.kept = s.before = s.now = 0.0; s.half = false;
        if (s.jhs.x.size() != rested_.x.size() || s.jhs.v.size() != rested_.v.size()) s.jhs = rested_;       // in prepare() only
        if (ok_) jhs_.settle (s.jhs);
    }
    double run (State& s, double x) noexcept
    {
        switch (way_)
        {
            case jhsAlone:  return jhs (s, x);
            case bossAlone: return boss (s, x);
            case jhsFirst:  return boss (s, jhs (s, x));
            case bossFirst: return jhs (s, boss (s, x));
            default:        return boss (s, x) + jhs (s, x);
        }
    }
    static bool sane (const State& s) noexcept { return std::isfinite (s.boss.k + s.boss.z + s.boss.one.i + s.boss.two.i + s.boss.v) && (s.jhs.x.empty() || std::isfinite (s.jhs.x[0] + s.jhs.x.back())); }

private:
    double boss (State& s, double x) const noexcept { return 0.9919 * s.second.high (s.first.high (boss_.run (s.boss, x))); }
    // Op-amps and one pair of LEDs do with half the rate: two steps in, one through the circuit, two out on a straight line.
    // Its second stage turns the wave over; turned back it stands in phase with the other side.
    double jhs (State& s, double x) noexcept
    {
        if (! ok_) return 0.0;
        if (s.half = ! s.half; s.half) { s.kept = x; return s.now; }
        s.before = s.now; s.now = -jhs_.process (s.jhs, 0.5 * (s.kept + x));
        return 0.5 * (s.before + s.now);
    }

    blues::Engine boss_;
    Net jhs_;
    Net::State rested_;
    double rate_ = 384000.0;
    int way_ = bossAlone, drive_ = -1, tone_ = -1, volume_ = -1;
    bool ok_ = false;
};
} // namespace

void addTwinflowerDrive (Registry& r) { r.add ({ twinflower(), [] { return std::make_unique<CoreDrive<TwinflowerEngine>> (twinflower()); } }); }
} // namespace mr::drive
