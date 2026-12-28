#pragma once
#include "Theme.h"
#include "../engine/Engine.h"

// The scenes of the rig in one line: only those that exist, with their names, and a plus for the next one. What is done with them is done by the
// window (RigEditor::toScene and its neighbours), so that the number keys and the page Play do the same.
class SceneBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void (int)> onPick;                       // that scene
    std::function<int()> onAdd;                             // keep the present sound as a new one: its number, -1: there was no room or nothing to keep
    std::function<void (int, const juce::String&)> onName;
    std::function<void (int)> onStore, onCopy, onDelete;
    SceneBar();
    void set (const mr::RigState&);
    void setAltered (bool);                                 // the active one is no longer what was saved in it: a dot
    int  wants (int most);                                  // how much of that width it takes
    void rename (int scene);
    bool writing() const noexcept                           { return field_ != nullptr; }
    juce::Rectangle<int> spotOf (int scene) const;          // where it stands, empty: it does not exist. -1: the plus
    int  under() const noexcept                             { return juce::isPositiveAndBelow (cursor_, (int) parts_.size()) ? parts_[(size_t) cursor_].scene : -1; }      // where the arrows are
    juce::String getTooltip() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { over_ = -1; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override               { repaint(); }
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Part { int scene = -1; juce::Rectangle<float> area; bool named = false; float full = 0.0f, bare = 0.0f; };
    struct Scene { bool there = false; juce::String name; bool operator== (const Scene&) const = default; };
    void lay(); void press (int part); void menu (int scene); void finish (bool keep); int at (juce::Point<float>) const; int partOf (int scene) const;
    std::array<Scene, mr::kNumScenes> scenes_ {}; std::vector<Part> parts_; int active_ = 0, over_ = -1, cursor_ = 0, writes_ = -1, most_ = 420; bool altered_ = false, any_ = false;
    std::unique_ptr<juce::TextEditor> field_; juce::Rectangle<float> tile_;
    juce::VBlankAttachment frames_ { this, [this] { slide(); } }; void slide();
};
