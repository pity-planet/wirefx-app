// The reverse reverbs and the looper inside a rig, played through the engine: a harmonic that takes over behind a swell, the
// scene that is only backward while the pedal is down, and loop and hands that are kept apart and never heard twice.
//   ReverseRigTest          prints failures only         ReverseRigTest --all     every number
#define main kitEffectsMain
#include "KitEffectsTest.cpp"
#undef main
#include "../Source/engine/Engine.h"
#include "../Source/engine/Looper.h"
#include "../Source/plugin/ReverseStarts.cpp"

#include <functional>

namespace
{
using mr::Binding;
constexpr int kBlock = 128;
struct Heard { Stereo out, rig, loops; };
struct Stage
{
    Stage() : engine (all()) { mr::GlobalSettings g; g.limiter = false; engine.setGlobals (g); engine.prepare (48000.0, kBlock); state.rows[0].source = mr::RowSource::guitarStereo; state.rows[0].sink = mr::RowSink::main; state.bpm = 120.0; }
    mr::BlockId add (const char* id, std::vector<std::pair<const char*, double>> set = {}, bool on = true)
    {
        const auto* def = all().find (id); if (def == nullptr) { std::printf ("missing: %s\n", id); std::exit (1); }
        mr::BlockState b; b.id = (mr::BlockId) state.blocks.size() + 1; b.effectId = id; b.cell = { 0, (int) state.blocks.size() }; b.enabled = on; b.trails = mr::trailsByDefault (id); for (const auto& p : def->info.params) b.values.push_back (p.def);
        for (const auto& [name, v] : set) { bool found = false; for (size_t i = 0; i < b.values.size(); ++i) if (def->info.params[i].id == name) { b.values[i] = (float) v; found = true; } if (! found) { std::printf ("%s has no %s\n", id, name); std::exit (1); } }
        state.blocks.push_back (b); return b.id;
    }
    void start() { engine.load (state); engine.collectGarbage(); Signal quiet ((size_t) at (0.3), 0.0f); play (quiet); }
    Heard play (const Signal& x, const std::function<void (double)>& each = {})
    {
        const size_t n = x.size() / kBlock * kBlock; Heard h; for (auto* s : { &h.out, &h.rig, &h.loops }) { s->l.assign (n, 0.0f); s->r.assign (n, 0.0f); }
        for (size_t i = 0; i < n; i += kBlock)
        {
            if (each) each ((double) i / 48000.0); const float* in[] { x.data() + i, x.data() + i }; float* out[] { h.out.l.data() + i, h.out.r.data() + i }; float* rig[] { h.rig.l.data() + i, h.rig.r.data() + i }; float* loops[] { h.loops.l.data() + i, h.loops.r.data() + i };
            mr::AudioIO io; io.inputs = in; io.numInputs = 2; io.outputs = out; io.numOutputs = 2; io.rig = rig; io.loops = loops; io.numSamples = kBlock; engine.process (io); if (i % (kBlock * 40) == 0) engine.collectGarbage();
        }
        return h;
    }
    mr::Engine engine; mr::RigState state;
};
// Steps of 10 ms: the largest one from one to the next, dB, where there is anything to hear.
double jump (const Signal& y, double from, double to) { double worst = 0.0; for (double t = from; t < to; t += 0.01) { const double a = rms (y, t - 0.02, t), b = rms (y, t, t + 0.02); if (std::max (a, b) > 0.003) worst = std::max (worst, std::abs (db (b / a))); } return worst; }
double treble (const Signal& y, double from, double to) { mr::dsp::Biquad f, g; f.highpass (48000.0, 9000.0, 0.7); g.highpass (48000.0, 9000.0, 0.7); double t = 0.0; for (size_t i = 0; i < y.size(); ++i) { const double v = std::abs (g.process (f.process (y[i]))); if (i >= (size_t) at (from) && i < (size_t) at (to)) t = std::max (t, v); } return db (t); }

// The fourth partial of the note grows as long as the swell does and stays when it has stopped.
void harmonicReturn()
{
    const std::vector<std::pair<const char*, double>> swell { { "time", 700 }, { "mix", 45 }, { "lowcut", 120 } }, partialSet { { "type", 4 }, { "attack", 5500 }, { "release", 900 }, { "gain", -12 } };
    for (double hz : { 110.0, 196.0 })
    {
        Signal x ((size_t) at (4.0), 0.0f); pluck (x, 48000.0, hz, 0.35, 0.1, 3.8, 6.0); const auto level = [&] (bool with) { Stage s; s.add ("reverb.back-bloom", swell); if (with) s.add ("dynamics.feedback-harmonics", partialSet); s.start(); const Signal y = middle (s.play (x).out); return std::array { partial (y, 4.0 * hz, 0.2, 0.5), partial (y, 4.0 * hz, 1.2, 1.5), partial (y, 4.0 * hz, 2.5, 3.0) }; };
        const auto bare = level (false), with = level (true); const std::string n = "Harmonic behind a swell, " + std::to_string ((int) hz) + " Hz: ";
        between (n + "in the first moments it adds little, dB", db (with[0] / bare[0]), -1.5, 4.0); between (n + "after the swell has stopped it is there, dB over the note alone", db (with[2] / bare[2]), 10.0, 60.0); between (n + "it grew after the swell began, dB", db (with[2] / with[0]), 3.0, 60.0);
    }
    // Nothing in, nothing out: neither from the start nor after a note has gone.
    { Stage s; s.add ("reverb.back-bloom", swell); s.add ("dynamics.feedback-harmonics", partialSet); s.start(); between ("Harmonic behind a swell: silence in, dBFS", db (peak (s.play (Signal ((size_t) at (6.0), 0.0f)).out.l)), -300.0, -110.0); Signal x ((size_t) at (9.0), 0.0f); pluck (x, 48000.0, 110.0, 0.35, 0.1, 1.0); between ("Harmonic behind a swell: 5 s after the note, dBFS", db (peak (s.play (x).out.l, 6.5, 8.9)), -300.0, -90.0); }
    // The switch under a ringing note, on and off, and that of the swell.
    for (int which = 0; which < 2; ++which)
    {
        Signal x ((size_t) at (5.0), 0.0f); pluck (x, 48000.0, 110.0, 0.35, 0.1, 4.8, 8.0); Stage s; const auto a = s.add ("reverb.back-bloom", swell), b = s.add ("dynamics.feedback-harmonics", partialSet); s.start(); const Signal y = middle (s.play (x, [&] (double t) { s.engine.setEnabled (which == 0 ? b : a, t < 2.0 || t >= 3.0); }).out); const char* n = which == 0 ? "the harmonic" : "the swell";
        between (std::string ("Harmonic behind a swell: ") + n + " off and on, largest step in 10 ms, dB", std::max (jump (y, 1.95, 2.2), jump (y, 2.95, 3.2)), 0.0, 3.0); between (std::string ("Harmonic behind a swell: ") + n + " off and on, treble, dBFS above 9 kHz", std::max (treble (y, 1.99, 2.1), treble (y, 2.99, 3.1)), -300.0, -50.0);
    }
}

// One effect, one pedal: dry sound off, a half note long, the lows stay, and only while the foot is down.
void whileDown()
{
    const Start* scene = nullptr; for (const auto& s : reverseStarts()) if (std::string (s.name) == "Dry off, lows stay") scene = &s; yes ("the scene is among the starts", scene != nullptr); if (scene == nullptr) return;
    std::vector<std::pair<const char*, double>> set; for (const auto& [a, b] : scene->values) set.push_back ({ a, b }); Stage s; const auto id = s.add (scene->effectId, set, false); Binding foot; foot.source = Binding::Source::midiCc; foot.sourceIndex = 64; foot.target = Binding::Target::enabled; foot.block = id; foot.latching = false; s.state.bindings.push_back (foot); s.start();
    Signal x ((size_t) at (6.0)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (0.15 * std::sin (2.0 * kPi * 41.2 * (double) i / 48000.0) + 0.1 * std::sin (2.0 * kPi * 987.8 * (double) i / 48000.0));
    bool down = false; const Heard h = s.play (x, [&] (double t) { const bool want = t >= 2.0 && t < 4.0; if (want != down) { down = want; s.engine.moveControl (Binding::Source::midiCc, 64, want ? 1.0f : 0.0f); } }); const Signal y = middle (h.out);
    double off = 0.0; for (size_t i = (size_t) at (0.1); i < (size_t) at (1.99); ++i) off = std::max (off, std::abs ((double) y[i] - x[i])); between ("Pedal up: the string as it is, largest difference", off, 0.0, 1.0e-6);
    between ("Pedal down: the lows stay, dB", db (partial (y, 41.2, 2.3, 3.9) / 0.15), -1.0, 0.5); between ("Pedal down: the dry top has gone at once, dB", db (partial (y, 987.8, 2.06, 2.16) / 0.1), -300.0, -20.0); between ("Pedal down: it comes back as a swell, dB in the last quarter against the first", db (rms (band (y, 500.0, 2000.0), 2.75, 2.98) / rms (band (y, 500.0, 2000.0), 2.05, 2.28)), 6.0, 60.0);
    double back = 0.0; for (size_t i = (size_t) at (5.85); i < (size_t) at (5.98); ++i) back = std::max (back, std::abs ((double) y[i] - x[i])); between ("Pedal up again: the string as it is, once the tail has gone, largest difference", back, 0.0, 2.0e-3); between ("Pedal up again: the lows without a dip or a bump, dB", std::max (std::abs (db (partial (y, 41.2, 3.95, 4.2) / 0.15)), std::abs (db (partial (y, 41.2, 4.1, 4.35) / 0.15))), 0.0, 1.0);
    // A half note at the tempo of the rig, also after it has changed.
    s.engine.setTempo (90.0); between ("Its length follows the tempo of the rig, ms", [&] { s.engine.setEnabled (id, true); s.play (Signal ((size_t) at (0.5), 0.0f)); return (double) s.engine.effectFor (id)->readout (1); }(), 1333.0, 1334.0);
}

// The hands turned round belong to the rig, the loops stay by themselves, and neither is in the sum twice.
void apart()
{
    for (const auto place : { mr::Looper::Position::afterGrid, mr::Looper::Position::beforeGrid })
    {
        const bool after = place == mr::Looper::Position::afterGrid; const std::string n = after ? "Loop after the effects: " : "Loop before the effects: ";
        Stage s; s.start(); auto& l = s.engine.looper(); auto set = l.settings(); set.position = place; l.setSettings (set); l.wake(); s.play (Signal ((size_t) at (0.2), 0.0f));
        Signal bass ((size_t) at (1.0)); for (size_t i = 0; i < bass.size(); ++i) bass[i] = (float) (0.2 * std::sin (2.0 * kPi * 55.0 * (double) i / 48000.0)); l.perform (mr::Looper::Action::record, 0); s.play (bass); l.perform (mr::Looper::Action::play, 0); s.play (Signal ((size_t) at (1.0), 0.0f));
        Signal hands ((size_t) at (4.0)); for (size_t i = 0; i < hands.size(); ++i) hands[i] = (float) (0.1 * std::sin (2.0 * kPi * 440.0 * (double) i / 48000.0));
        const Heard before = s.play (hands); between (n + "the bass of the loop is there once, dB", db (partial (before.out.l, 55.0, 0.5, 3.5) / 0.2), -0.1, 0.1); between (n + "the hands are there once, dB", db (partial (before.out.l, 440.0, 0.5, 3.5) / 0.1), -0.1, 0.1);
        const int command = (mr::Looper::kTracks + 1) * (int) mr::Looper::Action::reverseSolo; Binding foot; foot.source = Binding::Source::midiCc; foot.sourceIndex = 65; foot.target = Binding::Target::looper; foot.param = command; foot.latching = false; s.engine.setBinding (foot);
        s.engine.moveControl (Binding::Source::midiCc, 65, 1.0f); yes (n + "the pedal is down: Reverse Solo is on", l.settings().reverseSolo); const Heard during = s.play (hands); between (n + "turned round the hands are there once, dB", db (partial (during.out.l, 440.0, 1.0, 3.5) / 0.1), -1.0, 1.0); between (n + "the bass goes on as it was, dB", db (partial (during.out.l, 55.0, 0.5, 3.5) / 0.2), -0.1, 0.1);
        if (after) { between (n + "what is taken from the rig is the hands, dB", db (partial (during.rig.l, 440.0, 1.0, 3.5) / 0.1), -1.0, 1.0); between (n + "  without the loop, dBFS", db (partial (during.rig.l, 55.0, 0.5, 3.5)), -300.0, -70.0); between (n + "what is taken from the loops is the loop, dB", db (partial (during.loops.l, 55.0, 0.5, 3.5) / 0.2), -0.1, 0.1); between (n + "  without the hands, dBFS", db (partial (during.loops.l, 440.0, 1.0, 3.5)), -300.0, -90.0); }
        s.engine.moveControl (Binding::Source::midiCc, 65, 0.0f); yes (n + "the pedal is up: off", ! l.settings().reverseSolo); const Heard again = s.play (hands); double off = 0.0; for (size_t i = (size_t) at (0.05); i < again.rig.l.size(); ++i) off = std::max (off, std::abs ((double) (again.out.l[i] - again.loops.l[i]) - hands[i])); if (after) between (n + "50 ms after the pedal is up the hands are as they are, largest difference", off, 0.0, 1.0e-5);
        // A latching foot switch on the same command turns it on with one press and off with the next.
        s.engine.removeBinding (foot); foot.latching = true; s.engine.setBinding (foot); s.engine.moveControl (Binding::Source::midiCc, 65, 1.0f); s.engine.moveControl (Binding::Source::midiCc, 65, 0.0f); const bool one = l.settings().reverseSolo; s.engine.moveControl (Binding::Source::midiCc, 65, 1.0f); s.engine.moveControl (Binding::Source::midiCc, 65, 0.0f); yes (n + "a switch that latches: on with one press, off with the next", one && ! l.settings().reverseSolo);
    }
}
} // namespace

int main (int count, char** words)
{
    for (int i = 1; i < count; ++i) if (std::strcmp (words[i], "--all") == 0) talk = true;
    harmonicReturn(); whileDown(); apart();
    std::printf ("ReverseRigTest: %d checks, %d failed\n", total, failed); return failed ? 1 : 0;
}
