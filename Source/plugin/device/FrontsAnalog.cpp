// Where everything stands on the panels of the first five: JUNO-106, Minimoog Model D, TB-303, MS-20 and Prophet-5.
//
// All five from photographs of the front (Wikimedia Commons: Roland-Juno-106.jpg, Minimoog_panel.jpg, Roland_TB-303_Panel.jpg, Korg_MS-20.jpg,
// Sequential_Prophet_10_Rev_4.png - the new edition, whose panel repeats the first one and adds a few buttons). Taken from them: the order,
// the grouping, the kind of every control, its place and the printed words. Where a word did not fit it is the shorter one.
#include "FrontSpots.h"

using namespace juce;

namespace device
{
using enum Look;
namespace
{
constexpr uint32 kCream = 0xffdcd6bd, kOrange = 0xffe79a3c, kBlue = 0xff3f86c4, kRocker = 0xffd8302a, kWood = 0xff7c4a29;
void fill (const Front& f, Graphics& g, uint32 c, float x, float y, float w, float h) { g.setColour (Colour (c)); g.fillRect (f.on (x, y, w, h)); }

// JUNO-106: dark grey, a red stripe over the row of sliders between a pale one at the left and a blue one at the right, and the three thin ones below it. All sliders and square buttons; the
// assign buttons below the row at the left, portamento and bender at the far left, where they stand beside the keys. Left out: the patch memory (that is what the presets are), volume,
// key transpose, tape. I and II together is a chorus of the sister models.
Sheet juno()
{
    Sheet t; t.ground = 0xff3b3e45; t.cap = 0xff17181a; t.mark = 0xffe9ebec; t.key = kCream; t.names = Where::above; t.ruled = true; t.capitals = true; t.letters = 11.5f; t.scale = "0|2|4|6|8|10"; t.line = 0xb3e8e6da; t.caps = Cap::plain; constexpr uint32 red = 0xffb0242b, blue = 0xff3f83c6, pale = 0xffdedac8; const auto out = Band::bare;
    t.simple = { "pulse", "saw", "chorus", "sub", "frequency", "resonance", "envelope", "attack", "release", "level" };
    t.look = [=] (const Front& f, Graphics& g) { for (const float y : { 0.0f, 142.0f }) { const float h = y == 0.0f ? 19.0f : 3.0f; fill (f, g, pale, 0, y, 150, h); fill (f, g, red, 150, y, 1000, h); fill (f, g, blue, 1150, y, 218, h); } for (const float x : { 150.0f, 1150.0f }) fill (f, g, 0xffe8e6da, x - 0.7f, 19, 1.4f, 281); };
    t.sections = { { "LFO", 150, 0, 82, 140, Band::bar, red }, { "DCO", 232, 0, 350, 140, Band::bar, red }, { "HPF", 582, 0, 50, 140, Band::bar, red }, { "VCF", 632, 0, 200, 140, Band::bar, red }, { "VCA", 832, 0, 72, 140, Band::bar, red }, { "ENV", 904, 0, 132, 140, Band::bar, red }, { "Chorus", 1036, 0, 114, 140, Band::bar, red }, { "", 0, 148, 150, 152, out }, { "", 152, 148, 200, 152, out }, { "Added", 560, 160, 582, 132, Band::added } };
    t.all = { { "lfo-rate", slider, 174, 90, 72, "Rate" }, { "lfo-delay", slider, 210, 90, 72, "Delay" }, { "range", keys, 279, 92, 20, "Range", "16|8|4", 29 }, { "dco-lfo", slider, 350, 90, 72, "LFO" }, { "pwm", slider, 382, 90, 72, "PWM" }, { "pwm-by", slide, 414, 92, 28, nullptr, "LFO|Man" }, { "pulse", lamp, 450, 92, 20, "~pls", nullptr, 25 }, { "saw", lamp, 480, 92, 20, "~saw", nullptr, 25 }, { "sub", slider, 520, 90, 72, "Sub" }, { "noise", slider, 556, 90, 72, "Noise" },
        { "high-pass", slider, 600, 90, 72, "Freq", "0|1|2|3" }, { "frequency", slider, 659, 90, 72, "Freq" }, { "resonance", slider, 688, 90, 72, "Res" }, { "polarity", slide, 716, 92, 28, nullptr, "~env|~inv" }, { "envelope", slider, 746, 90, 72, "Env" }, { "filter-lfo", slider, 777, 90, 72, "LFO" }, { "follow", slider, 811, 90, 72, "Kybd" }, { "amplifier", slide, 853, 92, 28, nullptr, "Env|Gate" }, { "level", slider, 884, 90, 72, "Level" },
        { "attack", slider, 924, 90, 72, "A" }, { "decay", slider, 955, 90, 72, "D" }, { "sustain", slider, 986, 90, 72, "S" }, { "release", slider, 1017, 90, 72, "R" }, { "chorus", flags, 1093, 92, 20, nullptr, "Off|I|II#1|2|4|6", 32, kOrange },
        { "portamento", knob, 104, 206, 34, "Portamento" }, { "bender-filter", slider, 34, 222, 62, "VCF" }, { "assign", flags, 210, 228, 20, "Poly", "1|2#1|2|3", 32 },
        { "velocity", knob, 700, 230, 38, "Velocity", nullptr, 0, 0, Where::below }, { "chorus-noise", lamp, 850, 236, 20, "Chorus noise", nullptr, 32, kCream, Where::below } };
    t.rules = { { 382, 33, 480, 33 }, { 382, 33, 382, 37 }, { 414, 33, 414, 60 } , { 480, 33, 480, 40 }, { 746, 33, 716, 33 }, { 716, 33, 716, 58 } }; t.words = { { "Bender", 34, 282 }, { "JUNO-106", 1259, 86, true, -1, 32 } };
    t.more = [] (Front& f) { f.add (std::make_unique<Voices> (f, 6), { 960, 206, 120, 56 }); }; return t;
}

// Minimoog Model D: a black plate in a wooden case, white print, five fields between white lines with their names large at the foot. Knobs with a skirt, a nose and a turned metal top, red rockers for what
// moves something, blue ones for what lets a sound in. Its input for a sound from outside is where players put the machine's own output back in; that is what our Feedback does, so it has that knob.
// Left out: the main output and A-440 switches, the overload lamp, the phones.
Sheet minimoog()
{
    Sheet t; t.w = 2290; t.h = 490; t.plate = 1858; t.ground = 0xff171615; t.cap = 0xff111111; t.top = 0xffb9b9b6; t.caps = Cap::skirted; t.scale = "0|2|4|6|8|10"; t.capitals = true; t.letters = 11.5f; t.names = Where::above; t.line = 0xe6ffffff; const auto range = "Lo|32'|16'|8'|4'|2'", waves = "~tri|~fin|~saw|~sqr|~wide|~nar", third = "~tri|~fal|~saw|~sqr|~wide|~nar", times = "10|200|600|1|5|10", seven = "-7|-5|-3|-1|1|3|5|7";
    t.simple = { "osc1_wave", "osc2_wave", "osc3_wave", "cutoff", "emphasis", "contour", "f_decay", "a_decay", "a_sustain", "volume" };
    t.look = [] (const Front& f, Graphics& g) { Front::wood (g, f.on (0, 0, 24, 490), Colour (kWood), false); Front::wood (g, f.on (1834, 0, 24, 490), Colour (kWood), false); Front::wood (g, f.on (0, 0, 1858, 11), Colour (kWood), true); };
    t.sections = { { "Controllers", 26, 12, 274, 478, Band::foot }, { "Oscillator bank", 300, 12, 478, 478, Band::foot }, { "Mixer", 778, 12, 440, 478, Band::foot }, { "Modifiers", 1218, 12, 480, 478, Band::foot }, { "Output", 1698, 12, 134, 478, Band::foot }, { "Left hand", 1874, 4, 134, 482, Band::added }, { "Added", 2018, 4, 268, 482, Band::added } };
    t.all = { { "tune", knob, 96, 178, 60, "Tune", "-2|-1|0|1|2" }, { "osc_mod", rocker, 226, 178, 34, "Oscillator\nmodulation", nullptr, 0, kRocker }, { "glide", knob, 96, 332, 60, "Glide" }, { "mod_mix", knob, 226, 332, 60, "Mod. mix" },
        { "osc3_keys", upright, 340, 362, 32, "Osc. 3\ncontrol", nullptr, 0, kRocker }, { "osc1_range", rotary, 466, 106, 60, "Range", range }, { "osc2_range", rotary, 466, 232, 60, nullptr, range }, { "osc3_range", rotary, 466, 358, 60, nullptr, range }, { "osc2_freq", knob, 588, 236, 68, "Oscillator - 2", seven }, { "osc3_freq", knob, 588, 370, 68, "Oscillator - 3", seven },
        { "osc1_wave", rotary, 710, 106, 60, "Waveform", waves }, { "osc2_wave", rotary, 710, 232, 60, nullptr, waves }, { "osc3_wave", rotary, 710, 358, 60, nullptr, third },
        { "osc1_level", knob, 838, 106, 60, "Volume" }, { "osc2_level", knob, 838, 232, 60, nullptr }, { "osc3_level", knob, 838, 358, 60, nullptr }, { "feedback", knob, 1070, 168, 60, "Feedback" }, { "noise_level", knob, 1070, 312, 60, "Noise" }, { "noise", upright, 1172, 312, 32, nullptr, "White|Pink", 0, kBlue },
        { "filter_mod", rocker, 1270, 108, 32, "Filter\nmod.", nullptr, 0, kRocker }, { "track1", rocker, 1270, 208, 32, "Keyboard\ncontrol 1", nullptr, 0, kRocker }, { "track2", rocker, 1270, 280, 32, "2", nullptr, 0, kRocker },
        { "cutoff", knob, 1396, 104, 60, "Cutoff", "-4|-2|0|2|4" }, { "emphasis", knob, 1516, 104, 60, "Emphasis" }, { "contour", knob, 1636, 104, 60, "Contour" }, { "f_attack", knob, 1396, 228, 60, "Attack", times }, { "f_decay", knob, 1516, 228, 60, "Decay", "10||600|1|5|10" }, { "f_sustain", knob, 1636, 228, 60, "Sustain" }, { "a_attack", knob, 1396, 384, 60, "Attack", times }, { "a_decay", knob, 1516, 384, 60, "Decay", "10||600|1|5|10" }, { "a_sustain", knob, 1636, 384, 60, "Sustain" }, { "volume", knob, 1765, 104, 60, "Volume" },
        { "glide_on", rocker, 1941, 110, 32, "Glide", nullptr, 0, kBlue }, { "decay_on", rocker, 1941, 214, 32, "Decay", nullptr, 0, kBlue }, { "wheel", slider, 1941, 366, 150, "Mod. wheel", nullptr, 36, 0xff3a3b3d, Where::above },
        { "priority", slide, 2068, 150, 130, "Key", nullptr, 1 }, { "trigger", slide, 2068, 370, 90, "Trigger", nullptr, 1 }, { "touch", knob, 2212, 150, 60, "Touch" }, { "drift", knob, 2212, 370, 60, "Drift" } };
    t.words = { { "Oscillator - 1", 588, 58 }, { "Loudness contour", 1516, 293, true } }; t.rules = { { 1336, 277, 1698, 277 }, { 884, 106, 926, 106 }, { 884, 232, 926, 232 }, { 884, 358, 926, 358 }, { 988, 168, 1026, 168 }, { 988, 312, 1026, 312 } };
    t.more = [] (Front& f) { int i = 0; for (const char* p : { "osc1_level", "feedback", "osc2_level", "noise_level", "osc3_level" }) { const float y[] { 106, 168, 232, 312, 358 }; f.add (std::make_unique<LetIn> (f, p, kBlue), { 926, y[i] - 17, 62, 34 }); ++i; } }; return t;
}

// TB-303: silver with black print. The row of six above between two short lines, the large ones below, the keys at the foot in a frame. Its tempo is that of the app, so the large knob at the left
// says how long a step is; the pattern group is the choice of a pattern, the mode who plays: the keys, the pattern, or the pattern moved by the keys.
// The key row writes: a key is the note of the step whose lamp is lit, and the next step comes. The line of sixteen numbers over it is ours. Left out: tracks, tap, battery, the name of the maker.
Sheet tb303()
{
    Sheet t; t.plate = 812; t.ground = 0xffb7b9b6; t.text = 0xff161616; t.line = 0xcc1b1b1b; t.cap = 0xffa9acab; t.top = 0xffd4d6d5; t.mark = 0xff1a1a1a; t.caps = Cap::silver; t.names = Where::above; t.capitals = true; t.letters = 11.5f; const auto of16 = "1|.|.|4|.|.|.|8|.|.|.|12|.|.|.|16";
    t.simple = { "wave", "play", "pattern", "cutoff", "resonance", "envmod", "decay", "accent", "volume" };
    t.look = [] (const Front& f, Graphics& g) { fill (f, g, 0xffc6c8c5, 0, 0, 812, 70); fill (f, g, 0xff8e908d, 0, 69, 812, 1.6f); fill (f, g, 0xff8e908d, 0, 153, 812, 1.6f); g.setColour (Colour (0xff1b1b1b)); g.drawRect (f.on (5, 157, 802, 140), 1.4f); fill (f, g, 0xffc6c8c5, 6, 158, 800, 138); };
    t.sections = { { "", 0, 0, 812, 70, Band::bare }, { "", 0, 70, 812, 84, Band::bare }, { "", 6, 156, 800, 142, Band::bare }, { "Added: the pattern", 824, 0, 180, 300, Band::added }, { "Added: built in later", 1012, 0, 356, 300, Band::added } };
    t.all = { { "wave", slide, 74, 44, 30, "Waveform", "~saw|~sqr", 1 }, { "tuning", knob, 200, 44, 34, "Tuning" }, { "cutoff", knob, 288, 44, 34, "Cut off" }, { "resonance", knob, 376, 44, 34, "Resonance" }, { "envmod", knob, 464, 44, 34, "Env mod" }, { "decay", knob, 552, 44, 34, "Decay" }, { "accent", knob, 640, 44, 34, "Accent" },
        { "rate", rotary, 108, 127, 38, "Step", "1/4|1/8|.|1/16|.|1/32" }, { "pattern", rotary, 300, 127, 38, "Pattern", of16, 0, 0, Where::usual, -1, Cap::bar }, { "play", rotary, 470, 120, 40, "Mode", nullptr, 90, 0, Where::usual, -1, Cap::bar }, { "volume", knob, 734, 122, 38, "Volume" },
        { "root", field, 914, 58, 24, "Root", nullptr, 60 }, { "length", field, 914, 112, 24, "Last step", nullptr, 60 }, { "swing", knob, 868, 184, 32, "Swing" }, { "gate", knob, 958, 184, 32, "Gate" }, { "slide", knob, 868, 262, 32, "Slide" }, { "hard", knob, 958, 262, 32, "Accent at" },
        { "overdrive", knob, 1052, 66, 32, "Drive" }, { "shift", knob, 1124, 66, 32, "Shift" }, { "hires", knob, 1196, 66, 32, "Reso +" }, { "envreach", knob, 1268, 66, 32, "Env +" }, { "stretch", knob, 1332, 66, 32, "Stretch" }, { "accdecay", knob, 1052, 150, 32, "Acc. dec." }, { "accreach", knob, 1124, 150, 32, "Acc. +" }, { "attack", knob, 1196, 150, 32, "Attack" }, { "track", knob, 1268, 150, 32, "Track" }, { "touch", knob, 1332, 150, 32, "Touch" },
        { "sweep", field, 1110, 254, 24, "Accent sweep", nullptr, 100 }, { "bass", lamp, 1250, 258, 20, "Full bass", nullptr, 30, 0xffb5aca0 } };
    t.rules = { { 146, 6, 146, 64 }, { 690, 6, 690, 64 } }; t.words = { { "TB-303", 646, 112, true, -1, 20 } };
    t.more = [] (Front& f) { f.add (std::make_unique<StepKeys> (f), { 6, 158, 800, 138 }); }; return t;
}

// MS-20: black, everything in thin white lines, small black knobs with a fine edge and numbers around them; at the right the patch panel with every jack where it is. Left out: master tune, volume,
// low cut, CV adjust, threshold, the momentary switch and the jacks that would carry sound out, for which our instrument has nothing.
Sheet ms20()
{
    Sheet t; t.ground = 0xff141517; t.cap = 0xff1c1d20; t.line = 0xc8ffffff; t.caps = Cap::ribbed; t.capitals = true; t.letters = 11.5f; t.scale = "0|2|4|6|8|10"; const auto one = "~tri|~saw|~pls|~noi", two = "~saw|~sqr|~nar|~ring";
    t.simple = { "vco1_wave", "vco2_wave", "hp_cutoff", "hp_peak", "lp_cutoff", "lp_peak", "lp_eg", "eg2_attack", "eg2_decay", "eg2_release" };
    t.look = [] (const Front& f, Graphics& g) { fill (f, g, 0xff2c2e32, 0, 0, 1368, 1.5f); fill (f, g, 0xff2c2e32, 0, 298.5f, 1368, 1.5f); };
    t.sections = { { "VCO 1", 0, 0, 102, 224, Band::top }, { "VCO 2", 102, 0, 102, 224, Band::top }, { "", 0, 224, 204, 76, Band::bare }, { "VCO mixer", 204, 0, 100, 160, Band::top }, { "High-pass", 304, 0, 100, 160, Band::top }, { "Low-pass", 404, 0, 100, 160, Band::top }, { "Pitch mod.", 204, 160, 100, 140, Band::top }, { "Cutoff mod.", 304, 160, 100, 140, Band::top }, { "Cutoff mod.", 404, 160, 100, 140, Band::top },
        { "VCA", 504, 0, 204, 104, Band::top }, { "MG", 504, 104, 102, 196, Band::top }, { "EG 1", 606, 104, 102, 196, Band::top }, { "EG 2", 708, 0, 96, 300, Band::top }, { "Patch panel", 804, 0, 564, 300, Band::top }, { "Added", 1050, 246, 314, 51, Band::added } };
    t.all = { { "vco1_wave", rotary, 52, 55, 34, "Wave form", one }, { "vco1_width", knob, 52, 121, 24, "PW" }, { "vco1_scale", rotary, 52, 188, 34, "Scale", nullptr }, { "portamento", knob, 52, 258, 24, "Portamento" }, { "vco2_wave", rotary, 154, 55, 34, "Wave form", two }, { "vco2_pitch", knob, 154, 121, 24, "Pitch", "-5|-3|-1|1|3|5" }, { "vco2_scale", rotary, 154, 188, 34, "Scale", nullptr },
        { "vco1_level", knob, 254, 52, 26, "VCO 1" }, { "vco2_level", knob, 254, 121, 26, "VCO 2" }, { "hp_cutoff", knob, 354, 52, 34, "Cutoff" }, { "hp_peak", knob, 354, 121, 26, "Peak" }, { "lp_cutoff", knob, 454, 52, 34, "Cutoff" }, { "lp_peak", knob, 454, 121, 26, "Peak" },
        { "freq_mg", knob, 254, 203, 22, "MG / T.ext" }, { "freq_eg1", knob, 254, 261, 22, "EG 1 / ext" }, { "hp_mg", knob, 354, 203, 22, "MG / T.ext" }, { "hp_eg", knob, 354, 261, 22, "EG 2 / ext" }, { "lp_mg", knob, 454, 203, 22, "MG / T.ext" }, { "lp_eg", knob, 454, 261, 22, "EG 2 / ext" },
        { "mg_shape", knob, 555, 203, 22, "Wave form" }, { "mg_rate", knob, 555, 261, 22, "Frequency" }, { "eg1_delay", knob, 657, 145, 22, "Delay" }, { "eg1_attack", knob, 657, 203, 22, "Attack" }, { "eg1_release", knob, 657, 261, 22, "Release" }, { "eg2_hold", knob, 756, 37, 20, "Hold" }, { "eg2_attack", knob, 756, 93, 20, "Attack" }, { "eg2_decay", knob, 756, 149, 20, "Decay" }, { "eg2_sustain", knob, 756, 205, 20, "Sustain" }, { "eg2_release", knob, 756, 261, 20, "Release" },
        { "in_level", knob, 850, 262, 24, "Signal level" }, { "in_highcut", knob, 1000, 262, 24, "High cut" }, { "filter", rocker, 1306, 280, 19, "Filter", "Early|Late", 0, 0xff6d7278, Where::above } };
    t.rules = { { 0, 224, 204, 224 }, { 204, 160, 504, 160 }, { 504, 104, 708, 104 }, { 804, 200, 1368, 200 } }; t.words = { { "MS-20", 1322, 24, true, -1, 18 } };
    t.more = [] (Front& f) { f.add (std::make_unique<PatchBay> (f), { 806, 14, 560, 284 }); f.add (std::make_unique<AmpSign> (f), { 512, 22, 188, 78 }); }; return t;
}

// Prophet-5: black between wooden ends, three rows of fields in rounded white frames, black knobs with a fine edge, small black buttons with a red lamp in each. Left out: the programmer (that is what the presets are), master tune, A-440, volume, tune.
Sheet prophet()
{
    Sheet t; t.w = 1420; t.ground = 0xff161718; t.cap = 0xff1a1b1d; t.top = 0xff2b2d30; t.caps = Cap::ribbed; t.capitals = true; t.letters = 11.5f; t.scale = "0|2|4|6|8|10"; t.lampInside = true; t.key = 0xff2c2d30; t.line = 0xe6ffffff;
    t.simple = { "shape-a", "shape-b", "cutoff", "resonance", "env-amount", "filter-decay", "amp-attack", "amp-release", "mix-a", "mix-b" };
    t.look = [] (const Front& f, Graphics& g) { Front::wood (g, f.on (0, 0, 22, 300), Colour (kWood), false); Front::wood (g, f.on (1398, 0, 22, 300), Colour (kWood), false); };
    t.sections = { { "Poly-Mod", 27, 2, 304, 94, Band::frame }, { "LFO", 27, 102, 304, 94, Band::frame }, { "Wheel-Mod", 27, 202, 304, 94, Band::frame }, { "Oscillator A", 343, 2, 308, 94, Band::frame }, { "Oscillator B", 343, 102, 448, 94, Band::frame }, { "Mixer", 657, 2, 204, 94, Band::frame }, { "Filter", 867, 2, 288, 194, Band::frame }, { "Amplifier", 1167, 102, 226, 94, Band::frame }, { "Added", 867, 206, 526, 90, Band::added } };
    t.all = { { "poly-env", knob, 67, 46, 32, "Filt env" }, { "poly-osc-b", knob, 136, 46, 32, "Osc B" }, { "poly-freq-a", lamp, 195, 48, 28, "Freq A" }, { "poly-width-a", lamp, 245, 48, 28, "PW A" }, { "poly-filter", lamp, 295, 48, 28, "Filter" },
        { "lfo-amount", knob, 67, 146, 32, "Amount" }, { "lfo-rate", knob, 136, 146, 32, "Freq." }, { "lfo-shape", keys, 245, 154, 28, nullptr, "~saw|~tri|~sqr", 50 }, { "wheel-source", knob, 67, 246, 32, "LFO / noise" }, { "wheel-to", flags, 223, 254, 28, nullptr, "Freq A|Freq B|PW|Filter#3|1|2|4|8|11|15", 50 },
        { "freq-a", knob, 379, 46, 32, "Frequency" }, { "shape-a", flags, 467, 54, 28, nullptr, "~saw|~pls#1|2|3", 40 }, { "width-a", knob, 547, 46, 32, "Pulse width" }, { "sync", lamp, 621, 48, 28, "Sync" },
        { "freq-b", knob, 379, 146, 32, "Frequency" }, { "fine-b", knob, 446, 146, 32, "Fine" }, { "shape-b", flags, 540, 154, 28, nullptr, "~saw|~tri|~pls#1|2|4|3|5|6|7", 40 }, { "width-b", knob, 638, 146, 32, "Pulse width" }, { "low-b", lamp, 707, 148, 28, "Lo freq" }, { "keys-b", lamp, 759, 148, 28, "Keys" },
        { "mix-a", knob, 692, 46, 32, "Osc A" }, { "mix-b", knob, 759, 46, 32, "Osc B" }, { "mix-noise", knob, 826, 46, 32, "Noise" }, { "revision", slide, 885, 48, 34, "Rev", "1/2|3" }, { "cutoff", knob, 939, 46, 32, "Cutoff" }, { "resonance", knob, 1008, 46, 32, "Resonance" }, { "env-amount", knob, 1077, 46, 32, "Env amt" }, { "filter-keys", slide, 1121, 48, 44, "Keys", "Off|\xc2\xbd|1", 1 },
        { "filter-attack", knob, 903, 146, 32, "Attack" }, { "filter-decay", knob, 975, 146, 32, "Decay" }, { "filter-sustain", knob, 1047, 146, 32, "Sustain" }, { "filter-release", knob, 1119, 146, 32, "Release" }, { "amp-attack", knob, 1199, 146, 32, "Attack", "0||4|6||10" }, { "amp-decay", knob, 1253, 146, 32, "Decay", "0||4|6||10" }, { "amp-sustain", knob, 1307, 146, 32, "Sustain", "0||4|6||10" }, { "amp-release", knob, 1361, 146, 32, "Release", "0||4|6||10" },
        { "glide", knob, 379, 246, 32, "Glide rate" }, { "voices", keys, 509, 254, 28, nullptr, "Five|Eight|Unison", 54 }, { "velocity", flags, 1027, 262, 26, nullptr, "Loudness|Filter#0|1|2|3", 66 }, { "spread", knob, 1147, 248, 32, "Voice spread" } };
    t.words = { { "Prophet-5", 1296, 50, true, -1, 24 }, { "Velocity to", 933, 262 } };
    t.more = [] (Front& f) { f.add (std::make_unique<Voices> (f, 8), { 1227, 234, 156, 50 }); }; return t;
}
} // namespace

void analogSheets (std::map<String, Sheet>& all)
{
    all["synth.dco-six"] = juno(); all["synth.three-osc"] = minimoog(); all["synth.acid-line"] = tb303(); all["synth.patch-panel"] = ms20(); all["synth.five-voice"] = prophet();
}
} // namespace device
