#include "VoiceBlocks.h"

namespace mr
{
void addVocalVoices (Registry& r)
{
    vocal::addTune (r);
    vocal::addHarmony (r);
    vocal::addDoubler (r);
    vocal::addRegisterShift (r);
    vocal::addVocoder (r);
    vocal::addChoir (r);
    vocal::addWhisperAndRobot (r);
}
} // namespace mr
