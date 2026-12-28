#include "Tubes.h"

#include <algorithm>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>

namespace mr::amp
{
namespace
{
double softplus (double x) noexcept { return x > 40.0 ? x : std::log1p (std::exp (x)); }
double sigmoid (double x) noexcept  { return 1.0 / (1.0 + std::exp (-x)); }
} // namespace

const Curve GridCurrent::curve_ = GridCurrent::make();

Curve GridCurrent::make()
{
    Curve c;
    c.build (385, -24.0, 0.125, softplus, sigmoid);
    return c;
}

Tube::Tube (const TubeConstants& c) : c_ (c), offset_ (c.kp / c.mu), inverseMu_ (1.0 / c.mu), inverseKg2_ (c.kg2 > 0.0 ? 1.0 / c.kg2 : 0.0)
{
    const double ex = c.ex;
    const auto drive = [ex] (double x) { return std::pow (softplus (x), ex); };
    const auto driveSlope = [ex] (double x) { return ex * std::pow (softplus (x), ex - 1.0) * sigmoid (x); };
    drive_.build (512, kFrom, 0.125, drive, driveSlope);

    const auto power = [&c] (double v) { return 2.0 / c.kg1 * std::pow (std::max (v, 1.0e-9) / c.kp, c.ex); };
    const auto powerSlope = [&c, power] (double v) { return c.ex * power (std::max (v, 1.0e-9)) / std::max (v, 1.0e-9); };
    constexpr double soft = 0.5;
    const auto plate = [] (double v) { return soft * softplus (v / soft); };
    const auto plateSlope = [] (double v) { return sigmoid (v / soft); };
    if (c.pentode)
    {
        const auto ripple = [plate] (double v) { return 0.6 * std::exp (-plate (v) / 40.0); };
        plate_.build ([&] (double v) { return std::atan (plate (v) / c.kvb); },
                      [&] (double v) { const double p = plate (v); return c.kvb / (c.kvb * c.kvb + p * p) * plateSlope (v); },
                      [&] (double v) { return 1.0 + ripple (v); }, [&] (double v) { return -ripple (v) / 40.0 * plateSlope (v); });
        screen_.build (power, powerSlope, power, powerSlope);
    }
    else
    {
        const auto root = [&] (double v) { const double p = plate (v); return c.kp / std::sqrt (c.kvb + p * p); };
        plate_.build ([&] (double v) { return power (plate (v)); }, [&] (double v) { return powerSlope (plate (v)) * plateSlope (v); },
                      root, [&] (double v) { const double p = plate (v); return -root (v) * p / (c.kvb + p * p) * plateSlope (v); });
    }
}

const Tube* Tube::of (const char* type)
{
    static std::mutex mutex;
    static std::map<std::string, std::unique_ptr<Tube>> all;
    const std::lock_guard<std::mutex> lock (mutex);
    auto& t = all[type];
    if (t == nullptr)
    {
        const TubeConstants* c = findTube (type);
        if (c == nullptr) throw std::invalid_argument (std::string ("no data for tube type ") + type);
        t = std::make_unique<Tube> (*c);
    }
    return t.get();
}
} // namespace mr::amp
