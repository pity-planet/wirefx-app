// A loop that plays, a loop that is being recorded and a take must not notice what the player looks at. The window goes
// through all its places, the lists open and close, the drums get another pattern and another part, the instrument comes
// from another input, another preset is loaded, the window itself is closed and opened again. Afterwards every sample is
// compared: the loop with itself one round earlier, the take with what was heard, the new loop with what was played.
// There is no sound device and nothing reaches the screen.
#include "../../Source/plugin/PluginEditor.h"
#include "OwnDocuments.h"
#include <cstdio>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }    // Windows and Linux
using namespace juce;
using L = mr::Looper;

namespace
{
int total = 0, failed = 0;
void check (const String& name, bool ok, const String& seen = {}) { ++total; failed += ! ok; std::printf ("%s  %s%s\n", ok ? "ok  " : "FAIL", name.toRawUTF8(), ok || seen.isEmpty() ? "" : (" [" + seen + "]").toRawUTF8()); std::fflush (stdout); }

constexpr double kRate = 48000.0; constexpr int kBlock = 256;
float played (int64 n) { const double t = (double) n; return 0.2f * (float) std::sin (0.02 * t + 3.0 * std::sin (0.0007 * t)); }      // never the same twice

template <typename T> void all (Component& in, std::vector<T*>& r) { for (auto* c : in.getChildren()) { if (auto* t = dynamic_cast<T*> (c)) r.push_back (t); all (*c, r); } }

struct Stage
{
    std::unique_ptr<RigProcessor> p { dynamic_cast<RigProcessor*> (createPluginFilter()) }; std::unique_ptr<RigEditor> editor;
    std::vector<float> heard; int64 at = 0; bool loud = true;       // loud: the player plays

    Stage()
    {
        p->setPlayConfigDetails (2, 2, kRate, kBlock); p->prepareToPlay (kRate, kBlock); InputChoice c; c.instrumentGate.on = false; p->setInputs (c);
        mr::RigState rig; rig.rows[0].source = mr::RowSource::guitarStereo; rig.rows[0].sink = mr::RowSink::main; rig.bpm = 120.0; p->edit ([&] (mr::Engine& e) { e.load (rig); auto g = e.globals(); g.limiter = false; e.setGlobals (g); }); open();
    }
    void open() { editor = std::make_unique<RigEditor> (*p); editor->setSize (1040, 660); editor->setVisible (true); }
    void look() { for (const auto end = Time::getMillisecondCounter() + 30; Time::getMillisecondCounter() < end;) if (! detail::dispatchNextMessageOnSystemQueue (true)) Thread::sleep (1); }       // the timers of the window have their turn
    void sound (int blocks)
    {
        AudioBuffer<float> b (2, kBlock); MidiBuffer m;
        for (int k = 0; k < blocks; ++k, at += kBlock) { for (int i = 0; i < kBlock; ++i) { const float v = loud ? played (at + i) : 0.0f; b.setSample (0, i, v); b.setSample (1, i, v); } p->processBlock (b, m); heard.insert (heard.end(), b.getReadPointer (0), b.getReadPointer (0) + kBlock); }
    }
    void run (int times = 6) { for (int i = 0; i < times; ++i) { sound (5); look(); } }
    L::TrackStatus status (int t) { return p->edit ([&] (mr::Engine& e) { return e.looper().status (t); }); }
    void press (L::Action a, int t) { p->edit ([&] (mr::Engine& e) { e.looper().perform (a, t); }); sound (1); }

    // The five places have their switch at the top, the settings a key of their own.
    void place (int which)
    {
        theme::Segments* places = nullptr; Button* gear = nullptr; for (auto* c : editor->getChildren()) { if (c->getTitle() == "Places") places = dynamic_cast<theme::Segments*> (c); if (c->getTitle() == "Settings") gear = dynamic_cast<Button*> (c); }
        if (which == RigEditor::settingsPlace) { gear->onClick(); return; }
        constexpr int order[] { 0, 2, 3, 1, 4 }; const Point<float> q ((float) places->getWidth() * ((float) order[which] + 0.5f) / 5.0f, (float) places->getHeight() * 0.5f);
        places->mouseDown ({ Desktop::getInstance().getMainMouseSource(), q, ModifierKeys (ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, places, places, Time::getCurrentTime(), q, Time::getCurrentTime(), 1, false });
    }
};
using Step = std::pair<String, std::function<void (Stage&)>>;

// What a player does while something runs. drums: they may be heard.
std::vector<Step> around (bool drums)
{
    std::vector<Step> v; static const char* const names[] { "Rig", "Loop", "Drums", "Play", "Record", "Settings" };
    for (const int k : { 1, 2, 3, 4, 5, 0, 5, 3, 1, 4, 2 }) v.push_back ({ String ("the place ") + names[k], [k] (Stage& s) { s.place (k); } });
    v.push_back ({ "another drum pattern", [] (Stage& s) { s.p->edit ([] (mr::Engine& e) { e.drums().selectPattern (4, true); }); } });
    v.push_back ({ "part B of it", [] (Stage& s) { s.p->edit ([] (mr::Engine& e) { e.drums().setVariation (1); }); } });
    v.push_back ({ "another drum kit", [] (Stage& s) { s.p->edit ([] (mr::Engine& e) { e.drums().selectKit (3); }); } });
    for (const int tab : { 1, 2, 0 }) v.push_back ({ String ("the drum page's ") + (tab == 1 ? "pads" : tab == 2 ? "mixer" : "steps"), [tab] (Stage& s) { std::vector<theme::Segments*> all_; all (*s.editor, all_); for (auto* q : all_) if (q->getTooltip().startsWith ("Steps: write the pattern")) q->onPick (tab); } });
    if (drums) { v.push_back ({ "the drums start", [] (Stage& s) { s.p->edit ([] (mr::Engine& e) { e.drums().start(); }); } }); v.push_back ({ "the drums stop", [] (Stage& s) { s.p->edit ([] (mr::Engine& e) { e.drums().stop(); e.drums().stop(); }); } }); }
    v.push_back ({ "the list of presets opens", [] (Stage& s) { s.editor->showPresets (true); } }); v.push_back ({ "and closes", [] (Stage& s) { s.editor->showPresets (false); } });
    v.push_back ({ "the list of effects opens", [] (Stage& s) { s.editor->showLibrary (true); } }); v.push_back ({ "and closes", [] (Stage& s) { s.editor->showLibrary (false); } });
    v.push_back ({ "the instrument comes from input 2", [] (Stage& s) { auto c = s.p->inputs(); c.instrument = 1; s.p->setInputs (c); } });
    v.push_back ({ "a microphone at input 1", [] (Stage& s) { auto c = s.p->inputs(); c.mic = 0; s.p->setInputs (c); } });
    v.push_back ({ "a bass instead of a guitar", [] (Stage& s) { auto c = s.p->inputs(); c.kind = mr::SourceKind::bass; s.p->setInputs (c); } });
    v.push_back ({ "the usual input again", [] (Stage& s) { auto c = s.p->inputs(); c.instrument = 0; c.mic = -1; c.kind = mr::SourceKind::guitar; s.p->setInputs (c); } });
    v.push_back ({ "a larger window", [] (Stage& s) { s.editor->setSize (1500, 900); } }); v.push_back ({ "the window is closed", [] (Stage& s) { s.editor.reset(); } }); v.push_back ({ "and opened again", [] (Stage& s) { s.open(); } });
    return v;
}
} // namespace

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0); RigProcessor::libraryAtStart = false; ScopedJuceInitialiser_GUI gui; const OwnDocuments own; String error; std::string why;

    std::printf ("a loop plays and a take runs\n");
    {
        Stage s; s.p->edit ([] (mr::Engine& e) { auto q = e.looper().settings(); q.position = L::Position::afterGrid; e.looper().setSettings (q); }); s.run (2);
        s.press (L::Action::main, 0); s.sound (300); s.press (L::Action::main, 0); s.sound (4); s.loud = false; s.sound (400); const int length = s.status (0).length; check ("a loop of a second and a half plays", s.status (0).state == L::State::playing && length > 72000);
        const auto file = own.folder.getChildFile ("take.wav"); check ("a take is started", s.p->recorder.startRecording (file, error), error); const size_t from = s.heard.size(); const auto begun = s.at; const int first = s.status (0).position;
        for (auto& [name, go] : around (false))
        {
            const size_t was = s.heard.size(); go (s); s.run(); double worst = 0.0; float loudest = 0.0f; for (size_t i = was; i < s.heard.size(); ++i) { worst = jmax (worst, (double) std::abs (s.heard[i] - s.heard[i - (size_t) length])); loudest = jmax (loudest, std::abs (s.heard[i])); }
            check (name + ": the loop goes on, sample by sample, and the take runs", worst < 1.0e-5 && loudest > 0.05f && s.p->recorder.recording(), String (worst, 6) + ", loudest " + String (loudest, 3));
        }
        const int want = (int) ((first + (s.at - begun)) % length); check ("it is where it would be if nobody had touched anything", s.status (0).position == want, String (s.status (0).position) + " instead of " + String (want));
        s.p->recorder.stopRecording(); const size_t to = s.heard.size(); std::unique_ptr<AudioFormatReader> in (WavAudioFormat().createReaderFor (file.createInputStream().release(), true)); double worst = 1.0; int64 frames = 0;
        if (in != nullptr) { frames = in->lengthInSamples; AudioBuffer<float> b (2, (int) frames); in->read (&b, 0, (int) frames, 0, true, true); worst = frames == (int64) (to - from) ? 0.0 : 1.0; for (int64 i = 0; i < jmin (frames, (int64) (to - from)); ++i) worst = jmax (worst, (double) std::abs (b.getSample (0, (int) i) - s.heard[from + (size_t) i])); }
        check ("the take holds every sample that was heard", worst < 3.0e-7, String (frames) + " of " + String ((int64) (to - from)) + " frames, difference " + String (worst, 8));

        // Another preset may bring another tempo and other effects; the loop after the effects keeps running all the same.
        const int64 then = s.at; const int place = s.status (0).position; s.editor->startWith ("Old Wooden Box"); s.run(); check ("another preset: the loop goes on where it was", s.status (0).state == L::State::playing && s.status (0).length == length && s.status (0).position == (int) ((place + (s.at - then)) % length), String (s.status (0).position));
    }

    std::printf ("\na loop is being recorded\n");
    {
        Stage s; s.p->edit ([] (mr::Engine& e) { auto q = e.looper().settings(); q.position = L::Position::beforeGrid; e.looper().setSettings (q); }); s.run (2); const int64 begun = s.at; s.press (L::Action::main, 1); std::vector<int64> inputs;
        for (auto& [name, go] : around (true)) { if (name.contains ("input")) inputs.push_back (s.at - begun); else if (name.startsWith ("a bass")) inputs.push_back (s.at - begun); const int was = s.status (1).length; const int64 then = s.at; go (s); s.run(); const auto now = s.status (1); check (name + ": the recording goes on", now.state == L::State::recording && now.length - was == (int) (s.at - then), String (now.length - was) + " of " + String (s.at - then)); }
        const int64 end = s.at; s.press (L::Action::main, 1); s.sound (8); const auto st = s.status (1); check ("it closes with its whole length", st.state == L::State::playing && std::abs (st.length - (int) (end - begun)) <= kBlock, String (st.length) + " of " + String (end - begun));
        const auto file = own.folder.getChildFile ("loop.wav"); check ("it can be saved", s.p->edit ([&] (mr::Engine& e) { return e.looper().saveTrack (1, file.getFullPathName().toStdString(), why); }), String (why)); std::unique_ptr<AudioFormatReader> in (WavAudioFormat().createReaderFor (file.createInputStream().release(), true));
        if (in != nullptr)
        {
            // The ends of a loop are faded into each other. In between it has to be what was played; only where the input was changed the sound may pass over softly.
            AudioBuffer<float> b (2, (int) in->lengthInSamples); in->read (&b, 0, b.getNumSamples(), 0, true, true); const int n = b.getNumSamples(); int best = 0; double least = 1.0e9;
            for (int d = -2 * kBlock; d <= 2 * kBlock; ++d) { double sum = 0.0; for (int i = 5000; i < 9000; ++i) sum += std::abs (b.getSample (0, i) - played (begun + i + d)); if (sum < least) { least = sum; best = d; } }
            int off = 0, gaps = 0, elsewhere = 0; for (int i = 4096; i < n - 4096; ++i) { const bool other = std::abs (b.getSample (0, i) - played (begun + i + best)) > 1.0e-3f; off += other; elsewhere += other && std::none_of (inputs.begin(), inputs.end(), [&] (int64 from) { return i >= from - kBlock && i < from + 9600; }); gaps += other && std::abs (b.getSample (0, i)) < 1.0e-6f && std::abs (played (begun + i + best)) > 0.02f; }
            check ("it holds what was played, in time from the first to the last note", n > 8192 && elsewhere == 0 && gaps < 4 * 960, String (elsewhere) + " samples differ where no input was changed, " + String (gaps) + " are silent, of " + String (n)); std::printf ("      %d of %d samples differ, each within 0.2 s of a change of the input; the recording is %d samples late\n", off, n, -best);
        }
        else check ("the file can be read", false);
    }
    std::printf ("\n%d checks, %d failed\n", total, failed); return failed != 0;
}
