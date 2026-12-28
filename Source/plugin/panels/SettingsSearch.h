#pragma once
// The search at the top of the settings (DESIGN_V5 3-8). It finds every setting of the app: those on the page, by their
// name or by what is wrong ("crackle", "howl", "too quiet"), and those that stand where they are used, such as the noise
// gate. What is found is a list over the page; Return or a click goes there.
#include "../Search.h"
#include "../Theme.h"

namespace settings
{
struct Entry
{
    juce::String name, about, where;                      // where: empty for one that stands on this page
    juce::Component* control = nullptr; std::function<void()> go;
    std::vector<SearchText> words;                        // the name first, then what else people call it
};
// words: what else it is called, apart by "|". Korean words are found as well.
inline Entry entry (const juce::String& name, const juce::String& about, const char* words, juce::Component* c, const juce::String& where = {}, std::function<void()> go = {})
{
    Entry e { name, about, where, c, std::move (go), {} }; e.words.push_back (SearchText (name)); for (const auto& w : juce::StringArray::fromTokens (juce::String::fromUTF8 (words), "|", "")) e.words.push_back (SearchText (w)); e.words.push_back (SearchText (about)); return e;
}

class Found : public juce::Component
{
public:
    static constexpr int kRow = 48;
    Found() { setOpaque (true); setTitle ("Settings found"); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    std::function<void (const Entry&)> onGo;
    void look (const std::vector<Entry>& all, const juce::String& typed)
    {
        const SearchQuery q (typed); std::vector<std::pair<int, const Entry*>> hits; if (! q.empty()) for (const auto& e : all) if (e.go != nullptr || (e.control != nullptr && e.control->isEnabled())) if (const int s = q.score (e.words); s > 0) hits.push_back ({ s, &e });
        std::stable_sort (hits.begin(), hits.end(), [] (auto& a, auto& b) { return a.first > b.first; }); shown.clear(); for (auto& h : hits) shown.push_back (h.second); chosen = 0; over_ = -1; typed_ = typed; repaint();
    }
    void step (int by) { if (! shown.empty()) { chosen = juce::jlimit (0, juce::jmin (rows(), (int) shown.size()) - 1, chosen + by); repaint(); } }
    bool take() { if (! juce::isPositiveAndBelow (chosen, (int) shown.size())) return false; const auto e = *shown[(size_t) chosen]; if (onGo) onGo (e); return true; }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::panel); if (shown.empty()) { theme::write (g, "Nothing found. Try the name, or what is wrong: crackle, howl, quiet", getLocalBounds().removeFromTop (40).toFloat(), theme::body(), theme::dim); return; }
        for (int i = 0; i < juce::jmin (rows(), (int) shown.size()); ++i)
        {
            const auto& e = *shown[(size_t) i]; auto a = row (i); const bool here = i == chosen, lit = here || i == over_; if (lit) theme::fill (g, a.reduced (0.0f, 1.0f), theme::fieldRadius, juce::Colours::white.withAlpha (0.09f)); if (here) theme::keysHere (g, a.reduced (0.0f, 1.0f), theme::fieldRadius);
            a.reduce (14.0f, 5.0f); if (e.where.isNotEmpty()) { const float w = juce::GlyphArrangement::getStringWidth (theme::body(), e.where) + 6.0f; theme::write (g, e.where, a.removeFromRight (w), theme::body(), theme::dim, juce::Justification::centredRight); a.removeFromRight (12.0f); }
            theme::write (g, e.name, a.removeFromTop (a.getHeight() * 0.54f), theme::bodyStrong(), theme::ink); theme::write (g, e.about, a, theme::caption(), theme::faint);
        }
    }
    void mouseMove (const juce::MouseEvent& e) override { const int i = at (e.position.y); if (i != over_) { over_ = i; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override   { over_ = -1; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override   { if (const int i = at (e.position.y); i >= 0) { chosen = i; take(); } }
    std::vector<const Entry*> shown; int chosen = 0;
private:
    int rows() const { return juce::jmax (1, getHeight() / kRow); }
    juce::Rectangle<float> row (int i) const { return juce::Rectangle<float> (0.0f, (float) (i * kRow), (float) juce::jmin (760, getWidth()), (float) kRow); }
    int at (float y) const { const int i = (int) (y / (float) kRow); return y >= 0.0f && i < juce::jmin (rows(), (int) shown.size()) ? i : -1; }
    int over_ = -1; juce::String typed_;
};
} // namespace settings
