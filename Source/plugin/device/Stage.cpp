#include "Stage.h"
#include "../Kinds.h"

using namespace juce;

namespace device
{
std::unique_ptr<Stage> Stage::make (DeviceView& o)
{
    switch (pictureOf (o.ctx.info().id))
    {
        case CardPicture::faders:
        case CardPicture::points:      return makeEqFaders (o);
        case CardPicture::microphones: return makeMicStage (o);
        case CardPicture::scale:       break;
    }
    return nullptr;
}

Stage::Stage (DeviceView& o) : o_ (o) { setOpaque (false); }
Stage::~Stage() { letGo(); }

void Stage::hold()  { if (held_) return; held_ = known_ = true; if (o_.ctx.step) o_.ctx.step (true); }
void Stage::letGo() { if (! held_) return; held_ = false; if (o_.ctx.step) o_.ctx.step (false); o_.touched = -1; }

void Stage::put (int p, float v)
{
    if (p < 0) return; const auto& s = spec (p); v = jlimit (s.min, s.max, v); if (! isDial (s)) v = std::round (v);
    if (isDial (s)) o_.touched = o_.picked = p; if (v == now (p)) return; o_.ctx.set (p, v); o_.refresh();
}
void Stage::home (int p) { if (p >= 0) put (p, spec (p).def); }

float Stage::numbers (Graphics& g, Rectangle<float> a, const std::vector<int>& params, const StringArray& names, float lit) const
{
    a = a.withHeight (jlimit (33.0f, 47.0f, a.getHeight())); const float tall = a.getHeight() - 17.0f, from = a.getRight(); const auto small = theme::font (jlimit (12.0f, 15.0f, tall * 0.55f));
    for (size_t i = params.size(); i-- > 0;)
    {
        const int p = params[i]; if (p < 0) continue;
        auto [number, unit] = valueParts (spec (p), now (p)); if (number.isEmpty()) std::swap (number, unit); if (spec (p).name.ends_with (" cm")) { number = String (now (p), 1); unit = "cm"; }
        const bool dots = light::canDot (number); const float nw = dots ? light::dotsWidth (number, tall) : GlyphArrangement::getStringWidth (theme::strong (tall * 0.72f), number) + 2.0f, uw = unit.isEmpty() ? 0.0f : GlyphArrangement::getStringWidth (small, unit) + 6.0f;
        const auto name = names[(int) i]; const float w = jmax (nw + uw, GlyphArrangement::getStringWidth (theme::caption(), name) + 4.0f); if (w > a.getWidth()) break;
        auto c = a.removeFromRight (w); a.removeFromRight (22.0f); theme::write (g, name, c.removeFromTop (15.0f), theme::caption(), theme::faint.withMultipliedAlpha (lit)); c.removeFromTop (2.0f);
        const auto white = Colours::white.withAlpha (lit); if (dots) light::dots (g, number, c.removeFromLeft (nw), white); else theme::write (g, number, c.removeFromLeft (nw), theme::strong (tall * 0.72f), white);
        const bool raised = unit == String::fromUTF8 ("\xc2\xb0"); if (uw > 0.0f) theme::write (g, unit, raised ? c.withTrimmedLeft (3.0f).withHeight (small.getHeight() * 0.8f) : c.withTrimmedLeft (6.0f).withTop (c.getBottom() - small.getHeight() * 1.02f), small, white.withMultipliedAlpha (0.8f));
    }
    return from - a.getRight();
}

// ---- for the keyboard and for screen readers
Stage::Grip::Grip() { setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); setInterceptsMouseClicks (false, false); }
void Stage::Grip::focusGained (FocusChangeType) { if (onFocus) onFocus(); if (auto* p = getParentComponent()) p->repaint(); }
void Stage::Grip::focusLost (FocusChangeType)   { if (auto* p = getParentComponent()) p->repaint(); }

std::unique_ptr<AccessibilityHandler> Stage::Grip::createAccessibilityHandler()
{
    struct Value : AccessibilityValueInterface
    {
        explicit Value (Grip& g) : g_ (g) {}
        int param() const { return g_.leads && g_.owner != nullptr ? g_.leads() : -1; }
        bool isReadOnly() const override { return param() < 0; }
        double getCurrentValue() const override { const int p = param(); return p < 0 ? 0.0 : (double) g_.owner->ctx.get (p); }
        String getCurrentValueAsString() const override { return g_.says ? g_.says() : String(); }
        void setValue (double v) override { if (const int p = param(); p >= 0) { const auto& s = g_.owner->ctx.params()[(size_t) p]; g_.owner->ctx.set (p, jlimit (s.min, s.max, (float) v)); g_.owner->refresh(); } }
        void setValueAsString (const String& s) override { setValue (s.getDoubleValue()); }
        AccessibleValueRange getRange() const override { const int p = param(); if (p < 0) return {}; const auto& s = g_.owner->ctx.params()[(size_t) p]; return { { (double) s.min, (double) s.max }, jmax (0.01, (double) (s.max - s.min) / 100.0) }; }
        Grip& g_;
    };
    return std::make_unique<AccessibilityHandler> (*this, AccessibilityRole::slider, AccessibilityActions(), AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
}
} // namespace device
