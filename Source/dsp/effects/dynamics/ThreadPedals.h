#pragma once
// Two later sustainers round a transconductance amplifier, each with a knob for the way back.
//
// They come from the same ancestor as OtaPedal.h and share its law: two transistors empty a capacitor
// with each peak, the supply fills it again, and its voltage is the amplifier's gain. What differs:
//
// BufferedModel   a chip with a buffer of its own, so nothing loads the amplifier and the treble is taken back behind
//                 it; the pad in front is shallower in the bass; Attack fills the capacitor within 0.1 to 1.6 s, the faster the
//                 further it is turned: the pick finds the gain open again; Sustain reaches 31 dB down.
// TrimmedModel    Clip puts up to 152k in front of the amplifier with 2.2 nF across: less goes in, and what is
//                 left out is bass; Attack works the other way round, up to the ancestor's 1.6 s.
//
// Volts from the bias rail; the memory counts from ground.

#include "Kernel.h"
#include "../../core/Dsp.h"

namespace mr::dynamics
{
// Peaks in, bias current out: two transistors, 10 uF, the way back, the follower and the gain knob's track.
class SustainMemory
{
public:
    static constexpr double kFarads = 10.0e-6;
    void prepare (double rate, double supply) noexcept
    {
        half_ = rate > 150000.0; const double slow = half_ ? 0.5 * rate : rate; supply_ = supply;
        fromEmitter_.prepare (slow, 0.85e3, 10.0e-9, 1.0e6, Junction {}); fromCollector_.prepare (slow, 10.0e3, 10.0e-9, 1.0e6, Junction {});
        step_ = 1.0 / (slow * kFarads); reset();
    }
    void setTrack (double ohms) noexcept    { track_ = ohms + 1.0; quiet_ = current (supply_, std::log (2.0e-5)); }
    void setRecharge (double ohms) noexcept { recharge_ = ohms; }
    void reset() noexcept { fromEmitter_.rest (0.0); fromCollector_.rest (0.0); memory_ = supply_ - 0.05; log_ = std::log (2.0e-5); amps_ = current (memory_, log_); quiet_ = amps_; odd_ = false; }
    // Emitter and collector of the splitter, volts from their rest. The transistors take only the peaks beyond a junction.
    void tick (double emitter, double collector) noexcept
    {
        odd_ = ! odd_;
        if (! odd_ && half_) return;
        const double pull = std::min (fromEmitter_.tick (emitter, count_) + fromCollector_.tick (collector, count_), std::max (memory_ - 0.05, 0.0) / kSwitch);
        memory_ = std::max (memory_ + step_ * ((supply_ - memory_) / recharge_ - pull - amps_ / 201.0), 0.05);
        amps_ = current (memory_, log_);
    }
    double amps() const noexcept       { return amps_; }
    double volts() const noexcept      { return memory_; }
    double reduction() const noexcept  { return std::max (0.0, 8.685889638 * std::log (quiet_ / std::max (amps_, 1.0e-12))); }
    long long failures() const noexcept { return count_.failures; }
private:
    static constexpr double kSwitch = 60.0;         // what a transistor and the capacitor's own resistance leave
    // Through the track and two junctions, solved for the logarithm of the current.
    double current (double volts, double& y) const noexcept
    {
        for (int n = 0; n < 20; ++n)
        {
            const double i = fastExp (y), dy = std::clamp (-(i * track_ + 2.0 * kVt * y - volts - kJunctions) / (i * track_ + 2.0 * kVt), -2.0, 2.0);
            y += dy; if (std::abs (dy) < 1.0e-4) break;
        }
        return fastExp (y);
    }
    double current (double volts, double&& y) const noexcept { return current (volts, y); }
    static constexpr double kJunctions = kVt * (-32.236191301916641 - 36.0084); // ln (1e-14) and ln (2.3e-16): the follower and the amplifier's mirror
    PulseHalf fromEmitter_, fromCollector_;
    SolverCount count_;
    double supply_ = 9.0, step_ = 0.0, track_ = 277.0e3, recharge_ = 150.0e3, memory_ = 9.0, amps_ = 2.0e-5, quiet_ = 2.0e-5, log_ = -10.0;
    bool half_ = true, odd_ = false;
};

// A transistor with equal resistors up and down: follows until it runs out of current below or of room above.
inline double splitter (double v, double up, double down) noexcept
{
    const double most = v > 0.0 ? up : down, a = std::abs (v), over = a - (most - 0.35);
    if (over <= 0.0) return v;
    return std::copysign (over < 0.7 ? a - over * over / 1.4 : most, v);
}

class BufferedModel
{
public:
    static constexpr double kSupply = 8.9;
    void prepare (double rate) noexcept
    {
        in_.set (rate, 7.2);                                                        // 22 nF into 1M
        Net<3, 1, 2, 1, 1> n;                                                       // 2.2k, then 15k beside 10 nF, 1 uF to ground
        n.source (1, 0); n.r (1, 2, 2.2e3); n.r (2, 3, 15.0e3); n.c (2, 3, 10.0e-9); n.c (3, 0, 1.0e-6); n.out (0, 1, 2);
        n.reduce (rate, pad_);
        dull_.set (rate, 1.0 / (6.283185307179586 * 15.0e3 * 10.0e-9)); out_.set (rate, 1.0 / (6.283185307179586 * 60.0e3 * 47.0e-9));
        memory_.prepare (rate, kSupply); reset();
    }
    void setSustain (double p) noexcept { memory_.setTrack (27.0e3 + 1.0e6 * slope (1.0 - p)); }
    void setAttack (double p) noexcept  { memory_.setRecharge (10.0e3 + 150.0e3 * slope (1.0 - p)); }
    void setLevel (double share) noexcept { level_ = share * 50.0 / 60.0; }
    void reset() noexcept { const double zero[1] { 0.0 }; in_.reset(); pad_.settle (zero); dull_.reset(); out_.reset(); memory_.reset(); }
    double tick (double volts) noexcept
    {
        const double u[1] { 0.94 * in_.high (volts) }, d = pad_.out (0, u); pad_.advance (u);
        const double e = fastExp (std::clamp (d / kVt, -60.0, 60.0)), amp = 150.0e3 * memory_.amps() * (e - 1.0) / (e + 1.0);
        const double v = splitter (dull_.low (splitter (amp, 5.0, 2.8)), 2.0, 2.3);  // the chip's buffer, then the transistor behind the 15k
        memory_.tick (v, -v);
        return level_ * out_.high (v);
    }
    double reduction() const noexcept { return memory_.reduction(); }
    const SustainMemory& memory() const noexcept { return memory_; }
    // An audio track read from its far end: 15 % in the middle.
    static double slope (double t) noexcept { t = std::clamp (t, 0.0, 1.0); return t < 0.5 ? 0.3 * t : 0.15 + 1.7 * (t - 0.5); }
private:
    dsp::OnePole in_, dull_, out_;
    Net<3, 1, 2, 1, 1>::Model pad_ {};
    SustainMemory memory_;
    double level_ = 0.5;
};

class TrimmedModel
{
public:
    static constexpr double kSupply = 8.7;
    void prepare (double rate) noexcept
    {
        rate_ = rate; in_.set (rate, 1.0 / (6.283185307179586 * 0.96e6 * 10.0e-9));  // 10 nF into 470k twice
        load_.set (rate, 1.0 / (6.283185307179586 * kLoad * 1.0e-9)); out_.set (rate, 1.0 / (6.283185307179586 * 60.0e3 * 47.0e-9));
        build (true); memory_.prepare (rate, kSupply); reset();
    }
    void setSustain (double p) noexcept { memory_.setTrack (27.0e3 + 500.0e3 * BufferedModel::slope (1.0 - p)); }
    void setAttack (double p) noexcept  { const double pot = 250.0e3 * (1.0 - BufferedModel::slope (1.0 - p)) + 1.0; memory_.setRecharge (10.0e3 + pot * 390.0e3 / (pot + 390.0e3)); }
    void setClip (double p) noexcept    { const double pot = 250.0e3 * p + 1.0; clip_ = pot * 390.0e3 / (pot + 390.0e3); build (false); }
    void setLevel (double p) noexcept   { level_ = p * 50.0 / 60.0; }
    void reset() noexcept { const double zero[1] { 0.0 }; in_.reset(); pad_.settle (zero); load_.reset(); out_.reset(); memory_.reset(); }
    double tick (double volts) noexcept
    {
        const double u[1] { 0.985 * in_.high (volts) }, d = pad_.out (0, u); pad_.advance (u);
        const double e = fastExp (std::clamp (d / kVt, -60.0, 60.0)), v = splitter (load_.low (kLoad * memory_.amps() * (e - 1.0) / (e + 1.0)), 2.1, 2.35);
        memory_.tick (v, -v);
        return level_ * out_.high (v);
    }
    double reduction() const noexcept { return memory_.reduction(); }
    const SustainMemory& memory() const noexcept { return memory_; }
private:
    static constexpr double kLoad = 1.0 / (1.0 / 150.0e3 + 1.0 / 2.0e6);             // the splitter's base beside 150k
    void build (bool rest) noexcept
    {
        Net<6, 1, 4, 1, 1> n;                       // 1 in, 2 behind 1 uF, 3 inverting input, 4 between the 1k, 5 other input, 6 above the last 1 uF
        n.source (1, 0); n.c (1, 2, 1.0e-6); n.r (2, 3, clip_ + 1.0); n.c (2, 3, 2.2e-9); n.r (3, 0, 1.0e6);
        n.r (3, 4, 1.0e3); n.r (4, 0, 220.0e3); n.r (4, 5, 1.0e3); n.r (5, 0, 1.0e6); n.r (5, 6, 15.0e3); n.c (5, 6, 10.0e-9); n.c (6, 0, 1.0e-6); n.out (0, 3, 5);
        if (rest) n.reduce (rate_, pad_); else n.reduceMoving (rate_, pad_);
    }
    dsp::OnePole in_, load_, out_;
    Net<6, 1, 4, 1, 1>::Model pad_ {};
    SustainMemory memory_;
    double rate_ = 192000.0, clip_ = 40.0e3, level_ = 0.5;
};
} // namespace mr::dynamics
