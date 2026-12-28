// A wah with its coil, whose pedal is a lamp.
//
// The filter is the one of a wah pedal: a transistor, a coil and a capacitor that seems to grow with
// the gain in front of it. Where the wah has its treadle, two op-amps stand here, and the second one's
// feedback is a photocell. The lamp hangs on one side of a pair of transistors, so it does not follow
// the string in proportion: it changes over from dark to light within a tenth of a volt, and more
// playing holds the filter open instead of driving it further.
//
//   transistor, coil, both couplings, growing capacitor     solved together, one unknown
//   detector and storage                                    a precision rectifier, 1 k and 1 uF, 68 k
//   lamp                                                    the pair's own curve; the cell is an assumption
#include "FilterBlock.h"
#include "../dynamics/Kernel.h"
#include "../../core/CircuitEffect.h"

#include <atomic>

namespace mr::filter
{
namespace
{
class CoilCircuit
{
public:
    void prepare (double raised, int over) noexcept
    {
        const double rate = raised / over; perOver_ = 1.0 / over;
        r3_ = 0.5 / (raised * 33.0e-9); gin_ = 1.0 / (68.0e3 + r3_);
        coil_ = 2.0 * raised * 0.7; gL_ = 1.0 / (coil_ + kWinding);
        g10_ = 2.0 * raised * 8.2e-9; r8_ = 0.5 / (raised * 47.0e-9); g13_ = 1.0 / (150.0e3 + r8_); g9_ = 2.0 * raised * 220.0e-12;
        r14_ = 0.5 / (rate * 0.1e-6); charge_ = 1.0 - std::exp (-1.0 / (rate * 1.0e-6 * 1.0e3)); bleed_ = std::exp (-1.0 / (rate * 1.0e-6 * 68.0e3));
        light_ = 1.0 - std::exp (-1.0 / (0.004 * rate)); dark_ = 100.0e3 / 0.040 / rate;
        setPeak (60.0e3); setSense (0.5); reset();
    }
    void setPeak (double ohms) noexcept   { sum_ = 1.0 / (kG5 + gL_ + g10_ + 1.0 / (4.7e3 + ohms)); perBase_ = 1.0 / (gin_ + kG5 - kG5 * kG5 * sum_); }
    void setSense (double turn) noexcept  { share_ = (4.7e3 + 50.0e3 * turn) / 54.7e3; r23_ = 22.0e3 + 54.7e3 * share_ * (1.0 - share_); }
    void setDown (bool down) noexcept     { down_ = down; }
    void setOffset (double volts) noexcept { offset_ = volts; }
    void reset() noexcept
    {
        e3_ = coilAmps_ = coilVolts_ = h10_ = e8_ = h9_ = vbe_ = 0.0; e14_ = 0.0; store_ = kRest;
        cell_ = 1.0 / ohmsAt (lamp()); now_ = goal_ = cell_ + 1.0 / 330.0e3; stride_ = 0.0;
    }
    // Once per sample: the rectifier, its capacitor, the lamp and the cell.
    void detect (double x) noexcept
    {
        const double i = (share_ * x - e14_) / (r23_ + r14_); e14_ += 2.0 * r14_ * i;
        const double top = std::min (kRest - 1.0e6 * i, 7.4);                  // only what goes up passes the diode
        store_ *= bleed_;
        if (top > store_) store_ += charge_ * (top - store_);
        store_ = std::max (store_, kRest);
        const double goal = 1.0 / ohmsAt (lamp());
        cell_ = goal > cell_ ? cell_ + light_ * (goal - cell_) : (cell_ + dark_ * goal * goal) / (1.0 + dark_ * cell_);
        now_ = goal_; goal_ = cell_ + 1.0 / 330.0e3; stride_ = (goal_ - now_) * perOver_;
    }
    double run (double x) noexcept
    {
        now_ += stride_;
        const double back = 1.0 / (now_ + g9_), m = kLoad * g13_ * back; double n = (e8_ * g13_ + h9_) * back;
        const double pull = gL_ * (coilVolts_ + (coil_ - kWinding) * coilAmps_);
        double p = (gin_ * (x - e3_) + kG5 * sum_ * (g10_ * n + h10_ - pull)) * perBase_, k = (kG5 * sum_ * g10_ * m + 1.0 / kBeta) * perBase_, amps = collector (p, k);
        double o = n - m * amps;
        if (std::abs (o) > kRail) { o = std::copysign (kRail, o); p = (gin_ * (x - e3_) + kG5 * sum_ * (g10_ * o + h10_ - pull)) * perBase_; k = perBase_ / kBeta; amps = collector (p, k); }
        const double base = p - k * amps, tank = (kG5 * base + g10_ * o + h10_ - pull) * sum_;
        e3_ += 2.0 * r3_ * gin_ * (x - base - e3_);
        coilAmps_ = gL_ * tank + pull; coilVolts_ = tank;
        h10_ = 2.0 * g10_ * (tank - o) - h10_;
        e8_ += 2.0 * r8_ * g13_ * (kLoad * amps - e8_);
        h9_ = 2.0 * g9_ * o - h9_;
        return kLoad * amps;
    }
    // Where the coil and the grown capacitor meet.
    double hertz() const noexcept { return 1.0 / (2.0 * kPi * std::sqrt (0.7 * 8.2e-9 * (1.0 + kLoad / (kEmitter + kVt / kIdle) / (150.0e3 * now_)))); }
    long long failures() const noexcept { return count_.failures; }

private:
    static constexpr double kBias = 5.1, kRest = kBias * 150.0 / 172.0, kRail = 3.2;
    static constexpr double kEmitter = 470.0, kIdle = 0.21e-3, kBeta = 300.0, kLoad = 1.0 / (1.0 / 22.0e3 + 1.0 / 100.0e3 + 1.0 / 470.0e3), kMost = 0.215e-3;
    static constexpr double kG5 = 1.0 / 1.5e3, kWinding = 55.0;

    // The transistor's current beside its rest, for a base behind k ohms.
    double collector (double p, double k) noexcept
    {
        double i = 0.0;
        vbe_ = dynamics::solvePort (p, -(k + kEmitter), vbe_, kVt, i, count_, [] (double v, double& c, double& d) { const double e = kIdle * dynamics::fastExp (std::min (v / kVt, 30.0)); c = e - kIdle; d = e / kVt; });
        // The collector can come down to the emitter and no further.
        const double over = i - 0.75 * kMost;
        return over <= 0.0 ? i : 0.75 * kMost + 0.25 * kMost * std::tanh (over / (0.25 * kMost));
    }
    double lamp() const noexcept
    {
        const double v = ((down_ ? 2.0 * kBias - store_ : store_) - kBias) * 820.0 / 10.82e3 - kBias * 820.0 / 77.0e3 + offset_;
        return 1.2e-3 / (1.0 + std::exp (std::clamp (-v / kVt, -40.0, 40.0)));
    }
    // The photocoupler is not named with data: 3 k in full light, growing a little faster than the light falls.
    static double ohmsAt (double amps) noexcept { return std::min (3.0e3 * std::pow (1.2e-3 / std::max (amps, 1.0e-9), 1.1), 3.0e6); }

    dynamics::SolverCount count_;
    double r3_ = 0.0, gin_ = 0.0, coil_ = 0.0, gL_ = 0.0, g10_ = 0.0, r8_ = 0.0, g13_ = 0.0, g9_ = 0.0, r14_ = 0.0, charge_ = 0.0, bleed_ = 1.0, light_ = 1.0, dark_ = 0.0, perOver_ = 1.0;
    double sum_ = 1.0, perBase_ = 1.0, share_ = 0.5, r23_ = 22.0e3, offset_ = 0.0;
    double e3_ = 0.0, coilAmps_ = 0.0, coilVolts_ = 0.0, h10_ = 0.0, e8_ = 0.0, h9_ = 0.0, vbe_ = 0.0, e14_ = 0.0, store_ = kRest, cell_ = 1.0e-6, now_ = 1.0e-6, goal_ = 1.0e-6, stride_ = 0.0;
    bool down_ = false;
};

class CoilTouch : public FilterBlock
{
public:
    enum Param { peak, sens, drive, offset, mix, level };
    explicit CoilTouch (const EffectInfo& i) : FilterBlock (i, kOver) {}
    double tailSeconds() const noexcept override { return 0.3; }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int) const noexcept override { return "Filter"; }                  // hertz
    float readout (int) const noexcept override { return shown_.load (std::memory_order_relaxed); }

protected:
    static constexpr int kOver = 2;                 // the transistor bends gently, and the coil stands behind it
    void start() override { for (auto& s : side_) { s.over.setFactor (kOver); s.circuit.prepare (rate() * kOver, kOver); } }
    void clear() noexcept override { control(); for (auto& s : side_) { s.over.reset(); s.circuit.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }
    void control() noexcept override
    {
        for (auto& s : side_)
        {
            s.circuit.setPeak (100.0e3 * trackFraction (Track::audio, value (peak) / 10.0)); s.circuit.setSense (value (sens) / 10.0);
            s.circuit.setDown (selected (drive) == 1); s.circuit.setOffset (0.02 * value (offset));
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            s.circuit.detect (in[i] * kFullScaleVolts);
            out[i] = s.over.process (in[i] * kFullScaleVolts, [&s] (double v) { return s.circuit.run (v); }) / kFullScaleVolts;
        }
        if (side == 0) shown_.store ((float) s.circuit.hertz(), std::memory_order_relaxed);
    }
private:
    struct Side { dsp::Oversampler over; CoilCircuit circuit; };
    std::array<Side, 2> side_;
    std::atomic<float> shown_ { 0.0f };
};
} // namespace

void addCoilTouch (Registry& r)
{
    EffectInfo i;
    i.id = "filter.env-coil"; i.name = "Coil Touch"; i.category = "Filter"; i.reference = "BOSS TW-1 T Wah";
    i.method = Method::circuit;
    i.note = "Transistor, 700 mH coil, the capacitor that grows with the gain, detector and the pair that lights the lamp are solved from the maker's drawing. "
             "Three values are hard to read there and taken as 8.2 nF, 1 uF and 68 k. The photocoupler has no data: 3 kilohm in full light and a cell that needs 4 ms to open are assumed, which sets the highest note of the sweep. "
             "The buffers are ideal. Trim does what the trimmer inside does; Mix and Level are additions.";
    ParamSpec trim = knob ("offset", "Trim", 0.0f); trim.min = -5.0f; trim.max = 5.0f;
    i.params = { knob ("peak", "Peak", 7.0f), knob ("sens", "Sens", 5.0f), choice ("drive", "Drive", { "Up", "Down" }, 0),
                 trim, percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, -6.0f) };
    addBlock<CoilTouch> (r, i);
}
} // namespace mr::filter
