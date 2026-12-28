// Written by scripts/amp-tables.js from research/specs/amp.json: change those, not this file.
#include "Tubes.h"

#include <cstring>

namespace mr::amp
{
namespace
{
// type, pentode, mu, ex, kg1, kp, kvb, kg2, cgk, cgp, cpk, plate watts
const TubeConstants kTubes[] = {
    { "5879", true, 19.178, 1.35, 5092.6, 120.0, 14.0, 8246.4, 2.7e-12, 1.5e-13, 2.4e-12, 1.25 }, // fitted to 250/100 V, -3 V, 1.8 mA, screen 0.4 mA, 1 mA/V
    { "6550", true, 7.9, 1.35, 890.0, 60.0, 24.0, 4200.0, 1.4e-11, 8.5e-13, 1.2e-11, 35.0 }, // published parameter set
    { "12AX7", false, 100.0, 1.4, 1060.0, 600.0, 300.0, 0.0, 2.3e-12, 2.4e-12, 9e-13, 0.0 }, // published parameter set
    { "12AT7", false, 60.0, 1.35, 460.0, 300.0, 300.0, 0.0, 2.7e-12, 2.2e-12, 1e-12, 0.0 }, // published parameter set
    { "12AU7", false, 21.5, 1.3, 1180.0, 84.0, 300.0, 0.0, 2.5e-12, 2e-12, 1e-12, 0.0 }, // published parameter set
    { "12AY7", false, 45.0, 1.47, 2355.0, 300.0, 136.5, 0.0, 1.3e-12, 1.3e-12, 6e-13, 0.0 }, // parameter values listed for 12AY7/6072A
    { "6L6GC", true, 8.7, 1.35, 1460.0, 48.0, 12.0, 4500.0, 1.1e-11, 8.5e-13, 8e-12, 30.0 }, // published parameter set
    { "EL34", true, 11.0, 1.35, 650.0, 60.0, 24.0, 4200.0, 1.5e-11, 1e-12, 8e-12, 25.0 }, // published parameter set
    { "KT88", true, 8.8, 1.35, 730.0, 32.0, 16.0, 4200.0, 1.4e-11, 8.5e-13, 1.2e-11, 35.0 }, // published parameter set
    { "6SL7", false, 72.1, 1.0998, 1356.2, 499.22, 300.0, 0.0, 3e-12, 2.8e-12, 3.8e-12, 0.0 }, // fitted to 250 V, -2 V, 2.3 mA, 1.6 mA/V, mu 70
    { "6SQ7", false, 103.0, 1.05, 1295.0, 551.37, 300.0, 0.0, 3.2e-12, 1.6e-12, 3e-12, 0.0 }, // fitted to 250 V, -2 V, 0.9 mA, 1.1 mA/V, mu 100
    { "6N7", false, 35.151, 1.4, 2144.3, 228.73, 300.0, 0.0, 3e-12, 3e-12, 2e-12, 0.0 }, // fitted to 250 V, -5 V, 3 mA, 1.55 mA/V, mu 35
    { "6SC7", false, 72.1, 1.05, 1530.0, 495.13, 300.0, 0.0, 2.2e-12, 2e-12, 3e-12, 0.0 }, // fitted to 250 V, -2 V, 2 mA, 1.325 mA/V, mu 70
    { "6CG7", false, 20.977, 1.4, 1664.2, 126.18, 300.0, 0.0, 2.3e-12, 4e-12, 2.2e-12, 0.0 }, // fitted to 250 V, -8 V, 9 mA, 2.6 mA/V, mu 20
    { "12BH7", false, 16.851, 1.4, 1474.5, 124.95, 300.0, 0.0, 3.2e-12, 2.6e-12, 5e-13, 0.0 }, // fitted to 250 V, -10.5 V, 11.5 mA, 3.1 mA/V, mu 16.5
    { "6V6", true, 9.587, 1.35, 2350.4, 50.0, 14.0, 11130.0, 1e-11, 3e-13, 1.1e-11, 14.0 }, // fitted to 250/250 V, -12.5 V, 45 mA, screen 4.5 mA, 4.1 mA/V
    { "EL84", true, 20.516, 1.35, 574.79, 110.0, 14.0, 1965.6, 1.08e-11, 5e-13, 6.5e-12, 12.0 }, // fitted to 250/250 V, -7.3 V, 48 mA, screen 5.5 mA, 11.3 mA/V
    { "EL86", true, 8.1139, 1.35, 791.89, 50.0, 14.0, 4956.3, 1.2e-11, 6e-13, 6e-12, 12.0 }, // fitted to 170/170 V, -12.5 V, 70 mA, screen 5 mA, 10 mA/V
    { "KT66", true, 8.2079, 1.35, 1464.6, 50.0, 14.0, 9658.5, 1.45e-11, 1.1e-12, 1e-11, 25.0 }, // fitted to 250/250 V, -15 V, 85 mA, screen 6.3 mA, 7 mA/V
    { "EF86", true, 36.46, 1.35, 2382.8, 200.0, 14.0, 4164.1, 3.8e-12, 5e-14, 5.3e-12, 1.0 }, // fitted to 250/140 V, -2 V, 3 mA, screen 0.6 mA, 2 mA/V
    { "6N1P", false, 42.0, 1.25, 517.64, 233.76, 100.0, 0.0, 3.2e-12, 1.6e-12, 1.8e-12, 0.0 }, // fitted to 250 V, -4.5 V, 7.5 mA, 4.35 mA/V, mu 35
};
} // namespace

const TubeConstants* findTube (const char* type) noexcept
{
    for (const auto& t : kTubes) if (std::strcmp (t.type, type) == 0) return &t;
    return nullptr;
}
} // namespace mr::amp
