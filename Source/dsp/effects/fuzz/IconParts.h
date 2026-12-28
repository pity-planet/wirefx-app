#pragma once
// What the fuzzes in the Icon... files have in common: part data, the controls of the
// guitar in front, and a frame for circuits that are solved in one or more nets.
//
// Supply: a fresh battery. Positive-ground pedals with PNP transistors are written down
// upside down, with NPN models and a positive supply; tick() turns the signal over on
// the way in and out.
#include "Pedal.h"

namespace mr::fuzz::icon
{
constexpr double kBattery = 9.0;

// Silicon: small-signal types of the time, saturation current so that a base-emitter
// voltage of 0.55 to 0.6 V belongs to 0.1 mA, as measured in the units.
constexpr BjtModel silicon (double hfe) { return { 4.0e-14, hfe, 3.0 }; }
// Germanium: like the other germanium fuzzes of the family. `leak` is the reverse
// current of the collector junction at room temperature, in amperes.
constexpr BjtModel germanium (double hfe, double leak = 0.8e-6, double is = 1.0e-6) { return { is, hfe, is / leak }; }
// Point-contact and gold-bonded germanium diodes: 1N34A, OA90, 1N270, 1N695.
constexpr DiodeModel kGeDiode { 2.0e-7, 1.3 };
constexpr DiodeModel kLed { 3.0e-18, 1.95 };                 // red, 1.7 V at 1 mA

enum Shared { guitarRole = 100, pickupRole = 101 };

// The part of a voice that every one of these pedals has: the guitar in front.
class Front
{
public:
    void addTo (Net& n)                              { net_ = &n; guitar_.addTo (n); }
    // The net moves with its voice when a voice is copied.
    void follow (Net& n) noexcept                    { net_ = &n; }
    bool control (int role, double value) noexcept
    {
        if (role == guitarRole) volume_ = value; else if (role == pickupRole) kind_ = (int) value; else return false;
        guitar_.set (*net_, volume_, kind_);
        return true;
    }
    double share() const noexcept                    { return guitar_.share(); }

private:
    Net* net_ = nullptr;
    Guitar guitar_;
    int kind_ = 0;
    double volume_ = 10.0;
};

// Nets in a row. Copying keeps the pointer of the front at the copy's own first net.
template <int N>
class Chain
{
public:
    // Nets that switch run at half of this, twice the host rate, and give two values for each
    // step, see Net::processPair(). Between two edges that gives the partials of eight times.
    // Nets that only filter and follow run at this rate, one sample after the other.
    static constexpr int kOversampling = 4;
    static constexpr double kTail = 0.5;
    static constexpr bool kSilentSwitches = true;

    Chain() = default;
    Chain (const Chain& o) : nets_ (o.nets_), front_ (o.front_), block_ (o.block_), waiting_ (o.waiting_), ready_ (o.ready_), second_ (o.second_) { front_.follow (nets_[0]); }
    Chain& operator= (const Chain& o)
    {
        nets_ = o.nets_; front_ = o.front_; block_ = o.block_; waiting_ = o.waiting_; ready_ = o.ready_; second_ = o.second_;
        front_.follow (nets_[0]);
        return *this;
    }

    int  numNets() const noexcept { return N; }
    Net& net (int n) noexcept     { return nets_[(size_t) n]; }

protected:
    void settle() noexcept
    {
        for (auto& n : nets_) n.reset();
        block_.reset();
        waiting_ = 0.0; ready_ = nets_[(size_t) N - 1].out (0); second_ = false;
    }
    // Two calls make one step of every net, each fed by the first output of the one before.
    // `run` takes two samples through the nets and leaves the results in them.
    template <class Run>
    double solve (double volts, Run&& run) noexcept
    {
        if (! second_) { waiting_ = volts; second_ = true; return ready_; }
        second_ = false;
        double a = waiting_, b = volts;
        run (a, b);
        ready_ = b;
        return a;
    }
    double solve (double volts) noexcept { return solve (volts, [this] (double& a, double& b) { for (auto& n : nets_) through (n, a, b); }); }
    static void through (Net& n, double& a, double& b) noexcept
    {
        if (n.resolvesPairs()) { n.processPair (&a, &b); a = n.paired (0, 0); b = n.paired (0, 1); }
        else { a = n.process (a); b = n.process (b); }
    }
    void begin() { for (auto& n : nets_) n = Net(); }

    std::array<Net, N> nets_;
    Front front_;
    dsp::OnePole block_;                                     // input capacitor of whatever follows: 10 Hz
    double waiting_ = 0.0, ready_ = 0.0;
    bool second_ = false;
};

inline Knob guitarKnob() { return guitarVolume (guitarRole); }
inline Knob pickupKnob() { return pickup (pickupRole); }
} // namespace mr::fuzz::icon
