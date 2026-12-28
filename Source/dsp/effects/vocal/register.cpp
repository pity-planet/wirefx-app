#include "register.h"

#include "ChannelBlocks.h"
#include "VoiceBlocks.h"

namespace mr
{
void registerVocal (Registry& r)
{
    addVocalChannel (r);
    addVocalVoices (r);
}
} // namespace mr
