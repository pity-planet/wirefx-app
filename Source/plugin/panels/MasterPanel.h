#pragma once
// The page of the whole output, in the lower half, where the chosen effect stands otherwise: the
// equaliser, the compressor, the level and the limiter of GlobalSettings. All of it belongs to the
// project and not to a preset.
#include "Panel.h"

class MasterPanel : public Panel
{
public:
    explicit MasterPanel (RigEditor&);
    ~MasterPanel() override;
    static bool works (const mr::GlobalSettings&);       // the equaliser or the compressor is on
    void tick() override;                                // sixty times a second while it is open
    void sync() override;                                // reads the engine's settings again
    void leave();                                        // it is closed: what was changed is kept
    bool canUndo (bool again) const;                     // the last thing that was done was done here
    void undo (bool again);
    // Where to begin. All but Glue belong to the equaliser, Glue to the compressor, so that they go together.
    enum Start { flat, brighter, warmer, night, glue, kStarts };
    void begin (Start);
    juce::Rectangle<int> spare() override;               // beside its name
    double curveAt (double hz) const;                    // dB that the picture shows there
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;   // also of everything on it: one pull is one step
    void mouseUp (const juce::MouseEvent&) override;
    juce::BorderSize<int> beyond;                        // how much of it lies outside the surface: only light goes there

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
