// Presets after songs of Arctic Monkeys and of the South Korean band Silica Gel. RigMaker.h explains how a rig is written.
//
// What is published was looked up on 2026-12-27 (Kit/evidence/37-heroes). Arctic Monkeys: fan-kept lists name a 12-string through a
// distortion for "Do I Wanna Know?", a Hiwatt combo and a Space Echo, a JC-120 for "Humbug", an AC15 and an analog delay for "The Car", a
// seventies Bassman for the bass; hardly anything is tied to one song. Silica Gel: a list of pedals (an Electric Mistress, a TimeLine, a
// Flint, a Harmonist, a silicon fuzz, a Prince of Tone, a GE-7) without songs or dials; nothing about how a song was recorded. So most of
// this is our own guess at the feel of each song, and so are the tempos.

#include "RigMaker.h"

void arcticSilicaSongs (const mr::Registry&, std::vector<StarterRig>&);

namespace arctic_silica
{
using namespace rigs;
constexpr const char* kArctic = "Arctic Monkeys"; constexpr const char* kSilica = "Silica Gel";
std::string arctic (const char* record, const char* more, const char* played = "guitar electric 기타 일렉") { return std::string (more) + " " + played + " arctic monkeys 악틱 몽키즈 악틱몽키스 alex turner 알렉스 터너 jamie cook sheffield indie rock 인디 록 " + record; }
std::string silica (const char* record, const char* more, const char* played = "guitar electric 기타 일렉") { return std::string (more) + " " + played + " silica gel 실리카겔 김춘추 김한주 최웅희 김건재 korea korean k-indie 한국 인디 psychedelic 사이키델릭 experimental " + record; }
const char* const kWhat = "whatever people say i am that's what i'm not 2006", * const kWorst = "favourite worst nightmare 2007", * const kHum = "humbug 2009", * const kSuck = "suck it and see 2011", * const kAm = "am 2013", * const kBase = "tranquility base hotel & casino 2018", * const kCar = "the car 2022";
const char* const kAndre = "power andre 99 2023", * const kBoy = "machine boy 2023", * const kEarly = "2016 2018 sio2", * const kLate = "single 싱글 2022 2024";
#define ALL all.push_back (m.done())

void monkeys (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, kArctic, "Dancefloor", "I Bet You Look Good: fast, sharp, sweaty", 206, {}); m.tags (arctic (kWhat, "i bet you look good on the dancefloor 댄스플로어 fast punk crunch 크런치 riff").c_str()); m.instrument();
        const auto dirt = m.add (0, 0, "drive.moss", { { "drive", 5 }, { "tone", 6 } }); const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 4.6f }, { "treble", 6.5f }, { "middle", 6.5f }, { "bass", 4 } }); m.add (0, 2, "cab.head-412"); const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 1 }, { "slop", 35 }, { "wet", -2 } }); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 8 } });
        m.song ("Riff", "Two Guitars", { on (two) }, "Verse Stabs", { off (dirt) }); m.macro (1, dirt, "drive"); m.macro (2, amp, "volumeb", 2, 9); m.macro (3, near, "mix", 0, 30); ALL;
    }
    {
        Make m (reg, kArctic, "When the Sun Goes Down", "A lone clean strum, then it kicks off", 84, {}); m.tags (arctic (kWhat, "when the sun goes down 웬 더 선 고즈 다운 clean 클린 quiet loud crunch").c_str()); m.instrument();
        const auto dirt = m.spare (0, 0, "drive.moss", { { "drive", 6 }, { "tone", 5.5f } }); const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 3.4f }, { "treble", 6 }, { "middle", 5.5f }, { "bass", 4 } }); m.add (0, 2, "cab.head-412"); const auto near = m.add (0, 6, "reverb.warm-room", { { "time", 0.8f }, { "level", 16 } });
        m.song ("Alone", "Kicks Off", { on (dirt), set (amp, { { "volumeb", 5 } }) }, "Last Strum", { set (near, { { "level", 30 } }) }); m.macro (1, dirt, "drive"); m.macro (2, amp, "volumeb", 2, 9); m.macro (3, near, "level", 0, 40); ALL;
    }
    {
        Make m (reg, kArctic, "Mardy Bum", "Bright skipping chords, hardly dirty", 112, {}); m.tags (arctic (kWhat, "mardy bum 마디 범 clean 클린 bright skank jangle").c_str()); m.instrument();
        const auto dirt = m.spare (0, 0, "drive.moss", { { "drive", 4 }, { "tone", 6 } }); const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 3.6f }, { "treble", 6.5f }, { "middle", 5 }, { "bass", 3.5f } }); m.add (0, 2, "cab.head-412"); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 12 } });
        m.song ("Skip", "Chorus", { on (dirt) }, "Lead", { on (dirt), set (amp, { { "volumeb", 5 } }) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, dirt, "drive"); m.macro (3, near, "mix", 0, 35); ALL;
    }
    {
        Make m (reg, kArctic, "A Certain Romance", "Thunder first, then a bittersweet clean", 190, {}); m.tags (arctic (kWhat, "a certain romance 어 서튼 로맨스 clean melody loud intro").c_str()); m.instrument();
        const auto dirt = m.spare (0, 0, "drive.moss", { { "drive", 6 }, { "tone", 6 } }); const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 3.6f }, { "treble", 6 }, { "middle", 5.5f }, { "bass", 4 } }); m.add (0, 2, "cab.head-412"); const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 0 }, { "slop", 35 }, { "wet", -3 } }); const auto near = m.add (0, 6, "reverb.warm-room", { { "time", 1 }, { "level", 18 } });
        m.song ("Clean Tune", "Thunder", { on (dirt), on (two), set (amp, { { "volumeb", 5 } }) }, "Last Solo", { on (dirt), set (near, { { "level", 28 } }) }); m.macro (1, dirt, "drive"); m.macro (2, amp, "volumeb", 2, 9); m.macro (3, near, "level", 0, 40); ALL;
    }
    {
        Make m (reg, kArctic, "Brianstorm", "Machine-gun tremolo picking, surf and steel", 165, {}); m.tags (arctic (kWorst, "brianstorm 브라이언스톰 surf 서프 tremolo picking fast distortion").c_str()); m.instrument();
        const auto dirt = m.add (0, 0, "drive.flint", { { "distortion", 3 }, { "filter", 3 } }); const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 4.2f }, { "treble", 6 }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 2, "cab.head-412"); const auto tank = m.add (0, 6, "reverb.drip-tank", { { "dwell", 45 }, { "mix", 14 } });
        m.song ("Storm", "Clean Surf", { off (dirt), set (tank, { { "mix", 26 } }) }, "Heavier", { set (dirt, { { "distortion", 5.5f } }) }); m.macro (1, dirt, "distortion"); m.macro (2, amp, "volumeb", 2, 9); m.macro (3, tank, "mix", 0, 45); ALL;
    }
    {
        Make m (reg, kArctic, "Fluorescent Adolescent", "Light ska strokes with a wink", 112, {}); m.tags (arctic (kWorst, "fluorescent adolescent 플루오레슨트 어돌레슨트 clean 클린 ska offbeat light").c_str()); m.instrument();
        const auto dirt = m.spare (0, 0, "drive.moss", { { "drive", 4 }, { "tone", 5.5f } }); const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 3.2f }, { "treble", 6 }, { "bass", 3.5f } }); m.add (0, 2, "cab.delta-112k"); const auto s = m.add (0, 6, "reverb.combo-spring", { { "time", 1.4f }, { "level", 14 }, { "lowcut", 200 } });
        m.song ("Strokes", "Chorus", { set (amp, { { "volume", 4.2f } }) }, "Fuller", { on (dirt) }); m.macro (1, amp, "volume", 2, 8); m.macro (2, dirt, "drive"); m.macro (3, s, "level", 0, 40); ALL;
    }
    {
        Make m (reg, kArctic, "505", "Two chords of patience, then a storm", 140, {}); m.tags (arctic (kWorst, "505 오공오 clean 클린 tremolo spaghetti western build quiet loud").c_str()); m.instrument();
        const auto dirt = m.spare (0, 0, "drive.flint", { { "distortion", 4 }, { "filter", 3.5f } }); const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 3.4f }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 4 } }); m.add (0, 2, "cab.head-412"); const auto echo = m.spare (0, 4, "delay.orbit", { { "time", 320 }, { "intensity", 3 }, { "mix", 20 } }); const auto tank = m.add (0, 6, "reverb.drip-tank", { { "dwell", 40 }, { "mix", 20 } });
        m.song ("Patience", "Lead", { on (echo), set (amp, { { "volumeb", 4.6f } }) }, "Storm", { on (dirt), on (echo) }); m.macro (1, dirt, "distortion"); m.macro (2, echo, "mix", 0, 50); m.macro (3, tank, "mix", 0, 50); ALL;
    }
    {
        Make m (reg, kArctic, "505 Organ", "Keys: the organ that holds the song", 140, { 3.1f, 1, -0.2f }); m.tags (arctic (kWorst, "chords 505 오공오 organ 오르간 dark hold", "keys 건반").c_str());
        const auto organ = m.synth ("synth.six-op", -5, { { "sound", 7 }, { "modulation", 70 }, { "velocity", 30 } }); const auto turn = m.add (0, 1, "modulation.rotary-tall", { { "speed", 0 }, { "drive", 2 } }); const auto tank = m.add (0, 5, "reverb.drip-tank", { { "dwell", 35 }, { "mix", 16 } });
        m.song ("Hold", "Turning", { set (turn, { { "speed", 1 } }) }, "Darker", { set (organ, { { "modulation", 45 } }), set (tank, { { "mix", 30 } }) }); m.macro (1, organ, "modulation", 20, 140); m.macro (2, turn, "drive"); m.macro (3, tank, "mix", 0, 50); ALL;
    }
    {
        Make m (reg, kArctic, "Crying Lightning", "Dark riff in a desert hall", 106, {}); m.tags (arctic (kHum, "crying lightning 크라잉 라이트닝 desert 사막 dark riff spring tremolo").c_str()); m.instrument();
        const auto dirt = m.spare (0, 0, "fuzz.marl", { { "sustain", 4.5f }, { "tone", 4.5f } }); const auto amp = m.add (0, 1, "amp.transistor-chorus-120", { { "volume", 2.2f }, { "treble", 5 }, { "bass", 5.5f }, { "chorus", 0 } }); m.add (0, 2, "cab.solid-212"); const auto echo = m.add (0, 4, "delay.orbit", { { "time", 280 }, { "intensity", 2.6f }, { "mix", 14 } }); const auto hall = m.add (0, 6, "reverb.stairwell", { { "decay", 2.2f }, { "mix", 20 } });
        m.song ("Riff", "Chorus", { on (dirt) }, "Desert Lead", { on (dirt), set (echo, { { "mix", 30 }, { "intensity", 4 } }) }); m.macro (1, dirt, "sustain"); m.macro (2, echo, "mix", 0, 50); m.macro (3, hall, "mix", 0, 50); (void) amp; ALL;
    }
    {
        Make m (reg, kArctic, "Cornerstone", "Gentle strum, a sighing clean lead", 118, {}); m.tags (arctic (kHum, "cornerstone 코너스톤 clean 클린 ballad 발라드 gentle slide").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 3 }, { "treble", 5.5f }, { "bass", 4 } }); m.add (0, 2, "cab.delta-112k"); const auto sway = m.spare (0, 3, "modulation.valve-bias-tremolo", { { "intensity", 4 } }); const auto echo = m.spare (0, 4, "delay.orbit", { { "time", 340 }, { "intensity", 2.8f }, { "mix", 20 } }); const auto s = m.add (0, 6, "reverb.combo-spring", { { "time", 2 }, { "level", 20 }, { "lowcut", 180 } });
        m.song ("Strum", "Swaying", { on (sway) }, "Sighing Lead", { on (echo), set (amp, { { "volume", 4.2f } }) }); m.macro (1, amp, "volume", 2, 8); m.macro (2, echo, "mix", 0, 50); m.macro (3, s, "level", 0, 45); ALL;
    }
    {
        Make m (reg, kArctic, "She's Thunderstorms", "Warm jangle, a lead like slow rain", 100, {}); m.tags (arctic (kSuck, "she's thunderstorms 썬더스톰스 jangle 쟁글 warm lead reverb").c_str()); m.instrument();
        const auto lift = m.spare (0, 0, "drive.moss", { { "drive", 4 }, { "tone", 5 } }); const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 2.8f }, { "treble", 5.5f }, { "bass", 4 }, { "cut", 4 } }); m.add (0, 2, "cab.chapel-212"); const auto echo = m.add (0, 4, "delay.orbit", { { "time", 310 }, { "intensity", 2.6f }, { "mix", 13 } }); const auto hall = m.add (0, 6, "reverb.mellow-hall", { { "time", 1.8f }, { "level", 20 } });
        m.song ("Jangle", "Slow Rain", { on (lift), set (echo, { { "mix", 24 } }) }, "Chorus", { on (lift), set (hall, { { "level", 28 } }) }); m.macro (1, amp, "volume", 2, 7); m.macro (2, echo, "mix", 0, 50); m.macro (3, hall, "level", 0, 45); ALL;
    }
    {
        Make m (reg, kArctic, "Don't Sit Down", "'Cause I've Moved Your Chair: slow menace", 82, {}); m.tags (arctic (kSuck, "don't sit down cause i've moved your chair 돈 싯 다운 fuzz 퍼즈 heavy slow riff").c_str()); m.instrument();
        const auto fuzz = m.add (0, 0, "fuzz.marl", { { "sustain", 5.5f }, { "tone", 4.5f } }); const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 3.8f }, { "treble", 5 }, { "middle", 6.5f }, { "bass", 5 } }); m.add (0, 2, "cab.head-412"); const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 1 }, { "slop", 35 }, { "wet", -2 } }); const auto room = m.add (0, 6, "reverb.stairwell", { { "decay", 1.4f }, { "mix", 12 } });
        m.song ("Menace", "Two Guitars", { on (two) }, "Verse", { off (fuzz) }); m.macro (1, fuzz, "sustain"); m.macro (2, fuzz, "tone"); m.macro (3, room, "mix", 0, 40); (void) amp; ALL;
    }
    {   // Twelve strings through a distortion, and hardly anything around them.
        Make m (reg, kArctic, "Do I Wanna Know?", "Twelve strings through dirt, slow swagger", 85, {}); m.tags (arctic (kAm, "do i wanna know 두 아이 워너 노우 twelve string 12현 riff 리프 slow swagger").c_str()); m.instrument();
        const auto twelve = m.add (0, 0, "pitch.twelve", { { "blend", 60 }, { "detune", 6 } }); const auto dirt = m.add (0, 1, "drive.flint", { { "distortion", 2.5f }, { "filter", 4 } }); const auto amp = m.add (0, 2, "amp.high-headroom-100", { { "volumeb", 3.4f }, { "treble", 5 }, { "middle", 6 }, { "bass", 5 } }); m.add (0, 3, "cab.head-412"); const auto two = m.spare (0, 5, "modulation.take-doubler", { { "voices", 1 }, { "slop", 30 }, { "wet", -2 } }); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 9 } });
        m.song ("Riff", "Wider", { on (two) }, "Six Strings", { off (twelve) }); m.macro (1, dirt, "distortion"); m.macro (2, twelve, "blend"); m.macro (3, near, "mix", 0, 35); (void) amp; ALL;
    }
    {
        Make m (reg, kArctic, "Do I Wanna Know? Bass", "Low, slow and nearly a synth", 85, {}); m.tags (arctic (kAm, "do i wanna know 두 아이 워너 노우 low heavy slow bassman", "bass 베이스").c_str()); m.plays (Plays::bass, "finger pick"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.opto-bass", { { "compress", 6 } }); const auto amp = m.add (0, 1, "amp.silver-panel-100", { { "volume", 3.4f }, { "bass", 6.5f }, { "treble", 4 } }); m.add (0, 2, "cab.dome-b215"); const auto dirt = m.spare (0, 3, "drive.pier", {});
        m.song ("Low", "Pushed", { set (amp, { { "volume", 4.6f } }) }, "Dirt", { on (dirt) }); m.macro (1, amp, "volume", 1.5f, 7); m.macro (2, amp, "bass"); m.macro (3, hold, "compress"); ALL;
    }
    {
        Make m (reg, kArctic, "R U Mine?", "A thick riff that struts", 97, {}); m.tags (arctic (kAm, "r u mine are you mine 알 유 마인 fuzz 퍼즈 riff 리프 heavy strut").c_str()); m.instrument();
        const auto fuzz = m.add (0, 0, "fuzz.marl", { { "sustain", 5 }, { "tone", 5.5f } }); const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 4 }, { "treble", 5.5f }, { "middle", 7 }, { "bass", 4.5f } }); m.add (0, 2, "cab.head-412"); const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 1 }, { "slop", 30 }, { "wet", -2 } }); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 9 } });
        m.song ("Strut", "Two Guitars", { on (two) }, "Verse", { off (fuzz) }); m.macro (1, fuzz, "sustain"); m.macro (2, fuzz, "tone"); m.macro (3, near, "mix", 0, 35); (void) amp; ALL;
    }
    {
        Make m (reg, kArctic, "Why'd You Only Call Me", "When You're High: dry funk after midnight", 92, {}); m.tags (arctic (kAm, "why'd you only call me when you're high 와이 유 온리 콜 미 r&b dry muted clean").c_str()); m.instrument();
        const auto flat = m.add (0, 0, "dynamics.ota-blend", { { "blend", 55 } }); const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 3 }, { "treble", 5 }, { "bass", 4.5f } }); m.add (0, 2, "cab.delta-112k"); const auto oct = m.spare (0, 3, "pitch.stair-sub", { { "oct1", 4 }, { "oct2", 0 }, { "direct", 8 } }); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 10 } });
        m.song ("Muted", "With an Octave", { on (oct) }, "Lead", { set (amp, { { "volume", 4.6f } }), set (near, { { "mix", 20 } }) }); m.macro (1, flat, "blend"); m.macro (2, amp, "volume", 2, 8); m.macro (3, near, "mix", 0, 35); ALL;
    }
    {
        Make m (reg, kArctic, "Snap Out of It", "Tidy stabs on the beat, a little grit", 130, {}); m.tags (arctic (kAm, "snap out of it 스냅 아웃 오브 잇 stabs piano groove pop").c_str()); m.instrument();
        const auto dirt = m.spare (0, 0, "drive.moss", { { "drive", 5 }, { "tone", 5 } }); const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 3.8f }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 2, "cab.head-412"); const auto near = m.add (0, 6, "reverb.warm-room", { { "time", 0.7f }, { "level", 16 } });
        m.song ("Stabs", "Chorus", { on (dirt) }, "Lead", { on (dirt), set (dirt, { { "drive", 7 } }) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, dirt, "drive"); m.macro (3, near, "level", 0, 40); ALL;
    }
    {
        Make m (reg, kArctic, "Four Out of Five", "Lounge glam: warbling, wet, a bit seedy", 94, {}); m.tags (arctic (kBase, "four out of five 포 아웃 오브 파이브 lounge glam vibrato 비브라토 magnatone").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.pentode-tweed-15", { { "volume", 3 } }); const auto wave = m.add (0, 2, "modulation.lamplight-vibe", { { "speed", 3.4f }, { "intensity", 4 }, { "mode", 1 } }); m.add (0, 3, "cab.ranch-112"); const auto dirt = m.spare (0, 0, "fuzz.clay", { { "fuzz", 5 } }); const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 2 }, { "mix", 18 } });
        m.song ("Lounge", "Straight", { off (wave) }, "Glam Lead", { on (dirt), set (plate, { { "mix", 26 } }) }); m.macro (1, wave, "speed", 0, 8); m.macro (2, dirt, "fuzz"); m.macro (3, plate, "mix", 0, 50); (void) amp; ALL;
    }
    {
        Make m (reg, kArctic, "Mirrorball Piano", "Keys: There'd Better Be a Mirrorball", 72, { -3.8f, 0.1f, 3.8f }); m.tags (arctic (kCar, "chords there'd better be a mirrorball 미러볼 piano 피아노 soul strings slow", "keys 건반").c_str());
        const auto piano = m.synth ("synth.attack-and-air", -4, { { "sound", 3 }, { "cutoff", -4 }, { "velocity", 65 }, { "chorus", 1 }, { "reverb", 1 } }); const auto room = m.add (0, 4, "reverb.studio-plate", { { "decay", 2 }, { "mix", 16 } }); const auto worn = m.spare (0, 1, "texture.twin-decks", { { "saturation", 20 }, { "blend", 0 }, { "wobble", 20 } });
        m.song ("Slow", "Brighter", { set (piano, { { "cutoff", 0 } }) }, "Old Film", { on (worn), set (room, { { "mix", 28 } }) }); m.macro (1, piano, "cutoff", -20, 20); m.macro (2, room, "mix", 0, 50); m.macro (3, worn, "wobble", 0, 60); ALL;
    }
    {
        Make m (reg, kArctic, "Body Paint", "Soft strings of chords, a glam outburst", 80, {}); m.tags (arctic (kCar, "body paint 바디 페인트 glam solo clean ac15 delay").c_str()); m.instrument();
        const auto fuzz = m.spare (0, 0, "fuzz.clay", { { "fuzz", 6 } }); const auto amp = m.add (0, 1, "amp.pentode-15", { { "volume", 3.2f }, { "cut", 5 } }); m.add (0, 2, "cab.chapel-112"); const auto echo = m.spare (0, 4, "delay.dusk", { { "time", 330 }, { "intensity", 3 }, { "mix", 20 } }); const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 2 }, { "mix", 16 } });
        m.song ("Soft", "Opening", { set (amp, { { "volume", 4.4f } }) }, "Outburst", { on (fuzz), on (echo) }); m.macro (1, amp, "volume", 2, 8); m.macro (2, fuzz, "fuzz"); m.macro (3, plate, "mix", 0, 45); ALL;
    }
}

void silicaGel (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, kSilica, "NO PAIN", "Wide open chords that lift a whole field", 118, {}); m.tags (silica (kBoy, "no pain 노 페인 노페인 anthem open chords crunch 크런치 wide").c_str()); m.instrument();
        const auto lift = m.add (0, 0, "drive.juniper", { { "drive", 4 }, { "tone", 5 }, { "mode", 1 } }); const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 2.8f }, { "treble", 5.5f }, { "bass", 4.5f }, { "cut", 4 } }); m.add (0, 2, "cab.chapel-212"); const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 1 }, { "slop", 35 }, { "wet", -2 } }); const auto hall = m.add (0, 6, "reverb.weather-map", { { "machine", 2 }, { "decay", 3.4f }, { "mix", 20 } });
        m.song ("Open Chords", "Whole Field", { on (two), set (lift, { { "drive", 6 } }) }, "Quiet Part", { off (lift), set (hall, { { "mix", 32 } }) }); m.macro (1, lift, "drive"); m.macro (2, hall, "mix", 0, 55); m.macro (3, amp, "volume", 2, 7); ALL;
    }
    {
        Make m (reg, kSilica, "Realize", "Fuzz and light: a slow burst of colour", 104, {}); m.tags (silica (kBoy, "realize 리얼라이즈 fuzz 퍼즈 burst flanger 플랜저 wide").c_str()); m.instrument();
        const auto fuzz = m.spare (0, 0, "fuzz.shale", { { "fuzz", 6 } }); const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 3.4f }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 4.5f } }); m.add (0, 2, "cab.head-412"); const auto jet = m.spare (0, 3, "modulation.battery-flanger", { { "rate", 2 }, { "range", 6 }, { "feedback", 4 } }); const auto echo = m.add (0, 4, "delay.clock-tower", { { "machine", 0 }, { "time", 432 }, { "repeats", 3 }, { "mix", 14 } }); const auto cloud = m.add (0, 6, "reverb.weather-map", { { "machine", 6 }, { "decay", 4.4f }, { "mix", 24 } });
        m.song ("Light", "Burst", { on (fuzz) }, "In Colour", { on (fuzz), on (jet), set (cloud, { { "mix", 34 } }) }); m.macro (1, fuzz, "fuzz"); m.macro (2, jet, "rate"); m.macro (3, cloud, "mix", 0, 60); (void) echo; (void) amp; ALL;
    }
    {
        Make m (reg, kSilica, "Kyo181", "Sharp riff chopped by a machine", 128, {}); m.tags (silica (kLate, "kyo181 쿄181 교181 riff 리프 chop tremolo machine tight").c_str()); m.instrument();
        const auto dirt = m.add (0, 0, "drive.juniper", { { "drive", 5.5f }, { "tone", 5.5f }, { "mode", 2 } }); const auto amp = m.add (0, 1, "amp.black-panel-85", { { "volume", 3.2f }, { "treble", 6 }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 2, "cab.stage-212k"); const auto chop = m.spare (0, 3, "modulation.square-tremolo", { { "note", k16 }, { "wave", 8 }, { "depth", 8 } }); const auto echo = m.spare (0, 4, "delay.clock-tower", { { "machine", 2 }, { "time", 350 }, { "repeats", 2.4f }, { "mix", 26 } }); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 12 } });
        m.song ("Riff", "Chopped", { on (chop) }, "Scattered", { on (chop), on (echo) }); m.macro (1, dirt, "drive"); m.macro (2, chop, "depth"); m.macro (3, near, "mix", 0, 35); (void) amp; ALL;
    }
    {
        Make m (reg, kSilica, "Desert Eagle", "Hot, heavy riff with a sour octave", 136, {}); m.tags (silica (kLate, "desert eagle 데저트 이글 heavy fuzz 퍼즈 octave 옥타브 riff").c_str()); m.instrument();
        const auto fuzz = m.add (0, 0, "fuzz.shale", { { "fuzz", 7 } }); const auto pair = m.spare (0, 1, "pitch.four-hands", { { "balance", 5 }, { "harmony", 5 } }); const auto amp = m.add (0, 2, "amp.high-headroom-100", { { "volumeb", 4 }, { "treble", 5.5f }, { "middle", 6.5f }, { "bass", 5 } }); m.add (0, 3, "cab.head-412"); const auto room = m.add (0, 6, "reverb.stairwell", { { "decay", 1.2f }, { "mix", 10 } });
        m.song ("Riff", "Octaves", { on (pair) }, "Clean Break", { off (fuzz), set (room, { { "mix", 22 } }) }); m.macro (1, fuzz, "fuzz"); m.macro (2, amp, "volumeb", 2, 8); m.macro (3, room, "mix", 0, 40); ALL;
    }
    {
        Make m (reg, kSilica, "Tik Tak Tok", "Tight funk ticks, then everything opens", 126, {}); m.tags (silica (kAndre, "tik tak tok 틱택톡 틱탁톡 funk 펑크 tight solo delay soyoon").c_str()); m.instrument();
        const auto flat = m.add (0, 0, "dynamics.ota-blend", { { "blend", 55 } }); const auto fuzz = m.spare (0, 1, "fuzz.shale", { { "fuzz", 6.5f } }); const auto amp = m.add (0, 2, "amp.black-panel-85", { { "volume", 3 }, { "treble", 6 }, { "middle", 5.5f }, { "bass", 3.5f } }); m.add (0, 3, "cab.stage-212k"); const auto echo = m.spare (0, 5, "delay.clock-tower", { { "machine", 0 }, { "time", 357 }, { "repeats", 3.4f }, { "mix", 22 } }); const auto near = m.add (0, 6, "reverb.weather-map", { { "machine", 0 }, { "decay", 2.4f }, { "mix", 14 } });
        m.song ("Ticks", "Opens", { on (echo), set (near, { { "machine", 1 }, { "mix", 26 } }) }, "Long Solo", { on (fuzz), on (echo), set (near, { { "machine", 1 }, { "mix", 26 } }) }); m.macro (1, flat, "blend"); m.macro (2, fuzz, "fuzz"); m.macro (3, near, "mix", 0, 50); (void) amp; ALL;
    }
    {
        Make m (reg, kSilica, "NEO SOUL", "Silky chords in liquid chrome", 92, {}); m.tags (silica (kLate, "neo soul 네오 소울 clean 클린 chords chorus 코러스 silky").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.transistor-chorus-120", { { "volume", 1.8f }, { "treble", 5 }, { "bass", 5 }, { "chorus", 1 } }); m.add (0, 2, "cab.solid-212"); const auto jet = m.add (0, 3, "modulation.battery-flanger", { { "rate", 1.5f }, { "range", 5 }, { "feedback", 2 }, { "blend", 35 } }); const auto echo = m.spare (0, 4, "delay.clock-tower", { { "machine", 11 }, { "time", 326 }, { "repeats", 3 }, { "mix", 18 } }); const auto hall = m.add (0, 6, "reverb.weather-map", { { "machine", 1 }, { "decay", 3 }, { "mix", 18 } });
        m.song ("Silk", "Chrome", { set (jet, { { "blend", 55 }, { "feedback", 4 } }) }, "Afterglow", { on (echo), set (hall, { { "mix", 32 }, { "decay", 4.4f } }) }); m.macro (1, jet, "blend"); m.macro (2, hall, "mix", 0, 55); m.macro (3, jet, "rate"); (void) amp; ALL;
    }
    {
        Make m (reg, kSilica, "Hibernation", "Slow frost: swells and a frozen shimmer", 74, {}); m.tags (silica (kLate, "hibernation 하이버네이션 겨울잠 swell shimmer 시머 ambient 앰비언트 slow").c_str()); m.instrument();
        const auto rise = m.spare (0, 0, "dynamics.auto-swell", {}); const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 3 }, { "treble", 5.5f }, { "bass", 4 } }); m.add (0, 2, "cab.delta-112k"); const auto echo = m.add (0, 4, "delay.clock-tower", { { "machine", 0 }, { "time", 540 }, { "repeats", 4 }, { "mix", 18 } }); const auto frost = m.add (0, 6, "reverb.weather-map", { { "machine", 8 }, { "decay", 6 }, { "mix", 30 }, { "amount", 4 } });
        m.song ("Frost", "Swells", { on (rise), set (frost, { { "mix", 46 } }) }, "Thaw", { set (frost, { { "machine", 1 }, { "mix", 26 } }), set (amp, { { "volume", 4.4f } }) }); m.macro (1, frost, "mix", 0, 70); m.macro (2, echo, "mix", 0, 50); m.macro (3, frost, "amount"); ALL;
    }
    {
        Make m (reg, kSilica, "Sister (Silica Gel)", "Early dream: tape echo over soft drive", 110, {}); m.tags (silica (kEarly, "sister 시스터 dream 드림팝 tape echo 테이프 에코 soft").c_str()); m.instrument();
        const auto lift = m.spare (0, 0, "drive.juniper", { { "drive", 4 }, { "tone", 5 }, { "mode", 0 } }); const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 2.6f }, { "treble", 5.5f }, { "bass", 4 }, { "cut", 4.5f } }); m.add (0, 2, "cab.chapel-212"); const auto echo = m.add (0, 4, "delay.clock-tower", { { "machine", 10 }, { "time", 410 }, { "repeats", 3.6f }, { "mix", 20 } }); const auto hall = m.add (0, 6, "reverb.mellow-hall", { { "time", 2.6f }, { "level", 24 } });
        m.song ("Dream", "Louder", { on (lift) }, "Drifting", { set (echo, { { "mix", 34 }, { "repeats", 5 } }), set (hall, { { "level", 36 } }) }); m.macro (1, echo, "mix", 0, 55); m.macro (2, hall, "level", 0, 55); m.macro (3, amp, "volume", 2, 6); ALL;
    }
    {
        Make m (reg, kSilica, "APEX", "Full speed, distorted, hardly any air", 160, {}); m.tags (silica (kAndre, "apex 에이펙스 fast heavy distortion 디스토션 rat").c_str()); m.instrument();
        const auto dirt = m.add (0, 0, "drive.flint", { { "distortion", 5 }, { "filter", 3.5f } }); const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 4 }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 5 } }); m.add (0, 2, "cab.head-412"); const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 1 }, { "slop", 30 }, { "wet", -2 } }); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 7 } });
        m.song ("Full Speed", "Wall", { on (two) }, "Stripped", { off (dirt) }); m.macro (1, dirt, "distortion"); m.macro (2, dirt, "filter"); m.macro (3, near, "mix", 0, 30); (void) amp; ALL;
    }
    {
        Make m (reg, kSilica, "Mercurial", "Quicksilver arpeggios that slide around", 118, {}); m.tags (silica (kBoy, "mercurial 머큐리얼 arpeggio 아르페지오 liquid flanger clean").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.glass-clean", {}); m.add (0, 2, "cab.tuned-212"); const auto jet = m.add (0, 3, "modulation.battery-flanger", { { "rate", 2.5f }, { "range", 7 }, { "feedback", 5 }, { "blend", 45 } }); const auto echo = m.add (0, 4, "delay.clock-tower", { { "machine", 1 }, { "time", 381 }, { "repeats", 3 }, { "mix", 20 } }); const auto hall = m.add (0, 6, "reverb.weather-map", { { "machine", 6 }, { "decay", 4 }, { "mix", 22 } });
        m.song ("Quicksilver", "Still", { off (jet) }, "Spilled", { set (jet, { { "feedback", 7 } }), set (echo, { { "mix", 34 } }) }); m.macro (1, jet, "rate"); m.macro (2, echo, "mix", 0, 55); m.macro (3, hall, "mix", 0, 60); (void) amp; ALL;
    }
    {
        Make m (reg, kSilica, "Ryudejakeiru", "Woozy fuzz that breathes in and out", 98, {}); m.tags (silica (kAndre, "ryudejakeiru 류데자케이루 woozy fuzz 퍼즈 swell psychedelic vibe").c_str()); m.instrument();
        const auto fuzz = m.add (0, 0, "fuzz.shale", { { "fuzz", 5.5f } }); const auto vibe = m.add (0, 1, "modulation.lamplight-vibe", { { "speed", 2.4f }, { "intensity", 6.5f } }); const auto amp = m.add (0, 2, "amp.high-headroom-100", { { "volumeb", 3.4f }, { "treble", 5 }, { "middle", 6 }, { "bass", 5 } }); m.add (0, 3, "cab.head-412"); const auto echo = m.add (0, 5, "delay.clock-tower", { { "machine", 10 }, { "time", 460 }, { "repeats", 4 }, { "mix", 20 } }); const auto hall = m.add (0, 6, "reverb.weather-map", { { "machine", 5 }, { "decay", 4 }, { "mix", 22 } });
        m.song ("Breathing", "Clean", { off (fuzz) }, "Dizzy", { set (vibe, { { "speed", 5 } }), set (echo, { { "mix", 36 } }) }); m.macro (1, fuzz, "fuzz"); m.macro (2, vibe, "speed", 0, 8); m.macro (3, hall, "mix", 0, 55); (void) amp; ALL;
    }
    {
        Make m (reg, kSilica, "BIG VOID", "A bright pulse at the edge of nothing", 132, {}); m.tags (silica (kLate, "big void 빅 보이드 빅보이드 pulse gate delay bright anthem").c_str()); m.instrument();
        const auto lift = m.spare (0, 0, "drive.juniper", { { "drive", 6 }, { "tone", 5.5f }, { "mode", 1 } }); const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 2.8f }, { "treble", 6 }, { "bass", 3.5f }, { "cut", 3.5f } }); m.add (0, 2, "cab.chapel-212"); const auto echo = m.add (0, 4, "delay.clock-tower", { { "machine", 0 }, { "time", 341 }, { "repeats", 3.6f }, { "mix", 26 } }); const auto hall = m.add (0, 6, "reverb.weather-map", { { "machine", 1 }, { "decay", 4 }, { "mix", 20 }, { "size", 1 } });
        m.song ("Pulse", "Anthem", { on (lift) }, "Void", { set (echo, { { "mix", 40 }, { "repeats", 5 } }), set (hall, { { "mix", 44 }, { "decay", 6 } }) }); m.macro (1, echo, "mix", 0, 55); m.macro (2, lift, "drive"); m.macro (3, hall, "mix", 0, 65); (void) amp; ALL;
    }
    {
        Make m (reg, kSilica, "NO PAIN Synth", "Keys: a bright lead that sings along", 118, { 3.5f, -2.5f, 1.6f }); m.tags (silica (kBoy, "lead no pain 노 페인 synth lead 신스 리드 bright saw", "keys 건반 신스").c_str());
        const auto saw = m.synth ("synth.five-voice", -1, { { "voices", 2 }, { "cutoff", 2400 }, { "resonance", 2 }, { "env-amount", 2 }, { "fine-b", 9 }, { "glide", 0.06f }, { "amp-attack", 0.01f }, { "amp-sustain", 9 }, { "amp-release", 0.25f } }); const auto echo = m.add (0, 3, "delay.clear", { { "time", 381 }, { "feedback", 28 }, { "mix", 18 } }); const auto hall = m.add (0, 4, "reverb.motion-hall", { { "decay", 2.6f }, { "mix", 18 } });
        m.song ("Lead", "Wide Pad", { set (saw, { { "voices", 0 }, { "glide", 0 }, { "cutoff", 1300 }, { "amp-attack", 0.12f }, { "amp-release", 0.9f } }), set (hall, { { "mix", 28 } }) }, "Brighter", { set (saw, { { "cutoff", 5200 } }) }); m.macro (1, saw, "cutoff", 200, 9000); m.macro (2, echo, "mix", 0, 50); m.macro (3, hall, "mix", 0, 55); ALL;
    }
    {
        Make m (reg, kSilica, "Tik Tak Tok Bass", "Springy line with a rubber top", 126, {}); m.tags (silica (kAndre, "tik tak tok 틱택톡 funk 펑크 springy groove", "bass 베이스").c_str()); m.plays (Plays::bass, "finger pick"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.fet-limiter", { { "input", 5.5f }, { "attack", 4 }, { "release", 7 } }); const auto amp = m.add (0, 1, "amp.stadium-300", { { "volume", 3 }, { "bass", 5.5f }, { "middle", 6 }, { "treble", 5.5f } }); m.add (0, 2, "cab.flag-b410"); const auto dirt = m.spare (0, 3, "drive.pier", {});
        m.song ("Spring", "Dirt", { on (dirt) }, "Round", { set (amp, { { "treble", 3.5f } }) }); m.macro (1, amp, "volume", 1.5f, 7); m.macro (2, hold, "input", 2, 8); m.macro (3, amp, "treble"); ALL;
    }
}
#undef ALL
} // namespace arctic_silica

void arcticSilicaSongs (const mr::Registry& registry, std::vector<StarterRig>& all) { arctic_silica::monkeys (registry, all); arctic_silica::silicaGel (registry, all); }
