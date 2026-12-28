#pragma once
#include "../engine/Engine.h"

#include <string>
#include <vector>

// Is every amplifier heard through one loudspeaker? Two cabinets one behind the other sound dull and boxy, an amp without
// one harsh and thin. This only finds them; what is said about it belongs to the window.
enum class Speaker
{
    none,
    cabinet,      // one of ours
    ownFile,      // an impulse response of the player's own
    maybe         // a capture that may hold a cabinet, or a rotary speaker: enough for an amp, never one too many
};
Speaker speakerOf (const std::string& effectId);

struct CabNotice
{
    enum class What { secondCabinet, noCabinet };
    What what = What::noCabinet;
    mr::BlockId block = 0;        // the cabinet that comes second, or the amp that has none
    mr::BlockId first = 0;        // the cabinet in front of it; 0 when that one is a real box
    bool ownFile = false;         // one of the two is a file of the player's own
};

// The rig as it stands: what is switched off counts as not there. Cabinets side by side, in two rows, are not two in one
// path; an amp is without one only when no way from it to an output passes a speaker. Preamps need none.
// realCabinet: a real box stands behind the output. Then an amp without a cabinet is right, and any cabinet is one too many.
std::vector<CabNotice> cabNotices (const mr::Registry&, const mr::RigState&, bool realCabinet = false);
