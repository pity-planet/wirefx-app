#include "KeyStrip.h"
#include "../Theme.h"

using namespace juce;

namespace device
{
// ==== the letters ============================================================================
bool LetterPlayer::poll (bool active)
{
    const auto s = desk_.setup(); bool moved = false; const bool fresh = active && ! active_, busy = active && Letters::command(); active_ = active;
    for (int i = 0; i < Letters::all; ++i)
    {
        auto& was = typed_[(size_t) i]; const bool d = active && ! busy && Letters::down (i, s.byPlace);
        if (! d) { if (was >= 0 && i < Letters::notes) desk_.play (was, -1.0f, keys::From::letters); moved = moved || was != kUp; was = kUp; continue; }
        if (was != kUp) continue; moved = true; if (fresh) { was = kWaits; continue; }
        if (i < Letters::notes) { was = jlimit (0, 127, s.base + i); desk_.play (was, (float) s.strength / 127.0f, keys::From::letters); continue; }
        was = 0; desk_.change ([i] (keys::Setup& x) { if (i == Letters::lower) x.base = jmax (0, x.base - 12); else if (i == Letters::higher) x.base = jmin (108, x.base + 12); else x.strength = i == Letters::softer ? jmax (1, x.strength - 10) : jmin (127, x.strength + 10); }, keys::Desk::Step::none);
    }
    if (const bool p = active && ! busy && Letters::pedal(); p != pedal_) { pedal_ = p; moved = true; keys::Event e; e.kind = keys::Kind::sustain; e.value = p ? 1.0f : 0.0f; desk_.send (e, keys::From::letters); }
    return moved;
}
void LetterPlayer::letGo() { poll (false); }

// ==== the keys ===============================================================================
KeyStrip::KeyStrip (Host h, bool dock) : host_ (std::move (h)), dock_ (dock)
{
    setWantsKeyboardFocus (true); setTitle ("Keys"); if (host_.desk != nullptr) letters_ = std::make_unique<LetterPlayer> (*host_.desk); first_ = base() - 12;
}
KeyStrip::~KeyStrip() { if (mouse_ >= 0) send (mouse_, -1.0f); }

int KeyStrip::base() const { return host_.desk != nullptr ? host_.desk->setup().base : 60; }
int KeyStrip::whites() const { return jlimit (dock_ ? 21 : 14, 52, roundToInt (keys_.getWidth() / (dock_ ? 30.0f : 26.0f))); }
int KeyStrip::last() const { int n = first_, w = 0; while (n < 127) { if (! isBlack (n) && ++w >= whites()) break; ++n; } return n; }
Rectangle<float> KeyStrip::area (int n) const
{
    int w = 0; for (int i = first_; i < n; ++i) if (! isBlack (i)) ++w; const float each = keys_.getWidth() / (float) whites(), h = keys_.getHeight(), x = keys_.getX() + each * (float) w;
    return isBlack (n) ? Rectangle<float> (x - each * 0.30f, keys_.getY(), each * 0.60f, h * 0.60f) : Rectangle<float> (x + 1.0f, keys_.getY(), each - 2.0f, h);
}
int KeyStrip::at (Point<float> p) const { for (const bool black : { true, false }) for (int n = first_; n <= last(); ++n) if (isBlack (n) == black && area (n).contains (p)) return n; return -1; }

// Which keys are seen: those of the letters, and some below them.
void KeyStrip::follow()
{
    const int b = base(); if (b == seen_) return; seen_ = b; if (b < first_ || b + 12 > last()) first_ = jlimit (0, 96, b - b % 12 - (dock_ && whites() > 28 ? 24 : 12)); if (first_ + 24 > 127) first_ = 96;
    if (last() >= 127) while (first_ > 0 && last() >= 127) first_ -= 12;
}

bool KeyStrip::active() const
{
    if (host_.desk == nullptr) return false; if (Letters::testing) return ! dock_ || ! lettersOn || lettersOn();
    auto* f = Component::getCurrentlyFocusedComponent(); if (f == this) return true; if (! dock_ || (lettersOn && ! lettersOn())) return false;
    // Those of the dock play wherever the hand has been last, but never into a text, a menu or the strip on a card.
    auto* window = getTopLevelComponent(); return f != nullptr && window != nullptr && window->isShowing() && Component::getCurrentlyModalComponent() == nullptr && f->getTopLevelComponent() == getTopLevelComponent() && dynamic_cast<TextInputTarget*> (f) == nullptr && dynamic_cast<KeyStrip*> (f) == nullptr;
}
bool KeyStrip::poll() { if (letters_ == nullptr) return false; const bool moved = letters_->poll (active()); if (moved) { follow(); if (host_.struck) host_.struck(); parts(); repaint(); } return moved; }
void KeyStrip::tick()
{
    poll(); std::array<std::uint64_t, 3> now { 0, 0, (std::uint64_t) (active() ? 1 : 0) + 2 * (std::uint64_t) (base() + 1) + (host_.desk != nullptr && host_.desk->setup().byPlace ? 1024u : 0u) };
    for (int n = 0; n < 128; ++n) if (host_.down && host_.down (n)) now[(size_t) (n / 64)] |= (std::uint64_t) 1 << (n % 64);
    if (now != drawn_) { drawn_ = now; repaint(); }
}
bool KeyStrip::takes (const KeyPress& k) { if (host_.desk == nullptr || ! active()) return false; const bool ours = Letters::find (k, host_.desk->setup().byPlace) >= 0; if (ours) poll(); return ours; }
// A text field leaves its input method behind, and that would swallow the letters.
void KeyStrip::ready() { Letters::plain (*this); }
void KeyStrip::focusGained (FocusChangeType) { ready(); poll(); repaint(); }
void KeyStrip::focusLost (FocusChangeType) { if (letters_ != nullptr) letters_->poll (active()); if (mouse_ >= 0) { send (mouse_, -1.0f); mouse_ = -1; } repaint(); }

void KeyStrip::send (int n, float hard) { if (host_.desk != nullptr) host_.desk->play (n, hard, keys::From::screen); if (host_.play) host_.play (n, hard); }
void KeyStrip::strike (Point<float> p) { const int n = at (p); if (n == mouse_) return; if (mouse_ >= 0) send (mouse_, -1.0f); mouse_ = n; if (n >= 0) { send (n, jlimit (0.25f, 1.0f, 0.25f + 0.8f * (p.y - keys_.getY()) / area (n).getHeight())); if (host_.struck) host_.struck(); } repaint(); }
void KeyStrip::shift (int by) { if (host_.desk == nullptr) { first_ = jlimit (12, 84, first_ + by); repaint(); return; } host_.desk->change ([by] (keys::Setup& s) { s.base = jlimit (0, 108, s.base + by); }, keys::Desk::Step::none); follow(); parts(); repaint(); }

void KeyStrip::mouseDown (const MouseEvent& e)
{
    if (const int p = partAt (e.position); p >= 0) { press (parts_[(size_t) p].what); return; } grabKeyboardFocus(); strike (e.position);
}
void KeyStrip::mouseDrag (const MouseEvent& e) { if (mouse_ >= 0) strike (e.position); }
void KeyStrip::mouseUp (const MouseEvent&) { if (mouse_ >= 0) send (mouse_, -1.0f); mouse_ = -1; repaint(); }
void KeyStrip::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) { if (w.deltaY != 0.0f) shift (w.deltaY > 0 ? 12 : -12); }
void KeyStrip::mouseMove (const MouseEvent& e) { const int p = partAt (e.position); if (p != over_) { over_ = p; repaint(); } setTooltip (p < 0 ? String() : parts_[(size_t) p].what == quiet ? "Ends every note, also those of a pedal, of Hold and of the steps" : String()); }
void KeyStrip::mouseExit (const MouseEvent&) { over_ = -1; repaint(); }

// ---- on a card: one line below the keys with what the letters do, and the way out when something hangs
int KeyStrip::partAt (Point<float> p) const { for (size_t i = 0; i < parts_.size(); ++i) if (parts_[i].r.contains (p)) return (int) i; return -1; }
void KeyStrip::press (int what)
{
    if (host_.desk == nullptr) return; if (what == quiet) host_.desk->silence(); else if (what == octaveDown || what == octaveUp) shift (what == octaveUp ? 12 : -12); else host_.desk->change ([what] (keys::Setup& s) { s.strength = jlimit (1, 127, s.strength + (what == loud ? 10 : -10)); }, keys::Desk::Step::none); parts(); repaint();
}
void KeyStrip::parts()
{
    parts_.clear(); line_ = {}; if (foot_.isEmpty() || host_.desk == nullptr) return; const auto s = host_.desk->setup(); auto a = foot_; const auto f = theme::caption(); const auto w = [&] (const String& t) { return GlyphArrangement::getStringWidth (f, t); };
    const auto say = [&] (String t, int what) { const float wide = w (t) + 16.0f; if (a.getWidth() < wide) return; parts_.push_back ({ a.removeFromLeft (wide), t, what }); };
    { const String t ("All notes off"); parts_.push_back ({ a.removeFromRight (w (t) + 20.0f), t, quiet }); a.removeFromRight (8.0f); }
    const auto n = [&] (int i) { return Letters::name (i, s.byPlace); };
    say (n (Letters::lower) + "  lower", octaveDown); say (n (Letters::higher) + "  higher", octaveUp); say (n (Letters::softer) + "  softer", soft); say (n (Letters::louder) + "  louder", loud); line_ = String (s.strength) + "     Shift  sustain"; foot_ = foot_.withRight (parts_[0].r.getRight());
}
void KeyStrip::resized()
{
    keys_ = getLocalBounds().toFloat(); foot_ = {}; if (! dock_ && host_.desk != nullptr && keys_.getHeight() >= 72.0f) { foot_ = keys_.removeFromBottom (20.0f); keys_.removeFromBottom (4.0f); } seen_ = -1; follow(); parts();
}

void KeyStrip::paint (Graphics& g)
{
    const float lit = host_.glow ? 0.45f + 0.55f * host_.glow() : 1.0f; const bool on = active(), byPlace = host_.desk == nullptr || host_.desk->setup().byPlace; const int from = base(); follow();
    for (const bool black : { false, true }) for (int n = first_; n <= last(); ++n) if (isBlack (n) == black)
    {
        const auto r = area (n); const bool d = n == mouse_ || (host_.down && host_.down (n)); Path p; p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 5.0f, 5.0f, false, false, true, true); if (black) { g.setColour (theme::ground); g.strokePath (p, PathStrokeType (3.0f)); }
        g.setColour ((d ? host_.tone : black ? Colour (0xff2a2a2c) : Colours::white.withAlpha (0.90f)).withMultipliedAlpha (lit)); g.fillPath (p);
        const auto mark = black && ! d ? theme::ink.withAlpha (0.85f) : theme::night; auto low = r.withTop (r.getBottom() - 18.0f);
        const bool lettered = on && n >= from && n < from + Letters::notes && r.getHeight() > 30.0f; if (lettered) { theme::write (g, Letters::name (n - from, byPlace), low, theme::strong (12.0f), mark, Justification::centred); low.translate (0.0f, -15.0f); }
        if (n % 12 == 0 && r.getHeight() > (lettered ? 88.0f : 44.0f)) theme::write (g, "C" + String (n / 12 - 1), low, theme::caption(), theme::night.withAlpha (0.55f), Justification::centred);
    }
    if (! dock_ && hasKeyboardFocus (true)) { g.setColour (theme::ink); g.fillRect (keys_.getX(), 0.0f, keys_.getWidth(), 2.0f); }
    for (size_t i = 0; i < parts_.size(); ++i) { const auto& p = parts_[i]; const bool over = (int) i == over_; if (over || p.what == quiet) theme::fill (g, p.r, 10.0f, theme::field (over)); theme::write (g, p.text, p.r, theme::caption(), (over || p.what == quiet ? theme::ink : theme::dim).withMultipliedAlpha (lit), Justification::centred); }
    if (parts_.size() > 1) theme::write (g, line_, foot_.withLeft (parts_.back().r.getRight() + 8.0f).withRight (parts_[0].r.getX() - 8.0f), theme::caption(), theme::faint.withMultipliedAlpha (lit));
}
} // namespace device
