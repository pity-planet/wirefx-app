#include "LaneThrob.h"

#include "../../core/Dsp.h"

#include <algorithm>
#include <cmath>

namespace mr::amp::lane
{
namespace
{
constexpr int kTicks = 2000, kPlaces = 6;

// Two thousand steps a second, straight lines between them. The full swing is worked out ahead for six places of the dial that shapes it, so
// that it is right at once after a start.
template <typename Net, typename Parts> class Throb final : public Sweep
{
public:
    explicit Throb (const Parts& p) : parts_ (p) { readyTubes(); }
    void prepare (double fs) override
    {
        every_ = std::max (1, (int) std::lround (fs / kTicks)); dt_ = every_ / fs;
        for (int i = 0; i < kPlaces; ++i)
        {
            Net n; n.build (parts_); n.dials (0.5, 2.0 * i, false); n.net.rest(); for (int k = 0; k < kTicks / 4; ++k) n.net.step (dt_); off_[(size_t) i] = n;
            n.dials (0.5, 2.0 * i, true); for (int k = 0; k < 6 * kTicks; ++k) n.net.step (dt_); on_[(size_t) i] = n;
        }
        restart();
    }
    void dials (const float* front) noexcept override { pedal_ = front[parts_.pedal] > 0.5f; played_ = Net::played (parts_, front); goal_ = { front[parts_.speed] / 10.0, Net::shape (parts_, front) }; }
    void restart() noexcept override { now_ = goal_; const auto at = (size_t) std::clamp ((int) std::lround (now_[1] / 2.0), 0, kPlaces - 1); net_ = pedal_ ? on_[at] : off_[at]; net_.dials (now_[0], now_[1], pedal_); net_.show (parts_, volts); from_ = to_ = { volts[0], volts[1] }; count_ = 0; }
    void next() noexcept override
    {
        if (! played_) return;
        if (count_ == 0)
        {
            for (size_t i = 0; i < 2; ++i) if (now_[i] != goal_[i]) { now_[i] += 0.03 * (goal_[i] - now_[i]); if (std::abs (goal_[i] - now_[i]) < 1.0e-3) now_[i] = goal_[i]; }
            net_.dials (now_[0], now_[1], pedal_); from_ = to_; net_.net.step (dt_); double v[2] {}; net_.show (parts_, v); to_ = { v[0], v[1] };
        }
        const double x = (double) ++count_ / every_; for (size_t i = 0; i < 2; ++i) volts[i] = from_[i] + x * (to_[i] - from_[i]);
        if (count_ >= every_) count_ = 0;
    }
private:
    Parts parts_; Net net_; std::array<Net, kPlaces> on_, off_; std::array<double, 2> goal_ {}, now_ {}, from_ {}, to_ {};
    int every_ = 24, count_ = 0; double dt_ = 5.0e-4; bool pedal_ = true, played_ = true;
};

// 32 nF, 22 nF and 22 nF; the speed control, two gangs of 1M one behind the other, in the first leg behind 68k. The cathode has no capacitor.
struct Gate
{
    SlowNet net; int legs = 0, foot = 0, out = 0;
    void build (const GateParts& w) noexcept
    {
        const int b = net.given (w.supply), z = net.given (0.0), p = net.add(), k = net.add(), j = net.add(), n1 = net.add(), n2 = net.add(), g = net.add(); out = net.add();
        net.R (b, p, 150e3); net.C (p, n1, 32e-9); legs = net.R (n1, z, 1.0e6); net.C (n1, n2, 22e-9); net.R (n2, z, 503e3); net.C (n2, g, 22e-9); net.R (g, z, 1.47e6);
        net.C (p, k, 47e-9); net.R (k, j, 560.0); foot = net.R (j, z, 2200.0); net.triode (p, g, k); net.triode (b, p, out); net.R (out, z, 90e3);
    }
    void dials (double speed, double, bool pedal) noexcept { net.ohms (legs, 68e3 + 2.0e6 * lawFraction (Law::audio15, 1.0 - speed)); net.ohms (foot, pedal ? 1.0 : 2200.0); }
    static bool played (const GateParts&, const float*) noexcept { return true; }
    static double shape (const GateParts& w, const float* front) noexcept { return front[w.speed]; }
    void show (const GateParts& w, double* volts) const noexcept { volts[0] = net.volts (out) * 22.0 / 90.0 * w.trim - w.rest; volts[1] = 0.0; }
};

// 22 nF, 10 nF and 10 nF; 2M and 100k in the first leg, 1M to the cathode in the second. A PNP transistor: its base gives current while the
// plate goes down. 43k take 5 uA of it at 0.2 V, the rest opens the way from collector to emitter for `gain` times as much.
struct Base
{
    SlowNet net; int legs = 0, plate = 0, half = 0; bool joined = false;
    void build (const BaseParts& w) noexcept
    {
        const int b = net.given (w.supply), z = net.given (0.0), k = net.add(), n1 = net.add(), n2 = net.add(), g = net.add(); plate = net.add(); half = net.add();
        net.R (b, plate, 220e3); net.R (plate, z, 150e3); net.C (plate, n1, 22e-9); legs = net.R (n1, z, 1.0e6); net.C (n1, n2, 10e-9); net.R (n2, k, 1e6); net.C (n2, g, 10e-9); net.R (g, z, 1e6);
        net.R (k, z, 2700.0); net.C (k, z, 50e-6); net.R (plate, half, 680e3); net.C (half, z, 100e-9); net.triode (plate, g, k);
    }
    void dials (double speed, double, bool pedal) noexcept { net.ohms (legs, 100e3 + 2.0e6 * lawFraction (Law::audio15, 1.0 - speed)); joined = pedal; }
    static bool played (const BaseParts&, const float*) noexcept { return true; }
    static double shape (const BaseParts& w, const float* front) noexcept { return front[w.speed]; }
    void show (const BaseParts& w, double* volts) const noexcept { const double base = std::max (0.0, (net.volts (half) - net.volts (plate)) / 680e3 - 4.7e-6), open = joined ? std::min (1.0, std::sqrt (w.gain * base / w.amps)) : 0.0; volts[0] = w.shut * (1.0 - open) + kApart * std::max (0.0, 1.0 - 10.0 * open) - w.rest; volts[1] = 0.0; }
    static constexpr double kApart = 24.0;                // volts beyond the end: nothing the guitar does opens what is not driven
};

class Either final : public Sweep
{
public:
    Either (std::unique_ptr<Sweep> a, std::unique_ptr<Sweep> b, int dial) : one_ { std::move (a), std::move (b) }, dial_ (dial) {}
    void prepare (double fs) override { for (auto& s : one_) s->prepare (fs); }
    void dials (const float* front) noexcept override { const size_t at = front[dial_] > 0.5f ? 1 : 0; one_[at]->dials (front); if (at != at_) { at_ = at; restart(); } }
    void restart() noexcept override { one_[at_]->restart(); take(); }
    void next() noexcept override { one_[at_]->next(); take(); }
private:
    void take() noexcept { for (int k = 0; k < 2; ++k) volts[k] = one_[at_]->volts[k]; }
    std::array<std::unique_ptr<Sweep>, 2> one_; int dial_; size_t at_ = 0;
};

// Three times 10 nF; the speed control behind 470k in the first leg. The pedal grounds the grid, and the swing stops.
struct Cathode
{
    SlowNet net; int legs = 0, stop = 0, foot = 0, plate = 0, other = 0, cathode = 0;
    void build (const CathodeParts& w) noexcept
    {
        const int b = net.given (w.supply), z = net.given (0.0), n1 = net.add(), n2 = net.add(), g = net.add(), j = net.add(); plate = net.add(); other = net.add(); cathode = net.add();
        net.R (b, plate, 100e3); net.C (plate, z, 50e-9); net.R (plate, other, 220e3); net.C (plate, n1, 10e-9); legs = net.R (n1, z, 1.0e6); net.C (n1, n2, 10e-9); net.R (n2, z, 1e6); net.C (n2, g, 10e-9);
        net.R (g, j, 2.2e6); stop = net.R (g, z, 1.0e12); net.R (cathode, j, 820.0); foot = net.R (j, z, 500.0); net.C (cathode, z, 50e-6); net.triode (plate, g, cathode); net.triode (other, z, cathode);
    }
    void dials (double speed, double intensity, bool pedal) noexcept { net.ohms (legs, 470e3 + 2.0e6 * lawFraction (Law::audio15, 1.0 - speed)); net.ohms (foot, 1.0 + 1000.0 * intensity / 10.0); net.ohms (stop, pedal ? 1.0e12 : 1.0); }
    static bool played (const CathodeParts& w, const float* front) noexcept { return ((w.played >> (int) (front[w.channel] + 0.5f)) & 1u) != 0; }
    static double shape (const CathodeParts& w, const float* front) noexcept { return front[w.intensity]; }
    // V3A of the list draws its own current through `behind`: what it takes there is given back
    void show (const CathodeParts& w, double* volts) const noexcept { const double p = net.volts (plate); volts[0] = p + w.behind * (p - net.volts (other)) / 220e3 - w.plate; volts[1] = net.volts (cathode) - w.cathode; }
};
} // namespace

std::unique_ptr<Sweep> makeGateSweep (const GateParts& p) { return std::make_unique<Throb<Gate, GateParts>> (p); }
std::unique_ptr<Sweep> makeBaseSweep (const BaseParts& p) { return std::make_unique<Throb<Base, BaseParts>> (p); }
std::unique_ptr<Sweep> makeEither (std::unique_ptr<Sweep> first, std::unique_ptr<Sweep> second, int dial) { return std::make_unique<Either> (std::move (first), std::move (second), dial); }
std::unique_ptr<Sweep> makeCathodeSweep (const CathodeParts& p) { return std::make_unique<Throb<Cathode, CathodeParts>> (p); }
} // namespace mr::amp::lane
