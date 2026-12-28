// The fuzzes that players ask for by name, one to a file.
#include "../../core/Effect.h"

namespace mr::fuzz
{
void addTempest (Registry&);
void addHornet (Registry&);
void addRasp (Registry&);
void addFlock (Registry&);
void addSimmer (Registry&);
void addTundra (Registry&);
void addThresher (Registry&);
void addBramble (Registry&);
void addMoor (Registry&);
void addBrine (Registry&);
void addRind (Registry&);
void addRocker (Registry&);
void addMerlin (Registry&);
void addOchre (Registry&);
void addForge (Registry&);
void addBellows (Registry&);
void addTongs (Registry&);
void addTether (Registry&);
void addEbb (Registry&);
void addTriptych (Registry&);

void addIconFuzzes (Registry& r)
{
    addTempest (r);
    addHornet (r);
    addRasp (r);
    addFlock (r);
    addSimmer (r);
    addTundra (r);
    addThresher (r);
    addBramble (r);
    addMoor (r);
    addBrine (r);
    addRind (r);
    addRocker (r);
    addMerlin (r);
    addOchre (r);
    addForge (r);
    addBellows (r);
    addTongs (r);
    addTether (r);
    addEbb (r);
    addTriptych (r);
}
} // namespace mr::fuzz
