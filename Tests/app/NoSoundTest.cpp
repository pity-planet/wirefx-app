// "No sound?": makes every fault that the check knows, with the real processor and a signal at its input, and looks at
// where it says the way ends, what it says, and whether the one thing it offers brings the sound back. No device and no
// window; files go into a folder of the test's own.  NoSoundTest <folder> also saves pictures there.
#include "../../Source/plugin/PluginEditor.h"
#include "../../Source/plugin/SetList.h"
#include "../../Source/plugin/SignalPath.h"
#include "../../Source/plugin/panels/ComparePanel.h"
#include <cstdio>

using namespace juce;
AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); } // Windows and Linux

namespace
{
int total = 0, failed = 0;
void check (const char* name, bool ok, const String& detail = {}) { ++total; failed += ! ok; std::printf ("%s  %s   %s\n", ok ? "ok  " : "FAIL", name, detail.toRawUTF8()); std::fflush (stdout); }
void pump (int ms) { const double end = Time::getMillisecondCounterHiRes() + ms; while (Time::getMillisecondCounterHiRes() < end) if (! detail::dispatchNextMessageOnSystemQueue (true)) Thread::sleep (1); }
TextButton* key (Component& in, const String& text) { for (auto* c : in.getChildren()) { if (auto* t = dynamic_cast<TextButton*> (c); t != nullptr && t->isVisible() && t->getButtonText() == text) return t; if (c->isVisible()) if (auto* t = key (*c, text)) return t; } return nullptr; }

struct Hand
{
    RigProcessor& p; AudioBuffer<float> b { 2, 256 }; MidiBuffer midi; int64 at = 0; float peak = 0.0f; std::array<float, 2> level { 0.2f, 0.0f };
    // In time, as a device would: the watch looks at the clock.
    void play (int ms, const std::function<void()>& tick)
    {
        const double begun = Time::getMillisecondCounterHiRes(); peak = 0.0f; int k = 0;
        for (double t = begun; t - begun < ms; t = Time::getMillisecondCounterHiRes())
        {
            while ((double) k * 256.0 / 48.0 < t - begun) { for (int i = 0; i < 256; ++i, ++at) for (int c = 0; c < 2; ++c) b.setSample (c, i, level[(size_t) c] * (float) std::sin (0.0288 * (double) at)); p.processBlock (b, midi); midi.clear(); if (t - begun > ms * 0.4) peak = jmax (peak, b.getMagnitude (0, 256)); ++k; }
            tick(); pump (15);
        }
    }
};
} // namespace

int main (int argc, char** argv)
{
    using namespace path; ScopedJuceInitialiser_GUI gui; const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("wirefx-no-sound-test"); folder.deleteRecursively(); folder.createDirectory(); brand::insteadOfDocuments() = folder; setlist::testFolder = folder; RigProcessor::libraryAtStart = false;
    std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter())); p->setPlayConfigDetails (2, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); p->setInputPreset (mr::InputPreset::guitar);
    const auto fresh = [&] { p->edit ([] (mr::Engine& e) { mr::RigState r; r.rows[0].source = mr::RowSource::guitarStereo; r.rows[0].sink = mr::RowSink::main; e.load (r); e.addBlock ("drive.tansy", { 0, 0 }); e.addBlock ("amp.black-panel-85", { 0, 1 }); e.addBlock ("cab.stage-212k", { 0, 2 }); }); }; fresh();
    Hand hand { *p }; Watch watch (*p); const auto hear = [&] (int ms) { hand.play (1700, [] {}); watch.start(); hand.play (ms, [&] { watch.tick(); }); return watch.finding(); }; const auto said = [] (const Finding& f) { return String (nameOf (f.at)) + ": " + f.says + (f.doing.isNotEmpty() ? " [" + f.doing + "]" : String()); }; Finding f;
    hand.play (300, [] {});

    f = hear (700); check ("all is well: it says that sound leaves the app", f.found && f.at == path::Point::output && f.says.startsWith ("Sound leaves the app") && std::all_of (watch.steps().begin(), watch.steps().end(), [] (auto& s) { return s.is == Is::passes; }), said (f));
    watch.start(); for (int i = 0; i < 45; ++i) { watch.tick(); pump (15); } f = watch.finding(); check ("no block of sound: the device", f.found && f.at == path::Point::device && ! f.says.isEmpty(), said (f));
    { const auto wav = folder.getChildFile ("backing.wav"); { WavAudioFormat w; std::unique_ptr<OutputStream> out = wav.createOutputStream(); auto writer = w.createWriterFor (out, AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (1).withBitsPerSample (24)); AudioBuffer<float> t (1, 96000); for (int i = 0; i < 96000; ++i) t.setSample (0, i, 0.2f * (float) std::sin (0.02 * i)); writer->writeFromAudioSampleBuffer (t, 0, 96000); } String error; p->recorder.loadFile (wav, error); p->recorder.setLooping (true); p->recorder.setThroughRig (true); p->recorder.setPlaying (true); f = hear (500); check ("a file in place of the instrument", f.at == path::Point::file && f.act == Act::backToInstrument && f.says.contains ("backing.wav"), said (f)); p->recorder.setThroughRig (false); f = hear (500); check ("  one that is only played along to is none", f.at == path::Point::output && f.found, said (f)); p->recorder.setPlaying (false); }

    hand.level = { 0.0f, 0.0f }; f = hear (900); check ("at first it only asks to play", ! f.found && f.at == path::Point::input && f.says == "Play a few notes", said (f)); hand.play (3700, [&] { watch.tick(); }); f = watch.finding(); check ("then it says which input is silent", f.found && f.at == path::Point::input && f.says.startsWith ("The track sends nothing"), said (f));
    hand.level = { 0.0f, 0.2f }; hand.play (1500, [&] { watch.tick(); }); f = watch.finding(); check ("something at the other input: it offers that one", f.at == path::Point::input && f.act == Act::useSocket && f.value == 1, said (f)); hand.level = { 0.2f, 0.0f };
    { auto c = p->inputs(); const auto old = c; hand.level = { 0.02f, 0.0f }; c.instrumentGate = { true, -20.0f, 60.0f }; p->setInputs (c); f = hear (600); check ("a gate that stays closed, with both levels", f.at == path::Point::gate && f.act == Act::gateOpen && f.says.contains ("-34 dB") && f.says.contains ("-20 dB"), said (f)); hand.level = { 0.2f, 0.0f }; c = old; c.instrument = -1; p->setInputs (c); f = hear (400); check ("no input chosen at all", f.at == path::Point::input && f.act == Act::chooseInput, said (f)); p->setInputs (old); hand.play (300, [] {}); }

    const auto cab = p->edit ([] (mr::Engine& e) { return e.state().blocks[2].id; }), amp = p->edit ([] (mr::Engine& e) { return e.state().blocks[1].id; });
    p->edit ([&] (mr::Engine& e) { e.setLevel (amp, -100.0f); }); f = hear (600); check ("a block that lets nothing through is named", f.at == path::Point::rig && f.act == Act::showBlock && f.block == amp && f.says.contains ("Twin"), said (f)); p->edit ([] (mr::Engine& e) { e.undo(); });
    const auto row = [&] (const std::function<void (mr::RowState&)>& change) { p->edit ([&] (mr::Engine& e) { auto r = e.state().rows[0]; change (r); e.setRow (0, r); }); return hear (600); }; ignoreUnused (cab);
    f = row ([] (auto& r) { r.mute = true; }); check ("a muted row", f.at == path::Point::rig && f.act == Act::rowHeard, said (f)); f = row ([] (auto& r) { r.mute = false; r.sink = mr::RowSink::none; }); check ("a row that leads nowhere", f.at == path::Point::rig && f.act == Act::rowOut, said (f)); fresh();
    p->edit ([] (mr::Engine& e) { auto r = e.state().rows[3]; r.solo = true; e.setRow (3, r); }); f = hear (600); check ("another row on solo", f.at == path::Point::rig && f.act == Act::soloOff, said (f)); fresh();
    p->edit ([] (mr::Engine& e) { e.setCut (1, 0, true); }); f = hear (600); check ("a way that was cut", f.at == path::Point::rig && f.found, said (f)); fresh();
    const auto globals = p->edit ([] (mr::Engine& e) { return e.globals(); }); p->edit ([&] (mr::Engine& e) { auto g = globals; g.outputGainDb = -100.0f; e.setGlobals (g); }); f = hear (600); check ("the master all the way down", f.at == path::Point::output && f.act == Act::masterUp, said (f)); p->edit ([&] (mr::Engine& e) { e.setGlobals (globals); });
    p->edit ([] (mr::Engine& e) { e.setTunerActive (true); }); f = hear (600); check ("the tuner mutes", f.at == path::Point::output && f.act == Act::tunerHeard, said (f)); p->edit ([] (mr::Engine& e) { e.setTunerActive (false); }); hand.play (400, [] {});
    p->setInputPreset (mr::InputPreset::guitar); p->loadStarter (4); f = hear (600); check ("a voice preset without a microphone", f.at == path::Point::input && f.act == Act::chooseInput && f.says.contains ("microphone"), said (f)); fresh(); hand.play (400, [] {});
    f = hear (700); hand.level = { 0.0f, 0.0f }; hand.play (5000, [&] { watch.tick(); }); f = watch.finding(); check ("hands off while reading: what was found stays", f.at == path::Point::output && f.found && f.says.startsWith ("Sound leaves"), said (f)); hand.level = { 0.2f, 0.0f };
    {
        std::string keys; for (const auto& d : p->registry().all()) if (keys.empty() && d->info.instrument) keys = d->info.id;
        if (! keys.empty()) { p->edit ([&] (mr::Engine& e) { mr::RigState r; r.rows[0].source = mr::RowSource::guitarStereo; r.rows[0].sink = mr::RowSink::main; e.load (r); e.addBlock (keys, { 0, 0 }); }); hand.level = { 0.0f, 0.0f }; f = hear (600); check ("a preset for keys asks for keys and not for a cable", f.at == path::Point::input && f.says.contains ("keys"), said (f)); mr::NoteEvent n; n.note = 60; n.value = 0.8f; p->playKey (n); f = hear (900); check ("  and with one held it follows the tone", f.at == path::Point::output && f.found, said (f)); n.kind = mr::NoteEvent::Kind::off; p->playKey (n); hand.level = { 0.2f, 0.0f }; } fresh(); hand.play (600, [] {});
    }
    {
        // The words of the app, which has a device of its own: the same facts, and what can be done there.
        std::array<Step, kPoints> steps; mr::RigState r; r.rows[0].source = mr::RowSource::guitarStereo; r.rows[0].sink = mr::RowSink::main; Seen s; s.seconds = 9.0; const auto say = [&] { return judge (s, r, p->registry(), steps); };
        f = say(); check ("in the app: a silent input names what to check", f.at == path::Point::input && f.says.contains ("input 1") && f.act == Act::chooseInput, said (f)); s.inputOff = true; f = say(); check ("  the input switch", f.act == Act::inputOn, said (f)); s.inputOff = false; s.runs = false; f = say(); check ("  no device", f.at == path::Point::device && f.act == Act::chooseDevice && steps[1].is == Is::open, said (f)); s.runs = true;
        s.inputs.instrument = 3; f = say(); check ("  an input that this device does not have", f.at == path::Point::input && f.says.contains ("only 2"), said (f)); s.inputs.instrument = 0; s.sockets[0] = 0.1f; s.input[0] = s.input[1] = 0.1f; s.gateOpen[0] = 1.0f; for (auto& v : s.grid[0]) v = 0.1f; f = say(); check ("  a silence without a known cause is called that", f.at == path::Point::output && f.says.contains ("no known cause"), said (f)); s.output = 0.001f; s.masterDb = -30.0f; f = say(); check ("  very quiet: the master", f.act == Act::masterUp, said (f)); s.output = 0.1f; f = say(); check ("  sound at the output: the way outside", f.found && f.act == Act::chooseOutput && f.says.contains ("headphones"), said (f)); s.comparing = true; f = say(); check ("  the phrase of a comparison", f.act == Act::playLive, said (f));
    }
    {
        // In the window, on every page, with the button.
        auto editor = std::make_unique<RigEditor> (*p); auto& ed = *editor; ed.setSize (1440, 860); ed.setVisible (true); pump (60); const auto idle = [] {};
        const auto shot = [&] (const String& name, int w = 1440, int h = 860) { if (argc < 2) return; const auto home = ed.getBounds(); ed.setSize (w, h); for (int i = 0; i < 10; ++i) { ed.createComponentSnapshot (ed.getLocalBounds(), true, 0.25f); hand.play (20, idle); } const auto o = File::getCurrentWorkingDirectory().getChildFile (String (argv[1])).getChildFile (name + ".png"); o.getParentDirectory().createDirectory(); o.deleteFile(); if (auto s = o.createOutputStream()) PNGImageFormat().writeImageToStream (ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f), *s); ed.setBounds (home); };
        Component* strip = nullptr; for (auto* c : ed.getChildren()) if (c->getTitle() == "No sound?" && dynamic_cast<Panel*> (c) != nullptr) strip = c; bool all = strip != nullptr;
        for (int place = 0; place < 6 && all; ++place) { ed.showTab (place); auto* b = key (ed, "No sound?"); all = b != nullptr && ! strip->isVisible(); if (! all) break; b->onClick(); hand.play (120, idle); all = strip->isVisible() && strip->getY() >= 60 && strip->getBottom() < 200; b->onClick(); } check ("it opens beside the output on every page, below the top and over nothing", all);
        ed.showTab (RigEditor::rigPlace); p->edit ([&] (mr::Engine& e) { e.setLevel (e.state().blocks[1].id, -100.0f); }); hand.play (1700, idle); key (ed, "No sound?")->onClick(); hand.play (700, idle); shot ("block"); shot ("block-1040", 1040, 660); check ("the block can be shown", key (*strip, "Show it") != nullptr); if (auto* b = key (*strip, "Show it")) b->onClick(); check ("  and is the chosen one then", ed.selection.block == p->edit ([] (mr::Engine& e) { return e.state().blocks[1].id; })); p->edit ([] (mr::Engine& e) { e.undo(); });
        ed.showTab (RigEditor::loopPlace); { auto c = p->inputs(); c.instrumentGate = { true, -20.0f, 60.0f }; p->setInputs (c); hand.level = { 0.02f, 0.0f }; } hand.play (1700, idle); key (*strip, "Listen again")->onClick(); hand.play (700, idle); shot ("gate"); if (auto* b = key (*strip, "Open the gate")) b->onClick(); hand.play (900, idle); check ("one press opens the gate, and it sounds", ! p->inputs().instrumentGate.on && p->inputs().instrumentGate.thresholdDb == -20.0f && hand.peak > 0.01f, String (hand.peak, 3)); shot ("well");
        p->edit ([] (mr::Engine& e) { auto r = e.state().rows[0]; r.mute = true; e.setRow (0, r); }); hand.play (1700, idle); key (*strip, "Listen again")->onClick(); hand.play (700, idle); if (auto* b = key (*strip, "Hear it")) b->onClick(); hand.play (600, idle); check ("one press brings back the muted row", ! p->edit ([] (mr::Engine& e) { return e.state().rows[0].mute; }) && hand.peak > 0.01f); ed.undo(); check ("  which Undo takes back", p->edit ([] (mr::Engine& e) { return e.state().rows[0].mute; })); p->edit ([] (mr::Engine& e) { e.undo(); });
        hand.level = { 0.0f, 0.0f }; ed.comparison().begin(); hand.play (400, idle); hand.level = { 0.2f, 0.0f }; auto& bar = ed.comparison(); check ("beside a comparison both strips have their place", bar.isVisible() && strip->isVisible() && ! bar.getBounds().intersects (strip->getBounds())); hand.play (1500, idle); if (auto* b = key (bar, "Loop it now")) b->onClick(); hand.play (900, idle); for (int i = 0; i < 20 && key (*strip, "Play live") == nullptr; ++i) hand.play (250, idle); check ("  and it says that the phrase is heard, not the instrument", key (*strip, "Play live") != nullptr); shot ("both"); shot ("both-1040", 1040, 660); if (auto* b = key (*strip, "Play live")) b->onClick(); hand.play (200, idle); check ("  which one press changes", p->booth().heard() == compare::Ear::live); bar.cancel();
        // The level has a strip in the same place: one of the two at a time, so that a small window keeps its rig.
        ed.showLevel (true); hand.play (60, idle); Component* level = nullptr; for (auto* c : ed.getChildren()) if (c->getTitle() == "Level" && dynamic_cast<Panel*> (c) != nullptr) level = c; check ("the level takes its place", level != nullptr && level->isVisible() && ! strip->isVisible()); key (*level, "No sound?")->onClick(); hand.play (60, idle); check ("  and leads back to it", ! level->isVisible() && strip->isVisible() && strip->getHeight() == compare::Bar::kHeight);
        key (*strip, "Close")->onClick(); check ("and it closes", ! strip->isVisible()); editor = nullptr;
    }
    p = nullptr; folder.deleteRecursively(); std::printf ("\n%d of %d passed\n", total - failed, total); return failed != 0;
}
