#pragma once
// Echoes: bucket brigades, tape, drums, digital lines and everything built on them.

namespace mr
{
class Registry;
void registerDelay (Registry&);
void registerDelaySecond (Registry&); // rack83 to room, called by registerDelay
void registerDelayThird (Registry&);  // runaway to catch, called by registerDelay
} // namespace mr
