#include "Tracker.h"

namespace mr::pitch
{
// --- picks -------------------------------------------------------------------------
void PickDetector::prepare (double fs)
{
    length_ = std::max (8, (int) std::lround (0.001 * fs));
    high_.highpass (fs, 2000.0, 0.7071);
    reset();
}

void PickDetector::reset() noexcept
{
    high_.reset(); wide_.fill (0.0); bright_.fill (0.0);
    peakWide_ = peakBright_ = lastWide_ = lastBright_ = strength_ = level_ = before_ = 0.0;
    count_ = at_ = 0; since_ = 1 << 20;
}

double PickDetector::hold (const std::array<double, 64>& ring) const noexcept
{
    double p = 0.0;
    for (int k = kGap; k < kGap + kHold; ++k) p = std::max (p, ring[(size_t) ((at_ - k) & 63)]);
    return p;
}

bool PickDetector::push (double x) noexcept
{
    peakWide_ = std::max (peakWide_, std::abs (x));
    peakBright_ = std::max (peakBright_, std::abs (high_.process (x)));
    if (++count_ < length_) return false;
    count_ = 0;

    // Two neighbouring milliseconds count together: the pick rarely starts at a border.
    const double wide = std::max (peakWide_, lastWide_), bright = std::max (peakBright_, lastBright_);
    lastWide_ = peakWide_; lastBright_ = peakBright_;
    at_ = (at_ + 1) & 63;
    wide_[(size_t) at_] = peakWide_; bright_[(size_t) at_] = peakBright_;
    peakWide_ = peakBright_ = 0.0;

    const double beforeWide = hold (wide_), beforeBright = hold (bright_);
    level_ = std::max (wide, beforeWide);
    if (since_ < 8) { ++since_; strength_ = std::max (strength_, wide); }
    else if (since_ < (1 << 20)) ++since_;

    const bool louder = wide > 2.0 * beforeWide && wide > floor_;
    const bool brighter = bright > 3.0 * beforeBright && bright > 0.5 * floor_ && bright > 0.06 * wide && wide > floor_;
    if (since_ < 25 || ! (louder || brighter)) return false;
    since_ = 0; strength_ = wide; before_ = beforeWide;
    return true;
}

// --- pitch ---------------------------------------------------------------------------
void Tracker::prepare (double sampleRate)
{
    fs_ = sampleRate;
    divide_ = std::max (1, (int) std::lround (fs_ / 12000.0));
    hop_ = std::max (32, (int) std::lround (fs_ * 128.0 / 48000.0));
    longest_ = (int) std::ceil (fs_ / 29.0) + 2;
    raw_.prepare (8 * longest_);
    smooth_.prepare (8 * longest_);
    slow_.prepare (8 * longest_ / divide_);
    picks_.prepare (fs_);
    const int lags = longest_ / divide_ + 8;
    energy_.assign ((size_t) (3 * lags + 256), 0.0f);
    match_.assign ((size_t) lags + 8, 0.0f);
    shortWindow_ = std::max (16, (int) (0.005 * fs_ / divide_));
    setRange (NoteRange::guitar());
    reset();
}

void Tracker::setRange (const NoteRange& r) noexcept
{
    const double rate = fs_ / divide_;
    minLag_ = std::max (3, (int) std::floor (rate / r.high) - 1);
    maxLag_ = std::min ((int) match_.size() - 4, (int) std::ceil (rate / r.low) + 1);
    rumble_.highpass (fs_, 20.0, 0.7071);
    low1_.lowpass (fs_, r.cutoff, 0.5412);
    low2_.lowpass (fs_, r.cutoff, 1.3066);
}

void Tracker::reset() noexcept
{
    raw_.reset(); smooth_.reset(); slow_.reset(); picks_.reset();
    rumble_.reset(); low1_.reset(); low2_.reset();
    divideCount_ = hopCount_ = agreed_ = waiting_ = 0;
    age_ = 1 << 24;
    period_ = 0.01 * fs_; clarity_ = 0.0;
    picked_ = fresh_ = locked_ = false;
}

void Tracker::push (double x) noexcept
{
    const double low = low2_.process (low1_.process (rumble_.process (x)));
    raw_.push ((float) x);
    smooth_.push ((float) low);
    if (age_ < (1 << 24)) ++age_;
    fresh_ = false;

    picked_ = picks_.push (x);
    if (picked_)
    {
        // The pick began about one and a half milliseconds ago.
        age_ = (int) (0.0015 * fs_);
        locked_ = false; agreed_ = 0; waiting_ = 0;
        hopCount_ = 0;
    }
    if (++divideCount_ >= divide_) { divideCount_ = 0; slow_.push ((float) low); }
    if (++hopCount_ >= hop_) { hopCount_ = 0; analyse(); }
}

// Correlation of the newest `window` samples with those `lag` earlier.
double Tracker::refine (double lag, int radius, int window, double& quality) const noexcept
{
    const float* now = smooth_.newest() - window + 1;
    const int centre = (int) std::lround (lag);
    double at[17];
    radius = std::min (radius, 7);
    const double own = dot (now, now, window) + 1.0e-12;
    int best = 0;
    for (int k = 0; k <= 2 * radius; ++k)
    {
        const float* then = now - (centre - radius + k);
        at[k] = 2.0 * dot (now, then, window) / (own + dot (then, then, window));
        if (at[k] > at[best]) best = k;
    }
    best = std::clamp (best, 1, 2 * radius - 1);
    const double a = at[best - 1], b = at[best], c = at[best + 1], bend = a - 2.0 * b + c;
    const double shift = bend < 0.0 ? std::clamp (0.5 * (a - c) / bend, -1.0, 1.0) : 0.0;
    quality = b - 0.25 * (a - c) * shift;
    return centre - radius + best + shift;
}

void Tracker::analyse() noexcept
{
    const auto lost = [this] { agreed_ = 0; waiting_ = 0; locked_ = false; clarity_ = 0.0; };
    if (picks_.level() < 1.0e-4) { lost(); return; }

    // How far back this note reaches, in samples of the slow copy.
    const float* x = slow_.newest();
    const int known = std::min (age_ / divide_, 1 << 20);
    int last = maxLag_;
    if (known < 2 * maxLag_) last = std::min (last, std::max (known / 2, known - shortWindow_));
    if (last <= minLag_ + 1) return;

    const int reach = 2 * std::max (last, shortWindow_) + last + 2;
    double running = 0.0;
    energy_[0] = 0.0f;
    for (int k = 0; k < reach && k + 1 < (int) energy_.size() && k < slow_.size(); ++k) { running += (double) x[-k] * x[-k]; energy_[(size_t) k + 1] = (float) running; }
    for (int lag = 1; lag <= last + 1; ++lag)
    {
        const int window = std::max (lag, shortWindow_);
        const float* now = x - window + 1;
        const float power = energy_[(size_t) window] + energy_[(size_t) (window + lag)] - energy_[(size_t) lag];
        match_[(size_t) lag] = 2.0f * dot (now, now - lag, window) / (power + 1.0e-9f);
    }

    // Leave the peak at lag zero, then collect the others.
    int i = 1;
    while (i <= last && match_[(size_t) i] > 0.0f) ++i;
    struct Peak { double lag, height; } peaks[48];
    int count = 0;
    double best = 0.0;
    for (i = std::max (i, 2); i <= last && count < 48; ++i)
    {
        const double a = match_[(size_t) i - 1], b = match_[(size_t) i], c = match_[(size_t) i + 1];
        if (b <= 0.0 || b < a || b < c) continue;
        const double bend = a - 2.0 * b + c, shift = bend < 0.0 ? 0.5 * (a - c) / bend : 0.0;
        const double height = b - 0.25 * (a - c) * shift;
        if (i + 0.5 < minLag_) continue;
        peaks[count++] = { i + shift, height };
        best = std::max (best, height);
    }
    if (count == 0 || best < (locked_ ? 0.55 : 0.80)) { if (locked_ && best > 0.3 && ++waiting_ < 4) return; lost(); return; }
    const Peak* pick = &peaks[count - 1];
    for (int k = 0; k < count; ++k) if (peaks[k].height >= 0.93 * best) { pick = &peaks[k]; break; }

    // The same at the full rate, first over one period, then over as many as fit in 12 ms.
    double quality = 0.0;
    const double rough = pick->lag * divide_;
    const int window = std::clamp ((int) rough, (int) (0.005 * fs_), longest_);
    double period = refine (rough, std::min (divide_ + 1, 7), window, quality);
    const int periods = (int) std::min (0.012 * fs_, (double) (age_ - window)) / std::max (1, (int) period);
    for (int m = 2, now = 2; m <= 3 && periods >= 2; ++m)
    {
        now = m == 2 ? std::min (periods, 4) : periods;
        double q = 0.0;
        const double lag = refine (period * now, 3, window, q);
        if (q < 0.8 || std::abs (lag / now - period) > 0.02 * period + 0.3) break;
        period = lag / now;
        if (now == periods) break;
    }
    if (quality < 0.5) { lost(); return; }

    const double change = std::abs (period / period_ - 1.0);
    if (locked_ && change > 0.06)
    {
        // A jump without a pick: believe it when it stays. An octave has to stay longer.
        const double octaves = std::abs (std::log2 (period / period_));
        const bool octave = std::abs (octaves - std::round (octaves)) < 0.03;
        waiting_ = std::abs (period / std::max (waitingPeriod_, 1.0) - 1.0) < 0.03 ? waiting_ + 1 : 1;
        waitingPeriod_ = period;
        if (waiting_ < (octave ? 5 : 2)) return;
        agreed_ = 1;
    }
    waiting_ = 0;
    const bool agrees = agreed_ > 0 && change <= 0.06;
    agreed_ = agrees ? agreed_ + 1 : 1;
    if (! locked_ && agreed_ < 2 && quality < 0.9) { period_ = period; return; }
    period_ = period;
    clarity_ = quality;
    locked_ = fresh_ = true;
}

double Tracker::step (double delay, double guess, double radius, double& quality) const noexcept
{
    const int near = (int) delay, room = smooth_.size() - 8;
    const int window = std::clamp ((int) std::abs (guess), (int) (0.005 * fs_), (int) (0.02 * fs_));
    const int centre = (int) std::lround (guess), r = std::clamp ((int) std::ceil (radius), 1, 24);
    const int ahead = std::max (0, std::min ({ near, window / 2, near + centre - r }));
    const float* here = smooth_.newest() - near + ahead - window + 1;
    quality = 0.0;
    const double own = dot (here, here, window) + 1.0e-12;
    double at[51];
    int best = -1;
    for (int k = 0; k <= 2 * r; ++k)
    {
        const int lag = centre - r + k;                         // > 0: further back
        at[k] = -1.0;
        if (near - ahead + lag < 0 || near - ahead + window + lag > room) continue;
        const float* there = here - lag;
        at[k] = dot (here, there, window) / std::sqrt (own * (dot (there, there, window) + 1.0e-12));
        if (best < 0 || at[k] > at[best]) best = k;
    }
    if (best < 0) return guess;
    double shift = 0.0;
    quality = at[best];
    if (best > 0 && best < 2 * r && at[best - 1] > -1.0 && at[best + 1] > -1.0)
    {
        const double a = at[best - 1], b = at[best], c = at[best + 1], bend = a - 2.0 * b + c;
        if (bend < 0.0) { shift = std::clamp (0.5 * (a - c) / bend, -1.0, 1.0); quality = b - 0.25 * (a - c) * shift; }
    }
    return centre - r + best + shift;
}

double Tracker::search (double delay, double from, double to, double& quality) const noexcept
{
    const int first = (int) std::ceil (from / divide_), last = (int) std::floor (to / divide_);
    const int near = (int) (delay / divide_), window = std::max (32, (int) (0.010 * fs_ / divide_));
    double best = -2.0;
    int found = first;
    for (int lag = first; lag <= last; ++lag)
    {
        const int ahead = std::max (0, std::min ({ near, window / 2, near + lag }));
        const float* here = slow_.newest() - near + ahead - window + 1;
        if (near - ahead + lag < 0 || near - ahead + window + lag >= slow_.size()) continue;
        const float* there = here - lag;
        const double c = dot (here, there, window) / std::sqrt ((double) dot (here, here, window) * dot (there, there, window) + 1.0e-12);
        if (c > best) { best = c; found = lag; }
    }
    return step (delay, (double) found * divide_, divide_, quality);
}
} // namespace mr::pitch
