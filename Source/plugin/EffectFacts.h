#pragma once
#include <string>

// What a player wants to know about an effect: what the original is, when it came out, and what it does to the sound. Shown on its card, in
// the lists and in the tooltips. How it was made here is not said there; that stands behind "All settings".
struct EffectFact
{
    const char* id;
    const char* year;       // when that very model came out: "1979", "c. 1967", "1967 / 1970"; empty where no source says it
    const char* text;       // one or two sentences, 60 to 170 letters
};
const EffectFact* factOf (const std::string& effectId) noexcept;
