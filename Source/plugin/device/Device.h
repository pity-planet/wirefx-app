#pragma once
// A block as an object with a face of its own.
//
// A DeviceView puts the few controls a player reaches for where they make sense
// for that kind of device, and lets things be moved directly: a microphone in
// front of a speaker, a point on a curve, an echo along the time line. Whatever it
// does not show is listed by details() and appears in the drawer.
#include "Material.h"
#include "Turn.h"
#include "engine/OneMix.h"
#include "../Keys.h"

#include <functional>
#include <map>
#include <set>

namespace device
{
struct Context
{
    enum class Picture { none, wave, response, decay };
    const mr::EffectDef* def = nullptr;
    std::function<float (int)> get;                      // parameter value in its own unit
    std::function<void (int, float)> set;
    std::function<void (int)> menu;                      // right click on a parameter
    std::function<bool()> enabled;
    std::function<void (bool)> setEnabled;
    std::function<float()> levelIn, levelOut;            // peak 0..1 of the last moments
    std::function<void (int note, float hard)> play;     // for an instrument: hard below 0 lets go of the key
    std::function<bool (int note)> down;
    keys::Desk* desk = nullptr;                          // everything about keys, when there is a processor; then play is not called
    std::function<void()> struck;                        // a key was pressed on the card
    std::function<void()> dock;                          // opens the keys at the lower edge, for a card that has no room for its own
    std::function<float (const char*)> readout;          // by name, NaN when there is none
    // Measured on a private copy of the effect: 200 points or so. response: -1..1 for
    // -24..24 dB over 30 Hz..16 kHz (logarithmic); wave: -1..1; decay: 0..1 over 2 s.
    std::function<Picture (std::vector<float>& wet, std::vector<float>& dry)> picture;
    std::function<void (bool begins)> step;              // a hand is laid on several values and taken off again: one step of undo
    int mix = -1;                                        // the one Mix of a delay or a reverb: always there, the last dial. -1: it has none
    std::vector<int> levels;                             // what this Mix moves: under All settings only
    // For the page of an instrument (Page.h): what is made inside it, its files, and the instrument itself.
    std::function<std::string()> data, resource;
    std::function<juce::String (const std::string& text, bool drag)> setData;            // says why when it cannot be, otherwise nothing
    std::function<juce::String (const std::string& files)> setResource;
    std::function<void (const std::function<void (mr::Effect&)>&)> with;                 // the instrument, while nobody else changes the rig
    std::function<void (const juce::String& title, const juce::String& kinds, bool several, std::function<void (const juce::StringArray&)>)> choose;     // asks for files
    std::function<void (const juce::String&)> tell;                                      // the line at the lower edge
    std::function<void (int)> together;                                                  // so many changes, the last ones, are one step of undo

    const mr::EffectInfo& info() const                 { return def->info; }
    const std::vector<mr::ParamSpec>& params() const   { return def->info.params; }
    int find (const char* nameOrId) const;               // -1 when there is no such parameter
    int findAny (std::initializer_list<const char*>) const;
    float proportion (int p) const;                      // 0..1 along the dial
    void setProportion (int p, float v) const;
};

class DeviceView;

// A turning knob with its value inside and its name below, in one line or in two. How it is turned: Turn.h.
class Knob : public Turn
{
public:
    Knob (DeviceView&, int param);
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void sync();
    void advance (float dt);
    static float width (const juce::String& name, int lines, bool least = false);      // how much room a name takes in so many lines, 1 or 2; least: pressed together as far as one does not see it
    static float under (int lines)                       { return lines > 1 ? 34.0f : 20.0f; }     // the height of the name
    bool whole() const;                                  // its name can be read
    float needle() const                                 { return turn_.value; }      // where it is drawn just now, 0..1 of the way: it glides there
    juce::String shown; int lines = 1;                   // the name as it stands here (shownName), and how many lines its row has for it
    bool showName = true, onDark = false, big = false, real = false, chosen = false;   // onDark: lettering for a dark panel; big: the one that leads, its value in dots; real: a knob on a drawn device; chosen: its value stands on the large scale
protected:
    juce::Rectangle<float> number() const override;      // the value stands in the open part of the ring
    void turned (float) override; void held (bool) override; void focusGained (FocusChangeType) override; void focusLost (FocusChangeType) override { repaint(); }
    DeviceView& owner_; int param_;
private:
    float letters() const { return juce::jlimit (13.0f, 14.0f, (float) getHeight() * 0.13f); } float foot() const { return showName ? (lines > 1 ? under (2) : letters() + 7.0f) : 0.0f; }
    juce::String reading (float room) const;             // the value: short, and always with its unit
    material::Spring lift_, turn_; float hold_ = 0.0f;
};

// Up to four positions as lettered keys, more open a list; on and off is a sliding switch with its name beside it. The arrows go to the
// next one, Return switches or opens the list. No word on it is ever cut: keys that would be too narrow for theirs become a list.
class Selector : public juce::Component
{
public:
    Selector (DeviceView&, int param);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }
    void sync();
    void advance (float dt);
    float wants (bool keys) const;                       // as wide as its words need, side by side or as a list
    bool toggles() const;                                // it is on or off, and drawn as a switch
    bool whole() const;                                  // nothing on it is cut
    juce::String shown;                                  // its name as it stands here (shownName)
    bool showName = true, onDark = false, lead = false, beside = false;      // lead: the channel, each key as wide as its word; beside: the name at the right of the keys and not below
protected:
    int count() const; juce::String label (int) const; void pick (int); void list();      // also for a switch that is drawn another way: Front.cpp
    DeviceView& owner_; int param_, now_ = 0; material::Spring slide_;
private:
    juce::Rectangle<float> field() const, key (int) const; float keyed (int) const; bool spread() const; float letters() const;
};

class FootSwitch : public juce::Component
{
public:
    enum class Shape { round, plate, square } shape = Shape::round;
    explicit FootSwitch (DeviceView& o) : owner_ (o) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void advance (float dt);
private:
    DeviceView& owner_; material::Spring press_;
};

class DeviceView : public juce::Component
{
public:
    explicit DeviceView (Context);
    static std::unique_ptr<DeviceView> create (Context);

    Context ctx;
    material::Skin skin;

    virtual void layout() = 0;                           // place controls; called when the size changes
    virtual void paintBody (juce::Graphics&) = 0;        // what does not move: drawn once per size
    virtual void paintLive (juce::Graphics&) {}          // lamps, needles, curves, handles
    virtual bool animate (float /*dt*/) { return false; } // true: paintLive again. A view that knows which part has moved asks for that part itself
    virtual bool typeNumber (int /*param*/) { return false; } // opens the field for this value where its number stands
    virtual void valuesChanged() {}
    virtual float aspect() const { return 1.6f; }        // width / height it wants, 0: all there is

    virtual std::vector<int> details() const;            // parameters without a control on the device; never the Mix, which may be none of the effect's own
    void refresh();                                      // values changed from outside
    void tick (float dt);                                // about 60 times a second
    void pop();                                          // the small jump when it is placed or chosen
    float in() const noexcept   { return in_; }          // smoothed levels for lamps and tubes
    float out() const noexcept  { return out_; }
    float glow() const noexcept { return power_.value; } // 0 off .. 1 on, gliding
    float takeNudge() noexcept  { return std::exchange (nudge, 0.0f); }      // how far a dial was turned since the last look: the light is pushed by it
    bool coarse = false;                                 // the sound needs the time: only larger steps of the light are drawn
    float nudge = 0.0f; int touched = -1, picked = -1; float touch = 0.0f;  // the dial under the hand, and how much of its value is shown; picked: the one a picture turned last
    juce::String title, note;                            // for a view that says itself what it is
    void say (const juce::String& n)                     { if (n != note) { note = n; body_ = {}; repaint(); } }
    // Sounds to begin with: the effect's own defaults, what the app suggests, what the player has kept.
    struct Start { juce::String name, use; bool own = false; };
    std::vector<Start> starts; int start = -1;           // which of them is heard; -1: it has been changed since
    std::function<void (int)> onStart, onStartMenu; std::function<void()> onKeep; juce::Rectangle<int> keepSpot; virtual void startsChanged() {}      // keepSpot: where the word stands that keeps the present sound
    juce::BorderSize<int> margin;                        // the light may go to the edge, everything else stays inside
    bool listed = false;                                 // All settings is open: the list stands at the right, where the large scale or the picture is otherwise
    virtual int listFrom() const                         { return getWidth() / 2; }          // where it begins
    juce::Rectangle<int> spot;                           // where the switch of the effect belongs
    bool  on() const            { return ctx.enabled == nullptr || ctx.enabled(); }

    void resized() override;
    void paint (juce::Graphics&) override;
    void lookAndFeelChanged() override                   { body_ = {}; repaint(); }      // another contrast

protected:
    Knob&       knob (int param);                        // made on first use
    Knob*       dial (int param) const                   { const auto i = knobs_.find (param); return i == knobs_.end() ? nullptr : i->second.get(); }
    Selector&   selector (int param);
    Selector*   key (int param) const                    { const auto i = selectors_.find (param); return i == selectors_.end() ? nullptr : i->second.get(); }
    FootSwitch& footSwitch();
    void covers (int param) { if (param >= 0) shown_.insert (param); } // controlled another way, by a handle for example
    void nameplate (juce::Graphics&, juce::Rectangle<float>, float height, juce::Justification = juce::Justification::centred) const;

private:
    std::map<int, std::unique_ptr<Knob>> knobs_;
    std::map<int, std::unique_ptr<Selector>> selectors_;
    std::unique_ptr<FootSwitch> foot_;
    std::set<int> shown_;
    juce::Image body_;
    material::Spring pop_, power_;
    float in_ = 0.0f, out_ = 0.0f;
};

using Maker = std::unique_ptr<DeviceView> (*) (Context);
std::unique_ptr<DeviceView> makeUnit (Context);          // the one surface for every effect and amp: Unit.cpp
// An effect as its card shows it. A delay or a reverb without a Mix of its own gets one behind its parameters, so that
// every index into the effect's own list goes on counting; `mix` is its place, or that of its own.
struct Card { const mr::EffectDef* def = nullptr; mr::OneMix one; int mix = -1; bool made = false; int binding() const { return one.own >= 0 ? one.own : mr::kOneMix; } };
const Card& cardOf (const mr::EffectDef&);
std::unique_ptr<DeviceView> makePage (Context);          // an instrument from the inside: Page.cpp
juce::String takeFiles (const Context&, const juce::StringArray&, int place);      // files of the player's go into an instrument, where they are heard at once; says what is wrong
class KeyStrip; std::unique_ptr<KeyStrip> makeKeys (DeviceView&);      // the keys on the screen: KeyStrip.h
juce::String said (const Context&, int param);           // a Decay without a unit whose effect says what it comes to ("Decay, s"): the time in words; empty: the dial speaks for itself
int headline (const mr::EffectInfo&);                     // the parameter that says most about an effect, -1: it has no dial
std::pair<juce::String, juce::String> valueParts (const mr::ParamSpec&, double);

juce::String text (const std::string&);
// The name of a parameter where there is little room: without what stands in brackets, without the channel that plays (it stands on the keys
// above), and for a few long ones the word of ShortNames.inc. Everywhere else a parameter has its full name.
juce::String shownName (const Context&, int param);
bool isSwitch (const mr::ParamSpec&);                    // on and off, whether it is told so or as two choices
juce::String format (const mr::ParamSpec&, double);
bool isDial (const mr::ParamSpec&);
} // namespace device
