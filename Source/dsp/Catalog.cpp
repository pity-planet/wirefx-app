#include "Catalog.h"
#include "Defaults.h"

#include "CatalogFamilies.inc" // written by CMake, see "list of effect families" in CMakeLists.txt

namespace mr
{
const std::vector<Family>& effectFamilies() { return kFamilies; }

void registerAll (Registry& registry)
{
    for (const auto& family : kFamilies) family.add (registry);
    setDefaults (registry);
}
} // namespace mr
