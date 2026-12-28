#include "SceneBar.h"

using namespace juce;
namespace
{
constexpr float kGap = 3.0f, kPlus = 36.0f, kLeast = 40.0f, kMost = 140.0f;
float widthOf (const Font& f, const String& s) { return GlyphArrangement::getStringWidth (f, s); }
Font small() { return theme::font (12.0f); }
}

SceneBar::SceneBar() { setTitle ("Scenes"); setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); lay(); }

void SceneBar::set (const mr::RigState& s)
{
    std::array<Scene, mr::kNumScenes> now; bool any = ! s.blocks.empty();
    for (int i = 0; i < mr::kNumScenes; ++i)
    {
        const auto& x = s.scenes[(size_t) i]; now[(size_t) i].there = ! x.entries.empty(); if (! x.entries.empty() && ! x.name.empty() && x.name != "Scene " + std::to_string (i + 1)) now[(size_t) i].name = String::fromUTF8 (x.name.c_str());
    }
    if (now == scenes_ && s.activeScene == active_ && any == any_) return; const bool same = now == scenes_; scenes_ = now; active_ = s.activeScene; any_ = any; lay(); if (! same && ! isShowing()) tile_ = {}; repaint();
}
void SceneBar::setAltered (bool a) { if (a != altered_) { altered_ = a; repaint(); } }

// Every scene with its name; when that is too much only the active one keeps it, and at last they share what there is.
void SceneBar::lay()
{
    const auto* edited = field_ != nullptr && isPositiveAndBelow (writes_, mr::kNumScenes) ? &scenes_[(size_t) writes_] : nullptr; parts_.clear(); float full = 0.0f; int free = 0;
    for (int i = 0; i < mr::kNumScenes; ++i)
    {
        const auto& s = scenes_[(size_t) i]; if (! s.there) { ++free; continue; } Part p; p.scene = i; p.bare = jmax (kLeast, widthOf (small(), String (i + 1)) + 26.0f); p.full = s.name.isEmpty() ? p.bare : jlimit (kLeast, kMost, widthOf (small(), String (i + 1)) + 6.0f + widthOf (theme::bodyStrong(), s.name) + 26.0f); if (&s == edited) p.full = kMost; full += p.full; parts_.push_back (p);
    }
    const float plus = free == 0 ? 0.0f : parts_.empty() ? 90.0f : kPlus, room = (float) most_ - 2.0f * kGap - plus; const bool all = full <= room; float sum = 0.0f;
    for (auto& p : parts_) { p.named = scenes_[(size_t) p.scene].name.isNotEmpty() && (all || p.scene == active_ || p.scene == writes_); p.area.setWidth (p.named ? p.full : p.bare); sum += p.area.getWidth(); }
    // Room that is left goes to the names of the neighbours, from the left, as long as whole ones fit.
    if (! all) for (auto& p : parts_) if (! p.named && scenes_[(size_t) p.scene].name.isNotEmpty() && sum + p.full - p.bare <= room) { sum += p.full - p.bare; p.named = true; p.area.setWidth (p.full); }
    if (sum > room) for (auto& p : parts_) p.area.setWidth (p.area.getWidth() * room / sum);
    if (free > 0) { Part p; p.area.setWidth (plus); parts_.push_back (p); }
    float x = kGap; for (auto& p : parts_) { p.area = { x, kGap, p.area.getWidth(), jmax (1.0f, (float) getHeight() - 2.0f * kGap) }; x += p.area.getWidth(); }
    cursor_ = jlimit (0, jmax (0, (int) parts_.size() - 1), cursor_); if (field_ != nullptr) { const int at = partOf (writes_); if (at >= 0) field_->setBounds (parts_[(size_t) at].area.reduced (4.0f, 3.0f).toNearestInt()); }
}
int SceneBar::wants (int most) { if (most != most_) { most_ = most; lay(); } return parts_.empty() ? 0 : (int) std::ceil (parts_.back().area.getRight() + kGap); }
void SceneBar::resized() { lay(); tile_ = {}; }
int SceneBar::partOf (int scene) const { for (int i = 0; i < (int) parts_.size(); ++i) if (parts_[(size_t) i].scene == scene) return i; return -1; }
int SceneBar::at (Point<float> p) const { for (int i = 0; i < (int) parts_.size(); ++i) if (parts_[(size_t) i].area.withY (0.0f).withHeight ((float) getHeight()).contains (p)) return i; return -1; }
Rectangle<int> SceneBar::spotOf (int scene) const { const int i = partOf (scene); return i < 0 ? Rectangle<int>() : parts_[(size_t) i].area.toNearestInt(); }

String SceneBar::getTooltip()
{
    const int i = over_ >= 0 ? over_ : cursor_; if (! isPositiveAndBelow (i, (int) parts_.size())) return {}; const int s = parts_[(size_t) i].scene; if (s < 0) { int next = 0; while (next < mr::kNumScenes - 1 && scenes_[(size_t) next].there) ++next; return "Keep this sound as scene " + String (next + 1); }
    const auto name = scenes_[(size_t) s].name.isEmpty() ? "Scene " + String (s + 1) : scenes_[(size_t) s].name; return name + ", key " + String (s + 1) + (s == active_ && altered_ ? ". Changed since it was saved. Click to go back to it, Shift-click to save the change" : ". Shift-click saves the present sound here. Right-click to rename or delete");
}

void SceneBar::slide()
{
    const int i = scenes_[(size_t) jlimit (0, mr::kNumScenes - 1, active_)].there ? partOf (active_) : -1; if (i < 0) return; const auto to = parts_[(size_t) i].area; if (tile_ == to) return;
    if (tile_.isEmpty() || theme::still) tile_ = to; else { tile_ = { tile_.getX() + (to.getX() - tile_.getX()) * 0.24f, to.getY(), tile_.getWidth() + (to.getWidth() - tile_.getWidth()) * 0.24f, to.getHeight() }; if (std::abs (tile_.getX() - to.getX()) < 0.3f && std::abs (tile_.getWidth() - to.getWidth()) < 0.3f) tile_ = to; } repaint();
}

void SceneBar::paint (Graphics& g)
{
    using namespace theme; const auto all = getLocalBounds().toFloat(); const float r = jmin (20.0f, all.getHeight() * 0.5f); fill (g, all, r, Colours::white.withAlpha (0.09f)); edged (g, all, r);
    const bool lit = scenes_[(size_t) jlimit (0, mr::kNumScenes - 1, active_)].there; if (lit) fill (g, tile_.isEmpty() && partOf (active_) >= 0 ? parts_[(size_t) partOf (active_)].area : tile_, r - kGap, ink);
    for (int i = 0; i < (int) parts_.size(); ++i)
    {
        const auto& p = parts_[(size_t) i]; if (p.scene >= 0 && p.scene == writes_ && field_ != nullptr) continue; const bool here = p.scene >= 0 && p.scene == active_, over = i == over_; const auto a = p.area;
        if (p.scene < 0)
        {
            const auto c = over ? ink : any_ ? dim : faint; const bool alone = parts_.size() == 1; const auto at = alone ? Point<float> (a.getX() + 20.0f, a.getCentreY()) : a.getCentre();
            g.setColour (c); g.fillRoundedRectangle (Rectangle<float> (12.0f, 1.8f).withCentre (at), 0.9f); g.fillRoundedRectangle (Rectangle<float> (1.8f, 12.0f).withCentre (at), 0.9f); if (alone) write (g, "Scene", a.withTrimmedLeft (34.0f), body(), c);
        }
        else
        {
            const auto n = String (p.scene + 1); const auto number = here ? night : over ? ink : dim; if (! p.named) { write (g, n, a, here ? bodyStrong() : body(), number, Justification::centred); }
            else { const float w = widthOf (small(), n); write (g, n, a.withTrimmedLeft (12.0f).withWidth (w + 2.0f), small(), here ? night.withAlpha (0.62f) : faint); auto t = a.withTrimmedLeft (18.0f + w).withTrimmedRight (10.0f); g.setColour (number); g.setFont (here ? bodyStrong() : body()); g.drawFittedText (scenes_[(size_t) p.scene].name, t.toNearestInt(), Justification::centredLeft, 1, 0.8f); }
            if (here && altered_) { g.setColour (night); g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre ({ a.getRight() - 8.0f, a.getY() + 8.0f })); }
        }
        if (hasKeyboardFocus (false) && i == cursor_) keysHere (g, a, r - kGap, here);
    }
}

void SceneBar::mouseMove (const MouseEvent& e) { if (const int i = at (e.position); i != over_) { over_ = i; repaint(); } }
void SceneBar::mouseDown (const MouseEvent& e)
{
    if (field_ != nullptr) { finish (true); return; } const int i = at (e.position); if (i < 0) return; const int s = parts_[(size_t) i].scene; if (s >= 0 && e.mods.isPopupMenu()) { menu (s); return; } if (e.mods.isPopupMenu() || e.getNumberOfClicks() > 1) return; press (i);
}
void SceneBar::mouseDoubleClick (const MouseEvent& e) { if (const int i = at (e.position); i >= 0 && parts_[(size_t) i].scene >= 0) rename (parts_[(size_t) i].scene); }
void SceneBar::press (int i)
{
    if (! isPositiveAndBelow (i, (int) parts_.size())) return; const int s = parts_[(size_t) i].scene; if (s >= 0) { if (ModifierKeys::currentModifiers.isShiftDown()) { if (onStore) onStore (s); } else if (onPick) onPick (s); return; }
    if (const int made = onAdd != nullptr ? onAdd() : -1; made >= 0) rename (made);
}
void SceneBar::menu (int s)
{
    PopupMenu m; m.addItem (1, "Rename"); m.addItem (2, "Save this sound here"); m.addItem (3, "Copy to a new scene", spotOf (-1).getWidth() > 0); m.addSeparator(); m.addItem (4, "Delete");
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe = SafePointer<SceneBar> (this), s] (int r) { if (safe == nullptr || r == 0) return; if (r == 1) safe->rename (s); else if (r == 2 && safe->onStore) safe->onStore (s); else if (r == 3 && safe->onCopy) safe->onCopy (s); else if (r == 4 && safe->onDelete) safe->onDelete (s); });
}

void SceneBar::rename (int s)
{
    if (! isPositiveAndBelow (s, mr::kNumScenes) || ! scenes_[(size_t) s].there) return; finish (true); writes_ = s; field_ = std::make_unique<TextEditor>(); field_->setTitle ("Name of scene " + String (s + 1)); field_->setFont (theme::body()); field_->setInputRestrictions (24); field_->setSelectAllWhenFocused (true); field_->setIndents (8, 4);
    field_->setText (scenes_[(size_t) s].name.isEmpty() ? "Scene " + String (s + 1) : scenes_[(size_t) s].name, false); addAndMakeVisible (*field_); field_->onReturnKey = [this] { finish (true); }; field_->onEscapeKey = [this] { finish (false); }; field_->onFocusLost = [this] { finish (true); };
    lay(); if (auto* p = getParentComponent()) p->resized(); field_->grabKeyboardFocus(); field_->selectAll(); repaint();
}
void SceneBar::finish (bool keep)
{
    const std::shared_ptr<TextEditor> old (std::move (field_)); if (old == nullptr) return; const int s = std::exchange (writes_, -1); const auto t = old->getText().trim(); const bool keys = old->hasKeyboardFocus (true);
    // It may be calling this itself: it goes a moment later.
    old->setVisible (false); MessageManager::callAsync ([old] {}); if (keep && t.isNotEmpty() && t != scenes_[(size_t) s].name && onName) onName (s, t); lay(); if (auto* p = getParentComponent()) { p->resized(); if (keys && isShowing()) p->grabKeyboardFocus(); } repaint();
}

void SceneBar::focusGained (FocusChangeType) { cursor_ = jmax (0, partOf (active_)); repaint(); }
bool SceneBar::keyPressed (const KeyPress& k)
{
    const int last = (int) parts_.size() - 1; if (last < 0 || k.getModifiers().isCommandDown()) return false; if (k.isKeyCode (KeyPress::returnKey)) { press (cursor_); return true; } if (k.isKeyCode (KeyPress::F2Key)) { if (parts_[(size_t) cursor_].scene >= 0) rename (parts_[(size_t) cursor_].scene); return true; } if (k.getModifiers().isAnyModifierKeyDown()) return false;
    int to = cursor_; if (k.isKeyCode (KeyPress::leftKey)) --to; else if (k.isKeyCode (KeyPress::rightKey)) ++to; else if (k.isKeyCode (KeyPress::homeKey)) to = 0; else if (k.isKeyCode (KeyPress::endKey)) to = last; else return false; cursor_ = jlimit (0, last, to); repaint(); return true;
}
