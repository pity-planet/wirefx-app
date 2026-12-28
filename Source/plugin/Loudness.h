#pragma once
// Presets equally loud, however hard the strings are struck and however the input is set.
namespace loudness
{
constexpr float kUsual = -12.0f;                             // dBFS: the peaks of a string as the presets were made
constexpr float kTarget = -20.0f;                            // LUFS of the first scene; choruses and solos stand out a little
float gainFor (const char* preset, float playedDb, int scene = 0);     // dB. playedDb: where the player's peaks usually lie, dBFS. 0 for a preset that was not measured
bool knows (const char* preset);
}
