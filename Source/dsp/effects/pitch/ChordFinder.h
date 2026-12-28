#pragma once
// Finds the notes of a chord, up to eight, and keeps each of them in a slot of its own
// for as long as it sounds, so that a synthesizer voice can follow a slot.
//
// The input is thinned out to about 12 kHz. A lopsided window of a tenth of a second,
// most of whose weight lies on the newest sound, is transformed about every 11 ms. The
// spectrum is evened out, every possible fundamental collects what lies at its partials,
// the best one wins, most of its partials are taken away, and the search starts again.

#include "Fft.h"
#include "Tracker.h"

namespace mr::pitch
{
class ChordFinder
{
public:
    static constexpr int kSlots = 8;
    struct Note { bool on = false; double hertz = 110.0, share = 0.0; int born = 0, missing = 0; };

    void prepare (double sampleRate)                       // allocates
    {
        fs_ = sampleRate;
        divide_ = std::max (1, (int) std::lround (fs_ / 12000.0));
        rate_ = fs_ / divide_;
        low1_.lowpass (fs_, 0.3 * rate_, 0.5412); low2_.lowpass (fs_, 0.3 * rate_, 1.3066);
        fft_.prepare (kSize);
        past_.prepare (kWindow + 8);
        window_.resize ((size_t) kWindow);
        double sum = 0.0;
        for (int i = 0; i < kWindow; ++i)
        {
            const double t = (i + 0.5) / kWindow, s = t < kRise ? std::sin (0.5 * kPi * t / kRise) : std::cos (0.5 * kPi * (t - kRise) / (1.0 - kRise));
            window_[(size_t) i] = (float) (s * s); sum += s * s;
        }
        for (auto& w : window_) w = (float) (w * 2.0 / sum);
        for (auto* v : { &time_, &re_, &im_, &mag_, &white_ }) v->assign ((size_t) kSize, 0.0f);
        power_.assign ((size_t) kSize, 0.0);

        const double bin = rate_ / kSize;
        for (int c = 0; c < kCandidates; ++c)
        {
            const double f = 440.0 * std::exp2 ((kLowest + 0.25 * c - 69.0) / 12.0);
            for (int h = 1; h <= kPartials; ++h)
            {
                Place& p = places_[(size_t) (c * kPartials + h - 1)];
                const double at = h * f / bin, half = 0.0075 * at;
                if (h * f > 0.42 * rate_) { p = {}; continue; }
                p.first = (short) std::max (1, (int) std::ceil (at - half - 0.5)); p.last = (short) std::max ((int) p.first, (int) std::floor (at + half + 0.5));
                p.weight = (float) ((f + 52.0) / (h * f + 320.0));
            }
        }
        calm_ = 1.0 - std::exp (-1.0 / (0.008 * fs_));
        reset();
    }
    void reset() noexcept
    {
        low1_.reset(); low2_.reset(); past_.reset();
        slots_ = {}; waiting_ = {}; numWaiting_ = 0; count_ = hop_ = 0; energy_ = 0.0; births_ = 0;
    }
    // True when the notes have just been looked at again.
    bool push (double x) noexcept
    {
        energy_ += calm_ * (x * x - energy_);
        const double y = low2_.process (low1_.process (x));
        if (++count_ < divide_) return false;
        count_ = 0;
        past_.push ((float) y);
        if (++hop_ < kHop) return false;
        hop_ = 0;
        look();
        return true;
    }
    const std::array<Note, kSlots>& notes() const noexcept { return slots_; }
    double level() const noexcept { return std::sqrt (2.0 * energy_); }     // the peak of a sine of equal power

private:
    static constexpr int kSize = 2048, kWindow = 1152, kHop = 128, kPartials = 10, kLowest = 28, kCandidates = 60 * 4 + 1, kMost = 6;
    static constexpr double kRise = 0.8;
    struct Place { short first = 0, last = -1; float weight = 0.0f; };
    struct Found { double hertz = 0.0, energy = 0.0; };

    int loudest (const Place& p) const noexcept
    {
        int best = p.first;
        for (int k = p.first + 1; k <= p.last; ++k) if (white_[(size_t) k] > white_[(size_t) best]) best = k;
        return best;
    }
    void look() noexcept
    {
        std::array<Found, kMost> found;
        int number = 0;
        if (level() > 1.2e-3)
        {
            const float* x = past_.newest() - kWindow + 1;
            for (int i = 0; i < kWindow; ++i) time_[(size_t) i] = x[i] * window_[(size_t) i];
            std::fill (time_.begin() + kWindow, time_.end(), 0.0f);
            fft_.forward (time_.data(), re_.data(), im_.data());
            number = search (found);
        }
        follow (found, number);
    }
    int search (std::array<Found, kMost>& found) noexcept
    {
        const int top = kSize / 2;
        float most = 1.0e-9f;
        for (int k = 0; k < top; ++k) { mag_[(size_t) k] = std::sqrt (re_[(size_t) k] * re_[(size_t) k] + im_[(size_t) k] * im_[(size_t) k]); most = std::max (most, mag_[(size_t) k]); }
        // Even out the spectrum: divided by two thirds of the level around every bin.
        double sum = 0.0;
        for (int k = 0; k < top; ++k) { const double m = mag_[(size_t) k] / most; power_[(size_t) k] = sum; sum += m * m; }
        power_[(size_t) top] = sum;
        for (int k = 1; k < top; ++k)
        {
            const int half = 10 + k / 6, a = std::max (0, k - half), b = std::min (top, k + half + 1);
            const double around = std::sqrt ((power_[(size_t) b] - power_[(size_t) a]) / (b - a)) + 2.0e-3;
            white_[(size_t) k] = (float) (mag_[(size_t) k] / most / std::cbrt (around * around));
        }
        white_[0] = 0.0f;

        int number = 0;
        double first = 0.0;
        while (number < kMost)
        {
            int best = -1;
            double score = 0.0;
            for (int c = 0; c < kCandidates; ++c)
            {
                const Place* p = &places_[(size_t) (c * kPartials)];
                double s = 0.0, one = 0.0, strongest = 1.0e-9;
                for (int h = 0; h < kPartials && p[h].last >= p[h].first; ++h)
                {
                    float w = 0.0f;
                    for (int k = p[h].first; k <= p[h].last; ++k) w = std::max (w, white_[(size_t) k]);
                    s += (double) p[h].weight * w; strongest = std::max (strongest, (double) w);
                    if (h == 0) one = w;
                }
                // A chord has a common "fundamental" far below that nobody plays: without a first partial, no note.
                s *= 0.45 + 0.55 * std::min (1.0, one / (0.3 * strongest));
                if (s > score) { score = s; best = c; }
            }
            if (best < 0 || score <= 0.0) break;
            if (number == 0) first = score;
            else if (score < 0.42 * first) break;

            const Place* p = &places_[(size_t) (best * kPartials)];
            const double guess = 440.0 * std::exp2 ((kLowest + 0.25 * best - 69.0) / 12.0), bin = rate_ / kSize;
            double weights = 0.0, places = 0.0, energy = 0.0;
            for (int h = 0; h < kPartials && p[h].last >= p[h].first; ++h)
            {
                const int k = loudest (p[h]);
                const double a = mag_[(size_t) k - 1], b = mag_[(size_t) k], c = mag_[(size_t) k + 1];
                energy += b * b;
                if (h < 6 && b >= a && b >= c && b > 0.04 * most)
                {
                    const double la = std::log (a + 1.0e-12), lb = std::log (b + 1.0e-12), lc = std::log (c + 1.0e-12), bend = la - 2.0 * lb + lc;
                    const double f = (k + (bend < -1.0e-9 ? std::clamp (0.5 * (la - lc) / bend, -0.5, 0.5) : 0.0)) * bin / (h + 1);
                    if (std::abs (f / guess - 1.0) < 0.022) { const double w = b * (h + 1); weights += w; places += w * f; }
                }
                const float keep = 1.0f - 0.95f * p[h].weight / p[0].weight;
                for (int m = std::max (1, k - 3); m <= std::min (top - 1, k + 3); ++m) white_[(size_t) m] *= keep;
            }
            found[(size_t) number++] = { weights > 0.0 ? places / weights : guess, energy };
        }
        return number;
    }
    static double distance (double a, double b) noexcept { return 12.0 * std::abs (std::log2 (a / b)); }
    void follow (const std::array<Found, kMost>& found, int number) noexcept
    {
        double total = 1.0e-12;
        for (int i = 0; i < number; ++i) total += found[(size_t) i].energy;
        std::array<bool, kSlots> heard {};
        std::array<double, kMost> next {};
        int numNext = 0;
        for (int i = 0; i < number; ++i)
        {
            const Found& f = found[(size_t) i];
            const double share = std::sqrt (f.energy / total);
            if (share < 0.08) continue;
            int slot = -1;
            for (int k = 0; k < kSlots; ++k) if (slots_[(size_t) k].on && ! heard[(size_t) k] && distance (f.hertz, slots_[(size_t) k].hertz) < 0.6) slot = k;
            if (slot < 0)
            {
                bool known = false;
                for (int k = 0; k < numWaiting_; ++k) known = known || distance (f.hertz, waiting_[(size_t) k]) < 0.5;
                if (! known) { next[(size_t) numNext++] = f.hertz; continue; }       // it has to be there twice
                for (int k = 0; k < kSlots; ++k) if (! slots_[(size_t) k].on && (slot < 0 || slots_[(size_t) k].born < slots_[(size_t) slot].born)) slot = k;
                if (slot < 0) continue;
                slots_[(size_t) slot] = { true, f.hertz, share, ++births_, 0 };
            }
            Note& n = slots_[(size_t) slot];
            n.hertz += 0.6 * (f.hertz - n.hertz); n.share += 0.5 * (share - n.share); n.missing = 0;
            heard[(size_t) slot] = true;
        }
        for (int k = 0; k < kSlots; ++k) if (slots_[(size_t) k].on && ! heard[(size_t) k] && ++slots_[(size_t) k].missing > 3) slots_[(size_t) k].on = false;
        waiting_ = next; numWaiting_ = numNext;
    }

    double fs_ = 48000.0, rate_ = 12000.0, calm_ = 0.01, energy_ = 0.0;
    int divide_ = 4, count_ = 0, hop_ = 0, births_ = 0, numWaiting_ = 0;
    dsp::Biquad low1_, low2_;
    RealFft fft_;
    History past_;
    std::vector<float> window_, time_, re_, im_, mag_, white_;
    std::vector<double> power_;
    std::array<Place, kCandidates * kPartials> places_;
    std::array<Note, kSlots> slots_;
    std::array<double, kMost> waiting_ {};
};

// Straight up to 0.7, then round, never beyond 1.3: the last safety of loops and stacks.
inline double roundOff (double v) noexcept
{
    const double size = std::abs (v);
    if (size <= 0.7) return v;
    const double r = 0.7 + 0.6 * std::tanh ((size - 0.7) / 0.6);
    return v < 0.0 ? -r : r;
}
} // namespace mr::pitch
