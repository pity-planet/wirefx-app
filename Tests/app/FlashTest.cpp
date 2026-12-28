// The light of every effect, played hard at up to twelve strokes a second: it never flashes more than three times
// within a second. A flash is a rise and a fall of a tenth of its strength.
#include "../../Source/dsp/Catalog.h"
#include "../../Source/plugin/device/Reaction.h"
#include <algorithm>
#include <cstdio>

int main()
{
    mr::Registry all; mr::registerAll (all); int bad = 0, worst = 0, most = 0; std::string who;
    for (const auto& d : all.all()) for (const float strokes : { 2.0f, 4.0f, 8.0f, 12.0f }) for (const bool fast : { false, true })
    {
        std::vector<float> v; for (const auto& p : d->info.params) { float x = p.def; if (fast && p.unit == mr::Unit::hertz && p.max <= 40.0f) x = p.max; if (fast && p.unit == mr::Unit::milliseconds) x = p.min; v.push_back (x); }
        device::Reaction r; std::vector<float> flashes; float low = 0.0f, high = 0.0f; bool up = false; int count = 0;
        for (int i = 0; i < 60 * 12; ++i)
        {
            const float t = (float) i / 60.0f, in = std::exp (-std::fmod (t, 1.0f / strokes) * 14.0f) * 0.8f; r.step (1.0f / 60.0f, d->info, v.data(), in, in, -12.0f * in);
            float p = 0.0f; for (const auto& l : r.lamps) p = std::max (p, l.power);
            if (! up) { low = std::min (low, p); if (p > low + 0.1f) { up = true; high = p; } } else { high = std::max (high, p); if (p < high - 0.1f) { up = false; low = p; flashes.push_back (t); while (flashes.front() < t - 1.0f) flashes.erase (flashes.begin()); count = std::max (count, (int) flashes.size()); } }
        }
        ++worst; if (count > most) { most = count; who = d->info.id; } if (count > 3) { ++bad; if (bad < 12) std::printf ("FAIL  %s at %.0f strokes a second%s: %d flashes\n", d->info.id.c_str(), strokes, fast ? ", fastest" : "", count); }
    }
    std::printf ("%d checks, %d failed; most in one second: %d (%s)\n", worst, bad, most, who.c_str()); return bad != 0;
}
