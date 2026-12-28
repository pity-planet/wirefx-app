// An overdrive that treats every register by itself: four bands, uneven and medium soft.
#include "Registers.h"

namespace mr::drive
{
namespace
{
class RegisterDrive final : public RegisterVoice
{
public:
    RegisterDrive() : RegisterVoice ({ 4, 45.0, false, 0, true },
        { { 200.0, 700.0, 2200.0 }, { 14.0, 22.0, 28.0, 24.0 }, 40.0, { 0.22, 0.14, 0.08, 0.05 }, { 8.0, 8.0, 0.0, 0.0 }, -1.0,
          [] (double x) { return shapes::lopsided (x, 1.0, 0.65, [] (double v) { return shapes::rounded (v, 2.5); }); }, 14.0, true }) {}
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.register"; i.name = "Register Drive"; i.category = "Drive"; i.reference = "BOSS X-OVERDRIVE / X-OD (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's; how the original looks at the register is not public. Measurements of its hardware sister show 40 dB between the ends of Drive and an uneven curve with many even harmonics, and both are followed. "
                 "Four bands with a drive of their own are our way to chords that stay clear: the low bands give up to 8 dB of drive back when more than one band is loud.";
        i.params = commonParams ("drive", "Drive", 50);
        return i;
    }
};
} // namespace

void addRegisterDrive (Registry& r) { r.add ({ RegisterDrive::describe(), [] { return std::make_unique<RegisterDrive>(); } }); }
} // namespace mr::drive
