// The Wavestation kind from the inside. Path: the square with a source at each corner, the point that wanders through it with the
// way it has come, and four points that can be put anywhere. Lists: the player's own lists of waves, step by step - which wave,
// how long, how it hands over - and up to eight recordings that can be waves.
#include "Page.h"

#include "../../dsp/effects/synth/OwnWaves.h"
#include "../../dsp/effects/synth/WaveLists.h"

using namespace juce;
using namespace mr::synth;

namespace device
{
namespace
{
class PageVector final : public Page
{
public:
    explicit PageVector (Context c) : Page (std::move (c), { "Path", "Lists" }) {}

private:
    void read() override { std::string why; fromText (ctx.data ? ctx.data() : std::string(), lists_, why); as<HasOwnFiles> ([this] (HasOwnFiles& f) { files_ = f.ownFiles (24); }); files_.resize (kOwnWaves); if (step_ >= (int) now().steps.size()) step_ = jmax (0, (int) now().steps.size() - 1); }
    WaveList& now() { return lists_[(size_t) list_]; } void keep (bool drag = false) { write (toText (lists_), drag); }
    String waveName (int w) const { const auto& c = ctx.params()[(size_t) id ("osc-a")].choices; const int n = wavesOfVectorPath(); return w < n ? text (c[(size_t) w + 1]) : isPositiveAndBelow (w - n, kOwnWaves) && files_[(size_t) (w - n)].there ? text (files_[(size_t) (w - n)].name) : "File " + String (w - n + 1); }
    String sourceName (int i) const { static const char* const own[] { "own-a", "own-b", "own-c", "own-d" }; static const char* const osc[] { "osc-a", "osc-b", "osc-c", "osc-d" }; const int p = id (choice (own[i]) > 0 ? own[i] : osc[i]); return format (ctx.params()[(size_t) p], ctx.get (p)); }

    void place (Rectangle<float> a) override
    {
        if (part() == 0)
        {
            const float s = jmin (a.getHeight() - 32.0f, a.getWidth() * 0.34f); auto left = a.removeFromLeft (s + 70.0f); square_ = Rectangle<float> (s, s).withCentre ({ left.getCentreX(), left.getCentreY() }); a.removeFromLeft (16.0f); lightSize = 120.0f; lightAt = square_.getCentre();
            auto row = a.removeFromTop (46.0f); const float w = row.getWidth() / 4.0f; keys ("path", row.removeFromLeft (w).withTrimmedRight (8.0f)); keys ("loop", row.removeFromLeft (w).withTrimmedRight (8.0f)); keys ("path-sync", row.removeFromLeft (w).withTrimmedRight (8.0f)); keys ("sound", row); a.removeFromTop (6.0f);
            for (const auto& set_ : { std::array<const char*, 4> { "osc-a", "osc-b", "osc-c", "osc-d" }, std::array<const char*, 4> { "own-a", "own-b", "own-c", "own-d" } }) { auto r = a.removeFromTop (44.0f); for (const auto* p : set_) keys (p, r.removeFromLeft (w).withTrimmedRight (8.0f)); a.removeFromTop (4.0f); } a.removeFromTop (4.0f); dials ({ "depth", "path-time", "p1t", "p2t", "p3t", "cutoff", "attack", "release", "space" }, a, 84.0f); return;
        }
        auto head = a.removeFromTop (26.0f); a.removeFromTop (10.0f); const auto button = [&] (const String& t, float w, std::function<void()> go, std::function<bool()> on = {}, const String& tip = {}) { word (head.removeFromLeft (w), t, std::move (go), std::move (on), tip); head.removeFromLeft (5.0f); };
        for (int i = 0; i < kOwnLists; ++i) button ("List " + String (i + 1), 54.0f, [this, i] { list_ = i; step_ = 0; again(); }, [this, i] { return list_ == i; }); head.removeFromLeft (8.0f); button ("Start from", 82.0f, [this] { from(); }, {}, "A list the instrument brings, to change it"); button ("Add step", 74.0f, [this] { auto& l = now(); if ((int) l.steps.size() >= kMostListSteps) return; const bool all = l.to + 1 >= (int) l.steps.size(); ListStep s = l.steps.empty() ? ListStep {} : l.steps[(size_t) step_]; l.steps.insert (l.steps.begin() + (l.steps.empty() ? 0 : step_ + 1), s); step_ = l.steps.size() == 1 ? 0 : step_ + 1; if (all) l.to = (int) l.steps.size() - 1; keep(); again(); }); button ("Take out", 74.0f, [this] { auto& l = now(); if (l.steps.empty()) return; l.steps.erase (l.steps.begin() + step_); const int last = jmax (0, (int) l.steps.size() - 1); l.to = jmin (l.to, last); l.from = jmin (l.from, l.to); step_ = jmin (step_, last); keep(); again(); });
        head.removeFromLeft (8.0f); for (int i = 0; i < 4; ++i) button (String::charToString ((juce_wchar) ('A' + i)), 28.0f, [this, i] { const auto p = "own-" + String::charToString ((juce_wchar) ('a' + i)); set (p.toRawUTF8(), choice (p.toRawUTF8()) == kOwnWaves + 1 + list_ ? 0.0f : (float) (kOwnWaves + 1 + list_)); }, [this, i] { const auto p = "own-" + String::charToString ((juce_wchar) ('a' + i)); return choice (p.toRawUTF8()) == kOwnWaves + 1 + list_; }, "The source plays this list");
        auto files = a.removeFromBottom (44.0f); a.removeFromBottom (10.0f); auto low = a.removeFromBottom (46.0f); a.removeFromBottom (10.0f); time_ = a; lightAt = { time_.getX() + time_.getWidth() * 0.5f, time_.getCentreY() }; lightSize = 130.0f;
        if (! now().steps.empty())
        {
            struct One { const char* name; int lo, hi, home; std::function<int (const ListStep&)> get; std::function<void (ListStep&, int)> put; std::function<String (int)> show; }; const One all[] { { "Wave", 0, wavesOfVectorPath() + kOwnWaves - 1, 0, [] (const ListStep& s) { return s.wave; }, [] (ListStep& s, int v) { s.wave = v; }, [this] (int v) { return waveName (v); } }, { "Semitones", -48, 48, 0, [] (const ListStep& s) { return s.semi; }, [] (ListStep& s, int v) { s.semi = v; }, {} }, { "Cents", -100, 100, 0, [] (const ListStep& s) { return s.cents; }, [] (ListStep& s, int v) { s.cents = v; }, {} }, { "Level", 0, 150, 100, [] (const ListStep& s) { return roundToInt (s.level * 100.0); }, [] (ListStep& s, int v) { s.level = 0.01 * v; }, [] (int v) { return String (v) + " %"; } },
                { "Length", 1, 192, 12, [] (const ListStep& s) { return s.length; }, [] (ListStep& s, int v) { s.length = v; }, [] (int v) { return String (v) + " / 24"; } }, { "Crossfade", 1, 192, 4, [] (const ListStep& s) { return s.fade; }, [] (ListStep& s, int v) { s.fade = v; }, [] (int v) { return String (v) + " / 24"; } } };
            auto r = low; r.removeFromRight (250.0f); const float w = r.getWidth() / 6.6f; for (int i = 0; i < 6; ++i) { const auto& o = all[i]; Field f; f.r = r.removeFromLeft (i == 0 ? w * 1.6f : w).withTrimmedRight (6.0f); f.name = o.name; f.lo = o.lo; f.hi = o.hi; f.home = o.home; f.get = [this, get = o.get] { return isPositiveAndBelow (step_, (int) now().steps.size()) ? get (now().steps[(size_t) step_]) : 0; }; f.put = [this, put = o.put] (int v, bool drag) { if (isPositiveAndBelow (step_, (int) now().steps.size())) { put (now().steps[(size_t) step_], v); keep (drag); } }; f.show = o.show; field (std::move (f)); }
            auto l = low.removeFromRight (242.0f).withHeight (28.0f); word (l.removeFromLeft (76.0f), "Loop from", [this] { now().from = step_; now().to = jmax (now().to, step_); keep(); }, [this] { return now().from == step_; }); l.removeFromLeft (5.0f); word (l.removeFromLeft (62.0f), "Loop to", [this] { now().to = step_; if (now().from > step_) now().from = step_; keep(); }, [this] { return now().from >= 0 && now().to == step_; }); l.removeFromLeft (5.0f); word (l, "There, back", [this] { now().turns = ! now().turns; keep(); }, [this] { return now().turns; }, "Runs to the end of the loop and back again");
        }
        const float w = files.getWidth() / (float) kOwnWaves; for (int i = 0; i < kOwnWaves; ++i) { const auto r = Rectangle<float> (files.getX() + w * (float) i, files.getY() + 16.0f, w - 6.0f, 26.0f); word (r, files_[(size_t) i].path.empty() ? "+" : text (files_[(size_t) i].name), [this, i] { file (i); }, {}, "A recording of yours as a wave"); note (r.translated (0.0f, -16.0f).withHeight (14.0f), [this, i] { const auto& f = files_[(size_t) i]; return "File " + String (i + 1) + (f.path.empty() ? String() : f.there ? (f.loops ? String (", loop") : String (", hit")) : String (", missing")); }); }
    }
    void file (int i)
    {
        const auto pick = [this, i] { ctx.choose ("Load a wave", "*.wav", false, [this, i] (const StringArray& f) { files (withFile (ctx.resource(), i, f[0].toStdString())); }); }; if (files_[(size_t) i].path.empty()) { pick(); return; }
        PopupMenu m; m.addSectionHeader (text (files_[(size_t) i].there ? files_[(size_t) i].name : files_[(size_t) i].name + ": " + files_[(size_t) i].why)); m.addItem (1, files_[(size_t) i].there ? "Another file" : "Find it"); m.addItem (2, "Take it out"); m.addItem (3, "Play it on A", files_[(size_t) i].there); m.showMenuAsync (PopupMenu::Options().withMousePosition(), [safe = SafePointer<PageVector> (this), i, pick] (int r) { if (safe == nullptr) return; if (r == 1) pick(); else if (r == 2) safe->files (withFile (safe->ctx.resource(), i, {})); else if (r == 3) safe->set ("own-a", (float) (i + 1)); });
    }
    void from()
    {
        PopupMenu m; const auto& c = ctx.params()[(size_t) id ("osc-a")].choices; const int first = wavesOfVectorPath() + 1; for (int i = first; i < (int) c.size(); ++i) m.addItem (i - first + 1, text (c[(size_t) i]).fromFirstOccurrenceOf (": ", false, false)); m.showMenuAsync (PopupMenu::Options().withMousePosition(), [safe = SafePointer<PageVector> (this)] (int r) { if (safe == nullptr || r == 0) return; safe->now() = builtInList (r - 1); safe->step_ = 0; safe->keep(); safe->again(); });
    }

    Point<float> spotOf (float x, float y) const { return { square_.getCentreX() + 0.5f * square_.getWidth() * x, square_.getCentreY() - 0.5f * square_.getHeight() * y }; }
    Point<float> point (int i) const { const auto n = "p" + String (i); return { value ((n + "x").toRawUTF8()) * 0.01f, value ((n + "y").toRawUTF8()) * 0.01f }; }
    void draw (Graphics& g) override
    {
        if (part() == 1) { drawList (g); return; }
        // A and C lie at the ends of the horizontal axis, B and D at those of the vertical one, so the square stands on its corner.
        const Point<float> corner[] { spotOf (-1, 0), spotOf (0, 1), spotOf (1, 0), spotOf (0, -1) }; Path p; p.startNewSubPath (corner[0]); for (int i = 1; i < 4; ++i) p.lineTo (corner[i]); p.closeSubPath(); g.setColour (Colours::white.withAlpha (0.06f)); g.fillPath (p); g.setColour (white (0.25f)); g.strokePath (p, PathStrokeType (1.2f)); g.drawLine ({ corner[0], corner[2] }, 0.6f); g.drawLine ({ corner[1], corner[3] }, 0.6f);
        const float x = here_.x, y = here_.y, u = jlimit (-1.0f, 1.0f, x + y), w = jlimit (-1.0f, 1.0f, y - x), up = 0.5f + 0.5f * u, vp = 0.5f + 0.5f * w; const float share[] { (1 - up) * vp, up * vp, up * (1 - vp), (1 - up) * (1 - vp) }; const char* const letters[] { "A", "B", "C", "D" };
        for (int i = 0; i < 4; ++i) { const auto c = corner[i]; const float r = 9.0f + 9.0f * share[i]; g.setColour (pale (0.25f + 0.75f * share[i])); g.fillEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c)); theme::write (g, letters[i], Rectangle<float> (20.0f, 20.0f).withCentre (c), theme::strong (12.0f), theme::night, Justification::centred); const auto label = i == 1 ? Rectangle<float> (120.0f, 13.0f).withCentre ({ c.x, c.y - 22.0f }) : i == 3 ? Rectangle<float> (120.0f, 13.0f).withCentre ({ c.x, c.y + 22.0f }) : Rectangle<float> (64.0f, 13.0f).withCentre ({ c.x + (i == 0 ? -4.0f : 4.0f), c.y + 26.0f }); name (g, label, sourceName (i) == "From the sound" ? String ("Of the sound") : sourceName (i), Justification::centred); }
        if (choice ("path") == 2) { Path q; for (int i = 0; i < 4; ++i) { const auto c = spotOf (point (i).x, point (i).y); if (i == 0) q.startNewSubPath (c); else q.lineTo (c); } const int l = choice ("loop"); if (l == 0 || l == 2) q.closeSubPath(); g.setColour (white (0.5f)); g.strokePath (q, PathStrokeType (1.6f)); for (int i = 0; i < 4; ++i) { const auto c = spotOf (point (i).x, point (i).y); grip (g, c, i == hold_); name (g, Rectangle<float> (14.0f, 12.0f).withCentre ({ c.x + 11.0f, c.y - 9.0f }), String (i), Justification::centred, true); } }
        for (size_t i = 1; i < trail_.size(); ++i) { g.setColour (pale (0.7f * (float) i / (float) trail_.size())); g.drawLine ({ spotOf (trail_[i - 1].x, trail_[i - 1].y), spotOf (trail_[i].x, trail_[i].y) }, 2.2f); } g.setColour (white()); g.fillEllipse (Rectangle<float> (12.0f, 12.0f).withCentre (spotOf (x, y)));
    }
    Rectangle<float> block (int i) const { const auto& l = lists_[(size_t) list_]; float all = 0.0f, before = 0.0f; for (int k = 0; k < (int) l.steps.size(); ++k) { const float w = std::sqrt ((float) l.steps[(size_t) k].length); if (k < i) before += w; all += w; } return { time_.getX() + 4.0f + (time_.getWidth() - 8.0f) * before / all, time_.getY() + 14.0f, (time_.getWidth() - 8.0f) * std::sqrt ((float) l.steps[(size_t) i].length) / all, time_.getHeight() - 18.0f }; }
    void drawList (Graphics& g)
    {
        ground (g, time_); const auto& l = now(); if (l.steps.empty()) { g.setColour (theme::faint.withMultipliedAlpha (lit())); g.setFont (theme::body()); g.drawFittedText ("This list is empty. Add a step, or start from a list the instrument brings.", time_.reduced (16.0f).toNearestInt(), Justification::centred, 2); return; }
        int plays = -1; static const char* const own[] { "own-a", "own-b", "own-c", "own-d" }; static const char* const at_[] { "Step of A", "Step of B", "Step of C", "Step of D" }; for (int i = 0; i < 4; ++i) if (choice (own[i]) == kOwnWaves + 1 + list_ && plays < 0) plays = roundToInt (reads (at_[i])) - 1; const int n = (int) l.steps.size();
        for (int i = 0; i < n; ++i)
        {
            const auto& s = l.steps[(size_t) i]; const auto b = block (i).reduced (1.5f, 0.0f); const bool here = i == step_, now_ = i == plays; const float tall = b.getHeight() * jlimit (0.04f, 1.0f, 0.30f + 0.60f * (float) s.level * (s.level > 0.0 ? 1.0f : 0.0f)) * (s.level > 0.0 ? 1.0f : 0.15f), over = jmin (1.0f, (float) s.fade / (float) jmax (1, s.length)) * b.getWidth(); const auto r = b.withTop (b.getBottom() - tall); Path p; p.addRoundedRectangle (r, 5.0f); g.setColour (now_ ? white (0.9f) : pale (here ? 0.75f : 0.40f)); g.fillPath (p); if (here) { g.setColour (white()); g.strokePath (p, PathStrokeType (1.8f)); }
            // The part of the step in which the next wave comes in.
            Path f; f.startNewSubPath (r.getRight() - over, r.getY()); f.lineTo (r.getRight(), r.getBottom()); f.lineTo (r.getRight(), r.getY()); f.closeSubPath(); g.setColour (theme::ground.withAlpha (0.45f)); g.fillPath (f); if (b.getWidth() > 30.0f) { theme::write (g, waveName (s.wave), Rectangle<float> (r.getX() + 5.0f, jmin (r.getY() + 3.0f, b.getBottom() - 18.0f), r.getWidth() - 10.0f, 14.0f), theme::font (11.0f), now_ && r.getHeight() > 20.0f ? theme::night : white()); if (s.semi != 0) theme::write (g, (s.semi > 0 ? "+" : "") + String (s.semi), r.reduced (5.0f, 3.0f).removeFromBottom (13.0f), theme::font (11.0f), now_ ? theme::night : white (0.8f)); }
        }
        if (l.from >= 0) { const auto a = block (jmin (l.from, n - 1)), b = block (jmin (l.to, n - 1)); const float y = time_.getY() + 7.0f; g.setColour (white (0.8f)); g.fillRect (a.getX(), y, b.getRight() - a.getX(), 1.5f); g.fillRect (a.getX(), y - 3.0f, 1.5f, 8.0f); g.fillRect (b.getRight() - 1.5f, y - 3.0f, 1.5f, 8.0f); }
    }

    bool press (const MouseEvent& e) override
    {
        hold_ = -1; if (part() == 1) { for (int i = 0; i < (int) now().steps.size(); ++i) if (block (i).contains (e.position)) { step_ = i; again(); return true; } return false; }
        for (int i = 0; i < 4 && choice ("path") == 2; ++i) if (spotOf (point (i).x, point (i).y).getDistanceFrom (e.position) < 13.0f) hold_ = i; if (hold_ >= 0) return true; if (! square_.expanded (6.0f).contains (e.position)) return false; hold_ = 9; pull (e); return true;
    }
    void pull (const MouseEvent& e) override
    {
        if (part() == 1 || hold_ < 0) return; float x = jlimit (-1.0f, 1.0f, (e.position.x - square_.getCentreX()) * 2.0f / square_.getWidth()), y = jlimit (-1.0f, 1.0f, (square_.getCentreY() - e.position.y) * 2.0f / square_.getHeight()); if (const float n = std::abs (x) + std::abs (y); n > 1.0f) { x /= n; y /= n; }
        if (hold_ == 9) { set ("x", 100.0f * x); set ("y", 100.0f * y); } else { const auto n = "p" + String (hold_); set ((n + "x").toRawUTF8(), 100.0f * x); set ((n + "y").toRawUTF8(), 100.0f * y); }
    }
    void letGo (const MouseEvent&) override { hold_ = -1; }
    bool moves (float) override
    {
        const Point<float> now_ { reads ("Position A-C"), reads ("Position D-B") }; const bool other = now_.getDistanceFrom (here_) > 0.0005f; here_ = now_; if (other) { trail_.push_back (now_); if (trail_.size() > 90) trail_.erase (trail_.begin()); } else if (! trail_.empty()) trail_.erase (trail_.begin()); if (part() == 0) lightAt = spotOf (here_.x * 0.6f, here_.y * 0.6f); const int s = roundToInt (reads ("Step of A") * 1000.0f + reads ("Step of B") * 100.0f + reads ("Step of C") * 10.0f + reads ("Step of D")); const bool steps = s != seen_; seen_ = s; return other || steps || ! trail_.empty();
    }

    WaveLists lists_; std::vector<OwnFile> files_ = std::vector<OwnFile> (kOwnWaves); std::vector<Point<float>> trail_; Rectangle<float> square_, time_; Point<float> here_; int list_ = 0, step_ = 0, hold_ = -1, seen_ = -1; using Page::files;
};
} // namespace
std::unique_ptr<DeviceView> pageVector (Context c) { return std::make_unique<PageVector> (std::move (c)); }
} // namespace device
