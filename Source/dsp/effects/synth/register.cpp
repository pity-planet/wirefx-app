#include "register.h"
#include "../../core/Effect.h"

namespace mr::synth
{
void addAcidLine (Registry&);
void addAttackAndAir (Registry&);
void addBreathAndBore (Registry&);
void addCloudKeys (Registry&);
void addDcoSix (Registry&);
void addEightDrones (Registry&);
void addFiveVoice (Registry&);
void addFmSix (Registry&);
void addPartialBank (Registry&);
void addPatchPanel (Registry&);
void addSampleKeys (Registry&);
void addThreeOsc (Registry&);
void addVectorPath (Registry&);
void addWaveScan (Registry&);
void addWestCoast (Registry&);
}

namespace mr
{
void registerSynth (Registry& r)
{
    synth::addAcidLine (r);
    synth::addAttackAndAir (r);
    synth::addBreathAndBore (r);
    synth::addCloudKeys (r);
    synth::addDcoSix (r);
    synth::addEightDrones (r);
    synth::addFiveVoice (r);
    synth::addFmSix (r);
    synth::addPartialBank (r);
    synth::addPatchPanel (r);
    synth::addSampleKeys (r);
    synth::addThreeOsc (r);
    synth::addVectorPath (r);
    synth::addWaveScan (r);
    synth::addWestCoast (r);
}
} // namespace mr
