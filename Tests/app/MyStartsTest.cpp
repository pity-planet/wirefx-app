// Sounds of single effects that the player keeps: added, replaced, chosen, reset, deleted and read again, each for the
// instrument it was made for, and files from before that knew nothing of instruments. In a folder of its own.
#include "../../Source/dsp/Catalog.h"
#include "../../Source/plugin/MyStarts.h"
#include "../../Source/plugin/Starts.h"

#include <cstdio>

using namespace juce;
namespace
{
int total = 0, failed = 0;
void check (const char* name, bool ok) { ++total; failed += ! ok; std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", name); }
}

int main()
{
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("wirefx-my-starts-test"); folder.deleteRecursively(); MyStarts::testFolder = folder;
    mr::Registry reg; mr::registerAll (reg); const auto& comp = reg.find ("dynamics.optical-leveler")->info; const auto& drive = reg.find ("drive.cedar")->info; const auto& synth = reg.find ("synth.six-op")->info;
    const auto file = folder.getChildFile ("dynamics.optical-leveler.json"); const auto values = [&] (float v) { std::vector<float> r; for (const auto& p : comp.params) r.push_back (p.def); r[0] = v; return r; };
    std::vector<float> v; float db = 0.0f; const auto begins = [&] (const mr::EffectInfo& e, const char* who) { v.clear(); db = -99.0f; return MyStarts::begin (reg, e, who, v, db); };
    const auto suggested = [&] (const mr::EffectInfo& e, const char* name) { for (const auto* s : startsFor (e.id)) { std::vector<float> w; std::string why; if (String (s->name) == name && startValues (reg, *s, w, why)) return w == v && db == s->levelDb; } return false; };

    // --- nothing kept: what the app suggests, by instrument ---
    check ("a voice begins with the sound for a voice", begins (comp, "voice") && suggested (comp, "Smooth vocal"));
    check ("a bass begins with the sound for a bass", begins (comp, "bass") && suggested (comp, "Bass foundation"));
    check ("a guitar begins with the sound for a guitar", begins (comp, "guitar") && suggested (comp, "Clean guitar, held"));
    check ("not known: the recommended one", begins (comp, "") && suggested (comp, "Smooth vocal"));
    check ("none for this instrument: the recommended one", begins (drive, "bass") && suggested (drive, startsFor (drive.id).front()->name));
    check ("an instrument begins with its own", begins (synth, "keys") && v.size() == synth.params.size());
    check ("nothing was written by asking", ! folder.exists());

    // --- keeping and choosing, by instrument ---
    { auto m = MyStarts::of (comp); m.keep ({ "Mine", values (2.0f), -1.5f, "bass" }); check ("a sound is kept", m.save (comp)); }
    { const auto m = MyStarts::of (comp); check ("read again with its instrument, values and level", m.all.size() == 1 && m.all[0].name == "Mine" && m.all[0].instrument == "bass" && m.all[0].values == values (2.0f) && m.all[0].levelDb == -1.5f && m.first.isEmpty() && m.firsts.empty()); }
    check ("kept is not chosen", begins (comp, "bass") && suggested (comp, "Bass foundation"));
    { auto m = MyStarts::of (comp); m.choose ("bass", "Mine"); m.save (comp); }
    check ("a bass begins with it", begins (comp, "bass") && v == values (2.0f) && db == -1.5f);
    check ("a guitar does not", begins (comp, "guitar") && suggested (comp, "Clean guitar, held")); check ("nor does a voice", begins (comp, "voice") && suggested (comp, "Smooth vocal"));
    check ("not known, and only one choice: that one", begins (comp, "") && v == values (2.0f));
    { auto m = MyStarts::of (comp); m.keep ({ "Mine", values (6.0f), 0.5f, "guitar" }); m.choose ("guitar", "Mine"); m.save (comp); check ("one name for two instruments: two sounds", m.all.size() == 2); }
    check ("each begins with its own", begins (comp, "guitar") && v == values (6.0f) && begins (comp, "bass") && v == values (2.0f)); check ("not known, and two choices: the app's", begins (comp, "") && suggested (comp, "Smooth vocal"));
    { auto m = MyStarts::of (comp); m.keep ({ "Mine", values (3.0f), -2.0f, "bass" }); m.save (comp); const auto back = MyStarts::of (comp); check ("kept again: replaced, the other stays", back.all.size() == 2 && back.find ("Mine", "bass")->values == values (3.0f) && back.find ("Mine", "guitar")->values == values (6.0f)); }
    { auto m = MyStarts::of (comp); m.choose ("voice", "Clean guitar, held"); m.save (comp); } check ("a suggestion of the app can be chosen too", begins (comp, "voice") && suggested (comp, "Clean guitar, held"));
    { auto m = MyStarts::of (comp); m.choose ("voice", "Default"); m.save (comp); } check ("or the effect as it comes", ! begins (comp, "voice") && v.empty() && db == -99.0f);
    { auto m = MyStarts::of (comp); m.choose ("voice", {}); m.save (comp); } check ("and back to what the app suggests", begins (comp, "voice") && suggested (comp, "Smooth vocal") && MyStarts::of (comp).firsts.count ("voice") == 0);
    { auto m = MyStarts::of (comp); m.remove ("Mine", "bass"); m.save (comp); } check ("deleted for the bass, and its choice with it", begins (comp, "bass") && suggested (comp, "Bass foundation")); check ("the guitar keeps its own", begins (comp, "guitar") && v == values (6.0f));

    // --- files from before ---
    const auto before = String ("{ \"first\": \"Old one\", \"sounds\": [ { \"name\": \"Old one\", \"level\": -3, \"values\": { \"") + comp.params[0].id + "\": 1.5, \"gone\": 4 } }, { \"name\": \"\" } ] }";
    file.replaceWithText (before);
    { const auto m = MyStarts::of (comp); check ("an old file is read", m.all.size() == 1 && m.all[0].instrument.isEmpty() && m.all[0].values == values (1.5f) && m.first == "Old one"); }
    check ("its choice stands for all", begins (comp, "bass") && v == values (1.5f) && begins (comp, "guitar") && v == values (1.5f) && begins (comp, "") && v == values (1.5f) && db == -3.0f); check ("and the file is as it was", file.loadFileAsString() == before);
    { auto m = MyStarts::of (comp); m.choose ("bass", {}); m.save (comp); } check ("a bass goes back to the app's, the others stay", begins (comp, "bass") && suggested (comp, "Bass foundation") && begins (comp, "guitar") && v == values (1.5f));
    { auto m = MyStarts::of (comp); m.keep ({ "Old one", values (4.0f), 0.0f, "guitar" }); check ("kept under the old name: it has an instrument now", m.all.size() == 1 && m.all[0].instrument == "guitar"); }
    { auto m = MyStarts::of (comp); m.remove ("Old one", {}); m.save (comp); const auto b = MyStarts::of (comp); check ("the old one deleted: nothing points at it", b.all.empty() && b.first.isEmpty()); }
    { const auto v1 = JSON::parse (file); check ("the parts an older version reads are still where it looks", v1.hasProperty ("first") && v1["sounds"].isArray()); }
    file.replaceWithText (before.dropLastCharacters (20)); check ("a broken file is no file", MyStarts::of (comp).all.empty() && begins (comp, "bass") && suggested (comp, "Bass foundation"));

    // --- who plays ---
    mr::RigState rig; rig.rows[0].source = mr::RowSource::guitarLeft; rig.rows[1].source = mr::RowSource::mic; const auto put = [&] (mr::BlockId id, int row, int column) { mr::BlockState b; b.id = id; b.cell = { row, column }; rig.blocks.push_back (b); }; put (1, 0, 0); put (2, 1, 3); put (3, 2, 4); put (4, 3, 0); mr::Link l; l.boundary = 2; l.fromRow = 1; l.toRow = 2; rig.links.push_back (l); using K = mr::SourceKind;
    check ("the instrument's row", MyStarts::instrumentOf (rig, 1, false, K::bass) == "bass" && MyStarts::instrumentOf (rig, 1, false, K::guitar) == "guitar" && MyStarts::instrumentOf (rig, 1, false, K::line).isEmpty());
    check ("the microphone's row, and one that is split off it", MyStarts::instrumentOf (rig, 2, false, K::bass) == "voice" && MyStarts::instrumentOf (rig, 3, false, K::bass) == "voice"); check ("a row on its own", MyStarts::instrumentOf (rig, 4, false, K::guitar) == "guitar"); check ("an instrument has keys", MyStarts::instrumentOf (rig, 1, true, K::guitar) == "keys");

    folder.deleteRecursively(); std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
