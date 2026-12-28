#include "MasterPanel.h"
#include "../PluginEditor.h"
#include "../device/Press.h"
#include "../../dsp/core/Dsp.h"

using namespace juce;
using mr::GlobalSettings;

namespace
{
constexpr int kBands = 5;
constexpr float kMostDb = 12.0f, kLowHz = 20.0f, kHighHz = 20000.0f;
constexpr light::Hue kHue = light::Hue::steel;
constexpr float kDialRow = 78.0f;                         // the lowest at which a dial still shows its number
const char* const kBandNames[kBands] { "Low shelf", "Band 2", "Band 3", "Band 4", "High shelf" };
const auto& homes() { static const auto h = GlobalSettings().mainEq; return h; }        // where the bands stand at rest

// The engine knows Q. A player thinks of how wide it is: octaves.
float octavesOf (float q)     { return 2.0f / std::log (2.0f) * std::asinh (0.5f / jmax (0.05f, q)); }
float sharpOf (float octaves) { return 0.5f / std::sinh (std::log (2.0f) * 0.5f * jmax (0.05f, octaves)); }
bool isShelf (int band)       { return band == 0 || band == kBands - 1; }
bool anyBand (const GlobalSettings& g) { return std::any_of (g.mainEq.begin(), g.mainEq.end(), [] (const auto& b) { return b.on; }); }

struct Begin { const char* name; const char* use; float db[kBands], hz[kBands], octaves[kBands]; };
const Begin kBegin[] {
    { "Flat",     "No change at all",                 { 0, 0, 0, 0, 0 },               { 100, 300, 1000, 3500, 9000 }, { 1.9f, 1.4f, 1.4f, 1.4f, 1.9f } },
    { "Brighter", "More air and a little less mud",   { 0, -1.5f, 0, 1.0f, 3.0f },     { 100, 300, 1000, 3500, 8000 }, { 1.9f, 1.4f, 1.4f, 1.6f, 2.2f } },
    { "Warmer",   "Fuller below, softer on top",      { 2.0f, 1.0f, 0, -1.0f, -3.0f }, { 120, 300, 1000, 3500, 7000 }, { 2.2f, 1.6f, 1.4f, 1.6f, 2.2f } },
    { "Night",    "Softer lows, for playing late",    { -8.0f, -2.0f, 0, 0, 0 },       { 120, 260, 1000, 3500, 9000 }, { 1.9f, 1.6f, 1.4f, 1.4f, 1.9f } } };
const GlobalSettings::Comp kGlue { true, -18.0f, 2.0f, 30.0f, 150.0f, 2.0f, 1.0f };

void put (GlobalSettings& g, const Begin& b)
{
    bool any = false;
    for (int i = 0; i < kBands; ++i) { auto& x = g.mainEq[(size_t) i]; x.hz = b.hz[i]; x.db = b.db[i]; x.q = sharpOf (b.octaves[i]); any = any || std::abs (b.db[i]) > 0.01f; }
    for (auto& x : g.mainEq) x.on = any;
}
bool matches (const GlobalSettings& g, const Begin& b)
{
    const bool flat = &b == kBegin;       // flat is flat, wherever its points are
    for (int i = 0; i < kBands; ++i) { const auto& x = g.mainEq[(size_t) i]; if (std::abs (x.db - b.db[i]) > 0.05f || (! flat && (std::abs (x.hz / b.hz[i] - 1.0f) > 0.01f || std::abs (octavesOf (x.q) - b.octaves[i]) > 0.05f))) return false; }
    return true;
}
bool glued (const GlobalSettings::Comp& c) { const auto& k = kGlue; return std::abs (c.thresholdDb - k.thresholdDb) < 0.05f && std::abs (c.ratio - k.ratio) < 0.02f && std::abs (c.attackMs - k.attackMs) < 0.2f && std::abs (c.releaseMs - k.releaseMs) < 1.0f && std::abs (c.makeupDb - k.makeupDb) < 0.05f && std::abs (c.mix - k.mix) < 0.005f; }

// What the page shows and changes. Its steps can be taken back, a pull counts as one.
class Desk
{
public:
    explicit Desk (RigEditor& e) : editor (e) { read(); }
    RigEditor& editor;
    GlobalSettings now;
    int band = 1;                                        // the chosen point
    std::function<void()> changed;

    bool read()                                          // true: somebody else has changed something
    {
        const auto was = now; now = editor.rig.edit ([] (mr::Engine& e) { return e.globals(); }); return ! same (was, now);
    }
    static constexpr int kOut = 1, kLimiter = 2, kStart = 3, kSwitchEq = 4, kSwitchComp = 5, kSwitchPre = 6, kPreType = 7, kComp = 10, kEq = 20, kPre = 60;
    void change (int what, const std::function<void (GlobalSettings&)>& fn)
    {
        const auto was = now; auto g = editor.rig.edit ([] (mr::Engine& e) { return e.globals(); }); fn (g); if (same (was, g)) return;
        const auto t = Time::getMillisecondCounter(); const auto rev = revision(); if (rev != rev_) { back_.clear(); forth_.clear(); }
        const bool goesOn = ! back_.empty() && back_.back().what == what && (what == kOut || what >= kComp) && (held_ || t - at_ < 700);
        if (! goesOn) back_.push_back ({ was, what }); if (back_.size() > 100) back_.erase (back_.begin());
        forth_.clear(); at_ = t; rev_ = rev; store (g);
    }
    void grip (bool held)                                { held_ = held; if (held) at_ = 0; }       // as long as the mouse is down it is one step; at_ 0: a new one
    bool canUndo (bool again) const { return ! (again ? forth_ : back_).empty() && revision() == rev_; }
    void undo (bool again)
    {
        if (! canUndo (again)) return; auto& from = again ? forth_ : back_; auto& to = again ? back_ : forth_; const auto step = from.back(); from.pop_back(); read(); to.push_back ({ now, step.what });
        auto g = now; g.mainEq = step.was.mainEq; g.mainPre = step.was.mainPre; g.mainComp = step.was.mainComp; g.limiter = step.was.limiter; if (step.what == kOut) g.outputGainDb = step.was.outputGainDb; at_ = 0; store (g);
    }

private:
    struct Step { GlobalSettings was; int what; };
    uint64_t revision() const { return editor.rig.edit ([] (mr::Engine& e) { return e.revision(); }); }
    void store (const GlobalSettings& g) { editor.rig.edit ([&] (mr::Engine& e) { e.setGlobals (g); }); read(); if (changed) changed(); }
    static bool same (const GlobalSettings& a, const GlobalSettings& b)
    {
        for (size_t i = 0; i < a.mainEq.size(); ++i) { const auto &x = a.mainEq[i], &y = b.mainEq[i]; if (x.on != y.on || x.hz != y.hz || x.q != y.q || x.db != y.db) return false; }
        { const auto &p = a.mainPre, &q = b.mainPre; if (p.on != q.on || p.type != q.type || p.drive != q.drive || p.tone != q.tone || p.levelDb != q.levelDb) return false; }
        const auto &c = a.mainComp, &d = b.mainComp; return c.on == d.on && c.thresholdDb == d.thresholdDb && c.ratio == d.ratio && c.attackMs == d.attackMs && c.releaseMs == d.releaseMs && c.makeupDb == d.makeupDb && c.mix == d.mix && a.limiter == b.limiter && a.outputGainDb == b.outputGainDb;
    }
    std::vector<Step> back_, forth_; bool held_ = false; uint32 at_ = 0; uint64_t rev_ = ~0ull;
};

// A value for a screen reader, with words of its own.
struct Spoken : AccessibilityValueInterface
{
    std::function<String()> say; std::function<double()> get; std::function<void (double)> set; double lo = 0, hi = 1, step = 0.1;
    bool isReadOnly() const override              { return set == nullptr; }
    double getCurrentValue() const override       { return get(); }
    String getCurrentValueAsString() const override { return say(); }
    void setValue (double v) override             { if (set) set (jlimit (lo, hi, v)); }
    void setValueAsString (const String& s) override { setValue (s.getDoubleValue()); }
    AccessibleValueRange getRange() const override { return { { lo, hi }, step }; }
};

mr::ParamSpec spec (const char* id, const char* name, mr::Unit unit, float lo, float hi, float def, float skew = 1.0f) { mr::ParamSpec s; s.id = id; s.name = name; s.unit = unit; s.min = lo; s.max = hi; s.def = def; s.skew = skew; return s; }
mr::EffectDef made (const char* id, const char* name, std::vector<mr::ParamSpec> params) { mr::EffectDef d; d.info.id = id; d.info.name = name; d.info.params = std::move (params); return d; }

// Dials in one row that stands flush on both sides.
void inRow (const std::vector<device::Knob*>& dials, Rectangle<float> a, float most)
{
    const int n = (int) dials.size(); if (n == 0) return; const float w = jmin (most, a.getWidth() / (float) n), gap = n > 1 ? jmin (w * 0.9f, (a.getWidth() - w * (float) n) / (float) (n - 1)) : 0.0f;
    for (int i = 0; i < n; ++i) dials[(size_t) i]->setBounds (Rectangle<float> (a.getX() + (w + gap) * (float) i, a.getY(), w, a.getHeight()).toNearestInt());
}

// ---- the equaliser -------------------------------------------------------------------------
class EqView : public device::DeviceView
{
public:
    enum { kHz, kDb, kWidth };
    explicit EqView (Desk& d) : DeviceView (context (d)), desk (d)
    {
        setTitle ("Equalizer"); skin.print = Colours::white;
        for (int i = 0; i < kBands; ++i) { points_[(size_t) i] = std::make_unique<Point_> (*this, i); addAndMakeVisible (*points_[(size_t) i]); points_[(size_t) i]->setExplicitFocusOrder (i + 1); }
        for (const int p : { (int) kHz, (int) kDb, (int) kWidth }) { auto& k = knob (p); k.textFromValueFunction = [p] (double v) { return said (p, v); }; }
        knob (kHz).setTooltip ("Where the chosen point works"); knob (kDb).setTooltip ("How much louder or softer it is there"); knob (kWidth).setTooltip ("How far it reaches, in octaves. The wheel over the curve does the same");
        choose (desk.band);
    }
    void choose (int band)
    {
        desk.band = band; points_[(size_t) band]->toFront (false); const auto& h = homes()[(size_t) band];
        knob (kHz).setDoubleClickReturnValue (true, h.hz); knob (kWidth).setDoubleClickReturnValue (true, octavesOf (h.q)); refresh(); place();
    }
    Point<float> lightAt() const { return points_[(size_t) desk.band]->getBounds().toFloat().getCentre(); }
    float lightSize() const      { return jlimit (90.0f, 300.0f, plot_.getHeight() * 0.95f); }
    void move (int band, float hz, float db)
    {
        const bool level = std::abs (db - desk.now.mainEq[(size_t) band].db) > 0.001f; if (level || lead_ < 0) lead_ = kDb; else lead_ = kHz;
        desk.change (Desk::kEq + band * 3, [&] (GlobalSettings& g) { auto& b = g.mainEq[(size_t) band]; b.hz = jlimit (kLowHz, kHighHz, hz); b.db = jlimit (-kMostDb, kMostDb, db); turnOn (g, band); });
    }
    void widen (int band, float part) { const auto& b = desk.now.mainEq[(size_t) band]; const auto& s = ctx.params()[kWidth]; if (desk.band != band) choose (band); lead_ = kWidth; ctx.set (kWidth, device::valueAt (s, jlimit (0.0f, 1.0f, device::partOf (s, octavesOf (b.q)) + part))); }

    void layout() override
    {
        auto a = getLocalBounds().toFloat(); const float h = a.getHeight(), foot = jlimit (kDialRow, 116.0f, h * 0.30f);
        auto row = a.removeFromBottom (foot); a.removeFromBottom (h < 230.0f ? 6.0f : 16.0f); words_ = a.removeFromBottom (15.0f); graph_ = a; plot_ = a.reduced (12.0f, 11.0f);
        const float w = jmin (row.getWidth() / 4.4f, foot * 1.05f); inRow ({ &knob (kHz), &knob (kDb), &knob (kWidth) }, row.removeFromRight (jmin (row.getWidth(), w * 3.0f + 44.0f)), w); name_ = row; place();
    }
    void paintBody (Graphics& g) override
    {
        // Where 6 dB lie, and the frequencies one looks for.
        for (const float db : { 6.0f, 0.0f, -6.0f }) { const float y = yOf (db); g.setColour (Colours::white.withAlpha (db == 0.0f ? 0.26f : 0.13f)); g.fillRect (graph_.getX(), y - 0.5f, graph_.getWidth(), 1.0f); if (plot_.getHeight() > 56.0f && db != 0.0f) theme::write (g, (db > 0 ? "+" : "") + String (roundToInt (db)), { graph_.getX(), y - 14.0f, 24.0f, 13.0f }, theme::font (10.0f), theme::faint); }
        const bool few = graph_.getWidth() < 330.0f; for (const int hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }) { if (few && (hz == 200 || hz == 2000 || hz == 50)) continue; const float x = xOf ((float) hz); g.setColour (Colours::white.withAlpha (0.30f)); g.fillRect (x - 0.5f, graph_.getBottom() - 4.0f, 1.0f, 4.0f); theme::write (g, hz < 1000 ? String (hz) : String (hz / 1000) + "k", { x - 20.0f, words_.getY(), 40.0f, words_.getHeight() }, theme::font (10.5f), theme::faint, Justification::centred); }
    }
    void paintLive (Graphics& g) override
    {
        const float lit = 0.45f + 0.55f * glow(), zero = yOf (0.0f); const auto pale = light::colour (kHue, 0.86f); const float pin = xOf (desk.now.mainEq[(size_t) desk.band].hz);
        // What it does, in lines like every picture of the app, and its true curve above them.
        for (float x = graph_.getX() + 1.5f; x < graph_.getRight(); x += 8.0f)
        {
            const float y = jlimit (graph_.getY(), graph_.getBottom(), yOf (at (x))), bright = jmax (0.34f, 0.95f - std::abs (x - pin) / 70.0f); if (std::abs (y - zero) < 1.0f) continue;
            g.setColour (pale.withAlpha (bright * lit)); g.fillRoundedRectangle (x - 1.25f, jmin (y, zero), 2.5f, std::abs (y - zero), 1.25f);
        }
        Path p; for (int i = 0; i < (int) curve_.size(); ++i) { const float x = graph_.getX() + 2.0f * (float) i, y = yOf (curve_[(size_t) i]); if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
        { Graphics::ScopedSaveState keep (g); g.reduceClipRegion (graph_.toNearestInt()); g.setColour (Colours::white.withAlpha (lit)); g.strokePath (p, PathStrokeType (2.0f, PathStrokeType::curved)); }
        // The chosen point: its name, and the value that was moved last, in dots.
        auto a = name_; if (a.getWidth() < 60.0f) return; const auto [number, unit] = device::valueParts (ctx.params()[(size_t) lead_], ctx.get (lead_)); const float tall = jlimit (20.0f, 34.0f, a.getHeight() * 0.32f); a = a.withSizeKeepingCentre (a.getWidth(), 22.0f + 8.0f + tall).translated (0.0f, -6.0f);
        theme::write (g, kBandNames[desk.band], a.removeFromTop (22.0f), theme::bodyStrong(), Colours::white.withAlpha (lit)); a.removeFromTop (8.0f);
        const auto small = theme::strong (jlimit (11.0f, 15.0f, tall * 0.5f)); const String u = lead_ == kWidth ? "oct" : lead_ == kHz ? "Hz" : unit, n = lead_ == kDb && ctx.get (kDb) > 0.049f ? "+" + number : number; const float w = jmin (a.getWidth() - 34.0f, light::dotsWidth (n, tall)); light::dots (g, n, a.withWidth (w), Colours::white.withAlpha (lit)); theme::write (g, u, a.withTrimmedLeft (w + 6.0f).withTop (a.getBottom() - small.getHeight()), small, Colours::white.withAlpha (0.84f * lit));
    }
    void valuesChanged() override { measure(); place(); knob (kWidth).setValue (ctx.get (kWidth), dontSendNotification); for (const int p : { (int) kHz, (int) kDb, (int) kWidth }) if (auto* k = dial (p); k->chosen != (p == lead_)) { k->chosen = p == lead_; k->repaint(); } }
    bool animate (float) override { if (touched >= 0 && touched != lead_) { lead_ = touched; valuesChanged(); return true; } return false; }
    void mouseDown (const MouseEvent& e) override
    {
        if (! graph_.contains (e.position)) return; int best = 0; for (int i = 1; i < kBands; ++i) if (std::abs (points_[(size_t) i]->getBounds().toFloat().getCentreX() - e.position.x) < std::abs (points_[(size_t) best]->getBounds().toFloat().getCentreX() - e.position.x)) best = i;
        choose (best);
    }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { if (graph_.contains (e.position)) wheel (desk.band, e, w); }
    double curveAt (double hz) const { double db = 0.0; for (const auto& f : filters_) db += 20.0 * std::log10 (jmax (1.0e-6, f.magnitude (fs_, hz))); return db; }

private:
    static String said (int p, double v) { return p == kWidth ? String (v, 1) + " octaves" : p == kHz ? String (roundToInt (v)) + " Hz" : String (v, 1) + " dB"; }
    static const mr::EffectDef& definition()
    {
        static const auto d = made ("filter.master", "Equalizer", { spec ("hz", "Frequency", mr::Unit::none, kLowHz, kHighHz, 1000.0f, 0.2f), spec ("db", "Level", mr::Unit::decibel, -kMostDb, kMostDb, 0.0f), spec ("width", "Width", mr::Unit::none, 0.2f, 4.0f, 1.4f, 0.7f) }); return d;
    }
    // Whoever moves something wants to hear it: that turns it on.
    static void turnOn (GlobalSettings& g, int band) { if (! anyBand (g)) for (auto& b : g.mainEq) b.on = true; g.mainEq[(size_t) band].on = true; }
    static device::Context context (Desk& d)
    {
        device::Context x; x.def = &definition();
        x.get = [&d] (int p) { const auto& b = d.now.mainEq[(size_t) d.band]; return p == kHz ? b.hz : p == kDb ? b.db : octavesOf (b.q); };
        // A shelf that is too narrow rises beside its edge.
        x.set = [&d] (int p, float v) { const int i = d.band; d.change (Desk::kEq + i * 3 + p, [&] (GlobalSettings& g) { auto& b = g.mainEq[(size_t) i]; (p == kHz ? b.hz : p == kDb ? b.db : b.q) = p == kWidth ? sharpOf (isShelf (i) ? jmax (1.2f, v) : v) : v; turnOn (g, i); }); };
        x.enabled = [&d] { return anyBand (d.now); }; return x;
    }

    // One band, held by its point.
    class Point_ : public Component, public SettableTooltipClient
    {
    public:
        Point_ (EqView& v, int i) : v_ (v), i_ (i) { setWantsKeyboardFocus (true); setTitle (String ("Equalizer point ") + String (i + 1) + ", " + kBandNames[i]); setDescription ("Left and right move it, up and down set its level, plus and minus its width, 0 takes it back"); setMouseCursor (MouseCursor::UpDownLeftRightResizeCursor); setTooltip (String (kBandNames[i]) + ". Drag it, turn the wheel for its width, double-click for 0 dB"); }
        void paint (Graphics& g) override
        {
            const float lit = 0.45f + 0.55f * v_.glow(); const bool here = v_.desk.band == i_, over = isMouseOverOrDragging(); const auto c = getLocalBounds().toFloat().getCentre(); const auto disc = Rectangle<float> (20.0f, 20.0f).withCentre (c);
            g.setColour (theme::ground); g.fillEllipse (disc.expanded (2.0f)); g.setColour (here ? Colours::white.interpolatedWith (Colours::black, 1.0f - lit) : theme::lifted.brighter (over ? 0.35f : 0.10f)); g.fillEllipse (disc);
            theme::write (g, String (i_ + 1), disc, theme::strong (11.5f), here ? theme::night : Colours::white.withAlpha (lit), Justification::centred); if (hasKeyboardFocus (true)) { g.setColour (Colours::white); g.drawEllipse (disc.expanded (4.0f), 1.5f); }
        }
        void mouseEnter (const MouseEvent&) override { repaint(); }
        void mouseExit (const MouseEvent&) override  { repaint(); }
        void mouseDown (const MouseEvent& e) override { v_.choose (i_); grabKeyboardFocus(); last_ = e.getEventRelativeTo (&v_).position; const auto& b = band(); to_ = { v_.xOf (b.hz), v_.yOf (b.db) }; moved_ = false; }
        void mouseDrag (const MouseEvent& e) override
        {
            const auto p = e.getEventRelativeTo (&v_).position; if (! moved_ && e.getDistanceFromDragStart() < 3) return; moved_ = true; to_ += (p - last_) * (e.mods.isShiftDown() ? 0.1f : 1.0f); last_ = p;
            const auto in = v_.plot_.getConstrainedPoint (to_); v_.move (i_, v_.hzAt (in.x), v_.dbAt (in.y));
        }
        void mouseUp (const MouseEvent&) override { repaint(); }
        void mouseDoubleClick (const MouseEvent&) override { v_.move (i_, band().hz, 0.0f); }
        void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { v_.wheel (i_, e, w); }
        void focusGained (FocusChangeType) override { if (v_.desk.band != i_) v_.choose (i_); repaint(); }
        void focusLost (FocusChangeType) override { repaint(); }
        bool keyPressed (const KeyPress& k) override
        {
            const auto m = k.getModifiers(); if (m.isAltDown() || m.isCommandDown()) return false; const float fine = m.isShiftDown() ? 0.1f : 1.0f; const auto& b = band(); const auto c = k.getTextCharacter();
            if (k.isKeyCode (KeyPress::leftKey) || k.isKeyCode (KeyPress::rightKey)) v_.move (i_, b.hz * std::exp2 ((k.isKeyCode (KeyPress::rightKey) ? 1.0f : -1.0f) * fine / 6.0f), b.db);
            else if (k.isKeyCode (KeyPress::upKey) || k.isKeyCode (KeyPress::downKey)) v_.move (i_, b.hz, b.db + (k.isKeyCode (KeyPress::upKey) ? 0.5f : -0.5f) * (m.isShiftDown() ? 0.2f : 1.0f));
            else if (c == '+' || c == '=' || k.isKeyCode (KeyPress::numberPadAdd)) v_.widen (i_, 0.04f); else if (c == '-' || k.isKeyCode (KeyPress::numberPadSubtract)) v_.widen (i_, -0.04f);
            else if (c == '0' || k.isKeyCode (KeyPress::deleteKey) || k.isKeyCode (KeyPress::backspaceKey)) v_.move (i_, b.hz, 0.0f); else return false;
            if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (AccessibilityEvent::valueChanged); return true;
        }
        std::unique_ptr<AccessibilityHandler> createAccessibilityHandler() override
        {
            auto s = std::make_unique<Spoken>(); s->lo = -kMostDb; s->hi = kMostDb; s->get = [this] { return (double) band().db; }; s->set = [this] (double x) { v_.choose (i_); v_.move (i_, band().hz, (float) x); };
            s->say = [this] { const auto& b = band(); return said (kDb, b.db) + " at " + said (kHz, b.hz) + ", " + said (kWidth, octavesOf (b.q)) + " wide"; };
            return std::make_unique<AccessibilityHandler> (*this, AccessibilityRole::slider, AccessibilityActions().addAction (AccessibilityActionType::focus, [this] { v_.choose (i_); grabKeyboardFocus(); }), AccessibilityHandler::Interfaces { std::move (s) });
        }
    private:
        const GlobalSettings::EqBand& band() const { return v_.desk.now.mainEq[(size_t) i_]; }
        EqView& v_; const int i_; Point<float> last_, to_; bool moved_ = false;
    };

    void wheel (int band, const MouseEvent& e, const MouseWheelDetails& w) { if (std::abs (w.deltaY) > 0.0f) widen (band, (w.deltaY > 0.0f ? 0.04f : -0.04f) * (e.mods.isShiftDown() ? 0.1f : 1.0f) * jlimit (0.25f, 1.0f, std::abs (w.deltaY) * 4.0f)); }
    float xOf (float hz) const { return plot_.getX() + plot_.getWidth() * std::log (jlimit (kLowHz, kHighHz, hz) / kLowHz) / std::log (kHighHz / kLowHz); }
    float hzAt (float x) const { return kLowHz * std::pow (kHighHz / kLowHz, (x - plot_.getX()) / jmax (1.0f, plot_.getWidth())); }
    float yOf (float db) const { return plot_.getCentreY() - plot_.getHeight() * 0.5f * db / kMostDb; }
    float dbAt (float y) const { return kMostDb * (plot_.getCentreY() - y) / jmax (1.0f, plot_.getHeight() * 0.5f); }
    float at (float x) const   { if (curve_.size() < 2) return 0.0f; return curve_[(size_t) jlimit (0, (int) curve_.size() - 1, roundToInt ((x - graph_.getX()) * 0.5f))]; }
    void place()
    {
        for (int i = 0; i < kBands; ++i) { const auto& b = desk.now.mainEq[(size_t) i]; points_[(size_t) i]->setBounds (Rectangle<float> (34.0f, 34.0f).withCentre ({ xOf (b.hz), yOf (jlimit (-kMostDb, kMostDb, b.db)) }).toNearestInt()); points_[(size_t) i]->repaint(); }
        measure();
    }
    // The very filters of the engine (MasterEq in EngineDsp.h). While all of it is off the curve shows what it would do.
    void measure()
    {
        const double rate = desk.editor.rig.getSampleRate(); fs_ = rate > 8000.0 ? rate : 48000.0; const bool some = anyBand (desk.now);
        for (int i = 0; i < kBands; ++i) { const auto& b = desk.now.mainEq[(size_t) i]; const double db = b.on || ! some ? b.db : 0.0f; auto& f = filters_[(size_t) i]; if (i == 0) f.lowShelf (fs_, b.hz, b.q, db); else if (i == kBands - 1) f.highShelf (fs_, b.hz, b.q, db); else f.peak (fs_, b.hz, b.q, db); }
        curve_.resize ((size_t) jmax (0, (int) (graph_.getWidth() * 0.5f) + 1)); for (size_t i = 0; i < curve_.size(); ++i) curve_[i] = (float) curveAt (jmin (fs_ * 0.499, (double) hzAt (graph_.getX() + 2.0f * (float) i)));
    }

    Desk& desk; std::array<std::unique_ptr<Point_>, kBands> points_; std::array<mr::dsp::Biquad, kBands> filters_; std::vector<float> curve_; double fs_ = 48000.0; int lead_ = kDb;
    Rectangle<float> graph_, plot_, words_, name_;
};

// ---- the compressor ------------------------------------------------------------------------
class CompView : public device::DeviceView
{
public:
    explicit CompView (Desk& d) : DeviceView (context (d)), press_ (ctx)
    {
        setTitle ("Compressor"); skin.print = Colours::white; const char* const says[] { "What is louder than this is pressed down", "How hard it is pressed", "How soon it presses", "How soon it lets go", "Makes up for what was taken away", "How much of it is mixed with the untouched sound" };
        for (int i = 0; i < (int) ctx.params().size(); ++i) { auto& k = knob (i); const auto s = ctx.params()[(size_t) i]; k.setTooltip (says[i]); k.textFromValueFunction = [s] (double v) { return device::format (s, v) + (s.unit == mr::Unit::none ? " ms" : ""); }; }
        meter_.setInterceptsMouseClicks (false, false); addAndMakeVisible (meter_); meter_.say = [this] { return device::format (ctx.params()[0], ctx.readout ("Gain reduction")); }; meter_.get = [this] { return (double) ctx.readout ("Gain reduction"); };
    }
    static bool oneRow (float width) { return width >= 6.0f * 57.0f; }
    void layout() override
    {
        auto a = getLocalBounds().toFloat(); const float h = a.getHeight(); const bool one = oneRow (a.getWidth()); std::vector<device::Knob*> all; for (int i = 0; i < 6; ++i) all.push_back (&knob (i));
        const float row = jlimit (kDialRow, 116.0f, h * 0.30f); const float most = one ? row * 1.05f : 200.0f;
        if (one) inRow (all, a.removeFromBottom (row), jmin (most, a.getWidth() / 6.0f)); else { inRow ({ all[3], all[4], all[5] }, a.removeFromBottom (row), most); a.removeFromBottom (4.0f); inRow ({ all[0], all[1], all[2] }, a.removeFromBottom (row), most); }
        a.removeFromBottom (one ? (h < 230.0f ? 6.0f : 16.0f) : 4.0f); words_ = one || a.getHeight() > 90.0f ? a.removeFromBottom (15.0f) : Rectangle<float>(); figure_ = a; meter_.setBounds (figure_.toNearestInt());
    }
    void paintBody (Graphics&) override {}
    void paintLive (Graphics& g) override { const float lit = 0.45f + 0.55f * glow(); const auto pale = light::colour (kHue, 0.86f); if (figure_.getHeight() >= 40.0f) press_.paint (g, figure_, pale, lit); else if (figure_.getHeight() >= 22.0f) press_.paintLine (g, figure_.withHeight (jmin (30.0f, figure_.getHeight())), pale, lit); if (figure_.getHeight() >= 40.0f) theme::write (g, press_.words(), words_, theme::font (10.5f), theme::faint.withMultipliedAlpha (lit)); }
    bool animate (float dt) override { return press_.step (dt, ctx, on()); }

private:
    static const mr::EffectDef& definition()
    {
        using U = mr::Unit; static const auto d = made ("dynamics.master", "Compressor", { spec ("threshold", "Threshold", U::decibel, -60.0f, 0.0f, -20.0f), spec ("ratio", "Ratio", U::ratio, 1.0f, 20.0f, 2.0f, 0.4f), spec ("attack", "Attack", U::none, 0.1f, 200.0f, 20.0f, 0.35f), spec ("release", "Release", U::none, 10.0f, 2000.0f, 150.0f, 0.35f), spec ("makeup", "Make-up", U::decibel, -12.0f, 24.0f, 0.0f), spec ("mix", "Mix", U::percent, 0.0f, 100.0f, 100.0f) }); return d;
    }
    static device::Context context (Desk& d)
    {
        device::Context x; x.def = &definition(); auto& rig = d.editor.rig;
        x.get = [&d] (int p) { const auto& c = d.now.mainComp; const float v[] { c.thresholdDb, c.ratio, c.attackMs, c.releaseMs, c.makeupDb, c.mix * 100.0f }; return v[p]; };
        x.set = [&d] (int p, float v) { d.change (Desk::kComp + p, [&] (GlobalSettings& g) { auto& c = g.mainComp; float* const to[] { &c.thresholdDb, &c.ratio, &c.attackMs, &c.releaseMs, &c.makeupDb, &c.mix }; *to[p] = p == 5 ? v * 0.01f : v; c.on = true; }); };
        x.enabled = [&d] { return d.now.mainComp.on; };
        x.readout = [&rig] (const char* n) { return String (n) == "Gain reduction" ? rig.meters().comp.load() : std::numeric_limits<float>::quiet_NaN(); };
        x.levelOut = [&rig] { const auto& m = rig.meters(); return jmax (m.output[0].load(), m.output[1].load()); }; return x;
    }
    // Nothing to see of its own: it says the reduction to a screen reader.
    struct Meter : Component
    {
        std::function<String()> say; std::function<double()> get; Meter() { setTitle ("Gain reduction"); }
        std::unique_ptr<AccessibilityHandler> createAccessibilityHandler() override { auto s = std::make_unique<Spoken>(); s->say = say; s->get = get; s->hi = 60.0; return std::make_unique<AccessibilityHandler> (*this, AccessibilityRole::progressBar, AccessibilityActions(), AccessibilityHandler::Interfaces { std::move (s) }); }
    } meter_;
    device::PressMeter press_; Rectangle<float> figure_, words_;
};

// ---- the end of it: level and limiter ------------------------------------------------------
class OutView : public device::DeviceView
{
public:
    explicit OutView (Desk& d) : DeviceView (context (d)), desk (d), press_ (ctx)
    {
        setTitle ("Output"); skin.print = Colours::white; auto& k = knob (0); k.setTitle ("Output level"); k.setTooltip ("The level of everything, the same as at the top of the window"); const auto s = ctx.params()[0]; k.textFromValueFunction = [s] (double v) { return device::format (s, v); };
        limiter_.setButtonText ("Limiter"); limiter_.setTitle ("Limiter"); limiter_.setTooltip ("Keeps the output below clipping"); limiter_.onClick = [this] { const bool on = limiter_.getToggleState(); desk.change (Desk::kLimiter, [on] (GlobalSettings& g) { g.limiter = on; }); }; addAndMakeVisible (limiter_); valuesChanged();
    }
    void layout() override
    {
        auto a = getLocalBounds().toFloat(); const float h = a.getHeight(), row = jlimit (kDialRow, 116.0f, h * 0.30f); auto foot = a.removeFromBottom (row); knob (0).setBounds (foot.withWidth (jmin (foot.getWidth(), row * 1.05f)).toNearestInt());
        limiter_.setBounds (a.removeFromTop (28.0f).toNearestInt()); a.removeFromTop (8.0f); line_ = a.getHeight() > 30.0f ? a.removeFromTop (30.0f) : Rectangle<float>();
    }
    void paintBody (Graphics&) override {}
    void paintLive (Graphics& g) override { if (! line_.isEmpty()) press_.paintLine (g, line_, light::colour (kHue, 0.86f), desk.now.limiter ? 1.0f : 0.45f); }
    void valuesChanged() override { limiter_.setToggleState (desk.now.limiter, dontSendNotification); }
    bool animate (float dt) override { return press_.step (dt, ctx, desk.now.limiter); }

private:
    static const mr::EffectDef& definition() { static const auto d = made ("utility.master", "Output", { spec ("out", "Level", mr::Unit::decibel, -40.0f, 12.0f, 0.0f) }); return d; }
    static device::Context context (Desk& d)
    {
        device::Context x; x.def = &definition(); auto& rig = d.editor.rig; x.get = [&d] (int) { return d.now.outputGainDb; }; x.set = [&d] (int, float v) { d.change (Desk::kOut, [v] (GlobalSettings& g) { g.outputGainDb = v; }); };
        x.readout = [&rig] (const char* n) { return String (n) == "Gain reduction" ? rig.meters().limiter.load() : std::numeric_limits<float>::quiet_NaN(); }; x.levelOut = [&rig] { return rig.meters().output[0].load(); }; return x;
    }
    Desk& desk; ToggleButton limiter_; device::PressMeter press_; Rectangle<float> line_;
};

// One of the sounds to begin with, as they stand under the name of every effect.
class StartKey : public Button
{
public:
    explicit StartKey (const char* name) : Button (name) { setTitle (name); setMouseClickGrabsKeyboardFocus (false); }
    float lit = 1.0f;
    int wanted (float pad) const { return roundToInt (GlyphArrangement::getStringWidth (theme::strong (12.5f), getName()) + 2.0f * pad); }
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto a = getLocalBounds().toFloat(); const bool here = getToggleState(); if (here || over) theme::fill (g, a, a.getHeight() * 0.5f, Colours::white.withAlpha (here ? lit : down ? 0.22f : 0.13f));
        theme::write (g, getName(), a, here ? theme::strong (12.5f) : theme::font (12.5f), here ? theme::night : theme::ink, Justification::centred); if (hasKeyboardFocus (true)) theme::ring (g, a.reduced (0.75f), a.getHeight() * 0.5f, theme::ink);
    }
};
} // namespace

// ==== the page ==============================================================================
struct MasterPanel::Impl
{
    Impl (MasterPanel& p, RigEditor& e) : page (p), desk (e), eq (desk), comp (desk), out (desk) {}
    MasterPanel& page; Desk desk; EqView eq; CompView comp; OutView out; ToggleButton eqOn, compOn, preOn; std::array<std::unique_ptr<ParamControl>, 4> pre;      // the preamplifier: its kind, how hard it is driven, dark or bright, how loud it leaves
    Rectangle<float> preHead; bool told = true; std::vector<std::unique_ptr<StartKey>> starts;
    Rectangle<float> head, eqHead, compHead, outHead; Point<float> light; bool placed = false; double last = 0.0; uint32 keepAt = 0;
};

MasterPanel::MasterPanel (RigEditor& e)
{
    impl_ = std::make_unique<Impl> (*this, e); auto& m = *impl_; setTitle ("Master"); setDescription ("Preamp, equalizer, compressor and limiter of the whole output. They stay the same when you change presets"); setFocusContainerType (FocusContainerType::focusContainer);
    m.eqOn.setTitle ("Equalizer"); m.compOn.setTitle ("Compressor"); m.eqOn.setTooltip ("Equalizer on or off"); m.compOn.setTooltip ("Compressor on or off");
    m.eqOn.onClick = [&m] { const bool on = m.eqOn.getToggleState(); m.desk.change (Desk::kSwitchEq, [on] (GlobalSettings& g) { for (auto& b : g.mainEq) b.on = on; }); };
    m.compOn.onClick = [&m] { const bool on = m.compOn.getToggleState(); m.desk.change (Desk::kSwitchComp, [on] (GlobalSettings& g) { g.mainComp.on = on; }); };
    // The preamplifier stands in the first line, as it is the first in the way of the sound. Turned, it is switched on.
    m.preOn.setTitle ("Preamp"); m.preOn.setTooltip ("Studio preamplifier in front of the equalizer, on or off"); m.preOn.onClick = [&m] { const bool on = m.preOn.getToggleState(); m.desk.change (Desk::kSwitchPre, [on] (GlobalSettings& g) { g.mainPre.on = on; }); }; addAndMakeVisible (m.preOn);
    {
        auto kind = spec ("type", "Type", mr::Unit::choice, 0.0f, 2.0f, 0.0f); kind.choices = { "Console", "Tube", "Tape" }; const mr::ParamSpec all[4] { kind, spec ("drive", "Drive", mr::Unit::none, 0.0f, 10.0f, 3.0f), spec ("tone", "Tone", mr::Unit::none, -5.0f, 5.0f, 0.0f), spec ("level", "Level", mr::Unit::decibel, -12.0f, 12.0f, 0.0f) };
        for (int i = 0; i < 4; ++i) { auto& p = m.pre[(size_t) i]; p = std::make_unique<ParamControl> (all[i], [&m, i] (float v) { m.desk.change (i == 0 ? Desk::kPreType : Desk::kPre + i, [i, v] (GlobalSettings& g) { auto& c = g.mainPre; if (i == 0) c.type = roundToInt (v); else *(i == 1 ? &c.drive : i == 2 ? &c.tone : &c.levelDb) = v; c.on = true; }); }); p->setFoot(); p->setHue (light::colour (kHue, 0.86f)); addAndMakeVisible (*p); }
    }
    // In the order in which it is read and the sound goes.
    addAndMakeVisible (m.eqOn); for (int i = 0; i < kStarts; ++i) { m.starts.push_back (std::make_unique<StartKey> (i == glue ? "Glue" : kBegin[i].name)); auto& k = *m.starts.back(); k.setTooltip (i == glue ? "Holds everything together, gently" : kBegin[i].use); k.onClick = [this, i] { begin ((Start) i); }; if (i == glue) { addAndMakeVisible (m.eq); addAndMakeVisible (m.compOn); } addAndMakeVisible (k); }
    addAndMakeVisible (m.comp); addAndMakeVisible (m.out); { int order = 0; for (auto* c : getChildren()) c->setExplicitFocusOrder (++order); } addMouseListener (this, true);
    m.desk.changed = [this, &m] { sync(); m.keepAt = Time::getMillisecondCounter() + 700; m.desk.editor.masterChanged(); }; sync();
}
MasterPanel::~MasterPanel() = default;

bool MasterPanel::works (const GlobalSettings& g) { return g.mainPre.on || g.mainComp.on || anyBand (g); }
bool MasterPanel::canUndo (bool again) const { return impl_->desk.canUndo (again); }
double MasterPanel::curveAt (double hz) const { return impl_->eq.curveAt (hz); }
void MasterPanel::mouseDown (const MouseEvent&) { impl_->desk.grip (true); }
void MasterPanel::mouseUp (const MouseEvent&) { impl_->desk.grip (false); }
void MasterPanel::undo (bool again) { impl_->desk.undo (again); }
void MasterPanel::leave() { auto& m = *impl_; if (m.keepAt != 0) { m.keepAt = 0; if (standaloneApp().save) standaloneApp().save(); } }

void MasterPanel::begin (Start s)
{
    auto& m = *impl_; const auto name = m.starts[(size_t) s]->getName(); const bool here = s == glue ? glued (m.desk.now.mainComp) && m.desk.now.mainComp.on : matches (m.desk.now, kBegin[s]) && (s == flat || anyBand (m.desk.now)); if (here) return;
    m.desk.change (Desk::kStart, [s] (GlobalSettings& g) { if (s == glue) g.mainComp = kGlue; else put (g, kBegin[s]); }); m.desk.editor.message (name, "Undo", [this] { if (canUndo (false)) undo (false); });
}

const char* const kStays = "Stays the same when you change presets";
static float headWords() { return GlyphArrangement::getStringWidth (theme::strong (20.0f), "Master") + 14.0f + GlyphArrangement::getStringWidth (theme::caption(), kStays); }
Rectangle<int> MasterPanel::spare() { return impl_->head.withTrimmedLeft (headWords() + 24.0f).withRight (impl_->preHead.getX() - 60.0f).expanded (0.0f, 4.0f).toNearestInt(); }

void MasterPanel::sync()
{
    auto& m = *impl_; m.desk.read(); const auto& g = m.desk.now; const bool eq = anyBand (g); m.eqOn.setToggleState (eq, dontSendNotification); m.compOn.setToggleState (g.mainComp.on, dontSendNotification); m.preOn.setToggleState (g.mainPre.on, dontSendNotification);
    { const auto& c = g.mainPre; const float v[4] { (float) c.type, c.drive, c.tone, c.levelDb }; for (size_t i = 0; i < 4; ++i) { m.pre[i]->set (v[i]); m.pre[i]->setAlpha (c.on ? 1.0f : 0.6f); } }
    for (int i = 0; i < kStarts; ++i) { auto& k = *m.starts[(size_t) i]; k.lit = (i == glue ? g.mainComp.on : eq || i == flat) ? 1.0f : 0.45f; k.setToggleState (i == glue ? glued (g.mainComp) : matches (g, kBegin[i]), dontSendNotification); k.repaint(); }
    m.eq.refresh(); m.comp.refresh(); m.out.refresh();
}

void MasterPanel::tick()
{
    auto& m = *impl_; const double now = Time::getMillisecondCounterHiRes(); const float dt = (float) jlimit (0.0, 0.05, (now - m.last) / 1000.0); m.last = now;
    if (m.desk.read()) sync();                                                                          // the slider at the top, the settings, the host
    m.eq.tick (dt); m.comp.tick (dt); m.out.tick (dt);
    const auto to = m.eq.lightAt() + m.eq.getPosition().toFloat(); if (! m.placed || light::calm) { if (m.light != to) { m.light = to; repaint(); } m.placed = true; } else if (m.light.getDistanceFrom (to) > 0.5f) { m.light += (to - m.light) * (1.0f - std::exp (-dt * 12.0f)); repaint(); }
    if (m.keepAt != 0 && Time::getMillisecondCounter() > m.keepAt) leave();
}

void MasterPanel::resized()
{
    auto& m = *impl_; auto a = beyond.subtractedFrom (getLocalBounds()).reduced (theme::pad); if (a.getWidth() < 100 || a.getHeight() < 60) return; const bool low = a.getHeight() < 330;
    m.head = a.removeFromTop (36).toFloat(); a.removeFromTop (low ? 4 : 14);
    {
        // From the right: level, tone, drive, kind, its name and its switch. The words beside "Master" go when there is no room for both.
        auto line = m.head.toNearestInt(); for (int i = 4; --i >= 0;) { auto& p = *m.pre[(size_t) i]; p.setBounds (line.removeFromRight (i == 0 ? 132 : 100)); line.removeFromRight (i == 0 ? 14 : 6); }
        const int name = roundToInt (GlyphArrangement::getStringWidth (theme::heading(), "Preamp")) + 6; m.preHead = line.removeFromRight (name).toFloat(); line.removeFromRight (8); m.preOn.setBounds (line.removeFromRight (42).withSizeKeepingCentre (42, theme::controlSmall)); m.told = (float) line.getRight() > m.head.getX() + headWords() + 10.0f;
    }
    const int gap = low ? 28 : 40, w = a.getWidth(), last = jlimit (132, 176, w / 9), rest = w - last - 2 * gap; int second = jmax (348, rest * 42 / 100); if (rest - second < 390) second = 222; second = jmin (second, 640);
    auto third = a.removeFromRight (last); a.removeFromRight (gap); auto middle = a.removeFromRight (second); a.removeFromRight (gap);
    const auto top = [low] (Rectangle<int>& r) { const auto t = r.removeFromTop (theme::controlSmall); r.removeFromTop (low ? 6 : 14); return t; }; auto eq = top (a), comp = top (middle); m.outHead = top (third).toFloat();
    m.eq.setBounds (a); m.comp.setBounds (middle); m.out.setBounds (third);
    m.eqOn.setBounds (eq.removeFromLeft (42)); eq.removeFromLeft (8); m.eqHead = eq.toFloat(); m.compOn.setBounds (comp.removeFromLeft (42)); comp.removeFromLeft (8); m.compHead = comp.toFloat();
    // The starting points stand at the right of the line, closer together where there is little room.
    const float word = GlyphArrangement::getStringWidth (theme::heading(), "Equalizer") + 12.0f; float pad = 12.0f; for (; pad > 5.0f; pad -= 1.0f) { int all = 0; for (int i = 0; i < glue; ++i) all += m.starts[(size_t) i]->wanted (pad) + 2; if ((float) all <= (float) eq.getWidth() - word) break; }
    for (int i = glue; --i >= 0;) { auto& k = *m.starts[(size_t) i]; k.setBounds (eq.removeFromRight (k.wanted (pad))); eq.removeFromRight (2); } m.starts[glue]->setBounds (comp.removeFromRight (m.starts[glue]->wanted (12.0f))); m.placed = false;
}

void MasterPanel::paint (Graphics& g)
{
    auto& m = *impl_; const bool eq = anyBand (m.desk.now);
    device::shine (g, m.placed ? m.light : m.eq.lightAt() + m.eq.getPosition().toFloat(), m.eq.lightSize() * 1.35f, kHue, device::Reaction(), 0.36f, eq ? 1.0f : 0.4f);
    const auto big = theme::strong (20.0f); theme::write (g, "Master", m.head, big, theme::ink); theme::write (g, "Preamp", m.preHead, theme::heading(), theme::ink.withMultipliedAlpha (m.desk.now.mainPre.on ? 1.0f : 0.7f)); if (m.told) theme::write (g, kStays, m.head.withTrimmedLeft (GlyphArrangement::getStringWidth (big, "Master") + 14.0f).withTrimmedTop (4.0f), theme::caption(), theme::faint);
    theme::write (g, "Equalizer", m.eqHead, theme::heading(), theme::ink.withMultipliedAlpha (eq ? 1.0f : 0.7f)); theme::write (g, "Compressor", m.compHead, theme::heading(), theme::ink.withMultipliedAlpha (m.desk.now.mainComp.on ? 1.0f : 0.7f)); theme::write (g, "Output", m.outHead, theme::heading(), theme::ink);
}
