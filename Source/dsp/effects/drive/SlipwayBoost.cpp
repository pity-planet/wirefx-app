// Slipway Boost: the way into a tape echo without the tape. One field-effect transistor on nine volts that hears the guitar through a large resistor, and a gain
// pot right behind it. What makes it is that this stage never stands still:
//
//   the way in       100 k in front of a gate whose capacity grows as the stage works. The harder the stroke, the rounder its edge
//   the voice        low mids a little fuller, the middle around 900 Hz half a step back, and the top stays open
//   the curve        towards the floor a round shoulder, the other way a long bend: a second harmonic that comes with the touch and goes with it
//   the gate         a stroke beyond a third of a volt charges the capacitor in front. The stage rests lower for a moment and comes back while the note rings
//   the floor        comes a little nearer after a hard stroke, and goes away again within a quarter of a second
//   the pot          nothing stands behind it, so the wire that follows takes treble, and how much depends on where Gain is. From the middle up the stage works harder too
#include "../../core/Dsp.h"
#include "../../core/Effect.h"

namespace mr::drive
{
namespace
{
constexpr double kPi2 = 6.283185307179586;

// Gain is printed from 1 to 9 with 0 dB at 5 and 11 dB at 9: at the middle of its way the wiper has 30 % of the track.
double track (double printed) noexcept
{
    const double x = std::clamp ((printed - 1.0) / 8.0, 0.0, 1.0);
    return x < 0.5 ? 0.298 * std::pow (2.0 * x, 1.6) : 0.298 + 0.702 * (0.45 * (2.0 * x - 1.0) + 0.55 * (2.0 * x - 1.0) * (2.0 * x - 1.0));
}

class SlipwayBoost : public Effect
{
public:
    enum { gain, cable };
    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate; fast_ = kTimes * fs_; for (auto& s : side_) s.over.setFactor (kTimes);
        for (auto* g : { &pre_, &post_, &wire_ }) g->prepare (fs_ / kGrid, 9.0);
        for (auto& s : side_) { s.foot.peak (fs_, 245.0, 0.65, 4.2); s.edge.peak (fs_, 900.0, 0.70, -1.9); s.glass.highShelf (fs_, 3000.0, 0.6, 2.7); s.in.set (fs_, 14.0); s.out.set (fs_, 7.0); }
        charge_ = 1.0 / (0.0050 * fast_); drain_ = std::exp (-1.0 / (0.0520 * fast_)); near_ = 1.0 - std::exp (-1.0 / (0.0040 * fast_)); far_ = std::exp (-1.0 / (0.2300 * fast_)); reset();
    }
    void reset() noexcept override { for (auto& s : side_) s.clear(); fresh_ = true; count_ = 0; }
    void setParameter (int index, float value) noexcept override { if (index == gain) dial_ = std::clamp ((double) value, 1.0, 9.0); else if (index == cable) metres_ = std::clamp ((int) std::lround (value), 0, 3); }
    double tailSeconds() const noexcept override { return 0.3; }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (fresh_ || --count_ <= 0) aim();
            float* const io[2] { b.left + i, b.right + i };
            for (int c = 0; c < 2; ++c)
            {
                Side& s = side_[c]; double x = io[c][0]; if (! std::isfinite (x)) x = 0.0;
                const double u = pre_.value() * s.glass.process (s.edge.process (s.foot.process (s.in.high (std::clamp (x, -20.0, 20.0)))));
                double y = s.over.process (u, [&] (double v) noexcept { s.wire += k_ * (stage (s, v) - s.wire); return s.wire; });
                y = post_.value() * s.out.high (y);
                io[c][0] = std::abs (y) < 1.0e-20 ? 0.0f : (float) y;
            }
        }
    }

private:
    static constexpr int kTimes = 4, kGrid = 16;
    struct Side
    {
        dsp::Biquad foot, edge, glass; dsp::OnePole in, out; dsp::Oversampler over; double gate = 0.0, held = 0.0, floor = 0.0, last = 0.0, wire = 0.0;
        void clear() noexcept { foot.reset(); edge.reset(); glass.reset(); in.reset(); out.reset(); over.reset(); gate = held = floor = last = wire = 0.0; }
    };

    // Every sixteenth sample, counted here and not by the block.
    void aim() noexcept
    {
        count_ = kGrid; const double t = track (dial_), up = std::max (0.0, (dial_ - 5.0) / 4.0), push = dsp::dbToGain (7.0 * up);
        // The pot, 250 k behind 22 k, with everything the wiper sees; and its wire, 100 pF for a metre and 1 M at the end of it.
        const double ohms = 1.0 / (1.0 / (22.0e3 + 250.0e3 * (1.0 - t)) + 1.0 / (250.0e3 * t + 1.0) + 1.0e-6); static constexpr double farads[4] { 30.0e-12, 330.0e-12, 630.0e-12, 1030.0e-12 };
        const double want[3] { push, t / 0.298 / push * kLevel, std::log (1.0 / (kPi2 * ohms * farads[metres_])) }; dsp::Smoother* const to[3] { &pre_, &post_, &wire_ };
        for (int k = 0; k < 3; ++k) { if (fresh_) to[k]->snap (want[k]); else { to[k]->set (want[k]); (void) to[k]->next(); } }
        k_ = 1.0 - std::exp (-kPi2 * std::exp (wire_.value()) / fast_); fresh_ = false;
    }
    // One step of the stage, in volts at the gate.
    double stage (Side& s, double v) noexcept
    {
        // The gate is the lower corner of a low-pass whose capacity follows how steep the stage stands and how near it is to its floor.
        const double deep = std::max (0.0, s.last), load = 1.0 + 3.6 * deep * deep / (0.06 + deep * deep); s.gate += kIn / (fast_ * load + kIn) * (v - s.gate);
        const double u = s.gate - s.held; if (u > 0.36) s.held += charge_ * (u - 0.36); s.held *= drain_;
        // Down to the floor the shoulder is round, up to the supply the bend is long. Both have slope one where the stage rests.
        const double floor = 1.12 - 0.34 * s.floor, w = u + kEven * u * u / (1.0 + 1.5 * std::abs (u)); double y;
        if (w >= 0.0) { const double a = w / floor, q = a * a; y = w / std::sqrt (std::sqrt (1.0 + q * q)); } else y = w / (1.0 - w / 2.2);
        const double wants = std::clamp (2.2 * (u - 0.16), 0.0, 1.0); if (wants > s.floor) s.floor += near_ * (wants - s.floor); else s.floor *= far_;
        s.last = y; return y;
    }
    static constexpr double kIn = kPi2 * 21000.0, kEven = 0.24, kLevel = 0.95;

    double fs_ = 48000.0, fast_ = 192000.0, charge_ = 0.0, drain_ = 1.0, near_ = 0.0, far_ = 1.0, k_ = 1.0, dial_ = 5.0; int metres_ = 1, count_ = 0; bool fresh_ = true; dsp::Smoother pre_, post_, wire_; Side side_[2];
};
} // namespace

void addSlipwayBoost (Registry& registry)
{
    EffectInfo i;
    i.id = "drive.slipway"; i.name = "Slipway Boost"; i.category = "Drive"; i.reference = "Dunlop Echoplex Preamp EP101"; i.method = Method::behavioural;
    i.note = "The maker says that it has a field-effect transistor and the signal path of the EP-3, and prints its figures: 0 dB at 5 and 11 dB at 9, here the mean from 100 Hz to 4 kHz, 55 k at the output with Gain in the middle, a light overdrive from 7 on, a highest input of -5 dBV: there the stage is 1.5 dB short at 1 kHz with Gain at 5. These are kept; the output figure shows that the pot stands behind the transistor, so the cable that follows takes treble, most of it in the middle, and that Gain at 1 is silence. "
             "No trace of the pedal is published. How the stage behaves is ours, after what players say of it: low mids that are some 4 dB fuller around 250 Hz, some 2 dB less around 900 Hz, an open top that gets rounder with a hard stroke, a second harmonic that follows the touch and grows with Gain above 5, and a stage that sinks after a hard stroke and comes back while the note rings. Cable is added: the length of wire behind the pedal, 100 pF for a metre.";
    ParamSpec g; g.id = "gain"; g.name = "Gain"; g.min = 1.0f; g.max = 9.0f; g.def = 5.0f; i.params.push_back (g);
    ParamSpec c; c.id = "cable"; c.name = "Cable"; c.unit = Unit::choice; c.min = 0.0f; c.max = 3.0f; c.def = 1.0f; c.choices = { "None", "3 m", "6 m", "10 m" }; i.params.push_back (c);
    registry.add ({ i, [] { return std::make_unique<SlipwayBoost>(); } });
}
} // namespace mr::drive
