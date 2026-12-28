#pragma once
// The mark and the name of .wirefx as outlines, for juce::Drawable::parseSVGPath.
//
// Filled shapes only: no strokes, no curves other than cubics, y runs down, the box starts at 0, 0.
// Fill: non-zero, which is what juce::Path uses unless told otherwise. No two shapes overlap and the hole of the e
// runs against its outline, so even-odd gives the same picture.
// The first closed shape of both strings is the dot in front of the name; markDot and markWire are the same mark in
// its two parts, for the places where the dot is lit (0xffff7a1a) and the wire is white. Since December 27 the dot of the i in the
// name has the same orange as the one in front, on dark and on light ground; in one colour (wordmark-mono.svg) all of it is that colour.
namespace brand
{
inline constexpr float markWidth = 95.39f, markHeight = 50.00f;
inline constexpr const char* markDot =
    "M0 40C0 34.48 4.48 30 10 30C15.52 30 20 34.48 20 40C20 45.52 15.52 50 10 50C4.48 50 0 45.52 0 40Z";
inline constexpr const char* markWire =
    "M32.51 26.94L35.29 38.1C35.57 39.21 36.57 39.99 37.72 39.99C38.86 39.99 39.86 39.21 40.14 38.1L44.01 22.61"
    "C45.4 17.05 50.4 13.15 56.14 13.15C61.87 13.15 66.87 17.05 68.26 22.61L72.13 38.1"
    "C72.41 39.21 73.41 39.99 74.56 39.99C75.7 39.99 76.7 39.21 76.98 38.1L85.53 3.79"
    "C86.2 1.11 88.91 -0.52 91.59 0.15C94.28 0.81 95.91 3.53 95.24 6.21L86.68 40.52C85.29 46.09 80.29 50 74.55 50"
    "C68.81 50 63.81 46.09 62.42 40.52L58.56 25.03C58.28 23.92 57.28 23.14 56.14 23.14"
    "C54.99 23.14 53.99 23.92 53.71 25.03L49.85 40.52C48.46 46.09 43.46 50 37.72 50"
    "C31.98 50 26.98 46.09 25.59 40.52L22.81 29.36C22.21 26.71 23.84 24.07 26.48 23.41"
    "C29.11 22.75 31.79 24.32 32.51 26.94Z";
inline constexpr const char* mark =
    "M0 40C0 34.48 4.48 30 10 30C15.52 30 20 34.48 20 40C20 45.52 15.52 50 10 50C4.48 50 0 45.52 0 40Z"
    "M32.51 26.94L35.29 38.1C35.57 39.21 36.57 39.99 37.72 39.99C38.86 39.99 39.86 39.21 40.14 38.1L44.01 22.61"
    "C45.4 17.05 50.4 13.15 56.14 13.15C61.87 13.15 66.87 17.05 68.26 22.61L72.13 38.1"
    "C72.41 39.21 73.41 39.99 74.56 39.99C75.7 39.99 76.7 39.21 76.98 38.1L85.53 3.79"
    "C86.2 1.11 88.91 -0.52 91.59 0.15C94.28 0.81 95.91 3.53 95.24 6.21L86.68 40.52C85.29 46.09 80.29 50 74.55 50"
    "C68.81 50 63.81 46.09 62.42 40.52L58.56 25.03C58.28 23.92 57.28 23.14 56.14 23.14"
    "C54.99 23.14 53.99 23.92 53.71 25.03L49.85 40.52C48.46 46.09 43.46 50 37.72 50"
    "C31.98 50 26.98 46.09 25.59 40.52L22.81 29.36C22.21 26.71 23.84 24.07 26.48 23.41"
    "C29.11 22.75 31.79 24.32 32.51 26.94Z";

inline constexpr float wordmarkWidth = 283.69f, wordmarkHeight = 75.20f;
inline constexpr const char* wordmark =
    "M0 64.4C0 58.88 4.48 54.4 10 54.4C15.52 54.4 20 58.88 20 64.4C20 69.92 15.52 74.4 10 74.4"
    "C4.48 74.4 0 69.92 0 64.4ZM32.51 51.34L35.29 62.5C35.57 63.61 36.57 64.39 37.72 64.39"
    "C38.86 64.39 39.86 63.61 40.14 62.5L44.01 47.01C45.4 41.45 50.4 37.55 56.14 37.55"
    "C61.87 37.55 66.87 41.45 68.26 47.01L72.13 62.5C72.41 63.61 73.41 64.39 74.56 64.39"
    "C75.7 64.39 76.7 63.61 76.98 62.5L85.53 28.19C86.2 25.51 88.91 23.88 91.59 24.55"
    "C94.28 25.21 95.91 27.93 95.24 30.61L86.68 64.92C85.29 70.49 80.29 74.4 74.55 74.4"
    "C68.81 74.4 63.81 70.49 62.42 64.92L58.56 49.43C58.28 48.32 57.28 47.54 56.14 47.54"
    "C54.99 47.54 53.99 48.32 53.71 49.43L49.85 64.92C48.46 70.49 43.46 74.4 37.72 74.4"
    "C31.98 74.4 26.98 70.49 25.59 64.92L22.81 53.76C22.21 51.11 23.84 48.47 26.48 47.81"
    "C29.11 47.15 31.79 48.72 32.51 51.34ZM103.99 69.4L103.99 29.4C103.99 26.64 106.23 24.4 108.99 24.4"
    "C111.75 24.4 113.99 26.64 113.99 29.4L113.99 69.4C113.99 72.16 111.75 74.4 108.99 74.4"
    "C106.23 74.4 103.99 72.16 103.99 69.4ZM99.59 9.4C99.59 4.21 103.8 0 108.99 0C114.18 0 118.39 4.21 118.39 9.4"
    "C118.39 14.59 114.18 18.8 108.99 18.8C103.8 18.8 99.59 14.59 99.59 9.4ZM124.59 69.4L124.59 43"
    "C124.59 32.73 132.92 24.4 143.19 24.4L145.19 24.4C147.95 24.4 150.19 26.64 150.19 29.4"
    "C150.19 32.16 147.95 34.4 145.19 34.4L143.19 34.4C138.44 34.4 134.59 38.25 134.59 43L134.59 69.4"
    "C134.59 72.16 132.35 74.4 129.59 74.4C126.83 74.4 124.59 72.16 124.59 69.4ZM199.19 48.4L199.19 45.2"
    "C199.19 33.27 189.52 23.6 177.59 23.6C165.66 23.6 155.99 33.27 155.99 45.2L155.99 53.6"
    "C155.99 61.72 160.55 69.15 167.78 72.84C175.02 76.52 183.71 75.84 190.28 71.07"
    "C192.51 69.45 193.01 66.32 191.38 64.08C189.76 61.85 186.63 61.36 184.4 62.98"
    "C180.87 65.54 176.21 65.9 172.32 63.93C168.44 61.95 165.99 57.96 165.99 53.6L165.99 53.4L194.19 53.4"
    "C196.95 53.4 199.19 51.16 199.19 48.4ZM166.05 44C166.68 38.1 171.65 33.63 177.59 33.63"
    "C183.52 33.63 188.49 38.1 189.12 44ZM213.49 69.4L213.49 33.8L210.29 33.8C207.69 33.8 205.59 31.7 205.59 29.1"
    "C205.59 26.5 207.69 24.4 210.29 24.4L213.49 24.4L213.49 17C213.49 7.61 221.1 0 230.49 0L232.29 0"
    "C235.05 0 237.29 2.24 237.29 5C237.29 7.76 235.05 10 232.29 10L230.49 10C226.62 10 223.49 13.13 223.49 17"
    "L223.49 24.4L232.49 24.4C235.09 24.4 237.19 26.5 237.19 29.1C237.19 31.7 235.09 33.8 232.49 33.8L223.49 33.8"
    "L223.49 69.4C223.49 72.16 221.25 74.4 218.49 74.4C215.73 74.4 213.49 72.16 213.49 69.4ZM244.03 31.42"
    "L253.08 46.69C253.67 47.69 254.41 48.61 255.26 49.4C254.41 50.19 253.67 51.11 253.08 52.11L244.03 67.38"
    "C242.72 69.59 243.45 72.45 245.66 73.75C247.88 75.06 250.73 74.33 252.04 72.12L261.08 56.85"
    "C261.59 55.98 262.53 55.45 263.53 55.45C264.54 55.45 265.48 55.98 265.99 56.85L275.03 72.12"
    "C276.34 74.33 279.19 75.06 281.4 73.76C283.62 72.45 284.35 69.59 283.04 67.38L273.99 52.11"
    "C273.4 51.11 272.66 50.19 271.81 49.4C272.66 48.61 273.4 47.69 273.99 46.69L283.04 31.42"
    "C284.35 29.21 283.62 26.35 281.4 25.04C279.19 23.74 276.34 24.47 275.03 26.68L265.99 41.95"
    "C265.48 42.82 264.54 43.35 263.53 43.35C262.53 43.35 261.59 42.82 261.08 41.95L252.04 26.68"
    "C250.73 24.47 247.88 23.74 245.66 25.05C243.45 26.35 242.72 29.21 244.03 31.42Z";
// The dot of the i, where it stands in the name.
inline constexpr const char* wordmarkTittle =
    "M99.59 9.4C99.59 4.21 103.8 0 108.99 0C114.18 0 118.39 4.21 118.39 9.4"
    "C118.39 14.59 114.18 18.8 108.99 18.8C103.8 18.8 99.59 14.59 99.59 9.4Z";
} // namespace brand

#include <juce_gui_basics/juce_gui_basics.h>

namespace brand
{
// The name as it is drawn, as high as the area, both dots lit. Returns the width it takes.
inline float drawName (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour wire = juce::Colours::white, bool atRight = false)
{
    static const auto all = juce::Drawable::parseSVGPath (wordmark), dot = juce::Drawable::parseSVGPath (markDot), tittle = juce::Drawable::parseSVGPath (wordmarkTittle);
    const float scale = area.getHeight() / wordmarkHeight, wide = wordmarkWidth * scale; const auto place = juce::AffineTransform::scale (scale).translated (atRight ? area.getRight() - wide : area.getX(), area.getY());
    g.setColour (wire); g.fillPath (all, place); g.setColour (juce::Colour (0xffff7a1a).withMultipliedAlpha (wire.getFloatAlpha())); g.fillPath (dot, juce::AffineTransform::translation (0.0f, wordmarkHeight - markHeight - 0.8f).followedBy (place)); g.fillPath (tittle, place); return wide;
}
// The sign alone.
inline void drawMark (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour wire = juce::Colours::white)
{
    static const auto line = juce::Drawable::parseSVGPath (markWire), dot = juce::Drawable::parseSVGPath (markDot); const float scale = area.getHeight() / markHeight; const auto place = juce::AffineTransform::scale (scale).translated (area.getX(), area.getY());
    g.setColour (wire); g.fillPath (line, place); g.setColour (juce::Colour (0xffff7a1a).withMultipliedAlpha (wire.getFloatAlpha())); g.fillPath (dot, place);
}
} // namespace brand
