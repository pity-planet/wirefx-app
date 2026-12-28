#pragma once
// The one light of a surface (DESIGN_V5 4-2). Every lit surface is black with one field of light
// in it: from black over a deep and a full colour to a pale heart. It points at what matters: the
// chosen thing, the value that is being turned. The sums are those of the design kit.
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

namespace light
{
enum class Hue { ember, coral, rose, lilac, violet, ink, sky, teal, lime, sun, dusk, steel };

// Hue at the far side, in the body and in the heart (degrees in OKLab), and how strong it gets.
inline const std::array<float, 4>& tint (Hue h)
{
    static const std::array<std::array<float, 4>, 12> t { { { 8, 37, 70, 0.215f }, { 338, 22, 50, 0.225f }, { 330, 4, 24, 0.235f }, { 288, 316, 344, 0.2f }, { 276, 291, 312, 0.26f }, { 276, 263, 246, 0.225f },
        { 256, 241, 230, 0.165f }, { 245, 200, 172, 0.135f }, { 208, 152, 128, 0.2f }, { 18, 50, 90, 0.19f }, { 282, 342, 28, 0.165f }, { 265, 242, 224, 0.062f } } };
    return t[(size_t) h];
}
using Rgb = std::array<float, 3>;                                 // 0..255, not yet rounded
Rgb colourAt (Hue, float t);                                      // t 0..1 on the ladder
juce::Colour colour (Hue, float t);

// A device is lit in its own colour: the ladder is made from that colour, dark and pale ones included.
juce::Image objectLight (juce::Colour, int width, int height, float scale);
void object (juce::Graphics&, const juce::Path&, juce::Rectangle<float>, juce::Colour);

// Where the light is and how bright. Drawn out it gets longer, thinner and brighter.
struct Field { float x = 0, y = 0, rx = 1, ry = 1, glow = 0.42f, tailX = 0, tailY = 0; };
juce::Image field (Hue, int width, int height, const Field&, float scale);       // finely grained, so that no bands are seen
// A black shape with its light in it. Still ones are kept.
void surface (juce::Graphics&, juce::Rectangle<float>, float radius, Hue, Field, bool keep = true);

// Two ends on springs: the front is firm, the tail follows. At rest nothing is drawn again.
class Moving
{
public:
    Field rest; float full = 0.9f;
    void settle()                      { fx_ = tx_ = rest.x; fy_ = ty_ = rest.y; fvx_ = fvy_ = tvx_ = tvy_ = 0.0f; }
    void push (float vx, float vy)     { fvx_ += vx; fvy_ += vy; tvx_ += vx * 0.12f; tvy_ += vy * 0.12f; }
    bool step (float seconds);         // whether anything still moves
    Field now() const;
private:
    float fx_ = 0, fy_ = 0, fvx_ = 0, fvy_ = 0, tx_ = 0, ty_ = 0, tvx_ = 0, tvy_ = 0;
};
inline bool calm = false;              // less motion: the light is where it belongs at once

// Numbers that the device measures or sets, in dots (4-4). Digits, point, colon, sign; nothing else.
float dotsWidth (const juce::String&, float height);
void  dots (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Colour, juce::Justification = juce::Justification::centredLeft);
bool  canDot (const juce::String&);
} // namespace light
