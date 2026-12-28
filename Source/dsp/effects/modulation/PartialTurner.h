#pragma once
// Detunes a whole chord by a few cents.
//
// The sound is cut into overlapping frames and each frame into its partials: a peak of
// the spectrum with all bins nearer to it than to the next one. To detune a partial
// is to turn it a little further from frame to frame, by the wanted share of the angle
// it has moved by itself. As that angle is measured, not guessed, the pitch is exact,
// and as every bin of a peak gets the same turn, the partial stays in one piece.
//
// A frame is 171 ms long at 48 kHz, enough to tell the lowest strings of a bass apart, but
// only its last 32 ms are played. The window rises slowly and falls quickly to suit, so
// the voices are late by those 32 ms and not by the whole frame. The quick fall lets close
// partials leak into each other. Measured levels waver by 0.8 dB rms in guitar triads and
// by 2.5 dB for strings 20 Hz apart; if 21 ms were played it would be 1.8 and 3.6 dB.

#include "../utility/Fft.h"
#include "../../core/Dsp.h"

namespace mr::modulation
{
class PartialTurner
{
public:
    static constexpr int kVoices = 2;

    // Allocates.
    void prepare (double sampleRate)
    {
        n_ = 8192;
        while (n_ < 0.16 * sampleRate) n_ *= 2;
        played_ = 3 * n_ / 16; hop_ = played_ / 3; centre_ = n_ - played_ / 2;
        fft_.prepare (n_);
        for (auto* v : { &re_, &im_ }) v->assign ((size_t) n_, 0.0f);
        for (auto* h : { &now_, &was_, &to_ }) for (auto& v : *h) v.assign ((size_t) n_ / 2 + 1, 0.0f);
        for (auto& p : past_) p.assign ((size_t) n_, 0.0f);
        for (auto& s : sum_) s.assign ((size_t) played_, 0.0f);
        power_.assign ((size_t) n_ / 2 + 1, 0.0f); before_ = power_;
        for (auto& t : turn_) t.assign ((size_t) n_ / 2 + 1, 0.0);
        next_.assign ((size_t) n_ / 2 + 1, 0.0);
        peaks_.assign ((size_t) n_ / 4, {});

        // Both windows together make a Hann window over what is played. On the way down
        // they share it; on the way up the long one is nearly flat and leaves it to the other.
        in_.resize ((size_t) n_); out_.resize ((size_t) played_);
        const int fall = played_ / 2, rise = n_ - fall;
        for (int i = 0; i < n_; ++i)
            in_[(size_t) i] = (float) (i < rise ? 0.5 - 0.5 * std::cos (dsp::kPi * (i + 0.5) / rise) : std::cos (0.5 * dsp::kPi * (i - rise + 0.5) / fall));
        for (int i = 0; i < played_; ++i)
        {
            const double hann = 0.5 - 0.5 * std::cos (2.0 * dsp::kPi * (i + 0.5) / played_);
            out_[(size_t) i] = (float) (hann / in_[(size_t) (n_ - played_ + i)] / (1.5 * n_)); // three frames overlap to one and a half windows
        }
        reset();
    }

    void reset() noexcept
    {
        for (auto& v : was_) std::fill (v.begin(), v.end(), 0.0f);
        for (auto* v : { &power_, &before_ }) std::fill (v->begin(), v->end(), 0.0f);
        for (auto& p : past_) std::fill (p.begin(), p.end(), 0.0f);
        for (auto& s : sum_) std::fill (s.begin(), s.end(), 0.0f);
        for (auto& t : turn_) std::fill (t.begin(), t.end(), 0.0);
        write_ = 0; count_ = 0; read_ = 0;
    }

    // `ratio` close to one; `left` and `right` are the gains of the voice on either side.
    void set (int voice, double ratio, double left, double right) noexcept { voice_[(size_t) voice] = { ratio, 0.5 * (left + right), 0.5 * (left - right) }; }
    int behind() const noexcept { return played_ - 1; } // samples

    void process (double& l, double& r) noexcept
    {
        past_[0][(size_t) write_] = (float) l; past_[1][(size_t) write_] = (float) r;
        if (++write_ == n_) write_ = 0;
        if (++count_ == hop_) { count_ = 0; frame(); }
        l = sum_[0][(size_t) read_]; r = sum_[1][(size_t) read_];
        sum_[0][(size_t) read_] = sum_[1][(size_t) read_] = 0.0f; // room for the end of the next frame
        if (++read_ == played_) read_ = 0;
    }

private:
    struct Voice { double ratio = 1.0, both = 0.0, apart = 0.0; };
    struct Peak { int bin, first, last; double way; bool struck; }; // way: angle moved since the last frame

    // A spectrum as its positive and its negative frequencies, both counted from zero, so that
    // a loop over a partial runs through memory in one direction.
    enum Part { plusRe, plusIm, minusRe, minusIm };
    using Halves = std::array<std::vector<float>, 4>;

    void frame() noexcept
    {
        // Left is the real part, right the imaginary one: both sides with one transform.
        for (int i = 0, p = write_; i < n_; ++i) { re_[(size_t) i] = past_[0][(size_t) p] * in_[(size_t) i]; im_[(size_t) i] = past_[1][(size_t) p] * in_[(size_t) i]; if (++p == n_) p = 0; }
        fft_.forward (re_.data(), im_.data());
        const size_t half = (size_t) n_ / 2, all = (size_t) n_;
        for (size_t k = 1; k < half; ++k) { now_[plusRe][k] = re_[k]; now_[plusIm][k] = im_[k]; now_[minusRe][k] = re_[all - k]; now_[minusIm][k] = im_[all - k]; }
        const int found = findPeaks();

        std::fill (re_.begin(), re_.end(), 0.0f); std::fill (im_.begin(), im_.end(), 0.0f);
        if (found > 0)
        {
            for (auto& v : to_) std::fill (v.begin(), v.end(), 0.0f);
            for (size_t v = 0; v < kVoices; ++v) turn (voice_[v], turn_[v], found);
            for (size_t k = 1; k < half; ++k) { re_[k] = to_[plusRe][k]; im_[k] = to_[plusIm][k]; re_[all - k] = to_[minusRe][k]; im_[all - k] = to_[minusIm][k]; }
            fft_.forward (im_.data(), re_.data()); // the inverse
        }
        for (int i = 0, p = read_; i < played_; ++i)
        {
            const size_t at = (size_t) (n_ - played_ + i);
            sum_[0][(size_t) p] += re_[at] * out_[(size_t) i]; sum_[1][(size_t) p] += im_[at] * out_[(size_t) i];
            if (++p == played_) p = 0;
        }
        now_.swap (was_); power_.swap (before_);
    }

    int findPeaks() noexcept
    {
        const int top = n_ / 2 - 1;
        float loudest = 0.0f;
        power_[0] = 0.0f;
        const float* a = now_[plusRe].data(); const float* b = now_[plusIm].data(); const float* c = now_[minusRe].data(); const float* d = now_[minusIm].data();
        for (int k = 1; k <= top; ++k) power_[(size_t) k] = a[k] * a[k] + b[k] * b[k] + c[k] * c[k] + d[k] * d[k];
        for (int k = 1; k <= top; ++k) loudest = std::max (loudest, power_[(size_t) k]);
        if (loudest < 1.0e-12f) return 0;
        const float floor = loudest * 1.0e-10f;
        int count = 0, valley = 1;
        for (int k = 1; k <= top && count < (int) peaks_.size(); ++k)
        {
            const float p = power_[(size_t) k];
            if (count > 0 && p < power_[(size_t) valley]) valley = k;
            if (p < floor || p < power_[(size_t) k - 1] || (k > 1 && p < power_[(size_t) k - 2]) || (k < top && p <= power_[(size_t) k + 1]) || (k + 1 < top && p <= power_[(size_t) k + 2])) continue;
            if (count > 0) peaks_[(size_t) count - 1].last = valley - 1;
            peaks_[(size_t) count] = { k, count == 0 ? 1 : valley, top, 0.0, false };
            ++count;
            valley = std::min (k + 1, top);
        }
        for (int i = 0; i < count; ++i)
        {
            Peak& p = peaks_[(size_t) i];
            // Turn from the last frame to this one, of both sides together.
            const size_t k0 = (size_t) p.bin;
            const auto is = [&] (Part part) { return (double) now_[part][k0]; };
            const auto was = [&] (Part part) { return (double) was_[part][k0]; };
            const double x = is (plusRe) * was (plusRe) + is (plusIm) * was (plusIm) + is (minusRe) * was (minusRe) + is (minusIm) * was (minusIm);
            const double y = is (plusIm) * was (plusRe) - is (plusRe) * was (plusIm) - is (minusIm) * was (minusRe) + is (minusRe) * was (minusIm);
            const double expected = 2.0 * dsp::kPi * p.bin * hop_ / n_;
            p.way = expected + std::remainder (std::atan2 (y, x) - expected, 2.0 * dsp::kPi);
            double now = 0.0, then = 0.0;
            for (int k = p.first; k <= p.last; ++k) { now += power_[(size_t) k]; then += before_[(size_t) k]; }
            p.struck = now > 8.0 * then; // a new sound: it starts with the phases it was played with
        }
        return count;
    }

    void turn (const Voice& voice, std::vector<double>& turned, int found) noexcept
    {
        const double more = voice.ratio - 1.0;
        const float both = (float) voice.both, apart = (float) voice.apart;
        const int top = n_ / 2 - 1;
        const bool still = std::abs (more) < 1.0e-7, silent = both == 0.0f && apart == 0.0f;
        for (int i = 0; i < found; ++i)
        {
            const Peak& p = peaks_[(size_t) i];
            // At a ratio of one the turns made so far are taken back.
            double t = p.struck ? 0.0 : (still ? 0.9 * turned[(size_t) p.bin] : turned[(size_t) p.bin] + more * p.way);
            t = std::remainder (t, 2.0 * dsp::kPi);
            for (int k = p.first; k <= p.last; ++k) next_[(size_t) k] = t;
            if (silent) continue;

            // A partial that moves by more than half a bin is moved by whole ones, and turned for
            // the rest. The middle of what is played is where the turn has to be right.
            const int by = (int) std::lround (more * p.way * n_ / (2.0 * dsp::kPi * hop_));
            const double angle = t - std::remainder (2.0 * dsp::kPi * by * ((double) centre_ / n_), 2.0 * dsp::kPi);
            const int first = std::max (p.first, 1 - by), count = std::min (p.last, top - by) - first + 1;
            if (count > 0) move (count, (size_t) first, (size_t) (first + by), (float) std::cos (angle), (float) std::sin (angle), both, apart);
        }
        turned.swap (next_);
    }

    // Adds `count` bins from `from` on, turned by an angle, to those from `to` on. The negative
    // frequencies turn the other way.
    void move (int count, size_t from, size_t to, float c, float s, float both, float apart) noexcept
    {
        const float* __restrict ar = now_[plusRe].data() + from;  const float* __restrict ai = now_[plusIm].data() + from;
        const float* __restrict br = now_[minusRe].data() + from; const float* __restrict bi = now_[minusIm].data() + from;
        float* __restrict pr = to_[plusRe].data() + to;  float* __restrict pi = to_[plusIm].data() + to;
        float* __restrict nr = to_[minusRe].data() + to; float* __restrict ni = to_[minusIm].data() + to;
        for (int k = 0; k < count; ++k)
        {
            const float xr = ar[k] * c - ai[k] * s, xi = ar[k] * s + ai[k] * c, yr = br[k] * c + bi[k] * s, yi = bi[k] * c - br[k] * s;
            pr[k] += both * xr + apart * yr; pi[k] += both * xi - apart * yi;
            nr[k] += both * yr + apart * xr; ni[k] += both * yi - apart * xi;
        }
    }

    int n_ = 8192, played_ = 1536, hop_ = 512, centre_ = 7424, write_ = 0, count_ = 0, read_ = 0;
    utility::Fft fft_;
    std::array<Voice, kVoices> voice_;
    std::array<std::vector<float>, 2> past_, sum_;
    std::vector<float> in_, out_, re_, im_, power_, before_;
    Halves now_, was_, to_;
    std::array<std::vector<double>, kVoices> turn_;
    std::vector<double> next_;
    std::vector<Peak> peaks_;
};
} // namespace mr::modulation
