// What the hand holds, as plain shapes: every form in two or three tones of its colour, with straight edges and lines, no blur and no gradient.
#include "Front.h"

using namespace juce;

namespace device
{
static Colour up (Colour c, float t) { return c.interpolatedWith (Colours::white, t); } static Colour down (Colour c, float t) { return c.interpolatedWith (Colours::black, t); }
static Rectangle<float> disc (Point<float> c, float r) { return Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c); }

// A wheel with teeth: `deep` is how far they go in, as a part of the radius.
static Path toothed (Point<float> c, float r, int teeth, float deep) { Path p; for (int i = 0; i < teeth * 2; ++i) { const auto q = c.getPointOnCircumference (i % 2 == 0 ? r : r * (1.0f - deep), MathConstants<float>::pi * (float) i / (float) teeth); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); } p.closeSubPath(); return p; }
// Turned metal: two light wedges across the disc and fine rings.
static void turnedMetal (Graphics& g, Point<float> c, float r, Colour metal)
{
    g.setColour (metal); g.fillEllipse (disc (c, r)); g.setColour (up (metal, 0.38f)); for (const float at : { 0.7f, 0.7f + MathConstants<float>::pi }) { Path p; p.addPieSegment (disc (c, r), at - 0.42f, at + 0.42f, 0.0f); g.fillPath (p); } g.setColour (down (metal, 0.16f)); for (const float at : { 0.7f + MathConstants<float>::halfPi, 0.7f + 1.5f * MathConstants<float>::pi }) { Path p; p.addPieSegment (disc (c, r), at - 0.36f, at + 0.36f, 0.0f); g.fillPath (p); } g.setColour (down (metal, 0.30f)); g.drawEllipse (disc (c, r).reduced (0.5f), 1.0f); if (r > 9.0f) { g.setColour (down (metal, 0.14f)); g.drawEllipse (disc (c, r * 0.55f), 0.8f); }
}

void Front::metal (Graphics& g, Point<float> c, float r, Colour m) { turnedMetal (g, c, r, m); }
void Front::knob (Graphics& g, Point<float> c, float r, float k, Cap how, Colour cap, Colour top, Colour mark, bool hot) const
{
    if (hot) { cap = up (cap, 0.14f); top = up (top, 0.10f); } const auto pointer = [&] (float from, float to, float w, Colour col) { g.setColour (col); g.drawLine ({ c.getPointOnCircumference (r * from, k), c.getPointOnCircumference (r * to, k) }, w); }; const float thick = jlimit (1.8f, 4.0f, r * 0.14f);
    switch (how)
    {
        case Cap::ribbed: { g.setColour (down (cap, 0.35f)); g.fillPath (toothed (c, r, 26, 0.07f)); g.setColour (up (cap, 0.10f)); g.strokePath (toothed (c, r * 0.99f, 26, 0.07f), PathStrokeType (0.8f)); g.setColour (up (top, 0.05f)); g.fillEllipse (disc (c, r * 0.76f)); g.setColour (up (top, 0.24f)); g.drawEllipse (disc (c, r * 0.76f), 1.0f); pointer (0.10f, 0.98f, thick, mark); break; }
        case Cap::skirted:
        {
            Path nose; nose.startNewSubPath (c.getPointOnCircumference (r * 1.17f, k)); nose.lineTo (c.getPointOnCircumference (r * 0.92f, k - 0.30f)); nose.lineTo (c.getPointOnCircumference (r * 0.92f, k + 0.30f)); nose.closeSubPath(); g.setColour (cap); g.fillPath (nose); g.fillPath (toothed (c, r, 10, 0.05f)); g.setColour (up (cap, 0.18f)); g.strokePath (toothed (c, r * 0.98f, 10, 0.05f), PathStrokeType (0.8f)); g.setColour (up (cap, 0.10f)); g.fillEllipse (disc (c, r * 0.72f)); turnedMetal (g, c, r * 0.54f, top); pointer (0.60f, 1.10f, jmin (thick, 2.6f), mark); break;
        }
        case Cap::silver: { g.setColour (down (cap, 0.42f)); g.fillPath (toothed (c, r, 30, 0.08f)); g.setColour (up (cap, 0.12f)); g.strokePath (toothed (c, r * 0.97f, 30, 0.08f), PathStrokeType (0.8f)); turnedMetal (g, c, r * 0.76f, top); pointer (0.30f, 0.97f, thick, Colour (0xff151515)); break; }
        case Cap::wedge: { g.setColour (down (cap, 0.30f)); g.fillEllipse (disc (c, r)); g.setColour (up (cap, 0.06f)); g.fillEllipse (disc (c, r * 0.88f)); Path w; w.startNewSubPath (c.getPointOnCircumference (r * 0.12f, k)); w.lineTo (c.getPointOnCircumference (r * 0.96f, k - 0.15f)); w.lineTo (c.getPointOnCircumference (r * 0.96f, k + 0.15f)); w.closeSubPath(); g.setColour (mark); g.fillPath (w); break; }
        case Cap::bar:
        {
            g.setColour (Colours::black.withAlpha (0.45f)); g.drawEllipse (disc (c, r + 1.0f), 1.2f); g.setColour (down (cap, 0.10f)); g.fillEllipse (disc (c, r)); g.setColour (down (cap, 0.45f)); g.drawEllipse (disc (c, r).reduced (0.5f), 1.0f); Path b; b.addRoundedRectangle (Rectangle<float> (r * 0.72f, r * 1.84f).withCentre ({ 0.0f, 0.0f }), 2.0f); const auto turn = AffineTransform::rotation (k).translated (c.x, c.y); g.setColour (up (cap, 0.40f)); g.fillPath (b, turn); g.setColour (down (cap, 0.55f)); g.strokePath (b, PathStrokeType (1.0f), turn); Path half; half.addRectangle (0.0f, -r * 0.90f, r * 0.34f, r * 1.80f); g.setColour (down (cap, 0.12f)); g.fillPath (half, turn); pointer (0.40f, 0.90f, thick, mark); break;
        }
        default: { g.setColour (down (cap, 0.34f)); g.fillEllipse (disc (c, r)); g.setColour (up (cap, 0.05f)); g.fillEllipse (disc (c, r * 0.86f)); g.setColour (up (cap, 0.24f)); g.drawEllipse (disc (c, r * 0.86f), 1.0f); pointer (0.16f, 0.95f, thick, mark); }
    }
}
void Front::grip (Graphics& g, Rectangle<float> r, bool lying, Colour cap, Colour mark, bool hot) const
{
    if (hot) cap = up (cap, 0.18f); auto one = r, two = r; if (lying) { one = r.withWidth (r.getWidth() * 0.5f); two = r.withTrimmedLeft (r.getWidth() * 0.5f); } else { one = r.withHeight (r.getHeight() * 0.5f); two = r.withTrimmedTop (r.getHeight() * 0.5f); } g.setColour (Colours::black.withAlpha (0.70f)); g.fillRoundedRectangle (r.expanded (1.0f), 1.6f); g.setColour (up (cap, 0.16f)); g.fillRect (one); g.setColour (down (cap, 0.18f)); g.fillRect (two); g.setColour (mark); g.fillRect (lying ? r.withSizeKeepingCentre (jmax (1.6f, r.getWidth() * 0.18f), r.getHeight()) : r.withSizeKeepingCentre (r.getWidth(), jmax (1.6f, r.getHeight() * 0.18f)));
}
void Front::button (Graphics& g, Rectangle<float> r, Colour c, bool lit, bool hot) const
{
    if (! lit) c = down (c, 0.16f); if (hot) c = up (c, 0.20f); const float edge = jlimit (1.0f, 2.5f, r.getHeight() * 0.10f); g.setColour (Colours::black.withAlpha (0.65f)); g.fillRoundedRectangle (r.expanded (1.0f), 2.2f); g.setColour (c); g.fillRoundedRectangle (r, 1.6f); g.setColour (up (c, 0.32f)); g.fillRect (r.withHeight (edge).reduced (1.0f, 0.0f)); g.setColour (down (c, 0.30f)); g.fillRect (r.withTop (r.getBottom() - edge).reduced (1.0f, 0.0f));
}
// The hexagon that holds a jack, and the hole.
void Front::nut (Graphics& g, Point<float> c, float r, Colour metal, bool hot)
{
    if (hot) metal = up (metal, 0.5f); Path p; for (int i = 0; i < 6; ++i) { const auto q = c.getPointOnCircumference (r * 1.12f, MathConstants<float>::pi * (float) i / 3.0f + 0.26f); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); } p.closeSubPath(); g.setColour (down (metal, 0.42f)); g.fillPath (p); g.setColour (metal); g.fillEllipse (disc (c, r * 0.88f)); g.setColour (up (metal, 0.35f)); g.drawEllipse (disc (c, r * 0.80f), 1.0f); g.setColour (Colours::black); g.fillEllipse (disc (c, r * 0.48f));
}
// A toggle switch: a round nut and a lever that leans up, stands, or leans down. where: 1 up, 0, -1 down.
void Front::bat (Graphics& g, Point<float> c, float r, float where, Colour tip, bool hot) const
{
    const Colour metal (0xff9da1a6); g.setColour (Colours::black.withAlpha (0.55f)); g.fillEllipse (disc (c, r + 1.0f)); g.setColour (down (metal, 0.25f)); g.fillEllipse (disc (c, r)); g.setColour (up (metal, 0.20f)); g.drawEllipse (disc (c, r * 0.82f), 1.0f); g.setColour (Colours::black.withAlpha (0.7f)); g.fillEllipse (disc (c, r * 0.46f)); const Point<float> end (c.x, c.y - where * r * 1.35f); Path p; p.startNewSubPath (c.x - r * 0.18f, c.y); p.lineTo (end.x - r * 0.34f, end.y); p.lineTo (end.x + r * 0.34f, end.y); p.lineTo (c.x + r * 0.18f, c.y); p.closeSubPath(); g.setColour (up (metal, hot ? 0.75f : 0.45f)); g.fillPath (p); g.setColour (Colours::black.withAlpha (0.5f)); g.fillEllipse (disc (end, r * 0.46f)); g.setColour (hot ? up (tip, 0.3f) : tip); g.fillEllipse (disc (end, r * 0.38f));
}
void Front::wood (Graphics& g, Rectangle<float> r, Colour c, bool lying)
{
    g.setColour (c); g.fillRect (r); Random q (11); const float across = lying ? r.getHeight() : r.getWidth(), along = lying ? r.getWidth() : r.getHeight(); const int n = jmax (3, (int) (across / 3.5f)); for (int i = 0; i < n; ++i)
    {
        const float at = across * ((float) i + 0.3f + 0.4f * q.nextFloat()) / (float) n, sway = across * 0.10f * (q.nextFloat() - 0.5f); const auto point = [&] (float a, float b) { return lying ? Point<float> (r.getX() + along * a, r.getY() + b) : Point<float> (r.getX() + b, r.getY() + along * a); }; Path p; p.startNewSubPath (point (0.0f, at)); p.cubicTo (point (0.3f, at + sway), point (0.6f, at - sway), point (1.0f, at + sway * 0.5f)); g.setColour (i % 3 == 0 ? up (c, 0.14f) : down (c, 0.16f + 0.16f * q.nextFloat())); g.strokePath (p, PathStrokeType (i % 2 == 0 ? 1.0f : 1.6f));
    }
}
} // namespace device
