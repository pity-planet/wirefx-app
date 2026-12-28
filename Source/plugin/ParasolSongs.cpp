// Presets after songs of the South Korean band Parasol. RigMaker.h explains how a rig is written.
//
// What is published was looked up on 2026-12-27: the records with their tracks (the band's own pages) and one review, which hears a
// laid-back, stripped-down jangle with roots in the psychedelic music of the sixties and seventies, an acoustic guitar in "Hiking Club",
// a quicker "Pillow and Ceiling" and a title song that slows down and speeds up. Nothing is published about guitars, amplifiers or
// pedals. So the sounds are our own guess: small old amps, springs, tremolo, a little tape and now and then a fuzz. So are the tempos.

#include "RigMaker.h"

void parasolSongs (const mr::Registry&, std::vector<StarterRig>&);

namespace parasol
{
using namespace rigs;
constexpr const char* kBand = "Parasol";
std::string words (const char* record, const char* more, const char* played = "guitar electric 기타 일렉") { return std::string (more) + " " + played + " parasol 파라솔 밴드 파라솔 지윤해 김나은 정원진 korea korean k-indie 한국 인디 psychedelic 사이키델릭 jangle 쟁글 60s 70s " + record; }
const char* const kFirst = "parasol ep 2014", * const kSomeday = "someday 언젠가 그 날이 오면 2015", * const kNothing = "a nothing 아무것도 아닌 사람 2017";

void songs (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, kBand, "Suddenly", "Slow jangle with a spring behind every chord", 84, {});
        m.tags (words (kFirst, "suddenly 마침 clean 클린 spring 스프링 slow chords 코드").c_str());
        m.instrument();
        const auto amp = m.add (0, 1, "amp.pentode-15", { { "volume", 3.6f }, { "cut", 4 } });
        m.add (0, 2, "cab.chapel-112");
        const auto sway = m.spare (0, 3, "modulation.valve-bias-tremolo", {});
        const auto spring = m.add (0, 5, "reverb.brown-tank", { { "dwell", 4 }, { "mixer", 3 }, { "tone", 5 }, { "decay", 2.8f } });
        m.song ("Chords", "Swaying", { on (sway) }, "Long Outro", { on (sway), set (amp, { { "volume", 4.6f } }), set (spring, { { "mixer", 4.6f }, { "decay", 3.8f } }) });
        m.macro (1, spring, "mixer", 0, 7); m.macro (2, amp, "volume", 2, 7); m.macro (3, sway, "intensity");
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Pretend", "Bright careless strum, nearly dry", 118, {});
        m.tags (words (kFirst, "pretend 뭐 좀 한 것처럼 strum 스트럼 bright dry upbeat").c_str());
        m.instrument();
        const auto grit = m.spare (0, 0, "drive.pebble", { { "distortion", 2 } });
        const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 3.2f }, { "treble", 5.5f }, { "bass", 3.5f }, { "cut", 4 } });
        m.add (0, 2, "cab.chapel-212");
        const auto room = m.add (0, 5, "reverb.near-air", { { "mix", 16 } });
        m.song ("Strum", "Refrain", { on (grit) }, "Loose", { on (grit), set (amp, { { "volume", 4.4f } }), set (room, { { "mix", 26 } }) });
        m.macro (1, amp, "volume", 2, 8); m.macro (2, grit, "distortion", 0, 8); m.macro (3, room, "mix", 0, 45);
        all.push_back (m.done());
    }
    {   // Named for the song, not for the pedal.
        Make m (reg, kBand, "Drive", "Steady cruising chords with a tape echo", 104, {});
        m.tags (words (kFirst, "drive 드라이브 cruise tape echo 테이프 에코 delay 딜레이 steady clean").c_str());
        m.instrument();
        const auto amp = m.add (0, 1, "amp.black-panel-12", { { "volume", 3.6f }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.studio-112");
        const auto echo = m.add (0, 4, "delay.longbucket", { { "time", 288 }, { "feedback", 2.6f }, { "blend", 2 }, { "mod", 2 } });
        const auto spring = m.add (0, 5, "reverb.combo-spring", { { "time", 2 }, { "level", 16 }, { "lowcut", 180 } });
        m.song ("Cruise", "Open Road", { set (echo, { { "blend", 3 } }), set (spring, { { "level", 24 } }) }, "Night", { set (echo, { { "blend", 4 }, { "feedback", 4.4f } }), set (spring, { { "level", 32 }, { "time", 3 } }) });
        m.macro (1, echo, "blend", 0, 6); m.macro (2, spring, "level", 0, 50); m.macro (3, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Pan", "A lean riff that turns in a slow phaser", 96, {});
        m.tags (words (kFirst, "pan 판 riff 리프 phaser 페이저 lean groove").c_str());
        m.instrument();
        const auto amp = m.add (0, 1, "amp.pocket-tweed", { { "volume", 3.8f } });
        const auto turn = m.add (0, 2, "modulation.amber-phaser", { { "speed", 1.4f } });
        m.add (0, 3, "cab.tweed-112");
        const auto fuzz = m.spare (0, 0, "fuzz.tongs", {});
        const auto room = m.add (0, 5, "reverb.off-mic", { { "time", 0.7f }, { "level", 24 } });
        m.song ("Riff", "Plain", { off (turn) }, "Fuzz", { on (fuzz), set (room, { { "level", 32 } }) });
        m.macro (1, turn, "speed", 0, 6); m.macro (2, amp, "volume", 2, 7); m.macro (3, room, "level", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "The Bait", "Dark little line, then it bites", 100, {});
        m.tags (words (kSomeday, "the bait 미끼 dark fuzz 퍼즈 line bite psych").c_str());
        m.instrument();
        const auto bite = m.spare (0, 0, "fuzz.bellows", {});
        const auto amp = m.add (0, 1, "amp.charlie-18", { { "volume", 3.6f }, { "tone", 4.5f } });
        m.add (0, 2, "cab.swing-112");
        const auto echo = m.spare (0, 4, "delay.orbit", { { "time", 300 }, { "intensity", 2.4f }, { "mix", 20 } });
        const auto spring = m.add (0, 5, "reverb.combo-spring", { { "time", 2.2f }, { "level", 18 }, { "lowcut", 180 } });
        m.song ("Line", "Bite", { on (bite) }, "Swirl", { on (bite), on (echo), set (spring, { { "level", 26 } }) });
        m.macro (1, amp, "volume", 2, 7); m.macro (2, echo, "mix", 0, 45); m.macro (3, spring, "level", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Your Posture", "Half-muted chords, a shy wah", 92, {});
        m.tags (words (kSomeday, "your posture 너의 자세 wah 와우 muted 뮤트 rhythm shy").c_str());
        m.instrument();
        const auto wah = m.spare (0, 0, "filter.wah-cube", { { "position", 4.6f }, { "mix", 80 } });
        const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 3.6f }, { "treble", 5 }, { "bass", 4 } });
        m.add (0, 2, "cab.delta-112k");
        const auto room = m.add (0, 5, "reverb.warm-room", { { "time", 0.8f }, { "level", 20 }, { "lowcut", 180 } });
        m.song ("Muted", "Open", { set (room, { { "level", 28 } }) }, "Wah", { on (wah) });
        m.macro (1, wah, "position"); m.macro (2, amp, "volume", 2, 7); m.macro (3, room, "level", 0, 45); m.pedal (wah, "position");
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Sitting on a Broken Chair", "Lopsided clean chords through a slow wave", 80, {});
        m.tags (words (kSomeday, "sitting on a broken chair 부러진 의자에 앉아서 tremolo 트레몰로 vibrato 비브라토 clean slow").c_str());
        m.instrument();
        const auto amp = m.add (0, 1, "amp.pentode-tweed-15", { { "volume", 3.4f } });
        const auto wave = m.add (0, 2, "modulation.lamplight-vibe", { { "speed", 1.6f }, { "intensity", 4.5f }, { "spread", 50 } });
        m.add (0, 3, "cab.ranch-112");
        const auto spring = m.add (0, 5, "reverb.brown-tank", { { "dwell", 4.5f }, { "mixer", 3 }, { "tone", 4.5f }, { "decay", 3 } });
        m.song ("Lopsided", "Straight", { off (wave) }, "Falling Over", { set (wave, { { "intensity", 7.5f }, { "speed", 2.6f } }), set (spring, { { "mixer", 4.6f } }) });
        m.macro (1, wave, "intensity"); m.macro (2, wave, "speed", 0, 6); m.macro (3, spring, "mixer", 0, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Billy", "Lazy bent notes over open strings", 88, {});
        m.tags (words (kSomeday, "billy 빌리 lead 리드 lazy bend slide 슬라이드 clean edge").c_str());
        m.instrument();
        const auto push = m.spare (0, 0, "drive.gravel", { { "gain", 3 } });
        const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 3.6f }, { "treble", 5 }, { "middle", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.broad-410");
        const auto echo = m.add (0, 4, "delay.dusk", { { "time", 340 }, { "intensity", 2.4f }, { "mix", 12 } });
        const auto spring = m.add (0, 5, "reverb.combo-spring", { { "time", 2.4f }, { "level", 20 }, { "lowcut", 180 } });
        m.song ("Open Strings", "Bent Lead", { on (push), set (echo, { { "mix", 20 } }) }, "Both Ends", { on (push), set (amp, { { "volume", 4.6f } }), set (spring, { { "level", 32 } }) });
        m.macro (1, push, "gain", 0, 8); m.macro (2, echo, "mix", 0, 45); m.macro (3, spring, "level", 0, 50);
        all.push_back (m.done());
    }
    {   // Nearly seven minutes: it starts with next to nothing and ends in a storm.
        Make m (reg, kBand, "Rotten Milk", "Starts with nearly nothing, ends in a storm", 78, {});
        m.tags (words (kSomeday, "rotten milk 친구 long build 빌드업 fuzz 퍼즈 storm psych jam 잼").c_str());
        m.instrument();
        const auto storm = m.spare (0, 0, "fuzz.tuff", { { "sustain", 5 }, { "tone", 5 } });
        const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 3.4f }, { "treble", 5 }, { "middle", 5.5f }, { "bass", 4.5f } });
        m.add (0, 2, "cab.head-412");
        const auto whirl = m.spare (0, 3, "modulation.lamplight-vibe", { { "speed", 2.4f }, { "intensity", 6 }, { "spread", 70 } });
        const auto echo = m.add (0, 4, "delay.orbit", { { "time", 420 }, { "intensity", 2.6f }, { "mix", 16 } });
        const auto hall = m.add (0, 5, "reverb.mellow-hall", { { "time", 2.2f }, { "level", 22 } });
        m.song ("Nearly Nothing", "Turning", { on (whirl), set (echo, { { "mix", 24 } }) }, "Storm", { on (storm), on (whirl), lift (amp, -11), set (hall, { { "level", 32 } }) });      // the vibe behind it would be driven into its stops by the fuzz and sink by 12 dB within seconds
        m.macro (1, echo, "mix", 0, 45); m.macro (2, storm, "sustain"); m.macro (3, whirl, "speed", 0, 7); m.macro (4, amp, "volumeb", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Someday", "A short, quiet goodbye on one guitar", 72, {});
        m.tags (words (kSomeday, "someday 언젠가 그 날이 오면 quiet ballad 발라드 clean 클린 soft").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 3 } });
        const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 3.2f }, { "treble", 4.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.delta-112k");
        const auto worn = m.spare (0, 3, "texture.twin-decks", { { "saturation", 20 }, { "blend", 0 }, { "wobble", 24 } });
        const auto room = m.add (0, 5, "reverb.stairwell", { { "decay", 1.6f }, { "mix", 16 } });
        m.song ("Quiet", "Nearer", { set (room, { { "mix", 9 } }) }, "Old Tape", { on (worn), set (room, { { "mix", 26 } }) });
        m.macro (1, room, "mix", 0, 45); m.macro (2, worn, "wobble", 0, 70); m.macro (3, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
    {   // The song slows down and speeds up; the three scenes grow with it.
        Make m (reg, kBand, "A Nothing", "Calm waltz, then faster and rougher", 92, {});
        m.tags (words (kNothing, "a nothing 아무것도 아닌 사람 waltz 왈츠 build crunch 크런치 clean title track").c_str());
        m.instrument();
        const auto push = m.spare (0, 0, "drive.linen", { { "boost", 3.5f }, { "bright", 0 } });
        const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 3.2f }, { "treble", 5 }, { "bass", 4 }, { "cut", 4 } });
        m.add (0, 2, "cab.chapel-212g");
        const auto hands = m.spare (0, 3, "modulation.take-doubler", { { "voices", 0 }, { "slop", 35 }, { "wet", -4 } });
        const auto spring = m.add (0, 5, "reverb.brown-tank", { { "dwell", 4 }, { "mixer", 2.8f }, { "tone", 5 }, { "decay", 2.6f } });
        m.song ("Waltz", "Faster", { on (push) }, "Rough", { on (push), on (hands), set (amp, { { "volume", 4.8f } }) });
        m.macro (1, amp, "volume", 2, 8); m.macro (2, push, "boost", 0, 9); m.macro (3, spring, "mixer", 0, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "The Man by the Well", "Echoing drops down a deep shaft", 76, {});
        m.tags (words (kNothing, "the man by the well 우물가의 남자 echo 에코 deep dark reverb 리버브 slow").c_str());
        m.instrument();
        const auto amp = m.add (0, 1, "amp.transistor-chorus-120", { { "volume", 2 }, { "treble", 4.5f }, { "bass", 5 }, { "chorus", 0 } });
        m.add (0, 2, "cab.solid-212");
        const auto drops = m.add (0, 4, "delay.quadloop", { { "time", 380 }, { "pair12", 2 }, { "intensity", 3 }, { "wow", 25 }, { "mix", 22 } });
        const auto shaft = m.add (0, 5, "reverb.stairwell", { { "decay", 2.8f }, { "mix", 22 } });
        m.song ("Drops", "Water", { set (shaft, { { "mix", 32 } }) }, "Bottom", { set (drops, { { "mix", 36 }, { "intensity", 4.4f } }), set (shaft, { { "decay", 4.4f }, { "mix", 38 } }) });
        m.macro (1, drops, "mix", 0, 55); m.macro (2, shaft, "mix", 0, 60); m.macro (3, amp, "treble");
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Road Back from the Racetrack", "Dusty strum with a loser's grin", 112, {});
        m.tags (words (kNothing, "road back from the racetrack 경마장 다녀오는 길 dusty twang 트왱 strum country").c_str());
        m.instrument();
        const auto amp = m.add (0, 1, "amp.black-panel-pro", { { "volume", 3.6f }, { "treble", 5.5f }, { "bass", 3.5f } });
        m.add (0, 2, "cab.cream-112");
        const auto slap = m.add (0, 4, "delay.slide", { { "mix", 16 } });
        const auto spring = m.add (0, 5, "reverb.combo-spring", { { "time", 1.8f }, { "level", 18 }, { "lowcut", 200 } });
        m.song ("Strum", "Refrain", { set (amp, { { "volume", 4.6f } }) }, "Long Way", { set (slap, { { "mix", 28 } }), set (spring, { { "level", 30 } }) });
        m.macro (1, amp, "volume", 2, 7); m.macro (2, slap, "mix", 0, 45); m.macro (3, spring, "level", 0, 45);
        all.push_back (m.done());
    }
    {   // An acoustic guitar joins in this one.
        Make m (reg, kBand, "Hiking Club", "Acoustic rhythm, an electric answers", 116, {});
        m.tags (words (kNothing, "hiking club 등산 동아리 acoustic 어쿠스틱 통기타 rhythm strum layers", "guitar acoustic electric 기타").c_str());
        m.instrument(); m.path (1, -2);
        const auto body = m.add (0, 0, "filter.acoustic-recast", { { "body", 50 }, { "level", 55 } });
        const auto near = m.add (0, 4, "reverb.near-air", { { "mix", 18 } });
        m.link (0, 0, 1);
        const auto door = m.add (1, 0, "utility.volume", { { "position", 0 } });
        const auto amp = m.add (1, 1, "amp.pentode-15", { { "volume", 3.6f }, { "cut", 4 } });
        m.add (1, 2, "cab.chapel-112");
        const auto spring = m.add (1, 5, "reverb.brown-tank", { { "dwell", 4 }, { "mixer", 3 }, { "tone", 5 }, { "decay", 2.6f } });
        m.song ("Acoustic", "Electric Joins", { set (door, { { "position", 100 } }) }, "Summit", { set (door, { { "position", 100 } }), set (amp, { { "volume", 4.6f } }), set (spring, { { "mixer", 4.2f } }) });
        m.macro (1, door, "position"); m.macro (2, body, "body"); m.macro (3, spring, "mixer", 0, 7); (void) near;
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Mafia", "Sly minor stabs with a quick shake", 124, {});
        m.tags (words (kNothing, "mafia 마피아 surf 서프 tremolo 트레몰로 stab spy minor").c_str());
        m.instrument();
        const auto amp = m.add (0, 1, "amp.black-panel-85", { { "volume", 3.4f }, { "treble", 6 }, { "middle", 5 }, { "bass", 3.5f } });
        const auto shake = m.add (0, 2, "modulation.neon-tremolo", { { "speed", 6 }, { "intensity", 4.5f }, { "mix", 80 } });
        m.add (0, 3, "cab.stage-212k");
        const auto tank = m.add (0, 5, "reverb.drip-tank", { { "dwell", 45 }, { "drip", 40 }, { "mix", 18 } });
        m.song ("Stabs", "No Shake", { off (shake) }, "Chase", { set (shake, { { "speed", 7.5f }, { "intensity", 6.5f } }), set (tank, { { "mix", 28 } }) });
        m.macro (1, shake, "speed"); m.macro (2, tank, "mix", 0, 45); m.macro (3, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Pillow and Ceiling", "Quick bright strum, awake all night", 138, {});
        m.tags (words (kNothing, "pillow and ceiling 베개와 천장 fast upbeat strum 스트럼 jangle bright").c_str());
        m.instrument();
        const auto grit = m.spare (0, 0, "drive.willow", { { "gain", 2.5f }, { "tone", 5.5f }, { "level", 5 } });
        const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 3.4f }, { "treble", 6 }, { "bass", 3 }, { "cut", 3.5f } });
        m.add (0, 2, "cab.chapel-212");
        const auto room = m.add (0, 5, "reverb.warm-room", { { "time", 0.8f }, { "level", 18 }, { "lowcut", 200 } });
        m.song ("Awake", "Refrain", { on (grit) }, "Sunrise", { on (grit), set (amp, { { "volume", 4.6f } }), set (room, { { "level", 28 } }) });
        m.macro (1, amp, "volume", 2, 8); m.macro (2, grit, "gain", 0, 8); m.macro (3, room, "level", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Suddenly Bass", "Short round notes, the voice of the song", 84, {});
        m.tags (words (kFirst, "suddenly 마침 round finger 핑거 vintage warm short", "bass 베이스").c_str());
        m.plays (Plays::bass, "finger"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.opto-bass", { { "compress", 4.5f } });
        const auto amp = m.add (0, 1, "amp.flip-top-30", { { "volume", 4 }, { "bass", 5.5f }, { "treble", 4.5f } });
        m.add (0, 2, "cab.flip-b115");
        const auto near = m.spare (0, 4, "reverb.near-air", { { "mix", 12 } });
        m.song ("Round", "Forward", { set (amp, { { "treble", 6 } }) }, "Room", { on (near) });
        m.macro (1, hold, "compress"); m.macro (2, amp, "treble"); m.macro (3, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "The Bait Bass", "A picked line with a little growl", 100, {});
        m.tags (words (kSomeday, "the bait 미끼 pick 피크 growl drive line", "bass 베이스").c_str());
        m.plays (Plays::bass, "pick drive"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.fet-limiter", { { "input", 5 }, { "attack", 4 }, { "release", 6 } });
        const auto amp = m.add (0, 1, "amp.silver-panel-bass", { { "channel", 0 }, { "volume", 4.4f }, { "bass", 5 }, { "treble", 5.5f } });
        m.add (0, 2, "cab.flip-b115");
        const auto growl = m.spare (0, 3, "filter.bass-chorus");
        m.song ("Line", "Growl", { set (amp, { { "volume", 6 } }) }, "Wide", { on (growl) });
        m.macro (1, amp, "volume", 2, 8); m.macro (2, hold, "input", 2, 8); m.macro (3, amp, "treble");
        all.push_back (m.done());
    }
}
} // namespace parasol

void parasolSongs (const mr::Registry& registry, std::vector<StarterRig>& all) { parasol::songs (registry, all); }
