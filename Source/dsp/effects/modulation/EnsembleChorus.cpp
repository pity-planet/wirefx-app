// Mains-powered chorus and vibrato: a preamp with a gain of 48 in front of a
// 512-stage line, a dark reconstruction filter and separate output networks.
#include "Bucket.h"
#include "Modulation.h"
#include "Networks.h"

namespace mr::modulation
{
namespace networks
{
void ensembleAntiAlias (Net& n)
{
    n.input ("p");
    n.R ("p", "a", 22.0e3);    n.C ("p", "a", 6.8e-9);     n.R ("a", "0", 10.0e3);
    n.R ("a", "b", 10.0e3);    n.C ("b", "e", 4.7e-9);
    n.R ("b", "c", 10.0e3);    n.C ("c", "0", 1.0e-9);
    n.follower ("c", "e");
    n.C ("e", "i", 100.0e-9);  n.R ("i", "0", 100.0e3);
    n.output ("i");
}

void ensembleRecovery (Net& n)
{
    n.input ("p");
    n.R ("p", "a", 22.0e3);    n.C ("a", "0", 4.7e-9);
    n.R ("a", "b", 6.8e3);     n.C ("b", "e", 1.0e-9);
    n.R ("b", "c", 15.0e3);    n.C ("c", "e", 1.0e-9);
    n.R ("c", "d", 15.0e3);    n.C ("d", "0", 470.0e-12);
    n.follower ("d", "e");
    n.output ("e");
}

int ensembleOutput (Net& n)
{
    n.input ("p");             n.input ("e");
    n.R ("p", "a", 12.0e3);    n.C ("a", "b", 0.47e-6);    n.R ("b", "0", 1.5e3);
    n.R ("b", "direct", 3.3e3); n.R ("direct", "0", 4.7e3);
    n.C ("e", "c", 0.47e-6);   n.R ("c", "d", 2.2e3);      n.R ("d", "0", 100.0e3);
    n.R ("d", "wet", 2.2e3);   n.R ("wet", "0", 4.7e3);
    n.output ("direct");       n.output ("wet");
    return n.variable ("direct", "wet", 1.0);
}
} // namespace networks

namespace
{
constexpr double kFilterExact = 6000.0;
constexpr double kFeedback = 470.0e3, kLeg = 10.0e3, kSwing = 12.0; // preamp: 13 V supply

// Non-inverting stage with a capacitor in its gain leg. At the supply rail the
// feedback divider keeps running, so the capacitor sees the clipped output.
struct GainStage
{
    void prepare (double rate) noexcept { half_ = 1.0 / (2.0 * rate * 0.47e-6); reset(); }
    void reset() noexcept { volts_ = current_ = 0.0; }
    double run (double in, bool clip) noexcept
    {
        const double held = volts_ + half_ * current_, r = kLeg + half_;
        double i = (in - held) / r, out = in + kFeedback * i;
        if (clip)
        {
            const double limited = rail (out, kSwing);
            if (limited != out)
            {
                out = limited;
                i = ((out / kFeedback + held / r) / (1.0 / kFeedback + 1.0 / r) - held) / r;
            }
        }
        volts_ = held + half_ * i;
        current_ = i;
        return out;
    }
    double half_ = 1.0, volts_ = 0.0, current_ = 0.0;
};

// The vibrato's oscillator is a circuit of its own: an integrator, its output clipped by
// two diodes behind the RATE pot, and a second lag from there back to the integrator.
// Slow sweeps come out larger than fast ones, so that the pitch moves about as far at
// every speed. Solved once for eleven positions of the pot; off the audio thread.
struct VibratoOscillator
{
    static constexpr int kPoints = 10;
    std::array<double, kPoints + 1> seconds {}, volts {}; // period, and peak to peak at the integrator

    double read (const std::array<double, kPoints + 1>& t, double position) const noexcept
    {
        const double x = position * kPoints; const size_t i = (size_t) std::clamp ((int) x, 0, kPoints - 1);
        return t[i] + (x - (double) i) * (t[i + 1] - t[i]);
    }
    // Where the pot stands for a period, for a speed that comes from a note.
    double position (double period) const noexcept
    {
        for (size_t i = 0; i < kPoints; ++i)
            if (period >= seconds[i + 1]) return std::clamp (((double) i + (seconds[i] - period) / (seconds[i] - seconds[i + 1])) / kPoints, 0.0, 1.0);
        return 1.0;
    }
    void solve()
    {
        constexpr double rate = 4000.0;
        constexpr int kSettle = 12000, kKeep = 4000;
        for (int n = 0; n <= kPoints; ++n)
        {
            const double pot = speedPot (100.0e3, (double) n / kPoints) + 1.0;
            circuit::Circuit c;
            c.input ("kick");          c.R ("kick", "m", 1.0e6);
            c.opamp ("0", "m", "o", { 2.0e4, kSwing, -kSwing });
            c.C ("m", "o", 82.0e-9);   c.R ("m", "b", 18.0e3);     c.C ("b", "0", 4.7e-6);
            c.R ("b", "a", 3.9e3);     c.C ("a", "0", 10.0e-6);    c.diodePair ("a", "0", {}, {});
            c.R ("a", "p", pot * 220.0e3 / (pot + 220.0e3));       c.R ("p", "o", 2.2e3);
            c.output ("o");
            [[maybe_unused]] const bool ok = c.prepare (rate);
            assert (ok);
            double low = 1.0e9, high = -1.0e9, last = 0.0, first = -1.0, latest = 0.0;
            int turns = 0;
            for (int i = 0; i < kSettle + kKeep; ++i)
            {
                c.process (i < 40 ? 1.0 : 0.0);
                const double v = c.out (0);
                if (i > kSettle)
                {
                    low = std::min (low, v); high = std::max (high, v);
                    if (last < 0.0 && v >= 0.0) { latest = i - v / (v - last); if (first < 0.0) first = latest; else ++turns; }
                }
                last = v;
            }
            seconds[(size_t) n] = turns > 0 ? (latest - first) / turns / rate : 0.2;
            volts[(size_t) n] = high - low;
        }
    }
};
const VibratoOscillator& vibratoOscillator()
{
    static const VibratoOscillator solved = [] { VibratoOscillator o; o.solve(); return o; }();
    return solved;
}

struct EnsembleControl { double clock, direct, wet, treble; bool stereo; };

struct EnsembleVoice
{
    void prepare (double rate, int side)
    {
        *this = EnsembleVoice();
        networks::ensembleAntiAlias (before);
        networks::ensembleRecovery (after);
        link = networks::ensembleOutput (output);
        [[maybe_unused]] const bool ok = before.prepare (rate, kFilterExact) && after.prepare (rate, kFilterExact) && output.prepare (rate);
        assert (ok);
        // 0.6: 4 V at the preamp give 750 mV at the last follower on the factory waveform chart.
        line.prepare ({ 512, Bucket::ceilingAt (15.0), 0.25e-3, 0.6 }, rate, 0x7E10u + (uint32_t) side);
        dark.set (rate, 1200.0);
        release = std::exp (-1.0 / (330.0e3 * 80.0e-9 * rate));
        wetOnly = side == 1;
    }
    void reset() noexcept { before.reset(); after.reset(); output.reset(); line.reset(); dark.reset(); held = 0.0; }
    double run (double p, const EnsembleControl& c) noexcept
    {
        // Detector: a gain of 143, two diodes and 80 nF with 330k. Its voltage pinches
        // off the transistor that shorts the wet signal while nothing is played.
        held = std::max (held * release, std::min (12.0, std::abs (p) * (1.0 + 470.0 / 3.3)) - 1.2);
        const double open = std::clamp (held / 3.0, 0.0, 1.0);
        double w = after.process (line.process (before.process (p), c.clock));
        const double low = dark.low (w);
        w = low + c.treble * (w - low);
        const double u[2] { c.direct * p, c.wet * (0.04 + 0.96 * open * open) * w };
        output.processAll (u);
        return output.out (c.stereo && wetOnly ? 1 : 0);
    }
    Net before, after, output;
    Bucket line;
    dsp::OnePole dark;
    double release = 0.0, held = 0.0;
    int link = 0;
    bool wetOnly = false;
};

class EnsembleChorus : public MonoPedal<EnsembleVoice, EnsembleControl>
{
public:
    enum Param { mode, intensity, speed, depth, level, input, direct, output, preamp, trim, tone, spread, notes, headroom };
    using MonoPedal::MonoPedal;

private:
    void build() override
    {
        MonoPedal::build();
        for (auto& o : hot_) o.setFactor (2 * factor());
        for (auto& g : gain_) g.prepare (fs() * 2 * factor());
        turn_.prepare (fs());
        wobble_ = &vibratoOscillator();
        for (auto& s : smooth_) s.prepare (fs(), 1.0 / (2.0 * kPi * 4.0e3 * 1.0e-6));
        lowCorner_ = 1.0 - std::exp (-2.0 * kPi * 7.0 / fs());

        // First transistor, used by the HIGH position. The coupling capacitors and the
        // load behind them are replaced by batteries at the voltages they settle to.
        const auto stage = [] (circuit::Circuit& c)
        {
            c.supply ("v", "0", 13.0);
            c.R ("v", "c", 10.0e3);   c.R ("c", "b", 330.0e3);
            c.R ("b", "0", 56.0e3);   c.R ("e", "0", 680.0);
            c.bjt ("c", "b", "e", { 1.0e-14, 300.0, 4.0 });
        };
        circuit::Circuit rest;
        stage (rest);
        rest.output ("c"); rest.output ("b");
        [[maybe_unused]] const bool ok = rest.prepare (48000.0);
        assert (ok);
        rest.process (0.0);
        circuit::Circuit c;
        c.input ("s");
        stage (c);
        c.supply ("t", "s", rest.out (1)); c.R ("t", "b", 1.5e3);
        c.supply ("u", "0", rest.out (0)); c.R ("u", "c", 1.0 / (1.0 / 100.0e3 + 1.0 / 50.0e3));
        c.output ("c");
        traceStage<1> (c, -3.0, 3.0, { &first_ });
    }
    void clear() noexcept override
    {
        MonoPedal::clear();
        for (auto& o : hot_) o.reset();
        for (auto& g : gain_) g.reset();
        turn_.reset(); drift_[0] = drift_[1] = 0.0;
        for (auto& s : smooth_) s.snap (0.0);
    }
    void dials() noexcept override
    {
        vibrato_ = picked (mode) == 1;
        double hz = 1.0;
        if (vibrato_)
        {
            // The solved periods are 0.270 to 0.075 s. One factor of 1.207, electrolytics above
            // their label, gives both the 325 and the 90 ms of the service notes; one of
            // 1.23 gives the 6.5 V of the waveform chart at the fast end.
            hz = 1.0 / (1.207 * wobble_->read (wobble_->seconds, value (speed) / 10.0));
            const double x = wobble_->position (1.0 / (1.207 * sweepHz (notes, hz, 0.05, 20.0)));
            // 8.2k and the DEPTH pot behind 4.7k leave 0.6 of it. 11 V there are the whole range
            // of the clock, which a diode keeps from being left.
            const double atClock = 0.603 * 1.23 * wobble_->read (wobble_->volts, x);
            sweepSize_ = std::min (1.0, atClock / 11.0) * (value (depth) / 10.0 * 50.0 + 4.7) / 54.7;
        }
        else
        {
            // 180k and 220k set the size of the triangle. The integrator sees 100k and 18k
            // behind the wiper of INTENSITY. Gives 2.38 to 0.334 s, and the service notes 2.4 to 0.325 s.
            const double low = 10.0e3 * value (intensity) / 10.0 + 1.5e3, source = low * (111.5e3 - low) / 111.5e3;
            hz = integratorHz (220.0e3, 180.0e3, low / 111.5e3, 118.0e3 + source, 82.0e-9);
            sweepSize_ = 1.0;
        }
        turn_.setHz (sweepHz (notes, hz, 0.05, 20.0));

        const double position = taperFraction (Taper::audio, value (level) / 10.0) + 2.0e-5;
        const double g = dsp::dbToGain (value (headroom));
        high_ = picked (input) == 1; clip_ = picked (preamp) == 1;
        to (before_, g); to (pot_, position);
        // Makes the default setting as loud as no effect: 0.12 at the pot, 48 in the
        // preamp and a loss of 17 behind the delay line are undone.
        to (in_, 1.0);
        to (out_, 3.4 * dsp::dbToGain (value (trim)) / g);
        to (direct_, value (direct) / 100.0);
        treble_ = value (tone) / 100.0;
        stereo_ = picked (output) == 1;
        for (auto& v : voice_) v.output.set (v.link, stereo_ ? 1.0e9 : 1.0);
        offset_ = value (spread) / 360.0;
    }
    bool mayLink() const noexcept override { return target (output) == 0.0f && target (spread) == 0.0f; }
    void unlink() noexcept override { MonoPedal::unlink(); voice_[1].wetOnly = true; hot_[1] = hot_[0]; gain_[1] = gain_[0]; drift_[1] = drift_[0]; smooth_[1] = smooth_[0]; }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void sweep() noexcept override
    {
        for (int s = 0; s < 2; ++s)
        {
            const double p = turn_.at (s * offset_);
            const double u = smooth_[(size_t) s].next (sweepSize_ * (vibrato_ ? sine (p) : triangle (p)));
            // Clock period through 5 us, 11.72 us (3 ms of delay) and 16 us, the figures
            // on the factory waveform chart.
            clock_[(size_t) s] = 1.0e6 / (11.72 + (5.5 - 1.22 * u) * u);
        }
        turn_.advance();
        beforeNow_ = before_.next(); potNow_ = pot_.next(); directNow_ = direct_.next();
    }
    // The last follower hangs on the same supply as the preamp: Level, Trim and Headroom turned
    // against each other cannot make it any louder than that.
    void frame (double& l, double& r) noexcept override { MonoPedal::frame (l, r); l = rail (l, kSwing); r = rail (r, kSwing); }
    EnsembleControl control (int s) noexcept override { return { clock_[(size_t) s], directNow_, 1.0, treble_, stereo_ }; }
    double side (int s, double x) noexcept override
    {
        const double source = x * beforeNow_;
        double& drift = drift_[(size_t) s];
        auto& g = gain_[(size_t) s];
        const double p = hot_[(size_t) s].process (source, [&] (double v) noexcept { return g.run (potNow_ * (high_ ? first_ (v) : v), clip_); });
        drift += lowCorner_ * (p - drift); // the transistor stage and a clipped signal leave some DC on the couplings
        return MonoPedal::side (s, p - drift);
    }

    std::array<dsp::Oversampler, 2> hot_;
    std::array<GainStage, 2> gain_;
    std::array<double, 2> drift_ {}, clock_ {};
    std::array<Lag, 2> smooth_;
    Curve first_;
    const VibratoOscillator* wobble_ = nullptr;
    Phase turn_;
    Ramp before_, pot_, direct_;
    double beforeNow_ = 1.0, potNow_ = 0.12, directNow_ = 1.0, sweepSize_ = 1.0, treble_ = 1.0, offset_ = 0.0, lowCorner_ = 0.0;
    bool vibrato_ = false, high_ = false, clip_ = true, stereo_ = false;
};
} // namespace

void addEnsembleChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.ensemble-chorus";
    i.name = "Ensemble Two-Way";
    i.reference = "Boss CE-1";
    i.method = Method::circuit;
    i.note = "Preamp with its supply rails, input transistor, filters, output networks and both oscillators follow the factory schematic; the vibrato's is solved from its netlist, so its sweep gets smaller as it gets faster. "
             "The clock runs through the three periods printed on the factory waveform chart; how it gets there and the detector that mutes the wet signal are behavioural. "
             "In vibrato the drawing keeps the direct sound: turn Direct down, or use the right output in Stereo. "
             "Direct, Preamp Off, Trim, Tone, Spread, Headroom and Note are additions.";
    ParamSpec intensity = knob ("intensity", "Intensity", 4.0f);
    intensity.tempoSync = true;
    i.params = {
        choice ("mode", "Mode", { "Chorus", "Vibrato" }, 0),
        intensity,
        speedKnob ("rate", "Rate", 4.0f),
        knob ("depth", "Depth", 5.0f),
        knob ("level", "Level", 6.0f),
        choice ("input", "Input", { "Low", "High" }, 0),
        percent ("direct", "Direct", 100.0f),
        choice ("output", "Output", { "Mono", "Stereo" }, 0),
        choice ("preamp", "Preamp", { "Off", "On" }, 1),
        decibels ("trim", "Trim", -24.0f, 12.0f, -4.0f),
        percent ("tone", "Tone", 100.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
        decibels ("headroom", "Headroom", -12.0f, 12.0f, 0.0f),
    };
    addBlock<EnsembleChorus> (r, i);
}
} // namespace mr::modulation
