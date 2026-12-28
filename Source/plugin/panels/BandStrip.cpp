#include "BandStrip.h"
#include "../PluginEditor.h"
#include "../Light.h"

using namespace juce;
using D = mr::DrumMachine;
using L = mr::Looper;
using P = Panel::Band;

namespace
{
String clock (double s) { const int t = jmax (0, (int) s); return String (t / 60) + ":" + String (t % 60).paddedLeft ('0', 2); }
float widthOf (const Font& f, const String& s) { return GlyphArrangement::getStringWidth (f, s); }
bool runs (const L::TrackStatus& s) { return s.state != L::State::empty && s.state != L::State::stopped; }
const char* const kNoLoop = "There is no loop yet. Press a number and start to play";
constexpr float kSoft = 0.45f;                                     // how bright the sign of a key is that has nothing to play yet
}

// ==== the parts =======================================================================
// Everything that can be pressed is a button: the mouse, the Tab key and a screen reader find it. A click leaves the keys
// with the page, so that Space and the letters go on doing what they did.
class BandStrip::Key : public Button
{
public:
    enum class Sign { play, stop, pause, record };
    explicit Key (const String& name) : Button (name) { setTitle (name); setMouseClickGrabsKeyboardFocus (false); setMouseCursor (MouseCursor::PointingHandCursor); }
    void set (Sign s, bool on, bool ready, const String& tip) { if (getTooltip() != tip) setTooltip (tip); if (s == sign_ && on == on_ && ready == ready_) return; sign_ = s; on_ = on; ready_ = ready; repaint(); }
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto a = getLocalBounds().toFloat().withSizeKeepingCentre (32.0f, 32.0f); const auto c = a.getCentre(); const bool red = sign_ == Sign::record;
        g.setColour (red && on_ ? theme::record.darker (down ? 0.15f : 0.0f) : theme::field (over, down)); g.fillEllipse (a); if (theme::contrast) { g.setColour (Colours::white.withAlpha (0.70f)); g.drawEllipse (a.reduced (0.75f), 1.5f); } if (hasKeyboardFocus (false)) { g.setColour (theme::ink); g.drawEllipse (a.reduced (0.75f), 1.5f); }
        g.setColour (red ? (on_ ? Colours::white : theme::record) : theme::ink.withMultipliedAlpha (ready_ ? 1.0f : kSoft)); Path p;
        if (red && ! on_) g.fillEllipse (Rectangle<float> (13.0f, 13.0f).withCentre (c)); else if (red || sign_ == Sign::stop) g.fillRoundedRectangle (Rectangle<float> (11.0f, 11.0f).withCentre (c), 2.0f);
        else if (sign_ == Sign::pause) for (const float x : { -3.4f, 3.4f }) g.fillRoundedRectangle (Rectangle<float> (3.6f, 12.0f).withCentre ({ c.x + x, c.y }), 1.0f);
        else { p.addTriangle (c.x - 4.2f, c.y - 6.6f, c.x - 4.2f, c.y + 6.6f, c.x + 7.2f, c.y); g.fillPath (p.createPathWithRoundedCorners (1.6f)); }
    }
private:
    Sign sign_ = Sign::play; bool on_ = false, ready_ = true;
};

// The words of a part. A press on them opens its page.
class BandStrip::Words : public Button
{
public:
    explicit Words (const String& name) : Button (name) { setTitle (name); setMouseClickGrabsKeyboardFocus (false); setMouseCursor (MouseCursor::PointingHandCursor); }
    std::function<void (Graphics&, Rectangle<float>)> draw;
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto a = getLocalBounds().toFloat(); if (over || down) theme::fill (g, a.reduced (0.0f, 2.0f), theme::fieldRadius, theme::field (false, down)); if (hasKeyboardFocus (false)) theme::keysHere (g, a.reduced (0.0f, 2.0f), theme::fieldRadius); draw (g, a.reduced (8.0f, 0.0f));
    }
};

// A click without drums. White while it runs, as whatever is on.
class BandStrip::Click : public Button
{
public:
    Click() : Button ("Click") { setTitle ("Click"); setMouseClickGrabsKeyboardFocus (false); setMouseCursor (MouseCursor::PointingHandCursor); setTooltip ("A plain click at the tempo of the rig, instead of the drums. Press again to stop it"); }
    static int wide() { return roundToInt (widthOf (theme::bodyStrong(), "Click")) + 20; }
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto a = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth(), 28.0f); const bool on = getToggleState(); if (on || over || down) { g.setColour (on ? theme::accent.darker (over ? 0.08f : 0.0f) : theme::field (over, down)); g.fillRoundedRectangle (a, 14.0f); } else theme::edged (g, a, 14.0f);
        if (hasKeyboardFocus (false)) theme::keysHere (g, a, 14.0f, on); theme::write (g, "Click", a, on ? theme::bodyStrong() : theme::body(), on ? theme::night : theme::dim, Justification::centred);
    }
};

// One loop: its number in a small circle. An outline is empty, grey has something, white plays, red records; the arc is the way round.
class BandStrip::Ring : public Button
{
public:
    explicit Ring (int t) : Button ("Loop " + String (t + 1)), number_ (String (t + 1)) { setTitle (getName()); setMouseClickGrabsKeyboardFocus (false); setMouseCursor (MouseCursor::PointingHandCursor); setTriggeredOnMouseDown (true); }
    void set (const L::TrackStatus& s)
    {
        const int arc = runs (s) && s.length > 0 && s.state != L::State::recording ? roundToInt (48.0f * (float) (s.reverse ? s.length - s.playhead : s.playhead) / (float) s.length) : 0; if (s.state == state_ && arc == arc_ && getTooltip().isNotEmpty()) return; state_ = s.state; arc_ = arc; repaint();
        using S = L::State; setTooltip (getName() + ". " + (state_ == S::empty ? "Press and start to play" : state_ == S::armed ? "Press to cancel" : state_ == S::recording ? "Press again and it goes round" : state_ == S::overdubbing ? "Press to go on without recording" : state_ == S::playing ? "Press to play over it" : "Press to play it"));
    }
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto c = getLocalBounds().toFloat().getCentre(); const auto disc = [&] (float r) { return Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c); }; using S = L::State; const bool red = state_ == S::recording || state_ == S::overdubbing, white = state_ == S::playing;
        if (red || white) { g.setColour ((red ? theme::record : theme::ink).darker (down ? 0.2f : 0.0f)); g.fillEllipse (disc (9.5f)); } else { if (over || state_ == S::stopped) { g.setColour (Colours::white.withAlpha (state_ == S::stopped ? (over ? 0.36f : 0.28f) : 0.12f)); g.fillEllipse (disc (10.5f)); } if (state_ != S::stopped) { g.setColour (state_ == S::armed ? theme::record : over || theme::contrast ? theme::ink : theme::faint); g.drawEllipse (disc (10.25f), 1.5f); } }
        if (arc_ > 0) { Path p; p.addCentredArc (c.x, c.y, 12.5f, 12.5f, 0.0f, 0.0f, MathConstants<float>::twoPi * (float) arc_ / 48.0f, true); g.setColour (red ? theme::record : theme::ink); g.strokePath (p, PathStrokeType (1.6f)); } if (hasKeyboardFocus (false)) { g.setColour (theme::ink); g.drawEllipse (disc (14.2f), 1.5f); }
        theme::write (g, number_, disc (12.0f), theme::strong (12.0f), white ? theme::night : red || state_ == S::stopped || over ? theme::ink : theme::dim, Justification::centred);
    }
private:
    const String number_; L::State state_ = L::State::empty; int arc_ = 0;
};

// How far a file or a song has come. A press goes there; it is thin and can be hit well above and below.
class BandStrip::Line : public Component, public SettableTooltipClient
{
public:
    Line() { setName ("Position"); setTitle ("Position"); setTooltip ("How far it has come. Press to go there"); setMouseCursor (MouseCursor::PointingHandCursor); }
    std::function<void (double)> onGo;
    void set (float at) { if (const int now = roundToInt (at * (float) getWidth()); now != at_) { at_ = now; repaint(); } }
    void paint (Graphics& g) override { const auto a = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth(), isMouseOver() ? 5.0f : 3.0f); g.setColour (Colours::white.withAlpha (0.26f)); g.fillRoundedRectangle (a, 1.5f); if (at_ > 0) { g.setColour (theme::ink); g.fillRoundedRectangle (a.withWidth ((float) jmin (at_, getWidth())), 1.5f); } }
    void mouseEnter (const MouseEvent&) override { repaint(); }
    void mouseExit (const MouseEvent&) override  { repaint(); }
    void mouseDown (const MouseEvent& e) override { go (e); }
    void mouseDrag (const MouseEvent& e) override { go (e); }
private:
    void go (const MouseEvent& e) { if (onGo) onGo (jlimit (0.0, 1.0, (double) e.position.x / jmax (1, getWidth()))); }
    int at_ = -1;
};

// ==== what is heard now ===============================================================
struct BandStrip::Now
{
    bool drums = false, click = false, ending = false; int beat = -1, beats = 4; String pattern;          // drums: they run, or wait for the DAW
    std::array<L::TrackStatus, L::kTracks> loops {}; bool loop = false, loopsRun = false;
    bool song = false, there = false, plays = false; String title; double at = 0.0, length = 0.0;          // the file or the song
    bool takes = false; double taken = 0.0;
};

BandStrip::BandStrip (RigEditor& o) : o_ (o), now_ (std::make_unique<Now>()), shown_ (std::make_unique<Now>())
{
    setName ("Along"); setTitle ("What plays along"); setInterceptsMouseClicks (false, true); mode_ = (int) D::Mode::pattern;
    const auto key = [this] (std::unique_ptr<Key>& k, const char* name, std::function<void()> go) { k = std::make_unique<Key> (name); k->onClick = std::move (go); addAndMakeVisible (*k); };
    const auto text = [this] (int i, const char* name, const char* tip, std::function<void()> go, std::function<void (Graphics&, Rectangle<float>)> draw) { auto& w = words_[(size_t) i]; w = std::make_unique<Words> (name); w->setTooltip (tip); w->onClick = std::move (go); w->draw = std::move (draw); addAndMakeVisible (*w); };

    key (drums_, "Drums on or off", [this] { drums(); });
    text (0, "Open the drums", "Opens the page Drums", [this] { open (P::drums); }, [this] (Graphics& g, Rectangle<float> a)
    {
        theme::write (g, now_->pattern, a.withTrimmedTop (4.0f).withHeight (22.0f), theme::bodyStrong(), now_->click ? theme::dim : theme::ink); auto row = a.withTop (30.0f).withHeight (3.0f); const float each = jmin (18.0f, (row.getWidth() + 4.0f) / (float) now_->beats - 4.0f);
        for (int i = 0; i < now_->beats; ++i, row.removeFromLeft (4.0f)) { g.setColour (i == now_->beat ? theme::ink : Colours::white.withAlpha (0.26f)); g.fillRoundedRectangle (row.removeFromLeft (each), 1.5f); }
    });
    click_ = std::make_unique<Click>(); click_->onClick = [this] { click(); }; addAndMakeVisible (*click_);

    key (loops_, "All loops on or off", [this] { loops(); });
    text (1, "Open the loops", "Opens the page Loop", [this] { open (P::loops); }, [] (Graphics& g, Rectangle<float> a) { theme::write (g, "Loops", a, theme::bodyStrong(), theme::ink); });
    for (int t = 0; t < L::kTracks; ++t) { auto& r = rings_[(size_t) t]; r = std::make_unique<Ring> (t); r->onClick = [this, t] { loop (t); }; addAndMakeVisible (*r); }

    key (backing_, "Play along", [this] { backing(); });
    text (2, "Open the backing track", "Opens the page Record", [this] { open (P::backing, now_->song ? 1 : 0); }, [this] (Graphics& g, Rectangle<float> a)
    {
        if (! now_->there) { theme::write (g, "Play along", a, theme::bodyStrong(), theme::dim); return; } auto top = a.withTrimmedTop (4.0f).withHeight (22.0f); const auto at = clock (now_->at), both = at + " / " + clock (now_->length); const auto f = theme::caption();
        // Where the line is short the title needs the room more than the whole length does.
        const float room = top.getWidth() - widthOf (theme::bodyStrong(), now_->title) - 10.0f, whole = widthOf (f, both) + 2.0f; const bool all = whole <= jmax (room, a.getWidth() * 0.42f); theme::write (g, all ? both : at, top.removeFromRight (all ? whole : widthOf (f, at) + 2.0f), f, theme::dim, Justification::centredRight); top.removeFromRight (10.0f); theme::write (g, now_->title, top, theme::bodyStrong(), theme::ink);
    });
    line_ = std::make_unique<Line>(); line_->onGo = [this] (double t)
    {
        auto* s = o_.rig.studioIfAny(); if (now_->song && s != nullptr) { if (! s->recording()) o_.rig.studio().seek ((song::Frame) (t * (double) s->state().length())); } else o_.rig.recorder.seek (t * o_.rig.recorder.length());
    };
    addChildComponent (*line_);

    key (take_, "Record or stop", [this] { take(); });
    text (3, "Open the recordings", "Opens the page Record", [this] { open (P::record); }, [this] (Graphics& g, Rectangle<float> a)
    {
        const float w = widthOf (theme::bodyStrong(), "Record") + 14.0f; theme::write (g, "Record", a, theme::bodyStrong(), theme::ink); if (now_->takes) light::dots (g, clock (now_->taken), a.withTrimmedLeft (w).withSizeKeepingCentre (a.getWidth() - w, 18.0f), theme::ink);
    });
    look(); show();
}
BandStrip::~BandStrip() = default;

// ==== its place =======================================================================
bool BandStrip::needed() const
{
    const auto& n = *now_; const int place = o_.place(); auto* page = place == RigEditor::rigPlace ? nullptr : &o_.page (place); const auto hidden = [page] (bool is, P what) { return is && (page == nullptr || ! page->shows (what)); };
    return hidden (n.drums, P::drums) || hidden (n.click, P::click) || hidden (n.loopsRun, P::loops) || hidden (n.plays, P::backing) || hidden (n.takes, P::record);
}
bool BandStrip::wanted() const
{
    const int place = o_.place(), room = o_.getHeight() - o_.dock(); const bool rig = place == RigEditor::rigPlace, settings = place == RigEditor::settingsPlace;
    if (room < (settings ? kRoom : kLeast)) return false; if (needed() || (! settings && room >= (rig ? kRigRoom : kRoom))) return true;
    // It does not go away under the pointer, nor while something is held: what is above it would move.
    return isVisible() && place == place_ && (rest_ > 0 || isMouseOver (true) || isMouseButtonDownAnywhere());
}
int BandStrip::lamps() const
{
    const auto& n = *now_; const int place = o_.place(); const auto bit = [place] (bool is, int p) { return is && p != place ? 1 << p : 0; }; return bit (n.loopsRun, RigEditor::loopPlace) | bit (n.drums || n.click, RigEditor::drumPlace) | bit (n.plays || n.takes, RigEditor::recordPlace);
}
Rectangle<int> BandStrip::lay (Rectangle<int> rest, int bottom)
{
    place_ = o_.place(); setBounds (rest.withBottom (bottom).removeFromBottom (kHeight)); return rest.withBottom (getY());
}
Rectangle<int> BandStrip::page (Rectangle<int> whole) const { const auto a = whole.reduced (theme::pad); return isVisible() ? a.withBottom (getY() - kAir) : a; }

void BandStrip::resized()
{
    // Four parts of one width. A very wide window does not pull them further apart than a hand reaches.
    using namespace theme; const auto all = getLocalBounds().reduced (pad - 2, 0).withSizeKeepingCentre (jmin (1520, getWidth() - 2 * pad + 4), getHeight()); const float gap = 20.0f, each = ((float) all.getWidth() - 3.0f * gap) / 4.0f;
    for (int i = 0; i < 4; ++i)
    {
        auto a = Rectangle<float> ((float) all.getX() + (each + gap) * (float) i, 0.0f, each, (float) getHeight()).toNearestInt(); (i == 0 ? drums_ : i == 1 ? loops_ : i == 2 ? backing_ : take_)->setBounds (a.removeFromLeft (36)); a.removeFromLeft (2); auto& w = *words_[(size_t) i];
        if (i == 0) { const int c = Click::wide(); auto r = a; w.setBounds (r.removeFromLeft (jmin (172, r.getWidth() - c - space::xs))); r.removeFromLeft (space::xs); click_->setBounds (r.removeFromLeft (c)); continue; }      // beside the drums, not beside the loops
        if (i == 1) { auto r = a; w.setBounds (r.removeFromLeft (jmin (r.getWidth() - 4 * 30, roundToInt (widthOf (bodyStrong(), "Loops")) + 18))); const int step = jlimit (28, 34, r.getWidth() / 4); for (auto& k : rings_) k->setBounds (r.removeFromLeft (step)); continue; }
        if (i == 2) line_->setBounds (a.withTop (25).withHeight (14).reduced (8, 0));      // over the lower half of the words
        w.setBounds (a);
    }
    line_->toFront (false);
}

// ==== looking =========================================================================
void BandStrip::look()
{
    auto& n = *now_; const bool dead = o_.dead(); auto& r = o_.rig.recorder; const auto* s = o_.rig.studioIfAny();
    o_.rig.edit ([&] (mr::Engine& e)
    {
        auto& d = e.drums(); const auto t = d.status(); const bool on = t.running || t.armed; bool click = d.mode() == D::Mode::metronome; if (on) seen_ = true;
        // The click is over: the drums are the drums again, for the page, for Space and for a pedal. Until the next block it only looks as if it did not run.
        if (click && ! on && (seen_ || Time::getMillisecondCounter() - asked_ > 1000)) { d.setMode ((D::Mode) mode_); click = false; } if (! on && ! click) seen_ = false;
        n.click = click && ! dead; n.drums = on && ! click && ! dead; if (n.click || n.drums) clicked_ = n.click; ends_ = ends_ && on;
        const int p = d.selectedPattern(); n.ending = ends_ || (n.drums && t.section == mr::kEnding); n.pattern = n.ending ? String ("Ending") : p >= 0 ? ui::text (d.patternName (p)) : String ("Drums"); n.beats = jlimit (1, 16, (click ? d.metronomeMeter() : d.meter (jmax (0, t.pattern >= 0 ? t.pattern : p))).beats); n.beat = (n.click || n.drums) && t.running ? t.beat : -1;
        n.loop = n.loopsRun = false; for (int i = 0; i < L::kTracks; ++i) { auto& l = n.loops[(size_t) i]; l = e.looper().status (i); n.loop = n.loop || l.state != L::State::empty; n.loopsRun = n.loopsRun || (! dead && runs (l)); }
    });
    // A file and the song of the studio share a place: what was heard last stands there.
    const bool file = r.length() > 0.0, song = s != nullptr && s->isOpen() && s->state().length() > 0; const auto name = r.fileName(); if (song && s->playing()) song_ = true; else if (r.playing() || name != file_) song_ = false; file_ = name; if (! song) song_ = false; else if (! file) song_ = true;
    n.song = song_; n.there = file || song; n.plays = r.playing() || (s != nullptr && s->playing()); if (song_) { n.title = s->folder().getFileName(); n.at = (double) s->position() / s->state().rate; n.length = (double) s->state().length() / s->state().rate; } else if (file) { n.title = o_.page (RigEditor::recordPlace).calls (P::backing); n.at = r.position(); n.length = r.length(); }
    const bool quick = r.recording(), track = s != nullptr && s->recording(); n.takes = quick || track; n.taken = quick ? r.recordedSeconds() : track ? s->recorded() : 0.0;
}
// What has changed is drawn, and nothing else: a line on which nothing runs costs nothing.
void BandStrip::show()
{
    using S = Key::Sign; const auto n = *now_; const auto& w = *shown_; const auto part = [] (Component& c, bool changed) { if (changed) c.repaint(); };
    drums_->set (n.drums ? S::stop : S::play, n.drums, true, n.drums ? (n.ending ? "The ending plays. Press again to stop at once" : "Stop the drums. They play their ending first") : n.click ? "The drums instead of the click" : "Start the drums");
    if (click_->getToggleState() != n.click) click_->setToggleState (n.click, dontSendNotification); part (*words_[0], n.beat != w.beat || n.beats != w.beats || n.pattern != w.pattern || n.click != w.click);
    loops_->set (n.loopsRun ? S::stop : S::play, n.loopsRun, n.loop, n.loopsRun ? "Stop all loops" : n.loop ? "Play all loops" : kNoLoop); for (int i = 0; i < L::kTracks; ++i) rings_[(size_t) i]->set (n.loops[(size_t) i]);
    backing_->set (n.plays ? S::pause : S::play, n.plays, n.there, n.plays ? "Pause " + n.title : n.there ? "Play " + n.title : String ("Choose a file to play along to")); line_->setVisible (n.there); line_->set (n.length > 0.0 ? (float) jmin (1.0, n.at / n.length) : 0.0f);
    part (*words_[2], n.there != w.there || n.title != w.title || (int) n.at != (int) w.at || (int) n.length != (int) w.length); take_->set (S::record, n.takes, true, n.takes ? "Stop, and keep the recording" : "Record what you hear"); part (*words_[3], n.takes != w.takes || (int) n.taken != (int) w.taken); *shown_ = n;
}
void BandStrip::tick()
{
    look(); show(); if (const int place = o_.place(); place != place_) { place_ = place; rest_ = 0; } if (needed()) rest_ = patience; else if (rest_ > 0) --rest_;
}

// ==== doing ===========================================================================
// Without sound everything that starts would wait for the next block and then begin by itself, whenever that comes.
bool BandStrip::sounds() { o_.hears(); if (! o_.dead()) return true; o_.noSound(); return false; }
void BandStrip::open (P what, int which)
{
    const int to = what == P::drums ? RigEditor::drumPlace : what == P::loops ? RigEditor::loopPlace : RigEditor::recordPlace; o_.showTab (to); if (o_.place() == to) o_.page (to).reveal (what, which);
}
// Two keys for one machine: the drums and the click take turns, and each of them ends itself. While one runs the other takes over on the next bar.
void BandStrip::drums()
{
    look(); const bool click = now_->click, on = now_->drums, ending = o_.rig.edit ([] (mr::Engine& e) { return e.drums().ending(); });
    if (o_.toDrums ([&] (D& d) { if (click) d.setMode ((D::Mode) mode_); else d.toggle(); })) { ends_ = on && ending && ! ends_; clicked_ = false; } tick();
}
void BandStrip::click()
{
    look(); const bool on = now_->click, other = now_->drums;
    if (! o_.toDrums ([&] (D& d) { if (on) { d.stop(); return; } mode_ = (int) d.mode(); if (const int p = d.selectedPattern(); p >= 0) d.setMetronomeMeter (d.meter (p)); d.setMode (D::Mode::metronome); if (! other) d.start(); })) return;
    ends_ = false; clicked_ = true; seen_ = on || other; asked_ = Time::getMillisecondCounter(); tick();
}
void BandStrip::space() { look(); if (now_->click || (! now_->drums && clicked_)) click(); else drums(); }

void BandStrip::loops() { look(); if (! now_->loop) o_.message (kNoLoop); else if (sounds()) o_.page (RigEditor::loopPlace).work (P::loops, -1); tick(); }
void BandStrip::loop (int track) { if (sounds()) o_.page (RigEditor::loopPlace).work (P::loops, track); tick(); }
void BandStrip::backing()
{
    // What runs is stopped, also without sound: a file that goes on by itself when the device comes back would be a surprise.
    look(); auto& r = o_.rig.recorder; const auto* s = o_.rig.studioIfAny(); const bool song = s != nullptr && s->playing(); auto& page = o_.page (RigEditor::recordPlace); if (! now_->there) { open (P::backing); return; }
    if (r.playing() || song) { r.setPlaying (false); if (song) page.work (P::backing, 1); } else if (sounds()) { if (now_->song) page.work (P::backing, 1); else r.setPlaying (true); } tick();
}
void BandStrip::take() { look(); if (now_->takes || sounds()) o_.page (RigEditor::recordPlace).work (P::record); tick(); }
