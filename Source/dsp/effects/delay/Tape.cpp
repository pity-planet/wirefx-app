#include "Tape.h"

namespace mr::delay
{
// --- Track ---------------------------------------------------------------------------------------
void Track::prepare (double samples)
{
    Kernel<kPoints>::get();
    size_t n = 64;
    while ((double) n < samples + 4 * kPoints) n <<= 1;
    data_.assign (n + kPoints, 0.0f);
    place_.assign (n, 0.0);
    mask_ = n - 1;
    clear();
}

double Track::play (int head, double distance) noexcept
{
    const double c = x_ - distance;
    const int64_t newest = pen_ - kNearest, oldest = std::max (begin_ + 1, pen_ - (int64_t) mask_ + kPoints);
    if (newest <= oldest || c < place_[(size_t) oldest & mask_]) return 0.0; // nothing has come this far
    const auto place = [this] (int64_t i) { return place_[(size_t) i & mask_]; };
    int64_t i = std::clamp (heads_[(size_t) head], oldest, newest);
    while (i < newest && place (i + 1) <= c) ++i;
    while (i > oldest && place (i) > c) --i;
    heads_[(size_t) head] = i;
    const double a = place (i), b = place (i + 1);
    const double f = b > a ? std::clamp ((c - a) / (b - a), 0.0, 1.0) : 0.0;
    return Kernel<kPoints>::get().read (data_.data() + ((size_t) (i + 1 - kPoints / 2) & mask_), 1.0 - f);
}

// --- Unsteady --------------------------------------------------------------------------------------
void Unsteady::prepare (double fs, double drift, std::initializer_list<Part> parts) noexcept
{
    fs_ = fs;
    double power = drift * drift;
    used_ = 0;
    for (const auto& p : parts) if (used_ < (int) parts_.size()) { parts_[(size_t) used_++] = p; power += p.weight * p.weight; }
    const double unit = 1.0 / std::sqrt (power);
    for (int k = 0; k < used_; ++k) parts_[(size_t) k].weight *= unit * std::sqrt (2.0);
    // Two poles at 1 Hz leave a quarter of the pole's share of the noise power, which is 1/3.
    pole_ = 1.0 - std::exp (-2.0 * kPi * 1.0 * kStep / fs);
    drift_ = drift * unit * std::sqrt (3.0 * 4.0 / pole_);
    depth_.prepare (fs / kStep, 50.0);
    clear();
}
void Unsteady::clear() noexcept
{
    noise_ = dsp::Noise (seed_);
    for (size_t k = 0; k < phase_.size(); ++k) { phase_[k] = 0.23 * (double) k + (double) (seed_ >> 8) * 1.0e-3; phase_[k] -= std::floor (phase_[k]); }
    a_ = b_ = value_ = slope_ = 0.0; count_ = 0;
}
void Unsteady::step (double speed) noexcept
{
    count_ = kStep - 1;
    const double depth = depth_.next();
    a_ += pole_ * (noise_.next() - a_);
    b_ += pole_ * (a_ - b_);
    double v = drift_ * b_;
    for (int k = 0; k < used_; ++k)
    {
        auto& p = phase_[(size_t) k];
        p += parts_[(size_t) k].hz * speed * kStep / fs_;
        p -= std::floor (p);
        v += parts_[(size_t) k].weight * std::sin (2.0 * kPi * p);
    }
    slope_ = (depth * std::clamp (v, -4.0, 4.0) - value_) / kStep;
}

// --- HeadShape ---------------------------------------------------------------------------------------
void HeadShape::prepare (double fs, Out out)
{
    fs_ = fs; out_ = out;
    half_ = fs > 50000.0 ? 199 : 99;              // odd, so that 2 half + 1 fills up to a multiple of 8 with one zero
    taps_ = 2 * half_ + 2;
    bins_ = 3 * half_;
    basis_.assign ((size_t) bins_ * (size_t) (half_ + 1), 0.0f);
    h_.assign ((size_t) taps_, 0.0f);
    window_.assign ((size_t) half_ + 1, 0.0);
    for (int k = 0; k <= half_; ++k)
    {
        // The impulse response dies away smoothly and its long tail carries the low end,
        // so only the last part is tapered.
        const double r = (double) k / (half_ + 1);
        window_[(size_t) k] = r < 0.6 ? 1.0 : 0.5 + 0.5 * std::cos (kPi * (r - 0.6) / 0.4);
        for (int q = 0; q < bins_; ++q)
        {
            const double w = kPi * (q + 0.5) / bins_;
            basis_[(size_t) (q * (half_ + 1) + k)] = (float) ((out == Out::flux ? std::cos (w * k) : std::sin (w * k)) / bins_);
        }
    }
    d_ = c_ = g_ = -1.0;
}

void HeadShape::design() noexcept
{
    // Inverse transform of the wanted response, bin by bin. The exponentials go on by
    // multiplication, because this runs while the speed glides.
    const double df = 0.5 * fs_ / bins_ * 1.0e-3; // kHz per bin; times micrometres per (mm/s) = 1 / wavelength
    const double nepers = 54.6 / 8.685889638;
    const double ds = std::exp (-nepers * d_ * df), ts = 2.0 * kPi * c_ * df, dt = std::exp (-ts), gs = kPi * g_ * df;
    double spacing = std::exp (-nepers * d_ * df * 0.5), layer = std::exp (-ts * 0.5);
    std::array<float, 200> sum {};
    for (int q = 0; q < bins_; ++q)
    {
        const double f = q + 0.5, t = ts * f, x = gs * f;
        double v = spacing * (t > 1.0e-6 ? (1.0 - layer) / t : 1.0) * (1.0 - x * x / 6.0 + x * x * x * x / 120.0);
        spacing *= ds; layer *= dt;
        if (out_ == Out::voltage) v *= f * df; // rises to one at 1 kHz
        const float a = (float) v;
        const float* b = basis_.data() + (size_t) (q * (half_ + 1));
        for (int k = 0; k <= half_; ++k) sum[(size_t) k] += a * b[k];
    }
    const size_t mid = (size_t) half_;
    if (out_ == Out::flux)
    {
        for (int k = 0; k <= half_; ++k)
            h_[mid + (size_t) k] = h_[mid - (size_t) k] = (float) (sum[(size_t) k] * window_[(size_t) k]);
    }
    else
    {
        // x is stored oldest first, so the newer half (index above mid) leads: +sin there is a derivative.
        for (int k = 0; k <= half_; ++k)
        {
            const float v = (float) (sum[(size_t) k] * window_[(size_t) k]);
            h_[mid + (size_t) k] = v; h_[mid - (size_t) k] = -v;
        }
        h_[mid] = 0.0f;
    }
}

// --- Contact ------------------------------------------------------------------------------------------
void Contact::step (double position, double loop) noexcept
{
    gain_ = 1.0; thump_ = 0.0;
    if (age_ > 0.0)
    {
        if (wait_ < 0.0) // next one: 3 per second on a ruined medium, one in eight seconds at a fifth of that age
        {
            const double u = 0.5 + 0.5 * noise_.next();
            wait_ = -std::log (std::max (u, 1.0e-4)) / (3.0 * age_ * age_) * fs_;
            length_ = (0.005 + 0.025 * (0.5 + 0.5 * noise_.next())) * fs_;
            depth_ = 0.8 * age_ * (0.5 + 0.5 * noise_.next());
            at_ = 0.0;
        }
        if (wait_ > 0.0) wait_ = std::max (0.0, wait_ - 1.0);
        else if (++at_ >= length_) wait_ = -1.0;
        else gain_ -= depth_ * (0.5 - 0.5 * std::cos (2.0 * kPi * at_ / length_));
    }
    if (loop > 0.0)
    {
        const auto turn = (int64_t) std::floor (position / loop);
        if (turn != turn_) { turn_ = turn; splice_ = 0.020 * fs_; spliceAt_ = 0.0; }
        if (splice_ > 0.0)
        {
            const double p = ++spliceAt_ / splice_, bump = 0.5 - 0.5 * std::cos (2.0 * kPi * std::min (p, 1.0));
            gain_ *= 1.0 - 0.95 * spliceDepth_ * bump;
            thump_ = 0.15 * kZeroVu * spliceDepth_ * bump * std::sin (kPi * p);
            if (p >= 1.0) splice_ = 0.0;
        }
    }
}
} // namespace mr::delay
