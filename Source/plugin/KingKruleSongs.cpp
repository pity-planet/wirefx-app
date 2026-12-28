// King Krule beyond the first nine (SongRigs.cpp): the rest of 6 Feet Beneath the Moon, The OOZ and Space Heavy, and songs
// of Man Alive!. Dark chords, springs, tape, low strings; the rooms are small and wet, the drive is torn, not smooth.
// The two spoken pieces on The OOZ have no part to play and no preset.
//
// Starting points, no claim of what was used. Tempo: see RadioheadSongs.cpp and Kit/evidence/31-presets.md.
#include "RigMaker.h"

void kingKruleSongs (const mr::Registry&, std::vector<StarterRig>&);

namespace krule_songs
{
using namespace rigs;
const char* const g = "King Krule";

std::string words (const char* first, const char* album, const char* own) { return std::string (first) + " king krule kingkrule archy marshall 킹 크룰 킹크룰 아치 마샬 " + album + " " + own; }
const char* const kFeet = "zoo kid 6 feet beneath the moon six feet beneath the moon 식스 피트 비니스 더 문 2013", * const kOoz = "the ooz 더 우즈 디 우즈 2017", * const kMan = "man alive 맨 얼라이브 2020", * const kSpace = "space heavy 스페이스 헤비 2023";

void sixFeet (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "Border Line", "Bright off-beat chops, wet at the edges", 100, { -3.5f, 0.6f, 1 });
        m.tags (words ("guitar 기타 electric", kFeet, "border line borderline 보더 라인 off-beat chop 커팅 bright 밝은 clean 클린 spring 스프링 swing jazz").c_str());
        m.instrument();
        const auto snap = m.add (0, 0, "dynamics.shunt-jfet", { { "sustain", 4.5f }, { "attack", 5 } });
        const auto amp = m.add (0, 1, "amp.black-panel-pro", { { "volume", 4.2f }, { "treble", 6.5f }, { "bass", 3 } });
        m.add (0, 2, "cab.stage-212k");
        const auto coil = m.add (0, 5, "reverb.combo-spring", { { "time", 1.6f }, { "level", 30 }, { "lowcut", 200 } });
        const auto lag = m.spare (0, 4, "delay.dusk", { { "time", 180 }, { "intensity", 3 }, { "mix", 24 }, { "noise", 0 } });
        m.song ("Chops", "Strummed", { set (amp, { { "volume", 5.4f } }), set (coil, { { "level", 22 } }) }, "Left Hanging", { on (lag), set (coil, { { "level", 50 }, { "time", 3.2f } }) });
        m.macro (1, amp, "volume", 2.5f, 8); m.macro (2, coil, "level", 0, 65); m.macro (3, snap, "sustain"); m.macro (4, lag, "mix", 0, 45);
        all.push_back (m.done());
    }
    {   // The echo is a sixteenth late on purpose: it falls over the next stroke instead of filling the gap.
        Make m (reg, g, "Has This Hit?", "Jagged strum that trips over its echo", 82, { -9.9f, 1.4f, 3.7f });
        m.tags (words ("guitar 기타 electric", kFeet, "has this hit 해즈 디스 힛 jagged strum 스트럼 echo 에코 delay 딜레이 trip hop edge breakup 크런치 angry").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.wide-tweed", { { "volumeb", 4.8f }, { "tone", 6.5f } });
        m.add (0, 1, "cab.tweed-112");
        const auto trip = m.add (0, 3, "delay.nightbucket", { { "time", 205 }, { "regen", 34 }, { "mix", 34 }, { "bright", 1 }, { "mod", 0 } });
        const auto dull = m.spare (0, 4, "filter.slope-cut", { { "hpFreq", 200 }, { "lpFreq", 1900 } });
        const auto brick = m.add (0, 6, "reverb.motion-room", { { "decay", 0.8f }, { "mix", 18 } });
        m.song ("Jagged", "Shouted", { set (amp, { { "volumeb", 7 } }), set (trip, { { "mix", 22 } }) }, "Through the Door", { on (dull), set (trip, { { "regen", 58 }, { "mix", 46 } }), set (brick, { { "decay", 1.6f }, { "mix", 34 } }) });
        m.macro (1, amp, "volumeb", 3, 9); m.macro (2, trip, "mix", 0, 55); m.macro (3, trip, "regen", 0, 65); m.macro (4, brick, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Foreign 2", "Muted guitar out of a broken radio", 127, { -6.9f, 1.6f, 0.1f });
        m.tags (words ("guitar 기타 electric", kFeet, "foreign 2 포린 투 radio 라디오 lo-fi 로파이 beat hip hop 힙합 muted sample narrow broken").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.fet-limiter", { { "input", 6 }, { "attack", 4 }, { "release", 8 }, { "ratio", 2 } });
        const auto radio = m.add (0, 1, "texture.curiosity-cabinet", { { "engine", 0 }, { "bandwidth", 42 }, { "modulation", 40 }, { "destruct", 32 }, { "vary", 30 }, { "mix", 85 } });
        m.add (0, 2, "dynamics.soft-gate", { { "threshold", -48 }, { "decay", 220 } });      // the station hisses while nobody plays
        const auto beat = m.spare (0, 3, "modulation.step-tremolo", { { "note", k8 }, { "depth", 70 }, { "wave", 3 }, { "duty", 60 } });
        const auto taps = m.add (0, 4, "delay.taps", { { "time", 940 }, { "feedback", 20 }, { "mix", 14 }, { "diffusion", 25 }, { "highcut", 3500 } });
        const auto room = m.add (0, 6, "reverb.tiled-bath", { { "decay", 0.8f }, { "mix", 14 } });
        m.song ("Radio", "Pumping", { on (beat) }, "Nearer", { set (radio, { { "bandwidth", 75 }, { "destruct", 15 } }), set (taps, { { "mix", 26 }, { "feedback", 40 } }), set (room, { { "mix", 26 } }) });
        m.macro (1, radio, "bandwidth"); m.macro (2, radio, "destruct"); m.macro (3, room, "mix", 0, 40); m.macro (4, beat, "depth");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Ceiling", "Murmured chords, one drop at a time", 98, { -3.1f, 0.5f, 4.1f });
        m.tags (words ("guitar 기타 electric", kFeet, "ceiling 실링 soft 부드러운 chords 코드 jazz 재즈 night 밤 drip echo ambient quiet").c_str());
        m.instrument();
        const auto hush = m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 5 } });
        const auto amp = m.add (0, 1, "amp.smooth-lead-100", { { "volume", 3.8f }, { "voicing", 0 }, { "treble", 4 }, { "middle", 5 }, { "bass", 5.5f } });
        m.add (0, 2, "cab.compact-112");
        const auto drops = m.add (0, 4, "delay.prism", { { "time", 1220 }, { "feedback", 30 }, { "mix", 20 }, { "pattern", 3 }, { "mode", 3 }, { "focus", 3 } });
        const auto dark = m.add (0, 6, "reverb.deep-room", { { "mode", 5 }, { "decay", 2.2f }, { "mix", 20 } });
        m.song ("Murmur", "Drops", { set (drops, { { "mix", 36 }, { "feedback", 45 } }) }, "Flooded", { set (drops, { { "mix", 40 }, { "feedback", 58 } }), set (dark, { { "mix", 42 }, { "decay", 6 } }), set (hush, { { "peakReduction", 6.5f } }) });
        m.macro (1, drops, "mix", 0, 55); m.macro (2, amp, "treble"); m.macro (3, dark, "mix", 0, 55); m.macro (4, drops, "focus", 0.7f, 10);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Cementality", "One low guitar in a concrete stairwell", 114, { 2.9f, 1.2f, -2.8f });
        m.tags (words ("guitar 기타 baritone electric", kFeet, "cementality 시멘탈리티 concrete stairwell 계단 low 저음 lonely ambient 앰비언트 echo slow dark").c_str());
        m.instrument();
        const auto low = m.add (0, 0, "pitch.capo", { { "interval", -5 }, { "mix", 100 } });
        const auto amp = m.add (0, 1, "amp.silver-panel-100", { { "volume", 4.2f }, { "bass", 5 }, { "middle", 5 }, { "treble", 5.5f }, { "master", 5 } });
        m.add (0, 2, "cab.map-412c");
        const auto stairs = m.add (0, 5, "reverb.stairwell", { { "decay", 2.8f }, { "mix", 30 }, { "tone", 4 } });
        const auto steps = m.spare (0, 4, "delay.quadloop", { { "time", 360 }, { "pair12", 1 }, { "pair34", 2 }, { "intensity", 3 }, { "mix", 30 } });
        m.song ("Alone", "Footsteps", { on (steps) }, "Top Floor", { off (low), set (amp, { { "volume", 5.2f } }), set (stairs, { { "decay", 5 }, { "mix", 46 } }) });
        m.macro (1, stairs, "mix", 0, 60); m.macro (2, stairs, "decay", 0.6f, 8); m.macro (3, amp, "volume", 2.5f, 7.5f); m.macro (4, steps, "mix", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "A Lizard State", "Jump-blues stabs with a snarl", 147, { -4.9f, 0, 4.8f });
        m.tags (words ("guitar 기타 electric", kFeet, "a lizard state 어 리저드 스테이트 jump blues 블루스 swing 스윙 stab horns brass big band crunch 크런치 snarl fast").c_str());
        m.instrument();
        const auto snarl = m.add (0, 0, "drive.alder", { { "drive", 4 }, { "treble", 6 }, { "bass", 4.5f } });
        const auto amp = m.add (0, 1, "amp.charlie-18", { { "volume", 6 }, { "tone", 6 } });
        m.add (0, 2, "cab.swing-112");
        const auto slap = m.add (0, 4, "delay.valveslide", { { "time", 112 }, { "repeats", 1.4f }, { "balance", 3.4f } });
        const auto ball = m.add (0, 6, "reverb.echo-chamber", { { "decay", 1 }, { "mix", 15 } });
        m.song ("Stabs", "Shouting", { set (snarl, { { "drive", 6.5f } }), set (ball, { { "mix", 22 } }) }, "Walking Low", { off (snarl), set (amp, { { "volume", 4.6f }, { "tone", 3.5f } }), set (slap, { { "balance", 5 } }) });
        m.macro (1, snarl, "drive"); m.macro (2, amp, "tone"); m.macro (3, slap, "balance", 0, 7); m.macro (4, ball, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Will I Come", "Keys: a dim pad and rain on the window", 100, { 0, -1.4f, -0.9f });
        m.tags (words ("pad", kFeet, "will i come 윌 아이 컴 synth pad 신스 패드 keys 건반 dim rain 비 night 밤 trip hop 트립합 soft dark").c_str());
        const auto dim = m.synth ("synth.vector-path", -6, { { "sound", 2 }, { "cutoff", -14 }, { "attack", 8 }, { "release", 10 }, { "depth", 60 }, { "path-time", 1.6f }, { "space", -6 }, { "width", 70 } });
        const auto lid = m.add (0, 1, "filter.parked", { { "frequency", 4.2f }, { "q", 2.5f }, { "gain", 1 }, { "filter", 0 }, { "mix", 60 } });
        const auto slow = m.add (0, 2, "modulation.studio-flanger", { { "rate", 0.1f }, { "depth", 55 }, { "resonance", 25 }, { "effect", 55 }, { "separation", 90 } });
        const auto pane = m.add (0, 5, "reverb.night-drift", { { "mode", 2 }, { "decay", 4 }, { "mix", 24 }, { "filter", 4.5f } });
        m.song ("Dim", "Window Opens", { set (dim, { { "cutoff", 2 } }), set (lid, { { "frequency", 6.5f } }) }, "Rain", { set (dim, { { "depth", 100 }, { "path-time", 0.6f } }), set (slow, { { "resonance", 50 } }), set (pane, { { "mix", 42 }, { "decay", 9 } }) });
        m.macro (1, dim, "cutoff", -30, 24); m.macro (2, dim, "depth"); m.macro (3, pane, "mix", 0, 60); m.macro (4, slow, "effect");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Ocean Bed", "Rolling clean arpeggio with the sea below", 118, { -6.3f, 0.6f, 0.2f });
        m.tags (words ("guitar 기타 electric", kFeet, "ocean bed 오션 베드 arpeggio 아르페지오 rolling clean 클린 sea 바다 octave deep reverb chorus calm").c_str());
        m.instrument();
        m.path (1, -5);
        const auto amp = m.add (0, 0, "amp.black-panel-85", { { "volume", 3.5f }, { "treble", 5.5f }, { "middle", 5 }, { "bass", 4 } });
        m.add (0, 1, "cab.stage-212n");
        const auto roll = m.add (0, 3, "modulation.amber-twin-phaser", { { "speed", 1.6f }, { "voice", 0 }, { "mix", 38 } });
        const auto near = m.add (0, 6, "reverb.boxed-springs", { { "decay", 2 }, { "mix", 16 } });
        m.link (2, 0, 1);
        const auto bed = m.add (1, 2, "utility.volume", { { "position", 50 } });
        m.add (1, 3, "pitch.low-chord", { { "octave", 100 }, { "range", 70 }, { "direct", 0 } });
        const auto sea = m.add (1, 5, "reverb.umbra", { { "decay", 9 }, { "pitcha", -12 }, { "pitchb", 0 }, { "crush", 0 }, { "mix", 75 }, { "filter", -40 }, { "multiply", 0 } });
        m.song ("Rolling", "Sea Rises", { set (bed, { { "position", 100 } }) }, "On the Bottom", { set (bed, { { "position", 100 } }), set (roll, { { "mix", 55 }, { "speed", 0.8f } }), set (sea, { { "decay", 16 } }), set (near, { { "mix", 30 } }) });
        m.macro (1, bed, "position"); m.macro (2, roll, "mix"); m.macro (3, near, "mix", 0, 45); m.macro (4, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Neptune Estate", "Bass: dub weight in the rain, long echoes", 80, { -2.3f, 0.9f, 3 });
        m.plays (Plays::bass, "finger");
        m.tags (words ("bass 베이스", kFeet, "neptune estate 넵튠 이스테이트 bass guitar dub 덥 trip hop 트립합 low 저음 slow 느린 echo rain horns finger 핑거").c_str());
        m.instrument();
        m.path (1, -8);
        const auto hold = m.add (0, 0, "dynamics.opto-bass", { { "compress", 6 }, { "release", 6 } });
        const auto amp = m.add (0, 1, "amp.blue-line-360", { { "gain", 4 }, { "bass", 7 }, { "treble", 3 } });
        m.add (0, 2, "cab.fold-b118");
        m.link (3, 0, 1, 0, Band::high, 260);
        const auto rain = m.add (1, 3, "delay.orbit", { { "time", 250 }, { "heads", 2 }, { "intensity", 5 }, { "bass", 2 }, { "treble", 3.5f }, { "mix", 100 } });
        const auto wet = m.add (1, 5, "reverb.loose-coil", { { "wet", 6 }, { "length", 8 }, { "dry", 6 } });
        m.song ("Weight", "Rain", { lift (wet, 6) }, "Dub Throw", { set (rain, { { "intensity", 7 } }), lift (wet, 9), set (amp, { { "treble", 5 } }) });
        m.macro (1, amp, "bass"); m.macro (2, rain, "intensity", 0, 7.5f); m.macro (3, wet, "wet", 0, 10); m.macro (4, hold, "compress");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "The Krockadile", "Sliding chords that bite when they stop", 103, { -5.7f, 0.8f, 0.3f });
        m.tags (words ("guitar 기타 electric", kFeet, "the krockadile crocodile 크로커다일 slide chords 슬라이드 코드 bite gate stop jazz 재즈 breakup dark").c_str());
        m.instrument();
        const auto jaw = m.add (0, 0, "dynamics.hard-gate", { { "open", -36 }, { "close", -42 }, { "hold", 120 }, { "decay", 40 } });
        const auto teeth = m.add (0, 1, "drive.gravel", { { "gain", 3.5f } });
        const auto amp = m.add (0, 2, "amp.pentode-30", { { "volumeb", 4.6f }, { "cut", 4 } });
        m.add (0, 3, "cab.chapel-212");
        const auto bank = m.add (0, 6, "reverb.shaped-tail", { { "decay", 0.5f }, { "shape", 3 }, { "mix", 26 } });
        m.song ("Sliding", "Bite", { set (teeth, { { "gain", 7 } }), set (bank, { { "mix", 16 } }) }, "Loose", { off (jaw), set (amp, { { "volumeb", 5.6f } }), set (bank, { { "decay", 1.4f }, { "mix", 42 } }) });
        m.macro (1, teeth, "gain"); m.macro (2, jaw, "decay", 10, 400); m.macro (3, bank, "mix", 0, 55); m.macro (4, amp, "cut");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Bathed in Grey", "Keys: grey piano, wide and half asleep", 82, { -7.1f, 0.7f, 0.7f });
        m.tags (words ("chords", kFeet, "bathed in grey gray 베이드 인 그레이 piano 피아노 keys 건반 jazz 재즈 grey 회색 slow closing 마지막 곡 sleepy").c_str());
        const auto grey = m.synth ("synth.attack-and-air", -4, { { "sound", 3 }, { "cutoff", -12 }, { "eq-high", -4 }, { "velocity", 90 }, { "chorus", 1 }, { "reverb", 1 } });
        const auto wide = m.add (0, 1, "modulation.eleven-moons", { { "mode", 5 }, { "rate", 0.3f }, { "depth", 30 }, { "feedback", 0 }, { "mix", 45 } });
        const auto brush = m.add (0, 3, "delay.felt", { { "time", 365 }, { "feedback", 18 }, { "mix", 14 }, { "softness", 95 } });
        const auto fog = m.add (0, 6, "reverb.era-rack", { { "mode", 13 }, { "color", 0 }, { "decay", 2.8f }, { "mix", 22 } });
        m.song ("Grey", "Lighter Grey", { set (grey, { { "cutoff", 2 }, { "eq-high", 0 } }) }, "Asleep", { set (wide, { { "mix", 70 }, { "depth", 60 } }), set (brush, { { "mix", 26 } }), set (fog, { { "mix", 40 }, { "decay", 6 } }) });
        m.macro (1, grey, "cutoff", -36, 24); m.macro (2, wide, "mix"); m.macro (3, fog, "mix", 0, 55); m.macro (4, brush, "mix", 0, 40);
        all.push_back (m.done());
    }
}

void ooz (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "Biscuit Town", "Lounge chords that sway like old neon", 107, { -6.1f, 0.1f, -0.6f });
        m.tags (words ("guitar 기타 electric", kOoz, "biscuit town 비스킷 타운 lounge jazz chords 재즈 코드 vibrato 비브라토 neon night 밤 smooth opener").c_str());
        m.instrument();
        const auto neon = m.add (0, 0, "modulation.valve-bias-tremolo", { { "mode", 1 }, { "speed", 5.6f }, { "intensity", 5 } });
        const auto amp = m.add (0, 1, "amp.even-clean", { { "gain", 4 }, { "treble", 4 }, { "middle", 6.5f }, { "bass", 5.5f } });
        m.add (0, 2, "cab.coast-112");
        const auto smoke = m.add (0, 5, "reverb.studio-plate", { { "decay", 1.6f }, { "mix", 18 }, { "tone", 3.5f } });
        const auto answer = m.spare (0, 4, "delay.reel", { { "time", 280 }, { "heads", 0 }, { "feedback", 24 }, { "mix", 22 }, { "drive", 45 } });
        m.song ("Lounge", "Neon", { set (neon, { { "intensity", 8.5f } }), set (smoke, { { "mix", 28 } }) }, "Tired Lead", { on (answer), set (neon, { { "speed", 4 }, { "intensity", 7 } }), set (amp, { { "gain", 5.4f } }) });
        m.macro (1, neon, "intensity"); m.macro (2, neon, "speed", 3, 9); m.macro (3, smoke, "mix", 0, 45); m.macro (4, answer, "mix", 0, 45);
        all.push_back (m.done());
    }
    {   // A slow train: the low strings pull, and the last scene brakes with everything in the reverb.
        Make m (reg, g, "The Locomotive", "Slow heavy pull, then the brakes", 72, { -7.9f, 3.1f, -1.6f });
        m.tags (words ("guitar 기타 electric", kOoz, "the locomotive 더 로코모티브 기관차 train heavy 무거운 slow 느린 low drop riff 리프 noise brake dark fuzz").c_str());
        m.instrument();
        const auto coal = m.add (0, 0, "fuzz.fjord", { { "drive", 3.5f }, { "sub", 3 }, { "split", 4 }, { "fundamental", 8 } });
        const auto amp = m.add (0, 1, "amp.monolith-150", { { "volumeb", 4 }, { "treble", 4 }, { "middle", 6 }, { "bass", 5 } });
        m.add (0, 2, "cab.doom-412");
        const auto rail = m.add (0, 4, "modulation.square-tremolo", { { "rate", 6 }, { "wave", 3 }, { "depth", 2.5f } });
        const auto tunnel = m.add (0, 6, "reverb.deep-cavern", { { "decay", 2.6f }, { "mix", 14 }, { "tone", 3 } });
        m.song ("Pull", "Full Steam", { set (coal, { { "drive", 6.5f }, { "sub", 5 } }), set (rail, { { "depth", 6 } }) }, "Brakes", { set (coal, { { "drive", 8 } }), off (rail), set (tunnel, { { "decay", 9 }, { "mix", 44 } }) });
        m.macro (1, coal, "drive"); m.macro (2, coal, "sub"); m.macro (3, tunnel, "mix", 0, 55); m.macro (4, rail, "depth"); m.macro (5, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Slush Puppy", "A lullaby for two guitars that melt", 86, { 0.5f, -1.1f, -1.4f });
        m.tags (words ("guitar 기타 electric", kOoz, "slush puppy 슬러시 퍼피 lullaby 자장가 detune 디튠 melt duet two guitars soft sad 슬픈 slow dreamy").c_str());
        m.instrument (0, -0.45f);
        m.path (1, -1, 0.5f);
        const auto amp = m.add (0, 0, "amp.pocket-tweed", { { "volume", 3.4f } });
        m.add (0, 1, "cab.plain-108");
        const auto left = m.add (0, 3, "modulation.pitch-vibrato", { { "rate", 2 }, { "depth", 4 } });
        const auto ice = m.add (0, 6, "reverb.twin-loop", { { "decay", 2.2f }, { "mix", 18 } });
        m.link (2, 0, 1);
        const auto other = m.add (1, 2, "utility.volume", { { "position", 65 } });
        const auto melt = m.add (1, 3, "pitch.chord-glide", { { "interval", 0 }, { "cents", -28 }, { "mix", 100 }, { "tracking", 1 } });
        m.add (1, 4, "delay.clear", { { "time", 62 }, { "feedback", 0 }, { "mix", 100 }, { "width", 0 } });
        m.add (1, 6, "reverb.twin-loop", { { "decay", 2.2f }, { "mix", 22 } });
        m.song ("Duet", "Refrain", { set (other, { { "position", 100 } }), set (ice, { { "mix", 28 } }) }, "Melted", { set (other, { { "position", 100 } }), set (melt, { { "cents", -48 } }), set (left, { { "depth", 8 }, { "rate", 1.2f } }), set (ice, { { "mix", 38 }, { "decay", 5 } }) });
        m.macro (1, other, "position"); m.macro (2, melt, "cents", -50, 0); m.macro (3, left, "depth"); m.macro (4, ice, "mix", 0, 50); m.macro (5, amp, "volume", 2, 6);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Logos", "Keys: hushed electric piano, air around it", 57, { -1.1f, 0, -0.6f });
        m.tags (words ("chords", kOoz, "logos 로고스 electric piano rhodes 일렉트릭 피아노 로즈 keys 건반 jazz 재즈 hush ballad 발라드 saxophone soul slow 느린").c_str());
        const auto hush = m.synth ("synth.six-op", -3, { { "sound", 1 }, { "modulation", 62 }, { "detune", 3 }, { "velocity", 120 }, { "decay", 1.4f } });
        const auto wood = m.add (0, 1, "amp.velvet-low-gain", { { "gain", 3.8f }, { "treble", 4 }, { "middle", 5.5f }, { "bass", 4.5f } });
        m.add (0, 2, "cab.plain-212");
        const auto drift = m.add (0, 3, "modulation.follow-panner", { { "speed", 0.9f }, { "depth", 40 }, { "sense", 30 } });
        const auto air = m.add (0, 6, "reverb.motion-plate", { { "decay", 2.4f }, { "mix", 20 }, { "damping", 4500 } });
        m.song ("Hush", "Touched Harder", { set (hush, { { "modulation", 110 } }), set (wood, { { "gain", 5.2f } }) }, "Only Air", { set (hush, { { "modulation", 40 } }), set (drift, { { "depth", 80 }, { "speed", 0.5f } }), set (air, { { "mix", 44 }, { "decay", 6 } }) });
        m.macro (1, hush, "modulation", 20, 160); m.macro (2, drift, "depth"); m.macro (3, air, "mix", 0, 55); m.macro (4, wood, "gain", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Sublunary", "Creeping line under a moon that echoes", 81, { -4.5f, -0.5f, 3.2f });
        m.tags (words ("guitar 기타 electric", kOoz, "sublunary 서브루나리 moon 달 creep line echo 에코 filter 필터 dark 어두운 noir jazz spy").c_str());
        m.instrument();
        const auto creep = m.add (0, 0, "filter.env-bloom", { { "frequency", 4.5f }, { "q", 3 }, { "speed", 260 }, { "mix", 45 } });
        const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 4 }, { "treble", 5 }, { "middle", 5 }, { "bass", 4.5f } });
        m.add (0, 2, "cab.tweed-410");
        const auto moon = m.add (0, 4, "delay.drum", { { "time", 555 }, { "heads", 7 }, { "length", 4 }, { "mix", 26 }, { "tone", 3.5f } });
        const auto night = m.add (0, 6, "reverb.brown-tank", { { "dwell", 5 }, { "mixer", 2.6f }, { "tone", 4 } });
        m.song ("Creeping", "Moonlight", { off (creep), set (moon, { { "mix", 36 } }) }, "Eclipse", { set (creep, { { "mix", 85 }, { "speed", 700 } }), set (moon, { { "length", 6.5f }, { "mix", 42 } }), set (night, { { "mixer", 5 } }) });
        m.macro (1, creep, "mix"); m.macro (2, moon, "mix", 0, 55); m.macro (3, night, "mixer", 0, 7); m.macro (4, amp, "volumeb", 2.5f, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Lonely Blue", "Slow crooner chords that burst twice", 99, { -4, -2.8f, -0.8f });
        m.tags (words ("guitar 기타 electric", kOoz, "lonely blue 론리 블루 croon ballad 발라드 burst quiet loud distortion 디스토션 slow 느린 doo wop blues").c_str());
        m.instrument();
        const auto burst = m.spare (0, 0, "drive.chert", { { "distortion", 5.5f }, { "filter", 4 } });
        const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 4 }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.broad-410");
        const auto pulse = m.add (0, 3, "modulation.neon-tremolo", { { "speed", 4.2f }, { "intensity", 5 } });
        const auto hall = m.add (0, 6, "reverb.mellow-hall", { { "time", 2.6f }, { "level", 28 }, { "tone", -10 } });
        m.song ("Croon", "Burst", { on (burst), off (pulse), set (hall, { { "level", 18 } }) }, "Afterglow", { set (pulse, { { "intensity", 8 }, { "speed", 3 } }), set (hall, { { "level", 48 }, { "time", 5 } }) });
        m.macro (1, burst, "distortion"); m.macro (2, pulse, "intensity"); m.macro (3, hall, "level", 0, 60); m.macro (4, amp, "volume", 2.5f, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Cadet Limbo", "Keys: floating jazz chords, no ground", 119, { -4.6f, 1.2f, -1.7f });
        m.tags (words ("chords", kOoz, "cadet limbo 카뎃 림보 synth keys 신스 건반 jazz chords 재즈 코드 float space cadet 우주 saxophone fusion").c_str());
        const auto drift = m.synth ("synth.wave-scan", -1, { { "sound", 7 }, { "waves-osc", 22 }, { "env1-waves", -10 }, { "scan", 1 }, { "cutoff", 1300 }, { "emphasis", 1.5f }, { "detune", 1 }, { "attack2", 12 }, { "sustain2", 70 }, { "release2", 500 }, { "lfo-pitch", 7 }, { "lfo-rate", 4.6f } });
        const auto space = m.add (0, 1, "modulation.still-water-chorus", { { "sw2", 1 }, { "sw1", 0 }, { "mix", 45 } });
        const auto echo = m.add (0, 3, "delay.chorale", { { "time", 504 }, { "feedback", 30 }, { "mix", 20 }, { "mode", 1 }, { "moddepth", 45 } });
        const auto orbit = m.add (0, 6, "reverb.orbit-hall", { { "decay", 3 }, { "mix", 20 }, { "orbit", 70 } });
        m.song ("Floating", "Ground in Sight", { set (drift, { { "cutoff", 2600 }, { "sub-waves", 0 }, { "waves-sub", 10 } }), set (echo, { { "mix", 10 } }) }, "Lost Contact", { set (drift, { { "lfo-pitch", 40 }, { "lfo-rate", 1.1f } }), set (echo, { { "mix", 36 }, { "feedback", 52 } }), set (orbit, { { "mix", 38 } }) });
        m.macro (1, drift, "cutoff", 200, 7000); m.macro (2, drift, "lfo-pitch", 0, 80); m.macro (3, orbit, "mix", 0, 55); m.macro (4, space, "mix");
        all.push_back (m.done());
    }
    {   // The siren is an octave that opens and closes by itself while the riff runs on.
        Make m (reg, g, "Emergency Blimp", "Fast nervous riff with a siren over it", 140, { -7.6f, -3.4f, -2.8f });
        m.tags (words ("guitar 기타 electric", kOoz, "emergency blimp 이머전시 블림프 fast 빠른 riff 리프 siren 사이렌 punk 펑크 post punk nervous drive 드라이브 surf").c_str());
        m.instrument();
        m.path (1, -4);
        const auto rush = m.add (0, 0, "drive.maple", { { "drive", 1.35f }, { "tone", 6 } });
        const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 5 }, { "treble", 6 }, { "bass", 3.5f }, { "cut", 3 } });
        m.add (0, 2, "cab.chapel-212g");
        const auto wall = m.add (0, 6, "reverb.motion-room", { { "decay", 0.6f }, { "mix", 14 } });
        m.link (3, 0, 1);
        const auto door = m.add (1, 3, "utility.volume", { { "position", 0 } });
        const auto siren = m.add (1, 4, "modulation.warble-filter", { { "speed", 1.1f }, { "depth", 90 }, { "freq", 1500 }, { "q", 9 }, { "mix", 100 } });
        m.add (1, 5, "delay.clear", { { "time", 160 }, { "feedback", 35 }, { "mix", 35 } });
        m.song ("Riff", "Siren", { set (door, { { "position", 100 } }) }, "Crash", { set (door, { { "position", 100 } }), set (siren, { { "speed", 3.4f } }), set (rush, { { "drive", 6.6f } }), set (wall, { { "decay", 1.8f }, { "mix", 30 } }) });
        m.macro (1, rush, "drive"); m.macro (2, door, "position"); m.macro (3, siren, "speed", 0.3f, 8); m.macro (4, wall, "mix", 0, 40); m.macro (5, amp, "volume", 3, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "A Slide In (New Drugs)", "A slide in syrup, hall doors open", 98, { -4.4f, 2.8f, -2.6f });
        m.tags (words ("guitar 기타 electric", kOoz, "a slide in new drugs 어 슬라이드 인 뉴 드럭스 slide 슬라이드 syrup slow 느린 swell ambient hazy sustain").c_str());
        m.instrument();
        const auto syrup = m.add (0, 0, "dynamics.register-sustain", { { "sustain", 65 }, { "attack", 25 } });
        const auto amp = m.add (0, 1, "amp.smooth-talker-open", { { "gain", 4.2f }, { "treble", 4.5f }, { "middle", 6 }, { "bass", 5 } });
        m.add (0, 2, "cab.lead-112");
        const auto thick = m.add (0, 4, "modulation.swarm-taps", { { "mode", 2 }, { "mix", 30 }, { "delay", 60 }, { "depth", 40 }, { "rate", 0.3f }, { "feedback", 10 } });
        const auto doors = m.add (0, 6, "reverb.worn-and-whole", { { "mix", 24 }, { "decay", 50 }, { "dark", 0 }, { "world", 0 }, { "route", 0 } });
        m.song ("Syrup", "Clearer", { off (thick), set (syrup, { { "attack", 60 } }), set (doors, { { "mix", 14 } }) }, "Doors Open", { set (thick, { { "mix", 50 }, { "feedback", 35 } }), set (doors, { { "mix", 48 }, { "decay", 80 } }) });
        m.macro (1, thick, "mix", 0, 70); m.macro (2, syrup, "sustain"); m.macro (3, doors, "mix", 0, 65); m.macro (4, amp, "gain", 2.5f, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Vidual", "Rockabilly snap, barked and bone dry", 100, { -13.1f, 0.9f, 0.5f });
        m.tags (words ("guitar 기타 electric", kOoz, "vidual 비주얼 rockabilly 로커빌리 slapback 슬랩백 punk 펑크 dry 드라이 snap twang crunch 크런치 fast").c_str());
        m.instrument();
        const auto bark = m.add (0, 0, "drive.heather", { { "boost", 3.5f } });
        const auto amp = m.add (0, 1, "amp.wide-tweed", { { "volumeb", 5.2f }, { "tone", 7 } });
        m.add (0, 2, "cab.plain-110");
        const auto snap = m.add (0, 4, "delay.slide", { { "time", 92 }, { "sustain", 1 }, { "mix", 38 }, { "wow", 20 }, { "record", 6 } });
        const auto bone = m.add (0, 6, "reverb.near-air", { { "size", 0 }, { "shape", -60 }, { "mix", 7 } });
        m.song ("Snap", "Bark", { set (bark, { { "boost", 6 } }), set (amp, { { "volumeb", 6.6f } }) }, "No Echo", { off (snap), set (amp, { { "volumeb", 7.4f }, { "tone", 6 } }), set (bone, { { "mix", 14 } }) });
        m.macro (1, bark, "boost"); m.macro (2, snap, "mix", 0, 55); m.macro (3, amp, "tone"); m.macro (4, bone, "mix", 0, 30);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Half Man Half Shark", "Stomping riff with teeth, a sudden calm", 117, { -4.9f, 1.5f, -2.6f });
        m.tags (words ("guitar 기타 electric", kOoz, "half man half shark 하프 맨 하프 샤크 상어 stomp riff 리프 fuzz 퍼즈 teeth loud calm bass heavy chant").c_str());
        m.instrument();
        const auto teeth = m.add (0, 0, "fuzz.kestrel", { { "fuzz", 5.5f }, { "octave", 1 }, { "low", 4 } });
        const auto amp = m.add (0, 1, "amp.plate-75", { { "volume", 4 }, { "treble", 5 }, { "middle", 7 }, { "bass", 5.5f } });
        m.add (0, 2, "cab.map-412g");
        const auto calm = m.spare (0, 4, "modulation.lamplight-vibe", { { "speed", 1.4f }, { "intensity", 5.5f }, { "spread", 80 } });
        const auto pool = m.add (0, 6, "reverb.drip-tank", { { "dwell", 50 }, { "drip", 45 }, { "mix", 8 } });
        m.song ("Teeth", "More Teeth", { set (teeth, { { "fuzz", 8 } }), set (amp, { { "volume", 4.8f } }) }, "Calm Water", { off (teeth), on (calm), set (amp, { { "volume", 2.4f }, { "middle", 5 } }), set (pool, { { "mix", 28 } }) });
        m.macro (1, teeth, "fuzz"); m.macro (2, amp, "middle"); m.macro (3, pool, "mix", 0, 40); m.macro (4, calm, "speed", 0, 6);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "The Cadet Leaps", "Swells without ground, falling slowly", 69, { 6.8f, 0.4f, 0 });
        m.tags (words ("guitar 기타 electric", kOoz, "the cadet leaps 더 카뎃 립스 ambient 앰비언트 swell 스웰 fall space cadet 우주 drone 드론 float slow 느린 instrumental").c_str());
        m.instrument();
        const auto leap = m.add (0, 0, "dynamics.auto-swell", { { "attack", 600 }, { "threshold", -52 }, { "decay", 600 } });
        const auto fall = m.add (0, 1, "pitch.chord-glide", { { "interval", -1 }, { "mix", 40 }, { "shiftTime", 3000 }, { "returnTime", 3000 } });
        m.add (0, 2, "amp.full-range-clean", { { "gain", 3.6f }, { "treble", 5 }, { "middle", 6 }, { "bass", 5 } });
        m.add (0, 3, "cab.plain-212");
        m.add (0, 4, "dynamics.lookahead-limiter", { { "threshold", -22 }, { "ratio", 10 }, { "level", 7 } });
        const auto orbit = m.add (0, 5, "delay.swellbucket", { { "time", 620 }, { "feedback", 58 }, { "mix", 45 }, { "swell", 600 }, { "moddepth", 45 } });
        const auto void_ = m.add (0, 6, "reverb.event-horizon", { { "gravity", 55 }, { "size", 90 }, { "feedback", 25 }, { "mix", 38 }, { "high", -5 } });
        m.song ("Swells", "Picked", { off (leap), set (orbit, { { "mix", 32 } }), set (void_, { { "mix", 26 } }) }, "Falling", { set (fall, { { "interval", -5 }, { "mix", 60 } }), set (orbit, { { "feedback", 72 } }), set (void_, { { "mix", 58 } }) });
        m.macro (1, leap, "attack", 20, 2500); m.macro (2, orbit, "feedback", 10, 80); m.macro (3, void_, "mix", 0, 75); m.macro (4, fall, "mix");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Midnight 01 (Deep Sea Diver)", "Slow picking with pressure on the ears", 89, { -13.5f, 0.4f, 0.8f });
        m.tags (words ("guitar 기타 electric", kOoz, "midnight 01 deep sea diver 미드나잇 딥 씨 다이버 심해 underwater 물속 filter 필터 slow picking 피킹 pressure dark night").c_str());
        m.instrument();
        const auto deep = m.add (0, 0, "filter.lfo-sweep", { { "rate", 0.15f }, { "depth", 35 }, { "frequency", 34 }, { "resonance", 25 }, { "filter", 0 }, { "effect", 85 }, { "direct", 12 } });
        const auto amp = m.add (0, 1, "amp.transistor-chorus-120", { { "volume", 2 }, { "treble", 5.5f }, { "bass", 5.5f }, { "chorus", 1 } });
        m.add (0, 2, "cab.head-412");
        const auto air = m.add (0, 4, "delay.bubble", { { "time", 340 }, { "feedback", 32 }, { "mix", 20 }, { "speed", 1.4f }, { "depth", 60 }, { "reso", 45 } });
        const auto trench = m.add (0, 6, "reverb.resonant-drift", { { "decay", 6 }, { "darkness", 55 }, { "freq", 480 }, { "warp", 30 }, { "resonance", 25 }, { "mix", 16 } });
        m.song ("Descending", "Lamp On", { set (deep, { { "frequency", 60 } }), set (air, { { "mix", 12 } }) }, "Trench", { set (deep, { { "frequency", 22 }, { "depth", 50 } }), set (air, { { "mix", 34 }, { "feedback", 50 } }), set (trench, { { "mix", 36 }, { "decay", 14 } }) });
        m.macro (1, deep, "frequency"); m.macro (2, air, "mix", 0, 45); m.macro (3, trench, "mix", 0, 50); m.macro (4, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "La Lune", "A soft waltz to the moon, clean and wide", 95, { -3.7f, 0, 0.7f });
        m.tags (words ("guitar 기타 electric", kOoz, "la lune 라 룬 moon 달 waltz 왈츠 clean 클린 wide 넓은 soft 부드러운 closing 마지막 곡 love lullaby").c_str());
        m.instrument();
        const auto silk = m.add (0, 0, "dynamics.ota-blend", { { "blend", 65 }, { "speed", 0 }, { "highCut", 1 } });
        const auto amp = m.add (0, 1, "amp.glass-clean", { { "gain", 3.8f }, { "treble", 5 }, { "middle", 5.5f }, { "bass", 4.5f } });
        m.add (0, 2, "cab.tuned-212");
        const auto wide = m.add (0, 4, "modulation.studio-chorus", { { "mode", 2 }, { "rate", 0.25f }, { "depth", 38 }, { "effect", 70 }, { "lowcut", 180 } });
        const auto glint = m.spare (0, 5, "delay.halo", { { "time", 632 }, { "feedback", 30 }, { "mix", 20 }, { "pitchbal", 40 }, { "pitchfb", 15 } });
        const auto sky = m.add (0, 6, "reverb.glint-bloom", { { "decay", 4 }, { "mix", 24 }, { "depth", 25 } });
        m.song ("Waltz", "Refrain", { set (wide, { { "depth", 60 } }), set (sky, { { "mix", 34 } }) }, "Moonrise", { on (glint), set (sky, { { "mix", 46 }, { "decay", 8 } }), set (silk, { { "blend", 90 } }) });
        m.macro (1, wide, "depth"); m.macro (2, sky, "mix", 0, 60); m.macro (3, glint, "mix", 0, 45); m.macro (4, amp, "gain", 2.5f, 7);
        all.push_back (m.done());
    }
}

void spaceHeavy (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "Flimsier", "Close, ringing arpeggio, a little sour", 90, { -3.8f, 0.8f, 0.5f });
        m.tags (words ("guitar 기타 electric", kSpace, "flimsier 플림지어 arpeggio 아르페지오 ringing sour close clean 클린 opener thin").c_str());
        m.instrument();
        const auto thin = m.add (0, 0, "filter.eq-param3", { { "lowCut", 180 }, { "midGain", -3 }, { "midFreq", 450 }, { "highGain", 2 }, { "highFreq", 3800 } });
        const auto amp = m.add (0, 1, "amp.two-era-20", { { "channel", 0 }, { "volume", 3.6f }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.cream-112");
        const auto sour = m.add (0, 3, "modulation.still-detune", { { "detune", -8 }, { "mix", 34 }, { "delay", 9 }, { "width", 20 } });
        const auto room = m.add (0, 6, "reverb.deep-room", { { "mode", 2 }, { "decay", 1 }, { "mix", 16 } });
        m.song ("Close", "Fuller", { set (thin, { { "lowCut", 90 }, { "midGain", 0 } }), set (amp, { { "volume", 4.4f } }) }, "Sour", { set (sour, { { "detune", -20 }, { "mix", 50 } }), set (room, { { "mix", 32 }, { "decay", 2.4f } }) });
        m.macro (1, sour, "detune", -30, 0); m.macro (2, thin, "lowCut", 40, 400); m.macro (3, room, "mix", 0, 45); m.macro (4, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "That Is My Life, That Is Yours", "Swinging chords in two rooms at once", 96, { -10.2f, 0.1f, 7.4f });
        m.tags (words ("guitar 기타 electric", kSpace, "that is my life that is yours 댓 이즈 마이 라이프 댓 이즈 유어스 swing chords 코드 two rooms stereo 스테레오 clean groove").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.class-a-30", { { "volumeb", 4 }, { "treble", 5 }, { "bass", 4.5f }, { "cut", 3.5f } });
        m.add (0, 1, "cab.mixed-212");
        const auto side = m.add (0, 3, "delay.twin", { { "mode", 2 }, { "time", 156 }, { "time2", 312 }, { "feedback", 12 }, { "feedback2", 12 }, { "mix", 24 } });
        const auto rooms = m.add (0, 5, "reverb.two-spaces", { { "type1", 2 }, { "time1", 0.7f }, { "level1", 24 }, { "type2", 0 }, { "time2", 2.6f }, { "level2", 14 } });
        const auto lift_ = m.spare (0, 2, "drive.ember", { { "drive", 3 }, { "tone", 5.5f } });
        m.song ("Two Rooms", "Door Open", { set (rooms, { { "level2", 30 } }), set (side, { { "mix", 34 } }) }, "Lead", { on (lift_), set (side, { { "feedback", 30 }, { "feedback2", 30 } }) });
        m.macro (1, side, "mix", 0, 50); m.macro (2, rooms, "level2", 0, 45); m.macro (3, amp, "volumeb", 2.5f, 7); m.macro (4, lift_, "drive");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Tortoise of Independency", "Heavy-lidded chords, tape in the sun", 70, { -6.9f, 1.3f, 0.1f });
        m.tags (words ("guitar 기타 electric", kSpace, "tortoise of independency 토터스 오브 인디펜던시 거북이 slow 느린 chords 코드 tape 테이프 warm hazy sleepy lo-fi").c_str());
        m.instrument();
        const auto lids = m.add (0, 0, "dynamics.slow-bow", { { "sens", 7 }, { "attack", 1.5f } });
        const auto amp = m.add (0, 1, "amp.single-six-10", { { "volume", 4.4f }, { "tone", 5 } });
        m.add (0, 2, "cab.studio-112");
        const auto sun = m.add (0, 3, "texture.twin-decks", { { "voice", 1 }, { "saturation", 55 }, { "blend", 45 }, { "lag", 45 }, { "wobble", 55 }, { "spread", 60 } });
        const auto shade = m.add (0, 6, "reverb.clear-eight", { { "mode", 1 }, { "mix", 24 }, { "depth", 55 }, { "tone", 40 } });
        m.song ("In the Sun", "Awake", { off (lids), set (sun, { { "wobble", 30 } }) }, "Asleep", { set (lids, { { "attack", 4 } }), set (sun, { { "wobble", 90 }, { "lag", 120 } }), set (shade, { { "mix", 42 }, { "depth", 80 } }) });
        m.macro (1, sun, "wobble"); m.macro (2, sun, "saturation"); m.macro (3, shade, "mix", 0, 55); m.macro (4, lids, "attack"); m.macro (5, amp, "volume", 2.5f, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Empty Stomach Space Cadet", "Hollow chords, a fifth hanging over them", 80, { -5, 0.6f, 1.5f });
        m.tags (words ("guitar 기타 electric", kSpace, "empty stomach space cadet 엠프티 스토막 스페이스 카뎃 hollow 빈 harmony fifth 화음 space 우주 slow ambient chords 코드").c_str());
        m.instrument();
        m.path (1, -6);
        const auto hollow = m.add (0, 0, "filter.eq-gyrator10", { { "b4", -4 }, { "b5", -6 }, { "b6", -4 }, { "b8", 2 } });
        const auto amp = m.add (0, 1, "amp.black-panel-12", { { "volume", 4 }, { "treble", 5.5f }, { "bass", 4.5f } });
        m.add (0, 2, "cab.studio-110");
        m.add (0, 6, "reverb.open-hall", { { "time", 1.8f }, { "level", 24 } });
        m.link (3, 0, 1);
        const auto door = m.add (1, 3, "utility.volume", { { "position", 40 } });
        const auto fifth = m.add (1, 4, "pitch.twin-shift", { { "voices", 1 }, { "pitch1", 7 }, { "level1", 80 }, { "pitch2", 12 }, { "level2", 40 }, { "direct", 0 }, { "tone", 5000 } });
        const auto hang = m.add (1, 6, "reverb.cumulus", { { "decay", 7 }, { "mix", 80 }, { "tone", 5 } });
        m.song ("Hollow", "Fed", { set (hollow, { { "b4", 1 }, { "b5", 1 }, { "b6", 0 } }), set (door, { { "position", 20 } }) }, "Orbit", { set (door, { { "position", 100 } }), set (fifth, { { "level2", 90 } }), set (hang, { { "decay", 14 } }) });
        m.macro (1, door, "position"); m.macro (2, hang, "decay", 1, 20); m.macro (3, hollow, "b5", -12, 6); m.macro (4, amp, "volume", 2.5f, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Flimsy", "Two thin chords and a drum of tape behind", 84, { -9.4f, -1.4f, 0.6f });
        m.tags (words ("guitar 기타 electric", kSpace, "flimsy 플림지 thin chords 코드 tape echo 테이프 에코 loop 반복 soft clean 클린 quiet").c_str());
        m.instrument();
        const auto grip = m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 4 }, { "attack", 3 }, { "tone", 6 } });
        const auto amp = m.add (0, 1, "amp.pentode-15", { { "volume", 3.8f }, { "cut", 2 }, { "brill", 0 } });
        m.add (0, 2, "cab.chapel-112");
        const auto drum = m.add (0, 4, "delay.quartet", { { "time", 714 }, { "type", 0 }, { "feedback", 32 }, { "echo", 26 }, { "wear", 45 }, { "mechanics", 40 } });
        const auto plate = m.add (0, 6, "reverb.sheet-metal", { { "mode", 5 }, { "decay", 1.6f }, { "mix", 12 }, { "highs", 70 } });
        m.song ("Thin", "Thicker", { set (amp, { { "volume", 4.8f }, { "brill", 1 } }), set (drum, { { "echo", 18 } }) }, "Turning", { set (drum, { { "echo", 46 }, { "feedback", 52 } }), set (plate, { { "mix", 26 }, { "decay", 3.4f } }) });
        m.macro (1, drum, "echo", 0, 60); m.macro (2, drum, "feedback", 0, 65); m.macro (3, plate, "mix", 0, 40); m.macro (4, grip, "tone"); m.macro (5, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
    {   // Nothing holds still: the gate chops, the fuzz spits, the riff has to be faster than both.
        Make m (reg, g, "Hamburgerphobia", "Frantic spitting riff, chopped at the knees", 150, { -7.7f, 5.2f, 5 });
        m.tags (words ("guitar 기타 electric", kSpace, "hamburgerphobia 햄버거포비아 frantic fast 빠른 riff 리프 fuzz 퍼즈 punk 펑크 no wave chop noise angry").c_str());
        m.instrument();
        const auto spit = m.add (0, 0, "fuzz.tinder", { { "drive", 6 }, { "attack", 6 }, { "notchFreq", 600 }, { "notchGain", -6 }, { "thick", 4 } });
        const auto amp = m.add (0, 1, "amp.live-crunch", { { "gain", 5 }, { "treble", 5.5f }, { "middle", 6.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.budget-412");
        const auto knees = m.spare (0, 3, "modulation.pattern-slicer", { { "note", k4 }, { "pattern", 6 }, { "duty", 45 }, { "effect", 90 } });
        const auto box = m.add (0, 6, "reverb.six-chambers", { { "mode", 3 }, { "time", 0.5f }, { "fx", -11 } });
        m.song ("Spitting", "Chopped", { on (knees) }, "Everything", { on (knees), set (spit, { { "drive", 9 }, { "thick", 7 } }), set (box, { { "fx", -5 }, { "time", 1.2f } }) });
        m.macro (1, spit, "drive"); m.macro (2, spit, "notchFreq", 200, 2500); m.macro (3, box, "fx", -40, 0); m.macro (4, knees, "duty", 10, 90); m.macro (5, amp, "gain", 3, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "From the Swamp", "Swamp groove: pulsing, muddy, half driven", 100, { -4.5f, 3.7f, 0.5f });
        m.tags (words ("guitar 기타 electric", kSpace, "from the swamp 프롬 더 스왐프 늪 swamp blues 블루스 groove 그루브 tremolo 트레몰로 mud drive dark humid").c_str());
        m.instrument();
        const auto mud = m.add (0, 0, "drive.round", { { "drive", 34 }, { "tone", -10 }, { "bottom", 14 } });
        const auto amp = m.add (0, 1, "amp.catalogue-60", { { "volume", 4.8f }, { "bass", 5.5f }, { "treble", 5 } });
        m.add (0, 2, "cab.catalogue-212");
        const auto pulse = m.add (0, 3, "modulation.crossover-tremolo", { { "speed", 6.6f }, { "depth", 60 }, { "bass", 300 }, { "treble", 1500 } });
        const auto mist = m.add (0, 6, "reverb.brown-tank", { { "dwell", 7 }, { "mixer", 2.4f }, { "tone", 3.5f }, { "decay", 2.8f } });
        m.song ("Groove", "Deeper In", { set (mud, { { "drive", 70 } }), set (pulse, { { "depth", 85 } }) }, "Mist", { set (mud, { { "drive", 15 } }), set (pulse, { { "speed", 3.3f } }), set (mist, { { "mixer", 5.4f } }) });
        m.macro (1, mud, "drive", 0, 110); m.macro (2, pulse, "depth"); m.macro (3, mist, "mixer", 0, 7); m.macro (4, pulse, "speed", 1, 12); m.macro (5, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Seagirl", "Two voices, one guitar, foam between them", 78, { -8.6f, 0.3f, -2.2f });
        m.tags (words ("guitar 기타 electric", kSpace, "seagirl sea girl 씨걸 바다 duet soft 부드러운 chorus 코러스 foam clean 클린 dreamy reverse pretty").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.black-panel-22", { { "volume", 3.6f }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (0, 1, "cab.delta-112k");
        const auto foam = m.add (0, 3, "modulation.three-line-chorus", { { "rate", 0.25f }, { "mix", 42 }, { "lfo", 2 }, { "enhance", 1 } });
        const auto undertow = m.add (0, 4, "delay.rewind", { { "time", 770 }, { "feedback", 20 }, { "mix", 14 }, { "highcut", 4500 } });
        const auto shore = m.add (0, 6, "reverb.swirl-hall", { { "time", 3.2f }, { "level", 28 }, { "moddepth", 60 }, { "modrate", 0.4f } });
        m.song ("One Voice", "Two Voices", { set (foam, { { "mix", 60 } }), set (shore, { { "level", 38 } }) }, "Undertow", { set (undertow, { { "mix", 44 }, { "feedback", 40 } }), set (shore, { { "level", 48 }, { "time", 6 } }) });
        m.macro (1, foam, "mix"); m.macro (2, undertow, "mix", 0, 60); m.macro (3, shore, "level", 0, 60); m.macro (4, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Our Vacuum", "Bare chords; the hall breathes in the gaps", 72, { -3.6f, -1.8f, 0.7f });
        m.tags (words ("guitar 기타 electric", kSpace, "our vacuum 아워 배큠 진공 bare quiet 조용한 slow 느린 ducking 더킹 breath gap reverb 공간 sad").c_str());
        m.instrument();
        const auto bare = m.add (0, 0, "amp.full-range-clean", { { "gain", 3.4f }, { "treble", 4.5f }, { "middle", 6.5f }, { "bass", 4.5f } });
        m.add (0, 1, "cab.junior-112");
        const auto breath = m.add (0, 4, "reverb.big-space", { { "decay", 5 }, { "mix", 42 }, { "ducking", 75 }, { "tone", 4 } });
        const auto dust = m.spare (0, 3, "texture.parlor-horn", { { "lowcut", 200 }, { "highcut", 3800 }, { "warble", 40 }, { "noise", 0 }, { "dust", 0 }, { "wet", 100 }, { "level", 3 } });
        m.song ("Bare", "Fuller", { set (breath, { { "ducking", 45 } }), set (bare, { { "gain", 4.4f } }) }, "Vacuum", { on (dust), set (breath, { { "ducking", 90 }, { "decay", 9 }, { "mix", 60 } }) });
        m.macro (1, breath, "ducking"); m.macro (2, breath, "mix", 0, 75); m.macro (3, breath, "decay", 1, 14); m.macro (4, bare, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Space Heavy", "Bass: slow, wide steps with a hollow sky", 64, { 1.6f, 0.8f, 1.6f });
        m.plays (Plays::bass, "finger");
        m.tags (words ("bass 베이스", kSpace, "space heavy title track bass guitar slow 느린 deep 저음 fretless 프렛리스 space 우주 finger 핑거 wide").c_str());
        m.instrument();
        m.path (1, -6);
        const auto steady = m.add (0, 0, "dynamics.low-control", { { "ratio", 1 }, { "mix", 90 }, { "attack", 18 } });
        const auto neck = m.add (0, 1, "pitch.fretless", { { "attack", 45 }, { "blur", 0 }, { "resonance", 35 }, { "voicing", 1 }, { "depth", 45 }, { "direct", 30 } });
        m.add (0, 2, "amp.upright-bass", { { "gain", 4.5f }, { "treble", -3 } });
        m.add (0, 3, "cab.light-b112");
        m.link (4, 0, 1, 0, Band::high, 220);
        const auto door = m.add (1, 4, "utility.volume", { { "position", 40 } });
        const auto sky = m.add (1, 5, "reverb.air-organ", { { "length", 7 }, { "filter", 1800 }, { "resonance", 20 }, { "shimmer", 20 }, { "mix", 85 }, { "texture", 2 } });
        m.song ("Steps", "Sky", { set (door, { { "position", 100 } }) }, "Weightless", { set (door, { { "position", 100 } }), set (neck, { { "depth", 80 } }), set (sky, { { "length", 14 }, { "shimmer", 55 }, { "filter", 3200 } }) });
        m.macro (1, door, "position"); m.macro (2, neck, "depth"); m.macro (3, sky, "filter", 400, 6000); m.macro (4, steady, "mix");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "When Vanishing", "Soft chords that leave before they end", 66, { -12, 3.5f, -1 });
        m.tags (words ("guitar 기타 electric", kSpace, "when vanishing 웬 배니싱 vanish fade 사라지는 soft 부드러운 slow 느린 granular ambient 앰비언트 fragile").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.velvet-low-gain", { { "gain", 3.6f }, { "treble", 5.5f }, { "middle", 5 }, { "bass", 4 } });
        m.add (0, 1, "cab.plain-112");
        const auto leave = m.add (0, 3, "dynamics.bow-in", { { "attack", 10 }, { "decay", 1300 }, { "mode", 1 }, { "mix", 75 } });
        const auto dust = m.add (0, 4, "delay.swarm", { { "time", 520 }, { "chop", 210 }, { "density", 35 }, { "mode", 2 }, { "amount", 35 }, { "feedback", 30 }, { "mix", 20 }, { "reverse", 35 }, { "highcut", 5000 } });
        const auto trace = m.add (0, 6, "reverb.held-breath", { { "mode", 0 }, { "decay", 60 }, { "input", 50 }, { "mix", 24 }, { "depth", 35 }, { "tone", 4800 } });
        m.song ("Leaving", "Staying", { off (leave), set (dust, { { "mix", 12 } }) }, "Only a Trace", { set (leave, { { "decay", 600 }, { "mix", 100 } }), set (dust, { { "mix", 38 } }), set (trace, { { "mix", 46 }, { "decay", 82 } }) });
        m.macro (1, leave, "decay", 200, 4000); m.macro (2, dust, "mix", 0, 50); m.macro (3, trace, "mix", 0, 60); m.macro (4, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Wednesday Overcast", "Grey strum that thickens like weather", 76, { -8, -0.2f, 1.1f });
        m.tags (words ("guitar 기타 electric", kSpace, "wednesday overcast 웬즈데이 오버캐스트 수요일 흐린 strum 스트럼 grey weather build fuzz 퍼즈 wall closing 마지막 곡").c_str());
        m.instrument();
        m.path (1, -3);
        const auto amp = m.add (0, 0, "amp.high-headroom-100", { { "volumeb", 4 }, { "treble", 4 }, { "middle", 5.5f }, { "bass", 5 } });
        m.add (0, 1, "cab.head-412");
        const auto drizzle = m.add (0, 4, "delay.amber", { { "time", 395 }, { "feedback", 28 }, { "mix", 16 }, { "highcut", 2400 } });
        const auto grey = m.add (0, 6, "reverb.motion-hall", { { "decay", 2.6f }, { "mix", 20 }, { "damping", 3500 } });
        m.link (0, 0, 1);
        const auto cloud = m.add (1, 0, "utility.volume", { { "position", 0 } });
        const auto fuzz = m.add (1, 1, "fuzz.quarry", { { "gain", 5 }, { "bass", 6 }, { "treble", 4 }, { "mode", 0 } });
        m.add (1, 2, "cab.weave-412e");
        m.add (1, 6, "reverb.motion-hall", { { "decay", 4 }, { "mix", 35 }, { "damping", 3000 } });
        m.song ("Grey", "Thicker", { set (cloud, { { "position", 65 } }) }, "Storm", { set (cloud, { { "position", 100 } }), set (fuzz, { { "gain", 7.5f } }), set (drizzle, { { "mix", 28 } }) });
        m.macro (1, cloud, "position"); m.macro (2, fuzz, "gain"); m.macro (3, grey, "mix", 0, 45); m.macro (4, drizzle, "mix", 0, 40); m.macro (5, amp, "treble");
        all.push_back (m.done());
    }
}

void manAlive (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "Cellular", "Bass: a nervous loop, wires crossing above", 133, { -2.2f, 1, 3.9f });
        m.plays (Plays::bass, "pick drive");
        m.tags (words ("bass 베이스", kMan, "cellular 셀룰러 bass guitar loop 반복 nervous pick 피크 post punk 포스트 펑크 drive 드라이브 phone wires saxophone").c_str());
        m.instrument();
        const auto grip = m.add (0, 0, "dynamics.rms-vca", { { "threshold", -18 }, { "ratio", 1 }, { "output", 4 } });
        const auto wire = m.add (0, 1, "drive.quay", { { "drive", 5 }, { "presence", 5.5f }, { "blend", 6.5f }, { "mid", 6 }, { "bass", 5.5f } });
        m.add (0, 2, "cab.tower-b808");
        const auto cross = m.spare (0, 4, "modulation.two-tower-phaser", { { "rateA", 3.5f }, { "rateB", 2 }, { "depthA", 7 }, { "depthB", 6 } });
        const auto room = m.add (0, 6, "reverb.motion-room", { { "decay", 0.4f }, { "mix", 10 }, { "lowcut", 200 } });
        m.song ("Loop", "Crossed Wires", { on (cross) }, "Dropped Call", { set (wire, { { "drive", 8 }, { "bass", 2.5f }, { "presence", 8 } }), set (room, { { "mix", 26 }, { "decay", 1.2f } }) });
        m.macro (1, wire, "drive"); m.macro (2, wire, "presence"); m.macro (3, cross, "rateA"); m.macro (4, room, "mix", 0, 35); m.macro (5, grip, "threshold", -36, 0);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Stoned Again", "Two grinding notes, over and over", 147, { -2.3f, 0.7f, 5 });
        m.tags (words ("guitar 기타 electric", kMan, "stoned again 스톤드 어게인 riff 리프 grind heavy 무거운 fuzz 퍼즈 sludge punk 펑크 dark repeat drone").c_str());
        m.instrument();
        const auto grind = m.add (0, 0, "drive.gabbro", { { "distortion", 5 }, { "filter", 4.5f }, { "fat", 1 } });
        const auto amp = m.add (0, 1, "amp.pictorial-80", { { "volume", 5 }, { "treble", 5 }, { "bass", 5 }, { "drive", 4 }, { "fac", 1 } });
        m.add (0, 2, "cab.slab-412e");
        const auto wall = m.add (0, 5, "reverb.gated-burst", { { "decay", 0.35f }, { "mix", 18 } });
        const auto head = m.spare (0, 3, "modulation.current-phaser", { { "color", 1 }, { "rate", 1 }, { "mix", 50 } });
        m.song ("Grind", "Again", { set (grind, { { "distortion", 7.5f } }) }, "Heavy Head", { on (head), set (grind, { { "distortion", 8.5f }, { "filter", 6.5f } }), set (wall, { { "mix", 32 }, { "decay", 0.8f } }) });
        m.macro (1, grind, "distortion"); m.macro (2, grind, "filter"); m.macro (3, wall, "mix", 0, 45); m.macro (4, amp, "volume", 3, 8.5f); m.macro (5, head, "rate");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Alone, Omen 3", "Rolling clean chords that lift into noise", 66, { 9.6f, 0, -2.2f });
        m.tags (words ("guitar 기타 electric", kMan, "alone omen 3 얼론 오멘 3 rolling chords 코드 clean 클린 lift noise 노이즈 comfort slow 느린 shoegaze 슈게이즈 build").c_str());
        m.instrument();
        const auto roll = m.add (0, 0, "dynamics.fixed-slope", { { "sens", 4.5f } });
        const auto amp = m.add (0, 1, "amp.silver-panel-100", { { "volume", 4 }, { "channel", 1 }, { "treble", 5.5f }, { "middle", 5 }, { "bass", 4 }, { "master", 5 } });
        m.add (0, 2, "cab.stage-212k");
        const auto vibe = m.add (0, 3, "modulation.warp-vibe", { { "rate", 1.1f }, { "intensity", 40 }, { "mix", 40 } });
        const auto noise = m.spare (0, 5, "reverb.velvet-blur", { { "mode", 0 }, { "fuzzon", 1 }, { "fuzz", 45 }, { "blend", 45 }, { "decay", 65 }, { "depth", 45 }, { "fuzzlevel", -2 } });
        const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.8f }, { "level", 20 } });
        m.song ("Rolling", "Lifting", { on (noise), set (noise, { { "blend", 25 } }) }, "Noise", { on (noise), set (noise, { { "blend", 62 }, { "decay", 85 }, { "fuzz", 65 } }), set (vibe, { { "intensity", 70 } }) });
        m.macro (1, noise, "blend"); m.macro (2, vibe, "intensity"); m.macro (3, room, "level", 0, 45); m.macro (4, roll, "sens"); m.macro (5, amp, "volume", 2.5f, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Underclass", "Soft soul chords, a breath of brass beside", 65, { -7.1f, 0.3f, 0 });
        m.tags (words ("guitar 기타 electric", kMan, "underclass 언더클래스 soul 소울 chords 코드 brass 브라스 saxophone 색소폰 soft slow 느린 clean 클린 night").c_str());
        m.instrument();
        m.path (1, -6);
        const auto amp = m.add (0, 0, "amp.smooth-talker", { { "gain", 3.6f }, { "treble", 5 }, { "middle", 5.5f }, { "bass", 5 } });
        m.add (0, 1, "cab.compact-112");
        const auto soul = m.add (0, 3, "modulation.rotary-drum", { { "speed", 0 }, { "drive", 1 }, { "mix", 60 } });
        const auto club = m.add (0, 6, "reverb.era-rack", { { "mode", 4 }, { "decay", 1.7f }, { "mix", 18 } });
        m.link (0, 0, 1);
        const auto door = m.add (1, 0, "utility.volume", { { "position", 0 } });
        const auto brass = m.add (1, 1, "pitch.stop-sweep", { { "wave", 2 }, { "frequency", 1300 }, { "speed", 90 }, { "decay", 2200 }, { "pitch", 0 } });
        m.add (1, 2, "filter.eq-param3", { { "lowCut", 200 }, { "midGain", 4 }, { "midFreq", 1100 }, { "highCut", 4500 } });
        m.add (1, 6, "reverb.era-rack", { { "mode", 4 }, { "decay", 2.2f }, { "mix", 35 } });
        m.song ("Soul Chords", "Brass Beside", { set (door, { { "position", 80 } }) }, "Late Set", { set (door, { { "position", 100 } }), set (brass, { { "frequency", 2600 } }), set (soul, { { "speed", 1 }, { "mix", 75 } }), set (club, { { "mix", 28 } }) });
        m.macro (1, door, "position"); m.macro (2, brass, "frequency", 400, 6000); m.macro (3, club, "mix", 0, 45); m.macro (4, soul, "mix"); m.macro (5, amp, "gain", 2, 6.5f);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Perfecto Miserable", "Tender chords down a bad phone line", 81, { -6.9f, 0, 6.1f });
        m.tags (words ("guitar 기타 electric", kMan, "perfecto miserable 퍼펙토 미제라블 phone telephone 전화 tender ballad 발라드 lossy lo-fi 로파이 slow 느린 sad 슬픈").c_str());
        m.instrument();
        const auto tender = m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 4 }, { "attack", 4 } });
        const auto amp = m.add (0, 1, "amp.modern-tweed-15", { { "volumeb", 3.8f }, { "tone", 4.5f } });
        m.add (0, 2, "cab.ranch-112");
        const auto line = m.add (0, 4, "texture.thin-stream", { { "loss", 52 }, { "speed", 5 }, { "filter", 20 }, { "freq", 1300 }, { "verb", 15 }, { "global", 55 }, { "packets", 0 } });
        const auto room = m.add (0, 6, "reverb.quick-sheet", { { "wet", 1.8f }, { "decay", 1.8f } });
        m.song ("On the Phone", "In the Room", { set (line, { { "global", 15 } }), set (room, { { "wet", 2.6f } }) }, "Bad Line", { set (line, { { "loss", 82 }, { "global", 95 }, { "packets", 1 } }), set (room, { { "wet", 3.4f }, { "decay", 3.4f } }) });
        m.macro (1, line, "global"); m.macro (2, line, "loss"); m.macro (3, room, "wet", 0, 6); m.macro (4, tender, "sustain"); m.macro (5, amp, "volumeb", 2.5f, 7);
        all.push_back (m.done());
    }
}

// What was left of Man Alive!: with it the record is complete.
void aliveToo (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "Supermarché", "Shuffling low riff under strip lights", 72, { -4.5f, 0.1f, 1.5f });
        m.tags (words ("guitar 기타 electric", kMan, "supermarche supermarché supermarket 슈퍼마르셰 슈퍼마켓 riff 리프 low shuffle dark buzz humming saxophone").c_str());
        m.instrument();
        const auto lights = m.add (0, 0, "modulation.rust-bell", { { "freq", 38 }, { "mix", 18 }, { "filter", 2400 }, { "range", 0 }, { "resonance", 20 } });
        const auto amp = m.add (0, 1, "amp.twin-voice-15", { { "volume1", 4.6f }, { "tone", 4.5f }, { "cut", 4 }, { "power", 0 } });
        m.add (0, 2, "cab.oval-609");
        const auto aisle = m.add (0, 5, "reverb.tiled-bath", { { "decay", 1.3f }, { "mix", 18 }, { "tone", 4 } });
        const auto cart = m.spare (0, 4, "delay.quadloop", { { "time", 416 }, { "pair12", 2 }, { "intensity", 3.5f }, { "mix", 26 } });
        m.song ("Shuffle", "Louder Aisle", { set (amp, { { "volume1", 6.4f }, { "tone", 6 } }) }, "Closing Time", { on (cart), set (lights, { { "mix", 45 } }), set (aisle, { { "mix", 34 }, { "decay", 2.4f } }) });
        m.macro (1, lights, "mix"); m.macro (2, amp, "volume1", 2.5f, 8); m.macro (3, aisle, "mix", 0, 45); m.macro (4, cart, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Comet Face", "Bass: spiky run down a dark street", 140, { -7.4f, 0.1f, 1.3f });
        m.plays (Plays::bass, "pick drive");
        m.tags (words ("bass 베이스", kMan, "comet face 코멧 페이스 혜성 bass guitar fast 빠른 pick 피크 drive 드라이브 post punk 포스트 펑크 chase night saxophone").c_str());
        m.instrument();
        m.path (1, -3);
        const auto pinch = m.add (0, 0, "dynamics.fet-limiter", { { "input", 6 }, { "attack", 4 }, { "release", 7 } });
        const auto amp = m.add (0, 1, "amp.stadium-300", { { "volume", 4.6f }, { "bass", 5 }, { "middle", 6.5f }, { "treble", 5.5f }, { "midfreq", 1 } });
        m.add (0, 2, "cab.flag-b410");
        m.link (1, 0, 1);
        const auto spike = m.add (1, 1, "drive.alley", { { "distortion", 5 }, { "clip", 6 } });
        const auto edge = m.add (1, 2, "filter.eq-param3", { { "lowCut", 280 }, { "midGain", 4 }, { "midFreq", 1600 }, { "highCut", 5500 } });
        const auto street = m.add (1, 5, "reverb.stairwell", { { "decay", 1.2f }, { "mix", 16 }, { "lowcut", 250 } });
        m.song ("Run", "Closer Behind", { set (spike, { { "distortion", 8 } }), lift (edge, 2) }, "Under the Bridge", { set (amp, { { "treble", 3 } }), set (street, { { "decay", 3 }, { "mix", 48 } }) });
        m.macro (1, spike, "distortion"); m.macro (2, amp, "middle"); m.macro (3, street, "mix", 0, 55); m.macro (4, pinch, "input", 3, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "The Dream", "A minute of nylon while the night runs back", 73, { -2.5f, -0.2f, 2.3f });
        m.tags (words ("guitar 기타 nylon acoustic 나일론 통기타 어쿠스틱", kMan, "the dream 더 드림 꿈 short 짧은 곡 interlude reverse 리버스 quiet 조용한 night").c_str());
        m.instrument();
        const auto nylon = m.add (0, 0, "filter.guitar-recast", { { "type", 6 }, { "body", 68 }, { "low", 0 }, { "high", -20 } });
        const auto worn = m.add (0, 1, "modulation.tape-colour", { { "wow", 48 }, { "saturation", 45 }, { "speed", 0 }, { "highcut", 5000 } });
        const auto night = m.add (0, 4, "reverb.twin-reversal", { { "program", 0 }, { "time", 640 }, { "mix", 26 }, { "feedback", 25 }, { "regen", 25 }, { "tone", 45 } });
        const auto lamp = m.add (0, 6, "reverb.near-air", { { "size", 1 }, { "mix", 10 } });
        m.song ("Dream", "Lamp", { off (night), set (lamp, { { "mix", 18 } }) }, "Running Back", { set (night, { { "mix", 62 }, { "regen", 50 } }), set (worn, { { "wow", 75 } }) });
        m.macro (1, night, "mix"); m.macro (2, worn, "wow"); m.macro (3, lamp, "mix", 0, 35); m.macro (4, nylon, "high");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Slinky", "Slinking line that leaves a wet trail", 77, { -4.4f, 0.8f, -0.6f });
        m.tags (words ("guitar 기타 electric", kMan, "slinky 슬링키 slink line wet 축축한 tail filter 필터 slow 느린 dark jazz 재즈 trip hop").c_str());
        m.instrument();
        const auto slink = m.add (0, 0, "filter.env-ladder", { { "amount", 3.5f }, { "cutoff", 5 }, { "resonance", 3 }, { "mix", 5.5f }, { "poles", 0 }, { "speed", 1 }, { "level", 12 } });
        const auto amp = m.add (0, 1, "amp.pentode-30", { { "volumeb", 4.2f }, { "cut", 5 } });
        m.add (0, 2, "cab.chapel-112");
        const auto trail = m.add (0, 5, "reverb.scatter-cave", { { "length", 3 }, { "diffuse", 60 }, { "dampen", 50 }, { "drag", 45 }, { "mix", 26 } });
        const auto step = m.spare (0, 4, "delay.oilcan", { { "time", 390 }, { "persist", 34 }, { "mix", 16 }, { "wobble", 50 } });
        m.song ("Slinking", "Upright", { off (slink), set (trail, { { "mix", 14 } }) }, "Trail", { on (step), set (slink, { { "resonance", 5.5f } }), set (trail, { { "mix", 48 }, { "length", 7 } }) });
        m.macro (1, slink, "amount"); m.macro (2, trail, "mix", 0, 60); m.macro (3, step, "mix", 0, 40); m.macro (4, slink, "cutoff"); m.macro (5, amp, "cut");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Airport Antenatal Airplane", "Keys: cabin hum, a chord behind glass", 73.5, { 3.1f, -1.3f, -0.7f });
        m.tags (words ("pad", kMan, "airport antenatal airplane 에어포트 안테네이털 에어플레인 비행기 공항 cabin hum synth pad 신스 패드 keys 건반 ambient 앰비언트 glass").c_str());
        const auto cabin = m.synth ("synth.cloud-keys", -8, { { "sound", 8 }, { "size", 380 }, { "density", 20 }, { "spray", 70 }, { "position", 30 }, { "scan", 5 }, { "attack", 180 }, { "release", 1400 }, { "lowpass", 3400 }, { "panspray", 60 } });
        const auto hull = m.add (0, 1, "filter.eq-param3", { { "lowGain", 4 }, { "lowFreq", 120 }, { "midGain", -4 }, { "midFreq", 700 } });
        const auto drift = m.add (0, 2, "modulation.frequency-shift", { { "freq", 1.2f }, { "direction", 2 }, { "mix", 35 }, { "feedback", 20 } });
        const auto gate = m.add (0, 5, "reverb.four-climates", { { "program", 1 }, { "decay", 3.5f }, { "damp", 55 }, { "mix", 24 } });
        m.song ("Cabin", "Window Seat", { set (cabin, { { "lowpass", 7000 } }), set (hull, { { "midGain", 0 } }) }, "Turbulence", { set (cabin, { { "spray", 500 }, { "density", 32 } }), set (drift, { { "freq", 5 }, { "mix", 60 } }), set (gate, { { "mix", 40 }, { "decay", 7 } }) });
        m.macro (1, cabin, "lowpass", 800, 12000); m.macro (2, drift, "mix"); m.macro (3, gate, "mix", 0, 55); m.macro (4, hull, "lowGain", -8, 10);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "(Don't Let the Dragon) Draag On", "Dragging chords with a breath after each", 51.5, { -3.9f, 0.8f, -2.3f });
        m.tags (words ("guitar 기타 electric", kMan, "don't let the dragon draag on dont let the dragon drag on 돈트 렛 더 드래곤 드래그 온 용 slow 느린 heavy chords 코드 swell breath sad 슬픈").c_str());
        m.instrument();
        const auto weight = m.add (0, 0, "dynamics.opto-bass", { { "compress", 4 } });
        const auto amp = m.add (0, 1, "amp.silver-panel-bass", { { "channel", 1 }, { "volume", 4.2f }, { "bass", 5 }, { "treble", 5.5f } });
        m.add (0, 2, "cab.broad-410");
        const auto drag = m.add (0, 3, "modulation.pitch-vibrato", { { "rate", 1.4f }, { "depth", 3.4f }, { "rise", 5 } });
        const auto breath = m.add (0, 6, "reverb.slow-bloom", { { "decay", 4.5f }, { "rise", 1 }, { "ducking", 60 }, { "mix", 38 }, { "damping", 3200 } });
        m.song ("Dragging", "Lifted", { set (amp, { { "volume", 5.4f } }), set (drag, { { "depth", 1.5f } }) }, "Breathing Fire", { set (amp, { { "volume", 7.4f } }), set (breath, { { "mix", 56 }, { "ducking", 25 }, { "decay", 8 } }) });
        m.macro (1, breath, "mix", 0, 70); m.macro (2, drag, "depth"); m.macro (3, amp, "volume", 2.5f, 8.5f); m.macro (4, breath, "ducking"); m.macro (5, weight, "compress");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Theme for the Cross", "Keys: a small piano, strings crossing it", 84.5, { -3.3f, -0.7f, -1.3f });
        m.tags (words ("chords", kMan, "theme for the cross 씸 포 더 크로스 십자가 piano 피아노 keys 건반 strings 스트링 instrumental hymn 찬송 jazz sad").c_str());
        m.path (1, -5);
        const auto piano = m.synth ("synth.attack-and-air", -4, { { "sound", 3 }, { "cutoff", -10 }, { "eq-high", -3 }, { "velocity", 88 }, { "chorus", 1 }, { "reverb", 1 } });
        const auto felt = m.add (0, 1, "drive.ferric", { { "saturation", 35 }, { "speed", 1 }, { "texture", 40 } });
        const auto nave = m.add (0, 6, "reverb.stairwell", { { "decay", 1.8f }, { "mix", 18 } });
        m.link (1, 0, 1);
        const auto door = m.add (1, 1, "utility.volume", { { "position", 0 } });
        const auto cross = m.add (1, 2, "pitch.ensemble-haze", { { "wave", 1 }, { "filter", 2100 }, { "touch", 40 }, { "release", 1300 } });
        m.add (1, 6, "reverb.stairwell", { { "decay", 3 }, { "mix", 40 } });
        m.song ("Small Piano", "Strings", { set (door, { { "position", 100 } }) }, "Both, Higher", { set (door, { { "position", 100 } }), set (cross, { { "wave", 3 }, { "filter", 3800 } }), set (piano, { { "cutoff", 2 } }), set (nave, { { "mix", 30 } }) });
        m.macro (1, door, "position"); m.macro (2, piano, "cutoff", -28, 24); m.macro (3, nave, "mix", 0, 45); m.macro (4, felt, "saturation");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Energy Fleets", "Floating clean chords, stars on the radio", 66, { -3.2f, 0.2f, -1.2f });
        m.tags (words ("guitar 기타 electric", kMan, "energy fleets 에너지 플리츠 float 떠다니는 chords 코드 clean 클린 space 우주 radio stars 별 swell dreamy").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.black-panel-12", { { "volume", 3.6f }, { "treble", 6 }, { "bass", 4 } });
        m.add (0, 1, "cab.studio-112");
        const auto lift = m.add (0, 3, "modulation.weather-phaser", { { "speed", 0.15f }, { "wave", 1 }, { "regeneration", 30 }, { "depth", 60 } });
        const auto stars = m.add (0, 5, "delay.sixtyfour", { { "length", 3600 }, { "taps", 9 }, { "spread", 40 }, { "taper", 30 }, { "slurm", 25 }, { "tone", 10 }, { "mix", 18 } });
        const auto dark = m.add (0, 6, "reverb.star-field", { { "mode", 0 }, { "delay", 220 }, { "mix", 24 }, { "feedback", 55 }, { "lowcut", 200 } });
        m.song ("Floating", "Ground Control", { set (lift, { { "depth", 30 } }), set (stars, { { "mix", 6 } }), set (amp, { { "volume", 4.8f } }) }, "Fleets", { set (stars, { { "mix", 36 }, { "taps", 21 } }), set (dark, { { "mix", 42 }, { "feedback", 74 } }) });
        m.macro (1, stars, "mix", 0, 50); m.macro (2, lift, "depth"); m.macro (3, dark, "mix", 0, 60); m.macro (4, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Please Complete Thee", "Rising arpeggio that never quite arrives", 86.5, { -7.6f, -4.5f, -5 });
        m.tags (words ("guitar 기타 electric", kMan, "please complete thee 플리즈 컴플리트 디 arpeggio 아르페지오 rising 상승 shimmer 시머 closing 마지막 곡 hope longing slow").c_str());
        m.instrument();
        const auto even = m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 5 }, { "attack", 2 }, { "tone", 5 } });
        const auto amp = m.add (0, 1, "amp.glass-clean", { { "gain", 3.8f }, { "treble", 5 }, { "middle", 6 }, { "bass", 4 } });
        m.add (0, 2, "cab.cream-112");
        const auto rise = m.add (0, 4, "delay.twingrains", { { "program", 1 }, { "time", 347 }, { "feedback", 36 }, { "regen", 40 }, { "size", 60 }, { "mix", 20 }, { "tone", 50 } });
        const auto never = m.add (0, 6, "reverb.glint-bloom", { { "decay", 5 }, { "mix", 26 }, { "depth", 40 }, { "feedback", 45 } });
        m.song ("Rising", "Nearly", { set (amp, { { "gain", 5.2f } }), set (never, { { "mix", 36 } }) }, "Never", { set (rise, { { "mix", 40 }, { "regen", 65 } }), set (never, { { "mix", 50 }, { "decay", 10 } }) });
        m.macro (1, rise, "mix", 0, 50); m.macro (2, rise, "regen"); m.macro (3, never, "mix", 0, 60); m.macro (4, even, "sustain"); m.macro (5, amp, "gain", 2, 7);
        all.push_back (m.done());
    }
}
} // namespace krule_songs

void kingKruleSongs (const mr::Registry& registry, std::vector<StarterRig>& all)
{
    krule_songs::sixFeet (registry, all);
    krule_songs::ooz (registry, all);
    krule_songs::spaceHeavy (registry, all);
    krule_songs::manAlive (registry, all);
    krule_songs::aliveToo (registry, all);
}
