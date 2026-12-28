// A drive whose Mid knob walks through three families of distortion.
#include "../../core/Circuit.h"
#include "Desk.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
// Three characters at Mid 0, 50 and 100. Between them the two neighbours run side by side.
struct Anchor
{
    dsp::Oversampler over;
    dsp::OnePole thin, coupling, rest;
    dsp::Biquad shape, top;
    Curve::Memory first, second;
    Ramp gain, share;
    bool runs = false;
};
struct MorphSide { Anchor anchor[3]; circuit::Circuit tone; double listen = 0.0, gate = 1.0; Ramp level; };

class Morph : public Desk<MorphSide>
{
    enum { drive, bass, mid, treble, level };
public:
    Morph() : Desk (describe()) {}
    static EffectInfo describe()
    {
        const auto percent = mr::Unit::percent;
        return behaves ("drive.morph", "Morph Drive", "Line 6 L6 Drive",
                        "Published and followed: a modified Colorsound Overdriver whose Mid goes from a 1970s fuzz over a modern distortion to the grit of a starved Tone Bender. "
                        "Bass and Treble are the tone network of Poppy Drive around an ideal amplifier. The three characters are ours: round and full with uneven halves, symmetric and hard above 320 Hz with 10 dB more at 620 Hz in front of it, and lopsided with a gate and a lift at 1 kHz; 10 to 60 dB of gain.",
                        { dial ("drive", "Drive", 0, 100, 50, percent), dial ("bass", "Bass", 0, 100, 50, percent), dial ("mid", "Mid", 0, 100, 50, percent), dial ("treble", "Treble", 0, 100, 50, percent), dial ("level", "Output", 0, 100, 50, percent) });
    }
    bool solved() const noexcept { return ok_; }

private:
    static constexpr double kGate = 4.466835921509631e-3;  // peak of a sine at -50 dBFS
    void setUp() override
    {
        // One germanium-like stage for all: it leans to one side, as its bias point does.
        first_.set ([] (double x) { return shapes::lopsided (x, 1.0, 0.7, [] (double v) { return shapes::rounded (v, 1.6); }); }, 60.0);
        second_[0].set ([] (double x) { return shapes::lopsided (x, 1.0, 0.7, [] (double v) { return std::tanh (v); }); }, 14.0);
        second_[1].set ([] (double x) { return shapes::hard (x, 0.12); }, 1.2);
        second_[2].set ([] (double x) { return shapes::lopsided (x, 1.0, 0.4, [] (double v) { return shapes::hard (v, 0.25); }); }, 1.4);

        fall_ = std::exp (-1.0 / (0.030 * rate())); swing_ = 1.0 - std::exp (-1.0 / (0.004 * rate()));
        ok_ = true;
        both ([this] (MorphSide& s)
        {
            // Linear: the network of Poppy Drive with its transistor as an ideal inverting amplifier.
            auto& t = s.tone = circuit::Circuit();
            t.input ("g");
            t.R ("g", "h", 4.7e3); t.C ("h", "i", 100e-9); pot_[0] = t.pot ("i", "j", "h", 100e3, circuit::Taper::linear); t.R ("i", "k", 4.7e3); t.R ("j", "l", 39e3);
            t.C ("g", "m", 10e-9); pot_[1] = t.pot ("m2", "o", "m", 100e3, circuit::Taper::linear); t.C ("m2", "k", 10e-9); t.R ("o", "l", 5.6e3);
            t.C ("l", "p", 100e-9); t.R ("p", "k", 470e3); t.opampIdeal ("0", "p", "k"); t.output ("k");
            ok_ = t.prepare (rate()) && ok_;
            constexpr double thin[3] { 40.0, 320.0, 120.0 }, top[3] { 2800.0, 4000.0, 6500.0 };
            for (int i = 0; i < 3; ++i)
            {
                auto& a = s.anchor[i];
                a.over.setFactor (8); a.thin.set (rate(), thin[i]); a.coupling.set (8.0 * rate(), i == 0 ? 30.0 : 100.0); a.rest.set (rate(), 15.0);
                a.top.lowpass (rate(), top[i], i == 0 ? 0.55 : 0.7071);
            }
            s.anchor[0].shape.lowShelf (rate(), 160.0, 0.6, 6.0);
            s.anchor[1].shape.peak (rate(), 620.0, 0.8, 10.0);
            s.anchor[2].shape.peak (rate(), 1000.0, 0.8, 8.0);
        });
    }
    void turn (bool now) noexcept
    {
        constexpr int knob[2] { bass, treble };
        for (int i = 0; i < 2; ++i)
            if (const double v = value (knob[i]); now || std::abs (v - turned_[i]) > 1.0e-5) { turned_[i] = v; both ([&] (MorphSide& s) { s.tone.setPot (pot_[i], v / 100.0); }); }
    }
    void tune (bool now) noexcept override
    {
        if (ok_) turn (now);
        const double at = value (mid) / 50.0, gain = 10.0 + 0.5 * value (drive);
        constexpr double ceiling[3] { 0.165, 0.135, 0.17 }, second[3] { 1.6, 4.0, 5.0 };
        both ([&] (MorphSide& s)
        {
            for (int i = 0; i < 3; ++i)
            {
                auto& a = s.anchor[i];
                // The shares add up to more than one in between, where the two waves differ in phase.
                const double near = std::clamp (1.0 - std::abs (at - i), 0.0, 1.0), share = near * (1.0 + 0.35 * (1.0 - near));
                if (near > 0.0 && ! a.runs) wake (a, i);
                a.runs = near > 0.0 || a.share.value() > 1.0e-6;
                a.share.to (ceiling[i] * share, kInterval, now); a.gain.to (dsp::dbToGain (gain) / (ceiling[i] * second[i]), kInterval, now);
            }
            s.level.to (levelGain (value (level), 50.0), kInterval, now);
        });
    }
    void wake (Anchor& a, int which) noexcept
    {
        a.over.reset(); a.thin.reset(); a.coupling.reset(); a.rest.reset(); a.shape.reset(); a.top.reset();
        a.first = first_.rest(); a.second = second_[which].rest();
    }
    void clear (MorphSide& s) noexcept override { for (int i = 0; i < 3; ++i) wake (s.anchor[i], i); if (ok_) s.tone.reset(); s.listen = 0.0; s.gate = 0.0; }

    double run (MorphSide& s, double x) noexcept override
    {
        if (! ok_) return x;
        s.listen = std::max (std::abs (x), s.listen * fall_);
        double sum = 0.0;
        constexpr double second[3] { 1.6, 4.0, 5.0 };
        for (int i = 0; i < 3; ++i)
        {
            auto& a = s.anchor[i];
            const double gain = a.gain.next(), share = a.share.next();
            if (! a.runs) continue;
            double y = a.over.process (gain * a.shape.process (a.thin.high (x)), [&] (double v) { return second_[i].process (a.second, second[i] * a.coupling.high (first_.process (a.first, v))); });
            y = a.top.process (a.rest.high (y));
            if (i == 2) // starved: below -50 dBFS it lets go
            {
                const double open = s.listen >= kGate ? 1.0 : (s.listen / kGate) * (s.listen / kGate);
                s.gate += swing_ * (open - s.gate);
                y *= s.gate;
            }
            sum += share * y;
        }
        return -s.level.next() * s.tone.process (sum); // the amplifier turns the wave over
    }
    Curve first_, second_[3];
    int pot_[2] { -1, -1 };
    double turned_[2] {}, fall_ = 0.0, swing_ = 1.0;
    bool ok_ = false;
};
} // namespace

void addMorphDrive (Registry& r) { enter<Morph> (r); }
} // namespace mr::drive
