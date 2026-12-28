// Rigs for a bass that is plugged straight in. RigMaker.h explains how a rig is written.
//
// Eight ways through the grid, three presets of each. The three share a way and differ by how
// one plays: what is held, for how long, and which part of the string is brought forward.
// What needs weight stays in one path of its own, dry and in the middle: neither a cabinet nor
// a chorus can take the lows away, and one loudspeaker plays them as two do.

#include "RigMaker.h"

namespace
{
using namespace rigs;

// The signal of a row joins another one in front of this column and goes no further alone.
void join (Make& m, int boundary, int from, int to, float db = 0.0f) { m.cut (boundary, from); m.link (boundary, from, to, db); }

// --- the desk: no amplifier, no loudspeaker -------------------------------------
void direct (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Bass Direct";
    // The string itself, and a compressed copy that runs beside it. An equaliser has both.
    {
        Make m (reg, g, "Plain Cable", "Your bass as it is, with a little LA-2A below", 92, { -6.3f, -1.6f, 1.3f });
        m.tags ("bass finger fingerstyle DI direct dry clean studio recording LA-2A Teletronix parallel compression passive active jazz precision 베이스 핑거 손가락 다이렉트 직결 녹음 클린 생소리 병렬 컴프");
        m.instrument(); m.path (1); m.link (0, 0, 1);
        const auto comp = m.add (1, 0, "dynamics.optical-leveler", { { "peakReduction", 5 }, { "level", 0 } });
        join (m, 2, 1, 0, -7);
        const auto eq = m.add (0, 2, "filter.eq-bass4", { { "low", 0.5f }, { "lowMid", -1.5f }, { "high", 2 } });
        m.song ("Open", "Fuller", { set (comp, { { "level", 6 } }), set (eq, { { "low", 2.5f } }) }, "Strings", { set (eq, { { "low", 0 }, { "highMid", 3 }, { "highMidFreq", 2 }, { "high", 5 } }) });
        m.macro (1, comp, "level", -24, 9); m.macro (2, eq, "low", -6, 8); m.macro (3, eq, "high", -10, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Level Walk", "Even fingers: an LA-2A does half the work", 104, { -8.9f, 0.2f, 1.8f });
        m.tags ("bass finger fingerstyle walking even sustained compressed DI direct LA-2A Teletronix parallel compression pop ballad worship 베이스 핑거 손가락 다이렉트 고른 워킹 발라드 병렬 컴프 압축");
        m.instrument (-2); m.path (1); m.link (0, 0, 1);
        const auto comp = m.add (1, 0, "dynamics.optical-leveler", { { "peakReduction", 7 }, { "emphasis", 3 } });
        join (m, 2, 1, 0, 5);
        const auto eq = m.add (0, 2, "filter.eq-bass4", { { "low", 1.5f }, { "lowMid", 2.5f }, { "lowMidFreq", 0 }, { "highMid", 1.5f }, { "highMidFreq", 0 }, { "high", -4 } });
        m.song ("Walk", "Melody", { set (eq, { { "highMid", 5 }, { "high", -1 } }) }, "Held", { set (comp, { { "peakReduction", 9 } }), set (eq, { { "low", 3 } }) });
        m.macro (1, comp, "peakReduction", 3, 10); m.macro (2, eq, "highMid", -6, 8); m.macro (3, eq, "high", -10, 6);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Caught Pops", "Free until you pop: only peaks are held", 116, { -8.1f, 0.2f, 5.4f });
        m.tags ("bass finger pop pops slap funk DI direct dynamic limiter peak 1176 UREI parallel compression active 베이스 핑거 슬랩 팝 다이렉트 피크 리미터 펑크 병렬 컴프");
        m.instrument(); m.path (1); m.link (0, 0, 1);
        const auto comp = m.add (1, 0, "dynamics.fet-limiter", { { "input", 5 }, { "attack", 8 }, { "release", 8 }, { "ratio", 1 } });
        join (m, 2, 1, 0, -2);
        const auto eq = m.add (0, 2, "filter.eq-bass4", { { "low", 3 }, { "lowMid", -7 }, { "highMid", 3 }, { "highMidFreq", 2 }, { "high", 7 } });
        const auto limit = m.add (0, 3, "dynamics.lookahead-limiter", { { "threshold", -1 }, { "ratio", 14 }, { "attack", 0.5f }, { "release", 90 }, { "lookahead", 2 } });
        m.song ("Groove", "Scooped", { set (eq, { { "lowMid", -10 }, { "low", 5 }, { "high", 9 } }) }, "Squeezed", { set (comp, { { "input", 7 } }), set (limit, { { "threshold", -9 } }) });
        m.macro (1, limit, "threshold", 0, -20); m.macro (2, eq, "lowMid", -10, 4); m.macro (3, eq, "high", -6, 10);
        all.push_back (m.done());
    }
    // Slapped strings: the thumb and the popped notes have a compressor each, then a limiter.
    {
        Make m (reg, g, "Thumb First", "Slap DI: the thumb's lows are held level", 108, { -1, -0.8f, 0.2f });
        m.tags ("bass slap thumb funk DI direct two band split compression low end 베이스 슬랩 엄지 썸 펑크 다이렉트 저음 대역 컴프");
        m.instrument(); m.path (1); m.split (0, 0, 1, 180);
        const auto low = m.add (0, 0, "dynamics.clean-comp", { { "threshold", -30 }, { "ratio", 8 }, { "attack", 3 }, { "release", 140 }, { "level", 11 } });
        const auto high = m.add (1, 0, "dynamics.clean-comp", { { "threshold", -16 }, { "ratio", 2 }, { "attack", 8 }, { "release", 90 }, { "level", 1 } });
        join (m, 2, 1, 0);
        const auto eq = m.add (0, 2, "filter.eq-bass4", { { "low", 2 }, { "lowMid", -5 }, { "highMid", 1 }, { "highMidFreq", 2 }, { "high", 3 } });
        m.add (0, 3, "dynamics.lookahead-limiter", { { "threshold", -7 }, { "attack", 0.3f }, { "release", 80 } });
        m.song ("Thumb", "More Weight", { lift (low, 3) }, "Bright Thumb", { lift (high, 3), set (eq, { { "high", 6 } }) });
        m.macro (1, low, "threshold", -12, -44); m.macro (2, eq, "lowMid", -10, 3); m.macro (3, eq, "high", -5, 10);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Popped Strings", "Slap DI: sharp pops through a fast 1176", 118, { -3.7f, 0.6f, 1.9f });
        m.tags ("bass slap pop pops popping funk disco DI direct two band split 1176 UREI bright 베이스 슬랩 팝 펑크 디스코 다이렉트 고음 대역 컴프 밝은");
        m.instrument(); m.path (1); m.split (0, 0, 1, 320);
        const auto low = m.add (0, 0, "dynamics.clean-comp", { { "threshold", -22 }, { "ratio", 3 }, { "attack", 12 }, { "release", 180 }, { "level", 3 } });
        const auto high = m.add (1, 0, "dynamics.fet-limiter", { { "input", 6.5f }, { "output", 5.5f }, { "attack", 10 }, { "release", 9 }, { "ratio", 3 } });
        join (m, 2, 1, 0);
        const auto eq = m.add (0, 2, "filter.eq-bass4", { { "low", 3 }, { "lowMid", -4 }, { "lowMidFreq", 2 }, { "highMid", 3 }, { "highMidFreq", 2 }, { "high", 5 } });
        m.add (0, 3, "dynamics.lookahead-limiter", { { "threshold", -7 }, { "attack", 0.3f }, { "release", 60 } });
        m.song ("Pops", "Glass", { set (eq, { { "highMid", 5 }, { "high", 8 } }) }, "Pinned", { set (high, { { "input", 8.5f }, { "output", 4.5f } }), lift (high, 1.5f) });
        m.macro (1, high, "input", 3, 9); m.macro (2, eq, "high", -4, 10); m.macro (3, low, "level", -6, 10);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Two Hands Down", "Tapping: the quiet notes are lifted up", 126, { 3.1f, -0.6f, 0.1f });
        m.tags ("bass tapping two hand tap chords solo DI direct two band split upward level lift quiet notes clean 베이스 태핑 양손 투핸드 솔로 다이렉트 작은 음 컴프 클린");
        m.instrument(); m.path (1); m.split (0, 0, 1, 250);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -30 }, { "ratio", 5 }, { "attack", 1.5f }, { "release", 110 }, { "level", 9 } });
        const auto high = m.add (1, 0, "dynamics.clean-comp", { { "threshold", -44 }, { "ratio", 5 }, { "attack", 0.5f }, { "release", 90 }, { "knee", 12 }, { "level", 16 } });
        join (m, 2, 1, 0);
        const auto eq = m.add (0, 2, "filter.eq-param3", { { "lowGain", -2 }, { "midGain", 3 }, { "midFreq", 1300 }, { "highGain", 1 }, { "highFreq", 5000 }, { "highCut", 9000 } });
        m.add (0, 3, "dynamics.lookahead-limiter", { { "threshold", -8 }, { "attack", 0.5f }, { "release", 90 } });
        const auto room = m.add (0, 4, "reverb.studio-plate", { { "decay", 1.4f }, { "mix", 14 }, { "lowcut", 350 } });
        m.song ("Both Hands", "Chords", { set (eq, { { "lowGain", 1 }, { "midGain", 0 } }), set (room, { { "mix", 22 } }) }, "Upper Line", { lift (high, 3), set (eq, { { "midGain", 5 } }), set (room, { { "mix", 26 } }) });
        m.macro (1, high, "threshold", -20, -56); m.macro (2, eq, "midGain", -4, 9); m.macro (3, room, "mix", 0, 45);
        all.push_back (m.done());
    }
}

// --- in a band -------------------------------------------------------------------
void band (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Bass Band";
    // A fifth string: what lies below goes past the amplifier, through a compressor of its own.
    {
        Make m (reg, g, "Fifth String Down", "Long low B: slow hold, Aguilar and Eden above", 76, { -2.4f, -1.5f, 0.3f });
        m.tags ("bass low B 5-string 5 string five string extended range long notes sustain finger ballad worship Aguilar DB751 Eden 4x10 베이스 5현 오현 저음 B 로우비 롱톤 핑거 발라드");
        m.instrument(); m.path (1); m.split (0, 0, 1, 110);
        const auto low = m.add (0, 0, "dynamics.clean-comp", { { "threshold", -36 }, { "ratio", 3.5f }, { "attack", 3 }, { "release", 600 }, { "level", 12 } });
        m.add (0, 1, "utility.align", { { "delay", 2.5f } });     // the loudspeaker answers later than the wire: without it 100 Hz is lost
        const auto amp = m.add (1, 0, "amp.fet-tower-750", { { "gain", 4.5f }, { "bass", 5 }, { "middle", 5 }, { "treble", 4 } });
        m.add (1, 1, "cab.orchard-b410", { { "horn", -8 } });
        join (m, 3, 1, 0);
        const auto eq = m.add (0, 3, "filter.eq-param3", { { "lowCut", 24 }, { "midGain", -1.5f }, { "midFreq", 400 } });
        m.song ("Hold", "Swell", { lift (low, 2), set (amp, { { "gain", 5.5f } }) }, "Above", { set (eq, { { "midGain", 4 }, { "midFreq", 900 } }), set (amp, { { "treble", 6 } }) });
        m.macro (1, low, "level", 0, 16); m.macro (2, amp, "gain", 2, 8); m.macro (3, eq, "midGain", -8, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Eighths Below", "Low B in fast eighths: lows recover at once", 148, { -2.9f, -0.7f, 1.8f });
        m.tags ("bass low B 5-string 5 string five string fast eighth notes eighths tight finger rock pop punk Aguilar DB751 Eden 4x10 베이스 5현 오현 저음 B 로우비 8비트 빠른 핑거 록 타이트");
        m.instrument(); m.path (1); m.split (0, 0, 1, 130);
        const auto low = m.add (0, 0, "dynamics.clean-comp", { { "threshold", -30 }, { "ratio", 8 }, { "attack", 1.5f }, { "release", 45 }, { "level", 11 } });
        m.add (0, 1, "utility.align", { { "delay", 2.5f } });     // the loudspeaker answers later than the wire: without it 100 Hz is lost
        const auto amp = m.add (1, 0, "amp.fet-tower-750", { { "gain", 5.5f }, { "bass", 5 }, { "middle", 7 }, { "treble", 4 } });
        m.add (1, 1, "cab.orchard-b410", { { "position", 2.5f }, { "horn", -12 } });
        join (m, 3, 1, 0, -3);
        const auto eq = m.add (0, 3, "filter.eq-param3", { { "lowCut", 32 }, { "lowGain", -1 }, { "midGain", 4 }, { "midFreq", 600 }, { "highGain", -5 }, { "highFreq", 2500 } });
        m.song ("Verse", "Chorus", { set (amp, { { "gain", 6.5f } }), set (eq, { { "midGain", 6 } }) }, "Break", { set (low, { { "threshold", -38 } }), set (eq, { { "midGain", 5 }, { "midFreq", 1200 } }) });
        m.macro (1, low, "release", 20, 400); m.macro (2, amp, "gain", 3, 9); m.macro (3, eq, "midGain", -6, 9);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Dropped Pick", "Tuned down with a pick: outline in the mids", 132, { -2.5f, 0.5f, -0.3f });
        m.tags ("bass pick plectrum drop tuning downtuned down-tuned drop A low B 5-string 5 string metalcore rock Aguilar DB751 Eden 4x10 베이스 피크 다운튜닝 드롭 5현 오현 로우비 록 중역");
        m.instrument(); m.path (1); m.split (0, 0, 1, 160);
        const auto low = m.add (0, 0, "dynamics.clean-comp", { { "threshold", -30 }, { "ratio", 5 }, { "attack", 6 }, { "release", 110 }, { "level", 7 } });
        m.add (0, 1, "utility.align", { { "delay", 2.5f } });     // the loudspeaker answers later than the wire: without it 100 Hz is lost
        const auto amp = m.add (1, 0, "amp.fet-tower-750", { { "gain", 7.5f }, { "bass", 4.5f }, { "middle", 9 }, { "treble", 4.5f } });
        m.add (1, 1, "cab.orchard-b410", { { "position", 2.5f }, { "horn", -30 }, { "highcut", 4500 } });
        join (m, 3, 1, 0, -5);
        const auto eq = m.add (0, 3, "filter.eq-param3", { { "lowCut", 28 }, { "midGain", 6 }, { "midFreq", 750 }, { "midQ", 0.8f }, { "highGain", -8 }, { "highFreq", 2500 } });
        m.song ("Riff", "Chorus", { set (amp, { { "gain", 9 } }) }, "Alone", { set (eq, { { "midGain", 8 }, { "midFreq", 1100 }, { "highGain", -4 } }), lift (low, 1.5f) });
        m.macro (1, eq, "midFreq", 400, 2500); m.macro (2, amp, "gain", 4, 10); m.macro (3, low, "level", 0, 14);
        all.push_back (m.done());
    }
    // Short notes: the strings are darkened and the compressor lets go of the body behind the stroke.
    {
        Make m (reg, g, "Felt Soul", "Palm on the strings: dark, short, one 12\"", 98, { -1, -0.9f, 1.1f });
        m.tags ("bass muted mute palm mute felt foam soul motown r&b flatwound flats finger thumb vintage short notes small amp Fender Bassman 베이스 뮤트 팜뮤트 소울 모타운 플랫와운드 핑거 짧은 음 빈티지");
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -34 }, { "ratio", 4 }, { "attack", 12 }, { "release", 110 }, { "level", 10 } });
        // The palm: it hears only the scratch of the stroke, which dies before the note does.
        const auto palm = m.add (0, 1, "dynamics.hard-gate", { { "scLow", 900 }, { "open", -46 }, { "close", -50 }, { "hold", 60 }, { "decay", 200 }, { "range", -22 } });
        const auto felt = m.add (0, 2, "filter.slope-cut", { { "hpFreq", 40 }, { "hpSlope", 1 }, { "lpFreq", 750 } });
        const auto amp = m.add (0, 3, "amp.silver-panel-bass", { { "volume", 4.5f }, { "bass", 5 }, { "treble", 3 } });
        m.add (0, 4, "cab.light-b112", { { "highcut", 3500 } });
        m.song ("Felt", "Louder Room", { set (amp, { { "volume", 5.5f } }), set (felt, { { "lpFreq", 1000 } }) }, "Fingertips", { set (felt, { { "lpFreq", 1800 } }), set (palm, { { "decay", 600 } }) });
        m.macro (1, felt, "lpFreq", 300, 3000); m.macro (2, palm, "decay", 60, 1500); m.macro (3, amp, "volume", 2.5f, 7);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Bubblegum Pick", "Muted pick: the click stays, the note is short", 120, { -3.6f, -1.7f, 1.4f });
        m.tags ("bass pick plectrum muted palm mute sixties 60s pop studio click clicky short notes small amp Fender Bassman 베이스 피크 뮤트 팜뮤트 60년대 팝 짧은 음 어택");
        m.instrument();
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -32 }, { "ratio", 4 }, { "attack", 20 }, { "release", 90 }, { "level", 8 } });
        const auto palm = m.add (0, 1, "dynamics.hard-gate", { { "scLow", 900 }, { "open", -39 }, { "close", -43 }, { "hold", 25 }, { "decay", 90 }, { "range", -36 } });
        const auto felt = m.add (0, 2, "filter.eq-param3", { { "lowCut", 50 }, { "midGain", 5 }, { "midFreq", 750 }, { "highGain", -5 }, { "highFreq", 2500 }, { "highCut", 4000 } });
        const auto amp = m.add (0, 3, "amp.silver-panel-bass", { { "volume", 4.5f }, { "bass", 6 }, { "treble", 5 } });
        m.add (0, 4, "cab.light-b112", { { "position", 2.5f }, { "horn", -18 } });
        m.song ("Click", "Chorus", { set (amp, { { "volume", 6 } }), set (felt, { { "midGain", 6 } }) }, "Open Strings", { off (palm), set (felt, { { "highCut", 6500 } }) });
        m.macro (1, palm, "decay", 20, 900); m.macro (2, felt, "midGain", -4, 10); m.macro (3, amp, "treble", 2, 10);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Island Weight", "Reggae: all lows, held, hardly any top", 74, { -5, 1.1f, 1.6f });
        m.tags ("bass reggae dub roots ska deep sub round finger thumb muted small amp Fender Bassman 베이스 레게 덥 루츠 저음 핑거 엄지 묵직한");
        m.instrument();
        const auto felt = m.add (0, 0, "filter.slope-cut", { { "hpFreq", 28 }, { "hpSlope", 1 }, { "lpFreq", 260 }, { "lpSlope", 2 } });
        const auto hold = m.add (0, 1, "dynamics.clean-comp", { { "threshold", -30 }, { "ratio", 4 }, { "attack", 12 }, { "release", 900 }, { "level", 8 } });
        const auto amp = m.add (0, 2, "amp.silver-panel-bass", { { "volume", 4 }, { "bass", 7.5f }, { "treble", 1.5f }, { "deep", 1 } });
        m.add (0, 3, "cab.light-b112", { { "position", 7 }, { "highcut", 2000 } });
        const auto tape = m.spare (0, 5, "delay.orbit", { { "note", k8D }, { "mix", 30 } });
        m.song ("One Drop", "Steppers", { set (felt, { { "lpFreq", 420 } }), set (amp, { { "volume", 4.6f } }) }, "Dub", { on (tape) });
        m.macro (1, felt, "lpFreq", 120, 900); m.macro (2, amp, "bass", 3, 10); m.macro (3, hold, "threshold", -14, -46);
        all.push_back (m.done());
    }
    // A pick in a rock band: a valve preamplifier feeds the desk and an Ampeg with its eight tens.
    {
        Make m (reg, g, "Second Album Pick", "Indie pick: more Noble DI than Ampeg SVT", 128, { -5.5f, -0.5f, -0.5f });
        m.tags ("bass pick plectrum indie alternative rock post-punk Noble preamp DI Ampeg SVT 8x10 blend bright 베이스 피크 인디 얼터너티브 포스트펑크 록 다이렉트 암펙 병렬");
        m.instrument(); m.path (1);
        const auto pre = m.add (0, 0, "drive.velvet", { { "bass", 0.5f }, { "treble", 6 }, { "volume", 6 } });
        m.link (1, 0, 1);
        const auto amp = m.add (0, 1, "amp.stadium-classic", { { "gain", 5.5f }, { "drive", 5 }, { "bass", 4 }, { "middle", 5 }, { "treble", 6 } }, true, -5);
        m.add (0, 2, "cab.flag-b810");
        m.add (1, 1, "dynamics.opto-bass", { { "compress", 4 } });
        m.add (1, 2, "utility.align", { { "delay", 2 }, { "polarity", 1 } });      // so that wire and microphone push together at 80 Hz
        join (m, 3, 1, 0);
        const auto eq = m.add (0, 3, "filter.eq-param3", { { "lowGain", -3 }, { "midGain", -1 }, { "midFreq", 400 }, { "highGain", 5 }, { "highFreq", 2000 } });
        m.song ("Verse", "Chorus", { lift (amp, -1), set (amp, { { "gain", 7 } }) }, "Outro", { lift (amp, 0), set (amp, { { "gain", 8 } }), set (eq, { { "midGain", 2 }, { "midFreq", 900 } }) });
        m.macro (1, amp, "level", -20, 8); m.macro (2, eq, "highGain", -6, 9); m.macro (3, pre, "bass", 0, 10);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Fast Downstrokes", "Punk pick: SVT mids in front, DI for bite", 178, { -8.9f, 0.6f, 0.9f });
        m.tags ("bass pick plectrum punk punk rock downstrokes hardcore garage pop punk Noble preamp Ampeg SVT 8x10 mids grit 베이스 피크 펑크록 펑크 다운피킹 하드코어 록 암펙 중역");
        m.instrument(); m.path (1);
        const auto pre = m.add (0, 0, "drive.velvet", { { "bass", 1.5f }, { "treble", 5.5f }, { "volume", 7 } });
        m.link (1, 0, 1, -6);
        const auto amp = m.add (0, 1, "amp.stadium-classic", { { "gain", 8 }, { "drive", 7 }, { "bass", 3.5f }, { "middle", 8 }, { "midfreq", 2 }, { "treble", 6 }, { "brt", 1 } });
        m.add (0, 2, "cab.flag-b810", { { "position", 1.5f } });
        m.add (1, 1, "dynamics.fet-limiter", { { "input", 5 }, { "attack", 6 }, { "release", 8 } });
        m.add (1, 2, "utility.align", { { "delay", 2 }, { "polarity", 1 } });
        join (m, 3, 1, 0);
        const auto eq = m.add (0, 3, "filter.eq-param3", { { "lowCut", 45 }, { "midGain", 5 }, { "midFreq", 950 }, { "highGain", 1 } });
        m.song ("Verse", "Chorus", { set (amp, { { "gain", 9 } }) }, "Bass Break", { set (eq, { { "midGain", 8 }, { "midFreq", 1300 } }), set (amp, { { "gain", 9 } }) });
        m.macro (1, amp, "gain", 4, 10); m.macro (2, eq, "midGain", -3, 10); m.macro (3, pre, "treble", 0, 10);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Slow Van Heavy", "Heavy rock pick: the SVT cabinet leads", 84, { -5.2f, 0.4f, 1.9f });
        m.tags ("bass pick plectrum heavy rock stoner doom grunge hard rock Noble preamp Ampeg SVT 8x10 valve drive thick 베이스 피크 헤비 록 스토너 둠 그런지 하드록 암펙 묵직한 진공관");
        m.instrument(); m.path (1);
        const auto pre = m.add (0, 0, "drive.velvet", { { "bass", 1 }, { "treble", 4 }, { "volume", 8 } });
        m.link (1, 0, 1, -12);
        const auto amp = m.add (0, 1, "amp.stadium-classic", { { "gain", 9 }, { "drive", 9 }, { "bass", 4 }, { "middle", 8 }, { "midfreq", 1 }, { "treble", 7 } });
        m.add (0, 2, "cab.flag-b810", { { "position", 2.5f }, { "distance", 6 } });
        m.add (1, 1, "dynamics.opto-bass", { { "compress", 6 } });
        m.add (1, 2, "utility.align", { { "delay", 1.5f }, { "polarity", 1 } });
        join (m, 3, 1, 0);
        const auto eq = m.add (0, 3, "filter.eq-param3", { { "lowCut", 35 }, { "lowGain", -3 }, { "midGain", 4 }, { "midFreq", 420 }, { "highGain", 3 }, { "highFreq", 1800 }, { "highCut", 5500 } });
        m.song ("Riff", "Wall", { set (pre, { { "volume", 9 } }), set (eq, { { "highCut", 7000 } }) }, "Growl", { set (amp, { { "gain", 10 }, { "middle", 8 }, { "midfreq", 2 } }), set (eq, { { "midFreq", 700 } }) });
        m.macro (1, amp, "drive", 4, 10); m.macro (2, eq, "midGain", -4, 8); m.macro (3, eq, "highCut", 2000, 10000);
        all.push_back (m.done());
    }
}

// --- modern metal: the lows stay clean, a gate stops what is distorted ------------
void metal (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Bass Metal";
    {
        Make m (reg, g, "Stop on the One", "Short riffs: hard gate, then a Darkglass B3K", 160, { 0.1f, 0.6f, 0.7f });
        m.tags ("bass metal modern metal djent metalcore pick plectrum tight gate Darkglass B3K Microtubes 5-string low B parallel clean lows distortion 베이스 메탈 젠트 메탈코어 피크 타이트 게이트 다크글래스 5현 디스토션 클린 저음");
        m.instrument(); m.path (1, 0); m.split (1, 0, 1, 170);
        const auto gate = m.add (0, 0, "dynamics.tight-gate", { { "gate", 5 } });     // here the lows stop too
        m.add (0, 1, "dynamics.clean-comp", { { "threshold", -30 }, { "ratio", 6 }, { "attack", 1.5f }, { "release", 60 }, { "level", 10 } });
        const auto grit = m.add (1, 1, "drive.copper", { { "drive", 5.5f }, { "blend", 9 }, { "grunt", 0 }, { "attack", 1 } });
        m.add (1, 2, "cab.north-b410", { { "position", 2.5f }, { "horn", -18 }, { "highcut", 6500 } });
        join (m, 4, 1, 0, -11);
        const auto eq = m.add (0, 4, "filter.eq-param3", { { "lowCut", 30 }, { "lowGain", 1 }, { "midGain", -3 }, { "midFreq", 420 }, { "highGain", 1 }, { "highFreq", 3000 } });
        m.song ("Riff", "Open", { set (gate, { { "gate", 2 } }) }, "Bass Alone", { set (grit, { { "drive", 7.5f } }), set (eq, { { "midGain", 1 }, { "midFreq", 900 } }) });
        m.macro (1, gate, "gate", 0, 8); m.macro (2, grit, "drive"); m.macro (3, eq, "highGain", -8, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Bridge of Iron", "Long notes: Darkglass B7K Ultra, open gate", 92, { 1.9f, 0.3f, -0.6f });
        m.tags ("bass metal modern metal progressive prog long notes sustain finger Darkglass B7K Ultra Microtubes 5-string low B parallel clean lows overdrive 베이스 메탈 프로그레시브 롱톤 핑거 다크글래스 5현 오버드라이브 클린 저음 서스테인");
        m.instrument(); m.path (1, 0); m.split (0, 0, 1, 140);
        const auto low = m.add (0, 0, "dynamics.clean-comp", { { "threshold", -36 }, { "ratio", 4 }, { "attack", 4 }, { "release", 500 }, { "level", 12 } });
        const auto gate = m.add (1, 0, "dynamics.hard-gate", { { "open", -58 }, { "close", -66 }, { "hold", 120 }, { "decay", 700 } });
        const auto grit = m.add (1, 1, "drive.cobalt", { { "drive", 4.5f }, { "blend", 7 }, { "low-mid", 6 }, { "high-mid", 6 }, { "grunt", 1 } });
        m.add (1, 2, "cab.north-b410", { { "position", 3 }, { "horn", -20 }, { "highcut", 6000 } });
        join (m, 4, 1, 0, -8);
        const auto eq = m.add (0, 4, "filter.eq-param3", { { "lowCut", 26 }, { "midGain", 2 }, { "midFreq", 650 } });
        m.song ("Bridge", "Lift", { set (grit, { { "drive", 6 } }), set (eq, { { "midGain", 4 } }) }, "Lead", { set (grit, { { "drive", 7.5f }, { "high-mid", 7.5f } }), set (eq, { { "midGain", 5 }, { "midFreq", 1100 } }) });
        m.macro (1, grit, "drive"); m.macro (2, gate, "decay", 50, 2000); m.macro (3, low, "level", 0, 18);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Wire Brush", "Rough pick: Darkglass Alpha Omicron on top", 142, { 1.6f, 1, 0.2f });
        m.tags ("bass metal death metal hardcore pick plectrum rough aggressive Darkglass Alpha Omicron distortion clank parallel clean lows 베이스 메탈 데스메탈 하드코어 피크 거친 다크글래스 디스토션 클린 저음");
        m.instrument(); m.path (1, 0); m.split (0, 0, 1, 210);
        m.add (0, 0, "dynamics.clean-comp", { { "threshold", -32 }, { "ratio", 6 }, { "attack", 4 }, { "release", 90 }, { "level", 9 } });
        const auto gate = m.add (1, 0, "dynamics.hard-gate", { { "open", -44 }, { "close", -51 }, { "hold", 30 }, { "decay", 70 } });
        const auto grit = m.add (1, 1, "drive.twin-ridge", { { "drive", 8 }, { "mod", 7 }, { "blend", 10 }, { "bite", 1 } });
        m.add (1, 2, "cab.north-b410", { { "position", 1.5f }, { "horn", -12 }, { "highcut", 7500 } });
        join (m, 4, 1, 0, -14);
        const auto eq = m.add (0, 4, "filter.eq-param3", { { "lowCut", 32 }, { "midGain", -2 }, { "midFreq", 350 }, { "highGain", 1 }, { "highFreq", 2200 } });
        m.song ("Scrape", "Growl", { set (grit, { { "growl", 1 }, { "bite", 0 } }) }, "All In", { set (grit, { { "drive", 10 }, { "growl", 1 } }), set (eq, { { "midGain", 3 }, { "midFreq", 800 } }) });
        m.macro (1, grit, "drive", 3, 10); m.macro (2, grit, "mod"); m.macro (3, gate, "open", -70, -28);
        all.push_back (m.done());
    }
}

// --- synth and space ----------------------------------------------------------------
void synthAndSpace (const Registry& reg, std::vector<StarterRig>& all)
{
    const char* g = "Bass Synth & Space";
    // An octave, a filter that follows the hand, a compressor; the string runs beside them.
    {
        Make m (reg, g, "Cellar Octave", "Sub: BOSS OC-2 into a Moog lowpass; keys too", 124, { 2.4f, 0.9f, -0.1f });
        m.tags ("bass synth bass synthesizer sub octave OC-2 Boss Moog Moogerfooger MF-101 envelope filter electronic house hip hop trap finger 베이스 신스 신디 신스베이스 서브 옥타브 무그 필터 일렉트로닉 힙합 핑거 keys 건반");
        m.instrument (-9); m.path (1); m.link (0, 0, 1);
        m.add (0, 0, "filter.slope-cut", { { "hpFreq", 30 }, { "lpFreq", 600 } });
        const auto oct = m.add (1, 0, "pitch.stair-sub", { { "oct1", 9 }, { "oct2", 0 }, { "direct", 1.5f }, { "tone", 900 } });
        const auto env = m.add (1, 1, "filter.env-ladder", { { "amount", 4 }, { "mix", 10 }, { "cutoff", 3 }, { "resonance", 3 }, { "poles", 1 }, { "speed", 1 } });
        m.add (1, 2, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 4 }, { "attack", 10 }, { "release", 160 }, { "level", 5 } });
        // The sub from the keys: plain waves, one of them an octave deeper, under a lid that is almost shut.
        const auto keys = m.keys (2, "synth.three-osc", { -3.2f, 4.2f, 0.2f }, { { "osc1_range", 3 }, { "osc1_wave", 0 }, { "osc1_level", 80 }, { "osc2_range", 3 }, { "osc2_freq", 0.04f }, { "osc2_wave", 2 }, { "osc2_level", 35 }, { "osc3_range", 2 }, { "osc3_wave", 0 }, { "osc3_level", 70 }, { "cutoff", 150 }, { "emphasis", 18 }, { "contour", 1.8f }, { "f_attack", 2 }, { "f_decay", 420 }, { "f_sustain", 20 }, { "a_attack", 3 }, { "a_decay", 700 }, { "a_sustain", 85 }, { "priority", 2 } });
        m.song ("Sub", "Opening", { set (env, { { "amount", 7 }, { "resonance", 5 } }), set (keys, { { "contour", 3 }, { "emphasis", 35 }, { "f_decay", 600 } }) }, "Fifth Floor", { set (env, { { "cutoff", 5.5f }, { "amount", 7 } }), set (oct, { { "direct", 5 } }), set (keys, { { "cutoff", 330 }, { "contour", 2.6f }, { "osc2_level", 70 } }) });
        m.macro (1, env, "cutoff"); m.macro (2, env, "amount"); m.macro (3, oct, "direct");
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Rubber Mothership", "Funk: OctaBass into a Mu-Tron III; keys too", 104, { 2.3f, 0.5f, 3.9f });
        m.tags ("bass synth bass funk p-funk envelope filter auto wah Mu-Tron III EBS OctaBass octave touch quack finger slap 베이스 신스 펑크 오토와우 엔벨로프 필터 뮤트론 옥타브 핑거 슬랩 쫀득 keys 건반");
        m.instrument (-12); m.path (1); m.link (0, 0, 1);
        m.add (0, 0, "filter.slope-cut", { { "hpFreq", 200 }, { "lpFreq", 5000 } });
        const auto oct = m.add (1, 0, "pitch.deep-range", { { "octave", 55 }, { "normal", 100 }, { "range", 1 }, { "tone", 300 } });
        const auto env = m.add (1, 1, "filter.env-opto", { { "gain", 5 }, { "peak", 6.5f }, { "mode", 0 }, { "release", 0.6f } });
        m.add (1, 2, "dynamics.clean-comp", { { "threshold", -24 }, { "ratio", 6 }, { "attack", 0.5f }, { "release", 120 }, { "level", 7 } });
        m.add (1, 3, "dynamics.lookahead-limiter", { { "threshold", -10 }, { "attack", 0.3f }, { "release", 70 } });
        // The rubber bass on a synthesizer: saws, a filter that yawns at every key, a short slide.
        const auto keys = m.keys (2, "synth.three-osc", { 1.7f, 1.1f, 0.4f }, { { "osc1_range", 3 }, { "osc1_wave", 2 }, { "osc1_level", 85 }, { "osc2_range", 2 }, { "osc2_freq", 0.05f }, { "osc2_wave", 3 }, { "osc2_level", 60 }, { "osc3_range", 3 }, { "osc3_freq", -0.06f }, { "osc3_wave", 2 }, { "osc3_level", 55 }, { "cutoff", 190 }, { "emphasis", 52 }, { "contour", 3.2f }, { "f_attack", 12 }, { "f_decay", 260 }, { "f_sustain", 8 }, { "a_attack", 2 }, { "a_decay", 500 }, { "a_sustain", 80 }, { "glide", 45 }, { "glide_on", 1 }, { "priority", 2 } });
        m.song ("Rubber", "Wide Open", { set (env, { { "gain", 7.5f }, { "peak", 9 } }), set (keys, { { "contour", 4 }, { "f_decay", 420 } }) }, "Quack", { set (env, { { "mode", 1 }, { "gain", 6.5f }, { "peak", 8 }, { "level", 8 } }), set (oct, { { "octave", 70 } }), set (keys, { { "emphasis", 74 }, { "f_attack", 45 }, { "f_decay", 200 }, { "cutoff", 260 } }) });
        m.macro (1, env, "gain"); m.macro (2, env, "peak"); m.macro (3, oct, "octave", 0, 90);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Neon Upper Lip", "Solo: POG2 octave up, filter; or a synth lead", 116, { -0.1f, 1.1f, 1.8f });
        m.tags ("bass synth lead solo octave up POG2 Electro-Harmonix envelope filter fusion finger tapping bright 베이스 신스 솔로 리드 옥타브 업 포그 필터 퓨전 핑거 태핑 keys 건반");
        m.instrument (-3); m.path (1, 3); m.link (0, 0, 1);
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 6 } });
        const auto oct = m.add (1, 0, "pitch.choir-stack", { { "dry", 30 }, { "oct1", 15 }, { "up1", 100 }, { "up2", 20 } });
        const auto env = m.add (1, 1, "filter.env-follow", { { "frequency", 700 }, { "q", 2 }, { "sensitivity", 6 }, { "decay", 350 }, { "mode", 0 } });
        m.add (1, 2, "dynamics.clean-comp", { { "threshold", -28 }, { "ratio", 6 }, { "attack", 0.2f }, { "release", 180 }, { "level", 9 } });
        m.add (1, 3, "dynamics.lookahead-limiter", { { "threshold", -10 }, { "attack", 0.3f }, { "release", 90 } });
        const auto echo = m.add (1, 4, "delay.driftduck", { { "note", k8D }, { "mix", 26 }, { "feedback", 34 }, { "duckpost", 40 }, { "mode", 0 } });
        // The solo on a synthesizer: two saws and a pulse that sing, into the same echo.
        const auto keys = m.keys (2, "synth.three-osc", { -10.2f, 0.2f, 1.5f }, { { "osc1_wave", 2 }, { "osc2_freq", 0.09f }, { "osc3_range", 2 }, { "osc3_wave", 4 }, { "osc3_level", 40 }, { "cutoff", 900 }, { "emphasis", 40 }, { "contour", 2.2f }, { "f_attack", 15 }, { "f_decay", 700 }, { "f_sustain", 45 }, { "a_attack", 3 }, { "a_decay", 280 }, { "a_sustain", 90 }, { "decay_on", 1 }, { "glide", 60 }, { "glide_on", 1 }, { "priority", 2 } });
        m.link (4, 2, 1);
        m.song ("Lead", "Glow", { set (oct, { { "up2", 60 }, { "detune", 30 } }), set (keys, { { "osc3_range", 4 }, { "osc3_wave", 2 } }) }, "Long Lead", { set (echo, { { "mix", 40 }, { "feedback", 45 } }), set (env, { { "q", 6 } }), set (keys, { { "emphasis", 58 }, { "a_decay", 600 } }) });
        m.macro (1, env, "sensitivity"); m.macro (2, oct, "up1"); m.macro (3, echo, "mix", 0, 60);
        all.push_back (m.done());
    }
    // The string stays dry in the middle. Only what lies above the crossover goes to the sides.
    {
        Make m (reg, g, "Narrow Chapel", "Ballad: a thin Dimension D halo over dry bass", 68, { -4.7f, 0.7f, 1.3f });
        m.tags ("bass ballad fretless finger chorus Roland Dimension D SDD-320 plate reverb slow soft space ambient dry centre 베이스 발라드 프렛리스 핑거 코러스 플레이트 리버브 공간 잔향 부드러운");
        m.instrument(); m.path (1, -5);
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 5 } });
        const auto wood = m.add (0, 1, "filter.eq-param3", { { "midGain", 2.5f }, { "midFreq", 300 }, { "highGain", -5 }, { "highFreq", 1800 } });
        m.link (1, 0, 1, 0, Band::high, 300);
        const auto wide = m.add (1, 1, "modulation.still-water-chorus", { { "sw1", 1 }, { "mix", 100 } });
        const auto plate = m.add (1, 3, "reverb.studio-plate", { { "decay", 1.8f }, { "mix", 45 }, { "lowcut", 300 }, { "highcut", 6000 } });
        m.song ("Backing", "Chorus", { set (plate, { { "mix", 58 }, { "decay", 2.4f } }), lift (plate, 2) }, "Last Note", { set (plate, { { "mix", 75 }, { "decay", 4.5f } }), lift (plate, 4) });
        m.macro (1, plate, "level", -30, 6); m.macro (2, plate, "decay", 0.8f, 8); m.macro (3, wood, "highGain", -12, 4); (void) wide;
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Answering Echo", "Solo: SDE-3000 repeats answer a dry line", 84, { 2.2f, 0.3f, 1.1f });
        m.tags ("bass solo melody fretless finger echo delay repeats Roland SDE-3000 Boss CE-2 chorus space dry centre 베이스 솔로 멜로디 프렛리스 핑거 딜레이 에코 반복 코러스 공간");
        m.instrument(); m.path (1, -3);
        m.add (0, 0, "dynamics.optical-leveler", { { "peakReduction", 6 } });
        m.add (0, 1, "filter.eq-param3", { { "midGain", 5 }, { "midFreq", 850 }, { "lowGain", -3 }, { "highGain", 2 } });
        m.link (2, 0, 1, 0, Band::high, 220);
        m.add (1, 2, "modulation.compact-chorus", { { "rate", 2.5f }, { "depth", 5 }, { "blend", 50 } });
        const auto echo = m.add (1, 3, "delay.rack83", { { "note", k8D }, { "mix", 100 }, { "feedback", 48 }, { "highcut", 4500 }, { "duckpost", 45 }, { "ducksens", 55 } });
        const auto hall = m.add (1, 5, "reverb.open-hall", { { "time", 2.2f }, { "level", 24 }, { "lowcut", 300 } });
        m.song ("Answer", "Closer", { set (echo, { { "feedback", 30 } }), lift (hall, -3) }, "Flight", { set (echo, { { "feedback", 62 }, { "duckpost", 20 } }), lift (hall, 2), set (hall, { { "level", 40 } }) });
        m.macro (1, echo, "level", -24, 6); m.macro (2, echo, "feedback", 0, 80); m.macro (3, hall, "level", 0, 70);
        all.push_back (m.done());
    }
    {
        Make m (reg, g, "Three Note Bloom", "Chords: CS-5 Tri-Stereo, no space below 500", 80, { -6.4f, 0.6f, 1.5f });
        m.tags ("bass chords chordal double stops tapping fingerstyle Dytronics CS-5 Tri-Stereo chorus wide plate clean ambient dry lows 베이스 코드 화음 더블스탑 핑거 태핑 코러스 와이드 공간 클린");
        m.instrument(); m.path (1, -2);
        m.add (0, 0, "dynamics.opto-bass", { { "compress", 3 } });
        m.add (0, 1, "filter.eq-param3", { { "lowGain", -4 }, { "lowFreq", 120 }, { "highGain", 2 } });
        m.link (2, 0, 1, 0, Band::high, 500);
        const auto wide = m.add (1, 2, "modulation.three-line-chorus", { { "rate", 0.35f }, { "mix", 100 } });
        const auto echo = m.spare (1, 3, "delay.volley", { { "note", k8D }, { "mix", 40 } });
        const auto plate = m.add (1, 4, "reverb.bright-sheet", { { "time", 2.6f }, { "level", 45 }, { "lowcut", 500 } });
        m.song ("Chords", "Bloom", { set (plate, { { "level", 62 }, { "time", 4 } }), lift (plate, 2) }, "Ripples", { on (echo), lift (plate, 1) });
        m.macro (1, wide, "level", -12, 6); m.macro (2, plate, "level", 0, 90); m.macro (3, plate, "time", 0.6f, 7);
        all.push_back (m.done());
    }
}
} // namespace

void bassRigs (const mr::Registry& registry, std::vector<StarterRig>& all)
{
    direct (registry, all);
    band (registry, all);
    metal (registry, all);
    synthAndSpace (registry, all);
}
