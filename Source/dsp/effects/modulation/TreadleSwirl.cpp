// The vibe in the shell of a wah: four op-amp stages, each with a light-emitting diode and a cell of its own, a
// constant-current oscillator whose speed is under the foot, two diodes that round its triangle, and a high-pass of
// second order behind the mixer. Values of the maker's drawing of July 1991.
#include "LitSweep.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
constexpr double kReference = 4.5, kStageSwing = 3.1;   // volts: half of the regulated nine, and what the op-amps can swing from there

// A capacitor of 15 uF between two thresholds of a CMOS trigger. The square wave reaches it through 1k, a bridge of diodes and
// a field-effect transistor with resistors in its source, which holds the current constant both ways: the treadle is one of
// those resistors. Near the top there is hardly any voltage left for the transistor and the way up gets slower.
SolvedSweep solveHeel()
{
    SolvedSweep sweep;
    constexpr double farads = 15.0e-6, high = 9.0, bridge = 1.1, series = 1.0e3, source = 1.0e3, trimmer = 1.25e3, treadle = 50.0e3;
    constexpr double saturation = 6.0e-3, pinchOff = 1.8;
    // Trigger input: 100k from the capacitor, 470k from the output, 750k to ground, turning at half the supply.
    constexpr double sum = 1.0 / 100.0e3 + 1.0 / 470.0e3 + 1.0 / 750.0e3, top = 0.5 * high * sum * 100.0e3, bottom = top - high * 100.0 / 470.0;
    constexpr int kSlices = 48;
    const auto current = [=] (double left, double ohms)
    {
        const double beta = saturation / (pinchOff * pinchOff);
        double lo = 0.0, hi = saturation;
        for (int k = 0; k < 40; ++k)
        {
            const double i = 0.5 * (lo + hi), over = pinchOff - i * ohms, across = left - i * (ohms + series);
            const double drain = over <= 0.0 || across <= 0.0 ? 0.0 : (across >= over ? beta * over * over : beta * (2.0 * over - across) * across);
            (drain > i ? lo : hi) = i;
        }
        return std::max (lo, 1.0e-6);
    };
    for (int place = 0; place <= SolvedSweep::kPlaces; ++place)
    {
        const double ohms = source + trimmer + speedPot (treadle, (double) place / SolvedSweep::kPlaces);
        std::array<double, 2 * kSlices + 1> when {};
        const auto level = [=] (int k) { return bottom + (top - bottom) * (double) (k <= kSlices ? k : 2 * kSlices - k) / kSlices; };
        for (int k = 0; k < 2 * kSlices; ++k)
        {
            const double v = 0.5 * (level (k) + level (k + 1)), left = k < kSlices ? high - bridge - v : v - bridge;
            when[(size_t) k + 1] = when[(size_t) k] + farads * (top - bottom) / kSlices / current (left, ohms);
        }
        sweep.keep ((size_t) place, 1.0 / when.back(), [&] (double t)
        {
            const double now = t * when.back(); int k = 0;
            while (k < 2 * kSlices - 1 && when[(size_t) k + 1] < now) ++k;
            return dsp::lerp (level (k), level (k + 1), (now - when[(size_t) k]) / (when[(size_t) k + 1] - when[(size_t) k]));
        });
    }
    return sweep;
}
const SolvedSweep& heelSweep() { static const SolvedSweep solved = solveHeel(); return solved; }

// 43k into two silicon diodes back to back, with the 50k of INTENSITY and 20k behind it beside them.
double roundedTriangle (double volts) noexcept
{
    double d = 0.4 * volts;
    for (int k = 0; k < 40; ++k)
    {
        const double e = d / (1.752 * circuit::kVt), i = 2.0 * 2.52e-9 * std::sinh (e), g = 2.0 * 2.52e-9 * std::cosh (e) / (1.752 * circuit::kVt);
        d -= std::clamp (((d - volts) / 43.0e3 + d / 70.0e3 + i) / (1.0 / 43.0e3 + 1.0 / 70.0e3 + g), -0.05, 0.05);
    }
    return d;
}

// Milliamperes in each of the four diodes: an amplifier with a gain of 8.5, an emitter follower, 3.9k for each.
double diodeCurrent (double wiper, double rest) noexcept
{
    const double driver = std::clamp (rest + 8.5 * wiper, 0.7, 8.3), over = driver - 0.6 - 1.7, knee = 0.12;
    return 1.0e3 / (3.9e3 + 4.0 * 43.0) * (over > 10.0 * knee ? over : knee * std::log1p (std::exp (over / knee)));
}

struct SwirlControl { double siemens, dry, wet, direct; };

struct SwirlVoice
{
    static constexpr double kFarads[4] { 330.0e-12, 1.5e-9, 15.0e-9, 3.3e-9 };

    void prepare (double rate, int)
    {
        *this = SwirlVoice();
        input.set (rate, 1.0 / (2.0 * kPi * 3.9e6 * 0.1e-6));
        for (size_t i = 0; i < 4; ++i) stage[i].prepare (rate, kFarads[i]);
        charge = 1.0 / (2.0 * rate * 2.2e-6);
        // Mixer node -> jack: the high-pass around the first half of the last op-amp, its follower, 2.2k and 2.2k.
        out.input ("x");
        out.C ("x", "y", 0.1e-6);  out.C ("y", "p", 0.1e-6);  out.R ("p", "0", 68.0e3);
        out.opamp ("p", "m", "o"); out.R ("o", "m", 27.0e3);  out.R ("m", "0", 47.0e3);  out.R ("y", "o", 68.0e3);
        out.C ("o", "c", 15.0e-6); out.R ("c", "j", 2.2e3);   out.R ("j", "0", 2.2e3);
        out.output ("j");
        [[maybe_unused]] const bool ok = out.prepare (rate);
        assert (ok);
    }
    void reset() noexcept { input.reset(); for (auto& s : stage) s.reset(); out.reset(); volts = amps = 0.0; }
    double run (double x, const SwirlControl& c) noexcept
    {
        const double p = rail (2.0 * input.high (x), kStageSwing);
        double y = p;
        for (auto& s : stage) y = rail (s.run (y, c.siemens), kStageSwing);
        // The direct sound comes through 2.2k and 2.2 uF, the shifted one through 2.2k. The switch opens the first way.
        const double held = volts + charge * amps, k = c.direct * 2.2e3 / (2.2e3 + charge);
        const double node = (k * (c.dry * p - held) + c.wet * y) / (1.0 + k);
        amps = k * (c.dry * p - held - node) / 2.2e3; volts = held + charge * amps;
        return out.process (node);
    }
    dsp::OnePole input;
    std::array<AllPass, 4> stage;
    Net out;
    double charge = 0.0, volts = 0.0, amps = 0.0;
};

class TreadleSwirl : public SweptPedal<SwirlVoice, SwirlControl>
{
public:
    enum Param { speed_, intensity, mode, bias, mix, level, spread, notes };
    explicit TreadleSwirl (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 0.8; }

private:
    // Cell beside its diode: 14k at a milliampere, 3.9M beside it in the dark.
    static constexpr double kSiemens = 1.0 / 14.0e3, kDark = 1.0 / 3.9e6;

    void build() override
    {
        SweptPedal::build();
        heel_ = &heelSweep();
        bend_.fill (-1.1, 1.1, roundedTriangle);
        for (auto& c : cell_) c.prepare (fs(), 0.007);
        direct_.seconds (fs(), 0.008);
    }
    void clear() noexcept override { direct_.snap (picked (mode) == 0 ? 1.0 : 0.0); SweptPedal::clear(); }
    void panel() noexcept override
    {
        speed (heel_->speed (value (speed_) / 10.0), 0.05, 20.0);
        place_ = heel_->placeOf (hertz());
        share_ = (20.0 + 5.0 * value (intensity)) / 70.0;      // 20k below the pot: the sweep never stops
        const double b = value (bias); rest_ = b < 50.0 ? 4.5 + 0.010 * b : 5.0 + 0.048 * (b - 50.0);      // the trimmer reaches upwards only: from the 4.5 V of the half battery
    }
    double light (double p) const noexcept { return diodeCurrent (share_ * bend_ (heel_->at (place_, p)), rest_); }
    // The cell is still on its way to the light of this moment: a third of a turn is played through beforehand.
    void start (size_t s, double p) noexcept override
    {
        constexpr int kSteps = 160;
        const double turn = 0.35 / std::max (hertz(), 0.05), step = std::min (turn, 0.4) / kSteps;
        const auto at = [&] (int k) { const double q = p - (double) k * step * hertz(); return light (q - std::floor (q)); };
        cell_[s].snap (at (kSteps));
        for (int k = kSteps; k-- > 0;) cell_[s].coarse (at (k), step);
    }
    void move (size_t s, double p) noexcept override { cell_[s].next (light (p)); if (s == 0) direct_.next (picked (mode) == 0 ? 1.0 : 0.0); }
    SwirlControl control (int s) noexcept override { return { kDark + kSiemens * cell_[(size_t) s].value(), dryNow_, wetNow_, direct_.value() }; }

    const SolvedSweep* heel_ = nullptr;
    Curve bend_;
    std::array<CarrierCell, 2> cell_;
    Lag direct_;
    double place_ = 0.5, share_ = 1.0, rest_ = 5.0;
};
} // namespace

void addTreadleSwirl (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.treadle-swirl";
    i.name = "Treadle Swirl";
    i.reference = "Dunlop Rotovibe JH-4S";
    i.method = Method::circuit;
    i.note = "Part by part after the maker's drawing of July 1991: an amplifier with a gain of two, four op-amp stages with 330 pF, 1.5, 15 and 3.3 nF, the passive mixer that the Chorus / Vibrato switch opens, the high-pass at 23 Hz behind it and the divider at the jack. "
             "No lamp: each cell sits beside a light-emitting diode, driven in a straight line by an amplifier and one transistor. The oscillator charges its capacitor with a constant current that the treadle sets, and with a transistor of ordinary values it runs from 0.56 to 9.6 Hz, where the manual of the later JD-4S prints 0.55 to 9.5. Intensity stands on a fixed resistor, so the sweep never stops altogether. "
             "Resistance and speed of the cells and the taper of the treadle are not on the drawing and are our choice. Bias is the trimmer inside the pedal; Mix, Level, Spread and Note are additions.";
    i.params = {
        speedKnob ("speed", "Speed (Treadle)", 4.0f),
        knob ("intensity", "Intensity", 8.0f),
        choice ("mode", "Mode", { "Chorus", "Vibrato" }, 0),
        percent ("bias", "Bias (inside)", 50.0f),
    };
    addExtras (i.params, 0.2f);
    addBlock<TreadleSwirl> (r, i);
}
} // namespace mr::modulation
