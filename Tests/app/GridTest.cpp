// Drives the grid with a mouse that is not there: dragging, replacing and inserting, the
// way a player does it. Saves pictures when a folder is given:  GridTest [folder]
#include "OwnDocuments.h"
#include "../../Source/plugin/Theme.h"
#include "../../Source/plugin/Kinds.h"
#include "../../Source/plugin/Search.h"
#include "../../Source/dsp/core/Effect.h"
#include <map>
#include <set>
#define private public      // the rows of the list are read by the test as well
#include "../../Source/plugin/Library.h"
#undef private
#include "../../Source/plugin/PluginEditor.h"
#include <cstdio>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }
using namespace juce;

namespace
{
int total = 0, failed = 0;
void check (const char* name, bool ok, const String& found = {}) { ++total; failed += ! ok; std::printf ("%s  %s%s\n", ok ? "ok  " : "FAIL", name, ok || found.isEmpty() ? "" : ("   " + found).toRawUTF8()); }

template <typename T> T* find (Component& in) { for (auto* c : in.getChildren()) { if (auto* t = dynamic_cast<T*> (c)) return t; if (auto* t = find<T> (*c)) return t; } return nullptr; }

struct Hand
{
    GridView& grid; Point<float> down {}; bool moved = false; int clicks = 1;
    MouseEvent event (Point<float> p, int buttons = ModifierKeys::leftButtonModifier) const
    { return { Desktop::getInstance().getMainMouseSource(), p, ModifierKeys (buttons), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &grid, &grid, Time::getCurrentTime(), down, Time::getCurrentTime(), clicks, moved }; }
    void press (Point<float> p) { grid.mouseMove (event (p, 0)); down = p; moved = false; grid.mouseDown (event (p)); }
    void drag (Point<float> p)  { moved = true; for (int i = 1; i <= 6; ++i) grid.mouseDrag (event (down + (p - down) * ((float) i / 6.0f))); }
    void release (Point<float> p) { grid.mouseUp (event (p)); }
    void click (Point<float> p) { press (p); release (p); }
};
} // namespace

int main (int argc, char** argv)
{
    RigProcessor::libraryAtStart = false;                 // the sizes below are those of a window without the list
    const OwnDocuments documents; ScopedJuceInitialiser_GUI gui; std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter()));
    p->setPlayConfigDetails (2, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256);
    mr::RigState s; s.rows[0].source = mr::RowSource::guitarStereo; s.rows[0].sink = mr::RowSink::main;
    p->edit ([&] (mr::Engine& e) { e.load (s); });
    std::vector<std::string> ids; for (const char* f : { "drive.", "amp.", "cab.", "delay.", "reverb." }) for (const auto& d : p->registry().all()) if (d->info.id.starts_with (f) && std::none_of (ids.begin(), ids.end(), [&] (const std::string& i) { return i.starts_with (f); })) ids.push_back (d->info.id);
    std::vector<mr::BlockId> b; for (int i = 0; i < 4; ++i) b.push_back (p->edit ([&] (mr::Engine& e) { return e.addBlock (ids[(size_t) i], { 0, i }); }));

    RigEditor editor (*p); editor.setSize (1160, 800); editor.setVisible (true); editor.refresh();
    auto& grid = *find<GridView> (editor); auto& effects = *find<Library> (editor); auto& search = *find<TextEditor> (effects); Hand hand { grid };
    struct { RigEditor& e; bool isVisible() const { return e.aim().has_value(); } void close() { e.leaveLibrary(); } } picker { editor };     // the list, waiting for the effect that goes somewhere
    const float head = 112.0f, w = grid.cellWidth();
    // The middle of the first row, wherever the layout puts it: the only place with a block.
    float y = 0.0f; for (float t = 4.0f; t < (float) grid.getHeight(); t += 4.0f) { editor.select ({}); hand.click ({ head + w * 0.5f, t }); if (editor.selection.kind == Selection::Kind::block) { float last = t; while (last < (float) grid.getHeight()) { editor.select ({}); hand.click ({ head + w * 0.5f, last }); if (editor.selection.kind != Selection::Kind::block) break; last += 2.0f; } y = (t + last) * 0.5f; break; } picker.close(); }
    picker.close();
    const auto at = [&] (float column) { return Point<float> (head + w * column, y); };
    const auto order = [&] { editor.refresh(); std::vector<mr::BlockId> r; for (int c = 0; c < mr::kColumns; ++c) if (const auto* x = editor.blockAt ({ 0, c })) r.push_back (x->id); return r; };
    const auto picture = [&] (const char* name)
    {
        if (argc < 2) return;
        for (int i = 0; i < 40; ++i) { editor.createComponentSnapshot (grid.getBoundsInParent(), true, 0.25f); Thread::sleep (8); } // lets the springs settle
        const auto f = File::getCurrentWorkingDirectory().getChildFile (String (argv[1])).getChildFile (String (name) + ".png"); f.getParentDirectory().createDirectory(); f.deleteFile();
        if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f), *o);
    };
    using Ids = std::vector<mr::BlockId>;
    check ("the first row is found", y > 0.0f && order() == Ids { b[0], b[1], b[2], b[3] });

    hand.press (at (0.4f)); hand.drag (at (2.25f)); picture ("carrying"); hand.release (at (2.25f));
    check ("dropped on the left half of the third: goes in front of it", order() == Ids { b[1], b[0], b[2], b[3] });
    check ("the moved block stays selected", editor.selection.block == b[0] && editor.selection.cell == mr::Cell { 0, 1 });
    p->edit ([] (mr::Engine& e) { e.undo(); }); check ("one undo", order() == Ids { b[0], b[1], b[2], b[3] });
    hand.press (at (3.4f)); hand.drag (at (0.75f)); hand.release (at (0.75f));
    check ("dropped on the right half of the first: goes behind it", order() == Ids { b[0], b[3], b[1], b[2] });
    p->edit ([] (mr::Engine& e) { e.undo(); }); order();
    hand.press (at (1.4f)); hand.drag (at (6.5f)); hand.release (at (6.5f));
    check ("dropped on an empty cell: goes there, nobody else moves", order() == Ids { b[0], b[2], b[3], b[1] } && editor.block (b[1])->cell.column == 6 && editor.block (b[2])->cell.column == 2);
    { const auto was = p->edit ([] (mr::Engine& x) { return mr::toJson (x.state()); }); const auto made = p->edit ([&] (mr::Engine& x) { return editor.put (x, "synth.dco-six", { 4, 0 }, Spot::here); }); editor.refresh(); check ("a synthesizer on an empty row is heard: the row leads to the output", made != 0 && editor.state.rows[4].sink == mr::RowSink::main); p->edit ([] (mr::Engine& x) { x.undo(); }); editor.refresh(); check ("  in one step", p->edit ([] (mr::Engine& x) { return mr::toJson (x.state()); }) == was); }
    p->edit ([] (mr::Engine& e) { e.undo(); }); order();
    hand.press (at (1.4f)); hand.drag ({ -30.0f, -30.0f }); hand.release ({ -30.0f, -30.0f });
    check ("dropped outside: it is taken off the rig", order() == Ids { b[0], b[2], b[3] }); p->edit ([] (mr::Engine& e) { e.undo(); }); check ("  and one undo brings it back", order() == Ids { b[0], b[1], b[2], b[3] });

    const auto choose = [&] (const std::string& id) { for (const auto& d : p->registry().all()) if (d->info.id == id) search.setText (String::fromUTF8 (d->info.reference.empty() ? d->info.name.c_str() : d->info.reference.c_str()), false); search.onTextChange(); static_cast<KeyListener&> (effects).keyPressed (KeyPress (KeyPress::returnKey), &search); };
    hand.press (at (1.0f)); picture ("hover-gap"); hand.release (at (1.0f)); check ("a click between two blocks opens the list", picker.isVisible());
    choose (ids[4]); { const auto o = order(); check ("and the chosen effect goes in between", o.size() == 5 && o[0] == b[0] && o[2] == b[1] && o[3] == b[2] && o[4] == b[3] && editor.block (o[1])->effectId.starts_with ("reverb.")); }
    p->edit ([] (mr::Engine& e) { e.undo(); }); order();

    // The button in the corner of a card.
    bool opened = false; Point<float> corner; for (float dy = 0.0f; dy < 70.0f && ! opened; dy += 4.0f) { corner = { head + w * 2.0f - 20.0f, y + dy }; hand.click (corner); opened = picker.isVisible(); }
    check ("the corner button opens the list for replacing", opened); picture ("replace"); picker.close(); hand.press (corner); hand.release ({ -5.0f, -5.0f }); grid.mouseMove (hand.event (corner, 0)); picture ("hover-card"); hand.click (corner);
    choose (ids[4]); { const auto o = order(); check ("the effect is replaced in its place", o == Ids { b[0], b[1], b[2], b[3] } && editor.block (b[1])->effectId.starts_with ("reverb.") && editor.block (b[1])->cell.column == 1); }
    p->edit ([] (mr::Engine& e) { e.undo(); }); order();
    hand.click (at (2.4f)); check ("R replaces the selected one", grid.keyPressed (KeyPress ('r', ModifierKeys(), 'r')) && picker.isVisible()); picker.close();

    for (int i = 4; i < mr::kColumns; ++i) p->edit ([&] (mr::Engine& e) { e.addBlock (ids[0], { 0, i }); });
    const auto full = order(); hand.click (at (3.0f)); if (picker.isVisible()) choose (ids[4]); check ("a full row stays as it is", order() == full);
    auto pick = [&] (int n) { return editor.keyPressed (KeyPress ('1' + n, ModifierKeys(), (juce_wchar) ('1' + n))); };
    pick (4); editor.refresh(); check ("the key of an empty scene saves nothing by accident", editor.state.scenes[4].entries.empty());
    p->edit ([] (mr::Engine& e) { e.storeScene (4); e.recallScene (0); }); editor.refresh(); pick (4); editor.refresh(); check ("  and recalls one that is there", editor.state.activeScene == 4);
    // A row that is full grows: there is always a place behind the last effect.
    {
        editor.setSize (1440, 860); p->edit ([&] (mr::Engine& e) { e.load (s); for (int i = 0; i < 11; ++i) e.addBlock (ids[(size_t) i % 4], { 0, i }); }); editor.selection = {}; editor.refresh(); editor.add (ids[4]);
        check ("a twelfth effect goes behind the eleventh", editor.blockAt ({ 0, 11 }) != nullptr && editor.blockAt ({ 0, 11 })->effectId == ids[4]); editor.place (ids[4], { 0, 3 }, Spot::before);
        check ("one more goes in between, and the others move over", editor.state.blocks.size() == 13 && editor.blockAt ({ 0, 3 })->effectId == ids[4] && editor.blockAt ({ 0, 12 }) != nullptr); picture ("row-13");
        int n = 13; for (; n < 40; ++n) { const auto was = editor.state.blocks.size(); editor.select ({}); editor.add (ids[0]); if (editor.state.blocks.size() == was) break; } check ("up to twenty-four", n == mr::kColumns, String (n)); picture ("row-24");
        std::vector<float> l (512, 0.1f), r (512, 0.1f); AudioBuffer<float> sound (2, 512); MidiBuffer midi; for (int k = 0; k < 40; ++k) { for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) sound.setSample (c, i, 0.1f * (float) std::sin (0.03 * (k * 512 + i))); p->processBlock (sound, midi); } check ("  and it sounds", sound.getMagnitude (0, 512) > 1.0e-4f && sound.getMagnitude (0, 512) < 2.0f, String (sound.getMagnitude (0, 512)));
    }
    // The way of the signal is moved with the mouse.
    {
        mr::RigState two; for (int r : { 0, 1 }) { two.rows[(size_t) r].source = r == 0 ? mr::RowSource::guitarStereo : mr::RowSource::mic; two.rows[(size_t) r].sink = mr::RowSink::main; }
        const auto fresh = [&] { p->edit ([&] (mr::Engine& e) { e.load (two); e.addBlock (ids[0], { 0, 0 }); e.addBlock (ids[1], { 0, 1 }); e.addBlock (ids[3], { 1, 2 }); }); editor.select ({}); editor.refresh(); };
        fresh(); editor.showLibrary (true); const float gw = (float) grid.getWidth(), cw = grid.cellWidth(); std::array<float, 3> mid {};
        { int r = 0; float from = -1.0f; const auto rowOf = [&] (float t) { editor.select ({}); hand.click ({ head + cw * (float) (r == 0 ? 0 : 2) + cw * 0.5f, t }); const bool hit = editor.selection.kind == Selection::Kind::block && editor.selection.cell.row == r; return hit; }; for (float t = 2.0f; t < (float) grid.getHeight() && r < 2; t += 2.0f) { const bool hit = rowOf (t); if (hit && from < 0.0f) from = t; if (! hit && from >= 0.0f) { mid[(size_t) r++] = (from + t) * 0.5f; from = -1.0f; } } } mid[2] = mid[1] + (mid[1] - mid[0]) * 0.5f + 16.0f;
        const auto pull = [&] (Point<float> a, Point<float> b, const char* name = nullptr) { hand.press (a); hand.drag (b); if (name != nullptr) picture (name); hand.release (b); editor.refresh(); }; const auto rows = [&] { return editor.state.rows; }; const auto links = [&] { return editor.state.links; };
        const auto undone = [&] { p->edit ([] (mr::Engine& e) { e.undo(); }); editor.refresh(); };
        pull ({ 40.0f, mid[0] }, { 40.0f, mid[1] + 20.0f }, "drag-row"); check ("a row dragged by its name goes below the other, with everything on it", rows()[0].source == mr::RowSource::mic && rows()[1].source == mr::RowSource::guitarStereo && editor.blockAt ({ 1, 1 }) != nullptr && editor.blockAt ({ 0, 2 }) != nullptr); undone(); check ("  one undo", rows()[0].source == mr::RowSource::guitarStereo && editor.blockAt ({ 0, 1 }) != nullptr);
        pull ({ head - 9.0f, mid[0] }, { head + 60.0f, mid[2] }, "drag-input"); check ("an input dragged to a free row feeds that one, and it is heard", rows()[0].source == mr::RowSource::none && rows()[2].source == mr::RowSource::guitarStereo && rows()[2].sink == mr::RowSink::main); undone(); check ("  one undo", rows()[0].source == mr::RowSource::guitarStereo && rows()[2].sink == mr::RowSink::none);
        pull ({ gw - 9.0f, mid[0] }, { gw - 60.0f, mid[1] }, "drag-output"); check ("an output dragged to another row flows into it behind the last effect", links().size() == 1 && links()[0].fromRow == 0 && links()[0].toRow == 1 && links()[0].boundary == 2 && rows()[0].sink == mr::RowSink::none);
        const auto line = [&] (int b) { return head + cw * (float) b; }; const float between = (mid[0] + mid[1]) * 0.5f;
        pull ({ line (2), between + 14.0f }, { line (4) + 5.0f, between + 14.0f }, "drag-split"); check ("a split dragged sideways moves", links().size() == 1 && links()[0].boundary == 4);
        pull ({ line (4), mid[1] - 20.0f }, { line (4), mid[2] }, "drag-end"); check ("its end dragged to another row leads there, and that one is heard", links().size() == 1 && links()[0].toRow == 2 && rows()[2].sink == mr::RowSink::main);
        pull ({ line (4), mid[0] + 44.0f }, { gw * 0.5f, (float) grid.getHeight() + 80.0f }); check ("pulled off the rig it goes, and the row is heard again", links().empty() && rows()[0].sink == mr::RowSink::main); undone(); check ("  one undo", links().size() == 1 && rows()[0].sink == mr::RowSink::none);
        fresh(); pull ({ line (1), mid[0] }, { line (1), mid[2] }); check ("a new split to a free row is heard at once", links().size() == 1 && rows()[2].sink == mr::RowSink::main); undone();
        const auto before = editor.state.blocks.size(); pull ({ head + cw * 0.5f, mid[0] }, { head + cw * 0.5f, -60.0f }); check ("an effect pulled off the rig is removed", editor.state.blocks.size() == before - 1); undone(); check ("  one undo", editor.state.blocks.size() == before);
    }
    // The arrows beside the name change the preset, in every place of the window and in every size.
    {
        const auto button = [&] (const char* name) -> Button* { for (auto* c : editor.getChildren()) if (auto* k = dynamic_cast<Button*> (c)) if (k->getTitle() == name) return k; return nullptr; }; auto* next = button ("Next preset"); auto* back = button ("Previous preset"); auto* title = find<TitleButton> (editor); bool there = true; String where;
        for (const auto& [w0, h0] : { std::pair (1040, 660), std::pair (1440, 860), std::pair (2200, 1200) }) { editor.setSize (w0, h0); const auto was = next->getBounds(); for (int place = 0; place < 6; ++place) { editor.showTab (place); const auto hit = [&] (Button* k) { auto* c = editor.getComponentAt (k->getBounds().getCentre()); if (c != k && where.isEmpty()) where << w0 << ", place " << place << ": " << k->getTitle() << " under " << (c != nullptr ? String (typeid (*c).name()) : String ("nothing")); return c == k; }; there = hit (next) && hit (back) && hit (title) && next->getBounds() == was && there; } } editor.showTab (0); editor.setSize (1440, 860);
        check ("the arrows can be pressed everywhere and never move", there, where);
        editor.startWith ("Clear Morning"); const auto first = editor.state.name; StringArray seen; double slowest = 0.0; int same = 0;
        for (int i = 0; i < 120; ++i) { const auto was = editor.state.name; const double t = Time::getMillisecondCounterHiRes(); next->onClick(); slowest = jmax (slowest, Time::getMillisecondCounterHiRes() - t); same += editor.state.name == was; seen.addIfNotAlreadyThere (String (editor.state.name)); }
        check ("each press of the right arrow plays another preset", same == 0 && seen.size() >= 110, String (seen.size()) + " of 120, " + String (same) + " stood still"); check ("  at once", slowest < 250.0, String (slowest, 1) + " ms");
        const auto last = editor.state.name; next->onClick(); back->onClick(); check ("the left arrow goes back to the one before", editor.state.name == last); editor.startWith (first.c_str()); next->onClick(); back->onClick(); check ("  also at the beginning", editor.state.name == first); std::printf ("      slowest step %.1f ms\n", slowest);
        // One of the player's own with the name of one that came with the app: the arrows go on from where they are.
        const auto twin = RigProcessor::presetFolder().getChildFile (String (first) + ".mrig"); String error; if (! twin.existsAsFile()) { check ("a preset is saved under a name that is there already", p->saveRig (twin, error)); editor.startWith ("Glass Chorus"); back->onClick(); const auto a = editor.state.name; next->onClick(); check ("  and the arrows still go on from there", a == first && editor.state.name == "Glass Chorus", String (a) + ", " + String (editor.state.name)); twin.deleteFile(); }
    }
    {
        // The dot before the name, and the original for as long as the name is held.
        editor.startWith ("Glass Chorus"); editor.stepPreset (1); editor.refresh(); auto& name = *find<TitleButton> (editor); const auto wait = [] (int ms) { for (int i = 0; i < ms / 20; ++i) { Thread::sleep (20); Timer::callPendingTimersSynchronously(); } }; wait (400);
        const auto was = p->edit ([] (mr::Engine& e) { return e.state(); }); const auto& b = was.blocks.front(); const float value = b.values[0]; check ("a preset just loaded has no dot", ! name.altered); const float other = value > 0.0f ? 0.0f : 1.0f; p->edit ([&] (mr::Engine& e) { e.setParameter (b.id, 0, other); }); wait (500); check ("a turned knob sets the dot", name.altered);
        const auto now = [&] { return p->edit ([] (mr::Engine& e) { return e.state().blocks.front().values[0]; }); }; const float turned = now(); const auto number = p->edit ([] (mr::Engine& e) { return e.rigNumber(); });
        check ("held: the original sounds", name.onHold (true) && std::abs (now() - value) < 1.0e-4f); name.onHold (false); check ("let go: the changed one is back, and it is the same rig", std::abs (now() - turned) < 1.0e-4f && p->edit ([] (mr::Engine& e) { return e.rigNumber(); }) == number); editor.undo(); check ("  and Undo still takes the knob back", std::abs (now() - value) < 1.0e-4f);
    }
    editor.setSize (1160, 800);
    // The list beside the rig.
    editor.setSize (1440, 860); editor.showLibrary (true); auto& library = *find<Library> (editor); auto& words = *find<TextEditor> (library); auto* view = [&]() -> Viewport* { for (auto* c : library.getChildren()) if (auto* v = dynamic_cast<Viewport*> (c)) return v; return nullptr; }(); auto& rows = *view->getViewedComponent();
    const auto on = [&] (Component& c, Point<float> q, Point<float> from, bool gone, int buttons = ModifierKeys::leftButtonModifier) { return MouseEvent { Desktop::getInstance().getMainMouseSource(), q, ModifierKeys (buttons), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, Time::getCurrentTime(), from, Time::getCurrentTime(), 1, gone }; };
    check ("the list is there, and the rig keeps its room", library.isVisible() && library.getRight() < grid.getX() && grid.getWidth() >= 984);
    p->edit ([&] (mr::Engine& e) { e.load (s); }); editor.selection = {}; editor.refresh();
    const auto type = [&] (const char* t) { words.setText (t, false); words.onTextChange(); };
    type ("tube screamer"); const Point<float> first (80.0f, 60.0f), plus ((float) rows.getWidth() - 18.0f, 60.0f);
    rows.mouseMove (on (rows, plus, plus, false, 0)); rows.mouseDown (on (rows, plus, plus, false)); rows.mouseUp (on (rows, plus, plus, false)); editor.refresh();
    check ("its plus adds the effect to the first row", editor.state.blocks.size() == 1 && editor.state.blocks[0].cell == mr::Cell { 0, 0 } && editor.def (editor.state.blocks[0].effectId)->info.reference.find ("Tube Screamer") != std::string::npos);
    type ("space echo"); const float cell = grid.cellWidth(); float line = 0.0f; for (float t = 4.0f; t < (float) grid.getHeight() && line == 0.0f; t += 4.0f) { editor.select ({}); hand.click ({ head + cell * 0.5f, t }); if (editor.selection.kind == Selection::Kind::block) line = t + 30.0f; } picker.close();
    const auto goal = [&] (float column) { return rows.getLocalPoint (&grid, Point<float> (head + cell * column, line)); };
    const auto drop = [&] (Point<float> q, const char* name) { rows.mouseMove (on (rows, first, first, false, 0)); rows.mouseDown (on (rows, first, first, false)); for (int i = 1; i <= 5; ++i) rows.mouseDrag (on (rows, first + (q - first) * ((float) i / 5.0f), first, true)); if (name != nullptr) picture (name); rows.mouseUp (on (rows, q, first, true)); editor.refresh(); };
    drop (goal (0.3f), "list-carrying"); check ("dragged in front of an effect: inserted there", editor.state.blocks.size() == 2 && editor.blockAt ({ 0, 0 })->effectId.starts_with ("delay.") && editor.blockAt ({ 0, 1 })->effectId.starts_with ("drive."));
    drop (goal (5.5f), nullptr); check ("dragged to an empty cell", editor.blockAt ({ 0, 5 }) != nullptr); const auto n = editor.state.blocks.size(); drop ({ 90.0f, 80.0f }, nullptr); check ("let go over the list: nothing", editor.state.blocks.size() == n);
    // A click on another effect puts it in the place of the chosen one.
    { Selection x; x.kind = Selection::Kind::block; x.block = editor.blockAt ({ 0, 1 })->id; x.cell = { 0, 1 }; editor.select (x); } type ("rangemaster"); const auto before = editor.blockAt ({ 0, 1 })->effectId; const auto many = editor.state.blocks.size();
    { const Point<float> only (80.0f, 24.0f); rows.mouseMove (on (rows, only, only, false, 0)); rows.mouseDown (on (rows, only, only, false)); rows.mouseUp (on (rows, only, only, false)); } editor.refresh();      // one line is left
    check ("a click in the list replaces the chosen effect", editor.blockAt ({ 0, 1 })->effectId == "drive.heather" && editor.state.blocks.size() == many);
    type (""); static_cast<KeyListener&> (library).keyPressed (KeyPress ('z', ModifierKeys::commandModifier, 0), &words); editor.refresh(); check ("Ctrl+Z in the empty search brings the old one back", editor.blockAt ({ 0, 1 })->effectId == before);
    editor.keyPressed (KeyPress ('y', ModifierKeys::commandModifier, 0)); editor.refresh(); check ("  Ctrl+Y replaces it again", editor.blockAt ({ 0, 1 })->effectId == "drive.heather"); editor.keyPressed (KeyPress ('z', ModifierKeys::commandModifier, 0)); editor.refresh(); check ("  and Ctrl+Z in the window too", editor.blockAt ({ 0, 1 })->effectId == before);
    // An amp brings its cabinet, a second one changes both, and one undo takes both back.
    p->edit ([&] (mr::Engine& e) { e.load (s); }); editor.selection = {}; editor.refresh(); editor.add ("amp.black-panel-85"); editor.refresh();
    check ("an amp comes with its cabinet", editor.state.blocks.size() == 2 && editor.blockAt ({ 0, 1 }) != nullptr && editor.blockAt ({ 0, 1 })->effectId == "cab.stage-212k");
    { Selection x; x.kind = Selection::Kind::block; x.block = editor.blockAt ({ 0, 0 })->id; x.cell = { 0, 0 }; editor.select (x); } editor.pick ("amp.top-boost-30"); editor.refresh(); check ("another amp in its place changes the cabinet too", editor.state.blocks.size() == 2 && editor.blockAt ({ 0, 1 })->effectId == "cab.chapel-212");
    editor.undo(); check ("one undo takes both back", editor.blockAt ({ 0, 0 })->effectId == "amp.black-panel-85" && editor.blockAt ({ 0, 1 })->effectId == "cab.stage-212k"); editor.undo(); check ("  and one more the first pair", editor.state.blocks.empty());
    { int missing = 0; for (const auto& d : p->registry().all()) if (const auto c = cabinetFor (d->info.id); ! c.empty() && editor.def (c) == nullptr) ++missing; check ("every amp's cabinet exists", missing == 0); }
    type ("zzzz"); picture ("list-nothing"); type (""); picture ("list-1440"); editor.setSize (Library::kBeside, 800); picture ("list-narrow"); check ("at its narrowest the pages have their smallest width", grid.getWidth() >= 820);
    editor.setSize (1040, 660); check ("a small window keeps the rig instead", ! library.isVisible()); editor.showLibrary (true); picture ("list-1040"); check ("asked for, the list has a place of its own there and covers nothing", library.isVisible() && library.getRight() < grid.getX() && grid.getWidth() > 700, String (grid.getX())); editor.showLibrary (false);

    // Every delay and every reverb has one Mix: the last dial of its card, whatever the size, and the small one at the end of its tile.
    {   // Eleven shelves, and from each back again.
        editor.setSize (1440, 860); editor.showLibrary (true); library.go (Library::home); StringArray names; std::vector<Library::Row> shelf; for (const auto& r : library.rows_) if (r.type == Library::Row::Type::link && (r.page >= 0 || Library::isShelf (r.page))) { names.add (r.title); shelf.push_back (r); }
        check ("the list opens with eleven shelves", names.joinIntoString (", ") == "Guitar, Bass, Guitar Amp, Bass Amp, Instruments, Modulation, Spatial System, Pitch, Studio Instruments, Experimental, Utility", names.joinIntoString (", ")); int reached = 0; StringArray lost;
        for (const auto& s : shelf) { library.open (s); if (Library::isShelf (s.page)) { const auto inside = library.rows_; for (const auto& r : inside) if (r.type == Library::Row::Type::link) { library.open (r); for (const auto& e : library.entries_) reached += e.category == r.page; library.back(); if (library.page_ != s.page) lost.add (r.title); } } else for (const auto& e : library.entries_) reached += e.category == s.page; library.back(); if (library.page_ != Library::home) lost.add (s.title); } check ("  every effect stands on one of them", reached == (int) library.entries_.size(), String (reached) + " of " + String ((int) library.entries_.size())); check ("  and Back leads the same way back", lost.isEmpty(), lost.joinIntoString (", "));
        for (const auto& [id, where] : { std::pair ("drive.ironstone", "Studio Preamp"), std::pair ("dynamics.fet-limiter", "Studio Compressor"), std::pair ("drive.levanter", "Preamp"), std::pair ("dynamics.ota-squash", "Compressor") }) check ((String (id) + " stands under " + where).toRawUTF8(), String (categories()[(size_t) kindOf (id).category].name) == where);
        // The cross in the search field.
        type ("space echo"); check ("with words in the search there is a cross to clear them", library.clear_.isVisible() && library.clear_.getX() >= search.getRight() - 1); library.clear_.onClick(); while (detail::dispatchNextMessageOnSystemQueue (true)) {} check ("  pressed, the field is empty and the list as it was", search.isEmpty() && ! library.clear_.isVisible() && ! library.rows_.empty() && library.rows_[0].title == "Favorites");
    }
    {   // By maker: from the amps to those of one maker, with the rest of it below, and back.
        editor.setSize (1440, 860); editor.showLibrary (true); library.openKind ("amp"); const auto titles = [&] { StringArray s; for (const auto& r : library.rows_) s.add (r.title); return s; };
        int at = -1; for (int i = 0; i < (int) library.rows_.size(); ++i) if (library.rows_[(size_t) i].title == "Marshall") at = i; check ("the amps can be opened by maker", at >= 0);
        if (at >= 0) { library.open (library.rows_[(size_t) at]); int amps = 0, all = 0; bool first = true; for (const auto& r : library.rows_) if (r.entry != nullptr) { ++all; first = first && r.entry->maker == "Marshall"; amps += r.entry->def->info.id.rfind ("amp.", 0) == 0; } check ("  Marshall: its amps first, then the rest", first && amps >= 7 && all > amps && library.rows_[0].title == "Amp", titles().joinIntoString (", ")); library.back(); check ("  and back to the amps", library.title() == "Amp", library.title()); }
        // A row that is deleted, and Undo.
        const auto rowsUsed = [&] { std::set<int> s; for (const auto& b : p->edit ([] (mr::Engine& e) { return e.state(); }).blocks) s.insert (b.cell.row); return (int) s.size(); }; p->edit ([] (mr::Engine& e) { mr::RigState r; r.rows[0].source = mr::RowSource::guitarStereo; r.rows[0].sink = mr::RowSink::main; e.load (r); e.addBlock ("drive.gravel", { 0, 1 }); e.addBlock ("drive.moss", { 1, 2 }); e.addBlock ("delay.clear", { 2, 2 }); }); editor.refresh(); const int before = rowsUsed();
        editor.removeRow (1, true); const auto now = p->edit ([] (mr::Engine& e) { return e.state(); }); bool up = false; for (const auto& b : now.blocks) up = up || (b.effectId == "delay.clear" && b.cell.row == 1); check ("a row is deleted and those below move up", rowsUsed() == before - 1 && up); editor.undo(); check ("  Undo brings it back", rowsUsed() == before);
    }
    editor.showLibrary (false);
    for (const auto& [wide, tall] : { std::pair<int, int> (1440, 860), std::pair<int, int> (1040, 700), std::pair<int, int> (1040, 660) })
    {
        editor.setSize (wide, tall); int all = 0, small = 200; StringArray none, order_, bar, stuck, undone, listed, tile;
        for (const auto& d : p->registry().all())
        {
            const auto& id = d->info.id; if (! id.starts_with ("delay.") && ! id.starts_with ("reverb.")) continue; ++all; const String name (id);
            mr::BlockId made = 0; p->edit ([&] (mr::Engine& e) { e.load (s); made = e.addBlock (id, { 0, 0 }); }); editor.refresh(); Selection x; x.kind = Selection::Kind::block; x.block = made; x.cell = { 0, 0 }; editor.select ({}); editor.select (x); editor.panel().tick();
            const auto now = [&] { editor.refresh(); return editor.mixOf (*editor.block (made)); }; const auto view = [&] { return find<device::DeviceView> (editor.panel()); };
            const auto controls = [&] { int n = 0; for (auto* c : editor.panel().getChildren()) n += dynamic_cast<ParamControl*> (c) != nullptr ? 1 : 0; return n; };
            device::Knob *mix = nullptr, *last = nullptr; int count = 0;
            for (auto* c : view()->getChildren()) if (auto* q = dynamic_cast<device::Knob*> (c); q != nullptr && q->isVisible()) { if (q->getTitle() == "Mix") { mix = q; ++count; } if (last == nullptr || q->getY() > last->getY() + 4 || (q->getY() > last->getY() - 4 && q->getX() > last->getX())) last = q; }
            if (count != 1 || ! view()->getLocalBounds().contains (mix->getBounds())) { none.add (name); continue; } if (mix != last) order_.add (name); small = jmin (small, mix->getWidth());
            // Its levels, when they are two, are under All settings; the Mix itself is not.
            const auto& card = device::cardOf (*d); const auto more = view()->details(); const auto has = [&] (int i) { return std::find (more.begin(), more.end(), i) != more.end(); };
            if (has (card.mix)) listed.addIfNotAlreadyThere (name); if (card.one.kind == mr::OneMix::Kind::levels) { for (const int i : card.one.wet) if (! has (i)) listed.addIfNotAlreadyThere (name); if (! has (card.one.dry)) listed.addIfNotAlreadyThere (name); }
            const float was = now(); mix->keyPressed (KeyPress (KeyPress::homeKey)); const float low = now(); mix->keyPressed (KeyPress (KeyPress::endKey)); const float high = now(); if (low > 0.001f || high < 0.999f) stuck.add (name);
            p->edit ([] (mr::Engine& e) { e.undo(); }); if (std::abs (now() - was) > 1.0e-4f) undone.add (name);
            // The small one: pulled, reset by a double click, and undone in one step.
            const auto dial = grid.mixOn ({ 0, 0 }).getCentre(); const float to = was > 0.5f ? -60.0f : 60.0f; hand.press (dial); hand.drag (dial.translated (0.0f, -to)); hand.release (dial.translated (0.0f, -to));
            const float after = now(); hand.clicks = 2; hand.click (dial); hand.clicks = 1; const float reset = now(); p->edit ([] (mr::Engine& e) { e.undo(); });
            if (std::abs (after - was - to / 200.0f) > 0.012f || std::abs (reset - was) > 0.002f || std::abs (now() - was) > 1.0e-4f || editor.block (made)->cell.column != 0) tile.add (name + " " + String (was) + " " + String (after) + " " + String (reset) + " " + String (now()));
            const int few = controls(); if (card.one.kind != mr::OneMix::Kind::around) { p->edit ([&] (mr::Engine& e) { e.setMix (made, 0.7f); }); editor.refresh(); if (controls() != few + 1) bar.add (name); }
        }
        const auto at_ = " at " + String (wide) + " x " + String (tall); const auto say = [&] (const char* what, const StringArray& a) { check ((String (what) + at_).toRawUTF8(), a.isEmpty(), a.joinIntoString (", ")); };
        int there = 0; for (const auto& d : p->registry().all()) there += d->info.id.rfind ("delay.", 0) == 0 || d->info.id.rfind ("reverb.", 0) == 0; check (("all of them were opened" + at_).toRawUTF8(), all == there && there >= 165, String (all) + " of " + String (there)); check (("the Mix can be read and hit" + at_ + ": " + String (small) + " wide").toRawUTF8(), small >= 60, String (small));
        say ("each has one Mix on its card", none); say ("it is the last dial", order_); say ("its levels are under All settings, the Mix is not", listed); say ("it goes from nothing to all", stuck); say ("one undo brings it back", undone); say ("the mix around the block is only there when it does something", bar); say ("the small one in the chain does the same", tile);
    }

    // A window that opens with such an effect in front: it is chosen before anything has a size.
    { p->edit ([&] (mr::Engine& e) { e.load (s); e.addBlock ("delay.room", { 0, 0 }); }); RigEditor other (*p); other.setSize (1040, 700); other.refresh(); check ("a window opens with an echo whose Mix is made of two levels", other.panel().shows()); }

    // However low the rows are: the dot in the corner turns an effect on and off, and the rest of the card chooses it.
    for (const auto& [wide, tall] : { std::pair (1040, 660), std::pair (1100, 747), std::pair (1440, 860) }) for (const int rows : { 1, 2, 4, 6 })
    {
        editor.setSize (wide, tall); p->edit ([&] (mr::Engine& e) { e.load (s); for (int r = 0; r < rows; ++r) for (int c = 0; c < 4; ++c) e.addBlock (ids[(size_t) ((r + c) % 5)], { r, c }); }); editor.select ({}); editor.refresh(); StringArray dead, wrong, small; float low = 1000.0f;
        for (int r = 0; r < rows; ++r) for (int c = 0; c < 4; ++c)
        {
            const mr::Cell cell { r, c }; const auto t = grid.tileOn (cell), dot = grid.powerOn (cell); low = jmin (low, t.getHeight()); const String name (String (r) + "/" + String (c)); if (dot.isEmpty()) { dead.add (name); continue; } if (dot.getWidth() < 20.0f || dot.getHeight() < 14.0f) small.add (name + " " + dot.toString());
            const auto on = [&] { editor.refresh(); return editor.blockAt (cell)->enabled; }; const bool was = on(); hand.click (dot.getCentre()); const bool then = on(); hand.click (dot.getCentre()); if (then == was || on() != was) dead.add (name);
            editor.select ({}); hand.click (t.getCentre()); if (on() != was || editor.selection.block != editor.blockAt (cell)->id) wrong.add (name); if (t.getHeight() >= 28.0f) { hand.click (t.getBottomRight().translated (-6.0f, -5.0f)); if (on() != was) wrong.add (name + " corner"); } if (picker.isVisible()) picker.close();
        }
        p->edit ([&] (mr::Engine& e) { const auto all = e.state().blocks; for (size_t i = 0; i < all.size(); i += 3) e.setEnabled (all[i].id, false); }); editor.refresh(); picture (("low-" + String (wide) + "-" + String (rows)).toRawUTF8());
        const auto at_ = " with " + String (rows) + " rows at " + String (wide) + ", cards " + String (low, 0) + " high"; check (("the dot turns every effect on and off" + at_).toRawUTF8(), dead.isEmpty(), dead.joinIntoString (", ")); check (("  the rest of the card only chooses it" + at_).toRawUTF8(), wrong.isEmpty(), wrong.joinIntoString (", ")); check (("  and it is large enough to hit" + at_).toRawUTF8(), small.isEmpty(), small.joinIntoString (", "));
    }

    std::printf ("\n%d checks, %d failed\n", total, failed); return failed != 0;
}
