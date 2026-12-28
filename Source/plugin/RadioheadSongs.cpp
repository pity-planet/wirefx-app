// Radiohead beyond the first nine (SongRigs.cpp): the rest of The Bends, OK Computer and In Rainbows, and songs of the
// other records. What applies there applies here: a starting point for playing that part, no claim of what was used.
//
// The tempo is a starting value: the figure of a public list that estimates it by machine (songbpm.com, looked up on
// 2026-12-26), halved where the list counts twice as fast as one plays, or a guess of ours. Which is which stands in
// Kit/evidence/31-presets.md.
#include "RigMaker.h"

void radioheadSongs (const mr::Registry&, std::vector<StarterRig>&);

namespace radiohead_songs
{
using namespace rigs;
const char* const g = "Radiohead";

std::string words (const char* first, const char* album, const char* own) { return std::string (first) + " radiohead radio head thom yorke jonny greenwood ed o'brien colin greenwood 라디오헤드 라디오 헤드 톰 요크 조니 그린우드 " + album + " " + own; }
const char* const kPablo = "pablo honey 파블로 허니 1993 90s", * const kBends = "the bends 더 벤즈 벤즈 1995 90s", * const kOk = "ok computer okay computer ok컴퓨터 오케이 컴퓨터 1997 90s", * const kKid = "kid a 키드 에이 키드에이 2000 00s", * const kAmnesiac = "amnesiac 앰니지액 암네시악 2001 00s", * const kThief = "hail to the thief 헤일 투 더 띠프 2003 00s", * const kRainbows = "in rainbows 인 레인보우스 인레인보우즈 2007 00s", * const kLimbs = "the king of limbs 킹 오브 림스 2011 10s", * const kPool = "a moon shaped pool 문 셰이프드 풀 2016 10s";

void bends (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // The tremolo stands behind the echoes, so that the repeats are chopped as well.
        Make m (reg, g, "Planet Telex", "Echoes chopped in eighths, then loud chords", 149, { -7.9f, 0.8f, 1.9f });
        m.tags (words ("guitar 기타 electric", kBends, "planet telex 플래닛 텔렉스 tremolo 트레몰로 delay 딜레이 echo chopped opener crunch 크런치 wash").c_str());
        m.instrument();
        const auto push = m.spare (0, 0, "drive.pebble", { { "distortion", 4.5f } });
        const auto amp = m.add (0, 1, "amp.top-boost-modern", { { "volume", 3.8f }, { "treble", 5.5f }, { "bass", 4.5f }, { "master", 7 } });
        m.add (0, 2, "cab.chapel-212g");
        const auto echo = m.add (0, 4, "delay.quadloop", { { "time", 300 }, { "pair12", 3 }, { "intensity", 5 }, { "wow", 45 }, { "mix", 48 } });
        const auto chop = m.add (0, 5, "modulation.square-tremolo", { { "note", k8 }, { "wave", 7 }, { "depth", 8.5f }, { "phase", 40 } });
        const auto stairs = m.add (0, 7, "reverb.stairwell", { { "decay", 2.6f }, { "mix", 20 } });
        m.song ("Chopped", "Loud Chords", { on (push), set (chop, { { "depth", 3 } }), set (echo, { { "mix", 26 } }) }, "Drift", { set (chop, { { "depth", 5 } }), set (echo, { { "mix", 62 }, { "intensity", 6.2f } }), set (stairs, { { "mix", 38 }, { "decay", 5 } }) });
        m.macro (1, chop, "depth"); m.macro (2, echo, "mix", 0, 70); m.macro (3, amp, "volume", 2.5f, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "The Bends", "Big open chords that stop dead", 90, { -5.1f, 1.9f, -2.3f });
        m.tags (words ("guitar 기타 electric", kBends, "the bends 더 벤즈 벤즈 title track rhythm lead crunch 크런치 distortion 디스토션 chords 코드 riff").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.tight-gate", { { "gate", 2.5f } });
        const auto dist = m.add (0, 1, "drive.scoria", { { "gain", 4.5f }, { "bass", 5.5f }, { "contour", 2.5f }, { "treble", 6.5f } });
        const auto amp = m.add (0, 2, "amp.black-panel-85", { { "volume", 4.6f }, { "treble", 6 }, { "middle", 6.5f }, { "bass", 4 } });
        m.add (0, 3, "cab.stage-212k");
        const auto two = m.spare (0, 5, "modulation.take-doubler", { { "voices", 1 }, { "wet", 0 }, { "slop", 45 } });
        const auto room = m.add (0, 6, "reverb.motion-room", { { "decay", 0.9f }, { "mix", 16 } });
        m.song ("Open Chords", "Held Back", { off (dist), set (amp, { { "volume", 4 } }), set (room, { { "mix", 26 } }) }, "Three Guitars", { on (two), set (dist, { { "gain", 6.5f } }) });
        m.macro (1, dist, "gain", 1, 10); m.macro (2, amp, "middle"); m.macro (3, room, "mix", 0, 45);
        all.push_back (m.done());
    }
    {   // Three layers under one hand: the box, an organ out of the same chord, and at the end a wall. Each has its own door.
        Make m (reg, g, "Fake Plastic Trees", "Soft strum, an organ on keys, then the wall", 74, { -7.6f, 0.3f, -2.9f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kBends, "fake plastic trees 페이크 플라스틱 트리스 트리즈 organ 오르간 ballad 발라드 strum 스트로크 wall quiet loud build up keys synth 건반 신스").c_str());
        m.instrument();
        m.path (1, -3); m.path (2, -1);
        const auto box = m.add (0, 0, "filter.acoustic-mic", { { "type", 1 }, { "bass", 6 }, { "middle", -8 }, { "presence", 8 } });
        m.add (0, 1, "dynamics.optical-leveler", { { "peakReduction", 3 } });
        m.add (0, 6, "reverb.off-mic", { { "time", 0.7f }, { "level", 18 } });
        m.link (0, 0, 1); m.link (0, 0, 2);
        const auto organ = m.add (1, 0, "utility.volume", { { "position", 0 } });
        m.add (1, 1, "pitch.choir-stack", { { "dry", 25 }, { "oct1", 35 }, { "up1", 70 }, { "up2", 20 }, { "attack", 90 }, { "cutoff", 3800 } });
        m.add (1, 3, "modulation.rotary-tall", { { "speed", 0 }, { "drive", 2 } });
        const auto wall = m.add (2, 0, "utility.volume", { { "position", 0 } });
        const auto fuzz = m.add (2, 1, "drive.scoria", { { "gain", 6 }, { "bass", 6 }, { "contour", 3.5f }, { "treble", 6 } });
        m.add (2, 2, "amp.class-a-30", { { "volumeb", 5 }, { "treble", 5.5f } });
        m.add (2, 3, "cab.mixed-212");
        const auto hall = m.add (2, 6, "reverb.big-space", { { "decay", 3.2f }, { "mix", 24 } });
        // The organ itself: drawbars and a tall rotor of its own, in the hall of the wall.
        const auto keys = m.keys (3, "synth.six-op", { -13.3f, 0.5f, 10.6f }, { { "sound", 7 }, { "modulation", 80 }, { "op5-level", -12 }, { "velocity", 15 }, { "wheel", 25 } });
        const auto rotor = m.add (3, 2, "modulation.rotary-tall", { { "speed", 0 }, { "drive", 2 } });
        m.link (6, 3, 2, -2);
        m.song ("Strum", "Organ", { set (organ, { { "position", 100 } }), set (keys, { { "op5-level", 0 } }) }, "Wall", { set (organ, { { "position", 80 } }), set (wall, { { "position", 100 } }), set (hall, { { "mix", 30 } }), set (keys, { { "op5-level", 0 }, { "op6-level", 6 } }), set (rotor, { { "speed", 1 }, { "drive", 4 } }) });
        m.macro (1, wall, "position"); m.macro (2, organ, "position"); m.macro (3, fuzz, "gain", 2, 10); m.macro (4, box, "bass", -20, 20);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Bones", "A slow throb in front of a cranked amp", 101, { -4.8f, 0.5f, -1.5f });
        m.tags (words ("guitar 기타 electric", kBends, "bones 본즈 phaser 페이저 throb groove crunch 크런치 riff 리프 bend whammy").c_str());
        m.instrument();
        const auto throb = m.add (0, 0, "modulation.amber-phaser", { { "speed", 5.2f }, { "mix", 55 } });
        const auto amp = m.add (0, 1, "amp.london-50-early", { { "volumeb", 5.6f }, { "treble", 5.5f }, { "middle", 6.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.modern-412t");
        const auto slide = m.spare (0, 4, "delay.slide", { { "time", 220 }, { "sustain", 2.5f }, { "mix", 24 } });
        const auto room = m.add (0, 6, "reverb.warm-room", { { "time", 0.6f }, { "level", 20 } });
        m.song ("Throb", "Full Crunch", { off (throb), set (amp, { { "volumeb", 7.2f } }) }, "Bent Lead", { set (throb, { { "speed", 2.5f } }), on (slide), set (amp, { { "volumeb", 7.6f }, { "middle", 7.5f } }), set (room, { { "level", 30 } }) });
        m.macro (1, throb, "speed"); m.macro (2, amp, "volumeb", 3.5f, 9); m.macro (3, room, "level", 0, 50);
        all.push_back (m.done());
    }
    {   // Twelve strings out of six, and when the storm comes the amp takes over from the wood.
        Make m (reg, g, "(Nice Dream)", "Twelve soft strings, bowed ones, a storm", 86.5, { -5.6f, -0.1f, 0.3f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kBends, "nice dream 나이스 드림 twelve string 12-string 12현 strings 스트링 waltz strum arpeggio lead storm keys synth 건반 신스").c_str());
        m.instrument();
        m.path (1, -4);
        const auto wood = m.add (0, 0, "filter.acoustic-recast", { { "body", 45 }, { "high", 4 } });
        const auto twelve = m.add (0, 1, "pitch.twelve", { { "blend", 65 }, { "spread", 14 } });
        const auto storm = m.spare (0, 2, "drive.granite", { { "dist", 6 }, { "tone", 4.5f }, { "turbo", 1 } });
        const auto amp = m.spare (0, 3, "amp.top-boost-30", { { "volume", 5 }, { "treble", 5 }, { "bass", 5 } });
        const auto cab = m.spare (0, 4, "cab.chapel-212");
        const auto hall = m.add (0, 7, "reverb.mellow-hall", { { "time", 2.4f }, { "level", 26 } });
        m.link (0, 0, 1);
        const auto bows = m.add (1, 0, "utility.volume", { { "position", 0 } });
        m.add (1, 1, "pitch.pulse-strings", { { "attack", 700 }, { "frequency", 2300 }, { "chorus", 70 }, { "level", -5 } });
        m.add (1, 6, "reverb.open-hall", { { "time", 3.4f }, { "level", 40 } });
        // The bowed ones from the keys, in their hall.
        const auto keys = m.keys (2, "synth.partial-bank", { -19.4f, 0.6f, 22.4f }, { { "sound", 4 }, { "ff-depth", 25 }, { "ff-env", 2 }, { "ff-lfo", 1 }, { "bright", 42 }, { "balance", 45 }, { "detune", 9 }, { "attack", 140 }, { "sustain", 100 }, { "release", 600 }, { "vibrato", 6 }, { "vib-speed", 5 }, { "width", 80 } });
        m.link (6, 2, 1);
        m.song ("Soft Strum", "Bowed", { set (bows, { { "position", 100 } }), set (keys, { { "bright", 58 } }) }, "Storm", { off (wood), off (twelve), on (storm), on (amp), on (cab), set (bows, { { "position", 70 } }), set (hall, { { "level", 38 }, { "time", 3.6f } }), set (keys, { { "bright", 64 }, { "attack", 40 } }) });
        m.macro (1, bows, "position"); m.macro (2, twelve, "blend"); m.macro (3, storm, "dist", 2, 10);
        all.push_back (m.done());
    }
    {   // The figure is played low and heard high as well: the shifter stands at the toe, half and half.
        Make m (reg, g, "My Iron Lung", "Thin figure an octave up, then the wall", 97, { -5.8f, -1.4f, -2.4f });
        m.tags (words ("guitar 기타 electric", kBends, "my iron lung 마이 아이언 렁 whammy 와미 octave 옥타브 pitch arpeggio 아르페지오 distortion 디스토션 quiet loud grunge").c_str());
        m.instrument();
        const auto up = m.add (0, 0, "pitch.chord-treadle", { { "position", 100 }, { "toe", 12 }, { "mix", 55 } });
        const auto sway = m.add (0, 1, "modulation.pitch-vibrato", { { "rate", 4.5f }, { "depth", 2.2f } });
        const auto wall = m.spare (0, 2, "drive.scoria", { { "gain", 7 }, { "bass", 6 }, { "contour", 3 }, { "treble", 7 } });
        const auto amp = m.add (0, 3, "amp.black-panel-40", { { "volume", 4.2f }, { "treble", 6.5f }, { "middle", 6 }, { "bass", 3.5f } });
        m.add (0, 4, "cab.broad-410");
        const auto sheet = m.add (0, 6, "reverb.sheet-metal", { { "mode", 1 }, { "decay", 1.4f }, { "mix", 14 } });
        m.song ("Figure", "Wall", { off (up), off (sway), on (wall), set (amp, { { "volume", 5 } }) }, "Shriek", { on (wall), off (sway), set (up, { { "mix", 80 } }), set (sheet, { { "mix", 24 }, { "decay", 2.4f } }) });
        m.macro (1, up, "mix"); m.macro (2, wall, "gain", 2, 10); m.macro (3, sheet, "mix", 0, 45); m.pedal (up, "position");
        all.push_back (m.done());
    }
    {   // What sounds like weather is the same guitar: swelled, thrown into falling echoes, never heard dry.
        Make m (reg, g, "Bullet Proof..I Wish I Was", "Near acoustic, a second one as weather", 62, { -9.8f, 0, 0 });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kBends, "bullet proof bulletproof i wish i was 불릿 프루프 방탄 slow quiet ambient 앰비언트 swell 스웰 noise texture sad 슬픈").c_str());
        m.instrument();
        m.path (1, -2);
        const auto near = m.add (0, 0, "filter.guitar-recast", { { "type", 5 }, { "body", 60 }, { "low", -8 }, { "high", 2 } });
        m.add (0, 1, "dynamics.shunt-jfet", { { "sustain", 3.5f } });
        m.add (0, 6, "reverb.small-space", { { "wet", 2 }, { "decay", 0.8f } });
        m.link (0, 0, 1);
        const auto door = m.add (1, 0, "utility.volume", { { "position", 45 } });
        m.add (1, 1, "dynamics.auto-swell", { { "attack", 900 }, { "threshold", -50 } });
        const auto fall = m.add (1, 3, "delay.stair", { { "time", 480 }, { "interval", -5 }, { "feedback", 58 }, { "mix", 80 }, { "highcut", 4200 } });
        const auto cave = m.add (1, 5, "reverb.scatter-cave", { { "length", 7 }, { "mix", 65 }, { "diffuse", 70 }, { "drag", 60 } });
        m.song ("Near", "Weather", { set (door, { { "position", 100 } }) }, "Upside Down", { set (door, { { "position", 100 } }), set (fall, { { "interval", 7 }, { "feedback", 68 } }), set (cave, { { "mix", 80 }, { "length", 11 } }) });
        m.macro (1, door, "position"); m.macro (2, fall, "feedback", 20, 80); m.macro (3, near, "body");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Black Star", "Jangling chords that lean on the amp", 79.5, { -4.6f, -1.9f, -1.3f });
        m.tags (words ("guitar 기타 electric", kBends, "black star 블랙 스타 jangle 쟁글 strum chords 코드 breakup crunch 크런치 fade in").c_str());
        m.instrument();
        const auto even = m.add (0, 0, "dynamics.ota-blend", { { "blend", 60 }, { "speed", 1 } });
        const auto lean = m.spare (0, 1, "drive.amber", { { "gain", 5 }, { "treble", 5.5f }, { "level", 3 } });
        const auto amp = m.add (0, 2, "amp.pentode-30", { { "volumeb", 5.2f }, { "cut", 2 } });
        m.add (0, 3, "cab.chapel-212g");
        const auto far = m.spare (0, 4, "modulation.battery-flanger", { { "rate", 1.5f }, { "range", 5 }, { "feedback", 3 }, { "blend", 40 } });
        const auto tank = m.add (0, 6, "reverb.brown-tank", { { "dwell", 4 }, { "mixer", 2.4f }, { "decay", 2.2f } });
        m.song ("Jangle", "Lean In", { on (lean), set (amp, { { "volumeb", 6 } }) }, "Fading Out", { on (far), set (tank, { { "mixer", 4.6f }, { "decay", 3.6f } }) });
        m.macro (1, amp, "volumeb", 3, 8); m.macro (2, lean, "gain"); m.macro (3, tank, "mixer", 0, 7); m.macro (4, even, "blend");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Sulk", "Wide arpeggio, then one long lead", 97, { -9.7f, -0.2f, 2.3f });
        m.tags (words ("guitar 기타 electric", kBends, "sulk 설크 arpeggio 아르페지오 chorus 코러스 lead solo 리드 솔로 fuzz 퍼즈 delay soaring").c_str());
        m.instrument();
        const auto fuzz = m.spare (0, 0, "fuzz.heather", { { "sustain", 5.5f }, { "tone", 5 } });
        const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 4 }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 4.5f } });
        m.add (0, 2, "cab.head-412");
        const auto wide = m.add (0, 4, "modulation.still-water-chorus", { { "sw1", 0 }, { "sw3", 1 }, { "mix", 48 } });
        const auto echo = m.add (0, 5, "delay.rack83", { { "time", 390 }, { "feedback", 32 }, { "mix", 22 } });
        const auto hall = m.add (0, 7, "reverb.orbit-hall", { { "decay", 3.4f }, { "mix", 22 } });
        m.song ("Arpeggio", "Chords", { set (amp, { { "volumeb", 5.4f } }), set (echo, { { "mix", 12 } }) }, "Long Lead", { on (fuzz), off (wide), set (echo, { { "mix", 32 }, { "feedback", 42 } }), set (hall, { { "mix", 28 } }) });
        m.macro (1, echo, "mix", 0, 50); m.macro (2, fuzz, "sustain"); m.macro (3, hall, "mix", 0, 60); m.macro (4, wide, "mix");
        all.push_back (m.done());
    }
}

void okComputer (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // No pick is heard: the notes swell, lift off and pile up.
        Make m (reg, g, "Subterranean Homesick Alien", "Weightless swells, echo upon echo", 75.5, { -7.4f, 2.2f, 0.3f });
        m.tags (words ("guitar 기타 electric", kOk, "subterranean homesick alien 서브터레이니언 홈식 에일리언 외계인 swell 스웰 volume delay 딜레이 echo space 우주 shimmer dreamy waltz ambient 앰비언트").c_str());
        m.instrument();
        const auto bow = m.add (0, 0, "dynamics.slow-bow", { { "sens", 6 }, { "attack", 3.5f } });
        m.add (0, 1, "amp.black-panel-12", { { "volume", 3.8f }, { "treble", 6 }, { "bass", 4 } });
        m.add (0, 2, "cab.studio-110");
        const auto drift = m.add (0, 3, "modulation.eleven-moons", { { "mode", 4 }, { "rate", 0.12f }, { "depth", 40 }, { "feedback", 20 }, { "mix", 45 } });
        const auto echo = m.add (0, 5, "delay.cascade", { { "time", 400 }, { "feedback", 52 }, { "mix", 42 }, { "multiply", 70 }, { "dimension", 60 } });
        const auto stars = m.add (0, 7, "reverb.star-field", { { "mode", 2 }, { "mix", 30 }, { "feedback", 62 }, { "lowcut", 180 } });
        m.song ("Swells", "Picked", { off (bow), set (echo, { { "mix", 30 } }), set (stars, { { "mix", 18 } }) }, "Lift Off", { set (echo, { { "feedback", 66 }, { "mix", 55 } }), set (stars, { { "mix", 46 }, { "feedback", 78 } }) });
        m.macro (1, bow, "attack"); m.macro (2, echo, "feedback", 20, 75); m.macro (3, stars, "mix", 0, 65); m.macro (4, drift, "mix");
        all.push_back (m.done());
    }
    {   // Quiet for as long as one can bear it. The last scene opens a fuzzed octave below the strings.
        Make m (reg, g, "Exit Music (For a Film)", "Acoustic, choir tapes on keys, fuzzed lows", 61, { -4.4f, -1, -2.3f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kOk, "exit music for a film 엑시트 뮤직 포 어 필름 choir 합창 mellotron fuzz 퍼즈 octave 옥타브 slow build 발라드 romeo keys synth 건반 신스").c_str());
        m.instrument();
        m.path (1, -5); m.path (2, -3);
        const auto box = m.add (0, 0, "filter.acoustic-shimmer", { { "mode", 0 }, { "body", 6 }, { "top", 5 }, { "shimmer", 2 } });
        const auto room = m.add (0, 6, "reverb.boxed-springs", { { "decay", 2 }, { "mix", 14 }, { "tone", 3.5f } });
        m.link (0, 0, 1); m.link (0, 0, 2);
        const auto voices = m.add (1, 0, "utility.volume", { { "position", 0 } });
        m.add (1, 1, "pitch.ensemble-haze", { { "wave", 5 }, { "filter", 1500 }, { "release", 1600 }, { "touch", 30 } });
        m.add (1, 2, "filter.vowel-shift", { { "vowel1", 0 }, { "vowel2", 4 }, { "mode", 1 }, { "rate", 0.15f }, { "depth", 55 } });
        m.add (1, 6, "reverb.era-rack", { { "mode", 8 }, { "decay", 5 }, { "mix", 55 } });
        const auto below = m.add (2, 0, "utility.volume", { { "position", 0 } });
        m.add (2, 1, "pitch.stair-sub", { { "oct1", 9 }, { "oct2", 0 }, { "direct", 2 } });
        const auto fuzz = m.add (2, 2, "fuzz.peat", { { "sustain", 7.5f }, { "tone", 4 } });
        m.add (2, 3, "cab.plain-b410");
        // The choir tapes: sampled voices at a low clock on a tape that wavers, in the space of the voices.
        const auto keys = m.keys (3, "synth.sample-keys", { -7, 1, 9.4f }, { { "sound", 0 }, { "converter", 1 }, { "rate", 17000 }, { "filter", 5200 }, { "attack", 45 }, { "damping", 260 }, { "keylevel", 25 }, { "spread", 25 } });
        const auto reel = m.add (3, 2, "texture.twin-decks", { { "saturation", 35 }, { "blend", 0 }, { "wobble", 32 }, { "voice", 1 } }, true, -18);
        m.link (6, 3, 1, -2);
        m.song ("Alone", "Voices", { set (voices, { { "position", 100 } }), set (room, { { "mix", 22 } }), set (keys, { { "filter", 6800 } }) }, "Everything", { set (voices, { { "position", 100 } }), set (below, { { "position", 100 } }), set (keys, { { "filter", 9000 } }), set (reel, { { "saturation", 55 }, { "wobble", 45 } }) });
        m.macro (1, voices, "position"); m.macro (2, below, "position"); m.macro (3, fuzz, "sustain"); m.macro (4, box, "body");
        all.push_back (m.done());
    }
    {   // Two repeats of different length cross from side to side. Play evenly and let them argue.
        Make m (reg, g, "Let Down", "Chiming arpeggios that never line up", 102, { -8, -1.8f, -2.3f });
        m.tags (words ("guitar 기타 electric", kOk, "let down 렛 다운 렛다운 arpeggio 아르페지오 chime 차임 clean 클린 delay 딜레이 interlocking layered twelve string jangle").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.ota-blend", { { "blend", 45 } });
        const auto amp = m.add (0, 1, "amp.chime-open", { { "gain", 3.8f }, { "treble", 6 }, { "bass", 3.5f }, { "cut", 1.5f } });
        m.add (0, 2, "cab.tuned-212");
        const auto cross = m.add (0, 4, "delay.lattice", { { "time", 294 }, { "timeb", 490 }, { "feedback", 24 }, { "feedbackb", 24 }, { "cross", 35 }, { "mix", 38 } });
        const auto shine = m.spare (0, 5, "pitch.octave-halo", { { "lower", 0 }, { "upper", 45 }, { "unison", 55 } });
        const auto plate = m.add (0, 7, "reverb.motion-plate", { { "decay", 2.6f }, { "mix", 20 } });
        m.song ("One Guitar", "More of Them", { on (shine), set (cross, { { "mix", 46 }, { "cross", 50 } }) }, "All at Once", { on (shine), set (amp, { { "gain", 5.4f } }), set (cross, { { "feedback", 44 }, { "feedbackb", 44 }, { "mix", 50 } }), set (plate, { { "mix", 32 } }) });
        m.macro (1, cross, "mix", 0, 65); m.macro (2, cross, "cross"); m.macro (3, plate, "mix", 0, 50); m.macro (4, amp, "gain", 2.5f, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Electioneering", "Raw slashing riff, wild bends on top", 156, { -7.9f, 0.2f, -2.7f });
        m.tags (words ("guitar 기타 electric", kOk, "electioneering 일렉셔니어링 riff 리프 raw crunch 크런치 whammy 와미 rock 록 loud slash lead").c_str());
        m.instrument();
        const auto bend = m.spare (0, 0, "pitch.heel-toe", { { "position", 100 }, { "pitchMax", 12 }, { "effect", 100 }, { "direct", 20 } });
        const auto dirt = m.add (0, 1, "drive.scoria", { { "gain", 3 }, { "bass", 4.5f }, { "contour", 2 }, { "treble", 7 } });
        const auto amp = m.add (0, 2, "amp.london-100", { { "volumeb", 4 }, { "treble", 6 }, { "middle", 7 }, { "bass", 3.5f }, { "presence", 5 } });
        m.add (0, 3, "cab.weave-412h");
        const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.5f }, { "level", 22 } });
        m.song ("Slash", "Harder", { set (dirt, { { "gain", 5.5f } }), set (amp, { { "volumeb", 4.6f } }) }, "Wild Bends", { on (bend), set (dirt, { { "gain", 6.5f } }), set (room, { { "time", 1.2f }, { "level", 34 } }) });
        m.macro (1, dirt, "gain"); m.macro (2, amp, "volumeb", 2.5f, 8); m.macro (3, bend, "position"); m.pedal (bend, "position");
        all.push_back (m.done());
    }
    {   // Nothing here is meant to be pretty. The ring modulator is tuned low, so that chords turn sour, not into bells.
        Make m (reg, g, "Climbing Up the Walls", "Dread: a sour strum that turns to noise", 79, { -0.3f, 1.2f, -1.3f });
        m.tags (words ("guitar 기타 electric", kOk, "climbing up the walls 클라이밍 업 더 월스 dark 어두운 scary 공포 ring modulator noise 노이즈 low 저음 distortion experimental 실험적").c_str());
        m.instrument();
        const auto dull = m.add (0, 0, "filter.slope-cut", { { "hpFreq", 90 }, { "lpFreq", 1700 } });
        const auto sour = m.add (0, 1, "modulation.carrier-ring", { { "freq", 31 }, { "mix", 32 }, { "lforate", 0.2f }, { "lfo", 12 } });
        const auto dist = m.spare (0, 2, "drive.monsoon", { { "distortion", 5 }, { "filter", 4 }, { "octave", 2 } });
        m.add (0, 3, "amp.catalogue-60", { { "volume", 4.6f }, { "bass", 6 }, { "treble", 4 } });
        m.add (0, 4, "cab.catalogue-212");
        const auto wall = m.add (0, 6, "reverb.noise-wall", { { "gain", 25 }, { "depth", 60 }, { "feedback", 25 }, { "tone", 35 }, { "mix", 28 } });
        m.song ("Behind the Wall", "Closer", { set (dull, { { "lpFreq", 3600 } }), set (sour, { { "mix", 48 } }), set (wall, { { "mix", 38 } }) }, "Inside", { set (dull, { { "lpFreq", 8000 } }), on (dist), set (wall, { { "gain", 45 }, { "mix", 55 } }) });
        m.macro (1, dull, "lpFreq", 600, 9000); m.macro (2, sour, "mix"); m.macro (3, wall, "mix", 0, 75);
        all.push_back (m.done());
    }
    {   // The bell is the guitar two octaves up, without its body: a music box that plays along by itself.
        Make m (reg, g, "No Surprises", "Music-box arpeggio with a small bell on top", 76, { -5.3f, -0.6f, -0.3f });
        m.tags (words ("guitar 기타 electric", kOk, "no surprises 노 서프라이지스 노 서프라이즈 arpeggio 아르페지오 glockenspiel bell 벨 종 capo clean 클린 lullaby 자장가 fingerpicking 핑거").c_str());
        m.instrument (0, -0.15f);
        m.path (1, -7, 0.4f);
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 4.5f }, { "attack", 2 } });
        const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 3.5f }, { "treble", 6.5f }, { "bass", 3.5f } });
        m.add (0, 2, "cab.delta-112s");
        const auto sway = m.add (0, 4, "modulation.split-chorus", { { "xover", 700 }, { "lowdepth", 0 }, { "highdepth", 35 }, { "highrate", 0.6f } });
        const auto room = m.add (0, 6, "reverb.bright-sheet", { { "time", 1.3f }, { "level", 20 } });
        m.link (0, 0, 1);
        const auto bell = m.add (1, 0, "utility.volume", { { "position", 40 } });
        m.add (1, 1, "pitch.twin-shift", { { "voices", 0 }, { "pitch1", 24 }, { "level1", 100 }, { "direct", 0 } });
        m.add (1, 2, "filter.eq-param3", { { "lowCut", 500 }, { "midGain", 5 }, { "midFreq", 2600 }, { "highCut", 9000 } });
        m.add (1, 5, "reverb.halo", { { "decay", 3 }, { "mix", 40 }, { "intensity", 15 } });
        m.song ("Music Box", "With the Bell", { set (bell, { { "position", 100 } }) }, "Tired", { set (bell, { { "position", 70 } }), set (sway, { { "highdepth", 70 }, { "highrate", 1.6f } }), set (room, { { "time", 3 }, { "level", 38 } }) });
        m.macro (1, bell, "position"); m.macro (2, sway, "highdepth"); m.macro (3, room, "level", 0, 50); m.macro (4, amp, "treble");
        all.push_back (m.done());
    }
    {   // The first scene wants to be plucked behind the nut or above the last fret, with the volume low.
        Make m (reg, g, "Lucky", "High scraping shimmer, then a lead that soars", 66.5, { -10.5f, 0.2f, 2.8f });
        m.tags (words ("guitar 기타 electric", kOk, "lucky 럭키 lead 리드 solo delay 딜레이 echo reverb shimmer slow 느린 epic breakup slide").c_str());
        m.instrument();
        const auto lift = m.add (0, 0, "drive.linen", { { "boost", 3 }, { "bright", 1 } });
        const auto lead = m.spare (0, 1, "drive.lantern", { { "drive", 3 }, { "high", 5 }, { "low", 6 } });
        const auto amp = m.add (0, 2, "amp.class-a-30", { { "volumeb", 4.2f }, { "treble", 6 }, { "bass", 4 } });
        m.add (0, 3, "cab.mixed-212");
        const auto drum = m.add (0, 5, "delay.drum", { { "time", 450 }, { "heads", 6 }, { "length", 5.5f }, { "selector", 1 }, { "mix", 40 } });
        const auto hall = m.add (0, 7, "reverb.open-hall", { { "time", 4 }, { "level", 36 } });
        m.song ("Shimmer", "Slow Chords", { off (lift), set (drum, { { "mix", 18 } }), set (hall, { { "level", 24 } }) }, "Soaring", { on (lead), set (amp, { { "volumeb", 4.4f } }), set (drum, { { "mix", 34 } }), set (hall, { { "level", 34 }, { "time", 3 } }) });
        m.macro (1, drum, "mix", 0, 60); m.macro (2, lead, "drive"); m.macro (3, hall, "level", 0, 60); m.macro (4, amp, "volumeb", 2.5f, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "The Tourist", "A slow waltz with room, a lead that cries", 57.5, { -8.7f, -0.1f, 0.5f });
        m.tags (words ("guitar 기타 electric", kOk, "the tourist 더 투어리스트 slow 느린 waltz 왈츠 lead solo 리드 솔로 fuzz 퍼즈 tweed spring closing 마지막 곡 blues").c_str());
        m.instrument();
        const auto cry = m.spare (0, 0, "fuzz.clay", { { "fuzz", 7 }, { "guitar", 9 }, { "mid", 2 } });
        const auto amp = m.add (0, 1, "amp.modern-tweed-15", { { "volumeb", 4.6f }, { "tone", 5 } });
        m.add (0, 2, "cab.ranch-112");
        const auto reel = m.add (0, 4, "delay.hotreel", { { "time", 520 }, { "feedback", 30 }, { "echo", 16 }, { "depth", 25 } });
        const auto tank = m.add (0, 6, "reverb.loose-coil", { { "wet", 3 }, { "length", 7 }, { "tone", 4 } });
        m.song ("Slow Chords", "Wider", { set (amp, { { "volumeb", 5.4f } }), set (tank, { { "wet", 4.2f } }) }, "Crying Lead", { on (cry), set (reel, { { "echo", 26 }, { "feedback", 42 } }) });
        m.macro (1, amp, "volumeb", 3, 8); m.macro (2, reel, "echo", 0, 45); m.macro (3, tank, "wet", 0, 7); m.macro (4, cry, "fuzz");
        all.push_back (m.done());
    }
}

void inRainbows (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // Five in a bar, hardly any effect: the line is quick and has to stop cleanly.
        Make m (reg, g, "15 Step", "Quick, dry, jazzy line over a machine", 94, { -4.5f, -1, 1.1f });
        m.tags (words ("guitar 기타 electric", kRainbows, "15 step fifteen step 피프틴 스텝 five four 5/4 odd time clean 클린 jazz 재즈 funk dry quick line").c_str());
        m.instrument();
        const auto even = m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 3.6f } });
        const auto amp = m.add (0, 1, "amp.smooth-lead-100", { { "volume", 4.2f }, { "voicing", 0 }, { "treble", 6 }, { "middle", 5 }, { "bass", 4 } });
        m.add (0, 2, "cab.cast-112");
        const auto cut = m.spare (0, 3, "filter.eq-tilt", { { "tilt", -3 }, { "center", 900 } });
        const auto two = m.spare (0, 4, "delay.doubler", { { "time1", 2 }, { "time", 24 }, { "wow1", 5 }, { "wow2", 12 } });
        const auto air = m.add (0, 6, "reverb.near-air", { { "size", 0 }, { "mix", 13 } });
        m.song ("Dry Line", "Soft Middle", { on (cut), set (air, { { "mix", 26 }, { "size", 2 } }) }, "Both Sides", { on (two), set (amp, { { "volume", 5 } }) });
        m.macro (1, amp, "treble"); m.macro (2, even, "peakReduction"); m.macro (3, air, "mix", 0, 45);
        all.push_back (m.done());
    }
    {   // No amp: the fuzz goes into the desk and the desk is turned too far.
        Make m (reg, g, "Bodysnatchers", "Fuzz riff pushed straight into the desk", 167, { -9.1f, 0.4f, -0.2f });
        m.tags (words ("guitar 기타 electric", kRainbows, "bodysnatchers body snatchers 바디스내처스 바디 스내처스 riff 리프 fuzz 퍼즈 fast 빠른 direct no amp console rock 록 drop d").c_str());
        m.instrument();
        const auto fuzz = m.add (0, 0, "fuzz.anvil", { { "attack", 7 }, { "guitar", 9.5f }, { "low", -2 } });
        const auto desk = m.add (0, 1, "drive.larch", { { "pre", 6 }, { "step", 2 }, { "treble", 1 }, { "middle", 5 }, { "bass", 2 } });
        const auto edge = m.add (0, 2, "filter.eq-param3", { { "lowCut", 85 }, { "midGain", 3 }, { "midFreq", 1100 }, { "highCut", 5600 } });
        const auto glow = m.spare (0, 4, "modulation.voices-chorus", { { "voices", 1 }, { "mix", 40 }, { "lowcut", 250 } });
        const auto room = m.add (0, 6, "reverb.motion-room", { { "decay", 0.4f }, { "mix", 10 } });
        m.song ("Riff", "Break", { off (fuzz), on (glow), set (room, { { "mix", 26 }, { "decay", 1.6f } }) }, "Rush", { set (fuzz, { { "attack", 9 } }), set (desk, { { "pre", 8 } }), set (edge, { { "midGain", 6 } }) });
        m.macro (1, fuzz, "attack", 3, 10); m.macro (2, edge, "highCut", 1500, 10000); m.macro (3, room, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "All I Need", "Keys: a deep pulse until it all rings", 88, { 3.7f, -0.1f, -9 });
        m.tags (words ("bass", kRainbows, "all i need 올 아이 니드 synth bass keys 건반 신스 베이스 저음 slow 느린 deep warm glockenspiel crescendo piano love song").c_str());
        const auto low = m.synth ("synth.three-osc", 0, { { "osc1_range", 2 }, { "osc1_wave", 2 }, { "osc2_range", 1 }, { "osc2_wave", 3 }, { "osc2_level", 55 }, { "osc3_level", 0 }, { "cutoff", 210 }, { "emphasis", 15 }, { "contour", 1.6f }, { "f_decay", 900 }, { "f_sustain", 30 }, { "a_attack", 12 }, { "a_sustain", 90 } });
        const auto warm = m.add (0, 1, "drive.beacon", { { "trim", 6 }, { "gain", 0 } });
        const auto ring = m.spare (0, 3, "pitch.octave-halo", { { "lower", 0 }, { "upper", 70 }, { "unison", 60 }, { "detune", 55 } });
        const auto crash = m.spare (0, 4, "drive.poppy", { { "drive", 6 }, { "bass", 6 }, { "treble", 5 } });
        const auto hall = m.add (0, 6, "reverb.twin-loop", { { "decay", 2.4f }, { "mix", 12 }, { "lowcut", 160 } });
        m.song ("Pulse", "Warmer", { set (low, { { "cutoff", 420 } }), set (hall, { { "mix", 18 } }) }, "Everything Rings", { set (low, { { "cutoff", 1500 }, { "osc3_range", 4 }, { "osc3_wave", 2 }, { "osc3_level", 60 } }), on (ring), on (crash), set (hall, { { "mix", 40 }, { "decay", 6 } }) });
        m.macro (1, low, "cutoff", 90, 3000); m.macro (2, warm, "trim", 2, 9); m.macro (3, hall, "mix", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Faust Arp", "Fingers on wood, strings that breathe with it", 122, { -5, -0.4f, -0.9f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kRainbows, "faust arp 파우스트 아프 fingerpicking 핑거피킹 아르페지오 strings 스트링 orchestra folk 포크 no amp short 짧은 곡 keys synth 건반 신스").c_str());
        m.instrument();
        m.path (1, -3);
        const auto wood = m.add (0, 0, "filter.body-blend", { { "type", 1 }, { "resonance", 45 }, { "tone", 6 } });
        m.add (0, 1, "dynamics.fet-limiter", { { "input", 4 }, { "attack", 2 }, { "release", 7 }, { "mix", 50 } });
        const auto room = m.add (0, 6, "reverb.deep-room", { { "mode", 2 }, { "decay", 0.8f }, { "mix", 14 } });
        m.link (0, 0, 1);
        const auto bows = m.add (1, 0, "utility.volume", { { "position", 0 } });
        const auto section = m.add (1, 1, "pitch.ensemble-haze", { { "wave", 2 }, { "filter", 3200 }, { "touch", 90 }, { "release", 350 } });
        m.add (1, 2, "dynamics.bow-in", { { "attack", 260 }, { "mode", 1 }, { "decay", 2500 } });
        m.add (1, 6, "reverb.deep-room", { { "mode", 3 }, { "decay", 2 }, { "mix", 35 } });
        // The strings from the keys: few players, close by, each bow heard.
        const auto keys = m.keys (2, "synth.sample-keys", { -17.3f, 0.1f, 0.3f }, { { "sound", 8 }, { "converter", 1 }, { "rate", 28000 }, { "filter", 9000 }, { "attack", 35 }, { "keyattack", 40 }, { "damping", 220 }, { "keylevel", 80 }, { "spread", 45 } });
        m.link (6, 2, 1);
        m.song ("Fingers", "Strings Breathe", { set (bows, { { "position", 100 } }), set (keys, { { "attack", 90 }, { "damping", 350 } }) }, "Fuller", { set (bows, { { "position", 100 } }), set (section, { { "wave", 6 }, { "filter", 5000 }, { "release", 900 } }), set (room, { { "mix", 24 }, { "decay", 1.6f } }), set (keys, { { "filter", 13000 }, { "damping", 600 } }) });
        m.macro (1, bows, "position"); m.macro (2, wood, "resonance"); m.macro (3, room, "mix", 0, 40);
        all.push_back (m.done());
    }
    {   // The groove is dry and stays dry; what floats behind it goes through a door of its own.
        Make m (reg, g, "House of Cards", "Soft, dry groove, clouds a long way behind", 112, { -2.7f, 0.4f, 0.2f });
        m.tags (words ("guitar 기타 electric", kRainbows, "house of cards 하우스 오브 카드 groove 그루브 clean 클린 soft 부드러운 delay 딜레이 reverb swell ambient 앰비언트 thumb").c_str());
        m.instrument();
        m.path (1, -3);
        m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 3.5f }, { "attack", 6 }, { "tone", 4 } });
        const auto amp = m.add (0, 1, "amp.even-clean", { { "gain", 4 }, { "treble", 4.5f }, { "middle", 6 }, { "bass", 5.5f } });
        m.add (0, 2, "cab.compact-112");
        m.add (0, 6, "reverb.near-air", { { "size", 1 }, { "mix", 9 } });
        m.link (3, 0, 1);
        const auto door = m.add (1, 3, "utility.volume", { { "position", 25 } });
        const auto cloud = m.add (1, 4, "delay.expanse", { { "time", 536 }, { "feedback", 60 }, { "mix", 100 }, { "mode", 2 }, { "room", 60 }, { "decay", 7 }, { "swell", 500 } });
        const auto thin = m.add (1, 6, "filter.slope-cut", { { "hpFreq", 350 }, { "lpFreq", 4200 } });
        m.song ("Dry Groove", "Clouds", { set (door, { { "position", 100 } }) }, "Collapsing", { set (door, { { "position", 100 } }), set (cloud, { { "feedback", 76 }, { "mode", 1 } }), set (thin, { { "lpFreq", 2200 } }) });
        m.macro (1, door, "position"); m.macro (2, cloud, "feedback", 20, 80); m.macro (3, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Jigsaw Falling into Place", "Fast picked acoustic that keeps climbing", 166, { -0.3f, -4.3f, -3.7f });
        m.tags (words ("guitar 기타 acoustic electric 통기타 어쿠스틱", kRainbows, "jigsaw falling into place 직소 폴링 인투 플레이스 fast 빠른 arpeggio 아르페지오 picking drive build two guitars crunch").c_str());
        m.instrument (0, -0.35f);
        m.path (1, -1, 0.45f);
        const auto wood = m.add (0, 0, "filter.acoustic-shimmer", { { "mode", 1 }, { "body", 3.5f }, { "top", 6 }, { "shimmer", 4 } });
        const auto grab = m.add (0, 1, "dynamics.lookahead-limiter", { { "threshold", -24 }, { "ratio", 10 }, { "attack", 0.3f }, { "release", 70 }, { "level", 2 } });
        const auto room = m.add (0, 6, "reverb.warm-room", { { "time", 0.6f }, { "level", 16 } });
        m.link (0, 0, 1);
        const auto second = m.add (1, 0, "utility.volume", { { "position", 0 } });
        const auto edge = m.add (1, 1, "drive.sorrel", { { "gain", 3 }, { "tone", 5.5f }, { "mode", 0 } });
        m.add (1, 2, "amp.pentode-sixty-six", { { "volume", 4.6f }, { "treble", 6 }, { "bass", 4 } });
        m.add (1, 3, "cab.chapel-212");
        m.add (1, 6, "reverb.warm-room", { { "time", 0.8f }, { "level", 20 } });
        m.song ("Picking", "Second Guitar", { set (second, { { "position", 75 } }) }, "Full Climb", { set (second, { { "position", 100 } }), set (edge, { { "gain", 6 } }), set (room, { { "level", 26 } }) });
        m.macro (1, second, "position"); m.macro (2, edge, "gain"); m.macro (3, room, "level", 0, 45); m.macro (4, grab, "threshold", -45, -10); m.macro (5, wood, "top");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Videotape", "Keys: bare piano, echoes that lose the beat", 77, { -1.6f, 0.9f, -0.5f });
        m.tags (words ("chords", kRainbows, "videotape 비디오테이프 piano 피아노 keys 건반 slow 느린 sad 슬픈 closing echo delay 딜레이 felt syncopation").c_str());
        const auto piano = m.synth ("synth.attack-and-air", -4, { { "sound", 2 }, { "cutoff", 4 }, { "tone-balance", 16 }, { "velocity", 80 }, { "chorus", 1 }, { "reverb", 1 } });
        m.add (0, 1, "dynamics.vari-mu", { { "threshold", 3.5f }, { "output", 5 } });
        const auto lose = m.spare (0, 3, "delay.euclid", { { "time", 195 }, { "steps", 13 }, { "fill", 5 }, { "feedback", 45 }, { "mix", 26 }, { "highcut", 2600 } });
        const auto deck = m.spare (0, 4, "modulation.tape-colour", { { "wow", 60 }, { "saturation", 50 }, { "speed", 0 }, { "highcut", 4500 } });
        const auto room = m.add (0, 6, "reverb.echo-chamber", { { "decay", 1.8f }, { "mix", 16 } });
        m.song ("Bare", "Losing the Beat", { on (lose) }, "On Tape", { on (lose), on (deck), set (room, { { "mix", 28 }, { "decay", 3 } }) });
        m.macro (1, piano, "cutoff", -24, 24); m.macro (2, lose, "mix", 0, 50); m.macro (3, room, "mix", 0, 50);
        all.push_back (m.done());
    }
}

void otherRecords (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // The two dead strokes belong to the second scene: the gate is open, the strings are not.
        Make m (reg, g, "Creep", "Soft arpeggio, dead strokes, then the wall", 92, { -3.2f, -1.5f, -0.7f });
        m.tags (words ("guitar 기타 electric", kPablo, "creep 크립 arpeggio 아르페지오 clean 클린 distortion 디스토션 dead notes muted chunk quiet loud ballad 발라드 grunge hit").c_str());
        m.instrument();
        const auto shake = m.add (0, 0, "modulation.crossover-tremolo", { { "speed", 5.5f }, { "depth", 18 } });
        const auto wall = m.spare (0, 1, "drive.scoria", { { "gain", 7 }, { "bass", 6.5f }, { "contour", 4 }, { "treble", 7 } });
        const auto amp = m.add (0, 2, "amp.wide-open-100", { { "gain", 4.2f }, { "treble", 6 }, { "middle", 5 }, { "bass", 4.5f } });
        m.add (0, 3, "cab.modern-412v");
        const auto two = m.spare (0, 5, "modulation.take-doubler", { { "voices", 0 }, { "wet", -1 }, { "slop", 30 } });
        const auto hall = m.add (0, 6, "reverb.motion-hall", { { "decay", 2 }, { "mix", 18 } });
        m.song ("Arpeggio", "Wall", { off (shake), on (wall), on (two), set (hall, { { "mix", 12 } }) }, "High and Alone", { set (shake, { { "depth", 45 } }), set (amp, { { "treble", 7 } }), set (hall, { { "mix", 40 }, { "decay", 4.5f } }) });
        m.macro (1, wall, "gain", 2, 10); m.macro (2, shake, "depth", 0, 70); m.macro (3, hall, "mix", 0, 55);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Anyone Can Play Guitar", "Scraped noise, then a bright careless riff", 151, { -1.6f, 0.6f, -7 });
        m.tags (words ("guitar 기타 electric", kPablo, "anyone can play guitar 애니원 캔 플레이 기타 noise 노이즈 riff 리프 crunch 크런치 indie 인디 brit pop feedback").c_str());
        m.instrument();
        const auto noise = m.spare (0, 0, "fuzz.geyser", { { "drive", 6 }, { "stab", 8.5f }, { "comp", 3 }, { "gate", 3 } });
        const auto crunch = m.add (0, 1, "drive.scoria", { { "gain", 2.5f }, { "bass", 5 }, { "contour", 2 }, { "treble", 7 } });
        const auto amp = m.add (0, 2, "amp.plate-75", { { "volume", 3.4f }, { "treble", 6.5f }, { "middle", 6 }, { "bass", 4 } });
        m.add (0, 3, "cab.plate-412");
        const auto taps = m.spare (0, 5, "delay.fuzztide", { { "time", 260 }, { "feedback", 45 }, { "delay", 34 }, { "fuzz", 45 }, { "depth", 55 } });
        const auto room = m.add (0, 6, "reverb.tiled-bath", { { "decay", 0.8f }, { "mix", 12 } });
        m.song ("Riff", "Brighter", { set (amp, { { "volume", 4 }, { "treble", 7.5f } }) }, "Scrape", { off (crunch), on (noise), on (taps), set (room, { { "mix", 30 } }) });
        m.macro (1, crunch, "gain"); m.macro (2, taps, "delay", 0, 60); m.macro (3, room, "mix", 0, 45); m.macro (4, noise, "stab");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Blow Out", "Soft brushed chords that burn at the end", 142, { -3.1f, -0.1f, -3.9f });
        m.tags (words ("guitar 기타 electric", kPablo, "blow out blowout 블로우 아웃 bossa 보사 jazz chords 재즈 코드 clean 클린 shoegaze 슈게이즈 fuzz 퍼즈 wall closing 마지막 곡").c_str());
        m.instrument();
        const auto burn = m.spare (0, 0, "fuzz.scree", { { "fuzz", 7 }, { "tone", 5 } });
        const auto amp = m.add (0, 1, "amp.velvet-low-gain", { { "gain", 4.2f }, { "treble", 5 }, { "middle", 5.5f }, { "bass", 5 } });
        m.add (0, 2, "cab.coast-112");
        const auto sweep = m.spare (0, 4, "modulation.long-range-flanger", { { "speed", 1.5f }, { "range", 7 }, { "enhance", 5 }, { "mix", 50 } });
        const auto haze = m.add (0, 6, "reverb.swirl-hall", { { "time", 2.2f }, { "level", 24 }, { "moddepth", 30 } });
        m.song ("Brushed", "Rising", { set (amp, { { "gain", 6 } }), set (haze, { { "level", 36 } }) }, "Burning", { on (burn), on (sweep), set (haze, { { "level", 60 }, { "time", 6 } }) });
        m.macro (1, amp, "gain", 2.5f, 8); m.macro (2, burn, "fuzz"); m.macro (3, haze, "level", 0, 75);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Everything in Its Right Place", "Keys: soft analog chords, voices in pieces", 124, { -2.9f, -1, 0.8f });
        m.tags (words ("chords", kKid, "everything in its right place 에브리씽 인 잇츠 라이트 플레이스 synth keys 신스 건반 prophet electric piano soft glitch 글리치 cut up opener").c_str());
        const auto keys = m.synth ("synth.five-voice", -1, { { "cutoff", 460 }, { "resonance", 1 }, { "env-amount", 3.4f }, { "shape-a", 1 }, { "width-a", 48 }, { "shape-b", 0 }, { "fine-b", 9 }, { "mix-a", 7 }, { "mix-b", 5 }, { "filter-attack", 0.01f }, { "filter-decay", 1.4f }, { "filter-sustain", 2.5f }, { "amp-attack", 0.008f }, { "amp-decay", 2 }, { "amp-sustain", 7 }, { "amp-release", 0.5f } });
        const auto pieces = m.spare (0, 2, "delay.shards", { { "time", 484 }, { "div", 4 }, { "shuffle", 70 }, { "reverse", 40 }, { "octaves", 10 }, { "feedback", 45 }, { "mix", 40 } });
        const auto deck = m.add (0, 3, "texture.twin-decks", { { "saturation", 35 }, { "blend", 40 }, { "lag", 18 }, { "wobble", 30 } });
        const auto space = m.add (0, 6, "reverb.motion-plate", { { "decay", 2.2f }, { "mix", 14 }, { "lowcut", 150 } });
        m.song ("Chords", "In Pieces", { on (pieces) }, "Opened", { on (pieces), set (keys, { { "cutoff", 1500 }, { "resonance", 2.5f } }), set (space, { { "mix", 30 }, { "decay", 5 } }) });
        m.macro (1, keys, "cutoff", 150, 5000); m.macro (2, pieces, "mix", 0, 70); m.macro (3, deck, "wobble"); m.macro (4, space, "mix", 0, 55);
        all.push_back (m.done());
    }
    {   // One riff for six minutes: it has to be rough enough to stay interesting and even enough to stand on.
        Make m (reg, g, "The National Anthem", "Bass: a rough riff that never stops; keys too", 92, { -8.1f, -0.1f, 1.2f });
        m.plays (Plays::bass, "pick drive");
        m.tags (words ("bass 베이스", kKid, "the national anthem 내셔널 앤섬 bass guitar riff 리프 fuzz 퍼즈 drive 드라이브 pick 피크 loop ondes 저음 keys synth 건반 신스").c_str());
        m.instrument();
        m.path (1, -2);
        const auto hold = m.add (0, 0, "dynamics.fet-limiter", { { "input", 6 }, { "attack", 3 }, { "release", 7 } });
        m.add (0, 1, "amp.stadium-classic", { { "gain", 5 }, { "drive", 4.5f }, { "bass", 6 }, { "middle", 5 }, { "treble", 4 } });
        m.add (0, 2, "cab.flag-b810");
        m.link (1, 0, 1);
        const auto rough = m.add (1, 1, "drive.nettle", { { "fuzz", 6.5f } });
        const auto band = m.add (1, 2, "filter.slope-cut", { { "hpFreq", 260 }, { "lpFreq", 2800 } });
        const auto wave = m.spare (1, 4, "modulation.frequency-shift", { { "freq", 3 }, { "direction", 2 }, { "mix", 50 }, { "feedback", 40 } });
        const auto room = m.add (1, 6, "reverb.motion-room", { { "decay", 0.7f }, { "mix", 16 }, { "lowcut", 200 } });
        // An ondes Martenot in idea, high above the riff: long slides, some sway, a stone room of its own. The sirens shift it too.
        const auto keys = m.keys (2, "synth.three-osc", { -17.7f, 4.5f, 2.2f }, { { "osc1_range", 4 }, { "osc1_wave", 0 }, { "osc1_level", 85 }, { "osc2_range", 3 }, { "osc2_freq", 0 }, { "osc2_wave", 0 }, { "osc2_level", 30 }, { "osc3_level", 0 }, { "osc3_range", 0 }, { "osc3_keys", 0 }, { "osc3_freq", 1.6f }, { "osc_mod", 1 }, { "wheel", 26 }, { "cutoff", 2600 }, { "emphasis", 24 }, { "contour", 0.6f }, { "f_attack", 60 }, { "f_sustain", 90 }, { "a_attack", 50 }, { "a_decay", 380 }, { "a_sustain", 100 }, { "decay_on", 1 }, { "glide", 380 }, { "glide_on", 1 }, { "priority", 2 } });
        m.link (4, 2, 1, -3);
        m.add (2, 6, "reverb.echo-chamber", { { "decay", 2.6f }, { "mix", 30 } });
        m.song ("Riff", "Rougher", { set (rough, { { "fuzz", 9 } }), lift (band, 3), set (keys, { { "osc2_level", 60 } }) }, "Sirens", { on (wave), set (room, { { "mix", 40 }, { "decay", 2.4f } }), set (keys, { { "glide", 900 }, { "wheel", 34 } }) });
        m.macro (1, rough, "fuzz"); m.macro (2, band, "lpFreq", 800, 8000); m.macro (3, wave, "mix"); m.macro (4, hold, "input", 3, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "How to Disappear Completely", "Slow strum, a sky that bends; keys too", 51, { -2.9f, -2.3f, -2.5f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kKid, "how to disappear completely 하우 투 디스어피어 컴플리틀리 strings 스트링 ondes martenot drone 드론 ambient 앰비언트 slow 느린 float dreamy keys synth 건반 신스").c_str());
        m.instrument();
        m.path (1, -3);
        const auto wood = m.add (0, 0, "filter.guitar-recast", { { "type", 6 }, { "body", 70 }, { "high", 6 } });
        m.add (0, 1, "dynamics.ota-blend", { { "blend", 85 }, { "speed", 2 } });
        const auto hall = m.add (0, 7, "reverb.long-space", { { "wet", 3 }, { "decay", 4 } });
        m.link (0, 0, 1);
        const auto door = m.add (1, 0, "utility.volume", { { "position", 40 } });
        const auto hold = m.add (1, 1, "pitch.lifted-dampers", { { "blend", 120 }, { "rise", 1500 }, { "tail", 7 }, { "capture", 1 }, { "tone", 3500 }, { "wetOnly", 1 } });
        const auto lean = m.add (1, 3, "modulation.studio-vibrato", { { "rate", 0.35f }, { "depth", 70 }, { "colour", 0 } });
        m.add (1, 6, "reverb.sky-wash", { { "decay", 12 }, { "mix", 60 }, { "lowcut", 200 } });
        // An ondes Martenot in idea: one plain wave that slides from key to key and sways a little. It leans with the sky of the guitar.
        const auto keys = m.keys (2, "synth.three-osc", { -7.7f, -2.8f, -1.8f }, { { "osc1_range", 3 }, { "osc1_wave", 0 }, { "osc1_level", 85 }, { "osc2_range", 3 }, { "osc2_freq", 0 }, { "osc2_wave", 1 }, { "osc2_level", 22 }, { "osc3_level", 0 }, { "osc3_range", 0 }, { "osc3_keys", 0 }, { "osc3_freq", 0.9f }, { "osc_mod", 1 }, { "wheel", 23 }, { "cutoff", 1500 }, { "emphasis", 14 }, { "contour", 0.8f }, { "f_attack", 80 }, { "f_sustain", 90 }, { "a_attack", 70 }, { "a_decay", 450 }, { "a_sustain", 100 }, { "decay_on", 1 }, { "glide", 150 }, { "glide_on", 1 }, { "priority", 2 } });
        m.link (3, 2, 1);
        m.song ("Strum", "The Sky", { set (door, { { "position", 100 } }), set (keys, { { "osc2_level", 40 }, { "cutoff", 2200 } }) }, "Gone", { set (door, { { "position", 100 } }), set (lean, { { "depth", 100 }, { "rate", 0.6f } }), set (hold, { { "tail", 14 } }), set (hall, { { "wet", 5 } }), set (keys, { { "glide", 420 }, { "wheel", 29 }, { "a_decay", 1200 } }) });
        m.macro (1, door, "position"); m.macro (2, lean, "depth"); m.macro (3, hall, "wet", 0, 8); m.macro (4, wood, "body");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Optimistic", "Ringing low riff, drums in the strings", 79, { -3.3f, 1.2f, -0.8f });
        m.tags (words ("guitar 기타 electric", kKid, "optimistic 옵티미스틱 riff 리프 open strings drop crunch 크런치 toms rock swing outro").c_str());
        m.instrument();
        const auto boost = m.spare (0, 0, "drive.ridge", { { "boost", 4.5f } });
        const auto amp = m.add (0, 1, "amp.touch-express", { { "volume", 4.2f }, { "treble", 5 }, { "middle", 6 }, { "bass", 4.5f }, { "presence", 4.5f } });
        m.add (0, 2, "cab.lead-112");
        const auto head = m.add (0, 4, "delay.head-rail", { { "time", 380 }, { "gap", 35 }, { "ratio", 60 }, { "feedback", 18 }, { "damp", 60 }, { "mix", 16 } });
        const auto room = m.add (0, 6, "reverb.deep-room", { { "mode", 0 }, { "decay", 1.2f }, { "mix", 20 } });
        m.song ("Low Riff", "Harder", { on (boost) }, "Swinging Out", { set (amp, { { "volume", 3.6f } }), set (head, { { "mix", 32 }, { "feedback", 36 } }), set (room, { { "mix", 32 } }) });
        m.macro (1, amp, "volume", 2.5f, 7); m.macro (2, head, "mix", 0, 45); m.macro (3, room, "mix", 0, 45); m.macro (4, boost, "boost");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Idioteque", "Keys: four cold chords over a machine", 138, { -2.8f, 6.1f, 5.1f });
        m.tags (words ("chords", kKid, "idioteque 이디오테크 synth keys 신스 건반 cold chords electronic 전자음 idm dance sample digital 디지털 winter").c_str());
        const auto cold = m.synth ("synth.wave-scan", -1, { { "sound", 9 }, { "waves-osc", 18 }, { "env1-waves", 12 }, { "scan", 1 }, { "cutoff", 1500 }, { "emphasis", 2 }, { "env1-vcf", 1 }, { "detune", 2 }, { "attack2", 25 }, { "sustain2", 85 }, { "release2", 420 }, { "width", 70 } });
        const auto grid = m.add (0, 1, "drive.grid", { { "bits", 11 }, { "rate", 16000 }, { "mix", 45 } });
        const auto echo = m.add (0, 3, "delay.converter", { { "time", 326 }, { "feedback", 34 }, { "mix", 18 }, { "bits", 10 }, { "rate", 14000 } });
        const auto hall = m.add (0, 6, "reverb.cold-clock", { { "decay", 3.5f }, { "clock", 16 }, { "mix", 20 }, { "fm", 15 }, { "am", 15 } });
        m.song ("Cold Chords", "Sharper", { set (cold, { { "waves-osc", 40 }, { "cutoff", 3200 } }), set (grid, { { "bits", 8 } }) }, "Overheating", { set (cold, { { "env1-waves", 40 }, { "cutoff", 5000 } }), set (grid, { { "rate", 7000 }, { "mix", 70 } }), set (echo, { { "mix", 30 }, { "feedback", 55 } }), set (hall, { { "mix", 36 } }) });
        m.macro (1, cold, "cutoff", 300, 8000); m.macro (2, grid, "rate", 3000, 24000); m.macro (3, hall, "mix", 0, 55);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Pyramid Song", "Keys: heavy piano chords, a sea below them", 77, { -8.1f, 0.3f, -0.4f });
        m.tags (words ("chords", kAmnesiac, "pyramid song 피라미드 송 piano 피아노 keys 건반 slow 느린 strings 스트링 swing ondes water 물 ballad 발라드 dark").c_str());
        m.path (1, -2);
        const auto piano = m.synth ("synth.attack-and-air", -3, { { "sound", 3 }, { "cutoff", -8 }, { "eq-low", 3 }, { "chorus", 1 }, { "reverb", 1 }, { "velocity", 75 } });
        m.add (0, 1, "dynamics.optical-leveler", { { "peakReduction", 3.4f } });
        const auto room = m.add (0, 6, "reverb.deep-room", { { "mode", 5 }, { "decay", 1.8f }, { "mix", 16 } });
        m.link (1, 0, 1);
        const auto sea = m.add (1, 1, "utility.volume", { { "position", 0 } });
        m.add (1, 2, "pitch.capo", { { "interval", -12 }, { "mix", 100 } });
        m.add (1, 3, "dynamics.auto-swell", { { "attack", 800 }, { "threshold", -55 } });
        const auto wave = m.add (1, 5, "reverb.night-drift", { { "mode", 0 }, { "decay", 9 }, { "mix", 85 }, { "depth", 70 }, { "filter", 4 } });
        m.song ("Chords", "The Sea", { set (sea, { { "position", 100 } }) }, "Under Water", { set (sea, { { "position", 100 } }), set (piano, { { "cutoff", -22 } }), set (wave, { { "decay", 15 } }), set (room, { { "mix", 30 } }) });
        m.macro (1, piano, "cutoff", -36, 24); m.macro (2, sea, "position"); m.macro (3, room, "mix", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "I Might Be Wrong", "Tuned-down blues riff through a small old box", 103, { -2.2f, -1.7f, 4 });
        m.tags (words ("guitar 기타 electric", kAmnesiac, "i might be wrong 아이 마잇 비 롱 riff 리프 drop d blues 블루스 slide groove dirty small amp lo-fi 로파이").c_str());
        m.instrument();
        const auto razor = m.add (0, 0, "drive.sedge", { { "drive", 3.5f }, { "sag", 5.5f } });
        const auto amp = m.add (0, 1, "amp.charlie-18", { { "volume", 6 }, { "tone", 5 } });
        m.add (0, 2, "cab.swing-112");
        const auto shake = m.spare (0, 3, "modulation.valve-bias-tremolo", { { "speed", 6 }, { "intensity", 6 } });
        const auto echo = m.spare (0, 5, "delay.dusk", { { "time", 145 }, { "intensity", 3 }, { "mix", 26 }, { "noise", 0 } });
        const auto box = m.add (0, 6, "reverb.tiled-bath", { { "decay", 0.5f }, { "mix", 10 }, { "tone", 4 } });
        m.song ("Low Riff", "Pushed", { set (razor, { { "drive", 6.5f } }), on (echo) }, "Breathing Out", { off (razor), on (shake), set (amp, { { "volume", 5 } }), set (box, { { "mix", 30 }, { "decay", 1.8f } }) });
        m.macro (1, razor, "drive"); m.macro (2, amp, "tone"); m.macro (3, box, "mix", 0, 45); m.macro (4, shake, "intensity");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Knives Out", "Two dry guitars that finish each other's lines", 137, { -1.3f, -1, 0.2f });
        m.tags (words ("guitar 기타 electric", kAmnesiac, "knives out 나이브스 아웃 arpeggio 아르페지오 clean 클린 dry interlocking jangle smiths picking 피킹 two guitars").c_str());
        m.instrument (0, -0.4f);
        m.path (1, -2, 0.45f);
        const auto squeeze = m.add (0, 0, "dynamics.ota-squash", { { "sustain", 3.5f }, { "attack", 4 }, { "mix", 80 } });
        const auto amp = m.add (0, 1, "amp.full-range-clean", { { "gain", 3.8f }, { "treble", 6 }, { "middle", 6 }, { "bass", 4 } });
        m.add (0, 2, "cab.plain-212");
        const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.5f }, { "level", 20 } });
        m.link (3, 0, 1);
        const auto other = m.add (1, 3, "utility.volume", { { "position", 60 } });
        const auto late = m.add (1, 4, "delay.clear", { { "time", 219 }, { "feedback", 0 }, { "mix", 100 }, { "width", 0 }, { "highcut", 8000 } });
        m.add (1, 5, "filter.eq-tilt", { { "tilt", 2 } });
        m.add (1, 6, "reverb.off-mic", { { "time", 0.5f }, { "level", 20 } });
        m.song ("Answering", "Closer", { set (other, { { "position", 100 } }), set (late, { { "time", 109 } }) }, "In the Hall", { set (other, { { "position", 100 } }), set (late, { { "time", 438 } }), set (room, { { "time", 2.6f }, { "level", 36 } }) });
        m.macro (1, other, "position"); m.macro (2, late, "time", 60, 700); m.macro (3, amp, "treble"); m.macro (4, squeeze, "sustain");
        all.push_back (m.done());
    }
    {   // Quiet for two minutes, then everything at once. Between the two scenes lie some twenty decibels of gain.
        Make m (reg, g, "2 + 2 = 5", "Nervous picking, then it goes off", 75, { -4.1f, 1.4f, 0.7f });
        m.tags (words ("guitar 기타 electric", kThief, "2 + 2 = 5 two and two always makes a five 2+2=5 투 플러스 투 arpeggio 아르페지오 odd time 7/8 distortion 디스토션 explosive punk 펑크 quiet loud").c_str());
        m.instrument();
        const auto off_ = m.spare (0, 0, "drive.flint", { { "distortion", 5.5f }, { "filter", 3.5f } });
        const auto amp = m.add (0, 1, "amp.pictorial-80", { { "volume", 4.2f }, { "treble", 5.5f }, { "bass", 4.5f }, { "drive", 5 }, { "fac", 2 } });
        m.add (0, 2, "cab.slab-412");
        const auto tick = m.add (0, 4, "delay.euclid", { { "time", 100 }, { "steps", 7 }, { "fill", 3 }, { "feedback", 15 }, { "mix", 16 }, { "highcut", 3500 } });
        const auto room = m.add (0, 6, "reverb.motion-room", { { "decay", 0.8f }, { "mix", 14 } });
        m.song ("Nervous", "Goes Off", { on (off_), off (tick), set (amp, { { "volume", 6.2f } }) }, "Still Running", { on (off_, { { "distortion", 7.5f }, { "filter", 2.5f } }), off (tick), set (amp, { { "volume", 7.2f } }), set (room, { { "mix", 24 }, { "decay", 1.4f } }) });
        m.macro (1, off_, "distortion"); m.macro (2, amp, "volume", 3, 8.5f); m.macro (3, tick, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "There, There", "Thudding dark riff, a lead that breaks loose", 63, { -7.3f, 0.6f, -2.4f });
        m.tags (words ("guitar 기타 electric", kThief, "there there 데어 데어 riff 리프 toms dark 어두운 lead solo 리드 솔로 fuzz tremolo boogeyman sirens").c_str());
        m.instrument();
        const auto dark = m.add (0, 0, "filter.tone-contour", { { "type", 0 }, { "low", 6 }, { "high", -14 } });
        const auto loose = m.spare (0, 1, "drive.boulder", { { "drive", 6 }, { "low", 4 }, { "high", 6 }, { "sustain", 7 }, { "fuzz", 1 }, { "fuzz-level", 5 } });
        const auto amp = m.add (0, 2, "amp.high-pass-tweed", { { "gain", 3 }, { "master", 6 }, { "treble", 5 }, { "middle", 6.5f }, { "hpf", 2 } });
        m.add (0, 3, "cab.tweed-410");
        const auto echo = m.add (0, 5, "delay.reel", { { "time", 238 }, { "heads", 4 }, { "feedback", 26 }, { "mix", 20 } });
        const auto plate = m.add (0, 7, "reverb.studio-plate", { { "decay", 1.8f }, { "mix", 18 } });
        m.song ("Thud", "Ringing Chords", { off (dark), set (amp, { { "gain", 3.8f } }) }, "Breaking Loose", { off (dark), on (loose), set (echo, { { "mix", 30 }, { "feedback", 40 } }), set (plate, { { "mix", 26 } }) });
        m.macro (1, amp, "gain", 3, 9); m.macro (2, loose, "drive"); m.macro (3, echo, "mix", 0, 45); m.macro (4, dark, "high", -40, 10);
        all.push_back (m.done());
    }
    {   // The solo is made of what was just played, cut and put back in the wrong order.
        Make m (reg, g, "Go to Sleep", "Odd-time acoustic riff, a lead in splinters", 80.5, { 1.5f, -6.7f, -7.1f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kThief, "go to sleep little man being erased 고 투 슬립 odd time riff 리프 glitch 글리치 stutter granular solo folk").c_str());
        m.instrument();
        const auto wood = m.add (0, 0, "filter.acoustic-mic", { { "type", 3 }, { "bass", 10 }, { "middle", 4 }, { "middleFreq", 1200 }, { "presence", 4 } });
        const auto splinter = m.spare (0, 2, "delay.graindrift", { { "time", 180 }, { "grain", 55 }, { "param", 80 }, { "feedback", 55 }, { "mix", 60 }, { "mode", 3 } });
        const auto amp = m.spare (0, 3, "amp.pentode-tweed-15", { { "volume", 5.5f }, { "tone", 6.5f } });
        const auto cab = m.spare (0, 4, "cab.tweed-112");
        const auto room = m.add (0, 6, "reverb.small-space", { { "wet", 2.2f }, { "decay", 0.6f } });
        m.song ("Riff", "Amp Joins", { on (amp), on (cab) }, "Splinters", { on (amp), on (cab), on (splinter), set (room, { { "wet", 3.5f }, { "decay", 1.2f } }) });
        m.macro (1, wood, "bass"); m.macro (2, splinter, "mix"); m.macro (3, room, "wet", 0, 6); m.macro (4, splinter, "param");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Myxomatosis", "Bass: a fat, sick synth riff, also from keys", 99, { -5.1f, 4, 1.7f });
        m.plays (Plays::bass, "finger drive");
        m.tags (words ("bass 베이스", kThief, "myxomatosis 믹소마토시스 bass guitar synth 신스 베이스 fuzz 퍼즈 riff 리프 odd accents fat heavy 저음 finger 핑거 keys 건반").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 } });
        const auto lines = m.add (0, 1, "pitch.four-lines", { { "sub", 5 }, { "string", 3 }, { "octave", 2 }, { "square", 8 }, { "start", 1300 }, { "stop", 420 }, { "rate", 260 }, { "resonance", 45 } });
        const auto sick = m.add (0, 2, "drive.kelp", { { "gain", 5 }, { "balance", 6 }, { "low", 6 }, { "high", 4 } });
        const auto lean = m.spare (0, 3, "modulation.still-detune", { { "detune", -22 }, { "mix", 50 }, { "lowcut", 120 }, { "width", 80 } });
        m.add (0, 4, "cab.power-b410");
        const auto room = m.add (0, 6, "reverb.motion-room", { { "decay", 0.4f }, { "mix", 8 }, { "lowcut", 220 } });
        // The riff on a synthesizer: three oscillators that disagree, an octave of floor, and a bass distortion behind them.
        const auto keys = m.keys (1, "synth.three-osc", { 16.7f, 1.2f, 2 }, { { "osc1_range", 3 }, { "osc1_wave", 2 }, { "osc1_level", 90 }, { "osc2_range", 3 }, { "osc2_freq", 0.22f }, { "osc2_wave", 2 }, { "osc2_level", 90 }, { "osc3_range", 2 }, { "osc3_freq", -0.12f }, { "osc3_wave", 4 }, { "osc3_level", 75 }, { "feedback", 25 }, { "cutoff", 850 }, { "emphasis", 24 }, { "contour", 1.6f }, { "f_attack", 1 }, { "f_decay", 420 }, { "f_sustain", 45 }, { "a_attack", 1 }, { "a_decay", 500 }, { "a_sustain", 90 }, { "glide", 25 }, { "glide_on", 1 }, { "priority", 2 }, { "drift", 80 } });
        const auto dirt = m.add (1, 1, "drive.low-dist", { { "drive", 55 } }, true, -6.8f);
        m.link (6, 1, 0, -6);
        m.song ("Riff", "Sicker", { on (lean), set (sick, { { "gain", 7.5f } }), set (keys, { { "osc2_freq", 0.4f }, { "osc3_freq", -0.3f }, { "cutoff", 1200 } }), set (dirt, { { "drive", 80 } }) }, "Hollow", { set (lines, { { "sub", 0 }, { "octave", 7 }, { "start", 2600 } }), set (room, { { "mix", 22 } }), set (keys, { { "osc1_wave", 3 }, { "osc2_wave", 3 }, { "osc2_range", 4 }, { "osc3_level", 0 }, { "cutoff", 1900 } }) });
        m.macro (1, lines, "square"); m.macro (2, sick, "gain"); m.macro (3, lean, "detune", -50, 0); m.macro (4, room, "mix", 0, 30);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Lotus Flower", "Bass: soft, tight loop that carries it all", 64, { 9, -2.4f, -1.3f });
        m.plays (Plays::bass, "finger");
        m.tags (words ("bass 베이스", kLimbs, "lotus flower 로터스 플라워 연꽃 bass guitar loop 루프 groove 그루브 synth-like round soft finger 핑거 dance keys synth 건반 신스").c_str());
        m.instrument();
        const auto loop = m.add (0, 0, "dynamics.low-control", { { "ratio", 2 }, { "attack", 6 }, { "release", 110 }, { "mix", 100 }, { "tone", 0 } });
        const auto sub = m.add (0, 1, "pitch.twin-sub", { { "dry", 7 }, { "growl", 1 }, { "girth", 4 }, { "mid", 0 } });
        const auto lid = m.add (0, 2, "filter.env-ladder", { { "amount", 4 }, { "cutoff", 4.4f }, { "resonance", 2.5f }, { "drive", 2 }, { "poles", 1 }, { "speed", 1 }, { "level", 12 } });
        const auto wide = m.spare (0, 4, "filter.bass-chorus", { { "rate", 0.35f }, { "depth", 50 }, { "effect", 60 }, { "layout", 2 } });
        const auto room = m.add (0, 6, "reverb.small-space", { { "wet", 1 }, { "decay", 0.4f }, { "locut", 6 } });
        // The same round loop from a synthesizer: two plain waves an octave apart under a low lid.
        const auto keys = m.keys (1, "synth.three-osc", { -8.7f, -1.1f, 5.1f }, { { "osc1_range", 3 }, { "osc1_wave", 0 }, { "osc1_level", 90 }, { "osc2_range", 3 }, { "osc2_freq", 0.03f }, { "osc2_wave", 3 }, { "osc2_level", 28 }, { "osc3_range", 2 }, { "osc3_wave", 0 }, { "osc3_level", 55 }, { "cutoff", 230 }, { "emphasis", 12 }, { "contour", 1.7f }, { "f_attack", 4 }, { "f_decay", 260 }, { "f_sustain", 20 }, { "a_attack", 4 }, { "a_decay", 420 }, { "a_sustain", 70 }, { "priority", 2 } });
        m.link (6, 1, 0, -6);
        m.song ("Loop", "Opening", { set (lid, { { "cutoff", 6 } }), on (wide), set (keys, { { "cutoff", 420 }, { "osc2_level", 45 } }) }, "Thin", { set (sub, { { "girth", 0 }, { "growl", 4 } }), set (lid, { { "amount", 7 }, { "resonance", 5 } }), set (room, { { "wet", 2.4f } }), set (keys, { { "osc3_level", 0 }, { "cutoff", 520 }, { "emphasis", 38 }, { "contour", 2.4f } }) });
        m.macro (1, lid, "cutoff"); m.macro (2, sub, "girth"); m.macro (3, loop, "input", 0, 18); m.macro (4, room, "wet", 0, 4);
        all.push_back (m.done());
    }
    {   // Tap the wood once and keep tapping: the machine repeats it, the hands go on above.
        Make m (reg, g, "Give Up the Ghost", "Tapped acoustic and what it leaves in the air", 80, { -6.7f, -1.9f, -1.8f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kLimbs, "give up the ghost 기브 업 더 고스트 loop 루프 tap 탭 echo fingerpicking 핑거 quiet 조용한 ghost folk").c_str());
        m.instrument();
        const auto wood = m.add (0, 0, "filter.acoustic-recast", { { "body", 80 }, { "low", 6 }, { "high", -6 } });
        const auto tap = m.add (0, 1, "filter.attack-enhancer", { { "sens", 70 }, { "low", 55 }, { "high", 25 }, { "lowFreq", 90 } });
        const auto leave = m.add (0, 3, "delay.sixtyfour", { { "length", 2400 }, { "taps", 5 }, { "taper", 55 }, { "slurm", 45 }, { "tone", -40 }, { "mix", 20 } });
        const auto ghost = m.spare (0, 4, "pitch.candy-spiral", { { "pitch", 2 }, { "magic", 45 }, { "primary", 50 }, { "secondary", 20 }, { "dry", 100 }, { "tone", 3500 }, { "level", -2 } });
        const auto hall = m.add (0, 6, "reverb.four-climates", { { "decay", 4 }, { "damp", 55 }, { "program", 0 }, { "mix", 24 } });
        m.song ("Tap and Pick", "In the Air", { set (leave, { { "mix", 36 }, { "taps", 9 } }) }, "Ghosts", { on (ghost), set (leave, { { "mix", 40 }, { "taps", 13 } }), set (hall, { { "mix", 42 }, { "decay", 8 } }) });
        m.macro (1, leave, "mix", 0, 55); m.macro (2, tap, "low"); m.macro (3, hall, "mix", 0, 60); m.macro (4, wood, "body");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Burn the Witch", "Keys: struck strings in a hurry", 149, { 4.5f, 0, -4.3f });
        m.tags (words ("ostinato", kPool, "burn the witch 번 더 위치 마녀 strings 스트링 현악 col legno keys 건반 orchestra 오케스트라 nervous eighths sampler panic").c_str());
        const auto bows = m.synth ("synth.sample-keys", -4, { { "sound", 8 }, { "rate", 24000 }, { "filter", 8000 }, { "attack", 0.5f }, { "start", 8 }, { "damping", 60 }, { "keylevel", 85 }, { "sustain", 40 }, { "decay", 0.25f } });
        const auto strike = m.add (0, 1, "filter.attack-enhancer", { { "sens", 65 }, { "low", 25 }, { "high", 60 }, { "highFreq", 3000 } });
        const auto more = m.spare (0, 2, "modulation.take-doubler", { { "voices", 2 }, { "wet", -4 }, { "slop", 45 }, { "width", 100 } });
        const auto room = m.add (0, 5, "reverb.deep-room", { { "mode", 3 }, { "decay", 1 }, { "mix", 18 }, { "lowcut", 120 } });
        m.song ("Struck", "Whole Section", { on (more), set (bows, { { "filter", 11000 } }) }, "Bowed at Last", { on (more), set (bows, { { "start", 0 }, { "attack", 60 }, { "sustain", 100 }, { "damping", 400 } }), set (strike, { { "high", 20 } }), set (room, { { "decay", 2.4f }, { "mix", 28 } }) });
        m.macro (1, strike, "high"); m.macro (2, bows, "damping", 20, 900); m.macro (3, room, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Daydreaming", "Keys: slow piano rounds, time turned back", 69, { -5.2f, 0.5f, 0.3f });
        m.tags (words ("chords", kPool, "daydreaming 데이드리밍 piano 피아노 keys 건반 waltz ambient 앰비언트 reverse 리버스 strings slow 느린 dream 꿈 tape").c_str());
        const auto piano = m.synth ("synth.attack-and-air", -4, { { "sound", 2 }, { "cutoff", 4 }, { "tone-balance", 8 }, { "velocity", 80 }, { "chorus", 1 }, { "reverb", 1 } });
        const auto worn = m.add (0, 1, "texture.rental-tape", { { "wow", 30 }, { "flutter", 18 }, { "saturate", 25 }, { "failure", 0 }, { "machine", 0 }, { "noise", 0 } });
        const auto back = m.add (0, 3, "delay.backhand", { { "time", 870 }, { "feedback", 25 }, { "mix", 16 }, { "filter", 40 } });
        const auto halo = m.add (0, 6, "reverb.vast-nave", { { "decay", 4.5f }, { "mix", 18 }, { "vector", 0 } });
        m.song ("Rounds", "Turned Back", { set (back, { { "mix", 40 }, { "feedback", 42 } }) }, "Falling Asleep", { set (piano, { { "cutoff", -14 }, { "tone-balance", -14 } }), set (worn, { { "wow", 65 } }), set (back, { { "mix", 34 } }), set (halo, { { "mix", 40 }, { "decay", 10 } }) });
        m.macro (1, back, "mix", 0, 60); m.macro (2, worn, "wow"); m.macro (3, halo, "mix", 0, 55); m.macro (4, piano, "cutoff", -30, 24);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Identikit", "Dry muted line, a solo that comes apart", 75.5, { -8.9f, 0.3f, -1 });
        m.tags (words ("guitar 기타 electric", kPool, "identikit 아이덴티킷 muted 뮤트 dry groove solo 솔로 filter 필터 glitch broken choir").c_str());
        m.instrument();
        const auto pinch = m.add (0, 0, "dynamics.fet-limiter", { { "input", 6 }, { "attack", 5 }, { "release", 8 } });
        const auto apart = m.spare (0, 1, "filter.dice", { { "freq", 5.5f }, { "q", 6 }, { "speed", 9 }, { "range", 6 }, { "mix", 70 } });
        const auto dirt = m.spare (0, 2, "drive.fray", { { "gain", 6.5f }, { "starve", 5 }, { "sensitivity", 6 } });
        const auto amp = m.add (0, 3, "amp.twin-voice-15", { { "volume1", 4.2f }, { "tone", 6 }, { "cut", 3 } });
        m.add (0, 4, "cab.junior-112");
        const auto chamber = m.add (0, 6, "reverb.six-chambers", { { "mode", 0 }, { "time", 0.7f }, { "fx", -13 }, { "freq", 45 } });
        m.song ("Muted Line", "Open Chords", { set (amp, { { "volume1", 5.2f } }), set (chamber, { { "fx", -8 }, { "time", 1.8f } }) }, "Coming Apart", { on (dirt), on (apart), set (chamber, { { "fx", -9 } }) });
        m.macro (1, pinch, "input", 3, 8); m.macro (2, apart, "speed", 1, 18); m.macro (3, chamber, "fx", -40, 0); m.macro (4, dirt, "gain");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Present Tense", "Bossa picking alone in a tall, empty room", 92, { -4.5f, -0.7f, 0.1f });
        m.tags (words ("guitar 기타 nylon acoustic 나일론 클래식 통기타 어쿠스틱", kPool, "present tense 프레젠트 텐스 bossa 보사노바 fingerpicking 핑거 arpeggio 아르페지오 reverb 공간 lonely dance clean 클린").c_str());
        m.instrument();
        const auto nylon = m.add (0, 0, "filter.guitar-recast", { { "type", 5 }, { "body", 85 }, { "low", 4 }, { "high", -22 } });
        m.add (0, 1, "dynamics.photo-sustain", { { "sustain", 3 }, { "attack", 3 } });
        const auto thumb = m.add (0, 2, "filter.eq-twinshelf", { { "lowGain", 2 }, { "lowFreq", 180 }, { "highGain", 2 }, { "highFreq", 2800 } });
        const auto tall = m.add (0, 5, "reverb.tomorrow-hall", { { "mode", 4 }, { "decay", 3.4f }, { "echomode", 0 }, { "mix", 26 } });
        const auto voices = m.spare (0, 6, "reverb.interval-tank", { { "decay", 6 }, { "pitch1", 12 }, { "pitch2", 7 }, { "pitchmix", 35 }, { "mix", 26 } });
        m.song ("Alone", "Closer", { set (tall, { { "mix", 12 } }), set (nylon, { { "high", -10 } }) }, "Voices in the Room", { on (voices), set (tall, { { "mix", 36 }, { "decay", 6 } }) });
        m.macro (1, tall, "mix", 0, 55); m.macro (2, nylon, "body"); m.macro (3, thumb, "lowGain", -8, 8); m.macro (4, tall, "decay", 0.8f, 12);
        all.push_back (m.done());
    }
    {   // Several pianos that do not listen to each other: grains of the same struck strings, thrown about in time.
        Make m (reg, g, "True Love Waits", "Keys: several pianos that lose each other", 55, { -6.7f, 0.7f, -0.8f });
        m.tags (words ("pad cloud", kPool, "true love waits 트루 러브 웨이츠 piano 피아노 keys 건반 slow 느린 sad 슬픈 scattered granular closing 마지막 곡 ballad 발라드").c_str());
        const auto strewn = m.synth ("synth.cloud-keys", -6, { { "sound", 13 }, { "size", 520 }, { "density", 7 }, { "clock", 1 }, { "spray", 180 }, { "scan", 6 }, { "position", 4 }, { "panspray", 90 }, { "attack", 4 }, { "release", 1600 }, { "lowpass", 5200 } });
        const auto dust = m.add (0, 1, "texture.dusty-groove", { { "speed", 0.7f }, { "flutter", 35 }, { "hiss", 0 }, { "crackle", 0 }, { "color", 2 }, { "blend", 70 } });
        const auto room = m.add (0, 5, "reverb.echo-chamber", { { "decay", 2.6f }, { "mix", 24 } });
        m.song ("One Piano", "Two", { set (strewn, { { "spray", 480 }, { "density", 11 } }) }, "Lost", { set (strewn, { { "spray", 1200 }, { "density", 14 }, { "size", 800 } }), set (room, { { "mix", 40 }, { "decay", 4.5f } }) });
        m.macro (1, strewn, "spray", 0, 1500); m.macro (2, strewn, "lowpass", 1500, 12000); m.macro (3, room, "mix", 0, 60); m.macro (4, dust, "flutter");
        all.push_back (m.done());
    }
}

// What was left of Kid A: with it the record is complete.
void kidA (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "Kid A", "Keys: a toy lullaby through a machine's throat", 113, { 8.6f, 4.6f, 1.1f });
        m.tags (words ("bells", kKid, "kid a 키드 에이 title track keys 건반 music box 오르골 lullaby 자장가 vocoder robot toy 장난감 electronic 전자음").c_str());
        const auto toy = m.synth ("synth.six-op", -3, { { "sound", 20 }, { "modulation", 60 }, { "detune", 4 }, { "release", 0.8f }, { "velocity", 80 } });
        const auto throat = m.add (0, 1, "filter.tube-talk", { { "start", 2 }, { "end", 4 }, { "speed", 0.6f }, { "auto", 1 }, { "mix", 35 } });
        const auto crumb = m.add (0, 3, "delay.converter", { { "time", 246 }, { "feedback", 34 }, { "bits", 6 }, { "rate", 7000 }, { "tone", 4500 }, { "mix", 16 } });
        const auto nursery = m.add (0, 6, "reverb.small-space", { { "wet", 2.4f }, { "decay", 0.8f } });
        m.song ("Toy", "Throat", { set (throat, { { "mix", 80 } }) }, "Dismantled", { set (toy, { { "modulation", 130 }, { "decay", 0.5f } }), set (crumb, { { "mix", 34 }, { "feedback", 55 } }), set (nursery, { { "wet", 4 }, { "decay", 1.6f } }) });
        m.macro (1, throat, "mix"); m.macro (2, crumb, "mix", 0, 45); m.macro (3, nursery, "wet", 0, 6); m.macro (4, toy, "modulation", 20, 160);
        all.push_back (m.done());
    }
    {   // Nobody plays a note that begins. One chord is caught and turned over for as long as one likes.
        Make m (reg, g, "Treefingers", "One chord stretched until nobody plays it", 69, { -1.3f, 0.6f, 8.5f });
        m.tags (words ("guitar 기타 electric", kKid, "treefingers 트리핑거스 ambient 앰비언트 drone 드론 instrumental 연주곡 stretch granular freeze still 고요한").c_str());
        m.instrument();
        const auto rise = m.add (0, 0, "dynamics.auto-swell", { { "attack", 1400 }, { "threshold", -54 }, { "decay", 1500 } });
        const auto grains = m.add (0, 1, "delay.aura", { { "spreadtime", 60 }, { "feedback", 70 }, { "effect", 80 }, { "direct", 20 }, { "tone", -12 } });
        const auto dark = m.add (0, 3, "filter.slope-cut", { { "hpFreq", 110 }, { "lpFreq", 2600 } });
        const auto tree = m.add (0, 6, "reverb.umbra", { { "decay", 16 }, { "pitcha", 0 }, { "pitchb", -12 }, { "crush", 0 }, { "multiply", 0 }, { "mix", 62 }, { "filter", -20 } });
        m.song ("Still", "Light Moves", { set (dark, { { "lpFreq", 5200 } }) }, "Roots", { set (rise, { { "attack", 3000 } }), set (dark, { { "lpFreq", 1300 } }), set (tree, { { "mix", 82 }, { "decay", 28 } }) });
        m.macro (1, dark, "lpFreq", 600, 8000); m.macro (2, tree, "mix", 20, 95); m.macro (3, rise, "attack", 50, 5000); m.macro (4, grains, "feedback", 20, 85);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "In Limbo", "Circling arpeggio with no floor under it", 90, { -7.7f, 2.1f, 0.2f });
        m.tags (words ("guitar 기타 electric", kKid, "in limbo 인 림보 arpeggio 아르페지오 circling polyrhythm 3 against 4 clean 클린 lost sea 바다 dizzy").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.smooth-talker-open", { { "gain", 3.8f }, { "treble", 5.5f }, { "middle", 5 }, { "bass", 4 } });
        m.add (0, 1, "cab.cast-112");
        const auto circle = m.add (0, 3, "delay.taps", { { "time", 1185 }, { "count", 1 }, { "feedback", 30 }, { "mix", 26 }, { "diffusion", 15 } });
        const auto dizzy = m.add (0, 4, "modulation.endless-phaser", { { "speed", 0.12f }, { "feedback", 30 }, { "direction", 1 }, { "mix", 36 } });
        const auto fog = m.add (0, 6, "reverb.long-space", { { "wet", 2.6f }, { "decay", 3 }, { "hicut", 3 } });
        m.song ("Circling", "Floor", { off (dizzy), set (amp, { { "gain", 5 } }), set (circle, { { "mix", 14 } }) }, "Lost at Sea", { set (circle, { { "mix", 40 }, { "feedback", 50 } }), set (dizzy, { { "mix", 55 }, { "speed", 0.4f } }), set (fog, { { "wet", 5 } }) });
        m.macro (1, circle, "mix", 0, 55); m.macro (2, dizzy, "speed", 0.02f, 1.5f); m.macro (3, fog, "wet", 0, 8); m.macro (4, amp, "gain", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Morning Bell", "Keys: dry electric piano in five", 142, { -4.5f, -2.3f, 2.9f });
        m.tags (words ("chords", kKid, "morning bell 모닝 벨 electric piano 일렉트릭 피아노 keys 건반 five four 5/4 dry anxious drum machine").c_str());
        const auto piano = m.synth ("synth.six-op", -2, { { "sound", 2 }, { "modulation", 95 }, { "detune", 1 }, { "velocity", 110 }, { "release", 0.7f } });
        const auto speaker = m.add (0, 1, "amp.pocket-tweed", { { "volume", 3.6f } });
        m.add (0, 2, "cab.tweed-108");
        const auto shake = m.add (0, 3, "modulation.studio-tremolo", { { "rate", 6.2f }, { "depth", 22 }, { "wave", 0 } });
        const auto bell = m.spare (0, 5, "pitch.scale-pair", { { "shift1", 9 }, { "shift2", 11 }, { "key", 0 }, { "scale", 0 } });
        const auto room = m.add (0, 6, "reverb.motion-room", { { "decay", 0.5f }, { "mix", 14 } });
        m.song ("Five", "Pressed", { set (speaker, { { "volume", 5.6f } }) }, "Bells", { on (bell), set (shake, { { "depth", 50 } }), set (room, { { "mix", 32 }, { "decay", 1.8f } }) });
        m.macro (1, speaker, "volume", 2, 8); m.macro (2, shake, "depth"); m.macro (3, room, "mix", 0, 45); m.macro (4, piano, "modulation", 30, 160);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Motion Picture Soundtrack", "Keys: harmonium, then harps and angels", 94, { 0.5f, -0.5f, -1.8f });
        m.tags (words ("pad", kKid, "motion picture soundtrack 모션 픽처 사운드트랙 harmonium 하모니움 organ 오르간 keys 건반 harp 하프 choir 합창 closing 마지막 곡 slow sad").c_str());
        m.path (1, -4);
        const auto bellows = m.synth ("synth.partial-bank", -5, { { "sound", 5 }, { "bright", 34 }, { "even-odd", 15 }, { "ff-depth", 20 }, { "detune", 8 }, { "balance", 30 }, { "attack", 90 }, { "sustain", 100 }, { "release", 260 }, { "vibrato", 4 } });
        const auto wood = m.add (0, 1, "filter.eq-tilt", { { "tilt", -2 }, { "center", 600 } });
        const auto parlor = m.add (0, 6, "reverb.deep-room", { { "mode", 1 }, { "decay", 1.4f }, { "mix", 18 } });
        m.link (1, 0, 1);
        const auto door = m.add (1, 1, "utility.volume", { { "position", 0 } });
        const auto harp = m.add (1, 2, "delay.arpeggio", { { "time", 250 }, { "int1", 12 }, { "int2", 7 }, { "feedback", 45 }, { "mix", 90 }, { "tone", 7000 } });
        m.add (1, 5, "reverb.octave-sky", { { "mix", 60 }, { "feedback", 66 }, { "lowcut", 300 } });
        m.song ("Harmonium", "Harps", { set (door, { { "position", 80 } }) }, "Angels", { set (door, { { "position", 100 } }), set (harp, { { "feedback", 62 } }), set (bellows, { { "bright", 60 } }), set (parlor, { { "mix", 34 }, { "decay", 3 } }) });
        m.macro (1, door, "position"); m.macro (2, bellows, "bright", 8, 100); m.macro (3, parlor, "mix", 0, 50); m.macro (4, wood, "tilt");
        all.push_back (m.done());
    }
}
} // namespace radiohead_songs

void radioheadSongs (const mr::Registry& registry, std::vector<StarterRig>& all)
{
    radiohead_songs::bends (registry, all);
    radiohead_songs::okComputer (registry, all);
    radiohead_songs::inRainbows (registry, all);
    radiohead_songs::otherRecords (registry, all);
    radiohead_songs::kidA (registry, all);
}
