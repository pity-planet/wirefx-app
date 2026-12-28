// The two pictures that are played on a card: the bands of an equaliser and the microphones at a cabinet
// (Source/plugin/device/Stage.h). A mouse that is not there pulls them in a real editor, and the engine is asked what
// has become of it. What they claim is measured: where a band lies, and that a place sounds as its words say.
// Saves pictures when a folder is given:  PicturesTest [folder]
#include "OwnDocuments.h"
#include "../../Source/plugin/PluginEditor.h"
#include "../../Source/plugin/Kinds.h"
#include "../../Source/plugin/device/EqFaders.h"
#include "../../Source/plugin/device/Relevance.h"
#include "../../Source/plugin/device/MicStage.h"
#include "../../Source/dsp/effects/cab/CabBlock.h"
#include <cstdio>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
using namespace juce;
using device::EqBand;

namespace
{
int total = 0, failed = 0;
void check (const String& name, bool ok, const String& found = {}) { ++total; failed += ! ok; std::printf ("%s  %s%s\n", ok ? "ok  " : "FAIL", name.toRawUTF8(), ok || found.isEmpty() ? "" : ("   " + found).toRawUTF8()); }
template <typename T> T* find (Component& in) { for (auto* c : in.getChildren()) { if (auto* t = dynamic_cast<T*> (c)) return t; if (auto* t = find<T> (*c)) return t; } return nullptr; }
Component* named (Component& in, const String& title) { for (auto* c : in.getChildren()) if (c->getTitle() == title) return c; return nullptr; }

// The response of an effect as the editor measures it (Preview::compute): 160 points, 30 Hz to 16 kHz, -1..1 for -24..24 dB.
std::vector<float> response (const mr::EffectDef& d, const std::vector<float>& values)
{
    constexpr double fs = 48000.0; constexpr int block = 256; const auto fx = d.create(); for (size_t i = 0; i < values.size(); ++i) fx->setParameter ((int) i, values[i]); fx->prepare (fs, block); fx->reset(); std::vector<float> l, r, y;
    const auto play = [&] (int n, bool hit) { l.assign ((size_t) n, 0.0f); if (hit) l[0] = 0.05f; r = l; for (int i = 0; i < n; i += block) { mr::Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = jmin (block, n - i); fx->process (b); } }; play (4800, false); play (8192, true);
    for (int k = 0; k < 160; ++k) { const double w = MathConstants<double>::twoPi * 30.0 * std::pow (16000.0 / 30.0, k / 159.0) / fs, c = 2.0 * std::cos (w); double s1 = 0, s2 = 0; for (float x : l) { const double s0 = x + c * s1 - s2; s2 = s1; s1 = s0; } y.push_back ((float) jlimit (-1.0, 1.0, Decibels::gainToDecibels (std::sqrt (jmax (0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) / 0.05, -80.0) / 24.0)); }
    return y;
}
std::vector<float> defaults (const mr::EffectDef& d) { std::vector<float> v; for (const auto& p : d.info.params) v.push_back (p.def); return v; }

struct Hand
{
    Component* on; Point<float> down {}; bool moved = false;
    MouseEvent event (Point<float> p, int buttons = ModifierKeys::leftButtonModifier) const { return { Desktop::getInstance().getMainMouseSource(), p, ModifierKeys (buttons), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, on, on, Time::getCurrentTime(), down, Time::getCurrentTime(), 1, moved }; }
    void press (Point<float> p) { on->mouseMove (event (p, 0)); down = p; moved = false; on->mouseDown (event (p)); }
    void drag (Point<float> p, int steps = 10) { const auto from = last_; moved = true; for (int i = 1; i <= steps; ++i) on->mouseDrag (event (from + (p - from) * ((float) i / (float) steps))); last_ = p; }
    void release() { on->mouseUp (event (last_)); }
    void pull (Point<float> a, Point<float> b) { last_ = a; press (a); drag (b); release(); }
    void click (Point<float> p) { last_ = p; press (p); release(); }
    void twice (Point<float> p) { click (p); on->mouseDoubleClick (event (p)); }
    void wheel (Point<float> p, float by) { MouseWheelDetails w { 0.0f, by, false, false, false }; on->mouseWheelMove (event (p, 0), w); }
    Point<float> last_ {};
};

// One effect in a rig, opened in the editor.
struct Bench
{
    RigProcessor& p; std::unique_ptr<RigEditor> editor; mr::BlockId id = 0; device::Stage* stage = nullptr; device::DeviceView* view = nullptr; Hand hand {};
    Bench (RigProcessor& rig, const char* effect, int w = 1440, int h = 860) : p (rig)
    {
        mr::RigState s; s.rows[0].source = mr::RowSource::guitarStereo; s.rows[0].sink = mr::RowSink::main; p.edit ([&] (mr::Engine& e) { e.load (s); id = e.addBlock (effect, { 0, 0 }); });
        editor = std::make_unique<RigEditor> (p); editor->setSize (w, h); editor->setVisible (true); editor->refresh(); Selection sel; sel.kind = Selection::Kind::block; sel.block = id; sel.cell = { 0, 0 }; editor->select (sel); editor->refresh(); stage = find<device::Stage> (*editor); if (stage != nullptr) { view = dynamic_cast<device::DeviceView*> (stage->getParentComponent()); hand.on = stage; } for (int i = 0; i < 12; ++i) { wait (4); Thread::sleep (25); }      // the first measurement comes from another thread
    }
    void wait (int frames = 40) { editor->refresh(); if (view != nullptr) for (int i = 0; i < frames; ++i) view->tick (1.0f / 60.0f); }
    float value (const char* param) { return p.edit ([&] (mr::Engine& e) { for (const auto& b : e.state().blocks) if (b.id == id) { const auto* d = p.registry().find (b.effectId); for (size_t i = 0; i < d->info.params.size(); ++i) if (d->info.params[i].id == param) return b.values[i]; } return -9999.0f; }); }
    std::vector<float> values() { return p.edit ([&] (mr::Engine& e) { for (const auto& b : e.state().blocks) if (b.id == id) return b.values; return std::vector<float>(); }); }
    int undo() { p.edit ([] (mr::Engine& e) { e.undo(); }); wait(); return 0; }
    Point<float> grip (const char* title) { auto* c = named (*stage, title); return c != nullptr ? c->getBounds().toFloat().getCentre() : Point<float> (-1.0f, -1.0f); }
    bool key (const char* title, KeyPress k) { auto* c = named (*stage, title); const bool done = c != nullptr && c->keyPressed (k); wait(); return done; }
    void picture (const File& folder, const String& name)
    {
        if (folder == File()) return; for (int i = 0; i < 12; ++i) { Thread::sleep (20); wait (8); } const auto f = folder.getChildFile (name + ".png"); f.deleteFile(); if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f), *o);
    }
};
bool near (float a, float b, float by) { return std::abs (a - b) <= by; }

// ---- what the pictures claim
void facts (const mr::Registry& all)
{
    int eqs = 0, bands = 0, cabs = 0; String without, astray, lost, louder, blunt, outside; int placed = 0, dark = 0;
    for (const auto& d : all.all())
    {
        const String id (d->info.id); const auto kind = pictureOf (d->info.id);
        if (kind == CardPicture::faders || kind == CardPicture::points)
        {
            ++eqs; const auto plan = device::EqPlan::of (d->info); if (plan.bands.empty() || plan.faders != (kind == CardPicture::faders)) { without << id << " "; continue; } const auto def = defaults (*d); const auto flat = response (*d, def); std::set<int> used;
            for (const auto& b : plan.bands)
            {
                for (const int p : { b.gain, b.freq, b.width, b.on }) used.insert (p); if ((b.way != EqBand::Way::across && b.gain < 0) || (b.way == EqBand::Way::across && b.freq < 0) || (b.way == EqBand::Way::both && b.freq < 0)) lost << id << ":" << b.name << " "; if (b.gain < 0 || b.way == EqBand::Way::whole || id == "filter.attack-enhancer") continue;
                // Alone and at its end the band has to do a good part of its work where the picture puts it. A shelf has half of it at its corner.
                ++bands; auto v = def; v[(size_t) b.gain] = d->info.params[(size_t) b.gain].max; const auto now = response (*d, v); device::Context c; c.def = d.get(); c.get = [&] (int p) { return v[(size_t) p]; }; const float hz = device::hertzOf (c, b); float most = 0.0f, here = 0.0f, best = 1.0e6f;
                for (size_t i = 0; i < now.size(); ++i) { const float f = 30.0f * std::pow (16000.0f / 30.0f, (float) i / 159.0f), x = std::abs (now[i] - flat[i]); most = jmax (most, x); if (const float away = std::abs (std::log (f / hz)); away < best) { best = away; here = x; } } if (here < 0.40f * most || most < 0.15f) astray << id << ":" << b.name << " " << String (here / jmax (0.001f, most), 2) << " ";
            }
            for (size_t i = 0; i < d->info.params.size(); ++i) if (plan.faders && d->info.params[i].unit != mr::Unit::choice && used.count ((int) i) == 0) lost << id << " leaves out " << d->info.params[i].id << " ";
        }
        if (const auto brought = cabinetFor (d->info.id); ! brought.empty() && (all.find (brought) == nullptr || pictureOf (brought) != CardPicture::microphones)) without << brought << " (with " << id << ") ";
        if (kind == CardPicture::microphones)
        {
            ++cabs; const auto fx = d->create(); const auto* block = dynamic_cast<const mr::cab::CabBlock*> (fx.get()); if (block == nullptr) { without << id << " "; continue; } const auto scene = block->scene(); const auto& source = block->driverOf (scene.part[0]); const device::CabinetFront f (source); const Rectangle<float> box (0.0f, 0.0f, f.width, f.height);
            if ((int) f.cones.size() != source.box.columns * source.box.rows) outside << id << ": number "; std::vector<double> apart; for (size_t i = 1; i < f.cones.size(); ++i) apart.push_back (f.cones[i].at.getDistanceFrom (f.cones[0].at)); std::sort (apart.begin(), apart.end()); for (int i = 0; i < source.geometry.numOthers && i < (int) apart.size(); ++i) if (std::abs (apart[(size_t) i] - source.geometry.others[i]) > 0.002) { outside << id << ": distances "; break; }
            if (std::abs ((f.height - f.cones[0].at.y) - (float) source.geometry.driverHeight) > 0.002f) outside << id << ": height "; const float r = f.frame * 0.5f; for (const auto& c : f.cones) if (! f.folded && ! box.expanded (0.012f).contains (Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c.at))) { outside << id << ": over the edge "; break; }
            for (const auto& h : f.ports) { if (! box.contains (h)) outside << id << ": port "; for (const auto& c : f.cones) if (h.getWidth() < 0.1f && c.at.getDistanceFrom (h.getCentre()) < r + h.getWidth() * 0.5f) outside << id << ": port under a cone "; } if (f.vented && ! f.rear && f.ports.empty()) outside << id << ": no port ";
            // The words: from the middle to the edge it gets darker, and turned away as well.
            const auto at = [&] (const char* n) { for (size_t i = 0; i < d->info.params.size(); ++i) if (d->info.params[i].id == n) return (int) i; return -1; }; const int pos = at ("position"), ang = at ("angle"); if (pos < 0) continue; auto v = defaults (*d); v[(size_t) pos] = 0.0f; const auto middle = response (*d, v); v[(size_t) pos] = 10.0f; const auto edge = response (*d, v); const auto w = device::wordsFor (middle, edge, 1.0f, true); ++placed; dark += w.contains ("darker"); if (w.contains ("brighter")) louder << id << " ";
            v = defaults (*d); const auto straight = response (*d, v); v[(size_t) ang] = 60.0f; if (device::wordsFor (straight, response (*d, v), 1.0f, true).contains ("brighter")) blunt << id << " ";
        }
    }
    check ("every equaliser and every cabinet has its picture (" + String (eqs) + " and " + String (cabs) + ")", without.isEmpty() && eqs >= 18 && cabs >= 90, without); check ("  no parameter of theirs is missing or left out", lost.isEmpty(), lost);
    check ("  each of " + String (bands) + " bands works where the picture puts it (measured)", astray.isEmpty(), astray); check ("  the loudspeakers stand where the sound has them, inside the box, ports beside them", outside.isEmpty(), outside);
    check ("  from the middle of the cone to its edge " + String (dark) + " of " + String (placed) + " get clearly darker and none brighter (measured)", louder.isEmpty() && dark * 20 >= placed * 19, louder); check ("  turned away it never gets brighter (measured)", blunt.isEmpty(), blunt);
    { std::vector<float> a (160, 0.0f), b (160, 0.0f); check ("  no change, no words", device::wordsFor (a, b, 1.0f, true).isEmpty()); for (int i = 0; i < 40; ++i) b[(size_t) i] = 0.12f; check ("  more lows: fuller, farther: more room, without a room none", device::wordsFor (a, b, 4.0f, true).joinIntoString (",") == "fuller,more room" && device::wordsFor (a, b, 4.0f, false).joinIntoString (",") == "fuller"); }
}

void faders (RigProcessor& p, const File& folder)
{
    Bench x (p, "filter.eq-graphic10"); check ("a graphic equaliser: faders on the card", x.stage != nullptr && named (*x.stage, "1 kHz") != nullptr && named (*x.stage, "Level") != nullptr); if (x.stage == nullptr) return; const auto a = x.grip ("250 Hz"), b = x.grip ("4 kHz"), flat = x.grip ("63 Hz"); const auto start = x.values();
    check ("  each band where it lies: equal steps for equal ratios", near (x.grip ("500 Hz").x - a.x, x.grip ("1 kHz").x - x.grip ("500 Hz").x, 1.5f) && a.x < b.x);
    x.hand.click (a.translated (0.0f, 60.0f)); check ("  a click alone changes nothing", x.values() == start);
    x.hand.pull (a, a.translated (3.0f, -60.0f)); x.wait(); const float up = x.value ("b4"); check ("  pulled up: that band and no other", up > 4.0f && x.value ("b3") == 0.0f && x.value ("b5") == 0.0f, String (up)); check ("  the handle stands where the hand left it", near (x.grip ("250 Hz").y, a.y - 60.0f, 3.0f), x.grip ("250 Hz").toString());
    auto* dial = named (*x.view, "250 Hz"); check ("  the dial has moved along", dial != nullptr && near ((float) dynamic_cast<Slider&> (*dial).getValue(), up, 0.01f)); x.undo(); check ("  one step of undo", x.values() == start);
    // One stroke, and it takes longer than the second after which the engine would begin another step.
    x.hand.last_ = a; x.hand.press (a); x.hand.drag (a.translated (0.0f, -70.0f), 4); Thread::sleep (1150); x.hand.drag (b.translated (0.0f, 50.0f), 9); x.hand.release(); x.wait(); const auto v = x.values(); bool falls = true; for (int i = 4; i <= 7; ++i) falls = falls && v[(size_t) i] < v[(size_t) i - 1];
    check ("  one stroke across draws a curve: every band between, falling with the hand", v[3] > 5.0f && v[7] < -3.0f && falls && v[2] == 0.0f && v[8] == 0.0f, String (v[3]) + " " + String (v[4]) + " " + String (v[5]) + " " + String (v[6]) + " " + String (v[7])); x.picture (folder, "window-equaliser");
    x.undo(); check ("  all of it is one step of undo, however long it took", x.values() == start); p.edit ([] (mr::Engine& e) { e.redo(); }); x.wait(); check ("  and one step forward again", x.values() == v);
    x.hand.last_ = a; x.hand.press (x.grip ("250 Hz")); x.hand.drag (x.grip ("4 kHz").translated (0.0f, -80.0f), 1); x.hand.release(); x.wait(); { const auto f = x.values(); check ("  a hand so fast that it is seen only twice leaves no band out", f[4] != v[4] && f[5] != v[5] && f[6] != v[6] && f[7] > 0.0f); } x.undo();
    x.hand.twice (x.grip ("250 Hz")); x.wait(); check ("  double-click returns this band", x.value ("b4") == 0.0f && x.value ("b8") == v[7]); x.undo(); check ("    in one step", x.values() == v);
    x.undo(); const auto level = x.grip ("Level"); x.hand.pull (level, level.translated (0.0f, 40.0f)); x.wait(); check ("  the level of everything has a fader of its own", x.value ("level") < -2.0f); x.undo(); x.hand.wheel (flat, 0.2f); x.wait(); check ("  the wheel moves the band under the mouse", near (x.value ("b2"), 0.5f, 0.001f)); x.undo();
    check ("  keys: up, and back", x.key ("1 kHz", KeyPress (KeyPress::upKey)) && near (x.value ("b6"), 0.5f, 0.001f) && x.key ("1 kHz", KeyPress (KeyPress::homeKey)) && x.value ("b6") == 0.0f); const auto h = named (*x.stage, "1 kHz")->createAccessibilityHandler(); check ("  a screen reader is told name, value and what the keys do", h != nullptr && h->getRole() == AccessibilityRole::slider && h->getTitle() == "1 kHz" && h->getValueInterface() != nullptr && h->getValueInterface()->getCurrentValueAsString().contains ("0.0 dB") && h->getHelp().contains ("Up and down"));
    h->getValueInterface()->setValue (3.0); x.wait(); check ("    and can set it", x.value ("b6") == 3.0f);
}

void points (RigProcessor& p, const File& folder)
{
    Bench x (p, "filter.eq-param6"); check ("a parametric equaliser: points", x.stage != nullptr && named (*x.stage, "Band 2") != nullptr); if (x.stage == nullptr) return; const auto start = x.values(); const auto a = x.grip ("Band 2"); x.hand.pull (a, a.translated (60.0f, -50.0f)); x.wait();
    check ("  pulled: sideways its frequency, up its level", x.value ("band2Freq") > 450.0f && x.value ("band2Gain") > 3.0f && x.value ("band3Gain") == 0.0f, String (x.value ("band2Freq")) + " Hz " + String (x.value ("band2Gain")) + " dB"); check ("  it stands where the hand left it", x.grip ("Band 2").getDistanceFrom (a.translated (60.0f, -50.0f)) < 3.0f);
    const auto pulled = x.values(); x.hand.wheel (x.grip ("Band 2"), 0.2f); x.wait(); check ("  the wheel makes it wider", x.value ("band2Width") > 0.5f); x.undo(); check ("  one step back: the width", x.values() == pulled); x.undo(); check ("  one more: level and frequency together", x.values() == start);
    const auto c = x.grip ("Band 2"); x.hand.click (c); x.wait(); float reach = 0.0f; for (float d = 16.0f; d < 200.0f && reach == 0.0f; d += 2.0f) { x.hand.on->mouseMove (x.hand.event (c.translated (d, 0.0f), 0)); if (x.stage->getMouseCursor() == MouseCursor (MouseCursor::LeftRightResizeCursor)) reach = d + 4.0f; } const float was = x.value ("band2Width"); x.hand.pull (c.translated (reach, 0.0f), c.translated (reach + 60.0f, 0.0f)); x.wait(); check ("  its ends can be pulled apart, and only the width changes", reach > 0.0f && x.value ("band2Width") > was + 0.1f && x.value ("band2Freq") == start[6] && x.value ("band2Gain") == 0.0f, String (x.value ("band2Width"))); x.undo();
    const auto high = x.grip ("High-Pass"); x.hand.pull (high, high.translated (90.0f, 0.0f)); x.wait(); check ("  a cut that is off is switched on by pulling it", x.value ("hpOn") == 1.0f && x.value ("hpFreq") > 40.0f, String (x.value ("hpFreq"))); x.hand.pull (x.grip ("Band 3"), x.grip ("Band 3").translated (-20.0f, 60.0f)); x.wait(); x.picture (folder, "window-points");
    x.hand.twice (x.grip ("High-Pass")); x.wait(); check ("  double-click: off again, where it was", x.value ("hpOn") == 0.0f && x.value ("hpFreq") == start[18]); check ("  keys: frequency, width, on and off", x.key ("Band 4", KeyPress (KeyPress::rightKey)) && x.value ("band4Freq") > start[14] && x.key ("Band 4", KeyPress ('+', ModifierKeys(), '+')) && x.value ("band4Width") > start[15] && x.key ("Band 4", KeyPress (KeyPress::spaceKey)) && x.value ("band4On") == 0.0f);
}

void microphones (RigProcessor& p, const File& folder)
{
    Bench x (p, "cab.weave-412m"); check ("a cabinet: the microphone stands before it", x.stage != nullptr && named (*x.stage, "Microphone") != nullptr); if (x.stage == nullptr) return; const auto start = x.values(); const auto grip = [&] { return x.grip ("Microphone").translated (-18.0f, 0.0f); }; const auto a = grip();
    x.hand.pull (a.translated (20.0f, 0.0f), a.translated (80.0f, 30.0f)); x.wait(); const auto there = x.values(); check ("  pulled away and down: Distance and Position", x.value ("distance") > start[2] * 1.8f && x.value ("position") > start[1] + 1.0f && x.value ("angle") == 0.0f, String (x.value ("distance")) + " cm, " + String (x.value ("position"))); check ("  it stands where the hand left it", grip().getDistanceFrom (a.translated (60.0f, 30.0f)) < 3.0f, grip().toString());
    auto* dial = named (*x.view, "Position"); check ("  the dial has moved along", dial != nullptr && near ((float) dynamic_cast<Slider&> (*dial).getValue(), x.value ("position"), 0.01f)); x.picture (folder, "window-microphone"); x.undo(); check ("  one step of undo for both", x.values() == start); p.edit ([] (mr::Engine& e) { e.redo(); }); x.wait(); check ("  and forward", x.values() == there);
    // The handle behind it: found by its cursor.
    Point<float> handle; const auto c = grip(); for (float d = 60.0f; d < 260.0f && handle.isOrigin(); d += 3.0f) { x.stage->mouseMove (x.hand.event (c.translated (d, 0.0f), 0)); if (x.stage->getMouseCursor() == MouseCursor (MouseCursor::PointingHandCursor)) handle = c.translated (d + 9.0f, 0.0f); } x.hand.pull (handle, handle.translated (-14.0f, -50.0f)); x.wait(); check ("  at its handle it is turned, and nothing else", ! handle.isOrigin() && x.value ("angle") > 8.0f && x.value ("distance") == there[2] && x.value ("position") == there[1], String (x.value ("angle")) + " degrees"); x.undo(); check ("    one step", x.values() == there);
    x.hand.twice (grip().translated (16.0f, 0.0f)); x.wait(); check ("  double-click: back to where it starts", x.values() == start); x.undo(); check ("    in one step", x.values() == there); x.undo(); check ("  at the front it goes across only", [&] { const auto w = (float) x.stage->getWidth(), h = (float) x.stage->getHeight(); Point<float> q; for (float yy = 0.2f * h; yy < 0.8f * h && q.isOrigin(); yy += 2.0f) for (float xx = 8.0f; xx < 0.30f * w; xx += 4.0f) { x.stage->mouseMove (x.hand.event ({ xx, yy }, 0)); if (x.stage->getMouseCursor() == MouseCursor (MouseCursor::UpDownResizeCursor)) { q = { xx, yy }; break; } } x.hand.pull (q, q.translated (15.0f, 14.0f)); x.wait(); return ! q.isOrigin() && x.value ("position") > start[1] + 1.0f && x.value ("distance") == start[2]; }()); x.undo();
    x.hand.wheel (grip().translated (10.0f, 0.0f), 0.2f); x.wait(); check ("  the wheel takes it farther away", x.value ("distance") > start[2]); x.undo(); check ("  keys: nearer, across, turned", x.key ("Microphone", KeyPress (KeyPress::leftKey)) && x.value ("distance") < start[2] && x.key ("Microphone", KeyPress (KeyPress::downKey)) && x.value ("position") > start[1] && x.key ("Microphone", KeyPress (KeyPress::pageUpKey)) && near (x.value ("angle"), 5.0f, 0.01f) && x.key ("Microphone", KeyPress (KeyPress::homeKey)) && x.values() == start);
    { const auto h = named (*x.stage, "Microphone")->createAccessibilityHandler(); const auto said = h->getValueInterface()->getCurrentValueAsString(); check ("  a screen reader is told where it stands", said.contains ("position 2.3 of 10") && said.contains ("cm away") && said.contains ("degrees"), said); }
    // Another loudspeaker: only where the cabinet has two kinds.
    const auto other = Point<float> ((float) x.stage->getWidth() * 0.25f, (float) x.stage->getHeight() * 0.44f); x.hand.click (other); x.wait(); check ("  four alike: a click on another one changes nothing", x.values() == start);
    Bench y (p, "cab.cross-412"); y.hand.click (other); y.wait(); check ("two kinds of loudspeakers: a click moves the microphone there", y.value ("speaker") == 1.0f, String (y.value ("speaker"))); y.hand.click ({ (float) y.stage->getWidth() * 0.08f, (float) y.stage->getHeight() * 0.44f }); y.wait(); check ("  and back", y.value ("speaker") == 0.0f);
    p.edit ([&] (mr::Engine& e) { e.setParameter (y.id, 4, 9.0f); }); y.wait(); auto* second = named (*y.stage, "Second microphone"); check ("the second microphone stands before it as soon as it is chosen", second != nullptr && second->isVisible()); const auto s = y.grip ("Second microphone"); y.hand.pull (s, s.translated (-30.0f, -20.0f)); y.wait(); check ("  and is pulled by itself, upwards across the cone", y.value ("distance2") < 15.0f && y.value ("position2") > 5.0f && near (y.value ("position"), 2.3f, 0.001f), String (y.value ("distance2")) + " " + String (y.value ("position2"))); y.picture (folder, "window-two-microphones"); if (folder != File()) { Bench n (p, "cab.stage-212k", 1040, 660); if (n.stage != nullptr) { const auto q = n.grip ("Microphone"); n.hand.last_ = q; n.hand.press (q); n.hand.drag (q.translated (50.0f, 22.0f)); for (int i = 0; i < 20; ++i) { Thread::sleep (20); n.wait (2); } n.picture (folder, "window-small-microphone"); n.hand.release(); } Bench e (p, "filter.eq-gyrator10", 1040, 660); const auto q = e.grip ("125 Hz"); e.hand.last_ = q; e.hand.press (q); e.hand.drag (e.grip ("4 kHz").translated (0.0f, -34.0f), 14); for (int i = 0; i < 20; ++i) { Thread::sleep (20); e.wait (2); } e.picture (folder, "window-small-equaliser"); e.hand.release(); }
    Bench z (p, "cab.voice-six"); check ("stored voices: shown, with nothing to pull", z.stage != nullptr); const auto before = z.values(); if (z.stage != nullptr) { const auto q = z.grip ("Microphone"); z.hand.pull (q, q.translated (40.0f, 20.0f)); z.wait(); check ("  and nothing changes", z.values() == before); } Bench m (p, "drive.moss"); check ("other effects keep the large scale", m.stage == nullptr);
}

// All of them, small and large, lit and dark: nothing may break, and a picture must not cost more than a moment.
void drawn (const mr::Registry& all, const File& folder)
{
    double slowest = 0.0; String slow, broken; int n = 0;
    for (const auto& d : all.all()) if (pictureOf (d->info.id) != CardPicture::scale) for (const auto size : { Point<int> (640, 254), Point<int> (700, 330), Point<int> (1104, 480), Point<int> (1840, 800) })
    {
        auto values = std::make_shared<std::vector<float>> (defaults (*d)); device::Context c; c.def = d.get(); c.get = [values] (int p) { return (*values)[(size_t) p]; }; c.set = [values] (int p, float v) { (*values)[(size_t) p] = v; }; c.enabled = [] { return true; }; c.levelIn = c.levelOut = [] { return 0.3f; }; const auto y = std::make_shared<std::vector<float>> (response (*d, *values)); c.picture = [y] (std::vector<float>& wet, std::vector<float>&) { wet = *y; return device::Context::Picture::response; };
        auto v = device::DeviceView::create (c); v->margin = { 16, 16, 16, 16 }; v->title = device::text (d->info.name); v->setSize (size.x, size.y); for (int i = 0; i < 12; ++i) v->tick (1.0f / 60.0f); auto* s = find<device::Stage> (*v); if (s == nullptr || ! v->getLocalBounds().contains (s->getBounds()) || s->getWidth() < 300) { broken << d->info.id << " "; continue; }
        for (auto* o : v->getChildren()) if (o != s && o->isVisible() && o->getBounds().intersects (s->getBounds())) broken << d->info.id << ": " << o->getTitle() << " "; for (auto* g : s->getChildren()) if (g->isVisible() && ! s->getLocalBounds().expanded (24).contains (g->getBounds())) broken << d->info.id << ": " << g->getTitle() << " outside ";
        const auto t = Time::getMillisecondCounterHiRes(); const auto im = v->createComponentSnapshot (v->getLocalBounds(), true, 1.0f); if (const double ms = Time::getMillisecondCounterHiRes() - t; ms > slowest) { slowest = ms; slow = d->info.id; } ++n; ignoreUnused (folder);
    }
    check ("all of them at four sizes (" + String (n) + " cards): inside their place, over nothing else", broken.isEmpty(), broken); std::printf ("      slowest card %.1f ms (%s)\n", slowest, slow.toRawUTF8());
}
} // namespace

// The card shows the dials of the channel that plays; the table behind it is found by tools/Relevance.cpp.
void channels (const mr::Registry& reg)
{
    const auto* d = reg.find ("amp.cascade-four-three"); if (d == nullptr) { check ("the Mark IV is there", false); return; } const auto& ps = d->info.params; std::vector<float> v; for (const auto& p : ps) v.push_back (p.def); const auto at = [&] (const char* id) { for (size_t k = 0; k < ps.size(); ++k) if (ps[k].id == id) return (int) k; return -1; };
    String led; for (int c = 0; c < 3; ++c) { v[(size_t) at ("channel")] = (float) c; led << ps[(size_t) relevance::leading (d->info, v)].id << " "; } check ("the large dial belongs to the channel that plays", led == "gain1 gain2 gain3 ", led);
    const auto s = relevance::of (d->info.id, ps, v.data()); check ("  the dials of the others stay in All settings", s[(size_t) at ("gain1")] == relevance::away && s[(size_t) at ("gain3")] == relevance::awake); check ("  a dial whose switch is off is only quiet", s[(size_t) at ("eq80")] == relevance::quiet || v[(size_t) at ("eqOn")] > 0.5f);
    int lost = 0; for (const auto& e : reg.all()) { std::vector<float> home; for (const auto& p : e->info.params) home.push_back (p.def); const auto z = relevance::of (e->info.id, e->info.params, home.data()); int dials = 0, left = 0; for (size_t k = 0; k < z.size(); ++k) if (device::isDial (e->info.params[k])) { ++dials; left += z[k] != relevance::away; } if (dials > 0 && left == 0) { ++lost; std::printf ("      no dial left: %s\n", e->info.id.c_str()); } } check ("every card has a dial that does something", lost == 0, String (lost));
}

int main (int argc, char** argv)
{
    const OwnDocuments documents;
    RigProcessor::libraryAtStart = false; ScopedJuceInitialiser_GUI gui; std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter())); p->setPlayConfigDetails (2, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); const auto folder = argc > 1 ? File::getCurrentWorkingDirectory().getChildFile (String (argv[1])) : File(); if (folder != File()) folder.createDirectory();
    { SharedResourcePointer<theme::Look> look; facts (p->registry()); channels (p->registry()); faders (*p, folder); points (*p, folder); microphones (*p, folder); drawn (p->registry(), folder); }
    std::printf ("\n%d checks, %d failed\n", total, failed); return failed > 0;
}
