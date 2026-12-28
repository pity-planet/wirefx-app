#pragma once
// High contrast and less motion: as the system asks for them, unless the player has said otherwise in the settings of
// this app (DESIGN_V5 4-6). Both hold for every open window of the app.
#include <juce_core/juce_core.h>

namespace comfort
{
enum class Wish { system, on, off };                      // saved by its number
struct Asked { bool contrast = false, stillness = false; bool operator== (const Asked&) const = default; };

// What the system says now. Windows: the contrast themes and "Animation effects". Mac: "Increase contrast" and "Reduce motion". Elsewhere it is not asked: neither.
Asked system();
inline std::function<Asked()> ask = system;               // a test answers for the system

inline Wish contrast = Wish::system, stillness = Wish::on;       // less motion is how the app comes; Full and As system are in the settings
inline Wish wish (int saved)                              { return saved == 1 ? Wish::on : saved == 2 ? Wish::off : Wish::system; }

// Puts both into effect. True: something looks different from now on.
bool apply();
} // namespace comfort
