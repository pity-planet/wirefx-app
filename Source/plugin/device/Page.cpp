#include "Page.h"
#include "Front.h"

#include "../../dsp/effects/synth/KeyMap.h"
#include "../../dsp/effects/synth/OwnWaves.h"

using namespace juce;

namespace device
{
Page::Page (Context c, StringArray parts) : DeviceView (std::move (c)), names_ (std::move (parts)), hue_ (Reaction::readsOf (ctx.info()).hue)
{
    skin.print = Colours::white; sheet_ = sheetOf (text (ctx.info().id)); if (sheet_ != nullptr) names_.insert (0, "Panel"); names_.add ("All dials"); tabs_.setItems (names_); tabs_.choose (0); tabs_.onPick = [this] (int i) { openTab (i); }; addAndMakeVisible (tabs_); keys_ = makeKeys (*this); addAndMakeVisible (*keys_); values_.resize (ctx.params().size()); setTitle (text (ctx.info().name));
    if (sheet_ != nullptr && ! sheet_->simple.empty()) { simple_ = views::simple (text (ctx.info().id)); view_ = std::make_unique<TextButton>(); view_->setMouseClickGrabsKeyboardFocus (false); view_->onClick = [this] { showSimple (! simple_); }; addChildComponent (*view_); }
}
void Page::showSimple (bool b) { if (sheet_ == nullptr || b == simple_) return; simple_ = b; views::setSimple (text (ctx.info().id), b); again(); }
Page::~Page() = default;
void Page::openTab (int i) { i = jlimit (0, names_.size() - 1, i); if (i == tab_) return; tab_ = i; tabs_.choose (i); again(); }

void Page::layout()
{
    if (first_) { first_ = false; data_ = ctx.data ? ctx.data() : std::string(); files_ = ctx.resource ? ctx.resource() : std::string(); read(); }
    fields_.clear(); words_.clear(); notes_.clear(); held_ = over_ = overWord_ = -1; lightAt = { -1.0f, -1.0f }; lightSize = 0.0f; everPlaced_ = true;
    for (int p = 0; p < (int) ctx.params().size(); ++p) { if (auto* k = DeviceView::dial (p)) k->setVisible (false); if (auto* k = key (p)) k->setVisible (false); }
    auto a = margin.subtractedFrom (getLocalBounds()).toFloat(); const bool low = a.getHeight() < 300.0f; head_ = a.removeFromTop (32.0f); a.removeFromTop (low ? 8.0f : 14.0f); spot = Rectangle<float> (42.0f, 24.0f).withPosition (head_.getRight() - 42.0f, head_.getY() + 4.0f).toNearestInt();
    const float each = names_.size() > 3 ? 92.0f : 104.0f, wide = jmin (each * (float) names_.size(), head_.getWidth() * 0.60f); // Left of the switch stand the two arrows to the next instrument, which the surface around the page puts there.
    tabs_.setBounds (Rectangle<float> (head_.getRight() - 138.0f - wide, head_.getY(), wide, 32.0f).toNearestInt());
    if (view_ != nullptr) { auto shown = names_; if (simple_) shown.set (0, "Simple"); tabs_.setItems (shown); view_->setVisible (begins()); view_->setButtonText (simple_ ? "Panel" : "Simple"); view_->setTooltip (simple_ ? "The whole panel of the machine" : "Only what is needed most, large"); view_->setBounds (tabs_.getX() - 12 - 76, tabs_.getY() + 1, 76, 30); }
    keys_->setVisible (! all() && a.getHeight() > 320.0f);      // in a small window the page itself needs the room; the card and the dock have keys
    if (keys_->isVisible()) { keys_->setBounds (a.removeFromBottom (low ? 44.0f : 58.0f).toNearestInt()); a.removeFromBottom (low ? 8.0f : 14.0f); }
    stage_ = a; if (front_ != nullptr) front_->setVisible (panel());
    if (panel()) { if (front_ == nullptr) { front_ = std::make_unique<Front> (*this, *sheet_); addAndMakeVisible (*front_); } front_->setBounds (a.toNearestInt()); front_->sync(); } else if (begins()) placeSimple (a); else if (all()) placeAll (a); else place (a);
}

// Every dial and every choice, in the order of the instrument, as large as there is room.
void Page::placeAll (Rectangle<float> a)
{
    std::vector<int> turned, chosen; for (int i = 0; i < (int) ctx.params().size(); ++i) (isDial (ctx.params()[(size_t) i]) ? turned : chosen).push_back (i);
    const int perRow = jmax (1, (int) (a.getWidth() / 136.0f)), rows = ((int) chosen.size() + perRow - 1) / perRow; const float tall = jlimit (38.0f, 50.0f, a.getHeight() * 0.36f / (float) jmax (1, rows)); auto top = a.removeFromTop (tall * (float) rows);
    for (int i = 0; i < (int) chosen.size(); ++i) { auto& k = selector (chosen[(size_t) i]); k.onDark = true; k.showName = true; k.setVisible (true); const float w = top.getWidth() / (float) perRow; k.setBounds (Rectangle<float> (top.getX() + w * (float) (i % perRow), top.getY() + tall * (float) (i / perRow), w - 10.0f, tall - 4.0f).toNearestInt()); }
    if (! chosen.empty()) a.removeFromTop (8.0f); const int n = (int) turned.size(); if (n == 0) return; int cols = 1; float best = 0.0f; for (int c = 1; c <= n; ++c) { const int q = (n + c - 1) / c; const float s = jmin (a.getWidth() / (float) c, a.getHeight() / (float) q / 1.2f, 92.0f); if (s > best) { best = s; cols = c; } }
    const float cw = a.getWidth() / (float) cols; for (int i = 0; i < n; ++i) { auto& k = knob (turned[(size_t) i]); k.real = false; k.setVisible (true); k.setBounds (Rectangle<float> (a.getX() + cw * (float) (i % cols), a.getY() + best * 1.2f * (float) (i / cols), cw, best * 1.2f).withSizeKeepingCentre (cw - 6.0f, best * 1.2f - 4.0f).toNearestInt()); }
}
// The simple view: what the panel's table names, in the look of the app and as large as there is room. Choices above, dials below.
void Page::placeSimple (Rectangle<float> a)
{
    std::vector<int> turned, chosen; for (const auto* p : sheet_->simple) if (const int i = id (p); i >= 0) (isDial (ctx.params()[(size_t) i]) ? turned : chosen).push_back (i); a.reduce (jmin (24.0f, a.getWidth() * 0.02f), 0.0f);
    if (! chosen.empty()) { const float tall = jlimit (46.0f, 60.0f, a.getHeight() * 0.20f), w = jmin (a.getWidth() / (float) chosen.size(), 340.0f); auto top = a.removeFromTop (tall).withSizeKeepingCentre (w * (float) chosen.size(), tall); a.removeFromTop (jmin (22.0f, a.getHeight() * 0.06f)); for (const int p : chosen) { auto& k = selector (p); k.onDark = true; k.showName = true; k.setVisible (true); k.setBounds (top.removeFromLeft (w).reduced (8.0f, 2.0f).toNearestInt()); } }
    const int n = (int) turned.size(); if (n == 0) return; int cols = 1; float best = 0.0f; for (int c = 1; c <= n; ++c) { const float s = jmin (a.getWidth() / (float) c, a.getHeight() / (float) ((n + c - 1) / c) / 1.2f, 168.0f); if (s > best) { best = s; cols = c; } } const int rows = (n + cols - 1) / cols; const float cw = jmin (a.getWidth() / (float) cols, best * 1.35f), tall = best * 1.2f, y0 = a.getCentreY() - tall * (float) rows * 0.5f;
    for (int i = 0; i < n; ++i) { const int row = i / cols, here = jmin (cols, n - row * cols); auto& k = knob (turned[(size_t) i]); k.real = false; k.setVisible (true); k.setBounds (Rectangle<float> (a.getCentreX() - cw * (float) here * 0.5f + cw * (float) (i % cols), y0 + tall * (float) row, cw, tall).reduced (3.0f, 2.0f).toNearestInt()); }
}
void Page::dial (const char* param, Rectangle<float> r) { const int p = id (param); if (p < 0) return; auto& k = knob (p); k.real = false; k.setVisible (true); k.setBounds (r.toNearestInt()); }
void Page::keys (const char* param, Rectangle<float> r, bool named) { const int p = id (param); if (p < 0) return; auto& k = selector (p); k.onDark = true; k.showName = named; k.setVisible (true); k.setBounds (r.toNearestInt()); }
void Page::dials (std::initializer_list<const char*> all, Rectangle<float> r, float most)
{
    const float cw = r.getWidth() / (float) all.size(), s = jmin (cw, r.getHeight() / 1.2f, most); float x = r.getX(); for (const auto* p : all) { dial (p, Rectangle<float> (x, r.getY(), cw, r.getHeight()).withSizeKeepingCentre (jmax (s, cw - 6.0f), jmin (r.getHeight(), s * 1.2f))); x += cw; }
}
bool Page::write (const std::string& data, bool drag) { if (! ctx.setData) return false; const auto why = ctx.setData (data, drag); if (why.isNotEmpty()) { if (ctx.tell) ctx.tell (why); return false; } data_ = data; read(); repaint(); return true; }
bool Page::files (const std::string& resource) { if (! ctx.setResource) return false; const auto why = ctx.setResource (resource); if (why.isNotEmpty() && ctx.tell) ctx.tell (why); files_ = ctx.resource ? ctx.resource() : resource; read(); again(); return why.isEmpty(); }
void Page::valuesChanged()
{
    const auto d = ctx.data ? ctx.data() : std::string(), f = ctx.resource ? ctx.resource() : std::string(); const bool other = d != data_ || f != files_; data_ = d; files_ = f; if (first_) return; if (other) { read(); if (held_ < 0 && ! taken_) again(); } if (panel() && front_ != nullptr) front_->sync(); repaint();
}

bool Page::animate (float dt)
{
    if (++frames_ % 3 == 0 && keys_->isVisible()) keys_->tick(); for (size_t i = 0; i < values_.size(); ++i) values_[i] = ctx.get ((int) i);
    const bool glows = reaction_.step (dt, ctx.info(), values_.data(), 0.0f, on() ? out() : 0.0f, std::numeric_limits<float>::quiet_NaN()); const auto to = lightAt.x < 0.0f ? Point<float> ((float) getWidth() - 40.0f, (float) getHeight() - 30.0f) : lightAt; if (light_.isOrigin()) light_ = to; const auto was = light_; light_ += (to - light_) * (1.0f - std::exp (-dt * 9.0f));
    if (panel() && front_ != nullptr) front_->tick (dt); return (everPlaced_ && own() && moves (dt)) || glows || was.getDistanceFrom (light_) > 0.2f;
}

void Page::paintLive (Graphics& g)
{
    if (light_.isOrigin() || ! isShowing()) light_ = lightAt.x < 0.0f ? Point<float> ((float) getWidth() - 40.0f, (float) getHeight() - 30.0f) : lightAt;
    // It never reaches the left edge, where it would be cut.
    const float size = lightSize > 0.0f ? lightSize : (float) getHeight() * 0.62f; shine (g, light_, jmax (40.0f, jmin (size, light_.x * 0.80f)), hue_, reaction_, 0.30f, 0.25f + 0.75f * glow());
    const auto who = title.isNotEmpty() ? title : text (ctx.info().name); const auto f = theme::heading(); const float room = (float) (view_ != nullptr && view_->isVisible() ? view_->getX() : tabs_.getX()) - head_.getX() - 14.0f, w = jmin (room, GlyphArrangement::getStringWidth (f, who) + 12.0f); theme::write (g, who, head_.withWidth (w), f, white());
    const auto first = DeviceView::note.replace ("\n", ".  "); if (room - w > 60.0f && ctx.resource && ! ctx.resource().empty()) theme::write (g, first, head_.withTrimmedLeft (w).withWidth (room - w), theme::caption(), theme::faint.withMultipliedAlpha (lit()));
    if (! own()) return; draw (g);
    for (int i = 0; i < (int) fields_.size(); ++i)
    {
        const auto& c = fields_[(size_t) i]; const bool hot = i == held_ || (held_ < 0 && i == over_); auto r = c.r; const auto label = r.removeFromBottom (14.0f); r = r.withSizeKeepingCentre (r.getWidth(), jmin (r.getHeight(), 28.0f)); theme::fill (g, r, jmin (r.getHeight() * 0.5f, 10.0f), Colours::white.withAlpha (hot ? 0.20f : 0.10f)); const int v = c.get(); const auto t = c.show ? c.show (v) : String (v);
        g.setColour (white()); g.setFont (theme::strong (13.5f)); g.drawFittedText (t, r.reduced (4.0f, 0.0f).toNearestInt(), Justification::centred, 1, 0.7f); g.setColour (white (0.78f)); g.setFont (theme::font (11.5f)); g.drawFittedText (c.name, label.toNearestInt(), Justification::centred, 1, 0.7f);
    }
    for (int i = 0; i < (int) words_.size(); ++i)
    {
        const auto& w_ = words_[(size_t) i]; const bool here = w_.on && w_.on(); theme::fill (g, w_.r, w_.r.getHeight() * 0.5f, here ? white() : Colours::white.withAlpha (i == overWord_ ? 0.20f : 0.10f)); g.setColour (here ? theme::night : white (0.92f)); g.setFont (here ? theme::strong (12.5f) : theme::font (12.5f)); g.drawFittedText (w_.t, w_.r.reduced (6.0f, 0.0f).toNearestInt(), Justification::centred, 1, 0.75f);
    }
    for (const auto& n : notes_) { g.setColour (theme::faint.withMultipliedAlpha (lit())); g.setFont (theme::caption()); g.drawFittedText (n.t(), n.r.toNearestInt(), n.j, jmax (1, (int) (n.r.getHeight() / 14.0f)), 0.85f); }
}

// ---- hands: first what the frame knows, then the page
void Page::mouseDown (const MouseEvent& e)
{
    taken_ = false; held_ = -1; last_ = e.position; rest_ = 0.0f; if (! own()) return;
    for (int i = 0; i < (int) words_.size(); ++i) if (words_[(size_t) i].r.contains (e.position)) { const auto go = words_[(size_t) i].go; if (go) go(); repaint(); return; }
    for (int i = 0; i < (int) fields_.size(); ++i) if (fields_[(size_t) i].r.contains (e.position)) { held_ = i; repaint(); return; }
    taken_ = press (e); repaint();
}
void Page::mouseDrag (const MouseEvent& e)
{
    if (taken_) { pull (e); repaint(); return; } if (! isPositiveAndBelow (held_, (int) fields_.size())) return; const auto& f = fields_[(size_t) held_]; const float way = (last_.y - e.position.y) + (e.position.x - last_.x); last_ = e.position;
    rest_ += way * (float) (f.hi - f.lo) / (e.mods.isShiftDown() ? 1600.0f : jlimit (80.0f, 200.0f, (float) (f.hi - f.lo) * 6.0f)); const int by = (int) rest_; if (by == 0) return; rest_ -= (float) by; const int v = jlimit (f.lo, f.hi, f.get() + by); if (v != f.get()) { f.put (v, true); repaint(); }
}
void Page::mouseUp (const MouseEvent& e) { if (taken_) { taken_ = false; letGo (e); } held_ = -1; repaint(); }
void Page::mouseMove (const MouseEvent& e)
{
    if (! own()) return; int f = -1, w = -1; for (int i = 0; i < (int) fields_.size(); ++i) if (fields_[(size_t) i].r.contains (e.position)) f = i; for (int i = 0; i < (int) words_.size(); ++i) if (words_[(size_t) i].r.contains (e.position)) w = i;
    if (f != over_ || w != overWord_) { over_ = f; overWord_ = w; setMouseCursor (f >= 0 ? MouseCursor::UpDownResizeCursor : w >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); } if (f < 0 && w < 0) hover (e.position);
}
void Page::mouseDoubleClick (const MouseEvent& e) { if (! own()) return; for (const auto& f : fields_) if (f.r.contains (e.position)) { f.put (f.home, false); repaint(); return; } for (const auto& w : words_) if (w.r.contains (e.position)) return; twice (e); repaint(); }
void Page::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (! own() || w.deltaY == 0.0f) return; for (const auto& f : fields_) if (f.r.contains (e.position)) { const int v = jlimit (f.lo, f.hi, f.get() + (w.deltaY > 0.0f ? 1 : -1) * (e.mods.isShiftDown() || f.hi - f.lo < 40 ? 1 : 3)); if (v != f.get()) f.put (v, true); repaint(); return; } if (wheel (e, w.deltaY)) repaint();
}

// ---- drawing
void Page::ground (Graphics& g, Rectangle<float> r, float alpha) const { theme::fill (g, r, 12.0f, Colours::white.withAlpha (alpha)); }
void Page::outline (Graphics& g, Rectangle<float> r, const std::vector<float>& d, Colour c) const { const int n = (int) d.size() / 2; if (n < 1) return; RectangleList<float> all; const float w = r.getWidth() / (float) n; for (int i = 0; i < n; ++i) { const float y0 = r.getCentreY() - 0.5f * r.getHeight() * jlimit (-1.0f, 1.0f, d[(size_t) (2 * i + 1)]), y1 = r.getCentreY() - 0.5f * r.getHeight() * jlimit (-1.0f, 1.0f, d[(size_t) (2 * i)]); all.addWithoutMerging ({ r.getX() + w * (float) i, y0, jmax (1.0f, w * 0.7f), jmax (1.2f, y1 - y0) }); } g.setColour (c); g.fillRectList (all); }
void Page::curve (Graphics& g, Rectangle<float> r, int points, const std::function<float (float)>& y, Colour c, float width, bool filled) const
{
    Path p; for (int i = 0; i < points; ++i) { const float t = (float) i / (float) (points - 1); const Point<float> q (r.getX() + t * r.getWidth(), r.getBottom() - jlimit (0.0f, 1.0f, y (t)) * r.getHeight()); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
    if (filled) { Path q (p); q.lineTo (r.getBottomRight()); q.lineTo (r.getBottomLeft()); q.closeSubPath(); g.setColour (c.withMultipliedAlpha (0.16f)); g.fillPath (q); } g.setColour (c); g.strokePath (p, PathStrokeType (width, PathStrokeType::curved, PathStrokeType::rounded));
}
void Page::name (Graphics& g, Rectangle<float> r, const String& t, Justification j, bool strong_) const { g.setColour (white (strong_ ? 1.0f : 0.80f)); g.setFont (strong_ ? theme::strong (13.0f) : theme::font (12.0f)); g.drawFittedText (t, r.toNearestInt(), j, 1, 0.75f); }
void Page::arrow (Graphics& g, Point<float> a, Point<float> b, Colour c, float width) const
{
    const auto d = b - a; const float n = jmax (1.0f, d.getDistanceFromOrigin()); const auto u = d / n, v = Point<float> (-u.y, u.x); g.setColour (c); g.drawLine ({ a, b - u * 5.0f }, width); Path p; p.startNewSubPath (b); p.lineTo (b - u * 7.0f + v * 3.6f); p.lineTo (b - u * 7.0f - v * 3.6f); p.closeSubPath(); g.fillPath (p);
}
void Page::grip (Graphics& g, Point<float> p, bool chosen) const { const float r = chosen ? 6.0f : 4.5f; g.setColour (theme::ground); g.fillEllipse (Rectangle<float> (2.0f * r + 4.0f, 2.0f * r + 4.0f).withCentre (p)); g.setColour (white (chosen ? 1.0f : 0.85f)); g.fillEllipse (Rectangle<float> (2.0f * r, 2.0f * r).withCentre (p)); }

String takeFiles (const Context& c, const StringArray& all, int place_)
{
    if (all.isEmpty()) return {}; const auto who = c.info().id; const auto before = c.resource(); int steps = 0; const auto set = [&] (const char* p, float v) { if (const int i = c.find (p); i >= 0 && c.get (i) != v) { c.set (i, v); ++steps; } }; const auto one = all[0].toStdString(); String why;
    if (who == "synth.sample-keys")
    {
        // A map stands for itself; several recordings make one together. What was changed on the map before does not fit the new one.
        std::string files; for (const auto& f : all) if (f.endsWithIgnoreCase (".sfz")) { files = f.toStdString(); break; } if (files.empty()) for (const auto& f : all) files += (files.empty() ? "" : "\n") + f.toStdString();
        why = c.setResource (files); if (c.resource() != files) return why; steps = before != files ? 1 : 0; if (! c.data().empty()) { c.setData ({}, false); ++steps; } bool marks = false; if (all.size() == 1) c.with ([&] (mr::Effect& e) { if (auto* m = dynamic_cast<mr::synth::HasKeyMap*> (&e)) { const auto v = m->mapView(); marks = ! v.sfz && v.files.size() == 1 && v.files[0].marks; } }); set ("looppoints", marks ? 1.0f : 0.0f);
    }
    else if (who == "synth.attack-and-air" || who == "synth.vector-path")
    {
        const auto files = mr::synth::withFile (before, place_, one); why = c.setResource (files); if (c.resource() != files) return why; steps = before != files ? 1 : 0; if (who == "synth.vector-path") set ("own-a", (float) (place_ + 1)); else { set ("upper-own", (float) (place_ + 1)); if (const int s = c.find ("upper-structure"); s >= 0 && c.get (s) < 2.5f) set ("upper-structure", 3.0f); }
    }
    else { why = c.setResource (one); if (c.resource() != one) return why; steps = before != one ? 1 : 0; if (who == "synth.six-op") set ("sound", 0.0f); }
    if (steps > 1 && c.together) c.together (steps); return why;
}

namespace { struct DialsOnly : Page { explicit DialsOnly (Context c) : Page (std::move (c), {}) {} void place (Rectangle<float>) override {} void draw (Graphics&) override {} }; }

std::unique_ptr<DeviceView> pageAttack (Context c) { return std::make_unique<DialsOnly> (std::move (c)); }
std::unique_ptr<DeviceView> pageBreath (Context c) { return std::make_unique<DialsOnly> (std::move (c)); }
std::unique_ptr<DeviceView> pageCloud (Context c) { return std::make_unique<DialsOnly> (std::move (c)); }
std::unique_ptr<DeviceView> pageDrones (Context c) { return std::make_unique<DialsOnly> (std::move (c)); }
std::unique_ptr<DeviceView> pageScan (Context c) { return std::make_unique<DialsOnly> (std::move (c)); }
std::unique_ptr<DeviceView> makePage (Context c)
{
    static const std::map<String, std::unique_ptr<DeviceView> (*) (Context)> all { { "synth.acid-line", pageAcid }, { "synth.attack-and-air", pageAttack }, { "synth.breath-and-bore", pageBreath }, { "synth.cloud-keys", pageCloud }, { "synth.dco-six", pageDco }, { "synth.eight-drones", pageDrones }, { "synth.five-voice", pageFive }, { "synth.six-op", pageFm }, { "synth.partial-bank", pagePartials }, { "synth.patch-panel", pagePanel }, { "synth.sample-keys", pageSampler }, { "synth.wave-scan", pageScan }, { "synth.three-osc", pageThree }, { "synth.vector-path", pageVector }, { "synth.west-coast", pageWest } };
    const auto i = all.find (text (c.info().id)); if (i != all.end()) return i->second (std::move (c)); return std::make_unique<DialsOnly> (std::move (c));
}
} // namespace device
