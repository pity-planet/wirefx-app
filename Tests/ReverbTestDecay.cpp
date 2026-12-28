// The time on the display against the sound, for every reverb with a decay knob and
// over the whole travel of that knob.
#include "ReverbTestTools.h"

using namespace reverbtest;

namespace
{
// Decay from the energy of two far stretches, for tails that outlast the measurement.
double longDecay (const Pair& p, double hz, double a, double b, double wide)
{
    const Signal l = hz < 1000.0 ? octave (p.l, p.fs, hz) : third (p.l, p.fs, hz), r = hz < 1000.0 ? octave (p.r, p.fs, hz) : third (p.r, p.fs, hz);
    const auto e = [&] (double t) { return powerDb (energy (l, p.fs, t, t + wide) + energy (r, p.fs, t, t + wide)); };
    return 60.0 * (b - a) / (e (a) - e (b));
}

void decays()
{
    for (const auto& id : all())
    {
        Unit probe (id);
        const std::string knob = timeOf (probe);
        if (knob.empty() || id == "reverb.shaped-tail" || id == "reverb.brown-tank" || id == "reverb.two-spaces") continue;
        const auto& p = probe.info().params[(size_t) probe.index (knob)];
        const bool late = id == "reverb.slow-bloom" || id == "reverb.glint-bloom" || id == "reverb.sky-wash" || id == "reverb.deep-cavern";
        // Where first reflections or an onset stand beside the tail, the line starts below them.
        const bool early = id == "reverb.motion-plate" || id == "reverb.off-mic" || id == "reverb.motion-room" || id == "reverb.echo-chamber" || id == "reverb.tiled-bath" || id == "reverb.small-space" || id == "reverb.warm-room" || id == "reverb.stairwell";
        double worst = 0.0; std::string where;
        // Overtone has no switch for its voice, which moves energy from every band into the
        // one above. Its two lowest bands at ordinary decays are the plain tank.
        const bool sings = id == "reverb.overtone";
        const bool spring = id == "reverb.combo-spring" || id == "reverb.boxed-springs";
        for (double x : { 0.0, 0.25, 0.75, 1.0 })
        {
            // A spring cannot be over before its slowest wave has come back a few times.
            const double t = std::max (p.min * std::pow (p.max / p.min, x), spring ? 0.6 : 0.0);
            if (sings && t > 4.0) continue;
            Unit u (id); plain (u); u.set (knob, t);
            const double seconds = std::clamp (t * (late ? 1.6 : 1.0) + 0.7, 0.8, 14.0);
            const Pair h = u.impulse (seconds);
            // Of a very short decay only the bands with enough resonances mean anything.
            const double from = late || (early && t < 0.21 && id != "reverb.motion-plate") ? -20.0 : (early ? -12.0 : -5.0), to = from - 30.0;
            for (int b = 1; b < (sings ? 3 : (spring ? 5 : 6)); ++b)
            {
                const double shown = u.fx().readout (b), width = kBand[b] < 1000.0 ? 0.7071 * kBand[b] : 0.2316 * kBand[b];
                if (width * shown < 40.0) continue;
                const double heard = shown * 1.1 < seconds ? bandDecay (h, kBand[b], from, to) : longDecay (h, kBand[b], late ? 4.0 : 1.5, seconds - 2.0, 2.0);
                const double off = std::abs (heard / shown - 1.0);
                if (off > worst) { worst = off; char text[64]; std::snprintf (text, sizeof text, "%.2f s, %.0f Hz", t, kBand[b]); where = text; }
            }
        }
        between (id + ": sound against display over the whole knob, worst (" + where + ")", worst, 0.0, 0.10);
    }
}
} // namespace

int main()
{
    decays();
    return finish();
}
