#include "MicStage.h"

#include "../../dsp/effects/cab/CabBlock.h"

using namespace juce;

namespace device
{
StringArray wordsFor (const std::vector<float>& a, const std::vector<float>& b, float distance, bool roomHeard)
{
    StringArray w; if (a.size() != b.size() || a.size() < 32) return w;
    const auto change = [&] (float lo, float hi) { float sum = 0.0f; int n = 0; for (size_t i = 0; i < a.size(); ++i) { const float hz = 30.0f * std::pow (16000.0f / 30.0f, (float) i / (float) (a.size() - 1)); if (hz >= lo && hz <= hi) { sum += b[i] - a[i]; ++n; } } return n > 0 ? 24.0f * sum / (float) n : 0.0f; };
    const float middle = change (300.0f, 1200.0f), high = change (2000.0f, 6000.0f) - middle, low = change (60.0f, 180.0f) - middle;
    if (high > 0.9f) w.add ("brighter"); else if (high < -0.9f) w.add ("darker"); if (low > 0.9f) w.add ("fuller"); else if (low < -0.9f) w.add ("leaner");
    if (roomHeard && distance > 1.3f) w.add ("more room"); else if (roomHeard && distance < 0.77f) w.add ("less room"); return w;
}

CabinetFront::CabinetFront (const mr::cab::Source& s)
{
    const auto& b = s.box; const auto m = [] (double mm) { return (float) (mm / 1000.0); }; width = m (b.width); height = m (b.height); depth = m (b.depth); frame = m (b.frame); chassis = m (b.chassis); cone = (float) s.radius; grille = (float) b.grille; open = b.box == mr::cab::Box::open ? (float) b.openness : 0.0f;
    oval = String (b.id).endsWith ("609"); folded = b.box == mr::cab::Box::folded; vented = b.box == mr::cab::Box::vented; rear = b.rearPort; angled = b.angledFront; constexpr float wood = 0.018f; const int each = jmax (1, b.rows / b.sections);
    const float wi = width - 2.0f * wood, hi = height - 2.0f * wood - chassis, tall = (hi - (float) (b.sections - 1) * wood) / (float) b.sections, across = jmin (wi / (float) b.columns, 1.15f * frame), up = jmin (tall / (float) each, 1.15f * frame);
    for (int j = 0; j < b.rows; ++j) for (int i = 0; i < b.columns; ++i) { const int chamber = j / each, row = j % each; cones.push_back ({ { width * 0.5f + ((float) i - 0.5f * (float) (b.columns - 1)) * across, wood + chassis + (float) chamber * (tall + wood) + tall * 0.5f + ((float) row - 0.5f * (float) (each - 1)) * up }, (i + j) % 2 == 1 && b.otherDriver[0] != 0 }); }
    // The distance of the horn from the first loudspeaker is known, its direction is not: between the loudspeakers, or in the upper corner.
    if (b.hornFrom > 0.0) { const auto c = cones.front().at; const float far = (float) b.hornAt; Point<float> p; if (b.columns > 1 && b.rows > 1) p = { width * 0.5f, c.y + up * 0.5f }; else if (b.columns > 1) p = { width * 0.5f, jmax (0.05f, c.y - std::sqrt (jmax (0.0f, far * far - across * across * 0.25f))) }; else if (b.rows > 1) p = { jmin (width - 0.06f, c.x + std::sqrt (jmax (0.0f, far * far - up * up * 0.25f))), c.y + up * 0.5f }; else p = c + Point<float> (0.72f, -0.70f) * far; const float size = b.columns > 1 && b.rows > 1 ? 0.074f : b.columns > 1 ? 0.10f : 0.085f; horn = Rectangle<float> (size, size).withCentre ({ jlimit (size * 0.5f + 0.02f, width - size * 0.5f - 0.02f, p.x), jlimit (size * 0.5f + 0.02f, height - size * 0.5f - 0.02f, p.y) }); }
    if (vented && ! rear)
    {
        float low = 0.0f; for (const auto& c : cones) low = jmax (low, c.at.y + frame * 0.5f); const float left = height - wood - low;
        if (left > 0.045f) ports.push_back (Rectangle<float> (width * 0.62f, jmin (0.055f, left * 0.62f)).withCentre ({ width * 0.5f, low + left * 0.52f }));
        else for (float r = 0.034f; r >= 0.012f; r -= 0.002f)
        {
            const Point<float> p (wood + 0.012f + r, height - wood - 0.012f - r); if (std::any_of (cones.begin(), cones.end(), [&] (const Cone& c) { return c.at.getDistanceFrom (p) < frame * 0.5f + r + 0.004f; })) continue;
            for (const float x : { p.x, width - p.x }) ports.push_back (Rectangle<float> (2.0f * r, 2.0f * r).withCentre ({ x, p.y })); break;
        }
    }
}

namespace
{
namespace cabs = mr::cab;
using Front = CabinetFront;
enum class Shape { barrel, drum, ribbon, condenser, pencil };
Shape shapeOf (int microphone)
{
    const auto all = cabs::microphones(); if (! isPositiveAndBelow (microphone, (int) all.size())) return Shape::barrel; const auto& m = all[(size_t) microphone]; const String key (m.key);
    if (m.ribbon > 0.0) return Shape::ribbon; if (key.startsWithChar ('c')) return m.diaphragm > 20.0 ? Shape::condenser : Shape::pencil; if (key == "flat") return Shape::pencil;
    for (const char* k : { "m7", "m20", "m30", "m40", "m52", "m112", "m12", "m12e", "m6" }) if (key == k) return Shape::drum; return Shape::barrel;
}
bool fromTheSide (Shape s) { return s == Shape::ribbon || s == Shape::condenser; }     // these hear what is beside them and stand upright
float lengthOf (Shape s) { return s == Shape::drum ? 0.135f : s == Shape::pencil ? 0.140f : fromTheSide (s) ? 0.056f : 0.157f; }      // metres it takes behind the point where it hears

// The sign of a microphone in millimetres: the point where it hears is 0, 0 and it looks to the left. holes: what is cut out of it.
void sign (Shape s, Path& body, Path& holes)
{
    const auto cut = [&] (float x, float y, float w, float h, float r = 1.0f) { holes.addRoundedRectangle (x, y, w, h, r); };
    switch (s)
    {
        case Shape::barrel:
            body.addRoundedRectangle (0.0f, -16.5f, 45.0f, 33.0f, 9.0f); body.startNewSubPath (40.0f, -14.5f); body.lineTo (66.0f, -11.5f); body.lineTo (66.0f, 11.5f); body.lineTo (40.0f, 14.5f); body.closeSubPath(); body.addRoundedRectangle (60.0f, -11.5f, 97.0f, 23.0f, 3.5f);
            cut (14.0f, -20.0f, 2.6f, 40.0f, 0.0f); for (int i = 0; i < 4; ++i) cut (21.0f + 5.0f * (float) i, -10.0f, 2.4f, 20.0f); cut (134.0f, -20.0f, 2.4f, 40.0f, 0.0f); break;
        case Shape::drum:
            body.addRoundedRectangle (0.0f, -30.0f, 92.0f, 60.0f, 23.0f); body.addRoundedRectangle (84.0f, -11.5f, 51.0f, 23.0f, 3.5f); cut (30.0f, -34.0f, 3.0f, 68.0f, 0.0f); for (int i = 0; i < 3; ++i) cut (9.0f + 6.5f * (float) i, -17.0f, 2.6f, 34.0f); cut (112.0f, -20.0f, 2.4f, 40.0f, 0.0f); break;
        case Shape::ribbon:      // upright, with the strip in its window
            body.addRoundedRectangle (0.0f, -33.0f, 27.0f, 154.0f, 9.0f); cut (6.5f, -24.0f, 14.0f, 48.0f, 4.0f); cut (-2.0f, 36.0f, 32.0f, 2.6f, 0.0f); cut (-2.0f, 106.0f, 32.0f, 2.4f, 0.0f); break;
        case Shape::condenser:   // upright, with the round capsule behind its basket
            body.startNewSubPath (6.0f, -42.0f); body.quadraticTo (28.0f, -52.0f, 50.0f, -42.0f); body.quadraticTo (56.0f, -38.0f, 56.0f, -30.0f); body.lineTo (56.0f, 30.0f); body.lineTo (52.0f, 34.0f); body.lineTo (50.0f, 128.0f); body.quadraticTo (50.0f, 136.0f, 42.0f, 136.0f); body.lineTo (14.0f, 136.0f); body.quadraticTo (6.0f, 136.0f, 6.0f, 128.0f); body.lineTo (4.0f, 34.0f); body.lineTo (0.0f, 30.0f); body.lineTo (0.0f, -30.0f); body.quadraticTo (0.0f, -38.0f, 6.0f, -42.0f); body.closeSubPath();
            holes.addEllipse (11.0f, -24.0f, 34.0f, 34.0f); cut (-2.0f, 31.0f, 60.0f, 3.0f, 0.0f); break;
        case Shape::pencil:
            body.addRoundedRectangle (0.0f, -11.0f, 140.0f, 22.0f, 5.0f); cut (18.0f, -14.0f, 2.4f, 28.0f, 0.0f); for (int i = 0; i < 2; ++i) cut (6.0f + 5.0f * (float) i, -7.0f, 2.2f, 14.0f); cut (118.0f, -14.0f, 2.4f, 28.0f, 0.0f); break;
    }
}

class MicStage : public Stage
{
public:
    explicit MicStage (DeviceView& o) : Stage (o), hue_ (Reaction::readsOf (o.ctx.info()).hue)
    {
        setTitle ("Microphones"); tip_ = "Pull a microphone across the loudspeaker or away from it, and turn it at its handle. Wheel: distance. Double-click: back. Shift: fine"; const auto find = [&] (const char* id) { const auto& p = o_.ctx.params(); for (size_t i = 0; i < p.size(); ++i) if (p[i].id == id) return (int) i; return -1; };
        mics_[0].kind = find ("mic"); mics_[0].position = find ("position"); mics_[0].distance = find ("distance"); mics_[0].angle = find ("angle"); mics_[1].kind = find ("mic2"); mics_[1].position = find ("position2"); mics_[1].distance = find ("distance2"); mics_[1].angle = find ("angle2"); mics_[1].up = true;
        speaker_ = find ("speaker"); blend_ = find ("blend"); reflections_ = find ("reflections"); room_ = find ("room"); copy_ = o_.ctx.def->create(); block_ = dynamic_cast<const cabs::CabBlock*> (copy_.get());
        for (int i = 0; i < 2; ++i)
        {
            auto& m = mics_[(size_t) i]; m.owner = &o_; m.setTitle (i == 0 ? "Microphone" : "Second microphone"); m.setHelpText ("Left and right: nearer or farther. Up and down: across the loudspeaker. Page up and page down: turn. Home: back to where it starts."); m.leads = [&m] { return m.distance; };
            m.says = [this, &m] { return says (m); }; m.onKey = [this, i] (const KeyPress& k) { return key (i, k); }; m.onFocus = [this, i] { chosen_ = i; }; m.setExplicitFocusOrder (i + 1); addAndMakeVisible (m);
        }
        follow (true);
    }
    bool ready() const { return block_ != nullptr && ! front_.cones.empty(); }
    Glow glow() const override { const float r = jmax (80.0f, (side_.getRight() - grille_) * 1.02f); return { { grille_ + r * 0.50f, axis_ }, r, 0.42f }; }

    void resized() override
    {
        auto a = getLocalBounds().toFloat(); const float h = a.getHeight(); head_ = a.removeFromTop (jlimit (34.0f, 56.0f, h * 0.125f)); a.removeFromTop (jlimit (6.0f, 18.0f, h * 0.03f)); foot_ = a.removeFromBottom (34.0f); a.removeFromBottom (jlimit (2.0f, 8.0f, h * 0.015f));
        whole_ = a.removeFromLeft (a.getWidth() * (a.getWidth() < 500.0f ? 0.30f : 0.335f)); a.removeFromLeft (jlimit (10.0f, 32.0f, a.getWidth() * 0.045f)); side_ = a; measure();
    }

    bool advance (float dt, const Reaction& r) override
    {
        const auto near = [dt] (float& v, float to, float speed) { if (std::abs (to - v) < 0.0006f) { const bool was = v != to; v = to; return was; } v += (to - v) * (1.0f - std::exp (-dt * speed)); return true; };
        bool moves = follow (false); if (! held_ && o_.touched >= 0) for (int i = 0; i < 2; ++i) for (const int p : { mics_[(size_t) i].position, mics_[(size_t) i].distance, mics_[(size_t) i].angle }) if (p == o_.touched) chosen_ = i;
        const float share = heard (1); for (int i = 0; i < 2; ++i)
        {
            auto& m = mics_[(size_t) i]; const auto& s = scene_.part[(size_t) (i * 2)]; const float speed = held_ && i == chosen_ ? 1000.0f : 16.0f; moves = near (m.across, (float) s.position, speed) || moves; moves = near (m.away, away ((float) s.distance * 100.0f), speed) || moves; moves = near (m.turned, (float) s.angle, speed) || moves;
            moves = near (m.there, i == 0 || scene_.second ? 1.0f : 0.0f, 14.0f) || moves; moves = near (m.lift, (held_ ? chosen_ : over_) == i && ! turning_ ? 1.0f : 0.0f, 20.0f) || moves; moves = near (m.grip, i == chosen_ && (turning_ || overHandle_) ? 1.0f : 0.0f, 20.0f) || moves; moves = near (m.share, i == 0 ? (scene_.second ? jmin (1.0f, 2.0f * (1.0f - share)) : 1.0f) : jmin (1.0f, 2.0f * share), 14.0f) || moves;
        }
        for (size_t c = 0; c < heard_.size(); ++c) moves = near (heard_[c], isHeard ((int) c) ? 1.0f : 0.0f, 14.0f) || moves; moves = near (push_, jlimit (0.0f, 1.0f, r.level), 60.0f) || moves;
        // What has become of the sound since it was taken hold of.
        if (o_.ctx.picture) { std::vector<float> dry; if (o_.ctx.picture (response_, dry) == Context::Picture::response && since_ >= 0.0f) { if (before_.empty()) before_ = response_; const auto w = wordsFor (before_, response_, from_ > 0.0f ? now (mics_[(size_t) chosen_].distance) / from_ : 1.0f, roomHeard()).joinIntoString (", "); if (w != change_) { change_ = w; moves = true; } } }
        if (! held_ && since_ > 0.0f) { since_ -= dt; if (since_ < 0.5f) moves = true; if (since_ <= 0.0f) since_ = -1.0f; } if (saidFor_ > 0.0f && (saidFor_ -= dt) <= 0.0f) { said_ = {}; moves = true; }
        if (moves) place(); return moves;
    }

    void paint (Graphics& g) override
    {
        const float lit = 0.45f + 0.55f * o_.glow(); const auto pale = light::colour (hue_, 0.86f); paintSide (g, lit, pale); paintFront (g, lit, pale); paintScales (g, lit, pale);
        for (const int i : { 1 - chosen_, chosen_ }) if (mics_[(size_t) i].there > 0.02f) paintMic (g, i, lit, pale); paintHead (g, lit); paintChange (g, lit);
    }

    // ---- the hand
    void mouseMove (const MouseEvent& e) override
    {
        const bool handle = onHandle (e.position); const int i = handle ? chosen_ : micAt (e.position), c = i < 0 ? coneAt (e.position) : -1; if (i != over_ || handle != overHandle_ || c != overCone_) { over_ = i; overHandle_ = handle; overCone_ = c; repaint(); }
        setMouseCursor (handle ? MouseCursor::PointingHandCursor : i >= 0 && movable() ? (whole_.contains (e.position) ? MouseCursor::UpDownResizeCursor : MouseCursor::UpDownLeftRightResizeCursor) : c >= 0 && speaker_ >= 0 && ! only (c) ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    }
    void mouseExit (const MouseEvent&) override { over_ = -1; overHandle_ = false; overCone_ = -1; repaint(); }
    void mouseDown (const MouseEvent& e) override
    {
        taken_ = -1; turning_ = false; if (onHandle (e.position)) { taken_ = chosen_; turning_ = true; } else taken_ = micAt (e.position);
        if (taken_ < 0) { if (const int c = coneAt (e.position); c >= 0 && ! e.mods.isPopupMenu()) listen (c); return; } chosen_ = taken_; auto& m = mics_[(size_t) taken_];
        if (e.mods.isPopupMenu()) { if (o_.ctx.menu && m.position >= 0) o_.ctx.menu (turning_ ? m.angle : side_.contains (e.position) ? m.distance : m.position); taken_ = -1; turning_ = false; return; }
        if (! movable()) { say ("This sound has its places built in"); taken_ = -1; turning_ = false; return; }
        moved_ = false; last_ = e.position; gone_ = {}; inFront_ = whole_.expanded (4.0f).contains (e.position); at_ = { part (m.distance), now (m.position) }; angle_ = now (m.angle); grab_ = angleOf (m, e.position); o_.touched = turning_ ? m.angle : inFront_ ? m.position : m.distance; m.grabKeyboardFocus(); repaint();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (taken_ < 0) return; auto& m = mics_[(size_t) taken_]; if (! moved_) { if (e.position.getDistanceFrom (last_) < 3.0f) return; moved_ = true; start (m); }
        const float fine = e.mods.isShiftDown() ? 0.1f : 1.0f; if (turning_) { angle_ += (angleOf (m, e.position) - grab_) * fine; grab_ = angleOf (m, e.position); put (m.angle, angle_); repaint(); return; }
        gone_ += (e.position - last_) * fine; last_ = e.position; const float scale = inFront_ ? small_ : large_, across = at_.y + gone_.y * (m.up ? -1.0f : 1.0f) / (scale * front_.cone) * 10.0f; if (! inFront_) put (m.distance, valueAt (spec (m.distance), jlimit (0.0f, 1.0f, at_.x + gone_.x / travel_))); put (m.position, across); repaint();
    }
    void mouseUp (const MouseEvent& e) override { taken_ = -1; turning_ = false; if (since_ >= 0.0f) since_ = 2.6f; letGo(); o_.touched = -1; mouseMove (e); repaint(); }
    void mouseDoubleClick (const MouseEvent& e) override { if (! movable()) return; if (onHandle (e.position)) { home (mics_[(size_t) chosen_].angle); o_.touched = -1; } else if (const int i = micAt (e.position); i >= 0) back (i); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        const bool handle = onHandle (e.position); const int i = handle ? chosen_ : micAt (e.position); if (i < 0 || ! movable() || w.deltaY == 0.0f) return; chosen_ = i; auto& m = mics_[(size_t) i]; const float by = (w.deltaY > 0.0f ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 0.2f : 1.0f); start (m, false);
        if (handle) put (m.angle, now (m.angle) + 2.0f * by); else nudge (m.distance, 0.02f * by); if (! held_) { o_.touched = -1; since_ = 2.6f; } repaint();
    }

private:
    struct Mic : Grip { int kind = -1, position = -1, distance = -1, angle = -1; bool up = false; float across = 0, away = 0, turned = 0, there = 0, lift = 0, grip = 0, share = 1; };

    // ---- what there is
    bool movable() const { return mics_[0].position >= 0; }
    bool follow (bool first)
    {
        const auto& p = o_.ctx.params(); bool changed = first; values_.resize (p.size(), 0.0f); for (size_t i = 0; i < p.size(); ++i) if (const float v = o_.ctx.get ((int) i); first || v != values_[i]) { values_[i] = v; if (copy_ != nullptr) copy_->setParameter ((int) i, v); changed = true; }
        if (! changed || block_ == nullptr) return false; scene_ = block_->scene(); const auto& s = block_->driverOf (scene_.part[0]); const std::string id = s.box.id; if (id == box_ && ! front_.cones.empty()) return true; box_ = id; const bool folded = s.isPoint; if (folded) { front_ = {}; return true; } front_ = Front (s); heard_.assign (front_.cones.size(), 0.0f); if (first) for (size_t c = 0; c < heard_.size(); ++c) heard_[c] = isHeard ((int) c) ? 1.0f : 0.0f; measure(); return true;
    }
    // Which loudspeakers the microphone stands before. Both types at once: it hears one of each.
    bool other() const { const auto& s = block_->driverOf (scene_.part[0]); return scene_.drivers < 2 && s.box.otherDriver[0] != 0 && s.unit.key == std::string (s.box.otherDriver); }
    int coneFor (bool second) const { for (size_t c = 0; c < front_.cones.size(); ++c) if (front_.cones[c].other == second) return (int) c; return 0; }
    int main() const { return coneFor (other()); }
    bool isHeard (int c) const { return c == main() || (scene_.drivers == 2 && c == coneFor (true)); }
    bool only (int c) const { return scene_.drivers < 2 && front_.cones[(size_t) c].other == other(); }
    float heard (int i) const { return i == 0 ? 1.0f - (float) scene_.blend : (float) scene_.blend; }
    bool roomHeard() const { return now (reflections_) > 1.0f || now (room_) > 1.0f; }
    int kindOf (int i) const { return scene_.part[(size_t) (i * 2)].microphone; }

    // ---- changing
    void start (Mic& m, bool holds = true) { if (holds) hold(); if (since_ < 0.0f || holds) { before_ = response_; from_ = now (m.distance); change_ = {}; } since_ = 2.6f; }
    void nudge (int p, float by) { put (p, valueAt (spec (p), jlimit (0.0f, 1.0f, part (p) + by))); }
    void back (int i) { auto& m = mics_[(size_t) i]; const bool mine = ! held_; if (mine) start (m); for (const int p : { m.position, m.distance, m.angle }) home (p); if (mine) letGo(); chosen_ = i; repaint(); }
    void say (const String& s) { said_ = s; saidFor_ = 3.5f; repaint(); }
    void listen (int c)
    {
        if (speaker_ >= 0) { if (only (c)) return; put (speaker_, front_.cones[(size_t) c].other ? 1.0f : 0.0f); say (text (spec (speaker_).choices[front_.cones[(size_t) c].other ? 1 : 0])); return; }
        if (c != main()) say (front_.cones.size() == 2 ? "Both loudspeakers are the same" : "All " + String (front_.cones.size()) + " loudspeakers are the same");
    }
    bool key (int i, const KeyPress& k)
    {
        if (! movable() || k.getModifiers().isAltDown() || k.getModifiers().isCommandDown()) return false; auto& m = mics_[(size_t) i]; const float fine = k.getModifiers().isShiftDown() ? 0.2f : 1.0f; const auto is = [&] (int c) { return k.isKeyCode (c); }; chosen_ = i; if (i == 1 && ! scene_.second) return false; start (m, false);
        if (is (KeyPress::leftKey)) nudge (m.distance, -0.02f * fine); else if (is (KeyPress::rightKey)) nudge (m.distance, 0.02f * fine); else if (is (KeyPress::upKey)) put (m.position, now (m.position) + (m.up ? 0.2f : -0.2f) * fine); else if (is (KeyPress::downKey)) put (m.position, now (m.position) - (m.up ? 0.2f : -0.2f) * fine);
        else if (is (KeyPress::pageUpKey)) put (m.angle, now (m.angle) + 5.0f * fine); else if (is (KeyPress::pageDownKey)) put (m.angle, now (m.angle) - 5.0f * fine); else if (is (KeyPress::homeKey) || is (KeyPress::deleteKey) || is (KeyPress::backspaceKey)) back (i); else return false; if (! held_) o_.touched = -1; repaint(); return true;
    }

    // ---- where it is
    float away (float cm) const { const int p = mics_[0].distance; if (p >= 0) return partOf (spec (p), cm); return std::pow (jlimit (0.0f, 1.0f, (cm - 1.0f) / 59.0f), 0.4f); }
    void measure()
    {
        if (side_.isEmpty() || front_.cones.empty()) return; small_ = jmin (whole_.getWidth() / front_.width, whole_.getHeight() / front_.height); box_front_ = Rectangle<float> (front_.width * small_, front_.height * small_).withCentre (whole_.getCentre());
        large_ = jmin (0.56f * side_.getHeight() / front_.frame, side_.getWidth() * 0.27f / 0.157f); axis_ = side_.getCentreY(); grille_ = side_.getX() + jmin (side_.getWidth() * (side_.getWidth() < 330.0f ? 0.25f : 0.31f), front_.depth * large_ + 4.0f); travel_ = side_.getRight() - grille_ - 8.0f - 0.157f * large_ - 28.0f; place();
    }
    Point<float> capsule (const Mic& m) const { return { grille_ + 8.0f + m.away * travel_, axis_ + (m.up ? -1.0f : 1.0f) * m.across * front_.cone * large_ }; }
    AffineTransform stands (const Mic& m, Shape s) const { const float k = large_ * (fromTheSide (s) ? 0.80f : 1.0f) / 1000.0f; const auto c = capsule (m); return AffineTransform::scale (k, m.up ? -k : k).followedBy (AffineTransform::rotation (m.up ? m.turned : -m.turned)).translated (c.x, c.y); }
    float ring (const Mic& m) const { const auto s = shapeOf (kindOf (&m == &mics_[1] ? 1 : 0)); return lengthOf (s) * large_ + 17.0f; }
    Point<float> handle (const Mic& m) const { const float a = m.up ? m.turned : -m.turned; return capsule (m) + Point<float> (std::cos (a), std::sin (a)) * ring (m); }
    float angleOf (const Mic& m, Point<float> p) const { const auto d = p - capsule (m); return radiansToDegrees (std::atan2 (m.up ? d.y : -d.y, d.x)); }
    Point<float> inFront (Point<float> metres) const { return box_front_.getPosition() + metres * small_; }
    Point<float> spotInFront (const Mic& m, int c) const { return inFront (front_.cones[(size_t) c].at) + Point<float> (0.0f, (m.up ? -1.0f : 1.0f) * m.across * front_.cone * small_); }

    // ---- finding
    void place() { for (auto& m : mics_) { const auto c = capsule (m); m.setBounds (Rectangle<float> (48.0f, 48.0f).withCentre (c + Point<float> (18.0f, 0.0f)).getSmallestIntegerContainer()); m.setVisible (m.there > 0.5f); } }
    bool onHandle (Point<float> p) const { const auto& m = mics_[(size_t) chosen_]; return movable() && m.there > 0.5f && p.getDistanceFrom (handle (m)) < 15.0f; }
    int micAt (Point<float> p) const
    {
        int best = -1; float d = 1.0e6f; for (int i = 0; i < 2; ++i) { const auto& m = mics_[(size_t) i]; if (m.there < 0.5f) continue; float k = 1.0e6f;
            if (side_.expanded (6.0f, 0.0f).contains (p) && p.x > grille_ - 4.0f) { const auto s = shapeOf (kindOf (i)); const auto c = capsule (m), end = fromTheSide (s) ? c + Point<float> (0.03f * large_, (m.up ? -0.10f : 0.10f) * large_) : c + (handle (m) - c) * 0.8f; k = Line<float> (c, end).findNearestPointTo (p).getDistanceFrom (p); if (k > 34.0f && k < 1.0e5f) k = i == chosen_ ? 900.0f : 1.0e6f; }      // the empty room before the loudspeaker belongs to the chosen one
            else for (size_t c = 0; c < front_.cones.size(); ++c) if (isHeard ((int) c)) { const auto o = inFront (front_.cones[c].at); if (p.getDistanceFrom (o) < front_.frame * 0.5f * small_) k = jmin (k, p.getDistanceFrom (spotInFront (m, (int) c)) + (i == chosen_ ? 0.0f : 4.0f)); }
            if (k < d) { d = k; best = i; } }
        return best;
    }
    int coneAt (Point<float> p) const { for (size_t c = 0; c < front_.cones.size(); ++c) if (p.getDistanceFrom (inFront (front_.cones[c].at)) < front_.frame * 0.5f * small_) return (int) c; return -1; }

    // ---- the cabinet from the front
    void paintFront (Graphics& g, float lit, Colour pale)
    {
        const auto b = box_front_; const float k = small_; const auto white = [&] (float a) { return Colours::white.withAlpha (a * lit); }; theme::fill (g, b, jlimit (5.0f, 14.0f, 0.03f * k), theme::ground); theme::fill (g, b, jlimit (5.0f, 14.0f, 0.03f * k), white (0.13f)); const float edge = 0.018f * k; auto cloth = b.reduced (edge); if (front_.chassis > 0.0f) { cloth.removeFromTop (front_.chassis * k); } theme::fill (g, cloth, jlimit (3.0f, 9.0f, 0.018f * k), Colours::black.withAlpha (0.62f));
        for (const auto& p : front_.ports) { const auto r = Rectangle<float> (p.getWidth() * k, p.getHeight() * k).withCentre (inFront (p.getCentre())); g.setColour (white (0.20f)); g.fillRoundedRectangle (r.expanded (1.5f), r.getHeight() * 0.5f + 1.5f); g.setColour (Colours::black); g.fillRoundedRectangle (r, r.getHeight() * 0.5f); }
        if (front_.folded) { const auto mouth = cloth.reduced (cloth.getWidth() * 0.08f, cloth.getHeight() * 0.04f); theme::fill (g, mouth, 6.0f, Colours::black); for (int i = 1; i < 4; ++i) { g.setColour (white (0.10f)); g.fillRect (mouth.getX() + mouth.getWidth() * (float) i / 4.0f - 0.75f, mouth.getY(), 1.5f, mouth.getHeight()); } }
        for (size_t c = 0; c < front_.cones.size(); ++c)
        {
            const auto o = inFront (front_.cones[c].at); const float on = heard_[c], hover = (int) c == overCone_ && speaker_ >= 0 ? 0.10f : 0.0f; const auto disc = [&] (float metres, Colour col) { const float w = metres * k * (front_.oval ? 1.24f : 1.0f), h = metres * k * (front_.oval ? 0.84f : 1.0f); g.setColour (col); g.fillEllipse (Rectangle<float> (w, h).withCentre (o)); };
            if (! front_.folded) { disc (front_.frame, white (0.17f + hover)); disc (front_.frame * 0.93f, Colours::black); } disc (2.0f * front_.cone, white (0.10f + hover)); disc (2.0f * front_.cone, light::colour (hue_, 0.55f).withAlpha ((0.55f + 0.45f * push_) * on * lit)); if (on > 0.02f && ! front_.oval && ! front_.folded && front_.frame * k > 64.0f) for (int i = 0; i < 48; ++i) { const float t = MathConstants<float>::twoPi * (float) i / 48.0f, r = front_.frame * 0.5f * k; g.setColour (pale.withAlpha ((0.55f + 0.45f * push_) * on * lit)); g.drawLine ({ o.getPointOnCircumference (r * 0.875f, t), o.getPointOnCircumference (r * 0.93f, t) }, 1.3f); }
            disc (front_.frame * 0.28f, Colours::black.withAlpha (0.35f)); disc (front_.frame * 0.25f, white (0.16f + hover).interpolatedWith (pale.withAlpha (lit), on));
        }
        if (! front_.horn.isEmpty()) { const auto r = Rectangle<float> (front_.horn.getWidth() * k, front_.horn.getHeight() * k).withCentre (inFront (front_.horn.getCentre())); theme::fill (g, r.expanded (1.5f), r.getWidth() * 0.22f, Colours::black); theme::fill (g, r, r.getWidth() * 0.2f, white (0.24f)); g.setColour (Colours::black); g.fillRoundedRectangle (r.withSizeKeepingCentre (r.getWidth() * 0.62f, r.getHeight() * 0.26f), 2.0f); }
        // Where the microphone stands: everything on this circle sounds alike.
        for (const int i : { 1 - chosen_, chosen_ }) if (const auto& m = mics_[(size_t) i]; m.there > 0.02f) for (size_t c = 0; c < front_.cones.size(); ++c) if (heard_[c] > 0.02f)
        {
            const auto o = inFront (front_.cones[c].at), p = spotInFront (m, (int) c); const bool here = i == chosen_; const float a = m.there * heard_[c] * lit, r = p.getDistanceFrom (o); if (here && r > 2.0f) { g.setColour (Colours::white.withAlpha (0.42f * a)); g.drawEllipse (Rectangle<float> (2.0f * r, 2.0f * r).withCentre (o), 1.0f); }
            const auto s = shapeOf (kindOf (i)); const float d = (s == Shape::drum ? 0.060f : fromTheSide (s) ? (s == Shape::ribbon ? 0.027f : 0.052f) : 0.030f) * k, w = jmax (9.0f, d) * (1.0f + 0.2f * m.lift); auto body = Rectangle<float> (w, w).withCentre (p); if (fromTheSide (s)) { const float tall = jmax (18.0f, 0.13f * k); body = m.up ? body.withTop (p.y - tall) : body.withHeight (tall); }
            g.setColour (Colours::black.withAlpha (a)); g.fillRoundedRectangle (body.expanded (2.5f), w * 0.5f + 2.5f); g.setColour ((here ? Colours::white : pale).withAlpha (a)); g.fillRoundedRectangle (body, fromTheSide (s) ? w * 0.35f : w * 0.5f); if (w > 11.0f) { g.setColour (Colours::black.withAlpha (0.85f * a)); g.fillEllipse (Rectangle<float> (w * 0.36f, w * 0.36f).withCentre (fromTheSide (s) ? p + Point<float> (0.0f, (m.up ? -1.0f : 1.0f) * w * 0.42f) : p)); }
        }
    }

    // ---- the loudspeaker that is heard, cut open
    void paintSide (Graphics& g, float lit, Colour pale)
    {
        const auto& f = front_; const float k = large_, x0 = grille_, back = side_.getX(); const auto cone = f.cones[(size_t) main()].at; const auto white = [&] (float a) { return Colour::greyLevel (a * lit); };      // solid, so that parts may lie over each other
        Graphics::ScopedSaveState keep (g); g.reduceClipRegion (Rectangle<float> (back - 2.0f, side_.getY(), side_.getWidth() + 4.0f, side_.getHeight()).getSmallestIntegerContainer());
        const float top = axis_ - cone.y * k, bottom = axis_ + (f.height - cone.y) * k, wood = jmax (3.0f, 0.018f * k), face = x0 - jmax (5.0f, f.grille * k), deep = face - back - wood, a = f.cone * k, coil = 0.022f * k, dc = jmin (deep * 0.46f, a * 0.62f), rim = f.frame * 0.5f * k, lean = f.angled && scene_.part[0].angled ? 9.0f * MathConstants<float>::pi / 180.0f : 0.0f; const float push = 2.6f * push_ * o_.glow();
        // The upper half of an angled front leans back: the back stays where it is, and the loudspeaker is turned with the board.
        const float knee = axis_ + (f.height * 0.5f - cone.y) * k; const auto lie = [&] (Point<float> p) { return lean == 0.0f || p.y >= knee ? p : p.translated (-std::tan (lean) * (knee - p.y) * jlimit (0.0f, 1.0f, (p.x - back) / jmax (1.0f, x0 - back)), 0.0f); };
        const auto bend = [&] (Path& p) { if (lean == 0.0f) return; Path to; for (Path::Iterator i (p); i.next();) switch (i.elementType) { case Path::Iterator::startNewSubPath: to.startNewSubPath (lie ({ i.x1, i.y1 })); break; case Path::Iterator::lineTo: to.lineTo (lie ({ i.x1, i.y1 })); break; case Path::Iterator::quadraticTo: to.quadraticTo (lie ({ i.x1, i.y1 }), lie ({ i.x2, i.y2 })); break; case Path::Iterator::cubicTo: to.cubicTo (lie ({ i.x1, i.y1 }), lie ({ i.x2, i.y2 }), lie ({ i.x3, i.y3 })); break; case Path::Iterator::closePath: to.closeSubPath(); break; } p = to; };
        const auto turned = AffineTransform::rotation (-lean, face, axis_).translated (lie ({ face, axis_ }).x - face, 0.0f);
        // The inside of the box is dark: the light comes out at the front only.
        Path inside; inside.startNewSubPath (back, top); inside.lineTo (x0, top); if (f.folded) { inside.lineTo (x0, axis_ - a * 1.25f); inside.quadraticTo (face - deep * 0.3f, axis_ - a * 0.35f, face - deep * 0.72f, axis_ - coil); inside.lineTo (face - deep * 0.72f, axis_ + coil); inside.quadraticTo (face - deep * 0.3f, axis_ + a * 0.35f, x0, axis_ + a * 1.25f); } else { inside.lineTo (x0, axis_ - rim); inside.lineTo (face, axis_ - a); inside.lineTo (face - dc, axis_ - coil); inside.lineTo (face - dc, axis_ + coil); inside.lineTo (face, axis_ + a); inside.lineTo (x0, axis_ + rim); } inside.lineTo (x0, bottom); inside.lineTo (back, bottom); inside.closeSubPath(); bend (inside); g.setColour (theme::ground.withAlpha (0.94f)); g.fillPath (inside);
        const auto bar = [&] (Rectangle<float> r, float alpha) { Path p; p.addRoundedRectangle (r, jmin (2.5f, r.getWidth() * 0.5f, r.getHeight() * 0.5f)); bend (p); g.setColour (white (alpha)); g.fillPath (p); };
        // The walls: what is open at the back is open here.
        const float wall = 0.24f; bar ({ back, top, x0 - back, wood }, wall); bar ({ back, bottom - wood, x0 - back, wood }, wall); const float full = bottom - top - f.chassis * k, gap = f.open * full * 0.62f, mid = top + f.chassis * k + full * 0.5f; if (gap > 4.0f) { bar ({ back, top, wood, mid - gap * 0.5f - top }, wall); bar ({ back, mid + gap * 0.5f, wood, bottom - mid - gap * 0.5f }, wall); } else bar ({ back, top, wood, bottom - top }, wall);
        if (f.chassis > 0.0f) bar ({ back, top + f.chassis * k, x0 - back, wood * 0.6f }, wall * 0.7f); if (f.rear && gap <= 4.0f) for (const float y : { -1.0f, 1.0f }) bar ({ back + wood, axis_ + rim * 0.98f + y * 0.03f * k, deep * 0.5f, wood * 0.5f }, wall);
        // The front board between the loudspeakers.
        float from = top + f.chassis * k; std::vector<float> rows; for (const auto& c : f.cones) if (std::none_of (rows.begin(), rows.end(), [&] (float y) { return std::abs (y - c.at.y) < 0.01f; })) rows.push_back (c.at.y); const float hole = f.folded ? a * 1.25f : a * 1.05f; for (const float y : rows) { const float c = axis_ + (y - cone.y) * k; if (f.folded && y != rows.front()) break; bar ({ face - wood, from, wood, c - hole - from }, wall); from = c + hole; } bar ({ face - wood, from, wood, bottom - from }, wall);
        for (const float y : rows) if (! f.folded)
        {
            const float c = axis_ + (y - cone.y) * k; const bool on = std::abs (y - cone.y) < 0.01f; const float glow = on ? 1.0f : 0.0f, dx = on ? push : 0.0f; Path metal, paper, cap; metal.startNewSubPath (face - 1.0f, c - rim); metal.lineTo (face - 1.0f - wood * 0.4f, c - rim); metal.lineTo (face - dc - 0.012f * k, c - coil * 2.6f); metal.lineTo (face - dc - 0.012f * k, c + coil * 2.6f); metal.lineTo (face - 1.0f - wood * 0.4f, c + rim); metal.lineTo (face - 1.0f, c + rim); metal.lineTo (face - 1.0f, c + a); metal.lineTo (face - dc, c + coil); metal.lineTo (face - dc, c - coil); metal.lineTo (face - 1.0f, c - a); metal.closeSubPath(); const float magnet = jmin (0.042f * k, deep - dc - 0.014f * k);
            Path iron; if (magnet > 3.0f) iron.addRoundedRectangle (face - dc - 0.012f * k - magnet, c - f.frame * 0.26f * k, magnet, f.frame * 0.52f * k, 3.0f);
            paper.startNewSubPath (face - 1.0f + dx * 0.2f, c - a); paper.quadraticTo (face - dc * 0.45f + dx, c - a * 0.62f, face - dc + dx, c - coil); paper.lineTo (face - dc + dx, c + coil); paper.quadraticTo (face - dc * 0.45f + dx, c + a * 0.62f, face - 1.0f + dx * 0.2f, c + a); cap.startNewSubPath (face - dc * 0.86f + dx, c - coil * 1.7f); cap.quadraticTo (face - dc * 0.38f + dx, c, face - dc * 0.86f + dx, c + coil * 1.7f); cap.closeSubPath();
            if (lean != 0.0f && c < knee) for (auto* p : { &metal, &iron, &paper, &cap }) p->applyTransform (turned); g.setColour (white (0.15f)); g.fillPath (metal); g.setColour (white (0.27f)); g.fillPath (iron); g.setColour (white (0.30f).interpolatedWith (pale.withAlpha (lit), glow)); g.strokePath (paper, PathStrokeType (jlimit (2.0f, 4.0f, k * 0.006f), PathStrokeType::curved, PathStrokeType::rounded)); g.fillPath (cap);
        }
        if (f.folded) { Path horn; horn.startNewSubPath (x0, axis_ - a * 1.25f); horn.quadraticTo (face - deep * 0.3f, axis_ - a * 0.35f, face - deep * 0.72f, axis_ - coil); horn.lineTo (face - deep * 0.72f, axis_ + coil); horn.quadraticTo (face - deep * 0.3f, axis_ + a * 0.35f, x0, axis_ + a * 1.25f); g.setColour (pale.withAlpha (lit)); g.strokePath (horn, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded)); }
        if (! f.horn.isEmpty()) { const float y = axis_ + (f.horn.getCentreY() - cone.y) * k, h = f.horn.getHeight() * 0.5f * k; if (std::abs (y - axis_) > a + 2.0f || f.cones.size() > 1) { Path p; p.addQuadrilateral (face, y - h, face, y + h, face - h * 1.6f, y + h * 0.24f, face - h * 1.6f, y - h * 0.24f); if (std::abs (y - axis_) > rim) { g.setColour (white (0.32f)); g.fillPath (p); } } }
        // The cloth.
        for (float y = top + wood + 3.0f; y < bottom - wood; y += 6.0f) { const auto p = lie ({ x0 - 1.0f, y }); if (p.y > side_.getY() && p.y < side_.getBottom()) { g.setColour (Colours::white.withAlpha (0.40f * lit)); g.fillRect (p.x - 0.75f, p.y - 1.25f, 1.5f, 2.5f); } }
        // The box goes on above and below.
        const auto fade = [&] (bool up) { const float y = up ? side_.getY() : side_.getBottom(), to = up ? y + 26.0f : y - 26.0f; g.setGradientFill ({ theme::ground, 0.0f, y, theme::ground.withAlpha (0.0f), 0.0f, to, false }); g.fillRect (Rectangle<float> (back - 2.0f, jmin (y, to), x0 - back + 3.0f, 26.0f)); }; if (top < side_.getY() - 2.0f) fade (true); if (bottom > side_.getBottom() + 2.0f) fade (false);
    }

    // ---- the ways a microphone can go, as scales
    void paintScales (Graphics& g, float lit, Colour pale)
    {
        const auto& m = mics_[(size_t) chosen_]; const auto white = [&] (float a) { return Colours::white.withAlpha (a * lit); }; const auto c = capsule (m); const float y = foot_.getY() + 2.0f, x1 = grille_ + 8.0f;
        float last = -100.0f; for (const int cm : { 1, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60 }) { const float t = away ((float) cm), x = x1 + t * travel_; const bool long_ = cm == 1 || cm == 5 || cm == 10 || cm == 20 || cm == 40 || cm == 60, in = t <= m.away + 0.002f; g.setColour (in ? pale.withAlpha (lit) : white (0.30f)); g.fillRect (x - 0.9f, y, 1.8f, long_ ? 10.0f : 6.0f); if (const bool end = cm == 60; long_ && x - last > (end ? 14.0f : 24.0f) && (end || x1 + travel_ - x > 26.0f)) { last = x; theme::write (g, String (cm) + (cm == 60 ? " cm" : ""), Rectangle<float> (cm == 60 ? 60.0f : 30.0f, 15.0f).withCentre ({ x + (cm == 60 ? 11.0f : 0.0f), y + 20.0f }), theme::caption(), theme::faint.withMultipliedAlpha (lit), Justification::centred); } }
        theme::write (g, "more room", Rectangle<float> (90.0f, 15.0f).withPosition (x1 + travel_ - 84.0f, y - 19.0f), theme::caption(), (m.away > 0.62f ? theme::ink : theme::faint).withMultipliedAlpha ((roomHeard() ? 1.0f : 0.0f) * lit), Justification::centredRight);
        if (whole_.getWidth() > 150.0f) theme::write (g, "Middle: brighter. Edge: darker", whole_.withY (jmin (foot_.getY() + 13.0f, box_front_.getBottom() + 8.0f)).withHeight (16.0f), theme::caption(), theme::faint.withMultipliedAlpha (lit), Justification::centred);
        g.setColour (white (1.0f)); g.fillRect (c.x - 1.75f, y - 3.0f, 3.5f, 14.0f); g.setColour (white (0.22f)); g.fillRect (c.x - 0.5f, c.y + 6.0f, 1.0f, jmax (0.0f, y - c.y - 10.0f));
        // Across the cone, from its middle outwards.
        const float way = m.up ? -1.0f : 1.0f, a = front_.cone * large_; for (int i = 0; i <= 10; ++i) { const float at = axis_ + way * a * (float) i / 10.0f; const bool in = (float) i * 0.1f <= m.across + 0.01f, long_ = i % 5 == 0; g.setColour (in ? pale.withAlpha (lit) : white (0.34f)); g.fillRect (grille_ + 3.0f, at - 0.9f, long_ ? 9.0f : 5.0f, 1.8f); }
        g.setColour (white (1.0f)); g.fillRect (grille_ + 1.0f, axis_ + way * m.across * a - 1.75f, 13.0f, 3.5f);
    }
    void paintMic (Graphics& g, int i, float lit, Colour pale)
    {
        const auto& m = mics_[(size_t) i]; const bool here = i == chosen_; const float alpha = m.there * lit * (0.42f + 0.58f * m.share); const auto s = shapeOf (kindOf (i)); Path body, holes; sign (s, body, holes); const auto t = stands (m, s); const auto c = capsule (m);
        // Where it listens to.
        const float a = m.up ? m.turned : -m.turned; if (here) { const float reach = (c.x - grille_) / jmax (0.2f, std::cos (a)); g.setColour (Colours::white.withAlpha (0.5f * lit)); for (float d = 7.0f; d < reach - 2.0f; d += 6.0f) g.fillEllipse (Rectangle<float> (1.8f, 1.8f).withCentre (c - Point<float> (std::cos (a), std::sin (a)) * d)); }
        const auto colour = (here ? Colours::white : pale).withAlpha (alpha); { Path whole; whole.addPath (body, t); g.setColour (Colours::black.withAlpha (0.9f * m.there)); g.strokePath (whole, PathStrokeType (6.0f, PathStrokeType::curved)); Path cut; cut.addPath (holes, t); g.setColour (colour); g.fillPath (whole); if (s == Shape::ribbon || s == Shape::condenser) { g.setColour (Colours::black.withAlpha (0.92f)); g.fillPath (cut); Path strip; strip.addPath (inner (s), t); g.setColour (colour); g.fillPath (strip); } else { g.setColour (Colours::black.withAlpha (0.85f)); g.fillPath (cut); } }
        if (m.hasKeyboardFocus (false) && ! held_) { Path whole; whole.addPath (body, t); g.setColour (Colours::white.withAlpha (0.75f * lit)); g.drawRoundedRectangle (whole.getBounds().expanded (7.0f), 9.0f, 1.5f); }
        if (! movable() || ! here) { if (scene_.second) tag (g, i, handle (m), alpha, pale, here); return; }
        const float r = ring (m), show = 0.45f + 0.55f * jmax (m.lift, m.grip); for (int k = 0; k <= 6; ++k) { const float at = degreesToRadians (10.0f * (float) k) * (m.up ? 1.0f : -1.0f); const Point<float> d (std::cos (at), std::sin (at)); const bool in = degreesToRadians (10.0f * (float) k) <= m.turned + 0.01f; g.setColour ((in ? pale : Colours::white).withAlpha ((in ? 1.0f : 0.45f) * show * lit)); g.drawLine ({ c + d * (r - 3.0f), c + d * (r + 3.0f) }, 1.6f); }
        tag (g, i, handle (m), lit, pale, true);
    }
    void tag (Graphics& g, int i, Point<float> p, float alpha, Colour pale, bool handle) { const auto& m = mics_[(size_t) i]; const float d = (scene_.second ? 17.0f : 13.0f) + 4.0f * m.grip; g.setColour (Colours::black.withAlpha (0.9f)); g.fillEllipse (Rectangle<float> (d + 5.0f, d + 5.0f).withCentre (p)); g.setColour ((handle ? Colours::white : pale).withAlpha (alpha)); g.fillEllipse (Rectangle<float> (d, d).withCentre (p)); if (scene_.second) theme::write (g, String (i + 1), Rectangle<float> (20.0f, 16.0f).withCentre (p.translated (0.0f, -0.5f)), theme::strong (11.5f), theme::night, Justification::centred); }
    // What stands in the opening of a microphone that hears to the side: the strip of metal, the round membrane.
    static Path inner (Shape s) { Path p; if (s == Shape::ribbon) { Path l; l.startNewSubPath (13.5f, -21.0f); for (int i = 1; i <= 10; ++i) l.lineTo (13.5f + (i % 2 ? 3.2f : -3.2f), -21.0f + 4.2f * (float) i); PathStrokeType (2.2f).createStrokedPath (p, l); } else p.addEllipse (17.0f, -18.0f, 22.0f, 22.0f); return p; }

    // ---- in words
    String placeWords (const cabs::Setup& s) const
    {
        const float across = (float) s.position * 10.0f, cm = (float) s.distance * 100.0f, turned = radiansToDegrees ((float) s.angle); String w; w << (across < 1.5f ? "In the middle of the cone, bright" : across < 4.5f ? "Beside the middle, balanced" : across < 7.5f ? "Half way out, darker" : "At the edge of the cone, dark");
        w << (cm < 4.0f ? ". Close" : cm < 20.0f ? String() : roomHeard() ? String (". Far, with room") : String (". Far")); if (turned > 12.0f) w << ". Turned away, softer on top"; return w;
    }
    void paintHead (Graphics& g, float lit)
    {
        const auto& m = mics_[(size_t) chosen_]; const auto& s = scene_.part[(size_t) (chosen_ * 2)]; auto a = head_; if (movable()) { const float used = numbers (g, a, { m.position, m.distance, m.angle }, { "Position", "Distance", "Angle" }, lit); a.removeFromRight (used + 12.0f); }
        const auto all = cabs::microphones(); const String name = text (all[(size_t) jlimit (0, (int) all.size() - 1, s.microphone)].name); const float size = jlimit (17.0f, 24.0f, head_.getHeight() * 0.46f); theme::write (g, name, a.removeFromTop (size * 1.3f), theme::strong (size), Colours::white.withAlpha (lit));
        const bool says = said_.isNotEmpty(); theme::write (g, says ? said_ : placeWords (s), a.removeFromTop (17.0f), says ? theme::strong (12.5f) : theme::caption(), (says ? theme::ink : theme::faint).withMultipliedAlpha (lit));
    }
    // What the move has done to the sound, beside the microphone: that is where the eyes are.
    void paintChange (Graphics& g, float lit)
    {
        if (since_ < 0.0f || change_.isEmpty()) return; const auto& m = mics_[(size_t) chosen_]; const auto s = shapeOf (kindOf (chosen_)); const auto f = theme::strong (jlimit (14.0f, 18.0f, side_.getHeight() * 0.045f)); const auto c = capsule (m); const float w = GlyphArrangement::getStringWidth (f, change_) + 24.0f, h = f.getHeight() + 8.0f, way = m.up ? -1.0f : 1.0f, fade = held_ ? 1.0f : jlimit (0.0f, 1.0f, since_ / 0.5f);
        // Under one that lies; beside one that stands, where there is more room.
        float x = c.x + 0.05f * large_, y = c.y + way * ((s == Shape::drum ? 0.030f : 0.017f) * large_ + h * 0.5f + 14.0f); if (fromTheSide (s)) { const float wide = (s == Shape::ribbon ? 0.022f : 0.045f) * large_; x = side_.getRight() - c.x - wide > c.x - grille_ ? c.x + wide + 10.0f + w * 0.5f : c.x - 10.0f - w * 0.5f; y = c.y + way * 0.075f * large_; }
        const auto a = Rectangle<float> (w, h).withCentre ({ jlimit (grille_ + 18.0f + w * 0.5f, jmax (grille_ + 18.0f + w * 0.5f, side_.getRight() - w * 0.5f), x), jlimit (side_.getY() + h * 0.5f, side_.getBottom() - 24.0f - h * 0.5f, y) });
        theme::fill (g, a, h * 0.5f, Colours::black.withAlpha (0.55f * fade * lit)); theme::write (g, change_, a, f, Colours::white.withAlpha (fade * lit), Justification::centred);
    }
    String says (const Mic& m) const { const int i = &m == &mics_[1] ? 1 : 0; const auto& s = scene_.part[(size_t) (i * 2)]; const auto all = cabs::microphones(); String t; t << text (all[(size_t) jlimit (0, (int) all.size() - 1, s.microphone)].name) << ", position " << String (s.position * 10.0, 1) << " of 10, " << String (s.distance * 100.0, 1) << " cm away, turned " << roundToInt (radiansToDegrees (s.angle)) << " degrees. " << placeWords (s); return t; }

    const light::Hue hue_; std::array<Mic, 2> mics_; std::unique_ptr<mr::Effect> copy_; const cabs::CabBlock* block_ = nullptr; cabs::Scene scene_; Front front_; std::string box_; std::vector<float> values_, heard_, response_, before_;
    Rectangle<float> head_, foot_, whole_, side_, box_front_; float small_ = 1.0f, large_ = 1.0f, axis_ = 0.0f, grille_ = 0.0f, travel_ = 1.0f, push_ = 0.0f, angle_ = 0.0f, grab_ = 0.0f, since_ = -1.0f, from_ = 0.0f, saidFor_ = 0.0f; String change_, said_; Point<float> last_, gone_, at_;
    int speaker_ = -1, blend_ = -1, reflections_ = -1, room_ = -1, chosen_ = 0, over_ = -1, overCone_ = -1, taken_ = -1; bool turning_ = false, moved_ = false, overHandle_ = false, inFront_ = false;
};
} // namespace

std::unique_ptr<Stage> makeMicStage (DeviceView& o) { auto s = std::make_unique<MicStage> (o); return s->ready() ? std::move (s) : nullptr; }
} // namespace device
