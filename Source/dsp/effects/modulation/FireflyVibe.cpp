// The vibe that runs on nine volts: op-amps in the place of the transistor splitters, a lamp on the collector of a single
// transistor that has to share the battery with it, and a sine oscillator whose swing grows with its speed.
#include "LitSweep.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
constexpr double kSupply = 8.6, kSwing = 3.2;           // volts behind the diode at the jack; what the op-amps swing from the middle

// Two transistors as one follower, three capacitors of 1 uF and two equal legs back from its emitter; the diodes lie across the
// middle capacitor. Followed from its first large kick until it has settled, at thirteen places of the double potentiometer.
SolvedSweep solveFirefly()
{
    SolvedSweep sweep;
    constexpr int kPerTurn = 60, kTurns = 26;
    for (int place = 0; place <= SolvedSweep::kPlaces; ++place)
    {
        const double leg = 4.7e3 + 100.0e3 * (1.0 - (double) place / SolvedSweep::kPlaces), rate = 0.075 / (leg * 1.0e-6) * kPerTurn;
        circuit::Circuit c;
        c.input ("kick");          c.R ("kick", "a", 1.0e9);
        c.supply ("v", "0", kSupply); c.R ("v", "d", 3.3e3);    c.R ("d", "0", 6.2e3);      c.R ("d", "b", 2.4e6);
        c.bjt ("v", "b", "m", { 1.0e-14, 180.0, 4.0 });          c.bjt ("v", "m", "e", { 1.0e-14, 180.0, 4.0 });
        c.R ("e", "0", 4.7e3);
        c.C ("b", "a", 1.0e-6);    c.C ("a", "g", 1.0e-6);      c.C ("g", "0", 1.0e-6);     c.diodePair ("a", "g", {}, {});
        c.R ("e", "a", leg);       c.R ("e", "g", leg);
        c.output ("e");
        [[maybe_unused]] const bool ok = c.prepare (rate);
        assert (ok);
        std::vector<double> v ((size_t) (kTurns * kPerTurn));
        for (int i = 0; i < (int) v.size(); ++i) { c.process (i < kPerTurn ? 6.0e4 * std::sin (2.0 * kPi * i / kPerTurn) : 0.0); v[(size_t) i] = c.out (0); }
        double mean = 0.0;
        const int late = (kTurns - 6) * kPerTurn;
        for (int i = late; i < (int) v.size(); ++i) mean += v[(size_t) i] / ((int) v.size() - late);
        double first = -1.0, last = -1.0; int turns = 0;
        for (int i = late; i < (int) v.size(); ++i)
            if (v[(size_t) i - 1] < mean && v[(size_t) i] >= mean) { const double t = i - 1 + (mean - v[(size_t) i - 1]) / (v[(size_t) i] - v[(size_t) i - 1]); if (first < 0.0) first = t; else ++turns; last = t; }
        const double turn = turns > 0 ? (last - first) / turns : kPerTurn;
        sweep.keep ((size_t) place, rate / turn, [&] (double t) { const double at = first + t * turn; const size_t k = (size_t) at; return dsp::lerp (v[k], v[std::min (k + 1, v.size() - 1)], at - (double) k); });
    }
    return sweep;
}
const SolvedSweep& fireflySweep() { static const SolvedSweep solved = solveFirefly(); return solved; }

// Lamp, its transistor and one photocell. The transistor's base hangs on its own collector through 47k, so the lamp's
// voltage steers its own current; what the trimmer in the emitter and the hot filament leave of the battery is all the
// swing there is. The filament takes in current squared times its resistance and gives it back with the fourth power of its
// temperature, counted here in rooms (300 kelvin).
class LampPath
{
public:
    void prepare (double rate) noexcept { step_ = 1.0 / rate; cell_.prepare (rate, 0.022); reset(); }
    void reset() noexcept { charge_ = 0.0; junction_ = 0.62; heat_ = 5.0; cell_.snap (1.0); }
    double next (double oscillator, double series, double trimmer) noexcept { warm (oscillator, series, trimmer, step_); return cell_.next (light()); }
    void coarse (double oscillator, double series, double trimmer, double seconds) noexcept { warm (oscillator, series, trimmer, seconds); cell_.coarse (light(), seconds); }
    double cell() const noexcept { return cell_.value(); }
    double amperes() const noexcept { return amperes_; }
    double heat() const noexcept { return heat_; }
private:
    // A filament for 12 V and 30 mA at 2600 kelvin.
    static constexpr double kCold = 400.0 / 13.34, kGlow = 0.36 / 5641.0, kStore = 4.0e-3;
    static constexpr double kBeta = 180.0, kSaturation = 1.0e-14, kCoupling = 16.5e-6;

    void warm (double oscillator, double series, double trimmer, double seconds) noexcept
    {
        const double ohms = kCold * std::exp (1.2 * std::log (heat_)), most = (kSupply - 0.12) / (ohms + trimmer);
        const double drive = oscillator - charge_;
        double current = 0.0, base = 0.0;
        for (int k = 0; k < 3; ++k)
        {
            const double open = kSaturation * std::exp (junction_ / circuit::kVt), left = 1.0 / (1.0 + open / most);
            current = open * left;                                              // never more than the battery gives
            const double slope = current * left / circuit::kVt;
            base = junction_ + current * trimmer;
            const double wrong = (drive - base) / series + (kSupply - current * ohms - base) / 47.0e3 - base / 100.0e3 - open / kBeta;
            const double turn = (1.0 + slope * trimmer) * (1.0 / series + 1.0 / 47.0e3 + 1.0 / 100.0e3) + slope * ohms / 47.0e3 + open / circuit::kVt / kBeta;
            junction_ = std::clamp (junction_ + std::clamp (wrong / turn, -0.08, 0.04), -8.0, 0.82);
        }
        charge_ += seconds / kCoupling * (drive - base) / series;
        amperes_ = current;
        const double square = heat_ * heat_;
        heat_ = std::max (1.0, heat_ + seconds / kStore * (current * current * ohms - kGlow * (square * square - 1.0)));
    }
    // Of a filament's light the cell sees the yellow end, which rises far more steeply than its power.
    double light() const noexcept { return std::exp (79.9 * (1.0 / kDull - 1.0 / heat_)); }
    static constexpr double kDull = 5.0;                                        // 1500 kelvin, where the cell is at its reference

    CarrierCell cell_;
    double step_ = 0.0, charge_ = 0.0, junction_ = 0.62, heat_ = 5.0, amperes_ = 0.0;
};

struct FireflyControl { double siemens, dry, wet; };

struct FireflyVoice
{
    static constexpr double kFarads[4] { 15.0e-9, 220.0e-9, 470.0e-12, 4.7e-9 };

    void prepare (double rate, int)
    {
        *this = FireflyVoice();
        input.set (rate, 1.0 / (2.0 * kPi * 69.0e3 * 0.47e-6));
        output.set (rate, 1.0 / (2.0 * kPi * 101.0e3 * 2.2e-6));
        for (size_t i = 0; i < 4; ++i) stage[i].prepare (rate, kFarads[i]);
    }
    void reset() noexcept { input.reset(); output.reset(); for (auto& s : stage) s.reset(); }
    double run (double x, const FireflyControl& c) noexcept
    {
        const double p = rail (2.0 * 47.0 / 69.0 * input.high (x), kSwing);
        double y = p;
        for (auto& s : stage) y = rail (s.run (y, c.siemens), kSwing);
        // Three times 100k at the + pin, 150k over 118k around the op-amp.
        return output.high (rail ((c.dry * p + c.wet * y) / 3.0 * (1.0 + 150.0 / 118.0), kSwing)) * 100.0 / 101.0;
    }
    dsp::OnePole input, output;
    std::array<AllPass, 4> stage;
};

class FireflyVibe : public SweptPedal<FireflyVoice, FireflyControl>
{
public:
    enum Param { speed_, intensity, trimmer, mix, level, spread, notes };
    explicit FireflyVibe (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 0.8; }

private:
    static constexpr double kSiemens = 1.0 / 10.0e3, kDark = 1.0 / 6.0e6;       // the cell at 1500 kelvin of the lamp, and in the dark

    void build() override { SweptPedal::build(); wave_ = &fireflySweep(); for (auto& l : lamp_) l.prepare (fs()); }
    void panel() noexcept override
    {
        speed (wave_->speed (value (speed_) / 10.0), 0.05, 20.0);
        place_ = wave_->placeOf (hertz());
        series_ = 4.7e3 + 50.0e3 * (1.0 - value (intensity) / 10.0);
        const double t = 100.0 - value (trimmer); ohms_ = t < 20.0 ? 20.0 + 1.4 * t : 48.0 + 5.275 * (t - 20.0);      // of 470 ohms; the last fifth, where the lamp is bright, is drawn out
    }
    // The filament remembers: a second is played through in long steps before the first sample.
    void start (size_t s, double p) noexcept override
    {
        constexpr int kSteps = 600; constexpr double kStepSeconds = 0.0025;
        lamp_[s].reset();
        for (int k = kSteps; k-- > 0;) { const double q = p - (double) k * kStepSeconds * hertz(); lamp_[s].coarse (wave_->at (place_, q - std::floor (q)), series_, ohms_, kStepSeconds); }
    }
    void move (size_t s, double p) noexcept override { lamp_[s].next (wave_->at (place_, p), series_, ohms_); }
    FireflyControl control (int s) noexcept override { return { kDark + kSiemens * lamp_[(size_t) s].cell(), dryNow_, wetNow_ }; }

    const SolvedSweep* wave_ = nullptr;
    std::array<LampPath, 2> lamp_;
    double place_ = 0.5, series_ = 2.0e4, ohms_ = 250.0;
};
} // namespace

void addFireflyVibe (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.firefly-vibe";
    i.name = "Firefly Vibe";
    i.reference = "Voodoo Lab Micro Vibe";
    i.method = Method::circuit;
    i.note = "After the parts that builders have traced: an amplifier with a gain of two behind a divider, four op-amp stages with the unequal capacitors of the old lamp vibes, and a third op-amp that adds direct and shifted sound, always both. "
             "What makes it move is worked out from its parts: a follower of two transistors with diodes across the middle of its phase network, which swings the wider the faster it runs, and one transistor that drives the lamp and has only the battery to do it with. The growing swing makes up for a filament that cannot follow: the sweep is widest between one and two turns a second and narrows again towards the end of Speed. "
             "The kind of lamp and cell is not known: a filament for 12 V and 30 mA and a common cadmium cell are our choice, and the trimmer stands where the whole pedal draws about 15 mA, a little below the 20 the maker gives. Trimmer is the one inside the pedal; Mix, Level, Spread and Note are additions.";
    i.params = {
        speedKnob ("speed", "Speed", 5.0f),
        knob ("intensity", "Intensity", 8.5f),
        percent ("trimmer", "Trimmer (inside)", 80.0f),
    };
    addExtras (i.params, -0.4f);
    addBlock<FireflyVibe> (r, i);
}
} // namespace mr::modulation
