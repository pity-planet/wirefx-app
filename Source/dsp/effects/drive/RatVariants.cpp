// Three relatives of Flint Distortion, each with an engine of its own: ChertDistortion.h with
// LEDs, LoessDistortion.h with germanium, GabbroDistortion.h with two switches. What they have in common is only
// the order of the parts and their values, as far as those are published; how each is solved follows from what clips in it.
#include "ChertDistortion.h"
#include "GabbroDistortion.h"
#include "LoessDistortion.h"

namespace mr::drive
{
namespace
{
ParamSpec knob (const char* id, const char* name, float def) { return { id, name, mr::Unit::none, 0.0f, 10.0f, def }; }
ParamSpec pick (const char* id, const char* name, float def, std::vector<std::string> choices) { return { id, name, mr::Unit::choice, 0.0f, (float) choices.size() - 1.0f, def, 1.0f, std::move (choices) }; }
const ParamSpec blend { "blend", "Blend", mr::Unit::percent, 0.0f, 100.0f, 100.0f };

template <class Engine>
void add (Registry& r, const char* id, const char* name, const char* reference, const char* note, std::vector<ParamSpec> params)
{
    EffectInfo i;
    i.id = id; i.name = name; i.category = "Drive"; i.reference = reference; i.note = note; i.method = Method::circuit; i.params = std::move (params);
    r.add ({ i, [i] { return std::make_unique<chip::ChipDrive<Engine>> (i); } });
}
} // namespace

void addRatVariants (Registry& r)
{
    add<chip::ChertEngine> (r, "drive.chert", "Chert Distortion", "Pro Co Turbo RAT",
         "A red LED each way instead of silicon diodes, solved from the values published for this family by an engine of its own. Below 1.1 V behind the op-amp the LEDs do nothing: "
         "clean and open at low gain, then a sudden stop, and louder than its relatives. The op-amp is the LM308 of the early years; it falls faster than it rises, as its data sheet shows, "
         "so loud high notes lean a little to one side. The forward voltage of the LEDs is a typical one. "
         "Filter gets darker clockwise, as on the original. Blend is ours: it mixes in the dry input after the circuit.",
         { knob ("distortion", "Distortion", 5.0f), knob ("filter", "Filter", 4.0f), knob ("level", "Level", 6.4f), blend });

    add<chip::LoessEngine> (r, "drive.loess", "Loess Distortion", "Pro Co You Dirty RAT",
         "A germanium diode each way instead of silicon, solved from the values published for this family by an engine of its own. Germanium has no threshold: it squeezes the note early and gently, "
         "so this one is quieter and denser, and goes over into distortion gradually. The op-amp is the later OP07, a little darker at high gain and with less reach. "
         "Germanium differs from one diode to the next and with temperature; one with 0.35 V at 5 mA stands here, which is our choice. "
         "With a hot input the original is quieter than bypass even at full Level: 6 dB are added after the circuit. "
         "Filter gets darker clockwise, as on the original. Blend is ours: it mixes in the dry input after the circuit.",
         { knob ("distortion", "Distortion", 5.0f), knob ("filter", "Filter", 4.0f), knob ("level", "Level", 9.6f), blend });

    add<chip::GabbroEngine> (r, "drive.gabbro", "Gabbro Distortion", "Pro Co FAT RAT",
         "The version with two switches, solved from the values of a published trace by an engine of its own. Clipping changes from two silicon diodes to a MOSFET against a Schottky diode: "
         "a firm stop one way, an early and yielding one the other, though the capacitors around them take most of the unevenness out again. Fat lets the bass into the gain stage four times lower and takes treble off behind the filter. "
         "Op-Amp: the OP07 it comes with, or the older and faster LM308 in its place. "
         "The trace is not the maker's, and early units had a germanium diode in the Schottky's place. "
         "With a hot input the original is quieter than bypass even at full Level: 4 dB are added after the circuit. "
         "Filter gets darker clockwise, as on the original. Blend is ours: it mixes in the dry input after the circuit.",
         { knob ("distortion", "Distortion", 5.0f), knob ("filter", "Filter", 4.0f), knob ("level", "Level", 9.6f), pick ("clipping", "Clipping", 1.0f, { "Silicon", "MOSFET" }),
           { "fat", "Fat", mr::Unit::onOff, 0.0f, 1.0f, 1.0f }, blend, pick ("opamp", "Op-Amp", 0.0f, { "OP07", "LM308" }) });
}
} // namespace mr::drive
