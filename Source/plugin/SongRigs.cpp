// One preset for one song: Radiohead, Mac DeMarco, King Krule, John Mayer, and eleven more artists.
//
// They are starting points for playing those parts. The chain follows what the part needs:
// one guitar or two, amp or none, what moves, where the space lies. None of it says what
// the players used, and nothing of the recordings is in here.
//
// Echo times are in milliseconds, so they stay as they are when a tempo is tapped. The
// tempo of a rig is only a starting value, not the tempo of the record.
// A path that waits is closed by a Treadle Level at 0; the scene that needs it opens it.
// Presets for the keys of a song begin with one of our own instruments (Make::synth): they play from MIDI,
// the screen or the computer's keyboard and need nothing plugged in. No amp. The first word of their tags
// says how KeysRigsTest plays them.

#include "RigMaker.h"

void songRigs (const mr::Registry&, std::vector<StarterRig>&);

namespace
{
using namespace rigs;

void radiohead (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Radiohead";
    {   // Two players from one hand: the strummed body on the left, an amp on the right.
        Make m (reg, g, "High and Dry", "Strummed acoustic, an electric joins later", 88, { -6.5f, -0.8f, 2.5f });
        m.tags ("radiohead radio head thom yorke jonny greenwood ed o'brien 라디오헤드 라디오 헤드 톰 요크 the bends 더 벤즈 벤즈 1995 하이 앤 드라이 하이 앤드 드라이 high & dry guitar 기타 acoustic electric 통기타 어쿠스틱 strum strumming 스트로크 스트럼 clean 클린 two guitars 90s 90년대 rock");
        m.instrument (0, -0.35f);
        m.path (1, -2, 0.45f);
        const auto body = m.add (0, 0, "filter.acoustic-shimmer", { { "mode", 1 }, { "body", 4.5f }, { "top", 8 }, { "shimmer", 7 } });
        m.add (0, 1, "dynamics.optical-leveler", { { "peakReduction", 3.5f } });
        const auto room = m.add (0, 3, "reverb.warm-room", { { "time", 0.9f }, { "level", 28 } });
        m.link (0, 0, 1);
        const auto electric = m.add (1, 0, "utility.volume", { { "position", 0 } });
        const auto edge = m.spare (1, 1, "drive.gravel", { { "gain", 4.5f } });
        const auto amp = m.add (1, 2, "amp.black-panel-pro", { { "volume", 4 }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (1, 3, "cab.cream-112");
        const auto echo = m.add (1, 5, "delay.longbucket", { { "time", 340 }, { "feedback", 3 }, { "blend", 2.5f }, { "mod", 2 } });
        m.song ("Strum", "Electric Joins", { set (electric, { { "position", 100 } }), set (room, { { "level", 34 } }) },
                "Lead Line", { set (electric, { { "position", 100 } }), on (edge), set (amp, { { "volume", 4.6f } }), set (echo, { { "blend", 4 }, { "feedback", 4 } }), lift (room, -4) });
        m.macro (1, electric, "position"); m.macro (2, body, "top"); m.macro (3, echo, "blend", 0, 6);
        all.push_back (m.done());
    }
    {   // The treadle stands at the toe in the last scene: rock it with the foot.
        Make m (reg, g, "Just", "Crunchy chords, then two octaves up", 90, { -12.4f, 0.1f, -0.2f });
        m.tags ("radiohead radio head jonny greenwood 라디오헤드 라디오 헤드 조니 그린우드 the bends 더 벤즈 1995 저스트 guitar electric 기타 rhythm lead crunch distortion 크런치 디스토션 whammy 와미 pitch pedal squeal solo 솔로 alternative rock 얼터너티브 90s 90년대");
        m.instrument();
        const auto bend = m.spare (0, 0, "pitch.treadle", { { "mode", 0 }, { "position", 100 } });
        const auto dist = m.spare (0, 1, "drive.scoria", { { "gain", 5.5f }, { "bass", 5.5f }, { "contour", 3 }, { "treble", 6.5f } });
        const auto amp = m.add (0, 2, "amp.class-a-30", { { "volumeb", 4.6f }, { "treble", 6 }, { "bass", 4.5f } });
        m.add (0, 3, "cab.mixed-212");
        const auto two = m.spare (0, 5, "modulation.take-doubler", { { "voices", 0 }, { "wet", -2 }, { "slop", 35 } });
        const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.6f }, { "level", 28 } });
        m.song ("Strum", "Climb", { on (dist), on (two) }, "Squeal", { on (dist, { { "gain", 7 } }), on (bend), set (room, { { "time", 1.2f }, { "level", 46 } }) });
        m.macro (1, amp, "volumeb", 3, 8); m.macro (2, dist, "gain", 2, 10); m.macro (3, bend, "position"); m.pedal (bend, "position");
        all.push_back (m.done());
    }
    {   // One arpeggio from start to end; what changes is what stands behind it.
        Make m (reg, g, "Street Spirit (Fade Out)", "Even clean arpeggio with voices behind it", 138, { -11.2f, 0.9f, -3.1f });
        m.tags ("radiohead radio head ed o'brien 라디오헤드 라디오 헤드 the bends 더 벤즈 1995 스트리트 스피릿 페이드 아웃 guitar electric 기타 arpeggio 아르페지오 picking fingerpicking 피킹 clean 클린 delay 딜레이 choir 합창 sad 슬픈 90s 90년대");
        m.instrument();
        m.path (1, -5);
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 4 } });
        m.add (0, 1, "amp.black-panel-85", { { "volume", 3.4f }, { "treble", 6.5f }, { "middle", 5 }, { "bass", 4 } });
        m.add (0, 2, "cab.stage-212n");
        const auto echo = m.add (0, 4, "delay.clear", { { "time", 340 }, { "feedback", 22 }, { "mix", 18 }, { "highcut", 6500 }, { "width", 80 } });
        const auto hall = m.add (0, 6, "reverb.motion-hall", { { "decay", 2.4f }, { "mix", 24 } });
        m.link (1, 0, 1);
        const auto voices = m.add (1, 1, "utility.volume", { { "position", 0 } });
        m.add (1, 2, "pitch.choir-stack", { { "dry", 0 }, { "oct1", 45 }, { "up1", 65 }, { "attack", 900 }, { "cutoff", 2600 }, { "detune", 45 } });
        m.add (1, 3, "modulation.voices-chorus", { { "voices", 2 }, { "mix", 60 } });
        m.add (1, 5, "reverb.cumulus", { { "decay", 7 }, { "mix", 75 }, { "tone", 4.5f } });
        m.song ("Arpeggio", "Voices", { set (voices, { { "position", 100 } }) },
                "Fade Out", { set (voices, { { "position", 80 } }), set (echo, { { "mix", 36 }, { "feedback", 48 } }), set (hall, { { "decay", 7 }, { "mix", 48 } }) });
        m.macro (1, echo, "mix", 0, 50); m.macro (2, voices, "position"); m.macro (3, hall, "mix", 0, 70);
        all.push_back (m.done());
    }
    {   // The low riff carries its own octave, as a cello beside the guitar would.
        Make m (reg, g, "Airbag", "Low fuzzed riff, then chopped in pieces", 86, { -5.6f, 1.7f, 0.3f });
        m.tags ("radiohead radio head jonny greenwood 라디오헤드 라디오 헤드 ok computer okay computer ok컴퓨터 오케이 컴퓨터 1997 에어백 guitar electric 기타 riff 리프 fuzz 퍼즈 octave 옥타브 glitch 글리치 cut up stutter alternative rock 얼터너티브 90s 90년대");
        m.instrument();
        const auto low = m.add (0, 0, "pitch.mono-octave", { { "oct1", 45 }, { "tone", 3000 } });
        const auto fuzz = m.add (0, 1, "drive.scoria", { { "gain", 5 }, { "bass", 6 }, { "contour", 2.5f }, { "treble", 6 } });
        m.add (0, 2, "amp.top-boost-modern", { { "volume", 4 }, { "treble", 5 }, { "bass", 5 }, { "master", 7 } });
        m.add (0, 3, "cab.chapel-212g");
        const auto side = m.spare (0, 4, "modulation.trem-pan", { { "mode", 2 }, { "rate", 2.9f }, { "depth", 65 } });
        const auto chop = m.spare (0, 5, "delay.fourshot", { { "time", 175 }, { "effect", 95 }, { "feedback", 45 }, { "direct", 60 }, { "highcut", 7000 } });
        const auto echo = m.add (0, 6, "delay.tilt", { { "time", 350 }, { "mix", 18 }, { "feedback", 28 }, { "mode", 1 } });
        const auto hall = m.add (0, 7, "reverb.mellow-hall", { { "time", 2.2f }, { "level", 28 } });
        m.song ("Low Riff", "Verse Glow", { off (low), off (fuzz), on (side), set (echo, { { "mix", 36 }, { "feedback", 40 } }), set (hall, { { "level", 44 } }) },
                "Cut Up", { off (low), on (chop), set (echo, { { "mix", 26 } }) });
        m.macro (1, fuzz, "gain", 1, 9); m.macro (2, low, "oct1"); m.macro (3, chop, "effect"); m.macro (4, echo, "mix", 0, 60);
        all.push_back (m.done());
    }
    {   // Three songs in one. The pedal sweeps a filter behind the amp; macro 2 brings it in.
        Make m (reg, g, "Paranoid Android", "Woody arpeggio, outburst, slow voices", 82, { -11, -1.2f, 1 });
        m.tags ("radiohead radio head jonny greenwood ed o'brien 라디오헤드 라디오 헤드 ok computer okay computer ok컴퓨터 오케이 컴퓨터 1997 파라노이드 안드로이드 패러노이드 guitar electric acoustic 기타 arpeggio 아르페지오 distortion 디스토션 filter 필터 solo 솔로 choir epic 90s 90년대");
        m.instrument();
        m.path (1, -3);
        const auto body = m.add (0, 0, "filter.acoustic-recast", { { "body", 60 }, { "level", 55 } });
        const auto dist = m.spare (0, 1, "drive.scoria", { { "gain", 6.5f }, { "bass", 6 }, { "contour", 3.5f }, { "treble", 7 } });
        const auto amp = m.add (0, 2, "amp.transistor-chorus-120", { { "volume", 1.8f }, { "treble", 5 }, { "bass", 5.5f }, { "chorus", 1 } });
        m.add (0, 3, "cab.solid-212");
        const auto sweep = m.add (0, 4, "filter.wah-reso", { { "position", 55 }, { "effect", 0 }, { "direct", 100 } });
        const auto hall = m.add (0, 6, "reverb.big-space", { { "decay", 2.2f }, { "mix", 18 } });
        m.link (4, 0, 1);
        const auto voices = m.add (1, 4, "utility.volume", { { "position", 0 } });
        m.add (1, 6, "reverb.night-drift", { { "mode", 1 }, { "decay", 7 }, { "mix", 100 }, { "depth", 40 }, { "filter", 5 } });
        m.song ("Arpeggio", "Outburst", { off (body), on (dist), set (hall, { { "mix", 12 } }) },
                "Slow Voices", { off (body), set (voices, { { "position", 100 } }), set (amp, { { "volume", 1.6f } }), set (hall, { { "mix", 38 }, { "decay", 5 } }) });
        m.macro (1, dist, "gain", 2, 10); m.macro (2, sweep, "effect"); m.macro (3, voices, "position"); m.pedal (sweep, "position");
        all.push_back (m.done());
    }
    {   // The last scene echoes until it slides away: the pedal holds how long.
        Make m (reg, g, "Karma Police", "Woolly mids, a piano on keys, then a meltdown", 74, { -5.8f, -0.1f, 0 });
        m.tags ("radiohead radio head ed o'brien 라디오헤드 라디오 헤드 ok computer okay computer ok컴퓨터 오케이 컴퓨터 1997 카르마 폴리스 카마 폴리스 guitar electric 기타 rhythm backing 반주 mids self oscillation 자가발진 runaway delay 딜레이 90s 90년대 piano 피아노 keys synth 건반 신스");
        m.instrument();
        m.add (0, 0, "dynamics.shunt-jfet", { { "sustain", 4 } });
        const auto left = m.spare (0, 1, "pitch.low-chord", { { "octave", 55 }, { "range", 55 } });
        const auto amp = m.add (0, 2, "amp.single-six-10", { { "volume", 3.8f }, { "tone", 4.5f } });
        m.add (0, 3, "cab.oval-609");
        const auto spin = m.spare (0, 5, "delay.runaway", { { "time", 340 }, { "treadle", 40 }, { "bend", 12 }, { "howl", -14 }, { "mix", 46 }, { "highcut", 5000 } });
        const auto room = m.add (0, 7, "reverb.echo-chamber", { { "decay", 1.2f }, { "mix", 20 } });
        // The piano. In the last scene it falls into the same runaway echo.
        const auto keys = m.keys (1, "synth.attack-and-air", { -8.8f, -0.2f, 1.6f }, { { "sound", 2 }, { "cutoff", 9 }, { "eq-low", 1 }, { "eq-high", 1.5f }, { "tone-balance", 18 }, { "velocity", 75 }, { "chorus", 1 }, { "reverb", 1 } });
        m.link (5, 1, 0, -3);
        m.song ("Verse", "Heavier Hand", { on (left), set (room, { { "mix", 28 } }), set (keys, { { "cutoff", 14 } }) }, "Meltdown", { on (spin), set (room, { { "decay", 3 }, { "mix", 34 } }), set (keys, { { "cutoff", 4 } }) });
        m.macro (1, amp, "volume", 2, 7); m.macro (2, spin, "treadle"); m.macro (3, room, "mix", 0, 55); m.pedal (spin, "treadle");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Nude", "Bass: soft, round line with room to breathe", 64, { -6.3f, 0.8f, 0.8f });
        m.plays (Plays::bass);
        m.tags ("radiohead radio head colin greenwood 라디오헤드 라디오 헤드 콜린 그린우드 in rainbows 인 레인보우스 인레인보우즈 2007 누드 bass 베이스 bass guitar fingerstyle 핑거 round soft 부드러운 slow ballad 발라드 reverse 리버스 00s");
        m.instrument();
        const auto comp = m.add (0, 0, "dynamics.opto-bass", { { "compress", 4 } });
        const auto amp = m.add (0, 1, "amp.flip-top-30", { { "volume", 3.6f }, { "bass", 5.5f }, { "treble", 3.5f } });
        m.add (0, 2, "cab.flip-b115");
        const auto back = m.spare (0, 4, "delay.rewind", { { "time", 900 }, { "feedback", 20 }, { "mix", 72 }, { "highcut", 5000 } });
        const auto hall = m.add (0, 6, "reverb.motion-hall", { { "decay", 2.4f }, { "mix", 15 }, { "lowcut", 220 } });
        m.song ("Soft Line", "High Answer", { set (amp, { { "treble", 6 } }), set (hall, { { "mix", 34 }, { "decay", 4 } }) },
                "Backward Intro", { on (back), set (hall, { { "mix", 38 }, { "decay", 4 } }) });
        m.macro (1, amp, "volume", 2, 6.5f); m.macro (2, hall, "mix", 0, 55); m.macro (3, comp, "compress");
        all.push_back (m.done());
    }
    {   // The echo is a second guitar of its own: no dry signal in it, on the other side.
        Make m (reg, g, "Weird Fishes / Arpeggi", "Arpeggios that lock into their own echo", 152, { -7.4f, -1.3f, 0 });
        m.tags ("radiohead radio head jonny greenwood ed o'brien 라디오헤드 라디오 헤드 in rainbows 인 레인보우스 인레인보우즈 2007 위어드 피시스 위어드 피쉬 아르페지 weird fishes arpeggi guitar electric 기타 arpeggio 아르페지오 picking 피킹 clean 클린 delay 딜레이 echo interlocking three guitars 00s");
        m.instrument (0, -0.4f);
        m.path (1, 0, 0.55f);
        m.path (2, -5);
        m.add (0, 0, "dynamics.ota-blend", { { "blend", 50 } });
        m.add (0, 1, "amp.two-era-20", { { "channel", 0 }, { "volume", 4 }, { "treble", 6.5f }, { "bass", 3.5f } });
        m.add (0, 2, "cab.delta-112k");
        m.add (0, 5, "reverb.near-air", { { "mix", 14 } });
        m.link (3, 0, 1);
        const auto second = m.add (1, 3, "utility.volume", { { "position", 45 } });
        const auto echo = m.add (1, 4, "delay.courtesy", { { "time", 270 }, { "feedback", 24 }, { "mix", 100 }, { "ducking", 0 }, { "width", 0 }, { "highcut", 7000 } });
        m.add (1, 5, "reverb.near-air", { { "mix", 20 } });
        m.link (3, 0, 2);
        const auto below = m.add (2, 3, "utility.volume", { { "position", 0 } });
        m.add (2, 4, "filter.slope-cut", { { "hpFreq", 90 }, { "lpFreq", 1100 } });
        m.add (2, 6, "reverb.deep-cavern", { { "decay", 9 }, { "mix", 85 }, { "tone", 3.5f } });
        m.song ("First Guitar", "Interlock", { set (second, { { "position", 100 } }), set (echo, { { "feedback", 42 } }) },
                "Down Below", { set (second, { { "position", 75 } }), set (below, { { "position", 100 } }) });
        m.macro (1, second, "position"); m.macro (2, echo, "feedback", 0, 75); m.macro (3, below, "position");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Reckoner", "Bright dry picking, strings slide in below", 104, { -5.9f, -1, -1.7f });
        m.tags ("radiohead radio head 라디오헤드 라디오 헤드 in rainbows 인 레인보우스 인레인보우즈 2007 레커너 레코너 guitar electric 기타 picking 피킹 bright clean 클린 dry treble single coil chorus 코러스 strings 스트링 00s keys synth 건반 신스");
        m.instrument();
        m.path (1, -1);
        const auto edge = m.add (0, 0, "drive.linen", { { "boost", 4 }, { "bright", 1 } });
        m.add (0, 1, "amp.top-boost-30", { { "volume", 4 }, { "treble", 7 }, { "bass", 3 }, { "cut", 2 } });
        m.add (0, 2, "cab.chapel-212");
        const auto sway = m.add (0, 4, "modulation.compact-chorus", { { "rate", 2.5f }, { "depth", 2.2f }, { "blend", 28 } });
        const auto sheet = m.add (0, 6, "reverb.bright-sheet", { { "time", 1.1f }, { "level", 20 } });
        m.link (0, 0, 1);
        const auto strings = m.add (1, 0, "utility.volume", { { "position", 0 } });
        m.add (1, 1, "pitch.pulse-strings", { { "attack", 900 }, { "frequency", 1900 }, { "chorus", 65 }, { "level", -5 } });
        m.add (1, 5, "reverb.motion-hall", { { "decay", 4 }, { "mix", 55 } });
        // The strings from the keys: a bowed ensemble in the hall of the ones that follow the guitar.
        const auto keys = m.keys (2, "synth.attack-and-air", { -11.7f, -2.7f, 1.2f }, { { "sound", 7 }, { "cutoff", -4 }, { "attack", 15 }, { "chorus-balance", -20 }, { "reverb", 1 }, { "velocity", 45 } });
        m.link (5, 2, 1);
        m.song ("Picked Line", "Strings", { set (strings, { { "position", 100 } }), set (keys, { { "cutoff", 4 } }) },
                "High and Far", { set (strings, { { "position", 55 } }), set (sway, { { "depth", 4.5f }, { "blend", 45 } }), set (sheet, { { "time", 4 }, { "level", 48 } }), set (keys, { { "attack", 40 }, { "release", 30 } }) });
        m.macro (1, edge, "boost", 0, 8); m.macro (2, strings, "position"); m.macro (3, sheet, "level", 0, 65);
        all.push_back (m.done());
    }
}

void macDeMarco (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Mac DeMarco";
    {   // A true vibrato, nothing dry beside it: the pitch itself is unsure.
        Make m (reg, g, "Dreaming", "Seasick little combo for lazy strumming", 96, { -5.1f, -1.7f, 0.6f });
        m.tags ("mac demarco macdemarco mac de marco 맥 드마르코 맥드마르코 맥 디마르코 드마르코 album 2 two 2012 드리밍 guitar electric 기타 strum slide lead 스트럼 vibrato 비브라토 wobble 워블 lo-fi lofi 로파이 jangle indie 인디 slacker bedroom pop spring reverb");
        m.instrument();
        const auto sway = m.add (0, 0, "modulation.pitch-vibrato", { { "rate", 3.2f }, { "depth", 4.8f } });
        const auto amp = m.add (0, 1, "amp.black-panel-12", { { "volume", 3.5f }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.studio-110");
        const auto slap = m.spare (0, 4, "delay.slide", { { "time", 125 }, { "sustain", 2 }, { "mix", 26 } });
        const auto tape = m.spare (0, 5, "texture.little-four-track", { { "wow", 65 }, { "flutter", 30 }, { "dropouts", 0 }, { "crinkle", 10 }, { "squeeze", 45 }, { "noise", 0 }, { "lowpass", 4200 } });
        const auto spring = m.add (0, 7, "reverb.combo-spring", { { "level", 42 }, { "time", 2.4f } });
        m.song ("Strum", "Slide Lead", { on (slap), set (sway, { { "depth", 7 } }) }, "Half Asleep", { on (tape), set (sway, { { "rate", 1.8f }, { "depth", 6.5f } }), set (spring, { { "level", 56 } }) });
        m.macro (1, sway, "depth"); m.macro (2, amp, "volume", 2, 6.5f); m.macro (3, spring, "level", 0, 65);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Ode to Viceroy", "Squashed twang with a lazy tremolo", 84, { -3.2f, 2.2f, -1.1f });
        m.tags ("mac demarco macdemarco mac de marco 맥 드마르코 맥드마르코 맥 디마르코 드마르코 album 2 two 2012 오드 투 바이스로이 guitar electric 기타 riff 리프 rhythm twang tremolo 트레몰로 vibrato 비브라토 catalogue amp vintage 빈티지 lo-fi lofi 로파이 indie 인디 slacker");
        m.instrument();
        const auto squash = m.add (0, 0, "dynamics.ota-squash", { { "sustain", 5.5f }, { "attack", 2 } });
        const auto finger = m.spare (0, 1, "modulation.studio-vibrato", { { "rate", 5.4f }, { "depth", 40 }, { "rise", 0.4f } });
        const auto amp = m.add (0, 2, "amp.catalogue-60", { { "volume", 4 }, { "bass", 4.5f }, { "treble", 6 } });
        m.add (0, 3, "cab.catalogue-212");
        const auto pulse = m.add (0, 5, "modulation.neon-tremolo", { { "speed", 3.6f }, { "intensity", 3 } });
        const auto tank = m.add (0, 7, "reverb.brown-tank", { { "dwell", 4 }, { "mixer", 3.4f }, { "decay", 2.4f } });
        m.song ("Lazy Riff", "Refrain", { set (pulse, { { "speed", 5 }, { "intensity", 9 } }), set (tank, { { "mixer", 4 } }) }, "Bent Lead", { on (finger), set (squash, { { "sustain", 7.5f } }), set (tank, { { "mixer", 5 } }) });
        m.macro (1, pulse, "intensity"); m.macro (2, amp, "volume", 2.5f, 7); m.macro (3, tank, "mixer", 0, 7);
        all.push_back (m.done());
    }
    {   // The vibrato of the amp itself: one speaker stays, the other sways.
        Make m (reg, g, "My Kind of Woman", "Slow arpeggio, one speaker swaying", 76, { -9.1f, 0.6f, 1 });
        m.tags ("mac demarco macdemarco mac de marco 맥 드마르코 맥드마르코 맥 디마르코 드마르코 album 2 two 2012 마이 카인드 오브 우먼 guitar electric 기타 arpeggio 아르페지오 ballad 발라드 love song 사랑 노래 chorus 코러스 vibrato 비브라토 slapback 슬랩백 clean 클린 indie 인디");
        m.instrument();
        const auto hold = m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 3.5f } });
        const auto amp = m.add (0, 1, "amp.transistor-chorus-120", { { "volume", 1.8f }, { "treble", 4.5f }, { "bass", 5.5f }, { "chorus", 0 }, { "chorusSpeed", 4 }, { "chorusDepth", 4.5f } });
        m.add (0, 2, "cab.solid-212");
        const auto disk = m.add (0, 4, "delay.oilcan", { { "time", 220 }, { "persist", 22 }, { "mix", 20 }, { "wobble", 35 } });
        const auto coil = m.add (0, 6, "reverb.loose-coil", { { "wet", 2.2f }, { "length", 4 } });
        m.song ("Arpeggio", "Refrain", { set (amp, { { "chorus", 2 }, { "chorusDepth", 6.5f } }), set (coil, { { "wet", 3 } }) }, "Lead Fill", { set (hold, { { "sustain", 6.5f } }), set (disk, { { "mix", 36 }, { "persist", 40 } }) });
        m.macro (1, amp, "chorusDepth"); m.macro (2, disk, "mix", 0, 50); m.macro (3, coil, "wet", 0, 6);
        all.push_back (m.done());
    }
    {   // No amp. The second guitar is the first one a little flat and a little late, on the other side.
        Make m (reg, g, "Salad Days", "Two slack strummers straight to tape", 98, { -3.9f, -2.5f, 0 });
        m.tags ("mac demarco macdemarco mac de marco 맥 드마르코 맥드마르코 맥 디마르코 드마르코 salad days 샐러드 데이즈 2014 guitar electric acoustic 기타 strum 스트럼 double tracked two guitars 더블링 tape 테이프 detune wobble lo-fi lofi 로파이 jangle no amp direct indie 인디");
        m.instrument (0, -0.45f);
        m.path (1, 0, 0.5f);
        const auto press = m.add (0, 0, "dynamics.ota-blend", { { "blend", 55 } });
        m.add (0, 1, "drive.larch", { { "pre", 3.5f }, { "step", 0 }, { "treble", 3 }, { "hi-pass-on", 1 }, { "hi-pass", 110 } });
        const auto deck = m.add (0, 2, "texture.twin-decks", { { "saturation", 45 }, { "blend", 15 }, { "lag", 12 }, { "wobble", 40 }, { "spread", 0 }, { "voice", 1 } });
        const auto slap = m.spare (0, 4, "delay.slide", { { "time", 140 }, { "sustain", 2 }, { "mix", 24 } });
        const auto room = m.add (0, 6, "reverb.warm-room", { { "time", 0.7f }, { "level", 18 } });
        m.link (3, 0, 1);
        const auto other = m.add (1, 3, "modulation.still-detune", { { "detune", -11 }, { "mix", 100 }, { "delay", 21 }, { "width", 0 } });
        const auto sway = m.add (1, 4, "modulation.tone-chorus", { { "rate", 2 }, { "depth", 3 }, { "mix", 30 } });
        m.add (1, 6, "reverb.warm-room", { { "time", 0.7f }, { "level", 18 } });
        m.song ("Two Strummers", "Refrain", { set (deck, { { "wobble", 80 }, { "blend", 40 } }), set (sway, { { "depth", 8 }, { "mix", 50 } }), set (room, { { "time", 1.2f }, { "level", 36 } }) }, "Lead on Top", { on (slap), set (press, { { "blend", 95 } }), set (room, { { "level", 30 } }), lift (sway, -5) });
        m.macro (1, deck, "wobble"); m.macro (2, other, "detune", -30, 0); m.macro (3, press, "blend");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Blue Boy", "Bass: short, soft notes on a warm cassette", 92, { -1.6f, 0.5f, 1.5f });
        m.plays (Plays::bass);
        m.tags ("mac demarco macdemarco mac de marco 맥 드마르코 맥드마르코 맥 디마르코 드마르코 salad days 샐러드 데이즈 2014 블루 보이 bass 베이스 bass guitar fingerstyle 핑거 muted 뮤트 short round 부드러운 cassette tape 테이프 lo-fi lofi 로파이 direct indie 인디");
        m.instrument();
        m.add (0, 0, "dynamics.shunt-jfet", { { "sustain", 5 } });
        const auto amp = m.add (0, 1, "amp.tube-mic-channel", { { "gain", 34 }, { "highcut", 4200 } });
        const auto tone = m.add (0, 2, "filter.eq-bass4", { { "low", 2 }, { "lowMid", -2 }, { "highMid", -1 }, { "high", -4 } });
        const auto deck = m.add (0, 3, "texture.twin-decks", { { "voice", 1 }, { "saturation", 48 }, { "blend", 100 }, { "lag", 3 }, { "wobble", 22 }, { "spread", 0 } });
        const auto wide = m.spare (0, 5, "filter.bass-chorus", { { "rate", 0.9f }, { "depth", 40 }, { "effect", 55 }, { "layout", 2 } });
        const auto air = m.add (0, 6, "reverb.near-air", { { "size", 0 }, { "mix", 9 }, { "lowcut", 200 } });
        m.song ("Short Line", "Refrain", { on (wide) }, "Fill", { set (tone, { { "highMid", 3 }, { "high", 2 } }), set (air, { { "mix", 16 } }) });
        m.macro (1, amp, "highcut", 1200, 9000); m.macro (2, deck, "wobble"); m.macro (3, tone, "lowMid", -8, 6);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Chamber of Reflection", "Keys: hollow synth chords in a slow swirl", 122, { -9.9f, -0.1f, 0 });
        m.tags ("chords mac demarco macdemarco mac de marco 맥 드마르코 맥드마르코 맥 디마르코 드마르코 salad days 샐러드 데이즈 2014 체임버 오브 리플렉션 챔버 synth synthesizer keyboard keys piano 신스 신디사이저 건반 키보드 chorus 코러스 pad stab 80s tape 테이프 lonely no amp");
        const auto keys = m.synth ("synth.dco-six", 3, { { "frequency", 1150 }, { "resonance", 2 }, { "envelope", 3.4f }, { "follow", 45 }, { "saw", 0 }, { "pulse", 1 }, { "pwm", 5.5f }, { "sub", 4 }, { "attack", 0.004f }, { "decay", 1.6f }, { "sustain", 6 }, { "release", 0.7f }, { "chorus", 0 } });
        m.add (0, 1, "filter.slope-cut", { { "hpFreq", 120 }, { "lpFreq", 5200 } });
        const auto stack = m.spare (0, 2, "pitch.twin-shift", { { "pitch1", 12 }, { "level1", 70 }, { "pitch2", -12 }, { "level2", 45 }, { "tone", 6000 } });
        const auto swirl = m.add (0, 3, "modulation.compact-chorus", { { "rate", 2.6f }, { "depth", 5.8f }, { "blend", 50 } });
        const auto tape = m.add (0, 5, "modulation.chewed-tape", { { "flutter", 32 }, { "feedback", 10 }, { "distortion", 18 }, { "dropouts", 0 }, { "highcut", 6500 }, { "mix", 75 } });
        const auto space = m.add (0, 7, "reverb.era-rack", { { "mode", 6 }, { "color", 1 }, { "decay", 3.4f }, { "mix", 37 } });
        m.song ("Chords", "High Stabs", { on (stack) }, "Drowned", { set (tape, { { "flutter", 58 } }), set (swirl, { { "depth", 8 } }), set (space, { { "decay", 8 }, { "mix", 60 } }) });
        m.macro (1, swirl, "depth"); m.macro (2, tape, "flutter"); m.macro (3, space, "mix", 0, 75); m.macro (4, keys, "frequency", 250, 5000);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "This Old Dog", "Close acoustic strum on worn tape", 100, { -7.8f, -2.4f, 2.5f });
        m.tags ("mac demarco macdemarco mac de marco 맥 드마르코 맥드마르코 맥 디마르코 드마르코 this old dog 디스 올드 독 2017 guitar acoustic electric 통기타 어쿠스틱 기타 strum fingers 스트럼 스트로크 tape 테이프 dry close bedroom lo-fi lofi 로파이 indie folk 인디 포크 no amp");
        m.instrument();
        const auto body = m.add (0, 0, "filter.guitar-recast", { { "type", 5 }, { "body", 58 }, { "high", 8 } });
        const auto press = m.add (0, 1, "dynamics.optical-leveler", { { "peakReduction", 2.2f } });
        const auto tape = m.add (0, 2, "modulation.tape-colour", { { "wow", 38 }, { "saturation", 60 }, { "speed", 1 }, { "highcut", 6000 } });
        const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 0 }, { "wet", -1 }, { "slop", 45 }, { "highcut", 7000 } });
        const auto slap = m.spare (0, 5, "delay.valveslide", { { "time", 115 }, { "repeats", 1.5f }, { "balance", 3 } });
        const auto room = m.add (0, 6, "reverb.small-space", { { "wet", 1.4f }, { "decay", 0.5f } });
        m.song ("One Guitar", "Double Track", { on (two) }, "Porch", { on (slap), set (press, { { "peakReduction", 4 } }) });
        m.macro (1, tape, "wow"); m.macro (2, body, "body"); m.macro (3, two, "wet", -30, 3); m.macro (4, room, "wet", 0, 5);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Still Beating", "Tiny amp, dull sparkle, a small tidy lead", 90, { -3, 0.5f, 1.3f });
        m.tags ("mac demarco macdemarco mac de marco 맥 드마르코 맥드마르코 맥 디마르코 드마르코 this old dog 디스 올드 독 2017 스틸 비팅 guitar electric 기타 lead rhythm 리드 clean 클린 chorus 코러스 vibrato 비브라토 small amp lo-fi lofi 로파이 soft rock indie 인디");
        m.instrument();
        const auto amp = m.add (0, 0, "amp.pocket-tweed", { { "volume", 4.2f } });
        m.add (0, 1, "cab.tweed-108");
        const auto wheel = m.add (0, 2, "texture.squeezed-cylinder", { { "blend", 42 }, { "speed", 0.8f }, { "depth", 38 }, { "tone", 6 }, { "squeeze", 60 } });
        const auto slap = m.spare (0, 4, "delay.nightbucket", { { "time", 190 }, { "regen", 20 }, { "mix", 30 } });
        const auto box = m.add (0, 6, "reverb.boxed-springs", { { "decay", 1.5f }, { "mix", 18 } });
        m.song ("Chords", "Refrain", { set (wheel, { { "blend", 58 }, { "depth", 60 } }), set (box, { { "mix", 24 } }) }, "Small Lead", { on (slap), set (amp, { { "volume", 5.8f } }), set (wheel, { { "blend", 30 } }) });
        m.macro (1, wheel, "blend"); m.macro (2, amp, "volume", 2.5f, 8); m.macro (3, box, "mix", 0, 50);
        all.push_back (m.done());
    }
    {   // Mono, narrow and soft where Chamber of Reflection is wide and glassy.
        Make m (reg, g, "On the Level", "Keys: soft synth through a trembling spring", 98, { 0.2f, -0.2f, -5.3f });
        m.tags ("chords mac demarco macdemarco mac de marco 맥 드마르코 맥드마르코 맥 디마르코 드마르코 this old dog 디스 올드 독 2017 온 더 레벨 synth synthesizer keyboard keys 신스 신디사이저 건반 키보드 lead soft vibrato 비브라토 tremolo 트레몰로 spring 스프링 mellow 부드러운 no amp");
        const auto keys = m.synth ("synth.five-voice", -1, { { "cutoff", 520 }, { "resonance", 1 }, { "env-amount", 3 }, { "shape-a", 1 }, { "width-a", 50 }, { "shape-b", 1 }, { "fine-b", 4 }, { "mix-a", 5 }, { "mix-b", 9 }, { "filter-decay", 1.2f }, { "filter-sustain", 3 }, { "amp-attack", 0.02f }, { "amp-decay", 1.6f }, { "amp-sustain", 7 }, { "amp-release", 0.35f }, { "spread", 0 } });
        m.add (0, 1, "drive.cassia", { { "gain-1", 6 }, { "gain-2", 5.5f }, { "treble", 3.5f }, { "bass", 6 } });
        const auto under = m.spare (0, 2, "pitch.stair-sub", { { "oct1", 6 }, { "oct2", 0 }, { "direct", 8 } });
        const auto wave = m.add (0, 3, "modulation.studio-vibrato", { { "rate", 4.4f }, { "depth", 14 }, { "colour", 30 } });
        const auto pulse = m.add (0, 4, "modulation.valve-bias-tremolo", { { "speed", 4 }, { "intensity", 4 } });
        m.add (0, 6, "delay.reel", { { "time", 115 }, { "feedback", 12 }, { "mix", 18 }, { "mode", 0 } });
        const auto drip = m.add (0, 7, "reverb.drip-tank", { { "mix", 23 }, { "dwell", 35 }, { "drip", 35 } });
        m.song ("Soft Keys", "Lead Keys", { on (under), set (wave, { { "depth", 26 } }), set (pulse, { { "intensity", 2 } }) }, "Wobble Out", { set (wave, { { "rate", 2.2f }, { "depth", 60 } }), set (drip, { { "mix", 48 }, { "dwell", 60 } }) });
        m.macro (1, wave, "depth"); m.macro (2, pulse, "intensity"); m.macro (3, drip, "mix", 0, 65); m.macro (4, keys, "cutoff", 150, 3000);
        all.push_back (m.done());
    }
}

void kingKrule (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "King Krule";
    {
        Make m (reg, g, "Easy Easy", "One guitar, hit hard, nothing to hide behind", 78, { -11, -2.4f, -3.7f });
        m.tags ("king krule kingkrule archy marshall zoo kid 킹 크룰 킹크룰 아치 마샬 6 feet beneath the moon six feet beneath the moon 식스 피트 비니스 더 문 2013 이지 이지 guitar electric 기타 strum 스트럼 solo guitar edge break up crunch 크런치 dry raw 드라이 punk jazz indie 인디");
        m.instrument();
        const auto top = m.spare (0, 0, "drive.heather", { { "boost", 3 } });
        const auto amp = m.add (0, 1, "amp.pentode-15", { { "volume", 4.7f }, { "cut", 2 }, { "brill", 1 } });
        m.add (0, 2, "cab.chapel-112");
        const auto slap = m.spare (0, 4, "delay.valveslide", { { "time", 130 }, { "repeats", 2 }, { "balance", 4 } });
        const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.5f }, { "level", 19 } });
        m.song ("Alone", "Shout", { on (top) }, "Empty Street", { on (slap), set (amp, { { "volume", 4.2f } }), set (room, { { "time", 1.6f }, { "level", 38 } }) });
        m.macro (1, amp, "volume", 2.5f, 8.5f); m.macro (2, amp, "cut"); m.macro (3, room, "level", 0, 55);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Baby Blue", "Dark, lush chords that hang in the room", 72, { -6.1f, 1.9f, -1.1f });
        m.tags ("king krule kingkrule archy marshall zoo kid 킹 크룰 킹크룰 아치 마샬 6 feet beneath the moon six feet beneath the moon 식스 피트 비니스 더 문 2013 베이비 블루 guitar electric 기타 jazz chords 재즈 코드 dark 어두운 clean 클린 chorus 코러스 dimension ballad 발라드 reverb indie 인디");
        m.instrument();
        const auto amp = m.add (0, 0, "amp.black-panel-85", { { "volume", 3.4f }, { "treble", 3.5f }, { "middle", 4.5f }, { "bass", 6 } });
        m.add (0, 1, "cab.stage-212k", { { "mic", 11 } });
        const auto still = m.add (0, 2, "modulation.still-water-chorus", { { "sw1", 0 }, { "sw2", 1 }, { "mix", 42 } });
        const auto felt = m.spare (0, 4, "delay.felt", { { "time", 620 }, { "feedback", 38 }, { "mix", 34 }, { "softness", 85 } });
        const auto space = m.add (0, 6, "reverb.big-space", { { "decay", 4 }, { "mix", 22 }, { "tone", 3 } });
        m.song ("Dark Chords", "Refrain", { set (still, { { "sw3", 1 }, { "mix", 55 } }), set (amp, { { "treble", 5.5f } }) }, "Blue Haze", { on (felt), set (space, { { "decay", 9 }, { "mix", 44 } }) });
        m.macro (1, amp, "treble"); m.macro (2, still, "mix"); m.macro (3, space, "mix", 0, 65);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Out Getting Ribs", "Ringing open strings, close and trebly", 112, { -7.4f, 1.1f, 1.1f });
        m.tags ("king krule kingkrule archy marshall zoo kid 킹 크룰 킹크룰 아치 마샬 6 feet beneath the moon six feet beneath the moon 식스 피트 비니스 더 문 2013 아웃 게팅 립스 guitar electric 기타 solo guitar riff 리프 open strings picking 피킹 bright treble clean 클린 spring 스프링 indie 인디");
        m.instrument();
        const auto pin = m.add (0, 0, "dynamics.fet-limiter", { { "input", 5.5f }, { "attack", 3 }, { "release", 7 }, { "mix", 45 } });
        const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 4.8f }, { "treble", 7 }, { "middle", 7 }, { "bass", 3 }, { "bright", 1 } });
        m.add (0, 2, "cab.broad-410");
        const auto tank = m.add (0, 5, "reverb.brown-tank", { { "dwell", 5 }, { "mixer", 1.8f }, { "decay", 2.4f } });
        m.song ("Close", "Full Strum", { set (amp, { { "volume", 6 } }), set (tank, { { "mixer", 2.6f } }) }, "Ringing Out", { set (pin, { { "mix", 80 } }), set (tank, { { "dwell", 7.5f }, { "mixer", 5.5f }, { "decay", 3.8f } }) });
        m.macro (1, amp, "volume", 3, 8); m.macro (2, pin, "mix"); m.macro (3, tank, "mixer", 0, 8);
        all.push_back (m.done());
    }
    {   // Wet and chopped, then dry and torn: the space goes when the fuzz comes.
        Make m (reg, g, "Dum Surfer", "Dripping stabs, then a torn dry lead", 136, { -8.1f, 4.2f, 1.6f });
        m.tags ("king krule kingkrule archy marshall 킹 크룰 킹크룰 아치 마샬 the ooz 더 우즈 디 우즈 2017 덤 서퍼 guitar electric 기타 surf 서프 stab lead 리드 fuzz 퍼즈 ring modulator tremolo 트레몰로 spring 스프링 dry rough post punk 포스트 펑크 jazz");
        m.instrument();
        const auto fuzz = m.spare (0, 0, "fuzz.reed", { { "attack", 7 }, { "starve", 8 } });
        const auto ring = m.spare (0, 1, "modulation.tracking-ring", { { "freq", 42 }, { "effect", 55 }, { "direct", 75 } });
        const auto amp = m.add (0, 2, "amp.london-50-early", { { "volumeb", 6.2f }, { "treble", 6.5f }, { "middle", 5.5f }, { "bass", 3 } });
        m.add (0, 3, "cab.weave-412e");
        const auto chop = m.add (0, 4, "modulation.square-tremolo", { { "rate", 6.5f }, { "wave", 5 }, { "depth", 6 } });
        const auto drip = m.add (0, 6, "reverb.drip-tank", { { "mix", 30 }, { "dwell", 62 }, { "drip", 72 } });
        m.song ("Surf Stab", "Torn Lead", { on (fuzz), off (chop), set (drip, { { "mix", 9 } }) }, "Wreck", { on (fuzz), on (ring), set (drip, { { "mix", 34 } }) });
        m.macro (1, fuzz, "attack", 3, 10); m.macro (2, chop, "depth"); m.macro (3, drip, "mix", 0, 60); m.macro (4, amp, "volumeb", 4, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Czech One", "Keys: dim piano, one echo far away", 84, { -0.3f, -1, -3.4f });
        m.tags ("chords king krule kingkrule archy marshall 킹 크룰 킹크룰 아치 마샬 the ooz 더 우즈 디 우즈 2017 체크 원 electric piano keyboard keys synth 건반 키보드 일렉 피아노 신스 dark 어두운 ballad 발라드 echo 에코 delay 딜레이 night jazz vinyl lo-fi lofi 로파이 no amp");
        const auto keys = m.synth ("synth.attack-and-air", -4, { { "sound", 2 }, { "velocity", 80 }, { "cutoff", -6 }, { "chorus", 1 }, { "reverb", 1 } });
        m.add (0, 1, "dynamics.vari-mu", { { "threshold", 4 }, { "output", 5 } });
        const auto under = m.spare (0, 2, "pitch.stair-sub", { { "oct1", 7 }, { "oct2", 0 }, { "direct", 7 } });
        const auto dim = m.add (0, 3, "filter.slope-cut", { { "hpFreq", 60 }, { "lpFreq", 3000 }, { "lpSlope", 1 } });
        const auto dust = m.spare (0, 4, "texture.dusty-groove", { { "speed", 0.6f }, { "flutter", 45 }, { "hiss", 5 }, { "crackle", 0 }, { "color", 2 }, { "blend", 80 } });
        const auto echo = m.add (0, 6, "delay.dusk", { { "time", 420 }, { "intensity", 4 }, { "mix", 17 }, { "treble", -3 }, { "moddepth", 15 }, { "noise", 0 } });
        const auto room = m.add (0, 7, "reverb.deep-room", { { "mode", 5 }, { "decay", 2.4f }, { "mix", 22 } });
        m.song ("Dim Piano", "Low Synth", { on (under), set (dim, { { "lpFreq", 1700 } }) }, "Far Away", { on (dust), set (echo, { { "mix", 42 }, { "intensity", 6 } }), set (room, { { "mix", 44 }, { "decay", 5 } }) });
        m.macro (1, dim, "lpFreq", 800, 8000); m.macro (2, echo, "mix", 0, 55); m.macro (3, room, "mix", 0, 65); m.macro (4, keys, "tone-balance", -40, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "The Ooz", "Bass: low, slow notes that sag and sink", 66, { -3, 1.1f, 1.5f });
        m.plays (Plays::bass);
        m.tags ("king krule kingkrule archy marshall 킹 크룰 킹크룰 아치 마샬 the ooz 더 우즈 디 우즈 2017 bass 베이스 bass guitar low slow dark 어두운 저음 sinking detune wobble 워블 underwater dub 덥 jazz fingerstyle 핑거");
        m.instrument();
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 6 } });
        m.add (0, 1, "amp.silver-panel-bass", { { "channel", 0 }, { "volume", 4.5f }, { "bass", 6 }, { "treble", 3 }, { "deep", 1 } });
        m.add (0, 2, "cab.dome-b215");
        const auto sag = m.add (0, 3, "modulation.studio-vibrato", { { "rate", 0.7f }, { "depth", 12 }, { "wave", 0 }, { "colour", 0 } });
        const auto water = m.add (0, 4, "filter.slope-cut", { { "hpFreq", 35 }, { "lpFreq", 2600 } });
        const auto cave = m.add (0, 6, "reverb.deep-room", { { "mode", 6 }, { "decay", 1.8f }, { "mix", 14 }, { "lowcut", 180 } });
        m.song ("Low", "Sinking", { set (sag, { { "rate", 0.45f }, { "depth", 60 } }) }, "Under Water", { set (water, { { "lpFreq", 520 } }), set (sag, { { "depth", 26 } }), set (cave, { { "mix", 46 }, { "decay", 5 } }) });
        m.macro (1, sag, "depth", 0, 70); m.macro (2, water, "lpFreq", 300, 6000); m.macro (3, cave, "mix", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Seaforth", "Gentle chords on a slow, wide wave", 88, { -8.1f, 0, -0.4f });
        m.tags ("king krule kingkrule archy marshall 킹 크룰 킹크룰 아치 마샬 space heavy 스페이스 헤비 2023 시포스 시포드 guitar electric 기타 chords 코드 strum clean 클린 slow phase vibe 페이저 바이브 stereo wide 넓은 calm sea wave ambient indie 인디");
        m.instrument();
        const auto amp = m.add (0, 0, "amp.modern-tweed-15", { { "volumeb", 4 }, { "tone", 5.5f } });
        m.add (0, 1, "cab.ranch-112");
        const auto wave = m.add (0, 2, "modulation.lamplight-vibe", { { "speed", 1.1f }, { "intensity", 6.2f }, { "spread", 90 } });
        const auto murk = m.spare (0, 4, "delay.murk", { { "time", 460 }, { "feedback", 52 }, { "mix", 38 }, { "tone", -30 } });
        const auto hall = m.add (0, 6, "reverb.swirl-hall", { { "time", 3 }, { "level", 30 }, { "modrate", 0.3f } });
        m.song ("Slow Wave", "Refrain", { set (wave, { { "speed", 3 }, { "intensity", 9 } }), set (hall, { { "level", 44 } }) }, "Drift", { on (murk), set (wave, { { "speed", 0.5f } }), set (hall, { { "time", 6 }, { "level", 50 } }) });
        m.macro (1, wave, "speed", 0, 5); m.macro (2, hall, "level", 0, 70); m.macro (3, amp, "volumeb", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Pink Shell", "Sagging, crowded mids for barked riffs", 144, { -8.1f, -2.8f, 4.9f });
        m.tags ("king krule kingkrule archy marshall 킹 크룰 킹크룰 아치 마샬 space heavy 스페이스 헤비 2023 핑크 셸 핑크 쉘 guitar electric 기타 riff 리프 saturated overdrive 오버드라이브 mids 중역 sag tweed dry punk 펑크 post punk 포스트 펑크 no wave rough");
        m.instrument();
        const auto razor = m.add (0, 0, "drive.sedge", { { "drive", 5 }, { "sag", 6 } });
        const auto amp = m.add (0, 1, "amp.wide-tweed", { { "volumeb", 6 }, { "tone", 5.5f } });
        m.add (0, 2, "cab.tweed-112");
        const auto pipe = m.spare (0, 4, "filter.parked", { { "frequency", 5 }, { "q", 3.5f }, { "gain", 1.5f }, { "filter", 1 }, { "mix", 75 } });
        const auto two = m.spare (0, 5, "modulation.take-doubler", { { "voices", 0 }, { "wet", 0 }, { "slop", 60 } });
        const auto room = m.add (0, 6, "reverb.motion-room", { { "decay", 0.6f }, { "mix", 12 } });
        m.song ("Mutter", "Bark", { set (razor, { { "drive", 8.5f } }), set (amp, { { "volumeb", 7.5f } }), on (two) }, "Through a Pipe", { set (razor, { { "drive", 9 } }), on (pipe), set (room, { { "mix", 24 } }) });
        m.macro (1, razor, "drive"); m.macro (2, amp, "volumeb", 3.5f, 9); m.macro (3, pipe, "frequency", 3, 7); m.pedal (pipe, "frequency");
        all.push_back (m.done());
    }
    {   // Echo and reverb both step back while you play; the sound is in what you leave out.
        Make m (reg, g, "If Only It Was Warmth", "Plain while you play, a glow when you stop", 70, { -4.8f, 2.8f, -6.7f });
        m.tags ("king krule kingkrule archy marshall 킹 크룰 킹크룰 아치 마샬 space heavy 스페이스 헤비 2023 이프 온리 잇 워즈 웜스 guitar electric 기타 chords 코드 slow quiet 조용한 clean 클린 ambient 앰비언트 ducking 더킹 bloom swell 스웰 tail 잔향 space 공간 reverb");
        m.instrument();
        const auto swell = m.spare (0, 0, "dynamics.auto-swell", { { "attack", 450 } });
        const auto amp = m.add (0, 1, "amp.velvet-low-gain", { { "gain", 4 }, { "master", 5 }, { "treble", 4.5f }, { "bass", 5.5f } });
        m.add (0, 2, "cab.cream-112");
        const auto echo = m.add (0, 4, "delay.courtesy", { { "time", 640 }, { "feedback", 42 }, { "mix", 34 }, { "ducking", 18 }, { "release", 900 }, { "highcut", 3500 } });
        const auto glow = m.add (0, 6, "reverb.slow-bloom", { { "decay", 4 }, { "rise", 1 }, { "ducking", 55 }, { "mix", 35 }, { "damping", 3000 } });
        m.song ("Near", "What Remains", { set (glow, { { "decay", 9 }, { "ducking", 80 }, { "mix", 55 } }) }, "No Attack", { on (swell), set (echo, { { "ducking", 0 } }), set (glow, { { "decay", 8 }, { "ducking", 0 }, { "mix", 58 } }) });
        m.macro (1, glow, "mix", 0, 75); m.macro (2, glow, "decay", 1, 14); m.macro (3, amp, "gain", 2, 7);
        all.push_back (m.done());
    }
}

void johnMayer (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "John Mayer";
    {   // The electric leads here; the acoustic is the shaker beside it.
        Make m (reg, g, "No Such Thing", "Snappy electric comping beside an acoustic", 122, { -5.2f, -2.1f, 1.1f });
        m.tags ("john mayer johnmayer 존 메이어 존메이어 room for squares 룸 포 스퀘어스 2001 노 서치 띵 노 서치 씽 guitar electric acoustic 기타 통기타 어쿠스틱 rhythm comping 컴핑 chords 코드 snappy clean 클린 compressor 컴프레서 two guitars pop rock 팝");
        m.instrument (0, 0.35f);
        m.path (1, -3, -0.5f);
        const auto press = m.add (0, 0, "dynamics.ota-blend", { { "blend", 82 }, { "speed", 2 } });
        const auto push = m.spare (0, 1, "drive.juniper", { { "drive", 3.5f }, { "tone", 5 }, { "mode", 1 } });
        m.add (0, 2, "amp.black-panel-22", { { "volume", 3.7f }, { "treble", 6 }, { "bass", 3.5f } });
        m.add (0, 3, "cab.delta-112k");
        const auto echo = m.spare (0, 5, "delay.dusk", { { "time", 290 }, { "intensity", 3 }, { "mix", 24 }, { "noise", 0 } });
        const auto room = m.add (0, 6, "reverb.warm-room", { { "time", 0.6f }, { "level", 20 } });
        m.link (0, 0, 1);
        m.add (1, 0, "filter.acoustic-recast", { { "body", 40 }, { "high", 14 } });
        m.add (1, 1, "filter.eq-param3", { { "lowCut", 160 }, { "midGain", -3 }, { "midFreq", 500 } });
        const auto box = m.add (1, 5, "utility.volume", { { "position", 70 } });
        m.song ("Verse Comping", "Refrain", { on (push), set (box, { { "position", 100 } }), set (room, { { "level", 28 } }) }, "Bridge Lead", { on (push, { { "drive", 5.5f } }), on (echo), set (box, { { "position", 45 } }) });
        m.macro (1, press, "blend"); m.macro (2, box, "position"); m.macro (3, push, "drive");
        all.push_back (m.done());
    }
    {   // For an acoustic with a pickup. The slap on the body has to stay as loud as the strings.
        Make m (reg, g, "Why Georgia", "Acoustic pickup: tapped, crisp, full", 98, { -3.2f, -0.1f, 0.4f });
        m.tags ("john mayer johnmayer 존 메이어 존메이어 room for squares 룸 포 스퀘어스 2001 와이 조지아 guitar acoustic 통기타 어쿠스틱 기타 piezo pickup 피에조 픽업 percussive slap 퍼커시브 슬랩 thumb fingerstyle 핑거스타일 strum 스트럼 crisp clean 클린 no amp");
        m.instrument();
        const auto body = m.add (0, 0, "filter.acoustic-mic", { { "type", 2 }, { "presence", 10 }, { "bass", 14 } });
        const auto tap = m.add (0, 1, "filter.attack-enhancer", { { "sens", 60 }, { "low", 35 }, { "high", 55 } });
        m.add (0, 2, "dynamics.fet-limiter", { { "input", 4.5f }, { "attack", 2 }, { "release", 7 }, { "mix", 60 } });
        m.add (0, 3, "filter.eq-param3", { { "lowCut", 70 }, { "midGain", -3 }, { "midFreq", 900 }, { "highGain", 2 }, { "highFreq", 6500 } });
        const auto sheen = m.add (0, 4, "modulation.sweet-chorus", { { "rate", 0.5f }, { "depth", 12 }, { "effect", 25 }, { "lowcut", 250 } });
        const auto two = m.spare (0, 5, "delay.doubler", { { "time1", 6 }, { "time", 28 }, { "wow1", 0 }, { "wow2", 12 }, { "sat1", 0 }, { "sat2", 8 } });
        const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.6f }, { "level", 16 } });
        m.song ("Pick and Tap", "Refrain", { set (sheen, { { "depth", 30 }, { "effect", 60 } }), set (room, { { "level", 26 } }) }, "Wide Strum", { on (two), set (room, { { "level", 30 }, { "time", 1.1f } }) });
        m.macro (1, tap, "high"); m.macro (2, body, "bass"); m.macro (3, room, "level", 0, 50);
        all.push_back (m.done());
    }
    {   // Below 190 Hz the thumb has a chain of its own and does the work of a bass player.
        Make m (reg, g, "Neon", "Acoustic pickup: thumb and fingers apart", 120, { -9.1f, 5, 0.7f });
        m.tags ("john mayer johnmayer 존 메이어 존메이어 room for squares 룸 포 스퀘어스 2001 네온 guitar acoustic 통기타 어쿠스틱 기타 piezo pickup 피에조 픽업 thumb slap 썸 슬랩 엄지 fingerstyle 핑거스타일 percussive drop c low string trio any given thursday solo guitar no amp");
        m.instrument();
        m.path (1, 0, 0.12f);
        m.add (0, 0, "filter.body-blend", { { "type", 0 }, { "resonance", 38 } });
        m.split (1, 0, 1, 190);
        const auto thumb = m.add (0, 1, "dynamics.fet-limiter", { { "input", 6.5f }, { "attack", 2 }, { "release", 6 } });
        const auto weight = m.add (0, 2, "drive.velvet", { { "bass", 3 }, { "treble", 4 }, { "volume", 6 } });
        const auto nails = m.add (1, 1, "dynamics.ota-blend", { { "blend", 65 }, { "speed", 3 } });
        const auto air = m.add (1, 2, "filter.eq-twinshelf", { { "lowGain", -4 }, { "lowFreq", 350 }, { "highGain", 8 }, { "highFreq", 3500 } });
        const auto echo = m.spare (1, 4, "delay.clear", { { "time", 250 }, { "feedback", 18 }, { "mix", 20 }, { "highcut", 6000 } });
        const auto room = m.add (1, 6, "reverb.near-air", { { "size", 1 }, { "mix", 16 } });
        m.song ("Thumb and Fingers", "With a Band", { lift (weight, -6), set (air, { { "lowGain", -9 }, { "highGain", 11 } }) }, "Fast Run", { set (nails, { { "blend", 100 } }), on (echo), set (room, { { "mix", 26 } }) });
        m.macro (1, weight, "volume", 3, 8); m.macro (2, air, "highGain", -3, 13); m.macro (3, room, "mix", 0, 45); m.macro (4, thumb, "input", 3, 8);
        all.push_back (m.done());
    }
    {   // No compressor and hardly an effect: how hard you pick is the only control.
        Make m (reg, g, "Gravity", "Slow blues on the edge, all in the hands", 62, { -2.4f, 1.2f, 2.2f });
        m.tags ("john mayer johnmayer john mayer trio 존 메이어 존메이어 continuum 컨티뉴엄 2006 try! 그래비티 guitar electric 기타 lead 리드 slow blues 슬로우 블루스 블루스 edge of breakup touch dynamics 터치 다이내믹 solo 솔로 soul ballad 발라드 strat 스트랫");
        m.instrument();
        const auto sing = m.spare (0, 0, "drive.willow", { { "gain", 5 }, { "tone", 5.5f }, { "voice", 5 } });
        const auto amp = m.add (0, 1, "amp.wide-open-100", { { "gain", 5.4f }, { "master", 5 }, { "treble", 5 }, { "middle", 6 }, { "bass", 4.5f }, { "rect", 0 } });
        m.add (0, 2, "cab.compact-112");
        const auto echo = m.spare (0, 4, "delay.longbucket", { { "time", 480 }, { "feedback", 3.5f }, { "blend", 2.5f }, { "mod", 1.5f } });
        const auto plate = m.add (0, 6, "reverb.motion-plate", { { "decay", 2.2f }, { "mix", 20 } });
        m.song ("Held Back", "Lean In", { set (amp, { { "gain", 8.2f }, { "middle", 7 } }) }, "Last Solo", { on (sing), on (echo), set (plate, { { "mix", 28 }, { "decay", 3 } }) });
        m.macro (1, amp, "gain", 3, 8.5f); m.macro (2, sing, "gain"); m.macro (3, plate, "mix", 0, 50);
        all.push_back (m.done());
    }
    {   // The riff repeats all through the song, so it is doubled left and right and kept small.
        Make m (reg, g, "Belief", "Small muted riff on both sides, mid lead", 102, { -6.9f, -0.6f, -0.7f });
        m.tags ("john mayer johnmayer 존 메이어 존메이어 continuum 컨티뉴엄 2006 빌리프 guitar electric 기타 riff 리프 muted palm mute 뮤트 ostinato fingers clean 클린 doubled 더블링 lead 리드 mid 중역 overdrive 오버드라이브 solo 솔로 funk pop 팝");
        m.instrument();
        const auto snap = m.add (0, 0, "dynamics.shunt-jfet", { { "sustain", 6 }, { "attack", 4 } });
        const auto push = m.spare (0, 1, "drive.moss", { { "drive", 5 }, { "tone", 5.5f } });
        const auto amp = m.add (0, 2, "amp.compact-british-25", { { "gain", 4.2f }, { "master", 4 }, { "middle", 6 }, { "bass", 4 }, { "voice", 1 } });
        m.add (0, 3, "cab.cast-112");
        const auto two = m.add (0, 5, "delay.doubler", { { "time1", 4 }, { "time", 27 }, { "wow1", 4 }, { "wow2", 18 }, { "sat1", 5 }, { "sat2", 15 } });
        const auto sun = m.spare (0, 6, "pitch.octave-halo", { { "lower", 0 }, { "upper", 60 }, { "unison", 40 } });
        const auto room = m.add (0, 7, "reverb.echo-chamber", { { "decay", 0.9f }, { "mix", 16 } });
        m.song ("Muted Riff", "Layers", { on (sun), set (room, { { "mix", 22 } }) }, "Mid Lead", { on (push), off (two), set (amp, { { "gain", 5.5f }, { "middle", 7.5f } }), set (room, { { "decay", 2 }, { "mix", 26 } }) });
        m.macro (1, amp, "middle"); m.macro (2, amp, "gain", 2.5f, 8); m.macro (3, room, "mix", 0, 45); m.macro (4, snap, "sustain");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Slow Dancing in a Burning Room", "Clean and close; dig in and it just gives way", 68, { -5.8f, -1.3f, 1.6f });
        m.tags ("john mayer johnmayer 존 메이어 존메이어 continuum 컨티뉴엄 2006 슬로우 댄싱 인 어 버닝 룸 슬로 댄싱 guitar electric 기타 lead fills 리드 필인 double stops 더블스탑 chord melody blues 블루스 echo 에코 delay 딜레이 overdrive 오버드라이브 solo 솔로 ballad 발라드 strat 스트랫");
        m.instrument();
        const auto warm = m.spare (0, 0, "drive.halyard", { { "gain", 1.2f }, { "volume", 4 } });
        const auto lead = m.spare (0, 1, "drive.amber", { { "gain", 4 }, { "treble", 5 }, { "level", 3 } });
        const auto amp = m.add (0, 3, "amp.black-panel-85", { { "volume", 4.8f }, { "treble", 5 }, { "middle", 6.5f }, { "bass", 4 } });
        m.add (0, 4, "cab.lead-112");
        const auto two = m.spare (0, 5, "modulation.take-doubler", { { "voices", 0 }, { "wet", -1 }, { "slop", 40 }, { "timing", 22 } });
        const auto echo = m.add (0, 6, "delay.slide", { { "time", 305 }, { "sustain", 2.2f }, { "mix", 11 } });
        const auto plate = m.add (0, 7, "reverb.studio-plate", { { "decay", 1.8f }, { "mix", 17 } });
        m.song ("Opening Fills", "Two Guitars", { on (two), on (warm), set (plate, { { "mix", 20 } }) }, "Burning Lead", { on (lead), set (echo, { { "mix", 24 }, { "sustain", 3.6f } }) });
        m.macro (1, amp, "volume", 3, 9); m.macro (2, echo, "mix", 0, 45); m.macro (3, plate, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Heartbreak Warfare", "Echoed picking over a bed that swells", 98, { -11.3f, -0.2f, -0.3f });
        m.tags ("john mayer johnmayer 존 메이어 존메이어 battle studies 배틀 스터디즈 2009 하트브레이크 워페어 guitar electric 기타 picking 피킹 delay 딜레이 echo volume swell 볼륨 스웰 chorus 코러스 wide stadium lead 리드 pop rock 팝 ambient 앰비언트");
        m.instrument();
        m.path (1, -4);
        const auto fire = m.spare (0, 0, "drive.lantern", { { "drive", 4.5f }, { "high", 5.5f } });
        m.add (0, 1, "amp.class-a-30", { { "volumeb", 4.2f }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.mixed-212");
        const auto sway = m.add (0, 4, "modulation.studio-chorus", { { "rate", 0.45f }, { "depth", 40 }, { "effect", 45 } });
        const auto echo = m.add (0, 5, "delay.rack83", { { "time", 460 }, { "feedback", 34 }, { "mix", 30 }, { "moddepth", 20 } });
        const auto hall = m.add (0, 6, "reverb.motion-hall", { { "decay", 3 }, { "mix", 26 } });
        m.link (3, 0, 1);
        const auto bed = m.add (1, 3, "utility.volume", { { "position", 35 } });
        m.add (1, 4, "dynamics.auto-swell", { { "attack", 700 }, { "threshold", -50 } });
        m.add (1, 6, "reverb.halo", { { "decay", 6 }, { "mix", 70 }, { "intensity", 40 } });
        m.song ("Echo Picking", "Swelling Bed", { set (bed, { { "position", 100 } }), set (sway, { { "depth", 60 } }) }, "Wide Lead", { on (fire), set (bed, { { "position", 60 } }), set (echo, { { "mix", 38 }, { "feedback", 42 } }), set (hall, { { "mix", 32 } }) });
        m.macro (1, echo, "mix", 0, 50); m.macro (2, bed, "position"); m.macro (3, fire, "drive", 0, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Who Says", "Acoustic pickup: dry, near, every finger", 104, { -6.7f, 1, 6.3f });
        m.tags ("john mayer johnmayer 존 메이어 존메이어 battle studies 배틀 스터디즈 2009 후 세이즈 guitar acoustic 통기타 어쿠스틱 기타 piezo pickup 피에조 픽업 fingerpicking fingerstyle 핑거스타일 핑거 피킹 dry close 가까운 folk country 포크 컨트리 intimate no amp");
        m.instrument();
        m.add (0, 0, "filter.acoustic-mic", { { "type", 0 }, { "middle", 6 }, { "middleFreq", 1600 }, { "bass", -6 } });
        const auto press = m.add (0, 1, "dynamics.optical-leveler", { { "peakReduction", 2.6f } });
        const auto tone = m.add (0, 2, "filter.eq-param3", { { "lowCut", 85 }, { "midGain", -2.5f }, { "midFreq", 300 }, { "highGain", 5 }, { "highFreq", 5000 } });
        const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 0 }, { "wet", -4 }, { "slop", 30 }, { "timing", 26 } });
        const auto air = m.add (0, 6, "reverb.near-air", { { "size", 0 }, { "mix", 10 } });
        m.song ("Fingers", "Second Guitar", { on (two) }, "Whole Hand", { set (press, { { "peakReduction", 5 } }), set (tone, { { "midGain", -5 } }), set (air, { { "size", 2 }, { "mix", 26 } }) });
        m.macro (1, tone, "highGain", -6, 8); m.macro (2, press, "peakReduction", 1, 5); m.macro (3, air, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Assassin", "Clear pulsing notes, then a night-time lead", 106, { -10.9f, -1.7f, 0.3f });
        m.tags ("john mayer johnmayer 존 메이어 존메이어 battle studies 배틀 스터디즈 2009 어쌔신 어새신 guitar electric 기타 pulse 펄스 tremolo 트레몰로 staccato clean 클린 reverb 리버브 groove dark 어두운 lead 리드 overdrive 오버드라이브 solo 솔로 pop rock");
        m.instrument();
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 5 }, { "attack", 2 } });
        const auto grit = m.spare (0, 1, "drive.dune", { { "drive", 4.5f }, { "spectrum", 5.5f } });
        m.add (0, 2, "amp.glass-clean", { { "gain", 4.6f }, { "master", 5 }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (0, 3, "cab.tuned-212");
        const auto pulse = m.add (0, 4, "modulation.square-tremolo", { { "note", k8 }, { "wave", 4 }, { "depth", 5.5f }, { "phase", 60 } });
        const auto echo = m.add (0, 5, "delay.volley", { { "time", 280 }, { "feedback", 30 }, { "mix", 20 }, { "voice", 0 } });
        const auto hall = m.add (0, 6, "reverb.open-hall", { { "time", 2.4f }, { "level", 29 } });
        m.song ("Clear Pulse", "Groove", { on (grit), set (pulse, { { "depth", 2.5f } }), set (echo, { { "mix", 10 } }), set (hall, { { "level", 18 } }) }, "Night Lead", { on (grit, { { "drive", 6.5f } }), off (pulse), set (echo, { { "mix", 30 } }), set (hall, { { "level", 38 }, { "time", 3.6f } }) });
        m.macro (1, pulse, "depth"); m.macro (2, grit, "drive"); m.macro (3, hall, "level", 0, 65);
        all.push_back (m.done());
    }
}

void moreArtists (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "More artists";
    {   // Straight into the desk; the pick has to be heard before the note.
        Make m (reg, g, "The Less I Know the Better", "Tame Impala, bass: picked, tight, overdriven", 116, { -10.4f, 0.7f, 3.9f });
        m.plays (Plays::bass);
        m.tags ("tame impala tameimpala kevin parker 테임 임팔라 테임임팔라 케빈 파커 currents 커런츠 2015 더 레스 아이 노 더 베터 bass 베이스 bass guitar bassline 베이스라인 riff 리프 pick 피크 funk disco 펑크 디스코 psychedelic 사이키델릭 phaser 페이저 direct");
        m.instrument();
        m.add (0, 0, "dynamics.fet-limiter", { { "input", 6.5f }, { "attack", 2 }, { "release", 6 } });
        m.add (0, 1, "filter.attack-enhancer", { { "sens", 60 }, { "low", 30 }, { "high", 70 }, { "highFreq", 1800 } });
        const auto grit = m.add (0, 2, "drive.umber", { { "drive", 6 }, { "era", 7 }, { "blend", 10 } });
        m.add (0, 3, "amp.valve-di", { { "bass", 1 }, { "treble", 3 } });
        const auto tone = m.add (0, 4, "filter.eq-param3", { { "lowGain", 2 }, { "lowFreq", 90 }, { "midGain", 5 }, { "midFreq", 850 }, { "highCut", 5200 } });
        const auto phase = m.spare (0, 5, "modulation.amber-phaser", { { "speed", 3 } });
        m.song ("Line", "Refrain", { set (grit, { { "drive", 9 }, { "era", 9 } }), set (tone, { { "highCut", 9000 } }) }, "Phased Break", { on (phase), set (grit, { { "drive", 8 } }) });
        m.macro (1, grit, "drive"); m.macro (2, tone, "highCut", 1200, 12000); m.macro (3, phase, "speed");
        all.push_back (m.done());
    }
    {   // Not split by frequency: the whole string goes through the distortion, and the clean one stands under it.
        Make m (reg, g, "Hysteria", "Muse, bass: gated distortion over a clean low", 94, { -7.4f, 0.5f, 3.7f });
        m.plays (Plays::bass);
        m.tags ("muse 뮤즈 chris wolstenholme 크리스 볼스텐홈 크리스 울스턴홈 matt bellamy absolution 앱솔루션 2003 히스테리아 bass 베이스 bass guitar bassline 베이스라인 riff 리프 sixteenths fast 빠른 fuzz distortion 퍼즈 디스토션 synth filter gate rock 록 00s");
        m.instrument();
        m.path (1, -1);
        m.add (0, 0, "dynamics.tight-gate", { { "gate", 3 } });
        m.add (0, 1, "dynamics.clean-comp", { { "threshold", -26 }, { "ratio", 8 }, { "attack", 1 }, { "release", 90 }, { "level", 7 } });
        const auto low = m.add (0, 3, "filter.slope-cut", { { "hpFreq", 30 }, { "lpFreq", 700 }, { "lpSlope", 1 } });
        m.link (2, 0, 1);
        const auto rat = m.add (1, 2, "drive.flint", { { "distortion", 6.1f }, { "filter", 3 } });
        const auto sweep = m.spare (1, 3, "filter.env-follow", { { "frequency", 350 }, { "q", 5 }, { "sensitivity", 6 }, { "decay", 120 } });
        const auto high = m.spare (1, 4, "pitch.twin-shift", { { "voices", 0 }, { "pitch1", 12 }, { "level1", 55 }, { "instrument", 1 }, { "mode1", 0 } });
        m.add (1, 5, "amp.stadium-classic", { { "gain", 4.5f }, { "drive", 4 }, { "bass", 4.5f }, { "middle", 4 }, { "treble", 6 }, { "midfreq", 2 } });
        m.add (1, 6, "cab.flag-b410");
        m.song ("Riff", "Refrain", { set (rat, { { "distortion", 7.5f } }), on (high) }, "Filtered Break", { on (sweep), set (rat, { { "distortion", 8 } }) });
        m.macro (1, rat, "distortion", 2, 10); m.macro (2, rat, "filter"); m.macro (3, sweep, "sensitivity"); m.macro (4, low, "lpFreq", 150, 3000);
        all.push_back (m.done());
    }
    {   // One fast slap after the note, so that the rhythm stays readable.
        Make m (reg, g, "Maria También", "Khruangbin: quick licks with a slap behind", 118, { -12.6f, 2.2f, 1 });
        m.tags ("khruangbin krungbin 크루앙빈 크루앙빙 크룽빈 mark speer 마크 스피어 con todo el mundo 콘 토도 엘 문도 2018 maria tambien 마리아 탐비엔 guitar electric 기타 lick 릭 lead rhythm funk 펑크 surf 서프 thai psychedelic 사이키델릭 slapback 슬랩백 wah 와우 spring 스프링 dub 덥 clean 클린");
        m.instrument();
        const auto quack = m.spare (0, 0, "filter.env-touch", { { "sens", 55 }, { "resonance", 55 }, { "effect", 75 }, { "direct", 25 } });
        const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 4 }, { "treble", 6.5f }, { "middle", 5 }, { "bass", 3.5f }, { "presence", 5 } });
        m.add (0, 2, "cab.tweed-410");
        const auto slap = m.add (0, 4, "delay.valveslide", { { "time", 175 }, { "repeats", 2.4f }, { "balance", 3 } });
        const auto box = m.add (0, 6, "reverb.boxed-springs", { { "decay", 1.6f }, { "mix", 16 } });
        m.song ("Quick Lick", "Quack", { on (quack) }, "Dub Throw", { set (slap, { { "time", 350 }, { "repeats", 5 }, { "balance", 5 } }), set (box, { { "decay", 3 }, { "mix", 34 } }) });
        m.macro (1, slap, "repeats", 0, 6); m.macro (2, box, "mix", 0, 55); m.macro (3, amp, "volumeb", 2.5f, 7);
        all.push_back (m.done());
    }
    {   // The last scene opens the microphone: speak, and the guitar has a machine beside it. B minor.
        Make m (reg, g, "Get Lucky", "Daft Punk: dry funk chop, robot at the mic", 116, { -7, -3.6f, -0.7f });
        m.tags ("daft punk daftpunk 다프트 펑크 다프트펑크 nile rodgers 나일 로저스 pharrell random access memories 랜덤 액세스 메모리즈 ram 2013 겟 럭키 guitar electric 기타 rhythm chop funk disco 펑크 디스코 커팅 cutting sixteenths clean 클린 robot voice vocoder 보코더 로봇 mic 마이크");
        m.instrument();
        m.voice (3, 4);
        const auto pin = m.add (0, 0, "dynamics.fet-limiter", { { "input", 5.5f }, { "attack", 2 }, { "release", 8 } });
        const auto amp = m.add (0, 1, "amp.full-range-clean", { { "gain", 4 }, { "treble", 7 }, { "middle", 5.5f }, { "bass", 3.5f }, { "bright", 1 } });
        m.add (0, 2, "cab.plain-212");
        const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 0 }, { "wet", 0 }, { "slop", 22 } });
        const auto room = m.add (0, 6, "reverb.near-air", { { "size", 0 }, { "mix", 9 } });
        const auto mic = m.add (3, 0, "utility.volume", { { "position", 0 } });
        m.add (3, 1, "vocal.leveller", { { "amount", 60 } });
        const auto robot = m.add (3, 2, "vocal.vocoder", { { "root", 11 }, { "chord", 4 }, { "spread", 45 } });
        m.add (3, 4, "reverb.studio-plate", { { "decay", 1.2f }, { "mix", 14 } });
        m.song ("Dry Chop", "Refrain", { on (two), set (room, { { "mix", 14 } }) }, "Robot at the Mic", { set (mic, { { "position", 100 } }) });
        m.macro (1, pin, "input", 3, 8); m.macro (2, amp, "treble"); m.macro (3, mic, "position"); m.macro (4, robot, "formant");
        all.push_back (m.done());
    }
    {   // Listed on the EP summer flows 0.02 (2020), not on 0.1 flaws and all.; the search finds it by both.
        Make m (reg, g, "seasons", "wave to earth: airy chords, gaps between them", 82, { -13, -0.2f, 4.9f });
        m.tags ("wave to earth wavetoearth 웨이브투어스 웨이브 투 어스 daniel kim 김다니엘 summer flows 0.02 썸머 플로우즈 2020 0.1 flaws and all 플로스 앤 올 시즌스 시즌즈 guitar electric 기타 chords 코드 jazz 재즈 chorus 코러스 clean 클린 soft 부드러운 k-indie korean indie 한국 인디 밴드 lo-fi 로파이");
        m.instrument();
        const auto warm = m.spare (0, 0, "drive.amber", { { "gain", 2.8f }, { "treble", 4 }, { "level", 3 } });
        const auto amp = m.add (0, 1, "amp.smooth-talker-open", { { "gain", 3.4f }, { "master", 5 }, { "treble", 5.5f }, { "middle", 4.5f }, { "bass", 4.5f } });
        m.add (0, 2, "cab.junior-112");
        const auto sweet = m.add (0, 3, "modulation.sweet-chorus", { { "rate", 0.5f }, { "depth", 33 }, { "sweet", 40 }, { "lowcut", 200 } });
        const auto echo = m.spare (0, 5, "delay.driftduck", { { "time", 440 }, { "feedback", 30 }, { "mix", 30 }, { "mode", 2 }, { "duckpost", 40 } });
        const auto hall = m.add (0, 6, "reverb.open-hall", { { "time", 2.6f }, { "level", 33 }, { "highcut", 6500 }, { "predelay", 25 } });
        m.song ("Open Chords", "Refrain", { set (sweet, { { "depth", 50 }, { "bell", 40 } }), set (hall, { { "level", 44 } }), on (echo, { { "mix", 16 } }) }, "Soft Lead", { on (warm), on (echo), set (sweet, { { "effect", 45 } }) });
        m.macro (1, sweet, "depth"); m.macro (2, hall, "level", 0, 60); m.macro (3, amp, "gain", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "파도 (The Wave)", "SE SO NEON: a groove that breaks like a wave", 100, { -8.2f, -0.2f, 5.6f });
        m.tags ("새소년 se so neon sesoneon sae so nyeon 황소윤 hwang so yoon so!yoon! 여름깃 summer plumage yeoreumgit 2017 파도 pado the wave guitar electric 기타 groove riff 리프 funk 펑크 fuzz 퍼즈 overdrive wah 와우 phaser 페이저 psychedelic 사이키델릭 solo 솔로 k-indie korean indie 한국 인디 밴드 록");
        m.instrument();
        const auto touch = m.add (0, 0, "filter.env-touch", { { "sens", 40 }, { "resonance", 35 }, { "effect", 45 }, { "direct", 60 } });
        const auto rough = m.spare (0, 1, "drive.poppy", { { "drive", 6.5f }, { "bass", 4.5f }, { "treble", 5 } });
        const auto torn = m.spare (0, 2, "fuzz.shale", { { "fuzz", 7.5f }, { "guitar", 9 } });
        const auto amp = m.add (0, 3, "amp.pictorial-80", { { "volume", 5 }, { "treble", 5.5f }, { "bass", 5 }, { "drive", 5 }, { "fac", 2 } });
        m.add (0, 4, "cab.birch-212");
        const auto swirl = m.spare (0, 5, "modulation.studio-phaser", { { "rate", 0.35f }, { "stages", 1 }, { "resonance", 40 }, { "separation", 90 } });
        const auto sheet = m.add (0, 6, "reverb.sheet-metal", { { "mode", 2 }, { "decay", 1.6f }, { "mix", 14 } });
        m.song ("Groove", "Breaking", { off (touch), on (rough), set (sheet, { { "decay", 3.4f }, { "mix", 26 } }) }, "Undertow", { off (touch), on (torn), on (swirl), set (sheet, { { "decay", 5 }, { "mix", 36 } }) });
        m.macro (1, amp, "volume", 3, 8); m.macro (2, rough, "drive"); m.macro (3, sheet, "mix", 0, 55);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "EVERYTHING", "The Black Skirts: slow chords, the sky opens", 72, { -3.3f, -1.4f, 2.4f });
        m.tags ("검정치마 geomjeongchima the black skirts black skirts 블랙 스커츠 조휴일 cho hyu il bryan cho team baby 팀 베이비 2017 에브리띵 에브리씽 everything guitar electric 기타 chords 코드 slow 느린 clean 클린 dream pop 드림팝 synth pad 신스 패드 love song 사랑 노래 k-indie korean indie 한국 인디 밴드 reverb 공간 keys 건반");
        m.instrument();
        m.path (1, -5);
        m.add (0, 0, "dynamics.ota-blend", { { "blend", 45 } });
        const auto lead = m.spare (0, 1, "drive.sorrel", { { "gain", 4 }, { "tone", 5 }, { "mode", 2 } });
        const auto amp = m.add (0, 2, "amp.pentode-sixty-six", { { "volume", 3.8f }, { "treble", 5.5f }, { "bass", 4.5f } });
        m.add (0, 3, "cab.chapel-212");
        const auto sky = m.add (0, 5, "delay.warmhall", { { "time", 430 }, { "feedback", 34 }, { "echo", 28 }, { "kind", 2 }, { "hall", 38 }, { "decay", 4 }, { "sway", 1 } });
        m.link (1, 0, 1);
        const auto pad = m.add (1, 1, "utility.volume", { { "position", 0 } });
        m.add (1, 2, "pitch.ensemble-haze", { { "wave", 6 }, { "filter", 1900 }, { "release", 1500 } });
        m.add (1, 5, "reverb.cumulus", { { "decay", 6 }, { "mix", 55 } });
        // The pad from the keys: warm saws that open with the sky.
        const auto keys = m.keys (2, "synth.attack-and-air", { -10.1f, -5.7f, -13.2f }, { { "sound", 14 }, { "cutoff", -8 }, { "attack", 45 }, { "release", 25 }, { "reverb", 1 }, { "velocity", 40 } });
        m.link (5, 2, 1);
        m.song ("Slow Chords", "It Opens", { set (pad, { { "position", 100 } }), set (sky, { { "hall", 52 } }), set (keys, { { "cutoff", 3 } }) }, "Night Lead", { on (lead), set (pad, { { "position", 45 } }), set (sky, { { "echo", 46 }, { "hall", 48 } }), set (keys, { { "cutoff", -3 }, { "release", 40 } }) });
        m.macro (1, sky, "hall", 0, 80); m.macro (2, pad, "position"); m.macro (3, amp, "volume", 2.5f, 7);
        all.push_back (m.done());
    }
    {   // The fuzz stands beside the clean string, never instead of it.
        Make m (reg, g, "Around the World", "Red Hot Chili Peppers, bass: nimble, then fuzz", 104, { -6.6f, -2.4f, 1 });
        m.plays (Plays::bass);
        m.tags ("red hot chili peppers rhcp redhotchilipeppers 레드 핫 칠리 페퍼스 레드핫칠리페퍼스 레핫 flea 플리 californication 캘리포니케이션 1999 어라운드 더 월드 bass 베이스 bass guitar fingerstyle 핑거 fast 빠른 funk rock 펑크 록 fuzz 퍼즈 riff 리프 intro 인트로 90s");
        m.instrument();
        m.path (1, -2);
        m.add (0, 0, "dynamics.fet-limiter", { { "input", 5 }, { "attack", 3 }, { "release", 7 } });
        const auto amp = m.add (0, 1, "amp.stadium-300", { { "volume", 4 }, { "bass", 5 }, { "middle", 6.5f }, { "treble", 6 }, { "inp", 1 }, { "midfreq", 1 } });
        m.add (0, 2, "cab.flag-b810");
        const auto room = m.add (0, 6, "reverb.motion-room", { { "decay", 0.5f }, { "mix", 8 }, { "lowcut", 250 } });
        m.link (1, 0, 1);
        const auto door = m.add (1, 1, "utility.volume", { { "position", 0 } });
        const auto fuzz = m.add (1, 2, "fuzz.tuff", { { "sustain", 7 }, { "tone", 6 }, { "pickup", 2 } });
        m.add (1, 3, "cab.power-b210");
        m.song ("Quick Fingers", "Fuzz Opening", { set (door, { { "position", 100 } }) }, "Round Refrain", { set (amp, { { "treble", 3.5f }, { "middle", 5 }, { "bass", 6 } }), set (room, { { "mix", 14 } }) });
        m.macro (1, door, "position"); m.macro (2, fuzz, "tone"); m.macro (3, amp, "middle");
        all.push_back (m.done());
    }
    {   // There is no nylon string among the blocks: an electric is recast as a body and its top is taken off.
        Make m (reg, g, "Playing God", "Polyphia: nylon-like picking, sharp attacks", 74, { -7, -1.2f, -0.8f });
        m.tags ("polyphia 폴리피아 폴리파이아 tim henson 팀 헨슨 scott lepage 스콧 르페이지 remember that you will die 2022 플레잉 갓 guitar nylon acoustic electric 나일론 클래식 기타 어쿠스틱 fingerstyle hybrid picking 핑거스타일 하이브리드 피킹 fast 빠른 bossa trap math rock 매스록 progressive harmonics 하모닉스 no amp");
        m.instrument();
        const auto body = m.add (0, 0, "filter.guitar-recast", { { "type", 6 }, { "body", 95 }, { "high", -35 }, { "low", 4 } });
        const auto grab = m.add (0, 1, "dynamics.vca-sustain", { { "sustain", 5 }, { "attack", 6 }, { "tone", 5 } });
        const auto nail = m.add (0, 2, "filter.attack-enhancer", { { "sens", 60 }, { "low", 20 }, { "high", 42 }, { "highFreq", 3200 } });
        const auto wood = m.add (0, 3, "filter.eq-param3", { { "lowCut", 95 }, { "midGain", 5 }, { "midFreq", 520 }, { "highGain", 4 }, { "highFreq", 2600 }, { "highQ", 1 }, { "highCut", 5200 } });
        const auto echo = m.spare (0, 5, "delay.volley", { { "time", 205 }, { "feedback", 34 }, { "mix", 30 }, { "voice", 0 } });
        const auto air = m.add (0, 6, "reverb.near-air", { { "size", 1 }, { "mix", 9 } });
        const auto shine = m.spare (0, 7, "reverb.halo", { { "decay", 3 }, { "mix", 24 }, { "intensity", 40 } });
        m.song ("Nylon", "Harmonics", { on (echo), on (shine) }, "Fast Run", { set (grab, { { "sustain", 7 }, { "attack", 1.5f } }), set (nail, { { "high", 46 } }), set (air, { { "mix", 18 } }) });
        m.macro (1, wood, "highGain", -8, 12); m.macro (2, body, "body"); m.macro (3, air, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Lovesong", "The Cure: dark, wide chorus, an organ on keys", 140, { -8.3f, -0.7f, 0.9f });
        m.tags ("the cure cure 더 큐어 큐어 robert smith 로버트 스미스 disintegration 디스인테그레이션 1989 love song 러브송 러브 송 guitar electric 기타 riff lead 리프 리드 chorus 코러스 dark 어두운 goth gothic 고딕 post punk 포스트 펑크 new wave 뉴웨이브 organ keyboard 오르간 80s 80년대 solo 솔로 keys synth 건반 신스");
        m.instrument();
        m.path (1, -1);
        const auto smoke = m.spare (0, 0, "fuzz.heather", { { "sustain", 4.5f }, { "tone", 3.8f } });
        const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 3.8f }, { "treble", 5 }, { "middle", 5.5f }, { "bass", 5.5f }, { "presence", 4 } });
        m.add (0, 2, "cab.head-412");
        const auto wide = m.add (0, 4, "modulation.studio-chorus", { { "mode", 3 }, { "rate", 0.38f }, { "depth", 46 }, { "rate2", 0.55f }, { "depth2", 46 }, { "highcut", 4000 }, { "highcut2", 4000 } });
        const auto echo = m.spare (0, 5, "delay.tilt", { { "time", 320 }, { "feedback", 30 }, { "mix", 26 }, { "mode", 1 } });
        const auto hall = m.add (0, 6, "reverb.mellow-hall", { { "time", 2.6f }, { "level", 31 }, { "tone", -18 } });
        m.link (0, 0, 1);
        const auto organ = m.add (1, 0, "utility.volume", { { "position", 0 } });
        m.add (1, 1, "pitch.choir-stack", { { "dry", 35 }, { "oct1", 0 }, { "up1", 75 }, { "up2", 35 }, { "attack", 60 }, { "cutoff", 4200 }, { "detune", 15 } });
        m.add (1, 3, "modulation.rotary-drum", { { "speed", 0 }, { "drive", 3 } });
        m.add (1, 6, "reverb.mellow-hall", { { "time", 2.6f }, { "level", 35 }, { "tone", -10 } });
        // The organ itself, plain drawbars, through the drum speaker and the hall of the one that follows the guitar.
        const auto keys = m.keys (2, "synth.six-op", { -9.2f, -1.5f, 11.7f }, { { "sound", 7 }, { "op1-level", -14 }, { "op4-level", 4 }, { "op6-level", 9 }, { "velocity", 0 }, { "lfo-pitch", 4 }, { "wheel", 25 } }, -4);
        m.link (3, 2, 1);
        m.song ("Line", "With Organ", { set (organ, { { "position", 100 } }), set (keys, { { "op1-level", 0 }, { "op6-level", 15 } }) }, "Smoky Solo", { on (smoke), on (echo), set (amp, { { "volumeb", 4.4f } }), set (keys, { { "op1-level", -6 } }) });
        m.macro (1, wide, "depth"); m.macro (2, organ, "position"); m.macro (3, hall, "level", 0, 65);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Roads", "Portishead, keys: piano in slow, deep tremolo", 78, { -9.2f, -1.5f, -0.5f });
        m.tags ("chords portishead 포티셰드 포티쉐드 beth gibbons 베스 기븐스 adrian utley dummy 더미 1994 로즈 electric piano rhodes keyboard keys 일렉 피아노 로즈 피아노 건반 키보드 tremolo 트레몰로 strings 스트링 trip hop triphop 트립합 vinyl dusty 바이닐 sad 슬픈 slow 90s 90년대 no amp");
        const auto keys = m.synth ("synth.six-op", -2, { { "sound", 1 }, { "modulation", 85 }, { "detune", 2 }, { "velocity", 110 } });
        m.path (1, 2);
        const auto warm = m.add (0, 1, "drive.beacon", { { "trim", 5 }, { "gain", 0 }, { "low-cut", 1 } });
        const auto shake = m.add (0, 2, "modulation.studio-tremolo", { { "rate", 3.1f }, { "depth", 55 }, { "wave", 10 }, { "mode", 1 } });
        const auto dust = m.spare (0, 4, "texture.dusty-groove", { { "speed", 0.55f }, { "flutter", 40 }, { "hiss", 0 }, { "crackle", 0 }, { "color", 2 }, { "blend", 100 } });
        const auto plate = m.add (0, 7, "reverb.era-rack", { { "mode", 2 }, { "color", 0 }, { "decay", 2.8f }, { "mix", 30 }, { "highcut", 6500 } });
        m.link (1, 0, 1);
        const auto strings = m.add (1, 1, "utility.volume", { { "position", 0 } });
        m.add (1, 2, "pitch.ensemble-haze", { { "wave", 5 }, { "filter", 2400 }, { "release", 1100 }, { "touch", 40 } });
        m.add (1, 7, "reverb.era-rack", { { "mode", 0 }, { "decay", 4 }, { "mix", 45 } });
        m.song ("Trembling", "Strings Rise", { set (strings, { { "position", 100 } }), set (shake, { { "depth", 40 } }) }, "Old Record", { on (dust), set (shake, { { "depth", 75 }, { "rate", 2.4f } }), set (plate, { { "mix", 44 } }) });
        m.macro (1, shake, "depth"); m.macro (2, strings, "position"); m.macro (3, plate, "mix", 0, 65); m.macro (4, warm, "trim", 2, 9); m.macro (5, keys, "modulation", 40, 150);
        all.push_back (m.done());
    }
}
} // namespace

void songRigs (const mr::Registry& registry, std::vector<StarterRig>& all)
{
    radiohead (registry, all);
    macDeMarco (registry, all);
    kingKrule (registry, all);
    johnMayer (registry, all);
    moreArtists (registry, all);
}
