// Alley Distortion, the one netlist among the late types, against the tables of the
// specification, and the number given for its uneven diodes.
#include "DriveTestLate.h"
#include "DriveTestLoudCheck.h"
#include "DriveTestTableCheck.h"

using namespace drivetest;

int main()
{
    checkTables (67, 68);
    checkLoud (67, 68);
    section ("One germanium diode against a red LED");
    Subject s ("drive.alley");
    s.set ("distortion", 10.0); s.set ("clip", 10.0);
    // Once both diodes clip all the time the wave is a square again, only with uneven halves,
    // and a coupling capacitor hides that. The difference sounds in the last part of a note.
    within ("full distortion, Clip 10: second harmonic of 220 Hz at -52 dBFS, dBc", play (s, 220.0, -52.0).h[2], -20.0, 0.0);
    const double normal = play (s, 220.0, -18.0).level; s.set ("clip", 0.0); within ("Clip at 0 takes the germanium diode away: louder by, dB", play (s, 220.0, -18.0).level - normal, 1.0, 12.0);
    return finish();
}
