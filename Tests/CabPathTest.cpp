// Two cabinets in one path, or an amp without one: small rigs of every kind, then all rigs of the app in all their scenes.
#include "../Source/dsp/Catalog.h"
#include "AllRigs.h"
#include "../Source/plugin/Kinds.cpp"
#include "../Source/plugin/CabPath.cpp"

#include <cstdio>
#include <functional>

using namespace mr;

namespace
{
int wrong = 0;
using What = CabNotice::What;
constexpr const char* kAmp = "amp.london-100"; constexpr const char* kCab = "cab.weave-412m"; constexpr const char* kOther = "cab.stage-212k";

std::vector<CabNotice> of (const Registry& registry, const std::function<void (rigs::Make&)>& build, bool real = false)
{
    rigs::Make m (registry, "", "", "", 120.0, {}); m.instrument(); build (m); return cabNotices (registry, m.done().rig, real);
}
// What is expected, as text: "second 3 after 2", "none 1", with " own" for a file of the player's own.
std::string told (const std::vector<CabNotice>& all)
{
    std::string s; for (const auto& n : all) { if (! s.empty()) s += ", "; s += n.what == What::secondCabinet ? "second " + std::to_string (n.block) + " after " + std::to_string (n.first) : "none " + std::to_string (n.block); if (n.ownFile) s += " own"; } return s;
}
void expect (const char* what, const std::vector<CabNotice>& got, const std::string& want) { if (told (got) != want) { ++wrong; std::printf ("FAIL  %s: \"%s\", expected \"%s\"\n", what, told (got).c_str(), want.c_str()); } }
} // namespace

int main (int argc, char**)
{
    Registry registry; registerAll (registry);
    // One row
    expect ("an empty rig", of (registry, [] (auto&) {}), "");
    expect ("an amp and its cabinet", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, kCab); }), "");
    expect ("an amp alone", of (registry, [] (auto& m) { m.add (0, 0, kAmp); }), "none 1");
    expect ("an amp with its cabinet switched off", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.spare (0, 1, kCab); }), "none 1");
    expect ("an amp that is off", of (registry, [] (auto& m) { m.spare (0, 0, kAmp); }), "");
    expect ("a cabinet in front of the amp only", of (registry, [] (auto& m) { m.add (0, 0, kCab); m.add (0, 1, kAmp); }), "none 2");
    expect ("two cabinets in a row, an echo between them", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, kCab); m.add (0, 2, "delay.reel"); m.add (0, 3, kOther); }), "second 4 after 2");
    expect ("three cabinets in a row", of (registry, [] (auto& m) { m.add (0, 0, kCab); m.add (0, 1, kOther); m.add (0, 2, kCab); }), "second 2 after 1, second 3 after 2");
    expect ("a second cabinet that is off", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, kCab); m.spare (0, 2, kOther); }), "");
    expect ("two amps in a row, one cabinet", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, kAmp); m.add (0, 2, kCab); }), "");
    expect ("a microphone of its own behind a cabinet", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, kCab); m.add (0, 2, "cab.mic-r121"); }), "");
    expect ("a microphone is not a cabinet", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, "cab.mic-m57"); }), "none 1");
    expect ("a preamp needs none", of (registry, [] (auto& m) { m.add (0, 0, "amp.valve-di"); }), "");
    // The player's own files, captures and rotary speakers
    expect ("an impulse response is a cabinet", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, "file.impulse"); }), "");
    expect ("so is a file in the cabinet loader", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, "cab.file-loader"); }), "");
    expect ("a cabinet and an impulse response", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, kCab); m.add (0, 2, "file.impulse"); }), "second 3 after 2 own");
    expect ("an impulse response and a cabinet", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, "file.impulse"); m.add (0, 2, kCab); }), "second 3 after 2 own");
    expect ("a capture may hold the cabinet", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, "file.capture"); }), "");
    expect ("a capture in front of a cabinet", of (registry, [] (auto& m) { m.add (0, 0, "file.capture"); m.add (0, 1, kCab); }), "");
    expect ("a rotary speaker is a speaker", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, "modulation.rotary-tall"); }), "");
    expect ("a rotary speaker beside a cabinet is wanted", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, "modulation.rotary-tall"); m.add (0, 2, kCab); }), "");
    // Several rows
    expect ("one amp into two cabinets side by side", of (registry, [] (auto& m) { m.path (1); m.add (0, 0, kAmp); m.link (1, 0, 1); m.add (0, 1, kCab); m.add (1, 1, kOther); }), "");
    expect ("both of them into a third", of (registry, [] (auto& m) { m.path (1); m.add (0, 0, kAmp); m.link (1, 0, 1); m.add (0, 1, kCab); m.add (1, 1, kOther); m.link (2, 1, 0); m.cut (2, 1); m.add (0, 2, kCab); }), "second 4 after 2");
    expect ("the cabinet stands in another row", of (registry, [] (auto& m) { m.path (1); m.add (0, 0, kAmp); m.link (1, 0, 1); m.cut (1, 0); m.add (1, 1, kCab); }), "");
    expect ("the second one stands in another row", of (registry, [] (auto& m) { m.path (1); m.add (0, 0, kAmp); m.add (0, 1, kCab); m.link (2, 0, 1); m.cut (2, 0); m.add (1, 2, kOther); }), "second 3 after 2");
    expect ("a direct bass beside the amp", of (registry, [] (auto& m) { m.path (1); m.link (0, 0, 1); m.add (0, 0, kAmp); m.add (0, 1, kCab); }), "");
    expect ("part of the amp goes past the cabinet", of (registry, [] (auto& m) { m.path (1); m.add (0, 0, kAmp); m.link (1, 0, 1); m.add (0, 1, kCab); }), "");
    expect ("two amps side by side, one without", of (registry, [] (auto& m) { m.path (1); m.link (0, 0, 1); m.add (0, 0, kAmp); m.add (0, 1, kCab); m.add (1, 0, kAmp); }), "none 3");
    expect ("an amp nothing goes into", of (registry, [] (auto& m) { m.path (1); m.add (1, 0, kAmp); }), "");
    expect ("an amp that leads nowhere", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.cut (3, 0); }), "");
    // A real cabinet behind the output
    expect ("a real box behind an amp", of (registry, [] (auto& m) { m.add (0, 0, kAmp); }, true), "");
    expect ("a real box behind a cabinet of ours", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, kCab); }, true), "second 2 after 0");
    expect ("a real box behind the player's file", of (registry, [] (auto& m) { m.add (0, 0, kAmp); m.add (0, 1, "file.impulse"); }, true), "second 2 after 0 own");

    // The rigs of the app, as they open and in every scene. "all" as argument lists what is found.
    int rigsSeen = 0, second = 0, none = 0;
    for (const auto& made : starterRigs (registry))
    {
        ++rigsSeen; std::set<std::string> said;
        for (int k = -1; k < kNumScenes; ++k)
        {
            auto rig = made.rig; if (k >= 0) { const auto& scene = rig.scenes[(size_t) k]; if (scene.entries.empty()) continue; for (const auto& e : scene.entries) for (auto& b : rig.blocks) if (b.id == e.block) b.enabled = e.enabled; }
            for (const auto& n : cabNotices (registry, rig)) { std::string id; for (const auto& b : rig.blocks) if (b.id == n.block) id = b.effectId; if (said.insert (id).second) { ++(n.what == What::secondCabinet ? second : none); if (argc > 1) std::printf ("%s | %s | %s | %s\n", made.group.c_str(), made.name.c_str(), n.what == What::secondCabinet ? "second cabinet" : "no cabinet", id.c_str()); } }
        }
    }
    std::printf ("%d rigs of the app: %d with a second cabinet in one path, %d with an amp that has none\n", rigsSeen, second, none);
    return wrong != 0;
}
