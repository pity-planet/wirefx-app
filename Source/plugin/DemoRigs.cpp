// Two rigs that show what the feet can do: one bass that plays two parts, and a guitar that turns round over its own loop.
//
// Footswitches 1 to 3 and the expression pedal are bound in the preset. A MIDI foot controller reaches them as
// CC 80, 81, 82 and CC 11 (PluginProcessor). DemoRigsTest measures what is promised here.
#include "RigMaker.h"

void demoRigs (const mr::Registry&, std::vector<StarterRig>&);

namespace
{
using namespace rigs;

void onePlayerTwoParts (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // Below, the string goes straight to the desk and nothing the feet do reaches it. Above, only what Upper Band makes
        // out of it goes through a guitar amp and a reverb that swells: no plain bass is in that path (Direct at 0).
        Make m (reg, "Bass Synth & Space", "One Bass, Two Parts", "Bass below, guitar above: feet 1, 2 and pedal", 96, { -5, 0.4f, -1.5f });
        m.tags ("bass 베이스 synth octave up distortion harmony fifth guitar amp two parts one player footswitch expression pedal reverse reverb UB1 UniBass Akai 풋스위치 페달 옥타브 디스토션 화음 두 파트 역잔향 상단 pick finger 핑거 피크 drive 드라이브 solo duo trio");
        m.instrument();
        m.path (1, -4);
        m.link (0, 0, 1);
        const auto hold = m.add (0, 0, "dynamics.low-control", { { "mix", 85 }, { "sclowcut", 110 }, { "ratio", 1 } });
        m.add (0, 1, "drive.velvet", { { "bass", 3.5f }, { "treble", 2.5f }, { "volume", 6 } });
        const auto top = m.add (1, 0, "pitch.upper-band", { { "upper", 85 }, { "drive", 50 }, { "tone", 3600 }, { "add", 0 }, { "harmony", 1 }, { "direct", 0 }, { "on", 1 } });
        const auto amp = m.add (1, 1, "amp.master-lead-50", { { "gain", 4.4f }, { "master", 4 }, { "bass", 3 }, { "middle", 7 }, { "treble", 5.5f } });
        m.add (1, 2, "cab.weave-412m");
        const auto rise = m.add (1, 4, "reverb.back-bloom", { { "time", 700 }, { "rise", 55 }, { "mix", 24 }, { "lowcut", 250 } });
        m.song ("Two Parts", "With the Fifth", { set (top, { { "add", 1 } }) }, "Swelling Top", { set (top, { { "add", 1 } }), set (rise, { { "mix", 62 }, { "time", 1100 } }) });
        m.macro (1, amp, "gain", 2, 8); m.macro (2, rise, "mix", 0, 85); m.macro (3, hold, "mix"); m.macro (4, top, "tone", 900, 8000);
        m.foot (1, top, "on", 0, 1); m.foot (2, top, "add", 0, 1); m.pedal (rise, "mix", 0, 85);
        all.push_back (m.done());
    }
    {   // The looper of the app stands behind the rig: what it repeats is not played through the rig again, and turning the
        // hands round does not turn the loop. The fuzz in the reverb is off, so that only the backward swell is left.
        Make m (reg, "Ambient", "Backward Over a Loop", "Feet: 1 long tail, 2 turns round, 3 holds", 84, { -12, 1.8f, 2.3f });
        m.tags ("guitar 기타 ambient 앰비언트 shoegaze 슈게이즈 reverse reverb 리버스 리버브 역잔향 reverse solo loop looper 루프 루퍼 footswitch 풋스위치 hold freeze 홀드 Keeley Loomer Boomerang clean 클린");
        m.instrument();
        const auto turn = m.add (0, 0, "delay.turned-solo", { { "solo", 0 }, { "stretch", 620 }, { "play", 0 }, { "record", 0 } });
        const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 3.6f }, { "treble", 5 }, { "middle", 5 }, { "bass", 4.5f } });
        m.add (0, 2, "cab.head-412");
        const auto blur = m.add (0, 4, "reverb.velvet-blur", { { "mode", 1 }, { "bluron", 1 }, { "fuzzon", 0 }, { "blend", 52 }, { "decay", 18 }, { "depth", 35 } });
        // The swell alone ends after half a second at most: the long tail is this hall, which foot 1 opens as well.
        const auto far = m.add (0, 5, "reverb.motion-hall", { { "decay", 5.5f }, { "mix", 0 }, { "lowcut", 180 } });
        const auto held = m.add (0, 6, "utility.freeze", { { "freeze", 0 }, { "level", -7 }, { "fadeIn", 250 }, { "fadeOut", 1800 }, { "window", 2 }, { "tone", 5000 } });
        m.song ("Over the Loop", "Wider", { set (blur, { { "blend", 68 }, { "depth", 55 } }) }, "Turned Round", { set (turn, { { "solo", 1 } }), set (blur, { { "blend", 60 } }) });
        m.macro (1, blur, "blend", 10, 90); m.macro (2, blur, "decay", 5, 90); m.macro (3, turn, "stretch", 150, 1600); m.macro (4, amp, "volumeb", 2, 7);
        m.foot (1, blur, "decay", 18, 82); m.foot (1, far, "mix", 0, 36); m.foot (2, turn, "solo", 0, 1, true); m.foot (3, held, "freeze", 0, 1, true); m.pedal (blur, "blend", 0, 90);
        all.push_back (m.done());
    }
}
} // namespace

void demoRigs (const mr::Registry& registry, std::vector<StarterRig>& all) { onePlayerTwoParts (registry, all); }
