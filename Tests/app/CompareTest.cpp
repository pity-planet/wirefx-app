// Two rigs on one phrase: plays into the real processor, without a device and without a window, and measures what
// comes out. Files are written into a folder of the test's own.  CompareTest <folder> also saves pictures there.
#include "../../Source/plugin/Compare.h"
#include "../../Source/plugin/panels/ComparePanel.h"
#include "../../Source/plugin/Phrases.h"
#include "../../Source/plugin/PluginEditor.h"
#include "../../Source/plugin/SetList.h"
#include <cstdio>
#include <cstdlib>
#include <new>

using namespace juce;
AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); } // Windows and Linux

// Whoever asks for memory while a block of sound is made is counted.
static thread_local bool inBlock = false; static std::atomic<int> asked { 0 };
void* operator new (std::size_t n) { if (inBlock) ++asked; if (void* p = std::malloc (n > 0 ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { if (inBlock && p != nullptr) ++asked; std::free (p); }
void operator delete (void* p, std::size_t) noexcept { if (inBlock && p != nullptr) ++asked; std::free (p); }

namespace
{
int total = 0, failed = 0;
void check (const char* name, bool ok, const String& detail = {}) { ++total; failed += ! ok; std::printf ("%s  %s   %s\n", ok ? "ok  " : "FAIL", name, detail.toRawUTF8()); std::fflush (stdout); }
constexpr double kRate = 48000.0; constexpr int kBlock = 256;
float dB (double v) { return (float) (20.0 * std::log10 (v + 1.0e-9)); }
double rms (const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i]; return std::sqrt (s / (double) jmax ((size_t) 1, b - a)); }
float step (const std::vector<float>& v) { float m = 0; for (size_t i = 1; i < v.size(); ++i) m = jmax (m, std::abs (v[i] - v[i - 1])); return m; }

struct Player
{
    RigProcessor& p; int64 at = 0; AudioBuffer<float> b { 2, kBlock }; MidiBuffer midi; float longest = 0.0f;
    // A plucked note four times a second, or whatever is asked for.
    static float plucked (int64 n) { const double t = std::fmod ((double) n / kRate, 0.25); static const double notes[] { 110.0, 146.8, 164.8, 196.0 }; const double hz = notes[(size_t) ((int64) ((double) n / kRate / 0.25) % 4)]; return (float) (0.30 * std::exp (-6.0 * t) * jmin (1.0, t * 800.0) * (std::sin (MathConstants<double>::twoPi * hz * t) + 0.4 * std::sin (MathConstants<double>::twoPi * 2.0 * hz * t))); }
    std::array<std::vector<float>, 2> play (double seconds, const std::function<float (int64)>& sound = {}, const std::function<void()>& between = {})
    {
        std::array<std::vector<float>, 2> all; const int blocks = (int) std::ceil (seconds * kRate / kBlock);
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < kBlock; ++i, ++at) { const float v = sound ? sound (at) : 0.0f; b.setSample (0, i, v); b.setSample (1, i, 0.0f); }
            inBlock = true; p.processBlock (b, midi); inBlock = false; midi.clear();
            for (int c = 0; c < 2; ++c) all[(size_t) c].insert (all[(size_t) c].end(), b.getReadPointer (c), b.getReadPointer (c) + kBlock);
            if (k % 4 == 0) { p.edit ([] (mr::Engine& e) { e.collectGarbage(); }); if (between) between(); }
        }
        return all;
    }
};
template <typename T> T* find (Component& in, const String& name) { for (auto* c : in.getChildren()) { if (auto* t = dynamic_cast<T*> (c); t != nullptr && (t->getName() == name || t->getTitle() == name)) return t; if (auto* t = find<T> (*c, name)) return t; } return nullptr; }
TextButton* key (Component& in, const String& text) { for (auto* c : in.getChildren()) { if (auto* t = dynamic_cast<TextButton*> (c); t != nullptr && t->isVisible() && t->getButtonText() == text) return t; if (c->isVisible()) if (auto* t = key (*c, text)) return t; } return nullptr; }
void pump (int ms) { const double end = Time::getMillisecondCounterHiRes() + ms; while (Time::getMillisecondCounterHiRes() < end) if (! detail::dispatchNextMessageOnSystemQueue (true)) Thread::sleep (1); }
std::string stateOf (RigProcessor& p) { return p.edit ([] (mr::Engine& e) { return mr::toJson (e.state()); }); }
} // namespace

int main (int argc, char** argv)
{
    using namespace compare;
    ScopedJuceInitialiser_GUI gui; const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("wirefx-compare-test"); folder.deleteRecursively(); folder.createDirectory(); brand::insteadOfDocuments() = folder; setlist::testFolder = folder; RigProcessor::libraryAtStart = false;
    std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter())); p->setPlayConfigDetails (2, 2, kRate, kBlock); p->prepareToPlay (kRate, kBlock); p->setInputPreset (mr::InputPreset::guitar); auto& reg = p->registry();

    // ---- how loud something is
    for (const double fs : { 44100.0, 48000.0, 96000.0 })
    {
        std::array<std::vector<float>, 2> s; for (auto& c : s) for (int i = 0; i < (int) (2 * fs); ++i) c.push_back ((float) (0.1 * std::sin (MathConstants<double>::twoPi * 997.0 * i / fs)));
        const float stereo = loudness (s, fs); std::fill (s[1].begin(), s[1].end(), 0.0f); const float one = loudness (s, fs); check ("997 Hz at -20 dBFS: -20.0 LUFS on two sides, -23.0 on one", std::abs (stereo + 20.0f) < 0.1f && std::abs (one + 23.0f) < 0.1f, String (fs, 0) + " Hz: " + String (stereo, 2) + ", " + String (one, 2));
    }

    // ---- a rig with a history of its own: three knobs turned, one of them taken back
    p->loadStarter (0); p->edit ([] (mr::Engine& e) { mr::RigState r; r.name = "Mine"; r.rows[0].source = mr::RowSource::guitarStereo; r.rows[0].sink = mr::RowSink::main; e.load (r); e.addBlock ("drive.tansy", { 0, 0 }); e.addBlock ("amp.black-panel-85", { 0, 1 }); e.addBlock ("cab.stage-212k", { 0, 2 }); e.setTempo (97.0); e.undo(); });
    const auto a0 = stateOf (*p); const auto numbers = [&] { return p->edit ([] (mr::Engine& e) { return std::tuple (e.revision(), e.rigNumber(), e.canUndo(), e.canRedo(), e.edited()); }); }; const auto before = numbers();
    Player hand { *p }; hand.play (0.3); const auto plain = hand.play (1.0, Player::plucked);

    auto& booth = p->booth(); const auto tick = [&] { booth.tick(); }; hand.play (0.1, {}, tick); asked = 0;
    check ("it waits for the first note", booth.listen (kRate) && booth.stage() == Stage::waiting); hand.play (1.0, [] (int64 n) { return 0.002f * (float) std::sin (0.05 * (double) n); }, tick); check ("  and hum does not start it", booth.stage() == Stage::waiting);
    { const auto ring = [] (int64 n) { return 0.2f * (float) (std::exp (-0.8 * (double) n / kRate) * std::sin (0.0144 * (double) n)); }; booth.listen (kRate); hand.at = 0; hand.play (0.8, ring, tick); check ("nor does a string that still rings from before", booth.stage() == Stage::waiting); hand.play (0.3, [&] (int64 n) { return ring (n) + Player::plucked (n); }, tick); check ("  but a note played over it does", booth.stage() == Stage::taking); booth.stop(); hand.play (0.3, {}, tick); booth.listen (kRate); hand.play (0.2, {}, tick); }
    hand.at = 0; hand.play (0.4, Player::plucked, tick); check ("the first note does", booth.stage() == Stage::taking && booth.position() > 0.3, String (booth.position(), 2) + " s"); hand.play (1.5, {}, tick);
    check ("less than a second is too little: it says so and waits again", booth.tooShort() && booth.stage() == Stage::waiting);
    hand.at = 0; hand.play (3.0, Player::plucked, tick); hand.play (1.6, {}, tick); check ("hands off: the phrase goes round", booth.stage() == Stage::looping && booth.length() > 2.9 && booth.length() < 3.6, String (booth.length(), 2) + " s");

    // ---- at once through the rig itself, then rendered
    const auto rig = [&] { return p->edit ([] (mr::Engine& e) { return e.state(); }); }; const auto globals = [&] { return p->edit ([] (mr::Engine& e) { return e.globals(); }); };
    const auto fed = hand.play (booth.length() * 2.0, {}, tick); const auto n = (size_t) booth.phrase()->length(); check ("it is heard at once, before anything is rendered", rms (fed[0], n, fed[0].size()) > 0.01, String (dB (rms (fed[0], n, fed[0].size())), 1) + " dB");
    booth.set (Side::a, rig(), globals()); const double begun = Time::getMillisecondCounterHiRes(); while (booth.loading (Side::a) && Time::getMillisecondCounterHiRes() - begun < 60000.0) { hand.play (0.05, {}, tick); Thread::sleep (2); }
    check ("A is rendered", booth.ready (Side::a), String ((Time::getMillisecondCounterHiRes() - begun) / 1000.0, 2) + " s for a phrase of " + String (booth.length(), 2) + " s"); hand.play (0.2, {}, tick);
    const auto round = [&] { while (booth.position() > 0.02) hand.play (0.005, {}, tick); return hand.play (booth.length(), {}, tick); }; const auto heardA = round(); const auto loud = [&] (const std::array<std::vector<float>, 2>& s) { auto t = s; for (auto& c : t) c.resize (n); return loudness (t, kRate); };
    check ("  and sounds as the rig did", std::abs (dB (rms (heardA[0], 0, n)) - dB (rms (fed[0], fed[0].size() - n, fed[0].size()))) < 0.3f, String (dB (rms (heardA[0], 0, n)), 2) + " / " + String (dB (rms (fed[0], fed[0].size() - n, fed[0].size())), 2) + " dB");

    // ---- B
    auto other = rig(); for (auto& b : other.blocks) if (b.effectId == "drive.tansy") b.levelDb = 9.0f; for (auto& r : other.rows) r.outputDb = 5.0f; booth.hear (Ear::b); booth.set (Side::b, other, globals());
    check ("B is loading, you hear A", booth.loading (Side::b) && booth.chosen() == Ear::b && booth.heard() == Ear::a); while (booth.loading (Side::b)) { hand.play (0.05, {}, tick); Thread::sleep (2); } check ("then B", booth.ready (Side::b) && booth.heard() == Ear::b); hand.play (0.2, {}, tick);
    const auto heardB = round(); const float la = loud (heardA), lb = loud (heardB); check ("B is turned down, and both are equally loud", booth.matched().is == Match::Is::equal && booth.matched().db < -3.0f && std::abs (la - lb) < 0.2f, String (booth.matched().db, 2) + " dB; " + String (la, 2) + " and " + String (lb, 2) + " LUFS");
    { booth.hear (Ear::a); hand.play (0.3, {}, tick); std::vector<float> all; float calm = jmax (step (heardA[0]), step (heardB[0])); for (int i = 0; i < 12; ++i) { booth.hear (i % 2 == 0 ? Ear::b : Ear::a); const auto s = hand.play (0.131, {}, tick); all.insert (all.end(), s[0].begin(), s[0].end()); } check ("no click between them", step (all) < 1.3f * calm, String (step (all), 4) + ", in the sounds " + String (calm, 4)); }
    { const auto seam = hand.play (booth.length() * 3.0, {}, tick); check ("none where the phrase begins again", step (seam[0]) < 1.3f * jmax (step (heardA[0]), step (heardB[0])), String (step (seam[0]), 4)); }

    // ---- what is wanted last counts
    { auto one = other, two = other; for (auto& r : one.rows) r.outputDb = -3.0f; for (auto& r : two.rows) r.outputDb = -14.0f; const float was = booth.sound (Side::b)->loudness; booth.set (Side::b, one, globals()); hand.play (0.05, {}, tick); booth.set (Side::b, two, globals()); while (booth.loading (Side::b)) { hand.play (0.05, {}, tick); Thread::sleep (2); } check ("a candidate that comes too late is not heard", std::abs (booth.sound (Side::b)->loudness - (was - 19.0f)) < 0.3f, String (booth.sound (Side::b)->loudness - was, 2) + " dB"); }

    // ---- what cannot be matched
    { Sound x, y; x.loudness = -18.0f; x.peak = 0.5f; y.loudness = -30.0f; y.peak = 0.5f; auto m = match (x, y, 0.0f); check ("turned up only as far as nothing clips, and it says what is missing", m.is == Match::Is::noRoom && std::abs (m.db - 5.75f) < 0.1f && std::abs (m.off - 6.25f) < 0.1f, String (m.db, 2) + " " + String (m.off, 2)); y.loudness = -80.0f; m = match (x, y, 0.0f); check ("silence is not turned up", m.is == Match::Is::bSilent && m.db == 0.0f); y.loudness = -30.0f; x.loudness = -99.0f; m = match (x, y, 0.0f); check ("  nor matched to", m.is == Match::Is::aSilent && m.db == 0.0f); }
    { auto lost = rig(); mr::BlockState f; f.id = 77; f.effectId = "file.capture"; f.cell = { 0, 5 }; f.resource = folder.getChildFile ("gone.nam").getFullPathName().toStdString(); lost.blocks.push_back (f); booth.set (Side::b, lost, globals()); check ("a missing file is named, and A plays on", booth.trouble (Side::b) == Trouble::missing && booth.why (Side::b) == "gone.nam" && booth.heard() != Ear::b, booth.why (Side::b)); }

    // ---- the instrument, and the end
    booth.hear (Ear::live); hand.play (0.1, {}, tick); hand.at = 0; const auto live = hand.play (1.0, Player::plucked, tick); check ("in between the instrument can be played", std::abs (dB (rms (live[0], 12000, 40000)) - dB (rms (plain[0], 12000, 40000))) < 0.3f, String (dB (rms (live[0], 12000, 40000)), 2) + " / " + String (dB (rms (plain[0], 12000, 40000)), 2) + " dB");
    check ("until here nobody asked for memory while a block was made", asked == 0, String (asked.load()));
    booth.stop(); hand.play (0.1, {}, tick); hand.at = 0; const auto after = hand.play (1.0, Player::plucked, tick); check ("afterwards the rig plays as before", booth.level() == 0.0f && std::abs (dB (rms (after[0], 12000, 40000)) - dB (rms (plain[0], 12000, 40000))) < 0.3f);
    check ("the rig, its history and what can be redone were never touched", stateOf (*p) == a0 && numbers() == before);
    { booth.listen (kRate); p->prepareToPlay (44100.0, kBlock); check ("another sample rate ends it", booth.broken()); booth.stop(); p->prepareToPlay (kRate, kBlock); }

    // ==== the bar in the window ============================================================
    {
        auto editor = std::make_unique<RigEditor> (*p); auto& ed = *editor; ed.setSize (1440, 860); ed.setVisible (true); auto& bar = ed.comparison(); const auto turn = [&] { pump (1); }; const auto run = [&] (double s, bool playing = false) { return hand.play (s, playing ? std::function<float (int64)> (Player::plucked) : std::function<float (int64)>(), turn); };
        const auto wait = [&] (int ms) { const double t0 = Time::getMillisecondCounterHiRes(); while (Time::getMillisecondCounterHiRes() - t0 < ms) { run (0.02); pump (4); } };      // on the clock of the window
        const auto until = [&] (const std::function<bool()>& ok) { const double t0 = Time::getMillisecondCounterHiRes(); while (! ok() && Time::getMillisecondCounterHiRes() - t0 < 60000.0) { run (0.04); pump (4); } return ok(); };
        const auto shot = [&] (const String& name, int w = 1440, int h = 860)
        {
            if (argc < 2) return; const auto home = ed.getBounds(); ed.setSize (w, h); for (int i = 0; i < 12; ++i) { ed.createComponentSnapshot (ed.getLocalBounds(), true, 0.25f); pump (12); }
            const auto f = File::getCurrentWorkingDirectory().getChildFile (String (argv[1])).getChildFile (name + ".png"); f.getParentDirectory().createDirectory(); f.deleteFile(); if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f), *o); ed.setBounds (home);
        };
        p->edit ([] (mr::Engine& e) { e.setParameter (e.state().blocks[0].id, 0, 7.0f); }); run (0.2); const auto state0 = stateOf (*p); const auto numbers0 = numbers(); const auto inputs0 = p->inputs(); const auto place0 = ed.getComponentAt (700, 200);
        shot ("before"); key (ed, "Compare")->onClick(); run (0.2); check ("the bar opens and waits for a phrase", ed.comparing() && bar.isVisible() && bar.getY() >= 60 && p->booth().stage() == Stage::waiting, bar.text()); shot ("waiting"); shot ("waiting-1040", 1040, 660);
        hand.at = 0; run (1.0, true); check ("it takes what is played", p->booth().stage() == Stage::taking); shot ("taking"); run (1.5, true); check ("  and goes round", until ([&] { return p->booth().stage() == Stage::looping && p->booth().ready (Side::a); })); shot ("only-a");
        check ("the list of presets is open to choose B from", ed.showsPresets()); auto* list = find<Panel> (ed, ""); ignoreUnused (list);
        // a preset from the list
        ed.stepPreset (1); check ("the arrow offers the next preset as B, and the rig stays", bar.candidate() != nullptr && stateOf (*p) == state0 && numbers() == numbers0, bar.candidate() != nullptr ? bar.candidate()->name : String()); if (bar.candidate() == nullptr) return 1; const auto first = bar.candidate()->name; run (0.05); check ("B is loading, you hear A", bar.text() == "B is loading, you hear A" && p->booth().heard() == Ear::a, bar.text()); shot ("loading");
        check ("then B is heard and the correction is shown", until ([&] { return p->booth().ready (Side::b); }) && p->booth().heard() == Ear::b && (bar.text().startsWith ("Equally loud") || bar.text().startsWith ("B is turned up by")), bar.text()); run (0.1); shot ("b"); shot ("b-1040", 1040, 660); shot ("b-1280", 1280, 760);
        ed.stepPreset (1); check ("the next press goes on from there", bar.candidate()->name != first, bar.candidate()->name); run (0.1);
        // an effect in place of the chosen one
        const auto drive = ed.state.blocks[0]; { Selection s; s.kind = Selection::Kind::block; s.block = drive.id; s.cell = drive.cell; ed.select (s); } const double t0 = Time::getMillisecondCounterHiRes(); ed.pick ("drive.moss"); const double took = Time::getMillisecondCounterHiRes() - t0;
        check ("an effect from the list is B in place of the chosen one", bar.candidate() != nullptr && bar.candidate()->block == drive.id && std::any_of (bar.candidate()->rig.blocks.begin(), bar.candidate()->rig.blocks.end(), [&] (auto& b) { return b.id == drive.id && b.effectId == "drive.moss"; }) && stateOf (*p) == state0 && numbers() == numbers0, bar.candidate()->name + ", " + bar.candidate()->note + "; " + String (took, 1) + " ms");
        until ([&] { return p->booth().ready (Side::b); }); shot ("effect"); const float before1 = p->booth().sound (Side::b)->loudness; bar.turn (drive.id, 0, 9.0f); wait (450); until ([&] { return p->booth().ready (Side::b); }); check ("a knob of B changes B and not A", bar.candidate()->rig.blocks[0].values[0] == 9.0f && std::abs (p->booth().sound (Side::b)->loudness - before1) > 0.2f && stateOf (*p) == state0 && numbers() == numbers0, String (p->booth().sound (Side::b)->loudness - before1, 2) + " LU");
        bar.listen (Ear::a); run (0.05); check ("back to A at once", p->booth().heard() == Ear::a); ed.keyPressed (KeyPress ('b', ModifierKeys(), 'b')); check ("  and the keys A and B do the same", p->booth().heard() == Ear::b);
        ed.showTab (RigEditor::loopPlace); run (0.1); check ("the bar stays on every page", bar.isVisible() && bar.getBottom() < ed.getHeight() / 2); shot ("on-loop"); ed.showTab (RigEditor::rigPlace);
        // the end: nothing was changed
        const auto wanted = bar.candidate()->rig; key (bar, "Cancel")->onClick(); run (0.3); const auto after2 = hand.play (0.5, {}, turn); check ("cancel: the rig, its history, what can be redone and the input are untouched", ! ed.comparing() && ! bar.isVisible() && stateOf (*p) == state0 && numbers() == numbers0 && p->inputs().instrument == inputs0.instrument && p->inputs().instrumentDb == inputs0.instrumentDb && p->booth().stage() == Stage::off); ignoreUnused (after2, place0);
        // apply
        bar.begin(); hand.at = 0; run (2.0, true); until ([&] { return p->booth().ready (Side::a); }); ed.pick ("drive.moss"); bar.turn (drive.id, 0, 3.0f); wait (450); until ([&] { return p->booth().ready (Side::b); }); const auto want = bar.candidate()->rig; const auto rigBefore = p->edit ([] (mr::Engine& e) { return e.rigNumber(); }); key (bar, "Apply B")->onClick(); run (0.1);
        check ("apply: B is the rig, with the knob that was turned", ! ed.comparing() && stateOf (*p) == mr::toJson (want) && p->edit ([] (mr::Engine& e) { return e.rigNumber(); }) == rigBefore); ed.undo(); check ("  one undo brings A back", stateOf (*p) == state0); ed.undo (true); ed.undo();
        bar.begin(); hand.at = 0; run (2.0, true); until ([&] { return p->booth().ready (Side::a); }); ed.stepPreset (1); const auto name = bar.candidate()->name; until ([&] { return p->booth().ready (Side::b); }); key (bar, "Apply B")->onClick(); run (0.1); check ("a preset is applied as if it had been chosen in the list", String::fromUTF8 (ed.state.name.c_str()) == name, name); ed.undo(); check ("  one undo here too", stateOf (*p) == state0);
        // the rig changes on its own meanwhile
        bar.begin(); hand.at = 0; run (2.0, true); until ([&] { return p->booth().ready (Side::a); }); ed.pick ("drive.moss"); until ([&] { return p->booth().ready (Side::b); }); p->edit ([] (mr::Engine& e) { e.setParameter (e.state().blocks[1].id, 0, 2.0f); }); wait (600); check ("a rig that changes meanwhile is A, and B is made from it again", until ([&] { return p->booth().ready (Side::a) && p->booth().ready (Side::b); }) && std::abs (bar.candidate()->rig.blocks[1].values[0] - 2.0f) < 1.0e-3f, String (bar.candidate()->rig.blocks[1].values[0], 2));
        // Hands free: the phrase goes round through the rig as it is, and everything can be changed
        {
            bar.cancel(); run (0.3); phrases::lastFile().deleteFile(); key (ed, "Hands free")->onClick(); run (0.2); check ("Hands free waits for a phrase, and nothing is locked", bar.free() && ! ed.comparing() && bar.isVisible() && p->booth().stage() == Stage::waiting); shot ("free-waiting"); hand.at = 0; run (2.5, true); check ("  it goes round", until ([&] { return p->booth().stage() == Stage::looping && p->booth().heard() == Ear::rig; })); check ("  and is kept for the next time", phrases::lastFile().existsAsFile());
            run (3.5); const auto one = hand.play (p->booth().length(), {}, turn); check ("  the rig plays it, nothing was rendered", rms (one[0], 0, one[0].size()) > 0.003 && ! p->booth().has (Side::a), String (dB (rms (one[0], 0, one[0].size())), 1)); shot ("free"); shot ("free-1040", 1040, 660);
            const auto was = ed.name(); asked = 0; ed.stepPreset (1); check ("  the arrow plays another preset, not a B", ed.name() != was && bar.candidate() == nullptr, ed.name()); const auto two = hand.play (p->booth().length(), {}, turn); check ("  which is heard on the same phrase", rms (two[0], 0, two[0].size()) > 0.003, String (dB (rms (two[0], 0, two[0].size())), 1)); ed.undo(); run (0.2);
            hand.at = 0; run (0.6, true); check ("whoever plays comes first", p->booth().own() && bar.text().startsWith ("You are playing"), bar.text()); run (2.0); check ("  and the phrase waits a little", p->booth().own()); run (1.6); check ("  then it is back", ! p->booth().own());
            key (bar, "Compare A and B")->onClick(); check ("A and B on the same phrase", ed.comparing() && ! bar.free() && p->booth().stage() == Stage::looping); check ("  A is rendered", until ([&] { return p->booth().ready (Side::a); })); bar.cancel(); run (0.2);
            ed.keyPressed (KeyPress (KeyPress::spaceKey, ModifierKeys::shiftModifier, 0)); run (0.1); check ("Shift and Space: at once with the last phrase", bar.free() && until ([&] { return p->booth().stage() == Stage::looping; })); key (bar, "Stop")->onClick(); run (0.2); check ("  Stop ends it", ! bar.free() && ! bar.isVisible() && p->booth().stage() == Stage::off);
            phrases::lastFile().deleteFile(); bar.beginFree(); run (0.1); key (bar, "Play one for me")->onClick(); check ("nobody plays: a phrase made here", until ([&] { return p->booth().stage() == Stage::looping; }) && std::abs (p->booth().length() - 8.0) < 0.01 && ! phrases::lastFile().existsAsFile(), String (p->booth().length(), 2)); bar.cancel(); run (0.2);
            for (const bool bass : { false, true }) { const auto m = phrases::made (kRate, bass, -12.0f); float top = 0.0f; double low = 0.0; for (const float s : m.in[0]) top = jmax (top, std::abs (s)); for (size_t i = 0; i < m.in[0].size(); ++i) low += m.in[0][i]; check (bass ? "  the one for a bass is as loud as it should be" : "  as loud as it should be, without an offset", std::abs (dB (top) + 12.0f) < 0.1f && std::abs (low / (double) m.in[0].size()) < 1.0e-3 && ! m.notes.empty(), String (dB (top), 2)); if (argc > 1) { const auto w = File::getCurrentWorkingDirectory().getChildFile (String (argv[1])).getChildFile (bass ? "made-bass.wav" : "made-guitar.wav"); w.deleteFile(); std::unique_ptr<OutputStream> out (w.createOutputStream()); WavAudioFormat wav; if (auto k = wav.createWriterFor (out, AudioFormatWriterOptions().withSampleRate (kRate).withNumChannels (1).withBitsPerSample (24))) { const float* s[] { m.in[0].data() }; k->writeFromFloatArrays (s, 1, m.length()); } } }
        }
        // a recording is not disturbed, and none begins inside a comparison
        String error; const auto wav = folder.getChildFile ("take.wav"); const bool records = p->recorder.startRecording (wav, error); wait (120); check ("a recording ends the comparison", records && ! ed.comparing(), error); bar.begin(); check ("  and none begins while one runs", ! ed.comparing()); p->recorder.stopRecording();
        // a file
        { WavAudioFormat w; const auto f = folder.getChildFile ("plain.wav"); std::unique_ptr<OutputStream> out = f.createOutputStream(); auto writer = w.createWriterFor (out, AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (1).withBitsPerSample (24)); AudioBuffer<float> t (1, 44100 * 3); for (int i = 0; i < t.getNumSamples(); ++i) t.setSample (0, i, i < 22050 ? 0.0f : 0.3f * (float) std::sin (0.02 * i)); writer->writeFromAudioSampleBuffer (t, 0, t.getNumSamples()); writer = nullptr; bar.begin(); check ("a plain recording may take the place of the phrase", bar.take (f) && until ([&] { return p->booth().stage() == Stage::looping; }) && std::abs (p->booth().length() - 2.55) < 0.02); bar.cancel(); }
        // neither is right: something to try, and a line to remember
        {
            const auto a = p->edit ([] (mr::Engine& e) { return e.state(); }); int count = 0, bad = 0; for (const auto& [w, words] : wrongs()) for (const auto& i : ideas (w, a, reg)) { mr::Engine trial (reg); trial.load (a); ++count; const auto id = i.change (trial); bad += id == 0 || mr::toJson (trial.state()) == mr::toJson (a); trial.undo(); bad += mr::toJson (trial.state()) != mr::toJson (a); } check ("each thing to try changes the rig in one step of undo", count >= 6 && bad == 0, String (count) + " things, " + String (bad) + " bad");
            bar.begin(); hand.at = 0; run (2.0, true); until ([&] { return p->booth().ready (Side::a); }); bar.attempt (ideas (Wrong::muddy, a, reg).front()); check ("  as B it is heard like any other", bar.candidate() != nullptr && until ([&] { return p->booth().ready (Side::b); }) && stateOf (*p) == mr::toJson (a), bar.text()); shot ("idea"); bar.note ("The low end is muddy"); bar.note ("In my own words"); const auto notes = notesFile().loadFileAsString(); check ("  and the words are kept beside the presets", notes.contains ("The low end is muddy") && notes.contains ("In my own words") && notes.contains ("A: Mine") && notesFile().isAChildOf (folder)); 
            key (bar, "Apply B")->onClick(); run (0.1); check ("  it can be applied", stateOf (*p) != mr::toJson (a)); ed.undo(); check ("  and undone", stateOf (*p) == mr::toJson (a));
        }
        // the tuner hushes the phrase as it hushes the rig
        bar.begin(); hand.at = 0; run (2.0, true); until ([&] { return p->booth().ready (Side::a); }); p->edit ([] (mr::Engine& e) { e.setTunerActive (true); }); wait (200); { const auto quiet = run (0.2); check ("while the tuner mutes, the phrase is silent too", rms (quiet[0], 2000, quiet[0].size()) < 1.0e-4, bar.text()); } p->edit ([] (mr::Engine& e) { e.setTunerActive (false); }); wait (200); { const auto back = run (0.4); check ("  and goes on afterwards", p->booth().heard() == Ear::a && rms (back[0], 2000, back[0].size()) > 0.01); } bar.cancel();
        // a sound that is played with keys
        {
            std::string keys; for (const auto& d : reg.all()) if (keys.empty() && d->info.instrument) keys = d->info.id; p->edit ([&] (mr::Engine& e) { mr::RigState r; r.name = "Keys"; r.rows[0].source = mr::RowSource::guitarStereo; r.rows[0].sink = mr::RowSink::main; e.load (r); e.addBlock (keys, { 0, 0 }); }); run (0.3);
            bar.begin(); for (const int note : { 48, 55, 60 }) { hand.midi.addEvent (MidiMessage::noteOn (1, note, (uint8) 100), 20); run (0.6); hand.midi.addEvent (MidiMessage::noteOff (1, note), 20); run (0.05); } run (1.6); const bool taken = until ([&] { return p->booth().stage() == Stage::looping && p->booth().ready (Side::a); }); check ("keys make a phrase as well", taken && p->booth().phrase()->notes.size() == 6 && p->booth().sound (Side::a)->loudness > -50.0f, taken ? String (p->booth().length(), 2) + " s, " + String (p->booth().sound (Side::a)->loudness, 1) + " LUFS" : String ("not taken")); bar.cancel(); run (0.5); const auto rest = run (3.0); check ("  and none is held down afterwards", rms (rest[0], rest[0].size() - 24000, rest[0].size()) < 1.0e-3, String (dB (rms (rest[0], rest[0].size() - 24000, rest[0].size())), 1) + " dB");
        }
        editor = nullptr;
    }
    p = nullptr; folder.deleteRecursively(); std::printf ("\n%d of %d passed\n", total - failed, total); return failed != 0;
}
