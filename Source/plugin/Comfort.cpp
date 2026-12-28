#include "Comfort.h"
#include "Light.h"
#include "Theme.h"
#include "Mac.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#endif

namespace comfort
{
Asked system()
{
    Asked a;
   #if JUCE_WINDOWS
    HIGHCONTRASTW h {}; h.cbSize = sizeof (h); if (SystemParametersInfoW (SPI_GETHIGHCONTRAST, sizeof (h), &h, 0)) a.contrast = (h.dwFlags & HCF_HIGHCONTRASTON) != 0;
    BOOL moves = TRUE; if (SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &moves, 0)) a.stillness = ! moves;
   #elif JUCE_MAC
    const auto m = mac::comfort(); a.contrast = m.contrast; a.stillness = m.stillness;
   #endif
    return a;
}

bool apply()
{
    const auto a = ask ? ask() : Asked(); const auto of = [] (Wish w, bool asked) { return w == Wish::system ? asked : w == Wish::on; };
    const bool clear = of (contrast, a.contrast), still = of (stillness, a.stillness); if (clear == theme::contrast && still == light::calm) return false;
    theme::setContrast (clear); light::calm = theme::still = still; return true;
}
} // namespace comfort
