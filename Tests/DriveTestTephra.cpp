// Tephra Distortion: the engine written by hand against the same circuit as a netlist, on the solver
// of the family, with everything the netlist has more: op-amps of finite speed.
#include "DriveTestContractCheck.h"
#include "../Source/dsp/effects/drive/TephraDistortion.h"

using namespace drivetest;

namespace
{
const char* const kCircuit = R"(
V VA va 0 8.7;  V VB vb 0 4.56;  IN in;  C C1 in a1 22n;  R R1 a1 vb 330k;  R R2 a1 a 10k;  C C2 a 0 47p;
U IC1A a b c TL072 7.3 1.4;  R R3 b vb 22k;  R R4 b c 39k;
# tight
C C3 c d 10n;  R R5 d d1 4.7k;  P TIGHT vb vb d1 100k C;  R R6 d e 10k;  C C4 e 0 1n;
# gain stage with LEDs in its loop
U IC2A e f g TL072 7.3 1.4;  R R8 f f1 22k;  C C6 f1 0 100n;  C C5 f g 47p;  R R7 f h 22k;  P GAIN h g g 1M A;
D D2 h g LEDRED;  D D3 g h LEDRED;
# second one, with silicon
C C7 g i 47n;  R R9 i j 22k;  U IC3A vb j k TL072 7.3 1.4;  R R10 j k 220k;  R R11 j l 22k;  C C8 l k 120p;
D D4 l l1 1N914;  D D5 l1 k 1N914;  D D6 k l2 1N914;  D D7 l2 l 1N914;
# trimmer stage
R R12 k m 27k;  U IC3B vb m n TL072 7.3 1.4;  R R13 m m1 10k;  C C9 m1 n 220p;  P TRIM m1 n n 100k B;
# presence, LEDs across the signal, treble
P PRESENCE p p n 10k C;  R R14 p q 2.2k;  C C10 q 0 10n;  D D8 q vb LEDRED;  D D9 vb q LEDRED;
P TREBLE s r q 100k B;  C C11 s 0 4.7n;
# bass
U IC4A r t u TL072 7.3 1.4;  C C12 t u 22n;  R R15 t t1 33k;  R R16 t1 u 33k;  C C13 t1 t2 220n;  P BASS 0 0 t2 100k C;
# volume
R R17 u v 2.2k;  P VOLUME vb w v 50k A;  R R18 w vb 470k;  R R19 w x 2.2k;  U IC4B x z z TL072 7.3 1.4;
C C16 z o 220n;  R R22 o 0 100k;  R R23 o out 2.2k;  R RL out 0 1M;  OUT out;
)";
}

int main()
{
    const std::vector<std::pair<const char*, const char*>> knobs { { "volume", "VOLUME" }, { "gain", "GAIN" }, { "tight", "TIGHT" }, { "bass", "BASS" }, { "treble", "TREBLE" }, { "presence", "PRESENCE" }, { "trim", "TRIM" } };
    Registry r; { drive::Pedal p ("net", "net", "", ""); for (const auto& [id, pot] : knobs) p.knob (id, id, 5, { pot }); p.oversampling (4).circuit (kCircuit).addTo (r); }
    Subject hand ("drive.tephra");
    section ("By hand and by the solver: what is left when one is taken from the other, dB");
    for (const auto& [name, set] : { std::pair { "defaults", std::vector<double> { 2, 1.5, 4, 5, 5, 5, 5 } }, std::pair { "all in the middle", std::vector<double> { 5, 5, 5, 5, 5, 5, 5 } }, std::pair { "everything up", std::vector<double> { 8, 10, 0, 10, 10, 10, 10 } }, std::pair { "little gain", std::vector<double> { 5, 0, 10, 0, 8, 2, 0 } } })
    {
        const auto net = r.find ("net")->create(); for (size_t i = 0; i < set.size(); ++i) { net->setParameter ((int) i, (float) set[i]); hand.fx().setParameter ((int) i, (float) set[i]); } net->prepare (kFs, 128);
        for (double peak : { 0.001, 0.05, 0.4 })
        {
            const Samples x = strum (110.0, peak); Samples l = x, q = x; net->reset(); for (size_t i = 0; i < l.size(); i += 128) { Block b; b.left = l.data() + i; b.right = q.data() + i; b.numSamples = (int) std::min<size_t> (128, l.size() - i); net->process (b); }
            hand.reset(); const Samples y = hand.run (x); double a = 0.0, b = 0.0; for (size_t i = 0; i < y.size(); ++i) { a += (double) y[i] * y[i]; b += (double) l[i] * l[i]; }
            within (std::string (name) + ", stroke of " + std::to_string (peak).substr (0, 5), apart (y, l), -200.0, -26.0); close ("  level, dB", 10.0 * std::log10 (a / b), 0.0, 0.15);
        }
    }
    return finish();
}
