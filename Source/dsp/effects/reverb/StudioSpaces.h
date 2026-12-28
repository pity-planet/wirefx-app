#pragma once
// The studio spaces: one file and one network of its own for each block.

namespace mr { class Registry; }

namespace mr::reverb
{
void addStudioEra (Registry&);        // StudioEra.cpp
void addStudioMassive (Registry&);    // StudioMassive.cpp
void addStudioShimmer (Registry&);    // StudioShimmer.cpp
void addSheetMetal (Registry&);      // StudioPlate.cpp
void addStudioRoom (Registry&);       // StudioRoom.cpp, StudioTank
void addStudioFuture (Registry&);     // StudioFuture.cpp
void addStudioSpaces (Registry&);     // StudioSpaces.cpp, all that are finished
} // namespace mr::reverb
