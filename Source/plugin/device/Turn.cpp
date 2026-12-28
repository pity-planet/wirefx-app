#include "Turn.h"
#include "Device.h"

using namespace juce;

namespace device
{
std::optional<double> parse (const mr::ParamSpec& s, const String& typed)
{
    using U = mr::Unit; auto t = typed.trim().toLowerCase().replace (String::fromUTF8 ("\xe2\x88\x92"), "-"); if (t.isEmpty()) return {};
    const auto within = [&s] (double v) { return jlimit ((double) s.min, (double) s.max, v); };
    if (s.unit == U::choice)
    {
        for (const bool whole : { true, false }) for (size_t i = 0; i < s.choices.size(); ++i) { const auto name = text (s.choices[i]).toLowerCase(); if (whole ? name == t : name.startsWith (t)) return (double) i; }
        return {};
    }
    if (s.unit == U::onOff) { if (t == "on" || t == "1") return 1.0; if (t == "off" || t == "0") return 0.0; return {}; }
    // A place between left and right, as it is shown: 45 L, R 20, C.
    if (s.unit == U::percent && s.min < 0.0f) { if (t == "c" || t == "center" || t == "centre" || t == "middle") return within (0.0); const auto word = t.removeCharacters ("0123456789.,-+% "); if (word == "l" || word == "left") return within (-std::abs (t.retainCharacters ("0123456789.").getDoubleValue())); if (word == "r" || word == "right") return within (std::abs (t.retainCharacters ("0123456789.").getDoubleValue())); }
    if (t.contains ("inf")) return t.startsWithChar ('-') ? within (s.min) : within (s.max);
    // A comma for the decimals, but not one between thousands: 1,5 and 1,200.
    if (t.containsChar (',')) { const auto behind = t.fromLastOccurrenceOf (",", false, false).initialSectionContainingOnly ("0123456789"); t = ! t.containsChar ('.') && t.indexOfChar (',') == t.lastIndexOfChar (',') && behind.length() != 3 ? t.replaceCharacter (',', '.') : t.removeCharacters (","); }
    int from = 0; while (from < t.length() && ! CharacterFunctions::isDigit (t[from])) ++from; if (from == t.length()) return {};
    if (from > 0 && t[from - 1] == '.') --from; const bool minus = t.substring (0, from).containsChar ('-'); const auto number = t.substring (from).initialSectionContainingOnly ("0123456789."), unit = t.substring (from + number.length()).trim();
    double v = number.getDoubleValue() * (minus ? -1.0 : 1.0);
    if (unit.startsWith ("k") && s.unit != U::milliseconds && s.unit != U::seconds && ! text (s.name).endsWith ("(kHz)")) v *= 1000.0;
    else if (s.unit == U::milliseconds && unit.startsWithChar ('s')) v *= 1000.0; else if (s.unit == U::seconds && unit.startsWith ("ms")) v *= 0.001;
    return within (v);
}

// ---- the field ------------------------------------------------------------------------
NumberField::NumberField()
{
    setFont (theme::strong (15.0f)); setJustification (Justification::centred); setSelectAllWhenFocused (true); setIndents (6, 0); setTitle ("Type a value");
    onReturnKey = [this] { close (true); }; onEscapeKey = [this] { close (false); }; onFocusLost = [this] { close (true); };
}
void NumberField::open (Component& over, Rectangle<int> area, const String& now, const String& range, std::function<void (const String&)> take, Component* back)
{
    was_ = now; take_ = std::move (take); back_ = back; setTextToShowWhenEmpty (range, theme::faint); setText (now, false); setTooltip (range);
    over.addAndMakeVisible (*this); setBounds (area.withSizeKeepingCentre (jmax (72, area.getWidth()), jmax (26, area.getHeight())).constrainedWithin (over.getLocalBounds())); toFront (false); open_ = true; grabKeyboardFocus(); selectAll();
}
void NumberField::close (bool take)
{
    if (! std::exchange (open_, false)) return; const auto typed = getText(); const auto fn = std::exchange (take_, {}); auto* const back = back_.getComponent();
    setVisible (false); if (back != nullptr && back->isShowing()) back->grabKeyboardFocus(); if (take && typed != was_ && fn) fn (typed);
}
void NumberField::paint (Graphics& g) { const auto a = getLocalBounds().toFloat(); theme::fill (g, a, theme::fieldRadius, theme::lifted); theme::keysHere (g, a, theme::fieldRadius); TextEditor::paint (g); }

// ---- the dial --------------------------------------------------------------------------
Turn::Turn() { setWantsKeyboardFocus (true); setPopupMenuEnabled (false); }

void Turn::oneStop() { for (auto* c : getChildren()) if (dynamic_cast<Label*> (c) != nullptr) c->setWantsKeyboardFocus (false); }
void Turn::resized() { Slider::resized(); oneStop(); }
void Turn::focusGained (FocusChangeType) { oneStop(); repaint(); }

void Turn::go (double v) { setValue (v, sendNotificationSync); }
void Turn::turnBy (float part)
{
    const double was = valueToProportionOfLength (getValue()), to = jlimit (0.0, 1.0, was + (double) part); go (proportionOfLengthToValue (to)); turned ((float) (to - was)); repaint();
}
void Turn::type (Component* over, Rectangle<int> area)
{
    if (! isEnabled()) return; if (over == nullptr && getTextBoxPosition() != NoTextBox) { showTextBox(); return; }
    if (over == nullptr) { over = getParentComponent() != nullptr ? getParentComponent() : this; const auto n = number().isEmpty() ? getLocalBounds().toFloat() : number(); area = over->getLocalArea (this, n.toNearestInt()); }
    if (field_ == nullptr) field_ = std::make_unique<NumberField>();
    field_->open (*over, area, getTextFromValue (getValue()), range, [this] (const String& t) { if (t.containsAnyOf ("0123456789") || t.containsIgnoreCase ("inf") || t.trim().equalsIgnoreCase ("c")) go (getValueFromText (t)); }, this);
}

void Turn::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; }
    if (! pulled()) { Slider::mouseDown (e); return; } if (! isEnabled()) return;
    if (isRotary()) grabKeyboardFocus(); down_ = true; moved_ = false; last_ = e.position; before_ = getValue(); held (true);
}
void Turn::mouseDrag (const MouseEvent& e)
{
    if (! pulled()) { Slider::mouseDrag (e); return; }
    if (! down_) return; if (! moved_) { if ((float) e.getDistanceFromDragStart() < kDead) return; moved_ = true; last_ = e.position; return; }
    const float way = (last_.y - e.position.y) + (e.position.x - last_.x); last_ = e.position; if (way != 0.0f) turnBy (way / (e.mods.isShiftDown() ? 10.0f * kWay : kWay));
}
void Turn::mouseUp (const MouseEvent& e)
{
    if (! pulled()) { Slider::mouseUp (e); return; } if (! down_) return;
    down_ = false; held (false); if (! moved_ && e.eventComponent == this && e.getNumberOfClicks() < 2 && number().expanded (2.0f, 4.0f).contains (e.position)) type();
}
void Turn::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (isEnabled() && std::abs (w.deltaY) > 0.0f) turnBy ((w.deltaY > 0.0f ? 0.02f : -0.02f) * (e.mods.isShiftDown() ? 0.1f : 1.0f) * jlimit (0.25f, 1.0f, std::abs (w.deltaY) * 4.0f));
}
bool Turn::keyPressed (const KeyPress& k)
{
    if (! isEnabled()) return false; if (k.isKeyCode (KeyPress::escapeKey) && down_) { down_ = false; go (before_); held (false); return true; }
    const float fine = k.getModifiers().isShiftDown() ? 0.1f : 1.0f; if (k.getModifiers().isAltDown() || k.getModifiers().isCommandDown()) return false;
    if (k.isKeyCode (KeyPress::upKey) || k.isKeyCode (KeyPress::rightKey)) turnBy (0.02f * fine); else if (k.isKeyCode (KeyPress::downKey) || k.isKeyCode (KeyPress::leftKey)) turnBy (-0.02f * fine);
    else if (k.isKeyCode (KeyPress::pageUpKey)) turnBy (0.1f); else if (k.isKeyCode (KeyPress::pageDownKey)) turnBy (-0.1f); else if (k.isKeyCode (KeyPress::homeKey)) turnBy (-1.0f); else if (k.isKeyCode (KeyPress::endKey)) turnBy (1.0f);
    else if ((k.isKeyCode (KeyPress::deleteKey) || k.isKeyCode (KeyPress::backspaceKey)) && isDoubleClickReturnEnabled()) { const double was = valueToProportionOfLength (getValue()); go (getDoubleClickReturnValue()); turned ((float) (valueToProportionOfLength (getValue()) - was)); }
    else if (k.isKeyCode (KeyPress::returnKey)) type();
    else return false; return true;
}
} // namespace device
