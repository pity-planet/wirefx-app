// The fuzzes after special pedals of small makers, one file each.
#include "../../core/Effect.h"

namespace mr::fuzz
{
void addScree (Registry&);
void addArc (Registry&);
void addCicada (Registry&);
void addSawmill (Registry&);

void addBoutiqueFuzzes (Registry& r)
{
    addScree (r);
    addArc (r);
    addCicada (r);
    addSawmill (r);
}
} // namespace mr::fuzz
