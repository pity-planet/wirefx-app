// Boards to start from: what usually stands in front of an amp, the amp, and what stands behind it, with the parts that are not needed at
// once switched off. No sound of a song; nothing here is meant to be finished. RigMaker.h explains how a rig is written.

#include "RigMaker.h"

void templateRigs (const mr::Registry&, std::vector<StarterRig>&);

namespace templates
{
using namespace rigs;
constexpr const char* kGroup = "Templates";

void make (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, kGroup, "Clean Pedalboard", "Guitar: drive, clean amp, echo and room", 100, {});
        m.tags ("template 템플릿 init start board pedalboard 페달보드 guitar 기타 clean 클린");
        m.instrument();
        const auto even = m.spare (0, 0, "dynamics.ota-blend", { { "blend", 50 } }); const auto push = m.spare (0, 1, "drive.moss", { { "drive", 4 } });
        const auto amp = m.add (0, 3, "amp.black-panel-22", { { "volume", 3.4f }, { "treble", 5.5f }, { "bass", 4 } }); m.add (0, 4, "cab.delta-112k");
        const auto wide = m.spare (0, 6, "modulation.compact-chorus"); const auto echo = m.spare (0, 7, "delay.clear", { { "time", 380 }, { "feedback", 25 }, { "mix", 18 } }); const auto room = m.add (0, 8, "reverb.warm-room", { { "time", 1.4f }, { "level", 22 } });
        m.song ("Clean", "Edge", { on (push) }, "Wide", { on (even), on (wide), on (echo), set (room, { { "level", 32 } }) });
        m.macro (1, amp, "volume", 2, 8); m.macro (2, push, "drive"); m.macro (3, echo, "mix", 0, 50); m.macro (4, room, "level", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, kGroup, "Crunch Pedalboard", "Guitar: two drives into an amp on the edge", 110, {});
        m.tags ("template 템플릿 init start board pedalboard 페달보드 guitar 기타 crunch 크런치 blues 블루스 rock 록 overdrive");
        m.instrument();
        const auto one = m.spare (0, 0, "drive.moss", { { "drive", 4 } }); const auto two = m.spare (0, 1, "drive.gravel", { { "gain", 5 } });
        const auto amp = m.add (0, 3, "amp.london-50-early", { { "volumeb", 4 }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 4, "cab.weave-412m");
        const auto echo = m.spare (0, 7, "delay.dusk", { { "time", 360 }, { "intensity", 3 }, { "mix", 20 } }); const auto room = m.add (0, 8, "reverb.warm-room", { { "time", 1 }, { "level", 20 } });
        m.song ("Edge", "Crunch", { on (one) }, "Lead", { on (one), on (two), on (echo) });
        m.macro (1, amp, "volumeb", 2, 9); m.macro (2, one, "drive"); m.macro (3, echo, "mix", 0, 50); m.macro (4, room, "level", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, kGroup, "High Gain Board", "Guitar: gate, boost, high gain amp, echo", 120, {});
        m.tags ("template 템플릿 init start board guitar 기타 high gain 하이게인 metal 메탈 gate 게이트 tight");
        m.instrument();
        const auto gate = m.add (0, 0, "dynamics.tight-gate", { { "gate", 3 } }); const auto boost = m.add (0, 1, "drive.moss", { { "drive", 1 } });
        const auto amp = m.add (0, 3, "amp.master-lead-100", {}); m.add (0, 4, "cab.modern-412v");
        const auto shape = m.spare (0, 5, "filter.eq-param3", { { "midGain", 3 }, { "midFreq", 900 } }); const auto echo = m.spare (0, 7, "delay.clear", { { "time", 400 }, { "feedback", 25 }, { "mix", 18 } }); const auto room = m.add (0, 8, "reverb.near-air", { { "mix", 12 } });
        m.song ("Rhythm", "Tighter", { set (gate, { { "gate", 5 } }) }, "Lead", { on (shape), on (echo), set (room, { { "mix", 22 } }) });
        m.macro (1, boost, "drive"); m.macro (2, gate, "gate"); m.macro (3, echo, "mix", 0, 50); (void) amp;
        all.push_back (m.done());
    }
    {
        Make m (reg, kGroup, "Two Amps, Left and Right", "Guitar: one hand through two amps, wide", 100, {});
        m.tags ("template 템플릿 init start two amps dual stereo 스테레오 앰프 두 대 guitar 기타 split 병렬");
        m.instrument(); m.path (1, -9);
        const auto push = m.spare (0, 0, "drive.moss", { { "drive", 3.5f } }); m.link (1, 0, 1);
        const auto left = m.add (0, 2, "amp.black-panel-22", { { "volume", 3.6f }, { "treble", 5.5f }, { "bass", 4 } }); m.add (0, 3, "cab.delta-112k"); const auto roomA = m.add (0, 7, "reverb.warm-room", { { "time", 1.2f }, { "level", 20 } });
        const auto right = m.add (1, 2, "amp.top-boost-30", { { "volume", 2.8f }, { "treble", 5 }, { "bass", 4 }, { "cut", 4 } }); m.add (1, 3, "cab.chapel-212"); m.add (1, 7, "reverb.warm-room", { { "time", 1.2f }, { "level", 20 } });
        m.song ("Clean", "Pushed", { on (push) }, "Bigger Room", { on (push), set (roomA, { { "level", 34 }, { "time", 2.2f } }) });
        m.macro (1, left, "volume", 2, 8); m.macro (2, right, "volume", 2, 8); m.macro (3, push, "drive");
        all.push_back (m.done());
    }
    {
        Make m (reg, kGroup, "Dry in Front, Wet Behind", "Guitar: a dry amp, echoes in a row below", 90, {});
        m.tags ("template 템플릿 init start wet dry wet 웻 드라이 parallel 병렬 ambient 앰비언트 guitar 기타 split");
        m.instrument(); m.path (1, -3);
        const auto push = m.spare (0, 0, "drive.moss", { { "drive", 3.5f } }); const auto amp = m.add (0, 1, "amp.black-panel-85", { { "volume", 3.4f }, { "treble", 5.5f }, { "middle", 5 }, { "bass", 4 } }); m.add (0, 2, "cab.stage-212k"); m.link (4, 0, 1);
        const auto send = m.add (1, 4, "utility.volume", { { "position", 60 } }); const auto echo = m.add (1, 5, "delay.clear", { { "time", 420 }, { "feedback", 35 }, { "mix", 100 }, { "width", 90 } }); const auto hall = m.add (1, 7, "reverb.motion-hall", { { "decay", 4 }, { "mix", 60 } });
        m.song ("Near", "More Behind", { set (send, { { "position", 100 } }) }, "Pushed", { on (push), set (send, { { "position", 80 } }) });
        m.macro (1, send, "position"); m.macro (2, echo, "feedback", 0, 70); m.macro (3, hall, "decay", 1, 10); (void) amp;
        all.push_back (m.done());
    }
    {
        Make m (reg, kGroup, "Acoustic Through a Desk", "Acoustic pickup: tone, leveler, small room", 90, {});
        m.tags ("template 템플릿 init start acoustic 어쿠스틱 통기타 piezo 피에조 guitar 기타");
        m.instrument();
        const auto body = m.add (0, 0, "filter.acoustic-recast", { { "body", 50 }, { "level", 55 } }); const auto even = m.add (0, 1, "dynamics.optical-leveler", { { "peakReduction", 3 } }); const auto wide = m.spare (0, 3, "modulation.still-water-chorus");
        const auto echo = m.spare (0, 5, "delay.clear", { { "time", 360 }, { "feedback", 20 }, { "mix", 14 } }); const auto room = m.add (0, 7, "reverb.studio-plate", { { "decay", 1.8f }, { "mix", 14 } });
        m.song ("Strum", "Wider", { on (wide) }, "Picked", { on (echo), set (room, { { "mix", 22 } }) });
        m.macro (1, body, "body"); m.macro (2, even, "peakReduction", 0, 7); m.macro (3, room, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, kGroup, "Bass Amp Board", "Bass: leveler, amp, cabinet, chorus", 100, {});
        m.tags ("template 템플릿 init start bass 베이스 finger 핑거 amp clean 클린"); m.plays (Plays::bass, "finger pick");
        m.instrument();
        const auto hold = m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 } }); const auto amp = m.add (0, 2, "amp.flip-top-30", { { "volume", 3.8f }, { "bass", 5 }, { "treble", 5.5f } }); m.add (0, 3, "cab.flip-b115");
        const auto wide = m.spare (0, 5, "filter.bass-chorus"); const auto air = m.spare (0, 7, "reverb.near-air", { { "mix", 10 } });
        m.song ("Plain", "Brighter", { set (amp, { { "treble", 7.5f } }) }, "Wide", { on (wide), on (air) });
        m.macro (1, hold, "compress"); m.macro (2, amp, "volume", 2, 8); m.macro (3, amp, "treble");
        all.push_back (m.done());
    }
    {   // The low end does not go through the drive.
        Make m (reg, kGroup, "Bass, Drive Above 250 Hz", "Bass: firm low end, the drive on top of it", 110, {});
        m.tags ("template 템플릿 init start bass 베이스 drive 드라이브 parallel 병렬 split crossover pick 피크"); m.plays (Plays::bass, "pick drive");
        m.instrument(); m.path (1, -4);
        const auto hold = m.add (0, 0, "dynamics.fet-limiter", { { "input", 5 }, { "attack", 4 }, { "release", 7 } }); m.split (1, 0, 1, 250);
        const auto dirt = m.add (1, 1, "drive.flint", { { "distortion", 4 }, { "filter", 5 } }); m.add (1, 2, "cab.flag-b410");
        m.song ("Growl", "More", { set (dirt, { { "distortion", 6.5f } }) }, "Low End Only", { off (dirt) });
        m.macro (1, dirt, "distortion"); m.macro (2, dirt, "filter"); m.macro (3, hold, "input", 2, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, kGroup, "Voice Channel", "Voice: gate, de-esser, leveler, tone, room", 100, {});
        m.tags ("template 템플릿 init start vocal 보컬 voice 목소리 microphone 마이크 mic singing 노래"); m.plays (Plays::voice);
        m.voice (0);
        m.add (0, 0, "vocal.pop-guard"); m.add (0, 1, "vocal.breath-gate"); m.add (0, 2, "vocal.de-esser"); const auto even = m.add (0, 3, "vocal.leveller"); m.add (0, 4, "vocal.voice-eq");
        const auto two = m.spare (0, 6, "vocal.doubler"); const auto echo = m.spare (0, 8, "delay.dusk", { { "time", 340 }, { "intensity", 3 }, { "mix", 18 } }); const auto room = m.add (0, 9, "reverb.studio-plate", { { "decay", 1.6f }, { "mix", 14 } });
        m.song ("Verse", "Chorus", { on (two), set (room, { { "mix", 20 } }) }, "Echo", { on (echo) });
        m.macro (1, even, "amount"); m.macro (2, echo, "mix", 0, 45); m.macro (3, room, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, kGroup, "Guitar and Voice", "One player who sings: a row for each", 96, {});
        m.tags ("template 템플릿 init start guitar vocal 기타 보컬 singer songwriter 싱어송라이터 mic 마이크"); m.plays (Plays::voice);
        m.instrument (-3); m.voice (1);
        const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 3.2f }, { "treble", 5.5f }, { "bass", 4 } }); m.add (0, 2, "cab.delta-112k"); const auto spring = m.add (0, 5, "reverb.combo-spring", { { "time", 1.6f }, { "level", 14 } });
        m.add (1, 0, "vocal.breath-gate"); m.add (1, 1, "vocal.de-esser"); const auto even = m.add (1, 2, "vocal.leveller"); m.add (1, 3, "vocal.voice-eq"); const auto plate = m.add (1, 5, "reverb.studio-plate", { { "decay", 1.6f }, { "mix", 14 } });
        m.song ("Verse", "Chorus", { set (spring, { { "level", 22 } }), set (plate, { { "mix", 20 } }) }, "Pushed", { set (amp, { { "volume", 5 } }) });
        m.macro (1, amp, "volume", 2, 8); m.macro (2, even, "amount"); m.macro (3, plate, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, kGroup, "Synth Through Pedals", "Keys: a synth, chorus, echo and a hall", 104, { -1.3f, 0.7f, 0.5f });
        m.tags ("pad template 템플릿 init start keys 건반 신스 synth pedals 페달");
        const auto voice = m.synth ("synth.five-voice", -1, { { "cutoff", 1200 }, { "resonance", 2 }, { "env-amount", 2.5f }, { "fine-b", 8 }, { "amp-attack", 0.02f }, { "amp-release", 0.5f } });
        const auto wide = m.add (0, 1, "modulation.still-water-chorus"); const auto echo = m.spare (0, 4, "delay.clear", { { "time", 360 }, { "feedback", 30 }, { "mix", 20 } }); const auto hall = m.add (0, 5, "reverb.motion-hall", { { "decay", 2.4f }, { "mix", 20 } });
        m.song ("Plain", "Open", { set (voice, { { "cutoff", 3200 } }) }, "Echoes", { on (echo), set (hall, { { "mix", 32 } }) });
        m.macro (1, voice, "cutoff", 100, 9000); m.macro (2, echo, "mix", 0, 50); m.macro (3, hall, "mix", 0, 60); (void) wide;
        all.push_back (m.done());
    }
    {
        Make m (reg, kGroup, "Piano and Room", "Keys: an electric piano, tremolo, plate", 90, { 0.1f, 1.5f, 0.8f });
        m.tags ("chords template 템플릿 init start keys 건반 피아노 electric piano 일렉피아노");
        const auto tines = m.synth ("synth.six-op", -2, { { "sound", 1 }, { "modulation", 85 }, { "velocity", 105 } });
        const auto sway = m.spare (0, 1, "modulation.studio-tremolo", { { "depth", 40 } }); const auto wide = m.spare (0, 2, "modulation.paired-chorus"); const auto plate = m.add (0, 5, "reverb.studio-plate", { { "decay", 1.8f }, { "mix", 14 } });
        m.song ("Plain", "Swaying", { on (sway) }, "Wide", { on (wide), set (plate, { { "mix", 24 } }) });
        m.macro (1, tines, "modulation", 20, 160); m.macro (2, sway, "depth"); m.macro (3, plate, "mix", 0, 50);
        all.push_back (m.done());
    }
}
} // namespace templates

void templateRigs (const mr::Registry& registry, std::vector<StarterRig>& all) { templates::make (registry, all); }
