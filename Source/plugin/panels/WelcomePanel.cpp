// The first minute. Four questions on one screen: what is played, where it is plugged in, where it is heard, and what
// is to be heard first. The last one is answered by a press on a sound, which turns the input on and plays it.
//
// Every socket of the interface has a key with its own meter, and the one that is played turns white by itself, so that
// nobody has to guess whether the cable works or which number it is in. An interface that is plugged in while the page
// is open is chosen, its own fast driver first; when a driver does not open, what ran before runs again.
// The input of the rig stays off for as long as the page is open: only the page listens.
//
// From the settings the same page changes the devices, the sockets and what is played, and nothing else.
#include "../DeviceNames.h"
#include "../PlayedLevel.h"
#include "../Posters.h"
#include "../PluginEditor.h"
#include "../brand/Logo.h"
#include "../device/Face.h"

#include <set>

#if JUCE_MAC
static const char* const kFaster = "An audio interface is faster";
#else
static const char* const kFaster = "An interface with an ASIO driver is faster";
#endif

using namespace juce;

namespace
{
// Hears every socket by itself, straight from the device. It adds nothing to the outputs.
struct Ears : AudioIODeviceCallback
{
    static constexpr int kMost = 8;
    std::array<std::atomic<float>, kMost> peaks {}; std::atomic<int> first { 0 };       // first: the socket that the first of them belongs to
    std::array<int, 64> socket {};                                                      // of every open channel; written only while the device stands still
    float take (int i) noexcept { return peaks[(size_t) i].exchange (0.0f); }
    void audioDeviceAboutToStart (AudioIODevice* d) override { const auto open = d->getActiveInputChannels(); socket.fill (-1); int k = 0; for (int i = open.findNextSetBit (0); i >= 0 && k < (int) socket.size(); i = open.findNextSetBit (i + 1)) socket[(size_t) k++] = i; }
    void audioDeviceStopped() override {}
    void audioDeviceIOCallbackWithContext (const float* const* in, int ins, float* const* out, int outs, int n, const AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < outs; ++c) if (out[c] != nullptr) FloatVectorOperations::clear (out[c], n); const int from = first.load();
        for (int c = 0; c < jmin (ins, (int) socket.size()); ++c) if (const int at = socket[(size_t) c] - from; in[c] != nullptr && isPositiveAndBelow (at, kMost)) { const auto r = FloatVectorOperations::findMinAndMax (in[c], n); auto& p = peaks[(size_t) at]; p.store (jmax (p.load(), -r.getStart(), r.getEnd())); }
    }
};

// One socket: its number, and how much comes in there.
struct SocketKey : Button
{
    SocketKey() : Button ("In") { setMouseClickGrabsKeyboardFocus (false); }
    void show (float level) { const int now = roundToInt (12.0f * jlimit (0.0f, 1.0f, 1.0f + Decibels::gainToDecibels (level, -54.0f) / 54.0f)); if (now != marks_) { marks_ = now; repaint(); } }
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto a = getLocalBounds().toFloat(); const bool on = getToggleState(); const auto c = on ? theme::night : theme::ink; const float can = isEnabled() ? 1.0f : 0.4f; theme::fill (g, a, theme::cardRadius, (on ? theme::accent : theme::field (over, down)).withMultipliedAlpha (can)); if (! on) theme::edged (g, a, theme::cardRadius);
        auto r = a.reduced (10.0f, 7.0f); theme::write (g, getButtonText(), r.removeFromTop (16.0f), on ? theme::bodyStrong() : theme::body(), c.withMultipliedAlpha (can), Justification::centred); r.removeFromTop (4.0f); const float step = (r.getWidth() - 2.0f) / 11.0f;
        for (int i = 0; i < 12; ++i) { g.setColour (i < marks_ ? c : c.withAlpha (0.26f)); g.fillRect (r.getX() + step * (float) i, r.getY(), 2.0f, 8.0f); } if (hasKeyboardFocus (true)) theme::keysHere (g, a, theme::cardRadius, on);
    }
private:
    int marks_ = 0;
};

// One sound to begin with: its sign, how a player calls it and what it is like.
struct Sound { const char *name, *line, *sign, *preset; };
const std::array<std::array<Sound, 4>, 4> kSounds { {
    { { { "Clean", "Clear, stays open", "amp", "Clear Morning" }, { "Crunch", "Rough when hard", "overdrive", "Old Wooden Box" }, { "High gain", "Tight and loud", "distortion", "Heavy Steps" }, { "Ambient", "Slow and wide", "reverb", "Stardust" } } },
    { { { "Warm", "Round, no edges", "amp", "Round Low" }, { "Tight", "Fast and firm", "compressor", "Firm Fingers" }, { "Drive", "Grit on the top", "overdrive", "Two-Layer Drive" }, { "Fuzz", "Thick and rude", "fuzz", "Mud Fuzz" } } },
    { { { "Close", "Near and clean", "vocal", "Close Voice" }, { "Wide", "Doubled voices", "modulation", "Wide Chorus" }, { "Whisper", "Dark and near", "reverb", "Night Whisper" }, { "Radio", "Narrow, gritty", "texture", "Beyond the Radio" } } },
    { { { "Tines", "Electric piano", "instrument", "Soft Tines, Slow Pan" }, { "Strings", "For wide chords", "modulation", "Strings Behind the Song" }, { "Bass", "Low single notes", "cab", "Three-Voice Floor Bass" }, { "Lead", "Glides, one voice", "synth", "Long Glide Lead" } } } } };

struct SoundKey : Button
{
    SoundKey() : Button ("Sound") { setMouseClickGrabsKeyboardFocus (false); }
    Sound is {};
    void set (const Sound& s) { is = s; setButtonText (s.name); setTitle (String (s.name) + ", " + s.line); setTooltip (String ("Plays the preset ") + s.preset); repaint(); }
    void paintButton (Graphics& g, bool over, bool down) override
    {
        if (is.name == nullptr) return; const auto a = getLocalBounds().toFloat(); const float can = isEnabled() ? 1.0f : 0.4f; theme::fill (g, a, theme::cardRadius, theme::field (over && isEnabled(), down && isEnabled()).withMultipliedAlpha (isEnabled() ? 1.0f : 0.7f)); theme::edged (g, a, theme::cardRadius, can);
        auto r = a.reduced (11.0f, 0.0f); device::signOf (g, r.removeFromLeft (24.0f).withSizeKeepingCentre (24.0f, 24.0f), is.sign, can); r.removeFromLeft (9.0f); const float mid = r.getCentreY();
        theme::write (g, is.name, r.withTop (mid - 19.0f).withHeight (20.0f), theme::bodyStrong(), theme::ink.withMultipliedAlpha (can)); g.setFont (theme::caption()); g.setColour (theme::dim.withMultipliedAlpha (can)); g.drawFittedText (is.line, r.withTop (mid + 1.0f).withHeight (17.0f).toNearestInt(), Justification::centredLeft, 1, 0.8f);
        if (hasKeyboardFocus (true)) theme::keysHere (g, a, theme::cardRadius);
    }
};

class WelcomePanel : public Panel, private ChangeListener
{
public:
    explicit WelcomePanel (RigEditor& o) : owner_ (o), devices_ (standaloneApp().devices)
    {
        setTitle ("Set up"); setWantsKeyboardFocus (true); setFocusContainerType (FocusContainerType::keyboardFocusContainer);
        what_.setTitle ("What do you play?"); what_.takeKeys(); what_.setItems ({ "Guitar", "Bass", "Voice", "Keys" }); what_.choose (0); what_.onPick = [this] (int i) { pickWhat (i); };
        in_.setTitle ("Input device"); out_.setTitle ("Output device"); midi_.setTitle ("Keyboard"); in_.onChange = [this] { choose(); }; out_.onChange = [this] { choose(); }; midi_.onChange = [this] { pickKeyboard(); };
        test_.setButtonText ("Play a tone"); test_.setTooltip ("Plucks a string at the left, one at the right, then both"); test_.onClick = [this] { owner_.rig.chime(); };
        faster_.setButtonText ("Make it faster"); faster_.onClick = [this] { faster(); }; done_.setButtonText ("Done"); theme::role (done_, theme::Role::primary); done_.onClick = [this] { leave(); }; skip_.setButtonText ("Skip"); skip_.setTooltip ("The input stays off. You find these questions again in the settings"); theme::role (skip_, theme::Role::bare); skip_.onClick = [this] { leave(); };
        int order = 0; const auto add = [&] (Component& c) { addChildComponent (c); c.setExplicitFocusOrder (++order); }; add (what_); add (in_); add (midi_); for (int i = 0; i < Ears::kMost; ++i) { auto& k = sockets_[(size_t) i]; add (k); k.onClick = [this, i] { fixed_ = true; toSocket (base_ + i); }; }
        add (out_); add (test_); add (faster_); for (int i = 0; i < 4; ++i) { auto& k = sounds_[(size_t) i]; add (k); k.onClick = [this, i] { start (i); }; } add (done_); add (skip_); for (auto* b : { &test_, &faster_, &done_, &skip_ }) b->setMouseClickGrabsKeyboardFocus (false);
        for (auto* c : std::initializer_list<Component*> { &what_, &out_, &test_ }) c->setVisible (true);
        rest_.fn = [this] { go(); }; quiet_.fn = [this] { arrived(); };
    }
    // Also when it was only hidden: the devices would go on calling something that is gone.
    ~WelcomePanel() override { if (listens_ && devices_ != nullptr && standaloneApp().devices == devices_) close(); }

    void open() override
    {
        if (devices_ == nullptr || isVisible()) return; const auto& app = standaloneApp(); first_ = app.firstRun && app.firstRun(); setVisible (true); toFront (true); focus_ = 0;
        // The rig is silent for as long as this page listens to all the sockets.
        wasOff_ = app.inputMuted && app.inputMuted(); if (! wasOff_ && app.muteInput) app.muteInput (true); learn(); fixed_ = false; found_ = problem_ = {}; twinFailed_ = noFaster_ = false; again(); listens_ = true; devices_->addAudioCallback (&ears_); devices_->addChangeListener (this); midiList_ = MidiDeviceListConnection::make ([this] { listKeyboards (true); });
        const auto& c = owner_.rig.inputs(); what_.choose (c.instrument < 0 && c.mic >= 0 ? voice : c.kind == mr::SourceKind::line && ! first_ ? keys : c.kind == mr::SourceKind::bass ? bass : guitar); listKeyboards (false); fill(); known_ = there(); showWhat();
        // At the first start the interface gets the driver it was made for, if it is what plays already; after a run that broke off nothing is tried.
        if (const auto now = current(); first_ && app.brokeOff == 0 && ! playsKeys() && oneThing (now)) if (const auto t = twin (now.in); t.name.isNotEmpty()) { connect ({ { t, t } }, true, plugs()); return; }
        widen();
    }

    void tick() override
    {
        if (! isVisible()) return;
        // Something else may switch it on meanwhile, for instance a device that is back. Then it is on again afterwards.
        if (const auto& app = standaloneApp(); app.inputMuted && app.muteInput && ! app.inputMuted()) { wasOff_ = false; app.muteInput (true); }
        if (isShowing()) { if (focus_ == 0) { focus_ = 1; grabKeyboardFocus(); } if (auto& c = first_ ? (Component&) sounds_[0] : (Component&) done_; focus_ == 1 && c.isEnabled()) { focus_ = 2; if (hasKeyboardFocus (false)) c.grabKeyboardFocus(); } }
        const double now = Time::getMillisecondCounterHiRes(); const float dt = (float) jlimit (0.0, 0.2, (now - last_) * 0.001); last_ = now; listen (dt); if (running() != ran_) fill(); bool bad = false, good = false; if (const auto s = answer (bad, good); s != getDescription()) { setDescription (s); if (auto* h = getAccessibilityHandler(); h != nullptr && isShowing()) h->notifyAccessibilityEvent (AccessibilityEvent::titleChanged); } repaint (answer_.getUnion (note_));
    }
    void mouseDown (const MouseEvent&) override {}       // what lies underneath is not for now
    bool keyPressed (const KeyPress& k) override { if (k == KeyPress::escapeKey) leave(); else if (k == KeyPress::returnKey) { if (! first_) leave(); else if (sounds_[0].isEnabled()) start (0); } return true; }

    void resized() override
    {
        using namespace theme; if (getWidth() < 300 || getHeight() < 300) return; auto whole = getLocalBounds(); poster_ = {}; if (getWidth() >= 1120) poster_ = whole.removeFromRight (jmin (getWidth() * 46 / 100, getWidth() - 660)).reduced (24, 24);
        const int width = jmin (600, whole.getWidth() - 48); constexpr int kFixed = 518; if ((whole.getWidth() - width) / 2 < 150) { whole.removeFromTop (60); whole.removeFromBottom (46); }      // the two marks at the left keep their places
        const int gap = jlimit (8, 30, (whole.getHeight() - 20 - kFixed) / 3); auto r = whole.withSizeKeepingCentre (width, kFixed + 3 * gap); page_ = r; r.removeFromTop (74);
        const auto ask = [&] (int i) { q_[(size_t) i] = r.removeFromTop (26); };
        ask (0); what_.setBounds (r.removeFromTop (40)); r.removeFromTop (gap);
        ask (1); auto part = r.removeFromTop (124); r.removeFromTop (gap); { const auto line = part.removeFromTop (control); in_.setBounds (line); midi_.setBounds (line); } part.removeFromTop (space::s);
        if (count_ > 0 && ! playsKeys()) { auto line = part.removeFromTop (44); part.removeFromTop (space::s); const int each = jmin (92, (line.getWidth() - 6 * (count_ - 1)) / count_); for (int i = 0; i < count_; ++i) { sockets_[(size_t) i].setBounds (line.removeFromLeft (each)); line.removeFromLeft (6); } } answer_ = part.removeFromTop (28);
        ask (2); { auto line = r.removeFromTop (control); test_.setBounds (line.removeFromRight (112)); line.removeFromRight (space::s); out_.setBounds (line); } r.removeFromTop (space::xs); note_ = r.removeFromTop (28); faster_.setBounds (note_.removeFromRight (112)); note_.removeFromRight (space::s); r.removeFromTop (gap);
        ask (3); if (first_) { auto line = r.removeFromTop (64); for (int i = 0; i < 4; ++i) { sounds_[(size_t) i].setBounds (line.removeFromLeft ((page_.getWidth() - 24) / 4)); line.removeFromLeft (space::s); } r.removeFromTop (space::m); skip_.setBounds (r.removeFromTop (32).withSizeKeepingCentre (88, 32)); } else done_.setBounds (r.removeFromTop (48));
    }
    void paint (Graphics& g) override
    {
        using namespace theme; g.fillAll (ground); if (! poster_.isEmpty()) brand::drawPoster (g, 0, poster_.toFloat(), 18.0f); auto head = page_.toFloat();
        brand::drawName (g, { 28.0f, 22.0f, 200.0f, 28.0f }, ink); { const float w = brand::drawMark (g, brand::Mark::yhk, { 28.0f, (float) getHeight() - 38.0f, 120.0f, 22.0f }); write (g, brand::rights(), { 28.0f + w + 12.0f, (float) getHeight() - 33.0f, 200.0f, 16.0f }, caption(), faint); }
        write (g, first_ ? "Plug in and play" : "Set up step by step", head.removeFromTop (38.0f), font (28.0f, Weight::strong), ink); write (g, first_ ? "You can change everything later." : "Your rig stays as it is.", head.removeFromTop (22.0f), body(), dim);
        const String asks[] { "What do you play?", playsKeys() ? "Which keyboard?" : "Where is it plugged in?", "Where do you listen?", first_ ? "What do you want to hear first?" : "" }; for (int i = 0; i < 4; ++i) write (g, asks[i], q_[(size_t) i].toFloat().withTrimmedBottom (6.0f), bodyStrong(), ink);
        const auto aside = [&] (int i, const String& s) { write (g, s, q_[(size_t) i].toFloat().withTrimmedBottom (6.0f), caption(), faint, Justification::centredRight); };
        if (first_) aside (3, busy_.isNotEmpty() || (playsKeys() && hasOutput()) ? String() : hasOutput() ? "A press turns the input on" : "First choose where you listen"); if (sings() || (! playsKeys() && ownMicrophone())) aside (2, "Use headphones. A microphone in front of speakers howls");

        bool bad = false, good = false; const auto said = answer (bad, good); g.setFont (good ? bodyStrong() : body()); g.setColour (bad ? alarm : good ? onText : dim); g.drawFittedText (said, answer_, Justification::centredLeft, 1, 0.8f);
        write (g, delay(), note_.toFloat(), caption(), faint);
    }

private:
    enum What { guitar, bass, voice, keys };
    struct Entry { String type, name; bool operator== (const Entry&) const = default; };
    struct Pair { Entry in, out; };
    struct Plugs { int instrument = 0, mic = -1; bool stereo = false; };
    struct Later : Timer { std::function<void()> fn; void timerCallback() override { stopTimer(); fn(); } };
    static constexpr int kRest = 1500, kQuiet = 500;        // ms: between two drivers, which do not share the hardware well; and after the last report of the devices

    bool sings() const { return what_.chosen() == voice; }
    bool playsKeys() const { return what_.chosen() == keys; }
    bool running() const { auto* d = devices_->getCurrentAudioDevice(); return d != nullptr && d->isPlaying(); }
    bool hasOutput() const { auto* d = devices_->getCurrentAudioDevice(); return d != nullptr && ran_ && ! d->getActiveOutputChannels().isZero(); }
    bool ownMicrophone() const { const auto n = devices_->getAudioDeviceSetup().inputDeviceName; return n.isNotEmpty() && hardware::ofComputer (n); }
    int& mine() { return sings() ? mic_ : instrument_; }
    int mine() const { return sings() ? mic_ : instrument_; }
    Plugs plugs() const { return { instrument_, mic_, stereo_ }; }
    int others() const { return sings() ? instrument_ : mic_; }

    // ---- what is played
    // The sockets as they are printed on the interface, out of the numbers of the open channels.
    void learn()
    {
        const auto& c = owner_.rig.inputs(); std::vector<int> open; if (auto* d = devices_->getCurrentAudioDevice()) { const auto b = d->getActiveInputChannels(); for (int i = b.findNextSetBit (0); i >= 0; i = b.findNextSetBit (i + 1)) open.push_back (i); }
        const auto at = [&open] (int i) { return i < 0 ? -1 : i < (int) open.size() ? open[(size_t) i] : i; }; instrument_ = at (c.instrument); mic_ = at (c.mic); stereo_ = c.stereo && c.instrument >= 0; line_ = c.kind == mr::SourceKind::line;
    }
    void pickWhat (int i)
    {
        if (i == what_.chosen()) return; const int was = playsKeys() ? jmax (0, jmax (instrument_, mic_)) : jmax (0, mine()); what_.choose (i); fixed_ = false;
        // At the first start one thing is plugged in. Later the other one, a microphone beside a guitar, keeps its place.
        if (first_) { instrument_ = mic_ = -1; if (! playsKeys()) mine() = was; stereo_ = false; }
        else if (playsKeys()) { if (! line_) instrument_ = -1; }
        else if (mine() < 0) { mine() = others() < 0 ? was : count_ > 1 ? (others() == base_ ? base_ + 1 : base_) : others(); if (mine() == others()) (sings() ? instrument_ : mic_) = -1; }
        again(); showWhat(); route(); widen();
    }
    void showWhat() { for (int i = 0; i < 4; ++i) sounds_[(size_t) i].set (kSounds[(size_t) jlimit (0, 3, what_.chosen())][(size_t) i]); fill(); }
    // The rig is told at once, so that a gain that belongs to this instrument on this interface has come before one is measured.
    void route()
    {
        auto c = owner_.rig.inputs(); const auto open = needed(); const auto index = [&open] (int s) { const auto f = open.find (s); return s < 0 || f == open.end() ? -1 : (int) std::distance (open.begin(), f); };
        c.instrument = index (instrument_); c.stereo = stereo_ && index (instrument_ + 1) == c.instrument + 1 && c.instrument >= 0; c.mic = index (mic_); c.kind = playsKeys() ? mr::SourceKind::line : what_.chosen() == bass ? mr::SourceKind::bass : sings() && c.kind != mr::SourceKind::line ? c.kind : mr::SourceKind::guitar; owner_.rig.setInputs (c);
    }
    void toSocket (int s)
    {
        if (busy_.isNotEmpty() || (s == mine() && ! stereo_)) return; if (s == others()) (sings() ? instrument_ : mic_) = mine(); mine() = s; stereo_ = false; again(); route(); showSockets();
    }
    // The channels that stay open afterwards: the pair of what is used, or the two sockets themselves when they are apart.
    std::set<int> needed() const
    {
        std::set<int> s; for (const int c : { instrument_, stereo_ && instrument_ >= 0 ? instrument_ + 1 : -1, mic_ }) if (c >= 0) s.insert (c); if (s.empty()) s.insert (0);
        const int pair = *s.begin() / 2 * 2; if (*s.rbegin() / 2 * 2 == pair) s = { pair, pair + 1 }; return s;
    }

    // ---- the keyboards
    void listKeyboards (bool plugged)
    {
        const auto id = isPositiveAndBelow (board_ - 2, boards_.size()) ? boards_[board_ - 2].identifier : String(); const auto was = std::exchange (boards_, MidiInput::getAvailableDevices()); board_ = 1; const ScopedValueSetter<bool> hold (filling_, true); midi_.clear (dontSendNotification); midi_.addItem ("The letters A to P", 1); int on = 0;
        for (int i = 0; i < boards_.size(); ++i) { midi_.addItem (boards_[i].name, i + 2); if (devices_->isMidiInputDeviceEnabled (boards_[i].identifier)) on = i + 2; if (boards_[i].identifier == id && board_ == 1) board_ = i + 2; if (plugged && ! was.contains (boards_[i])) board_ = i + 2; }
        if (! plugged) board_ = on > 0 ? on : boards_.size() == 1 ? 2 : 1; midi_.setSelectedId (board_, dontSendNotification); if (playsKeys()) turnOn();
    }
    void pickKeyboard() { if (filling_) return; board_ = jmax (1, midi_.getSelectedId()); again(); turnOn(); }
    void turnOn() { problem_ = {}; if (const int i = board_ - 2; isPositiveAndBelow (i, boards_.size())) { devices_->setMidiInputDeviceEnabled (boards_[i].identifier, true); if (! devices_->isMidiInputDeviceEnabled (boards_[i].identifier)) problem_ = boards_[i].name + " could not be opened. Another program may be using it"; } }

    // ---- the devices
    // One driver for each kind of system is enough here, the others are for the settings. One that is in use is always shown.
    bool everyday (const String& type) const { const auto now = devices_->getCurrentAudioDeviceType(); if (type.startsWith ("Windows Audio") && now.startsWith ("Windows Audio")) return type == now; return type == now || type == "ASIO" || type == "Windows Audio" || type == "CoreAudio" || type == "ALSA" || type == "JACK"; }
    // What was made for music comes first and what is built into the computer last.
    std::vector<Entry> list (bool input) const
    {
        std::vector<Entry> all; for (auto* t : devices_->getAvailableDeviceTypes()) if (everyday (t->getTypeName())) for (const auto& n : t->getDeviceNames (input)) all.push_back ({ t->getTypeName(), n });
        const auto place = [input] (const Entry& e) { const bool asio = e.type == "ASIO"; return (hardware::ofComputer (e.name) && (input || asio) ? 2 : 0) + (asio ? 0 : 1); }; std::stable_sort (all.begin(), all.end(), [&] (auto& a, auto& b) { return place (a) < place (b); }); return all;
    }
    // Everything that can be plugged into, whichever of the drivers of Windows is in use.
    static String idOf (const Entry& e) { return (e.type.startsWith ("Windows Audio") ? String ("Windows Audio") : e.type) + "|" + e.name; }
    StringArray there() const { StringArray s; for (const auto& e : list (true)) s.add (idOf (e)); return s; }
    AudioIODeviceType* typeNamed (const String& n) const { for (auto* t : devices_->getAvailableDeviceTypes()) if (t->getTypeName() == n) return t; return nullptr; }
    Pair current() const { const auto s = devices_->getAudioDeviceSetup(); const auto t = devices_->getCurrentAudioDeviceType(); return { { t, s.inputDeviceName }, { t, s.outputDeviceName } }; }
    static bool same (const String& a, const String& b) { bool known = false; hardware::similar ({ a }, b, 0, known); return known; }
    bool oneThing (const Pair& p) const { return p.in.name.isNotEmpty() && (p.out.name.isEmpty() || same (p.out.name, p.in.name)); }
    // The same interface under its own driver.
    Entry twin (const Entry& e) const
    {
        auto* t = typeNamed ("ASIO"); if (t == nullptr || e.type == "ASIO" || e.name.isEmpty() || hardware::ofComputer (e.name)) return {}; bool known = false; const auto n = hardware::similar (t->getDeviceNames (true), e.name, -1, known); return known && ! hardware::ofComputer (n) ? Entry { "ASIO", n } : Entry();
    }

    void fill()
    {
        const ScopedValueSetter<bool> hold (filling_, true); const auto now = busy_.isNotEmpty() && ! way_.empty() ? way_.front() : current(); ran_ = running();
        for (const bool input : { true, false })
        {
            auto& box = input ? in_ : out_; auto& all = input ? ins_ : outs_; all = list (input); StringArray names ("None"); int at = 1; const auto& here = input ? now.in : now.out;
            for (int i = 0; i < (int) all.size(); ++i) { const auto& e = all[(size_t) i]; names.add (e.type == "ASIO" && ! e.name.containsIgnoreCase ("asio") ? e.name + " (ASIO)" : e.name); if (e == here) at = i + 2; }
            // Built again only when it has changed: the lines of an open menu would mean something else.
            bool same = box.getNumItems() == names.size(); for (int i = 0; same && i < names.size(); ++i) same = box.getItemText (i) == names[i]; if (! same) { box.hidePopup(); box.clear (dontSendNotification); box.addItemList (names, 1); } box.setSelectedId (at, dontSendNotification);
        }
        showSockets();
    }
    void showSockets()
    {
        auto* d = devices_->getCurrentAudioDevice(); const int all = d != nullptr && ran_ && in_.getSelectedId() > 1 ? d->getInputChannelNames().size() : 0; if (all > 0 && ! playsKeys() && mine() >= all) { mine() = 0; stereo_ = false; if (others() == 0) (sings() ? instrument_ : mic_) = all > 1 ? 1 : -1; route(); }
        base_ = playsKeys() ? 0 : jmax (0, mine()) / Ears::kMost * Ears::kMost; ears_.first = base_; count_ = jlimit (0, (int) Ears::kMost, all - base_);
        for (int i = 0; i < Ears::kMost; ++i) { auto& k = sockets_[(size_t) i]; const int s = base_ + i; k.setButtonText ("In " + String (s + 1)); k.setTitle ("In " + String (s + 1)); k.setTooltip (s == others() ? (sings() ? "Your instrument is here" : "Your microphone is here") : ""); k.setToggleState (s == mine() || (stereo_ && ! sings() && s == mine() + 1), dontSendNotification); k.setVisible (i < count_ && ! playsKeys()); }
        const bool still = busy_.isEmpty(), can = still && hasOutput(); in_.setVisible (! playsKeys()); midi_.setVisible (playsKeys()); for (auto* b : { &in_, &out_, &midi_ }) b->setEnabled (still); test_.setEnabled (can); done_.setEnabled (still); done_.setVisible (! first_); skip_.setVisible (first_); for (auto& k : sounds_) { k.setVisible (first_); k.setEnabled (can); }
        faster_.setVisible (can && ! noFaster_ && late() > 20.0 && (nextTwin().name.isNotEmpty() || smaller() > 0)); resized(); repaint();
    }

    void choose()
    {
        if (filling_ || busy_.isNotEmpty()) return; const int i = in_.getSelectedId() - 2, o = out_.getSelectedId() - 2; const auto now = current(); const auto was = plugs(); Pair p { i >= 0 ? ins_[(size_t) i] : Entry(), o >= 0 ? outs_[(size_t) o] : Entry() }; found_ = {};
        // The one that was changed decides about the driver.
        const bool byInput = ! (p.in == now.in) && (p.in.name.isNotEmpty() || now.in.name.isNotEmpty()); const auto type = byInput && p.in.name.isNotEmpty() ? p.in.type : ! byInput && p.out.name.isNotEmpty() ? p.out.type : p.in.name.isNotEmpty() ? p.in.type : p.out.type; if (type.isEmpty()) { fill(); return; }
        auto* t = typeNamed (type); if (t == nullptr) return; const bool one = ! t->hasSeparateInputsAndOutputs();
        const auto fit = [&] (Entry e, bool input) { if (e.type == type || e.name.isEmpty()) return e; bool known = false; const auto names = t->getDeviceNames (input); if (names.isEmpty()) return Entry(); return Entry { type, hardware::similar (names, e.name, t->getDefaultDeviceIndex (input), known) }; };     // the other one under its name there
        if (one) { auto e = byInput && p.in.name.isNotEmpty() ? p.in : p.out; if (e.type != type) e = p.in; p = { e, e }; } else { p.in = fit (p.in, true); p.out = fit (p.out, false); } if (byInput) { fixed_ = false; if (p.in.name != now.in.name) { mine() = playsKeys() ? mine() : 0; stereo_ = false; } } connect ({ p }, false, was);
    }
    // Opens the first of these that opens. When none does, what ran before runs again. quietly: nobody had asked for it, so nothing is said about it.
    void connect (std::vector<Pair> way, bool quietly, Plugs was)
    {
        way_ = std::move (way); beforePlugs_ = was; quietly_ = quietly; problem_ = {}; before_ = current(); beforeSetup_ = devices_->getAudioDeviceSetup(); ranBefore_ = running(); again(); noFaster_ = false; next();
    }
    void next()
    {
        const auto& p = way_.front(); const auto& e = p.in.name.isNotEmpty() ? p.in : p.out; if (e.type == devices_->getCurrentAudioDeviceType()) { go(); return; }
        busy_ = "Connecting to " + hardware::inWords ({ e.name }) + "..."; const bool open = devices_->getCurrentAudioDevice() != nullptr; if (open) devices_->closeAudioDevice(); fill(); rest_.startTimer (open ? kRest : 30);
    }
    void go()
    {
        if (way_.empty()) return; const auto p = way_.front(); way_.erase (way_.begin()); const auto& e = p.in.name.isNotEmpty() ? p.in : p.out; const auto why = openPair (p); if (why.isEmpty()) { busy_ = {}; way_.clear(); route(); fill(); return; }
        if (e.type == "ASIO" && ! quietly_ && way_.empty()) twinFailed_ = true; if (! way_.empty()) { next(); return; }
        if (! quietly_) problem_ = hardware::inWords ({ p.in.name, p.out.name }) + " could not be opened. Another program may be using it"; found_ = {}; busy_ = {}; instrument_ = beforePlugs_.instrument; mic_ = beforePlugs_.mic; stereo_ = beforePlugs_.stereo;
        if (ranBefore_) { auto s = beforeSetup_; s.useDefaultInputChannels = s.useDefaultOutputChannels = false; s.inputChannels = wide(); openAs (before_.in.type, s); } route(); fill();
    }
    // Over to another driver, straight to this device: changing the driver by itself would open the first one it lists before, and that may be anything.
    String openAs (const String& type, const AudioDeviceManager::AudioDeviceSetup& s)
    {
        if (type == devices_->getCurrentAudioDeviceType()) return devices_->setAudioDeviceSetup (s, true); auto x = devices_->createStateXml(); if (x == nullptr) x = std::make_unique<XmlElement> ("DEVICESETUP"); x->removeAttribute ("audioDeviceName");
        x->setAttribute ("deviceType", type); x->setAttribute ("audioInputDeviceName", s.inputDeviceName); x->setAttribute ("audioOutputDeviceName", s.outputDeviceName); x->setAttribute ("audioDeviceRate", s.sampleRate); x->setAttribute ("audioDeviceBufferSize", s.bufferSize); x->setAttribute ("audioDeviceInChans", s.inputChannels.toString (2)); x->setAttribute ("audioDeviceOutChans", s.outputChannels.toString (2));
        devices_->closeAudioDevice(); return devices_->initialise (2, 2, x.get(), false);
    }
    String openPair (const Pair& p)
    {
        const auto& e = p.in.name.isNotEmpty() ? p.in : p.out; const bool other = e.type != devices_->getCurrentAudioDeviceType();
        auto s = devices_->getAudioDeviceSetup(); const bool fresh = other || s.inputDeviceName != p.in.name || s.outputDeviceName != p.out.name; s.inputDeviceName = p.in.name; s.outputDeviceName = p.out.name; if (fresh) s.bufferSize = 0; s.useDefaultInputChannels = s.useDefaultOutputChannels = false; s.inputChannels = wide(); s.outputChannels.clear(); s.outputChannels.setRange (0, 2, true); if (other) s.sampleRate = 0.0; return openAs (e.type, s);
    }
    // While the page listens, the first eight sockets or those around the chosen one are open.
    BigInteger wide() const { BigInteger b; b.setRange (playsKeys() ? 0 : jmax (0, mine()) / Ears::kMost * Ears::kMost, playsKeys() ? 2 : (int) Ears::kMost, true); for (const int c : needed()) b.setBit (c); return b; }
    BigInteger narrow() const { BigInteger b; for (const int c : needed()) b.setBit (c); return b; }
    void openChannels (const BigInteger& b)
    {
        auto* d = devices_->getCurrentAudioDevice(); if (d == nullptr || ! d->isPlaying()) return; const int all = d->getInputChannelNames().size(); auto want = b; want.setRange (all, jmax (0, want.getHighestBit() + 1 - all), false); if (all == 0 || want.isZero() || want == d->getActiveInputChannels()) return;
        auto s = devices_->getAudioDeviceSetup(); const auto was = s; s.useDefaultInputChannels = false; s.inputChannels = want; if (devices_->setAudioDeviceSetup (s, true).isNotEmpty()) devices_->setAudioDeviceSetup (was, true);
    }
    void widen() { if (busy_.isNotEmpty()) return; openChannels (wide()); fill(); }

    // Something was plugged in or pulled out. They report several times each; half a second after the last one it is looked at.
    void changeListenerCallback (ChangeBroadcaster*) override { quiet_.startTimer (kQuiet); }
    void arrived()
    {
        if (busy_.isNotEmpty()) { quiet_.startTimer (kQuiet); return; } if (auto* t = typeNamed ("ASIO"); t != nullptr && devices_->getCurrentAudioDeviceType() != "ASIO") t->scanForDevices();
        std::vector<Entry> fresh; for (const auto& e : list (true)) if (! known_.contains (idOf (e))) fresh.push_back (e); known_ = there(); ran_ = running(); const auto is = current();
        // The same thing may come under two drivers. Two different ones are left to the player.
        Entry one, fast; bool several = false; for (const auto& e : fresh) { if (hardware::ofComputer (e.name)) continue; if (e.type == "ASIO") fast = e; else if (one.name.isEmpty()) one = e; else several = true; } if (one.name.isEmpty()) std::swap (one, fast);
        if (several || one.name.isEmpty() || playsKeys()) { fill(); return; } found_ = hardware::inner (one.name).isNotEmpty() ? hardware::inner (one.name) : hardware::inWords ({ one.name }); again(); if (one == is.in) { widen(); return; }
        std::vector<Pair> way; if (const auto t = twin (one); t.name.isNotEmpty()) way.push_back ({ t, t }); if (auto* t = typeNamed (one.type); t != nullptr && ! t->hasSeparateInputsAndOutputs()) way.push_back ({ one, one });
        else if (t != nullptr) { Entry out = is.out.type == one.type ? is.out : Entry(); for (const auto& n : t->getDeviceNames (false)) if (same (n, one.name)) out = { one.type, n }; if (out.name.isEmpty()) if (const auto all = t->getDeviceNames (false); ! all.isEmpty()) out = { one.type, all[jlimit (0, all.size() - 1, t->getDefaultDeviceIndex (false))] }; way.push_back ({ one, out }); }
        const auto was = plugs(); mine() = 0; if (others() == 0) (sings() ? instrument_ : mic_) = -1; stereo_ = fixed_ = false; connect (std::move (way), false, was);
    }

    // ---- from the string to the ear
    double late() const { auto* d = devices_->getCurrentAudioDevice(); return d == nullptr || ! ran_ ? 0.0 : 1000.0 * ((playsKeys() ? 0 : d->getInputLatencyInSamples()) + d->getOutputLatencyInSamples() + d->getCurrentBufferSizeSamples()) / jmax (1.0, d->getCurrentSampleRate()); }
    String delay() const
    {
        if (! hasOutput() || busy_.isNotEmpty()) return {}; const double ms = late(); const bool can = faster_.isVisible();
        return String (roundToInt (ms)) + " ms from " + (playsKeys() ? "key" : sings() ? "mouth" : "string") + " to ear: " + (ms <= 12.0 ? "immediate" : ms <= 20.0 ? "good" : can ? "you will feel it" : "you will feel it. " + String (kFaster));
    }
    int smaller() const { auto* d = devices_->getCurrentAudioDevice(); int best = 0; if (d != nullptr) for (const int n : d->getAvailableBufferSizes()) if (n < d->getCurrentBufferSizeSamples() && n > best) best = n; return best; }
    Entry nextTwin() const { const auto now = current(); return twinFailed_ ? Entry() : twin (now.in.name.isNotEmpty() ? now.in : now.out); }
    void faster()
    {
        if (busy_.isNotEmpty()) return; if (const auto t = nextTwin(); t.name.isNotEmpty()) { connect ({ { t, t } }, false, plugs()); return; } const int n = smaller(); if (n == 0) return; auto s = devices_->getAudioDeviceSetup(); const auto was = s; const int before = devices_->getCurrentAudioDevice()->getCurrentBufferSizeSamples(); s.bufferSize = n; problem_ = {};
        const bool refused = devices_->setAudioDeviceSetup (s, true).isNotEmpty(); if (refused) devices_->setAudioDeviceSetup (was, true); auto* d = devices_->getCurrentAudioDevice(); noFaster_ = refused || d == nullptr || d->getCurrentBufferSizeSamples() >= before; fill();
    }

    // ---- listening
    void again() { measure_.stop(); hardest_ = lead_ = clipped_ = heardFor_ = 0.0f; leads_ = -1; heard_ = set_ = false; for (auto& l : levels_) l = 0.0f; }      // from here on, because something was changed
    void listen (float dt)
    {
        clipped_ = jmax (0.0f, clipped_ - dt); if (playsKeys()) { if (! heard_ && board_ > 1) for (int n = 0; n < 128; ++n) heard_ = heard_ || owner_.rig.keyDown (n); return; }
        std::array<float, Ears::kMost> now {}; int top = 0; for (int i = 0; i < Ears::kMost; ++i) { now[(size_t) i] = ears_.take (i); auto& l = levels_[(size_t) i]; l = jmax (now[(size_t) i], l * std::pow (0.02f, dt)); if (i < count_) sockets_[(size_t) i].show (l); if (l > levels_[(size_t) top]) top = i; } if (busy_.isNotEmpty() || count_ == 0) return;
        // The socket that is four times as loud as every other for a moment is the one with the cable in it.
        bool clear = levels_[(size_t) top] > howhard::kNote; for (int i = 0; i < count_; ++i) clear = clear && (i == top || levels_[(size_t) i] < 0.25f * levels_[(size_t) top]); if (! clear || top != leads_) { leads_ = clear ? top : -1; lead_ = 0.0f; } else lead_ += dt;
        const int at = mine() - base_; if (! isPositiveAndBelow (at, count_)) return; if (lead_ >= 0.4f && top != at && ! fixed_ && ! stereo_ && base_ + top != others()) { const float l = levels_[(size_t) top]; toSocket (base_ + top); levels_[(size_t) top] = l; leads_ = top; lead_ = 0.4f; return; }
        const float peak = now[(size_t) at], level = levels_[(size_t) at]; heardFor_ = level > howhard::kNote && level > 0.25f * levels_[(size_t) top] ? heardFor_ + dt : 0.0f; if (! heard_ && heardFor_ > 0.15f && (count_ == 1 || lead_ >= 0.4f || fixed_ || stereo_ || ownMicrophone() || heardFor_ > 0.8f)) { heard_ = true; problem_ = {}; if (sets()) measure_.start (3.0); }
        if (peak >= howhard::kClips) { clipped_ = 3.0f; set_ = false; hardest_ = 0.0f; if (sets() && heard_) measure_.start (3.0); return; } if (clipped_ > 0.0f || ! sets()) return;
        // Once it is set, a note that is harder still takes it down again.
        if (measure_.step (peak, dt)) { hardest_ = measure_.top(); setLevel(); set_ = true; } else if (set_ && peak > hardest_ * 1.06f) { hardest_ = peak; setLevel(); }
    }
    bool sets() const { return first_ && ! playsKeys() && (sings() || ! ownMicrophone()); }      // later the gain is the player's own
    void setLevel() { auto c = owner_.rig.inputs(); (sings() ? c.micDb : c.instrumentDb) = howhard::Measure::gain (hardest_, howhard::goal (sings())); owner_.rig.setInputs (c); }

    String answer (bool& bad, bool& good) const
    {
        if (busy_.isNotEmpty()) return busy_; if (problem_.isNotEmpty()) { bad = true; return problem_; } if (playsKeys()) { if (board_ <= 1) return "A is C. The keys come up together with your sound"; good = heard_; return heard_ ? "We hear you" : "Press a key"; }
        const String socket = "In " + String (mine() + 1) + (stereo_ ? " and " + String (mine() + 2) : String()); if (in_.getSelectedId() <= 1) return sings() ? "Choose the microphone, or plug it in now" : "Plug in your interface now, or choose it here"; if (count_ == 0) return "This device has stopped. Choose it again, or another one";
        if (clipped_ > 0.0f) { bad = true; return ownMicrophone() ? "Too loud. Step back from the microphone" : "Too loud at the interface. Turn its gain knob down"; } if (! sings() && ownMicrophone()) return "This is the microphone of the computer. Plug in your interface, or use headphones";
        if (fixed_ && lead_ >= 0.4f && base_ + leads_ != mine()) return "Nothing at " + socket + ", but something at In " + String (base_ + leads_ + 1);
        good = heard_; if (heard_) return set_ ? "Level set" + String (first_ ? ". Now choose a sound below" : "") : "We hear you on " + socket + (measure_.on() ? sings() ? ". Now as loud as you ever sing" : ". Now as hard as you ever do" : "");
        return (found_.isNotEmpty() ? found_ + " found. " : String()) + (sings() ? "Say something" : "Play a string");
    }

    // ---- the end of it
    void close()
    {
        listens_ = false;
        rest_.stopTimer(); quiet_.stopTimer(); midiList_ = {}; devices_->removeChangeListener (this); devices_->removeAudioCallback (&ears_); if (busy_.isNotEmpty()) { busy_ = {}; way_.clear(); if (ranBefore_) openAs (before_.in.type, beforeSetup_); }
        openChannels (narrow()); route(); if (! wasOff_ && standaloneApp().muteInput) standaloneApp().muteInput (false);
    }
    void leave()
    {
        if (! isVisible()) return; close(); setVisible (false); const auto& app = standaloneApp(); if (app.welcomed) app.welcomed(); if (app.save) app.save(); if (first_) owner_.showTab (RigEditor::rigPlace); if (owner_.isShowing()) owner_.grabKeyboardFocus();
    }
    void start (int i)
    {
        if (! sounds_[(size_t) i].isEnabled()) return; const bool withKeys = playsKeys(); wasOff_ = true; close(); owner_.startWith (sounds_[(size_t) i].is.preset); setVisible (false); const auto& app = standaloneApp(); if (app.muteInput) app.muteInput (false); if (app.welcomed) app.welcomed(); owner_.showTab (RigEditor::rigPlace); owner_.firstSounds(); if (withKeys) owner_.showKeys (true); if (app.save) app.save();
        owner_.message (withKeys ? "The letters A to P play it, and so does your keyboard. More sounds are in the list" : "The up and down keys play the next sound in the list");
    }

    RigEditor& owner_; AudioDeviceManager* devices_; Ears ears_; bool listens_ = false; Later rest_, quiet_; MidiDeviceListConnection midiList_;
    theme::Segments what_; ComboBox in_, out_, midi_; std::array<SocketKey, Ears::kMost> sockets_; std::array<SoundKey, 4> sounds_; TextButton test_, faster_, done_, skip_;
    std::vector<Entry> ins_, outs_; StringArray known_; std::vector<Pair> way_; Pair before_; Plugs beforePlugs_; AudioDeviceManager::AudioDeviceSetup beforeSetup_; bool ranBefore_ = false, quietly_ = false, twinFailed_ = false, noFaster_ = false;
    Array<MidiDeviceInfo> boards_; int board_ = 1;
    int instrument_ = 0, mic_ = -1, base_ = 0, count_ = 0; bool stereo_ = false, line_ = false, fixed_ = false;      // sockets of the interface, from 0; base_: the first one shown; fixed_: the player has chosen it himself
    std::array<float, Ears::kMost> levels_ {}; int leads_ = -1; float lead_ = 0.0f, heardFor_ = 0.0f, clipped_ = 0.0f, hardest_ = 0.0f; bool heard_ = false, set_ = false; howhard::Measure measure_; double last_ = 0.0;
    String busy_, problem_, found_; bool first_ = true, wasOff_ = true, filling_ = false, ran_ = false; int focus_ = 0;
    std::array<Rectangle<int>, 4> q_; Rectangle<int> page_, poster_, answer_, note_;
};
} // namespace

std::unique_ptr<Panel> makeWelcomePanel (RigEditor& o) { return std::make_unique<WelcomePanel> (o); }
