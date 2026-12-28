// Two Suns: two drives side by side with three circuits each, after the Strymon Sunset. Every circuit is a thing of its own:
//
//   A  Ge       germanium diodes behind a resistor, a clean way beside them that fades as Drive goes up, a rise in the lower middle
//      Texas    lows held back, an amplifier that turns over with two diodes across it, lows given back, a low-pass
//      Treble   a clean boost whose Tone takes the lows away
//   B  2stage   diodes in the way back, then diodes to ground; the lows go round both
//      Hard     one amplifier that is asked for more than it can do, and diodes to ground
//      JFET     one transistor in class A
//   in > expander > transistor > A > B, B > A, or both beside each other > Bright > out
//
// The transistor is there for both channels: a discrete stage in class A whose gain goes up by 20 dB. Its gain rises because less of its current is
// given back at the source, so with the gain comes its bend: straight at the left end of Drive, a square with a floor under it at the right one. It follows
// the Drive of the channel that hears the guitar first. What it adds, the circuit behind it does not have to: Drive has the same range as a whole.
#include "PedalParts.h"

namespace mr::strymon
{
namespace
{
constexpr int kTimes = 4;

// What the dials of a channel say, in the units of its circuit.
struct Orders { double a = 0.0, b = 0.0, c = 0.0, d = 0.0, e = 0.0, f = 0.0, g = 0.0, h = 0.0, level = 1.0; };
struct Moving { std::array<Glide, 9> g; void prepare (double fs) noexcept { for (auto& x : g) x.prepare (fs, 14.0); } void aim (const Orders& o, bool now) noexcept { const double v[9] { o.a, o.b, o.c, o.d, o.e, o.f, o.g, o.h, o.level }; for (size_t i = 0; i < 9; ++i) g[i].aim (v[i], now); } void tick() noexcept { for (auto& x : g) x.tick(); } Orders next() noexcept { Orders o; o.a = g[0].next(); o.b = g[1].next(); o.c = g[2].next(); o.d = g[3].next(); o.e = g[4].next(); o.f = g[5].next(); o.g = g[6].next(); o.h = g[7].next(); o.level = g[8].next(); return o; } };

// Memory of one circuit of one channel on one side.
struct Cells { dsp::Oversampler over; std::array<double, 7> z {}; Diodes one, two; void clear() noexcept { over.reset(); z.fill (0.0); one.clear(); two.clear(); } };
inline double follow (double& z, double k, double x) noexcept { z += k * (x - z); return z; }
inline double pace (double hz, double rate) noexcept { return 1.0 - std::exp (-2.0 * kPi * hz / rate); }
// The supply of a pedal: straight to 3 V, no further than 4.
inline double rail (double v) noexcept { const double a = std::abs (v); return a <= 3.0 ? v : std::copysign (3.0 + (a - 3.0) / (1.0 + (a - 3.0)), v); }

// The way in. u: how far the channel is open; u + back (u^2 - rest) = open + v / pinch, a square equation. Volts at the drain are the current through its load,
// ten times the volts at the gate while nothing is given back, and the supply of 9 V ends them.
struct WayIn
{
    static constexpr double kPinch = 1.2, kOpen = 0.55, kRest = kOpen * kOpen, kMost = 10.0;
    static double back (double gain) noexcept { return std::max (0.0, kMost / gain - 1.0) / (2.0 * kOpen); }
    static double gain (double back) noexcept { return kMost / (1.0 + 2.0 * kOpen * back); }
    static double run (double v, double back) noexcept
    {
        const double w = v / kPinch + kOpen + back * kRest, u = w <= 0.0 ? 0.0 : 2.0 * w / (1.0 + std::sqrt (1.0 + 4.0 * back * w)), o = u < 1.0 ? u : 1.0 + (u - 1.0) / (1.0 + 3.0 * (u - 1.0));       // above 1 the gate conducts
        return rail ((o * o - kRest) * kMost * kPinch / (2.0 * kOpen));
    }
};

struct Circuits
{
    double rate = 192000.0; Fet front;
    void prepare (double fs) noexcept { rate = kTimes * fs; front.set (1.5, 0.35); }

    // --- A ------------------------------------------------------------------------------
    static constexpr double table (const double (&t)[5], double d) noexcept { const double x = 4.0 * d; const int i = x >= 4.0 ? 3 : (int) x; return t[i] + (x - i) * (t[i + 1] - t[i]); }
    Orders ge (double d, double t) const noexcept
    {
        Orders o; o.a = dsp::dbToGain (-2.0 + 34.0 * d); o.b = 0.9 * std::pow (1.0 - d, 1.4); o.c = 0.15 + 1.75 * d * d; o.d = pace (150.0 + 190.0 * d, rate); o.e = pace (760.0, rate); o.f = pace (1500.0, rate); o.g = dsp::dbToGain (24.0 * (t - 0.5)); o.h = pace (9000.0 - 3500.0 * d, rate);
        o.level = dsp::dbToGain (table (geDb, d)); return o;
    }
    double ge (Cells& s, double x, const Orders& o) const noexcept
    {
        const double y = s.over.process (x, [&] (double v)
        {
            // The rise: a band between two corners, added in front of the diodes.
            const double low = follow (s.z[0], o.d, v), band = follow (s.z[1], o.e, v - low), in = rail (o.a * (v + o.c * band)), bent = s.one.run (in / 2.2e3, 1.0 / 2.2e3 + 1.0 / 47.0e3, 2.0 * rate * 6.8e-9), sum = 2.6 * bent + o.b * v, dark = follow (s.z[2], o.f, sum);
            return follow (s.z[3], o.h, dark + o.g * (sum - dark));
        });
        return y * o.level;
    }
    Orders texas (double d, double t) const noexcept
    {
        Orders o; o.a = pace (72.0, rate); o.b = std::exp (std::log (22.0e3) + d * std::log (820.0e3 / 22.0e3)); o.c = pace (430.0, rate); o.d = pace (620.0 * std::pow (7.0, t), rate); o.e = pace (6600.0, rate); o.f = 0.10 + 0.55 * t; o.g = pace (210.0, rate); o.level = dsp::dbToGain (table (texasDb, d) + 5.0 * (0.5 - t)); return o;
    }
    double texas (Cells& s, double x, const Orders& o) const noexcept
    {
        const double y = s.over.process (x, [&] (double v)
        {
            // In front: three quarters of the lows stay behind. The amplifier turns over and gives nothing but what stands across its
            // diodes: no clean part runs along, and so the peaks are round and nothing rides on them. Behind: a part of the lows comes back.
            v -= follow (s.z[0], o.a, v); const double up = v - 0.76 * follow (s.z[1], o.c, v), bent = s.one.run (up / 5.6e3, 1.0 / o.b, 2.0 * rate * 120.0e-12), sum = bent + 0.55 * follow (s.z[4], o.g, bent), a = follow (s.z[2], o.d, sum); return follow (s.z[3], o.e, a + o.f * 0.35 * (sum - a));
        });
        return y * o.level;
    }
    Orders treble (double d, double t) const noexcept { Orders o; o.a = dsp::dbToGain (20.0 * d); o.b = pace (12.0 * std::pow (150.0, t), rate); o.c = pace (17000.0, rate); o.level = dsp::dbToGain (table (trebleDb, d) + 3.5 * t); return o; }
    double treble (Cells& s, double x, const Orders& o) const noexcept
    {
        const double y = s.over.process (x, [&] (double v) { v -= follow (s.z[0], o.b, v); v = rail (o.a * v); return follow (s.z[1], o.c, v); });
        return y * o.level;
    }

    // --- B ------------------------------------------------------------------------------
    Orders twice (double d, double t) const noexcept
    {
        Orders o; o.a = dsp::dbToGain (4.0 + 27.0 * d); o.b = pace (210.0, rate); o.c = 0.75 + 2.6 * d; o.d = dsp::dbToGain (1.0 + 15.0 * d); o.e = pace (1050.0 * std::pow (8.5, t), rate); o.f = pace (52.0, rate); o.g = pace (11000.0, rate); o.level = dsp::dbToGain (table (twiceDb, d) + 6.0 * (0.5 - t)); return o;
    }
    double twice (Cells& s, double x, const Orders& o) const noexcept
    {
        const double y = s.over.process (x, [&] (double v)
        {
            // The lows take their own way, held in step with the others.
            const double low = follow (s.z[0], o.b, v), up = v - low, soft = s.one.run (o.a * up / 10.0e3, 1.0 / 10.0e3, 2.0 * rate * 390.0e-12), mid = soft - follow (s.z[1], o.f, soft), hard = s.two.run (rail (o.d * mid * 1.6) / 1.0e3, 1.0 / 1.0e3 + 1.0 / 100.0e3, 2.0 * rate * 4.7e-9);
            const double sum = 1.45 * hard + o.c * 1.5 * (low / std::sqrt (1.0 + 0.5 * low * low)); return follow (s.z[3], o.g, follow (s.z[2], o.e, sum));
        });
        return y * o.level;
    }
    Orders hard (double d, double t) const noexcept
    {
        // An amplifier with one megahertz of gain times width: a thousandfold gain leaves it one kilohertz.
        const double gain = dsp::dbToGain (6.0 + 56.0 * std::pow (d, 0.85)); Orders o; o.a = gain; o.b = pace (std::min (1.6e6 / gain, 0.45 * rate), rate); o.c = 0.42e6 / rate; o.d = pace (58.0 + 60.0 * d, rate); o.e = pace (500.0 * std::pow (32.0, t), rate); o.f = pace (1300.0, rate); o.level = dsp::dbToGain (table (hardDb, d) + 6.0 * (0.5 - t)); return o;
    }
    double hard (Cells& s, double x, const Orders& o) const noexcept
    {
        const double y = s.over.process (x, [&] (double v)
        {
            v -= follow (s.z[0], o.d, v); const double want = o.b * (o.a * v - s.z[1]); s.z[1] = rail (s.z[1] + std::clamp (want, -o.c, o.c));        // and no faster than 0.42 volts in a millionth of a second
            const double out = s.two.run (s.z[1] / 1.2e3, 1.0 / 1.2e3 + 1.0 / 220.0e3, 2.0 * rate * 1.0e-9); return follow (s.z[2], o.e, out);
        });
        return y * o.level;
    }
    Orders fet (double d, double t) const noexcept { Orders o; o.a = dsp::dbToGain (-3.0 + 19.0 * d); o.b = pace (16000.0 * std::pow (0.22, d), rate); o.c = pace (900.0 + 500.0 * d, rate); o.d = dsp::dbToGain (16.0 * (t - 0.5)); o.e = pace (30.0, rate); o.f = 1.0 + 0.24 * d; o.level = dsp::dbToGain (table (fetDb, d)); return o; }
    double fet (Cells& s, double x, const Orders& o) const noexcept
    {
        const double y = s.over.process (x, [&] (double v) { v = front.run (o.a * v) * 1.0; v -= follow (s.z[0], o.e, v); v = follow (s.z[1], o.b, v); const double low = follow (s.z[2], o.c, v); return o.f * low + o.d * (v - low); });
        return y * o.level;
    }
    // The four that bend are as loud as what comes in, at five places of Drive; the two boosts lift it.
    static constexpr double geDb[5] { -5.35, -6.2, -7.15, -7.7, -7.85 }, texasDb[5] { -1.5, -3.6, -4.3, -4.6, -4.8 }, trebleDb[5] { 0, 0, 0, 0, 0 }, twiceDb[5] { 0, 0, 0, 0, 0 }, hardDb[5] { -2.4, -6.95, -7.65, -7.75, -7.75 }, fetDb[5] { 3.0, 3.0, 3.0, 3.0, 3.0 };
};

struct SunSide
{
    dsp::Oversampler in; dsp::Biquad couple; std::array<Cells, 2> cells; std::array<dsp::Biquad, 2> bright; dsp::Biquad flat;
    void clear() noexcept { in.reset(); couple.reset(); for (auto& c : cells) { c.clear(); } for (auto& b : bright) b.reset(); flat.reset(); }
};

class TwoSuns : public Frame
{
public:
    enum Param { kindA, driveA, toneA, levelA, onA, kindB, driveB, toneB, levelB, onB, bright, config, hush };
    using Frame::Frame;
    double tailSeconds() const noexcept override { return 0.15; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Gain"; }
    float readout (int) const noexcept override { return hush_.shown(); }

private:
    void build() override { parts_.prepare (fs_); for (auto& s : sides_.side) { s.in.setFactor (kTimes); for (auto& c : s.cells) c.over.setFactor (kTimes); } for (auto& m : move_) m.prepare (fs_); back_.prepare (fs_, 14.0); hush_.prepare (fs_); door_.prepare (fs_); }
    void clear() noexcept override { sides_.clear(); fit(); hush_.clear(); }
    // The diodes of the circuit that plays.
    void fit() noexcept
    {
        const int a = door_.program() % 3, b = (door_.program() / 3) % 3; for (auto& s : sides_.side)
        {
            auto& p = s.cells[0].one; if (a == 0) { p.is = 2.2e-6; p.up = 0.034; p.down = 0.038; } else { p.is = 5.0e-9; p.up = p.down = 0.049; }      // germanium, silicon
            auto& q = s.cells[1].one; q.is = 3.0e-9; q.up = 0.047; q.down = 0.094; auto& r = s.cells[1].two; r.is = b == 1 ? 6.0e-9 : 4.0e-9; r.up = r.down = b == 1 ? 0.047 : 0.049;           // one and two in a row; a pair
        }
    }
    int asked() const noexcept { return choice (kindA) + 3 * choice (kindB) + 9 * choice (config) + 27 * choice (bright) + 81 * (int) on (onA) + 162 * (int) on (onB); }
    void aim (bool now) noexcept override { hush_.set (part (hush)); door_.ask (asked(), now); steer (now); }
    static double taper (double p) noexcept { return p <= 0.0 ? 0.0 : dsp::dbToGain (44.0 * (std::pow (p, 0.42) - std::pow (0.5, 0.42))); }
    void steer (bool now) noexcept
    {
        const int a = door_.program() % 3, b = (door_.program() / 3) % 3, top = (door_.program() / 27) % 3; const double d = part (driveA), t = part (toneA), e = part (driveB), u = part (toneB);
        Orders x = a == 0 ? parts_.ge (d, t) : a == 1 ? parts_.texas (d, t) : parts_.treble (d, t), y = b == 0 ? parts_.twice (e, u) : b == 1 ? parts_.hard (e, u) : parts_.fet (e, u); x.level *= taper (part (levelA)); y.level *= taper (part (levelB)); move_[0].aim (x, now); move_[1].aim (y, now); if (now) fit();
        const int order = (door_.program() / 9) % 3; const bool one = (door_.program() / 81) & 1, two = (door_.program() / 162) & 1, ahead = one && (! two || order != 1); const double first = one && two && order == 2 ? std::max (d, e) : ahead ? d : e; back_.aim (WayIn::back (dsp::dbToGain (20.0 * std::min (1.0, 1.1 * first))), now);
        static constexpr double corner[3] { 4300.0, 9500.0, 18000.0 }, lift[3] { -2.0, 0.0, 5.0 }; for (auto& s : sides_.side) { s.bright[0].lowpass (fs_, std::min (corner[top], 0.45 * fs_), 0.66); s.bright[1].highShelf (fs_, 2900.0, 0.66, lift[top]); s.flat.highpass (fs_, 9.0, 0.7); s.couple.highpass (fs_, 9.0, 0.7); }
    }
    void tick() noexcept override { if (door_.tick()) { sides_.clear(); fit(); steer (true); } for (auto& m : move_) m.tick(); back_.tick(); hush_.tick(); }
    void run (float* l, float* r, int n) noexcept override
    {
        std::array<Orders, kGrid> a, b; std::array<double, kGrid> quiet, back; const int at = door_.program(), order = (at / 9) % 3; const bool one = (at / 81) & 1, two = (at / 162) & 1;
        for (int i = 0; i < n; ++i) { hush_.hear (0.5 * (l[i] + r[i])); quiet[(size_t) i] = hush_.gain (place() + i) * kVolts; a[(size_t) i] = move_[0].next(); b[(size_t) i] = move_[1].next(); back[(size_t) i] = back_.next(); }
        sides_.run (l, r, n, fs_, [&] (SunSide& s, float* x, int count)
        {
            for (int i = 0; i < count; ++i)
            {
                double v = x[i] * quiet[(size_t) i]; const auto A = [&] (double in) { const auto& o = a[(size_t) i]; auto& c = s.cells[0]; return at % 3 == 0 ? parts_.ge (c, in, o) : at % 3 == 1 ? parts_.texas (c, in, o) : parts_.treble (c, in, o); };
                const auto B = [&] (double in) { const auto& o = b[(size_t) i]; auto& c = s.cells[1]; const int k = (at / 3) % 3; return k == 0 ? parts_.twice (c, in, o) : k == 1 ? parts_.hard (c, in, o) : parts_.fet (c, in, o); };
                if (one || two) { const double g = back[(size_t) i]; v = s.couple.process (s.in.process (v, [g] (double u) { return WayIn::run (u, g); })) / WayIn::gain (g); }
                if (one && two && order == 2) v = 0.62 * (A (v) + B (v)); else if (order == 1) { if (two) v = B (v); if (one) v = A (v); } else { if (one) v = A (v); if (two) v = B (v); }
                if (one || two) { v = s.flat.process (v); for (auto& f : s.bright) v = f.process (v); } x[i] = (float) (v / kVolts * (door_.open() ? 1.0f : door_.at (place() + i)));
            }
        });
    }
    Circuits parts_; Sides<SunSide> sides_; std::array<Moving, 2> move_; Glide back_; Hush hush_; Door door_;
};
} // namespace

void addTwoSuns (Registry& r)
{
    EffectInfo i;
    i.id = "drive.two-suns"; i.name = "Two Suns"; i.reference = "Strymon Sunset"; i.category = "Drive";
    i.note = "The transistor in front, both channels with all six circuits, the three ways to join them, Bright and the expander. From the maker's product page: a discrete stage in class A with up to 20 dB in front of everything. From the manual, pages 2 to 5: what kind of circuit each is (germanium diodes with a clean way beside them that comes in as Drive goes down and a rise in the lower middle at high gain; one soft stage with filters before and behind; a boost whose Tone takes away lows; a soft and then a hard stage that keep the lows; one hard stage near to fuzz; a transistor that gets rounder and warmer), that Tone works in another way on each, that A+B is parallel, the three places of Bright, where the expander begins. "
             "Not printed, and so our own: the data of that transistor and that it follows the Drive of the channel which hears the guitar first, every part and corner of the six, their gains in dB, what the expander listens to. The two switches stand for the foot switches.";
    i.params = {
        pick ("a", "A", { "Ge", "Texas", "Treble" }, 1), dial ("drivea", "Drive A", 3.0f), dial ("tonea", "Tone A", 5.0f), dial ("levela", "Level A", 5.0f), pick ("ona", "A On", { "Off", "On" }, 1),
        pick ("b", "B", { "2stage", "Hard", "JFET" }, 0), dial ("driveb", "Drive B", 3.0f), dial ("toneb", "Tone B", 5.0f), dial ("levelb", "Level B", 5.0f), pick ("onb", "B On", { "Off", "On" }, 0),
        pick ("bright", "Bright", { "-", "Middle", "+" }, 1), pick ("config", "Config", { "A > B", "B > A", "A + B" }, 0), dial ("noise", "Noise Gate", 0.0f),
    };
    add<TwoSuns> (r, i);
}
} // namespace mr::strymon
