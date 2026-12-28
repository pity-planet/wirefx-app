// Three and a Room: three amplifiers, each with three cabinets of its own, in a room, after the Strymon Iridium.
//
// Every amplifier is written out by itself, in volts, in the order of its schematic; no list of parts is shared:
//   round   stage > tone stack with a middle dial > volume > stage > splitter > two 6V6, a rectifier that gives way, feedback
//   chime   stage > volume with its bright capacitor > stage and follower > tone stack without a middle dial > splitter with the cut
//           between its two sides > four EL84 on a common cathode, nothing fed back
//   punch   bright stage > volume with its bright capacitor > stage and follower > tone stack > splitter > four EL34, feedback; past two
//           o'clock another stage that the original never had
// The tone stacks are solved as networks from the parts that the makers print, so the dials lean on each other as they do there. A
// coupling capacitor charges when the grid behind it draws current; the supply sinks; the loudspeaker asks for more voltage where
// its impedance is high, and gets it, the less the amplifier feeds back.
//
//   in > gain (3 to 7 dB, where the pedal has its transistor: a number here, without a curve) > amplifier > cabinet (BoxesAndRooms.h) > + room, whose end goes round again > out
#include "BoxesAndRooms.h"
#include "PedalParts.h"

#include "../modulation/Net.h"

namespace mr::strymon
{
namespace
{
constexpr int kTimes = 8;
using Net = modulation::Net;
double audio (double x) noexcept { return (std::pow (81.0, x) - 1.0) / 80.0; }

// A grid behind a capacitor. The signal is `volts` at the open grid; `slow` lets go of the lows, `fast` fills up when the grid draws.
struct Grid
{
    double held = 0.0; void clear() noexcept { held = 0.0; }
    double run (double volts, double bias, double slow, double fast) noexcept { const double g = volts - held; held += slow * g; const double over = g - bias + 0.25; if (over > 0.0) held += fast * over; return g; }
};
// The two output tubes, or pairs of them, and what stands around them. Currents in units of the most one side can give.
struct Pair
{
    double cold = 0.3, reach = 30.0, knee = 0.5;             // how far they are open at rest; volts at the grid from shut to full; how early the end is felt
    double sinks = 0.0, rises = 0.0, falls = 0.0;            // of the supply; and how quickly
    double warms = 0.0, warm = 0.0;                          // a common cathode: the more they draw the colder they stand
    static double flow (double v) noexcept { const double u = 0.5 * (v + std::sqrt (v * v + 0.0144)); return u * std::sqrt (u); }
};
struct PairState
{
    double supply = 0.0, cathode = 0.0; Grid up, down; void clear() noexcept { supply = cathode = 0.0; up.clear(); down.clear(); }
    double run (const Pair& p, double a, double b, double slow, double fast) noexcept          // volts at the two grids, opposite
    {
        const double rest = p.cold - cathode, room = p.reach * (1.0 - rest), x = up.run (a, room, slow, fast) / p.reach, y = down.run (b, room, slow, fast) / p.reach, top = 1.0 - supply;
        const auto side = [&] (double v) { const double i = Pair::flow (std::min (v, 1.0 + 0.06 * std::tanh ((v - 1.0) / 0.06)) - 0.35 * supply); return i; };
        const double i = side (rest + x), j = side (rest + y), drawn = i + j; supply += (p.sinks * drawn > supply ? p.rises : p.falls) * (p.sinks * drawn - supply); cathode += p.warm * (p.warms * (drawn - 2.0 * Pair::flow (p.cold)) - cathode);
        // The plate cannot go below what the tube needs: the curve ends there.
        const double v = 1.22 * (i - j), w = v / top; const double q = w * w; return v / std::sqrt (std::sqrt (1.0 + p.knee * q + q * q));
    }
};
// The splitter: a pair of triodes with a common tail. What one half gains the other loses, one a little less than the other.
struct Splitter { double gain = 25.0, most = 70.0; void run (double v, double& a, double& b) const noexcept { const double s = gain * v / most, t = most * s / std::sqrt (1.0 + s * s * (1.0 + 0.08 * s / (1.0 + std::abs (s)))); a = -t; b = 0.94 * t; } };

struct AmpDials { double drive = 0.5, bass = 0.5, middle = 0.5, treble = 0.5; };
inline double pace (double hz, double rate) noexcept { return 1.0 - std::exp (-2.0 * kPi * hz / rate); }
inline double lag (double seconds, double rate) noexcept { return 1.0 - std::exp (-1.0 / (seconds * rate)); }

// What only the valves of an amplifier remember, one for each side.
struct Tubes { std::array<Grid, 5> grid; std::array<double, 10> z {}; PairState pair; double back = 0.0; void clear() noexcept { for (auto& g : grid) g.clear(); z.fill (0.0); pair.clear(); back = 0.0; } };
struct Common { double rate = 192000.0; double slow (double hz) const noexcept { return pace (hz, rate); } };

// --- round -------------------------------------------------------------------------------
struct Round : Common
{
    const Valve* one = nullptr; const Valve* two = nullptr; Pair pair { 0.34, 34.0, 0.55, 0.17 }; Splitter split { 26.0, 62.0 }; std::array<Net, 2> stack; int top = 0, low = 0, bassAt = 0, middleAt = 0, volHigh = 0, volLow = 0; double jfet = 1.0;
    std::array<double, 7> k {};       // what the filters below take in one step
    void prepare (double r)
    {
        rate = r; k = { slow (6.0), lag (0.020, rate), lag (0.040, rate), pace (14000.0, rate), slow (9.0), lag (0.045, rate), pace (13500.0, rate) }; static const Valve a (260.0, 100.0e3, 1.5e3, 34.0e3), b (260.0, 100.0e3, 1.64e3, 200.0e3); one = &a; two = &b; pair.rises = lag (0.028, r); pair.falls = lag (0.11, r);
        for (auto& n : stack)
        {
            n = Net(); n.input ("plate"); n.R ("plate", "a", 38.5e3); n.C ("a", "h", 250.0e-12); n.R ("a", "x", 100.0e3); n.C ("x", "l", 100.0e-9); n.C ("x", "m", 47.0e-9);
            top = n.variable ("h", "w", 125.0e3); low = n.variable ("w", "l", 125.0e3); bassAt = n.variable ("l", "m", 50.0e3); middleAt = n.variable ("m", "0", 6.8e3); volHigh = n.variable ("w", "g", 800.0e3); volLow = n.variable ("g", "0", 200.0e3); n.output ("g"); [[maybe_unused]] const bool good = n.prepare (r); assert (good);
        }
    }
    void clear() noexcept { for (auto& n : stack) n.reset(); }
    void dials (const AmpDials& d) noexcept
    {
        const double t = std::pow (d.treble, 1.6), v = 0.0012 + 0.9988 * std::pow (d.drive, 3.3); jfet = dsp::dbToGain (7.0 * std::max (0.0, d.drive - 0.45) / 0.55);
        // The middle dial: 6.8k at noon, as the resistor that the maker soldered in, and 25k at its end.
        const double m = d.middle <= 0.5 ? 6.8e3 * (0.012 + 0.988 * std::pow (2.0 * d.middle, 1.6)) : 6.8e3 * std::pow (25.0 / 6.8, 2.0 * d.middle - 1.0);
        for (auto& n : stack) { n.set (top, 250.0e3 * (1.0 - t) + 200.0); n.set (low, 250.0e3 * t + 200.0); n.set (bassAt, 250.0e3 * audio (d.bass) + 200.0); n.set (middleAt, m); n.set (volHigh, 1.0e6 * (1.0 - v) + 200.0); n.set (volLow, 1.0e6 * v + 200.0); }
    }
    double run (Tubes& s, size_t c, double x) noexcept
    {
        double v = one->at (s.grid[0].run (x * jfet, one->bias(), k[0], k[1]) - one->bias()) - one->rest(); v = stack[c].process (v);
        v = two->at (s.grid[1].run (v, two->bias(), k[0], k[2]) - two->bias()) - two->rest();
        s.z[0] += k[3] * (v - s.z[0]); double a, b; split.run (0.110 * s.z[0] - 0.40 * s.back, a, b); const double y = s.pair.run (pair, a, b, k[4], k[5]);
        s.z[1] += k[6] * (y - s.z[1]); s.back = s.z[1]; return s.z[1];
    }
};

// --- chime -------------------------------------------------------------------------------
struct Chime : Common
{
    const Valve* one = nullptr; const Valve* two = nullptr; Pair pair { 0.62, 14.5, 1.10, 0.09, 0.0, 0.0, 0.16, 0.0 }; Splitter split { 27.0, 46.0 }; std::array<Net, 2> stack, volume; int top = 0, low = 0, bassAt = 0, volHigh = 0, volLow = 0; double kCut = 0.1, cut = 0.5, jfet = 1.0, push = 0.0;
    std::array<double, 7> k {};       // what the filters below take in one step
    void prepare (double r)
    {
        rate = r; k = { pace (520.0, rate), slow (7.0), lag (0.020, rate), lag (0.036, rate), slow (10.0), lag (0.060, rate), pace (14000.0, rate) }; static const Valve a (275.0, 220.0e3, 1.5e3, 68.0e3), b (290.0, 100.0e3, 1.5e3, 150.0e3); one = &a; two = &b; pair.rises = lag (0.020, r); pair.falls = lag (0.09, r); pair.warm = lag (0.045, r);
        for (auto& n : volume) { n = Net(); n.input ("plate"); n.R ("plate", "p", 52.0e3); n.C ("p", "h", 22.0e-9); volHigh = n.variable ("h", "g", 250.0e3); volLow = n.variable ("g", "0", 250.0e3); n.C ("h", "g", 47.0e-12); n.output ("g"); [[maybe_unused]] const bool good = n.prepare (r); assert (good); }
        for (auto& n : stack)
        {
            n = Net(); n.input ("cathode"); n.R ("cathode", "a", 700.0); n.C ("a", "h", 50.0e-12); n.R ("a", "x", 100.0e3); n.C ("x", "l", 22.0e-9); n.C ("x", "m", 22.0e-9); top = n.variable ("h", "w", 500.0e3); low = n.variable ("w", "l", 500.0e3); bassAt = n.variable ("l", "m", 500.0e3); n.R ("m", "0", 10.0e3); n.R ("w", "0", 800.0e3); n.output ("w"); [[maybe_unused]] const bool good = n.prepare (r); assert (good);
        }
    }
    void clear() noexcept { for (auto& n : stack) n.reset(); for (auto& n : volume) n.reset(); }
    void dials (const AmpDials& d) noexcept
    {
        const double v = 0.0008 + 0.9992 * std::pow (d.drive, 3.2); jfet = dsp::dbToGain (3.0 * d.drive); const double over = std::max (0.0, d.drive - 0.62) / 0.38; push = over * over * (3.0 - 2.0 * over); cut = d.middle; kCut = pace (15500.0 * std::pow (0.058, cut), rate);
        for (auto& n : volume) { n.set (volHigh, 500.0e3 * (1.0 - v) + 200.0); n.set (volLow, 500.0e3 * v + 200.0); } for (auto& n : stack) { n.set (top, 1.0e6 * (1.0 - d.treble) + 200.0); n.set (low, 1.0e6 * d.treble + 200.0); n.set (bassAt, 1.0e6 * audio (d.bass) + 200.0); }
    }
    double run (Tubes& s, size_t c, double x) noexcept
    {
        // The boost that comes in towards the end of the dial: 13 dB from the middle on, nothing for the lows.
        s.z[5] += k[0] * (x - s.z[5]); x = jfet * (x + push * 3.4 * (x - s.z[5]));
        double v = one->at (s.grid[0].run (x, one->bias(), k[1], k[2]) - one->bias()) - one->rest(); v = volume[c].process (v);
        v = two->at (s.grid[1].run (v, two->bias(), k[1], k[3]) - two->bias()) - two->rest();
        // The follower takes its current from the stage before it, and more so on the way up.
        v = v > 0.0 ? v / (1.0 + v / 260.0) : v; v = stack[c].process (v); double a, b; split.run (0.21 * v, a, b);
        // Cut: a capacitor of 4.7 nF and a dial from one side to the other. Only what is opposite on the two sides, and that is the sound, is lost in it.
        s.z[0] += kCut * (a - s.z[0]); s.z[1] += kCut * (b - s.z[1]); const double open = 0.055 * (1.0 - cut); const double y = s.pair.run (pair, s.z[0] + open * (a - s.z[0]), s.z[1] + open * (b - s.z[1]), k[4], k[5]);
        s.z[2] += k[6] * (y - s.z[2]); return s.z[2];
    }
};

// --- punch -------------------------------------------------------------------------------
struct Punch : Common
{
    const Valve* one = nullptr; const Valve* two = nullptr; const Valve* more = nullptr; Pair pair { 0.27, 42.0, 0.25, 0.08 }; Splitter split { 30.0, 92.0 }; std::array<Net, 2> stack, volume; int top = 0, low = 0, bassAt = 0, midHigh = 0, midLow = 0, volHigh = 0, volLow = 0; double jfet = 1.0, hot = 0.0;
    std::array<double, 13> k {};       // what the filters below take in one step
    void prepare (double r)
    {
        rate = r; k = { pace (92.0, rate), slow (7.0), lag (0.020, rate), pace (170.0, rate), slow (30.0), lag (0.014, rate), pace (7000.0, rate), slow (8.0), lag (0.030, rate), slow (11.0), lag (0.040, rate), pace (11500.0, rate), pace (3400.0, rate) }; static const Valve a (300.0, 100.0e3, 2.7e3, 68.0e3), b (300.0, 100.0e3, 820.0, 235.0e3), m (300.0, 100.0e3, 10.0e3, 470.0e3); one = &a; two = &b; more = &m; pair.rises = lag (0.012, r); pair.falls = lag (0.07, r);
        for (auto& n : volume) { n = Net(); n.input ("plate"); n.R ("plate", "p", 42.0e3); n.C ("p", "h", 22.0e-9); volHigh = n.variable ("h", "w", 500.0e3); volLow = n.variable ("w", "0", 500.0e3); n.C ("h", "w", 4.7e-9); n.R ("w", "g", 470.0e3); n.C ("w", "g", 470.0e-12); n.R ("g", "0", 470.0e3); n.output ("g"); [[maybe_unused]] const bool good = n.prepare (r); assert (good); }
        for (auto& n : stack)
        {
            n = Net(); n.input ("cathode"); n.R ("cathode", "a", 620.0); n.C ("a", "h", 500.0e-12); n.R ("a", "x", 33.0e3); n.C ("x", "l", 22.0e-9); n.C ("x", "m", 22.0e-9); top = n.variable ("h", "w", 125.0e3); low = n.variable ("w", "l", 125.0e3); bassAt = n.variable ("l", "q", 500.0e3); midHigh = n.variable ("q", "m", 12.5e3); midLow = n.variable ("m", "0", 12.5e3); n.R ("w", "0", 900.0e3); n.output ("w"); [[maybe_unused]] const bool good = n.prepare (r); assert (good);
        }
    }
    void clear() noexcept { for (auto& n : stack) n.reset(); for (auto& n : volume) n.reset(); }
    void dials (const AmpDials& d) noexcept
    {
        // Two o'clock, seven tenths of the way, is the whole volume of the original; from there the stage of our own comes in.
        const double x = std::min (1.0, d.drive / 0.7), v = 0.0004 + 0.9996 * std::pow (x, 3.4), over = std::max (0.0, d.drive - 0.7) / 0.3; hot = over * (2.0 - over); jfet = dsp::dbToGain (4.0 * x);
        for (auto& n : volume) { n.set (volHigh, 1.0e6 * (1.0 - v) + 200.0); n.set (volLow, 1.0e6 * v + 200.0); }
        for (auto& n : stack) { n.set (top, 250.0e3 * (1.0 - d.treble) + 200.0); n.set (low, 250.0e3 * d.treble + 200.0); n.set (bassAt, 1.0e6 * audio (d.bass) + 200.0); n.set (midHigh, 25.0e3 * (1.0 - d.middle) + 100.0); n.set (midLow, 25.0e3 * d.middle + 100.0); }
    }
    double run (Tubes& s, size_t c, double x) noexcept
    {
        // 0.68 uF and 2.7k: this cathode lets go below 90 Hz, and the lows have only half the gain.
        x *= jfet; s.z[4] += k[0] * (x - s.z[4]); x -= 0.52 * s.z[4]; double v = one->at (s.grid[0].run (x, one->bias(), k[1], k[2]) - one->bias()) - one->rest();
        if (hot > 0.0) { s.z[5] += k[3] * (v - s.z[5]); const double w = more->at (s.grid[1].run (0.085 * (v - s.z[5]), more->bias(), k[4], k[5]) - more->bias()) - more->rest(); s.z[6] += k[6] * (-w - s.z[6]); v += hot * (1.1 * s.z[6] - 0.4 * v); }
        v = volume[c].process (v); v = two->at (s.grid[2].run (v, two->bias(), k[7], k[8]) - two->bias()) - two->rest(); v = v > 0.0 ? v / (1.0 + v / 340.0) : v; v = stack[c].process (v);
        double a, b; split.run (0.25 * v - 0.40 * s.back, a, b); const double y = s.pair.run (pair, a, b, k[9], k[10]);
        // Presence stands where most leave it: less of the highs is fed back.
        s.z[0] += k[11] * (y - s.z[0]); s.z[1] += k[12] * (s.z[0] - s.z[1]); s.back = 0.45 * s.z[0] + 0.55 * s.z[1]; return s.z[0];
    }
};

struct AmpSide { dsp::Oversampler over; Tubes tubes; std::array<dsp::Biquad, 2> load; dsp::OnePole flat; size_t at = 0; void clear() noexcept { over.reset(); tubes.clear(); for (auto& l : load) l.reset(); flat.reset(); } };

class ThreeAndRoom : public Frame
{
public:
    enum Param { amp, cab, drive, level, bass, middle, treble, room, size, output, line, trim };
    using Frame::Frame;
    double tailSeconds() const noexcept override { static constexpr double last[3] { 0.55, 0.9, 1.7 }; return part (room) > 0.0 ? last[choice (size)] : 0.2; }

private:
    void build() override
    {
        round_.prepare (kTimes * fs_); chime_.prepare (kTimes * fs_); punch_.prepare (kTimes * fs_); for (auto& s : side_) s.over.setFactor (kTimes);
        const auto& plans = boxPlans(); for (size_t k = 0; k < 9; ++k) boxes_[k].prepare ({ boxResponse (plans[k], fs_) }); for (int k = 0; k < 3; ++k) { auto r = roomResponse (k, fs_); rooms_[(size_t) k].prepare ({ r.all, r.late }); }
        for (auto& e : echo_) e.assign (kGrid, 0.0f); for (auto* g : { &volume_, &air_ }) g->prepare (fs_, 14.0); for (auto& g : dial_) g.prepare (fs_, 40.0); door_.prepare (fs_);
    }
    void clear() noexcept override
    {
        round_.clear(); chime_.clear(); punch_.clear(); for (auto& s : side_) s.clear(); for (auto& b : boxes_) b.reset(); for (auto& r : rooms_) r.reset(); for (auto& e : echo_) std::fill (e.begin(), e.end(), 0.0f); echoAt_ = 0; one_ = true; alike_ = 0;
    }
    int asked() const noexcept { return choice (amp) + 3 * choice (cab) + 9 * choice (size) + 27 * choice (output); }
    void aim (bool now) noexcept override { door_.ask (asked(), now); steer (now); }
    void steer (bool now) noexcept
    {
        const int a = door_.program() % 3, mode = door_.program() / 27; const double v[4] { part (drive), part (bass), part (middle), part (treble) }; for (size_t k = 0; k < 4; ++k) dial_[k].aim (v[k], now); set (now);
        const double l = part (level), taper = l <= 0.0 ? 0.0 : dsp::dbToGain (44.0 * (std::pow (l, 0.42) - std::pow (0.5, 0.42))); volume_.aim (taper * dsp::dbToGain (value (trim)) * (mode == 1 ? 1.0 : dsp::dbToGain (even (a, part (drive)))), now); const double r = part (room); air_.aim (0.95 * r * (0.35 + 0.65 * r), now); in_ = kVolts * (on (line) ? 0.3162 : 1.0);
        // What the loudspeaker asks for: a hump where it swings by itself, and more and more above.
        static constexpr double hump[3] { 96.0, 78.0, 112.0 }, wide[3] { 1.3, 1.5, 1.1 }, high[3] { 2.6, 5.5, 3.4 }, lift[3] { 2.6, 5.0, 3.2 }; for (auto& s : side_) { s.load[0].peak (fs_, hump[a], wide[a], high[a]); s.load[1].highShelf (fs_, 2600.0, 0.5, lift[a]); s.flat.set (fs_, 12.0); }
    }
    // As loud whatever Drive says, as the pedal does it.
    static double even (int a, double d) noexcept { static constexpr double table[3][7] { { 0.0, -9.1, -20.6, -23.4, -24.0, -24.2, -24.3 }, { -12.0, -21.0, -24.4, -24.8, -24.9, -24.9, -24.9 }, { -14.2, -23.9, -25.2, -25.4, -26.0, -25.9, -26.1 } }; const double x = 6.0 * d; const int i = std::min (5, (int) x); return table[a][i] + (x - i) * (table[a][i + 1] - table[a][i]); }
    void set (bool now) noexcept
    {
        AmpDials d { dial_[0].end(), dial_[1].end(), dial_[2].end(), dial_[3].end() }; const int a = door_.program() % 3; (void) now; if (a == 0) round_.dials (d); else if (a == 1) chime_.dials (d); else punch_.dials (d);
    }
    void tick() noexcept override
    {
        if (door_.tick()) { clear(); for (auto& g : dial_) g.snap(); steer (true); } bool moves = false; for (auto& g : dial_) { moves = moves || ! g.still (g.goal()); g.tick(); } if (moves) set (false); volume_.tick(); air_.tick();
    }
    void play (size_t c, const float* x, float* y, int n) noexcept
    {
        auto& s = side_[c]; const int a = door_.program() % 3; const auto all = [&] (auto& it) { for (int i = 0; i < n; ++i) { double v = s.over.process (in_ * x[i], [&] (double u) { return it.run (s.tubes, c, u); }); v = s.flat.high (v); for (auto& l : s.load) v = l.process (v); y[i] = (float) v; } }; if (a == 0) all (round_); else if (a == 1) all (chime_); else all (punch_);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const int at = door_.program(), mode = at / 27; float x[2][kGrid], y[2][kGrid], dead[2][kGrid], late[2][kGrid];
        if (mode == 1) for (int i = 0; i < n; ++i) { x[0][i] = l[i]; x[1][i] = r[i]; }
        else
        {
            // One amplifier plays both sides as long as they are the same.
            const bool same = std::equal (l, l + n, r); if (! same && one_) { side_[1] = side_[0]; round_.stack[1] = round_.stack[0]; chime_.stack[1] = chime_.stack[0]; chime_.volume[1] = chime_.volume[0]; punch_.stack[1] = punch_.stack[0]; punch_.volume[1] = punch_.volume[0]; one_ = false; }
            play (0, l, x[0], n); if (one_) std::copy_n (x[0], n, x[1]); else { play (1, r, x[1], n); if (same && std::equal (x[0], x[0] + n, x[1])) { if ((alike_ += n) > (int) fs_) { one_ = true; alike_ = 0; } } else alike_ = 0; }
        }
        for (int i = 0; i < n; ++i) { const float g = volume_.next() * (door_.open() ? 1.0f : door_.at (place() + i)); x[0][i] *= g; x[1][i] *= g; }
        if (mode == 2) { std::copy_n (x[0], n, y[0]); std::copy_n (x[1], n, y[1]); } else { float* const a[1] { y[0] }; float* const b[1] { y[1] }; boxes_[(size_t) (3 * (at % 3) + (at / 3) % 3)].process (x[0], x[1], a, b, n); }
        // The room hears the box and the end of itself, sixteen samples later.
        float z[2][kGrid]; for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) z[c][i] = 0.5f * (y[0][i] + y[1][i]) + echo_[(size_t) c][(size_t) ((echoAt_ + i) % kGrid)]; float* const a[2] { dead[0], late[0] }; float* const b[2] { dead[1], late[1] }; rooms_[(size_t) ((at / 9) % 3)].process (z[0], z[1], a, b, n);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) echo_[(size_t) c][(size_t) ((echoAt_ + i) % kGrid)] = late[1 - c][i]; echoAt_ = (echoAt_ + n) % kGrid;
        for (int i = 0; i < n; ++i) { const float g = air_.next(); l[i] = y[0][i] + g * dead[0][i]; r[i] = y[1][i] + g * dead[1][i]; }
    }

    Round round_; Chime chime_; Punch punch_; std::array<AmpSide, 2> side_; std::array<file::Convolver, 9> boxes_; std::array<file::Convolver, 3> rooms_; std::array<std::vector<float>, 2> echo_; int echoAt_ = 0, alike_ = 0; bool one_ = true; double in_ = kVolts; Glide volume_, air_; std::array<Glide, 4> dial_; Door door_;
};
} // namespace

void addThreeAndRoom (Registry& r)
{
    EffectInfo i;
    i.id = "amp.three-and-room"; i.name = "Three and a Room"; i.reference = "Strymon Iridium"; i.category = "Amp";
    i.note = "The whole pedal: three amplifiers, for each of them its three cabinets, and the room in three sizes. It carries its loudspeakers, so no cabinet belongs behind it unless Output Mode is Cab Bypass. From the manual, pages 6 to 9, 13 to 17, 32, 35 and 42 to 44: a Deluxe Reverb's Normal channel with a middle dial that is the original's resistor at noon, the Brilliant channel of an AC30 with Middle as its cut and a boost that keeps the lows out towards the end of Drive, a Plexi 1959 whose whole volume is at two o'clock and more gain beyond it; the makes of the nine cabinets and drivers; a room of 256 ms responses that a reverb draws out; Line with 10 dB more room; Level Trim from -20 to +3 dB. "
             "The tone stacks are those of the makers' schematics. The transistor in front of the pedal is a gain without a curve of its own. Ours are the valves, transformers and supplies, the microphones, the size of the boxes where the maker names a custom one, the three rooms and all levels. For the CTS of the Deluxe, the Jensen C10NS and the Celestion T652 no data were found; a relative of the same make stands in with their resonance.";
    i.params = {
        pick ("amp", "Amp", { "Round", "Chime", "Punch" }, 0), pick ("cab", "Cab", { "A", "B", "C" }, 0), dial ("drive", "Drive", 3.0f), dial ("level", "Level", 5.0f), dial ("bass", "Bass", 4.5f), dial ("middle", "Middle", 5.0f), dial ("treble", "Treble", 5.5f), dial ("room", "Room", 2.5f),
        pick ("roomsize", "Room Size", { "Small", "Medium", "Large" }, 1), pick ("output", "Output Mode", { "Normal", "Amp Bypass", "Cab Bypass" }, 0), pick ("input", "Input Level", { "Instrument", "Line" }, 0), decibels ("trim", "Level Trim", -20.0f, 3.0f, 0.0f),
    };
    add<ThreeAndRoom> (r, i);
}
} // namespace mr::strymon
