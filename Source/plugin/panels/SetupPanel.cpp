// Everything about sound going in and out, on one page: which device, which
// channel is the instrument, which one the microphone, where it comes out.
//
// A choice that does not work leaves the sound as it was, and the page says why.
// A device that is pulled out stays chosen: it plays again when it is plugged in. Until
// then the input is off: what stands in on a laptop is a microphone in front of speakers.
// The same goes for devices the page has to choose by itself because another driver does not
// know the player's own.
#include "AboutPanel.h"
#include "../Posters.h"
#include "../PluginEditor.h"
#include "../brand/Logo.h"
#include "../Comfort.h"
#include "../DeviceNames.h"
#include "../PlayedLevel.h"
#include "../Light.h"
#include "SettingsSearch.h"

#include <map>
#include <numeric>
#include <set>

using namespace juce;
using theme::font;
using theme::strong;
using ui::slider;

namespace
{
using Setup = AudioDeviceManager::AudioDeviceSetup;

// Where instrument and voice are plugged in, as the interface counts from 0. -1: off.
struct Wish { int instrument = 0; bool stereo = false; int mic = -1; };

std::set<int> channelsOf (const Wish& w)
{
    std::set<int> s; if (w.instrument >= 0) { s.insert (w.instrument); if (w.stereo) s.insert (w.instrument + 1); }
    if (w.mic >= 0) s.insert (w.mic);
    return s;
}
BigInteger bitsOf (const Wish& w) { BigInteger b; for (const int c : channelsOf (w)) b.setBit (c); if (b.isZero()) b.setBit (0); return b; }   // with both off the device still runs

// The same wish on a device with fewer inputs. The instrument finds a place first.
Wish fit (Wish w, int inputs)
{
    const auto unused = [inputs] (int a, int b) { for (int i = 0; i < inputs; ++i) if (i != a && i != b) return i; return -1; };
    const bool sings = w.mic >= 0; if (w.mic >= inputs) w.mic = -1;
    if (w.instrument + (w.stereo ? 1 : 0) >= inputs)
    {
        w.stereo = w.stereo && inputs > 1; w.instrument = w.stereo ? 0 : unused (w.mic, -1);
        if (w.instrument < 0) { w.instrument = 0; w.mic = -1; }
    }
    if (sings && w.mic < 0 && ! w.stereo) w.mic = unused (w.instrument, -1);
    return w;
}

using hardware::similar;
using hardware::inWords;
bool several (const String& words) { return words.contains (" and "); }
String cannotOpen (const String& what, const String& reason = {}) { return what + " could not be opened" + reason + (several (what) ? ". They" : ". It") + " may be unplugged or used by another program."; }

// A Mac has Core Audio and nothing to choose: no list of drivers, no window of theirs, no word about them.
#if JUCE_MAC
constexpr bool kDrivers = false;
#else
constexpr bool kDrivers = true;
#endif
const char* const kOther = kDrivers ? " Choose another device or driver." : " Choose another device.";

// "Windows Audio (Low Latency Mode)" is too long for a list and for a sentence.
String shortName (const String& driver) { return driver.endsWith (" Mode)") ? driver.upToFirstOccurrenceOf (" (", false, false) + ", " + driver.fromFirstOccurrenceOf (" (", false, false).dropLastCharacters (6).toLowerCase() : driver; }

// Switches a MIDI input on or off. The answer is empty, or says why it did not work.
String switchMidi (AudioDeviceManager& m, const MidiDeviceInfo& d)
{
    const bool on = ! m.isMidiInputDeviceEnabled (d.identifier); m.setMidiInputDeviceEnabled (d.identifier, on);
    return m.isMidiInputDeviceEnabled (d.identifier) == on ? String() : d.name + " could not be opened. Another program may be using it.";
}

// The focus is shown to those who walk the page with the Tab key, and in the shape of what
// has it. A menu gives it back to its list "directly": then it was what it was before.
bool byKeys = true;
void focusCame (Component::FocusChangeType c) { if (c != Component::focusChangedDirectly) byKeys = c == Component::focusChangedByTabKey; }

struct Field : ComboBox
{
    explicit Field (ComboBox& q) : quiet (q) {}
    void paint (Graphics& g) override
    {
        getLookAndFeel().drawComboBox (g, getWidth(), getHeight(), isMouseOver (true) || isPopupActive(), 0, 0, 0, 0, quiet);
        if (const auto a = getLocalBounds().toFloat(); byKeys && hasKeyboardFocus (true)) { g.setColour (theme::ink); g.drawRoundedRectangle (a.reduced (0.75f), jmin (a.getHeight() * 0.5f, 17.0f) - 0.75f, 1.5f); }
    }
    void focusGained (FocusChangeType c) override  { focusCame (c); ComboBox::focusGained (c); }
    void mouseDown (const MouseEvent& e) override  { byKeys = false; repaint(); ComboBox::mouseDown (e); }
    ComboBox& quiet;            // one that never has the focus: the theme would draw a ring of another shape
};
struct Switch : ToggleButton
{
    Switch() { setPaintingIsUnclipped (true); }     // the ring lies 3 px around the switch, and that begins at the edge
    void paintButton (Graphics& g, bool over, bool down) override
    {
        ToggleButton::paintButton (g, over, down);
        if (byKeys && hasKeyboardFocus (true)) { g.setColour (theme::accent); g.drawRoundedRectangle (Rectangle<float> (38.0f, 22.0f).withCentre ({ 20.0f, (float) getHeight() * 0.5f }).expanded (3.25f), 14.25f, 1.5f); }
    }
    void focusGained (FocusChangeType c) override  { focusCame (c); ToggleButton::focusGained (c); }
};

class SetupPanel : public Panel, private ChangeListener, private Timer, private KeyListener
{
public:
    explicit SetupPanel (RigEditor& o) : owner_ (o), devices_ (standaloneApp().devices)
    {
        const auto add = [this] (auto& c, const char* name, const String& tip) { c.setName (name); c.setTitle (name); c.setTooltip (tip); addAndMakeVisible (c); };
        add (driver_, "Driver", "How the app talks to your audio interface. ASIO is usually the fastest");
        add (inDevice_, "Input device", "Where your instrument is plugged in");
        add (outDevice_, "Output device", "Where the sound comes out");
        add (rate_, "Sample rate", "48 kHz suits most rigs. Higher rates need more CPU");
        add (buffer_, "Buffer", "Smaller: the sound follows your playing faster. Larger: safer against crackles");
        add (instrument_, "Instrument input", "The input your guitar or bass is plugged into");
        add (kind_, "Instrument type", "What is plugged in");
        add (mic_, "Microphone input", "The input your microphone is plugged into");
        add (outputs_, "Output channels", "The outputs of your interface that carry the sound");

        for (auto* s : { &instGain_, &micGain_ }) { slider (*s, -24.0, 24.0, 0.1, 0.0); s->setTextValueSuffix (" dB"); }
        slider (master_, -40.0, 12.0, 0.1, 0.0); master_.setTextValueSuffix (" dB");
        slider (tuner_, 415.0, 466.0, 0.1, 440.0); tuner_.setTextValueSuffix (" Hz");
        add (instGain_, "Instrument gain", "Double-click for 0 dB"); add (micGain_, "Microphone gain", "Double-click for 0 dB");
        for (const int z : { 80, 90, 100, 110, 120, 130, 140, 150, 160 }) zoom_.addItem (String (z) + "%", z); zoom_.onChange = [this] { if (const int z = zoom_.getSelectedId(); z > 0 && z != roundToInt (owner_.rig.zoom.load() * 100.0f)) owner_.setZoom ((float) z / 100.0f); }; add (zoom_, "Zoom", theme::keys ("Size of the whole window. Ctrl+Plus and Ctrl+Minus do the same"));
        add (master_, "Output level", "Double-click for 0 dB"); add (tuner_, "Tuner reference", "The pitch of A4. Double-click for 440 Hz");

        const auto button = [&] (Button& b, const char* name, const char* tip, std::function<void()> fn) { b.setButtonText (name); b.onClick = std::move (fn); b.setMouseClickGrabsKeyboardFocus (false); add (b, name, tip); };
        const auto levels = [this] { applyLevels(); };
        button (instCut_, "Low cut 40 Hz", "Removes rumble below the lowest notes", levels);
        button (micCut_, "Low cut 80 Hz", "Removes handling noise and pops", levels);
        button (listen_, "Input on", "Off: nothing from the inputs is heard. Use it when speakers start to howl", [this] { auto& app = standaloneApp(); hushed_ = false; if (app.muteInput) app.muteInput (! listen_.getToggleState()); if (app.save) app.save(); fill(); });
        // Every control writes its own setting only: another one may stand where its slider does not reach.
        const auto global = [this] (auto set) { return [this, set] { if (filling_) return; owner_.rig.edit ([&] (mr::Engine& e) { auto g = e.globals(); set (g); e.setGlobals (g); }); unsaved_ = kQuiet; owner_.refresh(); }; };
        button (limiter_, "Limiter", "Keeps the output below clipping", global ([this] (mr::GlobalSettings& g) { g.limiter = limiter_.getToggleState(); }));
        // As the system asks for it, or as the player wants it here. 1: as the system, then on and off.
        for (auto* b : { &motion_, &contrast_ }) { const bool m = b == &motion_; b->addItem ("As system", 1); b->addItem (m ? "Less" : "High", 2); b->addItem (m ? "Full" : "Normal", 3); b->onChange = [this, b, m] { if (filling_ || b->getSelectedId() < 1) return; (m ? comfort::stillness : comfort::contrast) = comfort::wish (b->getSelectedId() - 1); comfort::apply(); owner_.comfortChanged(); if (standaloneApp().save) standaloneApp().save(); }; }
        button (help_, "Help line", "What the thing under the pointer does, in one line at the foot. Off: in a box beside it", [this] { owner_.rig.helpLine = help_.getToggleState(); if (standaloneApp().save) standaloneApp().save(); });
        button (cores_, "Several cores", "The rig is worked out on several cores at the same time. The sound is the same, the load is lower", [this] { owner_.rig.useCores (cores_.getToggleState()); cores_.setToggleState (owner_.rig.usesCores(), dontSendNotification); if (standaloneApp().save) standaloneApp().save(); });
        button (builtIns_, "Edit built-ins", "Save writes over the presets of the app as well. Right-click a preset to get the original back. Until version 1", [this] { owner_.rig.editBuiltIns = builtIns_.getToggleState(); if (standaloneApp().save) standaloneApp().save(); });
        button (even_, "Same loudness", "All presets are equally loud, however hard you play", [this] { owner_.rig.sameLevel = even_.getToggleState(); owner_.rig.edit ([this] (mr::Engine&) { owner_.rig.levelPreset(); }); });
        button (tails_, "Keep echo tails", "The echoes of the last preset fade away under the new one within two seconds", global ([this] (mr::GlobalSettings& g) { g.spillover = tails_.getToggleState(); }));
        button (host_, "Follow DAW tempo", "Echoes and drums use the tempo of the project", [this] { owner_.rig.setFollowHost (host_.getToggleState()); owner_.refresh(); });
        // Pedals and amps clean up with the guitar only when it comes in as loud as it does in reality.
        button (match_, kMatch, "Pedals clean up when you play softly only if your guitar comes in as loud as in reality. Play as hard as you ever do; the gain is then set for you", [this] { if (measure_.on()) { measure_.stop(); match_.setButtonText (kMatch); return; } measure_.start (5.0, true); match_.setButtonText ("Play as hard as you can"); });
        button (test_, "Test sound", "Plucks a string at the left, one at the right, then both", [this] { owner_.rig.chime(); });
        button (panel_, "Driver panel", "Opens the driver's own settings window", [this] { openDriverPanel(); });
        button (midi_, "MIDI inputs", "Choose which pedals and keyboards control the app", [this] { midiMenu(); });
        addAndMakeVisible (about_); about_.setName ("About"); about_.setMouseClickGrabsKeyboardFocus (false); about_.setTooltip ("The version, who made this, posters, and details for a report"); about_.onClick = [this] { showAbout(); };
        button (again_, "Set up step by step", "The questions of the first start: what you play, where it is plugged in, where you listen. Your rig stays as it is", [this] { owner_.welcome(); }); again_.setVisible (devices_ != nullptr); theme::role (again_, theme::Role::bare);
        status_.setName ("Status"); status_.setFont (theme::body()); status_.setJustificationType (Justification::topLeft); status_.setBorderSize ({}); status_.setMinimumHorizontalScale (0.95f); addAndMakeVisible (status_);

        const auto on = [] (ComboBox& c, std::function<void()> fn) { c.onChange = [&c, fn] { c.getProperties().set (kShown, c.getSelectedId()); fn(); }; };
        on (driver_, [this] { changeDriver(); });
        on (inDevice_, [this] { change (inDevice_.getText(), [this] (Setup& s) { s.inputDeviceName = chosen (inDevice_); if (sameDevice()) s.outputDeviceName = s.inputDeviceName; }); });
        on (outDevice_, [this] { change (outDevice_.getText(), [this] (Setup& s) { s.outputDeviceName = chosen (outDevice_); }); });
        on (rate_, [this] { change (rate_.getText(), [this] (Setup& s) { s.sampleRate = rate_.getSelectedId(); }); });
        on (buffer_, [this] { change ("a buffer of " + String (buffer_.getSelectedId()), [this] (Setup& s) { s.bufferSize = buffer_.getSelectedId(); }); });
        on (outputs_, [this] { change (outputs_.getText(), [this] (Setup& s) { s.useDefaultOutputChannels = false; s.outputChannels.clear(); s.outputChannels.setRange (outputs_.getSelectedId() - 1, 2, true); }); });
        on (instrument_, [this] { chooseInputs(); }); on (mic_, [this] { chooseInputs(); }); on (kind_, levels);
        instGain_.onValueChange = levels; micGain_.onValueChange = levels;
        master_.onValueChange = global ([this] (mr::GlobalSettings& g) { g.outputGainDb = (float) master_.getValue(); }); tuner_.onValueChange = global ([this] (mr::GlobalSettings& g) { g.tunerReferenceHz = (float) tuner_.getValue(); });

        // The Tab key walks one card after the other, from top to bottom.
        int order = 0; for (auto* c : std::initializer_list<Component*> { &host_, &driver_, &inDevice_, &outDevice_, &rate_, &buffer_, &test_, &panel_, &midi_, &listen_, &instrument_, &kind_, &instGain_, &instCut_, &mic_, &micGain_, &micCut_, &match_, &outputs_, &master_, &tuner_, &limiter_, &tails_, &zoom_, &motion_, &contrast_, &even_, &help_, &cores_, &builtIns_ }) c->setExplicitFocusOrder (++order);
        about_.setExplicitFocusOrder (++order); again_.setExplicitFocusOrder (++order); search_.setExplicitFocusOrder (++order);

        // Added last: the page's own controls keep their places in the list of its children.
        add (motion_, "Motion", "Less: the light stays where it is, and nothing slides or springs. As system: what " + String (kDrivers ? "Windows says under Animation effects" : "macOS says under Reduce motion"));
        add (contrast_, "Contrast", "High: no light, and an edge around everything that can be pressed. As system: on with " + String (kDrivers ? "a contrast theme of Windows" : "Increase contrast of macOS"));
        search_.setName ("Search settings"); search_.setTitle ("Search settings"); search_.setTooltip (theme::keys ("Finds every setting of the app (Ctrl+F)")); search_.setFont (theme::body()); search_.setIndents (34, 0); search_.setJustification (Justification::centredLeft); search_.setTextToShowWhenEmpty ("Search settings", theme::faint); search_.addKeyListener (this); search_.onTextChange = [this] { lookFor(); }; addAndMakeVisible (search_); addChildComponent (clear_);
        found_.onGo = [this] (const settings::Entry& e) { go (e); }; addChildComponent (found_); listSettings();

        for (auto* c : std::initializer_list<Component*> { &driver_, &inDevice_, &outDevice_, &rate_, &buffer_, &outputs_, &test_, &panel_, &midi_, &listen_ }) c->setVisible (devices_ != nullptr && (kDrivers || (c != &driver_ && c != &panel_)));
        host_.setVisible (devices_ == nullptr);
        if (devices_ != nullptr) { devices_->addChangeListener (this); gone_ = ! missing (choice()).isEmpty(); guard(); }
        fill();
    }
    ~SetupPanel() override { search_.removeKeyListener (this); if (devices_ != nullptr && standaloneApp().devices == devices_) devices_->removeChangeListener (this); }

    void sync() override { error_ = {}; watchTape(); search_.setText ({}, true); fill(); }
    void search (const String& words) override { search_.setText (words, true); search_.grabKeyboardFocus(); }
    String words() override { return search_.getText(); }

    void tick() override
    {
        const auto& app = standaloneApp();
        if (devices_ != nullptr && (running() != ran_ || (app.inputMuted && app.inputMuted() == listen_.getToggleState()))) fill();      // it has stopped by itself, or plays again; the input is switched at the top of the window as well
        if (devices_ == nullptr && inputsOfTrack() != ins_) fill();      // the DAW has made the track mono or stereo
        if (tapeCut (false)) fill();
        returnKeys();
        if (unsaved_ > 0 && ! isMouseButtonDownAnywhere() && --unsaved_ == 0 && app.save) app.save();
        const auto& m = owner_.rig.meters(); const float on = devices_ == nullptr || ran_ ? 1.0f : 0.0f;
        const auto fall = [on] (float& v, float now) { v = jmax (on * now, v * 0.90f); };
        fall (levels_[0], jmax (m.input[0].load(), m.input[1].load())); fall (levels_[1], m.input[2].load()); fall (levels_[2], jmax (m.output[0].load(), m.output[1].load()));
        // The gain that was kept for this interface may come back by itself.
        { const auto& c = owner_.rig.inputs(); if (! instGain_.isMouseButtonDown() && std::abs (instGain_.getValue() - (double) c.instrumentDb) > 0.05) instGain_.setValue (c.instrumentDb, dontSendNotification); if (! micGain_.isMouseButtonDown() && std::abs (micGain_.getValue() - (double) c.micDb) > 0.05) micGain_.setValue (c.micDb, dontSendNotification); }
        if (measure_.on())
        {
            // Five seconds, counted from the first note.
            const bool over = measure_.step (on * jmax (m.input[0].load(), m.input[1].load()), 1.0 / 30.0); if (measure_.begun()) match_.setButtonText ("Play as hard as you can   " + String (measure_.seconds()));
            if (over) { match_.setButtonText (kMatch); const double was = instGain_.getValue(), to = howhard::Measure::gain (measure_.top(), howhard::kInstrument, (float) was); instGain_.setValue (to, sendNotificationSync); owner_.message (std::abs (to - was) < 0.5 ? String ("Your level was right already") : "Gain set to " + String (to, 1) + " dB. Pedals now answer your touch as they should"); }
        }
        // The meters again when a mark more or less is lit, and the ring around what the search has found while it fades.
        for (size_t i = 0; i < meters_.size(); ++i) if (const int now = roundToInt (jlimit (0.0f, 1.0f, 1.0f + Decibels::gainToDecibels (levels_[i], -54.0f) / 54.0f) * meters_[i].getWidth() / 5.0f); now != marks_[i]) { marks_[i] = now; repaint (meters_[i].toNearestInt().expanded (2)); }
        if (shows_ > 0 && --shows_ % 2 == 0) { repaint(); if (shows_ == 0) shown_ = nullptr; }
        // The output level also stands at the top of the window.
        const auto g = owner_.rig.edit ([] (mr::Engine& e) { return e.globals(); });
        if (! master_.isMouseButtonDown (true)) master_.setValue (g.outputGainDb, dontSendNotification);
    }

    void visibilityChanged() override { if (! isVisible() && unsaved_ > 0) { unsaved_ = 0; if (standaloneApp().save) standaloneApp().save(); } }
    void focusOfChildComponentChanged (FocusChangeType) override { repaint(); }     // the ring of a switch reaches beyond it
    void lookAndFeelChanged() override { search_.setTextToShowWhenEmpty ("Search settings", theme::faint); repaint(); }

    void resized() override
    {
        labels_.clear(); cards_.clear();
        auto page = getLocalBounds().withSizeKeepingCentre (jmin (1240, getWidth()), getHeight()); auto top = page.removeFromTop (theme::control); again_.setBounds (top.removeFromRight (150)); head_ = top; if (again_.isVisible()) top.removeFromRight (theme::space::l); else top = top.withRight (page.getRight()); search_.setBounds (top.removeFromRight (jmin (300, top.getWidth() - 130)).toNearestInt()); clear_.place (search_.getBounds()); page.removeFromTop (theme::space::xl);
        found_.setBounds (page); auto r = page.toFloat(); const float gap = r.getWidth() > 1100.0f ? 64.0f : 28.0f, w = (r.getWidth() - 2 * gap) / 3.0f; const bool narrow = w < 330.0f;
        for (int i = 0; i < 3; ++i) { cards_.push_back (r.removeFromLeft (w)); r.removeFromLeft (gap); }
        const float row = 36.0f, space = jlimit (6.0f, 12.0f, (r.getHeight() - 60.0f - 9.0f * row) / 9.0f);
        constexpr float kSwitch = 146.0f;        // the switches of the inputs stand in one column
        const auto inside = [&] (int i) { auto a = cards_[(size_t) i]; a.removeFromTop (40.0f); return a; };
        const auto line = [&] (Rectangle<float>& a, const char* name, float side) { auto l = a.removeFromTop (row); a.removeFromTop (space); labels_.push_back ({ l.removeFromLeft (side), name }); return l.toNearestInt(); };
        // The track begins under the left edge of the fields; the knob needs its room beside it.
        const auto track = [] (Slider& s, Rectangle<int> a) { s.setBounds (a.withLeft (a.getX() - 12)); };
        const auto two = [] (Rectangle<int> a, Component& left, Component& right, float share) { const int n = roundToInt ((float) (a.getWidth() - 6) * share); left.setBounds (a.removeFromLeft (n)); a.removeFromLeft (6); right.setBounds (a); };
        // A level with the switch for the low cut behind it.
        const auto level = [&] (Rectangle<float>& a, Rectangle<float>& meter, Component* cut) { auto l = a.removeFromTop (row); a.removeFromTop (space); if (cut != nullptr) { cut->setBounds (l.removeFromRight (kSwitch).toNearestInt()); l.removeFromRight (14.0f); } meter = l.withSizeKeepingCentre (l.getWidth(), 4.0f); };

        auto a = inside (0); const float side = narrow ? 70.0f : 84.0f, wide = narrow ? 76.0f : 84.0f;
        if (devices_ != nullptr)
        {
            if (kDrivers) driver_.setBounds (line (a, "Driver", side)); inDevice_.setBounds (line (a, sameDevice() ? "Device" : "Input", side)); outDevice_.setVisible (! sameDevice()); if (! sameDevice()) outDevice_.setBounds (line (a, "Output", side));
            two (line (a, "Rate, buffer", side), rate_, buffer_, 0.44f);
            auto b = a.removeFromTop (row).toNearestInt(); const int each = kDrivers ? (b.getWidth() - 12) / 3 : (b.getWidth() - 6) / 2; test_.setBounds (b.removeFromLeft (each)); midi_.setBounds (b.removeFromRight (each)); panel_.setBounds (b.reduced (6, 0));
            a.removeFromTop (6.0f);
            listen_.setBounds (cards_[1].withHeight (28.0f).removeFromRight (kSwitch).toNearestInt());
        }
        else { host_.setBounds (a.removeFromTop (row).toNearestInt()); a.removeFromTop (8.0f); }
        status_.setBounds (a.toNearestInt()); say();

        auto b = inside (1);
        two (line (b, "Instrument", wide), instrument_, kind_, 0.5f); track (instGain_, line (b, "Gain", wide)); level (b, meters_[0], &instCut_);
        b.removeFromTop (4.0f);
        mic_.setBounds (line (b, "Microphone", wide)); track (micGain_, line (b, "Gain", wide)); level (b, meters_[1], &micCut_);
        b.removeFromTop (4.0f); match_.setBounds (line (b, "Match", wide));

        auto c = inside (2);
        if (devices_ != nullptr) outputs_.setBounds (line (c, "Channels", wide));
        track (master_, line (c, "Level", wide)); level (c, meters_[2], nullptr); track (tuner_, line (c, "Tuner A4", wide));
        two (c.removeFromTop (row).toNearestInt(), limiter_, tails_, 0.42f); c.removeFromTop (space);
        zoom_.setVisible (devices_ != nullptr); if (devices_ != nullptr) zoom_.setBounds (line (c, "Zoom", wide)); motion_.setBounds (line (c, "Motion", wide)); contrast_.setBounds (line (c, "Contrast", wide)); two (c.removeFromTop (row).toNearestInt(), even_, help_, 0.5f); two (c.removeFromTop (row).toNearestInt(), cores_, builtIns_, 0.5f);

        lowest_ = jmax (cores_.getBottom(), match_.getBottom(), midi_.getBottom() + 60);
        about_.setBounds (getWidth() - 112, getHeight() - 48, 100, 32); about_.setVisible (getHeight() - 48 > lowest_ + 8); if (aboutView_ != nullptr) aboutView_->setBounds (getLocalBounds());
        // A long device name is cut off with dots, not pressed together; the tip has all of it.
        for (auto* f : { &inDevice_, &outDevice_ }) for (auto* t : f->getChildren()) if (auto* l = dynamic_cast<Label*> (t)) l->setMinimumHorizontalScale (0.9f);
    }

    void paint (Graphics& g) override
    {
        theme::write (g, "Settings", head_.toFloat(), theme::title(), theme::ink);
        { const auto f = search_.getBounds().toFloat(); g.setColour (theme::field (search_.isMouseOver (true))); g.fillRoundedRectangle (f, 17.0f); theme::edged (g, f, 17.0f); if (search_.hasKeyboardFocus (true)) theme::keysHere (g, f, 17.0f); const Point<float> c (f.getX() + 18.0f, f.getCentreY() - 1.0f); g.setColour (theme::faint); g.drawEllipse (Rectangle<float> (10.5f, 10.5f).withCentre (c), 1.6f); g.drawLine (c.x + 4.0f, c.y + 4.0f, c.x + 7.8f, c.y + 7.8f, 1.8f); }
        if (shown_ != nullptr && shows_ > 0) { g.setColour (theme::ink.withAlpha (jmin (1.0f, (float) shows_ / 20.0f))); const auto a = shown_->getBounds().toFloat().expanded (4.0f); g.drawRoundedRectangle (a, jmin (20.0f, a.getHeight() * 0.5f), 2.0f); }
        // The name of the app at the foot, where there is nothing else.
        if (const auto foot = Rectangle<float> ((float) head_.getX(), (float) getHeight() - 44.0f, 360.0f, 24.0f); foot.getY() > (float) lowest_ + 12.0f) { const float w = brand::drawName (g, foot, theme::ink); auto rest = foot.withTrimmedLeft (w + 18.0f).withWidth (420.0f); rest.removeFromLeft (brand::drawMark (g, brand::Mark::yhk, rest.withTrimmedTop (2.0f)) + 14.0f); theme::write (g, String (brand::version) + "     " + brand::rights(), rest.withTrimmedTop (5.0f), theme::caption(), theme::faint); }
        const char* titles[] { devices_ != nullptr ? "Audio device" : "DAW", "Inputs", "Output" };
        for (size_t i = 0; i < cards_.size(); ++i)
        {
            theme::write (g, titles[i], cards_[i].withHeight (28.0f), theme::heading(), theme::ink);
        }
        g.setColour (theme::dim); g.setFont (theme::body()); for (const auto& [a, t] : labels_) g.drawFittedText (t, a.toNearestInt(), Justification::centredLeft, 1, 0.85f);

        for (int i = 0; i < 3; ++i)
        {
            const auto a = meters_[(size_t) i]; if (! a.isEmpty()) theme::meter (g, a, 1.0f + Decibels::gainToDecibels (levels_[(size_t) i], -54.0f) / 54.0f);
        }
    }

private:
    static constexpr int kStereo = 1000;                 // numbers of the stereo pairs in the list, behind every single input
    static constexpr const char* kShown = "shown";       // what a list was last set to
    static constexpr int kQuiet = 15;                    // ticks without a change before levels are saved, half a second
    static constexpr int kPaint = 40;                    // ms for the notice to appear before a driver is closed
    static constexpr int kRest = 1500;                   // ms between two drivers: JUCE waits as long, but holds up the window

    // --- what there is ---------------------------------------------------------
    static String chosen (const ComboBox& c) { return c.getSelectedId() == 1 ? String() : c.getText(); }
    AudioIODeviceType* typeNamed (const String& name) const { for (auto* t : devices_->getAvailableDeviceTypes()) if (t->getTypeName() == name) return t; return nullptr; }
    bool sameDevice() const { auto* t = devices_ != nullptr ? devices_->getCurrentDeviceTypeObject() : nullptr; return t != nullptr && ! t->hasSeparateInputsAndOutputs(); }
    bool running() const { auto* d = devices_->getCurrentAudioDevice(); return d != nullptr && d->isPlaying(); }
    String situation() const { const auto s = devices_->getAudioDeviceSetup(); return devices_->getCurrentAudioDeviceType() + "|" + s.inputDeviceName + "|" + s.outputDeviceName + "|" + String ((int) running()); }

    // What the player chose last. It is not always what runs: the device may be missing.
    struct Choice { String type; Setup setup; };
    Choice choice() const
    {
        Choice c { devices_->getCurrentAudioDeviceType(), devices_->getAudioDeviceSetup() }; const auto x = devices_->createStateXml(); if (x == nullptr) return c;
        const auto both = x->getStringAttribute ("audioDeviceName"); auto& s = c.setup; c.type = x->getStringAttribute ("deviceType");
        s.inputDeviceName = x->getStringAttribute ("audioInputDeviceName", both); s.outputDeviceName = x->getStringAttribute ("audioOutputDeviceName", both);
        s.sampleRate = x->getDoubleAttribute ("audioDeviceRate"); s.bufferSize = x->getIntAttribute ("audioDeviceBufferSize"); s.useDefaultInputChannels = s.useDefaultOutputChannels = false;
        s.inputChannels.parseString (x->getStringAttribute ("audioDeviceInChans", "11"), 2); s.outputChannels.parseString (x->getStringAttribute ("audioDeviceOutChans", "11"), 2);
        return c;
    }
    bool usesChoice() const { const auto c = choice(); const auto s = devices_->getAudioDeviceSetup(); return c.type == devices_->getCurrentAudioDeviceType() && c.setup.inputDeviceName == s.inputDeviceName && c.setup.outputDeviceName == s.outputDeviceName; }
    StringArray missing (const Choice& c) const
    {
        StringArray n; auto* t = typeNamed (c.type);
        for (const bool input : { true, false }) if (const auto& name = input ? c.setup.inputDeviceName : c.setup.outputDeviceName; name.isNotEmpty() && (t == nullptr || ! t->getDeviceNames (input).contains (name))) n.add (name);
        return n;
    }

    // Whether the player's own devices run, and not some that JUCE or this page has found.
    bool own() const { return usesChoice() && ! unsure_; }
    void sure() { unsure_ = false; lacking_ = {}; }

    int inputsOfTrack() const { return jmax (0, owner_.rig.getMainBusNumInputChannels()); }

    // Which channels of the interface reach the rig, lowest first.
    static std::vector<int> listOf (const BigInteger& b) { std::vector<int> r; for (int i = 0; i <= b.getHighestBit(); ++i) if (b[i]) r.push_back (i); return r; }
    std::vector<int> active() const
    {
        if (devices_ == nullptr) { std::vector<int> all ((size_t) inputsOfTrack()); std::iota (all.begin(), all.end(), 0); return all; }
        auto* d = devices_->getCurrentAudioDevice(); return d != nullptr ? listOf (d->getActiveInputChannels()) : std::vector<int>();
    }

    // The processor counts the open channels, the player counts the sockets. While another
    // device stands in for a missing one, the processor's numbers still belong to the missing one.
    void learn()
    {
        const auto from = devices_ == nullptr || usesChoice() ? active() : listOf (choice().setup.inputChannels); if (from.empty()) return;
        const auto& c = owner_.rig.inputs(); const auto socket = [&from] (int i, int before) { return i < 0 ? -1 : i < (int) from.size() ? from[(size_t) i] : before; };
        wish_ = { socket (c.instrument, wish_.instrument), c.stereo, socket (c.mic, wish_.mic) };
    }
    void route() { route (active()); }
    void route (const std::vector<int>& now)
    {
        const auto index = [&now] (int c) { const auto f = std::find (now.begin(), now.end(), c); return c >= 0 && f != now.end() ? (int) (f - now.begin()) : -1; };
        auto c = owner_.rig.inputs(); c.instrument = index (wish_.instrument); c.stereo = wish_.stereo && c.instrument >= 0 && index (wish_.instrument + 1) == c.instrument + 1; c.mic = index (wish_.mic); owner_.rig.setInputs (c);
    }

    // Another device stands in for the chosen one. On a laptop that is its microphone in front
    // of its speakers, and through an amplifier that howls. The input stays off until the
    // player's own device is back or the player switches it on.
    void guard (bool back = false)
    {
        const auto& app = standaloneApp(); if (! app.inputMuted || ! app.muteInput) return;
        const bool mine = own(), standIn = ! mine && running();
        if (standIn && ! stoodIn_ && ! app.inputMuted()) { app.muteInput (true); hushed_ = true; }
        if (mine) { if (hushed_ && back && running()) app.muteInput (false); hushed_ = false; }
        stoodIn_ = standIn;
    }
    // The player has switched the input on, here or at the top of the window: what runs is his now.
    void agree() { if (inputOff()) return; hushed_ = false; if (unsure_) { sure(); stoodIn_ = false; } }
    bool inputOff() const { const auto& app = standaloneApp(); return app.inputMuted && app.inputMuted(); }

    // --- changes ---------------------------------------------------------------
    void begin() { learn(); error_ = {}; watchTape(); }

    // A recording has one sample rate, so another one ends it, whether the player has changed it or
    // a device that stands in. changing: something has been done to the device; otherwise the rate tells.
    void watchTape() { cut_ = false; taping_ = owner_.rig.recorder.recording(); tapeRate_ = owner_.rig.getSampleRate(); }
    bool tapeCut (bool changing)
    {
        const double rate = owner_.rig.getSampleRate(); const bool now = owner_.rig.recorder.recording(), ended = std::exchange (taping_, now) && ! now && (changing || rate != tapeRate_);
        tapeRate_ = rate; cut_ = cut_ || ended; return ended;
    }

    // While channels move, the microphone must not come out of the amplifier.
    struct Hush
    {
        explicit Hush (RigProcessor& r) : rig (r), kept (r.inputs()) { auto c = kept; c.instrument = c.mic = -1; rig.setInputs (c); }
        ~Hush() { rig.setInputs (kept); }
        RigProcessor& rig; InputChoice kept;
    };

    // Opens what was chosen. If that fails, the sound goes on as before.
    bool tryOpen (const Setup& next, const String& what, const String& wayBack = {}, bool afresh = false)
    {
        const Hush hush (owner_.rig); auto before = devices_->getAudioDeviceSetup(); const bool ran = running();
        if (afresh || ! ran) devices_->closeAudioDevice();      // one that has died would be taken for open
        const auto why = devices_->setAudioDeviceSetup (next, true).replaceCharacters ("\r\n", "  ").trim(); if (why.isEmpty()) return true;

        before.useDefaultInputChannels = before.useDefaultOutputChannels = false;
        const bool back = ran && devices_->setAudioDeviceSetup (before, false).isEmpty();
        if (why.containsIgnoreCase ("sample rate") && back) error_ = String ("These two devices have no sample rate in common, so nothing was changed. To change both, set ") + (next.inputDeviceName != before.inputDeviceName ? "Output" : "Input") + " to None first.";
        else
        {
            const bool plain = why.startsWith ("Couldn't") || why.startsWith ("Can't open"), setting = ran && next.inputDeviceName == before.inputDeviceName && next.outputDeviceName == before.outputDeviceName;
            const auto reason = plain ? String() : " (" + why.trimCharactersAtEnd (".!") + ")";      // when it says more than we do
            error_ = why.startsWith ("No such device") ? inWords (what) + " is not connected." : setting ? "The device does not accept " + what + reason + "." : cannotOpen (inWords (what), reason);
            error_ << (back ? " The previous setting stays." : wayBack.isNotEmpty() ? " Choose another device, or go back to " + wayBack + "." : String (kOther));
        }
        return false;
    }

    // Puts instrument and microphone on inputs that the device has.
    void place()
    {
        auto* d = devices_->getCurrentAudioDevice(); if (d == nullptr) return;
        const int ins = d->getInputChannelNames().size(), outs = d->getOutputChannelNames().size(); const auto name = d->getName(); auto s = devices_->getAudioDeviceSetup(); bool again = false;
        const auto w = fit (wish_, ins);
        if (ins > 0 && ! allOpen (w)) { s.useDefaultInputChannels = false; s.inputChannels = bitsOf (w); again = true; }
        if (outs > 0 && d->getActiveOutputChannels().isZero()) { s.useDefaultOutputChannels = false; s.outputChannels.clear(); s.outputChannels.setRange (0, 2, true); again = true; }
        if (again && ! tryOpen (s, name)) return;
        if (ins > 0) { wish_ = w; route(); }
    }
    bool allOpen (const Wish& w) const { const auto now = active(); for (const int c : channelsOf (w)) if (std::find (now.begin(), now.end(), c) == now.end()) return false; return true; }

    // An interface that was used before gets its cables back where they were.
    void recall (Setup& s) { if (const auto f = sockets_.find (s.inputDeviceName); f != sockets_.end()) wish_ = f->second; s.useDefaultInputChannels = false; s.inputChannels = bitsOf (wish_); }

    template <typename Fn> void change (const String& what, Fn&& fn)
    {
        if (filling_ || devices_ == nullptr || busy_.isNotEmpty()) return;
        begin(); const auto before = devices_->getAudioDeviceSetup(); const bool standIn = ! usesChoice(); auto s = before; fn (s);
        if (standIn || s.inputDeviceName != before.inputDeviceName) recall (s);
        if (s.outputDeviceName != before.outputDeviceName) { s.useDefaultOutputChannels = false; s.outputChannels.clear(); s.outputChannels.setRange (0, 2, true); }
        if (tryOpen (s, what)) { if (s.inputDeviceName != before.inputDeviceName || s.outputDeviceName != before.outputDeviceName) sure(); place(); }
        done();
    }

    // Two drivers do not share the hardware well: the old one is closed, and after a rest the
    // new one opens. The window stays alive meanwhile and says what is going on.
    void changeDriver()
    {
        if (filling_ || devices_ == nullptr || busy_.isNotEmpty()) return;
        const auto& types = devices_->getAvailableDeviceTypes(); const int i = driver_.getSelectedId() - 1; if (! isPositiveAndBelow (i, types.size())) return;
        auto* t = types[i]; const auto to = t->getTypeName(), from = devices_->getCurrentAudioDeviceType(); if (to == from) return;
        begin(); t->scanForDevices(); if (findsNone (*t, from)) { done(); return; }

        next_ = to; before_ = from; rateBefore_ = devices_->getAudioDeviceSetup().sampleRate; busy_ = "Changing to " + shortName (to) + ". The sound comes back in a moment.";
        fill(); startTimer (kPaint);
    }
    void timerCallback() override
    {
        stopTimer(); if (devices_->getCurrentAudioDevice() != nullptr) { devices_->closeAudioDevice(); startTimer (kRest); return; }
        const auto to = next_, from = before_; busy_ = next_ = {}; missed_ = false; auto* t = typeNamed (to); if (t == nullptr) { done(); return; }
        t->scanForDevices(); stoodIn_ = false;                  // something may have been pulled out or plugged in meanwhile
        if (findsNone (*t, from)) standBy (devices_->createStateXml()); else enter (*t, from);
        done();
    }
    bool findsNone (AudioIODeviceType& t, const String& from)
    {
        if (! t.getDeviceNames (true).isEmpty() || ! t.getDeviceNames (false).isEmpty()) return false;
        error_ = shortName (t.getTypeName()) + " finds no device, so " + shortName (from) + " stays in use. Install the driver of your interface and try again."; return true;
    }

    // The player's devices under the names of this driver. Those it does not know go into "lacking".
    Setup sameIn (AudioIODeviceType& t, StringArray& lacking) const
    {
        Setup s; bool known = true; const bool two = t.hasSeparateInputsAndOutputs(); const auto& first = lastIn_.isEmpty() && ! two ? lastOut_ : lastIn_;
        if (first.isNotEmpty() || ! two) { s.inputDeviceName = similar (t.getDeviceNames (true), first, t.getDefaultDeviceIndex (true), known); if (! known) lacking.add (first); }     // without an input it stays without
        if (two) { s.outputDeviceName = similar (t.getDeviceNames (false), lastOut_, t.getDefaultDeviceIndex (false), known); if (! known) lacking.add (lastOut_); } else s.outputDeviceName = s.inputDeviceName;
        s.sampleRate = rateBefore_; s.useDefaultOutputChannels = false; s.outputChannels.setRange (0, 2, true); return s;
    }

    // Goes over to a driver. In this order: what the player has heard there before, his devices under
    // their names there, what he has used there and is away now. If all that fails, whatever there is:
    // it was not his choice, so the input stays off until he agrees.
    void enter (AudioIODeviceType& t, const String& from)
    {
        const auto to = t.getTypeName(); StringArray lacking; Setup s = sameIn (t, lacking); const auto u = used_.find (to); sure();
        if (u != used_.end())
        {
            const auto& before = u->second.setup; const bool here = missing ({ to, before }).isEmpty(), heard = u->second.heard || (lacking.isEmpty() && before.inputDeviceName == s.inputDeviceName);
            if (here && (heard || ! lacking.isEmpty())) { s = before; unsure_ = ! heard; lacking = {}; }
            else if (! here && heard && ! lacking.isEmpty()) { s = before; recall (s); waitFor (to, s); return; }
        }
        if (! lacking.isEmpty()) { unsure_ = true; offered_ = false; lacking_ = inWords (lacking); }
        recall (s);
        {
            const Hush hush (owner_.rig); devices_->setCurrentAudioDeviceType (to, false); devices_->closeAudioDevice();      // JUCE opens the first one it finds: not for long, and never as the choice
            if (! tryOpen (s, inWords ({ s.inputDeviceName, s.outputDeviceName }), shortName (from))) sure(); else guard (true);
        }
        if (running()) place();
    }

    // Makes a device the choice that is not there. As at the start of the app, another one stands in.
    void waitFor (const String& type, const Setup& s)
    {
        auto x = devices_->createStateXml(); if (x == nullptr) x = std::make_unique<XmlElement> ("DEVICESETUP");
        x->removeAttribute ("audioDeviceName"); x->setAttribute ("deviceType", type); x->setAttribute ("audioInputDeviceName", s.inputDeviceName); x->setAttribute ("audioOutputDeviceName", s.outputDeviceName);
        x->setAttribute ("audioDeviceRate", s.sampleRate); x->setAttribute ("audioDeviceBufferSize", s.bufferSize); x->setAttribute ("audioDeviceInChans", s.inputChannels.toString (2)); x->setAttribute ("audioDeviceOutChans", s.outputChannels.toString (2));
        standBy (std::move (x)); if (usesChoice()) place(); else route (listOf (s.inputChannels));
    }
    void standBy (std::unique_ptr<XmlElement> x) { const Hush hush (owner_.rig); devices_->initialise (jmax (1, inputsOfTrack()), jmax (1, owner_.rig.getMainBusNumOutputChannels()), x.get(), true); guard (true); }

    // The buffer is set in the driver's own window as well: open with what it says now. Some
    // drivers return only when that window is closed, and until then the device must live.
    void openDriverPanel()
    {
        auto* d = devices_ != nullptr ? devices_->getCurrentAudioDevice() : nullptr; if (busy_.isNotEmpty() || d == nullptr || ! d->hasControlPanel()) return;
        begin(); const String name = d->getName(), was = situation(); busy_ = "The driver's own window is open. Close it to go on here."; fill();
        const SafePointer<SetupPanel> here (this); const bool changed = d->showControlPanel(); if (here == nullptr) return;
        busy_ = {}; if (std::exchange (missed_, false)) changeListenerCallback (nullptr);
        if (changed && situation() == was) { auto s = devices_->getAudioDeviceSetup(); s.bufferSize = 0; if (tryOpen (s, name, {}, true)) place(); }
        done();
    }

    void chooseInputs()
    {
        if (filling_ || busy_.isNotEmpty()) return;
        const int i = instrument_.getSelectedId(), m = mic_.getSelectedId(); const bool stereo = i >= kStereo; const Wish w { stereo ? i - kStereo : i - 2, stereo, m - 2 }, before = wish_; error_ = {}; watchTape();
        if (channelsOf (w).size() > 2) { error_ = "Only two inputs can be used at once. To add a microphone, choose a single input for the instrument."; done(); return; }
        const bool standIn = devices_ != nullptr && ! usesChoice(); wish_ = w;
        if (devices_ != nullptr && ! channelsOf (w).empty() && (standIn || ! allOpen (w)))
        {
            auto s = devices_->getAudioDeviceSetup(); s.useDefaultInputChannels = false; s.inputChannels = bitsOf (w);
            if (! tryOpen (s, "this input")) wish_ = before;
        }
        route(); done();
    }

    void applyLevels()
    {
        if (filling_) return; auto c = owner_.rig.inputs(); unsaved_ = kQuiet;
        c.kind = kind_.getSelectedId() == 2 ? mr::SourceKind::bass : kind_.getSelectedId() == 3 ? mr::SourceKind::line : mr::SourceKind::guitar;
        c.instrumentDb = (float) instGain_.getValue(); c.instrumentCut = instCut_.getToggleState(); c.micDb = (float) micGain_.getValue(); c.micCut = micCut_.getToggleState(); owner_.rig.setInputs (c);
    }

    void midiMenu()
    {
        PopupMenu m; const auto all = MidiInput::getAvailableDevices(); if (all.isEmpty()) m.addItem (-1, "No MIDI device found", false);
        for (int i = 0; i < all.size(); ++i) m.addItem (i + 1, all[i].name, true, devices_ != nullptr && devices_->isMidiInputDeviceEnabled (all[i].identifier));
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (midi_), [safe = SafePointer<SetupPanel> (this), all] (int r)
        { if (safe == nullptr || r <= 0 || safe->devices_ == nullptr) return; safe->error_ = switchMidi (*safe->devices_, all[r - 1]); safe->done(); });
    }

    // Devices come and go. The chosen one takes over again when it is back.
    void changeListenerCallback (ChangeBroadcaster*) override
    {
        if (busy_.isNotEmpty()) { missed_ = true; return; }
        agree(); tapeCut (true); const bool was = gone_; gone_ = ! missing (choice()).isEmpty();
        if (auto* t = devices_->getCurrentDeviceTypeObject(); t != nullptr && lacking_.isNotEmpty())
        {
            // This driver did not know the player's interface. Now it does, so it had only been unplugged.
            StringArray lacking; auto s = sameIn (*t, lacking); const bool now = lacking.isEmpty();
            if (now && ! std::exchange (offered_, now)) { error_ = {}; recall (s); if (tryOpen (s, inWords ({ s.inputDeviceName, s.outputDeviceName }))) { sure(); place(); guard (true); } done(); return; }
            offered_ = now;
        }
        if (was && ! gone_)
        {
            const auto c = choice(); error_ = {}; if (devices_->getCurrentAudioDeviceType() != c.type) { const Hush hush (owner_.rig); devices_->closeAudioDevice(); devices_->setCurrentAudioDeviceType (c.type, false); }
            tryOpen (c.setup, inWords ({ c.setup.inputDeviceName, c.setup.outputDeviceName }), {}, true); guard (true); done();
        }
        else { guard(); fill(); }
    }

    void done()
    {
        tapeCut (true);
        if (devices_ != nullptr) { errorAt_ = situation(); gone_ = ! missing (choice()).isEmpty(); guard(); }
        unsaved_ = 0; if (standaloneApp().save) standaloneApp().save(); fill();
    }

    // --- showing ---------------------------------------------------------------
    // Four names can be too long for the smallest window. The lists show what runs anyway.
    void say()
    {
        AttributedString s; s.setWordWrap (AttributedString::byWord); s.append (said_, status_.getFont()); TextLayout t; if (brief_.isNotEmpty()) t.createLayout (s, (float) status_.getWidth());
        status_.setText (t.getHeight() > (float) status_.getHeight() + 1.0f ? brief_ : said_, dontSendNotification);
    }

    // Sets problem_ when there is something to do about it, and brief_ when there is a shorter way to say it.
    String status (AudioIODevice* d, const Setup& s)
    {
        const auto c = choice(); const auto absent = missing (c); const auto wanted = inWords ({ c.setup.inputDeviceName, c.setup.outputDeviceName }), now = inWords ({ s.inputDeviceName, s.outputDeviceName });
        const auto gone = inWords (absent), notThere = gone + (several (gone) ? " are" : " is") + " not connected.";
        problem_ = busy_.isEmpty(); if (! problem_) return busy_;
        if (d != nullptr && ran_ && (! usesChoice() || lacking_.isNotEmpty()))
        {
            const auto& theirs = ! absent.isEmpty() ? gone : usesChoice() ? lacking_ : wanted; const auto away = theirs + (several (theirs) ? " are" : " is") + " not available";
            brief_ = away + (inputOff() ? ". The input is off to prevent feedback." : ". Other devices are used.");
            return (! absent.isEmpty() ? notThere : usesChoice() ? away + " with " + shortName (devices_->getCurrentAudioDeviceType()) + "." : wanted + " could not be opened. Another program may be using it.") + " For now, " + now + (several (now) ? " are used" : " is used") + (inputOff() ? ", with the input off to prevent feedback." : ".");
        }
        if (! absent.isEmpty()) return notThere + (several (gone) ? " Plug them in" : " Plug it in") + ", or choose another device.";
        if (wanted.isEmpty()) return "No device is chosen. Choose an output to hear something.";
        if (d == nullptr) return c.type != devices_->getCurrentAudioDeviceType() ? shortName (devices_->getCurrentAudioDeviceType()) + " has no device open. Choose one, or go back to " + shortName (c.type) + "." : cannotOpen (wanted) + kOther;
        if (! ran_) return now + (several (now) ? " have" : " has") + " stopped. Choose the device again to restart it.";
        if (d->getActiveOutputChannels().isZero()) return "No output is chosen, so nothing can be heard.";
        problem_ = false;
        if (d->getActiveInputChannels().isZero()) return "Running without an input. Choose one to hear your instrument.";

        const double delay = 1000.0 * (d->getInputLatencyInSamples() + d->getOutputLatencyInSamples() + d->getCurrentBufferSizeSamples()) / jmax (1.0, d->getCurrentSampleRate());
        String t = "Running. Latency about " + String (delay, 1) + " ms."; if (inputOff()) return t + " The input is off. Switch it on to hear your instrument."; if (delay <= 20.0) return t;
        bool smaller = false, asio = false; for (const int n : d->getAvailableBufferSizes()) smaller = smaller || n < d->getCurrentBufferSizeSamples();
        for (auto* type : devices_->getAvailableDeviceTypes()) asio = asio || (type->getTypeName() == "ASIO" && s.inputDeviceName.isNotEmpty() && type->getTypeName() != devices_->getCurrentAudioDeviceType() && ! type->getDeviceNames (true).isEmpty());
        return t + (smaller && asio ? " A smaller buffer or the ASIO driver makes it shorter." : smaller ? " A smaller buffer makes it shorter." : asio ? " The ASIO driver makes it shorter." : "");
    }

    // A list is built again only when it has changed: the lines of an open menu would mean something else.
    using Items = std::vector<std::pair<int, String>>;
    void show (ComboBox& c, const Items& items, int selected) const
    {
        if (c.getSelectedId() != (int) c.getProperties()[kShown]) return;     // chosen a moment ago, its change is on the way
        const bool locked = busy_.isNotEmpty() && &c != &kind_; if (locked && &c != &driver_) { c.setEnabled (false); c.setAlpha (0.45f); return; }     // keeps its text until everything is over
        bool same = c.getNumItems() == (int) items.size(); for (int i = 0; same && i < (int) items.size(); ++i) same = c.getItemId (i) == items[(size_t) i].first && c.getItemText (i) == items[(size_t) i].second;
        if (! same) { c.hidePopup(); c.clear (dontSendNotification); for (const auto& [id, text] : items) c.addItem (text, id); }
        c.setSelectedId (selected, dontSendNotification); c.getProperties().set (kShown, c.getSelectedId()); const bool can = ! items.empty() && ! locked; c.setEnabled (can); c.setAlpha (can ? 1.0f : 0.45f);
    }

    // A list or button that is locked or goes away loses the keys, and then nobody has them. They
    // come back when the change is over, unless the player has gone on elsewhere.
    Component* withKeys() const { auto* c = Component::getCurrentlyFocusedComponent(); while (c != nullptr && c->getParentComponent() != this) c = c->getParentComponent(); return c; }
    void returnKeys()
    {
        if (keys_ == nullptr || busy_.isNotEmpty()) return;
        if (auto* now = Component::getCurrentlyFocusedComponent(); ! isShowing() || (now != nullptr && ! now->isParentOf (this))) { keys_ = nullptr; return; }
        if (auto* peer = getPeer(); peer == nullptr || ! peer->isFocused()) return;        // another window is in front: later
        auto* c = keys_.getComponent(); keys_ = nullptr; if (! c->isVisible() || ! c->isEnabled()) c = kDrivers ? &driver_ : &inDevice_; c->grabKeyboardFocus();
    }

    // --- the search ------------------------------------------------------------
    // Everything that can be set, here and where it is used, with the words of those who look for it.
    void listSettings()
    {
        const auto on = [this] (Component& c, const char* about, const char* words) { all_.push_back (settings::entry (c.getName(), about, words, &c)); };
        if (kDrivers) on (driver_, "How the app talks to your audio interface", "asio|wasapi|directsound|sound card|드라이버"); on (inDevice_, "Where your instrument is plugged in", "audio interface|sound card|microphone array|no sound|장치|입력 장치"); on (outDevice_, "Where the sound comes out", "speakers|headphones|audio interface|no sound|스피커|헤드폰|출력 장치");
        on (rate_, "48 kHz suits most rigs", "44.1 48 96 khz|frequency|샘플레이트"); on (buffer_, "Smaller: less delay. Larger: safer against crackles", "latency|delay|lag|crackle|crackles|dropout|broke up|breaks up|samples|버퍼|지연|끊김|잡음"); on (test_, "Two plucked strings, left and right", "test tone|beep|no sound|소리 확인"); on (panel_, "Opens the driver's own window", "asio panel|control panel"); on (midi_, "Which pedals and keyboards control the app", "midi device|foot controller|footswitch|keyboard|미디|풋스위치");
        on (listen_, "Off: nothing from the inputs is heard", "mute|howl|feedback|input off|하울링|음소거"); on (instrument_, "The input your guitar or bass is plugged into", "guitar input|channel|기타 입력"); on (kind_, "Guitar, bass, or line and keys", "bass|line|keys|베이스"); on (instGain_, "How loud the instrument comes in", "input level|too quiet|too loud|volume|기타 음량|게인"); on (instCut_, "Removes rumble below the lowest notes", "high pass|hpf|rumble|저역");
        on (mic_, "The input your microphone is plugged into", "voice|vocal|마이크"); on (micGain_, "How loud the voice comes in", "mic level|voice level|마이크 음량"); on (micCut_, "Removes handling noise and pops", "high pass|hpf|mic pops"); on (match_, "Play hard, and the gain is set for you", "calibrate|match|input gain|clean up|게인 맞춤");
        on (outputs_, "The outputs that carry the sound", "channels|out 1 2|출력"); on (master_, "The master level", "volume|too quiet|too loud|음량"); on (tuner_, "The pitch of A4", "440|432|a4|pitch|튜너"); on (limiter_, "Keeps the output below clipping", "clip|clipping|loud|리미터"); on (tails_, "The echoes of the last preset fade away under the new one within two seconds", "spillover|trails|preset change|잔향");
        if (devices_ == nullptr) on (host_, "Echoes and drums use the tempo of the project", "bpm|sync|템포"); else { on (zoom_, "Size of the whole window", "scale|bigger|smaller|text size|크기|배율"); on (again_, "The three questions of the first start", "welcome|wizard|start again|처음 설정"); }
        on (about_, "Version, who made this, posters, and details for a report", "version|license|licence|credits|bug|report|copyright|poster|버전|정보|제작|포스터");
        on (motion_, "Whether the light and the cards move", "animation|reduced motion|less motion|dizzy|움직임|애니메이션"); on (contrast_, "Edges instead of light, clearer words", "high contrast|accessibility|theme|colors|colours|대비|테마");
        on (help_, "Says at the foot what the thing under the pointer does", "tooltip|tip|hint|explain|help|도움말|설명");
        on (cores_, "Works out the rig on several cores at the same time", "cpu|multicore|multi core|core|thread|load|performance|crackle|코어|멀티코어|부하"); on (builtIns_, "Save writes over the presets of the app", "factory|preset|overwrite|edit|기본 프리셋|팩토리|덮어쓰기");
        on (even_, "All presets are equally loud", "volume|louder|quieter|loudness|level of presets|음량 맞춤");
        const auto away = [this] (const char* name, const char* about, const char* words, const char* where, std::function<void()> fn) { all_.push_back (settings::entry (name, about, words, nullptr, where, std::move (fn))); };
        away ("Noise gate", "In front of all effects, for the instrument and the microphone", "hum|hiss|noise|gate|threshold|노이즈 게이트|험", "Rig, at the top left", [this] { auto& o = owner_; o.showTab (RigEditor::rigPlace); o.openGate(); });
        away ("Master equalizer, compressor and limiter", "At the output, behind the whole rig", "master|eq|equaliser|compressor|limiter|output|마스터|이퀄라이저", "Rig, Master", [this] { owner_.openMaster (true); });
        away ("Add matching cab", "An amp from the list brings its cabinet", "cabinet|amp and cab|캐비닛", "Rig, the list, Amp", [this] { owner_.openCategory ("amp"); });
        away ("Scenes and macros", "Names of scenes, and one knob that turns several", "macro|scene|automation|매크로|장면", "Play", [this] { owner_.showTab (RigEditor::playPlace); }); away ("MIDI assignments", "What each pedal and controller does, in every preset or in one", "midi learn|cc|expression|footswitch|next preset|미디 연결|페달", "Play, Pedals", [this] { owner_.showTab (RigEditor::playPlace); });
        away ("Pedals for the next song", "Two MIDI pedals that step through the set list", "set list|song|page turner|next song|곡 페달", "Play, Set list", [this] { owner_.showTab (RigEditor::playPlace); }); away ("Mute while tuning", "No sound while you tune", "tuner mute|silent tuning|튜너 음소거", "Play, Tuner", [this] { owner_.showTab (RigEditor::playPlace); });
        away ("Count-in for loops", "Beats before a loop is recorded", "count in|countin|pre roll|예비박", "Loop", [this] { owner_.showTab (RigEditor::loopPlace); }); away ("Quantize loops", "Recording starts on the beat or the bar", "beat|bar|sync|quantise|박자 맞춤", "Loop", [this] { owner_.showTab (RigEditor::loopPlace); }); away ("Record loops before or after the effects", "Dry, to change the effects later, or as heard", "dry|wet|loop position|녹음 위치", "Loop", [this] { owner_.showTab (RigEditor::loopPlace); });
        away ("Metronome", "Clicks with the drums", "click|metronome|메트로놈", "Drums", [this] { owner_.showTab (RigEditor::drumPlace); }); away ("Count-in for songs", "Bars before a track is recorded, and the click", "count in|countin|click|pre roll|예비박", "Record", [this] { owner_.showTab (RigEditor::recordPlace); });
    }
    void lookFor() { const auto t = search_.getText().trim(); found_.setVisible (t.isNotEmpty()); if (t.isNotEmpty()) { found_.look (all_, t); found_.toFront (false); } repaint(); }
    void go (const settings::Entry& e)
    {
        if (e.go != nullptr) { const auto fn = e.go; search_.setText ({}, true); fn(); return; } auto* c = e.control; if (c == nullptr || ! c->isVisible()) return;
        search_.setText ({}, true); byKeys = true; if (c->getWantsKeyboardFocus() && c->isEnabled()) c->grabKeyboardFocus(); shown_ = c; shows_ = 60; repaint();
    }
    using Component::keyPressed;
    bool keyPressed (const KeyPress& k, Component*) override
    {
        if (! found_.isVisible()) return false; if (k == KeyPress::downKey || k == KeyPress::tabKey) { found_.step (1); return true; } if (k == KeyPress::upKey || k == KeyPress (KeyPress::tabKey, ModifierKeys::shiftModifier, 0)) { found_.step (-1); return true; }
        if (k == KeyPress::returnKey) { found_.take(); return true; } if (k == KeyPress::escapeKey) { search_.setText ({}, true); return true; } return false;
    }

    void fill()
    {
        const ScopedValueSetter<bool> hold (filling_, true); const auto quiet = dontSendNotification; auto* const had = withKeys(); int ins = inputsOfTrack(); ins_ = ins; learn();
        if (devices_ != nullptr)
        {
            agree();
            const auto s = devices_->getAudioDeviceSetup(); auto* d = devices_->getCurrentAudioDevice(); auto* t = devices_->getCurrentDeviceTypeObject(); ran_ = running();
            if (! unsure_) { const auto c = choice(); lastIn_ = c.setup.inputDeviceName; if (c.setup.outputDeviceName.isNotEmpty()) lastOut_ = c.setup.outputDeviceName; }
            if (ran_ && usesChoice() && s.inputDeviceName.isNotEmpty()) sockets_[s.inputDeviceName] = wish_;
            if (ran_ && own()) { auto& u = used_[devices_->getCurrentAudioDeviceType()]; u.heard = ! inputOff() || (u.heard && u.setup.inputDeviceName == s.inputDeviceName && u.setup.outputDeviceName == s.outputDeviceName); u.setup = s; }

            Items types, rates, sizes, pairs; int k = 0, here = 0; for (auto* x : devices_->getAvailableDeviceTypes()) { types.push_back ({ ++k, shortName (x->getTypeName()) }); if (next_.isEmpty() ? x == t : x->getTypeName() == next_) here = k; } show (driver_, types, here);
            // One that has stopped is not shown as chosen: choosing it again starts it.
            const bool stopped = d != nullptr && ! ran_ && missing (choice()).isEmpty();
            const auto names = [&] (ComboBox& c, bool input, const String& now) { const auto list = t != nullptr ? t->getDeviceNames (input) : StringArray(); Items items { { 1, "None" } }; for (int i = 0; i < list.size(); ++i) items.push_back ({ i + 2, list[i] }); show (c, items, stopped || ! list.contains (now) ? 1 : list.indexOf (now) + 2); c.setTooltip (chosen (c).isNotEmpty() ? c.getText() : String (input ? "Where your instrument is plugged in" : "Where the sound comes out")); };
            names (inDevice_, true, s.inputDeviceName); names (outDevice_, false, s.outputDeviceName);

            const double fs = ran_ ? d->getCurrentSampleRate() : 0.0; ins = ran_ ? d->getInputChannelNames().size() : 0; const int outs = ran_ ? d->getOutputChannelNames().size() : 0, block = ran_ ? d->getCurrentBufferSizeSamples() : 0;
            if (ran_)
            {
                for (const double r : d->getAvailableSampleRates()) rates.push_back ({ roundToInt (r), String (r / 1000.0, r == 44100.0 || r == 88200.0 ? 1 : 0) + " kHz" });
                for (const int n : d->getAvailableBufferSizes()) { const double ms = 1000.0 * n / jmax (1.0, fs); sizes.push_back ({ n, String (n) + " (" + (ms < 9.95 ? String (ms, 1) : String (roundToInt (ms))) + " ms)" }); }
                for (int i = 0; i < outs; i += 2) pairs.push_back ({ i + 1, "Out " + String (i + 1) + (i + 1 < outs ? " + " + String (i + 2) : String()) });
            }
            show (rate_, rates, roundToInt (fs)); show (buffer_, sizes, block); show (outputs_, pairs, ran_ ? d->getActiveOutputChannels().findNextSetBit (0) + 1 : 0);

            if (errorAt_ != situation()) error_ = {};            // no longer true
            brief_ = {}; said_ = status (d, s); if (error_.isNotEmpty()) { said_ = error_; brief_ = {}; problem_ = true; }
            if (cut_ && busy_.isEmpty()) { const String ended = " The recording has ended."; said_ = problem_ ? said_ + ended : "The sample rate has changed, so the recording has ended. You will find it on the Record page."; if (brief_.isNotEmpty()) brief_ << ended; problem_ = true; }
            panel_.setEnabled (busy_.isEmpty() && ran_ && d->hasControlPanel()); test_.setEnabled (busy_.isEmpty() && outs > 0); if (standaloneApp().inputMuted) listen_.setToggleState (! inputOff(), quiet);
        }
        else { said_ = String ("The DAW chooses the audio device. ") + (ins == 1 ? "This track is mono, so it has one input. " : "") + "Right-click any control to assign a macro and automate it."; problem_ = false; }
        status_.setColour (Label::textColourId, problem_ ? theme::alarm : theme::dim);

        const auto& c = owner_.rig.inputs(); const auto now = active(); const auto channel = [&now] (int i) { return isPositiveAndBelow (i, (int) now.size()) ? now[(size_t) i] : -1; };
        Items single { { 1, "Off" } }; for (int i = 0; i < ins; ++i) single.push_back ({ i + 2, "In " + String (i + 1) }); auto all = single; for (int i = 0; i + 1 < ins; i += 2) all.push_back ({ kStereo + i, "In " + String (i + 1) + " + " + String (i + 2) });
        const int one = ins > 0 ? channel (c.instrument) : -1, voice = ins > 0 ? channel (c.mic) : -1;
        show (instrument_, all, one >= 0 && c.stereo && one + 1 < ins ? kStereo + one : one + 2); show (mic_, single, voice + 2);
        show (kind_, { { 1, "Guitar" }, { 2, "Bass" }, { 3, "Line / keys" } }, c.kind == mr::SourceKind::bass ? 2 : c.kind == mr::SourceKind::line ? 3 : 1);
        instGain_.setValue (c.instrumentDb, quiet); micGain_.setValue (c.micDb, quiet); instCut_.setToggleState (c.instrumentCut, quiet); micCut_.setToggleState (c.micCut, quiet);
        const auto g = owner_.rig.edit ([] (mr::Engine& e) { return e.globals(); });
        zoom_.setText (String (roundToInt (owner_.rig.zoom.load() * 100.0f)) + "%", quiet); master_.setValue (g.outputGainDb, quiet); tuner_.setValue (g.tunerReferenceHz, quiet); limiter_.setToggleState (g.limiter, quiet); motion_.setSelectedId ((int) comfort::stillness + 1, quiet); contrast_.setSelectedId ((int) comfort::contrast + 1, quiet); tails_.setToggleState (g.spillover, quiet); even_.setToggleState (owner_.rig.sameLevel, quiet); help_.setToggleState (owner_.rig.helpLine, quiet); cores_.setToggleState (owner_.rig.usesCores(), quiet); builtIns_.setToggleState (owner_.rig.editBuiltIns, quiet); host_.setToggleState (owner_.rig.followsHost(), quiet);
        if (! getLocalBounds().isEmpty()) resized(); repaint();
        if (had != nullptr && withKeys() == nullptr) keys_ = had;
        returnKeys();
    }

    RigEditor& owner_; AudioDeviceManager* devices_; ComboBox quiet_;
    Field driver_ { quiet_ }, inDevice_ { quiet_ }, outDevice_ { quiet_ }, rate_ { quiet_ }, buffer_ { quiet_ }, instrument_ { quiet_ }, kind_ { quiet_ }, mic_ { quiet_ }, outputs_ { quiet_ };
    ComboBox zoom_, motion_, contrast_;
    TextEditor search_; ClearKey clear_ { search_ }; settings::Found found_; std::vector<settings::Entry> all_; Component* shown_ = nullptr; int shows_ = 0; std::array<int, 3> marks_ { -1, -1, -1 };      // shown_: what the search has led to
    static constexpr const char* kMatch = "Set the gain from my playing";
    TextButton match_; howhard::Measure measure_;
    Slider instGain_, micGain_, master_, tuner_;
    Switch instCut_, micCut_, listen_, limiter_, tails_, even_, help_, cores_, builtIns_, host_;
    TextButton test_, panel_, midi_; Label status_;
    struct Used { Setup setup; bool heard = false; };                                // heard: the input has been on with these very devices
    Wish wish_; std::map<String, Used> used_; std::map<String, Wish> sockets_;      // per driver, and per interface: as it was last
    String said_, brief_, error_, errorAt_, lastIn_, lastOut_; bool filling_ = false, problem_ = false, ran_ = false, gone_ = false;
    String busy_, next_, before_; double rateBefore_ = 0.0;     // what is going on: no device is changed until it is over
    bool missed_ = false;                                       // a report from the devices meanwhile
    bool taping_ = false, cut_ = false; double tapeRate_ = 0.0; // a recording ran a moment ago; it has ended with the change of the device
    bool unsure_ = false, offered_ = false; String lacking_;    // the page has picked the devices itself; the driver knows the player's own by now; what it did not know
    SafePointer<Component> keys_;                               // had the keys before it was locked
    bool stoodIn_ = false, hushed_ = false;                     // another device was running before; this page has switched the input off
    int unsaved_ = 0, ins_ = 0;
    TextButton again_; Rectangle<int> head_; int lowest_ = 0;
    void showAbout() { if (aboutView_ == nullptr) { aboutView_ = makeAbout (owner_, [this] { if (aboutView_ != nullptr) aboutView_->setVisible (false); }); addChildComponent (*aboutView_); } aboutView_->setBounds (getLocalBounds()); aboutView_->setVisible (true); aboutView_->toFront (true); }
    TextButton about_ { "About" }; std::unique_ptr<Component> aboutView_;
    std::vector<Rectangle<float>> cards_; std::vector<std::pair<Rectangle<float>, String>> labels_;
    std::array<Rectangle<float>, 3> meters_; std::array<float, 3> levels_ {};
};
} // namespace

std::unique_ptr<Panel> makeSetupPanel (RigEditor& o) { return std::make_unique<SetupPanel> (o); }
