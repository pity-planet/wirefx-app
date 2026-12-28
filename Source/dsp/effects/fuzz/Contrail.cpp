// Fuzz into an eight-stage phaser, from the maker's service notes.
#include "JetPhaser.h"
#include "Pedal.h"

namespace mr::fuzz
{
namespace
{
enum Role { mode, jet, resonance, rate, fast, drive };

class ContrailVoice
{
public:
    static constexpr int kOversampling = 4;
    static constexpr double kTail = 0.5;

    void prepare (double fs)
    {
        // LM2902 on two batteries. Its slew rate decides how steep the fuzz can get.
        const SlewOpAmpModel opamp { 1.0e6, 0.5e6, 1.0e5, 7.5, -8.8 };

        // The input follower never clips and is ideal here; its coupling is kept.
        buffer_ = 1.0 / (340.0e3 * 47.0e-9) * 0.5 / fs;
        gain_ = Net();
        {
            Net& n = gain_;
            n.supply ("va", "0", 9.0);
            n.input ("in");
            n.R ("in", "0", 100.0e3); n.R ("in", "a", 15.0e3); n.C ("a", "b1", 22.0e-9); n.R ("b1", "0", 220.0e3);
            n.R ("b1", "m", 470.0e3); n.C ("m", "0", 10.0e-6); n.R ("m", "c1", 470.0e3);
            n.R ("va", "vd", 1.0e3); n.C ("vd", "0", 47.0e-6); n.R ("vd", "c1", 15.0e3);
            n.bjt ("c1", "b1", "0", { 1.0e-14, 300.0, 3.0 });
            n.C ("c1", "q", 10.0e-9); n.R ("q", "p", 10.0e3); n.R ("p", "0", 10.0e3);
            n.opampSlew ("p", "n", "o1", opamp); n.R ("n", "0", 10.0e3); n.R ("n", "o1", 2.2e6); n.C ("n", "o1", 470.0e-12);
            n.output ("o1");
            n.prepare (fs);
        }
        clipper_ = Net();
        {
            Net& n = clipper_;
            n.input ("o1");
            n.R ("o1", "r", 10.0e3); n.C ("r", "k", 47.0e-9); n.diodePair ("k", "0", {}, {});
            n.R ("k", "dark", 33.0e3); n.C ("dark", "0", 10.0e-9);
            n.C ("k", "bright", 2.2e-9); n.R ("bright", "0", 33.0e3);
            n.R ("dark", "bright", 100.0e3);
            toDark_ = n.variable ("dark", "top", kClosed); toBright_ = n.variable ("bright", "top", kOpen);
            n.R ("foot", "0", 1.0e3); jet_ = n.pot ("foot", "w", "top", 100.0e3, Taper::audio, 0.8);
            n.R ("w", "0", 220.0e3);
            // The input of the summing amplifier as a load.
            n.C ("w", "s", 22.0e-9); n.R ("s", "0", 119.1e3);
            n.output ("w"); n.output ("k"); // the second one only tells where the edges are
            n.resolveEdges (0.02);
            n.prepare (fs);
        }
        phaser_.prepare (fs);
        step_ = 1.0 / fs;
        glide_ = 1.0 - std::exp (-step_ / (33.0e3 * 33.0e-6)); // 33 k into 33 uF
        bus_ = 1.0 - std::exp (-step_ / (96.0e3 * 1.0e-6));    // sweep bus: its resistors into 1 uF
        fade_ = 1.0 - std::exp (-step_ / 0.003);
        soft_ = 1.0 - std::exp (-step_ / 0.010);
    }

    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case mode:
                mode_ = (int) value;
                if (mode_ < 4) { clipper_.setOhms (toDark_, mode_ < 2 ? kClosed : kOpen); clipper_.setOhms (toBright_, mode_ < 2 ? kOpen : kClosed); }
                break;
            case jet:       clipper_.setPot (jet_, fraction (value)); break;
            case resonance: phaser_.setResonance (fraction (value)); break;
            case rate:      slow_ = value; break;
            case fast:      fast_ = value > 0.5; break;
            case drive:     drive_ = dsp::dbToGain (value); break;
        }
    }

    void reset() noexcept
    {
        gain_.reset(); clipper_.reset(); phaser_.reset();
        rest_ = gain_.out (0);
        hold_ = 0.0; phase_ = 0.0;
        hz_ = goal(); fuzz_ = mode_ < 4 ? 1.0 : 0.0; depth_ = depth(); sweep_ = -depth_; tick_ = 0;
        moveSweep();
    }

    double tick (double volts) noexcept
    {
        const double held = (buffer_ * volts + hold_) / (1.0 + buffer_);
        hold_ = 2.0 * held - hold_;
        const double clean = (volts - held) * (330.0 / 340.0);

        fuzz_ += fade_ * ((mode_ < 4 ? 1.0 : 0.0) - fuzz_);
        double x = (1.0 - fuzz_) * clean;
        if (fuzz_ > 1.0e-6 || mode_ < 4) x += fuzz_ * clipper_.processResolved (gain_.process (clean * drive_) - rest_);

        // Triangle; a change of speed creeps in through 33 k and 33 uF.
        hz_ += glide_ * (goal() - hz_);
        phase_ += hz_ * step_;
        if (phase_ >= 1.0) phase_ -= 1.0;
        depth_ += soft_ * (depth() - depth_);
        const double triangle = phase_ < 0.5 ? 4.0 * phase_ - 1.0 : 3.0 - 4.0 * phase_;
        sweep_ += bus_ * (triangle * depth_ - sweep_);
        if (++tick_ >= 16) { tick_ = 0; moveSweep(); }

        return phaser_.tick (x);
    }

    int  numNets() const noexcept { return 2; }
    Net& net (int n) noexcept     { return n == 0 ? gain_ : clipper_; }

    // Channel resistance at a gate voltage above cut-off. Near cut-off the channel fades
    // out exponentially instead of ending in a corner.
    static double drainOhms (double overdrive) noexcept
    {
        constexpr double idss = 2.0e-3, cutoff = 1.5, knee = 0.02;
        const double x = overdrive / knee, above = x > 30.0 ? overdrive : knee * std::log1p (std::exp (x));
        return cutoff * cutoff / (2.0 * idss * std::max (above, 1.0e-6));
    }

private:
    static constexpr double kClosed = 1.0, kOpen = 1.0e9;
    // Full speed voltage gives 6.2 Hz.
    double goal() const noexcept { return fast_ ? 6.2 : slow_; }
    // Amplitude on the gates in volts: a triangle of 8.15 V peak to peak through 56 k or
    // 220 k against 12 k, then 470 k against the 120 k of the bias network.
    double depth() const noexcept { return 0.5 * 8.15 * (mode_ == 0 || mode_ == 2 || mode_ == 4 ? 12.0 / 68.0 : 12.0 / 232.0) * (120.0 / 600.0); }
    void moveSweep() noexcept { phaser_.setDrain (drainOhms (kCentre + sweep_)); }
    // The bias trimmer is set so that the deep sweep just reaches cut-off.
    static constexpr double kCentre = 0.165;

    Net gain_, clipper_;
    JetPhaser phaser_;
    int toDark_ = 0, toBright_ = 0, jet_ = 0, mode_ = 0, tick_ = 0;
    bool fast_ = false;
    double buffer_ = 0.0, hold_ = 0.0, rest_ = 0.0, drive_ = 1.0, step_ = 1.0, glide_ = 1.0, bus_ = 1.0, fade_ = 1.0, soft_ = 1.0;
    double slow_ = 0.5, hz_ = 0.5, phase_ = 0.0, depth_ = 0.0, sweep_ = 0.0, fuzz_ = 1.0;
};
} // namespace

void addContrail (Registry& r)
{
    Knob speed = knob (rate, "rate", "Slow Rate", Unit::hertz, 0.15f, 4.0f, 0.5f);
    speed.spec.tempoSync = true;
    addPedal<ContrailVoice> (r, Method::circuit, "fuzz.contrail", "Contrail Fuzz Phase", "Roland AP-7 Jet Phaser",
        "Fuzz stage, clipper and tone taps are solved from the service notes; the eight all-pass stages, the mix and the "
        "resonance path are solved with their component values and linear op-amps. The JFETs are resistors that follow "
        "the gate voltage, with an estimated cut-off voltage and the bias trimmed to the middle. The oscillator is an "
        "ideal triangle at the calculated rates. Which mode name belongs to which contact is an assumption. Drive is an addition.",
        { choice (mode, "mode", "Mode", { "Jet 1", "Jet 2", "Jet 3", "Jet 4", "Phase 1", "Phase 2" }), dial (jet, "jet", "Jet Level", 8.0f),
          dial (resonance, "resonance", "Resonance", 5.0f), speed, onOff (fast, "fast", "Fast", 0.0f), inDb (drive, "drive", "Drive", -24.0f, 12.0f, 0.0f), trim (15.0f) });
}
} // namespace mr::fuzz
