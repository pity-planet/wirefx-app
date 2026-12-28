#pragma once
// Boosts, overdrives, distortions and bass drives.

namespace mr
{
class Registry;
void registerDrive (Registry&);
namespace drive { void addSecondThird (Registry&); }
namespace drive { void addLastThird (Registry&); }
} // namespace mr
