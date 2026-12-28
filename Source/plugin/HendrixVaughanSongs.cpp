// Presets after songs of Jimi Hendrix and Stevie Ray Vaughan. RigMaker.h explains how a rig is written.
//
// What is published was looked up on 2026-12-27 (Kit/evidence/37-heroes). Hendrix: Marshall stacks turned up, a Fuzz Face, the Octavia of
// Roger Mayer in the solos of Purple Haze and Fire, a Leslie on Little Wing, a wah on Burning of the Midnight Lamp and Voodoo Child, a
// Uni-Vibe on Machine Gun and at Woodstock, a guitar turned round in Castles Made of Sand. Vaughan: a Tube Screamer as the only pedal of
// "Texas Flood" (a magazine gives Drive 2 to 3, Tone 4), Vibroverbs and Super Reverbs, a Vibratone on Couldn't Stand the Weather and Cold
// Shot, a Dimension D over solos. What is not named here is our own guess, and so are the tempos.

#include "RigMaker.h"

void hendrixVaughanSongs (const mr::Registry&, std::vector<StarterRig>&);

namespace hendrix_vaughan
{
using namespace rigs;
constexpr const char* kJimi = "Jimi Hendrix"; constexpr const char* kStevie = "Stevie Ray Vaughan";
std::string jimi (const char* record, const char* more) { return std::string (more) + " guitar electric 기타 일렉 jimi hendrix 지미 헨드릭스 헨드릭스 experience stratocaster 스트라토캐스터 marshall 마샬 60s blues rock psychedelic 사이키델릭 " + record; }
std::string stevie (const char* record, const char* more) { return std::string (more) + " guitar electric 기타 일렉 stevie ray vaughan srv 스티비 레이 본 스티비레이본 double trouble texas blues 텍사스 블루스 stratocaster 80s " + record; }
const char* const kExp = "are you experienced 1967", * const kAxis = "axis bold as love 1967", * const kLady = "electric ladyland 1968", * const kGyps = "band of gypsys 1970";
const char* const kFlood = "texas flood 1983", * const kWeather = "couldn't stand the weather 1984", * const kSoul = "soul to soul 1985", * const kStep = "in step 1989";
#define ALL all.push_back (m.done())

void hendrix (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // The octave comes last, in front of the amp, where the solo was laid over the rest.
        Make m (reg, kJimi, "Purple Haze", "Fuzz riff, then an octave on top", 109, {}); m.tags (jimi (kExp, "purple haze 퍼플 헤이즈 fuzz 퍼즈 octavia 옥타비아 riff solo").c_str()); m.instrument();
        const auto fuzz = m.add (0, 0, "fuzz.clay", { { "fuzz", 7 } }); const auto up = m.spare (0, 1, "fuzz.merlin", { { "drive", 6 }, { "octave", 1 } });
        const auto amp = m.add (0, 2, "amp.london-100", { { "volumeb", 5 }, { "treble", 6 }, { "middle", 7 }, { "bass", 3.5f } }); m.add (0, 3, "cab.weave-412m"); const auto room = m.add (0, 6, "reverb.stairwell", { { "decay", 1.2f }, { "mix", 10 } });
        m.song ("Riff", "Verse Chords", { off (fuzz) }, "Octave Solo", { on (up), set (room, { { "mix", 18 } }) }); m.macro (1, fuzz, "fuzz"); m.macro (2, amp, "volumeb", 2, 9); m.macro (3, room, "mix", 0, 40); ALL;
    }
    {
        Make m (reg, kJimi, "Hey Joe", "Rolling clean chords, amp just waking up", 82, {}); m.tags (jimi (kExp, "hey joe 헤이 조 clean 클린 edge chords walk").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.london-45", { { "volumeb", 3.6f }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 2, "cab.weave-412m"); const auto room = m.add (0, 5, "reverb.stairwell", { { "decay", 1.6f }, { "mix", 14 } });
        m.song ("Chords", "Walk Up", { set (amp, { { "volumeb", 4.6f } }) }, "Solo", { set (amp, { { "volumeb", 5.8f }, { "middle", 7.5f } }), set (room, { { "mix", 20 } }) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, room, "mix", 0, 40); m.macro (3, amp, "treble"); ALL;
    }
    {
        Make m (reg, kJimi, "The Wind Cries Mary", "Warm, nearly clean chord melody", 76, {}); m.tags (jimi (kExp, "the wind cries mary 윈드 크라이스 메리 clean 클린 ballad 발라드 chord melody warm").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.london-45", { { "volumeb", 3 }, { "treble", 5 }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 2, "cab.weave-412e"); const auto plate = m.add (0, 5, "reverb.studio-plate", { { "decay", 1.8f }, { "mix", 16 } });
        m.song ("Chord Melody", "Closer", { set (plate, { { "mix", 9 } }) }, "Solo", { set (amp, { { "volumeb", 4.4f } }), set (plate, { { "mix", 22 } }) }); m.macro (1, amp, "volumeb", 2, 8); m.macro (2, plate, "mix", 0, 45); m.macro (3, amp, "treble"); ALL;
    }
    {
        Make m (reg, kJimi, "Foxy Lady", "Germanium fuzz into a stack that growls", 97, {}); m.tags (jimi (kExp, "foxy lady foxey 폭시 레이디 fuzz 퍼즈 feedback heavy riff").c_str()); m.instrument();
        const auto fuzz = m.add (0, 0, "fuzz.clay", { { "fuzz", 6 } }); const auto amp = m.add (0, 1, "amp.london-100", { { "volumeb", 5.5f }, { "treble", 5.5f }, { "middle", 7 }, { "bass", 4 } }); m.add (0, 2, "cab.weave-412h"); const auto room = m.add (0, 5, "reverb.off-mic", { { "time", 0.7f }, { "level", 24 } });
        m.song ("Riff", "Without Fuzz", { off (fuzz) }, "Screaming", { set (fuzz, { { "fuzz", 9 } }), set (room, { { "level", 34 } }) }); m.macro (1, fuzz, "fuzz"); m.macro (2, amp, "volumeb", 2, 9); m.macro (3, room, "level", 0, 45); ALL;
    }
    {
        Make m (reg, kJimi, "Fire", "Tight stabs, octave fuzz for the solo", 152, {}); m.tags (jimi (kExp, "fire 파이어 fast stabs crunch 크런치 octavia 옥타비아 solo").c_str()); m.instrument();
        const auto up = m.spare (0, 0, "fuzz.merlin", { { "drive", 6 }, { "octave", 1 } }); const auto amp = m.add (0, 1, "amp.london-100", { { "volumeb", 4.6f }, { "treble", 6.5f }, { "middle", 7 }, { "bass", 3 } }); m.add (0, 2, "cab.weave-412m"); const auto near = m.add (0, 5, "reverb.near-air", { { "mix", 14 } });
        m.song ("Stabs", "Louder", { set (amp, { { "volumeb", 6 } }) }, "Octave Solo", { on (up), set (near, { { "mix", 22 } }) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, up, "drive"); m.macro (3, near, "mix", 0, 40); ALL;
    }
    {
        Make m (reg, kJimi, "Manic Depression", "A loud waltz that leans on the amp", 152, {}); m.tags (jimi (kExp, "manic depression 매닉 디프레션 waltz 왈츠 crunch 크런치 fuzz solo").c_str()); m.instrument();
        const auto fuzz = m.spare (0, 0, "fuzz.clay", { { "fuzz", 6.5f } }); const auto amp = m.add (0, 1, "amp.london-100", { { "volumeb", 5.5f }, { "treble", 5.5f }, { "middle", 7.5f }, { "bass", 4 } }); m.add (0, 2, "cab.weave-412m"); const auto room = m.add (0, 5, "reverb.stairwell", { { "decay", 1 }, { "mix", 10 } });
        m.song ("Waltz", "Pressed", { set (amp, { { "volumeb", 7 } }) }, "Fuzz Solo", { on (fuzz), set (room, { { "mix", 18 } }) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, fuzz, "fuzz"); m.macro (3, room, "mix", 0, 40); ALL;
    }
    {   // The first song he put through a turning speaker. The pedal changes between slow and fast.
        Make m (reg, kJimi, "Little Wing", "Clean chords through a slow turning horn", 70, {}); m.tags (jimi (kAxis, "little wing 리틀 윙 clean 클린 leslie 레슬리 rotary 로터리 ballad chord melody").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.london-45", { { "volumeb", 3 }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 4 } }); const auto horn = m.add (0, 2, "modulation.rotary-tall", { { "speed", 0 }, { "drive", 1.5f }, { "mix", 85 } }); m.add (0, 3, "cab.weave-412m"); const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 2.4f }, { "mix", 18 } });
        m.song ("Intro Chords", "Verse", { set (horn, { { "mix", 55 } }) }, "Solo", { set (amp, { { "volumeb", 4.6f } }), set (horn, { { "mix", 70 } }), set (plate, { { "mix", 24 } }) }); m.macro (1, horn, "mix"); m.macro (2, amp, "volumeb", 2, 8); m.macro (3, plate, "mix", 0, 45); ALL;
    }
    {
        Make m (reg, kJimi, "Castles Made of Sand", "Sliding clean fourths, then turned round", 86, {}); m.tags (jimi (kAxis, "castles made of sand 캐슬 메이드 오브 샌드 clean 클린 slide reverse 리버스 backwards").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.london-45", { { "volumeb", 3.2f }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 2, "cab.weave-412m"); const auto back = m.spare (0, 4, "delay.rewind", { { "time", 700 }, { "feedback", 10 }, { "mix", 85 } }); const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 1.8f }, { "mix", 14 } });
        m.song ("Fourths", "Wider", { set (plate, { { "mix", 22 } }) }, "Turned Round", { on (back), set (amp, { { "volumeb", 5 } }) }); m.macro (1, amp, "volumeb", 2, 8); m.macro (2, back, "mix"); m.macro (3, plate, "mix", 0, 45); ALL;
    }
    {
        Make m (reg, kJimi, "Bold as Love (Jimi Hendrix)", "Chord melody; a slow sweep for the end", 82, {}); m.tags (jimi (kAxis, "bold as love 볼드 애즈 러브 phasing 페이징 uni-vibe 유니바이브 chord melody edge solo").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.london-100", { { "volumeb", 3.4f }, { "treble", 5.5f }, { "middle", 6.5f }, { "bass", 4 } }); const auto vibe = m.spare (0, 2, "modulation.lamplight-vibe", { { "speed", 2 }, { "intensity", 7 } }); m.add (0, 3, "cab.weave-412m"); const auto sweep = m.spare (0, 5, "modulation.studio-flanger"); const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 2 }, { "mix", 14 } });
        m.song ("Chord Melody", "Louder", { set (amp, { { "volumeb", 4.8f } }) }, "Swept Solo", { on (vibe), on (sweep), set (amp, { { "volumeb", 6 } }), set (plate, { { "mix", 22 } }) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, vibe, "speed", 0, 7); m.macro (3, plate, "mix", 0, 45); ALL;
    }
    {
        Make m (reg, kJimi, "Spanish Castle Magic", "Heavy riff, the stack wide open", 122, {}); m.tags (jimi (kAxis, "spanish castle magic 스패니시 캐슬 매직 heavy riff 리프 fuzz crunch").c_str()); m.instrument();
        const auto fuzz = m.spare (0, 0, "fuzz.shale", { { "fuzz", 6 } }); const auto amp = m.add (0, 1, "amp.london-100", { { "volumeb", 6.5f }, { "treble", 5.5f }, { "middle", 7.5f }, { "bass", 4.5f } }); m.add (0, 2, "cab.weave-412h"); const auto room = m.add (0, 5, "reverb.stairwell", { { "decay", 1.1f }, { "mix", 10 } });
        m.song ("Riff", "Verse", { set (amp, { { "volumeb", 4.4f } }) }, "Fuzz Lead", { on (fuzz), set (room, { { "mix", 18 } }) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, fuzz, "fuzz"); m.macro (3, room, "mix", 0, 40); ALL;
    }
    {
        Make m (reg, kJimi, "All Along the Watchtower", "Bright strum; echo and wah for the solos", 113, {}); m.tags (jimi (kLady, "all along the watchtower 올 어롱 더 워치타워 wah 와우 slide echo solo strum").c_str()); m.instrument();
        const auto wah = m.spare (0, 0, "filter.wah-ring", { { "position", 5 } }); const auto amp = m.add (0, 1, "amp.london-100", { { "volumeb", 4 }, { "treble", 6 }, { "middle", 6.5f }, { "bass", 3.5f } }); m.add (0, 2, "cab.weave-412m"); const auto echo = m.spare (0, 4, "delay.slide", { { "time", 300 }, { "sustain", 3 }, { "mix", 26 } }); const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 2 }, { "mix", 16 } });
        m.song ("Strum", "Slide Solo", { on (echo), set (amp, { { "volumeb", 5.8f } }) }, "Wah Solo", { on (wah), on (echo), set (amp, { { "volumeb", 5.8f } }) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, wah, "position"); m.macro (3, echo, "mix", 0, 50); m.pedal (wah, "position"); ALL;
    }
    {
        Make m (reg, kJimi, "Voodoo Child (Slight Return)", "Scratched wah, then the whole storm", 90, {}); m.tags (jimi (kLady, "voodoo child slight return 부두 차일드 부두차일드 wah 와우 fuzz 퍼즈 riff solo").c_str()); m.instrument();
        const auto wah = m.add (0, 0, "filter.wah-ring", { { "position", 5 } }); const auto fuzz = m.spare (0, 1, "fuzz.shale", { { "fuzz", 6 } }); const auto amp = m.add (0, 2, "amp.london-100", { { "volumeb", 5 }, { "treble", 6 }, { "middle", 7 }, { "bass", 4 } }); m.add (0, 3, "cab.weave-412h"); const auto room = m.add (0, 6, "reverb.stairwell", { { "decay", 1.4f }, { "mix", 12 } });
        m.song ("Scratched Wah", "Riff", { off (wah), on (fuzz) }, "Storm", { on (fuzz), set (room, { { "mix", 22 } }) }); m.macro (1, wah, "position"); m.macro (2, fuzz, "fuzz"); m.macro (3, amp, "volumeb", 2, 9); m.pedal (wah, "position"); ALL;
    }
    {
        Make m (reg, kJimi, "Burning of the Midnight Lamp", "A singing wah line over a bright amp", 76, {}); m.tags (jimi (kLady, "burning of the midnight lamp 버닝 오브 더 미드나이트 램프 wah 와우 lead harpsichord bright").c_str()); m.instrument();
        const auto wah = m.add (0, 0, "filter.wah-ring", { { "position", 6 } }); const auto amp = m.add (0, 1, "amp.london-100", { { "volumeb", 4.4f }, { "treble", 6.5f }, { "middle", 6.5f }, { "bass", 3 } }); m.add (0, 2, "cab.weave-412m"); const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 2.6f }, { "mix", 20 } });
        m.song ("Wah Line", "Chords", { off (wah), set (amp, { { "volumeb", 3.4f } }) }, "Higher", { set (amp, { { "volumeb", 5.8f } }), set (plate, { { "mix", 28 } }) }); m.macro (1, wah, "position"); m.macro (2, amp, "volumeb", 2, 9); m.macro (3, plate, "mix", 0, 45); m.pedal (wah, "position"); ALL;
    }
    {
        Make m (reg, kJimi, "Machine Gun (Jimi Hendrix)", "Vibe, fuzz and feedback, long and slow", 82, {}); m.tags (jimi (kGyps, "machine gun 머신건 uni-vibe 유니바이브 fuzz 퍼즈 octavia live fillmore slow").c_str()); m.instrument();
        const auto fuzz = m.spare (0, 0, "fuzz.shale", { { "fuzz", 7 } }); const auto up = m.spare (0, 1, "fuzz.merlin", { { "drive", 5 }, { "octave", 1 } }); const auto vibe = m.add (0, 2, "modulation.lamplight-vibe", { { "speed", 3 }, { "intensity", 8.5f } }); const auto amp = m.add (0, 3, "amp.london-100", { { "volumeb", 4.6f }, { "treble", 5.5f }, { "middle", 7 }, { "bass", 4 } }); m.add (0, 4, "cab.weave-412h"); const auto hall = m.add (0, 7, "reverb.mellow-hall", { { "time", 1.8f }, { "level", 20 } });
        m.song ("Vibe", "Long Solo", { on (fuzz) }, "Octave Above", { on (up), set (hall, { { "level", 30 } }) }); m.macro (1, vibe, "speed", 0, 8); m.macro (2, fuzz, "fuzz"); m.macro (3, amp, "volumeb", 2, 9); m.macro (4, hall, "level", 0, 45); m.pedal (vibe, "speed"); ALL;
    }
    {
        Make m (reg, kJimi, "Red House", "Slow blues, every note on the edge", 66, {}); m.tags (jimi (kExp, "red house 레드 하우스 slow blues 슬로우 블루스 edge lead").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.london-45", { { "volumeb", 4.4f }, { "treble", 6 }, { "middle", 6.5f }, { "bass", 3.5f } }); m.add (0, 2, "cab.weave-412m"); const auto room = m.add (0, 5, "reverb.stairwell", { { "decay", 1.4f }, { "mix", 13 } });
        m.song ("Answering", "Quiet", { set (amp, { { "volumeb", 3.2f } }) }, "Shouting", { set (amp, { { "volumeb", 6.4f } }), set (room, { { "mix", 18 } }) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, amp, "middle"); m.macro (3, room, "mix", 0, 40); ALL;
    }
}

void vaughan (const Registry& reg, std::vector<StarterRig>& all)
{
    // His one pedal in front of a loud clean Fender: more level than drive.
    const auto green = [] (Make& m, float drive, bool on_ = true) { return m.add (0, 0, "drive.tansy", { { "drive", drive }, { "tone", 4 } }, on_); };
    {
        Make m (reg, kStevie, "Pride and Joy", "Loud, wiry shuffle, the amp nearly clean", 125, {}); m.tags (stevie (kFlood, "pride and joy 프라이드 앤 조이 shuffle 셔플 tube screamer 튜브 스크리머 edge").c_str()); m.instrument();
        const auto g = green (m, 2.5f); const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 4.4f }, { "treble", 6.5f }, { "middle", 5 }, { "bass", 4 } }); m.add (0, 2, "cab.broad-410"); const auto s = m.add (0, 5, "reverb.combo-spring", { { "time", 1.8f }, { "level", 14 }, { "lowcut", 180 } });
        m.song ("Shuffle", "Pedal Off", { off (g) }, "Solo", { set (g, { { "drive", 4 } }), set (amp, { { "volume", 5 } }) }); m.macro (1, amp, "volume", 2, 9); m.macro (2, g, "drive"); m.macro (3, s, "level", 0, 40); ALL;
    }
    {
        Make m (reg, kStevie, "Texas Flood", "Slow blues with thick strings and bite", 60, {}); m.tags (stevie (kFlood, "texas flood 텍사스 플러드 slow blues 슬로우 블루스 lead tube screamer").c_str()); m.instrument();
        const auto g = green (m, 3); const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 4.8f }, { "treble", 6 }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 2, "cab.broad-410"); const auto s = m.add (0, 5, "reverb.combo-spring", { { "time", 2.2f }, { "level", 18 }, { "lowcut", 180 } });
        m.song ("Lead", "Under the Voice", { off (g), set (amp, { { "volume", 3.8f } }) }, "Peak", { set (g, { { "drive", 5 } }), set (amp, { { "volume", 5.6f } }) }); m.macro (1, amp, "volume", 2, 9); m.macro (2, g, "drive"); m.macro (3, s, "level", 0, 45); ALL;
    }
    {
        Make m (reg, kStevie, "Love Struck Baby", "Rock and roll rhythm with a snap", 184, {}); m.tags (stevie (kFlood, "love struck baby 러브 스트럭 베이비 fast rock and roll 로큰롤 rhythm").c_str()); m.instrument();
        const auto g = green (m, 2, false); const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 4.2f }, { "treble", 7 }, { "middle", 5 }, { "bass", 3.5f } }); m.add (0, 2, "cab.broad-410"); const auto s = m.add (0, 5, "reverb.combo-spring", { { "time", 1.4f }, { "level", 13 }, { "lowcut", 200 } });
        m.song ("Rhythm", "Pushed", { on (g) }, "Solo", { on (g), set (amp, { { "volume", 5.2f } }) }); m.macro (1, amp, "volume", 2, 9); m.macro (2, g, "drive"); m.macro (3, s, "level", 0, 40); ALL;
    }
    {
        Make m (reg, kStevie, "Lenny", "Clean bell chords that melt away", 66, {}); m.tags (stevie (kFlood, "lenny 레니 clean 클린 ballad 발라드 chords jazz soft vibrato").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.black-combo-85", { { "volume2", 2.6f }, { "treble2", 6 }, { "middle2", 5 }, { "bass2", 4.5f }, { "reverb", 3 } }); m.add (0, 2, "cab.stage-212k"); const auto turn = m.spare (0, 3, "modulation.rotary-drum", { { "speed", 0 }, { "mix", 60 } }); const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 2 }, { "mix", 9 } });
        m.song ("Bells", "Turning", { on (turn) }, "Lead", { set (amp, { { "volume2", 3.8f } }), set (plate, { { "mix", 16 } }) }); m.macro (1, amp, "volume2", 1.5f, 7); m.macro (2, amp, "reverb"); m.macro (3, plate, "mix", 0, 40); ALL;
    }
    {
        Make m (reg, kStevie, "Rude Mood", "Fast clean picking, dry and percussive", 264, {}); m.tags (stevie (kFlood, "rude mood 루드 무드 fast shuffle boogie clean 클린 picking").c_str()); m.instrument();
        const auto g = green (m, 1.5f, false); const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 3.8f }, { "treble", 7 }, { "middle", 4.5f }, { "bass", 3.5f } }); m.add (0, 2, "cab.broad-410"); const auto near = m.add (0, 5, "reverb.near-air", { { "mix", 12 } });
        m.song ("Picking", "Pushed", { on (g) }, "Chords", { set (amp, { { "volume", 4.8f } }) }); m.macro (1, amp, "volume", 2, 9); m.macro (2, amp, "treble"); m.macro (3, near, "mix", 0, 35); ALL;
    }
    {
        Make m (reg, kStevie, "Mary Had a Little Lamb", "Snappy funk blues, clean and loud", 118, {}); m.tags (stevie (kFlood, "mary had a little lamb 메리 해드 어 리틀 램 funk blues snappy clean").c_str()); m.instrument();
        const auto g = green (m, 2, false); const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 4 }, { "treble", 6.5f }, { "middle", 5.5f }, { "bass", 3.5f } }); m.add (0, 2, "cab.broad-410"); const auto s = m.add (0, 5, "reverb.combo-spring", { { "time", 1.4f }, { "level", 12 }, { "lowcut", 200 } });
        m.song ("Rhythm", "Answers", { on (g) }, "Solo", { on (g), set (g, { { "drive", 3.5f } }), set (amp, { { "volume", 5 } }) }); m.macro (1, amp, "volume", 2, 9); m.macro (2, g, "drive"); m.macro (3, s, "level", 0, 40); ALL;
    }
    {   // The turning drum was a cabinet of its own beside the amp.
        Make m (reg, kStevie, "Couldn't Stand the Weather", "Funk with a turning drum in the intro", 102, {}); m.tags (stevie (kWeather, "couldn't stand the weather 쿠든트 스탠드 더 웨더 funk 펑크 vibratone 바이브라톤 rotary dimension").c_str()); m.instrument();
        const auto g = green (m, 2.5f, false); const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 4.2f }, { "treble", 6.5f }, { "middle", 5 }, { "bass", 4 } }); const auto drum = m.add (0, 2, "modulation.rotary-drum", { { "speed", 1 }, { "mix", 75 } }); m.add (0, 3, "cab.broad-410"); const auto wide = m.spare (0, 5, "modulation.still-water-chorus"); const auto s = m.add (0, 6, "reverb.combo-spring", { { "time", 1.6f }, { "level", 13 }, { "lowcut", 200 } });
        m.song ("Turning Intro", "Funk", { off (drum) }, "Solo", { off (drum), on (g), on (wide), set (amp, { { "volume", 5 } }) }); m.macro (1, drum, "mix"); m.macro (2, amp, "volume", 2, 9); m.macro (3, s, "level", 0, 40); ALL;
    }
    {
        Make m (reg, kStevie, "Cold Shot", "Every chord swirls from a fast drum", 92, {}); m.tags (stevie (kWeather, "cold shot 콜드 샷 vibratone 바이브라톤 rotary 로터리 swirl shuffle").c_str()); m.instrument();
        const auto g = green (m, 2.5f, false); const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 4.2f }, { "treble", 6 }, { "middle", 5.5f }, { "bass", 4 } }); const auto drum = m.add (0, 2, "modulation.rotary-drum", { { "speed", 1 }, { "mix", 90 } }); m.add (0, 3, "cab.broad-410"); const auto s = m.add (0, 6, "reverb.combo-spring", { { "time", 1.6f }, { "level", 13 }, { "lowcut", 200 } });
        m.song ("Swirl", "Slower", { set (drum, { { "speed", 0 } }) }, "Solo", { on (g), set (amp, { { "volume", 5 } }) }); m.macro (1, drum, "mix"); m.macro (2, amp, "volume", 2, 9); m.macro (3, s, "level", 0, 40); m.foot (1, drum, "speed", 0, 1); ALL;
    }
    {
        Make m (reg, kStevie, "Tin Pan Alley", "Barely touched strings in a big quiet room", 50, {}); m.tags (stevie (kWeather, "tin pan alley roughest place in town 틴 팬 앨리 slow blues quiet clean 클린 dynamics").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 3.4f }, { "treble", 6 }, { "middle", 5 }, { "bass", 4 } }); m.add (0, 2, "cab.broad-410"); const auto room = m.add (0, 5, "reverb.stairwell", { { "decay", 2.2f }, { "mix", 20 } });
        m.song ("Whisper", "Nearer", { set (room, { { "mix", 12 } }) }, "Outburst", { set (amp, { { "volume", 5.4f } }) }); m.macro (1, amp, "volume", 2, 9); m.macro (2, room, "mix", 0, 45); m.macro (3, amp, "treble"); ALL;
    }
    {
        Make m (reg, kStevie, "Scuttle Buttin'", "A blur of notes, bright and driven", 158, {}); m.tags (stevie (kWeather, "scuttle buttin 스커틀 버틴 fast lick instrumental bright").c_str()); m.instrument();
        const auto g = green (m, 3.5f); const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 4.8f }, { "treble", 7 }, { "middle", 5.5f }, { "bass", 3.5f } }); m.add (0, 2, "cab.broad-410"); const auto s = m.add (0, 5, "reverb.combo-spring", { { "time", 1.4f }, { "level", 12 }, { "lowcut", 200 } });
        m.song ("Runs", "Chords", { off (g) }, "Last Run", { set (g, { { "drive", 5 } }) }); m.macro (1, g, "drive"); m.macro (2, amp, "volume", 2, 9); m.macro (3, s, "level", 0, 40); ALL;
    }
    {
        Make m (reg, kStevie, "Say What!", "Wah in the hand of a drummer", 116, {}); m.tags (stevie (kSoul, "say what 세이 왓 wah 와우 funk instrumental").c_str()); m.instrument();
        const auto wah = m.add (0, 0, "filter.wah-ring", { { "position", 5 } }); const auto fuzz = m.spare (0, 1, "fuzz.shale", { { "fuzz", 4 } }); const auto amp = m.add (0, 2, "amp.black-panel-40", { { "volume", 4.6f }, { "treble", 6 }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 3, "cab.broad-410"); const auto s = m.add (0, 6, "reverb.combo-spring", { { "time", 1.6f }, { "level", 14 }, { "lowcut", 200 } });
        m.song ("Wah Riff", "Chords", { off (wah) }, "Wilder", { on (fuzz) }); m.macro (1, wah, "position"); m.macro (2, amp, "volume", 2, 9); m.macro (3, s, "level", 0, 40); m.pedal (wah, "position"); ALL;
    }
    {
        Make m (reg, kStevie, "Life Without You", "Warm soul chords, a lead that begs", 78, {}); m.tags (stevie (kSoul, "life without you 라이프 위드아웃 유 soul 소울 ballad chords lead").c_str()); m.instrument();
        const auto g = green (m, 2.5f, false); const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 3.8f }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 2, "cab.broad-410"); const auto wide = m.spare (0, 4, "modulation.still-water-chorus"); const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 2 }, { "mix", 15 } });
        m.song ("Chords", "Wider", { on (wide) }, "Lead", { on (g), on (wide), set (amp, { { "volume", 5 } }) }); m.macro (1, amp, "volume", 2, 9); m.macro (2, g, "drive"); m.macro (3, plate, "mix", 0, 40); ALL;
    }
    {
        Make m (reg, kStevie, "Crossfire", "Tight groove, then a thick singing lead", 112, {}); m.tags (stevie (kStep, "crossfire 크로스파이어 groove 그루브 thick lead 1989").c_str()); m.instrument();
        const auto g = green (m, 3, false); const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 3.8f }, { "treble", 6 }, { "middle", 6.5f }, { "bass", 4 } }); m.add (0, 2, "cab.broad-410"); const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 1.6f }, { "mix", 12 } });
        m.song ("Groove", "Fills", { on (g) }, "Lead", { on (g), set (g, { { "drive", 5 } }), set (amp, { { "volumeb", 5 } }) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, g, "drive"); m.macro (3, plate, "mix", 0, 40); ALL;
    }
    {
        Make m (reg, kStevie, "Riviera Paradise", "Hushed jazz chords long after midnight", 72, {}); m.tags (stevie (kStep, "riviera paradise 리비에라 파라다이스 jazz 재즈 clean 클린 night quiet instrumental").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.black-combo-85", { { "volume2", 2.4f }, { "treble2", 4.5f }, { "middle2", 5.5f }, { "bass2", 4.5f }, { "reverb", 2.5f } }); m.add (0, 2, "cab.stage-212k"); const auto wide = m.spare (0, 4, "modulation.still-water-chorus"); const auto hall = m.add (0, 6, "reverb.motion-hall", { { "decay", 2.4f }, { "mix", 14 } });
        m.song ("Hushed", "Wider", { on (wide) }, "Lead", { set (amp, { { "volume2", 3.4f }, { "treble2", 5.5f } }), set (hall, { { "mix", 22 } }) }); m.macro (1, amp, "volume2", 1.5f, 6); m.macro (2, amp, "treble2"); m.macro (3, hall, "mix", 0, 45); ALL;
    }
}
#undef ALL
} // namespace hendrix_vaughan

void hendrixVaughanSongs (const mr::Registry& registry, std::vector<StarterRig>& all) { hendrix_vaughan::hendrix (registry, all); hendrix_vaughan::vaughan (registry, all); }
