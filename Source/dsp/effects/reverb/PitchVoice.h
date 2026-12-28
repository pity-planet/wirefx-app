#pragma once
// A pitch shifter for the inside of a reverb: a few readers run through a short
// memory at another speed, each under a Hann window, one after the other.
//
// Splices. A reader that starts anywhere puts its waveform on top of the last one with
// a random phase, and a steady tone begins to flutter. Before it starts, a reader can
// look for the place, within a few milliseconds, where the memory looks most like what
// is being played; a tone then goes on in step and has exactly the shifted frequency.
// Or it can start at random, which blurs the interval on purpose.

#include "Loops.h"
#include "Parts.h"

namespace mr::reverb
{
class PitchVoice
{
public:
    struct Shape { int readers; double windowMs, searchMs, scatterMs; };   // search: in step, scatter: at random

    void prepare (double fs, const Shape& shape, double highestRatio, uint32_t seed)
    {
        fs_ = fs; shape_ = shape; seed_ = seed;
        window_ = std::max (64, (int) std::lround (0.001 * shape.windowMs * fs));
        search_ = (int) std::lround (0.001 * shape.searchMs * fs);
        scatter_ = 0.001 * shape.scatterMs * fs;
        reach_ = (int) std::lround (0.010 * fs);
        fine_ = std::max (1, (int) std::lround (fs / 48000.0));
        const int longest = (int) (window_ * std::max (1.0, highestRatio)) + search_ + (int) scatter_ + 2 * reach_ + 64;
        int size = 256;
        while (size < longest) size <<= 1;
        mask_ = (uint32_t) size - 1;
        memory_.assign (2 * (size_t) size, 0.0f);     // written twice, so any stretch lies in one piece
        // Readers in step add up in amplitude, readers at random in power.
        level_ = (float) (shape.scatterMs > 0.0 ? std::sqrt (8.0 / (3.0 * shape.readers)) : 2.0 / shape.readers);
        turnC_ = std::cos (2.0 * kPi / window_); turnS_ = std::sin (2.0 * kPi / window_);
        highest_ = highestRatio;
        reset();
    }
    void reset() noexcept
    {
        std::fill (memory_.begin(), memory_.end(), 0.0f);
        for (auto& r : readers_) r = {};
        noise_ = dsp::Noise (seed_);
        at_ = 0; next_ = 0; last_ = -1; until_ = 0;
        for (auto& f : low_) f.reset();
    }
    // Speed of the readers that start from now on, and the highest frequency that comes
    // out. What would end up above it is taken away before, so nothing can fold.
    void tune (double ratio, double topHz) noexcept
    {
        ratio = std::clamp (ratio, 0.1, highest_);
        if (ratio == ratio_ && topHz == top_) return;
        ratio_ = ratio; top_ = topHz;
        const double hz = std::min (topHz / ratio, 0.42 * fs_);
        low_[0].set (fs_, hz, 0.541196); low_[1].set (fs_, hz, 1.306563);
    }
    static double ratioOf (double semitones) noexcept { return std::exp2 (semitones / 12.0); }

    // Listens without playing, so that it has the right past when it is wanted again.
    void hear (float x) noexcept { keep (x); ++at_; }
    float process (float x) noexcept
    {
        keep (x);
        if (--until_ <= 0) { until_ = window_ / shape_.readers; start(); }
        double sum = 0.0;
        for (int k = 0; k < shape_.readers; ++k)
        {
            Reader& r = readers_[(size_t) k];
            if (r.left <= 0) continue;
            sum += (0.5 - 0.5 * r.c) * read (r.delay);
            const double c = r.c * turnC_ - r.s * turnS_; r.s = r.s * turnC_ + r.c * turnS_; r.c = c;
            r.delay -= r.step;                          // step is the speed minus one
            --r.left;
        }
        ++at_;
        return level_ * (float) sum;
    }
    int window() const noexcept { return window_; }

private:
    struct Reader { double delay = 0.0, step = 0.0, c = 1.0, s = 0.0; int left = 0; };

    void keep (float x) noexcept
    {
        x = settled ((float) low_[1].process (low_[0].process (x).low).low);
        memory_[at_ & mask_] = memory_[(at_ & mask_) + mask_ + 1] = x;
    }

    double read (double delay) const noexcept
    {
        const int i = (int) delay; const double f = delay - i;
        const float* const d = memory_.data() + ((at_ - (uint32_t) i - 2) & mask_);
        const double a = d[3], b = d[2], c = d[1], e = d[0];
        const double c1 = 0.5 * (c - a), c2 = a - 2.5 * b + 2.0 * c - 0.5 * e, c3 = 0.5 * (e - a) + 1.5 * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }
    void start() noexcept
    {
        Reader& r = readers_[(size_t) next_];
        const double nearest = 2.0 + std::max (0.0, (ratio_ - 1.0) * window_);
        r.delay = nearest;
        if (scatter_ > 0.0) r.delay += scatter_ * (0.5 + 0.5 * noise_.next());
        else if (search_ > 0 && last_ >= 0 && readers_[(size_t) last_].left > 0) r.delay = alike (nearest, readers_[(size_t) last_].delay);
        r.step = ratio_ - 1.0; r.c = 1.0; r.s = 0.0; r.left = window_;
        last_ = next_;
        next_ = (next_ + 1) % shape_.readers;
    }
    // The delay from `from` on, within the search range, whose past looks most like the
    // past of `other`: every fourth sample first, then every one around the best place.
    // Counted at about 48 kHz whatever the rate is, for the work grows with its square;
    // the last steps between those places are taken at the end.
    double alike (double from, double other) const noexcept
    {
        const int first = (int) from + 1, there = (int) other; const double part = other - there;
        const float* const b = memory_.data() + ((at_ - (uint32_t) (there + reach_)) & mask_);
        const auto score = [&] (int delay, int stride) noexcept
        {
            const float* const a = memory_.data() + ((at_ - (uint32_t) (delay + reach_)) & mask_);
            float both = 0.0f, own = 1.0e-12f;
            for (int i = 0; i < reach_; i += stride) { both += a[i] * b[i]; own += a[i] * a[i]; }
            return both / std::sqrt (own);
        };
        int best = first; float top = -1.0e30f;
        for (int c = first; c <= first + search_; c += 4 * fine_) if (const float s = score (c, 4 * fine_); s > top) { top = s; best = c; }
        const auto around = [&] (int step)
        {
            const int middle = best;
            top = -1.0e30f;
            for (int c = middle - 3 * step; c <= middle + 3 * step; c += step) if (c >= first) if (const float s = score (c, 2 * fine_); s > top) { top = s; best = c; }
        };
        around (fine_);
        if (fine_ > 1) around (1);
        const double l = score (best - 1, fine_), m = score (best, fine_), h = score (best + 1, fine_), bend = l - 2.0 * m + h;
        const double shift = bend < -1.0e-12 ? std::clamp (0.5 * (l - h) / bend, -0.5, 0.5) : 0.0;
        return std::max (from, best + shift + part);
    }

    std::vector<float> memory_;
    std::array<Reader, 4> readers_;
    std::array<dsp::Svf, 2> low_;
    dsp::Noise noise_;
    Shape shape_ { 2, 60.0, 8.0, 0.0 };
    double fs_ = 48000.0, ratio_ = 1.0, top_ = 0.0, highest_ = 2.0, scatter_ = 0.0, turnC_ = 1.0, turnS_ = 0.0;
    float level_ = 1.0f;
    uint32_t mask_ = 255, at_ = 0, seed_ = 1;
    int window_ = 1024, search_ = 0, reach_ = 480, fine_ = 1, next_ = 0, last_ = -1, until_ = 0;
};

// A voice inside a loop. It listens to one direction of the network, a sum of lines
// that carries as much energy as one of them, and comes back in the same direction:
//
//     u  ->  keep u + gain w,    w the shifted u
//
// Everything at right angles to it is left alone, so this one number decides whether a
// tail can grow. A shifted wave has no fixed phase against the one it came from; powers
// add up, and keep^2 + gain^2 = 1 holds the energy. The filters of the network take
// something on every pass, and as much may be added on top, so that at ordinary decays
// the plain sound keeps the length on the display. Without a shift the voice is only a
// delay and its waves can add up in step: then the amplitudes have to share 1.
struct Return
{
    double gain = 0.0, keep = 1.0;

    // Energy a voice may add on every pass: half of what the filters take from all lines.
    static double spare (int lines, double pass, double decay) noexcept { return 0.5 * lines * (1.0 - std::pow (10.0, -6.0 * pass / decay)); }
    // A tail with voices in it may last up to twice as long as without them.
    static double longer (double share) noexcept { return 1.0 + std::clamp (share, 0.0, 1.0); }

    // `others`: gain of a second voice in the same network. `lines` that share the energy,
    // `pass` seconds for one time round, `decay` the longest of any band.
    static Return of (double wanted, double others, double semitones, int lines, double pass, double decay) noexcept
    {
        Return r;
        if (wanted <= 0.0 || decay >= kNever) return r; // held: nothing may change
        const double all = wanted * wanted + others * others, room = spare (lines, pass, decay) * wanted * wanted / all;
        const double apart = std::clamp (2.0 * std::abs (semitones), 0.0, 1.0);
        r.gain = wanted;
        r.keep = dsp::lerp (1.0 - wanted, std::sqrt (std::max (0.0, 1.0 - std::max (0.0, wanted * wanted - room))), apart);
        return r;
    }
};
} // namespace mr::reverb
