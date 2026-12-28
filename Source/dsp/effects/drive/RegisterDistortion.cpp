// A distortion that treats every register by itself: four bands, even and hard.
#include "Registers.h"

namespace mr::drive
{
namespace
{
class RegisterDistortion final : public RegisterVoice
{
public:
    RegisterDistortion() : RegisterVoice ({ 4, 60.0, false, 0, true },
        { { 200.0, 700.0, 2200.0 }, { 20.0, 30.0, 36.0, 32.0 }, 40.0, { 0.080, 0.080, 0.065, 0.045 }, { 10.0, 6.0, 0.0, 0.0 }, -1.0,
          [] (double x) { return shapes::hard (x, 0.2); }, 1.25, false }) {}
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.register-dist"; i.name = "Register Distortion"; i.category = "Drive"; i.reference = "BOSS X-DISTORTION / X-DIST (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's; how the original looks at the register is not public. Four bands with a drive of their own are our way to what is known about it: "
                 "40 dB between the ends of Drive, odd harmonics only, and chords that stay clear because the low bands give up to 10 dB of drive back when more than one band is loud.";
        i.params = commonParams ("drive", "Drive", 50);
        return i;
    }
};
} // namespace

void addRegisterDistortion (Registry& r) { r.add ({ RegisterDistortion::describe(), [] { return std::make_unique<RegisterDistortion>(); } }); }
} // namespace mr::drive
