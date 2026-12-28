#include "FrontSpots.h"

using namespace juce;
using namespace mr::synth;

namespace device
{
static Colour toBlack (Colour c, float t) { return c.interpolatedWith (Colours::black, t); }
static Rectangle<float> onSpot (const Component& c, Rectangle<float> r) { return r.translated (-(float) c.getX(), -(float) c.getY()); }
// Everything is measured on the sheet and drawn there; the spot is only a window on it.
static void sheetIn (const Component& c, Graphics& g) { g.addTransform (AffineTransform::translation (-(float) c.getX(), -(float) c.getY())); }

// ==== voices
Print Voices::word() const { const auto m = f.on (place.getCentreX(), place.getBottom()); return f.print (f.lettered ("Voices"), { m.x, m.y - f.letter * 0.5f - 2.0f }); }
void Voices::words (std::vector<Print>& w) { w.push_back (word()); }
bool Voices::moves (float) { const int n = jlimit (0, most_, roundToInt (f.reads ("Voices"))); return std::exchange (now_, n) != n; }
void Voices::paint (Graphics& g)
{
    sheetIn (*this, g); const auto w = word(); f.write (g, w, f.penAt (w.r.getCentre())); const float each = jmin (14.0f, place.getWidth() * f.sx() / (float) most_), y = w.r.getY() - 8.0f * f.px - 2.0f, x = w.r.getCentreX() - each * 0.5f * (float) (most_ - 1); for (int i = 0; i < most_; ++i) f.lamp (g, { x + each * (float) i, y }, 3.0f, i < now_ ? 1.0f : 0.0f);
}

// ==== a rocker for a level
LetIn::LetIn (Front& f, const char* p, uint32 tint) : Spot (f), param_ (p), tint_ (tint) { setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); setMouseCursor (MouseCursor::PointingHandCursor); setTitle (text (f.page.ctx.params()[(size_t) f.id (p)].name) + " on"); }
String LetIn::getTooltip() { return text (f.page.ctx.params()[(size_t) f.id (param_)].name) + (f.value (param_) > 0.0f ? ": on. Press to keep it out of the mixer" : ": off. Press to let it in again"); }
void LetIn::turn() { const float now = f.value (param_); if (now > 0.0f) { had_ = now; f.set (param_, 0.0f); } else { const float usual = f.page.ctx.params()[(size_t) f.id (param_)].def; f.set (param_, had_ > 0.0f ? had_ : usual > 0.0f ? usual : 50.0f); } repaint(); }
void LetIn::mouseDown (const MouseEvent& e) { if (e.mods.isPopupMenu()) { if (f.page.ctx.menu) f.page.ctx.menu (f.id (param_)); return; } turn(); }
bool LetIn::keyPressed (const KeyPress& k) { if (k.isKeyCode (KeyPress::returnKey) || k.isKeyCode (KeyPress::leftKey) || k.isKeyCode (KeyPress::rightKey)) { turn(); return true; } return false; }
void LetIn::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat().withSizeKeepingCentre (jmin ((float) getWidth() - 3.0f, jmax (22.0f, 32.0f * 1.9f * f.s)), jmin ((float) getHeight() - 3.0f, jmax (11.0f, 32.0f * 0.86f * f.s))); const bool in = f.value (param_) > 0.0f; const auto key = isMouseOver() ? Colour (tint_).interpolatedWith (Colours::white, 0.12f) : Colour (tint_), up = key.interpolatedWith (Colours::white, 0.16f), low = toBlack (key, 0.30f); const auto one = b.withWidth (b.getWidth() * 0.5f), two = b.withTrimmedLeft (b.getWidth() * 0.5f);
    g.setColour (Colours::black.withAlpha (0.75f)); g.fillRoundedRectangle (b.expanded (1.2f), 2.0f); g.setColour (in ? up : low); g.fillRect (one); g.setColour (in ? low : up); g.fillRect (two); if (! in) { g.setColour (Colours::black.withAlpha (0.34f)); g.fillRect (b); } g.setColour (Colours::white.withAlpha (in ? 0.95f : 0.45f)); g.fillRect (Rectangle<float> (1.6f, b.getHeight() * 0.42f).withCentre ((in ? two : one).getCentre())); if (hasKeyboardFocus (true)) { g.setColour (theme::ink); g.drawRoundedRectangle (b.expanded (1.4f), 3.0f, 1.4f); }
}

// ==== the keys of the TB-303
static const char* const kNotes[13] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "C" };
static bool blackKey (int n) { n %= 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }
static int whiteOf (int n) { int w = 0; for (int i = 0; i < n; ++i) if (! blackKey (i)) ++w; return w; }

StepKeys::StepKeys (Front& o) : Spot (o) { setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); setTitle ("Steps of the pattern"); read(); }
void StepKeys::read() { std::string why; fromText (f.data(), edits_, why); at_ = jlimit (0, length() - 1, at_); repaint(); }
int StepKeys::which() const { return jlimit (0, kAcidPatterns - 1, f.choice ("pattern")); } int StepKeys::length() const { return f.choice ("length") + 1; }
AcidPattern StepKeys::now() const { return edits_.changed[(size_t) which()] ? edits_.pattern[(size_t) which()] : acidPattern (which()); }
void StepKeys::change (const std::function<void (AcidPattern&)>& to) { auto e = edits_; auto p = now(); to (p); e.changed[(size_t) which()] = ! (p == acidPattern (which())); e.pattern[(size_t) which()] = p; if (f.write (toText (e))) edits_ = e; repaint(); }

// The places. Above the steps; below them twice the same: words, lamps, buttons. bar: where the words of the upper row stand, high: how high a button is, one and two: the middles of both rows.
Rectangle<float> StepKeys::step (int i) const { const float w = (float) getWidth() / 16.0f; return { w * (float) i + 1.0f, 2.0f, w - 2.0f, jmax (13.0f, (float) getHeight() * 0.12f) }; }
StepKeys::Rows StepKeys::rows() const
{
    const float H = (float) getHeight(), line = f.letter + 1.0f, lamps = 10.0f; Rows r; r.bar = step (0).getBottom() + 3.0f; r.bottom = H - 4.0f; r.high = jlimit (10.0f, 28.0f * f.px, (r.bottom - 3.0f - r.bar - 2.0f * line - 2.0f * lamps - 4.0f) * 0.5f); r.names = r.bar + 1.5f + line * 0.5f; r.one = r.bar + 2.0f + line + lamps + r.high * 0.5f; r.two = r.bottom - 3.0f - r.high * 0.5f; r.low = r.two - r.high * 0.5f - lamps - line * 0.5f; return r;
}
Rectangle<float> StepKeys::key (int n) const { const auto r = rows(); const float W = (float) getWidth(), each = W * 0.0625f, x = W * 0.115f, cx = x + each * ((float) whiteOf (n) + (blackKey (n) ? 0.0f : 0.5f)); return Rectangle<float> (each * 0.38f, r.high).withCentre ({ cx, blackKey (n) ? r.one : r.two }); }
Rectangle<float> StepKeys::button (int b) const
{
    const auto r = rows(); const float W = (float) getWidth(), x = W * 0.655f, each = W * 0.060f, bw = each * 0.42f; const auto at_ = [&] (float cx, float cy, float w) { return Rectangle<float> (w, r.high).withCentre ({ cx, cy }); };
    switch (b) { case clear: return at_ (W * 0.052f, r.one, bw * 1.5f); case run: return at_ (W * 0.052f, r.two, bw * 2.2f); case back: return at_ (W * 0.945f, r.one, bw * 1.5f); case next: return at_ (W * 0.945f, r.two, bw * 2.2f); case note: case tie: case rest: return at_ (x + each * ((float) (b - note) + 0.5f), r.one, bw); default: return at_ (x + each * ((float) (b - down) + 0.5f), r.two, bw); }
}
std::vector<Print> StepKeys::printed() const
{
    std::vector<Print> r; const auto o = getPosition().toFloat(); const auto at_ = rows(); const float high = at_.names, low = at_.low; for (int i = 0; i < 16; ++i) r.push_back (f.print (String (i + 1), step (i).getCentre() + o)); for (int n = 0; n < 13; ++n) r.push_back (f.print (kNotes[n], Point<float> (key (n).getCentreX(), high) + o)); const char* const names[all] { "Clear", "Run", "Back", "Next", "Note", "Tie", "Rest", "Down", "Up", "Accent", "Slide" };
    for (int b = 0; b < all; ++b) r.push_back (f.print (f.lettered (names[b]), Point<float> (button (b).getCentreX(), b == clear || b == back || (b >= note && b <= rest) ? high : low) + o)); return r;
}
void StepKeys::words (std::vector<Print>& w)
{
    // Asked before the spot has its place on the sheet: measured there.
    const auto was = getBounds(); const auto a = Rectangle<float> (place.getX() * f.sx(), place.getY() * f.sy(), place.getWidth() * f.sx(), place.getHeight() * f.sy()); const_cast<StepKeys*> (this)->setBounds (a.getSmallestIntegerContainer()); for (auto& p : printed()) w.push_back (p); const_cast<StepKeys*> (this)->setBounds (was);
}
bool StepKeys::moves (float) { const int s = f.choice ("play") > 0 && ! theme::still ? roundToInt (f.reads ("Step")) - 1 : -1; return std::exchange (seen_, s) != s; }

void StepKeys::paint (Graphics& g)
{
    const auto p = now(); const bool runs = f.choice ("play") > 0; const int size = length(), shown = seen_ >= 0 && over_ < 0 ? jmin (15, seen_) : at_, v = p.note[(size_t) shown], shift = shiftOf (v), lit = v - 12 * shift; const bool silent = p.rests (shown); const auto white = Colours::white; const float W = (float) getWidth();
    // The keys as they are printed: a black bar with the names, white keys below it, black fields for the others.
    const auto print = Colour (f.sheet().text); { const auto at_ = rows(); const float each = W * 0.0625f, x = W * 0.115f, y = at_.bar, tall = at_.bottom - y, bar = f.letter + 4.0f; g.setColour (Colour (0xffe2e4e0)); g.fillRoundedRectangle (x, y, each * 8.0f, tall, 4.0f); g.setColour (Colour (0xff3a3a3a)); for (int i = 1; i < 8; ++i) g.fillRect (x + each * (float) i - 0.6f, y, 1.2f, tall); g.drawRoundedRectangle (x, y, each * 8.0f, tall, 4.0f, 1.2f); g.setColour (Colour (0xff121212)); g.fillRect (x, y, each * 8.0f, bar); for (int n = 0; n < 13; ++n) if (blackKey (n)) g.fillRoundedRectangle (key (n).withSizeKeepingCentre (each * 0.62f, 1.0f).withY (y).withBottom (key (n).getBottom() + 3.0f), 3.0f); }
    const auto words_ = printed(); const auto draw = [&] (int w, Colour c) { auto q = words_[(size_t) w]; q.r = onSpot (*this, q.r); f.write (g, q, c); };
    for (int i = 0; i < 16; ++i) { const auto r = step (i); const bool here = i == at_, now_ = i == seen_; g.setColour (now_ ? Colour (f.sheet().lamp) : print.withAlpha (over_ == i ? 0.30f : p.rests (i) || i >= size ? 0.05f : 0.16f)); g.fillRoundedRectangle (r, 3.0f); if (here) { g.setColour (print); g.drawRoundedRectangle (r.reduced (0.6f), 3.0f, 1.3f); } draw (i, print.withAlpha (i >= size ? 0.45f : p.rests (i) ? 0.70f : 1.0f)); }
    const auto push = [&] (Rectangle<float> r, bool on, bool hot, bool lamp_ = true) { f.button (g, r, Colour (0xffb0a699), on, hot); if (lamp_) f.lamp (g, { r.getCentreX(), r.getY() - 6.0f }, 2.8f, on ? 1.0f : 0.0f); };
    for (int n = 0; n < 13; ++n) { push (key (n), ! silent && n == lit, over_ == 100 + n); draw (16 + n, white.withAlpha (! silent && n == lit ? 1.0f : 0.90f)); }
    const bool on[all] { false, runs, false, false, ! silent && ! p.holds (shown), p.holds (shown), silent, shift < 0, shift > 0, p.accent (shown), p.slides (shown) }; for (int b = 0; b < all; ++b) { push (button (b), on[b], over_ == 200 + b, b != clear && b != back && b != next); draw (29 + b, print); }
    if (hasKeyboardFocus (true)) { g.setColour (print); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.75f), 5.0f, 1.6f); }
}
void StepKeys::strike (int n) { const int i = at_, v = n + 12 * shiftOf (now().note[(size_t) i]); change ([i, v] (AcidPattern& p) { p.note[(size_t) i] = (signed char) jlimit (-24, 36, v); if (p.rests (i) || p.holds (i)) p.mark[(size_t) i] = '.'; }); at_ = (at_ + 1) % jmax (1, length()); repaint(); }
void StepKeys::press (int b)
{
    const int i = at_; switch (b)
    {
        case clear: change ([] (AcidPattern& p) { p = {}; p.mark.fill ('-'); }); at_ = 0; break; case run: { const int k = f.choice ("play"); if (k > 0) played_ = k; f.set ("play", k > 0 ? 0.0f : (float) played_); break; }
        case back: at_ = (at_ + length() - 1) % length(); break; case next: at_ = (at_ + 1) % length(); break;
        case note: case tie: case rest: change ([i, b] (AcidPattern& p) { p.mark[(size_t) i] = b == note ? (p.rests (i) || p.holds (i) ? '.' : p.mark[(size_t) i]) : b == tie ? '~' : '-'; }); break;
        case down: case up: change ([i, b] (AcidPattern& p) { const int v = p.note[(size_t) i], s = shiftOf (v), want = b == down ? (s < 0 ? 0 : -1) : (s > 0 ? 0 : 1); p.note[(size_t) i] = (signed char) (v + 12 * (want - s)); }); break;
        default: change ([i, b] (AcidPattern& p) { const bool a = p.accent (i), s = p.slides (i); p.set (i, b == accent ? ! a : a, b == slide ? ! s : s); });
    }
    repaint();
}
void StepKeys::mouseMove (const MouseEvent& e)
{
    int o = -2; for (int i = 0; i < 16; ++i) if (step (i).expanded (1.0f, 2.0f).contains (e.position)) o = i; for (int n = 0; n < 13; ++n) if (key (n).expanded (6.0f, 4.0f).contains (e.position)) o = 100 + n; for (int b = 0; b < all; ++b) if (button (b).expanded (5.0f, 4.0f).contains (e.position)) o = 200 + b; if (o != over_) { over_ = o == -2 ? -1 : o; setMouseCursor (over_ >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); }
}
void StepKeys::mouseExit (const MouseEvent&) { over_ = -1; repaint(); }
void StepKeys::mouseDown (const MouseEvent& e) { mouseMove (e); if (over_ >= 200) press (over_ - 200); else if (over_ >= 100) strike (over_ - 100); else if (over_ >= 0) { at_ = jmin (over_, length() - 1); repaint(); } }
bool StepKeys::keyPressed (const KeyPress& k)
{
    if (k.getModifiers().isAnyModifierKeyDown()) return false; const int i = at_; const auto by = [&] (int d) { change ([i, d] (AcidPattern& p) { p.note[(size_t) i] = (signed char) jlimit (-12, 24, p.note[(size_t) i] + d); if (p.rests (i) || p.holds (i)) p.mark[(size_t) i] = '.'; }); };
    if (k.isKeyCode (KeyPress::leftKey)) press (back); else if (k.isKeyCode (KeyPress::rightKey)) press (next); else if (k.isKeyCode (KeyPress::upKey)) by (1); else if (k.isKeyCode (KeyPress::downKey)) by (-1); else if (k.isKeyCode (KeyPress::deleteKey) || k.isKeyCode (KeyPress::backspaceKey)) press (rest); else if (k.isKeyCode (KeyPress::returnKey)) press (accent); else return false; return true;
}
String StepKeys::getTooltip()
{
    const auto p = now(); const auto say = [&] (int i) { const int v = p.note[(size_t) i]; return "Step " + String (i + 1) + ": " + (p.rests (i) ? String ("rest") : p.holds (i) ? String ("held on") : String (kNotes[(v % 12 + 12) % 12]) + (v < 0 ? ", an octave down" : v > 12 ? ", an octave up" : "") + (p.accent (i) ? ", accent" : "") + (p.slides (i) ? ", slides" : "")); };
    if (over_ >= 200) { const char* const t[all] { "Sixteen rests", "The pattern plays, or the keys do", "One step back", "One step on", "The step sounds", "The note before is held on", "The step is silent", "An octave down", "An octave up", "Accent", "Slides into the next step" }; return String (t[over_ - 200]) + (over_ - 200 > next ? ".  " + say (at_) : String()); } if (over_ >= 100) return String ("Writes ") + kNotes[over_ - 100] + " into step " + String (at_ + 1); return over_ >= 0 ? say (over_) : String();
}

// ==== the patch bay of the MS-20
namespace
{
struct Jack { bool from; int index; float x, y; const char* name; bool beside = false; };
// Where they are on the machine; the last two outputs are ours. The numbers are the order of the parameter's choices.
constexpr Jack kJacks[] {
    { false, 0, 835, 50, "Total" }, { false, 1, 906, 50, "Freq" }, { false, 7, 966, 50, "Ext in" }, { false, 2, 1026, 50, "HP cut" }, { false, 3, 1090, 50, "LP cut" }, { false, 6, 1152, 50, "Gain" },
    { true, 0, 835, 92, "~tri" }, { true, 1, 937, 92, "~sqr" }, { true, 2, 990, 92, "Out" }, { true, 4, 1180, 92, "Rev" }, { false, 4, 1256, 92, "VCO 1+2" }, { true, 12, 1330, 92, "Key CV" },
    { false, 9, 886, 134, "Clock" }, { true, 3, 990, 134, "Rev" }, { false, 11, 1050, 134, "Control" }, { false, 13, 1115, 134, "Trig 1" }, { false, 5, 1192, 134, "VCO 2" }, { false, 12, 1264, 134, "Trig 1+2" },
    { false, 8, 835, 176, "In" }, { true, 7, 937, 176, "Out" }, { false, 10, 990, 176, "In" }, { true, 8, 1066, 176, "Out" }, { true, 5, 1115, 176, "Pink" }, { true, 6, 1217, 176, "White" }, { true, 9, 1272, 176, "Wheel" },
    { true, 13, 937, 230, "Loud" }, { true, 14, 1038, 230, "Band" }, { true, 16, 1140, 230, "Pitch" }, { true, 15, 1256, 230, "Env" }, { true, 17, 1330, 230, "Trig" }, { true, 10, 1070, 281, "Velocity", true }, { true, 11, 1160, 281, "Pressure", true } };
constexpr struct { float x, y; const char* name; } kBoxes[] { { 886, 92, "MG" }, { 1046, 92, "EG 1" }, { 1126, 92, "EG 2" }, { 886, 176, "S & H" }, { 1028, 176, "VCA" }, { 1166, 176, "Noise" }, { 860, 224, "What comes in" } };
constexpr int kCount = (int) std::size (kJacks); constexpr const char* kFrom[4] { "cord1_from", "cord2_from", "cord3_from", "cord4_from" }; constexpr const char* kTo[4] { "cord1_to", "cord2_to", "cord3_to", "cord4_to" }; constexpr uint32 kCords[4] { 0xffe0705c, 0xffe6bd58, 0xff62a5dc, 0xff76c48a };
int find (bool from, int index) { for (int i = 0; i < kCount; ++i) if (kJacks[i].from == from && kJacks[i].index == index) return i; return -1; }
}
PatchBay::PatchBay (Front& o) : Spot (o) { setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); setTitle ("Patch panel"); setMouseCursor (MouseCursor::PointingHandCursor); }
float PatchBay::r() const { return jlimit (6.0f, 10.0f, 8.5f * f.px); }
Point<float> PatchBay::middle (int i) const { return f.on (kJacks[i].x, kJacks[i].y); }
Point<float> PatchBay::jack (bool from, int index) const { const int i = find (from, index); return i >= 0 ? middle (i) - getPosition().toFloat() : Point<float>(); }
int PatchBay::at (Point<float> p) const { p += getPosition().toFloat(); int best = -1; float least = r() + 6.0f; for (int i = 0; i < kCount; ++i) if (const float d = middle (i).getDistanceFrom (p); d < least) { least = d; best = i; } return best; }
bool PatchBay::hitTest (int x, int y) { return cord_ >= 0 || at ({ (float) x, (float) y }) >= 0; }
std::vector<const char*> PatchBay::covers() const { std::vector<const char*> v; for (int c = 0; c < 4; ++c) { v.push_back (kFrom[c]); v.push_back (kTo[c]); } return v; }
void PatchBay::words (std::vector<Print>& w)
{
    for (int i = 0; i < kCount; ++i) { const auto m = middle (i); const auto& j = kJacks[i]; auto p = f.print (f.lettered (j.name), {}); p.r.setCentre (j.beside ? Point<float> (m.x + r() + 4.0f + p.r.getWidth() * 0.5f, m.y) : Point<float> (m.x, m.y - r() - 1.0f - f.letter * 0.5f)); w.push_back (p); } for (const auto& b : kBoxes) w.push_back (f.print (f.lettered (b.name), f.on (b.x, b.y)));
}
int PatchBay::cordAt (bool from, int index) const { for (int c = 3; c >= 0; --c) if (c != cord_ && f.choice (kFrom[c]) > 0 && (from ? f.choice (kFrom[c]) - 1 : f.choice (kTo[c])) == index) return c; return -1; }

void PatchBay::paint (Graphics& g)
{
    sheetIn (*this, g); std::vector<Print> w; words (w); const auto white = Colours::white; const float rad = r();
    for (size_t i = 0; i < std::size (kBoxes); ++i) { const auto& p = w[(size_t) kCount + i]; if (i + 1 < std::size (kBoxes)) { g.setColour (white.withAlpha (f.loud (0.34f))); g.drawRoundedRectangle (p.r.expanded (5.0f, 2.0f), 2.0f, 1.0f); } f.write (g, p, white.withAlpha (0.80f)); }
    for (int i = 0; i < kCount; ++i)
    {
        const auto m = middle (i); const auto& j = kJacks[i]; const bool goal = cord_ >= 0 && j.from != fromHere_, hot = i == over_ || (hasKeyboardFocus (true) && i == cursor_); Front::nut (g, m, rad, j.from ? Colour (0xffd8d2bd) : Colour (0xffa9adb3), goal || hot); f.write (g, w[(size_t) i], white.withAlpha (hot ? 1.0f : 0.80f));
    }
    // The cords hang; the one in the hand follows it.
    const auto cord = [&] (Point<float> a, Point<float> b, Colour c, bool open) { Path p; p.startNewSubPath (a); const float sag = jmin (26.0f + 0.10f * a.getDistanceFrom (b), 60.0f) * f.s; p.cubicTo (a.x + (b.x - a.x) * 0.2f, a.y + sag, b.x - (b.x - a.x) * 0.2f, b.y + sag, b.x, b.y); g.setColour (Colours::black.withAlpha (0.55f)); g.strokePath (p, PathStrokeType (jmax (4.0f, 6.0f * f.s), PathStrokeType::curved, PathStrokeType::rounded)); g.setColour (c); g.strokePath (p, PathStrokeType (jmax (2.4f, 3.6f * f.s), PathStrokeType::curved, PathStrokeType::rounded)); for (const auto& q : { a, b }) { g.setColour (c); g.fillEllipse (Rectangle<float> (rad * 1.5f, rad * 1.5f).withCentre (q)); if (! open || q == a) { g.setColour (Colours::black.withAlpha (0.55f)); g.fillEllipse (Rectangle<float> (rad * 0.5f, rad * 0.5f).withCentre (q)); } } };
    for (int c = 0; c < 4; ++c) if (c != cord_ && f.choice (kFrom[c]) > 0) { const int a = find (true, f.choice (kFrom[c]) - 1), b = find (false, f.choice (kTo[c])); if (a >= 0 && b >= 0) cord (middle (a), middle (b), Colour (kCords[c]), false); } if (cord_ >= 0 && carried_ >= 0) cord (middle (carried_), mouse_, Colour (kCords[cord_]), true);
}
void PatchBay::plug (int c, int from, int to) { f.set ({ { kTo[c], (float) to }, { kFrom[c], (float) (from + 1) } }); }
// A free cord begins at this jack; where one is in an input already, it is taken by that end, and the other one stays where it is.
void PatchBay::take (int i)
{
    if (i < 0) return; const auto& j = kJacks[i]; mouse_ = middle (i); cord_ = -1; if (const int c = cordAt (j.from, j.index); c >= 0 && ! j.from) { carried_ = find (true, f.choice (kFrom[c]) - 1); fromHere_ = true; cord_ = c; repaint(); return; } int free = -1; for (int c = 3; c >= 0; --c) if (f.choice (kFrom[c]) == 0) free = c; if (free < 0) { if (f.page.ctx.tell) f.page.ctx.tell ("All four cords are put in. Take one out of an input first"); return; } cord_ = free; carried_ = i; fromHere_ = j.from; repaint();
}
void PatchBay::put (int i)
{
    const int c = std::exchange (cord_, -1), a = std::exchange (carried_, -1); repaint(); if (c < 0) return; if (i < 0 || a < 0 || kJacks[i].from == fromHere_) { if (f.choice (kFrom[c]) > 0) f.set (kFrom[c], 0.0f); return; } const auto &x = kJacks[fromHere_ ? a : i], &y = kJacks[fromHere_ ? i : a]; plug (c, x.index, y.index);
}
void PatchBay::mouseDown (const MouseEvent& e)
{
    const int i = at (e.position); if (i < 0) return; if (e.mods.isPopupMenu()) { for (int c = cordAt (kJacks[i].from, kJacks[i].index); c >= 0; c = cordAt (kJacks[i].from, kJacks[i].index)) f.set (kFrom[c], 0.0f); return; } cursor_ = i; take (i);
}
void PatchBay::mouseDrag (const MouseEvent& e) { if (cord_ < 0) return; mouse_ = e.position + getPosition().toFloat(); over_ = at (e.position); repaint(); }
void PatchBay::mouseUp (const MouseEvent& e) { if (cord_ < 0) return; const int i = at (e.position); if ((float) e.getDistanceFromDragStart() < 4.0f) { cord_ = carried_ = -1; repaint(); return; } put (i); }
void PatchBay::mouseMove (const MouseEvent& e) { const int i = at (e.position); if (i != over_) { over_ = i; repaint(); } }
void PatchBay::mouseExit (const MouseEvent&) { over_ = -1; repaint(); }
bool PatchBay::keyPressed (const KeyPress& k)
{
    if (k.getModifiers().isAnyModifierKeyDown()) return false; const auto go = [&] (float dx, float dy) { const auto m = middle (cursor_); int best = -1; float least = 1.0e9f; for (int i = 0; i < kCount; ++i) { const auto d = middle (i) - m; const float along = d.x * dx + d.y * dy, aside = std::abs (d.x * dy) + std::abs (d.y * dx); if (along > 2.0f && along + 2.5f * aside < least) { least = along + 2.5f * aside; best = i; } } if (best >= 0) { cursor_ = best; mouse_ = middle (best); repaint(); } };
    if (k.isKeyCode (KeyPress::leftKey)) go (-1, 0); else if (k.isKeyCode (KeyPress::rightKey)) go (1, 0); else if (k.isKeyCode (KeyPress::upKey)) go (0, -1); else if (k.isKeyCode (KeyPress::downKey)) go (0, 1); else if (k.isKeyCode (KeyPress::returnKey)) { if (cord_ < 0) take (cursor_); else put (cursor_); } else if (k.isKeyCode (KeyPress::escapeKey) && cord_ >= 0) { cord_ = carried_ = -1; repaint(); } else if (k.isKeyCode (KeyPress::deleteKey) || k.isKeyCode (KeyPress::backspaceKey)) { if (const int c = cordAt (kJacks[cursor_].from, kJacks[cursor_].index); c >= 0) f.set (kFrom[c], 0.0f); } else return false; return true;
}
String PatchBay::getTooltip()
{
    const int i = over_; if (i < 0) return {}; const auto& j = kJacks[i]; const auto name = [&] (bool from, int k) { return text (f.page.ctx.params()[(size_t) f.id (from ? kFrom[0] : kTo[0])].choices[(size_t) (k + (from ? 1 : 0))]); }; auto t = (j.from ? "Out: " : "In: ") + name (j.from, j.index); if (const int c = cordAt (j.from, j.index); c >= 0) t << (j.from ? ".  Goes to: " : ".  Comes from: ") << name (! j.from, j.from ? f.choice (kTo[c]) : f.choice (kFrom[c]) - 1); return t;
}

// ==== the sign of an amplifier
void AmpSign::words (std::vector<Print>& w) { const auto m = f.on (place.getCentreX(), place.getBottom()); w.push_back (f.print (f.lettered ("EG 2 and Gain"), { m.x, m.y - f.letter * 0.5f - 2.0f })); }
void AmpSign::paint (Graphics& g)
{
    sheetIn (*this, g); std::vector<Print> w; words (w); f.write (g, w[0], Colours::white.withAlpha (0.80f)); const auto m = f.on (place.getCentreX(), place.getY() + place.getHeight() * 0.36f); const float a = 17.0f * f.s; g.setColour (Colours::white.withAlpha (f.loud (0.55f))); Path p; p.addTriangle (m.x - a, m.y - a * 0.9f, m.x - a, m.y + a * 0.9f, m.x + a, m.y); g.strokePath (p, PathStrokeType (1.3f)); g.drawLine (m.x - a * 2.4f, m.y, m.x - a, m.y, 1.3f); g.drawLine (m.x + a, m.y, m.x + a * 2.4f, m.y, 1.3f); g.drawLine (m.x, m.y + a * 0.5f, m.x, w[0].r.getY() - 2.0f, 1.3f);
}
} // namespace device
