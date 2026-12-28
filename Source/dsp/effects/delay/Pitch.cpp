#include "Pitch.h"

namespace mr::delay
{
// --- Shifter ------------------------------------------------------------------------------
void Shifter::prepare (double fs, double grainMs)
{
    grain_ = (int) (0.001 * grainMs * fs);
    overlap_ = grain_ / 3;
    reach_ = (int) (fs / 75.0);                      // looks one period of 75 Hz around for a landing place
    centre_ = Line::kNearest + 4 + reach_ + 1.5 * grain_;
    line_.prepare (centre_ + 4.0 * grain_ + 2.0 * reach_ + overlap_);
    step_ = 1.0 / overlap_;
    clear();
}
void Shifter::clear() noexcept
{
    line_.clear();
    at_ = { centre_, centre_ };
    fade_ = 1.0;
}
void Shifter::jump() noexcept
{
    // Up: the reader has come close to the pen and goes back; down: the other way round.
    const double from = at_[0];
    const double wanted = 2.0 * centre_ - from;
    const int compare = overlap_, stride = std::max (1, (int) (grain_ / 180));
    // What the old reader will play during the fade, against candidates around the wanted place.
    const auto likeness = [&] (int place) noexcept
    {
        double ab = 0.0, bb = 1.0e-12;
        for (int k = -compare / 2; k < compare / 2; k += stride)
        {
            const double a = line_.at ((int) from + k), b = line_.at (place + k);
            ab += a * b; bb += b * b;
        }
        return ab > 0.0 ? ab * ab / bb : -ab * ab / bb;
    };
    const int least = Line::kNearest + 4 + compare / 2, first = std::max (least, (int) wanted - reach_), last = (int) wanted + reach_;
    int best = std::max (least, (int) wanted);
    double top = likeness (best);
    const int coarse = std::max (1, reach_ / 90);
    for (int p = first; p <= last; p += coarse) if (const double s = likeness (p); s > top * 1.0001) { top = s; best = p; }
    for (int p = std::max (least, best - coarse); p <= best + coarse; ++p) if (const double s = likeness (p); s > top) { top = s; best = p; }
    at_[1] = from;
    at_[0] = best + (from - std::floor (from));      // the same place between two samples
    fade_ = 0.0;
}
double Shifter::process (double x) noexcept
{
    line_.write (x);
    const double drift = 1.0 - speed_;               // change of the delay per sample
    if (drift == 0.0 && fade_ >= 1.0) return line_.read (at_[0]);
    at_[0] += drift; at_[1] += drift;
    if (fade_ >= 1.0 && std::abs (at_[0] - centre_) >= 0.5 * grain_ && (at_[0] - centre_) * drift > 0.0) jump();
    double y = line_.read (std::max (at_[0], (double) Line::kNearest));
    if (fade_ < 1.0)
    {
        fade_ = std::min (1.0, fade_ + step_);
        const double w = fade_ * fade_ * (3.0 - 2.0 * fade_); // equal gain: the two are alike by choice
        y = w * y + (1.0 - w) * line_.read (std::max (at_[1], (double) Line::kNearest));
    }
    return y;
}

// --- Tracker ----------------------------------------------------------------------------------
void Tracker::prepare (double fs)
{
    by_ = std::max (1, (int) std::lround (fs / 12000.0));
    rate_ = fs / by_;
    low_.lowpass (fs, 2600.0, 0.54119610); low2_.lowpass (fs, 2600.0, 1.30656296);
    longest_ = (int) (rate_ / 58.0); shortest_ = (int) (rate_ / 1250.0);
    window_ = (int) (0.040 * rate_) / 8 * 8;
    size_t n = 64; while (n < (size_t) (window_ + longest_ + 4)) n <<= 1;
    ring_.assign (n, 0.0f); frame_.assign ((size_t) (window_ + longest_ + 2), 0.0f); score_.assign ((size_t) longest_ + 2, 0.0);
    clear();
}
void Tracker::clear() noexcept
{
    std::fill (ring_.begin(), ring_.end(), 0.0f); std::fill (frame_.begin(), frame_.end(), 0.0f); std::fill (score_.begin(), score_.end(), 0.0);
    low_.reset(); low2_.reset();
    w_ = 0; count_ = fill_ = 0; pitch_ = clarity_ = still_ = shifted_ = 0.0;
    hop_ = window_ / 8; lag_ = longest_ + 2;         // nothing to do yet
}
// Likeness of the frame with itself `lag` samples earlier. The energy of the shifted
// stretch moves along with the lag.
double Tracker::corr (int lag) noexcept
{
    const float* x = frame_.data(); const float* y = x + lag;
    shifted_ += (double) y[window_ - 1] * y[window_ - 1] - (double) y[-1] * y[-1];
    float a = 0, b = 0, c = 0, d = 0, e = 0, g = 0, h = 0, k = 0;
    for (int i = 0; i + 8 <= window_; i += 8)
    {
        a += x[i] * y[i];         b += x[i + 1] * y[i + 1]; c += x[i + 2] * y[i + 2]; d += x[i + 3] * y[i + 3];
        e += x[i + 4] * y[i + 4]; g += x[i + 5] * y[i + 5]; h += x[i + 6] * y[i + 6]; k += x[i + 7] * y[i + 7];
    }
    return ((double) (a + b + c + d) + (double) (e + g + h + k)) / std::sqrt (std::max (still_ * shifted_, 1.0e-24));
}
void Tracker::process (double x) noexcept
{
    const double y = low2_.process (low_.process (x));
    if (++count_ < by_) return;
    count_ = 0;
    w_ = (w_ + 1) & (ring_.size() - 1);
    ring_[w_] = (float) y;

    if (lag_ <= longest_ + 1)
    {
        // A frame takes one hop to look at: all lags in equal slices.
        const int slice = (longest_ + 2 - shortest_) / std::max (1, hop_ - 4) + 1;
        for (int k = 0; k < slice && lag_ <= longest_ + 1; ++k, ++lag_) score_[(size_t) lag_] = corr (lag_);
        if (lag_ > longest_ + 1) finish();
    }
    if (++fill_ >= hop_)
    {
        fill_ = 0;
        for (size_t i = 0; i < frame_.size(); ++i) frame_[i] = ring_[(w_ - i) & (ring_.size() - 1)];
        lag_ = shortest_ - 1;
        still_ = shifted_ = 0.0;
        for (int i = 0; i < window_; ++i)
        {
            still_ += (double) frame_[(size_t) i] * frame_[(size_t) i];
            const double z = frame_[(size_t) (i + lag_ - 1)]; // one lag before the first; corr() moves on by one
            shifted_ += z * z;
        }
    }
}
void Tracker::finish() noexcept
{
    double top = 0.0;
    for (int k = shortest_; k <= longest_; ++k) top = std::max (top, score_[(size_t) k]);
    clarity_ = top;
    if (still_ / window_ < 1.0e-9 || top < 0.93) { pitch_ = 0.0; return; } // below -90 dBFS or not one note
    // The first peak that comes close to the highest one; later ones are its multiples.
    for (int k = shortest_; k <= longest_; ++k)
    {
        const double a = score_[(size_t) k - 1], b = score_[(size_t) k], c = score_[(size_t) k + 1];
        if (b < 0.95 * top || b < a || b < c) continue;
        const double bend = a - 2.0 * b + c;
        pitch_ = rate_ / (k + (bend < 0.0 ? 0.5 * (a - c) / bend : 0.0));
        return;
    }
}
} // namespace mr::delay
