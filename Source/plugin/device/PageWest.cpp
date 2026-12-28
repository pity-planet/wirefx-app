// The Buchla kind from the inside: a panel in two bands that never meet. Above, square sockets and thin cables for voltages: what
// moves, and what is moved. Below, round sockets and thick cables for sound. Broken lines are the wiring it comes with; they can
// be pulled like any other. Beside it the five steps, and the depth of the cable that was touched last.
#include "Page.h"

#include "../../dsp/effects/synth/WestPatch.h"

using namespace juce;
namespace west = mr::synth::west;

namespace device
{
namespace
{
class PageWest final : public Page
{
public:
    explicit PageWest (Context c) : Page (std::move (c), { "Cables" }) {}

private:
    void read() override { std::string why; west::fromText (ctx.data ? ctx.data() : std::string(), patch_, why); if (chosen_ >= west::numNormal + (int) patch_.cables.size()) chosen_ = -1; }
    void keep (bool drag = false) { write (west::toText (patch_), drag); }

    void place (Rectangle<float> a) override
    {
        auto low = a.removeFromBottom (jlimit (62.0f, 84.0f, a.getHeight() * 0.29f)); a.removeFromBottom (10.0f); auto side = a.removeFromRight (jmin (228.0f, a.getWidth() * 0.27f)); a.removeFromRight (16.0f); panel_ = a; lightAt = out (true, west::gateOut); lightSize = 110.0f;
        keys ("trigger", low.removeFromLeft (176.0f).withHeight (46.0f)); low.removeFromLeft (10.0f); dials ({ "timbre", "symmetry", "order", "modfreq", "index", "attack", "sustain", "decay", "period", "gate" }, low);
        // The cable that was touched last.
        auto top = side.removeFromTop (60.0f); about_ = top.removeFromTop (16.0f); if (chosen_ >= 0)
        {
            const bool own = chosen_ >= west::numNormal; if (own) { Field f; f.r = top.withWidth (84.0f).withHeight (44.0f); f.name = "Amount"; f.lo = -100; f.hi = 100; f.home = 50; f.get = [this] { return roundToInt (10.0 * cable().amount); }; f.put = [this] (int v, bool drag) { cable().amount = 0.1 * v; keep (drag); }; f.show = [] (int v) { return String (0.1 * v, 1); }; field (std::move (f)); }
            word (Rectangle<float> (own ? 92.0f : 0.0f, 0.0f, 84.0f, 28.0f) + top.getPosition(), own || patch_.plugged[(size_t) chosen_] ? "Pull out" : "Plug in", [this, own] { if (own) { patch_.cables.erase (patch_.cables.begin() + (chosen_ - west::numNormal)); chosen_ = -1; } else patch_.plugged[(size_t) chosen_] = ! patch_.plugged[(size_t) chosen_]; keep(); again(); }); if (! own && *west::kNormals[chosen_].dial != 0) { if (const int p = id (west::kNormals[chosen_].dial); p >= 0) note (Rectangle<float> (top.getX() + 92.0f, top.getY(), top.getWidth() - 92.0f, 28.0f), [this, p] { return "Depth: " + text (ctx.params()[(size_t) p].name) + " " + format (ctx.params()[(size_t) p], ctx.get (p)); }); }
        }
        side.removeFromTop (4.0f); auto foot = side.removeFromBottom (24.0f); side.removeFromBottom (6.0f); for (int n = 3; n <= 5; ++n) word (foot.removeFromLeft (30.0f).withTrimmedRight (4.0f), String (n), [this, n] { patch_.steps.count = n; keep(); }, [this, n] { return patch_.steps.count == n; }, "Steps"); foot.removeFromLeft (4.0f); word (foot.removeFromLeft (64.0f), "By keys", [this] { patch_.steps.byKeys = ! patch_.steps.byKeys; keep(); }, [this] { return patch_.steps.byKeys; }, "Every key is the next step. Otherwise the pulser steps"); foot.removeFromLeft (4.0f); word (foot, "As it was", [this] { patch_ = {}; chosen_ = -1; keep(); again(); }, {}, "The wiring it comes with");
        steps_ = side;
    }
    // Between pulling a cable out and laying the page out anew its field is still there and asks for a cable that is gone: the app went down with it.
    west::Cable& cable() { static west::Cable gone; const int i = chosen_ - west::numNormal; return isPositiveAndBelow (i, (int) patch_.cables.size()) ? patch_.cables[(size_t) i] : (gone = {}); }

    // --- sockets
    Rectangle<float> band (bool sound) const { const float h = (panel_.getHeight() - 10.0f) * 0.5f; return { panel_.getX(), panel_.getY() + (sound ? h + 10.0f : 0.0f), panel_.getWidth(), h }; }
    Point<float> out (bool sound, int i) const { const auto b = band (sound); const int n = sound ? (int) west::numOut : (int) west::numFrom; return { b.getX() + b.getWidth() * ((float) i + 0.5f) / (float) n, b.getY() + 24.0f }; } Point<float> in (bool sound, int i) const { const auto b = band (sound); const int n = sound ? (int) west::numIn : (int) west::numTo; return { b.getX() + b.getWidth() * ((float) i + 0.5f) / (float) n, b.getBottom() - 24.0f }; }
    struct Line { bool sound; int from, to; bool own, there; float amount; }; Line line (int i) const { if (i < west::numNormal) { const auto& n = west::kNormals[i]; return { n.sound, n.from, n.to, false, patch_.plugged[(size_t) i], 5.0f }; } const auto& c = patch_.cables[(size_t) (i - west::numNormal)]; return { c.sound, c.from, c.to, true, true, (float) c.amount }; } int lines() const { return west::numNormal + (int) patch_.cables.size(); }
    static Path hang (Point<float> a, Point<float> b, float by) { Path p; p.startNewSubPath (a); const float dip = 10.0f + std::abs (a.x - b.x) * 0.10f; p.cubicTo (a.x, a.y + dip + by, b.x, b.y - dip + by, b.x, b.y); return p; }
    Path path (int i) const { const auto l = line (i); return hang (out (l.sound, l.from), in (l.sound, l.to), l.own ? 6.0f : 0.0f); }

    void socket (Graphics& g, Point<float> p, bool sound, bool used) const { const auto r = Rectangle<float> (12.0f, 12.0f).withCentre (p); g.setColour (theme::ground); if (sound) g.fillEllipse (r.expanded (2.0f)); else g.fillRect (r.expanded (2.0f)); g.setColour (white (used ? 1.0f : 0.55f)); if (sound) { g.drawEllipse (r, 1.8f); if (used) g.fillEllipse (r.reduced (3.5f)); } else { g.drawRect (r, 1.8f); if (used) g.fillRect (r.reduced (3.5f)); } }
    void draw (Graphics& g) override
    {
        for (const bool sound : { false, true })
        {
            const auto b = band (sound); ground (g, b, 0.05f); const int no = sound ? (int) west::numOut : (int) west::numFrom, ni = sound ? (int) west::numIn : (int) west::numTo; const auto used = [&] (bool in_, int k) { for (int i = 0; i < lines(); ++i) { const auto l = line (i); if (l.there && l.sound == sound && (in_ ? l.to : l.from) == k) return true; } return false; };
            for (int i = 0; i < lines(); ++i)
            {
                const auto l = line (i); if (l.sound != sound || ! l.there) continue; const bool here = i == chosen_; auto p = path (i); const float w = (sound ? 3.4f : 1.7f) * (l.own ? 1.15f : 1.0f), loud = l.own ? 0.35f + 0.65f * jmin (1.0f, std::abs (l.amount) * 0.12f) : 0.6f; if (! l.own) { const float dash[] { 5.0f, 4.0f }; Path q; PathStrokeType (w).createDashedStroke (q, p, dash, 2); g.setColour (here ? white() : pale (loud)); g.fillPath (q); } else { g.setColour (here ? white() : pale (loud)); g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded)); }
            }
            const float cw = b.getWidth() / (float) no, dw = b.getWidth() / (float) ni; for (int i = 0; i < no; ++i) { const auto p = out (sound, i); socket (g, p, sound, used (false, i)); name (g, Rectangle<float> (cw - 4.0f, 12.0f).withCentre ({ p.x, b.getY() + 9.0f }), (sound ? west::kOutNames : west::kFromNames)[i], Justification::centred); } for (int i = 0; i < ni; ++i) { const auto p = in (sound, i); socket (g, p, sound, used (true, i)); name (g, Rectangle<float> (dw - 4.0f, 12.0f).withCentre ({ p.x, b.getBottom() - 9.0f }), (sound ? west::kInNames : west::kToNames)[i], Justification::centred); }
            { const float v = sound ? reads ("Gate") : reads ("Envelope"); const auto p = sound ? out (true, west::gateOut) : out (false, west::envelope); g.setColour (white (v)); g.fillRect (Rectangle<float> (24.0f * v, 2.0f).withCentre ({ p.x, p.y + 11.0f })); }
        }
        if (hold_ == dragging) { const auto a = out (sound_, from_); g.setColour (white()); g.strokePath (hang (a, mouse_, 0.0f), PathStrokeType (sound_ ? 3.4f : 1.8f)); }
        name (g, about_, chosen_ < 0 ? String ("Pull a cable from an upper socket to a lower one") : words (chosen_), Justification::centredLeft, chosen_ >= 0);
        // The steps: how high, and whether they strike.
        ground (g, steps_, 0.05f); bool leads = false; double depth = 0.0; for (const auto& c : patch_.cables) { if (! c.sound && c.from == west::sequence) leads = true; if (! c.sound && c.from == west::sequence && c.to == west::toPitch) depth = c.amount; } const int at_ = roundToInt (reads ("Step")) - 1;
        for (int i = 0; i < west::kSteps; ++i)
        {
            const auto b = bar (i); const bool in_ = i < patch_.steps.count, here = leads && i == at_; const float v = (float) patch_.steps.volts[(size_t) i] * 0.1f; g.setColour (Colours::white.withAlpha (0.06f)); g.fillRoundedRectangle (b, 4.0f); g.setColour (here ? white() : pale (in_ ? (leads ? 0.95f : 0.45f) : 0.15f)); g.fillRoundedRectangle (b.withTop (b.getBottom() - jmax (3.0f, v * b.getHeight())), 4.0f); name (g, Rectangle<float> (b.getWidth() + 8.0f, 12.0f).withCentre ({ b.getCentreX(), b.getY() - 8.0f }), depth != 0.0 ? String (roundToInt (v * 6.0 * depth)) + " st" : String (v * 10.0f, 1), Justification::centred);
            const auto d = Rectangle<float> (10.0f, 10.0f).withCentre ({ b.getCentreX(), b.getBottom() + 11.0f }); g.setColour (white (in_ ? 0.9f : 0.3f)); if (patch_.steps.pulse[(size_t) i]) g.fillEllipse (d); else g.drawEllipse (d, 1.4f);
        }
        if (! leads) name (g, steps_.withHeight (14.0f).translated (0.0f, 2.0f), "Heard with a cable from Sequence", Justification::centred);
    }
    Rectangle<float> bar (int i) const { const auto s = steps_.reduced (10.0f, 0.0f); const float w = s.getWidth() / (float) west::kSteps; return { s.getX() + w * (float) i + 5.0f, s.getY() + 32.0f, w - 10.0f, s.getHeight() - 54.0f }; }
    String words (int i) const { const auto l = line (i); return String (l.sound ? west::kOutNames[l.from] : west::kFromNames[l.from]) + " to " + String (l.sound ? west::kInNames[l.to] : west::kToNames[l.to]); }

    bool press (const MouseEvent& e) override
    {
        hold_ = none; mouse_ = e.position; for (int i = 0; i < west::kSteps; ++i) { const auto b = bar (i); if (Rectangle<float> (b.getX(), b.getBottom() + 2.0f, b.getWidth(), 20.0f).contains (e.position)) { patch_.steps.pulse[(size_t) i] = ! patch_.steps.pulse[(size_t) i]; keep(); return true; } if (b.expanded (4.0f, 12.0f).contains (e.position)) { hold_ = stepping; step_ = i; pull (e); return true; } }
        for (const bool sound : { false, true })
        {
            for (int i = 0; i < (sound ? (int) west::numOut : (int) west::numFrom); ++i) if (out (sound, i).getDistanceFrom (e.position) < 13.0f) { sound_ = sound; from_ = i; hold_ = dragging; return true; }
            // A cable is taken by its lower end: it hangs on the mouse then.
            for (int i = 0; i < (sound ? (int) west::numIn : (int) west::numTo); ++i) if (in (sound, i).getDistanceFrom (e.position) < 13.0f) for (int k = lines(); --k >= 0;) { const auto l = line (k); if (! l.there || l.sound != sound || l.to != i) continue; sound_ = sound; from_ = l.from; hold_ = dragging; if (l.own) patch_.cables.erase (patch_.cables.begin() + (k - west::numNormal)); else patch_.plugged[(size_t) k] = false; chosen_ = -1; keep(); return true; }
        }
        float best = 9.0f; int hit = -1; for (int i = 0; i < lines(); ++i) if (line (i).there) { Point<float> p; path (i).getNearestPoint (e.position, p); if (const float d = p.getDistanceFrom (e.position); d < best) { best = d; hit = i; } } if (hit < 0) return false; chosen_ = hit; again(); return true;
    }
    void pull (const MouseEvent& e) override { mouse_ = e.position; if (hold_ == stepping) { const auto b = bar (step_); patch_.steps.volts[(size_t) step_] = jlimit (0.0, 10.0, 10.0 * (double) (b.getBottom() - e.position.y) / b.getHeight()); if (e.mods.isShiftDown()) patch_.steps.volts[(size_t) step_] = std::round (patch_.steps.volts[(size_t) step_] * 2.0) * 0.5; keep (true); } }
    void letGo (const MouseEvent& e) override
    {
        const int was = std::exchange (hold_, none); if (was != dragging) return;
        for (const bool sound : { false, true }) for (int i = 0; i < (sound ? (int) west::numIn : (int) west::numTo); ++i) if (in (sound, i).getDistanceFrom (e.position) < 20.0f)
        {
            if (sound != sound_) { ctx.tell (sound_ ? "A sound cable goes to a round socket" : "A control cable goes to a square socket"); return; } for (int k = 0; k < west::numNormal; ++k) { const auto& n = west::kNormals[k]; if (n.sound == sound && n.from == from_ && n.to == i && ! patch_.plugged[(size_t) k]) { patch_.plugged[(size_t) k] = true; chosen_ = k; keep(); again(); return; } }
            for (int k = 0; k < (int) patch_.cables.size(); ++k) { const auto& c = patch_.cables[(size_t) k]; if (c.sound == sound && c.from == from_ && c.to == i) { chosen_ = west::numNormal + k; again(); return; } } if ((int) patch_.cables.size() >= west::kMostCables) { ctx.tell ("There are 24 cables already. Pull one out first"); return; } patch_.cables.push_back ({ sound, from_, i, sound ? 5.0 : i == west::toPitch ? 4.0 : 5.0 }); chosen_ = west::numNormal + (int) patch_.cables.size() - 1; keep(); again(); return;
        }
    }
    bool moves (float) override { const float a = reads ("Gate"), b = reads ("Envelope"), c = reads ("Step"); const bool other = a != seen_[0] || b != seen_[1] || c != seen_[2]; seen_ = { a, b, c }; return other; }

    enum { none, dragging, stepping }; west::Patch patch_; Rectangle<float> panel_, steps_, about_; Point<float> mouse_; std::array<float, 3> seen_ {}; int chosen_ = -1, hold_ = none, step_ = 0, from_ = 0; bool sound_ = false;
};
} // namespace
std::unique_ptr<DeviceView> pageWest (Context c) { return std::make_unique<PageWest> (std::move (c)); }
} // namespace device
