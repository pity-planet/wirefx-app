#include "PolyShifter.h"

namespace mr::pitch
{
namespace
{
double wrapped (double a) noexcept { return a - 2.0 * kPi * std::round (a / (2.0 * kPi)); }
} // namespace

void PolyShifter::prepare (double sampleRate, bool stereo)
{
    fs_ = sampleRate;
    scale_ = fs_ > 120000.0 ? 4 : (fs_ > 60000.0 ? 2 : 1);
    most_ = stereo ? 2 : 1; channels_ = 1;
    constexpr int longest[kModes] { 2048, 4096, 6144, 8192 };
    const int most = 8192 * scale_;

    for (int b = 0; b < kBands; ++b)
    {
        Band& band = bands_[(size_t) b];
        for (int m = 0; m < kModes; ++m)
        {
            Shape& s = band.shapes[m];
            // The medium window is not much shorter than the long one: up to 1.4 kHz the
            // partials of a full chord still lie only a few hertz apart.
            constexpr int medium[kModes] { 1536, 3072, 4096, 6144 };
            s.window = (b == 0 ? longest[m] : (b == 1 ? medium[m] : longest[m] / 4)) * scale_;
            // The treble may play a longer part of its window: fewer frames, same time.
            s.frame = b == kBands - 1 ? s.window / 2 : s.window / 4;
            s.fft = 16; while (s.fft < std::max (s.window, 4 * s.frame)) s.fft *= 2;
            s.hop = s.frame / 4;
            s.wait = (longest[m] * scale_ / 4 - s.frame) / 2;
            s.transform.prepare (s.fft);
            s.in.assign ((size_t) s.window, 0.0f);
            s.out.assign ((size_t) s.frame, 0.0f);
            const int rise = s.window - s.frame / 2;
            for (int i = 0; i < s.window; ++i)
            {
                const int j = i - (s.window - s.frame);
                const double hann = j >= 0 ? std::pow (std::sin (kPi * (j + 0.5) / s.frame), 2.0) : 0.0;
                const double up = std::pow (std::sin (0.5 * kPi * (i + 0.5) / rise), 2.0);
                s.in[(size_t) i] = (float) (i < rise ? up : std::sqrt (hann));
                if (j >= 0) s.out[(size_t) j] = (float) (0.5 * (i < rise ? hann / up : std::sqrt (hann)));
            }
        }
        const size_t bins = (size_t) most / 2 + 1;
        for (int c = 0; c < most_; ++c) for (auto* v : { &band.re[c], &band.im[c], &band.lastRe[c], &band.lastIm[c] }) v->assign (bins, 0.0f);
        for (auto* v : { &band.power, &band.before }) v->assign (bins, 0.0f);
        for (auto* v : { &band.turn, &band.nextTurn }) v->assign (bins, 0.0);
    }
    setBass (false);

    for (int c = 0; c < most_; ++c)
    {
        history_[c].prepare (most + 64);
        yr_[c].assign ((size_t) most / 2 + 1, 0.0f); yi_[c].assign ((size_t) most / 2 + 1, 0.0f);
        sum_[c].assign ((size_t) most, 0.0f);
    }
    time_.assign ((size_t) most, 0.0f);
    peaks_.assign ((size_t) most / 4 + 2, {});
    picks_.prepare (fs_);
    fade_ = 1.0 / (0.008 * fs_);
    reset();
}

void PolyShifter::reset() noexcept
{
    mode_ = wanted_; latency_ = latency();
    for (auto& band : bands_)
    {
        std::fill (band.turn.begin(), band.turn.end(), 0.0);
        std::fill (band.before.begin(), band.before.end(), 0.0f);
        std::fill (band.power.begin(), band.power.end(), 0.0f);
        band.count = 0; band.struck = false; band.first = true; band.numPlayed = 0; band.walked = 0.0;
    }
    for (int c = 0; c < most_; ++c) { history_[c].reset(); std::fill (sum_[c].begin(), sum_[c].end(), 0.0f); }
    channels_ = 1; apart_ = 0;
    picks_.reset();
    at_ = 0; now_ = pick_ = 0; silent_ = -1000000; walked_ = turned_ = 0.0;
    plain_ = speed_ == 1.0 ? 1.0 : 0.0; fresh_ = 1.0;
    still_ = speed_ == 1.0 ? 1 << 20 : 0;
}

void PolyShifter::setBass (bool on) noexcept
{
    const double low = on ? 600.0 : 350.0, high = on ? 2000.0 : 1400.0;
    // They look further than they play: a strong partial just above the border has to be
    // seen as what it is, or its slope would pass for a partial of its own.
    bands_[0].from = 0.0;          bands_[0].to = 1.057 * low;   bands_[0].seen = 4.0 * low;
    bands_[1].from = 0.943 * low;  bands_[1].to = 1.057 * high;  bands_[1].seen = 2.5 * high;
    bands_[2].from = 0.943 * high; bands_[2].to = 0.5 * fs_;     bands_[2].seen = 0.5 * fs_;
}

// The second channel starts as a copy of the first.
void PolyShifter::split() noexcept
{
    channels_ = 2;
    history_[1] = history_[0];
    std::copy (sum_[0].begin(), sum_[0].end(), sum_[1].begin());
    for (auto& band : bands_)
    {
        std::copy (band.re[0].begin(), band.re[0].end(), band.re[1].begin());
        std::copy (band.im[0].begin(), band.im[0].end(), band.im[1].begin());
        std::fill (band.power.begin(), band.power.end(), 0.0f);
    }
}

void PolyShifter::changeOver() noexcept
{
    mode_ = wanted_;
    latency_ = latency();
    for (auto& band : bands_)
    {
        std::fill (band.turn.begin(), band.turn.end(), 0.0);
        std::fill (band.before.begin(), band.before.end(), 0.0f);
        std::fill (band.power.begin(), band.power.end(), 0.0f);
        band.count = 0; band.struck = false; band.first = true; band.numPlayed = 0; band.walked = walked_;
    }
    for (int c = 0; c < channels_; ++c) std::fill (sum_[c].begin(), sum_[c].end(), 0.0f);
    fresh_ = 0.0;
}

const PolyShifter::Partial* PolyShifter::match (const Band& other, double hertz, double tolerance) const noexcept
{
    const Partial* best = nullptr;
    for (int i = 0; i < other.numPlayed; ++i)
    {
        const double d = std::abs (other.played[(size_t) i].hertz - hertz);
        if (d < tolerance) { tolerance = d; best = &other.played[(size_t) i]; }
    }
    return best;
}

// Peaks of the power spectrum, the bins that belong to each, and their frequencies.
int PolyShifter::findPeaks (const Band& band, const Shape& s, int index, int top, float loudest) noexcept
{
    const float* p = band.power.data();
    const float floor = std::max (loudest * 1.0e-9f, 1.0e-12f), radian = (float) (2.0 * kPi / s.fft);
    const float wide = (float) (4.0 * kPi / s.window);      // two bins of the window itself
    const int half = s.fft / 2, side = std::max (2, s.fft / s.window);
    int count = 0;
    for (int k = 1; k < top - 1 && count < (int) peaks_.size(); ++k)
    {
        if (p[k] < floor || p[k] < p[k - 1] || p[k] <= p[k + 1]) continue;
        bool highest = true;
        for (int d = 2; d <= side && highest; ++d) highest = (k < d || p[k] >= p[k - d]) && (k + d > top || p[k] >= p[k + d]);
        if (! highest) continue;

        Peak& peak = peaks_[(size_t) count++];
        peak = { k, 0, 0, 0.0f, 0.0f, 0.0, false };
        if (! band.first)
        {
            // Frequency from the turn of the phase since the frame before.
            float a = 0.0f, b = 0.0f;
            for (int c = 0; c < channels_; ++c)
            {
                const float r1 = band.re[c][(size_t) k], i1 = band.im[c][(size_t) k], r0 = band.lastRe[c][(size_t) k], i0 = band.lastIm[c][(size_t) k];
                a += r1 * r0 + i1 * i0; b += i1 * r0 - r1 * i0;
            }
            peak.off = (float) wrapped (std::atan2 (b, a) - 2.0 * kPi * (((long long) k * s.hop) % s.fft) / s.fft) / (float) s.hop;
            peak.w = radian * (float) k + peak.off;
        }
        else peak.off = 2.0f * wide;
    }
    if (count == 0) return 0;

    for (int n = 0; n < count; ++n)
    {
        Peak& peak = peaks_[(size_t) n];
        // The border lies at the lowest bin between two peaks.
        peak.first = n == 0 ? 0 : peaks_[(size_t) n - 1].last + 1;
        const int next = n + 1 < count ? peaks_[(size_t) n + 1].bin : 0;
        peak.last = n + 1 < count ? peak.bin + 1 : (index == kBands - 1 ? half : top);
        for (int k = peak.bin + 1; k < next; ++k) if (p[k] < p[peak.last]) peak.last = k;
        if (std::abs (peak.off) < wide) continue;

        // The phase does not turn like a wave of this frequency: noise, an attack, a side
        // lobe. Take the place of the peak instead.
        const float a = std::log (p[peak.bin - 1] + 1.0e-30f), b = std::log (p[peak.bin] + 1.0e-30f), c = std::log (p[peak.bin + 1] + 1.0e-30f), bend = a - 2.0f * b + c;
        peak.w = radian * ((float) peak.bin + (bend < 0.0f ? 0.5f * (a - c) / bend : 0.0f));
    }
    return count;
}

void PolyShifter::frame (int index) noexcept
{
    Band& band = bands_[(size_t) index];
    Shape& s = band.shapes[mode_];
    const int half = s.fft / 2;
    const double perBin = fs_ / s.fft, radian = 2.0 * kPi / s.fft;
    const int top = std::min (half, (int) std::ceil (band.seen / perBin) + 2);
    const double walk = walked_ - band.walked;
    band.walked = walked_;

    // --- spectrum -----------------------------------------------------------------
    std::fill (band.power.begin(), band.power.begin() + top + 1, 0.0f);
    const int empty = s.fft - s.window;
    for (int c = 0; c < channels_; ++c)
    {
        const float* x = history_[c].newest() - s.wait - s.window + 1;
        std::fill (time_.begin(), time_.begin() + empty, 0.0f);
        for (int i = 0; i < s.window; ++i) time_[(size_t) (empty + i)] = x[i] * s.in[(size_t) i];
        std::swap (band.re[c], band.lastRe[c]); std::swap (band.im[c], band.lastIm[c]);
        s.transform.forward (time_.data(), band.re[c].data(), band.im[c].data());
        const float *re = band.re[c].data(), *im = band.im[c].data();
        for (int k = 0; k <= top; ++k) band.power[(size_t) k] += re[k] * re[k] + im[k] * im[k];
        std::fill (yr_[c].begin(), yr_[c].begin() + half + 1, 0.0f);
        std::fill (yi_[c].begin(), yi_[c].begin() + half + 1, 0.0f);
    }

    const float* p = band.power.data();
    float loudest = 0.0f;
    for (int k = 1; k < top; ++k) loudest = std::max (loudest, p[k]);
    // Samples from the pick to the middle of this window. The first frame whose middle
    // comes near the pick starts the louder partials anew, all in step at the pick.
    const long long pastPick = now_ - latency_ / 2 - pick_;
    const bool pickNow = band.struck && pastPick >= -s.hop / 2;
    if (pickNow) band.struck = false;
    band.numPlayed = 0;
    if (loudest < 1.0e-9f * (float) s.window) // about -110 dBFS
    {
        band.first = true;
        std::fill (band.turn.begin(), band.turn.end(), 0.0);
        if (index == 0) turned_ = 0.0;
        return;
    }

    // --- rotations -------------------------------------------------------------------
    const int count = findPeaks (band, s, index, top, loudest);
    const double centre = s.fft - 0.5 * s.frame - 0.5;     // the moment all rotations refer to
    const double tolerance = 1.5 * fs_ / s.window;
    const double unwind = speed_ == 1.0 ? 2.0 * kPi * s.hop / fs_ : 0.0;   // one turn a second
    double largest = 0.0;

    for (int n = 0; n < count; ++n)
    {
        Peak& peak = peaks_[(size_t) n];
        const double w = peak.w, hertz = w * fs_ / (2.0 * kPi);
        double turn = band.turn[(size_t) peak.bin] + w * walk;
        if (pickNow)
        {
            float now = 0.0f, then = 0.0f;
            for (int k = std::max (peak.first, peak.bin - 3); k <= std::min (peak.last, peak.bin + 3); ++k) { now += p[k]; then += band.before[(size_t) k]; }
            if (now > 1.6f * then) turn = w * (speed_ - 1.0) * (double) pastPick;
        }
        turn = wrapped (turn);
        if (unwind > 0.0) turn = turn > 0.0 ? std::max (0.0, turn - unwind) : std::min (0.0, turn + unwind);

        peak.mine = hertz >= band.from && hertz <= band.to;
        const Partial* twin = nullptr;
        if (index > 0 && hertz < 1.3 * bands_[(size_t) index - 1].to) { twin = match (bands_[(size_t) index - 1], hertz, tolerance); if (twin != nullptr) peak.mine = false; }
        if (twin == nullptr && ! peak.mine && hertz > band.to && index + 1 < kBands) twin = match (bands_[(size_t) index + 1], hertz, 1.5 * tolerance);
        if (twin != nullptr) turn = wrapped (twin->turn + w * (walked_ - twin->walked));
        peak.turn = turn;
        if (peak.mine)
        {
            if (p[peak.bin] > 1.0e-6f * loudest) largest = std::max (largest, std::abs (turn));
            if (band.numPlayed < (int) band.played.size()) band.played[(size_t) band.numPlayed++] = { hertz, turn, walked_ };
        }
    }

    // --- every region to its new place ---------------------------------------------------
    for (int n = 0; n < count; ++n)
    {
        const Peak& peak = peaks_[(size_t) n];
        for (int k = peak.first; k <= peak.last; ++k) band.nextTurn[(size_t) k] = peak.turn;
        if (! peak.mine) continue;

        const int by = (int) std::lround ((speed_ - 1.0) * peak.w / radian);
        const float angle = (float) wrapped (peak.turn - radian * by * centre);
        const float cr = std::cos (angle), ci = std::sin (angle);
        const int from = std::max (peak.first, -half + 1 - by), to = std::min (peak.last, half - 1 - by);
        for (int c = 0; c < channels_; ++c)
        {
            const float *re = band.re[c].data(), *im = band.im[c].data();
            float *yr = yr_[c].data(), *yi = yi_[c].data();
            int k = from;
            for (; k <= to && k + by <= 0; ++k)
            {
                const float r = re[k] * cr - im[k] * ci, i = re[k] * ci + im[k] * cr;
                if (k + by < 0) { yr[-k - by] += r; yi[-k - by] -= i; }   // past zero: the mirror image
                else yr[0] += 2.0f * r;
            }
            for (; k <= to; ++k)
            {
                yr[k + by] += re[k] * cr - im[k] * ci;
                yi[k + by] += re[k] * ci + im[k] * cr;
            }
        }
    }
    const int rest = count > 0 ? peaks_[(size_t) count - 1].last + 1 : 0;
    std::fill (band.nextTurn.begin() + rest, band.nextTurn.begin() + half + 1, 0.0);
    std::swap (band.turn, band.nextTurn);
    band.first = false;
    turned_ = index == 0 ? largest : std::max (turned_, largest);

    // --- back to samples ---------------------------------------------------------------
    // The sample of time t leaves at t + latency; the newest one here is `wait` old.
    const int size = (int) sum_[0].size();
    for (int c = 0; c < channels_; ++c)
    {
        s.transform.inverse (yr_[c].data(), yi_[c].data(), time_.data());
        float* y = time_.data() + s.fft - s.frame;
        const long long quiet = silent_ - (now_ - s.wait - s.frame + 1);    // samples of this frame before the pick
        if (quiet > 0)
        {
            const int fade = std::max (1, (int) (0.0005 * fs_));
            for (int i = 0; i < std::min ((long long) s.frame, quiet + fade); ++i) y[i] *= i < quiet ? 0.0f : (float) (i - quiet) / (float) fade;
        }
        const int start = at_ + latency_ - s.wait - s.frame + 1;
        for (int i = 0; i < s.frame; ++i) sum_[c][(size_t) ((start + i) & (size - 1))] += y[i] * s.out[(size_t) i];
    }
}

void PolyShifter::process (double& left, double& right, bool both) noexcept
{
    if (both && most_ > 1)
    {
        if (channels_ == 1) split();
        apart_ = (int) time_.size() + 2 * latency_;
    }
    else if (channels_ > 1 && --apart_ <= 0) channels_ = 1;     // both hold the same again
    history_[0].push ((float) left);
    if (channels_ > 1) history_[1].push ((float) right);
    walked_ += speed_ - 1.0;
    ++now_;

    if (picks_.push (channels_ > 1 ? 0.5 * (left + right) : left))
    {
        pick_ = now_ - (long long) (0.001 * fs_);           // it is noticed about a millisecond late
        // Out of silence: whatever the windows smear to before the pick is cut off.
        if (picks_.strength() > 10.0 * picks_.before()) silent_ = pick_ - (long long) (0.0005 * fs_);
        for (auto& band : bands_) { band.struck = true; std::copy (band.power.begin(), band.power.end(), band.before.begin()); }
    }

    for (int b = 0; b < kBands; ++b)
    {
        Band& band = bands_[(size_t) b];
        if (++band.count < band.shapes[mode_].hop) continue;
        band.count = 0;
        frame (b);
    }

    // Whether the plain input may be heard: at unison, once no rotation is left.
    still_ = speed_ == 1.0 && turned_ < 0.02 ? std::min (still_ + 1, 1 << 20) : 0;
    plain_ = std::clamp (plain_ + (still_ > latency_ ? fade_ : -fade_), 0.0, 1.0);
    fresh_ = std::min (1.0, fresh_ + (wanted_ == mode_ ? fade_ : -fade_));
    if (fresh_ <= 0.0 && wanted_ != mode_) changeOver();

    const int size = (int) sum_[0].size();
    double y[2] {};
    for (int c = 0; c < channels_; ++c)
    {
        float& cell = sum_[c][(size_t) at_];
        y[c] = fresh_ * (plain_ >= 1.0 ? (double) history_[c].newest()[-latency_] : cell + plain_ * ((double) history_[c].newest()[-latency_] - cell));
        cell = 0.0f;
    }
    at_ = (at_ + 1) & (size - 1);
    left = y[0];
    right = channels_ > 1 ? y[1] : y[0];
}
} // namespace mr::pitch
