#include "BoxesAndRooms.h"

#include "../cab/Fourier.h"

namespace mr::strymon
{
using namespace cab;

// Sizes in millimetres. Drivers are those of the family's table under their keys; where the very driver is not in it, the nearest of
// its make stands in with the resonance and the upper limit of the real one, and the note of the block says so.
const std::array<BoxPlan, 9>& boxPlans()
{
    static const std::array<BoxPlan, 9> plans { {
        // round a: Deluxe Reverb with a CTS ceramic; b: Blues Junior with a C12N; c: Vibrolux with two C10NS
        { { .id = "box.round-a", .box = Box::open, .driver = "oxford12", .resonance = 88.0, .upper = 4900.0, .frame = 306.0, .width = 622.0, .height = 445.0, .depth = 241.0, .chassis = 95.0, .litres = 30.8, .openness = 0.6 },
          { "box.round-a", OpenBack { 0.34, 0.90, 0.13, 1.42, 246, 0.6 }, { 268, 1.4f, 1.0f }, { 2850, 1.9f, 1.2f }, 0.7, 0.98, 1.10, 0.0 }, "m57", 0.42, 0.030, 0.0, 9.0, true, "r121", 0.35, 0.10, -7.5 },
        { { .id = "box.round-b", .box = Box::open, .driver = "c12n", .frame = 306.0, .width = 457.0, .height = 406.0, .depth = 231.0, .chassis = 100.0, .litres = 19.4, .openness = 0.5 },
          { "box.round-b", OpenBack { 0.22, 0.70, 0.15, 1.60, 262, -0.8 }, { 186, 1.5f, -1.4f }, { 2700, 1.9f, 0.4f }, 0.6, 1.00, 0.95, 0.0 }, "m57", 0.50, 0.040, 0.0, 10.0, false, "", 0.0, 0.0, 2.5 },
        { { .id = "box.round-c", .box = Box::open, .driver = "p10r", .resonance = 108.0, .upper = 4700.0, .columns = 2, .frame = 260.0, .width = 625.0, .height = 419.0, .depth = 229.0, .chassis = 95.0, .litres = 28.0, .openness = 0.6 },
          { "box.round-c", OpenBack { 0.30, 0.84, 0.17, 1.35, 288, 1.4 }, { 340, 1.4f, 1.2f }, { 3300, 2.0f, 1.6f }, 0.5, 1.06, 1.05, 0.0 }, "m57", 0.60, 0.045, 0.0, 8.0, true, "r121", 0.45, 0.12, 1.2 },
        // chime a: AC30/6 fawn, open, two blue alnicos; b: one of them in a closed box; c: Half-Back, MC-90 above and EVM12L below
        { { .id = "box.chime-a", .box = Box::open, .driver = "blue", .columns = 2, .width = 702.0, .height = 556.0, .depth = 265.0, .chassis = 120.0, .litres = 50.5, .openness = 0.55 },
          { "box.chime-a", OpenBack { 0.35, 0.74, 0.14, 1.90, 322, 3.6 }, { 166, 1.4f, 1.6f }, { 3040, 2.0f, 1.0f }, 1.8, 1.02, 1.06, 0.0 }, "m57", 0.36, 0.035, 0.0, 3.0, true, "r121", 0.40, 0.12, -3.0 },
        { { .id = "box.chime-b", .box = Box::closed, .driver = "blue", .width = 508.0, .height = 470.0, .depth = 292.0, .litres = 43.0 },
          { "box.chime-b", Closed { 1.2, 2.2, 0.07, 172, 2.6, 34 }, { 480, 1.5f, 1.8f }, { 2900, 2.0f, 1.4f }, 0.9, 1.01, 1.08, 0.0 }, "m421", 0.44, 0.050, 0.0, 3.0, true, "m57", 0.30, 0.030, 0.9 },
        { { .id = "box.chime-c", .box = Box::closed, .driver = "c90", .columns = 2, .rows = 2, .width = 762.0, .height = 762.0, .depth = 362.0, .litres = 118.0, .sections = 1, .openness = 0.0, .otherDriver = "evm12l", .option = { "Upper", "Lower" }, .optionDefault = 2 },
          { "box.chime-c", Closed { 2.8, 3.0, 0.10, 128, 3.4, 45 }, { 560, 1.5f, 2.6f }, { 2480, 2.0f, 1.2f }, 1.3, 1.00, 1.00, 0.0 }, "m906", 0.40, 0.040, 0.0, 6.0, false, "", 0.0, 0.0, 0.3 },
        // punch a: 4 x 12 with G12M-25; b: 2 x 12, open, Vintage 30, a ribbon; c: 8 x 12 in one tall box with T652 alnicos
        { { .id = "box.punch-a", .box = Box::closed, .driver = "g12m25", .columns = 2, .rows = 2, .width = 749.0, .height = 756.0, .depth = 362.0, .litres = 120.0, .angledFront = true },
          { "box.punch-a", Closed { 3.3, 3.2, 0.09, 136, 3.8, 38 }, { 600, 1.5f, 3.1f }, { 2600, 2.0f, 2.0f }, 2.0, 0.99, 1.10, 0.0 }, "m57", 0.40, 0.030, 0.0, 5.0, true, "m57", 0.62, 0.060, -5.9 },
        { { .id = "box.punch-b", .box = Box::open, .driver = "v30", .columns = 2, .width = 712.0, .height = 508.0, .depth = 280.0, .litres = 78.0, .openness = 0.7 },
          { "box.punch-b", OpenBack { 0.40, 0.66, 0.15, 1.48, 236, 1.2 }, { 420, 1.4f, 1.2f }, { 2500, 1.9f, 1.0f }, 0.4, 1.00, 1.05, 0.0 }, "r121", 0.55, 0.080, 0.0, 5.0, false, "", 0.0, 0.0, -3.3 },
        { { .id = "box.punch-c", .box = Box::closed, .driver = "blue", .resonance = 78.0, .upper = 4700.0, .columns = 2, .rows = 4, .width = 749.0, .height = 1380.0, .depth = 330.0, .litres = 232.0, .sections = 1 },
          { "box.punch-c", Closed { 4.6, 4.4, 0.12, 104, 4.2, 42 }, { 380, 1.4f, 2.4f }, { 2350, 1.9f, 1.6f }, 2.4, 0.97, 0.98, 0.0 }, "m57", 0.45, 0.050, 0.0, 5.0, true, "c87", 0.45, 0.30, -4.8 },
    } };
    return plans;
}

file::Response boxResponse (const BoxPlan& plan, double fs)
{
    Cabinet box = plan.box; box.body = &plan.body; int block = 64; while (block * 50000.0 < 64.0 * fs) block *= 2; const int length = (int) std::ceil (4096.0 * fs / 48000.0 / block) * block;
    Grid grid; grid.prepare (fs); std::vector<Source> sources; sources.emplace_back (box, false); if (box.otherDriver[0] != 0) sources.emplace_back (box, true); for (auto& s : sources) s.prepare (grid);
    Builder builder; builder.prepare (grid, sources, block, length); Player player; player.prepare (block, length, block);
    Scene scene; scene.drivers = (int) sources.size(); scene.second = plan.pair; scene.blend = plan.pair ? 0.5 : 0.0; scene.spread = plan.pair ? 0.55 : 0.0; scene.room = 0.10;
    for (int m = 0; m < 2; ++m) for (int d = 0; d < 2; ++d)
    {
        auto& s = scene.part[(size_t) (2 * m + d)]; s.source = std::min (d, (int) sources.size() - 1); s.microphone = microphone (m == 1 && plan.pair ? plan.mic2 : plan.mic); s.position = m == 0 ? plan.position : plan.position2; s.distance = m == 0 ? plan.distance : plan.distance2; s.angle = plan.angle; s.reflections = 0.35; s.damping = plan.damping; s.close = true; s.angled = box.angledFront;
    }
    // Both microphones hear the front of the wave at the same time.
    if (plan.pair) { const double apart = (plan.distance2 - plan.distance) / kSound; for (int d = 0; d < 2; ++d) { scene.part[(size_t) d].late = std::max (0.0, apart); scene.part[(size_t) (2 + d)].late = std::max (0.0, -apart); } }
    builder.begin (scene, player.reserve()); builder.finish(); player.jump();
    file::Response out; out.left.assign ((size_t) length, 0.0f); out.right.assign ((size_t) length, 0.0f); std::vector<float> in ((size_t) length, 0.0f); in[0] = 1.0f;
    for (int i = 0; i < length; i += block) if (player.process (in.data() + i, in.data() + i, out.left.data() + i, out.right.data() + i, block)) { player.transform(); player.tails(); }
    // As loud as one another for a sound with less and less towards the top.
    double sum = 0.0; for (int c = 0; c < 2; ++c) { double low = 0.0; const double k = 1.0 - std::exp (-2.0 * kPi * 700.0 / fs); for (const float v : c == 0 ? out.left : out.right) { low += k * (v - low); sum += low * low + 0.05 * v * v; } } const auto g = (float) (0.36 * dsp::dbToGain (plan.trim) / std::sqrt (std::max (sum, 1.0e-12)) * std::sqrt (48000.0 / fs)); for (auto* s : { &out.left, &out.right }) for (float& v : *s) v *= g; return out;
}

RoomResponse roomResponse (int size, double fs)
{
    // Length, width, height; where the box stands; where the pair of microphones hangs; what a wall gives back, lows and highs.
    struct Place { double side[3], from[3], to[3], apart, low, high; }; static constexpr Place places[3] {
        { { 3.7, 2.9, 2.35 }, { 0.62, 1.31, 0.52 }, { 2.13, 1.52, 1.24 }, 0.34, 0.80, 0.66 }, { { 6.4, 4.9, 2.85 }, { 0.93, 2.17, 0.61 }, { 3.41, 2.63, 1.43 }, 0.50, 0.87, 0.74 }, { { 13.1, 9.3, 4.6 }, { 1.37, 4.22, 0.83 }, { 6.35, 4.97, 2.21 }, 0.90, 0.915, 0.79 } };
    const auto& p = places[(size_t) std::clamp (size, 0, 2)]; const int n = (int) (0.256 * fs); constexpr double sound = 343.0; RoomResponse out; const double least = std::sqrt (std::pow (p.to[0] - p.from[0], 2.0) + std::pow (p.to[1] - p.from[1], 2.0) + std::pow (p.to[2] - p.from[2], 2.0));
    for (int c = 0; c < 2; ++c)
    {
        std::vector<double> low ((size_t) n + 2, 0.0), high ((size_t) n + 2, 0.0); const double far = 0.256 * sound; const double ear[3] { p.to[0], p.to[1] + (c == 0 ? -0.5 : 0.5) * p.apart, p.to[2] };
        const int most[3] { (int) (far / (2.0 * p.side[0])) + 1, (int) (far / (2.0 * p.side[1])) + 1, (int) (far / (2.0 * p.side[2])) + 1 };
        for (int x = -most[0]; x <= most[0]; ++x) for (int ux = 0; ux < 2; ++ux) { const double dx = (ux ? -p.from[0] : p.from[0]) + 2.0 * x * p.side[0] - ear[0]; if (std::abs (dx) > far) continue; const int hx = std::abs (x - ux) + std::abs (x);
            for (int y = -most[1]; y <= most[1]; ++y) for (int uy = 0; uy < 2; ++uy) { const double dy = (uy ? -p.from[1] : p.from[1]) + 2.0 * y * p.side[1] - ear[1], two = dx * dx + dy * dy; if (two > far * far) continue; const int hy = hx + std::abs (y - uy) + std::abs (y);
                for (int z = -most[2]; z <= most[2]; ++z) for (int uz = 0; uz < 2; ++uz)
                {
                    const double dz = (uz ? -p.from[2] : p.from[2]) + 2.0 * z * p.side[2] - ear[2], d2 = two + dz * dz; if (d2 > far * far) continue; const int hits = hy + std::abs (z - uz) + std::abs (z); if (hits == 0) continue;      // the straight way is the microphone at the cloth
                    // No wall is quite straight: every image stands a little off its place, the more walls it has seen the more.
                    const double off = 0.11 * std::min (6, hits) * wave (0.618034 * (x * 7 + y * 13 + z * 19 + ux * 3 + uy * 5 + uz * 11) + 0.2718 * hits), d = std::sqrt (d2) + off * 0.35, at = (d - least) / sound * fs; if (at < 1.0 || at >= n) continue;
                    const double turned = (hits * 5 + x + 2 * y + 3 * z) & 4 ? -1.0 : 1.0, g = turned * least / d; const int i = (int) at; const double f = at - i, a = g * std::pow (p.low, hits), b = g * std::pow (p.high, hits); low[(size_t) i] += (1.0 - f) * a; low[(size_t) i + 1] += f * a; high[(size_t) i] += (1.0 - f) * b; high[(size_t) i + 1] += f * b;
                } } }
        // The two halves meet at 1.8 kHz; a room has no deep bass to give to a small box, and air takes the very top.
        auto& y = c == 0 ? out.all.left : out.all.right; y.resize ((size_t) n); dsp::OnePole a, b, deep, air; a.set (fs, 1800.0); b.set (fs, 1800.0); deep.set (fs, 95.0); air.set (fs, 7500.0); for (int i = 0; i < n; ++i) { const double v = air.low (a.low (low[(size_t) i]) + b.high (high[(size_t) i])); y[(size_t) i] = (float) deep.high (v); }
        const int soft = (int) (0.012 * fs); for (int i = 0; i < soft; ++i) y[(size_t) (n - soft + i)] *= (float) (0.5 + 0.5 * std::cos (kPi * i / soft));
    }
    double power = 0.0; for (const auto* s : { &out.all.left, &out.all.right }) for (const float v : *s) power += (double) v * v; const auto g = (float) (1.0 / std::sqrt (0.5 * power)); for (auto* s : { &out.all.left, &out.all.right }) for (float& v : *s) v *= g;
    // The last 110 ms once more, with soft edges. Nothing may come back larger than it went: the highest peak of its spectrum is measured.
    const int from = (int) (0.146 * fs); static constexpr double again[3] { 0.52, 0.70, 0.84 }; for (int c = 0; c < 2; ++c)
    {
        auto& y = c == 0 ? out.late.left : out.late.right; const auto& x = c == 0 ? out.all.left : out.all.right; y.assign ((size_t) n, 0.0f); for (int i = from; i < n; ++i) y[(size_t) i] = x[(size_t) i] * (float) std::sin (kPi * (i - from + 0.5) / (n - from));
        file::SplitFft fft (16384 * (fs > 60000.0 ? 4 : 1)); std::vector<float> re ((size_t) fft.size(), 0.0f), im ((size_t) fft.size(), 0.0f); std::copy (y.begin(), y.end(), re.begin()); fft.forward (re, im); double most = 1.0e-9; for (int k = 0; k < fft.size(); ++k) most = std::max (most, (double) std::hypot (re[(size_t) k], im[(size_t) k])); for (float& v : y) v = (float) (v * again[(size_t) std::clamp (size, 0, 2)] / most);
    }
    return out;
}
} // namespace mr::strymon
