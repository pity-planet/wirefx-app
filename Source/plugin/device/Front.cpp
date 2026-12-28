#include "Front.h"

#include <mutex>
#include <unordered_map>

using namespace juce;

namespace device
{
namespace
{
constexpr float kLeast = 11.0f, kMost = 14.5f;       // the lettering, in px
Colour mixed (Colour a, Colour b, float t) { return a.interpolatedWith (b, t); }
bool dark (Colour c) { return c.getPerceivedBrightness() < 0.55f; }

// Cut in two at |, and what stands behind # taken off.
StringArray split (const char* words) { auto s = String::fromUTF8 (words).upToFirstOccurrenceOf ("#", false, false); StringArray a; a.addTokens (s, "|", ""); return a; }
std::vector<int> sums (const char* words) { std::vector<int> r; const auto s = String::fromUTF8 (words != nullptr ? words : "").fromFirstOccurrenceOf ("#", false, false); if (s.isNotEmpty()) for (const auto& t : StringArray::fromTokens (s, "|", "")) r.push_back (t.getIntValue()); return r; }

bool meets (const Rectangle<float>& a, bool aRound, const Rectangle<float>& b, bool bRound)
{
    if (! a.intersects (b)) return false; if (aRound && bRound) return a.getCentre().getDistanceFrom (b.getCentre()) < 0.5f * (a.getWidth() + b.getWidth()); if (! aRound && ! bRound) return true;
    const auto& c = aRound ? a : b; const auto& r = aRound ? b : a; const auto m = c.getCentre(); return m.getDistanceFrom ({ jlimit (r.getX(), r.getRight(), m.x), jlimit (r.getY(), r.getBottom(), m.y) }) < 0.5f * c.getWidth();
}

// A value without a unit says no more digits than it has: 12 and not 12.00.
String neat (const mr::ParamSpec& s, double v) { auto t = format (s, v); if (s.unit == mr::Unit::none && t.containsChar ('.') && t.containsOnly ("0123456789.-")) t = t.trimCharactersAtEnd ("0").trimCharactersAtEnd ("."); return t == "-0" ? "0" : t; }

// ==== a value: a knob or a slider. Everything a hand does with it comes from Turn and Knob; only the drawing is another.
class Dial final : public Knob, public Piece
{
public:
    Dial (Front& f, int p, const At& a) : Knob (f.page, p), f_ (f) { at = a; param = p; }
    Component& self() override { return *this; }
    void sync() override { if (! inHand() && std::abs ((float) getValue() - f_.value (param)) > 1.0e-6f * (1.0f + std::abs (f_.value (param)))) Knob::sync(); }
    void step (float dt) override { advance (dt); } void push (float part) override { turnBy (part); }
    String now() const override { return neat (f_.page.ctx.params()[(size_t) param], getValue()); }
    bool held() const override { return inHand(); }
    String getTooltip() override { return text (f_.page.ctx.params()[(size_t) param].name) + ": " + now(); }
    bool hitTest (int x, int y) override { const auto p = Point<int> (x, y).toFloat() + getPosition().toFloat(); return shape.body.expanded (3.0f).contains (p) || shape.name.r.expanded (1.0f).contains (p); }
    void mouseEnter (const MouseEvent& e) override { over = true; Knob::mouseEnter (e); repaint(); } void mouseExit (const MouseEvent& e) override { over = false; Knob::mouseExit (e); repaint(); }

    void paint (Graphics& g) override
    {
        g.addTransform (AffineTransform::translation (-(float) getX(), -(float) getY())); const auto& sheet = f_.sheet(); const auto& spec = owner_.ctx.params()[(size_t) param_]; const float v = jlimit (0.0f, 1.0f, needle()), zero = spec.min < 0.0f && spec.max > 0.0f ? (float) valueToProportionOfLength (0.0) : 0.0f; const bool hot = over || inHand() || hasKeyboardFocus (true);
        if (at.look == Look::line) { f_.line (g, *this, hot); return; } if (at.look == Look::pad) f_.pad (g, *this, hot, brief_(), true); else if (at.look == Look::knob) knob (g, sheet, v, zero, hot); else slider (g, sheet, v, zero, hot);
        for (const auto& n : shape.scale) f_.write (g, n, pen.withMultipliedAlpha (0.85f)); if (shape.name.t.isNotEmpty()) f_.write (g, shape.name, at.print != 0 ? Colour (at.print) : pen.withMultipliedAlpha (hot ? 1.0f : 0.94f));
    }
protected:
    Rectangle<float> number() const override { return (at.look == Look::pad ? shape.body : at.look == Look::line ? shape.body.withTrimmedLeft (shape.body.getWidth() * 0.55f) : f_.spoken (*this)).translated (-(float) getX(), -(float) getY()); }
    void turned (float by) override { Knob::turned (by); f_.hold (*this); } void held (bool on) override { Knob::held (on); f_.hold (*this); }
    void focusGained (FocusChangeType c) override { Knob::focusGained (c); if (c == focusChangedByTabKey) f_.hold (*this); }
private:
    String brief_() const { return Front::brief (f_.page.ctx.params()[(size_t) param], getValue()); }
    // Ticks as they are printed; those the value has come past are stronger, which no machine can show.
    void knob (Graphics& g, const Sheet& sheet, float v, float zero, bool hot) const
    {
        const auto c = Point<float> (shape.body.getCentreX(), shape.body.getY() + shape.body.getWidth() * 0.5f); const float r = 0.5f * at.size * f_.s, out = shape.body.getWidth() * 0.5f, from = MathConstants<float>::pi * -0.75f, all = MathConstants<float>::pi * 1.5f; const int n = r > 18.0f ? 21 : 11;
        for (int i = 0; i < n; ++i) { const float t = (float) i / (float) (n - 1), k = from + t * all; const bool in = t >= jmin (zero, v) - 0.4f / (float) n && t <= jmax (zero, v) + 0.4f / (float) n, large = n == 11 || i % 2 == 0; g.setColour (pen.withMultipliedAlpha (in ? 1.0f : f_.loud (0.42f))); g.drawLine ({ c.getPointOnCircumference (r + 2.0f, k), c.getPointOnCircumference (large ? out : out - (out - r - 2.0f) * 0.4f, k) }, in ? 1.6f : 1.2f); }
        f_.knob (g, c, r, from + v * all, at.cap == Cap::usual ? sheet.caps : at.cap, Colour (at.tint != 0 ? at.tint : sheet.cap), Colour (sheet.top != 0 ? sheet.top : sheet.cap), Colour (sheet.mark), hot); if (hasKeyboardFocus (true)) { g.setColour (pen); g.drawEllipse (Rectangle<float> (2.0f * r + 3.0f, 2.0f * r + 3.0f).withCentre (c), 1.8f); }
    }
    void slider (Graphics& g, const Sheet& sheet, float v, float zero, bool hot) const
    {
        const bool lying = at.look == Look::fader; const auto b = shape.body; const float tall = jmax (7.0f, (lying ? 13.0f : 10.0f) * f_.px), way = (lying ? b.getWidth() : b.getHeight()) - tall; const auto place = [&] (float t) { return lying ? b.getX() + tall * 0.5f + t * way : b.getBottom() - tall * 0.5f - t * way; };
        if (sheet.ruled && ! lying) for (int i = 0; i <= 10; ++i) { g.setColour (pen.withMultipliedAlpha (f_.loud (i % 5 == 0 ? 0.75f : 0.36f))); g.fillRect (b.getX(), place ((float) i * 0.1f) - 0.5f, b.getWidth(), 1.0f); }
        const float x = b.getCentreX(), y = b.getCentreY(), p0 = place (zero), p1 = place (v); const auto slot = lying ? Rectangle<float> (b.getX(), y - 2.5f, b.getWidth(), 5.0f) : Rectangle<float> (x - 2.5f, b.getY(), 5.0f, b.getHeight()); g.setColour (Colours::black); g.fillRoundedRectangle (slot, 2.0f); if (dark (Colour (sheet.ground))) { g.setColour (pen.withMultipliedAlpha (0.22f)); g.drawRoundedRectangle (slot.expanded (0.5f), 2.0f, 1.0f); } g.setColour (Colours::white.withAlpha (0.85f)); if (lying) g.fillRect (jmin (p0, p1), y - 1.0f, std::abs (p1 - p0), 2.0f); else g.fillRect (x - 1.0f, jmin (p0, p1), 2.0f, std::abs (p1 - p0));
        f_.grip (g, lying ? Rectangle<float> (tall, b.getHeight()).withCentre ({ p1, y }) : Rectangle<float> (b.getWidth() * 0.88f, tall).withCentre ({ x, p1 }), lying, Colour (at.tint != 0 ? at.tint : sheet.cap), Colour (sheet.mark), hot); if (hasKeyboardFocus (true)) { g.setColour (pen); g.drawRoundedRectangle (b.expanded (1.5f), 3.0f, 1.6f); }
    }
    Front& f_;
};

// ==== a choice: a switch of any kind. Pressed, pulled from stop to stop, turned with the wheel; Delete brings the first one back.
class Switch final : public Selector, public Piece, public SettableTooltipClient
{
public:
    Switch (Front& f, int p, const At& a) : Selector (f.page, p), f_ (f)
    {
        at = a; param = p; const auto& s = f.page.ctx.params()[(size_t) p]; sums_ = sums (a.words); if (a.words != nullptr) names_ = split (a.words); else if (a.look != Look::lamp && a.look != Look::rocker) for (int i = 0; i < count(); ++i) names_.add (label (i));
        if (a.look == Look::flags) jassert ((int) sums_.size() == count()); ignoreUnused (s);
    }
    Component& self() override { return *this; } void sync() override { if (roundToInt (f_.value (param)) != now_) Selector::sync(); } void step (float dt) override { advance (dt); } bool held() const override { return down_; } void push (float part) override { rest_ += part * (float) jmax (1, count() - 1); if (const int by = (int) rest_; by != 0) { rest_ -= (float) by; go (now_ + by); } }
    String now() const override { return label (now_); } int stops() const override { return names_.size(); } String wordOf (int i) const override { return names_[i]; }
    String getTooltip() override { return text (f_.page.ctx.params()[(size_t) param].name) + ": " + now(); }
    bool hitTest (int x, int y) override { const auto p = Point<int> (x, y).toFloat() + getPosition().toFloat(); if (shape.body.expanded (3.0f).contains (p) || shape.name.r.expanded (1.0f).contains (p)) return true; for (const auto& w : shape.words) if (w.r.expanded (1.0f).contains (p)) return true; return false; }
    void mouseEnter (const MouseEvent&) override { over = true; repaint(); } void mouseExit (const MouseEvent&) override { over = false; repaint(); }

    void mouseDown (const MouseEvent& e) override { if (e.mods.isPopupMenu()) { if (owner_.ctx.menu) owner_.ctx.menu (param_); return; } down_ = true; moved_ = false; rest_ = 0.0f; last_ = e.position; f_.hold (*this); repaint(); }
    void mouseDrag (const MouseEvent& e) override
    {
        if (! down_) return; if (! moved_) { if ((float) e.getDistanceFromDragStart() < Turn::kDead) return; moved_ = true; last_ = e.position; return; } if (at.look == Look::keys || at.look == Look::flags || at.look == Look::lamp) return;
        const float way = (last_.y - e.position.y) + (e.position.x - last_.x), each = jmin (36.0f, Turn::kWay / (float) jmax (1, count() - 1)); last_ = e.position; rest_ += (upward() ? way : e.position.x == last_.x && down() ? -way : way) / each * (e.mods.isShiftDown() ? 0.25f : 1.0f); if (const int by = (int) rest_; by != 0) { rest_ -= (float) by; go (now_ + by); }
    }
    void mouseUp (const MouseEvent& e) override
    {
        if (! std::exchange (down_, false)) return; repaint(); if (moved_ || ! getLocalBounds().toFloat().expanded (2.0f).contains (e.position)) return; const auto p = e.position + getPosition().toFloat(); const int n = count(), hit = under (p);
        switch (at.look)
        {
            case Look::field: list(); return; case Look::pad: case Look::line: if (n > 3) list(); else go (now_ + 1 < n ? now_ + 1 : 0); return;
            case Look::flags: if (hit >= 0) toggle (hit); return;
            case Look::keys: if (hit >= 0) go (hit); return;
            case Look::rotary: case Look::slider: go (hit >= 0 ? hit : now_ + 1 < n ? now_ + 1 : 0); return;
            default: go (n == 2 ? 1 - now_ : hit >= 0 ? hit : now_ + 1 < n ? now_ + 1 : 0);
        }
    }
    void mouseDoubleClick (const MouseEvent&) override { if (at.look == Look::rotary || at.look == Look::slider || at.look == Look::slide) usual(); }
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override { if (w.deltaY == 0.0f) return; turned_ += jlimit (-1.0f, 1.0f, w.deltaY * 4.0f); if (std::abs (turned_) < 0.99f) return; const int by = turned_ > 0.0f ? 1 : -1; turned_ = 0.0f; go (now_ + (down() ? -by : by)); }
    bool keyPressed (const KeyPress& k) override
    {
        if (k.isKeyCode (KeyPress::deleteKey) || k.isKeyCode (KeyPress::backspaceKey)) { usual(); return true; } if (k.isKeyCode (KeyPress::returnKey) && ! k.getModifiers().isAnyModifierKeyDown()) { if (at.look == Look::field || ((at.look == Look::pad || at.look == Look::line) && count() > 3)) list(); else go (now_ + 1 < count() ? now_ + 1 : 0); return true; }
        if (upward() && ! k.getModifiers().isAnyModifierKeyDown() && (k.isKeyCode (KeyPress::upKey) || k.isKeyCode (KeyPress::downKey))) { go (now_ + (k.isKeyCode (KeyPress::upKey) ? 1 : -1)); return true; } const bool used = Selector::keyPressed (k); if (used) f_.hold (*this); return used;
    }

    void paint (Graphics& g) override
    {
        g.addTransform (AffineTransform::translation (-(float) getX(), -(float) getY())); const auto& sheet = f_.sheet(); const bool hot = over || down_ || hasKeyboardFocus (true); const auto key = Colour (at.tint != 0 ? at.tint : sheet.key), white = Colours::white; const auto b = shape.body;
        const auto cap = Colour (sheet.cap); if (at.look == Look::line) { f_.line (g, *this, hot); return; } const int bits = at.look == Look::flags && isPositiveAndBelow (now_, (int) sums_.size()) ? sums_[(size_t) now_] : 0;
        switch (at.look)
        {
            case Look::line: break; case Look::pad: f_.pad (g, *this, hot, isPositiveAndBelow (now_, names_.size()) ? names_[now_] : label (now_), ! isSwitch (owner_.ctx.params()[(size_t) param_]) || now_ != 0); break;
            case Look::knob: case Look::slider: case Look::fader:
            {
                const int n = jmax (2, count()); const float tall = jmax (7.0f, 10.0f * f_.px), way = b.getHeight() - tall, x = b.getCentreX(), y = b.getBottom() - tall * 0.5f - way * jlimit (0.0f, 1.0f, slide_.value / (float) (n - 1)); for (int i = 0; i < n; ++i) { g.setColour (pen.withMultipliedAlpha (i == now_ ? 1.0f : f_.loud (0.45f))); g.fillRect (b.getX(), b.getBottom() - tall * 0.5f - way * (float) i / (float) (n - 1) - 0.5f, b.getWidth(), 1.0f); }
                g.setColour (Colours::black); g.fillRoundedRectangle (x - 2.5f, b.getY(), 5.0f, b.getHeight(), 2.0f); f_.grip (g, Rectangle<float> (b.getWidth() * 0.88f, tall).withCentre ({ x, y }), false, at.tint != 0 ? Colour (at.tint) : cap, Colour (sheet.mark), hot); break;
            }
            case Look::rotary:
            {
                const auto c = b.getCentre(); const float r = 0.5f * at.size * f_.s; for (int i = 0; i < count(); ++i) if (names_[i] == ".") { g.setColour (pen.withMultipliedAlpha (i == now_ ? 1.0f : f_.loud (0.55f))); g.fillEllipse (Rectangle<float> (3.0f, 3.0f).withCentre (c.getPointOnCircumference (r + 5.0f, angle ((float) i)))); }
                f_.knob (g, c, r, angle (slide_.value), at.cap == Cap::usual ? sheet.caps : at.cap, at.tint != 0 ? Colour (at.tint) : cap, Colour (sheet.top != 0 ? sheet.top : sheet.cap), Colour (sheet.mark), hot); break;
            }
            case Look::keys: case Look::flags: case Look::lamp:
                for (int i = 0; i < (int) shape.each.size(); ++i)
                {
                    const auto r = shape.each[(size_t) i]; const bool lit = at.look == Look::flags ? (bits >> i & 1) != 0 : at.look == Look::lamp ? now_ != 0 : i == now_; f_.button (g, r, key, lit, hot && (at.look == Look::lamp || i == overKey_)); f_.lamp (g, { r.getCentreX(), sheet.lampInside ? r.getY() + r.getHeight() * 0.27f : r.getY() - 5.5f }, sheet.lampInside ? jlimit (2.2f, 3.6f, r.getHeight() * 0.15f) : 2.8f, lit ? 1.0f : 0.0f);
                }
                break;
            case Look::rocker: case Look::upright:
            {
                // Two faces in two tones: the one that is down is the darker one of the pair and has the mark. Off is dull altogether.
                const bool lying = at.look == Look::rocker, first = now_ == 0, onSide = lying && isSwitch (owner_.ctx.params()[(size_t) param_]); auto one = b, two = b; if (lying) { one = b.withWidth (b.getWidth() * 0.5f); two = b.withTrimmedLeft (b.getWidth() * 0.5f); } else { one = b.withHeight (b.getHeight() * 0.5f); two = b.withTrimmedTop (b.getHeight() * 0.5f); } const auto base = hot ? mixed (key, white, 0.12f) : key, up = mixed (base, white, 0.16f), low = mixed (base, Colours::black, 0.30f);
                g.setColour (Colours::black.withAlpha (0.75f)); g.fillRoundedRectangle (b.expanded (1.2f), 2.0f); g.setColour (first ? low : up); g.fillRect (one); g.setColour (first ? up : low); g.fillRect (two); g.setColour (Colours::black.withAlpha (0.35f)); if (lying) g.fillRect (b.getCentreX() - 0.5f, b.getY(), 1.0f, b.getHeight()); else g.fillRect (b.getX(), b.getCentreY() - 0.5f, b.getWidth(), 1.0f); if (onSide && first) { g.setColour (Colours::black.withAlpha (0.34f)); g.fillRect (b); }
                g.setColour (white.withAlpha (onSide && first ? 0.45f : 0.95f)); const auto m = (first ? one : two).getCentre(); if (lying) g.fillRect (Rectangle<float> (1.6f, b.getHeight() * 0.42f).withCentre (m)); else g.fillRect (Rectangle<float> (b.getWidth() * 0.42f, 1.6f).withCentre (m)); break;
            }
            case Look::slide:
            {
                const int n = jmax (2, count()); const float each = b.getHeight() / (float) n, t = jlimit (0.0f, (float) n - 1.0f, slide_.value); if ((at.cap == Cap::usual ? sheet.caps : at.cap) == Cap::bat || at.cap == Cap::bat) { f_.bat (g, b.getCentre(), jmax (6.0f, b.getWidth() * 0.62f), n > 1 ? 1.0f - 2.0f * t / (float) (n - 1) : 0.0f, at.tint != 0 ? Colour (at.tint) : Colour (0xffc9ccd0), hot); break; }
                g.setColour (Colours::black); g.fillRoundedRectangle (b, 2.0f); g.setColour (pen.withMultipliedAlpha (f_.loud (0.45f))); g.drawRoundedRectangle (b.expanded (0.5f), 2.0f, 1.0f); { const auto lever = Rectangle<float> (b.getX() + 2.0f, b.getY() + each * t + 2.0f, b.getWidth() - 4.0f, each - 4.0f); g.setColour (hot ? white : Colour (0xffcdd0d3)); g.fillRoundedRectangle (lever, 1.0f); g.setColour (Colour (0xff808488)); g.fillRect (lever.withTop (lever.getBottom() - jmin (2.5f, lever.getHeight() * 0.25f))); } break;
            }
            case Look::field:
            {
                g.setColour (at.tint != 0 ? Colour (at.tint) : Colours::black); g.fillRoundedRectangle (b, 3.0f); g.setColour (pen.withMultipliedAlpha (hot ? 0.9f : f_.loud (0.40f))); g.drawRoundedRectangle (b.reduced (0.5f), 3.0f, 1.0f); g.setColour (white); const auto t = label (now_); const auto inner = b.withTrimmedLeft (7.0f).withTrimmedRight (17.0f); float size = jmin (f_.letter + 0.5f, 13.0f); while (size > kLeast && Front::wide (t, size, true) > inner.getWidth()) size -= 0.5f; g.setFont (theme::strong (size)); g.drawText (t, inner.withRight (b.getRight() - 14.0f), Justification::centredLeft, false);
                Path v; const float x = b.getRight() - 10.0f, y = b.getCentreY(); v.startNewSubPath (x - 3.5f, y - 1.8f); v.lineTo (x, y + 1.8f); v.lineTo (x + 3.5f, y - 1.8f); g.setColour (white.withAlpha (0.84f)); g.strokePath (v, PathStrokeType (1.5f)); break;
            }
        }
        // The word that is chosen is stronger than the others; on the machine only the pointer says it.
        for (int i = 0; i < (int) shape.words.size(); ++i) { const bool lit = at.look == Look::flags ? (bits >> i & 1) != 0 : i == now_; if (shape.words[(size_t) i].t != ".") f_.write (g, shape.words[(size_t) i], pen.withMultipliedAlpha (lit ? 1.0f : f_.loud (0.70f))); }
        if (shape.name.t.isNotEmpty()) f_.write (g, shape.name, at.print != 0 ? Colour (at.print) : pen.withMultipliedAlpha (hot || (at.look == Look::lamp && now_ != 0) ? 1.0f : 0.94f)); if (hasKeyboardFocus (false)) { g.setColour (pen); g.drawRoundedRectangle (b.expanded (2.5f), 4.0f, 1.6f); }
    }
    void mouseMove (const MouseEvent& e) override { const int k = under (e.position + getPosition().toFloat()); if (k != overKey_) { overKey_ = k; repaint(); } }
    static float stepOf (int n) { return jmin (44.0f, 280.0f / (float) jmax (1, n - 1)); }
    float angle (float i) const { const int n = jmax (1, count()); return degreesToRadians (at.wide + (i - 0.5f * (float) (n - 1)) * stepOf (n)); }

private:
    bool upward() const { return at.look == Look::slider; } bool down() const { return at.look == Look::slide || at.look == Look::upright; }      // the last one is at the top; the first one is
    int under (Point<float> p) const { if (at.look == Look::pad || at.look == Look::line) return -1; for (int i = 0; i < (int) shape.each.size(); ++i) if (shape.each[(size_t) i].expanded (2.0f, 3.0f).contains (p)) return i; for (int i = 0; i < (int) shape.words.size(); ++i) if (shape.words[(size_t) i].t.isNotEmpty() && shape.words[(size_t) i].r.expanded (1.0f).contains (p)) return i; if (at.look == Look::lamp) return 0; return -1; }
    void go (int i) { i = jlimit (0, jmax (0, count() - 1), i); f_.hold (*this); if (i != now_) pick (i); }
    void usual() { go (roundToInt (owner_.ctx.params()[(size_t) param_].def)); }
    // Several buttons for one choice: the machine lets every one be pressed for itself, our instrument knows some of the sums. The nearest one that has the pressed button as it is wanted; the last one stays in.
    void toggle (int bit)
    {
        const int was = isPositiveAndBelow (now_, (int) sums_.size()) ? sums_[(size_t) now_] : 0, want = was ^ (1 << bit); int best = -1, least = 1000; if (want == 0 && std::find (sums_.begin(), sums_.end(), 0) == sums_.end()) return; for (int i = 0; i < (int) sums_.size(); ++i) { const int m = sums_[(size_t) i]; if ((m >> bit & 1) != (want >> bit & 1)) continue; int far = 0; for (int k = 0; k < 8; ++k) if ((m >> k & 1) != (want >> k & 1)) far += (m >> k & 1) != 0 ? 2 : 3; if (far < least) { least = far; best = i; } } if (best >= 0) go (best);
    }
    Front& f_; StringArray names_; std::vector<int> sums_; bool down_ = false, moved_ = false; int overKey_ = -1; float rest_ = 0.0f, turned_ = 0.0f; Point<float> last_;
};
} // namespace

// ==== which view the player likes
namespace views
{
static std::mutex gate; static std::set<String>& all() { static std::set<String> s; return s; }
bool simple (const String& id) { const std::lock_guard<std::mutex> l (gate); return all().count (id) != 0; }
void setSimple (const String& id, bool on) { const std::lock_guard<std::mutex> l (gate); if (on) all().insert (id); else all().erase (id); }
String toText() { const std::lock_guard<std::mutex> l (gate); StringArray a; for (const auto& s : all()) a.add (s); return a.joinIntoString (" "); }
void fromText (const String& t) { const std::lock_guard<std::mutex> l (gate); all().clear(); for (const auto& s : StringArray::fromTokens (t, " ", "")) if (s.startsWith ("synth.")) all().insert (s); }
}

// ==== lettering and small signs
float Front::wide (const String& t, float size, bool strongly)
{
    if (t.startsWithChar ('~')) return size * 1.15f; static std::unordered_map<String, float> kept; if (kept.size() > 6000) kept.clear(); const auto [i, fresh] = kept.try_emplace (t + (strongly ? "|s" : "|") + String (roundToInt (size * 10.0f)), 0.0f);
    if (fresh) for (const auto& l : StringArray::fromLines (t)) i->second = jmax (i->second, std::ceil (GlyphArrangement::getStringWidth (strongly ? theme::strong (size) : theme::font (size), l))); return i->second;
}
Print Front::print (const String& t, Point<float> m, bool strongly, float size) const { if (size <= 0.0f) size = letter; const int lines = jmax (1, StringArray::fromLines (t).size()); return { Rectangle<float> (wide (t, size, strongly), (float) lines * (size + 1.0f)).withCentre (m), t, size, strongly }; }
void Front::write (Graphics& g, const Print& p, Colour c) const
{
    if (p.t.startsWithChar ('~')) { g.setColour (c); sign (g, p.r.withSizeKeepingCentre (p.r.getWidth(), p.size * 0.72f), p.t.substring (1), 1.4f); return; }
    g.setColour (c); g.setFont (p.strong ? theme::strong (p.size) : theme::font (p.size)); const auto lines = StringArray::fromLines (p.t); auto r = p.r.expanded (2.0f, 0.0f); const float each = p.r.getHeight() / (float) jmax (1, lines.size()); for (const auto& l : lines) g.drawText (l, r.removeFromTop (each).expanded (0.0f, 2.0f), Justification::centred, false);
}
void Front::lamp (Graphics& g, Point<float> c, float r, float on_, uint32 tint) const { const auto col = Colour (tint != 0 ? tint : sheet_.lamp); const auto d = Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c); on_ = jlimit (0.0f, 1.0f, on_); g.setColour (Colours::black.withAlpha (0.55f)); g.fillEllipse (d.expanded (1.0f)); g.setColour (mixed (mixed (col, Colours::black, 0.66f), col, on_)); g.fillEllipse (d); if (on_ > 0.5f) { g.setColour (Colours::white.withAlpha (0.55f)); g.fillEllipse (d.reduced (r * 0.62f)); } }
Colour Front::penAt (Point<float> p, int page_no) const { const auto* c = sectionAt (p, page_no); return c == nullptr ? Colour (sheet_.text) : c->band == Band::added ? Colours::white : c->band == Band::glass ? ink() : Colour (c->print != 0 ? c->print : sheet_.text); }
String Front::lettered (const char* utf8) const { const auto t = String::fromUTF8 (utf8); return sheet_.capitals && detail_ > 0 && ! t.startsWithChar ('~') ? t.toUpperCase() : t; }
void Front::sign (Graphics& g, Rectangle<float> r, const String& n, float thick)
{
    const auto line = [&] (std::initializer_list<Point<float>> all) { Path p; bool first = true; for (const auto& q : all) { const Point<float> at_ (r.getX() + q.x * r.getWidth(), r.getBottom() - q.y * r.getHeight()); if (first) p.startNewSubPath (at_); else p.lineTo (at_); first = false; } g.strokePath (p, PathStrokeType (thick, PathStrokeType::mitered, PathStrokeType::rounded)); };
    if (n == "tri") line ({ { 0, 0 }, { 0.5f, 1 }, { 1, 0 } }); else if (n == "saw") line ({ { 0, 0 }, { 0.85f, 1 }, { 0.85f, 0 } }); else if (n == "ramp" || n == "fal") line ({ { 0.15f, 0 }, { 0.15f, 1 }, { 1, 0 } }); else if (n == "fin") line ({ { 0, 0 }, { 0.65f, 1 }, { 1, 0 } });
    else if (n == "sqr") line ({ { 0, 0 }, { 0.2f, 0 }, { 0.2f, 1 }, { 0.7f, 1 }, { 0.7f, 0 }, { 1, 0 } }); else if (n == "wide") line ({ { 0, 0 }, { 0.25f, 0 }, { 0.25f, 1 }, { 0.62f, 1 }, { 0.62f, 0 }, { 1, 0 } }); else if (n == "pls") line ({ { 0, 0 }, { 0.2f, 0 }, { 0.2f, 1 }, { 0.8f, 1 }, { 0.8f, 0 }, { 1, 0 } }); else if (n == "nar") line ({ { 0, 0 }, { 0.38f, 0 }, { 0.38f, 1 }, { 0.62f, 1 }, { 0.62f, 0 }, { 1, 0 } });
    else if (n == "env") line ({ { 0, 0 }, { 0.2f, 1 }, { 0.45f, 0.55f }, { 0.75f, 0.55f }, { 1, 0 } }); else if (n == "inv") line ({ { 0, 1 }, { 0.2f, 0 }, { 0.45f, 0.45f }, { 0.75f, 0.45f }, { 1, 1 } });
    else if (n == "noi") line ({ { 0, 0.5f }, { 0.12f, 1 }, { 0.22f, 0.1f }, { 0.34f, 0.8f }, { 0.46f, 0 }, { 0.58f, 0.9f }, { 0.7f, 0.2f }, { 0.82f, 1 }, { 1, 0.3f } });
    else if (n == "ring") { g.drawEllipse (r.withWidth (r.getWidth() * 0.62f).reduced (0.5f, 0.0f), thick); g.drawEllipse (r.withTrimmedLeft (r.getWidth() * 0.38f).reduced (0.5f, 0.0f), thick); }
    else { Path p; for (int i = 0; i <= 16; ++i) { const float t = (float) i / 16.0f; const Point<float> q (r.getX() + t * r.getWidth(), r.getCentreY() - 0.5f * r.getHeight() * std::sin (MathConstants<float>::twoPi * t)); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); } g.strokePath (p, PathStrokeType (thick)); }
}

String Front::brief (const mr::ParamSpec& s, double v)
{
    auto [digits, unit] = valueParts (s, v); if (digits.isEmpty()) return unit; const double n = digits.getDoubleValue(); auto t = digits.containsChar ('.') ? digits.trimCharactersAtEnd ("0").trimCharactersAtEnd (".") : digits; if (std::abs (n) >= 10.0) t = String (roundToInt (n)); if (t == "-0" || t.isEmpty() || t == "-") t = "0"; return unit == ": 1" ? "x" + t : unit == "%" || unit == "dB" || unit == "st" || unit == "ct" || unit.isEmpty() ? t : t + unit;
}
// A flat button with its value on it, and a line on the screen: bright on dark or dark on bright, as the sheet says; under the pointer it is turned round.
void Front::pad (Graphics& g, const Piece& p, bool hot, const String& value, bool lit) const
{
    const auto b = p.shape.body; auto c = Colour (p.at.tint != 0 ? p.at.tint : sheet_.key); if (! lit) c = mixed (c, Colours::black, 0.55f); button (g, b, c, true, hot); if (&p == last_) { g.setColour (p.pen); g.drawRoundedRectangle (b.expanded (1.5f), 3.0f, 1.2f); } float size = letter; while (size > kLeast && wide (value, size, true) > b.getWidth() - 3.0f) size -= 0.5f; write (g, print (value, b.getCentre(), true, size), dark (c) ? Colours::white : theme::night);
}
void Front::line (Graphics& g, const Piece& p, bool hot) const
{
    const auto b = p.shape.body; const auto pen = p.at.tint != 0 ? Colour (p.at.tint) : ink(); if (hot) { g.setColour (pen); g.fillRect (b); } const auto c = hot ? (p.at.tint != 0 ? theme::night : Colour (sheet_.glass)) : pen; write (g, p.shape.name, c.withMultipliedAlpha (hot ? 1.0f : 0.90f)); auto v = print (p.now(), {}, true); v.r.setCentre (b.getRight() - 4.0f - v.r.getWidth() * 0.5f, b.getCentreY()); write (g, v, c);
}

// ==== the sheet
const Sheet* sheetOf (const String& id) { static const auto all = [] { std::map<String, Sheet> m; analogSheets (m); digitalSheets (m); return m; }(); const auto i = all.find (id); return i != all.end() ? &i->second : nullptr; }

Front::Front (Page& p, const Sheet& s_) : page (p), plate_ (*this), sheet_ (s_)
{
    addAndMakeVisible (plate_); plate_.setBufferedToImage (true); int order = 0; if (sheet_.more) sheet_.more (*this);
    for (const auto& a : sheet_.all)
    {
        const int i = id (a.param); jassert (i >= 0); if (i < 0) continue; const auto& spec = page.ctx.params()[(size_t) i]; std::unique_ptr<Piece> made; if (isDial (spec)) made = std::make_unique<Dial> (*this, i, a); else made = std::make_unique<Switch> (*this, i, a);
        plate_.addChildComponent (made->self()); made->self().setExplicitFocusOrder (++order); pieces_.push_back (std::move (made));
    }
}
Front::~Front() = default;
void Front::add (std::unique_ptr<Spot> p, Rectangle<float> place_, int page_no) { p->place = place_; p->page = page_no; plate_.addChildComponent (*p); spots_.push_back (std::move (p)); }

Shape Front::shapeOf (const Piece& p) const
{
    const auto& a = p.at; Shape r; const auto c = on (a.x, a.y); const float lh = letter + 1.0f; auto where = a.where == Where::usual ? sheet_.names : a.where; const int n = jmax (1, p.stops()); float top = 0.0f, foot = 0.0f;
    const auto told = [&] (int i) { const auto t = p.wordOf (i); return lettered (t.toRawUTF8()); }; const auto word = [&] (int i, Point<float> m) { r.words.push_back (print (told (i), m)); }; const bool value = isDial (page.ctx.params()[(size_t) p.param]);
    // The numbers a value has around it, or beside it, where there is room for them.
    StringArray numbers; if (value && detail_ > 1) if (const char* n_ = a.words != nullptr ? a.words : a.look == Look::knob ? sheet_.scale : nullptr; n_ != nullptr && *n_ != 0) numbers = split (n_);
    switch (a.look)
    {
        case Look::knob: { const float rad = 0.5f * a.size * s, out = rad + 2.0f + jlimit (2.5f, 6.0f, rad * 0.24f); r.body = { c.x - out, c.y - out, 2.0f * out, 2.0f * out }; r.round = true; top = r.body.getY(); foot = c.y + jmax (rad, out * 0.74f) + 1.0f;
            for (int i = 0; i < numbers.size(); ++i) { if (numbers[i].isEmpty()) continue; const float k = degreesToRadians (-135.0f + 270.0f * (float) i / (float) jmax (1, numbers.size() - 1)), dx = std::sin (k), dy = -std::cos (k), h = kLeast * 0.78f, w = wide (numbers[i], kLeast); auto q = print (numbers[i], { c.x + dx * (out + 1.5f + 0.5f * w), c.y + dy * (out + 1.5f + 0.5f * h) }, false, kLeast); q.r = q.r.withSizeKeepingCentre (w, h); r.scale.push_back (q); top = jmin (top, q.r.getY()); } if (! r.scale.empty()) foot = jmax (foot, r.scale[0].r.getBottom() + 0.5f); break; }
        case Look::slider: { const float w = jmax (13.0f, a.wide > 0.0f ? a.wide * s : 21.0f * px), len = a.size * sy_; r.body = Rectangle<float> (w, len).withCentre (c); top = r.body.getY(); foot = r.body.getBottom(); if (! numbers.isEmpty()) { const float tall = jmax (7.0f, 10.0f * px), way = len - tall; for (int i = 0; i < numbers.size(); ++i) { const float w_ = wide (numbers[i], kLeast); auto q = print (numbers[i], { r.body.getX() - 3.0f - 0.5f * w_, r.body.getBottom() - tall * 0.5f - way * (float) i / (float) jmax (1, numbers.size() - 1) }, false, kLeast); q.r = q.r.withSizeKeepingCentre (w_, kLeast * 0.78f); r.scale.push_back (q); } } if (a.words != nullptr && ! value) { const float tall = jmax (7.0f, 10.0f * px), way = len - tall; for (int i = 0; i < n; ++i) { const auto t = told (i); word (i, { r.body.getRight() + 3.0f + 0.5f * wide (t, letter), r.body.getBottom() - tall * 0.5f - way * (float) i / (float) jmax (1, n - 1) }); r.words.back().r = r.words.back().r.withSizeKeepingCentre (r.words.back().r.getWidth(), letter * 0.78f); } } break; }
        case Look::rotary:
        {
            const float rad = 0.5f * a.size * s, ring = rad + 4.0f; r.body = Rectangle<float> (2.0f * rad + 2.0f, 2.0f * rad + 2.0f).withCentre (c); r.round = true; top = r.body.getY(); foot = r.body.getBottom(); const float each = Switch::stepOf (n);
            for (int i = 0; i < n; ++i) { const auto t = told (i); const float k = degreesToRadians (a.wide + ((float) i - 0.5f * (float) (n - 1)) * each), dx = std::sin (k), dy = -std::cos (k), w = wide (t, letter), h = letter * 0.78f; if (t == ".") { r.words.push_back ({ Rectangle<float> (3.0f, 3.0f).withCentre (c + Point<float> (dx, dy) * (rad + 5.0f)), t, letter }); continue; } word (i, c + Point<float> (dx * ring + (dx < 0.0f ? -0.5f : 0.5f) * w * jmin (1.0f, 1.6f * std::abs (dx)), dy * (ring + std::abs (dy) * h * 0.5f))); r.words.back().r = r.words.back().r.withSizeKeepingCentre (w, h); top = jmin (top, r.words.back().r.getY()); if (std::abs (r.words.back().r.getCentreX() - c.x) < 20.0f + w * 0.5f) foot = jmax (foot, r.words.back().r.getBottom()); } break;
        }
        case Look::keys: case Look::flags: case Look::lamp:
        {
            const int k = a.look == Look::lamp ? 1 : n; const float high = jmax (10.0f, a.size * s), pitch = k == 1 ? 0.0f : (a.wide > 0.0f ? a.wide : 34.0f) * sx_, w = k == 1 ? jmax (14.0f, (a.wide > 0.0f ? a.wide : 28.0f) * s) : jmin (pitch - jmax (3.0f, 5.0f * px), sheet_.lampInside ? jmax (high * 1.15f, 14.0f) : 1000.0f), over = sheet_.lampInside ? 0.0f : 9.0f; for (int i = 0; i < k; ++i) r.each.push_back (Rectangle<float> (w, high).withCentre ({ c.x + pitch * ((float) i - 0.5f * (float) (k - 1)), c.y })); r.body = r.each.front().getUnion (r.each.back()); r.body = r.body.withTop (r.body.getY() - over); top = r.body.getY(); foot = r.body.getBottom();
            if (a.look != Look::lamp) { for (int i = 0; i < k; ++i) word (i, { r.each[(size_t) i].getCentreX(), top - 1.0f - lh * 0.5f }); top -= lh + 1.0f; } break;
        }
        case Look::rocker: { r.body = Rectangle<float> (jmax (22.0f, a.size * 1.9f * s), jmax (11.0f, a.size * 0.86f * s)).withCentre (c); top = r.body.getY(); foot = r.body.getBottom(); if (p.stops() == 2) { word (0, { r.body.getX() - 3.0f - 0.5f * wide (told (0), letter), c.y }); word (1, { r.body.getRight() + 3.0f + 0.5f * wide (told (1), letter), c.y }); } break; }
        case Look::upright: { r.body = Rectangle<float> (jmax (11.0f, a.size * 0.86f * s), jmax (22.0f, a.size * 1.9f * s)).withCentre (c); top = r.body.getY(); foot = r.body.getBottom(); if (p.stops() == 2) { word (0, { c.x, top - 1.0f - lh * 0.5f }); word (1, { c.x, foot + 1.0f + lh * 0.5f }); top -= lh; foot += lh; } break; }
        case Look::slide:
        {
            const float len = jmax (13.0f * (float) n, a.size * sy_); r.body = Rectangle<float> (jmax (10.0f, 13.0f * px), len).withCentre (c); top = r.body.getY(); foot = r.body.getBottom();
            if (n == 2 && a.wide == 0.0f) { word (0, { c.x, top - 1.0f - lh * 0.5f }); word (1, { c.x, foot + 1.0f + lh * 0.5f }); top -= lh; foot += lh; } else for (int i = 0; i < n; ++i) word (i, { r.body.getRight() + 4.0f + 0.5f * wide (told (i), letter), r.body.getY() + len * ((float) i + 0.5f) / (float) n }); break;
        }
        case Look::field: { r.body = Rectangle<float> ((a.wide > 0.0f ? a.wide : 100.0f) * sx_, jmax (20.0f, a.size * sy_)).withCentre (c); top = r.body.getY(); foot = r.body.getBottom(); break; }
        case Look::fader: { r.body = Rectangle<float> (a.size * sx_, jmax (12.0f, (a.wide > 0.0f ? a.wide * s : 22.0f * px))).withCentre (c); top = r.body.getY(); foot = r.body.getBottom(); break; }
        case Look::pad: { r.body = Rectangle<float> ((a.wide > 0.0f ? a.wide : 60.0f) * sx_, jmax (letter + 3.0f, a.size * sy_)).withCentre (c); top = r.body.getY(); foot = r.body.getBottom(); break; }
        case Look::line: { r.body = Rectangle<float> ((a.wide > 0.0f ? a.wide : 180.0f) * sx_, letter + 4.0f).withCentre (c); r.name = print (lettered (a.name), {}); r.name.r.setCentre (r.body.getX() + 4.0f + r.name.r.getWidth() * 0.5f, c.y); return r; }
    }
    if (a.name != nullptr && where != Where::none)
    {
        const auto t = lettered (a.name); r.name = print (t, {}); const float w = r.name.r.getWidth(), h = r.name.r.getHeight(); auto all = r.body; for (const auto& x : r.words) all = all.getUnion (x.r); r.name.r.setCentre (where == Where::above ? Point<float> (c.x, top - 1.0f - h * 0.5f) : where == Where::below ? Point<float> (c.x, foot + 1.0f + h * 0.5f) : where == Where::left ? Point<float> (all.getX() - 4.0f - w * 0.5f, c.y) : Point<float> (all.getRight() + 4.0f + w * 0.5f, c.y));
    }
    return r;
}

void Front::lay (float x, float y, int detail)
{
    sx_ = x; sy_ = y; detail_ = detail; s = jmin (x, y); px = s * sheet_.h / 300.0f; letter = jlimit (kLeast, kMost, sheet_.letters * px); for (auto& p : pieces_) { p->shape = shapeOf (*p); p->pen = penAt (p->shape.body.getCentre(), p->at.page); }
}
Print Front::titleOf (const Section& c) const
{
    const auto a = area (c); const float size = c.band == Band::foot ? jlimit (12.0f, 17.0f, 15.0f * px) : jlimit (11.0f, 14.5f, sheet_.letters * px); auto p = print (lettered (c.name), {}, true, size); const float w = p.r.getWidth(), h = p.r.getHeight(); p.r.setCentre (c.band == Band::bar ? Point<float> (a.getCentreX(), a.getY() + barHeight() * 0.5f) : c.band == Band::foot ? Point<float> (a.getCentreX(), a.getBottom() - h * 0.5f - 3.0f) : c.band == Band::frame ? Point<float> (a.getCentreX(), a.getY() + h * 0.5f) : Point<float> (a.getX() + w * 0.5f + 8.0f, a.getY() + h * 0.5f + 3.0f)); if (c.band == Band::glass) p.r = {}; return p;
}
const Section* Front::sectionAt (Point<float> p, int page_no) const { const Section* best = nullptr; float least = 1.0e9f; for (const auto& c : sheet_.sections) if (c.page < 0 || page_no < 0 || c.page == page_no) { const auto a = area (c); if (a.contains (p) && a.getWidth() * a.getHeight() < least) { least = a.getWidth() * a.getHeight(); best = &c; } } return best; }

// Everything that stands on one page of the sheet, and what is wrong with it.
std::vector<Front::Thing> Front::things (int page_no) const
{
    std::vector<Thing> all; const auto here_ = [page_no] (int p) { return p < 0 || p == page_no; }; int owner = 0; const auto whole = Rectangle<float> (sheet_.w * sx_, sheet_.h * sy_);
    for (const auto& p : pieces_) { ++owner; if (! here_ (p->at.page)) continue; const auto* c = sectionAt (p->shape.body.getCentre(), p->at.page); const auto in = c != nullptr ? area (*c) : whole; all.push_back ({ p->shape.body, owner, p->shape.round, false, p->at.param, in, p->at.look == Look::rotary }); if (p->shape.name.t.isNotEmpty()) all.push_back ({ p->shape.name.r, owner, false, true, p->shape.name.t, in }); for (const auto& w : p->shape.words) if (w.t.isNotEmpty()) all.push_back ({ w.r, owner, false, w.t != ".", w.t, in }); for (const auto& w : p->shape.scale) all.push_back ({ w.r.expanded (1.6f, 0.8f), owner, false, true, w.t, in }); }
    for (const auto& c : sheet_.sections) if (here_ (c.page) && *c.name != 0 && c.band != Band::glass) all.push_back ({ titleOf (c).r, ++owner, false, true, String::fromUTF8 (c.name), area (c) }); for (const auto& w : sheet_.words) if (here_ (w.page)) { const auto p = print (lettered (w.text), on (w.x, w.y), w.strong, w.size > 0.0f ? jmax (kLeast, w.size * px) : 0.0f); all.push_back ({ p.r, ++owner, false, true, p.t, whole }); }
    for (const auto& p : spots_) if (here_ (p->page)) { if (p->solid()) all.push_back ({ { p->place.getX() * sx_, p->place.getY() * sy_, p->place.getWidth() * sx_, p->place.getHeight() * sy_ }, ++owner, false, false, "the picture", whole }); std::vector<Print> t; p->words (t); for (const auto& w : t) all.push_back ({ w.r, ++owner, false, true, w.t, whole }); } return all;
}
int Front::wrong (int page_no, StringArray* say) const
{
    const auto all = things (page_no); int n = 0; const auto note = [&] (const String& t) { ++n; if (say != nullptr) say->add (t); };
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto& a = all[i]; if (! a.in.expanded (1.5f).contains (a.r)) note (a.t + " leaves its section"); if (a.text && ! a.t.startsWithChar ('~') && a.r.getHeight() < kLeast * 0.77f) note (a.t + " is too small");
        for (size_t k = i + 1; k < all.size(); ++k) { const auto& b = all[k]; if (a.owner == b.owner && ! (a.text && b.text) && ! (b.text && a.ringed)) continue; const auto gap = [] (const Thing& t) { return t.text ? t.r.expanded (0.8f, -0.6f) : t.r.reduced (0.6f); };      // two words side by side need more between them than two lines
            if (meets (gap (a), a.round, gap (b), b.round)) note (a.t + " lies on " + b.t); }
    }
    for (const auto& p : pieces_) if (p->at.look == Look::field && (p->at.page < 0 || p->at.page == page_no)) { const auto& spec = page.ctx.params()[(size_t) p->param]; for (const auto& c : spec.choices) if (wide (text (c), kLeast, true) > p->shape.body.getWidth() - 21.0f) { note (text (c) + " is cut"); break; } }
    // On a button and on a line of the screen stands the value: the longest one there can be has to go in.
    for (const auto& p : pieces_) if ((p->at.look == Look::pad || p->at.look == Look::line) && (p->at.page < 0 || p->at.page == page_no)) { const auto& spec = page.ctx.params()[(size_t) p->param]; const bool on_ = p->at.look == Look::pad; float most = 0.0f; String which; const auto see = [&] (const String& t) { if (const float w = wide (t, on_ ? kLeast : letter, true); w > most) { most = w; which = t; } }; if (isDial (spec)) for (const double v : { (double) spec.min, (double) spec.max, (double) spec.def, 0.37 * spec.min + 0.63 * spec.max }) see (on_ ? brief (spec, v) : neat (spec, v)); else for (int i = 0; i < (int) spec.choices.size(); ++i) see (on_ && p->stops() > i ? p->wordOf (i) : text (spec.choices[(size_t) i])); if (most > p->shape.body.getWidth() - (on_ ? 3.0f : p->shape.name.r.getWidth() + 14.0f)) note (p->at.param + String (": ") + which + " is cut"); } return n;
}
StringArray Front::problems() const { StringArray r; wrong (page_, &r); return r; }

void Front::resized()
{
    if (getWidth() < 40 || getHeight() < 40) return; const Point<int> now (getWidth(), getHeight()); if (now != fitted_)
    {
        // As high as there is room, and as wide as that goes with it; wider than the window as long as anything lies on something else.
        fitted_ = now; const float w = (float) getWidth(), h = (float) getHeight(), x0 = jmin (w / sheet_.w, h / sheet_.h * 1.15f, 1.8f), most = h / sheet_.h, less = (h - 6.0f) / sheet_.h; const auto high = [] (float y, float x) { return jmin (y, x * 1.2f); }; const auto bad = [this] { int n = 0; for (int p = 0; p < sheet_.pages; ++p) n += wrong (p); return n; };
        // First as the machine prints it, then without the numbers, then in small letters; only then wider. less: room for the line that says where one is.
        int least = 1000000, how = 0; float best = x0; for (int d = sheet_.scale != nullptr || sheet_.capitals ? 2 : 0; d >= 0 && least > 0; --d) { lay (x0, high (most, x0), d); if (const int n = bad(); n < least) { least = n; how = d; } if (d == 2) { lacking_.clear(); if (least > 0) for (int p = 0; p < sheet_.pages; ++p) wrong (p, &lacking_); } } if (least > 0) { lay (x0, high (most, x0), 0); least = bad(); how = 0; }
        for (float x = x0 * 1.03f; least > 0 && x < jmax (1.3f * x0, 1.3f * less); x *= 1.03f) { lay (x, high (less, x), 0); if (const int n = bad(); n < least) { least = n; best = x; } } wide_ = sheet_.w * best; lay (best, high (wide_ > w + 0.5f ? less : most, best), how);
    }
    scrollTo (scroll_); place();
}
void Front::place()
{
    for (auto& p : pieces_) { auto& c = p->self(); const bool v = here (p->at.page); if (v) { auto b = p->shape.body.expanded (4.0f); if (p->shape.name.t.isNotEmpty()) b = b.getUnion (p->shape.name.r.expanded (3.0f, 2.0f)); for (const auto& w : p->shape.words) b = b.getUnion (w.r.expanded (3.0f, 2.0f)); for (const auto& w : p->shape.scale) b = b.getUnion (w.r.expanded (2.0f, 3.0f)); c.setBounds (b.getSmallestIntegerContainer()); } c.setVisible (v); }
    for (auto& p : spots_) { const bool v = here (p->page); if (v) p->setBounds (Rectangle<float> (p->place.getX() * sx_, p->place.getY() * sy_, p->place.getWidth() * sx_, p->place.getHeight() * sy_).getSmallestIntegerContainer()); p->setVisible (v); } plate_.repaint();
}
void Front::scrollTo (float x)
{
    const float room = (float) getWidth(); scroll_ = wide_ > room ? jlimit (0.0f, wide_ - room, x) : 0.0f; plate_.setBounds (roundToInt (wide_ > room ? -scroll_ : (room - wide_) * 0.5f), slides() ? 0 : jmax (0, roundToInt (((float) getHeight() - sheet_.h * sy_) * 0.4f)), (int) std::ceil (jmax (1.0f, wide_)), roundToInt (sheet_.h * sy_)); if (wide_ > room) plate_.repaint(); repaint();
}
void Front::openPage (int p) { p = jlimit (0, jmax (0, sheet_.pages - 1), p); if (p == page_) return; page_ = p; shown_ = last_ = nullptr; place(); }

std::vector<int> Front::reaches() const { std::set<int> all; for (const auto& p : pieces_) if (here (p->at.page)) all.insert (p->param); for (const auto& p : spots_) if (here (p->page)) for (const auto* c : p->covers()) if (const int i = id (c); i >= 0) all.insert (i); return { all.begin(), all.end() }; }
void Front::set (const char* p, float v) { page.set (p, v); }
void Front::set (std::initializer_list<std::pair<const char*, float>> all) { int n = 0; for (const auto& [p, v] : all) if (const int i = id (p); i >= 0 && page.ctx.get (i) != v) { page.ctx.set (i, v); ++n; } if (n > 1 && page.ctx.together) page.ctx.together (n); page.refresh(); }
float Front::reads (const char* n) const { return page.reads (n); }
std::string Front::data() const { return page.ctx.data ? page.ctx.data() : std::string(); }
bool Front::write (const std::string& t, bool drag) { return page.write (t, drag); }

void Front::sync() { for (auto& p : pieces_) p->sync(); for (auto& p : spots_) if (p->isVisible()) p->read(); }
void Front::hold (Piece& p) { last_ = &p; rest_ = 0.8f; }
// Where the value of a piece stands: over its name, or under it when it has none. A click there opens the field to type in.
Rectangle<float> Front::spoken (const Piece& p) const
{
    const auto& q = p.shape; const float w = jmax (wide (p.now(), letter + 0.5f, true) + 12.0f, q.name.t.isNotEmpty() ? q.name.r.getWidth() + 8.0f : 0.0f), h = letter + 5.0f; Point<float> c = q.name.t.isNotEmpty() ? q.name.r.getCentre() : Point<float> (q.body.getCentreX(), q.body.getBottom() - (q.round ? h * 0.3f : -h * 0.5f)); auto r = Rectangle<float> (w, h).withCentre (c); const float left = jmax (0.0f, scroll_) + 1.0f, right = jmin (wide_, scroll_ + (float) getWidth()) - 1.0f; if (r.getRight() > right) r.setX (right - w); if (r.getX() < left) r.setX (left); return r;
}
void Front::tick (float dt)
{
    for (auto& p : pieces_) p->step (dt); for (auto& p : spots_) if (p->isVisible() && p->moves (dt)) p->repaint(); if (rest_ > 0.0f) rest_ -= dt;
    // The value of what is under the pointer or in the hand; after a turn of the wheel it stays for a moment.
    Piece* now = nullptr; for (auto& p : pieces_) if (p->self().isVisible() && p->held()) now = p.get(); if (now == nullptr && rest_ > 0.0f) now = last_; if (now == nullptr) for (auto& p : pieces_) if (p->self().isVisible() && p->over) now = p.get();
    // On and off is said by the lamp, a row of buttons by its words.
    if (now != nullptr && (now->at.look == Look::pad || now->at.look == Look::line || now->at.look == Look::lamp || now->at.look == Look::rocker || now->at.look == Look::field || now->at.look == Look::flags || (now->at.look == Look::keys && now->shape.name.t.isEmpty()))) now = nullptr; const auto t = now != nullptr ? now->now() : String(); if (now != shown_ || t != said_) { shown_ = now; said_ = t; plate_.repaint(); }
    if (const float lit = page.lit(); std::abs (lit - lit_) > 0.004f) { lit_ = lit; plate_.setAlpha (lit); }
}
void Front::speak (Graphics& g) { if (shown_ != nullptr && said_.isNotEmpty()) tag (g, spoken (*shown_), said_); }
void Front::tag (Graphics& g, Rectangle<float> r, const String& t) const { g.setColour (Colours::black); g.fillRoundedRectangle (r, 4.0f); g.setColour (Colours::white.withAlpha (0.55f)); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f); write (g, print (t, r.getCentre(), true, letter + 0.5f), Colours::white); }
void Front::tag (Graphics& g, Point<float> m, const String& t) const { tag (g, Rectangle<float> (wide (t, letter + 0.5f, true) + 12.0f, letter + 5.0f).withCentre (m), t); }

void Front::ground (Graphics& g)
{
    const auto whole = Rectangle<float> ((sheet_.plate > 0.0f ? sheet_.plate : sheet_.w) * sx_, sheet_.h * sy_); const auto line = Colour (sheet_.line).withMultipliedAlpha (theme::contrast ? 1.6f : 1.0f); { Graphics::ScopedSaveState keep (g); Path edge; edge.addRoundedRectangle (whole, 6.0f); g.setColour (Colour (sheet_.ground)); g.fillPath (edge); g.reduceClipRegion (edge); if (sheet_.look) sheet_.look (*this, g); } const float left = scroll_, right = scroll_ + (float) getWidth();
    for (const auto& c : sheet_.sections) if (here (c.page))
    {
        const auto a = area (c); auto t = titleOf (c); const auto tint = Colour (c.tint); auto ink = Colour (c.head != 0 ? c.head : c.print != 0 ? c.print : sheet_.text); if (c.ground != 0) { g.setColour (Colour (c.ground)); g.fillRoundedRectangle (a, 3.0f); }
        // The name of a section that is only partly in the window goes along with what one sees of it.
        if (slides()) { const float x0 = jmax (left + 4.0f, a.getX() + 3.0f), x1 = jmin (right - 4.0f, a.getRight() - 3.0f), w = t.r.getWidth(); if (x1 - x0 >= w) { if (t.r.getX() < x0) t.r.setX (x0); if (t.r.getRight() > x1) t.r.setX (x1 - w); } }
        switch (c.band)
        {
            case Band::bar: g.setColour (tint); g.fillRect (a.withHeight (barHeight()).reduced (0.75f, 0.0f)); if (a.getX() > 1.0f) { g.setColour (line); g.fillRect (a.getX() - 0.5f, a.getY() + barHeight() + 2.0f, 1.0f, a.getHeight() - barHeight() - 4.0f); } ink = dark (tint) ? Colours::white : theme::night; break;
            case Band::top: case Band::foot: if (a.getX() > 1.0f) { g.setColour (line); g.fillRect (a.getX() - 0.5f, a.getY() + 5.0f, 1.0f, a.getHeight() - 10.0f); } if (c.tint != 0) { g.setColour (tint); g.fillRect (a.withHeight (3.0f).reduced (6.0f, 0.0f)); } break;
            case Band::frame: { const auto r = a.withTop (a.getY() + t.r.getHeight() * 0.5f).reduced (1.0f); g.setColour (line); g.drawRoundedRectangle (r, 6.0f, 1.3f); if (*c.name != 0) { g.setColour (Colour (c.ground != 0 ? c.ground : sheet_.ground)); g.fillRect (t.r.expanded (5.0f, 0.0f)); } break; }
            case Band::added: theme::fill (g, a, 8.0f, Colours::black); g.setColour (Colours::white.withAlpha (theme::contrast ? 0.7f : 0.24f)); g.drawRoundedRectangle (a.reduced (0.75f), 8.0f, 1.0f); ink = theme::faint; break;
            case Band::bare: break;
            case Band::tag: g.setColour (line); g.drawRoundedRectangle (a.reduced (2.0f), 5.0f, 1.3f); g.setColour (Colour (sheet_.text)); g.fillRoundedRectangle (t.r.expanded (5.0f, 1.5f), 2.0f); ink = Colour (sheet_.ground); break;
            case Band::glass: g.setColour (Colour (c.tint != 0 ? c.tint : sheet_.glass)); g.fillRoundedRectangle (a, 5.0f); g.setColour (Colours::black.withAlpha (0.65f)); g.drawRoundedRectangle (a.reduced (0.75f), 5.0f, 1.5f); continue;
        }
        write (g, t, ink);
    }
    g.setColour (line); for (const auto& r : sheet_.rules) if (here (r.page)) g.drawLine ({ on (r.x0, r.y0), on (r.x1, r.y1) }, 1.2f); for (const auto& w : sheet_.words) if (here (w.page)) { const auto m = on (w.x, w.y); write (g, print (lettered (w.text), m, w.strong, w.size > 0.0f ? jmax (kLeast, w.size * px) : 0.0f), w.print != 0 ? Colour (w.print) : penAt (m, w.page).withMultipliedAlpha (0.94f)); }
}
// Where one is, when the sheet is wider than the window: a thin line at the foot.
void Front::paintOverChildren (Graphics& g) { if (! slides()) return; const float w = (float) getWidth(), y = (float) getHeight() - 3.0f; g.setColour (Colours::white.withAlpha (0.14f)); g.fillRoundedRectangle (0.0f, y, w, 3.0f, 1.5f); g.setColour (Colours::white.withAlpha (0.75f)); g.fillRoundedRectangle (w * scroll_ / wide_, y, w * w / wide_, 3.0f, 1.5f); }

void Front::mouseDown (const MouseEvent&) { from_ = scroll_; }
void Front::mouseDrag (const MouseEvent& e) { if (slides()) scrollTo (from_ - (float) e.getDistanceFromDragStartX()); }
void Front::mouseUp (const MouseEvent&) { from_ = scroll_; }
void Front::mouseMove (const MouseEvent&) { setMouseCursor (slides() ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor); }
void Front::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) { if (slides()) scrollTo (scroll_ - (std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * 240.0f); }
void Front::focusOfChildComponentChanged (FocusChangeType c)
{
    if (c != focusChangedByTabKey || ! slides()) return; if (auto* k = Component::getCurrentlyFocusedComponent(); k != nullptr && plate_.isParentOf (k)) { const auto b = plate_.getLocalArea (k, k->getLocalBounds()).toFloat(); if (b.getX() < scroll_) scrollTo (b.getX() - 12.0f); else if (b.getRight() > scroll_ + (float) getWidth()) scrollTo (b.getRight() + 12.0f - (float) getWidth()); }
}
} // namespace device
