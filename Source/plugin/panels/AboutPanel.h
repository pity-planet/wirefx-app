#pragma once
#include "../PluginEditor.h"

// Who made this, what it belongs to, which version it is, and the posters. It lies in the place of Settings; `back` leads there again.
std::unique_ptr<juce::Component> makeAbout (RigEditor&, std::function<void()> back);
