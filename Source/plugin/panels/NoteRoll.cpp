#include "NoteRoll.h"
#include "../Theme.h"

#include <set>

using namespace juce;

namespace
{
using song::Frame;
constexpr float kTop = 44.0f, kKeys = 44.0f;
class NoteRoll : public Component
{
public:
    NoteRoll (Tracks& t, int track, std::function<void()> close, std::function<void()> changed) : t_ (t), track_ (track), changed_ (std::move (changed))
    {
        setWantsKeyboardFocus (true); setTitle ("Notes"); const auto add = [this] (TextButton& b, const char* text, const char* tip, std::function<void()> fn) { b.setButtonText (text); b.setTooltip (tip); b.onClick = std::move (fn); b.setMouseClickGrabsKeyboardFocus (false); b.setWantsKeyboardFocus (false); addAndMakeVisible (b); };
        add (close_, "Done", "Back to the tracks", std::move (close)); add (take_, "Takes", "Which takes are heard, and which one is edited here", [this] { takes(); }); add (quantise_, "Quantize", "Move the chosen notes, or all, toward the grid", [this] { edit ([this] (song::NoteTake& k) { song::quantise (k, { chosen_.begin(), chosen_.end() }, grid(), share_); }); chosen_.clear(); });
        add (share_b, "100 %", "How far notes move toward the grid", [this] { share_ = share_ > 0.9f ? 0.25f : share_ + 0.25f; share_b.setButtonText (String (roundToInt (share_ * 100.0f)) + " %"); }); add (grid_, "1/16", "The grid", [this] { div_ = div_ == 1 ? 2 : div_ == 2 ? 4 : div_ == 4 ? 8 : 1; grid_.setButtonText ("1/" + String (div_ * 4)); repaint(); }); add (undo_, "Undo", "Take back the last step", [this] { if (t_.canUndo()) t_.undo(); after(); }); fit();
    }
    void resized() override { int x = 0; for (auto* b : { &close_, &take_, &quantise_, &share_b, &grid_, &undo_ }) { b->setBounds (x, 4, 84, 34); x += 90; } }
    void paint (Graphics& g) override
    {
        g.fillAll (Colours::black); if (part() == nullptr) return; const float h = rowHeight(); const auto area = Rectangle<float> (kKeys, kTop, (float) getWidth() - kKeys, (float) getHeight() - kTop); g.saveState(); g.reduceClipRegion (Rectangle<float> (0.0f, kTop, (float) getWidth(), area.getHeight()).toNearestInt());
        for (int k = low_; k < low_ + kRows; ++k) { const float y = yOf (k); if ((k % 12 == 1 || k % 12 == 3 || k % 12 == 6 || k % 12 == 8 || k % 12 == 10)) { g.setColour (Colours::white.withAlpha (0.045f)); g.fillRect (kKeys, y, area.getWidth(), h); } if (k % 12 == 0) theme::write (g, "C" + String (k / 12 - 1), { 6.0f, y, kKeys - 8.0f, h }, theme::caption(), theme::dim); }
        const double each = grid(); for (Frame i = (Frame) std::ceil ((double) left_ / each); ; ++i) { const float x = xOf ((Frame) ((double) i * each)); if (x > (float) getWidth()) break; const bool bar = i % (div_ * t_.state().beats) == 0; if (! bar && each / each_ < 6.0) continue; g.setColour (Colours::white.withAlpha (bar ? 0.22f : i % div_ == 0 ? 0.11f : 0.05f)); g.fillRect (x, kTop, 1.0f, area.getHeight()); }
        const auto& p = *part(); for (int k = 0; k < (int) p.takes.size(); ++k) if (p.takes[(size_t) k].on || k == take()) for (int i = 0; i < (int) p.takes[(size_t) k].notes.size(); ++i)
        {
            const auto& n = p.takes[(size_t) k].notes[(size_t) i]; const auto b = box (n); if (b.getRight() < kKeys || b.getX() > (float) getWidth()) continue; const bool mine = k == take(), on = mine && chosen_.count (i) > 0; theme::fill (g, b, jmin (4.0f, h * 0.4f), Colours::white.withAlpha (on ? 1.0f : mine ? 0.25f + 0.5f * n.strength : 0.12f)); if (on && b.getWidth() > 30.0f) theme::write (g, String (roundToInt (n.strength * 127.0f)), b.reduced (5.0f, 0.0f), theme::caption(), Colours::black);
        }
        g.setColour (Colours::white); if (const float x = xOf (t_.position()); x >= kKeys) g.fillRect (x, kTop, 1.5f, area.getHeight()); g.restoreState();
        if (p.takes.empty()) theme::write (g, "Double-click to add a note, or record some", area, theme::body(), theme::dim, Justification::centred);
    }
    void mouseDown (const MouseEvent& e) override
    {
        grabKeyboardFocus(); began_ = false; hit_ = at (e.position); if (locked() || hit_ < 0) { if (! e.mods.isShiftDown()) chosen_.clear(); repaint(); return; }
        if (! chosen_.count (hit_)) { if (! e.mods.isShiftDown()) chosen_.clear(); chosen_.insert (hit_); } before_ = part()->takes[(size_t) take()]; const auto b = box (before_.notes[(size_t) hit_]); tail_ = e.position.x > b.getRight() - jmin (8.0f, b.getWidth() * 0.35f); repaint();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (hit_ < 0 || locked() || (! began_ && e.getDistanceFromDragStart() < 3)) return; const auto& one = before_.notes[(size_t) hit_]; const bool loud = e.mods.isCommandDown(); Frame by = (Frame) ((double) e.getDistanceFromDragStartX() * each_); if (! e.mods.isAltDown()) { const auto edge = tail_ ? one.end() : one.at; by = (Frame) std::llround (std::round ((double) (edge + by) / grid()) * grid()) - edge; } const int up = tail_ || loud ? 0 : -roundToInt ((float) e.getDistanceFromDragStartY() / rowHeight());
        for (const int i : chosen_) by = jmax (by, tail_ ? 32 - before_.notes[(size_t) i].length : -before_.notes[(size_t) i].at);
        edit ([&] (song::NoteTake& k) { k = before_; for (const int i : chosen_) { auto& n = k.notes[(size_t) i]; if (loud) n.strength = jlimit (0.01f, 1.0f, n.strength - (float) e.getDistanceFromDragStartY() / 150.0f); else if (tail_) n.length += by; else { n.at += by; n.note = jlimit (0, 127, n.note + up); } } }, began_, false); began_ = true;
    }
    void mouseUp (const MouseEvent&) override { if (began_) { edit ([] (song::NoteTake& k) { song::sort (k); }, true); chosen_.clear(); after(); } hit_ = -1; began_ = false; }
    void mouseDoubleClick (const MouseEvent& e) override
    {
        if (locked() || e.position.y < kTop || e.position.x < kKeys) return; if (at (e.position) >= 0) { remove(); return; } song::Note n; n.at = jmax ((Frame) 0, (Frame) (std::floor ((double) frameAt (e.position.x) / grid()) * grid())); n.length = (Frame) grid(); n.note = jlimit (0, 127, low_ + kRows - 1 - (int) ((e.position.y - kTop) / rowHeight()));
        chosen_.clear(); if (part()->takes.empty()) t_.edit ([this] (song::State& s) { s.tracks[(size_t) track_].notes.takes.push_back ({ "Take 1", true, {}, {} }); }); edit ([n] (song::NoteTake& k) { k.notes.push_back (n); song::sort (k); });
    }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { if (e.mods.isCommandDown()) each_ = jlimit (4.0, 4000.0, each_ * (w.deltaY > 0 ? 0.8 : 1.25)); else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY)) left_ = jmax ((Frame) 0, left_ - (Frame) ((w.deltaX + w.deltaY) * 420.0 * each_)); else low_ = jlimit (0, 128 - kRows, low_ + (w.deltaY > 0 ? 2 : -2)); repaint(); }
    bool keyPressed (const KeyPress& k) override
    {
        if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { remove(); return true; } if (k == KeyPress ('a', ModifierKeys::commandModifier, 0)) { if (part() != nullptr && ! part()->takes.empty()) for (int i = 0; i < (int) part()->takes[(size_t) take()].notes.size(); ++i) chosen_.insert (i); repaint(); return true; }
        if (k == KeyPress ('z', ModifierKeys::commandModifier, 0)) { if (t_.canUndo()) t_.undo(); after(); return true; } if (k == KeyPress ('y', ModifierKeys::commandModifier, 0)) { if (t_.canRedo()) t_.redo(); after(); return true; } return false;
    }
private:
    static constexpr int kRows = 36;
    const song::NotePart* part() const { return t_.isOpen() ? &t_.state().tracks[(size_t) track_].notes : nullptr; }
    int take() const { const auto n = part() != nullptr ? (int) part()->takes.size() : 0; if (isPositiveAndBelow (take_n, n)) return take_n; for (int i = n; --i >= 0;) if (part()->takes[(size_t) i].on) return i; return n - 1; }
    bool locked() const { return part() == nullptr || part()->frozen || t_.recording(); }
    double grid() const { return t_.state().rate * 60.0 / t_.state().bpm / (double) div_; } float rowHeight() const { return ((float) getHeight() - kTop) / (float) kRows; }
    float xOf (Frame f) const { return kKeys + (float) ((double) (f - left_) / each_); } Frame frameAt (float x) const { return left_ + (Frame) ((double) (x - kKeys) * each_); } float yOf (int note) const { return kTop + (float) (low_ + kRows - 1 - note) * rowHeight(); }
    Rectangle<float> box (const song::Note& n) const { return { xOf (n.at), yOf (n.note) + 0.5f, jmax (3.0f, (float) ((double) n.length / each_)), rowHeight() - 1.0f }; }
    int at (Point<float> p) const { if (part() == nullptr || part()->takes.empty() || p.y < kTop) return -1; const auto& all = part()->takes[(size_t) take()].notes; for (int i = (int) all.size(); --i >= 0;) if (box (all[(size_t) i]).contains (p)) return i; return -1; }
    void edit (const std::function<void (song::NoteTake&)>& fn, bool join = false, bool tell = true) { if (locked() || part()->takes.empty()) return; const int k = take(); t_.edit ([&] (song::State& s) { fn (s.tracks[(size_t) track_].notes.takes[(size_t) k]); }, join); if (tell && changed_) changed_(); repaint(); }
    void after() { chosen_.clear(); if (changed_) changed_(); repaint(); }
    void remove() { if (chosen_.empty()) return; edit ([this] (song::NoteTake& k) { for (auto i = chosen_.rbegin(); i != chosen_.rend(); ++i) if (*i < (int) k.notes.size()) k.notes.erase (k.notes.begin() + *i); }); after(); }
    void fit() { if (part() == nullptr || part()->takes.empty() || part()->takes[(size_t) take()].notes.empty()) return; int a = 127, b = 0; const auto& n = part()->takes[(size_t) take()].notes; for (const auto& x : n) { a = jmin (a, x.note); b = jmax (b, x.note); } low_ = jlimit (0, 128 - kRows, (a + b) / 2 - kRows / 2); left_ = jmax ((Frame) 0, n.front().at - (Frame) grid()); }
    void takes()
    {
        if (part() == nullptr) return; PopupMenu m; const int n = (int) part()->takes.size(); for (int i = 0; i < n; ++i) m.addItem (10 + i, "Edit " + part()->takes[(size_t) i].name, true, i == take()); m.addSeparator(); for (int i = 0; i < n; ++i) m.addItem (1000 + i, "Hear " + part()->takes[(size_t) i].name, true, part()->takes[(size_t) i].on); m.addSeparator(); m.addItem (1, "Record new takes over the ones that are heard", true, part()->layers);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (take_), [safe = SafePointer<NoteRoll> (this)] (int r) { if (safe == nullptr || r == 0) return; auto& x = *safe; if (r >= 1000 || r == 1) x.t_.edit ([&] (song::State& s) { auto& p = s.tracks[(size_t) x.track_].notes; if (r == 1) p.layers = ! p.layers; else if (r - 1000 < (int) p.takes.size()) p.takes[(size_t) (r - 1000)].on = ! p.takes[(size_t) (r - 1000)].on; }); else x.take_n = r - 10; x.after(); });
    }
    Tracks& t_; int track_, low_ = 42, div_ = 4, hit_ = -1, take_n = -1; std::function<void()> changed_; double each_ = 240.0; Frame left_ = 0; float share_ = 1.0f; bool tail_ = false, began_ = false; std::set<int> chosen_; song::NoteTake before_; TextButton close_, take_, quantise_, share_b, grid_, undo_;
};
}
std::unique_ptr<Component> makeNoteRoll (Tracks& t, int track, std::function<void()> close, std::function<void()> changed) { return std::make_unique<NoteRoll> (t, track, std::move (close), std::move (changed)); }
