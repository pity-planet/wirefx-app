#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// The marks of the house and its posters, as they were handed over: the marks are the SVG files themselves (Source/plugin/brand/yhk), never drawn
// again or coloured; on the black ground of the app those for dark ground. yhk. names who made it, yhk.wire the branch it belongs to. No
// mark is lower than 20 points, and as much room as its dot is wide stays free around it.
namespace brand
{
enum class Mark { yhk, wire, web, wild, way, weave, work };
// As high as the area, at its left edge. Returns the width it takes.
float drawMark (juce::Graphics&, Mark, juce::Rectangle<float> area, float alpha = 1.0f);
float widthOf (Mark, float height);

int posters();
const juce::Image& poster (int);                 // unpacked when it is first shown
juce::String posterName (int);
int posterNamed (const juce::String&);           // -1: there is none
int coverOf (const juce::String& kind);          // the poster that stands for a kind of sound, "Clean", "Bass" and so on; -1: none
juce::Rectangle<float> posterIn (int, juce::Rectangle<float> area);      // where it would lie, whole and as large as there is room
juce::Rectangle<float> drawCover (juce::Graphics&, int, juce::Rectangle<float> area, float corner = 8.0f);     // the same, small and often: kept in that size
// Whole, as large as the area allows, with round corners. Returns where it lies.
juce::Rectangle<float> drawPoster (juce::Graphics&, int, juce::Rectangle<float> area, float corner = 14.0f);
} // namespace brand
