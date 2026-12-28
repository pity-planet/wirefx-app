#include "Face.h"
#include "Device.h"
#include "Reaction.h"
#include "../Kinds.h"
#include "../Light.h"

using namespace juce;

namespace device
{
namespace
{
enum class Form { sign,       // what it does, on a tile of its colour
                  compact,    // panel and plate, a gap between them
                  sliders,    // the same with sliders
                  keys,       // the same with four keys
                  screamer,   // two knobs, one between and above them, a square key
                  box,        // small upright, round switch
                  twin,       // wide, two round switches
                  triple,     // wide, three of them
                  wide,       // wide, one round switch in the middle
                  muff,       // large and flat, big knobs
                  disc,       // round
                  wedge,      // long, the switch at the right
                  tape,       // two reels
                  drum,       // one large disc
                  treadle,    // rocks under the foot
                  rack,       // one unit high, with a needle
                  leslie,     // tall, with slats
                  synth,      // panel above, keys below
                  table,      // panel above, a row of steps below
                  nine,       // small upright, a square key, two knobs or four
                  buttons,    // wide and low, three large keys to stand on
                  module,     // a strip of a console, tall and narrow, its dials in one column
                  tower,      // upright, two round switches at its foot
                  pair,       // the same without a window between knobs and switches
                  faders,     // a small desk: faders in a row, round keys under them, a number, two round switches
                  combo, head, cab };
enum class Cloth { plain, lines, diamonds, weave, twill, cones };
struct Look { Form form = Form::sign; uint32 colour = 0; int knobs = 3; bool line = false; Cloth cloth = Cloth::plain;
              const char* places = nullptr; };     // where the knobs are when they stand in no even rows: "1.2/.3.", their numbers and gaps, row by row
struct Row { const char* part; Look look; };

// Found by the name of the original, so that every version and modification of a device looks like it.
const std::vector<Row>& pedals()
{
    using F = Form; static const std::vector<Row> r {
        { "Compulator", { F::box, 0, 2, true } },
        { "165A", { F::rack, 0xffd9dde3, 6, true } }, { "RNC", { F::rack, 0xffe6e9ee, 5, true } }, { "Bassist Limiting", { F::box, 0xffe6e9ee, 3, true, Cloth::plain, " /2.1.3/ " } },
        { "CH-1 Super", { F::compact, 0xff86c8f2, 4 } }, { "BF-2 Flanger", { F::compact, 0xff9a86d8, 4 } }, { "PH-3 Phase", { F::compact, 0xff4fae6e, 4 } }, { "DD-3 Digital", { F::compact, 0xfff2f3f5, 4 } }, { "OC-5 Octave", { F::compact, 0xffa9774e, 4 } },
        { "Hall of Fame", { F::box, 0xffd9382f, 4, false, Cloth::plain, "1.2/3.4" } }, { "M300", { F::box, 0xff8a929d, 3, false, Cloth::plain, "1.3/.2." } }, { "Dispatch Master", { F::box, 0xffe3e8f0, 4 } }, { "Catalinbread Echorec", { F::box, 0xffd9b765, 5, false, Cloth::plain, "1.2.3/4...5" } }, { "Neunaber Wet", { F::box, 0xffe6e9ee, 3, true, Cloth::plain, ".1./2.3" } },
        { "Rotovibe", { F::treadle, 0xffd9252b, 0 } }, { "Micro Vibe", { F::box, 0, 2 } }, { "M-134", { F::wide, 0xffffd51f, 3 } },
        { "Flashback", { F::box, 0xff2f6fd8, 4, false, Cloth::plain, "1.2/3.4" } },
        { "DigiTech Drop", { F::box, 0xffe8262c, 1 } }, { "Whammy Ricochet", { F::box, 0xffd2241f, 2, false, Cloth::plain, "..1/..2" } },
        { "SansAmp GT2", { F::wide, 0xffc9ced6, 7, false, Cloth::plain, "1.2.3.4/.5.6.7." } }, { "Echoplex Preamp", { F::box, 0xffd9dde3, 1, true } }, { "SL Drive", { F::box, 0xffd8b45a, 3, true, Cloth::plain, "2...3/..1.." } }, { "Neve 1073", { F::module, 0xff8fa3b5, 3 } },   // before the shorter names they contain
        { "Cali76 Compact Bass", { F::box, 0xffcdd2d9, 6, false, Cloth::plain, "1.2.3/4.5.6" } }, { "M87", { F::box, 0xff7f8894, 5, false, Cloth::plain, "2...3/..5../1...4" } }, { "MultiComp", { F::box, 0xff2f9bff, 2, true } }, { "SMX Dual", { F::twin, 0xff6fd08a, 5, true, Cloth::plain, " /1.2.3.4.5/ " } },
        { "Super-Fuzz", { F::wedge, 0xffff8a3c, 2 } }, { "FY-2", { F::wedge, 0xffc3c9d1, 2 } }, { "Fuzzrite", { F::box, 0xffcfd4db, 2 } }, { "Tone Machine", { F::wide, 0xffe0485a, 3 } }, { "Percolator", { F::sliders, 0xffd0d4da, 2 } }, { "Woolly Mammoth", { F::wide, 0xff8fc4e6, 4 } }, { "Fender Blender", { F::twin, 0xffb9c1cc, 4 } }, { "Buzzaround", { F::wedge, 0xffb0b8c2, 3 } }, { "Hoof", { F::box, 0, 4 } }, { "Swollen Pickle", { F::wide, 0xff5fb84a, 5 } }, { "Big Cheese", { F::wide, 0xffffd23f, 4 } }, { "Schumann PLL", { F::triple, 0xffd9dde3, 6 } }, { "Fuzz Tone F-1", { F::treadle, 0xffc9ced6, 0 } }, { "Electronics Experience", { F::triple, 0, 4 } }, { "Fulltone '69", { F::box, 0xff6fa0e8, 4 } }, { "FZ-5", { F::compact, 0, 3 } }, { "Tone Bender MkIII", { F::wedge, 0xffd3d7dd, 3 } }, { "Tone Bender MkII", { F::wedge, 0xffc6cbd2, 2 } }, { "Tone Bender MkI", { F::wedge, 0xffd8b45a, 2 } },
        { "Blue Box", { F::box, 0xff4a8fe0, 2 } }, { "Doctor Q", { F::box, 0xffe0e3e7, 1 } }, { "FX25", { F::compact, 0xff58b9a2, 2 } }, { "TW-1", { F::compact, 0, 2 } },
        { "M-120", { F::box, 0, 2 } }, { "Q-Tron", { F::muff, 0xffe0e3e7, 3 } }, { "Meatball", { F::twin, 0, 6 } }, { "PWO", { F::treadle, 0xffd9dde3, 0 } }, { "Bad Horsie", { F::treadle, 0xfff2f3f5, 0, true } }, { "GE-7", { F::sliders, 0xffeef1f5, 8 } }, { "M-109", { F::sliders, 0, 6 } },
        { "CS-2", { F::compact, 0xff4f97ff, 3 } }, { "Keeley 4-Knob", { F::box, 0xffe6e9ee, 4 } }, { "Diamond", { F::box, 0xffffcf3a, 3 } }, { "Black Finger", { F::muff, 0xffe0e3e7, 3 } }, { "Cali76", { F::box, 0xffcdd2d9, 6 } },
        { "Octave Multiplexer", { F::muff, 0xffe0e3e7, 3 } }, { "H949", { F::rack, 0xffc4cad2, 4 } }, { "PS-5", { F::compact, 0, 4 } }, { "PS-6", { F::compact, 0, 4 } }, { "Superego", { F::muff, 0, 4 } }, { "Mel9", { F::muff, 0, 5 } }, { "PitchFactor", { F::triple, 0, 6 } }, { "Ring Thing", { F::twin, 0, 5 } }, { "SL-20", { F::twin, 0, 6 } },
        // Echoes and reverbs that are asked for by name. Before the others: some of them carry the name of a relative.
        { "BigSky", { F::triple, 0xff8fb7dc, 9 } }, { "TimeLine", { F::triple, 0xff7d858f, 9 } },      // light blue and gunmetal, three switches, two rows of small knobs
        // After the panels that their manuals show; the two black ones in the colour of their knobs and letters.
        { "Strymon Flint", { F::twin, 0xffe3cfa0, 5, false, Cloth::plain, "1.....2/.3.4.5." } }, { "Mobius", { F::triple, 0xff1f8ac0, 7 } }, { "Riverside", { F::twin, 0xfffdd023, 5, false, Cloth::plain, "1.....2/.3.4.5." } },
        { "Strymon Sunset", { F::twin, 0xffe0493f, 6, false, Cloth::plain, "1.....2/..3.4../5.....6" } },
        { "DL4", { F::triple, 0xff4fae5a, 6 } }, { "Copicat", { F::tape, 0xff4fb8b0, 4 } }, { "M-118", { F::wide, 0xff3fae74, 3 } }, { "AD-999", { F::box, 0, 3 } }, { "AD-9", { F::screamer, 0xffe3778f, 3 } }, { "MF-104", { F::wedge, 0xffb98a62, 6 } }, { "Rubberneck", { F::twin, 0, 7 } }, { "Hazarai", { F::twin, 0xffe0e3e7, 6 } }, { "PCM 42", { F::rack, 0xffd3d8df, 4, true } }, { "DD-7", { F::compact, 0xffd9dde3, 4 } }, { "TimeFactor", { F::triple, 0xffc4cad2, 10 } }, { "Echosystem", { F::triple, 0, 8 } },
        { "Tonal Recall", { F::tower, 0xffc6cbd1, 6, false, Cloth::plain, "1.2.3/4.5.6" } }, { "CXM 1978", { F::faders, 0xffeef0ee, 6 } }, { "Preamp MkII", { F::faders, 0, 6 } }, { "Chase Bliss Brothers", { F::tower, 0xffc2ac66, 6, false, Cloth::plain, "1.2.3/4.5.6" } }, { "Gravitas", { F::tower, 0xff5a5552, 6, false, Cloth::plain, "1.2.3/4.5.6" } },
        { "Mako R1", { F::pair, 0xff565b66, 6, false, Cloth::plain, "1.2.3/4.5.6" } }, { "Mako M1", { F::pair, 0xff4b86c4, 6, false, Cloth::plain, "1.2.3/4.5.6" } }, { "Walrus Audio Descent", { F::twin, 0xff3f5f9c, 8, false, Cloth::plain, "1.2.3.4.5/..6.7.8.." } }, { "Voyager", { F::pair, 0xff8fd0bb, 6, false, Cloth::plain, "1.2.3/4.5.6" } },
        { "Holy Grail", { F::muff, 0xffe0e3e7, 1 } }, { "Lexicon 224", { F::sliders, 0xffd9d2bd, 6 } }, { "480L", { F::sliders, 0xffaeb5bf, 6 } }, { "PCM 70", { F::rack, 0xffd3d8df, 3, true } }, { "EMT 140", { F::rack, 0xffb9a27a, 2 } }, { "EMT 250", { F::sliders, 0xffe0443c, 4 } }, { "SPX90", { F::rack, 0xffd3d8df, 3, true } }, { "MidiVerb", { F::rack, 0xffd3d8df, 3, true } }, { "QuadraVerb", { F::rack, 0xffd3d8df, 4, true } }, { "RV-2", { F::compact, 0, 4 } }, { "RV-5", { F::compact, 0, 4 } }, { "Eventide Space", { F::triple, 0xffc4cad2, 10 } }, { "blueSky", { F::twin, 0xff6fa8dc, 5 } },
        { "Velvet Fuzz", { F::box, 0xff4a4d55, 3, false, Cloth::plain, ".2./1.3" } }, { "Belle Overdrive", { F::box, 0xff8fce3a, 4, false, Cloth::plain, "1.2/3.4" } }, { "Clarksdale", { F::box, 0xff2f6fc0, 5, false, Cloth::plain, "1.2.3/4...5" } }, { "Hot Wired", { F::twin, 0xffe8582c, 6, false, Cloth::plain, "4...6...1...3/..5.......2.." } }, { "Black '65", { F::box, 0xff3a3f4a, 5, false, Cloth::plain, "1.2.3/4...5" } }, { "Tweed '57", { F::box, 0xffa08a68, 5, false, Cloth::plain, "1.2.3/4...5" } },
        { "Katana Clean Boost", { F::box, 0xffe6e9ee, 1 } }, { "D&M Drive", { F::twin, 0xffff6a2b, 6, false, Cloth::plain, "1..4/2356" } }, { "Dark Side", { F::twin, 0xff3a3b42, 7, false, Cloth::plain, "1...7/23456" } },
        { "Paisley Drive", { F::box, 0xff3f7fe0, 3, false, Cloth::plain, "1.2/.3." } }, { "Euphoria", { F::box, 0xff4fb56a, 4, false, Cloth::plain, "1.2/3.4" } }, { "Ego Compressor", { F::box, 0xff2f78d8, 5, false, Cloth::plain, "1.2.3/4...5" } }, { "Sovereign", { F::box, 0xff7d8796, 4, false, Cloth::plain, "1.2.3/....4" } }, { "Triple Wreck", { F::twin, 0xff6d7178, 6, false, Cloth::plain, "1.....2/3.4.5.6" } }, { "Dual Fusion", { F::twin, 0xffa8394a, 6, false, Cloth::plain, "6.5...2.3/.4.....1." } },
        { "Ace Thirty", { F::twin, 0xffc4473f, 6, false, Cloth::plain, "1.2.3.4/5.....6" } }, { "Dracarys", { F::box, 0xffb9c1cc, 5, true, Cloth::plain, "1.2.3/4...5" } }, { "cataPulp", { F::box, 0xffff8a2a, 5, true, Cloth::plain, "1.2.3/4...5" } }, { "Latitude Tremolo", { F::twin, 0xffe9ebee, 5, false, Cloth::plain, "1.2.3../.4.5..." } }, { "Faux Tape Echo", { F::twin, 0xff8a4fd0, 6, false, Cloth::plain, "1.2.3.4/5.....6" } }, { "Terraform", { F::twin, 0xff5a78d2, 5, false, Cloth::plain, "0...1.2.3/.....4.5." } },
        { "SansAmp Classic", { F::wide, 0xffc9ced6, 4 } }, { "Hot Tubes", { F::muff, 0xffe0e3e7, 3 } }, { "Sparkle Drive", { F::box, 0, 4 } }, { "Death Metal", { F::compact, 0xffe6e9ee, 4, true } }, { "Grunge", { F::compact, 0, 4 } }, { "HM-3", { F::compact, 0xffe6e9ee, 4, true } }, { "Plexi-Drive", { F::box, 0, 3 } },
        { "PlexiTone", { F::triple, 0, 5 } }, { "Angry Charlie", { F::box, 0xffe2504a, 5 } }, { "Revv G3", { F::box, 0xffa56be6, 5 } }, { "Revv G4", { F::box, 0xffe2404a, 5 } }, { "Badass '78", { F::box, 0, 3 } }, { "Palisades", { F::triple, 0, 5 } }, { "Westwood", { F::box, 0, 4 } },
        { "OD-200", { F::twin, 0xffffc02b, 6 } }, { "BB-1X", { F::compact, 0xffb9c4d2, 4 } }, { "Green Russian", { F::muff, 0xff9db266, 3 } },      // before the shorter names they contain
        { "BD-2", { F::compact, 0xff3b7bff, 3 } }, { "SD-1", { F::compact, 0xffffcb2e, 3 } }, { "OD-1", { F::compact, 0xfff7d038, 2 } }, { "OD-2", { F::compact, 0xffffc02b, 4 } }, { "OD-3", { F::compact, 0xffffc93a, 3 } }, { "OS-2", { F::compact, 0xffff9a38, 4 } }, { "DS-1", { F::compact, 0xffff7d26, 3 } }, { "DS-2", { F::compact, 0xffff6a2a, 4 } }, { "HM-2", { F::compact, 0xffff8a3c, 4, true } }, { "MT-2", { F::compact, 0xffb9c1cc, 4, true } }, { "ML-2", { F::compact, 0xffc9b8ff, 4, true } },
        { "CS-1", { F::compact, 0xff4f97ff, 3 } }, { "CS-3", { F::compact, 0xff4f97ff, 4 } }, { "CE-2", { F::compact, 0xff82cbf7, 2 } }, { "CE-1", { F::wedge, 0xffc3c9d1, 4 } }, { "DC-2", { F::keys, 0xff9a8bff, 4 } }, { "PN-2", { F::compact, 0xff5cc486, 3 } }, { "TR-2", { F::compact, 0xff46b877, 3 } }, { "VB-2", { F::compact, 0xff66cdf5, 4 } }, { "DM-2", { F::compact, 0xffff6b9a, 3 } }, { "DD-8", { F::compact, 0xffeef1f5, 4 } }, { "TE-2", { F::compact, 0xff4fb7d9, 4 } },
        { "DD-20", { F::twin, 0xffeef1f5, 5 } }, { "RE-202", { F::twin, 0xff47b38a, 6 } }, { "SYB-5", { F::compact, 0xffb0bccb, 4 } }, { "OC-2", { F::compact, 0xffb57f58, 4 } }, { "SG-1", { F::compact, 0xffd2d7de, 2 } }, { "ODB-3", { F::compact, 0xffffc92e, 4 } }, { "FZ-2", { F::compact, 0xffd9c071, 4 } }, { "SCH-1", { F::compact, 0xffe8655a, 3 } },
        { "TS808", { F::screamer, 0xff45c977, 3 } }, { "TS9", { F::screamer, 0xff4fd07c, 3 } }, { "Tube Screamer", { F::screamer, 0xff45c977, 3 } }, { "SD-9", { F::screamer, 0xffff9440, 3 } }, { "Flying Pan", { F::wedge, 0xffc9ced6, 2 } },
        { "RAT", { F::wide, 0xfff2f3f5, 3, true } }, { "Fuzz Face", { F::disc, 0xfff04d44, 2 } }, { "(Russian)", { F::muff, 0xff9db266, 3 } }, { "Sovtek", { F::muff, 0xff9db266, 3 } }, { "Big Muff", { F::muff, 0xffdfe2e6, 3 } }, { "Tone Bender", { F::wedge, 0xffd3d7dd, 2 } }, { "Fuzz Factory", { F::wide, 0xffe2dcc4, 5 } }, { "Octavia", { F::wedge, 0xffd0d4da, 2 } }, { "FZ-1A", { F::wedge, 0xffb98a62, 2 } }, { "Brassmaster", { F::wedge, 0xffd9b765, 3 } }, { "Fuzz War", { F::box, 0xffdfe2e6, 3 } }, { "Swarm", { F::box, 0xffffbc42, 3 } }, { "BOSS Tone", { F::box, 0xffd3d7dd, 2 } }, { "Jet Phaser", { F::wedge, 0xffc9ced6, 3 } },
        { "Centaur", { F::wide, 0xffe3b64c, 3 } }, { "King of Tone", { F::wide, 0xffa56be6, 6 } }, { "Prince of Tone", { F::box, 0xffa56be6, 3 } }, { "OCD", { F::box, 0xfff4f1e6, 3 } }, { "Timmy", { F::box, 0xff8f9fff, 4 } }, { "Zendrive", { F::box, 0xffe9c66d, 4, true } }, { "ODR-1", { F::box, 0xff3dbd63, 3 } }, { "Red Llama", { F::box, 0xfff0483f, 2 } }, { "EP Booster", { F::box, 0xffeadfbd, 1 } }, { "Preamp 250", { F::box, 0xffd0d3d8, 2 } }, { "Distortion+", { F::box, 0xffffd53f, 2 } }, { "Plumes", { F::box, 0xff63cf83, 3 } }, { "Guv'nor", { F::wedge, 0xffe3b94f, 5, true } }, { "Colour Box", { F::wide, 0xff6f9fe8, 5 } }, { "Tube Driver", { F::wedge, 0xffd0d3d8, 4 } }, { "SansAmp", { F::wide, 0xffffd84f, 6, true } }, { "M80", { F::wide, 0xffe6e9ee, 6, true } }, { "Rangemaster", { F::wedge, 0xffc6cbd2, 1 } }, { "Overdriver", { F::wedge, 0xffff9440, 3 } }, { "Life Pedal", { F::twin, 0xfff2f3f5, 5, true } }, { "Precision Drive", { F::box, 0xff8fd0ff, 4, true } }, { "Super Hard On", { F::box, 0xffef7f5a, 1 } }, { "Box of Rock", { F::twin, 0xffef7f5a, 4 } }, { "Broadcast", { F::box, 0xffe9dfc6, 3 } }, { "Scrambler", { F::wedge, 0xffd0d3d8, 2 } }, { "Barbershop", { F::box, 0xffded8c6, 3 } },
        { "ShredMaster", { F::muff, 0xffe3b94f, 5, true } }, { "Hot Cake", { F::box, 0xfff1e7cf, 3 } }, { "Full-Drive 2", { F::twin, 0xff4f7fe8, 4 } }, { "BB Preamp", { F::box, 0xffff7a35, 4 } }, { "AC Booster", { F::box, 0xffffd23f, 4 } }, { "RC Booster", { F::box, 0xfff4f4f0, 4 } }, { "BE-OD", { F::box, 0xffeec052, 6, true } },
        { "Power Boost", { F::wedge, 0xffff8a45, 3 } }, { "Suhr Riot", { F::box, 0xffa06be6, 3 } }, { "Mostortion", { F::compact, 0xff6fae86, 5 } }, { "Bad Monkey", { F::compact, 0xff58b862, 4 } }, { "Lightspeed", { F::box, 0xffcdd2d9, 3 } }, { "Jan Ray", { F::box, 0xffd9b765, 4 } }, { "Lovepedal Eternity", { F::box, 0, 3 } }, { "Sweet Honey", { F::box, 0xfff2b63f, 3 } },
        { "Green Rhino", { F::box, 0xff57b868, 5 } }, { "Little Green Wonder", { F::box, 0xff86cf6e, 3 } },
        { "B7K V2", { F::box, 0xffe6e9ee, 7, true } }, { "VLD1", { F::triple, 0xff8ed36b, 7, true } }, { "Wah-Fuzz-Swell", { F::treadle, 0xffff9440, 0 } }, { "Microtubes", { F::box, 0xffe6e9ee, 4, true } }, { "Alpha Omicron", { F::box, 0xffe6e9ee, 5, true } }, { "Ignissor", { F::box, 0xffe6e9ee, 4, true } }, { "Duality", { F::box, 0xffe6e9ee, 4, true } }, { "Entropia", { F::box, 0xffe6e9ee, 4, true } },
        { "Dyna Comp", { F::box, 0xfff0433f, 2 } }, { "Micro Amp", { F::box, 0xfff4f1e6, 1 } }, { "Orange Squeezer", { F::box, 0xffff922f, 1 } }, { "SP Compressor", { F::box, 0xffd9dde3, 2 } }, { "Opto Comp", { F::box, 0xffcfd4db, 3 } }, { "1176", { F::rack, 0xffe6e9ee, 2, true } }, { "1178", { F::rack, 0xffe6e9ee, 2, true } }, { "LA-2A", { F::rack, 0xffd9dde3, 2 } }, { "Fairchild", { F::rack, 0xffbfc6cf, 2 } }, { "dbx", { F::rack, 0xffe6e9ee, 2, true } }, { "SSL", { F::rack, 0xffaeb8c4, 4 } }, { "CLX-52", { F::rack, 0xffc4cad2, 4 } },
        { "Phase 90", { F::box, 0xffff8c2e, 1 } }, { "Phase 95", { F::box, 0xffff8c2e, 2 } }, { "M117R", { F::box, 0xffcdd2d9, 4 } }, { "Small Stone", { F::muff, 0xffe0e3e7, 1 } }, { "Mistress", { F::muff, 0xffe0e3e7, 3 } }, { "Uni-Vibe", { F::wedge, 0xffc9ced6, 2, true } }, { "A/DA", { F::wedge, 0xffcfd4db, 5 } }, { "Bi-Phase", { F::wedge, 0xffc4cad2, 6 } }, { "Dimension D", { F::rack, 0xffc4cad2, 4 } }, { "Tri-Stereo", { F::rack, 0xffc4cad2, 4 } }, { "Dynaflanger", { F::rack, 0xffc4cad2, 5 } }, { "Vibratone", { F::leslie, 0xffc3c9d1, 0 } }, { "Leslie", { F::leslie, 0xffc98a54, 0 } }, { "RA-200", { F::leslie, 0xffb0b8c2, 0 } },
        { "Small Clone", { F::muff, 0xffe0e3e7, 1 } }, { "Phase 45", { F::box, 0xffff9a3c, 1 } }, { "Phase 100", { F::wide, 0xffff8c2e, 2 } }, { "Bad Stone", { F::muff, 0xffe0e3e7, 3 } }, { "Phasor II", { F::wedge, 0xffd0d4da, 3 } }, { "PS-1", { F::buttons, 0xffc9ced6, 0 } }, { "PH-1R", { F::compact, 0xff63c07f, 3 } }, { "CE-3", { F::compact, 0xff7cc4f2, 2 } },
        { "Clone Theory", { F::muff, 0xffe0e3e7, 3 } }, { "Polychorus", { F::muff, 0xffe0e3e7, 5 } }, { "SCF", { F::wide, 0xffc4cad2, 4 } }, { "CS-9", { F::nine, 0xff78b6ee, 2 } }, { "FL-9", { F::nine, 0xffffd23f, 4 } }, { "MF-103", { F::wedge, 0xffb98a62, 6 } }, { "Doppelganger", { F::twin, 0, 6 } }, { "Tremulator", { F::box, 0, 2 } },
        { "Supa-Trem", { F::twin, 0, 3 } }, { "Julia", { F::box, 0, 4 } }, { "Ventilator", { F::triple, 0xffe6e9ee, 5, true } }, { "RT-20", { F::twin, 0, 6 } },
        { "Memory Man", { F::muff, 0xffe0e3e7, 5 } }, { "Space Echo", { F::tape, 0xff52bf97, 3 } }, { "Echoplex", { F::tape, 0xffb6bdc7, 2 } }, { "Echorec", { F::drum, 0xffd9b765, 3 } }, { "Oil can", { F::drum, 0xffb6bdc7, 2 } }, { "Belle Epoch", { F::wide, 0xffd9b765, 6 } }, { "Carbon Copy", { F::box, 0xff3fae74, 3 } }, { "SDD-3000", { F::rack, 0xff8fa6c4, 4 } }, { "SDE-3000", { F::rack, 0xffc4cad2, 4 } }, { "2290", { F::rack, 0xff8fa6c4, 4 } }, { "El Capistan", { F::twin, 0xffc5b48f, 5 } }, { "Volante", { F::triple, 0xffd96a5a, 6 } }, { "TimeLine", { F::triple, 0xff8fb79f, 6 } }, { "BigSky", { F::triple, 0xffb5cbe2, 6 } }, { "NightSky", { F::triple, 0xffa9bcec, 6, true } }, { "Deco", { F::twin, 0xffe4b45f, 5 } },
        { "Loomer", { F::twin, 0xffc07af0, 6 } }, { "Caverns", { F::twin, 0xff6fa8dc, 6 } }, { "Avalanche Run", { F::twin, 0xff7ecfd9, 6 } }, { "Afterneath", { F::box, 0xffe6e9ee, 6, true } }, { "Transmisser", { F::box, 0xffe6e9ee, 6, true } }, { "Rainbow Machine", { F::twin, 0xffff8fc2, 5 } }, { "Mercury7", { F::twin, 0xffe8b04f, 6 } }, { "Polymoon", { F::twin, 0xff6f8dff, 6 } }, { "Hedra", { F::twin, 0xffe57fb0, 6 } }, { "Enzo", { F::twin, 0xff69c9b8, 6 } }, { "Microcosm", { F::triple, 0xffd9dde3, 6 } }, { "Fathom", { F::twin, 0xff5f86b8, 4 } }, { "Dark Star", { F::box, 0xffe6e9ee, 5, true } }, { "Immerse", { F::box, 0xff8fd8d2, 4 } }, { "6G15", { F::wedge, 0xffd8c08a, 3 } }, { "RMX16", { F::rack, 0xffc4cad2, 4 } }, { "H3000", { F::rack, 0xffc4cad2, 3 } }, { "Chase Bliss", { F::twin, 0xffe9ebee, 6 } }, { "Meris", { F::twin, 0xffc4cad2, 6 } }, { "Strymon", { F::twin, 0xffc4cad2, 5 } }, { "Particle", { F::box, 0xffe6e9ee, 4, true } }, { "Tensor", { F::twin, 0xffe6e9ee, 5, true } }, { "Count to 5", { F::twin, 0xfff2d35f, 5 } },
        { "BluesBreaker", { F::wedge, 0, 3, true } }, { "Morning Glory", { F::box, 0xffffd873, 3 } }, { "Duke of Tone", { F::box, 0xffa56be6, 3 } }, { "Tumnus", { F::box, 0xffe3b64c, 5 } }, { "AfterShock", { F::box, 0, 4 } }, { "Mk3 Driver", { F::box, 0, 3 } }, { "JB-2", { F::compact, 0, 4 } }, { "Blues Disorder", { F::box, 0xff6f8dff, 3, true } }, { "Super Phat", { F::box, 0xff3b7bff, 3 } }, { "Oceans 11", { F::box, 0, 5 } }, { "Polara", { F::twin, 0, 4 } }, { "Ventris", { F::twin, 0, 6 } }, { "Cathedral", { F::muff, 0xffe0e3e7, 6 } }, { "Deep Freeze", { F::box, 0, 3 } }, { "Deep Impact", { F::twin, 0xffb0bccb, 3 } }, { "UniBass", { F::twin, 0xffb0bccb, 4 } }, { "Meatbox", { F::box, 0, 4 } }, { "Bass Octave Deluxe", { F::box, 0xff8fb3d9, 3 } }, { "Micro Synthesizer", { F::sliders, 0xffe0e3e7, 6 } }, { "C4 Synth", { F::box, 0, 4 } }, { "Filter Twin", { F::box, 0xffe6e9ee, 3, true } }, { "Bassballs", { F::muff, 0xffe0e3e7, 2 } }, { "Spectrum", { F::box, 0, 4 } }, { "Ultrawave", { F::box, 0, 4 } }, { "Bass Compressor", { F::box, 0, 4 } }, { "Attack Decay", { F::box, 0, 4 } }, { "Headrush", { F::twin, 0xffd9505a, 4 } }, { "Phrase Sampler", { F::triple, 0, 1 } },
        { "DX7", { F::synth, 0xff7fd6cf, 3, true } }, { "TB-303", { F::table, 0xffd6dade, 6 } }, { "Minimoog", { F::synth, 0xffd29a63, 6 } }, { "MS-20", { F::synth, 0xffe6e9ee, 6, true } }, { "Prophet-5", { F::synth, 0xffc98a54, 6 } }, { "JUNO-106", { F::synth, 0xffd9dde3, 6, true } }, { "Buchla", { F::rack, 0xff9fb8d6, 4 } }, { "LYRA", { F::table, 0xffe6e9ee, 6, true } }, { "PPG", { F::synth, 0xff5f86e8, 6 } }, { "K5000", { F::synth, 0xffb9c1cc, 4 } }, { "Wavestation", { F::synth, 0xffe6e9ee, 3, true } }, { "D-50", { F::synth, 0xffd9dde3, 2, true } }, { "VL1", { F::synth, 0xffb9c1cc, 3 } }, { "Fairlight", { F::synth, 0xffefe9da, 2 } }, { "GR-MEGA", { F::table, 0xffffb14a, 6, true } },
        { "Whammy", { F::treadle, 0xfff0433f, 0 } }, { "Cry Baby", { F::treadle, 0xfff2f3f5, 0, true } }, { "V846", { F::treadle, 0xffd9dde3, 0 } }, { "V847", { F::treadle, 0xfff2f3f5, 0, true } }, { "RMC1", { F::treadle, 0xfff2f3f5, 0, true } }, { "Boomerang", { F::treadle, 0xffd9b765, 0 } }, { "Colorsound Wah", { F::treadle, 0xffff9440, 0 } }, { "Foot Volume", { F::treadle, 0xffc4cad2, 0 } }, { "Mu-Tron III", { F::wedge, 0xffd0d4da, 3 } }, { "Octave Divider", { F::wedge, 0xffd0d4da, 3 } }, { "Moogerfooger", { F::wedge, 0xffb98a62, 6 } }, { "Filter Factory", { F::rack, 0xffc4cad2, 6 } }, { "FSH-1", { F::wedge, 0xffc4cad2, 2 } }, { "Seek Wah", { F::wide, 0xffe2dcc4, 6 } }, { "POG2", { F::sliders, 0xffe0e3e7, 5 } }, { "M-108", { F::sliders, 0xffcdd2d9, 6 } }, { "Ravish", { F::twin, 0xffe0e3e7, 6 } }, { "OctaBass", { F::box, 0xffcdd2d9, 3 } }, { "GR-700", { F::twin, 0xffb0b8c2, 4 } }, { "X-911", { F::wedge, 0xffc4cad2, 6 } } };
    return r;
}
const std::vector<Row>& amps()
{
    using F = Form; using C = Cloth; static const std::vector<Row> r {
        { "Iridium", { F::twin, 0xffe6e9ee, 6, false, C::plain, "1.....2/..3.4../5.....6" } },      // a pedal that holds three amplifiers
        { "DSL100", { F::head, 0xffe2b957, 10, false, C::plain } }, { "JVM410H", { F::head, 0xffecc873, 28, false, C::plain } }, { "JCM900", { F::head, 0xffcf9f4b, 10, false, C::weave } },
        { "JC-120UT", { F::combo, 0xff9cc3ea, 13, false, C::cones, "oooo.oooooo.ooo" } },
        { "5150III 100 W head", { F::head, 0xfff4f1e6, 18, false, C::plain } }, { "Deluxe Reverb AB763, both", { F::combo, 0xffd3d8df, 9, false, C::lines } }, { "Twin Reverb AB763, both", { F::combo, 0xffd3d8df, 11, false, C::lines } }, { "AC30/6 with Top Boost", { F::combo, 0xffd9814f, 7, false, C::diamonds } }, { "AC15 (1961)", { F::combo, 0xffd9c9a3, 6, false, C::diamonds } },
        { "TSL100", { F::head, 0xffd9d9dc, 26, false, C::plain } }, { "JMP-1", { F::rack, 0xffcf9f4b, 2 } }, { "Major 200 W", { F::head, 0xffe2b957, 6, false, C::weave } }, { "Vintage Modern", { F::head, 0xffd8b25a, 9, false, C::weave } }, { "Valvestate 8100", { F::head, 0xffb9bec6, 13, false, C::plain } },
        { "1962 Bluesbreaker", { F::combo, 0xffd9cdb2, 8, false, C::lines } }, { "1974 18 W", { F::combo, 0xffd9b46a, 6, false, C::plain } }, { "2205 / 2210", { F::head, 0xffeec052, 11, false, C::plain } },
        { "Ecstasy", { F::head, 0xffd9d2bd, 10, false, C::weave } }, { "Rockerverb", { F::head, 0xffff7f22, 9, false, C::weave } }, { "Mark IV", { F::head, 0xffcdb48a, 16, false, C::weave } }, { "three channels", { F::head, 0xffb9c4d2, 20, false, C::lines } },
        { "Dual Showman 6G14-A", { F::head, 0xffeadfbd, 9, false, C::plain, "ooo.ooooo.o" } },
        { "Hot Rod Deluxe", { F::combo, 0xffd3d8df, 8, false, C::lines } }, { "6505+", { F::head, 0xffe6e9ee, 14, true, C::weave } }, { "RG80 / RG100", { F::head, 0xffe2505a, 9, false, C::lines } }, { "Roland JC-40", { F::combo, 0xff9cc3ea, 9, false, C::cones, "o.ooo.oo.ooo" } },
        { "Champ", { F::combo, 0xffe8bd68, 2, false, C::twill } }, { "Bassman 5F6", { F::combo, 0xffe8bd68, 5, false, C::twill } }, { "Deluxe 5C3", { F::combo, 0xffe8bd68, 3, false, C::twill } }, { "5E3", { F::combo, 0xffe8bd68, 3, false, C::twill } }, { "Super Bassman", { F::head, 0xffd3d8df, 5, false, C::lines } }, { "Bassman 100", { F::head, 0xffd3d8df, 5, false, C::lines } }, { "Fender", { F::combo, 0xffd3d8df, 5, false, C::lines } },
        { "Hiwatt", { F::head, 0xfff2f3f5, 6, true, C::weave } }, { "Marshall", { F::head, 0xffeec052, 6, false, C::plain } }, { "Park", { F::head, 0xffd3d8df, 6, false, C::plain } }, { "Vox", { F::combo, 0xffd9814f, 5, false, C::diamonds } }, { "Matchless", { F::combo, 0xffe6e0ce, 5, false, C::plain } }, { "Orange", { F::head, 0xffff7f22, 5, false, C::weave } }, { "Roland", { F::combo, 0xff9cc3ea, 6, false, C::cones } },
        { "Mesa", { F::head, 0xffd3d8df, 6, false, C::weave } }, { "Soldano", { F::head, 0xffe6e9ee, 6, false, C::weave } }, { "Peavey", { F::head, 0xffe6e9ee, 6, true, C::weave } }, { "EVH", { F::head, 0xfff4f1e6, 6, false, C::plain } }, { "Friedman", { F::head, 0xffeec052, 6, true, C::plain } }, { "Bogner", { F::head, 0xffd9d2bd, 6, false, C::weave } }, { "Diezel", { F::head, 0xffc9d0da, 6, true, C::plain } }, { "PRS", { F::head, 0xffd9b277, 5, false, C::plain } }, { "ENGL", { F::head, 0xffd3d8df, 6, true, C::plain } },
        { "SVT", { F::head, 0xff8cc0ea, 6, false, C::lines } }, { "B-15", { F::combo, 0xff8fb0d6, 4, false, C::lines } }, { "Ampeg", { F::head, 0xffc3cad3, 5, false, C::lines } }, { "Acoustic", { F::head, 0xff5b9bff, 5, false, C::plain } }, { "Gallien", { F::head, 0xffd3d8df, 6, true, C::plain } }, { "SWR", { F::head, 0xffd3d8df, 6, true, C::plain } }, { "Aguilar", { F::head, 0xffd3d8df, 5, true, C::plain } }, { "Darkglass", { F::head, 0xffe6e9ee, 6, true, C::plain } }, { "Pearce", { F::head, 0xffd3d8df, 6, true, C::plain } },
        { "Supro", { F::combo, 0xff6f9bf0, 2, false, C::lines } }, { "Silvertone", { F::combo, 0xffb9c1cc, 4, false, C::lines } }, { "Gibson", { F::combo, 0xffc9855a, 3, false, C::twill } }, { "Dr. Z", { F::combo, 0xffe2505a, 4, false, C::plain } }, { "Victory", { F::head, 0xfff0e9d2, 5, false, C::plain } }, { "Sunn", { F::head, 0xffd3d8df, 5, false, C::lines } }, { "Tone King", { F::combo, 0xff56c7bf, 5, false, C::lines } } };
    return r;
}

// Preamplifiers and direct boxes for the bass: racks, a half rack, a long brick, a pedal.
const std::vector<Row>& bassPreamps()
{
    using F = Form; static const std::vector<Row> r {
        { "Sadowsky Outboard", { F::twin, 0xffd9dde3, 3 } }, { "Alembic F-2B", { F::rack, 0xff8d939c, 8, false, Cloth::plain, "1.2.3.4...5.6.7.8" } }, { "Demeter VTBP-201S", { F::rack, 0xffc4cad2, 5, false, Cloth::plain, "1...2.3.4...5" } },
        { "A-Designs REDDI", { F::rack, 0xffe0392f, 1, false, Cloth::plain, "1.....0" } },
        { "Avalon U5", { F::rack, 0xffd3d8df, 2, false, Cloth::plain, "1.......2" } } };
    return r;
}

int coneCount (const String& id) { return id.contains ("810") || id.contains ("610") ? 8 : id.contains ("412") || id.contains ("410") ? 4 : id.contains ("212") || id.contains ("210") ? 2 : 1; }
const Look& lookOf (const mr::EffectInfo& info)
{
    static std::map<std::string, Look> kept; const auto i = kept.find (info.id); if (i != kept.end()) return i->second; auto& l = kept[info.id]; const auto name = text (info.reference); const auto family = theme::familyOf (info.id); const auto hue = light::colour ((light::Hue) hueOf (info.id), 0.80f); const std::string kind = categories()[(size_t) kindOf (info.id).category].id;
    l.colour = hue.getARGB(); if (family == "cab" && ! String (info.id).startsWith ("cab.mic") && kind == "cab") { l.form = Form::cab; l.colour = 0xffd9b277; l.knobs = coneCount (info.id); return l; }
    if (family == "amp" && kind == "bass-amp") for (const auto& r : bassPreamps()) if (name.contains (r.part)) { l = r.look; return l; }
    if (family == "amp") { l = { Form::head, 0xffb9c1cc, 5, false, Cloth::plain }; if (! name.startsWithIgnoreCase ("Line 6") && ! name.startsWithIgnoreCase ("BOSS") && kind == "amp") for (const auto& r : amps()) if (name.contains (r.part)) { l = r.look; break; } return l; }
    // The programs of a multi-effects unit never were boxes: only what is named after a pedal looks like one.
    for (const auto& r : pedals()) if (name.contains (r.part)) { l = r.look; if (l.colour == 0) l.colour = hue.getARGB(); return l; }      // a colour that is not known for certain is that of its kind
    if ((family == "drive" || family == "fuzz") && ! name.startsWithIgnoreCase ("BOSS") && ! name.startsWithIgnoreCase ("Line 6") && name.isNotEmpty()) l = { Form::box, hue.getARGB(), 3 };
    return l;
}
float aspectOf (Form f)
{
    if (f == Form::tower) return 0.54f; if (f == Form::pair) return 0.57f; if (f == Form::faders) return 0.89f;
    switch (f) { case Form::compact: case Form::keys: return 0.64f; case Form::sliders: return 0.86f; case Form::screamer: return 0.62f; case Form::box: return 0.66f; case Form::twin: return 1.12f; case Form::triple: return 1.42f; case Form::wide: return 1.18f; case Form::nine: return 0.62f; case Form::module: return 0.40f; case Form::buttons: return 1.46f; case Form::muff: return 1.02f; case Form::disc: case Form::sign: case Form::cab: return 1.0f; case Form::wedge: return 1.40f; case Form::tape: return 1.40f; case Form::drum: return 1.26f; case Form::treadle: return 1.36f; case Form::rack: return 1.62f; case Form::leslie: return 0.72f; case Form::synth: return 1.56f; case Form::table: return 1.50f; case Form::combo: return 1.02f; case Form::head: return 1.52f; } return 1.0f;
}

// ---- the drawing. One unit is the height. Everything goes into one path; what lies inside something else is a hole.
struct Pen
{
    bool line = false;      // a black device, only its outlines
    Path p; std::vector<Rectangle<float>> knobs; explicit Pen() { p.setUsingNonZeroWinding (false); }
    void box (float x, float y, float w, float h, float r) { p.addPath (theme::smooth ({ x, y, w, h }, r)); }
    void block (float x, float y, float w, float h, float r) { p.addRoundedRectangle (x, y, w, h, r); }
    void disc (float x, float y, float d) { p.addEllipse (x - d * 0.5f, y - d * 0.5f, d, d); }
    void knob (float x, float y, float d) { disc (x, y, d); knobs.push_back (Rectangle<float> (d, d).withCentre ({ x, y })); }
    void foot (float x, float y, float d) { disc (x, y, d); if (! line) disc (x, y, d * 0.52f); }
    // n knobs in one row or two, filling a field.
    void row (int n, Rectangle<float> a, float most) { if (n <= 0) return; const int rows = n > 4 ? 2 : 1, cols = (n + rows - 1) / rows; const float d = jmin (most, a.getWidth() / (float) cols * 0.74f, a.getHeight() / (float) rows * 0.80f); for (int i = 0; i < n; ++i) { const int r = i / cols, inRow = jmin (cols, n - r * cols); const float step = jmin (a.getWidth() / (float) cols, d * 1.9f); knob (a.getCentreX() + step * ((float) (i % cols) - 0.5f * (float) (inRow - 1)), a.getY() + a.getHeight() * ((float) r + 0.5f) / (float) rows, d); } }
    // Knobs at places of their own, in the order of the numbers.
    void places (const char* map, Rectangle<float> a, float most)
    {
        const auto rows = StringArray::fromTokens (map, "/", ""); int cols = 1; for (const auto& r : rows) cols = jmax (cols, r.length()); const float d = jmin (most, a.getHeight() / (float) rows.size() * 0.86f);
        for (int n = 1; n < 10; ++n) for (int r = 0; r < rows.size(); ++r) if (const int c = rows[r].indexOfChar ((juce_wchar) ('0' + n)); c >= 0) knob (a.getX() + d * 0.5f + (a.getWidth() - d) * (float) c / (float) jmax (1, cols - 1), a.getY() + a.getHeight() * ((float) r + 0.5f) / (float) rows.size(), d);
        for (int r = 0; r < rows.size(); ++r) if (const int c = rows[r].indexOfChar ('0'); c >= 0) disc (a.getX() + d * 0.5f + (a.getWidth() - d) * (float) c / (float) jmax (1, cols - 1), a.getY() + a.getHeight() * ((float) r + 0.5f) / (float) rows.size(), d);   // 0: a dial that chooses, without a needle
    }
    void slot (Point<float> a, Point<float> b, float w) { Path q; q.startNewSubPath (a); q.lineTo (b); Path o; PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (o, q); p.addPath (o); }
};
void cloth (Pen& k, Rectangle<float> a, Cloth c)
{
    // The opening, and what is stretched over it. A plain one stays closed.
    if (c == Cloth::plain) { k.box (a.getX(), a.getY(), a.getWidth(), a.getHeight(), 0.05f); if (k.line) return; const auto in = a.reduced (0.055f); k.box (in.getX(), in.getY(), in.getWidth(), in.getHeight(), 0.03f); return; }
    k.box (a.getX(), a.getY(), a.getWidth(), a.getHeight(), 0.05f); const auto in = a.reduced (0.05f, 0.05f);
    if (c == Cloth::lines) { const int n = jmax (4, roundToInt (in.getWidth() / 0.105f)); for (int i = 0; i < n; ++i) k.block (in.getX() + (in.getWidth() - 0.05f) * (float) i / (float) (n - 1), in.getY(), 0.05f, in.getHeight(), 0.02f); }
    else if (c == Cloth::cones) { const float d = jmin (in.getWidth() * 0.47f, in.getHeight()); for (const float x : { 0.25f, 0.75f }) { k.disc (in.getX() + in.getWidth() * x, in.getCentreY(), d); k.disc (in.getX() + in.getWidth() * x, in.getCentreY(), d * 0.46f); } }
    else
    {
        const float step = c == Cloth::weave ? 0.118f : 0.165f, d = c == Cloth::weave ? 0.062f : 0.115f; int row = 0; for (float y = in.getY() + d * 0.5f; y <= in.getBottom() - d * 0.4f; y += step * (c == Cloth::diamonds ? 0.62f : c == Cloth::weave ? 0.86f : 0.9f), ++row) for (float x = in.getX() + d * 0.5f + (c != Cloth::weave && row % 2 == 1 ? step * 0.5f : 0.0f); x <= in.getRight() - d * 0.4f; x += step)
        {
            if (c == Cloth::weave) k.p.addRectangle (x - d * 0.5f, y - d * 0.5f, d, d); else if (c == Cloth::diamonds) k.p.addQuadrilateral (x, y - d * 0.62f, x + d * 0.62f, y, x, y + d * 0.62f, x - d * 0.62f, y); else k.p.addQuadrilateral (x - d * 0.20f, y + d * 0.55f, x + d * 0.16f, y + d * 0.55f, x + d * 0.62f, y - d * 0.55f, x + d * 0.26f, y - d * 0.55f);
        }
    }
}
void sign (Pen& k, const std::string& c)
{
    k.box (0, 0, 1, 1, 0.26f); const float w = 0.085f;
    if (c == "delay") { const float t[] { 0.52f, 0.38f, 0.26f, 0.16f }; for (int i = 0; i < 4; ++i) k.block (0.215f + 0.16f * (float) i, 0.5f - t[i] * 0.5f, w, t[i], w * 0.5f); return; }
    if (c == "reverb") { for (int i = 0; i < 3; ++i) { const float r = 0.15f + 0.17f * (float) i; Path q, o; q.addCentredArc (0.24f, 0.5f, r, r, 0, 0.72f, 2.42f, true); PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (o, q); k.p.addPath (o); } return; }
    if (c == "modulation") { Path q, o; for (int i = 0; i <= 32; ++i) { const float u = (float) i / 32.0f; const Point<float> at (0.19f + 0.62f * u, 0.5f - 0.17f * std::sin (u * MathConstants<float>::twoPi * 1.5f)); if (i == 0) q.startNewSubPath (at); else q.lineTo (at); } PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (o, q); k.p.addPath (o); return; }
    if (c == "eq") { const float y[] { 0.60f, 0.38f, 0.52f }; for (int i = 0; i < 3; ++i) { const float x = 0.27f + 0.23f * (float) i; k.block (x - 0.03f, 0.22f, 0.06f, y[i] - 0.22f - 0.095f, 0.03f); k.disc (x, y[i], 0.15f); k.block (x - 0.03f, y[i] + 0.095f, 0.06f, 0.78f - y[i] - 0.095f, 0.03f); } return; }
    if (c == "filter" || c == "wah" || c == "ir") { Path q, o; q.startNewSubPath (0.19f, 0.56f); q.cubicTo (0.38f, 0.56f, 0.38f, 0.27f, 0.51f, 0.27f); q.cubicTo (0.64f, 0.27f, 0.62f, 0.74f, 0.81f, 0.74f); PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (o, q); k.p.addPath (o); return; }
    if (c == "compressor") { k.block (0.22f, 0.22f, 0.56f, w, w * 0.5f); k.block (0.22f, 0.695f, 0.56f, w, w * 0.5f); k.block (0.34f, 0.40f, 0.32f, 0.20f, 0.05f); return; }
    if (c == "gate") { k.block (0.24f, 0.22f, w, 0.56f, w * 0.5f); k.block (0.675f, 0.22f, w, 0.56f, w * 0.5f); k.block (0.41f, 0.41f, 0.18f, 0.18f, 0.05f); return; }
    if (c == "pitch") { k.slot ({ 0.29f, 0.70f }, { 0.29f, 0.32f }, w); k.slot ({ 0.71f, 0.30f }, { 0.71f, 0.68f }, w); k.p.addTriangle (0.15f, 0.36f, 0.43f, 0.36f, 0.29f, 0.17f); k.p.addTriangle (0.57f, 0.64f, 0.85f, 0.64f, 0.71f, 0.83f); k.p.setUsingNonZeroWinding (false); return; }
    if (c == "synth" || c == "simulator") { Path q, o; q.startNewSubPath (0.18f, 0.66f); q.lineTo (0.34f, 0.34f); q.lineTo (0.34f, 0.66f); q.lineTo (0.50f, 0.34f); q.lineTo (0.50f, 0.66f); q.lineTo (0.66f, 0.34f); q.lineTo (0.66f, 0.66f); q.lineTo (0.82f, 0.34f); PathStrokeType (0.07f, PathStrokeType::mitered, PathStrokeType::rounded).createStrokedPath (o, q); o.setUsingNonZeroWinding (true); k.p.addPath (o); return; }
    if (c == "mic" || c == "vocal") { k.block (0.385f, 0.18f, 0.23f, 0.40f, 0.115f); Path q, o; q.addCentredArc (0.5f, 0.46f, 0.21f, 0.21f, 0, 1.75f, 4.53f, true); q.startNewSubPath (0.5f, 0.70f); q.lineTo (0.5f, 0.80f); PathStrokeType (0.065f, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (o, q); k.p.addPath (o); return; }
    if (c == "grain") { for (int i = 0; i < 9; ++i) k.disc (0.27f + 0.23f * (float) (i % 3), 0.27f + 0.23f * (float) (i / 3), 0.07f + 0.035f * (float) ((i * 5) % 4)); return; }
    if (c == "texture") { for (const float x : { 0.32f, 0.68f }) { k.disc (x, 0.46f, 0.24f); k.disc (x, 0.46f, 0.08f); } k.block (0.26f, 0.68f, 0.48f, 0.07f, 0.035f); return; }
    if (c == "nam") { for (int i = 0; i < 3; ++i) k.disc (0.27f, 0.27f + 0.23f * (float) i, 0.13f); k.disc (0.72f, 0.5f, 0.17f); for (int i = 0; i < 3; ++i) k.slot ({ 0.37f, 0.27f + 0.23f * (float) i }, { 0.60f, 0.43f + 0.07f * (float) i }, 0.045f); return; }
    if (c == "boost" || c == "overdrive" || c == "distortion" || c == "fuzz") { Path q, o; q.startNewSubPath (0.17f, 0.68f); q.cubicTo (0.24f, 0.68f, 0.26f, 0.32f, 0.33f, 0.32f); q.lineTo (0.45f, 0.32f); q.cubicTo (0.54f, 0.32f, 0.48f, 0.68f, 0.57f, 0.68f); q.lineTo (0.69f, 0.68f); q.cubicTo (0.76f, 0.68f, 0.76f, 0.32f, 0.83f, 0.32f); PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (o, q); k.p.addPath (o); return; }
    if (c == "instrument") { k.block (0.20f, 0.24f, 0.60f, 0.52f, 0.05f); for (int i = 0; i < 3; ++i) { Path w1; w1.addRoundedRectangle (0.225f + 0.187f * (float) i, 0.265f, 0.162f, 0.47f, 0.02f); k.p.addPath (w1); } for (const float x : { 0.399f, 0.586f }) { Path b; b.addRectangle (x - 0.055f, 0.265f, 0.043f, 0.27f); k.p.addPath (b); Path c2; c2.addRectangle (x + 0.013f, 0.265f, 0.042f, 0.27f); k.p.addPath (c2); } return; }
    if (c == "amp") { for (int i = 0; i < 4; ++i) k.disc (0.26f + 0.16f * (float) i, 0.30f, 0.10f); k.block (0.20f, 0.44f, 0.60f, 0.36f, 0.06f); for (int i = 0; i < 4; ++i) k.block (0.265f + 0.13f * (float) i, 0.50f, 0.075f, 0.24f, 0.02f); return; }
    if (c == "cab") { k.disc (0.5f, 0.5f, 0.62f); k.disc (0.5f, 0.5f, 0.43f); k.disc (0.5f, 0.5f, 0.16f); return; }
    k.block (0.22f, 0.45f, 0.56f, 0.10f, 0.05f);                                                          // volume and the rest: a level
}
Pen drawn (const Look& l, const mr::EffectInfo& info, float tilt)
{
    Pen k; k.line = l.line; const float w = aspectOf (l.form); using R = Rectangle<float>; const auto under = [&] (float gap) { return R (0.06f, gap, w - 0.12f, 0.34f); };
    if (l.form == Form::combo && l.places != nullptr)                                                      // one strip of small dials in groups, one letter each
    {
        const String map (l.places); const float step = (w - 0.20f) / (float) (map.length() - 1); k.block (w * 0.5f - 0.16f, 0, 0.32f, 0.045f, 0.022f); k.box (0, 0.075f, w, 0.925f, 0.10f);
        for (int i = 0; i < map.length(); ++i) if (map[i] != '.') k.knob (0.10f + step * (float) i, 0.215f, step * 0.86f);
        cloth (k, { 0.09f, 0.33f, w - 0.18f, 0.58f }, l.cloth); return k;
    }
    switch (l.form)
    {
        case Form::sign:     sign (k, signOfKind (info.id)); break;
        case Form::compact: case Form::sliders: case Form::keys:
            k.box (0, 0, w, 0.49f, 0.085f); k.box (0, 0.545f, w, 0.455f, 0.085f); k.block (0.085f, 0.63f, w - 0.17f, 0.285f, 0.03f); if (! l.line) k.block (0.13f, 0.675f, w - 0.26f, 0.195f, 0.015f);
            if (l.form == Form::compact) k.row (l.knobs, { 0.03f, l.knobs > 4 ? 0.04f : 0.07f, w - 0.06f, l.knobs > 4 ? 0.42f : 0.34f }, 0.185f); else for (int i = 0; i < l.knobs; ++i) { const float x = 0.10f + (w - 0.20f) * ((float) i + 0.5f) / (float) l.knobs; if (l.form == Form::keys) k.block (x - 0.04f, 0.15f, 0.08f, 0.19f, 0.03f); else { const float y = 0.17f + 0.13f * (float) ((i * 3) % 4) / 3.0f; k.block (x - 0.015f, 0.08f, 0.03f, 0.33f, 0.015f); k.block (x - 0.05f, y, 0.10f, 0.06f, 0.02f); } } break;
        case Form::screamer: { k.box (0, 0, w, 1, 0.10f); const float d = 0.185f; k.knob (w * 0.25f, 0.30f, d); k.knob (w * 0.5f, 0.155f, d * 0.72f); k.knob (w * 0.75f, 0.30f, d); k.block (w * 0.5f - 0.155f, 0.60f, 0.31f, 0.29f, 0.05f); k.block (w * 0.5f - 0.10f, 0.655f, 0.20f, 0.18f, 0.025f); break; }
        case Form::nine:     k.box (0, 0, w, 1, 0.10f); if (l.knobs > 2) for (int i = 0; i < 4; ++i) k.knob (w * (i % 2 ? 0.74f : 0.26f), i < 2 ? 0.145f : 0.395f, 0.175f); else k.row (2, { 0.05f, 0.12f, w - 0.10f, 0.32f }, 0.19f); k.block (w * 0.5f - 0.155f, 0.60f, 0.31f, 0.29f, 0.05f); k.block (w * 0.5f - 0.10f, 0.655f, 0.20f, 0.18f, 0.025f); break;
        case Form::buttons:  k.box (0, 0.10f, w, 0.80f, 0.10f); k.block (0.12f, 0.20f, w - 0.24f, 0.10f, 0.03f); for (int i = 0; i < 3; ++i) k.block (0.12f + (w - 0.24f) * ((float) i + 0.08f) / 3.0f, 0.42f, (w - 0.24f) / 3.0f * 0.84f, 0.34f, 0.05f); break;
        case Form::box:      k.box (0, 0, w, 1, 0.13f); if (l.places != nullptr) k.places (l.places, { 0.07f, 0.09f, w - 0.14f, 0.46f }, 0.155f); else if (l.knobs == 1) k.knob (w * 0.5f, 0.27f, 0.30f); else k.row (l.knobs, under (l.knobs > 4 ? 0.10f : 0.09f).withHeight (l.knobs > 4 ? 0.46f : 0.34f), l.knobs == 2 ? 0.22f : 0.165f); k.foot (w * 0.5f, 0.80f, 0.20f); break;
        case Form::wide:     k.box (0, 0, w, 1, 0.13f); if (l.places != nullptr) k.places (l.places, { 0.10f, 0.08f, w - 0.20f, 0.52f }, 0.19f); else k.row (l.knobs, { 0.07f, 0.09f, w - 0.14f, l.knobs > 4 ? 0.48f : 0.38f }, 0.26f); k.foot (w * 0.5f, 0.79f, 0.21f); break;
        case Form::module:   { k.box (0, 0, w, 1, 0.05f); const float x = w * 0.5f; k.disc (x, 0.125f, 0.17f); k.disc (x, 0.125f, 0.07f); k.knob (x, 0.305f, 0.13f); for (const float y : { 0.475f, 0.665f }) { k.disc (x, y, 0.175f); k.disc (x, y, 0.145f); k.knob (x, y, 0.11f); } k.disc (x, 0.825f, 0.11f); for (const float at : { 0.30f, 0.70f }) k.block (w * at - 0.03f, 0.915f, 0.06f, 0.045f, 0.01f); break; }
        case Form::tower:    k.box (0, 0, w, 1, 0.07f); k.places (l.places != nullptr ? l.places : "1.2.3/4.5.6", { 0.055f, 0.055f, w - 0.11f, 0.36f }, 0.125f); k.block (0.07f, 0.565f, w - 0.14f, 0.145f, 0.03f); for (const float x : { 0.25f, 0.75f }) k.foot (w * x, 0.86f, 0.15f); break;
        case Form::pair:     k.box (0, 0, w, 1, 0.07f); k.places (l.places != nullptr ? l.places : "1.2.3/4.5.6", { 0.055f, 0.06f, w - 0.11f, 0.40f }, 0.13f); for (const float x : { 0.25f, 0.75f }) k.foot (w * x, 0.85f, 0.15f); break;
        case Form::faders:   k.box (0, 0, w, 1, 0.06f); for (int i = 0; i < l.knobs; ++i) { const float x = 0.12f + (w - 0.24f) * (float) i / (float) jmax (1, l.knobs - 1), y = 0.15f + 0.17f * (float) ((i * 5 + 2) % 6) / 5.0f; k.block (x - 0.013f, 0.085f, 0.026f, 0.36f, 0.013f); k.block (x - 0.045f, y, 0.09f, 0.055f, 0.012f); }
                             for (int i = 0; i < 5; ++i) k.disc (0.13f + (w - 0.26f) * (float) i / 4.0f, 0.585f, 0.085f); k.block (w * 0.5f - 0.05f, 0.745f, 0.10f, 0.13f, 0.02f); for (const float x : { 0.17f, 0.83f }) k.foot (w * x, 0.82f, 0.17f); break;
        case Form::muff:     k.box (0, 0, w, 1, 0.09f); if (l.knobs == 1) k.knob (w * 0.5f, 0.30f, 0.36f); else k.row (l.knobs, { 0.06f, 0.08f, w - 0.12f, l.knobs > 4 ? 0.52f : 0.40f }, 0.27f); k.foot (w * 0.5f, 0.80f, 0.22f); break;
        case Form::twin:     k.box (0, 0, w, 1, 0.13f); if (l.places != nullptr) k.places (l.places, { 0.08f, 0.08f, w - 0.16f, 0.50f }, 0.165f); else k.row (l.knobs, { 0.08f, 0.09f, w - 0.16f, 0.48f }, 0.20f); for (const float x : { 0.26f, 0.74f }) k.foot (w * x, 0.79f, 0.20f); break;
        case Form::triple:   k.box (0, 0, w, 1, 0.13f); k.row (l.knobs, { 0.10f, 0.09f, w - 0.20f, 0.48f }, 0.20f); for (const float x : { 0.19f, 0.5f, 0.81f }) k.foot (w * x, 0.79f, 0.20f); break;
        case Form::disc:     k.disc (0.5f, 0.5f, 1.0f); k.knob (0.33f, 0.36f, 0.20f); k.knob (0.67f, 0.36f, 0.20f); k.foot (0.5f, 0.71f, 0.23f); break;
        case Form::wedge:    k.box (0, 0.08f, w, 0.84f, 0.12f); k.row (l.knobs, { 0.09f, 0.16f, w - 0.18f, l.knobs > 4 ? 0.46f : 0.34f }, 0.22f); k.foot (w - 0.24f, 0.74f, 0.20f); k.block (0.12f, 0.715f, 0.48f, 0.055f, 0.027f); break;
        case Form::tape:     k.box (0, 0.06f, w, 0.88f, 0.12f); for (const float x : { 0.30f, 0.70f }) { k.disc (w * x, 0.35f, 0.34f); k.disc (w * x, 0.35f, 0.13f); } k.row (l.knobs, { 0.12f, 0.62f, w - 0.24f, 0.22f }, 0.15f); break;
        case Form::drum:     k.box (0, 0.02f, w, 0.96f, 0.12f); k.disc (w * 0.5f, 0.38f, 0.56f); k.disc (w * 0.5f, 0.38f, 0.40f); k.disc (w * 0.5f, 0.38f, 0.10f); k.row (l.knobs, { 0.12f, 0.72f, w - 0.24f, 0.20f }, 0.14f); break;
        case Form::treadle:  { k.p.setUsingNonZeroWinding (true); k.block (0, 0.80f, w, 0.15f, 0.06f); k.p.addTriangle (w * 0.5f - 0.17f, 0.80f, w * 0.5f + 0.17f, 0.80f, w * 0.5f, 0.52f); Path q; q.addPath (theme::smooth ({ -0.60f, -0.085f, 1.20f, 0.17f }, 0.06f)); k.p.addPath (q, AffineTransform::rotation (-0.30f + 0.42f * tilt).translated (w * 0.5f, 0.47f)); break; }
        case Form::rack:     k.box (0, 0.20f, w, 0.60f, 0.07f); for (const float x : { 0.055f, w - 0.055f }) for (const float y : { 0.32f, 0.68f }) k.disc (x, y, 0.045f);
                             if (l.places != nullptr) { k.places (l.places, { 0.17f, 0.30f, w - 0.34f, 0.40f }, l.knobs > 5 ? 0.115f : l.knobs > 2 ? 0.17f : 0.28f); if (l.knobs == 2) k.p.addEllipse (w * 0.5f - 0.25f, 0.33f, 0.50f, 0.34f); break; }     // knobs where they are; an oval between two
                             if (l.knobs <= 2) { k.knob (0.33f, 0.5f, 0.27f); k.knob (w - 0.33f, 0.5f, 0.27f); k.block (w * 0.5f - 0.24f, 0.30f, 0.48f, 0.40f, 0.04f); k.slot ({ w * 0.5f, 0.65f }, { w * 0.5f - 0.14f + 0.26f * tilt, 0.38f }, l.line ? 0.004f : 0.045f); } else { k.block (0.15f, 0.33f, 0.50f, 0.34f, 0.04f); k.row (jmin (4, l.knobs), { 0.72f, 0.34f, w - 0.84f, 0.32f }, 0.15f); } break;
        case Form::synth:    { k.box (0, 0.10f, w, 0.80f, 0.08f); k.row (jmin (6, l.knobs), { 0.10f, 0.15f, w - 0.20f, l.knobs > 4 ? 0.32f : 0.26f }, 0.13f); const float y = 0.53f, h = 0.29f, each = (w - 0.16f) / 10.0f; k.block (0.07f, y - 0.01f, w - 0.14f, h + 0.02f, 0.02f); if (l.line) for (int i = 1; i < 7; ++i) { const float x = 0.07f + (w - 0.14f) * (float) i / 7.0f; k.p.startNewSubPath (x, y + h * (i % 7 == 3 ? 0.0f : 0.42f)); k.p.lineTo (x, y + h); } else for (int i = 0; i < 10; ++i) { const bool gap = i % 7 == 2 || i % 7 == 6 || i == 9; Path key, black; key.addRectangle (0.08f + each * (float) i + 0.008f, y, each - 0.016f, h); k.p.addPath (key); if (! gap) { black.addRectangle (0.08f + each * ((float) i + 0.70f), y, each * 0.30f - 0.008f, h * 0.58f); k.p.addPath (black); } if (i > 0 && ! ((i - 1) % 7 == 2 || (i - 1) % 7 == 6)) { Path b2; b2.addRectangle (0.08f + each * (float) i + 0.008f, y, each * 0.30f - 0.008f, h * 0.58f); k.p.addPath (b2); } } break; }
        case Form::table:    k.box (0, 0.14f, w, 0.72f, 0.09f); k.row (jmin (6, l.knobs), { 0.10f, 0.19f, w - 0.20f, 0.32f }, 0.15f); for (int i = 0; i < 8; ++i) k.block (0.11f + (w - 0.22f) * ((float) i + 0.12f) / 8.0f, 0.60f, (w - 0.22f) / 8.0f * 0.76f, 0.16f, 0.025f); break;
        case Form::leslie:   k.box (0, 0, w, 1, 0.08f); for (int j = 0; j < 2; ++j) for (int i = 0; i < 4; ++i) k.block (0.10f, (j == 0 ? 0.10f : 0.56f) + 0.095f * (float) i, w - 0.20f, 0.05f, 0.025f); break;
        case Form::combo:    { k.block (w * 0.5f - 0.16f, 0, 0.32f, 0.045f, 0.022f); k.box (0, 0.075f, w, 0.925f, 0.10f); if (l.knobs > 5 && l.cloth != Cloth::cones) for (int i = 0; i < l.knobs; ++i) k.knob (0.12f + (w - 0.24f) * (float) i / (float) (l.knobs - 1), 0.225f, jmin (0.095f, 0.56f / (float) l.knobs)); else k.row (jmin (4, l.knobs), { 0.08f, 0.12f, w - 0.16f, 0.20f }, 0.115f); cloth (k, { 0.09f, 0.36f, w - 0.18f, 0.55f }, l.cloth); if (l.cloth == Cloth::plain) k.disc (w * 0.5f, 0.635f, 0.30f); break; }
        case Form::head:     { k.block (w * 0.5f - 0.19f, 0.10f, 0.38f, 0.045f, 0.022f); k.box (0, 0.175f, w, 0.72f, 0.10f); cloth (k, { 0.09f, 0.255f, w - 0.18f, 0.27f }, l.cloth); if (l.cloth == Cloth::plain && ! l.line) k.block (0.24f, 0.375f, 0.36f, 0.04f, 0.02f); if (l.knobs > 6) { const int rows = l.knobs > 10 ? 2 : 1, cols = (l.knobs + rows - 1) / rows; for (int i = 0; i < l.knobs; ++i) k.knob (0.14f + (w - 0.28f) * (float) (i % cols) / (float) (cols - 1), rows == 1 ? 0.715f : i < cols ? 0.645f : 0.785f, rows == 1 ? 0.080f : 0.070f); break; } const int n = jmin (6, l.knobs); const float d = 0.125f; for (int i = 0; i < n; ++i) k.knob (0.20f + (w - 0.40f) * (float) i / (float) jmax (1, n - 1), 0.715f, d); break; }
        case Form::cab:      { k.box (0, 0, 1, 1, 0.10f); const auto cone = [&] (float x, float y, float d) { k.disc (x, y, d); k.disc (x, y, d * 0.70f); k.disc (x, y, d * 0.26f); }; if (l.knobs == 1) cone (0.5f, 0.5f, 0.74f); else if (l.knobs == 2) { for (const float x : { 0.275f, 0.725f }) cone (x, 0.5f, 0.40f); } else if (l.knobs == 4) { for (int i = 0; i < 4; ++i) cone (i % 2 ? 0.715f : 0.285f, i / 2 ? 0.715f : 0.285f, 0.38f); } else for (int i = 0; i < 8; ++i) { const float x = i % 2 ? 0.64f : 0.36f, y = 0.15f + 0.233f * (float) (i / 2); k.disc (x, y, 0.20f); k.disc (x, y, 0.07f); } break; }
    }
    return k;
}
// What fits into the place, in the colour of the device: filled, or in line when the device is black.
void put (Graphics& g, Rectangle<float> a, const mr::EffectInfo& info, float alpha, const Context* now)
{
    const auto& l = lookOf (info); const float w = aspectOf (l.form), scale = jmin (a.getHeight(), a.getWidth() / w); float tilt = 0.45f; if (now != nullptr || true) if (const auto& r = Reaction::readsOf (info); now != nullptr && r.main >= 0) tilt = partOf (info.params[(size_t) r.main], now->get (r.main)); const auto k = drawn (l, info, tilt); const auto place = AffineTransform::scale (scale).translated (a.getX(), a.getCentreY() - scale * 0.5f); const auto colour = Colour (l.colour).withMultipliedAlpha (alpha); g.setColour (colour);
    if (l.line) { const float pen = jmax (1.3f, scale * 0.042f); auto in = place; in = AffineTransform::scale ((scale * w - pen) / (scale * w), (scale - pen) / scale).followedBy (AffineTransform::translation (pen * 0.5f / scale, pen * 0.5f / scale)).followedBy (place); g.strokePath (k.p, PathStrokeType (pen, PathStrokeType::curved, PathStrokeType::rounded), in); } else g.fillPath (k.p, place);
    if (now == nullptr || scale < 56.0f) return;
    // The needles, in the order of the original's knobs.
    std::vector<int> dials; for (int i = 0; i < (int) info.params.size(); ++i) if (isDial (info.params[(size_t) i])) dials.push_back (i);
    for (size_t i = 0; i < k.knobs.size() && i < dials.size(); ++i) { const auto& s = info.params[(size_t) dials[i]]; const auto c = k.knobs[i].getCentre().transformedBy (place); const float r = k.knobs[i].getWidth() * scale * 0.5f, at = MathConstants<float>::pi * (-0.75f + 1.5f * partOf (s, now->get (dials[i]))); g.drawLine ({ c.getPointOnCircumference (r * 0.10f, at), c.getPointOnCircumference (r * 0.74f, at) }, jmax (1.4f, r * 0.24f)); }
}
} // namespace

void signOf (Graphics& g, Rectangle<float> a, const std::string& category, float alpha)
{
    Pen k; sign (k, category); const float d = jmin (a.getWidth(), a.getHeight()); g.setColour (light::colour ((light::Hue) hueOfCategory (category), 0.80f).withMultipliedAlpha (alpha)); g.fillPath (k.p, AffineTransform::scale (d).translated (a.getCentreX() - d * 0.5f, a.getCentreY() - d * 0.5f));
}
float portraitAspect (const mr::EffectInfo& info) { return aspectOf (lookOf (info).form); }
void portrait (Graphics& g, Rectangle<float> a, const Context& c, float alpha) { put (g, a, c.info(), alpha, &c); }
void miniature (Graphics& g, Rectangle<float> a, const mr::EffectInfo& info, float alpha)
{
    // Made once per size: lists and the chain show many of them.
    const float scale = jlimit (1.0f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor()); const int w = jmax (1, roundToInt (a.getWidth() * scale)), h = jmax (1, roundToInt (a.getHeight() * scale)); static std::map<String, Image> kept; if (kept.size() > 900) kept.clear(); auto& im = kept[String (info.id) + "/" + String (w) + "x" + String (h)];
    if (im.isNull()) { im = Image (Image::ARGB, w, h, true); Graphics b (im); b.addTransform (AffineTransform::scale (scale)); put (b, a.withZeroOrigin(), info, 1.0f, nullptr); } g.setOpacity (alpha); g.drawImage (im, a); g.setOpacity (1.0f);
}
} // namespace device
