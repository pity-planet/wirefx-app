#include "EqFaders.h"
#include "../Kinds.h"

#include <sstream>

using namespace juce;

namespace device
{
namespace
{
// One word per band: gain@frequency~width!on. The frequency is a parameter or a number of hertz: the corners and centres
// that the effect has built in (Source/dsp/effects/filter; PicturesTest measures that they are right).
// < cuts below its frequency, > above it, ^ is a place only.
struct Row { const char* id; float most, zero; const char* bands; };
constexpr Row kRows[] {
    { "filter.eq-graphic10",    20, 0, "b1@31.5 b2@63 b3@125 b4@250 b5@500 b6@1000 b7@2000 b8@4000 b9@8000 b10@16000" },
    { "filter.eq-gyrator10",    12, 0, "b1@31.2 b2@62.5 b3@125 b4@250 b5@500 b6@1000 b7@2000 b8@4000 b9@8000 b10@16000" },
    { "filter.eq-octave7",      20, 0, "b1@100 b2@200 b3@400 b4@800 b5@1600 b6@3200 b7@6400" },
    { "filter.eq-coil5",        15, 0, "b1@80 b2@240 b3@750 b4@2200 b5@6600" },
    { "filter.eq-compact7",     15, 0, "b1@100 b2@200 b3@400 b4@800 b5@1600 b6@3200 b7@6400" },
    { "filter.eq-small6",       18, 0, "b1@100 b2@200 b3@400 b4@800 b5@1600 b6@3200" },
    { "filter.eq-bass4",        12, 0, "low@100 lowMid@lowMidFreq highMid@highMidFreq high@5000" },
    { "filter.eq-bass6",        12, 0, "low@100 b1@250 b2@500 b3@1500 b4@3000 high@5000" },
    { "filter.eq-bass7",        20, 0, "b1@40 b2@100 b3@250 b4@500 b5@1000 b6@2500 b7@8000" },
    { "filter.eq-param2",       20, 0, "low@125 lowMid@lowMidFreq~lowMidQ highMid@highMidFreq~highMidQ high@4000 <lowCut >highCut" },
    { "filter.eq-param3",       15, 0, "lowGain@lowFreq~lowQ midGain@midFreq~midQ highGain@highFreq~highQ <lowCut >highCut" },
    { "filter.eq-param6",       18, 0, "lsGain@lsFreq~lsWidth!lsOn band1Gain@band1Freq~band1Width!band1On band2Gain@band2Freq~band2Width!band2On band3Gain@band3Freq~band3Width!band3On "
                                       "band4Gain@band4Freq~band4Width!band4On hsGain@hsFreq~hsWidth!hsOn <hpFreq~hpQ!hpOn >lpFreq~lpQ!lpOn" },
    { "filter.eq-tone3",        15, 50, "bass@100 middle@midFreq treble@3000" },
    { "filter.eq-quick3",       12, 0, "low@150 mid@midFreq high@2500" },
    { "filter.eq-twinshelf",    15, 0, "lowGain@lowFreq highGain@highFreq" },
    { "filter.eq-tilt",          6, 0, "^center tilt@8000" },
    { "filter.slope-cut",       12, 0, "<hpFreq~hpSlope >lpFreq~lpSlope" },
    { "utility.exit-eq",        20, 0, "low@125 mid@midFreq~midQ high@4000" },
    { "filter.tone-contour",    10, 0, "low@120 high@4000" },
    { "filter.attack-enhancer", 12, 0, "low@lowFreq high@highFreq" } };

float hertzIn (const String& s) { return s.getFloatValue() * (s.containsIgnoreCase ("k") ? 1000.0f : 1.0f); }

// How wide a bell is, in octaves; the reverse is found by trying.
float octaves (const mr::ParamSpec& s, float v)
{
    if (s.max > 1.5f) return 2.0f / std::log (2.0f) * std::asinh (1.0f / (2.0f * jmax (0.05f, v)));      // a Q
    return v < 0.5f ? 0.125f * std::pow (0.7f / 0.125f, 2.0f * v) : 0.7f * std::pow (4.0f / 0.7f, 2.0f * v - 1.0f);    // the scale of the six stages, see ParametricEqs.cpp
}
} // namespace

EqPlan EqPlan::of (const mr::EffectInfo& info)
{
    EqPlan plan; const auto find = [&] (const String& id) { for (size_t i = 0; i < info.params.size(); ++i) if (String (info.params[i].id) == id) return (int) i; return -1; };
    for (const auto& row : kRows) if (info.id == row.id)
    {
        plan.most = row.most; plan.zero = row.zero; std::istringstream words (row.bands); std::string w; plan.faders = pictureOf (info.id) == CardPicture::faders;
        while (words >> w)
        {
            String s (w); EqBand b; b.on = find (s.fromFirstOccurrenceOf ("!", false, false)); s = s.upToFirstOccurrenceOf ("!", false, false); b.width = find (s.fromFirstOccurrenceOf ("~", false, false)); s = s.upToFirstOccurrenceOf ("~", false, false);
            b.cutsLow = s.startsWithChar ('<'); b.cutsHigh = s.startsWithChar ('>'); const bool place = b.cutsLow || b.cutsHigh || s.startsWithChar ('^'); const auto at = place ? s.substring (1) : s.fromFirstOccurrenceOf ("@", false, false);
            b.gain = place ? -1 : find (s.upToFirstOccurrenceOf ("@", false, false)); b.freq = find (at); if (b.freq < 0) b.hz = hertzIn (at);
            b.way = place ? EqBand::Way::across : b.freq >= 0 && isDial (info.params[(size_t) b.freq]) ? EqBand::Way::both : EqBand::Way::level;
            const int named = b.gain >= 0 ? b.gain : b.freq; b.name = text (info.params[(size_t) named].name).replace (" Gain", "").replace (" Freq", ""); plan.bands.push_back (b);
        }
        if (const int all = find (info.id == "filter.eq-param6" ? "gain" : "level"); all >= 0) { EqBand b; b.way = EqBand::Way::whole; b.gain = all; b.name = text (info.params[(size_t) all].name); plan.bands.push_back (b); }
    }
    return plan;
}
float hertzOf (const Context& c, const EqBand& b)
{
    if (b.freq < 0) return b.hz; const auto& s = c.params()[(size_t) b.freq]; const float v = c.get (b.freq); if (isDial (s)) return v;
    return hertzIn (text (s.choices[(size_t) jlimit (0, (int) s.choices.size() - 1, roundToInt (v))]));
}
float decibelsOf (const EqPlan& plan, const mr::ParamSpec& s, float v)
{
    if (s.unit == mr::Unit::decibel) return v; const float zero = s.min < 0.0f ? 0.0f : plan.zero;
    return v >= zero ? plan.most * (v - zero) / jmax (1.0e-3f, s.max - zero) : -plan.most * (zero - v) / jmax (1.0e-3f, zero - s.min);
}

namespace
{
class EqFaders : public Stage
{
public:
    EqFaders (DeviceView& o, EqPlan p) : Stage (o), plan_ (std::move (p)), hue_ (Reaction::readsOf (o.ctx.info()).hue)
    {
        setTitle (plan_.faders ? "Faders" : "Points on the curve"); tip_ = plan_.faders ? "Pull a fader, or draw across them in one stroke. Double-click: back to 0. Shift: fine" : "Pull a point: sideways its frequency, up and down its level. Wheel: width. Double-click: back. Shift: fine"; float top = 0.0f;
        for (size_t i = 0; i < plan_.bands.size(); ++i)
        {
            const auto& b = plan_.bands[i]; auto h = std::make_unique<Hold>(); h->owner = &o_; h->setTitle (b.name); h->setHelpText (help (b)); h->leads = [this, i] { const auto& x = plan_.bands[i]; return x.gain >= 0 ? x.gain : x.freq; };
            h->says = [this, i] { return words (plan_.bands[i]); }; h->onKey = [this, i] (const KeyPress& k) { return key ((int) i, k); }; h->onFocus = [this, i] { chosen_ = (int) i; };
            h->setExplicitFocusOrder ((int) i + 1); addAndMakeVisible (*h); holds_.push_back (std::move (h)); if (b.gain >= 0 && b.way != EqBand::Way::whole) top = jmax (top, reach (b.gain));
        }
        axis_ = jmin (24.0f, jmax (top, plan_.most) * 1.2f); if (axis_ < 8.0f) axis_ = 8.0f; choose(); if (const auto& b = plan_.bands[(size_t) chosen_]; b.gain >= 0 || b.freq >= 0) o_.picked = b.gain >= 0 ? b.gain : b.freq;      // the dials begin with the same band
        // What can be seen: every band with a little air beside it, or all that is measured. A point may be pulled on beyond the edge.
        lo_ = 30.0f; hi_ = 16000.0f; if (plan_.faders) { lo_ = 1.0e6f; hi_ = 1.0f; for (const auto& b : plan_.bands) if (b.way != EqBand::Way::whole) for (const float f : reaches (b)) { lo_ = jmin (lo_, f); hi_ = jmax (hi_, f); } const float air = std::pow (hi_ / lo_, 0.055f); lo_ /= air; hi_ *= air; }
        for (size_t i = 0; i < holds_.size(); ++i) { holds_[i]->x = across (plan_.bands[i]); holds_[i]->y = height (plan_.bands[i]); }
    }

    bool showsCurve() const override { return true; }
    bool shortNames() const override { return plan_.faders; }
    Glow glow() const override { return { { lightX_, lightY_ }, jmax (120.0f, plot_.getWidth() * 0.62f), 0.30f }; }

    void resized() override
    {
        auto a = getLocalBounds().toFloat(); const float h = a.getHeight(); head_ = a.removeFromTop (jlimit (34.0f, 56.0f, h * 0.125f)); a.removeFromTop (jlimit (6.0f, 18.0f, h * 0.03f)); foot_ = a.removeFromBottom (22.0f); a.removeFromBottom (jlimit (4.0f, 10.0f, h * 0.02f));
        scale_ = a.getWidth() > 330.0f ? a.removeFromLeft (30.0f) : a.withWidth (0.0f); if (plan_.bands.back().way == EqBand::Way::whole) { whole_ = a.removeFromRight (jlimit (40.0f, 72.0f, a.getWidth() * 0.11f)); a.removeFromRight (jlimit (12.0f, 30.0f, a.getWidth() * 0.04f)); whole_ = whole_.reduced (0.0f, a.getHeight() * (1.0f - 1.0f / 1.2f) * 0.5f); } else a.removeFromRight (18.0f); plot_ = a;
        float least = plot_.getWidth(); for (size_t i = 0; i < holds_.size(); ++i) for (size_t k = 0; k < i; ++k) if (plan_.bands[i].way != EqBand::Way::whole && plan_.bands[k].way != EqBand::Way::whole) least = jmin (least, jmax (18.0f, std::abs (xOf (plan_.bands[i]) - xOf (plan_.bands[k])))); lane_ = least; brief_ = false; for (const auto& b : plan_.bands) brief_ = brief_ || (b.way != EqBand::Way::whole && GlyphArrangement::getStringWidth (theme::strong (12.5f), nameOf (b)) > lane_ - 9.0f); place(); lightX_ = at (chosen_).x; lightY_ = at (chosen_).y;
    }

    bool advance (float dt, const Reaction& r) override
    {
        const auto near = [dt] (float& v, float to, float speed) { if (std::abs (to - v) < 0.0004f) { const bool was = v != to; v = to; return was; } v += (to - v) * (1.0f - std::exp (-dt * speed)); return true; };
        // A dial that is turned at the left lights its band here.
        if (! held_ && o_.touched >= 0) for (size_t i = 0; i < plan_.bands.size(); ++i) { const auto& b = plan_.bands[i]; for (const int p : { b.gain, b.freq, b.width, b.on }) if (p == o_.touched) chosen_ = (int) i; }
        bool moves = false; const int hot = held_ ? chosen_ : over_;
        for (size_t i = 0; i < holds_.size(); ++i)
        {
            auto& h = *holds_[i]; const auto& b = plan_.bands[i]; const float x = across (b), y = height (b); if (held_ && (int) i != -1) { moves = moves || h.x != x || h.y != y; h.x = x; h.y = y; } else { moves = near (h.x, x, 18.0f) || moves; moves = near (h.y, y, 18.0f) || moves; }
            moves = near (h.lift, (int) i == hot ? 1.0f : 0.0f, 20.0f) || moves; moves = near (h.lit, b.on < 0 || now (b.on) > 0.5f ? 1.0f : 0.0f, 16.0f) || moves;
        }
        std::vector<float> dry; if (o_.ctx.picture && o_.ctx.picture (wet_, dry) == Context::Picture::response && wet_.size() > 8)
        {
            if (seen_.size() != wet_.size()) { seen_.assign (wet_.size(), 0.0f); } for (size_t i = 0; i < seen_.size(); ++i) moves = near (seen_[i], wet_[i], 26.0f) || moves; moves = near (curve_, 1.0f, 8.0f) || moves;
        }
        const auto p = at (lead()); moves = near (lightX_, p.x, 12.0f) || moves; moves = near (lightY_, p.y + (plot_.getCentreY() - p.y) * 0.35f, 12.0f) || moves; moves = near (loud_, jlimit (0.0f, 1.0f, r.level), 14.0f) || moves; if (moves) place(); return moves;
    }

    void paint (Graphics& g) override
    {
        const float lit = 0.45f + 0.55f * o_.glow(); const auto pale = light::colour (hue_, 0.86f);
        paintAxes (g, lit); if (plan_.faders) paintLanes (g, lit, pale); else if (const auto& b = plan_.bands[(size_t) lead()]; b.way != EqBand::Way::whole) { const auto p = at (lead()); g.setColour (Colours::white.withAlpha (0.30f * lit)); g.fillRect (p.x - 0.5f, p.y, 1.0f, plot_.getBottom() - p.y); }
        if (plan_.bands.back().way == EqBand::Way::whole) paintWhole (g, lit, pale);
        paintCurve (g, lit, pale); for (size_t i = 0; i < holds_.size(); ++i) if ((int) i != lead()) paintHold (g, (int) i, lit, pale); paintHold (g, lead(), lit, pale); paintHead (g, lit);
    }

    // ---- the hand
    void mouseMove (const MouseEvent& e) override { const int i = find (e.position); if (i != over_) { over_ = i; repaint(); } arm_ = i >= 0 && i == chosen_ ? armAt (e.position) : 0; const auto way = i < 0 ? EqBand::Way::whole : plan_.bands[(size_t) i].way; setMouseCursor (arm_ != 0 ? MouseCursor::LeftRightResizeCursor : i < 0 ? (plan_.faders && plot_.contains (e.position) ? MouseCursor::CrosshairCursor : MouseCursor::NormalCursor) : way == EqBand::Way::both ? MouseCursor::UpDownLeftRightResizeCursor : way == EqBand::Way::across ? MouseCursor::LeftRightResizeCursor : MouseCursor::UpDownResizeCursor); }
    void mouseExit (const MouseEvent&) override { over_ = -1; repaint(); }
    void mouseDown (const MouseEvent& e) override
    {
        arm_ = 0; int i = find (e.position); if (i < 0 && plan_.faders && plot_.expanded (10.0f).contains (e.position)) i = nearest (e.position.x); if (i < 0) { taken_ = -1; return; }
        if (e.mods.isPopupMenu()) { const auto& b = plan_.bands[(size_t) i]; if (o_.ctx.menu) o_.ctx.menu (b.gain >= 0 ? b.gain : b.freq); taken_ = -1; return; }
        if (i == chosen_) arm_ = armAt (e.position); chosen_ = taken_ = i; hand_ = last_ = e.position; moved_ = false; const auto p = at (i); offset_ = std::abs (e.position.y - p.y) < 14.0f || ! plan_.faders ? p - e.position : Point<float>(); if (arm_ != 0) { const auto& b = plan_.bands[(size_t) i]; reach_ = octaves (spec (b.width), now (b.width)) * 0.5f / std::log2 (hi_ / lo_) * plot_.getWidth() - std::abs (e.position.x - p.x); }
        o_.touched = plan_.bands[(size_t) i].gain >= 0 ? plan_.bands[(size_t) i].gain : plan_.bands[(size_t) i].freq; holds_[(size_t) i]->grabKeyboardFocus(); repaint();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (taken_ < 0) return; if (! moved_) { if (e.position.getDistanceFrom (last_) < 3.0f) return; moved_ = true; hold(); }
        const auto from = hand_; hand_ += (e.position - last_) * (e.mods.isShiftDown() ? 0.1f : 1.0f); last_ = e.position; const auto& b = plan_.bands[(size_t) taken_];
        if (arm_ != 0) { widen (b, jmax (1.0f, std::abs (hand_.x - at (taken_).x) + reach_)); return; }
        if (b.way == EqBand::Way::whole) { put (b.gain, valueAt (spec (b.gain), jlimit (0.0f, 1.0f, (whole_.getBottom() - hand_.y - offset_.y) / whole_.getHeight()))); return; }
        if (! plan_.faders) { move (b, hand_ + offset_); return; }
        // A stroke: every fader between the last place of the hand and this one is taken along. A neighbour is only
        // reached near its own line, so that a hand that is not quite steady stays on its fader.
        const int next = nearest (hand_.x); const float there = xOf (plan_.bands[(size_t) next]); if (next != taken_ && std::abs (hand_.x - there) < 0.36f * std::abs (there - xOf (b)) + 1.0f)
        {
            const float here = xOf (b), way = hand_.x - from.x; lift (b, from.y + offset_.y);
            for (const auto& n : plan_.bands) if (const float x = xOf (n); n.way != EqBand::Way::whole && x > jmin (here, there) + 0.5f && x < jmax (here, there) - 0.5f) lift (n, from.y + (hand_.y - from.y) * (std::abs (way) > 1.0f ? jlimit (0.0f, 1.0f, (x - from.x) / way) : 1.0f) + offset_.y);
            taken_ = chosen_ = next;
        }
        lift (plan_.bands[(size_t) taken_], hand_.y + offset_.y); repaint();
    }
    void mouseUp (const MouseEvent& e) override { taken_ = -1; letGo(); o_.touched = -1; mouseMove (e); }
    void mouseDoubleClick (const MouseEvent& e) override { int i = find (e.position); if (i < 0 && plan_.faders && plot_.contains (e.position)) i = nearest (e.position.x); if (i >= 0) back (i); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        int i = held_ ? chosen_ : find (e.position); if (i < 0 && plan_.faders && plot_.contains (e.position)) i = nearest (e.position.x); if (i < 0 || w.deltaY == 0.0f) return; chosen_ = i; const float by = (w.deltaY > 0.0f ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 0.2f : 1.0f); const auto& b = plan_.bands[(size_t) i];
        if (b.width >= 0) wider (b, by); else if (b.gain >= 0) put (b.gain, now (b.gain) + step (b.gain) * by); else nudge (b.freq, 0.02f * by); if (! held_) o_.touched = -1; repaint();
    }

private:
    struct Hold : Grip { float x = 0, y = 0, lift = 0, lit = 1; };    // where it is drawn: along the axis and from -1 to 1

    int lead() const { return held_ || over_ < 0 ? chosen_ : over_; }       // what is white: what the hand is on, or was last

    // ---- numbers
    float reach (int p) const { const auto& s = spec (p); return jmax (std::abs (decibelsOf (plan_, s, s.max)), std::abs (decibelsOf (plan_, s, s.min))); }
    std::vector<float> reaches (const EqBand& b) const { if (b.freq < 0) return { b.hz }; const auto& s = spec (b.freq); if (isDial (s)) return { s.min, s.max }; std::vector<float> r; for (const auto& c : s.choices) r.push_back (hertzIn (text (c))); return r; }
    float across (const EqBand& b) const { return std::log (jmax (1.0f, hertzOf (o_.ctx, b)) / lo_) / std::log (hi_ / lo_); }
    float overall() const { if (plan_.faders || plan_.bands.back().way != EqBand::Way::whole) return 0.0f; const int p = plan_.bands.back().gain; const auto& s = spec (p); return s.unit == mr::Unit::percent ? 40.0f * std::log10 (jmax (1.0f, now (p)) / 50.0f) : decibelsOf (plan_, s, now (p)); }
    float height (const EqBand& b) const { if (b.way == EqBand::Way::whole) return part (b.gain) * 2.0f - 1.0f; return ((b.gain >= 0 ? decibelsOf (plan_, spec (b.gain), now (b.gain)) : 0.0f) + overall()) / axis_; }
    float xOf (const EqBand& b) const { return b.way == EqBand::Way::whole ? whole_.getCentreX() : plot_.getX() + across (b) * plot_.getWidth(); }
    float yOf (float v) const { return plot_.getCentreY() - v * plot_.getHeight() * 0.5f; }
    Point<float> at (int i) const { const auto& h = *holds_[(size_t) i]; if (plan_.bands[(size_t) i].way == EqBand::Way::whole) return { whole_.getCentreX(), whole_.getCentreY() - h.y * whole_.getHeight() * 0.5f }; return { plot_.getX() + jlimit (0.0f, 1.0f, h.x) * plot_.getWidth(), jlimit (plot_.getY(), plot_.getBottom(), yOf (h.y)) }; }
    float step (int p) const { const auto& s = spec (p); return s.unit == mr::Unit::decibel ? 0.5f : (s.max - s.min) * 0.02f; }
    void choose() { float most = 0.05f; chosen_ = 0; for (size_t i = 0; i < plan_.bands.size(); ++i) { const auto& b = plan_.bands[i]; if (b.gain < 0 || b.way == EqBand::Way::whole) continue; if (const float d = std::abs (decibelsOf (plan_, spec (b.gain), now (b.gain))); d > most) { most = d; chosen_ = (int) i; } } }

    // ---- changing
    void lift (const EqBand& b, float y)
    {
        const auto& s = spec (b.gain); float db = (plot_.getCentreY() - y) / (plot_.getHeight() * 0.5f) * axis_ - overall(); if (std::abs (db) < axis_ * 0.018f) db = 0.0f;       // it rests at nothing
        if (s.unit == mr::Unit::decibel) { put (b.gain, db); return; } const float zero = s.min < 0.0f ? 0.0f : plan_.zero; put (b.gain, db >= 0.0f ? zero + db / plan_.most * (s.max - zero) : zero + db / plan_.most * (zero - s.min));
    }
    void move (const EqBand& b, Point<float> p) { wake (b); if (b.freq >= 0) put (b.freq, lo_ * std::pow (hi_ / lo_, (p.x - plot_.getX()) / plot_.getWidth())); if (b.gain >= 0) lift (b, p.y); }
    void wake (const EqBand& b) { if (b.on >= 0 && now (b.on) < 0.5f) put (b.on, 1.0f); }       // what is pulled is meant to be heard
    void nudge (int p, float by) { put (p, valueAt (spec (p), jlimit (0.0f, 1.0f, part (p) + by))); }
    void wider (const EqBand& b, float by) { const auto& s = spec (b.width); if (! isDial (s)) { put (b.width, now (b.width) + (by > 0.0f ? 1.0f : -1.0f)); return; } const bool q = s.max > 1.5f && b.gain >= 0; nudge (b.width, (q ? -0.03f : 0.03f) * by); }
    void widen (const EqBand& b, float pixels) { const float wanted = 2.0f * pixels / plot_.getWidth() * std::log2 (hi_ / lo_); const auto& s = spec (b.width); const bool falls = s.max > 1.5f; float a = 0.0f, z = 1.0f; for (int i = 0; i < 24; ++i) { const float m = (a + z) * 0.5f; if ((octaves (s, valueAt (s, m)) < wanted) != falls) a = m; else z = m; } put (b.width, valueAt (s, (a + z) * 0.5f)); }
    void back (int i) { const bool mine = ! held_; if (mine) hold(); const auto& b = plan_.bands[(size_t) i]; for (const int p : { b.gain, b.freq, b.width, b.on }) home (p); if (mine) letGo(); chosen_ = i; repaint(); }
    bool key (int i, const KeyPress& k)
    {
        const auto& b = plan_.bands[(size_t) i]; if (k.getModifiers().isAltDown() || k.getModifiers().isCommandDown()) return false; const float fine = k.getModifiers().isShiftDown() ? 0.2f : 1.0f; const auto is = [&] (int c) { return k.isKeyCode (c); }; const auto c = k.getTextCharacter(); chosen_ = i;
        const float up = is (KeyPress::upKey) ? 1.0f : is (KeyPress::downKey) ? -1.0f : is (KeyPress::pageUpKey) ? 6.0f : is (KeyPress::pageDownKey) ? -6.0f : 0.0f, side = is (KeyPress::rightKey) ? 1.0f : is (KeyPress::leftKey) ? -1.0f : 0.0f;
        if (up != 0.0f && b.gain >= 0) put (b.gain, now (b.gain) + step (b.gain) * up * fine); else if (up != 0.0f && b.width >= 0) wider (b, up); else if (side != 0.0f && b.freq >= 0 && isDial (spec (b.freq))) nudge (b.freq, 0.01f * side * fine);
        else if (side != 0.0f) { const int n = jlimit (0, (int) holds_.size() - 1, i + (side > 0.0f ? 1 : -1)); holds_[(size_t) n]->grabKeyboardFocus(); chosen_ = n; } else if ((c == '+' || c == '=') && b.width >= 0) wider (b, fine); else if (c == '-' && b.width >= 0) wider (b, -fine);
        else if (is (KeyPress::homeKey) || is (KeyPress::deleteKey) || is (KeyPress::backspaceKey)) back (i); else if (is (KeyPress::spaceKey) && b.on >= 0) put (b.on, 1.0f - now (b.on)); else return false;
        if (! held_) o_.touched = -1; repaint(); return true;
    }

    // ---- finding
    void place() { for (size_t i = 0; i < holds_.size(); ++i) holds_[i]->setBounds (Rectangle<float> (44.0f, 44.0f).withCentre (at ((int) i)).getSmallestIntegerContainer()); }
    int nearest (float x) const { int best = -1; float d = 1.0e6f; for (size_t i = 0; i < plan_.bands.size(); ++i) if (plan_.bands[i].way != EqBand::Way::whole) if (const float k = std::abs (xOf (plan_.bands[i]) - x); k < d) { d = k; best = (int) i; } return best; }
    int find (Point<float> p) const
    {
        if (chosen_ >= 0 && armAt (p) != 0) return chosen_; if (plan_.bands.back().way == EqBand::Way::whole && whole_.expanded (4.0f, 12.0f).contains (p)) return (int) plan_.bands.size() - 1;
        int best = -1; float d = plan_.faders ? jmax (17.0f, lane_ * 0.5f) : 30.0f; for (size_t i = 0; i < holds_.size(); ++i) if (plan_.bands[i].way != EqBand::Way::whole) { const auto q = at ((int) i) - p; const float k = plan_.faders ? (std::abs (q.y) < 15.0f ? std::abs (q.x) : 1.0e6f) : std::hypot (q.x, q.y); if (k < d) { d = k; best = (int) i; } } return best;
    }
    // The two ends of the chosen band: pulled apart it gets wider.
    float arm (const EqBand& b) const { if (b.width < 0 || b.gain < 0 || b.way != EqBand::Way::both || (b.name.containsIgnoreCase ("shelf"))) return 0.0f; return jlimit (30.0f, plot_.getWidth() * 0.45f, octaves (spec (b.width), now (b.width)) * 0.5f / std::log2 (hi_ / lo_) * plot_.getWidth()); }
    int armAt (Point<float> p) const { const auto& b = plan_.bands[(size_t) chosen_]; const float w = arm (b); if (w <= 0.0f) return 0; const auto c = at (chosen_); for (const int s : { -1, 1 }) if (p.getDistanceFrom ({ c.x + (float) s * w, c.y }) < 10.0f && std::abs (p.x - c.x) > 14.0f) return s; return 0; }

    // ---- drawing
    void paintAxes (Graphics& g, float lit)
    {
        const float zero = yOf (0.0f), mark = plan_.faders ? jmax (6.0f, std::floor (axis_ / 1.2f + 0.5f)) : axis_ >= 18.0f ? 12.0f : axis_ >= 12.0f ? 9.0f : 6.0f; g.setColour (Colours::white.withAlpha (0.20f * lit)); g.fillRect (plot_.getX(), zero - 0.5f, plot_.getWidth(), 1.0f);
        if (scale_.getWidth() > 0.0f) for (const float v : { mark, 0.0f, -mark }) theme::write (g, (v > 0.0f ? "+" : "") + String (roundToInt (v)), scale_.withTrimmedRight (6.0f).withY (yOf (v / axis_) - 8.0f).withHeight (16.0f), theme::caption(), theme::faint.withMultipliedAlpha (lit), Justification::centredLeft);
        if (plan_.faders) return;
        // The frequencies as a ruler: a mark for every whole step, a long one where a decade begins.
        const float y = foot_.getY() - 2.0f; const auto x = [this] (float f) { return plot_.getX() + std::log (f / lo_) / std::log (hi_ / lo_) * plot_.getWidth(); };
        for (float ten = 10.0f; ten <= 10000.0f; ten *= 10.0f) for (int k = 1; k < 10; ++k) if (const float f = ten * (float) k; f >= lo_ && f <= hi_) { g.setColour (Colours::white.withAlpha ((k == 1 ? 0.55f : 0.26f) * lit)); g.fillRect (x (f) - 0.75f, y - (k == 1 ? 9.0f : 5.0f), 1.5f, k == 1 ? 9.0f : 5.0f); }
        if (const auto& b = plan_.bands[(size_t) lead()]; b.way != EqBand::Way::whole) { g.setColour (Colours::white.withAlpha (lit)); g.fillRect (at (lead()).x - 1.75f, y - 13.0f, 3.5f, 13.0f); }
        for (const float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) if (plot_.getWidth() > 340.0f || f == 100.0f || f == 1000.0f || f == 10000.0f) theme::write (g, f >= 1000.0f ? String (roundToInt (f / 1000.0f)) + "k" : String (roundToInt (f)), Rectangle<float> (40.0f, 16.0f).withCentre ({ x (f), y + 11.0f }), theme::caption(), theme::faint.withMultipliedAlpha (lit), Justification::centred);
    }
    String nameOf (const EqBand& b) const { return b.freq >= 0 && plan_.faders ? format (spec (b.freq), now (b.freq)) : b.name; }
    void marks (Graphics& g, float x, float from, float to, float value, float zero, float wide, float lit, Colour pale, float shown) const   // a scale that stands: lit from where nothing happens to where it is set
    {
        const int n = 2 * jlimit (6, 14, roundToInt ((to - from) / 18.0f)) + 1; const float lo = jmin (value, zero), hi = jmax (value, zero);
        for (int i = 0; i < n; ++i) { const float t = (float) i / (float) (n - 1), y = to + (from - to) * t; const bool in = y >= lo - 1.5f && y <= hi + 1.5f, long_ = i % 2 == 0; g.setColour ((in ? pale : Colours::white).withAlpha ((in ? 1.0f : 0.20f + 0.10f * shown) * lit)); const float w = long_ ? wide : wide * 0.55f; g.fillRect (x - w * 0.5f, y - 0.9f, w, 1.8f); }
    }
    void paintLanes (Graphics& g, float lit, Colour pale)
    {
        const float wide = jlimit (7.0f, 13.0f, lane_ * 0.24f);
        for (size_t i = 0; i < plan_.bands.size(); ++i) if (const auto& b = plan_.bands[i]; b.way != EqBand::Way::whole) { const float r = reach (b.gain) / axis_, up = decibelsOf (plan_, spec (b.gain), spec (b.gain).max) > 0.0f ? r : 0.0f; const auto p = at ((int) i); marks (g, p.x, yOf (up), yOf (-r), p.y, yOf (0.0f), wide, lit, pale, holds_[i]->lift); }
        for (size_t i = 0; i < plan_.bands.size(); ++i) if (plan_.bands[i].way != EqBand::Way::whole) label (g, (int) i, at ((int) i).x, jmin (lane_, 74.0f), lit);
    }
    void paintWhole (Graphics& g, float lit, Colour pale) { const int i = (int) plan_.bands.size() - 1; const auto& b = plan_.bands[(size_t) i]; const auto& s = spec (b.gain); const float none = s.min < 0.0f ? partOf (s, 0.0f) : partOf (s, s.def); marks (g, whole_.getCentreX(), whole_.getY(), whole_.getBottom(), at (i).y, whole_.getBottom() - none * whole_.getHeight(), jlimit (7.0f, 13.0f, whole_.getWidth() * 0.24f), lit, pale, holds_[(size_t) i]->lift); label (g, i, whole_.getCentreX(), whole_.getWidth() + 8.0f, lit); }
    void label (Graphics& g, int i, float x, float room, float lit)
    {
        const auto& b = plan_.bands[(size_t) i]; const bool here = i == lead(); auto s = nameOf (b); const auto f = here ? theme::strong (12.5f) : theme::font (12.5f); if (brief_) s = s.replace (" Shelf", "").replace (" kHz", "k").replace (" Hz", "");
        const auto a = Rectangle<float> (jmin (room + 6.0f, GlyphArrangement::getStringWidth (f, s) + 16.0f), 20.0f).withCentre ({ x, foot_.getCentreY() }); if (here) theme::fill (g, a, 10.0f, Colours::white.withAlpha (lit)); theme::write (g, s, here ? a : a.expanded (6.0f, 0.0f), f, (here ? theme::night : theme::dim).withMultipliedAlpha (lit), Justification::centred);
    }
    void paintCurve (Graphics& g, float lit, Colour pale)
    {
        if (seen_.size() < 8 || curve_ < 0.01f) return; Path line; bool begun = false; float first = 0.0f, last = 0.0f; const float n = (float) (seen_.size() - 1);
        for (size_t i = 0; i < seen_.size(); ++i)
        {
            const float hz = 30.0f * std::pow (16000.0f / 30.0f, (float) i / n), t = std::log (hz / lo_) / std::log (hi_ / lo_); if (t < 0.0f || t > 1.0f) continue; const float v = seen_[i], db = v * 24.0f / axis_ * (std::abs (v) > 0.995f ? 1.3f : 1.0f), x = plot_.getX() + t * plot_.getWidth(), y = yOf (db); if (begun) line.lineTo (x, y); else { line.startNewSubPath (x, y); first = x; begun = true; } last = x;
        }
        if (! begun) return; Graphics::ScopedSaveState keep (g); g.reduceClipRegion (plot_.expanded (2.0f, 4.0f).getSmallestIntegerContainer()); auto under = line; under.lineTo (last, yOf (0.0f)); under.lineTo (first, yOf (0.0f)); under.closeSubPath();
        const auto wash = pale.withAlpha ((0.11f + 0.16f * loud_) * lit * curve_); ColourGradient ends (wash.withAlpha (0.0f), first, 0.0f, wash.withAlpha (0.0f), last, 0.0f, false); const double soft = (double) jmin (0.3f, 40.0f / jmax (1.0f, last - first)); ends.addColour (soft, wash); ends.addColour (1.0 - soft, wash); g.setGradientFill (ends); g.fillPath (under); g.setColour (pale.withAlpha (0.95f * lit * curve_)); g.strokePath (line, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    bool alone (int i) const { for (int k = 0; k < (int) holds_.size(); ++k) if (k != i && plan_.bands[(size_t) k].way != EqBand::Way::whole && std::abs (at (k).x - at (i).x) < 74.0f) return false; return true; }     // room for a name above it
    float curveAt (float x) const { const float hz = lo_ * std::pow (hi_ / lo_, (x - plot_.getX()) / plot_.getWidth()), n = (float) (seen_.size() - 1), at = jlimit (0.0f, n - 0.001f, std::log (hz / 30.0f) / std::log (16000.0f / 30.0f) * n); const auto i = (size_t) at; return yOf ((seen_[i] + (seen_[i + 1] - seen_[i]) * (at - (float) i)) * 24.0f / axis_); }
    void paintHold (Graphics& g, int i, float lit, Colour pale)
    {
        const auto& b = plan_.bands[(size_t) i]; const auto& h = *holds_[(size_t) i]; const auto p = at (i); const bool here = i == lead(); const float big = 1.0f + 0.18f * h.lift; const auto c = (here ? Colours::white : pale).withMultipliedAlpha (lit); const bool wide = b.way == EqBand::Way::level || b.way == EqBand::Way::whole;
        const float along = (wide ? jlimit (20.0f, 44.0f, (b.way == EqBand::Way::whole ? whole_.getWidth() * 0.62f : lane_ * 0.72f)) : b.way == EqBand::Way::both ? 20.0f : 32.0f) * big, thick = (b.way == EqBand::Way::both ? 20.0f : 13.0f) * big; const auto a = wide ? Rectangle<float> (along, thick).withCentre (p) : Rectangle<float> (thick, along).withCentre (p); const float r = thick * 0.5f;
        if (const float w = here && ! plan_.faders ? arm (b) : 0.0f; w > 0.0f) { g.setColour (Colours::white.withAlpha (0.55f * lit)); for (const float s : { -1.0f, 1.0f }) { const float x0 = p.x + s * (r + 5.0f), x1 = p.x + s * w; if ((x1 - x0) * s > 0.0f) g.fillRect (jmin (x0, x1), p.y - 0.75f, std::abs (x1 - x0), 1.5f); g.fillRoundedRectangle (x1 - 2.0f, p.y - 7.0f, 4.0f, 14.0f, 2.0f); } }
        // A shelf reaches its level beside its corner: a line leads from the point to its curve.
        if (! plan_.faders && ! wide && h.lit > 0.5f && curve_ > 0.5f) if (const float y = jlimit (plot_.getY(), plot_.getBottom(), curveAt (p.x)); std::abs (y - p.y) > along * 0.5f + 4.0f) { g.setColour (c.withMultipliedAlpha (0.5f)); g.fillRect (p.x - 0.75f, jmin (y, p.y), 1.5f, std::abs (y - p.y)); }
        g.setColour (Colours::black.withAlpha (0.92f)); g.fillRoundedRectangle (a.expanded (3.0f), r + 3.0f); if (h.lit > 0.5f) { g.setColour (c); g.fillRoundedRectangle (a, r); } else { g.setColour (c.withMultipliedAlpha (0.8f)); g.drawRoundedRectangle (a.reduced (1.0f), r - 1.0f, 2.0f); }
        if (h.lit > 0.5f) { g.setColour (theme::night.withAlpha (0.75f)); if (wide) g.fillRect (p.x - along * 0.22f, p.y - 0.75f, along * 0.44f, 1.5f); else if (b.way == EqBand::Way::across) g.fillRect (p.x - 0.75f, p.y - along * 0.22f, 1.5f, along * 0.44f); }
        if (h.hasKeyboardFocus (false) && ! held_) { g.setColour (Colours::white.withAlpha (0.8f * lit)); g.drawRoundedRectangle (a.expanded (6.0f), r + 6.0f, 1.5f); }
        // Its name; in the hand its values, where the eyes are.
        const bool hand = held_ && here; if (hand || (! plan_.faders && b.way != EqBand::Way::whole)) { const auto f = here ? theme::strong (hand ? 14.0f : 12.5f) : theme::caption(); const auto s = hand ? inHand (b) : b.name; const float w = GlyphArrangement::getStringWidth (f, s) + 4.0f, off = (wide ? 6.0f : along * 0.5f) + (hand ? 17.0f : 14.0f); const bool up = b.way == EqBand::Way::across ? alone (i) : p.y <= yOf (0.0f) + 1.0f; theme::write (g, s, Rectangle<float> (w, 18.0f).withCentre ({ b.way == EqBand::Way::whole ? jmin (p.x, (float) getWidth() - w * 0.5f) : jlimit (plot_.getX() + w * 0.5f, jmax (plot_.getX() + w * 0.5f, plot_.getRight() + 10.0f - w * 0.5f), p.x), p.y + (up ? -off : off) }), f, (here ? theme::ink : theme::faint).withMultipliedAlpha (lit), Justification::centred); }
    }
    // What the hand is on, or was last.
    void paintHead (Graphics& g, float lit)
    {
        const auto& b = plan_.bands[(size_t) lead()]; std::vector<int> p; StringArray names;
        if (b.gain >= 0) { p.push_back (b.gain); names.add (plan_.faders ? (b.way == EqBand::Way::whole ? "All bands" : "Band") : b.way == EqBand::Way::whole ? "All" : "Level"); } if (b.freq >= 0 && ! plan_.faders) { p.push_back (b.freq); names.add ("Frequency"); } if (b.width >= 0) { p.push_back (b.width); const auto& s = spec (b.width); names.add (! isDial (s) ? "Slope" : s.max > 1.5f || b.gain < 0 ? "Q" : "Width"); }
        auto a = head_; const float used = numbers (g, a, p, names, lit); a.removeFromRight (used + 12.0f); String s = b.name; if (plan_.faders && b.freq >= 0) s << "  " << format (spec (b.freq), now (b.freq)); const bool off = b.on >= 0 && now (b.on) < 0.5f; if (off) s << ", off";
        const float size = jlimit (17.0f, 24.0f, head_.getHeight() * 0.46f); theme::write (g, s, a.removeFromTop (size * 1.3f), theme::strong (size), Colours::white.withAlpha (lit));
        theme::write (g, hint (b), a.removeFromTop (17.0f), theme::caption(), theme::faint.withMultipliedAlpha (lit));
    }
    String hint (const EqBand& b) const { if (plan_.faders) return "One stroke across draws a curve. Double-click: back to 0"; return b.width < 0 ? "Double-click: back" : ! isDial (spec (b.width)) ? "Wheel: slope. Double-click: back" : b.gain < 0 ? "Wheel: Q. Double-click: back" : "Wheel: width. Double-click: back"; }

    // ---- in words
    String inHand (const EqBand& b) const { String s; if (arm_ != 0) return text (spec (b.width).name) + " " + format (spec (b.width), now (b.width)); if (b.freq >= 0 && ! plan_.faders) s << format (spec (b.freq), now (b.freq)) << (b.gain >= 0 ? "  " : ""); if (b.gain >= 0) s << (spec (b.gain).unit == mr::Unit::decibel && now (b.gain) > 0.04f ? "+" : "") << format (spec (b.gain), now (b.gain)); return s; }
    String words (const EqBand& b) const { String s; if (b.gain >= 0) s << format (spec (b.gain), now (b.gain)); if (b.freq >= 0) s << (s.isEmpty() ? "" : " at ") << format (spec (b.freq), now (b.freq)); else if (b.way != EqBand::Way::whole && ! b.name.containsIgnoreCase ("hz")) s << " at " << roundToInt (b.hz) << " Hz"; if (b.width >= 0) s << ", " << text (spec (b.width).name) << " " << format (spec (b.width), now (b.width)); if (b.on >= 0 && now (b.on) < 0.5f) s << ", off"; return s; }
    static String help (const EqBand& b) { String s; if (b.gain >= 0) s << "Up and down: level. "; if (b.way == EqBand::Way::both || b.way == EqBand::Way::across) s << "Left and right: frequency. "; else s << "Left and right: the next band. "; if (b.width >= 0) s << "Plus and minus: width. "; if (b.on >= 0) s << "Space: on or off. "; return s + "Home: back to where it starts."; }

    const EqPlan plan_; const light::Hue hue_; std::vector<std::unique_ptr<Hold>> holds_; std::vector<float> wet_, seen_; float axis_ = 15.0f, lo_ = 20.0f, hi_ = 20000.0f, lane_ = 40.0f, curve_ = 0.0f, loud_ = 0.0f, lightX_ = 0.0f, lightY_ = 0.0f, reach_ = 0.0f; int chosen_ = 0, over_ = -1, taken_ = -1, arm_ = 0; bool moved_ = false, brief_ = false;
    Rectangle<float> head_, foot_, scale_, plot_, whole_; Point<float> hand_, last_, offset_;
};
} // namespace

std::unique_ptr<Stage> makeEqFaders (DeviceView& o) { auto plan = EqPlan::of (o.ctx.info()); return plan.bands.empty() ? nullptr : std::unique_ptr<Stage> (std::make_unique<EqFaders> (o, std::move (plan))); }
} // namespace device
