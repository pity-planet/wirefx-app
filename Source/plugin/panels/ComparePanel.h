#pragma once
// The bar of the comparison, below the top of the window on every page: one's own playing, A and B, apply and cancel.
#include "../Compare.h"
#include "Panel.h"

enum class Spot;

namespace compare
{
// What is to be heard as B.
struct Candidate
{
    juce::String name, note;
    mr::RigState rig;
    mr::BlockId block = 0;                              // what is new in it; 0: all of it
    std::function<mr::BlockId (mr::Engine&)> change;    // makes it out of A; empty: it does not depend on A, as a preset
    std::function<void()> apply;                        // makes it the rig, in one step of undo
};

// What may be tried when neither A nor B is right: A with one thing changed. Never a verdict about the cause.
enum class Wrong { muddy, sharp, weak, cut };
const std::array<std::pair<Wrong, const char*>, 4>& wrongs();                  // and how a player calls it
struct Idea { juce::String name, note; std::function<mr::BlockId (mr::Engine&)> change; };
std::vector<Idea> ideas (Wrong, const mr::RigState& a, const mr::Registry&);

class Bar : public Panel
{
public:
    static constexpr int kHeight = 96;
    virtual bool running() const = 0;
    virtual void begin() = 0;                           // waits for a phrase
    // Hands free: the phrase goes round through the rig as it is, and everything can be changed and heard at once. Nothing is locked and nothing is B;
    // running() stays false.
    virtual void beginFree() = 0;
    virtual bool free() const = 0;
    virtual void offer (Candidate) = 0;                 // the next B
    virtual void offerEffect (const std::string& id, mr::Cell, Spot) = 0;      // A with this effect in it
    virtual void listen (Ear) = 0;
    virtual void apply() = 0;
    virtual void cancel (const juce::String& why = {}) = 0;
    virtual bool take (const juce::File&) = 0;          // a file in place of the phrase. false: another one is being read
    virtual void turn (mr::BlockId, int param, float value) = 0;               // a knob of B. A stays
    virtual void attempt (const Idea&) = 0;             // makes it B
    virtual void note (const juce::String& wrong) = 0;  // one line in notesFile()
    virtual const Candidate* candidate() const = 0;
    virtual juce::String text() const = 0;              // the line that says what is heard and how it was matched
};
juce::File notesFile();                                 // where the player's own words about two candidates go
}

std::unique_ptr<compare::Bar> makeComparePanel (RigEditor&);
