// Tape echo whose repeats pass four all-pass stages moved by a lamp that heats up
// faster than it cools down. For the width the right side adds the turned half the other way
// round: a notch on the left is a peak on the right.
#include "TapeVoice.h"

namespace mr::delay
{
namespace
{
// Four stages with one capacitor each, spread over almost three decades, and a
// photocell each around the same lamp. No two cells are alike, and that decides how far
// apart the two notches stand.
class LampStages
{
public:
    static constexpr double kFarads[4] { 15.0e-9, 220.0e-9, 0.47e-9, 4.7e-9 };
    static constexpr double kCell[4] { 1.0, 0.8, 1.2, 1.0 };
    static constexpr double kSeries = 4.7e3, kRest = 0.84, kSwing = 0.30; // ohms, currents of the lamp

    void prepare (double fs) noexcept { fs_ = fs; dt_ = kFilterStep / fs; depth_.prepare (fs / kFilterStep, 30.0); clear(); }
    void clear() noexcept
    {
        phase_ = 0.0; count_ = 0;
        heat_ = std::pow (kRest, 2.0 / 3.0); cell_ = ohms (heat_);
        for (auto& side : state_) side.fill (0.0);
        for (size_t k = 0; k < 4; ++k) { k_[k] = want (k); slope_[k] = 0.0; }
    }
    void set (double hz, double depth, bool now) noexcept { turn_ = hz; depth_.to (depth, now); }
    void next() noexcept
    {
        if (--count_ <= 0) { count_ = kFilterStep; glow(); }
        for (size_t k = 0; k < 4; ++k) k_[k] += slope_[k];
    }
    double process (size_t side, double x, double turned) noexcept // half of the sound itself, half through the stages
    {
        double y = x;
        for (size_t k = 0; k < 4; ++k)
        {
            double& s = state_[side][k];
            const double v = (y - s) * k_[k], low = v + s;
            s = low + v;
            y = 2.0 * low - y;
        }
        return 0.5 * (x + turned * y);
    }

private:
    // Light rises steeply with the temperature of the filament, and the cell's
    // resistance falls with the light.
    static double ohms (double heat) noexcept { return std::min (5.0e6, 10.0e3 * std::pow (heat, -6.0)); }
    double want (size_t k) const noexcept
    {
        const double hz = 1.0 / (2.0 * kPi * kFarads[k] * (kSeries + kCell[k] * cell_));
        // The phase is exact at the corner, or at 5 kHz for corners above: that is where the notches are.
        const double match = std::min (hz, 5000.0), g = std::tan (kPi * match / fs_) * hz / match;
        return g / (1.0 + g);
    }
    void glow() noexcept
    {
        depth_.next();
        phase_ += turn_ * dt_; phase_ -= std::floor (phase_);
        const double current = std::max (0.0, kRest + kSwing * depth_.value() * std::sin (2.0 * kPi * phase_));
        // Heated by the square of the current, cooled by radiation.
        heat_ = std::max (0.12, heat_ + dt_ / 0.12 * heat_ * (current * current - heat_ * heat_ * heat_));
        const double r = ohms (heat_);
        cell_ += (1.0 - std::exp (-dt_ / (r < cell_ ? 0.006 : 0.080))) * (r - cell_); // the cell sees light sooner than dark
        for (size_t k = 0; k < 4; ++k) slope_[k] = (want (k) - k_[k]) / kFilterStep;
    }
    double fs_ = 48000.0, dt_ = 1.0, phase_ = 0.0, turn_ = 1.0, heat_ = 0.9, cell_ = 2.0e4;
    int count_ = 0;
    std::array<double, 4> k_ {}, slope_ {};
    std::array<std::array<double, 4>, 2> state_ {};
    Glide depth_;
};

class TurningTape : public EchoBlock
{
public:
    enum Param { time, feedback, mix, phaserate, phasedepth, note, wow, drive, level, width };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    void setup() override
    {
        const double fs = sampleRate();
        for (auto& t : tape_) t.prepare (fs, 2.6, kTubeTone);
        head_.prepare (fs, 20.0, 0.8, 2.0);
        wow_.prepare (fs, 0.8, { { 1.1, 0.35 }, { 8.6, 0.3 }, { 27.0, 0.15 } });
        flip_.prepare (fs, 15.0); stages_.prepare (fs); fb_.prepare (fs, 15.0); make_.prepare (fs, 15.0); balance_.prepare (fs);
    }
    void clear() noexcept override { for (auto& t : tape_) t.clear(); wow_.clear(); stages_.clear(); gate_.reset(); }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        head_.to (std::round (0.001 * timeMs (time, note) * fs) / fs, now);
        for (auto& t : tape_) t.set (1.0, 5.0 + 20.0 * share (drive), now); // 10 dB at the default: 0 VU at -18 dBFS
        wow_.set (Unsteady::dial (share (wow)), now);
        stages_.set (value (phaserate), share (phasedepth), now);
        fb_.to (share (feedback) / tape_[0].peak(), now);
        balance_.set (share (mix), value (level), now); make_.to (tape_[0].makeUp(), now);
        flip_.to (1.0 - 2.0 * share (width), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        if (gate_.step (l, r, n, false, tailSeconds() * fs)) tape_[1] = tape_[0];
        const bool two = gate_.stereo();
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), step = (1.0 + wow_.next (1.0)) / fs, ahead = head_.next(), make = make_.next();
            balance_.next(); stages_.next();
            double heard[2] {}, w = 0.0;
            const double flip = flip_.next();
            for (size_t c = 0; c < (two ? 2u : 1u); ++c)
            {
                auto& t = tape_[c];
                float& x = c == 0 ? l[i] : r[i];
                t.advance (step, ahead);
                w = t.play (-step * t.lagSamples());
                t.record (x + loopLimit (fb * w));
                // Behind the loop: every repeat turns once, and the notches never dig deeper.
                heard[c] = balance_.wet.value() * make * stages_.process (c, w, c == 0 ? 1.0 : flip);
            }
            if (! two) heard[1] = balance_.wet.value() * make * stages_.process (1, w, flip);
            l[i] = (float) (balance_.dry.value() * l[i] + heard[0]); r[i] = (float) (balance_.dry.value() * r[i] + heard[1]);
        }
    }

    std::array<TapeVoice, 2> tape_;
    Carriage head_;
    Unsteady wow_ { 0x41C64E6Du };
    LampStages stages_;
    Glide fb_, make_, flip_;
    Balance balance_;
    StereoGate gate_;
};
} // namespace

void addTurningTape (Registry& r)
{
    EffectInfo i;
    i.id = "delay.phase"; i.name = "Turning Tape";
    i.reference = "Line 6 Phaze Eko";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The tape voice is fitted to our own solved tube machine. The four capacitors are those of the lamp-driven classic; lamp, cells and sweep are our choice.";
    i.params = {
        timeParam ("time", "Time", 20.0, 2500.0, 420.0), feedbackParam (52.0), mixParam (60.0), hertzParam ("phaserate", "Turn Speed", 0.1, 10.0, 1.1, 0.4, true),
        percentParam ("phasedepth", "Turn Depth", 65.0), noteParam(), percentParam ("wow", "Wow and Flutter", 35.0), percentParam ("drive", "Drive", 25.0), decibelParam ("level", "Level", -24.0, 12.0, 2.5),
        widthParam(),
    };
    addBlock<TurningTape> (r, i);
}
} // namespace mr::delay
