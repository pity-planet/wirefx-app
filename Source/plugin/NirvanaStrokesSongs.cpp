// Presets after songs of Nirvana and The Strokes. RigMaker.h explains how a rig is written.
//
// What is published was looked up on 2026-12-27 (Kit/evidence/37-heroes). Nirvana: for "Smells Like Teen Spirit" a magazine gives a DS-1
// with Tone 4 and Distortion 7, a Small Clone with Rate 5 and its switch up, the clean channel of a studio preamp and a 4x12 with G12T-75;
// the producer names a Big Muff into a Bassman for "Lithium"; for "In Utero" a SansAmp into a large clean Fender and a Polychorus are
// named, partly as guesses; "Unplugged" had a DS-1, a Small Clone and a Twin behind an acoustic. The bass: an SVT with 8x10. The Strokes:
// two Hot Rod DeVilles on opposite sides of a room, a Jekyll & Hyde, a Micro Amp for solos. A DeVille and that pedal are not in the app: a
// tweed of the same family and a Tube Screamer or a DS-1 stand for them. The rest is our own guess, and so are the tempos.

#include "RigMaker.h"

void nirvanaStrokesSongs (const mr::Registry&, std::vector<StarterRig>&);

namespace nirvana_strokes
{
using namespace rigs;
constexpr const char* kNirvana = "Nirvana"; constexpr const char* kStrokes = "The Strokes";
std::string nirvana (const char* record, const char* more, const char* played = "guitar electric 기타 일렉") { return std::string (more) + " " + played + " nirvana 너바나 kurt cobain 커트 코베인 krist novoselic grunge 그런지 seattle 90s " + record; }
std::string strokes (const char* record, const char* more, const char* played = "guitar electric 기타 일렉") { return std::string (more) + " " + played + " the strokes 스트록스 스트로크스 julian casablancas nick valensi albert hammond jr garage rock 개러지 indie 00s new york " + record; }
const char* const kBleach = "bleach 1989 블리치", * const kNever = "nevermind 1991 네버마인드", * const kUtero = "in utero 1993 인 유테로", * const kPlug = "mtv unplugged in new york 1994 언플러그드";
const char* const kIs = "is this it 2001", * const kRoom = "room on fire 2003", * const kEarth = "first impressions of earth 2006", * const kAngles = "angles 2011", * const kNew = "the new abnormal 2020";
#define ALL all.push_back (m.done())

void cobain (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // The dials as they were published.
        Make m (reg, kNirvana, "Smells Like Teen Spirit", "Watery clean verse, then the wall", 117, {}); m.tags (nirvana (kNever, "smells like teen spirit 스멜스 라이크 틴 스피릿 ds-1 small clone 스몰 클론 chorus 코러스 quiet loud").c_str()); m.instrument();
        const auto dist = m.spare (0, 0, "drive.shale", { { "dist", 7 }, { "tone", 4 } }); const auto water = m.add (0, 1, "modulation.tide-chorus", { { "rate", 5 }, { "depth", 1 } }); const auto amp = m.add (0, 2, "amp.black-panel-85", { { "volume", 3.4f }, { "treble", 6 }, { "middle", 8 }, { "bass", 3 } }); m.add (0, 3, "cab.modern-412t"); const auto two = m.spare (0, 5, "modulation.take-doubler", { { "voices", 1 }, { "slop", 35 }, { "wet", -2 } }); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 10 } });
        m.song ("Verse", "Chorus", { on (dist), off (water), on (two) }, "Solo", { on (dist), on (water) }); m.macro (1, dist, "dist"); m.macro (2, water, "rate"); m.macro (3, near, "mix", 0, 35); (void) amp; ALL;
    }
    {
        Make m (reg, kNirvana, "In Bloom", "Plain verse, a chorus made of sludge", 79, {}); m.tags (nirvana (kNever, "in bloom 인 블룸 heavy chorus fuzz sludge quiet loud").c_str()); m.instrument();
        const auto muff = m.spare (0, 0, "fuzz.marl", { { "sustain", 5.5f }, { "tone", 5 } }); const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 3.4f }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 4.5f } }); m.add (0, 2, "cab.modern-412t"); const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 1 }, { "slop", 35 }, { "wet", -2 } }); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 9 } });
        m.song ("Verse", "Chorus", { on (muff), on (two) }, "Solo", { on (muff), set (near, { { "mix", 18 } }) }); m.macro (1, muff, "sustain"); m.macro (2, amp, "volumeb", 2, 8); m.macro (3, near, "mix", 0, 35); ALL;
    }
    {
        Make m (reg, kNirvana, "Come as You Are", "Low liquid riff that never stands still", 120, {}); m.tags (nirvana (kNever, "come as you are 컴 애즈 유 아 small clone chorus 코러스 riff 리프 watery").c_str()); m.instrument();
        const auto dist = m.spare (0, 0, "drive.shale", { { "dist", 5.5f }, { "tone", 4 } }); const auto water = m.add (0, 1, "modulation.tide-chorus", { { "rate", 4 }, { "depth", 1 }, { "mix", 55 } }); const auto amp = m.add (0, 2, "amp.black-panel-85", { { "volume", 3.2f }, { "treble", 5.5f }, { "middle", 7 }, { "bass", 4 } }); m.add (0, 3, "cab.modern-412t"); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 12 } });
        m.song ("Riff", "Chorus", { on (dist) }, "Solo", { on (dist), set (dist, { { "dist", 7 } }), set (near, { { "mix", 20 } }) }); m.macro (1, water, "rate"); m.macro (2, dist, "dist"); m.macro (3, near, "mix", 0, 35); (void) amp; ALL;
    }
    {
        Make m (reg, kNirvana, "Come as You Are Bass", "Round pick line with weight", 120, {}); m.tags (nirvana (kNever, "come as you are 컴 애즈 유 아 pick 피크 round svt", "bass 베이스").c_str()); m.plays (Plays::bass, "pick"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.opto-bass", { { "compress", 4.5f } }); const auto amp = m.add (0, 1, "amp.stadium-300", { { "volume", 3 }, { "bass", 5.5f }, { "middle", 5.5f }, { "treble", 5 } }); m.add (0, 2, "cab.flag-b810"); const auto water = m.spare (0, 3, "filter.bass-chorus");
        m.song ("Verse", "Chorus", { set (amp, { { "volume", 4.2f } }) }, "Watery", { on (water) }); m.macro (1, amp, "volume", 1.5f, 7); m.macro (2, hold, "compress"); m.macro (3, amp, "treble"); ALL;
    }
    {
        Make m (reg, kNirvana, "Breed", "A square, buzzing drill of a riff", 160, {}); m.tags (nirvana (kNever, "breed 브리드 fast punk 펑크 riff distortion").c_str()); m.instrument();
        const auto dist = m.add (0, 0, "drive.shale", { { "dist", 6.5f }, { "tone", 4.5f } }); const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 3.6f }, { "treble", 6 }, { "middle", 6.5f }, { "bass", 4 } }); m.add (0, 2, "cab.modern-412t"); const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 1 }, { "slop", 30 }, { "wet", -2 } }); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 8 } });
        m.song ("Drill", "Two Sides", { on (two) }, "Noise", { set (dist, { { "dist", 9 } }), set (near, { { "mix", 18 } }) }); m.macro (1, dist, "dist"); m.macro (2, dist, "tone"); m.macro (3, near, "mix", 0, 35); (void) amp; ALL;
    }
    {   // The producer remembers a Big Muff and a Bassman, darker and thumpier than the rest of the record.
        Make m (reg, kNirvana, "Lithium", "Soft swinging verse, dark thumping chorus", 123, {}); m.tags (nirvana (kNever, "lithium 리튬 big muff 빅머프 bassman 베이스맨 quiet loud dark").c_str()); m.instrument();
        const auto muff = m.spare (0, 0, "fuzz.marl", { { "sustain", 6 }, { "tone", 4 } }); const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 3.2f }, { "treble", 5 }, { "middle", 6 }, { "bass", 5 } }); m.add (0, 2, "cab.tweed-410"); const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 1 }, { "slop", 35 }, { "wet", -3 } }); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 10 } });
        m.song ("Verse", "Chorus", { on (muff), on (two) }, "Bridge", { on (muff), set (muff, { { "tone", 6 } }) }); m.macro (1, muff, "sustain"); m.macro (2, muff, "tone"); m.macro (3, near, "mix", 0, 35); (void) amp; ALL;
    }
    {
        Make m (reg, kNirvana, "Polly", "Old cheap box with dead strings", 123, {}); m.tags (nirvana (kNever, "polly 폴리 acoustic 어쿠스틱 통기타 twelve string 12현 lofi").c_str()); m.instrument();
        const auto body = m.add (0, 0, "filter.acoustic-recast", { { "body", 38 }, { "level", 55 } }); const auto twelve = m.spare (0, 1, "pitch.twelve", { { "blend", 45 }, { "detune", 10 } }); const auto even = m.add (0, 2, "dynamics.optical-leveler", { { "peakReduction", 3 } }); const auto near = m.add (0, 5, "reverb.near-air", { { "mix", 9 } });
        m.song ("Box", "More Strings", { on (twelve) }, "Far Corner", { set (near, { { "mix", 26 } }) }); m.macro (1, body, "body"); m.macro (2, near, "mix", 0, 40); m.macro (3, even, "peakReduction", 0, 6); ALL;
    }
    {
        Make m (reg, kNirvana, "Territorial Pissings", "Straight into the desk, tearing", 184, {}); m.tags (nirvana (kNever, "territorial pissings 테리토리얼 피싱스 punk 펑크 direct desk fuzz fast").c_str()); m.instrument();
        const auto desk = m.add (0, 0, "drive.larch", { { "pre", 6 }, { "step", 2 } }); const auto sharp = m.add (0, 1, "filter.eq-param3", { { "lowCut", 110 }, { "midGain", 3 }, { "midFreq", 1800 } }); const auto near = m.add (0, 5, "reverb.near-air", { { "mix", 6 } });
        m.song ("Tear", "More", { set (desk, { { "pre", 7.5f } }) }, "Falling Apart", { set (desk, { { "pre", 9 } }), set (near, { { "mix", 16 } }) }); m.macro (1, desk, "pre"); m.macro (2, sharp, "midGain", -6, 9); m.macro (3, near, "mix", 0, 30); ALL;
    }
    {
        Make m (reg, kNirvana, "Drain You", "Bright crunch, then layers of it", 133, {}); m.tags (nirvana (kNever, "drain you 드레인 유 crunch 크런치 layers pop").c_str()); m.instrument();
        const auto dist = m.add (0, 0, "drive.shale", { { "dist", 4.5f }, { "tone", 5 } }); const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 2.8f }, { "treble", 5.5f }, { "bass", 4 }, { "cut", 3.5f } }); m.add (0, 2, "cab.modern-412t"); const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 2 }, { "slop", 35 }, { "wet", -2 } }); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 9 } });
        m.song ("Verse", "Layers", { on (two), set (dist, { { "dist", 6.5f } }) }, "Middle Part", { off (dist), set (near, { { "mix", 26 } }) }); m.macro (1, dist, "dist"); m.macro (2, amp, "volume", 2, 7); m.macro (3, near, "mix", 0, 35); ALL;
    }
    {
        Make m (reg, kNirvana, "Something in the Way", "Hardly a sound, under a bridge", 105, {}); m.tags (nirvana (kNever, "something in the way 섬씽 인 더 웨이 acoustic 어쿠스틱 quiet dark slow").c_str()); m.instrument();
        const auto body = m.add (0, 0, "filter.acoustic-recast", { { "body", 60 }, { "level", 50 } }); const auto even = m.add (0, 1, "dynamics.optical-leveler", { { "peakReduction", 3.5f } }); const auto low = m.spare (0, 3, "modulation.tide-chorus", { { "rate", 2 }, { "mix", 30 } }); const auto room = m.add (0, 5, "reverb.stairwell", { { "decay", 1.8f }, { "mix", 12 } });
        m.song ("Whisper", "Refrain", { on (low), set (room, { { "mix", 20 } }) }, "Under the Bridge", { on (low), set (room, { { "mix", 34 }, { "decay", 3.4f } }) }); m.macro (1, body, "body"); m.macro (2, room, "mix", 0, 50); m.macro (3, even, "peakReduction", 0, 6); ALL;
    }
    {
        Make m (reg, kNirvana, "About a Girl", "Two chords, plain and jangling", 131, {}); m.tags (nirvana (kBleach, "about a girl 어바웃 어 걸 clean 클린 jangle strum").c_str()); m.instrument();
        const auto dist = m.spare (0, 0, "drive.slate", { { "dist", 4 }, { "tone", 4.5f } }); const auto amp = m.add (0, 1, "amp.black-panel-85", { { "volume", 3.6f }, { "treble", 6 }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 2, "cab.stage-212k"); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 12 } });
        m.song ("Strum", "Chorus", { on (dist) }, "Solo", { on (dist), set (dist, { { "dist", 6 } }) }); m.macro (1, amp, "volume", 2, 8); m.macro (2, dist, "dist"); m.macro (3, near, "mix", 0, 35); ALL;
    }
    {
        Make m (reg, kNirvana, "School", "Feedback, then a riff like a fist", 156, {}); m.tags (nirvana (kBleach, "school 스쿨 heavy riff ds-1 sludge punk").c_str()); m.instrument();
        const auto dist = m.add (0, 0, "drive.slate", { { "dist", 7.5f }, { "tone", 4 } }); const auto amp = m.add (0, 1, "amp.black-panel-85", { { "volume", 4.2f }, { "treble", 5.5f }, { "middle", 7 }, { "bass", 5 } }); m.add (0, 2, "cab.modern-412t"); const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.6f }, { "level", 24 } });
        m.song ("Riff", "Quiet Part", { off (dist) }, "Solo", { set (dist, { { "dist", 9 }, { "tone", 6 } }) }); m.macro (1, dist, "dist"); m.macro (2, dist, "tone"); m.macro (3, room, "level", 0, 45); (void) amp; ALL;
    }
    {
        Make m (reg, kNirvana, "Heart-Shaped Box", "Brittle clean line, a raw box, a wet solo", 101, {}); m.tags (nirvana (kUtero, "heart shaped box 하트 셰이프드 박스 polychorus 폴리코러스 sansamp 산스앰프 quiet loud").c_str()); m.instrument();
        const auto raw = m.spare (0, 0, "drive.mistral", { { "drive", 5 }, { "presence", 6 } }); const auto wet = m.spare (0, 1, "modulation.four-way-chorus", { { "mode", 2 }, { "rate", 3 }, { "width", 6 } }); const auto amp = m.add (0, 2, "amp.black-panel-85", { { "volume", 3.6f }, { "treble", 6 }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 3, "cab.stage-212k"); const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.7f }, { "level", 26 } });
        m.song ("Verse", "Chorus", { on (raw) }, "Wet Solo", { on (raw), on (wet) }); m.macro (1, raw, "drive"); m.macro (2, wet, "rate"); m.macro (3, room, "level", 0, 45); (void) amp; ALL;
    }
    {
        Make m (reg, kNirvana, "Rape Me", "Muted clean chords, then all of it", 112, {}); m.tags (nirvana (kUtero, "rape me 레이프 미 sansamp quiet loud chords room albini").c_str()); m.instrument();
        const auto raw = m.spare (0, 0, "drive.mistral", { { "drive", 6 }, { "presence", 5.5f } }); const auto amp = m.add (0, 1, "amp.black-panel-85", { { "volume", 3.6f }, { "treble", 5.5f }, { "middle", 6.5f }, { "bass", 4.5f } }); m.add (0, 2, "cab.stage-212k"); const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.8f }, { "level", 28 } });
        m.song ("Verse", "Chorus", { on (raw) }, "Ending", { on (raw), set (raw, { { "drive", 8 } }), set (room, { { "level", 38 } }) }); m.macro (1, raw, "drive"); m.macro (2, amp, "volume", 2, 8); m.macro (3, room, "level", 0, 50); ALL;
    }
    {
        Make m (reg, kNirvana, "Dumb", "Small sad chords, nothing in the way", 112, {}); m.tags (nirvana (kUtero, "dumb 덤 clean 클린 soft ballad").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.black-panel-85", { { "volume", 3 }, { "treble", 5 }, { "middle", 6 }, { "bass", 4.5f } }); m.add (0, 2, "cab.stage-212k"); const auto wet = m.spare (0, 4, "modulation.tide-chorus", { { "rate", 2.5f }, { "mix", 34 } }); const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.7f }, { "level", 22 } });
        m.song ("Chords", "Chorus", { set (amp, { { "volume", 3.8f } }) }, "Floating", { on (wet), set (room, { { "level", 34 } }) }); m.macro (1, amp, "volume", 2, 8); m.macro (2, room, "level", 0, 45); m.macro (3, amp, "treble"); ALL;
    }
    {
        Make m (reg, kNirvana, "All Apologies", "A drone, a small tune, a soft wall", 113, {}); m.tags (nirvana (kUtero, "all apologies 올 어폴로지스 clean 클린 drone melody").c_str()); m.instrument();
        const auto raw = m.spare (0, 0, "drive.mistral", { { "drive", 4 }, { "presence", 5 } }); const auto amp = m.add (0, 1, "amp.black-panel-85", { { "volume", 3.4f }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 4 } }); m.add (0, 2, "cab.stage-212k"); const auto room = m.add (0, 6, "reverb.off-mic", { { "time", 0.8f }, { "level", 26 } });
        m.song ("Tune", "Wall", { on (raw) }, "Fading", { set (room, { { "level", 40 } }) }); m.macro (1, raw, "drive"); m.macro (2, amp, "volume", 2, 8); m.macro (3, room, "level", 0, 50); ALL;
    }
    {   // An acoustic with a pickup, a distortion and a chorus, into a combo hidden on the stage.
        Make m (reg, kNirvana, "The Man Who Sold the World", "Plugged-in acoustic with a fuzzy line", 116, {}); m.tags (nirvana (kPlug, "the man who sold the world 맨 후 솔드 더 월드 acoustic 어쿠스틱 ds-1 small clone live 라이브").c_str()); m.instrument();
        const auto dist = m.spare (0, 0, "drive.shale", { { "dist", 3.5f }, { "tone", 3.5f } }); const auto body = m.add (0, 1, "filter.acoustic-recast", { { "body", 45 }, { "level", 52 } }); const auto wet = m.spare (0, 2, "modulation.tide-chorus", { { "rate", 3 }, { "mix", 40 } }); const auto amp = m.spare (0, 3, "amp.black-panel-85", { { "volume", 3 }, { "treble", 5 }, { "middle", 6 }, { "bass", 4 } }); const auto cab = m.spare (0, 4, "cab.stage-212k"); const auto room = m.add (0, 6, "reverb.warm-room", { { "time", 1.2f }, { "level", 20 } });
        m.song ("Strum", "Fuzzy Line", { on (dist), on (amp), on (cab) }, "Chorused", { on (wet) }); m.macro (1, dist, "dist"); m.macro (2, body, "body"); m.macro (3, room, "level", 0, 45); ALL;
    }
}

void strokesSongs (const Registry& reg, std::vector<StarterRig>& all)
{
    // The other guitar: what the amp plays once more, a moment later, through another microphone, on the other side of the room.
    const auto other = [] (Make& m, float late) { m.path (1, -1, 0.55f); m.link (3, 0, 1); const auto door = m.add (1, 3, "utility.volume", { { "position", 0 } }); m.add (1, 4, "delay.clear", { { "time", late }, { "feedback", 0 }, { "mix", 100 } }); m.add (1, 5, "filter.eq-param3", { { "lowCut", 160 }, { "midGain", 3 }, { "midFreq", 1200 }, { "highGain", -2 } }); return door; };
    const auto both = [] (BlockId door) { return set (door, { { "position", 100 } }); };
    {
        Make m (reg, kStrokes, "Is This It", "Small dry clean chords, close to the ear", 97, {}); m.tags (strokes (kIs, "is this it 이즈 디스 잇 clean 클린 dry soft").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 2.8f }, { "treble", 5 }, { "middle", 6.5f }, { "bass", 3.5f } }); m.add (0, 2, "cab.tweed-410"); const auto near = m.add (0, 5, "reverb.near-air", { { "mix", 7 } });
        m.song ("Chords", "Pushed", { set (amp, { { "volumeb", 3.8f } }) }, "Through a Wall", { set (near, { { "mix", 22 } }), set (amp, { { "treble", 3.5f } }) }); m.macro (1, amp, "volumeb", 2, 8); m.macro (2, amp, "treble"); m.macro (3, near, "mix", 0, 35); ALL;
    }
    {
        Make m (reg, kStrokes, "Is This It Bass", "A walking tune with a pick, dry", 97, {}); m.tags (strokes (kIs, "is this it 이즈 디스 잇 pick 피크 melodic walking dry", "bass 베이스").c_str()); m.plays (Plays::bass, "pick"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 } }); const auto amp = m.add (0, 1, "amp.flip-top-30", { { "volume", 3.8f }, { "bass", 5 }, { "treble", 5.5f } }); m.add (0, 2, "cab.flip-b115");
        m.song ("Walk", "Forward", { set (amp, { { "treble", 7 } }) }, "Growl", { set (amp, { { "volume", 5.2f } }) }); m.macro (1, amp, "volume", 2, 8); m.macro (2, amp, "treble"); m.macro (3, hold, "compress"); ALL;
    }
    {
        Make m (reg, kStrokes, "The Modern Age", "Tick-tock chords and a biting solo", 122, {}); m.tags (strokes (kIs, "the modern age 모던 에이지 downstroke chords solo garage").c_str()); m.instrument (0, -0.5f);
        const auto lift = m.spare (0, 0, "drive.moss", { { "drive", 5 }, { "tone", 6 } }); const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 3.8f }, { "treble", 6 }, { "middle", 7 }, { "bass", 3 } }); m.add (0, 2, "cab.tweed-410"); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 7 } }); const auto door = other (m, 21);
        m.song ("One Guitar", "Both Guitars", { both (door) }, "Solo", { on (lift) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, door, "position"); m.macro (3, lift, "drive"); (void) near; ALL;
    }
    {
        Make m (reg, kStrokes, "Someday (The Strokes)", "Sunny jangle, two guitars that chat", 106, {}); m.tags (strokes (kIs, "someday 섬데이 jangle 쟁글 clean bright sunny").c_str()); m.instrument (0, -0.5f);
        const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 3.2f }, { "treble", 6.5f }, { "middle", 6 }, { "bass", 3 } }); m.add (0, 2, "cab.tweed-410"); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 8 } }); const auto door = other (m, 24);
        m.song ("Jangle", "Both Guitars", { both (door) }, "Pushed", { both (door), set (amp, { { "volumeb", 4.6f } }) }); m.macro (1, amp, "volumeb", 2, 8); m.macro (2, door, "position"); m.macro (3, near, "mix", 0, 30); ALL;
    }
    {   // The amps stood on opposite sides of the room, and so they do here.
        Make m (reg, kStrokes, "Last Nite", "Two crunchy amps across the room", 104, {}); m.tags (strokes (kIs, "last nite night 라스트 나이트 crunch 크런치 shuffle solo jekyll").c_str()); m.instrument (0, -0.55f);
        const auto lift = m.spare (0, 0, "drive.moss", { { "drive", 6 }, { "tone", 6 } }); const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 4.4f }, { "treble", 6 }, { "middle", 7 }, { "bass", 3.5f } }); m.add (0, 2, "cab.tweed-410"); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 7 } }); const auto door = other (m, 19);
        m.song ("Rhythm", "Both Guitars", { both (door) }, "Solo", { on (lift) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, door, "position"); m.macro (3, lift, "drive"); (void) near; ALL;
    }
    {
        Make m (reg, kStrokes, "Hard to Explain", "Machine-tight strokes, pressed flat", 160, {}); m.tags (strokes (kIs, "hard to explain 하드 투 익스플레인 tight compressed fast drum machine").c_str()); m.instrument (0, -0.5f);
        const auto flat = m.add (0, 0, "dynamics.ota-blend", { { "blend", 60 } }); const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 3.8f }, { "treble", 6.5f }, { "middle", 6.5f }, { "bass", 3 } }); m.add (0, 2, "cab.tweed-410"); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 6 } }); const auto door = other (m, 17);
        m.song ("Strokes", "Both Guitars", { both (door) }, "High Line", { both (door), set (amp, { { "volumeb", 5 }, { "middle", 8 } }) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, door, "position"); m.macro (3, flat, "blend"); (void) near; ALL;
    }
    {
        Make m (reg, kStrokes, "Take It or Leave It", "The amp giving up at the end of the night", 160, {}); m.tags (strokes (kIs, "take it or leave it 테이크 잇 오어 리브 잇 raw overdrive loud").c_str()); m.instrument();
        const auto dirt = m.spare (0, 0, "drive.slate", { { "dist", 4 }, { "tone", 5 } }); const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 5.4f }, { "treble", 6 }, { "middle", 7.5f }, { "bass", 3.5f } }); m.add (0, 2, "cab.tweed-410"); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 8 } });
        m.song ("Verse", "Chorus", { on (dirt) }, "Solo", { on (dirt), set (dirt, { { "dist", 6.5f } }) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, dirt, "dist"); m.macro (3, near, "mix", 0, 30); ALL;
    }
    {
        Make m (reg, kStrokes, "Reptilia", "Pounding bass notes, a lead with teeth", 158, {}); m.tags (strokes (kRoom, "reptilia 렙틸리아 lead 리드 riff 리프 crunch driving").c_str()); m.instrument (0, -0.5f);
        const auto lift = m.spare (0, 0, "drive.moss", { { "drive", 7 }, { "tone", 6 } }); const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 4.6f }, { "treble", 6 }, { "middle", 7.5f }, { "bass", 3.5f } }); m.add (0, 2, "cab.tweed-410"); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 6 } }); const auto door = other (m, 18);
        m.song ("Rhythm", "Lead", { on (lift) }, "Both Guitars", { on (lift), both (door) }); m.macro (1, amp, "volumeb", 2, 9); m.macro (2, lift, "drive"); m.macro (3, door, "position"); (void) near; ALL;
    }
    {
        Make m (reg, kStrokes, "Reptilia Bass", "Eighths like a motor, a pick and grit", 158, {}); m.tags (strokes (kRoom, "reptilia 렙틸리아 pick 피크 eighths motor drive", "bass 베이스").c_str()); m.plays (Plays::bass, "pick drive"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.fet-limiter", { { "input", 5 }, { "attack", 4 }, { "release", 7 } }); const auto amp = m.add (0, 1, "amp.stadium-300", { { "volume", 4 }, { "bass", 5 }, { "middle", 6.5f }, { "treble", 5.5f } }); m.add (0, 2, "cab.flag-b810");
        m.song ("Motor", "Alone", { set (amp, { { "volume", 5 } }) }, "Softer", { set (amp, { { "volume", 2.8f } }) }); m.macro (1, amp, "volume", 1.5f, 8); m.macro (2, amp, "middle"); m.macro (3, hold, "input", 2, 8); ALL;
    }
    {   // A guitar that was taken for a synthesizer: the middle pushed hard and the top taken off.
        Make m (reg, kStrokes, "12:51", "The guitar that sounds like a synth", 124, {}); m.tags (strokes (kRoom, "12:51 1251 synth lead 신스 리드 tone knob middle").c_str()); m.instrument();
        const auto push = m.add (0, 0, "drive.moss", { { "drive", 7.5f }, { "tone", 3.2f } }); const auto amp = m.add (0, 1, "amp.four-ten-tweed", { { "volumeb", 4.4f }, { "treble", 3 }, { "middle", 8.5f }, { "bass", 3 } }); m.add (0, 2, "cab.tweed-410"); const auto shape = m.add (0, 3, "filter.eq-param3", { { "lowCut", 180 }, { "midGain", 7 }, { "midFreq", 850 }, { "highGain", -8 } }); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 6 } });
        m.song ("Synth Line", "Chords", { off (push), set (shape, { { "midGain", 0 }, { "highGain", 0 } }), set (amp, { { "treble", 6 } }) }, "Wider", { set (near, { { "mix", 20 } }) }); m.macro (1, push, "drive"); m.macro (2, shape, "midGain", 0, 12); m.macro (3, near, "mix", 0, 30); ALL;
    }
    {
        Make m (reg, kStrokes, "Under Control", "Slow soul chords in a small bright amp", 86, {}); m.tags (strokes (kRoom, "under control 언더 컨트롤 soul 소울 slow clean tremolo ballad").c_str()); m.instrument();
        const auto amp = m.add (0, 1, "amp.black-panel-12", { { "volume", 3.4f }, { "treble", 5.5f }, { "bass", 4 } }); const auto sway = m.spare (0, 2, "modulation.neon-tremolo", { { "speed", 4 }, { "intensity", 4 }, { "mix", 75 } }); m.add (0, 3, "cab.studio-112"); const auto s = m.add (0, 6, "reverb.combo-spring", { { "time", 1.4f }, { "level", 13 }, { "lowcut", 200 } });
        m.song ("Chords", "Swaying", { on (sway) }, "Lead", { set (amp, { { "volume", 5 } }) }); m.macro (1, amp, "volume", 2, 8); m.macro (2, sway, "intensity"); m.macro (3, s, "level", 0, 40); ALL;
    }
    {
        Make m (reg, kStrokes, "You Only Live Once", "Chiming riff with a warm crunch below", 122, {}); m.tags (strokes (kEarth, "you only live once yolo 유 온리 리브 원스 riff chime crunch").c_str()); m.instrument (0, -0.5f);
        const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 3 }, { "treble", 5.5f }, { "bass", 4 }, { "cut", 4 } }); m.add (0, 2, "cab.chapel-212"); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 9 } }); const auto door = other (m, 22);
        m.song ("Riff", "Both Guitars", { both (door) }, "Chorus", { both (door), set (amp, { { "volume", 4.4f } }) }); m.macro (1, amp, "volume", 2, 7); m.macro (2, door, "position"); m.macro (3, near, "mix", 0, 30); ALL;
    }
    {
        Make m (reg, kStrokes, "Juicebox Bass", "A spy riff, fat and filthy", 98, {}); m.tags (strokes (kEarth, "juicebox 주스박스 riff drive fuzz spy", "bass 베이스").c_str()); m.plays (Plays::bass, "pick drive"); m.instrument();
        const auto dirt = m.add (0, 0, "drive.pier", {}); const auto amp = m.add (0, 1, "amp.stadium-300", { { "volume", 4.4f }, { "bass", 5.5f }, { "middle", 6.5f }, { "treble", 5 } }); m.add (0, 2, "cab.flag-b810"); const auto near = m.add (0, 4, "reverb.near-air", { { "mix", 5 } });
        m.song ("Riff", "Chorus", { set (amp, { { "volume", 5.4f } }) }, "Clean Break", { off (dirt), set (amp, { { "volume", 3 } }) }); m.macro (1, amp, "volume", 1.5f, 8); m.macro (2, amp, "middle"); m.macro (3, near, "mix", 0, 20); ALL;
    }
    {
        Make m (reg, kStrokes, "Under Cover of Darkness", "Bright interlocking lines, light dirt", 134, {}); m.tags (strokes (kAngles, "under cover of darkness 언더 커버 오브 다크니스 bright interlocking telecaster").c_str()); m.instrument (0, -0.5f);
        const auto lift = m.spare (0, 0, "drive.moss", { { "drive", 4 }, { "tone", 6 } }); const auto amp = m.add (0, 1, "amp.black-panel-pro", { { "volume", 4 }, { "treble", 6.5f }, { "bass", 3 } }); m.add (0, 2, "cab.cream-112"); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 9 } }); const auto door = other (m, 23);
        m.song ("Lines", "Both Guitars", { both (door) }, "Solo", { on (lift) }); m.macro (1, amp, "volume", 2, 8); m.macro (2, door, "position"); m.macro (3, lift, "drive"); (void) near; ALL;
    }
    {
        Make m (reg, kStrokes, "The Adults Are Talking", "Muted eighths, clean, tight, hypnotic", 164, {}); m.tags (strokes (kNew, "the adults are talking 어덜츠 아 토킹 muted 뮤트 clean 클린 tight arpeggio").c_str()); m.instrument (0, -0.5f);
        const auto flat = m.add (0, 0, "dynamics.ota-blend", { { "blend", 45 } }); const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 3 }, { "treble", 6 }, { "bass", 3.5f } }); m.add (0, 2, "cab.delta-112k"); const auto near = m.add (0, 6, "reverb.near-air", { { "mix", 9 } }); const auto door = other (m, 20);
        m.song ("Muted", "Both Guitars", { both (door) }, "High Lead", { set (amp, { { "volume", 4.6f } }), set (near, { { "mix", 18 } }) }); m.macro (1, amp, "volume", 2, 8); m.macro (2, door, "position"); m.macro (3, flat, "blend"); ALL;
    }
    {
        Make m (reg, kStrokes, "Bad Decisions", "Eighties strum with a glossy chorus", 132, {}); m.tags (strokes (kNew, "bad decisions 배드 디시전스 80s chorus 코러스 strum glossy").c_str()); m.instrument();
        const auto dirt = m.spare (0, 0, "drive.moss", { { "drive", 4 }, { "tone", 6 } }); const auto amp = m.add (0, 1, "amp.transistor-chorus-120", { { "volume", 2 }, { "treble", 6 }, { "bass", 4 }, { "chorus", 1 } }); m.add (0, 2, "cab.solid-212"); const auto wide = m.add (0, 3, "modulation.compact-chorus", { { "rate", 2.6f }, { "depth", 4 }, { "blend", 36 } }); const auto hall = m.add (0, 6, "reverb.motion-room", { { "decay", 1.1f }, { "mix", 14 } });
        m.song ("Strum", "Lead Line", { on (dirt) }, "Dry", { off (wide), set (hall, { { "mix", 6 } }) }); m.macro (1, wide, "blend", 0, 70); m.macro (2, dirt, "drive"); m.macro (3, hall, "mix", 0, 40); (void) amp; ALL;
    }
}
#undef ALL
} // namespace nirvana_strokes

void nirvanaStrokesSongs (const mr::Registry& registry, std::vector<StarterRig>& all) { nirvana_strokes::cobain (registry, all); nirvana_strokes::strokesSongs (registry, all); }
