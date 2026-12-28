#pragma once
// Preamplifiers, DI boxes and channel strips without a public drawing, as data: a path of
// elements in signal order. The tables (PathTables.cpp) are written by
// scripts/amp-path-tables.js from research/specs/amp.json; the functions here only make
// those tables readable. Voltages are real ones: digital full scale is 4.36 V.

#include "Model.h"

#include <memory>

namespace mr::amp::path
{
enum class Kind : unsigned char
{
    gain,
    peak, lowShelf, highShelf,            // second-order sections, see section()
    lowpass, highpass,                    // Butterworth, order 1, 2 or 4
    clip,                                 // a curve without memory
    triode,                               // plate curve of a 12AX7, with the capacitor ahead of its grid
    jfet,                                 // source follower's bias network under a square-law device
    inverter,                             // CMOS inverter with resistor and capacitor as feedback
    transformer,                          // core that saturates, two corners
    compressor,
    ladder,                               // passive treble, bass and middle network
    power,                                // power amplifier; the Power Amp switch goes around it
    // Side paths. `lane` 0 is the main path.
    keep,                                 // main path copied into the lane, as late as two curves make it
    split,                                // Linkwitz-Riley: lowest band into the lane, the next into lane + 1, the top stays
    pour,                                 // so much of the lane goes back into the main path
    blend,                                // from the lane (0) to the main path (1)
    channels                              // choice of main path, lane or both
};

enum class Shape : unsigned char
{
    ceiling,                              // straight up to `knee` of the limit, then round
    corner,                               // straight up to the limit, nothing else
    diodes,                               // silicon pair across a resistor
    bipolar                               // transistor with some emitter resistance: cuts off gently, saturates
};

// How a quantity follows a control.
enum class Way : unsigned char
{
    fixed,                                // hi
    straight,                             // lo to hi in proportion; through 0 at `flat` when that is given
    octaves,                              // lo to hi, the same ratio for each step of the knob
    audio10, audio15,                     // a pot: decibels lo to hi, by the resistance below the wiper
    feedback,                             // 1 + lo / (hi + pot), the pot of 100k with reverse taper; see gain formula
    steps                                 // one value for each choice
};
struct Range
{
    double lo = 0.0, hi = 0.0;
    signed char param = -1;
    Way way = Way::fixed;
    bool reverse = false;                 // runs backwards
    double flat = -1.0;                   // position 0..1 where the value is 0
    const double* step = nullptr;
};
constexpr Range at (double x)                                      { return { x, x }; }
constexpr Range turn (int param, double lo, double hi, double flat = -1.0) { return { lo, hi, (signed char) param, Way::straight, false, flat }; }
constexpr Range octaves (int param, double lo, double hi)          { return { lo, hi, (signed char) param, Way::octaves }; }
constexpr Range pot (int param, double lo, double hi, Way way = Way::audio15) { return { lo, hi, (signed char) param, way }; }
constexpr Range feedback (int param, double from, double to)       { return { from, to, (signed char) param, Way::feedback }; }
template <int N>
constexpr Range steps (int param, const double (&values)[N])       { return { 0.0, 0.0, (signed char) param, Way::steps, false, -1.0, values }; }
constexpr double kSilent = -300.0;                                 // decibels: a pot turned to its end

struct Part
{
    Kind kind = Kind::gain;
    const char* name = "";                // the element of the specification it belongs to
    Range amount;                         // decibels: gain, boost, drive
    Range hz;                             // corner
    double q = 0.70710678118654752;
    int order = 2;
    double v[8] {};                       // see the functions below
    Shape shape = Shape::ceiling;
    signed char lane = 0;
    signed char knob[3] { -1, -1, -1 };   // ladder: treble, bass, middle
    When only;                            // works only with these choices, otherwise it lets everything through
    bool flipped = false;                 // for a stage behind an inverting one

    constexpr Part on (int side) const                  { Part p = *this; p.lane = (signed char) side; return p; }
    constexpr Part when (int param, unsigned mask) const { Part p = *this; p.only = { (signed char) param, mask }; return p; }
    constexpr Part flip() const                         { Part p = *this; p.flipped = true; return p; }
    // Within the last decibel of its range the cut turns into a notch.
    constexpr Part notch (double db, double width) const { Part p = *this; p.v[0] = db; p.v[1] = width; return p; }
    // Coupling capacitor and grid resistor ahead of the tube; the grid's current charges it.
    // The stage before it is `direct`: there is no other capacitor between the two.
    constexpr Part coupled (double farads, double ohms) const { Part p = *this; p.v[5] = farads; p.v[6] = ohms; return p; }
    constexpr Part direct() const { Part p = *this; p.v[7] = 1.0; return p; }
};
constexpr Part gain (const char* n, Range db)                                  { return { Kind::gain, n, db }; }
// The factors themselves instead of decibels.
template <int N>
constexpr Part factor (const char* n, int param, const double (&values)[N])   { Part p { Kind::gain, n, steps (param, values) }; p.v[0] = 1.0; return p; }
// Non-inverting amplifier with a capacitor across the resistor that feeds back.
constexpr Part gain (const char* n, Range db, double corner)                   { return { Kind::gain, n, db, at (corner) }; }
constexpr Part peak (const char* n, Range hz, double q, Range db)              { return { Kind::peak, n, db, hz, q }; }
constexpr Part lowShelf (const char* n, Range hz, double q, Range db)          { return { Kind::lowShelf, n, db, hz, q }; }
constexpr Part highShelf (const char* n, Range hz, double q, Range db)         { return { Kind::highShelf, n, db, hz, q }; }
constexpr Part lowpass (const char* n, Range hz, int order)                    { return { Kind::lowpass, n, {}, hz, 0.70710678118654752, order }; }
constexpr Part highpass (const char* n, Range hz, int order)                   { return { Kind::highpass, n, {}, hz, 0.70710678118654752, order }; }
// Limits in volts, knee as a part of the limit, `bend`: how gently it ends, see ceilingCurve().
constexpr Part clip (const char* n, Range db, double up, double down, double knee, double bend) { return { Kind::clip, n, db, {}, 0.0, 0, { up, down, knee, bend } }; }
constexpr Part corner (const char* n, Range db, double volts)                  { return { Kind::clip, n, db, {}, 0.0, 0, { volts, volts }, Shape::corner }; }
constexpr Part diodes (const char* n, Range db, double volts, double at)       { return { Kind::clip, n, db, {}, 0.0, 0, { volts, volts, at }, Shape::diodes }; }
constexpr Part bipolar (const char* n, Range db, double volts, double ratio, double degeneration) { return { Kind::clip, n, db, {}, 0.0, 0, { volts, ratio, degeneration }, Shape::bipolar }; }
// Plate swing up and down and bias in volts; feedback in decibels; `limit` scales the output
// so that the longer swing ends there, 0 leaves plate volts.
constexpr Part triode (const char* n, Range db, double up, double down, double bias, double limit = 0.0, double feedbackDb = 0.0)
{
    return { Kind::triode, n, db, {}, 0.0, 0, { up, down, bias, limit, feedbackDb } };
}
constexpr Part jfet (const char* n, double db, double supply, double rest, double sourceOhm, double sourceFarad, double idss, double pinchOff)
{
    return { Kind::jfet, n, at (db), {}, 0.0, 0, { supply, rest, sourceOhm, sourceFarad, idss, pinchOff } };
}
constexpr Part inverter (const char* n, Range inputFarad, double supply, double rest, double inputOhm, double feedbackOhm, double feedbackFarad)
{
    return { Kind::inverter, n, {}, inputFarad, 0.0, 0, { supply, rest, inputOhm, feedbackOhm, feedbackFarad } };
}
// Corners in hertz; `flux` in volt seconds: where the magnetising current has doubled.
constexpr Part transformer (const char* n, double low, double high, double flux) { return { Kind::transformer, n, {}, {}, 0.0, 0, { low, high, flux } }; }
// Threshold in dB above 1 V peak by a control; makeup as a part of what a tone of `level` loses.
constexpr Part compressor (const char* n, Range threshold, double ratio, double attackMs, double releaseMs, double mostDb, double makeup, double level)
{
    return { Kind::compressor, n, threshold, {}, 0.0, 0, { ratio, attackMs, releaseMs, mostDb, makeup, level } };
}
constexpr Part ladder (const char* n, int treble, int bass, int middle, double slope, double ct, double cb, double cm, double t, double b, double m)
{
    Part p { Kind::ladder, n, {}, {}, 0.0, 0, { slope, ct, cb, cm, t, b, m } };
    p.knob[0] = (signed char) treble; p.knob[1] = (signed char) bass; p.knob[2] = (signed char) middle;
    return p;
}
// v[2..5]: knee and bend as for clip(), height and width in volts of the step where the two
// halves of the output stage take over from each other.
constexpr Part power (const char* n, double db, double rails, double load, double knee, double bend, double step = 0.0, double width = 1.0)
{
    return { Kind::power, n, at (db), {}, 0.0, 0, { rails, load, knee, bend, step, width } };
}
constexpr Part keep (int lane)                             { return Part { Kind::keep, "" }.on (lane); }
constexpr Part split (const char* n, double hz, int lane)  { return Part { Kind::split, n, {}, at (hz) }.on (lane); }
constexpr Part split (const char* n, double hz, double upper, int lane) { Part p { Kind::split, n, {}, at (hz) }; p.v[0] = upper; return p.on (lane); }
constexpr Part pour (int lane, Range share = at (1.0))     { return Part { Kind::pour, "", share }.on (lane); }
constexpr Part blend (const char* n, int lane, Range wet)  { return Part { Kind::blend, n, wet }.on (lane); }
constexpr Part channels (int lane, int param)              { return Part { Kind::channels, "", turn (param, 0.0, 2.0) }.on (lane); }

struct Control
{
    const char* id;
    const char* name;
    Unit unit = Unit::none;
    float min = 0.0f, max = 10.0f, def = 5.0f;
    const char* choices = nullptr;        // separated by '|'
};

struct PathData
{
    const char* id;
    const char* name;
    const char* reference;
    const char* note;
    const Control* controls = nullptr;
    int numControls = 0;
    const Part* parts = nullptr;
    int numParts = 0;
    int oversampling = 4;                 // of everything between the first and the last curve, at 48 kHz
    double trimDb = 0.0;                  // brings the default setting to the level of bypass
    double preampTrimDb = 0.0;            // the same without the power amplifier
    signed char hum = -1, level = -1, powerAmp = -1; // the controls every amplifier of the family has
};

struct PathTable { const PathData* blocks; int size; };
PathTable pathTable();

// The effect for one path. The data has to outlive it.
std::unique_ptr<Effect> makePath (const PathData&);
void addPathBlocks (Registry&);
} // namespace mr::amp::path
