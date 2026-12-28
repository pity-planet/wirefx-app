// Input stage for a microphone, or for an instrument plugged in directly: gain,
// a stage that is clean, magnetic or a tube, and a level after it.
#include "VocalDsp.h"

namespace mr::vocal
{
namespace
{
// Straight up to +9 dBFS, then a bend that never passes +12 dBFS.
inline double ceiling (double v) noexcept
{
    constexpr double c = 2.8183829312644538, m = 3.9810717055349725;
    const double a = std::abs (v);
    if (a <= c) return v;
    const double y = c + (m - c) * std::tanh ((a - c) / (m - c));
    return v < 0.0 ? -y : y;
}

// One bent curve with a bias: mostly second harmonic, slope 1 at zero.
struct Tube
{
    static constexpr double k = 0.3, b = 0.35;
    const double rest = std::tanh (b), scale = 1.0 / (k * (1.0 - rest * rest));
    double operator() (double v) const noexcept { return (std::tanh (k * v + b) - rest) * scale; }
};

// The core's flux is the integral of the output voltage; the magnetising current
// F (flux) is lost on the way. The unit of flux is what a 50 Hz sine of amplitude 1
// makes, so low notes bend the core and high ones do not. Trapezoidal rule. F only
// rises, so there is one solution and Newton's steps from the last flux find it.
struct Core
{
    static constexpr double linear = 0.1, cubic = 0.04, offset = 0.1;
    double flux = 0.0, out = 0.0;
    double process (double v, double halfStep) noexcept                 // halfStep = pi * 50 / rate
    {
        const double known = flux + halfStep * (out + v);
        double q = flux;
        for (int i = 0; i < 8; ++i)
        {
            const double s = q + offset, e = q + halfStep * loss (q) - known, slope = 1.0 + halfStep * (linear + 3.0 * cubic * s * s);
            const double step = e / slope;
            q -= step;
            if (std::abs (step) < 1.0e-9) break;
        }
        flux = q;
        out = v - loss (q);
        return out;
    }
    static double loss (double q) noexcept { const double s = q + offset; return linear * q + cubic * (s * s * s - offset * offset * offset); }
};

class MicStage : public ParamBlock
{
public:
    enum Param { gain, character, drive, lowCut, polarity, output };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        halfStep_ = kPi * 50.0 / (kFactor * fs);
        fall_ = std::exp (-1.0 / (0.3 * fs));
        for (Ease* e : { &gain_, &drive_, &output_ }) e->prepare (fs, 12.0);
        kind_.prepare (fs, 10.0);
        cut_.prepare (fs);
        for (auto& s : side_) { s.over.setFactor (kFactor); s.dc.set (fs, 5.0); }
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        gain_.snap(); drive_.snap(); output_.snap(); kind_.snap(); cut_.reset(); twin_.reset();
        push();
        for (auto& s : side_) { s.over.reset(); s.dc.reset(); s.core = {}; }
        level_ = 0.0;
        shown_.show (-120.0);
    }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { side_[1] = side_[0]; cut_.part(); });
        float* const io[2] { b.left, b.right };
        for (int i = 0; i < b.numSamples; ++i)
        {
            cut_.tick(); kind_.tick(); gain_.next(); output_.next();
            if (drive_.moving()) { drive_.next(); push(); }
            const double in = gain_.value() * push_, out = output_.value() / push_;
            const double clean = kind_[0], magnetic = kind_[1], tube = kind_[2];
            level_ *= fall_;
            for (int s = 0; s < sides; ++s)
            {
                Side& side = side_[(size_t) s];
                const double v = in * cut_.process (s, io[s][i]);
                level_ = std::max (level_, std::abs (v));
                const double y = side.over.process (v, [&] (double x) noexcept
                {
                    double sum = 0.0;
                    if (clean > 0.0)    sum += clean * ceiling (x);
                    if (magnetic > 0.0) sum += magnetic * ceiling (side.core.process (x, halfStep_));
                    if (tube > 0.0)     sum += tube * tube_ (x);
                    return sum;
                });
                io[s][i] = (float) (out * side.dc.high (y));
            }
            if (sides == 1) io[1][i] = io[0][i];
        }
        shown_.show (std::max (-120.0, dsp::gainToDb (level_)));
    }

    double tailSeconds() const noexcept override           { return 0.25; }  // the 5 Hz of the output capacitor
    int numReadouts() const noexcept override              { return 1; }
    const char* readoutName (int) const noexcept override  { return "Stage level, dBFS peak"; }
    float readout (int) const noexcept override            { return shown_.read(); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            // The sign glides through zero, so turning the polarity does not click.
            case gain: case polarity: gain_.set (dsp::dbToGain (value (gain)) * (choice (polarity) != 0 ? -1.0 : 1.0)); break;
            case character: if (kind_.set (choice (character)) && choice (character) == 1) for (auto& s : side_) s.core = {}; break;
            case drive:     drive_.set (0.3 * value (drive)); break;
            case lowCut:    cut_.set (value (lowCut), ! atMin (lowCut)); break;
            default:        output_.set (dsp::dbToGain (value (output)));
        }
    }

private:
    static constexpr int kFactor = 4;
    void push() noexcept { push_ = gainOf (drive_.value()); }

    struct Side { dsp::Oversampler over; dsp::OnePole dc; Core core; };
    double fs_ = 48000.0, halfStep_ = 0.0, fall_ = 1.0;
    Ease gain_, drive_, output_;            // factor with sign, dB, factor
    double push_ = 1.0;                     // Drive as a factor: into the stage and out again
    Fade<3> kind_;
    LowCut<1> cut_;
    std::array<Side, 2> side_;
    Twin twin_;
    const Tube tube_;
    double level_ = 0.0;
    Readout shown_;
};
} // namespace

void addMicStage (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.mic-stage";
    i.name = "Mic Stage";
    i.method = Method::behavioural;
    i.note = "Three simple models of an input stage; their numbers are our own and follow no particular unit. Drive changes the colour and leaves the level alone. "
             "Not modelled: the treble resonance of a transformer, the bias shift and the noise of a tube.";
    i.params = {
        dial ("gain", "Gain", Unit::decibel, -12.0f, 40.0f, 0.0f),
        choiceParam ("character", "Character", { "Clean", "Transformer", "Tube" }, 2),
        dial ("drive", "Drive", Unit::percent, 0.0f, 100.0f, 72.0f),
        dial ("lowCut", "Low Cut", Unit::hertz, 15.0f, 250.0f, 80.0f, 0.5f),
        choiceParam ("polarity", "Polarity", { "Normal", "Inverted" }, 0),
        dial ("output", "Output", Unit::decibel, -24.0f, 12.0f, 1.5f),
    };
    addBlock<MicStage> (r, i);
}
} // namespace mr::vocal
