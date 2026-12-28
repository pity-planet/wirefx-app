// Hung Steel: a sheet of steel, two by one metre and half a millimetre thick, that hangs in a frame. One driver near
// the middle, two pickups, and a damper of glass wool that is moved towards the sheet.
//   Bending waves in thin steel are slow when they are low: 43 m/s at 100 Hz, 430 at 10 kHz. So every bounce
//   opens with a short chirp, treble first. The first forty bounces are places on a chirped line, worked out from the mirror
//   images of the driver in the four edges; the sound that has become dense is carried by 24 lines whose own
//   all-passes keep the same order.
//   in > low cut > transformer > chirp (all-passes, treble first) > 40 images per pickup
//                                                                 > 24 x [ line, chirp, losses ] > two sums
//   Losses: steel gets rid of heat in the same time at all pitches above 500 Hz, the air takes the treble, the damper takes the
//   low and middle notes. The scale is the published one: 5.5 s at 500 Hz with the damper away, 1 s with it close, less than 1 s at 10 kHz always.
#include "IconCells.h"
#include "Networks.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

class HungSteel : public ReverbBlock
{
public:
    enum Param { damper, plate, predelay, lowcut, drive, width, mix, level, trails };
    static constexpr int N = 24, kSteps = 5, kImages = 40, kChirp = 26;
    using ReverbBlock::ReverbBlock;

protected:
    static constexpr double kMs[N] { 23.1, 25.3, 27.7, 29.3, 31.9, 33.7, 35.1, 37.3, 24.1, 26.5, 28.3, 30.7, 32.5, 34.3, 36.1, 38.5, 22.3, 26.9, 29.9, 31.1, 33.1, 35.7, 37.9, 39.3 };
    void build() override
    {
        line_.prepare (0.045 * fs_); way_.prepare (0.14 * fs_); front_.prepare (0.25 * fs_ + 8.0); for (auto& b : bend_) for (auto& s : b) s = 0.0f;
        skip_ = std::max (1, (int) std::lround (fs_ / 48000.0)); for (auto& f : low_) f.prepare (fs_); change_.prepare (fs_); over_.setFactor (2); sway_.prepare (fs_, 0x510E527Fu); gain_.prepare (fs_, 25.0); sway_.pace (3.5);
        for (auto& t : tone_) t[0].highShelf (fs_, 3800.0, 0.6, 2.0);
    }
    void clear() noexcept override
    {
        line_.clear(); way_.clear(); front_.clear(); loss_.clear(); for (auto& b : bend_) for (auto& s : b) s = 0.0f; for (auto& s : pre_) s.fill (0.0f); at_ = 0; for (auto& f : low_) f.clear(); over_.reset(); sway_.reset(); for (auto& t : tone_) for (auto& q : t) q.reset();
    }
    // The three sheets of a studio are never tuned alike.
    void settings (bool now) noexcept override
    {
        change_.ask (choice (plate), now); aim (now); reverb::ReverbBlock::mix (value (mix), dsp::dbToGain (value (level)));
        gain_.set (dsp::dbToGain (value (drive))); if (now) gain_.snap(); side_ = (float) (0.01 * value (width)); wait_.set (0.001 * value (predelay) * fs_ + 3.0, now);
        low_[0].set (value (lowcut), ! atMin (lowcut), now);
    }
    double seconds() const noexcept { return 5.5 * std::pow (1.0 / 5.5, 0.1 * value (damper)); }
    void aim (bool now) noexcept
    {
        constexpr double tension[3] { 1.0, 0.93, 1.09 }, x0[3] { 0.52, 0.47, 0.55 }, y0[3] { 0.53, 0.44, 0.58 };
        const int p = change_.program(); const double t = seconds(), s = tension[p]; double mean = 0.0;
        // 10 kHz: 0.95 s at most. 100 Hz: longer than the middle with the damper away, shorter with it close.
        loss_.corners (fs_, 240.0, 3300.0); const double high = std::min (0.62, 0.62 / t), low = 1.35 - 0.055 * value (damper);
        for (int i = 0; i < N; ++i) { line_.length (i, prime (0.001 * kMs[i] * s * fs_)); const double len = line_.goal (i) + inside(); mean += len / N; loss_.set (i, len, t, low, high); }
        if (now) { line_.jump(); loss_.jump(); }
        // Mirror images of the driver, heard at the pickups: how far, how loud, and which way up. The group runs at 260 m/s in the middle.
        struct Image { double d, g; }; for (int c = 0; c < 2; ++c)
        {
            const double px = c == 0 ? 0.31 : 0.72, py = c == 0 ? 0.62 : 0.37; Image all[99]; int n = 0;
            for (int a = -4; a <= 4; ++a) for (int b = -5; b <= 5; ++b) { const double ix = 2.0 * (a + ((a & 1) ? 1.0 - x0[p] : x0[p])), iy = b + ((b & 1) ? 1.0 - y0[p] : y0[p]), d = std::hypot (ix - 2.0 * px, iy - py); all[n++] = { d, ((a + b) & 1 ? -1.0 : 1.0) / std::sqrt (0.35 + d) }; }
            std::sort (all, all + n, [] (const Image& u, const Image& v) { return u.d < v.d; });
            for (int k = 0; k < kImages; ++k) { const double ms = all[k].d / 0.260 / s; image_[c][k] = std::clamp ((int) (0.001 * ms * fs_) + 1, 1, way_.room()); height_[c][k] = (float) (all[k].g * std::pow (10.0, -3.0 * 0.001 * ms / t) * std::exp (-ms / 24.0)); }
        }
        trim (1.02 * evened (mean / fs_, t)); reverb::ReverbBlock::trails (isOn (trails), 1.5 * t);
        for (int b = 0; b < kBands; ++b) show (b, loss_.decay (0, line_.goal (0) + inside(), kBandHz[b]));
    }
    double inside() const noexcept { return skip_ * kSteps * (1.0 + kBend) / (1.0 - kBend) * 0.55; } // of the all-passes in a line, about the middle of the band
    void tick() noexcept override
    {
        if (change_.tick()) { emptied(); line_.clear(); loss_.clear(); for (auto& b : bend_) for (auto& v : b) v = 0.0f; aim (true); }
        loss_.tick(); sway_.tick(); gain_.tick(); wait_.tick(); for (int i = 0; i < N; ++i) line_.sway (i, 0.9 * sway_.at (i)); line_.tick(); for (auto& f : low_) f.tick();   // a hanging sheet is never quite at rest
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[kGrid], y[kGrid]; for (int i = 0; i < n; ++i) x[i] = y[i] = 0.5f * (l[i] + r[i]); low_[0].process (x, y, n);
        for (int i = 0; i < n; ++i)
        {
            // The transformer and the driver round loud sounds, low ones first.
            const double g = gain_.next(); const float in = (float) (over_.process (g * x[i], [] (double v) { return v / std::sqrt (1.0 + 0.28 * v * v); }) / g);
            front_.write (in); float s = wait_.rests() ? front_.at ((int) wait_.next()) : front_.read (wait_.next());
            // Chirp on the way to the first pickup: all-passes over `skip_` samples whose delay is longest for low notes.
            auto& p = pre_[(size_t) at_]; for (size_t k = 0; k < kChirp; ++k) { const float u = s + kBend * p[k], w = p[k] - kBend * u; p[k] = settled (u); s = w; }
            way_.write (s); float first[2] {}; for (int c = 0; c < 2; ++c) for (int k = 0; k < kImages; ++k) first[c] += height_[c][k] * way_.at (image_[c][k]);
            alignas (32) float v[N]; line_.read (v);
            for (int q = 0; q < kSteps; ++q) { float* const z = bend_[(size_t) (at_ * kSteps + q)].data(); for (int k = 0; k < N; ++k) { const float u = v[k] + kBend * z[k], w = z[k] - kBend * u; z[k] = settled (u); v[k] = w; } }
            loss_.process (v);
            float a = 0.0f, b = 0.0f; for (int k = 0; k < N; ++k) { const float q = ((k * 7) & 4) != 0 ? v[k] : -v[k]; if (k & 1) a += q; else b += q; }
            // Three groups of eight that mix on their own and then hand a third to each other.
            for (int q = 0; q < N; q += 8) hadamard<8> (v + q);
            for (int k = 0; k < 8; ++k) { const float m = 0.6666667f * (v[k] + v[8 + k] + v[16 + k]); v[k] -= m; v[8 + k] -= m; v[16 + k] -= m; }
            alignas (32) float w[N]; for (int k = 0; k < N; ++k) w[k] = v[(k + 3) % N] + ((k * 11) & 2 ? 0.30f : -0.30f) * way_.at (image_[k & 1][(k % 12) + 2]);
            line_.write (w); if (++at_ >= skip_) at_ = 0;
            a = 0.52f * first[0] + 0.27f * a; b = 0.52f * first[1] + 0.27f * b; const float mid = 0.5f * (a + b), side = side_ * 0.5f * (a - b);
            outL[i] = (float) tone_[0][0].process (mid + side); outR[i] = (float) tone_[1][0].process (mid - side);
        }
        change_.process (outL, outR, n);
    }

private:
    static constexpr float kBend = 0.62f;
    Bank<N> line_;
    Losses<N> loss_;
    Line way_, front_;
    std::array<std::array<float, N>, 8 * kSteps> bend_ {};
    std::array<std::array<float, kChirp>, 8> pre_ {};
    std::array<Cut, 1> low_ { Cut (Cut::Kind::low) };
    std::array<std::array<dsp::Biquad, 1>, 2> tone_;
    dsp::Oversampler over_;
    Drift<N> sway_;
    Change change_;
    int image_[2][kImages] {}, skip_ = 1, at_ = 0; Slide wait_; float height_[2][kImages] {}, side_ = 1.0f; Glide gain_;
};
} // namespace

void addHungSteel (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.hung-steel"; i.name = "Hung Steel";
    i.reference = "EMT 140 plate reverb";
    i.note = "From physics and published figures: a sheet of steel of 2 x 1 m and 0.5 mm, the speed of its bending waves, the mirror images of driver and pickups in its edges, losses in heat, air and damper, 5.5 to 1 s at 500 Hz and less than 1 s at 10 kHz. "
             "The dense part is a network with the same losses and the same order of high before low, not a sheet worked out point by point. Plates A, B and C hang and are driven differently; that, the drive and the width are our own.";
    i.params = {
        icon::knob ("damper", "Damper", 5.0f), choices ("plate", "Plate", { "A", "B", "C" }, 0), linear ("predelay", "Pre-Delay", Unit::milliseconds, 0.0f, 250.0f, 0.0f), logParam ("lowcut", "Low Cut", Unit::hertz, 20.0f, 600.0f, 90.0f), linear ("drive", "Drive", Unit::decibel, -12.0f, 18.0f, 0.0f),
        icon::percent ("width", "Width", 100.0f), icon::percent ("mix", "Mix", 31.0f), icon::outLevel(), icon::tailSwitch(),
    };
    addBlock<HungSteel> (r, i);
}
} // namespace mr::reverb
