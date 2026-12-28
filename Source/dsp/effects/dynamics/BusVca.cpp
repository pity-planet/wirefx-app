#include "BusVca.h"
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class BusCompressor final : public DynBlock
{
public:
    enum Param { threshold, ratio, attack, release, makeup, mix, scHp };
    explicit BusCompressor (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        const int factor = factorFor (fs, 2);
        rate_ = fs * factor;
        for (auto& r : over_) r.setFactor (factor);
        for (auto& r : dry_) r.setFactor (factor);
        side_.prepare (rate_);
        couple_.set (rate_, 1.0 / (2.0 * kPi * 6.8e-6 * 10.0e3));       // C18 into R34 and R37
        for (auto* g : { &makeup_, &threshold_, &mix_ }) g->prepare (fs, 12.0);
        for (auto& f : front_) f.peak (fs, 1800.0, 0.5, 3.4);
        for (auto& f : tight_) f.lowShelf (fs, 90.0, 0.6, -1.5);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (auto& r : over_) r.reset();
        for (auto& r : dry_) r.reset();
        for (auto& f : front_) f.reset();
        for (auto& f : tight_) f.reset();
        couple_.reset(); cut_.reset(); side_.reset();
        for (auto* g : { &makeup_, &threshold_, &mix_ }) g->snap();
        volts_ = 0.0;
        dryRuns_ = false;
        show (0.0);
    }

    void process (Block& b) noexcept override
    {
        const int factor = over_[0].factor();
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double make = makeup_.next(), sense = threshold_.next(), wet = mix_.next();
            if (wet < 1.0 && ! dryRuns_) for (auto& r : dry_) r.reset();
            dryRuns_ = wet < 1.0;
            const double in[2] { b.left[i], b.right[i] };
            double x[2][Resampler::kMost];
            for (int c = 0; c < 2; ++c) over_[(size_t) c].up (in[c], x[c]);
            for (int n = 0; n < factor; ++n)
            {
                const double gr = volts_ / BusSideChain::kVoltsPerDb;
                // The second VCA gives the side chain the same reduction as the audio.
                const double sum = (x[0][n] + x[1][n]) * kFullScaleVolts * 33.0 / 47.0 * sense * fromDb (-gr);
                const double heard = std::clamp (couple_.high (cut_.process (sum)), -13.0, 13.0);
                volts_ = side_.tick (std::abs (heard));
                const double g = make * fromDb (-volts_ / BusSideChain::kVoltsPerDb);
                x[0][n] = amplifier (x[0][n] * g); x[1][n] = amplifier (x[1][n] * g);
            }
            double y[2] { over_[0].down (x[0]), over_[1].down (x[1]) };
            for (int c = 0; c < 2; ++c) y[c] = tight_[c].process (front_[c].process (y[c]));
            if (dryRuns_) for (int c = 0; c < 2; ++c)
            {
                double d[Resampler::kMost];
                dry_[(size_t) c].up (in[c], d);
                y[c] = wet * y[c] + (1.0 - wet) * dry_[(size_t) c].down (d);
            }
            b.left[i] = toFloat (y[0]); b.right[i] = toFloat (y[1]);
        }
        show (volts_ / BusSideChain::kVoltsPerDb);
    }

    // Side chain gain with Threshold at 0: a -18 dBFS sine on both sides reaches the
    // threshold of the 4:1 position, 12 V x 20k / 1.5M = 0.16 V.
    static double atZero() noexcept { return 0.16 / (2.0 * 33.0 / 47.0 * kFullScaleVolts * dsp::dbToGain (-18.0)); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case threshold: threshold_.set (atZero() * dsp::dbToGain (-value (threshold))); break;
            case ratio:     side_.setRatio (choice (ratio)); break;
            case attack:    side_.setAttack (choice (attack)); break;
            case release:   side_.setRelease (choice (release)); break;
            case makeup:    makeup_.set (dsp::dbToGain (value (makeup))); break;
            case mix:       mix_.set (0.01 * value (mix)); break;
            case scHp:      cut_.set (rate_, value (scHp)); break;
            default:        break;
        }
    }

private:
    // The electronic output that takes the place of a transformer: two transistors share the wave and
    // hand it over near zero, where the gain is a little lower. A soft end at the supply.
    static double amplifier (double v) noexcept
    {
        const double low = v / kHandOver, high = v / kSupply, q = high * high;
        return (v - kDip * v / (1.0 + low * low)) / std::sqrt (std::sqrt (1.0 + q * q));
    }
    static constexpr double kHandOver = 0.045, kDip = 0.13, kSupply = 2.8;
    double rate_ = 96000.0, volts_ = 0.0;
    BusSideChain side_;
    Resampler over_[2], dry_[2];
    dsp::OnePole couple_;
    dsp::Biquad front_[2], tight_[2];
    SideCut cut_;
    Glide makeup_, threshold_, mix_;
    bool dryRuns_ = false;
};
} // namespace

void addBusVca (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.bus-vca";
    i.name = "Console Hinge";
    i.reference = "SSL 4000 series console bus compressor";
    i.method = Method::circuit;
    i.note = "Side chain from the factory cards: rectifier, ratio network with its second knee, attack and release networks, control sums. The VCAs are ideal log cells; "
             "their scale of 0.1 V per dB at the buffer is inferred. The electronic output, whose two halves hand the wave over near zero, and the forward middle are behavioural and stronger than a measured unit. 1.5:1, Mix and the side chain filter are additions.";
    i.params = { linear ("threshold", "Threshold", Unit::decibel, -15.0f, 15.0f, 0.0f), choices ("ratio", "Ratio", { "1.5:1", "2:1", "4:1", "10:1" }, 2),
                 choices ("attack", "Attack", { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 4), choices ("release", "Release", { "0.1 s", "0.3 s", "0.6 s", "1.2 s", "Auto" }, 0),
                 linear ("makeup", "Make-up", Unit::decibel, 0.0f, 20.0f, 3.0f), mixParam(), sideLowCut() };
    addBlock<BusCompressor> (r, i);
}
} // namespace mr::dynamics
