// Old sound must not come back. A note is played with a control in one position, the
// control moves, the string is silent until every tail is over, and the control moves
// back: whatever is heard then was left in a delay, a filter or a voice nobody ran.
#include "PitchTestTools.h"
using namespace pitchtest;

int main()
{
    const double fs = 48000.0;
    mr::Registry registry;
    mr::registerPitch (registry);
    Signal note = silence (12000);
    addTone (note, fs, 110, 0.2, 0, -1, 6);
    int tries = 0, ghosts = 0, restless = 0;
    double loudest = -400.0;
    for (const auto& d : registry.all())
    {
        const auto& info = d->info;
        if (info.id.find ("drone") != std::string::npos) continue;           // they sound by themselves
        Unit u (info.id);
        for (size_t p = 0; p < info.params.size(); ++p)
        {
            const auto& q = info.params[p];
            if (info.id == "pitch.hold" && q.id == "trigger") continue;      // bringing sound back is what it does
            if (info.id == "pitch.scale-pair" && q.id == "delay") continue;  // a second ago is a second ago
            if (q.id.rfind ("user", 0) == 0) continue;                       // the 48 entries of the tables: nothing to leave behind
            std::vector<std::pair<float, float>> moves { { q.def, q.min }, { q.def, q.max }, { q.min, q.def }, { q.max, q.def } };
            if (q.unit == mr::Unit::choice) { moves.clear(); for (float v = q.min; v < q.max; ++v) { moves.push_back ({ v, v + 1 }); moves.push_back ({ v + 1, v }); } }
            for (const auto& [from, to] : moves)
            {
                if (from == to) continue;
                u.fx().setParameter ((int) p, from);
                u.settle();
                u.run (note);
                u.fx().setParameter ((int) p, to);
                u.run (note);                                                // a voice that is switched off stops in the middle of it
                const double tail = u.fx().tailSeconds();
                if (tail > 3.0) continue;                                    // a release of seconds: still sounding, rightly
                u.run (silence ((int) ((tail + 0.4) * fs)));
                const Pair quiet = u.run (silence (2400));
                u.fx().setParameter ((int) p, from);
                const Pair back = u.run (silence (17000));                   // longer than the longest pre-delay
                const double was = db (std::max (peak (quiet.l), peak (quiet.r))), now = db (std::max (peak (back.l), peak (back.r)));
                ++tries;
                if (was > -66) { ++restless; std::printf ("      %s, %s at %g: %.0f dBFS after its tail\n", info.id.c_str(), q.id.c_str(), to, was); continue; }
                loudest = std::max (loudest, now);
                if (now > -66) { ++ghosts; std::printf ("      %s, %s from %g to %g and back: %.0f dBFS out of silence\n", info.id.c_str(), q.id.c_str(), from, to, now); }
            }
            u.fx().setParameter ((int) p, q.def);
        }
    }
    std::printf ("      %d moves\n", tries);
    between ("moves tried", tries, 900, 100000);
    near ("moves after which old sound comes back", ghosts, 0, 0);
    near ("settings that sound longer than their tail", restless, 0, 0);
    between ("loudest sound after silence, dBFS", loudest, -400, -66);
    return finish();
}
