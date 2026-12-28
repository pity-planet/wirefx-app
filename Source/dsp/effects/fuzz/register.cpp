#include "register.h"

#include "../../core/Effect.h"

namespace mr
{
namespace fuzz
{
void addClay (Registry&);
void addShale (Registry&);
void addAnvil (Registry&);
void addReed (Registry&);
void addLoam (Registry&);
void addHeather (Registry&);
void addMarl (Registry&);
void addPeat (Registry&);
void addTuff (Registry&);
void addGeyser (Registry&);
void addKestrel (Registry&);
void addQuarry (Registry&);
void addContrail (Registry&);
void addWisp (Registry&);
void addTrench (Registry&);
void addWorkbench (Registry&);
void addFork (Registry&);
void addKelp (Registry&);
void addSiren (Registry&);
void addTinder (Registry&);
void addFjord (Registry&);
void addBoutiqueFuzzes (Registry&);
void addIconFuzzes (Registry&);
void addCellarSteps (Registry&);
void addTurf (Registry&);
void addPenumbra (Registry&);
} // namespace fuzz

void registerFuzz (Registry& r)
{
    fuzz::addClay (r);
    fuzz::addShale (r);
    fuzz::addAnvil (r);
    fuzz::addReed (r);
    fuzz::addLoam (r);
    fuzz::addHeather (r);
    fuzz::addMarl (r);
    fuzz::addPeat (r);
    fuzz::addTuff (r);
    fuzz::addGeyser (r);
    fuzz::addKestrel (r);
    fuzz::addQuarry (r);
    fuzz::addContrail (r);
    fuzz::addWisp (r);
    fuzz::addTrench (r);
    fuzz::addWorkbench (r);
    fuzz::addFork (r);
    fuzz::addKelp (r);
    fuzz::addSiren (r);
    fuzz::addTinder (r);
    fuzz::addFjord (r);
    fuzz::addBoutiqueFuzzes (r);
    fuzz::addIconFuzzes (r);
    fuzz::addCellarSteps (r);
    fuzz::addTurf (r);
    fuzz::addPenumbra (r);
}
} // namespace mr
