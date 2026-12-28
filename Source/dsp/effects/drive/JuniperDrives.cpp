// Two op-amp stages that share one Drive pot, and diodes with a higher drop than usual.
#include "Pedal.h"

namespace mr::drive
{
void addJuniperDrive (Registry& r)
{
    Pedal ("drive.juniper", "Juniper Drive", "Analogman Prince of Tone",
           "Every stage solved from component values. Presence, Low Mids and Turbo are a trimmer and switches inside the original. "
           "The diodes are fitted to their published drop of 0.82 V.")
        .knob ("drive", "Drive", 5, { "DRIVE" })
        .knob ("tone", "Tone", 5, { "TONE" })
        .knob ("level", "Level", 9.5, { "VOLUME" })
        .knob ("presence", "Presence", 0, { "PRESENCE" })
        .choice ("mode", "Mode", 1, { { "boost", "Boost" }, { "od", "Overdrive" }, { "dist", "Distortion" } })
        .choice ("mids", "Low Mids", 0, { { "off", "Off" }, { "on", "On" } })
        .choice ("turbo", "Turbo", 0, { { "off", "Off" }, { "on", "On" } })
        .oversampling (4)
        .circuit (R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a 22n;  R R1 a vb 1M;
# first stage; Drive shares its track between this loop and the next input
U IC1A a b c JRC4580 8 1;  C C2 b c 100p;  R R3 b d 27k;  R R4 b e 33k;  C C3 e d 10n;  [mids=on] C C4 e d 1u;
C C5 d 0 10n;  R R2 b f 10k;  P DRIVE f c g 100k B;  R R5 c g 100k;  R R6 g h 10k;  [turbo=on] R R7 g h 10k;
C C6 h i 100n;
# second stage
U IC1B vb i j JRC4580 8 1;  C C7 i j 47p;  R R8 i j 220k;  [mode=od] R R9 i k 6.8k;  [mode=od] D D4 k k1 MA856;
[mode=od] D D5 k1 j MA856;  [mode=od] D D2 j k2 MA856;  [mode=od] D D3 k2 k MA856;  [mode=od] R SWS j l 1;
[mode=dist] D D4 vb k1 MA856;  [mode=dist] D D5 k1 l MA856;  [mode=dist] D D2 l k2 MA856;
[mode=dist] D D3 k2 vb MA856;
# clipper of the distortion mode
C C15 j l1 100n;  R R10 l1 l 1k;
# tone, presence and volume
R R11 l m 1k;  P TONE t o m 25k B;  C C8 t vb 10n;  R R12 o p 6.8k;  P PRESENCE q p p 50k B;  C C9 q vb 10n;
P VOLUME vb r p 100k A;  C C10 r out 2u;  R R13 out 0 1M;  OUT out;
)")
        .addTo (r);
}

// One channel of the pair. The second one hangs on its output: 1 M in parallel.
constexpr const char* kJuniperChannel = R"(
V VA va 0 9;  V VB vb 0 4.5;  IN in;  C C1 in a 22n;  R R1 a vb 1M;
# first stage; Drive shares its track between this loop and the next input
U IC1A a b c JRC4580 8 1;  C C2 b c 100p;  R R4 b d 27k;  R R5 b e 33k;  C C3 e d 10n;  C C4 d 0 10n;  R R2 b f 100k;
[gain=high] R R3 b f 1k;  P DRIVE f c g 100k B;
# second stage
R R6 g h 10k;  C C5 h i 100n;  U IC1B vb i j JRC4580 8 1;  R R7 i j 220k;  [soft=on] R R8 i k 6.8k;
[soft=on] D D2 k k1 MA856;  [soft=on] D D3 k1 j MA856;  [soft=on] D D4 j k2 MA856;  [soft=on] D D5 k2 k MA856;
# hard clipper, tone, presence and volume
R R9 j l 1k;  [hard=on] D D6 l vb 1N4148;  [hard=on] D D7 vb l 1N4148;  P TONE t o l 25k B;  C C6 t vb 10n;
R R10 o p 6.8k;  P PRESENCE q p p 50k B;  C C7 q vb 10n;  P VOLUME vb r p 100k A;  C C8 r out 2u;  R R11 out 0 1M;
OUT out;
)";

void addDoubleJuniper (Registry& r)
{
    const std::vector<std::pair<std::string, std::string>> offOn { { "off", "Off" }, { "on", "On" } }, lowHigh { { "low", "Low" }, { "high", "High" } };
    Pedal ("drive.juniper-pair", "Double Juniper", "Analogman King of Tone (V4)",
           "Two complete channels in series, A into B, solved from component values. Presence, the clipping switches and High Gain sit inside the original. "
           "Each channel can be switched off; the diodes in the loop are fitted to their published drop of 0.82 V.")
        .knob ("drive-a", "Drive A", 5, { "DRIVE" })
        .knob ("tone-a", "Tone A", 5, { "TONE" })
        .knob ("level-a", "Level A", 9.3, { "VOLUME" })
        .knob ("drive-b", "Drive B", 5, { "2:DRIVE" })
        .knob ("tone-b", "Tone B", 5, { "2:TONE" })
        .knob ("level-b", "Level B", 9.3, { "2:VOLUME" })
        .engage ("a-on", "Channel A", true, 0)
        .engage ("b-on", "Channel B", false, 1)
        .knob ("presence-a", "Presence A", 0, { "PRESENCE" })
        .choice ("soft", "Soft Clip A", 1, offOn)
        .choice ("hard", "Hard Clip A", 0, offOn)
        .choice ("gain", "High Gain A", 0, lowHigh)
        .knob ("presence-b", "Presence B", 0, { "2:PRESENCE" })
        .choice ("soft-b", "Soft Clip B", 1, offOn, "2:soft")
        .choice ("hard-b", "Hard Clip B", 0, offOn, "2:hard")
        .choice ("gain-b", "High Gain B", 0, lowHigh, "2:gain")
        .oversampling (4)
        .circuit (kJuniperChannel)
        .circuit (kJuniperChannel)
        .addTo (r);
}
} // namespace mr::drive
