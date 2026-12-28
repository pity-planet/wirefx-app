#include "Device.h"
#include "Relevance.h"
#include "../Light.h"

#include <unordered_map>

using namespace juce;
using theme::font;
using theme::strong;

namespace device
{
String text (const std::string& s) { return String::fromUTF8 (s.c_str()); }
bool isDial (const mr::ParamSpec& s) { return s.unit != mr::Unit::choice && s.unit != mr::Unit::onOff; }
bool isSwitch (const mr::ParamSpec& s) { return s.unit == mr::Unit::onOff || (s.unit == mr::Unit::choice && s.choices.size() == 2 && text (s.choices[0]).equalsIgnoreCase ("off") && text (s.choices[1]).equalsIgnoreCase ("on")); }
// A place between left and right, and a length whose unit stands in its name.
static bool sideways (const mr::ParamSpec& s) { return s.unit == mr::Unit::percent && s.min <= -100.0f && s.max >= 100.0f && (text (s.name).containsWholeWordIgnoreCase ("pan") || text (s.name).equalsIgnoreCase ("balance")); }
static String unitIn (const mr::ParamSpec& s) { if (s.unit != mr::Unit::none) return {}; const auto n = text (s.name); return n.endsWith (" cm") || n.endsWith ("(cm)") ? "cm" : n.endsWith ("(kHz)") ? "kHz" : ""; }

String shownName (const Context& c, int p)
{
    static const std::map<std::pair<String, String>, String> shorter { [] { std::map<std::pair<String, String>, String> m; const struct { const char *id, *param, *word; } all[] {
#include "ShortNames.inc"
        { "", "", "" } }; for (const auto& a : all) m[{ a.id, a.param }] = a.word; return m; }() };
    const auto& ps = c.params(); const auto& s = ps[(size_t) p]; const auto& id = c.info().id; for (const String& where : { String (id), String() }) if (const auto i = shorter.find ({ where, where.isEmpty() ? text (s.name) : String (s.id) }); i != shorter.end()) return i->second;
    auto n = text (s.name); for (int a = n.indexOfChar ('('); a > 0; a = n.indexOfChar ('(')) { const int b = n.indexOfChar (a, ')'); n = (n.substring (0, a).trimEnd() + (b > 0 ? n.substring (b + 1) : String())).trim(); } if (n.endsWith (" cm")) n = n.dropLastCharacters (3);
    const int gate = relevance::channelOf (id, ps); if (gate < 0 || gate == p || ! relevance::ofChannel (id, ps, gate, p)) return n;
    // How a panel marks the knobs of a channel: with its word, with the first letter and the number of it (R1), or as Channel 1, Ch 1, Channel A.
    const auto& g = ps[(size_t) gate]; const int at = roundToInt (c.get (gate) - g.min); if (! isPositiveAndBelow (at, (int) g.choices.size())) return n; const auto plays = text (g.choices[(size_t) at]).upToFirstOccurrenceOf (" (", false, false).trim(); StringArray marks { plays }; const auto first = plays.upToFirstOccurrenceOf (" ", false, false), last = plays.fromLastOccurrenceOf (" ", false, false), number = String (at + 1);
    if (first != plays) { bool own = true; for (int i = 0; i < (int) g.choices.size(); ++i) own = own && (i == at || ! text (g.choices[(size_t) i]).containsWholeWordIgnoreCase (first)); if (own && ! first.containsOnly ("0123456789")) marks.add (first); if (last.containsOnly ("0123456789")) marks.add (first.substring (0, 1) + last); }
    for (const auto& k : { number, plays }) if (k == number || k.length() == 1) { marks.add ("Channel " + k); marks.add ("Ch " + k); } const auto named = [] (String t) { if (t.endsWithIgnoreCase (" ch.")) t = t.dropLastCharacters (4); return t.substring (0, 1).toUpperCase() + t.substring (1); };
    for (const auto& m : marks) { if (n.length() > m.length() + 2 && n.startsWithIgnoreCase (m + " ")) return named (n.substring (m.length() + 1).trim()); if (n.length() > m.length() + 2 && n.endsWithIgnoreCase (" " + m)) return named (n.dropLastCharacters (m.length() + 1).trim()); }
    // Bass 2 & 3: one knob for two channels.
    if (const auto front = n.trimCharactersAtEnd ("0123456789& "); front.isNotEmpty() && n.substring (front.length()).containsWholeWord (number)) return named (front); return n;
}

String format (const mr::ParamSpec& s, double v)
{
    using U = mr::Unit;
    const auto num = [] (double x) { const double a = std::abs (x); return a >= 100 ? String (roundToInt (x)) : String (x, a >= 10 ? 1 : 2).replace ("-0.00", "0.00"); };
    switch (s.unit)
    {
        case U::percent:      if (sideways (s)) { const int n = roundToInt (v); return n == 0 ? String ("C") : String (std::abs (n)) + (n < 0 ? " L" : " R"); } return String (roundToInt (v)) + " %";
        case U::decibel:      return String (v, 1) + " dB";
        case U::hertz:        return v >= 1000 ? String (v / 1000, 2) + " kHz" : num (v) + " Hz";
        case U::milliseconds: return v >= 1000 ? String (v / 1000, 2) + " s" : num (v) + " ms";
        case U::seconds:      return num (v) + " s";
        case U::semitones:    return String (v, 1) + " st";
        case U::cents:        return String (roundToInt (v)) + " ct";
        case U::ratio:        return num (v) + " : 1";
        case U::degrees:      return String (roundToInt (v)) + theme::ko ("°");
        case U::bpm:          return String (v, 1) + " BPM";
        case U::choice:       return isPositiveAndBelow (roundToInt (v), (int) s.choices.size()) ? text (s.choices[(size_t) roundToInt (v)]) : String();
        case U::onOff:        return v >= 0.5 ? "On" : "Off";
        case U::none:         break;
    }
    const auto unit = unitIn (s); return (s.max - s.min > 30 ? num (v) : String (v, 1)) + (unit.isEmpty() ? unit : " " + unit);
}

int Context::find (const char* n) const
{
    for (size_t i = 0; i < params().size(); ++i) if (params()[i].id == n || text (params()[i].name).equalsIgnoreCase (n)) return (int) i;
    return -1;
}
int Context::findAny (std::initializer_list<const char*> l) const { for (const auto* n : l) if (const int i = find (n); i >= 0) return i; return -1; }
float Context::proportion (int p) const { const auto& s = params()[(size_t) p]; return s.max > s.min ? std::pow (jlimit (0.0f, 1.0f, (get (p) - s.min) / (s.max - s.min)), s.skew) : 0.0f; }
void Context::setProportion (int p, float v) const { const auto& s = params()[(size_t) p]; set (p, s.min + (s.max - s.min) * std::pow (jlimit (0.0f, 1.0f, v), 1.0f / jmax (0.01f, s.skew))); }

// On a device with several machines the same place of the dial means another time for each.
String said (const Context& c, int p)
{
    const auto& s = c.params()[(size_t) p]; if (s.id != "decay" || s.unit != mr::Unit::none || ! c.readout) return {}; const float v = c.readout ((s.name + ", s").c_str()); if (std::isnan (v)) return {};
    return v > 9000.0f ? String ("held") : v < 0.9995f ? String (roundToInt (1000.0f * v)) + " ms" : String (v, v < 9.995f ? 2 : 1) + " s";
}

// ---- knob ---------------------------------------------------------------------------
static constexpr float kFrom = MathConstants<float>::pi * 1.25f, kTo = MathConstants<float>::pi * 2.75f;
static constexpr float kReads = 19.0f;                 // from this radius on a dial has its number in it

Knob::Knob (DeviceView& o, int p) : owner_ (o), param_ (p)
{
    const auto& s = o.ctx.params()[(size_t) p];
    setSliderStyle (Slider::RotaryHorizontalVerticalDrag); setRotaryParameters (kFrom, kTo, true);
    setNormalisableRange ({ (double) s.min, (double) jmax (s.max, s.min + 1.0e-6f), 0.0, (double) jmax (0.01f, s.skew) });
    setTextBoxStyle (Slider::NoTextBox, false, 0, 0); setDoubleClickReturnValue (true, s.def); setTitle (text (s.name));
    textFromValueFunction = [&s] (double v) { return format (s, v); }; valueFromTextFunction = [this, &s] (const String& t) { return parse (s, t).value_or (getValue()); }; range = format (s, s.min) + " to " + format (s, s.max);
    onMenu = [this] { if (owner_.ctx.menu) owner_.ctx.menu (param_); };
    shown = shownName (o.ctx, p); sync(); turn_.snap ((float) valueToProportionOfLength (getValue()));
    onValueChange = [this] { owner_.ctx.set (param_, (float) getValue()); owner_.valuesChanged(); owner_.repaint(); };
}
void Knob::sync() { if (! inHand()) { setValue (owner_.ctx.get (param_), dontSendNotification); repaint(); } }
void Knob::mouseEnter (const MouseEvent& e) { lift_.target = 1.0f; Slider::mouseEnter (e); }
void Knob::mouseExit (const MouseEvent& e)  { if (! inHand()) lift_.target = 0.0f; Slider::mouseExit (e); }
void Knob::held (bool on) { if (on) { lift_.target = 1.6f; hold_ = 0.8f; owner_.touched = param_; } else lift_.target = isMouseOver() ? 1.0f : 0.0f; }
void Knob::turned (float by) { owner_.nudge += by; owner_.touched = param_; hold_ = 0.8f; if (! inHand()) lift_.target = 1.0f; }
void Knob::focusGained (FocusChangeType c) { if (c == focusChangedByTabKey) { owner_.touched = param_; hold_ = 0.8f; } repaint(); }      // its value stands on the large scale
// How wide words are, remembered: a card asks for the same ones again and again until everything on it has its place.
static float measure (const String& t, float height, bool strongly = true)
{
    static std::unordered_map<String, float> kept; if (kept.size() > 8000) kept.clear(); const auto [i, fresh] = kept.try_emplace (t + (strongly ? "|s" : "|") + String (roundToInt (height * 10.0f)), 0.0f); if (fresh) i->second = GlyphArrangement::getStringWidth (strongly ? strong (height) : font (height), t); return i->second;
}
// A name in two lines, broken where both are as short as they can be. A number stays with its word: Channel 1, not Channel and 1 Volume.
static std::pair<String, String> halves (const String& s, float height)
{
    std::pair<String, String> best { s, {} }; float least = measure (s, height); for (int i = s.indexOfChar (' '); i > 0; i = s.indexOfChar (i + 1, ' ')) { const auto a = s.substring (0, i), b = s.substring (i + 1); if (const float w = jmax (measure (a, height), measure (b, height)) + (CharacterFunctions::isDigit (b[0]) ? 14.0f : 0.0f); w < least) { least = w; best = { a, b }; } } return best;
}
static constexpr float kAside = 3.0f;                  // at each side of a name: the white field of the chosen one is that much wider
float Knob::width (const String& name, int lines, bool least)
{
    // Several words down to 0.9 of their width; a single long one, which cannot be broken, a little more.
    const auto one = [&] (const String& s) { return measure (s, 13.0f) * (! least ? 1.0f : s.containsChar (' ') ? 0.9f : 0.84f); }; if (lines < 2) return one (name) + 2.0f * kAside; const auto [a, b] = halves (name, 13.0f); return jmax (one (a), one (b)) + 2.0f * kAside;
}
bool Knob::whole() const { const float room = (float) getWidth() + 0.5f; return width (shown, 1, true) <= room || (lines > 1 && width (shown, 2, true) <= room); }

static float valueHeight (float room) { return jlimit (12.0f, 16.0f, room * 0.29f); }
// With its unit, and short: what does not fit into the dial loses digits behind the point first. The large scale has all of them.
String Knob::reading (float room) const
{
    const auto& s = owner_.ctx.params()[(size_t) param_]; const bool small = room < 44.0f; if (const auto time = said (owner_.ctx, param_); time.isNotEmpty()) return small ? time.removeCharacters (" ") : time;
    auto [digits, unit] = valueParts (s, getValue()); if (digits.isEmpty()) return unit; unit = unit.replace (": 1", ":1"); if (unit == "BPM") unit = {}; const auto gap = small || unit.startsWithChar (':') || unit == theme::ko ("°") || unit.isEmpty() ? "" : " "; const double v = digits.getDoubleValue(); String t;
    for (int places = digits.containsChar ('.') ? digits.fromFirstOccurrenceOf (".", false, false).length() : 0; places >= 0; --places) { auto n = places > 0 ? String (v, places).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") : String (roundToInt (v)); if (n == "-0") n = "0"; t = n + gap + unit; if (measure (t, valueHeight (room)) <= room * 1.55f || (places == 1 && std::abs (v) < 1.0)) break; } return t;
}
Rectangle<float> Knob::number() const
{
    auto a = getLocalBounds().toFloat(); if (! big && showName) a.removeFromBottom (foot()); const float room = jmin (a.getWidth(), a.getHeight()) * 0.5f - 2.0f; if (room <= kReads || real) return {};
    // The value stands in the open part of the ring, where the needle never goes. What is wider than that stands a little lower, below the ends of the ring.
    const auto c = a.getCentre(); const float w = measure (reading (room), valueHeight (room)); return Rectangle<float> (jmin (a.getWidth(), jmax (room * 1.5f, w + 6.0f)), room * 0.36f).withCentre ({ c.x, c.y + room * (w > room * 1.2f ? 0.84f : 0.72f) });
}
void Knob::advance (float dt)
{
    turn_.target = (float) valueToProportionOfLength (getValue());
    if (inHand()) turn_.snap (turn_.target); // under the hand it follows at once
    // What was touched keeps its value in sight for 0.8 s.
    if (! inHand() && hold_ > 0.0f && (hold_ -= dt) <= 0.0f) { if (! isMouseOver()) lift_.target = 0.0f; if (owner_.touched == param_) owner_.touched = -1; repaint(); }
    if (lift_.moving() || turn_.moving()) { lift_.step (dt); turn_.step (dt); repaint(); }
}
void Knob::paint (Graphics& g)
{
    auto a = getLocalBounds().toFloat(); const auto& range = owner_.ctx.params()[(size_t) param_]; const float v = turn_.value, zero = range.min < 0.0f && range.max > 0.0f ? (float) valueToProportionOfLength (0.0) : 0.0f, lit = owner_.on() ? 1.0f : theme::asleep();
    const float letters = this->letters(); auto name = big ? Rectangle<float>() : a.removeFromBottom (foot());
    const float room = jmin (a.getWidth(), a.getHeight()) * 0.5f - 2.0f; const auto c = a.getCentre();
    if (real)
    {
        const auto print = owner_.skin.print; const int n = room > 26.0f ? 11 : 7; for (int i = 0; i < n; ++i) { const float t = (float) i / (float) (n - 1), at = kFrom + t * (kTo - kFrom); g.setColour (print.withAlpha ((t >= jmin (zero, v) - 0.02f && t <= jmax (zero, v) + 0.02f ? 0.95f : 0.35f) * lit)); g.drawLine ({ c.getPointOnCircumference (room * 0.86f, at), c.getPointOnCircumference (room, at) }, 1.8f); }
        material::cap (g, c, room * 0.74f, kFrom + jlimit (0.0f, 1.0f, v) * (kTo - kFrom), owner_.skin, lift_.value); if (! showName) return; const float show = jlimit (0.0f, 1.0f, lift_.value);
        const auto label = [&] (const String& s, float alpha, bool strongly) { g.setColour (print.withAlpha (alpha)); g.setFont (strongly ? strong (letters) : font (letters)); g.drawFittedText (s, name.toNearestInt(), Justification::centred, 1, 0.7f); }; if (show < 0.5f) label (shown, 0.92f * lit, false); else label (format (range, getValue()), 1.0f, true); return;
    }
    const float show = jlimit (0.0f, 1.0f, lift_.value); theme::dial (g, c, room, v, zero, lit, std::isnan (range.edge) ? -1.0f : (float) valueToProportionOfLength ((double) range.edge));
    if (hasKeyboardFocus (true)) { g.setColour (theme::ink); g.drawEllipse (Rectangle<float> (room * 2.0f, room * 2.0f).withCentre (c).expanded (1.0f), 1.5f); }
    if (room > kReads) theme::write (g, reading (room), number(), strong (valueHeight (room)), Colours::white.withAlpha ((0.86f + 0.14f * show) * lit), Justification::centred);
    if (! showName) return; const bool strongly = chosen || show > 0.5f, tight = lines < 2 && 0.7f * measure (shown, letters) > name.getWidth() - 2.0f * kAside; const float size = tight ? 11.0f : letters; const auto f = strongly ? strong (size) : font (size);      // tight: a small dial on the page of an instrument
    // One line where one does, and in a row where another name needs two it stands in the first.
    const auto [first, second] = lines > 1 && width (shown, 1, true) > name.getWidth() + 0.5f ? halves (shown, letters) : std::pair (shown, String()); const float each = lines > 1 ? 14.0f : letters + 2.0f; name = name.withTrimmedTop (2.0f).withHeight (each * (second.isEmpty() ? 1.0f : 2.0f) + 2.0f);
    if (chosen) { const float w = jmin (name.getWidth(), jmax (measure (first, size, strongly), measure (second, size, strongly)) + 16.0f); theme::fill (g, name.withSizeKeepingCentre (w, name.getHeight() + (second.isEmpty() ? 1.0f : 0.0f)), 9.0f, Colours::white.withAlpha (lit)); }
    g.setColour (chosen ? theme::night : Colours::white.withAlpha ((0.84f + 0.16f * show) * lit)); g.setFont (f); auto rows = name.reduced (kAside, 1.0f); for (const auto& t : { first, second }) if (t.isNotEmpty()) g.drawFittedText (t, rows.removeFromTop (each).toNearestInt(), Justification::centred, 1, tight ? 0.6f : 0.7f);
}

// ---- selector -------------------------------------------------------------------------
Selector::Selector (DeviceView& o, int p) : owner_ (o), param_ (p) { setMouseCursor (MouseCursor::PointingHandCursor); setTitle (text (o.ctx.params()[(size_t) p].name)); shown = shownName (o.ctx, p); setWantsKeyboardFocus (true); setMouseClickGrabsKeyboardFocus (false); sync(); slide_.snap ((float) now_); }
int Selector::count() const { const auto& s = owner_.ctx.params()[(size_t) param_]; return s.unit == mr::Unit::onOff ? 2 : (int) s.choices.size(); }
String Selector::label (int i) const { const auto& s = owner_.ctx.params()[(size_t) param_]; return s.unit == mr::Unit::onOff ? String (i == 0 ? "Off" : "On") : text (s.choices[(size_t) i]); }
void Selector::sync() { now_ = jlimit (0, jmax (0, count() - 1), roundToInt (owner_.ctx.get (param_))); slide_.target = (float) now_; repaint(); }
void Selector::advance (float dt) { if (slide_.moving()) { slide_.step (dt); repaint(); } }
float Selector::letters() const { return lead && beside ? 14.0f : lead ? 13.0f : 12.5f; }
static float wide (const String& t, float height, bool strongly = false) { return std::ceil (measure (t, height, strongly)); }
bool Selector::toggles() const { return showName && isSwitch (owner_.ctx.params()[(size_t) param_]); }
float Selector::keyed (int i) const { const float w = wide (label (i), letters(), true); return beside ? jmax (72.0f, w + 28.0f) : jmax (50.0f, w + 20.0f); }      // one key of the channel
float Selector::wants (bool keys) const
{
    if (toggles()) return jmax (96.0f, wide (shown, 14.0f) + 56.0f); float sum = 0.0f, most = 0.0f; for (int i = 0; i < count(); ++i) { sum += keyed (i); most = jmax (most, wide (label (i), letters(), true)); }
    const float name = showName ? wide (shown, 12.5f) : 0.0f, w = lead ? sum + 6.0f : keys && count() <= 4 ? jmax (30.0f, most + 14.0f) * (float) count() + 6.0f : most + 46.0f; return beside ? w + 12.0f + wide (shown, 14.0f) : jmax (w, name);
}
bool Selector::spread() const
{
    const int n = count(); const float w = field().getWidth() - 6.0f; if (n < 1 || n > (lead ? 6 : 4)) return false; float need = 0.0f; if (lead) for (int i = 0; i < n; ++i) need += keyed (i); else { for (int i = 0; i < n; ++i) need = jmax (need, wide (label (i), letters(), true) + 10.0f); need *= (float) n; } return need <= w + 1.0f;
}
bool Selector::whole() const { if (toggles()) return wide (shown, 14.0f) <= (float) getWidth() - 47.0f; if (showName && ! beside && 0.9f * wide (shown, 12.5f) > (float) getWidth()) return false; if (spread()) return true; float most = 0.0f; for (int i = 0; i < count(); ++i) most = jmax (most, wide (label (i), letters(), true)); return 0.9f * most <= field().getWidth() - 38.0f; }
Rectangle<float> Selector::field() const
{
    auto a = getLocalBounds().toFloat(); if (toggles()) return a.removeFromLeft (40.0f).withSizeKeepingCentre (40.0f, 24.0f); if (beside) return a.withWidth (a.getWidth() - 12.0f - wide (shown, 14.0f)); if (showName) a.removeFromBottom (17.0f); return a.withSizeKeepingCentre (a.getWidth(), jmin (30.0f, a.getHeight()));
}
Rectangle<float> Selector::key (int i) const
{
    const auto f = field().reduced (3.0f); const int n = jmax (1, count()); if (! lead) { const float w = f.getWidth() / (float) n; return f.withX (f.getX() + w * (float) i).withWidth (w); }
    float x = f.getX(), sum = 0.0f; for (int k = 0; k < n; ++k) { sum += keyed (k); if (k < i) x += keyed (k); } const float more = jmax (0.0f, f.getWidth() - sum) / (float) n; return f.withX (x + more * (float) i).withWidth (keyed (i) + more);      // what is left goes to all of them alike
}
void Selector::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { if (owner_.ctx.menu) owner_.ctx.menu (param_); return; }
    if (toggles()) { pick (1 - now_); return; } if (! spread()) { list(); return; } const int n = count(); int at = 0; while (at < n - 1 && e.position.x >= key (at).getRight()) ++at; if (lead ? ! beside || e.position.x < field().getRight() : true) pick (n == 2 && ! lead ? 1 - now_ : at);
}
void Selector::pick (int i) { owner_.ctx.set (param_, (float) i); sync(); owner_.valuesChanged(); owner_.repaint(); }
void Selector::list()
{
    PopupMenu m; for (int i = 0; i < count(); ++i) m.addItem (i + 1, label (i), true, i == now_);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withInitiallySelectedItem (now_ + 1), [safe = SafePointer<Selector> (this)] (int r) { if (safe != nullptr && r > 0) safe->pick (r - 1); });
}
bool Selector::keyPressed (const KeyPress& k)
{
    if (k.getModifiers().isAnyModifierKeyDown()) return false; const int last = count() - 1; int to = now_;
    if (k.isKeyCode (KeyPress::returnKey)) { if (! spread() && ! toggles()) { list(); return true; } to = now_ < last ? now_ + 1 : 0; }
    else if (k.isKeyCode (KeyPress::leftKey) || k.isKeyCode (KeyPress::upKey)) --to; else if (k.isKeyCode (KeyPress::rightKey) || k.isKeyCode (KeyPress::downKey)) ++to; else if (k.isKeyCode (KeyPress::homeKey)) to = 0; else if (k.isKeyCode (KeyPress::endKey)) to = last; else return false;
    if (to = jlimit (0, jmax (0, last), to); to != now_) pick (to); return true;
}
void Selector::paint (Graphics& g)
{
    const auto f = field(); const int n = count(); const float r = f.getHeight() * 0.5f, lit = owner_.on() ? 1.0f : theme::asleep(); const bool pale = owner_.skin.print.getPerceivedBrightness() < 0.5f && ! onDark; const auto on = pale ? theme::night : Colours::white, off = pale ? Colours::white : theme::night;
    if (toggles())
    {
        // The same switch as everywhere in the app; pressing its name moves it as well.
        const float t = jlimit (0.0f, 1.0f, slide_.value); theme::fill (g, f, r, on.withAlpha ((0.26f + 0.74f * t) * lit)); if (t < 0.5f) theme::edged (g, f, r, lit); g.setColour (t > 0.5f ? off : on.withAlpha (lit)); g.fillEllipse (Rectangle<float> (20.0f, 20.0f).withCentre ({ f.getX() + 12.0f + 16.0f * t, f.getCentreY() }));
        g.setColour (on.withAlpha ((now_ != 0 ? 1.0f : 0.84f) * lit)); g.setFont (font (14.0f)); const auto a = getLocalBounds().toFloat().withTrimmedLeft (48.0f); g.drawFittedText (shown, a.toNearestInt(), Justification::centredLeft, a.getHeight() > 34.0f ? 2 : 1, 0.75f); if (hasKeyboardFocus (false)) theme::keysHere (g, getLocalBounds().toFloat(), 8.0f); return;
    }
    theme::fill (g, f, r, on.withAlpha (0.12f)); theme::edged (g, f, r, lit);
    if (spread())
    {
        const float at = jlimit (0.0f, (float) jmax (0, n - 1), slide_.value), part = at - std::floor (at); const auto a = key ((int) at), b = key (jmin (n - 1, (int) at + 1)); theme::fill (g, a.withX (a.getX() + (b.getX() - a.getX()) * part).withWidth (a.getWidth() + (b.getWidth() - a.getWidth()) * part), r - 3.0f, on.withAlpha (lit));
        for (int i = 0; i < n; ++i) theme::write (g, label (i), key (i), i == now_ ? strong (letters()) : font (letters()), i == now_ ? off : on.withAlpha (0.84f * lit), Justification::centred);
    }
    else
    {
        g.setColour (on.withAlpha (lit)); g.setFont (strong (letters())); g.drawFittedText (n > 0 ? label (now_) : String(), f.reduced (13.0f, 0).withTrimmedRight (12.0f).toNearestInt(), Justification::centredLeft, 1, 0.75f);
        Path v; const float x = f.getRight() - 15.0f, y = f.getCentreY(); v.startNewSubPath (x - 3.5f, y - 1.8f); v.lineTo (x, y + 1.8f); v.lineTo (x + 3.5f, y - 1.8f); g.setColour (on.withAlpha (0.84f)); g.strokePath (v, PathStrokeType (1.5f));
    }
    if (hasKeyboardFocus (false)) theme::keysHere (g, f, r);
    if (beside) theme::write (g, shown, getLocalBounds().toFloat().withTrimmedLeft (f.getRight() + 12.0f), font (14.0f), theme::faint.withMultipliedAlpha (lit)); else if (showName) { g.setColour (on.withAlpha (0.84f * lit)); g.setFont (font (12.5f)); g.drawFittedText (shown, getLocalBounds().removeFromBottom (16), Justification::centred, 1, 0.7f); }
}

// ---- foot switch ------------------------------------------------------------------------
void FootSwitch::mouseDown (const MouseEvent&) { press_.target = 1.0f; if (owner_.ctx.setEnabled) owner_.ctx.setEnabled (! owner_.on()); }
void FootSwitch::mouseUp (const MouseEvent&)   { press_.target = 0.0f; }
void FootSwitch::advance (float dt)            { if (press_.moving()) { press_.step (dt); repaint(); } }
void FootSwitch::paint (Graphics& g)
{
    const auto a = getLocalBounds().toFloat(); const float p = jlimit (0.0f, 1.0f, press_.value); const auto dark = Colours::black.withAlpha (0.30f + 0.18f * p);
    if (shape == Shape::round) { material::button (g, a.getCentre(), jmin (a.getWidth(), a.getHeight()) * 0.42f, p); return; }
    // The plate of a compact pedal, and the square key of a screamer: the shape alone tells which is which.
    const auto in = a.reduced (1.0f + 2.0f * p); if (shape == Shape::plate) { theme::fill (g, in, in.getWidth() * 0.06f, dark); theme::fill (g, in.reduced (in.getWidth() * 0.075f), in.getWidth() * 0.045f, dark); } else { theme::fill (g, in, in.getWidth() * 0.14f, Colours::white.withAlpha (0.86f - 0.2f * p)); theme::ring (g, in.reduced (in.getWidth() * 0.12f), in.getWidth() * 0.09f, Colours::black.withAlpha (0.25f), 1.5f); }
}

// ---- view -------------------------------------------------------------------------------
DeviceView::DeviceView (Context c) : ctx (std::move (c)), skin (material::skinFor (ctx.info()))
{
    pop_.stiffness = 340.0f; pop_.damping = 19.0f; pop_.snap (1.0f);
    power_.stiffness = 260.0f; power_.damping = 30.0f; power_.snap (on() ? 1.0f : 0.0f);
}
Knob& DeviceView::knob (int p) { auto& k = knobs_[p]; if (k == nullptr) { k = std::make_unique<Knob> (*this, p); addAndMakeVisible (*k); shown_.insert (p); } return *k; }
Selector& DeviceView::selector (int p) { auto& s = selectors_[p]; if (s == nullptr) { s = std::make_unique<Selector> (*this, p); addAndMakeVisible (*s); shown_.insert (p); } return *s; }
FootSwitch& DeviceView::footSwitch() { if (foot_ == nullptr) { foot_ = std::make_unique<FootSwitch> (*this); addAndMakeVisible (*foot_); } return *foot_; }
std::vector<int> DeviceView::details() const { std::vector<int> r; for (int i = 0; i < (int) ctx.params().size(); ++i) { if (i == ctx.mix) continue; const auto k = knobs_.find (i); const auto q = selectors_.find (i); if (shown_.count (i) == 0 || (k != knobs_.end() && ! k->second->isVisible()) || (q != selectors_.end() && ! q->second->isVisible())) r.push_back (i); } return r; }
void DeviceView::refresh() { for (auto& [p, k] : knobs_) k->sync(); for (auto& [p, s] : selectors_) s->sync(); valuesChanged(); repaint(); }
void DeviceView::pop() { pop_.value = 0.90f; pop_.velocity = 0.0f; pop_.target = 1.0f; }

void DeviceView::tick (float dt)
{
    const auto follow = [dt] (float& v, float now) { v += (now - v) * (1.0f - std::exp (-dt / (now > v ? 0.015f : 0.16f))); };
    follow (in_, ctx.levelIn ? ctx.levelIn() : 0.0f); follow (out_, ctx.levelOut ? ctx.levelOut() : 0.0f);
    power_.target = on() ? 1.0f : 0.0f; const bool live = power_.moving(); power_.step (dt);
    if (pop_.moving())
    {
        pop_.step (dt); const auto c = getBounds().toFloat().getCentre();
        setTransform (pop_.moving() ? AffineTransform::scale (pop_.value, pop_.value, c.x, c.y) : AffineTransform()); setAlpha (jlimit (0.0f, 1.0f, (pop_.value - 0.88f) / 0.08f));
    }
    for (auto& [p, k] : knobs_) k->advance (dt);
    for (auto& [p, s] : selectors_) s->advance (dt);
    if (foot_ != nullptr) foot_->advance (dt);
    if (animate (dt) || live) repaint();
}
void DeviceView::resized() { body_ = {}; if (! getLocalBounds().isEmpty()) layout(); }
void DeviceView::paint (Graphics& g)
{
    const float scale = jlimit (1.0f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor()); const int w = jmax (1, roundToInt ((float) getWidth() * scale)), h = jmax (1, roundToInt ((float) getHeight() * scale));
    if (body_.isNull() || body_.getWidth() != w || body_.getHeight() != h) { body_ = Image (Image::ARGB, w, h, true); Graphics b (body_); b.addTransform (AffineTransform::scale (scale)); paintBody (b); }
    g.drawImage (body_, getLocalBounds().toFloat()); paintLive (g);
}
void DeviceView::nameplate (Graphics& g, Rectangle<float> a, float h, Justification j) const
{
    const auto t = text (ctx.info().name).toUpperCase(); g.setFont (strong (h).withExtraKerningFactor (0.09f)); const bool dark = skin.print.getPerceivedBrightness() < 0.5f;
    g.setColour ((dark ? Colours::white : Colours::black).withAlpha (0.35f)); g.drawFittedText (t, a.translated (0.0f, 1.0f).toNearestInt(), j, 2, 0.7f); // engraved
    g.setColour (skin.print); g.drawFittedText (t, a.toNearestInt(), j, 2, 0.7f);
}

const Card& cardOf (const mr::EffectDef& d)
{
    static std::map<std::string, std::pair<mr::EffectDef, Card>> kept; const auto i = kept.find (d.info.id); if (i != kept.end()) return i->second.second;
    auto& [def, c] = kept[d.info.id]; def = d; c.def = &def; c.one = mr::OneMix::of (d.info); if (! c.one.any()) return c;
    auto& all = def.info.params; if (c.one.own >= 0 && all[(size_t) c.one.own].unit == mr::Unit::percent) { c.mix = c.one.own; all[(size_t) c.mix].name = "Mix"; return c; }
    mr::OneMix::Values usual; for (const auto& p : d.info.params) usual.push_back (p.def); c.made = true; c.mix = (int) all.size(); all.push_back ({ "onemix", "Mix", mr::Unit::percent, 0.0f, 100.0f, 100.0f * c.one.read (d.info, usual, 1.0f) }); return c;
}

std::unique_ptr<DeviceView> DeviceView::create (Context c) { return makeUnit (std::move (c)); }
} // namespace device
