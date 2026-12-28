// The second model of the RAT as a block of its own: see PumiceDistortion.h.
#include "PumiceDistortion.h"

namespace mr::drive
{
void addPumiceDistortion (Registry& r)
{
    const auto knob = [] (const char* id, const char* name, float def) { return ParamSpec { id, name, mr::Unit::none, 0.0f, 10.0f, def }; };
    EffectInfo i;
    i.id = "drive.pumice"; i.name = "Pumice Distortion"; i.category = "Drive"; i.reference = "Pro Co RAT 2"; i.method = Method::circuit;
    i.note = "The same values as in the first model and the later op-amp, solved by an engine of its own. The OP07 stands where the LM308 was, without its 30 pF: it compensates itself. "
             "With its 0.6 MHz the treble goes earlier, up to 4.5 dB above 3 kHz for soft notes at high gain; once the diodes clip the two are close. The maker changed chips in the mid 1990s and not all at once, so older units of this model can have the older chip: that is Flint Distortion. "
             "Filter gets darker clockwise, as on the original. Blend is ours: it mixes in the dry input after the circuit.";
    i.params = { knob ("distortion", "Distortion", 2.0f), knob ("filter", "Filter", 4.0f), knob ("level", "Level", 9.6f), { "blend", "Blend", mr::Unit::percent, 0.0f, 100.0f, 100.0f } };
    r.add ({ i, [i] { return std::make_unique<chip::ChipDrive<chip::PumiceEngine>> (i); } });
}
} // namespace mr::drive
