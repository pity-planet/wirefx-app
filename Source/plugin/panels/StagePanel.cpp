// The page for playing live, read and pressed from two metres away with an instrument in the
// hands. Eight scenes lead, and the one that sounds is the only solid blue. Above them the preset,
// the tempo and a key to tap it; below them six macro knobs with what they move. The tuner is a key
// like that one until it is switched on: then it takes the right side of the scenes. MIDI is set up
// at home and waits behind a quiet button, in a sheet over the page.
#include "../PluginEditor.h"
#include "../Posters.h"
#include "../MidiTargets.h"
#include "../SetList.h"
#include "../SourceNames.h"
#include "../../engine/EngineDsp.h"
#include <tuple>

#if JUCE_WINDOWS
extern "C" __declspec (dllimport) unsigned int __stdcall GetDoubleClickTime();
#endif

namespace
{
using namespace juce;
using theme::ko;
using theme::write;
using material::Spring;
constexpr float kTick = 1.0f / 30.0f, kKey = theme::cardRadius;
constexpr int kHead = 64, kSmall = 112;                  // the keys at the top of the page
constexpr float kNumber = 44.0f, kBig = 64.0f;           // what is read from a distance; kBig where there is room for it
constexpr float kGrow = 1.32f;                           // from line to line, in font sizes

double now() { return Time::getMillisecondCounterHiRes() * 0.001; }
// A name of any length: a little narrower first, then cut with dots.
void fit (Graphics& g, const String& t, Rectangle<float> a, const Font& f, Colour c, Justification j = Justification::centredLeft)
{
    g.setColour (c); g.setFont (f); g.drawFittedText (t, a.toNearestInt(), j, 1, 0.84f);
}
// Breaks a name between words into lines of at most that width. Empty: that takes more lines than allowed.
// Only with chop a word that is too long for a line is divided, after a hyphen or a stroke if it has one.
StringArray broken (const String& name, const Font& f, float width, int most, bool chop)
{
    const auto fits = [&] (const String& s) { return GlyphArrangement::getStringWidth (f, s) <= width; };
    StringArray r, words = StringArray::fromTokens (name, " ", {}); words.removeEmptyStrings(); String line;
    for (auto w : words)
    {
        if (line.isNotEmpty() && fits (line + " " + w)) { line << ' ' << w; continue; }
        if (line.isNotEmpty()) r.add (line);
        while (! fits (w) && w.length() > 1)
        {
            if (! chop || r.size() >= most) return {};
            int n = 1; while (n + 1 < w.length() && fits (w.substring (0, n + 1))) ++n;
            if (const int at = w.substring (0, n).lastIndexOfAnyOf ("-/"); at > 1) n = at + 1;
            r.add (w.substring (0, n)); w = w.substring (n);
        }
        line = w;
    }
    r.add (line); return r.size() <= most ? r : StringArray();
}
StringArray wrap (const String& name, const Font& f, float width, int most, bool chop)
{
    auto l = broken (name, f, width, most, chop);
    for (float w = width * 0.95f; ! chop && l.size() > 1 && w > width * 0.4f; w -= width * 0.05f) { const auto even = broken (name, f, w, l.size(), false); if (even.isEmpty()) break; l = even; } // no single word left over
    return l;
}
// As few lines as the name needs: first narrower letters, as in fit(), then a line more. Only what is too long for all of them is cut.
StringArray fold (const String& name, const Font& f, float width, int most)
{
    for (const bool chop : { false, true }) for (int n = 1; n <= most; ++n) for (const float squeeze : { 1.0f, 0.85f })
        if (auto l = wrap (name, f, width / squeeze, n, chop); ! l.isEmpty()) return l;
    auto l = broken (name, f, width / 0.85f, 99, true); while (l.size() > most) { l.set (most - 1, l[most - 1] + " " + l[most]); l.remove (most); } return l;
}

// A key for the stage: large, flat, and lettered so that it can be read from where one stands.
class Key : public TextButton
{
public:
    using TextButton::TextButton;
    static void draw (Graphics& g, Rectangle<float> a, const String& t, bool on, bool over, bool down, float light = 0.0f)
    {
        theme::fill (g, a, kKey, on ? theme::accent.darker (down ? 0.25f : over ? 0.08f : 0.0f) : theme::field (over, down).withMultipliedAlpha (1.0f + 1.6f * light)); if (! on) theme::edged (g, a, kKey);
        write (g, t, a, a.getHeight() < (float) kHead ? theme::heading() : theme::title(), on ? theme::night : theme::ink, Justification::centred);
    }
    void paintButton (Graphics& g, bool over, bool down) override { draw (g, getLocalBounds().toFloat(), getButtonText(), getToggleState(), over, down); }
};

// What a control can move: every parameter of every block in the rig.
struct Target { mr::BlockId block; int param; };
String blockName (const RigEditor& o, mr::BlockId id, bool withMaker = true)
{
    const auto* b = o.block (id); if (b == nullptr) return ko ("Removed effect");
    const auto* d = o.def (b->effectId); if (d == nullptr) return ko ("Missing effect");
    return withMaker ? fullName (d->info) : nameOf (d->info).model;
}
// Where there is no room for the maker, the model alone.
String nameFor (const RigEditor& o, mr::BlockId id, const Font& f, float width) { const auto all = blockName (o, id); return GlyphArrangement::getStringWidth (f, all) * 0.84f > width ? blockName (o, id, false) : all; }
String targetName (const RigEditor& o, const mr::Binding& b) { return miditargets::name (o, b); }
bool ownsBlock (const mr::Binding& b) { using T = mr::Binding::Target; return b.target == T::parameter || b.target == T::enabled || b.target == T::mix || b.target == T::level; }
String describe (const RigEditor& o, const mr::Binding& b) { return targetName (o, b) + (ownsBlock (b) ? ", " + blockName (o, b.block) : String()); }
bool sameControl (const mr::Binding& a, const mr::Binding& b) { return a.source == b.source && a.sourceIndex == b.sourceIndex; }
bool same (const mr::Binding& a, const mr::Binding& b)        { return sameControl (a, b) && a.midiChannel == b.midiChannel && a.target == b.target && a.block == b.block && a.param == b.param; }

void addTargets (const RigEditor& o, PopupMenu& m, std::vector<Target>& list, int firstId, const std::vector<Target>& ticked = {})
{
    for (const auto& b : o.state.blocks)
        if (const auto* d = o.def (b.effectId); d != nullptr && ! d->info.params.empty())
        {
            PopupMenu sub; bool any = false; const auto& card = device::cardOf (*d);
            for (int i = 0; i < (int) d->info.params.size() + (card.one.any() && card.one.own < 0 ? 1 : 0); ++i)
            {
                if (i == (int) d->info.params.size()) { const bool on = std::any_of (ticked.begin(), ticked.end(), [&] (const Target& t) { return t.block == b.id && t.param == mr::kOneMix; }); any = any || on; sub.addItem (firstId + (int) list.size(), "Mix", true, on); list.push_back ({ b.id, mr::kOneMix }); break; }
                const bool on = std::any_of (ticked.begin(), ticked.end(), [&] (const Target& t) { return t.block == b.id && t.param == i; }); any = any || on;
                sub.addItem (firstId + (int) list.size(), ui::text (d->info.params[(size_t) i].name), true, on); list.push_back ({ b.id, i });
            }
            m.addSubMenu (blockName (o, b.id), sub, true, nullptr, any);
        }
    if (list.empty()) m.addItem (1, ko ("Add an effect first"), false);
}

// ==== tuner ===========================================================================
class Tuner : public Component
{
public:
    explicit Tuner (RigEditor& e) : o (e)
    {
        setName ("Tuner"); const std::pair<TextButton*, const char*> keys[] { { &power_, "Tuner" }, { &down_, "−" }, { &up_, "+" }, { &mute_, "Mute" } };
        for (const auto& [b, text] : keys) { b->setButtonText (ko (text)); b->setWantsKeyboardFocus (false); addChildComponent (*b); }
        power_.setVisible (true); power_.setTooltip (ko ("Starts and stops the tuner. Leaving this page stops it too")); mute_.setTooltip (ko ("No sound while you tune"));
        power_.onClick = [this] { wanted_ = ! wanted_; if (auto* b = above(); ! wanted_ && b != nullptr && b->getToggleState()) b->onClick(); apply(); };
        // To the next whole number. A pitch outside the range, from a project, may stay but not get further out.
        const auto shift = [this] (float by) { change ([by] (mr::GlobalSettings& s) { const float hz = s.tunerReferenceHz; s.tunerReferenceHz = jlimit (jmin (415.0f, hz), jmax (466.0f, hz), by < 0.0f ? std::ceil (hz - 1.0f) : std::floor (hz + 1.0f)); }); };
        for (auto* b : { &down_, &up_ }) b->setTooltip (ko ("Pitch of the note A. Most music uses 440 Hz"));
        down_.onClick = [shift] { shift (-1.0f); }; up_.onClick = [shift] { shift (1.0f); };
        mute_.onClick = [this] { change ([] (mr::GlobalSettings& s) { s.tunerMutes = ! s.tunerMutes; }); };
        needle_.stiffness = 170.0f; needle_.damping = 21.0f; level_.stiffness = 150.0f; level_.damping = 22.0f;
        sync();
    }
    ~Tuner() override { if (running_) o.rig.edit ([] (mr::Engine& e) { e.setTunerActive (false); }); }

    std::function<void()> onSwitch;            // it needs more room now, or less
    bool on() const { return running_; }
    void left() { wanted_ = false; apply(); }  // it stays off: with Mute on, coming back would silence the rig
    void sync()
    {
        const auto s = o.rig.edit ([] (mr::Engine& e) { return e.globals(); });
        reference_ = s.tunerReferenceHz; mute_.setToggleState (s.tunerMutes, dontSendNotification); repaint();
        if (auto* b = above(); b != nullptr && b->getToggleState() && ! running_) { wanted_ = true; apply(); }      // switched on at the top: it may mute the rig, so it has to be seen here too
    }
    void tick()
    {
        if (running_) reading_ = o.rig.edit ([] (mr::Engine& e) { e.setTunerActive (true); return e.tuner(); }); else reading_ = {}; // the button at the top may have switched it off
        const bool heard = reading_.valid;
        if (heard) { note_ = reading_.midiNote; cents_ = reading_.cents; hz_ = reading_.hz; needle_.target = jlimit (-50.0f, 50.0f, cents_); silent_ = 0; } else ++silent_;
        level_.target = heard || (running_ && silent_ < 20) ? 1.0f : 0.0f;
        const bool move = needle_.moving() || level_.moving(); for (auto* s : { &needle_, &level_ }) s->step (kTick);
        if (running_ && (heard || move)) repaint();
    }
    // While it is on it reaches over the whole side, but only its own key at the top of that belongs to it.
    bool hitTest (int x, int y) override { return ! running_ || y >= kHead || power_.getBounds().contains (x, y); }
    void resized() override
    {
        auto a = getLocalBounds(); power_.setBounds (a.removeFromTop (kHead).removeFromRight (kSmall)); if (! running_) return;
        a.removeFromTop (theme::space::xl); auto bar = a.removeFromBottom (theme::controlLarge); a.removeFromBottom (theme::space::l); face_ = a.toFloat();
        mute_.setBounds (bar.removeFromRight (jmin (kSmall, bar.getWidth() - 200))); bar.removeFromRight (theme::space::l);
        bar.setWidth (jmin (240, bar.getWidth())); down_.setBounds (bar.removeFromLeft (theme::controlLarge)); up_.setBounds (bar.removeFromRight (theme::controlLarge)); refArea_ = bar.toFloat();
    }
    void paint (Graphics& g) override
    {
        if (! running_) return;
        const bool whole = std::abs (reference_ - std::round (reference_)) < 0.05f;
        auto ref = refArea_.withSizeKeepingCentre (refArea_.getWidth(), 38.0f); write (g, (whole ? String (roundToInt (reference_)) : String (reference_, 1)) + " Hz", ref.removeFromTop (22.0f), theme::heading(), theme::ink, Justification::centred); write (g, ko ("Note A"), ref, theme::caption(), theme::dim, Justification::centred);

        // The line: the middle is right, and the mark stands as far beside it as the string is off.
        auto a = face_; const float v = jlimit (0.0f, 1.0f, level_.value); const bool fine = v > 0.3f && std::abs (cents_) < 3.0f, heard = v >= 0.35f; const auto lit = fine ? theme::good : theme::ink;
        auto info = a.removeFromBottom (26.0f); a.removeFromBottom (theme::space::m); const auto line = a.removeFromBottom (44.0f).reduced (11.0f, 0.0f); a.removeFromBottom (theme::space::m); const float y = line.getCentreY(), half = line.getWidth() * 0.5f;
        for (int i = -25; i <= 25; ++i) { const bool mid = i == 0; g.setColour (mid && fine ? theme::good : Colours::white.withAlpha (mid ? 1.0f : i % 5 == 0 ? 0.60f : 0.32f)); const float h = mid ? line.getHeight() : i % 5 == 0 ? 26.0f : 16.0f; g.fillRect (line.getCentreX() + half * (float) i / 25.0f - 1.25f, y - h * 0.5f, 2.5f, h); }
        if (! heard)
        {
            auto t = a.withSizeKeepingCentre (a.getWidth(), 56.0f); write (g, ko ("Play one string"), t.removeFromTop (34.0f), theme::title(), theme::ink, Justification::centred); write (g, ko ("Listening"), t, theme::body(), theme::dim, Justification::centred); return;
        }
        g.setColour (lit.withMultipliedAlpha (v)); g.fillRoundedRectangle (Rectangle<float> (6.0f, line.getHeight() + 8.0f).withCentre ({ line.getCentreX() + needle_.value * 0.02f * half, y }), 3.0f);

        const int off = roundToInt (cents_);
        write (g, (off > 0 ? "+" : off < 0 ? ko ("−") : String()) + String (std::abs (off)) + (std::abs (off) == 1 ? " cent" : " cents"), info, theme::heading(), lit);
        write (g, fine ? ko ("In tune") : (cents_ < 0.0f ? ko ("Tune up") : ko ("Tune down")), info, theme::heading(), lit, Justification::centredRight);
        write (g, String (hz_, 1) + " Hz", info, theme::body(), theme::dim, Justification::centred);

        static const char* const letters[] { "C", "C", "D", "D", "E", "F", "F", "G", "G", "A", "A", "B" };
        const int pc = ((note_ % 12) + 12) % 12; const bool sharp = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        const float big = jmax (44.0f, jmin (a.getHeight() * 0.86f, a.getWidth() * 0.46f)); const auto f = theme::display (big), small = theme::strong (big * 0.34f);
        const auto c = a.getCentre(); const float side = GlyphArrangement::getStringWidth (f, letters[pc]) * 0.5f; const auto ink = lit.withMultipliedAlpha (v);
        write (g, letters[pc], Rectangle<float> (side * 2.0f + 20.0f, big * 1.4f).withCentre (c), f, ink, Justification::centred);
        if (sharp) write (g, ko ("♯"), Rectangle<float> (big * 0.5f, big * 0.44f).withPosition (c.x + side + 2.0f, c.y - big * 0.48f), small, ink);
        write (g, String (note_ / 12 - 1), Rectangle<float> (big * 0.5f, big * 0.4f).withPosition (c.x + side + 4.0f, c.y + big * 0.06f), theme::strong (big * 0.24f), theme::dim);
    }

private:
    // The other places have a button for the tuner at the top. While that is lit, it goes on listening when this page is left.
    TextButton* above() const { for (auto* c : o.getChildren()) if (auto* b = dynamic_cast<TextButton*> (c); b != nullptr && b->getButtonText() == ko ("Tuner")) return b; return nullptr; }
    bool litAbove() const { const auto* b = above(); return b != nullptr && b->getToggleState(); }
    void apply()
    {
        const bool other = wanted_ != running_; if (other) { running_ = wanted_; o.rig.edit ([listen = running_ || litAbove()] (mr::Engine& e) { e.setTunerActive (listen); }); }
        power_.setToggleState (running_, dontSendNotification); for (auto* b : { &down_, &up_, &mute_ }) b->setVisible (running_); // a lit Mute without the tuner would look as if the sound were off
        silent_ = 99; level_.snap (0.0f); if (other && onSwitch) onSwitch(); repaint();
    }
    template <typename Fn> void change (Fn&& fn) { o.rig.edit ([&] (mr::Engine& e) { auto s = e.globals(); fn (s); e.setGlobals (s); }); sync(); }

    RigEditor& o;
    Key power_ { "tuner" }, down_ { "ref-" }, up_ { "ref+" }, mute_ { "mute" };
    Rectangle<float> face_, refArea_;
    Spring needle_, level_;
    mr::TunerReading reading_;
    float reference_ = 440.0f, cents_ = 0.0f, hz_ = 0.0f;
    int note_ = 69, silent_ = 99;
    bool wanted_ = false, running_ = false;
};

// ==== scenes ==========================================================================
class SceneKey : public Component, public TooltipClient
{
public:
    SceneKey (RigEditor& e, int i) : o (e), index_ (i)
    {
        setName (ko ("Scene ") + String (i + 1));
        light_.stiffness = 900.0f; light_.damping = 60.0f;
    }
    String getTooltip() override
    {
        if (o.locked()) return name_ + "\n" + (stored_ ? "Click to recall this sound. The stage is locked, so it cannot be saved over" : "Nothing is saved here");
        return name_ + (stored_ ? ", " + String (on_) + (on_ == 1 ? ko (" effect on") : ko (" effects on")) : String()) + "\n" + (stored_ ? ko ("Click to recall this sound. Hold to save the current one. The pencil renames it") : usable_ ? String ("Saves what you hear now as " + getName()) : String ("Add an effect first. Then this key saves the sound"));
    }
    void tick()
    {
        const auto& s = o.state.scenes[(size_t) index_]; const bool stored = ! s.entries.empty(), active = stored && o.state.activeScene == index_, usable = ! o.state.blocks.empty();
        int on = 0; for (const auto& x : s.entries) on += x.enabled && o.block (x.block) != nullptr ? 1 : 0; // an effect may have been removed since
        const auto name = s.name.empty() || s.name == "Scene " + std::to_string (index_ + 1) ? getName() : ui::text (s.name);
        if (name != name_ || on != on_ || active != active_ || stored != stored_ || usable != usable_) { name_ = name; on_ = on; active_ = active; stored_ = stored; usable_ = usable; arrange(); repaint(); }
        if (held_ > 0.0)
        {
            const float before = progress_; progress_ = jlimit (0.0f, 1.0f, (float) ((now() - held_ - 0.2) / 0.6));
            if (before < 1.0f && progress_ >= 1.0f)
            {
                o.rig.edit ([this] (mr::Engine& e) { e.storeScene (index_); }); // it is the active one from now on
                letGo(); o.message (name_ + ko (" saved")); o.refresh();
            }
            repaint();
        }
        light_.target = active_ ? 1.0f : 0.0f; if (light_.moving()) { light_.step (kTick); repaint(); }
    }
    float wants() const { return wish_; }
    void limit (float z) { if (z != most_) { most_ = z; lay (z); repaint(); } }
    void resized() override { arrange(); }
    void paint (Graphics& g) override
    {
        const float v = jlimit (0.0f, 1.0f, light_.value); const auto a = getLocalBounds().toFloat(); const bool saving = progress_ > 0.0f;
        const auto rest = Colours::white.withAlpha ((stored_ ? 0.075f : 0.028f) + (down_ ? 0.06f : over_ ? 0.035f : 0.0f)), lit = theme::accent.darker (down_ ? 0.25f : over_ ? 0.08f : 0.0f), ink = theme::ink.interpolatedWith (theme::night, v);
        if (! stored_)
        {
            const auto frame = a.reduced (1.0f); const auto pale = usable_ ? theme::ink.withAlpha (over_ ? 1.0f : 0.80f) : theme::faint; if (over_ && usable_) theme::fill (g, frame, kKey, theme::field (true, down_)); g.setColour (Colours::white.withAlpha (over_ && usable_ ? 0.40f : 0.20f)); g.strokePath (theme::smooth (frame, kKey), PathStrokeType (1.4f));
            const float z = jlimit (16.0f, 34.0f, a.getWidth() * 0.16f); auto t = a.withSizeKeepingCentre (a.getWidth() - 20.0f, jmin (a.getHeight(), z + 66.0f)); const auto c = t.removeFromTop (z).getCentre(); g.setColour (pale); g.fillRoundedRectangle (Rectangle<float> (z, 2.6f).withCentre (c), 1.3f); g.fillRoundedRectangle (Rectangle<float> (2.6f, z).withCentre (c), 1.3f);
            t.removeFromTop (12.0f); fit (g, name_ == getName() ? String ("New scene") : name_, t.removeFromTop (24.0f), theme::heading(), pale, Justification::centred); g.setColour (theme::dim); g.setFont (theme::caption()); g.drawFittedText (usable_ ? "Saves what you hear now" : "Add an effect first", t.toNearestInt(), Justification::centredTop, 2, 0.9f); return;
        }
        const auto shape = theme::smooth (a, kKey); g.setColour (rest.interpolatedWith (lit, v)); g.fillPath (shape); theme::edged (g, a, kKey);
        if (saving) { Graphics::ScopedSaveState s (g); g.reduceClipRegion (shape); g.setColour (ink.withAlpha (0.30f)); g.fillRect (a.withWidth (a.getWidth() * progress_)); }

        write (g, String (index_ + 1), numberArea_, theme::display (figure_), ink.withAlpha (0.55f + 0.25f * v));
        if (turned_) { g.setColour (ink); g.fillEllipse (Rectangle<float> (9.0f, 9.0f).withCentre ({ numberArea_.getX() + GlyphArrangement::getStringWidth (theme::display (figure_), String (index_ + 1)) + 12.0f, numberArea_.getY() + 14.0f })); }      // changed since it was saved
        if (editor_ != nullptr) { theme::fill (g, field_, theme::fieldRadius, theme::night); return; }
        const float line = size_ * (size_ >= kNumber ? 1.12f : kGrow); auto text = text_.withTop (text_.getBottom() - line * (float) lines_.size() - (noted_ ? kNote : 0.0f));
        if (saving) { write (g, ko ("Saving"), text_.withTop (text_.getBottom() - kNote), theme::heading(), ink); return; }
        for (const auto& s : lines_) fit (g, s, text.removeFromTop (line), theme::strong (size_), stored_ ? ink : theme::dim);
        if (! over_ || down_ || o.locked()) return;
        const auto spot = pencil_; g.setColour (ink.withAlpha (overPencil_ ? 0.26f : 0.13f)); g.fillEllipse (spot);
        Path p; p.startNewSubPath (-5.0f, 5.0f); p.lineTo (-4.0f, 1.5f); p.lineTo (3.0f, -5.5f); p.lineTo (5.5f, -3.0f); p.lineTo (-1.5f, 4.0f); p.closeSubPath();
        g.setColour (ink); g.strokePath (p, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded), AffineTransform::translation (spot.getCentre()));
    }
    void mouseEnter (const MouseEvent&) override { over_ = true; repaint(); }
    void mouseExit (const MouseEvent&) override  { over_ = overPencil_ = false; repaint(); }
    void mouseMove (const MouseEvent& e) override { if (const bool p = pencil_.contains (e.position); p != overPencil_) { overPencil_ = p; repaint(); } }
    void mouseDown (const MouseEvent& e) override
    {
        if (editor_ != nullptr) { finish (true); return; }              // beside the text field: that only ends the typing
        if (o.locked()) { if (e.mods.isPopupMenu()) return; if (stored_) down_ = true; else o.message (getName() + " is empty"); repaint(); return; }      // recalled, but neither saved over nor renamed, however long it is held
        if (! stored_) { if (e.mods.isPopupMenu()) return; if (o.state.blocks.empty()) { o.message (ko ("There is nothing to save yet. Add an effect first")); return; } down_ = true; repaint(); return; }
        if (pencil_.contains (e.position) || e.mods.isPopupMenu()) { rename(); return; }
        down_ = true; held_ = now(); progress_ = 0.0f;
    }
    void mouseDrag (const MouseEvent& e) override { if (down_ && ! getLocalBounds().contains (e.getPosition())) letGo(); } // dragged away: neither recall nor save
    void mouseUp (const MouseEvent&) override
    {
        if (! down_) return;
        letGo();
        if (stored_) { o.toScene (index_); return; }
        // One press keeps what sounds now, and the name can be typed at once.
        o.toScene (index_, true); tick(); if (auto* p = dynamic_cast<Panel*> (getParentComponent())) p->tick(); rename();
    }

private:
    static constexpr float kNote = 24.0f;    // the line that says how to fill an empty key
    // The number above, the name at the foot. The keys share one size of lettering, so that they read as one row: the largest that suits all names.
    void arrange()
    {
        const auto a = getLocalBounds().toFloat(); if (a.isEmpty()) return;
        const float pad = a.getHeight() < 150.0f || a.getWidth() < 180.0f ? 12.0f : 16.0f; text_ = a.reduced (pad, pad - 4.0f); figure_ = a.getHeight() > 300.0f && a.getWidth() > 170.0f ? kBig : kNumber; numberArea_ = text_.removeFromTop (figure_ * 1.2f);
        pencil_ = Rectangle<float> (28.0f, 28.0f).withPosition (a.getRight() - 36.0f, 8.0f); field_ = a.reduced (8.0f).removeFromBottom ((float) theme::control); if (editor_ != nullptr) editor_->setBounds (field_.toNearestInt().reduced (6, 4));
        noted_ = ! stored_; unnamed_ = noted_ && name_ == getName(); wish_ = unnamed_ ? kBig : lay (kBig); lay (most_);
    }
    // At most two lines of large letters, three of small ones. Only the last resort divides a word: that reads better from afar than still smaller letters.
    float lay (float most)
    {
        lines_.clear(); size_ = 17.0f; if (unnamed_) return size_;   // the number has said it
        for (const bool chop : { false, true }) for (const float z : { kBig, kNumber, 24.0f, 17.0f }) if (z <= most && ! (chop && z > 17.0f)) for (const float squeeze : { 0.98f, 0.86f })
        {
            const int n = jmin (z > 24.0f ? 2 : 3, (int) ((text_.getHeight() - (noted_ ? kNote : 0.0f) + 2.0f) / (z * (z >= kNumber ? 1.12f : kGrow)))); if (n < 1) continue;
            if (auto l = wrap (name_, theme::strong (z), text_.getWidth() / squeeze, n, chop); ! l.isEmpty()) { lines_ = l; return size_ = z; }
        }
        lines_ = { name_ }; return size_; // cut with dots, the tooltip has it all
    }
    void letGo() { down_ = false; held_ = 0.0; progress_ = 0.0f; repaint(); }
    void rename()
    {
        editor_ = std::make_unique<TextEditor>(); editor_->setFont (theme::heading()); editor_->setInputRestrictions (24); editor_->setText (name_, false); editor_->setSelectAllWhenFocused (true);
        editor_->setIndents (4, 4); editor_->setBounds (field_.toNearestInt().reduced (6, 4)); addAndMakeVisible (*editor_);
        editor_->onReturnKey = [this] { finish (true); }; editor_->onFocusLost = [this] { finish (true); }; editor_->onEscapeKey = [this] { finish (false); };
        editor_->grabKeyboardFocus(); editor_->selectAll(); repaint();
    }
    void finish (bool keep)
    {
        const std::shared_ptr<TextEditor> old (std::move (editor_)); if (old == nullptr) return;
        const auto t = old->getText().trim(); old->setVisible (false); MessageManager::callAsync ([old] {}); // it may be calling this itself: it goes a moment later
        if (keep && t.isNotEmpty() && t != name_) { const auto s = t.toStdString(); o.rig.edit ([&] (mr::Engine& e) { e.nameScene (index_, s); }); o.refresh(); }
        repaint();
    }
    RigEditor& o; const int index_;
    Spring light_;
    Rectangle<float> pencil_, numberArea_, text_, field_; StringArray lines_; float size_ = 17.0f, wish_ = kBig, most_ = kBig; bool noted_ = true, unnamed_ = true, usable_ = true;
    std::unique_ptr<TextEditor> editor_; float figure_ = kNumber;
public:
    bool turned_ = false;                    // the active one is no longer what was saved in it
private:
    String name_ { getName() }; int on_ = -1; float progress_ = 0.0f; double held_ = 0.0;
    bool active_ = false, stored_ = false, over_ = false, overPencil_ = false, down_ = false;
};

// ==== macros ==========================================================================
class Macro : public Component, public TooltipClient
{
public:
    Macro (RigEditor& e, int i) : o (e), index_ (i)
    {
        setName (ko ("Macro ") + String (i + 1));
        for (auto* p : o.rig.getParameters()) if (p->getName (32) == "Macro " + String (i + 1)) param_ = p;
        turn_.stiffness = 300.0f; turn_.damping = 26.0f; if (param_ != nullptr) turn_.snap (at_ = param_->getValue());
    }
    String getTooltip() override
    {
        if (o.locked()) return "Locked. A pedal still moves it";
        if (! overText_) return ko ("Drag up or down. Hold Shift for fine steps. Double-click for zero");
        if (count_ == 0) return ko ("Click to choose what this knob controls");
        String t = ko ("Controls:"); for (const auto& b : mine()) t << "\n" << describe (o, b); return t + "\n" + ko ("Click to change");
    }
    void tick()
    {
        const auto all = mine(); const int n = (int) all.size(); String a, b;
        if (n > 0) { a = targetName (o, all[0]); b = n > 1 ? "+ " + String (n - 1) + ko (" more") : ownsBlock (all[0]) ? blockName (o, all[0].block) : String(); }
        const auto block = n == 1 && ownsBlock (all[0]) ? all[0].block : 0;
        if (n != count_ || a != what_ || b != where_ || block != block_) { count_ = n; what_ = a; where_ = b; block_ = block; arrange(); repaint(); }
        if (param_ != nullptr)
        {
            // Changed elsewhere, by a scene or by its own knob: this one follows, and goes on from there when it is touched.
            const float own = param_->getValue(), there = drag_ ? own : placeOf (all, own); elsewhere_ = there != own ? elsewhere_ + 1 : 0; // the effect answers a moment later
            turn_.target = at_ = elsewhere_ > 3 ? there : own;
        }
        if (turn_.moving()) { turn_.step (kTick); repaint(); }
    }
    void resized() override { arrange(); }
    // The names take the lines they need, and the page gives all six knobs the room that the longest one wants.
    float wants() const { return wants_; }
    void room (float h) { if (h != text_.getHeight()) { text_ = getLocalBounds().toFloat().removeFromBottom (h); repaint(); } }
    // The arc carries the value in blue and is empty while the knob moves nothing.
    void paint (Graphics& g) override
    {
        const auto a = getLocalBounds().toFloat().withTrimmedBottom (text_.getHeight() + 4.0f); const bool used = count_ > 0, live = drag_ || over_; const float v = jlimit (0.0f, 1.0f, turn_.value);
        const float r = jmin (a.getWidth() * 0.5f, a.getHeight() * 0.54f, 62.0f) - 3.0f, a0 = -2.36f, stand = a0 + v * 4.72f; const auto c = a.getCentre().translated (0.0f, r * 0.08f);
        theme::dial (g, c, r, v, 0.0f, o.locked() && used ? 0.6f : used || live ? 1.0f : 0.35f); ignoreUnused (stand);
        if (used || live) write (g, String (roundToInt (v * 100.0f)), Rectangle<float> (r * 1.5f, 22.0f).withCentre ({ c.x, c.y + r * 0.74f }), theme::heading(), theme::ink, Justification::centred);
        auto text = text_; if (overText_ && ! o.locked()) theme::fill (g, text, theme::fieldRadius, theme::field());
        text = text.reduced (4.0f, 4.0f);
        for (const auto& s : top_) fit (g, s, text.removeFromTop (kWhat), theme::heading(), used ? theme::ink : theme::faint, Justification::centred);
        if (used || ! o.locked()) for (const auto& s : under_) fit (g, s, text.removeFromTop (kWhere), theme::body(), theme::dim, Justification::centred);
    }
    void mouseEnter (const MouseEvent& e) override { mouseMove (e); }
    void mouseMove (const MouseEvent& e) override  { overText_ = text_.contains (e.position); over_ = ! overText_; repaint(); }
    void mouseExit (const MouseEvent&) override    { over_ = overText_ = false; repaint(); }
    void mouseDown (const MouseEvent& e) override
    {
        if (o.locked()) return;
        if (e.mods.isPopupMenu() || text_.contains (e.position)) { menu(); return; }
        if (param_ != nullptr) { drag_ = true; from_ = at_; last_ = e.position; param_->beginChangeGesture(); }
    }
    void mouseDrag (const MouseEvent& e) override // step by step, so that Shift may come and go on the way
    {
        if (! drag_) return;
        const auto d = e.position - last_; last_ = e.position;
        from_ = jlimit (0.0f, 1.0f, from_ + (d.x - d.y) * (e.mods.isShiftDown() ? 0.0012f : 0.006f)); turn (from_);
    }
    void mouseUp (const MouseEvent&) override     { if (drag_) { drag_ = false; elsewhere_ = 0; param_->endChangeGesture(); repaint(); } }
    void mouseDoubleClick (const MouseEvent& e) override { if (o.locked() || param_ == nullptr || e.mods.isPopupMenu() || text_.contains (e.position)) return; param_->beginChangeGesture(); turn (0.0f); param_->endChangeGesture(); }

private:
    static constexpr float kWhat = 22.0f, kWhere = 19.0f;    // from line to line: what is moved, in which effect
    void arrange()
    {
        const float w = (float) getWidth() - 8.0f; if (w < 20.0f) return;
        const bool used = count_ > 0; const auto f = theme::body(); top_ = fold (used ? what_ : getName(), theme::heading(), w, 2);
        const float most = jmax (50.0f, (float) getHeight() - 76.0f); // so much stays for the knob
        under_ = fold (! used ? ko ("Assign") : block_ != 0 ? nameFor (o, block_, f, w) : where_, f, w, jlimit (1, 2, (int) ((most - 8.0f - kWhat * (float) top_.size()) / kWhere)));
        wants_ = 8.0f + kWhat * (float) top_.size() + kWhere * (float) under_.size(); text_ = getLocalBounds().toFloat().removeFromBottom (jmax (wants_, text_.getHeight()));
    }
    std::vector<mr::Binding> mine() const { std::vector<mr::Binding> r; for (const auto& b : o.state.bindings) if (b.source == mr::Binding::Source::macro && b.sourceIndex == index_) r.push_back (b); return r; }
    // The plug-in's parameter moves, and at once what hangs on it, even if the parameter stood there already.
    void turn (float v) { param_->setValueNotifyingHost (v); at_ = v; elsewhere_ = 0; o.rig.edit ([&] (mr::Engine& e) { e.moveControl (mr::Binding::Source::macro, index_, v); }); }
    // Where the knob would have to stand for the value that the first thing it moves has now.
    float placeOf (const std::vector<mr::Binding>& all, float own) const
    {
        if (all.empty() || all[0].target != mr::Binding::Target::parameter || all[0].from == all[0].to) return own;
        const auto& b = all[0]; const auto* k = o.block (b.block); const auto* d = k != nullptr ? o.def (k->effectId) : nullptr;
        if (d != nullptr && b.param == mr::kOneMix) { const float is = o.mixOf (*k); return std::abs (is - (b.from + (b.to - b.from) * own)) < 0.0055f ? own : jlimit (0.0f, 1.0f, (is - b.from) / (b.to - b.from)); }
        if (d == nullptr || ! isPositiveAndBelow (b.param, (int) jmin (d->info.params.size(), k->values.size()))) return own;
        const auto& s = d->info.params[(size_t) b.param]; const double is = mr::engine::travelOf (s, k->values[(size_t) b.param]), would = b.from + (b.to - b.from) * own;
        const bool agrees = mr::engine::isDiscrete (s) ? std::round (mr::engine::valueAt (s, would)) == std::round (k->values[(size_t) b.param]) : std::abs (is - would) < 0.0055; // half a step of the plug-in's parameter
        return agrees ? own : (float) jlimit (0.0, 1.0, (is - b.from) / (b.to - b.from));
    }
    // The first thing brings its value along, so that nothing jumps. Another one starts where the knob stands.
    void assign (const mr::Binding& b)
    {
        const auto all = mine(); if (std::any_of (all.begin(), all.end(), [&] (const mr::Binding& x) { return same (x, b); })) { o.rig.edit ([&] (mr::Engine& e) { e.removeBinding (b); }); return; } // a ticked one goes
        if (param_ == nullptr) return;
        if (! all.empty() && at_ != param_->getValue()) { param_->beginChangeGesture(); turn (at_); param_->endChangeGesture(); }     // it has followed the effect
        o.rig.assignMacro (index_, b.block, b.param); at_ = param_->getValue(); elsewhere_ = 0;
        if (! all.empty()) o.message (targetName (o, b) + ko (" now follows ") + getName());
    }
    void menu()
    {
        PopupMenu m; auto list = std::make_shared<std::vector<Target>>(); const auto all = mine();
        std::vector<Target> ticked; for (const auto& b : all) if (b.target == mr::Binding::Target::parameter) ticked.push_back ({ b.block, b.param });
        m.addSectionHeader (getName() + ko (" controls")); addTargets (o, m, *list, 100, ticked);
        if (! all.empty()) { m.addSeparator(); m.addItem (2, ko ("Remove all")); }
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [safe = SafePointer<Macro> (this), list] (int pick)
        {
            if (safe == nullptr || pick == 0) return;
            const int i = safe->index_;
            if (pick == 2) safe->o.rig.edit ([i] (mr::Engine& e) { e.removeBindings (mr::Binding::Source::macro, i); });
            else if (isPositiveAndBelow (pick - 100, (int) list->size()))
            {
                mr::Binding b; b.source = mr::Binding::Source::macro; b.sourceIndex = i; b.block = (*list)[(size_t) (pick - 100)].block; b.param = (*list)[(size_t) (pick - 100)].param;
                safe->assign (b);
            }
            safe->o.refresh();
        });
    }
    RigEditor& o; const int index_;
    AudioProcessorParameter* param_ = nullptr;
    Spring turn_; Rectangle<float> text_; Point<float> last_;
    String what_, where_; StringArray top_, under_; float wants_ = 50.0f; mr::BlockId block_ = 0; int count_ = -1, elsewhere_ = 0; float from_ = 0.0f, at_ = 0.0f; bool drag_ = false, over_ = false, overText_ = false;
};

// ==== tempo ===========================================================================
class Tap : public Component, public TooltipClient
{
public:
    explicit Tap (RigEditor& e) : o (e) { setName (ko ("Tap tempo")); }
    String getTooltip() override { return host_ ? ko ("Your DAW sets the tempo. To tap it here, turn off Follow DAW tempo in Settings") : ko ("Tap here in time to set the tempo"); }
    int wants() const { return kSmall + theme::space::l + unitWidth() + 6 + 104; }   // room for 300.0
    void tick()
    {
        double own = 0.0; int beat = -1; bool runs = false;
        o.rig.edit ([&] (mr::Engine& e)
        {
            using D = mr::DrumMachine; auto& d = e.drums(); const auto s = d.status(); runs = s.running; own = e.state().bpm;
            if (s.running && startsGroup (d.mode() == D::Mode::metronome ? d.metronomeMeter() : d.meter (s.pattern >= 0 ? s.pattern : d.selectedPattern()), s.beat)) beat = s.bar * 32 + s.beat;
        });
        const double told = o.rig.hostTempo(), bpm = told > 0.0 ? told : own;                              // what is heard
        if (const bool daw = told > 0.0; daw != host_ || bpm != bpm_) { host_ = daw; bpm_ = bpm; repaint(); }

        // It lights up with the beats that can be heard, and rests when nothing plays.
        const float was = light_; light_ = beat >= 0 && beat != beat_ ? 1.0f : light_ < 0.02f ? 0.0f : light_ * 0.82f; if (beat >= 0 || ! runs) beat_ = beat; if (light_ != was) repaint();
    }
    void paint (Graphics& g) override
    {
        auto a = getLocalBounds().toFloat(); const auto key = a.removeFromRight ((float) kSmall); a.removeFromRight ((float) theme::space::l); Graphics::ScopedSaveState s (g);
        Key::draw (g, key, {}, false, over_ && ! host_, down_, light_); write (g, ko ("Tap"), key, theme::title(), theme::ink.withMultipliedAlpha (host_ ? 0.4f : 1.0f), Justification::centred); // faint while tapping has no effect
        const bool whole = std::abs (bpm_ - std::round (bpm_)) < 0.05; const auto number = whole ? String (roundToInt (bpm_)) : String (bpm_, 1);
        const auto unit = a.removeFromRight ((float) unitWidth()).withSizeKeepingCentre ((float) unitWidth(), 40.0f); a.removeFromRight (6.0f);
        if (host_) { write (g, "BPM", unit.withHeight (18.0f).translated (0.0f, 4.0f), theme::body(), theme::dim); write (g, ko ("from DAW"), unit.withTop (unit.getBottom() - 16.0f), theme::caption(), theme::dim); }
        else write (g, "BPM", unit.withTop (unit.getBottom() - 20.0f).translated (0.0f, 1.0f), theme::body(), theme::dim);
        light::dots (g, number, a.withSizeKeepingCentre (a.getWidth(), 36.0f), theme::ink, Justification::centredRight);
    }
    void mouseEnter (const MouseEvent&) override { over_ = true; repaint(); }
    void mouseExit (const MouseEvent&) override  { over_ = false; repaint(); }
    void mouseDown (const MouseEvent&) override
    {
        if (host_) { refuse(); return; }
        down_ = true;
        o.rig.edit ([] (mr::Engine& e) { e.tapTempo (now()); });
        o.refresh(); repaint();
    }
    void mouseUp (const MouseEvent&) override    { down_ = false; repaint(); }
private:
    int unitWidth() const { return host_ ? 58 : 32; }
    void refuse() { o.message (ko ("Your DAW sets the tempo. You can change that in Settings")); }
    // 6/8 counts two beats of three eighths, 7/8 the starts of its groups, 4/4 every quarter.
    static bool startsGroup (const mr::DrumMeter& m, int beat)
    {
        if (m.groups[0] == 0) return true;
        int at = 0; for (const int g : m.groups) { if (g == 0) break; if (at == beat) return true; at += g; }
        return false;
    }
    RigEditor& o; double bpm_ = 120.0; float light_ = 0.0f; int beat_ = -1; bool host_ = false, down_ = false, over_ = false;
};

// ==== MIDI ============================================================================
// A sheet at the right of the page, over it only while it is needed.
class Midi : public Component
{
public:
    explicit Midi (RigEditor& e) : o (e)
    {
        setName ("MIDI"); setWantsKeyboardFocus (true); for (auto* b : { &learn_, &done_ }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (*b); }
        addAndMakeVisible (view_); view_.setViewedComponent (&rows_, false); view_.setScrollBarsShown (true, false); view_.setScrollBarThickness (8);
        learn_.setButtonText (ko ("Assign")); learn_.setTooltip (ko ("Choose what to control, then move a pedal or knob on your MIDI controller"));
        learn_.onClick = [this] { if (o.rig.learning()) { o.rig.learnMidi (0, 0); tick(); } else menu(); };
        rows_.all.onClick = [this] { adopt(); };
        done_.setButtonText (ko ("Done")); theme::role (done_, theme::Role::bare); done_.onClick = [this] { close(); };
        meet_.setTitle ("Knobs wait for their value"); meet_.setWantsKeyboardFocus (false); addAndMakeVisible (meet_);
        meet_.setTooltip ("On: a knob moves nothing until it stands where the value is, so that nothing jumps after a change of scene. Off: the value jumps to the knob");
        meet_.onClick = [this] { const bool on = meet_.getToggleState(); o.rig.edit ([on] (mr::Engine& e) { auto g = e.globals(); g.takeover = on; e.setGlobals (g); }); if (standaloneApp().save) standaloneApp().save(); };
    }
    std::function<void()> onClose;
    void open()  { setVisible (true); arrange(); toFront (true); }
    void close() { left(); setVisible (false); if (onClose) onClose(); }
    void left() { if (mine_ && o.rig.learning()) { cancel ({}); tick(); } } // out of sight nothing would say that it waits
    void tick()
    {
        // What it waits for may be gone by now, or be another effect.
        if (asked_.block != 0 && waiting_) if (const auto* b = o.block (asked_.block); b == nullptr || b->effectId != effect_) cancel (ko ("That effect is gone. "));
        // First the pedals of the player, then what only this preset has, jobs for the stage in front.
        auto list = o.rig.pedals(); const auto stray = o.rig.onlyHere(); const int own = (int) list.size(), few = (int) stray.size(); const auto order = [&list] (size_t from) { std::stable_sort (list.begin() + (std::ptrdiff_t) from, list.end(), [] (const mr::Binding& a, const mr::Binding& b) { return std::tie (a.source, a.sourceIndex) < std::tie (b.source, b.sourceIndex); }); };
        order (0); list.insert (list.end(), stray.begin(), stray.end()); order ((size_t) own); const auto known = list; for (const auto& b : o.state.bindings) if (b.source != mr::Binding::Source::macro && b.source != mr::Binding::Source::knob && std::none_of (known.begin(), known.end(), [&] (const mr::Binding& x) { return same (x, b); })) list.push_back (b); order ((size_t) (own + few));
        const bool wait = o.rig.learning(); int fresh = -1;
        if (waiting_ && ! wait) for (int i = 0; i < (int) list.size(); ++i) if (std::none_of (rows_.items.begin(), rows_.items.end(), [&] (const mr::Binding& b) { return same (b, list[(size_t) i]); })) fresh = i;
        if (fresh >= 0 && ownsBlock (list[(size_t) fresh]) && o.block (list[(size_t) fresh].block) == nullptr) // asked for on another page, and the effect was removed since
        {
            const auto dead = list[(size_t) fresh]; o.rig.edit ([&] (mr::Engine& e) { e.removeBinding (dead); }); o.message (ko ("That effect is gone. MIDI assign cancelled")); o.refresh(); return;
        }
        if (fresh >= 0) o.message (miditargets::learned (o, list[(size_t) fresh]));
        if (const auto t = o.rig.pedalTrouble(); t.isNotEmpty()) o.message (t);
        String key; key << own << ',' << few << ',' << ui::text (o.state.name) << ';'; for (const auto& b : list) key << (int) b.source << ',' << b.sourceIndex << ',' << b.midiChannel << ',' << describe (o, b) << ',' << (int) b.block << ';';
        const auto [turned, meets] = o.rig.edit ([] (mr::Engine& e) { return std::pair (e.waiting(), e.globals().takeover); }); String idle; for (const auto& b : turned) idle << b.sourceIndex << ',' << b.midiChannel << ',' << (int) b.block << ',' << b.param << ';';
        if (idle != idle_) { idle_ = idle; rows_.waiting = turned; rows_.repaint(); } meet_.setToggleState (meets, dontSendNotification);
        if (key != seen_) { seen_ = key; rows_.own = own; rows_.few = few; rows_.set (*this, std::move (list)); arrange(); repaint(); if (fresh >= 0) view_.setViewPosition (0, jmax (0, (int) rows_.row (fresh).getY() - 40)); }
        if (wait != waiting_) { waiting_ = wait; if (! wait) { wanted_ = {}; asked_ = {}; mine_ = press_ = false; } learn_.setButtonText (wait ? ko ("Cancel") : ko ("Assign")); arrange(); repaint(); }
    }
    void resized() override { arrange(); }
    void paint (Graphics& g) override
    {
        const auto a = sheet_.toFloat(); g.fillAll (theme::panel.withAlpha (0.55f)); Path p = theme::smooth (a, theme::panelRadius);
        DropShadow (Colours::black.withAlpha (0.45f), 24, { 0, 8 }).drawForPath (g, p); g.setColour (theme::lift); g.fillPath (p);
        write (g, "Pedals", sheet_.reduced (theme::pad).removeFromTop (theme::control).toFloat(), theme::heading(), theme::ink);
        g.setColour (theme::dim); g.setFont (theme::body());
        if (waiting_)
        {
            theme::fill (g, note_.toFloat(), theme::fieldRadius, theme::onFill()); g.setColour (theme::onText);
            g.drawFittedText (ko (press_ ? "Press a pedal or a pad" : "Move a pedal or knob") + (wanted_.isEmpty() ? String() : ko (" for ") + wanted_), note_.reduced (12, 4), Justification::centredLeft, 2, 0.9f);
        }
        else if (rows_.items.empty()) g.drawFittedText (ko ("Nothing is assigned yet. Press Assign, choose what to control, then move a pedal or knob on your MIDI controller."), view_.getBounds(), Justification::topLeft, 4, 1.0f);
        write (g, "Knobs wait for their value", meetArea_, theme::body(), theme::ink);
    }
    void mouseDown (const MouseEvent& e) override { if (! sheet_.contains (e.getPosition())) close(); }
    bool keyPressed (const KeyPress& k) override  { if (k != KeyPress::escapeKey) return false; close(); return true; }

private:
    void adopt() { const int n = o.rig.adoptPedals(); o.refresh(); tick(); if (n > 0) o.message (n == 1 ? "This pedal works in every preset now" : "These " + String (n) + " pedals work in every preset now"); }
    void cancel (const String& why) { o.rig.learnMidi (0, 0); asked_ = {}; mine_ = false; o.message (why + ko ("MIDI assign cancelled")); }
    static String control (const mr::Binding& b)
    {
        using S = mr::Binding::Source; return b.source == S::midiCc ? "CC " + String (b.sourceIndex) : (b.source == S::expression ? ko ("Pedal ") : ko ("Switch ")) + String (b.sourceIndex + 1);
    }
    void menu()
    {
        PopupMenu m; auto list = std::make_shared<std::vector<mr::Binding>>(); miditargets::fill (o, m, *list, 100);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&learn_), [safe = SafePointer<Midi> (this), list] (int pick)
        {
            if (safe == nullptr || ! isPositiveAndBelow (pick - 100, (int) list->size())) return;
            const auto b = (*list)[(size_t) (pick - 100)]; const auto* k = safe->o.block (b.block); if (b.block != 0 && k == nullptr) return; // removed while the menu was open
            safe->wanted_ = describe (safe->o, b); safe->asked_ = { b.block, b.param }; safe->effect_ = k != nullptr ? k->effectId : std::string(); safe->mine_ = true; safe->press_ = miditargets::isPress (b); safe->o.rig.learnMidi (b); safe->tick();
        });
    }
    struct Rows : Component, TooltipClient
    {
        static constexpr float kTag = 84.0f, kCross = 36.0f, kWhat = 19.0f, kWhere = 16.0f, kHead = 26.0f, kAll = 26.0f + theme::controlSmall + theme::space::s;
        Rows() { all.setButtonText ("Use them in every preset"); all.setWantsKeyboardFocus (false); addChildComponent (all); }
        TextButton all { "adopt" }; int own = 0, few = 0; std::array<float, 2> heads { -1.0f, -1.0f };      // own: so many are the player's, few: so many behind them are for the stage and work only here. heads: where the two headings stand
        struct Line { StringArray what, where; float y = 0.0f, height = 48.0f; };
        std::vector<mr::Binding> items, waiting; std::vector<Line> lines; Midi* owner = nullptr;      // waiting: knobs that were moved and have not met their value yet
        bool waits (int i) const { return std::any_of (waiting.begin(), waiting.end(), [&] (const mr::Binding& b) { return same (b, items[(size_t) i]); }); } int over = -1, pressed = -1, line = -1; double gone = -10.0;
        void set (Midi& m, std::vector<mr::Binding> v) { owner = &m; items = std::move (v); lines.assign (items.size(), {}); over = pressed = line = -1; repaint(); }
        int lay (int width) // a line is as high as its names need; returns the height of all
        {
            const float w = (float) width - kTag - kCross; float y = 0.0f; const auto f = theme::caption(); heads = { -1.0f, -1.0f }; all.setVisible (few > 0); all.setButtonText (few == 1 ? "Use it in every preset" : "Use them in every preset");
            for (size_t i = 0; i < items.size(); ++i)
            {
                if (i == 0 && own > 0) { heads[0] = y; y += kHead; }
                if ((int) i == own) { if (own > 0) y += (float) theme::space::m; heads[1] = y; y += kHead; if (few > 0) { all.setBounds (0, (int) y + 26, width, theme::controlSmall); y += kAll; } }
                const auto& b = items[i]; auto& l = lines[i]; l.y = y; l.what = fold (targetName (owner->o, b), theme::body(), w, 2); l.where = ownsBlock (b) ? fold (nameFor (owner->o, b.block, f, w), f, w, 3) : StringArray();
                l.height = jmax (48.0f, 12.0f + kWhat * (float) l.what.size() + kWhere * (float) l.where.size()); y += l.height;
            }
            return (int) y;
        }
        Rectangle<float> row (int i) const { const auto& l = lines[(size_t) i]; return { 0.0f, l.y, (float) getWidth(), l.height }; }
        Rectangle<float> cross (int i) const { return row (i).removeFromRight (kCross); }
        String getTooltip() override
        {
            if (over >= 0) return ko ("Remove");
            if (! isPositiveAndBelow (line, (int) items.size()) || owner == nullptr) return {};
            const auto& b = items[(size_t) line]; if (waits (line)) return control (b) + " waits. Turn it until it stands where the value is"; return control (b) + (b.midiChannel > 0 ? ko (" on channel ") + String (b.midiChannel) : String()) + ko (" controls ") + describe (owner->o, b) + more (b);
        }
        // A DAW that has closed the window has closed the lists of presets with it.
        static String more (const mr::Binding& b) { return b.target != mr::Binding::Target::preset ? String() : String (". With songs in the set list it plays the ") + (b.param == 1 ? "next song" : "song before") + (RigProcessor::standalone() ? "" : ". Without songs it works only while this window is open"); }
        void headings (Graphics& g)
        {
            if (owner == nullptr) return; const auto line = [&] (float y, const String& t, const Font& f, Colour c) { fit (g, t, Rectangle<float> (0.0f, y, (float) getWidth(), 20.0f), f, c); };
            if (heads[0] >= 0.0f) line (heads[0], "In every preset", theme::caption(), theme::dim);
            if (heads[1] >= 0.0f) line (heads[1], "Only in " + ui::text (owner->o.state.name), theme::caption(), theme::dim);
            if (few > 0) line (heads[1] + kHead, few == 1 ? "1 pedal works only in this preset" : String (few) + " pedals work only in this preset", theme::body(), theme::ink);
        }
        void paint (Graphics& g) override
        {
            headings (g);
            for (int i = 0; i < (int) items.size(); ++i)
            {
                auto a = row (i); const auto x = cross (i); a.removeFromRight (kCross); auto tag = a.removeFromLeft (kTag).withTrimmedRight (8.0f); if (waits (i)) { tag = tag.withSizeKeepingCentre (tag.getWidth(), kWhat + kWhere); write (g, "waits", tag.removeFromBottom (kWhere), theme::caption(), theme::warn); } fit (g, control (items[(size_t) i]), tag, theme::bodyStrong(), theme::ink);
                const auto& l = lines[(size_t) i]; a = a.withSizeKeepingCentre (a.getWidth(), kWhat * (float) l.what.size() + kWhere * (float) l.where.size());
                for (const auto& s : l.what) fit (g, s, a.removeFromTop (kWhat), theme::body(), theme::ink);
                for (const auto& s : l.where) fit (g, s, a.removeFromTop (kWhere), theme::caption(), theme::dim);
                if (over == i) { g.setColour (theme::field (true)); g.fillEllipse (Rectangle<float> (28.0f, 28.0f).withCentre (x.getCentre())); }
                Path p; p.startNewSubPath (-4.0f, -4.0f); p.lineTo (4.0f, 4.0f); p.startNewSubPath (4.0f, -4.0f); p.lineTo (-4.0f, 4.0f);
                g.setColour (over == i ? theme::ink : theme::faint); g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded), AffineTransform::translation (x.getCentre()));
            }
        }
        int crossAt (Point<float> p) const { for (int i = 0; i < (int) items.size(); ++i) if (cross (i).contains (p)) return i; return -1; }
        void mouseMove (const MouseEvent& e) override { line = -1; for (int i = 0; i < (int) items.size(); ++i) if (row (i).contains (e.position)) line = i; if (const int i = crossAt (e.position); i != over) { over = i; repaint(); } }
        void mouseExit (const MouseEvent&) override   { over = line = -1; repaint(); }
        // After a line was removed the next one lies under the pointer: a double click must not take that as well.
        void mouseDown (const MouseEvent& e) override { pressed = now() - gone < 0.001 * doubleClickTime() ? -1 : crossAt (e.position); }
        // JUCE takes 400 ms for everybody. Windows knows what its owner has chosen, and other systems allow about 500 ms.
        static int doubleClickTime()
        {
           #if JUCE_WINDOWS
            return jmax (MouseEvent::getDoubleClickTimeout(), (int) GetDoubleClickTime());
           #else
            return jmax (MouseEvent::getDoubleClickTimeout(), 500);
           #endif
        }
        void mouseUp (const MouseEvent& e) override
        {
            const int i = crossAt (e.position); if (i < 0 || i != std::exchange (pressed, -1) || owner == nullptr) return; // pressed and let go on the same one
            const auto b = items[(size_t) i]; gone = now(); miditargets::forget (owner->o, { b });
        }
    };
    // As high as the list needs, and never higher than the page.
    void arrange()
    {
        if (getWidth() < 100) return;
        constexpr int head = theme::control + theme::space::m, foot = theme::space::l + theme::control + theme::space::m + theme::controlSmall; const int wide = jmin (400, getWidth()) - 2 * theme::pad, more = waiting_ ? 44 + theme::space::m : 0;
        const int room = getHeight() - 2 * theme::pad - head - foot - more; int w = wide, h = rows_.lay (w); if (h > room) h = rows_.lay (w -= 12); // 12 for the scroll bar
        const int list = jlimit (rows_.items.empty() && ! waiting_ ? 76 : 0, jmax (76, room), h); sheet_ = getLocalBounds().removeFromRight (wide + 2 * theme::pad).withHeight (2 * theme::pad + head + more + list + foot);
        auto a = sheet_.reduced (theme::pad); done_.setBounds (a.removeFromTop (theme::control).removeFromRight (64)); a.removeFromTop (theme::space::m); learn_.setBounds (a.removeFromBottom (theme::control)); a.removeFromBottom (theme::space::m); { auto line = a.removeFromBottom (theme::controlSmall); meet_.setBounds (line.removeFromRight (42).withSizeKeepingCentre (42, 24)); meetArea_ = line.toFloat(); } a.removeFromBottom (theme::space::l);
        note_ = a.removeFromTop (waiting_ ? 44 : 0); if (waiting_) a.removeFromTop (theme::space::m); view_.setBounds (a); rows_.setSize (w, h); rows_.repaint();
    }
    RigEditor& o; TextButton learn_ { "learn" }, done_ { "done" }; Rows rows_; Viewport view_; Rectangle<int> note_, sheet_; String seen_ { "?" }, wanted_; Target asked_ { 0, 0 }; std::string effect_; bool waiting_ = false, mine_ = false, press_ = false;      // mine_: asked for here, press_: for something that is pressed
    ToggleButton meet_; Rectangle<float> meetArea_; String idle_;
};

// ==== the set list ====================================================================
// Which song this is, what to remember in it and what comes next, between the keys for back and on.
class SetStrip : public Component
{
public:
    static constexpr int kHeight = 72;
    explicit SetStrip (RigEditor& e) : o (e), set_ (setlist::playerFor (e.rig))
    {
        setName ("Songs"); for (auto* b : { &back_, &on_ }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (*b); } back_.setButtonText ("Back"); on_.setButtonText ("Next");
        back_.setTooltip ("The song before. Page Up does the same"); on_.setTooltip ("The next song. Page Down does the same"); back_.onClick = [this] { set_->previous(); tell(); }; on_.onClick = [this] { set_->next(); tell(); };
    }
    bool used() const { return ! set_->list().songs.empty(); }
    void tick() { set_->tick(); tell(); if (seen_ != set_->revision()) { seen_ = set_->revision(); back_.setEnabled (set_->song (set_->list().at - 1) != nullptr); on_.setEnabled (set_->song (set_->list().at + 1) != nullptr); repaint(); } }
    void resized() override { auto a = getLocalBounds(); back_.setBounds (a.removeFromLeft (kSmall)); on_.setBounds (a.removeFromRight (kSmall)); text_ = a.reduced (theme::space::l, 4).toFloat(); }
    void paint (Graphics& g) override
    {
        const auto& l = set_->list(); const auto* s = set_->now(); const auto* n = set_->song (l.at + 1); auto a = text_, right = a.removeFromRight (a.getWidth() * 0.36f); a.removeFromRight (theme::space::l);
        const auto notes = s != nullptr ? s->notes : String(); auto top = notes.isEmpty() ? a : a.removeFromTop (36.0f);
        fit (g, s != nullptr ? String (l.at + 1) + "  " + s->title : String ("Press Next to begin"), top, theme::title(), theme::ink); if (notes.isNotEmpty()) fit (g, notes, a, theme::heading(), theme::ink.withAlpha (0.8f));
        const auto why = set_->trouble(); auto head = right.removeFromTop (28.0f);
        write (g, n == nullptr ? "Last song" : why.isNotEmpty() ? "Next song has a problem" : "Next, ready", head, theme::body(), why.isNotEmpty() ? theme::alarm : theme::dim, Justification::centredRight);
        if (n != nullptr) fit (g, why.isNotEmpty() ? why : n->title, right, theme::heading(), theme::ink.withAlpha (0.8f), Justification::centredRight);
    }
private:
    void tell() { if (const auto t = set_->said(); t.isNotEmpty()) o.message (t); if (const auto n = o.rig.edit ([] (mr::Engine& e) { return e.rigNumber(); }); n != rig_) { rig_ = n; o.refresh(); } }
    RigEditor& o; std::shared_ptr<setlist::Player> set_; Key back_ { "back" }, on_ { "next" }; Rectangle<float> text_; uint32 seen_ = 0; uint64_t rig_ = 0;
};

// ==== the lock ========================================================================
// One press locks the stage: only another preset, song or scene, tapping, the tuner and the master work. To leave it the
// key has to be held for a second, which no sleeve and no falling pick does.
class LockKey : public Component, public SettableTooltipClient
{
public:
    static constexpr double kHold = 1.0; static constexpr int kWide = 168;
    explicit LockKey (RigEditor& e) : o (e) { setName ("Lock"); setTitle ("Lock the stage"); setTooltip ("Locks everything but presets, songs, scenes, Tap, the tuner, the master and the line at the foot. Nothing can be saved over by accident"); }
    std::function<void()> onChange;
    void tick()
    {
        if (held_ <= 0.0) return; part_ = jlimit (0.0f, 1.0f, (float) ((now() - held_) / kHold)); if (part_ >= 1.0f) { stop(); o.lock (false); if (onChange) onChange(); } repaint();
    }
    void mouseEnter (const MouseEvent&) override { over_ = true; repaint(); }
    void mouseExit (const MouseEvent&) override  { over_ = false; repaint(); }
    void mouseDown (const MouseEvent& e) override { if (e.mods.isPopupMenu()) return; down_ = true; if (o.locked()) held_ = now(); repaint(); }
    void mouseDrag (const MouseEvent& e) override { if (down_ && ! getLocalBounds().contains (e.getPosition())) stop(); }
    void mouseUp (const MouseEvent&) override
    {
        if (! std::exchange (down_, false)) return; if (o.locked()) { const bool early = held_ > 0.0; stop(); if (early) o.message ("Hold it for a second to unlock"); return; } o.lock (true); if (onChange) onChange();
    }
    void paint (Graphics& g) override
    {
        const auto a = getLocalBounds().toFloat(); const bool on = o.locked(); const float r = on ? kKey : a.getHeight() * 0.5f; const auto shape = theme::smooth (a, r); g.setColour (on ? theme::accent.darker (over_ ? 0.08f : 0.0f) : theme::field (over_, down_)); g.fillPath (shape);
        if (part_ > 0.0f) { Graphics::ScopedSaveState s (g); g.reduceClipRegion (shape); g.setColour (theme::night.withAlpha (0.26f)); g.fillRect (a.withWidth (a.getWidth() * part_)); }
        const auto ink = on ? theme::night : theme::ink; const auto f = on ? theme::heading() : theme::body(); const String t = on ? "Hold to unlock" : "Lock"; const float w = GlyphArrangement::getStringWidth (f, t), k = on ? 1.25f : 1.0f; const Point<float> c (a.getCentreX() - w * 0.5f - 4.0f * k, a.getCentreY());
        Path bow; bow.addCentredArc (c.x, c.y - 2.0f * k, 3.3f * k, 4.2f * k, 0.0f, -MathConstants<float>::halfPi, MathConstants<float>::halfPi, true); g.setColour (ink); g.strokePath (bow, PathStrokeType (1.6f * k)); g.fillRoundedRectangle (Rectangle<float> (11.0f * k, 8.0f * k).withCentre ({ c.x, c.y + 2.0f * k }), 1.8f);
        write (g, t, a.withLeft (c.x + 10.0f * k), f, ink);
    }
private:
    void stop() { held_ = 0.0; part_ = 0.0f; down_ = false; repaint(); }
    RigEditor& o; double held_ = 0.0; float part_ = 0.0f; bool over_ = false, down_ = false;
};

// ==== single effects ==================================================================
// The effects of the rig in the order of the signal, each a key that switches it. Cabinets and helpers are left out: nobody steps on them.
class EffectKeys : public Component, public TooltipClient
{
public:
    static constexpr int kHigh = 44; static constexpr float kMore = 40.0f;
    explicit EffectKeys (RigEditor& e) : o (e) { setName ("Effects"); setTitle ("Effects on or off"); }
    void tick()
    {
        std::vector<Key> now; for (const auto& b : o.state.blocks) { const auto f = theme::familyOf (b.effectId); const auto* d = o.def (b.effectId); if (d == nullptr || f == "cab" || f == "utility") continue; now.push_back ({ b.id, ::nameOf (d->info).model, b.enabled, b.cell.row * 100 + b.cell.column, light::colour (device::Reaction::readsOf (d->info).hue, 1.0f), {} }); }
        std::stable_sort (now.begin(), now.end(), [] (auto& a, auto& b) { return a.order < b.order; }); if (now.size() == keys_.size() && std::equal (now.begin(), now.end(), keys_.begin(), [] (auto& a, auto& b) { return a.id == b.id && a.name == b.name && a.on == b.on; })) return; keys_ = std::move (now); lay(); repaint();
    }
    bool any() const { return ! keys_.empty(); }
    void resized() override { lay(); }
    String getTooltip() override { return isPositiveAndBelow (over_, (int) keys_.size()) ? keys_[(size_t) over_].name + (keys_[(size_t) over_].on ? ". Press to switch it off" : ". Press to switch it on") : String(); }
    void paint (Graphics& g) override
    {
        for (int i = 0; i < (int) keys_.size(); ++i)
        {
            const auto& k = keys_[(size_t) i]; if (! shown (i)) continue; const auto a = k.area; theme::fill (g, a, kKey, theme::field (i == over_, i == down_)); if (k.on) { g.setColour (k.colour.withAlpha (0.30f)); g.fillPath (theme::smooth (a, kKey)); } theme::edged (g, a, kKey);
            const auto lamp = Rectangle<float> (9.0f, 9.0f).withCentre ({ a.getX() + 17.0f, a.getCentreY() }); g.setColour (k.on ? theme::ink : theme::faint); if (k.on) g.fillEllipse (lamp); else g.drawEllipse (lamp.reduced (0.7f), 1.4f); fit (g, k.name, a.withTrimmedLeft (30.0f).withTrimmedRight (10.0f), k.on ? theme::bodyStrong() : theme::body(), k.on ? theme::ink : theme::dim);
        }
        if (most_ > 0.0f) { const auto a = more(); const auto c = a.getCentre(); const float s = from_ >= most_ - 1.0f ? -1.0f : 1.0f; theme::fill (g, a, kKey, theme::field()); Path p; p.startNewSubPath (c.x - 3.0f * s, c.y - 6.0f); p.lineTo (c.x + 3.0f * s, c.y); p.lineTo (c.x - 3.0f * s, c.y + 6.0f); g.setColour (theme::ink); g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded)); }
    }
    void mouseMove (const MouseEvent& e) override { if (const int i = at (e.position); i != over_) { over_ = i; repaint(); } }
    void mouseExit (const MouseEvent&) override { over_ = -1; repaint(); }
    void mouseDown (const MouseEvent& e) override { if (most_ > 0.0f && more().contains (e.position)) { from_ = from_ >= most_ - 1.0f ? 0.0f : jmin (most_, from_ + ((float) getWidth() - kMore) * 0.7f); lay(); repaint(); return; } down_ = at (e.position); repaint(); }
    void mouseUp (const MouseEvent& e) override { const int i = std::exchange (down_, -1); repaint(); if (i < 0 || i != at (e.position)) return; const auto id = keys_[(size_t) i].id; const bool on = ! keys_[(size_t) i].on; o.rig.edit ([&] (mr::Engine& x) { x.setEnabled (id, on); }); o.refresh(); tick(); }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override { if (most_ <= 0.0f) return; from_ = jlimit (0.0f, most_, from_ - (std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * 240.0f); lay(); repaint(); }

private:
    struct Key { mr::BlockId id; String name; bool on; int order; Colour colour; Rectangle<float> area; };
    // Each as wide as its name. What has no room comes with the wheel or with the key at the end.
    void lay()
    {
        constexpr float gap = 8.0f; float all = 0.0f; std::vector<float> wide; for (const auto& k : keys_) { wide.push_back (jmax (84.0f, GlyphArrangement::getStringWidth (theme::bodyStrong(), k.name) + 46.0f)); all += wide.back() + gap; } all -= gap; const float room = (float) getWidth() - (all > (float) getWidth() ? kMore + gap : 0.0f);
        most_ = jmax (0.0f, all - room); from_ = jlimit (0.0f, most_, from_); float x = -from_; for (size_t i = 0; i < keys_.size(); ++i) { keys_[i].area = { x, 0.0f, wide[i], (float) getHeight() }; x += wide[i] + gap; }
    }
    int at (Point<float> p) const { for (int i = 0; i < (int) keys_.size(); ++i) if (shown (i) && keys_[(size_t) i].area.contains (p)) return i; return -1; }
    Rectangle<float> more() const { return { (float) getWidth() - kMore, 0.0f, kMore, (float) getHeight() }; }
    bool shown (int i) const { const auto& a = keys_[(size_t) i].area; return a.getX() > -1.0f && a.getRight() < (most_ > 0.0f ? more().getX() : (float) getWidth()) + 1.0f; }      // whole or not at all
    RigEditor& o; std::vector<Key> keys_; int over_ = -1, down_ = -1; float from_ = 0.0f, most_ = 0.0f;
};

// ==== the page ========================================================================
class StagePanel : public Panel
{
public:
    explicit StagePanel (RigEditor& e) : o (e), tuner_ (e), tap_ (e), midi_ (e), songs_ (e), lock_ (e), effects_ (e)
    {
        addAndMakeVisible (lock_); lock_.onChange = [this] { wasLocked_ = o.locked(); midi_.setVisible (false); midi_.left(); sheet_->setVisible (false); assign_.setVisible (! o.locked()); list_.setVisible (! o.locked()); resized(); grabKeyboardFocus(); };
        setWantsKeyboardFocus (true); // a click beside a text field ends the typing
        for (int i = 0; i < mr::kNumScenes; ++i) { scenes_.push_back (std::make_unique<SceneKey> (e, i)); addAndMakeVisible (*scenes_.back()); }
        for (int i = 0; i < 6; ++i) { macros_.push_back (std::make_unique<Macro> (e, i)); addAndMakeVisible (*macros_.back()); }
        addChildComponent (effects_); addAndMakeVisible (tap_); addAndMakeVisible (tuner_); addAndMakeVisible (assign_); addChildComponent (midi_); tuner_.onSwitch = [this] { resized(); };
        assign_.setButtonText ("Pedals"); assign_.setWantsKeyboardFocus (false); assign_.setTooltip ("What your MIDI pedals and controllers do, in every preset or only in this one");
        assign_.onClick = [this] { midi_.open(); }; midi_.onClose = [this] { grabKeyboardFocus(); };
        addChildComponent (songs_); addAndMakeVisible (list_); list_.setWantsKeyboardFocus (false); list_.setButtonText ("Set list"); list_.setTooltip ("The songs you play, in their order");
        sheet_ = makeSetListPanel (e, [this] { sheet_->setVisible (false); grabKeyboardFocus(); }); addChildComponent (*sheet_); list_.onClick = [this] { sheet_->open(); };
    }
    void visibilityChanged() override { if (! isVisible()) { tuner_.left(); midi_.setVisible (false); midi_.left(); sheet_->setVisible (false); } }
    bool keyPressed (const KeyPress& k) override { return setlist::key (o.rig, k); }
    void sync() override { tuner_.sync(); tick(); }
    void tick() override
    {
        songs_.tick(); if (sheet_->isVisible()) sheet_->tick(); if (songs_.used() != songs_.isVisible()) { songs_.setVisible (songs_.used()); resized(); }
        tuner_.tick(); tap_.tick(); midi_.tick(); lock_.tick(); for (auto& s : scenes_) s->tick(); for (auto& m : macros_) m->tick(); level(); if (tap_.getWidth() != tap_.wants()) resized();
        if (const auto n = ui::text (o.state.name); n != name_) { name_ = n; repaint (title_.toNearestInt()); }
        if (o.locked() != wasLocked_) lock_.onChange();      // from elsewhere
        effects_.tick(); if (const int c = o.cover(); c != shows_) { shows_ = c; resized(); } if (inSight() != seen_ || effects_.isVisible() != (effects_.any() && ! o.locked() && roomFor_)) resized();
        if (++looks_ % 6 == 0) { const bool turned = o.rig.edit ([] (mr::Engine& e) { return e.sceneAltered(); }); for (int i = 0; i < mr::kNumScenes; ++i) if (const bool on = turned && o.state.activeScene == i; on != scenes_[(size_t) i]->turned_) { scenes_[(size_t) i]->turned_ = on; scenes_[(size_t) i]->repaint(); } }
    }
    void resized() override
    {
        // A large window gives the page more air, not longer ways.
        using namespace theme; auto a = getLocalBounds(); a = a.withSizeKeepingCentre (jmin (1800, a.getWidth()), jmin (1100, a.getHeight())); midi_.setBounds (getLocalBounds()); sheet_->setBounds (getLocalBounds()); const int h = a.getHeight();
        auto side = a; auto head = a.removeFromTop (kHead); a.removeFromTop (space::xl);
        head.removeFromRight (kSmall + space::m); tap_.setBounds (head.removeFromRight (tap_.wants())); head.removeFromRight (space::m); assign_.setBounds (head.removeFromRight (64).withSizeKeepingCentre (64, control)); head.removeFromRight (space::s); list_.setBounds (head.removeFromRight (80).withSizeKeepingCentre (80, control)); head.removeFromRight (space::s); lock_.setBounds (head.removeFromRight (72).withSizeKeepingCentre (72, control)); if (o.locked()) lock_.setBounds (Rectangle<int> (assign_.getRight() - LockKey::kWide, head.getY(), LockKey::kWide, kHead)); head.removeFromRight (space::l); title_ = head.toFloat();
        if (songs_.isVisible()) { songs_.setBounds (a.removeFromBottom (SetStrip::kHeight)); a.removeFromBottom (space::l); }      // at the foot, where a hand finds it, and the tuner keeps its side
        auto knobs = a.removeFromBottom (jlimit (150, 220, h * 27 / 100)); a.removeFromBottom (space::xl);
        for (int i = 0; i < 6; ++i) macros_[(size_t) i]->setBounds (knobs.getX() + knobs.getWidth() * i / 6, knobs.getY(), knobs.getWidth() / 6, knobs.getHeight());
        // Between the scenes and the knobs, where the page is high enough; on a locked stage nothing is switched by hand.
        roomFor_ = a.getHeight() >= 220; effects_.setVisible (effects_.any() && ! o.locked() && roomFor_); if (effects_.isVisible()) { effects_.setBounds (a.removeFromBottom (EffectKeys::kHigh)); a.removeFromBottom (space::m); }
        side.setBottom (a.getBottom()); if (tuner_.on()) a.removeFromRight (jlimit (300, 500, a.getWidth() * 32 / 100) + space::xl);
        tuner_.setBounds (tuner_.on() ? side.withLeft (a.getRight() + space::xl) : side.removeFromTop (kHead).removeFromRight (kSmall));
        // The cover of the preset at the left, as on a record, then the scenes that exist and one key for the next: one row up to four, then two.
        cover_ = {}; if (shows_ >= 0 && ! tuner_.on() && a.getHeight() >= 160 && a.getWidth() >= 700) { const auto room = a.toFloat().withWidth (jmin ((float) a.getWidth() * 0.30f, (float) a.getHeight() * 1.1f)); cover_ = brand::posterIn (shows_, room); cover_ = cover_.withPosition (room.getPosition()); a.removeFromLeft (roundToInt (cover_.getWidth()) + space::xl); }
        seen_ = inSight(); std::vector<SceneKey*> there; for (int i = 0; i < mr::kNumScenes; ++i) { const bool on = (seen_ & (1 << i)) != 0; scenes_[(size_t) i]->setVisible (on); if (on) there.push_back (scenes_[(size_t) i].get()); else scenes_[(size_t) i]->setBounds ({}); }
        const int n = (int) there.size(), across = n <= 4 ? jmax (1, n) : n <= 6 ? 3 : 4, down = n <= 4 ? 1 : 2; constexpr int gap = space::m;
        for (int i = 0; i < n; ++i)
        {
            // A single one does not grow over the whole page.
            const int whole = n == 1 ? jmin (a.getWidth(), 420) : a.getWidth(), c = i % across, r = i / across; const auto x = [&] (int k) { return a.getX() + (whole + gap) * k / across; }; const auto y = [&] (int k) { return a.getY() + (a.getHeight() + gap) * k / down; };
            there[(size_t) i]->setBounds (x (c), y (r), x (c + 1) - x (c) - gap, y (r + 1) - y (r) - gap);
        }
        level(); repaint();
    }
    void paint (Graphics& g) override
    {
        if (! cover_.isEmpty()) brand::drawCover (g, shows_, cover_, theme::cardRadius);
        // The name in one large line; one that is too long for that takes two.
        const auto big = theme::display (44.0f); if (GlyphArrangement::getStringWidth (big, name_) * 0.84f <= title_.getWidth()) { fit (g, name_, title_, big, theme::ink); return; }
        const auto lines = fold (name_, theme::title(), title_.getWidth(), 2); auto a = title_.withSizeKeepingCentre (title_.getWidth(), 31.0f * (float) lines.size()); for (const auto& s : lines) fit (g, s, a.removeFromTop (31.0f), theme::title(), theme::ink);
    }

private:
    // One bit for every scene that has a key: those that are saved, and the first that is not, unless the stage is locked.
    int inSight() const { int bits = 0, free = -1; for (int i = 0; i < mr::kNumScenes; ++i) if (! o.state.scenes[(size_t) i].entries.empty()) bits |= 1 << i; else if (free < 0) free = i; return free >= 0 && ! o.locked() ? bits | (1 << free) : bits; }
    // The knobs stand in one line, and the names of the scenes have one size.
    void level()
    {
        float h = 0.0f, z = kBig; for (auto& m : macros_) h = jmax (h, m->wants()); for (auto& m : macros_) m->room (h);
        for (auto& s : scenes_) if (s->isVisible()) z = jmin (z, s->wants()); for (auto& s : scenes_) s->limit (z);
    }
    RigEditor& o; Tuner tuner_; Tap tap_; Midi midi_; SetStrip songs_; LockKey lock_; EffectKeys effects_; bool wasLocked_ = false, roomFor_ = true; std::unique_ptr<Panel> sheet_; TextButton assign_ { "midi" }, list_ { "set list" };
    std::vector<std::unique_ptr<SceneKey>> scenes_;
    std::vector<std::unique_ptr<Macro>> macros_;
    Rectangle<float> title_, cover_; String name_; int shows_ = -1, seen_ = -1, looks_ = 0;
};
} // namespace

std::unique_ptr<Panel> makeStagePanel (RigEditor& e) { return std::make_unique<StagePanel> (e); }
