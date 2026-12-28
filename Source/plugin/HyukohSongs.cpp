// Presets after songs of the South Korean band Hyukoh. RigMaker.h explains how a rig is written.
//
// What is published was looked up on 2026-12-27: the records with their tracks (Wikipedia, Apple Music, library catalogues), a
// Telecaster as the singer's guitar, and what reviews say of a few songs: a reverb-heavy guitar (TOMBOY), a soft start that turns to
// loud riffs (Reserved Seat), voice and piano alone (Paul), keys as if through fog (Goodbye Seoul), a bossa feel (Help, Do Nothing), a
// fuzzy, driving guitar (Flat Dog), much bass (New Born), languid, psychedelic guitars (Kite War), a warm one (Glue). Nothing is
// published about amplifiers and pedals. The rest follows the general feel of each song and is our own guess; so are the tempos.

#include "RigMaker.h"

void hyukohSongs (const mr::Registry&, std::vector<StarterRig>&);

namespace
{
using namespace rigs;
constexpr const char* kBand = "Hyukoh";
std::string hyukohWords (const char* record, const char* more, const char* played = "guitar electric 기타 일렉") { return std::string (more) + " " + played + " hyukoh 혁오 밴드 혁오 오혁 oh hyuk korea korean k-indie indie rock 한국 인디 록 " + record; }

void firstRecords (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* const k20 = "20 ep 2014"; const char* const k22 = "22 ep 2015";
    {   // Bare fingers near the neck, hardly any space: the next line is always close.
        Make m (reg, kBand, "Wi Ing Wi Ing", "2014: small round clean riff, hardly any room", 82, {});
        m.tags (hyukohWords (k20, "wi ing wi ing 위잉위잉 위잉 clean 클린 riff groove 그루브 r&b soft warm lonely").c_str());
        m.instrument();
        const auto even = m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 3 } });
        const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 4.2f }, { "treble", 5 }, { "bass", 4 } });
        m.add (0, 2, "cab.delta-112k");
        const auto thick = m.spare (0, 3, "modulation.compact-chorus", { { "rate", 2.4f }, { "depth", 4 }, { "blend", 34 } });
        const auto slap = m.spare (0, 4, "delay.dusk", { { "time", 340 }, { "intensity", 3 }, { "mix", 18 }, { "treble", -2 } });
        const auto room = m.add (0, 5, "reverb.combo-spring", { { "time", 1.8f }, { "level", 13 }, { "lowcut", 180 } });
        m.song ("Riff", "Refrain", { on (thick), set (room, { { "level", 18 } }) }, "High Line", { on (thick), on (slap), set (amp, { { "volume", 5 } }) });
        m.macro (1, room, "level", 0, 40); m.macro (2, amp, "volume", 2, 9); m.macro (3, thick, "blend", 0, 60); m.macro (4, even, "peakReduction", 0, 6);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Ohio", "2014: lazy open chords with a slow shimmer", 76, {});
        m.tags (hyukohWords (k20, "ohio 오하이오 clean 클린 strum chords 코드 tremolo 트레몰로 slow lazy sunny").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.black-panel-85", { { "volume", 4.6f }, { "treble", 5.5f }, { "middle", 5 }, { "bass", 4 } });
        const auto sway = m.add (0, 1, "modulation.neon-tremolo", { { "speed", 3 }, { "intensity", 3.6f }, { "mix", 75 } });
        m.add (0, 2, "cab.stage-212k");
        const auto echo = m.add (0, 4, "delay.longbucket", { { "time", 390 }, { "feedback", 3.2f }, { "blend", 1.5f } });
        const auto hall = m.add (0, 5, "reverb.warm-room", { { "time", 1.6f }, { "level", 24 }, { "size", 1 }, { "lowcut", 160 } });
        m.song ("Open Chords", "Wider", { set (hall, { { "level", 32 } }), set (sway, { { "intensity", 5 } }) }, "Far Away", { set (hall, { { "level", 42 }, { "time", 2.8f } }), set (echo, { { "blend", 3 } }) });
        m.macro (1, sway, "intensity", 0, 8); m.macro (2, hall, "level", 0, 55); m.macro (3, amp, "volume", 2, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Settled Down", "2015: brisk bright strum, a grain of dirt", 122, {});
        m.tags (hyukohWords (k22, "settled down 세틀드 다운 strum 스트럼 bright jangle 쟁글 crunch 크런치 fast upbeat").c_str());
        m.instrument();
        const auto grit = m.spare (0, 0, "drive.willow", { { "gain", 3 }, { "tone", 6 }, { "level", 5 } });
        const auto amp = m.add (0, 1, "amp.top-boost-30", { { "volume", 4.6f }, { "treble", 5.5f }, { "bass", 4 }, { "cut", 3.5f } });
        m.add (0, 2, "cab.chapel-212");
        const auto room = m.add (0, 5, "reverb.warm-room", { { "time", 0.8f }, { "level", 20 }, { "lowcut", 200 } });
        m.song ("Strum", "Refrain", { on (grit), set (room, { { "level", 24 } }) }, "All Out", { on (grit), set (grit, { { "gain", 5.5f } }), set (amp, { { "volume", 5.6f } }) });
        m.macro (1, amp, "volume", 2, 9); m.macro (2, grit, "gain", 0, 9); m.macro (3, room, "level", 0, 45);
        all.push_back (m.done());
    }
    {   // The riff has to spring: a compressor in front, a chorus so slow that it is only width.
        Make m (reg, kBand, "Comes and Goes", "2015: springy clean riff, chorus as a gloss", 107, {});
        m.tags (hyukohWords (k22, "comes and goes 와리가리 wari gari clean 클린 funk 펑크 chorus 코러스 riff 리프 groove 그루브 dance telecaster 텔레").c_str());
        m.instrument();
        const auto snap = m.add (0, 0, "dynamics.ota-squash", { { "sustain", 4.6f }, { "attack", 3 }, { "mix", 85 } });
        const auto amp = m.add (0, 1, "amp.glass-clean", { { "gain", 4.4f }, { "treble", 5.8f }, { "middle", 5 }, { "bass", 4 } });
        m.add (0, 2, "cab.stage-212k");
        const auto gloss = m.add (0, 3, "modulation.studio-chorus", { { "rate", 0.5f }, { "depth", 28 }, { "effect", 48 }, { "lowcut", 200 } });
        const auto slap = m.spare (0, 4, "delay.clear", { { "time", 280 }, { "feedback", 22 }, { "mix", 14 }, { "highcut", 6000 } });
        const auto plate = m.add (0, 5, "reverb.studio-plate", { { "decay", 1.1f }, { "mix", 11 }, { "lowcut", 220 } });
        m.song ("Riff", "Refrain", { set (gloss, { { "effect", 70 }, { "depth", 40 } }), set (plate, { { "mix", 17 } }) }, "Solo", { on (slap), set (amp, { { "gain", 5.6f } }), set (gloss, { { "effect", 60 } }) });
        m.macro (1, gloss, "effect", 0, 100); m.macro (2, snap, "sustain", 0, 8); m.macro (3, amp, "gain", 2, 9); m.macro (4, plate, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Comes and Goes Bass", "2015: round fingers that carry the dance", 107, {});
        m.tags (hyukohWords (k22, "comes and goes 와리가리 clean groove 그루브 funk 펑크 finger 핑거 round dance", "bass 베이스").c_str());
        m.plays (Plays::bass, "finger"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.opto-bass", { { "compress", 5 }, { "release", 4 } });
        const auto amp = m.add (0, 1, "amp.flip-top-30", { { "volume", 4.6f }, { "bass", 5.5f }, { "treble", 5 } });
        m.add (0, 2, "cab.flip-b115");
        const auto wide = m.spare (0, 3, "filter.bass-chorus");
        const auto near = m.add (0, 4, "reverb.near-air", {});
        m.song ("Verse", "Refrain", { set (amp, { { "volume", 5.4f } }) }, "Break", { on (wide) });
        m.macro (1, hold, "compress", 0, 10); m.macro (2, amp, "volume", 2, 9); m.macro (3, amp, "treble", 2, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Big Bird", "2015: heavy chords that take off slowly", 88, {});
        m.tags (hyukohWords (k22, "big bird 큰새 keunsae crunch 크런치 drive 드라이브 rock heavy chords 코드 lead 리드").c_str());
        m.instrument();
        const auto push = m.add (0, 0, "drive.moss", { { "drive", 3.5f }, { "tone", 5 }, { "level", 4.9f } });
        const auto wall = m.spare (0, 1, "fuzz.heather", { { "sustain", 5.5f }, { "tone", 4.5f }, { "level", 6 } });
        const auto amp = m.add (0, 2, "amp.london-45", { { "volumeb", 4.8f }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 4 } });
        m.add (0, 3, "cab.weave-412m");
        const auto echo = m.spare (0, 4, "delay.slide", { { "time", 410 }, { "sustain", 3.2f }, { "mix", 20 } });
        const auto room = m.add (0, 5, "reverb.studio-plate", { { "decay", 1.7f }, { "mix", 14 }, { "lowcut", 200 } });
        m.song ("Chords", "Wings", { on (wall), off (push), set (room, { { "mix", 20 } }) }, "Lead", { on (echo), set (push, { { "drive", 6.5f } }) });
        m.macro (1, push, "drive"); m.macro (2, room, "mix", 0, 45); m.macro (3, echo, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Mer", "2015: slow clean notes under water", 66, {});
        m.tags (hyukohWords (k22, "mer 메르 바다 sea clean 클린 slow 느린 ballad 발라드 vibrato reverb 리버브 dreamy").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.even-clean", { { "gain", 4.6f }, { "treble", 4.5f }, { "middle", 5 }, { "bass", 5 } });
        m.add (0, 1, "cab.stage-212k");
        const auto water = m.add (0, 2, "modulation.lamplight-vibe", { { "speed", 2 }, { "intensity", 4 }, { "mix", 40 } });
        const auto echo = m.add (0, 4, "delay.dusk", { { "time", 450 }, { "intensity", 3.6f }, { "mix", 20 } });
        const auto sea = m.add (0, 5, "reverb.open-hall", { { "time", 3.4f }, { "level", 32 }, { "lowcut", 220 } });
        m.song ("Surface", "Deeper", { set (sea, { { "level", 44 }, { "time", 4.6f } }) }, "Last Light", { set (water, { { "intensity", 7 }, { "mix", 55 } }), set (echo, { { "mix", 30 } }) });
        m.macro (1, sea, "level", 0, 65); m.macro (2, water, "mix", 0, 80); m.macro (3, echo, "mix", 0, 45); m.macro (4, amp, "gain", 2, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Hooka", "2015: smoky picking that turns on itself", 94, {});
        m.tags (hyukohWords (k22, "hooka 후카 psychedelic 사이키델릭 phaser 페이저 groove 그루브 smoky night clean").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.two-era-20", { { "volume", 4.6f }, { "treble", 5 }, { "bass", 4 }, { "tone", 5 } });
        m.add (0, 1, "cab.cream-112");
        const auto smoke = m.add (0, 2, "modulation.amber-phaser", { { "speed", 1.6f }, { "depth", 80 }, { "mix", 42 } });
        const auto dirt = m.spare (0, 3, "drive.flint", { { "distortion", 2.5f }, { "filter", 5 }, { "level", 5 } });
        const auto echo = m.add (0, 4, "delay.orbit", { { "time", 210 }, { "heads", 3 }, { "intensity", 3.4f }, { "mix", 20 } });
        const auto coil = m.add (0, 5, "reverb.combo-spring", { { "time", 2.6f }, { "level", 20 }, { "lowcut", 200 } });
        m.song ("Smoke", "Thicker", { set (smoke, { { "mix", 55 } }), set (echo, { { "mix", 28 } }) }, "Fever", { on (dirt), set (echo, { { "mix", 30 }, { "intensity", 2.8f } }) });
        m.macro (1, smoke, "mix", 0, 60); m.macro (2, echo, "intensity", 0, 8); m.macro (3, coil, "level", 0, 50); m.macro (4, amp, "volume", 2, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Gondry", "2015: warm slow chords, soft as felt", 62, {});
        m.tags (hyukohWords (k22, "gondry 공드리 미셸 공드리 clean 클린 warm 따뜻한 slow 느린 jazz 재즈 chords 코드 love ballad 발라드").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 2.6f } });
        const auto amp = m.add (0, 1, "amp.velvet-low-gain", { { "gain", 3.8f }, { "treble", 3.8f }, { "middle", 5.5f }, { "bass", 5 } });
        m.add (0, 2, "cab.stage-212k");
        const auto sway = m.add (0, 3, "modulation.valve-bias-tremolo", { { "speed", 4 }, { "intensity", 2.8f }, { "drive", 2 }, { "mix", 80 } });
        const auto echo = m.spare (0, 4, "delay.slide", { { "time", 480 }, { "sustain", 2.6f }, { "mix", 16 } });
        const auto plate = m.add (0, 5, "reverb.studio-plate", { { "decay", 2.4f }, { "mix", 19 }, { "highcut", 7000 }, { "lowcut", 180 } });
        m.song ("Felt", "Closer", { set (plate, { { "mix", 25 } }), set (sway, { { "intensity", 4 } }) }, "Small Lead", { on (echo), set (amp, { { "gain", 5 }, { "treble", 5 } }) });
        m.macro (1, plate, "mix", 0, 50); m.macro (2, sway, "intensity", 0, 7); m.macro (3, amp, "gain", 2, 9);
        all.push_back (m.done());
    }
}

void album23 (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* const k23 = "23 album 2017";
    {   // The guitar is mostly the room around it.
        Make m (reg, kBand, "TOMBOY", "2017: one clean guitar in a very large room", 70, {});
        m.tags (hyukohWords (k23, "tomboy 톰보이 clean 클린 reverb 리버브 arpeggio 아르페지오 wide slow 느린 youth ballad 발라드 build").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.black-panel-85", { { "volume", 4.4f }, { "treble", 5.5f }, { "middle", 4.5f }, { "bass", 4 } });
        m.add (0, 1, "cab.stage-212k");
        const auto warm = m.spare (0, 2, "drive.halyard", { { "gain", 2 }, { "volume", 5 } });
        const auto echo = m.add (0, 4, "delay.dusk", { { "time", 430 }, { "intensity", 3.4f }, { "mix", 17 } });
        const auto hall = m.add (0, 5, "reverb.big-space", { { "decay", 5 }, { "mix", 30 }, { "lowcut", 200 } });
        m.song ("Alone", "Everybody", { on (warm), set (hall, { { "mix", 34 }, { "decay", 6 } }) }, "Looking Back", { on (warm), set (warm, { { "gain", 4 } }), set (echo, { { "mix", 28 } }), set (hall, { { "mix", 40 }, { "decay", 8 } }) });
        m.macro (1, hall, "mix", 0, 60); m.macro (2, echo, "mix", 0, 45); m.macro (3, amp, "volume", 2, 9); m.macro (4, warm, "gain", 0, 8);
        all.push_back (m.done());
    }
    {   // The band stops and comes back at once: no echo hides the hole.
        Make m (reg, kBand, "Burning Youth", "2017: rock and roll that stops dead, then back", 150, {});
        m.tags (hyukohWords (k23, "burning youth 버닝 유스 rock and roll 로큰롤 crunch 크런치 drive 드라이브 fast loud garage").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.soft-gate");
        const auto push = m.spare (0, 1, "drive.linen", { { "boost", 5 } });
        const auto amp = m.add (0, 2, "amp.london-50-early", { { "volumeb", 6.2f }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 3.5f } });
        m.add (0, 3, "cab.weave-412e");
        const auto two = m.spare (0, 4, "modulation.take-doubler", { { "voices", 0 }, { "wet", -2 } });
        const auto room = m.add (0, 5, "reverb.warm-room", { { "time", 0.6f }, { "level", 16 }, { "lowcut", 220 } });
        m.song ("Opening", "Full Band", { on (two), on (push) }, "Lead", { on (push), set (push, { { "boost", 8 } }), set (room, { { "level", 24 } }) });
        m.macro (1, push, "boost"); m.macro (2, room, "level", 0, 45); m.macro (3, amp, "volumeb", 3, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Tokyo Inn", "2017: quick off-beat chops, ready to dance", 134, {});
        m.tags (hyukohWords (k23, "tokyo inn 도쿄 인 dance 댄스 disco rock 디스코 chops 커팅 cutting bright fast upbeat crunch").c_str());
        m.instrument();
        const auto snap = m.add (0, 0, "dynamics.ota-squash", { { "sustain", 3 }, { "attack", 5 }, { "mix", 65 } });
        const auto amp = m.add (0, 1, "amp.class-a-30", { { "volumeb", 4.4f }, { "treble", 6 }, { "bass", 4 }, { "cut", 3 } });
        m.add (0, 2, "cab.mixed-212");
        const auto grit = m.spare (0, 3, "drive.willow", { { "gain", 3.5f }, { "tone", 6 }, { "level", 5 } });
        const auto slap = m.add (0, 4, "delay.clear", { { "time", 115 }, { "feedback", 8 }, { "mix", 12 }, { "highcut", 5500 } });
        const auto room = m.add (0, 5, "reverb.combo-spring", { { "time", 1.6f }, { "level", 14 }, { "lowcut", 220 } });
        m.song ("Chops", "Refrain", { on (grit), set (room, { { "level", 18 } }) }, "Neon Lead", { on (grit), set (grit, { { "gain", 6 } }), set (slap, { { "time", 320 }, { "mix", 20 }, { "feedback", 25 } }) });
        m.macro (1, snap, "sustain", 0, 8); m.macro (2, grit, "gain", 0, 9); m.macro (3, room, "level", 0, 40); m.macro (4, amp, "volumeb", 2, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Leather Jacket", "2017: rough garage riff, straight ahead", 142, { -5 });
        m.tags (hyukohWords (k23, "leather jacket 가죽자켓 가죽재킷 garage 개러지 fuzz 퍼즈 riff 리프 drive 드라이브 loud rock fast").c_str());
        m.instrument();
        const auto skin = m.add (0, 0, "drive.flint", { { "distortion", 3.4f }, { "filter", 4.5f }, { "level", 6 } });
        const auto amp = m.add (0, 1, "amp.black-panel-40", { { "volume", 5.5f }, { "treble", 5.5f }, { "middle", 6 }, { "bass", 3.5f } });
        m.add (0, 2, "cab.tweed-410");
        const auto two = m.spare (0, 3, "modulation.take-doubler", { { "voices", 0 }, { "wet", -1 } });
        const auto coil = m.add (0, 5, "reverb.combo-spring", { { "time", 1.8f }, { "level", 14 }, { "lowcut", 220 } });
        m.song ("Riff", "Both Sides", { on (two) }, "Lead", { set (skin, { { "distortion", 6 } }), set (coil, { { "level", 26 } }) });
        m.macro (1, skin, "distortion"); m.macro (2, coil, "level", 0, 45); m.macro (3, amp, "volume", 2, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Wanli", "2017: a wide plain, the guitar far across it", 84, {});
        m.tags (hyukohWords (k23, "wanli 万里 만리 cinematic 시네마틱 wide epic 넓은 echo 에코 delay 딜레이 reverb 리버브 drums").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.pentode-30", { { "volumeb", 5 }, { "cut", 4 } });
        m.add (0, 1, "cab.chapel-212");
        const auto storm = m.spare (0, 2, "fuzz.heather", { { "sustain", 5 }, { "tone", 4 }, { "level", 5.5f } });
        const auto echo = m.add (0, 4, "delay.volley", { { "time", 530 }, { "feedback", 38 }, { "mix", 26 }, { "lowcut", 200 }, { "highcut", 5000 } });
        const auto plain = m.add (0, 5, "reverb.vast-nave", { { "decay", 7 }, { "mix", 34 }, { "lofreq", 35 } });
        m.song ("Horizon", "March", { set (echo, { { "mix", 32 }, { "feedback", 48 } }) }, "Storm", { on (storm), set (plain, { { "mix", 42 } }) });
        m.macro (1, plain, "mix", 0, 70); m.macro (2, echo, "mix", 0, 55); m.macro (3, storm, "sustain", 1, 9); m.macro (4, amp, "volumeb", 2, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Reserved Seat", "2017: soft at first, then the loud riff", 96, {});
        m.tags (hyukohWords (k23, "reserved seat 지정석 soft clean 클린 then loud riff 리프 fuzz 퍼즈 dynamic").c_str());
        m.instrument();
        const auto loud = m.spare (0, 0, "fuzz.clay", { { "fuzz", 6.5f }, { "level", 6 }, { "guitar", 9.5f } });
        const auto amp = m.add (0, 1, "amp.black-panel-pro", { { "volume", 4 }, { "treble", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.stage-212n");
        const auto sway = m.add (0, 3, "modulation.compact-chorus", { { "rate", 2 }, { "depth", 3.5f }, { "blend", 28 } });
        const auto room = m.add (0, 5, "reverb.open-hall", { { "time", 2.2f }, { "level", 24 }, { "lowcut", 200 } });
        m.song ("Seated", "Standing", { on (loud), off (sway), set (room, { { "level", 16 } }) }, "On the Chair", { on (loud), set (loud, { { "fuzz", 8.5f } }), set (room, { { "level", 30 } }) });
        m.macro (1, room, "level", 0, 55); m.macro (2, loud, "fuzz", 3, 10); m.macro (3, sway, "blend", 0, 60); m.macro (4, amp, "volume", 2, 9);
        all.push_back (m.done());
    }
    {   // Nothing but a piano.
        Make m (reg, kBand, "Paul", "2017, keys: a piano alone in a quiet room", 68, { -9.8f, 1, 0.7f });
        m.tags (hyukohWords (k23, "chords paul 폴 piano 피아노 alone slow 느린 ballad 발라드 quiet", "keys 건반 신스 synth").c_str());
        const auto piano = m.synth ("synth.attack-and-air", -4, { { "sound", 3 }, { "cutoff", -4 }, { "eq-low", 1.5f }, { "velocity", 85 }, { "chorus", 1 }, { "reverb", 1 } });
        m.add (0, 1, "dynamics.optical-leveler", { { "peakReduction", 2 } });
        const auto room = m.add (0, 5, "reverb.studio-plate", { { "decay", 2.2f }, { "mix", 16 }, { "lowcut", 140 } });
        m.song ("Quiet Room", "Nearer", { set (piano, { { "cutoff", 6 } }), set (room, { { "mix", 12 } }) }, "Empty Hall", { set (room, { { "mix", 28 }, { "decay", 4.5f } }) });
        m.macro (1, piano, "cutoff", -24, 24); m.macro (2, room, "mix", 0, 50); m.macro (3, piano, "velocity", 20, 100);
        all.push_back (m.done());
    }
}

void laterRecords (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* const k24 = "24 how to find true love and happiness ep 2018"; const char* const kLove = "through love 사랑으로 ep 2020"; const char* const kAAA = "aaa sunset rollercoaster 선셋 롤러코스터 落日飛車 2024";
    {
        Make m (reg, kBand, "LOVE YA!", "2018: sixties jangle, chords and a bright line", 118, {});
        m.tags (hyukohWords (k24, "love ya 러브야 sixties 60s british jangle 쟁글 crunch 크런치 bright strum 스트럼 happy").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.top-boost-30", { { "volume", 5 }, { "treble", 6 }, { "bass", 4 }, { "cut", 3 } });
        m.add (0, 1, "cab.chapel-212");
        const auto high = m.spare (0, 2, "drive.heather", {});
        const auto slap = m.spare (0, 4, "delay.slide", { { "time", 130 }, { "sustain", 1 }, { "mix", 18 } });
        const auto room = m.add (0, 5, "reverb.echo-chamber", { { "decay", 1.2f }, { "mix", 14 } });
        m.song ("Jangle", "Everybody Sings", { set (amp, { { "volume", 5.8f } }), set (room, { { "mix", 19 } }) }, "Bright Line", { on (high), on (slap) });
        m.macro (1, amp, "volume", 2, 9); m.macro (2, room, "mix", 0, 40); m.macro (3, slap, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Citizen Kane", "2018: dry, sharp figure, no air around it", 112, {});
        m.tags (hyukohWords (k24, "citizen kane 시티즌 케인 시민 케인 dry 드라이 clean riff 리프 tight groove 그루브 post punk").c_str());
        m.instrument();
        const auto hold = m.add (0, 0, "dynamics.fet-limiter", { { "input", 4.6f }, { "attack", 4 }, { "release", 6 }, { "mix", 70 } });
        const auto amp = m.add (0, 1, "amp.full-range-clean", { { "gain", 4.5f }, { "treble", 5.8f }, { "middle", 5.5f }, { "bass", 4 } });
        m.add (0, 2, "cab.plain-112");
        const auto bite = m.spare (0, 3, "drive.flint", { { "distortion", 3 }, { "filter", 5 }, { "level", 5.5f } });
        const auto air = m.add (0, 5, "reverb.near-air", {});
        m.song ("Figure", "Rosebud", { on (bite) }, "Print", { on (bite), set (bite, { { "distortion", 5.5f } }), set (hold, { { "input", 6 } }) });
        m.macro (1, hold, "input", 2, 8); m.macro (2, bite, "distortion", 0, 8); m.macro (3, amp, "treble", 3, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Gang Gang Schiele", "2018: hushed clean circle dance by night", 74, {});
        m.tags (hyukohWords (k24, "gang gang schiele 강강술래 강강쉴레 clean 클린 slow 느린 tremolo 트레몰로 strings soft night").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.black-panel-22", { { "volume", 4 }, { "treble", 4.8f }, { "bass", 4 } });
        const auto turn = m.add (0, 1, "modulation.neon-tremolo", { { "speed", 3.6f }, { "intensity", 4.5f }, { "mix", 80 } });
        m.add (0, 2, "cab.delta-112k");
        const auto echo = m.add (0, 4, "delay.longbucket", { { "time", 405 }, { "feedback", 3.5f }, { "blend", 1.8f } });
        const auto moon = m.add (0, 5, "reverb.cumulus", { { "decay", 4.5f }, { "mix", 24 }, { "lowend", 35 } });
        m.song ("Circle", "Closer", { set (moon, { { "mix", 32 } }) }, "Full Moon", { set (moon, { { "mix", 42 }, { "decay", 8 } }), set (turn, { { "intensity", 6.5f } }), set (echo, { { "blend", 3 } }) });
        m.macro (1, turn, "intensity", 0, 9); m.macro (2, moon, "mix", 0, 65); m.macro (3, amp, "volume", 2, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Goodbye Seoul", "2018, keys: far-off chords in the fog", 80, { 3.1f, 0.1f, -1 });
        m.tags (hyukohWords (k24, "pad goodbye seoul 굿바이 서울 fog far chords 코드 slow hip hop beat", "keys 건반 신스 synth pad 패드").c_str());
        const auto fog = m.synth ("synth.dco-six", 2, { { "frequency", 620 }, { "resonance", 1 }, { "envelope", 1.5f }, { "attack", 0.08f }, { "decay", 2.5f }, { "sustain", 5 }, { "release", 0.9f }, { "pwm", 4 }, { "sub", 1.5f }, { "chorus", 1 } });
        const auto worn = m.add (0, 1, "texture.twin-decks", { { "saturation", 25 }, { "blend", 0 }, { "wobble", 35 } });
        const auto hall = m.add (0, 5, "reverb.mellow-hall", { { "time", 3.6f }, { "level", 38 }, { "lowcut", 220 } });
        m.song ("Fog", "Street Lights", { set (fog, { { "frequency", 1300 } }) }, "Last Bus", { set (fog, { { "frequency", 900 } }), set (hall, { { "level", 52 }, { "time", 6 } }), set (worn, { { "wobble", 60 } }) });
        m.macro (1, fog, "frequency", 200, 6000); m.macro (2, hall, "level", 0, 70); m.macro (3, worn, "wobble", 0, 80);
        all.push_back (m.done());
    }
    {   // Nylon, from a pickup or from an electric guitar that is made one.
        Make m (reg, kBand, "Help", "2020: hushed bossa strings, near the ear", 104, {});
        m.tags (hyukohWords (kLove, "help 헬프 bossa nova 보사노바 nylon 나일론 acoustic 어쿠스틱 soft fingers 핑거 quiet", "guitar 기타 acoustic electric").c_str());
        m.instrument();
        const auto wood = m.add (0, 0, "filter.guitar-recast", { { "type", 5 }, { "body", 58 }, { "high", -14 } });
        m.add (0, 1, "dynamics.optical-leveler", { { "peakReduction", 3.2f } });
        const auto tone = m.add (0, 2, "filter.eq-param3", { { "midGain", -2 }, { "midFreq", 900 }, { "lowCut", 70 } });
        const auto two = m.spare (0, 3, "modulation.take-doubler", { { "voices", 0 }, { "wet", -4 } });
        const auto near = m.add (0, 5, "reverb.warm-room", { { "time", 0.9f }, { "level", 16 }, { "lowcut", 160 } });
        m.song ("Near", "Both Hands", { on (two) }, "Open Window", { on (two), set (near, { { "level", 32 }, { "time", 2.2f } }) });
        m.macro (1, wood, "body", 0, 100); m.macro (2, near, "level", 0, 50); m.macro (3, tone, "midGain", -8, 6);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Flat Dog", "2020: fuzzy crisp riff that drives all the way", 128, {});
        m.tags (hyukohWords (kLove, "flat dog 플랫 독 fuzz 퍼즈 riff 리프 seventies 70s rock driving crisp").c_str());
        m.instrument();
        const auto hair = m.add (0, 0, "fuzz.clay", { { "fuzz", 5.5f }, { "level", 6 }, { "guitar", 8.5f } });
        const auto amp = m.add (0, 1, "amp.black-panel-22", { { "volume", 5.4f }, { "treble", 6 }, { "bass", 3.5f } });
        m.add (0, 2, "cab.delta-112k");
        const auto two = m.spare (0, 3, "modulation.take-doubler", { { "voices", 0 }, { "wet", -1 } });
        const auto room = m.add (0, 5, "reverb.warm-room", { { "time", 0.6f }, { "level", 14 }, { "lowcut", 220 } });
        m.song ("Riff", "Two of Them", { on (two), set (hair, { { "fuzz", 6.5f } }) }, "Off the Leash", { set (hair, { { "fuzz", 9 }, { "guitar", 10 } }), set (room, { { "level", 26 } }) });
        m.macro (1, hair, "fuzz", 2, 10); m.macro (2, hair, "guitar", 5, 10); m.macro (3, room, "level", 0, 45); m.macro (4, amp, "volume", 2, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "New Born", "2020, bass: one deep line that never lets go", 110, {});
        m.tags (hyukohWords (kLove, "new born 뉴본 deep hypnotic long groove 그루브 finger 핑거 motorik", "bass 베이스").c_str());
        m.plays (Plays::bass, "finger drive"); m.instrument();
        const auto hold = m.add (0, 0, "dynamics.opto-bass", { { "compress", 6 }, { "release", 5 } });
        const auto grain = m.spare (0, 1, "drive.copper", { { "drive", 3 }, { "blend", 5 } });
        const auto amp = m.add (0, 2, "amp.stadium-classic", { { "gain", 4 }, { "drive", 3.5f }, { "bass", 6 }, { "middle", 5 }, { "treble", 4 } });
        m.add (0, 3, "cab.flag-b810");
        const auto echo = m.spare (0, 4, "delay.dusk", { { "time", 410 }, { "intensity", 4 }, { "mix", 16 }, { "bass", -6 } });
        m.song ("One Line", "Rising", { on (grain) }, "Born", { on (grain), on (echo), set (grain, { { "drive", 5.5f } }) });
        m.macro (1, grain, "drive", 0, 9); m.macro (2, hold, "compress", 0, 10); m.macro (3, echo, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Kite War", "2024: two languid chords drifting apart", 86, {});
        m.tags (hyukohWords (kAAA, "kite war 카이트 워 psychedelic 사이키델릭 laid back 느긋한 clean 클린 chorus 코러스 drift").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.transistor-chorus-120", { { "volume", 2 }, { "treble", 5 }, { "middle", 5 }, { "bass", 5 }, { "chorus", 1 } });
        m.add (0, 1, "cab.solid-212");
        const auto wind = m.add (0, 2, "modulation.studio-chorus", { { "rate", 0.35f }, { "depth", 42 }, { "effect", 65 } });
        const auto drift = m.add (0, 4, "delay.slide", { { "time", 520 }, { "sustain", 4 }, { "mix", 22 }, { "wow", 60 } });
        const auto sky = m.add (0, 5, "reverb.big-space", { { "decay", 4 }, { "mix", 22 }, { "lowcut", 200 } });
        m.song ("Two Chords", "Higher", { set (sky, { { "mix", 30 } }), set (wind, { { "effect", 85 } }) }, "String Cut", { set (drift, { { "mix", 36 }, { "sustain", 5.5f } }), set (sky, { { "mix", 36 }, { "decay", 7 } }) });
        m.macro (1, wind, "effect", 0, 100); m.macro (2, drift, "mix", 0, 50); m.macro (3, sky, "mix", 0, 55);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Glue", "2024: warm fingers, a calm that stays", 92, {});
        m.tags (hyukohWords (kAAA, "glue 글루 warm 따뜻한 calm clean 클린 fingers 핑거 soft percussion sax").c_str());
        m.instrument();
        const auto amp = m.add (0, 0, "amp.pentode-tweed-15", { { "volume", 3.4f }, { "tone", 6 } });
        m.add (0, 1, "cab.plain-112");
        const auto sway = m.spare (0, 2, "modulation.lamplight-vibe", { { "speed", 2.4f }, { "intensity", 4 }, { "mix", 38 } });
        const auto slap = m.add (0, 4, "delay.slide", { { "time", 190 }, { "sustain", 1.6f }, { "mix", 12 } });
        const auto room = m.add (0, 5, "reverb.warm-room", { { "time", 1.1f }, { "level", 20 }, { "lowcut", 170 } });
        m.song ("Opening", "Together", { on (sway) }, "Evening", { on (sway), set (slap, { { "time", 420 }, { "mix", 22 }, { "sustain", 3 } }), set (room, { { "level", 30 }, { "time", 2 } }) });
        m.macro (1, amp, "volume", 2, 8); m.macro (2, sway, "mix", 0, 60); m.macro (3, room, "level", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Young Man", "2024, keys: glossy chords for a slow drive", 98, { 0.4f, 0.3f, 3.4f });
        m.tags (hyukohWords (kAAA, "chords young man 영 맨 glossy bright city pop 시티팝 drive", "keys 건반 신스 synth").c_str());
        const auto gloss = m.synth ("synth.five-voice", -1, { { "cutoff", 900 }, { "resonance", 2 }, { "env-amount", 3.5f }, { "filter-keys", 1 }, { "fine-b", 8 }, { "mix-a", 7 }, { "mix-b", 7 }, { "filter-decay", 0.7f }, { "filter-sustain", 4 }, { "amp-release", 0.35f } });
        const auto wide = m.add (0, 2, "modulation.studio-chorus", { { "rate", 0.6f }, { "depth", 40 }, { "effect", 60 } });
        const auto echo = m.add (0, 3, "delay.clear", { { "time", 306 }, { "feedback", 28 }, { "mix", 14 }, { "lowcut", 300 } });
        const auto plate = m.add (0, 5, "reverb.studio-plate", { { "decay", 2 }, { "mix", 16 }, { "lowcut", 250 } });
        m.song ("Dashboard", "Roof Down", { set (gloss, { { "cutoff", 1500 } }), set (plate, { { "mix", 22 } }) }, "Night Lead", { set (gloss, { { "cutoff", 2200 }, { "resonance", 4 } }), set (echo, { { "mix", 26 } }) });
        m.macro (1, gloss, "cutoff", 200, 5000); m.macro (2, wide, "effect", 0, 100); m.macro (3, echo, "mix", 0, 45); m.macro (4, plate, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, kBand, "Do Nothing", "2024: soft bossa electric, shakers beside it", 120, {});
        m.tags (hyukohWords (kAAA, "do nothing 두 낫띵 bossa nova 보사노바 clean 클린 soft jazz 재즈 fingers 핑거 mellow").c_str());
        m.instrument();
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 2.8f } });
        const auto amp = m.add (0, 1, "amp.even-clean", { { "gain", 4.2f }, { "treble", 3.8f }, { "middle", 5.5f }, { "bass", 5 } });
        m.add (0, 2, "cab.plain-112");
        const auto gloss = m.spare (0, 3, "modulation.compact-chorus", { { "rate", 2 }, { "depth", 3.4f }, { "blend", 30 } });
        const auto plate = m.add (0, 5, "reverb.studio-plate", { { "decay", 1.6f }, { "mix", 14 }, { "highcut", 7500 }, { "lowcut", 180 } });
        m.song ("Afternoon", "With Friends", { on (gloss) }, "Small Lead", { on (gloss), set (amp, { { "gain", 5.2f }, { "treble", 5 } }), set (plate, { { "mix", 22 } }) });
        m.macro (1, plate, "mix", 0, 40); m.macro (2, amp, "treble", 2, 7); m.macro (3, gloss, "blend", 0, 60);
        all.push_back (m.done());
    }
}
} // namespace

void hyukohSongs (const mr::Registry& reg, std::vector<StarterRig>& all) { firstRecords (reg, all); album23 (reg, all); laterRecords (reg, all); }
