#pragma once
// Circuit solver of the drive family. A pedal is written down as text, one part
// per line, and solved as nodal equations with its own nonlinear devices. How the
// text looks and how a block is added is described in Docs/drive-engine.md.
//
// What makes it fast enough for a whole pedal at eight times the sample rate:
//
//   - the netlist is cut by itself wherever nothing flows back (op-amp inputs and
//     outputs, insulated gates), and the pieces are solved one after the other. Where
//     next to nothing flows back (R>, QB) the text can ask for a cut: the small current
//     then acts one step late, a few microseconds;
//   - within a piece only the devices that conduct take part in the iteration. A
//     transistor in its normal range is one unknown, not two; an op-amp inside its
//     rails and well below its slew rate is linear and costs none;
//   - a follower that never leaves its straight range (QL, JL) can be replaced by its
//     tangent at the operating point;
//   - the linear remainder is a small matrix whose columns are summed four at a time.
//
//   rows = constant + X x + U u + K i(v)      rows: device voltages, new states, outputs
//
// Two channels share one Net and have a State each: their controls are the same.
//
// compile() and prepare() allocate. settle(), setPot(), setSelector() and process() do not.

#include "../../core/Circuit.h"

#include <map>
#include <string>
#include <vector>

#if defined (_MSC_VER)
 #define DRIVE_ALWAYS_INLINE __forceinline
#else
 #define DRIVE_ALWAYS_INLINE inline __attribute__ ((always_inline))
#endif

namespace mr::drive
{
// A switch of the pedal. Parts written as "[name=choice] ..." exist only then.
struct Selector { std::string name; std::vector<std::string> choices; };

class Net
{
public:
    // Everything that changes from sample to sample.
    struct State
    {
        std::vector<double> x, v, before, node;   // capacitors, device voltages now and one step earlier, nodes
        std::vector<double> lo, hi;               // by device voltage: outside of this a resting device wakes up
        std::vector<double> reach;                // and so far a conducting one may still be from its last guess
        std::vector<unsigned char> on;            // devices that conducted last time
        std::vector<int> awake, list, version;    // how many of them, which ones, and for which matrix `near` was made
        std::vector<double> near, scratch;        // what the conducting devices of a piece do to each other's voltages
        std::vector<double> path;                 // clippers, by piece: open voltage, current and integral of the last step; outputs then
        std::vector<double> earlier, inputs, flow; // with fineSteps(): capacitors and outer voltages one step earlier; currents now and the two steps before
        circuit::SolverStats stats;
        int lost = 0;                             // samples in a row in which some piece was not solved
    };

    // `whole` ignores the requests to simplify (R>, QB, QL, JB, JL) and solves those parts
    // exactly: slow, and what the tests compare the quick version with.
    bool compile (const std::string& text, const std::vector<Selector>& selectors, bool whole = false);
    const std::string& error() const noexcept { return error_; }   // what is wrong with the text
    // False when the operating point cannot be found.
    bool prepare (double sampleRate, State&);

    int  pot (const std::string& name) const;                      // -1 when there is none
    int  selector (const std::string& name) const;
    // Goes back and takes a step again in small ones wherever a device's current bends by more
    // than `volts`, and hands on means. Much less folds back, and only the bends cost time.
    // Before compile(); 0 volts switch it off.
    void fineSteps (double volts, int parts = 8) noexcept { bend_ = volts; parts_ = parts; }
    void setPot (int id, double position) noexcept;                // 0..1, the taper is applied here
    void setSelector (int id, int choice) noexcept;                // call settle() afterwards

    // Puts a state at the operating point of the present control positions.
    bool settle (State&) noexcept;
    double process (State&, double volts) noexcept;

    // --- for tests --------------------------------------------------------------
    // Voltage of a node after settle(). While running only nodes between pieces are kept, and
    // those asked for by observe() before compile().
    double voltage (const State&, const std::string& node) const;
    void observe (std::vector<std::string> nodes) { observed_ = std::move (nodes); }
    int numPieces() const noexcept { return (int) pieces_.size(); }
    std::string describe() const;                                  // the pieces and their sizes

private:
    enum class Law { junction, pair, channel, plate, grid, slew, rails, leak };
    enum Kind : int { free_ = 0, supply_, inputNode_, driven_ };

    struct Condition { int selector = -1; unsigned choices = 0; };
    // Where a voltage comes from, seen from one piece.
    struct Ref       { int local = -1, outer = -1; double volts = 0.0; };
    struct Resistor  { int a, b; double g; Condition when; bool oneWay; };   // one way: a does not feel it at once
    struct Pot       { std::string name; int low, wiper, high; double ohms; char taper; double position; Condition when; int piece[2]; };
    struct Reactive  { int a, b; double value; bool coil; Condition when; double g; int at; };
    struct OpAmp     { int plus, minus, out; double gm, g0, cc, hi, lo; bool follower; double gc; int at; };
    // How a state gives its voltage together with the one a step earlier (now, then), and the
    // conductance behind it: with these a state changes from one step size to the other.
    struct Change    { double now = 0.0, then = 0.0, g = 0.0; };
    struct Coil      { int p1, tap, p2, s1, s2; double ratio, winding; };
    struct Inject    { int node; double share; };                 // current into a node per ampere of the device
    struct Limit     { Law law; double tolerance, vt, critical, hi, lo; };
    struct Port      { int a, b; Limit limit; int at; };
    // A device as the inner loop wants it.
    struct Live
    {
        Law law = Law::junction;
        int numPorts = 0, port[2] {};
        double p[6] {};
        double lo[2] {}, hi[2] {};                // carries nothing worth counting while its ports are in here
        bool enabled = true, diode = false;
    };
    struct Branch    { Live live; std::vector<Inject> into; double offset; Condition when; bool straight = false; double current = 0.0, slope[2] {}, at[2] {}; }; // straight: its tangent will do
    struct DiodeText { int a, b; double is, n; Condition when; };
    // A current that reaches its node one step late, kept in State::node behind the nodes.
    struct Late      { int target; double share; int resistor, branch; int slot; };

    struct Piece
    {
        std::vector<int> nodes, outer, outputs;   // solved here, needed here, needed later
        std::vector<int> resistors, tracks, reactive, opamps, coils, branches, ports; // tracks: pot * 2 + half
        int size = 0;                             // unknowns
        int clip = -1;                            // a buffer on its own: this op-amp, no matrix
        int states = 0, stateRow = 0, outputRow = 0, stride = 0; // rows: device voltages, states, outputs
        std::vector<std::pair<int, int>> late;    // device, slot
        int xAt = 0, vAt = 0, onAt = 0, nearAt = 0, listAt = 0, outerAt = 0, index = 0; // where its part of the State begins
        int pathAt = 0;
        int clipper = -1;                         // the only device, when that is a diode or a pair
        int version = 0;                          // goes up with every new matrix
        std::vector<double> columns;              // one per state, then one per outer node
        std::vector<double> constant, currents;   // `currents`: one column per device
        std::vector<double> weight;               // volts an ampere of the device makes at its own ports
        std::vector<Change> change;               // by state
        std::vector<Live> live;
        std::vector<Limit> limits;                // by port
        bool dirty = false;
    };

    // text
    int  node (const std::string& name);
    bool readLine (const std::string& line, bool whole);
    bool readPart (const std::vector<std::string>& words, Condition, bool whole);
    bool fail (const std::string& why);
    int  addPort (int a, int b, Limit);
    Branch& addBranch (Law, std::vector<int> ports, std::vector<Inject>, Condition);
    void addJunction (int a, int b, double is, double n, std::vector<Inject>, Condition);
    void addPair (int a, int b, double is1, double n1, double is2, double n2, Condition);
    void addTransistor (int c, int b, int e, double is, double bf, double br, bool pnp, double leakage, Condition);
    void addChannel (int d, int g, int s, double beta, double threshold, double lambda, Condition);
    void joinDiodes();
    // pieces
    bool cut();
    bool sortRings (std::vector<int>& ringOf, const std::vector<std::vector<int>>& needs) const;
    bool arrange (const std::vector<int>& ringOf);
    double cost() const noexcept;
    int  root (int node) noexcept;
    Ref  refer (int piece, int node) const noexcept;
    int  outerIndex (int piece, int node) const noexcept;
    bool enabled (const Condition&) const noexcept;
    bool drives (const Branch&, int node) const noexcept;
    bool build (int piece, bool dc, bool small = false) noexcept;
    // running
    static void evaluate (const Live&, const double* v, double& current, double* slope) noexcept;
    static double limited (const Limit&, double next, double old) noexcept;
    struct Slice { double *v, *before, *lo, *hi, *reach; unsigned char* on; int *awake, *list, *version; double *near, *scratch, *flow; }; // of a State, for one piece
    static void watch (const Piece&, const Slice&) noexcept;
    static void gather (const Piece&, const Slice&) noexcept;
    static constexpr int kMostFew = 14;
    template <int N> static int solveHere (const Piece&, double* rows, const Slice&, double* node) noexcept;
    template <int N> static int solveFew (const Piece&, double* rows, const Slice&, double* node) noexcept;
    static void average (const Piece&, double* rows, const Slice&, double* path) noexcept;
    static int  creep (const Piece&, double* rows, const Slice&, double* node) noexcept;
    static bool step (const Piece&, double* rows, const double* weight, const Slice&, double* node, circuit::SolverStats&) noexcept;
    static bool stepHere (const Piece&, double* rows, const double* weight, const Slice&, double* node, circuit::SolverStats&) noexcept;
    static bool rescue (const Piece&, double* rows, const Slice&, double* node, circuit::SolverStats&) noexcept;
    bool again (int piece, double* rows, const double* weight, const unsigned char* on, State&, double* whole, double* late) const noexcept;
    static int  solveAwake (const Piece&, double* rows, const Slice&, double* node) noexcept;
    static int  solve (const Piece&, double* rows, const Slice&, int maxIterations, double* node, double* currents) noexcept;
    DRIVE_ALWAYS_INLINE Slice slice (const Piece& p, State& s) const noexcept { return { s.v.data() + p.vAt, s.before.data() + p.vAt, s.lo.data() + p.vAt, s.hi.data() + p.vAt, s.reach.data() + p.vAt, s.on.data() + p.onAt, s.awake.data() + p.index, s.list.data() + p.listAt, s.version.data() + p.index, s.near.data() + p.nearAt, s.scratch.data(), bend_ > 0.0 ? s.flow.data() + 3 * p.onAt : nullptr }; }
    bool settle (int piece, State&, bool warm) noexcept;
    double settleLate (State&) noexcept;

    std::map<std::string, int> names_;
    std::string error_;
    std::vector<std::string> observed_;
    std::vector<Selector> selectors_;
    std::vector<int> choice_;
    std::vector<Resistor> resistors_;
    std::vector<Pot> pots_;
    std::vector<Reactive> reactive_;
    std::vector<OpAmp> opamps_;
    std::vector<Coil> coils_;
    std::vector<DiodeText> diodes_;
    std::vector<Port> ports_;
    std::vector<Branch> branches_;
    std::vector<Piece> pieces_, small_;           // small_: the same for the small steps
    std::vector<Late> late_;
    std::vector<int> kind_, uses_, parent_, pieceOf_, localOf_; // by node
    std::vector<double> volts_;                   // of the supplies, by node
    std::vector<double> work_;
    int input_ = -1, output_ = -1, slots_ = 0;
    double fs_ = 48000.0;
    bool ready_ = false, dirty_ = false;
    double bend_ = 0.0;                           // volts, see fineSteps()
    int parts_ = 8;
};
} // namespace mr::drive
