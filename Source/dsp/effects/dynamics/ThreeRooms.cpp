// A three-band compressor with every control of every band on the panel.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
constexpr int kStep = 8;                    // samples between two sets of filter coefficients

class ThreeRooms final : public DynBlock
{
public:
    enum Param { compLevel, cleanLevel, lowThreshold, midThreshold, highThreshold, lowMid, midHigh, first };
    enum BandParam { comp, ratio, attack, release, level, mute, perBand };
    explicit ThreeRooms (const EffectInfo& info) : DynBlock (info) {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        hasBands (3);
        for (auto& b : bands_) { b.follower.prepare (fs, 16.0); b.gain.prepare (fs, 12.0); b.threshold.prepare (fs, 12.0); }
        for (auto* g : { &comp_, &clean_ }) g->prepare (fs, 12.0);
        for (auto* g : { &low_, &high_ }) g->prepare (fs / kStep, 20.0);
        watch_.prepare (fs);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (auto* g : { &comp_, &clean_, &low_, &high_ }) g->snap();
        for (auto& b : bands_) { b.gain.snap(); b.threshold.snap(); b.follower.reset(); }
        for (auto& s : split_) s.reset();
        place(); counter_ = 0; watch_.reset();
        show (0.0, 0.0, 0.0);
    }
    void process (Block& b) noexcept override
    {
        if (watch_.starts (b)) split_[1] = split_[0];
        const bool stereo = watch_.two();
        double most = 0.0, each[3] {};
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0) { counter_ = kStep; if (low_.moving() || high_.moving()) { low_.next(); high_.next(); place(); } }
            double x[2][3];
            split_[0].process (b.left[i], x[0]);
            if (stereo) split_[1].process (b.right[i], x[1]);
            const double c = comp_.next(), d = clean_.next();
            double y[2] {};
            for (int n = 0; n < 3; ++n)
            {
                auto& band = bands_[(size_t) n];
                const double heard = stereo ? std::max (std::abs (x[0][n]), std::abs (x[1][n])) : std::abs (x[0][n]);
                const double t = band.threshold.next();
                const double gr = band.follower.follow (band.on ? kneeReduction (band.follower.levelDb (heard), t, band.slope, 0.0) : 0.0);
                const double g = c * band.gain.next() * (gr > 0.0 ? fromDb (-gr) : 1.0), worked = gr / (4.0 + gr);
                y[0] += g * cell (n, worked, x[0][n]) + d * x[0][n];
                if (stereo) y[1] += g * cell (n, worked, x[1][n]) + d * x[1][n];
                if (i + 1 == b.numSamples) { most = std::max (most, gr); each[n] = gr; }
            }
            b.left[i] = toFloat (y[0]); b.right[i] = stereo ? toFloat (y[1]) : b.left[i];
        }
        show (most, each[0], each[1], each[2]);
    }

protected:
    void update (int index) noexcept override
    {
        constexpr double ratios[6] { 2.0, 4.0, 8.0, 12.0, 20.0, 100.0 };
        switch (index)
        {
            case compLevel:     comp_.set (gainOrOff (compLevel)); return;
            case cleanLevel:    clean_.set (gainOrOff (cleanLevel)); return;
            case lowThreshold: case midThreshold: case highThreshold: bands_[(size_t) (index - lowThreshold)].threshold.set (value (index)); return;
            case lowMid: case midHigh:
                low_.set (std::log (value (lowMid)));
                high_.set (std::log (std::max (value (midHigh), value (lowMid) * 1.41421356237)));   // half an octave apart at least
                return;
            default: break;
        }
        const int n = (index - first) / perBand, at = first + n * perBand;
        auto& b = bands_[(size_t) n];
        b.on = isOn (at + comp);
        b.slope = 1.0 - 1.0 / ratios[(size_t) choice (at + ratio)];
        b.follower.setTimes (value (at + attack), value (at + release));
        b.gain.set (isOn (at + mute) ? 0.0 : dsp::dbToGain (value (at + level)));
    }

private:
    // Every band has a cell of its own, so a low note does not bend what lies above it. At work the
    // low one gets denser, the middle steps back a little and the top keeps an edge.
    static double cell (int band, double worked, double x) noexcept
    {
        if (band == 1) return (1.0 - 0.15 * worked) * x;
        const double level = band == 0 ? 0.52 : 0.18, r = x / level, k = (band == 0 ? 0.9 : 0.7) * worked;
        return (1.0 + (band == 0 ? 0.10 : 0.75) * worked) * x / std::sqrt (1.0 + k * r * r);
    }
    struct Band { DbFollower follower; Glide gain, threshold; double slope = 0.75; bool on = true; };
    void place() noexcept { for (auto& s : split_) s.set (fs_, std::exp (low_.value()), std::exp (high_.value())); }
    double fs_ = 48000.0;
    std::array<ThreeBands, 2> split_;
    std::array<Band, 3> bands_;
    Glide comp_, clean_, low_, high_;
    int counter_ = 0;
    SideWatch watch_;
};
} // namespace

void addThreeRooms (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.three-band";
    i.name = "Three Rooms";
    i.reference = "Darkglass Ignissor";
    i.method = Method::behavioural;
    i.note = "Follows the published controls of a closed three-band compressor. Crossovers are 24 dB per octave and sum flat; the filter type, detector and curves of the original are not published. "
             "Every band has a cell of its own that colours only what it holds down: the low one gets denser, the middle steps back, the top keeps an edge; this is ours too. "
             "The clean path is the sum of the bands, so it blends without a comb.";
    i.params = { linear ("compLevel", "Comp Level", Unit::decibel, -24.0f, 12.0f, 8.0f), linear ("cleanLevel", "Clean Level", Unit::decibel, -24.0f, 12.0f, -24.0f),
                 linear ("lowThreshold", "Low Threshold", Unit::decibel, -60.0f, 0.0f, -24.0f), linear ("midThreshold", "Mid Threshold", Unit::decibel, -60.0f, 0.0f, -24.0f),
                 linear ("highThreshold", "High Threshold", Unit::decibel, -60.0f, 0.0f, -24.0f), logParam ("lowMid", "Low/Mid Crossover", Unit::hertz, 25.0f, 11000.0f, 250.0f, 500.0f),
                 logParam ("midHigh", "Mid/High Crossover", Unit::hertz, 36.0f, 16000.0f, 1500.0f, 1500.0f) };
    for (const auto& [id, name] : { std::pair { "low", "Low" }, { "mid", "Mid" }, { "high", "High" } })
    {
        const std::string a = id, n = name;
        const auto add = [&i] (ParamSpec p, const std::string& pid, const std::string& pname) { p.id = pid; p.name = pname; i.params.push_back (p); };
        add (toggle ("", "", true), a + "Comp", n + " Comp");
        add (choices ("", "", { "2:1", "4:1", "8:1", "12:1", "20:1", "100:1" }, 1), a + "Ratio", n + " Ratio");
        add (logParam ("", "", Unit::milliseconds, 0.01f, 100.0f, 1.0f, 5.0f), a + "Attack", n + " Attack");
        add (logParam ("", "", Unit::milliseconds, 1.0f, 2000.0f, 200.0f, 200.0f), a + "Release", n + " Release");
        add (linear ("", "", Unit::decibel, -30.0f, 12.0f, 0.0f), a + "Level", n + " Level");
        add (toggle ("", "", false), a + "Mute", n + " Mute");
    }
    addBlock<ThreeRooms> (r, i);
}
} // namespace mr::dynamics
