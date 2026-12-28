#pragma once
// Harmony voice for single notes that keeps the character of what it moves.
//
// The other shifter of the family reads the string faster or slower and with it moves
// everything: the note, the body, the pick. This one cuts the string into grains of two
// periods, each around the same place of the wave, and lays them out again at the period
// of the new note. The rate of the grains is the new pitch; what is inside a grain, the
// colour, moves only a part of the way. While no period is known, right after a pick and
// in chords, a splicing voice stands in, so the attack is never waited for.

#include "MonoShifter.h"

namespace mr::pitch
{
class GrainVoice
{
public:
    void prepare (double sampleRate)
    {
        fs_ = sampleRate; kernels_ = &ReadKernels::shared();
        rough_.prepare (fs_); rough_.setSearch (7.0, 30.0);
        step_ = 1.0 / (0.007 * fs_);
        setSpeed (1.0); reset();
    }
    void reset() noexcept
    {
        for (auto& g : grains_) g.on = false;
        rough_.reset(); share_ = 1.0; running_ = anchored_ = false; wait_ = mark_ = 0.0;
    }
    void setSpeed (double ratio) noexcept
    {
        ratio_ = std::clamp (ratio, 0.2, 5.0);
        rough_.setSpeed (ratio_);
        // How far the colour stays behind the pitch: 60 % of the way for small steps, for large
        // ones no more than leaves a partial next to each new one.
        const double octaves = std::log2 (ratio_), behind = std::clamp (0.6 * octaves, -0.42, 0.42), off = 2.0 * std::abs (std::exp2 (behind) - 1.0);
        inside_ = std::exp2 (octaves - behind);
        // A partial that lies `off` steps from the middle of the window's spectrum comes out smaller.
        const double lost = off < 1.0e-3 ? 1.0 : std::sin (kPi * off) / (kPi * off * (1.0 - off * off));
        gain_ = inside_ / ratio_ / std::sqrt (std::max (0.3, std::abs (lost)));
        kernel_ = &kernels_->forSpeed (inside_);
    }
    int baseDelay() const noexcept { return rough_.baseDelay(); }

    // Call after Tracker::push() of the same sample.
    double next (const Tracker& t) noexcept
    {
        const bool known = t.locked() && t.clarity() > 0.6;
        const double before = share_;
        share_ = std::clamp (share_ + (known ? -step_ : step_), 0.0, 1.0);
        if (share_ >= 1.0)
        {
            if (running_) { running_ = false; for (auto& g : grains_) g.on = false; }
            return rough_.next (t);
        }
        if (! running_) { running_ = true; anchored_ = false; wait_ = 0.0; }
        if (known && t.picked()) anchored_ = false;
        const double period = t.period();
        wait_ -= 1.0; mark_ += 1.0;
        for (int guard = 0; wait_ <= 0.0 && guard < 4; ++guard) { launch (t, period, -wait_); wait_ += std::max (8.0, period / ratio_); }

        const float* newest = t.raw().newest();
        const double nearest = kernel_->taps / 2, farthest = t.raw().size() - 200.0;
        double y = 0.0;
        for (auto& g : grains_)
        {
            if (! g.on) continue;
            const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * g.at / g.length);
            y += g.gain * w * ReadKernels::read (*g.kernel, newest, std::clamp (g.delay, std::max (nearest, g.kernel->taps / 2.0), farthest));
            g.delay += 1.0 - g.inside;
            if ((g.at += 1.0) >= g.length) g.on = false;
        }
        if (share_ <= 0.0) return y;
        if (before <= 0.0) rough_.reset();
        const double a = smoothStep (share_);
        return a * rough_.next (t) + (1.0 - a) * y;
    }

private:
    struct Grain { double delay = 0.0, at = 0.0, length = 1.0, gain = 0.0, inside = 1.0; const ReadKernels::Kernel* kernel = nullptr; bool on = false; };

    void launch (const Tracker& t, double period, double late) noexcept
    {
        Grain* free = nullptr;
        for (auto& g : grains_) if (! g.on) { free = &g; break; }
        if (free == nullptr) return;
        // Where the grain may begin: late enough behind the present that a grain that is read
        // faster does not catch up with it.
        const double length = 2.0 * period / inside_, room = kernel_->taps / 2 + 6.0 + 2.0 * period * std::max (0.0, 1.0 - 1.0 / inside_);
        double at;
        if (! anchored_)
        {
            // Around the highest point of the wave: there most partials meet.
            const float* x = t.smooth().newest();
            int best = 1; float top = -1.0f;
            for (int i = 1; i <= (int) period + 1; ++i) if (std::abs (x[-i]) > top) { top = std::abs (x[-i]); best = i; }
            at = best + period * std::max (0.0, std::ceil ((room - best) / period));
            anchored_ = true;
        }
        else
        {
            const double periods = std::floor ((mark_ - room) / period);
            at = mark_;
            if (periods != 0.0 && std::abs (periods) < 60.0)
            {
                double quality = 0.0;
                at += t.step (mark_, -periods * period, 2.0 + 0.004 * std::abs (periods) * period, quality);
                if (quality < 0.4) anchored_ = false;
            }
        }
        mark_ = at;
        *free = { at + late * (1.0 - inside_), late, length, gain_, inside_, kernel_, true };
    }

    const ReadKernels* kernels_ = nullptr;
    const ReadKernels::Kernel* kernel_ = nullptr;
    MonoVoice rough_;
    std::array<Grain, 10> grains_;
    double fs_ = 48000.0, ratio_ = 1.0, inside_ = 1.0, gain_ = 1.0, share_ = 1.0, step_ = 0.003;
    double wait_ = 0.0, mark_ = 0.0;                     // samples to the next grain; how far back the last one began
    bool running_ = false, anchored_ = false;
};
} // namespace mr::pitch
