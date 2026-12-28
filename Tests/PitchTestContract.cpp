// What every block of the family owes the rig: a complete description, no memory after
// reset(), the same result for any block size, sane output at any setting, silence for
// silence, other sample rates, NaN refused.
#include "PitchTestTools.h"

#include <set>
using namespace pitchtest;

int main()
{
    // The 41 blocks of the first specification and seven that came later. Their ids are written down here, so that none
    // can go missing.
    const char* ids[48] { "stair-sub", "lockstep", "deep-range", "choir-stack", "mono-octave", "low-chord", "twin-shift", "chord-glide", "capo", "treadle", "chord-treadle", "heel-toe",
        "plunge", "key-voices", "scale-pair", "octave-halo", "twelve", "hold", "sitar", "fretless", "shaped-lead", "basalt", "trio", "triad-drone", "quad-drone", "nerve", "eight-wave",
        "stop-sweep", "pulse-strings", "gravel-pulse", "fever-saw", "peak-sweep", "floor-shapes", "funk-ladder", "solo-synth", "ensemble-haze", "lab-noises", "fixed-ring", "interval-lead",
        "twin-low", "tuned-clang",
        "low-switch", "splice-box", "lever-shifter", "four-hands", "standing-air", "nine-tapes", "ten-doors" };
    mr::Registry registry;
    mr::registerPitch (registry);
    between ("blocks in the family, 60 or more", (double) registry.all().size(), 60, 1000);
    int missing = 0, wrong = 0, circuits = 0;
    std::set<std::string> names;
    for (const char* id : ids) if (registry.find (std::string ("pitch.") + id) == nullptr) { ++missing; std::printf ("      missing: %s\n", id); }
    for (const auto& d : registry.all())
    {
        const auto& i = d->info;
        names.insert (i.name);
        if (i.method == mr::Method::circuit) ++circuits;
        bool ok = ! i.name.empty() && ! i.category.empty() && ! i.reference.empty() && i.note.size() > 40 && i.params.size() >= 4;
        // Names and notes carry no maker's name; the reference does.
        for (const char* brand : { "BOSS", "Boss", "Whammy", "HX ", "Helix", "Eventide", "POG", "Mu-Tron", "Digitech", "Korg", "Roland", "Anagram", "OctaBass" })
            if (i.name.find (brand) != std::string::npos) ok = false;
        std::set<std::string> params;
        for (const auto& p : i.params)
        {
            ok = ok && params.insert (p.id).second && p.min < p.max && p.def >= p.min && p.def <= p.max && p.skew > 0;
            if (p.unit == mr::Unit::choice) ok = ok && p.choices.size() >= 2 && p.min == 0 && p.max == (float) p.choices.size() - 1;
        }
        if (! ok) { ++wrong; std::printf ("      description: %s\n", i.id.c_str()); }
    }
    near ("missing blocks", missing, 0, 0);
    near ("blocks with a faulty description", wrong, 0, 0);
    near ("different names", (double) names.size(), (double) registry.all().size(), 0);
    near ("blocks solved from component values", circuits, 3, 0);

    // --- behaviour -----------------------------------------------------------------------------------------------
    const int sec = 48000;
    Signal play = silence (sec);
    addPluck (play, 48000, 110, 0.3, 2000, 14000, 3);
    addPluck (play, 48000, 164.8138, 0.3, 16000, 14000, 4);
    for (double hz : { 110.0, 138.5913, 164.8138 }) addPluck (play, 48000, hz, 0.15, 31000, 17000, 5);
    const Signal loud = noise (sec / 2, 0.8, 11);

    int memory = 0, blocks = 0, notFinite = 0, hums = 0, runaway = 0, rates = 0, nan = 0, stereo = 0;
    double loudestSilence = -400;
    for (const char* name : ids)
    {
        const std::string id = std::string ("pitch.") + name;
        const bool generator = id.find ("drone") != std::string::npos;
        Unit u (id);
        const Signal first = u.fresh (play);
        // Loud noise, then reset: the same phrase has to come out the same.
        u.run (loud);
        const Signal again = u.fresh (play);
        if (apart (first, again, 0, sec) > 1.0e-6) { ++memory; std::printf ("      %s remembers: %.1f dB\n", id.c_str(), db (apart (first, again, 0, sec))); }
        // Blocks of 1, 37 and 512 samples against 64.
        for (int size : { 1, 37, 512 })
        {
            Unit v (id, 48000, size);
            if (apart (first, v.fresh (play), 0, sec) > 1.0e-5) { ++blocks; std::printf ("      %s at blocks of %d: %.1f dB\n", id.c_str(), size, db (apart (first, v.fresh (play), 0, sec))); }
        }
        // Silence in, silence out.
        const double hum = db (peak (u.fresh (silence (sec / 2))));
        if (! generator) { loudestSilence = std::max (loudestSilence, hum); if (hum > -100) { ++hums; std::printf ("      %s hums at %.0f dBFS\n", id.c_str(), hum); } }
        // Turn every knob to random places while it plays, at four rates.
        for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            Unit w (id, fs, 48);
            uint32_t r = 12345;
            const auto chance = [&r] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (double) r / 4294967296.0; };
            Take t (w, play);
            while (t.at < (int) play.size())
            {
                for (int k = 0; k < 3; ++k)
                {
                    const size_t p = (size_t) (chance() * (double) w.info().params.size());
                    const auto& q = w.info().params[p];
                    const double at = chance();
                    w.fx().setParameter ((int) p, (float) (at < 0.2 ? q.min : (at > 0.8 ? q.max : q.min + (q.max - q.min) * (at - 0.2) / 0.6)));
                }
                t.play (960);
            }
            double most = 0; bool finite = true;
            for (const Signal* s : { &t.l, &t.r }) for (float x : *s) { finite = finite && std::isfinite (x); most = std::max (most, (double) std::abs (x)); }
            if (! finite) { ++notFinite; std::printf ("      %s at %.0f Hz is not finite\n", id.c_str(), fs); }
            if (most > 30.0) { ++runaway; std::printf ("      %s at %.0f Hz reaches %.0f\n", id.c_str(), fs, most); }
        }
        // The default sound is as loud at any other rate as at 48 kHz. The sound of the effect alone: beside the direct sound
        // two partials of the same pitch add or cancel by the few samples that lie between them, which says nothing of a level.
        const auto alone = [] (Unit& w) { for (size_t p = 0; p < w.info().params.size(); ++p) if (w.info().params[p].id == "direct" && w.info().params[p].def > 0.0f) w.fx().setParameter ((int) p, w.info().params[p].min); };
        Unit usual (id); alone (usual); const Signal there = usual.fresh (play);
        for (double fs : { 44100.0, 96000.0, 192000.0 })
        {
            Unit w (id, fs);
            const auto at = [fs] (int n) { return (int) (n * fs / 48000.0); };
            Signal same = silence (at (sec));
            addPluck (same, fs, 110, 0.3, at (2000), at (14000), 3);
            addPluck (same, fs, 164.8138, 0.3, at (16000), at (14000), 4);
            alone (w); const double a = rms (there, 4000, 26000), b = rms (w.fresh (same), at (4000), at (26000));
            if (std::abs (db (a / b)) > 1.5) { ++rates; std::printf ("      %s: %.1f dB between 48 and %.1f kHz\n", id.c_str(), db (a / b), fs / 1000.0); }
        }
        // NaN as a parameter value does no harm.
        for (size_t p = 0; p < u.info().params.size(); ++p) u.fx().setParameter ((int) p, std::nanf (""));
        for (float x : u.fresh (play)) if (! std::isfinite (x)) { ++nan; std::printf ("      %s does not survive NaN\n", id.c_str()); break; }
        // A middle signal stays in the middle where the original is mono.
        if (std::string (name) == "stair-sub" || std::string (name) == "lockstep" || std::string (name) == "treadle" || std::string (name) == "deep-range" || std::string (name) == "capo")
        {
            Unit w (id);
            w.settle();
            const Pair p = w.run (play);
            if (apart (p.l, p.r, 0, sec) > 0) { ++stereo; std::printf ("      %s leaves the middle\n", id.c_str()); }
        }
    }
    near ("blocks that remember after reset()", memory, 0, 0);
    near ("results that depend on the block size", blocks, 0, 0);
    near ("blocks that hum without input", hums, 0, 0);
    near ("runs with random knobs that were not finite", notFinite, 0, 0);
    near ("runs with random knobs above +30 dBFS", runaway, 0, 0);
    near ("blocks that change their level with the sample rate", rates, 0, 0);
    near ("blocks that do not survive NaN", nan, 0, 0);
    near ("mono blocks that leave the middle", stereo, 0, 0);

    // Tails: after the time each block names, its sound has fallen by 60 dB.
    int longer = 0;
    for (const char* name : ids)
    {
        const std::string id = std::string ("pitch.") + name;
        if (id.find ("drone") != std::string::npos) continue;
        Unit u (id);
        // This one holds a note until it is let go, for as long as it takes. Its tail begins there.
        if (std::string (name) == "hold")
        {
            Signal x = silence (4 * sec); addPluck (x, 48000, 146.8324, 0.3, 1000, 37400, 6); u.settle(); const Signal held = u.run (x).l; const double top = peak (held), stands = peak (held, 3 * sec);
            u.fx().setParameter (0, 0.0f); const double tail = u.fx().tailSeconds(); const Signal after = u.run (silence ((int) (48000 * (tail * 1.3 + 0.3)))).l; const double end = peak (after, (int) after.size() - 2400);
            if (stands < 0.1 * top || end > 0.0015 * top) { ++longer; std::printf ("      %s: holds at %.0f dB, %.0f dB after it was let go\n", id.c_str(), db (stands / top), db (end / top)); }
            continue;
        }
        const double tail = u.fx().tailSeconds();
        Signal x = silence ((int) (48000 * (0.8 + tail * 1.3 + 0.3)));
        addPluck (x, 48000, 146.8324, 0.3, 1000, 37400, 6);
        const Signal y = u.fresh (x);
        const double top = peak (y), end = peak (y, (int) y.size() - 2400);
        if (end > 0.0015 * top) { ++longer; std::printf ("      %s: %.0f dB after %.2f s\n", id.c_str(), db (end / top), tail * 1.3 + 0.3); }
    }
    near ("blocks that ring longer than they say", longer, 0, 0);
    return finish();
}
