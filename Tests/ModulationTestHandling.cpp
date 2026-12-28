// Blocks 19 to 36 while somebody plays with them: every dial thrown from one end to the
// other and every switch thrown both ways under a steady 200 Hz tone. What appears above
// 5 kHz then, and was not there before and is not there later, is a click. It is measured against the tone as it comes
// out: a vibrato with a body has a resonance close to these 200 Hz and plays them 7 dB louder.
#include "ModulationTestTools.h"

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;
const char* const kBlocks[] { "trem-pan", "crossover-tremolo", "step-tremolo", "rotary-tall", "rotary-short", "rotary-drum", "rotary-three", "rotary-free", "studio-chorus", "sweet-chorus",
                              "split-chorus", "voices-chorus", "still-water-chorus", "mirror-chorus", "three-line-chorus", "studio-flanger", "studio-phaser", "studio-vibrato" };

// Loudest sample above 5 kHz in the tenth of a second after the change, against the tone that goes in or, where that is
// louder, the one that comes out in the end.
// Overdrive and noise have a treble of their own: then it counts from 6 dB above that.
double click (const char* name, const std::string& dial, double from, double to)
{
    Unit u (name);
    u.set (dial, from).settle();
    const Signal in = sine (43200, kRate, 200.0, 0.3);
    const Stereo a = u.run (Signal (in.begin(), in.begin() + 24000));
    u.set (dial, to);
    const Stereo b = u.run (Signal (in.begin() + 24000, in.end()));
    double worst = 0.0, usual = 0.0, heard = 0.3; for (const auto* side : { &b.l, &b.r }) for (size_t i = side->size() - 4800; i < side->size(); ++i) heard = std::max (heard, (double) std::abs ((*side)[i]));
    for (int side : { 0, 1 })
    {
        mr::dsp::Biquad f[2]; f[0].highpass (kRate, 5000.0, 0.54); f[1].highpass (kRate, 5000.0, 1.31);
        const auto high = [&f] (float x) { return std::abs (f[1].process (f[0].process (x))); };
        int i = 0;
        for (float x : side == 0 ? a.l : a.r) if (const double h = high (x); ++i > 12000) usual = std::max (usual, h);
        for (float x : side == 0 ? b.l : b.r) { const double h = high (x); if (++i <= 28800) worst = std::max (worst, h); else if (i > 33600) usual = std::max (usual, h); }
    }
    return worst > 2.0 * usual ? db (worst / heard) : -200.0;
}
} // namespace

int main()
{
    for (const char* name : kBlocks)
    {
        Unit any (name);
        double worst = -400.0; std::string which; int tried = 0;
        for (const auto& p : any.info().params)
        {
            std::vector<double> others;
            if (p.unit == mr::Unit::choice || p.unit == mr::Unit::onOff) { for (float v = p.min; v <= p.max && others.size() < 6; v += 1.0f) if (v != p.def) others.push_back (v); }
            else for (float v : { p.min, p.max }) if (v != p.def) others.push_back (v);
            for (double v : others)
                for (bool back : { false, true })
                {
                    const double c = click (name, p.id, back ? v : p.def, back ? p.def : v);
                    ++tried;
                    if (c > worst) { worst = c; which = p.id + text (" from %g to %g", back ? v : p.def, back ? p.def : v); }
                }
        }
        between (std::string (name) + text (": %.0f sudden changes, loudest click in dB, ", tried) + which, worst, -400.0, -45.0);
    }
    return finish();
}
