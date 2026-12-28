// Presets after songs of the Canadian band Men I Trust, for the guitar, the bass and the keys. RigMaker.h explains how a rig is written.
//
// What is published was looked up on 2026-12-27 (Kit/evidence/36-men-i-trust.md): pictures and videos show a Jazzmaster and a
// Stratocaster, a Deluxe Reverb, a small Vox, a Carbon Copy, and BigSky, TimeLine and a bucket chorus of Strymon on all their boards; a
// Precision for the bass; a DX7, a DX21 and a Six-Trak. A published analysis of four songs of "Oncle Jazz" describes flat strings struck
// hard with a pick, pressed a lot, with much treble and a little plate; an organ of two dark squares, a gliding saw, a brassy FM lead, a
// saw with the slow wobble of a tape. Reviews say a few words of the later records. The rest is our own guess; so are the tempos.

#include "RigMaker.h"

void menITrustSongs (const mr::Registry&, std::vector<StarterRig>&);

namespace men_i_trust
{
using namespace rigs;
constexpr const char* kBand = "Men I Trust";
constexpr const char* const kJazz = "oncle jazz 2019 온클 재즈", * const kSingle = "single 2016 2017 싱글", * const kTour = "untourable album 2021", * const kHorse = "equus 2025 2022";
std::string words (const char* record, const char* more, const char* played = "guitar electric 기타 일렉") { return std::string (more) + " " + played + " men i trust 멘 아이 트러스트 맨 아이 트러스트 맨아이트러스트 emma jessy caron dragos dream pop 드림팝 indie 인디 canada montreal " + record; }
const char* const kLow = "bass 베이스 flatwound 플랫와운드"; const char* const kKeys = "keys 건반 신스 synth";

void guitars (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // Three hands in the chorus: the doubler puts them left and right.
        Make m (reg, kBand, "Tailwhip", "Soft clean strokes, layered in the chorus", 100, {});
        m.tags (words (kJazz, "tailwhip 테일윕 clean 클린 layers groove 그루브 chorus 코러스 soft").c_str());
        m.instrument();
        const auto amp = m.add (0, 1, "amp.pentode-15", { { "volume", 3.4f }, { "cut", 5 } });
        m.add (0, 2, "cab.chapel-112");
        const auto wide = m.add (0, 3, "modulation.paired-chorus", { { "mode", 1 }, { "mix", 38 } });
        const auto hands = m.spare (0, 4, "modulation.take-doubler", { { "voices", 1 }, { "slop", 38 }, { "wet", -4 } });
        const auto echo = m.spare (0, 5, "delay.nightbucket", { { "time", 300 }, { "regen", 22 }, { "mix", 16 }, { "noise", 0 } });
        const auto plate = m.add (0, 6, "reverb.weather-map", { { "machine", 2 }, { "decay", 2.8f }, { "mix", 18 }, { "tone", 4.5f } });
        m.song ("Verse", "Chorus Layers", { on (hands), set (plate, { { "mix", 24 } }) }, "Outro", { on (hands), on (echo), set (plate, { { "mix", 30 }, { "decay", 3.8f } }) });
        m.macro (1, plate, "mix", 0, 50); m.macro (2, wide, "mix", 0, 70); m.macro (3, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
    {   // The wah is no sweep here: it stands half open as a tone, and the foot may move it.
        Make m (reg, kBand, "Numb", "Hazy chords; a parked wah for the line on top", 86, {});
        m.tags (words (kJazz, "numb 넘 wah 와우 와와 parked layers swell haze lead 리드").c_str());
        m.instrument();
        const auto wah = m.spare (0, 0, "filter.wah-cube", { { "position", 4.2f }, { "mix", 85 } });
        const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 3.6f }, { "treble", 5 }, { "bass", 3.5f } });
        m.add (0, 2, "cab.delta-112k");
        const auto hands = m.spare (0, 4, "modulation.take-doubler", { { "voices", 1 }, { "slop", 30 }, { "wet", -2 }, { "dry", -3 } });
        const auto echo = m.add (0, 5, "delay.clock-tower", { { "machine", 11 }, { "time", 350 }, { "repeats", 2.6f }, { "mix", 14 }, { "filter", 5 } });
        const auto plate = m.add (0, 6, "reverb.weather-map", { { "machine", 2 }, { "decay", 3.4f }, { "mix", 24 }, { "tone", 4 } });
        m.song ("Chords", "Wah Line", { on (wah), set (echo, { { "mix", 20 } }) }, "Two Sides", { on (hands), set (plate, { { "mix", 30 } }) });
        m.macro (1, wah, "position"); m.macro (2, plate, "mix", 0, 55); m.macro (3, echo, "mix", 0, 45); m.macro (4, amp, "volume", 2, 7); m.pedal (wah, "position");
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Show Me How", "Slow, close chords with a faint sway", 78, {});
        m.tags (words (kJazz, "show me how 쇼 미 하우 clean 클린 chords 코드 slow close warm 따뜻 tremolo 트레몰로").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 3.2f } });
        const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 3.4f }, { "treble", 4.5f }, { "bass", 4 } });
        const auto sway = m.add (0, 2, "modulation.neon-tremolo", { { "speed", 3.2f }, { "intensity", 2.6f }, { "mix", 60 } });
        m.add (0, 3, "cab.delta-112k");
        const auto wide = m.spare (0, 4, "modulation.still-water-chorus");
        const auto room = m.add (0, 6, "reverb.weather-map", { { "machine", 0 }, { "decay", 3 }, { "mix", 20 }, { "tone", 4 } });
        m.song ("Close", "Refrain", { on (wide), set (room, { { "mix", 26 } }) }, "Last Light", { on (wide), set (room, { { "machine", 6 }, { "decay", 4.6f }, { "mix", 30 } }) });
        m.macro (1, room, "mix", 0, 55); m.macro (2, sway, "intensity", 0, 7); m.macro (3, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Lauren", "Dry funky strokes with a small bright room", 108, {});
        m.tags (words (kSingle, "lauren 로렌 funk 펑크 rhythm 리듬 dry strokes disco 디스코 bright").c_str());
        m.instrument();
        const auto even = m.add (0, 0, "dynamics.ota-blend", { { "blend", 55 } });
        const auto amp = m.add (0, 1, "amp.full-range-clean", {});
        m.add (0, 2, "cab.plain-212");
        const auto turn = m.spare (0, 3, "modulation.amber-phaser", { { "speed", 2.2f } });
        const auto hands = m.spare (0, 4, "modulation.take-doubler", { { "voices", 0 }, { "slop", 25 }, { "wet", -6 } });
        const auto room = m.add (0, 6, "reverb.near-air", { { "mix", 20 } });
        m.song ("Strokes", "Chorus", { on (hands), set (room, { { "mix", 26 } }) }, "Turning", { on (turn), on (hands) });
        m.macro (1, room, "mix", 0, 50); m.macro (2, even, "blend"); m.macro (3, turn, "speed", 0, 7); (void) amp;
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Humming Man", "Round clean line that hangs in a soft echo", 92, {});
        m.tags (words (kSingle, "humming man 허밍 맨 clean 클린 line echo 에코 delay 딜레이 mellow").c_str());
        m.instrument();
        const auto amp = m.add (0, 1, "amp.black-panel-12", { { "volume", 3.4f }, { "treble", 4.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.studio-112");
        const auto thick = m.spare (0, 3, "modulation.compact-chorus", { { "rate", 2 }, { "depth", 3.6f }, { "blend", 32 } });
        const auto echo = m.add (0, 5, "delay.nightbucket", { { "time", 410 }, { "regen", 30 }, { "mix", 20 }, { "noise", 0 } });
        const auto spring = m.add (0, 6, "reverb.weather-map", { { "machine", 3 }, { "decay", 3.4f }, { "mix", 20 }, { "dwell", 1 } });
        m.song ("Line", "Fuller", { on (thick) }, "Drifting", { on (thick), set (echo, { { "mix", 32 }, { "regen", 46 } }), set (spring, { { "machine", 6 }, { "mix", 28 }, { "decay", 5 } }) });
        m.macro (1, echo, "mix", 0, 45); m.macro (2, spring, "mix", 0, 50); m.macro (3, amp, "volume", 2, 7); m.macro (4, thick, "blend", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Seven", "Warm picked chords, wide and slow", 84, {});
        m.tags (words (kJazz, "seven 세븐 clean 클린 arpeggio 아르페지오 warm wide chorus 코러스").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.photo-sustain", {});
        const auto amp = m.add (0, 1, "amp.black-panel-85", { { "volume", 3.2f }, { "treble", 5 }, { "middle", 5 }, { "bass", 3.5f } });
        m.add (0, 2, "cab.stage-212k");
        const auto wide = m.add (0, 3, "modulation.still-water-chorus");
        const auto echo = m.spare (0, 5, "delay.ferric", {});
        const auto hall = m.add (0, 6, "reverb.weather-map", { { "machine", 1 }, { "decay", 3 }, { "mix", 20 }, { "tone", 4 } });
        m.song ("Picked", "Refrain", { set (hall, { { "mix", 26 } }) }, "Tape Behind", { on (echo), set (hall, { { "mix", 28 }, { "decay", 4.2f } }) });
        m.macro (1, hall, "mix", 0, 55); m.macro (2, amp, "volume", 2, 7); m.macro (3, wide, "mix");
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Say Can You Hear", "Light jangle under a high soft line", 112, {});
        m.tags (words (kJazz, "say can you hear 세이 캔 유 히어 jangle 쟁글 bright light strum 스트럼 upbeat").c_str());
        m.instrument();
        const auto lift = m.spare (0, 0, "drive.linen", { { "boost", 2 }, { "bright", 0 } });
        const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 3 }, { "treble", 4.5f }, { "bass", 3.5f }, { "cut", 4.5f } });
        m.add (0, 2, "cab.chapel-212");
        const auto echo = m.add (0, 5, "delay.clock-tower", { { "machine", 10 }, { "time", 268 }, { "repeats", 2.4f }, { "mix", 13 }, { "filter", 4 } });
        const auto plate = m.add (0, 6, "reverb.weather-map", { { "machine", 2 }, { "decay", 2.4f }, { "mix", 16 } });
        m.song ("Strum", "High Line", { on (lift), set (echo, { { "mix", 22 } }) }, "Fade", { set (plate, { { "machine", 6 }, { "mix", 30 }, { "decay", 4.6f } }) });
        m.macro (1, echo, "mix", 0, 45); m.macro (2, plate, "mix", 0, 50); m.macro (3, amp, "volume", 2, 7); m.macro (4, lift, "boost", 0, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "I Hope to Be Around", "Sleepy chords that wobble like an old tape", 74, {});
        m.tags (words (kJazz, "i hope to be around 아이 호프 투 비 어라운드 lofi lo-fi 로파이 tape 테이프 wobble slow sleepy").c_str());
        m.instrument();
        const auto amp = m.add (0, 1, "amp.pocket-tweed", { { "volume", 3.2f } });
        m.add (0, 2, "cab.tweed-112");
        const auto worn = m.add (0, 3, "texture.twin-decks", { { "saturation", 15 }, { "blend", 0 }, { "wobble", 28 } });
        const auto echo = m.spare (0, 5, "delay.nightbucket", { { "time", 520 }, { "regen", 34 }, { "mix", 20 }, { "noise", 0 } });
        const auto room = m.add (0, 6, "reverb.weather-map", { { "machine", 0 }, { "decay", 4 }, { "mix", 22 }, { "tone", 3.5f }, { "size", 1 } });
        m.song ("Half Asleep", "Closer", { set (worn, { { "wobble", 16 } }), set (room, { { "mix", 16 } }) }, "Far Tape", { on (echo), set (worn, { { "wobble", 48 } }), set (room, { { "mix", 32 } }) });
        m.macro (1, worn, "wobble", 0, 80); m.macro (2, room, "mix", 0, 50); m.macro (3, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Sugar", "Gentle clean picking in a pale cloud", 88, {});
        m.tags (words (kTour, "sugar 슈가 clean 클린 picking cloud 클라우드 airy reverb 리버브 dreamy").c_str());
        m.instrument();
        const auto amp = m.add (0, 1, "amp.glass-clean", {});
        m.add (0, 2, "cab.tuned-212");
        const auto wide = m.add (0, 3, "modulation.paired-chorus", { { "mode", 0 }, { "mix", 30 } });
        const auto echo = m.add (0, 5, "delay.clock-tower", { { "machine", 11 }, { "time", 340 }, { "repeats", 3 }, { "mix", 12 }, { "filter", 5 } });
        const auto cloud = m.add (0, 6, "reverb.weather-map", { { "machine", 6 }, { "decay", 3.6f }, { "mix", 22 }, { "tone", 5 } });
        m.song ("Picking", "Refrain", { set (cloud, { { "mix", 30 } }), set (wide, { { "mix", 44 } }) }, "Above It", { set (cloud, { { "machine", 8 }, { "mix", 24 }, { "decay", 5 }, { "amount", 3 } }) });
        m.macro (1, cloud, "mix", 0, 60); m.macro (2, echo, "mix", 0, 45); m.macro (3, wide, "mix", 0, 70); (void) amp;
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Organon", "Muted steps and a chord that opens late", 96, {});
        m.tags (words (kTour, "organon 오르가논 muted 뮤트 swell bloom clean 클린 jazz 재즈 mellow").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 3 } });
        const auto amp = m.add (0, 1, "amp.transistor-chorus-120", { { "volume", 2 }, { "treble", 4.5f }, { "bass", 5 }, { "chorus", 1 } });
        m.add (0, 2, "cab.solid-212");
        const auto echo = m.spare (0, 5, "delay.clock-tower", { { "machine", 6 }, { "time", 420 }, { "repeats", 3.4f }, { "mix", 34 }, { "rise", 0.7f } });
        const auto bloom = m.add (0, 6, "reverb.weather-map", { { "machine", 5 }, { "decay", 4 }, { "mix", 22 }, { "length", 5 } });
        m.song ("Steps", "Opens", { on (echo), set (bloom, { { "mix", 30 } }) }, "Long Bloom", { set (bloom, { { "mix", 42 }, { "decay", 6 }, { "length", 7 } }) });
        m.macro (1, bloom, "mix", 0, 60); m.macro (2, echo, "mix", 0, 60); m.macro (3, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Billie Toppy", "Guitar drowned in reverb over a dark beat", 128, {});
        m.tags (words (kHorse, "billie toppy 빌리 토피 dark wave 다크웨이브 80s reverb 리버브 chorus 코러스 post punk").c_str());
        m.instrument();
        const auto amp = m.add (0, 1, "amp.transistor-chorus-120", { { "volume", 2.2f }, { "treble", 6 }, { "bass", 3.5f }, { "chorus", 1 } });
        m.add (0, 2, "cab.solid-212");
        const auto wide = m.add (0, 3, "modulation.studio-chorus", {});
        const auto echo = m.add (0, 5, "delay.clock-tower", { { "machine", 0 }, { "time", 352 }, { "repeats", 3 }, { "mix", 16 }, { "filter", 4 } });
        const auto hall = m.add (0, 6, "reverb.weather-map", { { "machine", 1 }, { "decay", 4.6f }, { "mix", 40 }, { "tone", 5.5f }, { "size", 1 } });
        m.song ("Under Water", "Chimes", { set (amp, { { "treble", 7.5f } }), set (echo, { { "mix", 26 } }) }, "All Wash", { set (hall, { { "mix", 56 }, { "decay", 6 } }) });
        m.macro (1, hall, "mix", 0, 75); m.macro (2, echo, "mix", 0, 45); m.macro (3, wide, "effect");
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Ring of Past", "City lights: crisp verse, washed chorus", 118, {});
        m.tags (words (kHorse, "ring of past 링 오브 패스트 city pop 시티팝 funk 펑크 crisp reverb 리버브 chorus").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.ota-blend", { { "blend", 50 } });
        const auto amp = m.add (0, 1, "amp.even-clean", {});
        m.add (0, 2, "cab.studio-112");
        const auto wide = m.spare (0, 3, "modulation.studio-chorus", {});
        const auto echo = m.add (0, 5, "delay.clock-tower", { { "machine", 0 }, { "time", 254 }, { "repeats", 2 }, { "mix", 10 }, { "filter", 4 } });
        const auto wash = m.add (0, 6, "reverb.weather-map", { { "machine", 2 }, { "decay", 2.2f }, { "mix", 14 } });
        m.song ("Crisp", "Washed Chorus", { on (wide), set (wash, { { "machine", 1 }, { "decay", 4.4f }, { "mix", 38 } }) }, "High Line", { on (wide), set (echo, { { "mix", 26 }, { "repeats", 3.4f } }), set (wash, { { "mix", 26 } }) });
        m.macro (1, wash, "mix", 0, 60); m.macro (2, echo, "mix", 0, 45); m.macro (3, amp, "treble");
        all.push_back (m.done());
    }
    {   // The three parts a review names: strummed box, slide, and a solo with dirt.
        Make m (reg, kBand, "I Come With Mud", "Strummed box, then slide, then a dirty solo", 76, {});
        m.tags (words (kHorse, "i come with mud 아이 컴 위드 머드 acoustic 어쿠스틱 통기타 slide 슬라이드 fuzz 퍼즈 solo 솔로 folk 포크").c_str());
        m.instrument();
        const auto body = m.add (0, 0, "filter.acoustic-recast", { { "body", 55 }, { "level", 55 } });
        const auto fuzz = m.spare (0, 1, "fuzz.tuff", { { "sustain", 4 }, { "tone", 5 } });
        const auto amp = m.spare (0, 2, "amp.black-panel-22", { { "volume", 3.6f }, { "treble", 5 }, { "bass", 4 } });
        const auto cab = m.spare (0, 3, "cab.delta-112k");
        const auto echo = m.spare (0, 5, "delay.ferric", {});
        const auto room = m.add (0, 6, "reverb.weather-map", { { "machine", 0 }, { "decay", 2.6f }, { "mix", 16 } });
        m.song ("Box", "Slide", { off (body), on (amp), on (cab), on (echo), set (room, { { "machine", 3 }, { "mix", 26 } }) }, "Muddy Solo", { off (body), on (fuzz), on (amp), on (cab), on (echo), set (room, { { "machine", 2 }, { "mix", 20 } }) });
        m.macro (1, room, "mix", 0, 50); m.macro (2, fuzz, "sustain", 1, 9); m.macro (3, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Burrow", "Twang with a short slap behind it", 90, {});
        m.tags (words (kHorse, "burrow 버로우 twang 트왱 country 컨트리 slapback 슬랩백 telecaster 텔레캐스터 spring").c_str());
        m.instrument();
        const auto even = m.add (0, 0, "dynamics.ota-blend", { { "blend", 45 } });
        const auto amp = m.add (0, 1, "amp.black-panel-pro", { { "volume", 3.2f }, { "treble", 6 }, { "bass", 3.5f } });
        m.add (0, 2, "cab.cream-112");
        const auto slap = m.add (0, 5, "delay.clock-tower", { { "machine", 10 }, { "time", 118 }, { "repeats", 0.6f }, { "mix", 20 }, { "filter", 3 } });
        const auto spring = m.add (0, 6, "reverb.weather-map", { { "machine", 3 }, { "decay", 3 }, { "mix", 16 } });
        m.song ("Twang", "Bends", { set (spring, { { "mix", 26 } }) }, "Snap", { set (even, { { "blend", 70 } }), set (slap, { { "mix", 28 } }) });
        m.macro (1, slap, "mix", 0, 45); m.macro (2, spring, "mix", 0, 45); m.macro (3, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
}

void basses (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // Pressed hard in front of the amp, bright in the amp, and hardly any plate: a flat string that speaks like a guitar.
        Make m (reg, kBand, "Tailwhip Bass", "Flat strings, hard pick, pressed flat, bright", 100, {});
        m.tags (words (kJazz, "tailwhip 테일윕 funky 펑키 pick 피크 compressed bright", kLow).c_str());
        m.plays (Plays::bass, "pick"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.fet-limiter", { { "input", 5.5f }, { "attack", 3 }, { "release", 7 } });
        const auto amp = m.add (0, 1, "amp.flip-top-30", { { "volume", 3.8f }, { "bass", 4.5f }, { "treble", 7 } });
        m.add (0, 2, "cab.flip-b115");
        const auto plate = m.add (0, 4, "reverb.studio-plate", { { "decay", 1.2f }, { "mix", 7 }, { "lowcut", 260 } });
        m.song ("Verse", "Chorus", { set (amp, { { "treble", 8 } }), set (plate, { { "mix", 10 } }) }, "Dry and Close", { off (plate) });
        m.macro (1, hold, "input", 2, 8); m.macro (2, amp, "treble"); m.macro (3, plate, "mix", 0, 25);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Numb Bass", "Picked flats that sing high up the neck", 86, {});
        m.tags (words (kJazz, "numb 넘 pick 피크 melodic high compressed plate", kLow).c_str());
        m.plays (Plays::bass, "pick"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.fet-limiter", { { "input", 6 }, { "attack", 2.5f }, { "release", 6 } });
        const auto amp = m.add (0, 1, "amp.silver-panel-bass", { { "channel", 0 }, { "volume", 3.6f }, { "bass", 4 }, { "treble", 7 } });
        m.add (0, 2, "cab.flip-b115");
        const auto wide = m.spare (0, 3, "filter.bass-chorus");
        const auto plate = m.add (0, 4, "reverb.studio-plate", { { "decay", 1.6f }, { "mix", 9 }, { "lowcut", 240 } });
        m.song ("Verse", "High Line", { set (plate, { { "mix", 13 } }) }, "Doubled", { on (wide), set (plate, { { "mix", 13 } }) });
        m.macro (1, hold, "input", 2, 8); m.macro (2, amp, "treble"); m.macro (3, plate, "mix", 0, 30);
        all.push_back (m.done());
    }
    {   // The filter opens with the pick and closes again before the next note.
        Make m (reg, kBand, "Norton Commander Bass", "A filter that talks with every pluck", 104, {});
        m.tags (words (kJazz, "norton commander all we need 노턴 커맨더 envelope filter 엔벨로프 필터 auto wah 오토와우 funk 펑크", kLow).c_str());
        m.plays (Plays::bass, "pick finger"); m.instrument();
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 4 } });
        const auto talk = m.add (0, 1, "filter.env-follow", { { "frequency", 180 }, { "q", 3.4f }, { "sensitivity", 5.5f }, { "attack", 8 }, { "decay", 220 }, { "mix", 85 } });
        const auto amp = m.add (0, 2, "amp.flip-top-30", { { "volume", 3.8f }, { "bass", 5.5f }, { "treble", 5.5f } });
        m.add (0, 3, "cab.flip-b115");
        const auto air = m.add (0, 5, "reverb.near-air", { { "mix", 8 } });
        m.song ("Talk", "Wider Mouth", { set (talk, { { "sensitivity", 7.5f }, { "q", 4.5f } }) }, "Plain", { off (talk) });
        m.macro (1, talk, "sensitivity"); m.macro (2, talk, "q", 1, 8); m.macro (3, talk, "frequency", 60, 600); (void) amp; (void) air;
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Show Me How Bass", "Slow round notes that stay close", 78, {});
        m.tags (words (kJazz, "show me how 쇼 미 하우 round warm slow 따뜻 soft finger", kLow).c_str());
        m.plays (Plays::bass, "finger"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.opto-bass", { { "compress", 6 }, { "release", 5 } });
        const auto amp = m.add (0, 1, "amp.flip-top-30", { { "volume", 3.6f }, { "bass", 6 }, { "treble", 4 } });
        m.add (0, 2, "cab.flip-b115");
        const auto plate = m.spare (0, 4, "reverb.studio-plate", { { "decay", 1.4f }, { "mix", 9 }, { "lowcut", 260 } });
        m.song ("Close", "Refrain", { set (amp, { { "treble", 5.2f } }) }, "A Little Room", { on (plate) });
        m.macro (1, hold, "compress"); m.macro (2, amp, "treble"); m.macro (3, amp, "volume", 2, 6);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Lauren Bass", "Busy funk line, tight and even", 108, {});
        m.tags (words (kSingle, "lauren 로렌 funk 펑크 disco 디스코 tight even groove 그루브", kLow).c_str());
        m.plays (Plays::bass, "finger pick"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.fet-limiter", { { "input", 5.5f }, { "attack", 4 }, { "release", 7.5f } });
        const auto desk = m.add (0, 1, "amp.rock-solid-800", { { "volume", 3 }, { "bass", 5.5f }, { "lomid", 5.5f }, { "himid", 5.5f }, { "treble", 5 }, { "boost", 2 } });
        m.add (0, 2, "cab.flag-b410");
        const auto turn = m.spare (0, 3, "modulation.amber-phaser", { { "speed", 2 } });
        m.song ("Groove", "Lift", { set (desk, { { "himid", 7 } }) }, "Turning", { on (turn) });
        m.macro (1, hold, "input", 2, 8); m.macro (2, desk, "himid"); m.macro (3, desk, "bass");
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "You Deserve This Bass", "Precision in the middle of the room", 94, {});
        m.tags (words (kJazz, "you deserve this 유 디저브 디스 precision 프레시전 p bass live 라이브 round pick", kLow).c_str());
        m.plays (Plays::bass, "pick finger"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 }, { "release", 4 } });
        const auto amp = m.add (0, 1, "amp.stadium-classic", { { "gain", 3 }, { "drive", 2 }, { "bass", 5 }, { "middle", 5.5f }, { "treble", 5.5f } });
        m.add (0, 2, "cab.flag-b810");
        const auto air = m.add (0, 4, "reverb.near-air", { { "mix", 10 } });
        m.song ("Room", "Push", { set (amp, { { "gain", 4 } }) }, "Dry", { off (air) });
        m.macro (1, hold, "compress"); m.macro (2, amp, "gain", 1, 7); m.macro (3, amp, "treble");
        all.push_back (m.done());
    }
    {   // The bass is the first voice of this song: much middle, a wide chorus and a short cold room.
        Make m (reg, kBand, "Billie Toppy Bass", "A dark picked line in front of everything", 128, {});
        m.tags (words (kHorse, "billie toppy 빌리 토피 dark wave 다크웨이브 80s chorus 코러스 post punk pick 피크 lead", kLow).c_str());
        m.plays (Plays::bass, "pick"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.fet-limiter", { { "input", 6 }, { "attack", 3 }, { "release", 7 } });
        const auto amp = m.add (0, 1, "amp.rock-solid-800", { { "volume", 3.2f }, { "bass", 4.5f }, { "lomid", 5 }, { "himid", 7 }, { "treble", 6.5f }, { "boost", 3 } });
        m.add (0, 2, "cab.flag-b410");
        const auto wide = m.add (0, 3, "filter.bass-chorus");
        const auto cold = m.add (0, 4, "reverb.studio-plate", { { "decay", 1.3f }, { "mix", 9 }, { "lowcut", 300 } });
        m.song ("Run", "In Front", { set (amp, { { "himid", 8.5f } }) }, "Alone", { off (wide), set (cold, { { "mix", 16 } }) });
        m.macro (1, hold, "input", 2, 8); m.macro (2, amp, "himid"); m.macro (3, cold, "mix", 0, 30);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Ring of Past Bass", "Mean, springy line for a night drive", 118, {});
        m.tags (words (kHorse, "ring of past 링 오브 패스트 city pop 시티팝 funk 펑크 slap springy energetic", kLow).c_str());
        m.plays (Plays::bass, "finger slap"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.fet-limiter", { { "input", 5.5f }, { "attack", 4.5f }, { "release", 7 } });
        const auto snap = m.add (0, 1, "filter.eq-bass4", {});
        const auto amp = m.add (0, 2, "amp.touring-1200", {});
        m.add (0, 3, "cab.flag-b410");
        const auto talk = m.spare (0, 4, "filter.env-follow", { { "frequency", 260 }, { "q", 2.4f }, { "sensitivity", 4.5f }, { "mix", 60 } });
        m.song ("Drive", "Tighter", { set (hold, { { "input", 6.5f } }) }, "Squelch", { on (talk) });
        m.macro (1, hold, "input", 2, 8); m.macro (2, talk, "sensitivity"); m.macro (3, amp, "treble"); (void) snap;
        all.push_back (m.done());
    }
}

void keyboards (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // Two squares an octave apart with the lid nearly shut; for the chorus one saw that glides.
        Make m (reg, kBand, "Tailwhip Synth", "Keys: a dark organ, then a gliding lead", 100, { -5.1f, 9.8f, 0.4f });
        m.tags (words (kJazz, "chords organ tailwhip 테일윕 organ 오르간 lead 리드 glide 글라이드 saw square", kKeys).c_str());
        const auto dark = m.synth ("synth.five-voice", -1, { { "shape-a", 1 }, { "width-a", 50 }, { "shape-b", 2 }, { "width-b", 50 }, { "freq-b", 12 }, { "fine-b", 4 }, { "mix-a", 8 }, { "mix-b", 5 }, { "cutoff", 520 }, { "resonance", 1 }, { "env-amount", 1.2f }, { "filter-sustain", 8 }, { "amp-attack", 0.004f }, { "amp-sustain", 10 }, { "amp-release", 0.12f } });
        const auto wide = m.add (0, 1, "modulation.paired-chorus", { { "mode", 1 }, { "mix", 45 } });
        const auto echo = m.spare (0, 4, "delay.clear", { { "time", 300 }, { "feedback", 18 }, { "mix", 14 } });
        const auto room = m.add (0, 5, "reverb.studio-plate", { { "decay", 1.6f }, { "mix", 14 } });
        m.song ("Dark Organ", "Chorus Lead", { on (echo), set (dark, { { "shape-a", 0 }, { "mix-b", 0 }, { "cutoff", 3200 }, { "voices", 2 }, { "glide", 0.09f }, { "env-amount", 2 } }) }, "Organ Opens", { set (dark, { { "cutoff", 1200 } }), set (room, { { "mix", 22 } }) });
        m.macro (1, dark, "cutoff", 150, 8000); m.macro (2, wide, "mix"); m.macro (3, room, "mix", 0, 50); m.macro (4, dark, "glide", 0, 0.5f);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Numb Synth", "Keys: saw chords that open like brass", 86, { -0.5f, 0.4f, 1.1f });
        m.tags (words (kJazz, "pad numb 넘 pad 패드 brass 브라스 saw chords 코드 chorus 코러스", kKeys).c_str());
        const auto brass = m.synth ("synth.dco-six", 1, { { "saw", 1 }, { "pulse", 0 }, { "sub", 0.5f }, { "frequency", 520 }, { "resonance", 1 }, { "envelope", 4.2f }, { "attack", 0.09f }, { "decay", 1.3f }, { "sustain", 5 }, { "release", 0.4f }, { "chorus", 1 } });
        const auto echo = m.spare (0, 4, "delay.nightbucket", { { "time", 350 }, { "regen", 26 }, { "mix", 16 }, { "noise", 0 } });
        const auto plate = m.add (0, 5, "reverb.studio-plate", { { "decay", 2.2f }, { "mix", 16 } });
        m.song ("Chords", "Open", { set (brass, { { "envelope", 5.5f }, { "frequency", 700 } }) }, "Behind Glass", { on (echo), set (brass, { { "frequency", 340 }, { "envelope", 2.6f } }), set (plate, { { "mix", 28 } }) });
        m.macro (1, brass, "frequency", 150, 6000); m.macro (2, brass, "envelope"); m.macro (3, plate, "mix", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Numb Lead", "Keys: FM brass for the line, soft tines to end", 86, { 3.7f, 1.8f, 2.6f });
        m.tags (words (kJazz, "lead numb 넘 lead 리드 fm dx7 brass 브라스 electric piano 일렉피아노 tines", kKeys).c_str());
        const auto horn = m.synth ("synth.six-op", -3, { { "sound", 4 }, { "modulation", 88 }, { "attack", 1.1f }, { "velocity", 110 } });
        const auto wide = m.add (0, 1, "modulation.still-water-chorus");
        const auto echo = m.add (0, 4, "delay.clear", { { "time", 262 }, { "feedback", 16 }, { "mix", 12 } });
        const auto plate = m.add (0, 5, "reverb.studio-plate", { { "decay", 2 }, { "mix", 16 } });
        m.song ("Brass Line", "Softer Horn", { set (horn, { { "modulation", 60 }, { "attack", 1.8f } }) }, "Last Tines", { set (horn, { { "sound", 1 }, { "modulation", 70 }, { "attack", 1 } }), set (plate, { { "mix", 24 } }) });
        m.macro (1, horn, "modulation", 20, 160); m.macro (2, echo, "mix", 0, 40); m.macro (3, plate, "mix", 0, 50); (void) wide;
        all.push_back (m.done());
    }
    {   // A saw with the slow wobble of a tape: thin below, dull above, pressed, narrow, and wide only in its room.
        Make m (reg, kBand, "Norton Commander Synth", "Keys: a woozy saw on a tired tape", 104, { -0.3f, 1.1f, 0.5f });
        m.tags (words (kJazz, "lead norton commander all we need 노턴 커맨더 lofi 로파이 vibrato 비브라토 tape 테이프 woozy saw", kKeys).c_str());
        const auto saw = m.synth ("synth.dco-six", 1, { { "saw", 1 }, { "pulse", 0 }, { "sub", 0 }, { "high-pass", 2 }, { "frequency", 1900 }, { "resonance", 0.5f }, { "envelope", 1.5f }, { "dco-lfo", 0.7f }, { "lfo-rate", 1.1f }, { "attack", 0.03f }, { "sustain", 8 }, { "release", 0.35f }, { "chorus", 1 } });
        const auto press = m.add (0, 1, "dynamics.clean-comp", {});
        const auto worn = m.add (0, 2, "texture.twin-decks", { { "saturation", 30 }, { "blend", 0 }, { "wobble", 45 } });
        const auto echo = m.add (0, 4, "delay.dusk", { { "time", 288 }, { "intensity", 2.6f }, { "mix", 14 } });
        const auto room = m.add (0, 5, "reverb.warm-room", { { "time", 1.4f }, { "level", 20 } });
        m.song ("Woozy", "Straighter", { set (worn, { { "wobble", 18 } }), set (saw, { { "frequency", 3000 } }) }, "Nearly Gone", { set (worn, { { "wobble", 75 } }), set (saw, { { "frequency", 1200 } }), set (room, { { "level", 34 } }) });
        m.macro (1, worn, "wobble"); m.macro (2, saw, "frequency", 300, 8000); m.macro (3, saw, "dco-lfo", 0, 3); m.macro (4, room, "level", 0, 55); (void) press; (void) echo;
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Found Me Keys", "Keys: FM electric piano, close and round", 90, { 0.3f, 1.1f, 0.2f });
        m.tags (words (kJazz, "chords found me 파운드 미 electric piano 일렉피아노 ep dx7 fm chords 코드", kKeys).c_str());
        const auto tines = m.synth ("synth.six-op", -2, { { "sound", 1 }, { "modulation", 78 }, { "velocity", 105 } });
        const auto wide = m.add (0, 1, "modulation.paired-chorus", { { "mode", 1 }, { "mix", 40 } });
        const auto room = m.add (0, 5, "reverb.studio-plate", { { "decay", 1.6f }, { "mix", 14 } });
        m.song ("Close", "Brighter", { set (tines, { { "modulation", 105 } }) }, "Far Room", { set (tines, { { "modulation", 58 } }), set (room, { { "mix", 28 }, { "decay", 3 } }) });
        m.macro (1, tines, "modulation", 20, 150); m.macro (2, wide, "mix"); m.macro (3, room, "mix", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "All Night Keys", "Keys: glassy FM chords after midnight", 96, { -1, 0.3f, 0.5f });
        m.tags (words (kJazz, "chords all night 올 나잇 glass electric piano 일렉피아노 dx7 fm night 밤", kKeys).c_str());
        const auto glass = m.synth ("synth.six-op", -2, { { "sound", 2 }, { "modulation", 72 }, { "velocity", 95 }, { "release", 1.3f } });
        const auto wide = m.add (0, 1, "modulation.studio-chorus", {});
        const auto echo = m.spare (0, 4, "delay.clear", { { "time", 312 }, { "feedback", 24 }, { "mix", 16 } });
        const auto hall = m.add (0, 5, "reverb.motion-hall", { { "decay", 2 }, { "mix", 18 } });
        m.song ("Midnight", "Echoes", { on (echo) }, "Lights Out", { set (glass, { { "modulation", 48 }, { "release", 2 } }), set (hall, { { "mix", 32 }, { "decay", 3.6f } }) });
        m.macro (1, glass, "modulation", 20, 140); m.macro (2, hall, "mix", 0, 55); m.macro (3, wide, "effect");
        all.push_back (m.done());
    }
    {   // Recorded choir and strings under keys: the instrument their record names is a tape of such sounds.
        Make m (reg, kBand, "Pierre Keys", "Keys: worn choir and strings from old tape", 72, { -3.2f, 1.1f, 0.6f });
        m.tags (words (kJazz, "pad pierre 피에르 mellotron 멜로트론 tape choir 합창 strings 스트링 worn", kKeys).c_str());
        const auto tape = m.synth ("synth.sample-keys", -5, { { "sound", 0 }, { "converter", 1 }, { "rate", 20000 }, { "filter", 5200 }, { "attack", 30 }, { "damping", 180 }, { "keylevel", 30 } });
        const auto worn = m.add (0, 1, "texture.twin-decks", { { "saturation", 35 }, { "blend", 0 }, { "wobble", 40 } });
        const auto room = m.add (0, 5, "reverb.warm-room", { { "time", 1.8f }, { "level", 26 } });
        m.song ("Choir", "Bows", { set (tape, { { "sound", 8 }, { "attack", 45 } }) }, "Both Far", { set (room, { { "level", 44 }, { "time", 3 } }), set (worn, { { "wobble", 62 } }) });
        m.macro (1, worn, "wobble"); m.macro (2, tape, "filter", 800, 14000); m.macro (3, room, "level", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Billie Toppy Synth", "Keys: twinkling chimes over a cold pad", 128, { 1.9f, 0.1f, -0.2f });
        m.tags (words (kHorse, "bells billie toppy 빌리 토피 chime bell 벨 80s 80년대 dark wave 다크웨이브 twinkle", kKeys).c_str());
        const auto bell = m.synth ("synth.attack-and-air", -4, { { "sound", 1 }, { "velocity", 60 }, { "chorus", 1 }, { "reverb", 1 } });
        const auto echo = m.add (0, 4, "delay.clear", { { "time", 352 }, { "feedback", 26 }, { "mix", 18 }, { "width", 80 } });
        const auto hall = m.add (0, 5, "reverb.motion-hall", { { "decay", 3 }, { "mix", 22 } });
        m.song ("Twinkle", "Chorus Chimes", { set (bell, { { "cutoff", 8 } }), set (echo, { { "mix", 26 } }) }, "Cold Air", { set (bell, { { "cutoff", -8 } }), set (hall, { { "mix", 40 }, { "decay", 5 } }) });
        m.macro (1, bell, "cutoff", -20, 20); m.macro (2, echo, "mix", 0, 50); m.macro (3, hall, "mix", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Ring of Past Synth", "Keys: shimmering pad with a squelch in it", 118, { -0.7f, -1.1f, 0.5f });
        m.tags (words (kHorse, "pad ring of past 링 오브 패스트 city pop 시티팝 pad 패드 squelch shimmer", kKeys).c_str());
        const auto pad = m.synth ("synth.five-voice", -1, { { "cutoff", 1500 }, { "resonance", 2.5f }, { "env-amount", 2.2f }, { "shape-a", 0 }, { "shape-b", 0 }, { "fine-b", 10 }, { "mix-a", 7 }, { "mix-b", 7 }, { "amp-attack", 0.09f }, { "amp-sustain", 9 }, { "amp-release", 0.7f }, { "filter-decay", 1.2f } });
        const auto wide = m.add (0, 1, "modulation.still-water-chorus");
        const auto hall = m.add (0, 5, "reverb.motion-hall", { { "decay", 2.6f }, { "mix", 22 } });
        m.song ("Shimmer", "Squelch", { set (pad, { { "cutoff", 260 }, { "resonance", 6.5f }, { "env-amount", 7 }, { "filter-decay", 0.28f }, { "filter-sustain", 0.5f }, { "amp-attack", 0.003f }, { "amp-release", 0.15f } }), set (hall, { { "mix", 10 } }) }, "Wide", { set (pad, { { "cutoff", 2600 } }), set (hall, { { "mix", 36 } }) });
        m.macro (1, pad, "cutoff", 100, 9000); m.macro (2, pad, "resonance"); m.macro (3, hall, "mix", 0, 60); (void) wide;
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "The Landkeeper Keys", "Keys: bright electric piano with long strings", 82, { 3, -0.9f, -0.4f });
        m.tags (words (kHorse, "chords the landkeeper 랜드키퍼 electric piano 일렉피아노 suitcase bright strings 스트링 tremolo", kKeys).c_str());
        const auto tines = m.synth ("synth.six-op", -2, { { "sound", 1 }, { "modulation", 112 }, { "velocity", 120 } });
        const auto sway = m.add (0, 1, "modulation.studio-tremolo", {});
        const auto air = m.add (0, 5, "reverb.motion-hall", { { "decay", 2.2f }, { "mix", 16 } });
        m.song ("Tines", "Held Strings", { set (tines, { { "sound", 12 }, { "modulation", 80 } }), set (air, { { "mix", 30 } }) }, "Plain", { off (sway) });
        m.macro (1, tines, "modulation", 30, 170); m.macro (2, air, "mix", 0, 55); m.macro (3, sway, "depth");
        all.push_back (m.done());
    }
}
} // namespace men_i_trust

void menITrustSongs (const mr::Registry& registry, std::vector<StarterRig>& all)
{
    men_i_trust::guitars (registry, all); men_i_trust::basses (registry, all); men_i_trust::keyboards (registry, all);
}
