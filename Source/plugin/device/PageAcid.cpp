// The TB-303 kind from the inside: sixteen steps as a line of notes, under each what it does - accent, slide, held on, rest - and
// the few dials that make the sound. The keys play by themselves, start the pattern, or move it; the step that sounds is white.
#include "Page.h"

#include "../../dsp/effects/synth/AcidSteps.h"

using namespace juce;
using namespace mr::synth;

namespace device
{
namespace
{
class PageAcid final : public Page
{
public:
    explicit PageAcid (Context c) : Page (std::move (c), { "Steps" }) {}

private:
    static constexpr int kLow = -12, kHigh = 24;
    void read() override { std::string why; fromText (ctx.data ? ctx.data() : std::string(), edits_, why); }
    int which() const { return jlimit (0, kAcidPatterns - 1, choice ("pattern")); } int length() const { return choice ("length") + 1; }
    AcidPattern now() const { return edits_.changed[(size_t) which()] ? edits_.pattern[(size_t) which()] : acidPattern (which()); }
    void change (const std::function<void (AcidPattern&)>& to, bool drag = false) { auto e = edits_; auto p = now(); to (p); e.changed[(size_t) which()] = ! (p == acidPattern (which())); e.pattern[(size_t) which()] = p; write (toText (e), drag); }

    void place (Rectangle<float> a) override
    {
        auto head = a.removeFromTop (30.0f); a.removeFromTop (10.0f); keys ("play", head.removeFromLeft (jmin (320.0f, head.getWidth() * 0.36f)), false); head.removeFromLeft (10.0f); keys ("pattern", head.removeFromLeft (150.0f), false); head.removeFromLeft (8.0f); keys ("root", head.removeFromLeft (64.0f), false); head.removeFromLeft (8.0f); keys ("rate", head.removeFromLeft (72.0f), false); head.removeFromLeft (8.0f);
        word (head.removeFromLeft (62.0f).withSizeKeepingCentre (62.0f, 28.0f), "Clear", [this] { change ([] (AcidPattern& p) { p = {}; p.mark.fill ('-'); }); }, {}, "Sixteen rests"); head.removeFromLeft (6.0f); word (head.removeFromLeft (78.0f).withSizeKeepingCentre (78.0f, 28.0f), "As it was", [this] { change ([this] (AcidPattern& p) { p = acidPattern (which()); }); }, {}, "Brings the pattern back that was there first");
        auto low = a.removeFromBottom (jlimit (62.0f, 92.0f, a.getHeight() * 0.33f)); a.removeFromBottom (10.0f); keys ("wave", low.removeFromLeft (112.0f).withHeight (46.0f)); low.removeFromLeft (12.0f); dials ({ "tuning", "cutoff", "resonance", "envmod", "decay", "accent", "slide", "gate", "swing" }, low);
        names_ = a.removeFromLeft (52.0f); marks_ = a.removeFromBottom (3.0f * 20.0f); a.removeFromBottom (6.0f); notes_ = a; lightSize = 120.0f; lightAt = { column (0).getCentreX() + 40.0f, notes_.getCentreY() };
    }
    Rectangle<float> column (int i) const { const float w = notes_.getWidth() / 16.0f; return { notes_.getX() + w * (float) i, notes_.getY(), w, notes_.getHeight() }; }
    float yOf (float note) const { return jmap (note, (float) kLow - 1.0f, (float) kHigh + 1.0f, notes_.getBottom(), notes_.getY()); }

    void draw (Graphics& g) override
    {
        const auto p = now(); const int size = length(), step = roundToInt (reads ("Step")) - 1; const bool runs = choice ("play") > 0; ground (g, notes_);
        for (const int n : { -12, 0, 12, 24 }) { g.setColour (white (n == 0 ? 0.24f : 0.10f)); g.fillRect (notes_.getX(), yOf ((float) n) - 0.5f, notes_.getWidth(), 1.0f); name (g, Rectangle<float> (names_.getX(), yOf ((float) n) - 7.0f, names_.getWidth() - 8.0f, 14.0f), n == 0 ? "Root" : (n > 0 ? "+" : "") + String (n), Justification::centredRight); } for (int i = 0; i <= 16; i += 4) { g.setColour (white (0.10f)); g.fillRect (jmin (notes_.getRight() - 1.0f, column (jmin (i, 15)).getX() + (i == 16 ? column (0).getWidth() : 0.0f)), notes_.getY(), 1.0f, notes_.getHeight()); }
        const char* const rows[] { "Accent", "Slide", "Rest, tie" }; for (int r = 0; r < 3; ++r) name (g, Rectangle<float> (names_.getX() - 6.0f, marks_.getY() + 20.0f * (float) r, names_.getWidth() - 2.0f, 18.0f), rows[r], Justification::centredRight);
        for (int i = 0; i < 16; ++i)
        {
            const auto c = column (i); const bool here = runs && i == step, in = i < size, sounds = ! p.rests (i) && ! p.holds (i); const auto tone = here ? white() : pale (in ? 0.95f : 0.25f); const float y = yOf ((float) p.note[(size_t) i]), tall = jmax (6.0f, notes_.getHeight() / 38.0f * 2.2f);
            if (here) { g.setColour (white (0.08f)); g.fillRect (c); }
            // A held note goes on from the one before it; a slide leans over to the next.
            if (sounds) { int end = i + 1; while (end < size && p.holds (end)) ++end; const float right = column (jmin (15, end - 1)).getRight() - (p.slides (i) ? 0.0f : c.getWidth() * 0.32f); const auto r = Rectangle<float> (c.getX() + 3.0f, y - tall * 0.5f, right - c.getX() - 3.0f, tall); g.setColour (tone); g.fillRoundedRectangle (r, tall * 0.4f); if (p.accent (i)) { g.fillRoundedRectangle (r.translated (0.0f, -tall - 2.0f).withHeight (3.0f), 1.5f); } if (p.slides (i) && i + 1 < size && ! p.rests (i + 1)) { Path q; q.startNewSubPath (r.getRight() - 4.0f, y); q.lineTo (column (i + 1).getX() + 5.0f, yOf ((float) p.note[(size_t) i + 1])); g.strokePath (q, PathStrokeType (3.0f)); } }
            for (int r = 0; r < 3; ++r) { const auto m = mark (i, r); const bool set_ = r == 0 ? p.accent (i) : r == 1 ? p.slides (i) : ! sounds; theme::fill (g, m, 6.0f, set_ ? white (in ? 1.0f : 0.35f) : Colours::white.withAlpha (in ? 0.10f : 0.04f)); if (r == 2 && set_) theme::write (g, p.holds (i) ? "tie" : "rest", m, theme::strong (10.5f), theme::night, Justification::centred); }
        }
    }
    Rectangle<float> mark (int i, int r) const { const auto c = column (i); return { c.getX() + 3.0f, marks_.getY() + 20.0f * (float) r, c.getWidth() - 6.0f, 17.0f }; }

    bool press (const MouseEvent& e) override
    {
        held_ = -1; for (int i = 0; i < 16; ++i) for (int r = 0; r < 3; ++r) if (mark (i, r).contains (e.position))
        {
            change ([i, r] (AcidPattern& p) { const bool plays = ! p.rests (i) && ! p.holds (i); if (r == 2) p.mark[(size_t) i] = plays ? '-' : p.rests (i) ? '~' : '.'; else p.set (i, r == 0 ? ! (plays && p.accent (i)) : plays && p.accent (i), r == 1 ? ! (plays && p.slides (i)) : plays && p.slides (i)); }); return true;
        }
        if (! notes_.contains (e.position)) return false; held_ = jlimit (0, 15, (int) ((e.position.x - notes_.getX()) / notes_.getWidth() * 16.0f)); to (e, false); return true;
    }
    void to (const MouseEvent& e, bool drag) { const int i = jlimit (0, 15, (int) ((e.position.x - notes_.getX()) / notes_.getWidth() * 16.0f)), n = jlimit (kLow, kHigh, roundToInt (jmap (e.position.y, notes_.getBottom(), notes_.getY(), (float) kLow - 1.0f, (float) kHigh + 1.0f))); const auto p = now(); if (p.note[(size_t) i] == n && ! p.rests (i) && ! p.holds (i)) return; change ([i, n] (AcidPattern& q) { q.note[(size_t) i] = (signed char) n; if (q.rests (i) || q.holds (i)) q.mark[(size_t) i] = '.'; }, drag); }
    void pull (const MouseEvent& e) override { if (held_ >= 0) to (e, true); }
    void twice (const MouseEvent& e) override { if (notes_.contains (e.position)) { const int i = jlimit (0, 15, (int) ((e.position.x - notes_.getX()) / notes_.getWidth() * 16.0f)); change ([i] (AcidPattern& p) { p.mark[(size_t) i] = '-'; }); } }
    bool moves (float) override { const int s = roundToInt (reads ("Step")); const bool other = s != seen_; seen_ = s; if (choice ("play") > 0 && s > 0) lightAt = { jmax (notes_.getX() + 60.0f, column (jlimit (0, 15, s - 1)).getCentreX()), notes_.getCentreY() }; return other; }

    AcidEdits edits_; Rectangle<float> names_, notes_, marks_; int held_ = -1, seen_ = -1;
};
} // namespace
std::unique_ptr<DeviceView> pageAcid (Context c) { return std::make_unique<PageAcid> (std::move (c)); }
} // namespace device
