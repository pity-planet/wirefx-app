#include "ChannelBlocks.h"

#include "../../core/Effect.h"

namespace mr
{
namespace vocal
{
void addMicStage (Registry&);
void addPopGuard (Registry&);
void addBreathKeeper (Registry&);
void addSibilanceTamer (Registry&);
void addSteadyVoice (Registry&);
void addVoiceShaper (Registry&);
void addSheen (Registry&);
void addHowlGuard (Registry&);
void addSmallSpeaker (Registry&);
void addVoiceStrip (Registry&);
} // namespace vocal

// In the order in which they usually follow each other.
void addVocalChannel (Registry& r)
{
    vocal::addVoiceStrip (r);
    vocal::addMicStage (r);
    vocal::addHowlGuard (r);
    vocal::addPopGuard (r);
    vocal::addBreathKeeper (r);
    vocal::addSibilanceTamer (r);
    vocal::addSteadyVoice (r);
    vocal::addVoiceShaper (r);
    vocal::addSheen (r);
    vocal::addSmallSpeaker (r);
}
} // namespace mr
