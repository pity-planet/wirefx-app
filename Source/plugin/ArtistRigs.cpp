// Tones that follow well-known players and records: which kind of gear stood in
// which order, how it was set, how long the echo was. All of it is publicly known;
// the names are our own, and nobody named here has anything to do with this app.
//
// Where a piece of gear is missing, the nearest one stands in and a comment says so.

#include "RigMaker.h"

namespace
{
using namespace rigs;

void guitarists (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Famous Tones";
    {   // The echo stands in front of the amp, which presses notes and echoes to one level. A second one runs across.
        Make m (reg, g, "Dotted Horizon", "After The Edge: chiming dotted eighths", 120, { -8.9f, -0.1f, 0.4f });
        m.tags ("the edge u2 디 에지 디 엣지 엣지 유투 유튜 dotted eighth delay echo 점팔분 딜레이 에코 clean 클린 chiming guitar 기타 rock 80s");
        m.instrument();
        const auto push = m.spare (0, 0, "drive.maple", { { "drive", 1.2f }, { "tone", 5.5f } });
        const auto echo = m.add (0, 1, "delay.preamprack", { { "note", k8D }, { "mix", 47 }, { "feedback", 36 }, { "preamp", 50 }, { "moddepth", 18 }, { "right", 0 } });
        const auto amp = m.add (0, 2, "amp.top-boost-30", { { "volume", 4.4f }, { "treble", 6.2f }, { "bass", 3.5f }, { "cut", 2.5f } });
        m.add (0, 3, "cab.chapel-212");
        const auto wide = m.add (0, 5, "delay.volley", { { "note", k4 }, { "mix", 24 }, { "feedback", 25 } });
        const auto hall = m.add (0, 6, "reverb.motion-hall", { { "decay", 3.4f }, { "mix", 32 } });
        m.song ({ set (wide, { { "mix", 32 } }), set (hall, { { "mix", 42 } }), set (amp, { { "volume", 5 } }) },
                { on (push), set (echo, { { "feedback", 46 } }), set (hall, { { "mix", 40 }, { "decay", 4.5f } }) });
        m.macro (1, echo, "mix", 0, 60); m.macro (2, amp, "volume", 2.5f, 7); m.macro (3, hall, "mix", 0, 70);
        all.push_back (m.done());
    }
    {   // 440 ms, the studio echo of those records: an eighth at this tempo.
        Make m (reg, g, "Moonlit Console", "After David Gilmour: clean lead, long echo", 68, { -10.8f, -0.2f, 0.1f });
        m.tags ("david gilmour pink floyd 데이비드 길모어 길모어 핑크 플로이드 핑크플로이드 clean 클린 lead 리드 delay echo 에코 guitar 기타 progressive rock 70s");
        m.instrument();
        const auto comp = m.add (0, 0, "dynamics.ota-squash", { { "sustain", 4.5f } });
        const auto push = m.spare (0, 1, "drive.poppy", { { "drive", 3 }, { "bass", 5 }, { "treble", 5 } });
        const auto amp = m.add (0, 2, "amp.high-headroom-100", { { "volumeb", 3.8f }, { "treble", 5.5f }, { "bass", 4.5f }, { "master", 6 } });
        m.add (0, 3, "cab.head-412");
        const auto echo = m.add (0, 5, "delay.drum", { { "note", k8 }, { "heads", 3 }, { "length", 4.5f }, { "mix", 38 } });
        const auto plate = m.add (0, 6, "reverb.bright-sheet", { { "time", 3.6f }, { "level", 42 }, { "predelay", 40 } });
        m.song ({ set (plate, { { "level", 52 } }), set (comp, { { "sustain", 5.5f } }) }, { on (push), set (echo, { { "mix", 46 }, { "length", 5.5f } }), set (plate, { { "time", 5 }, { "level", 50 } }) });
        m.macro (1, echo, "mix", 0, 60); m.macro (2, amp, "volumeb", 2.5f, 6.5f); m.macro (3, plate, "level", 0, 75);
        all.push_back (m.done());
    }
    {   // Violet fuzz, a push behind it, a clean stack, and three horns turning slowly beside it.
        Make m (reg, g, "Violet Canyon", "After David Gilmour: soaring fuzz lead", 64, { -10.2f, -0.7f, -2 });
        m.tags ("david gilmour pink floyd 데이비드 길모어 길모어 핑크 플로이드 핑크플로이드 big muff fuzz 퍼즈 lead solo 리드 솔로 delay echo guitar 기타 progressive rock");
        m.instrument();
        const auto fuzz = m.add (0, 0, "fuzz.heather", { { "sustain", 6 }, { "tone", 4.3f } });
        const auto push = m.spare (0, 1, "drive.clear-push", { { "boost", 50 }, { "tone", 5 } });
        m.add (0, 2, "amp.high-headroom-100", { { "volumeb", 3.4f }, { "treble", 5 }, { "middle", 6 }, { "bass", 4 }, { "master", 6 } });
        m.add (0, 3, "cab.head-412");
        const auto horns = m.spare (0, 4, "modulation.rotary-three", { { "drive", 1 }, { "drift", 30 }, { "separation", 60 }, { "wobble", 10 }, { "speed", 0 }, { "mix", 40 } });
        const auto echo = m.add (0, 5, "delay.rack83", { { "note", k8 }, { "mix", 40 }, { "feedback", 40 } });
        const auto hall = m.add (0, 6, "reverb.motion-hall", { { "decay", 5 }, { "mix", 36 }, { "size", 2 } });
        m.song ({ on (horns) }, { on (horns), on (push), set (fuzz, { { "sustain", 7.5f } }), set (echo, { { "mix", 46 }, { "feedback", 46 } }), set (hall, { { "mix", 44 } }) });
        m.macro (1, echo, "mix", 0, 60); m.macro (2, fuzz, "sustain", 3, 9.5f); m.macro (3, hall, "mix", 0, 70);
        all.push_back (m.done());
    }
    {   // Wah, fuzz, octave, vibe, stack: in this order.
        Make m (reg, g, "Purple Candle", "After Jimi Hendrix: fuzz, octave and vibe", 78, { -7.1f, 0.2f, 0.3f });
        m.tags ("jimi hendrix experience 지미 헨드릭스 헨드릭스 fuzz face 퍼즈 octave 옥타브 univibe vibe 바이브 guitar 기타 psychedelic 사이키델릭 blues rock 60s");
        m.instrument();
        const auto wah = m.spare (0, 0, "filter.wah-ring");
        const auto fuzz = m.spare (0, 1, "fuzz.shale", { { "fuzz", 7 }, { "guitar", 8.5f } });
        const auto oct = m.spare (0, 2, "fuzz.kestrel", { { "fuzz", 6 } });
        const auto vibe = m.add (0, 3, "modulation.lamplight-vibe", { { "speed", 3 }, { "intensity", 7.5f } });
        const auto amp = m.add (0, 4, "amp.london-100", { { "volumeb", 4.8f }, { "volumen", 3.5f }, { "channel", 2 }, { "treble", 6 }, { "middle", 6 }, { "bass", 4 } });
        m.add (0, 5, "cab.weave-412m");
        const auto tape = m.add (0, 7, "delay.slide", { { "note", k4T }, { "mix", 26 }, { "sustain", 3 } });
        const auto plate = m.add (0, 8, "reverb.bright-sheet", { { "time", 2.4f }, { "level", 32 } });
        m.song ({ on (fuzz), off (vibe) }, { on (fuzz), on (oct), set (vibe, { { "speed", 5 } }), set (tape, { { "mix", 38 } }), set (plate, { { "level", 40 } }) });
        m.macro (1, vibe, "speed", 1, 8); m.macro (2, amp, "volumeb", 3, 8); m.macro (3, plate, "level", 0, 70); m.pedal (wah, "position");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Quiet Weight", "After John Mayer: round clean, soft push", 66, { -3.1f, 1, 2 });
        m.tags ("john mayer 존 메이어 존메이어 clean 클린 breakup blues 블루스 soul guitar 기타 strat 스트랫");
        m.instrument();
        m.add (0, 0, "dynamics.ota-blend", { { "blend", 60 } });
        const auto edge = m.add (0, 1, "drive.amber", { { "gain", 2.5f }, { "treble", 5 }, { "level", 3 } });
        const auto push = m.spare (0, 2, "drive.moss", { { "drive", 4 }, { "tone", 5 } });
        const auto amp = m.add (0, 3, "amp.black-panel-85", { { "volume", 4.2f }, { "treble", 5.5f }, { "middle", 6.5f }, { "bass", 5 } });
        m.add (0, 4, "cab.stage-212k");
        const auto echo = m.add (0, 6, "delay.dusk", { { "time", 430 }, { "echo", 6 }, { "intensity", 4 }, { "mix", 26 }, { "spread", 30 } });
        const auto spring = m.add (0, 7, "reverb.combo-spring", { { "level", 38 }, { "time", 3 } });
        m.song ({ on (push), set (spring, { { "level", 42 } }) }, { on (push, { { "drive", 6 } }), set (edge, { { "gain", 4 } }), set (echo, { { "mix", 36 }, { "intensity", 5 } }) });
        m.macro (1, echo, "mix", 0, 55); m.macro (2, amp, "volume", 2.5f, 7); m.macro (3, spring, "level", 0, 70);
        all.push_back (m.done());
    }
    {   // A clean-set overdrive slams the amp. The second scene is the single turning drum.
        Make m (reg, g, "Texas Storm Front", "After Stevie Ray Vaughan: loud, wiry blues", 126, { -6.7f, -1.1f, 1 });
        m.tags ("stevie ray vaughan srv 스티비 레이 본 스티비레이본 double trouble texas blues 텍사스 블루스 breakup crunch 크런치 guitar 기타 strat 스트랫");
        m.instrument();
        const auto push = m.add (0, 0, "drive.moss", { { "drive", 2.5f }, { "tone", 5 }, { "level", 10 } });
        const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 6 }, { "treble", 6 }, { "middle", 6.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.broad-410");
        const auto drum = m.spare (0, 4, "modulation.rotary-drum", { { "speed", 1 }, { "mix", 85 }, { "drive", 1 } });
        const auto spring = m.add (0, 6, "reverb.boxed-springs", { { "decay", 2.4f }, { "mix", 28 } });
        m.song ("Shuffle", "Cold Spin", { on (drum), set (push, { { "drive", 1 } }) }, "Solo", { set (push, { { "drive", 6 } }), set (amp, { { "volume", 6.8f } }), set (spring, { { "mix", 34 } }) });
        m.macro (1, push, "drive", 0, 9); m.macro (2, amp, "volume", 3, 8); m.macro (3, spring, "mix", 0, 60);
        all.push_back (m.done());
    }
    {   // Tone knob closed, amp wide open.
        Make m (reg, g, "Velvet Horn", "After Eric Clapton: 1960s woman tone", 112, { -2, 1.6f, 2.4f });
        m.tags ("eric clapton cream 에릭 클랩튼 클랩튼 크림 woman tone 우먼 톤 crunch lead 리드 blues rock 블루스 록 guitar 기타 60s");
        m.instrument();
        const auto wah = m.spare (0, 0, "filter.wah-ring", { { "position", 6 } });
        const auto knob = m.spare (0, 1, "filter.eq-param3", { { "highCut", 1300 }, { "midGain", 4 }, { "midFreq", 700 }, { "level", 3 } });
        const auto push = m.add (0, 2, "drive.heather", { { "boost", 4 } });
        const auto amp = m.add (0, 3, "amp.london-45", { { "volumeb", 6.8f }, { "treble", 6.5f }, { "middle", 7 }, { "bass", 4 }, { "presence", 4 } });
        m.add (0, 4, "cab.weave-412e");
        const auto room = m.add (0, 6, "reverb.echo-chamber", { { "decay", 1.6f }, { "mix", 30 } });
        m.song ("Crunch", "Closed Tone", { on (knob), set (push, { { "boost", 7 } }), set (amp, { { "volumeb", 8 } }) }, "Wah Solo", { on (wah), set (push, { { "boost", 6 } }), set (amp, { { "volumeb", 8 } }), set (room, { { "mix", 38 } }) });
        m.macro (1, amp, "volumeb", 4, 9.5f); m.macro (2, push, "boost"); m.macro (3, room, "mix", 0, 60); m.pedal (wah, "position");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Church in the Rain", "After Slash: singing silver half stack", 74, { -4.2f, -0.7f, -1.5f });
        m.tags ("slash guns n' roses guns n roses gnr 슬래시 건즈 앤 로지스 건즈앤로지스 lead solo 리드 솔로 hard rock 하드록 guitar 기타 les paul 레스폴");
        m.instrument();
        const auto wah = m.spare (0, 0, "filter.wah-buffered", { { "position", 6 } });
        const auto push = m.spare (0, 1, "drive.linen", { { "boost", 4 } });
        const auto amp = m.add (0, 2, "amp.anniversary-lead", { { "gain", 5 }, { "lead", 5.5f }, { "master", 4 }, { "treble", 5.5f }, { "middle", 6.5f }, { "channel", 1 } });
        m.add (0, 3, "cab.modern-412v");
        const auto echo = m.spare (0, 5, "delay.amber", { { "note", k4 }, { "mix", 34 }, { "feedback", 34 }, { "output", 2 } });
        const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 2.4f }, { "mix", 26 } });
        m.song ({ set (amp, { { "channel", 2 }, { "gain", 6 } }) }, { set (amp, { { "channel", 2 }, { "gain", 7 }, { "middle", 7.5f } }), on (push), on (echo), set (plate, { { "decay", 3.4f }, { "mix", 34 } }) });
        m.macro (1, amp, "gain", 2, 9); m.macro (2, echo, "mix", 0, 60); m.macro (3, plate, "mix", 0, 60); m.pedal (wah, "position");
        all.push_back (m.done());
    }
    {   // Guitar on the left, its plate on the right, as on the first record.
        Make m (reg, g, "Brown Thunder", "After Eddie Van Halen: brown stack, plate", 132, { -6.7f, 0.6f, 0.1f });
        m.tags ("eddie van halen evh 에디 밴 헤일런 밴 헤일런 밴헤일런 brown sound 브라운 사운드 hard rock 하드록 high gain phaser tapping 태핑 guitar 기타 80s");
        m.instrument (0, -0.45f);
        m.path (1, -3.0f, 0.75f);
        const auto phase = m.spare (0, 0, "modulation.amber-phaser", { { "speed", 1.6f } });
        const auto tape = m.add (0, 1, "delay.slide", { { "note", k8D }, { "mix", 14 }, { "sustain", 2.5f } });
        const auto amp = m.add (0, 2, "amp.london-100", { { "era", 1 }, { "channel", 2 }, { "volumeb", 8.5f }, { "volumen", 6 }, { "bass", 3.5f }, { "middle", 7 }, { "treble", 7 }, { "presence", 5 }, { "sag", 7 } });
        m.add (0, 3, "cab.weave-412m");
        m.link (5, 0, 1);
        const auto plate = m.add (1, 6, "reverb.bright-sheet", { { "level", 80 }, { "direct", 0 }, { "time", 2.6f }, { "lowcut", 180 } });
        m.song ({ on (phase) }, { on (phase), set (tape, { { "mix", 34 }, { "sustain", 4 } }), set (plate, { { "time", 3.4f } }), lift (plate, 2) });
        m.macro (1, amp, "volumeb", 4, 10); m.macro (2, tape, "mix", 0, 50); m.macro (3, plate, "level", 0, 100);
        all.push_back (m.done());
    }
    {   // Treble booster into the normal channel. The harmony is in A major: set the key with macro 3.
        Make m (reg, g, "Three Crowns", "After Brian May: stacked three-part lead", 80, { -12.8f, -0.4f, 0.4f });
        m.tags ("brian may queen 브라이언 메이 퀸 harmony lead solo 하모니 리드 솔로 treble booster guitar 기타 rock 70s");
        m.instrument();
        const auto push = m.add (0, 0, "drive.heather", { { "boost", 4 } });
        const auto amp = m.add (0, 1, "amp.pentode-30", { { "channel", 0 }, { "volumen", 7.5f }, { "cut", 2.5f } });
        m.add (0, 2, "cab.chapel-212");
        const auto harmony = m.spare (0, 4, "pitch.scale-pair", { { "shift1", 9 }, { "shift2", 11 }, { "key", 9 }, { "mix", 60 }, { "voices", 2 } });
        const auto canon = m.spare (0, 5, "delay.twin", { { "note_time", k4 }, { "note_time2", k2 }, { "mode", 2 }, { "mix", 48 }, { "feedback", 0 }, { "feedback2", 0 }, { "spread", 100 } });
        const auto room = m.add (0, 7, "reverb.studio-plate", { { "decay", 2 }, { "mix", 26 } });
        m.song ("Crunch", "Canon", { on (canon), set (push, { { "boost", 7 } }) }, "Three Voices", { on (harmony), set (push, { { "boost", 7 } }), set (room, { { "mix", 34 } }) });
        m.macro (1, push, "boost"); m.macro (2, amp, "volumen", 4, 9.5f); m.macro (3, harmony, "key");
        all.push_back (m.done());
    }
    {   // A second microphone far away, and a stairwell instead of a reverb unit.
        Make m (reg, g, "Tall Stone Stairs", "After Jimmy Page: raw stack in a stairwell", 84, { -10.8f, -0.9f, 1 });
        m.tags ("jimmy page led zeppelin 지미 페이지 레드 제플린 레드제플린 crunch 크런치 hard rock 하드록 guitar 기타 70s");
        m.instrument();
        const auto fuzz = m.spare (0, 0, "fuzz.anvil", { { "attack", 6.5f } });
        const auto tape = m.add (0, 1, "delay.slide", { { "note", k16 }, { "mix", 22 }, { "sustain", 2 } });
        const auto amp = m.add (0, 2, "amp.london-100", { { "volumeb", 6 }, { "treble", 6 }, { "middle", 6 }, { "bass", 4 }, { "channel", 1 } });
        m.add (0, 3, "cab.weave-412h", { { "mic2", 19 }, { "distance2", 45 }, { "blend", 45 }, { "reflections", 40 } });
        const auto back = m.spare (0, 5, "delay.rewind", { { "note", k4 }, { "mix", 40 }, { "feedback", 20 } });
        const auto stairs = m.add (0, 6, "reverb.stairwell", { { "decay", 1.9f }, { "mix", 34 } });
        m.song ("Riff", "Echo Before", { on (back) }, "Solo", { on (fuzz), set (tape, { { "note", k8D }, { "mix", 34 }, { "sustain", 4 } }), set (stairs, { { "mix", 42 } }) });
        m.macro (1, amp, "volumeb", 3, 9.5f); m.macro (2, tape, "mix", 0, 55); m.macro (3, stairs, "mix", 0, 65);
        all.push_back (m.done());
    }
    {   // Both pickups and bare fingers: hollow in the middle, soft in the attack. Third scene: a wah left half open.
        Make m (reg, g, "Silver Fingers", "After Mark Knopfler: picked by hand, hollow", 148, { -9.5f, -0.7f, 3.6f });
        m.tags ("mark knopfler dire straits 마크 노플러 다이어 스트레이츠 clean 클린 fingerstyle 핑거 guitar 기타 rock 70s 80s");
        m.instrument();
        const auto squeeze = m.add (0, 0, "dynamics.shunt-jfet", { { "sustain", 6 } });
        const auto hollow = m.add (0, 1, "filter.eq-param3", { { "midGain", -5 }, { "midFreq", 650 }, { "highGain", 2.5f }, { "highFreq", 4000 }, { "level", 2 } });
        const auto open = m.spare (0, 2, "filter.wah-cube", { { "position", 4.5f } });
        const auto drive = m.spare (0, 3, "drive.brick", { { "gain", 5 } });
        m.add (0, 4, "amp.black-panel-pro", { { "volume", 4.4f }, { "treble", 6 }, { "bass", 3 } });
        m.add (0, 5, "cab.broad-410");
        const auto echo = m.add (0, 7, "delay.tilt", { { "note", k16D }, { "mix", 24 }, { "feedback", 22 }, { "mode", 1 } });
        const auto plate = m.add (0, 8, "reverb.studio-plate", { { "decay", 2 }, { "mix", 30 } });
        m.song ("Hollow", "Wide", { set (echo, { { "note", k4 }, { "mix", 34 } }), set (plate, { { "decay", 3.4f }, { "mix", 40 } }) }, "Half Open", { off (hollow), on (open), on (drive), set (plate, { { "mix", 26 } }) });
        m.macro (1, squeeze, "sustain"); m.macro (2, echo, "mix", 0, 50); m.macro (3, plate, "mix", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Glass Bottle Shore", "After Andy Summers: flanged, squeezed ninths", 150, { -4.4f, -0.8f, 0.3f });
        m.tags ("andy summers the police 앤디 서머스 더 폴리스 폴리스 clean 클린 flanger chorus 플랜저 코러스 new wave guitar 기타 80s");
        m.instrument();
        m.add (0, 0, "dynamics.ota-squash", { { "sustain", 7 } });
        const auto drive = m.spare (0, 1, "drive.gravel", { { "gain", 4 } });
        const auto flange = m.add (0, 2, "modulation.glass-flanger", { { "rate", 2 }, { "range", 7 }, { "color", 4 }, { "blend", 50 } });
        m.add (0, 3, "amp.london-100", { { "volumeb", 2.8f }, { "treble", 6 }, { "middle", 5 }, { "bass", 3 } });
        m.add (0, 4, "cab.weave-412m");
        const auto echo = m.add (0, 6, "delay.slide", { { "note", k8 }, { "mix", 32 }, { "sustain", 3.8f }, { "spread", 60 } });
        const auto hall = m.add (0, 7, "reverb.open-hall", { { "time", 2.8f }, { "level", 40 } });
        m.song ({ set (flange, { { "color", 6 } }), set (echo, { { "note", k8D }, { "mix", 38 } }), set (hall, { { "level", 50 } }) }, { on (drive), set (echo, { { "note", k8D }, { "mix", 42 }, { "sustain", 5 } }) });
        m.macro (1, flange, "rate"); m.macro (2, echo, "mix", 0, 60); m.macro (3, hall, "level", 0, 75);
        all.push_back (m.done());
    }
    {   // Third scene: several tremolos in time, a wall that shivers in sixteenths.
        Make m (reg, g, "Manchester Drizzle", "After Johnny Marr: jangling, layered strings", 97, { -10.3f, -1.5f, -1 });
        m.tags ("johnny marr the smiths 조니 마 더 스미스 스미스 clean 클린 jangle 쟁글 chorus 코러스 indie 인디 guitar 기타 80s");
        m.instrument();
        m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 6 }, { "attack", 6 } });
        const auto twelve = m.spare (0, 1, "pitch.twelve", { { "detune", 5 }, { "blend", 65 }, { "width", 50 } });
        const auto chorus = m.add (0, 2, "modulation.compact-chorus", { { "rate", 3 }, { "depth", 6 } });
        const auto amp = m.add (0, 3, "amp.transistor-chorus-120", { { "volume", 1.6f }, { "treble", 6.5f }, { "bass", 4 } });
        m.add (0, 4, "cab.solid-212");
        const auto shiver = m.spare (0, 5, "modulation.neon-tremolo", { { "level", 0 }, { "note", k16 }, { "intensity", 9 }, { "spread", 90 } });
        const auto echo = m.add (0, 6, "delay.driftduck", { { "note", k8 }, { "mix", 28 }, { "feedback", 30 }, { "mode", 2 } });
        const auto hall = m.add (0, 7, "reverb.mellow-hall", { { "time", 2.6f }, { "level", 40 } });
        m.song ("Jangle", "Twelve", { on (twelve), set (hall, { { "level", 46 } }) }, "Shivering Wall", { on (shiver), set (amp, { { "volume", 3 } }), set (echo, { { "note", k4D }, { "mix", 40 } }), set (hall, { { "time", 4 }, { "level", 55 } }) });
        m.macro (1, chorus, "depth"); m.macro (2, shiver, "intensity"); m.macro (3, hall, "level", 0, 75);
        all.push_back (m.done());
    }
    {   // Watery and clean, then the same amp kicked by the orange box.
        Make m (reg, g, "Quiet, Then Loud", "After Kurt Cobain: watery verse, huge chorus", 117, { -4.2f, -1.7f, -2.2f });
        m.tags ("kurt cobain nirvana 커트 코베인 너바나 grunge 그런지 clean 클린 chorus 코러스 distortion 디스토션 guitar 기타 90s");
        m.instrument();
        const auto dist = m.spare (0, 0, "drive.slate", { { "dist", 7 }, { "tone", 4 } });
        const auto water = m.add (0, 1, "modulation.compact-chorus", { { "rate", 4.5f }, { "depth", 9 }, { "blend", 55 } });
        m.add (0, 2, "amp.silver-panel-bass", { { "volume", 4.2f }, { "treble", 6 }, { "bass", 5 } });
        m.add (0, 3, "cab.modern-412v");
        const auto twice = m.spare (0, 5, "modulation.take-doubler", { { "voices", 0 }, { "wet", -2 }, { "slop", 45 } });
        const auto room = m.add (0, 6, "reverb.deep-room", { { "mode", 0 }, { "decay", 1.7f }, { "mix", 34 } });
        m.song ({ on (dist), off (water), on (twice), set (room, { { "mix", 26 } }) }, { on (dist), on (twice), set (room, { { "mix", 42 }, { "decay", 2.6f } }) });
        m.macro (1, water, "depth"); m.macro (2, dist, "dist", 2, 10); m.macro (3, room, "mix", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Sunlit Coast", "After John Frusciante: bare clean, wild lead", 100, { -8.3f, -1.1f, -0.2f });
        m.tags ("john frusciante red hot chili peppers rhcp 존 프루시안테 레드 핫 칠리 페퍼스 레드핫칠리페퍼스 clean 클린 lead 리드 wah funk 펑크 guitar 기타");
        m.instrument();
        const auto wah = m.spare (0, 0, "filter.wah-wide", {});
        const auto dist = m.spare (0, 1, "drive.granite", { { "dist", 6 }, { "tone", 5 }, { "turbo", 1 } });
        const auto chorus = m.spare (0, 2, "modulation.ensemble-chorus", { { "level", 4 }, { "trim", 0 }, { "intensity", 5 }, { "output", 1 }, { "rate", 3 } });
        const auto amp = m.add (0, 3, "amp.anniversary-lead", { { "channel", 0 }, { "gain", 4.5f }, { "master", 5 }, { "treble", 6 }, { "bass", 4 } });
        m.add (0, 4, "cab.weave-412m");
        const auto echo = m.add (0, 6, "delay.longbucket", { { "note", k8D }, { "feedback", 3 }, { "blend", 3.2f }, { "mod", 4 }, { "spread", 50 } });
        const auto spring = m.add (0, 7, "reverb.combo-spring", { { "level", 30 }, { "time", 2.4f } });
        m.song ({ on (chorus), set (spring, { { "level", 40 } }) }, { on (dist), set (echo, { { "feedback", 5 }, { "blend", 4.5f } }) });
        m.macro (1, amp, "gain", 2, 8); m.macro (2, echo, "blend", 0, 7); m.macro (3, spring, "level", 0, 65); m.pedal (wah, "position");
        all.push_back (m.done());
    }
    {   // The pickup switch as an instrument, and two octaves up under the foot.
        Make m (reg, g, "Switchboard Riot", "After Tom Morello: kill switch, siren bends", 90, { -6.5f, 2, -2.2f });
        m.tags ("tom morello rage against the machine ratm audioslave 톰 모렐로 레이지 어게인스트 더 머신 whammy 와미 kill switch 킬스위치 hard rock guitar 기타 90s");
        m.instrument();
        const auto bend = m.spare (0, 0, "pitch.treadle", { { "mode", 0 }, { "position", 0 } });
        const auto amp = m.add (0, 1, "amp.split-lead", { { "channel", 1 }, { "model", 0 }, { "volumeNormal", 0 }, { "gain", 6.5f }, { "volumeBoost", 6 }, { "master", 6 }, { "treble", 5 }, { "middle", 8 }, { "bass", 6 }, { "presence", 6 } });
        m.add (0, 2, "cab.modern-412t");
        const auto kill = m.spare (0, 4, "modulation.step-tremolo", { { "note", k16 }, { "depth", 100 }, { "wave", 0 }, { "duty", 50 } });
        const auto echo = m.spare (0, 5, "delay.clear", { { "note", k8D }, { "mix", 38 }, { "feedback", 38 } });
        const auto room = m.add (0, 6, "reverb.deep-room", { { "mode", 1 }, { "mix", 26 }, { "decay", 1.1f } });
        m.song ("Riff", "Kill Switch", { on (kill) }, "Siren", { on (bend, { { "position", 100 } }), on (echo), set (room, { { "mix", 40 }, { "decay", 2.2f } }) });
        m.macro (1, amp, "gain", 3, 9); m.macro (2, bend, "position"); m.macro (3, echo, "mix", 0, 60); m.pedal (bend, "position");
        all.push_back (m.done());
    }
    {   // His distortion pedal is not in the catalogue: its maker's older one stands in.
        Make m (reg, g, "Static Satellites", "After Jonny Greenwood: arpeggio, then outburst", 80, { -6.6f, 1.8f, 0 });
        m.tags ("jonny greenwood radiohead 조니 그린우드 라디오헤드 arpeggio 아르페지오 distortion 디스토션 whammy phaser guitar 기타 alternative 90s");
        m.instrument();
        const auto dist = m.spare (0, 0, "drive.brick", { { "gain", 7.5f }, { "bass", 6 }, { "middle", 6 }, { "treble", 6 } });
        const auto bend = m.spare (0, 1, "pitch.treadle", { { "mode", 1 }, { "position", 100 } });
        const auto phase = m.add (0, 2, "modulation.current-phaser", { { "color", 0 }, { "rate", 2 }, { "mix", 45 } });
        m.add (0, 3, "amp.top-boost-modern", { { "volume", 4 }, { "treble", 6 }, { "bass", 4 }, { "master", 7 } });
        m.add (0, 4, "cab.chapel-212g");
        const auto loop = m.add (0, 6, "delay.orbit", { { "note", k8 }, { "heads", 5 }, { "intensity", 2.8f }, { "mix", 36 }, { "spread", 70 } });
        const auto hall = m.add (0, 7, "reverb.mellow-hall", { { "time", 3 }, { "level", 38 } });
        m.song ("Arpeggio", "Outburst", { on (dist), off (phase), set (loop, { { "mix", 26 } }) }, "Satellite", { on (dist), on (bend), off (phase), set (loop, { { "intensity", 3.6f }, { "mix", 46 } }), set (hall, { { "level", 50 } }) });
        m.macro (1, loop, "mix", 0, 65); m.macro (2, dist, "gain", 2, 10); m.macro (3, hall, "level", 0, 75); m.pedal (bend, "position");
        all.push_back (m.done());
    }
    {   // The arm never rests, and the reverb runs backwards with nothing dry beside it.
        Make m (reg, g, "Glide and Blur", "After Kevin Shields: bent chords, reverse wash", 118, { -10.1f, -0.3f, -1.8f });
        m.tags ("my bloody valentine mybloodyvalentine mbv m.b.v. 마이 블러디 발렌타인 마이 블러디 밸런타인 마이 블러디 밸런타인즈 마블발 マイ・ブラッディ・ヴァレンタイン マイブラ kevin shields 케빈 쉴즈 케빈 실즈 케빈 쉴스 bilinda butcher 벨린다 부처 loveless 러브리스 isn't anything glide guitar 글라이드 기타 shoegaze 슈게이즈 슈게이징 fuzz 퍼즈 vibrato 비브라토 tremolo arm 암 reverse reverb 리버스 리버브 역잔향 dream pop 드림팝 guitar 90s");
        m.instrument();
        const auto fuzz = m.spare (0, 0, "fuzz.marl", { { "sustain", 6 }, { "tone", 4 } });
        const auto arm = m.add (0, 1, "modulation.studio-vibrato", { { "colour", 0 }, { "note", k2 }, { "depth", 65 }, { "wave", 1 } });
        const auto amp = m.add (0, 2, "amp.master-lead-50", { { "gain", 6 }, { "master", 4 }, { "treble", 5 }, { "middle", 7 }, { "bass", 5 } });
        m.add (0, 3, "cab.weave-412m");
        const auto back = m.add (0, 5, "reverb.velvet-blur", { { "mode", 1 }, { "fuzzon", 0 }, { "blend", 74 }, { "decay", 55 }, { "depth", 60 } });
        const auto wash = m.add (0, 7, "reverb.twin-loop", { { "decay", 4 }, { "mix", 38 }, { "modulation", 50 } });
        m.song ("Glide", "Wall", { on (fuzz), set (wash, { { "mix", 46 } }) }, "Melt", { on (fuzz), set (arm, { { "depth", 95 } }), set (back, { { "blend", 88 }, { "decay", 72 } }), set (wash, { { "mix", 55 }, { "decay", 7 } }) });
        m.macro (1, arm, "depth"); m.macro (2, back, "blend"); m.macro (3, amp, "gain", 3, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Cobweb Garden", "After Robert Smith: flanged chorus, deep hall", 104, { -17.7f, 3.5f, 0.9f });
        m.tags ("robert smith the cure 로버트 스미스 더 큐어 큐어 flanger chorus 플랜저 코러스 goth 고딕 post punk clean guitar 기타 80s");
        m.instrument();
        const auto deep = m.spare (0, 0, "pitch.capo", { { "autoEq", 5 }, { "interval", -12 }, { "mix", 55 } });
        const auto drive = m.spare (0, 1, "drive.maple", { { "drive", 1.5f }, { "tone", 5 } });
        const auto chorus = m.add (0, 2, "modulation.compact-chorus", { { "rate", 3.5f }, { "depth", 7 }, { "blend", 50 } });
        const auto flange = m.add (0, 3, "modulation.slate-flanger", { { "speed", 2 }, { "width", 7 }, { "regen", 5 }, { "mix", 45 } });
        m.add (0, 4, "amp.transistor-chorus-120", { { "volume", 1.8f }, { "treble", 6 } });
        m.add (0, 5, "cab.solid-212");
        const auto echo = m.add (0, 6, "delay.tilt", { { "note", k8D }, { "mix", 38 }, { "feedback", 42 } });
        const auto hall = m.add (0, 7, "reverb.deep-cavern", { { "decay", 5 }, { "mix", 42 } });
        m.song ("Arpeggio", "Deep Strings", { on (deep), set (hall, { { "mix", 50 } }) }, "Lead", { on (drive), set (echo, { { "mix", 46 }, { "feedback", 50 } }) });
        m.macro (1, flange, "mix", 0, 60); m.macro (2, echo, "mix", 0, 65); m.macro (3, hall, "mix", 0, 75); m.macro (4, chorus, "depth");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Slow Spiral", "After Adam Jones: heavy mids, crawling flange", 88, { -15.4f, 0.4f, -0.4f });
        m.tags ("adam jones tool 아담 존스 애덤 존스 툴 progressive metal 프로그레시브 메탈 flanger 플랜저 high gain 하이게인 guitar 기타 90s");
        m.instrument();
        const auto flange = m.add (0, 0, "modulation.studio-flanger", { { "note", k1 }, { "depth", 70 }, { "resonance", 60 }, { "effect", 80 } });
        const auto pipe = m.spare (0, 1, "filter.wah-cube", { { "position", 3 } });
        const auto push = m.spare (0, 2, "drive.mid-push", { { "boost", 80 }, { "bottom", -15 } });
        const auto amp = m.add (0, 3, "amp.four-voice-100", { { "gain", 3.6f }, { "treble", 5 }, { "middle", 7.5f }, { "bass", 5.5f }, { "presence", 5 }, { "depth", 5 } });
        m.add (0, 4, "cab.tight-412");
        const auto echo = m.spare (0, 6, "delay.tilt", { { "note", k4 }, { "mix", 36 }, { "feedback", 40 } });
        const auto room = m.add (0, 7, "reverb.warm-room", { { "level", 42 }, { "time", 1.3f } });
        m.song ("Crawl", "Crush", { off (flange), on (push), set (amp, { { "gain", 5.5f } }) }, "Pipe", { on (pipe), on (push), on (echo), set (amp, { { "gain", 5.5f } }) });
        m.macro (1, amp, "gain", 2, 8); m.macro (2, flange, "resonance"); m.macro (3, echo, "mix", 0, 60);
        all.push_back (m.done());
    }
    {   // The five sliders in a V, no space at all until the clean intro.
        Make m (reg, g, "Iron Downstroke", "After James Hetfield: scooped and tight", 190, { -4.8f, -0.4f, -0.6f });
        m.tags ("james hetfield metallica 제임스 헷필드 메탈리카 thrash metal 스래시 메탈 high gain 하이게인 rhythm downpicking 다운피킹 guitar 기타 80s");
        m.instrument();
        const auto gate = m.add (0, 0, "dynamics.hard-gate", { { "open", -50 }, { "close", -57 }, { "decay", 60 } });
        const auto amp = m.add (0, 1, "amp.cascade-two", { { "volume", 7 }, { "drive", 6.5f }, { "treble", 8 }, { "middle", 2.5f }, { "bass", 1.5f }, { "master", 3 }, { "eqOn", 1 }, { "eq80", 7.5f }, { "eq240", 6 }, { "eq750", 2 }, { "eq2200", 6 }, { "eq6600", 7.5f } });
        m.add (0, 2, "cab.modern-412t");
        const auto twice = m.spare (0, 4, "modulation.take-doubler", { { "voices", 1 }, { "wet", -2 }, { "slop", 30 } });
        const auto chorus = m.spare (0, 5, "modulation.sweet-chorus", { { "depth", 50 } });
        const auto hall = m.spare (0, 7, "reverb.open-hall", { { "time", 2.8f }, { "level", 42 } });
        m.song ("Rhythm", "Wall", { on (twice) }, "Clean Intro", { off (gate), set (amp, { { "channel", 0 }, { "volume", 5 }, { "master", 5 }, { "eqOn", 0 }, { "middle", 5 }, { "bass", 4 } }), on (chorus), on (hall) });
        m.macro (1, amp, "drive", 3, 9); m.macro (2, amp, "eq750", 0, 7); m.macro (3, twice, "wet", -24, 3);
        all.push_back (m.done());
    }
    {   // A tight drive cuts the lows, a gate before and one behind the amp cut the rest.
        Make m (reg, g, "Machine Geometry", "After modern djent: gated, dry, percussive", 110, { -16.4f, -2.3f, 8.9f });
        m.tags ("djent modern metal 젠트 모던 메탈 periphery meshuggah 메슈가 high gain 하이게인 gate 7-string 8-string 7현 guitar 기타");
        m.instrument();
        const auto gate = m.add (0, 0, "dynamics.tight-gate", { { "gate", 4 } });
        const auto tight = m.add (0, 1, "drive.needle", { { "drive", 1.5f }, { "attack", 5 }, { "level", 9 } });
        const auto amp = m.add (0, 2, "amp.extended-range-50", { { "gain", 4.5f }, { "gain2", 5 }, { "bass", 4.5f }, { "middle", 5.5f }, { "treble", 6 }, { "presence", 6 } });
        const auto shut = m.add (0, 3, "dynamics.hard-gate", { { "open", -42 }, { "close", -47 }, { "decay", 25 }, { "hold", 15 } });
        m.add (0, 4, "cab.tight-412", { { "lowcut", 75 }, { "highcut", 9500 } });
        const auto twice = m.add (0, 5, "modulation.take-doubler", { { "voices", 1 }, { "slop", 15 }, { "wet", -3 } });
        const auto echo = m.spare (0, 7, "delay.lattice", { { "note_time", k8D }, { "note_timeb", k4 }, { "mix", 40 }, { "feedback", 38 }, { "feedbackb", 38 } });
        const auto sky = m.spare (0, 8, "reverb.sky-wash", { { "decay", 7 }, { "mix", 45 }, { "intensity", 55 } });
        m.song ("Riff", "Lead", { off (shut), on (echo), on (sky, { { "mix", 32 }, { "decay", 4 } }), set (amp, { { "gain", 5.5f }, { "middle", 7 } }) }, "Glass", { off (gate), off (tight), off (shut), off (twice), off (amp), on (echo), on (sky) });
        m.macro (1, amp, "gain", 2, 8); m.macro (2, tight, "attack"); m.macro (3, sky, "mix", 0, 75);
        all.push_back (m.done());
    }
    {   // The whole guitar tuned down three frets, a treble booster into a dark, wide-open amp.
        Make m (reg, g, "Factory Smoke", "After Tony Iommi: slow doom, tuned down", 66, { -3, -1.1f, -2.1f });
        m.tags ("tony iommi black sabbath 토니 아이오미 블랙 사바스 블랙사바스 doom metal 둠 메탈 high gain riff 리프 guitar 기타 70s");
        m.instrument();
        m.add (0, 0, "pitch.capo", { { "autoEq", 5 }, { "interval", -3 }, { "tracking", 2 } });
        const auto push = m.add (0, 1, "drive.heather", { { "boost", 6.5f } });
        const auto amp = m.add (0, 2, "amp.pictorial-80", { { "volume", 7 }, { "treble", 6 }, { "bass", 4 }, { "drive", 6 }, { "fac", 1 } });
        m.add (0, 3, "cab.plate-412");
        const auto twice = m.spare (0, 5, "modulation.take-doubler", { { "voices", 0 }, { "wet", 0 }, { "slop", 60 } });
        const auto room = m.add (0, 6, "reverb.echo-chamber", { { "decay", 1.8f }, { "mix", 30 } });
        m.song ({ on (twice) }, { on (twice), set (push, { { "boost", 9 } }), set (room, { { "decay", 2.8f }, { "mix", 38 } }) });
        m.macro (1, push, "boost"); m.macro (2, amp, "volume", 4, 9.5f); m.macro (3, room, "mix", 0, 60);
        all.push_back (m.done());
    }
    {   // Next to nothing: a small lift from the wireless, a loud amp, a room.
        Make m (reg, g, "Schoolyard Stomp", "After Angus Young: dry, loud, no pedals", 122, { -11.3f, 0.7f, 0.1f });
        m.tags ("angus young malcolm ac/dc acdc ac dc 앵거스 영 에이씨디씨 crunch 크런치 hard rock 하드록 guitar 기타 sg");
        m.instrument();
        const auto push = m.add (0, 0, "drive.linen", { { "boost", 2 }, { "bright", 1 } });
        const auto amp = m.add (0, 1, "amp.london-50-early", { { "volumeb", 5.8f }, { "treble", 6 }, { "middle", 6.5f }, { "bass", 3 }, { "presence", 6 } });
        m.add (0, 2, "cab.weave-412h");
        const auto room = m.add (0, 4, "reverb.deep-room", { { "mode", 0 }, { "decay", 1.1f }, { "mix", 28 } });
        m.song ({ set (amp, { { "volumeb", 6.6f } }) }, { set (push, { { "boost", 6 } }), set (amp, { { "volumeb", 7.5f } }), set (room, { { "mix", 38 }, { "decay", 1.6f } }) });
        m.macro (1, amp, "volumeb", 3, 9); m.macro (2, push, "boost"); m.macro (3, room, "mix", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Copper Moon", "After Carlos Santana: endless singing lead", 118, { 1.7f, -7.1f, -8.1f });
        m.tags ("carlos santana 카를로스 산타나 산타나 lead solo sustain 리드 솔로 latin rock 라틴 guitar 기타");
        m.instrument();
        const auto push = m.spare (0, 0, "drive.moss", { { "drive", 3 }, { "tone", 4 } });
        const auto amp = m.add (0, 1, "amp.cascade-four", { { "channel", 0 }, { "gain", 5 }, { "drive", 6.5f }, { "treble", 6 }, { "middle", 7.5f }, { "bass", 4 }, { "presence", 3 } });
        m.add (0, 2, "cab.cast-112");
        const auto echo = m.add (0, 4, "delay.amber", { { "note", k4 }, { "mix", 26 }, { "feedback", 30 }, { "output", 2 } });
        const auto plate = m.add (0, 5, "reverb.motion-plate", { { "decay", 2.6f }, { "mix", 32 } });
        m.song ("Rhythm", "Melody", { set (amp, { { "channel", 2 } }), set (echo, { { "mix", 32 } }) }, "Solo", { on (push), set (amp, { { "channel", 2 }, { "drive", 7.5f } }), set (echo, { { "mix", 38 }, { "feedback", 38 } }), set (plate, { { "mix", 40 } }) });
        m.macro (1, amp, "drive", 3, 9.5f); m.macro (2, echo, "mix", 0, 60); m.macro (3, plate, "mix", 0, 65);
        all.push_back (m.done());
    }
    {   // Two copies a few cents off, left and right: the wide rack harmonizer of that time.
        Make m (reg, g, "Liquid Acrobat", "After Steve Vai: fluid lead, wide harmonizer", 100, { -5.9f, -1, -1.1f });
        m.tags ("steve vai 스티브 바이 스티브바이 lead solo 리드 솔로 harmonizer high gain shred 속주 guitar 기타");
        m.instrument();
        const auto wah = m.spare (0, 0, "filter.wah-buffered", { { "position", 6 } });
        const auto push = m.spare (0, 1, "drive.slate", { { "dist", 3 }, { "tone", 5 } });
        const auto drive = m.add (0, 2, "drive.foundry", { { "drive", 6 }, { "bass", 5 }, { "mid", 6 }, { "treble", 5 } });
        m.add (0, 3, "cab.cross-412g");
        const auto thirds = m.spare (0, 4, "pitch.scale-pair", { { "shift1", 9 }, { "voices", 0 }, { "mix", 45 }, { "key", 4 } });
        const auto wide = m.add (0, 5, "pitch.twin-shift", { { "pitch1", 0 }, { "fine1", 9 }, { "pitch2", 0 }, { "fine2", -9 }, { "voices", 2 }, { "level1", 55 }, { "level2", 55 }, { "delay1", 12 }, { "delay2", 18 }, { "pan1", -100 }, { "pan2", 100 } });
        const auto echo = m.add (0, 6, "delay.twin", { { "note_time", k4 }, { "note_time2", k8D }, { "mode", 2 }, { "mix", 34 }, { "feedback", 32 }, { "feedback2", 32 } });
        const auto hall = m.add (0, 7, "reverb.open-hall", { { "time", 3.2f }, { "level", 38 } });
        m.song ("Lead", "Thirds", { on (thirds) }, "Flight", { on (push), set (drive, { { "mid", 7 } }), set (echo, { { "mix", 44 }, { "feedback", 42 }, { "feedback2", 42 } }), set (hall, { { "time", 4.5f }, { "level", 48 } }) });
        m.macro (1, drive, "drive", 2, 9); m.macro (2, echo, "mix", 0, 65); m.macro (3, hall, "level", 0, 75); m.pedal (wah, "position");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Chrome Surfer", "After Joe Satriani: chrome lead, big echo", 132, { -14.4f, 0.1f, 3.5f });
        m.tags ("joe satriani 조 새트리아니 조 사트리아니 새트리아니 lead solo 리드 솔로 wah high gain shred 속주 guitar 기타");
        m.instrument();
        const auto wah = m.spare (0, 0, "filter.wah-buffered", { { "position", 7 } });
        const auto drive = m.add (0, 1, "drive.basalt", { { "dist", 6 }, { "tone", 5 } });
        const auto up = m.spare (0, 2, "fuzz.kestrel", { { "fuzz", 6 } });
        m.add (0, 3, "amp.wide-open-100", { { "channel", 0 }, { "gain", 4.5f }, { "master", 5 }, { "middle", 6 }, { "bass", 4 } });
        m.add (0, 4, "cab.weave-412h");
        const auto echo = m.add (0, 6, "delay.lattice", { { "note_time", k4 }, { "note_timeb", k8D }, { "mix", 36 }, { "feedback", 34 }, { "feedbackb", 34 }, { "cross", 25 }, { "highcut", 7000 } });
        const auto plate = m.add (0, 7, "reverb.motion-plate", { { "decay", 3 }, { "mix", 32 } });
        m.song ({ set (drive, { { "dist", 7 } }), set (echo, { { "mix", 42 } }) }, { on (up), set (drive, { { "dist", 7 } }), set (echo, { { "mix", 46 }, { "feedback", 44 }, { "feedbackb", 44 } }), set (plate, { { "mix", 40 } }) });
        m.macro (1, drive, "dist", 2, 10); m.macro (2, echo, "mix", 0, 65); m.macro (3, plate, "mix", 0, 65); m.pedal (wah, "position");
        all.push_back (m.done());
    }
    {   // Tone knob closed, one short wavering line per side, then the hall. The third scene is his guitar synthesizer.
        Make m (reg, g, "Wide Prairie", "After Pat Metheny: dark, round, twice delayed", 144, { -13.1f, 0.7f, -6.2f });
        m.tags ("pat metheny 팻 메시니 팻 메스니 jazz 재즈 clean 클린 chorus 코러스 guitar 기타");
        m.instrument();
        const auto synth = m.spare (0, 0, "pitch.solo-synth", { { "wave", 5 }, { "filter", 3600 }, { "decay", 1200 }, { "glide", 35 }, { "vibrato", 25 } });
        const auto comp = m.add (0, 1, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 3 }, { "attack", 12 } });
        const auto dark = m.add (0, 2, "filter.eq-param3", { { "highCut", 2600 }, { "midGain", 3 }, { "midFreq", 450 }, { "level", 2 } });
        m.add (0, 3, "amp.transistor-chorus-120", { { "volume", 1.6f }, { "treble", 4 } });
        m.add (0, 4, "cab.solid-212");
        const auto lines = m.add (0, 5, "delay.twin", { { "time", 14 }, { "time2", 26 }, { "mode", 2 }, { "mix", 50 }, { "feedback", 0 }, { "feedback2", 0 }, { "modrate", 0.35f }, { "moddepth", 45 }, { "spread", 100 } });
        const auto echo = m.add (0, 6, "delay.rack83", { { "note", k4 }, { "mix", 24 }, { "feedback", 25 } });
        const auto hall = m.add (0, 7, "reverb.mellow-hall", { { "time", 3.2f }, { "level", 44 } });
        m.song ({ set (hall, { { "level", 54 } }), set (comp, { { "ratio", 4 } }) }, { on (synth), set (dark, { { "highCut", 6000 }, { "midGain", 0 } }), set (echo, { { "mix", 34 } }), set (hall, { { "time", 4.2f }, { "level", 52 } }) });
        m.macro (1, dark, "highCut", 1200, 8000); m.macro (2, lines, "moddepth"); m.macro (3, hall, "level", 0, 75);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Mirror Lake", "After Bill Frisell: swells, loops, turned time", 74, { -7.1f, 0.1f, 0.8f });
        m.tags ("bill frisell 빌 프리셀 빌 프리젤 jazz ambient 재즈 앰비언트 volume swell 볼륨 스웰 clean 클린 loop guitar 기타");
        m.instrument();
        const auto swell = m.spare (0, 0, "dynamics.slow-bow", { { "attack", 5 }, { "sens", 6 } });
        const auto amp = m.add (0, 1, "amp.black-panel-12", { { "volume", 3.2f }, { "treble", 5 }, { "bass", 4 } });
        m.add (0, 2, "cab.delta-112s");
        const auto back = m.spare (0, 4, "delay.reverie", { { "note", k4 }, { "effect", 55 }, { "octave", 35 }, { "drift", 40 } });
        const auto loops = m.add (0, 5, "delay.shards", { { "note", k2 }, { "div", 2 }, { "mix", 34 }, { "feedback", 45 }, { "octaves", 25 }, { "reverse", 40 } });
        const auto hall = m.add (0, 6, "reverb.open-hall", { { "time", 4 }, { "level", 46 } });
        m.song ("Lake", "Swell", { on (swell), on (back), off (loops), set (hall, { { "time", 6 }, { "level", 60 } }) }, "Turned Time", { set (loops, { { "mix", 55 }, { "reverse", 70 }, { "octaves", 50 }, { "feedback", 60 } }) });
        m.macro (1, loops, "mix", 0, 70); m.macro (2, amp, "volume", 2, 6); m.macro (3, hall, "level", 0, 85);
        all.push_back (m.done());
    }
    {   // Straight into the desk: no amp, no cabinet.
        Make m (reg, g, "Hitmaker Wire", "After Nile Rodgers: bright chop, no amp", 114, { -5.7f, 1.7f, 1.8f });
        m.tags ("nile rodgers chic 나일 로저스 시크 funk disco 펑크 디스코 clean 클린 chop 커팅 direct no amp guitar 기타");
        m.instrument();
        const auto comp = m.add (0, 0, "dynamics.fet-limiter", { { "input", 6 }, { "attack", 3 }, { "release", 7 } });
        const auto desk = m.add (0, 1, "filter.eq-param3", { { "lowCut", 150 }, { "midGain", -4 }, { "midFreq", 450 }, { "highGain", 5 }, { "highFreq", 5000 } });
        const auto phase = m.spare (0, 2, "modulation.amber-phaser", { { "speed", 2.5f } });
        const auto wide = m.spare (0, 3, "modulation.still-detune", { { "delay", 0 }, { "detune", 7 }, { "width", 100 }, { "mix", 50 } });
        const auto plate = m.add (0, 5, "reverb.studio-plate", { { "decay", 1.1f }, { "mix", 22 }, { "highcut", 14000 } });
        m.song ("Chop", "Wide Chop", { on (wide), set (plate, { { "mix", 28 } }) }, "Phased", { on (phase), on (wide), set (plate, { { "mix", 28 }, { "decay", 1.8f } }) });
        m.macro (1, comp, "input", 3, 9); m.macro (2, desk, "highGain", -3, 9); m.macro (3, plate, "mix", 0, 55);
        all.push_back (m.done());
    }
    {   // The reverb runs into the preamp of a four-track recorder, which breaks up with it. A slow pad follows in the last scene.
        Make m (reg, g, "Four Track Ghost", "After Mk.gee: cassette preamp, no amp", 82, { -5.6f, 1.2f, -0.6f });
        m.tags ("mk.gee mkgee mk gee michael gordon 엠케이지 막기 two star lo-fi 로파이 cassette 카세트 no amp direct guitar 기타");
        m.instrument();
        m.path (1, -8.0f);
        const auto low = m.spare (0, 0, "pitch.capo", { { "autoEq", 5 }, { "interval", -5 }, { "tracking", 2 } });
        const auto pre = m.add (0, 1, "reverb.combo-spring", { { "level", 32 }, { "time", 2 } });
        m.add (0, 2, "dynamics.fet-limiter", { { "input", 6.5f }, { "ratio", 2 }, { "attack", 4 }, { "release", 7 } });
        const auto deck = m.add (0, 3, "drive.cassia", { { "gain-1", 7.5f }, { "gain-2", 6.5f }, { "treble", 4 }, { "bass", 6 } });
        m.add (0, 4, "modulation.chewed-tape", { { "feedback", 20 }, { "level", 1 }, { "flutter", 22 }, { "dropouts", 0 }, { "distortion", 10 }, { "highcut", 6500 }, { "mix", 60 } });
        const auto loop = m.add (0, 6, "delay.orbit", { { "note", k8 }, { "heads", 1 }, { "intensity", 3.5f }, { "mix", 30 }, { "spread", 70 } });
        m.link (1, 0, 1);
        const auto pad = m.spare (1, 1, "pitch.pulse-strings", { { "level", 0 }, { "attack", 700 }, { "frequency", 1400 }, { "chorus", 70 } });
        const auto quiet = m.add (1, 2, "utility.volume", { { "position", 0 } });
        const auto haze = m.add (1, 6, "reverb.swirl-hall", { { "time", 5 }, { "level", 60 } });
        m.song ("Elastic", "Baritone", { on (low), set (pre, { { "level", 42 } }) }, "Bowed Ghost", { on (pad), off (quiet), set (loop, { { "mix", 42 } }), set (haze, { { "level", 80 } }) });
        m.macro (1, deck, "gain-1", 4, 10); m.macro (2, pre, "level", 0, 70); m.macro (3, loop, "mix", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Thousand Petals", "After Tim Henson: glassy hybrid picking", 120, { 6.7f, -0.8f, -14.5f });
        m.tags ("tim henson polyphia 팀 헨슨 폴리피아 clean 클린 hybrid picking 하이브리드 피킹 math rock guitar 기타");
        m.instrument();
        const auto comp = m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 6 }, { "attack", 7 }, { "tone", 6 } });
        const auto amp = m.add (0, 1, "amp.hot-british-100", { { "channel", 0 }, { "gain", 5 }, { "level", 12 }, { "treble", 6 }, { "middle", 4.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.tuned-212", { { "lowcut", 90 } });
        const auto up = m.spare (0, 4, "pitch.octave-halo", { { "lower", 0 }, { "upper", 45 }, { "unison", 40 } });
        const auto echo = m.add (0, 5, "delay.driftduck", { { "note", k8D }, { "mix", 34 }, { "feedback", 32 }, { "mode", 2 }, { "duckpost", 45 } });
        const auto halo = m.add (0, 6, "reverb.halo", { { "decay", 3 }, { "mix", 26 }, { "intensity", 35 } });
        m.song ("Petals", "Octaves", { on (up), set (halo, { { "mix", 34 } }) }, "Lead", { set (amp, { { "channel", 1 }, { "gain", 4.5f }, { "level", 0 }, { "middle", 6 } }), set (echo, { { "mix", 40 } }), set (halo, { { "mix", 34 }, { "decay", 4.5f } }) });
        m.macro (1, comp, "sustain"); m.macro (2, echo, "mix", 0, 60); m.macro (3, halo, "mix", 0, 65);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Desert Siesta", "After Khruangbin's Mark Speer: dub spring", 92, { -11.7f, 1, -1 });
        m.tags ("khruangbin mark speer 크루앙빈 크룽빈 마크 스피어 clean 클린 spring dub 스프링 덥 psychedelic guitar 기타");
        m.instrument();
        const auto wah = m.spare (0, 0, "filter.wah-cube", { { "position", 5 } });
        const auto dist = m.spare (0, 1, "drive.slate", { { "dist", 4 }, { "tone", 3.5f } });
        const auto phase = m.spare (0, 2, "modulation.studio-phaser", { { "rate", 0.45f }, { "stages", 1 }, { "mix", 50 } });
        const auto amp = m.add (0, 3, "amp.black-panel-22", { { "volume", 3.4f }, { "treble", 5 }, { "bass", 4 } });
        m.add (0, 4, "cab.delta-112k");
        const auto tape = m.add (0, 6, "delay.ferric", { { "note", k8D }, { "mix", 28 }, { "feedback", 36 }, { "spring", 0 } });
        const auto spring = m.add (0, 7, "reverb.drip-tank", { { "dwell", 60 }, { "drip", 65 }, { "springs", 3 }, { "mix", 42 } });
        m.song ("Siesta", "Phase", { on (phase) }, "Dub Solo", { on (dist), on (wah), set (tape, { { "mix", 40 }, { "feedback", 48 } }), set (spring, { { "mix", 50 } }) });
        m.macro (1, amp, "volume", 2, 6.5f); m.macro (2, tape, "mix", 0, 60); m.macro (3, spring, "mix", 0, 75); m.pedal (wah, "position");
        all.push_back (m.done());
    }
    {   // Reverb in front, a hard limiter behind: the whole space is squashed with the note.
        Make m (reg, g, "Kaleidoscope Smear", "After Kevin Parker: squashed fuzz and phase", 116, { -6.2f, 0.6f, 1.7f });
        m.tags ("kevin parker tame impala 케빈 파커 테임 임팔라 테임임팔라 fuzz 퍼즈 phaser 페이저 psychedelic 사이키델릭 guitar 기타");
        m.instrument();
        const auto fuzz = m.add (0, 0, "fuzz.clay", { { "fuzz", 7.5f }, { "guitar", 9 } });
        const auto blue = m.add (0, 1, "drive.cedar", { { "gain", 3 }, { "tone", 5 } });
        const auto spring = m.add (0, 2, "reverb.combo-spring", { { "level", 42 }, { "time", 2.8f } });
        const auto echo = m.add (0, 3, "delay.reel", { { "note", k8D }, { "heads", 1 }, { "mix", 28 }, { "feedback", 34 }, { "mode", 1 } });
        const auto phase = m.add (0, 4, "modulation.current-phaser", { { "rate", 2.5f }, { "color", 1 }, { "mix", 50 }, { "spread", 60 } });
        const auto wave = m.spare (0, 5, "modulation.studio-vibrato", { { "colour", 0 }, { "note", k4 }, { "depth", 35 }, { "wave", 1 } });
        m.add (0, 6, "dynamics.fet-limiter-stereo", { { "input", 7.5f }, { "ratio", 3 }, { "attack", 6 }, { "release", 7 } });
        m.add (0, 7, "filter.slope-cut", { { "hpFreq", 90 }, { "lpFreq", 6500 } });
        m.song ("Fuzz", "Swirl", { off (fuzz), set (phase, { { "rate", 4 } }), set (blue, { { "gain", 2 } }) }, "Smear", { on (wave), set (echo, { { "mix", 44 }, { "feedback", 48 } }), set (spring, { { "level", 60 } }) });
        m.macro (1, phase, "rate"); m.macro (2, fuzz, "fuzz", 3, 10); m.macro (3, spring, "level", 0, 75);
        all.push_back (m.done());
    }
    {   // Solid-state clean for the funk, a starving fuzz and octaves for the rest, and a room that shuts like a door.
        Make m (reg, g, "Porcelain Riot", "After St. Vincent: angular, choked fuzz", 124, { -10.4f, -3.9f, -6.9f });
        m.tags ("st. vincent st vincent saint vincent annie clark 세인트 빈센트 애니 클락 fuzz 퍼즈 art rock indie guitar 기타");
        m.instrument();
        m.add (0, 0, "dynamics.ota-squash", { { "sustain", 5 } });
        const auto octaves = m.spare (0, 1, "pitch.twin-shift", { { "pitch1", 12 }, { "level1", 55 }, { "pitch2", -12 }, { "level2", 65 }, { "voices", 1 }, { "mode1", 0 }, { "mode2", 0 } });
        const auto fuzz = m.spare (0, 2, "fuzz.geyser", { { "drive", 6 }, { "gate", 7 }, { "comp", 2 }, { "stab", 10 } });
        m.add (0, 3, "amp.transistor-chorus-120", { { "volume", 2 }, { "treble", 6 } });
        m.add (0, 4, "cab.solid-212");
        const auto wide = m.add (0, 5, "modulation.still-water-chorus", { { "sw1", 0 }, { "sw2", 1 }, { "mix", 40 } });
        const auto door = m.add (0, 6, "reverb.gated-burst", { { "decay", 0.35f }, { "mix", 34 } });
        m.song ("Porcelain", "Choked", { on (fuzz), set (door, { { "mix", 42 } }) }, "Riot", { on (fuzz), on (octaves), off (wide), set (door, { { "mix", 50 }, { "decay", 0.5f } }) });
        m.macro (1, fuzz, "gate", 4, 10); m.macro (2, fuzz, "drive"); m.macro (3, door, "mix", 0, 70);
        all.push_back (m.done());
    }
    {   // Take upon take of one fuzz, each a little different. His was the op-amp version, fuzz.tuff: true to him, but three times the load.
        Make m (reg, g, "Silver Avalanche", "After Billy Corgan: a wall of stacked fuzz", 80, { -5.5f, -2.8f, 2.8f });
        m.tags ("billy corgan smashing pumpkins 빌리 코건 스매싱 펌킨스 스매싱펌킨스 fuzz 퍼즈 big muff alternative 90s guitar 기타 wall");
        m.instrument();
        const auto fuzz = m.spare (0, 0, "fuzz.marl", { { "sustain", 8 }, { "tone", 6 }, { "mid", 3 } });
        const auto amp = m.add (0, 1, "amp.master-lead-100", { { "gain", 2.8f }, { "master", 4.5f }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 5 } });
        m.add (0, 2, "cab.modern-412t");
        const auto takes = m.spare (0, 3, "modulation.take-doubler", { { "voices", 2 }, { "slop", 45 }, { "wet", -1 } });
        const auto phase = m.add (0, 4, "modulation.studio-phaser", { { "rate", 0.3f }, { "stages", 2 }, { "mix", 50 } });
        const auto echo = m.add (0, 6, "delay.felt", { { "note", k8 }, { "mix", 26 }, { "feedback", 32 } });
        const auto hall = m.add (0, 7, "reverb.open-hall", { { "time", 2.6f }, { "level", 36 } });
        m.song ("Drift", "Avalanche", { on (fuzz), on (takes), off (phase), off (echo), set (hall, { { "level", 26 } }) }, "Solo", { on (fuzz, { { "sustain", 9.5f }, { "tone", 7 } }), set (phase, { { "rate", 0.9f } }), set (echo, { { "note", k4 }, { "mix", 36 } }) });
        m.macro (1, fuzz, "sustain", 3, 10); m.macro (2, amp, "gain", 1, 7); m.macro (3, hall, "level", 0, 70);
        all.push_back (m.done());
    }
    {   // Several heads of a steel drum at once, a small valve combo and the arm.
        Make m (reg, g, "Lagoon Echoes", "After Hank Marvin: twang, many-headed echo", 132, { -10.6f, 0.4f, -0.2f });
        m.tags ("hank marvin the shadows 행크 마빈 섀도우즈 surf twang 트웽 echo 에코 clean 클린 instrumental 60s guitar 기타");
        m.instrument();
        const auto arm = m.spare (0, 0, "modulation.studio-vibrato", { { "wave", 0 }, { "colour", 0 }, { "rate", 4.6f }, { "depth", 14 } });
        const auto echo = m.add (0, 1, "delay.drum", { { "note", k4 }, { "heads", 8 }, { "length", 4.5f }, { "mix", 44 }, { "tone", 6 } });
        const auto amp = m.add (0, 2, "amp.pentode-15", { { "volume", 4 }, { "cut", 2 } });
        m.add (0, 3, "cab.chapel-112");
        const auto hall = m.add (0, 5, "reverb.bright-sheet", { { "time", 1.9f }, { "level", 32 } });
        m.song ({ set (echo, { { "heads", 11 }, { "mix", 50 } }) }, { on (arm), set (amp, { { "volume", 5.5f } }), set (hall, { { "time", 2.8f }, { "level", 42 } }) });
        m.macro (1, echo, "mix", 0, 65); m.macro (2, amp, "volume", 2, 7); m.macro (3, hall, "level", 0, 65);
        all.push_back (m.done());
    }
}

void bassPlayers (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Famous Bass";
    {   // Bridge pickup, the big folded horn, and a loop of itself to play over.
        Make m (reg, g, "Fretless Moon", "After Jaco Pastorius: singing fretless", 88, { -2.5f, 0.2f, 3 });
        m.tags ("jaco pastorius weather report 자코 파스토리우스 자코 웨더 리포트 fretless 프렛리스 jazz fusion 재즈 퓨전 finger 핑거 bass 베이스");
        m.instrument();
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 4.5f } });
        const auto neck = m.add (0, 1, "pitch.fretless", { { "attack", 40 }, { "blur", 0 }, { "resonance", 40 }, { "voicing", 1 }, { "depth", 50 }, { "direct", 25 } });
        const auto growl = m.add (0, 2, "filter.eq-param3", { { "midGain", 5 }, { "midFreq", 750 }, { "highGain", -3 }, { "lowGain", -2 } });
        const auto fuzz = m.spare (0, 3, "fuzz.trench", { { "drive", 45 }, { "direct", 50 } });
        m.add (0, 4, "amp.blue-line-360", { { "gain", 4.5f }, { "bass", 6 }, { "treble", 5 } });
        m.add (0, 5, "cab.fold-b118", { { "mix", 60 } });
        const auto lines = m.add (0, 6, "modulation.studio-chorus", { { "rate", 0.35f }, { "depth", 30 }, { "lowcut", 220 } });
        const auto echo = m.spare (0, 7, "delay.rack83", { { "note", k4 }, { "mix", 36 }, { "feedback", 45 } });
        const auto plate = m.add (0, 8, "reverb.studio-plate", { { "decay", 2.2f }, { "mix", 24 }, { "lowcut", 220 } });
        m.song ("Melody", "Doubled", { set (lines, { { "depth", 60 } }), set (plate, { { "mix", 32 } }) }, "Loop Solo", { on (fuzz), on (echo) });
        m.macro (1, neck, "depth"); m.macro (2, growl, "midGain", -3, 9); m.macro (3, plate, "mix", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Red Slap Engine", "After Flea: bright, hard, driven slap", 124, { -18.3f, -5.8f, -5.7f });
        m.tags ("flea red hot chili peppers rhcp 플리 레드 핫 칠리 페퍼스 레드핫칠리페퍼스 slap 슬랩 funk rock 펑크 bass 베이스");
        m.instrument();
        m.add (0, 0, "dynamics.fet-limiter", { { "input", 5 }, { "attack", 3 }, { "release", 7 } });
        const auto env = m.spare (0, 1, "filter.env-opto", { { "gain", 3.5f }, { "peak", 5 }, { "mode", 0 }, { "mix", 75 } });
        const auto grit = m.spare (0, 2, "drive.kelp", { { "gain", 4 }, { "balance", 6 }, { "high", 6 } });
        const auto amp = m.add (0, 3, "amp.rock-solid-800", { { "volume", 2.5f }, { "treble", 6.5f }, { "lomid", 4 }, { "bass", 6.5f }, { "hiboost", 1 } });
        m.add (0, 4, "cab.hall-b410");
        m.song ("Slap", "Driven", { on (grit) }, "Envelope", { on (env) });
        m.macro (1, amp, "volume", 1, 5); m.macro (2, amp, "treble", 2, 9); m.macro (3, env, "gain", 0, 9);
        all.push_back (m.done());
    }
    {   // A clean line and a driven one, both straight into the desk.
        Make m (reg, g, "Northern Growl", "After Geddy Lee: clanking, driven top", 138, { -6.7f, 1, -0.2f });
        m.tags ("geddy lee rush 게디 리 러시 drive 드라이브 progressive rock finger 핑거 bass 베이스");
        m.instrument();
        m.path (1, -4.0f);
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 } });
        m.link (1, 0, 1);
        const auto grit = m.add (1, 1, "drive.pier", { { "drive", 7 }, { "presence", 7 }, { "blend", 9 }, { "treble", 6 }, { "bass", 4 } });
        const auto clank = m.add (1, 2, "filter.eq-param3", { { "midGain", 5 }, { "midFreq", 1800 }, { "lowCut", 110 }, { "highCut", 8000 } });
        m.add (0, 2, "filter.eq-bass4", { { "low", 2 }, { "lowMid", -3 }, { "highMid", 3 }, { "high", 2 } });
        const auto wide = m.spare (1, 4, "modulation.studio-chorus", { { "rate", 0.5f }, { "depth", 35 }, { "lowcut", 300 } });
        m.song ({ on (wide) }, { set (grit, { { "drive", 9 } }), set (clank, { { "midGain", 8 } }), lift (clank, 2) });
        m.macro (1, grit, "drive"); m.macro (2, clank, "midGain", -3, 10); m.macro (3, grit, "presence");
        all.push_back (m.done());
    }
    {   // The lows stay clean under a wide fuzz. In the last scene a synthesizer joins below.
        Make m (reg, g, "Event Engine", "After Chris Wolstenholme: fuzz over clean low", 122, { 4.2f, 0.6f, 1 });
        m.tags ("chris wolstenholme muse 크리스 볼스텐홈 뮤즈 fuzz drive 퍼즈 synth bass 베이스 rock");
        m.instrument();
        m.path (1, -4.0f);
        m.split (1, 0, 1, 220);
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 } });
        m.add (0, 1, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 8 }, { "attack", 1 }, { "level", 5 } });
        const auto synth = m.spare (0, 2, "pitch.floor-shapes", { { "wave", 2 }, { "mix", 45 }, { "tone", 900 }, { "instrument", 1 } });
        const auto fuzz = m.add (1, 1, "fuzz.peat", { { "sustain", 6.5f }, { "tone", 6 } });
        m.add (1, 2, "cab.power-b810");
        const auto wide = m.add (1, 4, "modulation.take-doubler", { { "voices", 0 }, { "wet", -4 }, { "slop", 25 } });
        const auto door = m.add (1, 5, "reverb.motion-room", { { "decay", 0.6f }, { "mix", 16 }, { "lowcut", 200 } });
        m.song ("Riff", "Wide Fuzz", { set (fuzz, { { "sustain", 8 } }), set (wide, { { "wet", 0 } }) }, "Engine", { on (synth), set (fuzz, { { "sustain", 9 }, { "tone", 7.5f } }), set (door, { { "mix", 26 } }) });
        m.macro (1, fuzz, "sustain"); m.macro (2, fuzz, "tone"); m.macro (3, synth, "mix");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Coiled Current", "After Justin Chancellor: picked grit, flange", 96, { 3.7f, 0.7f, 0.1f });
        m.tags ("justin chancellor tool 저스틴 챈슬러 툴 pick 피크 drive flanger 플랜저 progressive metal bass 베이스");
        m.instrument();
        m.path (1, -3.0f);
        m.split (1, 0, 1, 300);
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 } });
        m.add (0, 1, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 8 }, { "attack", 1 }, { "level", 5 } });
        const auto grit = m.add (1, 1, "drive.flint", { { "distortion", 4.5f }, { "filter", 5 }, { "blend", 80 } });
        m.add (1, 2, "cab.amber-b810");
        const auto flange = m.spare (1, 4, "modulation.studio-flanger", { { "note", k1 }, { "depth", 75 }, { "resonance", 60 }, { "voicing", 1 } });
        const auto echo = m.spare (1, 5, "delay.tilt", { { "note", k8D }, { "mix", 44 }, { "feedback", 45 } });
        const auto room = m.add (1, 6, "reverb.warm-room", { { "level", 24 }, { "time", 0.8f } });
        m.song ("Pick", "Flange", { on (flange) }, "Echo", { on (echo), set (grit, { { "distortion", 7 } }), set (room, { { "level", 36 } }) });
        m.macro (1, grit, "distortion"); m.macro (2, flange, "resonance"); m.macro (3, echo, "mix", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Thumb Electric", "After Marcus Miller: scooped, sparkling slap", 104, { -3.6f, 0.3f, 2 });
        m.tags ("marcus miller 마커스 밀러 slap 슬랩 thumb 썸 funk jazz fusion 펑크 재즈 퓨전 bass 베이스");
        m.instrument();
        const auto comp = m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 5 } });
        const auto tone = m.add (0, 1, "filter.eq-bass4", { { "low", 4 }, { "lowMid", -5 }, { "lowMidFreq", 1 }, { "highMid", 2 }, { "highMidFreq", 2 }, { "high", 7 } });
        const auto oct = m.spare (0, 2, "pitch.mono-octave", { { "instrument", 1 }, { "oct1", 40 }, { "tone", 500 } });
        m.add (0, 3, "amp.studio-hybrid-900", { { "gain", 3 }, { "enhancer", 5 } });
        m.add (0, 4, "cab.hall-b410", { { "mix", 55 } });
        const auto air = m.spare (0, 5, "modulation.studio-chorus", { { "rate", 0.4f }, { "depth", 35 }, { "lowcut", 350 } });
        const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 1.3f }, { "mix", 16 }, { "lowcut", 300 } });
        m.song ("Thumb", "Octave", { on (oct) }, "Solo", { on (air), set (plate, { { "decay", 2.4f }, { "mix", 28 } }) });
        m.macro (1, tone, "high", -3, 10); m.macro (2, comp, "peakReduction"); m.macro (3, plate, "mix", 0, 45);
        all.push_back (m.done());
    }
    {   // Old flat strings, one finger, a felt mute, a small valve amp in a basement.
        Make m (reg, g, "Basement Groove", "After James Jamerson: dark, round, one finger", 112, { -5.3f, 0.1f, 0 });
        m.tags ("james jamerson motown 제임스 제머슨 제임스 재머슨 모타운 soul 소울 finger 핑거 flatwound bass 베이스 60s");
        m.instrument();
        m.add (0, 0, "dynamics.vari-mu", { { "threshold", 5 }, { "output", 4 } });
        const auto strings = m.add (0, 1, "filter.eq-param3", { { "lowGain", 2 }, { "highCut", 1900 }, { "midGain", 2 }, { "midFreq", 300 } });
        const auto amp = m.add (0, 2, "amp.flip-top-30", { { "volume", 4 }, { "bass", 6 }, { "treble", 3 } });
        m.add (0, 3, "cab.flip-b115");
        const auto room = m.add (0, 4, "reverb.echo-chamber", { { "decay", 0.8f }, { "mix", 14 } });
        m.song ({ set (amp, { { "volume", 4.6f } }) }, { set (strings, { { "highCut", 3600 } }), set (amp, { { "volume", 5 } }), set (room, { { "mix", 22 } }) });
        m.macro (1, amp, "volume", 2.5f, 8); m.macro (2, strings, "highCut", 900, 6000); m.macro (3, room, "mix", 0, 40);
        all.push_back (m.done());
    }
}
} // namespace

void artistRigs (const mr::Registry& registry, std::vector<StarterRig>& all)
{
    guitarists (registry, all);
    bassPlayers (registry, all);
}
