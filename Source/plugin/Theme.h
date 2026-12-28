#pragma once
// The look of the interface, after the design kit MR-KIT-5 (numbers: its sections). What is not in
// this file, Light.h and Material.h is not used on any page.
//
//  4-1  The screen is a black device: #000000. Layers are told apart by how much white is mixed in,
//       not by shadows and frames.
//  4-2  One light on a surface. It has the colour of the effect and points at what matters.
//  3-1  One thing leads on a screen. White fill with black lettering: the chosen one of several,
//       and the next thing to do. Nothing else is white.
//  4-4  Numbers that a device measures or sets are drawn in dots, words never.
//  2-7  What cannot be done says why and offers the next step.
//  Space: 4 8 12 16 24 32. Corner of a card 20; inside it 20 minus the gap.
#include <juce_audio_utils/juce_audio_utils.h>

namespace theme
{
using juce::Colour;
inline juce::String ko (const char* utf8) { return juce::String::fromUTF8 (utf8); }

const Colour ground { 0xff000000 }, panel { 0xff000000 }, ink { 0xffffffff }, night { 0xff0a0c11 },       // black; lettering: main, on white
             accent { 0xffffffff }, onText { 0xffffffff }, card { 0xff171717 }, wire { 0xff3a3a3d },
             good { 0xffa9efb4 }, warn { 0xffffd48f }, alarm { 0xffffb6af }, record { 0xffff5a4d };
// These change with the contrast, all of them here and nowhere else.
inline Colour lift { 0xff171717 }, lifted { 0xff2b2b2b },                                                // white mixed in at 9 and 17 %
              dim { 0xffd6d6d6 }, faint { 0xff949494 }, line { 0x21ffffff };                              // lettering: second, notes (7:1 on black)
// High contrast (4-6): the light goes out, everything that can be pressed has an edge, and the quiet words are as clear as
// the others. Who asks for it, the system or the player: Comfort.h.
inline bool contrast = false;
// Less motion: nothing slides, springs or grows, it is there at once.
inline bool still = false;
inline void setContrast (bool on)
{
    contrast = on; dim = Colour (on ? 0xffffffff : 0xffd6d6d6); faint = Colour (on ? 0xffe2e2e2 : 0xff949494); line = Colour (on ? 0xb0ffffff : 0x21ffffff);
}
inline float asleep()                     { return contrast ? 0.78f : 0.57f; }                           // how much of the lettering is left of what is switched off: 4.5:1 for the smallest of it
inline Colour onFill()                    { return juce::Colours::white.withAlpha (0.22f); }
inline Colour field (bool over = false, bool down = false) { return juce::Colours::white.withAlpha (down ? 0.22f : over ? 0.15f : 0.09f); }

// One system of distances and radii.
namespace space { constexpr int xs = 4, s = 8, m = 12, l = 16, xl = 24, xxl = 32; }
constexpr int edge = 16, gutter = 12, pad = 20;                       // of the window, between panels, inside a panel
constexpr int control = 36, controlSmall = 28, controlLarge = 56;     // heights of what can be pressed; large: on stage
constexpr float panelRadius = 20.0f, panelGap = 8.0f, cardRadius = panelRadius - panelGap;   // 12
constexpr float fieldRadius = 10.0f, segmentGap = 3.0f, segmentRadius = fieldRadius + segmentGap; // 13 outside, 10 inside

// Rounded rectangle whose curvature rises gradually. Its corners pass through the
// same point on the diagonal as a circle of radius r would.
inline juce::Path smooth (juce::Rectangle<float> a, float r)
{
    const float most = juce::jmin (a.getWidth(), a.getHeight()) * 0.5f;
    r = juce::jmin (r, most);
    const float d = juce::jmin (1.3f * r, most), h = (4.0f * d - 8.0f * 0.29289f * r) / 3.0f; // length and handle of each corner
    const float x0 = a.getX(), y0 = a.getY(), x1 = a.getRight(), y1 = a.getBottom();
    juce::Path p;
    p.startNewSubPath (x0 + d, y0);
    p.lineTo (x1 - d, y0); p.cubicTo (x1 - d + h, y0, x1, y0 + d - h, x1, y0 + d);
    p.lineTo (x1, y1 - d); p.cubicTo (x1, y1 - d + h, x1 - d + h, y1, x1 - d, y1);
    p.lineTo (x0 + d, y1); p.cubicTo (x0 + d - h, y1, x0, y1 - d + h, x0, y1 - d);
    p.lineTo (x0, y0 + d); p.cubicTo (x0, y0 + d - h, x0 + d - h, y0, x0 + d, y0);
    p.closeSubPath();
    return p;
}
inline void fill (juce::Graphics& g, juce::Rectangle<float> a, float r, Colour c)                 { g.setColour (c); g.fillPath (smooth (a, r)); }
inline void ring (juce::Graphics& g, juce::Rectangle<float> a, float r, Colour c, float w = 1.5f) { g.setColour (c); g.strokePath (smooth (a, r), juce::PathStrokeType (w)); }

// The edge of a field, only with high contrast.
inline void edged (juce::Graphics& g, juce::Rectangle<float> a, float r, float alpha = 1.0f) { if (contrast) { g.setColour (juce::Colours::white.withAlpha (0.70f * alpha)); g.drawRoundedRectangle (a.reduced (0.75f), r - 0.75f, 1.5f); } }
// Where the keys are. A thin line with a gap of its own: what is chosen is filled or has a thick edge, so the two are never mixed up.
inline void keysHere (juce::Graphics& g, juce::Rectangle<float> a, float r, bool onWhite = false) { g.setColour (onWhite ? night : ink); g.drawRoundedRectangle (a.reduced (onWhite ? 3.0f : 0.75f), juce::jmax (2.0f, r - (onWhite ? 3.0f : 0.75f)), 1.5f); }

// Menus are flat: one quiet fill, no bevel, no gloss, no shadow. Depth is kept for the devices.
inline void raised (juce::Graphics& g, juce::Rectangle<float> a, float r, Colour c, bool down = false)
{
    g.setColour (down ? c.interpolatedWith (juce::Colours::black, 0.18f) : c); g.fillPath (smooth (a, r));
}
inline void sunken (juce::Graphics& g, juce::Rectangle<float> a, float r, Colour c)
{
    g.setColour (c); g.fillPath (smooth (a, r));
}
// The large panels: lighter towards the lamp above, with a thin bright edge.
inline void sheet (juce::Graphics& g, juce::Rectangle<float> a, float r)
{
    g.setColour (panel); g.fillPath (smooth (a, r));
}

enum class Weight { regular, strong };
// On the screen of a small notebook everything is drawn smaller (RigEditor::fitting), and the letters make up for it.
inline float letters()
{
    static const float more = [] { const auto* s = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay(); return s != nullptr && (float) s->totalArea.getWidth() * juce::Desktop::getInstance().getGlobalScaleFactor() < 1400.0f ? 1.07f : 1.0f; }(); return more;
}
inline juce::Font font (float height, Weight w = Weight::regular)
{
   #if JUCE_WINDOWS
    // The variable face of Windows 11 where there is one: rounder and calmer than the old one.
    static const bool modern = juce::Font::findAllTypefaceNames().contains ("Segoe UI Variable Text");
    if (modern) return juce::Font (juce::FontOptions (height > 17.0f ? "Segoe UI Variable Display" : "Segoe UI Variable Text", w == Weight::strong ? "Semibold" : "Regular", height * 1.16f * letters()));
    if (w == Weight::strong) return juce::Font (juce::FontOptions ("Segoe UI Semibold", height * 1.16f * letters(), juce::Font::plain));
    return juce::Font (juce::FontOptions ("Segoe UI", height * 1.16f * letters(), juce::Font::plain));
   #elif JUCE_MAC
    // The face of the system itself. Its lines are lower than those of Segoe UI: 1.03 gives letters of the same size.
    return juce::Font (juce::FontOptions (juce::Font::getSystemUIFontName(), height * 1.03f * letters(), juce::Font::plain).withVariableSetting ({ "wght", w == Weight::strong ? 600.0f : 400.0f }));
   #else
    return juce::Font (juce::FontOptions (height * 1.16f, w == Weight::strong ? juce::Font::bold : juce::Font::plain));
   #endif
}
// Short cuts are written with Ctrl; on a Mac the same key press is Cmd.
inline juce::String keys (const juce::String& s)
{
   #if JUCE_MAC
    return s.replace ("Ctrl", "Cmd");
   #else
    return s;
   #endif
}
inline juce::Font strong (float height) { return font (height, Weight::strong); }
// The five sizes. display is for what is read from a distance, 44 and more.
inline juce::Font caption()              { return font (12.0f); }
inline juce::Font body()                 { return font (14.0f); }
inline juce::Font bodyStrong()           { return strong (14.0f); }
inline juce::Font heading()              { return strong (17.0f); }
inline juce::Font title()                { return strong (24.0f); }
inline juce::Font display (float h)      { return strong (juce::jmax (44.0f, h)); }

// What a button is for. plain: a quiet field. primary: the one thing to do on this page.
// bare: no field until the pointer comes. danger: takes something away.
enum class Role { plain, primary, bare, danger };
inline void role (juce::Button& b, Role r) { b.getProperties().set ("role", (int) r); }
inline Role roleOf (const juce::Button& b) { return (Role) (int) b.getProperties().getWithDefault ("role", 0); }
inline void write (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> a, const juce::Font& f, Colour c, juce::Justification j = juce::Justification::centredLeft)
{
    g.setFont (f); g.setColour (c); g.drawText (t, a, j, true);
}
// A level as a row of marks, the same marks as on every scale: white as far as it goes, red only when it is too much.
inline void meter (juce::Graphics& g, juce::Rectangle<float> a, float level01)
{
    a = a.withSizeKeepingCentre (a.getWidth(), juce::jmax (8.0f, a.getHeight())); const int n = juce::jmax (8, (int) (a.getWidth() / 5.0f)); const float v = juce::jlimit (0.0f, 1.0f, level01), step = (a.getWidth() - 2.0f) / (float) (n - 1);
    for (int i = 0; i < n; ++i) { const float t = ((float) i + 0.5f) / (float) n; const bool in = v > 0.02f && t <= v; g.setColour (in ? (v > 0.97f && t > 0.9f ? alarm : ink) : juce::Colours::white.withAlpha (0.26f)); g.fillRect (a.getX() + step * (float) i, a.getY(), 2.0f, a.getHeight()); }
}

// Some of those marks two points taller: where a level belongs. The same places as in meter().
inline void tallMarks (juce::Graphics& g, juce::Rectangle<float> a, float from, float to, float level01)
{
    const int n = juce::jmax (8, (int) (a.getWidth() / 5.0f)); const float v = juce::jlimit (0.0f, 1.0f, level01), step = (a.getWidth() - 2.0f) / (float) (n - 1);
    for (int i = 0; i < n; ++i) if (const float t = ((float) i + 0.5f) / (float) n; t >= from && t <= to) { g.setColour (v > 0.02f && t <= v ? ink : juce::Colours::white.withAlpha (0.26f)); for (const float y : { a.getY() - 2.0f, a.getBottom() }) g.fillRect (a.getX() + step * (float) i, y, 2.0f, 2.0f); }
}

// The one dial of the whole app: a ring of marks, white from where nothing happens to where it is set, and a needle.
// The mark outside the ring is the edge of break-up: soft playing is clean there, hard playing is not.
// Words in lines of their own width, one after the other; where there is no room for all of them the last line ends in three dots.
inline juce::StringArray wrap (const juce::String& s, const juce::Font& f, float width)
{
    juce::StringArray lines; juce::String line; for (const auto& w : juce::StringArray::fromTokens (s, " ", "")) { const auto more = line.isEmpty() ? w : line + " " + w; if (line.isNotEmpty() && juce::GlyphArrangement::getStringWidth (f, more) > width) { lines.add (line); line = w; } else line = more; } if (line.isNotEmpty()) lines.add (line); return lines;
}
inline void paragraph (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> a, const juce::Font& f, juce::Colour c, float each)
{
    auto lines = wrap (s, f, a.getWidth()); const int most = juce::jmax (1, (int) ((a.getHeight() + 3.0f) / each)); if (lines.size() > most) { lines.removeRange (most, lines.size()); auto& last = lines.getReference (most - 1); const auto dots = juce::String::fromUTF8 ("\xe2\x80\xa6"); while (last.containsChar (' ') && juce::GlyphArrangement::getStringWidth (f, last + dots) > a.getWidth()) last = last.upToLastOccurrenceOf (" ", false, false); last = last.trimCharactersAtEnd (",. ") + dots; }
    g.setColour (c); g.setFont (f); for (const auto& l : lines) g.drawText (l, a.removeFromTop (each), juce::Justification::centredLeft, false);
}
inline void dial (juce::Graphics& g, juce::Point<float> c, float r, float v, float zero = 0.0f, float alpha = 1.0f, float edge = -1.0f)
{
    constexpr float from = juce::MathConstants<float>::pi * -0.75f, whole = juce::MathConstants<float>::pi * 1.5f; const int marks = r > 40.0f ? 41 : r > 22.0f ? 31 : 21; v = juce::jlimit (0.0f, 1.0f, v);
    for (int i = 0; i < marks; ++i) { const float t = (float) i / (float) (marks - 1), k = from + t * whole; const bool in = t >= juce::jmin (zero, v) - 0.5f / (float) marks && t <= juce::jmax (zero, v) + 0.001f; g.setColour (juce::Colours::white.withAlpha ((in ? 0.95f : 0.30f) * alpha)); g.drawLine ({ c.getPointOnCircumference (r * (r > 22.0f ? 0.85f : 0.78f), k), c.getPointOnCircumference (r * 0.98f, k) }, r > 22.0f ? 1.7f : 1.3f); }
    if (edge >= 0.0f) { const float k = from + juce::jlimit (0.0f, 1.0f, edge) * whole, d = juce::jlimit (2.2f, 3.6f, r * 0.055f); g.setColour (juce::Colours::white.withAlpha (alpha)); g.fillEllipse (juce::Rectangle<float> (d * 2.0f, d * 2.0f).withCentre (c.getPointOnCircumference (r * 0.92f, k))); }
    const float at = from + v * whole; g.setColour (juce::Colours::white.withAlpha (alpha)); g.drawLine ({ c.getPointOnCircumference (r * (r > 22.0f ? 0.26f : 0.12f), at), c.getPointOnCircumference (r * 0.80f, at) }, juce::jlimit (2.0f, 4.0f, r * 0.065f));
}

inline juce::String familyOf (const std::string& id) { return juce::String (id).upToFirstOccurrenceOf (".", false, false); }

struct Family { const char* id; const char* name; Colour hue; };
inline const std::vector<Family>& families()
{
    static const std::vector<Family> list {
        { "drive",      "Drive",     Colour (0xfff0b04c) }, { "fuzz",   "Fuzz",          Colour (0xfff29158) },
        { "amp",        "Amp",         Colour (0xffee7658) }, { "cab",    "Cabinet, Mic", Colour (0xffd9a288) },
        { "file",       "NAM, IR",      Colour (0xffd5dcd9) }, { "dynamics", "Dynamics", Colour (0xff8ea6f0) },
        { "filter",     "Filter, EQ, Wah", Colour (0xffbf9be6) }, { "modulation", "Modulation", Colour (0xffe98fb8) },
        { "delay",      "Delay",       Colour (0xff63bfd6) }, { "reverb", "Reverb",        Colour (0xff70cda6) },
        { "texture",    "Lo-Fi, Texture", Colour (0xffc9a27c) }, { "grain", "Grain, Glitch", Colour (0xff9ad0e8) },
        { "pitch",      "Pitch, Synth",   Colour (0xffc6d264) }, { "vocal",  "Vocal",          Colour (0xfff4bd97) },
        { "utility",    "Utility",     Colour (0xffaab4b9) } };
    return list;
}
inline const Family& family (const std::string& id)
{
    const auto f = familyOf (id);
    for (auto& e : families()) if (f == e.id) return e;
    return families().back();
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        setDefaultLookAndFeel (this);
       #if JUCE_WINDOWS
        setDefaultSansSerifTypefaceName ("Segoe UI");
       #elif JUCE_MAC
        setDefaultSansSerifTypefaceName (juce::Font::getSystemUIFontName());
       #endif
        const auto none = juce::Colours::transparentBlack;
        using namespace juce;
        const std::pair<int, juce::Colour> colours[] {
            { ResizableWindow::backgroundColourId, ground }, { DocumentWindow::textColourId, ink }, { Label::textColourId, ink },
            { TextButton::textColourOffId, ink }, { TextButton::textColourOnId, onText }, { ToggleButton::textColourId, ink },
            { ComboBox::textColourId, ink }, { ComboBox::arrowColourId, dim }, { ComboBox::outlineColourId, none }, { ComboBox::backgroundColourId, lift },
            { PopupMenu::backgroundColourId, lift.withAlpha (0.985f) }, { PopupMenu::textColourId, ink }, { PopupMenu::headerTextColourId, faint },
            { PopupMenu::highlightedBackgroundColourId, accent }, { PopupMenu::highlightedTextColourId, night },
            { TextEditor::backgroundColourId, none }, { TextEditor::outlineColourId, none }, { TextEditor::focusedOutlineColourId, none }, { TextEditor::shadowColourId, none },
            { TextEditor::textColourId, ink }, { TextEditor::highlightColourId, juce::Colours::white.withAlpha (0.30f) }, { TextEditor::highlightedTextColourId, ink }, { CaretComponent::caretColourId, accent },
            { ListBox::backgroundColourId, none }, { ScrollBar::thumbColourId, lifted },
            { Slider::textBoxTextColourId, ink }, { Slider::textBoxOutlineColourId, none }, { Slider::textBoxBackgroundColourId, none }, { Slider::textBoxHighlightColourId, lifted },
            { Slider::rotarySliderFillColourId, ink }, { Slider::trackColourId, ink }, { Slider::backgroundColourId, lift }, { Slider::thumbColourId, ink },
            { TooltipWindow::backgroundColourId, lifted }, { TooltipWindow::textColourId, ink }, { TooltipWindow::outlineColourId, none },
            { AlertWindow::backgroundColourId, panel }, { AlertWindow::textColourId, ink }, { AlertWindow::outlineColourId, none } };
        for (const auto& [id, c] : colours) setColour (id, c);
    }
    ~Look() override { if (&getDefaultLookAndFeel() == this) setDefaultLookAndFeel (nullptr); }
    void contrastChanged() { for (const auto& [id, c] : { std::pair ((int) juce::ComboBox::arrowColourId, dim), std::pair ((int) juce::PopupMenu::headerTextColourId, faint) }) setColour (id, c); }

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (14.0f); }
    void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics& g, const juce::Path& p, juce::Image&) override
    {
        juce::DropShadow (juce::Colours::black.withAlpha (0.45f), 18, { 0, 6 }).drawForPath (g, p); g.setColour (lift); g.fillPath (p); g.setColour (juce::Colours::white.withAlpha (0.10f)); g.strokePath (p, juce::PathStrokeType (1.0f));
    }
    float getCallOutBoxCornerSize (const juce::CallOutBox&) override { return 18.0f; }
    juce::Font getComboBoxFont (juce::ComboBox&) override          { return font (14.0f); }
    juce::Font getPopupMenuFont() override                         { return font (15.0f); }
    juce::Font getLabelFont (juce::Label& l) override              { return dynamic_cast<juce::Slider*> (l.getParentComponent()) != nullptr ? strong (l.getParentComponent()->getHeight() > 70 ? 16.0f : 14.0f) : l.getFont(); }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const Colour&, bool over, bool down) override
    {
        const auto a = b.getLocalBounds().toFloat(); const auto r = roleOf (b); const bool on = b.getToggleState(), can = b.isEnabled(); over = over && can; down = down && can;
        const float pill = juce::jmin (a.getHeight() * 0.5f, 18.0f);
        const auto c = r == Role::primary ? (down ? accent.darker (0.25f) : over ? accent.darker (0.08f) : accent) : r == Role::bare && ! over ? juce::Colours::transparentBlack : on && r != Role::bare ? accent.darker (down ? 0.25f : over ? 0.08f : 0.0f) : field (over, down);
        const bool white = r == Role::primary || (on && r != Role::bare); g.setColour (c.withMultipliedAlpha (can ? 1.0f : 0.4f)); g.fillRoundedRectangle (a, pill); if (! white && r != Role::bare) edged (g, a, pill, can ? 1.0f : 0.5f);
        if (b.hasKeyboardFocus (true)) keysHere (g, a, pill, white);
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        const auto r = roleOf (b); const auto c = r == Role::primary ? night : r == Role::danger ? alarm : b.getToggleState() && r != Role::bare ? (b.isColourSpecified (juce::TextButton::textColourOnId) ? b.findColour (juce::TextButton::textColourOnId) : night) : b.findColour (juce::TextButton::textColourOffId);      // what is on is white, as whatever is chosen
        g.setFont (r == Role::primary || (b.getToggleState() && r != Role::bare) ? bodyStrong() : body()); g.setColour (c.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (juce::jmin (10, b.getHeight() / 4), 0), juce::Justification::centred, 1, 0.85f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& c) override
    {
        const juce::Rectangle<float> a (0.0f, 0.0f, (float) w, (float) h);
        const float r = juce::jmin (a.getHeight() * 0.5f, 17.0f), on = c.isEnabled() ? 1.0f : 0.45f;
        g.setColour (juce::Colours::white.withAlpha ((down || (c.isEnabled() && c.isMouseOver (true)) ? 0.12f : 0.065f) * on)); g.fillRoundedRectangle (a, r); edged (g, a, r, on);
        if (c.hasKeyboardFocus (true)) { g.setColour (ink.withAlpha (0.55f)); g.drawRoundedRectangle (a.reduced (0.75f), r - 0.75f, 1.5f); }
        juce::Path p; const float x = (float) w - 17.0f, y = (float) h * 0.5f;
        p.startNewSubPath (x - 4.0f, y - 2.0f); p.lineTo (x, y + 2.0f); p.lineTo (x + 4.0f, y - 2.0f);
        g.setColour (dim.withMultipliedAlpha (on)); g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    void positionComboBoxText (juce::ComboBox& c, juce::Label& l) override { l.setBounds (6, 0, c.getWidth() - 30, c.getHeight()); l.setFont (font (14.0f)); }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override { const juce::Rectangle<float> a (0.0f, 0.0f, (float) w, (float) h); fill (g, a, 12.0f, lift.withAlpha (0.985f)); ring (g, a.reduced (0.5f), 11.5f, juce::Colours::white.withAlpha (0.10f), 1.0f); }
    int getPopupMenuBorderSize() override { return 6; }
    void getIdealPopupMenuItemSize (const juce::String& t, bool separator, int, int& w, int& h) override { h = separator ? 11 : 30; w = separator ? 50 : (int) juce::GlyphArrangement::getStringWidth (font (14.5f), t) + 62; }
    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool separator, bool active, bool lit, bool ticked, bool more, const juce::String& t, const juce::String& keys, const juce::Drawable*, const Colour*) override
    {
        auto a = area.toFloat().reduced (6.0f, 0.0f);
        if (separator) { g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (a.reduced (10.0f, 0.0f).withSizeKeepingCentre (a.getWidth() - 20.0f, 1.0f)); return; }
        if (lit && active) fill (g, a, 7.0f, accent);
        const auto c = (lit && active ? night : ink).withAlpha (active ? 1.0f : 0.4f); g.setColour (c); const float y = a.getCentreY();
        const juce::PathStrokeType pen (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        if (ticked) { juce::Path p; const float x = a.getX() + 9.0f; p.startNewSubPath (x, y + 0.5f); p.lineTo (x + 3.5f, y + 4.0f); p.lineTo (x + 10.0f, y - 4.5f); g.strokePath (p, pen); }
        if (more) { juce::Path p; const float x = a.getRight() - 14.0f; p.startNewSubPath (x, y - 4.0f); p.lineTo (x + 4.0f, y); p.lineTo (x, y + 4.0f); g.strokePath (p, pen); }
        auto r = a.withTrimmedLeft (28.0f).withTrimmedRight (more ? 20.0f : 10.0f).toNearestInt(); g.setFont (font (14.5f)); g.drawFittedText (t, r, juce::Justification::centredLeft, 1);
        if (keys.isNotEmpty()) { g.setColour (c.withMultipliedAlpha (0.6f)); g.setFont (font (13.0f)); g.drawText (keys, r, juce::Justification::centredRight); }
    }
    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& a, const juce::String& t) override { g.setColour (faint); g.setFont (strong (12.5f)); g.drawFittedText (t, a.reduced (16, 0).withTrimmedTop (4), juce::Justification::centredLeft, 1); }

    // The arc carries the value in the family's colour, the disc stays quiet.
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
        juce::ignoreUnused (a0, a1); const bool centred = s.getMinimum() < 0.0 && s.getMaximum() > 0.0; dial (g, area.getCentre(), juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 2.0f, pos, centred ? (float) s.valueToProportionOfLength (0.0) : 0.0f, s.isEnabled() ? 1.0f : 0.45f);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style == juce::Slider::LinearBar) { const auto a = s.getLocalBounds().toFloat(); if (s.hasKeyboardFocus (false)) keysHere (g, a.reduced (3.0f, 2.0f), 10.0f); else edged (g, a.reduced (3.0f, 2.0f), 10.0f); return; } // a plain number that can be dragged
        const float cy = (float) y + (float) h * 0.5f;
        g.setColour (juce::Colours::white.withAlpha (contrast ? 0.45f : 0.12f)); g.fillRoundedRectangle ((float) x, cy - 2.0f, (float) w, 4.0f, 2.0f);
        g.setColour (accent); g.fillRoundedRectangle ((float) x, cy - 2.0f, juce::jmax (0.0f, pos - (float) x), 4.0f, 2.0f);
        const float d = s.isMouseOverOrDragging() ? 19.0f : 17.0f; const auto knob = juce::Rectangle<float> (d, d).withCentre ({ pos, cy });
        for (int i = 3; i > 0; --i) { g.setColour (juce::Colours::black.withAlpha (0.10f)); g.fillEllipse (knob.expanded ((float) i * 0.8f).translated (0.0f, 1.2f)); }
        g.setColour (juce::Colours::white); g.fillEllipse (knob); if (s.hasKeyboardFocus (false)) { g.setColour (ink); g.drawEllipse (knob.expanded (3.5f), 1.5f); }
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool) override
    {
        auto a = b.getLocalBounds().toFloat();
        const auto sw = a.removeFromLeft (42.0f).withSizeKeepingCentre (40.0f, 24.0f);
        const bool on = b.getToggleState();
        g.setColour ((on ? accent : lifted.brighter (0.25f)).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.45f)); g.fillRoundedRectangle (sw, 12.0f); if (! on) edged (g, sw, 12.0f, b.isEnabled() ? 1.0f : 0.5f);
        const auto knob = juce::Rectangle<float> (20.0f, 20.0f).withCentre ({ on ? sw.getRight() - 12.0f : sw.getX() + 12.0f, sw.getCentreY() });
        g.setColour (on ? night : juce::Colours::white); g.fillEllipse (knob);
        if (b.hasKeyboardFocus (true)) { g.setColour (ink.withAlpha (0.55f)); g.drawRoundedRectangle (sw.expanded (2.0f), 13.0f, 1.5f); }
        g.setColour (ink.withAlpha (b.isEnabled() ? 1.0f : 0.45f)); g.setFont (font (14.0f));
        g.drawFittedText (b.getButtonText(), a.withTrimmedLeft (8.0f).toNearestInt(), juce::Justification::centredLeft, 1);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override
    {
        const juce::Rectangle<float> a (0.0f, 0.0f, (float) w, (float) h); fill (g, a, 9.0f, lifted); g.setColour (ink); g.setFont (font (13.5f));
        g.drawFittedText (t, juce::Rectangle<int> (w, h).reduced (10, 6), juce::Justification::centredLeft, 12);
    }
    juce::Rectangle<int> getTooltipBounds (const juce::String& t, juce::Point<int> p, juce::Rectangle<int> parent) override
    {
        juce::AttributedString s; s.setWordWrap (juce::AttributedString::byWord); s.append (t, font (13.5f), ink);
        juce::TextLayout l; l.createLayout (s, 340.0f);
        const int w = (int) std::ceil (l.getWidth()) + 24, h = (int) std::ceil (l.getHeight()) + 16;
        return juce::Rectangle<int> (p.x > parent.getCentreX() ? p.x - w - 12 : p.x + 18, p.y > parent.getCentreY() ? p.y - h - 8 : p.y + 16, w, h).constrainedWithin (parent);
    }
};

// Several choices in one field; the chosen one is a light tile inside it. With the keys: the arrows walk along it, and what
// they walk is only looked at; Return takes it.
class Segments : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void (int)> onPick;
    // Outer radius and ground; the tiles inside follow with radius - gap.
    float radius = segmentRadius;
    Colour field = juce::Colours::transparentBlack;      // what lies under the track, where it is drawn over something else
    void setItems (const juce::StringArray& s) { items_ = s; strong_.assign ((size_t) s.size(), true); repaint(); }
    void choose (int i)                        { if (chosen_ == i) return; if (chosen_ < 0 || still || ! isShowing()) slide_ = (float) i; chosen_ = i; repaint(); }
    int  chosen() const                        { return chosen_; }
    void setLamp (int i, bool on)              { const int n = on ? i : lamp_ == i ? -1 : lamp_; if (n != lamp_) { lamp_ = n; repaint(); } }  // a red light: something runs there
    void setLamps (int bits)                   { if (bits != lamps_) { lamps_ = bits; repaint(); } }      // the same in white, one bit for each
    int  lamps() const                         { return lamps_; }
    void setStrong (int i, bool b)             { if (strong_[(size_t) i] != b) { strong_[(size_t) i] = b; repaint(); } }
    void takeKeys()                            { setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); keys_ = true; }     // from here on the Tab key stops here
    int  under() const                         { return cursor_; }                        // where the arrows are
    void focusGained (FocusChangeType) override { cursor_ = juce::jmax (0, chosen_); repaint(); }
    void focusLost (FocusChangeType) override  { repaint(); }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (! keys_ || items_.isEmpty()) return false; const int last = items_.size() - 1; int to = cursor_;
        if (k.isKeyCode (juce::KeyPress::returnKey) && ! k.getModifiers().isCommandDown()) { if (onPick) onPick (juce::jlimit (0, last, cursor_)); return true; } if (k.getModifiers().isAnyModifierKeyDown()) return false;
        if (k.isKeyCode (juce::KeyPress::leftKey)) --to; else if (k.isKeyCode (juce::KeyPress::rightKey)) ++to; else if (k.isKeyCode (juce::KeyPress::homeKey)) to = 0; else if (k.isKeyCode (juce::KeyPress::endKey)) to = last; else return false;
        cursor_ = juce::jlimit (0, last, to); repaint(); return true;
    }
    void paint (juce::Graphics& g) override
    {
        // A quiet track, and one light tile that slides to what is chosen.
        const auto all = getLocalBounds().toFloat(); const float r = juce::jmin (20.0f, all.getHeight() * 0.5f); fill (g, all, r, field); fill (g, all, r, juce::Colours::white.withAlpha (0.09f)); edged (g, all, r);
        if (chosen_ >= 0) { const auto tile = item (0).translated (item (0).getWidth() * slide_, 0.0f); fill (g, tile, r - segmentGap, ink); }
        for (int i = 0; i < items_.size(); ++i)
        {
            const auto a = item (i); const bool here = i == chosen_; const auto f = here ? bodyStrong() : body();
            g.setColour (here && std::abs (slide_ - (float) i) < 0.5f ? night : here || i == over_ ? ink : strong_[(size_t) i] ? dim : faint.withAlpha (0.75f)); g.setFont (f); g.drawText (items_[i], a, juce::Justification::centred);
            if (i != lamp_ && (lamps_ & (1 << i)) != 0) { const float w = juce::GlyphArrangement::getStringWidth (f, items_[i]); g.setColour (here ? night : ink); g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ a.getCentreX() + w * 0.5f + 7.0f, a.getCentreY() - 5.0f })); }
            if (i == lamp_) { const float w = juce::GlyphArrangement::getStringWidth (f, items_[i]); g.setColour (alarm); g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ a.getCentreX() + w * 0.5f + 7.0f, a.getCentreY() - 5.0f })); }
        }
        if (keys_ && hasKeyboardFocus (false) && cursor_ < items_.size()) keysHere (g, item (cursor_), r - segmentGap, cursor_ == chosen_);
    }
    void mouseMove (const juce::MouseEvent& e) override { const int i = at (e.x); if (i != over_) { over_ = i; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override   { over_ = -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { if (onPick) onPick (at (e.x)); }
private:
    juce::Rectangle<float> item (int i) const { const float w = ((float) getWidth() - 2 * segmentGap) / (float) items_.size(); return { segmentGap + w * (float) i, segmentGap, w, (float) getHeight() - 2 * segmentGap }; }
    int at (int x) const { return juce::jlimit (0, items_.size() - 1, (int) ((float) (x - 3) * (float) items_.size() / (float) juce::jmax (1, getWidth() - 6))); }
    juce::StringArray items_; std::vector<bool> strong_; int chosen_ = -1, over_ = -1, lamp_ = -1, lamps_ = 0, cursor_ = 0; bool keys_ = false;
    float slide_ = 0.0f;
    juce::VBlankAttachment frames_ { this, [this] { if (chosen_ >= 0 && slide_ != (float) chosen_) { if (still) slide_ = (float) chosen_; slide_ += ((float) chosen_ - slide_) * 0.24f; if (std::abs ((float) chosen_ - slide_) < 0.004f) slide_ = (float) chosen_; repaint(); } } };
};
} // namespace theme
