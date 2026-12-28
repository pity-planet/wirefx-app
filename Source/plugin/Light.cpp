#include "Light.h"

#include <map>

using namespace juce;

namespace light
{
namespace
{
float around (float from, float to) { return std::fmod (std::fmod (to - from, 360.0f) + 540.0f, 360.0f) - 180.0f; }
float lightness (float t) { return 0.85f * std::pow (t, 0.75f); }
float strength (float t)  { return t < 0.72f ? 1.0f - 0.75f * std::pow ((0.72f - t) / 0.72f, 2.2f) : 1.0f - 0.5f * std::pow ((t - 0.72f) / 0.28f, 2.0f); }
float degrees (const std::array<float, 4>& h, float t) { const float a = around (h[1], h[0]), c = around (h[1], h[2]), pull = -(a + c) * 0.5f; return h[1] + (1 - t) * (1 - t) * a + 2 * t * (1 - t) * pull + t * t * c; }
Rgb linear (float L, float c, float h)
{
    const float a = std::cos (h) * c, b = std::sin (h) * c, l = std::pow (L + 0.3963377774f * a + 0.2158037573f * b, 3.0f), m = std::pow (L - 0.1055613458f * a - 0.0638541728f * b, 3.0f), s = std::pow (L - 0.0894841775f * a - 1.291485548f * b, 3.0f);
    return { 4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s, -1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s, -0.0041960863f * l - 0.7034186147f * m + 1.707614701f * s };
}
float gamma (float v) { return v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow (v, 1.0f / 2.4f) - 0.055f; }
const std::array<Rgb, 513>& ladder (Hue h)
{
    static std::map<Hue, std::array<Rgb, 513>> all; auto& l = all[h]; if (l[512][0] == 0.0f) for (size_t i = 0; i < l.size(); ++i) l[i] = colourAt (h, (float) i / 512.0f); return l;
}
} // namespace

Rgb colourAt (Hue hue, float t)
{
    t = jlimit (0.0f, 1.0f, t); const auto& k = tint (hue); const float L = lightness (t), C = strength (t) * k[3], h = degreesToRadians (degrees (k, t)); if (L < 0.004f) return {};
    // Close to the strongest a screen can show it bends off instead of being cut: a cut is seen as a ring.
    float most = 0.0f, over = 0.4f; for (int i = 0; i < 16; ++i) { const float c = (most + over) * 0.5f; const auto v = linear (L, c, h); if (std::all_of (v.begin(), v.end(), [] (float x) { return x >= 0.0f && x <= 1.0f; })) most = c; else over = c; }
    const float c = C / std::pow (1.0f + std::pow (C / jmax (1.0e-4f, most), 4.0f), 0.25f); auto v = linear (L, c, h); for (auto& x : v) x = gamma (jlimit (0.0f, 1.0f, x)) * 255.0f; return v;
}
Colour colour (Hue h, float t) { const auto c = colourAt (h, t); return Colour ((uint8) roundToInt (c[0]), (uint8) roundToInt (c[1]), (uint8) roundToInt (c[2])); }

Image field (Hue hue, int width, int height, const Field& f, float scale)
{
    const int w = jmax (1, roundToInt ((float) width * scale)), h = jmax (1, roundToInt ((float) height * scale)); Image im (Image::RGB, w, h, false); Image::BitmapData px (im, Image::BitmapData::writeOnly); const auto& steps = ladder (hue);
    const float tx = f.tailX / f.rx, ty = f.tailY / f.ry, ax = f.x / f.rx - tx, ay = f.y / f.ry - ty, length = ax * ax + ay * ay, drawn = jmin (1.0f, std::sqrt (length) / 1.4f), slim = 1.0f - 0.18f * drawn; uint32 grain = 0x9e3779b9u;
    for (int j = 0; j < h; ++j)
    {
        const float qy = ((float) j + 0.5f) / scale / f.ry - ty; auto* line = px.getLinePointer (j);
        for (int i = 0; i < w; ++i)
        {
            const float qx = ((float) i + 0.5f) / scale / f.rx - tx, s = length > 1.0e-6f ? jlimit (0.0f, 1.0f, (qx * ax + qy * ay) / length) : 1.0f, dx = qx - s * ax, dy = qy - s * ay, wide = slim * (1.0f - 0.34f * drawn * (1.0f - s)), u2 = (dx * dx + dy * dy) / (wide * wide);
            const float v = u2 >= 1.0f ? 0.0f : f.glow * std::pow (1.0f - u2, 1.2f) * (1.0f - 0.6f * drawn * (1.0f - s)), at = jlimit (0.0f, 511.0f, v * 512.0f); const int k = (int) at; const float part = at - (float) k;
            auto* p = (PixelRGB*) (line + i * px.pixelStride); uint8 out[3]; for (size_t c = 0; c < 3; ++c) { grain ^= grain << 13; grain ^= grain >> 17; grain ^= grain << 5; const float x = steps[(size_t) k][c] + (steps[(size_t) k + 1][c] - steps[(size_t) k][c]) * part; out[c] = (uint8) jlimit (0.0f, 255.0f, x + (x > 0.05f ? (float) (grain & 0xffff) / 65536.0f : 0.0f)); }
            p->setARGB (255, out[0], out[1], out[2]);
        }
    }
    return im;
}

void surface (Graphics& g, Rectangle<float> a, float r, Hue hue, Field f, bool keep)
{
    const int w = roundToInt (a.getWidth()), h = roundToInt (a.getHeight()); if (w < 2 || h < 2) return; Path p; const float most = jmin (a.getWidth(), a.getHeight()) * 0.5f; r = jmin (r, most);
    {   // the corner of the whole app: its curve begins gently
        const float d = jmin (1.3f * r, most), k = (4.0f * d - 8.0f * 0.29289f * r) / 3.0f, x0 = a.getX(), y0 = a.getY(), x1 = a.getRight(), y1 = a.getBottom(); p.startNewSubPath (x0 + d, y0); p.lineTo (x1 - d, y0); p.cubicTo (x1 - d + k, y0, x1, y0 + d - k, x1, y0 + d); p.lineTo (x1, y1 - d); p.cubicTo (x1, y1 - d + k, x1 - d + k, y1, x1 - d, y1); p.lineTo (x0 + d, y1); p.cubicTo (x0 + d - k, y1, x0, y1 - d + k, x0, y1 - d); p.lineTo (x0, y0 + d); p.cubicTo (x0, y0 + d - k, x0 + d - k, y0, x0 + d, y0); p.closeSubPath();
    }
    if (f.glow < 0.02f) { g.setColour (Colours::black); g.fillPath (p); return; }
    const float scale = keep ? jmin (1.0f, 420.0f / (float) jmax (w, h)) : jmin (0.5f, 240.0f / (float) jmax (w, h)); Image im;
    if (keep)
    {
        static std::map<String, Image> kept; f.glow = std::round (f.glow * 48.0f) / 48.0f; const auto key = String ((int) hue) + "/" + String (w) + "x" + String (h) + "/" + String (roundToInt (f.x)) + "," + String (roundToInt (f.y)) + "," + String (roundToInt (f.rx)) + "," + String (roundToInt (f.ry)) + "@" + String (f.glow, 3);
        if (kept.size() > 600) kept.clear(); auto& k = kept[key]; if (k.isNull()) { f.tailX = f.x; f.tailY = f.y; k = field (hue, w, h, f, scale); } im = k;
    }
    else im = field (hue, w, h, f, scale);
    g.setFillType (FillType (im, AffineTransform::scale (1.0f / scale).translated (a.getX(), a.getY()))); g.fillPath (p);
}

// The body of a device: its own colour under one large lamp above on the left, deep in the far corner. No edge, no gloss.
Image objectLight (Colour c, int width, int height, float scale)
{
    const int w = jmax (1, roundToInt ((float) width * scale)), h = jmax (1, roundToInt ((float) height * scale)); Image im (Image::RGB, w, h, false); Image::BitmapData px (im, Image::BitmapData::writeOnly); uint32 grain = 0x9e3779b9u;
    const auto lin = [] (float v) { return v <= 0.04045f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); }; const float base[] { lin (c.getFloatRed()), lin (c.getFloatGreen()), lin (c.getFloatBlue()) };
    for (int j = 0; j < h; ++j)
    {
        auto* line = px.getLinePointer (j);
        for (int i = 0; i < w; ++i)
        {
            const float x = ((float) i + 0.5f) / (float) w - 0.34f, y = ((float) j + 0.5f) / (float) h - 0.22f, u2 = jmin (1.0f, (x * x + y * y) / 1.10f), v = std::pow (1.0f - u2, 1.2f), shade = 0.34f + 0.78f * v, pale = 0.10f * v * v; auto* p = (PixelRGB*) (line + i * px.pixelStride); uint8 out[3];
            for (int k = 0; k < 3; ++k) { grain ^= grain << 13; grain ^= grain >> 17; grain ^= grain << 5; const float s = gamma (jlimit (0.0f, 1.0f, base[k] * shade + pale * (0.25f + 0.75f * base[k]) * 0.5f)) * 255.0f; out[k] = (uint8) jlimit (0.0f, 255.0f, s + (float) (grain & 0xffff) / 65536.0f); }
            p->setARGB (255, out[0], out[1], out[2]);
        }
    }
    return im;
}
void object (Graphics& g, const Path& p, Rectangle<float> a, Colour c)
{
    const int w = roundToInt (a.getWidth()), h = roundToInt (a.getHeight()); if (w < 2 || h < 2) return; const float scale = jmin (1.0f, 480.0f / (float) jmax (w, h)); static std::map<String, Image> kept; if (kept.size() > 400) kept.clear(); auto& im = kept[c.toString() + String (w) + "x" + String (h)]; if (im.isNull()) im = objectLight (c, w, h, scale);
    g.setFillType (FillType (im, AffineTransform::scale (1.0f / scale).translated (a.getX(), a.getY()))); g.fillPath (p);
}

bool Moving::step (float seconds)
{
    if (calm) { const bool was = fx_ != rest.x || fy_ != rest.y; settle(); return was; }
    const int n = jmax (1, (int) std::ceil (seconds / 0.008f)); const float t = seconds / (float) n; bool moving = false;
    const auto end = [&] (float& x, float& y, float& vx, float& vy, float stiff, float damp) { for (int i = 0; i < n; ++i) { vx += ((rest.x - x) * stiff - vx * damp) * t; x += vx * t; vy += ((rest.y - y) * stiff - vy * damp) * t; y += vy * t; } moving = moving || std::hypot (rest.x - x, rest.y - y) > 0.4f || std::hypot (vx, vy) > 3.0f; };
    end (fx_, fy_, fvx_, fvy_, 165.0f, 21.0f); end (tx_, ty_, tvx_, tvy_, 48.0f, 12.4f); if (! moving) settle(); return moving;
}
Field Moving::now() const
{
    auto f = rest; f.x = fx_; f.y = fy_; f.tailX = tx_; f.tailY = ty_; const float length = std::hypot (fx_ - tx_, fy_ - ty_); f.glow = rest.glow + (full - rest.glow) * (1.0f - std::exp (-3.2f * length / (rest.rx + rest.ry))); return f;
}

// ---- numbers in dots. Drawn by hand for this app on 5 x 9 places.
namespace
{
const char* const* glyph (juce_wchar c)
{
    static const std::map<juce_wchar, std::array<const char*, 9>> all {
        { '0', { " ### ", "#   #", "#   #", "#   #", "#   #", "#   #", "#   #", "#   #", " ### " } }, { '1', { "  #", " ##", "# #", "  #", "  #", "  #", "  #", "  #", "  #" } },
        { '2', { " ### ", "#   #", "    #", "    #", "   # ", "  #  ", " #   ", "#    ", "#####" } }, { '3', { " ### ", "#   #", "    #", "    #", "  ## ", "    #", "    #", "#   #", " ### " } },
        { '4', { "   # ", "  ## ", " # # ", " # # ", "#  # ", "#  # ", "#####", "   # ", "   # " } }, { '5', { "#####", "#    ", "#    ", "#### ", "    #", "    #", "    #", "#   #", " ### " } },
        { '6', { "  ## ", " #   ", "#    ", "#### ", "#   #", "#   #", "#   #", "#   #", " ### " } }, { '7', { "#####", "    #", "    #", "   # ", "   # ", "  #  ", "  #  ", " #   ", " #   " } },
        { '8', { " ### ", "#   #", "#   #", "#   #", " ### ", "#   #", "#   #", "#   #", " ### " } }, { '9', { " ### ", "#   #", "#   #", "#   #", "#   #", " ####", "    #", "   # ", " ##  " } },
        { '.', { " ", " ", " ", " ", " ", " ", " ", " ", "#" } }, { ':', { " ", " ", " ", "#", " ", " ", "#", " ", " " } }, { '-', { "   ", "   ", "   ", "   ", "###", "   ", "   ", "   ", "   " } }, { '+', { "   ", "   ", "   ", " # ", "###", " # ", "   ", "   ", "   " } }, { ' ', { "  ", "  ", "  ", "  ", "  ", "  ", "  ", "  ", "  " } } };
    const auto i = all.find (c == 0x2212 ? '-' : c); return i == all.end() ? nullptr : i->second.data();
}
}
bool canDot (const String& s) { return s.isNotEmpty() && std::all_of (s.begin(), s.end(), [] (juce_wchar c) { return glyph (c) != nullptr; }); }
float dotsWidth (const String& s, float height) { const float step = height / 9.0f; float w = 0.0f; for (const auto c : s) if (const auto* k = glyph (c)) w += ((float) std::strlen (k[0]) + 1.0f) * step; return jmax (0.0f, w - step); }
void dots (Graphics& g, const String& s, Rectangle<float> a, Colour c, Justification j)
{
    float height = a.getHeight(); if (const float w = dotsWidth (s, height); w > a.getWidth() && w > 0.0f) height *= a.getWidth() / w; const float step = height / 9.0f, d = step * (step < 2.2f ? 1.04f : 0.82f), w = dotsWidth (s, height);
    float x = j.testFlags (Justification::horizontallyCentred) ? a.getCentreX() - w * 0.5f : j.testFlags (Justification::right) ? a.getRight() - w : a.getX(); const float y = a.getCentreY() - height * 0.5f; Path p;
    for (const auto ch : s) if (const auto* k = glyph (ch)) { const int n = (int) std::strlen (k[0]); for (int r = 0; r < 9; ++r) for (int i = 0; i < n; ++i) if (k[r][i] == '#') p.addEllipse (x + ((float) i + 0.5f) * step - d * 0.5f, y + ((float) r + 0.5f) * step - d * 0.5f, d, d); x += (float) (n + 1) * step; }
    g.setColour (c); g.fillPath (p);
}
} // namespace light
