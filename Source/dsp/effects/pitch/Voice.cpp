#include "Voice.h"
#include "Fft.h"

#include <map>
#include <mutex>

namespace mr::pitch
{
// --- waves -----------------------------------------------------------------------------
WaveTables::WaveTables (double sampleRate)
{
    const double limit = std::min (20000.0, 0.45 * sampleRate);
    rows_.resize (kRows);
    for (int i = 0; i < kRows; ++i)
    {
        Row& row = rows_[(size_t) i];
        const double highest = kLowest * std::exp2 ((double) (i + 1) / kPerOctave);
        const int partials = std::clamp ((int) (limit / highest), 1, 1023);
        // At least sixteen points for the shortest wave in the table.
        row.size = partials > 256 ? 16384 : (partials > 128 ? 4096 : 2048);
        RealFft fft; fft.prepare (row.size);
        std::vector<float> re ((size_t) fft.bins()), im ((size_t) fft.bins());
        for (int w = 0; w < numWaves; ++w)
        {
            std::fill (re.begin(), re.end(), 0.0f); std::fill (im.begin(), im.end(), 0.0f);
            const double half = 0.5 * row.size;                 // a bin of size N / 2 is a wave of amplitude 1
            for (int k = 1; k <= partials; ++k)
            {
                // Rising saw: -2 / (pi k) sin. Its integral times six: 6 / (pi k)^2 cos.
                if (w == saw)  im[(size_t) k] = (float) (half * 2.0 / (kPi * k));
                if (w == bow)  re[(size_t) k] = (float) (half * 6.0 / (kPi * kPi * k * k));
                if (w == soft) im[(size_t) k] = (float) (half * 2.0 / (kPi * k) * std::exp (-(k - 1) / 6.0));
            }
            auto& d = row.data[w];
            d.resize ((size_t) row.size + 3);
            fft.inverse (re.data(), im.data(), d.data() + 1);
            d[0] = d[(size_t) row.size]; d[(size_t) row.size + 1] = d[1]; d[(size_t) row.size + 2] = d[2];
        }
    }
}

std::shared_ptr<const WaveTables> WaveTables::get (double sampleRate)
{
    static std::mutex mutex;
    static std::map<int, std::weak_ptr<const WaveTables>> made;
    const std::lock_guard<std::mutex> lock (mutex);
    auto& slot = made[(int) std::lround (sampleRate)];
    auto tables = slot.lock();
    if (tables == nullptr) { tables = std::make_shared<const WaveTables> (sampleRate); slot = tables; }
    return tables;
}

double WaveTables::read (Wave wave, double hertz, double phase) const noexcept
{
    const double octave = std::log2 (std::max (std::abs (hertz), kLowest) / kLowest);
    const Row& row = rows_[(size_t) std::min ((int) (octave * kPerOctave), kRows - 1)];
    const double at = (phase - std::floor (phase)) * row.size;
    const int i = std::min ((int) at, row.size - 1);
    const float* d = row.data[wave].data() + i;
    const double f = at - i, a = d[0], b = d[1], c = d[2], e = d[3];
    const double c1 = 0.5 * (c - a), c2 = a - 2.5 * b + 2.0 * c - 0.5 * e, c3 = 0.5 * (e - a) + 1.5 * (b - c);
    return ((c3 * f + c2) * f + c1) * f + b;
}

double WaveTables::morph (double hz, double phase, double shape, double width) const noexcept
{
    const double s = 3.0 * std::clamp (shape, 0.0, 1.0);
    const auto wave = [&] (int which)
    {
        switch (which)
        {
            case 0:  return std::sin (2.0 * kPi * phase);
            case 1:  return triangle (hz, phase, width);
            case 2:  return falling (hz, phase);
            default: return pulse (hz, phase, width);
        }
    };
    const int low = std::min ((int) s, 2);
    const double mix = s - low;
    if (mix <= 0.0) return wave (low);
    if (mix >= 1.0) return wave (low + 1);
    return dsp::lerp (wave (low), wave (low + 1), mix);
}

// --- follower -----------------------------------------------------------------------------
void Follower::prepare (double sampleRate)
{
    fs_ = sampleRate;
    tracker_.prepare (fs_);
    size_t n = 1024; while ((int) n < tracker_.longest() + 8) n <<= 1;
    total_.assign (n, 0.0);
    settle_ = 1.0 - std::exp (-1000.0 / (3.0 * fs_));
    calm_ = 1.0 - std::exp (-1000.0 / (3.0 * fs_));
    muteStep_ = 1.0 / (0.003 * fs_);
    setGlide (0.0);
    reset();
}

void Follower::reset() noexcept
{
    tracker_.reset();
    std::fill (total_.begin(), total_.end(), 0.0);
    at_ = 0; level_ = strength_ = mute_ = 0.0; age_ = 1 << 24;
    note_ = goal_ = std::log2 (110.0); hertz_ = 110.0;
    gate_ = started_ = waiting_ = known_ = false;
}

void Follower::setGlide (double ms) noexcept
{
    // An exponential covers 90 % in 2.30 time constants.
    glide_ = ms <= 0.1 ? 1.0 : 1.0 - std::exp (-1000.0 * 2.302585 / (ms * fs_));
}

void Follower::push (double x) noexcept
{
    tracker_.push (x);
    started_ = false;
    if (age_ < (1 << 24)) ++age_;

    // Power over the last whole period: steady for a steady note, however low.
    const size_t mask = total_.size() - 1, last = at_;
    at_ = (at_ + 1) & mask;
    total_[at_] = total_[last] + x * x;
    const double period = std::clamp (tracker_.period(), 8.0, (double) mask - 2.0);
    const int whole = (int) period;
    const double p = period - whole, a = total_[(at_ - (size_t) whole) & mask], b = total_[(at_ - (size_t) whole - 1) & mask];
    const double power = std::max (0.0, (total_[at_] - (a + p * (b - a))) / period);
    level_ += calm_ * (std::sqrt (2.0 * power) - level_);
    if (at_ == 0 && total_[at_] > 1.0e6) { const double low = total_[1]; for (double& t : total_) t -= low; }

    if (tracker_.picked()) { waiting_ = true; }
    if (tracker_.picks().strengthKnown() || tracker_.picked()) strength_ = tracker_.picks().strength();

    const bool loud = level_ > (gate_ ? 0.5 * open_ : open_);
    if (tracker_.fresh() && tracker_.sure() && (loud || waiting_))
    {
        goal_ = std::log2 (tracker_.hertz());
        if (! gate_ || waiting_)
        {
            gate_ = started_ = true; waiting_ = false; age_ = 0;
            // The first note, and any note after silence, starts where it belongs.
            if (glide_ >= 1.0 || mute_ <= 0.0) { note_ = goal_; hertz_ = std::exp2 (note_); }
        }
    }
    else if (gate_ && ! loud && ! waiting_) gate_ = false;

    if (note_ != goal_)
    {
        note_ += std::min (glide_, settle_) * (goal_ - note_);
        if (std::abs (goal_ - note_) < 1.0e-7) note_ = goal_;
        if (glide_ >= 1.0 && std::abs (goal_ - note_) > 0.04) note_ = goal_;
        hertz_ = std::exp2 (note_);
    }
    if (started_) known_ = true;
    mute_ = std::clamp (mute_ + (known_ && (legato_ || ! waiting_) ? muteStep_ : -muteStep_), 0.0, 1.0);
    // A pick that turned out to be no note.
    if (waiting_ && ! loud && tracker_.age() > (int) (0.1 * fs_)) { waiting_ = false; gate_ = false; }
}

// --- ladder ----------------------------------------------------------------------------------
double Ladder::process (double x) noexcept
{
    // Each stage: y' = w (bend (in) - bend (y)). The bends are taken as gains at the last
    // sample's operating points, which keeps the loop a linear one to solve.
    const double g = g_;
    double gain = 1.0, rest = 0.0;                               // stage output = gain * input + rest
    double b[4], c[4];
    for (int i = 0; i < 4; ++i)
    {
        const double d = 1.0 / (1.0 + g * bend_[(size_t) i + 1]);
        b[i] = g * bend_[(size_t) i] * d; c[i] = s_[(size_t) i] * d;
        gain *= b[i]; rest = rest * b[i] + c[i];
    }
    const double y4 = (gain * x + rest) / (1.0 + gain * k_);
    double in = x - k_ * y4, y = in;
    std::array<double, 5> at { in, 0, 0, 0, 0 };
    for (int i = 0; i < 4; ++i)
    {
        const double before = y;
        y = b[i] * before + c[i];
        const double flow = g * (bend_[(size_t) i] * before - bend_[(size_t) i + 1] * y);
        s_[(size_t) i] += 2.0 * flow;
        at[(size_t) i + 1] = y;
    }
    if (drive_ > 0.0)
        for (size_t i = 0; i < 5; ++i)
        {
            const double v = drive_ * at[i];
            bend_[i] = std::abs (v) < 1.0e-4 ? 1.0 : std::tanh (v) / v;
        }
    return y;
}
} // namespace mr::pitch
