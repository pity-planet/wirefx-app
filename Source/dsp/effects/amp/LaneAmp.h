#pragma once
// A whole amplifier with several channels: every channel with its own dials, the switches of its power section and the
// springs of its reverb, as one block. The circuit is a parts list like those of Tables*.cpp and is solved by the same
// network; what is new here stands around it:
//
//   * The front has a dial for every channel. Which parts are there is said by inner switches behind it, worked out from
//     the front by `derive`: a switch that belongs to a channel that is not played moves nothing.
//   * The springs. The stage that drives them is solved once as a curve along its load line, the tank is a bank of wires
//     with the lengths of this amplifier, and what the tube behind it gives stands in the network as the voltage of its
//     plate behind its own resistance. The dial, its coupling and where it joins the signal are parts of the list, so the
//     reverb goes through the phase inverter, the output tubes and the transformer like everything else.
#include "Model.h"

#include <memory>

namespace mr::amp::lane
{
struct Stage                     // a triode by itself
{
    const char* tube;
    double supply, direct, load, cathode;   // volts, ohms: in series with the supply, of the load line, cathode
};
struct Spring { double seconds, transition; };              // one way through the coil, and the tone above which it carries nothing
// A reverb that no tube drives: whatever stands between the tap in the circuit and the voltage that comes back into it, with dials of its own
// (LaneTwinLead.cpp, LaneQuadLead.cpp, LaneNineties.cpp)
class Chamber
{
public:
    virtual ~Chamber() = default;
    virtual void prepare (double fs) = 0;                     // may allocate
    virtual void take (const Chamber& other) noexcept = 0;    // the state of another one of the same make and rate
    virtual void clear() noexcept = 0;
    virtual void dials (const float* front) noexcept = 0;
    virtual double process (double volts) noexcept = 0;       // one host sample
    virtual bool wanted() const noexcept = 0;                 // a dial of the channel that is played is open
    virtual bool still() const noexcept = 0;                  // nothing of it can be heard any more
};
struct Tank
{
    const char* from;            // node that feeds the driver
    const char* into;            // supply node that stands for the plate of the tube behind the springs
    int dial;                    // at 0 the springs rest
    double pad, low;             // divider in front of the driver; Hz below which transformer and capacitors give up
    Stage driver;
    double coil;                 // Hz where the coil at the tank's input takes over from its resistance
    Spring springs[3]; int count;
    double seconds, bass, treble;       // for 60 dB, and what bass and treble have of it
    double loss;                 // from the plate of the driver to the grid behind the springs
    Stage recovery;              // without a tube: `into` stands for its grid, and the tube is one of the list
    std::unique_ptr<Chamber> (*make)() = nullptr;     // in place of everything from `dial` on
};
// A tremolo or vibrato: an oscillator that is solved on the side, once for both sides of the signal, and reaches into the circuit
class Sweep
{
public:
    virtual ~Sweep() = default;
    virtual void prepare (double fs) = 0;                     // may allocate; comes to its steady swing
    virtual void dials (const float* front) noexcept = 0;
    virtual void restart() noexcept = 0;                      // in full swing
    virtual void next() noexcept = 0;                         // one host sample on
    double volts[2] {};                                       // against rest, for the nodes of `into`
    double cell = 1.0e6;                                      // ohms of a photocell
};
struct Shake
{
    std::unique_ptr<Sweep> (*make)();
    const char* into[2];                                      // supply nodes that stand for plate and cathode of the tube that drives; null: none
    const char* at;                                           // node of the photocell; null: none
    const char* foot;                                         // supply node behind the resistor below, which stands for the cell
    double ohms;                                              // of that resistor: near the least the cell has
    int dial;                                                 // the one that the cell hangs on
};
struct LaneData
{
    BlockData amp;               // knobs: those of the front, then the inner switches
    int shown = 0;               // so many belong to the front
    void (*derive) (const float* front, float* inner) = nullptr;
    int moves[5] {};              // the switches that change the voltages at rest; 0: no more of them
    const Tank* tank = nullptr;
    const Shake* shake = nullptr;
    const float (*ranges)[2] = nullptr;    // least and most of each dial of the front where it is not 0 to 10; { 0, 0 }: it is
    double core = 0.0;           // volt seconds at the secondary where the transformer of a block without a loudspeaker gives way; 0: never
};
void addLanes (Registry&, const LaneData* const* list, int count);

const LaneData& ecstatic();      // LaneRapture.cpp
const LaneData& british();       // LaneBritish.cpp
const LaneData& cascades();      // LaneCascades.cpp
const LaneData& three();         // LaneThree.cpp
const LaneData& striped();       // LaneStriped.cpp
const LaneData& blackCombo();    // LaneBlackCombo.cpp: the smaller one
const LaneData& blackTwin();     // and the larger one
const LaneData& chapelThirty();  // LaneChapel.cpp
const LaneData& chapelFifteen();
const LaneData& twinLead();      // LaneTwinLead.cpp
const LaneData& quadLead();      // LaneQuadLead.cpp
const LaneData& nineties();      // LaneNineties.cpp
const LaneData& londonLead();    // LaneLoudness.cpp
const LaneData& londonBreaker(); // LaneBreaker.cpp
const LaneData& londonEighteen(); // LaneEighteen.cpp
const LaneData& splitLead();     // LaneSplit.cpp
const LaneData& tripleLead();    // LaneTripleLead.cpp
const LaneData& rackFour();      // LaneRackFour.cpp
const LaneData& london200();     // LaneMajor.cpp
const LaneData& hybrid();        // LaneHybrid.cpp
const LaneData& twoRange();      // LaneTwoRange.cpp
const LaneData& stillHouse();    // LaneStill.cpp: Alembic F-2B
const LaneData& twoBoosts();     // LaneTwoBoosts.cpp: Sadowsky Outboard Bass Preamp
const LaneData& harvestBass();   // LaneHarvest.cpp: Demeter VTBP-201S
const LaneData& sixCurves();     // LaneSixCurves.cpp: Avalon U5
const LaneData& hotRod();        // LaneHotRod.cpp: Fender Hot Rod Deluxe
const LaneData& blockTwo();      // LaneBlockTwo.cpp: Peavey 6505+
const LaneData& coldSteel();     // LaneColdSteel.cpp: Randall RG80 and RG100 of 1997
const LaneData& showHead();      // LaneShowHead.cpp: Fender Dual Showman 6G14-A
void registerLanes (Registry&);
} // namespace mr::amp::lane
