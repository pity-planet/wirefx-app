// Knobs and switches that jump while a note sounds. A smooth low tone goes in, so what
// appears far above it in the first tenth of a second after a jump, and was not there
// before or after, is a click. Every parameter of every block jumps between its ends and
// its default; switches go through all their positions.
#include "PitchTestTools.h"
using namespace pitchtest;

namespace
{
constexpr double fs = 48000.0, kAbove = 3500.0;

// Loudest moment of what lies above kAbove.
double hiss (const Signal& s, int from, int to)
{
    mr::dsp::Biquad a, b;
    a.highpass (fs, kAbove, 0.5412); b.highpass (fs, kAbove, 1.3066);
    double p = 0.0;
    for (int i = std::max (0, from - 2000); i < to; ++i)
    {
        const double y = b.process (a.process (s[(size_t) i]));
        if (i >= from) p = std::max (p, std::abs (y));
    }
    return p;
}
} // namespace

int main (int argc, char**)
{
    const bool list = argc > 1;                                              // shows the worst jump of every block
    const double limit = -44.0;                                              // against the loudest sample of the sound
    mr::Registry registry;
    mr::registerPitch (registry);
    const int before = 26000 + 17, after = 26000;
    Signal normal = silence (before + after), quiet = normal;
    addTone (normal, fs, 110, 0.25, 0, -1, 3);
    addTone (quiet, fs, 110, 0.05, 0, -1, 3);                                // below the clipping of the two circuits

    int jumps = 0;
    double worst = -400.0;
    for (const auto& d : registry.all())
    {
        const auto& info = d->info;
        // The brightness of these four moves by itself, by more than any click.
        bool restless = false;
        for (const char* id : { "pitch.peak-sweep", "pitch.pulse-strings", "pitch.nerve", "pitch.lab-noises" }) restless = restless || info.id == id;
        if (restless) continue;
        Unit u (info.id);
        const Signal& in = info.method == mr::Method::circuit ? quiet : normal;
        // Voices that are silent by default are turned up, so that their knobs do something.
        const struct { const char *block, *param; float value; } awake[] {
            { "twin-shift", "voices", 1 }, { "key-voices", "voices", 2 }, { "low-chord", "oct2", 50 }, { "choir-stack", "oct2", 50 }, { "choir-stack", "up2", 50 },
            { "trio", "level3", 50 }, { "treadle", "mode", 21 }, { "treadle", "position", 50 }, { "heel-toe", "position", 50 }, { "chord-treadle", "position", 50 }, { "lockstep", "ringer", 1 } };
        std::vector<float> rest;
        for (const auto& p : info.params)
        {
            rest.push_back (p.def);
            for (const auto& a : awake) if (info.id.substr (6) == a.block && p.id == a.param) { rest.back() = a.value; u.set (p.id, a.value); }
        }

        double most = -400.0;
        std::string which;
        for (size_t p = 0; p < info.params.size(); ++p)
        {
            const auto& q = info.params[p];
            // A slow attack that becomes a short one while it rises is meant to jump.
            if ((info.id == "pitch.basalt" || info.id == "pitch.ensemble-haze") && (q.id == "attack" || q.id == "decay")) continue;
            std::vector<std::pair<float, float>> moves { { q.min, q.max }, { q.max, q.min }, { q.def, q.max }, { q.min, q.def } };
            if (q.unit == mr::Unit::choice) for (float v = q.min + 1; v <= q.max; ++v) moves.push_back ({ v - 1, v });
            for (const auto& [from, to] : moves)
            {
                if (from == to) continue;
                u.fx().setParameter ((int) p, from);
                u.settle();
                Take t (u, in);
                t.play (before);
                u.fx().setParameter ((int) p, to);
                t.rest();
                ++jumps;
                for (const Signal* s : { &t.l, &t.r })
                {
                    const double usual = std::max (hiss (*s, before - 9600, before), hiss (*s, (int) s->size() - 9600, (int) s->size()));
                    const double now = hiss (*s, before, before + 4800);
                    const double loudest = std::max (peak (*s, before - 9600, 9600), peak (*s, (int) s->size() - 9600, 9600)), click = db (now / loudest);
                    if (now < 1.6 * usual || click <= most) continue;       // 4 dB: part of the sound itself
                    most = click;
                    which = text ("%s from %g to %g", q.id.c_str(), from, to);
                }
            }
            u.fx().setParameter ((int) p, rest[p]);
        }
        worst = std::max (worst, most);
        if (most > limit || list) between (info.id + ": " + (which.empty() ? std::string ("no jump") : which) + ", dB", most, -400, limit);
    }
    std::printf ("      %d jumps\n", jumps);
    between ("jumps tried", jumps, 1000, 100000);
    between ("loudest click of all blocks against the sound, dB", worst, -400, limit);
    return finish();
}
