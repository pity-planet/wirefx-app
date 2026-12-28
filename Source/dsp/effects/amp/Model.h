#pragma once
// An amplifier as data: the parts list of a schematic, its controls and its supply.
// The tables (Tables*.cpp) are written by scripts/amp-tables.js from
// research/specs/amp.json; the functions here only make those tables readable.

#include "../../core/Effect.h"

namespace mr::amp
{
enum class Kind : unsigned char
{
    resistor, capacitor, inductor, pot, rheostat, supply,
    triode, pentode, jfet, diode, clamp,
    opamp, gain,                          // outputs with no source resistance
    master,                               // added volume control, see master()
    transformer, transformerSingle        // push-pull, single ended
};

// Fraction of the track below the wiper against the position of the knob.
enum class Law : unsigned char { linear, audio5, audio10, audio15, audio20, audio30, reverse15 };
double lawFraction (Law law, double position) noexcept;

// The part exists only while parameter `param` has one of the choices in `mask`.
struct When { signed char param = -1; unsigned mask = 0; };

struct Part
{
    Kind kind = Kind::resistor;
    const char* ref = "";
    const char* nodes[5] { nullptr, nullptr, nullptr, nullptr, nullptr };
    double value = 0.0;                   // ohm, farad, henry, volt or gain
    double extra[4] { 0.0, 0.0, 0.0, 0.0 };
    const char* model = nullptr;          // tube type
    Law law = Law::linear;
    signed char control = -1;             // parameter that turns the pot
    bool inverse = false;                 // the pot runs backwards
    When when[3] {};
    const char* gridOf = nullptr;         // output tube whose grid current charges this capacitor
    bool gridAtFirst = false;             // that grid is on the side of nodes[0]
    bool sets = false;                    // supply or cathode resistor that sets the output tubes' idle current

    constexpr Part on (int param, unsigned mask) const
    {
        Part p = *this;
        for (auto& w : p.when) if (w.param < 0) { w = { (signed char) param, mask }; return p; }
        return p;
    }
    constexpr Part charges (const char* tube, bool first) const { Part p = *this; p.gridOf = tube; p.gridAtFirst = first; return p; }
    constexpr Part idle() const { Part p = *this; p.sets = true; return p; }
};

// Node "0" is ground, "in" the input jack, "spk" the loudspeaker.
constexpr Part R (const char* ref, const char* a, const char* b, double ohms)      { return { Kind::resistor, ref, { a, b }, ohms }; }
constexpr Part C (const char* ref, const char* a, const char* b, double farads)    { return { Kind::capacitor, ref, { a, b }, farads }; }
constexpr Part L (const char* ref, const char* a, const char* b, double henries, double ohms) { return { Kind::inductor, ref, { a, b }, henries, { ohms } }; }
// model: the voltage used instead of the printed one where the tube constants ask for another.
constexpr Part V (const char* ref, const char* node, double volts, double model = 0.0) { return { Kind::supply, ref, { node, "0" }, volts, { model } }; }
constexpr Part pot (const char* ref, const char* low, const char* wiper, const char* high, double ohms, Law law, int control, bool inverse = false)
{
    return { Kind::pot, ref, { low, wiper, high }, ohms, {}, nullptr, law, (signed char) control, inverse };
}
constexpr Part rheostat (const char* ref, const char* a, const char* b, double ohms, Law law, int control, bool inverse = false)
{
    return { Kind::rheostat, ref, { a, b }, ohms, {}, nullptr, law, (signed char) control, inverse };
}
constexpr Part triode (const char* ref, const char* type, const char* plate, const char* grid, const char* cathode, double parallel = 1.0)
{
    return { Kind::triode, ref, { plate, grid, cathode }, parallel, {}, type };
}
constexpr Part pentode (const char* ref, const char* type, const char* plate, const char* grid, const char* cathode, const char* screen, double parallel = 1.0)
{
    return { Kind::pentode, ref, { plate, grid, cathode, screen }, parallel, {}, type };
}
constexpr Part jfet (const char* ref, const char* drain, const char* gate, const char* source, double idss, double pinchOff)
{
    return { Kind::jfet, ref, { drain, gate, source }, 1.0, { idss, pinchOff } };
}
constexpr Part diode (const char* ref, const char* anode, const char* cathode, double is, double n) { return { Kind::diode, ref, { anode, cathode }, 1.0, { is, n } }; }
constexpr Part clamp (const char* ref, const char* a, const char* b, double volts)                  { return { Kind::clamp, ref, { a, b }, volts }; }
constexpr Part opamp (const char* ref, const char* plus, const char* minus, const char* out, double lo, double hi) { return { Kind::opamp, ref, { plus, minus, out }, 1.0, { lo, hi } }; }
constexpr Part gain (const char* ref, const char* from, const char* to, double factor)              { return { Kind::gain, ref, { from, to }, factor }; }
// `to` follows `from` like the secondary of a lossless transformer whose ratio is
// the position of the added master control. At 10 the two nodes are one.
constexpr Part master (const char* ref, const char* from, const char* to) { return { Kind::master, ref, { from, to }, 1.0 }; }
// n: turns of half the primary (single ended: all of it) for one turn of the secondary.
constexpr Part transformer (const char* ref, const char* p1, const char* centre, const char* p2, const char* secondary, double n, double primaryHenry, double leakageHenry, double windingOhm)
{
    return { Kind::transformer, ref, { p1, centre, p2, secondary, "0" }, n, { primaryHenry, leakageHenry, windingOhm } };
}
constexpr Part transformerSingle (const char* ref, const char* plate, const char* supply, const char* secondary, double n, double primaryHenry, double leakageHenry, double windingOhm)
{
    return { Kind::transformerSingle, ref, { plate, supply, secondary, "0" }, n, { primaryHenry, leakageHenry, windingOhm } };
}

struct Knob
{
    const char* id;
    const char* name;
    Unit unit = Unit::none;               // none: 0 to 10
    float def = 5.0f;
    const char* choices = nullptr;        // separated by '|'
};

struct Supply
{
    const char* node = nullptr;           // first node after the rectifier; null: fixed rails
    double sourceOhm = 0.0;               // rectifier and transformer winding
    double sourceOhmOther = 0.0;          // the same with parameter `switchParam` at choice 0
    int switchParam = -1;
    const double* sourceOhms = nullptr;   // or one value for every choice of `switchParam`
};

struct BlockData
{
    const char* id;
    const char* name;
    const char* reference;
    const char* note;
    Method method = Method::circuit;
    const Knob* knobs = nullptr;
    int numKnobs = 0;
    const Part* parts = nullptr;
    int numParts = 0;
    Supply supply;
    const char* speaker = "spk";
    const char* preampOut = nullptr;
    double ratedWatts = 0.0;
    bool bass = false;                    // transformer sized for 40 instead of 70 Hz
    int oversampling = 4;
    double trimDb = 0.0;                  // brings the default setting to the level of bypass
    double preampTrimDb = 0.0;
    // Stereo combo: the power section of the second loudspeaker, behind the chorus. Its
    // node "in" is the preamplifier's output. See SecondSide.h.
    const BlockData* second = nullptr;
};
constexpr BlockData stereo (BlockData b, const BlockData& second) { b.second = &second; return b; }

template <int NumKnobs, int NumParts>
constexpr void attach (BlockData& b, const Knob (&knobs)[NumKnobs], const Part (&parts)[NumParts])
{
    b.knobs = knobs; b.numKnobs = NumKnobs; b.parts = parts; b.numParts = NumParts;
}

// One table per third of the specification.
struct Table { const BlockData* blocks; int size; };
Table tableOne();
Table tableTwo();
Table tableThree();

void addBlocks (Registry& registry, Table table);

// Volume and gain pots with an audio taper. The straight halves of Law::audio15 open them too
// fast: at 1 an AC30 was in full saturation. On the front the knob therefore follows a smooth
// taper with a tenth at the middle, and is translated to the position of the pot in the tables.
// Two circuits with much gain behind the pot get a slower one.
struct Travel { bool volume = false; Law law = Law::linear; double base = 81.0; };
Travel travelOf (const BlockData&, int knob) noexcept;
double potOfKnob (const Travel&, double knob) noexcept;   // 0..10 both ways
double knobOfPot (const Travel&, double pot) noexcept;
float knobFor (const std::string& effectId, const std::string& paramId, float pot);   // for settings written as pot positions
const BlockData* findBlock (const char* id);
} // namespace mr::amp
