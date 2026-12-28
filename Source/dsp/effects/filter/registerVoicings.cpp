// Plain equalisers, vowels, tone shapes, changed instruments and modulation that leaves
// the lows alone: blocks 40 to 58 of research/specs/filter.json.
#include "register.h"

namespace mr
{
namespace filter::voicing
{
void addPlainTones (Registry&);
void addVowelVoices (Registry&);
void addToneShapes (Registry&);
void addPickupRecasts (Registry&);
void addAcousticBodies (Registry&);
void addLowAnchors (Registry&);
} // namespace filter::voicing

void registerFilterVoicings (Registry& r)
{
    filter::voicing::addPlainTones (r);
    filter::voicing::addVowelVoices (r);
    filter::voicing::addToneShapes (r);
    filter::voicing::addPickupRecasts (r);
    filter::voicing::addAcousticBodies (r);
    filter::voicing::addLowAnchors (r);
}
} // namespace mr
