#pragma once
// The front of the real machine: the first part of the page of an instrument. The sections stand in the order of the original, sliders
// where it has sliders, knobs where it has knobs, switches and buttons with lamps where it has them, in its places and proportions.
// Ground, stripes, printed lines, lettering, caps, lamps and screens have the colours and forms of the original; everything is drawn here as plain shapes, two-toned at most,
// without photographs, shading or a maker's logo.
//
// One table for each instrument says where everything stands (FrontsAnalog.cpp, FrontsDigital.cpp), in units of its own; what a table
// cannot say - cords, step keys, a screen - is a Spot. What the machine has and our instrument has not is left out; what our instrument
// has and the machine had not stands under "Added". Every parameter is there once.
//
// Sizes: the sheet takes the height it is given and keeps its proportions as far as that allows. Lettering never goes below 11 px and never
// lies on anything: when a narrow window would bring it so far, the sheet stays wider than the window and is pushed sideways, with the wheel
// or by its ground, and the names of the sections stay in sight.
#include "Page.h"
#include "Views.h"

namespace device
{
class Front; class Spot;

enum class Look
{
    knob, slider,                   // a value. A slider also for a choice: one stop for each
    rotary,                         // a choice, its words around it
    keys, flags, lamp,              // square buttons with lamps: one of several; several at once; on and off
    rocker, upright, slide, field,  // lying, on and off; standing, a word above and one below; a small lever with a stop for each; a window with the word in it
    fader, pad, line                // a slider that lies; a flat button with its value on it; a line on a screen: the name, and the value at the right
};
enum class Where { usual, none, above, below, left, right };      // of the name
// The forms of what one holds: with a fine edge; with a skirt whose nose points, and a bright top; of bright metal; black with a white wedge; a bar across a disc; a small lever of a toggle switch.
enum class Cap { usual, plain, ribbed, skirted, silver, wedge, bar, bat };

struct At
{
    const char* param; Look look; float x, y, size;               // where its middle is; how large the cap is, how long the way of a slider, how high a button
    const char* name = nullptr;                                   // as it is printed there; "\n" begins a second line. nullptr: nothing is printed, the tooltip says it
    const char* words = nullptr;                                  // of a choice, with | between them; "~saw" is a drawing, "." a dot. nullptr: its own words. flags: behind a # the sum of the buttons for each choice
    float wide = 0.0f;                                            // from button to button; the width of a window; where the middle word of a rotary switch stands, in degrees
    juce::uint32 tint = 0; Where where = Where::usual; int page = -1;      // page: only on this one of the screen's pages
    Cap cap = Cap::usual; juce::uint32 print = 0;                 // print: the colour of its lettering
};      // words of a value: the numbers around the knob, or beside the slider, instead of the sheet's

enum class Band { bar, top, foot, frame, bare, added, glass, tag };    // the name in a coloured bar; at the top with a line at the left; large at the foot; in the frame itself; without lines; on black, for what the machine had not; a screen; a frame with the name on a black tag
struct Section { const char* name; float x, y, w, h; Band band = Band::bar; juce::uint32 tint = 0; int page = -1; juce::uint32 print = 0, ground = 0, head = 0; };      // print: the lettering in it; ground: its own; head: its name alone
struct Rule { float x0, y0, x1, y1; int page = -1; };             // a printed line
struct Say { const char* text; float x, y; bool strong = false; int page = -1; float size = 0.0f; juce::uint32 print = 0; };      // a printed word, its middle

struct Sheet
{
    float w = 1368.0f, h = 300.0f, plate = 0.0f;                  // plate: how far the coloured ground goes, 0: all the way
    juce::uint32 ground = 0xff202123, cap = 0xff0f0f10, top = 0, mark = 0xffffffff, key = 0xffcfcabb, line = 0x59ffffff, lamp = 0xffff5a4d, glass = 0xff0b0f0c, ink = 0xffe8efe8;      // top: the lighter middle of a knob; glass, ink: of the screen
    Where names = Where::below; bool lampInside = false, ruled = false;                // ruled: lines beside the sliders
    juce::uint32 text = 0xffffffff; Cap caps = Cap::plain; const char* scale = nullptr; bool capitals = false; float letters = 12.5f;      // text: what is printed; scale: numbers around every knob, with | between them; letters: how large at a height of 300
    std::function<void (const Front&, juce::Graphics&)> look;     // stripes, wood, inlays: over the ground, under everything else
    std::vector<const char*> simple;                              // the six to ten one needs most, for the simple view
    std::vector<Section> sections; std::vector<At> all; std::vector<Rule> rules; std::vector<Say> words;
    std::function<void (Front&)> more; int pages = 1;
};
const Sheet* sheetOf (const juce::String& id);                    // nullptr: this instrument has none
void analogSheets (std::map<juce::String, Sheet>&), digitalSheets (std::map<juce::String, Sheet>&);      // FrontsAnalog.cpp, FrontsDigital.cpp

// A printed word where it stands. The test asks for all of them.
struct Print { juce::Rectangle<float> r; juce::String t; float size = 12.0f; bool strong = false; };
struct Shape { juce::Rectangle<float> body; std::vector<juce::Rectangle<float>> each; Print name; std::vector<Print> words, scale; bool round = false; };

// One control on the sheet: a Dial or a Switch.
class Piece
{
public:
    virtual ~Piece() = default;
    At at {}; int param = -1; Shape shape; bool over = false; juce::Colour pen { 0xffffffff };      // pen: of its lettering and its lines
    virtual juce::Component& self() = 0; virtual void sync() = 0; virtual void step (float dt) = 0; virtual juce::String now() const = 0; virtual bool held() const = 0; virtual void push (float part) = 0; virtual int stops() const { return 0; } virtual juce::String wordOf (int) const { return {}; }
};

// What a table cannot say. It works on its own part of the sheet; `area` is that part in its own pixels.
class Spot : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Spot (Front& f) : f (f) {}
    virtual void words (std::vector<Print>&) {}                   // its lettering, for the test, on the sheet
    virtual bool moves (float) { return false; }                  // sixty times a second; true: draw again
    virtual void read() {}                                        // a value, or what is made inside, has changed
    virtual std::vector<const char*> covers() const { return {}; }      // parameters that are set here
    virtual bool solid() const { return false; }                  // nothing else may stand in its place
    Front& f; int page = -1; juce::Rectangle<float> place;        // place: in units of the sheet
};

class Front : public juce::Component
{
public:
    Front (Page&, const Sheet&);
    ~Front() override;
    void resized() override; void paint (juce::Graphics&) override {} void paintOverChildren (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override; void focusOfChildComponentChanged (FocusChangeType) override;
    void sync(); void tick (float dt);
    int open() const { return page_; } void openPage (int);       // of a machine with a screen
    const Sheet& sheet() const { return sheet_; }

    // For the test: what is on the open page and what is wrong with it; lacking: why the full print, capitals and numbers, does not go in here.
    std::vector<int> reaches() const; juce::StringArray problems() const; const juce::StringArray& lacking() const { return lacking_; } bool slides() const { return wide_ > (float) getWidth() + 0.5f; }
    const std::vector<std::unique_ptr<Piece>>& pieces() const { return pieces_; } juce::String bubble() const { return said_; }

    // --- for the pieces and spots
    Page& page; float s = 1.0f, px = 1.0f, letter = 12.0f;        // from the units of the table to pixels, for caps; the same for what is measured in pixels, 1 at a height of 300; the lettering
    juce::Point<float> on (float x, float y) const { return { x * sx_, y * sy_ }; } float sx() const { return sx_; } float sy() const { return sy_; }
    void add (std::unique_ptr<Spot>, juce::Rectangle<float> place, int page = -1);
    int id (const char* p) const { return page.ctx.find (p); } float value (int p) const { return p >= 0 ? page.ctx.get (p) : 0.0f; } float value (const char* p) const { return value (id (p)); } int choice (const char* p) const { return juce::roundToInt (value (p)); }
    void set (const char* p, float v); float reads (const char* name) const; std::string data() const; bool write (const std::string&, bool drag = false);
    void set (std::initializer_list<std::pair<const char*, float>>);      // several values as one step of undo
    void hold (Piece&); Piece* touched() const { return last_; }      // the control that was used last: a data wheel turns that one
    template <typename T, typename F> void as (F&& fn) const { page.as<T> (fn); } juce::Colour ink (float alpha = 1.0f) const { return juce::Colour (sheet_.ink).withMultipliedAlpha (alpha); }
    static juce::String brief (const mr::ParamSpec&, double);     // a value as short as it can be, for a button
    juce::Rectangle<float> spoken (const Piece&) const;      // its value stands there while it is under the pointer or held
    float loud (float usual) const { return theme::contrast ? juce::jmax (0.75f, usual) : usual; }      // of a quiet line
    void write (juce::Graphics&, const Print&, juce::Colour) const; Print print (const juce::String&, juce::Point<float> middle, bool strong = false, float size = 0.0f) const; static float wide (const juce::String&, float size, bool strong = false);
    void tag (juce::Graphics&, juce::Rectangle<float>, const juce::String&) const; void tag (juce::Graphics&, juce::Point<float> middle, const juce::String&) const;      // a value, over what stands there
    void lamp (juce::Graphics&, juce::Point<float>, float r, float on, juce::uint32 tint = 0) const;
    juce::Colour penAt (juce::Point<float> onSheet, int page = -1) const;       // the lettering where this stands: that of the machine, or white on black
    juce::String lettered (const char* utf8) const;               // as the machine prints it: in capitals where there is room for them
    int detail() const { return detail_; }                        // 2: capitals, and numbers around the knobs; 1: capitals; 0: neither
    // Plain shapes for what is made of metal, plastic and wood: FrontCaps.cpp.
    void knob (juce::Graphics&, juce::Point<float>, float r, float angle, Cap, juce::Colour cap, juce::Colour top, juce::Colour mark, bool hot) const;
    void grip (juce::Graphics&, juce::Rectangle<float>, bool lying, juce::Colour cap, juce::Colour mark, bool hot) const;      // of a slider
    void button (juce::Graphics&, juce::Rectangle<float>, juce::Colour, bool down, bool hot) const; static void nut (juce::Graphics&, juce::Point<float>, float r, juce::Colour ring, bool hot); void bat (juce::Graphics&, juce::Point<float>, float r, float where, juce::Colour tip, bool hot) const; static void metal (juce::Graphics&, juce::Point<float>, float r, juce::Colour); static void wood (juce::Graphics&, juce::Rectangle<float>, juce::Colour, bool lying);
    juce::Rectangle<float> on (float x, float y, float w, float h) const { return { x * sx_, y * sy_, w * sx_, h * sy_ }; }
    static void sign (juce::Graphics&, juce::Rectangle<float>, const juce::String& name, float thick = 1.4f);      // the drawings: tri saw ramp sqr wide pls nar fin fal sin noi env inv ring
    void pad (juce::Graphics&, const Piece&, bool hot, const juce::String& value, bool lit) const; void line (juce::Graphics&, const Piece&, bool hot) const;
    void moved() { plate_.repaint(); }
    const std::vector<std::unique_ptr<Spot>>& spots() const { return spots_; }

private:
    struct Plate : juce::Component { Front& f; explicit Plate (Front& o) : f (o) { setInterceptsMouseClicks (false, true); } void paint (juce::Graphics& g) override { f.ground (g); } void paintOverChildren (juce::Graphics& g) override { f.speak (g); } } plate_;
    struct Thing { juce::Rectangle<float> r; int owner; bool round, text; juce::String t; juce::Rectangle<float> in; bool ringed = false; };
    void lay (float sx, float sy, int detail); Shape shapeOf (const Piece&) const; std::vector<Thing> things (int page) const; int wrong (int page, juce::StringArray* say = nullptr) const; bool here (int page) const { return page < 0 || page == page_; } juce::Rectangle<float> area (const Section& c) const { return { c.x * sx_, c.y * sy_, c.w * sx_, c.h * sy_ }; } Print titleOf (const Section&) const; const Section* sectionAt (juce::Point<float>, int page) const;
    void ground (juce::Graphics&); void speak (juce::Graphics&); void scrollTo (float); void place(); float barHeight() const { return letter + 6.0f; }
    const Sheet& sheet_; std::vector<std::unique_ptr<Piece>> pieces_; std::vector<std::unique_ptr<Spot>> spots_; int page_ = 0; float sx_ = 1.0f, sy_ = 1.0f, wide_ = 0.0f, scroll_ = 0.0f, from_ = 0.0f, lit_ = -1.0f; int detail_ = 0; juce::StringArray lacking_; juce::Point<int> fitted_;
    Piece* shown_ = nullptr; Piece* last_ = nullptr; float rest_ = 0.0f; juce::String said_;
};
} // namespace device
