// A feature of its own: Slowdive, five albums, each a way of working and not one sound.
//
//   Just for a Day         washes: chorus in front of long halls, hardly any distortion
//   Souvlaki               clean arpeggios, and fuzz laid beside them instead of over them
//   Pygmalion              few notes, loops and gaps, no amplifier at all
//   Slowdive (2017)        defined notes, repeats in time behind them
//   everything is alive    guitars that move like a sequencer, synthesizer pads
//
// A preset bears the name of a song because that is what somebody looks for. The settings are
// our own, in the spirit of the records: what this band really used, and how it was set, is
// not claimed anywhere. The tempo sets the repeats; most are entries of a public list of tempos
// or our own starting point, none was measured on the record (Kit/evidence/10-slowdive.csv).
//
// None of these bends the chords with the arm or reverses them into a stack: that is Glide and
// Blur in ArtistRigs.cpp.

#include "RigMaker.h"

void slowdiveRigs (const mr::Registry&, std::vector<StarterRig>&);

namespace
{
using namespace rigs;

// What everybody types, then the album, then the song, the part and the instrument.
std::string slowdiveWords (const char* album, const char* own)
{
    return std::string ("slowdive slow dive 슬로우다이브 슬로다이브 슬로우 다이브 スロウダイヴ shoegaze 슈게이즈 슈게이징 dream pop 드림팝 ") + album + " " + own;
}
const char* const kSlowdiveDay       = "just for a day 저스트 포 어 데이 1991";
const char* const kSlowdiveSouvlaki  = "souvlaki 수블라키 1993";
const char* const kSlowdivePygmalion = "pygmalion 피그말리온 1995 ambient 앰비언트";
const char* const kSlowdiveSelf      = "slowdive 2017 self titled 셀프 타이틀 4집";
const char* const kSlowdiveAlive     = "everything is alive 에브리싱 이즈 얼라이브 2023 5집";
const char* const kSlowdiveGroup     = "Slowdive";

// The four that show how far apart these sounds lie: they stand first in the list.
void slowdiveFirst (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = kSlowdiveGroup;
    {   // The note runs on row 0 and is never touched. Its repeats run on row 1, held down while a note is struck.
        Make m (reg, g, "Sugar for the Pill", "2017: the clear note first, repeats behind", 98, { -9.2f, 0.7f, 2.7f });
        m.tags (slowdiveWords (kSlowdiveSelf, "sugar for the pill 슈가 포 더 필 guitar clean arpeggio delay 기타 클린 아르페지오 딜레이 lead riff 리프").c_str());
        m.instrument(); m.path (1, 1);
        m.add (0, 0, "dynamics.ota-blend", { { "comp", 1 }, { "blend", 55 } });
        m.add (0, 1, "amp.class-a-30", { { "volumeb", 3.2f }, { "treble", 5.5f }, { "bass", 4.5f }, { "cut", 3 } });
        m.add (0, 2, "cab.mixed-212");
        m.link (3, 0, 1);
        m.add (0, 4, "reverb.motion-room", { { "decay", 0.9f }, { "mix", 14 } });
        const auto echo = m.add (1, 3, "delay.courtesy", { { "note", k8D }, { "mix", 100 }, { "feedback", 34 }, { "threshold", -36 }, { "ducking", 12 }, { "release", 350 }, { "highcut", 4800 }, { "lowcut", 220 } });
        m.add (1, 4, "modulation.still-water-chorus", { { "mix", 50 } });
        const auto hall = m.add (1, 5, "reverb.motion-hall", { { "decay", 3 }, { "mix", 42 }, { "predelay", 30 }, { "lowcut", 250 } });
        m.song ("Arpeggio", "Refrain", { set (echo, { { "feedback", 46 }, { "level", 2.5f } }), set (hall, { { "mix", 58 }, { "decay", 4.5f } }) },
                "Ending", { set (echo, { { "note", k4 }, { "feedback", 58 }, { "level", 4 }, { "ducking", 18 } }), set (hall, { { "mix", 66 }, { "decay", 7 } }) });
        m.macro (1, echo, "level", -20, 6); m.macro (2, echo, "feedback", 0, 70); m.macro (3, hall, "mix", 0, 80);
        all.push_back (m.done());
    }
    {   // The clean guitar never stops. The fuzz is a second layer on row 1, opened by a level in front of its hall, so tails stay whole.
        Make m (reg, g, "When the Sun Hits", "1993: a clean floor opens into wide fuzz", 96, { -3.7f, -3.4f, -4 });
        m.tags (slowdiveWords (kSlowdiveSouvlaki, "when the sun hits 웬 더 선 히츠 guitar clean fuzz wall layer quiet loud 기타 클린 퍼즈 벽 레이어 chorus 후렴").c_str());
        m.instrument (-7); m.path (1, 3);
        m.link (0, 0, 1);
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 3.5f } });
        m.add (0, 1, "amp.black-panel-85", { { "volume", 3.2f }, { "treble", 5.5f }, { "middle", 5 }, { "bass", 4 } });
        m.add (0, 2, "cab.stage-212n");
        m.add (0, 3, "modulation.sweet-chorus", { { "rate", 0.45f }, { "depth", 38 } });
        const auto echo = m.add (0, 4, "delay.rack83", { { "note", k8D }, { "mix", 26 }, { "feedback", 30 }, { "moddepth", 20 } });
        const auto hall = m.add (0, 6, "reverb.open-hall", { { "time", 4.5f }, { "level", 42 }, { "lowcut", 120 } });
        const auto fuzz = m.add (1, 0, "fuzz.peat", { { "sustain", 6.5f }, { "tone", 4.5f } });
        m.add (1, 1, "cab.weave-412h");
        m.add (1, 2, "modulation.take-doubler", { { "voices", 1 }, { "slop", 45 }, { "timing", 22 }, { "dry", -12 }, { "wet", 0 } });
        const auto gate = m.add (1, 3, "utility.volume", { { "position", 0 } });
        const auto sky = m.add (1, 6, "reverb.sky-wash", { { "decay", 6 }, { "mix", 34 }, { "lowcut", 180 } });
        m.song ("Clear Floor", "Sun", { set (gate, { { "position", 100 } }) },
                "Last Sun", { set (gate, { { "position", 100 } }), set (fuzz, { { "sustain", 8 }, { "tone", 5.5f } }), set (sky, { { "mix", 50 }, { "decay", 10 } }), set (echo, { { "mix", 36 } }) });
        m.macro (1, gate, "position"); m.macro (2, hall, "level", 10, 75); m.macro (3, echo, "mix", 0, 55);
        all.push_back (m.done());
    }
    {   // Dub: the machine is played. Macro 1 takes the space away in one movement: fewer repeats, a smaller hall that steps back.
        Make m (reg, g, "Souvlaki Space Station", "1993: dub echoes, one macro thins the space", 138, { -8, 0.3f, 5 });
        m.tags (slowdiveWords (kSlowdiveSouvlaki, "souvlaki space station 수블라키 스페이스 스테이션 guitar dub delay echo 기타 덥 딜레이 에코 space 공간").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.ota-squash", { { "sustain", 4.5f } });
        m.add (0, 1, "amp.black-panel-40", { { "volume", 3.4f }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.broad-410");
        const auto echo = m.add (0, 4, "delay.sweep", { { "note", k4D }, { "feedback", 62 }, { "mix", 54 }, { "sweeprate", 0.12f }, { "sweepdepth", 70 }, { "start", 300 }, { "reso", 30 }, { "filter", 0 }, { "spread", 90 } });
        const auto space = m.add (0, 6, "reverb.big-space", { { "decay", 8 }, { "mix", 46 }, { "ducking", 45 }, { "tone", 4 }, { "lowcut", 160 } });
        m.song ("Orbit", "Thin Air", { set (echo, { { "feedback", 34 }, { "mix", 30 } }), set (space, { { "mix", 16 }, { "decay", 3 }, { "ducking", 80 } }) },
                "Drifting Off", { set (echo, { { "feedback", 72 }, { "mix", 62 }, { "sweeprate", 0.4f }, { "start", 550 } }), set (space, { { "mix", 56 }, { "decay", 11 }, { "ducking", 60 } }) });
        m.macro (1, echo, "feedback", 70, 22); m.macro (1, echo, "mix", 58, 24); m.macro (1, space, "mix", 52, 8); m.macro (1, space, "ducking", 35, 90);
        m.macro (2, echo, "start", 120, 1200); m.macro (3, space, "decay", 1, 14);
        all.push_back (m.done());
    }
    {   // No amplifier, no compressor, hardly a room: what the fingers do is all there is.
        Make m (reg, g, "Dagger", "1993: almost dry, every touch stays audible", 74, { -3.8f, 0.7f, 1.8f });
        m.tags (slowdiveWords (kSlowdiveSouvlaki, "dagger 대거 guitar acoustic dry fingerpicking 기타 어쿠스틱 통기타 드라이 핑거 ballad 발라드").c_str());
        m.instrument();
        const auto body = m.add (0, 0, "filter.acoustic-recast", { { "body", 55 }, { "high", -4 } });
        const auto tone = m.add (0, 1, "filter.eq-quick3", { { "low", -1.5f }, { "mid", -2 }, { "midFreq", 700 }, { "high", 1 } });
        const auto twin = m.spare (0, 2, "modulation.still-detune", { { "detune", 7 }, { "mix", 30 }, { "delay", 22 }, { "width", 100 }, { "lowcut", 200 } });
        const auto air = m.add (0, 3, "reverb.near-air", { { "size", 0 }, { "mix", 9 }, { "damping", 4500 }, { "lowcut", 150 } });
        m.song ("Close", "Under a Voice", { set (tone, { { "mid", -4 }, { "midFreq", 1400 }, { "low", -3 } }), set (air, { { "mix", 14 } }) },
                "Second Take", { on (twin), set (air, { { "mix", 20 }, { "size", 1 } }) });
        m.macro (1, air, "mix", 0, 45); m.macro (2, body, "body", 20, 90); m.macro (3, tone, "high", -8, 6);
        all.push_back (m.done());
    }
}

// Just for a Day: washes. Chorus, tremolo, flanger and long halls; one of nine gets loud.
void slowdiveDay (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = kSlowdiveGroup;
    {   // Three voices of chorus blur a strummed chord, the picked echo jumps from side to side.
        Make m (reg, g, "Catch the Breeze", "1991: strummed wash, breaks open at the end", 93, { -14.5f, 0.6f, -4.5f });
        m.tags (slowdiveWords (kSlowdiveDay, "catch the breeze 캐치 더 브리즈 guitar chorus strum wash crescendo 기타 코러스 스트럼 single").c_str());
        m.instrument();
        const auto fuzz = m.spare (0, 0, "fuzz.heather", { { "sustain", 4.5f }, { "tone", 4 } });
        m.add (0, 1, "amp.transistor-chorus-120", { { "volume", 1.8f }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.solid-212");
        const auto chorus = m.add (0, 3, "modulation.three-line-chorus", { { "rate", 0.3f }, { "left", 70 }, { "centre", 40 }, { "right", 70 }, { "mix", 55 } });
        const auto echo = m.add (0, 4, "delay.volley", { { "note", k8D }, { "mix", 30 }, { "feedback", 38 }, { "filter", 35 } });
        const auto hall = m.add (0, 6, "reverb.mellow-hall", { { "time", 5 }, { "level", 58 }, { "moddepth", 35 }, { "lowcut", 150 } });
        m.song ("Breeze", "Picked", { set (echo, { { "mix", 42 }, { "feedback", 48 } }), set (chorus, { { "mix", 40 } }) },
                "Gale", { on (fuzz), set (hall, { { "time", 8 }, { "level", 78 } }), set (chorus, { { "mix", 62 }, { "enhance", 3 } }) });
        m.macro (1, hall, "level", 10, 80); m.macro (2, echo, "mix", 0, 60); m.macro (3, chorus, "mix", 0, 80);
        all.push_back (m.done());
    }
    {   // A small guitar with doubled strings in front, bowed strings that follow the chord on row 1.
        Make m (reg, g, "Spanish Air", "1991: doubled strings, a slow section behind", 84, { -7.9f, -0.6f, 0 });
        m.tags (slowdiveWords (kSlowdiveDay, "spanish air 스패니시 에어 guitar 12 string twelve acoustic strings orchestra 기타 12현 스트링 opening 첫 곡 keys synth 건반 신스").c_str());
        m.instrument(); m.path (1, -5);
        m.link (0, 0, 1);
        const auto pairs = m.add (0, 0, "pitch.twelve", { { "blend", 55 }, { "detune", 6 }, { "spread", 14 }, { "treble", -1 } });
        m.add (0, 1, "filter.guitar-recast", { { "type", 5 }, { "body", 60 } });
        m.add (0, 3, "reverb.studio-plate", { { "decay", 3.5f }, { "mix", 30 }, { "tone", 5 } });
        const auto bows = m.add (1, 0, "pitch.ensemble-haze", { { "wave", 5 }, { "filter", 2200 }, { "decay", 300 }, { "release", 2600 }, { "level", -4 } });
        m.add (1, 1, "dynamics.auto-swell", { { "attack", 450 }, { "decay", 1200 } });
        const auto air = m.add (1, 3, "reverb.sky-wash", { { "decay", 9 }, { "mix", 60 }, { "modulation", 50 }, { "lowcut", 180 } });
        // The section itself, bowed by the keys, in the air it already has.
        const auto keys = m.keys (2, "synth.sample-keys", { -20.8f, 0.9f, 2.2f }, { { "sound", 8 }, { "converter", 1 }, { "rate", 24000 }, { "filter", 7000 }, { "attack", 160 }, { "damping", 900 }, { "keylevel", 45 }, { "spread", 70 } }, -3);
        m.link (3, 2, 1);
        m.song ("Guitar in Front", "Section", { set (bows, { { "filter", 4200 }, { "level", 0 } }), set (air, { { "mix", 70 } }), set (keys, { { "filter", 9500 }, { "attack", 90 } }) },
                "Open Air", { set (bows, { { "wave", 6 }, { "filter", 6500 }, { "level", 1 } }), set (air, { { "decay", 16 }, { "mix", 78 } }), set (pairs, { { "blend", 85 } }), set (keys, { { "filter", 12000 }, { "attack", 350 }, { "damping", 1600 } }) });
        m.macro (1, bows, "level", -24, 4); m.macro (2, pairs, "blend"); m.macro (3, air, "mix", 20, 90);
        all.push_back (m.done());
    }
    {   // The pick is clear, then the old two-way ensemble starts to sway inside a plate.
        Make m (reg, g, "Celia's Dream", "1991: a clear pick, then the sway begins", 72, { -13.4f, 1.4f, -0.9f });
        m.tags (slowdiveWords (kSlowdiveDay, "celias dream celia's dream 셀리아스 드림 guitar ensemble chorus vibrato sway slow 기타 코러스 비브라토 느린").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 5 }, { "attack", 7 } });
        const auto sway = m.add (0, 1, "modulation.ensemble-chorus", { { "mode", 0 }, { "intensity", 6 }, { "output", 1 } });
        m.add (0, 2, "amp.pentode-15", { { "volume", 3.2f }, { "cut", 4 } });
        m.add (0, 3, "cab.chapel-112");
        const auto plate = m.add (0, 5, "reverb.bright-sheet", { { "time", 6 }, { "level", 52 }, { "tone", -12 }, { "moddepth", 45 }, { "lowcut", 140 } });
        m.song ("Dream", "Sway", { set (sway, { { "mode", 1 }, { "rate", 3 }, { "depth", 5 }, { "direct", 60 } }) },
                "Asleep", { set (sway, { { "intensity", 9 } }), set (plate, { { "time", 10 }, { "level", 75 } }) });
        m.macro (1, sway, "intensity"); m.macro (2, plate, "level", 10, 75); m.macro (3, plate, "time", 1.5f, 10);
        all.push_back (m.done());
    }
    {   // The hall lies in front of the tremolo: note and space sink and rise together.
        Make m (reg, g, "Ballad of Sister Sue", "1991: note and hall sink in one slow pulse", 128, { -6.3f, 1.1f, 2.1f });
        m.tags (slowdiveWords (kSlowdiveDay, "ballad of sister sue 발라드 오브 시스터 수 guitar tremolo dark slide 기타 트레몰로 어두운 slow").c_str());
        m.instrument();
        m.add (0, 0, "drive.linen", { { "boost", 3 } });
        m.add (0, 1, "amp.black-panel-pro", { { "volume", 3.8f }, { "treble", 4.5f }, { "bass", 4.5f } });
        m.add (0, 2, "cab.stage-212k");
        const auto cave = m.add (0, 3, "reverb.deep-cavern", { { "decay", 8 }, { "mix", 46 }, { "tone", 3 } });
        const auto pulse = m.add (0, 5, "modulation.crossover-tremolo", { { "note", k4 }, { "depth", 72 }, { "wave", 0 }, { "phase", 40 } });
        m.song ("Sinking", "Heavier", { set (pulse, { { "note", k2 }, { "depth", 90 } }), set (cave, { { "mix", 58 } }) }, "Surface", { off (pulse), set (cave, { { "mix", 40 }, { "tone", 5 } }) });
        m.macro (1, pulse, "depth", 0, 100); m.macro (2, cave, "mix", 0, 80); m.macro (3, cave, "decay", 1.5f, 16);
        all.push_back (m.done());
    }
    {   // A pad: the attack is faded in, so guitar, piano or synthesizer become the same slow cloud.
        Make m (reg, g, "Erik's Song", "1991: a pad without attack, guitar or keys", 66, { 2.3f, 2.3f, 2.3f });
        m.tags (slowdiveWords (kSlowdiveDay, "eriks song erik's song 에릭스 송 pad instrumental keys synth piano guitar volume swell 패드 신스 피아노 키보드 기타 연주곡 스웰 건반").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -28 }, { "ratio", 4 }, { "attack", 0.5f } });
        const auto fade = m.add (0, 1, "dynamics.auto-swell", { { "attack", 550 }, { "decay", 1400 } });
        m.add (0, 2, "filter.slope-cut", { { "hpFreq", 110 }, { "lpFreq", 2600 } });
        m.add (0, 3, "modulation.voices-chorus", { { "rate", 0.25f }, { "depth", 45 }, { "voices", 2 }, { "mix", 50 }, { "width", 100 } });
        const auto echo = m.add (0, 4, "delay.felt", { { "note", k4 }, { "mix", 40 }, { "feedback", 52 }, { "softness", 90 } });
        const auto cloud = m.add (0, 6, "reverb.cumulus", { { "decay", 14 }, { "mix", 62 }, { "tone", 5 }, { "lowend", 40 } });
        // The pad itself: two slow pulses that open late, through the echo and the cloud of the guitar.
        const auto keys = m.keys (1, "synth.five-voice", { -14, -0.4f, -0.1f }, { { "cutoff", 480 }, { "resonance", 1.5f }, { "env-amount", 2.8f }, { "filter-keys", 1 }, { "revision", 0 }, { "lfo-rate", 0.3f }, { "lfo-amount", 4 }, { "wheel-to", 3 }, { "shape-a", 1 }, { "width-a", 42 }, { "shape-b", 1 }, { "freq-b", -12 }, { "fine-b", 8 }, { "mix-a", 7 }, { "mix-b", 7 }, { "voices", 1 }, { "filter-attack", 1 }, { "filter-decay", 3 }, { "filter-sustain", 6 }, { "filter-release", 2 }, { "amp-attack", 0.5f }, { "amp-sustain", 9 }, { "amp-release", 1.6f }, { "velocity", 0 }, { "spread", 45 } });
        m.link (4, 1, 0);
        m.song ("Pad", "Slower", { set (fade, { { "attack", 1300 } }), set (cloud, { { "decay", 22 }, { "mix", 72 } }), set (keys, { { "amp-attack", 1.1f }, { "filter-attack", 2 }, { "amp-release", 2.4f } }) }, "With the Attack", { off (fade), set (echo, { { "mix", 32 } }), set (keys, { { "amp-attack", 0.01f }, { "filter-attack", 0.05f }, { "filter-decay", 1.2f }, { "filter-sustain", 4 } }) });
        m.macro (1, fade, "attack", 40, 2500); m.macro (2, cloud, "mix", 10, 90); m.macro (3, echo, "mix", 0, 65);
        all.push_back (m.done());
    }
    {   // Only the top half turns over: below the crossover the guitar stays put, above it runs a flanger.
        Make m (reg, g, "Waves", "1991: a steady strum, only the top rolls over", 112, { -12.2f, -1.5f, -1.5f });
        m.tags (slowdiveWords (kSlowdiveDay, "waves 웨이브스 guitar flanger flange strum 기타 플랜저 스트럼 파도 crossover").c_str());
        m.instrument(); m.path (1);
        m.add (0, 0, "dynamics.ota-squash", { { "sustain", 4 } });
        m.add (0, 1, "amp.pentode-30", { { "volumeb", 3.6f }, { "cut", 4 } });
        m.add (0, 2, "cab.chapel-212g");
        m.split (3, 0, 1, 900);
        m.add (0, 4, "utility.gain");
        const auto roll = m.add (1, 3, "modulation.glass-flanger", { { "note", k1 }, { "range", 7.5f }, { "color", 6.5f }, { "spread", 90 }, { "blend", 50 } });
        const auto drift = m.add (1, 4, "delay.ripple", { { "note", k8 }, { "mix", 32 }, { "feedback", 34 }, { "moddepth", 60 }, { "width", 100 } });
        const auto hall = m.add (1, 6, "reverb.orbit-hall", { { "decay", 6 }, { "mix", 44 }, { "orbit", 80 } });
        m.song ("Rolling In", "Breakers", { set (roll, { { "color", 9 }, { "range", 9 } }), set (hall, { { "mix", 56 } }) }, "Low Water", { set (roll, { { "blend", 15 }, { "volume", 9 } }), set (drift, { { "mix", 46 }, { "feedback", 50 } }), set (hall, { { "decay", 10 } }) });
        m.macro (1, roll, "color"); m.macro (2, hall, "mix", 0, 80); m.macro (3, drift, "mix", 0, 60);
        all.push_back (m.done());
    }
    {   // Chiming and short: the chorus stands in front of the amplifier, the room is over at once.
        Make m (reg, g, "Brighter", "1991: short, bright strums, a quick shimmer", 104, { -7.6f, 0.9f, 0.8f });
        m.tags (slowdiveWords (kSlowdiveDay, "brighter 브라이터 guitar jangle chime strum rhythm chorus 기타 쟁글 리듬 스트럼 코러스").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.shunt-jfet", { { "sustain", 5 } });
        const auto shimmer = m.add (0, 1, "modulation.compact-chorus", { { "rate", 4.5f }, { "depth", 6 }, { "blend", 50 } });
        const auto amp = m.add (0, 2, "amp.top-boost-30", { { "volume", 3.8f }, { "treble", 6.5f }, { "bass", 3 }, { "cut", 2 } });
        m.add (0, 3, "cab.chapel-212");
        const auto room = m.add (0, 5, "reverb.warm-room", { { "time", 1.1f }, { "level", 38 }, { "size", 1 } });
        m.song ("Strum", "Edge", { set (amp, { { "volume", 6.8f } }) }, "Glitter", { set (shimmer, { { "rate", 6 }, { "depth", 8 } }), set (room, { { "level", 55 }, { "time", 1.6f } }) });
        m.macro (1, amp, "volume", 2.5f, 8); m.macro (2, shimmer, "depth"); m.macro (3, room, "level", 0, 80);
        all.push_back (m.done());
    }
    {   // For a bass: the string itself straight down the middle, chorus only on its upper half.
        Make m (reg, g, "The Sadman", "1991: bass in the middle, a slow glow on top", 80, { -7.9f, -0.1f, 1 });
        m.plays (Plays::bass);
        m.tags (slowdiveWords (kSlowdiveDay, "the sadman sad man 새드맨 bass 베이스 chorus 코러스 low 저음 role").c_str());
        m.instrument(); m.path (1, 4);
        const auto comp = m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 } });
        m.add (0, 1, "amp.flip-top-30", { { "volume", 4 }, { "bass", 5.5f }, { "treble", 4.5f } });
        m.add (0, 2, "cab.flip-b115");
        m.link (3, 0, 1, 8, Band::high, 180);
        const auto glow = m.add (1, 3, "modulation.paired-chorus", { { "mode", 3 }, { "mix", 70 } });
        const auto hall = m.add (1, 5, "reverb.orbit-hall", { { "decay", 5 }, { "mix", 55 }, { "tone", 4 } });
        m.song ("Centre", "Glow", { set (glow, { { "mode", 9 }, { "level", 3 } }), set (hall, { { "mix", 72 } }) }, "Bare", { off (glow), set (hall, { { "mix", 30 }, { "decay", 2.5f } }) });
        m.macro (1, comp, "compress", 1, 9); m.macro (2, hall, "mix", 0, 90); m.macro (3, glow, "level", -12, 6);
        all.push_back (m.done());
    }
    {   // One long climb: macro 1 is the whole song, from a clean room to a flood.
        Make m (reg, g, "Primal", "1991: one macro climbs from hush to flood", 71, { -9.9f, 2.2f, 4 });
        m.tags (slowdiveWords (kSlowdiveDay, "primal 프라이멀 guitar crescendo build wall drive noise 기타 크레센도 드라이브 벽 closing 마지막 곡").c_str());
        m.instrument();
        const auto dirt = m.add (0, 0, "drive.flint", { { "distortion", 1.5f }, { "filter", 5 }, { "blend", 45 } });
        const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 4 }, { "treble", 5 }, { "middle", 6 }, { "bass", 4 }, { "master", 6 } });
        m.add (0, 2, "cab.head-412");
        const auto echo = m.add (0, 4, "delay.ferric", { { "note", k4 }, { "mix", 22 }, { "feedback", 40 }, { "wow", 35 }, { "spring", 0 } });
        const auto flood = m.add (0, 6, "reverb.four-climates", { { "program", 0 }, { "decay", 9 }, { "mix", 34 }, { "mod", 2 }, { "damp", 30 } });
        m.song ("Hush", "Climb", { set (dirt, { { "distortion", 5 }, { "blend", 80 } }), set (echo, { { "mix", 30 } }), set (flood, { { "mix", 44 } }) },
                "Flood", { set (dirt, { { "distortion", 8 }, { "blend", 100 }, { "filter", 4 } }), set (amp, { { "volumeb", 5 } }), set (echo, { { "mix", 38 }, { "feedback", 52 } }), set (flood, { { "mix", 60 }, { "decay", 15 } }) });
        m.macro (1, dirt, "distortion", 0.5f, 9); m.macro (1, dirt, "blend", 25, 100); m.macro (1, flood, "mix", 25, 65);
        m.macro (2, echo, "mix", 0, 55); m.macro (3, flood, "decay", 2, 18);
        all.push_back (m.done());
    }
}

// Souvlaki: clean arpeggios, and layers that come in beside them.
void slowdiveSouvlaki (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = kSlowdiveGroup;
    {   // Two takes of one strum, one in each ear, with a rack chorus between them. The first attack stays.
        Make m (reg, g, "Alison", "1993: one strum becomes two chorused guitars", 99, { -2.8f, 0.2f, -1 });
        m.tags (slowdiveWords (kSlowdiveSouvlaki, "alison 앨리슨 guitar strum rhythm chorus double track 기타 스트럼 리듬 코러스 더블 lead 리드").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.ota-blend", { { "comp", 1 }, { "blend", 65 } });
        const auto push = m.spare (0, 1, "drive.birch", { { "gain", 4 }, { "treble", 5.5f }, { "bass", 5 } });
        const auto amp = m.add (0, 2, "amp.black-panel-85", { { "volume", 3.6f }, { "treble", 6 }, { "middle", 6 }, { "bass", 3.5f } });
        m.add (0, 3, "cab.stage-212k");
        const auto two = m.add (0, 4, "delay.doubler", { { "time", 28 }, { "moddepth", 25 }, { "pan1", -90 }, { "pan2", 90 } });
        const auto chorus = m.add (0, 5, "modulation.still-water-chorus", { { "sw1", 0 }, { "sw3", 1 }, { "input", 1 }, { "mix", 55 } });
        const auto echo = m.spare (0, 6, "delay.tilt", { { "note", k8D }, { "mix", 34 }, { "feedback", 36 }, { "tone", 60 } });
        const auto plate = m.add (0, 7, "reverb.motion-plate", { { "decay", 3 }, { "mix", 30 }, { "lowcut", 160 } });
        m.song ("Two Strums", "Refrain", { on (push), set (plate, { { "mix", 38 } }) }, "Melody", { on (push), on (echo), set (two, { { "time", 14 } }), set (plate, { { "mix", 42 }, { "decay", 4.5f } }) });
        m.macro (1, chorus, "mix", 0, 80); m.macro (2, amp, "volume", 2.5f, 7); m.macro (3, plate, "mix", 0, 65);
        all.push_back (m.done());
    }
    {   // Left and right answer at different lengths, neither fills the middle.
        Make m (reg, g, "Machine Gun", "1993: loose repeats at the sides, open middle", 77, { -12.9f, -1.1f, 3.9f });
        m.tags (slowdiveWords (kSlowdiveSouvlaki, "machine gun 머신 건 guitar acoustic strum stereo delay 기타 어쿠스틱 스테레오 딜레이").c_str());
        m.instrument();
        m.add (0, 0, "filter.acoustic-shimmer", { { "mode", 1 }, { "body", 4.5f }, { "top", 5 }, { "shimmer", 2 } });
        m.add (0, 1, "dynamics.optical-leveler", { { "peakReduction", 3.5f }, { "gain", 2 } });
        const auto pair = m.add (0, 3, "delay.twin", { { "mode", 2 }, { "note_time", k4 }, { "note_time2", k8D }, { "feedback", 36 }, { "feedback2", 28 }, { "type1", 3 }, { "type2", 3 }, { "mix", 34 }, { "highcut", 4200 }, { "highcut2", 5200 }, { "moddepth", 35 }, { "spread", 100 } });
        const auto room = m.add (0, 5, "reverb.deep-room", { { "mode", 3 }, { "decay", 2.4f }, { "mix", 26 } });
        m.song ("Loose", "Fuller", { set (pair, { { "mix", 44 }, { "feedback", 50 }, { "feedback2", 42 } }), set (room, { { "mix", 36 } }) }, "Close", { set (pair, { { "mix", 18 } }), set (room, { { "mix", 14 } }) });
        m.macro (1, pair, "mix", 0, 60); m.macro (2, pair, "moddepth"); m.macro (3, room, "mix", 0, 60);
        all.push_back (m.done());
    }
    {   // The melody line under it: long, soft notes that lead.
        Make m (reg, g, "Machine Gun Bass", "1993: long, singing bass notes that lead", 77, { -8.2f, 0.2f, -0.5f });
        m.plays (Plays::bass);
        m.tags (slowdiveWords (kSlowdiveSouvlaki, "machine gun 머신 건 bass 베이스 melodic long notes 멜로디 fretless 프렛리스 role").c_str());
        m.instrument();
        const auto hold = m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 5.5f }, { "gain", 2.5f } });
        const auto neck = m.add (0, 1, "pitch.fretless", { { "voicing", 1 }, { "attack", 40 }, { "blur", 5 }, { "depth", 85 } });
        m.add (0, 2, "amp.silver-panel-bass", { { "volume", 3.6f }, { "bass", 5 }, { "treble", 5 } });
        m.add (0, 3, "cab.dome-b215");
        const auto wide = m.add (0, 4, "filter.bass-chorus", { { "rate", 0.35f }, { "depth", 40 }, { "effect", 45 }, { "layout", 2 }, { "lowCut", 250 } });
        const auto plate = m.add (0, 6, "reverb.sheet-metal", { { "mode", 9 }, { "decay", 2.4f }, { "mix", 14 }, { "lowcut", 350 } });
        m.song ("Singing", "Wider", { set (wide, { { "effect", 70 }, { "depth", 55 } }) }, "Fretted", { off (neck), set (plate, { { "mix", 22 } }) });
        m.macro (1, hold, "peakReduction", 2, 8); m.macro (2, wide, "effect", 0, 100); m.macro (3, plate, "mix", 0, 45);
        all.push_back (m.done());
    }
    {   // Short, hard strokes; the space grows after each one and stops with a cut.
        Make m (reg, g, "40 Days", "1993: hard strokes, space swells in the gaps", 88, { -14, 1.3f, 4.2f });
        m.tags (slowdiveWords (kSlowdiveSouvlaki, "40 days forty days 포티 데이즈 guitar drive gated reverb rhythm lead 기타 드라이브 게이트 리버브 리듬").c_str());
        m.instrument();
        const auto drive = m.add (0, 0, "drive.lantern", { { "drive", 4.5f }, { "high", 5.5f }, { "low", 4 } });
        m.add (0, 1, "amp.wide-tweed", { { "volumeb", 4 }, { "tone", 6 } });
        m.add (0, 2, "cab.tweed-112");
        const auto grow = m.add (0, 4, "reverb.shaped-tail", { { "shape", 5 }, { "decay", 0.9f }, { "mix", 46 }, { "diffusion", 85 }, { "mod", 30 }, { "lowcut", 160 } });
        const auto echo = m.spare (0, 5, "delay.nightbucket", { { "note", k8 }, { "mix", 34 }, { "regen", 42 } });
        m.song ("Strokes", "Growing", { set (grow, { { "shape", 6 }, { "decay", 1.4f }, { "mix", 56 } }) }, "Line on Top", { on (echo), set (drive, { { "drive", 7 }, { "high", 6.5f } }), set (grow, { { "mix", 40 } }) });
        m.macro (1, drive, "drive"); m.macro (2, grow, "mix", 0, 75); m.macro (3, grow, "decay", 0.3f, 1.8f);
        all.push_back (m.done());
    }
    {   // The note stays below; an octave of it is thrown into the air and hangs there.
        Make m (reg, g, "Sing", "1993: a low line, its ghost an octave above", 80, { 1.9f, -0.6f, -2.2f });
        m.tags (slowdiveWords (kSlowdiveSouvlaki, "sing 싱 guitar keys synth loop ambient octave 기타 키보드 신스 루프 앰비언트 옥타브 건반").c_str());
        m.instrument(); m.path (1, -5);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -26 }, { "ratio", 4 }, { "attack", 0.2f }, { "knee", 9 } });
        m.link (1, 0, 1);
        m.add (0, 1, "filter.slope-cut", { { "hpFreq", 60 }, { "lpFreq", 3200 } });
        const auto tape = m.add (0, 3, "delay.reel", { { "note", k4 }, { "mix", 32 }, { "feedback", 46 }, { "wow", 55 }, { "age", 55 }, { "mode", 1 } });
        m.add (1, 1, "filter.slope-cut", { { "hpFreq", 420 }, { "lpFreq", 9000 } });
        const auto ghost = m.add (1, 2, "reverb.octave-haze", { { "decay", 12 }, { "mix", 100 }, { "intensity", 80 }, { "predelay", 90 } });
        m.add (1, 4, "modulation.studio-tremolo", { { "mode", 1 }, { "rate", 0.17f }, { "depth", 60 } });
        // A soft glassy loop for the keys. It throws the same ghost as the guitar and runs over the same tape.
        const auto keys = m.keys (2, "synth.six-op", { -7.2f, -0.8f, 2 }, { { "sound", 9 }, { "modulation", 70 }, { "attack", 0.5f }, { "detune", 6 }, { "release", 1.2f }, { "velocity", 70 } });
        m.link (1, 2, 1); m.link (3, 2, 0, -6);
        m.song ("Line", "Floating", { lift (ghost, 5), set (ghost, { { "decay", 17 } }), set (keys, { { "modulation", 95 } }) }, "Only the Ghost", { set (tape, { { "mix", 60 }, { "feedback", 60 } }), lift (ghost, 8), set (ghost, { { "intensity", 100 } }), set (keys, { { "modulation", 50 }, { "attack", 1.2f }, { "release", 2 } }) });
        m.macro (1, ghost, "level", -30, 6); m.macro (2, tape, "mix", 0, 65); m.macro (3, ghost, "decay", 2, 20);
        all.push_back (m.done());
    }
    {   // Flat strings, a thumb, a small box in a small room.
        Make m (reg, g, "Here She Comes", "1993: soft round bass, one note at a time", 75, { -1.8f, 1.6f, 0.7f });
        m.plays (Plays::bass);
        m.tags (slowdiveWords (kSlowdiveSouvlaki, "here she comes 히어 쉬 컴즈 bass 베이스 soft thumb flatwound upright 콘트라베이스 부드러운 role").c_str());
        m.instrument();
        const auto wood = m.add (0, 0, "filter.upright-bass", { { "low", 55 }, { "high", 35 }, { "mix", 70 } });
        const auto level = m.add (0, 1, "dynamics.fet-limiter", { { "input", 4 }, { "attack", 2 }, { "release", 5 } });
        m.add (0, 2, "amp.upright-bass", { { "gain", 4 }, { "treble", -3 } });
        m.add (0, 3, "cab.work-b115");
        const auto room = m.add (0, 5, "reverb.off-mic", { { "time", 0.9f }, { "level", 26 }, { "lowcut", 160 }, { "highcut", 4500 } });
        m.song ("Thumb", "Nearer", { set (wood, { { "mix", 35 }, { "high", 55 } }), set (room, { { "level", 14 } }) }, "Far Corner", { set (room, { { "level", 60 }, { "time", 2 } }) });
        m.macro (1, wood, "mix"); m.macro (2, level, "input", 2, 7); m.macro (3, room, "level", 0, 80);
        all.push_back (m.done());
    }
    {   // The bass of the same song: heavy, filtered, and an echo that is thrown on single notes.
        Make m (reg, g, "Souvlaki Space Station Bass", "1993: dub bass, echo thrown on single notes", 138, { -6.1f, -0.1f, 2.2f });
        m.plays (Plays::bass);
        m.tags (slowdiveWords (kSlowdiveSouvlaki, "souvlaki space station 수블라키 스페이스 스테이션 bass 베이스 dub reggae 덥 레게 low 저음 role").c_str());
        m.instrument(); m.path (1, 5);
        m.add (0, 0, "dynamics.fet-limiter", { { "input", 5 }, { "attack", 3 } });
        const auto low = m.add (0, 1, "filter.slope-cut", { { "hpFreq", 30 }, { "lpFreq", 900 }, { "lpSlope", 2 } });
        m.add (0, 2, "amp.british-bass-master");
        m.add (0, 3, "cab.flag-b810");
        m.link (4, 0, 1, 9, Band::high, 120);
        const auto send = m.add (1, 4, "utility.volume", { { "position", 0 } });
        const auto echo = m.add (1, 5, "delay.orbit", { { "note", k4D }, { "heads", 2 }, { "intensity", 6 }, { "mix", 100 }, { "wow", 45 }, { "highcut", 2600 }, { "spread", 70 } });
        m.add (1, 6, "reverb.drip-tank", { { "mix", 35 }, { "lowcut", 200 } });
        m.song ("Deep", "Throw", { set (send, { { "position", 100 } }) }, "Up the Neck", { set (low, { { "lpFreq", 3500 } }), set (send, { { "position", 45 } }) });
        m.macro (1, send, "position"); m.macro (2, low, "lpFreq", 250, 5000); m.macro (3, echo, "intensity", 1, 7.5f);
        all.push_back (m.done());
    }
    {   // One guitar that leans to the left and to the right, once in two bars.
        Make m (reg, g, "Altogether", "1993: a slow lean from left to right", 72, { -6.8f, 1.8f, 2.5f });
        m.tags (slowdiveWords (kSlowdiveSouvlaki, "altogether 올투게더 guitar pan tremolo stereo slow arpeggio 기타 패닝 트레몰로 스테레오 느린").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 5 } });
        m.add (0, 1, "amp.black-panel-22", { { "volume", 3.2f }, { "treble", 5 }, { "bass", 4 } });
        m.add (0, 2, "cab.delta-112k");
        const auto turn = m.add (0, 3, "modulation.rotary-drum", { { "speed", 0 }, { "mix", 60 }, { "drive", 1 }, { "slow", 0.5f }, { "spread", 160 } });
        const auto lean = m.add (0, 5, "modulation.trem-pan", { { "mode", 2 }, { "note", k1 }, { "depth", 55 } });
        const auto coil = m.add (0, 6, "reverb.combo-spring", { { "time", 3.5f }, { "level", 34 }, { "tone", -10 } });
        m.song ("Leaning", "Turning", { set (turn, { { "mix", 90 }, { "slow", 0.9f } }) }, "Wide Awake", { set (lean, { { "note", k2 }, { "depth", 80 } }), set (coil, { { "level", 50 } }) });
        m.macro (1, lean, "depth", 0, 100); m.macro (2, turn, "mix"); m.macro (3, coil, "level", 0, 70);
        all.push_back (m.done());
    }
    {   // The pulse stands in front of the hall here: the note beats, the tail does not. An octave below carries it.
        Make m (reg, g, "Melon Yellow", "1993: a low beat inside a tail that stands", 70, { -13.3f, -1.1f, -0.3f });
        m.tags (slowdiveWords (kSlowdiveSouvlaki, "melon yellow 멜론 옐로우 guitar tremolo octave pulse low heavy 기타 트레몰로 옥타브 저음 맥동").c_str());
        m.instrument();
        const auto low = m.add (0, 0, "pitch.low-chord", { { "octave", 45 }, { "range", 60 }, { "direct", 100 } });
        const auto fuzz = m.spare (0, 1, "fuzz.loam", { { "sustain", 5 }, { "tone", 3.5f } });
        m.add (0, 2, "amp.four-ten-tweed", { { "volumeb", 3.4f }, { "bass", 4 } });
        m.add (0, 3, "cab.tweed-410");
        const auto beat = m.add (0, 4, "modulation.square-tremolo", { { "note", k8 }, { "wave", 7 }, { "depth", 7.5f } });
        const auto hall = m.add (0, 6, "reverb.long-space", { { "wet", 7 }, { "decay", 8 }, { "damping", 6 }, { "modulation", 6 }, { "locut", 2 } });
        m.song ("Beat", "Burning", { on (fuzz), set (beat, { { "depth", 6 } }) }, "Tail Only", { set (beat, { { "note", k4 }, { "depth", 10 } }), set (hall, { { "wet", 9 }, { "decay", 11 } }) });
        m.macro (1, beat, "depth"); m.macro (2, hall, "wet", 1, 9); m.macro (3, low, "octave", 0, 100);
        all.push_back (m.done());
    }
}

// Pygmalion: no amplifier. A loop, a gap, one answer.
void slowdivePygmalion (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = kSlowdiveGroup;
    {   // The echo is a whole bar long. Play two notes, wait, and answer yourself.
        Make m (reg, g, "Rutti", "1995: play little, a bar later it answers", 60, { -11.3f, -0.7f, -5 });
        m.tags (slowdiveWords (kSlowdivePygmalion, "rutti 루티 guitar minimal long delay loop sparse 기타 미니멀 긴 딜레이 루프 여백 post rock 포스트록").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 4 }, { "gain", 2 } });
        m.add (0, 1, "filter.eq-tilt", { { "tilt", -1.5f } });
        const auto bar = m.add (0, 3, "delay.tilt", { { "note", k1 }, { "mix", 40 }, { "feedback", 44 }, { "tone", 35 }, { "highcut", 3800 }, { "width", 100 } });
        const auto room = m.add (0, 5, "reverb.small-space", { { "wet", 3.5f } });
        m.song ("One Answer", "Two Voices", { set (bar, { { "note", k2 }, { "feedback", 58 }, { "mix", 46 } }) }, "Field", { set (bar, { { "feedback", 78 }, { "mix", 50 }, { "highcut", 2000 } }), set (room, { { "wet", 9 }, { "decay", 2.5f } }) });
        m.macro (1, bar, "feedback", 0, 85); m.macro (2, bar, "highcut", 800, 9000); m.macro (3, bar, "mix", 0, 55); m.macro (4, room, "wet");
        all.push_back (m.done());
    }
    {   // Three hits spread over eight steps: a chord turns into a small machine.
        Make m (reg, g, "Crazy for You", "1995: one chord runs on as a pattern", 102, { 4.4f, 1, -0.3f });
        m.tags (slowdiveWords (kSlowdivePygmalion, "crazy for you 크레이지 포 유 guitar loop pattern sequence electronic 기타 루프 패턴 반복 일렉트로닉").c_str());
        m.instrument(); m.path (1, -2);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -28 }, { "ratio", 5 }, { "attack", 0.1f }, { "knee", 9 } });
        m.link (1, 0, 1, 0, Band::high, 300);
        const auto dots = m.add (1, 1, "delay.euclid", { { "note", k16 }, { "steps", 8 }, { "fill", 5 }, { "feedback", 30 }, { "mix", 100 }, { "spread", 100 }, { "highcut", 5200 } });
        const auto grit = m.add (1, 2, "delay.converter", { { "note", k4 }, { "mix", 18 }, { "feedback", 40 }, { "bits", 9 }, { "rate", 12000 } });
        const auto echo = m.add (1, 4, "reverb.star-field", { { "mode", 1 }, { "mix", 16 }, { "feedback", 50 }, { "delay", 294 }, { "lowcut", 250 } });
        m.song ("Machine", "Denser", { set (dots, { { "fill", 7 }, { "feedback", 52 } }) }, "Dissolving", { set (dots, { { "fill", 3 }, { "feedback", 72 } }), set (echo, { { "mix", 62 }, { "feedback", 80 } }) });
        m.macro (1, dots, "feedback", 0, 80); m.macro (2, dots, "fill", 1, 8); m.macro (3, echo, "mix", 0, 75); m.macro (4, grit, "mix", 0, 60);
        all.push_back (m.done());
    }
    {   // The lower half is a plain picked guitar. The upper half is remembered in pieces and comes back changed.
        Make m (reg, g, "Miranda", "1995: picked below, scraps of memory above", 92, { -3.5f, 0.1f, 1.5f });
        m.tags (slowdiveWords (kSlowdivePygmalion, "miranda 미란다 guitar sampler loop acoustic grain voice texture 기타 샘플러 루프 어쿠스틱 그레인 질감").c_str());
        m.instrument(); m.path (1, 1.5f);
        m.add (0, 0, "filter.acoustic-mic", { { "type", 0 }, { "treble", -10 } });
        m.link (1, 0, 1, 0, Band::high, 700);
        const auto scraps = m.add (1, 1, "grain.longmemory", { { "note", k4 }, { "amount", 100 }, { "repeats", 55 }, { "spread", 80 }, { "scan", 60 }, { "modifier", 5 }, { "modify", 45 }, { "width", 100 } });
        const auto fog = m.add (1, 3, "reverb.held-breath", { { "mix", 60 }, { "decay", 76 }, { "mode", 0 }, { "tone", 6500 } });
        m.song ("Scraps", "Higher", { set (scraps, { { "modifier", 0 }, { "modify", 50 } }), set (fog, { { "mix", 70 } }) }, "Almost Gone", { set (scraps, { { "repeats", 72 }, { "modify", 80 } }), set (fog, { { "decay", 88 }, { "mix", 82 } }) });
        m.macro (1, scraps, "amount"); m.macro (2, scraps, "modify"); m.macro (3, fog, "mix", 0, 90);
        all.push_back (m.done());
    }
    {   // Sixteen reflections that grow louder and end at once, in a sheet of metal.
        Make m (reg, g, "Trellisaze", "1995: metal echoes that crowd to the end", 74, { 1.4f, 1.6f, -0.3f });
        m.tags (slowdiveWords (kSlowdivePygmalion, "trellisaze 트렐리제이즈 guitar percussion metallic reflections dark 기타 퍼커션 금속 반사 어두운 sampler").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -26 }, { "ratio", 5 }, { "attack", 0.6f } });
        const auto ring = m.add (0, 1, "modulation.carrier-ring", {}, true, 0, 0.22f);
        const auto crowd = m.add (0, 3, "delay.sixtyfour", { { "length", 2400 }, { "taps", 14 }, { "spread", -45 }, { "taper", -70 }, { "slurm", 25 }, { "mix", 52 }, { "tone", -25 }, { "width", 100 } });
        const auto sheet = m.add (0, 5, "reverb.resonant-drift", { { "decay", 6 }, { "darkness", 60 }, { "freq", 480 }, { "mix", 22 }, { "resonance", 45 } });
        m.song ("Crowd", "Longer Fall", { set (crowd, { { "length", 4200 }, { "taps", 24 } }) }, "Bare Metal", { off (ring), set (crowd, { { "mix", 46 }, { "slurm", 60 } }), set (sheet, { { "mix", 40 }, { "freq", 900 } }) });
        m.macro (1, crowd, "mix", 0, 75); m.macro (2, crowd, "length", 400, 6000); m.macro (3, sheet, "mix", 0, 60);
        all.push_back (m.done());
    }
    {   // For a bass: each note is drawn like a bow and stays in the middle.
        Make m (reg, g, "Cello", "1995: bass notes drawn as with a bow", 60, { -3.1f, -2.6f, -0.2f });
        m.plays (Plays::bass);
        m.tags (slowdiveWords (kSlowdivePygmalion, "cello 첼로 bass 베이스 bow volume swell strings interlude 활 스웰 간주 role").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 6 }, { "gain", 3 } });
        const auto bow = m.add (0, 1, "dynamics.slow-bow-bass", { { "sens", 60 }, { "rise", 45 } });
        const auto string = m.add (0, 2, "pitch.ensemble-haze", { { "instrument", 1 }, { "wave", 0 }, { "filter", 1400 }, { "mix", 45 }, { "decay", 300 }, { "release", 900 }, { "level", -2 } });
        m.add (0, 3, "filter.eq-quick3", { { "low", -1 }, { "mid", 2 }, { "midFreq", 350 }, { "high", -5 } });
        const auto nave = m.add (0, 5, "reverb.era-rack", { { "mode", 4 }, { "decay", 4.5f }, { "mix", 30 }, { "size", 70 }, { "lowcut", 160 }, { "highcut", 5000 } });
        m.song ("Bowed", "Section", { set (string, { { "mix", 80 }, { "filter", 2200 } }) }, "Plucked", { off (bow), set (string, { { "mix", 25 } }), set (nave, { { "mix", 42 } }) });
        m.macro (1, bow, "rise", 5, 60); m.macro (2, string, "mix"); m.macro (3, nave, "mix", 0, 70);
        all.push_back (m.done());
    }
    {   // A muted chord, cut off by a gate, and one dark reflection from the other side. Nothing else.
        Make m (reg, g, "J's Heaven", "1995: a cut chord and one dark reflection", 84, { -6.3f, -0.1f, 1.5f });
        m.tags (slowdiveWords (kSlowdivePygmalion, "js heaven j's heaven 제이스 헤븐 guitar muted stab single echo beat 기타 뮤트 단음 에코 trip hop 트립합").c_str());
        m.instrument(); m.path (1, 0, 0.55f);
        const auto gate = m.add (0, 0, "dynamics.hard-gate", { { "open", -34 }, { "close", -38 }, { "hold", 90 }, { "decay", 70 } });
        m.link (1, 0, 1);
        m.add (0, 1, "drive.cassia");
        m.add (0, 2, "filter.eq-quick3", { { "low", 2 }, { "mid", 1.5f }, { "midFreq", 450 }, { "high", -3 } });
        const auto one = m.add (1, 1, "delay.murk", { { "time", 500 }, { "feedback", 0 }, { "mix", 100 }, { "tone", -55 }, { "drift", 1 } });
        const auto far = m.add (1, 3, "reverb.six-chambers", { { "mode", 0 }, { "time", 2.2f }, { "fx", -4 } });
        m.song ("Reflection", "Second One", { set (one, { { "feedback", 58 }, { "level", 4 } }) }, "Ungated", { off (gate), set (one, { { "tone", -20 } }), set (far, { { "fx", 4 }, { "time", 4 } }) });
        m.macro (1, one, "feedback", 0, 60); m.macro (2, one, "tone"); m.macro (3, far, "fx", -30, 8);
        all.push_back (m.done());
    }
    {   // One small guitar and the machine that kept it. What moves is the tape, not an effect: a room would be too much.
        Make m (reg, g, "Visions of LA", "1995: one small guitar, near, on worn tape", 76, { 2.2f, 2.4f, 1.3f });
        m.tags (slowdiveWords (kSlowdivePygmalion, "visions of la 비전스 오브 엘에이 비전스 오브 라 guitar acoustic nylon small tape wobble intimate short 기타 어쿠스틱 통기타 테이프 가까운 짧은 곡 lo-fi 로파이").c_str());
        m.instrument();
        const auto wood = m.add (0, 0, "filter.guitar-recast", { { "type", 5 }, { "body", 38 }, { "low", -18 }, { "high", 4 } });
        m.add (0, 1, "dynamics.vari-mu", { { "threshold", 5 }, { "output", 5 }, { "time", 2 } });
        const auto deck = m.add (0, 2, "texture.little-four-track", { { "wow", 34 }, { "flutter", 16 }, { "dropouts", 0 }, { "crinkle", 8 }, { "squeeze", 35 }, { "noise", 0 }, { "lowpass", 5600 }, { "highpass", 130 } });
        const auto twice = m.spare (0, 3, "delay.doubler", { { "time1", 3 }, { "time", 31 }, { "wow1", 15 }, { "wow2", 40 }, { "sat1", 10 }, { "sat2", 20 }, { "vol2", -5 } });
        const auto tile = m.add (0, 5, "reverb.tiled-bath", { { "decay", 0.7f }, { "mix", 8 }, { "lowcut", 250 } });
        m.song ("Near", "Two Machines", { on (twice), set (deck, { { "wow", 24 } }) }, "Half Forgotten", { set (deck, { { "wow", 68 }, { "lowpass", 2300 }, { "crinkle", 25 } }), set (tile, { { "mix", 20 }, { "decay", 1.6f } }) });
        m.macro (1, deck, "wow"); m.macro (2, deck, "lowpass", 1500, 9000); m.macro (3, tile, "mix", 0, 45); m.macro (4, wood, "body", 10, 90);
        all.push_back (m.done());
    }
    {   // The chord is clear at once; its hall needs a second to arrive.
        Make m (reg, g, "Blue Skied an' Clear", "1995: a clear chord, its bloom arrives late", 85, { -3.1f, -0.7f, -0.3f });
        m.tags (slowdiveWords (kSlowdivePygmalion, "blue skied an clear an' clear and clear 블루 스카이드 앤 클리어 guitar bloom clean chorus 기타 클린 코러스 번짐").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -22 }, { "ratio", 2.5f } });
        m.add (0, 1, "amp.full-range-clean", { { "gain", 3.5f }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 4.5f } });
        const auto clear = m.add (0, 2, "modulation.split-chorus", { { "xover", 900 }, { "lowdepth", 0 }, { "highdepth", 55 }, { "highrate", 0.4f } });
        const auto bloom = m.add (0, 4, "reverb.slow-bloom", { { "decay", 8 }, { "rise", 2 }, { "mix", 48 }, { "ducking", 35 }, { "damping", 6500 }, { "lowcut", 200 } });
        m.song ("Clear", "Bloom", { set (bloom, { { "mix", 62 }, { "ducking", 15 } }) }, "Whole Sky", { set (bloom, { { "mix", 72 }, { "decay", 16 } }), set (clear, { { "highdepth", 75 } }) });
        m.macro (1, bloom, "mix", 0, 85); m.macro (2, bloom, "ducking", 0, 90); m.macro (3, bloom, "decay", 1.5f, 25);
        all.push_back (m.done());
    }
    {   // What was picked last is held and thins out slowly under what comes next.
        Make m (reg, g, "All of Us", "1995: each chord held, thinning out below", 86, { -3, -2, 3.5f });
        m.tags (slowdiveWords (kSlowdivePygmalion, "all of us 올 오브 어스 guitar acoustic sustain drone strings hold closing 기타 어쿠스틱 서스테인 드론 마지막 곡").c_str());
        m.instrument();
        m.add (0, 0, "filter.acoustic-recast", { { "body", 65 }, { "high", -10 } });
        const auto held = m.add (0, 1, "pitch.lifted-dampers", { { "blend", 65 }, { "rise", 500 }, { "tail", 4 }, { "capture", 1 }, { "tone", 2400 } });
        const auto plate = m.add (0, 3, "reverb.sheet-metal", { { "mode", 5 }, { "decay", 4 }, { "mix", 24 }, { "lowcut", 200 } });
        m.song ("Held", "Longer", { set (held, { { "tail", 9 }, { "blend", 95 }, { "tone", 6000 }, { "rise", 900 } }) }, "Only Picked", { set (held, { { "blend", 40 }, { "tail", 1 }, { "tone", 1500 } }), set (plate, { { "mix", 34 } }) });
        m.macro (1, held, "blend", 0, 110); m.macro (2, held, "tail", 0.3f, 12); m.macro (3, plate, "mix", 0, 60);
        all.push_back (m.done());
    }
}

// Slowdive, 2017: every note has an edge, the repeats keep time.
void slowdiveSelf (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = kSlowdiveGroup;
    {   // Dotted eighths in front of the amplifier, two different lengths left and right, and a hall that waits.
        Make m (reg, g, "Slomo", "2017: dotted picking alive in a long hall", 96, { -7.7f, -1, 1.1f });
        m.tags (slowdiveWords (kSlowdiveSelf, "slomo slow mo 슬로모 guitar dotted eighth delay picking 기타 점8분 딜레이 피킹 opening 첫 곡").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.ota-squash", { { "sustain", 4 }, { "attack", 3 } });
        const auto dots = m.add (0, 1, "delay.preamprack", { { "note", k8D }, { "mix", 42 }, { "feedback", 34 }, { "preamp", 45 }, { "right", 3 }, { "moddepth", 15 } });
        const auto amp = m.add (0, 2, "amp.chime-open", { { "gain", 4 } });
        m.add (0, 3, "cab.chapel-212");
        const auto hall = m.add (0, 6, "reverb.tomorrow-hall", { { "mode", 3 }, { "decay", 7 }, { "mix", 38 }, { "echomode", 1 }, { "echotime", 469 }, { "feedback", 20 }, { "balance", 80 }, { "lowcut", 160 } });
        m.song ("Picking", "Lift", { set (dots, { { "mix", 56 }, { "feedback", 54 } }), set (hall, { { "mix", 54 }, { "balance", 60 } }) }, "Horizon", { set (amp, { { "gain", 6 } }), set (hall, { { "mix", 58 }, { "decay", 12 } }) });
        m.macro (1, dots, "mix", 0, 60); m.macro (2, hall, "mix", 0, 75); m.macro (3, amp, "gain", 2, 8);
        all.push_back (m.done());
    }
    {   // The drive stays tight in the middle. Only what lies above 900 Hz is thrown wide.
        Make m (reg, g, "Star Roving", "2017: fast drive, wide top, tight middle", 144, { -6.1f, -2.1f, -2 });
        m.tags (slowdiveWords (kSlowdiveSelf, "star roving 스타 로빙 guitar drive distortion fast rhythm wall 기타 드라이브 디스토션 빠른 리듬 single").c_str());
        m.instrument(); m.path (1, 7);
        const auto drive = m.add (0, 0, "drive.flint", { { "distortion", 4 }, { "filter", 3.5f } });
        m.add (0, 1, "amp.london-50-early", { { "volumeb", 5 }, { "bass", 3 }, { "middle", 6.5f }, { "treble", 6 }, { "presence", 5 } });
        m.add (0, 2, "cab.weave-412e");
        m.link (3, 0, 1, 0, Band::high, 900);
        const auto wide = m.add (1, 3, "delay.taps", { { "note", k4 }, { "count", 1 }, { "feedback", 30 }, { "mix", 100 }, { "spread", 100 }, { "moddepth", 25 }, { "highcut", 7000 } });
        const auto plate = m.add (1, 5, "reverb.quick-sheet", { { "wet", 6 } });
        const auto top = m.add (1, 6, "utility.volume");
        m.song ("Drive", "Star", { set (drive, { { "distortion", 6 } }), set (plate, { { "wet", 8 } }), lift (top, 6) }, "Lead Line", { set (drive, { { "distortion", 7 }, { "filter", 3 } }), set (wide, { { "note", k8D }, { "feedback", 45 } }), lift (top, 6), set (plate, { { "wet", 8 } }) });
        m.macro (1, drive, "distortion"); m.macro (2, top, "position"); m.macro (3, wide, "feedback", 0, 65);
        all.push_back (m.done());
    }
    {   // Two lines that cross: the left repeat goes over to the right one at another length.
        Make m (reg, g, "Don't Know Why", "2017: two guitars overlap out of one", 118, { -8.3f, 0.2f, -0.4f });
        m.tags (slowdiveWords (kSlowdiveSelf, "dont know why don't know why 돈트 노우 와이 guitar second guitar interlocking arpeggio delay 기타 세컨 기타 두 대 아르페지오").c_str());
        m.instrument (0, -0.2f); m.path (1, 3, 0.5f);
        m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 5 }, { "attack", 6 } });
        m.link (1, 0, 1);
        m.add (0, 1, "amp.glass-clean", { { "gain", 4 } });
        m.add (0, 2, "cab.tuned-212");
        const auto cross = m.add (0, 4, "delay.lattice", { { "note_time", k8 }, { "note_timeb", k8D }, { "cross", 45 }, { "feedback", 24 }, { "feedbackb", 24 }, { "mix", 30 }, { "highcut", 7000 } });
        m.add (0, 6, "reverb.clear-eight", { { "mode", 2 }, { "mix", 26 }, { "depth", 50 } });
        const auto second = m.add (1, 1, "delay.clear", { { "note", k4 }, { "feedback", 0 }, { "mix", 100 }, { "width", 0 } });
        const auto high = m.add (1, 2, "pitch.capo", { { "interval", 12 }, { "mix", 55 } });
        m.add (1, 3, "cab.studio-112");
        m.add (1, 5, "reverb.quick-sheet", { { "wet", 5 } });
        const auto other = m.add (1, 6, "utility.volume");
        m.song ("Overlap", "Tighter", { set (second, { { "note", k8 } }), set (cross, { { "mix", 40 } }) }, "In Unison", { set (high, { { "mix", 0 } }), set (cross, { { "cross", 60 }, { "mix", 40 } }), lift (other, 2) });
        m.macro (1, other, "position"); m.macro (2, cross, "mix", 0, 60); m.macro (3, high, "mix");
        all.push_back (m.done());
    }
    {   // Rough strums, and behind them the same strum again, turned round, in a room.
        Make m (reg, g, "Everyone Knows", "2017: a rough strum, its echo turned round", 122, { -4.1f, 0.7f, 0.9f });
        m.tags (slowdiveWords (kSlowdiveSelf, "everyone knows 에브리원 노우즈 guitar reverse echo noise fast 기타 리버스 역방향 에코 노이즈").c_str());
        m.instrument();
        const auto rough = m.add (0, 0, "fuzz.tuff", { { "sustain", 3.5f }, { "tone", 5.5f }, { "direct", 45 } });
        m.add (0, 1, "amp.pocket-tweed", { { "volume", 4.5f } });
        m.add (0, 2, "cab.studio-110");
        const auto turn = m.add (0, 4, "delay.expanse", { { "note", k4 }, { "mode", 1 }, { "feedback", 36 }, { "mix", 44 }, { "tone", 55 }, { "room", 45 }, { "decay", 3 } });
        const auto wide = m.add (0, 5, "utility.imager", { { "width", 140 } });
        m.song ("Strum", "Turned", { set (turn, { { "mix", 60 }, { "feedback", 46 } }) }, "Noise", { set (rough, { { "sustain", 7 }, { "direct", 20 } }), set (turn, { { "mix", 54 }, { "decay", 6 }, { "room", 65 } }), set (wide, { { "width", 170 } }) });
        m.macro (1, turn, "mix", 0, 80); m.macro (2, rough, "sustain", 1, 9); m.macro (3, turn, "room");
        all.push_back (m.done());
    }
    {   // Warm middle, a small speaker, two rooms: near for the note, far for what is left of it.
        Make m (reg, g, "No Longer Making Time", "2017: warm middle, a note that lingers", 104, { -9.4f, -0.1f, 1.5f });
        m.tags (slowdiveWords (kSlowdiveSelf, "no longer making time 노 롱거 메이킹 타임 guitar warm mid lead edge 기타 따뜻한 중음 리드 크런치").c_str());
        m.instrument();
        const auto push = m.add (0, 0, "drive.amber", { { "gain", 3.5f }, { "treble", 4 }, { "level", 4 } });
        m.add (0, 1, "amp.smooth-talker", { { "gain", 4 } });
        m.add (0, 2, "cab.junior-112");
        const auto echo = m.add (0, 4, "delay.longbucket", { { "note", k8 }, { "feedback", 4 }, { "blend", 3.4f }, { "mod", 3 }, { "spread", 60 } });
        const auto rooms = m.add (0, 6, "reverb.two-spaces", { { "time1", 0.7f }, { "level1", 28 }, { "time2", 5 }, { "level2", 26 }, { "predelay2", 60 }, { "lowcut2", 250 }, { "spread", 70 } });
        m.song ("Warm", "Lingering", { set (rooms, { { "level2", 46 }, { "time2", 8 } }) }, "Over the Band", { set (push, { { "gain", 6.5f }, { "treble", 5.5f } }), set (echo, { { "blend", 4.6f } }), set (rooms, { { "level2", 36 } }) });
        m.macro (1, push, "gain", 1, 9); m.macro (2, rooms, "level2", 0, 70); m.macro (3, echo, "blend", 0, 6);
        all.push_back (m.done());
    }
    {   // Behind the plain chord a fuzz fades in, slowly, whenever a chord is held.
        Make m (reg, g, "Go Get It", "2017: grit rises behind every held chord", 90, { -3.7f, -3.3f, 0 });
        m.tags (slowdiveWords (kSlowdiveSelf, "go get it 고 겟 잇 guitar swell fuzz texture noise build 기타 스웰 퍼즈 질감 상승").c_str());
        m.instrument(); m.path (1, -4);
        m.link (0, 0, 1);
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 3.5f }, { "gain", 2 } });
        m.add (0, 1, "amp.black-panel-12", { { "volume", 3.4f }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.studio-112");
        m.add (0, 4, "reverb.stairwell", { { "decay", 1.8f }, { "mix", 22 } });
        const auto grit = m.add (1, 0, "fuzz.heather", { { "sustain", 7.5f }, { "tone", 3.5f } });
        const auto rise = m.add (1, 1, "dynamics.auto-swell", { { "attack", 900 }, { "decay", 700 } });
        m.add (1, 2, "cab.deep-412");
        const auto smoke = m.add (1, 4, "reverb.cold-clock", { { "decay", 6 }, { "mix", 48 }, { "clock", 16 }, { "texture", 45 } });
        m.song ("Rising", "Faster", { set (rise, { { "attack", 280 } }), lift (smoke, 6) }, "All Smoke", { set (grit, { { "sustain", 9 } }), set (smoke, { { "mix", 70 }, { "decay", 11 } }), lift (smoke, 7) });
        m.macro (1, smoke, "level", -24, 9); m.macro (2, rise, "attack", 60, 2500); m.macro (3, grit, "tone");
        all.push_back (m.done());
    }
    {   // For a piano or a soft clean guitar: felt on the hammers, and the tape remembers four places.
        Make m (reg, g, "Falling Ashes", "2017: soft figure, long afterimage; keys too", 68, { -4.8f, -0.1f, 3.2f });
        m.tags (slowdiveWords (kSlowdiveSelf, "falling ashes 폴링 애쉬즈 piano keys synth guitar loop minimal tape 피아노 키보드 신스 기타 루프 테이프 closing 마지막 곡 건반").c_str());
        m.instrument();
        const auto felt = m.add (0, 0, "texture.twin-decks", { { "saturation", 40 }, { "blend", 25 }, { "lag", 9 }, { "wobble", 40 }, { "voice", 1 }, { "hightrim", 45 } });
        m.add (0, 1, "filter.slope-cut", { { "hpFreq", 70 }, { "lpFreq", 3600 }, { "lpSlope", 1 } });
        const auto heads = m.add (0, 3, "delay.quartet", { { "time", 1760 }, { "feedback", 42 }, { "echo", 42 }, { "type", 1 }, { "wear", 40 }, { "spring", 0 }, { "mechanics", 45 } });
        const auto dust = m.add (0, 5, "reverb.worn-and-whole", { { "mix", 40 }, { "decay", 74 }, { "world", 0 }, { "dark", 0 }, { "modify", 45 }, { "tone", 42 } });
        // The piano: a soft hammer and a short string, straight into the four heads and the worn room.
        const auto keys = m.keys (1, "synth.attack-and-air", { -12.5f, -0.9f, -2 }, { { "sound", 2 }, { "cutoff", 4 }, { "tone-balance", 12 }, { "velocity", 80 }, { "chorus", 1 }, { "reverb", 1 } });
        m.link (3, 1, 0);
        m.song ("Figure", "Afterimage", { set (heads, { { "echo", 58 }, { "feedback", 55 } }), set (dust, { { "mix", 52 } }), set (keys, { { "tone-balance", 4 } }) }, "Ash", { set (felt, { { "saturation", 65 }, { "wobble", 75 } }), set (dust, { { "mix", 64 }, { "decay", 88 }, { "dark", 2 } }), set (keys, { { "cutoff", -10 }, { "tone-balance", 0 } }) });
        m.macro (1, heads, "echo", 0, 75); m.macro (2, dust, "mix", 0, 80); m.macro (3, felt, "wobble");
        all.push_back (m.done());
    }
}

// everything is alive: guitars moved by a clock, and pads.
void slowdiveAlive (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = kSlowdiveGroup;
    {   // A held chord runs through eight tuned bells in steps; a quiet guitar plays behind it.
        Make m (reg, g, "shanty", "2023: chords run on like a sequencer; keys too", 124, { 0.3f, 0.2f, -3.5f });
        m.tags (slowdiveWords (kSlowdiveAlive, "shanty 섄티 샨티 synth sequence arpeggiator guitar pulse electronic 신스 시퀀스 아르페지에이터 기타 opening 첫 곡 keys 건반").c_str());
        m.instrument (-4); m.path (1);
        m.link (0, 0, 1);
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 5 } });
        const auto behind = m.add (0, 2, "delay.reverie", { { "note", k4 }, { "effect", 62 }, { "octave", 0 }, { "drift", 35 }, { "direct", 60 }, { "highcut", 4800 } });
        m.add (1, 0, "pitch.night-operator", { { "mode", 0 }, { "mix", 60 }, { "sustain", 90 }, { "filter", 55 }, { "delayLevel", 0 }, { "wave", 0 } });
        const auto bells = m.add (1, 1, "filter.resonator-bank", { { "rate", 8.27f }, { "pattern", 3 }, { "envelope", 3 }, { "mix", 85 }, { "band1", 50 } });
        m.add (1, 2, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 6 }, { "attack", 0.3f }, { "release", 90 } });
        const auto echo = m.add (1, 3, "delay.volley", { { "note", k8D }, { "mix", 34 }, { "feedback", 42 }, { "voice", 0 } });
        const auto sky = m.add (1, 5, "reverb.open-hall", { { "time", 4 }, { "level", 40 }, { "lowcut", 200 } });
        // The sequence from the keys: a held chord climbs and falls in octaves, in the time of the song, and runs through the same bells.
        const auto keys = m.keys (2, "synth.vector-path", { -8.7f, 0.1f, 0.2f }, { { "sound", 4 }, { "step-sync", 2 }, { "path-sync", 2 }, { "cutoff", 4 }, { "space", -8 }, { "width", 70 } }, -5);
        m.link (1, 2, 1, -3);
        m.song ("Sequence", "Two Patterns", { set (bells, { { "pattern", 7 }, { "envelope", 4.5f } }), set (echo, { { "mix", 44 } }), set (keys, { { "cutoff", 12 } }) }, "Tide", { set (bells, { { "mix", 55 }, { "envelope", 7 } }), set (sky, { { "time", 8 }, { "level", 66 } }), set (behind, { { "effect", 80 } }), set (keys, { { "attack", 20 }, { "release", 25 }, { "cutoff", -6 } }) });
        m.macro (1, bells, "mix"); m.macro (2, bells, "envelope", 1, 9); m.macro (3, sky, "level", 0, 85);
        all.push_back (m.done());
    }
    {   // Under 220 Hz the line stays dry and single; everything above becomes the pad.
        Make m (reg, g, "prayer remembered", "2023: a clear low line, a pad only above it", 78, { -3.4f, 3.4f, 2.7f });
        m.tags (slowdiveWords (kSlowdiveAlive, "prayer remembered 프레이어 리멤버드 instrumental pad baritone guitar synth 연주곡 패드 바리톤 기타 신스 keys 건반").c_str());
        m.instrument(); m.path (1, 1);
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 4.5f }, { "gain", 2 } });
        m.add (0, 1, "amp.even-clean", { { "gain", 3.5f } });
        m.split (2, 0, 1, 220);
        m.add (0, 4, "utility.gain");
        const auto stack = m.add (1, 2, "pitch.choir-stack", { { "dry", 45 }, { "oct1", 0 }, { "up1", 50 }, { "dryRoute", 1 }, { "attack", 420 }, { "detune", 30 }, { "cutoff", 5500 } });
        m.add (1, 3, "modulation.mirror-chorus", { { "rate", 0.35f }, { "depth", 60 }, { "mix", 45 }, { "spread", 180 } });
        const auto nave = m.add (1, 5, "reverb.vast-nave", { { "decay", 12 }, { "mix", 56 }, { "vector", 0 }, { "modulate", 45 }, { "attack", 200 } });
        // The synthesizer pad: a hollow pulse that widens slowly, in the nave of the guitar's upper half.
        const auto keys = m.keys (2, "synth.dco-six", { -13.5f, 4.1f, 6.6f }, { { "frequency", 850 }, { "resonance", 2 }, { "envelope", 2.4f }, { "follow", 50 }, { "lfo-rate", 0.4f }, { "pwm", 7.5f }, { "pulse", 1 }, { "saw", 0 }, { "sub", 4 }, { "high-pass", 1 }, { "attack", 0.4f }, { "decay", 3 }, { "sustain", 7.5f }, { "release", 1.8f }, { "chorus", 2 }, { "velocity", 3 } }, -2);
        m.link (5, 2, 1);
        m.song ("Line", "Pad", { set (stack, { { "dry", 25 }, { "up1", 75 }, { "attack", 800 } }), set (nave, { { "mix", 70 } }), set (keys, { { "attack", 0.8f }, { "saw", 1 } }) }, "Lift", { set (stack, { { "up2", 35 }, { "cutoff", 9000 } }), set (nave, { { "decay", 20 }, { "mix", 74 } }), set (keys, { { "frequency", 1700 }, { "saw", 1 }, { "high-pass", 2 } }) });
        m.macro (1, stack, "up1", 0, 90); m.macro (2, nave, "mix", 0, 90); m.macro (3, stack, "cutoff", 1200, 12000);
        all.push_back (m.done());
    }
    {   // Quick up-strokes: the chorus is short and lively, the sixteenths behind it keep the beat.
        Make m (reg, g, "alife", "2023: a lively strum that keeps the beat", 130, { -4.9f, 0, -0.7f });
        m.tags (slowdiveWords (kSlowdiveAlive, "alife a life 얼라이프 어라이프 guitar jangle rhythm fast chorus pop 기타 쟁글 리듬 빠른 코러스").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.fet-limiter", { { "input", 4.5f }, { "attack", 4 }, { "release", 7 } });
        const auto push = m.spare (0, 1, "drive.poppy", { { "drive", 3 }, { "bass", 4.5f } });
        m.add (0, 2, "amp.compact-british-25");
        m.add (0, 3, "cab.birch-212");
        const auto tone = m.add (0, 4, "modulation.tone-chorus");
        const auto slap = m.add (0, 5, "delay.oilcan", { { "note", k16D }, { "mix", 30 }, { "persist", 30 }, { "wobble", 35 } });
        const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 1.6f }, { "mix", 20 }, { "lowcut", 200 } });
        m.song ("Strum", "Refrain", { on (push), set (plate, { { "mix", 28 } }) }, "Hook", { on (push), set (slap, { { "note", k8D }, { "mix", 40 }, { "persist", 45 } }), set (plate, { { "decay", 2.6f }, { "mix", 34 } }) });
        m.macro (1, slap, "mix", 0, 60); m.macro (2, tone, "depth"); m.macro (3, plate, "mix", 0, 50);
        all.push_back (m.done());
    }
    {   // The pick is close to the ear. Far behind it an old string machine holds the chord.
        Make m (reg, g, "andalucia plays", "2023: close picking, a string machine for keys", 70, { -6.2f, -0.5f, 1.9f });
        m.tags (slowdiveWords (kSlowdiveAlive, "andalucia plays 안달루시아 플레이즈 guitar fingerpicking close synth strings pad ballad 기타 핑거 신스 스트링 패드 발라드 keys 건반").c_str());
        m.instrument(); m.path (1, -9);
        m.link (0, 0, 1);
        m.add (0, 1, "amp.pentode-tweed-15", { { "volume", 3 } });
        m.add (0, 2, "cab.ranch-112", { { "distance", 3 } });
        const auto near = m.add (0, 3, "reverb.off-mic", { { "time", 0.6f }, { "level", 14 } });
        const auto machine = m.add (1, 0, "pitch.pulse-strings", { { "attack", 700 }, { "frequency", 1800 }, { "chorus", 75 }, { "level", 0 }, { "mix", 100 } });
        const auto turn = m.add (1, 1, "modulation.amber-phaser", { { "speed", 1.2f }, { "mix", 40 }, { "spread", 120 } });
        const auto far = m.add (1, 3, "reverb.deep-room", { { "mode", 8 }, { "decay", 5 }, { "mix", 60 }, { "lowcut", 220 }, { "highcut", 6000 } });
        // The string machine itself, as far off as the one that follows the guitar: the same phaser, the same deep room.
        const auto keys = m.keys (2, "synth.dco-six", { 1.1f, -4.6f, -13.2f }, { { "frequency", 2600 }, { "resonance", 0.5f }, { "envelope", 0.8f }, { "follow", 60 }, { "lfo-rate", 0.7f }, { "pwm", 5 }, { "pulse", 1 }, { "saw", 1 }, { "sub", 0 }, { "high-pass", 2 }, { "attack", 0.25f }, { "decay", 2 }, { "sustain", 9 }, { "release", 1.2f }, { "chorus", 3 }, { "velocity", 0 } }, -9);
        m.link (1, 2, 1, 6);
        m.song ("Close", "Strings Nearer", { set (machine, { { "frequency", 3200 } }), lift (far, 5), set (keys, { { "frequency", 4500 } }) }, "Strings Alone", { set (machine, { { "frequency", 4200 }, { "attack", 1200 } }), set (near, { { "direct", 40 } }), lift (far, 9), set (turn, { { "mix", 55 } }), set (keys, { { "frequency", 5500 }, { "attack", 0.6f }, { "release", 2 } }) });
        m.macro (1, machine, "level", -24, 9); m.macro (2, machine, "frequency", 400, 7000); m.macro (3, near, "level", 0, 60);
        all.push_back (m.done());
    }
    {   // Thin below, so that a bass has its place; the repeats are light and stay outside.
        Make m (reg, g, "kisses", "2023: light repeats, room left for the bass", 116, { -2.9f, -0.8f, -3 });
        m.tags (slowdiveWords (kSlowdiveAlive, "kisses 키시스 키세스 guitar pop light delay hook clean 기타 팝 가벼운 딜레이 클린 single").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.ota-blend", { { "comp", 1 }, { "blend", 60 } });
        const auto thin = m.add (0, 1, "filter.slope-cut", { { "hpFreq", 280 }, { "lpFreq", 11000 } });
        m.add (0, 2, "amp.open-loop-30");
        m.add (0, 3, "cab.coast-112");
        const auto light = m.add (0, 4, "delay.cascade", { { "note", k8 }, { "mix", 32 }, { "feedback", 22 }, { "multiply", 20 }, { "dimension", 55 }, { "phaser", 0 }, { "filter", 10 } });
        const auto air = m.add (0, 6, "reverb.glint-bloom", { { "decay", 1.8f }, { "mix", 20 }, { "depth", 60 }, { "xover", 1200 } });
        m.song ("Hook", "Refrain", { set (light, { { "mix", 42 }, { "multiply", 45 } }), set (air, { { "mix", 34 } }) }, "Glitter", { set (light, { { "dimension", 80 }, { "feedback", 45 }, { "mix", 46 } }), set (air, { { "decay", 6 }, { "mix", 44 } }) });
        m.macro (1, light, "mix", 0, 60); m.macro (2, thin, "hpFreq", 60, 450); m.macro (3, air, "mix", 0, 65);
        all.push_back (m.done());
    }
    {   // For a bass: the lows stay whole, the upper half is slightly broken and out of true.
        Make m (reg, g, "skin in the game", "2023: firm bass with a worn upper half", 90, { -2.2f, -0.1f, 4.1f });
        m.plays (Plays::bass);
        m.tags (slowdiveWords (kSlowdiveAlive, "skin in the game 스킨 인 더 게임 bass 베이스 grit tape lofi 로파이 테이프 low 저음 role").c_str());
        m.instrument(); m.path (1, -2);
        m.add (0, 0, "dynamics.bus-vca", { { "threshold", -8 }, { "ratio", 2 }, { "attack", 4 }, { "makeup", 4 } });
        m.split (1, 0, 1, 280);
        m.add (0, 1, "drive.velvet", { { "bass", 4 }, { "treble", 2 } });
        const auto worn = m.add (1, 1, "texture.little-four-track", { { "wow", 45 }, { "flutter", 40 }, { "dropouts", 15 }, { "crinkle", 25 }, { "squeeze", 60 }, { "noise", 0 }, { "lowpass", 4200 } });
        const auto grit = m.add (1, 2, "drive.ferric", { { "saturation", 65 } });
        const auto air = m.add (1, 4, "reverb.small-space");
        m.song ("Firm", "Worn", { set (worn, { { "wow", 75 }, { "crinkle", 50 } }), set (grit, { { "saturation", 85 } }) }, "Clean", { off (worn), set (grit, { { "saturation", 25 } }) });
        m.macro (1, grit, "saturation", 25, 100); m.macro (2, worn, "wow"); m.macro (3, air, "wet");
        all.push_back (m.done());
    }
    {   // The echo climbs as an arpeggio over a hall that is held at its highest point.
        Make m (reg, g, "chained to a cloud", "2023: echoes climb, macro 1 holds the cloud", 120, { 0.6f, 0.7f, -0.9f });
        m.tags (slowdiveWords (kSlowdiveAlive, "chained to a cloud 체인드 투 어 클라우드 synth arpeggio sequence guitar hold drone 신스 아르페지오 시퀀스 기타 홀드 드론 keys 건반").c_str());
        m.instrument(); m.path (1, 3);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -28 }, { "ratio", 5 }, { "attack", 0.2f }, { "knee", 9 } });
        m.link (1, 0, 1);
        const auto climb = m.add (0, 1, "delay.arpeggio", { { "note", k8 }, { "int1", 7 }, { "int2", 12 }, { "feedback", 62 }, { "mix", 50 }, { "glide", 0 }, { "tone", 6500 } });
        m.add (0, 3, "reverb.warm-room", { { "time", 1.4f }, { "level", 24 } });
        const auto cloud = m.add (1, 2, "reverb.cumulus", { { "decay", 18 }, { "mix", 100 }, { "tone", 6 }, { "mod", 55 }, { "lowend", 35 } });
        const auto breathe = m.add (1, 4, "modulation.studio-phaser", { { "rate", 0.08f }, { "stages", 3 }, { "mix", 40 }, { "separation", 90 } });
        // A glassy pluck for the keys. The same echo climbs from it, and it rises into the same cloud.
        const auto keys = m.keys (2, "synth.dco-six", { -6, 0.5f, -3.7f }, { { "frequency", 650 }, { "resonance", 4 }, { "envelope", 4.4f }, { "follow", 80 }, { "pulse", 1 }, { "saw", 0 }, { "pwm", 0 }, { "pwm-by", 1 }, { "sub", 1 }, { "high-pass", 1 }, { "attack", 0.0015f }, { "decay", 0.6f }, { "sustain", 0.5f }, { "release", 0.6f }, { "chorus", 1 }, { "velocity", 6 } });
        m.link (1, 2, 0); m.link (1, 2, 1, -3);
        m.song ("Climbing", "Fourths", { set (climb, { { "int1", 5 }, { "int2", 10 } }), set (cloud, { { "tone", 7.5f } }), set (keys, { { "frequency", 900 } }) }, "On the Cloud", { set (climb, { { "mix", 32 }, { "note", k4 } }), set (cloud, { { "decay", 40 } }), lift (breathe, 5), set (keys, { { "decay", 1.6f }, { "sustain", 4 }, { "release", 1.5f } }) });
        m.macro (1, cloud, "hold"); m.macro (2, climb, "mix", 0, 70); m.macro (3, climb, "feedback", 10, 80);
        all.push_back (m.done());
    }
    {   // A slab: fuzz with its own octave below in a hard room, and a wide space that opens only behind it.
        Make m (reg, g, "the slab", "2023: one heavy block, the space opens behind", 84, { -6.3f, 1.9f, 2 });
        m.tags (slowdiveWords (kSlowdiveAlive, "the slab 더 슬랩 guitar heavy fuzz octave doom low wall 기타 헤비 퍼즈 옥타브 둠 저음 벽 closing 마지막 곡").c_str());
        m.instrument(); m.path (1, -5);
        const auto low = m.add (0, 0, "pitch.stair-sub");
        const auto fuzz = m.add (0, 1, "fuzz.loam", { { "sustain", 7 }, { "tone", 4 }, { "mid", 4 } });
        m.add (0, 2, "amp.monolith-150");
        m.add (0, 3, "cab.doom-412");
        m.link (4, 0, 1);
        m.add (0, 5, "reverb.motion-room", { { "decay", 0.7f }, { "mix", 16 }, { "lowcut", 120 } });
        const auto behind = m.add (1, 4, "reverb.umbra", { { "decay", 7 }, { "mix", 100 }, { "pitcha", 0 }, { "pitchb", 12 }, { "multiply", 20 }, { "lag", 260 }, { "filter", -10 }, { "crush", 0 } });
        const auto duck = m.add (1, 5, "filter.slope-cut", { { "hpFreq", 260 }, { "lpFreq", 6000 } });
        m.song ("Block", "Opening", { lift (duck, 4), set (behind, { { "decay", 11 } }) }, "Collapse", { set (fuzz, { { "sustain", 9 }, { "tone", 3 } }), lift (duck, 6), set (behind, { { "pitchb", -12 }, { "decay", 14 } }) });
        m.macro (1, fuzz, "sustain", 3, 10); m.macro (2, behind, "level", -24, 9); m.macro (3, low, "oct1");
        all.push_back (m.done());
    }
}
} // namespace

void slowdiveRigs (const Registry& reg, std::vector<StarterRig>& all)
{
    slowdiveFirst (reg, all);
    slowdiveDay (reg, all);
    slowdiveSouvlaki (reg, all);
    slowdivePygmalion (reg, all);
    slowdiveSelf (reg, all);
    slowdiveAlive (reg, all);
}
