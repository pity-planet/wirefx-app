#pragma once
// Instruments: blocks that make a sound of their own from keys. Every one has an engine of its own, written for this
// project; none of them contains code, samples or factory sounds of the originals or of other programs.

namespace mr
{
class Registry;
void registerSynth (Registry&);
} // namespace mr
