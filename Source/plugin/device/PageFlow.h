#pragma once
// The page of an instrument whose parts stand in a row, as the sound goes through them: each with its name, a small picture of what
// it does as it is set, and the dials that belong to it. The way of the sound is an arrow from picture to picture.
#include "Page.h"

#include <complex>

namespace device
{
class FlowPage : public Page
{
public:
    using Page::Page;
protected:
    using Picture = std::function<void (juce::Graphics&, juce::Rectangle<float>)>;
    struct Module { juce::String name; float wide = 1.0f; Picture picture; std::vector<const char*> keys, dials; bool feeds = true; juce::Rectangle<float> box, view; };      // feeds: the sound goes on to the next one
    virtual std::vector<Module> modules() = 0;                   // of the part that is open
    virtual float room() const { return 0.0f; }                  // height at the lower end that the page wants for itself
    virtual void placeMore (juce::Rectangle<float>) {} virtual void drawMore (juce::Graphics&) {}
    std::vector<Module> rows;

    void place (juce::Rectangle<float> a) override
    {
        rows = modules(); low_ = room() > 0.0f && a.getHeight() >= 270.0f; if (const float r = room(); low_) { auto low = a.removeFromBottom (jmin_ (r, a.getHeight() * 0.42f)); a.removeFromBottom (12.0f); placeMore (low); } float all = 0.0f; for (const auto& m : rows) all += m.wide; const float gap = 20.0f, unit = (a.getWidth() - gap * (float) (rows.size() - 1)) / juce::jmax (0.1f, all); float x = a.getX();
        // All pictures are as high as the lowest of them, so that they stand in one line.
        float level = 1.0e6f; for (const bool measures : { true, false }) for (auto& m : rows)
        {
            auto b = juce::Rectangle<float> (x, a.getY(), unit * m.wide, a.getHeight()); x += b.getWidth() + gap; if (measures && &m == &rows.back()) x = a.getX(); m.box = b; b.removeFromTop (18.0f); const int perRow = juce::jmax (1, juce::jmin ((int) m.keys.size(), (int) (b.getWidth() / (a.getHeight() < 240.0f ? 76.0f : 104.0f)))), keyRows = ((int) m.keys.size() + perRow - 1) / perRow; const float keyTall = 42.0f; const int n = (int) m.dials.size(); const float rest = b.getHeight() - (float) keyRows * (keyTall + 4.0f);
            // The picture gets what the dials leave, between a third and two thirds.
            const auto fit = [&] (float h) { int cols = 1; float best = 0.0f; for (int c = 1; c <= n; ++c) { const float s = jmin_ (jmin_ (b.getWidth() / (float) c, h / (float) ((n + c - 1) / c) / 1.2f), 84.0f); if (s > best) { best = s; cols = c; } } return std::pair (cols, best); };
            float view = m.picture ? juce::jlimit (34.0f, rest * 0.62f, rest * (n == 0 ? 0.95f : n <= 2 ? 0.52f : 0.40f)) : 0.0f; while (view > 40.0f && n > 0 && fit (rest - view - 8.0f).second < 56.0f) view -= 6.0f; if (measures) { if (m.picture) level = jmin_ (level, view); continue; } view = m.picture ? jmin_ (view, level) : 0.0f; m.view = b.removeFromTop (view); if (view > 0.0f) b.removeFromTop (8.0f);
            for (int i = 0; i < (int) m.keys.size(); ++i) { const float w = b.getWidth() / (float) perRow; keys (m.keys[(size_t) i], { b.getX() + w * (float) (i % perRow), b.getY() + (keyTall + 4.0f) * (float) (i / perRow), w - 6.0f, keyTall }); } b.removeFromTop ((float) keyRows * (keyTall + 4.0f));
            if (n > 0) { const auto [cols, best] = fit (b.getHeight()); const float cw = b.getWidth() / (float) cols; for (int i = 0; i < n; ++i) dial (m.dials[(size_t) i], juce::Rectangle<float> (b.getX() + cw * (float) (i % cols), b.getY() + best * 1.2f * (float) (i / cols), cw, best * 1.2f).withSizeKeepingCentre (cw - 2.0f, best * 1.2f - 3.0f)); }
        }
        if (! rows.empty()) { const auto& m = rows[rows.size() / 2]; lightAt = m.view.isEmpty() ? m.box.getCentre() : m.view.getCentre(); lightSize = 140.0f; }
    }
    void draw (juce::Graphics& g) override
    {
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const auto& m = rows[i]; name (g, m.box.withHeight (14.0f), m.name, juce::Justification::centredLeft, true); if (m.view.isEmpty()) continue; ground (g, m.view); m.picture (g, m.view.reduced (9.0f, 8.0f));
            if (m.feeds && i + 1 < rows.size() && ! rows[i + 1].view.isEmpty()) arrow (g, { m.view.getRight() + 2.0f, m.view.getCentreY() }, { rows[i + 1].view.getX() - 1.0f, m.view.getCentreY() }, white (0.75f));
        }
        if (part() == 0 && room() > 0.0f && ! low_) return; drawMore (g);
    }

    // --- pictures
    enum Wave { triangle, sharkfin, saw, square, wide, narrow, sine, noise, falling, pulse, steps };
    static float waveAt (int kind, float t, float width = 0.5f)
    {
        t -= std::floor (t); switch (kind) { case triangle: return t < 0.25f ? 4.0f * t : t < 0.75f ? 2.0f - 4.0f * t : 4.0f * t - 4.0f; case sharkfin: return 0.5f * waveAt (triangle, t) + 0.5f * waveAt (saw, t); case saw: return 2.0f * t - 1.0f; case square: return t < 0.5f ? 1.0f : -1.0f; case wide: return t < 0.30f ? 1.0f : -1.0f; case narrow: return t < 0.15f ? 1.0f : -1.0f; case noise: { const float s = std::sin (t * 7919.17f) * 43758.547f; return 2.0f * (s - std::floor (s)) - 1.0f; } case falling: return 1.0f - 2.0f * t; case pulse: return t < width ? 1.0f : -1.0f; case steps: return std::sin (std::floor (t * 7.0f) * 2.4f); default: return std::sin (juce::MathConstants<float>::twoPi * t); }
    }
    void waves (juce::Graphics& g, juce::Rectangle<float> r, int kind, float loud = 1.0f, float periods = 2.0f, float width = 0.5f) const { const int n = juce::jmax (40, (int) r.getWidth() * (kind == noise ? 1 : 2)); curve (g, r, n, [=] (float t) { return 0.5f + 0.46f * loud * waveAt (kind, t * periods, width); }, pale (0.35f + 0.65f * loud), 2.0f); }
    // What a filter lets through, 20 Hz to 20 kHz, +24 to -48 dB. poles: 2 or 4; reso 0..1.
    static float through (float hz, float cut, float reso, int poles, bool high) { const std::complex<float> s (0.0f, high ? cut / juce::jmax (1.0f, hz) : hz / juce::jmax (1.0f, cut)); if (poles == 4) { const auto p = std::pow (1.0f + s, 4.0f); return std::abs ((1.0f + 1.6f * reso) / (p + 3.92f * reso)); } return std::abs (1.0f / (1.0f + s * (1.42f - 1.36f * reso) + s * s)); }
    void filter (juce::Graphics& g, juce::Rectangle<float> r, float cut, float reso, int poles = 4, bool high = false, juce::Colour c = {}) const { curve (g, r, juce::jmax (60, (int) r.getWidth()), [=] (float t) { const float db = 20.0f * std::log10 (juce::jmax (1.0e-4f, through (20.0f * std::pow (1000.0f, t), cut, reso, poles, high))); return (db + 48.0f) / 72.0f; }, c.isTransparent() ? pale() : c, 2.2f, true); }
    static float partOfHz (float hz) { return juce::jlimit (0.0f, 1.0f, std::log (juce::jmax (20.0f, hz) / 20.0f) / std::log (1000.0f)); }
    // Attack, decay, sustain, release; each time as wide as it is long, on a scale that shows short and long ones.
    void contour (juce::Graphics& g, juce::Rectangle<float> r, float a, float d, float s, float rel, float wait = 0.0f, float hold = 0.0f, juce::Colour c = {}) const
    {
        const auto w = [] (float sec) { return 0.10f + std::log10 (1.0f + juce::jmax (0.0f, sec) * 60.0f); }; const float parts[] { wait > 0.0005f ? w (wait) : 0.0f, w (a), hold > 0.0005f ? w (hold) : 0.0f, w (d), 0.7f, w (rel) }; float all = 0.0f; for (const float p : parts) all += p; float x = r.getX(); const auto y = [&] (float v) { return r.getBottom() - v * r.getHeight(); }; juce::Path p; p.startNewSubPath (x, y (0.0f)); const auto go = [&] (int i, float v) { x += r.getWidth() * parts[i] / all; p.lineTo (x, y (v)); }; go (0, 0.0f); go (1, 1.0f); go (2, 1.0f);
        { const float x0 = x, w3 = r.getWidth() * parts[3] / all; for (int i = 1; i <= 12; ++i) { const float t = (float) i / 12.0f; p.lineTo (x0 + w3 * t, y (s + (1.0f - s) * std::exp (-4.0f * t))); } x += w3; } go (4, s); { const float x0 = x, w5 = r.getWidth() * parts[5] / all; for (int i = 1; i <= 12; ++i) { const float t = (float) i / 12.0f; p.lineTo (x0 + w5 * t, y (s * std::exp (-4.0f * t))); } } const auto col = c.isTransparent() ? pale() : c; juce::Path q (p); q.lineTo (r.getRight(), r.getBottom()); q.closeSubPath(); g.setColour (col.withMultipliedAlpha (0.14f)); g.fillPath (q); g.setColour (col); g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    void bars (juce::Graphics& g, juce::Rectangle<float> r, std::initializer_list<std::pair<const char*, float>> all) const { const float w = r.getWidth() / (float) all.size(); float x = r.getX(); for (const auto& [n, v] : all) { const auto b = juce::Rectangle<float> (x + w * 0.22f, r.getY(), w * 0.56f, r.getHeight() - 14.0f); g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (b, 3.0f); g.setColour (pale()); g.fillRoundedRectangle (b.withTop (b.getBottom() - juce::jmax (2.0f, b.getHeight() * juce::jlimit (0.0f, 1.0f, v))), 3.0f); name (g, juce::Rectangle<float> (x, r.getBottom() - 12.0f, w, 12.0f), n, juce::Justification::centred); x += w; } }
    void word_ (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& t) const { if (r.getHeight() >= 34.0f) name (g, r.withHeight (13.0f), t, juce::Justification::centredRight); }
private:
    bool low_ = false;                                           // the row at the lower end has its place; in a small window its dials are under All dials
    static float jmin_ (float a, float b) { return juce::jmin (a, b); }
};
} // namespace device
