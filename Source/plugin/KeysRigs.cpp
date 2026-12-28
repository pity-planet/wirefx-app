// Presets for the instruments: two for each. RigMaker.h explains how a rig is written.
//
// The keys come from MIDI, the screen or the computer's keyboard. The row has no input, so a guitar
// that is plugged in stays silent. The dry instrument stands in front; only the clouds are mostly space.
// The first word of the tags says how it is played, and KeysRigsTest plays it that way:
//   bass riff lead slow chords stabs pad ostinato arpeggio bells split hold
// Each instrument comes with a level of its own, so that pedals and echoes behind it get what they expect.

#include "RigMaker.h"

void keysRigs (const mr::Registry&, std::vector<StarterRig>&);

namespace
{
using namespace rigs;
constexpr const char* kKeys = "Keys";

// The instrument in the first column of a row without an input.
BlockId play (Make& m, const char* id, float db, const Sets& sets) { m.path (0); return m.add (0, 0, id, sets, true, db); }

// --- one voice, analogue ----------------------------------------------------------
void oneVoice (const Registry& reg, std::vector<StarterRig>& all)
{
    // The acid line: once by hand, once by its own steps.
    {
        Make m (reg, kKeys, "Acid Line by Hand", "Short low notes; overlap two keys to slide", 128, { -1.4f, -0.2f, 4.7f });
        m.tags ("riff acid bass line squelch techno house resonance filter slide accent distortion echo synth keys 애시드 베이스 리프 스퀠치 테크노 하우스 필터 슬라이드 신스 건반");
        const auto line = play (m, "synth.acid-line", 3, { { "wave", 0 }, { "cutoff", 340 }, { "resonance", 80 }, { "envmod", 50 }, { "decay", 480 }, { "accent", 70 } });
        const auto dirt = m.spare (0, 1, "drive.slate", { { "dist", 4.5f }, { "tone", 3.5f }, { "level", 6 } });
        const auto echo = m.add (0, 3, "delay.clear", { { "note", k8D }, { "feedback", 38 }, { "mix", 16 }, { "lowcut", 350 }, { "highcut", 5000 }, { "width", 80 } });
        m.song ("Closed", "Opening", { set (line, { { "cutoff", 620 }, { "envmod", 68 }, { "decay", 800 } }), set (echo, { { "mix", 20 } }) },
                "Distorted", { on (dirt), set (line, { { "cutoff", 480 }, { "resonance", 95 }, { "envmod", 60 } }) });
        m.macro (1, line, "cutoff", 120, 2200); m.macro (2, line, "resonance", 20, 100); m.macro (3, echo, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "One Key, Sixteen Steps", "Hold one low key: the line runs and follows", 124, { -0.5f, -1.4f, 2 });
        m.tags ("hold one key sequence sequencer pattern acid bass square phaser techno house groove synth keys 시퀀서 시퀀스 패턴 애시드 베이스 한 건반 페이저 테크노 신스");
        const auto line = play (m, "synth.acid-line", 0, { { "wave", 1 }, { "play", 2 }, { "pattern", 1 }, { "cutoff", 420 }, { "resonance", 66 }, { "envmod", 42 }, { "decay", 420 }, { "accent", 75 }, { "bass", 1 } });
        const auto sweep = m.add (0, 1, "modulation.current-phaser", { { "note", k1 }, { "color", 0 }, { "mix", 35 } });
        const auto echo = m.add (0, 3, "delay.volley", { { "note", k8 }, { "feedback", 30 }, { "mix", 14 }, { "lowcut", 400 }, { "highcut", 6000 } });
        m.song ("Main Line", "Answer", { set (line, { { "pattern", 11 }, { "cutoff", 640 } }) },
                "Half Speed", { set (line, { { "pattern", 3 }, { "rate", 1 }, { "decay", 1500 }, { "resonance", 80 } }), set (sweep, { { "mix", 50 } }), set (echo, { { "mix", 20 } }) });
        m.macro (1, line, "cutoff", 120, 2200); m.macro (2, line, "decay", 200, 2000); m.macro (3, sweep, "mix", 0, 60);
        all.push_back (m.done());
    }
    // Three oscillators: the floor of a band, and a singer.
    {
        Make m (reg, kKeys, "Three-Voice Floor Bass", "Low single notes that hold a band together", 100, { -3, 0.6f, 2.4f });
        m.tags ("bass low round warm analog analogue mono synth compressor tube drive funk soul rock keys 신스 베이스 저음 둥근 따뜻한 아날로그 모노 컴프 건반");
        const auto bass = play (m, "synth.three-osc", -0.4f, { { "osc1_range", 2 }, { "osc1_wave", 2 }, { "osc1_level", 75 }, { "osc2_range", 2 }, { "osc2_wave", 4 }, { "osc2_level", 60 }, { "osc3_range", 1 }, { "osc3_wave", 0 }, { "osc3_level", 45 }, { "cutoff", 170 }, { "emphasis", 22 }, { "contour", 2.6f }, { "f_attack", 2 }, { "f_decay", 380 }, { "f_sustain", 12 }, { "a_decay", 700 }, { "a_sustain", 70 } });
        const auto comp = m.add (0, 1, "dynamics.optical-leveler", { { "peakReduction", 4 }, { "emphasis", 2 } });
        const auto dirt = m.spare (0, 2, "drive.umber", { { "drive", 3.5f }, { "era", 4 }, { "blend", 6 }, { "level", 6 } });
        m.song ("Round", "More Edge", { set (bass, { { "cutoff", 330 }, { "contour", 3 }, { "f_sustain", 25 } }) },
                "Growl", { on (dirt), set (bass, { { "cutoff", 260 }, { "emphasis", 38 }, { "f_decay", 600 } }) });
        m.macro (1, bass, "cutoff", 60, 1200); m.macro (2, bass, "f_decay", 80, 2000); m.macro (3, comp, "peakReduction", 0, 8);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Long Glide Lead", "One slow melody; hold a key to glide to it", 92, { -5.4f, 0.4f, 2.6f });
        m.tags ("lead solo melody glide portamento analog analogue mono synth tape echo plate progressive keys 리드 솔로 멜로디 글라이드 포르타멘토 아날로그 테이프 에코 신스 건반");
        const auto lead = play (m, "synth.three-osc", 0.9f, { { "osc1_wave", 2 }, { "osc2_freq", 0.09f }, { "osc3_range", 2 }, { "osc3_wave", 4 }, { "osc3_level", 45 }, { "cutoff", 1100 }, { "emphasis", 38 }, { "contour", 1.6f }, { "f_attack", 25 }, { "f_decay", 1500 }, { "f_sustain", 60 }, { "a_decay", 320 }, { "a_sustain", 90 }, { "glide", 80 }, { "glide_on", 1 }, { "decay_on", 1 }, { "priority", 2 } });
        const auto echo = m.add (0, 3, "delay.slide", { { "note", k4 }, { "sustain", 3.2f }, { "mix", 26 }, { "wow", 35 }, { "treble", -3 } });
        const auto plate = m.add (0, 5, "reverb.studio-plate", { { "decay", 2.2f }, { "mix", 14 }, { "lowcut", 250 } });
        m.song ("Close", "Farther Out", { set (echo, { { "mix", 30 }, { "sustain", 4 } }), set (plate, { { "mix", 20 } }) },
                "Octave Above", { set (lead, { { "osc3_range", 4 }, { "osc3_wave", 2 }, { "osc3_level", 60 }, { "cutoff", 1700 }, { "emphasis", 48 } }), set (echo, { { "mix", 34 } }) });
        m.macro (1, lead, "cutoff", 200, 5000); m.macro (2, lead, "glide", 5, 600); m.macro (3, echo, "mix", 0, 50);
        all.push_back (m.done());
    }
    // Two filters and four cords.
    {
        Make m (reg, kKeys, "Two Filters Screaming", "A loud, rude solo; bent and repeated notes", 126, { -2.7f, 0.7f, -1 });
        m.tags ("lead solo scream aggressive dirty distorted filter analog analogue mono synth oil can echo spring noise rock keys 리드 솔로 비명 거친 더러운 필터 아날로그 스프링 신스 건반");
        const auto lead = play (m, "synth.patch-panel", 0.3f, { { "filter", 0 }, { "vco1_wave", 1 }, { "vco2_wave", 0 }, { "vco2_pitch", 0.12f }, { "vco1_level", 90 }, { "vco2_level", 80 }, { "lp_cutoff", 1000 }, { "lp_peak", 84 }, { "lp_eg", 48 }, { "hp_cutoff", 330 }, { "hp_peak", 76 }, { "eg2_decay", 900 }, { "eg2_sustain", 45 }, { "portamento", 45 } });
        const auto echo = m.add (0, 3, "delay.oilcan", { { "time", 190 }, { "persist", 32 }, { "mix", 14 }, { "wobble", 40 } });
        const auto spring = m.add (0, 5, "reverb.combo-spring", { { "time", 2.2f }, { "level", 16 }, { "lowcut", 250 } });
        m.song ("Bite", "Scream", { set (lead, { { "lp_peak", 94 }, { "hp_peak", 86 }, { "lp_eg", 58 } }) },
                "Octaves", { set (lead, { { "vco2_scale", 3 }, { "vco2_level", 65 }, { "hp_cutoff", 480 }, { "eg2_sustain", 70 } }), set (echo, { { "mix", 17 } }), set (spring, { { "level", 18 } }) });
        m.macro (1, lead, "lp_cutoff", 200, 6000); m.macro (2, lead, "hp_cutoff", 50, 1500); m.macro (3, echo, "mix", 0, 40);
        all.push_back (m.done());
    }
    // The generator throws at 7 Hz: sixteenths at 105. Turn both together.
    {
        Make m (reg, kKeys, "Dice at the Filter", "Hold a low key: every step a new color", 105, { -0.5f, 0.2f, 0.4f });
        m.tags ("hold one key random sample and hold steps rhythm sequence electronic filter analog analogue synth keys 랜덤 샘플 앤 홀드 스텝 리듬 필터 한 건반 전자음 신스");
        const auto dice = play (m, "synth.patch-panel", -1.7f, { { "filter", 0 }, { "vco1_wave", 1 }, { "vco1_scale", 1 }, { "vco2_level", 45 }, { "lp_cutoff", 650 }, { "lp_peak", 78 }, { "lp_eg", 0 }, { "lp_mg", 58 }, { "mg_rate", 7 }, { "eg2_sustain", 100 }, { "cord1_from", 8 }, { "cord1_to", 0 } });
        const auto echo = m.add (0, 3, "delay.clear", { { "note", k8D }, { "feedback", 45 }, { "mix", 20 }, { "lowcut", 300 }, { "width", 100 } });
        const auto room = m.add (0, 5, "reverb.deep-room", { { "mode", 1 }, { "decay", 0.9f }, { "mix", 12 }, { "lowcut", 200 } });
        m.song ("Sixteenths", "Eighths, Wider", { set (dice, { { "mg_rate", 3.5f }, { "lp_mg", 72 }, { "lp_peak", 84 } }), set (echo, { { "mix", 26 } }) },
                "Nervous", { set (dice, { { "mg_rate", 14 }, { "lp_cutoff", 950 }, { "vco2_scale", 2 } }), set (room, { { "mix", 18 } }) });
        m.macro (1, dice, "lp_mg", 0, 90); m.macro (2, dice, "lp_cutoff", 150, 4000); m.macro (3, echo, "mix", 0, 45);
        all.push_back (m.done());
    }
}

// --- many voices, analogue --------------------------------------------------------
void polyphonic (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, kKeys, "Horn Stabs, Short Room", "Short full chords on and off the beat", 112, { 3.1f, 1.2f, 3.3f });
        m.tags ("stabs brass horns chords short funk pop soul polyphonic analog analogue synth room keys 브라스 스탭 코드 짧은 펑크 팝 폴리 아날로그 룸 신스 건반");
        const auto horns = play (m, "synth.five-voice", -1.3f, { { "cutoff", 420 }, { "resonance", 1.5f }, { "env-amount", 5.2f }, { "filter-keys", 1 }, { "revision", 1 }, { "fine-b", 7 }, { "mix-a", 8 }, { "mix-b", 8 }, { "filter-attack", 0.05f }, { "filter-decay", 0.7f }, { "filter-sustain", 4.5f }, { "filter-release", 0.25f }, { "amp-attack", 0.015f }, { "amp-decay", 1 }, { "amp-sustain", 8.5f }, { "amp-release", 0.2f }, { "velocity", 3 }, { "spread", 35 } });
        m.add (0, 1, "dynamics.bus-vca", { { "threshold", -4 }, { "ratio", 1 }, { "makeup", 2 } });
        const auto chorus = m.spare (0, 2, "modulation.voices-chorus", { { "mix", 35 }, { "depth", 35 }, { "voices", 2 }, { "lowcut", 200 } });
        const auto room = m.add (0, 5, "reverb.warm-room", { { "time", 0.7f }, { "level", 20 }, { "size", 1 }, { "lowcut", 200 } });
        m.song ("Stabs", "Whole Section", { on (chorus), set (horns, { { "cutoff", 620 }, { "fine-b", 12 }, { "voices", 1 } }) },
                "Swells", { set (horns, { { "filter-attack", 0.35f }, { "amp-attack", 0.12f }, { "filter-sustain", 6 }, { "amp-release", 0.45f } }), set (room, { { "time", 1.3f }, { "level", 26 } }) });
        m.macro (1, horns, "cutoff", 120, 3000); m.macro (2, horns, "filter-attack", 0.001f, 0.8f); m.macro (3, room, "level", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Torn Metal Lead", "One line on all voices; let long notes tear", 118, { 5.1f, 1.2f, 4.7f });
        m.tags ("lead solo sync hard bright cutting unison overdrive slapback rock synth analog analogue keys 리드 솔로 싱크 밝은 날카로운 유니즌 오버드라이브 락 신스 건반");
        const auto lead = play (m, "synth.five-voice", 3, { { "cutoff", 3500 }, { "resonance", 1 }, { "env-amount", 2 }, { "filter-keys", 2 }, { "poly-env", 5.5f }, { "poly-freq-a", 1 }, { "lfo-rate", 5.5f }, { "wheel-to", 0 }, { "sync", 1 }, { "freq-a", 7 }, { "mix-a", 9 }, { "mix-b", 3 }, { "glide", 0.06f }, { "voices", 2 }, { "filter-attack", 0.004f }, { "filter-decay", 0.9f }, { "filter-sustain", 2 }, { "filter-release", 0.3f }, { "amp-attack", 0.003f }, { "amp-decay", 0.6f }, { "amp-sustain", 8.5f }, { "amp-release", 0.18f }, { "velocity", 3 }, { "spread", 25 } });
        const auto dirt = m.add (0, 1, "drive.birch", { { "gain", 2.5f }, { "bass", 6 }, { "treble", 4.5f }, { "level", 5 } });
        const auto slap = m.add (0, 3, "delay.nightbucket", { { "time", 120 }, { "regen", 12 }, { "mix", 22 } });
        m.song ("Tear", "Slow Tear", { set (lead, { { "filter-decay", 2.4f }, { "poly-env", 7 } }), set (slap, { { "time", 380 }, { "regen", 35 }, { "mix", 24 } }) },
                "Highest", { set (lead, { { "freq-a", 14 }, { "poly-env", 7.5f }, { "cutoff", 5000 } }), set (dirt, { { "gain", 5 }, { "level", 4 } }) });
        m.macro (1, lead, "poly-env", 0, 10); m.macro (2, dirt, "gain", 0, 8); m.macro (3, slap, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Strings Behind the Song", "Hold wide chords; stays out of the singing", 76, { 0.9f, 0.2f, -3.8f });
        m.tags ("pad strings chords chorus soft warm background ballad worship tape hall analog analogue synth keys 패드 스트링 코러스 부드러운 배경 발라드 찬양 테이프 홀 아날로그 신스 건반");
        const auto pad = play (m, "synth.dco-six", 3.9f, { { "frequency", 1300 }, { "resonance", 1 }, { "envelope", 2 }, { "follow", 60 }, { "lfo-rate", 0.7f }, { "pwm", 6 }, { "pulse", 1 }, { "saw", 1 }, { "sub", 1.5f }, { "high-pass", 2 }, { "attack", 0.35f }, { "decay", 2 }, { "sustain", 8 }, { "release", 1.1f }, { "chorus", 1 }, { "velocity", 3 } });
        m.add (0, 1, "texture.twin-decks", { { "saturation", 30 }, { "blend", 0 }, { "wobble", 25 } });
        const auto tone = m.add (0, 2, "filter.eq-param3", { { "midGain", -3 }, { "midFreq", 1400 }, { "lowCut", 120 } });
        const auto hall = m.add (0, 5, "reverb.mellow-hall", { { "time", 2.8f }, { "level", 20 }, { "lowcut", 250 } });
        m.song ("Behind", "Wide Open", { set (pad, { { "frequency", 2400 }, { "chorus", 2 } }), set (hall, { { "level", 26 } }) },
                "On Its Own", { set (pad, { { "frequency", 1900 }, { "sub", 5 }, { "high-pass", 1 }, { "resonance", 2 } }), set (tone, { { "midGain", 1 }, { "lowCut", 30 } }), set (hall, { { "time", 4 }, { "level", 26 } }) });
        m.macro (1, pad, "frequency", 300, 8000); m.macro (2, pad, "attack", 0.01f, 2); m.macro (3, hall, "level", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Chord Into the Echo", "One short chord a bar, then let it repeat", 76, { 5.2f, 1, -0.2f });
        m.tags ("stabs dub reggae techno chord echo tape delay spring reverb analog analogue synth keys 덥 레게 테크노 코드 에코 테이프 딜레이 스프링 리버브 신스 건반");
        const auto stab = play (m, "synth.dco-six", 6.4f, { { "frequency", 480 }, { "resonance", 5 }, { "envelope", 4 }, { "follow", 40 }, { "pulse", 1 }, { "saw", 1 }, { "pwm", 4 }, { "pwm-by", 1 }, { "sub", 2 }, { "high-pass", 2 }, { "attack", 0.002f }, { "decay", 0.5f }, { "sustain", 0 }, { "release", 0.45f }, { "chorus", 2 }, { "velocity", 5 } });
        m.add (0, 1, "dynamics.lookahead-limiter", { { "threshold", -18 }, { "attack", 0.5f }, { "release", 80 }, { "level", 9 } });
        const auto echo = m.add (0, 3, "delay.orbit", { { "note", k8D }, { "heads", 0 }, { "intensity", 5 }, { "mix", 34 }, { "bass", 3 }, { "treble", 4 }, { "wow", 40 } });
        const auto spring = m.add (0, 5, "reverb.loose-coil", { { "wet", 1.5f }, { "length", 6 }, { "tone", 4 } });
        m.song ("Four Repeats", "Longer Trail", { set (echo, { { "intensity", 6 }, { "mix", 36 } }) },
                "Two Heads", { set (echo, { { "heads", 4 }, { "intensity", 2 }, { "mix", 14 } }), set (stab, { { "frequency", 800 }, { "decay", 0.6f } }), set (spring, { { "wet", 2.4f } }) });
        m.macro (1, stab, "frequency", 150, 4000); m.macro (2, echo, "intensity", 0, 7); m.macro (3, echo, "mix", 0, 60);
        all.push_back (m.done());
    }
}

// --- sines, tables and samples ------------------------------------------------------
void digital (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, kKeys, "Soft Tines, Slow Pan", "Chords and comping; dig in and it barks", 84, { -1.1f, 0.9f, 1.8f });
        m.tags ("chords electric piano ep tines comping ballad soul jazz neo soul tremolo pan plate chorus fm keys 일렉트릭 피아노 이피 코드 반주 발라드 소울 재즈 트레몰로 패닝 코러스 건반");
        const auto piano = play (m, "synth.six-op", -0.2f, { { "sound", 1 }, { "detune", 1 } });
        const auto chorus = m.spare (0, 1, "modulation.paired-chorus", { { "mode", 2 }, { "mix", 40 } });
        const auto pan = m.add (0, 2, "modulation.studio-tremolo", { { "mode", 1 }, { "note", k4 }, { "depth", 38 }, { "wave", 0 }, { "trigger", 0 } });
        const auto plate = m.add (0, 5, "reverb.studio-plate", { { "decay", 1.7f }, { "mix", 13 }, { "lowcut", 200 } });
        m.song ("Verse", "Chorus On", { on (chorus), set (pan, { { "depth", 20 } }), set (plate, { { "mix", 18 } }) },
                "Harder Touch", { set (piano, { { "modulation", 135 }, { "velocity", 130 } }), set (pan, { { "note", k8 }, { "depth", 45 } }) });
        m.macro (1, piano, "modulation", 60, 170); m.macro (2, pan, "depth", 0, 80); m.macro (3, plate, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Bells Far Apart", "Few high notes, each with time to ring", 70, { 3.5f, -0.4f, 3 });
        m.tags ("bells high sparse melody ringing glass music box winter hall ping pong delay fm synth keys 벨 종소리 오르골 높은 멜로디 겨울 홀 핑퐁 딜레이 신스 건반");
        const auto bells = play (m, "synth.six-op", 0.1f, { { "sound", 15 }, { "release", 1.8f }, { "op3-level", -4 } });
        const auto echo = m.add (0, 3, "delay.volley", { { "note", k4D }, { "feedback", 38 }, { "mix", 18 }, { "highcut", 5000 } });
        const auto hall = m.add (0, 5, "reverb.open-hall", { { "time", 4 }, { "level", 24 }, { "lowcut", 300 }, { "highdamp", 15 } });
        m.song ("Frost", "Tower", { set (bells, { { "sound", 3 }, { "op3-level", 0 }, { "release", 1.4f } }), set (hall, { { "time", 5.5f } }) },
                "Music Box", { set (bells, { { "sound", 20 }, { "op3-level", 0 }, { "release", 1 } }), set (echo, { { "note", k8D }, { "mix", 24 } }), set (hall, { { "time", 2 }, { "level", 18 } }) });
        m.macro (1, bells, "modulation", 30, 160); m.macro (2, echo, "mix", 0, 45); m.macro (3, hall, "level", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Steel-Edged Bass", "Tight eighths; hit harder for more bite", 110, { 3.3f, 1.8f, 0.1f });
        m.tags ("bass digital wavetable hard tight bright sequence chorus compressor new wave industrial synth keys 신스 베이스 디지털 웨이브테이블 단단한 밝은 코러스 컴프 뉴웨이브 건반");
        const auto bass = play (m, "synth.wave-scan", 5, { { "sound", 2 }, { "waves-osc", 3 }, { "env1-waves", 30 }, { "vel-waves", 14 }, { "scan", 0 }, { "cutoff", 420 }, { "emphasis", 4.5f }, { "env1-vcf", 3 }, { "vel-vcf", 1.5f }, { "sub-waves", 1 }, { "waves-sub", 62 }, { "detune", 1 }, { "decay1", 260 }, { "sustain1", 5 }, { "decay2", 500 }, { "sustain2", 55 }, { "release2", 90 }, { "width", 0 } });
        m.add (0, 1, "dynamics.clean-comp", { { "threshold", -20 }, { "ratio", 3 }, { "attack", 12 }, { "release", 120 }, { "level", 3 } });
        const auto chorus = m.add (0, 2, "modulation.compact-chorus", { { "rate", 3 }, { "depth", 4 }, { "blend", 25 }, { "lowcut", 350 } });
        m.song ("Tight", "More Steel", { set (bass, { { "env1-waves", 48 }, { "cutoff", 700 }, { "decay1", 420 } }) },
                "Octave on Top", { set (bass, { { "detune", 6 }, { "cutoff", 620 }, { "sustain2", 75 } }), set (chorus, { { "blend", 40 } }) });
        m.macro (1, bass, "cutoff", 100, 3000); m.macro (2, bass, "env1-waves", 0, 63); m.macro (3, chorus, "blend", 0, 60);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Walk Through Sixty Waves", "Hold a chord: it changes color step by step", 88, { -2.6f, -0.4f, 2.1f });
        m.tags ("chords pad wavetable digital evolving steps moving eighties 80s dual delay synth keys 코드 패드 웨이브테이블 디지털 변하는 움직이는 80년대 듀얼 딜레이 신스 건반");
        const auto wave = play (m, "synth.wave-scan", -0.5f, { { "sound", 1 }, { "waves-osc", 4 }, { "env1-waves", 44 }, { "scan", 0 }, { "cutoff", 2600 }, { "emphasis", 2.5f }, { "env1-vcf", 1.5f }, { "detune", 2 }, { "attack1", 2 }, { "decay1", 2600 }, { "sustain1", 15 }, { "sustain2", 80 }, { "release2", 500 } });
        const auto echo = m.add (0, 3, "delay.twin", { { "mode", 2 }, { "note_time", k8 }, { "note_time2", k8D }, { "feedback", 32 }, { "feedback2", 32 }, { "mix", 20 }, { "type1", 0 }, { "type2", 0 }, { "highcut", 5000 }, { "highcut2", 5000 }, { "lowcut", 250 } });
        const auto plate = m.add (0, 5, "reverb.bright-sheet", { { "time", 2 }, { "level", 16 }, { "lowcut", 250 } });
        m.song ("There and Back", "Half as Fast", { set (wave, { { "attack1", 1500 }, { "decay1", 5200 }, { "cutoff", 3400 } }), set (plate, { { "level", 22 } }) },
                "Without Steps", { set (wave, { { "scan", 1 }, { "data", 1 }, { "decay1", 3600 }, { "detune", 3 }, { "cutoff", 4200 } }), set (echo, { { "mix", 25 } }) });
        m.macro (1, wave, "waves-osc", 0, 63); m.macro (2, wave, "decay1", 200, 8000); m.macro (3, echo, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Choir Between Two Vowels", "Hold chords; the wheel moves it from ah to oo", 66, { -2.5f, 1.2f, 1.2f });
        m.tags ("pad choir voices vowels ah oo wheel chords church sanctuary additive slow ambient synth keys 패드 합창 콰이어 목소리 모음 교회 느린 앰비언트 신스 건반");
        const auto choir = play (m, "synth.partial-bank", -5, { { "sound", 2 }, { "ff-depth", 0 }, { "balance", 0 }, { "wheel", 1 }, { "touch", 1 }, { "vibrato", 7 }, { "vib-speed", 5 }, { "attack", 260 }, { "sustain", 100 }, { "release", 900 }, { "width", 60 } });
        const auto wide = m.add (0, 1, "modulation.three-line-chorus", { { "rate", 0.35f }, { "mix", 30 }, { "lfo", 0 } });
        const auto nave = m.add (0, 5, "reverb.era-rack", { { "mode", 8 }, { "decay", 3.8f }, { "mix", 20 }, { "predelay", 30 }, { "lowcut", 200 } });
        m.song ("Ah", "Oo", { set (choir, { { "morph", 100 } }), set (nave, { { "mix", 24 } }) },
                "Back and Forth", { set (choir, { { "morph", 50 }, { "morph-lfo", 80 } }), set (wide, { { "mix", 45 } }), set (nave, { { "decay", 5.5f }, { "mix", 24 } }) });
        m.macro (1, choir, "morph"); m.macro (2, choir, "attack", 10, 2500); m.macro (3, nave, "mix", 0, 55);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Overtones One by One", "Hold two or three keys and wait for the top", 60, { -3, -0.1f, -4.4f });
        m.tags ("pad cloud ambient drone overtones harmonics slow evolving space additive meditation synth keys 앰비언트 드론 배음 구름 공간 느린 명상 패드 신스 건반");
        const auto climb = play (m, "synth.partial-bank", 1, { { "sound", 11 }, { "ff-depth", 0 }, { "balance", 30 }, { "detune", 5 }, { "bright", 64 }, { "sustain", 100 }, { "release", 1200 }, { "width", 90 } });
        const auto phase = m.add (0, 1, "modulation.studio-phaser", { { "rate", 0.08f }, { "stages", 3 }, { "resonance", 15 }, { "mix", 30 }, { "separation", 90 } });
        const auto space = m.add (0, 5, "reverb.star-field", { { "mode", 2 }, { "mix", 40 }, { "feedback", 66 }, { "lowcut", 150 }, { "highcut", 8000 } });
        m.song ("Climb", "Fifths Above", { set (climb, { { "group", 4 }, { "balance", 45 } }), set (space, { { "mix", 46 } }) },
                "Thin Air", { set (climb, { { "sound", 13 }, { "attack", 700 }, { "release", 2400 }, { "bright", 70 } }), set (phase, { { "mix", 45 } }), set (space, { { "mix", 50 } }) });
        m.macro (1, climb, "bright", 8, 128); m.macro (2, climb, "part-time", 30, 400); m.macro (3, space, "mix", 0, 75);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Big Hit, Gated Room", "One full chord on the first beat of a bar", 100, { -5.7f, 1.8f, 3.1f });
        m.tags ("stabs hit orchestra orchestral sampler 8 bit eighties 80s gated reverb pop hip hop dance keys 오케스트라 히트 스탭 샘플러 8비트 80년대 게이트 리버브 힙합 댄스 건반");
        const auto hit = play (m, "synth.sample-keys", -2.7f, { { "sound", 2 }, { "rate", 15000 }, { "filter", 7000 }, { "loop", 1 }, { "damping", 350 }, { "keylevel", 40 } });
        const auto lows = m.add (0, 1, "filter.eq-param3", { { "lowGain", 3 }, { "lowFreq", 90 }, { "highGain", 1.5f }, { "highFreq", 4500 } });
        const auto gate = m.add (0, 5, "reverb.gated-burst", { { "decay", 0.35f }, { "mix", 24 }, { "lowfilter", -3 } });
        m.song ("Hit", "Heavier", { set (hit, { { "tune", -12 }, { "rate", 20000 }, { "filter", 9000 } }), set (lows, { { "lowGain", 0 } }), set (gate, { { "mix", 28 } }) },
                "Turned Round", { set (hit, { { "reverse", 1 }, { "end", 16 }, { "filter", 5000 }, { "damping", 200 } }), set (gate, { { "rise", 80 } }) });
        m.macro (1, hit, "rate", 4000, 32000); m.macro (2, hit, "filter", 500, 16000); m.macro (3, gate, "mix", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Bows in Eighths", "Repeat two notes evenly; soft keys come late", 132, { 3.9f, -1.1f, 0.3f });
        m.tags ("ostinato strings bows section repeated eighths rhythm film score tension sampler doubler chamber keys 현악 스트링 오스티나토 반복 8분음표 영화 음악 긴장 더블러 챔버 건반");
        const auto bows = play (m, "synth.sample-keys", -7.5f, { { "sound", 8 }, { "rate", 18000 }, { "filter", 6500 }, { "attack", 8 }, { "keyattack", 45 }, { "damping", 90 }, { "start", 3 } });
        const auto section = m.add (0, 1, "modulation.take-doubler", { { "voices", 1 }, { "slop", 35 }, { "wet", -9 }, { "width", 90 }, { "highcut", 8000 } });
        const auto room = m.add (0, 5, "reverb.deep-room", { { "mode", 3 }, { "decay", 1.6f }, { "mix", 16 }, { "lowcut", 150 } });
        m.song ("Quartet", "Full Section", { set (section, { { "voices", 3 }, { "wet", -4 } }), set (bows, { { "filter", 9000 } }), set (room, { { "mix", 20 } }) },
                "Low Desks", { set (bows, { { "tune", -12 }, { "filter", 8000 }, { "damping", 160 } }), set (section, { { "voices", 2 }, { "wet", -6 } }) });
        m.macro (1, bows, "filter", 1000, 14000); m.macro (2, bows, "damping", 30, 800); m.macro (3, room, "mix", 0, 45);
        all.push_back (m.done());
    }
    // Half sample, half synthesis.
    {
        Make m (reg, kKeys, "Felt Keys With Breath", "Slow chords and a top line, softly played", 72, { -5.5f, 0.7f, 2 });
        m.tags ("chords soft piano felt ballad breath intimate quiet film worship tape echo digital synth keys 부드러운 피아노 펠트 발라드 숨소리 조용한 찬양 테이프 에코 코드 신스 건반");
        const auto felt = play (m, "synth.attack-and-air", -5.4f, { { "sound", 2 }, { "velocity", 85 }, { "cutoff", -4 } });
        const auto echo = m.add (0, 3, "delay.ferric", { { "note", k4D }, { "feedback", 28 }, { "mix", 10 }, { "age", 45 }, { "spring", 0 } });
        const auto air = m.add (0, 5, "reverb.near-air", { { "mix", 14 }, { "lowcut", 200 } });
        m.song ("Verse", "More Air", { set (felt, { { "tone-balance", -12 }, { "release", 25 } }), set (echo, { { "mix", 14 } }) },
                "Hammers", { set (felt, { { "cutoff", 14 }, { "eq-high", 3 }, { "tone-balance", 10 } }), set (air, { { "mix", 20 } }) });
        m.macro (1, felt, "cutoff", -24, 30); m.macro (2, felt, "tone-balance", -40, 40); m.macro (3, echo, "mix", 0, 35);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Slap Left, Square Right", "Bass below middle C, melody from there up", 108, { -3.9f, 0.8f, 0.5f });
        m.tags ("split bass and lead two hands slap funk fusion pop eighties 80s digital dimension chorus synth keys 스플릿 양손 베이스 멜로디 슬랩 펑크 퓨전 80년대 디지털 코러스 신스 건반");
        const auto hands = play (m, "synth.attack-and-air", -0.8f, { { "sound", 9 }, { "key-mode", 2 }, { "lower-structure", 3 }, { "lower-attack", 16 }, { "tone-balance", 15 } });
        m.add (0, 1, "dynamics.fet-limiter", { { "input", 4 }, { "output", 6 }, { "attack", 3 }, { "release", 7 }, { "ratio", 0 } });
        const auto wide = m.add (0, 2, "modulation.still-water-chorus", { { "mix", 25 }, { "sw1", 1 } });
        const auto room = m.add (0, 5, "reverb.small-space", { { "wet", 1.5f }, { "decay", 0.7f }, { "locut", 5 } });
        m.song ("Both Hands", "Right Hand Up", { set (hands, { { "tone-balance", 28 }, { "eq-high", 2 } }), set (wide, { { "mix", 40 } }) },
                "Left Hand Up", { set (hands, { { "tone-balance", -8 }, { "eq-low", 2 } }), set (room, { { "wet", 1 } }) });
        m.macro (1, hands, "tone-balance", -50, 50); m.macro (2, wide, "mix", 0, 60); m.macro (3, room, "wet", 0, 5);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Weather Behind the Band", "Hold a low chord for four bars or more", 72, { -1.8f, 0.6f, 2.5f });
        m.tags ("pad strings wind wires slow swell vector evolving background post rock ambient phaser hall synth keys 패드 바람 스트링 스웰 변하는 배경 포스트록 앰비언트 페이저 홀 신스 건반");
        const auto pad = play (m, "synth.vector-path", -5.3f, { { "sound", 10 }, { "attack", 10 }, { "release", 15 }, { "space", 5 } });
        const auto sweep = m.add (0, 2, "modulation.amber-phaser", { { "speed", 0.8f }, { "mix", 28 }, { "spread", 90 } });
        const auto hall = m.add (0, 5, "reverb.swirl-hall", { { "time", 3.6f }, { "level", 24 }, { "moddepth", 40 }, { "lowcut", 200 } });
        m.song ("Far Off", "Closer", { set (pad, { { "cutoff", 9 }, { "exciter", 25 } }), set (hall, { { "level", 20 } }) },
                "Gusts", { set (pad, { { "path-time", 0.35f }, { "depth", 100 }, { "cutoff", 5 } }), set (sweep, { { "speed", 2.5f }, { "mix", 40 } }) });
        m.macro (1, pad, "cutoff", -30, 30); m.macro (2, pad, "path-time", 0.2f, 4); m.macro (3, hall, "level", 0, 50);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Groove From One Key", "Hold a key for the groove, add keys for more", 104, { 1.5f, 0.7f, 2 });
        m.tags ("hold one key percussion drums groove rhythm loop beat noises vector sequence bit crusher synth keys 한 건반 퍼커션 드럼 그루브 리듬 루프 비트 크러셔 신스");
        const auto groove = play (m, "synth.vector-path", -6.8f, { { "sound", 5 }, { "step-sync", 2 }, { "width", 80 }, { "space", -4 } });
        const auto crush = m.spare (0, 1, "drive.grid", { { "bits", 8 }, { "rate", 9000 }, { "mix", 70 } });
        m.add (0, 2, "dynamics.fet-limiter", { { "input", 5 }, { "output", 5.5f }, { "attack", 4 }, { "release", 8 }, { "ratio", 1 }, { "mix", 60 } });
        const auto echo = m.spare (0, 3, "delay.taps", { { "note", k2 }, { "feedback", 15 }, { "mix", 20 }, { "lowcut", 350 }, { "diffusion", 10 } });
        const auto room = m.add (0, 5, "reverb.off-mic", { { "time", 0.6f }, { "level", 18 }, { "lowcut", 200 } });
        m.song ("Plain Beat", "Busy", { on (echo), set (room, { { "level", 24 } }) },
                "Crushed", { on (crush), set (groove, { { "cutoff", 6 } }) });
        m.macro (1, groove, "cutoff", -36, 24); m.macro (2, groove, "step-fade", 0, 200); m.macro (3, room, "level", 0, 50);
        all.push_back (m.done());
    }
}

// --- wood, wires, breath and clouds -------------------------------------------------
void odd (const Registry& reg, std::vector<StarterRig>& all)
{
    {
        Make m (reg, kKeys, "Wooden Drops", "Fast patterns with both hands, no pedal", 96, { 3.4f, -5.1f, 5.9f });
        m.tags ("arpeggio plucked percussive wood marimba dry short pattern low pass gate modular spring west coast synth keys 아르페지오 나무 마림바 뜯는 짧은 패턴 모듈러 스프링 신스 건반");
        const auto wood = play (m, "synth.west-coast", 6, { { "timbre", 3 }, { "order", 4 }, { "index", 2 }, { "envindex", 3 }, { "modfreq", 366 }, { "modtrack", 1 }, { "envtimbre", 3 }, { "sustain", 0.002f }, { "decay", 0.09f }, { "envmode", 1 }, { "strength", 8 }, { "voices", 1 } });
        const auto spring = m.add (0, 5, "reverb.drip-tank", { { "dwell", 40 }, { "drip", 40 }, { "mix", 11 }, { "lowcut", 200 } });
        m.song ("Dry Wood", "Longer Drops", { set (wood, { { "memory", 3 }, { "decay", 0.3f }, { "timbre", 2 } }), set (spring, { { "mix", 14 } }) },
                "Metal Inside", { set (wood, { { "modtype", 2 }, { "index", 8 }, { "envindex", 0 }, { "modfreq", 717 }, { "memory", 2 } }) });
        m.macro (1, wood, "timbre", 0, 8); m.macro (2, wood, "decay", 0.01f, 1); m.macro (3, spring, "mix", 0, 35);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Rain From One Key", "Hold a key: drops fall around that note", 80, { -0.5f, 0.5f, -1.4f });
        m.tags ("hold high one key random generative drops rain self playing modular ambient multi tap delay synth keys 랜덤 빗방울 비 자동 연주 한 건반 모듈러 앰비언트 딜레이 신스");
        const auto rain = play (m, "synth.west-coast", 6.6f, { { "timbre", 2 }, { "index", 1.5f }, { "envindex", 2 }, { "modfreq", 784 }, { "sustain", 0.002f }, { "decay", 0.12f }, { "envmode", 1 }, { "memory", 1.8f }, { "trigger", 1 }, { "period", 0.19f }, { "periodrandom", 45 }, { "pitchrandom", 14 }, { "pitchsteps", 2 }, { "timbrerandom", 5 } });
        const auto echo = m.add (0, 3, "delay.taps", { { "note", k1 }, { "count", 1 }, { "feedback", 25 }, { "mix", 17 }, { "diffusion", 30 }, { "highcut", 6000 } });
        const auto hall = m.add (0, 5, "reverb.motion-hall", { { "decay", 2.6f }, { "mix", 15 }, { "lowcut", 200 } });
        m.song ("Drops", "Drizzle", { set (rain, { { "period", 0.42f }, { "memory", 3 }, { "decay", 0.3f } }), set (hall, { { "mix", 20 } }) },
                "Downpour", { set (rain, { { "period", 0.085f }, { "periodrandom", 60 }, { "timbrerandom", 9 }, { "pitchrandom", 19 } }), set (echo, { { "mix", 12 } }) });
        m.macro (1, rain, "period", 0.6f, 0.06f); m.macro (2, rain, "pitchrandom", 0, 24); m.macro (3, echo, "mix", 0, 45);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Chord Left in the Air", "Touch a chord, let go, listen to it hang", 60, { -2.2f, 1.3f, -1.7f });
        m.tags ("pad cloud drone ambient noise experimental eight voices slow long tail dark space synth keys 드론 앰비언트 노이즈 실험적 구름 긴 잔향 어두운 공간 패드 신스 건반");
        const auto eight = play (m, "synth.eight-drones", -4.8f, { { "mod12", 2 }, { "mod34", 1.5f }, { "mod56", 1.5f }, { "mod78", 1 }, { "time1", 610 }, { "time2", 870 }, { "delaymod", 0.6f }, { "feedback", 3 }, { "delaymix", 3 }, { "drivemix", 0.5f } });
        const auto space = m.add (0, 5, "reverb.event-horizon", { { "gravity", 38 }, { "size", 75 }, { "feedback", 20 }, { "mix", 42 }, { "low", -5 } });
        m.song ("Glow", "Each Bends the Next", { set (eight, { { "mod12", 4 }, { "mod34", 4.5f }, { "mod56", 4 }, { "mod78", 5 } }), set (space, { { "mix", 36 } }) },
                "Rough Sky", { set (eight, { { "drive", 5 }, { "drivemix", 5 }, { "sharp12", 5 }, { "sharp34", 4 } }), set (space, { { "mix", 48 } }) });
        m.macro (1, eight, "mod34", 0, 8); m.macro (2, eight, "drivemix", 0, 8); m.macro (3, space, "mix", 0, 75);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Organ With Eight Wobbles", "Held chords, up to eight keys at a time", 100, { -3.1f, 1.4f, -1.1f });
        m.tags ("chords organ combo sixties 60s psychedelic garage rotary rotor speaker vibrato rock held keys 오르간 코드 60년대 사이키델릭 개러지 로터리 회전 스피커 비브라토 락 건반");
        const auto organ = play (m, "synth.eight-drones", -5.8f, { { "keys", 2 }, { "source12", 1 }, { "source34", 1 }, { "source56", 1 }, { "source78", 1 }, { "sharp12", 4 }, { "sharp34", 4 }, { "sharp56", 4 }, { "sharp78", 4 }, { "fast", 3 }, { "vibrato", 1 }, { "time1", 23 }, { "time2", 31 }, { "delaymod", 0.8f }, { "feedback", 1 }, { "delaymix", 2.5f }, { "drivemix", 1 } });
        const auto rotor = m.add (0, 2, "modulation.rotary-free", { { "speed", 0 }, { "drive", 10 }, { "direct", 30 } });
        const auto room = m.add (0, 5, "reverb.twin-loop", { { "decay", 1.4f }, { "mix", 12 }, { "lowcut", 200 } });
        m.song ("Rotor Slow", "Rotor Fast", { set (rotor, { { "speed", 1 }, { "direct", 15 } }) },
                "Rough", { set (rotor, { { "speed", 1 }, { "drive", 35 } }), set (organ, { { "drive", 5 }, { "drivemix", 4.5f }, { "sharp12", 6 }, { "sharp34", 6 } }), set (room, { { "mix", 16 } }) });
        m.macro (1, rotor, "speed", 0, 1); m.macro (2, organ, "drivemix", 0, 8); m.macro (3, room, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Glass Cloud Overhead", "Hold open chords and change them rarely", 60, { -3.5f, 1, 2.2f });
        m.tags ("pad cloud granular grains glass choir shimmer ambient octave space film synth keys 그래뉼러 입자 유리 구름 시머 앰비언트 옥타브 공간 영화 패드 신스 건반");
        const auto cloud = play (m, "synth.cloud-keys", -9, { { "sound", 0 }, { "size", 420 }, { "density", 18 }, { "spray", 110 }, { "scan", 9 }, { "panspray", 85 }, { "attack", 350 }, { "release", 2400 }, { "lowpass", 9000 } });
        const auto sky = m.add (0, 5, "reverb.octave-sky", { { "mix", 34 }, { "feedback", 62 }, { "lowcut", 250 }, { "highcut", 6500 } });
        m.song ("Drifting", "Stopped", { set (cloud, { { "freeze", 1 }, { "position", 45 }, { "size", 700 } }), set (sky, { { "mix", 40 } }) },
                "In Pieces", { set (cloud, { { "size", 80 }, { "density", 34 }, { "spray", 900 }, { "clock", 1 }, { "tilt", -60 } }), set (sky, { { "mix", 40 } }) });
        m.macro (1, cloud, "position", 0, 100); m.macro (2, cloud, "size", 30, 1500); m.macro (3, sky, "mix", 0, 70);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Crackle in Tune", "Short riffs: paper noise at the key's pitch", 116, { 3.8f, 0.5f, 7.3f });
        m.tags ("arpeggio plucked granular dust noise crackle glitch electronic riff euclidean pattern delay synth keys 아르페지오 그래뉼러 먼지 노이즈 글리치 전자음 리프 유클리드 딜레이 신스 건반");
        const auto dust = play (m, "synth.cloud-keys", -3.6f, { { "sound", 10 }, { "clock", 2 }, { "size", 24 }, { "spray", 0 }, { "scan", 0 }, { "position", 8 }, { "attack", 1 }, { "decay", 0.6f }, { "sustain", 0 }, { "release", 250 }, { "lowpass", 6000 }, { "panspray", 20 } });
        const auto echo = m.add (0, 3, "delay.euclid", { { "note", k16 }, { "steps", 8 }, { "fill", 3 }, { "feedback", 25 }, { "mix", 17 }, { "lowcut", 300 } });
        const auto room = m.add (0, 5, "reverb.quick-sheet", { { "wet", 1.4f }, { "decay", 1.2f }, { "locut", 4 } });
        m.song ("Dry Riff", "Busy Echo", { set (echo, { { "fill", 5 }, { "mix", 22 }, { "feedback", 35 } }) },
                "Rusty", { set (dust, { { "sound", 6 }, { "position", 20 }, { "decay", 1.1f }, { "lowpass", 9000 } }), set (room, { { "wet", 2.2f } }) });
        m.macro (1, dust, "position", 0, 100); m.macro (2, dust, "decay", 0.05f, 3); m.macro (3, echo, "mix", 0, 45);
        all.push_back (m.done());
    }
    // A reed and a bow. They answer to pressure and to a breath controller.
    {
        Make m (reg, kKeys, "Reed Solo, Small Plate", "One melody; bind notes, press to blow harder", 88, { -1, 0.3f, 2.5f });
        m.tags ("lead solo reed clarinet saxophone sax woodwind wind breath expressive jazz ballad plate keys 리드 솔로 클라리넷 색소폰 목관 관악기 숨 브레스 재즈 발라드 플레이트 건반");
        const auto reed = play (m, "synth.breath-and-bore", -3, { { "sound", 0 }, { "glide", 40 }, { "vibrato", 10 }, { "noise", 10 } });
        const auto echo = m.add (0, 3, "delay.amber", { { "note", k4T }, { "feedback", 25 }, { "mix", 12 }, { "highcut", 2500 } });
        const auto plate = m.add (0, 5, "reverb.sheet-metal", { { "mode", 9 }, { "decay", 1.6f }, { "mix", 14 }, { "lowcut", 200 } });
        m.song ("Clear", "Wide and Loud", { set (reed, { { "sound", 1 }, { "pressure", 15 }, { "vibrato", 14 } }), set (echo, { { "mix", 16 } }) },
                "Growling", { set (reed, { { "sound", 1 }, { "pressure", 25 }, { "growl", 45 }, { "scream", 20 } }), set (plate, { { "mix", 10 } }) });
        m.macro (1, reed, "pressure", -60, 80); m.macro (2, reed, "growl", 0, 80); m.macro (3, plate, "mix", 0, 40);
        all.push_back (m.done());
    }
    {
        Make m (reg, kKeys, "Low Bow, Long Notes", "Slow lines below middle C, notes overlapped", 60, { -4.3f, -3.1f, 5.1f });
        m.tags ("slow cello bowed low strings solo melody dark film chamber stairwell expressive keys 첼로 활 저음 현악 솔로 멜로디 느린 어두운 영화 챔버 계단 건반");
        const auto bow = play (m, "synth.breath-and-bore", 0, { { "sound", 9 }, { "glide", 90 }, { "vibrato", 12 }, { "vibratorate", 4.6f }, { "attack", 80 } });
        const auto low = m.add (0, 1, "filter.eq-bass4", { { "low", 1 }, { "lowMid", -2 }, { "lowMidFreq", 0 }, { "high", -2 } });
        const auto stairs = m.add (0, 5, "reverb.stairwell", { { "decay", 2.2f }, { "mix", 16 }, { "lowcut", 150 }, { "highcut", 6000 } });
        m.song ("One Bow", "Two Bows", { set (bow, { { "voices", 2 }, { "pressure", 10 } }), set (stairs, { { "mix", 20 } }) },
                "Wind on a Wire", { set (bow, { { "sound", 15 }, { "vibrato", 6 } }), set (low, { { "high", 1 } }), set (stairs, { { "decay", 3.2f }, { "mix", 22 } }) });
        m.macro (1, bow, "pressure", -60, 80); m.macro (2, bow, "place", -100, 100); m.macro (3, stairs, "mix", 0, 45);
        all.push_back (m.done());
    }
}
} // namespace

void keysRigs (const mr::Registry& registry, std::vector<StarterRig>& all)
{
    oneVoice (registry, all);
    polyphonic (registry, all);
    digital (registry, all);
    odd (registry, all);
}
