// Plays through a set list with the real processor and an audio device that is made up: changes of song
// while a note sounds, songs that cannot be loaded, damaged files, and a device that goes away and comes
// back. Files are written into a folder of the test's own. SetListTest <folder> also saves pictures there.
#include "OwnDocuments.h"
#include "../../Source/plugin/PluginEditor.h"
#include "../../Source/plugin/SetList.h"
#include <cstdio>

namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }
using namespace juce;
AudioProcessor* JUCE_CALLTYPE createPluginFilter();
static int total = 0, failed = 0;
static void check (const char* name, bool ok, const String& detail = {}) { ++total; failed += ! ok; std::printf ("%s  %s   %s\n", ok ? "ok  " : "FAIL", name, detail.toRawUTF8()); std::fflush (stdout); }

// A device without hardware: it calls when it is told to.
struct MadeUp : AudioIODevice
{
    double fs; int block; bool open_ = false, playing_ = false; MadeUp (double r, int b) : AudioIODevice ("Made up", "Test"), fs (r), block (b) {}
    StringArray getOutputChannelNames() override { return { "L", "R" }; } StringArray getInputChannelNames() override { return { "1", "2" }; } Array<double> getAvailableSampleRates() override { return { fs }; } Array<int> getAvailableBufferSizes() override { return { block }; } int getDefaultBufferSize() override { return block; }
    String open (const BigInteger&, const BigInteger&, double, int) override { open_ = true; return {}; } void close() override { open_ = false; } bool isOpen() override { return open_; } void start (AudioIODeviceCallback*) override { playing_ = true; } void stop() override { playing_ = false; } bool isPlaying() override { return playing_; } String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return block; } double getCurrentSampleRate() override { return fs; } int getCurrentBitDepth() override { return 24; } BigInteger getActiveOutputChannels() const override { BigInteger b; b.setRange (0, 2, true); return b; } BigInteger getActiveInputChannels() const override { return getActiveOutputChannels(); } int getOutputLatencyInSamples() override { return 0; } int getInputLatencyInSamples() override { return 0; }
};
struct Stage
{
    AudioProcessorPlayer player; std::unique_ptr<MadeUp> device; int64 at = 0; bool note = true; double hz = 110.0; float hand = 0.0f;
    void plug (double fs, int block) { device = std::make_unique<MadeUp> (fs, block); player.audioDeviceAboutToStart (device.get()); }
    void pull() { player.audioDeviceStopped(); device = nullptr; }
    std::vector<float> play (double seconds)
    {
        std::vector<float> all; const int n = device->block; AudioBuffer<float> in (2, n), out (2, n);
        for (int k = 0; k < (int) (seconds * device->fs / n); ++k)
        {
            in.clear(); for (int i = 0; i < n; ++i) in.setSample (0, i, 0.2f * (hand += ((note ? 1.0f : 0.0f) - hand) * 0.0008f) * (float) std::sin (MathConstants<double>::twoPi * hz * (double) (at + i) / device->fs)); at += n; out.clear();
            const float* ins[] { in.getReadPointer (0), in.getReadPointer (1) }; float* outs[] { out.getWritePointer (0), out.getWritePointer (1) }; player.audioDeviceIOCallbackWithContext (ins, 2, outs, 2, n, {}); all.insert (all.end(), outs[0], outs[0] + n);
        }
        return all;
    }
};
static double rms (const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += v[i] * v[i]; return std::sqrt (s / (double) jmax ((size_t) 1, b - a)); }
static float step (const std::vector<float>& v) { float m = 0; for (size_t i = 1; i < v.size(); ++i) m = jmax (m, std::abs (v[i] - v[i - 1])); return m; }
static float peak (const std::vector<float>& v) { float m = 0; for (float x : v) m = jmax (m, std::abs (x)); return m; }
static std::vector<float> join (std::vector<float> a, const std::vector<float>& b) { a.insert (a.end(), b.begin(), b.end()); return a; }

int main (int argc, char** argv)
{
    const OwnDocuments documents;
    ScopedJuceInitialiser_GUI gui; const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("modular-rig-set-list-test"); folder.deleteRecursively(); folder.createDirectory(); setlist::testFolder = folder;
    std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter())); auto& reg = p->registry(); String error;
    p->setInputPreset (mr::InputPreset::guitar); { auto c = p->inputs(); c.instrumentGate.on = false; p->setInputs (c); }
    std::string delay; for (const auto& d : reg.all()) if (delay.empty() && d->info.id.rfind ("delay.", 0) == 0) delay = d->info.id;
    // Three presets: dry, with an echo and two scenes, dry again and 6 dB down.
    const auto make = [&] (const char* name, bool echo, float db) { p->loadStarter (0); p->edit ([&] (mr::Engine& e) { mr::RigState r; r.rows[0].source = mr::RowSource::guitarStereo; r.rows[0].sink = mr::RowSink::main; r.rows[0].outputDb = db; e.load (r); if (echo) { const auto id = e.addBlock (delay, { 0, 2 }); e.setMix (id, 0.5f); e.storeScene (0); e.setLevel (id, -9.0f); e.storeScene (2); e.recallScene (0); } }); const auto f = folder.getChildFile (String (name) + ".mrig"); check (name, p->saveRig (f, error), error); return f; };
    const auto dry = make ("Dry", false, 0.0f), echo = make ("Echo", true, 0.0f), low = make ("Low", false, -6.0f); const auto bad = folder.getChildFile ("Bad.mrig"); bad.replaceWithText ("{ \"format\": 2, \"blo");
    const auto song = [] (const char* t, const File& f, double bpm = 0.0, int scene = -1, const char* notes = "") { setlist::Song s; s.title = t; s.source = f.getFullPathName(); s.bpm = bpm; s.scene = scene; s.notes = notes; return s; };

    // --- the file ---
    const auto file = setlist::fileFor(), good = folder.getChildFile ("Set list (last good).json"); setlist::List l, back; using setlist::Came;
    check ("no file: nothing to read", setlist::read (file, back) == Came::nothing); l.songs = { song ("One", dry, 92.5, 1, "Capo 2") }; check ("list is written", setlist::write (file, l, error), error); check ("and comes back whole", setlist::read (file, back) == Came::whole && back == l);
    auto two = l; two.songs.push_back (song ("Two", echo)); setlist::write (file, two, error); check ("the one before is kept beside it", setlist::read (good, back) == Came::whole && back == l);
    file.replaceWithText (file.loadFileAsString().dropLastCharacters (30)); check ("a cut file gives way to the last good one", setlist::read (file, back) == Came::fromBackup && back == l && setlist::read (file, back) == Came::whole); check ("the damaged one is kept", folder.getChildFile ("Set list (damaged).json").existsAsFile());
    file.moveFileTo (folder.getChildFile ("Set list.json.new")); check ("broken off between the renames: nothing lost", setlist::read (file, back) == Came::whole && back == l);
    file.replaceWithText ("x"); good.replaceWithText (""); check ("both damaged: said, not hidden", setlist::read (file, back) == Came::lost); folder.getChildFile ("Set list (damaged).json").deleteFile(); good.deleteFile(); file.deleteFile();

    // --- the songs ---
    auto set = setlist::playerFor (*p); check ("one player for one processor", set == setlist::playerFor (*p));
    set->change ([&] (setlist::List& x) { x.songs = { song ("One", dry, 100.0), song ("Two", echo, 90.0, 2, "Capo 2"), song ("Three", low), song ("Broken", bad), song ("Gone", folder.getChildFile ("Gone.mrig")) }; });
    Stage s; s.player.setProcessor (p.get()); s.plug (48000.0, 256); const auto bpm = [&] { return p->edit ([] (mr::Engine& e) { return e.state().bpm; }); }; const auto name = [&] { return p->edit ([] (mr::Engine& e) { return e.state().name; }); }; const auto clean = [&] { p->edit ([] (mr::Engine& e) { e.collectGarbage(); }); };
    check ("the first song is prepared", set->ready()); check ("next takes it", set->next() && name() == "Dry" && bpm() == 100.0); s.play (1.0); clean();
    const auto a = s.play (0.5); check ("it sounds", rms (a, 0, a.size()) > 0.03, String (rms (a, 0, a.size()), 4)); const float natural = step (a); check ("the next one is prepared", set->ready());
    check ("next: tempo and scene as written", set->next() && bpm() == 90.0 && p->edit ([] (mr::Engine& e) { return e.state().activeScene == 2 && e.state().blocks.size() == 1 && e.state().blocks[0].levelDb == -9.0f; })); auto change = s.play (0.5); auto whole = join (a, change);
    check ("no click at the change", step (whole) < 1.5f * natural, "largest step " + String (step (whole), 5) + ", before " + String (natural, 5)); float least = 1e9f; for (size_t i = a.size() - 4800; i + 960 < whole.size(); i += 480) least = jmin (least, (float) rms (whole, i, i + 960)); check ("no gap", least > 0.25 * rms (a, 0, a.size()), "quietest 20 ms " + String (least, 4)); check ("no jump up", peak (whole) < 1.6f * peak (a), String (peak (whole), 3) + " / " + String (peak (a), 3));
    // Echoes: play into the delay, stop the note, change, and listen to what is left.
    set->go (1); p->edit ([] (mr::Engine& e) { e.recallScene (0); }); s.note = true; s.play (1.5); s.note = false; s.play (0.2); check ("third song", set->next() && name() == "Low"); auto tail = s.play (1.5); clean(); check ("echoes of the old song ring out", rms (tail, 4800, tail.size()) > 1e-4, "rms " + String (rms (tail, 4800, tail.size()), 5)); check ("and end without a click", step (tail) < 1.5f * natural, String (step (tail), 5)); s.note = true; s.play (0.3);
    // --- what cannot be loaded ---
    check ("trouble with the next song is known before", set->trouble().isNotEmpty() && ! set->ready(), set->trouble()); set->said(); const auto before = s.play (0.3); check ("a damaged preset leaves the old one", ! set->next() && name() == "Low" && set->list().at == 2); const auto text = set->said(); check ("with a message", text.contains ("plays on"), text); const auto after = s.play (0.3); check ("which plays on", std::abs (rms (after, 0, after.size()) / rms (before, 0, before.size()) - 1.0) < 0.05); check ("a missing file as well", ! set->go (4) && name() == "Low", set->said());
    // --- MIDI, keys ---
    const auto send = [&] (std::initializer_list<uint8> m) { set->midi (m.begin(), (int) m.size()); }; send ({ 0xc0, 0 }); set->tick(); check ("program change 1 takes the first song", name() == "Dry" && set->list().at == 0); send ({ 0xc0, 99 }); set->tick(); check ("a number without a song changes nothing", name() == "Dry", set->said());
    set->learn (setlist::Player::Pedal::next); send ({ 0xb0, 64, 127 }); set->tick(); send ({ 0xb0, 64, 0 }); check ("a pedal is learned", set->pedal (setlist::Player::Pedal::next) == 64 && set->list().at == 0, set->said()); send ({ 0xb0, 64, 127 }); send ({ 0xb0, 64, 127 }); set->tick(); check ("and one press is one song", set->list().at == 1); send ({ 0xb0, 64, 0 });
    check ("Page Up goes back", setlist::key (*p, KeyPress (KeyPress::pageUpKey)) && set->list().at == 0); check ("before the first there is none", ! set->previous(), set->said());
    p->edit ([] (mr::Engine& e) { e.undo(); }); check ("a change of song can be undone in the rig", name() == "Echo"); set->go (0);
    // --- a pedal of the player for the next preset goes through the songs, and the pedals of the set list are left as they are ---
    {
        const auto press = [&] (int cc) { for (const int v : { 127, 0 }) { AudioBuffer<float> b (2, 256); b.clear(); MidiBuffer m; m.addEvent (MidiMessage::controllerEvent (1, cc, v), 0); p->processBlock (b, m); struct Once final : Timer { int done = 0; void timerCallback() override { ++done; } } once; once.startTimer (45); while (once.done < 2) if (! juce::detail::dispatchNextMessageOnSystemQueue (true)) Thread::sleep (1); } };
        mr::Binding b; b.target = mr::Binding::Target::preset; b.param = 1; p->learnMidi (b); press (20); check ("Next preset is taught: the song stays", ! p->learning() && set->list().at == 0); b.param = 0; p->learnMidi (b); press (21); press (20); check ("  pressed: the next song", set->list().at == 1 && name() == "Echo"); press (21); check ("  Previous preset: the song before", set->list().at == 0 && name() == "Dry"); press (21); check ("  before the first there is none", set->list().at == 0, set->said());
        check ("  the pedals of the set list have a file of their own", set->pedal (setlist::Player::Pedal::next) == 64 && folder.getChildFile ("Set list pedals.json").existsAsFile() && folder.getChildFile ("Pedals.json").existsAsFile() && set->takes (64) && ! set->takes (20));
    }
    // --- undo, saving ---
    set->change ([] (setlist::List& x) { x.songs.erase (x.songs.begin() + 2); }); check ("a removed song is gone from the file", setlist::read (file, back) == Came::whole && back.songs.size() == 4); set->undo(); check ("and undo brings it back, there too", set->list().songs.size() == 5 && setlist::read (file, back) == Came::whole && back.songs.size() == 5 && back.at == 0);
    // --- a session ---
    const auto session = folder.getChildFile ("Friday"); p->edit ([] (mr::Engine& e) { e.drums().selectPattern (3, true); }); check ("a session is kept", p->keepSession (session, error), error); set->change ([&] (setlist::List& x) { x.songs.push_back (song ("Friday", session, 77.0)); }); p->edit ([] (mr::Engine& e) { e.drums().selectPattern (1, true); }); check ("and taken as a song", set->go (5) && bpm() == 77.0 && p->edit ([] (mr::Engine& e) { return e.drums().selectedPattern(); }) == 3, set->said());
    set->go (0); set->said();

    // --- the device goes away and comes back ---
    p->edit ([] (mr::Engine& e) { e.drums().start(); auto g = e.globals(); g.tunerMutes = false; e.setGlobals (g); e.setTunerActive (true); }); s.play (1.0); clean(); s.play (0.5); clean(); const auto t0 = p->edit ([] (mr::Engine& e) { return e.tuner(); }); const auto running = [&] { return p->edit ([] (mr::Engine& e) { return e.drums().status().running; }); }; const bool ran = running(); const int pattern = p->edit ([] (mr::Engine& e) { return e.drums().selectedPattern(); });
    set->next(); check ("drums play through a change of song", ran && running()); set->go (0); s.play (0.3); s.pull(); check ("device gone: rig and song stay", name() == "Dry" && set->list().at == 0); check ("a change of song without a device", set->next() && name() == "Echo"); set->go (0);
    s.plug (44100.0, 480); const auto again = s.play (1.0); clean(); s.play (0.5); clean(); const auto t1 = p->edit ([] (mr::Engine& e) { return e.tuner(); }); check ("device back at another rate: it sounds", rms (again, 22050, again.size()) > 0.03 && peak (again) <= 1.0f, String (rms (again, 22050, again.size()), 4));
    check ("the tuner is still on and reads the same", t0.valid && t1.valid && t0.midiNote == t1.midiNote && std::abs (t0.cents - t1.cents) < 3.0f, String (t0.hz, 2) + " / " + String (t1.hz, 2) + " Hz"); check ("the drums keep pattern and tempo", p->edit ([] (mr::Engine& e) { return e.drums().selectedPattern(); }) == pattern && bpm() == 100.0, String (bpm(), 2) + " BPM"); check ("the drums still run", running());

    // --- the page ---
    if (argc > 1)
    {
        std::unique_ptr<AudioProcessorEditor> ed (p->createEditor()); auto* rig = dynamic_cast<RigEditor*> (ed.get()); const File out (String::fromUTF8 (argv[1])); out.createDirectory();
        const auto shot = [&] (Component& c, const char* n) { const auto f = out.getChildFile (n); f.deleteFile(); FileOutputStream o (f); Image im (Image::RGB, c.getWidth(), c.getHeight(), true); { Graphics g (im); g.fillAll (Colours::black); g.drawImageAt (c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f), 0, 0); } PNGImageFormat().writeImageToStream (im, o); };
        auto page = makeStagePanel (*rig); page->setBounds (0, 0, 1240, 720); page->setVisible (true); set->go (1); rig->refresh(); for (int i = 0; i < 40; ++i) page->tick(); shot (*page, "stage.png");
        auto sheet = makeSetListPanel (*rig, [] {}); sheet->setBounds (0, 0, 1240, 720); sheet->open(); sheet->tick(); shot (*sheet, "sheet.png"); check ("pictures", out.getChildFile ("stage.png").getSize() > 1000);
        sheet = nullptr; page = nullptr; ed = nullptr;
    }
    s.pull(); s.player.setProcessor (nullptr); set = nullptr; p = nullptr; folder.deleteRecursively(); std::printf ("\n%d of %d passed\n", total - failed, total); return failed != 0;
}
