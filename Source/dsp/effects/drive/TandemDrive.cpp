// Two pedals in one box, either of them first: a loud boost whose middle breaks up while the rest stays clean, and a drive of three transistor stages in a row.
//
// No trace of it has been published. The plan is what the maker prints and what a reviewer describes; how it is done is ours:
//
//   Boost   high supply, "almost clean to a full OD", a middle voice that comes in with Gain, a little less below and on top.
//           Two ways through it. The one keeps the whole string and gives way as Gain goes up; the other takes the band from 250 Hz to 2.6 kHz, lifts it
//           and shorts it with a germanium pair, solved with the resistor in front and the capacitor beside it. Both meet in an op-amp with 17 V to live on.
//   Drive   "multiple gain stages", full range, "crunch to filthy", cleans up from the guitar.
//           Three field-effect transistors, each with its load line in closed form: a square law, the bend at the lower end where the channel is all open, the
//           stop at the upper end where it is shut. Between them capacitors that a gate can charge when it is pushed above its source, so that after a hard
//           stroke the resting point sinks and climbs back.
#include "Desk.h"
#include "Linear.h"
#include "../../core/CircuitEffect.h"

namespace mr::drive
{
namespace
{
constexpr double kTandemSupply = 9.0;
double share (double knob) noexcept { return circuit::taperFraction (circuit::Taper::audio, 0.1 * knob); }

// One transistor with a resistor above and one below, the lower with a capacitor beside a part of it. Amperes in mA, ohms in k.
struct Stage
{
    double most = 3.0, off = 1.4, above = 4.7, below = 0.33, slow = 1.0;   // mA at zero volts, cut-off, load, source resistor that brakes the signal, and the one with the capacitor
    double fall = 0.0;                                                     // share per step of the capacitor below
    struct Memory { double source = 0.0, charge = 0.0, gate = 0.0, out = 0.0; };

    // What the drain stands at with `gate` volts at the gate and `held` at the capacitor below.
    double drain (double gate, double held, double& amps) const noexcept
    {
        const double up = gate - held + off; if (up <= 0.0) { amps = 0.0; return kTandemSupply; }
        const double k = most / (off * off), kb = k * below;
        // i = k (up - below i)^2: the root in closed form.
        const double x = (std::sqrt (1.0 + 4.0 * kb * up) - 1.0) / (2.0 * kb), i = k * x * x, v = kTandemSupply - held - i * (above + below);
        if (v >= x) { amps = i; return kTandemSupply - i * above; }
        // The channel is all open: i = k (2 (up - below i) d - d d) with d on the load line, again a parabola. It goes on where the curve above ends.
        const double r = above + below, room = kTandemSupply - held, b = 2.0 * k * (up * r - below * room) + 1.0, a = k * (r - 2.0 * below);
        const double d = 2.0 * room / (b + std::sqrt (std::max (0.0, b * b - 4.0 * a * room)));
        amps = (room - d) / r; return kTandemSupply - amps * above;
    }
    void rest (Memory& m, double& level) const noexcept
    {
        double held = 0.4, i = 0.0; for (int n = 0; n < 60; ++n) { level = drain (0.0, held, i); held += 0.3 * (i * slow - held); } level = drain (0.0, held, i); m = { held, 0.0, 0.0, level };
    }
    double tick (Memory& m, double x, double charging, double leaking) const noexcept
    {
        // A gate half a volt above its source conducts and charges the capacitor in front of it.
        double gate = x - m.charge; const double over = gate - m.source - 0.45;
        if (over > 0.0) { m.charge += charging * over; gate = m.source + 0.45 + 0.15 * std::tanh (over / 0.15); }
        m.charge -= leaking * m.charge;
        // Handed on is the mean over the step, from its ends and its middle: less of the two bends folds back.
        double i, j; const double middle = drain (0.5 * (gate + m.gate), m.source, j), now = drain (gate, m.source, i), mean = (m.out + 4.0 * middle + now) / 6.0;
        m.gate = gate; m.out = now; m.source += fall * (j * slow - m.source); return mean;
    }
};

enum Dial { gainA, gainB, level1st, high1st, cleanWay, midWay, level2nd, high2nd, on1st, on2nd, dials };

struct TandemSide
{
    dsp::Oversampler over; std::array<Ramp, dials> way;
    // boost
    dsp::OnePole in, body, band, top, tilt, cut, out; Clipper::Memory pair; double cap = 0.0;
    // drive
    dsp::OnePole first, second, third, last, miller1, miller2, voice, air; Stage::Memory one, two, three;
};

class Tandem : public Desk<TandemSide>
{
    enum { driveOn, level1, gain1, tone1, order, level2, tone2, gain2, boostOn };
public:
    Tandem() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.tandem", "Tandem Drive", "Keeley D&M Drive",
            "Both sides of the pedal, both foot switches and the switch that puts either of them first. Read: both pages of the maker's instruction card, his product page and a magazine review. They give the controls, a high supply and lots of level on the Boost side, a middle voice that comes in with its Gain, a little less bass and treble there, "
            "and several gain stages in a row, a full range and a lot of sustain on the Drive side. No trace and no measurement was found, so both circuits are ours: on the Boost side a way that stays clean beside a band of 250 Hz to 2.6 kHz that germanium diodes short, added in an op-amp on 17 V; on the Drive side three field-effect transistors solved stage by stage. "
            "The Boost follows the plan of the Klon Centaur, a clean way beside a clipped middle band, with values of our own. The jacks that lead each side to a loop of its own are left out.",
            { toggle ("drive", "Drive", true), dial ("level", "Drive Level", 0, 10, 4), dial ("gain", "Drive Gain", 0, 10, 2.5), dial ("tone", "Drive Tone", 0, 10, 5),
              picker ("order", "Order", 0, { "Drive > Boost", "Boost > Drive" }),
              dial ("level2", "Boost Level", 0, 10, 5), dial ("tone2", "Boost Tone", 0, 10, 5), dial ("gain2", "Boost Gain", 0, 10, 3), toggle ("boost", "Boost", false) });
    }
    double tailSeconds() const noexcept override { return 0.4; }

private:
    static constexpr int kOver = 4;
    static constexpr double kFeed = 2.2e3, kCap = 10.0e-9, kRoom = 7.6;      // in front of the diodes, beside them, and how far the op-amp gets either way

    void setUp() override
    {
        fast_ = kOver * rate();
        both ([&] (TandemSide& s)
        {
            s.over.setFactor (kOver);
            s.in.set (fast_, 8.0); s.body.set (fast_, 250.0); s.band.set (fast_, 2600.0); s.top.set (fast_, 6500.0); s.tilt.set (fast_, 1300.0); s.cut.set (fast_, 50.0); s.out.set (fast_, 5.0);
            s.first.set (fast_, 10.0); s.second.set (fast_, 25.0); s.third.set (fast_, 42.0); s.last.set (fast_, 6.0); s.miller1.set (fast_, 17000.0); s.miller2.set (fast_, 13000.0); s.air.set (fast_, 2800.0);
        });
        // The first takes a guitar without bending much; the second and the third are hotter and shut earlier.
        one_ = { 3.0, 1.5, 3.3, 0.22, 0.47, 0.0 }; two_ = { 2.4, 1.1, 4.7, 0.10, 0.47, 0.0 }; three_ = { 3.2, 1.3, 3.9, 0.15, 0.39, 0.0 };
        for (Stage* t : { &one_, &two_, &three_ }) t->fall = 1.0 / (fast_ * t->slow * 1.0e3 * 47.0e-6);
        one_.rest (rest_[0], still_[0]); two_.rest (rest_[1], still_[1]); three_.rest (rest_[2], still_[2]);
        charging_ = 1.0 / (fast_ * 0.0025); leaking_ = 1.0 / (fast_ * 0.060);
        capOhms_ = 0.5 / (fast_ * kCap);                                      // the trapezoidal rule: the capacitor as a resistor with a source
        const double falls = 1.0 / (1.0 / kFeed + 1.0 / capOhms_);
        pair_.fit (falls, { 2.0e-7, 1.35 * 0.02585, 2.0e-7, 1.35 * 0.02585 });
        falls_ = falls;
    }
    void tune (bool now) noexcept override
    {
        const auto go = [&] (Dial d, double x) { both ([&] (TandemSide& s) { s.way[(size_t) d].to (x, kInterval * kOver, now); }); };
        const double g1 = 0.1 * value (gain1), g2 = 0.1 * value (gain2);
        // From a rough edge to a wall: 34 dB between the ends at the first pot, 16 dB at the second.
        go (gainA, 0.030 * std::pow (50.0, g1)); go (gainB, 0.10 * std::pow (6.3, g1));
        go (level1st, 1.7 * share (value (level1)));
        // The upper half of Tone adds an edge above 2.8 kHz, the lower half closes a low-pass.
        const double t1 = 0.1 * value (tone1); go (high1st, t1 > 0.5 ? 2.4 * (t1 - 0.5) : 0.0);
        const double hz = t1 < 0.5 ? 800.0 * std::pow (15.0, 2.0 * t1) : 12000.0; if (hz != voiceHz_ || now) { voiceHz_ = hz; both ([&] (TandemSide& s) { s.voice.set (fast_, hz); }); }
        go (cleanWay, 1.0 - 0.3 * g2); go (midWay, 0.35 * std::pow (70.0, g2)); go (level2nd, 1.7 * share (value (level2)));
        go (high2nd, dsp::dbToGain (-11.0 + 1.9 * value (tone2)));
        const auto foot = [&] (int p) { const double v = value (p); return v < 1.0e-4 ? 0.0 : v > 0.9999 ? 1.0 : v; };
        go (on1st, foot (driveOn)); go (on2nd, foot (boostOn));
    }
    void clear (TandemSide& s) noexcept override
    {
        s.over.reset(); for (auto* f : { &s.in, &s.body, &s.band, &s.top, &s.tilt, &s.cut, &s.out, &s.first, &s.second, &s.third, &s.last, &s.miller1, &s.miller2, &s.voice, &s.air }) f->reset();
        s.pair = {}; s.cap = 0.0; s.one = rest_[0]; s.two = rest_[1]; s.three = rest_[2];
    }

    using Now = std::array<double, dials>;
    double boost (TandemSide& s, double x, const Now& n) noexcept
    {
        x = s.in.high (x);
        // The band and what the pair leaves of it. The capacitor beside the pair is a source behind capOhms_.
        const double lifted = within (n[midWay] * s.band.low (s.body.high (x)), 2.0 * kRoom), open = falls_ * (lifted / kFeed + s.cap);
        const double v = open - falls_ * pair_.amps (open); s.cap = 2.0 * v / capOhms_ - s.cap;
        double y = 1.7 * (n[cleanWay] * x + 2.6 * v); y = kRoom * std::tanh (y / kRoom * (1.0 + 0.06 * y / kRoom));
        const double low = s.tilt.low (y); y = low + n[high2nd] * (y - low);
        return n[level2nd] * s.out.high (0.35 * s.cut.high (y) + 0.65 * s.top.low (s.cut.high (y)));
    }
    double drive (TandemSide& s, double x, const Now& n) noexcept
    {
        double y = one_.tick (s.one, s.first.high (x), charging_, leaking_) - still_[0];
        y = two_.tick (s.two, n[gainA] * 2.0 * s.second.high (s.miller1.low (y)), charging_, leaking_) - still_[1];
        y = three_.tick (s.three, n[gainB] * s.third.high (s.miller2.low (y)), charging_, leaking_) - still_[2];
        y = s.last.high (y); const double dark = s.voice.low (y); y = dark + n[high1st] * (dark - s.air.low (dark));
        return -n[level1st] * y;                                                  // three stages turn the wave round
    }
    static double within (double v, double most) noexcept { return v > -most ? (v < most ? v : most) : (v <= -most ? -most : 0.0); }

    double run (TandemSide& s, double x) noexcept override
    {
        const bool boostFirst = picked (order) == 1;
        return s.over.process (within (kFullScaleVolts * x, 12.0), [&] (double v)
        {
            Now n; for (size_t i = 0; i < dials; ++i) n[i] = s.way[i].next();
            const auto a = [&] (double z) { return n[on1st] > 0.0 ? z + n[on1st] * (drive (s, z, n) - z) : z; };
            const auto b = [&] (double z) { return n[on2nd] > 0.0 ? z + n[on2nd] * (boost (s, z, n) - z) : z; };
            return boostFirst ? a (b (v)) : b (a (v));
        }) / kFullScaleVolts;
    }

    Stage one_, two_, three_; Stage::Memory rest_[3]; double still_[3] {};
    Clipper pair_; double fast_ = 192000.0, charging_ = 0.0, leaking_ = 0.0, capOhms_ = 1.0, falls_ = 1.0, voiceHz_ = 0.0;
};
} // namespace

void addTandemDrive (Registry& r) { enter<Tandem> (r); }
} // namespace mr::drive
