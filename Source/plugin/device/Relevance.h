#pragma once
#include "Device.h"

// What a dial is worth where the switches of the effect stand: the dials of channel 1 do nothing while channel 3 plays, those of one
// machine nothing while another one runs. The table is found by playing every effect (tools/Relevance.cpp), nobody writes it by hand.
namespace relevance
{
enum Sleep : juce::uint8 { awake, quiet, away };      // quiet: a switch is off that it belongs to; away: it belongs to another channel or machine
std::vector<juce::uint8> of (const std::string& id, const std::vector<mr::ParamSpec>&, const float* values);
bool knows (const std::string& id);                    // whether anything of it can sleep
// The dial that says most about the effect as it is set now: that of the channel that plays. -1: it has none.
int leading (const mr::EffectInfo&, const std::vector<float>& values);
int leading (const std::string& id, const std::vector<mr::ParamSpec>&, const float* values, int usual);
// The switch that says which part of the effect plays, with two to six choices: the channel of an amp, and what does the same elsewhere. -1: it has none.
int channelOf (const std::string& id, const std::vector<mr::ParamSpec>&);
bool ofChannel (const std::string& id, const std::vector<mr::ParamSpec>&, int channel, int param);      // it belongs to one of the channels and rests while another one plays
}
