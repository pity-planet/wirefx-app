#include "Material.h"
#include "../Kinds.h"
#include "../Light.h"

#include <map>

using namespace juce;

namespace material
{
namespace
{
constexpr int kTile = 256;
uint32 hash (uint32 x) noexcept { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16); }

// Smooth noise that repeats after one tile.
float noise (float u, float v, int nx, int ny, uint32 seed) noexcept
{
    const float x = u * (float) nx, y = v * (float) ny; const int xi = (int) std::floor (x), yi = (int) std::floor (y);
    const float fx = ease (x - (float) xi), fy = ease (y - (float) yi);
    const auto at = [&] (int a, int b) { a = ((a % nx) + nx) % nx; b = ((b % ny) + ny) % ny; return (float) (hash ((uint32) a * 374761393u + (uint32) b * 668265263u + seed) & 0xffff) / 65535.0f; };
    return jmap (fy, jmap (fx, at (xi, yi), at (xi + 1, yi)), jmap (fx, at (xi, yi + 1), at (xi + 1, yi + 1)));
}

float height (Finish f, float u, float v) noexcept
{
    constexpr float pi = MathConstants<float>::pi;
    if (f == Finish::hammered) { const float n = noise (u, v, 44, 44, 11) * 0.7f + noise (u, v, 90, 90, 12) * 0.3f; return 1.15f * n * n; }
    if (f == Finish::brushed)  return 0.55f * noise (u, v, 5, 200, 21) + 0.35f * noise (u, v, 11, 256, 22);
    if (f == Finish::grained)  return 1.5f * std::abs (noise (u, v, 40, 40, 31) - 0.5f) + std::abs (noise (u, v, 83, 83, 32) - 0.5f);
    if (f == Finish::woven)    { const float a = std::sin (2 * pi * u * 42.0f), b = std::sin (2 * pi * v * 42.0f); return 0.55f * (a * b > 0.0f ? std::abs (a) : std::abs (b)) + 0.25f * noise (u, v, 128, 128, 41); }
    if (f == Finish::wood)     { const float warp = noise (u, v, 2, 7, 51) * 2.4f + noise (u, v, 4, 24, 52) * 0.5f; return 0.8f * std::abs (std::sin ((v * 9.0f + warp) * pi)) + 0.4f * noise (u, v, 3, 190, 53); }
    return 0.10f * noise (u, v, 96, 96, 3);
}

Rectangle<float> disc (Point<float> c, float r) { return Rectangle<float> (2 * r, 2 * r).withCentre (c); }

void softDisc (Graphics& g, Point<float> c, float r, float alpha, float solid)
{
    ColourGradient d (Colours::black.withAlpha (alpha), c.x, c.y, Colours::transparentBlack, c.x + r, c.y, true); d.addColour (solid, Colours::black.withAlpha (alpha * 0.68f));
    g.setGradientFill (d); g.fillEllipse (disc (c, r));
}

void surface (Graphics& g, Rectangle<float> a, const Path& p, Colour c, Finish f)
{
    // Matte: one even colour that is a little lighter where the light comes from.
    ignoreUnused (f); g.setGradientFill (ColourGradient (c.brighter (0.07f), a.getX(), a.getY(), c.darker (0.13f), a.getX(), a.getBottom(), false)); g.fillPath (p);
}

void rim (Graphics& g, Rectangle<float> a, float r, float light, float dark)
{
    ignoreUnused (dark); g.setGradientFill (ColourGradient (Colours::white.withAlpha (light * 0.38f), a.getX(), a.getY(), Colours::transparentWhite, a.getX(), a.getCentreY(), false));
    g.strokePath (theme::smooth (a.reduced (0.5f), r - 0.5f), PathStrokeType (1.0f));
}
} // namespace

const Image& relief (Finish f)
{
    static std::array<Image, 6> tiles; auto& t = tiles[(size_t) f];
    if (t.isNull())
    {
        t = Image (Image::ARGB, kTile, kTile, true); Image::BitmapData px (t, Image::BitmapData::writeOnly);
        const float strength = 0.35f * (f == Finish::brushed ? 0.42f : f == Finish::enamel || f == Finish::wood ? 0.5f : 0.75f), d = 1.0f / kTile;
        for (int y = 0; y < kTile; ++y) for (int x = 0; x < kTile; ++x)
        {
            const float u = (float) x * d, v = (float) y * d, slope = (height (f, u + d, v + d) - height (f, u - d, v - d)) * strength;
            px.setPixelColour (x, y, slope > 0.0f ? Colours::white.withAlpha (jmin (0.34f, slope)) : Colours::black.withAlpha (jmin (0.42f, -slope)));
        }
    }
    return t;
}

Skin skinFor (const mr::EffectInfo& info) { return { Colour (0xff171717), light::colour ((light::Hue) hueOf (info.id), 0.86f), Colour (0xff141416), Colours::white, Finish::enamel, 0 }; }

void body (Graphics& g, Rectangle<float> a, float r, const Skin& s, float) { light::object (g, theme::smooth (a, r), a, s.body); }
void plate (Graphics& g, Rectangle<float> a, float r, Colour c, Finish)    { light::object (g, theme::smooth (a, r), a, c); }

void recess (Graphics& g, Rectangle<float> a, float r, Colour) { theme::fill (g, a, r, Colours::black.withAlpha (0.42f)); }

void glass (Graphics&, Rectangle<float>, float) {}                 // displays are flat now

void screw (Graphics&, Point<float>, float, float) {}              // nothing is held together by them any more

void lamp (Graphics& g, Point<float> c, float r, Colour colour, float b)
{
    b = jlimit (0.0f, 1.0f, b);
    if (b > 0.02f) { const float R = r * (2.2f + 1.4f * b); g.setGradientFill (ColourGradient (colour.withAlpha (0.42f * b), c.x, c.y, colour.withAlpha (0.0f), c.x + R, c.y, true)); g.fillEllipse (disc (c, R)); }
    g.setColour (Colours::black.withAlpha (0.35f).interpolatedWith (colour.interpolatedWith (Colours::white, 0.25f), b)); g.fillEllipse (disc (c, r));
}

// A knob from above: one dark disc, one white line.
void cap (Graphics& g, Point<float> c, float r, float angle, const Skin& s, float lift)
{
    g.setColour (s.cap.brighter (0.10f * jlimit (0.0f, 1.0f, lift))); g.fillEllipse (disc (c, r)); const float w = jmax (2.2f, r * 0.10f); Path mark; mark.addRoundedRectangle (-w * 0.5f, -r * 0.94f, w, r * 0.50f, w * 0.5f);
    g.setColour (s.cap.getPerceivedBrightness() > 0.55f ? theme::night : Colours::white); g.fillPath (mark, AffineTransform::rotation (angle).translated (c));
}
void button (Graphics& g, Point<float> c, float r, float pressed) { g.setColour (Colours::white.withAlpha (0.16f + 0.2f * pressed)); g.fillEllipse (disc (c, r)); g.setColour (Colours::white.withAlpha (0.8f)); g.drawEllipse (disc (c, r * 0.62f), 1.6f); }
} // namespace material
