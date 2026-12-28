#pragma once
// How often the window draws what moves with the sound. The sound comes first: when the audio or the drawing itself runs
// short of time, the light goes from sixty pictures a second to thirty, and then it stands still (DESIGN_V5, step 12).
// What the hand moves is always drawn at once.
#include <algorithm>

class Effort
{
public:
    enum class Pace { full, half, still };
    // audio: the part of its time that the sound needs. drawing: the part of a second spent on drawing. Down after a quarter
    // of a second, up again only after three seconds with room to spare, so that it does not go back and forth.
    Pace step (float audio, float drawing, float seconds) noexcept
    {
        const auto wanted = [&] (float less) { return audio > 0.85f - less || drawing > 0.60f - less ? Pace::still : audio > 0.65f - less || drawing > 0.35f - less ? Pace::half : Pace::full; };
        const Pace down = wanted (0.0f), up = wanted (0.10f);
        if (down > pace_) { calm_ = 0.0f; if ((over_ += seconds) >= 0.25f) { pace_ = down; over_ = 0.0f; } }
        else { over_ = 0.0f; if (up < pace_) { if ((calm_ += seconds) >= 3.0f) { pace_ = (Pace) ((int) pace_ - 1); calm_ = 0.0f; } } else calm_ = 0.0f; }
        return pace_;
    }
    Pace pace() const noexcept { return pace_; }
private:
    Pace pace_ = Pace::full; float over_ = 0.0f, calm_ = 0.0f;
};
