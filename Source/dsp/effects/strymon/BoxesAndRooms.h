#pragma once
// Nine loudspeaker cabinets and three rooms as responses, for Three and a Room (ThreeAndRoom.cpp). The cabinets are described with
// the drivers, boxes and microphones of the family "cab" and worked out once, off the audio thread; the rooms are boxes with
// walls, whose mirror images are counted one by one for as long as the pedal's own responses last.
#include "../../blocks/Convolver.h"
#include "../cab/Builder.h"
#include "../cab/CabBlock.h"
#include "Frame.h"

namespace mr::strymon
{
struct BoxPlan { cab::Cabinet box; cab::Body body; const char* mic; double position, distance, angle, damping; bool pair; const char* mic2; double position2, distance2; double trim; };
const std::array<BoxPlan, 9>& boxPlans();

// What one cabinet makes of a knock: left and right.
file::Response boxResponse (const BoxPlan&, double fs);

// Small, medium, large. `late` is the last part of it, which goes round again: that is how a room goes on after its response has ended.
struct RoomResponse { file::Response all, late; };
RoomResponse roomResponse (int size, double fs);
} // namespace mr::strymon
