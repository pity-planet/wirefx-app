#pragma once
// The page of an instrument: how it is built, and everything that can be made inside it. It takes the place of the card when "All
// settings" is pressed, so nothing of the rig is covered. Every page has the same frame: the name and the parts of the page at the
// top, the keys below. Its first part is the panel of the real machine (Front.h), its last part shows every dial there is. What lies between
// is the instrument's own.
//
//   lines and bars      the colour of the instrument, pale: what it does
//   white               what is chosen, and where it stands just now
//   numbers in a field  are pulled up and down, like a dial; the wheel and a double-click do the same as there
#include "Device.h"
#include "KeyStrip.h"
#include "Reaction.h"

namespace device
{
class Front; struct Sheet;
class Page : public DeviceView
{
public:
    Page (Context, juce::StringArray parts);
    ~Page() override;
    float aspect() const override { return 0.0f; }
    std::vector<int> details() const override { return {}; }
    void layout() final; void paintBody (juce::Graphics&) final {} void paintLive (juce::Graphics&) final; bool animate (float) final; void valuesChanged() final;
    void mouseDown (const juce::MouseEvent&) final; void mouseDrag (const juce::MouseEvent&) final; void mouseUp (const juce::MouseEvent&) final; void mouseMove (const juce::MouseEvent&) final; void mouseDoubleClick (const juce::MouseEvent&) final; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) final;
    int tab() const { return tab_; } void openTab (int); int tabs() const { return names_.size(); } const juce::StringArray& tabNames() const { return names_; }      // 0 is the panel, the last one All dials
    Front* front() const { return front_.get(); }                // the panel, once it has been open
    bool simple() const { return simple_; } void showSimple (bool); juce::TextButton* viewButton() const { return view_.get(); }      // the first part: the whole panel, or the few controls one needs most

protected:
    friend class Front;
    int part() const { return tab_ - (sheet_ != nullptr ? 1 : 0); }      // of the page's own parts, 0 is the first
    // --- what a page says ---
    virtual void place (juce::Rectangle<float> stage) = 0;       // puts its controls and fields where they belong; everything else is hidden already
    virtual void draw (juce::Graphics&) = 0;
    virtual bool moves (float) { return false; }                 // sixty times a second; true: draw again
    virtual void read() {}                                       // what is made inside, or a file, has changed: also by undo
    virtual bool press (const juce::MouseEvent&) { return false; } virtual void pull (const juce::MouseEvent&) {} virtual void letGo (const juce::MouseEvent&) {} virtual void twice (const juce::MouseEvent&) {} virtual bool wheel (const juce::MouseEvent&, float) { return false; } virtual void hover (juce::Point<float>) {}

    // --- what it can use ---
    int  id (const char* param) const { return ctx.find (param); } float value (const char* param) const { const int p = id (param); return p >= 0 ? ctx.get (p) : 0.0f; } int choice (const char* param) const { return juce::roundToInt (value (param)); }
    void set (const char* param, float v) { if (const int p = id (param); p >= 0) { ctx.set (p, v); refresh(); } }
    void dial (const char* param, juce::Rectangle<float>); void keys (const char* param, juce::Rectangle<float>, bool named = true);
    void dials (std::initializer_list<const char*>, juce::Rectangle<float>, float most = 92.0f);      // side by side, as large as there is room
    // A number that is pulled. The text is what stands in it.
    struct Field { juce::Rectangle<float> r; juce::String name; int lo = 0, hi = 99, home = 0; std::function<int()> get; std::function<void (int, bool drag)> put; std::function<juce::String (int)> show; };
    void field (Field f) { fields_.push_back (std::move (f)); }
    // A word that can be pressed. on: it is chosen, white.
    void word (juce::Rectangle<float> r, const juce::String& t, std::function<void()> go, std::function<bool()> on = {}, const juce::String& tip = {}) { words_.push_back ({ r, t, std::move (go), std::move (on), tip }); }
    void note (juce::Rectangle<float> r, std::function<juce::String()> t, juce::Justification j = juce::Justification::centredLeft) { notes_.push_back ({ r, std::move (t), j }); }        // a quiet line of text
    bool write (const std::string& data, bool drag = false);     // keeps what was made; says at the lower edge when it cannot be
    bool files (const std::string& resource);
    template <typename T, typename F> void as (F&& f) const { if (ctx.with) ctx.with ([&] (mr::Effect& e) { if (auto* t = dynamic_cast<T*> (&e)) f (*t); }); }
    float reads (const char* name) const { const float v = ctx.readout ? ctx.readout (name) : 0.0f; return std::isnan (v) ? 0.0f : v; }
    float lit() const { return 0.45f + 0.55f * glow(); } juce::Colour pale (float alpha = 1.0f) const { return light::colour (hue_, 0.86f).withAlpha (alpha * lit()); } juce::Colour white (float alpha = 1.0f) const { return juce::Colours::white.withAlpha (alpha * lit()); }
    void again() { resized(); repaint(); }                       // other fields: lays the page out anew
    static juce::String noteName (int key) { return juce::MidiMessage::getMidiNoteName (key, true, true, 4); }

    // --- drawing ---
    void ground (juce::Graphics&, juce::Rectangle<float>, float alpha = 0.055f) const;                                                       // the quiet field a picture lies in
    void outline (juce::Graphics&, juce::Rectangle<float>, const std::vector<float>& lowHigh, juce::Colour) const;                           // a recording
    void curve (juce::Graphics&, juce::Rectangle<float>, int points, const std::function<float (float)>& y, juce::Colour, float width = 2.0f, bool filled = false) const;      // y 0..1 for x 0..1
    void name (juce::Graphics&, juce::Rectangle<float>, const juce::String&, juce::Justification = juce::Justification::centredLeft, bool strong = false) const;
    void arrow (juce::Graphics&, juce::Point<float> from, juce::Point<float> to, juce::Colour, float width = 1.6f) const;
    void grip (juce::Graphics&, juce::Point<float>, bool chosen) const;                                                                      // where something can be held

    juce::Point<float> lightAt { -1.0f, -1.0f }; float lightSize = 0.0f;       // the one light: behind what matters just now. Below 0: at the lower right

private:
    void placeAll (juce::Rectangle<float>), placeSimple (juce::Rectangle<float>); struct Word { juce::Rectangle<float> r; juce::String t; std::function<void()> go; std::function<bool()> on; juce::String tip; }; struct Note { juce::Rectangle<float> r; std::function<juce::String()> t; juce::Justification j; };
    juce::StringArray names_; theme::Segments tabs_; std::unique_ptr<KeyStrip> keys_; const Sheet* sheet_ = nullptr; std::unique_ptr<Front> front_; int tab_ = 0, frames_ = 0; std::unique_ptr<juce::TextButton> view_; bool simple_ = false; bool begins() const { return sheet_ != nullptr && tab_ == 0; } bool panel() const { return begins() && ! simple_; } bool all() const { return tab_ + 1 == names_.size(); } bool own() const { return ! begins() && ! all(); } juce::Rectangle<float> head_; light::Hue hue_; Reaction reaction_; std::vector<float> values_;
    std::vector<Field> fields_; std::vector<Word> words_; std::vector<Note> notes_; int held_ = -1, over_ = -1, overWord_ = -1; float rest_ = 0.0f; juce::Point<float> last_, light_; bool taken_ = false, first_ = true, everPlaced_ = false; std::string data_, files_; juce::Rectangle<float> stage_;
};

// One maker for each instrument, in a file of its own; nullptr for all others, which show their dials only.
std::unique_ptr<DeviceView> pageAcid (Context), pageAttack (Context), pageBreath (Context), pageCloud (Context), pageDco (Context), pageDrones (Context), pageFive (Context), pageFm (Context), pagePartials (Context), pagePanel (Context), pageSampler (Context), pageScan (Context), pageThree (Context), pageVector (Context), pageWest (Context);
} // namespace device
