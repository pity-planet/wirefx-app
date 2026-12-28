#pragma once
// One quiet line for all that plays along, at the foot of the window: the drums or a click, the loops, a file or the song of
// the studio, and the recording. It shows what runs and starts and stops it from every page, so that nobody has to walk to
// the page it came from. It does nothing by itself: each key does what the key on its own page does.
//
// It stands there as long as the window has room for it. Where every line of the page counts, on the rig and in a low
// window, it comes while something runs that the open page does not show, and leaves a moment after that has ended.
#include "Panel.h"

class BandStrip : public juce::Component
{
public:
    static constexpr int kHeight = 44, kAir = 14;                 // kAir: between it and what stands on the page
    static constexpr int kRoom = 720, kRigRoom = 900;             // from these heights of the window on it is always there: beside the places, on the rig. The keys, where they are open, are taken off
    static constexpr int kLeast = 540;                            // and below this one never, as with the keys open in a low window: the page would be left with nothing. The settings need kRoom. Then lamps at the top say what runs and where it is stopped
    explicit BandStrip (RigEditor&);
    ~BandStrip() override;

    void tick();                                                  // about thirty times a second: looks at everything and draws what has changed
    bool wanted() const;                                          // whether it belongs into the window as that is now
    juce::Rectangle<int> lay (juce::Rectangle<int> rest, int bottom);      // takes its place, the lower edge there; what is left above it
    juce::Rectangle<int> page (juce::Rectangle<int> whole) const;          // where a page lies in the place it is given
    int lamps() const;                                            // one bit for each place that has something running and is not open
    void space();                                                 // the key Space: stops the drums or the click, or starts again what was heard last
    void resized() override;
    static inline int patience = 120;                             // so many looks it stays after the last thing has ended: four seconds

private:
    class Key; class Words; class Ring; class Line; class Click;
    struct Now;
    bool needed() const;                                          // something runs that the open page does not show
    void look();                                                  // reads the engine
    void show();                                                  // and puts it on the keys
    bool sounds();                                                // false: no sound is running, and it says so
    void drums(); void click(); void loops(); void loop (int track); void backing(); void take();
    void open (Panel::Band, int which = 0);
    RigEditor& o_;
    std::unique_ptr<Now> now_, shown_;      // what is so, and what is drawn
    std::unique_ptr<Key> drums_, loops_, backing_, take_; std::unique_ptr<Click> click_; std::array<std::unique_ptr<Words>, 4> words_; std::array<std::unique_ptr<Ring>, 4> rings_; std::unique_ptr<Line> line_;
    int place_ = -1, rest_ = 0, mode_ = 0; bool clicked_ = false, seen_ = false, ends_ = false, song_ = false; juce::uint32 asked_ = 0; juce::String file_;
};
