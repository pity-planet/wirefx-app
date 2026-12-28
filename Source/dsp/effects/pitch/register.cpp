#include "register.h"

#include "PitchBlock.h"

namespace mr
{
namespace pitch
{
void addChordShifters (Registry&);
void addNoteBends (Registry&);
void addDividers (Registry&);
void addNoteVoices (Registry&);
void addOctaveBlocks (Registry&);
void addSynthLeads (Registry&);
void addSynthFilters (Registry&);
void addSynthPads (Registry&);
void addSynthBig (Registry&);
void addGenerators (Registry&);
void addStrings (Registry&);
void addBoutique (Registry&);
void addBassSynths (Registry&);         // BassSynths.cpp
void addCollected (Registry&);          // Collected.cpp
void addUmberOctave (Registry&);       // UmberOctave.cpp
void addDropPedal (Registry&);          // DropPedal.cpp
void addRicochetPedal (Registry&);      // RicochetPedal.cpp
} // namespace pitch

void registerPitch (Registry& r)
{
    pitch::addChordShifters (r);
    pitch::addNoteBends (r);
    pitch::addDividers (r);
    pitch::addNoteVoices (r);
    pitch::addOctaveBlocks (r);
    pitch::addSynthLeads (r);
    pitch::addSynthFilters (r);
    pitch::addSynthPads (r);
    pitch::addSynthBig (r);
    pitch::addGenerators (r);
    pitch::addStrings (r);
    pitch::addBoutique (r);
    pitch::addBassSynths (r);
    pitch::addCollected (r);
    pitch::addUmberOctave (r);
    pitch::addDropPedal (r);
    pitch::addRicochetPedal (r);
}
} // namespace mr
