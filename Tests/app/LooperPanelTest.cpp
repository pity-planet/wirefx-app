// Works the looper page the way a player does, with a mouse and a keyboard that are not
// there, and compares every control with the looper itself. The editor sits in a window
// that exists only in memory: nothing appears on the screen, no audio device is opened, and
// Load and Save, which would open a file dialog, are tested from the point where the dialog
// has been answered. It also reads what is drawn: whether every word is whole, has room and
// stands out.  Saves pictures when a folder is given:  LooperPanelTest [folder]
#include "OwnDocuments.h"
#include "../../Source/plugin/PluginEditor.h"
#include <cstdio>
#include <regex>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
void looperFileChosen (Panel&, int track, bool save, const juce::File&);
extern std::function<void (juce::PopupMenu&, const juce::PopupMenu::Options&, std::function<void (int)>)> showLooperMenu;
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }
using namespace juce;
using L = mr::Looper;
using S = L::State;
using W = L::Waiting;

// The line of text belongs to the editor alone. The test has to read it.
Toast& toastOf (RigEditor& e) { for (auto* c : e.getChildren()) if (auto* t = dynamic_cast<Toast*> (c)) return *t; std::abort(); }
String messageOf (RigEditor& e) { return toastOf (e).text(); }

namespace
{
int total = 0, failed = 0;
void check (const String& name, bool ok) { ++total; failed += ! ok; std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", name.toRawUTF8()); std::fflush (stdout); }

// --- a window that is not there ------------------------------------------------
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
};

// --- the player's hands ----------------------------------------------------------
struct Hand
{
    Component& window; int64 clock = 1000000;
    const ModifierKeys up {}, down { ModifierKeys::leftButtonModifier };
    Point<float> at (Component& c, Point<float> p) const { return window.getLocalPoint (&c, p); }
    void event (Point<float> p, ModifierKeys m) { window.getPeer()->handleMouseEvent (MouseInputSource::InputSourceType::mouse, p, m, 0.0f, 0.0f, clock += 20); }
    void move (Component& c, Point<float> p)    { event (at (c, p), up); }
    void press (Component& c, Point<float> p)   { clock += 2000; event (at (c, p), up); event (at (c, p), down); }
    void press (Component& c)                   { press (c, c.getLocalBounds().toFloat().getCentre()); }
    void release (Component& c, Point<float> p) { event (at (c, p), up); }
    void release (Component& c)                 { release (c, c.getLocalBounds().toFloat().getCentre()); }
    void click (Component& c, Point<float> p)   { press (c, p); release (c, p); }
    void click (Component& c)                   { press (c); release (c); }
    void twice (Component& c)                   { click (c); const auto p = at (c, c.getLocalBounds().toFloat().getCentre()); event (p, down); event (p, up); }
    void drag (Component& c, Point<float> by)   { const auto p = c.getLocalBounds().toFloat().getCentre(); press (c, p); for (int i = 1; i <= 8; ++i) event (at (c, p + by * ((float) i / 8.0f)), down); release (c, p + by); }
    void wheel (Component& c, float dy)         { MouseWheelDetails w; w.deltaX = 0.0f; w.deltaY = dy; w.isReversed = false; w.isSmooth = false; w.isInertial = false; window.getPeer()->handleMouseWheel (MouseInputSource::InputSourceType::mouse, at (c, c.getLocalBounds().toFloat().getCentre()), clock += 2000, w); }
    void key (int code)                         { window.getPeer()->handleKeyPress (KeyPress (code)); settle(); }
    // Return reaches a button as a message. Everything has arrived when a message of our own, sent
    // last, has: an empty queue alone does not prove it, the timer thread may just be adding to it.
    void settle()
    {
        const auto there = std::make_shared<bool> (false); if (! MessageManager::callAsync ([there] { *there = true; })) return;
        while (! *there) if (! detail::dispatchNextMessageOnSystemQueue (true)) Thread::sleep (1);
    }
};

// --- the player's eyes ------------------------------------------------------------
// Draws a page without its letters, and notes what was to be written where and in which colour.
struct Word { String text; Rectangle<float> at; Colour ink; float size; };
struct Reader : LowLevelGraphicsSoftwareRenderer
{
    using Base = LowLevelGraphicsSoftwareRenderer;
    Reader (const Image& i, bool shapesToo) : Base (i), shapes (shapesToo) {}
    const bool shapes; std::vector<Word> words; struct Shape { Rectangle<float> at; Colour ink; }; std::vector<Shape> filled;
    struct Pen { Point<int> origin; Colour ink; }; std::vector<Pen> pens { Pen {} };
    void setOrigin (Point<int> o) override                              { pens.back().origin += o; Base::setOrigin (o); }
    void setFill (const FillType& f) override                           { pens.back().ink = f.colour; Base::setFill (f); }
    void saveState() override                                           { pens.push_back (pens.back()); Base::saveState(); }
    void restoreState() override                                        { pens.pop_back(); Base::restoreState(); }
    void fillPath (const Path& p, const AffineTransform& t) override    { filled.push_back ({ p.getBoundsTransformed (t) + pens.back().origin.toFloat(), pens.back().ink }); if (shapes) Base::fillPath (p, t); }
    void drawImage (const Image& i, const AffineTransform& t) override  { if (shapes) Base::drawImage (i, t); }
    void drawGlyphs (Span<const uint16_t> glyphs, Span<const Point<float>> places, const AffineTransform& t) override
    {
        const Font font = getFont(); const auto face = font.getTypefacePtr(); if (face == nullptr || glyphs.empty()) return;
        static std::map<const Typeface*, std::map<int, juce_wchar>> known; auto& letters = known[face.get()];
        if (letters.empty()) { for (juce_wchar c = 32; c < 0x180; ++c) if (const auto n = face->getNominalGlyphForCodepoint (c)) letters.emplace ((int) *n, c); if (const auto n = face->getNominalGlyphForCodepoint (0x2026)) letters.emplace ((int) *n, (juce_wchar) 0x2026); }
        String s; for (const int n : glyphs) s << String::charToString (letters.count (n) > 0 ? letters[n] : (juce_wchar) '?');
        const auto first = places.front().transformedBy (t) + pens.back().origin.toFloat(); const float high = font.getHeight() * 0.53f;     // of a capital
        words.push_back ({ s, { first.x, first.y - high, GlyphArrangement::getStringWidth (font, s.trimEnd()), high }, pens.back().ink, font.getHeight() });
    }
};
float light (Colour c) { const auto f = [] (float v) { return v <= 0.03928f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); }; return 0.2126f * f (c.getFloatRed()) + 0.7152f * f (c.getFloatGreen()) + 0.0722f * f (c.getFloatBlue()); }
// How well a word stands out from what is behind it, 1 to 21. A tenth of the ground may be worse.
float contrast (const Image& im, const Word& w)
{
    std::vector<float> all; const auto r = w.at.getSmallestIntegerContainer().getIntersection (im.getBounds());
    for (int y = r.getY(); y < r.getBottom(); ++y) for (int x = r.getX(); x < r.getRight(); ++x) { const auto back = im.getPixelAt (x, y); const float a = light (back), b = light (back.overlaidWith (w.ink)); all.push_back ((jmax (a, b) + 0.05f) / (jmin (a, b) + 0.05f)); }
    if (all.empty()) return 0.0f; std::sort (all.begin(), all.end()); return all[all.size() / 10];
}
// Everything a track box may say. A word that lost letters is not among them.
bool whole (const String& s)
{
    static const std::regex good ("Track [1-4]|Stop|Undo|Redo|Clear|Sure\\?|More|Level|Pan|Off|Center|(Left|Right) [0-9]+|-?[0-9]+\\.[0-9] dB|[0-9]+:[0-9][0-9]( / [0-9]+:[0-9][0-9])?|[1-8]"
                                  "|Get ready|Recording|Overdubbing|Playing|Stopped|Loading|[^ ].*\\.wav|Press to (record|cancel|loop|play|overdub)|Press a circle and start to play\\. Press it again and the loop starts\\."
                                  "|The loop memory is full|Waiting for the next (bar|beat)|Waiting for you to play|Recording to the end of the loop"
                                  "|(Reverse|Half speed|Play once|Shuffle)(, (half speed|play once|shuffle))*");
    return std::regex_match (s.trimEnd().toStdString(), good);
}

template <typename Fn> void each (Component& in, Fn&& fn) { for (auto* c : in.getChildren()) { fn (*c); each (*c, fn); } }
Button* button (Component& in, const String& name) { Button* r = nullptr; each (in, [&] (Component& c) { if (auto* b = dynamic_cast<Button*> (&c); b != nullptr && b->getName() == name) r = b; }); return r; }
template <typename T> T* titled (Component& in, const String& title) { T* r = nullptr; each (in, [&] (Component& c) { if (auto* t = dynamic_cast<T*> (&c); t != nullptr && c.getTitle() == title) r = t; }); return r; }

constexpr double kRate = 48000.0;
constexpr int kBlock = 256;
int wrap (int x, int length) { return length > 0 ? ((x % length) + length) % length : 0; }
} // namespace

int main (int argc, char** argv)
{
    const OwnDocuments documents;
    RigProcessor::libraryAtStart = false;                 // the sizes below are those of a window without the list
    ScopedJuceInitialiser_GUI gui; std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter()));
    p->setPlayConfigDetails (2, 2, kRate, kBlock); p->prepareToPlay (kRate, kBlock);
    // One empty row that is much quieter at its end: what is recorded before the effects differs from what is recorded after them.
    mr::RigState rig; rig.rows[0].source = mr::RowSource::guitarStereo; rig.rows[0].sink = mr::RowSink::main; rig.rows[0].outputDb = -20.0f; rig.bpm = 120.0;
    p->edit ([&] (mr::Engine& e) { e.load (rig); auto g = e.globals(); g.limiter = false; e.setGlobals (g); });

    Window window; RigEditor editor (*p); window.addAndMakeVisible (editor); editor.setSize (1040, 660); window.setSize (1040, 660); window.setVisible (true); window.addToDesktop (0);
    editor.refresh(); Hand hand { window };
    auto* const playAll = button (editor, "Play all"); if (playAll == nullptr) { std::printf ("the page is not there\n"); return 1; }
    auto& page = *dynamic_cast<Panel*> (playAll->getParentComponent());
    auto* const tabs = titled<theme::Segments> (editor, "Places"); auto* const gear = button (editor, "Settings"); if (tabs == nullptr || gear == nullptr) { std::printf ("the places are not there\n"); return 1; }
    const auto tab = [&] (int place) { constexpr int at[] { 0, 2, 3, 1, 4 }; if (place == RigEditor::settingsPlace) hand.click (*gear); else hand.click (*tabs, { (float) tabs->getWidth() * ((float) at[place] + 0.5f) / 5.0f, (float) tabs->getHeight() * 0.5f }); };
    check ("the page is hidden at first", ! page.isShowing()); tab (1); check ("a click on its tab shows it", page.isShowing() && page.getWidth() > 900);
    { const auto sight = [&] (const char* n) { bool any = false; each (page, [&] (Component& c) { if (auto* b = dynamic_cast<Button*> (&c); b != nullptr && b->getName() == n) any = any || b->isVisible(); }); return any; }; bool lines = false; each (page, [&] (Component& c) { lines = lines || ((c.getTitle() == "Level" || c.getTitle() == "Pan") && c.isShowing()); });
      check ("the first picture is right: four circles, and nothing that an empty track cannot do", ! lines && ! sight ("Stop") && ! sight ("Undo") && ! sight ("Clear") && ! sight ("Play all") && ! sight ("Stop all") && ! sight ("Clear all") && sight ("More") && sight ("Track 4")); }
    check ("the looper has its memory before the first press", p->edit ([] (mr::Engine& e) { return e.looper().hasMemory(); }));

    // --- sound ---------------------------------------------------------------------
    float volume = 0.0f; double phase = 0.0, pitch = 0.013; Random random (7); int sinceTick = 0; float left = 0.0f, right = 0.0f; std::vector<float> heard; bool keepHeard = false;
    AudioBuffer<float> sound (2, kBlock); MidiBuffer midi;
    const auto look = [&] { if (page.isShowing()) page.tick(); };             // the editor does the same
    const auto block = [&]
    {
        for (int i = 0; i < kBlock; ++i) { if (i % 64 == 0) pitch = 0.008 + 0.02 * random.nextDouble(); phase += pitch; const float v = volume * (float) std::sin (phase); sound.setSample (0, i, v); sound.setSample (1, i, v); }
        p->processBlock (sound, midi); left = jmax (left, sound.getMagnitude (0, 0, kBlock)); right = jmax (right, sound.getMagnitude (1, 0, kBlock));
        if (keepHeard) heard.insert (heard.end(), sound.getReadPointer (0), sound.getReadPointer (0) + kBlock);
        if ((sinceTick += kBlock) >= 1600) { sinceTick -= 1600; look(); }
    };
    const auto run = [&] (double seconds) { left = right = 0.0f; for (int i = 0; i < roundToInt (seconds * kRate / kBlock); ++i) block(); look(); };
    const auto until = [&] (auto&& done, double most = 6.0) { for (int i = 0; i < roundToInt (most * kRate / kBlock); ++i) { if (done()) { look(); return true; } block(); } look(); return false; };
    const auto status = [&] (int t) { return p->edit ([&] (mr::Engine& e) { return e.looper().status (t); }); };
    const auto track = [&] (int t) { return p->edit ([&] (mr::Engine& e) { return e.looper().track (t); }); };
    const auto settings = [&] { return p->edit ([] (mr::Engine& e) { return e.looper().settings(); }); };
    const auto loudest = [&] (int t) { std::array<float, 64> w {}; p->edit ([&] (mr::Engine& e) { e.looper().overview (t, w.data(), 64); }); return *std::max_element (w.begin(), w.end()); };
    const auto near = [] (float a, float b, float by) { return std::abs (a - b) <= by; };

    struct Parts { Component* box; Button *ring, *stop, *undo, *clear, *more; Slider *level, *pan; };
    std::array<Parts, L::kTracks> parts {};
    for (int t = 0; t < L::kTracks; ++t)
    {
        auto& q = parts[(size_t) t]; q.ring = button (page, "Track " + String (t + 1)); q.box = q.ring->getParentComponent(); auto& b = *q.box;
        q.stop = button (b, "Stop"); q.undo = button (b, "Undo"); q.clear = button (b, "Clear"); q.more = button (b, "More"); q.level = titled<Slider> (b, "Level"); q.pan = titled<Slider> (b, "Pan");
    }
    // The menu behind More opens nowhere: its place is taken by this, which notes what is offered and answers for the player.
    // Load and Save are never chosen here, because a dialog of the system would follow.
    enum What { nothing, reverse, half, once, shuffle, load, save }; std::map<int, std::pair<bool, bool>> menu; int answer = nothing;
    showLooperMenu = [&] (PopupMenu& m, const PopupMenu::Options&, std::function<void (int)> done) { menu.clear(); for (PopupMenu::MenuItemIterator i (m); i.next();) if (const auto& it = i.getItem(); it.itemID != 0) menu[it.itemID] = { it.isEnabled, it.isTicked }; done (std::exchange (answer, (int) nothing)); };
    const auto offers = [&] (const Parts& q, What w) { menu.clear(); hand.click (*q.more); return menu.count (w) > 0 && menu[w].first; }; const auto ticked = [&] (const Parts& q, What w) { menu.clear(); hand.click (*q.more); return menu.count (w) > 0 && menu[w].second; };
    const auto choose = [&] (const Parts& q, What w) { jassert (w != load && w != save); answer = w; menu.clear(); hand.click (*q.more); };
    auto &stopAll = *button (page, "Stop all"), &clearAll = *button (page, "Clear all"); auto& feedback = *titled<Slider> (page, "Feedback");
    auto &quantise = *titled<Component> (page, "Quantize"), &place = *titled<Component> (page, "Record"), &count = *titled<Component> (page, "Count-in");
    const auto said = [&] { const String s = messageOf (editor); toastOf (editor).hide(); return s; };      // the message, once
    const auto still = [&] (int ticks) { for (int i = 0; i < ticks; ++i) { Thread::sleep (33); page.tick(); } };      // time goes by, but no sound runs
    const auto allEmpty = [&] { for (int t = 0; t < L::kTracks; ++t) if (status (t).state != S::empty) return false; return true; };

    // --- no sound ---------------------------------------------------------------------
    std::printf ("\nno sound\n");
    said(); hand.click (*parts[0].ring); still (15); const auto why = said(); check ("one press without sound is answered: " + why, why.containsIgnoreCase ("audio") || why.containsIgnoreCase ("no sound"));
    hand.click (*parts[1].ring); check ("the next one at once", said() == why); hand.click (*parts[0].ring); still (3); run (0.6); check ("nothing starts by itself when the sound comes", allEmpty());
    { AudioDeviceManager closed; standaloneApp().devices = &closed; said(); hand.click (*parts[0].ring); still (1); const auto app = said(); check ("the app without a device says where to choose one: " + app, app.contains ("Settings")); standaloneApp().devices = nullptr; run (0.3); check ("and records nothing either", allEmpty()); }
    tab (0); for (int i = 0; i < 20; ++i) block(); tab (1); said(); hand.click (*parts[0].ring); run (0.1); check ("a press right after the page has opened is not lost", status (0).state == S::recording && said().isEmpty()); hand.click (*parts[0].ring); run (0.1);
    still (20); hand.click (*parts[0].stop); still (2); check ("the sound stops in the middle: said as well", said() == why); run (0.3); check ("and the loop plays on afterwards", status (0).state == S::playing);
    p->edit ([] (mr::Engine& e) { e.looper().perform (L::Action::clearAll); }); run (0.2);

    // A choice is clicked from left to right; what the looper has then must run through its values in order.
    const auto walk = [&] (Component& c, auto&& value) { StringArray seen; for (float x = 2.0f; x < (float) c.getWidth(); x += 6.0f) { hand.click (c, { x, (float) c.getHeight() * 0.5f }); const String v (value()); if (seen.isEmpty() || seen[seen.size() - 1] != v) seen.add (v); } page.tick(); return seen.joinIntoString (" "); };
    const auto quantiseNow = [&] { return (int) settings().quantise; }; const auto placeNow = [&] { return (int) settings().position; }; const auto countNow = [&] { return settings().countInBeats; };
    const auto pick = [&] (Component& c, auto&& value, int wanted) { for (float x = 2.0f; x < (float) c.getWidth() && value() != wanted; x += 6.0f) hand.click (c, { x, (float) c.getHeight() * 0.5f }); page.tick(); return value() == wanted; };
    const auto wipe = [&] { p->edit ([] (mr::Engine& e) { e.looper().perform (L::Action::clearAll); }); volume = 0.0f; run (0.1); };

    const auto pictures = argc > 1 ? File::getCurrentWorkingDirectory().getChildFile (String (argv[1])) : File();
    using Sizes = std::vector<std::pair<int, int>>;
    const auto picture = [&] (const String& name, const Sizes& sizes = { { 968, 544 }, { 1392, 756 } })
    {
        if (pictures == File()) return;
        pictures.createDirectory();
        for (const auto& [w, h] : sizes)
        {
            const auto before = page.getBounds(); page.setSize (w, h); page.tick(); Image im (Image::RGB, w, h, true); { Graphics g (im); g.fillAll (theme::ground); page.paintEntireComponent (g, false); } page.setBounds (before); block();      // the sound goes on all the time
            const auto f = pictures.getChildFile (name + "-" + String (w) + "x" + String (h) + ".png"); f.deleteFile(); if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (im, *o);
        }
    };

    // Reads the page at one size: what is cut off, too tight, on top of something else or, with colours, hard to read.
    const auto read = [&] (int w, int h, bool colours)
    {
        StringArray bad; float faintest = 21.0f; const auto before = page.getBounds(); page.setSize (w, h); page.tick();
        Image im (Image::RGB, w, h, true); Reader eye (im, colours); { Graphics g (eye); g.fillAll (theme::ground); page.paintEntireComponent (g, false); }
        std::array<std::vector<Word>, L::kTracks> seen;
        for (auto& word : eye.words)
        {
            const auto mid = word.at.getCentre(); const int t = [&] { for (int i = 0; i < L::kTracks; ++i) if (page.getLocalArea (parts[(size_t) i].box, parts[(size_t) i].box->getLocalBounds()).toFloat().contains (mid)) return i; return -1; }();
            if (t < 0 || (word.ink.getBrightness() < 0.01f && word.ink.getFloatAlpha() < 0.5f)) continue;    // the bar at the top; the shadow of a word
            auto& q = parts[(size_t) t]; const auto name = "track " + String (t + 1) + " '" + word.text + "' "; auto* on = page.getComponentAt (mid.roundToInt());
            if (! whole (word.text)) bad.add (name + "is cut");
            if (dynamic_cast<Slider*> (on) != nullptr) bad.add (name + "lies on a line");
            else if (on != nullptr && on != q.box && on != q.ring && on != &page) { const auto r = page.getLocalArea (on, on->getLocalBounds()).toFloat(); const float side = jmin (word.at.getX() - r.getX(), r.getRight() - word.at.getRight()), least = dynamic_cast<Button*> (on) != nullptr ? 4.0f : -0.5f; if (side < least) bad.add (name + "has " + String (side, 1) + " px beside it"); }
            else if (on == q.box)
            {
                const auto r = page.getLocalArea (q.box, q.box->getLocalBounds()).toFloat().expanded (0.5f); if (! r.contains (word.at)) bad.add (name + "leaves the box");
                const auto ring = page.getLocalArea (q.ring, q.ring->getLocalBounds()).toFloat(); const auto closest = Point<float> (jlimit (word.at.getX(), word.at.getRight(), ring.getCentreX()), jlimit (word.at.getY(), word.at.getBottom(), ring.getCentreY())); if (closest.getDistanceFrom (ring.getCentre()) < jmin (ring.getWidth(), ring.getHeight()) * 0.5f + 1.0f) bad.add (name + "touches the ring");
            }
            for (auto& o : seen[(size_t) t]) if (o.at.intersects (word.at)) bad.add (name + "lies on '" + o.text + "'");
            seen[(size_t) t].push_back (word);
            if (colours && (on == nullptr || on->isEnabled())) { const float c = contrast (im, word); faintest = jmin (faintest, c); if (c < (word.size > 26.0f ? 3.0f : 4.5f)) bad.add (name + "stands out only " + String (c, 2) + ":1"); }
        }
        for (int t = 0; t < L::kTracks; ++t) each (*parts[(size_t) t].box, [&] (Component& c)
        {
            auto* b = dynamic_cast<Button*> (&c); if (b == nullptr || b == parts[(size_t) t].ring || ! b->isVisible()) return; const auto r = page.getLocalArea (b, b->getLocalBounds()).toFloat();
            if (std::none_of (seen[(size_t) t].begin(), seen[(size_t) t].end(), [&] (const Word& w) { return r.contains (w.at.getCentre()); })) bad.add ("track " + String (t + 1) + ": '" + b->getName() + "' shows no word");
        });
        page.setBounds (before); return std::pair (bad, faintest);
    };
    // The page from the smallest window to the largest, 1040 x 660 to 2600 x 1700, and 52 lower while the line at the foot is there. quick: fewer of them.
    const int least = page.getWidth(), lowest = page.getHeight();
    const auto lookAround = [&] (const String& scene, bool quick = true)
    {
        int sizes = 0, poor = 0, shown = 0; float faintest = 21.0f; const auto at = [&] (int w, int h, bool colours) { ++sizes; const auto [bad, faint] = read (w, h, colours); faintest = jmin (faintest, faint); poor += ! bad.isEmpty(); if (! bad.isEmpty() && shown < 6) { ++shown; std::printf ("      %d x %d: %s%s\n", w, h, bad[0].toRawUTF8(), bad.size() > 1 ? (" and " + String (bad.size() - 1) + " more").toRawUTF8() : ""); } };
        for (const int more : { -52, 0, 20, 45, 80, 130, 200, 320, 520, 1040 }) for (int w = least; w <= least + 1560; w += quick ? 390 : 60) at (w, lowest + more, false);
        check (scene + ": every word is whole and has room, at " + String (sizes) + " sizes" + (poor > 0 ? ", but not at " + String (poor) : String()), poor == 0); sizes = poor = shown = 0; block();
        for (const auto& [w, h] : { std::pair (least, lowest), std::pair (least, lowest + 300), std::pair (least + 400, lowest), std::pair (least + 400, lowest + 200), std::pair (least + 1200, lowest + 500) }) at (w, h, true);
        check (scene + ": and stands out at least 4.5:1 (the faintest " + String (faintest, 1) + ":1), at " + String (sizes) + " sizes" + (poor > 0 ? ", but not at " + String (poor) : String()), poor == 0); block();
    };

    // --- empty -----------------------------------------------------------------------
    std::printf ("\nempty\n"); for (int i = 0; i < 20; ++i) page.tick(); picture ("empty"); lookAround ("empty", false);
    check ("nothing to play, stop or clear", ! playAll->isVisible() && ! stopAll.isVisible() && ! clearAll.isVisible());
    for (auto& q : parts) check (q.ring->getName() + ": only the four switches and Load can be used", ! q.stop->isVisible() && ! q.undo->isVisible() && ! q.clear->isVisible() && ! offers (q, save) && offers (q, load) && offers (q, reverse) && offers (q, half) && offers (q, once) && offers (q, shuffle) && ! q.level->isShowing() && ! q.pan->isShowing());
    { auto& r = *parts[0].ring; hand.click (r, { 3.0f, 3.0f }); run (0.05); check ("a click beside the ring does nothing", status (0).state == S::empty); }

    // --- the choices at the top --------------------------------------------------------
    std::printf ("\nchoices\n");
    check ("Quantize: Off, Beat, Bar", walk (quantise, quantiseNow) == "0 1 2"); check ("Record: Before effects, After effects", pick (place, placeNow, 0) && walk (place, placeNow) == "0 1"); check ("Count-in: Off, 4, 8 beats", walk (count, countNow) == "0 4 8");
    hand.key (KeyPress::leftKey); check ("the left arrow goes one back", countNow() == 4); hand.key (KeyPress::leftKey); hand.key (KeyPress::leftKey); check ("and stays at the first", countNow() == 0); hand.key (KeyPress::rightKey); check ("the right arrow goes on", countNow() == 4); hand.key (KeyPress::leftKey);
    check ("Quantize off again", pick (quantise, quantiseNow, 0));
    {
        const auto now = [&] { return track (0).decay; }; const float w = (float) feedback.getWidth(), h = (float) feedback.getHeight() * 0.5f;
        hand.click (feedback, { w * 0.5f, h }); const float half = now(); check ("Feedback: a click in the middle is about 50%", near (half, 0.5f, 0.02f) && near ((float) feedback.getValue(), 50.0f, 2.0f));
        bool same = true; for (int t = 1; t < L::kTracks; ++t) same = same && track (t).decay == half; check ("it is the same for all tracks", same); picture ("feedback");
        hand.drag (feedback, { feedback.getPositionOfValue (25.0) - w * 0.5f, 0.0f }); check ("dragging to the left: about 25%", near (now(), 0.75f, 0.03f)); hand.key (KeyPress::rightKey); check ("an arrow key: one more", near (now(), 0.74f, 0.03f));
        hand.wheel (feedback, 0.5f); check ("the wheel changes it", now() < 0.73f); hand.twice (feedback); check ("a double-click brings back 100%", now() == 0.0f && feedback.getValue() == 100.0);
    }
    p->edit ([] (mr::Engine& e) { auto s = e.looper().settings(); s.quantise = L::Quantise::bar; s.countInBeats = 8; s.position = L::Position::beforeGrid; e.looper().setSettings (s); auto k = e.looper().track (0); k.decay = 0.4f; e.looper().setTrack (0, k); });
    page.tick(); hand.click (page, count.getPosition().toFloat().translated (-20.0f, 10.0f)); count.grabKeyboardFocus(); check ("a change from elsewhere is shown, a click on the name changes nothing", near ((float) feedback.getValue(), 60.0f, 0.1f) && countNow() == 8);
    hand.key (KeyPress::leftKey); check ("and the keys go on from there", countNow() == 4); hand.key (KeyPress::leftKey); pick (quantise, quantiseNow, 0); pick (place, placeNow, 1); hand.twice (feedback);

    // --- every track with every control ---------------------------------------------------
    for (int t = 0; t < L::kTracks; ++t)
    {
        auto& q = parts[(size_t) t]; const auto name = q.ring->getName(); std::printf ("\n%s\n", name.toRawUTF8()); run (0.05); const auto is = [&] (S s) { return status (t).state == s; };
        volume = 0.5f; hand.press (*q.ring); run (0.02); check (name + ": recording starts when the button goes down", is (S::recording)); hand.release (*q.ring); run (1.0); check ("and goes on after it is let go", is (S::recording) && status (t).length > 40000);
        check ("while recording: Stop and Clear, not Load, Save or Undo", q.stop->isEnabled() && q.clear->isEnabled() && ! offers (q, load) && ! offers (q, save) && ! q.undo->isEnabled() && q.level->isShowing());
        hand.click (*q.ring); volume = 0.0f; run (0.05); const int length = status (t).length; check ("the second press closes the loop and plays it", is (S::playing) && length > 48000); check ("Load, Save and Stop are ready", offers (q, load) && offers (q, save) && q.stop->isEnabled() && ! q.undo->isEnabled());
        run (1.2); check ("the loop is heard", near (left, 0.05f, 0.006f));

        hand.click (*q.ring); run (0.02); check ("the third press overdubs", is (S::overdubbing)); volume = 0.9f; run (0.6); volume = 0.0f; hand.click (*q.ring); run (0.1); check ("the fourth ends it", is (S::playing)); const float over = loudest (t);
        check ("Undo is ready", over > 0.08f && q.undo->isEnabled() && q.undo->getButtonText() == "Undo"); hand.click (*q.undo); run (0.1); check ("Undo takes the overdub away and becomes Redo", near (loudest (t), 0.05f, 0.006f) && q.undo->isEnabled() && q.undo->getButtonText() == "Redo");
        hand.click (*q.undo); run (0.1); check ("Redo brings it back", loudest (t) == over && q.undo->getButtonText() == "Undo"); hand.click (*q.undo); run (0.1);

        hand.press (*q.stop); run (0.02); check ("Stop works when it goes down", is (S::stopped)); hand.release (*q.stop); run (0.1); run (0.3); check ("silence", left < 1.0e-4f && ! q.stop->isEnabled());
        hand.click (*q.ring); run (0.1); check ("the middle plays again", is (S::playing));

        // The two lines, and what is heard of them.
        const float far = (float) q.level->getWidth(); hand.drag (*q.level, { far * -0.1f, 0.0f }); const float db = track (t).levelDb; run (0.1); run (1.2); check ("Level down: " + String (db, 1) + " dB, heard as such", db < -2.0f && near (Decibels::gainToDecibels (left / 0.05f), db, 0.8f) && near ((float) q.level->getValue(), db, 0.06f));
        hand.drag (*q.level, { -far, 0.0f }); run (0.1); run (0.3); check ("Level all the way down is off", track (t).levelDb == -60.0f && left < 1.0e-4f); hand.drag (*q.level, { far, 0.0f }); check ("to the right: up to 6 dB", track (t).levelDb == 6.0f);
        hand.key (KeyPress::downKey); check ("an arrow key: a tenth less", near (track (t).levelDb, 5.9f, 0.01f)); hand.wheel (*q.level, -0.3f); check ("the wheel turns it down", track (t).levelDb < 5.5f); hand.twice (*q.level); check ("a double-click: 0 dB", track (t).levelDb == 0.0f);
        hand.drag (*q.pan, { far, 0.0f }); run (0.1); run (1.2); check ("Pan right: only the right side is heard", track (t).pan == 1.0f && left < 1.0e-4f && right > 0.04f); hand.drag (*q.pan, { -far, 0.0f }); run (0.1); run (1.2); check ("Pan left: only the left side", track (t).pan == -1.0f && right < 1.0e-4f && left > 0.04f);
        hand.key (KeyPress::upKey); check ("an arrow key turns it back a little", near (track (t).pan, -0.99f, 0.001f)); hand.twice (*q.pan); check ("a double-click: center", track (t).pan == 0.0f);

        // The switches: the setting, and what the loop then does.
        const auto pace = [&] { until ([&] { const auto s = status (t); return s.playhead > length / 4 && s.playhead < length / 2; }); const int a = status (t).playhead; for (int i = 0; i < 10; ++i) block(); return (double) (status (t).playhead - a) / (10.0 * kBlock); };
        choose (q, reverse); run (0.05); check ("Reverse: the loop runs backwards", ticked (q, reverse) && track (t).reverse && status (t).reverse && pace() == -1.0); choose (q, reverse); run (0.05); check ("and forwards again", ! track (t).reverse && pace() == 1.0);
        choose (q, half); run (0.05); check ("Half speed: half as fast", track (t).speed == L::Speed::half && pace() == 0.5); choose (q, half); run (0.05); check ("and normal again", track (t).speed == L::Speed::normal && pace() == 1.0);
        choose (q, shuffle); run (0.05); check ("Shuffle", track (t).shuffle.on && status (t).shuffling); choose (q, shuffle); run (0.05); check ("and straight again", ! status (t).shuffling);
        choose (q, once); run (1.3); check ("Play once: it stops at its end", track (t).oneShot && is (S::stopped)); hand.click (*q.ring); run (0.3); const bool started = is (S::playing); run (1.0); check ("a press plays it once more, then it stops", started && is (S::stopped)); choose (q, once); run (0.05); check ("and loops again", ! track (t).oneShot);

        // Clear asks once. What its tooltip says must be the way to do it: pressing twice is not.
        const auto honest = [] (Button& k) { const auto tip = k.getTooltip(); return tip.startsWith ("Erase") && ! tip.containsIgnoreCase ("twice") && tip.contains ("wait a moment") && tip.contains ("Sure?"); }; check ("the tooltip of Clear says how: " + q.clear->getTooltip(), honest (*q.clear)); if (t == 0) check ("and so does that of Clear all: " + clearAll.getTooltip(), honest (clearAll));
        hand.click (*q.clear); run (0.2); check ("Clear: the first press only asks", is (S::stopped) && status (t).length == length); if (t == 0) picture ("clear");
        run (3.0); hand.click (*q.clear); run (0.1); check ("after some seconds it asks again", is (S::stopped)); tab (2); tab (1); hand.twice (*q.clear); run (0.1); check ("a double-click does not clear", is (S::stopped) && status (t).length == length); for (int i = 0; i < 4; ++i) { run (0.2); hand.click (*q.clear); } run (0.1); check ("nor does impatient clicking", is (S::stopped)); run (0.8); hand.click (*q.clear); run (0.1); check ("the second press after a moment clears", is (S::empty) && ! q.clear->isVisible() && ! q.level->isShowing());
    }

    // --- all tracks ---------------------------------------------------------------------
    std::printf ("\nall tracks\n"); wipe(); volume = 0.4f;
    for (int t = 0; t < 3; ++t) { hand.click (*parts[(size_t) t].ring); run (1.0); hand.click (*parts[(size_t) t].ring); run (0.1); } until ([&] { return status (2).state == S::playing; }); volume = 0.0f; run (0.1);
    const auto states = [&] (S s) { return status (0).state == s && status (1).state == s && status (2).state == s && status (3).state == S::empty; };
    const auto offset = [&] (int t) { return wrap (status (t).position - status (0).position, status (0).length); }; const int second = offset (1), third = offset (2);
    check ("three loops are playing", states (S::playing) && ! playAll->isEnabled() && stopAll.isEnabled() && clearAll.isEnabled()); hand.press (stopAll); run (0.05); check ("Stop all, as soon as it goes down", states (S::stopped)); hand.release (stopAll); check ("Play all is ready", playAll->isEnabled() && ! stopAll.isEnabled());
    hand.click (*playAll); run (0.05); check ("Play all", states (S::playing)); check ("they fit together as before", status (0).position < 4000 && offset (1) == second && offset (2) == third);
    hand.click (clearAll); run (0.1); check ("Clear all: the first press only asks", states (S::playing)); tab (3); tab (1); hand.twice (clearAll); run (0.1); check ("a double-click on it, after a look at another page, does not either", states (S::playing)); run (0.8); hand.click (clearAll); run (0.1); check ("the second press after a moment clears", status (0).state == S::empty && status (1).state == S::empty && status (2).state == S::empty && ! clearAll.isVisible());

    // --- feedback, before and after the effects --------------------------------------------
    std::printf ("\nfeedback and place\n"); wipe(); auto& a = parts[0];
    volume = 0.5f; hand.click (*a.ring); run (1.0); hand.click (*a.ring); volume = 0.0f; run (0.2); hand.click (feedback, { (float) feedback.getWidth() * 0.5f, 8.0f }); const float keep = 1.0f - track (0).decay; const float whole = loudest (0);
    until ([&] { return status (0).position < 2 * kBlock; }); hand.click (*a.ring); run (status (0).length / kRate); hand.click (*a.ring); run (0.2); check ("one pass of overdubbing at " + String (roundToInt (keep * 100.0f)) + "% leaves that much", near (loudest (0) / whole, keep, 0.08f)); hand.twice (feedback);
    wipe(); check ("Before effects", pick (place, placeNow, 0)); run (0.3); volume = 0.5f; hand.click (*a.ring); run (0.6); hand.click (*a.ring); volume = 0.0f; run (0.2); check ("records what comes from the instrument", near (loudest (0), 0.5f, 0.02f));
    wipe(); check ("After effects", pick (place, placeNow, 1)); run (0.3); volume = 0.5f; hand.click (*a.ring); run (0.6); hand.click (*a.ring); volume = 0.0f; run (0.2); check ("records what is heard", near (loudest (0), 0.05f, 0.003f));

    // --- files ---------------------------------------------------------------------------
    std::printf ("\nfiles\n");
    {
        const auto folder = File::getSpecialLocation (File::tempDirectory).getNonexistentChildFile ("looper-panel-test", ""); folder.createDirectory();
        // Until the page has said how it ended: only then is it ready for the next file.
        const auto done = [&] (auto&& ok) { said(); for (int i = 0; i < 2000; ++i) { block(); page.tick(); if (messageOf (editor).isNotEmpty()) { page.tick(); return (bool) ok(); } Thread::sleep (5); } return false; };
        const auto wav = folder.getChildFile (String::fromUTF8 ("riff \xc3\xa9 1.wav")); looperFileChosen (page, 0, true, wav); check ("Save writes the file", done ([&] { return wav.existsAsFile(); }));
        WavAudioFormat format; AudioBuffer<float> file; double rate = 0.0; { std::unique_ptr<AudioFormatReader> r (format.createReaderFor (wav.createInputStream().release(), true)); if (r != nullptr) { rate = r->sampleRate; file.setSize ((int) r->numChannels, (int) r->lengthInSamples); r->read (&file, 0, (int) r->lengthInSamples, 0, true, true); } }
        check ("as long as the loop, at the running rate", file.getNumSamples() == status (0).length && file.getNumChannels() == 2 && rate == kRate); check ("with the recorded sound", file.getNumSamples() > 0 && near (file.getMagnitude (0, file.getNumSamples()), loudest (0), 1.0e-6f));
        looperFileChosen (page, 0, true, folder.getChildFile ("riff2")); check ("a name without .wav gets it", done ([&] { return folder.getChildFile ("riff2.wav").existsAsFile(); }) && ! folder.getChildFile ("riff2").exists());
        looperFileChosen (page, 0, true, folder.getChildFile ("riff2")); check ("and never overwrites another file that way", done ([&] { return folder.findChildFiles (File::findFiles, false, "riff2*.wav").size() == 2; }));

        looperFileChosen (page, 3, false, wav); check ("Load puts it into another track", done ([&] { return status (3).state == S::stopped; }) && status (3).length == status (0).length); page.tick(); check ("which is ready to play", offers (parts[3], save) && parts[3].clear->isEnabled() && ! parts[3].stop->isEnabled() && parts[3].level->isShowing());
        hand.click (*a.stop); run (0.3); hand.click (*parts[3].ring); heard.clear(); keepHeard = true; run (0.5); keepHeard = false; check ("a press plays it", status (3).state == S::playing);
        float worst = 1.0f; for (int shift = 0; shift < 2 * kBlock && file.getNumSamples() >= 12000; ++shift) { float d = 0.0f; for (int i = 2000; i < 12000; ++i) d = jmax (d, std::abs (heard[(size_t) (i + shift)] - file.getSample (0, i))); worst = jmin (worst, d); } check ("and sounds the same", worst < 1.0e-5f);
        const auto text = folder.getChildFile ("not a loop.wav"); text.replaceWithText ("This is a letter, not a sound."); looperFileChosen (page, 3, false, text); check ("a file that is no WAV changes nothing", done ([] { return true; }) && status (3).state == S::playing && status (3).length == status (0).length); auto told = said(); check ("and it is said why: " + told, told.startsWith ("Could not open not a loop.wav."));
        looperFileChosen (page, 2, true, folder.getChildFile ("nothing.wav")); check ("an empty track writes no file", done ([] { return true; }) && ! folder.getChildFile ("nothing.wav").exists()); told = said(); check ("and it is said why: " + told, told.startsWith ("Could not save nothing.wav."));
        looperFileChosen (page, 1, false, wav); looperFileChosen (page, 2, false, wav); told = said(); check ("two at once: the second is refused: " + told, told.startsWith ("Still working on")); check ("and the first one is loaded", done ([&] { return status (1).state == S::stopped; }) && status (2).state == S::empty);
        // The page has its own clock for files: it reaches the test as a message, also while another page is open.
        const auto pump = [&] (auto&& ok, int most) { const auto end = Time::getMillisecondCounter() + (uint32) most; while (Time::getMillisecondCounter() < end) { for (int i = 0; i < 4; ++i) block(); hand.settle(); if (ok()) return true; Thread::sleep (5); } return false; }; const auto spoken = [&] { return messageOf (editor).isNotEmpty(); };
        pump ([&] { return false; }, 100); said(); looperFileChosen (page, 0, true, folder.getChildFile ("no such folder").getChildFile ("take.wav")); tab (2); check ("a save that fails is reported while another page is open", pump (spoken, 2000)); auto says = said(); check ("with the name of the file: " + says, says.startsWith ("Could not save") && says.contains ("take.wav")); tab (1);
        looperFileChosen (page, 0, true, folder.getChildFile ("take2.wav")); tab (2); pump (spoken, 2000); says = said(); check ("one that works as well: " + says, says.contains ("take2.wav") && folder.getChildFile ("take2.wav").existsAsFile()); tab (1);

        wipe(); const auto big = folder.getChildFile ("long.wav");
        { std::unique_ptr<OutputStream> o (big.createOutputStream().release()); auto w = format.createWriterFor (o, AudioFormatWriterOptions{}.withSampleRate (44100.0).withNumChannels (2).withBitsPerSample (16)); AudioBuffer<float> b (2, 44100); for (int i = 0; i < 44100; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.4f * std::sin ((float) i * MathConstants<float>::twoPi * 440.0f / 44100.0f)); for (int i = 0; i < 150; ++i) w->writeFromAudioSampleBuffer (b, 0, 44100); }
        said(); looperFileChosen (page, 0, false, big); run (0.1); check ("while a long file loads the track cannot record, stop, clear, load or save", ! a.ring->isEnabled() && ! a.stop->isEnabled() && ! a.clear->isEnabled() && ! offers (a, load) && ! offers (a, save) && parts[1].ring->isEnabled()); picture ("loading");
        hand.click (*a.ring); volume = 0.5f; run (0.2); check ("a press does nothing", status (0).state == S::empty); hand.click (*parts[1].ring); run (0.5); hand.click (*parts[1].ring); volume = 0.0f; run (0.1); check ("the other tracks work on", status (1).state == S::playing);
        check ("then the file is there", pump (spoken, 20000) && status (0).state == S::stopped && status (0).length == roundToInt (150.0 * kRate)); says = said(); check ("and it is said: " + says, says.contains ("long.wav")); run (0.1); check ("the track can be used again", a.ring->isEnabled() && a.clear->isEnabled() && offers (a, save)); check ("nothing is left in the folder for temporary files", File::getSpecialLocation (File::tempDirectory).findChildFiles (File::findFiles, false, String (brand::file) + " loop*.wav").isEmpty());

        // A pedal can still start a recording on that track. It must survive.
        wipe(); looperFileChosen (page, 0, false, big); run (0.05); volume = 0.5f; p->edit ([] (mr::Engine& e) { e.looper().perform (L::Action::main, 0); }); run (0.3); check ("a pedal records on the track while the file loads", status (0).state == S::recording); pump (spoken, 20000); says = said(); check ("the recording is not replaced by the file: " + says, status (0).state == S::recording && says.contains ("long.wav")); wipe();
        const auto pedal = [&] (L::Action what) { p->edit ([&] (mr::Engine& e) { e.looper().perform (what, 0); }); }; const auto wave = [&] { std::vector<float> w (512); p->edit ([&] (mr::Engine& e) { e.looper().overview (0, w.data(), 512); }); return w; }; const auto refused = [&] { pump (spoken, 20000); says = said(); return says.contains ("long.wav was not loaded"); };
        {
            // The loop has an overdub already, so that Undo is possible before and after.
            volume = 0.4f; hand.click (*a.ring); run (1.0); hand.click (*a.ring); run (0.1); hand.click (*a.ring); run (0.4); hand.click (*a.ring); run (0.2); const auto first = wave(); const bool undo = status (0).canUndo;
            said(); looperFileChosen (page, 0, false, big); run (0.05); volume = 0.6f; pedal (L::Action::main); run (0.4); pedal (L::Action::main); run (0.1); volume = 0.0f; const auto second = wave(); const int length = status (0).length;
            const bool kept = refused() && status (0).state == S::playing && status (0).length == length && wave() == second; check ("a pedal lays a second overdub over a loop while the file loads: it is kept, too: " + says, undo && first != second && kept);
            // Nothing but playing: then the file comes, as was asked for.
            run (0.1); looperFileChosen (page, 0, false, big); run (0.05); choose (a, reverse); choose (a, half); run (0.2); choose (a, half); choose (a, reverse); pump (spoken, 20000); says = said(); check ("a loop that was only played, reversed and slowed meanwhile is replaced: " + says, says.startsWith ("Loaded") && status (0).length == roundToInt (150.0 * kRate)); wipe();
        }
        {
            // With Quantize: Bar every new recording of a bar is as long as the last one.
            pick (quantise, quantiseNow, 2); const auto bar = [&] { pedal (L::Action::main); until ([&] { return status (0).state == S::recording; }); run (1.8); pedal (L::Action::main); until ([&] { return status (0).state == S::playing; }); run (0.1); };
            volume = 0.4f; bar(); const int length = status (0).length; said(); looperFileChosen (page, 0, false, big); run (0.05); pedal (L::Action::clear); run (0.05); volume = 0.6f; bar(); volume = 0.0f; const auto second = wave(); const int again = status (0).length;
            const bool kept = refused() && status (0).state == S::playing && status (0).length == length && wave() == second; check ("a pedal records a new bar, as long as the old one, while the file loads: it is kept: " + says, length > 48000 && again == length && kept); pick (quantise, quantiseNow, 0); wipe();
        }

        // What is said about a file is whole in every window, also with a long name. Of the name the middle may be missing.
        {
            const auto small = folder.getChildFile ("small.wav"); { std::unique_ptr<OutputStream> o (small.createOutputStream().release()); auto w = format.createWriterFor (o, AudioFormatWriterOptions{}.withSampleRate (48000.0).withNumChannels (1).withBitsPerSample (16)); AudioBuffer<float> b (1, 24000); b.clear(); b.setSample (0, 12000, 0.5f); w->writeFromAudioSampleBuffer (b, 0, 24000); }
            const auto header = [] (int kind, int rate, int seconds) { MemoryOutputStream o; const int bytes = kind == 1 ? seconds * rate * 2 : 1000; o << "RIFF"; o.writeInt (36 + bytes); o << "WAVEfmt "; o.writeInt (16); o.writeShort ((short) kind); o.writeShort (1); o.writeInt (rate); o.writeInt (rate * 2); o.writeShort (2); o.writeShort (16); o << "data"; o.writeInt (bytes); o.writeRepeatedByte (0, (size_t) bytes); return o.getMemoryBlock(); };
            const auto drawn = [&] { auto& t = toastOf (editor); Image im (Image::RGB, jmax (1, t.getWidth()), jmax (1, t.getHeight()), true); Reader eye (im, false); { Graphics g (eye); t.paint (g); } String line; for (const auto& w : eye.words) if (w.at.getRight() <= (float) t.getWidth()) line += w.text; return line.trim(); };
            int lines = 0; StringArray poor, longest;
            for (const int width : { 1040, 1160, 1280, 1600 })
            {
                editor.setSize (width, 660); window.setSize (width, 660); page.tick(); block();
                for (const String& n : { String ("Rehearsal 12 December.wav"), String ("SM12 Acoustic Guitar Loop Slow Fingerpicked 80 BPM A minor 04.wav") })
                {
                    const auto f = folder.getChildFile (n); const auto tellsOf = [&] (bool save, const File& file, const String& what, const String& reason) { said(); looperFileChosen (page, 3, save, file); pump (spoken, 20000); const auto shown = drawn(), full = said(); ++lines; if (shown != full || ! full.contains (what) || ! full.contains (reason)) poor.add (String (width) + ": '" + shown + "' of '" + full + "'"); if (width == 1040) longest.add (full); };
                    f.deleteFile(); tellsOf (false, f, "Could not open", "The file cannot be opened."); f.replaceWithText ("hello"); tellsOf (false, f, "Could not open", "This is not a WAV file."); f.replaceWithData (header (1, 8000, 361).getData(), header (1, 8000, 361).getSize()); tellsOf (false, f, {}, "The file is longer than a track can hold (six minutes).");
                    f.replaceWithData (header (2, 8000, 1).getData(), header (2, 8000, 1).getSize()); tellsOf (false, f, {}, "This kind of WAV file is not supported. Save it as 16, 24 or 32 bit WAV."); f.deleteFile(); tellsOf (true, f, "Could not save", "Track 4 has no loop to save.");
                    small.copyFileTo (f); tellsOf (false, f, "Loaded: ", n.getLastCharacters (6)); f.deleteFile(); tellsOf (true, f, "Saved: ", n.getLastCharacters (6)); f.deleteFile(); p->edit ([] (mr::Engine& e) { e.looper().perform (L::Action::clear, 3); }); run (0.05);
                }
            }
            editor.setSize (1040, 660); window.setSize (1040, 660); page.tick(); block(); for (const auto& x : poor) std::printf ("      %s\n", x.toRawUTF8()); check ("what is said about a file is whole in every window: " + String (lines) + " messages, " + String (poor.size()) + " cut", lines == 56 && poor.isEmpty()); for (const auto& x : longest) std::printf ("      %s\n", x.toRawUTF8());
        }

        // Closing in the middle of it. Only this page is timed: the rest of the window has waits of its own.
        {
            auto other = makeLooperPanel (editor); other->setSize (968, 544);
            looperFileChosen (*other, 2, false, big); Thread::sleep (60); const auto from = Time::getMillisecondCounterHiRes(); other.reset(); const auto ms = Time::getMillisecondCounterHiRes() - from; check ("closing the page does not wait for the file: " + String (roundToInt (ms)) + " ms", ms < 600.0);
            pump ([&] { return status (2).state != S::empty; }, 2500); check ("and the file is given up", status (2).state == S::empty);
        }
        looperFileChosen (page, 0, false, big); pump (spoken, 20000); said(); check ("the next long file loads", status (0).length == roundToInt (150.0 * kRate));
        hand.click (*a.ring); run (100.0); check ("and plays at once", status (0).state == S::playing && status (0).playhead > roundToInt (99.0 * kRate)); hand.click (*parts[1].ring); run (0.3); picture ("long loop"); lookAround ("a long loop, playing");
        wipe(); folder.deleteRecursively();
    }

    // --- in time with the drums ---------------------------------------------------------
    std::printf ("\ncount-in, quantize, drums\n"); wipe();
    {
        check ("Quantize: Bar, Count-in: 4 beats", pick (quantise, quantiseNow, 2) && pick (count, countNow, 4)); block(); p->edit ([] (mr::Engine& e) { e.drums().start(); }); run (2.7);
        const auto bar = [&] { return p->edit ([] (mr::Engine& e) { return e.drums().bar(); }); }; const double perQuarter = kRate * 60.0 / 120.0; check ("the drums are running in 4/4", bar().valid && bar().length == 4.0);
        volume = 0.5f; hand.click (*a.ring); run (0.05); check ("a press starts the count-in", status (0).state == S::armed && status (0).waiting == W::countIn && status (0).beatsLeft > 0); picture ("count-in"); lookAround ("count-in");
        hand.click (*a.ring); run (0.05); check ("another press calls it off", status (0).state == S::empty); hand.click (*a.ring); std::set<int> beats; until ([&] { const auto s = status (0); if (s.state == S::armed && s.beatsLeft > 0) beats.insert (s.beatsLeft); return s.state == S::recording; });
        const double inside = bar().inside; check ("it counts 4, 3, 2, 1", beats == std::set<int> { 1, 2, 3, 4 }); check ("and records from the first beat of a bar", status (0).state == S::recording && (inside < 0.03 || inside > 3.97));
        run (3.95); hand.click (*a.ring); run (0.01); check ("a press just before the bar goes on to its end", status (0).state == S::recording && status (0).waiting == W::length); picture ("filling"); lookAround ("filling up"); run (0.2); volume = 0.0f; check ("the loop is exactly two bars long", status (0).state == S::playing && status (0).length == roundToInt (8.0 * perQuarter)); check ("and stays in step with the drums", p->edit ([] (mr::Engine& e) { return e.looper().master(); }).locked && std::abs (std::fmod ((double) status (0).position / perQuarter, 4.0) - bar().inside) < 0.03);
        run (0.6); hand.click (*a.stop); run (0.05); check ("Stop waits for the bar", status (0).state == S::playing && status (0).waiting == W::grid); picture ("waiting"); lookAround ("waiting for the bar"); until ([&] { return status (0).state == S::stopped; }); check ("and stops on it", bar().inside < 0.03 || bar().inside > 3.97);
        run (0.6); hand.click (*a.ring); run (0.05); check ("Play waits for the bar", status (0).state == S::stopped && status (0).waiting == W::grid); until ([&] { return status (0).state == S::playing; }); check ("and starts on it", bar().inside < 0.03 || bar().inside > 3.97); run (0.5);
        hand.click (*a.stop); run (0.02); hand.click (*a.stop); run (0.02); check ("Stop pressed twice does not wait", status (0).state == S::stopped);
        pick (count, countNow, 0); check ("Quantize: Beat", pick (quantise, quantiseNow, 1)); until ([&] { return std::fmod (bar().inside, 1.0) > 0.4 && std::fmod (bar().inside, 1.0) < 0.5; }); hand.click (*a.ring); until ([&] { return status (0).state == S::playing; }); const double off = std::fmod (bar().inside + 0.5, 1.0) - 0.5; check ("starts on the next beat", std::abs (off) < 0.03);
        p->edit ([] (mr::Engine& e) { e.drums().stop(); }); pick (quantise, quantiseNow, 0);
    }

    // --- the sound goes away just before a press ------------------------------------------------
    // The looper works in the audio thread: a press without sound waits there. It must not start anything by itself when the sound returns.
    std::printf ("\nthe sound has just gone\n"); wipe();
    {
        auto& b = parts[1]; volume = 0.4f; hand.click (*a.ring); run (1.0); hand.click (*a.ring); run (0.2); const int length = status (0).length;
        const auto press = [&] (Button& k, int before) { run (0.2); still (before); said(); hand.click (k); still (17); return said() == why; };      // half a second later at the latest it is said
        for (const int before : { 0, 1, 3, 6, 9 }) { const bool told = press (*b.ring, before); run (0.7); check ("Record " + String (before * 33) + " ms after the last block: said why, and nothing starts when the sound returns", told && status (1).state == S::empty && status (0).state == S::playing); }
        { run (0.2); Thread::sleep (700); said(); hand.click (*b.ring); still (4); const bool told = said() == why; run (0.7); check ("also when the computer is so busy that the page hardly moves", told && status (1).state == S::empty); }
        { run (0.2); still (2); said(); hand.click (*b.ring); hand.click (*b.ring); hand.click (*b.ring); still (17); const bool told = said() == why; run (0.7); check ("or when it is pressed three times", told && status (1).state == S::empty); }
        { const bool told = press (*a.ring, 2); run (0.7); check ("a loop that plays is not overdubbed, it plays on", told && status (0).state == S::playing && status (0).length == length); }
        hand.click (*a.stop); run (0.3); { const bool told = press (*a.ring, 2); run (0.7); check ("a loop that stands does not start", told && status (0).state == S::stopped); } { const bool told = press (*playAll, 2); run (0.7); check ("nor with Play all", told && status (0).state == S::stopped); }
        pick (count, countNow, 4); { const bool told = press (*b.ring, 2); run (0.1); check ("no count-in begins", told && status (1).state == S::empty); } pick (count, countNow, 0);
        pick (quantise, quantiseNow, 2); { const bool told = press (*a.ring, 2); run (0.1); check ("nothing waits for the next bar", told && status (0).state == S::stopped && status (0).waiting == W::nothing); } { const bool told = press (*b.ring, 2); run (0.1); check ("on an empty track neither", told && status (1).state == S::empty); } pick (quantise, quantiseNow, 0);
        hand.click (*a.ring); run (0.3); { const bool told = press (stopAll, 2); run (0.3); check ("Stop all is said to wait for the sound, and then it stops", told && status (0).state == S::stopped); }
        // Another page is opened at once: the looper page listens on.
        run (0.2); still (2); said(); hand.click (*b.ring); tab (2); for (const auto end = Time::getMillisecondCounter() + 700; Time::getMillisecondCounter() < end; Thread::sleep (10)) hand.settle(); { const bool told = said() == why; run (0.7); tab (1); check ("also when another page is opened right after the press", told && status (1).state == S::empty); }
        // The other way round: a press that has arrived counts, however short the sound was, and a short gap loses nothing.
        run (0.2); said(); hand.click (*b.ring); block(); still (20); { const bool silent = said().isEmpty(); run (0.5); check ("a press that arrived with the last block counts", silent && status (1).state == S::recording && status (1).length > 20000); } wipe();
        run (0.2); still (3); said(); hand.click (*b.ring); still (4); run (0.3); check ("a gap of a quarter of a second does not lose a press", status (1).state == S::recording && said().isEmpty()); volume = 0.0f; wipe();
    }

    // --- keys alone ------------------------------------------------------------------------
    std::printf ("\nkeyboard\n"); wipe();
    {
        const auto focus = [] { return Component::getCurrentlyFocusedComponent(); }; hand.click (quantise, { 1.0f, 2.0f }); Array<Component*> met; for (int i = 0; i < 80; ++i) { hand.key (KeyPress::tabKey); if (auto* c = focus(); c != nullptr && page.isParentOf (c)) met.addIfNotAlreadyThere (c); }
        int reached = 0, wanted = 0; each (page, [&] (Component& c) { if (c.getWantsKeyboardFocus() && c.isEnabled() && c.isShowing()) { ++wanted; reached += met.contains (&c); } }); check ("Tab reaches all " + String (wanted) + " controls that can be used", wanted > 11 && reached == wanted);
        const auto go = [&] (Component& c) { for (int i = 0; i < 90 && focus() != &c; ++i) hand.key (KeyPress::tabKey); return focus() == &c; };
        volume = 0.5f; check ("to the first ring", go (*a.ring)); picture ("focus"); hand.key (KeyPress::returnKey); run (0.5); check ("Return records", status (0).state == S::recording); hand.key (KeyPress::returnKey); run (0.1); volume = 0.0f; check ("Return loops", status (0).state == S::playing);
        check ("to its level", go (*a.level)); hand.key (KeyPress::downKey); check ("the arrow turns it down", near (track (0).levelDb, -0.1f, 0.001f)); check ("to More", go (*a.more)); answer = reverse; hand.key (KeyPress::returnKey); check ("Return opens it, and Reverse is switched on there", track (0).reverse); answer = reverse; hand.key (KeyPress::returnKey); check ("and off", ! track (0).reverse);
        check ("to Clear", go (*a.clear)); for (int i = 0; i < 8; ++i) hand.key (KeyPress::returnKey); run (0.1); check ("Return asks, also when it is held down", status (0).state == S::playing); run (0.8); hand.key (KeyPress::returnKey); run (0.1); check ("and Return after a moment clears", status (0).state == S::empty);
        check ("the keyboard stays on the page when the key goes out", focus() != nullptr && page.isParentOf (focus()));
    }

    // --- pictures and room -------------------------------------------------------------------
    std::printf ("\nroom\n"); wipe(); p->edit ([] (mr::Engine& e) { for (int t = 0; t < L::kTracks; ++t) e.looper().setTrack (t, {}); }); volume = 0.6f;
    for (int t = 0; t < 2; ++t) { hand.click (*parts[(size_t) t].ring); run (2.0); hand.click (*parts[(size_t) t].ring); run (0.1); } until ([&] { return status (1).state == S::playing; }); hand.click (*parts[1].stop); choose (parts[1], reverse); run (0.3); hand.drag (*parts[0].level, { -30.0f, 0.0f }); hand.drag (*parts[0].pan, { -60.0f, 0.0f });
    hand.click (*parts[2].ring); run (0.9); hand.click (*a.ring); run (0.6); hand.move (*parts[3].more, { 5.0f, 5.0f }); run (0.4); picture ("in use"); picture ("in use", { { 968, 900 }, { 1840, 556 }, { 2552, 1596 } }); lookAround ("in use", false);
    for (const auto& [w, h] : { std::pair (least, lowest), std::pair (least, lowest + 120), std::pair (least + 400, lowest), std::pair (least + 400, lowest + 200), std::pair (least + 1200, lowest + 500) })
    {
        const auto before = page.getBounds(); page.setSize (w, h); page.tick(); bool apart = true, inside = true, fits = true; Array<Component*> all; each (page, [&] (Component& c) { if (c.isShowing() && (dynamic_cast<Button*> (&c) != nullptr || dynamic_cast<Slider*> (&c) != nullptr || c.getTitle().isNotEmpty())) all.add (&c); });
        for (auto* c : all)
        {
            const auto r = page.getLocalArea (c, c->getLocalBounds()); inside = inside && page.getLocalBounds().contains (r); for (auto* o : all) if (o != c) apart = apart && ! page.getLocalArea (o, o->getLocalBounds()).intersects (r);
            if (auto* b = dynamic_cast<Button*> (c); b != nullptr && ! b->getName().startsWith ("Track")) fits = fits && GlyphArrangement::getStringWidth (theme::font (12.5f), b->getName()) + 9.0f <= (float) b->getWidth();
        }
        check (String (w) + " x " + String (h) + ": everything inside, apart, and wide enough for its words", inside && apart && fits); page.setBounds (before);
    }
    tab (0); run (0.1); check ("the loops go on while another page is open", status (0).state == S::overdubbing && status (2).state == S::recording);

    // --- the rare notes ----------------------------------------------------------------------
    std::printf ("\nrare notes\n"); wipe(); tab (1);
    p->edit ([] (mr::Engine& e) { auto s = e.looper().settings(); s.autoStart = true; e.looper().setSettings (s); }); hand.click (*a.ring); run (0.1); check ("waiting for the first note", status (0).waiting == W::signal); picture ("signal"); lookAround ("waiting for a note"); p->edit ([] (mr::Engine& e) { auto s = e.looper().settings(); s.autoStart = false; e.looper().setSettings (s); }); wipe();
    p->edit ([] (mr::Engine& e) { e.looper().prepare (kRate, kBlock, 1.0); }); run (0.1); volume = 0.5f; hand.click (*a.ring); until ([&] { return status (0).memoryFull; }, 30.0); volume = 0.0f; check ("the memory is full", status (0).memoryFull); picture ("memory"); lookAround ("memory full"); wipe(); p->edit ([] (mr::Engine& e) { e.looper().prepare (kRate, kBlock); });

    std::printf ("\n%d checks, %d failed\n", total, failed); return failed != 0;
}
