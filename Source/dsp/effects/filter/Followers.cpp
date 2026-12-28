// The envelope filters, treadles and small equalisers with an engine of their own, one function each.
#include "../../core/Effect.h"

namespace mr::filter
{
void addDuckCall (Registry&);
void addCurrentSweep (Registry&);
void addCoilTouch (Registry&);
void addChoppedFilter (Registry&);
void addRubberTongue (Registry&);
void addSixCourse (Registry&);
void addShutterWahs (Registry&);
void addPocketEqs (Registry&);

void addFollowers (Registry& r)
{
    addDuckCall (r);
    addCurrentSweep (r);
    addCoilTouch (r);
    addChoppedFilter (r);
    addRubberTongue (r);
    addSixCourse (r);
    addShutterWahs (r);
    addPocketEqs (r);
}
} // namespace mr::filter
