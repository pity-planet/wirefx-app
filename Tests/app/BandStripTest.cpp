// The line at the foot of the window: the drums and a click, the loops, a file or a song, and the recording, from every page.
// Presses its keys and compares with what the engine does; looks where it stands, when it comes and that nothing lies under it.
// No device and no window; files go into a folder of the test's own.  BandStripTest <folder> saves pictures.
#include "OwnDocuments.h"
#include "../../Source/plugin/PluginEditor.h"
#include "../../Source/plugin/panels/BandStrip.h"
#include <cstdio>

using namespace juce;
AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }
using L = mr::Looper;
using S = L::State;
using E = RigEditor;

namespace
{
int total = 0, failed = 0;
void check (const String& name, bool ok, const String& detail = {}) { ++total; failed += ! ok; std::printf ("%s  %s   %s\n", ok ? "ok  " : "FAIL", name.toRawUTF8(), detail.toRawUTF8()); std::fflush (stdout); }
template <typename T> T* search (Component& c) { for (auto* k : c.getChildren()) { if (auto* t = dynamic_cast<T*> (k)) return t; if (auto* t = search<T> (*k)) return t; } return nullptr; }
Component* titled (Component& c, const String& t) { for (auto* k : c.getChildren()) if (k->getTitle() == t) return k; return nullptr; }
File wav (const File& f, double seconds, double hz) { std::unique_ptr<OutputStream> o (f.createOutputStream()); auto w = WavAudioFormat().createWriterFor (o, AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (1).withBitsPerSample (16)); AudioBuffer<float> b (1, (int) (48000.0 * seconds)); for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.2f * (float) std::sin (MathConstants<double>::twoPi * hz * i / 48000.0)); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); return f; }

// The window, played in time: the blocks come as from a device, and the timers of the window run beside them.
struct Room
{
    std::unique_ptr<RigProcessor> p; std::unique_ptr<RigEditor> e; AudioBuffer<float> buffer { 2, 256 }; MidiBuffer midi; int64 at = 0; float loud = 0.0f; double hz = 0.0;
    Room (int w, int h) { p.reset (dynamic_cast<RigProcessor*> (createPluginFilter())); p->setPlayConfigDetails (2, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); p->loadStarter (2); e = std::make_unique<RigEditor> (*p); e->setSize (w, h); e->setVisible (true); play (0.2); }
    ~Room() { e = nullptr; p = nullptr; }
    void play (double seconds)
    {
        const auto t0 = Time::getMillisecondCounterHiRes(); loud = 0.0f;
        for (int k = 0; (double) k * 256.0 / 48.0 < seconds * 1000.0; ++k) { while (Time::getMillisecondCounterHiRes() - t0 < (double) k * 256.0 / 48.0) if (! detail::dispatchNextMessageOnSystemQueue (true)) Thread::sleep (1); for (int i = 0; i < 256; ++i, ++at) for (int c = 0; c < 2; ++c) buffer.setSample (c, i, hz > 0.0 ? 0.2f * (float) std::sin (MathConstants<double>::twoPi * hz * (double) at / 48000.0) : 0.0f); p->processBlock (buffer, midi); loud = jmax (loud, buffer.getMagnitude (0, 256)); }
    }
    void silence (double seconds) { const auto end = Time::getMillisecondCounterHiRes() + seconds * 1000.0; while (Time::getMillisecondCounterHiRes() < end) if (! detail::dispatchNextMessageOnSystemQueue (true)) Thread::sleep (1); }
    bool until (const std::function<bool()>& ok, double seconds = 6.0) { for (double t = 0.0; t < seconds; t += 0.05) { if (ok()) return true; play (0.05); } return ok(); }
    BandStrip& band() { return *search<BandStrip> (*e); }
    Button& key (const String& t) { if (auto* b = dynamic_cast<Button*> (titled (band(), t))) return *b; std::printf ("no key %s\n", t.toRawUTF8()); std::exit (2); }
    void press (const String& t) { key (t).onClick(); play (0.08); }
    mr::DrumStatus drums() { return p->edit ([] (mr::Engine& x) { return x.drums().status(); }); }
    mr::DrumMachine::Mode mode() { return p->edit ([] (mr::Engine& x) { return x.drums().mode(); }); }
    S loop (int t) { return p->edit ([t] (mr::Engine& x) { return x.looper().status (t).state; }); }
    uint32_t hits() { return p->edit ([] (mr::Engine& x) { uint32_t n = 0; for (int i = 0; i < mr::kNumDrumSounds; ++i) n += x.drums().hitCount (i); return n; }); }
    void quiet() { p->edit ([] (mr::Engine& x) { x.drums().stop(); x.looper().perform (L::Action::clearAll); }); p->recorder.setPlaying (false); play (0.3); }
};
const char* const kNames[] { "Rig", "Loop", "Drums", "Play", "Record", "Settings" };
} // namespace

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui; const OwnDocuments documents; RigProcessor::libraryAtStart = false; BandStrip::patience = 10; const auto root = documents.folder.getChildFile ("Band"); root.createDirectory();
    Room r (1440, 860); auto& ed = *r.e; auto& band = r.band(); auto& rec = r.p->recorder; ed.page (E::recordPlace).getProperties().set ("recordings", root.getChildFile ("Takes").getFullPathName()); root.getChildFile ("Takes").createDirectory(); using Mode = mr::DrumMachine::Mode;
    const auto shot = [&] (const String& name) { if (argc < 2) return; r.play (0.2); for (int i = 0; i < 4; ++i) { ed.createComponentSnapshot (ed.getLocalBounds(), true, 0.25f); r.play (0.05); } const auto o = File::getCurrentWorkingDirectory().getChildFile (String (argv[1])).getChildFile (name + ".png"); o.getParentDirectory().createDirectory(); o.deleteFile(); if (auto s = o.createOutputStream()) PNGImageFormat().writeImageToStream (ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f), *s); };
    const auto go = [&] (int place) { ed.showTab (place); r.play (0.15); };

    std::printf ("\nwhere it stands\n");
    for (int place = 0; place < 6; ++place) { go (place); const bool there = place != E::rigPlace && place != E::settingsPlace; check (String (kNames[place]) + (there ? ": it is there, above the line of help" : ": nothing runs, so the page keeps its height"), band.isVisible() == there && (! there || (band.getHeight() == 44 && band.getBottom() == ed.getHeight() - 30))); }
    ed.setSize (1440, 960); go (E::rigPlace); check ("a high window has room for it beside the rig as well", band.isVisible()); ed.setSize (1440, 860); r.play (0.2); check ("  a lower one has not", ! band.isVisible());

    std::printf ("\ndrums\n"); go (E::playPlace);
    r.press ("Drums on or off"); check ("the key starts the drums", r.drums().running && r.mode() == Mode::pattern); const auto before = r.hits(); r.play (1.2); check ("  and they are heard", r.hits() > before && r.loud > 0.01f, String (r.loud, 3)); shot ("play-drums");
    std::vector<Rectangle<int>> top; const auto line = [&] { std::vector<Rectangle<int>> v; for (auto* c : ed.getChildren()) if (c->isVisible() && c->getY() < 60 && c->getBottom() <= 60) v.push_back (c->getBounds()); return v; };
    go (E::rigPlace); check ("on the rig the line comes while they run", band.isVisible()); top = line(); shot ("rig-drums"); r.press ("Drums on or off"); check ("a press ends them, after their ending", r.until ([&] { return ! r.drums().running; }, 9.0)); check ("  and the line leaves", r.until ([&] { return ! band.isVisible(); })); check ("nothing in the line at the top has moved for it", line() == top);
    go (E::playPlace); r.press ("Drums on or off"); r.press ("Drums on or off"); r.press ("Drums on or off"); check ("pressed once more they stop at once", ! r.drums().running);

    std::printf ("\na click without drums\n");
    const auto hits = r.hits(); r.press ("Click"); r.play (1.2); check ("Click: a plain click runs, without a pattern", r.drums().running && r.drums().pattern == -1 && r.mode() == Mode::metronome); check ("  it is heard, and no drum is", r.loud > 0.01f && r.hits() == hits, String (r.loud, 3)); check ("  its key is lit", r.key ("Click").getToggleState()); shot ("play-click");
    r.press ("Click"); check ("pressed again it is over", ! r.drums().running && ! r.key ("Click").getToggleState()); check ("  and the drums are the drums again", r.until ([&] { return r.mode() == Mode::pattern; })); band.space(); r.play (0.1); check ("Space brings back what was heard last", r.drums().running && r.mode() == Mode::metronome); band.space(); r.play (0.1); check ("  and stops it", ! r.drums().running);
    r.press ("Click"); r.press ("Drums on or off"); check ("the drums take over from it, on the bar", r.until ([&] { return r.drums().running && r.drums().pattern >= 0; }) && ! r.key ("Click").getToggleState()); r.press ("Click"); check ("  and it from them", r.until ([&] { return r.drums().running && r.drums().pattern == -1; })); r.press ("Click"); r.press ("Drums on or off"); r.quiet(); band.space(); r.play (0.1); check ("after the drums Space starts the drums", r.drums().running && r.mode() == Mode::pattern); r.quiet();

    std::printf ("\nloops\n"); r.hz = 220.0; r.press ("All loops on or off"); check ("without a loop the key says what to do", ed.said().startsWith ("There is no loop yet"), ed.said());
    r.press ("Loop 2"); check ("a press on a number records that loop, from the page Play", r.loop (1) == S::recording && r.loop (0) == S::empty); r.play (0.8); shot ("play-loop-records"); r.press ("Loop 2"); check ("  the next one closes it", r.loop (1) == S::playing); r.press ("Loop 2"); check ("  another one plays over it", r.loop (1) == S::overdubbing); r.press ("Loop 2"); check ("  and it goes on", r.loop (1) == S::playing); r.hz = 0.0;
    r.press ("All loops on or off"); check ("the key stops all", r.until ([&] { return r.loop (1) == S::stopped; })); r.press ("All loops on or off"); check ("  and plays all", r.until ([&] { return r.loop (1) == S::playing; })); go (E::settingsPlace); check ("in the settings it can still be stopped", band.isVisible()); go (E::playPlace);
    r.key ("Open the loops").onClick(); check ("the word opens the page", ed.place() == E::loopPlace); r.play (0.1); shot ("loop"); go (E::playPlace);

    std::printf ("\na file to play along to\n"); r.key ("Play along").onClick(); check ("nothing is loaded: the key opens the page Record", ed.place() == E::recordPlace); go (E::playPlace); check ("  and there is no line to press", ! titled (band, "Position")->isVisible());
    { String error; const auto f = wav (root.getChildFile ("Slow blues in A.wav"), 20.0, 330.0); check ("a file is loaded", rec.loadFile (f, error), error); } rec.setPlaying (false); r.play (0.2); r.press ("Play along"); r.play (0.4); check ("the key plays it", rec.playing() && rec.position() > 0.2, String (rec.position(), 2)); auto& pos = *titled (band, "Position"); check ("  the line is there", pos.isVisible());
    const auto hit = [&] (float x) { const Point<float> at ((float) pos.getWidth() * x, 7.0f); pos.mouseDown (MouseEvent (Desktop::getInstance().getMainMouseSource(), at, ModifierKeys (ModifierKeys::leftButtonModifier), 1.0f, 0, 0, 0, 0, &pos, &pos, Time::getCurrentTime(), at, Time::getCurrentTime(), 1, false)); r.play (0.15); }; hit (0.5f); check ("  a press on it goes there", std::abs (rec.position() - 10.0) < 0.6, String (rec.position(), 2)); shot ("play-all");
    r.press ("Play along"); const double held = rec.position(); r.play (0.3); check ("a second press pauses it", ! rec.playing() && std::abs (rec.position() - held) < 0.05); r.press ("Play along"); check ("  the next one goes on from there", rec.playing() && rec.position() >= held); r.press ("Play along");

    std::printf ("\nrecording\n"); const auto takes = [&] { return root.getChildFile ("Takes").findChildFiles (File::findFiles, false, "*.wav").size(); }; go (E::drumPlace);
    r.press ("Record or stop"); check ("the red key records, from the page Drums", rec.recording()); r.play (1.2); shot ("drums-records"); go (E::rigPlace); check ("  the rig shows it", band.isVisible()); r.press ("Record or stop"); check ("  and it ends there, and is kept", ! rec.recording() && takes() == 1 && ed.said().startsWith ("Recording saved"), String (takes()) + " " + ed.said());

    std::printf ("\nthe song of the studio\n");
    { auto& t = r.p->studio(); t.prepare (48000.0); String error; const auto home = root.getChildFile ("Late Evening"); check ("a song", t.create (home, error), error); song::Audio a; Tracks::bring (wav (root.getChildFile ("Bass.wav"), 12.0, 110.0), home, 48000.0, a, error); t.place (a, 0, 0); r.play (0.3); go (E::playPlace);
      r.p->along.play (true); r.play (0.4); check ("while it plays it stands in the line", t.playing() && r.key ("Play along").getTooltip() == "Pause Late Evening", r.key ("Play along").getTooltip()); hit (0.25f); check ("  a press on the line goes there", std::abs ((double) t.position() / 48000.0 - 3.0) < 0.6, String ((double) t.position() / 48000.0, 2)); shot ("play-song"); r.press ("Play along"); check ("  the key stops it", ! t.playing()); r.press ("Play along"); check ("  and plays it, not the file", t.playing() && ! rec.playing()); r.press ("Play along"); }

    std::printf ("\nwithout sound\n"); r.quiet(); go (E::playPlace); r.silence (0.6); const auto dumb = [&] (const String& k) { ed.message ({}); r.key (k).onClick(); const auto s = ed.said(); r.silence (0.1); return s.startsWith ("No sound is running"); };
    for (const char* k : { "Drums on or off", "Click", "Loop 1", "Play along", "Record or stop" }) check (String (k) + ": it says that no sound is running", dumb (k), ed.said()); r.play (0.6); check ("  and nothing begins by itself when it comes back", ! r.drums().running && r.loop (0) == S::empty && ! rec.playing() && ! rec.recording() && ! r.p->studio().playing() && takes() == 1);

    std::printf ("\nlocked\n"); ed.lock (true); r.play (0.1); check ("the line stays", band.isVisible()); r.press ("Drums on or off"); check ("  and works, because that is playing", r.drums().running); r.key ("Open the drums").onClick(); check ("  its words open nothing", ed.place() == E::playPlace && ed.locked()); shot ("locked"); r.quiet(); ed.lock (false);

    std::printf ("\na small window\n"); ed.setSize (1040, 660); for (const int place : { E::playPlace, E::loopPlace, E::drumPlace, E::recordPlace, E::rigPlace }) { go (place); r.until ([&] { return ! band.isVisible(); }, 1.0); check (String (kNames[place]) + ": the page has all of it", ! band.isVisible()); }
    r.p->edit ([] (mr::Engine& x) { x.drums().start(); }); r.play (0.3); go (E::playPlace); check ("the drums run: the line comes on Play", band.isVisible()); shot ("small-play"); go (E::rigPlace); check ("  and on the rig", band.isVisible()); shot ("small-rig"); go (E::loopPlace); check ("  and on Loop", band.isVisible()); shot ("small-loop"); go (E::drumPlace); check ("  not on Drums, which has the key itself", ! band.isVisible()); go (E::playPlace); r.press ("Click"); go (E::drumPlace); check ("the click has its only key there: on Drums as well", band.isVisible()); shot ("small-drums");
    // Too low for it: the page keeps what it has, and a lamp at the place says what runs there.
    const auto lamps = [&] { return dynamic_cast<theme::Segments*> (titled (ed, "Places"))->lamps(); }; go (E::settingsPlace); check ("the settings need all of a small window: a lamp at Drums instead", ! band.isVisible() && lamps() == 1 << 3, String (lamps())); go (E::playPlace); check ("  none where the line stands", band.isVisible() && lamps() == 0); ed.showKeys (true); r.play (0.2); check ("with the keys open it is a lamp as well", ! band.isVisible() && lamps() == 1 << 3); shot ("small-keys"); go (E::drumPlace); check ("  not at the page that is open", lamps() == 0); ed.showKeys (false); r.quiet(); r.play (0.3); go (E::rigPlace); check ("  and none when nothing runs", lamps() == 0);

    // Whatever is open: nothing lies under it, and every word on it is whole.
    {
        rec.setPlaying (true); r.p->edit ([] (mr::Engine& x) { x.drums().start(); }); r.play (0.2); StringArray over, cut; int views = 0;
        for (const auto& [w, h] : { std::pair (1040, 660), std::pair (1100, 720), std::pair (1280, 800), std::pair (1440, 860), std::pair (2600, 1700) }) for (const bool keys : { false, true }) for (int place = 0; place < 6; ++place) for (const bool strip : { false, true })
        {
            if (keys && place == E::settingsPlace) continue; ed.setSize (w, h); ed.showTab (place); ed.showKeys (keys); ed.showLevel (strip); r.play (0.04); ++views; const auto where = String (w) + " " + kNames[place] + (keys ? ", keys" : "") + (strip ? ", strip" : ""); const bool room = h - ed.dock() >= (place == E::settingsPlace ? BandStrip::kRoom : BandStrip::kLeast); if (band.isVisible() != (room && (place != E::recordPlace || h - ed.dock() >= BandStrip::kRoom || r.drums().running))) over.add (where + (room ? ": not there" : ": there without room")); if (! band.isVisible()) continue;
            // Of the chosen effect only the light goes on below the line, as below the line of help.
            const auto surface = [] (Component* c) { auto* d = dynamic_cast<BlockPanel*> (c); return d != nullptr ? d->beyond.subtractedFrom (d->getBounds()) : c->getBounds(); };
            for (auto* c : ed.getChildren()) if (c != &band && c->isVisible() && c->getHeight() > 0 && dynamic_cast<ResizableCornerComponent*> (c) == nullptr && dynamic_cast<TooltipWindow*> (c) == nullptr && surface (c).intersects (band.getBounds())) over.add (where + ": " + (c->getTitle().isNotEmpty() ? c->getTitle() : c->getName().isNotEmpty() ? c->getName() : String (typeid (*c).name())));
            if (band.getBottom() > h - 30 || ! ed.getLocalBounds().contains (band.getBounds())) over.add (where + ": over the line of help"); std::vector<Component*> all; for (auto* c : band.getChildren()) if (c->isVisible() && c->getTitle() != "Position") all.push_back (c); for (size_t i = 0; i < all.size(); ++i) { if (! band.getLocalBounds().contains (all[i]->getBounds()) || all[i]->getWidth() < 26) cut.add (where + ": " + all[i]->getTitle()); for (size_t k = i + 1; k < all.size(); ++k) if (all[i]->getBounds().intersects (all[k]->getBounds())) cut.add (where + ": " + all[i]->getTitle() + " over " + all[k]->getTitle()); }
        }
        check ("nothing lies over it or under it, in " + String (views) + " views", over.isEmpty(), over.joinIntoString ("; ").substring (0, 500)); check ("  and its parts have room", cut.isEmpty(), cut.joinIntoString ("; ").substring (0, 500));
    }
    std::printf ("\n%d of %d passed\n", total - failed, total); return failed != 0;
}
