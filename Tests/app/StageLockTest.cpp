// The lock of the page Play: presses every key, button and scene of a locked window and compares the rig with what it was.
// Only another preset or song, scenes that are there, tapping, the tuner, the master and the line at the foot (BandStripTest) may do anything, and the lock is
// left only by holding it. No device and no window; files go into a folder of the test's own.  StageLockTest <folder> saves pictures.
#include "../../Source/plugin/PluginEditor.h"
#include "../../Source/plugin/SetList.h"
#include <cstdio>

using namespace juce;
AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); } // Windows and Linux

namespace
{
int total = 0, failed = 0;
void check (const char* name, bool ok, const String& detail = {}) { ++total; failed += ! ok; std::printf ("%s  %s   %s\n", ok ? "ok  " : "FAIL", name, detail.toRawUTF8()); std::fflush (stdout); }
void pump (int ms) { const double end = Time::getMillisecondCounterHiRes() + ms; while (Time::getMillisecondCounterHiRes() < end) if (! detail::dispatchNextMessageOnSystemQueue (true)) Thread::sleep (1); }
Component* named (Component& in, const String& name) { for (auto* c : in.getChildren()) { if (c->getName() == name) return c; if (auto* t = named (*c, name)) return t; } return nullptr; }

struct Hand
{
    Component& root; Component::SafePointer<Component> held; Point<float> down {};
    MouseEvent event (Component& c, Point<float> p, int buttons, bool moved = false, int clicks = 1) const { return { Desktop::getInstance().getMainMouseSource(), c.getLocalPoint (&root, p), ModifierKeys (buttons), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, Time::getCurrentTime(), c.getLocalPoint (&root, down), Time::getCurrentTime(), clicks, moved }; }
    Point<float> middle (Component& c, float x = 0.5f, float y = 0.5f) const { return root.getLocalPoint (&c, Point<float> ((float) c.getWidth() * x, (float) c.getHeight() * y)); }
    void press (Point<float> p, int buttons = ModifierKeys::leftButtonModifier) { down = p; held = root.getComponentAt (p); if (held != nullptr && dynamic_cast<Button*> (held.getComponent()) == nullptr) held->mouseDown (event (*held, p, buttons)); }
    void release (int buttons = ModifierKeys::leftButtonModifier) { if (held == nullptr) return; if (auto* b = dynamic_cast<Button*> (held.getComponent())) { if (b->isEnabled()) b->triggerClick(); pump (10); } else held->mouseUp (event (*held, down, buttons)); held = nullptr; }
    void hold (Component& c, int ms, float x = 0.5f, float y = 0.5f, int buttons = ModifierKeys::leftButtonModifier) { press (middle (c, x, y), buttons); pump (ms); release (buttons); }
    void drag (Component& c, float dy) { press (middle (c, 0.5f, 0.35f)); if (held != nullptr) for (int i = 1; i <= 6; ++i) held->mouseDrag (event (*held, down.translated (0.0f, dy * (float) i / 6.0f), ModifierKeys::leftButtonModifier, true)); release(); }
};
} // namespace

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui; const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("wirefx-stage-lock-test"); folder.deleteRecursively(); folder.createDirectory(); brand::insteadOfDocuments() = folder; setlist::testFolder = folder; RigProcessor::libraryAtStart = false;
    std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter())); p->setPlayConfigDetails (2, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); p->loadStarter (2);
    p->edit ([] (mr::Engine& e) { e.storeScene (0); e.nameScene (0, "Verse"); e.setParameter (e.state().blocks[0].id, 0, 1.0f); e.storeScene (1); e.nameScene (1, "Chorus"); e.recallScene (0); }); { const auto id = p->edit ([] (mr::Engine& e) { return e.state().blocks[0].id; }); p->assignMacro (0, id, 1); }
    auto editor = std::make_unique<RigEditor> (*p); auto& ed = *editor; ed.setSize (1440, 860); ed.setVisible (true); pump (40); Hand hand { ed };
    const auto state = [&] { return p->edit ([] (mr::Engine& e) { return mr::toJson (e.state()); }); }; const auto scene = [&] { return p->edit ([] (mr::Engine& e) { return e.state().activeScene; }); }; const auto undoable = [&] { return p->edit ([] (mr::Engine& e) { return std::pair (e.canUndo(), e.canRedo()); }); };
    const auto shot = [&] (const String& name, int w = 1440, int h = 860, int frames = 40) { if (argc < 2) return; const auto home = ed.getBounds(); ed.setSize (w, h); for (int i = 0; i < frames; ++i) { ed.createComponentSnapshot (ed.getLocalBounds(), true, 0.25f); pump (12); } const auto o = File::getCurrentWorkingDirectory().getChildFile (String (argv[1])).getChildFile (name + ".png"); o.getParentDirectory().createDirectory(); o.deleteFile(); if (auto s = o.createOutputStream()) PNGImageFormat().writeImageToStream (ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f), *s); ed.setBounds (home); };
    ed.showTab (RigEditor::playPlace); pump (60); auto& lock = *named (ed, "Lock"); auto &one = *named (ed, "Scene 1"), &two = *named (ed, "Scene 2"), &five = *named (ed, "Scene 5"), &macro = *named (ed, "Macro 1"), &tap = *named (ed, "Tap tempo"); shot ("open"); shot ("open-1040", 1040, 660);

    check ("not locked to begin with", ! ed.locked()); hand.hold (lock, 60); check ("one press locks", ed.locked()); pump (60); shot ("locked"); shot ("locked-1040", 1040, 660); const auto was = state(); const auto steps = undoable();
    // --- what does nothing
    hand.hold (one, 1300); check ("a scene that is held is not saved over", state() == was && undoable() == steps); check ("  there is no key for a new one", ! named (ed, "Scene 3")->isVisible() && ! five.isVisible()); hand.hold (one, 60, 0.96f, 0.08f); check ("the pencil does not rename", one.getNumChildComponents() == 0 && state() == was); hand.hold (one, 60, 0.5f, 0.5f, ModifierKeys::rightButtonModifier); check ("  nor the other button", one.getNumChildComponents() == 0 && state() == was);
    const auto knobs = [&] { String s; for (auto* q : p->getParameters()) s << q->getValue() << " "; return s; }; const auto turned = knobs(); hand.drag (macro, -80.0f); hand.hold (macro, 60, 0.5f, 0.95f); pump (60); check ("the knobs do not turn", knobs() == turned && state() == was); check ("no menu opened", std::none_of (ed.getChildren().begin(), ed.getChildren().end(), [] (auto* c) { return c->getName() == "menu"; }));
    struct { int code; int mods; juce_wchar text; const char* name; } none[] { { 'z', ModifierKeys::commandModifier, 0, "Ctrl+Z" }, { 'y', ModifierKeys::commandModifier, 0, "Ctrl+Y" }, { 's', ModifierKeys::commandModifier, 0, "Ctrl+S" }, { 'o', ModifierKeys::commandModifier, 0, "Ctrl+O" }, { 'f', ModifierKeys::commandModifier, 0, "Ctrl+F" }, { 'l', ModifierKeys::commandModifier, 0, "Ctrl+L" }, { '5', 0, '5', "5" }, { '5', ModifierKeys::shiftModifier, 0, "Shift+5" }, { KeyPress::spaceKey, 0, ' ', "Space" }, { KeyPress::escapeKey, 0, 0, "Escape" }, { 'r', 0, 'r', "R" }, { KeyPress::deleteKey, 0, 0, "Delete" } };
    for (const auto& k : none) { ed.keyPressed (KeyPress (k.code, ModifierKeys (k.mods), k.text)); pump (20); check (("the key " + String (k.name) + " does nothing").toRawUTF8(), state() == was && undoable() == steps && ed.locked() && ! ed.showsLibrary() && ! ed.showsPresets() && ! p->edit ([] (mr::Engine& e) { return e.drums().status().running; })); }
    auto* places = named (ed, "MIDI"); ignoreUnused (places); std::vector<Point<float>> spots; for (auto* c : ed.getChildren()) { const auto r = c->getBounds().toFloat(); const auto t = c->getTitle(); if (t == "Places") for (const int i : { 0, 2, 3, 4 }) spots.push_back ({ r.getX() + r.getWidth() * ((float) i + 0.5f) / 5.0f, r.getCentreY() }); else if (c->isVisible() && (t == "Settings" || t == "Effect list" || t == "Presets" || t == "Tempo" || t == "Keep the tempo")) spots.push_back (r.getCentre()); }
    check ("everything at the top that is locked is found", spots.size() == 9, String ((int) spots.size())); for (const auto spot : spots) { hand.press (spot); hand.release(); pump (15); } check ("no other page, no settings, no list opens from the top", one.isShowing() || (one.getParentComponent()->isVisible() && ! ed.showsLibrary() && ! ed.showsPresets() && state() == was));
    ed.showTab (RigEditor::rigPlace); ed.openSettings(); ed.showPresets (true); check ("  not from a message either", one.getParentComponent()->isVisible() && ! ed.showsPresets()); ed.keyPressed (KeyPress ('3', ModifierKeys(), '3')); check ("an empty scene offers nothing to save", state() == was);
    // --- what works
    hand.hold (two, 60); pump (40); check ("a scene that is there is recalled", scene() == 1); ed.keyPressed (KeyPress ('1', ModifierKeys(), '1')); check ("  by its number too", scene() == 0 && state() == was);
    const double bpm = ed.state.bpm; for (int i = 0; i < 5; ++i) { hand.hold (tap, 20, 0.95f); pump (380); } pump (60); check ("tapping sets the tempo", std::abs (ed.state.bpm - bpm) > 1.0, String (bpm, 1) + " to " + String (ed.state.bpm, 1)); if (auto* t = dynamic_cast<Button*> (named (*named (ed, "Tuner"), "tuner"))) { t->onClick(); check ("the tuner starts", p->edit ([] (mr::Engine& e) { return e.tunerOn(); })); t->onClick(); check ("  and stops", ! p->edit ([] (mr::Engine& e) { return e.tunerOn(); })); } else check ("the tuner is there", false);
    { Slider* master = nullptr; for (auto* c : ed.getChildren()) if (auto* s = dynamic_cast<Slider*> (c); s != nullptr && s->getTooltip() == "Master level") master = s; auto* at = ed.getComponentAt (master->getBounds().getCentre()); check ("the master can be moved", at == master || master->isParentOf (at)); master->setValue (-7.0, sendNotificationSync); check ("  and is heard", std::abs (p->edit ([] (mr::Engine& e) { return e.globals().outputGainDb; }) + 7.0f) < 0.01f); }
    { const auto name = ed.state.name; Button* next = nullptr; for (auto* c : ed.getChildren()) if (auto* b = dynamic_cast<Button*> (c); b != nullptr && b->getTitle() == "Next preset") next = b; check ("the arrow is within reach", ed.getComponentAt (next->getBounds().getCentre()) == next); next->onClick(); check ("another preset by the arrow", ed.state.name != name, String (ed.state.name)); const auto then = ed.state.name; ed.keyPressed (KeyPress (KeyPress::pageDownKey)); check ("  and by Page Down", ed.state.name != then, String (ed.state.name)); }
    { String error; const auto song = folder.getChildFile ("First.mrig"); p->saveRig (song, error); auto set = setlist::playerFor (*p); set->change ([&] (setlist::List& l) { setlist::Song s; s.title = "First"; s.source = song.getFullPathName(); l.songs = { s }; }); ed.stepPreset (1); ed.keyPressed (KeyPress (KeyPress::pageDownKey)); check ("with a set list Page Down takes the next song", set->list().at == 0 && ed.state.name == "First", String (ed.state.name)); }
    // --- the way out
    hand.hold (lock, 400); check ("a short press does not unlock", ed.locked()); hand.press (hand.middle (lock)); pump (300); lock.mouseDrag (hand.event (lock, { 20.0f, 400.0f }, ModifierKeys::leftButtonModifier, true)); pump (900); check ("  nor one that slips off", ed.locked()); hand.release(); hand.press (hand.middle (lock)); pump (550); shot ("unlocking", 1440, 860, 0); pump (900); check ("held for a second it does", ! ed.locked()); hand.release(); check ("  and letting go does not lock it again", ! ed.locked());
    const auto free = state(); pump (60); ignoreUnused (five); auto& next = *named (ed, "Scene 3"); check ("the key for a new scene is back", next.isVisible()); hand.hold (next, 60); pump (30); check ("then a scene can be saved again", state() != free && scene() == 2); ed.undo(); check ("  and undone", state() == free); ed.showTab (RigEditor::rigPlace); check ("and the other pages open", ! one.getParentComponent()->isVisible());
    editor = nullptr; p = nullptr; folder.deleteRecursively(); std::printf ("\n%d of %d passed\n", total - failed, total); return failed != 0;
}
