#pragma once
// What the family knows about drivers, boxes and microphones. Plain numbers only;
// where each of them comes from, and how sure it is, stands under the same key in
// research/specs/cab.json. Nothing in here was measured with an impulse response.

#include "../../core/Effect.h"

#include <span>
#include <string_view>

namespace mr::cab
{
struct Point { float hz, db; };

// One break-up mode of a cone, as a peaking section.
struct Mode { float hz, q, db; };

// How sure the numbers of a driver are; the note of a block says so in words.
enum class Origin
{
    published,  // values and curve from the maker
    scaled,     // resonance and curve from the maker; Q and compliance taken from a user's
                // measurement of a related driver and scaled by resonance and sensitivity
    partly,     // some values belong to a sister model or are assumed
    estimated,  // no public data; our own description after what is said about the driver
    own         // a neutral driver of our own, stands for no product
};

struct Driver
{
    const char* key;
    double area;                    // effective cone area, cm2
    double resonance;               // in free air, Hz
    double resistance;              // of the voice coil, ohm
    double qMechanical, qElectrical;
    double compliance;              // as a volume of air, litres
    double coil;                    // voice coil diameter, mm
    double impedance;               // nominal, ohm
    double upper, order;            // upper limit of the cone in Hz, and how steep it is
    std::span<const Mode> modes;
    Origin origin;
};

struct Microphone
{
    const char* key;
    const char* name;               // as shown in the choice list
    double pressure;                // share of pressure in the pattern: 1 omni, 0.5 cardioid, 0 figure of eight
    double curveAt;                 // distance at which the curve was published, m
    double depth;                   // from the grille to the capsule, m
    double diaphragm;               // diameter, mm; 0 for a ribbon
    double ribbon;                  // width, mm; 0 for a diaphragm
    double body;                    // how much larger the housing makes the diaphragm
    double proximity;               // 1 for a plain gradient microphone, less where the maker prevents the effect
    std::span<const Point> curve;   // on axis, dB against 1 kHz; empty for a flat one
};

std::span<const Driver>     drivers() noexcept;
std::span<const Microphone> microphones() noexcept;   // in the order of the choice list

// The entry with that key. A wrong key is a mistake in a table of this family and
// ends the program at start-up, before any sound.
const Driver& driver (std::string_view key);
int microphone (std::string_view key);

enum class Box { open, closed, vented, folded };

// One cabinet. Lengths in millimetres, except where noted.
struct Cabinet
{
    const char* id = "";
    const char* name = "";
    const char* reference = "";
    const char* note = "";          // what is special about this one; the common part is added

    Box box = Box::closed;
    const char* driver = "";
    double resonance = 0.0, upper = 0.0, compliance = 0.0; // instead of the driver's own value; 0 keeps it
    int columns = 1, rows = 1;
    double frame = 309.0;           // outside diameter of the driver
    double width = 0.0, height = 0.0, depth = 0.0;
    double chassis = 0.0;           // height taken by an amplifier in the same box
    double litres = 0.0;            // inside volume for all drivers together
    int sections = 1;               // chambers, or cabinets, one above the other with a wall between them
    double tuning = 0.0;            // of the port, Hz
    double openness = 0.0;          // of the back, 0 to 1
    bool rearPort = false;
    bool lined = false;             // bass cabinets are lined with wadding, guitar cabinets are not
    double panel = 18.0;
    bool particleBoard = false;     // else birch plywood
    bool brace = false;             // between front and back
    bool frontLoaded = false;
    double grille = 0.03;           // from the grille to the cone, metres

    double hornFrom = 0.0;          // crossover in Hz; 0 for a cabinet without a horn
    double hornAt = 0.0;            // distance from the driver with the microphone, metres
    double hornSign = 1.0;
    double pathLength = 0.0, pathFrom = 0.0, pathTo = 0.0; // folded horn: metres, Hz, Hz

    // A second type of driver in the same box, or a second shape of the front.
    const char* otherDriver = "";
    const char* option[2] { nullptr, nullptr }; // names of the two, "Both" is added
    int optionDefault = 0;
    bool angledFront = false;

    const char* microphone = "m57"; // default
    double distance = 5.0;          // default, cm
    double level = 0.0;             // default of the Level control, dB; see Docs/cab-engine.md

    // Its construction, see Kinds.h. add() fills this in; without it there is only what Model.cpp
    // holds: a piston in a box.
    const struct Body* body = nullptr;
};
} // namespace mr::cab
