#include "Press.h"

using namespace juce;

namespace device
{
namespace
{
struct Known { const char* readout; const char* name; bool whole, gate; };
// Whole: all there is to it. The others are parts of an effect that has several.
constexpr Known kKnown[] {
    { "Gain reduction", "Gain reduction", true, false }, { "Gain reduction, low", "Low", false, false }, { "Gain reduction, middle", "Middle", false, false }, { "Gain reduction, high", "High", false, false },
    { "Reduction, dB", "Gain reduction", true, false }, { "Gain", "Closed by", true, true }, { "Gate, dB", "Gate", false, true }, { "De-ess, dB", "De-ess", false, false }, { "Level, dB", "Level", false, false },
    { "Peak stage, dB", "Peaks", false, false }, { "Phrase stage, dB", "Phrases", false, false } };
constexpr float kMost = 40.0f;
String number (float db) { return String (jmin (99.9f, db), 1); }
}

int pressOf (const mr::Effect& fx)
{
    int first = -1; for (int i = 0; i < fx.numReadouts(); ++i) for (const auto& k : kKnown) if (std::strcmp (k.readout, fx.readoutName (i)) == 0) { if (k.whole) return i; if (first < 0 || String (k.readout) == "Level, dB") first = i; } return first;
}
float pressPart (float db) { return std::sqrt (jlimit (0.0f, 1.0f, std::abs (db) / kMost)); }

PressMeter::PressMeter (const Context& c)
{
    if (! c.readout) return; const auto has = [&c] (const char* n) { return ! std::isnan (c.readout (n)); };
    for (const auto& k : kKnown) if (has (k.readout)) parts_.push_back ({ k.readout, k.name, k.gate });
    // Several bands: each of them, and not the most of them besides.
    if (parts_.size() > 2 && std::strcmp (parts_[0].readout, "Gain reduction") == 0) parts_.erase (parts_.begin());
}

bool PressMeter::step (float dt, const Context& c, bool on)
{
    const float out = on && c.levelOut ? c.levelOut() : 0.0f; bool moves = out > 0.0005f; loud_[(size_t) at_] = jmax (loud_[(size_t) at_], jlimit (0.0f, 1.0f, 1.0f + Decibels::gainToDecibels (out, -48.0f) / 48.0f));
    for (auto& p : parts_)
    {
        const float v = on ? c.readout (p.readout) : 0.0f, db = std::isnan (v) ? 0.0f : jmin (kMost * 2.5f, std::abs (v)); p.now = db; p.past[(size_t) at_] = jmax (p.past[(size_t) at_], db); moves = moves || (db > 0.05f && ! p.gate) || std::abs (p.shown - db) > 0.05f;
        // A gate rests closed, a compressor open: half a decibel away from there it is at work.
        if (std::isnan (p.rest)) p.rest = db; else if (std::abs (db - p.rest) >= 0.5f) moved_ = true;
        // The number rises at once, stands long enough to be read, and then falls.
        if (db >= p.shown) { p.shown = db; p.wait = 0.5f; } else if ((p.wait -= dt) <= 0.0f) p.shown = jmax (db, p.shown - dt * jmax (6.0f, 3.0f * (p.shown - db)));
    }
    left_ -= dt; if (left_ <= 0.0f) { left_ += kEach; if (left_ < 0.0f) left_ = kEach; at_ = (at_ + 1) % kKept; loud_[(size_t) at_] = 0.0f; for (auto& p : parts_) p.past[(size_t) at_] = p.now; }
    // It runs on until the last sound has left the picture.
    quiet_ = moves ? 0.0f : quiet_ + dt; return quiet_ < (float) kKept * kEach;
}

void PressMeter::paint (Graphics& g, Rectangle<float> a, Colour pale, float lit) const
{
    if (parts_.empty()) return; const int rows = (int) parts_.size(); const bool one = rows == 1; const float gap = one ? 0.0f : 7.0f, h = (a.getHeight() - gap * (float) (rows - 1)) / (float) rows;
    if (! one && h < 18.0f) { paintLine (g, a.withWidth (jmin (a.getWidth(), 420.0f)), pale, lit); return; }        // too low for a past
    for (const auto& p : parts_)
    {
        auto r = a.removeFromTop (h); a.removeFromTop (gap); const float tall = one ? jlimit (18.0f, 34.0f, h * 0.30f) : jlimit (11.0f, 18.0f, h * 0.55f); auto side = r.removeFromRight (one ? jlimit (84.0f, 128.0f, tall * 3.7f) : 84.0f); r.removeFromRight (one ? 14.0f : 10.0f);
        if (! one) theme::write (g, p.name, r.removeFromLeft (64.0f), theme::strong (12.5f), Colours::white.withAlpha (0.84f * lit));
        // Where 3, 10 and 20 dB lie.
        for (const float db : { 3.0f, 10.0f, 20.0f }) { if (! one && db != 10.0f) continue; const float y = r.getY() + r.getHeight() * pressPart (db); g.setColour (Colours::white.withAlpha (0.13f * lit)); g.fillRect (r.getX(), y, r.getWidth(), 1.0f); if (one && h > 70.0f) theme::write (g, String (roundToInt (db)), { r.getX(), y - 14.0f, 20.0f, 13.0f }, theme::font (10.0f), theme::faint.withMultipliedAlpha (lit)); }
        const float step = 8.0f, slide = 1.0f - left_ / kEach; const int n = jmin (kKept - 1, (int) (r.getWidth() / step));
        for (int i = 0; i < n; ++i)
        {
            const size_t k = (size_t) ((at_ - i + kKept) % kKept); const float x = r.getRight() - 2.5f - step * ((float) i + (i > 0 ? slide : 0.0f)), fade = jlimit (0.0f, 1.0f, (x - r.getX() - 14.0f) / 40.0f); if (fade <= 0.0f) break;
            const float up = jmax (2.0f, r.getHeight() * 0.42f * loud_[k]), down = r.getHeight() * pressPart (p.past[k]);
            g.setColour (Colours::white.withAlpha (0.22f * lit * fade)); g.fillRoundedRectangle (x - 1.25f, r.getBottom() - up, 2.5f, up, 1.25f);
            if (down > 1.0f) { g.setColour (pale.withAlpha ((p.gate ? 0.55f : 1.0f) * lit * fade)); g.fillRoundedRectangle (x - 1.25f, r.getY(), 2.5f, down, 1.25f); }
        }
        // A gate is open or closed; only on its way there is a number to it.
        if (p.gate && (p.shown > 59.0f || p.shown < 0.5f)) { theme::write (g, p.shown < 0.5f ? "Open" : "Closed", side, theme::strong (one ? 18.0f : 12.5f), Colours::white.withAlpha (lit), Justification::centredRight); continue; }
        const auto t = number (p.shown); auto row = side.withSizeKeepingCentre (side.getWidth(), tall); const auto small = theme::strong (jlimit (11.0f, 15.0f, tall * 0.5f)); theme::write (g, "dB", row.removeFromRight (one ? 24.0f : 20.0f).withTop (row.getBottom() - small.getHeight()), small, Colours::white.withAlpha (0.84f * lit), Justification::centredRight); light::dots (g, t, row.withTrimmedRight (4.0f), Colours::white.withAlpha (lit), Justification::centredRight);
    }
}

void PressMeter::paintLine (Graphics& g, Rectangle<float> a, Colour pale, float lit) const
{
    const auto marks = [&] (Rectangle<float> r, const Part& p) { const int n = jmax (9, (int) (r.getWidth() / 6.0f)); const float part = pressPart (p.now); for (int i = 0; i < n; ++i) { const float t = (float) i / (float) (n - 1); const bool in = part > 0.01f && 1.0f - t <= part; g.setColour ((in ? pale : Colours::white).withAlpha ((in ? 1.0f : 0.26f) * lit)); g.fillRoundedRectangle (r.getX() + (r.getWidth() - 2.5f) * t, r.getY(), 2.5f, r.getHeight(), 1.25f); } };
    if (parts_.size() > 1) { float named = 0.0f; for (const auto& p : parts_) named = jmax (named, GlyphArrangement::getStringWidth (theme::font (11.0f), p.name) + 10.0f); const float h = a.getHeight() / (float) parts_.size(); for (const auto& p : parts_) { auto r = a.removeFromTop (h); theme::write (g, p.name, r.removeFromLeft (named), theme::font (11.0f), theme::faint.withMultipliedAlpha (lit)); if (r.getWidth() > 200.0f) theme::write (g, p.gate && p.shown > 59.0f ? String ("Closed") : p.gate && p.shown < 0.5f ? String ("Open") : number (p.shown) + " dB", r.removeFromRight (64.0f), theme::strong (11.5f), Colours::white.withAlpha (lit), Justification::centredRight); marks (r.reduced (0.0f, jmin (2.0f, h * 0.2f)), p); } return; }
    if (parts_.empty()) return; const auto& p = parts_.front(); auto top = a.removeFromTop (14.0f); const auto f = theme::caption(); theme::write (g, p.name, top, f, theme::faint.withMultipliedAlpha (lit)); theme::write (g, p.gate && p.shown > 59.0f ? String ("Closed") : p.gate && p.shown < 0.5f ? String ("Open") : number (p.shown) + " dB", top, theme::strong (12.0f), Colours::white.withAlpha (lit), Justification::centredRight);
    a.removeFromTop (3.0f); marks (a, p);
}

String PressMeter::words() const { return parts_.empty() ? String() : parts_.front().gate && parts_.size() == 1 ? "How far it is closed, the last seconds" : parts_.size() == 1 ? "Gain reduction, the last seconds" : "How much each part takes away, the last seconds"; }
}
