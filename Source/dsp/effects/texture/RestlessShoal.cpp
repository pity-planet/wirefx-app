// A bucket brigade whose clock is never at rest. A random voltage is caught now and then, slewed,
// and sent to the clock: the pitch moves only while the clock moves, by the charge that
// is still in the buckets. Behind it stands a gate made of a lamp, a resistor and a low-pass.
#include "Parts.h"

namespace mr::texture
{
namespace
{
class RestlessShoal : public EchoBlock
{
public:
    enum Param { rate, damp, depth, gate, mix, level, spread, note };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return 0.1; }

private:
    static constexpr int kCells = 1024;
    struct Chain
    {
        explicit Chain (uint32_t seed) : dice (seed) {}
        std::array<float, kCells> cell {};
        int at = 0;
        double phase = 0, last = 0, from = 0, to = 0;    // clock phase, input before, the two outputs around now
        Dice dice;
        double wait = 0, caught = 0, slewed = 0, volt = 0;
        dsp::Biquad in, in2, out, out2;
        dsp::Svf lamp;
        dsp::Noise noise;
        double glow = 0;

        void clear() noexcept
        {
            cell.fill (0.0f); at = 0; phase = last = from = to = wait = caught = slewed = volt = glow = 0; dice.clear(); noise = dsp::Noise (0x6C078965u);
            in.reset(); in2.reset(); out.reset(); out2.reset(); lamp.reset();
        }
        // `ticks` of the clock go by during this sample.
        double shift (double x, double ticks) noexcept
        {
            phase += ticks;
            while (phase >= 1.0)
            {
                phase -= 1.0;
                const double when = 1.0 - phase / ticks;
                from = to; to = cell[(size_t) at];
                const double charge = last + (x - last) * std::clamp (when, 0.0, 1.0);
                cell[(size_t) at] = (float) (soft (1.4 * charge) / 1.4);
                if (++at == kCells) at = 0;
            }
            last = x;
            return from + (to - from) * phase;
        }
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : chain_)
        {
            c.dice.prepare (fs);
            c.in.lowpass (fs, 6800.0, 0.5412); c.in2.lowpass (fs, 6800.0, 1.3066); c.out.lowpass (fs, 6200.0, 0.5412); c.out2.lowpass (fs, 6200.0, 1.3066);
        }
        for (auto* g : { &depth_, &gate_, &mix_, &out_, &spread_ }) g->prepare (fs, 20.0);
        heat_ = pole (55.0, fs); cool_ = pole (1.5, fs);
    }
    void clear() noexcept override { for (auto& c : chain_) c.clear(); count_ = 0; }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        period_ = fs / noteHz (choice (note), value (rate), bpm(), 0.2, 12.0);
        slew_ = pole (between (45.0, 0.45, share (damp)), fs);
        depth_.to (0.95 * std::pow (share (depth), 1.2), now); gate_.to (share (gate), now); mix_.to (share (mix), now);
        out_.to (dsp::dbToGain (value (level)), now); spread_.to (share (spread), now);
    }
    double voice (Chain& c, double x, double volt, bool design) noexcept
    {
        const double fs = sampleRate(), clock = 78000.0 * std::exp2 (depth_.value() * volt);
        double y = c.shift (c.in2.process (c.in.process (x)), clock / fs) + 0.0006 * c.noise.next();
        y = c.out2.process (c.out.process (y));
        // The lamp warms quickly and cools slowly; its glow opens the filter and the level together.
        const double light = std::min (1.0, 4.5 * std::abs (y));
        c.glow += (light > c.glow ? heat_ : cool_) * (light - c.glow);
        const double g = gate_.value(), open = std::pow (c.glow / (c.glow + 0.35 * g * g + 1.0e-6), 1.0 + 2.0 * g);
        const double state = g > 0.0 ? open : 1.0;
        if (design) c.lamp.set (fs, between (90.0, 9000.0, 1.0 - std::min (1.0, 2.0 * g) * (1.0 - state)), 0.7 + 0.5 * g);
        return c.lamp.process (y).low * (1.0 - g * (1.0 - state)) * (1.0 + 0.6 * g);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            for (auto* g : { &depth_, &gate_, &mix_, &out_, &spread_ }) g->next();
            for (auto& c : chain_)
            {
                if ((c.wait -= 1.0) <= 0.0) { c.wait = period_ * (0.4 + 1.2 * c.dice.unit()); c.caught = c.dice.both(); }
                c.slewed += slew_ * (c.caught - c.slewed); c.volt += slew_ * (c.slewed - c.volt);
            }
            const bool design = (++count_ & 7) == 0 || count_ == 1;
            const double apart = spread_.value(), m = mix_.value(), dry = std::min (1.0, 2.0 - 2.0 * m), wet = std::min (1.0, 2.0 * m) * kMake;
            const double a = voice (chain_[0], l[i], chain_[0].volt, design);
            const double b = voice (chain_[1], r[i], chain_[0].volt + apart * (chain_[1].volt - chain_[0].volt), design);
            l[i] = (float) (out_.value() * (dry * l[i] + wet * a)); r[i] = (float) (out_.value() * (dry * r[i] + wet * b));
        }
    }

    static constexpr double kMake = 1.0;
    std::array<Chain, 2> chain_ { Chain (0x1B873593u), Chain (0xCC9E2D51u) };
    Glide depth_, gate_, mix_, out_, spread_;
    double heat_ = 0, cool_ = 0, period_ = 1000, slew_ = 0.01;
    unsigned count_ = 0;
};
} // namespace

void addRestlessShoal (Registry& r)
{
    EffectInfo i;
    i.id = "texture.restless-shoal"; i.name = "Restless Shoal"; i.reference = "Fairfield Circuitry Shallow Water";
    i.note = "A bucket brigade with a clock moved by random voltages, followed by a low-pass gate that opens with the level. Our own design after the published behaviour; no schematic was used.";
    i.params = { hertzParam ("rate", "Rate", 0.2, 12.0, 3.0, 0.4, true), percentParam ("damp", "Damp", 38.0), percentParam ("depth", "Depth", 65.0), percentParam ("gate", "Low-Pass Gate", 45.0),
        percentParam ("mix", "Mix", 80.0), decibelParam ("level", "Volume", -24.0, 12.0, 0.0), percentParam ("spread", "Spread", 60.0), noteParam() };
    addBlock<RestlessShoal> (r, i);
}
} // namespace mr::texture
