#pragma once
// A transistor combo with two channels, two power amplifiers and two loudspeakers: one input, two outputs that differ (TwoCone.cpp).
#include "Model.h"

namespace mr::amp::cone
{
void registerTwoCone (Registry&);

// The three circuits of its signal, for the tests: each ends at the node "out" or, the last one, at "outL" and "outR".
const BlockData& firstChannel();
const BlockData& secondChannel();
const BlockData& mixer();
} // namespace mr::amp::cone
