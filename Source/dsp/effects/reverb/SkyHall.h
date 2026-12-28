#pragma once
// Hall of Weather Map: a building in which every tone goes ways of its own.
//
// The sound is taken apart into bands of 94 Hz, 750 times a second, and it stays apart for as long as the tail lasts. In
// every band there are twelve ways through the hall, as long as the walls, the balconies and the diagonals of a shoe box
// are far from each other, but a little longer or shorter from band to band. So a hand clap does not come back as a clap:
// its lows, its middle and its highs come back one by one, and what is left is a cloud without a flutter.
//   At the end of a way sit no filters: a band knows its pitch and so just what it has lost, and the decay is met band by band.
//   What arrives is dealt out by a Fourier matrix of twelve: every way hears all others equally loud, each in another phase. Only
//   parts of a spectrum, which have a phase, can be mixed like that; a sample could not.
//   Walls that move turn the phase of a band by as much as the longer way would. No line is read between two samples,
//   nothing is lost by it, and so Infinite is infinite.
//
//   in > 12 rising taps > (stir) > bands > 12 ways > loss, turn > Fourier matrix > back        out: two ears a quarter circle apart > bands put together > Mid
//
// Concert: 48 x 23 x 18 m. Arena: the same ways, but 84 x 40 x 31 m. Measures, ways and scatter are our own.
#include "../utility/Fft.h"
#include "SkyParts.h"

namespace mr::reverb::sky
{
class Hall final : public Machine
{
public:
    static constexpr int kRow = 12, kWays = 12;
    void prepare (double fs) override
    {
        fs_ = fs; hop_ = 64 * std::max (1, (int) std::lround (fs / 48000.0)); wide_ = 8 * hop_; fourier_.prepare (wide_); pace_ = fs / hop_; const double each = fs / wide_; bands_ = std::min (wide_ / 2 - 1, (int) std::ceil (14000.0 / each)) + 1;
        window_.resize ((size_t) wide_); for (int i = 0; i < wide_; ++i) { const double a = 2.0 * kPi * i / wide_; window_[(size_t) i] = (float) (0.42 - 0.5 * std::cos (a) + 0.08 * std::cos (2.0 * a)); }
        for (auto* v : { &in_[0], &in_[1], &out_[0], &out_[1], &re_, &im_ }) v->assign ((size_t) wide_, 0.0f);
        const size_t all = (size_t) (bands_ * kWays); size_t n = 64; while ((double) n < 0.001 * kMs[kWays - 1] * kArena * (1.0 + kScatter) * pace_ + 4.0) n <<= 1; mask_ = (uint32_t) n - 1; for (auto& m : store_) m.assign (n * all, 0.0f);
        for (auto* v : { &now_, &want_, &turnRe_, &turnIm_, &earRe_[0], &earRe_[1], &earIm_[0], &earIm_[1] }) v->assign (all, 0.0f); for (auto& w : way_) w.assign (all, 8);
        dsp::Noise dice (0x3C6EF372u);
        for (int k = 0; k < bands_; ++k)
        {
            for (int i = 0; i < kWays; ++i)
            {
                // The lowest band is real, so there a turn can only be a sign.
                const size_t at = (size_t) (k * kWays + i); const double turn = k == 0 ? 0.0 : kPi * dice.next(), ear = k == 0 ? (dice.next() > 0.0 ? kPi : 0.0) : kPi * dice.next(), other = ear + 2.0 * kPi * i * (k == 0 ? 6 : 5) / kWays, far = k < 2 ? 0.0 : kScatter * dice.next();
                turnRe_[at] = (float) std::cos (turn); turnIm_[at] = (float) std::sin (turn); earRe_[0][at] = (float) std::cos (ear); earIm_[0][at] = (float) std::sin (ear); earRe_[1][at] = (float) std::cos (other); earIm_[1][at] = (float) std::sin (other);
                for (int s = 0; s < 2; ++s) { int far2 = std::max (4, (int) std::lround (0.001 * kMs[i] * (s == 0 ? 1.0 : kArena) * (1.0 + far) * pace_)); for (int j = 0; j < i; ++j) if (way_[s][(size_t) (k * kWays + j)] == far2) { ++far2; j = -1; } way_[s][at] = std::min (far2, (int) mask_ - 1); }
            }
        }
        stir_.prepare (fs); drift_.prepare (fs, 0x3C6EF372u); voice_.prepare (fs, 30.0);
        for (int c = 0; c < 2; ++c) { front_[c].prepare (0.26 * fs); mid_[(size_t) c].set (fs, 850.0, 0.7); }
        for (int s = 0; s < 2; ++s) for (int c = 0; c < 2; ++c) for (int k = 0; k < kRow; ++k)
        {
            const double x = (k + 1.0) / kRow, span = s == 0 ? 0.068 : 0.175;
            row_[s][c][k] = { std::max (1, (int) (span * fs * std::pow (x, 0.8) * (1.0 + 0.05 * std::sin (5.1 * k + 2.4 * c)))), (float) ((std::sin (4.7 * k + 1.9 * c) > 0.0 ? 0.55 : -0.55) * std::sin (kPi * std::pow (x, 0.75) * 0.93)), 0 };
        }
    }
    // The memory of the ways is not wiped, that would take a millisecond: what is older than this moment is not read any more.
    void clear() noexcept override { frames_ = 0; at_ = place_ = 0; for (auto* v : { &in_[0], &in_[1], &out_[0], &out_[1] }) std::fill (v->begin(), v->end(), 0.0f); stir_.clear(); drift_.reset(); for (int c = 0; c < 2; ++c) { front_[c].clear(); mid_[(size_t) c].reset(); } }
    void aim (const Dials& d, bool now) noexcept override
    {
        size_ = d.size; seconds_ = d.hold ? kNever : d.seconds; low_ = 1.12 * bassOf (d.low); high_ = trebleOf (d.tone, 0.13, 0.80); above_ = d.size == 0 ? 3000.0 : 2300.0; stale_ = true;
        voice_.set ((dsp::dbToGain (9.0 * d.mid) - 1.0) / 0.7); sway_ = std::min (1.0, 2.0 * d.mod) * 0.0009; drift_.pace (0.9); stir_.set (d.mod, now); if (now) { voice_.snap(); lose(); now_ = want_; moves_ = false; }
    }
    void tick() noexcept override { drift_.tick(); stir_.tick(); voice_.tick(); }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            front_[0].write (l[i]); front_[1].write (r[i]); float in[2] {}; for (int c = 0; c < 2; ++c) for (const auto& w : row_[size_][c]) in[c] += w.tall * front_[c].at (w.at);
            const float first[2] { in[0], in[1] }, m = voice_.next(); stir_.run (in[0], in[1]); float* const out[2] { outL + i, outR + i };
            for (size_t c = 0; c < 2; ++c)
            {
                in_[c][(size_t) place_] = in[c]; float& ready = out_[c][(size_t) place_]; const float x = 0.30f * first[c] + full (ready); ready = 0.0f; *out[c] = x + m * (float) mid_[c].process (x).band;
            }
            place_ = (place_ + 1) & (wide_ - 1); if (++at_ >= hop_) { at_ = 0; frame(); }
        }
    }
    double gain() const noexcept override { return (size_ == 0 ? 2.0 : 2.9) * std::pow (icon::evened (0.103 * (size_ == 0 ? 1.0 : kArena), seconds_), 1.45); }
    double lasts() const noexcept override { return seconds_ * 1.75; }
    double shown (double hz) const noexcept override { return fades (hz); }

private:
    static constexpr double kArena = 1.75, kScatter = 0.16;
    // 18, 23 and 48 m, the four diagonals, and five shorter ways past balconies and stage, in ms.
    static constexpr double kMs[kWays] { 52.0, 60.0, 67.0, 75.0, 85.0, 94.0, 105.0, 118.0, 129.0, 140.0, 152.0, 164.0 };

    // Seconds for 60 dB at a pitch: the losses of bass, middle and treble add up.
    double fades (double hz) const noexcept { if (seconds_ >= kNever) return kNever; const double l = hz / 230.0, h = hz / above_; return seconds_ / (1.0 + (1.0 / low_ - 1.0) / (1.0 + l * l) + (1.0 / high_ - 1.0) * h * h / (1.0 + h * h)); }
    void lose() noexcept
    {
        stale_ = false; moves_ = true; const double each = fs_ / wide_;
        for (int k = 0; k < bands_; ++k) { const double t = fades (std::max (60.0, k * each)), by = t >= kNever ? 0.0 : -3.0 * std::log (10.0) / (t * pace_); for (int i = 0; i < kWays; ++i) { const size_t at = (size_t) (k * kWays + i); want_[at] = by == 0.0 ? 1.0f : (float) std::exp (by * way_[size_][at]); } }
    }
    // Once per hop: one spectrum in, one step of all ways, one spectrum out.
    void frame() noexcept
    {
        if (stale_) lose(); if (moves_) { float most = 0.0f; for (size_t i = 0; i < now_.size(); ++i) { const float d = want_[i] - now_[i]; now_[i] += 0.12f * d; most = std::max (most, std::abs (d)); } if (most < 1.0e-6f) { now_ = want_; moves_ = false; } }
        const int half = wide_ - place_; const float in = 2.0f / (0.42f * (float) wide_); for (int i = 0; i < wide_; ++i) { const size_t p = (size_t) (i < half ? place_ + i : i - half); re_[(size_t) i] = in * window_[(size_t) i] * in_[0][p]; im_[(size_t) i] = in * window_[(size_t) i] * in_[1][p]; }
        fourier_.forward (re_.data(), im_.data());
        // A longer way is a turn of phase, the faster the higher the band. It goes on from band to band by the same step.
        float stepRe[kWays], stepIm[kWays], rotRe[kWays], rotIm[kWays]; for (int i = 0; i < kWays; ++i) { const double a = -2.0 * kPi * fs_ / wide_ * sway_ * drift_.at (i); stepRe[i] = (float) std::cos (a); stepIm[i] = (float) std::sin (a); rotRe[i] = 1.0f; rotIm[i] = 0.0f; }
        const size_t each = (size_t) (bands_ * kWays); const uint32_t t = frames_ & mask_; const bool young = frames_ <= mask_; float* const toRe = store_[0].data() + each * t; float* const toIm = store_[1].data() + each * t;
        for (int k = 0; k < bands_; ++k)
        {
            const size_t at = (size_t) (k * kWays), a = (size_t) k, b = (size_t) ((wide_ - k) & (wide_ - 1)); const int* const way = way_[size_].data() + at;
            // Two real sounds went through one transform.
            const float side[2][2] { { 0.5f * (re_[a] + re_[b]), 0.5f * (im_[a] - im_[b]) }, { 0.5f * (im_[a] + im_[b]), 0.5f * (re_[b] - re_[a]) } };
            float vr[kWays], vi[kWays]; for (int i = 0; i < kWays; ++i) { const size_t from = each * ((t - (uint32_t) way[i]) & mask_) + at + (size_t) i; const bool there = ! young || (uint32_t) way[i] <= frames_; vr[i] = there ? store_[0][from] : 0.0f; vi[i] = there ? store_[1][from] : 0.0f; }
            const float *g = now_.data() + at, *tr = turnRe_.data() + at, *ti = turnIm_.data() + at;
            for (int i = 0; i < kWays; ++i) { const float cr = g[i] * (tr[i] * rotRe[i] - ti[i] * rotIm[i]), ci = g[i] * (tr[i] * rotIm[i] + ti[i] * rotRe[i]), x = vr[i], y = vi[i]; vr[i] = x * cr - y * ci; vi[i] = x * ci + y * cr; }
            float ear[2][2] {}; for (size_t c = 0; c < 2; ++c) { const float *er = earRe_[c].data() + at, *ei = earIm_[c].data() + at; for (int i = 0; i < kWays; ++i) { ear[c][0] += vr[i] * er[i] - vi[i] * ei[i]; ear[c][1] += vr[i] * ei[i] + vi[i] * er[i]; } }
            if (k > 0) deal (vr, vi); else { float sum = 0.0f; for (float x : vr) sum += x; for (float& x : vr) x -= sum / 6.0f; }
            for (int i = 0; i < kWays; ++i) { const float s = i & 2 ? -0.5f : 0.5f; vr[i] += s * side[i & 1][0]; vi[i] += s * side[i & 1][1]; }
            // Held for ever and played into for ever, a band ends at about twice full scale.
            for (int i = 0; i < kWays; ++i) { const float p = vr[i] * vr[i] + vi[i] * vi[i], most = p > 4.0f ? 2.0f / std::sqrt (p) : 1.0f; toRe[at + (size_t) i] = settled (most * vr[i]); toIm[at + (size_t) i] = settled (most * vi[i]); }
            for (int i = 0; i < kWays; ++i) { const float x = rotRe[i]; rotRe[i] = x * stepRe[i] - rotIm[i] * stepIm[i]; rotIm[i] = x * stepIm[i] + rotIm[i] * stepRe[i]; }
            // Both ears again as one complex sound.
            re_[a] = ear[0][0] - ear[1][1]; im_[a] = ear[0][1] + ear[1][0]; if (b != a) { re_[b] = ear[0][0] + ear[1][1]; im_[b] = ear[1][0] - ear[0][1]; }
        }
        for (int k = bands_; k <= wide_ - bands_; ++k) re_[(size_t) k] = im_[(size_t) k] = 0.0f;
        fourier_.forward (im_.data(), re_.data()); constexpr float out = 0.42f / (2.0f * 8.0f * 0.3046f); for (int i = 0; i < wide_; ++i) { const size_t p = (size_t) (i < half ? place_ + i : i - half); out_[0][p] += out * window_[(size_t) i] * re_[(size_t) i]; out_[1][p] += out * window_[(size_t) i] * im_[(size_t) i]; }
        if (++frames_ == 0x80000000u) frames_ = 0x40000000u;
    }
    // The Fourier matrix of twelve, as threes and fours. It neither makes nor takes anything.
    static void deal (float* __restrict re, float* __restrict im) noexcept
    {
        constexpr float s = 0.8660254f, even = 0.28867513f;
        for (int c = 0; c < 4; ++c)
        {
            const float ar = re[c], ai = im[c], pr = re[c + 4] + re[c + 8], pi = im[c + 4] + im[c + 8], qr = s * (re[c + 4] - re[c + 8]), qi = s * (im[c + 4] - im[c + 8]), mr = ar - 0.5f * pr, mi = ai - 0.5f * pi;
            re[c] = ar + pr; im[c] = ai + pi; re[c + 4] = mr + qi; im[c + 4] = mi - qr; re[c + 8] = mr - qi; im[c + 8] = mi + qr;
        }
        for (int r = 0; r < 12; r += 4)
        {
            float* const x = re + r; float* const y = im + r; const float pr = x[0] + x[2], pi = y[0] + y[2], qr = x[0] - x[2], qi = y[0] - y[2], ur = x[1] + x[3], ui = y[1] + y[3], wr = x[1] - x[3], wi = y[1] - y[3];
            x[0] = even * (pr + ur); y[0] = even * (pi + ui); x[2] = even * (pr - ur); y[2] = even * (pi - ui); x[1] = even * (qr + wi); y[1] = even * (qi - wr); x[3] = even * (qr - wi); y[3] = even * (qi + wr);
        }
    }

    utility::Fft fourier_; std::vector<float> window_, in_[2], out_[2], re_, im_, store_[2], now_, want_, turnRe_, turnIm_, earRe_[2], earIm_[2]; std::vector<int> way_[2];
    Stir stir_; Drift<kWays> drift_; Line front_[2]; Wall row_[2][2][kRow] {}; std::array<dsp::Svf, 2> mid_; Glide voice_;
    double fs_ = 48000.0, pace_ = 750.0, seconds_ = 3.0, low_ = 1.0, high_ = 0.5, above_ = 3000.0, sway_ = 0.0; uint32_t mask_ = 63, frames_ = 0; int hop_ = 64, wide_ = 512, bands_ = 151, size_ = 0, at_ = 0, place_ = 0; bool stale_ = false, moves_ = false;
};
} // namespace mr::reverb::sky
