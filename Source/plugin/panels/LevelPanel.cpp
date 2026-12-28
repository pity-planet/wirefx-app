// The level: a strip below the top of the window, on every page, opened by a press on the meters. At the left how hard is
// played and where hard notes belong, in one sentence, beside it the gain and a key that sets it from the playing. At
// the right what goes out, and at the end what else has to do with the meters. It changes the input, never the rig.
#include "../Light.h"
#include "../PlayedLevel.h"
#include "../PluginEditor.h"
#include "ComparePanel.h"

using namespace juce;

namespace
{
// A small dial with its name and its number beside it.
struct SmallDial : device::Turn
{
    SmallDial() { setSliderStyle (Slider::RotaryVerticalDrag); setTextBoxStyle (Slider::NoTextBox, false, 0, 0); setTextValueSuffix (" dB"); }
    Rectangle<float> number() const override { return getLocalBounds().toFloat().withTrimmedLeft (42.0f).withTrimmedTop ((float) getHeight() * 0.5f); }
    void paint (Graphics& g) override
    {
        auto a = getLocalBounds().toFloat(); const auto d = a.removeFromLeft (36.0f); a.removeFromLeft (6.0f); const float mid = a.getCentreY(), on = isEnabled() ? 1.0f : 0.4f;
        theme::dial (g, d.getCentre(), 17.0f, (float) valueToProportionOfLength (getValue()), (float) valueToProportionOfLength (0.0), on); if (hasKeyboardFocus (true)) theme::keysHere (g, getLocalBounds().toFloat().expanded (0.0f, 0.5f), theme::fieldRadius);
        theme::write (g, getName(), a.withTop (mid - 17.0f).withHeight (16.0f), theme::caption(), isMouseOverOrDragging() || hasKeyboardFocus (true) ? theme::ink : theme::dim.withMultipliedAlpha (on)); if (! typing()) theme::write (g, getTextFromValue (getValue()), a.withTop (mid).withHeight (18.0f), theme::bodyStrong(), theme::ink.withMultipliedAlpha (on));
    }
};

class LevelPanel : public Panel
{
public:
    explicit LevelPanel (RigEditor& o) : owner_ (o)
    {
        setTitle ("Level"); const auto keys = std::initializer_list<TextButton*> { &set_, &other_, &path_, &cpu_, &motion_, &close_ }; for (auto* b : keys) { b->setMouseClickGrabsKeyboardFocus (false); addAndMakeVisible (*b); }
        gain_.setName ("Gain"); gain_.setTitle ("Input gain"); gain_.setRange (-howhard::kReach, howhard::kReach, 0.1); gain_.setDoubleClickReturnValue (true, 0.0); gain_.range = "-24 to 24"; gain_.setTooltip ("How loud you come in, in front of all effects. It stays the same when you change presets");
        master_.setName ("Master"); master_.setTitle ("Output level"); master_.setRange (-40.0, 12.0, 0.1); master_.setDoubleClickReturnValue (true, 0.0); master_.range = "-40 to 12"; master_.setTooltip ("How loud everything goes out. The same as at the top of the window");
        gain_.onValueChange = [this] { owner_.setGain (voice_, (float) gain_.getValue()); unsaved_ = 15; }; master_.onValueChange = [this] { owner_.rig.edit ([this] (mr::Engine& e) { auto g = e.globals(); g.outputGainDb = (float) master_.getValue(); e.setGlobals (g); }); owner_.masterChanged(); unsaved_ = 15; }; addAndMakeVisible (gain_); addAndMakeVisible (master_);
        theme::role (set_, theme::Role::primary); set_.setButtonText (kSet); set_.setTooltip ("Play as hard as you ever do. The gain is then set so that pedals and amps answer your touch as the real ones do"); set_.onClick = [this] { if (measure_.on()) { measure_.stop(); tick(); } else begin(); };
        theme::role (other_, theme::Role::bare); other_.setTooltip ("Both are plugged in. Each has a level of its own"); other_.onClick = [this] { voice_ = ! voice_; measure_.stop(); follow(); resized(); repaint(); };
        path_.setButtonText ("No sound?"); path_.setTooltip ("Follows the signal and says where it ends"); path_.onClick = [this] { shut (false); owner_.showPath (true); };
        cpu_.setButtonText ("CPU meter"); cpu_.setTooltip ("Shows the load of the processor beside the meters"); cpu_.onClick = [this] { owner_.switchCpu(); follow(); }; motion_.setButtonText ("Less motion"); motion_.setTooltip ("The light stands still, and the window is drawn a quarter as often. Saves CPU"); motion_.onClick = [this] { owner_.switchMotion(); follow(); };
        close_.setButtonText ("Close"); close_.onClick = [this] { shut (true); }; int order = 0; for (auto* c : std::initializer_list<Component*> { &other_, &gain_, &set_, &master_, &path_, &cpu_, &motion_, &close_ }) c->setExplicitFocusOrder (++order);
    }
    void open() override { measure_.stop(); const auto& c = owner_.rig.inputs(); voice_ = c.instrument < 0 && c.mic >= 0; setVisible (true); follow(); last_ = Time::getMillisecondCounterHiRes(); }
    void begin() override { measure_.start (3.0, true); tick(); }
    void visibilityChanged() override { if (! isVisible()) { measure_.stop(); keep(); } }
    void tick() override
    {
        if (! isVisible()) return; const double now = Time::getMillisecondCounterHiRes(); const float dt = (float) jlimit (0.0, 0.25, (now - last_) * 0.001); last_ = now; const auto& m = owner_.rig.meters(); const bool runs = owner_.sounding();
        const float in = ! runs ? 0.0f : voice_ ? m.input[2].load() : jmax (m.input[0].load(), m.input[1].load()), out = runs ? jmax (m.output[0].load(), m.output[1].load()) : 0.0f; in_ = jmax (in, in_ * 0.9f); out_ = jmax (out, out_ * 0.9f);
        if (measure_.step (in, dt)) done(); if (unsaved_ > 0 && ! isMouseButtonDownAnywhere() && --unsaved_ == 0) { unsaved_ = 1; keep(); } follow(); String says, more; say (says, more); if (says != getDescription()) setDescription (says); repaint();
    }
    void resized() override
    {
        const bool slim = getWidth() < 1100; auto a = getLocalBounds().reduced (theme::space::l, theme::space::m); if (a.getWidth() < 400) return; const int gap = slim ? theme::space::l : theme::space::xl, half = (a.getHeight() - theme::space::s) / 2;
        auto end = a.removeFromRight (2 * 88 + theme::space::s); a.removeFromRight (gap); auto up = end.removeFromTop (half), low = end.removeFromBottom (half); path_.setBounds (up.removeFromLeft (88)); close_.setBounds (up.removeFromRight (88)); cpu_.setBounds (low.removeFromLeft (88)); motion_.setBounds (low.removeFromRight (88));
        auto out = a.removeFromRight (slim ? 136 : 176); a.removeFromRight (gap); master_.setBounds (out.removeFromTop (36).withWidth (124)); out.removeFromTop (6); outAt_ = out; auto mid = a.removeFromRight (184); a.removeFromRight (gap); gain_.setBounds (mid.removeFromTop (36).withWidth (124)); set_.setBounds (mid.removeFromBottom (30)); play_ = a;
        if (const int w = (int) GlyphArrangement::getStringWidth (theme::bodyStrong(), title()) + 4; voice_) { other_.setBounds (play_.getX() - 12, play_.getY() - 5, 64, 24); title_ = play_.withHeight (16).withTrimmedLeft (58); } else { title_ = play_.withHeight (16); other_.setBounds (play_.getX() + w, play_.getY() - 5, 60, 24); }
    }
    void paint (Graphics& g) override
    {
        // One light: it lies where the player is.
        const auto a = getLocalBounds().toFloat(); auto r = play_.toFloat(); theme::fill (g, a, theme::panelRadius, theme::card); const auto& h = owner_.heard (voice_); const float goal = howhard::goal (voice_), hard = h.hard.db(); String says, more; const bool bad = say (says, more);
        light::surface (g, a, theme::panelRadius, bad ? light::Hue::coral : light::Hue::teal, { r.getX() + r.getWidth() * 0.7f, a.getHeight() * 0.5f, a.getWidth() * 0.16f, a.getHeight() * 0.7f, 0.26f });
        const auto at = [&r] (float db) { return r.getX() + r.getWidth() * jlimit (0.0f, 1.0f, 1.0f + db / 54.0f); }; const auto line = r.removeFromTop (16.0f); theme::write (g, title(), title_.toFloat(), both() ? theme::bodyStrong() : theme::body(), both() ? theme::ink : theme::dim);
        const float from = at (goal - howhard::kAround), to = at (goal + howhard::kAround); const auto f = theme::caption(); const String where = voice_ ? "loud words end here" : "hard notes end here"; const float wide = GlyphArrangement::getStringWidth (f, where) + 4.0f, x = jlimit (r.getX(), r.getRight() - wide, (from + to - wide) * 0.5f); theme::write (g, where, { x, line.getY(), wide, 15.0f }, f, theme::ink, Justification::centred);
        r.removeFromTop (2.0f); { const auto b = r.removeFromTop (5.0f); g.setColour (theme::ink); g.fillRect (from, b.getY(), to - from, 1.5f); for (const float e : { from, to - 1.5f }) g.fillRect (e, b.getY(), 1.5f, 5.0f); } r.removeFromTop (2.0f);
        const auto bar = r.removeFromTop (16.0f); theme::meter (g, bar, 1.0f + Decibels::gainToDecibels (in_, -54.0f) / 54.0f); if (h.hard.heard() && ! measure_.on()) { g.setColour (hard > goal + howhard::kAround ? theme::alarm : theme::ink); g.fillRect (at (hard) - 1.5f, bar.getY() - 2.0f, 3.0f, bar.getHeight() + 4.0f); }
        r.removeFromTop (8.0f); const float w = GlyphArrangement::getStringWidth (theme::heading(), says) + 12.0f; g.setFont (theme::heading()); g.setColour (bad ? theme::alarm : theme::ink); g.drawFittedText (says, r.toNearestInt(), Justification::centredLeft, 1, 0.75f); if (more.isNotEmpty() && w + 80.0f < r.getWidth()) { g.setFont (theme::body()); g.setColour (theme::dim); g.drawFittedText (more, r.withTrimmedLeft (w).toNearestInt(), Justification::centredLeft, 1, 0.8f); }
        auto o = outAt_.toFloat(); theme::meter (g, o.removeFromTop (8.0f), 1.0f + Decibels::gainToDecibels (out_, -54.0f) / 54.0f); o.removeFromTop (4.0f); const float takes = owner_.rig.meters().limiter.load(); const bool works = owner_.sounding() && takes > 0.3f; theme::write (g, works ? "The limiter takes " + String (jmax (1, roundToInt (takes))) + " dB" : String ("Out"), o.withHeight (16.0f), theme::caption(), works ? theme::ink : theme::faint);
    }

private:
    static constexpr const char* kSet = "Set it from my playing";
    // With both plugged in each has its name, and a press on the other one goes there.
    bool both() const { const auto& c = owner_.rig.inputs(); return c.instrument >= 0 && c.mic >= 0; }
    String instrument() const { const auto k = owner_.rig.inputs().kind; return k == mr::SourceKind::bass ? "Bass" : k == mr::SourceKind::line ? "Line" : "Guitar"; }
    String title() const { return both() ? voice_ ? String ("Voice") : instrument() : voice_ ? "Your voice" : "Your playing"; }
    int socket() const { const auto& c = owner_.rig.inputs(); return voice_ ? c.mic : c.instrument; }
    float gainNow() const { const auto& c = owner_.rig.inputs(); return voice_ ? c.micDb : c.instrumentDb; }
    void keep() { if (unsaved_ > 0) { unsaved_ = 0; if (standaloneApp().save) standaloneApp().save(); } }
    void shut (bool all) { setVisible (false); if (all) { owner_.resized(); owner_.repaint(); } }

    // What is so, in one sentence, and what follows from it. True: something is wrong that no gain here puts right.
    bool say (String& says, String& more) const
    {
        const auto& app = standaloneApp(); const auto& h = owner_.heard (voice_); const float far = h.hard.db() - howhard::goal (voice_); const int off = roundToInt (std::abs (far));
        if (owner_.dead()) { says = "No sound is running"; return false; } if (app.inputMuted && app.inputMuted()) { says = "The input is off"; return false; } if (socket() < 0) { says = "No input is chosen"; return false; }
        if (h.clipped > 0.0f) { says = "The interface itself clips. Turn its gain knob down"; return true; } if (measure_.on()) { says = voice_ ? "Sing as loud as you ever do" : "Play as hard as you ever do"; return false; }
        if (! h.hard.heard()) { says = voice_ ? "Say something" : "Play a few notes"; return false; } if (std::abs (far) <= howhard::kAround) { says = "Right"; more = voice_ ? "" : "Pedals and amps answer your touch"; return false; }
        says = String (off) + (far < 0.0f ? " dB too soft" : " dB too loud"); more = voice_ ? "" : far < 0.0f ? "Pedals and amps hardly answer" : "Even soft playing distorts"; return false;
    }
    void done()
    {
        const float was = gainNow(), wanted = howhard::Measure::wanted (measure_.top(), howhard::goal (voice_), was), to = roundToInt (10.0f * jlimit (-howhard::kReach, howhard::kReach, wanted)) * 0.1f; if (std::abs (to - was) < 0.5f) { owner_.setGain (voice_, was, measure_.top()); owner_.message ("Your level was right already"); return; }
        owner_.setGain (voice_, to, measure_.top() * Decibels::decibelsToGain (to - was)); if (standaloneApp().save) standaloneApp().save(); const bool voice = voice_; const auto safe = Component::SafePointer<RigEditor> (&owner_); const String set = "Gain set to " + String (to, 1) + " dB";
        owner_.message (wanted > howhard::kReach + 0.5f ? set + ", which is all there is. Turn up the knob of your interface" : voice ? set : set + ". Pedals now answer your touch", "Undo", [safe, was, voice] { if (safe == nullptr) return; safe->setGain (voice, was); if (standaloneApp().save) standaloneApp().save(); });
    }
    // The controls show what is so: a gain comes back with its interface, the master is turned at the top as well.
    void follow()
    {
        const auto& c = owner_.rig.inputs(); const bool two = both(), can = ! owner_.locked() && socket() >= 0; if (! two && voice_ != (c.instrument < 0 && c.mic >= 0)) { voice_ = ! voice_; measure_.stop(); resized(); }
        if (other_.isVisible() != two) { other_.setVisible (two); resized(); } other_.setButtonText (voice_ ? instrument() : String ("Voice"));
        if (! gain_.isMouseButtonDown() && std::abs (gain_.getValue() - (double) gainNow()) > 0.05) gain_.setValue (gainNow(), dontSendNotification); const float out = owner_.rig.edit ([] (mr::Engine& e) { return e.globals().outputGainDb; }); if (! master_.isMouseButtonDown()) master_.setValue (out, dontSendNotification);
        gain_.setEnabled (can); set_.setEnabled (can); set_.setButtonText (! measure_.on() ? String (kSet) : measure_.begun() ? "Go on: " + String (measure_.seconds()) : String ("Cancel")); cpu_.setToggleState (owner_.rig.showCpu, dontSendNotification); motion_.setToggleState (light::calm, dontSendNotification);
    }

    RigEditor& owner_; SmallDial gain_, master_; TextButton set_, other_, path_, cpu_, motion_, close_; howhard::Measure measure_; Rectangle<int> play_, outAt_, title_;
    bool voice_ = false; float in_ = 0.0f, out_ = 0.0f; int unsaved_ = 0; double last_ = 0.0;
};
} // namespace

std::unique_ptr<Panel> makeLevelPanel (RigEditor& o) { return std::make_unique<LevelPanel> (o); }
