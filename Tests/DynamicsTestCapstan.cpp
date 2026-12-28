// The compressor with a clean way beside it: every knob does what the maker's manual says, the low strings stay, and it is not one
// of the sustainers that were there before.
#include "DynamicsTestTools.h"

#include <algorithm>

using namespace dyntest;

namespace
{
const std::string kId = "dynamics.capstan";
double level (const Samples& x, double from, double to) { double s = 0.0; const size_t a = at (from), b = std::min (at (to), x.size()); for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return db (std::sqrt (2.0 * s / (double) (b - a))); }
// Gain in dB of a steady tone.
double gain (std::vector<std::pair<const char*, double>> knobs, double hz, double dbfs) { Rig r (kId); for (const auto& [n, v] : knobs) r.set (n, v); r.fx->reset(); return level (r.run (sine (hz, dbToGain (dbfs), 2.0)).l, 1.4, 2.0) - dbfs; }
double reduction (std::vector<std::pair<const char*, double>> knobs, double hz, double dbfs) { Rig r (kId); for (const auto& [n, v] : knobs) r.set (n, v); r.fx->reset(); r.run (sine (hz, dbToGain (dbfs), 2.0)); return r.fx->readout (0); }
// Seconds after a jump by 28 dB until the reduction has covered 63 % of its way; and back again.
std::pair<double, double> times (double attack)
{
    Rig r (kId); r.set ("attack", attack); r.set ("blend", 10.0); r.fx->reset(); const Samples x = steps (440.0, { { 0.01, 1.0 }, { 0.25, 1.5 }, { 0.01, 4.0 } }); std::vector<double> gr; for (size_t i = 0; i < x.size(); i += 48) { r.run (Samples (x.begin() + (long) i, x.begin() + (long) std::min (i + 48, x.size()))); gr.push_back (r.fx->readout (0)); }
    const double low = gr[990], most = gr[2490], rest = gr.back(); size_t up = 1000, down = 2500; while (up < 2500 && gr[up] < low + 0.63 * (most - low)) ++up; while (down < gr.size() && gr[down] > most - 0.63 * (most - rest)) ++down; return { (double) (up - 1000) / 1000.0, (double) (down - 2500) / 1000.0 };
}
} // namespace

int main()
{
    section ("The loop");
    within ("a soft note is brought up, dB at -50 dBFS", gain ({ { "blend", 10.0 } }, 220.0, -50.0), 6.0, 30.0);
    const double rise = (gain ({ { "blend", 10.0 } }, 220.0, -12.0) - 12.0) - (gain ({ { "blend", 10.0 } }, 220.0, -30.0) - 30.0); within ("18 dB more at the input come out as, dB", rise, 0.3, 4.0);
    within ("it says how hard it presses, dB at -12 dBFS", reduction ({}, 220.0, -12.0), 10.0, 40.0); within ("and nothing for a whisper", reduction ({}, 220.0, -70.0), 0.0, 0.2);
    {
        // What it says is what it does: without the clean way, against a note so soft that nothing presses.
        const double open = gain ({ { "blend", 10.0 }, { "tone", 0.0 } }, 220.0, -70.0), held = gain ({ { "blend", 10.0 }, { "tone", 0.0 } }, 220.0, -24.0); close ("the reading is the loss of gain, dB", reduction ({ { "blend", 10.0 }, { "tone", 0.0 } }, 220.0, -24.0), open - held, 1.0);
    }

    section ("Knobs, from end to end");
    within ("Sustain, dB more of a note at -60 dBFS", gain ({ { "sustain", 10.0 } }, 220.0, -60.0) - gain ({ { "sustain", 0.0 } }, 220.0, -60.0), 20.0, 45.0);
    within ("Tone at 0 leaves the treble alone, dB at 5 kHz against 500 Hz", gain ({ { "tone", 0.0 } }, 5000.0, -60.0) - gain ({ { "tone", 0.0 } }, 500.0, -60.0), -0.3, 0.3);
    within ("Tone at 10 adds, dB at 8 kHz", gain ({ { "tone", 10.0 } }, 8000.0, -60.0) - gain ({ { "tone", 0.0 } }, 8000.0, -60.0), 9.0, 14.0); within ("  and nothing below, dB at 200 Hz", gain ({ { "tone", 10.0 } }, 200.0, -60.0) - gain ({ { "tone", 0.0 } }, 200.0, -60.0), -0.3, 0.6);
    const auto fast = times (0.0), slow = times (10.0); within ("Attack at 0: it clamps within, s", fast.first, 0.0005, 0.015); within ("Attack at 10, s", slow.first, 0.04, 0.4); within ("the fast end pops back, s", fast.second, 0.05, 0.3); within ("and the slow one takes longer, times", slow.second / fast.second, 1.5, 12.0);
    within ("Blend at 0 is the guitar with the Volume alone, dB between loud and soft", gain ({ { "blend", 0.0 }, { "tone", 0.0 } }, 220.0, -14.0) - gain ({ { "blend", 0.0 }, { "tone", 0.0 } }, 220.0, -50.0), -0.1, 0.1);
    within ("Volume, dB from 1 to 10", gain ({ { "volume", 10.0 } }, 220.0, -30.0) - gain ({ { "volume", 1.0 } }, 220.0, -30.0), 20.0, 60.0);

    section ("Strings");
    within ("low B of a bass against its octaves, soft, dB", gain ({ { "tone", 0.0 } }, 31.0, -60.0) - gain ({ { "tone", 0.0 } }, 250.0, -60.0), 0.0, 2.5);
    within ("  and pressed as hard as they are, dB", gain ({ { "tone", 0.0 } }, 31.0, -18.0) - gain ({ { "tone", 0.0 } }, 250.0, -18.0), -1.0, 1.0);
    {
        // The pick: squeezed alone it is held near the note; with half of the clean way beside it more of it stands out.
        const auto pick = [] (double blend) { Rig r (kId); r.set ("blend", blend); r.set ("attack", 0.0); r.set ("sustain", 3.0); r.fx->reset(); const auto y = r.run (steps (330.0, { { 0.0, 0.5 }, { 0.25, 0.02 }, { 0.06, 1.0 } })).l; return level (y, 0.508, 0.58) - level (y, 1.4, 1.7); };
        const double alone = pick (10.0); within ("the pick over the note behind it, squeezed alone (below it: it pops in), dB", alone, -8.0, 6.0); within ("  with the clean way beside it more, dB", pick (3.0) - alone, 1.0, 20.0);
    }

    section ("Rough treatment");
    {
        Rig r (kId); for (const char* n : { "sustain", "tone", "volume" }) r.set (n, 10.0); r.fx->reset(); Samples x = silence (3.0); for (size_t i = 0; i < at (0.5); ++i) x[i] = (i / 37) % 2 ? 10.0f : -10.0f; const auto y = r.run (x).l; double top = 0.0; for (float v : y) top = std::isfinite (v) ? std::max (top, (double) std::abs (v)) : 1.0e9;
        within ("a square 20 dB over full scale into everything at 10: the loudest, of full scale", top, 0.1, 1.2); double left = 0.0; for (size_t i = at (2.5); i < y.size(); ++i) left = std::max (left, (double) std::abs (y[i])); within ("  and two seconds later, dBFS", db (left), -400.0, -80.0);
    }

    section ("Not one of the others");
    for (const char* other : { "dynamics.ota-squash", "dynamics.trimmed-squash", "dynamics.buffered-sustain", "dynamics.ota-blend" })
    {
        double apart = 0.0; int n = 0; const auto curve = [] (const std::string& id) { std::vector<double> v; for (double hz : { 41.0, 220.0, 1500.0, 6000.0 }) for (double l : { -48.0, -36.0, -24.0, -12.0 }) { Rig r (id); r.fx->reset(); v.push_back (level (r.run (sine (hz, dbToGain (l), 1.2)).l, 0.8, 1.2) - l); } double m = 0.0; for (double x : v) m += x / (double) v.size(); for (auto& x : v) x -= m; return v; };
        const auto a = curve (kId), b = curve (other); for (size_t i = 0; i < a.size(); ++i) { apart += std::abs (a[i] - b[i]); ++n; } within (std::string ("from ") + other + ", dB in the mean of four pitches and strengths", apart / n, 1.0, 30.0);
    }
    return finish();
}
