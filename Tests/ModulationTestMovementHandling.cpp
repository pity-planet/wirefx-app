// The blocks from the studio tremolo to the still detune while somebody plays with them:
// every dial thrown from one end to the other and every switch both ways under a steady
// 200 Hz tone, at different moments of the sweep. What appears above 5 kHz then, and is not
// there otherwise, is a click.
#include "ModulationTestTools.h"

using namespace modulationtest;

namespace
{
constexpr double kRate = 48000.0;

// `prepare` brings out the part of a block that the default setting hides.
struct Case { const char* id; const char* prepare; };
const Case kCases[] {
    { "studio-tremolo", "" }, { "studio-tremolo", "mode=1 depth=100" }, { "follow-panner", "depth=100" }, { "pattern-slicer", "" }, { "warp-vibe", "" }, { "warp-vibe", "warp=0.7 intensity=100" },
    { "dynamic-flanger", "" }, { "dynamic-flanger", "source=1 recycle=80" }, { "endless-phaser", "" }, { "warble-filter", "" }, { "warble-filter", "depth=100" }, { "twin-sweep", "" }, { "tumble-filter", "" },
    { "carrier-ring", "" }, { "carrier-ring", "amfm=100 lfo=30 am=50" }, { "tracking-ring", "" }, { "ramp-ring", "hold=1" }, { "frequency-shift", "" }, { "tape-colour", "" }, { "tape-colour", "wow=100" },
    { "chewed-tape", "" }, { "chewed-tape", "flutter=100 dropouts=0" }, { "take-doubler", "" }, { "take-doubler", "voices=3 dry=-60" }, { "still-detune", "" }, { "still-detune", "mix=100 width=100" },
};
void apply (Unit& u, const char* prepare) { std::istringstream s (prepare); for (std::string w; s >> w;) u.set (w.substr (0, w.find ('=')), std::stod (w.substr (w.find ('=') + 1))); }

// Loudest sample above 5 kHz in the tenth of a second after the change, against the tone or
// the output, whichever is louder, when it is more than twice what the block does there before the change or long after it.
double click (const Case& c, const std::string& dial, double from, double to, int moment)
{
    Unit u (c.id);
    apply (u, c.prepare);
    u.set (dial, from).settle();
    const int before = 24000 + moment, all = before + 38400;
    const Signal in = sine (all, kRate, 200.0, 0.3);
    const Stereo a = u.run (Signal (in.begin(), in.begin() + before));
    u.set (dial, to);
    const Stereo b = u.run (Signal (in.begin() + before, in.end()));
    double worst = 0.0, usual = 0.0;
    for (const auto& [first, second] : { std::pair (&a.l, &b.l), std::pair (&a.r, &b.r) })
    {
        mr::dsp::Biquad f[2]; f[0].highpass (kRate, 5000.0, 0.54); f[1].highpass (kRate, 5000.0, 1.31);
        int i = 0;
        for (const Signal* s : { first, second })
            for (float x : *s)
            {
                const double h = std::abs (f[1].process (f[0].process (x))); ++i;
                if (i > before && i <= before + 4800) worst = std::max (worst, h);
                else if ((i > 6000 && i <= before) || i > before + 9600) usual = std::max (usual, h);
            }
    }
    return worst > 2.0 * usual ? db (worst / std::max ({ 0.3, peak (a.l), peak (a.r), peak (b.l), peak (b.r) })) : -200.0;
}
} // namespace

int main (int argc, char** argv)
{
    for (const Case& c : kCases)
    {
        if (argc > 1 && std::string (argv[1]) != c.id) continue;
        Unit any (c.id); apply (any, c.prepare);
        double worst = -400.0; std::string which; int tried = 0;
        for (const auto& p : any.info().params)
        {
            double rest = p.def;
            { std::istringstream s (c.prepare); for (std::string w; s >> w;) if (w.substr (0, w.find ('=')) == p.id) rest = std::stod (w.substr (w.find ('=') + 1)); }
            std::vector<double> others;
            if (p.unit == mr::Unit::choice || p.unit == mr::Unit::onOff) { for (float v = p.min; v <= p.max && others.size() < 5; v += 1.0f) if (v != rest) others.push_back (v); }
            else for (float v : { p.min, p.max }) if (v != rest) others.push_back (v);
            for (double v : others)
                for (bool back : { false, true })
                    for (int moment : { 0, 5461 })
                    {
                        const double k = click (c, p.id, back ? v : rest, back ? rest : v, moment);
                        ++tried;
                        if (argc > 1 && k > -60.0) std::printf ("      %s %g to %g: %.1f dB\n", p.id.c_str(), back ? v : rest, back ? rest : v, k);
                        if (k > worst) { worst = k; which = p.id + text (" from %g to %g", back ? v : rest, back ? rest : v); }
                    }
        }
        between (std::string (c.id) + (*c.prepare != 0 ? std::string (" (") + c.prepare + ")" : "") + text (": %.0f sudden changes, loudest click in dB, ", tried) + which, worst, -400.0, -45.0);
    }
    return finish();
}
