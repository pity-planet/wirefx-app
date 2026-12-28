// The Reverse Lab: four ways to turn a reverb round. Rise, Flip and Low Anchor are played live and turn the controls of one
// block in the rig; Before renders a swell in front of a clip of the small studio. Four controls lead, and beside them stands
// what really comes out: a private copy of the effect is played with one note and its level is drawn over time. (11_FX.md)
#include "../Light.h"
#include "../PluginEditor.h"
#include "../ReverseWays.h"
#include "../Starts.h"
#include "../StudioSwell.h"

#include <future>

using namespace juce;

// How a menu gets onto the screen. A test puts its own function here, so that nothing opens.
std::function<void (PopupMenu&, const PopupMenu::Options&, std::function<void (int)>)> showReverseMenu
    = [] (PopupMenu& m, const PopupMenu::Options& o, std::function<void (int)> done) { m.showMenuAsync (o, std::move (done)); };

namespace
{
using namespace reverse;
using mr::ParamSpec; using mr::Unit;
float widthOf (const Font& f, const String& s) { return GlyphArrangement::getStringWidth (f, s); }

// --- the picture ------------------------------------------------------------------
// Level over time in steps, 0..1 for the upper 54 dB. note: what was played. first, top, gone: seconds from the note, -1 none.
struct Course { std::vector<float> swell, note; double length = 1.0, zero = 0.0, first = -1.0, top = -1.0, gone = -1.0; bool ok = false; };
constexpr int kSteps = 220;
std::vector<float> levels (const std::vector<float>& l, const std::vector<float>& r, double scale)
{
    std::vector<float> e ((size_t) kSteps, 0.0f); if (l.empty()) return e; const size_t n = l.size();
    for (size_t k = 0; k < (size_t) kSteps; ++k) { const size_t a = k * n / (size_t) kSteps, b = jmax (a + 1, (k + 1) * n / (size_t) kSteps); double p = 0.0; for (size_t i = a; i < b; ++i) p += 0.5 * ((double) l[i] * l[i] + (double) r[i] * r[i]); e[k] = (float) (scale * std::sqrt (p / (double) (b - a))); }
    return e;
}
void read (Course& c)
{
    float top = 0.0f; int where = 0, first = -1, last = -1; const auto from = (int) std::ceil (c.zero / c.length * kSteps); juce::ignoreUnused (from);
    for (int k = 0; k < kSteps; ++k) if (c.swell[(size_t) k] > top) { top = c.swell[(size_t) k]; where = k; }
    for (int k = 0; k < kSteps; ++k) if (c.swell[(size_t) k] > 0.018f * top) { if (first < 0) first = k; last = k; }      // 35 dB under the top
    const auto at = [&] (double k) { return k / kSteps * c.length - c.zero; }; if (top > 1.0e-5f) { c.first = at (first); c.top = at (where + 0.5); c.gone = last < kSteps - 1 ? at (last + 1) : -1.0; } float most = top; for (float v : c.note) most = jmax (most, v);
    for (auto* x : { &c.swell, &c.note }) for (float& v : *x) v = jlimit (0.0f, 1.0f, 1.0f + Decibels::gainToDecibels (v / jmax (1.0e-6f, most), -60.0f) / 54.0f); c.ok = top > 1.0e-5f;
}
struct Played { const mr::EffectDef* def; std::vector<float> values; };
// One note of the instrument through the block, the swell by itself. fall: how fast the note goes. second: when another, higher one takes its place; 0: none.
Course live (std::vector<Played> chain, int instrument, double fall, double swellGain, double dryGain, double seconds, double second, double bpm, const std::function<bool()>& stop)
{
    constexpr double fs = 48000.0; constexpr int block = 256; Course c; c.length = seconds; const int n = (int) (seconds * fs); const double hz = instrument == 1 ? 55.0 : instrument == 2 ? 110.0 : 196.0; std::vector<float> x ((size_t) n), l, r;
    const auto string = [&] (double t, double f) { if (t < 0.0) return 0.0; double v = 0.0; for (int k = 1; k <= 9; ++k) v += std::sin (MathConstants<double>::twoPi * f * k * t + 0.7 * k) / k; return 0.16 * v * jmin (1.0, t / 0.002) * std::exp (-t * (second > 0.0 ? 14.0 : fall)); };
    for (int i = 0; i < n; ++i) { const double t = i / fs; x[(size_t) i] = (float) (second > 0.0 ? string (t, hz) * jlimit (0.0, 1.0, 1.0 - (t - second) / 0.002) + string (t - second, 1.3348 * hz) : string (t, hz)); }
    l = x; r = x; c.note = levels (x, x, dryGain);
    for (const auto& p : chain)
    {
        const auto fx = p.def->create(); if (fx == nullptr) return c; for (size_t i = 0; i < p.values.size(); ++i) fx->setParameter ((int) i, p.values[i]); fx->prepare (fs, block); fx->reset();
        for (int i = 0; i < n; i += block) { if (stop()) return c; mr::Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = jmin (block, n - i); b.transport.bpm = bpm; fx->process (b); }
    }
    c.swell = levels (l, r, swellGain); read (c); return c;
}

// Works one thing off after the other, away from the window; only the last one that was asked for counts.
class Worker : private Thread
{
public:
    using Job = std::function<Course (const std::function<bool()>&)>;
    Worker() : Thread ("reverse picture") { startThread (Priority::low); }
    ~Worker() override { signalThreadShouldExit(); newer_ = true; notify(); stopThread (-1); }
    void ask (Job j) { { const ScopedLock l (lock_); job_ = std::move (j); newer_ = true; } notify(); }
    std::atomic<int> version { 0 };
    Course latest() const { const ScopedLock l (lock_); return course_; }
    bool busy() const { return newer_ || working_; }
private:
    void run() override
    {
        while (! threadShouldExit())
        {
            Job j; { const ScopedLock l (lock_); std::swap (j, job_); if (j) { working_ = true; newer_ = false; } } if (! j) { wait (-1); continue; }
            Course c; try { c = j ([this] { return newer_.load() || threadShouldExit(); }); } catch (...) {} { const ScopedLock l (lock_); if (! newer_) course_ = std::move (c); } working_ = false; ++version; wait (40);
        }
    }
    CriticalSection lock_; Job job_; Course course_; std::atomic<bool> newer_ { false }, working_ { false };
};

// --- one of the four ----------------------------------------------------------------
class Card : public Button
{
public:
    explicit Card (const About& a) : Button (a.name), a_ (a) { setTitle (a.name); setTooltip (String (a.does) + ". " + a.use); setMouseCursor (MouseCursor::PointingHandCursor); }
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto r = getLocalBounds().toFloat(); const bool on = getToggleState(); theme::fill (g, r, theme::cardRadius, on ? theme::ink.darker (down ? 0.15f : 0.0f) : over ? theme::lifted : theme::card); if (hasKeyboardFocus (false) && ! on) theme::ring (g, r.reduced (0.75f), theme::cardRadius, theme::ink.withAlpha (0.55f));
        auto a = r.reduced (14.0f, 10.0f); if (getHeight() < 60) { theme::write (g, a_.name, r, theme::heading(), on ? theme::night : theme::ink, Justification::centred); return; } theme::write (g, a_.name, a.removeFromTop (22.0f), theme::heading(), on ? theme::night : theme::ink); const auto foot = a.removeFromBottom (16.0f); g.setFont (theme::caption()); g.setColour (on ? theme::night : theme::dim); g.drawFittedText (a_.does, a.toNearestInt(), Justification::centredLeft, 2, 0.95f);
        theme::write (g, a_.use, foot, theme::strong (12.0f), on ? theme::night : theme::faint);
    }
private:
    About a_;
};

const std::vector<ParamSpec>& beforeSpecs()
{
    static const std::vector<ParamSpec> s { { "seconds", "Length", Unit::seconds, 0.1f, 8.0f, 1.5f, 0.45f }, { "rise", "Rise", Unit::percent, 0.0f, 100.0f, 50.0f }, { "level", "Level", Unit::decibel, -30.0f, 6.0f, -4.0f }, { "feed", "Made from", Unit::seconds, 0.05f, 6.0f, 0.6f, 0.4f },
                                            { "lowcut", "Low Cut", Unit::hertz, 20.0f, 1000.0f, 120.0f, 0.4f }, { "tone", "Tone", Unit::hertz, 600.0f, 16000.0f, 7000.0f, 0.4f }, { "under", "Goes on under it", Unit::percent, 0.0f, 100.0f, 0.0f }, { "width", "Width", Unit::percent, 0.0f, 100.0f, 100.0f } };
    return s;
}
constexpr float kNotes[] { 0.0f, 0.5f, 1.0f, 2.0f, 4.0f };                  // quarters of Free, 1/8, 1/4, 1/2, 1/1
constexpr float kWindows[] { 125.0f, 250.0f, 500.0f, 1000.0f };
constexpr int kSync[] { 0, 7, 10, 13, 16 };                                 // the same in the list of the block that follows the tempo by itself

class ReversePanel : public Panel
{
public:
    explicit ReversePanel (RigEditor& o) : o_ (o)
    {
        setTitle ("Reverse Lab"); setWantsKeyboardFocus (true);
        who_.setItems ({ "Guitar", "Bass", "Synth" }); who_.setTitle ("Instrument"); who_.setTooltip ("Sets what happens to the lows: a guitar gives them up in the swell, a bass and a synth keep them dry"); who_.choose (instrument_); who_.onPick = [this] (int i) { instrument (i); }; addAndMakeVisible (who_);
        for (int i = 0; i < 4; ++i) { auto& c = cards_[(size_t) i]; c = std::make_unique<Card> (ways()[(size_t) i]); c->onClick = [this, i] { choose ((Way) i); }; addAndMakeVisible (*c); }
        sound_.setTitle ("Sound"); sound_.setTooltip ("Which effect makes it"); sound_.onChange = [this] { if (const int i = sound_.getSelectedId() - 1; i >= 0 && i != voice_) play (i); }; addAndMakeVisible (sound_);
        quick_.setButtonText ("Two knobs"); quick_.setTooltip ("Length and mix, nothing else"); quick_.setClickingTogglesState (true); quick_.setToggleState (two_, dontSendNotification); quick_.onClick = [this] { two_ = quick_.getToggleState(); build(); }; addAndMakeVisible (quick_);
        for (int k = 0; k < 4; ++k) { auto& d = dials_[(size_t) k]; d.setSliderStyle (Slider::RotaryHorizontalVerticalDrag); d.setTextBoxStyle (Slider::NoTextBox, true, 0, 0); d.setPopupMenuEnabled (false); d.setMouseDragSensitivity (200); d.setWantsKeyboardFocus (true); d.onValueChange = [this, k] { turned (k); }; addAndMakeVisible (d); }
        times_.setTitle ("Time in notes"); times_.onPick = [this] (int i) { inTime (i); }; addAndMakeVisible (times_);
        for (auto* b : { &put_, &out_, &pedal_, &loop_, &clip_, &cut_, &push_ }) addChildComponent (b); theme::role (put_, theme::Role::primary); theme::role (cut_, theme::Role::primary);
        put_.onClick = [this] { if (way_ == before) render(); else insert(); }; out_.setButtonText ("Take it out"); out_.onClick = [this] { remove(); };
        pedal_.setButtonText ("Pedal"); pedal_.setTooltip ("A foot switch or a pedal on MIDI: only while it is down, on and off, or from dry to swell"); pedal_.onClick = [this] { pedalMenu(); };
        loop_.setButtonText ("Turn a loop"); loop_.setTooltip ("Plays a loop of the looper backward. Nothing else changes"); loop_.onClick = [this] { loopMenu(); };
        clip_.onClick = [this] { clipMenu(); }; cut_.onClick = [this] { finish (SwellRoom::cut); }; push_.onClick = [this] { finish (SwellRoom::push); };
        pair_.setButtonText ("Second note"); pair_.setTooltip ("Draws another note into the swell: whether the old one is cut or goes on under it"); pair_.setClickingTogglesState (true); pair_.onClick = [this] { draw(); }; addAndMakeVisible (pair_);
        for (const auto& s : beforeSpecs()) clipValues_.push_back (s.def);
        way_ = rise; voice_ = 0; instrument_ = o.rig.inputs().kind == mr::SourceKind::bass ? 1 : 0; who_.choose (instrument_); fresh (voice_); build();
    }
    ~ReversePanel() override { if (job_.valid()) { stop_ = true; job_.wait(); } }

    void sync() override { find(); build(); }
    void open() override { sync(); }
    void visibilityChanged() override { if (isShowing()) sync(); }
    void tick() override
    {
        if (seen_ != picture_.version.load()) { seen_ = picture_.version.load(); course_ = picture_.latest(); repaint (curve_.toNearestInt()); }
        if (job_.valid() && job_.wait_for (std::chrono::seconds (0)) == std::future_status::ready) { const bool ok = job_.get(); if (ok) finish (SwellRoom::ask); else { say (why_); } place(); }
        // The rig may have changed elsewhere: another preset, Undo, a pedal.
        const auto now = o_.rig.edit ([] (mr::Engine& e) { return std::pair (e.revision(), e.state().bpm); }); const double tempo = bpm_; if (now.first != revision_) { revision_ = now.first; const auto was = block_; const int v = voice_; find(); if (way_ != before && (was != block_ || v != voice_)) build(); else if (way_ != before) { show(); if (was != 0 || block_ != 0) place(); } }
        if (! approximatelyEqual (now.second, tempo)) { bpm_ = now.second; if (way_ != before && note_ > 0 && syncAt() < 0 && param (0) >= 0) inTime (note_); else draw(); }
    }
    Rectangle<int> spare() override { return state_.toNearestInt(); }

    void resized() override
    {
        using namespace theme::space; auto a = getLocalBounds(); a = a.withSizeKeepingCentre (jmin (a.getWidth(), 1520), jmin (a.getHeight(), 880)); const bool tight = a.getHeight() < 600; low_ = a.getHeight() < 460;
        auto top = a.removeFromTop (theme::control); who_.setBounds (top.removeFromLeft (228)); quick_.setBounds (top.removeFromRight (104)); a.removeFromTop (tight ? m : l);
        auto row = a.removeFromTop (low_ ? theme::control : tight ? 92 : 104); const int w = (row.getWidth() - 3 * m) / 4; for (auto& c : cards_) { c->setBounds (row.removeFromLeft (w)); row.removeFromLeft (m); } a.removeFromTop (tight ? m : l);
        auto low = a.removeFromBottom (theme::control); a.removeFromBottom (tight ? m : l); bar_ = low;
        const int side = jlimit (396, 520, a.getWidth() * 42 / 100); side_ = a.removeFromRight (side); a.removeFromRight (tight ? l : xl); curve_ = a.toFloat(); pair_.setBounds (a.getRight() - 14 - 104, a.getY() + 12, 104, theme::controlSmall); place();
    }

    void paint (Graphics& g) override
    {
        paintCurve (g); using theme::write;
        for (int k = 0; k < 4; ++k) if (dials_[(size_t) k].isVisible()) { const auto d = dials_[(size_t) k].getBounds().toFloat(); const bool can = dials_[(size_t) k].isEnabled(); write (g, nameOf (k), d.withY (d.getY() - 19.0f).withHeight (16.0f).expanded (8.0f, 0.0f), theme::body(), theme::dim, Justification::centred); write (g, valueOf (k), d.withY (d.getBottom() + 1.0f).withHeight (18.0f).expanded (12.0f, 0.0f), theme::bodyStrong(), can ? theme::ink : theme::faint, Justification::centred); }
        g.setFont (theme::body()); g.setColour (theme::dim); g.drawFittedText (line(), state_.toNearestInt(), Justification::centredLeft, 2, 0.9f);
    }

    // For the test: what the page is about now.
    int voice() const { return voice_; } mr::BlockId block() const { return block_; } bool busy() const { return job_.valid() || picture_.busy(); } const Course& course() const { return course_; } String said() const { return line(); }

private:
    // --- what is in the rig ------------------------------------------------------------
    const mr::EffectDef* def (int v) const { return v >= 0 ? o_.def (voices()[(size_t) v].effectId) : nullptr; }
    const mr::EffectDef* def() const { return way_ == before ? nullptr : def (voice_); }
    const std::vector<ParamSpec>& specs() const { static const std::vector<ParamSpec> none; const auto* d = def(); return way_ == before ? beforeSpecs() : d != nullptr ? d->info.params : none; }
    std::vector<float>& values() { return way_ == before ? clipValues_ : values_; }
    int syncAt() const { const auto* d = def(); return d != nullptr ? indexOf (d->info, "sync") : -1; }

    // The block of the rig that the page turns: the one it had, or the last one that is one of ours.
    void find()
    {
        const auto s = o_.rig.edit ([] (mr::Engine& e) { return std::pair (e.state(), e.revision()); }); revision_ = s.second; bpm_ = s.first.bpm; const mr::BlockState* best = nullptr; int is = -1;
        for (const auto& b : s.first.blocks) if (const auto* d = o_.def (b.effectId)) if (const int v = voiceOf (d->info, b.values); v >= 0 && (best == nullptr || best->id != block_)) { best = &b; is = v; }
        behind_ = 0; if (best == nullptr) { block_ = 0; return; } block_ = best->id; on_ = best->enabled;
        // Two blocks that belong together are one sound of this page.
        for (const auto& n : s.first.blocks) if (n.cell.row == best->cell.row && n.cell.column > best->cell.column) for (int i = 0; i < (int) voices().size(); ++i) if (const auto& v = voices()[(size_t) i]; *v.behind != 0 && best->effectId == v.effectId && n.effectId == v.behind) { is = i; behind_ = n.id; }
        if (way_ != before) { way_ = voices()[(size_t) is].way; voice_ = is; values_ = best->values; level_ = best->levelDb; } else held_ = is;
        foot_ = {}; for (const auto& b : s.first.bindings) if (b.block == block_ && b.source == mr::Binding::Source::midiCc && (b.target == mr::Binding::Target::enabled || b.target == mr::Binding::Target::parameter)) foot_ = (b.target == mr::Binding::Target::enabled ? (b.latching ? String ("on and off with") : String ("only while it is down:")) : String ("from dry to swell with")) + " controller " + String (b.sourceIndex);
    }
    void fresh (int v) { if (const auto i = kept_.find (v); i != kept_.end()) { values_ = i->second.first; level_ = i->second.second; } else values_ = valuesFor (o_.rig.registry(), voices()[(size_t) v], instrument_, level_); }

    void choose (Way w)
    {
        if (w == way_) { build(); return; } if (way_ != before) { kept_[voice_] = { values_, level_ }; last_[(size_t) way_] = voice_; } if (w == before) { way_ = before; build(); return; }
        // Back from Before the block of the rig is still what it was.
        const int v = last_[(size_t) w] >= 0 ? last_[(size_t) w] : voicesOf (w).front(); if (way_ == before) { way_ = w; if (block_ != 0 && held_ >= 0 && voices()[(size_t) held_].way == w) { find(); build(); return; } voice_ = -1; } play (v);
    }
    // Another sound: in the rig it takes the place of the one before, in one step of undo.
    void play (int v)
    {
        const int was = voice_; if (was >= 0) kept_[was] = { values_, level_ }; voice_ = v; way_ = voices()[(size_t) v].way; last_[(size_t) way_] = v; fresh (v); note_ = 0; if (block_ != 0) { swap(); o_.message (String (voices()[(size_t) v].name) + " plays now", "Undo", [safe = Component::SafePointer<ReversePanel> (this)] { if (safe != nullptr) { safe->o_.undo(); safe->sync(); } }); } build();
    }
    void swap()
    {
        const auto& v = voices()[(size_t) voice_]; o_.rig.edit ([&] (mr::Engine& e)
        {
            int steps = 0; const auto step = [&] (auto&& fn) { const auto r = e.revision(); fn(); if (e.revision() != r) ++steps; }; const mr::BlockState* b = nullptr; for (const auto& x : e.state().blocks) if (x.id == block_) b = &x; if (b == nullptr) { block_ = 0; return; } const auto cell = b->cell; const bool other = b->effectId != v.effectId;
            if (behind_ != 0 && *v.behind == 0) { step ([&] { e.removeBlock (behind_); }); behind_ = 0; } if (other) step ([&] { e.replaceBlock (block_, v.effectId); }); if (behind_ == 0 && *v.behind != 0) step ([&] { behind_ = e.insertBlock (v.behind, cell, true); });
            settle (e, steps);
        });
        o_.refresh(); revision_ = o_.rig.edit ([] (mr::Engine& e) { return e.revision(); });
    }
    void settle (mr::Engine& e, int steps)
    {
        const auto& v = voices()[(size_t) voice_]; if (behind_ != 0) if (const auto* d = o_.def (v.behind)) { std::vector<float> x; for (const auto& p : d->info.params) x.push_back (p.def); for (const auto& [id, value] : v.behindSet) if (const int p = indexOf (d->info, id); p >= 0) x[(size_t) p] = value; const auto r = e.revision(); o_.setSound (e, behind_, x, 0.0f, steps); if (steps > 0 || e.revision() != r) steps = 1; }
        o_.setSound (e, block_, values_, level_, steps);
    }
    void insert()
    {
        const auto& v = voices()[(size_t) voice_]; bool full = false; o_.rig.edit ([&] (mr::Engine& e)
        {
            // Behind the last effect of the first row that hears something.
            const auto& s = e.state(); int row = 0, last = -1; for (int r = mr::kRows; --r >= 0;) if (s.rows[(size_t) r].source != mr::RowSource::none) row = r; for (const auto& b : s.blocks) if (b.cell.row == row) last = jmax (last, b.cell.column);
            block_ = last < 0 ? e.addBlock (v.effectId, { row, 0 }) : e.insertBlock (v.effectId, { row, last }, true); if (block_ == 0) { full = true; return; } int steps = 1; mr::Cell cell; for (const auto& b : e.state().blocks) if (b.id == block_) cell = b.cell;
            if (*v.behind != 0) { behind_ = e.insertBlock (v.behind, cell, true); if (behind_ != 0) ++steps; } settle (e, steps);
        });
        if (full) { say ("This row is full. Take something out first"); return; }
        o_.refresh(); find(); build(); o_.message (String (v.name) + " is in the rig", "Undo", [safe = Component::SafePointer<ReversePanel> (this)] { if (safe != nullptr) { safe->o_.undo(); safe->sync(); } });
    }
    void remove() { kept_[voice_] = { values_, level_ }; const int v = voice_; o_.rig.edit ([&] (mr::Engine& e) { if (behind_ != 0) e.removeBlock (behind_); e.removeBlock (block_); if (behind_ != 0) e.joinSteps (2); }); o_.refresh(); block_ = behind_ = 0; find(); if (block_ == 0) { voice_ = v; way_ = voices()[(size_t) v].way; fresh (v); } build(); }

    void instrument (int i) { instrument_ = i; who_.choose (i); kept_.clear(); if (way_ == before) { clipValues_[4] = i == 0 ? 120.0f : 250.0f; show(); draw(); return; } const auto* d = def(); if (d == nullptr) return; auto x = values_; setLows (d->info, way_, i, x); if (block_ == 0) x = valuesFor (o_.rig.registry(), voices()[(size_t) voice_], i, level_); apply (x); }
    void apply (const std::vector<float>& x) { values_ = x; if (block_ != 0) { o_.rig.edit ([&] (mr::Engine& e) { o_.setSound (e, block_, x, level_); }); o_.refresh(); revision_ = o_.rig.edit ([] (mr::Engine& e) { return e.revision(); }); } show(); draw(); }
    void set (int param, float v)
    {
        if (! isPositiveAndBelow (param, (int) values().size())) return; values()[(size_t) param] = v; if (way_ == before) { made_ = {}; place(); draw(); return; }
        if (block_ != 0) { o_.rig.edit ([&] (mr::Engine& e) { e.setParameter (block_, param, v); revision_ = e.revision(); }); } draw(); repaint();
    }

    // --- controls ------------------------------------------------------------------------
    int param (int k) const
    {
        if (way_ == before) return k; const auto* d = def(); if (d == nullptr) return -1; const auto& v = voices()[(size_t) voice_]; const char* id = k == 0 ? v.time : k == 1 ? v.rise : k == 2 ? v.mix : v.tail; return *id == 0 ? -1 : indexOf (d->info, id);
    }
    // Vanish has a switch for the dry sound and a level for the other: one dial turns both, as Mix does elsewhere.
    bool splitMix() const { const auto* d = def(); return d != nullptr && d->info.id == "reverb.vanish"; }
    double mixNow() const { if (! splitMix()) { const int p = param (2); return p < 0 ? 100.0 : values_[(size_t) p]; } const auto& i = def()->info; return values_[(size_t) indexOf (i, "dry")] < 0.5f ? 100.0 : jlimit (0.0, 99.0, 50.0 * Decibels::decibelsToGain ((double) values_[(size_t) indexOf (i, "level")], -24.0)); }
    String nameOf (int k) const { if (way_ == before) return beforeSpecs()[(size_t) k].name; static const char* const n[] { "Time", "Rise", "Dry to swell", "Tail" }; return n[k]; }
    String valueOf (int k) const
    {
        const int p = param (k); if (p < 0) return "Set by itself"; if (k == 2 && way_ != before) { const double m = mixNow(); return m >= 99.5 ? "Dry off" : String (roundToInt (m)) + "%"; } const auto& s = specs()[(size_t) p]; if (k == 0 && syncAt() >= 0 && values_[(size_t) syncAt()] > 0.5f) return ParamText (specs()[(size_t) syncAt()], values_[(size_t) syncAt()]); return ParamText (s, (way_ == before ? clipValues_ : values_)[(size_t) p]);
    }
    static String ParamText (const ParamSpec& s, float v) { if (s.unit == Unit::choice) return ui::text (s.choices[(size_t) jlimit (0, (int) s.choices.size() - 1, roundToInt (v))]); if (s.unit == Unit::ratio) return String (v, 2) + "x"; return device::format (s, v).replace (" %", "%"); }
    void turned (int k)
    {
        const int p = param (k); if (p < 0) return; const float v = (float) dials_[(size_t) k].getValue();
        if (k == 2 && splitMix()) { const auto& i = def()->info; const float dry = v >= 99.5f ? 0.0f : 1.0f; set (indexOf (i, "level"), dry < 0.5f ? 0.0f : jlimit (-24.0f, 0.0f, Decibels::gainToDecibels (v / 50.0f, -24.0f))); set (indexOf (i, "dry"), dry); return; }
        if (k == 0 && note_ != 0) { note_ = 0; if (syncAt() >= 0) set (syncAt(), 0.0f); times_.choose (timeChoice()); } set (p, v); if (k == 0) times_.choose (timeChoice()); repaint();
    }
    bool windows() const { return way_ == flip; }
    void inTime (int i)
    {
        const int p = param (0); if (p < 0) return; if (windows() && i < 4) { note_ = 0; if (syncAt() >= 0) set (syncAt(), 0.0f); set (p, jlimit (specs()[(size_t) p].min, specs()[(size_t) p].max, kWindows[i])); show(); return; }
        note_ = windows() ? i - 3 : i; if (syncAt() >= 0) { set (syncAt(), (float) kSync[note_]); show(); return; } if (note_ == 0) { show(); return; }
        // This one does not know the tempo: it gets the length that the note has now, and again when the tempo changes while the page is open.
        const auto& s = specs()[(size_t) p]; double ms = kNotes[note_] * 60000.0 / jmax (20.0, bpm_); const double most = s.unit == Unit::seconds ? 1000.0 * s.max : s.max; while (ms > most) ms *= 0.5; set (p, jmax (s.min, (float) (s.unit == Unit::seconds ? 0.001 * ms : ms))); show();
    }
    int timeChoice() const
    {
        if (syncAt() >= 0 && values_[(size_t) syncAt()] > 0.5f) for (int i = 1; i < 5; ++i) if (roundToInt (values_[(size_t) syncAt()]) == kSync[i]) return windows() ? i + 3 : i; if (note_ > 0) return windows() ? note_ + 3 : note_; if (! windows()) return 0; const int p = param (0); if (p >= 0) for (int i = 0; i < 4; ++i) if (std::abs (values_[(size_t) p] - kWindows[i]) < 0.6f) return i; return -1;
    }

    // Everything anew: which cards, dials and rows there are.
    void build()
    {
        for (int i = 0; i < 4; ++i) cards_[(size_t) i]->setToggleState (i == (int) way_, dontSendNotification); sound_.clear (dontSendNotification); if (way_ != before) for (const int v : voicesOf (way_)) if (def (v) != nullptr) sound_.addItem (voices()[(size_t) v].name, v + 1); sound_.setSelectedId (voice_ + 1, dontSendNotification);
        rows_.clear(); rowParams_.clear(); const auto add = [&] (int p) { if (p < 0) return; rowParams_.push_back (p); rows_.push_back (std::make_unique<ParamControl> (specs()[(size_t) p], [this, p] (float v) { set (p, v); })); rows_.back()->setRow(); addAndMakeVisible (*rows_.back()); };
        if (! two_) { if (way_ == before) for (int p = 4; p < 8; ++p) add (p); else if (const auto* d = def()) for (const char* id : voices()[(size_t) voice_].more) add (indexOf (d->info, id)); }
        times_.setItems (windows() ? StringArray { "125 ms", "250 ms", "500 ms", "1 s", "1/8", "1/4", "1/2" } : StringArray { "Free", "1/8", "1/4", "1/2", "1/1" });
        for (int k = 0; k < 4; ++k)
        {
            auto& d = dials_[(size_t) k]; const int p = param (k); d.setEnabled (p >= 0); d.setTitle (nameOf (k)); if (p < 0) continue; const auto& s = specs()[(size_t) p]; const juce::ScopedValueSetter<bool> quiet (building_, true); const auto was = std::move (d.onValueChange); d.onValueChange = nullptr;
            if (k == 2 && way_ != before) { d.setNormalisableRange ({ 0.0, 100.0, 0.0, 1.0 }); d.setDoubleClickReturnValue (true, 50.0); } else { d.setNormalisableRange ({ (double) s.min, (double) s.max, 0.0, (double) jmax (0.01f, s.skew) }); d.setDoubleClickReturnValue (true, s.def); } d.onValueChange = was;
        }
        place(); show(); draw();
    }
    void show()
    {
        for (int k = 0; k < 4; ++k) if (const int p = param (k); p >= 0 && ! dials_[(size_t) k].isMouseButtonDown()) dials_[(size_t) k].setValue (k == 2 && way_ != before ? mixNow() : (double) values()[(size_t) p], dontSendNotification);
        for (size_t i = 0; i < rows_.size(); ++i) rows_[i]->set (values()[(size_t) rowParams_[i]]); times_.choose (timeChoice()); repaint();
    }
    void place()
    {
        if (side_.isEmpty()) return; using namespace theme::space; auto a = side_; const bool clip = way_ == before, any = block_ != 0; pair_.setVisible (! clip); sound_.setVisible (! clip); clip_.setVisible (clip); times_.setVisible (! clip && param (0) >= 0 && (specs()[(size_t) param (0)].unit == Unit::milliseconds || specs()[(size_t) param (0)].unit == Unit::seconds) && specs()[(size_t) param (0)].tempoSync);
        (clip ? (Component&) clip_ : (Component&) sound_).setBounds (a.removeFromTop (theme::control)); clip_.setButtonText (track_ < 0 ? String ("Choose a clip") : clipName_); a.removeFromTop (m + 18);
        const int size = jmin (two_ ? 120 : 92, a.getHeight() / 3); auto dials = a.removeFromTop (size); const std::vector<int> which = two_ ? std::vector<int> { 0, 2 } : std::vector<int> { 0, 1, 2, 3 }; const int w = dials.getWidth() / (int) which.size(); for (int k = 0; k < 4; ++k) dials_[(size_t) k].setVisible (std::find (which.begin(), which.end(), k) != which.end()); for (const int k : which) dials_[(size_t) k].setBounds (dials.removeFromLeft (w).withSizeKeepingCentre (jmin (size, w - 6), size));
        a.removeFromTop (18 + s); if (times_.isVisible()) { times_.setBounds (a.removeFromTop (theme::controlSmall + 4)); a.removeFromTop (s); }
        const int each = rows_.empty() ? 0 : jmin (34, a.getHeight() / (int) rows_.size()); for (auto& r : rows_) { r->setVisible (each >= 26); r->setBounds (a.removeFromTop (each)); }
        // The line at the foot: what can be done now at the right, the next thing in white; what is so at the left.
        auto b = bar_; const bool asks = clip && made_.missing > 0, works = job_.valid(); const auto key = [&] (TextButton& t, bool is, bool can = true) { t.setVisible (is); t.setEnabled (can); if (is) { t.setBounds (b.removeFromRight ((int) widthOf (theme::bodyStrong(), t.getButtonText()) + 34)); b.removeFromRight (s); } };
        put_.setButtonText (clip ? (works ? "Rendering" : "Put it in front") : "Put it in the rig"); push_.setButtonText (made_.missing > 0 ? "Move the song later" : ""); cut_.setButtonText ("Cut its front"); key (cut_, asks); key (push_, asks); key (put_, clip ? ! asks : ! any, ! clip || (track_ >= 0 && ! works)); key (out_, ! clip && any); key (pedal_, ! clip && any); key (loop_, way_ == flip);
        state_ = b.withTrimmedRight (m).toFloat(); repaint();
    }

    // --- pedals and loops -------------------------------------------------------------------
    void pedalMenu()
    {
        PopupMenu m; m.addSectionHeader ("Then move the pedal once"); m.addItem (1, "Only while it is down"); m.addItem (2, "One press on, the next one off"); m.addItem (3, "From dry to swell, with an expression pedal", param (2) >= 0 && ! splitMix()); if (foot_.isNotEmpty()) { m.addSeparator(); m.addItem (4, "Forget the pedal"); }
        showReverseMenu (m, PopupMenu::Options().withTargetComponent (pedal_), [safe = Component::SafePointer<ReversePanel> (this)] (int r)
        {
            if (safe == nullptr || r == 0 || safe->block_ == 0) return; auto& p = *safe; mr::Binding b; b.block = p.block_; const auto old = p.o_.rig.edit ([&] (mr::Engine& e) { std::vector<mr::Binding> x; for (const auto& y : e.state().bindings) if (y.block == p.block_ && y.source == mr::Binding::Source::midiCc) x.push_back (y); return x; }); for (const auto& y : old) p.o_.rig.edit ([&] (mr::Engine& e) { e.removeBinding (y); }); if (r == 4) { p.sync(); return; }
            if (r < 3) { b.target = mr::Binding::Target::enabled; b.latching = r == 2; } else { b.target = mr::Binding::Target::parameter; b.param = p.param (2); b.latching = false; } p.o_.rig.learnMidi (b); p.o_.message ("Move the pedal or press the switch on your controller"); p.find(); p.repaint();
        });
    }
    void loopMenu()
    {
        using L = mr::Looper; PopupMenu m; bool any = false; std::array<bool, L::kTracks> back {}; o_.rig.edit ([&] (mr::Engine& e) { for (int t = 0; t < L::kTracks; ++t) { const bool has = e.looper().status (t).length > 0; any = any || has; back[(size_t) t] = e.looper().track (t).reverse; m.addItem (t + 1, "Loop " + String (t + 1), has, back[(size_t) t]); } }); if (! any) { say ("Record a loop first, on the page Loops"); return; }
        showReverseMenu (m, PopupMenu::Options().withTargetComponent (loop_), [safe = Component::SafePointer<ReversePanel> (this)] (int r) { if (safe == nullptr || r == 0) return; const bool on = safe->o_.rig.edit ([&] (mr::Engine& e) { e.looper().perform (L::Action::reverse, r - 1); return e.looper().track (r - 1).reverse; }); safe->say ("Loop " + String (r) + (on ? " runs backward now" : " runs forward again")); });
    }

    // --- in front of a clip -------------------------------------------------------------------
    mr::reverb::BeforeSettings settings() const { const auto& v = clipValues_; mr::reverb::BeforeSettings s; s.seconds = v[0]; s.rise = v[1]; s.levelDb = v[2]; s.feed = v[3]; s.lowCut = v[4]; s.tone = v[5]; s.under = v[6]; s.width = v[7]; return s; }
    void clipMenu()
    {
        auto* t = o_.rig.studioIfAny(); if (t == nullptr || ! t->isOpen()) { say (RigProcessor::standalone() || t != nullptr ? "Open a song first: Record, then Tracks" : "The studio with its clips is in the app, not in the plug-in"); return; }
        PopupMenu m; int n = 0; const auto& s = t->state(); std::vector<std::pair<int, int>> all; for (int i = 0; i < song::kTracks; ++i) { PopupMenu own; const auto& c = s.tracks[(size_t) i].clips; for (int k = 0; k < (int) c.size() && n < 400; ++k) { all.push_back ({ i, k }); own.addItem (++n, title (s, i, k)); } if (! c.empty()) m.addSubMenu (s.tracks[(size_t) i].name, own); } if (n == 0) { say ("This song has no recordings yet"); return; }
        showReverseMenu (m, PopupMenu::Options().withTargetComponent (clip_), [safe = Component::SafePointer<ReversePanel> (this), all] (int r) { if (safe != nullptr && r > 0) safe->take (all[(size_t) r - 1].first, all[(size_t) r - 1].second); });
    }
    static String title (const song::State& s, int i, int k) { const auto& c = s.tracks[(size_t) i].clips[(size_t) k]; const int t = (int) ((double) c.at / s.rate); return (isPositiveAndBelow (c.file, (int) s.files.size()) ? s.files[(size_t) c.file].title : String ("Clip")) + " at " + String (t / 60) + ":" + String (t % 60).paddedLeft ('0', 2); }
    void take (int track, int clip) { track_ = track; clipIndex_ = clip; made_ = {}; const auto& s = o_.rig.studio().state(); clipName_ = title (s, track, clip); clipWas_ = s.tracks[(size_t) track].clips[(size_t) clip]; place(); draw(); }
    bool there() { auto* t = o_.rig.studioIfAny(); if (t == nullptr || ! t->isOpen() || track_ < 0) return false; const auto& c = t->state().tracks[(size_t) track_].clips; if (isPositiveAndBelow (clipIndex_, (int) c.size()) && c[(size_t) clipIndex_] == clipWas_) return true; for (int k = 0; k < (int) c.size(); ++k) if (c[(size_t) k] == clipWas_) { clipIndex_ = k; return true; } return false; }
    void render()
    {
        if (job_.valid()) return; if (! there()) { track_ = -1; place(); say ("This clip is no longer there. Choose it again"); return; } swell_ = std::make_shared<SwellJob>(); String why; if (! swell_->take (o_.rig.studio(), track_, clipIndex_, settings(), why)) { say (why); return; } stop_ = false;
        job_ = std::async (std::launch::async, [this, j = swell_] { String w; const bool ok = j->render (w, [this] (float) { return ! stop_.load(); }); why_ = w; return ok; }); place();
    }
    void finish (SwellRoom room)
    {
        String why; if (swell_ == nullptr) return; if (! swell_->put (o_.rig.studio(), room, made_, why)) { made_ = {}; swell_.reset(); place(); say (why); return; } if (made_.track < 0) { place(); return; }      // it asks first: the two keys at the foot
        const auto& t = o_.rig.studio().state().tracks[(size_t) made_.track]; const bool pushed = made_.pushed > 0; if (pushed) { for (int k = 0; k < (int) o_.rig.studio().state().tracks[(size_t) track_].clips.size(); ++k) { auto c = o_.rig.studio().state().tracks[(size_t) track_].clips[(size_t) k]; auto w = clipWas_; w.at += made_.pushed; if (c == w) { clipWas_ = c; clipIndex_ = k; break; } } clipName_ = title (o_.rig.studio().state(), track_, clipIndex_); }
        o_.message ("The swell is on track " + String (made_.track + 1) + ", " + t.name + (pushed ? ". The song begins later now" : ""), "Undo", [safe = Component::SafePointer<ReversePanel> (this)] { if (safe == nullptr) return; if (auto* s = safe->o_.rig.studioIfAny()) s->undo(); safe->say ("Taken back"); }); made_ = {}; swell_.reset(); place();
    }

    // --- the picture ------------------------------------------------------------------------
    void draw()
    {
        if (way_ == before)
        {
            if (! there()) { course_ = {}; repaint(); picture_.ask ([] (const std::function<bool()>&) { return Course {}; }); return; } auto job = std::make_shared<SwellJob>(); String why; if (! job->take (o_.rig.studio(), track_, clipIndex_, settings(), why)) { say (why); return; }
            picture_.ask ([job] (const std::function<bool()>& stop) { Course c; String w; if (! job->render (w, [&] (float) { return ! stop(); })) return c; const auto& m = job->made(); const auto [x, rate] = job->sound(); const auto lead = (size_t) m.lead, more = (size_t) jmin ((double) (x->getNumSamples() - m.hit), jmax (0.6, 0.4 * (double) lead / rate) * rate); std::vector<float> a (lead + more, 0.0f), b (a.size(), 0.0f), p (a.size(), 0.0f), q (a.size(), 0.0f);
                for (size_t i = 0; i < jmin (a.size(), m.left.size()); ++i) { a[i] = m.left[i]; b[i] = m.right[i]; } for (size_t i = 0; i < more; ++i) { p[lead + i] = x->getSample (0, (int) (m.hit + (int64) i)); q[lead + i] = x->getSample (1, (int) (m.hit + (int64) i)); } c.length = (double) a.size() / rate; c.zero = (double) lead / rate; c.swell = levels (a, b, 1.0); c.note = levels (p, q, 1.0); read (c); return c; }); return;
        }
        const auto* d = def(); if (d == nullptr || values_.empty()) return; auto x = values_; const auto& v = voices()[(size_t) voice_]; double wet = 1.0, dry = 1.0; const double mix = 0.01 * mixNow(); wet = jmin (1.0, 2.0 * mix); dry = jmin (1.0, 2.0 - 2.0 * mix);
        const auto put = [&] (const char* id, float value) { if (const int p = indexOf (d->info, id); p >= 0) x[(size_t) p] = value; };
        // The swell alone: fully wet, and of a Low Anchor only what goes through the reverse.
        if (splitMix()) { put ("dry", 0.0f); put ("level", 0.0f); } else put (v.mix, 100.0f); if (d->info.id == "delay.backroom") { put ("dry", 0.0f); wet = mix; dry = 0.01 * values_[(size_t) indexOf (d->info, "dry")]; } if (d->info.id == "reverb.flip-anchor" && x[(size_t) indexOf (d->info, "anchor")] > 0.5f) { put ("anchor", 0.0f); put ("lowcut", x[(size_t) indexOf (d->info, "cross")]); }
        std::vector<Played> chain { { d, x } }; if (*v.behind != 0) if (const auto* b = o_.def (v.behind)) { std::vector<float> y; for (const auto& p : b->info.params) y.push_back (p.def); for (const auto& [id, value] : v.behindSet) if (const int p = indexOf (b->info, id); p >= 0) y[(size_t) p] = value; put (v.mix, values_[(size_t) param (2)]); chain[0].values = x; chain.push_back ({ b, y }); wet = 1.0; }
        const int t = param (0); double long_ = 0.6; if (t >= 0) { const auto& s = specs()[(size_t) t]; long_ = s.unit == Unit::seconds ? values_[(size_t) t] : s.unit == Unit::milliseconds ? 0.001 * values_[(size_t) t] : 0.9; if (syncAt() >= 0 && values_[(size_t) syncAt()] > 0.5f) for (int i = 1; i < 5; ++i) if (roundToInt (values_[(size_t) syncAt()]) == kSync[i]) long_ = kNotes[i] * 60.0 / bpm_; }
        const bool turned = way_ == flip || roundToInt (d->info.id == "reverb.flip-anchor" ? values_[(size_t) indexOf (d->info, "shape")] : 1.0f) == 0;
        const double seconds = *v.behind != 0 ? 3.6 : jlimit (1.0, 5.0, (turned ? 2.9 : 1.9) * long_ + 0.35);
        second_ = pair_.getToggleState() ? jlimit (0.12, 0.6 * seconds, 0.7 * long_) : 0.0; picture_.ask ([chain, i = instrument_, fall = turned ? jlimit (1.2, 4.5, 2.0 / long_) : 4.5, wet, dry, seconds, second = second_, bpm = bpm_] (const std::function<bool()>& stop) { return live (chain, i, fall, wet, dry, seconds, second, bpm, stop); });
    }
    void paintCurve (Graphics& g)
    {
        const auto card = curve_; if (card.isEmpty()) return; const auto& c = course_; auto in = card.reduced (18.0f, 14.0f); const auto plot = in.withTrimmedTop (58.0f).withTrimmedBottom (twin() ? jmin (150.0f, in.getHeight() * 0.42f) + 26.0f : 24.0f); const auto xOf = [&] (double seconds) { return plot.getX() + plot.getWidth() * (float) ((seconds + c.zero) / c.length); };
        // One light, where the swell is loudest.
        const float heart = c.ok && c.top > -90.0 ? jlimit (card.getX() + 60.0f, card.getRight() - 60.0f, xOf (c.top)) : card.getX() + card.getWidth() * 0.7f; light::surface (g, card, theme::panelRadius, light::Hue::teal, { heart - card.getX(), plot.getBottom() - card.getY(), card.getWidth() * 0.34f, card.getHeight() * 0.5f, c.ok ? 0.40f : 0.18f }, false);
        auto head = in.removeFromTop (44.0f); const auto number = [&] (const char* what, double seconds, float w) { auto a = head.removeFromLeft (w); theme::write (g, what, a.removeFromTop (17.0f), theme::caption(), theme::dim); const bool ms = std::abs (seconds) < 0.9995; const String t = ! c.ok ? "" : ms ? String (roundToInt (seconds * 1000.0)) : String (seconds, 2); if (t.isEmpty()) return; const float dw = light::dotsWidth (t, 18.0f); light::dots (g, t, a.withHeight (20.0f).withTrimmedTop (1.0f).withWidth (dw + 2.0f), theme::ink); theme::write (g, ms ? "ms" : "s", a.withTrimmedLeft (dw + 7.0f).withHeight (24.0f), theme::caption(), theme::dim); };
        if (way_ != before) head.removeFromRight (112.0f); const float third = jmin (150.0f, head.getWidth() / 3.0f); if (way_ == before) { number ("Grows for", c.zero, third); if (c.ok) number ("Loudest before the hit", jmax (0.0, -c.top), third + 30.0f); } else { number ("First sound after", jmax (0.0, c.first), third); number ("Loudest after", c.top, third); if (c.gone > 0.0) number ("Gone after", c.gone, third); }
        if (c.swell.empty() || c.note.empty() || ! c.ok) { theme::write (g, way_ == before ? "Choose a clip of the studio. It stays as it is" : picture_.busy() ? "" : "Nothing comes out with these settings", plot, theme::body(), theme::dim, Justification::centred); }
        else
        {
            const int n = jmax (10, (int) (plot.getWidth() / 5.0f)); for (int i = 0; i < n; ++i) { const auto k = (size_t) (i * kSteps / n); const float x = plot.getX() + (float) i * plot.getWidth() / (float) n; const auto bar = [&] (float v, Colour col) { const float h = v * plot.getHeight(); if (h < 1.0f) return; g.setColour (col); g.fillRoundedRectangle (x, plot.getBottom() - h, 2.4f, h, 1.2f); }; const float a = c.note[k], b = c.swell[k]; bar (jmax (0.012f, a), Colours::white.withAlpha (0.30f)); bar (b, theme::ink); }
            // Beats of the rig under it, from the note on.
            const double beat = 60.0 / jmax (20.0, bpm_); g.setColour (Colours::white.withAlpha (0.45f)); const auto mark = [&] (double t, const String& s) { const float x = xOf (t); g.fillRect (x, plot.getBottom() + 4.0f, 1.5f, 5.0f); theme::write (g, s, { x - 30.0f, plot.getBottom() + 9.0f, 60.0f, 14.0f }, theme::caption(), theme::dim, Justification::centred); g.setColour (Colours::white.withAlpha (0.45f)); };
            if (way_ == before) mark (0.0, "Hit"); else { mark (0.0, "Note"); if (second_ > 0.0) mark (second_, "2nd"); const double step = c.length > 9.0 * beat ? 4.0 : c.length > 4.5 * beat ? 2.0 : 1.0; for (double k = step; k * beat < c.length - 0.12; k += step) if (second_ <= 0.0 || std::abs (k * beat - second_) > 0.07 * c.length) mark (k * beat, String (roundToInt (k)) + (k == step ? (step > 1.0 ? " beats" : " beat") : "")); }
        }
        if (twin()) paintTwin (g, card.reduced (18.0f, 14.0f).removeFromBottom (jmin (150.0f, (card.getHeight() - 28.0f) * 0.42f)));
    }
    // Twin Reversal: what stands behind what, and how much of each comes back.
    bool twin() const { const auto* d = def(); return d != nullptr && d->info.id == "reverb.twin-reversal" && ! two_ && ! low_; }
    void paintTwin (Graphics& g, Rectangle<float> a) const
    {
        const auto& i = def()->info; const auto at = [&] (const char* id) { return values_[(size_t) indexOf (i, id)]; }; const int program = jlimit (0, 4, roundToInt (at ("program"))); const float feedback = 0.01f * at ("feedback"), regen = 0.01f * at ("regen");
        struct Stage { const char* name; const char* does; }; static const Stage stage[5][2] { { { "1 Echo", "reads backward" }, { "2 Reverb", "reads backward" } }, { { "1 Echo", "reads backward" }, { "2 Reverb", "climbs an octave each time round" } }, { { "1 Echo", "reads backward" }, { "2 Reverb", "sinks an octave each time round" } }, { { "1 Reverb", "reads backward" }, { "2 Reverb", "runs forward" } }, { { "1 Echo", "its pitch steps up" }, { "2 Echo", "its pitch steps down" } } };
        const float w = (a.getWidth() - 96.0f) * 0.5f, h = jmin (54.0f, a.getHeight() * 0.42f), y = a.getBottom() - h - 4.0f; const std::array<Rectangle<float>, 2> box { Rectangle<float> (a.getX() + 32.0f, y, w, h), Rectangle<float> (a.getX() + 64.0f + w, y, w, h) }; const PathStrokeType pen (1.8f, PathStrokeType::curved, PathStrokeType::rounded);
        const auto arrow = [&] (Point<float> p, Point<float> q, float alpha) { Path x; x.startNewSubPath (p); x.lineTo (q); x.startNewSubPath (q.x - 5.0f, q.y - 4.0f); x.lineTo (q); x.lineTo (q.x - 5.0f, q.y + 4.0f); g.setColour (theme::ink.withAlpha (alpha)); g.strokePath (x, pen); };
        for (int k = 0; k < 2; ++k) { theme::fill (g, box[(size_t) k], theme::fieldRadius, Colours::black.withAlpha (0.55f)); theme::ring (g, box[(size_t) k], theme::fieldRadius, theme::ink.withAlpha (0.8f), 1.4f); auto t = box[(size_t) k].reduced (12.0f, 5.0f); theme::write (g, stage[program][k].name, t.removeFromTop (t.getHeight() * 0.5f), theme::bodyStrong(), theme::ink); g.setFont (theme::caption()); g.setColour (theme::dim); g.drawFittedText (stage[program][k].does, t.toNearestInt(), Justification::centredLeft, 1, 0.8f); }
        const float mid = y + h * 0.5f; arrow ({ a.getX() + 2.0f, mid }, { box[0].getX() - 4.0f, mid }, 0.8f); arrow ({ box[0].getRight() + 4.0f, mid }, { box[1].getX() - 4.0f, mid }, 0.8f); arrow ({ box[1].getRight() + 4.0f, mid }, { a.getRight() - 2.0f, mid }, 0.8f);
        // A way back goes over its machine: the brighter and thicker, the more comes back. In Reversed Cloud both go round the first, an octave below and one above.
        const auto back = [&] (const Rectangle<float>& b, float amount, const String& s, float from, float to) { const float top = y - 26.0f, x0 = b.getX() + b.getWidth() * to, x1 = b.getX() + b.getWidth() * from; Path p; p.startNewSubPath (x1, y - 3.0f); p.lineTo (x1, top + 8.0f); p.quadraticTo (x1, top, x1 - 8.0f, top); p.lineTo (x0 + 8.0f, top); p.quadraticTo (x0, top, x0, top + 8.0f); p.lineTo (x0, y - 4.0f); p.startNewSubPath (x0 - 4.0f, y - 9.0f); p.lineTo (x0, y - 4.0f); p.lineTo (x0 + 4.0f, y - 9.0f); g.setColour (theme::ink.withAlpha (0.22f + 0.75f * amount)); g.strokePath (p, PathStrokeType (1.0f + 3.0f * amount, PathStrokeType::curved, PathStrokeType::rounded)); theme::write (g, s, { x0 - 20.0f, top - 18.0f, x1 - x0 + 40.0f, 15.0f }, theme::caption(), theme::ink, Justification::centred); };
        const auto part = [] (const char* n, float v) { return String (n) + " " + String (roundToInt (100.0f * v)) + "%"; };
        if (program == 3) { back (box[0], feedback, part ("Feedback, lower", feedback), 0.47f, 0.06f); back (box[0], regen, part ("Regen, higher", regen), 0.94f, 0.53f); } else { back (box[0], feedback, part ("Feedback", feedback), 0.88f, 0.12f); back (box[1], regen, part ("Regen", regen), 0.88f, 0.12f); }
    }

    String line() const
    {
        if (said_.isNotEmpty() && Time::getMillisecondCounter() - saidAt_ < 6000) return said_;
        if (way_ == before) { if (made_.missing > 0) return "It needs " + String ((double) made_.missing / o_.rig.studioIfAny()->state().rate, 1) + " s more than there is before the first bar"; return track_ < 0 ? "Takes a clip of the studio and puts the swell on a track of its own" : "The clip is not changed. One Undo takes the swell back"; }
        const auto& v = voices()[(size_t) voice_]; if (block_ == 0) return String (v.about) + ". Not in the rig yet"; const auto name = ui::text (def()->info.name); return name + (on_ ? " is in the rig" : " is in the rig, switched off") + (foot_.isNotEmpty() ? ", " + foot_ : String ("."));
    }
    void say (const String& s) { said_ = s; saidAt_ = Time::getMillisecondCounter(); repaint(); }

    RigEditor& o_; theme::Segments who_, times_; std::array<std::unique_ptr<Card>, 4> cards_; ComboBox sound_; TextButton quick_, pair_, put_, out_, pedal_, loop_, clip_, cut_, push_; std::array<Slider, 4> dials_; std::vector<std::unique_ptr<ParamControl>> rows_; std::vector<int> rowParams_;
    Way way_ = rise; int voice_ = 0, held_ = -1, instrument_ = 0, note_ = 0; double second_ = 0.0; static inline bool two_ = false; bool building_ = false, on_ = true, low_ = false; std::vector<float> values_, clipValues_; float level_ = 0.0f; std::map<int, std::pair<std::vector<float>, float>> kept_; std::array<int, 4> last_ { -1, -1, -1, -1 };
    mr::BlockId block_ = 0, behind_ = 0; uint64_t revision_ = 0; double bpm_ = 120.0; String foot_, said_; uint32 saidAt_ = 0; Rectangle<int> side_, bar_; Rectangle<float> curve_, state_;
    int track_ = -1, clipIndex_ = -1; song::Clip clipWas_; String clipName_, why_; std::shared_ptr<SwellJob> swell_; SwellPut made_; std::future<bool> job_; std::atomic<bool> stop_ { false };
    Course course_; int seen_ = 0; Worker picture_;
};
} // namespace

std::unique_ptr<Panel> makeReversePanel (RigEditor& o) { return std::make_unique<ReversePanel> (o); }

// For Tests/app/ReversePanelTest.cpp.
ReverseSeen reverseSeen (Panel& p) { auto& r = static_cast<ReversePanel&> (p); const auto& c = r.course(); return { r.voice(), r.block(), r.busy(), c.ok, c.first, c.top, c.gone, r.said() }; }
