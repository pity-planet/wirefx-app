// What every block has to get right whatever it does (see DriveTestContractCheck.h), for the
// types from Broad Distortion on, except the two that hold other blocks.
#include "DriveTestContractCheck.h"

using namespace drivetest;

int main()
{
    checkContract (54, 63);  // Broad Distortion to Low Iron
    checkContract (64, 65);  // Forward
    checkContract (66, 70);  // Anvil to Strata
    checkContract (71, 81);  // Harbor to Ferric

    section ("drive.heavy-finish, whose two sides share their gain on purpose");
    {
        Subject s ("drive.heavy-finish");
        const Samples low = strum (110.0, 0.35), high = strum (196.0, 0.25);
        s.reset(); Samples l = low, r = low; s.run (l, r); const Samples first = l;
        within ("a mono signal stays in the centre", furthest (l, r), 0.0, 0.0);
        s.run (high); s.reset(); within ("silence after reset(), dBFS", db (peakOf (s.run (Samples (4800, 0.0f)))), -400.0, -120.0);
        double blocks = 0.0; for (int size : { 1, 7, 512 }) { s.reset(); blocks = std::max (blocks, furthest (inBlocks (s, low, size), first)); }
        within ("blocks of 1, 7 and 512 samples, and the same again", blocks, 0.0, 1.0e-6);
        s.reset(); l = low; r = high; s.run (l, r); Samples a = high, b = low; s.reset(); s.run (a, b);
        within ("the sides may change places", std::max (furthest (l, b), furthest (r, a)), 0.0, 1.0e-6);
        double loudest = 0.0; dsp::Noise random (0xD41Eu);
        for (double fs : { 44100.0, 96000.0, 192000.0 }) { Subject x ("drive.heavy-finish", fs); for (int part = 0; part < 10; ++part) { x.set ("dynamics", 20.0 * random.next()); x.set ("tone", 6.0 * random.next()); x.set ("natural", 50.0 * random.next()); Samples y = strum (82.0, 2.0, 0.05, fs); for (auto& v : y) v += (float) random.next(); loudest = std::max (loudest, peakOf (x.run (y))); } }
        within ("beaten hard at three rates: never above -0.5 dBFS", db (loudest), -20.0, -0.499);
    }
    return finish();
}
