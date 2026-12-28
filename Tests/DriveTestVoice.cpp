// The frame of the behavioural drives, with a voice that does nothing and one that only
// clips: what remains is the frame itself, and it has numbers to meet.
#include "DriveTestTools.h"

#include "../Source/dsp/effects/drive/Voice.h"

using namespace drivetest;
using drive::Curve; using drive::Voice;

namespace
{
class Plain : public Voice
{
public:
    Plain() : Voice ({ 4, 70.0, false, 0 }) {}
protected:
    void resetVoice (int) noexcept override {}
    void tune (double) noexcept override {}
    double core (int, double x) noexcept override { return x; }
};

double ceiling (double x) { return std::clamp (x, -0.5, 0.5); }

class Clipped : public Voice
{
public:
    explicit Clipped (bool means) : Voice ({ 4, 70.0, true, 0 }), means_ (means) {}
protected:
    void prepareVoice() override { curve_.set (ceiling, 1.0); }
    void resetVoice (int c) noexcept override { memory_[c] = curve_.rest(); }
    void tune (double amount) noexcept override { gain_ = dsp::dbToGain (40.0 * amount); }
    double core (int c, double x) noexcept override { return means_ ? curve_.process (memory_[c], gain_ * x) : curve_.at (gain_ * x); }
private:
    bool means_;
    double gain_ = 1.0;
    Curve curve_;
    Curve::Memory memory_[2];
};

Samples render (Effect& fx, const Samples& x)
{
    Samples l = x, r = x;
    for (size_t i = 0; i < l.size(); i += 128) { Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min<size_t> (128, l.size() - i); fx.process (b); }
    return l;
}
Samples tone (double hz, double amplitude, double seconds) { Samples x ((size_t) (seconds * kFs)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (amplitude * std::sin (2.0 * kPi * hz * (double) i / kFs)); return x; }
double gainDb (Effect& fx, double hz) { fx.reset(); const Samples x = tone (hz, 0.01, 0.5); return db (std::abs (line (render (fx, x), hz, 9600) / line (x, hz, 9600))); }
double filter (double hz) { return -10.0 * std::log10 (1.0 + std::pow (std::tan (kPi * hz / kFs) / std::tan (kPi * 7000.0 / kFs), 4.0)); } // the fixed low-pass
} // namespace

int main()
{
    section ("The frame around a voice that does nothing");
    Plain p; p.prepare (kFs, 128);
    const double low = gainDb (p, 110.0), mid = gainDb (p, 1000.0), high = gainDb (p, 3200.0);
    close ("1 kHz with everything in the middle, dB", mid, filter (1000.0) - 10.0 * std::log10 (1.0 + 0.0049), 0.03);
    close ("70 Hz: the first-order high-pass, dB", gainDb (p, 70.0), -3.01, 0.05);
    close ("7 kHz: the fixed low-pass, dB", gainDb (p, 7000.0), -3.01, 0.05);
    for (float side : { -50.0f, 50.0f })
    {
        p.setParameter (Voice::bottom, side); close (side < 0 ? "Bottom -50 at 110 Hz, dB" : "Bottom +50 at 110 Hz, dB", gainDb (p, 110.0) - low, 0.24 * side, 0.05); p.setParameter (Voice::bottom, 0);
        p.setParameter (Voice::tone, side); close (side < 0 ? "Tone -50 at 3.2 kHz, dB" : "Tone +50 at 3.2 kHz, dB", gainDb (p, 3200.0) - high, 0.24 * side, 0.05); p.setParameter (Voice::tone, 0);
    }
    p.setParameter (Voice::level, 100); close ("Level 100, dB", gainDb (p, 1000.0) - mid, 12.04, 0.02);
    p.setParameter (Voice::level, 25); close ("Level 25, dB", gainDb (p, 1000.0) - mid, -12.04, 0.02);
    p.setParameter (Voice::level, 0); within ("Level 0, dB", gainDb (p, 1000.0), -400.0, -200.0); p.setParameter (Voice::level, 50);
    p.setParameter (Voice::solo, 1); p.setParameter (Voice::soloLevel, 100); close ("Solo at 100 lifts 900 Hz by, dB", gainDb (p, 900.0) - mid, 15.0, 0.05);
    p.setParameter (Voice::soloLevel, 0); close ("Solo at 0 leaves only its broad lift, at 900 Hz, dB", gainDb (p, 900.0) - mid, 3.0, 0.05); p.setParameter (Voice::solo, 0);
    p.setParameter (Voice::direct, 100); close ("Direct Mix 100 at 70 Hz, dB", gainDb (p, 70.0), 0.0, 0.01); close ("Direct Mix 100 at 9 kHz, dB", gainDb (p, 9000.0), 0.0, 0.01);

    section ("The curve");
    Curve c; c.set ([] (double x) { return std::tanh (x); }, 12.0);
    double off = 0.0; for (double x = -13.0; x < 13.0; x += 0.0137) off = std::max (off, std::abs (c.at (x) - std::tanh (x)));
    within ("table against tanh, largest error", off, 0.0, 1.0e-5);
    // Means over steps, against the integral of tanh: ln cosh.
    Curve::Memory m = c.rest(); double last = 0.0, x0 = 0.0; off = 0.0;
    for (int i = 1; i < 500; ++i)
    {
        const double x1 = 5.0 * std::sin (0.4 * i), y = c.process (m, x1), mean = (y + 0.5 * last) / 1.5; last = y;
        off = std::max (off, std::abs (mean - (std::log (std::cosh (x1)) - std::log (std::cosh (x0))) / (x1 - x0))); x0 = x1;
    }
    within ("mean over a step against ln cosh, largest error", off, 0.0, 1.0e-5);

    section ("Hard clipping at 4x");
    double folded[2];
    for (bool means : { false, true })
    {
        Clipped v (means); v.setParameter (Voice::drive, 120); v.prepare (kFs, 128);
        const double hz = 683.0 * kFs / 32768.0;
        Samples y = render (v, tone (hz, 0.1, 1.4));
        if (means) close ("fundamental of a full square of 0.5, dB", db (std::abs (line (y, hz, 32768))), db (0.5 * 4.0 / kPi) + filter (hz) - 0.02, 0.1);
        double worst = 0.0;
        for (int k = -8; k <= 8; ++k) for (int fold = 1; fold < 3; ++fold) // where the harmonics near multiples of the inner rate land
        {
            const double f = std::abs (fold * 4.0 * kFs - hz * (2 * std::lround (fold * 2.0 * kFs / hz) + 1 + 2 * k));
            if (f > 30.0 && f < 6500.0) worst = std::max (worst, std::abs (line (y, f, 32768)));
        }
        folded[means] = db (worst / std::abs (line (y, hz, 32768)));
        std::printf ("      %s: loudest folded harmonic below 6.5 kHz %.1f dB\n", means ? "means" : "instants", folded[means]);
    }
    within ("what the means are good for, dB", folded[0] - folded[1], 20.0, 100.0);
    return finish();
}
