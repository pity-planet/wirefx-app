#include "Supply.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>

namespace mr::amp
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kStiff = 0.02;                              // below this share of the resistance the supply counts as ideal
constexpr double kIdealG = 1.0e4;
constexpr double kFollowSeconds = 0.35;                      // filters of the supplies without a chain: typical
} // namespace

void PowerSupply::prepare (const BlockData& data, double sampleRate, const std::vector<std::string>& nodes)
{
    fs_ = sampleRate;
    total_ = (int) nodes.size();
    if (total_ > kMaxNodes) throw std::runtime_error ("too many supply nodes");
    const auto find = [&] (const char* name) { const auto it = std::find (nodes.begin(), nodes.end(), name); return it == nodes.end() ? -1 : (int) (it - nodes.begin()); };
    farads_.fill (0.0); numChokes_ = numLinks_ = numFilters_ = 0; switched_ = false;
    chain_ = total_ > 0 ? 1 : 0;
    for (int i = 0; i < data.numParts; ++i)
    {
        const auto& p = data.parts[i];
        // The chain itself, and bleeders that hang on it: nothing in the network sees those.
        const auto given = [&] (const char* node) { return node != nullptr && (std::strcmp (node, "0") == 0 || find (node) >= 0); };
        if (std::strncmp (p.ref, "PS.", 3) != 0 && ! (p.kind == Kind::resistor && given (p.nodes[0]) && given (p.nodes[1]))) continue;
        const int a = find (p.nodes[0]), b = p.nodes[1] != nullptr ? find (p.nodes[1]) : -1;
        switch (p.kind)
        {
            case Kind::capacitor: if (a >= 0) { farads_[(size_t) a] += p.value; if (numFilters_ >= (int) filters_.size()) throw std::runtime_error ("too many filters"); filters_[(size_t) numFilters_++] = { a, i }; switched_ = switched_ || p.when[0].param >= 0; } break;
            case Kind::resistor:  if (a >= 0 || b >= 0) { if (numLinks_ >= (int) links_.size()) throw std::runtime_error ("too many resistors in the supply"); links_[(size_t) numLinks_++] = { a, b, 1.0 / p.value, i }; switched_ = switched_ || p.when[0].param >= 0; chain_ = std::max (chain_, std::max (a, b) + 1); } break;
            case Kind::inductor:
            {
                const double x = p.value * fs_, g = 1.0 / (x + p.extra[0]);
                chokes_[(size_t) numChokes_++] = { a, b, p.value, p.extra[0], g, g * x };
                chain_ = std::max (chain_, std::max (a, b) + 1);
                break;
            }
            default: break;
        }
    }
    // A reservoir that the sources do not name: 40 uF per 100 W is usual.
    if (chain_ > 0 && farads_[0] == 0.0) farads_[0] = std::max (16.0e-6, 40.0e-6 * data.ratedWatts / 100.0);
    lag_ = 1.0 - std::exp (-1.0 / (kFollowSeconds * fs_));
    length_ = std::max (1, (int) std::lround (fs_ / (2.0 * kMainsHz)));
    history_.assign ((size_t) (length_ * std::max (chain_, 1)), 0.0);
}

void PowerSupply::choose (Point& point, const BlockData& data, const std::function<int (int)>& choiceOf) const
{
    point.own = switched_; if (! switched_) return;
    const auto there = [&] (int part) { for (const auto& w : data.parts[part].when) if (w.param >= 0 && ((w.mask >> choiceOf (w.param)) & 1u) == 0) return false; return true; };
    point.farads.fill (0.0); point.links.fill (0.0);
    for (int i = 0; i < numFilters_; ++i) if (there (filters_[(size_t) i].part)) point.farads[(size_t) filters_[(size_t) i].node] += data.parts[filters_[(size_t) i].part].value;
    for (int i = 0; i < numLinks_; ++i) if (there (links_[(size_t) i].part)) point.links[(size_t) i] = 1.0 / data.parts[links_[(size_t) i].part].value;
    if (point.farads[0] == 0.0) point.farads[0] = farads_[0];
}

void PowerSupply::invert (std::array<double, kMaxNodes * kMaxNodes>& to, double atRectifier) const noexcept
{
    const int n = chain_;
    double a[kMaxNodes][2 * kMaxNodes] {};
    for (int i = 0; i < n; ++i) { a[i][i] = farads_[(size_t) i] * fs_ + 1.0e-9; a[i][n + i] = 1.0; }
    const auto tie = [&a] (int x, int y, double g) { if (x >= 0) a[x][x] += g; if (y >= 0) a[y][y] += g; if (x >= 0 && y >= 0) { a[x][y] -= g; a[y][x] -= g; } };
    for (int i = 0; i < numLinks_; ++i) tie (links_[(size_t) i].a, links_[(size_t) i].b, links_[(size_t) i].g);
    for (int i = 0; i < numChokes_; ++i) tie (chokes_[(size_t) i].a, chokes_[(size_t) i].b, chokes_[(size_t) i].g);
    a[0][0] += atRectifier;
    for (int k = 0; k < n; ++k) // symmetric and positive: no pivoting
    {
        const double inverse = 1.0 / a[k][k];
        for (int j = 0; j < 2 * n; ++j) a[k][j] *= inverse;
        for (int i = 0; i < n; ++i) if (i != k) { const double f = a[i][k]; for (int j = 0; j < 2 * n; ++j) a[i][j] -= f * a[k][j]; }
    }
    for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) to[(size_t) (i * kMaxNodes + j)] = a[i][n + j];
}

// The simple sum in update() leaves the ripple out. Let the supply run at rest and take
// what is left of the error away.
void PowerSupply::calibrate (Point& point) noexcept
{
    if (chain_ == 0) return;
    const double sag = sag_;
    sag_ = 1.0; point.correction = 0.0;
    for (int round = 0; round < 4; ++round)
    {
        use (point);
        start();
        double volts[kMaxNodes], mean = 0.0;
        const int count = 24 * length_;
        for (int i = 0; i < count; ++i) { step (point.amps.data(), volts); if (i >= count - length_) mean += v_[0] / length_; }
        point.correction += point.volts[0] - mean;
    }
    sag_ = sag;
}

void PowerSupply::use (const Point& point) noexcept
{
    point_ = point;
    if (point_.own) { farads_ = point_.farads; for (int i = 0; i < numLinks_; ++i) links_[(size_t) i].g = point_.links[(size_t) i]; }
    update();
}

void PowerSupply::setSag (double ratio) noexcept
{
    if (ratio == sag_) return;
    sag_ = ratio;
    update();
}

// Peak of the transformer voltage that brings the first node to its listed voltage at rest.
void PowerSupply::update() noexcept
{
    if (chain_ == 0) return;
    if (sag_ < kStiff) { sourceG_ = kIdealG; peak_ = point_.volts[0]; }
    else
    {
        const double ohm = std::max (point_.sourceOhm, 1.0) * sag_, volts = point_.volts[0];
        double amps = 0.0;
        for (int i = 0; i < chain_; ++i) amps += point_.amps[(size_t) i];
        for (int i = 0; i < numLinks_; ++i) if (links_[(size_t) i].a < 0 || links_[(size_t) i].b < 0) amps += links_[(size_t) i].g * point_.volts[(size_t) std::max (links_[(size_t) i].a, links_[(size_t) i].b)];
        sourceG_ = 1.0 / ohm;
        // Mean current of a rectified sine into a steady voltage.
        const auto mean = [&] (double peak) { const double angle = std::acos (std::min (1.0, volts / peak)); return 2.0 / kPi * (peak * std::sin (angle) - volts * angle) * sourceG_; };
        double lo = volts, hi = 2.0 * volts;
        for (int i = 0; i < 50; ++i) { const double x = 0.5 * (lo + hi); (mean (x) < amps ? lo : hi) = x; }
        peak_ = 0.5 * (lo + hi) + point_.correction;
    }
    invert (open_, 0.0);
    invert (conducting_, sourceG_);
}

void PowerSupply::start() noexcept
{
    v_ = point_.volts;
    phase_ = 0.0; at_ = 0; lagging_ = 1.0;
    // Direct current of each choke: everything drawn behind it.
    for (int i = 0; i < numChokes_; ++i)
    {
        const auto& c = chokes_[(size_t) i];
        chokeAmps_[(size_t) i] = c.ohm > 0.0 ? (point_.volts[(size_t) c.a] - point_.volts[(size_t) c.b]) / c.ohm : 0.0;
    }
    for (int k = 0; k < chain_; ++k) { for (int i = 0; i < length_; ++i) history_[(size_t) (k * length_ + i)] = v_[(size_t) k]; sum_[(size_t) k] = v_[(size_t) k] * length_; }
}

void PowerSupply::shift (const PowerSupply& before) noexcept
{
    for (int k = 0; k < total_; ++k)
    {
        const double move = point_.volts[(size_t) k] - before.point_.volts[(size_t) k];
        v_[(size_t) k] = before.v_[(size_t) k] + move;
        if (k >= chain_) continue;
        for (int i = 0; i < length_; ++i) history_[(size_t) (k * length_ + i)] = before.history_[(size_t) (k * length_ + i)] + move;
        sum_[(size_t) k] = before.sum_[(size_t) k] + move * length_;
    }
    for (int i = 0; i < numChokes_; ++i)
    {
        const auto& c = chokes_[(size_t) i]; const auto rest = [&] (const PowerSupply& s) { return c.ohm > 0.0 ? (s.point_.volts[(size_t) c.a] - s.point_.volts[(size_t) c.b]) / c.ohm : 0.0; };
        chokeAmps_[(size_t) i] = before.chokeAmps_[(size_t) i] + rest (*this) - rest (before);
    }
    phase_ = before.phase_; at_ = before.at_; lagging_ = before.lagging_;
}

void PowerSupply::solve (const std::array<double, kMaxNodes * kMaxNodes>& matrix, double fromRectifier, const double* amps) noexcept
{
    double b[kMaxNodes], next[kMaxNodes];
    for (int i = 0; i < chain_; ++i) b[i] = farads_[(size_t) i] * fs_ * v_[(size_t) i] - amps[i];
    b[0] += fromRectifier;
    for (int i = 0; i < numChokes_; ++i) { const auto& c = chokes_[(size_t) i]; const double held = c.keep * chokeAmps_[(size_t) i]; b[c.a] -= held; b[c.b] += held; }
    for (int i = 0; i < chain_; ++i) { double y = 0.0; for (int j = 0; j < chain_; ++j) y += matrix[(size_t) (i * kMaxNodes + j)] * b[j]; next[i] = y; }
    for (int i = 0; i < numChokes_; ++i) { auto& c = chokes_[(size_t) i]; auto& a = chokeAmps_[(size_t) i]; a = c.g * (next[c.a] - next[c.b]) + c.keep * a; }
    for (int i = 0; i < chain_; ++i) v_[(size_t) i] = next[i];
}

void PowerSupply::step (const double* amps, double* volts) noexcept
{
    if (chain_ == 0) return;
    phase_ += 2.0 * kMainsHz / fs_;
    if (phase_ >= 1.0) phase_ -= 1.0;
    const double source = sag_ < kStiff ? peak_ : peak_ * std::sin (kPi * phase_);
    if (source > v_[0] || sag_ < kStiff) solve (conducting_, sourceG_ * source, amps); else solve (open_, 0.0, amps);
    if (++at_ >= length_) at_ = 0;
    for (int k = 0; k < chain_; ++k)
    {
        double& old = history_[(size_t) (k * length_ + at_)];
        const double now = v_[(size_t) k];
        sum_[(size_t) k] += now - old; old = now;
        const double mean = sum_[(size_t) k] / length_;
        volts[k] = ripple_ == 1.0 ? now : mean + ripple_ * (now - mean);
    }
    // Supplies that the drawing gives as a voltage only. They hang on the same transformer,
    // so they follow the first one, behind their own filters and without ripple.
    lagging_ += lag_ * (sum_[0] / length_ / point_.volts[0] - lagging_);
    for (int k = chain_; k < total_; ++k) volts[k] = point_.volts[(size_t) k] * lagging_;
}
} // namespace mr::amp
