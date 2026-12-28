// The page for recording and playing along, side by side. Left one large key that records what the
// rig plays, how long it has run, how loud it is, and the recordings as a plain list. Right a file
// to play along to, or to send through the rig instead of the instrument.
#include "../PluginEditor.h"
#include "../Light.h"

using namespace juce;
using material::Spring;
using theme::write;

namespace
{
constexpr float kFrame = 1.0f / 30.0f;
const char* const kPlain = " Plain input"; const char* const kPlainVoice = " Plain voice";      // behind the name of the recording they belong to
constexpr int kBatch = 40;                                                           // recordings listed at once
const char* const kReadable = "wav;aif;aiff;flac;mp3;ogg";

String clock (double s) { const int t = jmax (0, (int) s); return String (t / 60) + ":" + String (t % 60).paddedLeft ('0', 2); }

// A take carries its start in its name, which survives copying; the date of the file does not.
const String kTakeName (String (brand::file) + " "), kTakeNameBefore (String (brand::before) + " ");
int nameLength (const String& s) { return s.startsWith (kTakeName) ? kTakeName.length() : s.startsWith (kTakeNameBefore) ? kTakeNameBefore.length() : 0; }      // in front of the date
constexpr int kStamp = 19;                                                           // letters of the date and time behind it
Time started (const String& name)
{
    const auto t = name.substring (nameLength (name)); const auto n = [&t] (int a, int b) { return t.substring (a, b).getIntValue(); };
    if (nameLength (name) == 0 || t.length() < kStamp || ! t.substring (0, kStamp).containsOnly ("0123456789- ") || n (0, 4) < 2000) return {};
    return { n (0, 4), jlimit (0, 11, n (5, 7) - 1), n (8, 10), n (11, 13), n (14, 16), n (17, 19) };
}
int64 minuteOf (Time t) { return t.toMilliseconds() / 60000; }
// The year only when the month could mean another one.
String when (Time t, bool seconds)
{
    const auto now = Time::getCurrentTime(); const bool today = t.getDayOfYear() == now.getDayOfYear() && t.getYear() == now.getYear(), far = std::abs ((now - t).inDays()) > 300.0;
    return (today ? String ("Today") : Time::getMonthName (t.getMonth(), true) + " " + String (t.getDayOfMonth()) + (far ? " " + String (t.getYear()) : String())) + ", " + t.formatted (seconds ? "%H:%M:%S" : "%H:%M");
}

// The last recording of a rig. It outlives the page: the window can be closed while a recording runs
// and be opened again after it has ended by itself. early: why it did, seconds: its length then.
struct Last { File file; double rate = 0.0, seconds = 0.0; String early; bool runs = false; };
Last& lastOf (const Recorder& r) { static std::map<const Recorder*, Last> all; return all[&r]; }

// A round key with a sign. The one that records is what the page is there for: solid blue, and red while it runs.
class Key : public Button
{
public:
    enum class Sign { record, play, listen, load, track, rename, reveal, remove };
    Key (Sign s, const char* tip) : Button ({}), sign (s) { setTooltip (tip); setTitle (tip); setMouseClickGrabsKeyboardFocus (false); lit.stiffness = 900.0f; lit.damping = 60.0f; }
    void step() { lit.target = on ? 1.0f : 0.0f; if (lit.moving()) { lit.step (kFrame); repaint(); } }
    void set (bool b) { if (on != b) { on = b; repaint(); } }
    bool on = false;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }

    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto a = getLocalBounds().toFloat(); const auto c = a.getCentre(); const float r = jmin (a.getWidth(), a.getHeight()) * 0.5f; const bool small = sign >= Sign::load;
        if (sign == Sign::record) { const auto face = theme::record.darker (0.25f * (1.0f - jlimit (0.0f, 1.0f, lit.value))); g.setColour (down ? face.darker (0.15f) : over ? face.brighter (0.12f) : face); g.fillEllipse (a); }
        else if (! small || over) { g.setColour (theme::field (over, down)); g.fillEllipse (a); }
        draw (g, c, r * (sign == Sign::record ? 0.36f : small ? 0.44f : 0.40f), sign == Sign::record ? Colours::white : ! small || over ? theme::ink : theme::dim);
        if (hasKeyboardFocus (true)) { g.setColour (sign == Sign::record ? theme::ink : theme::accent); g.drawEllipse (a.reduced (0.75f), 1.5f); }
    }

private:
    void draw (Graphics& g, Point<float> c, float r, Colour ink)
    {
        Path p; g.setColour (ink);
        switch (sign)
        {
            case Sign::record: { const float t = jlimit (0.0f, 1.0f, lit.value), s = r * (1.0f - 0.12f * t); g.fillPath (theme::smooth (Rectangle<float> (2 * s, 2 * s).withCentre (c), s * (1.0f - 0.72f * t))); return; }
            case Sign::play:
            case Sign::listen:
                if (on) { for (const float x : { -0.48f, 0.48f }) g.fillRoundedRectangle (Rectangle<float> (r * 0.55f, r * 1.8f).withCentre ({ c.x + x * r, c.y }), r * 0.14f); return; }
                p.addTriangle (c.x - r * 0.62f, c.y - r * 0.95f, c.x - r * 0.62f, c.y + r * 0.95f, c.x + r * 0.98f, c.y); g.fillPath (p.createPathWithRoundedCorners (r * 0.2f)); return;
            case Sign::load: p.startNewSubPath (c.x - r, c.y); p.lineTo (c.x + r * 0.35f, c.y); p.startNewSubPath (c.x - r * 0.2f, c.y - r * 0.55f); p.lineTo (c.x + r * 0.35f, c.y); p.lineTo (c.x - r * 0.2f, c.y + r * 0.55f); p.startNewSubPath (c.x + r * 0.92f, c.y - r * 0.85f); p.lineTo (c.x + r * 0.92f, c.y + r * 0.85f); break;
            case Sign::track: for (const float y : { -0.72f, 0.0f, 0.72f }) { p.startNewSubPath (c.x - r, c.y + y * r); p.lineTo (c.x + (y == 0.0f ? -0.1f : 1.0f) * r, c.y + y * r); } p.startNewSubPath (c.x + r * 0.30f, c.y); p.lineTo (c.x + r, c.y); p.startNewSubPath (c.x + r * 0.65f, c.y - r * 0.35f); p.lineTo (c.x + r * 0.65f, c.y + r * 0.35f); break;
            case Sign::rename: p.startNewSubPath (c.x - r * 0.85f, c.y + r * 0.85f); p.lineTo (c.x - r * 0.68f, c.y + r * 0.22f); p.lineTo (c.x + r * 0.48f, c.y - r * 0.94f); p.lineTo (c.x + r * 0.94f, c.y - r * 0.48f); p.lineTo (c.x - r * 0.22f, c.y + r * 0.68f); p.closeSubPath(); break;
            case Sign::reveal: p.startNewSubPath (c.x - r, c.y + r * 0.75f); p.lineTo (c.x - r, c.y - r * 0.7f); p.lineTo (c.x - r * 0.25f, c.y - r * 0.7f); p.lineTo (c.x + r * 0.05f, c.y - r * 0.35f); p.lineTo (c.x + r, c.y - r * 0.35f); p.lineTo (c.x + r, c.y + r * 0.75f); p.closeSubPath(); break;
            case Sign::remove: p.startNewSubPath (c.x - r * 0.9f, c.y - r * 0.6f); p.lineTo (c.x + r * 0.9f, c.y - r * 0.6f); p.startNewSubPath (c.x - r * 0.32f, c.y - r * 0.6f); p.lineTo (c.x - r * 0.32f, c.y - r * 0.98f); p.lineTo (c.x + r * 0.32f, c.y - r * 0.98f); p.lineTo (c.x + r * 0.32f, c.y - r * 0.6f);
                               p.startNewSubPath (c.x - r * 0.68f, c.y - r * 0.6f); p.lineTo (c.x - r * 0.56f, c.y + r * 0.98f); p.lineTo (c.x + r * 0.56f, c.y + r * 0.98f); p.lineTo (c.x + r * 0.68f, c.y - r * 0.6f); break;
        }
        g.strokePath (p, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    Sign sign; Spring lit;
};

// One recording: play it, and under the pointer or once it is chosen what else can be done with it.
class Row : public Component
{
public:
    Row (const File& f) : file (f)
    {
        addAndMakeVisible (listen); for (auto* k : { &load, &track, &rename, &reveal, &remove }) addChildComponent (k); setWantsKeyboardFocus (true);
        for (auto* b : { &yes_, &no_ }) { b->setMouseClickGrabsKeyboardFocus (false); addChildComponent (b); } theme::role (yes_, theme::Role::danger);
        rename.onClick = [this] { type(); }; remove.onClick = [this] { ask (true); }; no_.onClick = [this] { ask (false); }; yes_.onClick = [this] { if (onRemove) onRemove(); };
    }
    std::function<void()> onChoose, onRemove; std::function<void (const String&)> onRename;
    void call (const String& name, const String& under) { if (name != name_ || under != under_) { name_ = name; under_ = under; setTitle (name); repaint(); } }
    void choose (bool b) { if (chosen_ != b) { chosen_ = b; if (! b) ask (false); } }
    // Not in the constructor: forty files take a moment, so the page reads one in each frame.
    bool read()
    {
        if (read_) return false;
        read_ = true; repaint(); WavAudioFormat wav; if (auto in = file.createInputStream()) if (const std::unique_ptr<AudioFormatReader> r (wav.createReaderFor (in.release(), true)); r != nullptr && r->sampleRate > 0) seconds_ = (double) r->lengthInSamples / r->sampleRate;
        return true;
    }
    void step()
    {
        const bool hot = ! asks_ && editor_ == nullptr && (chosen_ || isMouseOver (true) || hasKeyboardFocus (true));
        if (hot != load.isVisible()) { for (auto* k : { &load, &rename, &reveal, &remove }) k->setVisible (hot); track.setVisible (hot && track.onClick != nullptr); repaint(); }
    }
    void resized() override
    {
        constexpr int big = theme::control, small = 32; const int h = getHeight(); listen.setBounds (0, (h - big) / 2, big, big);
        int x = getWidth(); for (auto* k : { &remove, &reveal, &rename, &track, &load }) { if (k == &track && track.onClick == nullptr) continue; x -= small; k->setBounds (x, (h - small) / 2, small, small); x -= theme::space::xs; }
        x = getWidth(); for (auto* b : { &yes_, &no_ }) { x -= 72; b->setBounds (x, (h - small) / 2, 72, small); x -= theme::space::s; }
        if (editor_ != nullptr) editor_->setBounds (field().reduced (6, 4));
    }
    void paint (Graphics& g) override
    {
        if (editor_ != nullptr) { theme::fill (g, field().toFloat(), theme::fieldRadius, theme::field()); return; }
        const int right = asks_ ? no_.getX() : load.isVisible() ? load.getX() : getWidth(); auto a = getLocalBounds().withLeft (listen.getRight() + theme::space::m).withRight (right - theme::space::s).toFloat().withSizeKeepingCentre ((float) (right - theme::space::s - listen.getRight() - theme::space::m), 38.0f);
        write (g, asks_ ? "Delete " + name_ + "?" : name_, a.removeFromTop (20.0f), theme::bodyStrong(), theme::ink);
        write (g, asks_ ? String ("It goes to the recycle bin") : ! read_ ? under_ : (seconds_ > 0.0 ? clock (seconds_) : String ("Empty")) + (under_.isEmpty() ? String() : String::fromUTF8 (" · ") + under_), a, theme::caption(), theme::dim);
    }
    void mouseDown (const MouseEvent&) override { if (onChoose) onChoose(); }
    void focusGained (FocusChangeType) override { if (onChoose) onChoose(); }
    const File file;
    Key listen { Key::Sign::listen, "Listen in your default player" }, load { Key::Sign::load, "Load: play along to this recording" }, track { Key::Sign::track, "Put on a track of the studio" }, rename { Key::Sign::rename, "Rename" }, reveal { Key::Sign::reveal, "Show in folder" }, remove { Key::Sign::remove, "Delete" };
private:
    Rectangle<int> field() const { return getLocalBounds().withLeft (listen.getRight() + theme::space::s).withSizeKeepingCentre (getWidth() - listen.getRight() - theme::space::s, theme::control); }
    void ask (bool b) { if (asks_ == b) return; asks_ = b; yes_.setVisible (b); no_.setVisible (b); step(); repaint(); }
    void type()
    {
        editor_ = std::make_unique<TextEditor>(); editor_->setFont (theme::body()); editor_->setInputRestrictions (80); editor_->setText (name_, false); editor_->setSelectAllWhenFocused (true); editor_->setIndents (4, 4); editor_->setBounds (field().reduced (6, 4)); addAndMakeVisible (*editor_);
        editor_->onReturnKey = [this] { finish (true); }; editor_->onFocusLost = [this] { finish (true); }; editor_->onEscapeKey = [this] { finish (false); }; editor_->grabKeyboardFocus(); editor_->selectAll(); step(); repaint();
    }
    void finish (bool keep)
    {
        const std::shared_ptr<TextEditor> old (std::move (editor_)); if (old == nullptr) return;
        const auto t = old->getText().trim(); old->setVisible (false); MessageManager::callAsync ([old] {});   // it may be calling this itself: it goes a moment later
        repaint(); if (keep && t != name_ && onRename) onRename (t);
    }
    TextButton yes_ { "Delete" }, no_ { "Cancel" }; std::unique_ptr<TextEditor> editor_;
    double seconds_ = 0.0; bool read_ = false, chosen_ = false, asks_ = false; String name_, under_;
};

// Reads a file on a thread of its own, because twenty minutes take seconds, and piece by piece, so
// that it ends at once when the page closes or another file is wanted.
class Loader final : public Thread
{
public:
    Loader (const File& f, double sampleRate, std::function<void()> fn) : Thread ("File player"), file (f), rate (sampleRate), done_ (std::move (fn)) { startThread(); }     // not at low priority: on a busy computer it would never get its turn
    ~Loader() override { stopThread (-1); }
    const File file; const double rate; String error;                  // error and sound: after done
    std::shared_ptr<Recorder::Sound> sound;
private:
    void run() override { sound = Recorder::read (file, rate, error, [this] { return threadShouldExit(); }); if (! threadShouldExit()) done_(); }
    std::function<void()> done_;
};

class RecorderPanel : public Panel, public FileDragAndDropTarget, private AsyncUpdater, private Timer
{
public:
    explicit RecorderPanel (RigEditor& o) : o_ (o), last_ (lastOf (o.rig.recorder))
    {
        if (const auto& r = o_.rig.recorder; ! r.recording() && r.recordedSeconds() <= 0.0 && (last_.seconds > 0.0 || last_.file.getSize() > 1024)) last_ = {};     // of a rig that is gone: this one has its place in memory
        setWantsKeyboardFocus (true); for (auto* k : { &record_, &play_ }) addAndMakeVisible (k);            // a click beside a text field ends the typing
        const auto button = [this] (Button& b, const char* name, const char* tip, std::function<void()> fn) { b.setButtonText (name); b.setTooltip (tip); b.onClick = std::move (fn); b.setMouseClickGrabsKeyboardFocus (false); addAndMakeVisible (b); };
        button (choose_, "Choose file", "Choose an audio file to play along to", [this] { choose(); });
        button (restart_, "Restart", "Go back to the beginning of the file", [this] { o_.rig.recorder.seek (0.0); });
        button (loop_, "Loop", "Repeat the file until you stop it", [this] { auto& r = o_.rig.recorder; r.setLooping (! r.looping()); showKeys(); });
        button (through_, "Send through the rig", "Hear the rig on this file instead of your instrument", [this] { auto& r = o_.rig.recorder; r.setThroughRig (! r.throughRig()); showKeys(); repaint (hint_.toNearestInt()); });
        ui::slider (level_, -24.0, 12.0, 0.1, 0.0); level_.setTextValueSuffix (" dB"); level_.setTextBoxStyle (Slider::TextBoxRight, false, 56, 24); level_.setTitle ("File level"); level_.setTooltip ("Match the file to your instrument. Double-click for 0 dB"); addAndMakeVisible (level_);
        level_.onValueChange = [this] { o_.rig.recorder.setGain ((float) level_.getValue()); };
        record_.onClick = [this] { toggleRecording(); };
        button (plain_, "Also keep the plain input", "Writes the instrument and the microphone as they came in, in files of their own that begin at the same moment. They can go through another rig later", [] {}); plain_.setClickingTogglesState (true);
        play_.onClick = [this] { auto& r = o_.rig.recorder; if (r.length() <= 0.0 && loader_ != nullptr) return; note_ = {}; if (r.length() <= 0.0) choose(); else r.setPlaying (! r.playing()); showKeys(); };   // a file on its way plays by itself
        view_.setViewedComponent (&takes_, false); view_.setScrollBarsShown (true, false); view_.setScrollBarThickness (8); view_.setWantsKeyboardFocus (false); addAndMakeVisible (view_);
        older_.setMouseClickGrabsKeyboardFocus (false); older_.onClick = [this] { most_ += kBatch; scan(); }; takes_.addChildComponent (older_); addChildComponent (drop_);
        startTimer (200);
    }
    ~RecorderPanel() override { stopTimer(); loader_.reset(); cancelPendingUpdate(); }

    std::function<void (const File&)> toTrack;             // set where there is a studio beside this page
    void stopTake() override { if (o_.rig.recorder.recording()) finish(); }
    void work (Band what, int = 0) override { if (what == Band::record) toggleRecording(); }
    String calls (Band) override { const auto f = o_.rig.recorder.fileName(); return started (f) == Time() ? f.upToLastOccurrenceOf (".", false, false) : titleOf (f); }

    void sync() override { level_.setValue (o_.rig.recorder.gain(), dontSendNotification); wave_.clear(); note_ = {}; scan(); showKeys(); }

    void tick() override
    {
        follow(); auto& r = o_.rig.recorder; const bool rec = r.recording();
        if (note_.isNotEmpty() && r.playing() && Time::getMillisecondCounter() - noted_ > 6000) note_ = {};         // long enough to read it
        if (std::exchange (rescan_, false)) scan();
        for (auto& row : rows_) if (row->read()) break;
        for (auto* k : { &record_, &play_ }) k->step(); for (auto& row : rows_) row->step();
        showKeys();

        const auto& m = o_.rig.meters(); const float was = peak_; peak_ = jmax (jmin (1.0f, jmax (m.output[0].load(), m.output[1].load())), peak_ * 0.86f); if (peak_ < 0.0005f) peak_ = 0.0f;
        if (rec) repaint (clock_.toNearestInt()); if (peak_ != was) repaint (meter_.expanded (2.0f).toNearestInt());

        if (const auto name = r.fileName(); name != name_) { name_ = name; wave_.clear(); arrange(); }
        if (wave_.empty() && name_.isNotEmpty() && wide_.getWidth() > 10.0f) { wave_ = r.overview (jmax (8, (int) (wide_.getWidth() / 5.0f))); repaint (right_.toNearestInt()); }
        if (const double at = r.position(); at != at_) { at_ = at; repaint (head_.toNearestInt()); repaint (wide_.expanded (2.0f).toNearestInt()); }
    }

    void resized() override { wave_.clear(); arrange(); }

    void paint (Graphics& g) override
    {
        write (g, "Record", left_.withHeight (32.0f), theme::title(), theme::ink); write (g, "Play along", right_.withHeight (32.0f), theme::title(), theme::ink);
        const bool rec = o_.rig.recorder.recording(); light::dots (g, clock (seconds()), clock_.withSizeKeepingCentre (clock_.getWidth(), 44.0f), theme::ink);
        write (g, rec ? String ("Recording. Press again to save") : last_.early.isNotEmpty() ? "Stopped early. " + last_.early : String (last_.seconds > 0.0 ? "Saved. Press again for another one" : "Records what you hear"), status_, theme::body(), last_.early.isNotEmpty() && ! rec ? bad() : theme::dim);
        theme::meter (g, meter_, (Decibels::gainToDecibels (peak_, -60.0f) + 60.0f) / 60.0f);
        write (g, "Recordings", list_.withHeight (24.0f), theme::heading(), theme::ink);
        if (rows_.empty()) write (g, "Press the round button and play. Your recordings are listed here.", list_.withTrimmedTop (32.0f).withHeight (24.0f), theme::body(), theme::dim);
        if (name_.isEmpty()) paintEmpty (g); else paintFile (g);
    }

    void mouseMove (const MouseEvent& e) override { setMouseCursor (opens (e.position) || seeks (e.position) ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); point (seeks (e.position) ? e.position.x : -1.0f); }
    void mouseExit (const MouseEvent&) override   { point (-1.0f); }
    void mouseDown (const MouseEvent& e) override { chosen_ = File(); for (auto& row : rows_) row->choose (false); opening_ = opens (e.position); if ((seeking_ = seeks (e.position))) place (e.position.x); }
    void mouseDrag (const MouseEvent& e) override { if (seeking_) { place (e.position.x); point (jlimit (wide_.getX(), wide_.getRight(), e.position.x)); } }
    void mouseUp (const MouseEvent& e) override   { if (std::exchange (opening_, false) && opens (e.position)) choose(); seeking_ = false; }

    // Dropped files that cannot be read are taken as well: the page then says what can.
    static bool readable (const String& f) { return File (f).hasFileExtension (kReadable); }
    static String pick (const StringArray& f) { for (const auto& x : f) if (readable (x)) return x; return f.isEmpty() ? String() : f[0]; }
    bool isInterestedInFileDrag (const StringArray& f) override { return File (pick (f)).hasFileExtension (String (kReadable) + ";opus;wma;m4a;aac;mp4"); }
    void fileDragEnter (const StringArray&, int, int) override  { drop_.setVisible (true); drop_.toFront (false); }
    void fileDragExit (const StringArray&) override             { drop_.setVisible (false); }
    void filesDropped (const StringArray& f, int, int) override { fileDragExit (f); load (File (pick (f))); }

private:
    // Lies over the right side while a file is held over the page.
    struct Drop : Component
    {
        Drop() { setInterceptsMouseClicks (false, false); }
        void paint (Graphics& g) override
        {
            const auto a = getLocalBounds().toFloat(); theme::fill (g, a, theme::cardRadius, theme::panel); theme::fill (g, a, theme::cardRadius, theme::onFill()); theme::ring (g, a.reduced (1.0f), theme::cardRadius - 1.0f, theme::accent, 2.0f);
            write (g, "Let go to play this file", a, theme::title(), theme::ink, Justification::centred);
        }
    };
    static Colour bad() { return theme::alarm.brighter (0.2f); }

    // For tests: the property "recordings" of this component names another folder for the takes.
    // Nothing is then opened outside this page either; "asked" holds what would have been.
    // The property may be that of the page around it.
    Component* named() const { for (auto* c = const_cast<RecorderPanel*> (this)->getParentComponent(); c != nullptr; c = c->getParentComponent()) if (c->getProperties().contains ("recordings")) return c; return getProperties().contains ("recordings") ? const_cast<RecorderPanel*> (this) : nullptr; }
    File folder() const { const auto* c = named(); const auto own = c != nullptr ? c->getProperties()["recordings"].toString() : String(); return own.isNotEmpty() ? File (own) : brand::documents().getChildFile ("Recordings"); }
    bool testing (const String& what) { auto* c = named(); if (c == nullptr) return false; c->getProperties().set ("asked", what); return true; }

    void timerCallback() override { follow(); }     // tick() comes only while this page is shown

    // A recording can end by itself at any time, also while no window is open: a file has one sample
    // rate, and the disk may be full.
    void follow()
    {
        const bool rec = o_.rig.recorder.recording(); if (rec && ! last_.runs) last_ = { {}, o_.rig.getSampleRate(), 0.0, {}, true };
        if (last_.runs && ! rec) finish (true);
        if (std::exchange (wasRecording_, rec) != rec) { rescan_ = true; showKeys(); repaint (left_.toNearestInt()); }
    }
    // The recorder counts at the sample rate of now, the recording has that of its start.
    double seconds() const { return ! last_.runs ? last_.seconds : last_.rate > 0.0 ? o_.rig.recorder.recordedSeconds() * o_.rig.getSampleRate() / last_.rate : 0.0; }
    void finish (bool early = false)
    {
        auto& r = o_.rig.recorder; r.stopRecording(); last_.seconds = seconds(); last_.runs = false; rescan_ = true;
        if (last_.seconds <= 0.0) { if (last_.file != File() && last_.file.getSize() < 1024) { last_.file.deleteFile(); for (const auto* w : { kPlain, kPlainVoice }) last_.file.getSiblingFile (last_.file.getFileNameWithoutExtension() + w + ".wav").deleteFile(); } o_.message ("Nothing was recorded. Check the audio device in Settings"); }     // no sound arrived: an empty file is of no use
        else if (early)
        {
            // The size of the file tells why: 24 bit, two sides. When the sample rate changes, all that was counted
            // is in it, and the rate may be the old one again by now. A full disk leaves the recorder counting on.
            const bool there = last_.file.existsAsFile(); const double held = (double) last_.file.getSize() / (6.0 * last_.rate); const bool whole = there ? held >= last_.seconds : o_.rig.getSampleRate() != last_.rate; if (there) last_.seconds = jmin (last_.seconds, held);
            last_.early = whole ? "Saved. The sample rate changed" : "The disk may be full"; o_.message (whole ? "Recording stopped and saved: the sample rate changed" : "Recording stopped early: the disk is full or was removed");
        }
        else o_.message ("Recording saved, " + clock (last_.seconds));
        showKeys(); repaint (left_.toNearestInt());
    }
    void toggleRecording()
    {
        auto& r = o_.rig.recorder; if (r.recording()) { finish(); return; }
        String error; const auto f = folder().getChildFile (kTakeName + Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".wav").getNonexistentSibling(); const auto in = o_.rig.inputs(); const auto beside = [&] (const char* what, bool there) { return plain_.getToggleState() && there ? f.getSiblingFile (f.getFileNameWithoutExtension() + what + ".wav") : File(); };
        if (r.startRecording (f, error, beside (kPlain, in.instrument >= 0), beside (kPlainVoice, in.mic >= 0), o_.rig.rigLatency())) { last_ = { f, o_.rig.getSampleRate(), 0.0, {}, true }; o_.message ("Recording. You can use the other pages while it runs"); } else o_.message (error);
        showKeys(); repaint (left_.toNearestInt());
    }

    // The last file asked for wins: the one before it is given up.
    void load (const File& f)
    {
        note_ = {}; loader_.reset(); cancelPendingUpdate(); const double rate = o_.rig.getSampleRate();
        loader_ = std::make_unique<Loader> (f, rate > 0.0 ? rate : 48000.0, [this] { triggerAsyncUpdate(); }); showKeys(); repaint (right_.toNearestInt());
    }
    void handleAsyncUpdate() override
    {
        if (loader_ == nullptr) return;
        loader_->stopThread (-1); const auto l = std::move (loader_); const double rate = o_.rig.getSampleRate();
        if (l->sound != nullptr && rate > 0.0 && rate != l->rate) { load (l->file); return; }      // it was read for another sample rate
        auto& r = o_.rig.recorder; String error = l->error;
        if (l->sound != nullptr && r.take (l->sound)) { r.setPlaying (true); wave_.clear(); o_.message ((r.throughRig() ? "Playing through the rig: " : "Playing: ") + titleOf (l->file.getFileName())); }
        else { note_ = error; noted_ = Time::getMillisecondCounter(); if (! l->file.existsAsFile()) rescan_ = true; }
        showKeys(); repaint (right_.toNearestInt());
    }
    void choose()
    {
        if (testing ("choose")) return;
        chooser_ = std::make_unique<FileChooser> ("Choose a file to play along to", folder().isDirectory() ? folder() : File::getSpecialLocation (File::userMusicDirectory), "*." + String (kReadable).replace (";", ";*."));
        chooser_->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<RecorderPanel> (this)] (const FileChooser& c) { if (safe != nullptr && c.getResult() != File()) safe->load (c.getResult()); });
    }
    void outside (const File& f, bool play)     // a take that was moved or deleted meanwhile leaves the list
    {
        if (! f.existsAsFile()) { rescan_ = true; o_.message ("This recording is no longer in the folder"); }
        else if (! testing ((play ? "listen " : "reveal ") + f.getFileName())) { if (play) f.startAsProcess(); else f.revealToUser(); }
    }
    // A new name stands behind the date, so that the list keeps its order. Without one the date is the name again.
    void rename (const File& f, const String& name)
    {
        auto stem = File::createLegalFileName (name).trim(); if (started (f.getFileName()) != Time()) stem = (f.getFileName().substring (0, nameLength (f.getFileName()) + kStamp) + " " + stem).trim(); if (stem.isEmpty()) return;
        const auto to = f.getSiblingFile (stem + f.getFileExtension()); if (to.getFileName() == f.getFileName()) return;
        auto from = f; bool done = true; if (to == f) { from = f.getNonexistentSibling(); done = f.moveFileTo (from); }   // only capitals changed: to Windows that is the same file
        if (const auto free = to.getNonexistentSibling(); done && from.moveFileTo (free)) chosen_ = free; else o_.message ("Could not rename the recording. Another program may be using it");
        rescan_ = true;
    }
    void remove (const File& f)
    {
        const bool gone = ! f.existsAsFile() || (testing ("remove " + f.getFileName()) ? f.deleteFile() : f.moveToTrash());
        o_.message (gone ? "Moved to the recycle bin: " + titleOf (f.getFileName()) : String ("Could not delete the recording. Another program may be using it")); rescan_ = true;
    }
    void chooseRow (const File& f) { chosen_ = f; for (auto& row : rows_) row->choose (row->file == f); }

    bool opens (Point<float> p) const { return name_.isEmpty() && loader_ == nullptr && zone_.contains (p); }
    bool seeks (Point<float> p) const { return name_.isNotEmpty() && wide_.contains (p); }
    void point (float x) { if (x != over_) { over_ = x; repaint (wide_.toNearestInt()); } }
    void place (float x) { auto& r = o_.rig.recorder; r.seek ((double) jlimit (0.0f, 1.0f, (x - wide_.getX()) / wide_.getWidth()) * r.length()); }

    // What the keys and the line of text say follows the recorder, whoever changed it.
    void showKeys()
    {
        auto& r = o_.rig.recorder; record_.set (r.recording()); play_.set (r.playing()); loop_.setToggleState (r.looping(), dontSendNotification); through_.setToggleState (r.throughRig(), dontSendNotification); restart_.setEnabled (r.length() > 0.0);
        const auto now = loader_ != nullptr ? "Loading " + titleOf (loader_->file.getFileName()) : note_.isNotEmpty() ? note_ : r.playing() ? String (r.throughRig() ? "Playing. Your live input is muted" : "Playing beside your live input") : name_.isNotEmpty() ? String ("Live input is on. Press Play to hear the file") : String ("Live input is on");
        if (now != said_) { said_ = now; setDescription (now); choose_.setVisible (loader_ == nullptr || name_.isNotEmpty()); repaint (right_.toNearestInt()); }
    }

    // What a recording is called: by the name that the player gave it, else by its start, with the
    // seconds where the minute alone would mean two of them. A number is not a name: two began in one second.
    struct Called { String name, under; };
    Called called (const String& file, Time changed = {}) const
    {
        const auto t = started (file); const auto stem = file.upToLastOccurrenceOf (".", false, false); if (t == Time()) return { stem, changed == Time() ? String() : when (changed, false) };
        const auto n = minutes_.find (minuteOf (t)); const auto rest = stem.substring (nameLength (stem) + kStamp).trim(), start = when (t, n != minutes_.end() && n->second > 1);
        if (rest.isEmpty() || rest.containsOnly ("()0123456789")) return { start + (rest.isEmpty() ? String() : " " + rest), {} }; return { rest, start };
    }
    String titleOf (const String& file) const { const auto c = called (file); return started (file) == Time() || c.under.isNotEmpty() ? c.name : "Recorded " + (c.name.startsWith ("Today") ? "t" + c.name.substring (1) : c.name); }

    void scan()
    {
        auto files = folder().findChildFiles (File::findFiles, false, "*.wav"); const bool rec = o_.rig.recorder.recording(); std::vector<std::pair<Time, File>> takes; minutes_.clear();
        for (const auto& f : files) { const auto t = started (f.getFileName()); takes.emplace_back (t == Time() ? f.getLastModificationTime() : t, f); }
        const auto beside = [] (const File& f) { return f.getFileName().contains (kPlain) || f.getFileName().contains (kPlainVoice); };      // below the one they belong to
        std::sort (takes.begin(), takes.end(), [&beside] (const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : beside (a.second) != beside (b.second) ? beside (b.second) : a.second.getFileNameWithoutExtension().compareNatural (b.second.getFileNameWithoutExtension()) > 0; });
        if (rec && last_.file == File() && ! takes.empty()) last_.file = takes.front().second;       // not started on this page
        if (rec) std::erase_if (takes, [this] (const auto& t) { return t.second == last_.file; });
        for (const auto& [t, f] : takes) if (started (f.getFileName()) != Time()) ++minutes_[minuteOf (t)];
        auto old = std::move (rows_); rows_.clear();
        for (const auto& [t, f] : takes)
        {
            if ((int) rows_.size() == most_) break;
            const auto same = std::find_if (old.begin(), old.end(), [&f = f] (const auto& r) { return r != nullptr && r->file == f; });
            if (same != old.end()) rows_.push_back (std::move (*same));
            else
            {
                auto& row = rows_.emplace_back (std::make_unique<Row> (f)); takes_.addAndMakeVisible (*row);
                row->listen.onClick = [this, f = f] { outside (f, true); }; row->load.onClick = [this, f = f] { load (f); }; if (toTrack) row->track.onClick = [this, f = f] { toTrack (f); }; row->onChoose = [this, f = f] { chooseRow (f); }; row->onRename = [this, f = f] (const String& s) { rename (f, s); }; row->onRemove = [this, f = f] { remove (f); }; row->reveal.onClick = [this, f = f] { outside (f, false); };
            }
            const auto c = called (f.getFileName(), t); rows_.back()->call (c.name, c.under); rows_.back()->choose (f == chosen_);
        }
        const int more = (int) (takes.size() - rows_.size()); older_.setVisible (more > 0); older_.setButtonText ("Show older recordings (" + String (more) + ")");
        layRows(); repaint();
    }
    void layRows()
    {
        constexpr int h = 48, gap = theme::space::xs, foot = theme::control + theme::space::s; const int n = (int) rows_.size(), all = jmax (0, n * (h + gap) + (older_.isVisible() ? foot : -gap)); const bool bar = all > view_.getHeight();
        takes_.setSize (jmax (1, view_.getWidth() - (bar ? 16 : 0)), jmax (1, all)); for (int i = 0; i < n; ++i) rows_[(size_t) i]->setBounds (0, i * (h + gap), takes_.getWidth(), h);
        older_.setBounds (Rectangle<int> (0, all - theme::control, takes_.getWidth(), theme::control));
    }

    // Two columns of one width. A large window gives them more air, not longer lines.
    void arrange()
    {
        using namespace theme; if (getWidth() < 100) return; const auto whole = getLocalBounds().toFloat(); const auto a = whole.withSizeKeepingCentre (jmin (1400.0f, whole.getWidth()), jmin (900.0f, whole.getHeight()));
        const float gap = jlimit (48.0f, 88.0f, a.getWidth() * 0.06f), w = std::floor ((a.getWidth() - gap) * 0.5f); left_ = a.withWidth (w); right_ = a.withLeft (a.getRight() - w); constexpr float title = 32.0f + space::xl, large = 104.0f;

        auto l = left_.withTrimmedTop (title); auto top = l.removeFromTop (large); l.removeFromTop ((float) space::xxl); list_ = l;
        record_.setBounds (top.removeFromLeft (large).toNearestInt()); top.removeFromLeft ((float) space::xl); clock_ = top.removeFromTop (64.0f); top.removeFromTop ((float) space::xs); meter_ = top.removeFromTop (6.0f); top.removeFromTop ((float) space::s); status_ = top.removeFromTop (20.0f); plain_.setBounds (list_.withHeight (24.0f).removeFromRight (230.0f).toNearestInt());
        view_.setBounds (l.withTrimmedTop (32.0f).toNearestInt()); layRows();

        auto r = right_.withTrimmedTop (title); const bool has = name_.isNotEmpty(); for (auto* c : std::initializer_list<Component*> { &play_, &restart_, &loop_, &level_ }) c->setVisible (has);
        const float under = (float) (space::xl + controlLarge + space::xl + control + space::m), foot = (float) control + 20.0f; zone_ = r.withHeight (jlimit (120.0f, 260.0f, r.getHeight() - foot - space::xl - (has ? under - space::xl : 0.0f)));
        if (has)
        {
            choose_.setBounds (right_.withHeight (32.0f).removeFromRight (108.0f).toNearestInt());      // as high as the title: more would be cut off at the top of a small window
            wide_ = zone_; head_ = wide_.removeFromTop (24.0f); wide_.removeFromTop ((float) space::m); r.setTop (zone_.getBottom() + space::xl);
            auto keys = r.removeFromTop ((float) controlLarge); play_.setBounds (keys.withSizeKeepingCentre ((float) controlLarge, (float) controlLarge).toNearestInt());
            const float side = keys.getCentreX(), key = 84.0f, off = controlLarge * 0.5f + space::l; restart_.setBounds (Rectangle<float> (side - off - key, keys.getCentreY() - control * 0.5f, key, (float) control).toNearestInt()); loop_.setBounds (Rectangle<float> (side + off, keys.getCentreY() - control * 0.5f, key, (float) control).toNearestInt());
            r.removeFromTop ((float) space::xl); auto level = r.removeFromTop ((float) control); levelText_ = level.removeFromLeft (52.0f); level_.setBounds (level.toNearestInt()); r.removeFromTop ((float) space::m);
        }
        else { wide_ = head_ = {}; choose_.setBounds (zone_.withSizeKeepingCentre (132.0f, (float) control).translated (0.0f, 24.0f).toNearestInt()); r.setTop (zone_.getBottom() + space::xl); }
        through_.setBounds (r.removeFromTop ((float) control).withWidth (220.0f).toNearestInt()); hint_ = r.removeFromTop (20.0f).withTrimmedLeft (50.0f); drop_.setBounds (right_.toNearestInt()); repaint();
    }

    // What the switch below does, or why a file did not play.
    void paintHint (Graphics& g, bool error)
    {
        write (g, error ? note_ : String (o_.rig.recorder.throughRig() ? "The file takes the place of your instrument while it plays" : "You hear the file as it is, together with your instrument"), hint_, theme::caption(), error ? bad() : theme::dim);
    }
    void paintEmpty (Graphics& g)
    {
        theme::fill (g, zone_, theme::cardRadius, theme::card); const bool error = note_.isNotEmpty() && loader_ == nullptr, busy = loader_ != nullptr;
        write (g, busy ? said_ : error ? note_ : String ("Drop an audio file here"), zone_.withSizeKeepingCentre (zone_.getWidth() - 32.0f, 28.0f).translated (0.0f, busy ? 0.0f : -20.0f), theme::heading(), error ? bad() : theme::ink, Justification::centred); paintHint (g, false);
    }
    void paintFile (Graphics& g)
    {
        auto& r = o_.rig.recorder; auto head = head_; write (g, clock (r.position()) + " / " + clock (r.length()), head.removeFromRight (110.0f), theme::body(), theme::dim, Justification::centredRight);
        write (g, loader_ != nullptr ? said_ : titleOf (name_), head, theme::heading(), theme::ink); write (g, "Level", levelText_, theme::body(), theme::ink); paintHint (g, note_.isNotEmpty() && loader_ == nullptr);
        const auto w = wide_; const float x = w.getX() + w.getWidth() * (r.length() > 0.0 ? jlimit (0.0f, 1.0f, (float) (r.position() / r.length())) : 0.0f), step = w.getWidth() / (float) jmax ((size_t) 1, wave_.size());
        for (int pass = 0; pass < 2; ++pass)
        {
            Path bars; for (size_t i = 0; i < wave_.size(); ++i) { const float bx = w.getX() + step * (float) i; if ((bx < x) != (pass == 1)) continue; const float h = jlimit (3.0f, w.getHeight(), std::sqrt (wave_[i]) * w.getHeight() * 0.96f); bars.addRoundedRectangle (bx + 1.0f, w.getCentreY() - h * 0.5f, step - 2.0f, h, (step - 2.0f) * 0.5f); }
            g.setColour (pass == 1 ? theme::accent : Colours::white.withAlpha (0.26f)); g.fillPath (bars);
        }
        if (over_ >= 0.0f) { g.setColour (Colours::white.withAlpha (0.35f)); g.fillRect (over_ - 0.5f, w.getY(), 1.0f, w.getHeight()); }
        g.setColour (theme::ink); g.fillRoundedRectangle (jlimit (w.getX(), w.getRight() - 2.0f, x - 1.0f), w.getY(), 2.0f, w.getHeight(), 1.0f);
    }

    RigEditor& o_;
    Key record_ { Key::Sign::record, "Record. Press again to save" }, play_ { Key::Sign::play, "Play or pause the file" };
    TextButton choose_, restart_, loop_, older_; ToggleButton through_; ToggleButton plain_; Slider level_; Component takes_; Viewport view_; Drop drop_; std::vector<std::unique_ptr<Row>> rows_; std::unique_ptr<FileChooser> chooser_;
    std::unique_ptr<Loader> loader_; Last& last_; String note_, said_; uint32 noted_ = 0;     // the last error, the line of text, when the error came
    std::map<int64, int> minutes_; int most_ = kBatch; File chosen_;                          // recordings begun in each minute, how many are listed at most, the one with its keys shown
    Rectangle<float> left_, right_, clock_, meter_, status_, list_, zone_, head_, wide_, levelText_, hint_;
    float peak_ = 0.0f, over_ = -1.0f; double at_ = -1.0; std::vector<float> wave_; String name_; bool wasRecording_ = false, rescan_ = false, opening_ = false, seeking_ = false;
};
} // namespace

// The page Record has two halves: one take of everything that is heard, and the small studio. A plug-in has only the first.
class RecordPage : public Panel
{
public:
    explicit RecordPage (RigEditor& o) : o_ (o)
    {
        auto quick = std::make_unique<RecorderPanel> (o); if (RigProcessor::standalone()) quick->toTrack = [this] (const File& f) { send (f); }; first_ = quick.get(); quick_ = std::move (quick);
        addAndMakeVisible (*quick_); which_.setItems ({ "Quick", "Tracks", "Find a tone" }); which_.setTooltip ("Quick records all that is heard. Tracks is a small studio with eight of them. Find a tone builds a rig after a recording"); which_.choose (0); which_.onPick = [this] (int i) { show (i); }; if (RigProcessor::standalone()) addAndMakeVisible (which_);
    }
    void show (int i) { which_.choose (i); if (which_.isVisible()) o_.rig.recordHalf = i; if (i == 1 && tracks_ == nullptr) { tracks_ = makeTracksPanel (o_); addChildComponent (*tracks_); which_.toFront (false); resized(); } if (i == 2 && match_ == nullptr) { match_ = makeMatchPanel (o_); addChildComponent (*match_); which_.toFront (false); resized(); } quick_->setVisible (i == 0); if (tracks_ != nullptr) tracks_->setVisible (i == 1); if (match_ != nullptr) match_->setVisible (i == 2); here().sync(); if (i == 1 && isShowing()) tracks_->grabKeyboardFocus(); }
    // It opens where it was left. What runs is shown first. "songs": the folder a test names.
    void sync() override
    {
        if (o_.getProperties().contains ("songs") && ! which_.isVisible()) { first_->toTrack = [this] (const File& f) { send (f); }; addAndMakeVisible (which_); resized(); show (1); shown_ = true; } if (! shown_ && which_.isVisible()) { shown_ = true; if (const int last = o_.rig.recorder.recording() ? 0 : o_.rig.recordHalf.load(); last != which_.chosen()) { show (last); return; } } here().sync();
    }
    // A quick recording goes on a track, and is only copied: the file itself stays where it is.
    void send (const File& f) { show (1); tracks_->bring (f); }
    void stopTake() override { if (o_.rig.recorder.recording()) quick_->stopTake(); else if (tracks_ != nullptr) tracks_->stopTake(); else o_.rig.along.play (false); }
    // The line at the foot. Each half shows its own: Quick the file and the take of all that is heard, Tracks the song and the take of a track.
    bool shows (Band what) override
    {
        const auto* s = o_.rig.studioIfAny(); const auto& r = o_.rig.recorder; const int half = which_.chosen(); if (what == Band::record) return r.recording() ? half == 0 : s != nullptr && s->recording() ? half == 1 : true;
        return what == Band::backing && (! r.playing() || half == 0) && (s == nullptr || ! s->playing() || half == 1);
    }
    void reveal (Band what, int which) override
    {
        const auto* s = o_.rig.studioIfAny(); const int to = what == Band::backing ? which : o_.rig.recorder.recording() ? 0 : s != nullptr && s->recording() ? 1 : which_.chosen(); if (to != which_.chosen() && (to == 0 || which_.isVisible())) show (to);
    }
    void work (Band what, int which) override
    {
        const auto* s = o_.rig.studioIfAny(); if (what == Band::record) { if (o_.rig.recorder.recording() || (s != nullptr && s->recording())) stopTake(); else quick_->work (what); return; }
        if (what != Band::backing) return; if (which == 0) o_.rig.recorder.setPlaying (! o_.rig.recorder.playing()); else if (tracks_ != nullptr) tracks_->work (what); else if (s != nullptr) o_.rig.along.play (! s->playing());
    }
    String calls (Band what) override { return quick_->calls (what); }
    void tick() override { here().tick(); }
    Rectangle<int> spare() override { return here().spare(); }
    void resized() override { auto a = getLocalBounds(); if (tracks_ != nullptr) tracks_->setBounds (a); if (match_ != nullptr) match_->setBounds (a.withTrimmedTop (44)); which_.setBounds (a.removeFromTop (44).withSizeKeepingCentre (a.getWidth(), theme::control).withWidth (300)); if (which_.isVisible()) a.removeFromTop (theme::space::m); quick_->setBounds (a); }
private:
    Panel& here() const { return which_.chosen() == 2 && match_ != nullptr ? *match_ : which_.chosen() == 1 && tracks_ != nullptr ? *tracks_ : *quick_; }
    RigEditor& o_; RecorderPanel* first_ = nullptr; bool shown_ = false; std::unique_ptr<Panel> quick_, tracks_, match_; theme::Segments which_;
};
std::unique_ptr<Panel> makeRecorderPanel (RigEditor& o) { return std::make_unique<RecordPage> (o); }
