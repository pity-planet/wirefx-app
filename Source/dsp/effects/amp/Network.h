#pragma once
// Solves the parts list of an amplifier sample by sample.
//
// The nodes are divided into clusters at the grids, where a tube passes the signal on
// but takes almost no current. Inside a cluster everything linear is worked out
// beforehand: with s the memory of capacitors and coils, u the supplies, x the voltages
// of the grids it is driven from and i the currents of its tubes,
//
//   e  = E [s u x] - Z i          voltages that control the tubes
//   i  = f (e)                    tube curves
//   s' = S [s u x] - T i          memory for the next sample
//
// so that only e and i are left to solve for.
//
// Every sample is one Newton step for the whole amplifier, with the curves of the tubes
// replaced by their tangents:
//
//   open    what memory and supplies did, and how the tubes are expected to leave their
//           tangents: that changes little from step to step
//   settle  one matrix tells what every voltage answers to a surplus of any current, all
//           clusters working on each other
//   look    all tubes, four at a time, at the voltages found. What their currents lack goes
//           through the same matrix once more
//   close   is the correction small? Then the memory moves on.
//
// When the slope of a tube has moved, only that tube's part of the matrix is worked in again.
// About four steps in five need one look at the tubes. For the others there is more: further
// looks; Newton for a cluster by itself where a tube tips over; and a way from the last
// solution to this one bit by bit. Last come the clusters one after the other, slow and sure:
// see NetworkSingly.cpp. That happens at the start, at a change of switches, and hardly ever else.
//
// Nothing is left out between the clusters: the result is that of the undivided amplifier.
//
// prepare(), solveDc() and copying to a network of another shape allocate; the rest does not.

#include "FourTubes.h"
#include "Model.h"
#include "Simd.h"
#include "Tubes.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace mr::amp
{
class Network
{
public:
    struct Options
    {
        bool undivided = false;            // one single cluster: slow, for comparison
        std::vector<std::string> watch;    // nodes whose voltage has to be readable
        double speakerOhm = 0.0;           // > 0: adds the impedance of a real loudspeaker, see speakerParameter
        int speakerParameter = -1;         // choice 0 of this parameter is the loudspeaker, 1 the plain resistor
        bool asDrawn = false;              // for comparison: the grid voltage of the drawing where the model uses another, and a transformer without stray capacitance
        double fluxLimit = 0.0;            // volt seconds at which the core of the transformer saturates, 0: never
    };
    // solutions: looks at the tubes of a cluster; factorisations: tangents worked in again.
    struct Stats { long long steps = 0, solutions = 0, factorisations = 0, failures = 0; // solutions: looks at the tubes of a cluster; factorisations: slopes worked in again
        long long walks = 0, alone = 0; };                   // steps that took the long way, see walk(); and those that had to be solved cluster by cluster

    // Throws std::runtime_error when the parts list makes no sense.
    void prepare (const BlockData& data, double rate, const Options& options);

    // --- controls. Take effect with refresh(), which recomputes what they touch.
    void setSwitch (int param, int choice) noexcept;
    void setPosition (int param, double position) noexcept; // 0..1
    void setMaster (double ratio) noexcept;                  // added master control, 1: out of circuit
    void setGridCharge (double ratio) noexcept { gridCharge_ = ratio; } // 1: as in the amplifier
    void setIdleCurrent (double ratio) noexcept;             // 1: as listed
    void refresh() noexcept;
    int  switchOf (int param) const noexcept { return choices_[(size_t) param]; }
    bool movesOperatingPoint (int param) const;              // false for switches that only change capacitors or the load
    // Leaves out everything behind the cluster that solves `node`; -1 plays all of it.
    void playUpTo (int node) noexcept;

    // --- operating point
    // Node voltages without signal for the present controls. False when Newton gets stuck.
    bool solveDc (std::vector<double>& volts) const;
    void start (const std::vector<double>& volts) noexcept;  // steady state at these voltages
    // After switches were changed: moves the steady part from the old to the new operating
    // point and leaves the signal in the capacitors as it is.
    void shift (const Network& before, const std::vector<double>& from, const std::vector<double>& to) noexcept;

    // --- running
    // `account`: this step's supply currents are wanted, see supplyCurrents().
    void step (double input, bool account = false) noexcept;
    // Input, supplies, grids between clusters, speaker, preamp output and watched nodes.
    double voltage (int node) const noexcept { return v_[(size_t) node]; }
    int node (const std::string& name) const;                // -1: no such node
    bool finite() const noexcept;

    // --- supplies that move with the load
    int numSupplies() const noexcept { return (int) plan_->supplyNodes.size(); }
    const std::string& supplyName (int i) const { return plan_->names[(size_t) plan_->supplyNodes[(size_t) i]]; }
    int supplyNode (int i) const noexcept { return plan_->supplyNodes[(size_t) i]; }
    void moveSupply (int i, double volts) noexcept { v_[(size_t) plan_->supplyNodes[(size_t) i]] = volts; }
    void supplyCurrents (double* amps) const noexcept;       // drawn from each supply node in the last step with `account`

    const Stats& stats() const noexcept { return stats_; }
    void clearStats() noexcept { stats_ = {}; }
    // Plate current of all parallel tubes and grid against cathode, at the operating point `volts`.
    double plateCurrent (const char* ref, const std::vector<double>& volts) const noexcept;
    double gridVoltage (const char* ref, const std::vector<double>& volts) const noexcept;
    double gridNow (const char* ref) const noexcept;         // grid against cathode in the last step
    std::string describe() const;

private:
    enum class Reactive : unsigned char { none, capacitor, coil };

    // Two-terminal part. A pot is two of them.
    struct Linear
    {
        const char* ref;
        Reactive reactive;
        bool potLow, potHigh, inverse, sets;
        Law law;
        int control;
        int a, b;
        double value, series;
        When when[3];
        int next = -1;                     // another value for other switch positions, in Plan::otherLinear
    };
    enum class DeviceKind : unsigned char { triode, pentode, jfet, diode, clamp, opamp, gain, transformer, master };
    struct Device
    {
        DeviceKind kind;
        const char* ref;
        int nodes[5];                      // triode p g k, pentode p g k s, jfet d g s, diode a k, op-amp + - out
        double parallel;
        double extra[4];                   // diode: current and coefficient of each direction
        const Tube* tube;
        When when[3];
        int cluster = -1;
        int next = -1;                     // another tube in the same socket, in Plan::otherDevices
    };

    struct Charge { int state, device, port; double sign; }; // see setGridCharge()
    // source: the node before the master control. load: number among the owner's loads. grids: ports of tubes with this grid.
    struct Input { int node, source, owner, load; bool scaled; std::vector<int> grids; };
    // A later cluster that hangs on a node solved here. `others` says where each of its
    // inputs is: a load here (0 and up), an input here (-2 - index), or further on (-1).
    // Loads on the same node share a port.
    struct Load { int cluster, input, node, port; std::vector<int> others; std::vector<int> grids; };
    // Capacitors that form loops, as those inside the tubes do, share their memory: what they
    // together feed into each node is enough, and there are fewer nodes than capacitors.
    enum class State : unsigned char { part, node, windingOne, windingTwo, output };
    struct StateInfo { State kind; int index; };             // part, node or device
    enum class Column : unsigned char { supply, saturation, one };
    struct KnownInfo { Column kind; int node; };
    struct Control { int plus, minus; int out, in; };        // e = v(plus) - v(minus); the current runs out -> in
    struct ClusterPlan
    {
        std::vector<int> nodes;                              // solved together
        std::vector<Input> inputs;
        std::vector<int> parts;
        std::vector<int> triodes, pentodes, others, gains;   // devices
        std::vector<Load> loads;
        int transformer = -1, scaledPart = -1;               // scaledPart: behind the master control, inside this cluster
        std::vector<StateInfo> states;
        std::vector<int> shared;                             // capacitors whose memory is that of their nodes
        struct Implied { int node, state; };                 // a node without memory of its own feeds what the others of its group do not
        std::vector<Implied> implied;
        std::vector<KnownInfo> knowns;
        std::vector<Control> ports;                          // in the order triodes, pentodes, others, nodes with loads
        int loadPorts = 0;
        std::vector<int> probes;                             // nodes to be read
        std::vector<int> supplies;                           // index into Plan::supplyNodes
        std::vector<Charge> charges;
        std::vector<double> tolerance;                       // one over the volts that a correction may still have
        bool passesBack = false;                             // some load has others of -2 or less
        int ownInputs = 0;                                   // so many at the beginning have parts or tubes of this cluster on them; the others only pass
        bool plainLoads = false;                             // one load on each node, and its cluster has no other input
        std::vector<int> later;                              // pairs of inputs (j, k), where k comes from further on than j
        int numPorts() const noexcept { return (int) ports.size(); }
    };
    struct Plan
    {
        std::vector<std::string> names;
        int numKnown = 0;                                    // ground, input, supplies, node behind the master control
        int inputNode = 1, masterFrom = -1, masterTo = -1;
        std::vector<Linear> linear, otherLinear;             // audio parts; their values in other switch positions
        std::vector<Linear> chain;                           // supply parts: only the operating point needs them
        std::vector<Device> devices, otherDevices;
        std::vector<ClusterPlan> clusters;                   // in signal order
        std::vector<int> supplyNodes;
        std::vector<int> fixedNode; std::vector<double> fixedVolts; std::vector<When> fixedWhen; std::vector<char> fixedSets;
        int maxNodes = 0, maxColumns = 0;
        double rate = 192000.0;
        double inductance = 1.0, fluxLimit = 0.0;            // core, seen from the loudspeaker
    };

    struct TriodeSlot { const Tube* tube; double parallel; int port, device; bool on; };   // ports: plate, grid
    struct PentodeSlot { const Tube* tube; double parallel; int port, device; bool on; };  // ports: plate, screen, grid
    struct OtherSlot { DeviceKind kind; int port, device; bool on; double p[6]; double last = 0; };
    static constexpr int kMaxGrids = 4, kMaxInputs = 8;
    // The connection of an input of one cluster to the node of an earlier one that drives it.
    // The later cluster writes what it draws, the earlier one how it reckoned with that.
    struct Link
    {
        double current = 0, admittance = 0, volts = 0;       // what it draws at `volts`, the voltage of the last step, and more per volt
        double carry = 0;                                    // drawn beyond `assumed`, to be made up for
        double assumed = 0;
        double scale = 1, offset = 0;                        // of the added master control
        int source = 0, node = 0;                            // where its voltage comes from; the node behind the master control
        bool scaled = false;
        int numGrids = 0;                                    // of tubes that hang on this node directly
        struct { double e = 0, follow = 0, parallel = 0; int port = 0; } grid[kMaxGrids]; // voltage against its cathode at `volts`, and more per volt
        double with[kMaxInputs] {};                          // current per volt at each input of the later cluster
    };
    // The same as the earlier cluster sees it, as a current against its own control e:
    // constant + slope * e + grids at the voltage a + b * e + a share of other controls.
    struct LoadSlot
    {
        int port, link, cluster, input;
        double constant = 0, slope = 0;
        int numGrids = 0, numCross = 0;
        struct { double a = 0, b = 0, w = 0; } grid[kMaxGrids];
        struct { int port = 0, input = 0, link = 0, column = 0, from = 0; double slope = 0; } cross[kMaxInputs]; // port -1: what an input of the cluster here adds; from: link of that load or input
        double current (const double* e, double& g) const noexcept;
    };

    // An input of a later cluster that is an input here as well, tied to a load here: `row` and
    // `column` find the current per volt in the links.
    struct Back { int input, port, load, row, column; };

    // Numbers of one cluster. All arrays lie in one block of memory, so that a copy is
    // one copy; the members ending in At are places in it. Matrices are stored by columns.
    // First come the currents, padded to portRows, then the controls and behind them what is
    // drawn from each input by linear parts, padded to controlRows.
    struct Cluster
    {
        using Product = void (*) (double* y, const double* matrix, const double* x, int columns, const double* second, const double* z, int more) noexcept;
        Product memoryProduct = nullptr, supplyProduct = nullptr; // made for this number of rows
        int firstLink = 0;                                   // of the inputs

        bool on = true, dirty = true;
        bool stale = true;                                   // `inverse` has to be worked out from nothing
        bool resync = true;                                  // the controls do not belong to the currents: the matrices are new
        int ports = 0, inputs = 0, states = 0, knowns = 0, probes = 0;
        int loadPorts = 0;                                   // nodes with loads
        int given = 0;                                       // columns: knowns, inputs, states; then the currents
        int portRows = 0, controlRows = 0, memoryRows = 0, supplyRows = 0;
        int renewals = 0;                                    // of tangents since the last time from nothing
        int beforeAt = 0;                                    // the solution of the last step
        int partAt = 0;                                      // controls and input currents without the currents of the tubes
        int extraAt = 0, earlierAt = 0;                      // how far the currents left their tangents in the last step, and in the one before
        int guessAt = 0, limitAt = 0, wideLimitAt = 0;       // one over the volts that a correction may have
        int slopesAt = 0, slopeCount = 0;                    // tangents in use: gp gm gg - of a triode, gp gs gm gg sp ss sm - of a pentode, g h - - of others, g of the loads
        int bandAt = 0, floorAt = 0;                         // how far a slope may move before it is worked in again: a share of itself and of this
        int inverseAt = 0;                                   // answers to a surplus current and to each input, then the correction of the moment
        int variablesAt = 0, stateAt = 0;                    // the numbers the columns stand for
        int controlAt = 0;                                   // rows: controls, then currents drawn from the inputs
        int memoryAt = 0;                                    // rows: the next states, then probes
        int supplyAt = 0;                                    // rows: currents from the supplies, as in ClusterPlan::supplies
        int resultAt = 0;                                    // currents of the finished step
        int triedAt = 0;                                     // for solveCarefully()
        simd::Buffer memory;
        std::vector<int> knownNodes;                         // where to find the knowns in v_
        std::vector<char> gone;                              // states of parts that are out of circuit
        std::vector<int> widths;                             // of the others: how many controls they have
        std::vector<TriodeSlot> triodes; std::vector<PentodeSlot> pentodes; std::vector<OtherSlot> others; std::vector<LoadSlot> loads; std::vector<Back> back;

        double* at (int place) noexcept             { return memory.data() + place; }
        const double* at (int place) const noexcept { return memory.data() + place; }
        double* state() noexcept                    { return at (stateAt); }
        double* i() noexcept                        { return at (0); }
        double* e() noexcept                        { return at (portRows); }
        const double* e() const noexcept            { return at (portRows); }
        double* result() noexcept                   { return at (resultAt); }
        double* inputVolts() noexcept               { return at (variablesAt + knowns); }
        // How the controls answer to input `j`.
        const double* answer (int j) const noexcept { return at (inverseAt + (ports + j) * (portRows + controlRows) + portRows); }
    };

    // --- all clusters together ---------------------------------------------------------------
    // The same numbers once more, laid out for speed: what is done to all tubes lies side by
    // side, four tubes to a vector, and every product with a matrix is a `Job` in a list. Each
    // cluster is a `Stage` and has rows for: what is drawn from each of its inputs, the grids on
    // it included; the voltages of its nodes with loads; the controls of its devices.
    //
    // One matrix, `reply`, holds what all rows answer to a surplus of any current, the tubes
    // replaced by their tangents and all stages working on each other. Everything else stays
    // divided: each stage has its own memory and supplies.
    //
    // Voltages, currents and memory are doubles. The matrices only ever see how these change
    // from step to step, and for changes floats are good enough: half the room, and eight rows
    // at a time. So that nothing drifts away, the memory is worked out in full from time to
    // time, and the voltages from the memory.
    //
    // A slot is the place of one column of `reply`: first the currents of the triodes, by
    // fours: plates, then grids; then those of the pentodes, by fours: plates, screens, grids;
    // then those of other devices; then for each node between stages how far its voltage, and
    // the current drawn from it, were off before the step.
    // Members ending in At are places in `matrices`.
    struct Job { int matrix = 0, stride = 0, index = 0, pairs = 0, to = 0, vectors = 0, firstStage = 0; }; // matrix times numbers from `index`, two columns at a time
    struct Jobs { std::vector<Job> all, list; std::array<int, 8> from {}; }; // list: of the stages that are played, sorted by the number of vectors
    struct Stage
    {
        int rowAt = 0, size = 0;                             // its rows
        int inputs = 0, loads = 0, devicePorts = 0, knowns = 0, states = 0, probes = 0, supplies = 0;
        int memoryRows = 0, stateAt = 0, supplyRows = 0;     // stateAt: from the first one of all
        int firstNode = 0, firstWire = 0, firstDevice = 0, devices = 0;
        int columnAt = 0;                                    // of `reply`: its devices
        int memoryAt = 0, supplyAt = 0;                      // matrices, see NetworkWhole.cpp
        bool on = true, fresh = false;                       // fresh: the matrices are those of the cluster
        bool others = false;                                 // devices that are no tubes
        int looks = 0;                                       // more than one in this step
    };
    // Part of the control matrix: eight rows and more, and the columns of some stages.
    struct Piece { int matrix = 0, rowAt = 0, rows = 0, firstStage = 0, lastStage = 0; };
    // A node that one stage solves and later ones load, and an input of a later one there.
    struct Between { int node = 0, stage = 0, row = 0, column = 0, voltSlot = 0, ampSlot = 0, firstWire = 0; };
    struct Wire { int between = 0, node = 0, stage = 0, row = 0, given = 0, input = 0, next = -1; double scale = 1, offset = 0; }; // next: another one on the same node
    // One tube or other device: where its controls, currents and slopes are.
    struct Device4 { DeviceKind kind = DeviceKind::triode; int stage = 0, port = 0, row = 0, column = 0, slot = 0, slope = 0, controls = 2, other = -1; };
    struct Whole
    {
        std::vector<Stage> stages; std::vector<Between> nodes; std::vector<Wire> wires; std::vector<Device4> devices; std::vector<Piece> pieces;
        std::vector<FourTriodes> triodes; std::vector<FourPentodes> pentodes;
        Jobs controlJobs, replyJobs, tubeJobs, memoryJobs, supplyJobs; // tubeJobs: replyJobs without the nodes
        std::vector<int> index, slotOf, triodeRows, pentodeRows, dueTriodes, duePentodes, triodeDevice, pentodeDevice; // slotOf: of each column
        std::vector<int> knownNodes;                         // all the knowns; behind them in `sources` come the wires
        int rows = 0, columns = 0, slots = 0, slopes = 0, states = 0, given = 0; // how many
        int usedTriodes = 0, usedPentodes = 0, usedNodes = 0; // vectors, and nodes, of the stages that are played
        int firstPentode = 0, firstOther = 0, firstNode = 0, pentodeSlopes = 0;

        // Places in `field`:
        simd::Buffer field;
        int e = 0, before = 0, change = 0;                   // by rows
        int line = 0, lineBefore = 0, bend = 0;              // by slots: tangents at zero volts now, in the last step, how they moved then
        int used = 0, band = 0, found = 0, floor = 0;        // by slopes: tangents in use, how far they may move, those found last
        int sources = 0;                                     // given voltages, states and currents (by slots)
        int work = 0;                                        // `reply` in the making
        // Places in `matrices`:
        simd::Floats matrices;
        int reply = 0;
        int rest = 0;                                        // by slots: what the currents lack
        int delta = 0, next = 0;                             // changes of `sources`; those of the states in the next step
        int moves = 0, step = 0, limit = 0;                  // by rows: `change`, the last step, one over what that may be
        int drift = 0;                                       // by rows: what the voltages have lost since the last time in full
        int drawn = 0, all = 0;                              // from the supplies; `sources` as floats

        int renewals = 0;                                    // of tangents since the last time from nothing
        int age = 0, changes = 0;                            // steps since the voltages, and the memory, were worked out in full
        double share = 1.0;                                  // of what this step brings: how much is there already, see walk()
        bool up = false;                                     // everything here is the present state of the network
        bool attention = true;                               // some stage is not fresh, or it is time to work the voltages out in full
        bool full = true, soon = false;                      // the same for the memory: now, or before long
        bool drifted = false;                                // `drift` waits for the next step
        bool due = false, dueOthers = false;                 // some slopes have left their bands
        bool rough = false;                                  // `reply` has lost digits
        bool begun = false;                                  // between open() and close()
        bool refined = false;                                // some stage took more than one look
        std::vector<double> charge;                          // what chargeGrids() added to the memory last time
        bool charged = false;                                // and that this is not nothing
        unsigned long long held = 0;                         // stages in which a diode took a smaller step than it should
    };
    struct Singly;                                           // see NetworkSingly.cpp
    struct Numbers;

    bool active (const When (&when)[3]) const noexcept;
    // The one that is there in the present switch positions, or null.
    const Linear* chosen (const Linear&) const noexcept;
    const Device* chosen (const Device&) const noexcept;
    double conductance (const Linear&) const noexcept;       // of a resistor or pot half
    void companion (const Linear&, double& g, double& a, double& b) const noexcept;
    void buildPlan (const BlockData&, double rate, const Options&);
    void divide (Plan&, const Options&) const;
    void arrange (Plan&, const std::vector<int>& watched) const;
    void shareMemory (const Plan&, ClusterPlan&) const;
    void allocate();
    void rebuild (int cluster) noexcept;
    void updateOffsets() noexcept;
    void startStates (const std::vector<double>& volts, int firstCluster) noexcept;
    void applyIdleCurrent() noexcept;
    void settleCurrents (int cluster) noexcept;
    double steadyState (const ClusterPlan&, int state, const std::vector<double>& volts) const noexcept;
    double steadyPart (int part, const std::vector<double>& volts) const noexcept;

    static void layOut (Cluster&, const ClusterPlan&);

    // --- all clusters together: NetworkStep.cpp
    void stepTogether (bool account) noexcept;
    void open() noexcept;                                    // what memory and supplies did
    void look() noexcept;                                    // at all tubes
    template <bool Nodes> bool settle() noexcept;            // makes the last step and tells whether it was small
    void remember() noexcept;                                // the next states in full
    void measureDrift() noexcept;                            // `drift`: the voltages in full, less those that are there
    bool repair() noexcept;                                  // looks more often where it was not
    bool walk() noexcept;                                    // from the last solution to this one, bit by bit
    void close (bool account) noexcept;                      // currents, the next states, and what others read
    bool lookAtOthers (int stage) noexcept;
    bool refine (int stage) noexcept;                        // looks again and again at one stage
    bool renewTangent (const Device4&, int current, int control, int slope, int count, bool every) noexcept;
    void renewDevice (const Device4&, bool every) noexcept;
    void alongTangents (const Stage&, const double* slopes, const double* change, double* currents) const noexcept;
    void renewDue() noexcept;                                // works in all slopes that have left their bands
    void chargeGrids() noexcept;

    // --- and how they get there: NetworkWhole.cpp
    void layOutWhole();
    void attend() noexcept;                                  // to stages with new matrices
    void takeOver() noexcept;                                // from clusters that were solved alone
    void handOver (bool begun) noexcept;                     // to them, or with `begun` as it was before this step
    void load (int stage) noexcept;                          // the matrices of its cluster
    void answerFromNothing (double* part) noexcept;          // `reply` for the tangents in use; to part the rows without any current
    void restate() noexcept;                                 // the same, and the controls that belong to it

    // --- one after the other: NetworkSingly.cpp
    void stepSingly (bool account) noexcept;
    static void fromNothing (Cluster&) noexcept;             // works `inverse` out for the tangents in use
    void connect() noexcept;                                 // which grids hang on which link
    void gatherLoads (int cluster) noexcept;
    void shareBack (int cluster, const double* move, double* drawn) const noexcept;
    void shareLoads (int cluster) noexcept;
    void announce (int cluster) noexcept;                    // to the links of its inputs
    // Currents of all devices and loads at the present controls and their slopes, laid out as at Cluster::slopesAt.
    void look (int cluster, double* currents, double* slopes) noexcept;
    // The same for the devices alone, without loads. True when a diode took a smaller step than the one asked for.
    static bool lookAtDevices (Cluster&, const double* e, bool careful, double* currents, double* slopes) noexcept;
    static bool otherDevice (OtherSlot&, const double* e, bool careful, double& i, double& g, double& h) noexcept;
    bool solveCarefully (int cluster) noexcept;

    std::shared_ptr<const Plan> plan_;
    std::vector<int> choices_;
    std::vector<double> positions_;
    std::vector<double> v_, dc_;
    std::vector<Cluster> clusters_;
    std::vector<Link> links_;                                // those of one cluster lie together
    Whole whole_;
    std::vector<double> fixedNow_;
    std::vector<double> scratch_, drawn_;                    // supply currents of this step
    double master_ = 1.0, gridCharge_ = 1.0, idle_ = 1.0, cathodeScale_ = 1.0;
    double saturation_ = 0.0;                                // current of the core beyond its linear part
    double flux_ = 0.0, fluxKeep_ = 1.0, fluxLimit_ = 1.0;
    int used_ = 0;                                           // clusters that are played
    int saturationNode_ = -1;
    bool corePlays_ = true;                                  // its stage is among those that are played
    Stats stats_;
};
} // namespace mr::amp
