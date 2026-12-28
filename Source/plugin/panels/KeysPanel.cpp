// The dock at the lower edge of the window: who plays the instruments and what is made of it. It stands below whatever
// place is open and takes its height from it, so that a rig, a page of steps or a track for notes stays in sight.
//
//   Keys       the strip over the whole width; the letters of the computer's keyboard play while the dock is open
//   Arpeggio   what is made of held keys, in the beat of the drums, of the song or of the DAW
//   Steps      sixteen of them, from a key or from a pedal
//   String     a guitar or a bass as keys, with how sure it is and how late it comes
//   MIDI       channel, transpose, touch, pedal, wheel and MPE
//   Layers     which instrument of the rig plays which keys, how loud, where it stands and what it costs
#include "../Light.h"
#include "../PluginEditor.h"
#include "../MidiTargets.h"
#include "../device/KeyStrip.h"

using namespace juce;
using keys::Setup;

namespace
{
String noteName (int n) { return MidiMessage::getMidiNoteName (jlimit (0, 127, n), true, true, 4); }
String signedText (int v) { return (v > 0 ? "+" : "") + String (v); }

// A whole number between minus and plus; it can be pulled as well.
class Stepper : public Component, public SettableTooltipClient
{
public:
    Stepper (int lo, int hi, std::function<String (int)> say) : lo_ (lo), hi_ (hi), say_ (std::move (say)) { setMouseCursor (MouseCursor::PointingHandCursor); }
    std::function<void (int, bool)> changed;                      // the value, and whether it goes on with the last change
    int by = 1, home = 0;
    void set (int v) { v = jlimit (lo_, hi_, v); if (v != value_) { value_ = v; repaint(); } }
    int value() const { return value_; }
    void paint (Graphics& g) override
    {
        const auto a = getLocalBounds().toFloat(); const float on = isEnabled() ? 1.0f : 0.4f; theme::fill (g, a, jmin (18.0f, a.getHeight() * 0.5f), theme::field().withMultipliedAlpha (on)); const float w = a.getHeight() * 0.95f;
        for (const bool up : { false, true }) { const auto c = up ? a.withLeft (a.getRight() - w).getCentre() : a.withWidth (w).getCentre(); const bool can = up ? value_ < hi_ : value_ > lo_; g.setColour ((over_ == (up ? 1 : -1) ? theme::ink : theme::dim).withMultipliedAlpha (can ? on : 0.35f)); g.fillRoundedRectangle (Rectangle<float> (10.0f, 1.8f).withCentre (c), 0.9f); if (up) g.fillRoundedRectangle (Rectangle<float> (1.8f, 10.0f).withCentre (c), 0.9f); }
        theme::write (g, say_ (value_), a.reduced (w - 6.0f, 0.0f), theme::bodyStrong(), theme::ink.withMultipliedAlpha (on), Justification::centred);
    }
    void mouseMove (const MouseEvent& e) override { const int o = side (e.x); if (o != over_) { over_ = o; repaint(); } }
    void mouseExit (const MouseEvent&) override { over_ = 0; repaint(); }
    void mouseDown (const MouseEvent& e) override { from_ = value_; pulled_ = false; if (const int s = side (e.x); s != 0) { go (value_ + s * by, false); pulled_ = true; from_ = value_; } }
    void mouseDrag (const MouseEvent& e) override { const int to = from_ - roundToInt ((float) e.getDistanceFromDragStartY() / 8.0f) * by; if (to != value_) { go (to, pulled_); pulled_ = true; } }
    void mouseDoubleClick (const MouseEvent& e) override { if (side (e.x) == 0) go (home, false); }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override { if (w.deltaY != 0.0f) go (value_ + (w.deltaY > 0 ? by : -by), true); }
private:
    int side (int x) const { const int w = getHeight(); return x < w ? -1 : x > getWidth() - w ? 1 : 0; }
    void go (int v, bool join) { v = jlimit (lo_, hi_, v); if (v == value_) return; value_ = v; repaint(); if (changed) changed (v, join); }
    int lo_, hi_, value_ = 0, over_ = 0, from_ = 0; bool pulled_ = false; std::function<String (int)> say_;
};

// The pattern: where each step lies above or below the key, how hard it is, and which run into the next one.
class StepView : public Component, public TooltipClient
{
public:
    std::function<void (const std::function<void (Setup&)>&, bool join)> change; int now = -1;
    void set (const Setup& s) { if (! (s == s_)) { s_ = s; repaint(); } }
    String getTooltip() override { return lane_ == hardLane ? "How hard: pull up or down" : lane_ == tieLane ? "Click to let a step run into the next one" : "Pull up or down to move a step, click to leave it out"; }
    void paint (Graphics& g) override
    {
        for (int i = 0; i < s_.count; ++i)
        {
            const auto& x = s_.step[(size_t) i]; const auto a = column (i), t = a.withHeight (noteHeight()), h = a.withTop (t.getBottom() + 4.0f).withHeight (hardHeight()); const bool here = i == now, over = i == over_ && lane_ == noteLane; theme::fill (g, t, 8.0f, theme::field (over || here, here)); const float y = placeOf (x.note), lit = x.on ? 1.0f : 0.28f;
            g.setColour (Colours::white.withAlpha (0.16f)); g.fillRect (t.getX(), placeOf (0) - 0.5f, t.getWidth(), 1.0f);      // the key itself
            g.setColour ((here ? theme::ink : theme::dim).withMultipliedAlpha (lit)); g.fillRoundedRectangle (t.getX() + 4.0f, y - 2.0f, t.getWidth() - 8.0f, 4.0f, 2.0f); if (t.getWidth() > 24.0f) theme::write (g, x.on ? signedText (x.note) : String ("rest"), Rectangle<float> (t.getX(), y > t.getCentreY() ? y - 19.0f : y + 3.0f, t.getWidth(), 16.0f), theme::caption(), (x.on ? theme::ink : theme::faint).withMultipliedAlpha (x.on ? 1.0f : 0.8f), Justification::centred);
            theme::fill (g, h, 4.0f, theme::field (i == over_ && lane_ == hardLane)); g.setColour (theme::ink.withMultipliedAlpha (x.on ? 0.9f : 0.25f)); g.fillRoundedRectangle (h.withTop (h.getBottom() - jmax (2.0f, h.getHeight() * x.strength)), 3.0f);
            const auto tie = Rectangle<float> (a.getX() + a.getWidth() * 0.5f, h.getBottom() + 5.0f, a.getWidth() + gap(), 4.0f); g.setColour (x.tie && x.on ? theme::ink : Colours::white.withAlpha (i == over_ && lane_ == tieLane ? 0.34f : 0.12f)); if (x.tie && x.on) g.fillRoundedRectangle (tie, 2.0f); else g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre ({ tie.getX(), tie.getCentreY() }));
        }
    }
    void mouseMove (const MouseEvent& e) override { look (e.position); }
    void mouseExit (const MouseEvent&) override { over_ = -1; repaint(); }
    void mouseDown (const MouseEvent& e) override { look (e.position); drag_ = over_; pulled_ = false; if (drag_ < 0) return; from_ = lane_ == hardLane ? roundToInt (s_.step[(size_t) drag_].strength * 100.0f) : s_.step[(size_t) drag_].note; if (lane_ == tieLane || e.mods.isPopupMenu()) { edit ([] (keys::Step& x) { x.tie = ! x.tie; x.on = true; }, false); drag_ = -1; } }
    void mouseDrag (const MouseEvent& e) override
    {
        if (drag_ < 0) return; const int up = -e.getDistanceFromDragStartY(); if (! pulled_ && std::abs (up) < 4) return;
        if (lane_ == hardLane) { const float v = jlimit (0.05f, 1.0f, 0.01f * (float) (from_ + 2 * up)); edit ([v] (keys::Step& x) { x.strength = v; }, pulled_); } else { const int v = jlimit (-24, 24, from_ + roundToInt ((float) up / 5.0f)); edit ([v] (keys::Step& x) { x.note = v; x.on = true; }, pulled_); } pulled_ = true;
    }
    void mouseUp (const MouseEvent&) override { if (drag_ >= 0 && ! pulled_ && lane_ == noteLane) edit ([] (keys::Step& x) { x.on = ! x.on; }, false); drag_ = -1; }
private:
    enum Lane { noteLane, hardLane, tieLane };
    static float gap() { return 4.0f; } float hardHeight() const { return getHeight() > 118 ? 24.0f : 16.0f; } float noteHeight() const { return (float) getHeight() - hardHeight() - 18.0f; }
    Rectangle<float> column (int i) const { const float w = jmin (72.0f, ((float) getWidth() + gap()) / (float) s_.count - gap()); return { (float) i * (w + gap()), 0.0f, w, (float) getHeight() }; }
    float placeOf (int note) const { return noteHeight() * (0.5f - 0.42f * (float) jlimit (-24, 24, note) / 24.0f); }
    void look (Point<float> p) { int o = -1; for (int i = 0; i < s_.count; ++i) if (column (i).expanded (gap() * 0.5f, 0.0f).contains (p)) o = i; const auto l = p.y < noteHeight() + 2.0f ? noteLane : p.y < noteHeight() + hardHeight() + 5.0f ? hardLane : tieLane; if (o != over_ || l != lane_) { over_ = o; lane_ = l; repaint(); } }
    void edit (const std::function<void (keys::Step&)>& f, bool join) { const auto i = (size_t) (drag_ >= 0 ? drag_ : over_); if (i < s_.step.size() && change) change ([&] (Setup& s) { f (s.step[i]); }, join); }
    Setup s_; int over_ = -1, drag_ = -1, from_ = 0; Lane lane_ = noteLane; bool pulled_ = false;
};

// What the string is doing just now, large enough to be read while playing.
class EarView : public Component
{
public:
    explicit EarView (const keys::StringEar& e) : e_ (e) {}
    void tick() { const int n = e_.note(); if (n >= 0) { note_ = n; fresh_ = 1.0f; } else fresh_ *= 0.94f; repaint(); }
    bool on = false;
    void paint (Graphics& g) override
    {
        auto a = getLocalBounds().toFloat(); const auto left = a.removeFromLeft (jmin (150.0f, a.getWidth() * 0.42f)); const bool plays = on && e_.note() >= 0; theme::write (g, on && note_ >= 0 && fresh_ > 0.05f ? noteName (note_) : String ("-"), left, theme::strong (jmin (64.0f, a.getHeight() * 0.62f)), theme::ink.withAlpha (on ? 0.25f + 0.75f * fresh_ : 0.25f), Justification::centred);
        a.removeFromLeft (12.0f); const float h = a.getHeight() / 3.0f; const auto line = [&] (const String& name, auto&& what) { auto r = a.removeFromTop (h); theme::write (g, name, r.removeFromLeft (72.0f), theme::caption(), theme::faint); what (r.withSizeKeepingCentre (r.getWidth(), 10.0f)); };
        line ("In tune", [&] (Rectangle<float> r) { const int n = 41; for (int i = 0; i < n; ++i) { const float x = r.getX() + r.getWidth() * (float) i / (float) (n - 1); g.setColour (Colours::white.withAlpha (i == n / 2 ? 0.7f : 0.22f)); g.fillRect (x - 0.75f, r.getY(), 1.5f, r.getHeight()); } if (plays) { g.setColour (theme::ink); g.fillRect (r.getX() + r.getWidth() * jlimit (0.0f, 1.0f, 0.5f + e_.cents() / 400.0f) - 2.0f, r.getY() - 3.0f, 4.0f, r.getHeight() + 6.0f); } });
        line ("Certainty", [&] (Rectangle<float> r) { const int n = jmax (8, (int) (r.getWidth() / 6.0f)); const float v = on ? e_.sure() : 0.0f; for (int i = 0; i < n; ++i) { const float t = ((float) i + 0.5f) / (float) n; g.setColour (Colours::white.withAlpha (v > 0.02f && t <= v ? 0.95f : 0.22f)); g.fillRect (r.getX() + r.getWidth() * (float) i / (float) n, r.getY(), 2.0f, r.getHeight()); } });
        line ("Delay", [&] (Rectangle<float> r) { const float d = e_.delay(); if (! on || d <= 0.0f) { theme::write (g, "Play a note", r.expanded (0.0f, 6.0f), theme::caption(), theme::faint); return; } const auto s = String (roundToInt (d)); r = r.expanded (0.0f, 5.0f); const float w = light::dotsWidth (s, r.getHeight()); light::dots (g, s, r.removeFromLeft (w), theme::ink); theme::write (g, "ms from the pick", r.withTrimmedLeft (8.0f), theme::caption(), theme::dim); });
    }
private:
    const keys::StringEar& e_; int note_ = -1; float fresh_ = 0.0f;
};

// The keys of one instrument on a line from the lowest to the highest: pull an end, or the whole of it.
class SpanView : public Component, public SettableTooltipClient
{
public:
    SpanView() { setTooltip ("Pull an end to give it fewer keys, the middle to move them, double-click for all of them"); }
    std::function<void (int low, int high)> changed;
    void set (int lo, int hi) { if (lo != low_ || hi != high_) { low_ = lo; high_ = hi; repaint(); } }
    std::function<bool (int)> down;
    void paint (Graphics& g) override
    {
        const float y = (float) getHeight() * 0.5f; for (int n = 0; n < 128; n += 2) { const bool c = n % 12 == 0; const float x = at ((float) n); const bool in = n >= low_ && n <= high_; g.setColour (Colours::white.withAlpha (in ? 0.62f : 0.18f)); g.fillRect (x - 0.75f, y - (c ? 7.0f : 4.0f), 1.5f, c ? 14.0f : 8.0f); }
        for (int n = low_; n <= high_; ++n) if (down && down (n)) { g.setColour (theme::ink); g.fillRoundedRectangle (at ((float) n) - 2.0f, y - 10.0f, 4.0f, 20.0f, 2.0f); }
        for (const int n : { low_, high_ }) { const float x = at ((float) n); g.setColour (theme::ink); g.fillRoundedRectangle (x - 2.5f, y - 11.0f, 5.0f, 22.0f, 2.5f); }
        const auto name = [&] (int n, bool right) { const float w = 36.0f; auto r = Rectangle<float> (right ? at ((float) n) + 5.0f : at ((float) n) - w - 5.0f, y - 8.0f, w, 16.0f); if (r.getX() < 0.0f || r.getRight() > (float) getWidth()) r = r.withX (right ? at ((float) n) - w - 5.0f : at ((float) n) + 5.0f); g.setColour (theme::ground); g.fillRoundedRectangle (r.reduced (1.0f, 0.0f), 4.0f); theme::write (g, noteName (n), r, theme::caption(), theme::ink, Justification::centred); }; name (low_, false); name (high_, true);
    }
    void mouseDown (const MouseEvent& e) override { const float l = std::abs (e.position.x - at ((float) low_)), h = std::abs (e.position.x - at ((float) high_)); part_ = jmin (l, h) > 16.0f && e.position.x > at ((float) low_) && e.position.x < at ((float) high_) ? 0 : l < h ? -1 : 1; from_ = noteAt (e.position.x); lo_ = low_; hi_ = high_; }
    void mouseDrag (const MouseEvent& e) override { const int n = noteAt (e.position.x); int l = lo_, h = hi_; if (part_ < 0) l = jlimit (0, h, n); else if (part_ > 0) h = jlimit (l, 127, n); else { const int by = jlimit (-l, 127 - h, n - from_); l += by; h += by; } if (l == low_ && h == high_) return; set (l, h); if (changed) changed (l, h); }
    void mouseDoubleClick (const MouseEvent&) override { set (0, 127); if (changed) changed (0, 127); }
private:
    float at (float n) const { return 4.0f + ((float) getWidth() - 8.0f) * n / 127.0f; } int noteAt (float x) const { return jlimit (0, 127, roundToInt ((x - 4.0f) / ((float) getWidth() - 8.0f) * 127.0f)); }
    int low_ = 0, high_ = 127, part_ = 0, from_ = 0, lo_ = 0, hi_ = 127;
};

class LayerRow : public Component, public SettableTooltipClient
{
public:
    LayerRow (RigEditor& o, mr::BlockId id) : id_ (id), o_ (o)
    {
        const auto keysOf = [this] { const auto* b = o_.block (id_); return b != nullptr ? b->keys : mr::KeyZone {}; }; const auto put = [this] (mr::KeyZone z) { o_.rig.edit ([&] (mr::Engine& e) { e.setKeys (id_, z); }); o_.refresh(); };
        span_.changed = [keysOf, put] (int l, int h) { auto z = keysOf(); z.low = l; z.high = h; put (z); }; span_.down = [this] (int n) { return o_.rig.keyDown (n); };
        shift_.by = 1; shift_.changed = [keysOf, put] (int v, bool) { auto z = keysOf(); z.shift = v; put (z); }; shift_.setTooltip ("Semitones up or down"); channel_.changed = [keysOf, put] (int v, bool) { auto z = keysOf(); z.channel = v; put (z); }; channel_.setTooltip ("The MIDI channel it listens to");
        for (auto* s : { &level_, &pan_ }) { s->setSliderStyle (Slider::LinearHorizontal); s->setTextBoxStyle (Slider::NoTextBox, false, 0, 0); s->setWantsKeyboardFocus (false); } level_.setRange (-40.0, 12.0, 0.1); level_.setDoubleClickReturnValue (true, 0.0); level_.setPopupDisplayEnabled (true, true, this); level_.setTextValueSuffix (" dB"); pan_.setRange (-1.0, 1.0, 0.01); pan_.setDoubleClickReturnValue (true, 0.0);
        level_.setTooltip ("Level of this instrument"); pan_.setTooltip ("Where it stands between left and right: the row it is in"); level_.onValueChange = [this] { o_.rig.edit ([&] (mr::Engine& e) { e.setLevel (id_, (float) level_.getValue()); }); }; pan_.onValueChange = [this] { const auto* b = o_.block (id_); if (b == nullptr) return; const int r = b->cell.row; o_.rig.edit ([&] (mr::Engine& e) { auto x = e.state().rows[(size_t) r]; x.pan = (float) pan_.getValue(); e.setRow (r, x); }); };
        for (auto* c : std::initializer_list<Component*> { &span_, &shift_, &channel_, &level_, &pan_ }) addAndMakeVisible (*c);
    }
    String getTooltip() override { const auto p = getMouseXYRelative(); return p.x < kName ? String ("Shows it on the rig") : p.x >= places (getWidth())[5] ? String ("What it takes of the processor. The one that takes most is white") : String(); }
    static constexpr int kName = 168, kShift = 104, kChannel = 104, kLevel = 104, kPan = 92, kCost = 64, kGap = 12;
    static std::array<int, 6> places (int width) { const int wide = jmax (120, width - kName - kShift - kChannel - kLevel - kPan - kCost - 6 * kGap); int x = kName + kGap; std::array<int, 6> p {}; int i = 0; for (const int w : { wide, kShift, kChannel, kLevel, kPan, kCost }) { p[(size_t) i++] = x; x += w + kGap; } return p; }
    void resized() override { const auto p = places (getWidth()); const int h = getHeight() - 6; const auto put = [&] (Component& c, int i, int w) { c.setBounds (p[(size_t) i], 3, w, h); }; put (span_, 0, p[1] - p[0] - kGap); put (shift_, 1, kShift); put (channel_, 2, kChannel); put (level_, 3, kLevel); put (pan_, 4, kPan); }
    void sync() { const auto* b = o_.block (id_); if (b == nullptr) return; const auto* d = o_.def (b->effectId); if (d != nullptr) name_ = fullName (d->info); on_ = b->enabled; span_.set (b->keys.low, b->keys.high); shift_.set (b->keys.shift); channel_.set (b->keys.channel); level_.setValue (b->levelDb, dontSendNotification); pan_.setValue (o_.state.rows[(size_t) b->cell.row].pan, dontSendNotification); repaint(); }
    void cost (float c, bool most) { if (std::abs (c - cost_) > 0.0005f || most != most_) { cost_ = c; most_ = most; repaint(); } span_.repaint(); }
    void paint (Graphics& g) override
    {
        const auto a = getLocalBounds().toFloat(); theme::write (g, name_, a.withWidth ((float) kName), theme::bodyStrong(), on_ ? theme::ink : theme::faint); auto r = a.withLeft ((float) places (getWidth())[5]).withWidth ((float) kCost); const auto s = String (100.0f * cost_, cost_ < 0.0995f ? 1 : 0); const float w = light::dotsWidth (s, 14.0f); light::dots (g, s, r.withSizeKeepingCentre (r.getWidth(), 14.0f).withWidth (w), most_ ? theme::ink : theme::faint); theme::write (g, "%", r.withTrimmedLeft (w + 5.0f), theme::caption(), most_ ? theme::ink : theme::faint);
    }
    void mouseDown (const MouseEvent& e) override { if (e.x > kName) return; const auto* b = o_.block (id_); if (b == nullptr) return; Selection s; s.kind = Selection::Kind::block; s.block = id_; s.cell = b->cell; o_.select (s); }
    const mr::BlockId id_;
private:
    RigEditor& o_; SpanView span_; Stepper shift_ { -48, 48, [] (int v) { return signedText (v); } }, channel_ { 0, 16, [] (int v) { return v == 0 ? String ("All") : "Ch " + String (v); } }; Slider level_, pan_; String name_; float cost_ = 0.0f; bool most_ = false, on_ = true;
};

// The hand moves a slider: that is one step of undo.
class Pull : public Slider { public: Pull (double lo, double hi, double step, double home) { ui::slider (*this, lo, hi, step, home); setTextBoxStyle (TextBoxRight, false, 52, 20); setWantsKeyboardFocus (false); } bool joins = false; void startedDragging() override { joins = false; } };

class KeysPanel : public Panel, private KeyListener, private FocusChangeListener
{
public:
    explicit KeysPanel (RigEditor& o) : o_ (o), desk_ (o.rig.keys), strip_ (host(), true), ear_ (o.rig.keys.router.ear())
    {
        setName ("Keys"); setOpaque (true); tabs_.setItems ({ "Keys", "Arpeggio", "Steps", "String", "MIDI", "Layers" }); tabs_.setTitle ("What the keys do"); tabs_.onPick = [this] (int i) { show (i); }; tabs_.choose (0); addAndMakeVisible (tabs_); addAndMakeVisible (strip_); strip_.lettersOn = [this] { return letters(); };
        const auto word = [this] (TextButton& b, const char* text, const char* tip, bool toggles) { b.setButtonText (text); b.setTooltip (tip); b.setClickingTogglesState (toggles); b.setWantsKeyboardFocus (false); addAndMakeVisible (b); };
        word (letters_, "Letters", "The letters of the computer's keyboard play whenever there is an instrument in the rig, whatever is chosen. Switch it off to use them as short cuts", true); letters_.setToggleState (true, dontSendNotification); letters_.onClick = [this] { strip_.poll(); strip_.repaint(); }; word (sustain_, "Sustain", "The pedal. Shift does the same for as long as it is held", true); sustain_.onClick = [this] { keys::Event e; e.kind = keys::Kind::sustain; e.value = sustain_.getToggleState() ? 1.0f : 0.0f; desk_.send (e, keys::From::screen); };
        word (hold_, "Hold", "Keys stay until others are struck. Right-click for a pedal", true); hold_.onClick = [this] { edit ([this] (Setup& s) { s.hold = hold_.getToggleState(); }); }; word (quiet_, "All notes off", "Ends every note, also those of a pedal, of Hold and of the steps. Right-click for a pedal", false); quiet_.onClick = [this] { desk_.silence(); sustain_.setToggleState (false, dontSendNotification); sync(); };
        octave_.by = 12; octave_.home = 60; octave_.setTooltip ("The note of the letter A"); octave_.changed = [this] (int v, bool) { desk_.change ([v] (Setup& s) { s.base = v; }, Step::none); sync(); }; strength_.by = 5; strength_.home = 100; strength_.setTooltip ("How hard the letters strike, 1 to 127"); strength_.changed = [this] (int v, bool) { desk_.change ([v] (Setup& s) { s.strength = v; }, Step::none); }; for (auto* s : { &octave_, &strength_ }) addAndMakeVisible (*s);

        // Arpeggio
        toggle (arp_, "Arpeggio", "Plays the keys that are held one after another. Right-click for a pedal"); arp_.onClick = [this] { edit ([this] (Setup& s) { s.play = arp_.getToggleState() ? keys::Play::arpeggio : keys::Play::off; s.run = false; }); };
        way_.setItems ({ "Up", "Down", "Up, down", "As played", "Random", "Chord" }); way_.onPick = [this] (int i) { edit ([i] (Setup& s) { s.way = (keys::Way) i; }); }; octaves_.setItems ({ "1", "2", "3", "4" }); octaves_.onPick = [this] (int i) { edit ([i] (Setup& s) { s.octaves = i + 1; }); };
        { StringArray r; for (const auto* n : keys::kRateNames) r.add (n); rate_.setItems (r); } rate_.onPick = [this] (int i) { edit ([i] (Setup& s) { s.rate = i; }); }; take_.setItems ({ "What sounds", "The keys" }); take_.setTooltip ("What a track for notes gets while you record"); take_.onPick = [this] (int i) { edit ([i] (Setup& s) { s.takeKeys = i == 1; }); };
        for (auto* p : { &gate_, &gate2_ }) { p->setTextValueSuffix (" %"); p->setTooltip ("How much of its time a note lasts"); p->onValueChange = [this, p] { edit ([p] (Setup& s) { s.gate = (float) p->getValue() * 0.01f; }, std::exchange (p->joins, true)); }; } for (auto* p : { &swing_, &swing2_ }) { p->setTextValueSuffix (" %"); p->setTooltip ("50 is even, 67 is a triplet"); p->onValueChange = [this, p] { edit ([p] (Setup& s) { s.swing = (float) p->getValue() * 0.01f; }, std::exchange (p->joins, true)); }; }

        // Steps
        word (start_, "Start", "Plays the steps from the key you last struck, or from the root. Right-click for a pedal", false); start_.onClick = [this] { const bool runs = desk_.setup().run && desk_.setup().play == keys::Play::steps; edit ([runs] (Setup& s) { s.play = keys::Play::steps; s.run = ! runs; }, true); if (! runs && o_.dead()) o_.noSound(); }; toggle (byKey_, "From a key", "They play while a key is held, and move with it"); byKey_.onClick = [this] { edit ([this] (Setup& s) { s.play = byKey_.getToggleState() ? keys::Play::steps : keys::Play::off; s.run = false; }); };
        for (const auto* n : keys::kRateNames) rates_.addItem (n, rates_.getNumItems() + 1); rates_.onChange = [this] { edit ([this] (Setup& s) { s.rate = rates_.getSelectedItemIndex(); }); }; count_.changed = [this] (int v, bool j) { edit ([v] (Setup& s) { s.count = v; }, j); }; count_.home = 16; count_.setTooltip ("How many steps"); root_.changed = [this] (int v, bool j) { edit ([v] (Setup& s) { s.root = v; }, j); }; root_.home = 48; root_.setTooltip ("The note that they start from when no key was struck"); steps_.change = [this] (const std::function<void (Setup&)>& f, bool j) { edit (f, j); };

        // A string
        toggle (string_, "Play the keys from a string", "A guitar or a bass plays the instruments of the rig, one note at a time"); string_.onClick = [this] { edit ([this] (Setup& s) { s.string = string_.getToggleState(); }); }; input_.addItemList ({ "Instrument", "Microphone" }, 1); input_.setTooltip ("Listened to behind the gate and in front of all effects"); input_.onChange = [this] { edit ([this] (Setup& s) { s.stringInput = input_.getSelectedItemIndex(); }); };
        range_.setItems ({ "Guitar", "Bass", "Both" }); range_.setTooltip ("The lowest string it has to know. A bass takes longer: one wave of a low B lasts 32 ms"); range_.onPick = [this] (int i) { edit ([i] (Setup& s) { s.stringRange = i; }); }; toggle (bends_, "Follow bends", "Off: a bend goes there by semitones"); bends_.onClick = [this] { edit ([this] (Setup& s) { s.stringBend = bends_.getToggleState(); }); };
        sure_.setTextValueSuffix (" %"); sure_.setTooltip ("Lower is a little quicker, higher makes fewer wrong notes"); sure_.onValueChange = [this] { edit ([this] (Setup& s) { s.sure = (float) sure_.getValue() * 0.01f; }, std::exchange (sure_.joins, true)); }; move_.by = 12; move_.changed = [this] (int v, bool j) { edit ([v] (Setup& s) { s.stringShift = v; }, j); };

        // MIDI
        word (devices_, "Keyboards", "Choose the keyboards and pedals that play", false); devices_.onClick = [this] { deviceMenu(); }; channel_.changed = [this] (int v, bool j) { edit ([v] (Setup& s) { s.channel = v; }, j); }; transpose_.changed = [this] (int v, bool j) { edit ([v] (Setup& s) { s.transpose = v; }, j); }; touch_.setItems ({ "Light", "As played", "Heavy", "Fixed" }); touch_.setTooltip ("Light: soft playing counts for more. Fixed: always the strength above"); touch_.onPick = [this] (int i) { edit ([i] (Setup& s) { s.touch = (keys::Touch) i; }); };
        pedal_.setItems ({ "Normal", "Reversed" }); pedal_.setTooltip ("Reversed, when notes stay while the pedal is up"); pedal_.onPick = [this] (int i) { edit ([i] (Setup& s) { s.pedalReversed = i == 1; }); }; wheel_.changed = [this] (int v, bool j) { edit ([v] (Setup& s) { s.bend = (float) v; }, j); }; wheel_.home = 2; wheel_.setTooltip ("How far the wheel goes. A keyboard that tells its range is believed");
        zone_.addItemList ({ "When the keyboard asks", "Off", "Lower zone", "Upper zone", "Both zones" }, 1); zone_.onChange = [this] { edit ([this] (Setup& s) { s.zone = (keys::Zone) zone_.getSelectedItemIndex(); }); }; members_.changed = [this] (int v, bool j) { edit ([v] (Setup& s) { s.members = v; }, j); }; members_.home = 15; reach_.changed = [this] (int v, bool j) { edit ([v] (Setup& s) { s.memberBend = (float) v; }, j); }; reach_.home = 48; reach_.setTooltip ("How far one key alone can bend. 48 is what MPE keyboards send unless they say otherwise");
        place_.setItems ({ "By place", "As printed" }); place_.setTooltip ("By place: the same keys on every keyboard, whatever is printed on them"); place_.onPick = [this] (int i) { edit ([i] (Setup& s) { s.byPlace = i == 0; }); strip_.repaint(); };

        // Layers
        word (split_, "Split", "The first instrument gets the keys below middle C, the second one those from there on", false); split_.onClick = [this] { if (rows_.size() < 2) return; const auto a = rows_[0]->id_, b = rows_[1]->id_; o_.rig.edit ([&] (mr::Engine& e) { e.setKeys (a, { 0, 59, 0, 0 }); e.setKeys (b, { 60, 127, 0, 0 }); e.joinSteps (2); }); o_.refresh(); }; addAndMakeVisible (view_); view_.setViewedComponent (&list_, false); view_.setScrollBarsShown (true, false); view_.setScrollBarThickness (8);

        // The right button is for the pedal: let go of it, a button is pressed all the same, and that does not count.
        for (auto* b : std::initializer_list<Button*> { &hold_, &arp_, &start_, &quiet_ }) { b->onClick = [this, go = b->onClick] { if (std::exchange (right_, false)) { sync(); return; } go(); }; b->addMouseListener (this, false); }
        const auto put = [this] (int page, int row, const char* label, Component& c, int width) { fields_.push_back ({ page, row, label, &c, width }); if (*label != 0) c.setTitle (label); addAndMakeVisible (c); };
        put (arpPage, 0, "", arp_, 124); put (arpPage, 0, "Order", way_, 440); put (arpPage, 0, "Octaves", octaves_, 150); put (arpPage, 0, "A take keeps", take_, 210); put (arpPage, 1, "Note", rate_, 440); put (arpPage, 1, "Length", gate_, 220); put (arpPage, 1, "Swing", swing_, 220);
        put (stepPage, 0, "", start_, 76); put (stepPage, 0, "", byKey_, 128); put (stepPage, 0, "Note", rates_, 84); put (stepPage, 1, "Steps", count_, 92); put (stepPage, 1, "Root", root_, 92); put (stepPage, 1, "Length", gate2_, 104); gate2_.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        put (stringPage, 0, "", string_, 240); put (stringPage, 0, "Input", input_, 140); put (stringPage, 0, "Strings", range_, 210); put (stringPage, 1, "Certainty", sure_, 240); put (stringPage, 1, "Semitones", move_, 124); put (stringPage, 1, "", bends_, 130); addAndMakeVisible (ear_); addAndMakeVisible (steps_);
        put (midiPage, 0, "", devices_, 112); put (midiPage, 0, "Channel", channel_, 112); put (midiPage, 0, "Transpose", transpose_, 112); put (midiPage, 0, "Touch", touch_, 300); put (midiPage, 0, "Pedal", pedal_, 176); put (midiPage, 1, "Wheel, semitones", wheel_, 112); put (midiPage, 1, "MPE", zone_, 210); put (midiPage, 1, "Channels", members_, 112); put (midiPage, 1, "Bend of a key", reach_, 124); put (midiPage, 1, "Letters", place_, 190);
        put (layerPage, 0, "", split_, 76); swing2_.setVisible (false); show (0); Desktop::getInstance().addFocusChangeListener (this);
    }
    ~KeysPanel() override { Desktop::getInstance().removeFocusChangeListener (this); listen (nullptr); }

    // How much of the window it takes.
    static int height (int window) { return window < 760 ? 172 : 208; }
    Rectangle<int> spare() override { return {}; }

    void visibilityChanged() override
    {
        globalFocusChanged (Component::getCurrentlyFocusedComponent()); if (isVisible()) sync(); else { strip_.poll(); if (sustain_.getToggleState()) { sustain_.setToggleState (false, dontSendNotification); sustain_.onClick(); } }
    }
    void open() override { if (isShowing()) strip_.grabKeyboardFocus(); }
    void show (int page)
    {
        page_ = page; tabs_.choose (page); strip_.setVisible (page == keysPage); steps_.setVisible (page == stepPage); ear_.setVisible (page == stringPage); view_.setVisible (page == layerPage); for (auto& f : fields_) f.c->setVisible (f.page == page); sync(); resized(); repaint();
    }

    void sync() override
    {
        const auto s = desk_.setup(); seen_ = desk_.revision(); const auto quietly = dontSendNotification; hold_.setToggleState (s.hold, quietly); octave_.set (s.base); strength_.set (s.strength); arp_.setToggleState (s.play == keys::Play::arpeggio, quietly); way_.choose ((int) s.way); octaves_.choose (s.octaves - 1); rate_.choose (s.rate); take_.choose (s.takeKeys ? 1 : 0); for (auto* p : { &gate_, &gate2_ }) p->setValue (100.0 * s.gate, quietly); for (auto* p : { &swing_, &swing2_ }) p->setValue (100.0 * s.swing, quietly);
        const bool runs = s.play == keys::Play::steps && s.run; start_.setButtonText (runs ? "Stop" : "Start"); start_.setToggleState (runs, quietly); byKey_.setToggleState (s.play == keys::Play::steps && ! s.run, quietly); rates_.setSelectedItemIndex (s.rate, quietly); count_.set (s.count); root_.set (s.root); steps_.set (s);
        string_.setToggleState (s.string, quietly); input_.setSelectedItemIndex (s.stringInput, quietly); range_.choose (s.stringRange); bends_.setToggleState (s.stringBend, quietly); sure_.setValue (100.0 * s.sure, quietly); move_.set (s.stringShift); ear_.on = s.string; channel_.set (s.channel); transpose_.set (s.transpose); touch_.choose ((int) s.touch); pedal_.choose (s.pedalReversed ? 1 : 0); wheel_.set (roundToInt (s.bend)); zone_.setSelectedItemIndex ((int) s.zone, quietly); members_.set (s.members); reach_.set (roundToInt (s.memberBend)); place_.choose (s.byPlace ? 0 : 1);
        members_.setEnabled (s.zone != keys::Zone::off && s.zone != keys::Zone::asked); reach_.setEnabled (s.zone != keys::Zone::off); devices_.setEnabled (standaloneApp().devices != nullptr); if (! devices_.isEnabled()) devices_.setTooltip ("Your DAW sends the notes"); layers(); repaint();
    }

    // Also while the dock is closed: the letters play as long as the rig holds an instrument.
    void tick() override
    {
        // An instrument has come while the hand rests somewhere: from now on letters are keys and no text.
        if (const bool now = letters(); now != could_) { could_ = now; if (now && listened_ != nullptr) strip_.ready(); }
        strip_.poll(); if (! isVisible()) return; if (seen_ != desk_.revision()) sync(); ++frame_; const int step = desk_.router.stepNow(); const auto s = desk_.setup(); for (const int i : { (int) arpPage, (int) stepPage }) tabs_.setLamp (i, step >= 0 && i == (s.play == keys::Play::steps ? (int) stepPage : (int) arpPage)); if (tabs_.chosen() != page_) tabs_.choose (page_);
        if (page_ == keysPage) strip_.tick(); if (page_ == stepPage) { const int now = s.play == keys::Play::steps ? step : -1; if (now != steps_.now) { steps_.now = now; steps_.repaint(); } } if (page_ == stringPage) ear_.tick();
        if (page_ == layerPage && frame_ % 6 == 0) { std::vector<float> c; o_.rig.edit ([&] (mr::Engine& e) { for (auto& r : rows_) c.push_back (e.costOf (r->id_)); }); float top = 0.0f; for (const float x : c) top = jmax (top, x); for (size_t i = 0; i < rows_.size(); ++i) rows_[i]->cost (c[i], top > 0.0f && c[i] >= top); }
        if (page_ == midiPage && frame_ % 10 == 0) { const int z = desk_.router.zoneNow(); if (z != zoneSeen_) { zoneSeen_ = z; repaint(); } }
        if (waits_ >= 0 && ! o_.rig.learning()) learned();
    }

    void resized() override
    {
        auto a = getLocalBounds().withTrimmedTop (1); const int c = theme::control; auto head = a.removeFromTop (c + 12).withTrimmedTop (6).withHeight (c); a.removeFromTop (6); a.removeFromBottom (4); body_ = a; const bool slim = getWidth() < 1180;
        quiet_.setBounds (head.removeFromRight (108)); head.removeFromRight (theme::space::l); hold_.setBounds (head.removeFromRight (60)); head.removeFromRight (6); sustain_.setBounds (head.removeFromRight (74)); head.removeFromRight (6); letters_.setBounds (head.removeFromRight (72)); head.removeFromRight (theme::space::l); strength_.setBounds (head.removeFromRight (slim ? 100 : 108)); head.removeFromRight (6); octave_.setBounds (head.removeFromRight (slim ? 92 : 104)); head.removeFromRight (theme::space::l); tabs_.setBounds (head.removeFromLeft (jmin (468, head.getWidth()))); strip_.setBounds (a);

        const int label = 16, row = jmin (c, (a.getHeight() - 2 * label - 6) / 2), rows = 2 * (row + label) + 6; const int top = a.getY() + jmax (0, (a.getHeight() - rows) / 2);
        int side = 0; if (page_ == stepPage) side = 330; if (page_ == stringPage) side = 640; const int room = side > 0 ? jmin (side, a.getWidth() * 6 / 10) : a.getWidth();
        for (int r = 0; r < 2; ++r) { int wide = 0, n = 0; for (const auto& f : fields_) if (f.page == page_ && f.row == r) { wide += f.width; ++n; } const int gap = theme::space::l; const float fit = jmin (1.0f, (float) (room - gap * (n - 1)) / (float) jmax (1, wide)); int x = a.getX(); for (auto& f : fields_) if (f.page == page_ && f.row == r) { const int w = roundToInt ((float) f.width * fit); f.at = { x, top + r * (row + label + 6), w, label }; f.c->setBounds (x, f.at.getBottom(), w, row); x += w + gap; } }
        steps_.setBounds (a.withTrimmedLeft (room + theme::space::xl).withTrimmedTop (2)); ear_.setBounds (a.withTrimmedLeft (room + theme::space::xl));
        if (page_ == layerPage) { split_.setBounds (Rectangle<int> (0, 0, 76, 28).withPosition (a.getRight() - 76, a.getY() - 4)); split_.setVisible (rows_.size() == 2 && plain()); auto l = a.withTrimmedTop (22); view_.setBounds (l); const int each = jmin (38, jmax (30, l.getHeight() / jmax (2, jmin (3, (int) rows_.size())))); list_.setSize (l.getWidth() - ((int) rows_.size() * each > l.getHeight() ? 12 : 0), jmax (1, (int) rows_.size() * each)); for (size_t i = 0; i < rows_.size(); ++i) rows_[i]->setBounds (0, (int) i * each, list_.getWidth(), each); }
    }

    void paint (Graphics& g) override
    {
        g.fillAll (theme::ground); g.setColour (theme::line); g.fillRect (0, 0, getWidth(), 1);
        for (const auto& f : fields_) if (f.page == page_ && f.label.isNotEmpty()) theme::write (g, f.label, f.at.toFloat().withTrimmedLeft (4.0f), theme::caption(), theme::faint);
        if (page_ == midiPage) { int right = 0; for (const auto& f : fields_) if (f.page == midiPage && f.row == 1) right = jmax (right, f.c->getRight()); const int z = desk_.router.zoneNow(); const String t = z == 0 ? String() : "MPE on, " + String (z % 16 + z / 16) + " channels"; theme::write (g, t, Rectangle<int> (right + 16, place_.getY(), getWidth() - right - 16, place_.getHeight()).toFloat(), theme::body(), theme::dim); }
        if (page_ == layerPage)
        {
            if (rows_.empty()) { theme::write (g, "There is no instrument in this rig. Add one from the list of effects, under Instrument.", body_.toFloat(), theme::body(), theme::dim, Justification::centred); return; }
            const auto p = LayerRow::places (list_.getWidth()); const char* const names[] { "Keys", "Semitones", "Channel", "Level", "Pan", "Cost" }; for (int i = 0; i < 6; ++i) theme::write (g, names[i], Rectangle<int> (p[(size_t) i], body_.getY(), i == 5 ? 120 : 100, 16).toFloat(), theme::caption(), theme::faint);
        }
    }

    // Right-click on what a pedal can do.
    void mouseDown (const MouseEvent& e) override
    {
        right_ = e.mods.isPopupMenu() && e.eventComponent != this; if (! right_) return; const int c = e.eventComponent == &quiet_ ? 0 : e.eventComponent == &hold_ ? 1 : e.eventComponent == &arp_ ? 2 : e.eventComponent == &start_ ? 3 : -1; if (c >= 0) pedalMenu (c, *e.eventComponent);
    }
    void pedalMenu (int c, Component& at)
    {
        PopupMenu m; m.addItem (1, "Do this with a pedal"); const auto list = pedalsOf (c); for (size_t i = 0; i < list.size(); ++i) m.addItem (10 + (int) i, "Take away CC " + String (list[i].sourceIndex) + (list[i].midiChannel > 0 ? " on channel " + String (list[i].midiChannel) : String()));
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (at), [safe = SafePointer<KeysPanel> (this), c, list] (int r) { if (safe == nullptr || r == 0) return; if (r == 1) safe->learn (c); else miditargets::forget (safe->o_, { list[(size_t) (r - 10)] }); });
    }
    void learn (int c) { mr::Binding b; b.target = mr::Binding::Target::keys; b.param = c; waits_ = c; had_ = o_.rig.learned(); o_.rig.learnMidi (b); o_.message ("Press the pedal"); }
    std::vector<mr::Binding> pedalsOf (int c) const { return o_.rig.pedalsFor (mr::Binding::Target::keys, c); }
    static const char* does (int c) { return c == 0 ? "ends all notes" : c == 1 ? "switches Hold" : c == 2 ? "switches the arpeggio" : "starts and stops the steps"; }

private:
    using Step = keys::Desk::Step; enum { keysPage, arpPage, stepPage, stringPage, midiPage, layerPage }; struct Field { int page, row; String label; Component* c; int width; Rectangle<int> at {}; };
    device::KeyStrip::Host host() { return { &o_.rig.keys, nullptr, [this] (int n) { return o_.rig.keyDown (n); }, nullptr, light::colour (light::Hue::rose, 0.80f), [this] { struck(); } }; }
    // A key was pressed and nothing can come of it: say why, but not with every key.
    void struck()
    {
        if (o_.dead()) { o_.noSound(); return; } if (! rows_.empty() || o_.rig.studioIfAny() != nullptr) return; const auto now = Time::getMillisecondCounter(); if (told_ != 0 && now - told_ < 20000) return; told_ = now; o_.message ("There is no instrument in this rig", "Choose one", [this] { o_.openCategory ("instrument"); });
    }
    void toggle (ToggleButton& b, const char* text, const char* tip) { b.setButtonText (text); b.setTooltip (tip); b.setWantsKeyboardFocus (false); }
    void edit (const std::function<void (Setup&)>& f, bool join = false) { desk_.change (f, join ? Step::join : Step::own); sync(); }
    bool plain() const { for (const auto& b : o_.state.blocks) if (const auto* d = o_.def (b.effectId); d != nullptr && d->info.instrument && ! (b.keys == mr::KeyZone {})) return false; return true; }
    void layers()
    {
        std::vector<mr::BlockId> ids; auto all = o_.state.blocks; std::stable_sort (all.begin(), all.end(), [] (const auto& a, const auto& b) { return a.cell.row != b.cell.row ? a.cell.row < b.cell.row : a.cell.column < b.cell.column; }); for (const auto& b : all) if (const auto* d = o_.def (b.effectId); d != nullptr && d->info.instrument) ids.push_back (b.id);
        bool same = ids.size() == rows_.size(); for (size_t i = 0; same && i < ids.size(); ++i) same = rows_[i]->id_ == ids[i]; if (! same) { rows_.clear(); for (const auto id : ids) { rows_.push_back (std::make_unique<LayerRow> (o_, id)); list_.addAndMakeVisible (*rows_.back()); } } for (auto& r : rows_) r->sync(); if (page_ == layerPage) resized();
    }
    void learned()
    {
        const int c = std::exchange (waits_, -1); o_.refresh(); if (o_.rig.learned() == had_) return; const auto b = o_.rig.lastLearned(); if (b.target != mr::Binding::Target::keys) return;
        const auto same = [&b] (const mr::Binding& x) { return x.source == b.source && x.sourceIndex == b.sourceIndex && ! (x.target == b.target && x.param == b.param); }; const auto& here = o_.state.bindings; if (std::any_of (here.begin(), here.end(), same)) { o_.message (miditargets::learned (o_, b)); return; }      // the preset comes first
        const auto all = o_.rig.pedals(); const int others = (int) std::count_if (all.begin(), all.end(), same);
        const bool taken = b.sourceIndex == 1 || b.sourceIndex == 2 || b.sourceIndex == 64 || b.sourceIndex == 74; o_.message ("CC " + String (b.sourceIndex) + " " + does (c) + (others > 0 ? ". It moves " + String (others) + (others == 1 ? " other thing too" : " other things too") : taken ? ". The instruments hear it as well" : ""));
    }
    void deviceMenu()
    {
        auto* m = standaloneApp().devices; if (m == nullptr) return; PopupMenu p; const auto all = MidiInput::getAvailableDevices(); if (all.isEmpty()) p.addItem (-1, "No MIDI device found", false); for (int i = 0; i < all.size(); ++i) p.addItem (i + 1, all[i].name, true, m->isMidiInputDeviceEnabled (all[i].identifier));
        p.showMenuAsync (PopupMenu::Options().withTargetComponent (devices_), [safe = SafePointer<KeysPanel> (this), all] (int r) { if (safe == nullptr || r <= 0 || standaloneApp().devices == nullptr) return; auto& d = *standaloneApp().devices; const auto& id = all[r - 1].identifier; const bool on = ! d.isMidiInputDeviceEnabled (id); if (! on) safe->desk_.letGo (keys::From::midi); d.setMidiInputDeviceEnabled (id, on); if (d.isMidiInputDeviceEnabled (id) != on) safe->o_.message (all[r - 1].name + " could not be opened. Another program may be using it"); if (standaloneApp().save) standaloneApp().save(); });
    }

    // The letters come before the short cuts of whatever has the focus, except in a text.
    void globalFocusChanged (Component* c) override { listen (c != nullptr && c->getTopLevelComponent() == getTopLevelComponent() && dynamic_cast<TextInputTarget*> (c) == nullptr ? c : nullptr); strip_.poll(); if (listened_ != nullptr && letters()) strip_.ready(); strip_.repaint(); }
    void listen (Component* c) { if (listened_ == c) return; if (listened_ != nullptr) listened_->removeKeyListener (this); listened_ = c; if (c != nullptr) c->addKeyListener (this); }
public:
    bool keyPressed (const KeyPress& k, Component*) override
    {
        if (strip_.takes (k)) return true; if (! isVisible() && ! letters()) return false; if (k == KeyPress::escapeKey && sounds()) { quiet_.onClick(); return true; }
        const bool back = k == KeyPress ('z', ModifierKeys::commandModifier, 0), on = k == KeyPress ('y', ModifierKeys::commandModifier, 0) || k == KeyPress ('z', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0);
        if ((back || on) && page_ != layerPage && (listened_ == &strip_ || isParentOf (listened_)) && (back ? desk_.undo() : desk_.redo())) { sync(); o_.message (back ? "Undone" : "Redone"); return true; } return false;
    }
    using Component::keyPressed;
    bool keyStateChanged (bool, Component*) override { return strip_.poll(); }
    using Component::keyStateChanged;
private:
    bool letters() const { return letters_.getToggleState() && (isVisible() || o_.plays()); }
    bool sounds() const { if (desk_.router.stepNow() >= 0) return true; for (int n = 0; n < 128; ++n) if (desk_.down (n)) return true; return false; }

    RigEditor& o_; keys::Desk& desk_; device::KeyStrip strip_; theme::Segments tabs_, way_, octaves_, rate_, take_, range_, touch_, pedal_, place_; TextButton letters_, sustain_, hold_, quiet_, start_, devices_, split_; ToggleButton arp_, byKey_, string_, bends_; ComboBox rates_, input_, zone_;
    Stepper octave_ { 0, 108, [] (int v) { return noteName (v); } }, strength_ { 1, 127, [] (int v) { return String (v); } }, count_ { 1, keys::kSteps, [] (int v) { return String (v); } }, root_ { 0, 127, [] (int v) { return noteName (v); } }, move_ { -36, 36, [] (int v) { return signedText (v); } }, channel_ { 0, 16, [] (int v) { return v == 0 ? String ("All") : String (v); } }, transpose_ { -48, 48, [] (int v) { return signedText (v); } }, wheel_ { 0, 48, [] (int v) { return String (v); } }, members_ { 1, 15, [] (int v) { return String (v); } }, reach_ { 1, 96, [] (int v) { return String (v); } };
    Pull gate_ { 5, 100, 1, 50 }, gate2_ { 5, 100, 1, 50 }, swing_ { 50, 75, 1, 50 }, swing2_ { 50, 75, 1, 50 }, sure_ { 70, 99, 1, 90 }; StepView steps_; EarView ear_; Viewport view_; Component list_; std::vector<std::unique_ptr<LayerRow>> rows_; std::vector<Field> fields_; Rectangle<int> body_;
    SafePointer<Component> listened_; int page_ = 0, frame_ = 0, zoneSeen_ = 0, waits_ = -1, had_ = 0; bool right_ = false, could_ = false; uint32 told_ = 0; uint32 seen_ = 0;
};
}

std::unique_ptr<Panel> makeKeysPanel (RigEditor& e) { return std::make_unique<KeysPanel> (e); }
int keysPanelHeight (int window) { return KeysPanel::height (window); }
