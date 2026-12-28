// Rigs to begin with. Written by hand for this app.
//
// RigMaker.h explains how a rig is written. ArtistRigs.cpp has the tones of
// well-known players, AmbientRigs.cpp the wide spaces.
//
// Echoes and reverbs are part of the sound here, not a trace of it: a third to a
// half of what is heard, except where a style wants it dry.

#include "RigMaker.h"

namespace
{
using namespace rigs;

// --- 기타 클린 ----------------------------------------------------------------
void clean (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Guitar Clean";
    {
        Make m (reg, g, "Clear Morning", "Fender Twin that stays clear, a little spring", 96, { -1.8f, 0.1f, 1.4f });
        m.tags ("guitar clean arpeggio strumming chords jazz pop country funk Fender Twin Reverb blackface Xotic SP Compressor Xotic EP Booster spring 기타 클린 클린톤 아르페지오 펜더 트윈 리버브 스프링 컴프");
        m.instrument();
        const auto comp = m.add (0, 0, "dynamics.ota-blend", { { "comp", 0 }, { "blend", 40 }, { "highCut", 0 } });      // the stroke passes beside it
        const auto push = m.add (0, 1, "drive.linen", { { "boost", 3 } }, false);
        const auto amp = m.add (0, 2, "amp.black-panel-85", { { "volume", 3.6f }, { "treble", 6.5f }, { "middle", 5 }, { "bass", 2 } });
        m.add (0, 3, "cab.stage-212k", { { "lowcut", 70 } });
        const auto echo = m.add (0, 5, "delay.amber", { { "note", k8D }, { "mix", 26 }, { "feedback", 30 } }, false);
        const auto spring = m.add (0, 6, "reverb.combo-spring", { { "level", 26 }, { "time", 2.4f }, { "lowcut", 200 } });
        m.song ({ on (echo), set (spring, { { "level", 34 } }) }, { on (push), on (echo, { { "mix", 36 } }), set (comp, { { "comp", 1 }, { "blend", 60 } }) });
        m.macro (1, amp, "volume", 3, 9); m.macro (2, echo, "mix", 0, 60); m.macro (3, spring, "level", 0, 70);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Glass Chorus", "No amp, wide chorus and dotted-eighth echoes", 112, { -4.5f, -0.2f, -0.3f });
        m.instrument();
        m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 5 }, { "attack", 6 } });
        m.add (0, 1, "filter.eq-param3", { { "lowGain", -2 }, { "midGain", -2 }, { "midFreq", 500 }, { "highGain", 2 } });
        const auto chorus = m.add (0, 3, "modulation.sweet-chorus", { { "rate", 0.5f }, { "depth", 45 } });
        const auto echo = m.add (0, 5, "delay.driftduck", { { "note", k8D }, { "mix", 38 }, { "mode", 2 }, { "duckpost", 40 } });
        const auto plate = m.add (0, 6, "reverb.era-rack", { { "mode", 2 }, { "decay", 2.6f }, { "mix", 34 } });
        m.song ({ set (chorus, { { "depth", 65 } }), set (plate, { { "mix", 44 } }) },
                { set (echo, { { "mix", 48 }, { "feedback", 42 } }), set (plate, { { "decay", 3.8f }, { "mix", 46 } }) });
        m.macro (1, chorus, "depth"); m.macro (2, echo, "mix", 0, 65); m.macro (3, plate, "mix", 0, 70);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Flickering Light", "Small warm amp with slow tremolo", 84, { -2.6f, 0.1f, -2.4f });
        m.instrument();
        m.add (0, 1, "amp.wide-tweed", { { "volumeb", 3.2f }, { "tone", 5.5f } });
        m.add (0, 2, "cab.swing-112");
        const auto trem = m.add (0, 3, "modulation.valve-bias-tremolo", { { "level", 0 }, { "note", k8 }, { "intensity", 5 } });
        const auto spring = m.add (0, 5, "reverb.boxed-springs", { { "decay", 2.6f }, { "mix", 40 } });
        m.song ({ set (trem, { { "intensity", 7 } }), set (spring, { { "mix", 48 } }) }, { off (trem), set (spring, { { "mix", 54 } }) });
        m.macro (1, trem, "intensity"); m.macro (2, "amp.wide-tweed", "volumeb", 2, 7); m.macro (3, spring, "mix", 0, 70);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Rubber Wrist", "Tight attack, a filter follows your touch", 104, { -4.2f, 0.7f, 0.1f });
        m.instrument();
        m.add (0, 0, "dynamics.ota-squash", { { "sustain", 6 } });
        const auto touch = m.add (0, 1, "filter.env-touch", { { "sens", 55 }, { "resonance", 40 }, { "effect", 70 }, { "direct", 40 } }, false);
        m.add (0, 2, "filter.eq-tone3", { { "bass", 40 }, { "middle", 48 }, { "treble", 60 } });
        const auto phase = m.add (0, 3, "modulation.amber-phaser", { { "speed", 2.5f }, { "mix", 40 } }, false);
        m.add (0, 5, "reverb.warm-room", { { "level", 38 }, { "time", 0.9f } });
        m.song ({ on (phase) }, { on (touch), on (phase) });
        m.macro (1, touch, "sens"); m.macro (2, phase, "mix", 0, 60); m.macro (3, "reverb.warm-room", "level", 0, 70);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Twelve Rays", "Six strings that shimmer like twelve", 118, { 1.6f, 0.4f, 2.4f });
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 3 }, { "level", 5 } });
        m.add (0, 1, "pitch.twelve", { { "detune", 5 }, { "blend", 60 }, { "width", 60 }, { "treble", 1 } });
        const auto shine = m.add (0, 2, "filter.eq-tilt", { { "tilt", 1.5f } });
        m.add (0, 4, "modulation.still-detune", { { "delay", 0 }, { "detune", 6 }, { "mix", 35 }, { "width", 80 } });
        const auto hall = m.add (0, 6, "reverb.tomorrow-hall", { { "mode", 3 }, { "echomode", 0 }, { "decay", 3.6f }, { "mix", 40 } });
        m.scene (0, "Verse");
        m.scene (1, "Chorus", { set (hall, { { "mix", 52 } }), set (shine, { { "tilt", 2.5f } }) });
        m.scene (2, "Cathedral", { set (hall, { { "mode", 4 }, { "decay", 9 }, { "mix", 62 } }) });
        m.macro (1, "pitch.twelve", "blend"); m.macro (2, shine, "tilt", -4, 4); m.macro (3, hall, "mix", 0, 80);
        all.push_back (m.done());
    }
}

// --- 기타 크런치 --------------------------------------------------------------
void crunch (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Guitar Crunch";
    {
        Make m (reg, g, "Old Wooden Box", "Fender Champ: clean when soft, rough when hard", 92, { -5.8f, -0.2f, 1.8f });
        m.tags ("guitar crunch blues rock breakup touch dynamic small amp Fender Champ 5F1 tweed Ibanez TS808 Tube Screamer Deluxe Memory Man 기타 크런치 블루스 록 펜더 챔프 트위드 작은 앰프 터치 튜브스크리머");
        m.instrument();
        const auto push = m.add (0, 0, "drive.moss", { { "drive", 2.5f }, { "tone", 5 } }, false);
        const auto amp = m.add (0, 1, "amp.pocket-tweed", { { "volume", 6 } });
        m.add (0, 2, "cab.tweed-108", { { "position", 4 } });
        const auto echo = m.add (0, 4, "delay.longbucket", { { "time", 340 }, { "feedback", 3 }, { "blend", 2.5f } }, false);
        const auto room = m.add (0, 5, "reverb.small-space", { { "wet", 2.5f }, { "decay", 0.7f }, { "modulation", 0 } });
        m.song ({ set (amp, { { "volume", 7 } }) }, { on (push), on (echo), set (room, { { "wet", 3.5f } }) });
        m.macro (1, amp, "volume", 3, 9); m.macro (2, echo, "blend", 0, 7); m.macro (3, room, "wet");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Late Alley", "Singing drive with tape echo", 72, { -6.6f, 0.8f, 0.5f });
        m.instrument();
        const auto drive = m.add (0, 0, "drive.singing", { { "drive", 25 }, { "tone", 0 }, { "level", 45 }, { "direct", 20 } });
        m.add (0, 1, "amp.wide-tweed", { { "volumeb", 4.5f }, { "tone", 6 } });
        m.add (0, 2, "cab.plain-212");
        const auto tape = m.add (0, 4, "delay.reel", { { "time", 310 }, { "feedback", 32 }, { "mix", 34 } });
        const auto spring = m.add (0, 5, "reverb.combo-spring", { { "level", 38 }, { "time", 2.6f } });
        m.song ({ set (drive, { { "drive", 40 } }) }, { set (drive, { { "drive", 60 } }), set (tape, { { "mix", 44 }, { "feedback", 42 } }), set (spring, { { "level", 48 } }) });
        m.macro (1, drive, "drive", 5, 90); m.macro (2, tape, "mix", 0, 60); m.macro (3, spring, "level", 0, 70);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Front Row", "Big, firm crunch that keeps chords clear", 126, { -5.3f, 1, 1.8f });
        m.instrument();
        const auto push = m.add (0, 0, "filter.eq-param3", { { "lowCut", 110 }, { "midGain", 5 }, { "midFreq", 900 }, { "level", 5 } }, false);
        m.add (0, 1, "amp.london-50-early", { { "volumeb", 4.6f }, { "bass", 3.5f }, { "middle", 6 }, { "treble", 5.5f }, { "presence", 4 } });
        m.add (0, 2, "cab.weave-412m");
        const auto wide = m.add (0, 4, "modulation.take-doubler", { { "wet", -5 }, { "slop", 30 } }, false);
        const auto echo = m.add (0, 5, "delay.amber", { { "note", k4 }, { "mix", 34 }, { "feedback", 32 } }, false);
        m.add (0, 6, "reverb.deep-room", { { "mode", 1 }, { "decay", 1.2f }, { "mix", 30 } });
        m.song ({ on (wide) }, { on (push), on (echo) });
        m.macro (1, "amp.london-50-early", "volumeb", 2.5f, 8); m.macro (2, echo, "mix", 0, 60); m.macro (3, "reverb.deep-room", "mix", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Dry Road, Wet Road", "Drive in the middle, the space spread wide", 108, { -6, 0.9f, 1.1f });
        m.instrument();
        m.path (1, -2.5f);
        const auto drive = m.add (0, 0, "drive.workhorse", { { "drive", 25 }, { "tone", 0 }, { "level", 45 }, { "direct", 20 } });
        m.add (0, 1, "amp.black-panel-12", { { "volume", 4.5f }, { "treble", 5.5f }, { "bass", 3.5f } });
        m.add (0, 2, "cab.swing-112");
        m.link (3, 0, 1);
        m.add (1, 3, "filter.slope-cut", { { "hpFreq", 200 }, { "lpFreq", 6000 } });
        const auto echo = m.add (1, 4, "delay.twin", { { "time", 417 }, { "time2", 556 }, { "mix", 100 }, { "feedback", 30 }, { "feedback2", 30 } });
        m.add (1, 6, "reverb.open-hall", { { "level", 60 }, { "time", 3.4f }, { "direct", 60 } });
        m.song ({ set (drive, { { "drive", 40 } }) }, { set (drive, { { "drive", 60 } }), set (echo, { { "feedback", 45 }, { "feedback2", 45 } }), lift (echo, 3) });
        m.macro (1, drive, "drive", 0, 80); m.macro (2, echo, "feedback", 0, 70); m.macro (3, "reverb.open-hall", "level", 0, 100);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Spinning Horn", "Rough guitar through a slow or fast rotary", 100, { -5.2f, 1, 0.4f });
        m.instrument();
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 5 } });
        const auto drive = m.add (0, 1, "drive.dune", { { "drive", 3.5f }, { "spectrum", 4.5f } });
        const auto horn = m.add (0, 3, "modulation.rotary-tall", { { "distance", 40 }, { "drive", 3 }, { "speed", 0 } });
        m.add (0, 5, "reverb.echo-chamber", { { "mix", 34 } });
        m.song ({ set (horn, { { "speed", 1 } }) }, { set (horn, { { "speed", 1 }, { "drive", 5 } }), set (drive, { { "drive", 6 } }) });
        m.macro (1, horn, "drive"); m.macro (2, drive, "drive"); m.macro (3, "reverb.echo-chamber", "mix", 0, 60);
        all.push_back (m.done());
    }
}

// --- 기타 하이게인 ------------------------------------------------------------
void high (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Guitar High Gain";
    {
        Make m (reg, g, "Heavy Steps", "Tube Screamer into a JCM800: tight and clear", 138, { -1.7f, -0.5f, 0.3f });
        m.tags ("guitar high gain metal hard rock thrash riff palm mute rhythm Marshall JCM800 2203 1960 V30 Vintage 30 Ibanez TS808 Tube Screamer tight 기타 하이게인 메탈 헤비메탈 하드록 리프 팜뮤트 마샬 튜브스크리머");
        m.instrument();
        m.add (0, 0, "dynamics.tight-gate", { { "gate", 4 } });
        const auto push = m.add (0, 1, "drive.moss", { { "drive", 0.5f }, { "tone", 5 }, { "level", 6.6f } });
        const auto amp = m.add (0, 2, "amp.master-lead-100", { { "gain", 8 }, { "bass", 2.5f }, { "middle", 7 }, { "treble", 5.5f }, { "presence", 4 } });
        m.add (0, 3, "cab.modern-412v", { { "lowcut", 80 } });
        const auto wide = m.add (0, 5, "modulation.take-doubler", { { "wet", -4 }, { "slop", 35 } }, false);
        const auto echo = m.add (0, 6, "delay.amber", { { "note", k4 }, { "mix", 30 }, { "feedback", 30 } }, false);
        const auto room = m.add (0, 7, "reverb.deep-room", { { "mode", 1 }, { "decay", 0.8f }, { "mix", 10 }, { "lowcut", 200 } });
        m.song ({ on (wide) }, { on (echo), set (push, { { "drive", 3 }, { "level", 8.3f } }), set (room, { { "mix", 26 }, { "decay", 1.1f } }) });
        m.macro (1, amp, "gain", 4, 10); m.macro (2, echo, "mix", 0, 60); m.macro (3, room, "mix", 0, 55);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Thick Wall", "Wide distortion that sounds double-tracked", 150, { -4.8f, 0.5f, 1.3f });
        m.instrument();
        m.add (0, 0, "dynamics.hard-gate", { { "open", -50 }, { "close", -56 }, { "decay", 80 } });
        const auto drive = m.add (0, 1, "drive.foundry", { { "drive", 6 }, { "bass", 5 }, { "mid", 4.5f }, { "treble", 5 } });
        m.add (0, 2, "cab.weave-412m");
        m.add (0, 3, "modulation.take-doubler", { { "voices", 1 }, { "wet", -2 }, { "slop", 40 } });
        const auto echo = m.add (0, 5, "delay.driftduck", { { "note", k4 }, { "mix", 38 }, { "mode", 2 }, { "duckpost", 50 } }, false);
        const auto hall = m.add (0, 6, "reverb.open-hall", { { "level", 22 }, { "lowcut", 200 } });
        m.song ({ set (hall, { { "level", 34 } }) }, { on (echo), set (drive, { { "mid", 7 } }), set (hall, { { "level", 44 } }) });
        m.macro (1, drive, "drive"); m.macro (2, echo, "mix", 0, 60); m.macro (3, hall, "level", 0, 70);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Long Cry", "Endless lead sustain with trailing echoes", 88, { -1.6f, 0.7f, 0.1f });
        m.instrument();
        m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 5 } });
        const auto drive = m.add (0, 1, "drive.granite", { { "dist", 6 }, { "tone", 4.5f } });
        m.add (0, 3, "cab.weave-412m");
        const auto echo = m.add (0, 5, "delay.driftduck", { { "note", k4 }, { "mode", 2 }, { "mix", 38 }, { "feedback", 42 }, { "duckpost", 45 } });
        const auto plate = m.add (0, 6, "reverb.motion-plate", { { "decay", 3.6f }, { "mix", 34 } });
        m.song ({ set (drive, { { "dist", 7 } }) }, { set (drive, { { "dist", 8 }, { "tone", 5.5f } }), set (echo, { { "mix", 46 } }), set (plate, { { "mix", 44 } }) });
        m.macro (1, drive, "dist"); m.macro (2, echo, "mix", 0, 65); m.macro (3, plate, "mix", 0, 70);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Cotton Fuzz", "Soft fuzz melting into a swirling space", 80, { -6.2f, -0.4f, -1.7f });
        m.instrument();
        const auto fuzz = m.add (0, 0, "fuzz.loam", { { "sustain", 6.5f }, { "tone", 4.5f } });
        const auto vibe = m.add (0, 1, "modulation.lamplight-vibe", { { "speed", 2.5f }, { "intensity", 6 } }, false);
        m.add (0, 2, "cab.plain-412");
        const auto echo = m.add (0, 4, "delay.orbit", { { "time", 180 }, { "heads", 3 }, { "intensity", 2.6f }, { "mix", 36 }, { "spread", 70 } });
        const auto hall = m.add (0, 5, "reverb.swirl-hall", { { "level", 50 }, { "time", 4 } });
        m.song ({ on (vibe) }, { on (vibe), set (fuzz, { { "sustain", 8.5f }, { "tone", 6 } }), set (echo, { { "mix", 48 } }), set (hall, { { "level", 62 } }) });
        m.macro (1, fuzz, "sustain"); m.macro (2, echo, "mix", 0, 65); m.macro (3, hall, "level", 0, 85);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Saw Run", "Sharp, mid-forward distortion for fast playing", 176, { -8.4f, -0.1f, -0.9f });
        m.instrument();
        m.add (0, 0, "dynamics.tight-gate", { { "gate", 4 } });
        const auto drive = m.add (0, 1, "drive.anvil", { { "dist", 70 }, { "low", 60 }, { "high", 55 } });
        m.add (0, 2, "cab.plain-412");
        m.add (0, 3, "filter.eq-param3", { { "lowCut", 70 }, { "midGain", 2 }, { "midFreq", 1200 }, { "highCut", 9000 } });
        const auto harm = m.add (0, 4, "pitch.scale-pair", { { "mix", 40 } }, false);
        const auto plate = m.add (0, 6, "reverb.studio-plate", { { "mix", 18 } });
        m.song ({ set (drive, { { "low", 70 } }) }, { on (harm), set (plate, { { "mix", 36 } }) });
        m.macro (1, drive, "dist"); m.macro (2, harm, "mix", 0, 60); m.macro (3, plate, "mix", 0, 55);
        all.push_back (m.done());
    }
}

// --- 공간과 앰비언트 ----------------------------------------------------------
void space (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Ambient";
    {
        Make m (reg, g, "Dawn Mist", "No attack, notes bloom slowly and wide", 66, { -4.3f, 0.7f, 0.1f });
        m.instrument (-9);
        m.path (1);
        m.link (1, 0, 1);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -26 }, { "ratio", 3 } });
        const auto swell = m.add (1, 1, "dynamics.auto-swell", { { "attack", 450 } });
        m.add (1, 2, "delay.ripple", { { "note", k4 }, { "mix", 55 }, { "feedback", 45 } });
        const auto wash = m.add (1, 4, "reverb.sky-wash", { { "decay", 14 }, { "mix", 82 }, { "intensity", 45 } });
        m.song ({ set (wash, { { "intensity", 75 } }) }, { off (swell), set (wash, { { "decay", 28 } }) });
        m.macro (1, wash, "intensity"); m.macro (2, swell, "attack", 60, 1500); m.macro (3, wash, "decay", 3, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "River in Reverse", "Reversed echoes swell into the next note", 78, { -10.3f, 0.5f, 2.7f });
        m.instrument();
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 4 } });
        const auto rev = m.add (0, 2, "delay.reverie", { { "note", k4 }, { "effect", 62 }, { "octave", 25 }, { "drift", 35 } });
        const auto tail = m.add (0, 4, "reverb.shaped-tail", { { "decay", 1.4f }, { "shape", 2 }, { "mix", 48 } });
        m.add (0, 6, "reverb.mellow-hall", { { "time", 5 }, { "level", 54 } });
        m.song ({ set (rev, { { "octave", 55 } }) }, { set (rev, { { "effect", 74 }, { "direct", 45 } }), set (tail, { { "mix", 64 } }) });
        m.macro (1, rev, "effect"); m.macro (2, rev, "octave"); m.macro (3, "reverb.mellow-hall", "level");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Stardust", "A layer of light an octave above the reverb", 70, { -5.5f, -0.6f, 1.4f });
        m.instrument();
        m.path (1, 1.0f);
        m.link (1, 0, 1);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -24 } });
        const auto echo = m.add (0, 3, "delay.amber", { { "note", k8D }, { "mix", 38 }, { "feedback", 38 } });
        const auto glow = m.add (1, 2, "reverb.halo", { { "mix", 100 }, { "decay", 8 }, { "intensity", 50 } });
        m.add (1, 4, "modulation.studio-chorus", { { "rate", 0.3f }, { "depth", 40 } });
        m.song ({ set (glow, { { "intensity", 70 } }), lift (glow, 2) }, { set (echo, { { "mix", 48 } }), set (glow, { { "decay", 14 } }) });
        m.macro (1, glow, "intensity"); m.macro (2, echo, "mix", 0, 65); m.macro (3, glow, "decay", 2, 25);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Endless Stairs", "Each echo climbs one step higher", 90, { -13.4f, 0.6f, -1.5f });
        m.instrument();
        const auto stair = m.add (0, 1, "delay.stair", { { "note", k4 }, { "interval", 7 }, { "feedback", 45 }, { "mix", 48 } });
        const auto over = m.add (0, 3, "reverb.overtone", { { "wet", 8 }, { "decay", 7 } });
        m.add (0, 5, "utility.width", { { "width", 100 }, { "lowMono", 120 } });
        m.song ({ set (stair, { { "interval", 12 } }) }, { set (stair, { { "interval", 5 }, { "feedback", 60 }, { "mix", 56 } }), set (over, { { "wet", 10 } }) });
        m.macro (1, stair, "mix", 0, 75); m.macro (2, stair, "feedback", 10, 75); m.macro (3, over, "wet");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "On the Frozen Lake", "Freeze a sound and play clean above it", 60, { -10, 0.8f, 1.2f });
        m.instrument();
        m.path (1, 0.0f);
        m.link (0, 0, 1);
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 4 } });
        const auto hold = m.add (1, 0, "utility.freeze", { { "freeze", 0 }, { "fadeIn", 200 }, { "fadeOut", 1500 }, { "tone", 6000 } });
        const auto haze = m.add (1, 2, "reverb.octave-haze", { { "decay", 9 }, { "mix", 80 }, { "intensity", 50 } });
        m.add (0, 3, "delay.chorale", { { "note", k4 }, { "mix", 40 } });
        m.add (0, 5, "reverb.open-hall", { { "time", 4.5f }, { "level", 50 } });
        m.scene (0, "Live");
        m.scene (1, "Hold", { set (hold, { { "freeze", 1 } }) });
        m.scene (2, "High Mist", { set (haze, { { "intensity", 85 }, { "decay", 14 } }) });
        m.macro (1, hold, "freeze"); m.macro (2, haze, "intensity"); m.macro (3, "reverb.open-hall", "level");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Deep Cave", "Echoes bounce side to side into the distance", 76, { -9, 1.4f, 1.5f });
        m.instrument();
        const auto lattice = m.add (0, 1, "delay.lattice", { { "note_time", k8D }, { "note_timeb", k4 }, { "cross", 45 }, { "mix", 46 }, { "highcut", 6000 } });
        const auto cave = m.add (0, 3, "reverb.deep-room", { { "mode", 8 }, { "decay", 9 }, { "predelay", 60 }, { "mix", 56 } });
        m.add (0, 5, "filter.eq-param3", { { "lowGain", -2 }, { "lowCut", 70 }, { "highCut", 11000 } });
        m.song ({ set (cave, { { "mix", 68 } }) }, { set (lattice, { { "feedback", 50 }, { "feedbackb", 50 }, { "mix", 54 } }) });
        m.macro (1, lattice, "mix", 0, 70); m.macro (2, lattice, "cross", 0, 80); m.macro (3, cave, "mix", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Splinters of Light", "Notes split by pitch and scatter in time", 98, { -7.1f, -1.4f, 1.7f });
        m.instrument();
        m.path (1, 0.0f);
        m.link (1, 0, 1);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -24 } });
        const auto prism = m.add (0, 2, "delay.prism", { { "mix", 52 }, { "mode", 2 }, { "spread", 90 }, { "feedback", 35 } });
        const auto grain = m.add (1, 2, "reverb.grain-pad", { { "mix", 100 }, { "dwell", 60 } });
        m.add (1, 4, "reverb.swirl-hall", { { "time", 5 }, { "level", 65 } });
        m.song ({ lift (grain, 3) }, { set (prism, { { "mode", 3 }, { "feedback", 50 } }), set (grain, { { "condition", 1 } }) });
        m.macro (1, prism, "mix", 0, 75); m.macro (2, prism, "feedback", 0, 65); m.macro (3, grain, "dwell");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Breathing Tape", "Wobbly tape echo that swells when you stop", 82, { -10.7f, 5, -1.5f });
        m.instrument();
        m.add (0, 0, "drive.cedar", { { "gain", 1.5f }, { "tone", 4.5f } });
        const auto tape = m.add (0, 2, "delay.swelltape", { { "note", k4 }, { "mix", 48 }, { "feedback", 42 } });
        const auto bloom = m.add (0, 4, "reverb.slow-bloom", { { "decay", 9 }, { "mix", 56 }, { "ducking", 45 } });
        m.song ({ set (bloom, { { "mix", 70 }, { "rise", 2 } }) }, { set (tape, { { "swell", 90 }, { "mix", 55 } }) });
        m.macro (1, tape, "swell", 40, 1500); m.macro (2, tape, "mix", 0, 75); m.macro (3, bloom, "mix", 0, 90);
        all.push_back (m.done());
    }
}

// --- 베이스 -------------------------------------------------------------------
void bass (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Bass";
    {
        Make m (reg, g, "Round Low", "Warm vintage amp without hard edges", 88, { -6.5f, 0.6f, 1.1f });
        m.instrument();
        const auto comp = m.add (0, 0, "dynamics.opto-bass", { { "compress", 4 } });
        const auto amp = m.add (0, 1, "amp.flip-top-30", { { "volume", 4 }, { "bass", 5.5f }, { "treble", 4 } });
        m.add (0, 2, "cab.flip-b115");
        m.song ({ set (amp, { { "volume", 5 }, { "treble", 5 } }) }, { set (comp, { { "compress", 6 } }), set (amp, { { "volume", 6 }, { "treble", 6.5f } }) });
        m.macro (1, amp, "volume", 2, 8); m.macro (2, comp, "compress"); m.macro (3, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Two-Layer Drive", "Clean below 250 Hz, driven above", 124, { -2.2f, -0.3f, -2.6f });
        m.instrument();
        m.path (1, -3.0f);
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 4 } });
        m.split (1, 0, 1, 250);
        m.add (0, 1, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 5 }, { "level", 5 } });
        const auto drive = m.add (1, 1, "drive.low-iron", { { "drive", 45 }, { "tone", 0 }, { "level", 55 } });
        m.add (1, 2, "filter.slope-cut", { { "hpFreq", 220 }, { "lpFreq", 5000 } });
        m.song ({ set (drive, { { "drive", 65 } }), lift (drive, 1.5f) }, { set (drive, { { "drive", 85 }, { "tone", 15 } }), lift (drive, 3) });
        m.macro (1, drive, "drive"); m.macro (2, drive, "tone"); m.macro (3, "dynamics.opto-bass", "compress");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Firm Fingers", "Fast attack and tight lows for big stages", 110, { -4.1f, 0.2f, 5.3f });
        m.instrument();
        m.add (0, 0, "dynamics.fet-limiter", { { "input", 4.5f }, { "attack", 3 } });
        const auto amp = m.add (0, 1, "amp.touring-1200", { { "gain", 4.5f }, { "compression", 2 }, { "bass", 5.5f }, { "middle", 5.5f }, { "treble", 5.5f } });
        m.add (0, 2, "cab.plain-b410");
        const auto grit = m.add (0, 3, "drive.low-iron", { { "drive", 30 }, { "level", 45 }, { "direct", 100 } }, false, -3.0f);
        m.song ({ set (amp, { { "middle", 6.5f } }) }, { on (grit), set (amp, { { "middle", 6.5f }, { "treble", 6 } }) });
        m.macro (1, amp, "gain", 2, 8); m.macro (2, amp, "middle"); m.macro (3, amp, "compression");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Rubber Filter", "Bouncy bass that opens up the harder you play", 106, { -3.9f, 0.6f, 2.3f });
        m.instrument (-1);
        m.path (1, -2.0f);
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 } });
        m.split (1, 0, 1, 180);
        const auto sub = m.add (0, 1, "pitch.mono-octave", { { "instrument", 1 }, { "oct1", 35 }, { "tone", 400 } }, false);
        const auto wah = m.add (1, 1, "filter.env-touch", { { "range", 1 }, { "sens", 60 }, { "resonance", 60 }, { "effect", 90 }, { "direct", 20 } });
        m.song ({ on (sub) }, { on (sub), set (wah, { { "resonance", 80 }, { "decay", 60 } }) });
        m.macro (1, wah, "sens"); m.macro (2, wah, "resonance"); m.macro (3, sub, "oct1");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Sliding Song", "Blooms and sways like a fretless", 74, { 0, -0.5f, 0.9f });
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 3 }, { "level", 5 } });
        m.add (0, 1, "pitch.fretless", { { "attack", 40 }, { "blur", 0 }, { "resonance", 40 }, { "voicing", 1 }, { "depth", 60 } });
        const auto chorus = m.add (0, 3, "modulation.studio-chorus", { { "rate", 0.4f }, { "depth", 35 }, { "lowcut", 200 } });
        const auto plate = m.add (0, 5, "reverb.era-rack", { { "mode", 2 }, { "mix", 32 }, { "lowcut", 250 }, { "decay", 2.2f } });
        m.scene (0, "Backing");
        m.scene (1, "Melody", { set (chorus, { { "depth", 55 } }), set (plate, { { "mix", 48 } }) });
        m.scene (2, "Long Room", { set (chorus, { { "depth", 55 } }), set (plate, { { "decay", 6 }, { "mix", 58 } }) });
        m.macro (1, "pitch.fretless", "depth"); m.macro (2, chorus, "depth"); m.macro (3, plate, "mix", 0, 75);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Mud Fuzz", "Low end stays solid while the top grinds", 96, { 3.8f, 0.9f, 0.5f });
        m.instrument();
        m.path (1, -6.0f);
        m.split (0, 0, 1, 250);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -26 }, { "ratio", 6 }, { "level", 6 } });
        const auto fuzz = m.add (1, 0, "fuzz.peat", { { "sustain", 6 }, { "tone", 5 } });
        m.add (1, 1, "cab.plain-b410");
        const auto phase = m.add (1, 2, "modulation.amber-phaser", { { "speed", 2 } }, false);
        m.song ({ set (fuzz, { { "sustain", 7.5f } }) }, { on (phase), set (fuzz, { { "sustain", 9 }, { "tone", 6.5f } }) });
        m.macro (1, fuzz, "sustain"); m.macro (2, fuzz, "tone"); m.macro (3, phase, "mix", 0, 60);
        all.push_back (m.done());
    }
}

// --- 보컬 ---------------------------------------------------------------------
void vocal (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Vocal";
    {
        Make m (reg, g, "Close Voice", "Clean vocal with a short plate", 90, { -3.1f, 0.1f, 0.5f });
        m.voice (0);
        m.add (0, 0, "vocal.pop-guard");
        m.add (0, 1, "vocal.de-esser", { { "amount", 6 }, { "threshold", -20 } });
        m.add (0, 2, "vocal.leveller", { { "amount", 55 } });
        m.add (0, 3, "vocal.voice-eq", { { "lowCut", 80 }, { "mud", -2 }, { "presence", 1.5f }, { "air", 2 } });
        const auto echo = m.add (0, 5, "delay.amber", { { "note", k4 }, { "mix", 26 }, { "feedback", 28 }, { "duckpost", 50 } }, false);
        const auto plate = m.add (0, 6, "reverb.era-rack", { { "mode", 2 }, { "mix", 28 }, { "lowcut", 200 } });
        m.song ({ on (echo), set (plate, { { "mix", 36 } }) }, { on (echo, { { "mix", 34 } }), set (plate, { { "mix", 40 }, { "decay", 2.6f } }) });
        m.macro (1, "vocal.leveller", "amount"); m.macro (2, echo, "mix", 0, 55); m.macro (3, plate, "mix", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Wide Chorus", "Doubled voices open up in the chorus", 120, { -4.6f, -1, -0.9f });
        m.voice (0);
        m.path (1, -1.0f);
        m.add (0, 0, "vocal.strip", { { "gate", 15 }, { "level", 50 } });
        m.link (1, 0, 1);
        const auto twin = m.add (0, 2, "vocal.doubler", { { "voices", 2 }, { "level", -9 } }, false);
        m.add (1, 2, "delay.twin", { { "time", 250 }, { "time2", 375 }, { "mix", 100 }, { "highcut", 5000 }, { "highcut2", 5000 } });
        const auto hall = m.add (1, 4, "reverb.open-hall", { { "time", 2.2f }, { "level", 62 }, { "lowcut", 220 }, { "direct", 40 } });
        m.song ({ on (twin), lift (hall, 3) }, { on (twin, { { "voices", 4 }, { "width", 100 } }), set (hall, { { "time", 3.5f } }), lift (hall, 4) });
        m.macro (1, twin, "level", -24, 0); m.macro (2, hall, "time", 0.6f, 7); m.macro (3, hall, "level", 0, 100);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Beyond the Radio", "A narrow, gritty old broadcast voice", 102, { -5.4f, 0.8f, -0.4f });
        m.voice (0);
        m.add (0, 0, "vocal.leveller", { { "amount", 70 } });
        const auto radio = m.add (0, 1, "vocal.small-speaker", { { "type", 2 }, { "grit", 40 } });
        const auto slap = m.add (0, 3, "delay.reel", { { "time", 115 }, { "feedback", 12 }, { "mix", 32 } });
        m.add (0, 5, "reverb.small-space", { { "wet", 7 } });
        m.scene (0, "Radio");
        m.scene (1, "Bare Voice", { off (radio) });
        m.scene (2, "Megaphone", { set (radio, { { "type", 1 }, { "grit", 60 } }), set (slap, { { "mix", 40 } }) });
        m.macro (1, radio, "grit"); m.macro (2, slap, "mix", 0, 60); m.macro (3, "reverb.small-space", "wet");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Choir of One", "Several singers behind a single voice", 68, { -3.7f, 0.4f, 1.1f });
        m.voice (0);
        m.add (0, 0, "vocal.strip", { { "gate", 15 }, { "level", 45 } });
        const auto choir = m.add (0, 1, "vocal.choir", { { "singers", 6 }, { "level", -8 } });
        const auto hall = m.add (0, 4, "reverb.era-rack", { { "mode", 8 }, { "decay", 5 }, { "mix", 42 }, { "lowcut", 180 } });
        m.song ({ set (choir, { { "singers", 10 }, { "sections", 1 }, { "level", -5 } }) }, { off (choir), set (hall, { { "mix", 54 } }) });
        m.macro (1, choir, "singers"); m.macro (2, choir, "level", -24, 0); m.macro (3, hall, "mix", 0, 80);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Night Whisper", "Dark and close, with a whisper on top", 64, { -3.9f, 0, -1.3f });
        m.voice (0);
        m.path (1, -7.0f);
        m.add (0, 0, "vocal.strip", { { "gate", 10 }, { "level", 55 }, { "body", 2 }, { "air", 3 } });
        m.link (1, 0, 1);
        const auto breath = m.add (1, 1, "vocal.whisper");
        m.add (1, 2, "delay.driftduck", { { "note", k8 }, { "mix", 40 }, { "mode", 2 } });
        const auto room = m.add (0, 4, "reverb.warm-room", { { "level", 42 }, { "time", 0.8f } });
        m.song ({ lift (breath, 3), set (room, { { "level", 52 } }) }, { off (breath), set (room, { { "time", 1.8f }, { "level", 62 } }) });
        m.macro (1, breath, "whisper"); m.macro (2, "delay.driftduck", "mix"); m.macro (3, room, "level", 0, 85);
        all.push_back (m.done());
    }
}

// --- 악기와 노래 --------------------------------------------------------------
void together (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Instrument + Vocal";
    {
        Make m (reg, g, "Acoustic and Voice", "Woody guitar with a clear voice in front", 86, { -7.6f, 0.3f, -0.1f });
        m.instrument (-3);
        m.voice (3);
        m.path (4, -3.5f);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -22 }, { "ratio", 2.5f }, { "level", 4 } });
        m.add (0, 1, "filter.acoustic-recast", { { "body", 55 } });
        const auto wide = m.add (0, 3, "modulation.studio-chorus", { { "rate", 0.35f }, { "depth", 30 }, { "effect", 60 } }, false);
        m.add (3, 0, "vocal.strip", { { "gate", 15 }, { "level", 50 } });
        const auto twin = m.add (3, 2, "vocal.doubler", { { "level", -10 } }, false);
        m.link (4, 0, 4, -5);
        m.link (4, 3, 4);
        const auto hall = m.add (4, 5, "reverb.open-hall", { { "level", 100 }, { "direct", 0 }, { "time", 2.4f }, { "lowcut", 200 } });
        m.song ({ on (wide), on (twin) }, { on (wide), set (hall, { { "time", 3.4f } }), lift (hall, 3) });
        m.macro (1, "filter.acoustic-recast", "body"); m.macro (2, twin, "level", -24, 0); m.macro (3, hall, "level");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Small Café Duo", "Clean electric and a warm voice in one room", 94, { -5.7f, 0.3f, 0.5f });
        m.instrument (-4);
        m.voice (3);
        const auto trem = m.add (0, 0, "modulation.neon-tremolo", { { "level", 0 }, { "note", k8 }, { "intensity", 4 } }, false);
        m.add (0, 1, "amp.black-panel-12", { { "volume", 3 } });
        m.add (0, 2, "cab.cream-112");
        m.add (0, 4, "reverb.combo-spring", { { "level", 38 } });
        m.add (3, 0, "vocal.strip", { { "gate", 15 }, { "level", 50 }, { "body", 1 } });
        const auto echo = m.add (3, 3, "delay.reel", { { "time", 140 }, { "feedback", 15 }, { "mix", 26 } });
        const auto room = m.add (3, 4, "reverb.warm-room", { { "level", 40 }, { "time", 1.1f } });
        m.song ({ on (trem), set (room, { { "level", 50 } }) }, { set (echo, { { "time", 320 }, { "mix", 36 } }), set (room, { { "level", 54 } }) });
        m.macro (1, "amp.black-panel-12", "volume", 2, 6); m.macro (2, echo, "mix", 0, 55); m.macro (3, room, "level", 0, 75);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Bass and Sing", "Firm bass and a wide voice, kept apart", 116, { -5.5f, -0.3f, 0.2f });
        m.instrument (-3);
        m.voice (3);
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 } });
        const auto drive = m.add (0, 1, "drive.cobalt", { { "drive", 3 }, { "blend", 3 } }, false);
        m.add (0, 2, "filter.eq-bass4", { { "low", 2 }, { "lowMid", -2 }, { "highMid", 2 } });
        m.add (3, 0, "vocal.strip", { { "gate", 20 }, { "level", 55 }, { "lowCut", 120 } });
        const auto harm = m.add (3, 1, "vocal.harmony", { { "level1", -9 } }, false);
        const auto plate = m.add (3, 4, "reverb.studio-plate", { { "mix", 32 }, { "lowcut", 250 } });
        m.song ({ on (drive), on (harm) }, { on (drive, { { "drive", 5 } }), set (plate, { { "mix", 44 } }) });
        m.macro (1, drive, "drive"); m.macro (2, harm, "level1", -30, 0); m.macro (3, plate, "mix", 0, 65);
        all.push_back (m.done());
    }
}

// --- 실험 ---------------------------------------------------------------------
void lab (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Experimental";
    {
        Make m (reg, g, "Talking Machine", "Sing, and it speaks in chords", 110, { -8, 2, 1.6f });
        m.voice (0);
        m.add (0, 0, "vocal.leveller", { { "amount", 60 } });
        const auto voc = m.add (0, 1, "vocal.vocoder", { { "chord", 4 }, { "spread", 40 } });
        const auto robot = m.add (0, 2, "vocal.robot", {}, false);
        m.add (0, 4, "modulation.still-water-chorus");
        m.add (0, 6, "reverb.era-rack", { { "mode", 2 }, { "mix", 34 } });
        m.scene (0, "Minor");
        m.scene (1, "Major", { set (voc, { { "chord", 3 } }) });
        m.scene (2, "One Note", { off (voc), on (robot) });
        m.macro (1, voc, "formant"); m.macro (2, voc, "spread"); m.macro (3, "reverb.era-rack", "mix", 0, 70);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Chewed Tape", "Dragging, dropping tape with lo-fi grain", 84, { -6.2f, 0.9f, 1.6f });
        m.instrument();
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 5 } });
        const auto grid = m.add (0, 1, "drive.grid", { { "bits", 10 }, { "rate", 14000 }, { "mix", 45 }, { "smooth", 50 } });
        const auto tape = m.add (0, 2, "modulation.chewed-tape", { { "feedback", 20 }, { "distortion", 30 }, { "level", 1 }, { "highcut", 8000 }, { "flutter", 45 }, { "dropouts", 25 } });
        m.add (0, 4, "delay.dusk", { { "time", 420 }, { "mix", 38 } });
        m.add (0, 6, "reverb.warm-room", { { "level", 46 }, { "time", 1.6f } });
        m.song ({ set (tape, { { "flutter", 65 } }) }, { set (grid, { { "bits", 6 }, { "rate", 7000 }, { "mix", 70 } }), set (tape, { { "dropouts", 55 } }) });
        m.macro (1, tape, "flutter"); m.macro (2, grid, "mix"); m.macro (3, "reverb.warm-room", "level", 0, 80);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Metal Bells", "Every note rings like a bell or a plate", 92, { -7.1f, -0.9f, 4.5f });
        m.instrument();
        m.path (1, -1.0f);
        m.link (0, 0, 1);
        const auto ring = m.add (1, 0, "modulation.carrier-ring", { { "freq", 520 }, { "mix", 100 } });
        m.add (1, 1, "filter.slope-cut", { { "hpFreq", 250 }, { "lpFreq", 6500 } });
        const auto echo = m.add (1, 3, "delay.halo", { { "note", k8D }, { "mix", 40 } });
        m.add (1, 5, "reverb.bright-sheet", { { "level", 62 } });
        m.scene (0, "Bell");
        m.scene (1, "Plate", { set (ring, { { "freq", 1180 } }), set (echo, { { "mix", 55 } }) });
        m.scene (2, "Gong", { set (ring, { { "freq", 137 } }) });
        m.macro (1, ring, "freq", 60, 2000); m.macro (2, echo, "mix", 0, 75); m.macro (3, "reverb.bright-sheet", "level");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Sliced Time", "Long chords cut to the beat and reshuffled", 122, { -10, -0.7f, 1.3f });
        m.instrument();
        m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 7 } });
        const auto slicer = m.add (0, 1, "modulation.pattern-slicer", { { "duty", 50 }, { "attack", 50 }, { "pattern", 3 }, { "direct", 15 } });
        const auto shards = m.add (0, 3, "delay.shards", { { "note", k4 }, { "mix", 50 }, { "octaves", 30 } });
        m.add (0, 5, "reverb.motion-plate", { { "decay", 3.4f }, { "mix", 40 } });
        m.scene (0, "Slice");
        m.scene (1, "Scatter", { set (slicer, { { "pattern", 6 } }), set (shards, { { "reverse", 60 }, { "octaves", 60 } }) });
        m.scene (2, "Pieces Only", { off (slicer), set (shards, { { "mix", 70 } }) });
        m.macro (1, slicer, "direct"); m.macro (2, shards, "mix", 0, 80); m.macro (3, "reverb.motion-plate", "mix", 0, 75);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Guitar as Synth", "Pluck a string or a key, hear a fat synth", 108, { -11.4f, -1.4f, 2.4f });
        m.tags ("synth synthesizer guitar synth keys fat lead 신스 신디사이저 기타 신스 건반");
        m.instrument (-2);
        m.path (1, -3.0f);
        m.link (0, 0, 1);
        const auto lead = m.add (0, 0, "pitch.funk-ladder", { { "level", 0 }, { "filter", 600 }, { "decay", 350 } });
        m.add (0, 1, "modulation.ensemble-chorus", { { "level", 4 }, { "trim", 0 }, { "output", 1 }, { "rate", 3 } });
        const auto pad = m.add (1, 0, "pitch.pulse-strings", { { "level", 0 }, { "attack", 400 }, { "chorus", 60 } });
        m.add (1, 2, "reverb.swirl-hall", { { "time", 4 }, { "level", 66 } });
        m.add (0, 4, "delay.amber", { { "note", k8D }, { "mix", 38 } });
        // And the fat synthesizer itself: two saws and a pulse an octave down, through the same chorus and echo.
        const auto keys = m.keys (2, "synth.five-voice", { -10.1f, 0.8f, 1.3f }, { { "cutoff", 620 }, { "resonance", 3.5f }, { "env-amount", 4.5f }, { "filter-keys", 1 }, { "shape-a", 0 }, { "shape-b", 4 }, { "width-b", 40 }, { "freq-b", -12 }, { "fine-b", 10 }, { "mix-a", 9 }, { "mix-b", 9 }, { "voices", 1 }, { "filter-attack", 0.002f }, { "filter-decay", 0.45f }, { "filter-sustain", 3 }, { "filter-release", 0.3f }, { "amp-attack", 0.002f }, { "amp-decay", 1 }, { "amp-sustain", 8 }, { "amp-release", 0.25f }, { "spread", 40 } }, -3);
        m.link (1, 2, 0, -3);
        m.song ({ lift (pad, 3), set (keys, { { "filter-decay", 0.8f }, { "filter-sustain", 5 } }) }, { set (lead, { { "wave", 6 }, { "filter", 1200 }, { "decay", 800 } }), set (keys, { { "cutoff", 1200 }, { "filter-decay", 1.3f }, { "amp-release", 0.6f } }) });
        m.macro (1, lead, "filter", 150, 5000); m.macro (2, lead, "decay", 40, 2500); m.macro (3, "delay.amber", "mix", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Low Cloud Walk", "Reversed, swaying guitar over a low drone", 70, { -9, -0.6f, 1.7f });
        m.instrument();
        m.add (0, 0, "pitch.triad-drone", { { "level", -26 }, { "attack", 1500 } });
        const auto shift = m.add (0, 2, "modulation.frequency-shift", { { "feedback", 0 }, { "freq", 2.5f }, { "mix", 45 }, { "direction", 2 } });
        const auto aura = m.add (0, 3, "delay.aura", { { "effect", 62 }, { "spreadtime", 65 } });
        const auto bloom = m.add (0, 5, "reverb.glint-bloom", { { "decay", 7 }, { "mix", 56 } });
        m.scene (0, "Float");
        m.scene (1, "Blur", { set (aura, { { "effect", 82 } }), set (bloom, { { "mix", 72 } }) });
        m.scene (2, "Drift Apart", { set (shift, { { "freq", 38 }, { "mix", 55 } }) });
        m.macro (1, "pitch.triad-drone", "level", -50, -14); m.macro (2, aura, "effect"); m.macro (3, bloom, "mix", 0, 85);
        all.push_back (m.done());
    }
}
} // namespace

std::vector<StarterRig> starterRigs (const mr::Registry& registry)
{
    std::vector<StarterRig> all;
    artistRigs (registry, all);
    slowdiveRigs (registry, all);
    songRigs (registry, all);
    radioheadSongs (registry, all);
    macDeMarcoSongs (registry, all);
    kingKruleSongs (registry, all);
    johnMayerSongs (registry, all);
    hyukohSongs (registry, all);
    menITrustSongs (registry, all);
    parasolSongs (registry, all);
    hendrixVaughanSongs (registry, all);
    nirvanaStrokesSongs (registry, all);
    arcticSilicaSongs (registry, all);
    templateRigs (registry, all);
    jrockRigs (registry, all);
    bassRigs (registry, all);
    keysRigs (registry, all);
    ambientRigs (registry, all);
    clean (registry, all);
    crunch (registry, all);
    high (registry, all);
    space (registry, all);
    bass (registry, all);
    vocal (registry, all);
    together (registry, all);
    lab (registry, all);
    demoRigs (registry, all);
    presetFacts (all);
    return all;
}
