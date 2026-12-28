// Written by scripts/amp-path-tables.js from research/specs/amp.json: change those, not this file.
#include "Path.h"

namespace mr::amp::path
{
namespace
{
// Lift And Shape
const Control kLiftAndShapeControls[] = {
    { "boost", "Boost", Unit::decibel, -20.0f, 20.0f, 0.0f },
    { "character", "Character", Unit::percent, 0.0f, 100.0f, 30.0f },
    { "bass", "Bass", Unit::decibel, -20.0f, 20.0f, 0.0f },
    { "mid", "Mid", Unit::decibel, -20.0f, 20.0f, 0.0f },
    { "midfreq", "Mid frequency", Unit::hertz, 250.0f, 2500.0f, 800.0f },
    { "treble", "Treble", Unit::decibel, -20.0f, 20.0f, 0.0f },
    { "level", "Level", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kLiftAndShapeParts[] = {
    gain ("Boost", turn (0, -20.0, 20.0)),
    peak ("Character, upper lift", at (3000.0), 0.6, turn (1, 0.0, 9.0)),
    highShelf ("Character, air", at (4600.0), 0.707, turn (1, 0.0, 4.0)),
    lowShelf ("Bass", at (162.0), 0.707, turn (2, -20.0, 20.0)),
    peak ("Mid", turn (4, 250.0, 2500.0), 0.7, turn (3, -20.0, 20.0)),
    highShelf ("Treble", at (2470.0), 0.707, turn (5, -20.0, 20.0)),
    clip ("Output stage", at (0.0), 8.0, 8.0, 0.95, 2.0),
};

// Valve DI
const Control kValveDIControls[] = {
    { "bass", "Bass", Unit::none, 0.0f, 10.0f, 0.0f },
    { "treble", "Treble", Unit::none, 0.0f, 10.0f, 0.0f },
    { "output", "Output level", Unit::none, 0.0f, 10.0f, 5.0f },
    { "lowcut", "Low cut", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "level", "Level", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kValveDIParts[] = {
    triode ("First triode", at (20.0), 60.0, 110.0, -1.4),
    lowShelf ("Bass boost", at (166.0), 0.6, turn (0, 0.0, 15.0)),
    highShelf ("Treble boost", at (2110.0), 0.6, turn (1, 0.0, 15.0)),
    gain ("Output level", pot (2, kSilent, 0.0)),
    triode ("Second triode as output driver", at (12.0), 75.0, 135.0, -1.8).flip(),
    gain ("", at (-20.0)),
    transformer ("Output transformer", 12.0, 35000.0, 0.021397),
    highpass ("Low cut", at (80.0), 2).when (3, 2),
};

// Rack Rigid
const Control kRackRigidControls[] = {
    { "gain", "Gain", Unit::none, 0.0f, 10.0f, 2.0f },
    { "bass", "Bass", Unit::none, 0.0f, 10.0f, 5.0f },
    { "lomid", "Lo mid", Unit::none, 0.0f, 10.0f, 5.0f },
    { "himid", "Hi mid", Unit::none, 0.0f, 10.0f, 5.0f },
    { "treble", "Treble", Unit::none, 0.0f, 10.0f, 5.0f },
    { "contour", "Contour", Unit::none, 0.0f, 10.0f, 0.0f },
    { "master", "Master", Unit::none, 0.0f, 10.0f, 4.0f },
    { "powerAmp", "Power Amp", Unit::onOff, 0.0f, 1.0f, 1.0f },
    { "hum", "Hum", Unit::none, 0.0f, 10.0f, 0.0f },
    { "level", "Level", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kRackRigidParts[] = {
    gain ("Volume", pot (0, -40.0, 30.0)),
    peak ("Contour", at (500.0), 0.6, turn (5, 0.0, -12.0)),
    lowShelf ("Bass", at (110.0), 0.7, turn (1, -10.0, 10.0, 0.5)),
    peak ("Low mid", at (250.0), 0.7, turn (2, -6.0, 10.0, 0.5)),
    peak ("High mid", at (1000.0), 0.7, turn (3, -6.0, 10.0, 0.5)),
    highShelf ("Treble", at (2190.0), 0.7, turn (4, -10.0, 10.0, 0.5)),
    clip ("Boost stage", at (15.0), 12.0, 12.0, 0.7, 2.0),
    gain ("Master", pot (6, kSilent, 0.0)),
    power ("Power amplifier", 32.0, 60.0, 4.0, 0.95, 2.0),
};

// Compact Four Band 500
const Control kCompactFourBand500Controls[] = {
    { "gain", "Gain", Unit::none, 0.0f, 10.0f, 5.0f },
    { "bass", "Low", Unit::decibel, -16.0f, 16.0f, 0.0f },
    { "lomid", "Mid low", Unit::decibel, -16.0f, 16.0f, 0.0f },
    { "himid", "Mid high", Unit::decibel, -16.0f, 16.0f, 0.0f },
    { "treble", "High", Unit::decibel, -16.0f, 16.0f, 0.0f },
    { "modern", "Modern filter (pre-shape)", Unit::none, 0.0f, 10.0f, 0.0f },
    { "vintage", "Vintage filter (speaker emulation)", Unit::none, 0.0f, 10.0f, 0.0f },
    { "master", "Master", Unit::none, 0.0f, 10.0f, 4.0f },
    { "powerAmp", "Power Amp", Unit::onOff, 0.0f, 1.0f, 1.0f },
    { "hum", "Hum", Unit::none, 0.0f, 10.0f, 0.0f },
    { "level", "Level", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kCompactFourBand500Parts[] = {
    gain ("Gain", pot (0, -60.0, 23.0)),
    peak ("Modern filter", at (380.0), 0.45, turn (5, 0.0, -18.0)),
    lowpass ("Vintage filter", octaves (6, 20000.0, 250.0), 1),
    peak ("Low", at (40.0), 0.6, turn (1, -16.0, 16.0)),
    peak ("Mid low", at (360.0), 0.8, turn (2, -16.0, 16.0)),
    peak ("Mid high", at (800.0), 0.8, turn (3, -16.0, 16.0)),
    peak ("High", at (10000.0), 0.6, turn (4, -16.0, 16.0)),
    clip ("Preamp", at (0.0), 13.5, 13.5, 0.95, 2.0),
    gain ("Master", pot (7, kSilent, 0.0)),
    power ("Power amplifier", 34.0, 66.0, 4.0, 0.95, 2.0),
};

// Definition 650
const Control kDefinition650Controls[] = {
    { "gain", "Gain", Unit::none, 0.0f, 10.0f, 5.0f },
    { "comp", "Comp / limit", Unit::none, 0.0f, 10.0f, 0.0f },
    { "bass", "Bass", Unit::decibel, -15.0f, 15.0f, 0.0f },
    { "middle", "Middle", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "midfreq", "Mid frequency", Unit::hertz, 50.0f, 3000.0f, 400.0f },
    { "treble", "Treble", Unit::decibel, -15.0f, 15.0f, 0.0f },
    { "character", "Character", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "mode", "Tube mode", Unit::choice, 0.0f, 1.0f, 1.0f, "Solid state|Tube" },
    { "boost", "Boost drive", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "bright", "Bright", Unit::decibel, 0.0f, 20.0f, 0.0f },
    { "drive", "Drive", Unit::decibel, 0.0f, 34.0f, 0.0f },
    { "volume", "Volume", Unit::none, 0.0f, 10.0f, 4.0f },
    { "powerAmp", "Power Amp", Unit::onOff, 0.0f, 1.0f, 1.0f },
    { "hum", "Hum", Unit::none, 0.0f, 10.0f, 0.0f },
    { "level", "Level", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kDefinition650Parts[] = {
    gain ("Gain", pot (0, -60.0, 26.0, Way::audio10)),
    lowShelf ("Character, low", at (132.0), 0.707, turn (6, 0.0, 6.0)),
    peak ("Character, middle", at (800.0), 0.5, turn (6, 0.0, -2.5)),
    highShelf ("Character, high", at (3460.0), 0.707, turn (6, 0.0, 3.0)),
    compressor ("Compressor / limiter", turn (1, 10.7918162, -25.2081838), 3.0, 10.0, 100.0, 24.0, 0.0, 0.0),
    lowShelf ("Bass", at (152.0), 0.9, turn (2, -15.0, 15.0)),
    peak ("Middle", turn (4, 50.0, 3000.0), 0.5, turn (3, -12.0, 12.0)).notch (-18.0, 10.0),
    peak ("Treble", at (6000.0), 0.5, turn (5, -15.0, 15.0)),
    highShelf ("Bright", at (4970.0), 0.707, turn (9, 0.0, 20.0)),
    split ("Drive", 350.0, 1),
    pour (1, turn (8, 0.0, 1.0)),
    gain ("Drive", turn (10, 0.0, 34.0)),
    triode ("Drive", at (0.0), 60.0, 110.0, -1.4, 10.0).when (7, 2),
    clip ("Drive", at (0.0), 8.0, 8.0, 0.6, 2.0).when (7, 1),
    pour (1),
    gain ("Volume", pot (11, kSilent, 0.0)),
    power ("Power amplifier", 34.0, 72.0, 4.0, 0.95, 2.0),
};

// Brick Tube 750
const Control kBrickTube750Controls[] = {
    { "gain", "Gain", Unit::none, 0.0f, 10.0f, 5.0f },
    { "bass", "Bass", Unit::none, 0.0f, 10.0f, 5.0f },
    { "passivemid", "Passive mid", Unit::none, 0.0f, 10.0f, 5.0f },
    { "treble", "Treble", Unit::none, 0.0f, 10.0f, 5.0f },
    { "activemid", "Active mid", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "activefreq", "Active mid frequency", Unit::hertz, 150.0f, 1500.0f, 450.0f },
    { "channel", "Channel", Unit::choice, 0.0f, 1.0f, 0.0f, "Clean|Overdrive" },
    { "overdrive", "Overdrive", Unit::none, 0.0f, 10.0f, 4.0f },
    { "volume", "Volume", Unit::none, 0.0f, 10.0f, 4.0f },
    { "powerAmp", "Power Amp", Unit::onOff, 0.0f, 1.0f, 1.0f },
    { "hum", "Hum", Unit::none, 0.0f, 10.0f, 0.0f },
    { "level", "Level", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kBrickTube750Parts[] = {
    triode ("First triode", at (33.0), 50.0, 130.0, -1.8),
    gain ("Gain", pot (0, -60.0, 0.0)),
    triode ("Overdrive cascade", pot (7, -12.0, 28.0), 60.0, 120.0, -1.5, 24.0).flip().direct().when (6, 2),
    triode ("Overdrive cascade", at (12.0), 50.0, 130.0, -1.8, 13.0).coupled (2.2e-8, 220000.0).when (6, 2),
    ladder ("Passive network", 3, 1, 2, 100000.0, 5e-10, 1e-7, 4.7e-8, 250000.0, 250000.0, 25000.0),
    peak ("Active mid", turn (5, 150.0, 1500.0), 0.8, turn (4, -12.0, 12.0)),
    gain ("Volume", pot (8, kSilent, 0.0)),
    power ("Power amplifier", 34.0, 80.0, 4.0, 0.8, 3.0),
};

// Folded Blue 360
constexpr double kFoldedBlue360Steps1[] = { 50.0, 150.0, 300.0, 600.0, 1500.0 };
const Control kFoldedBlue360Controls[] = {
    { "gain", "Gain", Unit::none, 0.0f, 10.0f, 5.0f },
    { "bass", "Bass", Unit::none, 0.0f, 10.0f, 7.0f },
    { "treble", "Treble", Unit::none, 0.0f, 10.0f, 5.0f },
    { "effect", "Middle effect", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "master", "Master", Unit::none, 0.0f, 10.0f, 4.0f },
    { "variamp", "Middle position", Unit::choice, 0.0f, 4.0f, 2.0f, "1|2|3|4|5" },
    { "bright", "Bright", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "powerAmp", "Power Amp", Unit::onOff, 0.0f, 1.0f, 1.0f },
    { "hum", "Hum", Unit::none, 0.0f, 10.0f, 0.0f },
    { "level", "Level", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kFoldedBlue360Parts[] = {
    gain ("Gain", pot (0, kSilent, 0.0)),
    bipolar ("Input transistors", at (10.0), 9.0, 1.3, 3.0),
    bipolar ("Input transistors", at (10.0), 9.0, 1.3, 3.0).flip(),
    highShelf ("Bright", at (873.0), 0.6, turn (6, 0.0, 10.0)),
    lowShelf ("Bass", at (111.0), 0.5, turn (1, -26.0, 6.0, 0.7)),
    highShelf ("Treble", at (869.0), 0.5, turn (2, -26.0, 20.0, 0.5)),
    peak ("Stepped middle filter", steps (5, kFoldedBlue360Steps1), 1.1, turn (3, -12.0, 12.0)),
    gain ("Master", pot (4, kSilent, 0.0)),
    power ("Power amplifier in the cabinet", 30.0, 42.0, 4.0, 0.95, 2.0, 0.05, 0.25),
};

// Dark Seven
constexpr double kDarkSevenSteps1[] = { -8.0, 0.0, 8.0 };
constexpr double kDarkSevenSteps2[] = { 2.2e-9, 1e-8, 4.7e-8 };
constexpr double kDarkSevenSteps3[] = { 500.0, 1000.0 };
constexpr double kDarkSevenSteps4[] = { 1500.0, 3000.0 };
constexpr double kDarkSevenSteps5[] = { 0.0, 4.0 };
const Control kDarkSevenControls[] = {
    { "drive", "Drive", Unit::none, 0.0f, 10.0f, 5.0f },
    { "level", "Level", Unit::none, 0.0f, 10.0f, 5.0f },
    { "blend", "Blend", Unit::percent, 0.0f, 100.0f, 60.0f },
    { "bass", "Low", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "lomid", "Low mid", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "himid", "High mid", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "grunt", "Grunt", Unit::choice, 0.0f, 2.0f, 1.0f, "Thin|Middle|Fat" },
    { "attack", "Attack", Unit::choice, 0.0f, 2.0f, 1.0f, "Cut|Flat|Boost" },
    { "cab", "Speaker voicing", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "treble", "High", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "lomidfreq", "Low mid frequency", Unit::choice, 0.0f, 1.0f, 0.0f, "500 Hz|1 kHz" },
    { "himidfreq", "High mid frequency", Unit::choice, 0.0f, 1.0f, 0.0f, "1.5 kHz|3 kHz" },
    { "levelTrim", "Level Trim", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kDarkSevenParts[] = {
    keep (1),
    jfet ("JFET booster", 20.0, 9.0, 4.0, 3300.0, 2.2e-7, 0.0006, -0.8),
    peak ("Pre-shape", at (750.0), 0.5, at (-14.0)),
    gain ("Drive stage", feedback (0, 220000.0, 3300.0), 3288.32527),
    highShelf ("Attack", at (1403.7), 0.707, steps (7, kDarkSevenSteps1)),
    inverter ("CMOS clipper", steps (6, kDarkSevenSteps2), 9.0, 4.7, 6700.0, 330000.0, 2.2e-10),
    lowpass ("Post filters", at (5000.0), 4),
    gain ("Level", pot (1, kSilent, 0.0)),
    blend ("Blend", 1, turn (2, 0.0, 1.0)),
    lowShelf ("Low", at (186.0), 0.7, turn (3, -12.0, 12.0)),
    peak ("Low mid", steps (10, kDarkSevenSteps3), 0.8, turn (4, -12.0, 12.0)),
    peak ("High mid", steps (11, kDarkSevenSteps4), 0.8, turn (5, -12.0, 12.0)),
    highShelf ("High", at (2690.0), 0.7, turn (9, -12.0, 12.0)),
    peak ("Speaker voicing", at (90.0), 1.0, steps (8, kDarkSevenSteps5)),
    lowpass ("Speaker voicing", at (4500.0), 4).when (8, 2),
};

// Adaptive Hammer
const Control kAdaptiveHammerControls[] = {
    { "gain", "Gain", Unit::none, 0.0f, 10.0f, 5.0f },
    { "bass", "Bass", Unit::decibel, -18.0f, 18.0f, 0.0f },
    { "middle", "Mid", Unit::decibel, -17.0f, 17.0f, 0.0f },
    { "midfreq", "Mid frequency", Unit::hertz, 180.0f, 1000.0f, 500.0f },
    { "treble", "Treble", Unit::decibel, -18.0f, 18.0f, 0.0f },
    { "master", "Master", Unit::none, 0.0f, 10.0f, 5.0f },
    { "ags", "AGS", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "level", "Level", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kAdaptiveHammerParts[] = {
    gain ("Gain", pot (0, -60.0, 20.0)),
    lowShelf ("Bass", at (97.8), 0.6, turn (1, -18.0, 18.0)),
    peak ("Mid", turn (3, 180.0, 1000.0), 0.7, turn (2, -17.0, 17.0)),
    highShelf ("Treble", at (1640.0), 0.6, turn (4, -18.0, 18.0)),
    gain ("Adaptive gain shaping", turn (0, 0.0, 19.2182979)).when (6, 2),
    peak ("Adaptive gain shaping", at (800.0), 0.7, turn (0, 0.0, 6.0)).when (6, 2),
    clip ("Adaptive gain shaping", at (0.0), 2.5, 2.5, 0.3, 3.0).when (6, 2),
    lowpass ("Adaptive gain shaping", octaves (0, 6000.0, 2500.0), 1).when (6, 2),
    gain ("Master", pot (5, kSilent, 0.0)),
    clip ("Output stage", at (0.0), 8.0, 8.0, 0.95, 2.0),
};

// Voice Switch 900
constexpr double kVoiceSwitch900Steps1[] = { 115.0, 67.302 };
constexpr double kVoiceSwitch900Steps2[] = { 0.0, 400.0, 700.0, 1200.0, 2200.0 };
constexpr double kVoiceSwitch900Steps3[] = { 0.0, 7.0, 7.0, 7.0, 7.0 };
const Control kVoiceSwitch900Controls[] = {
    { "gain", "Gain", Unit::none, 0.0f, 10.0f, 5.0f },
    { "bass", "Bass", Unit::decibel, -15.0f, 15.0f, 0.0f },
    { "middle", "Mid", Unit::none, 0.0f, 10.0f, 7.0f },
    { "himid", "High mid", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "treble", "Treble", Unit::decibel, -15.0f, 15.0f, 0.0f },
    { "master", "Master", Unit::none, 0.0f, 10.0f, 4.0f },
    { "voice", "Voice", Unit::choice, 0.0f, 4.0f, 0.0f, "1|2|3|4|5" },
    { "deep", "Deep", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "comp", "Compressor", Unit::none, 0.0f, 10.0f, 0.0f },
    { "powerAmp", "Power Amp", Unit::onOff, 0.0f, 1.0f, 1.0f },
    { "hum", "Hum", Unit::none, 0.0f, 10.0f, 0.0f },
    { "level", "Level", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kVoiceSwitch900Parts[] = {
    triode ("Triode", at (33.0), 50.0, 130.0, -1.8),
    gain ("Gain", pot (0, -60.0, 0.0)),
    lowShelf ("Bass", steps (7, kVoiceSwitch900Steps1), 0.7, turn (1, -15.0, 15.0)),
    peak ("Passive mid", at (500.0), 0.5, turn (2, -14.0, 0.0)),
    peak ("Voice", steps (6, kVoiceSwitch900Steps2), 0.9, steps (6, kVoiceSwitch900Steps3)),
    peak ("High mid", at (2000.0), 0.7, turn (3, -12.0, 12.0)),
    highShelf ("Treble", at (2600.0), 0.7, turn (4, -15.0, 15.0)),
    compressor ("Compressor", turn (8, 24.7918162, -11.2081838), 4.0, 15.0, 150.0, 40.0, 0.6, 12.7918162),
    gain ("Master", pot (5, kSilent, 0.0)),
    power ("Power amplifier", 35.0, 88.0, 4.0, 0.8, 3.0),
};

// Graphic 300
constexpr double kGraphic300Steps1[] = { 0.0, 8.0 };
const Control kGraphic300Controls[] = {
    { "gain", "Gain", Unit::none, 0.0f, 10.0f, 5.0f },
    { "bass", "Bass", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "treble", "Treble", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "contour", "Contour", Unit::none, 0.0f, 10.0f, 0.0f },
    { "comp", "Compressor", Unit::none, 0.0f, 10.0f, 0.0f },
    { "master", "Master", Unit::none, 0.0f, 10.0f, 4.0f },
    { "bright", "Bright", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "band62_5", "62.5 Hz", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "band125", "125 Hz", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "band250", "250 Hz", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "band500", "500 Hz", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "band1000", "1 kHz", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "band2000", "2 kHz", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "band4000", "4 kHz", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "powerAmp", "Power Amp", Unit::onOff, 0.0f, 1.0f, 1.0f },
    { "hum", "Hum", Unit::none, 0.0f, 10.0f, 0.0f },
    { "level", "Level", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kGraphic300Parts[] = {
    gain ("Gain", pot (0, -40.0, 30.0)),
    highShelf ("Bright", at (1123.0), 0.707, steps (6, kGraphic300Steps1)),
    peak ("Contour", at (400.0), 0.5, turn (3, 0.0, -15.0)),
    lowShelf ("Bass", at (112.0), 0.7, turn (1, -12.0, 12.0)),
    highShelf ("Treble", at (2420.0), 0.7, turn (2, -12.0, 12.0)),
    peak ("62.5 Hz", at (62.5), 1.4, turn (7, -12.0, 12.0)),
    peak ("125 Hz", at (125.0), 1.4, turn (8, -12.0, 12.0)),
    peak ("250 Hz", at (250.0), 1.4, turn (9, -12.0, 12.0)),
    peak ("500 Hz", at (500.0), 1.4, turn (10, -12.0, 12.0)),
    peak ("1 kHz", at (1000.0), 1.4, turn (11, -12.0, 12.0)),
    peak ("2 kHz", at (2000.0), 1.4, turn (12, -12.0, 12.0)),
    peak ("4 kHz", at (4000.0), 1.4, turn (13, -12.0, 12.0)),
    compressor ("Compressor", turn (4, 21.7918162, -14.2081838), 5.0, 5.0, 120.0, 40.0, 0.6, 9.79181617),
    clip ("Preamp", at (0.0), 13.0, 13.0, 0.95, 2.0),
    gain ("Master", pot (5, kSilent, 0.0)),
    power ("Power amplifier", 32.0, 52.0, 4.0, 0.97, 2.0),
};

// Two Channel Rack
constexpr double kTwoChannelRackSteps1[] = { 0.0, -10.0 };
constexpr double kTwoChannelRackSteps2[] = { 0.0, 12.0 };
const Control kTwoChannelRackControls[] = {
    { "drive1", "Drive, channel one", Unit::none, 0.0f, 10.0f, 5.0f },
    { "drive2", "Drive, channel two", Unit::none, 0.0f, 10.0f, 5.0f },
    { "bass", "Bass", Unit::decibel, -15.0f, 15.0f, 0.0f },
    { "middle", "Mid", Unit::decibel, -15.0f, 15.0f, 0.0f },
    { "midfreq", "Mid frequency", Unit::hertz, 150.0f, 2000.0f, 500.0f },
    { "treble", "Treble", Unit::decibel, -15.0f, 15.0f, 0.0f },
    { "channel", "Channel", Unit::choice, 0.0f, 2.0f, 0.0f, "One|Two|Jumped" },
    { "boost", "Boost", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "pad", "Input pad", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "limiter", "Limiter", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "threshold", "Limiter threshold", Unit::decibel, -30.0f, 0.0f, 0.0f },
    { "master", "Master", Unit::none, 0.0f, 10.0f, 5.0f },
    { "level", "Level", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kTwoChannelRackParts[] = {
    gain ("Input pad", steps (8, kTwoChannelRackSteps1)),
    keep (1),
    gain ("Drive one", pot (0, -10.0, 30.0)),
    diodes ("Drive two", pot (1, 0.0, 46.0), 0.6, 100.0).on (1),
    gain ("", at (6.0)).on (1),
    channels (1, 6),
    lowShelf ("Bass", at (154.0), 0.7, turn (2, -15.0, 15.0)),
    peak ("Mid", turn (4, 150.0, 2000.0), 0.8, turn (3, -15.0, 15.0)),
    highShelf ("Treble", at (2080.0), 0.7, turn (5, -15.0, 15.0)),
    gain ("Boost", steps (7, kTwoChannelRackSteps2)),
    compressor ("Limiter", turn (10, -7.72113295, 22.278867), 20.0, 2.0, 100.0, 40.0, 0.0, 0.0).when (9, 2),
    gain ("Master", pot (11, kSilent, 0.0)),
    clip ("Output", at (0.0), 13.0, 13.0, 0.95, 2.0),
};

// Neutral Bass
constexpr double kNeutralBassSteps1[] = { 0.0, 5.0 };
const Control kNeutralBassControls[] = {
    { "gain", "Gain", Unit::none, 0.0f, 10.0f, 4.0f },
    { "bass", "Bass", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "middle", "Middle", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "treble", "Treble", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "level", "Level", Unit::none, 0.0f, 10.0f, 5.0f },
    { "bright", "Bright", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "powerAmp", "Power Amp", Unit::onOff, 0.0f, 1.0f, 1.0f },
    { "hum", "Hum", Unit::none, 0.0f, 10.0f, 0.0f },
    { "levelTrim", "Level Trim", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kNeutralBassParts[] = {
    gain ("Gain", pot (0, -20.0, 30.0)),
    clip ("Soft stage", at (0.0), 10.0, 10.0, 0.5, 3.0),
    lowShelf ("Bass", at (209.0), 0.6, turn (1, -12.0, 12.0)),
    peak ("Middle", at (500.0), 0.6, turn (2, -12.0, 12.0)),
    highShelf ("Treble", at (1510.0), 0.6, turn (3, -12.0, 12.0)),
    highShelf ("Bright", at (1712.9), 0.707, steps (5, kNeutralBassSteps1)),
    gain ("Level", pot (4, kSilent, 0.0)),
    power ("Output", 32.0, 60.0, 4.0, 0.9, 2.0),
};

// Flat Bass
const Control kFlatBassControls[] = {
    { "gain", "Gain", Unit::none, 0.0f, 10.0f, 5.0f },
    { "bass", "Bass", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "middle", "Middle", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "treble", "Treble", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "level", "Level", Unit::none, 0.0f, 10.0f, 5.0f },
    { "hum", "Hum", Unit::none, 0.0f, 10.0f, 0.0f },
    { "levelTrim", "Level Trim", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kFlatBassParts[] = {
    gain ("Gain", pot (0, -20.0, 20.0)),
    lowShelf ("Bass", at (110.0), 0.707, turn (1, -12.0, 12.0)),
    peak ("Middle", at (700.0), 0.8, turn (2, -12.0, 12.0)),
    highShelf ("Treble", at (3270.0), 0.707, turn (3, -12.0, 12.0)),
    corner ("Output", at (0.0), 13.5),
    gain ("Level", pot (4, kSilent, 0.0)),
};

// Upright Bass
const Control kUprightBassControls[] = {
    { "gain", "Gain", Unit::none, 0.0f, 10.0f, 5.0f },
    { "bass", "Bass", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "middle", "Middle", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "treble", "Treble", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "level", "Level", Unit::none, 0.0f, 10.0f, 5.0f },
    { "hum", "Hum", Unit::none, 0.0f, 10.0f, 0.0f },
    { "levelTrim", "Level Trim", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kUprightBassParts[] = {
    highpass ("Rumble filter", at (35.0), 2),
    peak ("Piezo softening", at (2200.0), 0.7, at (-7.0)),
    peak ("Body", at (180.0), 0.8, at (4.0)),
    gain ("Gain", pot (0, -20.0, 24.0)),
    lowShelf ("Bass", at (130.0), 0.7, turn (1, -12.0, 12.0)),
    peak ("Middle", at (350.0), 0.7, turn (2, -12.0, 12.0)),
    highShelf ("Treble", at (2960.0), 0.7, turn (3, -12.0, 12.0)),
    clip ("Output", at (0.0), 12.0, 12.0, 0.75, 4.0),
    gain ("Level", pot (4, kSilent, 0.0)),
};

// Clear Bass Drive
constexpr double kClearBassDriveSteps1[] = { 0.0, 6.0 };
const Control kClearBassDriveControls[] = {
    { "gain", "Gain", Unit::none, 0.0f, 10.0f, 5.0f },
    { "bass", "Bass", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "middle", "Middle", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "treble", "Treble", Unit::decibel, -12.0f, 12.0f, 0.0f },
    { "level", "Level", Unit::none, 0.0f, 10.0f, 4.0f },
    { "bright", "Bright", Unit::choice, 0.0f, 1.0f, 0.0f, "Off|On" },
    { "hum", "Hum", Unit::none, 0.0f, 10.0f, 0.0f },
    { "levelTrim", "Level Trim", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kClearBassDriveParts[] = {
    split ("Crossover", 120.0, 900.0, 1),
    clip ("Low band", pot (0, 0.0, 6.0), 2.0, 2.0, 0.2, 3.0).on (1),
    triode ("Middle band", pot (0, -8.0, 32.0), 60.0, 110.0, -1.4, 1.6).on (2),
    triode ("Middle band", at (14.0), 60.0, 110.0, -1.4, 1.0).flip().on (2),
    diodes ("High band", pot (0, 0.0, 36.0), 0.6, 30.0),
    lowpass ("High band filter", at (5500.0), 2),
    pour (1),
    pour (2),
    lowShelf ("Bass", at (149.0), 0.7, turn (1, -12.0, 12.0)),
    peak ("Middle", at (600.0), 0.7, turn (2, -12.0, 12.0)),
    highShelf ("Treble", at (1880.0), 0.7, turn (3, -12.0, 12.0)),
    highShelf ("Bright", at (1420.6), 0.707, steps (5, kClearBassDriveSteps1)),
    gain ("Level", pot (4, kSilent, 0.0)),
};

// Tube Mic Channel
constexpr double kTubeMicChannelSteps1[] = { 1.0, -1.0 };
constexpr double kTubeMicChannelSteps2[] = { -20.0, 0.0 };
const Control kTubeMicChannelControls[] = {
    { "gain", "Gain", Unit::decibel, 0.0f, 60.0f, 30.0f },
    { "level", "Output level", Unit::decibel, -30.0f, 12.0f, 0.0f },
    { "lowcut", "Low cut", Unit::hertz, 20.0f, 500.0f, 20.0f },
    { "highcut", "High cut", Unit::hertz, 1000.0f, 20000.0f, 20000.0f },
    { "sensitivity", "Sensitivity", Unit::choice, 0.0f, 1.0f, 0.0f, "Low|High" },
    { "polarity", "Polarity", Unit::choice, 0.0f, 1.0f, 0.0f, "Normal|Inverted" },
    { "levelTrim", "Level Trim", Unit::decibel, -60.0f, 20.0f, 0.0f },
};
const Part kTubeMicChannelParts[] = {
    transformer ("Input transformer", 8.0, 45000.0, 0.0070488),
    gain ("", at (16.9019608)),
    factor ("Polarity", 5, kTubeMicChannelSteps1),
    gain ("Sensitivity", steps (4, kTubeMicChannelSteps2)),
    triode ("First triode", at (33.0), 50.0, 130.0, -1.36),
    gain ("Gain", turn (0, -60.0, 0.0)),
    triode ("Second triode with feedback", at (20.0), 60.0, 110.0, -1.4, 0.0, 12.0).flip(),
    gain ("Output level", turn (1, -30.0, 12.0)),
    gain ("", at (-9.9019608)),
    transformer ("Output transformer", 10.0, 38000.0, 0.057676),
    highpass ("Low cut", turn (2, 20.0, 500.0), 2),
    lowpass ("High cut", turn (3, 1000.0, 20000.0), 2),
};

template <int NumControls, int NumParts>
constexpr PathData make (const char* id, const char* name, const char* reference, const char* note, const Control (&controls)[NumControls], const Part (&parts)[NumParts],
                         int oversampling, double trimDb, double preampTrimDb, int hum, int level, int powerAmp)
{
    return { id, name, reference, note, controls, NumControls, parts, NumParts, oversampling, trimDb, preampTrimDb, (signed char) hum, (signed char) level, (signed char) powerAmp };
}

const PathData kBlocks[] = {
    make ("amp.lift-and-shape", "Lift And Shape", "Darkglass Harmonic Booster",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. Shape of the character network is our own reading of its description.",
          kLiftAndShapeControls, kLiftAndShapeParts, 4, -0.2, 0.0, -1, 6, -1),
    make ("amp.valve-di", "Valve DI", "Noble tube preamp / DI",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. No circuit is public. Published controls, ranges and description are followed; every other value is our own choice. The output control sits between the tone controls and the second tube, so that it also drives the transformer.",
          kValveDIControls, kValveDIParts, 4, 4.6, 0.0, -1, 4, -1),
    make ("amp.rack-rigid", "Rack Rigid", "Gallien-Krueger bass head (model not stated)",
          "Behavioural: the drawing of this model is not public. Values marked sibling come from a related model, the rest is our own design. Band centres are those of the 800RB manual; the model behind the source is not stated. The boost stage adds 15 dB behind the tone controls: from a gain of about 3 on it clips by itself, so the gain starts at 2.",
          kRackRigidControls, kRackRigidParts, 4, -32.8, -0.8, 8, 9, 7),
    make ("amp.little-four-band", "Compact Four Band 500", "Markbass Little Mark III",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. Filter widths are our own choice.",
          kCompactFourBand500Controls, kCompactFourBand500Parts, 4, -22.1, 11.9, 9, 10, 8),
    make ("amp.definition-650", "Definition 650", "EBS TD650",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. The compressor detector and the tube operating point are our own choice. The drive ends at 10 V with the tube and at 8 V without. Lows below 350 Hz leave through a fourth-order split.",
          kDefinition650Controls, kDefinition650Parts, 4, -21.5, 12.5, 13, 14, 12),
    make ("amp.brick-tube-750", "Brick Tube 750", "Mesa/Boogie Big Block 750",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. No circuit is public. Published controls, ranges and description are followed; every other value is our own choice. The overdrive ends at 13 V whatever the gain control says, so it keeps its own level; its second tube is biased towards cut-off by loud notes through the 22 nF capacitor.",
          kBrickTube750Controls, kBrickTube750Parts, 8, -19.5, 14.5, 10, 11, 9),
    make ("amp.blue-line-360", "Folded Blue 360", "Acoustic 360",
          "Behavioural: the drawing of this model is not public. Values marked sibling come from a related model, the rest is our own design. Ranges of bass and treble are those published for a pedal made after this preamp (-26 to +6 dB at 32 Hz, -26 to +20 dB at 3 kHz). A service manual exists only as unreadable images; the fuzz and the tuning fork are left out. The gain control sits ahead of the first transistor. Bass and treble are flat at 7 and 5. The two halves of the power amplifier take over from each other with a step of 50 mV.",
          kFoldedBlue360Controls, kFoldedBlue360Parts, 4, -15.0, 14.9, 8, 9, 7),
    make ("amp.dark-seven", "Dark Seven", "Darkglass Microtubes B7K",
          "Behavioural: the drawing of this model is not public. Values marked sibling come from a related model, the rest is our own design. No drawing of this model was found: values come from published copies of it and of its older sibling, and are marked as such. Maker data for the equaliser depth was not reachable; 12 dB is our own choice. The middle bands have two frequencies each, as published, chosen by a switch of their own. The bump of the speaker voicing is 4 dB. The treble switch cuts as much as it boosts.",
          kDarkSevenControls, kDarkSevenParts, 4, 0.5, 0.0, -1, 12, -1),
    make ("amp.gain-hammer", "Adaptive Hammer", "Aguilar Tone Hammer",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. Band data was read from secondary pages, the maker's manual was not reachable. The law of the adaptive circuit is our own reading of its description. The adaptive circuit follows the gain control in proportion: 0 to 24 dB at 1 kHz, a lift of up to 6 dB at 800 Hz among them.",
          kAdaptiveHammerControls, kAdaptiveHammerParts, 4, 13.0, 0.0, -1, 7, -1),
    make ("amp.carbine-900", "Voice Switch 900", "Mesa/Boogie M9 Carbine",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. No circuit is public. Published controls, ranges and description are followed; every other value is our own choice. The graphic equaliser of the original is not in the source entry. The compressor has the one control its element asks for; its thresholds are ours, and the control gives back 60 % of what a playing level loses.",
          kVoiceSwitch900Controls, kVoiceSwitch900Parts, 4, -30.5, 4.4, 10, 11, 9),
    make ("amp.graphic-300", "Graphic 300", "Sunn Coliseum 300",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. No circuit is public. Published controls, ranges and description are followed; every other value is our own choice. A drawing of an older amplifier of similar name exists; it has another preamp and is not used. Thresholds of the compressor are ours; its control gives back 60 % of what a playing level loses.",
          kGraphic300Controls, kGraphic300Parts, 4, -27.1, 4.9, 15, 16, 14),
    make ("amp.two-channel-rack", "Two Channel Rack", "Pearce BC-1",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. The block diagram is visible on a preview page, values are not legible; every value is our own choice. Jumped mode runs both channels with one shared tone section, where the original has two. 0 dB of the limiter is the ceiling of the output stage. Channel two has 6 dB of gain behind its diodes.",
          kTwoChannelRackControls, kTwoChannelRackParts, 4, 2.5, 0.0, -1, 12, -1),
    make ("amp.neutral-bass", "Neutral Bass", "BOSS original \"NATURAL BASS\"",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. No circuit is public. Published controls, ranges and description are followed; every other value is our own choice.",
          kNeutralBassControls, kNeutralBassParts, 4, -27.2, 4.8, 7, 8, 6),
    make ("amp.flat-bass", "Flat Bass", "BOSS \"SUPER FLAT\"",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. No circuit is public. Published controls, ranges and description are followed; every other value is our own choice. Level sits behind the ceiling.",
          kFlatBassControls, kFlatBassParts, 8, 12.5, 0.0, 5, 6, -1),
    make ("amp.upright-bass", "Upright Bass", "BOSS \"ACOUSTIC\" / \"AC BASS\"",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. No circuit is public. Published controls, ranges and description are followed; every other value is our own choice. Level sits behind the output stage.",
          kUprightBassControls, kUprightBassParts, 4, 6.9, 0.0, 5, 6, -1),
    make ("amp.clear-bass-drive", "Clear Bass Drive", "BOSS original \"X-DRIVE BASS\"",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. No circuit is public. Published controls, ranges and description are followed; every other value is our own choice. The low band ends at 2 V. The bright switch lifts 6 dB above 2.5 kHz.",
          kClearBassDriveControls, kClearBassDriveParts, 4, 14.4, 0.0, 6, 7, -1),
    make ("amp.tube-mic-channel", "Tube Mic Channel", "Requisite Y7 microphone preamplifier",
          "Behavioural: our own design from the published controls, ranges and description; no value is claimed to be that of the original. No circuit is public. Published controls, ranges and description are followed; every other value is our own choice. The gain control moves the channel by the decibels it shows. The output level sits ahead of the output transformer.",
          kTubeMicChannelControls, kTubeMicChannelParts, 4, -9.7, 0.0, -1, 6, -1),
};
} // namespace

PathTable pathTable() { return { kBlocks, (int) (sizeof kBlocks / sizeof kBlocks[0]) }; }
} // namespace mr::amp::path
