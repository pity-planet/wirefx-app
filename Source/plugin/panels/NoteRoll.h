#pragma once
// The notes of one track: move, lengthen, add, delete, change strength, quantise with a share. Each step can be undone.
#include "../Tracks.h"

#include <functional>
#include <memory>

std::unique_ptr<juce::Component> makeNoteRoll (Tracks&, int track, std::function<void()> close, std::function<void()> changed);
