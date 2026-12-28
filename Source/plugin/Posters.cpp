#include "Posters.h"

#include "BrandFiles.h"

#include <array>
#include <map>

namespace brand
{
using namespace juce;
namespace
{
const char* data (const char* file, int& size)
{
    for (int i = 0; i < brandfiles::namedResourceListSize; ++i) if (String (brandfiles::originalFilenames[i]) == file) return brandfiles::getNamedResource (brandfiles::namedResourceList[i], size);
    size = 0; return nullptr;
}
struct Drawn { std::unique_ptr<Drawable> picture; Rectangle<float> box; };
const Drawn& drawn (Mark m)
{
    static std::map<Mark, Drawn> kept; auto& d = kept[m]; if (d.picture != nullptr) return d;
    static constexpr const char* files[] { "yhk-dark.svg", "yhk-wire-dark.svg", "yhk-web-dark.svg", "yhk-wild-dark.svg", "yhk-way-dark.svg", "yhk-weave-dark.svg", "yhk-work-dark.svg" };
    int size = 0; if (const char* text = data (files[(size_t) m], size)) { d.picture = Drawable::createFromSVGString (String::fromUTF8 (text, size)); if (d.picture != nullptr) d.box = d.picture->getDrawableBounds(); }
    return d;
}
struct Poster { const char* file; const char* name; };
constexpr Poster kPosters[] {
    { "03-wirefx-echo.jpg", "Echo" }, { "02-wirefx-glitch.jpg", "Glitch" }, { "04-wirefx-six-effects.jpg", "Six effects" }, { "05-wirefx-xerox.jpg", "Xerox, pushed" },
    { "06-wire-neon.jpg", "Neon" }, { "07-wire-knot.jpg", "Knot" }, { "08-wire-signal.jpg", "Signal" }, { "09-wire-scanlines.jpg", "Scan lines" },
    { "10-yhk-layers.jpg", "Layers" }, { "11-yhk-solid.jpg", "Solid" }, { "12-yhk-chrome.jpg", "Chrome" }, { "13-yhk-sunlight.jpg", "Sunlight" }, { "14-yhk-xerox.jpg", "Xerox, pulled" }, { "15-six-branches.jpg", "Six branches" } };      // the first one also stands beside the first questions
} // namespace

float widthOf (Mark m, float height) { const auto& d = drawn (m); return d.box.isEmpty() ? 0.0f : height * d.box.getWidth() / d.box.getHeight(); }
float drawMark (Graphics& g, Mark m, Rectangle<float> area, float alpha)
{
    const auto& d = drawn (m); if (d.picture == nullptr) return 0.0f; const float wide = widthOf (m, area.getHeight());
    d.picture->drawWithin (g, area.withWidth (wide), RectanglePlacement (RectanglePlacement::centred), alpha); return wide;
}

int posters() { return (int) std::size (kPosters); }
String posterName (int i) { return kPosters[(size_t) jlimit (0, posters() - 1, i)].name; }
int posterNamed (const String& name) { for (int i = 0; i < posters(); ++i) if (name == kPosters[i].name) return i; return -1; }
// Every kind of sound has its cover, as records have.
int coverOf (const String& kind)
{
    static constexpr std::pair<const char*, const char*> all[] { { "Clean", "Sunlight" }, { "Acoustic", "Sunlight" }, { "Crunch", "Solid" }, { "High gain", "Xerox, pushed" }, { "Fuzz", "Xerox, pulled" }, { "Lead", "Neon" }, { "Chorus and movement", "Knot" }, { "Echo", "Echo" }, { "Ambient", "Layers" }, { "Shoegaze", "Glitch" }, { "Bass", "Signal" }, { "Voice", "Scan lines" }, { "Keys", "Chrome" }, { "First sounds", "Six effects" } };
    for (const auto& [k, p] : all) if (kind == k) return posterNamed (p); return -1;
}
namespace { Image unpacked (int i) { int size = 0; if (const char* d = data (kPosters[(size_t) i].file, size)) return ImageFileFormat::loadFrom (d, (size_t) size); return {}; } }
const Image& poster (int i)
{
    static std::array<Image, std::size (kPosters)> kept; i = jlimit (0, posters() - 1, i); auto& im = kept[(size_t) i]; if (im.isNull()) im = unpacked (i); return im;
}
Rectangle<float> posterIn (int i, Rectangle<float> area)
{
    // Two shapes: upright sheets and nearly square ones. Nothing has to be unpacked to know which.
    const auto name = String (kPosters[(size_t) jlimit (0, posters() - 1, i)].name); const bool square = name == "Six effects" || name == "Signal" || name == "Layers"; const float w = square ? 1031.0f : 997.0f, h = square ? 1000.0f : 1300.0f, k = jmin (area.getWidth() / w, area.getHeight() / h); return area.withSizeKeepingCentre (w * k, h * k);
}
Rectangle<float> drawCover (Graphics& g, int i, Rectangle<float> area, float corner)
{
    if (! isPositiveAndBelow (i, posters()) || area.getHeight() < 8.0f) return {}; const auto at = posterIn (i, area); const float scale = jlimit (1.0f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor()); const int w = roundToInt (at.getWidth() * scale), h = roundToInt (at.getHeight() * scale);
    // Made small once in good quality and then only copied.
    static std::map<std::tuple<int, int, int>, Image> kept; if (kept.size() > 40) kept.clear(); auto& im = kept[{ i, w, h }];
    if (im.isNull()) { im = unpacked (i); if (im.isNull()) return {}; while (im.getWidth() > 2 * w) im = im.rescaled (im.getWidth() / 2, im.getHeight() / 2, Graphics::highResamplingQuality); im = im.rescaled (w, h, Graphics::highResamplingQuality); }
    Graphics::ScopedSaveState keep (g); Path round; round.addRoundedRectangle (at, corner); g.reduceClipRegion (round); g.setOpacity (1.0f); g.drawImage (im, at); return at;
}
Rectangle<float> drawPoster (Graphics& g, int i, Rectangle<float> area, float corner)
{
    const auto& im = poster (i); if (im.isNull() || area.isEmpty()) return {}; const float k = jmin (area.getWidth() / (float) im.getWidth(), area.getHeight() / (float) im.getHeight()); const auto at = area.withSizeKeepingCentre ((float) im.getWidth() * k, (float) im.getHeight() * k);
    Graphics::ScopedSaveState keep (g); Path round; round.addRoundedRectangle (at, corner); g.reduceClipRegion (round); g.setImageResamplingQuality (Graphics::highResamplingQuality); g.drawImage (im, at); return at;
}
} // namespace brand
