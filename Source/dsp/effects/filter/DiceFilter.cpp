// Resonant filter that jumps to random frequencies or follows the picking level.
#include "DiceCircuit.h"
#include "FilterBlock.h"
#include "../../core/CircuitEffect.h"       // kFullScaleVolts

namespace mr::filter
{
namespace
{
class DiceFilter : public FilterBlock
{
public:
    enum Param { freq, resonance, speed, output, source, range, mix, level };
    explicit DiceFilter (const EffectInfo& i) : FilterBlock (i, kOver) { glide (speed, 0.0); }
    double tailSeconds() const noexcept override { return 0.1 + ringSeconds (kLowest * scaleOf (target (freq)), 9.6e-6 * ohmsOf (target (resonance))); }

protected:
    static constexpr double kLowest = 250.0, kHighest = 1750.0; // hertz, ends of the random range with Frequency at 5
    static double ohmsOf (double knob) noexcept  { return threePointLog (330.0e3, 1.0e6, 3.3e6, knob / 10.0); } // Q 9.6 with 1 M
    static double scaleOf (double knob) noexcept { return std::pow (4.0, knob / 5.0 - 1.0); }
    static constexpr int kOver = 4;

    void start() override
    {
        for (auto& s : side_)
        {
            Netlist list;
            parts_ = describeDice (list);
            s.net.prepare (list, rate() * kOver);
            s.over.setFactor (kOver);
            s.detector.prepare (rate() * kOver);
        }
        clock_.prepare (rate());
    }
    void clear() noexcept override
    {
        for (auto& s : side_)
        {
            s.net.setBias (parts_.first, 4.2e-6); s.net.setBias (parts_.second, 4.2e-6);
            s.net.reset(); s.over.reset(); s.detector.reset(); s.envelope = 0.0;
        }
        clock_.reset(); dice_ = dsp::Noise (0x0B3Fu); throw_ = 0.5 + 0.5 * dice_.next();
    }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }

    void control() noexcept override
    {
        const double ohms = ohmsOf (value (resonance));
        for (auto& s : side_) s.net.setOhms (parts_.resonance, ohms);
        // The first amplifier sees x = in * entry + q * back; the other outputs follow from that.
        const double sum = 1.0 / 100.0e3 + 1.0 / 3.3e3 + 1.0 / ohms;
        entry_ = 1.0 / 100.0e3 / sum; back_ = 1.0 / ohms / entry_ / sum;

        // Both sources set a voltage, and the current is proportional to it: random steps
        // are spread evenly in hertz. Frequency spans four octaves around the original.
        clock_.setRate (value (speed));
        if (clock_.advance (kTick)) throw_ = 0.5 + 0.5 * dice_.next();
        const double scale = scaleOf (value (freq));
        random_ = selected (source) == 0;
        randomAmps_ = scale * (kLowest + (kHighest - kLowest) * throw_) / kDiceHertzPerAmp;
        idleAmps_ = scale * 4.2e-6;         // 1 M from the supply, shared by both amplifiers
        sensitivity_ = value (range) / 10.0;

        const double c = fresh() ? 1.0 : 1.0 - std::exp (-300.0 / tickRate());
        for (int k = 0; k < 3; ++k)
        {
            const double goal = selected (output) == k ? 1.0 : 0.0;
            from_[k] = fresh() ? goal : to_[k];
            to_[k] = from_[k] + c * (goal - from_[k]);
        }
    }

    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            const double amps = random_ ? randomAmps_ : idleAmps_ + 0.5 * s.envelope / 22.0e3;
            s.net.setBias (parts_.first, amps);
            s.net.setBias (parts_.second, amps);
            const double t = (place() + i + 1) * (1.0 / kTick);
            const double lp = from_[0] + (to_[0] - from_[0]) * t, bp = from_[1] + (to_[1] - from_[1]) * t, hp = from_[2] + (to_[2] - from_[2]) * t;
            double sum = 0.0;
            out[i] = s.over.process (in[i] * kFullScaleVolts, [&] (double x)
            {
                const double band = s.net.process (x), low = s.net.out (1) / entry_, high = s.net.out (2) - low + s.net.out (3) * back_;
                sum += s.detector.process (s.net.out (2), sensitivity_);
                return lp * low + bp * band + hp * high;
            }) / kFullScaleVolts;
            s.envelope = sum / kOver;
        }
    }

private:
    struct Side { Network net; dsp::Oversampler over; DiceDetector detector; double envelope = 0.0; };
    std::array<Side, 2> side_;
    DiceParts parts_;
    StepClock clock_;
    dsp::Noise dice_ { 0x0B3Fu };
    double throw_ = 0.5, randomAmps_ = 1.0e-5, idleAmps_ = 4.2e-6, sensitivity_ = 0.5, entry_ = 0.03, back_ = 0.1;
    double from_[3] { 0, 1, 0 }, to_[3] { 0, 1, 0 };
    bool random_ = true;
};
} // namespace

void addDiceFilter (Registry& r)
{
    EffectInfo i;
    i.id = "filter.dice"; i.name = "Dice Filter"; i.category = "Filter"; i.reference = "Oberheim filter as in the Maestro Filter Sample/Hold FSH-1";
    i.method = Method::circuit;
    i.note = "Filter with both transconductance amplifiers and the level detector solved from a redrawn schematic. The original's noise "
             "source and sampling switch are a random number per step. LP and HP outputs, Frequency, Q, Mix and Level are additions; "
             "Frequency at 5 and Q at 5 are the original.";
    i.params = { knob ("freq", "Frequency", 5.0f), knob ("q", "Q", 5.0f), logDial ("speed", "Speed", Unit::hertz, 0.3f, 20.0f, 6.0f, true), choice ("output", "Filter", { "LP", "BP", "HP" }, 1),
                 choice ("source", "Source", { "Random", "Envelope" }, 0), knob ("range", "Filter Range", 5.0f), percent ("mix", "Mix", 100.0f), decibels ("level", "Level", -24.0f, 12.0f, -5.0f) };
    addBlock<DiceFilter> (r, i);
}
} // namespace mr::filter
