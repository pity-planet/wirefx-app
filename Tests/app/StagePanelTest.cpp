// Operates every control of the page Play with a mouse and a keyboard that are not there,
// and compares the result with the engine. The page lives in a real editor whose timers
// run, but nothing reaches the screen: menus open inside the editor, which has no window.
// Saves pictures when a folder is given:  StagePanelTest [folder]
#include "OwnDocuments.h"
#include "../../Source/plugin/PluginEditor.h"
#include <cstdio>
#include <optional>
#include <set>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); } // Windows and Linux
#if JUCE_WINDOWS
extern "C" __declspec (dllimport) unsigned int __stdcall GetDoubleClickTime();
#endif
using namespace juce;

namespace
{
int total = 0, failed = 0;
void check (const String& name, bool ok, const String& detail = {}) { ++total; failed += ! ok; std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", name.toRawUTF8(), detail.isEmpty() ? "" : "   ", detail.toRawUTF8()); std::fflush (stdout); }
void part (const char* name) { static const auto begun = Time::getMillisecondCounter(); std::printf ("\n%s   (%.0f s)\n", name, (Time::getMillisecondCounter() - begun) * 0.001); std::fflush (stdout); }

double millis() { return Time::getMillisecondCounterHiRes(); }
template <typename Fn> bool waitFor (Fn&& done, int ms) // time is up only when everything that was waiting has been done
{
    const double end = millis() + ms;
    for (int late = 0; ! done();) if (! detail::dispatchNextMessageOnSystemQueue (true)) { if (millis() >= end) return done(); Thread::sleep (1); } else if (millis() >= end && ++late > 500) return done();
    return true;
}
void pump (int ms) { waitFor ([] { return false; }, ms); }
// On a busy computer a time alone says nothing: the timers of the page (16 ms) and of the processor (40 ms) must have had
// their turn. This one is slower, and JUCE calls the most overdue first: between two of its calls every other one ran.
struct Turns final : Timer { int done = 0; Turns() { startTimer (45); } void timerCallback() override { ++done; } };
void wait (int ms) { static Turns turns; const int first = turns.done; const double end = millis() + ms; waitFor ([&] { return turns.done >= first + 2 && millis() >= end; }, 60000); }

template <typename T> T* find (Component& in, const String& name = {}) { for (auto* c : in.getChildren()) { if (auto* t = dynamic_cast<T*> (c); t != nullptr && (name.isEmpty() || c->getName() == name)) return t; if (auto* t = find<T> (*c, name)) return t; } return nullptr; }

// Menus become children of the editor instead of windows of their own.
struct MenusInside : theme::Look
{
    explicit MenusInside (Component& c) : host (c) {}
    Component* getParentComponentForMenuOptions (const PopupMenu::Options&) override { return &host; }
    Component& host;
};

struct Hand
{
    Component& root; Component::SafePointer<Component> over, held; Point<float> down {}, at {}; bool moved = false; int keys = 0;
    MouseEvent event (Component& c, Point<float> p, bool pressed, int clicks = 1) const
    { return { Desktop::getInstance().getMainMouseSource(), c.getLocalPoint (&root, p), ModifierKeys (keys | (pressed && (keys & ModifierKeys::rightButtonModifier) == 0 ? ModifierKeys::leftButtonModifier : 0)), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, Time::getCurrentTime(), c.getLocalPoint (&root, down), Time::getCurrentTime(), clicks, moved }; }

    void move (Point<float> p)
    {
        at = p; auto* c = root.getComponentAt (p);
        if (c != over.getComponent()) { if (over != nullptr) over->mouseExit (event (*over, p, false)); over = c; if (c != nullptr) c->mouseEnter (event (*c, p, false)); }
        if (over != nullptr) over->mouseMove (event (*over, p, false));
    }
    void press (Point<float> p)
    {
        move (p); held = over; down = p; moved = false;
        if (held != nullptr && dynamic_cast<Button*> (held.getComponent()) == nullptr) held->mouseDown (event (*held, p, true));
    }
    void drag (Point<float> p) { const auto from = at; moved = true; for (int i = 1; i <= 8 && held != nullptr; ++i) { at = from + (p - from) * ((float) i / 8.0f); held->mouseDrag (event (*held, at, true)); } }
    void release (int clicks = 1)
    {
        if (held == nullptr) return;
        if (auto* b = dynamic_cast<Button*> (held.getComponent())) { if (b->isEnabled() && root.getComponentAt (at) == b) { b->triggerClick(); pump (5); } }  // a button asks the real mouse where it is
        else { held->mouseUp (event (*held, at, true, clicks)); if (clicks == 2 && held != nullptr) held->mouseDoubleClick (event (*held, at, true, 2)); }
        held = nullptr;
    }
    void click (Point<float> p, int clicks = 1) { press (p); release (clicks); }
    void click (Component& c, float x = 0.5f, float y = 0.5f) { click (spot (c, x, y)); }
    Point<float> spot (Component& c, float x, float y) const { return root.getLocalPoint (&c, Point<float> ((float) c.getWidth() * x, (float) c.getHeight() * y)); }
    Point<float> corner (Component& c, float fromRight, float fromTop) const { return root.getLocalPoint (&c, Point<float> ((float) c.getWidth() - fromRight, fromTop)); }
};

void type (TextEditor& e, const String& s) { for (int i = 0; i < s.length(); ++i) e.keyPressed (KeyPress (s[i], ModifierKeys(), s[i])); }

struct Gestures : AudioProcessorParameter::Listener
{
    int begun = 0, ended = 0;
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override { ++(starting ? begun : ended); }
};

// What a window does: it keeps the last picture and draws only what somebody asked for.
struct Screen final : CachedComponentImage
{
    explicit Screen (Component& c) : owner (c), im (Image::RGB, c.getWidth(), c.getHeight(), true) { dirty.add (c.getLocalBounds()); }
    void paint (Graphics& g) override { owner.paintEntireComponent (g, true); }
    bool invalidateAll() override { dirty.add (owner.getLocalBounds()); return false; }
    bool invalidate (const Rectangle<int>& a) override { dirty.add (a); return false; }
    void releaseResources() override {}
    void flush() { if (dirty.isEmpty()) return; auto d = dirty; dirty.clear(); d.clipTo (owner.getLocalBounds()); Graphics g (im); if (g.reduceClipRegion (d)) owner.paintEntireComponent (g, true); }
    int wrong (Rectangle<int> in) // pixels that a complete new drawing would change
    {
        flush(); Image f (Image::RGB, im.getWidth(), im.getHeight(), true); { Graphics g (f); owner.paintEntireComponent (g, true); }
        const Image::BitmapData a (im, Image::BitmapData::readOnly), b (f, Image::BitmapData::readOnly); int n = 0;
        for (int y = in.getY(); y < in.getBottom(); ++y) for (int x = in.getX(); x < in.getRight(); ++x) { const auto p = a.getPixelColour (x, y), q = b.getPixelColour (x, y); n += std::abs (p.getRed() - q.getRed()) > 24 || std::abs (p.getGreen() - q.getGreen()) > 24 || std::abs (p.getBlue() - q.getBlue()) > 24; }
        return n;
    }
    Component& owner; Image im; RectangleList<int> dirty;
};

// Every line of text as it is drawn, with its place. One that was cut ends with dots.
struct Drawn { String text; Rectangle<float> box; bool cut() const { return text.containsChar (0x2026) || text.endsWith ("..."); } };
struct Reader final : LowLevelGraphicsSoftwareRenderer
{
    explicit Reader (const Image& i) : LowLevelGraphicsSoftwareRenderer (i) {}
    void drawGlyphs (Span<const uint16_t> glyphs, Span<const Point<float>> at, const AffineTransform& t) override
    {
        static std::map<Typeface*, std::map<int, juce_wchar>> books; const auto f = getFont(); const auto face = f.getTypefacePtr(); auto& book = books[face.get()];
        if (book.empty()) for (juce_wchar c = 32; c < 0x2700; ++c) if (const auto g = face->getNominalGlyphForCodepoint (c)) book.emplace ((int) *g, c);
        const auto place = t.followedBy (now);
        for (size_t i = 0; i < glyphs.size(); ++i)
        {
            const auto c = book.find ((int) glyphs[i]); const auto s = c != book.end() ? String::charToString (c->second) : String ("?"); const auto p = at[i].transformedBy (place); const float h = f.getHeight() * 0.62f;
            const Rectangle<float> box (p.x, p.y - h, GlyphArrangement::getStringWidth (f, s), h);
            if (i == 0 || std::abs (texts.back().box.getBottom() - p.y) > 1.0f) texts.push_back ({ s, box }); else { texts.back().text << s; if (s != " ") texts.back().box = texts.back().box.getUnion (box); }
        }
        LowLevelGraphicsSoftwareRenderer::drawGlyphs (glyphs, at, t);
    }
    void setOrigin (Point<int> o) override              { now = AffineTransform::translation (o).followedBy (now); LowLevelGraphicsSoftwareRenderer::setOrigin (o); }
    void addTransform (const AffineTransform& t) override { now = t.followedBy (now); LowLevelGraphicsSoftwareRenderer::addTransform (t); }
    void saveState() override                             { before.push_back (now); LowLevelGraphicsSoftwareRenderer::saveState(); }
    void restoreState() override                          { now = before.back(); before.pop_back(); LowLevelGraphicsSoftwareRenderer::restoreState(); }
    std::vector<Drawn> texts; AffineTransform now; std::vector<AffineTransform> before;
};
std::vector<Drawn> read (Component& c) { Image im (Image::RGB, jmax (1, c.getWidth()), jmax (1, c.getHeight()), true); Reader r (im); { Graphics g (r); c.paintEntireComponent (g, true); } return r.texts; }
String joined (const std::vector<Drawn>& v, Rectangle<int> in = {}) { String s; for (const auto& d : v) if (in.isEmpty() || in.toFloat().contains (d.box.getCentre())) s << d.text; return s.removeCharacters (" "); }

struct Head final : AudioPlayHead // a DAW that plays at its own tempo
{
    double bpm = 90.0; // 0: it gives none
    Optional<PositionInfo> getPosition() const override { PositionInfo i; if (bpm > 0.0) i.setBpm (bpm); i.setPpqPosition (0.0); i.setIsPlaying (true); return i; }
};
// Does the processor say whether the DAW's tempo is in use? Then the page has to show it at once.
template <typename Rig> bool tells (const Rig&) { return requires (const Rig& x) { x.hostTempo(); }; }
// Something the page cannot do anything about. It is said, but it is not a fault of the page.
void note (const String& what, bool good) { std::printf ("note  %s: %s\n", what.toRawUTF8(), good ? "all right" : "STILL OPEN, not in this page"); std::fflush (stdout); }
} // namespace

int main (int argc, char** argv)
{
    RigProcessor::libraryAtStart = false;                 // the sizes below are those of a window without the list
    const OwnDocuments documents; ScopedJuceInitialiser_GUI gui; std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter()));
    p->setPlayConfigDetails (2, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); p->loadStarter (2); // drive, drive, amp, cabinet, delay, reverb
    RigEditor editor (*p); editor.setSize (1280, 800); editor.setVisible (true); editor.refresh(); // visible, but on no desktop
    MenusInside menus (editor); Hand hand { editor };

    // ---- the page and its parts, by name
    theme::Segments* places = nullptr; Button* gear = nullptr; for (auto* c : editor.getChildren()) { if (c->getTitle() == "Places") places = dynamic_cast<theme::Segments*> (c); if (c->getTitle() == "Settings") gear = dynamic_cast<Button*> (c); }
    if (places == nullptr || gear == nullptr) { std::printf ("the places are not there\n"); return 1; }
    Panel* page = nullptr; const auto look = [&] (int times = 2) { editor.refresh(); for (int i = 0; i < times; ++i) page->tick(); }; // as the window does it 30 times a second
    const auto openTab = [&] (int place) { constexpr int at[] { 0, 2, 3, 1, 4 }; hand.click (place == RigEditor::settingsPlace ? hand.spot (*gear, 0.5f, 0.5f) : hand.spot (*places, ((float) at[place] + 0.5f) / 5.0f, 0.5f)); wait (60); };
    openTab (3); for (auto* c : editor.getChildren()) if (auto* q = dynamic_cast<Panel*> (c); q != nullptr && q->isVisible()) page = q;
    check ("the Live tab opens the page", page != nullptr); if (page == nullptr) return 1;
    const auto component = [&] (const String& name) -> Component& { for (auto* c : page->getChildren()) if (c->getName() == name) return *c; std::printf ("no part called %s\n", name.toRawUTF8()); std::exit (1); };
    auto &tuner = component ("Tuner"), &tap = component ("Tap tempo"), &midi = component ("MIDI");
    const auto scene = [&] (int i) -> Component& { return component ("Scene " + String (i)); };
    const auto macro = [&] (int i) -> Component& { return component ("Macro " + String (i)); };
    const auto key = [&] (Component& in, const char* name) -> Button& { return *find<Button> (in, name); };
    auto &power = key (tuner, "tuner"), &lower = key (tuner, "ref-"), &higher = key (tuner, "ref+"), &mute = key (tuner, "mute"), &learn = key (midi, "learn");
    // MIDI is a sheet over the page, open only while it is needed.
    auto &sheetKey = key (*page, "midi"), &done = key (midi, "done"); const auto sheet = [&] (bool open) { if (midi.isVisible() != open) hand.click (open ? sheetKey : done); wait (40); };
    auto& view = *find<Viewport> (midi); auto& rows = *view.getViewedComponent();
    std::array<AudioProcessorParameter*, 6> knob {}; for (auto* q : p->getParameters()) for (int i = 0; i < 6; ++i) if (q->getName (32) == "Macro " + String (i + 1)) knob[(size_t) i] = q;
    const auto parameter = [&] (int i) { return knob[(size_t) i - 1]; };

    // ---- what the engine says
    const auto state = [&] { return p->edit ([] (mr::Engine& e) { return e.state(); }); };
    const auto globals = [&] { return p->edit ([] (mr::Engine& e) { return e.globals(); }); };
    const auto revision = [&] { return p->edit ([] (mr::Engine& e) { return e.revision(); }); };
    const auto undo = [&] { p->edit ([] (mr::Engine& e) { e.undo(); }); editor.refresh(); };
    const auto value = [&] (mr::BlockId id, int i) { for (const auto& b : state().blocks) if (b.id == id) return b.values[(size_t) i]; return -1.0e9f; };
    const auto spec = [&] (mr::BlockId id, int i) { for (const auto& b : state().blocks) if (b.id == id) return editor.def (b.effectId)->info.params[(size_t) i]; return mr::ParamSpec {}; };
    const auto effect = [&] (mr::BlockId id) { for (const auto& b : state().blocks) if (b.id == id) { return fullName (editor.def (b.effectId)->info); } return String(); };
    using Source = mr::Binding::Source;
    const auto bound = [&] (Source s, int index) { std::vector<mr::Binding> r; for (const auto& b : state().bindings) if (b.source == s && (index < 0 || b.sourceIndex == index)) r.push_back (b); return r; };
    const auto has = [&] (const std::vector<mr::Binding>& v, mr::BlockId id, int i) { return std::any_of (v.begin(), v.end(), [&] (const mr::Binding& b) { return b.block == id && b.param == i; }); };
    const auto near = [] (float a, float b, float by) { return std::abs (a - b) <= by; };

    // ---- sound and controllers going in, output level coming out
    double phase = 0.0;
    const auto play = [&] (double hz, int blocks, const MidiMessage* m = nullptr)
    {
        AudioBuffer<float> b (2, 256); float peak = 0.0f;
        for (int k = 0; k < blocks; ++k)
        {
            for (int n = 0; n < 256; ++n) { phase += hz / 48000.0; const float x = hz > 0.0 ? 0.3f * (float) (std::sin (phase * MathConstants<double>::twoPi) + 0.4 * std::sin (2.0 * phase * MathConstants<double>::twoPi)) : 0.0f; b.setSample (0, n, x); b.setSample (1, n, x); }
            MidiBuffer in; if (m != nullptr && k == 0) in.addEvent (*m, 0);
            p->processBlock (b, in); if (k > blocks / 2) peak = jmax (peak, b.getMagnitude (0, 256));
        }
        return peak;
    };
    const auto pedal = [&] (int channel, int number, int v) { const auto m = MidiMessage::controllerEvent (channel, number, v); play (0.0, 1, &m); wait (120); };
    const auto reading = [&] { return p->edit ([] (mr::Engine& e) { return e.tuner(); }); };
    const auto hear = [&] (double hz) { play (hz, 120); wait (120); return reading(); };

    // ---- the menu that is open, item by item
    const auto openMenus = [&] { std::vector<Component*> r; for (auto* c : editor.getChildren()) if (c->getName() == "menu" && c->isVisible()) r.push_back (c); return r; };
    // (an effect may be listed without the explanations behind its name)
    const auto item = [&] (const String& name, bool more = false) -> std::unique_ptr<AccessibilityHandler> { if (const auto open = openMenus(); ! open.empty()) for (auto* c : open.back()->getChildren()) if (auto h = c->createAccessibilityHandler(); h != nullptr && h->getTitle().isNotEmpty() && (h->getTitle() == name || (more && name.startsWithIgnoreCase (h->getTitle())))) return h; return nullptr; };
    const auto choose = [&] (const StringArray& path)
    {
        if (! waitFor ([&] { return ! openMenus().empty(); }, 5000)) return false;
        for (int k = 0; k < path.size(); ++k) { auto i = item (path[k], k + 1 < path.size()); if (i == nullptr) { PopupMenu::dismissAllActiveMenus(); wait (30); return false; } i->getActions().invoke (AccessibilityActionType::press); }
        wait (60); return true;
    };
    const auto ticked = [&] (const StringArray& path)
    {
        if (! waitFor ([&] { return ! openMenus().empty(); }, 5000)) return -1;
        int r = -1; for (int k = 0; k < path.size(); ++k) if (auto i = item (path[k], k + 1 < path.size())) { r = i->getCurrentState().isChecked(); if (k + 1 < path.size()) i->getActions().invoke (AccessibilityActionType::press); } else { r = -1; break; }
        PopupMenu::dismissAllActiveMenus(); wait (30); return r;
    };

    // ---- the message at the top. The smallest window has the least room for it.
    const auto said = [&] (const String& words) { const auto all = read (editor); return std::any_of (all.begin(), all.end(), [&] (const Drawn& d) { return d.text.contains (words); }); };
    const auto lineIn = [&] (const String& words) { for (const auto& d : read (editor)) if (d.text.contains (words)) return d.text; return String ("not there"); };
    const auto tip = [] (Component& c) { auto* t = dynamic_cast<TooltipClient*> (&c); return t != nullptr ? t->getTooltip() : String(); };

    // ---- pictures
    const auto file = [&] (const String& name) { auto folder = File::getCurrentWorkingDirectory().getChildFile (String (argv[1])); if (folder.hasFileExtension ("png")) folder = folder.getParentDirectory(); folder.createDirectory(); return folder.getChildFile (name + ".png"); };
    const auto picture = [&] (const String& name, int w, int h)
    {
        if (argc < 2) return;
        const auto home = page->getBounds(); page->setSize (w, h); wait (60);
        Image im (Image::RGB, w, h, true); { Graphics g (im); g.fillAll (theme::ground); g.drawImageAt (page->createComponentSnapshot (page->getLocalBounds(), true, 1.0f), 0, 0); }
        const auto f = file (name); f.deleteFile(); if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (im, *o);
        page->setBounds (home); wait (30);
    };
    const auto pictures = [&] (const String& name) { picture (name + "-small", 968, 544); picture (name + "-large", 1392, 756); };

    const auto blocks = state().blocks; const auto drive = blocks[0].id, second = blocks[1].id, amp = blocks[2].id;
    wait (700); pictures ("empty"); page->createComponentSnapshot (page->getLocalBounds()); // drawn once, as on a screen

    // ==== tuner ===========================================================================
    part ("Tuner");
    check ("deaf before it is switched on, and no Mute key that could worry anybody", ! hear (110.0).valid && ! mute.isVisible());
    hand.click (power); auto r = hear (110.05);
    check ("the key switches it on: it hears A2", r.valid && r.midiNote == 45 && near (r.cents, 0.8f, 1.0f), String (r.hz, 2) + " Hz");
    check ("muted while tuning", globals().tunerMutes && play (110.05, 60) < 0.001f);
    hand.click (mute); check ("Mute off: the sound is back", ! globals().tunerMutes && play (110.05, 60) > 0.01f);
    hand.click (mute); check ("Mute on again", globals().tunerMutes && play (110.05, 60) < 0.001f);
    hand.click (lower); hand.click (lower); check ("- lowers the reference by 1 Hz", near (globals().tunerReferenceHz, 438.0f, 0.001f));
    r = hear (110.05); check ("and the reading follows", r.valid && near (r.cents, 0.79f + 7.89f, 1.0f), String (r.cents, 1) + " cents");
    for (int i = 0; i < 40; ++i) hand.click (higher); check ("+ stops at 466 Hz", near (globals().tunerReferenceHz, 466.0f, 0.001f));
    for (int i = 0; i < 60; ++i) hand.click (lower); check ("- stops at 415 Hz", near (globals().tunerReferenceHz, 415.0f, 0.001f));
    for (int i = 0; i < 25; ++i) hand.click (higher); check ("and back to 440 Hz", near (globals().tunerReferenceHz, 440.0f, 0.001f));
    p->edit ([] (mr::Engine& e) { auto g = e.globals(); g.tunerReferenceHz = 400.0f; e.setGlobals (g); }); page->sync();
    hand.click (lower); check ("- never raises a low reference from a project", globals().tunerReferenceHz <= 400.0f, String (globals().tunerReferenceHz, 1) + " Hz");
    p->edit ([] (mr::Engine& e) { auto g = e.globals(); g.tunerReferenceHz = 440.0f; e.setGlobals (g); }); page->sync();
    openTab (1); check ("leaving the page switches it off", ! hear (110.05).valid && play (110.05, 60) > 0.01f);
    openTab (3); check ("coming back does not switch it on again: no page may silence the rig by itself", ! hear (110.05).valid && play (110.05, 60) > 0.01f && ! power.getToggleState() && ! mute.isVisible());
    const auto tuning = [&] (bool on) { if (power.getToggleState() != on) hand.click (power); };
    tuning (true); check ("the key does", hear (110.05).valid && play (110.05, 60) < 0.001f);
    // The other places have a button for it at the top. Both are one tuner: what sounds, or is muted, can always be seen.
    TextButton* header = nullptr; for (auto* c : editor.getChildren()) if (auto* b = dynamic_cast<TextButton*> (c); b != nullptr && b->getButtonText() == "Tuner") header = b;
    tuning (false); check ("the button at the top gives way to the key of the page", ! header->isVisible()); openTab (1); hand.click (*header); wait (80); check ("on another page the button at the top switches it on", header->getToggleState() && hear (110.05).valid);
    openTab (3); check ("  then this page shows the same tuner, on", power.getToggleState() && mute.isVisible() && hear (110.05).valid); hand.click (power); wait (60); check ("  and its key switches off both: the sound is back", ! power.getToggleState() && ! header->getToggleState() && ! hear (110.05).valid && play (110.05, 60) > 0.01f);
    openTab (1); wait (400); check ("  it stays off on the next page", ! header->getToggleState() && ! hear (110.05).valid); hand.click (*header); openTab (3); openTab (1); wait (80); check ("lit at the top, it goes on after a look at this page", header->getToggleState() && hear (110.05).valid && play (110.05, 60) < 0.001f);
    hand.click (*header); wait (60); check ("  and off is off", ! hear (110.05).valid && play (110.05, 60) > 0.01f); openTab (3); check ("  here as well", ! power.getToggleState() && ! hear (110.05).valid); tuning (true);
    tuning (false); check ("the key switches it off", ! hear (110.05).valid);
    {
        auto* screen = new Screen (editor); editor.setCachedComponentImage (screen); const auto run = [&] (int ms) { for (const double end = millis() + ms; millis() < end;) { pump (16); screen->flush(); } };
        int stale = 0; run (900); for (int i = 0; i < 4; ++i) { tuning (true); run (500); wait (34); screen->flush(); power.onClick(); wait (34); run (500); stale += screen->wrong (editor.getLocalArea (&tuner, tuner.getLocalBounds())) > 200; editor.repaint(); }
        check ("switched off without a note, it leaves the page at once", stale == 0 && ! said ("Listening"), String (stale) + " of 4 stayed wrong"); editor.setCachedComponentImage (nullptr);
    }

    // ==== scenes ==========================================================================
    part ("Scenes");
    const auto type0 = spec (drive, 0); const auto turn = [&] (float t) { p->edit ([&] (mr::Engine& e) { e.setParameter (drive, 0, type0.min + (type0.max - type0.min) * t); }); editor.refresh(); };
    const auto at = [&] { return (value (drive, 0) - type0.min) / (type0.max - type0.min); };
    const auto stored = [&] (int i) { return ! state().scenes[(size_t) i - 1].entries.empty(); };
    const auto hold = [&] (Component& c, int ms) { hand.press (hand.spot (c, 0.45f, 0.85f)); if (ms > 0) wait (ms); else { const auto was = revision(); waitFor ([&] { return revision() != was; }, 20000); wait (60); } hand.release(); wait (40); }; // 0: until it is saved
    const auto clickScene = [&] (int i) { hand.click (scene (i), 0.45f, 0.85f); wait (40); };

    // Only what is saved has a key, and one more for the next.
    const auto keysThere = [&] { String s; for (int i = 1; i <= 8; ++i) if (scene (i).isVisible()) s << i; return s; }; const auto quietly = [&] (int i) { if (auto* e = find<TextEditor> (scene (i))) { e->keyPressed (KeyPress (KeyPress::escapeKey)); wait (40); } };
    const auto save = [&] (int i) { if (stored (i)) { hold (scene (i), 0); return; } wait (60); clickScene (i); wait (60); quietly (i); wait (60); };
    wait (60); check ("without a scene there is one key, for a new one", keysThere() == "1", keysThere()); auto before = revision();
    turn (0.2f); before = revision(); clickScene (1); check ("one press saves the sound", stored (1) && state().activeScene == 0 && revision() == before + 1, "changes " + String (revision() - before)); check ("  and its name can be typed at once", find<TextEditor> (scene (1)) != nullptr && find<TextEditor> (scene (1))->getHighlightedText() == "Scene 1"); quietly (1); wait (60); check ("  the next key stands beside it", keysThere() == "12", keysThere());
    turn (0.8f); save (2); check ("another sound in the next scene", stored (2) && state().activeScene == 1);
    save (3); check ("a third", stored (3) && keysThere() == "1234", keysThere()); before = revision(); hold (scene (3), 0); check ("holding a key saves over it, and letting go does not recall as well", revision() == before + 1, "changes " + String (revision() - before)); undo();
    undo(); wait (60); check ("one undo takes a saved scene back, and its key", ! stored (3) && stored (2) && state().activeScene == 1 && keysThere() == "123", keysThere());
    clickScene (1); check ("a click recalls the first", near (at(), 0.2f, 0.001f) && state().activeScene == 0);
    clickScene (2); check ("and the second", near (at(), 0.8f, 0.001f) && state().activeScene == 1);
    turn (0.5f); hand.press (hand.spot (scene (1), 0.45f, 0.85f)); hand.drag (hand.spot (tap, 0.5f, 0.5f)); wait (1100); hand.release(); wait (40);
    check ("pressed, but dragged away: neither stored nor recalled", near (at(), 0.5f, 0.001f) && near ((state().scenes[0].entries[0].values[0] - type0.min) / (type0.max - type0.min), 0.2f, 0.001f));
    clickScene (2);

    const auto name = [&] (int i) { return ui::text (state().scenes[(size_t) i - 1].name); };
    const auto pencil = [&] (int i) { hand.click (hand.corner (scene (i), 20.0f, 20.0f)); return find<TextEditor> (scene (i)); };
    const auto writing = [&] (int i) { auto* e = find<TextEditor> (scene (i)); return e != nullptr && e->isVisible(); };
    before = revision();
    if (auto* e = pencil (1)) { check ("the pencil opens a text field with the name", e->getText() == "Scene 1" && e->getHighlightedText() == "Scene 1"); type (*e, "Verse"); e->keyPressed (KeyPress (KeyPress::returnKey)); wait (40); }
    check ("Return keeps the new name", name (1) == "Verse" && ! writing (1)); check ("and does not touch the sound", state().activeScene == 1 && near (at(), 0.8f, 0.001f));
    if (auto* e = pencil (1)) { type (*e, "Wrong"); e->keyPressed (KeyPress (KeyPress::escapeKey)); wait (40); } check ("Escape keeps the old one", name (1) == "Verse" && ! writing (1));
    if (auto* e = pencil (1)) { e->keyPressed (KeyPress (KeyPress::deleteKey)); type (*e, "   "); e->keyPressed (KeyPress (KeyPress::returnKey)); wait (40); } check ("an empty name is refused", name (1) == "Verse" && ! writing (1));
    if (auto* e = pencil (2)) { type (*e, "Chorus with a very long name indeed"); e->focusLost (Component::focusChangedByMouseClick); wait (40); } check ("clicking elsewhere keeps the name, 24 letters at most", name (2) == String ("Chorus with a very long name indeed").substring (0, 24).trim(), name (2));
    check ("a click elsewhere on the page takes the keyboard from the text field", page->getWantsKeyboardFocus());
    if (auto* e = pencil (2)) { type (*e, "Chorus"); pencil (2); wait (40); } check ("the pencil a second time keeps what was typed", name (2) == "Chorus" && ! writing (2), name (2));
    if (auto* e = pencil (2)) { type (*e, "Bridge"); hand.click (scene (2), 0.45f, 0.1f); wait (40); } wait (40); before = revision(); check ("so does a click on the key itself", name (2) == "Bridge" && ! writing (2), name (2));
    hand.keys = ModifierKeys::rightButtonModifier; clickScene (2); hand.keys = 0; check ("a right click opens the text field too", writing (2)); quietly (2);
    p->edit ([] (mr::Engine& e) { e.nameScene (2, "Solo"); }); editor.refresh(); wait (60); turn (1.0f); save (3); check ("a name that was there before stays when it is saved", name (3) == "Solo" && stored (3));
    for (int i = 4; i <= 8; ++i) { save (i); check ("scene " + String (i) + " is saved", stored (i) && state().activeScene == i - 1); } wait (60); check ("eight of them: no key for another", keysThere() == "12345678", keysThere()); for (int i = 4; i <= 8; ++i) undo(); wait (60);
    // The effects between the scenes and the knobs: each is switched with one press.
    { auto& row = component ("Effects"); const auto on = [&] { return p->edit ([&] (mr::Engine& e) { for (const auto& b : e.state().blocks) if (b.id == drive) return b.enabled; return false; }); }; const bool was = on(); hand.click (row, 0.02f, 0.5f); wait (60); check ("an effect is switched on this page", row.isVisible() && on() != was); hand.click (row, 0.02f, 0.5f); wait (60); check ("  and back", on() == was); }

    // ==== macros ==========================================================================
    part ("Macros");
    for (int i = 1; i <= 6; ++i)
    {
        Gestures g; parameter (i)->addListener (&g); const auto start = hand.spot (macro (i), 0.5f, 0.35f);
        hand.press (start); hand.drag (start.translated (0.0f, -60.0f)); hand.release();
        check ("macro " + String (i) + " turns with the mouse, as one gesture", near (parameter (i)->getValue(), 0.36f, 0.02f) && g.begun == 1 && g.ended == 1, String (parameter (i)->getValue(), 3)); parameter (i)->removeListener (&g);
    }
    {
        const auto start = hand.spot (macro (1), 0.5f, 0.35f); parameter (1)->setValueNotifyingHost (0.2f);
        hand.press (start); hand.drag (start.translated (0.0f, -50.0f)); const float coarse = parameter (1)->getValue();
        hand.keys = ModifierKeys::shiftModifier; hand.drag (start.translated (0.0f, -50.0f)); check ("pressing Shift on the way does not make it jump", near (parameter (1)->getValue(), coarse, 0.01f), String (coarse, 2) + " to " + String (parameter (1)->getValue(), 2));
        hand.drag (start.translated (0.0f, -100.0f)); check ("with Shift it turns finely", near (parameter (1)->getValue(), coarse + 0.06f, 0.015f), String (parameter (1)->getValue(), 3)); hand.keys = 0;
        hand.drag (start.translated (0.0f, -600.0f)); check ("it stops at the end", parameter (1)->getValue() == 1.0f);
        hand.drag (start.translated (0.0f, -550.0f)); check ("and turns back at once", near (parameter (1)->getValue(), 0.7f, 0.05f), String (parameter (1)->getValue(), 2)); hand.release();
        Gestures g; parameter (1)->addListener (&g); hand.click (start, 1); hand.click (start, 2); check ("a double click goes back to zero, inside a gesture", parameter (1)->getValue() == 0.0f && g.begun == g.ended && g.begun >= 3, String (g.begun) + " gestures"); parameter (1)->removeListener (&g);
    }
    const auto nameOf = [&] (mr::BlockId id, int i) { return StringArray { effect (id), ui::text (spec (id, i).name) }; };
    const auto label = [&] (int i) { return hand.spot (macro (i), 0.5f, 0.92f); };
    for (int i = 1; i <= 6; ++i) { hand.click (label (i)); const bool ok = choose (nameOf (drive, 0)); check ("macro " + String (i) + ": click the name, choose an effect and a knob", ok && has (bound (Source::macro, i - 1), drive, 0) && bound (Source::macro, i - 1).size() == 1); if (i > 1) { hand.click (label (i)); choose ({ "Remove all" }); check ("  and remove it", bound (Source::macro, i - 1).empty()); } }
    parameter (1)->setValueNotifyingHost (1.0f); wait (120); check ("turned up, the knob of the effect is at its end", near (at(), 1.0f, 0.001f));
    { const auto s = hand.spot (macro (1), 0.5f, 0.35f); hand.press (s); hand.drag (s.translated (0.0f, 400.0f)); hand.release(); wait (120); } check ("dragged down, it is at the other end", near (at(), 0.0f, 0.001f));
    hand.keys = ModifierKeys::rightButtonModifier; hand.click (macro (1), 0.5f, 0.35f); hand.keys = 0; check ("a right click on the knob opens the menu as well", choose (nameOf (amp, 0)) && bound (Source::macro, 0).size() == 2 && has (bound (Source::macro, 0), amp, 0));
    hand.click (label (1)); check ("the menu ticks what is assigned", ticked (nameOf (amp, 0)) == 1); hand.click (label (1)); check ("  and nothing else", ticked (nameOf (amp, 1)) == 0);
    hand.click (label (1)); choose (nameOf (drive, 0)); check ("choosing a ticked one again removes only that", bound (Source::macro, 0).size() == 1 && has (bound (Source::macro, 0), amp, 0));
    hand.click (label (1)); choose ({ "Remove all" }); check ("Remove all empties the macro", bound (Source::macro, 0).empty());

    // An assignment takes over the value there is. Nothing may jump, neither now nor at the first touch.
    const auto nudge = [&] (int i, float by = -2.0f) { const auto s = hand.spot (macro (i), 0.5f, 0.35f); hand.press (s); hand.drag (s.translated (0.0f, by)); hand.release(); wait (120); };
    const auto bind = [&] (int i, mr::BlockId id, int k) { hand.click (label (i)); const auto was = bound (Source::macro, i - 1).size(); const bool ok = choose (nameOf (id, k)) && waitFor ([&] { return bound (Source::macro, i - 1).size() != was; }, 2000); wait (150); return ok; };
    const auto travel = [&] (mr::BlockId id, int i) { const auto s = spec (id, i); return std::pow ((value (id, i) - s.min) / (s.max - s.min), s.skew); };
    const auto settle = [&] { wait (100); editor.refresh(); for (int i = 0; i < 8; ++i) page->tick(); }; // a quarter of a second for the page, however busy the computer is
    parameter (1)->setValueNotifyingHost (0.0f); wait (120); turn (0.5f);
    check ("a macro at zero is assigned: the effect keeps its value", bind (1, drive, 0) && near (at(), 0.5f, 0.001f), String (at(), 3)); nudge (1); check ("  the first touch moves it a little, not to zero", near (at(), 0.512f, 0.006f), String (at(), 3));
    {
        mr::BlockId bent = 0; int which = -1; for (const auto& k : blocks) for (int i = 0; i < (int) k.values.size() && which < 0; ++i) if (const auto s = spec (k.id, i); s.skew != 1.0f && s.choices.empty() && s.unit != mr::Unit::choice && s.unit != mr::Unit::onOff) { bent = k.id; which = i; }
        const auto s = spec (bent, which); const float middle = (float) (s.min + (s.max - s.min) * std::pow (0.3, 1.0 / s.skew)); p->edit ([&] (mr::Engine& e) { e.setParameter (bent, which, middle); }); editor.refresh();
        parameter (2)->setValueNotifyingHost (1.0f); wait (120); const bool ok = which >= 0 && bind (2, bent, which); const float was = travel (bent, which);
        check ("a macro at 100, and a knob whose travel is not even: no jump either", ok && near (travel (bent, which), 0.3f, 0.006f), String (value (bent, which), 3) + " of " + String (middle, 3));   // (the plug-in's parameter has steps of 0.01)
        nudge (2, 2.0f);
        check ("  nor at the first touch", near (travel (bent, which), was - 0.012f, 0.006f), String (was, 3) + " to " + String (travel (bent, which), 3));
        hand.click (label (2)); choose ({ "Remove all" });
    }
    p->edit ([&] (mr::Engine& e) { const auto s = spec (amp, 0); e.setParameter (amp, 0, s.min); }); editor.refresh();
    check ("a second one starts where the macro stands, and a message says so", bind (1, amp, 0) && near (travel (amp, 0), at(), 0.01f) && near (at(), 0.512f, 0.006f) && said ("now follows Macro 1"), String (travel (amp, 0), 3) + " and " + String (at(), 3));
    undo(); check ("  one undo takes both back, the assignment and the value", bound (Source::macro, 0).size() == 1 && near (travel (amp, 0), 0.0f, 0.001f));
    turn (0.9f); settle(); nudge (1); check ("the effect was changed elsewhere, by a scene or its own knob: the macro goes on from there", near (at(), 0.912f, 0.006f), String (at(), 3));
    parameter (1)->setValueNotifyingHost (0.0f); wait (120); turn (0.7f); settle(); { const auto s = hand.spot (macro (1), 0.5f, 0.35f); hand.click (s, 1); hand.click (s, 2); wait (120); } check ("  and a double click still brings it to zero", near (at(), 0.0f, 0.001f), String (at(), 3));
    hand.click (label (1)); choose ({ "Remove all" }); parameter (1)->setValueNotifyingHost (0.0f); wait (120);

    // ==== MIDI ============================================================================
    part ("MIDI");
    check ("the sheet is closed at first", ! midi.isVisible()); sheet (true); check ("its key opens it", midi.isVisible()); sheet (false); check ("Done closes it", ! midi.isVisible());
    const auto assign = [&] (mr::BlockId id, int i) { sheet (true); hand.click (learn); return choose (nameOf (id, i)); };
    check ("Assign, then an effect and a knob: it waits for a controller", assign (drive, 0) && p->learning()); wait (100); pictures ("waiting");
    pedal (3, 11, 127); auto b = bound (Source::midiCc, 11);
    check ("the first controller that moves is taken, with its channel", ! p->learning() && b.size() == 1 && b[0].midiChannel == 3 && has (b, drive, 0)); check ("and works at once", near (at(), 1.0f, 0.001f));
    pedal (3, 11, 0); check ("the pedal moves the knob", near (at(), 0.0f, 0.001f));
    pedal (4, 11, 127); check ("another channel does not", near (at(), 0.0f, 0.001f)); pedal (3, 12, 127); check ("nor another controller", near (at(), 0.0f, 0.001f));
    look(); check ("the list has one line", rows.getHeight() > 0 && rows.isVisible());
    assign (second, 0); hand.click (learn); wait (60); check ("the button cancels while it waits", ! p->learning() && openMenus().empty()); PopupMenu::dismissAllActiveMenus(); wait (30);
    p->learnMidi (0, 0); pedal (3, 13, 100); check ("  and the next controller assigns nothing", bound (Source::midiCc, 13).empty());
    assign (amp, 0); pedal (3, 11, 64); assign (amp, 1); pedal (3, 11, 64); assign (second, 0); pedal (3, 20, 64);
    check ("three knobs on one pedal, one on another", bound (Source::midiCc, 11).size() == 3 && bound (Source::midiCc, 20).size() == 1);

    // The lines, from the top. Their order is the page's; it is found by what a click removes. They are as high as their
    // names need, so the crosses are found as the pointer finds them.
    const auto crosses = [&]
    {
        // One line begins where the other ends, and beside the crosses each says what it is.
        std::vector<float> r; const auto at = [&] (float x, float y) { rows.mouseMove (hand.event (rows, editor.getLocalPoint (&rows, Point<float> (x, y)), false)); return tip (rows); }; float from = 0.0f; String was = at (80.0f, 0.5f);
        for (float y = 1.5f; y < (float) rows.getHeight() + 2.0f; y += 1.0f) if (const auto t = at (80.0f, y); t != was) { if (const float mid = (from + y) * 0.5f; was.isNotEmpty() && at ((float) rows.getWidth() - 15.0f, mid) == "Remove") r.push_back (mid); from = y; was = t; }
        rows.mouseExit (hand.event (rows, {}, false)); return r;
    };
    const auto beside = [&] (int i, float fromRight) { const auto all = crosses(); return i < (int) all.size() ? editor.getLocalPoint (&rows, Point<float> ((float) rows.getWidth() - fromRight, all[(size_t) i])) : Point<float> (-9.0f, -9.0f); };
    const auto cross = [&] (int i) { return beside (i, 15.0f); };
   #if JUCE_WINDOWS
    const double twice = jmax (MouseEvent::getDoubleClickTimeout(), (int) GetDoubleClickTime()); // so long after the first click a second one still belongs to it
   #else
    const double twice = jmax (MouseEvent::getDoubleClickTimeout(), 500);
   #endif
    double last = -1.0e9; const auto remove = [&] (int i) { waitFor ([&] { return millis() > last + twice + 20.0; }, 5000); hand.click (cross (i)); last = millis(); look(); };
    look(); const auto all = bound (Source::midiCc, -1); check ("four lines, four crosses", all.size() == 4 && crosses().size() == 4);
    hand.press (beside (0, 60.0f)); hand.drag (cross (0)); hand.release(); look(); check ("pressed beside the cross and let go on it: nothing is removed", bound (Source::midiCc, -1).size() == all.size());
    hand.press (cross (0)); hand.drag (hand.spot (tap, 0.5f, 0.5f)); hand.release(); look(); check ("pressed on the cross and let go elsewhere: nothing either", bound (Source::midiCc, -1).size() == all.size());
    remove (1); b = bound (Source::midiCc, 11);
    check ("the cross of the second line removes only that one of three", b.size() == 2 && has (b, drive, 0) && ! has (b, amp, 0) && has (b, amp, 1) && bound (Source::midiCc, 20).size() == 1);
    const float still = value (amp, 0); pedal (3, 11, 127); check ("the pedal still moves the other two", near (at(), 1.0f, 0.001f) && near (value (amp, 1), spec (amp, 1).max, 0.001f) && value (amp, 0) == still);
    remove (1); check ("the lines below move up and keep their order", bound (Source::midiCc, 11).size() == 1 && has (bound (Source::midiCc, 11), drive, 0) && bound (Source::midiCc, 20).size() == 1);

    for (int i = 0; i < 8; ++i) { assign (amp, i % (int) editor.block (amp)->values.size()); pedal (1, 30 + i, 10); } look();
    const auto many = bound (Source::midiCc, -1).size(); editor.setSize (1040, 660); look(); check ("ten assignments: in the smallest window the list scrolls", many == 10 && crosses().size() == 10 && rows.getHeight() > view.getHeight());
    view.setViewPosition (0, 100000); remove (9); check ("and the last one can be removed there", bound (Source::midiCc, -1).size() == 9 && bound (Source::midiCc, 37).empty());

    // Two clicks on the same place, near and far apart. Only those count that really came within the time of a double click.
    const auto twoClicks = [&] (double share) -> int
    {
        for (int attempt = 0; attempt < 20; ++attempt)
        {
            p->edit ([&] (mr::Engine& e) { for (int i = 0; i < 9; ++i) { mr::Binding n; n.source = Source::midiCc; n.sourceIndex = 50 + i; n.block = amp; e.setBinding (n); } }); look(); view.setViewPosition (0, 0);
            const auto was = bound (Source::midiCc, -1).size(); waitFor ([&] { return millis() > last + twice + 20.0; }, 5000);
            const auto place = cross (0); const double first = millis(); hand.click (place); look(); while (millis() < first + share * twice) Thread::sleep (1);
            hand.click (place, 2); const double second = millis(); last = second; look(); if (second - first < twice) return (int) (was - bound (Source::midiCc, -1).size());
        }
        return -1;
    };
    for (const double share : { 0.1, 0.5, 0.88 }) { const int gone = twoClicks (share); check ("a double click on a cross, " + String (roundToInt (share * twice)) + " ms apart, removes one line and not the next one as well", gone == 1, String (gone) + " removed"); }
    { view.setViewPosition (0, 0); const auto was = bound (Source::midiCc, -1).size(); remove (0); remove (0); check ("  two clicks with a pause remove two", bound (Source::midiCc, -1).size() == was - 2); }
    for (int i = 0; i < 40 && ! bound (Source::midiCc, -1).empty(); ++i) { view.setViewPosition (0, 0); if (i < 3) remove (0); else { p->edit ([&] (mr::Engine& e) { const auto x = e.state().bindings.back(); e.removeBindings (x.source, x.sourceIndex); }); look(); } } check ("one by one until none is left", bound (Source::midiCc, -1).empty() && crosses().empty()); editor.setSize (1280, 800);

    // What it waits for can disappear, and nobody may wait unseen.
    {
        const auto saved = state(); const auto back = [&] { p->learnMidi (0, 0); p->edit ([&] (mr::Engine& e) { e.load (saved); }); editor.refresh(); wait (80); };
        assign (second, 0); p->edit ([&] (mr::Engine& e) { e.removeBlock (second); }); wait (150); check ("the effect is removed while it waits: it stops waiting and says so", ! p->learning() && said ("MIDI assign cancelled")); pedal (3, 44, 90); check ("  and a pedal assigns nothing", bound (Source::midiCc, 44).empty()); back();
        assign (second, 0); editor.message ("-"); p->edit ([&] (mr::Engine& e) { e.removeBlock (second); }); p->learnMidi (0, 0); look(); wait (120); check ("  it says so too when the processor has given up first", said ("MIDI assign cancelled")); back();
        assign (second, 0); p->edit ([&] (mr::Engine& e) { e.replaceBlock (second, "drive.cedar"); }); wait (150); check ("another effect took its place: the same", ! p->learning()); back();
        assign (second, 0); openTab (0); wait (300); check ("leaving the page ends the waiting too, with a word", ! p->learning() && said ("MIDI assign cancelled")); pedal (3, 45, 90); check ("  no pedal is assigned behind the player's back", bound (Source::midiCc, 45).empty()); openTab (3); back();
        p->learnMidi (second, 0); wait (80); p->edit ([&] (mr::Engine& e) { e.removeBlock (second); }); wait (80); pedal (3, 46, 90); wait (80); check ("started on the page of an effect that is gone: no dead line stays", bound (Source::midiCc, 46).empty() && ! p->learning(), String (bound (Source::midiCc, 46).size()) + " left"); back();
        p->learnMidi (second, 0); openTab (0); check ("started elsewhere, it goes on when this page is left", p->learning()); openTab (3); back();
    }

    // Two lists: the pedals of the player, which work in every preset, and what only this preset has.
    {
        const auto shown = [&] (const String& words) { look(); return joined (read (midi)).contains (words.removeCharacters (" ")); }; const auto called = ui::text (state().name); const auto offer = [&]() -> TextButton* { for (auto* c : editor.getChildren()) if (auto* t = dynamic_cast<Toast*> (c); t != nullptr && t->isVisible()) for (auto* b : t->getChildren()) if (auto* k = dynamic_cast<TextButton*> (b); k != nullptr && k->isVisible()) return k; return nullptr; };
        const auto before = revision(); sheet (true); hand.click (learn); check ("the next preset stands first among what can be chosen", choose ({ "Next preset" }) && p->learning()); pedal (3, 60, 127); pedal (3, 60, 0); look(); check ("  a pedal is taught: said, and in the first list", said ("CC 60 now plays the next preset") && shown ("In every preset") && ! shown ("Only in") && p->pedals().size() == 1, lineIn ("CC 60")); check ("  this preset has not changed", revision() == before && ui::text (state().name) == called);
        assign (amp, 0); pedal (3, 61, 64); look(); check ("a knob of an effect: in the second list, under the name of the preset", shown ("In every preset") && shown ("Only in " + called) && ! shown ("works only") && p->pedals().size() == 1 && bound (Source::midiCc, 61).size() == 1);
        p->edit ([] (mr::Engine& e) { mr::Binding b; b.source = Source::midiCc; b.sourceIndex = 62; b.target = mr::Binding::Target::tempoTap; e.setBinding (b); }); auto* adopt = find<TextButton> (rows, "adopt"); check ("a preset from before with a pedal of its own: that is said", shown ("1 pedal works only in this preset") && adopt->isVisible() && adopt->getButtonText() == "Use it in every preset" && crosses().size() == 3); pictures ("pedals");
        hand.click (*adopt); look(); check ("  one press, and it works in every preset", p->pedals().size() == 2 && bound (Source::midiCc, 62).empty() && ! adopt->isVisible() && said ("This pedal works in every preset now") && crosses().size() == 3);
        const auto steps = revision(); remove (1); wait (250); check ("taken away: said, with a way back, and no change of the preset", p->pedals().size() == 1 && said ("CC 62 no longer controls Tap tempo") && offer() != nullptr && offer()->getButtonText() == "Undo" && revision() == steps, lineIn ("CC 62")); if (offer() != nullptr) offer()->onClick(); look(); check ("  and back", p->pedals().size() == 2 && crosses().size() == 3);
        remove (2); wait (250); check ("  the knob as well", bound (Source::midiCc, 61).empty() && said ("CC 61 no longer controls"), lineIn ("CC 61") + ", " + String ((int) bound (Source::midiCc, 61).size())); if (offer() != nullptr) offer()->onClick(); look(); check ("  and back", has (bound (Source::midiCc, 61), amp, 0));
        for (const auto& b : p->pedals()) p->dropPedal (b); p->edit ([] (mr::Engine& e) { e.removeBindings (Source::midiCc, 61); }); look(); check ("  none is left", crosses().empty()); editor.message ("-");
    }

    sheet (true); hand.click (hand.spot (midi, 0.05f, 0.9f)); wait (40); check ("a click beside the sheet closes it", ! midi.isVisible()); sheet (false);

    // ==== tap tempo =======================================================================
    part ("Tap tempo");
    // Five taps. The page takes the time of each somewhere between the two clocks around it, which leaves the tempo a narrow
    // range. A tap that came far too late begins a new count, as it should: then the computer was too busy, and all start again.
    Range<double> tapped; bool sound = false; std::function<void()> watching;
    const auto blockOfSound = [&] { if (sound) play (0.0, 1); };
    const auto tapping = [&] (int gap, int number = 5)
    {
        for (int attempt = 0; attempt < 20; ++attempt)
        {
            waitFor ([&] { blockOfSound(); return false; }, 2700); std::vector<double> before_, after_; bool even = true; const double from = millis();
            for (int i = 0; i < number; ++i)
            {
                waitFor ([&] { blockOfSound(); if (watching) watching(); return millis() > from + i * gap - 12.0; }, 5000); while (millis() < from + i * gap) {}
                before_.push_back (millis()); hand.press (hand.spot (tap, 0.5f, 0.4f)); after_.push_back (millis()); hand.release(); if (i > 0) even = even && std::abs (before_[(size_t) i] - before_[(size_t) i - 1] - gap) < gap * 0.1 && after_[(size_t) i] - before_[(size_t) i] < gap * 0.1;
            }
            tapped = { 60000.0 * (number - 1) / (after_.back() - before_.front()) - 0.001, 60000.0 * (number - 1) / (before_.back() - after_.front()) + 0.001 }; if (even) break;
        }
        return state().bpm;
    };
    const auto asTapped = [&] { return String (state().bpm, 2) + " BPM, tapped " + String (tapped.getStart(), 2) + " to " + String (tapped.getEnd(), 2); };
    double bpm = tapping (500); check ("five taps, half a second apart", tapped.contains (bpm) && std::abs (bpm - 120.0) < 13.0, asTapped());
    bpm = tapping (400); check ("a new tempo after a pause", tapped.contains (bpm) && std::abs (bpm - 150.0) < 17.0, asTapped());
    wait (2700); hand.click (tap); check ("a single tap leaves the tempo alone", state().bpm == bpm);
    p->edit ([] (mr::Engine& e) { e.setTempo (120.0); });

    // ==== pictures of the page in use =====================================================
    if (argc > 1)
    {
        for (int i = 0; i < 3; ++i) { hand.click (label (i + 1)); choose (nameOf (blocks[(size_t) (i * 2 + 1)].id, 0)); parameter (i + 1)->setValueNotifyingHost (0.25f + 0.3f * (float) i); }
        hand.click (label (2)); choose (nameOf (amp, 1)); hand.click (label (2)); choose (nameOf (amp, 2));
        assign (drive, 0); pedal (1, 11, 90); assign (amp, 1); pedal (1, 11, 90); assign (blocks[4].id, 0); pedal (10, 114, 90); assign (blocks[5].id, 0); wait (100); picture ("waiting-list", 968, 544); pedal (1, 7, 90); sheet (false);
        if (auto* e = pencil (5)) { type (*e, "Solo with long delay"); e->keyPressed (KeyPress (KeyPress::returnKey)); }
        clickScene (2); hand.move ({ 5.0f, 5.0f }); hand.click (power); hear (110.05); wait (900); play (110.05, 60); wait (100); pictures ("in-use");
        hear (152.9); wait (800); play (152.9, 60); wait (100); pictures ("too-high"); hear (81.0); wait (500); play (81.0, 60); wait (100); picture ("too-low-small", 968, 544); hear (185.6); wait (500); play (185.6, 60); wait (100); picture ("sharp-small", 968, 544);
        hand.click (power); wait (900); pencil (3); wait (300); picture ("rename-small", 968, 544); picture ("rename-large", 1392, 756); if (auto* e = find<TextEditor> (scene (3))) e->keyPressed (KeyPress (KeyPress::escapeKey)); wait (60);
        hand.press (hand.spot (scene (3), 0.45f, 0.85f)); wait (520); { picture ("holding-small", 968, 544); } hand.move ({ 5.0f, 5.0f }); hand.release(); wait (60);
        hand.move (hand.spot (macro (2), 0.5f, 0.35f)); wait (500); picture ("over-macro-small", 968, 544); hand.move (label (4)); wait (300); picture ("over-name-small", 968, 544); hand.move (hand.corner (scene (6), 20.0f, 20.0f)); wait (300); picture ("over-pencil-small", 968, 544);
        hand.click (label (1)); if (waitFor ([&] { return ! openMenus().empty(); }, 500)) { if (auto i = item (effect (amp), true)) i->getActions().invoke (AccessibilityActionType::press); const auto f = file ("menu"); f.deleteFile(); if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds()), *o); } PopupMenu::dismissAllActiveMenus(); wait (40);
    }
    hand.move ({ 5.0f, 5.0f });

    // ==== the tempo of a DAW, the light of the Tap key ====================================
    part ("Tempo and light");
    p->loadStarter (2); editor.refresh(); editor.setSize (1040, 660); wait (400);
    const auto light = [&] { Image im (Image::RGB, tap.getWidth(), tap.getHeight(), true); { Graphics g (im); tap.paintEntireComponent (g, true); } const Image::BitmapData d (im, Image::BitmapData::readOnly); double sum = 0.0; for (int y = 2; y < d.height; y += 3) for (int x = 2; x < d.width; x += 3) sum += d.getPixelColour (x, y).getRed(); return sum / (double) (d.width * d.height / 9); };
    { std::set<int> levels; for (int i = 0; i < 24; ++i) { wait (45); levels.insert (roundToInt (light() * 4.0)); } check ("nothing plays: the Tap key rests", levels.size() == 1, String (levels.size()) + " different pictures in a second"); }
    {
        using Status = mr::DrumStatus; const auto drums = [&] { return p->edit ([] (mr::Engine& e) -> Status { return e.drums().status(); }); };
        // Six seconds of sound, a thirtieth at a time as the window redraws, without the real clock: a busy computer changes nothing.
        p->edit ([] (mr::Engine& e) { e.setTempo (120.0); e.drums().start(); }); int beats = 0, lights = 0, late = 0, last = -1, done = 0; const double rest = light(); double was = rest;
        for (int frame = 1; frame <= 180; ++frame)
        {
            for (; done * 256 < frame * 1600; ++done) play (0.0, 1); page->tick(); const auto s = drums(); const bool beat = s.running && s.bar * 16 + s.beat != last; if (beat) { last = s.bar * 16 + s.beat; ++beats; }
            const double v = light(); const bool lit = v > was + 1.0; lights += lit; late += lit != beat; was = v;
        }
        p->edit ([] (mr::Engine& e) { e.drums().stop(); });
        check ("the drums play: it lights up with every beat and at no other time", beats >= 11 && lights == beats && late == 0, String (lights) + " lights, " + String (beats) + " beats");
        play (0.0, 8); for (int i = 0; i < 40; ++i) page->tick(); was = light(); p->edit ([] (mr::Engine& e) { e.drums().start(); }); play (0.0, 2); page->tick(); check ("  started again: with the first beat too", light() > was + 1.0); p->edit ([] (mr::Engine& e) { e.drums().stop(); });
        play (0.0, 4); const auto dark = [&] { return std::abs (light() - rest) < 0.05; }; bool stays = waitFor (dark, 4000); for (int i = 0; i < 12; ++i) { wait (45); stays = stays && dark(); } check ("  and rests when they stop", stays, String (light() - rest, 2));
    }
    {
        // Sound runs block by block and the page looks on, without the real clock.
        // The number is made of dots and no letters: the same drawing next to it tells whether it is that one.
        const auto digits = [&] (const String& n) { const int w = 104, h = tap.getHeight(); Image is (Image::RGB, tap.getWidth(), h, true), wanted (Image::RGB, w, h, true); { Graphics g (is); tap.paintEntireComponent (g, true); } { Graphics g (wanted); ::light::dots (g, n, Rectangle<int> (w, h).toFloat().withSizeKeepingCentre ((float) w, 36.0f), theme::ink, Justification::centredRight); } int lit = 0, other = 0; for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const float a = is.getPixelAt (x, y).getBrightness(), b = wanted.getPixelAt (x, y).getBrightness(); lit += b > 0.5f; other += std::abs (a - b) > 0.2f; } return lit > 40 && other == 0; };
        const auto card = [&] { String s = joined (read (tap)); for (const auto* n : { "73.5", "90", "100", "120" }) if (digits (n)) s << " " << n; return s; }; const auto shows = [&] (const String& t) { return t.containsOnly ("0123456789.") ? digits (t.endsWith (".0") ? t.dropLastCharacters (2) : t) : card().contains (t); }; const auto run = [&] (int times) { for (int i = 0; i < times; ++i) { play (0.0, 2); look (1); } };
        const auto tempo = [&] (double t) { p->edit ([&] (mr::Engine& e) { e.setTempo (t); }); look(); }; const auto canUndo = [&] { return p->edit ([] (mr::Engine& e) { return e.canUndo(); }); }; const bool told = tells (*p);
        Head daw; p->setPlayHead (&daw); run (10); check ("in a DAW at 90 BPM the card shows 90", shows ("90.0") && shows ("DAW") && ! shows ("120.0"), card()); pictures ("daw"); check ("  the tooltip says how to change that", tip (tap).contains ("Follow DAW tempo"));
        const auto was = revision(); hand.click (tap); look(); hand.click (tap); look(); wait (300); check ("  a tap changes nothing and says why, also in the smallest window", state().bpm == 120.0 && revision() == was && said ("Your DAW sets the tempo") && lineIn ("Your DAW sets").endsWith ("Settings"), lineIn ("Your DAW sets"));
        tempo (100.0); run (10); check ("  another tempo in the rig does not matter", shows ("90.0") && shows ("DAW"), card()); tempo (120.0); run (4);
        daw.bpm = 120.0; run (10); check ("  it stays the DAW's tempo when both are the same", shows ("120.0") && shows ("DAW"), card()); daw.bpm = 73.5; run (4); check ("  and follows a change", shows ("73.5"), card());
        p->edit ([] (mr::Engine& e) { e.drums().setFeel (mr::DrumMachine::Feel::twice); }); look (20); const auto still = card(); run (4); check ("  drums in double time do not change it, with and without sound", still.contains ("73.5") && shows ("73.5"), still + ", " + card()); p->edit ([] (mr::Engine& e) { e.drums().setFeel (mr::DrumMachine::Feel::normal); });
        p->setFollowHost (false); run (4); check ("  with Follow DAW tempo off it is our own again", shows ("120.0") && ! shows ("DAW"), card());
        sound = true; tapping (400); run (4); check ("  and tapping works", tapped.contains (state().bpm) && shows (String (state().bpm, 1)) && ! shows ("DAW"), asTapped()); sound = false; p->setFollowHost (true);

        // Both at the same tempo, and nothing has happened yet that would tell them apart.
        p->setPlayHead (nullptr); p->loadStarter (2); look(); run (4); daw.bpm = 120.0; p->setPlayHead (&daw); run (10);
        check (told ? "DAW and rig both at 120: the card says whose tempo it is" : "DAW and rig both at 120: the number is right, and nothing false is claimed", shows ("120.0") && (shows ("DAW") || ! told), card());
        const bool step = canUndo(); StringArray others; watching = [&] { look (1); if (! shows ("120.0")) others.addIfNotAlreadyThere (card()); }; sound = true; tapping (400, 6); watching = nullptr; sound = false; run (4);
        check ("  tapping there shows no tempo that nobody hears", others.isEmpty(), others.joinIntoString (", ")); check ("  the rig keeps its own", near ((float) state().bpm, 120.0f, 0.001f), String (state().bpm, 3)); check ("  the card and a message say why", shows ("DAW") && said ("Your DAW sets the tempo"), card()); check ("  and there is no step more to undo", canUndo() == step);

        // A host that gives no tempo. The rig came with 100 BPM, and no sound has run since.
        p->setPlayHead (nullptr); tempo (120.0); run (4); tempo (100.0); daw.bpm = 0.0; p->setPlayHead (&daw); look (60); check ("a host without a tempo, before the first sound: the rig's own", shows ("100.0") && ! shows ("DAW"), card());
        run (30); check ("  and after it", shows ("100.0") && ! shows ("DAW"), card()); sound = true; tapping (400); run (10); check ("  a tap is taken", tapped.contains (state().bpm) && shows (String (state().bpm, 1)) && ! shows ("DAW"), asTapped() + ", " + card()); sound = false;
        daw.bpm = 90.0; run (10); check ("  should it give one later, it is followed", shows ("90.0") && shows ("DAW"), card()); p->setPlayHead (nullptr); tempo (120.0); run (4);
    }

    // ==== every size of the window ========================================================
    part ("Texts at every size");
    {
        int sizes = 0; StringArray cut, lost, over; std::function<void (const String&)> also; const auto inspect = [&] (const StringArray& must, const String& where)
        {
            if (also) also (where);
            const auto all = read (*page); ++sizes; for (const auto& d : all) if (d.cut()) cut.add (d.text + where);
            for (const auto& m : must) if (std::none_of (all.begin(), all.end(), [&] (const Drawn& d) { return d.text == m; })) lost.add (m + where);
            for (size_t i = 0; i < all.size(); ++i) for (size_t k = i + 1; k < all.size(); ++k) if (all[i].text != all[k].text) if (const auto x = all[i].box.getIntersection (all[k].box); x.getWidth() > 1.5f && x.getHeight() > 1.5f) over.add (all[i].text + " on " + all[k].text + where);
        };
        const auto every = [&] (const String& title, const StringArray& must)
        {
            sizes = 0; cut.clear(); lost.clear(); over.clear();
            for (int w = 1040; w <= 2000; w += 120) for (int h = 660; h <= 1100; h += 40) { editor.setSize (w, h); inspect (must, " (" + String (w) + "x" + String (h) + ")"); }
            for (const auto& [w, h] : { std::pair (1040, 1700), std::pair (2600, 660), std::pair (2600, 1700) }) { editor.setSize (w, h); inspect (must, " (" + String (w) + "x" + String (h) + ")"); }
            editor.setSize (1040, 660); editor.setSize (1280, 800); // lays the page out again
            const auto report = [] (const StringArray& s) { return s.isEmpty() ? String() : String (s.size()) + " times: " + s.joinIntoString (", ", 0, 4); };
            check (title + ": no text is cut at " + String (sizes) + " sizes", cut.isEmpty() && sizes > 100, report (cut)); check ("  every text is there", lost.isEmpty(), report (lost)); check ("  and none lies on another", over.isEmpty(), report (over));
        };
        StringArray fresh { "BPM", "Tap", "New scene", "Saves what you hear now", "Tuner", "Pedals", "Set list", "Assign" }; for (int i = 1; i <= 6; ++i) fresh.add ("Macro " + String (i));
        wait (300); every ("a fresh rig", fresh); hand.click (power); wait (300); every ("the tuner listens", { "Play one string", "Listening", "Mute" });
        hear (113.2); wait (700); play (113.2, 60); wait (150); const auto r2 = reading(); every ("the tuner hears a string", { "A", "Tune down", "+" + String (roundToInt (r2.cents)) + " cents" }); hand.click (power); wait (700);

        // Every rig to start with, a macro on each of the first six effects and a MIDI line for all of them.
        for (const int starter : { 1, 2, 5 })
        {
            p->loadStarter (starter); const auto rig = state().blocks; p->edit ([&] (mr::Engine& e) { for (int i = 0; i < (int) rig.size(); ++i) { mr::Binding n; n.block = rig[(size_t) i].id; n.source = Source::midiCc; n.sourceIndex = 100 + i; e.setBinding (n); if (i < 6) { n.source = Source::macro; n.sourceIndex = i; e.setBinding (n); } } });
            const auto aim = [&] (int i) { auto& m = macro (i); m.mouseMove (hand.event (m, label (i), false)); const auto t = tip (m); m.mouseExit (hand.event (m, {}, false)); return t; }; // what the pointer reads there
            StringArray half; also = [&] (const String& where) { for (int i = 0; i < jmin (6, (int) rig.size()); ++i) { const auto k = ui::text (spec (rig[(size_t) i].id, 0).name).removeCharacters (" "), full = aim (i + 1).removeCharacters (" \n"), t = joined (read (macro (i + 1))).fromFirstOccurrenceOf (k, true, false); if (! t.startsWith (k) || t.length() < k.length() + 3 || ! full.contains (t.substring (k.length()) + "Clicktochange")) half.add (t + where); } };
            look (4); every (RigProcessor::starterNames()[starter] + ", all assigned", {}); also = nullptr;
            check ("  every macro has the whole name of its effect", half.isEmpty() && rig.size() >= 4, half.joinIntoString (", ", 0, 4)); if (starter == 2) pictures ("assigned");
        }
        p->loadStarter (2); look();

        // Scenes with names as long as they may be.
        const StringArray names { "Intro clean with delay", "Pre-chorus crunch", "Bridge ambient swells", "Last chorus, half time", "Solo with long delay", "Acoustic fingerpicking", "Ending: feedback and hum", "Supercalifragilisticexpi" };
        p->edit ([&] (mr::Engine& e) { for (int i = 0; i < 8; ++i) { if (i != 6) e.storeScene (i); e.nameScene (i, names[i].toStdString()); } e.recallScene (1); }); editor.refresh(); wait (700); StringArray bad;
        const auto whole = [&] (const String& where) { const auto all = read (*page); for (int i = 0; i < 8; ++i) if (const auto t = joined (all, scene (i + 1).getBounds().withTrimmedTop (50)); ! t.contains (names[i].removeCharacters (" ")) || t.containsChar (0x2026)) bad.add (t + where); };
        for (const auto& [w, h] : { std::pair (1040, 660), std::pair (1280, 800), std::pair (1040, 860), std::pair (1600, 900), std::pair (1960, 1100) }) { editor.setSize (w, h); whole (" (" + String (w) + "x" + String (h) + ")"); }
        editor.setSize (1040, 660); editor.setSize (1280, 800); check ("scene names of up to 24 letters are shown whole", bad.isEmpty(), bad.joinIntoString (", ")); pictures ("names");
        check ("  the tooltip has the name as well", tip (scene (3)).contains (names[2])); editor.setSize (1040, 860); if (argc > 1) { const auto f = file ("tall-1040x860"); f.deleteFile(); if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds()), *o); }
        editor.setSize (1280, 800); { undo(); p->loadStarter (2); editor.refresh(); editor.keyPressed (KeyPress ('3', ModifierKeys(), '3')); wait (40); std::printf ("      the key 3 on an empty scene, handled by PluginEditor.cpp: %s\n", stored (3) ? "saves at once, while this page asks to hold" : "saves nothing, like this page"); }
    }

    // ==== the same names as in the rig ====================================================
    part ("Names of the effects");
    {
        auto& grid = *find<GridView> (editor); editor.setSize (2600, 1700); sheet (true); std::vector<const mr::EffectDef*> defs; for (const auto& d : p->registry().all()) if (! d->info.params.empty()) defs.push_back (d.get()); int same = 0, cutThere = 0; StringArray other, shortened, unseen;
        const auto widest = [] (const mr::EffectDef& d) { int best = 0; float w = 0.0f; for (int i = 0; i < (int) d.info.params.size(); ++i) if (const float x = GlyphArrangement::getStringWidth (theme::strong (13.0f), ui::text (d.info.params[(size_t) i].name)); x > w) { w = x; best = i; } return best; }; // the knob with the longest name
        for (size_t from = 0; from < defs.size(); from += mr::kColumns) // one row: then a card has room for the maker
        {
            mr::RigState s; s.rows[0].source = mr::RowSource::guitarStereo; s.rows[0].sink = mr::RowSink::main; std::vector<const mr::EffectDef*> here;
            for (size_t i = from; i < jmin (defs.size(), from + mr::kColumns); ++i) { mr::BlockState k; k.id = (mr::BlockId) (i - from + 1); k.effectId = defs[i]->info.id; k.cell = { 0, (int) (i - from) }; for (const auto& q : defs[i]->info.params) k.values.push_back (q.def); s.blocks.push_back (k); here.push_back (defs[i]); mr::Binding n; n.source = Source::midiCc; n.sourceIndex = (int) k.id; n.block = k.id; n.param = widest (*defs[i]); s.bindings.push_back (n); }
            p->edit ([&] (mr::Engine& e) { e.load (s); }); look (4);
            // A card at rest is a picture, in which nobody can read. One that has just arrived is still drawn letter by letter.
            grid.sendLookAndFeelChange(); const auto cards = joined (read (grid)); const auto lines = crosses(); if (lines.size() != here.size()) { other.add ("lines missing"); continue; }
            for (int i = 0; i < (int) here.size(); ++i)
            {
                rows.mouseMove (hand.event (rows, editor.getLocalPoint (&rows, Point<float> (80.0f, lines[(size_t) i])), false)); const auto t = tip (rows); const auto n = t.fromFirstOccurrenceOf (" controls " + ui::text (here[(size_t) i]->info.params[(size_t) widest (*here[(size_t) i])].name) + ", ", false, false).removeCharacters (" ");
                const auto whole = ::nameOf (here[(size_t) i]->info).model, model = whole.removeCharacters (" "), start = whole.upToFirstOccurrenceOf (" ", false, false).substring (0, 4).trimCharactersAtEnd (",");      // a card cuts between words: DL4 ...
                if (n != fullName (here[(size_t) i]->info).removeCharacters (" ")) other.add (ui::text (here[(size_t) i]->info.id) + ": " + t); else if (cards.contains (model)) ++same; else if (cards.contains (start)) ++cutThere; else other.add (ui::text (here[(size_t) i]->info.id) + ": " + t);
            }
            // The same names on the smallest page, in the list and under the macros, six at a time.
            const auto home = page->getBounds(); page->setSize (968, 544); for (const auto& d : read (rows)) if (d.cut()) shortened.addIfNotAlreadyThere (d.text + " (MIDI)");
            for (int first = 0; first < (int) here.size(); first += 6)
            {
                p->edit ([&] (mr::Engine& e) { for (int i = 0; i < 6; ++i) { e.removeBindings (Source::macro, i); if (first + i < (int) here.size()) { mr::Binding n; n.source = Source::macro; n.sourceIndex = i; n.block = (mr::BlockId) (first + i + 1); n.param = widest (*here[(size_t) (first + i)]); e.setBinding (n); } } }); look (3); page->setSize (968, 544);
                for (int i = 0; i < jmin (6, (int) here.size() - first); ++i)
                {
                    const auto all = read (macro (i + 1)); const auto want = ui::text (here[(size_t) (first + i)]->info.params[(size_t) widest (*here[(size_t) (first + i)])].name).removeCharacters (" ");
                    for (const auto& d : all) if (d.cut()) shortened.addIfNotAlreadyThere (d.text + " (macro)"); if (! joined (all).contains (want)) unseen.add (want + ": " + joined (all));
                }
            }
            page->setBounds (home);
        }
        check ("on the narrowest page no name of an effect or a knob is cut", shortened.isEmpty() && unseen.isEmpty(), String (shortened.size()) + " cut: " + shortened.joinIntoString ("; ", 0, 12) + "  " + unseen.joinIntoString ("; ", 0, 6));
        check ("every effect is called what its card in the rig says", other.isEmpty() && same > 400, String (same) + " the same, " + String (cutThere) + " cut on the card, " + String (other.size()) + " others" + (other.isEmpty() ? String() : ", for example " + other.joinIntoString ("; ", 0, 4)));
        sheet (false); p->loadStarter (2); editor.setSize (1040, 660); look(); hand.click (label (1)); choose (nameOf (blocks[4].id, 0)); look (3); check ("a macro says it too", joined (read (macro (1))).contains (::nameOf (editor.def (state().blocks[4].effectId)->info).model.removeCharacters (" ")), joined (read (macro (1))));
    }

    // ==== nothing to save =================================================================
    part ("A rig without effects");
    p->loadStarter (0); editor.refresh(); wait (150); pictures ("no-effects"); before = revision();
    hand.press (hand.spot (scene (1), 0.45f, 0.85f)); wait (1100); hand.release(); wait (60); check ("holding a key saves nothing, claims nothing and leaves no undo step", revision() == before && ! stored (1) && ! said (" saved"));
    check ("  it says what is missing", said ("Add an effect first"), lineIn ("effect first")); check ("  and no key asks to be held", ! joined (read (*page)).contains ("Holdtosave"));

    // ==== what the page cannot do ==========================================================
    part ("Elsewhere in the window");
    editor.keyPressed (KeyPress ('3', ModifierKeys(), '3')); look(); note ("key 3 in a rig without effects saves nothing and does not say so", revision() == before && ! said (" saved"));
    p->loadStarter (2); look(); openTab (1); p->learnMidi (second, 0); p->edit ([&] (mr::Engine& e) { e.removeBlock (second); }); pedal (3, 47, 90); note ("MIDI assign for an effect that was removed, with another page open, assigns nothing", bound (Source::midiCc, 47).empty()); p->learnMidi (0, 0); openTab (3);

    check ("nothing was opened on the screen", ComponentPeer::getNumPeers() == 0);
    std::printf ("\n%d checks, %d failed\n", total, failed); return failed != 0;
}
