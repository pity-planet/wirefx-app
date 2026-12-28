#pragma once
// A desktop that nobody sees. JUCE gives the focus and the beat of the screen only to what is showing, so the window of a
// test stands on this one: it has no window of the system behind it. It counts what would have been drawn, and draws it
// into a picture when it is asked to, in the same pieces as a real window.
#include <juce_gui_basics/juce_gui_basics.h>

#include <map>

namespace nowhere
{
struct Desk : juce::Component
{
    explicit Desk (juce::Component& c) { setSize (c.getWidth(), c.getHeight()); addAndMakeVisible (c); c.setTopLeftPosition (0, 0); setVisible (true); addToDesktop (0); }
    ~Desk() override { removeAllChildren(); removeFromDesktop(); }

    struct Peer : juce::ComponentPeer
    {
        using ComponentPeer::ComponentPeer; juce::Rectangle<int> at; juce::RectangleList<int> dirty; bool minimised = false; juce::Image picture;
        int asked = 0; std::map<juce::String, int> where;           // how often something wanted to be drawn, and which pieces
        void* getNativeHandle() const override                      { return nullptr; }
        void setVisible (bool) override                             {}
        void setTitle (const juce::String&) override                {}
        void setBounds (const juce::Rectangle<int>& b, bool) override { at = b; }
        juce::Rectangle<int> getBounds() const override             { return at; }
        juce::Point<float> localToGlobal (juce::Point<float> p) override { return p; }
        juce::Point<float> globalToLocal (juce::Point<float> p) override { return p; }
        void setMinimised (bool b) override                         { minimised = b; }
        bool isMinimised() const override                           { return minimised; }
        bool isShowing() const override                             { return ! minimised; }
        void setFullScreen (bool) override                          {}
        bool isFullScreen() const override                          { return false; }
        void setIcon (const juce::Image&) override                  {}
        bool contains (juce::Point<int> p, bool) const override     { return component.getLocalBounds().contains (p); }
        OptionalBorderSize getFrameSizeIfPresent() const override   { return OptionalBorderSize (juce::BorderSize<int>()); }
        juce::BorderSize<int> getFrameSize() const override         { return {}; }
        bool setAlwaysOnTop (bool) override                         { return true; }
        void toFront (bool) override                                {}
        void toBehind (ComponentPeer*) override                     {}
        bool isFocused() const override                             { return true; }
        void grabFocus() override                                   {}
        void repaint (const juce::Rectangle<int>& r) override       { ++asked; ++where[r.toString()]; dirty.add (r.getIntersection (component.getLocalBounds())); }
        void performAnyPendingRepaintsNow() override                {}
        void setAlpha (float) override                              {}
        juce::StringArray getAvailableRenderingEngines() override   { return { "none" }; }
        void textInputRequired (juce::Point<int>, juce::TextInputTarget&) override {}

        // One beat of the screen: what moves is moved, what has changed is drawn. The answer is how many pixels that were.
        int beat (double seconds)
        {
            callVBlankListeners (seconds); dirty.consolidate(); int area = 0; for (const auto& r : dirty) area += r.getWidth() * r.getHeight(); if (area == 0) return 0;
            if (picture.getWidth() != component.getWidth() || picture.getHeight() != component.getHeight()) picture = juce::Image (juce::Image::RGB, component.getWidth(), component.getHeight(), true, juce::SoftwareImageType());
            auto region = std::exchange (dirty, {}); juce::LowLevelGraphicsSoftwareRenderer to (picture, {}, region); handlePaint (to); return area;
        }
    };
    juce::ComponentPeer* createNewPeer (const juce::DesktopWindowOptions& o) override { return new Peer (*this, o.getStyleFlags()); }
    Peer& peer() { return *dynamic_cast<Peer*> (getPeer()); }
};
}
