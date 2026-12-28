#pragma once
#include "PluginProcessor.h"
#include "Theme.h"
#include "device/Device.h"
#include "device/Reaction.h"
#include "Library.h"
#include "Notices.h"
#include "Comfort.h"
#include "Crackles.h"
#include "Effort.h"
#include "panels/Panel.h"
#include "SceneBar.h"
#include "PlayedLevel.h"

#include <unordered_map>

class RigEditor;
class MasterPanel;
class BandStrip;
namespace compare { class Bar; }

// How a block is called on screen: by what people look for, not by its inner name.
struct EffectName { juce::String maker, model; };
EffectName nameOf (const mr::EffectInfo&);
juce::String fullName (const mr::EffectInfo&);          // maker and model in one line, as a tester reads it
juce::String yearOf (const mr::EffectInfo&);            // EffectFacts.h: when the original came out, or nothing
juce::String whatItIs (const mr::EffectInfo&);          // family, kind and year
juce::String soundOf (const mr::EffectInfo&);           // what it does to the sound
juce::String shortMaker (const juce::String& maker);    // for a narrow tile: the usual short form, never a cut word
// The same effect on other units, one line per unit; what only repeats the name is left out.
struct SourceNames { juce::String unit; juce::StringArray names; };
std::vector<SourceNames> sourcesOf (const mr::EffectInfo&);

// What the bottom panel is showing.
struct Selection
{
    enum class Kind { none, cell, block, link } kind = Kind::none;
    mr::Cell cell;
    mr::BlockId block = 0;
    int boundary = 0, from = 0, to = 0;
};

// Draws what the selected block does, measured on a private copy of it.
class Preview : private juce::Thread
{
public:
    enum class Kind { none, wave, response, decay };
    struct Picture { Kind kind = Kind::none; std::vector<float> y, dry; };
    Preview();
    ~Preview() override;
    void request (const mr::EffectDef*, std::vector<float> values);
    Picture latest() const;
    std::atomic<int> version { 0 };

private:
    void run() override;
    Picture compute (const mr::EffectDef&, const std::vector<float>&) const;
    juce::CriticalSection lock_;
    const mr::EffectDef* def_ = nullptr;
    std::vector<float> values_;
    bool wanted_ = false;
    Picture picture_;
};

// Where a chosen effect goes: into this cell, instead of what is there, or beside that
// block, which moves over.
enum class Spot { here, before, after };
struct Aim { mr::Cell cell; Spot spot = Spot::here; };

class GridView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit GridView (RigEditor&);
    void paint (juce::Graphics&) override;
    // Sixty times a second at most: moves what moves by itself and asks for those parts again that look different now.
    // light: whether the light follows the sound. sounds: whether any comes; the last level stays when the device is gone.
    void tick (bool light, bool sounds);
    bool busy() const { return carried_ || held_.grip != Grip::none || pulling_.boundary >= 0; }     // something is in the hand
    bool letGo();                                 // Esc: it goes back where it was
    juce::Rectangle<float> tileOf (mr::Cell c) const { return tileArea (c); }
    float cellWidth() const                          { return cellW_; }
    juce::Rectangle<float> mixOn (mr::Cell c) const  { return mixArea (c); }
    juce::Rectangle<float> powerOn (mr::Cell c) const { return powerArea (c); } juce::Rectangle<float> tileOn (mr::Cell c) const { return tileArea (c); }
    void resized() override { arrange(); }
    void arrange();
    int  neededHeight() const;
    void setShowAll (bool all) { showAll_ = all; arrange(); repaint(); }
    bool showsAll() const noexcept { return showAll_; }
    void reveal (int column);                     // a long row: scrolls until this one is in sight
    void offer (const mr::EffectDef*, juce::Point<float>);   // from the list, held over the rig; none: it is let go here

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverLink_ = {}; hoverCell_ = { -1, -1 }; hoverGrip_ = {}; repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override     { repaint(); }
    void lookAndFeelChanged() override            { cards_.clear(); repaint(); }
    bool showsKeys() const                        { return byKeys_ && hasKeyboardFocus (false); }      // the line that says where the keys are

private:
    // What is known of a card beside the rig itself: where it glides, how its light answers what is played, and its
    // lettering, which is drawn once and kept until something on it changes.
    struct Card
    {
        material::Spring x, lift; int row = 0; device::Reaction light; int shown = 0; float pressed = 0.0f;       // pressed: how hard a compressor presses, 0..1
        struct Key { const void* def = nullptr; bool on = false, chosen = false, contrast = false; float value = 0, w = 0, h = 0, fx = 0, fy = 0, scale = 0, mix = 0; bool pinned = false, over = false; juce::String fault; bool operator== (const Key&) const = default; } key; juce::Image face;
    };
    std::map<mr::BlockId, Card> cards_; Card& cardOf (const mr::BlockState&);
    void paintTile (juce::Graphics&, const mr::BlockState&, juce::Rectangle<float>, bool chosen, float alpha, bool still);
    void paintFace (juce::Graphics&, const mr::BlockState&, juce::Rectangle<float>, bool chosen, float alpha) const;       // everything on it but the light
    void advance (bool light, bool sounds);
    bool linkMoves (const juce::KeyPress&, int rows, int columns);
    std::array<std::array<int, mr::kColumns + 1>, mr::kRows> wires_ {}; std::array<std::array<float, mr::kColumns + 1>, mr::kRows> levels_ {};     // how bright each piece of the way is; first as it was drawn
    bool byKeys_ = false, gone_ = false;          // gone_: Esc has put it back while the button is still down
    bool again_ = false; mr::BlockId byHand_ = 0; // the block that is pressed had been chosen by hand already
    struct Hook { int boundary = -1, row = -1; };
    // Everything about the way of the signal can be taken with the mouse: the whole row at its
    // name, its input at the left end, its output at the right end, a split at its line or at
    // either end of it.
    enum class Grip { none, row, input, output, line, start, end, more };       // more: there is something behind the edge
    struct Held { Grip grip = Grip::none; int row = -1; mr::Link link; bool operator== (const Held&) const = default; };
    Held gripAt (juce::Point<float>) const;
    void showGoal (juce::Graphics&) const;        // what letting go here would do
    void dropGrip (const juce::MouseEvent&);
    int  rowAt (float y) const;                   // -1: beside all rows
    int  gapAt (float y) const;                   // the place a carried row would take
    int  boundaryAt (float x) const { return juce::jlimit (0, columns_, juce::roundToInt ((x - head_ + scroll_) / cellW_)); }
    mr::Link goalOf (juce::Point<float>) const;   // the held split where it would go; from and to the same: it is taken away
    int  endOf (int row) const;                   // the boundary behind its last block
    void giveOutput (mr::Engine&, int row, int& steps) const;    // a row that leads nowhere goes to the main output
    float endX() const { return (float) getWidth() - 9.0f; }
    juce::Point<float> handle (const mr::Link&, bool start) const;
    juce::Rectangle<float> cellArea (mr::Cell) const;
    juce::Rectangle<float> tileArea (mr::Cell c) const { return cellArea (c).reduced (5.0f, 6.0f); }
    static constexpr float kTall = 96.0f;                    // from this height on the device stands above its value
    static juce::String spoken (const juce::String& model, const juce::Font&, float width);
    float boundaryX (int b) const { return head_ - scroll_ + cellW_ * (float) b; }
    float midY (int row) const    { return rowY_[(size_t) row] + rowH_[(size_t) row] * 0.5f; }
    mr::Cell cellAt (juce::Point<float>) const;   // row -1: outside
    Hook hookAt (juce::Point<float>) const;
    int  linkAt (juce::Point<float>) const;
    juce::Rectangle<float> linkTag (int index) const;
    juce::Rectangle<float> powerArea (mr::Cell c) const { const auto t = tileArea (c); if (! switches (t)) return {}; const float w = juce::jmin (28.0f, t.getWidth() * 0.36f); return { t.getRight() - w, t.getY(), w, t.getHeight() < 28.0f ? t.getHeight() : juce::jmin (28.0f, t.getHeight() * 0.62f) }; }
    static bool switches (juce::Rectangle<float> t)      { return t.getHeight() >= 12.0f && t.getWidth() >= 40.0f; }      // a card of this size has the dot that turns it on and off: in its corner, in a very low one at its end
    juce::Rectangle<float> swapBadge (mr::Cell c) const { const auto t = tileArea (c), m = mixArea (c); return juce::Rectangle<float> (24.0f, 24.0f).withCentre ({ t.getRight() - 15.0f, (m.isEmpty() ? t.getBottom() - 17.0f : m.getY() - 13.0f) }); }
    const mr::EffectDef* offered_ = nullptr;
    // The small dial of a delay or a reverb, at the end of its card as on the large one; nothing where it does not fit.
    juce::Rectangle<float> scaleArea (const mr::BlockState&, juce::Rectangle<float> card) const; static int marksOn (juce::Rectangle<float> scale) { return scale.getWidth() < 44.0f ? 9 : 17; }
    juce::Rectangle<float> mixArea (mr::Cell) const; mr::BlockId turning_ = 0; float turnedTo_ = 0.0f; bool overMix_ = false;
    bool swapsAt (juce::Point<float>) const;      // over the button that replaces an effect
    void aim (juce::Point<float>);                // where a carried block would land
    void insertAt (Hook);
    bool rowUsed (int) const;
    void headMenu (int row);
    void cellMenu (mr::Cell, bool byKeys = false);

    RigEditor& owner_;
    float head_ = 112.0f, cellW_ = 80.0f, scroll_ = 0.0f, scrollMost_ = 0.0f;
    int columns_ = 11;                            // shown: always an empty one behind the last effect
    Held held_, hoverGrip_; bool moved_ = false;
    std::array<float, mr::kRows> rowY_ {}, rowH_ {};
    bool showAll_ = false;
    double last_ = 0.0;
    mr::BlockId dragging_ = 0;
    Hook pulling_, hoverLink_;
    juce::Point<float> mouse_;
    mr::Cell drop_ { -1, -1 }, hoverCell_ { -1, -1 };
    int dropSide_ = 0;                                     // -1 before the block in drop_, 1 after it, 0: the cell is free
    bool carried_ = false;
    juce::Point<float> carriedBy_;
};

// One control for one ParamSpec: a knob, a list or a switch.
class ParamControl : public juce::Component
{
public:
    ParamControl (const mr::ParamSpec&, std::function<void (float)> changed);
    void set (float value);
    void setHue (juce::Colour);
    void setFoot(); int footWidth() const;
    void setRow (bool close = false);   // name on the left, slider on the right: for the drawer; close: the name takes no more room than it needs
    int wordWide() const; int names = 0;      // how wide its name is; the room all names of a list have, 0: a share of the row
    void resized() override;
    void paint (juce::Graphics&) override;
    std::function<void()> onMenu;
    void type()                   { knob_.type(); }

private:
    mr::ParamSpec spec_;
    std::function<void (float)> changed_;
    // At the foot of a card: a small dial, beside it its name and below that its number, which is typed after a click.
    struct FootDial : device::Turn { bool foot = false; juce::Rectangle<float> number() const override; void paint (juce::Graphics&) override; } knob_;
    juce::ComboBox list_;
    juce::ToggleButton toggle_;
    bool row_ = false, close_ = false, foot_ = false;
    int named() const;            // the room of the name in a row
};

class BlockPanel : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit BlockPanel (RigEditor&);
    // The long note belongs to the text on the left, not over the device.
    juce::String getTooltip() override { return side().contains (getMouseXYRelative()) ? SettableTooltipClient::getTooltip() : juce::String(); }
    light::Hue hue() const;          // of the effect that is shown
    bool shows() const { return device_ != nullptr; }
    void mixMenu();                  // right click on the Mix, also on its dial in the chain
    bool pageOpen() const { return page_ && device_ != nullptr && device_->ctx.info().instrument; }      // an instrument from the inside: it needs the height
    void closePage() { if (pageOpen()) more_.onClick(); }
    juce::BorderSize<int> beyond;    // how much of it lies outside the surface: only light goes there
    void show (const Selection&);    // rebuilds only when something else is shown
    void tick();
    void resized() override;
    void paint (juce::Graphics&) override;
    bool takeKeys();                 // Return in the rig: on to its first control
    void lead (int param);           // that one stands on the large scale
    bool keyPressed (const juce::KeyPress&) override;                                    // the quick places, while nothing is chosen
    void focusGained (FocusChangeType) override { repaint(); } void focusLost (FocusChangeType) override { repaint(); }

private:
    void rebuild();
    void mark();                     // what is wrong with the effect, and the button that tries again
    void add (const mr::ParamSpec&, float value, std::function<void (float)>, int paramIndex = -1);
    void chooseFile(); void inside (device::Context&, mr::BlockId);
    std::array<juce::Rectangle<float>, 8> quick() const; int overQuick_ = -1, atQuick_ = 0;            // nothing is chosen: where to begin; under the pointer, and where the keys are
    void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override; void mouseDown (const juce::MouseEvent&) override;
    // The sounds of an effect to begin with: 0 is its own default, then what the app suggests, then what the player has kept.
    void listStarts(); void playStart (int); void keepStart(); void startMenu (int); juce::String playedBy() const;
    struct Sound { juce::String name; std::vector<float> values; float levelDb = 0.0f; int own = -1; }; std::vector<Sound> sounds_;
    juce::Rectangle<int> side() const;
    void paramMenu (int index);
    void animate();
    std::unique_ptr<device::DeviceView> makeDevice (const mr::BlockState&, const mr::EffectDef&);

    RigEditor& owner_;
    Selection sel_;
    std::string effectId_;
    juce::ToggleButton on_;
    juce::TextButton file_, swap_, remove_, more_, pin_, retry_; std::unique_ptr<juce::Button> back_, forth_;      // the two: another one of the same kind
    std::unique_ptr<device::DeviceView> device_; std::unique_ptr<juce::TextEditor> naming_;      // naming_: a sound that is about to be kept
    std::vector<std::unique_ptr<ParamControl>> common_;   // mix and level
    ParamControl *wholeMix_ = nullptr, *level_ = nullptr; // of them; the mix is not there when the effect has its own on the card
    static bool needsWholeMix (const mr::BlockState&, const mr::EffectDef*);
    std::vector<int> rows_;                               // parameter of each drawer row
    bool open_ = false, page_ = true;                     // open_: the drawer with all settings; page_: an instrument shows its panel, which is what one expects to see of it
    bool listing_ = false; int agrees_ = 0;             // the card is laid out for the list that is about to be made; how often it was made anew in a row
    material::Spring drawer_;
    double last_ = 0.0;
    juce::Viewport view_;
    juce::Component inside_;
    std::vector<std::unique_ptr<ParamControl>> controls_;
    juce::String maker_, title_, about_, readouts_, fileName_;
    Preview preview_;
    std::vector<float> drawn_;
    int seen_ = 0;
    std::unique_ptr<juce::FileChooser> chooser_;
    juce::VBlankAttachment frames_ { this, [this] { animate(); } };
};

// The name of the preset between two arrows that change it. The name itself opens the browser.
// A lock beside the tempo.
class TempoLock : public juce::Button
{
public:
    TempoLock() : Button ("Keep the tempo") { setClickingTogglesState (false); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const bool on = getToggleState(); const auto c = getLocalBounds().toFloat().getCentre(); g.setColour (on ? theme::ink : theme::faint.withMultipliedAlpha (over ? 1.4f : 1.0f));
        const auto body = juce::Rectangle<float> (12.0f, 9.0f).withCentre ({ c.x, c.y + 3.0f }); if (on) g.fillRoundedRectangle (body, 2.2f); else g.drawRoundedRectangle (body.reduced (0.7f), 2.2f, 1.5f);
        juce::Path p; const float x = on ? c.x : c.x + 6.2f, top = body.getY() - 2.0f; p.startNewSubPath (x - 3.6f, body.getY() + 0.6f); p.lineTo (x - 3.6f, top); p.addCentredArc (x, top, 3.6f, 3.6f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi); if (on) p.lineTo (x + 3.6f, body.getY() + 0.6f); g.strokePath (p, juce::PathStrokeType (1.6f));
        if (hasKeyboardFocus (true)) { g.setColour (theme::ink); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 6.0f, 1.5f); }
    }
};

// The way to the page of the whole output. Its light is on while the equaliser or the compressor works.
class MasterKey : public juce::Button
{
public:
    MasterKey() : Button ("Master") { setTitle ("Master"); setMouseClickGrabsKeyboardFocus (false); }
    void set (bool works, bool open)
    {
        if (works_ != works || getToggleState() != open || getDescription().isEmpty()) { works_ = works; setToggleState (open, juce::dontSendNotification); setDescription (juce::String ("Equalizer and compressor of the whole output, ") + (works ? "on" : "off")); repaint(); }
    }
    bool works() const { return works_; }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto a = getLocalBounds().toFloat(); if (over || getToggleState()) { g.setColour (getToggleState() ? theme::onFill() : theme::field (over, down)); g.fillRoundedRectangle (a, theme::fieldRadius); }
        const auto f = works_ ? theme::bodyStrong() : theme::body(); const float w = juce::GlyphArrangement::getStringWidth (f, "Master"), x = a.getCentreX() - (w + 15.0f) * 0.5f; const auto lamp = juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ x + 4.0f, a.getCentreY() + 0.5f });
        g.setColour (works_ ? theme::ink : theme::faint); if (works_) g.fillEllipse (lamp); else g.drawEllipse (lamp.reduced (0.6f), 1.2f);
        theme::write (g, "Master", { x + 15.0f, a.getY(), w + 4.0f, a.getHeight() }, f, theme::ink); if (hasKeyboardFocus (true)) { g.setColour (theme::ink.withAlpha (0.55f)); g.drawRoundedRectangle (a.reduced (0.75f), theme::fieldRadius, 1.5f); }
    }
private:
    bool works_ = false;
};

// Small closed lock, for what stays.
inline void drawPin (juce::Graphics& g, juce::Point<float> c, juce::Colour colour)
{
    g.setColour (colour); g.fillRoundedRectangle (juce::Rectangle<float> (8.0f, 6.0f).withCentre ({ c.x, c.y + 1.8f }), 1.5f);
    juce::Path p; p.startNewSubPath (c.x - 2.4f, c.y - 0.8f); p.lineTo (c.x - 2.4f, c.y - 2.0f); p.addCentredArc (c.x, c.y - 2.0f, 2.4f, 2.4f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi); p.lineTo (c.x + 2.4f, c.y - 0.8f); g.strokePath (p, juce::PathStrokeType (1.3f));
}

class TitleButton : public juce::Button, private juce::Timer
{
public:
    std::function<bool (bool)> onHold;                // held: the original is heard; let go: back again
    bool altered = false;                             // a dot before the name: it is no longer what was loaded
    static constexpr int kEnd = 32;                   // the arrows at both ends lie on top of it
    TitleButton() : juce::Button ("rig") {}
    juce::String title;
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto a = getLocalBounds().toFloat(); g.setColour (theme::field (over, down)); g.fillRoundedRectangle (a, theme::fieldRadius); theme::edged (g, a, theme::fieldRadius); if (hasKeyboardFocus (false)) theme::keysHere (g, a, theme::fieldRadius);
        g.setColour (theme::ink); g.setFont (theme::bodyStrong()); g.drawFittedText (title, getLocalBounds().reduced (kEnd, 0), juce::Justification::centred, 1, 0.85f);
        if (altered && ! holding_) { const auto f = theme::bodyStrong(); const float w = juce::jmin ((float) getWidth() - 2.0f * kEnd, juce::GlyphArrangement::getStringWidth (f, title)); g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ juce::jmax ((float) kEnd, a.getCentreX() - w * 0.5f - 9.0f), a.getCentreY() })); }
        if (holding_) { g.setColour (theme::accent); g.fillRoundedRectangle (a.reduced ((float) kEnd, 3.0f), theme::fieldRadius); g.setColour (theme::night); g.drawText ("Original", getLocalBounds(), juce::Justification::centred); }
    }
    void mouseDown (const juce::MouseEvent& e) override { juce::Button::mouseDown (e); if (altered) startTimer (350); }
    void mouseUp (const juce::MouseEvent& e) override { stopTimer(); if (holding_) { hold (false); setState (buttonNormal); return; } juce::Button::mouseUp (e); }
    bool holding() const { return holding_; }
    void hold (bool on) { if (on == holding_ || onHold == nullptr) return; if (on) holding_ = onHold (true); else { holding_ = false; onHold (false); } repaint(); }      // with the key O as well
private:
    void timerCallback() override { stopTimer(); if (isDown()) hold (true); }
    bool holding_ = false;
};
class ArrowButton : public juce::Button
{
public:
    explicit ArrowButton (bool back) : juce::Button (back ? "undo" : "redo"), back_ (back) {}
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat(); if (over && isEnabled()) theme::fill (g, r, theme::fieldRadius, theme::field (true)); if (hasKeyboardFocus (false)) theme::keysHere (g, r, theme::fieldRadius);
        juce::Path p; p.startNewSubPath (-6.0f, -2.0f); p.lineTo (2.0f, -2.0f); p.cubicTo (8.0f, -2.0f, 8.0f, 6.0f, 2.0f, 6.0f); p.lineTo (-2.0f, 6.0f);
        p.startNewSubPath (-2.5f, -5.5f); p.lineTo (-6.0f, -2.0f); p.lineTo (-2.5f, 1.5f);
        g.setColour (theme::dim.withMultipliedAlpha (isEnabled() ? 1.0f : 0.4f));
        g.strokePath (p, juce::PathStrokeType (1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::scale (back_ ? 1.0f : -1.0f, 1.0f).translated (r.getCentreX(), r.getCentreY()));
    }
private:
    bool back_;
};

// A small picture instead of a word; the tooltip says it.
// Lies over the meters: what is drawn there belongs to the window, the press to this.
class CornerButton : public juce::Button
{
public:
    CornerButton() : juce::Button ("Meters") { setTitle ("Meters"); setTooltip ("Click to see and set your level. The CPU meter and less motion are there as well"); }
    std::function<void()> onMenu;      // the right button: the two switches without the strip
    void mouseDown (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) juce::Button::mouseDown (e); else if (onMenu) onMenu(); }
    void paintButton (juce::Graphics& g, bool over, bool) override { if (over || hasKeyboardFocus (true)) { g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f); } }
};
// The mark at the top left, drawn by the page itself: a press goes home, to the rig.
class HomeButton : public juce::Button
{
public:
    HomeButton() : Button ("Home") { setTitle ("Home"); setWantsKeyboardFocus (false); setMouseClickGrabsKeyboardFocus (false); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics&, bool, bool) override {}
};
class SignButton : public juce::Button
{
public:
    enum class Sign { list, rows, gear, back, forth, keys };
    SignButton (Sign s, const juce::String& name) : juce::Button (name), sign_ (s) { setTitle (name); }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto a = getLocalBounds().toFloat(); const bool on = getToggleState() && isEnabled(); const auto c = a.getCentre();
        if (over || (on && sign_ != Sign::list)) { g.setColour (on && sign_ != Sign::list ? theme::onFill() : theme::field (over, down)); g.fillRoundedRectangle (a, theme::fieldRadius); } if (hasKeyboardFocus (false)) theme::keysHere (g, a, theme::fieldRadius);
        g.setColour ((on ? theme::onText : theme::dim).withMultipliedAlpha (isEnabled() ? 1.0f : 0.4f)); const juce::PathStrokeType pen (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        if (sign_ == Sign::list) { g.drawRoundedRectangle (juce::Rectangle<float> (18.0f, 14.0f).withCentre (c), 3.0f, 1.5f); g.fillRoundedRectangle (c.x - 9.0f, c.y - 7.0f, 7.0f, 14.0f, 3.0f); }
        else if (sign_ == Sign::rows) for (int i = -1; i <= 1; ++i) g.fillRoundedRectangle (c.x - 8.0f, c.y - 1.0f + 5.0f * (float) i, 16.0f, 2.0f, 1.0f);
        else if (sign_ == Sign::gear)
        {
            juce::Path p; for (int i = 0; i < 8; ++i) { juce::Path t; t.addRoundedRectangle (-1.7f, -9.0f, 3.4f, 5.0f, 1.0f); p.addPath (t, juce::AffineTransform::rotation (juce::MathConstants<float>::pi * 0.25f * (float) i)); }
            g.fillPath (p, juce::AffineTransform::translation (c)); g.drawEllipse (juce::Rectangle<float> (10.6f, 10.6f).withCentre (c), 2.6f);
        }
        else if (sign_ == Sign::keys) { g.drawRoundedRectangle (juce::Rectangle<float> (18.0f, 14.0f).withCentre (c), 2.5f, 1.5f); for (int i = -1; i <= 1; i += 2) g.fillRect (c.x + 3.0f * (float) i - 1.5f, c.y - 6.5f, 3.0f, 7.5f); }
        else { const float s = sign_ == Sign::back ? -1.0f : 1.0f; juce::Path p; p.startNewSubPath (c.x - 2.5f * s, c.y - 5.0f); p.lineTo (c.x + 2.5f * s, c.y); p.lineTo (c.x - 2.5f * s, c.y + 5.0f); g.strokePath (p, pen); }
    }
private:
    Sign sign_;
};

// One line at the lower edge that says what has happened or what is wrong, and offers the next
// step as a button. There is no other kind of message.
class Toast : public juce::Component
{
public:
    Toast() { theme::role (act_, theme::Role::bare); act_.setColour (juce::TextButton::textColourOffId, theme::onText); act_.setTooltip (theme::keys ("Ctrl+Enter")); act_.setMouseClickGrabsKeyboardFocus (false); addChildComponent (act_); act_.onClick = [this] { const auto go = go_; hide(); if (go) go(); }; setInterceptsMouseClicks (false, true); }
    // seconds 0: it stays until something else is said or hide() is called.
    void say (const juce::String& text, double seconds, const juce::String& action = {}, std::function<void()> go = {})
    {
        text_ = text; go_ = std::move (go); left_ = seconds; stays_ = seconds <= 0.0; act_.setButtonText (action); act_.setVisible (action.isNotEmpty()); in_.target = 1.0f; setVisible (true); place();
    }
    bool act() { if (! act_.isVisible() || go_ == nullptr) return false; act_.onClick(); return true; }      // the same with the keys
    int wantedFor (const juce::String& t, const juce::String& action) const { return (int) juce::GlyphArrangement::getStringWidth (theme::body(), t) + 52 + (action.isNotEmpty() ? (int) juce::GlyphArrangement::getStringWidth (theme::bodyStrong(), action) + 32 : 0); }
    void hide() { in_.target = 0.0f; go_ = {}; text_ = {}; left_ = 0.0; stays_ = false; }
    bool stays() const { return stays_; }
    bool busy() const { return text_.isNotEmpty() && ! stays_; }
    const juce::String& text() const { return text_; }
    int lift = 0;                                        // what lies at the lower edge of the window: it stands above that
    juce::Rectangle<int> room, foot;                     // a free place above; when it is wide enough nothing is covered. Otherwise the line below the page, beside the name of the maker
    bool fits() const { return room.getWidth() >= (int) std::ceil ((float) wanted() * 0.86f); }         // a little closer together before it goes to the foot
    int wanted() const { return wantedFor (text_.isNotEmpty() ? text_ : shown_, act_.isVisible() ? act_.getButtonText() : juce::String()); }
    void place()
    {
        auto* p = getParentComponent(); if (p == nullptr) return; const int b = act_.isVisible() ? (int) juce::GlyphArrangement::getStringWidth (theme::bodyStrong(), act_.getButtonText()) + 32 : 0;
        const int w = juce::jmin (p->getWidth() - 40, (int) juce::GlyphArrangement::getStringWidth (theme::body(), text_) + 52 + b); shown_ = text_.isNotEmpty() ? text_ : shown_;
        if (text_.isNotEmpty()) { if (fits()) setBounds (room.withSizeKeepingCentre (juce::jmin (w, room.getWidth()), juce::jmin (44, room.getHeight()))); else if (foot.getWidth() >= (int) std::ceil ((float) wanted() * 0.86f)) setBounds (foot.withSizeKeepingCentre (juce::jmin (w, foot.getWidth()), foot.getHeight())); else setBounds (p->getWidth() / 2 - w / 2, p->getHeight() - 28 - 44 - (stays_ ? 0 : lift), w, 44); } act_.setBounds (getLocalBounds().removeFromRight (b).reduced (6, getHeight() < 36 ? 2 : 6)); toFront (false);
    }
    void step (float dt)
    {
        if (left_ > 0.0 && ! act_.hasKeyboardFocus (false) && ! act_.isMouseOver() && (left_ -= dt) <= 0.0) hide(); if (in_.moving()) { in_.step (dt); setAlpha (juce::jlimit (0.0f, 1.0f, in_.value)); setTransform (juce::AffineTransform::translation (0.0f, 14.0f * (1.0f - in_.value))); } else if (in_.value < 0.01f) setVisible (false);
    }
    void paint (juce::Graphics& g) override
    {
        const auto a = getLocalBounds().toFloat(); g.setColour (theme::lifted); g.fillRoundedRectangle (a, a.getHeight() * 0.5f); theme::edged (g, a, a.getHeight() * 0.5f);
        g.setColour (theme::ink); g.setFont (theme::body()); g.drawFittedText (shown_, a.withTrimmedLeft (22.0f).withTrimmedRight (act_.isVisible() ? (float) act_.getWidth() + 12.0f : 22.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    }
private:
    juce::TextButton act_; juce::String text_, shown_; std::function<void()> go_; double left_ = 0.0; bool stays_ = false;
    material::Spring in_ { 0.0f, 0.0f, 0.0f, 420.0f, 34.0f };
};

// The tuner of every place but Play, which has a larger one of its own: the note, and how far off it is.
class TunerView : public juce::Component
{
public:
    void set (bool valid, int note, float cents)
    {
        valid_ = valid; if (valid) { note_ = note; cents_ += (cents - cents_) * 0.35f; }
        if (const int now = valid ? 1000 * (note + 1) + juce::roundToInt (cents_ * 4.0f) : -1; now != shown_) { shown_ = now; repaint(); }
    }
    void paint (juce::Graphics& g) override;
private:
    bool valid_ = false; int note_ = 0, shown_ = -2; float cents_ = 0.0f;
};
// A number that is pulled, or typed after a click on it.
struct NumberDrag : device::Turn { NumberDrag() { setSliderStyle (juce::Slider::LinearBar); } };
// Black behind the column where it lies over the place, so that nothing shines through between its parts.
struct Curtain : juce::Component { Curtain() { setInterceptsMouseClicks (false, false); setOpaque (true); } void paint (juce::Graphics& g) override { g.fillAll (theme::ground); g.setColour (theme::line); g.fillRect (getWidth() - 1, 0, 1, getHeight()); } };

class RigEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RigEditor (RigProcessor&);
    ~RigEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool) override;

    RigProcessor& rig;
    mr::RigState state;                               // copy of the engine's, taken on the message thread
    Selection selection;

    const mr::EffectDef* def (const std::string& id) const { const auto i = defs_.find (id); return i == defs_.end() ? nullptr : i->second; }
    const mr::BlockState* block (mr::BlockId) const;
    const mr::BlockState* blockAt (mr::Cell) const;
    float mixOf (const mr::BlockState&) const;        // the one Mix of a delay or a reverb, 0..1; -1: it has none
    void setMixOf (mr::BlockId, float mix);           // and at once in the copy here, so that whoever draws sees it
    BlockPanel& panel() { return blockPanel_; }
    void select (const Selection&);
    void openCategory (const std::string& category);     // the list, at that kind
    void openPicker (mr::Cell, Spot = Spot::here);    // the next effect from the list goes there
    const std::optional<Aim>& aim() const             { return aim_; }
    juce::String aimText (const std::string& candidate = {}) const;      // what a click in the list will do, on this effect if one is pointed at
    Notices& notices()                                { return notices_; }
    bool quiet() const                                { return ! toast_.busy(); }      // no message stands that will go by itself
    int place() const                                 { return tab_; }
    Panel& page (int place)                           { return *pages_[(size_t) place - 1]; }      // not the rig, which is none
    int dock() const;                                 // so much of the height the keys take
    bool toDrums (const std::function<void (mr::DrumMachine&)>&);      // for what the next block of sound will do; false: there is none, and it says so
    void toRig()                                      { if (tab_ == rigPlace) grid_.grabKeyboardFocus(); else grabKeyboardFocus(); }
    void toDevice()                                   { if (blockPanel_.isVisible()) blockPanel_.takeKeys(); }
    bool sounding() const                             { return silent_ < 30; }                    // the meters keep their last value when the device is gone
    Effort::Pace pace() const                         { return light::calm ? Effort::Pace::still : effort_.pace(); }      // less motion: the light stands, and the window is drawn a quarter as often
    void cornerMenu();                                // the CPU meter and less motion, at the meters themselves
    void switchCpu(); void switchMotion();            // the same two, from the menu and from the strip
    // How loud the player comes in. A press on the meters takes the word CLIP away and opens a strip that says whether the level is right.
    struct Heard { howhard::Hardest hard; int socket = -2; float db = 0.0f, clipped = 0.0f, wait = 0.0f; bool stereo = false; };      // seconds: clipped, for which it is still said that the interface itself did; wait, until the meter has forgotten the gain before
    const Heard& heard (bool voice) const             { return heard_[voice ? 1 : 0]; }
    bool comesInSoft() const                          { return soft_; }      // the word at the meter says so
    void setGain (bool voice, float db, float hardest = 0.0f);      // of the instrument or the voice; hardest: the note it was set by, as it comes in from now on
    void pressMeters(); void showLevel (bool, bool measure = false); void showPath (bool);      // the level and "No sound?" take turns in one place
    juce::String faultOf (mr::BlockId id) const       { const auto* t = notices_.of (id); return t != nullptr ? Notices::brief (*t) : juce::String(); }     // empty: nothing is wrong with it
    void setSound (mr::Engine&, mr::BlockId, const std::vector<float>& values, float levelDb, int joined = 0);      // in one step of undo, together with that many before it
    void place (const std::string& id, mr::Cell, Spot);
    mr::BlockId put (mr::Engine&, const std::string& id, mr::Cell, Spot);    // the same in any engine, with its cabinet and its first sound, in one step; 0: no room
    // Two rigs on one phrase: while this runs the lists choose B, and the rig stays as it is.
    compare::Bar& comparison()                        { return *compare_; }
    bool comparing() const;
    // On stage: another preset or song, tapping, the tuner and the master work, and nothing else does.
    bool locked() const                               { return locked_; }
    void lock (bool);
    void add (const std::string& id);                 // behind the chosen effect, or at the end of the first row
    void pick (const std::string& id);                // instead of the chosen effect; without one it is added
    void undo (bool again = false);
    // The next or the previous one of the same kind in the place of the chosen effect, round at the end. Its name is said at once, the effect comes when
    // the pressing stops; several in a row are one step of undo, back to the first.
    void stepEffect (int by);
    void removeRow (int row, bool whole);             // its effects, or the row itself; says so and offers to take it back
    void openGate();
    void openMaster (bool);                           // the page of the whole output, where the chosen effect stands otherwise; closed again by choosing one
    bool showsMaster() const                          { return masterOpen_; }
    void masterChanged();                             // its button, and the level at the top
    static float fitting (const juce::Displays::Display*); void fitScreen(); void keepOnScreen(); void setScaleFactor (float) override; float fit_ = 1.0f, host_ = 1.0f; bool again_ = false; juce::Rectangle<int> screen_; void setZoom (float);                             // of the app; a DAW scales a plug-in itself
    void comfortChanged();                            // contrast or motion: here and in every other open window
    void carry (const mr::EffectDef*, juce::Point<float>);   // an effect from the list is on its way; none: let go
    bool carryBack();                                 // Esc: it stays in the list
    void showLibrary (bool);
    void leaveLibrary()                               { aim_.reset(); library_.repaint(); if (floating_ || borrowed_) giveBack(); else grid_.grabKeyboardFocus(); }
    bool showsLibrary() const { return library_.isVisible(); }
    bool showsPresets() const { return browser_->isVisible(); }
    void paintOverChildren (juce::Graphics&) override;
    void refresh();                                   // after an edit
    void message (const juce::String&, const juce::String& action = {}, std::function<void()> = {});
    // The places of the window. Settings lie over whichever is open and go back to it.
    enum Place { rigPlace, loopPlace, drumPlace, playPlace, recordPlace, settingsPlace };
    void showTab (int);
    static juce::KeyPress keyOf (int place);          // Ctrl+1 to Ctrl+5 in the order at the top, Ctrl+comma for the settings
    void openSettings()                               { showTab (settingsPlace); }
    bool hears();                                     // a block of sound has come since the last look
    bool dead() const                                 { return silent_ >= 20; }      // none has come for a while
    bool plays() const;                               // an instrument that is on stands in the rig: letters and MIDI play it, whatever is chosen
    void showKeys (bool);                             // the dock for whoever plays, below the place that is open
    bool low() const                                  { return getHeight() < 800; }      // too low for the dock and the page of an instrument: the one that is opened last stays
    void roomForPage()                                { if (low() && keysSign_.getToggleState()) showKeys (false); }
    uint64_t saidOf_ = 0;                             // the rig a message was about: with another one its button would do the wrong thing
    juce::String said() const                         { return toast_.text(); }           // what stands there now
    bool talks() const                                { return toast_.isVisible(); }      // a message stands in the free place of the page
    void noSound()                                    { if (standaloneApp().devices != nullptr || RigProcessor::standalone()) message ("No sound is running", "Choose a device", [this] { openSettings(); }); else message ("No sound is running. Press Play in your DAW or arm the track"); }
    void mouseDown (const juce::MouseEvent&) override;   // the meters: takes the word CLIP away
    void stepPreset (int by);                         // the arrows beside the name: plays the next or the previous one at once
    // The scenes, the same from the line above the rig, the number keys and the page Play. What was turned since a scene was saved is not lost
    // when another one is played: it is offered. An empty number asks first, and store saves what sounds there.
    void toScene (int, bool store = false);
    juce::String sceneName (int) const;
    int  addScene();                                  // what sounds, in the first number that is free; -1: none is
    void settleScene();                               // before the preset is saved: the scene that plays is kept as it sounds
    void startWith (const char* preset);              // one of the starter presets, by name
    void welcome();
    void browse()                                     { showPresets (true); }
    void firstSounds()                                { showPresets (true); browser_->page ("first", "First sounds"); }
    void showPresets (bool);                          // in the column at the left, whichever place is open
    void searchPresets (const juce::String&);         // the same words in the other list
    void searchEffects (const juce::String&);
    int  presetsFor (const juce::String&);
    int cover() const                                 { return browser_ != nullptr ? browser_->cover() : -1; }        // the poster of the preset that plays
    juce::String name() const                         { return name_.title; }
    void selectFirst();

private:
    void timerCallback() override;
    void saveAs();
    void column (bool open);                          // opens or closes it, beside the place or over it when the window is small
    void openFile();

    juce::SharedResourcePointer<theme::Look> look_;    // before every control; shared by all open editors
    // What the thing under the pointer does stands in one line at the foot, at once and without a box over the rig. A box comes only for what is
    // too long for the line, or when the line is switched off (at the meters).
    struct Tips : juce::TooltipWindow { RigEditor& owner; explicit Tips (RigEditor& o) : TooltipWindow (&o, 900), owner (o) {} juce::String getTipFor (juce::Component& c) override { const auto t = TooltipWindow::getTipFor (c); return owner.helps (t) ? juce::String() : t; } } tips_ { *this };
    juce::String help_; juce::Rectangle<int> helpArea() const { return { 250, getHeight() - 29, getWidth() - 280, 28 }; } bool helps (const juce::String&) const; void lookUnder();
    std::unordered_map<std::string, const mr::EffectDef*> defs_;

    TitleButton name_;
    ArrowButton undo_ { true }, redo_ { false };
    juce::TextButton tap_, tuner_, gate_; TempoLock lock_; juce::Rectangle<float> logo_; bool wholeName_ = false; HomeButton home_;
    std::unique_ptr<BandStrip> band_; void watchBand();        // the line at the foot: drums, loops, a song and the recording, from every page
    SignButton list_ { SignButton::Sign::list, "Effect list" }, all_ { SignButton::Sign::rows, "All rows" }, gear_ { SignButton::Sign::gear, "Settings" },
               before_ { SignButton::Sign::back, "Previous preset" }, next_ { SignButton::Sign::forth, "Next preset" };
    SceneBar scenes_; theme::Segments places_, lists_;    // lists_: presets or effects in the column
    std::string stepTo_; int stepWait_ = 0; uint64_t stepped_ = ~0ull; juce::String stepSaid_; void takeStep(); bool borrowed_ = false; void giveBack();      // borrowed_: the list was opened for one effect in a small window
    int newScene_ = -1;                               // just added and not named yet: both are one step
    NumberDrag tempo_; device::Turn output_;
    Curtain curtain_;
    GridView grid_;
    BlockPanel blockPanel_;
    Library library_;
    const mr::EffectDef* carried_ = nullptr; juce::Point<float> carriedAt_; bool floating_ = false;   // floating_: the list lies over a window too small for both
    std::vector<std::unique_ptr<Panel>> pages_;           // the tabs after the first
    std::unique_ptr<Panel> browser_, welcome_, path_; std::unique_ptr<compare::Bar> compare_;      // path_, compare_: strips below the top, on every page
    std::unique_ptr<Panel> level_; std::array<Panel*, 3> strips() const; bool stripOpen() const;      // level_: one more of them
    std::array<Heard, 2> heard_; juce::String heardAt_; mr::SourceKind heardKind_ = mr::SourceKind::guitar; bool soft_ = false; void hearLevel (float seconds); void sayLevel(); bool othersBusy(); void paintLevel (juce::Graphics&);
    juce::TextButton ask_, versus_, free_; bool locked_ = false, tight_ = false;       // "No sound?" and "Compare"
    bool lockedKey (const juce::KeyPress&); void refuse() { message ("The stage is locked. Hold Unlock to change things"); }
    std::unique_ptr<Panel> keysPanel_; SignButton keysSign_ { SignButton::Sign::keys, "Keys" };      // the keyboard in the dock
    std::unique_ptr<MasterPanel> master_; MasterKey masterKey_; bool masterOpen_ = false; Selection under_;      // under_: what had been chosen before it was opened
    void lower();                                     // the chosen effect or the master in the lower half
    Toast toast_;
    TunerView tunerView_;
    Notices notices_ { *this };
    RigProcessor::Window here_ { rig }; void stepByPedal();      // while there is a window, a pedal can ask for the next preset
    std::optional<Aim> aim_;
    juce::Rectangle<int> stage_, desk_, meters_, cpu_; CornerButton corner_; int cpuShown_ = -2;
    int stageHeight_ = 0, sceneRoom_ = 300;
    int tab_ = 0, lastTab_ = 0, frame_ = 0; bool presets_ = false, aside_ = false;   // the column holds the presets; it is open beside the other places
    uint64_t seen_ = ~0ull;
    bool tuning_ = false, needsMic_ = false;
    Effort effort_; double drawnFrom_ = 0.0, drawn_ = 0.0, measured_ = 0.0; float drawing_ = 0.0f;          // the part of a second that goes into drawing
    std::array<int, 7> metersShown_ {}; bool contrastShown_ = theme::contrast; double lastFrame_ = 0.0;
    Crackles crackles_; void hearCrackles();
    bool carryOff_ = false;                           // Esc has sent it back while the button is still down
    void showTempo();                                 // the rig's, or the DAW's while that one is in use
    juce::uint32 played_ = 0; int silent_ = 0; bool asked_ = false;   // frames without a block; Space waits for the next one
    float inPeak_ = 0.0f, outPeak_ = 0.0f;
    struct Peak { float held = 0.0f; int wait = 0; bool clip = false; void step (float now, float dt); } peaks_[2];      // the highest stays for a second, then falls; CLIP stays until it is pressed
    std::unique_ptr<juce::FileChooser> chooser_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RigEditor)
};
