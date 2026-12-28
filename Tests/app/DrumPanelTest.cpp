// Operates every control of the drum machine with a mouse that is not there and asks the
// engine what came of it. Controls are found the way a player finds them: by their tooltip.
// Saves pictures of the page when a folder is given:  DrumPanelTest [folder]
#include "OwnDocuments.h"
#include "../../Source/plugin/PluginEditor.h"
#include <cstdio>
#include <map>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
// The line at the lower edge belongs to the editor alone. The test has to read it.
Toast& toastOf (RigEditor&);
template <Toast RigEditor::* M> struct Peep { friend Toast& toastOf (RigEditor& e) { return e.*M; } };
template struct Peep<&RigEditor::toast_>;
// In DrumPanel.cpp: how a menu gets onto the screen. Here it only reaches the test.
extern std::function<void (juce::PopupMenu&, const juce::PopupMenu::Options&, std::function<void (int)>)> showDrumMenu;
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }    // Windows and Linux
using namespace juce;

namespace
{
int total = 0, failed = 0;
void check (const String& name, bool ok, const String& seen = {}) { ++total; failed += ! ok; std::printf ("%s  %s%s\n", ok ? "ok  " : "FAIL", name.toRawUTF8(), ok || seen.isEmpty() ? "" : (" [" + seen + "]").toRawUTF8()); std::fflush (stdout); }

using P = Point<float>;
using R = Rectangle<float>;
std::unique_ptr<RigProcessor> makeProcessor()
{
    std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter()));
    p->setPlayConfigDetails (2, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); p->loadStarter (0); return p;
}

struct Page
{
    RigProcessor& rig; std::unique_ptr<Panel> panel; P from {}; bool moved = false;
    PopupMenu menu; std::function<void (int)> answer;               // the last menu that was asked for
    std::map<String, R> area;                                       // every control by its tooltip
    std::vector<float> columns;                                     // the middle of every step
    theme::Segments *parts = nullptr, *views = nullptr;              // two controls that are parts of their own on the page

    Page (RigProcessor& p, RigEditor& e, int w, int h) : rig (p), panel (makeDrumPanel (e))
    {
        showDrumMenu = [this] (PopupMenu& m, const PopupMenu::Options&, std::function<void (int)> f) { menu = m; answer = std::move (f); };
        for (auto* c : panel->getChildren()) if (auto* s = dynamic_cast<theme::Segments*> (c)) (s->getTitle() == "Part" ? parts : views) = s;
        resize (w, h);
    }
    // Steps, pads or mixer: what lies between the bar at the top and the knobs.
    enum View { stepView, padView, mixerView };
    P viewKey (int v) const { return views->getBounds().toFloat().getTopLeft().translated ((float) views->getWidth() * ((float) v + 0.5f) / 3.0f, (float) views->getHeight() * 0.5f); }
    void show (View v) { click (viewKey (v)); settle(); look(); }
    theme::Segments* over (P p) const { for (auto* s : { parts, views }) if (s->getBounds().toFloat().contains (p)) return s; return nullptr; }
    float left() const { return jmax (0.0f, ((float) panel->getWidth() - 1560.0f) * 0.5f); }       // a large window has more space at both sides
    float listY() const { return 36.0f + (panel->getHeight() > 640 ? 24.0f : 16.0f) + 14.0f; }       // the line above a list: the way back, and the genres
    void resize (int w, int h) { panel->setSize (w, h); panel->sync(); panel->open(); settle(); look(); }
    // The page comes to rest. Sound goes on as in the app, but in the music hardly any time passes.
    void settle() { for (int i = 0; i < 40; ++i) { block (16); panel->tick(); } }
    void silence (int ticks) { for (int i = 0; i < ticks; ++i) panel->tick(); }         // no block of sound: the device is gone
    void block (int n) { AudioBuffer<float> b (2, n); MidiBuffer m; b.clear(); rig.processBlock (b, m); }

    template <typename Fn> auto drums (Fn&& fn) { return rig.edit ([&] (mr::Engine& e) { return fn (e.drums()); }); }
    std::string json() { return rig.edit ([] (mr::Engine& e) { return e.drumsToJson(); }); }
    mr::DrumPattern pattern() { return drums ([] (auto& d) { return d.pattern (d.selectedPattern()); }); }
    mr::DrumTrack track (int t) { return drums ([&] (auto& d) { return d.pattern (d.selectedPattern()).sections[(size_t) d.variation()].tracks[(size_t) t]; }); }
    mr::DrumStatus status() { return drums ([] (auto& d) { return d.status(); }); }

    // Time passes: sound is made and the page is drawn on, as in the app.
    void play (double seconds) { AudioBuffer<float> b (2, 256); MidiBuffer m; const int n = roundToInt (seconds * 48000.0 / 256.0); for (int i = 0; i < n; ++i) { b.clear(); rig.processBlock (b, m); if (i % 6 == 5) panel->tick(); } panel->tick(); }
    template <typename Fn> double until (Fn&& there, double most) { double t = 0.0; while (t < most && ! there()) { play (0.0107); t += 0.0107; } return t; }

    MouseEvent event (P p, int mods = ModifierKeys::leftButtonModifier, int clicks = 1) const
    { return { Desktop::getInstance().getMainMouseSource(), p, ModifierKeys (mods), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, panel.get(), panel.get(), Time::getCurrentTime(), from, Time::getCurrentTime(), clicks, moved }; }
    void hover (P p) { from = p; moved = false; panel->mouseMove (event (p, 0)); }
    void press (P p, int mods = ModifierKeys::leftButtonModifier, int clicks = 1) { if (auto* s = over (p)) { if (clicks == 1) s->mouseDown (event (p, mods).getEventRelativeTo (s).withNewPosition (p - s->getPosition().toFloat())); from = p; moved = false; onSegments = true; return; } onSegments = false; hover (p); panel->mouseDown (event (p, mods, clicks)); }
    bool onSegments = false;
    void drag (P p) { moved = true; const P a = from; for (int i = 1; i <= 8; ++i) panel->mouseDrag (event (a + (p - a) * ((float) i / 8.0f))); }
    void release (P p) { if (! onSegments) panel->mouseUp (event (p)); }
    void click (P p) { press (p); release (p); }
    void pull (P a, P b) { press (a); drag (b); release (b); }
    void twice (P p) { click (p); press (p, ModifierKeys::leftButtonModifier, 2); release (p); if (! onSegments) panel->mouseDoubleClick (event (p, ModifierKeys::leftButtonModifier, 2)); }
    void wheel (P p, float notches) { hover (p); MouseWheelDetails w {}; w.deltaY = notches * 120.0f / 256.0f; panel->mouseWheelMove (event (p, 0), w); }

    String tip (P p) { if (auto* s = over (p)) { const int n = s == parts ? 4 : 3, i = jlimit (0, n - 1, (int) ((p.x - (float) s->getX()) * (float) n / (float) s->getWidth())); return s == views ? s->getTooltip() : "Part " + String::charToString ((juce_wchar) ('A' + i)) + s->getTooltip().substring (6); } hover (p); return dynamic_cast<TooltipClient&> (*panel).getTooltip(); }
    void look()
    {
        area.clear();
        for (float y = 1.5f; y < (float) panel->getHeight(); y += 3.0f) for (float x = 1.5f; x < (float) panel->getWidth(); x += 3.0f)
            if (const auto t = tip ({ x, y }); t.isNotEmpty()) { const auto r = R (2.0f, 2.0f).withCentre ({ x, y }); const auto it = area.find (t); if (it == area.end()) area[t] = r; else it->second = it->second.getUnion (r); }
        panel->mouseExit (event ({}));
    }
    R at (const String& start) const { for (auto& [t, r] : area) if (t.startsWith (start)) return r; return {}; }
    bool has (const String& start) const { return ! at (start).isEmpty(); }
    P mid (const String& start) const { return at (start).getCentre(); }
    int count (const String& part) const { int n = 0; for (auto& [t, r] : area) n += t.contains (part); return n; }

    // Where the button above a list ends that leads back to the steps.
    float backEnd() { float x = left() + 5.0f; while (x < left() + 300.0f && tip ({ x, listY() }) == "Go back to the steps") x += 1.0f; return x; }
    P firstCard() { P c (left() + 60.0f, 80.0f); while (c.y < 260.0f && ! tip (c).startsWith ("Click to choose this pattern")) c.y += 2.0f; return c.translated (0.0f, 12.0f); }
    float rowOf (int t) const { return mid ("Click to hear " + String (mr::drumSoundName (t))).y; }
    // A click on every place of a row that is empty shows which step lies where.
    void measure (int t)
    {
        columns.clear(); const float y = rowOf (t), x0 = at ("Hear only " + String (mr::drumSoundName (t))).getRight() + 3.0f; std::map<int, std::pair<float, float>> found;
        for (float x = x0; x < (float) panel->getWidth() - 1.0f; x += 3.0f)
        {
            const auto before = track (t); click ({ x, y }); const auto after = track (t);
            for (int i = 0; i < mr::kDrumSteps; ++i) if (before.steps[(size_t) i].velocity == 0 && after.steps[(size_t) i].velocity > 0) { if (found.count (i) == 0) found[i] = { x, x }; else found[i].second = x; }
            if (! (before == after)) click ({ x, y });
        }
        for (auto& [i, x] : found) { columns.resize ((size_t) i + 1, -1.0f); columns[(size_t) i] = (x.first + x.second) * 0.5f; }
    }
    P step (int t, int i) const { return { columns[(size_t) i], rowOf (t) }; }

    // Right-click on a step and the line of the menu with these words, in a submenu or not.
    static int idOf (const PopupMenu& m, const String& words) { for (PopupMenu::MenuItemIterator it (m); it.next();) { auto& i = it.getItem(); if (i.subMenu != nullptr) { if (const int id = idOf (*i.subMenu, words); id != 0) return id; } else if (i.isEnabled && i.itemID != 0 && i.text == words) return i.itemID; } return 0; }
    static String tick (const PopupMenu& m) { String s; for (PopupMenu::MenuItemIterator it (m); it.next();) { auto& i = it.getItem(); if (i.subMenu != nullptr) s << tick (*i.subMenu); else if (i.isTicked) s << i.text << ","; } return s; }
    bool choose (P p, const String& words)
    {
        answer = {}; press (p, ModifierKeys::rightButtonModifier); release (p); if (answer == nullptr) return false;
        const int id = idOf (menu, words); if (id == 0) return false; answer (id); return true;
    }

    Image picture() { Image im (Image::RGB, panel->getWidth(), panel->getHeight(), true); Graphics g (im); g.fillAll (theme::panel); g.drawImageAt (panel->createComponentSnapshot (panel->getLocalBounds(), true, 1.0f), 0, 0); return im; }
    void save (const File& f) { f.getParentDirectory().createDirectory(); f.deleteFile(); if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (picture(), *o); }
};
int differs (const Image& a, const Image& b) { int n = 0; for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) n += a.getPixelAt (x, y) != b.getPixelAt (x, y); return n; }
// Whether the window says something.
template <typename Fn> bool speaks (RigEditor& e, Fn&& fn) { toastOf (e).hide(); fn(); return toastOf (e).text().isNotEmpty(); }

// A window that is not there, for the keyboard and the way it takes from the page to the window.
struct Glass : ComponentPeer
{
    using ComponentPeer::ComponentPeer;
    using ComponentPeer::localToGlobal;
    using ComponentPeer::globalToLocal;
    Rectangle<int> at;
    void* getNativeHandle() const override                    { return nullptr; }
    void setVisible (bool) override                           {}
    void setTitle (const String&) override                    {}
    void setBounds (const Rectangle<int>& r, bool) override   { at = r; }
    Rectangle<int> getBounds() const override                 { return at; }
    Point<float> localToGlobal (Point<float> p) override      { return p + at.getPosition().toFloat(); }
    Point<float> globalToLocal (Point<float> p) override      { return p - at.getPosition().toFloat(); }
    void setMinimised (bool) override                         {}
    bool isMinimised() const override                         { return false; }
    bool isShowing() const override                           { return true; }
    void setFullScreen (bool) override                        {}
    bool isFullScreen() const override                        { return false; }
    void setIcon (const Image&) override                      {}
    bool contains (Point<int> p, bool) const override         { return at.withZeroOrigin().contains (p); }
    OptionalBorderSize getFrameSizeIfPresent() const override { return {}; }
    BorderSize<int> getFrameSize() const override             { return {}; }
    bool setAlwaysOnTop (bool) override                       { return true; }
    void toFront (bool) override                              {}
    void toBehind (ComponentPeer*) override                   {}
    bool isFocused() const override                           { return true; }
    void grabFocus() override                                 {}
    void repaint (const Rectangle<int>&) override             {}
    void performAnyPendingRepaintsNow() override              {}
    void setAlpha (float) override                            {}
    StringArray getAvailableRenderingEngines() override       { return { "none" }; }
    void textInputRequired (Point<int>, TextInputTarget&) override {}
};
struct Window : Component
{
    ~Window() override { removeFromDesktop(); }
    ComponentPeer* createNewPeer (const DesktopWindowOptions& o) override { return new Glass (*this, o.getStyleFlags()); }
    int64 clock = 1000000;
    void mouse (Component& c, P p, bool down) { getPeer()->handleMouseEvent (MouseInputSource::InputSourceType::mouse, getLocalPoint (&c, p), ModifierKeys (down ? ModifierKeys::leftButtonModifier : 0), 0.0f, 0.0f, clock += 20); }
    void click (Component& c, P p)            { clock += 2000; mouse (c, p, false); mouse (c, p, true); mouse (c, p, false); }
    void drag (Component& c, P a, P b)        { clock += 2000; mouse (c, a, false); mouse (c, a, true); for (int i = 1; i <= 8; ++i) mouse (c, a + (b - a) * ((float) i / 8.0f), true); mouse (c, b, false); }
    void key (const KeyPress& k)              { getPeer()->handleKeyPress (k); for (int i = 0; i < 60 && detail::dispatchNextMessageOnSystemQueue (true); ++i) {} }     // a button is pressed by a message
};
// What is written where: the page is drawn with a renderer that notes the letters.
struct Word { String text; R at; };
struct Reader : LowLevelGraphicsSoftwareRenderer
{
    using Base = LowLevelGraphicsSoftwareRenderer; explicit Reader (const Image& i) : Base (i) {}
    std::vector<Word> words; std::vector<Point<int>> origins { Point<int>() };
    void setOrigin (Point<int> o) override { origins.back() += o; Base::setOrigin (o); }
    void saveState() override              { origins.push_back (origins.back()); Base::saveState(); }
    void restoreState() override           { origins.pop_back(); Base::restoreState(); }
    void drawGlyphs (Span<const uint16_t> glyphs, Span<const P> places, const AffineTransform& t) override
    {
        const Font f = getFont(); const auto face = f.getTypefacePtr(); if (face == nullptr || glyphs.empty()) return;
        static std::map<const Typeface*, std::map<int, juce_wchar>> known; auto& letters = known[face.get()]; if (letters.empty()) for (juce_wchar c = 32; c < 0x180; ++c) if (const auto g = face->getNominalGlyphForCodepoint (c)) letters.emplace ((int) *g, c);
        String s; for (const int g : glyphs) s << String::charToString (letters.count (g) > 0 ? letters[g] : (juce_wchar) '?'); s = s.trimEnd(); const auto at = places.front().transformedBy (t) + origins.back().toFloat();
        words.push_back ({ s, { at.x, at.y - f.getHeight() * 0.53f, GlyphArrangement::getStringWidth (f, s), f.getHeight() * 0.53f } });
    }
};
std::vector<Word> read (Component& c) { Image im (Image::RGB, c.getWidth(), c.getHeight(), true, SoftwareImageType()); Reader r (im); { Graphics g (r); c.paintEntireComponent (g, false); } return std::move (r.words); }
struct Host : AudioPlayHead { double bpm = 90.0; Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); i.setPpqPosition (0.0); i.setIsPlaying (true); return i; } };

const char* kKnobTips[] { "Delays every", "How much of the room", "Volume of the whole", "Bass of", "Treble of", "Compression of", "Small differences" };
const mr::DrumParam kKnobParams[] { mr::DrumParam::count, mr::DrumParam::room, mr::DrumParam::level, mr::DrumParam::low, mr::DrumParam::high, mr::DrumParam::compThreshold, mr::DrumParam::humanize };
String name (int sound) { return mr::drumSoundName (sound); }
constexpr int clap = mr::kClap;

// --- no sound ------------------------------------------------------------------------------
void withoutSound()
{
    auto r = makeProcessor(); RigEditor e (*r); Page x (*r, e, 968, 544); x.play (0.1); x.settle(); x.look(); const P start = x.mid ("Start the drums"), kick = x.mid ("Click to hear Kick"), snare = x.mid ("Click to hear Snare");
    const auto hits = [&] { return x.drums ([] (auto& d) { int n = 0; for (int s = 0; s < mr::kNumDrumSounds; ++s) n += (int) d.hitCount (s); return n; }); }; const auto rest = x.picture();
    x.silence (20); x.panel->mouseExit (x.event ({})); x.silence (20); const auto dead = x.picture(); check ("no sound: Start looks different and its tooltip says why", differs (rest, dead) > 500 && x.tip (start).startsWith ("No sound is running"));
    const bool said = speaks (e, [&] { x.click (start); }); x.silence (2); x.panel->mouseExit (x.event ({})); check ("  a press is answered, on the page and in the window's line", said && differs (dead, x.picture()) > 200, String (differs (dead, x.picture())));
    x.click (start); x.click (start); check ("  pads say so too", speaks (e, [&] { x.click (kick); }) && speaks (e, [&] { x.click (snare); })); const int before = hits(); x.play (2.0); check ("  nothing of it is played when the sound comes back", ! x.status().running && ! x.status().armed && hits() == before);
    x.look(); check ("  Start is itself again", x.has ("Start the drums")); x.click (start); x.play (0.5); check ("  and works", x.status().running && hits() > before);
    x.silence (20); check ("the sound goes away while the drums play: the page does not go on as if nothing had happened", x.tip (start).startsWith ("No sound is running")); x.play (0.2); check ("  it comes back: they go on", x.status().running && x.tip (start).startsWith ("Plays an ending"));
    x.drums ([] (auto& d) { d.stop(); }); x.play (0.1); x.click (start); const bool late = speaks (e, [&] { x.silence (20); }); x.play (2.0); check ("Start pressed just as the sound goes away: said, and not played later", late && ! x.status().running && ! x.status().armed);
    x.play (0.1); x.click (start); x.play (0.1); x.silence (3); x.play (0.1); check ("a short gap does not matter", x.status().running && x.tip (start).startsWith ("Plays an ending"));
    x.drums ([] (auto& d) { d.stop(); }); x.play (0.5); const int then = hits(); x.click (kick); x.click (kick); x.click (snare); const bool told = speaks (e, [&] { x.silence (20); }); x.play (2.0); check ("pads pressed just as the sound goes away: said, and not played later", told && hits() == then && ! x.status().running, String (hits() - then) + " strokes");
    // The last block came after the page had looked at the meter: seeing it later is no sign that the press was taken.
    for (const P& q : { kick, start }) { x.play (0.1); const int was = hits(); x.block (256); x.click (q); const bool heard = speaks (e, [&] { x.silence (20); }); x.play (2.0); check (String ("  also in the moment after the very last block: ") + (q == start ? "Start" : "a pad"), heard && hits() == was && ! x.status().running, String (hits() - was) + " strokes"); x.drums ([] (auto& d) { d.stop(); }); x.play (0.5); }
    { const int was = hits(); x.silence (20); x.block (256); x.click (kick); x.play (0.1); check ("  a pad pressed right after the sound has come back plays", hits() == was + 1, String (hits() - was)); }
    const int again = hits(); x.click (kick); x.play (0.1); check ("  and then they play again", hits() == again + 1, String (hits() - again)); x.click (start); x.play (0.5); x.click (kick); x.silence (20); x.play (0.2); check ("  drums that were running go on", x.status().running);
}

// In the desktop app Space starts and stops the drums, whether the page was clicked before or its tab was just opened.
void spaceInTheApp()
{
    for (const bool clicked : { false, true })
    {
        auto r = makeProcessor(); Window window; RigEditor e (*r); window.addAndMakeVisible (e); e.setSize (1040, 660); window.setSize (1040, 660); window.setVisible (true); window.addToDesktop (0); e.refresh();
        window.getPeer()->handleFocusGain();                                  // as the system does it when a window comes to the front: without it no key reaches anything
        theme::Segments* tabs = nullptr; for (auto* c : e.getChildren()) if (c->getTitle() == "Places") tabs = dynamic_cast<theme::Segments*> (c);
        window.click (*tabs, { (float) tabs->getWidth() * 3.5f / 5.0f, (float) tabs->getHeight() * 0.5f }); Panel* own = nullptr; for (auto* c : e.getChildren()) if (auto* q = dynamic_cast<Panel*> (c); q != nullptr && q->isVisible()) own = q;
        const auto play = [&] (double seconds) { AudioBuffer<float> b (2, 256); MidiBuffer m; for (int i = 0; i < roundToInt (seconds * 187.5); ++i) { b.clear(); r->processBlock (b, m); if (i % 6 == 5) own->tick(); } own->tick(); }; const auto silence = [&] { for (int i = 0; i < 40; ++i) own->tick(); };
        const auto runs = [&] { return r->edit ([] (mr::Engine& x) { return x.drums().status().running || x.drums().status().armed; }); }; const auto space = [&] { return window.getPeer()->handleKeyPress (KeyPress (KeyPress::spaceKey)); }; const auto shot = [&] { return own->createComponentSnapshot (own->getLocalBounds(), true, 1.0f); };
        const String how = clicked ? " (after a click on the page)" : " (the tab was just opened)"; play (0.2); if (clicked) window.click (*own, { 500.0f, 34.0f }); if (clicked) window.click (*own, { 500.0f, 34.0f }); play (0.2);
        const bool host = ! space(); play (0.2); check ("in a DAW Space is the DAW's" + how, host && ! runs());
        const auto plugin = std::exchange (JUCEApplicationBase::createInstance, [] () -> JUCEApplicationBase* { return nullptr; });     // now it is the app
        const bool taken = space(); play (0.3); const bool on = runs(); space(); play (0.05); const bool ending = runs(); space(); play (0.1); check ("in the app Space starts the drums, stops them with an ending, or at once" + how, taken && on && ending && ! runs());
        silence(); const auto before = shot(); const bool said = speaks (e, [&] { space(); }); own->tick(); check ("  without sound it says why, and the page moves" + how, said && differs (before, shot()) > 200); play (1.0); check ("  and nothing starts by itself when the sound comes back" + how, ! runs());
        space(); const bool late = speaks (e, silence); play (1.0); check ("  nor when it was pressed just as the sound went away" + how, late && ! runs()); space(); play (0.3); check ("  then it works again" + how, runs());
        JUCEApplicationBase::createInstance = plugin;
    }
}

// --- names ---------------------------------------------------------------------------------
void kitNames()
{
    auto r = makeProcessor(); RigEditor e (*r); Page x (*r, e, 968, 544); const int n = mr::DrumMachine::numKits(); StringArray names; for (int i = 0; i < n; ++i) names.add (mr::DrumMachine::kitInfo (i).name);
    for (const auto size : { Point<int> (968, 492), Point<int> (968, 544), Point<int> (1232, 696), Point<int> (1840, 900) })
    {
        x.resize (size.x, size.y); x.click (x.mid ("Choose a drum kit")); x.settle(); String all; for (auto& word : read (*x.panel)) if (word.at.getY() > 90.0f) all << word.text << " "; StringArray bad; for (auto& name : names) if (! all.contains (name)) bad.add (name);
        check ("every name is whole in the list of kits at " + String (size.x) + " x " + String (size.y), bad.isEmpty(), bad.joinIntoString (", ") + " in: " + all); x.panel->keyPressed (KeyPress (KeyPress::escapeKey)); x.settle();
    }
}

// --- taking back ---------------------------------------------------------------------------
void takingBack()
{
    for (const auto size : { Point<int> (968, 492), Point<int> (968, 544), Point<int> (1232, 696), Point<int> (1840, 900) })
    {
        auto r = makeProcessor(); RigEditor e (*r); Page x (*r, e, size.x, size.y); const String in = " at " + String (size.x) + " x " + String (size.y); x.play (0.05); x.settle(); x.look(); const auto original = x.pattern();
        P u, d2; const auto undo = [&] { x.click (u); }; const auto redo = [&] { x.click (d2); };
        check ("nothing to take back: no buttons for it" + in, ! x.has ("Undo the last") && ! x.has ("Redo") && ! x.has ("Restore the original"));
        x.measure (clap); x.look(); check ("after a change there are buttons for it" + in, x.has ("Undo the last change") && x.has ("Nothing to redo")); u = x.mid ("Undo the last change"); d2 = x.mid ("Nothing to redo"); while (x.tip (u).startsWith ("Undo the last change")) undo(); const float y = x.rowOf (0), x0 = x.columns.front(), x1 = x.columns.back(); std::vector<mr::DrumPattern> was { x.pattern() };
        x.pull ({ x0, y }, { x1, y }); check ("one careless drag empties the kick row" + in, x.track (0).silent()); undo(); check ("  Undo brings it back whole", x.track (0) == original.sections[0].tracks[0]); redo(); check ("  Redo", x.track (0).silent()); undo();
    
        // Everything that changes a pattern, each one step back however many steps of the grid it touched.
        const auto done = [&] (const String& what, bool ok) { const bool one = ! (x.pattern() == was.back()); if (! ok || ! one) check ("  " + what, false); was.push_back (x.pattern()); };
        x.pull (x.step (clap, 1), x.step (clap, 12)); done ("drawing", true); x.pull (x.step (clap, 3), x.step (clap, 3).translated (0.0f, 30.0f)); done ("volume", true); x.click (x.step (clap, 5)); done ("a click", true);
        done ("hits", x.choose (x.step (clap, 2), "3 hits")); done ("chance", x.choose (x.step (clap, 2), "50% of the time")); done ("timing", x.choose (x.step (clap, 2), "20% late")); done ("clear step", x.choose (x.step (clap, 2), "Clear this step")); done ("row length", x.choose (x.step (clap, 1), "12 steps")); done ("clear row", x.choose (x.step (clap, 1), "Clear the row"));
        x.look(); const P swing = x.mid ("Delays every"); x.pull (swing, swing.translated (0.0f, -30.0f)); done ("Swing", true); x.twice (swing); done ("Swing back to 50%", x.pattern().swing == 50.0f);
        for (int i = 0; i < 5; ++i) x.wheel (swing, 1.0f); done ("Swing with the wheel", x.pattern().swing > 55.0f);
        x.drums ([] (auto& d) { d.setVariation (1); }); x.settle(); x.look(); x.pull ({ x0, x.rowOf (1) }, { x1, x.rowOf (1) }); done ("part B", true); x.drums ([] (auto& d) { d.setVariation (0); }); x.settle();
        int right = 0; const int n = (int) was.size() - 1; for (int i = n - 1; i >= 0; --i) { if (i == n - 1) check ("  a change in another part: the window says which" + in, speaks (e, undo)); else undo(); right += x.pattern() == was[(size_t) i]; } check ("each of " + String (n) + " different changes is one Undo" + in, right == n, String (right)); check ("  then nothing is left to undo", x.pattern() == original && x.tip (u).startsWith ("Nothing to undo"));
        undo(); check ("  one more press changes nothing", x.pattern() == original);
        right = 0; for (int i = 1; i <= n; ++i) { redo(); right += x.pattern() == was[(size_t) i]; } check ("  and Redo brings all of them again", right == n, String (right));
        const P reset = x.mid ("Restore the original"); x.click (reset); check ("Reset: the original pattern" + in, x.pattern() == original); check ("  the button is gone then", ! x.tip (reset).startsWith ("Restore the original")); undo(); check ("  and Reset can be undone", x.pattern() == was.back());
        check ("right-click: Undo the last change", x.choose (x.step (clap, 0), "Undo the last change")); check ("right-click: Restore the original pattern", x.choose (x.step (clap, 0), "Restore the original pattern") && x.pattern() == original && ! x.choose (x.step (clap, 0), "Restore the original pattern"));
    }
}

void takingBackAndProjects()
{
    // What a project brings with it, and what belongs to another pattern.
    auto r = makeProcessor(); RigEditor e (*r); Page x (*r, e, 968, 544); x.play (0.05); x.settle(); x.look(); const auto original = x.pattern(); MemoryBlock clean; r->getStateInformation (clean); const float y = x.rowOf (0); x.pull ({ 200.0f, y }, { 970.0f, y }); const auto mine = x.pattern(); MemoryBlock changed; r->getStateInformation (changed);
    x.drums ([] (auto& d) { d.selectPattern (4); }); x.settle(); x.look(); const auto other = x.pattern(); check ("another pattern has nothing to undo", ! x.has ("Undo the last") && ! x.has ("Restore the original")); x.panel->keyPressed (KeyPress ('z', ModifierKeys::commandModifier, 0)); check ("  and Ctrl+Z leaves it alone", x.pattern() == other);
    x.drums ([] (auto& d) { d.selectPattern (0); }); x.settle(); x.look(); check ("  back at the first one it is still there", x.has ("Undo the last change"));
    r->setStateInformation (clean.getData(), (int) clean.getSize()); x.settle(); x.look(); check ("a project was opened: its pattern is not overwritten by an old Undo", x.pattern() == original && ! x.has ("Undo the last")); x.panel->keyPressed (KeyPress ('z', ModifierKeys::commandModifier, 0)); check ("  nor with Ctrl+Z", x.pattern() == original);
    auto q = makeProcessor(); q->setStateInformation (changed.getData(), (int) changed.getSize()); RigEditor f (*q); Page z (*q, f, 968, 544); z.play (0.05); z.settle(); z.look(); check ("a project with an edited pattern offers the original", z.pattern() == mine && z.has ("Restore the original") && ! z.has ("  Undo")); z.click (z.mid ("Restore the original")); check ("  and brings it", z.pattern() == original);
    z.drums ([] (auto& d) { auto own = mr::DrumPattern::blank(); own.id = "own"; own.name = "Mine"; d.selectPattern (d.addPattern (own)); }); z.settle(); z.look(); z.click ({ 300.0f, z.rowOf (0) }); z.look(); check ("a pattern of one's own: Undo, but no original", z.has ("Undo the last change") && ! z.has ("Restore the original"));
}

void keysInTheWindow()
{
    // The real way of a key: from the page to the window.
    auto r = makeProcessor(); r->edit ([] (mr::Engine& x) { x.addBlock ("drive.moss", { 0, 0 }); }); Window window; RigEditor e (*r); window.addAndMakeVisible (e); e.setSize (1040, 660); window.setSize (1040, 660); window.setVisible (true); window.addToDesktop (0); e.refresh();
    theme::Segments* tabs = nullptr; for (auto* c : e.getChildren()) if (c->getTitle() == "Places") tabs = dynamic_cast<theme::Segments*> (c);
    window.click (*tabs, { (float) tabs->getWidth() * 3.5f / 5.0f, (float) tabs->getHeight() * 0.5f }); Panel* own = nullptr; for (auto* c : e.getChildren()) if (auto* q = dynamic_cast<Panel*> (c); q != nullptr && q->isVisible()) own = q;
    const auto kick = [&] { return r->edit ([] (mr::Engine& x) { return x.drums().pattern (x.drums().selectedPattern()).sections[0].tracks[0]; }); }; const auto effects = [&] { return (int) r->edit ([] (mr::Engine& x) { return x.state().blocks.size(); }); };
    const auto whole = kick(); const int blocks = effects(); const KeyPress undo ('z', ModifierKeys::commandModifier, 0), redo ('y', ModifierKeys::commandModifier, 0);
    window.drag (*own, { 200.0f, 96.0f }, { 970.0f, 96.0f }); const bool gone = kick().silent(); window.key (undo); check ("in the window: a drag empties the row, Ctrl+Z brings it back and leaves the effects alone", gone && kick() == whole && effects() == blocks, String ((int) gone) + " " + String (effects()) + " of " + String (blocks));
    window.key (redo); check ("  Ctrl+Y", kick().silent() && effects() == blocks); window.key (undo); window.key (undo); check ("  one Ctrl+Z too many does not touch the effects either", kick() == whole && effects() == blocks);
    const int scene = r->edit ([] (mr::Engine& x) { x.storeScene (2); x.recallScene (0); return x.state().activeScene; }); window.key (KeyPress ('3', ModifierKeys(), '3')); check ("  the digits still reach the window", r->edit ([] (mr::Engine& x) { return x.state().activeScene; }) == 2 && scene != 2);
}

// --- the part changes under the hand -------------------------------------------------------
void partChanges()
{
    const auto fresh = [&] (Page& x) { x.settle(); const auto a = x.picture(); x.panel->sync(); x.settle(); return differs (a, x.picture()) == 0; };
    auto r = makeProcessor(); RigEditor e (*r); Page x (*r, e, 1232, 696); x.play (0.05); x.settle(); x.look(); const auto original = x.pattern(); const auto columnsOf = [&] (const mr::DrumPattern& q, int v) { return roundToInt (q.meter.quarters() * q.sections[(size_t) v].stepsPerQuarter) * q.sections[(size_t) v].bars; };
    const P knob = x.mid ("How much of the room"); x.press (knob); x.moved = true; x.panel->mouseDrag (x.event (knob.translated (0.0f, -5.0f))); x.drums ([] (auto& d) { d.command (mr::DrumCommand::variationD); }); x.panel->mouseDrag (x.event (knob.translated (0.0f, -8.0f))); x.picture(); x.release (knob); x.panel->mouseExit (x.event ({}));
    check ("part D has more steps than part A here", columnsOf (original, 3) > columnsOf (original, 0)); check ("a pedal brings part D while a knob is turned: the steps are laid out for it", fresh (x));
    int longest = -1, from = 0, to = 0, most = 0; x.drums ([&] (auto& d) { for (int i = 0; i < d.numPatterns(); ++i) { const auto q = d.pattern (i); for (int a = 0; a < 4; ++a) for (int b = 0; b < 4; ++b) if (const int more = columnsOf (q, a) - columnsOf (q, b); q.sections[(size_t) b].bars > 0 && more > most) { most = more; longest = i; from = a; to = b; } } });
    for (const bool draw : { false, true })
    {
        x.drums ([&] (auto& d) { d.selectPattern (longest); d.setVariation (from); }); x.settle(); x.look(); const float y = x.rowOf (clap); const P last ((float) x.panel->getWidth() - 20.0f, y); const auto start = x.pattern(); x.press (last); x.drag (draw ? last.translated (-60.0f, 0.0f) : last.translated (0.0f, -14.0f)); x.picture(); const auto held = x.pattern();
        x.drums ([&] (auto& d) { d.command ((mr::DrumCommand) ((int) mr::DrumCommand::variationA + to)); }); x.panel->tick(); x.picture(); x.drag (draw ? last.translated (-300.0f, 0.0f) : last.translated (0.0f, -40.0f)); x.picture(); x.release (last); x.panel->mouseExit (x.event ({}));
        check (String (draw ? "a pedal changes the part while steps are drawn" : "a pedal changes the part while a step is held for its volume") + ": the hand lets go, the new part stays as it is", x.pattern().sections[(size_t) to] == start.sections[(size_t) to] && x.pattern() == held && ! (held == start) && fresh (x));
        x.look(); x.click (x.mid ("Undo the last change")); check ("  and what was done before can be undone", x.pattern() == start);
    }
    x.drums ([&] (auto& d) { d.selectPattern (0); d.setVariation (0); }); x.settle(); x.look(); const P there (600.0f, x.rowOf (0)); x.press (there, ModifierKeys::rightButtonModifier); x.release (there); const int clear = Page::idOf (x.menu, "Clear the row"); const auto start = x.pattern(); x.drums ([] (auto& d) { d.setVariation (1); }); const bool says = speaks (e, [&] { x.answer (clear); }); check ("the part changes while the menu is open: the choice does not hit the new part", clear != 0 && says && x.pattern() == start);
}

// A DAW goes back to an earlier state of the project while the mouse holds something.
void projectUnderTheHand()
{
    for (const bool ticks : { true, false }) for (const bool empty : { true, false })
    {
        auto r = makeProcessor(); RigEditor e (*r); Page x (*r, e, 1232, 696); const String how = String (empty ? " (its part is empty there" : " (its part is another there") + (ticks ? ")" : ", the page has not seen it yet)"); constexpr int d = 3;
        x.drums ([&] (auto& m) { auto p = m.pattern (0); if (empty) p.sections[d] = {}; else p.sections[d].tracks[(size_t) clap].steps[2] = { 90 }; m.setPattern (0, p); m.selectPattern (0); m.setVariation (d); }); x.play (0.05); x.settle(); x.look(); MemoryBlock project; r->getStateInformation (project); const auto saved = x.pattern();
        const auto fill = [&] { if (empty) { x.click (x.mid ("Start with a copy")); x.settle(); x.look(); } }; const auto load = [&] { r->setStateInformation (project.getData(), (int) project.getSize()); if (ticks) x.panel->tick(); }; const auto calm = [&] { x.settle(); x.look(); return x.pattern() == saved && ! x.has ("Undo the last"); };
        fill(); const float y = x.rowOf (clap); const P a (900.0f, y); x.press (a); x.drag (a.translated (-60.0f, 0.0f)); const bool drew = ! (x.pattern() == saved); load(); x.drag (a.translated (-300.0f, 0.0f)); x.picture(); x.release (a.translated (-300.0f, 0.0f)); x.picture(); check ("a project is loaded while steps are drawn: it stays as it was saved, and there is nothing to undo" + how, drew && calm());
        fill(); x.press (a); x.drag (a.translated (0.0f, -12.0f)); load(); x.drag (a.translated (0.0f, -40.0f)); x.release (a.translated (0.0f, -40.0f)); check ("  while a step is held for its volume" + how, calm());
        fill(); x.click (a); const bool lit = ! x.track (clap).silent(); x.press (a); load(); x.release (a); check ("  while the mouse is down on a step" + how, lit && calm());
        fill(); const P swing = x.mid ("Delays every"); x.press (swing); x.drag (swing.translated (0.0f, -20.0f)); load(); x.drag (swing.translated (0.0f, -60.0f)); x.release (swing.translated (0.0f, -60.0f)); check ("  while Swing is turned" + how, calm());
        fill(); x.click (a); x.answer = {}; x.press (a, ModifierKeys::rightButtonModifier); x.release (a); const int id = Page::idOf (x.menu, "3 hits"); load(); const bool says = x.answer != nullptr && id != 0 && speaks (e, [&] { x.answer (id); }); check ("  while the menu of a step is open: said, and nothing is changed" + how, says && calm());
    }
}

// --- tempo ---------------------------------------------------------------------------------
void tempoOfAPattern()
{
    for (const auto size : { Point<int> (968, 492), Point<int> (968, 544), Point<int> (1840, 900) })
    {
        auto r = makeProcessor(); RigEditor e (*r); Page x (*r, e, size.x, size.y); x.play (0.05); x.settle(); x.look(); const auto rigTempo = [&] { return r->edit ([] (mr::Engine& q) { return q.state().bpm; }); }; const double own = x.pattern().bpm; const char* offer = "Play this pattern at the tempo"; const KeyPress ctrlZ ('z', ModifierKeys::commandModifier, 0); x.click (x.mid ("Choose a pattern").withY (100.0f));
        r->edit ([&] (mr::Engine& q) { q.setTempo (own); }); x.click (x.mid ("Choose a pattern")); x.settle(); x.look(); check ("a pattern for the preset's tempo needs no button", ! x.has (offer)); const float w = 235.0f; x.click ({ w * 2.5f, 150.0f }); x.settle(); x.look(); const double wrote = x.pattern().bpm;
        x.play (0.1); check ("a slow pattern: the tempo of the preset stays, and the card offers the other", std::abs (wrote - own) > 5.0 && approximatelyEqual (rigTempo(), own) && std::abs (x.status().bpm - own) < 0.01 && x.has (offer), String (wrote) + " " + String (own));
        const int chosen = x.drums ([] (auto& d) { return d.selectedPattern(); }); x.click (x.mid (offer)); x.play (0.1); x.settle(); x.look(); check ("  one click takes it over, and the offer is gone", std::abs (rigTempo() - wrote) < 0.01 && std::abs (x.status().bpm - wrote) < 0.01 && ! x.has (offer) && x.drums ([] (auto& d) { return d.selectedPattern(); }) == chosen);
        check ("  Ctrl+Z after it is for the window, which has the tempo", ! x.panel->keyPressed (ctrlZ)); x.click (x.mid (offer)); x.click (x.firstCard()); check ("  after another click it is for the patterns again", x.panel->keyPressed (ctrlZ)); x.drums ([&] (auto& d) { d.selectPattern (chosen); }); x.settle();
       
        r->edit ([&] (mr::Engine& q) { q.setTempo (own); }); x.settle(); x.look(); const bool again = x.has (offer); x.drums ([] (auto& d) { d.setClock (mr::DrumMachine::Clock::own); }); x.settle(); x.look(); check ("  no offer where the drums keep a tempo of their own", again && ! x.has (offer)); x.drums ([] (auto& d) { d.setClock (mr::DrumMachine::Clock::rig); }); x.settle(); x.look();
        Host daw; r->setPlayHead (&daw); x.settle(); x.look(); check ("  nor where a DAW sets it", ! x.has (offer) && std::abs (x.status().bpm - 90.0) < 0.01); r->setPlayHead (nullptr); x.settle();
    }
}

// --- compression, the way back and the wheel -----------------------------------------------
void compAndListsAndWheel()
{
    auto r = makeProcessor(); RigEditor e (*r); Page x (*r, e, 968, 544); x.play (0.05); x.settle(); x.look(); x.show (Page::mixerView); const P comp = x.mid ("Compression of"); x.drums ([] (auto& d) { d.start(); });
    const auto worst = [&] { float g = 0.0f; for (int i = 0; i < 40; ++i) { x.play (0.05); g = jmax (g, std::abs (x.status().gainReductionDb)); } return g; }; x.pull (comp, comp.translated (0.0f, -300.0f)); const float up = worst(); x.pull (comp, comp.translated (0.0f, 300.0f)); x.play (1.0); const float down = worst(); check ("Comp turned up compresses more, turned down not at all", up > 6.0f && down < 1.0f, String (up) + " dB, " + String (down) + " dB");
    x.drums ([] (auto& d) { d.stop(); }); x.twice (comp); x.show (Page::stepView); check ("Steps leads back from the mixer", x.has ("Click to hear Kick") && ! x.has ("Go back"));

    for (const auto size : { Point<int> (968, 492), Point<int> (968, 544), Point<int> (1232, 696), Point<int> (1840, 900) }) for (const char* list : { "Choose a pattern", "Choose a drum kit" })
    {
        const String in = String (" (") + (list[9] == 'p' ? "patterns" : "kits") + " at " + String (size.x) + " x " + String (size.y) + ")"; x.resize (size.x, size.y); x.click (x.mid (list)); x.settle(); x.look(); const float end = x.backEnd(); int without = 0, cards = 0;
        for (float y = 120.0f; y < (float) size.y; y += 20.0f) for (float a = 20.0f; a < (float) size.x - 30.0f; a += 25.0f) if (const auto t = x.tip ({ a, y }); t.isNotEmpty() && ! t.startsWith ("Play this pattern") && x.panel->getHeight() - y > 70.0f) ++(t.contains ("go back to the steps") ? cards : without);
        check ("a button leads back to the steps" + in, end - x.left() > 60.0f && end - x.left() < 160.0f, String (end)); check ("  the cards say what a double-click does", cards > 10 && without == 0, String (cards) + " with, " + String (without) + " without"); const auto was = x.pattern(); const int kit = x.drums ([] (auto& d) { return d.selectedKit(); }); const auto hits = x.drums ([] (auto& d) { int n = 0; for (int s = 0; s < mr::kNumDrumSounds; ++s) n += (int) d.hitCount (s); return n; });
        x.click ({ x.left() + 30.0f, x.listY() }); x.settle(); x.look(); check ("  one click", x.has ("Click to hear Kick"));
        x.click (x.mid (list)); x.settle(); x.twice ({ x.left() + 30.0f, x.listY() }); x.play (0.05); x.look(); check ("  a double-click on it presses nothing below", x.has ("Click to hear Kick") && x.pattern() == was && x.drums ([] (auto& d) { return d.selectedKit(); }) == kit && x.drums ([] (auto& d) { int n = 0; for (int s = 0; s < mr::kNumDrumSounds; ++s) n += (int) d.hitCount (s); return n; }) == hits);
        x.click (x.mid (list)); x.settle(); const bool taken = x.panel->keyPressed (KeyPress (KeyPress::escapeKey)); x.settle(); x.look(); check ("  Escape", taken && x.has ("Click to hear Kick"));
    }

    x.resize (968, 544); const auto top = [&] { return x.tip ({ 60.0f, 100.0f }); }; const String first = top(); int turned = 0, back = 0; for (int k = 0; k < 3; ++k) { const auto read = [&] { return k == 0 ? x.pattern().swing : x.drums ([&] (auto& d) { return d.get (kKnobParams[k]); }); }; const P c = x.mid (kKnobTips[k]); const float a = read(); x.wheel (c, 1.0f); const float b = read(); x.wheel (c, -1.0f); turned += b > a + 0.5f; back += std::abs (read() - a) < 0.2f; }
    check ("the wheel turns the knob under the mouse, and the rows stay", turned == 3 && back == 3 && top() == first, String (turned) + " " + String (back) + " " + top()); x.wheel (x.mid ("Choose a pattern"), -3.0f); check ("  nor do they move for the rest of the bar", top() == first); x.wheel ({ 600.0f, 200.0f }, -3.0f); check ("  over the steps the wheel scrolls", top() != first); x.wheel ({ 600.0f, 200.0f }, 40.0f);
    x.show (Page::mixerView); int faders = 0, pans = 0; for (int t = 0; t < mr::kDrumTracks; ++t) { const auto level = [&] { return x.drums ([&] (auto& d) { return d.get (t, mr::DrumVoiceParam::level); }); }; const auto side = [&] { return x.drums ([&] (auto& d) { return d.get (t, mr::DrumVoiceParam::pan); }); }; x.wheel (x.mid (name (t) + " volume."), -2.0f); x.wheel (x.mid (name (t) + " left or right."), 2.0f); faders += level() < -1.0f && level() > -12.0f; pans += side() > 2.0f && side() < 40.0f; }
    check ("the wheel moves every fader and every pan", faders == 16 && pans == 16, String (faders) + " " + String (pans)); { const float a = x.drums ([] (auto& d) { return d.get (mr::DrumParam::compThreshold); }); x.wheel (comp, 1.0f); check ("  and Comp: up is more", x.drums ([] (auto& d) { return d.get (mr::DrumParam::compThreshold); }) < a - 0.5f); }
}

} // namespace

int main (int argc, char** argv)
{
    const OwnDocuments documents;
    RigProcessor::libraryAtStart = false;                 // the sizes below are those of a window without the list; 492 is the smallest one with the line at the foot
    ScopedJuceInitialiser_GUI gui; auto p = makeProcessor(); RigEditor editor (*p); Page page (*p, editor, 968, 544);
    const auto patternNamed = [&] (const char* n) { return page.drums ([&] (auto& d) { for (int i = 0; i < d.numPatterns(); ++i) if (d.patternName (i) == n) return i; return -1; }); };
    const auto use = [&] (const char* n) { page.wheel ({ 600.0f, 200.0f }, 40.0f); page.drums ([&] (auto& d) { d.stop(); d.selectPattern (patternNamed (n), true); d.setVariation (0); }); page.play (0.05); page.settle(); page.wheel ({ 600.0f, 200.0f }, 40.0f); page.look(); };

    // --- the bar -------------------------------------------------------------------------------
    page.play (0.05); page.look();
    check ("one bar of controls is found", page.has ("Start the drums") && page.has ("Plays a fill") && page.has ("Play a metronome") && page.has ("Choose a pattern") && page.has ("Choose a drum kit") && page.has ("Steps: write the pattern. Pads: play the sounds by hand. Mixer") && page.count ("of the pattern. Changes at the next bar") == 4);
    check ("space, digits and Ctrl+Z are left to the window", ! page.panel->keyPressed (KeyPress (KeyPress::spaceKey)) && ! page.panel->keyPressed (KeyPress ('1', ModifierKeys(), '1')) && ! page.panel->keyPressed (KeyPress ('z', ModifierKeys::commandModifier, 0)) && ! page.panel->keyPressed (KeyPress (KeyPress::escapeKey)));
    page.click (page.mid ("Plays a fill")); page.play (0.3); check ("Fill while nothing plays: stays silent", ! page.status().running && page.drums ([] (auto& d) { return d.hitCount (mr::kSnare); }) == 0);
    page.click (page.mid ("Start the drums")); page.play (0.1); check ("Start", page.status().running && page.drums ([] (auto& d) { return d.hitCount (mr::kKick); }) > 0);
    page.look(); check ("  and the button now stops", page.has ("Plays an ending") && ! page.has ("Start the drums"));

    for (int v : { 1, 2, 3, 0 })
    {
        const String letter = String::charToString ((juce_wchar) ('A' + v)); page.until ([&] { return page.status().beat == 1; }, 3.0); const int before = page.status().variation;
        page.click (page.mid ("Part " + letter)); page.play (0.05); const bool asked = page.drums ([] (auto& d) { return d.variation(); }) == v, waits = page.status().variation == before;
        page.until ([&] { return page.status().variation == v; }, 3.0); const auto s = page.status();
        check (letter + ": chosen at once, played from the next bar", asked && waits && s.variation == v && s.beat == 0 && page.json().find ("\"variation\": " + std::to_string (v)) != std::string::npos);
    }
    page.until ([&] { return page.status().beat == 0; }, 3.0); page.click (page.mid ("Play a fill")); page.until ([&] { return page.status().section >= mr::kFillA && page.status().section <= mr::kFillD; }, 2.5);
    check ("Fill: begins in the same bar", page.status().section >= mr::kFillA && page.status().section <= mr::kFillD); page.play (2.1); check ("  and the part goes on after it", page.status().section == mr::kVariationA);
    page.click (page.mid ("Play a metronome")); check ("Click on", page.drums ([] (auto& d) { return d.metronome(); }) && page.json().find ("\"metronome\": true") != std::string::npos);
    page.click (page.mid ("Play a metronome")); check ("Click off", ! page.drums ([] (auto& d) { return d.metronome(); }));

    page.click (page.mid ("Plays an ending")); page.play (0.05); const bool still = page.status().running; const double took = page.until ([&] { return ! page.status().running; }, 8.0);
    check ("Stop plays an ending first", still && took > 0.2 && took < 7.0, String (took));
    page.look(); page.click (page.mid ("Start the drums")); page.play (0.5); page.click (page.mid ("Start the drums")); page.play (0.05); page.click (page.mid ("Start the drums")); page.play (0.05); check ("Stop pressed twice stops at once", ! page.status().running);

    const auto turn = [&] (int k)
    {
        const P c = page.mid (kKnobTips[k]); const auto read = [&] { return k == 0 ? page.pattern().swing : page.drums ([&] (auto& d) { return d.get (kKnobParams[k]); }); };
        const auto& s = mr::DrumMachine::spec (k == 0 ? mr::DrumParam::room : kKnobParams[k]); const bool down = kKnobParams[k] == mr::DrumParam::compThreshold; const float lo = k == 0 ? 50.0f : down ? s.max : s.min, hi = k == 0 ? 80.0f : down ? s.min : s.max, rest = k == 0 ? 50.0f : s.def; const auto text = page.json();
        const float start = read(); page.pull (c, c.translated (0.0f, std::abs (start - hi) > 1.0f ? -30.0f : 30.0f)); const float some = read(); const bool saved = page.json() != text; page.pull (c, c.translated (0.0f, -400.0f)); const float top = read(); page.pull (c, c.translated (0.0f, 400.0f)); const float bottom = read();
        page.twice (c); check (String ("Knob ") + kKnobTips[k] + "...: turns, reaches both ends, a double-click resets, is saved", std::abs (some - start) > 0.5f && approximatelyEqual (top, hi) && approximatelyEqual (bottom, lo) && approximatelyEqual (read(), rest) && saved, String (some) + " " + String (top) + " " + String (bottom) + " " + String (read()));
    };
    page.look(); for (int k = 0; k < 3; ++k) turn (k);

    // --- steps ---------------------------------------------------------------------------------
    use ("Eighth Street"); const auto factory = page.pattern();
    page.measure (clap); check ("16 steps are found in an empty row", page.columns.size() == 16 && std::none_of (page.columns.begin(), page.columns.end(), [] (float x) { return x < 0.0f; }), String ((int) page.columns.size()));
    check ("  and it is as empty as before", page.track (clap).silent());
    const auto velocity = [&] (int t, int i) { return (int) page.track (t).steps[(size_t) i].velocity; };
    const auto row = [&] (int t) { String s; const auto tr = page.track (t); for (int i = 0; i < tr.length; ++i) s << (tr.steps[(size_t) i].velocity > 0 ? "x" : "."); return s; };
    page.click (page.step (clap, 4)); check ("click: a step", row (clap) == "....x..........." && velocity (clap, 4) == 100, row (clap));
    { const auto j = page.json(); const auto at = j.find ("\"edited\""); check ("  is in drumsToJson", at != std::string::npos && j.find ("clap ....|x...", at) != std::string::npos, String (j.substr (at, 900))); }
    page.pull (page.step (clap, 4), page.step (clap, 4).translated (0.0f, 40.0f)); check ("drag down: softer", velocity (clap, 4) == 64, String (velocity (clap, 4)));
    page.pull (page.step (clap, 4), page.step (clap, 4).translated (0.0f, -200.0f)); check ("drag up: loudest", velocity (clap, 4) == 127, String (velocity (clap, 4)));
    page.pull (page.step (clap, 4), page.step (clap, 4).translated (0.0f, 300.0f)); check ("drag far down: never off", velocity (clap, 4) == 1, String (velocity (clap, 4)));
    page.click (page.step (clap, 4)); check ("click again: gone", page.track (clap).silent());
    page.pull (page.step (clap, 2), page.step (clap, 9)); check ("drag along: draws", row (clap) == "..xxxxxxxx......", row (clap));
    page.pull (page.step (clap, 7), page.step (clap, 4)); check ("drag from a set step, backwards: erases", row (clap) == "..xx....xx......", row (clap));
    page.twice (page.step (clap, 12)); check ("a double-click on a step: on and off", row (clap) == "..xx....xx......", row (clap));

    const P at2 = page.step (clap, 2); const auto here = [&] { return page.track (clap).steps[2]; };
    for (int n : { 2, 3, 4, 6, 8 }) { const bool found = page.choose (at2, String (n) + " hits"); check ("right-click: " + String (n) + " hits in one step", found && here().ratchet == n && here().velocity == 100); }
    page.choose (at2, "4 hits"); for (int c : { 75, 50, 25, 10 }) { const bool found = page.choose (at2, String (c) + "% of the time"); check ("right-click: plays " + String (c) + "% of the time", found && here().probability == c && here().ratchet == 4); }
    page.choose (at2, "50% of the time"); for (int h : { -40, -20, 20, 40 }) { const bool found = page.choose (at2, String (std::abs (h)) + (h < 0 ? "% early" : "% late")); check ("right-click: " + String (std::abs (h)) + (h < 0 ? "% early" : "% late"), found && here().shift == h && here().probability == 50); }
    page.press (at2, ModifierKeys::rightButtonModifier); page.release (at2); check ("  the menu shows all of it", Page::tick (page.menu) == "4 hits,50% of the time,40% late,16 steps,", Page::tick (page.menu));
    { const auto j = page.json(); check ("  and it is in drumsToJson", j.find ("clap ..x*4?50>40x") != std::string::npos, String (j.substr (j.find ("\"edited\""), 900))); }
    { const auto before = page.track (clap); page.press (at2, ModifierKeys::rightButtonModifier); page.release (at2); page.answer (0); check ("  closed without a choice: nothing changes", page.track (clap) == before); }
    check ("right-click: once, always, on time", page.choose (at2, "1 hit") && page.choose (at2, "Every time") && page.choose (at2, "On time") && here() == mr::DrumStep { 100 });
    check ("right-click on an empty step sets it", page.choose (page.step (clap, 13), "3 hits") && velocity (clap, 13) == 100 && page.track (clap).steps[13].ratchet == 3);
    check ("right-click: clear this step", page.choose (page.step (clap, 13), "Clear this step") && velocity (clap, 13) == 0);
    check ("  is not offered for an empty one", ! page.choose (page.step (clap, 13), "Clear this step"));
    check ("right-click: clear the row", page.choose (page.step (clap, 2), "Clear the row") && page.track (clap).silent() && ! page.choose (page.step (clap, 2), "Clear the row"));
    for (int n : { 3, 12, 8, 32, 64, 16 })
    {
        const bool found = page.choose (page.step (clap, 0), String (n) + " steps"); const int len = page.track (clap).length; page.measure (clap); const int seen = (int) std::count_if (page.columns.begin(), page.columns.end(), [] (float x) { return x > 0.0f; });
        check ("right-click: a row of " + String (n) + " steps, all of them within reach", found && len == n && seen == n && (int) page.columns.size() == n, String (len) + ", " + String (seen));
    }

    // What is drawn is what is played, also where a bar does not have 16 steps.
    for (const char* n : { "Slow Twelve", "Orchard Waltz", "Late Table", "Thirteen Steps" })
    {
        use (n); const int t = mr::kCowbell; page.wheel (page.step (0, 0), -20.0f); page.settle(); page.look(); page.measure (t); const auto pat = page.pattern(); const int per = roundToInt (pat.meter.quarters() * pat.sections[0].stepsPerQuarter);
        page.click (page.step (t, 0)); page.click (page.mid ("Start the drums")); page.play (0.02); const auto first = page.drums ([&] (auto& d) { return d.hitCount (t); }); const double bar = pat.meter.quarters() * 60.0 / page.status().bpm;
        page.play (bar * 3.0); const auto more = page.drums ([&] (auto& d) { return d.hitCount (t); }) - first; const auto s = page.status(); const double offBar = std::fmod (s.position, pat.meter.quarters());
        check (String (n) + ": a step on the one is heard on every one", (int) more == 3 && offBar < 0.2 && page.track (t).length == per * pat.sections[0].bars, String ((int) more) + " hits, row of " + String (page.track (t).length) + " steps, bar of " + String (per));
    }
    use ("Late Table"); check ("a pattern in triplets says that swing does nothing", page.has ("This pattern is written in triplets") && ! page.has ("Delays every"));
    // A row that is shorter than the bar runs through it: the bright has to show its real step.
    use ("Polymer"); { const int t = 0, len = page.track (t).length; page.click (page.mid ("Mute " + name (t))); page.measure (mr::kClap); page.settle(); const auto dark = page.picture(); page.click (page.mid ("Start the drums"));
        page.until ([&] { return page.status().position * 4.0 >= 17.3; }, 6.0); const int now = (int) (page.status().position * 4.0); page.panel->tick(); const auto lit = page.picture(); int best = -1; float most = 0.0f; String all;
        for (int i = 0; i < (int) page.columns.size(); ++i) { float d = 0.0f; const auto at = page.step (t, i).toInt(), side = Point<int> (roundToInt ((page.columns[1] - page.columns[0]) * 0.5f) - 1, 12); for (int y = at.y - side.y; y <= at.y + side.y; ++y) for (int x = at.x - side.x; x <= at.x + side.x; ++x) d += std::abs (lit.getPixelAt (x, y).getBrightness() - dark.getPixelAt (x, y).getBrightness()) / 100.0f; all << String (d, 2) << " "; if (d > most) { most = d; best = i; } }
        check ("Polymer: the kick, a row of " + String (len) + ", is lit where it plays", len == 10 && best == now % len, "step " + String (now) + " lit " + String (best) + ": " + all); page.click (page.mid ("Mute " + name (t))); }

    // --- rows, pads, mute and solo --------------------------------------------------------------
    use ("Eighth Street"); check ("at this size not all rows fit", ! page.has ("Click to hear " + name (mr::kHandLow)) && page.has ("Click to hear Kick"));
    page.wheel ({ 600.0f, 200.0f }, -20.0f); page.settle(); page.look(); check ("wheel: down to the last row", page.has ("Click to hear " + name (mr::kHandLow)) && ! page.has ("Click to hear Kick"));
    page.wheel ({ 600.0f, 200.0f }, 1.0f); page.settle(); page.look(); check ("wheel: one notch the other way leaves it", ! page.has ("Click to hear " + name (mr::kHandLow)));
    page.wheel ({ 600.0f, 200.0f }, 20.0f); page.settle(); page.look(); check ("wheel: back to the top", page.has ("Click to hear Kick"));
    { const P c = page.mid ("Click to hear Kick"); page.wheel (c, -20.0f); const auto t = dynamic_cast<TooltipClient&> (*page.panel).getTooltip(); check ("  and the page knows what came under the mouse", t.startsWith ("Click to hear ") && ! t.endsWith ("Kick"), t); page.wheel (c, 20.0f); page.settle(); page.look(); }
    page.resize (1840, 900); check ("a tall window has every row", page.count ("Click to hear ") == 16 && page.count ("Mute ") == 16 && page.count ("Hear only ") == 16, String (page.count ("Click to hear ")));
    { page.show (Page::padView); std::map<int, R> pads; for (int s = 0; s < mr::kNumDrumSounds; ++s) pads[s] = page.at ("Play " + name (s) + "."); page.show (Page::stepView); int heard = 0, big = 0; float soft = 2.0f, loud = 0.0f; for (int s = 0; s < mr::kNumDrumSounds; ++s) { const auto hits = [&] { return page.drums ([&] (auto& d) { return d.hitCount (s); }); }; const auto a = hits(); page.show (Page::stepView); page.click (page.mid ("Click to hear " + name (s))); page.play (0.02); const auto b = hits(); heard += b == a + 1;
        page.show (Page::padView); const auto z = pads[s]; page.click (z.getCentre()); page.play (0.02); big += hits() == b + 1; loud = page.drums ([&] (auto& d) { return d.hitVelocity (s); }); page.click ({ z.getCentreX(), z.getY() + 2.0f }); page.play (0.02); soft = page.drums ([&] (auto& d) { return d.hitVelocity (s); }); if (soft >= loud) big = -100; } page.show (Page::stepView);
      check ("every small pad plays its sound", heard == 16, String (heard)); check ("every large pad too, softer at the edge", big == 16, String (big)); }
    for (int t = 0; t < mr::kDrumTracks; ++t) { page.click (page.mid ("Mute " + name (t))); page.click (page.mid ("Hear only " + name (t))); }
    check ("mute and solo of every row", page.drums ([] (auto& d) { for (int t = 0; t < mr::kDrumTracks; ++t) if (! d.muted (t) || ! d.soloed (t)) return false; return true; }));
    { const auto j = page.json(); check ("  are in drumsToJson", String (j).removeCharacters (" \n").contains ("\"mutes\":[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15]") && String (j).removeCharacters (" \n").contains ("\"solos\":[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15]")); }
    for (int t = 0; t < mr::kDrumTracks; ++t) { page.click (page.mid ("Mute " + name (t))); page.click (page.mid ("Hear only " + name (t))); }
    check ("  and off again", page.drums ([] (auto& d) { for (int t = 0; t < mr::kDrumTracks; ++t) if (d.muted (t) || d.soloed (t)) return false; return true; }));
    {
        const auto heard = [&] { const auto a = page.drums ([] (auto& d) { return std::array { d.hitCount (mr::kKick), d.hitCount (mr::kSnare) }; }); page.play (4.2); const auto b = page.drums ([] (auto& d) { return std::array { d.hitCount (mr::kKick), d.hitCount (mr::kSnare) }; }); return std::pair { (int) (b[0] - a[0]), (int) (b[1] - a[1]) }; };
        page.drums ([] (auto& d) { d.start(); }); page.play (0.05); const auto both = heard(); page.click (page.mid ("Mute Kick")); const auto muted = heard(); page.click (page.mid ("Mute Kick")); page.click (page.mid ("Hear only Kick")); const auto only = heard(); page.click (page.mid ("Hear only Kick"));
        check ("mute silences the row, solo the others", both.first > 0 && both.second > 0 && muted.first == 0 && muted.second > 0 && only.first > 0 && only.second == 0); page.drums ([] (auto& d) { d.stop(); }); page.play (0.05);
    }

    // --- mixer ---------------------------------------------------------------------------------
    for (const auto size : { Point<int> (1232, 696), Point<int> (968, 544), Point<int> (968, 492) })
    {
        page.resize (size.x, size.y); page.show (Page::mixerView); const String in = " at " + String (size.x) + " x " + String (size.y);
        check ("the mixer opens with 16 strips" + in, page.count (" volume. Double") == 16 && page.count (" left or right.") == 16 && page.count ("Mute ") == 16 && page.count ("Hear only ") == 16);
        int up = 0, down = 0, reset = 0, along = 0, pan = 0, panReset = 0, saved = 0;
        for (int t = 0; t < mr::kDrumTracks; ++t)
        {
            const auto level = [&] { return page.drums ([&] (auto& d) { return d.get (t, mr::DrumVoiceParam::level); }); }; const auto side = [&] { return page.drums ([&] (auto& d) { return d.get (t, mr::DrumVoiceParam::pan); }); };
            const auto f = page.at (name (t) + " volume."), z = page.at (name (t) + " left or right."); const P c = f.getCentre();
            page.pull (c, c.translated (0.0f, 14.0f)); along += level() < -2.0f && level() > -20.0f; page.pull (c, c.translated (0.0f, -400.0f)); up += approximatelyEqual (level(), 12.0f); page.pull (c, c.translated (0.0f, 400.0f)); down += approximatelyEqual (level(), -60.0f);
            saved += String (page.json()).removeCharacters (" \n").contains (String ("\"") + mr::drumSoundId (t) + "\":{\"level\":-60"); page.twice (c); reset += approximatelyEqual (level(), 0.0f);
            page.pull (z.getCentre(), z.getCentre().translated (30.0f, 0.0f)); const float right = side(); page.pull (z.getCentre(), z.getCentre().translated (-400.0f, 0.0f)); pan += right > 20.0f && approximatelyEqual (side(), -100.0f); page.twice (z.getCentre()); panReset += approximatelyEqual (side(), 0.0f);
        }
        check ("  every fader moves, reaches both ends, is saved and resets", along == 16 && up == 16 && down == 16 && reset == 16 && saved == 16, String (along) + " " + String (up) + " " + String (down) + " " + String (reset) + " " + String (saved));
        check ("  every pan moves, reaches the end and resets", pan == 16 && panReset == 16, String (pan) + " " + String (panReset));
        for (int k = 3; k < 7; ++k) turn (k);
        page.click (page.mid ("Mute Ride")); page.click (page.mid ("Hear only Snare")); check ("  mute and solo in the mixer", page.drums ([] (auto& d) { return d.muted (mr::kRide) && d.soloed (mr::kSnare); })); page.click (page.mid ("Mute Ride")); page.click (page.mid ("Hear only Snare"));
        page.show (Page::stepView); check ("  and Steps closes it again", page.count (" volume. Double") == 0 && page.has ("Click to hear Kick"));
    }
    // The cap has to stay under the mouse: half way down the slot is half way down the scale.
    page.resize (968, 544); page.show (Page::mixerView);
    { const auto f = page.at ("Kick volume."); const P c = f.getCentre(); page.pull (c, c.translated (0.0f, -400.0f)); page.pull (c, c.translated (0.0f, (f.getHeight() - 38.0f) * 0.5f)); const float v = page.drums ([] (auto& d) { return d.get (mr::kKick, mr::DrumVoiceParam::level); }); check ("the cap of a fader follows the mouse", std::abs (v + 24.0f) < 1.0f, String (v)); page.twice (c); }
    page.show (Page::stepView);

    // --- patterns and kits ---------------------------------------------------------------------
    for (const auto size : { Point<int> (968, 492), Point<int> (968, 544), Point<int> (1840, 900) })
    {
        page.resize (size.x, size.y); const String in = " at " + String (size.x) + " x " + String (size.y); StringArray genres; page.drums ([&] (auto& d) { for (int i = 0; i < d.numPatterns(); ++i) genres.addIfNotAlreadyThere (ui::text (d.patternGenre (i))); });
        // One more than the page has seen so far, as after opening a project with patterns of its own.
        page.drums ([&] (auto& d) { auto own = mr::DrumPattern::blank(); own.id = "own"; own.name = "Kitchen Table " + std::to_string (size.x); own.genre = "Own"; own.kit = "timber"; own.sections[0].tracks[0].steps[0] = { 100 }; d.addPattern (own); }); genres.addIfNotAlreadyThere ("Own");
        const int far = patternNamed ("Nine Lamps"); page.drums ([&] (auto& d) { d.selectPattern (far); }); page.settle(); page.click (page.mid ("Choose a pattern")); page.settle();
        const auto chosen = [&] { return page.drums ([] (auto& d) { return d.selectedPattern(); }); }; const float w = (float) size.x, h = (float) size.y; std::set<int> all;
        const auto visit = [&] (std::set<int>& got) { page.wheel ({ w * 0.5f, h * 0.7f }, 200.0f); for (int turnOf = 0; turnOf < 60; ++turnOf) { const auto n = got.size(); for (float y = 112.0f; y < h - 4.0f; y += 20.0f) for (float x = 60.0f; x < w; x += 90.0f) { page.click ({ x, y }); got.insert (chosen()); } const bool last = got.size() == n && turnOf > 0; page.wheel ({ w * 0.5f, h * 0.7f }, -1.0f); if (last) break; } page.wheel ({ w * 0.5f, h * 0.7f }, 200.0f); };
        { bool there = false; for (float y = 112.0f; y < h - 4.0f; y += 20.0f) for (float x = 60.0f; x < w; x += 90.0f) { page.click ({ x, y }); there |= chosen() == far; } check ("the list opens where the pattern in use is" + in, there); }
        visit (all); check ("every pattern can be reached with the wheel and chosen" + in, (int) all.size() == page.drums ([] (auto& d) { return d.numPatterns(); }), String ((int) all.size()));
        StringArray seen; bool pure = true; const float genresFrom = page.backEnd();
        for (const float y : { page.listY(), page.listY() + 32.0f, page.listY() + 64.0f }) for (float x = genresFrom; x < w; x += 9.0f) { if (page.tip ({ x, y }).isNotEmpty()) continue; page.click ({ x, y }); page.click (page.firstCard()); const int one = chosen(); const auto g = page.drums ([&] (auto& d) { return ui::text (d.patternGenre (one)); }); if (seen.addIfNotAlreadyThere (g) && seen.size() > 1) { std::set<int> some; visit (some); int want = 0; page.drums ([&] (auto& d) { for (int i = 0; i < d.numPatterns(); ++i) want += ui::text (d.patternGenre (i)) == g; }); if ((int) some.size() != want) { pure = false; std::printf ("      %s: %d of %d\n", g.toRawUTF8(), (int) some.size(), want); } } }
        check ("every genre shows its patterns and no others" + in, seen.size() == genres.size() && pure, String (seen.size()) + " of " + String (genres.size()));
        page.click ({ genresFrom + 24.0f, page.listY() }); page.click (page.firstCard()); const int first = chosen(); check ("a pattern brings its kit", page.drums ([] (auto& d) { return mr::DrumMachine::kitInfo (d.selectedKit()).id == d.pattern (d.selectedPattern()).kit; }));
        page.twice (page.firstCard()); page.settle(); page.look(); check ("a double-click chooses and goes back to the steps", chosen() == first && page.has ("Click to hear Kick"));

        page.click (page.mid ("Choose a drum kit")); page.settle(); page.look(); int ok = 0; for (int k = 0; k < mr::DrumMachine::numKits(); ++k) { page.click (page.mid (ui::text (mr::DrumMachine::kitInfo (k).note))); ok += page.drums ([] (auto& d) { return d.selectedKit(); }) == k; }
        check ("every kit can be chosen" + in, ok == mr::DrumMachine::numKits() && page.json().find ("\"kit\": \"" + mr::DrumMachine::kitInfo (mr::DrumMachine::numKits() - 1).id + "\"") != std::string::npos);
        page.twice (page.mid (ui::text (mr::DrumMachine::kitInfo (3).note))); page.settle(); page.look(); check ("  a double-click goes back to the steps", page.drums ([] (auto& d) { return d.selectedKit(); }) == 3 && page.has ("Click to hear Kick"));
    }

    // --- an empty part, and what a project keeps ------------------------------------------------
    page.resize (968, 544); use ("Eighth Street"); page.drums ([&] (auto& d) { auto x = d.pattern (d.selectedPattern()); x.sections[1] = {}; d.setPattern (d.selectedPattern(), x); }); page.settle(); page.look();
    page.click (page.mid ("Part B")); page.settle(); page.look(); check ("an empty part offers a copy", page.has ("Start with a copy")); const auto before = page.pattern(); page.click ({ 600.0f, 120.0f }); check ("  and has no steps to click", page.pattern() == before);
    page.click (page.mid ("Start with a copy")); page.settle(); page.look(); { const auto x = page.pattern(); check ("the copy is part A", x.sections[1].bars > 0 && x.sections[1] == x.sections[0] && ! page.has ("Start with a copy")); }
    page.measure (clap); page.click (page.step (clap, 6)); { const auto x = page.pattern(); check ("  and can be edited on its own", x.sections[1].tracks[(size_t) clap].steps[6].velocity == 100 && x.sections[0].tracks[(size_t) clap].silent()); }
    page.choose (page.step (clap, 6), "3 hits"); page.choose (page.step (clap, 6), "25% of the time"); page.choose (page.step (clap, 6), "20% early"); page.choose (page.step (clap, 6), "12 steps"); page.look(); page.pull (page.mid ("Delays every"), page.mid ("Delays every").translated (0.0f, -40.0f)); page.click (page.mid ("Mute Rim"));
    MemoryBlock project; p->getStateInformation (project); auto q = makeProcessor(); q->setStateInformation (project.getData(), (int) project.getSize());
    const auto kept = q->edit ([] (mr::Engine& e) { return e.drums().pattern (e.drums().selectedPattern()); }); const auto step = kept.sections[1].tracks[(size_t) clap];
    check ("a project keeps every edit", kept == page.pattern() && step.length == 12 && step.steps[6] == mr::DrumStep { 100, 25, 3, -20 } && q->edit ([] (mr::Engine& e) { return e.drums().muted (mr::kRim); }) && q->edit ([] (mr::Engine& e) { return e.drumsToJson(); }) == page.json());
    check ("  and it differs from the factory's", ! (kept == factory));

    // Each in a function of its own: a pattern takes 43 KB of the stack.
    for (auto* part : { &withoutSound, &spaceInTheApp, &kitNames, &projectUnderTheHand, &takingBack, &takingBackAndProjects, &keysInTheWindow, &partChanges, &tempoOfAPattern, &compAndListsAndWheel }) part();

    // --- pictures ------------------------------------------------------------------------------
    if (argc > 1)
    {
        const auto folder = File::getCurrentWorkingDirectory().getChildFile (String (argv[1]));
        for (const int w : { 968, 1100 }) { auto r = makeProcessor(); RigEditor e (*r); Page x (*r, e, w, 700); x.play (0.05); x.settle(); x.save (folder.getChildFile (String (w) + "-tall-steps.png")); }
        for (const auto size : { Point<int> (968, 492), Point<int> (968, 544), Point<int> (1232, 696), Point<int> (1840, 900) })
            for (const bool busy : { false, true })
            {
                auto r = makeProcessor(); RigEditor e (*r); Page x (*r, e, size.x, size.y); const String n = String (size.x) + (busy ? "-use-" : "-rest-"); x.play (0.05); x.settle(); x.look();
                if (busy)
                {
                    x.drums ([] (auto& d) { for (int i = 0; i < d.numPatterns(); ++i) if (d.patternName (i) == "Polymer") d.selectPattern (i, true); d.setMetronome (true); d.set (mr::DrumParam::room, 70.0f); d.setSwing (d.selectedPattern(), 62.0f, 16); d.set (mr::kKick, mr::DrumVoiceParam::level, 5.0f); d.set (mr::kSnare, mr::DrumVoiceParam::level, -18.0f); d.set (mr::kClosedHat, mr::DrumVoiceParam::pan, -60.0f); d.set (mr::kRim, mr::DrumVoiceParam::pan, 45.0f); });
                    x.settle(); x.look(); x.measure (clap); x.click (x.step (clap, 3)); x.choose (x.step (clap, 3), "3 hits"); x.click (x.step (clap, 7)); x.choose (x.step (clap, 7), "50% of the time"); x.click (x.step (clap, 11)); x.choose (x.step (clap, 11), "40% late"); x.choose (x.step (clap, 12), "20% early"); x.click (x.mid ("Mute Snare")); x.drums ([] (auto& d) { d.start(); });
                }
                x.play (busy ? 2.32 : 0.1); if (! busy) x.settle(); x.save (folder.getChildFile (n + "steps.png"));
                if (busy) { x.press (x.step (clap, 3)); x.drag (x.step (clap, 3).translated (0.0f, -12.0f)); x.save (folder.getChildFile (n + "velocity.png")); x.release (x.step (clap, 3)); }
                x.click (x.mid ("Choose a pattern")); if (busy) x.play (0.9); else x.settle(); x.save (folder.getChildFile (n + "patterns.png"));
                x.click (x.mid ("Choose a drum kit")); if (busy) x.play (0.9); else x.settle(); x.save (folder.getChildFile (n + "kits.png"));
                x.show (Page::mixerView); if (busy) { x.play (0.9); x.look(); x.press (x.mid ("Kick volume.")); x.drag (x.mid ("Kick volume.").translated (0.0f, -4.0f)); x.play (0.05); } else x.settle(); x.save (folder.getChildFile (n + "mixer.png")); x.release ({});
                for (const char* other : { "Up on the Roof Rack", "Fifteen Cents", "Songo Detour" })
                {
                    if (busy || other[0] == 'S') x.show (Page::stepView);
                    x.drums ([&] (auto& d) { for (int i = 0; i < d.numPatterns(); ++i) if (d.patternName (i) == other) d.selectPattern (i, true); if (other[0] == 'S') d.setTrackLength (d.selectedPattern(), 0, 3, 64); });
                    if (busy) x.play (2.6); else x.settle(); x.save (folder.getChildFile (n + String (other).replaceCharacter (' ', '-') + ".png")); if (busy || other[0] == 'S') x.show (Page::mixerView);
                }
                x.show (Page::stepView); x.drums ([] (auto& d) { auto y = d.pattern (d.selectedPattern()); y.sections[3] = {}; d.setPattern (d.selectedPattern(), y); d.setVariation (3); }); if (busy) x.play (0.9); else x.settle(); x.save (folder.getChildFile (n + "empty-part.png"));
                if (! busy) { x.drums ([] (auto& d) { d.setVariation (0); }); x.settle(); x.silence (40); x.save (folder.getChildFile (n + "no-sound.png")); }
            }
    }
    showDrumMenu = {};
    std::printf ("\n%d checks, %d failed\n", total, failed); return failed != 0;
}
