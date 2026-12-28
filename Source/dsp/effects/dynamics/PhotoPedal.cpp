#include "DynamicsDsp.h"
#include "PhotoPedal.h"

namespace mr::dynamics
{
namespace
{
class PhotoSustain final : public PedalBlock<PhotoModel>
{
public:
    enum Param { level, sustain, mode, attack, mix };
    explicit PhotoSustain (const EffectInfo& info) : PedalBlock (info, { 2, mix, -1, 1500.0, 8.0 }) {}

protected:
    void control (PhotoModel& m, int index, double x) noexcept override
    {
        switch (index)
        {
            case level:   m.setLevel (0.1 * x); break;
            case sustain: m.setSustain (circuit::taperFraction (circuit::Taper::audio, 0.1 * x)); break;
            case mode:    m.setTreble (x > 0.5); break;
            case attack:  m.setAttack (0.1 * x); break;
            default:      break;
        }
    }
};
} // namespace

void addPhotoSustain (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.photo-sustain";
    i.name = "Lantern";
    i.reference = "BOSS CS-1 Compression Sustainer";
    i.method = Method::circuit;
    i.note = "Op-amp stage with both gain legs, detector transistors, LED driver and level network solved from the factory service notes. Followers and phase splitter are ideal inside their clip levels. "
             "The photocell law is fitted to the level table in those notes, not taken from a data sheet. Attack and Mix are additions; a fixed +8 dB trim follows the circuit.";
    i.params = { knob ("level", "Level", 9.0f), knob ("sustain", "Sustain", 5.0f), choices ("mode", "Mode", { "Normal", "Treble" }, 0), knob ("attack", "Attack", 0.0f), mixParam() };
    addBlock<PhotoSustain> (r, i);
}
} // namespace mr::dynamics
