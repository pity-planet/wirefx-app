// John Mayer beyond the first nine (SongRigs.cpp): the rest of Room for Squares, Continuum and Battle Studies, and songs of
// the other records. Mostly one hand and one amp on the edge; what changes is how far in front it stands and what it
// leaves behind it. "Acoustic pickup" in a line means a steel-string with a pickup of its own.
//
// Starting points, no claim of what was used. Tempo: see RadioheadSongs.cpp and Kit/evidence/31-presets.md.
#include "RigMaker.h"

void johnMayerSongs (const mr::Registry&, std::vector<StarterRig>&);

namespace mayer_songs
{
using namespace rigs;
const char* const g = "John Mayer";

std::string words (const char* first, const char* album, const char* own) { return std::string (first) + " john mayer johnmayer 존 메이어 존메이어 " + album + " " + own; }
const char* const kSquares = "room for squares 룸 포 스퀘어스 2001", * const kHeavier = "heavier things 헤비어 띵스 2003", * const kContinuum = "continuum 컨티뉴엄 2006", * const kBattle = "battle studies 배틀 스터디즈 2009", * const kBorn = "born and raised 본 앤 레이즈드 2012", * const kParadise = "paradise valley 파라다이스 밸리 2013", * const kSearch = "the search for everything 더 서치 포 에브리씽 2017", * const kSob = "sob rock 솝 록 2021";

void roomForSquares (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "My Stupid Mouth", "Tidy acoustic pop with an electric at its side", 89, { 0.8f, -1.5f, -0.6f });
        m.tags (words ("guitar 기타 acoustic electric 통기타 어쿠스틱", kSquares, "my stupid mouth 마이 스튜피드 마우스 pop 팝 clean 클린 strum two guitars tidy arpeggio").c_str());
        m.instrument (0, -0.3f);
        m.path (1, -3, 0.4f);
        const auto wood = m.add (0, 0, "filter.acoustic-recast", { { "body", 52 }, { "low", -4 }, { "high", 8 } });
        m.add (0, 1, "dynamics.clean-comp", { { "threshold", -22 }, { "ratio", 3 }, { "level", 3 } });
        const auto air = m.add (0, 6, "reverb.near-air", { { "size", 1 }, { "mix", 12 } });
        m.link (0, 0, 1);
        const auto side = m.add (1, 0, "utility.volume", { { "position", 50 } });
        m.add (1, 1, "amp.even-clean", { { "gain", 4 }, { "treble", 6 }, { "middle", 5 }, { "bass", 4 } });
        m.add (1, 2, "cab.stage-212k");
        const auto lilt = m.add (1, 4, "modulation.sweet-chorus", { { "rate", 0.7f }, { "depth", 28 }, { "effect", 50 } });
        m.add (1, 6, "reverb.near-air", { { "size", 1 }, { "mix", 16 } });
        m.song ("Acoustic", "Refrain", { set (side, { { "position", 100 } }), set (air, { { "mix", 18 } }) }, "Bridge", { set (side, { { "position", 100 } }), set (lilt, { { "depth", 60 }, { "effect", 80 } }), set (wood, { { "body", 30 } }), set (air, { { "mix", 26 }, { "size", 2 } }) });
        m.macro (1, side, "position"); m.macro (2, wood, "body"); m.macro (3, air, "mix", 0, 40); m.macro (4, lilt, "depth");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Your Body Is a Wonderland", "Warm plucks and soft double stops", 94, { -5.8f, -0.1f, 0.7f });
        m.tags (words ("guitar 기타 electric", kSquares, "your body is a wonderland 유어 바디 이즈 어 원더랜드 warm 따뜻한 clean 클린 pluck double stops slide pop 팝 love song").c_str());
        m.instrument();
        const auto pillow = m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 4.5f }, { "attack", 5 }, { "tone", 4.5f } });
        const auto amp = m.add (0, 1, "amp.black-panel-pro", { { "volume", 3.6f }, { "treble", 5 }, { "bass", 4.5f } });
        m.add (0, 2, "cab.delta-112k");
        const auto silk = m.add (0, 4, "modulation.tone-chorus", { { "rate", 2 }, { "depth", 3.5f }, { "tone", 4 }, { "mix", 26 } });
        const auto wet = m.add (0, 6, "reverb.bright-sheet", { { "time", 1.2f }, { "level", 18 }, { "tone", -10 } });
        const auto echo = m.spare (0, 5, "delay.longbucket", { { "time", 320 }, { "feedback", 2.5f }, { "blend", 2 }, { "mod", 2 } });
        m.song ("Plucks", "Refrain", { set (silk, { { "mix", 42 } }), set (amp, { { "volume", 4.2f } }) }, "Double Stops", { on (echo), set (pillow, { { "sustain", 6.5f } }), set (wet, { { "level", 28 } }) });
        m.macro (1, pillow, "sustain"); m.macro (2, silk, "mix"); m.macro (3, wet, "level", 0, 45); m.macro (4, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "City Love", "Late chords in lamp light, one slow swirl", 68, { -5.6f, 0.8f, 1.3f });
        m.tags (words ("guitar 기타 electric", kSquares, "city love 시티 러브 night 밤 r&b chords 코드 vibe 바이브 swirl slow 느린 clean 클린 romantic").c_str());
        m.instrument();
        const auto lamp = m.add (0, 0, "modulation.lamplight-vibe", { { "speed", 1.6f }, { "intensity", 5 }, { "mix", 46 } });
        const auto amp = m.add (0, 1, "amp.two-era-20", { { "channel", 0 }, { "volume", 4.2f }, { "treble", 5 }, { "bass", 5 } });
        m.add (0, 2, "cab.cream-112");
        const auto street = m.add (0, 5, "delay.amber", { { "time", 440 }, { "feedback", 22 }, { "mix", 16 }, { "highcut", 2800 } });
        const auto room = m.add (0, 6, "reverb.deep-room", { { "mode", 0 }, { "decay", 1.6f }, { "mix", 20 } });
        m.song ("Lamp Light", "Windows Down", { set (lamp, { { "speed", 3.4f } }), set (amp, { { "volume", 5 } }) }, "Late Fill", { off (lamp), set (amp, { { "volume", 5.6f } }), set (street, { { "mix", 28 }, { "feedback", 34 } }), set (room, { { "mix", 28 } }) });
        m.macro (1, lamp, "intensity"); m.macro (2, lamp, "speed"); m.macro (3, room, "mix", 0, 45); m.macro (4, street, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "83", "Bouncy comping with an early-eighties gloss", 122, { -9.6f, 1.7f, 6.5f });
        m.tags (words ("guitar 기타 electric", kSquares, "83 eighty three 에이티쓰리 bounce comping 컴핑 80s 80년대 gloss clean 클린 chorus 코러스 fun pop").c_str());
        m.instrument();
        const auto clip = m.add (0, 0, "dynamics.pedal-voices", { { "voice", 2 }, { "sustain", 55 }, { "attack", 60 } });
        const auto amp = m.add (0, 1, "amp.transistor-chorus-120", { { "volume", 1.8f }, { "treble", 6 }, { "middle", 4.5f }, { "bass", 4 }, { "chorus", 1 } });
        m.add (0, 2, "cab.solid-212");
        const auto gloss = m.add (0, 3, "modulation.paired-chorus", { { "mode", 1 }, { "mix", 44 } });
        const auto snap = m.add (0, 6, "reverb.shaped-tail", { { "decay", 0.35f }, { "shape", 0 }, { "mix", 18 } });
        const auto grin = m.spare (0, 4, "drive.hazel", { { "drive", 3 }, { "tone", 5 } });
        m.song ("Bounce", "Refrain", { set (gloss, { { "mode", 3 }, { "mix", 58 } }) }, "Grin", { on (grin), set (snap, { { "decay", 0.8f }, { "mix", 26 } }) });
        m.macro (1, clip, "sustain"); m.macro (2, gloss, "mix"); m.macro (3, snap, "mix", 0, 40); m.macro (4, grin, "drive"); m.macro (5, amp, "treble");
        all.push_back (m.done());
    }
    {   // The open strings do the work: the box is wide and both speakers have their own take of it.
        Make m (reg, g, "3x5", "Open-tuned acoustic, wide as a photograph", 97, { -6.8f, -0.2f, 1.9f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kSquares, "3x5 3 x 5 three by five 쓰리 바이 파이브 open tuning 오픈 튜닝 wide 넓은 strum shimmer clean no amp").c_str());
        m.instrument();
        const auto wood = m.add (0, 0, "filter.acoustic-shimmer", { { "mode", 1 }, { "body", 4 }, { "top", 6 }, { "shimmer", 5 } });
        m.add (0, 1, "dynamics.optical-leveler", { { "peakReduction", 3.2f } });
        const auto two = m.add (0, 3, "delay.doubler", { { "time1", 1 }, { "time", 22 }, { "wow1", 0 }, { "wow2", 15 }, { "sat1", 0 }, { "sat2", 5 } });
        const auto sky = m.spare (0, 4, "pitch.octave-halo", { { "lower", 0 }, { "upper", 25 }, { "unison", 45 } });
        const auto hall = m.add (0, 6, "reverb.open-hall", { { "time", 1.8f }, { "level", 20 }, { "lowcut", 200 } });
        m.song ("Photograph", "Panorama", { on (sky), set (hall, { { "level", 32 }, { "time", 2.6f } }) }, "Close-Up", { off (two), set (wood, { { "body", 6.5f }, { "shimmer", 2 } }), set (hall, { { "level", 10 } }) });
        m.macro (1, wood, "shimmer"); m.macro (2, two, "time", 5, 60); m.macro (3, hall, "level", 0, 50); m.macro (4, wood, "body");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Love Song for No One", "Acoustic pickup: fast, driving, in the pocket", 144, { -6, -0.7f, 0.7f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kSquares, "love song for no one 러브 송 포 노 원 piezo pickup 피에조 픽업 fast 빠른 strum 스트럼 percussive groove pop rock no amp").c_str());
        m.instrument();
        const auto wood = m.add (0, 0, "filter.acoustic-mic", { { "type", 3 }, { "bass", 4 }, { "middle", -10 }, { "middleFreq", 750 }, { "presence", 14 } });
        const auto pocket = m.add (0, 1, "dynamics.fet-limiter-stereo", { { "input", 5.5f }, { "attack", 3 }, { "release", 8 }, { "ratio", 0 } });
        const auto tube = m.spare (0, 2, "drive.beacon", { { "trim", 6.5f }, { "gain", 1 }, { "low-cut", 3 } });
        const auto room = m.add (0, 6, "reverb.motion-room", { { "decay", 0.5f }, { "mix", 13 } });
        m.song ("Pocket", "Pushed", { on (tube) }, "Breakdown", { set (wood, { { "bass", 22 }, { "presence", 0 } }), set (room, { { "mix", 26 }, { "decay", 1.1f } }) });
        m.macro (1, pocket, "input", 3, 8); m.macro (2, wood, "presence"); m.macro (3, room, "mix", 0, 40); m.macro (4, tube, "trim");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Back to You", "Round rolling line, a soft lead above", 102, { -1.8f, 0.1f, -1 });
        m.tags (words ("guitar 기타 electric", kSquares, "back to you 백 투 유 mellow 부드러운 line lead 리드 clean 클린 round chorus smooth pop").c_str());
        m.instrument();
        const auto round = m.add (0, 0, "filter.eq-tone3", { { "bass", 58 }, { "middle", 60 }, { "treble", 38 } });
        const auto amp = m.add (0, 1, "amp.wide-open-100", { { "gain", 4.2f }, { "treble", 4.5f }, { "middle", 6 }, { "bass", 5 }, { "rect", 0 } });
        m.add (0, 2, "cab.compact-112");
        const auto lead = m.spare (0, 3, "modulation.take-doubler", { { "voices", 0 }, { "wet", -4 }, { "slop", 20 } });
        const auto echo = m.add (0, 5, "delay.rack83", { { "time", 294 }, { "feedback", 20 }, { "mix", 14 }, { "moddepth", 25 } });
        const auto plate = m.add (0, 6, "reverb.motion-plate", { { "decay", 1.7f }, { "mix", 15 } });
        m.song ("Rolling", "Refrain", { set (round, { { "treble", 52 } }), set (plate, { { "mix", 22 } }) }, "Soft Lead", { on (lead), set (amp, { { "gain", 5.6f } }), set (echo, { { "mix", 26 }, { "feedback", 32 } }) });
        m.macro (1, amp, "gain", 2.5f, 7.5f); m.macro (2, round, "treble"); m.macro (3, echo, "mix", 0, 40); m.macro (4, plate, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Great Indoors", "Homesick arpeggio with a trembling edge", 110, { -8.8f, 2.2f, 2.5f });
        m.tags (words ("guitar 기타 electric", kSquares, "great indoors 그레이트 인도어스 arpeggio 아르페지오 tremolo 트레몰로 clean 클린 sad 슬픈 lonely slow bloom").c_str());
        m.instrument();
        const auto even = m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 4 }, { "attack", 3 } });
        const auto amp = m.add (0, 1, "amp.class-a-30", { { "volumeb", 3.8f }, { "treble", 5.5f }, { "bass", 4 }, { "cut", 3 } });
        m.add (0, 2, "cab.chapel-212");
        const auto edge = m.add (0, 3, "modulation.studio-tremolo", { { "rate", 4.4f }, { "depth", 34 }, { "wave", 0 }, { "mode", 1 } });
        const auto bloom = m.add (0, 6, "reverb.slow-bloom", { { "decay", 3.6f }, { "rise", 0 }, { "ducking", 30 }, { "mix", 26 } });
        m.song ("Homesick", "Refrain", { off (edge), set (amp, { { "volumeb", 5 } }), set (bloom, { { "mix", 20 } }) }, "Curtains", { set (edge, { { "depth", 65 }, { "rate", 3 } }), set (bloom, { { "rise", 2 }, { "mix", 48 }, { "decay", 7 } }) });
        m.macro (1, edge, "depth"); m.macro (2, bloom, "mix", 0, 60); m.macro (3, amp, "volumeb", 2.5f, 7); m.macro (4, even, "sustain");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Not Myself", "Hanging chords that climb into rock", 90, { -7.8f, -1.5f, -0.2f });
        m.tags (words ("guitar 기타 electric", kSquares, "not myself 낫 마이셀프 suspended chords 코드 build crunch 크런치 rock 록 dynamic ballad 발라드").c_str());
        m.instrument();
        const auto climb = m.spare (0, 0, "drive.ember", { { "drive", 4 }, { "tone", 5 }, { "peak", 1 } });
        const auto amp = m.add (0, 1, "amp.compact-british-25", { { "gain", 4 }, { "master", 4 }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 4.5f }, { "voice", 0 } });
        m.add (0, 2, "cab.birch-212");
        const auto hang = m.add (0, 4, "delay.preamprack", { { "time", 333 }, { "feedback", 34 }, { "mix", 26 }, { "right", 2 }, { "moddepth", 20 } });
        const auto hall = m.add (0, 6, "reverb.motion-hall", { { "decay", 2.4f }, { "mix", 18 } });
        m.song ("Hanging", "Climbing", { on (climb), set (hang, { { "mix", 18 } }) }, "At the Top", { on (climb, { { "drive", 6.5f } }), set (amp, { { "gain", 5.4f } }), set (hang, { { "mix", 22 } }), set (hall, { { "mix", 26 } }) });
        m.macro (1, climb, "drive"); m.macro (2, hang, "mix", 0, 50); m.macro (3, hall, "mix", 0, 45); m.macro (4, amp, "gain", 2.5f, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "St. Patrick's Day", "Fingerpicked electric in cold, clear air", 128, { -2.7f, 0, -0.8f });
        m.tags (words ("guitar 기타 electric", kSquares, "st. patrick's day st patricks day saint 세인트 패트릭스 데이 fingerpicking 핑거 winter 겨울 clean 클린 closing 마지막 곡 soft bells").c_str());
        m.instrument();
        const auto frost = m.add (0, 0, "filter.eq-twinshelf", { { "lowGain", -3 }, { "lowFreq", 220 }, { "highGain", 3 }, { "highFreq", 4200 } });
        const auto amp = m.add (0, 1, "amp.full-range-clean", { { "gain", 3.6f }, { "treble", 6 }, { "middle", 6 }, { "bass", 4.5f } });
        m.add (0, 2, "cab.tuned-212");
        const auto snow = m.add (0, 4, "delay.frost", { { "time", 468 }, { "feedback", 28 }, { "mix", 13 }, { "interval", 6 }, { "slice", 2 }, { "smear", 70 }, { "blend", 80 } });
        const auto air = m.add (0, 6, "reverb.sky-wash", { { "decay", 3.4f }, { "mix", 22 }, { "lowcut", 250 } });
        m.song ("Cold Air", "Together", { set (frost, { { "lowGain", 1 } }), set (snow, { { "mix", 6 } }) }, "Snow", { set (snow, { { "mix", 32 }, { "feedback", 45 } }), set (air, { { "mix", 40 }, { "decay", 7 } }) });
        m.macro (1, snow, "mix", 0, 45); m.macro (2, frost, "highGain", -8, 10); m.macro (3, air, "mix", 0, 55); m.macro (4, amp, "gain", 2, 7);
        all.push_back (m.done());
    }
}

void continuum (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "Waiting on the World to Change", "Soul chops from a small amp in a small room", 88.5, { -5.6f, 0.5f, 0 });
        m.tags (words ("guitar 기타 electric", kContinuum, "waiting on the world to change 웨이팅 온 더 월드 투 체인지 soul 소울 motown 모타운 chop off-beat clean 클린 rhythm groove r&b").c_str());
        m.instrument();
        const auto tight = m.add (0, 0, "dynamics.shunt-jfet", { { "sustain", 5 }, { "attack", 5 }, { "mix", 75 } });
        const auto amp = m.add (0, 1, "amp.black-panel-12", { { "volume", 4.4f }, { "treble", 6 }, { "bass", 4 } });
        m.add (0, 2, "cab.studio-110");
        const auto organ = m.spare (0, 3, "modulation.rotary-short", { { "speed", 0 }, { "drive", 3 }, { "mix", 55 } });
        const auto brick = m.add (0, 6, "reverb.echo-chamber", { { "decay", 0.7f }, { "mix", 16 }, { "tone", 6 } });
        m.song ("Chops", "Refrain", { on (organ), set (brick, { { "mix", 22 } }) }, "Fills", { set (amp, { { "volume", 5.8f } }), set (tight, { { "sustain", 7 } }), set (brick, { { "mix", 24 }, { "decay", 1.3f } }) });
        m.macro (1, amp, "volume", 2.5f, 7.5f); m.macro (2, tight, "mix"); m.macro (3, brick, "mix", 0, 40); m.macro (4, organ, "mix");
        all.push_back (m.done());
    }
    {   // The filter listens to the pick. Play softly and it stays shut.
        Make m (reg, g, "I Don't Trust Myself (With Loving You)", "Shaded night groove, a filter on the pick", 84, { -4.6f, 0.7f, 3.3f });
        m.tags (words ("guitar 기타 electric", kContinuum, "i don't trust myself with loving you i dont trust myself 아이 돈 트러스트 마이셀프 envelope filter 필터 wah 와우 r&b groove night d'angelo soul").c_str());
        m.instrument();
        const auto shade = m.add (0, 0, "filter.env-opto", { { "gain", 2.6f }, { "peak", 3.5f }, { "mode", 0 }, { "range", 0 }, { "mix", 70 } });
        const auto amp = m.add (0, 1, "amp.black-panel-85", { { "volume", 3.8f }, { "treble", 5 }, { "middle", 6 }, { "bass", 4.5f } });
        m.add (0, 2, "cab.lead-112");
        const auto smoke = m.spare (0, 3, "drive.willow", { { "gain", 5.5f }, { "tone", 4.5f }, { "voice", 6 } });
        const auto bucket = m.add (0, 5, "delay.nightbucket", { { "time", 357 }, { "regen", 20 }, { "mix", 14 } });
        const auto night = m.add (0, 6, "reverb.studio-plate", { { "decay", 2 }, { "mix", 16 }, { "tone", 4 } });
        m.song ("Shaded", "Open", { off (shade), set (night, { { "mix", 22 } }) }, "Smoky Lead", { on (smoke), set (shade, { { "gain", 1.6f }, { "mix", 45 } }), set (bucket, { { "mix", 26 }, { "regen", 34 } }) });
        m.macro (1, shade, "gain", 0, 7); m.macro (2, smoke, "gain"); m.macro (3, night, "mix", 0, 45); m.macro (4, bucket, "mix", 0, 40); m.macro (5, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "The Heart of Life", "Fingers on a plain clean guitar, no more", 88, { -6.8f, 0.9f, 0.1f });
        m.tags (words ("guitar 기타 electric", kContinuum, "the heart of life 더 하트 오브 라이프 fingerpicking 핑거스타일 clean 클린 plain simple 담백한 warm folk").c_str());
        m.instrument();
        const auto hand = m.add (0, 0, "dynamics.register-sustain", { { "sustain", 38 }, { "attack", 65 }, { "directMix", 45 } });
        const auto amp = m.add (0, 1, "amp.pentode-tweed-15", { { "volume", 3.4f }, { "tone", 6 } });
        m.add (0, 2, "cab.plain-112");
        const auto room = m.add (0, 6, "reverb.small-space", { { "wet", 2 }, { "decay", 0.7f }, { "damping", 4 } });
        const auto pair = m.spare (0, 4, "modulation.voices-chorus", { { "voices", 0 }, { "rate", 0.4f }, { "depth", 30 }, { "mix", 30 }, { "lowcut", 180 } });
        m.song ("Plain", "Together", { on (pair), set (room, { { "wet", 2.8f } }) }, "Slide", { set (amp, { { "volume", 4.6f } }), set (hand, { { "sustain", 65 } }), set (room, { { "wet", 3.6f }, { "decay", 1.4f } }) });
        m.macro (1, amp, "tone"); m.macro (2, hand, "sustain"); m.macro (3, room, "wet", 0, 6); m.macro (4, pair, "mix");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Vultures", "Muted trio groove, octaves, a dirty lead", 98, { -4.6f, -0.2f, -0.7f });
        m.tags (words ("guitar 기타 electric", kContinuum, "vultures 벌처스 trio funk 펑크 groove 그루브 muted 뮤트 octaves lead 리드 blues 블루스 drive").c_str());
        m.instrument();
        const auto dirt = m.spare (0, 0, "drive.tansy", { { "drive", 5 }, { "tone", 5 }, { "mode", 0 } });
        const auto amp = m.add (0, 1, "amp.smooth-lead-100", { { "volume", 4.4f }, { "voicing", 1 }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.cast-112");
        const auto grip = m.add (0, 3, "dynamics.bus-vca", { { "threshold", -10 }, { "ratio", 2 }, { "attack", 5 }, { "release", 0 }, { "makeup", 3 } });
        const auto slap = m.add (0, 5, "delay.slide", { { "time", 140 }, { "sustain", 1.4f }, { "mix", 16 } });
        const auto room = m.add (0, 6, "reverb.warm-room", { { "time", 0.6f }, { "level", 20 } });
        m.song ("Muted Groove", "Octaves", { set (slap, { { "mix", 26 } }), set (amp, { { "volume", 5.2f } }) }, "Dirty Lead", { on (dirt), set (amp, { { "volume", 5.4f }, { "middle", 7 } }), set (room, { { "level", 30 } }) });
        m.macro (1, dirt, "drive"); m.macro (2, amp, "volume", 2.5f, 8); m.macro (3, slap, "mix", 0, 40); m.macro (4, room, "level", 0, 45); m.macro (5, grip, "threshold", -15, 5);
        all.push_back (m.done());
    }
    {   // The thumb has to sound like a drum with a train on it: its own path below 160 Hz, squeezed on its own.
        Make m (reg, g, "Stop This Train", "Acoustic pickup: the thumb rolls like wheels", 90, { -7.7f, 0.2f, 0 });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kContinuum, "stop this train 스톱 디스 트레인 기차 piezo pickup 피에조 픽업 thumb slap 엄지 슬랩 fingerstyle 핑거스타일 percussive clean no amp folk").c_str());
        m.instrument();
        m.path (1, 0);
        const auto wood = m.add (0, 0, "filter.body-blend", { { "type", 2 }, { "resonance", 30 }, { "tone", 4 } });
        m.split (1, 0, 1, 160);
        const auto wheels = m.add (0, 1, "dynamics.vari-mu", { { "threshold", 6 }, { "output", 7 }, { "time", 0 } });
        const auto slap = m.add (1, 1, "filter.attack-enhancer", { { "sens", 72 }, { "low", 15 }, { "high", 48 }, { "highFreq", 2000 } });
        const auto silver = m.add (1, 2, "dynamics.optical-leveler", { { "peakReduction", 3 } });
        const auto rail = m.spare (1, 4, "delay.clear", { { "time", 333 }, { "feedback", 14 }, { "mix", 12 }, { "highcut", 5000 } });
        const auto air = m.add (1, 6, "reverb.near-air", { { "size", 1 }, { "mix", 14 } });
        m.song ("Wheels", "Singing", { set (slap, { { "high", 25 } }), set (air, { { "mix", 22 } }) }, "Long Way Home", { on (rail), set (wood, { { "resonance", 60 } }), set (air, { { "mix", 30 }, { "size", 2 } }) });
        m.macro (1, slap, "high"); m.macro (2, wheels, "threshold", 1, 9); m.macro (3, air, "mix", 0, 40); m.macro (4, wood, "resonance"); m.macro (5, silver, "peakReduction", 0, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Bold as Love", "Thumb-fretted clean chords, then phased fury", 126, { -4.8f, 0.3f, 2.5f });
        m.tags (words ("guitar 기타 electric", kContinuum, "bold as love 볼드 애즈 러브 jimi hendrix cover 지미 헨드릭스 커버 clean 클린 phaser 페이저 flanger fuzz 퍼즈 solo 솔로 blues rock").c_str());
        m.instrument();
        const auto fury = m.spare (0, 0, "fuzz.shale", { { "fuzz", 6.5f }, { "guitar", 8.5f }, { "mid", 2 } });
        const auto amp = m.add (0, 1, "amp.london-bass-100", { { "volumeb", 4.8f }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.weave-412m");
        const auto tape = m.spare (0, 4, "modulation.dynamic-flanger", { { "source", 0 }, { "rate", 0.3f }, { "depth", 85 }, { "recycle", 35 }, { "mix", 50 } });
        const auto hall = m.add (0, 6, "reverb.mellow-hall", { { "time", 1.8f }, { "level", 20 } });
        m.song ("Clean Chords", "Louder", { set (amp, { { "volumeb", 6.6f } }) }, "Fury", { on (fury), on (tape), set (hall, { { "level", 28 }, { "time", 2.6f } }) });
        m.macro (1, amp, "volumeb", 3, 8.5f); m.macro (2, fury, "fuzz"); m.macro (3, tape, "depth"); m.macro (4, hall, "level", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Dreaming with a Broken Heart", "Keys: ballad piano, the band behind a door", 68, { -1.7f, 0.3f, -1.1f });
        m.tags (words ("chords", kContinuum, "dreaming with a broken heart 드리밍 위드 어 브로큰 하트 piano 피아노 keys 건반 ballad 발라드 slow 느린 sad 슬픈 big").c_str());
        const auto piano = m.synth ("synth.attack-and-air", -4, { { "sound", 3 }, { "cutoff", 6 }, { "eq-high", 2 }, { "velocity", 85 }, { "tone-balance", 10 }, { "chorus", 1 }, { "reverb", 1 } });
        const auto desk = m.add (0, 1, "dynamics.fet-limiter", { { "input", 4.5f }, { "attack", 2 }, { "release", 7 }, { "mix", 60 } });
        const auto wide = m.add (0, 2, "utility.imager", { { "mode", 0 }, { "width", 140 }, { "method", 1 } });
        const auto plate = m.add (0, 6, "reverb.motion-plate", { { "decay", 1.8f }, { "mix", 14 }, { "lowcut", 160 } });
        m.song ("Alone", "Behind the Door", { set (piano, { { "cutoff", 14 } }), set (plate, { { "mix", 22 }, { "decay", 2.6f } }) }, "Just the Hands", { set (piano, { { "cutoff", -6 }, { "eq-high", -3 }, { "tone-balance", 22 } }), set (wide, { { "width", 80 } }), set (plate, { { "mix", 9 } }) });
        m.macro (1, piano, "cutoff", -30, 30); m.macro (2, desk, "input", 2, 8); m.macro (3, plate, "mix", 0, 45); m.macro (4, wide, "width", 40, 180);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "In Repair", "Swaying chords under a very long build", 72.5, { -12.4f, 0.6f, 8.2f });
        m.tags (words ("guitar 기타 electric", kContinuum, "in repair 인 리페어 sway vibe 바이브 build 빌드업 slow 느린 clean 클린 lead psychedelic soul organ long outro").c_str());
        m.instrument();
        const auto sway = m.add (0, 0, "modulation.swing-phaser", { { "speed", 0.7f }, { "feedback", 20 }, { "panspeed", 0.7f }, { "pandepth", 60 }, { "mix", 42 } });
        const auto amp = m.add (0, 1, "amp.velvet-low-gain", { { "gain", 4.2f }, { "treble", 5.5f }, { "middle", 5 }, { "bass", 5 } });
        m.add (0, 2, "cab.stage-212n");
        const auto lift = m.spare (0, 3, "drive.redwood", { { "gain", 4.5f }, { "tone", 5 } });
        const auto echo = m.add (0, 5, "delay.orbit", { { "time", 215 }, { "heads", 3 }, { "intensity", 3.4f }, { "mix", 22 } });
        const auto bloom = m.add (0, 7, "reverb.big-space", { { "decay", 3.4f }, { "mix", 18 } });
        m.song ("Swaying", "Building", { set (amp, { { "gain", 5.6f } }), set (echo, { { "mix", 30 } }) }, "Repaired", { on (lift), set (sway, { { "speed", 1.6f } }), set (echo, { { "intensity", 3.4f }, { "mix", 34 } }), set (bloom, { { "mix", 28 } }) });
        m.macro (1, sway, "speed", 0.1f, 4); m.macro (2, echo, "mix", 0, 45); m.macro (3, bloom, "mix", 0, 45); m.macro (4, lift, "gain"); m.macro (5, amp, "gain", 2.5f, 7.5f);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "I'm Gonna Find Another You", "Old soul blues: warm, short, a little hurt", 75, { -5, 0.5f, 3.1f });
        m.tags (words ("guitar 기타 electric", kContinuum, "i'm gonna find another you im gonna find another you 아임 고나 파인드 어나더 유 soul blues 소울 블루스 horns lead 리드 vintage breakup closing").c_str());
        m.instrument();
        const auto hurt = m.add (0, 0, "drive.linen", { { "boost", 4 }, { "bright", 0 } });
        const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 4.8f }, { "treble", 5.5f }, { "middle", 6.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.broad-410");
        const auto throb = m.spare (0, 3, "modulation.neon-tremolo", { { "speed", 4.6f }, { "intensity", 5 } });
        const auto tank = m.add (0, 6, "reverb.brown-tank", { { "dwell", 4 }, { "mixer", 2.4f }, { "decay", 2 } });
        m.song ("Short Phrases", "With the Horns", { set (amp, { { "volumeb", 6 } }) }, "Trembling End", { off (hurt), on (throb), set (amp, { { "volumeb", 4 } }), set (tank, { { "mixer", 4.6f } }) });
        m.macro (1, amp, "volumeb", 3, 8); m.macro (2, hurt, "boost"); m.macro (3, tank, "mixer", 0, 7); m.macro (4, throb, "intensity");
        all.push_back (m.done());
    }
}

void battleStudies (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "All We Ever Do Is Say Goodbye", "Late-sixties chords, a tear in the pitch", 65, { -10.5f, 0.3f, 2.9f });
        m.tags (words ("guitar 기타 electric", kBattle, "all we ever do is say goodbye 올 위 에버 두 이즈 세이 굿바이 60s 60년대 chords 코드 leslie vibrato 비브라토 lead slow 느린 pop").c_str());
        m.instrument();
        const auto tear = m.add (0, 0, "modulation.warp-vibe", { { "rate", 2.6f }, { "intensity", 38 }, { "warp", -0.2f }, { "mix", 60 } });
        const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 4.2f }, { "treble", 5.5f }, { "bass", 4.5f }, { "cut", 4 } });
        m.add (0, 2, "cab.chapel-112");
        const auto lead = m.spare (0, 3, "drive.fern", { { "drive", 4.5f } });
        const auto tape = m.add (0, 5, "delay.valveslide", { { "time", 160 }, { "repeats", 1.6f }, { "balance", 3 } });
        const auto room = m.add (0, 6, "reverb.sheet-metal", { { "mode", 0 }, { "decay", 1.8f }, { "mix", 14 } });
        m.song ("Chords", "Refrain", { set (tear, { { "intensity", 60 } }), set (amp, { { "volume", 5 } }) }, "Sliding Lead", { on (lead), off (tear), set (tape, { { "balance", 5 } }), set (room, { { "mix", 24 } }) });
        m.macro (1, tear, "intensity"); m.macro (2, amp, "volume", 2.5f, 7.5f); m.macro (3, room, "mix", 0, 40); m.macro (4, lead, "drive"); m.macro (5, tape, "balance", 0, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Half of My Heart", "Bass: steady round eighths that push the song", 115, { -6.8f, 0.6f, 3 });
        m.plays (Plays::bass, "finger");
        m.tags (words ("bass 베이스", kBattle, "half of my heart 하프 오브 마이 하트 bass guitar eighths 8비트 pop 팝 steady round pick finger 핑거 fleetwood drive song").c_str());
        m.instrument();
        const auto even = m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 4.6f }, { "emphasis", 2 } });
        const auto desk = m.add (0, 1, "drive.velvet", { { "bass", 4 }, { "treble", 3 }, { "volume", 6 } });
        const auto amp = m.add (0, 2, "amp.flip-top-30", { { "volume", 4 }, { "bass", 5 }, { "treble", 5 } });
        m.add (0, 3, "cab.flip-b115");
        const auto tone = m.add (0, 4, "filter.eq-bass6", { { "low", 1 }, { "b1", 1 }, { "b2", -2 }, { "b3", 2 }, { "high", -2 } });
        const auto room = m.add (0, 6, "reverb.motion-room", { { "decay", 0.4f }, { "mix", 7 }, { "lowcut", 220 } });
        m.song ("Eighths", "Refrain", { set (tone, { { "b3", 5 }, { "high", 1 } }), set (amp, { { "volume", 4.8f } }) }, "Half", { set (even, { { "peakReduction", 6 } }), set (desk, { { "treble", 1 } }), set (tone, { { "b3", -3 }, { "high", -6 } }), set (room, { { "mix", 16 } }) });
        m.macro (1, tone, "b3"); m.macro (2, even, "peakReduction", 1, 7); m.macro (3, amp, "volume", 2.5f, 7); m.macro (4, room, "mix", 0, 25);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Perfectly Lonely", "Dry, cheeky fills in the cracks of the beat", 92, { -5.8f, 0.1f, 3 });
        m.tags (words ("guitar 기타 electric", kBattle, "perfectly lonely 퍼펙틀리 론리 dry fills 필인 funk 펑크 double stops clean 클린 edge country blues groove").c_str());
        m.instrument();
        const auto cheek = m.add (0, 0, "drive.juniper", { { "mode", 0 }, { "drive", 4 }, { "tone", 5.5f } });
        const auto amp = m.add (0, 1, "amp.pentode-sixty-six", { { "volume", 4.4f }, { "treble", 5.5f }, { "bass", 4.5f } });
        m.add (0, 2, "cab.junior-112");
        const auto cracks = m.add (0, 4, "delay.dusk", { { "time", 118 }, { "intensity", 2 }, { "mix", 14 }, { "noise", 0 } });
        const auto closet = m.add (0, 6, "reverb.off-mic", { { "time", 0.4f }, { "level", 16 } });
        m.song ("Fills", "Refrain", { set (amp, { { "volume", 5.2f } }), set (closet, { { "level", 24 } }) }, "Bent Notes", { set (cheek, { { "mode", 1 }, { "drive", 5.5f } }), set (cracks, { { "mix", 26 }, { "intensity", 3.5f } }) });
        m.macro (1, cheek, "drive"); m.macro (2, amp, "volume", 2.5f, 7.5f); m.macro (3, cracks, "mix", 0, 40); m.macro (4, closet, "level", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Crossroads", "Stomping fuzz riff, a lead that quacks", 114, { -8, 0.9f, 3.6f });
        m.tags (words ("guitar 기타 electric", kBattle, "crossroads cross road 크로스로드 robert johnson cover 커버 fuzz 퍼즈 riff 리프 funk blues 블루스 envelope filter 필터 stomp").c_str());
        m.instrument();
        const auto stomp = m.add (0, 0, "fuzz.clay", { { "fuzz", 6 }, { "guitar", 9 }, { "low", -2 } });
        const auto quack = m.spare (0, 1, "filter.vowel-pluck", { { "start", 4 }, { "end", 0 }, { "speed", 130 }, { "mode", 1 }, { "mix", 75 } });
        const auto amp = m.add (0, 2, "amp.black-panel-40", { { "volume", 4.6f }, { "treble", 5.5f }, { "middle", 6.5f }, { "bass", 4 } });
        m.add (0, 3, "cab.tweed-410");
        const auto wall = m.add (0, 6, "reverb.motion-room", { { "decay", 0.5f }, { "mix", 12 } });
        m.song ("Stomp", "Cleaned Up", { set (stomp, { { "guitar", 6 } }), set (wall, { { "mix", 20 } }) }, "Quack", { on (quack), set (stomp, { { "fuzz", 7.5f } }), set (wall, { { "mix", 22 }, { "decay", 1 } }) });
        m.macro (1, stomp, "guitar"); m.macro (2, stomp, "fuzz"); m.macro (3, quack, "mix"); m.macro (4, wall, "mix", 0, 40); m.macro (5, amp, "middle");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "War of My Life", "Chiming pulse that grows to a stadium", 59, { -11.6f, -1.4f, 3.9f });
        m.tags (words ("guitar 기타 electric", kBattle, "war of my life 워 오브 마이 라이프 pulse chime 차임 dotted delay 딜레이 stadium 스타디움 epic build ambient u2").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.ota-blend", { { "blend", 70 }, { "speed", 2 } });
        const auto amp = m.add (0, 1, "amp.chime-open", { { "gain", 4.2f }, { "treble", 6 }, { "bass", 4 }, { "cut", 1.5f } });
        m.add (0, 2, "cab.mixed-212");
        const auto pulse = m.add (0, 4, "delay.tilt", { { "time", 381 }, { "feedback", 40 }, { "mix", 32 }, { "tone", 60 }, { "mode", 0 } });
        const auto crowd = m.add (0, 6, "reverb.halo", { { "decay", 4 }, { "mix", 22 }, { "intensity", 22 } });
        const auto roar = m.spare (0, 3, "drive.sequoia", { { "drive", 4 }, { "tone", 5 } });
        m.song ("Pulse", "Growing", { set (pulse, { { "mix", 42 } }), set (crowd, { { "mix", 36 }, { "intensity", 35 } }) }, "Stadium", { on (roar), set (pulse, { { "mix", 38 }, { "feedback", 50 } }), set (crowd, { { "mix", 40 }, { "decay", 7 } }) });
        m.macro (1, pulse, "mix", 0, 55); m.macro (2, crowd, "mix", 0, 55); m.macro (3, roar, "drive"); m.macro (4, amp, "gain", 2.5f, 7.5f);
        all.push_back (m.done());
    }
    {   // One long echo on each side of the note, neither of them in a hurry.
        Make m (reg, g, "Edge of Desire", "Slow picked chords, echoes left and right", 66, { -4.7f, -3.2f, -1.5f });
        m.tags (words ("guitar 기타 electric", kBattle, "edge of desire 엣지 오브 디자이어 slow 느린 picked 피킹 chords 코드 delay 딜레이 stereo ballad 발라드 clean 클린 longing build").c_str());
        m.instrument();
        const auto hold = m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 4 } });
        const auto amp = m.add (0, 1, "amp.glass-clean", { { "gain", 4.2f }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 4.5f } });
        m.add (0, 2, "cab.stage-212k");
        const auto sides = m.add (0, 4, "delay.volley", { { "time", 455 }, { "feedback", 36 }, { "mix", 22 }, { "voice", 1 }, { "spread", 100 }, { "filter", 35 } });
        const auto dusk = m.add (0, 6, "reverb.night-drift", { { "mode", 2 }, { "decay", 4 }, { "mix", 20 }, { "depth", 35 } });
        const auto want = m.spare (0, 3, "drive.dune", { { "drive", 4 }, { "spectrum", 5 } });
        m.song ("Picked", "Refrain", { set (amp, { { "gain", 5.4f } }), set (sides, { { "mix", 30 } }) }, "Wanting", { on (want), set (sides, { { "mix", 34 }, { "feedback", 46 } }), set (dusk, { { "mix", 32 }, { "decay", 6 } }) });
        m.macro (1, sides, "mix", 0, 50); m.macro (2, dusk, "mix", 0, 50); m.macro (3, want, "drive"); m.macro (4, hold, "peakReduction", 0, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Do You Know Me", "Hushed nylon, close as a secret", 80, { 0.4f, 0, 0.3f });
        m.tags (words ("guitar 기타 nylon acoustic 나일론 클래식 통기타 어쿠스틱", kBattle, "do you know me 두 유 노 미 hush quiet 조용한 fingerpicking 핑거 close 가까운 intimate soft no amp").c_str());
        m.instrument();
        const auto nylon = m.add (0, 0, "filter.guitar-recast", { { "type", 5 }, { "body", 72 }, { "low", -4 }, { "high", -30 } });
        const auto lips = m.add (0, 1, "filter.eq-param2", { { "lowMid", -3 }, { "lowMidFreq", 280 }, { "highMid", 4 }, { "highMidFreq", 2400 }, { "highCut", 7000 } });
        m.add (0, 2, "dynamics.vari-mu", { { "threshold", 4 }, { "output", 5 } });
        const auto secret = m.add (0, 6, "reverb.clear-eight", { { "mode", 1 }, { "mix", 13 }, { "depth", 30 }, { "tone", 45 } });
        const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 0 }, { "wet", -5 }, { "slop", 25 }, { "timing", 30 } });
        m.song ("Secret", "Two of Us", { on (two), set (secret, { { "mix", 18 } }) }, "Empty House", { set (secret, { { "mode", 2 }, { "mix", 36 }, { "depth", 60 } }) });
        m.macro (1, nylon, "high"); m.macro (2, lips, "highMid", -10, 12); m.macro (3, secret, "mix", 0, 45); m.macro (4, two, "wet", -30, 0);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Friends, Lovers or Nothing", "Gospel-blues chords, a lead that testifies", 67, { -2.1f, 0.1f, 0.8f });
        m.tags (words ("guitar 기타 electric", kBattle, "friends lovers or nothing 프렌즈 러버스 오어 나띵 gospel blues 가스펠 블루스 lead 리드 slow 느린 overdrive 오버드라이브 solo 솔로 closing 마지막 곡").c_str());
        m.instrument();
        const auto voice = m.spare (0, 0, "drive.birch", { { "gain", 5 }, { "bass", 6.5f }, { "treble", 5 }, { "clip", 0 } });
        const auto amp = m.add (0, 1, "amp.smooth-talker", { { "gain", 4.8f }, { "treble", 5 }, { "middle", 6.5f }, { "bass", 5 }, { "presence", 4.5f } });
        m.add (0, 2, "cab.map-412c");
        const auto church = m.add (0, 6, "reverb.stairwell", { { "decay", 2 }, { "mix", 18 }, { "tone", 5 } });
        const auto reply = m.spare (0, 5, "delay.longbucket", { { "time", 448 }, { "feedback", 3 }, { "blend", 2.4f }, { "mod", 1 } });
        m.song ("Chords", "Choir Joins", { set (amp, { { "gain", 5.8f } }), set (church, { { "mix", 26 } }) }, "Testify", { on (voice), on (reply), set (church, { { "mix", 24 }, { "decay", 3 } }) });
        m.macro (1, amp, "gain", 3, 8); m.macro (2, voice, "gain"); m.macro (3, church, "mix", 0, 45); m.macro (4, reply, "blend", 0, 6);
        all.push_back (m.done());
    }
}

void otherRecords (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "Daughters", "Acoustic pickup: slow waltz, soft and dry", 62.5, { -6.9f, 2.4f, -0.5f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kHeavier, "daughters 도터스 waltz 왈츠 6/8 piezo pickup 피에조 픽업 fingers 핑거 soft 부드러운 dry ballad 발라드 no amp").c_str());
        m.instrument();
        const auto wood = m.add (0, 0, "filter.acoustic-mic", { { "type", 1 }, { "bass", -2 }, { "middle", -6 }, { "middleFreq", 1500 }, { "treble", -8 }, { "presence", 6 } });
        const auto soft = m.add (0, 1, "dynamics.ota-blend", { { "blend", 60 }, { "speed", 1 } });
        const auto brush = m.add (0, 2, "filter.eq-tilt", { { "tilt", -1.5f }, { "center", 1000 } });
        const auto room = m.add (0, 6, "reverb.deep-room", { { "mode", 1 }, { "decay", 0.9f }, { "mix", 12 } });
        const auto lead = m.spare (0, 4, "modulation.mirror-chorus", { { "type", 0 }, { "rate", 0.5f }, { "depth", 35 }, { "mix", 35 } });
        m.song ("Waltz", "Refrain", { set (brush, { { "tilt", 1 } }), set (room, { { "mix", 18 } }) }, "Interlude", { on (lead), set (room, { { "mix", 28 }, { "decay", 1.8f } }) });
        m.macro (1, brush, "tilt"); m.macro (2, soft, "blend"); m.macro (3, room, "mix", 0, 40); m.macro (4, wood, "bass"); m.macro (5, lead, "mix");
        all.push_back (m.done());
    }
    {   // A row of filters steps through the chord in time; the hand only has to hold it. Rate: sixteenths at 117.
        Make m (reg, g, "Bigger Than My Body", "Held chords cut into a stuttering pattern", 117, { 0, -0.8f, -0.9f });
        m.tags (words ("guitar 기타 electric", kHeavier, "bigger than my body 비거 댄 마이 바디 filter 필터 pattern sequencer 시퀀서 stutter rhythm electronic riff 리프 pop rock").c_str());
        m.instrument();
        const auto cut = m.add (0, 0, "filter.resonator-bank", { { "rate", 7.8f }, { "pattern", 5 }, { "envelope", 3 }, { "mix", 80 }, { "drive", 3 } });
        const auto amp = m.add (0, 1, "amp.string-clear-crunch", { { "gain", 4.2f }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 4.5f } });
        m.add (0, 2, "cab.modern-412v");
        const auto wide = m.add (0, 4, "modulation.studio-chorus", { { "mode", 2 }, { "rate", 0.5f }, { "depth", 45 }, { "effect", 60 } });
        const auto hall = m.add (0, 6, "reverb.clear-eight", { { "mode", 2 }, { "mix", 18 }, { "depth", 50 } });
        m.song ("Stutter", "Wide Open", { off (cut), set (amp, { { "gain", 5.8f } }), set (hall, { { "mix", 24 } }) }, "Both", { set (cut, { { "mix", 50 }, { "pattern", 8 } }), set (amp, { { "gain", 6.4f } }), set (wide, { { "effect", 85 } }) });
        m.macro (1, cut, "mix"); m.macro (2, cut, "envelope"); m.macro (3, amp, "gain", 2.5f, 8); m.macro (4, hall, "mix", 0, 45); m.macro (5, wide, "effect");
        all.push_back (m.done());
    }
    {   // The steel is the same guitar without its pick, a fifth of the way up the hill behind.
        Make m (reg, g, "Queen of California", "Open-air acoustic, a steel far behind", 83, { -6.1f, -2.3f, -2.5f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kBorn, "queen of california 퀸 오브 캘리포니아 folk country 포크 컨트리 pedal steel 페달 스틸 70s laurel canyon strum fresh air").c_str());
        m.instrument();
        m.path (1, -6);
        const auto wood = m.add (0, 0, "filter.acoustic-recast", { { "body", 45 }, { "low", 2 }, { "high", 14 } });
        m.add (0, 1, "dynamics.shunt-jfet", { { "sustain", 3 }, { "attack", 5 }, { "mix", 60 } });
        const auto air = m.add (0, 6, "reverb.off-mic", { { "time", 0.6f }, { "level", 16 } });
        m.link (0, 0, 1);
        const auto steel = m.add (1, 0, "utility.volume", { { "position", 0 } });
        m.add (1, 1, "dynamics.slow-bow", { { "sens", 7 }, { "attack", 3 } });
        m.add (1, 2, "amp.black-panel-85", { { "volume", 4 }, { "treble", 6.5f }, { "middle", 4 }, { "bass", 3 } });
        m.add (1, 3, "cab.stage-212n");
        const auto bar = m.add (1, 4, "modulation.studio-vibrato", { { "rate", 5 }, { "depth", 24 }, { "rise", 0.8f }, { "colour", 0 } });
        const auto hill = m.add (1, 6, "reverb.combo-spring", { { "time", 3 }, { "level", 44 } });
        m.song ("Fresh Air", "Steel Behind", { set (steel, { { "position", 90 } }) }, "Riding Out", { set (steel, { { "position", 100 } }), set (hill, { { "level", 60 } }), set (air, { { "level", 24 } }), set (wood, { { "high", 22 } }) });
        m.macro (1, steel, "position"); m.macro (2, bar, "depth"); m.macro (3, air, "level", 0, 40); m.macro (4, wood, "high"); m.macro (5, hill, "level", 0, 70);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Paper Doll", "Two hushed clean guitars, talking low", 77, { -5.1f, -0.8f, 0.4f });
        m.tags (words ("guitar 기타 electric", kParadise, "paper doll 페이퍼 돌 hush clean 클린 two guitars interlocking soft 부드러운 fingers melodic lead phase").c_str());
        m.instrument (0, -0.4f);
        m.path (1, -1, 0.45f);
        const auto hush = m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 4 }, { "attack", 6 }, { "tone", 4 } });
        const auto amp = m.add (0, 1, "amp.modern-tweed-15", { { "volumeb", 3.6f }, { "tone", 4.5f } });
        m.add (0, 2, "cab.compact-112");
        const auto room = m.add (0, 6, "reverb.warm-room", { { "time", 0.8f }, { "level", 20 } });
        m.link (3, 0, 1);
        const auto other = m.add (1, 3, "utility.volume", { { "position", 55 } });
        const auto reply = m.add (1, 4, "delay.clear", { { "time", 195 }, { "feedback", 0 }, { "mix", 100 }, { "width", 0 }, { "highcut", 6000 } });
        const auto turn = m.add (1, 5, "modulation.amber-phaser", { { "speed", 1.2f }, { "mix", 30 } });
        m.add (1, 6, "reverb.warm-room", { { "time", 0.8f }, { "level", 24 } });
        m.song ("Talking Low", "Refrain", { set (other, { { "position", 100 } }), set (room, { { "level", 28 } }) }, "Fold by Fold", { set (other, { { "position", 100 } }), set (reply, { { "time", 390 } }), set (turn, { { "mix", 50 } }), set (amp, { { "volumeb", 4.6f } }) });
        m.macro (1, other, "position"); m.macro (2, reply, "time", 60, 700); m.macro (3, room, "level", 0, 45); m.macro (4, hush, "sustain"); m.macro (5, turn, "mix");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Moving On and Getting Over", "Dry, tight R&B fills, all thumb", 94, { -7.6f, -0.5f, 1.3f });
        m.tags (words ("guitar 기타 electric", kSearch, "moving on and getting over 무빙 온 앤 게팅 오버 r&b 알앤비 thumb 엄지 fills dry tight funk 펑크 clean 클린 octave").c_str());
        m.instrument();
        const auto pinch = m.add (0, 0, "dynamics.fet-limiter", { { "input", 6.5f }, { "attack", 5 }, { "release", 8 }, { "ratio", 1 } });
        const auto push = m.add (0, 1, "filter.eq-gyrator10", { { "b3", -3 }, { "b4", -2 }, { "b6", 3 }, { "b7", 2 }, { "b9", -3 } });
        const auto low = m.spare (0, 2, "pitch.mono-octave", { { "oct1", 45 }, { "tone", 1800 }, { "direct", 100 } });
        const auto amp = m.add (0, 3, "amp.full-range-clean", { { "gain", 4 }, { "treble", 5 }, { "middle", 7 }, { "bass", 4.5f } });
        m.add (0, 4, "cab.plain-110");
        const auto booth = m.add (0, 6, "reverb.near-air", { { "size", 0 }, { "mix", 7 } });
        m.song ("Thumb", "Refrain", { set (booth, { { "mix", 15 }, { "size", 1 } }), set (amp, { { "gain", 4.8f } }) }, "Low Octave", { on (low), set (push, { { "b9", 0 } }) });
        m.macro (1, pinch, "input", 3, 9); m.macro (2, push, "b6"); m.macro (3, booth, "mix", 0, 30); m.macro (4, low, "oct1"); m.macro (5, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "New Light", "Glossy chops, wide chorus, a singing lead", 124, { -9.2f, 0.3f, 1.1f });
        m.tags (words ("guitar 기타 electric", kSob, "new light 뉴 라이트 funk 펑크 disco 80s 80년대 chop 커팅 gloss chorus 코러스 lead 리드 pop 팝 dance").c_str());
        m.instrument();
        const auto shine = m.add (0, 0, "dynamics.ota-squash", { { "sustain", 5 }, { "attack", 6 }, { "tone", 2 } });
        const auto sing = m.spare (0, 1, "drive.amber", { { "gain", 6 }, { "treble", 5.5f }, { "level", 3 } });
        const auto amp = m.add (0, 2, "amp.wide-open-100", { { "gain", 3.8f }, { "treble", 6.5f }, { "middle", 4.5f }, { "bass", 4 }, { "rect", 1 } });
        m.add (0, 3, "cab.tuned-212");
        const auto gloss = m.add (0, 4, "modulation.three-line-chorus", { { "rate", 0.6f }, { "mix", 40 }, { "lfo", 0 } });
        const auto echo = m.spare (0, 5, "delay.courtesy", { { "time", 363 }, { "feedback", 30 }, { "mix", 26 }, { "ducking", 10 } });
        const auto gate = m.add (0, 6, "reverb.era-rack", { { "mode", 11 }, { "color", 1 }, { "decay", 1.4f }, { "mix", 15 } });
        m.song ("Chops", "Refrain", { set (gloss, { { "mix", 58 } }), set (gate, { { "mix", 22 } }) }, "Singing Lead", { on (sing), on (echo), off (gloss), set (amp, { { "gain", 5 }, { "middle", 6.5f } }) });
        m.macro (1, gloss, "mix"); m.macro (2, shine, "sustain"); m.macro (3, gate, "mix", 0, 40); m.macro (4, sing, "gain"); m.macro (5, echo, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Last Train Home", "Eighties rock: crisp muted runs, bright solo", 108, { -0.5f, -0.1f, 0.9f });
        m.tags (words ("guitar 기타 electric", kSob, "last train home 라스트 트레인 홈 기차 80s 80년대 rock 록 toto palm mute 뮤트 glossy lead solo 리드 솔로 digital delay").c_str());
        m.instrument();
        const auto crisp = m.add (0, 0, "drive.agate", { { "dist", 2.5f }, { "tone", 5 }, { "mode", 1 } });
        const auto amp = m.add (0, 1, "amp.cascade-two", { { "channel", 0 }, { "volume", 5 }, { "treble", 6.5f }, { "middle", 5 }, { "bass", 2.5f }, { "master", 4 } });
        m.add (0, 2, "cab.coast-112");
        const auto dual = m.add (0, 4, "modulation.studio-chorus", { { "mode", 3 }, { "rate", 0.6f }, { "depth", 36 }, { "rate2", 0.9f }, { "depth2", 30 }, { "effect", 65 }, { "effect2", 65 } });
        const auto rack = m.add (0, 5, "delay.rack83", { { "time", 417 }, { "feedback", 26 }, { "mix", 14 }, { "moddepth", 12 } });
        const auto big = m.add (0, 6, "reverb.tomorrow-hall", { { "mode", 2 }, { "decay", 2 }, { "echomode", 0 }, { "mix", 18 } });
        m.song ("Muted Runs", "Refrain", { set (crisp, { { "dist", 4 } }), set (dual, { { "effect", 85 }, { "effect2", 85 } }) }, "Bright Solo", { set (crisp, { { "dist", 6.5f } }), set (amp, { { "middle", 7 } }), set (rack, { { "mix", 28 }, { "feedback", 36 } }), set (big, { { "mix", 26 } }) });
        m.macro (1, crisp, "dist"); m.macro (2, dual, "effect"); m.macro (3, rack, "mix", 0, 40); m.macro (4, big, "mix", 0, 45); m.macro (5, amp, "volume", 3, 8);
        all.push_back (m.done());
    }
}

// What was left of Heavier Things: with it the record is complete.
void heavierThings (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "Clarity", "Crystal picking above a heavy beat", 95, { -2.7f, -2.7f, -0.5f });
        m.tags (words ("guitar 기타 electric", kHeavier, "clarity 클래리티 crystal clean 클린 picking 피킹 arpeggio 아르페지오 horns piano groove opener").c_str());
        m.instrument();
        const auto even = m.add (0, 0, "dynamics.ota-blend", { { "blend", 80 }, { "speed", 1 }, { "highCut", 0 } });
        const auto amp = m.add (0, 1, "amp.full-range-clean", { { "gain", 4 }, { "treble", 6.5f }, { "middle", 6 }, { "bass", 4 } });
        m.add (0, 2, "cab.tuned-212");
        const auto prism = m.add (0, 4, "delay.prism", { { "time", 632 }, { "feedback", 20 }, { "mix", 14 }, { "pattern", 1 }, { "mode", 0 }, { "focus", 2 }, { "high", 6000 } });
        const auto glass = m.add (0, 6, "reverb.bright-sheet", { { "time", 1.6f }, { "level", 20 } });
        m.song ("Picking", "Heavier", { set (amp, { { "gain", 5.4f }, { "bass", 5.5f } }), set (prism, { { "mix", 8 } }) }, "Above It All", { set (prism, { { "mix", 32 }, { "feedback", 36 } }), set (glass, { { "level", 36 }, { "time", 3 } }) });
        m.macro (1, amp, "treble"); m.macro (2, prism, "mix", 0, 45); m.macro (3, glass, "level", 0, 50); m.macro (4, even, "blend");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Something's Missing", "Low brooding riff, an octave lead", 76, { -3.5f, -0.4f, 1.5f });
        m.tags (words ("guitar 기타 electric", kHeavier, "something's missing somethings missing 섬씽스 미싱 riff 리프 low brooding dark octave 옥타브 lead 리드 blues rock slow").c_str());
        m.instrument();
        const auto brood = m.add (0, 0, "filter.tone-contour", { { "type", 0 }, { "low", 10 }, { "high", -8 } });
        const auto twin = m.spare (0, 1, "fuzz.wisp", { { "drive", 45 }, { "tone", -4 } });
        const auto amp = m.add (0, 2, "amp.smooth-lead-100", { { "volume", 4.8f }, { "voicing", 1 }, { "treble", 5 }, { "middle", 6 }, { "bass", 5 } });
        m.add (0, 3, "cab.lead-112");
        const auto dusk = m.add (0, 5, "delay.murk", { { "time", 395 }, { "feedback", 24 }, { "mix", 14 }, { "tone", -30 }, { "drift", 0 } });
        const auto room = m.add (0, 6, "reverb.echo-chamber", { { "decay", 1.3f }, { "mix", 16 } });
        m.song ("Brooding", "Open", { off (brood), set (amp, { { "volume", 5.8f } }) }, "Octave Lead", { off (brood), on (twin), set (dusk, { { "mix", 28 }, { "feedback", 38 } }) });
        m.macro (1, amp, "volume", 3, 8); m.macro (2, twin, "drive", 5, 110); m.macro (3, dusk, "mix", 0, 40); m.macro (4, room, "mix", 0, 40); m.macro (5, brood, "high");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "New Deep", "Careless funk strum with its top cut off", 72.5, { -1.4f, -1.1f, 0.3f });
        m.tags (words ("guitar 기타 electric", kHeavier, "new deep 뉴 딥 funk 펑크 strum 스트럼 filter 필터 lo-fi loop groove 그루브 hip hop muted").c_str());
        m.instrument();
        const auto lid = m.add (0, 0, "filter.seven-orbits", { { "frequency", 4 }, { "q", 3 }, { "speed", 0.12f }, { "gain", 6 }, { "mix", 55 } });
        const auto box = m.add (0, 1, "drive.cairn", { { "drive", 4.5f }, { "drive-2", 4 }, { "treble", 4 } });
        const auto amp = m.add (0, 2, "amp.black-panel-22", { { "volume", 3.6f }, { "treble", 4.5f }, { "bass", 5 } });
        m.add (0, 3, "cab.delta-112s");
        const auto loop = m.add (0, 5, "delay.converter", { { "time", 207 }, { "feedback", 22 }, { "mix", 16 }, { "bits", 9 }, { "rate", 12000 } });
        const auto room = m.add (0, 6, "reverb.near-air", { { "size", 0 }, { "mix", 10 } });
        m.song ("Lid On", "Lid Off", { off (lid), set (amp, { { "treble", 6 } }) }, "Deep", { set (lid, { { "mix", 90 }, { "gain", 12 } }), set (loop, { { "mix", 32 }, { "feedback", 44 } }), set (room, { { "mix", 22 }, { "size", 2 } }) });
        m.macro (1, lid, "mix"); m.macro (2, box, "drive"); m.macro (3, loop, "mix", 0, 45); m.macro (4, room, "mix", 0, 35); m.macro (5, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Come Back to Bed", "Slow soul plea, a lead that will not stop", 57, { -5.5f, 1.1f, -1.7f });
        m.tags (words ("guitar 기타 electric", kHeavier, "come back to bed 컴 백 투 베드 soul 소울 slow 느린 plea lead solo 리드 솔로 blues 블루스 6/8 sustain drive").c_str());
        m.instrument();
        const auto plea = m.spare (0, 0, "drive.plain", { { "drive", 62 }, { "tone", 0 }, { "bottom", -6 } });
        const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 4.4f }, { "treble", 5 }, { "middle", 6 }, { "bass", 4.5f } });
        m.add (0, 2, "cab.cream-112");
        const auto sway = m.add (0, 3, "modulation.valve-bias-tremolo", { { "speed", 3.6f }, { "intensity", 3 } });
        const auto tape = m.spare (0, 5, "delay.slide", { { "time", 350 }, { "sustain", 2.6f }, { "mix", 24 } });
        const auto night = m.add (0, 6, "reverb.sheet-metal", { { "mode", 2 }, { "decay", 2.2f }, { "mix", 16 } });
        m.song ("Plea", "Louder Plea", { off (sway), set (amp, { { "volumeb", 5.8f } }) }, "Will Not Stop", { on (plea), on (tape), off (sway), set (night, { { "mix", 26 } }) });
        m.macro (1, amp, "volumeb", 2.5f, 8); m.macro (2, plea, "drive", 10, 110); m.macro (3, night, "mix", 0, 40); m.macro (4, sway, "intensity"); m.macro (5, tape, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Home Life", "Muted notes on a grid, soft walls around", 106, { 3.1f, -2.8f, 0.5f });
        m.tags (words ("guitar 기타 electric", kHeavier, "home life 홈 라이프 muted 뮤트 pattern grid 반복 pulse clean 클린 soft mid tempo delay").c_str());
        m.instrument();
        const auto pinch = m.add (0, 0, "dynamics.clean-comp", { { "threshold", -28 }, { "ratio", 6 }, { "attack", 8 }, { "release", 90 }, { "level", 6 } });
        const auto amp = m.add (0, 1, "amp.even-clean", { { "gain", 4 }, { "treble", 5 }, { "middle", 6 }, { "bass", 4.5f } });
        m.add (0, 2, "cab.plain-112");
        const auto grid = m.add (0, 4, "delay.euclid", { { "time", 141 }, { "steps", 8 }, { "fill", 5 }, { "rotate", 2 }, { "feedback", 18 }, { "mix", 26 }, { "highcut", 4500 } });
        const auto walls = m.add (0, 6, "reverb.quick-sheet", { { "wet", 2 }, { "decay", 1.6f } });
        m.song ("Grid", "Chords", { set (grid, { { "mix", 10 } }), set (amp, { { "gain", 5.2f } }), set (walls, { { "wet", 3 } }) }, "Every Step", { set (grid, { { "fill", 7 }, { "mix", 42 }, { "feedback", 35 } }), set (pinch, { { "ratio", 12 } }) });
        m.macro (1, grid, "mix", 0, 55); m.macro (2, grid, "fill"); m.macro (3, walls, "wet", 0, 6); m.macro (4, pinch, "threshold", -45, -8); m.macro (5, amp, "treble");
        all.push_back (m.done());
    }
    {   // Two halves of one screen: each side has a guitar and an echo of its own, and they do not agree.
        Make m (reg, g, "Split Screen Sadness", "One guitar left, one right, no agreement", 108, { -8.2f, -0.2f, 0.6f });
        m.tags (words ("guitar 기타 electric", kHeavier, "split screen sadness 스플릿 스크린 새드니스 stereo 스테레오 delay 딜레이 layers sad 슬픈 clean 클린 build telephone").c_str());
        m.instrument (0, -0.6f);
        m.path (1, 0, 0.6f);
        const auto amp = m.add (0, 0, "amp.class-a-30", { { "volumeb", 4 }, { "treble", 5.5f }, { "bass", 4 }, { "cut", 2.5f } });
        m.add (0, 1, "cab.mixed-212");
        m.link (2, 0, 1);
        const auto left = m.add (0, 4, "delay.dusk", { { "time", 278 }, { "intensity", 4 }, { "mix", 30 }, { "noise", 0 } });
        const auto here = m.add (0, 6, "reverb.motion-hall", { { "decay", 2.4f }, { "mix", 20 } });
        const auto other = m.add (1, 2, "utility.volume", { { "position", 80 } });
        const auto tone = m.add (1, 3, "modulation.compact-chorus", { { "rate", 2.5f }, { "depth", 5 }, { "blend", 48 } });
        m.add (1, 4, "delay.amber", { { "time", 417 }, { "feedback", 34 }, { "mix", 34 }, { "highcut", 3800 } });
        m.add (1, 6, "reverb.motion-hall", { { "decay", 2.4f }, { "mix", 24 } });
        m.song ("Two Halves", "Refrain", { set (other, { { "position", 100 } }), set (amp, { { "volumeb", 5.4f } }) }, "Line Goes Dead", { set (left, { { "intensity", 6 }, { "mix", 46 } }), set (tone, { { "depth", 8 } }), set (here, { { "mix", 40 }, { "decay", 5 } }) });
        m.macro (1, left, "mix", 0, 55); m.macro (2, other, "position"); m.macro (3, here, "mix", 0, 50); m.macro (4, tone, "depth"); m.macro (5, amp, "volumeb", 2.5f, 7.5f);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Only Heart", "Straight-ahead rock strum with a bright bite", 121, { -4.4f, -1.1f, 1.2f });
        m.tags (words ("guitar 기타 electric", kHeavier, "only heart 온리 하트 rock 록 strum 스트럼 crunch 크런치 bright straight up tempo riff").c_str());
        m.instrument();
        const auto bite = m.add (0, 0, "drive.clear-push", { { "boost", 55 }, { "tone", 6 } });
        const auto amp = m.add (0, 1, "amp.london-45", { { "volumeb", 5.4f }, { "treble", 6.5f }, { "middle", 6 }, { "bass", 4 }, { "presence", 5 } });
        m.add (0, 2, "cab.weave-412e");
        const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 0 }, { "wet", 0 }, { "slop", 40 } });
        const auto live = m.add (0, 6, "reverb.warm-room", { { "time", 0.9f }, { "level", 22 }, { "size", 1 } });
        m.song ("Strum", "Refrain", { on (two), set (bite, { { "boost", 85 } }) }, "Solo", { set (bite, { { "boost", 115 }, { "tone", -4 } }), set (amp, { { "volumeb", 6.8f } }), set (live, { { "level", 32 }, { "time", 1.4f } }) });
        m.macro (1, bite, "boost"); m.macro (2, amp, "volumeb", 3, 8.5f); m.macro (3, live, "level", 0, 45); m.macro (4, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Wheel", "A picked figure that keeps coming round", 117, { -7.1f, 0.6f, 0.2f });
        m.tags (words ("guitar 기타 electric", kHeavier, "wheel 휠 circling fingerpicking 핑거 arpeggio 아르페지오 clean 클린 closing 마지막 곡 airport gentle rolling").c_str());
        m.instrument();
        const auto hand = m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 3.5f }, { "attack", 2 } });
        const auto amp = m.add (0, 1, "amp.wide-tweed", { { "volumeb", 3.4f }, { "tone", 6 } });
        m.add (0, 2, "cab.compact-112");
        const auto turn = m.add (0, 3, "modulation.rotary-three", { { "speed", 0 }, { "slow", 0.6f }, { "drive", 1 }, { "mix", 38 } });
        const auto road = m.add (0, 6, "reverb.deep-room", { { "mode", 0 }, { "decay", 1.6f }, { "mix", 18 } });
        const auto again = m.spare (0, 5, "delay.volley", { { "time", 256 }, { "feedback", 32 }, { "mix", 20 }, { "voice", 1 } });
        m.song ("Coming Round", "Fuller", { set (amp, { { "volumeb", 4.4f } }), set (turn, { { "mix", 55 } }) }, "Leaving", { on (again), set (turn, { { "speed", 1 }, { "fast", 4 }, { "mix", 45 } }), set (road, { { "mix", 32 }, { "decay", 3 } }) });
        m.macro (1, turn, "mix"); m.macro (2, turn, "slow", 0.2f, 3); m.macro (3, road, "mix", 0, 45); m.macro (4, amp, "tone"); m.macro (5, hand, "sustain");
        all.push_back (m.done());
    }
}
} // namespace mayer_songs

void johnMayerSongs (const mr::Registry& registry, std::vector<StarterRig>& all)
{
    mayer_songs::roomForSquares (registry, all);
    mayer_songs::continuum (registry, all);
    mayer_songs::battleStudies (registry, all);
    mayer_songs::otherRecords (registry, all);
    mayer_songs::heavierThings (registry, all);
}
