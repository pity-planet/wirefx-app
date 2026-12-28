// Four Weirs: a drive of four stages in a row, after the Strymon Riverside. The first is a transistor in class A whose gain goes up by
// 20 dB; three stages after a valve follow. Between them things happen that no curve shows: a coupling capacitor charges when a grid
// draws current, and the next moment is colder for it; the cathode follows what the valve draws. Drive turns more than the gain: the
// corners between the stages move with it, so that the lows let go before the stages choke on them.
//   in > expander > transistor > Push > valve > valve > valve > Bass, Middle, Treble > Presence > Level > Boost
#include "PedalParts.h"

namespace mr::strymon
{
namespace
{
struct Weir
{
    double gain = 1.0, low = 0.0, dull = 1.0, charge = 0.0, warm = 0.0;      // set for the rate at which it runs
};

struct WeirSide
{
    dsp::Oversampler over; dsp::Biquad push, in; std::array<double, 3> hold {}, grid {}, heat {}, wire {}; dsp::Biquad bass, belly, mid, treble, top[2]; double block = 0.0;
    void clear() noexcept { over.reset(); for (auto* b : { &push, &in, &bass, &belly, &mid, &treble, &top[0], &top[1] }) b->reset(); hold.fill (0.0); grid.fill (0.0); heat.fill (0.0); wire.fill (0.0); block = 0.0; }
};

class FourWeirs : public Frame
{
public:
    enum Param { drive, levels, bass, middle, treble, gain, push, presence, hush, boost, boostOn };
    using Frame::Frame;
    double tailSeconds() const noexcept override { return 0.15; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Gain"; }
    float readout (int) const noexcept override { return hush_.shown(); }

private:
    static constexpr int kTimes = 4;
    void build() override
    {
        static const Valve first (300.0, 100.0e3, 1.5e3, 68.0e3), second (300.0, 100.0e3, 820.0, 220.0e3), third (320.0, 150.0e3, 2.7e3, 330.0e3); valve_[0] = &first; valve_[1] = &second; valve_[2] = &third;
        for (auto& s : sides_.side) s.over.setFactor (kTimes); fet_.set (2.2, 0.8); for (auto* g : { &front_, &out_, &one_, &two_, &three_ }) g->prepare (fs_, 14.0); hush_.prepare (fs_); door_.prepare (fs_);
    }
    void clear() noexcept override { sides_.clear(); hush_.clear(); }
    int asked() const noexcept { return choice (gain) + 2 * choice (push) + 4 * choice (presence); }
    void aim (bool now) noexcept override { hush_.set (part (hush)); door_.ask (asked(), now); steer (now); }
    void steer (bool now) noexcept
    {
        const int is = door_.program(); const bool high = is & 1, pushed = is & 2; const int top = is / 4; const double d = part (drive), rate = kTimes * fs_, e = d * d;
        // The gain of the front, then of each valve; the way from clean to full is shared out so that the last one bends first.
        front_.aim (dsp::dbToGain (20.0 * std::min (1.0, 1.15 * d)), now); const double g[3] { high ? dsp::dbToGain (-34.5 + 30.0 * d) : dsp::dbToGain (-36.0 + 21.0 * d), dsp::dbToGain (high ? -30.0 + 13.0 * d : -33.0 + 9.0 * d), dsp::dbToGain (high ? -27.0 + 10.0 * d : -29.0 + 7.0 * d) }; Glide* const glide[3] { &one_, &two_, &three_ };
        const double lows[3] { high ? 38.0 + 112.0 * d : 24.0 + 40.0 * e, high ? 48.0 + 92.0 * d : 18.0 + 34.0 * e, high ? 26.0 + 44.0 * d : 14.0 + 14.0 * d }, tops[3] { high ? 16000.0 - 5500.0 * d : 19000.0 - 5000.0 * d, high ? 13500.0 - 5000.0 * d : 17000.0 - 6000.0 * d, high ? 11000.0 - 3000.0 * d : 14000.0 - 4000.0 * d };
        for (size_t k = 0; k < 3; ++k) { glide[k]->aim (g[k], now); weir_[k].low = 1.0 - std::exp (-2.0 * kPi * lows[k] / rate); weir_[k].dull = 1.0 - std::exp (-2.0 * kPi * tops[k] / rate); weir_[k].charge = 1.0 - std::exp (-1.0 / ((high ? 0.0022 : 0.0060) * rate)); weir_[k].warm = 1.0 - std::exp (-1.0 / ((high ? 0.0035 : 0.0150) * rate)); }
        const double b = 2.0 * part (bass) - 1.0, m = 2.0 * part (middle) - 1.0, t = 2.0 * part (treble) - 1.0;
        for (auto& s : sides_.side)
        {
            s.in.highpass (fs_, 14.0, 0.7); if (pushed) s.push.peak (rate, high ? 820.0 : 680.0, 0.62, 8.0); else s.push.bypass();
            // Bass is a shelf that swells above its corner when it is turned up, and a plain cut when it is turned down. Middle draws together as it goes up.
            s.bass.lowShelf (fs_, high ? 150.0 : 125.0, 0.72, b > 0.0 ? 9.0 * b : 15.0 * b); s.belly.peak (fs_, 115.0, 0.9, b > 0.0 ? 4.0 * b : 0.0); s.mid.peak (fs_, 610.0 + 170.0 * m, 0.62 + 0.25 * std::abs (m), 12.0 * m); s.treble.highShelf (fs_, 2300.0, 0.62, 14.0 * t);
            // -, middle, +
            static constexpr double corner[3] { 4700.0, 7000.0, 13500.0 }, lift[3] { -1.0, 1.0, 5.5 }; s.top[0].lowpass (fs_, std::min (corner[top], 0.45 * fs_), top == 0 ? 0.62 : 0.78); s.top[1].highShelf (fs_, 3300.0, 0.7, lift[top]);
        }
        // As loud as it came at every place of Drive, as well as a table of seven places knows it.
        static constexpr double even[2][7] { { 6.0, -4.1, -14.3, -22.2, -26.5, -28.6, -29.2 }, { 1.0, -11.3, -20.7, -26.5, -28.7, -29.0, -29.1 } }; const double x = 6.0 * d; const int i = std::min (5, (int) x); const double level = part (levels), taper = level <= 0.0 ? 0.0 : dsp::dbToGain (44.0 * (std::pow (level, 0.42) - std::pow (0.5, 0.42)));
        out_.aim (taper * dsp::dbToGain (even[high][i] + (x - i) * (even[high][i + 1] - even[high][i]) + (on (boostOn) ? value (boost) : 0.0)), now);
    }
    void tick() noexcept override { if (door_.tick()) { sides_.clear(); steer (false); } for (auto* g : { &front_, &out_, &one_, &two_, &three_ }) g->tick(); hush_.tick(); }
    void run (float* l, float* r, int n) noexcept override
    {
        std::array<std::array<float, 5>, kGrid> d; std::array<double, kGrid> quiet;
        for (int i = 0; i < n; ++i) { hush_.hear (0.5 * (l[i] + r[i])); quiet[(size_t) i] = hush_.gain (place() + i); d[(size_t) i] = { front_.next(), one_.next(), two_.next(), three_.next(), out_.next() * (door_.open() ? 1.0f : door_.at (place() + i)) }; }
        sides_.run (l, r, n, fs_, [&] (WeirSide& s, float* x, int count) { for (int i = 0; i < count; ++i) x[i] = play (s, x[i], quiet[(size_t) i], d[(size_t) i]); });
    }
    float play (WeirSide& s, float x, double quiet, const std::array<float, 5>& d) noexcept
    {
        const double in = s.in.process (x) * quiet * kVolts;
        double y = s.over.process (in, [&] (double v)
        {
            v = s.push.process (fet_.run (0.5 * d[0] * v) * 2.0);                  // half the front's gain stands in front of the transistor, half behind it; Push hears what comes out
            for (size_t k = 0; k < 3; ++k)
            {
                const Weir& w = weir_[k]; const Valve& t = *valve_[k];
                // The capacitor between two stages: slow for the signal, quick when the grid draws current, and then it holds the grid down.
                s.wire[k] += w.dull * (v - s.wire[k]); const double at = s.wire[k] * d[k + 1] * (k == 0 ? 2.2 : 1.0) - s.hold[k]; s.hold[k] += w.low * at; const double over = at - s.heat[k] - (t.bias() - 0.35); if (over > 0.0) s.hold[k] += w.charge * over;
                const double p = t.at (at - t.bias() - s.heat[k]) - t.rest(); s.heat[k] += w.warm * (std::clamp (-p * 0.0030, -0.5, 0.9) - s.heat[k]); v = -p;      // turned over by the next one
            }
            return v;
        });
        y /= 60.0; s.block += 0.0016 * (y - s.block); y -= s.block; for (auto* b : { &s.bass, &s.belly, &s.mid, &s.treble, &s.top[0], &s.top[1] }) y = b->process (y); return (float) (y * d[4]);
    }

    std::array<const Valve*, 3> valve_ {}; std::array<Weir, 3> weir_; Sides<WeirSide> sides_; Fet fet_; Hush hush_; Glide front_, out_, one_, two_, three_; Door door_;
};
} // namespace

void addFourWeirs (Registry& r)
{
    EffectInfo i;
    i.id = "drive.four-weirs"; i.name = "Four Weirs"; i.reference = "Strymon Riverside"; i.category = "Drive";
    i.note = "All of the pedal: the transistor in front with up to 20 dB, three stages after valve circuits, both gain channels, Push, three active tone controls behind the drive, the three places of Presence, the expander and the boost of up to 6 dB. From the manual, pages 2 to 7 and 22: that order, that Drive tunes several things at once, that Low is open and a little loose at the end and High is tight, that Push is a middle band right behind the front, that Bass is a shelf with a bell and Middle a bell. "
             "Not printed, and so our own: the valves (12AX7 halves with usual resistors), all gains behind the front, corners, the reach of the tone controls in dB and what the expander listens to. The switch for the boost stands for the foot switch at its socket.";
    i.params = {
        dial ("drive", "Drive", 3.4f), dial ("level", "Level", 5.0f), dial ("bass", "Bass", 5.0f), dial ("middle", "Middle", 5.0f), dial ("treble", "Treble", 5.0f), pick ("gain", "Gain", { "Low", "High" }, 0), pick ("push", "Push", { "Normal", "Mid" }, 0),
        pick ("presence", "Presence", { "-", "Middle", "+" }, 1), dial ("noise", "Noise Reduction", 0.0f), decibels ("boost", "Boost Level", 0.0f, 6.0f, 3.0f), pick ("booston", "Boost", { "Off", "On" }, 0),
    };
    add<FourWeirs> (r, i);
}
} // namespace mr::strymon
