#pragma once
// The oscillators of two small Marshalls, solved from their parts beside the signal like those of LaneSweep.h, on its SlowNet. What they do
// to the signal is their own: one opens and shuts a field effect transistor, the other shares plate supply and cathode with the first stage.
#include "LaneSweep.h"

namespace mr::amp::lane
{
// 1962 combo, the reissue: V6a swings when the pedal shorts 2.2k of its cathode, V6b follows its plate, and a trimmer of 22k takes the volts for the gate.
struct GateParts { double supply, rest, trim; int speed, pedal; };                 // volts at the 150k; volts of the gate that the list starts from; place of the trimmer, 0 to 1; dials
std::unique_ptr<Sweep> makeGateSweep (const GateParts&);
// 1962 combo, the first one: V2 swings all the time, and what its plate pulls through 680k and 0.1 uF opens a germanium transistor. The pedal
// joins that to the signal. Given out as volts at the gate of the field effect transistor that stands for it: `amps` at no volts, shut at `shut`.
struct BaseParts { double supply, rest, amps, shut, gain; int speed, pedal; };
std::unique_ptr<Sweep> makeBaseSweep (const BaseParts&);
// One of two, by a dial. Only that one is worked out.
std::unique_ptr<Sweep> makeEither (std::unique_ptr<Sweep> first, std::unique_ptr<Sweep> second, int dial);

// 1974 combo: V3B swings. Its plate is the supply of V3A behind 220k, and both stand on one cathode, whose foot is the Intensity dial.
struct CathodeParts { double supply, plate, cathode, behind; int speed, intensity, pedal, channel; unsigned played; };   // volts; volts that the list starts from; ohms of that plate as a source; dials; places of `channel` that have it
std::unique_ptr<Sweep> makeCathodeSweep (const CathodeParts&);
} // namespace mr::amp::lane
