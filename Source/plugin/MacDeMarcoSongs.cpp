// Mac DeMarco beyond the first nine (SongRigs.cpp): the rest of 2, Salad Days and This Old Dog, and songs of two later
// records. Much of it is one idea, a small clean guitar that is not quite in tune with itself. Here every song gets
// another way of being unsure: a pedal, a tape, a record, a rotor, an oil can, or nothing at all.
//
// Starting points, no claim of what was used. Tempo: see RadioheadSongs.cpp and Kit/evidence/31-presets.md.
#include "RigMaker.h"

void macDeMarcoSongs (const mr::Registry&, std::vector<StarterRig>&);

namespace mac_songs
{
using namespace rigs;
const char* const g = "Mac DeMarco";

std::string words (const char* first, const char* album, const char* own) { return std::string (first) + " mac demarco macdemarco mac de marco 맥 드마르코 맥드마르코 맥 디마르코 드마르코 lo-fi lofi 로파이 indie 인디 " + album + " " + own; }
const char* const kTwo = "album 2 two 2012", * const kSalad = "salad days 샐러드 데이즈 2014", * const kAnother = "another one 어나더 원 2015 mini lp", * const kDog = "this old dog 디스 올드 독 2017", * const kCowboy = "here comes the cowboy 히어 컴즈 더 카우보이 2019";

void two (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "Cooking Up Something Good", "Bouncy clean riff with a slap behind it", 97, { -10, 2.2f, 1.3f });
        m.tags (words ("guitar 기타 electric", kTwo, "cooking up something good 쿠킹 업 섬씽 굿 riff 리프 clean 클린 bounce slapback 슬랩백 funky twang").c_str());
        m.instrument();
        const auto snap = m.add (0, 0, "dynamics.ota-squash", { { "sustain", 4.2f }, { "attack", 5 } });
        const auto amp = m.add (0, 1, "amp.two-era-20", { { "channel", 0 }, { "volume", 4 }, { "treble", 6.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.delta-112k");
        const auto wet = m.spare (0, 3, "modulation.compact-chorus", { { "rate", 3.5f }, { "depth", 5.5f }, { "blend", 42 } });
        const auto slap = m.add (0, 4, "delay.slide", { { "time", 118 }, { "sustain", 1.6f }, { "mix", 30 }, { "wow", 55 } });
        const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.5f }, { "level", 18 } });
        m.song ("Riff", "Refrain", { on (wet), set (slap, { { "mix", 20 } }) }, "Little Solo", { set (snap, { { "sustain", 6.5f } }), set (amp, { { "volume", 5 } }), set (slap, { { "mix", 40 } }) });
        m.macro (1, slap, "mix", 0, 55); m.macro (2, amp, "volume", 2.5f, 7); m.macro (3, room, "level", 0, 45); m.macro (4, wet, "depth");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Freaking Out the Neighborhood", "Bright wobbling riff, quick and neat", 143, { -4.6f, -0.3f, 5.3f });
        m.tags (words ("guitar 기타 electric", kTwo, "freaking out the neighborhood neighbourhood 프리킹 아웃 더 네이버후드 riff 리프 bright clean 클린 chorus 코러스 vibrato 비브라토 wobble fast jangle").c_str());
        m.instrument();
        const auto pinch = m.add (0, 0, "filter.eq-param3", { { "lowCut", 140 }, { "midGain", 2 }, { "midFreq", 1800 } });
        const auto wobble = m.add (0, 1, "modulation.tone-chorus", { { "rate", 5 }, { "depth", 6 }, { "tone", 6 }, { "mix", 62 }, { "output", 0 } });
        const auto amp = m.add (0, 2, "amp.glass-clean", { { "gain", 4 }, { "treble", 6 }, { "middle", 4.5f }, { "bass", 3.5f } });
        m.add (0, 3, "cab.studio-112");
        const auto tank = m.add (0, 6, "reverb.boxed-springs", { { "decay", 1.6f }, { "mix", 14 } });
        m.song ("Wobbling Riff", "Strummed", { set (wobble, { { "mix", 35 }, { "depth", 4 } }), set (pinch, { { "lowCut", 80 } }) }, "Upside Down", { set (wobble, { { "mix", 100 }, { "depth", 8 }, { "rate", 6 } }), set (tank, { { "mix", 26 } }) });
        m.macro (1, wobble, "depth"); m.macro (2, wobble, "rate"); m.macro (3, tank, "mix", 0, 45); m.macro (4, amp, "treble");
        all.push_back (m.done());
    }
    {   // The pitch does not sway evenly but as a record with its hole off the middle: once a turn.
        Make m (reg, g, "Annie", "Slack ballad chords off a warped record", 85, { -3.8f, 0.2f, 0.9f });
        m.tags (words ("guitar 기타 electric", kTwo, "annie 애니 ballad 발라드 chords 코드 warped record vinyl 바이닐 slow 느린 clean 클린 wow detune love song").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.catalogue-60", { { "volume", 3.8f }, { "bass", 5 }, { "treble", 5 } });
        m.add (0, 1, "cab.plain-112");
        const auto record = m.add (0, 3, "texture.warped-side", { { "tone", 42 }, { "lag", 7 }, { "mix", 88 }, { "rpm", 33 }, { "depth", 48 }, { "warp", 55 }, { "ripple", 10 } });
        const auto plate = m.add (0, 6, "reverb.quick-sheet", { { "wet", 2.4f }, { "decay", 1.6f }, { "hicut", 3 } });
        const auto soft = m.spare (0, 4, "delay.felt", { { "time", 350 }, { "feedback", 20 }, { "mix", 18 }, { "softness", 90 } });
        m.song ("Chords", "Refrain", { on (soft), set (record, { { "mix", 70 }, { "depth", 60 } }) }, "Record Slows Down", { on (soft), set (record, { { "rpm", 16 }, { "depth", 90 }, { "mix", 100 } }), set (plate, { { "wet", 4 } }) });
        m.macro (1, record, "depth"); m.macro (2, record, "rpm", 10, 78); m.macro (3, plate, "wet", 0, 7); m.macro (4, amp, "volume", 2.5f, 6);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Robson Girl", "Dry strum, then a loud and silly solo", 90, { -3.2f, 0.8f, -2.1f });
        m.tags (words ("guitar 기타 electric", kTwo, "robson girl 롭슨 걸 strum 스트럼 dry solo 솔로 drive 드라이브 overdrive tape speed loud").c_str());
        m.instrument();
        const auto llama = m.spare (0, 0, "drive.clay", { { "drive", 6.5f } });
        m.add (0, 1, "amp.pocket-tweed", { { "volume", 4 } });
        m.add (0, 2, "cab.tweed-108");
        const auto fast = m.spare (0, 3, "pitch.octave-halo", { { "lower", 0 }, { "upper", 35 }, { "unison", 70 }, { "detune", 70 } });
        const auto deck = m.add (0, 4, "modulation.tape-colour", { { "wow", 24 }, { "saturation", 65 }, { "speed", 0 }, { "highcut", 6500 } });
        const auto room = m.add (0, 6, "reverb.small-space", { { "wet", 1.6f }, { "decay", 0.4f } });
        m.song ("Dry Strum", "Wobblier", { set (deck, { { "wow", 60 } }) }, "Silly Solo", { on (llama), on (fast), set (room, { { "wet", 3 }, { "decay", 1 } }) });
        m.macro (1, deck, "wow"); m.macro (2, llama, "drive"); m.macro (3, room, "wet", 0, 5);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "The Stars Keep On Calling My Name", "Skipping off-beat chords, all spring and shine", 137, { -11.8f, 0.5f, 1.5f });
        m.tags (words ("guitar 기타 electric", kTwo, "the stars keep on calling my name 더 스타스 킵 온 콜링 마이 네임 off-beat ska skip chords bright 밝은 spring reverb 스프링 jangle 쟁글").c_str());
        m.instrument();
        const auto quick = m.add (0, 0, "dynamics.shunt-jfet", { { "sustain", 5 }, { "attack", 6 } });
        const auto amp = m.add (0, 1, "amp.black-panel-pro", { { "volume", 3.8f }, { "treble", 7 }, { "bass", 3 }, { "bright", 1 } });
        m.add (0, 2, "cab.stage-212n");
        const auto pair = m.add (0, 3, "modulation.paired-chorus", { { "mode", 0 }, { "mix", 35 } });
        const auto drip = m.add (0, 6, "reverb.drip-tank", { { "dwell", 52 }, { "drip", 62 }, { "mix", 17 } });
        m.song ("Off-Beat", "Refrain", { set (pair, { { "mode", 2 }, { "mix", 52 } }) }, "Starlight", { set (pair, { { "mode", 9 }, { "mix", 60 } }), set (drip, { { "mix", 34 }, { "dwell", 70 } }), set (quick, { { "sustain", 7 } }) });
        m.macro (1, drip, "mix", 0, 45); m.macro (2, pair, "mix"); m.macro (3, amp, "treble"); m.macro (4, quick, "sustain");
        all.push_back (m.done());
    }
    {   // For a slide or for bends. The echo is seasick, the note in front is not.
        Make m (reg, g, "Boe Zaah", "Instrumental: slide lead, drunken echo", 72.5, { -2.8f, 1.4f, -0.4f });
        m.tags (words ("guitar 기타 electric", kTwo, "boe zaah 보 자 instrumental 연주곡 slide 슬라이드 lead 리드 echo 에코 drunk hawaiian surf melody 멜로디").c_str());
        m.instrument();
        const auto glide = m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 6 }, { "attack", 1 } });
        const auto amp = m.add (0, 1, "amp.pentode-sixty-six", { { "volume", 4.2f }, { "treble", 6 }, { "bass", 4 } });
        m.add (0, 2, "cab.chapel-112");
        const auto drunk = m.add (0, 4, "texture.seasick-echo", { { "sway", 42 }, { "tide", 0.8f }, { "hangover", 270 }, { "backwash", 30 }, { "cheer", 38 } });
        const auto coil = m.add (0, 6, "reverb.combo-spring", { { "time", 2.6f }, { "level", 30 } });
        m.song ("Slide", "Chords Behind", { set (glide, { { "sustain", 3 } }), set (drunk, { { "cheer", 20 } }) }, "One Too Many", { set (drunk, { { "sway", 85 }, { "backwash", 52 }, { "cheer", 55 } }), set (coil, { { "level", 42 } }) });
        m.macro (1, drunk, "sway"); m.macro (2, drunk, "cheer", 0, 80); m.macro (3, coil, "level", 0, 60); m.macro (4, amp, "volume", 2.5f, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Sherrill", "Low, smoky chords in a slow pulse", 80, { -5.1f, 0.8f, 1.1f });
        m.tags (words ("guitar 기타 electric", kTwo, "sherrill 셰릴 tremolo 트레몰로 slow 느린 smoky low chords 코드 dark warm night").c_str());
        m.instrument();
        const auto hush = m.add (0, 0, "filter.tone-contour", { { "type", 2 }, { "low", 4 }, { "high", -18 } });
        const auto amp = m.add (0, 1, "amp.single-six-10", { { "volume", 4 }, { "tone", 4 } });
        m.add (0, 2, "cab.oval-609");
        const auto pulse = m.add (0, 3, "modulation.valve-bias-tremolo", { { "speed", 3.4f }, { "intensity", 6.5f } });
        const auto tank = m.add (0, 6, "reverb.brown-tank", { { "dwell", 6 }, { "mixer", 3.2f }, { "decay", 3 } });
        const auto glint = m.spare (0, 5, "delay.oilcan", { { "time", 310 }, { "persist", 26 }, { "mix", 14 }, { "wobble", 60 } });
        m.song ("Smoke", "Refrain", { set (hush, { { "high", 0 } }), set (pulse, { { "speed", 4.6f }, { "intensity", 4 } }) }, "Last Round", { on (glint), set (pulse, { { "intensity", 9 } }), set (tank, { { "mixer", 5 } }) });
        m.macro (1, pulse, "intensity"); m.macro (2, hush, "high"); m.macro (3, tank, "mixer", 0, 7); m.macro (4, amp, "volume", 2.5f, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Still Together", "Soft acoustic waltz with a long, thin air", 101, { 6.2f, -0.7f, 1.9f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kTwo, "still together 스틸 투게더 waltz 왈츠 falsetto campfire strum fingers soft closing 마지막 곡 love song").c_str());
        m.instrument();
        const auto box = m.add (0, 0, "filter.acoustic-recast", { { "body", 48 }, { "low", -6 }, { "high", 10 } });
        m.add (0, 1, "drive.cassia", { { "gain-1", 5.5f }, { "gain-2", 5 }, { "treble", 5.5f }, { "bass", 4 } });
        const auto late = m.spare (0, 3, "delay.reel", { { "time", 170 }, { "heads", 1 }, { "feedback", 15 }, { "mix", 16 }, { "mode", 0 } });
        const auto thin = m.add (0, 6, "reverb.loose-coil", { { "wet", 2.6f }, { "length", 8 }, { "tone", 7 } });
        m.song ("Waltz", "High Voice", { set (thin, { { "wet", 4.4f } }) }, "Camp Fire", { on (late), set (box, { { "body", 80 }, { "high", -4 } }), set (thin, { { "wet", 1.4f } }) });
        m.macro (1, thin, "wet", 0, 7); m.macro (2, box, "body"); m.macro (3, box, "high"); m.macro (4, late, "mix", 0, 40);
        all.push_back (m.done());
    }
}

void saladDays (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "Brother", "Lazy chords that sink at the end of each bar", 93, { 0.9f, -0.5f, -1.8f });
        m.tags (words ("guitar 기타 electric", kSalad, "brother 브라더 lazy 나른한 chords 코드 bend detune 디튠 slow groove clean 클린 psychedelic").c_str());
        m.instrument();
        const auto level = m.add (0, 0, "dynamics.vari-mu", { { "threshold", 4.5f }, { "output", 5 }, { "time", 3 } });
        const auto sink = m.add (0, 1, "modulation.studio-vibrato", { { "rate", 0.64f }, { "depth", 34 }, { "wave", 0 }, { "colour", 10 } });
        m.add (0, 2, "amp.even-clean", { { "gain", 3.8f }, { "treble", 5 }, { "middle", 5.5f }, { "bass", 5 } });
        m.add (0, 3, "cab.solid-212");
        const auto shine = m.spare (0, 4, "modulation.mirror-chorus", { { "rate", 0.7f }, { "depth", 70 }, { "mix", 42 } });
        const auto room = m.add (0, 6, "reverb.era-rack", { { "mode", 12 }, { "color", 1 }, { "decay", 1.4f }, { "mix", 18 } });
        m.song ("Sinking", "Refrain", { on (shine), set (sink, { { "depth", 20 } }) }, "Further Down", { on (shine), set (sink, { { "depth", 78 }, { "rate", 0.32f } }), set (room, { { "mix", 34 }, { "decay", 3 } }) });
        m.macro (1, sink, "depth"); m.macro (2, shine, "mix"); m.macro (3, room, "mix", 0, 50); m.macro (4, level, "threshold", 1, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Let Her Go", "Short, sunny jangle, the chorus always on", 111, { -11.4f, 0.4f, 2.1f });
        m.tags (words ("guitar 기타 electric", kSalad, "let her go 렛 허 고 jangle 쟁글 chorus 코러스 sunny 밝은 clean 클린 pop strum 80s").c_str());
        m.instrument();
        const auto even = m.add (0, 0, "dynamics.ota-blend", { { "blend", 75 }, { "speed", 2 } });
        const auto sun = m.add (0, 1, "modulation.ensemble-chorus", { { "mode", 0 }, { "intensity", 6 }, { "level", 5 }, { "output", 1 }, { "trim", 0 } });
        const auto amp = m.add (0, 2, "amp.chime-open", { { "gain", 3.6f }, { "treble", 6.5f }, { "bass", 3 }, { "cut", 1 } });
        m.add (0, 3, "cab.junior-112");
        const auto fill = m.spare (0, 5, "delay.nightbucket", { { "time", 270 }, { "regen", 22 }, { "mix", 24 }, { "bright", 1 } });
        const auto air = m.add (0, 6, "reverb.near-air", { { "size", 1 }, { "mix", 12 } });
        m.song ("Jangle", "Refrain", { set (sun, { { "intensity", 8.5f } }), set (air, { { "mix", 20 } }) }, "Fills", { on (fill), set (sun, { { "intensity", 4 } }), set (even, { { "blend", 100 } }) });
        m.macro (1, sun, "intensity"); m.macro (2, amp, "treble"); m.macro (3, air, "mix", 0, 40); m.macro (4, fill, "mix", 0, 45);
        all.push_back (m.done());
    }
    {   // A wah that nobody moves: it stands where the guitar talks through its nose. The pedal moves it all the same.
        Make m (reg, g, "Goodbye Weekend", "Choppy chords through a wah left half open", 77.5, { -0.3f, -7.9f, 2.2f });
        m.tags (words ("guitar 기타 electric", kSalad, "goodbye weekend 굿바이 위켄드 funk 펑크 choppy chop chords wah 와우 parked nasal groove 그루브 clean").c_str());
        m.instrument();
        const auto nose = m.add (0, 0, "filter.wah-ring", { { "position", 4.2f }, { "mix", 72 } });
        const auto grip = m.add (0, 1, "dynamics.fixed-slope", { { "sens", 4.5f } });
        m.add (0, 2, "amp.black-panel-22", { { "volume", 4.2f }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (0, 3, "cab.delta-112s");
        const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 0 }, { "wet", -1 }, { "slop", 50 } });
        const auto room = m.add (0, 6, "reverb.warm-room", { { "time", 0.5f }, { "level", 20 } });
        m.song ("Chop", "Two of Them", { on (two), set (nose, { { "mix", 45 } }) }, "Talking Fill", { set (nose, { { "position", 6.4f }, { "mix", 100 } }), set (room, { { "level", 32 }, { "time", 1 } }) });
        m.macro (1, nose, "position"); m.macro (2, nose, "mix"); m.macro (3, room, "level", 0, 45); m.macro (4, grip, "sens"); m.pedal (nose, "position");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Let My Baby Stay", "Nylon-soft picking on a tired cassette", 106, { -5.6f, 1.2f, 0.9f });
        m.tags (words ("guitar 기타 nylon acoustic 나일론 클래식 통기타 어쿠스틱", kSalad, "let my baby stay 렛 마이 베이비 스테이 fingerpicking 핑거 soft cassette 카세트 tape love song no amp quiet").c_str());
        m.instrument();
        const auto nylon = m.add (0, 0, "filter.guitar-recast", { { "type", 6 }, { "body", 78 }, { "low", 2 }, { "high", -26 } });
        const auto tired = m.add (0, 1, "texture.rental-tape", { { "machine", 11 }, { "wow", 30 }, { "flutter", 22 }, { "saturate", 40 }, { "failure", 0 }, { "noise", 0 } });
        const auto dub = m.spare (0, 3, "modulation.still-detune", { { "detune", 9 }, { "mix", 42 }, { "delay", 25 }, { "width", 90 } });
        const auto room = m.add (0, 6, "reverb.tiled-bath", { { "decay", 0.7f }, { "mix", 10 }, { "tone", 3.5f } });
        m.song ("Picked", "Second Track", { on (dub) }, "Battery Low", { set (tired, { { "wow", 75 }, { "flutter", 45 } }), set (room, { { "mix", 22 } }) });
        m.macro (1, tired, "wow"); m.macro (2, nylon, "high"); m.macro (3, room, "mix", 0, 40); m.macro (4, dub, "detune", 0, 30);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Passing Out Pieces", "Keys: fat reedy chords that march", 81, { -8.8f, 1.8f, 6.2f });
        m.tags (words ("chords", kSalad, "passing out pieces 패싱 아웃 피시스 synth keys 신스 건반 organ 오르간 reed fat march psychedelic 사이키델릭 beatles").c_str());
        const auto reed = m.synth ("synth.partial-bank", -4, { { "sound", 5 }, { "even-odd", -45 }, { "bright", 46 }, { "ff-depth", 25 }, { "detune", 12 }, { "balance", 45 }, { "attack", 12 }, { "sustain", 95 }, { "release", 160 }, { "width", 20 } });
        const auto push = m.add (0, 1, "drive.round", { { "drive", 38 }, { "tone", -4 }, { "bottom", 12 } });
        const auto sway = m.add (0, 3, "modulation.warp-vibe", { { "rate", 1.3f }, { "intensity", 45 }, { "warp", 0.3f }, { "mix", 40 } });
        const auto room = m.add (0, 6, "reverb.deep-room", { { "mode", 7 }, { "decay", 0.9f }, { "mix", 16 } });
        m.song ("March", "Fuller", { set (reed, { { "even-odd", 0 }, { "bright", 70 } }), set (sway, { { "intensity", 65 } }) }, "Dizzy", { set (push, { { "drive", 80 } }), set (sway, { { "rate", 4 }, { "intensity", 90 }, { "mix", 60 } }), set (room, { { "mix", 28 } }) });
        m.macro (1, reed, "bright", 8, 128); m.macro (2, sway, "intensity"); m.macro (3, push, "drive", 5, 110); m.macro (4, room, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Treat Her Better", "Clean stabs with a slow phase underneath", 103.5, { 0.8f, 0.8f, -2.6f });
        m.tags (words ("guitar 기타 electric", kSalad, "treat her better 트리트 허 베터 clean 클린 phaser 페이저 stab chords rhythm groove dry 70s").c_str());
        m.instrument();
        const auto stage = m.add (0, 0, "modulation.current-phaser", { { "color", 0 }, { "rate", 1.8f }, { "mix", 46 } });
        const auto amp = m.add (0, 1, "amp.full-range-clean", { { "gain", 3.8f }, { "treble", 5.5f }, { "middle", 6.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.studio-110");
        const auto press = m.add (0, 3, "dynamics.bus-vca", { { "threshold", -8 }, { "ratio", 2 }, { "attack", 4 }, { "release", 1 }, { "makeup", 3 } });
        const auto slap = m.spare (0, 5, "delay.valveslide", { { "time", 135 }, { "repeats", 1.5f }, { "balance", 4 } });
        const auto wood = m.add (0, 6, "reverb.motion-room", { { "decay", 0.5f }, { "mix", 14 } });
        m.song ("Stabs", "Strummed", { set (stage, { { "mix", 28 } }), set (wood, { { "mix", 20 } }) }, "Bent Lead", { on (slap), set (stage, { { "rate", 4.5f }, { "color", 1 }, { "mix", 50 } }), set (amp, { { "gain", 5 } }) });
        m.macro (1, stage, "rate"); m.macro (2, stage, "mix"); m.macro (3, wood, "mix", 0, 40); m.macro (4, press, "threshold", -15, 5);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Go Easy", "Shimmering chords under a slow rotor", 76.5, { -10.1f, 1, 2 });
        m.tags (words ("guitar 기타 electric", kSalad, "go easy 고 이지 rotary 로터리 leslie 레슬리 shimmer slow 느린 chords 코드 hazy 몽환 clean 클린").c_str());
        m.instrument();
        const auto soft = m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 4.4f } });
        const auto amp = m.add (0, 1, "amp.black-panel-85", { { "volume", 3.4f }, { "treble", 6.5f }, { "middle", 4.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.stage-212n");
        const auto rotor = m.add (0, 3, "modulation.rotary-short", { { "speed", 0 }, { "drive", 2 }, { "distance", 45 }, { "slow", 1.1f } });
        const auto haze = m.add (0, 6, "reverb.swirl-hall", { { "time", 2.4f }, { "level", 26 }, { "moddepth", 35 } });
        m.song ("Slow Rotor", "Faster", { set (rotor, { { "speed", 1 }, { "fast", 5 } }) }, "Haze", { set (rotor, { { "slow", 0.6f } }), set (haze, { { "time", 5 }, { "level", 46 } }), set (soft, { { "peakReduction", 6 } }) });
        m.macro (1, rotor, "slow", 0.3f, 2); m.macro (2, haze, "level", 0, 60); m.macro (3, amp, "treble"); m.macro (4, rotor, "speed", 0, 1);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Jonny's Odyssey", "Keys: a wandering lead over nothing much", 89, { -1.1f, -0.2f, 0.9f });
        m.tags (words ("lead", kSalad, "jonny's odyssey jonnys odyssey 조니스 오디세이 instrumental 연주곡 synth lead 신스 리드 keys 건반 wander glide 글라이드 closing 마지막 곡").c_str());
        const auto wander = m.synth ("synth.three-osc", -1, { { "osc1_wave", 0 }, { "osc2_wave", 3 }, { "osc2_level", 35 }, { "osc3_level", 0 }, { "cutoff", 900 }, { "emphasis", 20 }, { "contour", 1.2f }, { "f_sustain", 50 }, { "a_attack", 15 }, { "a_sustain", 90 }, { "glide", 180 }, { "glide_on", 1 }, { "priority", 2 }, { "drift", 90 } });
        const auto bend = m.add (0, 1, "modulation.pitch-vibrato", { { "rate", 4.2f }, { "depth", 3.6f } });
        const auto can = m.add (0, 3, "delay.oilcan", { { "time", 330 }, { "persist", 38 }, { "mix", 16 }, { "wobble", 55 } });
        const auto coil = m.add (0, 6, "reverb.boxed-springs", { { "decay", 2.2f }, { "mix", 14 } });
        m.song ("Wandering", "Two Lines", { set (wander, { { "osc3_level", 60 }, { "osc3_range", 3 }, { "osc3_freq", 5 }, { "osc3_wave", 0 } }) }, "Lost at Sea", { set (wander, { { "glide", 500 }, { "cutoff", 1600 } }), set (bend, { { "depth", 6.5f } }), set (can, { { "mix", 26 }, { "persist", 55 } }) });
        m.macro (1, wander, "glide", 5, 900); m.macro (2, bend, "depth"); m.macro (3, can, "mix", 0, 40); m.macro (4, wander, "cutoff", 200, 5000); m.macro (5, coil, "mix", 0, 40);
        all.push_back (m.done());
    }
}

void thisOldDog (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "My Old Man", "Dry strum beside a drum box, a small soft lead", 74.5, { -4.7f, -1.5f, 0.5f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kDog, "my old man 마이 올드 맨 strum 스트럼 dry close 가까운 drum machine lead folk 포크 father").c_str());
        m.instrument();
        const auto box = m.add (0, 0, "filter.acoustic-mic", { { "type", 0 }, { "bass", -4 }, { "middle", 3 }, { "middleFreq", 900 }, { "treble", -6 } });
        const auto hold = m.add (0, 1, "dynamics.fet-limiter", { { "input", 5 }, { "attack", 5 }, { "release", 6 }, { "mix", 70 } });
        const auto lead = m.spare (0, 2, "amp.pentode-tweed-15", { { "volume", 4 }, { "tone", 6 } });
        const auto cone = m.spare (0, 3, "cab.plain-110");
        const auto wave = m.spare (0, 4, "modulation.compact-chorus", { { "rate", 4.5f }, { "depth", 6 }, { "blend", 50 } });
        const auto closet = m.add (0, 6, "reverb.near-air", { { "size", 0 }, { "shape", -30 }, { "mix", 11 } });
        m.song ("Strum", "Pressed", { set (hold, { { "input", 7 } }) }, "Small Lead", { on (lead), on (cone), on (wave), set (closet, { { "size", 2 }, { "mix", 24 } }) });
        m.macro (1, hold, "input", 3, 8); m.macro (2, box, "middle"); m.macro (3, closet, "mix", 0, 40); m.macro (4, wave, "depth");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Baby You're Out", "Bouncing acoustic, twelve strings in the glare", 93, { -2.6f, -0.2f, 1.2f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kDog, "baby you're out baby youre out 베이비 유어 아웃 twelve string 12-string 12현 bounce sunny strum 스트럼 pop").c_str());
        m.instrument();
        const auto box = m.add (0, 0, "filter.acoustic-shimmer", { { "mode", 0 }, { "body", 5 }, { "top", 6 }, { "shimmer", 3 } });
        const auto twelve = m.add (0, 1, "pitch.twelve", { { "blend", 40 }, { "spread", 20 }, { "detune", 11 } });
        const auto desk = m.add (0, 2, "drive.velvet", { { "bass", 2 }, { "treble", 4 }, { "volume", 6 } });
        const auto lag = m.spare (0, 4, "delay.doubler", { { "time1", 0 }, { "time", 36 }, { "wow1", 5 }, { "wow2", 30 }, { "vol2", -3 } });
        const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.6f }, { "level", 16 } });
        m.song ("Six and a Few", "All Twelve", { set (twelve, { { "blend", 85 } }) }, "Glare", { on (lag), set (twelve, { { "blend", 100 }, { "treble", 5 } }), set (room, { { "level", 30 }, { "time", 1.2f } }) });
        m.macro (1, twelve, "blend"); m.macro (2, box, "body"); m.macro (3, room, "level", 0, 45); m.macro (4, desk, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "For the First Time", "Keys: soft electric piano in a slow glow", 76, { -0.2f, 1.1f, -1 });
        m.tags (words ("chords", kDog, "for the first time 포 더 퍼스트 타임 electric piano 일렉트릭 피아노 keys 건반 synth soft glow slow 느린 love song").c_str());
        const auto tines = m.synth ("synth.six-op", -2, { { "sound", 2 }, { "modulation", 70 }, { "detune", 5 }, { "release", 1.4f }, { "velocity", 90 } });
        const auto glow = m.add (0, 1, "modulation.three-line-chorus", { { "rate", 0.4f }, { "mix", 45 }, { "lfo", 0 } });
        const auto deck = m.add (0, 2, "texture.squeezed-cylinder", { { "blend", 30 }, { "speed", 0.7f }, { "depth", 40 }, { "squeeze", 40 }, { "level", 0 } });
        const auto space = m.add (0, 6, "reverb.era-rack", { { "mode", 6 }, { "decay", 2.6f }, { "mix", 22 } });
        m.song ("Glow", "Refrain", { set (tines, { { "modulation", 100 } }), set (glow, { { "mix", 60 } }) }, "Late Light", { set (tines, { { "modulation", 45 }, { "release", 2.4f } }), set (deck, { { "blend", 60 } }), set (space, { { "mix", 40 }, { "decay", 5 } }) });
        m.macro (1, tines, "modulation", 20, 160); m.macro (2, glow, "mix"); m.macro (3, space, "mix", 0, 55); m.macro (4, deck, "depth");
        all.push_back (m.done());
    }
    {   // Both parts are played at once: the box on one side, on the other the same hand through a muted electric.
        Make m (reg, g, "One Another", "Brushed acoustic, a muted electric beside it", 105, { -7.4f, 0.8f, 2.2f });
        m.tags (words ("guitar 기타 acoustic electric 통기타 어쿠스틱", kDog, "one another 원 어나더 brush strum two guitars muted 뮤트 groove 그루브 soft rock 70s").c_str());
        m.instrument (0, -0.35f);
        m.path (1, -2, 0.4f);
        const auto box = m.add (0, 0, "filter.body-blend", { { "type", 0 }, { "resonance", 35 }, { "tone", 8 } });
        m.add (0, 1, "dynamics.rising-slope", { { "amount", 3 } });
        const auto room = m.add (0, 6, "reverb.warm-room", { { "time", 0.5f }, { "level", 14 } });
        m.link (0, 0, 1);
        const auto beside = m.add (1, 0, "utility.volume", { { "position", 70 } });
        m.add (1, 1, "dynamics.hard-gate", { { "open", -38 }, { "close", -44 }, { "hold", 60 }, { "decay", 90 } });
        const auto amp = m.add (1, 2, "amp.velvet-low-gain", { { "gain", 4 }, { "treble", 4 }, { "middle", 6 }, { "bass", 5 } });
        m.add (1, 3, "cab.plain-112");
        const auto sway = m.add (1, 4, "modulation.mirror-chorus", { { "rate", 1 }, { "depth", 60 }, { "mix", 40 } });
        m.add (1, 6, "reverb.warm-room", { { "time", 0.5f }, { "level", 18 } });
        m.song ("Side by Side", "Refrain", { set (beside, { { "position", 100 } }), set (sway, { { "mix", 60 } }) }, "Electric Alone", { set (beside, { { "position", 100 } }), set (amp, { { "gain", 5.5f } }), lift (room, -8), set (sway, { { "depth", 85 } }) });
        m.macro (1, beside, "position"); m.macro (2, sway, "mix"); m.macro (3, room, "level", 0, 45); m.macro (4, box, "resonance");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Sister", "A sketch: one acoustic, mono and very near", 63, { -3.4f, 0.6f, 0.4f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kDog, "sister 시스터 short 짧은 곡 sketch mono 모노 near 가까운 fingers 핑거 quiet dictaphone memo").c_str());
        m.instrument();
        const auto box = m.add (0, 0, "filter.acoustic-recast", { { "body", 62 }, { "low", -12 }, { "high", -8 } });
        const auto memo = m.add (0, 1, "texture.curiosity-cabinet", { { "engine", 1 }, { "bandwidth", 62 }, { "modulation", 20 }, { "destruct", 12 }, { "vary", 20 }, { "mix", 80 } });
        const auto grip = m.add (0, 2, "dynamics.photo-sustain", { { "sustain", 4 } });
        const auto room = m.add (0, 6, "reverb.motion-room", { { "decay", 0.3f }, { "mix", 6 } });
        m.song ("Sketch", "Clean Copy", { off (memo), set (box, { { "low", 0 }, { "high", 6 } }) }, "Found Tape", { set (memo, { { "bandwidth", 32 }, { "modulation", 45 }, { "mix", 100 } }), set (room, { { "mix", 16 } }) });
        m.macro (1, memo, "bandwidth"); m.macro (2, memo, "modulation"); m.macro (3, room, "mix", 0, 30); m.macro (4, grip, "sustain");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Dreams from Yesterday", "Soft bossa chords that flicker like heat", 98, { -4.8f, 0.2f, 1.1f });
        m.tags (words ("guitar 기타 electric", kDog, "dreams from yesterday 드림스 프롬 예스터데이 bossa 보사노바 lounge soft vibrato 비브라토 jazz chords 재즈 코드 mellow dream").c_str());
        m.instrument();
        const auto dark = m.add (0, 0, "filter.eq-tilt", { { "tilt", -2.5f }, { "center", 800 } });
        const auto amp = m.add (0, 1, "amp.smooth-lead-100", { { "volume", 4 }, { "voicing", 0 }, { "treble", 4.5f }, { "middle", 5.5f }, { "bass", 5 } });
        m.add (0, 2, "cab.swing-112");
        const auto heat = m.add (0, 3, "modulation.crooked-wave", { { "offset", 12 }, { "speed", 4.4f }, { "depth", 28 }, { "mix", 50 }, { "wave", 2 }, { "tone", 0 }, { "spread", 40 } });
        const auto tank = m.add (0, 6, "reverb.combo-spring", { { "time", 1.8f }, { "level", 24 }, { "tone", -12 } });
        m.song ("Lounge", "Refrain", { set (heat, { { "depth", 45 }, { "mix", 60 } }) }, "Mirage", { set (dark, { { "tilt", 0 } }), set (heat, { { "depth", 80 }, { "mix", 100 }, { "speed", 3 } }), set (tank, { { "level", 40 } }) });
        m.macro (1, heat, "depth"); m.macro (2, dark, "tilt"); m.macro (3, tank, "level", 0, 55); m.macro (4, amp, "volume", 2.5f, 7);
        all.push_back (m.done());
    }
    {   // The reed is made from the strings: an octave up, squeezed and nasal, with a hand that shakes.
        Make m (reg, g, "A Wolf Who Wears Sheeps Clothes", "Brisk strum with a reed blowing over it", 115, { -4.1f, -0.6f, 0.5f });
        m.tags (words ("guitar 기타 acoustic 통기타 어쿠스틱", kDog, "a wolf who wears sheeps clothes sheep's clothing 울프 후 웨어스 쉽스 클로즈 harmonica 하모니카 strum 스트럼 folk 포크 country brisk").c_str());
        m.instrument();
        m.path (1, -6);
        const auto box = m.add (0, 0, "filter.guitar-recast", { { "type", 5 }, { "body", 42 }, { "high", 12 } });
        m.add (0, 1, "dynamics.ota-blend", { { "blend", 55 }, { "speed", 2 } });
        const auto room = m.add (0, 6, "reverb.small-space", { { "wet", 1.8f }, { "decay", 0.5f } });
        m.link (0, 0, 1);
        const auto blow = m.add (1, 0, "utility.volume", { { "position", 0 } });
        m.add (1, 1, "pitch.choir-stack", { { "dry", 10 }, { "oct1", 0 }, { "up1", 100 }, { "attack", 60 }, { "cutoff", 6000 } });
        m.add (1, 2, "drive.paper-horn", { { "drive", 22 }, { "center", 1700 }, { "width", 1.4f } });
        const auto hand = m.add (1, 3, "modulation.studio-tremolo", { { "rate", 5.8f }, { "depth", 45 }, { "wave", 0 } });
        m.add (1, 5, "delay.slide", { { "time", 105 }, { "sustain", 1.5f }, { "mix", 30 } });
        m.song ("Strum", "Reed", { set (blow, { { "position", 100 } }) }, "Hand Shakes", { set (blow, { { "position", 100 } }), set (hand, { { "depth", 85 }, { "rate", 6.8f } }), set (room, { { "wet", 3 } }) });
        m.macro (1, blow, "position"); m.macro (2, hand, "depth"); m.macro (3, room, "wet", 0, 5); m.macro (4, box, "body");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "One More Love Song", "Keys: an upright piano with felt and dust", 70.5, { -4.5f, -0.1f, 0.1f });
        m.tags (words ("chords", kDog, "one more love song 원 모어 러브 송 piano 피아노 upright keys 건반 ballad 발라드 slow 느린 tape sad").c_str());
        const auto felt = m.synth ("synth.attack-and-air", -4, { { "sound", 2 }, { "cutoff", -6 }, { "tone-balance", 10 }, { "eq-high", -2 }, { "velocity", 85 }, { "lfo-rate", 0.9f }, { "lfo-depth", 4 }, { "lfo-delay", 0 }, { "chorus", 1 }, { "reverb", 1 } });
        const auto dust = m.add (0, 1, "texture.little-four-track", { { "wow", 26 }, { "flutter", 18 }, { "dropouts", 0 }, { "crinkle", 12 }, { "squeeze", 55 }, { "noise", 0 }, { "lowpass", 4600 } });
        const auto room = m.add (0, 5, "reverb.echo-chamber", { { "decay", 1.1f }, { "mix", 15 } });
        m.song ("Upright", "Refrain", { set (felt, { { "cutoff", 4 } }), set (room, { { "mix", 22 } }) }, "Dust", { set (dust, { { "wow", 62 }, { "lowpass", 2600 }, { "crinkle", 30 } }), set (room, { { "mix", 30 }, { "decay", 2.4f } }) });
        m.macro (1, felt, "cutoff", -30, 20); m.macro (2, dust, "wow"); m.macro (3, room, "mix", 0, 45);
        all.push_back (m.done());
    }
    {   // The last scene does not end by itself: let go and the machine goes on for a while. The pedal decides how long.
        Make m (reg, g, "Moonlight on the River", "Long slow chords that end in a flood of echo", 70, { -8.1f, 0.3f, -1.7f });
        m.tags (words ("guitar 기타 electric", kDog, "moonlight on the river 문라이트 온 더 리버 slow 느린 long echo 에코 delay 딜레이 flood noise self oscillation 자가발진 psychedelic epic outro").c_str());
        m.instrument();
        const auto calm = m.add (0, 0, "dynamics.vca-sustain", { { "sustain", 4 }, { "attack", 4 } });
        const auto amp = m.add (0, 1, "amp.wide-tweed", { { "volumeb", 3.8f }, { "tone", 5 } });
        m.add (0, 2, "cab.ranch-112");
        const auto sway = m.add (0, 3, "modulation.voices-chorus", { { "voices", 0 }, { "rate", 0.9f }, { "depth", 50 }, { "mix", 38 } });
        const auto flood = m.add (0, 5, "delay.spiral-echo", { { "delay", 430 }, { "shift", 1.2f }, { "feedback", 34 }, { "mix", 22 }, { "highcut", 3600 }, { "drive", 8 } });
        const auto river = m.add (0, 7, "reverb.motion-hall", { { "decay", 3.4f }, { "mix", 20 } });
        m.song ("Moonlight", "Refrain", { set (sway, { { "mix", 55 } }), set (flood, { { "mix", 30 }, { "feedback", 48 } }) }, "Flood", { set (flood, { { "feedback", 88 }, { "mix", 48 }, { "shift", -2.8f } }), set (river, { { "mix", 34 }, { "decay", 7 } }) });
        m.macro (1, flood, "feedback", 0, 96); m.macro (2, flood, "mix", 0, 60); m.macro (3, river, "mix", 0, 55); m.macro (4, amp, "volumeb", 2.5f, 7); m.macro (5, calm, "sustain"); m.pedal (flood, "feedback", 20, 96);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Watching Him Fade Away", "Keys: one old organ, hardly breathing", 69.5, { 2.9f, 0.8f, 1.7f });
        m.tags (words ("pad", kDog, "watching him fade away 워칭 힘 페이드 어웨이 organ 오르간 keys 건반 slow 느린 quiet sad 슬픈 closing 마지막 곡 alone").c_str());
        const auto organ = m.synth ("synth.six-op", -5, { { "sound", 7 }, { "modulation", 45 }, { "release", 1.6f }, { "attack", 2.5f }, { "velocity", 40 }, { "lfo-speed", 0.7f } });
        const auto lid = m.add (0, 1, "filter.slope-cut", { { "hpFreq", 70 }, { "lpFreq", 2100 } });
        const auto breath = m.add (0, 2, "modulation.studio-tremolo", { { "rate", 1.1f }, { "depth", 16 }, { "wave", 0 } });
        const auto hall = m.add (0, 6, "reverb.loose-coil", { { "wet", 2 }, { "length", 6 }, { "tone", 3 } });
        m.song ("Alone", "A Little Light", { set (lid, { { "lpFreq", 4200 } }) }, "Fading", { set (lid, { { "lpFreq", 900 } }), set (breath, { { "depth", 45 }, { "rate", 0.6f } }), set (hall, { { "wet", 4.5f } }) });
        m.macro (1, lid, "lpFreq", 400, 9000); m.macro (2, breath, "depth"); m.macro (3, hall, "wet", 0, 7); m.macro (4, organ, "modulation", 0, 120);
        all.push_back (m.done());
    }
}

void laterRecords (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "The Way You'd Love Her", "Clean chords, a sweet lead that slides about", 92, { -7.1f, 0.4f, 3 });
        m.tags (words ("guitar 기타 electric", kAnother, "the way you'd love her the way youd love her 더 웨이 유드 러브 허 lead 리드 sweet melody 멜로디 chorus 코러스 clean 클린 slide").c_str());
        m.instrument();
        const auto sing = m.add (0, 0, "dynamics.pedal-voices", { { "voice", 4 }, { "sustain", 45 }, { "attack", 55 } });
        const auto amp = m.add (0, 1, "amp.transistor-chorus-120", { { "volume", 1.8f }, { "treble", 5.5f }, { "bass", 4.5f }, { "chorus", 2 }, { "chorusSpeed", 4.5f }, { "chorusDepth", 5 } });
        m.add (0, 2, "cab.solid-212");
        const auto slip = m.spare (0, 3, "modulation.studio-vibrato", { { "rate", 5 }, { "depth", 26 }, { "rise", 0.5f }, { "colour", 20 } });
        const auto echo = m.spare (0, 5, "delay.dusk", { { "time", 240 }, { "intensity", 3.4f }, { "mix", 24 }, { "noise", 0 } });
        const auto plate = m.add (0, 6, "reverb.studio-plate", { { "decay", 1.3f }, { "mix", 14 } });
        m.song ("Chords", "Refrain", { set (amp, { { "chorusDepth", 7.5f } }), set (plate, { { "mix", 22 } }) }, "Sweet Lead", { on (slip), on (echo), set (sing, { { "sustain", 75 } }), set (amp, { { "chorus", 1 } }) });
        m.macro (1, amp, "chorusDepth"); m.macro (2, slip, "depth"); m.macro (3, echo, "mix", 0, 45); m.macro (4, plate, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Another One", "Keys: thin, lonely strings a little off pitch", 74, { -3.4f, -2.4f, -1.2f });
        m.tags (words ("chords", kAnother, "another one 어나더 원 synth keys 신스 건반 string machine 스트링 thin lonely 외로운 ballad 발라드 wobble").c_str());
        const auto thin = m.synth ("synth.dco-six", 1, { { "frequency", 2400 }, { "resonance", 1 }, { "envelope", 1 }, { "saw", 1 }, { "pulse", 0 }, { "sub", 0 }, { "high-pass", 2 }, { "attack", 0.06f }, { "sustain", 9 }, { "release", 0.6f }, { "chorus", 2 } });
        const auto astray = m.add (0, 1, "modulation.chewed-tape", { { "flutter", 40 }, { "feedback", 0 }, { "distortion", 12 }, { "dropouts", 0 }, { "speed", 0.8f }, { "mix", 80 } });
        const auto lid = m.add (0, 2, "filter.eq-twinshelf", { { "lowGain", 3 }, { "lowFreq", 300 }, { "highGain", -4 }, { "highFreq", 4000 } });
        const auto space = m.add (0, 6, "reverb.repeat-haze", { { "decay", 2.2f }, { "mix", 16 }, { "predelay", 90 } });
        m.song ("Lonely", "Refrain", { set (thin, { { "sub", 4 }, { "high-pass", 1 } }) }, "Losing Pitch", { set (astray, { { "flutter", 80 }, { "speed", 0.5f } }), set (space, { { "mix", 30 }, { "decay", 4 } }) });
        m.macro (1, astray, "flutter"); m.macro (2, thin, "frequency", 400, 9000); m.macro (3, space, "mix", 0, 45); m.macro (4, lid, "highGain", -12, 6);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "No Other Heart", "Warm rolling chords, a flanger asleep on top", 94, { -3.8f, 0.7f, 1.1f });
        m.tags (words ("guitar 기타 electric", kAnother, "no other heart 노 아더 하트 flanger 플랜저 chords 코드 warm 따뜻한 rolling clean 클린 mellow").c_str());
        m.instrument();
        const auto asleep = m.add (0, 0, "modulation.glass-flanger", { { "rate", 1.2f }, { "range", 5 }, { "color", 2.5f }, { "blend", 42 } });
        const auto amp = m.add (0, 1, "amp.modern-tweed-15", { { "volumeb", 3.6f }, { "tone", 5 } });
        m.add (0, 2, "cab.cream-112");
        const auto tape = m.spare (0, 4, "delay.ferric", { { "time", 320 }, { "feedback", 28 }, { "mix", 14 }, { "wow", 60 }, { "spring", 10 } });
        const auto room = m.add (0, 6, "reverb.deep-room", { { "mode", 1 }, { "decay", 1.1f }, { "mix", 18 } });
        m.song ("Rolling", "Refrain", { set (asleep, { { "color", 5 }, { "blend", 52 } }) }, "Tape Lead", { on (tape), set (asleep, { { "matrix", 1 }, { "range", 7 } }), set (amp, { { "volumeb", 5 } }) });
        m.macro (1, asleep, "color"); m.macro (2, asleep, "rate"); m.macro (3, room, "mix", 0, 40); m.macro (4, tape, "mix", 0, 35);
        all.push_back (m.done());
    }
    {   // So little happens that every noise counts. The gate keeps the pauses empty.
        Make m (reg, g, "Nobody", "Three notes, a long pause, three notes", 75, { -4.6f, -1, 0.3f });
        m.tags (words ("guitar 기타 electric", kCowboy, "nobody 노바디 sparse 여백 slow 느린 bare minimal tremolo 트레몰로 dry quiet cowboy western").c_str());
        m.instrument();
        const auto still = m.add (0, 0, "dynamics.two-step-expander", { { "threshold", -50 }, { "amount", 0 } });
        const auto amp = m.add (0, 1, "amp.black-panel-12", { { "volume", 3.4f }, { "treble", 5 }, { "bass", 5 } });
        m.add (0, 2, "cab.studio-110");
        const auto lean = m.add (0, 3, "modulation.trem-pan", { { "mode", 2 }, { "rate", 0.9f }, { "depth", 35 } });
        const auto dark = m.add (0, 6, "reverb.deep-room", { { "mode", 4 }, { "decay", 0.8f }, { "mix", 14 } });
        const auto dusk = m.spare (0, 5, "delay.murk", { { "time", 400 }, { "feedback", 25 }, { "mix", 26 }, { "tone", -45 }, { "drift", 1 } });
        m.song ("Three Notes", "Chords", { set (lean, { { "depth", 15 } }), set (dark, { { "mix", 22 } }) }, "Prairie Night", { on (dusk), set (lean, { { "depth", 70 } }), set (dark, { { "mix", 34 }, { "decay", 2.6f } }) });
        m.macro (1, lean, "depth"); m.macro (2, dark, "mix", 0, 50); m.macro (3, amp, "volume", 2, 6.5f); m.macro (4, still, "threshold", -75, -30);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Heart to Heart", "Bass: a few soft notes with much around them", 75, { -1.7f, 0.7f, 1.4f });
        m.plays (Plays::bass, "finger");
        m.tags (words ("bass 베이스", kCowboy, "heart to heart 하트 투 하트 bass guitar soft 부드러운 thumb finger 핑거 sparse slow 느린 r&b groove 저음").c_str());
        m.instrument();
        const auto hold = m.add (0, 0, "dynamics.vari-mu", { { "threshold", 5 }, { "output", 4 }, { "time", 2 } });
        const auto wool = m.add (0, 1, "filter.eq-bass4", { { "low", 3 }, { "lowMid", -2 }, { "highMid", -4 }, { "high", -8 } });
        m.add (0, 2, "amp.silver-panel-bass", { { "channel", 0 }, { "volume", 3.8f }, { "bass", 5.5f }, { "treble", 4 } });
        m.add (0, 3, "cab.plain-b115");
        const auto lean = m.spare (0, 4, "modulation.studio-vibrato", { { "rate", 1.2f }, { "depth", 14 }, { "colour", 0 } });
        const auto air = m.add (0, 6, "reverb.near-air", { { "size", 0 }, { "mix", 8 }, { "lowcut", 220 } });
        m.song ("Soft", "Clearer", { set (wool, { { "highMid", 1 }, { "high", -2 } }) }, "Leaning", { on (lean), set (air, { { "mix", 18 }, { "size", 2 } }) });
        m.macro (1, wool, "high"); m.macro (2, hold, "threshold", 1, 8); m.macro (3, air, "mix", 0, 30); m.macro (4, lean, "depth", 0, 60);
        all.push_back (m.done());
    }
}

// What was left of Another One: with it the record is complete.
void anotherOne (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, g, "Just to Put Me Down", "Even strum with a lead that leans back", 80, { -6.1f, -0.4f, 2.2f });
        m.tags (words ("guitar 기타 electric", kAnother, "just to put me down 저스트 투 풋 미 다운 strum 스트럼 lead 리드 long jam mellow clean 클린 relaxed").c_str());
        m.instrument();
        const auto calm = m.add (0, 0, "dynamics.fixed-slope", { { "sens", 3.5f } });
        const auto amp = m.add (0, 1, "amp.black-panel-pro", { { "volume", 3.6f }, { "treble", 5.5f }, { "bass", 4.5f } });
        m.add (0, 2, "cab.delta-112k");
        const auto lean = m.add (0, 3, "modulation.three-line-chorus", { { "rate", 0.8f }, { "mix", 34 }, { "lfo", 0 } });
        const auto back = m.spare (0, 4, "delay.reel", { { "time", 205 }, { "heads", 2 }, { "feedback", 25 }, { "mix", 22 }, { "wow", 70 } });
        const auto room = m.add (0, 6, "reverb.boxed-springs", { { "decay", 1.4f }, { "mix", 12 } });
        m.song ("Even Strum", "Refrain", { set (lean, { { "mix", 52 } }) }, "Leaning Lead", { on (back), set (calm, { { "sens", 6 } }), set (amp, { { "volume", 4.8f } }), set (room, { { "mix", 20 } }) });
        m.macro (1, lean, "mix"); m.macro (2, back, "wow"); m.macro (3, room, "mix", 0, 40); m.macro (4, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "A Heart Like Hers", "Keys: slow glassy chords, nearly standing", 73.5, { 2.6f, 1.1f, -0.3f });
        m.tags (words ("pad", kAnother, "a heart like hers 어 하트 라이크 허스 synth keys 신스 건반 slow 느린 glassy ballad 발라드 lonely night").c_str());
        const auto glass = m.synth ("synth.five-voice", -1, { { "cutoff", 900 }, { "resonance", 3 }, { "env-amount", 1.5f }, { "shape-a", 0 }, { "shape-b", 1 }, { "fine-b", 14 }, { "mix-a", 4 }, { "mix-b", 8 }, { "filter-attack", 0.4f }, { "filter-sustain", 6 }, { "amp-attack", 0.12f }, { "amp-sustain", 9 }, { "amp-release", 1.2f } });
        const auto stand = m.add (0, 1, "modulation.studio-vibrato", { { "rate", 0.8f }, { "depth", 18 }, { "colour", 0 } });
        const auto lamp = m.add (0, 2, "modulation.voices-chorus", { { "voices", 2 }, { "rate", 0.3f }, { "depth", 45 }, { "mix", 40 } });
        const auto hall = m.add (0, 6, "reverb.era-rack", { { "mode", 6 }, { "color", 1 }, { "decay", 4 }, { "mix", 26 } });
        m.song ("Standing", "Refrain", { set (glass, { { "cutoff", 1700 } }), set (lamp, { { "mix", 55 } }) }, "Falling", { set (stand, { { "depth", 55 }, { "rate", 0.35f } }), set (hall, { { "mix", 44 }, { "decay", 7 } }) });
        m.macro (1, glass, "cutoff", 250, 6000); m.macro (2, stand, "depth"); m.macro (3, hall, "mix", 0, 60); m.macro (4, lamp, "mix");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "I've Been Waiting for Her", "Jangle with a flutter in each ring", 130, { -12.4f, 0.6f, 0.1f });
        m.tags (words ("guitar 기타 electric", kAnother, "i've been waiting for her ive been waiting for her 아이브 빈 웨이팅 포 허 jangle 쟁글 flutter bright 밝은 clean 클린 pop strum").c_str());
        m.instrument();
        const auto ring = m.add (0, 0, "dynamics.ota-squash", { { "sustain", 5 }, { "attack", 3 }, { "tone", 1 } });
        const auto flutter = m.add (0, 1, "modulation.crooked-wave", { { "offset", 9 }, { "speed", 6 }, { "depth", 34 }, { "mix", 48 }, { "wave", 2 }, { "tone", 1 } });
        const auto amp = m.add (0, 2, "amp.top-boost-30", { { "volume", 3.8f }, { "treble", 6.5f }, { "bass", 3.5f }, { "cut", 2 } });
        m.add (0, 3, "cab.junior-112");
        const auto tile = m.add (0, 6, "reverb.tiled-bath", { { "decay", 0.9f }, { "mix", 14 } });
        m.song ("Ringing", "Refrain", { set (flutter, { { "depth", 55 }, { "mix", 60 } }) }, "Waiting", { set (flutter, { { "speed", 2.4f }, { "depth", 80 }, { "mix", 75 } }), set (tile, { { "mix", 28 }, { "decay", 1.8f } }) });
        m.macro (1, flutter, "depth"); m.macro (2, flutter, "speed", 0.5f, 10); m.macro (3, tile, "mix", 0, 40); m.macro (4, amp, "treble"); m.macro (5, ring, "sustain");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Without Me", "Two soft guitars that part at the end", 81, { -3.2f, 1.2f, 0.2f });
        m.tags (words ("guitar 기타 electric", kAnother, "without me 위드아웃 미 soft 부드러운 slow 느린 two guitars stereo farewell 이별 ballad clean 클린").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.velvet-low-gain", { { "gain", 3.8f }, { "treble", 4.5f }, { "middle", 5.5f }, { "bass", 5 } });
        m.add (0, 1, "cab.studio-112");
        const auto part = m.add (0, 3, "delay.doubler", { { "time1", 4 }, { "time", 42 }, { "wow1", 25 }, { "wow2", 45 }, { "sat1", 15 }, { "sat2", 30 }, { "moddepth", 30 } });
        const auto pulse = m.spare (0, 4, "modulation.neon-tremolo", { { "speed", 3.4f }, { "intensity", 5 } });
        const auto far = m.add (0, 6, "reverb.motion-plate", { { "decay", 2 }, { "mix", 16 }, { "damping", 4000 } });
        m.song ("Together", "Refrain", { on (pulse) }, "Apart", { set (part, { { "time", 130 }, { "wow2", 80 } }), set (far, { { "mix", 34 }, { "decay", 4.5f } }) });
        m.macro (1, part, "time", 10, 180); m.macro (2, part, "wow2"); m.macro (3, far, "mix", 0, 50); m.macro (4, pulse, "intensity"); m.macro (5, amp, "gain", 2, 6.5f);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "My House by the Water", "Keys: an organ at dusk, waves underneath", 51, { 3.1f, 0.8f, 1.2f });
        m.tags (words ("pad", kAnother, "my house by the water 마이 하우스 바이 더 워터 organ 오르간 keys 건반 water 물 waves 파도 instrumental 연주곡 closing 마지막 곡 ambient dusk").c_str());
        m.path (1, -9);
        const auto dusk = m.synth ("synth.eight-drones", -6, { { "keys", 2 }, { "source12", 1 }, { "source34", 1 }, { "source56", 1 }, { "source78", 1 }, { "sharp12", 1.5f }, { "sharp34", 1.5f }, { "sharp56", 1.5f }, { "sharp78", 1.5f }, { "fast", 3 }, { "delaymix", 1 }, { "feedback", 0 }, { "drivemix", 0 } });
        const auto lid = m.add (0, 1, "filter.slope-cut", { { "hpFreq", 80 }, { "lpFreq", 2400 } });
        const auto jetty = m.add (0, 6, "reverb.combo-spring", { { "time", 2.4f }, { "level", 24 } });
        m.link (2, 0, 1);
        const auto door = m.add (1, 2, "utility.volume", { { "position", 45 } });
        const auto tide = m.add (1, 3, "modulation.studio-tremolo", { { "rate", 0.14f }, { "depth", 90 }, { "wave", 0 } });
        m.add (1, 5, "reverb.night-drift", { { "mode", 2 }, { "decay", 8 }, { "mix", 95 }, { "depth", 80 } });
        m.song ("Dusk", "Lamp On", { set (lid, { { "lpFreq", 4800 } }) }, "Waves", { set (door, { { "position", 100 } }), set (tide, { { "rate", 0.24f } }), set (lid, { { "lpFreq", 1500 } }), set (jetty, { { "level", 36 } }) });
        m.macro (1, lid, "lpFreq", 500, 9000); m.macro (2, door, "position"); m.macro (3, jetty, "level", 0, 55); m.macro (4, dusk, "sharp12", 0, 6);
        all.push_back (m.done());
    }
}
} // namespace mac_songs

void macDeMarcoSongs (const mr::Registry& registry, std::vector<StarterRig>& all)
{
    mac_songs::two (registry, all);
    mac_songs::saladDays (registry, all);
    mac_songs::thisOldDog (registry, all);
    mac_songs::laterRecords (registry, all);
    mac_songs::anotherOne (registry, all);
}
