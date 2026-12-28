// The looper page. Its subject is the large round control of each of the four tracks: a press
// records, the next one closes the loop. Under it are what the track is doing, in words, its wave
// and its level; what is needed now and then is behind More. The line at the bottom says how all
// tracks record. Loops that take turns and Reverse solo are behind the More of the page: Next part and Reverse solo come
// into the line at the top when they are in use. Grey is at rest, blue plays, and red is only on the page while something
// is recorded. The Reverse Lab is the other half of this place.
#include "../PluginEditor.h"
#include "../MidiTargets.h"

#include <future>
#include <mutex>
#include <optional>

using namespace juce;
using theme::ko;

// How the menu behind More gets onto the screen. A test puts its own function here, so that nothing opens.
std::function<void (PopupMenu&, const PopupMenu::Options&, std::function<void (int)>)> showLooperMenu
    = [] (PopupMenu& m, const PopupMenu::Options& o, std::function<void (int)> done) { m.showMenuAsync (o, std::move (done)); };

namespace
{
using L = mr::Looper;
using A = L::Action;
using S = L::State;
using W = L::Waiting;
constexpr float kTurn = MathConstants<float>::twoPi;
constexpr int kPoints = 180;

Rectangle<float> disc (Point<float> c, float r) { return Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c); }
float widthOf (const Font& f, const String& s) { return GlyphArrangement::getStringWidth (f, s); }
Colour on (float white) { return theme::panel.interpolatedWith (Colours::white, white); }      // a quiet field, opaque

// What a track is doing, in words, and what a press does next, in words and as a sign.
enum class Sign { dot, loop, plus, play, file };
struct Face { const char* state; const char* next; Sign sign; };
Face faceOf (S state)
{
    switch (state)
    {
        case S::empty:       return { "Press to record", "", Sign::dot };
        case S::armed:       return { "Get ready", "Press to cancel", Sign::dot };
        case S::recording:   return { "Recording", "Press to loop", Sign::loop };
        case S::overdubbing: return { "Overdubbing", "Press to play", Sign::play };
        case S::playing:     return { "Playing", "Press to overdub", Sign::plus };
        case S::stopped:     return { "Stopped", "Press to play", Sign::play };
    }
    return {};
}
bool records (S s) { return s == S::recording || s == S::overdubbing; }

// The first of these wordings that fits, or the last one.
String fitting (const Font& f, float width, std::initializer_list<String> list)
{
    for (const auto& s : list) if (widthOf (f, s) <= width) return s;
    return *(list.end() - 1);
}

// The name of a file with at most this many letters. What gives way is the middle: the beginning
// and the end, where the number of the take and the ending are, tell files apart.
String shortened (const String& name, int most)
{
    if (name.length() <= most) return name;
    const int end = (most - 1) * 2 / 5; return name.substring (0, most - 1 - end).trimEnd() + String::charToString ((juce_wchar) 0x2026) + name.getLastCharacters (end).trimStart();
}

// The focus is only shown to those who walk the page with the Tab key.
bool byKeys = false;
void focusCame (Component::FocusChangeType c) { if (c != Component::focusChangedDirectly) byKeys = c == Component::focusChangedByTabKey; }
bool showsFocus (const Component& c)          { return byKeys && c.hasKeyboardFocus (false); }

// --- buttons -----------------------------------------------------------------
// They look as in theme::Look. Two things are added: one that erases asks first, and the
// keyboard goes on to another control when this one goes out.
class Key : public TextButton
{
public:
    explicit Key (const String& label, bool erases = false) : TextButton (label), erases_ (erases) { setMouseCursor (MouseCursor::PointingHandCursor); }
    std::function<void()> action, onMenu;
    void mouseDown (const MouseEvent& e) override { if (e.mods.isPopupMenu() && onMenu) { onMenu(); return; } TextButton::mouseDown (e); }
    int ask = 0;                                   // frames left to press again
    static constexpr int kAsk = 75, kPause = 18;   // it is asked that long; before a pause of 0.6 s nothing counts as an answer
    std::array<Component*, 2> heirs {};            // who gets the keyboard when this key goes out: without one the window would be deaf

    int natural() const { return roundToInt (widthOf (theme::body(), getName())) + 28; }
    void calm() { if (ask > 0) { ask = 0; repaint(); } }
    void clicked() override
    {
        // A double-click, or Return held down, is one press: it asks and does not answer.
        if (erases_ && (ask == 0 || ask > kAsk - kPause)) { ask = kAsk; repaint(); return; }
        ask = 0; if (action) action(); repaint();
    }
    void step() { if (ask > 0 && --ask == 0) repaint(); }
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto a = getLocalBounds().toFloat(); const float r = jmin (18.0f, a.getHeight() * 0.5f), fade = isEnabled() ? 1.0f : 0.4f; const bool lit = getToggleState();
        g.setColour ((ask > 0 ? theme::alarm : lit ? theme::accent.darker (over ? 0.08f : 0.0f) : theme::field (over, down)).withMultipliedAlpha (fade)); g.fillRoundedRectangle (a, r);
        if (showsFocus (*this)) { g.setColour (theme::accent); g.drawRoundedRectangle (a.reduced (0.75f), r - 0.75f, 1.5f); }
        theme::write (g, ask > 0 ? ko ("Sure?") : getButtonText(), a, ask > 0 ? theme::bodyStrong() : theme::body(), (ask > 0 || lit ? theme::night : theme::ink).withMultipliedAlpha (fade), Justification::centred);
    }
    void focusGained (FocusChangeType c) override { focusCame (c); Button::focusGained (c); }
    void enablementChanged() override
    {
        Button::enablementChanged(); if (isEnabled() || ! hasKeyboardFocus (false)) return;
        for (auto* h : heirs) if (h != nullptr && h->isEnabled()) { h->grabKeyboardFocus(); return; }
    }
private:
    bool erases_;
};

// --- a value on a line ---------------------------------------------------------
// The name before it, the number behind it. The blue begins where nothing is changed: at
// the left, or in the middle for left and right.
class Line : public Component
{
public:
    Line (const String& name, double lo, double hi, double step, double usual, std::function<String (double)> words) : name_ (name), words_ (std::move (words))
    {
        slider.setSliderStyle (Slider::LinearHorizontal); slider.setTextBoxStyle (Slider::NoTextBox, true, 0, 0); slider.setRange (lo, hi, step); slider.setDoubleClickReturnValue (true, usual); slider.setValue (usual, dontSendNotification);
        slider.setTitle (name); slider.setMouseCursor (MouseCursor::LeftRightResizeCursor); slider.setWantsKeyboardFocus (true); addAndMakeVisible (slider);
    }
    struct Rail : Slider
    {
        bool middle = false;
        void paint (Graphics& g) override
        {
            const float y = (float) getHeight() * 0.5f, x0 = (float) getPositionOfValue (getMinimum()), x1 = (float) getPositionOfValue (getMaximum()), x = (float) getPositionOfValue (getValue()), from = middle ? (x0 + x1) * 0.5f : x0; const bool live = isMouseOverOrDragging();
            g.setColour (Colours::white.withAlpha (0.12f)); g.fillRoundedRectangle (x0, y - 2.0f, x1 - x0, 4.0f, 2.0f);
            g.setColour (theme::accent); g.fillRoundedRectangle (jmin (from, x), y - 2.0f, std::abs (x - from), 4.0f, 2.0f);
            g.setColour (Colours::white); g.fillEllipse (disc ({ x, y }, live ? 8.0f : 7.0f)); if (showsFocus (*this)) { g.setColour (theme::accent); g.drawEllipse (disc ({ x, y }, 10.0f), 1.5f); }
        }
        void focusGained (FocusChangeType c) override { focusCame (c); repaint(); }
        void focusLost (FocusChangeType) override     { repaint(); }
    } slider;
    int before = 0, behind = 0;                    // room for the name and the number
    void paint (Graphics& g) override
    {
        const auto a = getLocalBounds().toFloat(); theme::write (g, name_, a, theme::body(), theme::dim);
        theme::write (g, words_ (slider.getValue()), a, theme::body(), theme::ink, Justification::centredRight);
    }
    // The rail keeps a little room at both ends for its knob.
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedLeft (before).withTrimmedRight (behind)); }
    void show (double v) { if (! slider.isMouseButtonDown() && ! exactlyEqual (v, slider.getValue())) { slider.setValue (v, dontSendNotification); repaint(); } }
private:
    String name_; std::function<String (double)> words_;
};

// --- one of several, also with the arrow keys ----------------------------------
class Choice : public theme::Segments
{
public:
    Choice (const String& label, const StringArray& items) : items_ (items) { setItems (items); setTitle (label); setMouseCursor (MouseCursor::PointingHandCursor); setWantsKeyboardFocus (true); }
    void choose (int i) { at_ = i; Segments::choose (i); }
    bool rename (const StringArray& items) { if (items == items_) return false; items_ = items; setItems (items); repaint(); return true; }
    int natural() const { float w = 0.0f; for (auto& s : items_) w = jmax (w, widthOf (theme::bodyStrong(), s)); return roundToInt ((w + 20.0f) * (float) items_.size()) + 6; }
    void paint (Graphics& g) override { Segments::paint (g); if (showsFocus (*this)) theme::ring (g, getLocalBounds().toFloat().reduced (0.75f), 9.25f, theme::accent); }
    bool keyPressed (const KeyPress& k) override
    {
        const int to = k == KeyPress::leftKey ? jmax (0, at_ - 1) : k == KeyPress::rightKey ? jmin (items_.size() - 1, at_ + 1) : -1; if (to < 0) return false;
        choose (to); if (onPick) onPick (to); return true;
    }
    void focusGained (FocusChangeType c) override { focusCame (c); repaint(); }
    void focusLost (FocusChangeType) override     { repaint(); }
private:
    StringArray items_; int at_ = 0;
};

// --- the control of a track ------------------------------------------------------
class Ring : public Button
{
public:
    explicit Ring (int t) : Button (ko ("Track ") + String (t + 1)) { setMouseCursor (MouseCursor::PointingHandCursor); setTriggeredOnMouseDown (true); }
    bool hitTest (int x, int y) override { return Point<int> (x, y).toFloat().getDistanceFrom (getLocalBounds().toFloat().getCentre()) < radius(); }

    // done: how far round, or below 0 while nobody knows how long it gets. busy: a file is on its way
    // into the track. lead: the next one to record. fresh: the page has just opened, so nothing fades.
    void step (const L::TrackStatus& s, float done, int beats, bool busy, bool lead, bool fresh)
    {
        const bool same = s.state == state_ && s.beatsLeft == left_ && beats == beats_ && busy == busy_ && lead == lead_ && exactlyEqual (done, done_);
        state_ = s.state; left_ = s.beatsLeft; done_ = done; beats_ = beats; busy_ = busy; lead_ = lead;
        const auto fill = busy ? on (0.065f) : state_ == S::recording ? theme::record : state_ == S::overdubbing ? theme::panel.interpolatedWith (theme::record, 0.40f) : state_ == S::playing ? theme::panel.interpolatedWith (theme::accent, 0.20f) : on (state_ == S::armed || lead ? 0.15f : 0.065f);
        const auto was = fill_; const bool fades = fill != was; fill_ = fresh ? fill : was.interpolatedWith (fill, 0.45f); if (fill_ == was) fill_ = fill;
        if (! same || fades || fresh) repaint();
    }

    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto c = getLocalBounds().toFloat().getCentre(); const float R = radius(), w = R > 110.0f ? 6.0f : 5.0f, r = (R - w - 11.0f) * (down ? 0.975f : 1.0f); over = over && isEnabled();
        // The way round, as on every scale: marks that are lit as far as it has come. The beats are the long ones.
        const int marks = beats_ > 1 && beats_ <= 32 ? beats_ * jmax (1, 64 / beats_) : 64, each = beats_ > 1 && beats_ <= 32 ? marks / beats_ : 16; const auto arc = [&] (float to, Colour k) { for (int i = 0; i < marks; ++i) { const float t = (float) i / (float) marks; if (t > to) break; const float at = kTurn * t; g.setColour (k); g.drawLine ({ c.getPointOnCircumference (R - (i % each == 0 ? w + 6.0f : w + 2.0f), at), c.getPointOnCircumference (R, at) }, 2.0f); } };
        const bool live = ! busy_ && (records (state_) || state_ == S::playing); const auto k = records (state_) ? theme::record : live ? theme::accent : theme::faint;
        arc (1.0f, Colours::white.withAlpha (0.28f)); if (! busy_ && state_ != S::empty && state_ != S::armed && std::abs (done_) > 0.002f) arc (done_ < 0.0f ? 1.0f : done_, k);
        g.setColour (fill_.interpolatedWith (Colours::white, over ? 0.07f : 0.0f)); g.fillEllipse (disc (c, r));
        if (showsFocus (*this)) { g.setColour (theme::accent); g.drawEllipse (disc (c, r - 1.0f), 2.0f); }
        const auto ink = state_ == S::recording ? Colours::white : busy_ ? theme::dim : state_ == S::overdubbing ? theme::alarm.interpolatedWith (Colours::white, 0.45f) : state_ == S::playing ? theme::onText : state_ == S::empty ? theme::record.withAlpha (lead_ || over ? 1.0f : 0.45f) : theme::ink;
        if (state_ == S::armed && left_ > 0 && ! busy_) { theme::write (g, String (left_), disc (c, r), theme::display (r * 0.8f), ink, Justification::centred); return; }
        const float q = r * 0.24f; Path p; const PathStrokeType pen (q * 0.30f, PathStrokeType::curved, PathStrokeType::rounded);
        switch (busy_ ? Sign::file : faceOf (state_).sign)
        {
            case Sign::dot:  p.addEllipse (disc (c, q * 0.95f)); break;
            case Sign::play: p.addTriangle (c.x - q * 0.72f, c.y - q, c.x - q * 0.72f, c.y + q, c.x + q * 1.05f, c.y); p = p.createPathWithRoundedCorners (q * 0.25f); break;
            case Sign::plus: { Path s; s.startNewSubPath (c.x - q, c.y); s.lineTo (c.x + q, c.y); s.startNewSubPath (c.x, c.y - q); s.lineTo (c.x, c.y + q); pen.createStrokedPath (p, s); break; }
            case Sign::loop:
            {
                // Nearly once round, and an arrow where it begins again.
                Path s; s.addCentredArc (c.x, c.y, q, q, 0.0f, 0.75f, kTurn, true); pen.createStrokedPath (p, s);
                Path tip; tip.addTriangle (c.x - q * 0.10f, c.y - q * 1.55f, c.x - q * 0.10f, c.y - q * 0.45f, c.x + q * 0.60f, c.y - q); g.setColour (ink); g.fillPath (tip); break;
            }
            case Sign::file:
            {
                Path s; s.startNewSubPath (c.x, c.y - q); s.lineTo (c.x, c.y + q * 0.35f);
                s.startNewSubPath (c.x - q * 0.55f, c.y - q * 0.15f); s.lineTo (c.x, c.y + q * 0.4f); s.lineTo (c.x + q * 0.55f, c.y - q * 0.15f); s.startNewSubPath (c.x - q * 0.8f, c.y + q); s.lineTo (c.x + q * 0.8f, c.y + q); pen.createStrokedPath (p, s); break;
            }
        }
        g.setColour (ink); g.fillPath (p);
    }
    void focusGained (FocusChangeType c) override { focusCame (c); Button::focusGained (c); }
private:
    float radius() const { return (float) jmin (getWidth(), getHeight()) * 0.5f; }
    S state_ = S::empty; int left_ = 0, beats_ = 0; float done_ = 0.0f; bool busy_ = false, lead_ = false;
    Colour fill_ { on (0.065f) };
};

// --- whether any sound is running ----------------------------------------------
// The looper works in the audio thread. Without one a press would wait in its queue and run
// by itself when the device comes back. The engine measures its load in every block, so the
// value moves as long as there are blocks.
class Pulse
{
public:
    enum class Is { unknown, beating, still };
    explicit Pulse (RigProcessor& r) : rig_ (r) { forget(); }
    void forget() { seen_ = rig_.meters().cpu.load(); quiet(); known_ = false; }
    void tick()   { ++looks_; now(); }
    int beats() const { return beats_; }           // how often the value has been seen to move
    Is now()
    {
        if (const float v = rig_.meters().cpu.load(); v != seen_) { seen_ = v; quiet(); known_ = true; ++beats_; }
        if (auto* m = standaloneApp().devices) if (auto* d = m->getCurrentAudioDevice(); d == nullptr || ! d->isPlaying()) return Is::still;
        // Time counts, not ticks, which are rare on a busy computer. The three looks are for a computer that stood still as a whole.
        return looks_ >= 3 && Time::getMillisecondCounterHiRes() - since_ >= kQuiet ? Is::still : known_ ? Is::beating : Is::unknown;
    }
private:
    void quiet() { since_ = Time::getMillisecondCounterHiRes(); looks_ = 0; }
    static constexpr double kQuiet = 450.0;        // ms: longer than any usual block
    RigProcessor& rig_; float seen_ = 0.0f; double since_ = 0.0; int looks_ = 0, beats_ = 0; bool known_ = false;
};

// Where a press leads a track while no time passes, as it is with everything that waits in the looper's queue.
S leads (A a, S from, S first)
{
    switch (a)
    {
        case A::clear: case A::clearAll: return S::empty;
        case A::stop: case A::stopAll:   return from == S::empty || from == S::armed ? S::empty : S::stopped;
        case A::playAll:                 return from == S::stopped ? S::playing : from;
        case A::undoRedo:                return from == S::overdubbing ? S::playing : from;
        case A::main:                    break;
        default:                         return from;
    }
    switch (from)
    {
        case S::empty:       return S::recording;
        case S::armed:       return S::empty;
        case S::recording:   return first == S::recording ? S::playing : S::empty;       // one that has only just begun has no length
        case S::playing:     return S::overdubbing;
        case S::overdubbing: return S::playing;
        case S::stopped:     return S::playing;
    }
    return from;
}

// --- files -------------------------------------------------------------------------
// One file on its way to or from a track, on a thread of its own.
struct Errand
{
    // What a track holds: its length and its wave. Any new sound on it changes one of them.
    struct Content
    {
        int length = 0; std::vector<float> wave;
        static Content of (const L& l, int t) { Content c { l.status (t).length, std::vector<float> (1024) }; l.overview (t, c.wave.data(), (int) c.wave.size()); return c; }
        bool operator== (const Content&) const = default;
    };
    int track = 0; bool save = false; File file; Content before; double rate = 48000.0;
    enum class End { done, failed, changed } end = End::done; String why;       // how it went, when the thread has ended
    std::mutex gate; bool off = false;             // closed while the thread works with the looper that plays. off: the page has gone, keep away from it
};

void run (Errand& e, L& looper)
{
    const auto path = [] (const File& f) { return f.getFullPathName().toStdString(); }; std::string error; File from = e.file, ready;
    const auto closed = [&] { return std::unique_lock (e.gate); }; const auto ends = [&] (bool ok) { e.end = ok ? Errand::End::done : Errand::End::failed; e.why = ui::text (error); };
    if (e.save) { const auto lock = closed(); ends (looper.saveTrack (e.track, path (e.file), error)); return; }

    // Converting the sample rate of a long file takes seconds. That happens in a looper of our
    // own, for which nobody has to wait; what comes out of it is loaded quickly.
    double own = 0.0, seconds = 0.0; if (auto in = e.file.createInputStream()) if (const std::unique_ptr<AudioFormatReader> r (WavAudioFormat().createReaderFor (in.release(), true)); r != nullptr && r->sampleRate > 0.0) { own = r->sampleRate; seconds = (double) r->lengthInSamples / own; }
    if (seconds > 15.0 && seconds <= L::kMaxTrackSeconds && std::abs (own - e.rate) > 0.5)
        try
        {
            L bench; bench.prepare (e.rate, 512, seconds + 2.0); ready = File::getSpecialLocation (File::tempDirectory).getChildFile (String (brand::file) + " loop " + Uuid().toString() + ".wav");
            if (bench.loadTrack (0, path (e.file), error) && bench.saveTrack (0, path (ready), error)) from = ready;
        }
        catch (const std::exception&) {}           // too little memory for two: then in one go
    {
        const auto lock = closed();
        if (! e.off)
        {
            // A pedal may have recorded on the track in the meantime. An empty one has nothing to lose.
            // Asked again at the last moment, because reading a long file takes a while too.
            bool changed = false; const auto wanted = [&]
            {
                const auto state = looper.status (e.track).state; const auto now = Errand::Content::of (looper, e.track);
                changed = state == S::armed || state == S::recording || state == S::overdubbing || (now.length > 0 && now != e.before); return ! changed;
            };
            if (wanted()) ends (looper.loadTrack (e.track, path (from), error, wanted));
            if (changed) e.end = Errand::End::changed;
        }
    }
    if (ready != File()) ready.deleteFile();
}

// Threads that were still converting when their window was closed. They end by themselves; the
// program waits for them only when it quits, a plug-in when the last one of it is removed.
struct Leftovers : DeletedAtShutdown
{
    static void keep (std::future<void> f)
    {
        if (all == nullptr) all = new Leftovers;
        auto& v = all->threads; v.erase (std::remove_if (v.begin(), v.end(), [] (auto& t) { return t.wait_for (std::chrono::seconds (0)) == std::future_status::ready; }), v.end()); v.push_back (std::move (f));
    }
    ~Leftovers() override { all = nullptr; }
    std::vector<std::future<void>> threads;        // the destructor of each waits for it
    static inline Leftovers* all = nullptr;
};

// --- one track -----------------------------------------------------------------
String levelText (double v) { return v <= -59.9 ? ko ("Off") : String (v, 1) + " dB"; }
String panText (double v)   { const int p = roundToInt (v * 100.0); return p == 0 ? ko ("Center") : (p < 0 ? ko ("Left ") : ko ("Right ")) + String (std::abs (p)); }

class Track : public Component
{
public:
    Track (RigEditor& o, int t, std::function<void (A, int)> send) : ring (t), owner_ (o), t_ (t), send_ (std::move (send))
    {
        const auto wire = [this] (Key& k, A a, const char* tip) { k.action = [this, a] { perform (a); }; k.setTooltip (ko (tip)); };
        wire (stop, A::stop, "Stop this track. With Quantize on, press twice to stop right away"); wire (undo, A::undoRedo, "Remove the last overdub, or bring it back");
        wire (clear, A::clear, "Erase this track. Press, wait a moment, then press again while it says Sure?");
        more.setTooltip (ko ("Reverse, half speed, play once, shuffle, and files")); more.action = [this] { menu(); };
        ring.onClick = [this] { perform (A::main); }; stop.setTriggeredOnMouseDown (true); addAndMakeVisible (ring);
        for (auto* k : { &stop, &undo, &clear, &more }) { k->heirs = { &ring, &more }; addAndMakeVisible (k); }
        level.slider.setSkewFactorFromMidPoint (-12.0); pan.slider.middle = true;
        level.slider.setTooltip (ko ("Volume of this track. Double-click for 0 dB")); pan.slider.setTooltip (ko ("Left and right. Double-click for the center"));
        level.slider.onValueChange = [this] { level.repaint(); change ([this] (L::TrackSettings& s) { s.levelDb = (float) level.slider.getValue(); }); };
        pan.slider.onValueChange = [this] { pan.repaint(); change ([this] (L::TrackSettings& s) { s.pan = (float) pan.slider.getValue(); }); };
        for (auto* l : { &level, &pan }) { l->before = 40; l->behind = 58; addChildComponent (l); }
    }

    template <typename Fn> void change (Fn&& fn) { owner_.rig.edit ([&] (mr::Engine& e) { auto s = e.looper().track (t_); fn (s); e.looper().setTrack (t_, s); }); }
    void perform (A a) { send_ (a, t_); }
    const L::TrackStatus& status() const { return now_; }
    bool low() const { return low_; }                                       // no room below the words
    Rectangle<int> below() const { return waveArea_; }                      // free while the track is empty
    void calm() { clear.calm(); }
    std::function<void (bool save)> file;
    String loading;                                // the name of the file that is on its way into this track

    // What is needed now and then.
    void menu()
    {
        const auto set = owner_.rig.edit ([&] (mr::Engine& e) { return e.looper().track (t_); }); PopupMenu m;
        m.addItem (1, ko ("Reverse"), true, set.reverse); m.addItem (2, ko ("Half speed, one octave lower"), true, set.speed == L::Speed::half);
        m.addItem (3, ko ("Play once, then stop"), true, set.oneShot); m.addItem (4, ko ("Shuffle the loop in slices"), true, set.shuffle.on); m.addItem (7, ko ("Any length, not in step with the first loop"), true, set.length == L::Length::free);
        m.addSeparator(); m.addItem (5, ko ("Load a WAV file..."), canLoad()); m.addItem (6, ko ("Save as a WAV file..."), canSave());
        showLooperMenu (m, PopupMenu::Options().withTargetComponent (more), [safe = SafePointer<Track> (this)] (int pick)
        {
            // The track goes on while the menu is open.
            if (safe == nullptr || pick == 0 || (pick == 5 && ! safe->canLoad()) || (pick == 6 && ! safe->canSave())) return;
            if (pick == 7) safe->change ([] (L::TrackSettings& s) { s.length = s.length == L::Length::free ? L::Length::automatic : L::Length::free; }); else if (pick >= 5) safe->file (pick == 6); else safe->perform (std::array { A::reverse, A::halfSpeed, A::oneShot, A::shuffle }[(size_t) (pick - 1)]);
        });
    }

    // next: the first track that is free, when nothing is being recorded.
    void tick (double rate, bool next, bool fresh)
    {
        const bool look = fresh || ++count_ % 6 == 0 || records (now_.state); L::TrackSettings set; L::MasterStatus master; bool bars = false; const auto was = now_.state;
        owner_.rig.edit ([&] (mr::Engine& e) { auto& l = e.looper(); now_ = l.status (t_); set = l.track (t_); master = l.master(); bars = l.settings().quantise == L::Quantise::bar; if (look || was != now_.state) l.overview (t_, wave_.data(), kPoints); });
        const bool any = now_.state != S::empty, full = now_.length > 0, running = any && now_.state != S::stopped, busy = isBusy();
        const auto part = [] (int a, int b) { return (float) a / (float) jmax (1, b); };
        const float done = now_.state == S::recording ? (master.length > 0 ? std::fmod (part (now_.length, master.length), 1.0f) : -1.0f) : ! full ? 0.0f : now_.reverse ? 1.0f - part (now_.playhead, now_.length) : part (now_.playhead, now_.length);
        ring.setEnabled (! busy); ring.step (now_, done, full && (now_.inStep || t_ == 0) ? roundToInt (master.quarters) : 0, busy, next, fresh);
        level.show (set.levelDb); pan.show (set.pan);
        stop.setEnabled (running); undo.setEnabled (! busy && (now_.canUndo || now_.canRedo)); undo.setButtonText (ko (! now_.canUndo && now_.canRedo ? "Redo" : "Undo")); clear.setEnabled (! busy && any);
        for (auto* k : { &stop, &undo, &clear }) { k->step(); k->setVisible (any && now_.state != S::armed); }      // armed: a press on the circle cancels
        for (auto* l : { &level, &pan }) l->setVisible (full && ! low_);

        const auto face = faceOf (now_.state); const auto type = theme::caption(); const float room = (float) words_.getWidth();
        const auto at = [&] (int frames) { const int s = (int) ((double) frames / rate); return String (s / 60) + ":" + String (s % 60).paddedLeft ('0', 2); };
        const String state = ko (busy ? "Loading" : face.state), time = busy || ! full ? String() : now_.state == S::recording || now_.state == S::stopped ? at (now_.length) : at (roundToInt (done * (float) now_.length)) + " / " + at (now_.length);
        const String note = busy ? fitting (type, room, { loading, shortened (loading, 24) })
                          : now_.memoryFull ? ko ("The loop memory is full")
                          : now_.waiting == W::turn ? ko ("Comes when this part ends") : now_.waiting == W::grid ? ko (bars ? "Waiting for the next bar" : "Waiting for the next beat")
                          : now_.waiting == W::signal ? ko ("Waiting for you to play") : now_.waiting == W::length ? ko ("Recording to the end of the loop") : ko (face.next);
        StringArray on; for (const auto& [is, name] : { std::pair (set.reverse, "reverse"), std::pair (set.speed == L::Speed::half, "half speed"), std::pair (set.oneShot, "play once"), std::pair (set.shuffle.on, "shuffle"), std::pair (set.length == L::Length::free, "any length") }) if (is) on.add (name);
        const auto tags = on.joinIntoString (", "); more.setToggleState (! on.isEmpty(), dontSendNotification);
        ring.setTooltip (busy ? "Loading " + loading : ko (now_.state == S::empty ? "Press and start to play. Press again and the loop starts" : face.next));
        if (state != state_ || note != note_ || time != time_ || next != next_ || tags != tags_ || fresh) { state_ = state; note_ = note; time_ = time; next_ = next; tags_ = tags; repaint(); }
        else if (look || running) repaint (waveArea_);
    }

    void resized() override
    {
        // All but the control has its height; the control takes what is left. What a track gets when
        // it is recorded keeps its place while it is empty, so that nothing jumps.
        auto a = getLocalBounds(); const bool tight = a.getHeight() < 540; low_ = a.getHeight() < 380; using namespace theme::space; const int gap = tight ? m : xl, key = tight ? theme::controlSmall : theme::control;
        const int waveH = tight ? 32 : 56, under = gap + 44 + (low_ ? s : gap + waveH + s + 2 * theme::controlSmall + (tight ? s : l)) + key;      // low: the dock of the keys is under the page. The circle stays large; wave, level and pan make room for it
        const int size = jmin (roundToInt ((float) a.getWidth() * 0.8f), a.getHeight() - theme::controlSmall - (tight ? l : xl) - under, 272);
        a = a.withSizeKeepingCentre (a.getWidth(), jmin (a.getHeight(), size + theme::controlSmall + (tight ? l : xl) + under));
        head_ = a.removeFromTop (theme::controlSmall); more.setBounds (head_.removeFromRight (more.natural())); a.removeFromTop (tight ? l : xl);
        ring.setBounds (a.removeFromTop (size).withSizeKeepingCentre (size, size)); a.removeFromTop (gap); words_ = a.removeFromTop (44); if (low_) { waveArea_ = words_; for (auto* l : { &level, &pan }) l->setVisible (false); a.removeFromTop (s); auto row = a.removeFromTop (key); const int w = (row.getWidth() - 2 * s) / 3; stop.setBounds (row.removeFromLeft (w)); clear.setBounds (row.removeFromRight (w)); undo.setBounds (row.reduced (s, 0)); return; } a.removeFromTop (gap);
        waveArea_ = a.removeFromTop (waveH); a.removeFromTop (s); level.setBounds (a.removeFromTop (theme::controlSmall)); pan.setBounds (a.removeFromTop (theme::controlSmall)); a.removeFromTop (tight ? s : l);
        auto row = a.removeFromTop (key); const int w = (row.getWidth() - 2 * s) / 3; stop.setBounds (row.removeFromLeft (w)); clear.setBounds (row.removeFromRight (w)); undo.setBounds (row.reduced (s, 0));
    }

    void paint (Graphics& g) override
    {
        const auto small = theme::caption(), big = theme::heading(); const auto words = words_.toFloat(), head = head_.toFloat(); const bool idle = now_.state == S::empty && loading.isEmpty();
        theme::write (g, ring.getName(), head, big, theme::ink);
        if (tags_.isNotEmpty()) theme::write (g, tags_.substring (0, 1).toUpperCase() + tags_.substring (1), head.withY (head.getBottom()).withHeight (16.0f).withWidth ((float) getWidth()), small, theme::onText);
        const auto gap = time_.isEmpty() ? 0.0f : 8.0f; const float w1 = widthOf (big, state_), w2 = widthOf (theme::body(), time_), x = words.getCentreX() - (w1 + gap + w2) * 0.5f;
        theme::write (g, state_, words.withX (x).withWidth (w1 + 4.0f).withHeight (24.0f), big, idle && ! next_ ? theme::faint : theme::ink);
        theme::write (g, time_, words.withX (x + w1 + gap).withWidth (w2 + 4.0f).withHeight (24.0f).translated (0.0f, 1.0f), theme::body(), theme::dim);
        theme::write (g, note_, words.withTrimmedTop (26.0f).withHeight (18.0f), small, theme::dim, Justification::centred);
        if (now_.length <= 0 || loading.isNotEmpty() || low_) return;

        // The wave in thin bars; what has been played is lit.
        const auto a = waveArea_.toFloat(); const int n = jmax (1, waveArea_.getWidth() / 4); const bool rec = now_.state == S::recording, live = rec || now_.state == S::overdubbing || now_.state == S::playing;
        const float headAt = rec ? 1.0f : (float) now_.playhead / (float) now_.length, wide = a.getWidth() / (float) n;
        for (int i = 0; i < n; ++i)
        {
            float peak = 0.0f; for (int k = i * kPoints / n; k < jmax (i * kPoints / n + 1, (i + 1) * kPoints / n); ++k) peak = jmax (peak, wave_[(size_t) k]);
            const float t = ((float) i + 0.5f) / (float) n; const bool played = live && (now_.reverse && ! rec ? t >= headAt : t <= headAt);
            g.setColour (played ? (records (now_.state) ? theme::record : theme::accent) : theme::ink.withAlpha (0.28f));
            g.fillRoundedRectangle (Rectangle<float> (2.5f, jmax (2.5f, a.getHeight() * std::pow (jlimit (0.0f, 1.0f, peak), 0.7f))).withCentre ({ a.getX() + wide * ((float) i + 0.5f), a.getCentreY() }), 1.25f);
        }
    }

    Ring ring;
    Line level { ko ("Level"), -60.0, 6.0, 0.1, 0.0, levelText }, pan { ko ("Pan"), -1.0, 1.0, 0.01, 0.0, panText };
    Key stop { ko ("Stop") }, undo { ko ("Undo") }, clear { ko ("Clear"), true }, more { ko ("More") };
private:
    bool isBusy() const  { return loading.isNotEmpty() && ! records (now_.state) && now_.state != S::armed; }       // a pedal can still record
    bool canLoad() const { return loading.isEmpty() && ! records (now_.state) && now_.state != S::armed; }
    bool canSave() const { return ! isBusy() && now_.length > 0 && now_.state != S::recording; }
    RigEditor& owner_; int t_, count_ = 5; std::function<void (A, int)> send_; L::TrackStatus now_; std::array<float, kPoints> wave_ {};
    Rectangle<int> head_, words_, waveArea_; bool next_ = false, low_ = false;
    String state_, note_, time_, tags_;            // tags_: which of the switches behind More are on
};

// --- the page --------------------------------------------------------------------
class LooperPanel : public Panel, private Timer
{
public:
    explicit LooperPanel (RigEditor& o) : owner_ (o), pulse_ (o.rig)
    {
        for (int t = 0; t < L::kTracks; ++t)
        {
            auto& p = tracks_[(size_t) t]; p = std::make_unique<Track> (o, t, [this] (A a, int track) { command (a, track); }); addAndMakeVisible (*p);
            p->file = [this, t] (bool save) { file (t, save); };
        }
        const auto all = [this] (Key& k, A a, const char* tip) { k.action = [this, a] { command (a, -1); }; k.setTooltip (ko (tip)); addChildComponent (k); };
        all (play_, A::playAll, "Play all tracks"); all (stop_, A::stopAll, "Stop all tracks"); all (clear_, A::clearAll, "Erase all tracks. Press, wait a moment, then press again while it says Sure?");
        all (next_, A::nextPart, "The next loop that holds something takes over when this part ends. Right-click for a pedal"); solo_.action = [this] { flipSolo(); }; solo_.setTooltip (ko ("What you play comes back to front, one stretch later. The loops go on. Right-click for its length and a pedal")); addChildComponent (solo_);
        more_.setTooltip (ko ("Loops that take turns, for verse and chorus, and Reverse solo")); more_.action = [this] { open_ = ! open_; arrange(); }; addAndMakeVisible (more_);
        next_.onMenu = [this] { pedal (A::nextPart, next_); }; solo_.onMenu = [this] { pedal (A::reverseSolo, solo_); };
        for (auto* k : { &play_, &stop_, &next_ }) k->setTriggeredOnMouseDown (true);
        parts_.setTooltip (ko ("One at a time is for verse and chorus: a loop that you start waits until the one that plays has ended. Over loop 1 keeps the first one going")); change_.setTooltip (ko ("When the next part takes over: when this one has ended, or sooner. Quantize says whether that is the next bar, the next beat, or at once"));
        parts_.onPick = [this] (int i) { set ([i] (L::Settings& s) { s.turns = (L::Turns) i; }); show (false); }; change_.onPick = [this] (int i) { set ([i] (L::Settings& s) { s.changeAt = (L::ChangeAt) i; }); };
        next_.heirs = { &stop_, &tracks_[0]->ring }; play_.heirs = { &stop_, &tracks_[0]->ring }; stop_.heirs = { &play_, &tracks_[0]->ring }; clear_.heirs = { &tracks_[0]->ring, nullptr };
        quantise_.setTooltip (ko ("Start and stop exactly on the beat or the bar, in time with the drums")); place_.setTooltip (ko ("Before effects records the dry sound, so you can change the effects later. After effects records what you hear"));
        count_.setTooltip (ko ("Clicks before the recording starts")); keep_.slider.setTooltip (ko ("How much of the old loop stays each time you overdub. 100% keeps everything"));
        quantise_.onPick = [this] (int i) { set ([i] (L::Settings& s) { s.quantise = (L::Quantise) i; }); };
        place_.onPick = [this] (int i) { set ([i] (L::Settings& s) { s.position = (L::Position) i; }); };
        count_.onPick = [this] (int i) { set ([i] (L::Settings& s) { s.countInBeats = 4 * i; }); };
        keep_.slider.onValueChange = [this] { keep_.repaint(); owner_.rig.edit ([&] (mr::Engine& e) { for (int t = 0; t < L::kTracks; ++t) { auto v = e.looper().track (t); v.decay = 1.0f - (float) keep_.slider.getValue() * 0.01f; e.looper().setTrack (t, v); } }); };
        keep_.before = 66; keep_.behind = 44; for (auto* c : { &quantise_, &place_, &count_ }) addAndMakeVisible (c); for (auto* c : { &parts_, &change_ }) addChildComponent (c);
        addAndMakeVisible (keep_); sync();
    }
    ~LooperPanel() override
    {
        if (errand_ == nullptr) return;
        if (errand_->save) { thread_.wait(); return; }                                // a loop is saved to the end
        { const std::lock_guard closed (errand_->gate); errand_->off = true; }        // a load is given up, unless it is about to be done
        Leftovers::keep (std::move (thread_));
    }

    void sync() override
    {
        if (isShowing()) owner_.rig.edit ([] (mr::Engine& e) { e.looper().wake(); });   // so that the first press is not late
        for (auto& t : tracks_) t->calm();
        clear_.calm(); pulse_.forget(); show (true);
    }

    void tick() override { listen(); show (false); report(); }
    // From the line at the foot, whichever page is open: what the circle of this track does, or Play all and Stop all.
    void work (Band, int track) override
    {
        if (track >= 0) { if (errand_ != nullptr && ! errand_->save && errand_->track == track) busy(); else command (A::main, track); return; }
        const bool runs = owner_.rig.edit ([] (mr::Engine& e) { for (int t = 0; t < L::kTracks; ++t) if (const auto s = e.looper().status (t).state; s != S::empty && s != S::stopped) return true; return false; }); command (runs ? A::stopAll : A::playAll, -1);
    }

    // fresh: the page has just been opened.
    void show (bool fresh)
    {
        const double rate = jmax (1.0, owner_.rig.getSampleRate()); bool any = false, running = false, resting = false; int next = -1, loops = 0; const bool was = any_;
        for (int t = L::kTracks; --t >= 0;) { const auto s = tracks_[(size_t) t]->status().state; if (s == S::empty) next = t; }
        for (auto& t : tracks_) if (records (t->status().state) || t->status().state == S::armed) next = -1;
        for (int t = 0; t < L::kTracks; ++t) { tracks_[(size_t) t]->tick (rate, t == next, fresh); const auto s = tracks_[(size_t) t]->status().state; any = any || s != S::empty; loops += tracks_[(size_t) t]->status().length > 0 && s != S::recording; resting = resting || s == S::stopped; running = running || (s != S::empty && s != S::stopped); }
        for (const bool on : { true, false }) for (const auto& [k, can] : { std::pair (&play_, resting), std::pair (&stop_, running), std::pair (&clear_, any), std::pair (&next_, loops > 1) }) if (can == on) k->setEnabled (on);
        if (! any) clear_.calm();
        for (auto* k : { &play_, &stop_, &clear_ }) { k->step(); k->setVisible (any); }
        if (any_ = any; any != was) repaint();
        read(); arrange();
    }

    void resized() override
    {
        // A large window gives the page more space around it, not larger controls.
        using namespace theme::space; auto a = getLocalBounds(); a = a.withSizeKeepingCentre (jmin (a.getWidth(), 1520), jmin (a.getHeight(), 880));
        const int gap = a.getHeight() < 640 ? l : xl; auto low = a.removeFromBottom (theme::control); auto second = low; if (open_) { a.removeFromBottom (s); second = a.removeFromBottom (theme::control); } a.removeFromBottom (gap); auto top = a.removeFromTop (theme::control); a.removeFromTop (gap);
        for (auto* k : { &play_, &stop_, &next_, &solo_ }) if (k == &play_ || k == &stop_ || k->isVisible()) { k->setBounds (top.removeFromLeft (k->natural())); top.removeFromLeft (s); } more_.setBounds (top.removeFromRight (more_.natural())); top.removeFromRight (s); clear_.setBounds (top.removeFromRight (clear_.natural()));
        const int w = (a.getWidth() - (L::kTracks - 1) * xxl) / L::kTracks; for (auto& t : tracks_) { t->setBounds (a.removeFromLeft (w)); a.removeFromLeft (xxl); }
        hint_ = getLocalArea (tracks_[0].get(), tracks_[0]->below()).withX (0).withWidth (getWidth());

        // The options in one line, each behind its name.
        const auto label = [] (const Component& c) { return roundToInt (widthOf (theme::body(), c.getTitle())) + s; }; constexpr int fader = 220; int sum = fader;
        for (auto* c : { &quantise_, &place_, &count_ }) sum += label (*c) + c->natural();
        const int apart = jlimit ((int) m, (int) xxl, (low.getWidth() - sum) / 3); low = low.withSizeKeepingCentre (jmin (low.getWidth(), sum + 3 * apart), low.getHeight()); names_.clear();
        for (auto* c : { &quantise_, &place_, &count_ }) { names_.push_back ({ c->getTitle(), low.removeFromLeft (label (*c)) }); c->setBounds (low.removeFromLeft (c->natural())); low.removeFromLeft (apart); }
        keep_.setBounds (low.removeFromLeft (fader));
        last_ = {}; if (! open_) return;
        second = second.withX (quantise_.getX() - label (quantise_)).withRight (keep_.getRight()); for (auto* c : { &parts_, &change_ }) if (c->isVisible()) { names_.push_back ({ c->getTitle(), second.removeFromLeft (label (*c)) }); c->setBounds (second.removeFromLeft (c->natural())); second.removeFromLeft (apart); } last_ = second;
    }

    void paint (Graphics& g) override
    {
        for (const auto& [name, r] : names_) theme::write (g, name, r.toFloat(), theme::body(), theme::dim);
        if (open_) { g.setFont (theme::caption()); g.setColour (theme::faint); g.drawFittedText (event_, last_, Justification::centredRight, 2, 0.9f); }
        if (! any_ && ! tracks_[0]->low()) theme::write (g, ko ("Press a circle and start to play. Press it again and the loop starts."), hint_.toFloat(), theme::body(), theme::dim, Justification::centred);
    }

private:
    // The switches of a track are settings and need no sound. Everything else does.
    void command (A a, int track)
    {
        if (a >= A::mute && a <= A::shuffle) { owner_.rig.edit ([&] (mr::Engine& e) { e.looper().perform (a, track); }); return; }
        const auto pulse = pulse_.now(); if (pulse != Pulse::Is::still) startTimerHz (20);                 // listens on, also when another page is opened now
        if (pulse == Pulse::Is::unknown) { held_.push_back ({ a, track }); return; }                      // the page has only just opened: until the next tick
        if (pulse == Pulse::Is::still) { noSound(); return; }
        bool done = false, memory = true; owner_.rig.edit ([&] (mr::Engine& e)
        {
            auto& l = e.looper(); Sent now; now.beat = pulse_.beats(); for (int t = 0; t < L::kTracks; ++t) { now.before[(size_t) t] = l.status (t); now.will[(size_t) t] = now.before[(size_t) t].state; }
            if (sent_ && sent_->beat == now.beat) now = *sent_;                                            // the last one is still waiting as well
            done = l.perform (a, track); memory = l.hasMemory(); if (! done) return;
            for (int t = 0; t < L::kTracks; ++t) if (track < 0 || track == t) now.will[(size_t) t] = leads (a, now.will[(size_t) t], now.before[(size_t) t].state);
            sent_ = now;
        });
        if (! done && ! memory) owner_.message ("Not enough memory for the looper"); else if (! done) noSound();
    }
    // What is behind More, and what of it is in use and so in sight without it.
    void arrange()
    {
        const auto s = owner_.rig.edit ([] (mr::Engine& e) { return e.looper().settings(); }); const bool turns = s.turns != L::Turns::together; bool moved = open_ != shown_; shown_ = open_; if (change_.rename ({ ko ("End of part"), ko (s.quantise == L::Quantise::bar ? "Next bar" : s.quantise == L::Quantise::beat ? "Next beat" : "At once") })) moved = true;
        for (const auto& [c, is] : { std::pair ((Component*) &next_, turns && any_), std::pair ((Component*) &solo_, open_ || s.reverseSolo), std::pair ((Component*) &parts_, open_), std::pair ((Component*) &change_, open_ && turns) }) if (c->isVisible() != is) { c->setVisible (is); moved = true; }
        if (const bool lit = turns || s.reverseSolo; more_.getToggleState() != lit) { more_.setToggleState (lit, dontSendNotification); more_.repaint(); } more_.setButtonText (ko (open_ ? "Less" : "More")); if (moved && ! getLocalBounds().isEmpty()) { resized(); repaint(); }
    }
    // The switch is a setting, but it needs a looper that listens.
    void flipSolo() { const bool ok = owner_.rig.edit ([] (mr::Engine& e) { return e.looper().perform (A::reverseSolo); }); if (! ok) owner_.message ("Not enough memory for the looper"); show (false); }
    void pedal (A a, Component& at)
    {
        const auto now = owner_.rig.edit ([] (mr::Engine& e) { return e.looper().settings(); }); const int command = (int) a * (L::kTracks + 1); PopupMenu m; constexpr double beats[] { 0.5, 1.0, 2.0, 4.0 }; const char* const names[] { "Half a beat", "One beat", "Two beats", "Four beats" };
        if (a == A::reverseSolo) { m.addSectionHeader ("Length of a stretch"); for (int i = 0; i < 4; ++i) m.addItem (10 + i, ko (names[i]), true, std::abs (now.soloBeats - beats[i]) < 0.01); m.addSeparator(); m.addItem (1, ko ("On while a pedal is down...")); m.addItem (2, ko ("On and off with a pedal...")); } else m.addItem (2, ko ("Assign a pedal..."));
        const auto old = owner_.rig.pedalsFor (mr::Binding::Target::looper, command); if (! old.empty()) m.addItem (3, ko (old.size() == 1 ? "Forget the pedal" : "Forget the pedals"));
        showLooperMenu (m, PopupMenu::Options().withTargetComponent (at), [safe = SafePointer<LooperPanel> (this), command, old, beats] (int pick)
        {
            if (safe == nullptr || pick == 0) return; auto& rig = safe->owner_.rig; if (pick >= 10) { const double b = beats[pick - 10]; safe->set ([b] (L::Settings& s) { s.soloBeats = b; }); return; }
            if (pick == 3) { miditargets::forget (safe->owner_, old); return; } for (const auto& b : old) rig.dropPedal (b);
            mr::Binding b; b.target = mr::Binding::Target::looper; b.param = command; b.latching = pick == 2; rig.learnMidi (b); safe->owner_.message ("Press the pedal on your MIDI controller once");
        });
    }
    // What changed last, and on which bar.
    static String told (const L::Event& e)
    {
        const auto bar = [] (double b) { return b <= 0.0 ? String() : String (" on bar ") + (std::abs (b - std::round (b)) < 0.02 ? String (roundToInt (b)) : String (b, 1)); }; if (e.kind == L::Event::Kind::saved) return "Loop " + String (e.to + 1) + " saved" + bar (e.bar);
        String s = e.from < 0 ? "Loop " + String (e.to + 1) + (e.kind == L::Event::Kind::recorded ? " recorded" : " started") : "Loop " + String (e.from + 1) + " to " + String (e.to + 1) + (e.kind == L::Event::Kind::recorded ? ", recording" : ""); s << bar (e.bar); if (e.bar > 0.0 && e.askedBar > 0.0 && e.bar - e.askedBar > 0.02) s << ", asked for on " << String (e.askedBar, 1); return s;
    }

    void noSound() { owner_.message (standaloneApp().devices != nullptr ? "No sound is running. Choose an audio device in Settings" : "Your DAW is not sending audio. Press Play there or arm the track"); }

    // What was pressed since the last sign of sound, and where it leads each track.
    struct Sent { int beat = 0; std::array<L::TrackStatus, L::kTracks> before; std::array<S, L::kTracks> will {}; };

    void listen()
    {
        pulse_.tick(); const auto pulse = pulse_.now(); if (pulse == Pulse::Is::unknown) return;
        for (const auto& [a, track] : std::exchange (held_, {})) command (a, track);
        if (sent_ && pulse_.beats() > sent_->beat + 1) sent_.reset();                                      // it has arrived. Twice, because one block may have been under way already
        if (sent_ && pulse == Pulse::Is::still) takeBack (*std::exchange (sent_, {}));
    }

    // The sound had gone just before the press, which now waits in the queue. Nothing may start by itself
    // when the sound returns, so what would start gets its end sent after it. An end may wait.
    void takeBack (const Sent& s)
    {
        const bool waits = owner_.rig.edit ([&] (mr::Engine& e)
        {
            auto& l = e.looper(); const auto same = [] (const L::TrackStatus& a, const L::TrackStatus& b) { return a.state == b.state && a.waiting == b.waiting && a.canUndo == b.canUndo && a.canRedo == b.canRedo; };
            for (int t = 0; t < L::kTracks; ++t) if (! same (s.before[(size_t) t], l.status (t))) return false;       // it did arrive, with the last block
            for (int t = 0; t < L::kTracks; ++t)
            {
                const auto from = s.before[(size_t) t].state, to = s.will[(size_t) t]; if (from == to) continue;
                if (to == S::recording) l.perform (A::clear, t);
                else if (from == S::stopped && to != S::empty) { l.perform (A::stop, t); l.perform (A::stop, t); }     // the second one does not wait for the bar
                else if (to == S::overdubbing) l.perform (A::play, t);
            }
            return true;
        });
        if (waits) noSound();
    }

    template <typename Fn> void set (Fn&& fn) { owner_.rig.edit ([&] (mr::Engine& e) { auto s = e.looper().settings(); fn (s); e.looper().setSettings (s); }); }

    // The settings can change elsewhere: a project is loaded, a pedal is pressed.
    void read()
    {
        L::Settings s; double keep = 0.0; owner_.rig.edit ([&] (mr::Engine& e) { s = e.looper().settings(); keep = 100.0 * (1.0 - (double) e.looper().track (0).decay); });
        quantise_.choose ((int) s.quantise); place_.choose ((int) s.position); count_.choose (jlimit (0, 2, (s.countInBeats + 3) / 4));
        keep_.show (keep); parts_.choose ((int) s.turns); change_.choose ((int) s.changeAt); if (solo_.getToggleState() != s.reverseSolo) { solo_.setToggleState (s.reverseSolo, dontSendNotification); solo_.repaint(); }
        L::Event e; int n = 0; uint32_t count = 0; owner_.rig.edit ([&] (mr::Engine& x) { count = x.looper().eventCount(); if (count != events_) n = x.looper().events (&e, 1); }); if (count != events_) { events_ = count; event_ = n > 0 ? told (e) : String(); repaint (last_); }
    }

    void file (int t, bool save)
    {
        if (busy()) return;
        const auto folder = File::getSpecialLocation (File::userDocumentsDirectory);
        chooser_ = std::make_unique<FileChooser> (ko (save ? "Save loop" : "Load loop"), save ? folder.getChildFile ("loop" + String (t + 1) + ".wav") : folder, "*.wav");
        const int flags = save ? FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting : FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles;
        chooser_->launchAsync (flags, [safe = SafePointer<LooperPanel> (this), t, save] (const FileChooser& f)
        {
            if (safe != nullptr && f.getResult() != File()) safe->transfer (t, save, f.getResult());
        });
    }

public:
    // What follows the dialog. The page's own timer reports the end, also while another page is open.
    void transfer (int t, bool save, File f)
    {
        if (busy()) return;
        if (save && ! f.hasFileExtension ("wav")) f = f.getSiblingFile (f.getFileName() + ".wav").getNonexistentSibling();
        auto* looper = owner_.rig.edit ([] (mr::Engine& e) { return &e.looper(); });
        errand_ = std::make_shared<Errand>(); errand_->track = t; errand_->save = save; errand_->file = f; errand_->before = Errand::Content::of (*looper, t); errand_->rate = jmax (8000.0, owner_.rig.getSampleRate());
        if (! save) tracks_[(size_t) t]->loading = f.getFileName();
        thread_ = std::async (std::launch::async, [e = errand_, looper] { run (*e, *looper); }); startTimerHz (20); show (false);
    }

private:
    bool busy() { if (errand_ != nullptr) tell ("Still working on ", errand_->file, {}); return errand_ != nullptr; }
    void timerCallback() override { listen(); report(); if (errand_ == nullptr && held_.empty() && ! sent_) stopTimer(); }
    // Says something about a file in the line at the top. The line is only as wide as the window leaves it
    // between the tabs and All rows, and what happened must be whole: the name gives way, and in the end it is left out.
    void tell (const String& before, const File& f, const String& after, StringArray without = {})
    {
        const auto type = theme::font (14.0f); const float room = (float) getWidth() - 536.0f; const auto name = f.getFileName(); constexpr int least = 14;
        for (int n = name.length(); n >= jmin (least, name.length()); --n) if (const auto s = before + shortened (name, n) + after; widthOf (type, s) <= room) { owner_.message (s); return; }
        for (const auto& s : without) if (widthOf (type, s) <= room) { owner_.message (s); return; }
        owner_.message (without.isEmpty() ? before + shortened (name, least) + after : without[without.size() - 1]);
    }
    void report()
    {
        if (errand_ == nullptr || thread_.wait_for (std::chrono::seconds (0)) != std::future_status::ready) return;
        thread_.get(); const auto e = std::exchange (errand_, nullptr); tracks_[(size_t) e->track]->loading = {}; show (false); using End = Errand::End;
        if (e->end == End::done) tell (e->save ? "Saved: " : "Loaded: ", e->file, {});
        else if (e->end == End::changed) tell ("Track " + String (e->track + 1) + " was changed meanwhile, so ", e->file, " was not loaded");
        else tell (e->save ? "Could not save " : "Could not open ", e->file, ". " + e->why, { (e->save ? "Could not save the file. " : "Could not open the file. ") + e->why, e->why });
    }

    RigEditor& owner_;
    Pulse pulse_; std::vector<std::pair<A, int>> held_; std::optional<Sent> sent_;       // presses before the first sign of sound, and after the last one
    std::array<std::unique_ptr<Track>, L::kTracks> tracks_;
    Key play_ { ko ("Play all") }, stop_ { ko ("Stop all") }, clear_ { ko ("Clear all"), true }, next_ { ko ("Next part") }, solo_ { ko ("Reverse solo") }, more_ { ko ("More") }; static inline bool open_ = false; bool shown_ = false;      // open_: what is behind More is in sight, also when the page comes again
    Choice parts_ { ko ("Parts"), { ko ("Together"), ko ("One at a time"), ko ("Over loop 1") } }, change_ { ko ("Change"), { ko ("End of part"), ko ("At once") } }; Rectangle<int> last_; String event_; uint32_t events_ = 0;
    Choice quantise_ { ko ("Quantize"), { ko ("Off"), ko ("Beat"), ko ("Bar") } }, place_ { ko ("Record"), { ko ("Before effects"), ko ("After effects") } }, count_ { ko ("Count-in"), { ko ("Off"), ko ("4 beats"), ko ("8 beats") } };
    Line keep_ { ko ("Feedback"), 0.0, 100.0, 1.0, 100.0, [] (double v) { return String (roundToInt (v)) + "%"; } };
    Rectangle<int> hint_; std::vector<std::pair<String, Rectangle<int>>> names_; bool any_ = false;      // any_: some track is not empty
    std::unique_ptr<FileChooser> chooser_;
    std::shared_ptr<Errand> errand_;               // the file under way, or none
    std::future<void> thread_;
};
} // namespace

// The place Loop has two halves: the loops, and the Reverse Lab. The switch between them stands in the middle of the line at the top.
class LoopPage : public Panel
{
public:
    explicit LoopPage (RigEditor& o) : o_ (o), loops_ (std::make_unique<LooperPanel> (o))
    {
        addAndMakeVisible (*loops_); which_.setItems ({ "Loops", "Reverse Lab" }); which_.setTitle ("Loops or Reverse Lab"); which_.setTooltip ("Four loops that run together, or four ways to turn a reverb round"); which_.choose (0); which_.onPick = [this] (int i) { show (i); }; addAndMakeVisible (which_);
    }
    void show (int i)
    {
        which_.choose (i); if (i == 1 && lab_ == nullptr) { lab_ = makeReversePanel (o_); addChildComponent (*lab_); resized(); } loops_->setVisible (i == 0); if (lab_ != nullptr) lab_->setVisible (i == 1); which_.toFront (false); here().sync();
    }
    void sync() override { here().sync(); }
    void open() override { here().open(); }
    bool shows (Band what) override { return what == Band::loops && which_.chosen() == 0; }
    void reveal (Band, int) override { if (which_.chosen() != 0) show (0); }
    void work (Band what, int track) override { if (what == Band::loops) loops_->work (what, track); }
    void tick() override { here().tick(); }
    Rectangle<int> spare() override { return here().spare(); }
    void resized() override
    {
        const auto a = getLocalBounds(); loops_->setBounds (a); if (lab_ != nullptr) lab_->setBounds (a);
        // On the first line of both, wherever that is in a tall window.
        which_.setBounds (a.withSizeKeepingCentre (jmin (a.getWidth(), 1520), jmin (a.getHeight(), 880)).removeFromTop (theme::control).withSizeKeepingCentre (212, theme::control));
    }
    LooperPanel& loops() { return *loops_; }
    Panel* lab() { return lab_.get(); }
private:
    Panel& here() const { return which_.chosen() == 1 && lab_ != nullptr ? *lab_ : (Panel&) *loops_; }
    RigEditor& o_; std::unique_ptr<LooperPanel> loops_; std::unique_ptr<Panel> lab_; theme::Segments which_;
};

std::unique_ptr<Panel> makeLooperPanel (RigEditor& o) { return std::make_unique<LoopPage> (o); }
Panel* showLoopHalf (Panel& page, int half) { auto& p = static_cast<LoopPage&> (page); p.show (half); return half == 1 ? p.lab() : (Panel*) &p.loops(); }      // for tests

// For Tests/app/LooperPanelTest.cpp: what Load and Save do once the dialog has been answered.
void looperFileChosen (Panel& page, int track, bool save, const File& f) { auto* loops = dynamic_cast<LooperPanel*> (&page); (loops != nullptr ? *loops : static_cast<LoopPage&> (page).loops()).transfer (track, save, f); }
