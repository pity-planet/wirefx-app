#include "MonoShifter.h"

namespace mr::pitch
{
namespace
{
double bessel0 (double x) noexcept
{
    double term = 1.0, total = 1.0;
    for (int k = 1; k < 40; ++k) { term *= (0.5 * x / k) * (0.5 * x / k); total += term; }
    return total;
}
} // namespace

ReadKernels::ReadKernels()
{
    constexpr double beta = 7.0; // side lobes near -70 dB
    for (int i = 0; i <= 16; ++i)
    {
        const double speed = std::exp2 (0.25 * i);
        Kernel k;
        k.taps = i == 0 ? 16 : roundUp ((int) std::ceil ((speed <= 4.01 ? 32.0 : 16.0) * speed));
        // Width of the slope of this window, as a share of the sample rate. The far
        // end of the slope is put at the frequency that would begin to fold.
        const double slope = (70.0 - 8.0) / (14.36 * k.taps);
        const double cutoff = i == 0 ? 0.5 : std::max (0.5 / speed - 0.5 * slope, 0.25 / speed);
        k.data.assign ((size_t) (k.taps * (kPhases + 1)), 0.0f);
        for (int p = 0; p <= kPhases; ++p)
        {
            double total = 0.0;
            std::vector<double> row ((size_t) k.taps);
            for (int n = 0; n < k.taps; ++n)
            {
                const double x = n - (k.taps / 2 - 1) - (double) p / kPhases, u = x / (0.5 * k.taps);
                const double window = std::abs (u) < 1.0 ? bessel0 (beta * std::sqrt (1.0 - u * u)) / bessel0 (beta) : 0.0;
                const double a = 2.0 * kPi * cutoff * x;
                row[(size_t) n] = window * (std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a);
                total += row[(size_t) n];
            }
            for (int n = 0; n < k.taps; ++n) k.data[(size_t) (p * k.taps + n)] = (float) (row[(size_t) n] / total);
        }
        kernels_.push_back (std::move (k));
    }
}

const ReadKernels& ReadKernels::shared()
{
    static const ReadKernels kernels;
    return kernels;
}

void MonoVoice::prepare (double sampleRate)
{
    fs_ = sampleRate;
    kernels_ = &ReadKernels::shared();
    base_ = (int) std::lround (0.005 * fs_);
    setSearch (5.0, 25.0);
    setLoose (false, 6.0);
    reset();
}

void MonoVoice::reset() noexcept
{
    active_ = old_ = base_;
    fade_ = wait_ = 0; fadeLength_ = 1; match_ = 1.0; held_ = -1;
}

void MonoVoice::start (double delay, int length, double quality) noexcept
{
    old_ = active_; active_ = delay;
    fadeLength_ = std::max (length, 2); fade_ = fadeLength_;
    match_ = std::clamp (quality, 0.0, 1.0);
}

void MonoVoice::splice (const Tracker& t) noexcept
{
    const double drift = speed_ - 1.0;                       // > 0: the position catches up with the present
    const auto& kernel = kernels_->forSpeed (speed_);
    const double floor = kernel.taps / 2 + 2;
    const int shortest = (int) (0.001 * fs_);                // one millisecond of change-over
    const double home = std::max ((double) base_, floor + shortest * std::max (drift, 0.0));
    const double period = t.period();
    const bool locked = t.locked() && ! loose_;
    double quality = 1.0;

    if (held_ >= 0)
    {
        if (active_ > held_ + floor + 1.0) return;
        const double back = heldPeriod_ * std::ceil (0.003 * fs_ / heldPeriod_);
        const double jump = t.step (active_ + back, back, 2.0, quality);     // the period, seen where only the old note is
        start (active_ + jump, (int) std::min (0.5 * back, 0.002 * fs_), quality);
        return;
    }

    if (std::abs (drift) < 1.0e-9)
    {
        // Back at unison: return to the base delay as soon as the two places agree.
        if (std::abs (active_ - home) < 1.0e-6 || --wait_ > 0) return;
        wait_ = (int) (0.01 * fs_);
        if (t.picks().level() < 1.0e-4) { start (home, shortest, 1.0); return; }
        if (! t.locked()) return;
        const double periods = std::round ((home - active_) / period);
        const double there = active_ + t.step (active_, periods * period, 0.003 * std::abs (periods * period) + 1.0, quality);
        if (std::abs (there - home) < 0.02 * period) start (home, (int) (0.005 * fs_), quality);
        else if (std::abs (periods) >= 1.0 && quality > 0.5 && there >= home) start (there, (int) (0.005 * fs_), quality);
        return;
    }

    const double least = std::max (0.004 * fs_, 1.6 * std::abs (drift) * shortest + 16.0);
    if (drift > 0.0)
    {
        // Right after a pick there is nothing older than the pick worth repeating:
        // use up the room below the base delay first.
        const bool early = ! locked && t.age() < (int) (0.04 * fs_);
        const double limit = early ? floor + shortest * drift + 1.0 : home;
        if (active_ > limit) return;
        double jump;
        if (locked)
        {
            const double periods = std::ceil (least / period);
            jump = t.step (active_, periods * period, 2.0 + 0.004 * periods * period, quality);
        }
        else
        {
            double from = from_, to = to_;
            const double heard = t.age() - active_;           // how much of this note has been read
            if (early && heard > 0.002 * fs_) { to = std::min (to, heard); from = std::min (0.002 * fs_, 0.5 * to); }
            jump = t.search (active_, std::max (from, 1.2 * drift * shortest), std::max (to, 1.5 * drift * shortest + 48.0), quality);
        }
        const int room = (int) ((active_ - floor) / drift);
        start (active_ + jump, std::clamp (room, 2, (int) longestFade_), quality);
        return;
    }

    // Falling behind: move forward again when the way back to the base is a whole period.
    double jump;
    if (locked)
    {
        const double periods = std::ceil (least / period);
        if (active_ < home + periods * period) return;
        // After a long time without a lock more than one step may be due.
        const double due = std::floor ((active_ - home) / period + 1.0e-9);
        jump = -t.step (active_, -due * period, 2.0 + 0.004 * due * period, quality);
    }
    else
    {
        if (active_ < home + 0.6 * (from_ + to_)) return;
        jump = -t.search (active_, -(active_ - home), -std::min (from_, 0.5 * (active_ - home)), quality);
    }
    start (active_ - jump, (int) std::clamp (loose_ ? longestFade_ : period, 0.002 * fs_, longestFade_), quality);
}

double MonoVoice::next (const Tracker& t) noexcept
{
    const double drift = 1.0 - speed_;
    active_ += drift;
    if (fade_ > 0) old_ += drift;

    if (held_ >= 0) ++held_;
    if (t.picked() && active_ > base_ + 1.0 && held_ < 0) { fade_ = 0; start (base_, (int) (0.001 * fs_), 0.0); }
    if (fade_ == 0) splice (t);

    const auto& kernel = kernels_->forSpeed (speed_);
    const float* x = t.raw().newest();
    const double nearest = kernel.taps / 2, farthest = t.raw().size() - kernel.taps - 2;
    const double y = ReadKernels::read (kernel, x, std::clamp (active_, nearest, farthest));
    if (fade_ == 0) return y;

    const double in = 0.5 - 0.5 * std::cos (kPi * (double) (fadeLength_ - fade_ + 1) / (fadeLength_ + 1)), out = 1.0 - in;
    const double before = ReadKernels::read (kernel, x, std::clamp (old_, nearest, farthest));
    --fade_;
    // Places that agree add up as they are; places that do not are kept at equal power.
    return (in * y + out * before) / std::sqrt (in * in + out * out + 2.0 * in * out * match_);
}
} // namespace mr::pitch
