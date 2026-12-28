#pragma once
// What the player has to know without having asked: a file that is not there, an effect that has
// failed, a tempo that had to stay, a knob that waits for its value. Each is said once, when no
// other message stands, with the next step as a button. What is wrong with an effect stays on its
// card until it is solved.
#include "PluginProcessor.h"

#include <deque>
#include <set>

class RigEditor;

class Notices
{
public:
    explicit Notices (RigEditor& e) : o (e) {}
    void tick();                                            // about ten times a second
    const mr::BlockTrouble* of (mr::BlockId) const;         // nullptr: all is well
    void retry (mr::BlockId);
    static bool canRetry (const mr::BlockTrouble& t)        { return t.kind != mr::BlockTrouble::Kind::missingEffect; }
    bool offers (mr::BlockId id) const                      { const auto* t = of (id); return t != nullptr && canRetry (*t); }      // the button is on its card

    // On a card: a sign, two or three words, and the button that tries again. in: what is left under the name.
    static void paint (juce::Graphics&, const mr::BlockTrouble&, juce::Rectangle<float> tile, juce::Rectangle<float> in, float alpha, bool over);
    static juce::Rectangle<float> button (juce::Rectangle<float> tile);
    static void sign (juce::Graphics&, juce::Rectangle<float>, float alpha);
    static juce::String brief (const mr::BlockTrouble&);

private:
    struct Line { juce::String text, action; std::function<void()> go; };
    void look (const std::vector<mr::BlockTrouble>&);
    void sayLearned (const std::vector<mr::Binding>&);
    void sayTempo (double offered, double heard, mr::TempoOwner, bool otherRig);
    void show (mr::BlockId);

    RigEditor& o;
    std::vector<mr::BlockTrouble> now_;
    std::vector<mr::Binding> before_; int learned_ = 0;     // assignments at the last look, and how many controllers had been taken then
    std::deque<Line> lines_;
    uint64_t rig_ = 0; double offered_ = 0.0; mr::TempoOwner owner_ = mr::TempoOwner::rig;
    std::set<mr::BlockId> told_; std::set<int> knobs_; bool freed_ = false;      // said already: blocks of this rig, controllers, that nothing holds the tempo any more
};
