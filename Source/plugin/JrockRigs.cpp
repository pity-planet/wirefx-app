// Rigs for thirty-two songs of sixteen Japanese bands: a starting point for playing
// along, not a list of what stood in the studio. Song and band are named as the thing
// a rig is meant for; nobody named here has anything to do with this app.
//
// Two guitars: row 0 is one player, row 1 the other. Both hear the same strings, but
// row 1 plays them a moment later (a loose double without its dry sound) through other
// gear on the other side. The scenes say who is playing.
//
// Tempo: from public tempo lists where one was found. Where none was, no delay follows
// the tempo; its time is in milliseconds.

#include "RigMaker.h"

namespace jrock
{
using namespace rigs;

const char* const g = "J-rock";

void second (Make& m, float db, float pan, float timing = 16.0f)
{
    m.path (1, db, pan);
    m.link (0, 0, 1);
    m.add (1, 0, "modulation.take-doubler", { { "dry", -60 }, { "wet", 0 }, { "voices", 0 }, { "timing", timing }, { "slop", 45 } });
}
// How loud the second guitar is; 0 is silence.
BlockId player (Make& m, int column, float position = 100) { return m.add (1, column, "utility.volume", { { "position", position } }); }

void firstEight (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // Palm-muted verse on one side, the wall on both, and the quiet middle part with its long echoes.
        Make m (reg, g, "Rewrite", "ASIAN KUNG-FU GENERATION: thick band rhythm", 179, { -2.6f, -1.7f, 9.2f });
        m.tags ("リライト rewrite riraito 리라이트 ASIAN KUNG-FU GENERATION アジアン・カンフー・ジェネレーション アジカン ajikan AKFG AKG 아시안 쿵푸 제너레이션 아지캉 ソルファ sol-fa 솔파 j-rock jrock 제이락 일본 록 邦ロック guitar 기타 two guitars 투기타 rhythm 리듬 palm mute 팜뮤트 octave 옥타브 dub 강철의 연금술사 fullmetal alchemist");
        m.instrument (0, -0.6f);
        second (m, 4, 0.6f);
        const auto amp = m.add (0, 1, "amp.master-lead-50", { { "gain", 5.5f }, { "master", 4 }, { "treble", 5.5f }, { "middle", 7 }, { "bass", 5 }, { "presence", 5 } });
        m.add (0, 2, "cab.weave-412m");
        const auto echo = m.spare (0, 4, "delay.orbit", { { "note", k4 }, { "heads", 1 }, { "intensity", 4.5f }, { "mix", 48 }, { "spread", 80 } });
        const auto spring = m.spare (0, 5, "reverb.boxed-springs", { { "decay", 3.4f }, { "mix", 40 } });
        const auto dist = m.add (1, 1, "drive.brick", { { "gain", 6 }, { "bass", 6 }, { "middle", 6 }, { "treble", 5 } });
        m.add (1, 2, "cab.modern-412v");
        const auto other = player (m, 3, 0);
        m.song ("Muted Verse", "Chorus Wall", { set (amp, { { "gain", 6.5f } }), set (other, { { "position", 100 } }) }, "Dub Break", { set (amp, { { "input", 1 }, { "gain", 4 } }), on (echo), on (spring) });
        m.macro (1, amp, "gain", 2, 9); m.macro (2, other, "position"); m.macro (3, echo, "mix", 0, 70); m.macro (4, dist, "gain", 2, 9);
        all.push_back (m.done());
    }
    {   // One guitar strums at the edge of breaking up; the other picks, squeezed and without an amp, straight into a small speaker.
        Make m (reg, g, "Loop & Loop", "ASIAN KUNG-FU GENERATION: light, ringing", 168, { -6.5f, -1.4f, -1 });
        m.tags ("ループ＆ループ ループ&ループ loop and loop 루프 앤 루프 루프앤루프 ASIAN KUNG-FU GENERATION アジアン・カンフー・ジェネレーション アジカン ajikan AKFG AKG 아시안 쿵푸 제너레이션 아지캉 ソルファ sol-fa 솔파 j-rock jrock 제이락 일본 록 邦ロック guitar 기타 two guitars 투기타 crunch 크런치 arpeggio 아르페지오 strum 스트로크");
        m.instrument (0, -0.55f);
        second (m, 4, 0.6f, 12);
        const auto push = m.spare (0, 0, "drive.maple", { { "drive", 0.9f }, { "tone", 5.5f } });
        const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 4.6f }, { "treble", 6 }, { "bass", 4 }, { "cut", 3 } });
        m.add (0, 2, "cab.chapel-212");
        const auto room = m.add (0, 4, "reverb.motion-room", { { "decay", 0.9f }, { "mix", 26 } });
        m.add (1, 1, "dynamics.vca-sustain", { { "sustain", 6.5f }, { "attack", 6 }, { "tone", 6 } });
        m.add (1, 2, "cab.studio-110");
        const auto other = player (m, 3, 0);
        const auto slap = m.add (1, 4, "delay.reel", { { "time", 118 }, { "heads", 0 }, { "feedback", 12 }, { "mix", 30 } });
        m.song ("Crunch Riff", "Strum and Pick", { set (other, { { "position", 100 } }) }, "Full Chorus", { on (push), set (other, { { "position", 88 } }), set (room, { { "mix", 32 } }) });
        m.macro (1, amp, "volume", 2.5f, 7); m.macro (2, other, "position"); m.macro (3, slap, "mix", 0, 55); m.macro (4, room, "mix", 0, 55);
        all.push_back (m.done());
    }
    {   // A tight modern stack for the chords; the other side is a lead preamp without a power amp, for the solo it steps to the middle.
        Make m (reg, g, "Seishun Complex", "Kessoku Band: tight, clear-edged gain", 190, { -8.4f, -1.1f, 1.4f });
        m.tags ("青春コンプレックス seishun complex seisyun youth complex 청춘 콤플렉스 청춘콤플렉스 結束バンド kessoku band 결속밴드 결속 밴드 ぼっち・ざ・ろっく bocchi the rock 봇치 더 록 봇치더록 외톨이 더 록 j-rock jrock 제이락 일본 록 邦ロック anime 애니 guitar 기타 two guitars 투기타 high gain 하이게인 riff 리프 solo 솔로 lead 리드");
        m.instrument (0, -0.6f);
        second (m, -6, 0.6f, 14);
        m.add (0, 0, "dynamics.tight-gate", { { "gate", 3 } });
        const auto amp = m.add (0, 1, "amp.hot-british-100", { { "channel", 1 }, { "gain", 5 }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 6 }, { "presence", 4 } });
        m.add (0, 2, "cab.tuned-212", { { "lowcut", 80 } });
        const auto echo = m.spare (0, 4, "delay.courtesy", { { "note", k8D }, { "mix", 34 }, { "feedback", 28 } });
        const auto tight = m.add (1, 1, "drive.needle", { { "drive", 1 }, { "attack", 4 }, { "level", 8.5f } });
        const auto lead = m.add (1, 2, "drive.foundry", { { "drive", 5 }, { "gain", 0 }, { "bass", 6 }, { "mid", 6 }, { "treble", 5.5f }, { "presence", 6 } });
        m.add (1, 3, "cab.cross-412");
        m.add (0, 5, "reverb.motion-room", { { "decay", 0.5f }, { "mix", 12 } });
        const auto other = player (m, 4, 70);
        m.song ("Riff", "Chorus", { set (amp, { { "gain", 5.8f } }), set (other, { { "position", 100 } }) }, "Solo", { on (echo), set (amp, { { "gain", 6.5f }, { "middle", 7 } }), set (lead, { { "drive", 7 } }), set (other, { { "position", 55 } }) });
        m.macro (1, amp, "gain", 2, 9); m.macro (2, other, "position"); m.macro (3, echo, "mix", 0, 60); m.macro (4, tight, "attack");
        all.push_back (m.done());
    }
    {   // The clean channel is pushed for the cut chords; the lead has its own drive, a small closed speaker and the echo. The scenes hand the song over.
        Make m (reg, g, "Guitar to Kodoku to Aoi Hoshi", "Kessoku Band: cut chords, singing mids", 193, { -5.3f, -2.5f, -1 });
        m.tags ("ギターと孤独と蒼い惑星 guitar, loneliness and blue planet guitar to kodoku to aoi hoshi 기타와 고독과 푸른 행성 기타와 고독과 창백한 행성 結束バンド kessoku band 결속밴드 결속 밴드 ぼっち・ざ・ろっく bocchi the rock 봇치 더 록 봇치더록 j-rock jrock 제이락 일본 록 邦ロック anime 애니 two guitars 투기타 rhythm 리듬 cutting 커팅 lead 리드 midrange 중역");
        m.instrument (0, 0.5f);
        second (m, -5, -0.5f, 10);
        const auto push = m.add (0, 0, "drive.moss", { { "drive", 2.5f }, { "tone", 6.5f } });
        const auto amp = m.add (0, 1, "amp.destroyer-80", { { "channel", 0 }, { "volume", 5.5f }, { "treble", 7.5f }, { "middle", 5 }, { "bass", 2.5f }, { "presence", 7 } });
        m.add (0, 2, "cab.lead-112", { { "lowcut", 120 } });
        const auto level = m.add (0, 3, "utility.volume", { { "position", 100 } });
        const auto lead = m.add (1, 1, "drive.ember", { { "drive", 7 }, { "tone", 6 }, { "peak", 1 } });
        m.add (1, 2, "filter.eq-param3", { { "midGain", 4 }, { "midFreq", 900 }, { "lowCut", 130 } });
        m.add (1, 3, "cab.junior-112");
        const auto other = player (m, 4, 0);
        const auto echo = m.add (1, 5, "delay.clear", { { "note", k8 }, { "mix", 26 }, { "feedback", 24 }, { "highcut", 6000 } });
        m.song ("Cut Chords", "Both Guitars", { set (push, { { "drive", 4 } }), set (other, { { "position", 90 } }) }, "Lead in Front", { set (level, { { "position", 45 } }), set (other, { { "position", 100 } }), set (echo, { { "mix", 36 } }) });
        m.macro (1, push, "drive"); m.macro (2, lead, "drive", 2, 10); m.macro (3, other, "position"); m.macro (4, echo, "mix", 0, 55); m.macro (5, amp, "volume", 3, 8);
        all.push_back (m.done());
    }
    {   // The amp's own clean channel for the voice, its hardest one for the chorus. In the last scene a gate cuts every stop, and nothing rings on.
        Make m (reg, g, "The Beginning", "ONE OK ROCK: high gain with hard stops", 89, { 0.4f, -1.2f, -0.6f });
        m.tags ("the beginning 더 비기닝 비기닝 ONE OK ROCK ワンオクロック ワンオク oneokrock wan oku OOR 원오크록 원 오크 록 원옥 人生×僕＝ jinsei kakete boku wa jinsei x boku 인생x나 るろうに剣心 rurouni kenshin 바람의 검심 j-rock jrock 제이락 일본 록 邦ロック guitar 기타 high gain 하이게인 heavy 헤비 clean 클린 breakdown 브레이크다운 stop 스톱");
        m.instrument();
        const auto gate = m.add (0, 0, "dynamics.hard-gate", { { "open", -58 }, { "close", -64 }, { "decay", 90 } });
        const auto tight = m.spare (0, 1, "drive.sorrel", { { "gain", 1.5f }, { "tone", 7 }, { "level", 7 }, { "mode", 2 } });
        const auto amp = m.add (0, 2, "amp.twin-rectifier-100", { { "mode", 0 }, { "gain", 4 }, { "master", 5 }, { "treble", 8 }, { "middle", 5 }, { "bass", 1 }, { "presence", 7 } });
        m.add (0, 3, "cab.deep-412", { { "lowcut", 150 } });
        const auto twice = m.spare (0, 4, "modulation.take-doubler", { { "voices", 1 }, { "wet", -2 }, { "slop", 30 } });
        const auto echo = m.add (0, 5, "delay.driftduck", { { "time", 505 }, { "mix", 32 }, { "feedback", 34 }, { "mode", 2 } });
        const auto hall = m.add (0, 6, "reverb.open-hall", { { "time", 3.4f }, { "level", 46 }, { "lowcut", 150 } });
        m.song ("Quiet Verse", "Chorus", { on (tight), set (amp, { { "mode", 3 }, { "gain", 5.5f }, { "master", 3 }, { "middle", 5.5f }, { "bass", 1 }, { "treble", 7.5f } }), on (twice), set (echo, { { "mix", 12 } }), set (hall, { { "level", 20 }, { "time", 1.8f } }) },
                "Hard Stops", { set (gate, { { "open", -42 }, { "close", -47 }, { "decay", 20 } }), on (tight), set (amp, { { "mode", 3 }, { "gain", 6 }, { "master", 3 }, { "middle", 4.5f }, { "bass", 1.2f }, { "treble", 7.5f } }), on (twice), off (echo), off (hall) });
        m.macro (1, amp, "gain", 2, 9); m.macro (2, gate, "open", -70, -34); m.macro (3, hall, "level", 0, 70); m.macro (4, echo, "mix", 0, 60);
        all.push_back (m.done());
    }
    {   // The lows stay clean and level, the grit lives above 200 Hz in its own speaker.
        Make m (reg, g, "Deeper Deeper", "ONE OK ROCK: bass that carries the band", 160, { -4.4f, -0.2f, 2.2f });
        m.plays (Plays::bass);
        m.tags ("deeper deeper 디퍼 디퍼 ONE OK ROCK ワンオクロック ワンオク oneokrock OOR 원오크록 원 오크 록 원옥 人生×僕＝ jinsei kakete boku wa jinsei x boku 인생x나 j-rock jrock 제이락 일본 록 邦ロック bass 베이스 ベース slap 슬랩 groove 그루브 drive 드라이브 fingers 핑거");
        m.instrument();
        m.path (1, -1.0f);
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 } });
        m.split (1, 0, 1, 200);
        const auto amp = m.add (0, 1, "amp.touring-1200", { { "gain", 4 }, { "compression", 3 }, { "bass", 6 }, { "middle", 5 }, { "treble", 5 } });
        m.add (0, 2, "cab.flag-b410");
        const auto grit = m.add (1, 1, "drive.cobalt", { { "drive", 4 }, { "blend", 6 }, { "high-mid", 6 }, { "treble", 5.5f }, { "attack", 1 } });
        m.add (1, 2, "cab.north-b212");
        const auto wah = m.spare (1, 3, "filter.env-touch", { { "range", 1 }, { "sens", 60 }, { "resonance", 60 }, { "effect", 85 }, { "direct", 30 } });
        m.song ("Groove", "Driven Chorus", { set (grit, { { "drive", 7 }, { "blend", 8 } }), set (amp, { { "middle", 6 } }) }, "Quack Fill", { on (wah), set (grit, { { "drive", 3 } }) });
        m.macro (1, grit, "drive"); m.macro (2, grit, "blend"); m.macro (3, wah, "sens"); m.macro (4, amp, "bass", 2, 9);
        all.push_back (m.done());
    }
    {   // Thin, bright and very fast: hardly any bass, a hard filter wide open, a dry room. The clean scene is for tapping, with short clear repeats.
        Make m (reg, g, "Telecastic fake show", "Ling Tosite Sigure: razor attack, clean taps", 178, { -12.3f, -6.4f, -0.9f });
        m.tags ("telecastic fake show 텔레캐스틱 페이크 쇼 凛として時雨 ling tosite sigure rin toshite shigure 린토시테시구레 린토시테 시구레 린시구레 TK 345 just a moment j-rock jrock 제이락 일본 록 邦ロック post hardcore 포스트 하드코어 math rock 매스락 guitar 기타 telecaster 텔레캐스터 tapping 태핑 sharp 날카로운 high gain noise");
        m.instrument();
        m.add (0, 0, "dynamics.ota-squash", { { "sustain", 5.5f }, { "attack", 5 } });
        const auto edge = m.add (0, 1, "drive.flint", { { "distortion", 5 }, { "filter", 2.5f }, { "level", 4 } });
        const auto up = m.spare (0, 2, "pitch.twin-shift", { { "pitch1", 12 }, { "level1", 60 }, { "voices", 0 }, { "mode1", 0 } });
        const auto amp = m.add (0, 3, "amp.black-panel-85", { { "volume", 3.5f }, { "treble", 6.5f }, { "middle", 6 }, { "bass", 7 }, { "bright", 1 } });
        m.add (0, 4, "cab.stage-212n", { { "lowcut", 90 } });
        const auto echo = m.spare (0, 5, "delay.lattice", { { "time", 253 }, { "timeb", 337 }, { "mix", 38 }, { "feedback", 34 }, { "feedbackb", 34 }, { "cross", 30 } });
        const auto room = m.add (0, 6, "reverb.near-air", { { "mix", 30 }, { "size", 1 } });
        m.song ("Razor Riff", "Clean Taps", { off (edge), on (echo), set (room, { { "mix", 42 } }) }, "Scream", { set (edge, { { "distortion", 7.5f }, { "filter", 1.5f } }), on (up), set (room, { { "mix", 40 } }) });
        m.macro (1, edge, "distortion"); m.macro (2, edge, "filter", 0, 6); m.macro (3, echo, "mix", 0, 60); m.macro (4, amp, "treble", 3, 10);
        all.push_back (m.done());
    }
    {   // Picked, no amp: the drive's own balance keeps the note under the noise. Second scene without it.
        Make m (reg, g, "JPOP Xfile", "Ling Tosite Sigure: rough picked bass layer", 190, { -11.2f, 7.5f, -1.5f });
        m.plays (Plays::bass);
        m.tags ("jpop xfile j-pop x-file x file 제이팝 엑스파일 凛として時雨 ling tosite sigure rin toshite shigure 린토시테시구레 린토시테 시구레 린시구레 345 miyoko just a moment j-rock jrock 제이락 일본 록 邦ロック post hardcore 포스트 하드코어 bass 베이스 ベース pick 피크 distortion 디스토션 rough 거친 noise");
        m.instrument();
        m.add (0, 0, "dynamics.fet-limiter", { { "input", 5.5f }, { "attack", 5 }, { "release", 7 }, { "ratio", 1 } });
        const auto grit = m.add (0, 1, "drive.kelp", { { "gain", 6 }, { "balance", 6 }, { "low", 6 }, { "high", 6.5f } });
        const auto clank = m.add (0, 2, "filter.eq-param3", { { "midGain", 4 }, { "midFreq", 1500 }, { "lowGain", 2 }, { "lowFreq", 90 } });
        m.add (0, 3, "cab.nord-b410");
        const auto wide = m.spare (0, 4, "modulation.studio-chorus", { { "rate", 0.35f }, { "depth", 45 }, { "lowcut", 260 } });
        const auto echo = m.spare (0, 5, "delay.converter", { { "time", 316 }, { "mix", 32 }, { "feedback", 46 }, { "bits", 10 } });
        const auto room = m.add (0, 6, "reverb.small-space", { { "wet", 1.6f }, { "decay", 0.5f } });
        m.song ("Pick Grind", "Open Verse", { off (grit), on (wide), set (room, { { "wet", 3 } }) }, "Noise Peak", { set (grit, { { "gain", 9 }, { "balance", 8 } }), set (clank, { { "midGain", 7 } }), on (echo) });
        m.macro (1, grit, "gain"); m.macro (2, grit, "balance"); m.macro (3, clank, "midGain", -4, 10); m.macro (4, echo, "mix", 0, 55);
        all.push_back (m.done());
    }
}

void secondEight (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // Everything in front stays dry and even; the space opens only in the last scene.
        Make m (reg, g, "Chronostasis", "Kinoko Teikoku: clear, slow night groove", 83, { -5.8f, -0.2f, -4.4f });
        m.tags ("クロノスタシス chronostasis kuronosutashisu 크로노스타시스 きのこ帝国 kinoko teikoku 키노코테이코쿠 키노코 테이코쿠 키노코제국 버섯제국 フェイクワールドワンダーランド fake world wonderland 페이크 월드 원더랜드 j-rock jrock 제이락 일본 록 邦ロック guitar 기타 clean 클린 cutting 커팅 arpeggio 아르페지오 chorus 코러스 city pop 시티팝 night 밤 산책");
        m.instrument();
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 5 } });
        const auto amp = m.add (0, 1, "amp.black-panel-pro", { { "volume", 3.2f }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.delta-112k");
        const auto chorus = m.add (0, 3, "modulation.ensemble-chorus", { { "level", 4 }, { "trim", 0 }, { "intensity", 3.5f }, { "output", 0 }, { "rate", 2.5f } });
        const auto echo = m.spare (0, 4, "delay.felt", { { "note", k8D }, { "mix", 30 }, { "feedback", 34 } });
        const auto hall = m.add (0, 5, "reverb.era-rack", { { "mode", 4 }, { "decay", 1.4f }, { "mix", 18 } });
        m.song ("Night Cutting", "Arpeggio", { on (echo), set (hall, { { "mix", 28 }, { "decay", 2.2f } }) }, "Outro Haze", { on (echo), set (echo, { { "mix", 46 }, { "feedback", 52 } }), set (chorus, { { "intensity", 6 }, { "output", 1 } }), set (hall, { { "mode", 6 }, { "mix", 52 }, { "decay", 5 } }) });
        m.macro (1, chorus, "intensity"); m.macro (2, echo, "mix", 0, 60); m.macro (3, hall, "mix", 0, 70); m.macro (4, amp, "volume", 2, 6);
        all.push_back (m.done());
    }
    {   // The strum itself stays dry in the middle, the flood runs beside it on its own row and can be drained with one macro.
        Make m (reg, g, "Tokyo", "Kinoko Teikoku: slow strum that floods open", 81, { -2.5f, -0.6f, -0.6f });
        m.tags ("東京 tokyo toukyou 도쿄 동경 きのこ帝国 kinoko teikoku 키노코테이코쿠 키노코 테이코쿠 키노코제국 버섯제국 フェイクワールドワンダーランド fake world wonderland 페이크 월드 원더랜드 j-rock jrock 제이락 일본 록 邦ロック shoegaze 슈게이즈 guitar 기타 fuzz 퍼즈 wall 벽 strum 스트로크 ballad 발라드 reverb 리버브");
        m.instrument (-1);
        m.path (1, -2);
        const auto fuzz = m.spare (0, 0, "fuzz.loam", { { "sustain", 6.5f }, { "tone", 3.8f }, { "mid", 4 } });
        const auto amp = m.add (0, 1, "amp.top-boost-modern", { { "volume", 4.2f }, { "treble", 5 }, { "bass", 5.5f }, { "cut", 5 }, { "master", 7 } });
        m.add (0, 2, "cab.chapel-212g");
        m.link (3, 0, 1);
        const auto twins = m.add (1, 3, "delay.twin", { { "time", 370 }, { "time2", 556 }, { "mode", 2 }, { "mix", 60 }, { "feedback", 30 }, { "feedback2", 30 } });
        const auto flood = m.add (1, 4, "reverb.cumulus", { { "decay", 5 }, { "mix", 100 }, { "mod", 40 }, { "tone", 5 } });
        const auto drain = m.add (1, 5, "utility.volume", { { "position", 45 } });
        m.song ("Slow Strum", "Chorus Flood", { on (fuzz), set (drain, { { "position", 80 } }) }, "Last Wall", { on (fuzz), set (fuzz, { { "sustain", 9.5f } }), set (amp, { { "volume", 5.5f } }), set (flood, { { "decay", 9 }, { "tone", 6.5f } }), set (drain, { { "position", 100 } }) });
        m.macro (1, fuzz, "sustain"); m.macro (2, drain, "position"); m.macro (3, flood, "decay", 1, 20); m.macro (4, twins, "mix", 0, 100);
        all.push_back (m.done());
    }
    {   // Fingers on a big valve amp turned low. The second scene digs in, the third climbs up the neck with a soft chorus over the lows.
        Make m (reg, g, "Shuraba (adult ver.)", "Tokyo Jihen: firm, tidy finger bass", 120, { 4.4f, -5.4f, 6.8f });
        m.plays (Plays::bass);
        m.tags ("修羅場 adult ver. shuraba the rat's-nest rats nest 수라장 슈라바 東京事変 tokyo jihen tokyo incidents 동경사변 도쿄지헨 도쿄 지헨 도쿄사변 椎名林檎 sheena ringo shiina ringo 시이나 링고 亀田誠治 kameda seiji 카메다 세이지 大人 adult otona 어른 j-rock jrock 제이락 일본 록 邦ロック bass 베이스 ベース fingers 핑거 핑거링 jazz 재즈 tight 단정한");
        m.instrument();
        const auto comp = m.add (0, 0, "dynamics.vari-mu", { { "threshold", 5 }, { "output", 4 } });
        const auto push = m.spare (0, 1, "drive.umber", { { "drive", 4 }, { "blend", 6 } });
        const auto amp = m.add (0, 2, "amp.stadium-300", { { "volume", 3.6f }, { "bass", 4 }, { "bassSel", 2 }, { "middle", 7.5f }, { "midfreq", 0 }, { "treble", 7 }, { "inp", 1 } });
        m.add (0, 3, "cab.flag-b810", { { "mix", 55 } });
        const auto lines = m.spare (0, 4, "modulation.studio-chorus", { { "rate", 0.45f }, { "depth", 40 }, { "lowcut", 260 } });
        const auto plate = m.add (0, 5, "reverb.quick-sheet", { { "wet", 1.2f }, { "decay", 1.4f }, { "locut", 5 } });
        m.song ("Fingers", "Dig In", { on (push), set (amp, { { "volume", 4.6f } }) }, "High Register", { on (lines), set (comp, { { "threshold", 6.5f } }), set (amp, { { "middle", 8 }, { "midfreq", 1 }, { "treble", 8.5f } }) });
        m.macro (1, amp, "volume", 2, 8); m.macro (2, push, "drive"); m.macro (3, comp, "threshold"); m.macro (4, plate, "wet", 0, 5);
        all.push_back (m.done());
    }
    {   // Short chords that leave the piano its place; for the lead line a slowly turning speaker.
        Make m (reg, g, "Toumei Ningen", "Tokyo Jihen: light crunch, a piano on keys", 163, { -10.8f, 1.7f, 5.1f });
        m.tags ("透明人間 toumei ningen tomei ningen invisible man 투명인간 토메이닌겐 東京事変 tokyo jihen tokyo incidents 동경사변 도쿄지헨 도쿄 지헨 도쿄사변 椎名林檎 sheena ringo shiina ringo 시이나 링고 浮雲 ukigumo 우키구모 大人 adult otona 어른 j-rock jrock 제이락 일본 록 邦ロック guitar 기타 crunch 크런치 cutting 커팅 offbeat 오프비트 jazz 재즈 piano pop 피아노 keys synth 건반 신스");
        m.instrument();
        m.add (0, 0, "dynamics.shunt-jfet", { { "sustain", 5 } });
        const auto push = m.spare (0, 1, "drive.juniper", {});
        const auto amp = m.add (0, 2, "amp.class-a-30", { { "volumeb", 4 }, { "treble", 5.5f }, { "bass", 6 }, { "cut", 4.5f } });
        m.add (0, 3, "cab.mixed-212", { { "lowcut", 80 } });
        const auto drum = m.spare (0, 4, "modulation.rotary-drum", { { "speed", 0 }, { "mix", 80 }, { "drive", 1 } });
        const auto plate = m.add (0, 5, "reverb.studio-plate", { { "decay", 1.2f }, { "mix", 20 }, { "lowcut", 200 } });
        // The piano: bright, quick to let go, on the same plate.
        const auto keys = m.keys (1, "synth.attack-and-air", { -7.7f, 5.6f, 8.3f }, { { "sound", 2 }, { "cutoff", 16 }, { "eq-low", -1.5f }, { "eq-high", 3 }, { "tone-balance", 28 }, { "release", -20 }, { "velocity", 85 }, { "chorus", 1 }, { "reverb", 1 } });
        m.link (5, 1, 0, -4);
        m.song ("Offbeat Cuts", "Chorus Crunch", { on (push), set (amp, { { "volumeb", 4.8f } }), set (keys, { { "cutoff", 20 } }) }, "Turning Lead", { on (push), on (drum), set (plate, { { "decay", 2.2f }, { "mix", 32 } }), set (keys, { { "cutoff", 12 } }) });
        m.macro (1, amp, "volumeb", 2.5f, 7); m.macro (2, drum, "mix"); m.macro (3, plate, "mix", 0, 55);
        all.push_back (m.done());
    }
    {   // Two saturated guitars far apart, both shut by the same hard gate; nothing but the cabinets' own room.
        Make m (reg, g, "Salamander", "ELLEGARDEN: short palm mutes, two walls", 134, { -9.6f, 0.1f, 1.6f });
        m.tags ("salamander サラマンダー sarumandaa 샐러맨더 살라만더 ELLEGARDEN エルレガーデン エルレ ellegarden 엘르가든 엘레가든 細美武士 hosomi takeshi 호소미 타케시 ELEVEN FIRE CRACKERS 일레븐 파이어 크래커스 j-rock jrock 제이락 일본 록 邦ロック melodic punk 멜로코어 펑크 guitar 기타 two guitars 투기타 palm mute 팜뮤트 high gain 하이게인 octave 옥타브 riff 리프");
        m.instrument (0, -0.7f);
        second (m, 7, 0.7f, 13);
        const auto gate = m.add (0, 0, "dynamics.hard-gate", { { "open", -46 }, { "close", -51 }, { "decay", 30 } });
        const auto amp = m.add (0, 1, "amp.saturation-100", { { "channel", 2 }, { "gain", 5 }, { "treble", 5 }, { "middle", 5.5f }, { "bass", 4.5f }, { "presence", 5 } });
        m.add (0, 2, "cab.even-412");
        m.add (1, 1, "dynamics.hard-gate", { { "open", -46 }, { "close", -51 }, { "decay", 30 } });
        const auto dist = m.add (1, 2, "drive.granite", { { "dist", 6.5f }, { "tone", 4.5f }, { "turbo", 0 } });
        m.add (1, 3, "cab.slab-412");
        const auto up = m.spare (0, 3, "pitch.twin-shift", { { "pitch1", 12 }, { "level1", 65 }, { "voices", 0 }, { "mode1", 1 } });
        const auto echo = m.spare (0, 4, "delay.nightbucket", { { "note", k8D }, { "mix", 28 }, { "regen", 30 } });
        const auto other = player (m, 4);
        m.song ("Palm Mute", "Open Chorus", { set (gate, { { "decay", 90 } }), set (amp, { { "gain", 5.8f }, { "master", 3.5f } }) }, "Octave Lead", { on (up), on (echo), set (other, { { "position", 70 } }) });
        m.macro (1, amp, "gain", 2, 9); m.macro (2, dist, "dist", 2, 10); m.macro (3, gate, "open", -65, -36); m.macro (4, other, "position");
        all.push_back (m.done());
    }
    {   // One guitar, one loud mid-forward amp, one machine that makes a second take of it. No gate: it has to breathe at this speed.
        Make m (reg, g, "Fire Cracker", "ELLEGARDEN: fast downstrokes up front", 184, { -6, -2.1f, -2.2f });
        m.tags ("fire cracker firecracker 파이어 크래커 파이어크래커 ELLEGARDEN エルレガーデン エルレ 엘르가든 엘레가든 細美武士 hosomi takeshi 호소미 타케시 ELEVEN FIRE CRACKERS 일레븐 파이어 크래커스 j-rock jrock 제이락 일본 록 邦ロック melodic punk 멜로코어 펑크 punk guitar 기타 rhythm 리듬 downstroke 다운피킹 fast 빠른");
        m.instrument();
        const auto push = m.add (0, 0, "drive.dune", { { "drive", 1.5f }, { "spectrum", 6 }, { "bass", 0 } });
        const auto amp = m.add (0, 1, "amp.thick-british-100", { { "gain", 5 }, { "treble", 6 }, { "middle", 7 }, { "bass", 6 } });
        m.add (0, 2, "cab.birch-212");
        const auto tape = m.add (0, 3, "delay.doubler", { { "time1", 8 }, { "time", 27 }, { "vol2", -4 }, { "pan1", -55 }, { "pan2", 80 }, { "wow2", 20 } });
        const auto room = m.spare (0, 5, "reverb.deep-room", { { "mode", 2 }, { "decay", 0.8f }, { "mix", 26 } });
        m.song ("Downstrokes", "Chorus", { set (amp, { { "gain", 6 } }), set (tape, { { "vol2", 0 } }), on (room) }, "Half Time", { set (push, { { "drive", 4 }, { "spectrum", 5 } }), set (tape, { { "vol2", 0 } }), on (room), set (room, { { "decay", 2 }, { "mix", 38 } }) });
        m.macro (1, amp, "gain", 2, 9); m.macro (2, tape, "vol2", -40, 3); m.macro (3, room, "mix", 0, 60); m.macro (4, push, "drive");
        all.push_back (m.done());
    }
    {   // A loud clean amp hit until it splinters, and against it a blues pedal turned far up. Both stand in the same tiled room.
        Make m (reg, g, "Toumei Shoujo", "NUMBER GIRL: slashing chords, raw attack", 176, { -9.8f, -1.8f, -1.9f });
        m.tags ("透明少女 toumei shoujo tomei shojo transparent girl 투명소녀 토메이쇼죠 NUMBER GIRL ナンバーガール nambagaru numbergirl 넘버걸 넘버 걸 向井秀徳 mukai shutoku 무카이 슈토쿠 田渕ひさ子 tabuchi hisako 타부치 히사코 SCHOOL GIRL DISTORTIONAL ADDICT 스쿨 걸 디스토셔널 어딕트 j-rock jrock 제이락 일본 록 邦ロック indie 인디 post punk guitar 기타 two guitars 투기타 telecaster 텔레캐스터 raw 거친 noise 노이즈");
        m.instrument (0, -0.6f);
        second (m, 2, 0.6f, 20);
        const auto amp = m.add (0, 1, "amp.high-headroom-100", { { "volumeb", 6.2f }, { "treble", 7 }, { "middle", 5 }, { "bass", 2.5f }, { "presence", 7 }, { "master", 7 } });
        m.add (0, 2, "cab.head-412");
        const auto tiles = m.add (0, 4, "reverb.tiled-bath", { { "decay", 0.7f }, { "mix", 24 } });
        const auto blue = m.add (1, 1, "drive.cedar", { { "gain", 8 }, { "tone", 7 } });
        m.add (1, 2, "cab.weave-412h");
        const auto other = player (m, 3, 0);
        m.add (1, 4, "reverb.tiled-bath", { { "decay", 0.9f }, { "mix", 28 } });
        m.song ("Slashed Chords", "Both Guitars", { set (other, { { "position", 100 } }) }, "Howling Lead", { set (other, { { "position", 100 } }), set (blue, { { "gain", 10 }, { "tone", 8 } }), set (amp, { { "volumeb", 7.5f }, { "treble", 8 } }), set (tiles, { { "decay", 1.4f }, { "mix", 34 } }) });
        m.macro (1, blue, "gain"); m.macro (2, other, "position"); m.macro (3, tiles, "mix", 0, 60); m.macro (4, amp, "volumeb", 3, 9);
        all.push_back (m.done());
    }
    {   // A cheap two-twelve driven by an old orange distortion: narrow, crowded, all in one place. Later the song slows down and drifts away in echoes.
        Make m (reg, g, "Nichijou ni Ikiru Shoujo", "NUMBER GIRL: dense rush, then a slow drift", 150, { -8.2f, -2.8f, 0.6f });
        m.tags ("日常に生きる少女 nichijou ni ikiru shoujo nichijo ni ikiru shojo everyday girl girl living in the everyday 일상에 사는 소녀 일상을 사는 소녀 일상에 살아가는 소녀 NUMBER GIRL ナンバーガール numbergirl 넘버걸 넘버 걸 向井秀徳 mukai shutoku 무카이 슈토쿠 田渕ひさ子 tabuchi hisako 타부치 히사코 SCHOOL GIRL DISTORTIONAL ADDICT j-rock jrock 제이락 일본 록 邦ロック indie 인디 guitar 기타 rhythm 리듬 distortion 디스토션 dense 밀도 tremolo picking 트레몰로");
        m.instrument();
        const auto dist = m.add (0, 0, "drive.slate", { { "dist", 5.5f }, { "tone", 5 } });
        const auto amp = m.add (0, 1, "amp.catalogue-60", { { "volume", 4.8f }, { "treble", 6 }, { "bass", 4 } });
        m.add (0, 2, "cab.catalogue-212");
        const auto echo = m.spare (0, 4, "delay.slide", { { "time", 410 }, { "mix", 40 }, { "sustain", 5 }, { "spread", 60 } });
        const auto room = m.add (0, 5, "reverb.stairwell", { { "decay", 1.1f }, { "mix", 16 } });
        m.song ("Rush", "Crash", { set (dist, { { "dist", 8 }, { "tone", 6 } }), set (amp, { { "volume", 6 } }) }, "Slow Drift", { off (dist), set (amp, { { "volume", 4 } }), on (echo), set (room, { { "decay", 3 }, { "mix", 42 } }) });
        m.macro (1, dist, "dist"); m.macro (2, amp, "volume", 2.5f, 9); m.macro (3, echo, "mix", 0, 65); m.macro (4, room, "mix", 0, 65);
        all.push_back (m.done());
    }
}

void thirdEight (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // An electric played with both hands on the neck, and a wooden body beside it. The first one alone, the second alone, then the two.
        Make m (reg, g, "Goodbye", "toe: clean taps and a wooden second guitar", 138, { 2, 10.1f, 1 });
        m.tags ("グッドバイ goodbye good bye guddobai 굿바이 굿 바이 toe トー 토 토에 feat. 土岐麻子 toki asako 토키 아사코 For Long Tomorrow 포 롱 투모로우 new sentimentality j-rock jrock 제이락 일본 록 邦ロック post rock 포스트 록 math rock 매스락 guitar 기타 two guitars 투기타 clean 클린 tapping 태핑 acoustic 어쿠스틱 arpeggio 아르페지오");
        m.instrument (0, -0.5f);
        second (m, 4, 0.5f, 8);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -26 }, { "ratio", 3 }, { "attack", 14 }, { "level", 4 } });
        const auto amp = m.add (0, 1, "amp.black-panel-12", { { "volume", 3 }, { "treble", 6 }, { "bass", 3.5f } });
        m.add (0, 2, "cab.studio-112");
        const auto electric = m.add (0, 3, "utility.volume", { { "position", 100 } });
        const auto room = m.add (0, 4, "reverb.off-mic", { { "time", 0.6f }, { "level", 22 } });
        m.add (1, 1, "filter.eq-param3", { { "midGain", -5 }, { "midFreq", 380 }, { "highGain", 9 }, { "highFreq", 3000 } });
        const auto wood = m.add (1, 2, "filter.acoustic-shimmer", { { "body", 3.5f }, { "top", 8 }, { "shimmer", 5 } });
        m.add (1, 3, "dynamics.clean-comp", { { "threshold", -38 }, { "ratio", 8 }, { "attack", 0.1f }, { "release", 120 } });
        const auto other = player (m, 4, 0);
        const auto air = m.add (1, 5, "reverb.motion-room", { { "decay", 1.1f }, { "mix", 22 } });
        m.song ("Clean Taps", "Wooden Body", { set (electric, { { "position", 0 } }), set (other, { { "position", 100 } }) }, "Two Hands Each", { set (other, { { "position", 100 } }), set (room, { { "level", 34 }, { "time", 1.2f } }), set (air, { { "mix", 32 } }) });
        m.macro (1, amp, "volume", 2, 6); m.macro (2, other, "position"); m.macro (3, wood, "body"); m.macro (4, air, "mix", 0, 55);
        all.push_back (m.done());
    }
    {   // The right side answers the left once, a quarter of a second later, through another speaker: one part becomes two that interlock.
        Make m (reg, g, "After Image", "toe: one part that answers itself", 150, { -6.9f, -0.8f, -0.5f });
        m.tags ("after image afterimage アフターイメージ 애프터 이미지 애프터이미지 잔상 toe トー 토 토에 feat. 原田郁子 harada ikuko 하라다 이쿠코 clammbon 클램본 For Long Tomorrow 포 롱 투모로우 j-rock jrock 제이락 일본 록 邦ロック post rock 포스트 록 math rock 매스락 guitar 기타 two guitars 투기타 clean 클린 delay 딜레이 interlock 맞물림 arpeggio 아르페지오");
        m.instrument (0, -0.55f);
        m.path (1, -1.5f, 0.55f);
        const auto amp = m.add (0, 0, "amp.two-era-20", { { "volume", 4 }, { "treble", 7.5f }, { "bass", 2 }, { "tone", 6.5f } });
        m.link (1, 0, 1);
        m.add (0, 1, "cab.cream-112", { { "lowcut", 140 } });
        const auto answer = m.add (1, 1, "delay.clear", { { "time", 255 }, { "mix", 100 }, { "feedback", 0 }, { "width", 0 }, { "scale", 100 } });
        m.add (1, 2, "filter.eq-param3", { { "lowGain", -6 }, { "lowFreq", 180 }, { "midGain", 2 }, { "midFreq", 1400 } });
        m.add (1, 3, "cab.ranch-112");
        const auto other = player (m, 4, 90);
        const auto shake = m.spare (0, 3, "modulation.neon-tremolo", { { "intensity", 5 }, { "speed", 5 } });
        const auto sky = m.spare (0, 5, "reverb.clear-eight", { { "mode", 2 }, { "mix", 40 }, { "depth", 60 } });
        const auto sky2 = m.spare (1, 5, "reverb.clear-eight", { { "mode", 2 }, { "mix", 40 }, { "depth", 60 } });
        m.song ("Interlock", "Open Air", { on (sky), on (sky2) }, "Trembling", { on (shake), set (answer, { { "feedback", 45 } }), on (sky), on (sky2) });
        m.macro (1, answer, "time", 80, 600); m.macro (2, other, "position"); m.macro (3, answer, "feedback", 0, 75); m.macro (4, amp, "volume", 2, 7);
        all.push_back (m.done());
    }
    {   // The verse is one gritty amp. In the chorus a fuzz with its own closed cabinet joins on the right, and the two blur into one.
        Make m (reg, g, "more than words", "Hitsujibungaku: dense, wide alternative crunch", 130, { -0.6f, -2.7f, -2.7f });
        m.tags ("more than words モアザンワーズ 모어 댄 워즈 모어댄워즈 羊文学 hitsujibungaku hitsuji bungaku 히츠지분가쿠 히쓰지분가쿠 양문학 塩塚モエカ shiotsuka moeka 시오츠카 모에카 12 hugs like butterflies 呪術廻戦 jujutsu kaisen 주술회전 渋谷事変 시부야 사변 j-rock jrock 제이락 일본 록 邦ロック alternative 얼터너티브 shoegaze 슈게이즈 guitar 기타 crunch 크런치 fuzz 퍼즈 wall 벽");
        m.instrument (0, -0.45f);
        second (m, 0, 0.55f, 18);
        const auto amp = m.add (0, 1, "amp.plate-75", { { "volume", 5.8f }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 4.5f } });
        m.add (0, 2, "cab.plate-412");
        const auto swirl = m.add (0, 4, "reverb.swirl-hall", { { "level", 24 }, { "time", 2 } });
        const auto fuzz = m.add (1, 1, "fuzz.scree", { { "fuzz", 5.5f }, { "tone", 6 }, { "low", 2 } });
        m.add (1, 2, "cab.slab-412e");
        const auto other = player (m, 3, 0);
        m.add (1, 4, "reverb.swirl-hall", { { "level", 34 }, { "time", 3 } });
        m.song ("Gritty Verse", "Dense Chorus", { set (other, { { "position", 100 } }), set (swirl, { { "level", 34 } }) }, "Noise Outro", { set (other, { { "position", 100 } }), set (fuzz, { { "fuzz", 8.5f } }), set (amp, { { "volume", 7 } }), set (swirl, { { "level", 52 }, { "time", 4.5f } }) });
        m.macro (1, fuzz, "fuzz"); m.macro (2, other, "position"); m.macro (3, swirl, "level", 0, 70); m.macro (4, amp, "volume", 3, 9);
        all.push_back (m.done());
    }
    {   // The strings stay in the middle; behind them the same chords swell in without their attack and fill the sides.
        Make m (reg, g, "Eien no Blue", "Hitsujibungaku: soft strum, blue behind it", 144, { -7.8f, 0.1f, 0.9f });
        m.tags ("永遠のブルー eien no blue eternal blue 영원의 블루 영원한 블루 에이엔노블루 羊文学 hitsujibungaku hitsuji bungaku 히츠지분가쿠 양문학 塩塚モエカ shiotsuka moeka 시오츠카 모에카 12 hugs like butterflies j-rock jrock 제이락 일본 록 邦ロック alternative 얼터너티브 dream pop 드림팝 guitar 기타 clean 클린 strum 스트로크 soft 부드러운 swell 스웰 background 배경");
        m.instrument();
        m.path (1, 0);
        m.link (0, 0, 1);
        m.add (0, 0, "dynamics.ota-blend", { { "blend", 55 } });
        const auto push = m.add (0, 1, "drive.birch", { { "gain", 2 }, { "treble", 6 }, { "bass", 6 } });
        const auto amp = m.add (0, 2, "amp.wide-tweed", { { "volumeb", 3.6f }, { "tone", 6.5f } });
        m.add (0, 3, "cab.tweed-112");
        const auto swell = m.add (1, 0, "dynamics.auto-swell", { { "attack", 420 }, { "threshold", -48 } });
        m.add (1, 1, "filter.slope-cut", { { "hpFreq", 220 }, { "lpFreq", 5200 } });
        const auto blue = m.add (1, 2, "reverb.era-rack", { { "mode", 6 }, { "color", 1 }, { "mix", 90 }, { "decay", 4.5f }, { "moddepth", 60 } });
        const auto behind = m.add (1, 3, "utility.volume", { { "position", 55 } });
        m.song ("Soft Strum", "Blue Behind", { set (push, { { "gain", 4.5f } }), set (behind, { { "position", 90 } }) }, "Lift", { set (push, { { "gain", 7 } }), set (amp, { { "volumeb", 5 } }), set (behind, { { "position", 100 } }), set (blue, { { "decay", 7 } }) });
        m.macro (1, push, "gain"); m.macro (2, behind, "position"); m.macro (3, swell, "attack", 40, 1200); m.macro (4, blue, "decay", 1, 15);
        all.push_back (m.done());
    }
    {   // Slow arpeggio in a wide chorus, then full speed, then two leads in thirds. The thirds need the key: macro 3.
        Make m (reg, g, "Kurenai", "X JAPAN: arpeggio, speed riff, twin lead", 156, { -2.6f, -3.3f, -4.7f });
        m.tags ("紅 kurenai crimson 쿠레나이 홍 붉은 X JAPAN エックス エックスジャパン 엑스재팬 엑스 재팬 엑스 HIDE 히데 PATA 파타 YOSHIKI 요시키 BLUE BLOOD 블루 블러드 j-rock jrock 제이락 일본 록 邦ロック visual kei ヴィジュアル系 비주얼계 speed metal 스피드 메탈 guitar 기타 twin lead 트윈 리드 트윈기타 harmony 하모니 high gain 하이게인 clean intro 클린 인트로 arpeggio 아르페지오 solo 솔로");
        m.instrument();
        const auto push = m.spare (0, 0, "drive.fern", { { "drive", 2.5f } });
        const auto amp = m.add (0, 1, "amp.master-lead-100", { { "input", 1 }, { "gain", 3.5f }, { "master", 6 }, { "treble", 6.5f }, { "middle", 4 }, { "bass", 4 } });
        m.add (0, 2, "cab.modern-412t");
        const auto thirds = m.spare (0, 3, "pitch.scale-pair", { { "shift1", 9 }, { "voices", 0 }, { "mix", 50 }, { "key", 4 }, { "scale", 5 } });
        const auto lines = m.add (0, 4, "modulation.three-line-chorus", { { "rate", 0.45f }, { "mix", 50 } });
        const auto twice = m.spare (0, 5, "modulation.take-doubler", { { "voices", 1 }, { "wet", -3 }, { "slop", 30 } });
        const auto echo = m.spare (0, 6, "delay.rack83", { { "time", 380 }, { "mix", 26 }, { "feedback", 28 } });
        const auto hall = m.add (0, 7, "reverb.mellow-hall", { { "time", 3.6f }, { "level", 48 } });
        m.song ("Clean Intro", "Speed Riff", { on (push), set (amp, { { "input", 0 }, { "gain", 7 }, { "master", 3.5f }, { "middle", 6 } }), off (lines), on (twice), set (hall, { { "level", 14 }, { "time", 1.6f } }) },
                "Twin Lead", { on (push), set (push, { { "drive", 5 } }), set (amp, { { "input", 0 }, { "gain", 7.5f }, { "master", 3.5f }, { "middle", 7.5f } }), on (thirds), off (lines), on (echo), set (hall, { { "level", 34 }, { "time", 2.6f } }) });
        m.macro (1, amp, "gain", 2, 10); m.macro (2, thirds, "mix", 0, 60); m.macro (3, thirds, "key"); m.macro (4, hall, "level", 0, 70);
        all.push_back (m.done());
    }
    {   // One long note after the other: lead channel, round speaker, echo behind the note and never on top of it.
        Make m (reg, g, "Endless Rain", "X JAPAN: soft, long ballad lead", 78, { -7.8f, 1.5f, -0.3f });
        m.tags ("ENDLESS RAIN エンドレスレイン 엔드리스 레인 엔들리스 레인 앤들리스 레인 X JAPAN エックス エックスジャパン 엑스재팬 엑스 재팬 엑스 HIDE 히데 PATA 파타 YOSHIKI 요시키 BLUE BLOOD 블루 블러드 j-rock jrock 제이락 일본 록 邦ロック visual kei 비주얼계 ballad 발라드 guitar 기타 lead 리드 solo 솔로 sustain 서스테인 harmony 하모니 clean 클린");
        m.instrument();
        const auto amp = m.add (0, 0, "amp.cascade-two", { { "channel", 0 }, { "volume", 4 }, { "treble", 6 }, { "middle", 5 }, { "bass", 4 }, { "master", 5 } });
        m.add (0, 1, "cab.compact-112");
        const auto thirds = m.spare (0, 2, "pitch.scale-pair", { { "shift1", 9 }, { "voices", 0 }, { "mix", 48 }, { "key", 11 }, { "scale", 0 } });
        const auto echo = m.add (0, 4, "delay.courtesy", { { "time", 385 }, { "mix", 30 }, { "feedback", 34 }, { "ducking", 8 } });
        const auto plate = m.add (0, 5, "reverb.sheet-metal", { { "decay", 3.4f }, { "mix", 30 }, { "predelay", 40 } });
        m.song ("Quiet Chords", "Long Lead", { set (amp, { { "channel", 1 }, { "volume", 6.5f }, { "drive", 6 }, { "middle", 6.5f }, { "bass", 2.5f }, { "master", 3 } }) }, "Lead in Thirds", { set (amp, { { "channel", 1 }, { "volume", 6.5f }, { "drive", 6.5f }, { "middle", 7 }, { "bass", 2.5f }, { "master", 3 } }), on (thirds), set (echo, { { "mix", 38 } }), set (plate, { { "decay", 4.5f }, { "mix", 38 } }) });
        m.macro (1, amp, "drive", 3, 9); m.macro (2, echo, "mix", 0, 60); m.macro (3, plate, "mix", 0, 65); m.macro (4, thirds, "key");
        all.push_back (m.done());
    }
    {   // Transistor clean with a wide chorus: every string of the arpeggio stays separate. A drive in front for the chorus, a pushed flange for the lead.
        Make m (reg, g, "winter fall", "L'Arc-en-Ciel: wide, cold, clean arpeggio", 167, { -11.1f, 0.2f, 8.3f });
        m.tags ("winter fall winterfall ウィンターフォール 윈터 폴 윈터폴 L'Arc-en-Ciel L'Arc～en～Ciel ラルクアンシエル ラルク larc en ciel laruku 라르크 라르크 앙 시엘 라르크앙시엘 HYDE 하이도 ken 켄 HEART 하트 j-rock jrock 제이락 일본 록 邦ロック guitar 기타 clean 클린 chorus 코러스 arpeggio 아르페지오 wide 넓은 winter 겨울");
        m.instrument();
        m.add (0, 0, "dynamics.photo-sustain", { { "sustain", 4.5f }, { "mode", 1 } });
        const auto push = m.spare (0, 1, "drive.willow", { { "gain", 4 }, { "tone", 6.5f }, { "voice", 6 } });
        const auto amp = m.add (0, 2, "amp.transistor-chorus-120", { { "volume", 1.7f }, { "treble", 6.5f }, { "middle", 5 }, { "bass", 6.5f } });
        m.add (0, 3, "cab.solid-212");
        const auto chorus = m.add (0, 4, "modulation.paired-chorus", { { "mode", 3 }, { "mix", 55 } });
        const auto flange = m.spare (0, 5, "modulation.long-range-flanger", { { "speed", 2 }, { "range", 7 }, { "enhance", 5 }, { "mix", 45 } });
        const auto echo = m.add (0, 6, "delay.driftduck", { { "note", k8D }, { "mix", 26 }, { "feedback", 30 }, { "mode", 3 } });
        const auto hall = m.add (0, 7, "reverb.motion-hall", { { "decay", 2.6f }, { "mix", 26 } });
        m.song ("Arpeggio", "Strummed Chorus", { on (push), set (echo, { { "mix", 14 } }) }, "Swept Lead", { on (push), set (push, { { "gain", 7 } }), off (chorus), on (flange), set (echo, { { "note", k4 }, { "mix", 34 } }), set (hall, { { "mix", 34 } }) });
        m.macro (1, chorus, "mix", 0, 75); m.macro (2, echo, "mix", 0, 60); m.macro (3, hall, "mix", 0, 65); m.macro (4, push, "gain"); m.macro (5, amp, "volume", 1, 4);
        all.push_back (m.done());
    }
    {   // Starts almost bare and ends far away. The lead's echo is one long repeat that sinks into the hall.
        Make m (reg, g, "Niji", "L'Arc-en-Ciel: from bare chords to deep lead", 93, { 1.9f, -0.3f, -1.1f });
        m.tags ("虹 niji rainbow 니지 무지개 L'Arc-en-Ciel L'Arc～en～Ciel ラルクアンシエル ラルク larc en ciel laruku 라르크 라르크 앙 시엘 라르크앙시엘 HYDE 하이도 ken 켄 HEART 하트 j-rock jrock 제이락 일본 록 邦ロック guitar 기타 lead 리드 solo 솔로 deep 깊은 echo 에코 delay 딜레이 arpeggio 아르페지오 ballad 발라드");
        m.instrument();
        const auto boost = m.spare (0, 0, "drive.amber", { { "gain", 5 }, { "treble", 5.5f }, { "level", 5 } });
        const auto amp = m.add (0, 1, "amp.london-45", { { "volumeb", 4 }, { "treble", 8 }, { "middle", 5.5f }, { "bass", 0.5f }, { "presence", 8 } });
        m.add (0, 2, "cab.weave-412e", { { "lowcut", 200 }, { "position", 1.5f } });
        const auto phase = m.add (0, 3, "modulation.two-tower-phaser", { { "rateA", 1 }, { "rateB", 1.5f }, { "mix", 30 } });
        const auto echo = m.spare (0, 5, "delay.longbucket", { { "time", 410 }, { "feedback", 4 }, { "blend", 4.5f }, { "mod", 2 }, { "spread", 60 } });
        const auto deep = m.add (0, 6, "reverb.long-space", { { "wet", 2.6f }, { "decay", 2.8f }, { "locut", 2 } });
        m.song ("Bare Arpeggio", "Full Band", { off (phase), set (amp, { { "volumeb", 7 } }) }, "Deep Lead", { on (boost), off (phase), set (amp, { { "volumeb", 7.5f }, { "middle", 7 } }), on (echo), set (deep, { { "wet", 5.5f }, { "decay", 6 } }) });
        m.macro (1, amp, "volumeb", 2.5f, 9); m.macro (2, echo, "blend", 0, 8); m.macro (3, phase, "mix", 0, 60); m.macro (4, deep, "wet", 0, 8);
        all.push_back (m.done());
    }
}

void lastEight (const Registry& reg, std::vector<StarterRig>& all)
{
    {   // Two guitars that play exactly the same tight thing: silver stack on the left, a later orange pedal into a plain stack on the right.
        Make m (reg, g, "Shunkan Sentimental", "SCANDAL: firm rhythm for two guitars", 180, { -12.9f, 0.2f, 2.1f });
        m.tags ("瞬間センチメンタル shunkan sentimental syunkan senchimentaru sentimental moment 순간 센티멘탈 순간 센티멘털 SCANDAL スキャンダル 스캔들 HARUNA MAMI 하루나 마미 TEMPTATION BOX 템테이션 박스 강철의 연금술사 fullmetal alchemist brotherhood j-rock jrock 제이락 일본 록 邦ロック girls band 걸밴드 guitar 기타 two guitars 투기타 rhythm 리듬 tight 단단한 solo 솔로");
        m.instrument (0, -0.6f);
        second (m, 8, 0.6f, 11);
        const auto amp = m.add (0, 1, "amp.anniversary-lead", { { "channel", 1 }, { "gain", 5.5f }, { "master", 4 }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 6.5f }, { "level", -4 } });
        m.add (0, 2, "cab.weave-412h");
        const auto echo = m.spare (0, 4, "delay.amber", { { "time", 330 }, { "mix", 30 }, { "feedback", 30 }, { "output", 2 } });
        const auto dist = m.add (1, 1, "drive.shale", { { "dist", 4.5f }, { "tone", 5 } });
        m.add (1, 2, "filter.eq-param3", { { "midGain", 4 }, { "midFreq", 700 } });
        m.add (1, 3, "cab.budget-412");
        const auto other = player (m, 4, 85);
        m.song ("Tight Verse", "Chorus", { set (amp, { { "gain", 6.5f } }), set (dist, { { "dist", 6 } }), set (other, { { "position", 100 } }) }, "Solo", { set (amp, { { "channel", 2 }, { "gain", 6.5f }, { "lead", 5.5f }, { "middle", 7 } }), on (echo), set (other, { { "position", 50 } }) });
        m.macro (1, amp, "gain", 2, 9); m.macro (2, other, "position"); m.macro (3, echo, "mix", 0, 55); m.macro (4, dist, "dist");
        all.push_back (m.done());
    }
    {   // A small bright combo. In the chorus six strings turn into twelve.
        Make m (reg, g, "Taiyou to Kimi ga Egaku STORY", "SCANDAL: sunny crunch, twelve-string chorus", 176, { -10, 0.2f, -1.7f });
        m.tags ("太陽と君が描くSTORY taiyou to kimi ga egaku story taiyo to kimi the story you and the sun drew 태양과 네가 그리는 스토리 태양과 네가 그리는 STORY 태양과 그대가 그리는 이야기 SCANDAL スキャンダル 스캔들 HARUNA MAMI 하루나 마미 TEMPTATION BOX 템테이션 박스 j-rock jrock 제이락 일본 록 邦ロック girls band 걸밴드 pop rock 팝록 guitar 기타 crunch 크런치 bright 밝은 twelve string 12현 strum 스트로크");
        m.instrument();
        const auto twelve = m.spare (0, 0, "pitch.twelve", { { "blend", 75 }, { "detune", 6 } });
        const auto push = m.add (0, 1, "drive.linen", { { "boost", 4 } });
        const auto amp = m.add (0, 2, "amp.pentode-15", { { "volume", 5 }, { "cut", 3.5f } });
        m.add (0, 3, "cab.chapel-112");
        const auto lift = m.spare (0, 4, "filter.eq-param3", { { "midGain", 4 }, { "midFreq", 1200 }, { "lowCut", 120 } });
        const auto echo = m.add (0, 5, "delay.ferric", { { "time", 95 }, { "feedback", 8 }, { "mix", 20 }, { "spring", 0 } });
        const auto room = m.add (0, 6, "reverb.echo-chamber", { { "decay", 0.9f }, { "mix", 20 } });
        m.song ("Bright Crunch", "Twelve Strings", { on (twelve), set (room, { { "mix", 28 } }) }, "Unison Line", { on (lift), set (push, { { "boost", 8 } }), set (amp, { { "volume", 6.5f } }), set (echo, { { "time", 310 }, { "mix", 30 }, { "feedback", 22 } }) });
        m.macro (1, push, "boost"); m.macro (2, twelve, "blend"); m.macro (3, echo, "mix", 0, 50); m.macro (4, amp, "volume", 2.5f, 8);
        all.push_back (m.done());
    }
    {   // Picked notes that ring into each other on the left, touch-sensitive drive on the right. The chorus is for strumming hard: the amp does the rest.
        Make m (reg, g, "Tentai Kansoku", "BUMP OF CHICKEN: clear, driving outline", 165, { -3.3f, 3.2f, 2.2f });
        m.tags ("天体観測 tentai kansoku stargazing amateur astronomy 천체관측 텐타이칸소쿠 텐타이 칸소쿠 BUMP OF CHICKEN バンプオブチキン バンプ bump 범프 오브 치킨 범프오브치킨 범프 藤原基央 fujiwara motoo 후지와라 모토오 jupiter ジュピター 주피터 j-rock jrock 제이락 일본 록 邦ロック guitar 기타 two guitars 투기타 arpeggio 아르페지오 rhythm 리듬 crunch 크런치 intro 인트로");
        m.instrument (0, 0.5f);
        second (m, 1, -0.55f, 9);
        const auto amp = m.add (0, 1, "amp.touch-express", { { "volume", 4.2f }, { "treble", 5.5f }, { "middle", 5.5f }, { "bass", 3.5f }, { "presence", 5 } });
        m.add (0, 2, "cab.swing-112");
        const auto room = m.add (0, 4, "reverb.warm-room", { { "level", 22 }, { "time", 0.7f } });
        m.add (1, 1, "dynamics.ota-squash", { { "sustain", 5 }, { "tone", 3 } });
        m.add (1, 2, "cab.stage-212k");
        const auto ring = m.add (1, 3, "delay.dusk", { { "note", k8 }, { "echo", 5 }, { "intensity", 3 }, { "mix", 32 } });
        const auto other = player (m, 4);
        m.song ("Intro Pattern", "Verse", { set (amp, { { "volume", 3.6f } }), set (other, { { "position", 0 } }) }, "Hard Chorus", { set (amp, { { "volume", 6 } }), set (other, { { "position", 75 } }), set (room, { { "level", 32 } }) });
        m.macro (1, amp, "volume", 2.5f, 8); m.macro (2, other, "position"); m.macro (3, ring, "mix", 0, 60); m.macro (4, room, "level", 0, 55);
        all.push_back (m.done());
    }
    {   // All in the middle of the range: a thick dark amp, a mid boost that opens like a voice, one plain echo.
        Make m (reg, g, "Harujion", "BUMP OF CHICKEN: warm lead in the mids", 150, { -1.9f, 2, 1.3f });
        m.tags ("ハルジオン harujion haruzion halzion erigeron 하루지온 봄망초 BUMP OF CHICKEN バンプオブチキン バンプ bump 범프 오브 치킨 범프오브치킨 범프 藤原基央 fujiwara motoo 후지와라 모토오 jupiter ジュピター 주피터 j-rock jrock 제이락 일본 록 邦ロック guitar 기타 lead 리드 midrange 미들 중역 riff 리프 warm 따뜻한 crunch 크런치");
        m.instrument();
        const auto mids = m.add (0, 0, "drive.mid-push", { { "boost", 45 } });
        const auto amp = m.add (0, 1, "amp.pictorial-80", { { "volume", 5 }, { "treble", 5 }, { "bass", 3 }, { "drive", 5 }, { "fac", 4 } });
        m.add (0, 2, "cab.cross-412g", { { "lowcut", 120 } });
        const auto twice = m.spare (0, 3, "modulation.still-detune", { { "detune", 9 }, { "mix", 45 }, { "width", 100 } });
        const auto echo = m.add (0, 4, "delay.quadloop", { { "mix", 14 } });
        const auto spring = m.add (0, 5, "reverb.brown-tank", { { "dwell", 4 }, { "mixer", 2.2f }, { "tone", 5 } });
        m.song ("Warm Riff", "Open Chorus", { set (mids, { { "boost", 20 } }), set (amp, { { "volume", 6.5f } }), on (twice) }, "Mid Lead", { set (mids, { { "boost", 90 } }), set (amp, { { "volume", 6.5f } }), set (echo, { { "mix", 34 } }), set (spring, { { "mixer", 3.5f } }) });
        m.macro (1, mids, "boost"); m.macro (2, amp, "volume", 3, 9); m.macro (3, echo, "mix", 0, 55); m.macro (4, spring, "mixer", 0, 7);
        all.push_back (m.done());
    }
    {   // Fast chords want a fast amp: tight lows, little space. The second guitar only comes for the chorus and plays an octave line above.
        Make m (reg, g, "Zenzenzense (movie ver.)", "RADWIMPS: quick, crisp strumming", 190, { -8.9f, -1.5f, 0.7f });
        m.tags ("前前前世 zenzenzense zen zen zense past past past life 전전전세 젠젠젠세 RADWIMPS ラッドウィンプス ラッド rad 래드윔프스 라드윔프스 래드 윔프스 野田洋次郎 noda yojiro 노다 요지로 君の名は。 your name kimi no na wa 너의 이름은 신카이 마코토 j-rock jrock 제이락 일본 록 邦ロック anime 애니 guitar 기타 rhythm 리듬 fast 빠른 strum 스트로크 octave 옥타브 crunch 크런치");
        m.instrument (0, -0.35f);
        second (m, 9, 0.65f, 12);
        m.add (0, 0, "filter.eq-param3", { { "lowCut", 80 }, { "lowGain", 4 }, { "lowFreq", 200 } });
        const auto amp = m.add (0, 1, "amp.rapture-blue", { { "gain", 4.6f }, { "treble", 5 }, { "middle", 5.5f }, { "bass", 6.5f }, { "presence", 4.5f }, { "structure", 1 } });
        m.add (0, 2, "cab.tight-412", { { "position", 5 } });
        const auto twice = m.add (0, 3, "texture.twin-decks", { { "saturation", 30 }, { "blend", 32 }, { "lag", 22 }, { "wobble", 30 }, { "type", 0 } });
        const auto up = m.add (1, 1, "pitch.treadle", { { "mode", 1 }, { "position", 100 }, { "mix", 60 } });
        m.add (1, 2, "drive.clay", { { "drive", 4.5f } });
        m.add (1, 3, "cab.coast-112");
        const auto other = player (m, 4, 0);
        const auto echo = m.add (1, 5, "delay.volley", { { "time", 237 }, { "mix", 24 }, { "feedback", 24 } });
        m.song ("Quick Strum", "Octave Chorus", { set (amp, { { "gain", 5.4f } }), set (other, { { "position", 85 } }) }, "Stops", { set (amp, { { "gain", 6.2f }, { "middle", 6 } }), set (twice, { { "blend", 50 } }) });
        m.macro (1, amp, "gain", 2, 9); m.macro (2, other, "position"); m.macro (3, echo, "mix", 0, 55); m.macro (4, up, "mix");
        all.push_back (m.done());
    }
    {   // Made to stand behind a piano: nothing under 250 Hz, a light above the note, and a space that steps back while one plays.
        Make m (reg, g, "Sparkle (movie ver.)", "RADWIMPS: high, distant light; a piano on keys", 124, { -0.2f, 0.4f, 0.1f });
        m.tags ("スパークル sparkle supaakuru 스파클 스파쿠루 RADWIMPS ラッドウィンプス ラッド rad 래드윔프스 라드윔프스 래드 윔프스 野田洋次郎 noda yojiro 노다 요지로 君の名は。 your name kimi no na wa 너의 이름은 신카이 마코토 j-rock jrock 제이락 일본 록 邦ロック anime 애니 guitar 기타 clean 클린 high register 고음 background 배경 shimmer 쉬머 ambient 앰비언트 arpeggio 아르페지오 piano 피아노 keys synth 건반 신스");
        m.instrument();
        m.add (0, 0, "dynamics.register-sustain");
        const auto halo = m.add (0, 1, "pitch.octave-halo", { { "lower", 0 }, { "upper", 30 }, { "unison", 35 } });
        const auto amp = m.add (0, 2, "amp.black-panel-22", { { "volume", 2.8f }, { "treble", 6.5f }, { "bass", 3 } });
        m.add (0, 3, "cab.delta-112s", { { "lowcut", 250 } });
        const auto echo = m.add (0, 5, "delay.taps", { { "note", k2 }, { "mix", 36 }, { "feedback", 26 }, { "diffusion", 45 } });
        const auto light = m.add (0, 6, "reverb.twin-voice", { { "time", 5 }, { "level", 44 }, { "level1", 45 }, { "level2", 15 }, { "duckpre", 35 } });
        // The piano the light stands behind, with a little of that light.
        const auto keys = m.keys (1, "synth.attack-and-air", { -7.3f, 0.5f, 2.1f }, { { "sound", 2 }, { "cutoff", 11 }, { "eq-high", 1 }, { "tone-balance", 18 }, { "release", 10 }, { "velocity", 85 }, { "chorus", 1 }, { "reverb", 1 } });
        m.link (6, 1, 0, -5);
        m.song ("Distant Light", "High Arpeggio", { set (halo, { { "upper", 10 } }), set (echo, { { "note", k4D }, { "mix", 44 } }), set (light, { { "level", 34 }, { "time", 3.5f } }), set (keys, { { "cutoff", 14 } }) }, "Whole Sky", { set (halo, { { "upper", 55 }, { "unison", 60 } }), set (light, { { "time", 9 }, { "level", 66 }, { "level1", 70 }, { "level2", 35 } }), set (keys, { { "cutoff", 6 }, { "tone-balance", 8 } }) });
        m.macro (1, halo, "upper"); m.macro (2, echo, "mix", 0, 70); m.macro (3, light, "level", 0, 90); m.macro (4, amp, "volume", 2, 6);
        all.push_back (m.done());
    }
    {   // The string first, everything else second. Fingers, then thumb, then a filter that answers each note.
        Make m (reg, g, "Byoushin wo Kamu", "ZUTOMAYO: fingertip funk bass, bare tone", 130, { -3.3f, 1.8f, 13.1f });
        m.plays (Plays::bass);
        m.tags ("秒針を噛む byoushin wo kamu byoushinwo kamu byoshin wo kamu 초침을 깨물다 초침을 씹다 뵤신오카무 ずっと真夜中でいいのに。 zutto mayonaka de iinoni zutomayo ZTMY ずとまよ 즛토마요 즛토마요나카데이이노니 계속 한밤중이면 좋을 텐데 ACAね acane 아카네 潜潜話 hisohiso banashi 히소히소바나시 j-rock jrock j-pop 제이락 일본 록 邦ロック bass 베이스 ベース fingers 핑거 slap 슬랩 funk 펑크 groove 그루브");
        m.instrument();
        m.add (0, 1, "dynamics.fet-limiter", { { "input", 4.5f }, { "attack", 3 }, { "release", 7 } });
        const auto wah = m.spare (0, 0, "filter.env-opto", { { "gain", 3 }, { "peak", 3.5f }, { "mode", 0 }, { "mix", 65 } });
        const auto amp = m.add (0, 2, "amp.little-four-band", { { "gain", 4.5f }, { "lomid", 2 }, { "himid", 2 }, { "treble", 1 } });
        m.add (0, 3, "cab.yellow-b410", { { "mix", 70 } });
        const auto room = m.add (0, 4, "reverb.near-air", { { "mix", 8 }, { "lowcut", 300 } });
        const auto hold = m.spare (0, 5, "dynamics.clean-comp", { { "threshold", -26 }, { "ratio", 8 }, { "attack", 0.1f }, { "release", 60 }, { "level", 4 } });
        m.song ("Fingers", "Thumb", { set (amp, { { "bass", 4 }, { "lomid", -5 }, { "himid", 1 }, { "treble", 6 } }) }, "Filter Fill", { on (wah), on (hold), set (room, { { "mix", 16 } }) });
        m.macro (1, amp, "lomid", -10, 8); m.macro (2, amp, "treble", -8, 10); m.macro (3, wah, "gain", 0, 9); m.macro (4, room, "mix", 0, 35);
        all.push_back (m.done());
    }
    {   // No speaker at all: a valve DI, levelled, that fills the bottom of a busy mix. An octave below for the chorus, a little fuzz on top for the fills.
        Make m (reg, g, "Nouriue no Cracker", "ZUTOMAYO: settled, even band low end", 128, { -9.3f, 1, 1.1f });
        m.plays (Plays::bass);
        m.tags ("脳裏上のクラッカー nouriue no cracker nouri ue no kurakkaa noriue no cracker 뇌리 위의 크래커 뇌리의 크래커 노우리우에노 크래커 ずっと真夜中でいいのに。 zutto mayonaka de iinoni zutomayo ZTMY ずとまよ 즛토마요 즛토마요나카데이이노니 계속 한밤중이면 좋을 텐데 ACAね acane 아카네 潜潜話 hisohiso banashi 히소히소바나시 j-rock jrock j-pop 제이락 일본 록 邦ロック bass 베이스 ベース DI 다이렉트 even 정돈된 octave 옥타브 low 저음");
        m.instrument();
        const auto comp = m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 5.5f } });
        const auto down = m.spare (0, 1, "pitch.stair-sub", { { "oct1", 4.5f }, { "oct2", 0 }, { "direct", 8 }, { "tone", 500 } });
        const auto edge = m.spare (0, 2, "drive.harbor", { { "gain", 5 }, { "blend", 4 } });
        const auto di = m.add (0, 3, "amp.valve-di", { { "bass", 3 }, { "treble", 2 }, { "output", 6 } });
        const auto tone = m.add (0, 4, "filter.eq-param3", { { "midGain", -2.5f }, { "midFreq", 350 }, { "highCut", 5500 } });
        m.song ("Even Low", "Octave Below", { on (down) }, "Edge Fill", { on (edge), set (tone, { { "midGain", 1 }, { "midFreq", 900 }, { "highCut", 8000 } }) });
        m.macro (1, comp, "peakReduction"); m.macro (2, di, "bass", 0, 9); m.macro (3, down, "oct1"); m.macro (4, tone, "highCut", 1500, 12000);
        all.push_back (m.done());
    }
}
} // namespace jrock

void jrockRigs (const mr::Registry& registry, std::vector<StarterRig>& all)
{
    jrock::firstEight (registry, all);
    jrock::secondEight (registry, all);
    jrock::thirdEight (registry, all);
    jrock::lastEight (registry, all);
}
