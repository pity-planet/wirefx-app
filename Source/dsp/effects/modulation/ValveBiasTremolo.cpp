// Vibrato channel of a valve amplifier: the signal takes two filter paths with
// different phase to the grids of a double triode, and the oscillator moves the bias
// of both in opposite directions.
#include "Modulation.h"
#include "Networks.h"
#include "Valve.h"

#include <complex>

namespace mr::modulation
{
namespace networks
{
void valveHighPath (Net& n)
{
    n.input ("plate");         n.input ("tail");           n.input ("mod");
    n.C ("plate", "a", 500.0e-12); n.R ("a", "h", 68.0e3);
    n.R ("h", "tail", 330.0e3); n.C ("h", "tail", 100.0e-12);
    n.R ("h", "0", 180.0e3);   n.C ("h", "0", 200.0e-12);
    n.C ("h", "g", 100.0e-9);  n.R ("g", "j", 470.0e3);    n.R ("j", "0", 1.0e6);
    n.C ("mod", "j", 100.0e-9);
    n.output ("g");            n.output ("h");
}

int valveLowPath (Net& n)
{
    n.input ("plate");         n.input ("tail");           n.input ("mod");
    n.C ("plate", "a", 2.0e-9); n.R ("a", "h", 68.0e3);
    n.R ("h", "tail", 330.0e3); n.C ("h", "tail", 500.0e-12);
    n.R ("h", "0", 180.0e3);   n.C ("h", "0", 750.0e-12);
    n.C ("h", "g", 100.0e-9);  n.R ("g", "j", 470.0e3);    n.R ("j", "0", 1.0e6);
    n.C ("mod", "j", 100.0e-9);
    n.C ("h", "s", 100.0e-9);
    const int ground = n.variable ("s", "0", 1.0);
    n.output ("g");            n.output ("h");
    return ground;
}

void valveLadder (Net& n)
{
    n.input ("in");            n.R ("in", "q", 12.0e3);
    static constexpr const char* names[6] { "q", "n1", "n2", "n3", "n4", "n5" };
    for (int i = 1; i <= 5; ++i) { n.C (names[i - 1], names[i], 5.0e-9); n.R (names[i], "0", i == 5 ? 500.0e3 : 1.0e6); }
    n.output ("n5");
}
} // namespace networks

namespace
{
constexpr double kChannelSupply = Modulator::kSupply;
constexpr double kSplitter = 0.93;           // of the cathode follower half, only between two chained networks

struct Section
{
    void prepare (double rate)
    {
        networks::valveHighPath (high);
        ground = networks::valveLowPath (low);
        networks::valveLadder (ladder);
        [[maybe_unused]] const bool ok = high.prepare (rate) && low.prepare (rate) && ladder.prepare (rate);
        assert (ok);
        valve.prepare (rate);
    }
    void reset() noexcept { high.reset(); low.reset(); ladder.reset(); valve.reset(); }
    double run (double plate, double tail, double sweep) noexcept
    {
        const double a[3] { plate, tail, sweep }, b[3] { plate, tail, -sweep };
        high.processAll (a); low.processAll (b);
        return ladder.process (valve.run (high.out (0), low.out (0)));
    }
    Net high, low, ladder;
    int ground = 0;
    Modulator valve;
};

struct ValveControl { double sweep, dry, wet; bool two; };

struct ValveVoice
{
    void prepare (double rate, int)
    {
        *this = ValveVoice();
        for (auto& s : section) s.prepare (rate);
        input.set (rate, 3.0);
        coupling.set (rate, 1.0 / (2.0 * kPi * 1.0e6 * 10.0e-9));
        output.set (rate, 1.0 / (2.0 * kPi * 1.0e6 * 10.0e-9));
    }
    void reset() noexcept { for (auto& s : section) s.reset(); input.reset(); coupling.reset(); output.reset(); }
    double run (double x, const ValveControl& c) noexcept
    {
        const double u = coupling.high ((*first) (input.high (x)));
        double y = section[0].run ((*plate) (u), (*tail) (u), c.sweep);
        if (c.two) { y *= between; y = -section[1].run (-kSplitter * y, kSplitter * y, c.sweep); }
        return c.dry * x - c.wet * makeup * output.high (y);
    }
    static constexpr double between = 1.2, makeup = 0.048;
    std::array<Section, 2> section;
    dsp::OnePole input, coupling, output; // the last one leads into the next valve of the amplifier
    const Curve* first = nullptr; const Curve* plate = nullptr; const Curve* tail = nullptr;
};

// Peak voltage at the plate of the oscillator, from its netlist with the middle
// position of the speed switch.
double oscillatorPeak()
{
    constexpr double rate = 2000.0;
    circuit::Circuit c;
    c.input ("kick");
    c.supply ("b", "0", kChannelSupply);
    c.R ("b", "p", 270.0e3);
    c.triode ("p", "g", "k", {});
    c.R ("k", "0", 3.9e3);     c.C ("k", "0", 25.0e-6);
    c.C ("p", "n1", 10.0e-9);  c.R ("n1", "0", 1.0e6);
    c.C ("n1", "n2", 10.0e-9); c.R ("n2", "0", 680.0e3);
    c.C ("n2", "g", 10.0e-9);  c.R ("g", "kick", 1.0e6);
    c.output ("p");
    [[maybe_unused]] const bool ok = c.prepare (rate);
    assert (ok);
    double low = 1.0e9, high = 0.0;
    for (int i = 0; i < 8000; ++i)
    {
        c.process (i < 20 ? 1.0 : 0.0);
        if (i >= 7000) { low = std::min (low, c.out (0)); high = std::max (high, c.out (0)); }
    }
    return 0.5 * (high - low);
}

// What the low-pass, the depth preset and the couplings leave of it at the grid of
// the second splitter.
double sweepShare (double hz, double presetOhms) noexcept
{
    using C = std::complex<double>;
    const C s (0.0, 2.0 * kPi * hz);
    const auto cap = [&s] (double f) { return 1.0 / (s * f); };
    const auto beside = [] (C a, C b) { return a * b / (a + b); };
    // The splitter's own output lifts the foot of its 560k, which so looks 14 times as large.
    const double leak = 560.0e3 / (1.0 - kSplitter);
    const C last = leak + cap (100.0e-9), shunt = beside (beside (C (presetOhms + 150.0e3), cap (20.0e-9)), last);
    const C branch = cap (100.0e-9) + 1.0e6 + shunt, first = beside (cap (100.0e-9), branch);
    return std::abs (first / (220.0e3 + first) * shunt / branch * leak / last);
}

class ValveBiasTremolo : public MonoPedal<ValveVoice, ValveControl>
{
public:
    enum Param { speed, intensity, level, mode, stages, trem, drive, shape, follow, mix, spread, notes };
    using MonoPedal::MonoPedal;

private:
    static constexpr double kCloses = 8.0;    // volts

    void build() override
    {
        MonoPedal::build();
        trace();
        for (auto& v : voice_) { v.first = &first_; v.plate = &plate_; v.tail = &tail_; }
        static const double peak = oscillatorPeak();
        peak_ = peak;
        turn_.prepare (fs()); player_.prepare (fs());
        for (auto& e : edge_) e.prepare (fs(), 60.0);
    }
    void trace()
    {
        const circuit::TriodeModel valve {};
        {
            circuit::Circuit rest;
            rest.supply ("b", "0", kChannelSupply); rest.R ("b", "p", 150.0e3);
            rest.triode ("p", "g", "k", valve); rest.R ("g", "0", 1.0e6); rest.R ("k", "0", 2.2e3);
            rest.output ("k");
            [[maybe_unused]] const bool ok = rest.prepare (48000.0);
            assert (ok);
            rest.process (0.0);
            circuit::Circuit c;
            c.input ("s"); c.R ("s", "g", 68.0e3);
            c.supply ("b", "0", kChannelSupply); c.R ("b", "p", 150.0e3);
            c.supply ("k", "0", rest.out (0)); // 25 uF
            c.triode ("p", "g", "k", valve);
            c.output ("p");
            traceStage<1> (c, -6.0, 6.0, { &first_ });
        }
        const auto splitter = [&valve] (circuit::Circuit& c)
        {
            c.supply ("b", "0", kChannelSupply);
            c.R ("b", "p", 22.0e3); c.R ("k", "t", 1.5e3); c.R ("t", "0", 22.0e3);
            c.triode ("p", "g", "k", valve);
        };
        circuit::Circuit rest;
        splitter (rest);
        rest.R ("g", "t", 1.0e6); rest.output ("t");
        [[maybe_unused]] const bool ok = rest.prepare (48000.0);
        assert (ok);
        rest.process (0.0);
        circuit::Circuit c;
        c.input ("s");
        splitter (c);
        c.supply ("u", "s", rest.out (0)); c.R ("u", "g", 100.0e3); // plate resistance ahead of it
        c.output ("p"); c.output ("t");
        traceStage<2> (c, -90.0, 90.0, { &plate_, &tail_ });
    }
    void clear() noexcept override { MonoPedal::clear(); turn_.reset(); player_.reset(); for (auto& e : edge_) e.snap (1.0); }
    void dials() noexcept override
    {
        const double hz = sweepHz (notes, value (speed), 0.05, 20.0);
        turn_.setHz (hz);
        // The preset never quite reaches zero; the last tenth of the dial takes the
        // oscillator away, which the original leaves to a foot switch.
        // The network alone would give up to 21 V. More than closes a grid only keeps it closed for
        // longer and lets the other half take over, twice per turn: it ends softly before that.
        const double volts = peak_ * sweepShare (hz, 50.0e3 * value (intensity)) * kSplitter * std::min (1.0, value (intensity));
        size_ = kCloses * std::tanh (volts / kCloses);
        // Tremolo grounds the low path; between the two the switch becomes a resistor.
        const double share = picked (mode) == 0 ? 1.0 : value (trem) / 100.0;
        for (auto& v : voice_) for (auto& s : v.section) s.low.set (s.ground, share <= 0.0 ? 1.0e9 : 1.0e6 * std::pow (1.0e-6, share));
        const double g = dsp::dbToGain (-35.0 + 3.5 * value (drive));
        to (in_, 1.0); to (out_, dsp::dbToGain (value (level)));
        to (before_, g); to (dry_, (1.0 - value (mix) / 100.0) / g); to (wet_, value (mix) / 100.0 / g);
        square_ = value (shape) / 100.0; chase_ = value (follow) / 100.0;
        two_ = picked (stages) == 1;
        offset_ = value (spread) / 360.0;
    }
    bool mayLink() const noexcept override { return target (spread) == 0.0f; }
    void unlink() noexcept override { MonoPedal::unlink(); edge_[1] = edge_[0]; }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        faster_ = player_.factor (std::max (std::abs (l), std::abs (r)), chase_);
        const double g = before_.next();
        l *= g; r *= g;
        MonoPedal::frame (l, r);
    }
    void sweep() noexcept override
    {
        for (size_t s = 0; s < 2; ++s)
        {
            const double p = turn_.at ((double) s * offset_);
            const double flat = edge_[s].next (p < 0.5 ? 1.0 : -1.0);
            sweep_[s] = size_ * (sine (p) + square_ * (flat - sine (p)));
        }
        turn_.advance (faster_);
        dryNow_ = dry_.next(); wetNow_ = wet_.next();
    }
    ValveControl control (int s) noexcept override { return { sweep_[(size_t) s], dryNow_, wetNow_, two_ }; }

    Curve first_, plate_, tail_;
    Phase turn_;
    LevelFollower player_;
    std::array<Lag, 2> edge_;
    std::array<double, 2> sweep_ {};
    Ramp before_, dry_, wet_;
    double peak_ = 0.0, size_ = 0.0, square_ = 0.0, chase_ = 0.0, faster_ = 1.0, offset_ = 0.0, dryNow_ = 0.0, wetNow_ = 1.0;
    bool two_ = false;
};
} // namespace

void addValveBiasTremolo (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.valve-bias-tremolo";
    i.name = "Valve Bias Tremolo";
    i.reference = "Vox AC15 (1960) vibrato / tremolo channel, shared with the AC30";
    i.method = Method::circuit;
    i.note = "Preamp, splitter, both filter paths, the double triode with its shared cathode and load, the five-section ladder and the depth network follow the factory drawing. "
             "Valve curves are published fits of the types, the oscillator's size is solved from its netlist and its wave taken as a sine. The power amplifier and the simpler early 1960 tremolo are left out. "
             "The original has three fixed speeds: 6.4, 7.2 and 8.5 Hz. Level, Stages, Trem, Drive, Shape, Follow, Mix, Spread and Note are additions.";
    i.params = {
        hertz ("speed", "Speed", 3.0f, 12.0f, 7.17f, 1.0f, true),
        knob ("intensity", "Intensity", 6.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 3.0f),
        choice ("mode", "Mode", { "Tremolo", "Vibrato" }, 0),
        choice ("stages", "Stages", { "1", "2" }, 0),
        percent ("trem", "Trem", 0.0f),
        knob ("drive", "Drive", 4.0f),
        percent ("shape", "Shape", 0.0f),
        percent ("follow", "Follow", 0.0f),
        percent ("mix", "Mix", 100.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<ValveBiasTremolo> (r, i);
}
} // namespace mr::modulation
