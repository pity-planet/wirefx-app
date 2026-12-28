// The plates and the two reverbs in one block against the numbers of their specification.
#include "ReverbTestTools.h"
#include "../Source/dsp/effects/reverb/HallSets.h"
#include "../Source/dsp/effects/reverb/Parts.h"

using namespace reverbtest;

namespace
{
// Delay of a frequency through a short response: slope of its phase.
double delayAt (const Signal& h, double fs, double hz, double untilMs)
{
    Complex a = 0.0, b = 0.0;
    for (size_t i = 0; i < (size_t) (0.001 * untilMs * fs); ++i) { const Complex w = std::polar (h[i], -2.0 * kPi * hz * (double) i / fs); a += w; b += w * ((double) i / fs * 1000.0); }
    return (b / a).real();
}

void brightSheet()
{
    const std::string id = "reverb.bright-sheet";
    checkTank ({ id, { 1.84, 1.93, 2.02, 2.05, 2.01, 1.82, 1.52 }, 170.0 });
    // The first wave is over before the shortest line answers. Travel time in steel:
    // d / (2 sqrt (kappa w)), kappa from the stiffness and weight of a 0.5 mm sheet.
    Unit u (id); u.wet().set ("predelay", 0);
    const Pair h = u.impulse (0.05);
    const double kappa = std::sqrt (2.0e11 * std::pow (0.5e-3, 3) / 12.0 / (1.0 - 0.09) / (7872.0 * 0.5e-3));
    const auto travel = [kappa] (double metres, double hz) { return 1000.0 * metres / (2.0 * std::sqrt (kappa * 2.0 * kPi * hz)); };
    close (id + ": left, 250 Hz after 4 kHz, ms", delayAt (h.l, 48000.0, 250.0, 37.0) - delayAt (h.l, 48000.0, 4000.0, 37.0), travel (0.55, 250.0) - travel (0.55, 4000.0), 0.5);
    close (id + ": right, 250 Hz after 4 kHz, ms", delayAt (h.r, 48000.0, 250.0, 37.0) - delayAt (h.r, 48000.0, 4000.0, 37.0), travel (0.93, 250.0) - travel (0.93, 4000.0), 0.7);
    close (id + ": left, 1 kHz arrives after, ms", delayAt (h.l, 48000.0, 1000.0, 37.0), travel (0.55, 1000.0), 0.4);
    checkDucker (id);
}

void motionPlate()
{
    using namespace mr::reverb;
    const std::string id = "reverb.motion-plate";
    const Pair h = checkTank ({ id, { 3.23, 3.14, 3.04, 2.94, 2.76, 2.35, 1.91 }, 150.0 });
    double least = 9.0;
    for (const auto& [ms, d] : density (h.l, 48000.0)) if (ms >= 15.0 && ms <= 130.0) least = std::min (least, d);
    between (id + ": least density from 15 to 130 ms", least, 0.7, 1.3);
    // Resonances per hertz of S = 2 m2 of steel: S / (2 kappa).
    const double kappa = std::sqrt (2.0e11 * std::pow (0.5e-3, 3) / 12.0 / (1.0 - 0.09) / (7872.0 * 0.5e-3));
    share (id + ": resonances per hertz", kMotionPlateLines.seconds(), 2.0 / (2.0 * kappa), 0.03);
    // Two lines lean the same way: the slopes of their offsets go together.
    Turn turn; Drift<16> drift; turn.prepare (48000.0); turn.rate (0.25); drift.prepare (48000.0, 0x71A7u); drift.pace (2.0);
    double xy = 0, xx = 0, yy = 0, a0 = 0, b0 = 0;
    for (int i = 0; i < 60000; ++i)
    {
        turn.tick(); drift.tick();
        const double a = kTensionMs * turn.at() + kOwnMotionMs * drift.at (2), b = kTensionMs * turn.at() + kOwnMotionMs * drift.at (9);
        if (i > 0) { xy += (a - a0) * (b - b0); xx += (a - a0) * (a - a0); yy += (b - b0) * (b - b0); }
        a0 = a; b0 = b;
    }
    between (id + ": correlation of the pitch of two lines", xy / std::sqrt (xx * yy), 0.9, 1.0);
    for (double db : { -6.0, 6.0 })
    {
        Unit u (id); u.wet().set ("lowgain", db);
        const Pair g = u.impulse (9.0);
        share (id + ": bass (63 to 100 Hz) against 1 kHz, Low Gain " + std::to_string ((int) db), bandDecay (g, 80.0) / bandDecay (g, 1000.0), std::exp2 (db / 6.0), 0.15);
    }
    Unit u (id); u.wet().reset();
    u.run (noise (2.0, 48000.0, 0.1)); u.set ("hold", 1); u.run (Signal (24000, 0.0));
    const Pair a = u.run (Signal (48000, 0.0));
    for (int i = 0; i < 58; ++i) u.run (Signal (48000, 0.0));
    const Pair b = u.run (Signal (48000, 0.0));
    close (id + ": Infinite, level after a minute, dB", powerDb (energy (b, 0, 1) / energy (a, 0, 1)), 0.0, 0.5);
}

void studioPlate()
{
    const std::string id = "reverb.studio-plate";
    const Pair h = checkTank ({ id, { 1.36, 1.46, 1.54, 1.56, 1.50, 1.34, 1.11 }, 110.0 });
    size_t first = 0;
    while (std::abs (h.l[first]) < 1.0e-5 && std::abs (h.r[first]) < 1.0e-5) ++first;
    close (id + ": begins, with Predelay 20, after, ms", (double) first / 48.0, 20.0, 0.1);
}

void twinLoop()
{
    using namespace mr::reverb;
    const std::string id = "reverb.twin-loop";
    checkTank ({ id, { 2.50, 2.49, 2.46, 2.37, 2.09, 1.63, 1.28 }, 145.0 });
    // The two tanks by themselves, with a pulse into the first one only.
    static constexpr TankSet set { { { { 1013, 1249 }, { 467, 587 } } }, { { { 2267, 2549 }, { 929, 809 } } }, { 4373, 4657 }, { 3793, 3413 }, 0.65, 0.5, { { { 418, 3408, 1584, 2448, 2064, 542, 1296 }, { 571, 3984, 1392, 1776, 2736, 821, 446 } } } };
    TankPair pair; pair.prepare (48000.0, set, 1.0, 1.0);
    Primes primes; pair.design (set, Plan ({ 2.5, 1.0, 250.0, 0.45, 4500.0 }, 48000.0, 1.0), primes, true, 0, 0.0);
    Signal a, b; double opposite = 0.0, all = 0.0;
    for (int i = 0; i < 48000 * 3; ++i)
    {
        float l, r;
        pair.process (i == 0 ? 1.0f : 0.0f, 0.0f, pair.handover (1), pair.handover (0), l, r);
        a.push_back (pair.entering (0)); b.push_back (pair.entering (1));
    }
    // The specification looks at the ends of the first delays, 91 and 97 ms further on.
    const auto over = [&] (double t) { return powerDb (energy (b, 48000.0, t - 0.15 - 0.097, t + 0.4 - 0.097) / energy (a, 48000.0, t - 0.15 - 0.091, t + 0.4 - 0.091)); };
    for (double t : { 1.5, 2.0, 2.5 }) close (id + ": tank B against tank A around " + std::to_string (t).substr (0, 3) + " s, dB", over (t), 0.0, 1.5);
    close (id + ": and around 0.5 s, dB", over (0.5), 7.5, 1.5);
    pair.reset();
    for (int i = 0; i < 4800; ++i)
    {
        float l, r; const float x = i == 0 ? 1.0f : 0.0f;
        pair.process (x, x, pair.handover (1), pair.handover (0), l, r);
        for (int c = 0; c < 2; ++c) { const double o = pair.oppositeShare (c), own = (c == 0 ? l : r) - o; opposite += o * o; all += o * o + own * own; }
    }
    between (id + ": share of the opposite tank in the first 100 ms", opposite / all, 0.5, 1.0);
}

void quickSheet()
{
    const std::string id = "reverb.quick-sheet";
    const Pair h = checkTank ({ id, { 1.84, 1.89, 1.95, 1.97, 1.92, 1.75, 1.50 }, 95.0 });
    between (id + ": largest 1 ms step, 30 to 80 ms, dB", step (h, 0.030, 0.080), -20.0, 6.0); // the first arrival is at 20 ms
}

void twoSpaces()
{
    const std::string id = "reverb.two-spaces";
    const std::array<double, 7> tables[3] { { 2.68, 2.56, 2.43, 2.29, 2.01, 1.60, 1.32 }, { 1.84, 1.93, 2.02, 2.05, 2.01, 1.82, 1.52 }, { 0.50, 0.47, 0.45, 0.43, 0.38, 0.31, 0.26 } };
    const double usual[3] { 2.4, 2.1, 0.45 }; const char* const names[3] { "Hall", "Plate", "Room" };
    for (int type = 0; type < 3; ++type) for (int which = 1; which <= 2; ++which)
    {
        const std::string n = std::to_string (which);
        Unit u (id); u.wet().set ("level" + std::to_string (3 - which), 0).set ("type" + n, type).set ("time" + n, usual[type]).set ("predelay" + n, 0);
        const Pair h = u.impulse (usual[type] * 1.15 + 0.6);
        double worst = 0.0, listed = 0.0;
        for (size_t b = type == 2 ? 1 : 0; b < 7; ++b)
        {
            const double shown = u.fx().readout ((int) b + 7 * (which - 1));
            worst = std::max (worst, std::abs (bandDecay (h, kBand[b], type == 2 ? -10.0 : -5.0, type == 2 ? -40.0 : -35.0) / shown - 1.0));
            listed = std::max (listed, std::abs (shown / tables[(size_t) type][b] - 1.0));
        }
        between (id + ": " + names[type] + " as reverb " + n + ", display against the table, worst band", listed, 0.0, 0.10);
        between (id + ": " + names[type] + " as reverb " + n + ", sound against the display, worst band", worst, 0.0, 0.10);
    }
    {
        // Alone and in the middle, the room is the same as Warm Room.
        Unit u (id), room ("reverb.warm-room");
        u.wet().set ("level2", 0).set ("spread", 0).set ("type1", 2).set ("time1", 0.6).set ("density1", 6).set ("moddepth", 0);
        room.wet().set ("time", 0.6).set ("density", 6).set ("moddepth", 0);
        const Pair a = u.impulse (1.5), b = room.impulse (1.5);
        for (double hz : { 250.0, 1000.0, 4000.0 }) close (id + ": room alone against Warm Room at " + std::to_string ((int) hz) + " Hz, dB", powerDb (energy (octave (a.l, 48000.0, hz), 48000.0, 0.0, 1.5) / energy (octave (b.l, 48000.0, hz), 48000.0, 0.0, 1.5)), 0.0, 0.1);
    }
    {
        // A short room and a long hall together: steep first, then as slow as the hall.
        Unit u (id); u.wet().set ("spread", 0).set ("predelay2", 0).set ("type1", 2).set ("time1", 0.5).set ("type2", 0).set ("time2", 3.0).set ("level2", 20).set ("moddepth", 0);
        const Pair h = u.impulse (4.5);
        const double late = bandDecay (h, 1000.0, -35.0, -55.0), early = bandDecay (h, 1000.0, -5.0, -15.0);
        share (id + ": late slope at 1 kHz against the hall, s", late, u.fx().readout (3 + 7), 0.10);
        between (id + ": early slope steeper by", late / early, 1.5, 10.0);
    }
}
} // namespace

int main()
{
    brightSheet(); motionPlate(); studioPlate(); twinLoop(); quickSheet(); twoSpaces();
    return finish();
}
