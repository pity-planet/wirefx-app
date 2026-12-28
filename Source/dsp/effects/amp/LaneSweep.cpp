#include "LaneSweep.h"
#include <atomic>

#include "../../core/Dsp.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace mr::amp::lane
{
namespace
{
constexpr int kRate = 2000;
// Looked up when an amp is made and only read afterwards: a static inside the function would wait for a lock on the audio thread.
std::atomic<const TubeConstants*> found { nullptr };
const TubeConstants& half() noexcept { return *found.load (std::memory_order_relaxed); }
void lookUp() { found.store (findTube ("12AX7"), std::memory_order_relaxed); }

struct Look { double plate, byGrid, byPlate, grid, gridSlope; };
Look look (double grid, double plate) noexcept
{
    const auto& t = half(); plate = std::max (plate, 0.0);
    const double root = std::sqrt (t.kvb + plate * plate), x = t.kp * (1.0 / t.mu + grid / root), soft = x > 60.0 ? x : std::log1p (std::exp (x)), share = 1.0 / (1.0 + std::exp (-std::min (x, 60.0)));
    const double e = plate / t.kp * soft, amps = 2.0 / t.kg1 * std::pow (std::max (e, 1.0e-12), t.ex), slope = t.ex * amps / std::max (e, 1.0e-12);
    Look o; o.plate = amps; o.byGrid = slope * plate * share / root; o.byPlate = slope * (soft / t.kp - plate * plate * share * grid / (root * root * root)) + 1.0e-9;
    const double open = std::max (grid + 0.3, 0.0); o.grid = 6.0e-4 * open * std::sqrt (open) * open; o.gridSlope = 6.0e-4 * 2.5 * open * std::sqrt (open) + 1.0e-10;
    return o;
}
} // namespace

void SlowNet::step (double seconds) noexcept
{
    const int n = free_;
    for (int round = 0; round < 30; ++round)
    {
        double a[kFree][kFree + 1] {};
        // Row: what leaves the node. Last column: the same with the sign turned.
        const auto join = [&] (int from, int to, double amps, double byFrom, double byTo)
        {
            if (from < kFree) { a[from][n] -= amps; a[from][from] += byFrom; if (to < kFree) a[from][to] += byTo; }
            if (to < kFree)   { a[to][n] += amps; a[to][to] -= byTo; if (from < kFree) a[to][from] -= byFrom; }
        };
        for (int i = 0; i < rs_; ++i) { const auto& r = r_[(size_t) i]; join (r.a, r.b, r.g * (v_[(size_t) r.a] - v_[(size_t) r.b]), r.g, -r.g); }
        for (int i = 0; i < cs_; ++i) { const auto& c = c_[(size_t) i]; const double g = c.farads / seconds; join (c.a, c.b, g * (v_[(size_t) c.a] - v_[(size_t) c.b] - c.volts), g, -g); }
        for (int i = 0; i < ts_; ++i)
        {
            const auto& t = t_[(size_t) i]; const auto l = look (v_[(size_t) t.g] - v_[(size_t) t.k], v_[(size_t) t.p] - v_[(size_t) t.k]);
            join (t.p, t.k, l.plate, l.byPlate, -l.byPlate - l.byGrid); if (t.g < kFree) { if (t.p < kFree) a[t.p][t.g] += l.byGrid; if (t.k < kFree) a[t.k][t.g] -= l.byGrid; }
            join (t.g, t.k, l.grid, l.gridSlope, -l.gridSlope);
        }
        for (int k = 0; k < n; ++k)
        {
            int best = k; for (int i = k + 1; i < n; ++i) if (std::abs (a[i][k]) > std::abs (a[best][k])) best = i;
            if (best != k) for (int j = k; j <= n; ++j) std::swap (a[k][j], a[best][j]);
            const double inverse = 1.0 / (std::abs (a[k][k]) > 1.0e-15 ? a[k][k] : 1.0e-15);
            for (int i = k + 1; i < n; ++i) { const double f = a[i][k] * inverse; if (f != 0.0) for (int j = k; j <= n; ++j) a[i][j] -= f * a[k][j]; }
        }
        double most = 0.0;
        for (int k = n - 1; k >= 0; --k) { double y = a[k][n]; for (int j = k + 1; j < n; ++j) y -= a[k][j] * a[j][n]; a[k][n] = y / (std::abs (a[k][k]) > 1.0e-15 ? a[k][k] : 1.0e-15); most = std::max (most, std::abs (a[k][n])); }
        const double share = most > 40.0 ? 40.0 / most : 1.0;
        for (int k = 0; k < n; ++k) v_[(size_t) k] += share * a[k][n];
        if (most < 1.0e-3) break;
    }
    for (int i = 0; i < cs_; ++i) { auto& c = c_[(size_t) i]; c.volts = v_[(size_t) c.a] - v_[(size_t) c.b]; }
}

namespace
{
// Both kinds: the state after some seconds of swinging, and the one with the pedal off, are worked out ahead.
template <typename State, typename Parts> class Oscillator final : public Sweep
{
public:
    explicit Oscillator (const Parts& p) : parts_ (p) {}
    void prepare (double fs) override
    {
        every_ = std::max (1, (int) std::lround (fs / kRate)); dt_ = every_ / fs;
        State s; s.build (parts_); s.pedal (false); s.settle(); for (int i = 0; i < kRate / 4; ++i) s.tick (dt_); off_ = s;
        s.pedal (true); for (int i = 0; i < 5 * kRate; ++i) s.tick (dt_); on_ = s;
        restart();
    }
    void dials (const float* front) noexcept override { pedal_ = front[parts_.pedal] > 0.5f; played_ = State::played (parts_, front); goal_ = State::wanted (parts_, front); }
    void restart() noexcept override { state_ = pedal_ ? on_ : off_; now_ = goal_; state_.set (parts_, now_); state_.show (volts, cell); from_ = to_ = state_.out(); count_ = 0; }
    void next() noexcept override
    {
        if (! played_) return;
        if (count_ == 0)
        {
            if (now_ != goal_) { for (size_t i = 0; i < goal_.size(); ++i) { now_[i] += 0.03 * (goal_[i] - now_[i]); if (std::abs (goal_[i] - now_[i]) < 1.0e-3) now_[i] = goal_[i]; } state_.set (parts_, now_); }
            state_.pedal (pedal_); from_ = to_; state_.tick (dt_); to_ = state_.out();
        }
        const double x = (double) ++count_ / every_; State::mix (from_, to_, x, volts, cell); if (count_ >= every_) count_ = 0;
    }
private:
    using Dials = std::array<double, 2>;
    Parts parts_; State state_, on_, off_; typename State::Out from_ {}, to_ {}; Dials goal_ {}, now_ {};
    int every_ = 24, count_ = 0; double dt_ = 5.0e-4; bool pedal_ = true, played_ = true;
};

// AB763, V5: 20, 10 and 10 nF with the speed control in the first leg. With the pedal open 2.2M pull both leaks towards the bias supply and
// the tube is shut; closing it is the jolt that starts the swing. The second half drives the lamp and biases itself by its own peaks.
struct Lamp
{
    static constexpr double kStrikes = 76.0, kBurns = 58.0, kGoesOut = 8.0e-6;                     // volts, volts, amperes: a small neon lamp, typical
    static constexpr double kBright = 3000.0, kAt = 0.6e-3, kGamma = 0.7, kReacts = 0.004, kDark = 2.0e6; // the photocell, ours: ohms at a current, exponent, seconds, ohms
    SlowNet net; int p = 0, q = 0, legs = 0, lamp = 0, foot = 0; double plate = 415.0; bool lit = false; double siemens = 1.0 / kDark;
    struct Out { double siemens = 0.0; };
    void build (const LampParts& w) noexcept
    {
        plate = w.plate; const int b = net.given (w.plate), z = net.given (0.0), minus = net.given (w.bias), low = net.given (w.plate - kBurns);
        const int k = net.add(), n1 = net.add(), n2 = net.add(), g = net.add(), s = net.add(), h = net.add(); p = net.add(); q = net.add();
        net.R (b, p, 220e3); net.R (k, z, 2700.0); net.C (k, z, 25e-6); net.C (p, n1, 20e-9); legs = net.R (n1, z, 1.0e6); net.C (n1, n2, 10e-9); net.R (n2, s, 1e6); net.C (n2, g, 10e-9); net.R (g, s, 1e6);
        net.R (s, minus, 2.2e6); foot = net.R (s, z, 1.0); net.triode (p, g, k);
        net.triode (q, n2, h); net.R (h, z, 100e3); net.C (h, z, 25e-6); net.R (b, q, 10e6); lamp = net.R (low, q, 1.0e12);
    }
    void settle() noexcept { net.rest(); }
    void pedal (bool on) noexcept { net.ohms (foot, on ? 1.0 : 1.0e12); }
    static bool played (const LampParts&, const float*) noexcept { return true; }
    static std::array<double, 2> wanted (const LampParts& w, const float* front) noexcept { return { front[w.speed] / 10.0, 0.0 }; }
    void set (const LampParts&, const std::array<double, 2>& d) noexcept { net.ohms (legs, 100e3 + 3.0e6 * lawFraction (Law::audio15, 1.0 - d[0])); }
    void tick (double dt) noexcept
    {
        net.step (dt); const double across = plate - net.volts (q), amps = lit ? (across - kBurns) / 101e3 : 0.0;
        if (! lit && across > kStrikes) { lit = true; net.ohms (lamp, 101e3); } else if (lit && amps < kGoesOut) { lit = false; net.ohms (lamp, 1.0e12); }
        // Light sets carriers free, and they find each other the faster the more there are: quick to conduct, slow to forget.
        const double full = 1.0 / kBright, x = siemens / full; siemens = std::clamp (siemens + dt / kReacts * full * (std::max (amps, 0.0) / kAt - std::pow (x, 1.0 / kGamma)), 1.0 / kDark, 1.0 / 2100.0);
    }
    Out out() const noexcept { return { siemens }; }
    void show (double*, double& cell) const noexcept { cell = 1.0 / siemens; }
    static void mix (const Out& a, const Out& b, double x, double*, double& cell) noexcept { cell = 1.0 / (a.siemens + x * (b.siemens - a.siemens)); }
};

// V9 of the AC30 and V7 of the AC15: three times 10 nF, 1M at the first and the last, the speed switch at the middle one.
struct Splitter
{
    SlowNet net; int middle = 0, preset = 0, foot = 0, up = 0, down = 0; double upRest = 0.0, downRest = 0.0;
    struct Out { double up = 0.0, down = 0.0; };
    void build (const SplitterParts& w) noexcept
    {
        const int s = net.given (w.supply), z = net.given (0.0);
        const int k = net.add(), n1 = net.add(), n2 = net.add(), g = net.add(), j = net.add(), p = net.add(), a = net.add(), e = net.add(), d = net.add(), g2 = net.add(), k2 = net.add(); up = net.add(); down = net.add();
        net.R (s, p, 270e3); net.R (k, z, 3900.0); net.C (k, z, 25e-6); net.C (p, n1, 10e-9); net.R (n1, j, 1e6); net.C (n1, n2, 10e-9); middle = net.R (n2, z, 560e3); net.C (n2, g, 10e-9); net.R (g, j, 1e6); foot = net.R (j, z, 1.0); net.triode (p, g, k);
        net.R (p, a, 220e3); net.C (a, z, 100e-9); net.C (a, e, 100e-9); net.R (e, d, w.series); net.C (d, z, w.shunt); preset = net.R (d, z, 400e3); net.C (d, g2, 100e-9);
        net.R (g2, down, 560e3); net.triode (up, g2, k2); net.R (s, up, 22e3); net.R (k2, down, 1500.0); net.R (down, z, 22e3);
    }
    void settle() noexcept { net.rest(); upRest = net.volts (up); downRest = net.volts (down); }
    void pedal (bool on) noexcept { net.ohms (foot, on ? 1.0 : 50.0e6); }
    static bool played (const SplitterParts& w, const float* front) noexcept { return (int) (front[w.channel] + 0.5f) == w.played; }
    static std::array<double, 2> wanted (const SplitterParts& w, const float* front) noexcept { return { front[w.speed], front[w.depth] / 10.0 }; }
    void set (const SplitterParts&, const std::array<double, 2>& d) noexcept
    {
        const double x = std::clamp (d[0], 0.0, 2.0), ohms = x < 1.0 ? 1.0e6 + x * (560e3 - 1.0e6) : 560e3 + (x - 1.0) * (330e3 - 560e3);
        net.ohms (middle, ohms); net.ohms (preset, 150e3 + 500e3 * lawFraction (Law::audio15, d[1]));
    }
    void tick (double dt) noexcept { net.step (dt); }
    Out out() const noexcept { return { net.volts (up) - upRest, net.volts (down) - downRest }; }
    void show (double* volts, double&) const noexcept { const auto o = out(); volts[0] = o.up; volts[1] = o.down; }
    static void mix (const Out& a, const Out& b, double x, double* volts, double&) noexcept { volts[0] = a.up + x * (b.up - a.up); volts[1] = a.down + x * (b.down - a.down); }
};
} // namespace

void readyTubes() { lookUp(); }
std::unique_ptr<Sweep> makeLampSweep (const LampParts& p) { lookUp(); return std::make_unique<Oscillator<Lamp, LampParts>> (p); }
std::unique_ptr<Sweep> makeSplitterSweep (const SplitterParts& p) { lookUp(); return std::make_unique<Oscillator<Splitter, SplitterParts>> (p); }
} // namespace mr::amp::lane
