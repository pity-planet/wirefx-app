#pragma once
// What makes one cabinet, one loudspeaker and one microphone unlike the next.
//
// Model.cpp holds what all of them share: a piston on a spring in a box, and the maker's
// curve. Here every kind of cabinet has a construction of its own, with the arrivals and
// resonances only that construction has, every loudspeaker a cone, and every microphone
// a capsule. Sizes come from the cabinet; how strong something is comes from the tables
// in Bodies.cpp, Cones.cpp and Capsules.cpp and is our own description.

#include "Data.h"

#include <complex>
#include <variant>

namespace mr::cab
{
// --- constructions ----------------------------------------------------------------
// Shares are against the direct sound, everything named ...Db in dB.

// A small open combo: a shallow tray with a thin front. The rear wave comes round quickly.
struct Tray { double rear, lowsHz, honkHz, honkDb, buzzHz, buzzDb; };
// A larger open box: the rear wave leaves through a cavity that rings, once round the box
// and once by way of the wall behind it (metres away). Both are upside down.
struct OpenBack { double rear, wallAt, wallShare, cavityQ, boxyHz, boxyDb; };
// Closed boxes for guitar: cones that push together, a column of air as high as the box,
// the sound from the back panel that comes out through the cone again, and a leak.
struct Closed { double couple, column, back, panelHz, panelDb, leakHz; };
// A guitar box with a port: the port also sounds as a pipe, in the middle.
struct Vented { double humpDb, back, pipeHz, pipeDb, panelHz, panelDb; };
// Bass boxes. `crossDb`: the gap between woofer and tweeter, or the end of the cone where there is none.
struct Sealed { double couple, back, chestHz, chestDb, crossDb, topDb; };
struct Ported { double humpDb, back, pipeHz, pipeDb, crossDb, topDb; };
// Eight cones in a column: they push together deep down, and arrive one after the other above.
struct Tower { double couple, array, chestHz, chestDb, crossDb, topDb; };
// A folded horn: the path rings like a pipe that is open at one end.
struct Folded { double pipeDb, throatHz, throatDb, buzzHz, buzzDb, topDb; };

struct Body
{
    const char* id;
    std::variant<Tray, OpenBack, Closed, Vented, Sealed, Ported, Tower, Folded> build;
    Mode wood;                  // of the front panel, low middle
    Mode lip;                   // the short tunnel between cone and grille, presence
    double cloth = 0.0;         // loss in the grille cloth, dB far above 5 kHz
    double shift = 1.0;         // of all break-up frequencies: another batch, age, weight of the glue
    double vigour = 1.0;        // and how strong the break-up is
    double trim = 0.0;          // dB, so that the block stays as loud as it was
};
const Body* body (std::string_view id);         // nullptr if there is none, which stderr says

// --- loudspeakers -------------------------------------------------------------------
struct Cone
{
    const char* key;
    double thump;               // dB at its resonance in the box
    Mode dip, crest, second, top; // before the break-up, the break-up, and what follows
    double slope;               // more (below 0) or less loss far above 4.5 kHz, dB
    double squeeze;             // how far the motor gives way: exponent, 0.2 is a soft one
    double attack;              // ms
};
const Cone* cone (std::string_view key);

// --- microphones ----------------------------------------------------------------------
struct Capsule
{
    const char* key;
    double proximity;           // times that of a plain gradient microphone of the same pattern
    Mode low, chest, presence, air;
    double basketMs, basket;    // a reflection inside the grille
    double shy;                 // dB lost at the top when it is turned away by 60 degrees
    double soften, ms;          // of fast peaks: a heavy coil rounds them off, a thin membrane does not
    double trim;                // dB, for the microphones without a cabinet
};
const Capsule* capsule (int microphone) noexcept; // nullptr for the ideal one

// --- construction as sound ----------------------------------------------------------------
struct Cabinet; struct Geometry;

// Sound that comes late, through a filter that belongs to the construction.
struct Late { double metres, share; bool fromFront; }; // fromFront: `metres` is a distance to the side on the baffle, else a path that is added
struct Construction
{
    Construction (const Cabinet&, const Geometry&);
    std::complex<double> direct (double hz) const noexcept; // on everything the cone gives off to the front
    std::complex<double> behind (double hz) const noexcept; // on the late sounds
    Late late[6] {}; int numLate = 0;

private:
    void add (double metres, double share, bool fromFront = false) noexcept { if (numLate < 6) late[numLate++] = { metres, share, fromFront }; }
    struct Section { enum { peak, lowShelf, highShelf, highPass1, highPass2, lowPass2 } type; double hz, q, a; };
    static std::complex<double> value (const Section&, double hz) noexcept;
    Section direct_[16] {}, behind_[4] {}; int numDirect_ = 0, numBehind_ = 0;
    void peak (double hz, double q, double db) noexcept;
    void shelf (bool low, double hz, double db) noexcept;
    void build (const Tray&, const Cabinet&, const Geometry&) noexcept;
    void build (const OpenBack&, const Cabinet&, const Geometry&) noexcept;
    void build (const Closed&, const Cabinet&, const Geometry&) noexcept;
    void build (const Vented&, const Cabinet&, const Geometry&) noexcept;
    void build (const Sealed&, const Cabinet&, const Geometry&) noexcept;
    void build (const Ported&, const Cabinet&, const Geometry&) noexcept;
    void build (const Tower&, const Cabinet&, const Geometry&) noexcept;
    void build (const Folded&, const Cabinet&, const Geometry&) noexcept;
};
} // namespace mr::cab
