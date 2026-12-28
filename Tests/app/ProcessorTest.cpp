// Plays every starter rig through the plug-in's processor and checks its files.
#include "../../Source/plugin/PluginProcessor.h"
#include "../../Source/plugin/SetList.h"
#include "OwnDocuments.h"
#include <iostream>

using namespace juce;
AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }
// The timer of the processor gets its turns, however busy the computer is: this one is slower, and JUCE calls the most overdue first.
static void turns (int ms = 0)
{
    struct Once final : Timer { int done = 0; void timerCallback() override { ++done; } } once; once.startTimer (45); const auto end = Time::getMillisecondCounter() + (uint32) ms;
    while (once.done < 2 || Time::getMillisecondCounter() < end) if (! juce::detail::dispatchNextMessageOnSystemQueue (true)) Thread::sleep (1);
}

static int failed = 0, total = 0;
static void check (const String& name, bool ok, const String& detail = {}) { ++total; failed += ok ? 0 : 1; std::cout << (ok ? "ok    " : "FAIL  ") << name.toRawUTF8() << "   " << detail.toRawUTF8() << std::endl; }

struct Played { float peak = 0, rms = 0; bool finite = true; double load = 0; };
static Played play (RigProcessor& p, double fs, int block, double seconds)
{
    AudioBuffer<float> b (2, block); MidiBuffer midi; Played r; double sum = 0; int64 n = 0, counted = 0; double busy = 0;
    for (int k = 0; k < (int) (seconds * fs / block); ++k)
    {
        // A plucked note every half second: strong attack, falling level.
        for (int i = 0; i < block; ++i, ++n) { const double t = std::fmod ((double) n / fs, 0.5); const float v = (float) (0.35 * std::exp (-5.0 * t) * std::sin (MathConstants<double>::twoPi * 110.0 * t) + 0.12 * std::exp (-9.0 * t) * std::sin (MathConstants<double>::twoPi * 330.0 * t)); b.setSample (0, i, v); b.setSample (1, i, 0.7f * v); }
        const auto t0 = Time::getMillisecondCounterHiRes(); p.processBlock (b, midi); busy += Time::getMillisecondCounterHiRes() - t0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) { const float v = b.getSample (c, i); r.finite = r.finite && std::isfinite (v); r.peak = jmax (r.peak, std::abs (v)); sum += v * v; ++counted; }
    }
    r.rms = (float) std::sqrt (sum / (double) jmax ((int64) 1, counted)); r.load = busy / 1000.0 / seconds; return r;
}

int main()
{
    ScopedJuceInitialiser_GUI gui; const OwnDocuments documents;
    std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter()));
    p->setPlayConfigDetails (2, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256);
    check ("blocks in the program", p->registry().all().size() > 500, String (p->registry().all().size()));

    for (int s = 0; s < RigProcessor::starterNames().size(); ++s)
    {
        p->setInputPreset (s == 4 ? mr::InputPreset::microphone : s == 5 ? mr::InputPreset::bassAndMic : mr::InputPreset::guitar);
        p->loadStarter (s); play (*p, 48000.0, 256, 0.5);
        const auto r = play (*p, 48000.0, 256, 3.0);
        const auto blocks = p->edit ([] (mr::Engine& e) { int missing = 0; for (const auto& b : e.state().blocks) missing += e.effectFor (b.id) == nullptr; return std::pair ((int) e.state().blocks.size(), missing); });
        check (RigProcessor::starterNames()[s], r.finite && r.peak > 0.02f && r.peak <= 1.0f && blocks.second == 0 && r.load < 0.6,
               String (blocks.first) + " blocks, peak " + String (r.peak, 2) + ", rms " + String (Decibels::gainToDecibels (r.rms), 1) + " dB, load " + String (100 * r.load, 1) + " %");
    }

    // A drum pattern that was edited, a renamed scene and the count-in belong to the project as well.
    const auto drums = p->edit ([] (mr::Engine& e)
    {
        e.drums().selectPattern (2, true); e.storeScene (1); e.nameScene (1, "Chorus"); auto s = e.looper().settings(); s.countInBeats = 4; e.looper().setSettings (s);
        std::string why, text = e.drumsToJson(); return text;
    });
    MemoryBlock a, b; p->getStateInformation (a);
    std::unique_ptr<RigProcessor> q (dynamic_cast<RigProcessor*> (createPluginFilter()));
    q->setPlayConfigDetails (2, 2, 48000.0, 256); q->setStateInformation (a.getData(), (int) a.getSize()); q->prepareToPlay (48000.0, 256); q->getStateInformation (b);
    check ("  with drums, scene names and count-in", q->edit ([&] (mr::Engine& e) { return e.drumsToJson() == drums && e.state().scenes[1].name == "Chorus" && e.looper().settings().countInBeats == 4; }));
    check ("project state comes back unchanged", a == b, String (a.getSize()) + " bytes");
    check ("  and plays", play (*q, 48000.0, 256, 1.0).peak > 0.02f);

    {
        // Two plucked strings to try the outputs with, also through an empty rig: left, right, both, and never loud.
        std::unique_ptr<RigProcessor> r (dynamic_cast<RigProcessor*> (createPluginFilter())); r->setPlayConfigDetails (2, 2, 48000.0, 256); r->prepareToPlay (48000.0, 256); r->loadStarter (0);
        const auto ring = [&] (float masterDb) { r->edit ([&] (mr::Engine& e) { auto g = e.globals(); g.outputGainDb = masterDb; e.setGlobals (g); }); AudioBuffer<float> all (2, 96000), b (2, 256); MidiBuffer m; r->chime(); for (int at = 0; at + 256 <= 96000; at += 256) { b.clear(); r->processBlock (b, m); for (int c = 0; c < 2; ++c) all.copyFrom (c, at, b, c, 0, 256); } return all; };
        const auto a = ring (0.0f); const auto top = [&] (const AudioBuffer<float>& x, int c, double from, double to) { return x.getMagnitude (c, (int) (from * 48000.0), (int) ((to - from) * 48000.0)); }; const float whole = jmax (top (a, 0, 0.0, 1.9), top (a, 1, 0.0, 1.9));
        check ("the test tone: a string at the left, one at the right, then both", top (a, 0, 0.0, 0.3) > 0.02f && top (a, 1, 0.0, 0.3) < 0.001f && top (a, 1, 0.36, 0.6) > 0.02f && top (a, 0, 0.75, 1.0) > 0.02f && top (a, 1, 0.75, 1.0) > 0.02f, String (whole, 3));
        check ("  never above -24 dB", whole <= 0.0631f && whole > 0.03f, String (Decibels::gainToDecibels (whole), 1) + " dB"); check ("  over after a second and a half", top (a, 0, 1.45, 1.9) == 0.0f && top (a, 1, 1.45, 1.9) == 0.0f);
        const auto up = ring (12.0f), down = ring (-20.0f); check ("  the master turns it down, and never up", top (up, 0, 0.0, 1.9) <= 0.0631f && std::abs (Decibels::gainToDecibels (top (down, 0, 0.0, 1.9) / top (a, 0, 0.0, 1.9)) + 20.0f) < 0.5f, String (top (up, 0, 0.0, 1.9), 3) + ", " + String (top (down, 0, 0.0, 1.9), 4));
    }

    const auto file = File::getSpecialLocation (File::tempDirectory).getChildFile ("modular-rig-test.mrig"); String error;
    check ("rig file saves", p->saveRig (file, error), error);
    q->loadStarter (0); check ("rig file loads", q->loadRig (file, error) && q->edit ([] (mr::Engine& e) { return e.state().blocks.size(); }) == p->edit ([] (mr::Engine& e) { return e.state().blocks.size(); }), error);
    {
        // Saved under a new name, closed and opened again: it must not pass for the old preset.
        const auto other = file.getSiblingFile ("modular-rig-test-two.mrig"); p->saveRig (other, error); MemoryBlock s; p->getStateInformation (s);
        std::unique_ptr<RigProcessor> r (dynamic_cast<RigProcessor*> (createPluginFilter())); r->setStateInformation (s.getData(), (int) s.getSize());
        check ("a new name survives a restart", r->edit ([] (mr::Engine& e) { return e.state().name; }) == "modular-rig-test-two"); other.deleteFile();
        const auto blocks = [&] { return p->edit ([] (mr::Engine& e) { return e.state().blocks.size(); }); }; const auto before = blocks();
        p->loadStarter (0); const auto empty = blocks(); p->edit ([] (mr::Engine& e) { e.undo(); });
        check ("loading a preset over unsaved work can be undone", before > 0 && empty == 0 && blocks() == before);
        p->learnMidi (1, 0); p->loadStarter (0); check ("a new preset does not catch the controller meant for the old one", ! p->learning());
        p->edit ([] (mr::Engine& e) { e.undo(); });
    }
    {
        // A file plays instead of the instrument on input 1; the voice on input 2 goes on.
        Recorder rec; rec.prepare (48000.0, 256); const auto wav = file.getSiblingFile ("modular-rig-test.wav"); wav.deleteFile();
        { WavAudioFormat w; std::unique_ptr<OutputStream> out = wav.createOutputStream(); auto writer = w.createWriterFor (out, AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (1).withBitsPerSample (24)); AudioBuffer<float> t (1, 48000); for (int i = 0; i < 48000; ++i) t.setSample (0, i, 0.5f); writer->writeFromAudioSampleBuffer (t, 0, 48000); }
        const bool opened = rec.loadFile (wav, error); rec.setThroughRig (true); rec.setPlaying (true); AudioBuffer<float> in (2, 256);
        for (int k = 0; k < 40; ++k) { for (int i = 0; i < 256; ++i) { in.setSample (0, i, 0.0f); in.setSample (1, i, 0.25f); } rec.processInput (in, 2, 1u); }
        check ("a file replaces the instrument and leaves the microphone alone", opened && std::abs (in.getSample (0, 128) - 0.5f) < 0.01f && in.getSample (1, 128) == 0.25f, error);
        rec.setThroughRig (false); for (int k = 0; k < 40; ++k) { for (int i = 0; i < 256; ++i) in.setSample (0, i, 0.25f); rec.processInput (in, 2, 1u); if (k < 39) { AudioBuffer<float> out (2, 256); out.clear(); rec.processOutput (out, 2); } }
        const float live = in.getSample (0, 128); rec.processOutput (in, 2); check ("played along to, it leaves the instrument alone and is heard beside it", live == 0.25f && std::abs (in.getSample (0, 128) - 0.75f) < 0.01f, String (live) + " " + String (in.getSample (0, 128))); wav.deleteFile();
    }
    {
        // The looper's knobs belong to the project too.
        auto k = p->edit ([] (mr::Engine& e) { return e.looper().track (2); }); k.levelDb = -7.5f; k.pan = 0.25f; k.reverse = true; k.decay = 0.3f; p->edit ([&] (mr::Engine& e) { e.looper().setTrack (2, k); });
        MemoryBlock s; p->getStateInformation (s); std::unique_ptr<RigProcessor> r (dynamic_cast<RigProcessor*> (createPluginFilter())); r->setStateInformation (s.getData(), (int) s.getSize());
        check ("looper knobs come back", r->edit ([&] (mr::Engine& e) { return e.looper().track (2) == k; })); p->edit ([] (mr::Engine& e) { e.looper().setTrack (2, {}); });
    }
    {
        // The pedals belong to the player: they stay when the preset changes, and every other window and the next start know them.
        using B = mr::Binding; using T = B::Target; const auto make = [] { std::unique_ptr<RigProcessor> r (dynamic_cast<RigProcessor*> (createPluginFilter())); r->setPlayConfigDetails (2, 2, 48000.0, 256); r->prepareToPlay (48000.0, 256); return r; };
        const auto send = [] (RigProcessor& r, int cc, int v, int channel = 1) { AudioBuffer<float> b (2, 256); b.clear(); MidiBuffer m; m.addEvent (MidiMessage::controllerEvent (channel, cc, v), 0); r.processBlock (b, m); turns(); }; const auto press = [&] (RigProcessor& r, int cc, int channel = 1) { send (r, cc, 127, channel); send (r, cc, 0, channel); };
        const auto teach = [&] (RigProcessor& r, T t, int param, int cc, mr::BlockId block = 0) { B b; b.target = t; b.param = param; b.block = block; r.learnMidi (b); press (r, cc); }; const auto scene = [] (RigProcessor& r) { return r.edit ([] (mr::Engine& e) { return e.state().activeScene; }); }; const auto toScene = [] (RigProcessor& r, int i) { r.edit ([i] (mr::Engine& e) { e.recallScene (i); }); };
        const auto inRig = [] (RigProcessor& r) { return r.edit ([] (mr::Engine& e) { return (int) e.state().bindings.size(); }); }; const auto steps = [] (RigProcessor& r) { return r.edit ([] (mr::Engine& e) { return e.canUndo(); }); }; const auto disk = documents.folder.getChildFile ("Pedals.json");
        auto a = make(), other = make(); a->loadStarter (1); a->edit ([] (mr::Engine& e) { e.load (e.state()); }); check ("no pedals: no file", ! disk.exists() && a->pedals().empty());
        teach (*a, T::scene, 1, 64); check ("Scene 2 is taught to a pedal, and works at once", scene (*a) == 1 && a->pedals().size() == 1 && a->pedals()[0].midiChannel == 1); check ("  the rig has not changed and has no step to undo", inRig (*a) == 0 && ! steps (*a)); check ("  it is on the disk", disk.existsAsFile() && disk.loadFileAsString().contains ("\"scene\""));
        a->loadStarter (2); const int first = scene (*a); press (*a, 64); check ("another preset: the pedal still works", first == 0 && scene (*a) == 1, String (first) + " " + String (scene (*a))); toScene (*a, 0); press (*a, 64, 5); check ("  on its own channel", scene (*a) == 0);
        { auto next = make(); next->loadStarter (3); press (*next, 64); check ("a new start reads the file, and it works", next->pedals().size() == 1 && scene (*next) == 1); } press (*other, 64); check ("a window that was open all the time knows it too", other->pedals().size() == 1 && scene (*other) == 1);
        // A job inside the preset comes first, there and nowhere else.
        const auto drive = a->edit ([] (mr::Engine& e) { return e.state().blocks[0].id; }); const auto on = [&] { return a->edit ([] (mr::Engine& e) { return e.state().blocks[0].enabled; }); }; const bool was = on(); teach (*a, T::enabled, 0, 64, drive); check ("the same pedal for an effect: that is in the preset", inRig (*a) == 1 && a->pedals().size() == 1 && on() != was);
        toScene (*a, 0); press (*a, 64); check ("  there it does only that", on() == was && scene (*a) == 0); a->loadStarter (1); press (*a, 64); check ("  in the next preset it is Scene 2 again", scene (*a) == 1);
        // CC 80 is the first footswitch of a preset, unless the player has taken it.
        const auto foot = [&] { a->edit ([] (mr::Engine& e) { mr::RigState r = e.state(); B b; b.source = B::Source::footswitch; b.sourceIndex = 0; b.target = T::enabled; b.block = r.blocks[0].id; r.bindings = { b }; e.load (r); }); const bool before = on(); press (*a, 80); return on() != before; };
        const bool free = foot(); teach (*a, T::scene, 2, 80); check ("CC 80 is a footswitch of the preset until the player gives it a job", free && ! foot() && scene (*a) == 2); a->dropPedal (a->pedals().back()); check ("  and again when that is taken away", foot());
        // One pedal, one scene: the new one takes the place of the old one.
        teach (*a, T::scene, 3, 64); check ("the pedal is taught another scene", a->pedals().size() == 1 && a->pedals()[0].param == 3 && scene (*a) == 3); teach (*a, T::scene, 1, 64);
        // Presets from before hold such jobs themselves. They work there, and can be made the player's.
        a->loadStarter (1); a->edit ([] (mr::Engine& e) { mr::RigState r = e.state(); for (int i = 0; i < 2; ++i) { B b; b.source = B::Source::midiCc; b.sourceIndex = 70 + i; b.target = T::scene; b.param = 4 + i; r.bindings.push_back (b); } e.load (r); }); String error2; const auto old = documents.folder.getChildFile ("Old pedals.mrig"); a->saveRig (old, error2); press (*a, 70);
        check ("an old preset with pedals of its own: they work there", scene (*a) == 4 && a->onlyHere().size() == 2 && a->pedalsFor (T::scene, 4).size() == 1); a->loadStarter (2); press (*a, 70); check ("  and only there", scene (*a) == 0 && a->onlyHere().empty()); a->loadRig (old, error2); check ("  after saving and loading as well", a->onlyHere().size() == 2, error2);
        check ("used in every preset: two move over", a->adoptPedals() == 2 && a->onlyHere().empty() && inRig (*a) == 0 && a->pedals().size() == 3); a->loadStarter (2); press (*a, 71); check ("  and work in another one", scene (*a) == 5); a->loadRig (old, error2); check ("  the old file still has them: nothing is offered twice", inRig (*a) == 2 && a->onlyHere().empty() && a->pedalsFor (T::scene, 4).size() == 1);
        { const auto back = a->dropPedal (a->pedalsFor (T::scene, 4)[0]); const bool gone = a->pedalsFor (T::scene, 4).empty() && inRig (*a) == 1; back(); check ("  taken away from both, and put back", gone && a->pedals().size() == 3 && inRig (*a) == 2 && a->onlyHere().empty()); } old.deleteFile();
        // The next preset, which is a matter of the window. Teaching it does not leave the preset.
        a->loadStarter (1); teach (*a, T::preset, 1, 66); press (*a, 66); check ("next preset without a window: nothing", a->takePresetSteps() == 0); { RigProcessor::Window window (*a); teach (*a, T::preset, 0, 67); check ("  with one: learned, and still the same preset", a->takePresetSteps() == 0); press (*a, 66); const int up = a->takePresetSteps(); press (*a, 67); const int down = a->takePresetSteps(); press (*a, 66); press (*a, 66); check ("  one on, one back, two quick ones are two", up == 1 && down == -1 && a->takePresetSteps() == 2, String (up) + " " + String (down)); }
        // Pedals that send on and off, and such that send only on.
        { RigProcessor::Window window (*a); turns (150); send (*a, 66, 127); send (*a, 66, 127); turns (150); send (*a, 66, 127); send (*a, 66, 0); check ("a pedal that comes up counts once, however often it says that it is down", a->takePresetSteps() == 1);
          teach (*other, T::preset, 1, 90); RigProcessor::Window second (*other); auto only = make(); RigProcessor::Window third (*only); for (int i = 0; i < 3; ++i) { send (*only, 90, 127); turns (150); } check ("a pedal that sends only on works with every press", only->takePresetSteps() == 3); }
        // The set list: the next preset is the next song.
        { String e; const auto one = documents.folder.getChildFile ("One.mrig"), two = documents.folder.getChildFile ("Two.mrig"); a->loadStarter (1); a->saveRig (one, e); a->loadStarter (2); a->saveRig (two, e); auto set = setlist::playerFor (*a); set->change ([&] (setlist::List& l) { for (const auto& f : { one, two }) { setlist::Song s; s.title = f.getFileNameWithoutExtension(); s.source = f.getFullPathName(); l.songs.push_back (s); } });
          RigProcessor::Window window (*a); const auto name = [&] { return String (a->edit ([] (mr::Engine& x) { return x.state().name; })); }; press (*a, 66); const auto n1 = name(); press (*a, 66); const auto n2 = name(); press (*a, 67); check ("songs in the set list: the pedals go through them", n1 == "One" && n2 == "Two" && name() == "One" && a->takePresetSteps() == 0, n1 + " " + n2 + " " + name() + " " + e);
          set->change ([] (setlist::List& l) { l.songs.clear(); }); press (*a, 66); check ("  the list is empty: presets again", a->takePresetSteps() == 1); }
        // A damaged file is kept and said.
        disk.replaceWithText ("{ \"format\": 1, \"ped"); { auto next = make(); const auto said = next->pedalTrouble(); check ("a damaged file is kept beside it, and that is said", next->pedals().empty() && said.contains ("could not be read") && documents.folder.getChildFile ("Pedals (damaged).json").existsAsFile() && ! disk.exists(), said); }
        press (*a, 64); teach (*a, T::tempoTap, 0, 68); check ("  a window that knows them still writes all of them", a->pedals().size() == 7 && make()->pedals().size() == 7, String ((int) a->pedals().size())); documents.folder.getChildFile ("Pedals (damaged).json").deleteFile(); disk.deleteFile();
    }
    file.replaceWithText ("{ broken"); check ("a broken rig file is refused with a reason", ! q->loadRig (file, error) && error.isNotEmpty(), error);
    file.deleteFile();

    const auto id = q->edit ([] (mr::Engine& e) { return e.addBlock ("file.capture", { 5, 0 }); });
    std::string why; const bool loaded = q->edit ([&] (mr::Engine& e) { return e.setResource (id, "Z:/nowhere/none.nam", why); });
    check ("a missing NAM file is reported", id != 0 && ! loaded && ! why.empty(), String::fromUTF8 (why.c_str()));

    p->loadStarter (0); p->edit ([] (mr::Engine& e) { e.drums().selectPattern (0, true); e.drums().start(); });
    AudioBuffer<float> quiet (2, 256); MidiBuffer m; float peak = 0; for (int k = 0; k < 400; ++k) { quiet.clear(); p->processBlock (quiet, m); peak = jmax (peak, quiet.getMagnitude (0, 256)); }
    check ("drum machine is heard", peak > 0.05f && peak <= 1.0f, "peak " + String (peak, 2));
    p->edit ([] (mr::Engine& e) { e.drums().stop(); auto s = e.looper().settings(); s.countInBeats = 0; e.looper().setSettings (s); e.looper().perform (mr::Looper::Action::main, 0); }); play (*p, 48000.0, 256, 2.0);
    p->edit ([] (mr::Engine& e) { e.looper().perform (mr::Looper::Action::play, 0); });
    peak = 0; for (int k = 0; k < 500; ++k) { quiet.clear(); p->processBlock (quiet, m); if (k > 100) peak = jmax (peak, quiet.getMagnitude (0, 256)); }
    check ("looper plays back what was recorded", peak > 0.05f, "peak " + String (peak, 2));

    {
        // A session: the rig, the drums and the loop with its sound, in another window as if the app had been started again.
        const auto home = File::getSpecialLocation (File::tempDirectory).getChildFile ("mr-session-" + String::toHexString (Random::getSystemRandom().nextInt64())); p->loadStarter (3); p->edit ([] (mr::Engine& e) { e.drums().selectPattern (4, true); e.setTempo (133.0); }); String why2; const bool kept = p->keepSession (home, why2);
        std::unique_ptr<RigProcessor> r (dynamic_cast<RigProcessor*> (createPluginFilter())); r->setPlayConfigDetails (2, 2, 48000.0, 256); r->prepareToPlay (48000.0, 256); const bool back = kept && r->bringSession (home, why2); const auto a = p->edit ([] (mr::Engine& e) { return mr::toJson (e.state()); }), b = r->edit ([] (mr::Engine& e) { return mr::toJson (e.state()); });
        const auto len = [] (RigProcessor& x) { return x.edit ([] (mr::Engine& e) { return e.looper().status (0).length; }); }; check ("a session comes back whole: rig, tempo, drums and the loop", back && a == b && len (*p) > 0 && len (*p) == len (*r) && r->edit ([] (mr::Engine& e) { return e.drums().selectedPattern(); }) == 4, why2 + " " + String (len (*p)) + " " + String (len (*r)));
        check ("  keeping it again replaces it, and nothing is left beside it", p->keepSession (home, why2) && home.getParentDirectory().findChildFiles (File::findDirectories, false, home.getFileName() + "*").size() == 1); home.deleteRecursively(); check ("  a folder without one is refused", ! r->bringSession (home, why2));
    }

    {
        // Keys: from MIDI at their very sample, from the window at once, and none is held when the block was off meanwhile.
        std::unique_ptr<RigProcessor> r (dynamic_cast<RigProcessor*> (createPluginFilter())); r->setPlayConfigDetails (2, 2, 48000.0, 256); r->prepareToPlay (48000.0, 256); const mr::EffectDef* def = nullptr; for (const auto& d : r->registry().all()) if (d->info.instrument && def == nullptr) def = d.get();
        if (def != nullptr)
        {
            r->edit ([&] (mr::Engine& e) { mr::RigState s; s.rows[0].source = mr::RowSource::guitarStereo; s.rows[0].sink = mr::RowSink::main; e.load (s); e.addBlock (def->info.id, { 0, 0 }); auto g = e.globals(); g.limiter = false; e.setGlobals (g); }); AudioBuffer<float> b (2, 256); MidiBuffer m; const auto run = [&] (int blocks) { float p = 0.0f; for (int i = 0; i < blocks; ++i) { b.clear(); r->processBlock (b, m); m.clear(); p = jmax (p, b.getMagnitude (0, 256)); } return p; };
            check ("an instrument is silent without a key", run (100) < 1.0e-5f); m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 100); const float p1 = run (90); check ("a key from MIDI sounds", p1 > 0.01f && r->keyDown (60), String (p1)); const auto id2 = r->edit ([] (mr::Engine& e) { return e.state().blocks[0].id; }); r->edit ([&] (mr::Engine& e) { e.setEnabled (id2, false); }); run (200); m.addEvent (MidiMessage::noteOff (1, 60), 5); run (100); r->edit ([&] (mr::Engine& e) { e.setEnabled (id2, true); }); run (1500); const float p2 = run (100); check ("  and does not hang when it was let go while the block was off", p2 < 1.0e-3f, String (p2));
            mr::NoteEvent e; e.note = 64; e.value = 0.8f; r->playKey (e); const float p3 = run (60); e.kind = mr::NoteEvent::Kind::off; r->playKey (e); run (2000); const float p4 = run (100); check ("a key from the window sounds and stops", p3 > 0.01f && p4 < 1.0e-3f, String (p3) + " " + String (p4));
        }
    }

    {
        // The lock beside the tempo: presets leave it alone, and bring their own again when it is open.
        std::unique_ptr<RigProcessor> t (dynamic_cast<RigProcessor*> (createPluginFilter())); t->setPlayConfigDetails (2, 2, 48000.0, 256); t->prepareToPlay (48000.0, 256); const auto bpm = [&] { return t->edit ([] (mr::Engine& e) { return e.state().bpm; }); };
        t->edit ([] (mr::Engine& e) { e.setTempo (133.0); e.holdTempo (true); }); t->keepTempo = true; t->loadStarter (3); const double kept = bpm(); t->edit ([] (mr::Engine& e) { e.setTempo (141.0); }); check ("locked: a preset keeps the tempo, the hand can still set it", std::abs (kept - 133.0) < 0.01 && std::abs (bpm() - 141.0) < 0.01);
        juce::MemoryBlock data; t->getStateInformation (data); std::unique_ptr<RigProcessor> u (dynamic_cast<RigProcessor*> (createPluginFilter())); u->setStateInformation (data.getData(), (int) data.getSize()); check ("  and the lock is kept with the project", u->keepTempo && u->edit ([] (mr::Engine& e) { return e.tempoHeld(); }));
        t->edit ([] (mr::Engine& e) { e.holdTempo (false); }); t->loadStarter (3); check ("open: a preset brings its own", std::abs (bpm() - 141.0) > 0.01);
    }

    {
        // Presets are equally loud: each is given what it lacks, more of it when the player is soft and the sound is clean.
        std::unique_ptr<RigProcessor> t (dynamic_cast<RigProcessor*> (createPluginFilter())); t->setPlayConfigDetails (2, 2, 48000.0, 256); t->prepareToPlay (48000.0, 256);
        const auto gain = [&] (const char* name) { t->edit ([&] (mr::Engine& e) { mr::RigState r; r.name = name; e.load (std::move (r), true); }); return t->edit ([] (mr::Engine& e) { return e.rigGain(); }); };
        t->playedDb = -12.0f; const float clean = gain ("Miranda"), driven = gain ("Chrome Surfer"); check ("a soft preset is raised, a loud one lowered", clean > 10.0f && driven < 0.0f);
        t->playedDb = -22.0f; check ("  a soft hand: the clean one more, the driven one hardly", gain ("Miranda") > clean + 3.0f && std::abs (gain ("Chrome Surfer") - driven) < 3.0f);
        t->sameLevel = false; check ("  switched off, both are left alone", gain ("Miranda") == 0.0f); t->sameLevel = true;
        const auto file = juce::File::createTempFile (".mrig"); juce::String why; gain ("Miranda"); const float heard = t->edit ([] (mr::Engine& e) { return e.rigGain(); }); check ("  a preset of one's own", t->saveRig (file, why) && t->loadRig (file, why)); check ("    comes back as loud as it was saved", std::abs (t->edit ([] (mr::Engine& e) { return e.rigGain(); }) - heard) < 0.1f); file.deleteFile();
        auto g = t->edit ([] (mr::Engine& e) { return e.globals(); }); g.mainComp.on = true; g.mainComp.ratio = 3.5f; g.mainEq[1].on = true; g.mainEq[1].db = -4.0f; t->edit ([&] (mr::Engine& e) { e.setGlobals (g); });
        juce::MemoryBlock data; t->getStateInformation (data); std::unique_ptr<RigProcessor> u (dynamic_cast<RigProcessor*> (createPluginFilter())); u->setStateInformation (data.getData(), (int) data.getSize()); const auto back = u->edit ([] (mr::Engine& e) { return e.globals(); });
        check ("the equaliser and the compressor of the output are kept", back.mainComp.on && std::abs (back.mainComp.ratio - 3.5f) < 0.01f && back.mainEq[1].on && std::abs (back.mainEq[1].db + 4.0f) < 0.01f);
    }

    std::cout << "\n" << total << " checks, " << failed << " failed" << std::endl;
    return failed ? 1 : 0;
}
