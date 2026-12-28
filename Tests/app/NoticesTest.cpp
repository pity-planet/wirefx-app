// What the player is told without asking, in the real window with a mouse and a pedal that are not
// there: files that are missing, effects that fail, a tempo that has to stay, what a replacement
// costs, knobs that wait, and presets on a disk that does not take them. No window, no device, and
// every file in a folder of the test's own. NoticesTest <folder> also saves pictures there.
#include "../../Source/plugin/PluginEditor.h"
#include "../../Source/plugin/MidiTargets.h"
#include "../../Source/plugin/MyStarts.h"
#include "../../Source/plugin/Replace.h"
#include "../../Source/plugin/SafeFile.h"
#include "../../Source/plugin/SetList.h"
#include <cstdio>
#include <set>

using namespace juce;
AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool); }

namespace
{
int total = 0, failed = 0;
void check (const String& name, bool ok, const String& found = {}) { ++total; failed += ! ok; std::printf ("%s  %s%s\n", ok ? "ok  " : "FAIL", name.toRawUTF8(), ok || found.isEmpty() ? "" : ("   " + found).toRawUTF8()); std::fflush (stdout); }
void part (const char* t) { std::printf ("\n%s\n", t); }
// The timers of the window and of the processor get their turns.
void wait (int ms) { const auto end = Time::getMillisecondCounterHiRes() + ms; do { while (detail::dispatchNextMessageOnSystemQueue (true)) {} Thread::sleep (2); } while (Time::getMillisecondCounterHiRes() < end); }
// On a busy computer a time alone says nothing.
template <typename Fn> bool until (Fn&& fn, int ms = 8000) { const auto end = Time::getMillisecondCounterHiRes() + ms; while (! fn()) { if (Time::getMillisecondCounterHiRes() > end) return false; wait (20); } return true; }
template <typename T> std::vector<T*> all (Component& in) { std::vector<T*> r; for (auto* c : in.getChildren()) { if (auto* t = dynamic_cast<T*> (c)) r.push_back (t); for (auto* t : all<T> (*c)) r.push_back (t); } return r; }

// Passes the sound on until it is told to break.
struct Fragile : mr::Effect
{
    static inline std::atomic<bool> broken { false };
    void prepare (double, int) override {}
    void reset() noexcept override {}
    void setParameter (int, float) noexcept override {}
    void process (mr::Block& b) noexcept override { if (broken) for (int i = 0; i < b.numSamples; ++i) b.left[i] = b.right[i] = std::numeric_limits<float>::quiet_NaN(); }
};
}

int main (int argc, char** argv)
{
    RigProcessor::libraryAtStart = false; const auto home = File::getSpecialLocation (File::tempDirectory).getChildFile ("wirefx-notices-test"); brand::insteadOfDocuments() = home;
    if (home.isDirectory()) home.deleteRecursively(); home.createDirectory(); setlist::testFolder = home;
    ScopedJuceInitialiser_GUI gui; std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter()));
    {
        mr::EffectDef d; d.info.id = "drive.test-fragile"; d.info.name = "Fragile"; d.info.category = "Overdrive"; mr::ParamSpec s; s.id = "drive"; s.name = "Drive"; d.info.params = { s }; d.create = [] { return std::make_unique<Fragile>(); };
        const_cast<mr::Registry&> (p->registry()).add (std::move (d));
    }
    p->setPlayConfigDetails (2, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256);
    RigEditor editor (*p); editor.setSize (1440, 860); editor.setVisible (true); editor.refresh(); auto& grid = *all<GridView> (editor)[0]; auto& toast = *all<Toast> (editor)[0];

    const auto engine = [&] (auto fn) { return p->edit ([&] (mr::Engine& e) { return fn (e); }); };
    double phase = 0.0; const auto play = [&] (double seconds, std::initializer_list<MidiMessage> midi = {})
    {
        AudioBuffer<float> b (2, 256); MidiBuffer m; for (const auto& x : midi) m.addEvent (x, 0); float peak = 0.0f;
        for (int k = 0; k < jmax (1, (int) (seconds * 48000.0 / 256.0)); ++k) { for (int i = 0; i < 256; ++i) { phase += 0.02; b.setSample (0, i, 0.2f * (float) std::sin (phase)); b.setSample (1, i, b.getSample (0, i)); } p->processBlock (b, m); peak = b.getMagnitude (0, 256); }
        return peak;
    };
    const auto turn = [&] (int cc, int v) { play (0.0, { MidiMessage::controllerEvent (1, cc, v) }); wait (90); struct Once final : Timer { bool done = false; void timerCallback() override { done = true; } } once; once.startTimer (45); until ([&] { return once.done; }); };      // the timer of the processor is the faster one: it has had its turn
    const auto button = [&] { for (auto* b : all<TextButton> (toast)) if (toast.isVisible() && b->isVisible()) return b; return (TextButton*) nullptr; };
    const auto action = [&] { auto* b = button(); return b != nullptr ? b->getButtonText() : String(); };
    // Until this is said: others may stand in front of it for some seconds.
    const auto hears = [&] (const String& words, int ms = 40000) { const auto end = Time::getMillisecondCounterHiRes() + ms; while (! toast.text().contains (words)) { if (Time::getMillisecondCounterHiRes() > end) return false; wait (30); } return true; };
    const auto quiet = [&] { toast.hide(); wait (250); };
    const auto shot = [&] (const char* name, Rectangle<int> part = {})
    {
        if (argc < 2) return; for (int i = 0; i < 50; ++i) { editor.createComponentSnapshot (grid.getBoundsInParent(), true, 0.25f); wait (8); }
        const auto f = File::getCurrentWorkingDirectory().getChildFile (String (argv[1])).getChildFile (String (name) + ".png"); f.getParentDirectory().createDirectory(); f.deleteFile();
        if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (part.isEmpty() ? editor.getLocalBounds() : part, true, 1.0f), *o);
    };
    const auto press = [&] (Component& c, Point<float> q) { const MouseEvent e { Desktop::getInstance().getMainMouseSource(), q, ModifierKeys (ModifierKeys::leftButtonModifier), 1.0f, 0, 0, 0, 0, &c, &c, Time::getCurrentTime(), q, Time::getCurrentTime(), 1, false }; c.mouseMove (e); c.mouseDown (e); c.mouseUp (e); };
    const auto choose = [&] (mr::BlockId id) { Selection s; s.kind = Selection::Kind::block; s.block = id; s.cell = editor.block (id)->cell; editor.select (s); };
    const auto rigOf = [] (const char* name, double bpm, std::vector<std::pair<const char*, String>> effects)
    {
        mr::RigState r; r.name = name; r.bpm = bpm; r.rows[0].source = mr::RowSource::guitarStereo; r.rows[0].sink = mr::RowSink::main; int n = 0;
        for (const auto& [id, file] : effects) { mr::BlockState b; b.id = (mr::BlockId) ++n; b.effectId = id; b.cell = { 0, n - 1 }; b.resource = file.toStdString(); r.blocks.push_back (std::move (b)); } return r;
    };
    const auto load = [&] (mr::RigState r) { engine ([&] (mr::Engine& e) { e.load (std::move (r), true); return 0; }); editor.selection = {}; editor.refresh(); };

    // ==== files and effects ===============================================================
    part ("What is wrong with an effect");
    const auto gone = home.getChildFile ("Plexi bright.nam"), bad = home.getChildFile ("Closet.wav"); bad.replaceWithText ("this is no sound");
    load (rigOf ("Borrowed rig", 120.0, { { "drive.moss", {} }, { "file.capture", gone.getFullPathName() }, { "file.impulse", bad.getFullPathName() }, { "drive.test-fragile", {} }, { "nobody.has-this", {} } }));
    check ("three effects do not work: said once, with a way there", hears ("3 effects do not work") && action() == "Show the first", toast.text()); shot ("trouble-message");
    if (auto* b = button()) b->onClick(); editor.refresh(); check ("  which shows the first of them", editor.selection.block == 2);
    auto& notices = editor.notices(); check ("  each has its reason", notices.of (1) == nullptr && notices.of (2) != nullptr && Notices::brief (*notices.of (2)) == "File is missing" && Notices::brief (*notices.of (3)) == "File is damaged" && Notices::brief (*notices.of (5)) == "Not in this version" && notices.of (4) == nullptr);
    check ("  the rest of the rig plays", play (0.5) > 0.01f);
    auto* again = [&]() -> TextButton* { for (auto* b : all<TextButton> (editor)) if (b->getButtonText() == "Try again") return b; return nullptr; }(); check ("  Try again stands below the chosen one", again != nullptr && again->isVisible()); quiet(); shot ("trouble-1440");
    editor.setSize (1040, 660); wait (300); check ("  also in the smallest window", again != nullptr && again->isVisible()); shot ("trouble-1040"); editor.setSize (1440, 860); editor.refresh();
    const auto pill = [&] (mr::BlockId id) { return Notices::button (grid.tileOf (editor.block (id)->cell)).getCentre(); };
    quiet(); press (grid, pill (2)); check ("pressed on the card in vain: the reason is said", toast.text().contains ("Plexi bright.nam") && toast.text().contains ("not found"), toast.text());
    { AudioBuffer<float> one (1, 64); one.clear(); one.setSample (0, 0, 1.0f); bad.deleteFile(); WavAudioFormat wav; std::unique_ptr<OutputStream> out (bad.createOutputStream()); auto w = wav.createWriterFor (out, AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (1).withBitsPerSample (24)); if (w != nullptr) w->writeFromAudioSampleBuffer (one, 0, 64); }
    const auto steps = engine ([] (mr::Engine& e) { return e.revision(); }); quiet(); press (grid, pill (3)); check ("the file has been put right: one press, and the card is well again", notices.of (3) == nullptr && toast.text() == "The file is back" && engine ([] (mr::Engine& e) { return e.revision(); }) == steps, toast.text());
    choose (3); check ("  and nothing is left below it", again != nullptr && ! again->isVisible()); choose (5); check ("an effect that this version does not have offers no second try", again != nullptr && ! again->isVisible());

    choose (4); quiet(); Fragile::broken = true; play (0.1); check ("an effect fails while it plays: said", hears ("has failed and is tried again") && notices.of (4) != nullptr && ! notices.of (4)->givenUp, toast.text()); play (20.0); check ("  given up after several tries", until ([&] { return notices.of (4) != nullptr && notices.of (4)->givenUp; }) && Notices::brief (*notices.of (4)) == "Failed, silent"); quiet(); shot ("failed-1440");
    Fragile::broken = false; quiet(); if (again != nullptr) again->onClick(); play (3.0); check ("  tried again from below: it is well", until ([&] { return notices.of (4) == nullptr; }), String ((int) editor.selection.block) + " " + (notices.of (4) != nullptr ? String (notices.of (4)->reason) : String()) + " " + toast.text());
    quiet(); load (rigOf ("Alone", 120.0, { { "file.capture", gone.getFullPathName() } })); check ("one missing file is called by its name", hears ("Plexi bright.nam is missing") && action() == "Show it", toast.text()); quiet();
    { mr::RigState compact = rigOf ("Rows", 120.0, { { "file.capture", gone.getFullPathName() }, { "drive.moss", {} } }); for (int r = 1; r < 5; ++r) { auto b = compact.blocks[(size_t) (r % 2)]; b.id = (mr::BlockId) (10 + r); b.cell = { r, r }; compact.blocks.push_back (b); compact.rows[(size_t) r] = compact.rows[0]; } load (compact); wait (300); quiet(); shot ("trouble-rows"); }

    // ==== replacing =======================================================================
    part ("What a replacement costs");
    editor.showLibrary (true); load (rigOf ("Costs", 120.0, { { "amp.black-panel-85", {} }, { "cab.stage-212k", {} }, { "delay.dusk", {} } })); quiet();
    engine ([] (mr::Engine& e) { for (int i = 0; i < 3; ++i) { mr::Binding b; b.source = i == 0 ? mr::Binding::Source::macro : mr::Binding::Source::midiCc; b.sourceIndex = i == 0 ? 1 : 20 + i; b.block = i == 2 ? 2u : 1u; b.param = i; e.setBinding (b); } e.storeScene (0); e.setParameter (1, 0, 9.0f); e.storeScene (1); return 0; }); editor.refresh(); choose (1);
    const auto now = [&] { return engine ([] (mr::Engine& e) { return mr::toJson (e.state()); }); }; const auto whole = now();
    check ("before the click: what would go", editor.aimText().contains ("Click to replace") && editor.aimText().endsWith ("You lose: Macro 2, CC 21, sound in 1 scene"), editor.aimText());
    const auto would = editor.aimText ("amp.top-boost-30"); check ("  on another amp: old and new, and the cabinet that changes with it", would.contains (String::fromUTF8 ("→")) && would.contains ("Cabinet changes to Vox AC30") && ! would.contains ("Macro 2") && would.contains ("You lose: CC 22, sound in 1 scene") && StringArray::fromLines (would).size() == 3, would);
    { auto& library = *all<Library> (editor)[0]; auto& words = *all<TextEditor> (library)[0]; words.setText ("ac30", false); words.onTextChange(); Component* rows = nullptr; for (auto* v : all<Viewport> (library)) rows = v->getViewedComponent(); if (rows != nullptr) { const Point<float> q (80.0f, 24.0f); const MouseEvent e { Desktop::getInstance().getMainMouseSource(), q, ModifierKeys(), 1.0f, 0, 0, 0, 0, rows, rows, Time::getCurrentTime(), q, Time::getCurrentTime(), 1, false }; rows->mouseMove (e); } shot ("replace-before"); words.setText ({}, false); words.onTextChange(); }
    editor.pick ("amp.top-boost-30"); check ("after it: what went, with Undo", toast.text().contains ("Lost: CC 22, sound in 1 scene") && action() == "Undo" && editor.block (1)->effectId == "amp.top-boost-30" && editor.block (2)->effectId == "cab.chapel-212", toast.text()); shot ("replace-after");
    check ("  what has its place on the new one is there: two controls", engine ([] (mr::Engine& e) { return e.costOfReplacing (1).bindings.size(); }) == 2, editor.aimText());
    if (auto* b = button()) b->onClick(); check ("  one press brings amp, cabinet, macro, MIDI and scenes back", now() == whole && engine ([] (mr::Engine& e) { return e.state().bindings.size(); }) == 3);
    choose (3); quiet(); editor.pick ("delay.clear"); check ("nothing hangs on it: nothing more is said", toast.text().startsWith ("Replaced ") && ! toast.text().contains ("Went"), toast.text()); editor.undo(); check ("  and undone", now() == whole);
    // The second change fails: there is no place for the cabinet.
    engine ([] (mr::Engine& e) { for (int c = 0; c < mr::kColumns; ++c) e.addBlock ("drive.moss", { 0, c }); e.removeBlock (2); e.addBlock ("drive.moss", { 0, 1 }); e.undo(); e.redo(); e.setMix (3, 0.4f); e.undo(); return 0; }); editor.refresh(); choose (3); quiet();
    const auto full = now(); const bool redo = engine ([] (mr::Engine& e) { return e.canRedo(); }); editor.pick ("amp.black-panel-85"); check ("no room for the cabinet: the amp does not come alone, and the reason is said", now() == full && toast.text().contains ("No room for this amp and its cabinet"), toast.text()); check ("  nothing was added to undo, and redo is still there", redo && engine ([] (mr::Engine& e) { return e.canRedo(); })); engine ([] (mr::Engine& e) { e.redo(); return 0; }); check ("  redo does what it did", engine ([] (mr::Engine& e) { for (const auto& b : e.state().blocks) if (b.id == 3) return b.mix; return 0.0f; }) == 0.4f);

    // ==== the tempo =======================================================================
    part ("Whose tempo it is");
    quiet(); load (rigOf ("Practice", 96.0, { { "delay.dusk", {} } })); play (0.2); check ("nothing runs: nothing is said", ! hears ("BPM", 600), toast.text());
    engine ([] (mr::Engine& e) { e.looper().perform (mr::Looper::Action::record); return 0; }); play (1.0); engine ([] (mr::Engine& e) { e.looper().perform (mr::Looper::Action::play); return 0; }); play (0.5);
    load (rigOf ("Faster song", 138.0, { { "delay.dusk", {} } })); check ("a loop runs: 96 stays, 138 is offered", hears ("The loop keeps 96 BPM") && action() == "Take 138 after it" && engine ([] (mr::Engine& e) { return e.state().bpm; }) == 96.0, toast.text() + " / " + action()); shot ("tempo-offered");
    { String error; const auto f = home.getChildFile ("Rigs/Faster.mrig"); check ("saved now, the preset keeps its own tempo", p->saveRig (f, error), error); std::string why; const auto r = p->readRig (f.loadFileAsString(), why); check ("  138 in the file, 96 in the ear", r && r->bpm == 138.0 && engine ([] (mr::Engine& e) { return e.state().bpm; }) == 96.0); }
    if (auto* b = button()) b->onClick(); check ("taken: it says when it comes", toast.text().contains ("138 BPM as soon as the loops are cleared"), toast.text()); const auto tempo = [&] { return engine ([] (mr::Engine& e) { return e.state().bpm; }); }; const auto loops = [&] (mr::Looper::Action a) { engine ([a] (mr::Engine& e) { e.looper().perform (a); return 0; }); play (0.3); wait (200); };
    loops (mr::Looper::Action::stopAll); check ("  not yet while the loop only stands still", tempo() == 96.0); loops (mr::Looper::Action::clearAll); check ("  cleared: 138", until ([&] { return tempo() == 138.0; }));
    loops (mr::Looper::Action::record); loops (mr::Looper::Action::play);
    quiet(); load (rigOf ("Slower song", 70.0, { { "delay.dusk", {} } })); check ("not taken", hears ("The loop keeps 138 BPM")); quiet(); loops (mr::Looper::Action::clearAll); check ("  the loop is cleared: offered once more, and nothing changes by itself", hears ("This preset was made at 70 BPM") && action() == "Take 70" && engine ([] (mr::Engine& e) { return e.state().bpm; }) == 138.0, toast.text()); if (auto* b = button()) b->onClick(); check ("  taken at once", engine ([] (mr::Engine& e) { return e.state().bpm; }) == 70.0);
    p->keepTempo = true; wait (200); quiet(); load (rigOf ("Locked", 111.0, { { "delay.dusk", {} } })); check ("the player has locked the tempo: it stays without a word", ! hears ("BPM", 1500) && tempo() == 70.0, toast.text()); p->keepTempo = false; wait (200); quiet();
    { auto& studio = p->studio(); String error; const auto folder = home.getChildFile ("Songs/Test"); check ("a song", studio.create (folder, error), error); studio.edit ([] (song::State& s) { s.tracks[0].notes.is = true; song::NoteTake t; t.notes.push_back ({}); t.notes.back().length = 480000; s.tracks[0].notes.takes.push_back (t); }); studio.play (true); play (0.2);
      if (studio.playing()) { quiet(); load (rigOf ("In a song", 150.0, { { "delay.dusk", {} } })); check ("  while it plays the tempo stays too", hears ("The song keeps 120 BPM") && engine ([] (mr::Engine& e) { return e.state().bpm; }) == 70.0, toast.text()); studio.play (false); play (0.2); } else check ("  it plays", false); }

    // ==== listening to the original =======================================================
    part ("The name, held");
    quiet(); editor.startWith ("Glass Chorus"); editor.stepPreset (1); editor.refresh(); auto& title = *all<TitleButton> (editor)[0]; const auto first = engine ([] (mr::Engine& e) { return e.state().blocks.front(); }); const float other = first.values[0] > 0.0f ? 0.0f : 1.0f;
    engine ([&] (mr::Engine& e) { e.setParameter (first.id, 0, other); e.setMix (first.id, 0.31f); e.undo(); return 0; }); editor.refresh(); const auto mine = now(); check ("there is something to redo", engine ([] (mr::Engine& e) { return e.canRedo(); }));
    check ("held: the original", title.onHold (true) && engine ([] (mr::Engine& e) { return e.state().blocks.front().values[0]; }) == first.values[0]); { MemoryBlock saved; p->getStateInformation (saved); const auto xml = AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize()); check ("  a project that is saved meanwhile holds the player's own", xml != nullptr && ValueTree::fromXml (*xml)["rig"].toString().toStdString() == mine); }
    title.onHold (false); check ("let go: the player's own, and Redo goes on where it was", now() == mine && engine ([] (mr::Engine& e) { return e.canRedo(); })); editor.undo (true); check ("  one step", std::abs (engine ([] (mr::Engine& e) { return e.state().blocks.front().mix; }) - 0.31f) < 1.0e-6f);

    // ==== saving ==========================================================================
    part ("A disk that does not take it");
    {
        const auto f = home.getChildFile ("Rigs/Kept.mrig"); String error; check ("a preset is saved", p->saveRig (f, error), error); const auto before = f.loadFileAsString(); const auto names = engine ([] (mr::Engine& e) { return e.state().name; });
        engine ([&] (mr::Engine& e) { e.setParameter (first.id, 0, first.values[0]); return 0; });
        safefile::onTheWay = [] (const File& x) { const auto s = x.loadFileAsString(); x.replaceWithText (s.dropLastCharacters (s.length() / 3), false, false, "\n"); }; check ("cut short on the way: not taken, and said", ! p->saveRig (f, error) && error.contains ("did not reach the disk whole") && error.contains ("old one is kept"), error); check ("  the old one is as it was", f.loadFileAsString() == before && engine ([] (mr::Engine& e) { return e.state().name; }) == names);
        safefile::onTheWay = [] (const File& x) { MemoryBlock m; x.loadFileAsData (m); m[m.getSize() / 2] = (char) (m[m.getSize() / 2] ^ 1); x.replaceWithData (m.getData(), m.getSize()); }; check ("one bit changed: not taken either", ! p->saveRig (f, error) && f.loadFileAsString() == before, error);
        safefile::onTheWay = {}; check ("  no second file is left behind", f.getParentDirectory().findChildFiles (File::findFiles, false, "*Kept*").size() == 1); check ("  and then it works", p->saveRig (f, error) && f.loadFileAsString() != before, error);
        std::string why; const auto back = p->readRig (f.loadFileAsString(), why); auto now_ = engine ([] (mr::Engine& e) { return e.state(); }); check ("  every value comes back", back && mr::toJson (*back) == mr::toJson (now_));
    }

    // ==== old files =======================================================================
    part ("Values that came later");
    {
        const mr::EffectDef* d = nullptr; size_t at = 0; for (const auto& x : p->registry().all()) for (size_t i = 1; d == nullptr && i < x->info.params.size(); ++i) if (const auto& s = x->info.params[i]; s.before != s.def && ! std::isnan (s.before)) { d = x.get(); at = i; }
        check ("an effect whose recommended value has changed", d != nullptr); mr::RigState r = rigOf ("Old", 120.0, { { d->info.id.c_str(), {} } }); for (size_t i = 0; i < at; ++i) r.blocks[0].values.push_back (d->info.params[i].before);
        const auto f = home.getChildFile ("Rigs/Old.mrig"); f.replaceWithText (String (mr::toJson (r))); String error; check ("an old preset with fewer values", p->loadRig (f, error), error); check ("  sounds as it did, not as recommended today", std::abs (engine ([at] (mr::Engine& e) { return e.state().blocks[0].values[at]; }) - d->info.params[at].before) < 1.0e-6f, String (d->info.id));
        MyStarts kept; kept.all.push_back ({ "Mine", r.blocks[0].values, 0.0f }); check ("a kept sound of an effect", kept.save (d->info)); const auto again_ = MyStarts::of (d->info); check ("  as well", again_.all.size() == 1 && again_.all[0].values.size() == d->info.params.size() && std::abs (again_.all[0].values[at] - d->info.params[at].before) < 1.0e-6f);
    }

    // ==== pedals ==========================================================================
    part ("Pedals and knobs");
    load (rigOf ("Stage", 120.0, { { "drive.moss", {} }, { "delay.dusk", {} } })); quiet(); engine ([] (mr::Engine& e) { e.storeScene (0); e.setEnabled (1, false); e.storeScene (1); e.nameScene (1, "Chorus"); e.recallScene (0); return 0; }); editor.refresh();
    PopupMenu menu; std::vector<mr::Binding> targets; miditargets::fill (editor, menu, targets, 100); std::set<int> kinds; for (const auto& t : targets) kinds.insert ((int) t.target); check ("everything the engine knows can be chosen, the next preset first", kinds.size() == 11 && miditargets::name (editor, targets[0]) == "Next preset" && miditargets::name (editor, targets[1]) == "Previous preset", String ((int) kinds.size()));
    const auto find = [&] (mr::Binding::Target t, int param = 0, mr::BlockId block = 0) { for (const auto& b : targets) if (b.target == t && b.param == param && b.block == block) return b; return mr::Binding(); }; using T = mr::Binding::Target;
    check ("  by names of the screen", miditargets::name (editor, find (T::scene, 1)) == "Scene 2, Chorus" && miditargets::name (editor, find (T::looper, 0)) == "Looper: Main switch" && miditargets::name (editor, find (T::drums, 5)) == "Drums: Fill" && miditargets::name (editor, find (T::tuner)) == "Tuner");
    const auto learn = [&] (const mr::Binding& b, int cc) { p->learnMidi (b); turn (cc, 127); turn (cc, 0); };
    learn (find (T::scene, 1), 80); check ("a pedal recalls a scene", engine ([] (mr::Engine& e) { return e.state().activeScene; }) == 1); check ("    in every preset, and that is said", hears ("CC 80 now controls Scene 2, Chorus in every preset"), toast.text()); engine ([] (mr::Engine& e) { e.recallScene (0); return 0; });
    learn (find (T::enabled, 0, 1), 81); check ("  switches an effect", engine ([] (mr::Engine& e) { return ! e.state().blocks[0].enabled; })); check ("    which the page of the rig confirms", hears ("CC 81 now controls On / off, Ibanez TS808"), toast.text()); turn (81, 127); turn (81, 0); check ("    and back", engine ([] (mr::Engine& e) { return e.state().blocks[0].enabled; }));
    learn (find (T::tempoTap), 82); for (int i = 0; i < 16 && engine ([] (mr::Engine& e) { return e.state().bpm; }) == 120.0; ++i) { wait (200); turn (82, 127); turn (82, 0); } check ("  taps the tempo", engine ([] (mr::Engine& e) { return e.state().bpm; }) != 120.0, String (engine ([] (mr::Engine& e) { return e.state().bpm; })) + " " + String (engine ([] (mr::Engine& e) { String s; for (const auto& b : e.state().bindings) s << b.sourceIndex << ":" << (int) b.target << " "; return s; })));
    engine ([] (mr::Engine& e) { auto g = e.globals(); g.tunerMutes = true; e.setGlobals (g); return 0; }); play (0.3); const float loud = play (0.2); learn (find (T::tuner), 83); play (0.3); check ("  opens the tuner, which is silent", loud > 0.01f && play (0.2) < 1.0e-4f); turn (83, 127); turn (83, 0);
    learn (find (T::looper, 0), 84); play (0.1); check ("  works the looper", engine ([] (mr::Engine& e) { return e.looper().status (0).state; }) == mr::Looper::State::recording); engine ([] (mr::Engine& e) { e.looper().perform (mr::Looper::Action::clearAll); return 0; }); play (0.1);
    {
        MemoryBlock saved; p->getStateInformation (saved); load (rigOf ("Else", 120.0, {})); p->setStateInformation (saved.getData(), (int) saved.getSize()); editor.refresh(); check ("what moves an effect is saved with the rig, the other four are the player's", engine ([] (mr::Engine& e) { return e.state().bindings.size() == 1 && e.state().bindings[0].target == T::enabled; }) && p->pedals().size() == 4); quiet();
        { auto b = find (T::tuner); b.source = mr::Binding::Source::midiCc; b.sourceIndex = 81; miditargets::forget (editor, { p->pedalsFor (T::tuner, 0) }); check ("taken away: said, with a way back", toast.text() == "CC 83 no longer controls Tuner" && action() == "Undo" && p->pedalsFor (T::tuner, 0).empty(), toast.text()); if (auto* x = button()) x->onClick(); check ("  and it is back", p->pedalsFor (T::tuner, 0).size() == 1); quiet();
          b.target = T::tempoTap; const auto said = miditargets::learned (editor, b); check ("a pedal that has work in this preset: that is said too", said.startsWith ("CC 81 now controls Tap tempo, but not in this preset: here it controls On / off, Ibanez TS808"), said); b = find (T::mix, 0, 2); b.source = mr::Binding::Source::midiCc; b.sourceIndex = 82; const auto back = miditargets::learned (editor, b); check ("  and the other way round", back.startsWith ("CC 82 now controls Mix, ") && back.endsWith (". In this preset it no longer does Tap tempo"), back); }
        check ("in a DAW a knob is followed at once", ! engine ([] (mr::Engine& e) { return e.globals().takeover; })); engine ([] (mr::Engine& e) { auto g = e.globals(); g.takeover = true; e.setGlobals (g); e.setParameter (1, 0, e.registry().find ("drive.moss")->info.params[0].max); return 0; });
        const auto value = [&] { return engine ([] (mr::Engine& e) { return e.state().blocks[0].values[0]; }); }; const float top = value(); p->learnMidi (find (T::parameter, 0, 1)); turn (85, 10); turn (85, 20); check ("waiting: a knob below the value moves nothing, and that is explained", value() == top && hears ("CC 85 takes over when it meets"), toast.text());
        editor.showTab (RigEditor::playPlace); wait (100); for (auto* b : all<TextButton> (editor)) if (b->getButtonText() == "Pedals" && b->getName() == "midi" && b->onClick) b->onClick(); wait (150); quiet(); shot ("midi-sheet"); turn (85, 40); turn (85, 127); check ("  where it meets the value it takes over", engine ([] (mr::Engine& e) { return e.waiting().empty(); })); turn (85, 60); check ("  and is followed", value() < top);
        MemoryBlock two; p->getStateInformation (two); engine ([] (mr::Engine& e) { auto g = e.globals(); g.takeover = false; e.setGlobals (g); return 0; }); p->setStateInformation (two.getData(), (int) two.getSize()); check ("the setting is saved", engine ([] (mr::Engine& e) { return e.globals().takeover; }));
        editor.setSize (1040, 660); wait (100); shot ("midi-sheet-1040"); editor.setSize (1440, 860);
    }

    // ==== what it costs ===================================================================
    {
        const auto once = [] (int times, auto&& fn) { std::vector<double> t; for (int i = 0; i < times; ++i) { const double a = Time::getMillisecondCounterHiRes(); fn(); t.push_back (Time::getMillisecondCounterHiRes() - a); } std::sort (t.begin(), t.end()); return t[t.size() / 2]; };
        editor.startWith ("Glass Chorus"); for (int i = 0; i < 120; ++i) engine ([i] (mr::Engine& e) { e.setEnabled (e.state().blocks.front().id, i % 2 != 0); return 0; }); String error; const auto f = home.getChildFile ("Rigs/Timed.mrig");
        std::printf ("\nmedian: a look for troubles %.4f ms, a preset saved and read back %.2f ms, a change that is taken back whole with 100 steps of undo %.2f ms\n", once (200, [&] { engine ([] (mr::Engine& e) { return e.troubles().size(); }); }), once (30, [&] { p->saveRig (f, error); }), once (30, [&] { engine ([] (mr::Engine& e) { return e.attempt ([] { return false; }); }); }));
    }

    std::printf ("\n%d checks, %d failed\n", total, failed); return failed != 0;
}
