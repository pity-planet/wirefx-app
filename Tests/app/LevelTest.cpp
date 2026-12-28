// How loud the player comes in: the word at the meter, the strip that a press on the meters opens, what it says about soft
// and loud playing and about an interface that clips, the key that sets the gain, and what is said only once. In real time,
// with the real processor and a tone at its input. No window and no device: Nowhere.h.  LevelTest <folder> saves pictures.
#include "OwnDocuments.h"
#include "plugin/PluginEditor.h"
#include "Nowhere.h"
#include <cstdio>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }
using namespace juce;

namespace
{
int total = 0, failed = 0;
void check (const String& name, bool ok, const String& found = {}) { ++total; failed += ! ok; std::printf ("%s  %s%s\n", ok ? "ok  " : "FAIL", name.toRawUTF8(), ok || found.isEmpty() ? "" : ("   " + found).toRawUTF8()); std::fflush (stdout); }
void settle() { while (detail::dispatchNextMessageOnSystemQueue (true)) {} }

struct Bench
{
    std::unique_ptr<RigProcessor> p; std::unique_ptr<RigEditor> editor; std::unique_ptr<nowhere::Desk> desk; int64 at = 0;
    Bench()
    {
        p.reset (dynamic_cast<RigProcessor*> (createPluginFilter())); p->setPlayConfigDetails (2, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); p->setInputPreset (mr::InputPreset::guitar);
        editor = std::make_unique<RigEditor> (*p); editor->setSize (1440, 860); desk = std::make_unique<nowhere::Desk> (*editor); settle();
    }
    ~Bench() { desk = nullptr; editor = nullptr; }
    // A tone at one input, as long as it would last on a device.
    void play (double seconds, float level, int channel = 0)
    {
        AudioBuffer<float> b (2, 256); MidiBuffer m; const double begun = Time::getMillisecondCounterHiRes(); int k = 0;
        for (double t = begun; t - begun < seconds * 1000.0; t = Time::getMillisecondCounterHiRes()) { while ((double) k * 256.0 / 48.0 < t - begun) { b.clear(); for (int i = 0; i < 256; ++i, ++at) b.setSample (channel, i, level * jmin (1.0f, (float) (k * 256 + i) / 960.0f) * (float) std::sin (0.0288 * (double) at));      /* it swells: a tone that begins in the middle of its wave overshoots behind the low cut */ p->processBlock (b, m); ++k; } settle(); Thread::sleep (2); }
    }
    Component* named (Component& in, const String& title) { for (auto* c : in.getChildren()) { if (c->isVisible() && (c->getTitle() == title || c->getName() == title)) return c; } return nullptr; }
    Component* strip() { for (auto* c : editor->getChildren()) if (c->getTitle() == "Level" && dynamic_cast<Panel*> (c) != nullptr) return c; return nullptr; }
    Button* key (const String& text) { for (auto* c : strip()->getChildren()) if (auto* b = dynamic_cast<Button*> (c); b != nullptr && b->isVisible() && b->getButtonText() == text) return b; return nullptr; }
    void press (const String& text) { if (auto* k = key (text)) k->onClick(); else check ("there is a key " + text, false); }
    void meters() { dynamic_cast<Button*> (named (*editor, "Meters"))->onClick(); settle(); }
    String says() { play (0.12, 0.0f); return strip()->getDescription(); }
    uint64_t revision() { return p->edit ([] (mr::Engine& e) { return (uint64_t) e.revision(); }); }
};
} // namespace

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui; const OwnDocuments documents; RigProcessor::libraryAtStart = false; comfort::ask = [] { return comfort::Asked(); };
    StringArray told; auto& app = standaloneApp(); int saves = 0; app.firstTime = [&] (const String& what) { if (told.contains (what)) return false; told.add (what); return true; }; app.save = [&] { ++saves; };

    {
        // The sums by themselves.
        howhard::Measure m; m.start (1.0); check ("nothing is measured before the first note", ! m.step (0.001f, 5.0) && m.on() && ! m.begun()); m.step (0.1f, 0.5); check ("  the hardest one counts", m.step (0.05f, 0.6) && ! m.on() && m.top() == 0.1f); check ("  and belongs at -12 dB", std::abs (howhard::Measure::gain (0.1f, howhard::kInstrument) - 8.0f) < 0.01f && std::abs (howhard::Measure::gain (0.1f, howhard::kInstrument, 3.0f) - 11.0f) < 0.01f && howhard::Measure::gain (0.001f, howhard::kInstrument) == 24.0f); m.start (1.0, true); m.step (0.1f, 0.03); m.step (0.08f, 0.03); check ("  what still rings is not the first note", ! m.begun()); m.step (0.13f, 0.03); check ("  a new stroke is", m.begun() && m.top() == 0.13f);
        howhard::Hardest h; for (int i = 0; i < 100; ++i) h.step (0.02f, 0.1); check ("rests do not count as playing", h.seconds() > 9.0 && h.soft (false, 8.0) && ! h.soft (false, 20.0)); const double was = h.seconds(); for (int i = 0; i < 100; ++i) h.step (0.0f, 0.1); check ("  but nothing is forgotten in them", h.seconds() <= was + 0.25 && std::abs (h.db() + 34.0f) < 0.1f); h.shift (22.0f); check ("  the gain is turned: right at once", std::abs (h.db() + 12.0f) < 0.1f && ! h.soft (false, 8.0));
    }

    Bench b; auto& ed = *b.editor; const auto shot = [&] (const String& name) { if (argc < 2) return; const auto f = File::getCurrentWorkingDirectory().getChildFile (String (argv[1])).getChildFile (name + ".png"); f.getParentDirectory().createDirectory(); f.deleteFile(); if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f), *o); };
    ed.startWith ("Old Wooden Box"); const auto rig = b.revision(); b.play (3.0, 0.02f); check ("a few soft notes are only soft notes", ! ed.comesInSoft()); b.play (7.0, 0.02f); check ("ten seconds that stay soft: the word at the meter", ed.comesInSoft(), String (ed.heard (false).hard.db(), 1)); check ("  and nothing else yet", ed.said().isEmpty(), ed.said()); shot ("soft-word");
    b.meters(); check ("a press on the meters opens the strip, over nothing", b.strip()->isVisible() && b.strip()->getY() >= 60 && b.strip()->getHeight() == 96); check ("  it says by how much", b.says() == "22 dB too soft", b.says()); shot ("soft");

    // Set by playing, in one press, and taken back in one.
    b.press ("Set it from my playing"); b.play (1.0, 0.05f); check ("it counts from the first note", b.key ("Go on: 2") != nullptr || b.key ("Go on: 3") != nullptr); b.play (2.6, 0.05f); check ("measuring puts the hardest note at -12 dB", std::abs (b.p->inputs().instrumentDb - 14.0f) < 0.15f, String (b.p->inputs().instrumentDb, 2)); check ("  that is right, and the word is gone", b.says() == "Right" && ! ed.comesInSoft(), b.says()); check ("  it was written, and the rig is as it was", saves > 0 && b.revision() == rig); check ("  said, with a way back", ed.said().startsWith ("Gain set to 14.0 dB"), ed.said()); shot ("set");
    ed.keyPressed (KeyPress (KeyPress::returnKey, ModifierKeys::commandModifier, 0)); check ("Undo: the gain of before", b.p->inputs().instrumentDb == 0.0f && b.revision() == rig, String (b.p->inputs().instrumentDb)); check ("  and too soft again", b.says().endsWith ("too soft"), b.says());
    b.play (1.0, 0.0f); b.press ("Set it from my playing"); b.play (0.5, 0.0f); b.press ("Cancel"); b.play (1.0, 0.3f); check ("called off before the first note: nothing changes", b.p->inputs().instrumentDb == 0.0f && b.key ("Set it from my playing") != nullptr);
    b.play (0.8, 0.25f); check ("played harder: right without any gain", b.says() == "Right", b.says());
    { auto* dial = dynamic_cast<Slider*> (b.named (*b.strip(), "Input gain")); dial->setValue (12.0, sendNotificationSync); settle(); check ("the dial is the gain", b.p->inputs().instrumentDb == 12.0f); check ("  turned too far: said at once", b.says().endsWith ("too loud"), b.says()); dial->setValue (0.0, sendNotificationSync); check ("  and back", b.says() == "Right", b.says()); }
    b.play (0.4, 1.1f); check ("the interface clips: no gain helps, it names the knob", b.says() == "The interface itself clips. Turn its gain knob down", b.says()); shot ("clips"); b.meters(); check ("a press takes the word CLIP away first, and the strip stays", b.strip()->isVisible()); b.meters(); check ("  the next one closes it", ! b.strip()->isVisible());
    b.play (0.3, 1.1f); b.meters(); check ("CLIP, and the strip was closed: one press does both", b.strip()->isVisible());

    // The two switches that were in the menu here.
    { const bool cpu = b.p->showCpu; b.press ("CPU meter"); check ("the CPU meter goes and comes", b.p->showCpu != cpu && b.key ("CPU meter")->getToggleState() == ! cpu); b.press ("CPU meter"); check ("  and back", b.p->showCpu == cpu); b.press ("Less motion"); settle(); check ("less motion", light::calm && b.key ("Less motion")->getToggleState()); b.press ("Less motion"); settle(); check ("  and back", ! light::calm); }
    // A microphone beside the guitar has a level of its own.
    { auto c = b.p->inputs(); c.mic = 1; b.p->setInputs (c); } b.play (0.2, 0.0f); check ("both plugged in: the voice is one press away", b.key ("Voice") != nullptr); b.press ("Voice"); b.play (0.8, 0.126f, 1); check ("  it belongs at -18 dB", b.says() == "Right" && b.key ("Guitar") != nullptr, b.says()); b.play (0.8, 0.0f); b.press ("Set it from my playing"); b.play (3.4, 0.05f, 1); check ("  and is set by itself", std::abs (b.p->inputs().micDb - 8.0f) < 0.15f && b.p->inputs().instrumentDb == 0.0f, String (b.p->inputs().micDb, 2)); { auto c = b.p->inputs(); c.mic = -1; c.micDb = 0.0f; b.p->setInputs (c); } b.play (0.2, 0.0f); check ("  gone: the guitar again", b.key ("Voice") == nullptr && b.key ("Guitar") == nullptr);

    // On stage the hands are full.
    ed.showLevel (false); ed.lock (true); b.meters(); check ("locked: the strip stays closed", ! b.strip()->isVisible()); ed.lock (false); ed.showTab (RigEditor::rigPlace); b.play (4.5, 0.0f);

    // What is said once.
    { auto c = b.p->inputs(); c.kind = mr::SourceKind::bass; b.p->setInputs (c); } b.play (0.7, 0.0f); told.clear(); ed.showTab (RigEditor::playPlace); b.play (22.0, 0.02f); check ("twenty seconds too soft on the page Play: nobody is disturbed", told.isEmpty() && ed.comesInSoft(), told.joinIntoString (", ") + ed.said()); ed.showTab (RigEditor::rigPlace); b.play (1.2, 0.02f); check ("on the rig it is said, with the key for it", ed.said() == "Your bass comes in soft, so pedals and amps hardly answer" && told.size() == 1, ed.said()); shot ("told");
    ed.keyPressed (KeyPress (KeyPress::returnKey, ModifierKeys::commandModifier, 0)); b.play (0.2, 0.0f); check ("  the key opens the strip and listens", b.strip()->isVisible() && b.key ("Cancel") != nullptr); b.play (3.3, 0.1f); check ("  and it is set", std::abs (b.p->inputs().instrumentDb - 8.0f) < 0.15f, String (b.p->inputs().instrumentDb, 2)); ed.showLevel (false); { auto c = b.p->inputs(); c.instrumentDb = 0.0f; b.p->setInputs (c); } b.play (8.0, 0.02f); check ("  never a second time for this bass", told.size() == 1 && ! ed.said().contains ("soft"), ed.said());
    b.play (1.3, 1.1f); check ("the interface clips: said once as well", ed.said() == "Too loud at the interface. Turn its gain knob down" && told.size() == 2, ed.said());
    app = {}; std::printf ("\n%d of %d passed\n", total - failed, total); return failed != 0;
}
