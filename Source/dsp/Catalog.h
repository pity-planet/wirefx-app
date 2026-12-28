#pragma once
// Every effect of the rig in one registry.
//
// To add a family, create Source/dsp/effects/<family>/register.h with
//     namespace mr { void register<Family> (Registry&); }
// CMake finds the header and adds the call; nothing has to be edited here. The
// blocks that play files, Source/dsp/blocks, count as the family "file".
// Registry::add() returns false for an id that is taken: do not ignore it.

#include "core/Effect.h"

#include <vector>

namespace mr
{
struct Family
{
    const char* name;            // the folder's name, and the first part of its effects' ids
    void (*add) (Registry&);
};

// In alphabetical order.
const std::vector<Family>& effectFamilies();

void registerAll (Registry&);
} // namespace mr
