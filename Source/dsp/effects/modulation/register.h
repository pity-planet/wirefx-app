#pragma once
#include "../../core/Effect.h"

namespace mr
{
void registerModulation (Registry&);
namespace modulation { void addRotaryAndStudio (Registry&); } // blocks 19 to 36, called by registerModulation
namespace modulation { void addMovement (Registry&); } // blocks 37 to 53, called by registerModulation
}
