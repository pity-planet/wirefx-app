// The one surface on which every effect and every amp is played, the same for all of them:
//
//   who it is        the device as it looks, its maker and model, its state in one line
//   what it does     the picture of it, in lines; it can be pulled: sideways one value, up and down another
//   its dials        in the order of the original
//   its switches     what is chosen is white
//   the large scale  the value that leads, in dots; the needle inside it moves with the sound. Equalisers and
//                    cabinets have a picture in its place that is played by hand (Stage.h)
//
// Learn one and all are known. What tells the kinds apart is the colour of the light, how it answers
// what is played (Reaction.h) and the picture. (DESIGN_V5 2-3, 3-4, 3-5, 4-2, 4-4; evidence/concept.)
#include "Device.h"
#include "Face.h"
#include "KeyStrip.h"
#include "Relevance.h"
#include "Press.h"
#include "Reaction.h"
#include "Stage.h"

using namespace juce;

namespace device
{
namespace
{
constexpr float kLeft = -1.66f, kEnd = 0.36f;              // the large scale: from just under the horizontal to a little past the top

// The sounds an effect can begin with, in one line; the one that is heard is white. What does not fit is behind the last word.
// With the keys: left and right walk along the words, Return takes one.
class StartBar : public Component, public SettableTooltipClient
{
public:
    bool dock = false;      // there is no room for the keys on the card: the last word opens the dock
    explicit StartBar (DeviceView& o) : o_ (o) { setMouseCursor (MouseCursor::PointingHandCursor); setTitle ("Sounds to begin with"); setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); }
    void paint (Graphics& g) override
    {
        const float lit = 0.45f + 0.55f * o_.glow(); for (const auto& w : words_) { const bool here = w.start >= 0 && w.start == o_.start; if (here) theme::fill (g, w.r, w.r.getHeight() * 0.5f, Colours::white.withAlpha (lit)); else if (&w - words_.data() == over_) theme::fill (g, w.r, w.r.getHeight() * 0.5f, Colours::white.withAlpha (0.13f)); theme::write (g, w.t, w.r, here ? theme::strong (12.5f) : theme::font (12.5f), here ? theme::night : (w.start == kKeep ? theme::faint : theme::ink).withMultipliedAlpha (lit), Justification::centred); }
        if (hasKeyboardFocus (false) && isPositiveAndBelow (at_, (int) words_.size())) { const auto& w = words_[(size_t) at_]; theme::keysHere (g, w.r, w.r.getHeight() * 0.5f, w.start >= 0 && w.start == o_.start); }
    }
    void focusGained (FocusChangeType) override { at_ = 0; for (size_t i = 0; i < words_.size(); ++i) if (words_[i].start >= 0 && words_[i].start == o_.start) at_ = (int) i; repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }
    bool keyPressed (const KeyPress& k) override
    {
        if (k.getModifiers().isAnyModifierKeyDown() || words_.empty()) return false; if (k.isKeyCode (KeyPress::returnKey)) { take (jlimit (0, (int) words_.size() - 1, at_)); return true; }
        const int by = k.isKeyCode (KeyPress::rightKey) ? 1 : k.isKeyCode (KeyPress::leftKey) ? -1 : 0; if (by == 0) return false; at_ = jlimit (0, (int) words_.size() - 1, at_ + by); repaint(); return true;
    }
    void resized() override
    {
        words_.clear(); float x = 0.0f; const float h = (float) getHeight(), room = (float) getWidth(); const auto width = [] (const String& t) { return GlyphArrangement::getStringWidth (theme::strong (12.5f), t) + 24.0f; }; const String keep ("+ Save sound"), more ("More"), keys ("Keys"); const float own = width (keep), last = own + 4.0f + (dock ? width (keys) + 4.0f : 0.0f); bool left = false;
        for (int i = 0; i < (int) o_.starts.size(); ++i) { const auto t = o_.starts[(size_t) i].name; const float w = width (t); const bool end = i + 1 == (int) o_.starts.size(); if (x + w + last + (end ? 0.0f : width (more)) > room) { left = true; break; } words_.push_back ({ { x, 0, w, h }, t, i }); x += w + 4.0f; }
        if (left) { const float w = width (more); words_.push_back ({ { x, 0, w, h }, more, kMore }); x += w + 4.0f; } words_.push_back ({ { x, 0, own, h }, keep, kKeep }); o_.keepSpot = Rectangle<float> (x, 0, own, h).toNearestInt() + getPosition(); x += own + 4.0f; if (dock) words_.push_back ({ { x, 0, width (keys), h }, keys, kDock }); repaint();
    }
    void mouseMove (const MouseEvent& e) override { const int now = at (e.position); if (now != over_) { over_ = now; const int s = now >= 0 ? words_[(size_t) now].start : kNone; setTooltip (s == kKeep ? "Keeps these settings for this effect" : s == kDock ? "Keys at the lower edge, over the whole width" : s >= 0 ? o_.starts[(size_t) s].use : String()); repaint(); } }
    void mouseExit (const MouseEvent&) override { over_ = -1; repaint(); }
    void mouseDown (const MouseEvent& e) override
    {
        const int i = at (e.position); if (i < 0) return; const int s = words_[(size_t) i].start; if (s >= 0) { if (e.mods.isPopupMenu()) { if (o_.onStartMenu) o_.onStartMenu (s); } else if (o_.onStart) o_.onStart (s); return; } take (i);
    }
private:
    void take (int i)
    {
        const int s = words_[(size_t) i].start; if (s >= 0) { if (o_.onStart) o_.onStart (s); return; } if (s == kKeep) { if (o_.onKeep) o_.onKeep(); return; } if (s == kDock) { if (o_.ctx.dock) o_.ctx.dock(); return; }
        PopupMenu m; for (int k = 0; k < (int) o_.starts.size(); ++k) m.addItem (k + 1, o_.starts[(size_t) k].name, true, k == o_.start); m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [safe = SafePointer<StartBar> (this)] (int r) { if (safe != nullptr && r > 0 && safe->o_.onStart) safe->o_.onStart (r - 1); });
    }
    static constexpr int kKeep = -2, kMore = -3, kNone = -4, kDock = -5; struct Word { Rectangle<float> r; String t; int start; };
    int at (Point<float> p) const { for (size_t i = 0; i < words_.size(); ++i) if (words_[i].r.contains (p)) return (int) i; return -1; }
    DeviceView& o_; std::vector<Word> words_; int over_ = -1, at_ = 0;
};

class UnitView : public DeviceView
{
public:
    explicit UnitView (Context c) : DeviceView (std::move (c)), reads_ (Reaction::readsOf (ctx.info())), press_ (ctx)
    {
        const auto family = theme::familyOf (ctx.info().id); presses_ = press_.any() && (family == "dynamics" || family == "vocal");      // pressing is what it is for: then the picture shows it
        skin.print = Colours::white; skin.cap = Colour (0xff141416); lead_ = reads_.main; setTitle (text (ctx.info().name)); values_.resize (ctx.params().size());
        for (int i = 0; i < (int) ctx.params().size(); ++i) if (i != ctx.mix && std::find (ctx.levels.begin(), ctx.levels.end(), i) == ctx.levels.end()) (isDial (ctx.params()[(size_t) i]) ? dials_ : keys_).push_back (i);
        if (ctx.mix >= 0) dials_.push_back (ctx.mix);              // every delay and every reverb: the same dial, in the last place
        const bool dynamics = theme::familyOf (ctx.info().id) == "dynamics"; hears_ = dynamics && ctx.readout != nullptr; addChildComponent (bar_); if (ctx.info().instrument) { strip_ = makeKeys (*this); addAndMakeVisible (*strip_); } wide_.stiffness = 210.0f; wide_.damping = 26.0f; read(); sleeps_ = relevance::of (ctx.info().id, ctx.params(), values_.data()); lead_ = relevance::leading (ctx.info().id, ctx.params(), values_.data(), lead_); if (lead_ >= 0) scale_ = part (lead_);
        stage_ = Stage::make (*this); if (stage_ != nullptr) addAndMakeVisible (*stage_);
    }
    float aspect() const override { return 0.0f; }         // it fills what there is
    // The large scale and the picture say once more what some of the dials say. Where a small window has no room for all dials they give way, and only as far as it takes.
    void layout() override
    {
        int hidden = lay (0.0f); float at = 0.0f, last = 0.0f; if (hidden > 0 && ! listed) for (const float give : { 0.35f, 0.70f, 1.0f, 2.0f }) { last = give; if (give > 1.0f && (stage_ != nullptr || lead_ < 0)) { last = 1.0f; break; } if (const int n = lay (give); n < hidden) { hidden = n; at = give; } if (hidden == 0) break; }
        if (last != at) lay (at);
    }
    int lay (float give)       // how many dials have no room then
    {
        const auto a = margin.subtractedFrom (getLocalBounds()).toFloat(); const float w = a.getWidth(), h = a.getHeight(), y0 = a.getY(); const bool low = h < 330.0f;
        // Right: the scale. Its middle lies near the lower corner, so that it comes in from there.
        radius_ = lead_ < 0 || give > 1.0f ? 0.0f : jlimit (90.0f, 310.0f, jmin ((h - 26.0f) / 1.04f, w * 0.26f)); radius_ -= jmax (0.0f, radius_ - 90.0f) * jmin (1.0f, give); centre_ = { w - radius_ * 0.36f - 8.0f, y0 + h - radius_ * 0.04f - 6.0f }; const float free = stage_ != nullptr ? w * ((w < 820.0f ? 0.36f : 0.385f) + 0.14f * jmin (1.0f, give)) : radius_ < 1.0f ? w : centre_.x - radius_ - 44.0f, mid = listed ? jmax (w * 0.50f, w - 620.0f) : free; mid_ = mid;
        if (listed) radius_ = 0.0f; if (stage_ != nullptr) { radius_ = 0.0f; stage_->setVisible (! listed); stage_->setBounds (a.withTrimmedLeft (mid + jlimit (18.0f, 36.0f, w * 0.03f)).toNearestInt()); }
        auto r = a.withWidth (mid); float high = low ? 60.0f : jlimit (72.0f, 118.0f, h * 0.22f);
        // As high as its words need it, where there is room for that.
        if (! low || h > 280.0f) for (int i = 0; i < 3; ++i) { const float words = mid - high * portraitAspect (ctx.info()) - 72.0f - (press_.any() ? 114.0f : 0.0f); const int lines = jlimit (1, 4, theme::wrap (note.fromFirstOccurrenceOf ("\n", false, false).trim(), theme::caption(), jmax (120.0f, words)).size()); high = jlimit (high, low ? 82.0f : jmax (high, jmin (132.0f, h * 0.31f)), jlimit (20.0f, 34.0f, high * 0.32f) * 1.35f + 4.0f + kLine * (float) (lines + 1)); }
        // The dials are what one comes for. Where the height does not do for all of them the others give way, one after the other, before a
        // single dial does: the picture, the height of the keys, the second row of switches, the length of the description, the keys, the switches.
        // The description goes as a whole only for the first row of dials: what an effect sounds like is worth more than the last trimmer.
        // Whatever goes is under All settings, and the keys are in the dock. What belongs to another channel or another machine is there anyway.
        const auto& ps = ctx.params(); const auto here = [this] (std::vector<int> v) { std::erase_if (v, [this] (int p) { return asleep (p) == relevance::away; }); return v; }; auto keys = here (keys_); const auto dials = here (dials_); const int last = ctx.mix >= 0 ? 2 : 1, channel = relevance::channelOf (ctx.info().id, ps);
        // Each has the shortest name that says all of it here; two that would then be called the same have their full names.
        std::map<int, String> names; for (const auto* v : std::initializer_list<const std::vector<int>*> { &dials, &keys }) { std::map<String, int> met; for (const int p : *v) ++met[names[p] = shownName (ctx, p)]; const auto said = names; for (const int p : *v) if (const auto& n = said.at (p); met[n] > 1 || (text (ps[(size_t) p].name).retainCharacters ("0123456789") != n.retainCharacters ("0123456789") && std::any_of (v->begin(), v->end(), [&] (int k) { return k != p && said.at (k).startsWith (n + " ") && said.at (k).getTrailingIntValue() > 0; }))) names[p] = text (ps[(size_t) p].name); }      // nor may there be a Gain beside a Gain 2

        // The switches: the channel first, then what has several choices, then what is on or off, last what only matters to whoever goes into a real amp.
        // Each is as wide as its words need. Where there is not enough room for all of them, keys become lists before one of them goes.
        const auto rank = [&] (int p) { const auto& s = ps[(size_t) p]; return p == channel ? 0 : s.id == "powerAmp" || s.id == "load" ? 3 : isSwitch (s) ? 2 : 1; }; std::stable_sort (keys.begin(), keys.end(), [&] (int a, int b) { return rank (a) < rank (b); }); const bool own = ! low && ! keys.empty() && keys.front() == channel;
        for (const int p : keys_) { auto& k = selector (p); k.onDark = true; if (const auto n = names.find (p); n != names.end()) k.shown = n->second; k.lead = p == channel; k.beside = p == channel && own; } if (own) keys.erase (keys.begin());
        struct Row { std::vector<std::pair<int, float>> all; float used = 0.0f, high = kSwitch; }; const auto arrange = [&] (int most)
        {
            std::vector<Row> rows; if (most <= 0) return rows; std::vector<int> lists; const auto wide = [&] (int p) { return jmin (mid, selector (p).wants (std::find (lists.begin(), lists.end(), p) == lists.end())); };
            const auto put = [&] (std::vector<Row>& to, int p) { const float w = wide (p); for (auto& r : to) if (r.used + w <= mid) { r.all.push_back ({ p, w }); r.used += w + kApart; return true; } if ((int) to.size() >= most) return false; to.push_back ({}); to.back().all.push_back ({ p, w }); to.back().used = w + kApart; return true; };
            std::vector<int> first, late; for (const int p : keys) (rank (p) == 3 ? late : first).push_back (p);
            for (;;) { rows.clear(); bool all = true; for (const int p : first) all = put (rows, p) && all; if (all) break; int next = -1; float gain = 8.0f; for (const int p : first) if (p != channel && ! isSwitch (ps[(size_t) p])) if (const float g = wide (p) - selector (p).wants (false); g > gain) { gain = g; next = p; } if (next < 0) break; lists.push_back (next); }
            for (const int p : late) put (rows, p); for (auto& r : rows) for (const auto& [p, w] : r.all) if (! isSwitch (ps[(size_t) p])) r.high = kChoice; return rows;
        };
        const float startLine = h > 226.0f && ! starts.empty() ? (low ? 34.0f : 40.0f) : 0.0f, below = low ? 8.0f : 16.0f, above = own ? 34.0f + 12.0f : 0.0f; std::array<std::vector<Row>, 3> set; for (int i = 1; i < 3; ++i) set[(size_t) i] = arrange (i); int most = low ? 1 : 2;
        const auto tall = [&] (const std::vector<Row>& rows) { float s = 0.0f; for (const auto& r : rows) s += r.high + 8.0f; return rows.empty() ? 0.0f : s + (low ? 6.0f : 14.0f); }; bool strip = strip_ != nullptr; const auto left = [&] (float held) { return h - high - below - startLine - above - tall (set[(size_t) most]) - held; };

        // So many dials in so much height: how many side by side, how large their rings get, and which rows need a second line for a name.
        struct Field { int cols = 1; float ring = -1.0e6f; std::vector<int> lines; }; const auto rests = [&] (int p) { return p != lead_ && p != ctx.mix && ! ps[(size_t) p].tempoSync && asleep (p) == relevance::quiet; }; const auto chosen = [&] (int n)
        {
            // What rests just now goes first, for example the bands of an equaliser that is off. Then the last ones; the Mix is behind them and never goes.
            auto d = dials; while ((int) d.size() > n) { const auto r = std::find_if (d.rbegin(), d.rend(), rests); d.erase (r != d.rend() ? std::next (r).base() : d.end() - last); } if (lead_ >= 0 && std::find (d.begin(), d.end(), lead_) == d.end() && (int) d.size() >= last) *(d.end() - last) = lead_; return d;
        };
        std::map<int, float> widths, words2; for (const int p : dials) { widths[p] = Knob::width (names[p], 1, true); words2[p] = Knob::width (names[p], 2, true); } const auto fit = [&] (int n, float height)
        {
            Field best; const auto d = chosen (n); for (int c = 1; c <= n && (c == 1 || mid / (float) c >= kCell); ++c) { const int q = (n + c - 1) / c; std::vector<int> lines ((size_t) q, 1); for (int i = 0; i < n; ++i) if (widths[d[(size_t) i]] > mid / (float) c - 6.0f) lines[(size_t) (i / c)] = 2; if (c > 1 && std::any_of (d.begin(), d.end(), [&] (int p) { return words2[p] > mid / (float) c - 6.0f; })) break;      /* a word that is wider than the room beside the next dial */ float words = 0.0f; for (const int l : lines) words += Knob::under (l) + 6.0f; const float ring = jmin (mid / (float) c - 6.0f, (height - words) / (float) q, strip_ != nullptr ? 84.0f : 126.0f); if (ring > best.ring + 0.5f) best = { c, ring, lines }; } return best;
        };
        // One dial goes only where the others get larger by it: in a low card fewer would not be.
        const auto many = [&] (float height) { int n = (int) dials.size(); while (n > 2 && fit (n, height).ring < jmin (kRing, fit (2, height).ring - 1.0f)) --n; return n; }; const auto ring = [&] (float held) { return dials.empty() ? 1000.0f : fit (many (left (held)), left (held)).ring; };
        float keep = strip ? (low ? 70.0f : 112.0f) : left (0.0f) > 190.0f && ! curveIsLarge() ? 74.0f : 0.0f; const auto cramped = [&] { return ring (keep) < kEasy; }; const auto tiny = [&] { return ring (keep) < kRing; };
        // What a compressor takes away is seen before its dials are large, as long as all of them can still be read.
        if (presses_ && ! curveIsLarge() && left (0.0f) > 130.0f) { const float usual = keep; keep = press_.parts() > 1 ? 92.0f : jlimit (74.0f, 110.0f, left (0.0f) * 0.42f); if (ring (keep) < 60.0f) { keep = 64.0f; if (tiny()) keep = usual; } }
        if (cramped() || many (left (keep)) < many (left (0.0f))) keep = strip ? 56.0f : 0.0f;
        // As few steps as show the most dials, and without the keys there may be room again for what went before them.
        const float full = high; const int both = most, line = jmin ((int) dials.size(), jmax (1, (int) (mid / kCell))); const auto yield = [&]
        {
            int best = -1; std::pair<int, float> take { both, full }; for (const auto& step : { take, std::pair (1, full), std::pair (1, jmin (full, 82.0f)), std::pair (1, 44.0f) }) { most = step.first; high = step.second; if (high < 60.0f && best >= line) break; if (const int n = cramped() ? 0 : many (left (keep)); n > best) { best = n; take = step; } } most = take.first; high = take.second; if (best == 0) { most = 1; high = 44.0f; }
        };
        yield(); if (tiny() && strip) { strip = false; keep = 0.0f; yield(); } if (tiny()) most = 0;
        head_ = r.removeFromTop (high); r.removeFromTop (below); spot = Rectangle<float> (42.0f, 24.0f).withPosition (mid - 42.0f, head_.getY() + (high < 60.0f ? 1.0f : 6.0f)).toNearestInt();

        bar_.dock = ! strip && strip_ != nullptr && ctx.dock != nullptr; bar_.setVisible (startLine > 0.0f); if (bar_.isVisible()) { bar_.setBounds (r.removeFromTop (28.0f).toNearestInt()); bar_.resized(); r.removeFromTop (startLine - 28.0f); }

        // Left, from below: the switches, the dials, the channel, and the picture in what is left.
        const auto& rows = set[(size_t) most]; auto foot = r.removeFromBottom (jmin (r.getHeight(), tall (rows))); std::set<int> placed; if (own) placed.insert (channel); for (const auto& row : rows) for (const auto& [p, w] : row.all) placed.insert (p); for (const int p : keys_) { auto& k = selector (p); k.setVisible (placed.count (p) != 0); k.setAlpha (asleep (p) == relevance::quiet ? 0.42f : 1.0f); }
        foot.removeFromTop (low ? 6.0f : 14.0f); for (const auto& row : rows) { auto line = foot.removeFromTop (row.high); foot.removeFromTop (8.0f); for (const auto& [p, w] : row.all) { auto& k = selector (p); k.setBounds (line.removeFromLeft (w).withHeight (isSwitch (ps[(size_t) p]) ? kSwitch : row.high).toNearestInt()); line.removeFromLeft (kApart); } }
        // What has no room among the dials stays in All settings.
        figure_ = {}; const float room = r.getHeight() - keep - above; const int n = dials.empty() ? 0 : many (room); const auto shown = chosen (n); for (const int p : dials_) if (auto* k = dial (p)) k->setVisible (std::find (shown.begin(), shown.end(), p) != shown.end());
        if (n > 0)
        {
            const auto grid = fit (n, room); const float size = jmax (8.0f, grid.ring), cell = mid / (float) grid.cols; float words = 0.0f, needs = 0.0f; for (const int l : grid.lines) words += Knob::under (l) + 6.0f; for (int i = 0; i < n; ++i) needs = jmax (needs, Knob::width (names[shown[(size_t) i]], grid.lines[(size_t) (i / grid.cols)]) + 8.0f);
            // As wide as its name needs. All of them are alike, and the first one stands flush with what is above and below.
            const float wide = jlimit (jmin (jmax (60.0f, size), cell - 6.0f), cell - 6.0f, needs), step = jmin (cell, jmax (size * 1.55f, wide + 6.0f)); auto field = r.removeFromBottom (jmin (r.getHeight(), size * (float) grid.lines.size() + words)); float y = field.getY();
            for (int q = 0, i = 0; q < (int) grid.lines.size(); ++q) { const int lines = grid.lines[(size_t) q]; const float high_ = size + Knob::under (lines); for (int c = 0; c < grid.cols && i < n; ++c, ++i) { auto& k = knob (shown[(size_t) i]); k.real = false; k.shown = names[shown[(size_t) i]]; k.lines = lines; k.setTooltip (k.shown == k.getTitle() ? String() : k.getTitle()); k.setAlpha (asleep (shown[(size_t) i]) == relevance::quiet ? 0.42f : 1.0f); k.setBounds (Rectangle<float> (field.getX() + step * (float) c, y, wide, high_).toNearestInt()); } y += high_ + 6.0f; }
        }
        if (own) { r.removeFromBottom (12.0f); auto& k = selector (channel); k.setBounds (r.removeFromBottom (34.0f).withWidth (jmin (mid, k.wants (true))).toNearestInt()); }
        if (strip_ != nullptr) { strip_->setVisible (strip && r.getHeight() > 40.0f); strip_->setBounds (r.withHeight (jmin (120.0f, r.getHeight() - (low ? 6.0f : 8.0f))).toNearestInt()); }
        else if (r.getHeight() > 46.0f && ! curveIsLarge()) figure_ = r.withTrimmedBottom (low ? 8.0f : 18.0f).withHeight (jmin (150.0f, r.getHeight() - (low ? 8.0f : 18.0f))); mark(); return (int) dials.size() - n;
    }
    void paintBody (Graphics& g) override
    {
        // Who it is.
        auto a = head_; const auto pic = a.removeFromLeft (portraitWidth()); a.removeFromLeft (16.0f); const bool beside = press_.any() && ! (presses_ && ! figure_.isEmpty()), flat = head_.getHeight() < 60.0f; a.removeFromRight (flat && beside ? 56.0f + 162.0f : 56.0f); portrait_ = pic; const float size = jlimit (20.0f, 34.0f, head_.getHeight() * 0.32f); const bool two = GlyphArrangement::getStringWidth (theme::strong (size), title) * 0.80f > a.getWidth() - kArrows && head_.getHeight() > 90.0f; auto line = a.removeFromTop (size * (two ? 1.95f : 1.35f)).withTrimmedRight (kArrows);      /* the two arrows stand beside the name only */ g.setColour (Colours::white); g.setFont (theme::strong (two ? size * 0.80f : size)); g.drawFittedText (title, line.toNearestInt(), Justification::centredLeft, two ? 2 : 1, 0.66f); a.removeFromTop (2.0f); if (beside && ! flat) a.removeFromRight (jmax (0.0f, 170.0f - 56.0f));
        const auto first = note.upToFirstOccurrenceOf ("\n", false, false), rest = note.fromFirstOccurrenceOf ("\n", false, false).trim(); g.setColour (theme::faint); g.setFont (theme::caption()); g.drawText (first, a.removeFromTop (kLine), Justification::centredLeft, true);
        if (a.getHeight() > 10.0f && rest.isNotEmpty()) theme::paragraph (g, rest, a, theme::caption(), theme::dim, kLine);
    }
    void paintLive (Graphics& g) override
    {
        const float lit = theme::asleep() + (1.0f - theme::asleep()) * glow(); const auto near = [&g] (Rectangle<float> r) { return g.clipRegionIntersects (r.getSmallestIntegerContainer()); };
        if (stage_ != nullptr) { const auto l = stage_->glow(); auto quiet = reaction_; quiet.lamps[0].x = 0.0f; shine (g, l.at + stage_->getPosition().toFloat(), l.radius, reads_.hue, quiet, l.rest, 0.25f + 0.75f * glow()); }
        else if (lead_ >= 0 && radius_ <= 1.0f) { const auto c = corner(); if (near (c)) shine (g, c.getCentre(), c.getWidth() / 2.4f, reads_.hue, reaction_, 0.30f, 0.15f + 0.45f * glow()); }      // the scale has made room, its light stays
        else if (lead_ >= 0 && radius_ > 1.0f && near (bright())) { shine (g, heart(), radius_ * 1.16f, reads_.hue, reaction_, 0.40f + 0.12f * wide_.value, (0.25f + 0.75f * glow())); paintScale (g, lit); }
        if (near (portrait_)) portrait (g, portrait_, ctx, lit);
        const bool shown = pictured(); if (press_.any() && press_.moved() && ! shown && near (pressLine())) press_.paintLine (g, pressLine(), light::colour (reads_.hue, 0.86f), lit);
        if (figure_.isEmpty() || ! near (figure_.expanded (2.0f))) return; if (! shown) { paintFigure (g, lit); return; }
        auto a = figure_; const bool spoken = a.getHeight() > 72.0f; const auto words = spoken ? a.removeFromBottom (18.0f) : Rectangle<float>(); if (spoken) a.removeFromBottom (4.0f); press_.paint (g, a, light::colour (reads_.hue, 0.86f), lit); if (spoken) paintWords (g, words, overFigure_ || drag_ == Drag::figure ? String() : press_.words(), lit);
    }
    bool typeNumber (int p) override
    {
        if (auto* k = dial (p); k != nullptr && k->isVisible() && k->getWidth() >= 56) { k->type(); return true; }
        if (stage_ != nullptr) return false;      // its picture stands where the large number is
        if (p != lead_ && p >= 0 && isDial (ctx.params()[(size_t) p])) { lead_ = p; scale_ = part (p); mark(); repaint(); } if (p < 0 || p != lead_) return false;
        const auto& s = ctx.params()[(size_t) p]; field_.open (*this, digits().toNearestInt().reduced (0, 4), format (s, ctx.get (p)), format (s, s.min) + " to " + format (s, s.max), [this, p] (const String& t) { if (const auto v = parse (ctx.params()[(size_t) p], t)) { ctx.set (p, (float) *v); refresh(); } }, dial (p) != nullptr && dial (p)->isVisible() ? (Component*) dial (p) : getParentComponent()); return true;
    }
    void startsChanged() override { resized(); bar_.resized(); }
    bool animate (float dt) override
    {
        if (strip_ != nullptr) strip_->tick();
        read(); follow(); const float comes = on() && ctx.levelIn ? ctx.levelIn() : 0.0f, goes = on() && ctx.levelOut ? ctx.levelOut() : 0.0f, extra = hears_ && comes + goes > 0.0f ? gain() : std::numeric_limits<float>::quiet_NaN(); const bool plays = reaction_.step (dt, ctx.info(), values_.data(), comes, goes, extra);
        // A turn of the wheel in the picture is over before the next moment: its dial is marked all the same.
        if (const int last = std::exchange (picked, -1), hand = touched >= 0 ? touched : last; hand >= 0 && hand != lead_) { lead_ = hand; scale_ = part (lead_); mark(); }
        const float goal = lead_ >= 0 ? part (lead_) : 0.0f; const bool turns = std::abs (goal - scale_) > 0.0005f; scale_ = held_ ? goal : scale_ + (goal - scale_) * (1.0f - std::exp (-dt * 22.0f)); wide_.target = held_ || touched >= 0 ? 1.0f : 0.0f; const bool opens = wide_.moving(); wide_.step (dt);
        // A picture that fills the surface, a row of faders or a microphone, is drawn as a whole while something moves.
        if (stage_ != nullptr) { const bool pressed = press_.any() && press_.step (dt, ctx, on()); return stage_->advance (dt, reaction_) || plays || turns || opens || pressed; }
        // Only what can be seen to move is drawn again: the light with its scale, and the picture of the sound.
        if (const auto now = seen(); lead_ >= 0 && (turns || opens || now != shown_)) { const auto lit = bright(); shown_ = now; repaint (lit.getUnion (was_).getSmallestIntegerContainer()); was_ = lit; }
        // The needle alone is a small thing: where it was and where it is.
        if (const std::array<int, 2> now { roundToInt (reaction_.needle * (coarse ? 60.0f : 160.0f)), roundToInt (reaction_.active * (coarse ? 6.0f : 12.0f)) }; lead_ >= 0 && now != pointed_) { pointed_ = now; const auto n = needleArea(); repaint (n.getUnion (needleWas_).getSmallestIntegerContainer()); needleWas_ = n; }
        if (const int now = roundToInt (jlimit (0.0f, 1.0f, reaction_.level) * 24.0f) + (reaction_.age < 2.4f && ringing() ? 100 + (int) (reaction_.age * 30.0f) : 0); ! figure_.isEmpty() && ! pictured() && now != pictured_) { pictured_ = now; repaint (figure_.expanded (2.0f).getSmallestIntegerContainer()); }
        // The picture of the last seconds goes on by itself: every other time when the sound needs the time.
        if (press_.any() && press_.step (dt, ctx, on()) && (! coarse || ++pressFrames_ % 2 == 0)) repaint ((pictured() ? figure_.expanded (2.0f) : pressLine().expanded (2.0f)).getSmallestIntegerContainer());
        return false;
    }

    // The scale and the picture are pulled like a dial: 200 px are the whole way.
    void mouseDown (const MouseEvent& e) override
    {
        drag_ = Drag::none; if (inScale (e.position)) drag_ = Drag::scale; else if (figure_.expanded (0, 6).contains (e.position) && (reads_.across >= 0 || reads_.up >= 0)) drag_ = Drag::figure; if (drag_ == Drag::none) return;
        if (e.mods.isPopupMenu()) { if (const int p = drag_ == Drag::scale ? lead_ : reads_.across >= 0 ? reads_.across : reads_.up; p >= 0 && ctx.menu) ctx.menu (p); drag_ = Drag::none; return; } last_ = e.position; held_ = true; moved_ = false;
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (drag_ == Drag::none) return; if (! moved_) { if ((float) e.getDistanceFromDragStart() < Turn::kDead) return; moved_ = true; last_ = e.position; return; }
        const auto d = (e.position - last_) / (e.mods.isShiftDown() ? 10.0f * Turn::kWay : Turn::kWay); last_ = e.position; if (drag_ == Drag::scale) turn (lead_, d.x - d.y); else { turn (reads_.across, d.x); turn (reads_.up, -d.y); }
    }
    void mouseUp (const MouseEvent& e) override { const bool number = drag_ == Drag::scale && ! moved_ && e.getNumberOfClicks() < 2 && digits().contains (e.position); drag_ = Drag::none; held_ = false; if (number) { const int p = lead_; if (auto* k = dial (p); k != nullptr && k->isVisible()) k->type (this, digits().toNearestInt().reduced (0, 4)); else typeNumber (p); } }      // a click on the number types it
    void mouseDoubleClick (const MouseEvent& e) override { const auto home = [this] (int p) { if (p >= 0) { ctx.set (p, ctx.params()[(size_t) p].def); refresh(); } }; if (inScale (e.position)) home (lead_); else if (figure_.contains (e.position)) { home (reads_.across); home (reads_.up); } }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { if (inScale (e.position) && std::abs (w.deltaY) > 0.0f) turn (lead_, (w.deltaY > 0.0f ? 0.02f : -0.02f) * (e.mods.isShiftDown() ? 0.1f : 1.0f)); }
    void mouseMove (const MouseEvent& e) override { setMouseCursor (inScale (e.position) && digits().contains (e.position) ? MouseCursor::IBeamCursor : inScale (e.position) ? MouseCursor::UpDownLeftRightResizeCursor : figure_.contains (e.position) && (reads_.across >= 0 || reads_.up >= 0) ? MouseCursor::UpDownLeftRightResizeCursor : MouseCursor::NormalCursor); if (const bool o = figure_.contains (e.position); o != overFigure_) { overFigure_ = o; repaint(); } }
    void mouseExit (const MouseEvent&) override { if (overFigure_) { overFigure_ = false; repaint(); } }

private:
    enum class Drag { none, scale, figure };
    bool curveIsLarge() const { return stage_ != nullptr && stage_->showsCurve(); }
    bool pictured() const { return presses_ && ! figure_.isEmpty(); }          // the picture shows how hard it presses
    Point<float> heart() const { return centre_ + Point<float> (-radius_ * 0.18f, -radius_ * 0.40f); }
    // As far as the light and the marks reach just now.
    Rectangle<float> corner() const { const float far = jlimit (90.0f, 190.0f, (float) getHeight() * 0.46f); return Rectangle<float> (far * 2.4f, far * 2.4f).withCentre ({ (float) getWidth() - far * 0.30f, (float) getHeight() - far * 0.55f }); }
    Rectangle<float> bright() const { if (radius_ <= 1.0f) return corner(); const auto marks = Rectangle<float> (radius_ * 2.24f, radius_ * 2.24f).withCentre (centre_); if (theme::contrast) return marks; float w = 1.0f, h = 1.0f; for (const auto& l : reaction_.lamps) if (l.power > 0.004f || &l == &reaction_.lamps[0]) { w = jmax (w, std::abs (l.x) + l.sx); h = jmax (h, std::abs (l.y) + l.sy); } const float r = radius_ * 1.16f; return marks.getUnion (Rectangle<float> (2.0f * r * w, 2.0f * r * h).withCentre (heart())); }
    Rectangle<float> digits() const { return Rectangle<float> (radius_ * 0.86f, jmax (26.0f, radius_ * 0.20f)).withCentre (centre_ + Point<float> (-radius_ * 0.12f, -radius_ * 0.27f)); }
    bool ringing() const { const auto w = reads_.way; return w == Reaction::Way::repeat || w == Reaction::Way::spread || w == Reaction::Way::reverse; }
    Rectangle<float> needleArea() const { const float n = angle (reaction_.needle); return Rectangle<float> (centre_.getPointOnCircumference (radius_ * 0.77f, n), centre_.getPointOnCircumference (radius_ * 0.895f, n)).expanded (3.0f); }
    // What can be told apart on the screen: the brightness in 1/90, the place in half pixels. Short of time: in steps three times as large.
    std::array<int, 12> seen() const { std::array<int, 12> s {}; size_t n = 0; const float fine = coarse ? 0.33f : 1.0f; for (const auto& l : reaction_.lamps) { const bool on = l.power > 0.01f || n == 0; s[n++] = roundToInt (l.power * 90.0f * fine); s[n++] = on ? roundToInt (l.x * radius_ * 2.0f * fine) : 0; s[n++] = on ? roundToInt (l.y * radius_ * 2.0f * fine) : 0; s[n++] = on ? roundToInt (l.sx * radius_ * fine) : 0; } return s; }
    float part (int p) const { return partOf (ctx.params()[(size_t) p], values_[(size_t) p]); }
    void read() { for (size_t i = 0; i < values_.size(); ++i) values_[i] = ctx.get (int (i)); }
    int  asleep (int p) const { return isPositiveAndBelow (p, (int) sleeps_.size()) ? sleeps_[(size_t) p] : relevance::awake; }
    // A switch was thrown: the dials of the channel that plays now come, and the large one is one of them.
    void follow() { if (! gated_) return; auto now = relevance::of (ctx.info().id, ctx.params(), values_.data()); if (now == sleeps_) return; sleeps_ = std::move (now); if (const int l = relevance::leading (ctx.info().id, ctx.params(), values_.data(), asleep (lead_) == relevance::away ? reads_.main : lead_); l != lead_ && l >= 0) { lead_ = l; scale_ = part (l); } resized(); mark(); repaint(); }
    float gain() const { for (const auto* n : { "Gain reduction", "Gain" }) if (const float v = ctx.readout (n); ! std::isnan (v)) return v; return std::numeric_limits<float>::quiet_NaN(); }
    void turn (int p, float by) { if (p < 0 || by == 0.0f) return; read(); ctx.set (p, valueAt (ctx.params()[(size_t) p], jlimit (0.0f, 1.0f, part (p) + by))); if (p != lead_) { lead_ = p; mark(); } refresh(); }
    void mark() { for (const int p : dials_) if (p < (int) values_.size()) if (auto* k = dial (p)) if (k->chosen != (p == lead_)) { k->chosen = p == lead_; k->repaint(); } }
    int listFrom() const override { return roundToInt (mid_ + 28.0f); }
    bool inScale (Point<float> p) const { return lead_ >= 0 && radius_ > 1.0f && p.getDistanceFrom (centre_) < radius_ * 1.12f && p.x > mid_; }
    float angle (float t) const { return kLeft + jlimit (0.0f, 1.0f, t) * (kEnd - kLeft); }

    // ---- the scale
    void paintScale (Graphics& g, float lit)
    {
        if (radius_ < 1.0f) return; const auto& s = ctx.params()[(size_t) lead_]; const float zero = s.min < 0.0f && s.max > 0.0f ? partOf (s, 0.0f) : 0.0f, lo = jmin (zero, scale_), hi = jmax (zero, scale_); const int marks = radius_ > 240.0f ? 51 : 41; const auto pale = light::colour (reads_.hue, 0.86f);
        for (int i = 0; i < marks; ++i)
        {
            const float t = (float) i / (float) (marks - 1), at = angle (t); const bool in = t >= lo - 0.004f && t <= hi + 0.004f, long_ = i % 5 == 0; g.setColour ((in ? pale : Colours::white).withAlpha ((in ? 1.0f : 0.34f) * lit)); g.drawLine ({ centre_.getPointOnCircumference (radius_ * (long_ ? 0.925f : 0.95f), at), centre_.getPointOnCircumference (radius_, at) }, radius_ > 240.0f ? 3.0f : 2.2f);
        }
        // The edge of break-up: soft playing is clean here and hard playing is not.
        if (! std::isnan (s.edge)) { const float a = angle (partOf (s, s.edge)), d = jlimit (4.0f, 7.0f, radius_ * 0.018f); g.setColour (Colours::white.withAlpha (lit)); g.fillEllipse (Rectangle<float> (d * 2.0f, d * 2.0f).withCentre (centre_.getPointOnCircumference (radius_ * 0.885f, a))); const auto f = theme::strong (jlimit (11.0f, 15.0f, radius_ * 0.045f)); const String w ("breaks up"); const float tw = GlyphArrangement::getStringWidth (f, w) + 4.0f, side = std::sin (a); const auto at = centre_.getPointOnCircumference (radius_ * 0.84f, a); theme::write (g, w, Rectangle<float> (tw, 18.0f).withCentre ({ at.x - side * tw * 0.5f, at.y + 6.0f }), f, Colours::white.withAlpha (0.8f * lit), Justification::centred); }
        // Where it is set: the long white mark, and a sign outside it.
        const float at = angle (scale_), reach = 0.90f - 0.03f * wide_.value; g.setColour (Colours::white.withAlpha (lit)); g.drawLine ({ centre_.getPointOnCircumference (radius_ * reach, at), centre_.getPointOnCircumference (radius_ * 1.005f, at) }, radius_ > 240.0f ? 7.0f : 5.0f);
        { const float d = jlimit (9.0f, 16.0f, radius_ * 0.045f); Path p; p.addTriangle (-d * 0.62f, -d, d * 0.62f, -d, 0.0f, 0.0f); g.fillPath (p, AffineTransform::rotation (at).translated (centre_.getPointOnCircumference (radius_ * 1.03f, at))); }
        // What it does just now: the needle.
        needle_ = reaction_.needle; if (const float v = reaction_.active * glow(); v > 0.01f) { const float n = angle (reaction_.needle); g.setColour (Colours::white.withAlpha (0.6f * v)); g.drawLine ({ centre_.getPointOnCircumference (radius_ * 0.78f, n), centre_.getPointOnCircumference (radius_ * 0.885f, n) }, 2.0f); }
        if (const auto time = said (ctx, lead_); time.isNotEmpty()) theme::write (g, time, Rectangle<float> (radius_ * 0.86f, radius_ * 0.10f).withCentre (centre_ + Point<float> (-radius_ * 0.12f, -radius_ * 0.10f)), theme::strong (jlimit (13.0f, 24.0f, radius_ * 0.072f)), Colours::white.withAlpha (0.84f * lit), Justification::centred);
        const auto [number, unit] = valueParts (s, values_[(size_t) lead_]); const float tall = radius_ * 0.20f; auto box = Rectangle<float> (radius_ * 0.86f, tall).withCentre (centre_ + Point<float> (-radius_ * 0.12f, -radius_ * 0.27f)); g.setColour (Colours::white.withAlpha (lit));
        theme::write (g, text (s.name), box.translated (0.0f, -tall * 0.5f - jmax (13.0f, radius_ * 0.075f)).withSizeKeepingCentre (radius_, radius_ * 0.12f), theme::strong (jlimit (14.0f, 26.0f, radius_ * 0.075f)), Colours::white.withAlpha (lit), Justification::centred);
        if (! light::canDot (number)) { theme::write (g, number + unit, box, theme::strong (jlimit (16.0f, 40.0f, tall * 0.6f)), Colours::white.withAlpha (lit), Justification::centred); return; }
        const auto small = theme::strong (jlimit (13.0f, 24.0f, tall * 0.36f)); const float uw = unit.isEmpty() ? 0.0f : GlyphArrangement::getStringWidth (small, unit) + 8.0f, dw = jmin (box.getWidth() - uw, light::dotsWidth (number, tall)); auto row = box.withSizeKeepingCentre (dw + uw, tall); light::dots (g, number, row.removeFromLeft (dw), Colours::white.withAlpha (lit), Justification::centredLeft); if (uw > 0.0f) theme::write (g, unit, row.withTrimmedLeft (8.0f).withTop (row.getBottom() - small.getHeight() * 1.05f), small, Colours::white.withAlpha (0.84f * lit));
    }

    // ---- the picture of what it does: measured on a copy of the effect, drawn in single lines, lit by what is played
    void paintFigure (Graphics& g, float lit)
    {
        const auto kind = ctx.picture ? ctx.picture (wet_, dry_) : Context::Picture::none; auto a = figure_; const auto words = a.removeFromBottom (18.0f); a.removeFromBottom (4.0f); const float step = 8.0f; const int n = jmax (2, (int) (a.getWidth() / step)); const auto pale = light::colour (reads_.hue, 0.86f); const float loud = jlimit (0.0f, 1.0f, reaction_.level);
        const auto at = [this] (float t) { if (wet_.size() < 2) return 0.0f; const float x = jlimit (0.0f, 1.0f, t) * (float) (wet_.size() - 1); const size_t i = jmin (wet_.size() - 2, (size_t) x); return wet_[i] + (wet_[i + 1] - wet_[i]) * (x - (float) i); };
        const bool decay = kind == Context::Picture::decay, response = kind == Context::Picture::response; const float pin = reads_.place >= 0 && response ? part (reads_.place) : -1.0f;
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / (float) (n - 1), x = a.getX() + (float) i * step + 1.0f; float y0 = a.getBottom(), y1 = y0, bright = 0.42f + 0.34f * loud;
            if (kind == Context::Picture::none) { const float v = 0.30f + 0.35f * loud * std::abs (std::sin ((t * 5.0f + shift_ * 2.0f) * MathConstants<float>::pi)); y0 = a.getCentreY() - a.getHeight() * 0.48f * v; y1 = a.getCentreY() + a.getHeight() * 0.48f * v; }
            else if (decay)
            {
                // The sound runs through it: what it has just reached is white.
                const float v = jlimit (0.0f, 1.0f, at (t)); y0 = a.getBottom() - jmax (2.0f, a.getHeight() * std::sqrt (v)); const float since = reaction_.age - t * 2.0f; bright = 0.42f + 0.34f * (since >= 0.0f ? std::exp (-since * 3.0f) : 0.0f);
            }
            else if (response) { const float v = jlimit (-1.0f, 1.0f, at (t)), c = a.getCentreY(); y0 = c; y1 = c - v * a.getHeight() * 0.5f; if (std::abs (y1 - y0) < 2.0f) y1 = y0 - 2.0f; if (pin >= 0.0f) bright = jmax (bright, 1.0f - std::abs (t - pin) * 9.0f); }
            else { const float v = jlimit (-1.0f, 1.0f, at (std::fmod (t + shift_, 1.0f))), c = a.getCentreY(); y0 = c; y1 = c - v * a.getHeight() * 0.5f; if (std::abs (y1 - y0) < 2.0f) y1 = y0 - 2.0f; }
            g.setColour (pale.interpolatedWith (Colours::white, jmax (0.0f, bright - 0.42f)).withAlpha (bright * lit)); g.fillRoundedRectangle (x - 1.25f, jmin (y0, y1), 2.5f, std::abs (y1 - y0), 1.25f);
        }
        paintWords (g, words, kind == Context::Picture::wave ? "What it does to a wave" : response ? "What it does to low and high" : decay ? "Two seconds after a short note" : "", lit);
    }
    // What pulling it does, in words; quiet until the mouse is there.
    void paintWords (Graphics& g, Rectangle<float> words, const String& otherwise, float lit)
    {
        String s; const auto say = [&] (int p, const char* way) { if (p >= 0) s << (s.isEmpty() ? "" : "     ") << way << text (ctx.params()[(size_t) p].name) << " " << format (ctx.params()[(size_t) p], values_[(size_t) p]); }; if (overFigure_ || drag_ == Drag::figure) { say (reads_.across, "Sideways: "); say (reads_.up, "Up and down: "); }
        else s = otherwise; theme::write (g, s, words, theme::caption(), theme::faint.withMultipliedAlpha (lit));
    }

    // Where the line of an amp or a drive with a compressor inside stands: under its switch.
    Rectangle<float> pressLine() const { const float h = press_.parts() > 1 ? 11.0f * (float) press_.parts() : 28.0f; return { mid_ - (head_.getHeight() < 60.0f ? 208.0f + kArrows : 150.0f), head_.getBottom() - h, 150.0f, h }; }

    // ---- the device as it looks
    static constexpr float kEasy = 52.0f, kRing = 43.0f, kCell = 66.0f;      // a ring that is easy to hit, the smallest whose number can still be read, and the room its name needs beside the next one
    static constexpr float kSwitch = 30.0f, kChoice = 48.0f, kApart = 16.0f;      // a switch, keys with their name below, and what lies between two of them
    static constexpr float kLine = 15.0f;                   // from one line of the description to the next
    static constexpr float kArrows = 72.0f;      // the way to the next one of the same kind, left of the switch
    float portraitWidth() const { return head_.getHeight() * portraitAspect (ctx.info()); }

    std::unique_ptr<Stage> stage_;
    StartBar bar_ { *this }; std::unique_ptr<KeyStrip> strip_; const Reaction::Reads& reads_; Reaction reaction_; std::vector<float> values_, wet_, dry_; std::vector<int> dials_, keys_; std::vector<juce::uint8> sleeps_; const bool gated_ = relevance::knows (ctx.info().id); int lead_ = -1; float radius_ = 0, mid_ = 0, scale_ = 0, shift_ = 0, needle_ = 0; Point<float> centre_, last_; Rectangle<float> head_, figure_, portrait_, was_;
    material::Spring wide_; Drag drag_ = Drag::none; bool held_ = false, hears_ = false, overFigure_ = false, moved_ = false, presses_ = false; PressMeter press_; int pressFrames_ = 0; std::array<int, 12> shown_ {}; std::array<int, 2> pointed_ {}; Rectangle<float> needleWas_; int pictured_ = -1; NumberField field_;
};
} // namespace
std::unique_ptr<DeviceView> makeUnit (Context c) { return std::make_unique<UnitView> (std::move (c)); }
std::unique_ptr<KeyStrip> makeKeys (DeviceView& o) { return std::make_unique<KeyStrip> (KeyStrip::Host { o.ctx.desk, o.ctx.desk != nullptr ? nullptr : o.ctx.play, o.ctx.down, [&o] { return o.glow(); }, light::colour (Reaction::readsOf (o.ctx.info()).hue, 0.80f), o.ctx.struck }, false); }
} // namespace device
