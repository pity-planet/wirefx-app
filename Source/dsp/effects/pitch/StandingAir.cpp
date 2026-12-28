// A sound held still and played on as a synthesizer.
//
// When the pedal says so, or a new note does, the last tenth of a second is looked at once and taken apart into
// its partials. What sounds from then on is not the guitar any more: every partial is an oscillator that keeps
// its strength for as long as the pedal stays down. Because it is oscillators, one chord can slide
// into the next: each finds the nearest one of the new sound and moves there, which no loop of tape can do.
#include "BlockTools.h"

namespace mr::pitch
{
namespace
{
constexpr int kPartials = 64;

// One held sound. Turning pointers, sixty-four at a time; frequencies move in steps of thirty-two samples.
struct alignas (32) Choir
{
    std::array<float, kPartials> re {}, im {}, c {}, s {}, amp {}, want {};
    std::array<double, kPartials> log {}, goal {};          // natural logarithm of the turn per sample
    int count = 0;
    double level = 0.0, aim = 0.0, rate = 0.001;            // of the whole sound
    bool used = false;
    void clear() noexcept { *this = {}; }
    void turn (int k) noexcept { const double w = std::exp (log[(size_t) k]); c[(size_t) k] = (float) std::cos (w); s[(size_t) k] = (float) std::sin (w); }
};
struct Found { double turn, amp, phase; };

class StandingAir : public PitchBlock
{
public:
    enum Param { speed, gliss, dry, effect, mode, press, level };
    enum Mode { latch, momentary, automatic };
    using PitchBlock::PitchBlock;
    double tailSeconds() const noexcept override { return whole (mode) == latch || isOn (press) || value (speed) > 9.9 ? 60.0 : 8.0; }
    void reset() noexcept override
    {
        past_.reset(); picks_.reset(); for (auto& h : choirs_) h.clear(); newest_ = -1; wait_ = -1; down_ = isOn (press); mode_ = whole (mode); step_ = 0;
        for (auto* g : { &dry_, &wet_, &level_ }) g->snap();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i); past_.push ((float) x); const bool picked = picks_.push (x);
            if (whole (mode) != mode_) { mode_ = whole (mode); for (auto& h : choirs_) h.aim = 0.0; wait_ = -1; }
            if (isOn (press) != down_)
            {
                down_ = ! down_;
                if (down_ && mode_ != automatic && picks_.level() > 1.0e-3) grab();
                if (! down_ && mode_ == momentary) for (auto& h : choirs_) { h.aim = 0.0; h.rate = pace (2.5); }
            }
            if (mode_ == automatic && ! down_)
            {
                // A new note is taken when it has filled the window; one that comes sooner starts the wait again.
                if (picked) wait_ = (int) (0.090 * fs());
                else if (wait_ >= 0 && --wait_ < 0 && picks_.level() > 1.0e-3) grab();
            }
            if (step_ == 0) move();
            if (++step_ == kStep) step_ = 0;
            double y = 0.0;
            for (auto& h : choirs_) if (h.used) { h.level += h.rate * (h.aim - h.level); y += h.level * sound (h); }
            const double d = dry_.next(), w = wet_.next(), g = level_.next(); y = roundOff (w * y);
            b.left[i] = (float) (g * (d * b.left[i] + y)); b.right[i] = (float) (g * (d * b.right[i] + y));
        }
        showVoiceDelay (mode_ == automatic ? 0.090 * fs() : 0.0);
    }

private:
    static constexpr int kChoirs = 5, kStep = 32;
    static double roundOff (double x) noexcept { const double a = std::abs (x); return a < 0.8 ? x : std::copysign (0.8 + 0.2 * std::tanh ((a - 0.8) / 0.2), x); }
    static float sound (Choir& h) noexcept
    {
        float y = 0.0f; const int n = (h.count + 7) & ~7;
        for (int k = 0; k < n; ++k)
        {
            const size_t q = (size_t) k; const float a = h.re[q] * h.c[q] - h.im[q] * h.s[q], b = h.re[q] * h.s[q] + h.im[q] * h.c[q];
            h.re[q] = a; h.im[q] = b; h.amp[q] += 0.0006f * (h.want[q] - h.amp[q]); y += h.amp[q] * b;
        }
        return y;
    }
    // Share of the way per sample: Speed as time for fading in, `longer` for the way out.
    double pace (double longer) const noexcept { return 1.0 - std::exp (-1.0 / (0.006 * std::pow (330.0, value (speed) / 10.0) * longer * fs())); }
    void move() noexcept
    {
        const double glide = value (gliss) < 0.05 ? 1.0 : 1.0 - std::exp (-kStep / (0.012 * std::pow (170.0, value (gliss) / 10.0) * fs()));
        for (auto& h : choirs_)
        {
            if (! h.used) continue;
            if (h.aim == 0.0 && h.level < 1.0e-5) { h.clear(); continue; }
            for (int k = 0; k < h.count; ++k)
            {
                const size_t q = (size_t) k; const double way = h.goal[q] - h.log[q];
                if (way != 0.0) { h.log[q] = std::abs (way) < 1.0e-6 ? h.goal[q] : h.log[q] + glide * way; h.turn (k); }
                // The pointers keep their length.
                const float r = 1.5f - 0.5f * (h.re[q] * h.re[q] + h.im[q] * h.im[q]); h.re[q] *= r; h.im[q] *= r;
            }
        }
    }
    void grab() noexcept
    {
        const int n = analyse(); if (n == 0) return;
        const bool slides = value (gliss) >= 0.05 && newest_ >= 0 && choirs_[(size_t) newest_].used && choirs_[(size_t) newest_].aim > 0.0 && mode_ != latch;
        if (slides) { slide (choirs_[(size_t) newest_], n); return; }
        const double keep = mode_ == latch ? std::pow (value (speed) / 10.0, 0.6) : 0.0;
        for (auto& h : choirs_) if (h.used) { h.aim *= keep; if (h.aim < 0.02) h.aim = 0.0; h.rate = mode_ == latch ? 1.0 - std::exp (-1.0 / (0.05 * fs())) : 1.0 - std::exp (-1.0 / (0.012 * fs())); }
        int free = 0; for (int k = 0; k < kChoirs; ++k) { if (! choirs_[(size_t) k].used) { free = k; break; } if (choirs_[(size_t) k].level < choirs_[(size_t) free].level) free = k; }
        auto& h = choirs_[(size_t) free]; h.clear(); h.used = true; h.count = n; h.aim = 1.0; h.level = 0.0; newest_ = free;
        h.rate = mode_ == momentary ? pace (1.0) : 1.0 - std::exp (-1.0 / (0.010 * fs()));
        for (int k = 0; k < n; ++k)
        {
            const auto& f = found_[(size_t) k]; const size_t q = (size_t) k;
            h.log[q] = h.goal[q] = std::log (f.turn); h.amp[q] = h.want[q] = (float) f.amp; h.re[q] = (float) std::cos (f.phase); h.im[q] = (float) std::sin (f.phase); h.turn (k);
        }
        fadeAuto (h);
    }
    // In Auto the held sound dies at the speed of the knob; at its end it stays.
    void fadeAuto (Choir& h) noexcept { decay_ = mode_ == automatic && value (speed) < 9.9; if (decay_) { h.level = 1.0; h.aim = 1.0e-9; h.rate = 1.0 - std::exp (-1.0 / (0.10 * std::pow (80.0, value (speed) / 10.0) * fs())); } }
    // Both sounds in the order of their pitch: the n-th partial of one goes to the partial of the other that lies nearest and is still free.
    void slide (Choir& h, int n) noexcept
    {
        std::array<bool, kPartials> taken {}; const int old = h.count;
        for (int k = 0; k < old; ++k)
        {
            const size_t q = (size_t) k; int best = -1; double near = 1.2;                                    // a little more than an octave and a half
            for (int j = 0; j < n; ++j) if (! taken[(size_t) j]) { const double d = std::abs (std::log (found_[(size_t) j].turn) - h.log[q]); if (d < near) { near = d; best = j; } }
            if (best < 0) { h.want[q] = 0.0f; continue; }
            taken[(size_t) best] = true; h.goal[q] = std::log (found_[(size_t) best].turn); h.want[q] = (float) found_[(size_t) best].amp;
        }
        for (int j = 0; j < n; ++j)
        {
            if (taken[(size_t) j]) continue;
            int k = -1; for (int m = 0; m < old; ++m) if (h.want[(size_t) m] == 0.0f && h.amp[(size_t) m] < 1.0e-5f) { k = m; break; }
            if (k < 0 && h.count < kPartials) k = h.count++;
            if (k < 0) break;
            const auto& f = found_[(size_t) j]; const size_t q = (size_t) k; h.log[q] = h.goal[q] = std::log (f.turn); h.amp[q] = 0.0f; h.want[q] = (float) f.amp; h.re[q] = 1.0f; h.im[q] = 0.0f; h.turn (k);
        }
        h.aim = 1.0; fadeAuto (h);
    }
    // The strongest partials of the last window, strongest first. Their pitch comes from the turn between two looks an eighth of a window apart.
    int analyse() noexcept
    {
        const int back = size_ / 8, half = size_ / 2;
        const auto look = [&] (const float* newest, std::vector<float>& re, std::vector<float>& im) { const float* x = newest - size_ + 1; for (int i = 0; i < size_; ++i) time_[(size_t) i] = x[i] * window_[(size_t) i]; fft_.forward (time_.data(), re.data(), im.data()); };
        look (past_.newest() - back, thenRe_, thenIm_); look (past_.newest(), re_, im_);
        float top = 0.0f; for (int k = 1; k < half; ++k) { const size_t q = (size_t) k; power_[q] = re_[q] * re_[q] + im_[q] * im_[q]; top = std::max (top, power_[q]); }
        int n = 0; const float floor = std::max (top * 2.0e-6f, 1.0e-6f);
        const double scale = 4.0 / size_;                                                       // the window's mean is a half
        for (int k = 2; k < half - 1; ++k)
        {
            const size_t q = (size_t) k; if (power_[q] < floor || power_[q] < power_[q - 1] || power_[q] <= power_[q + 1]) continue;
            const double a = (double) re_[q] * thenRe_[q] + (double) im_[q] * thenIm_[q], c = (double) im_[q] * thenRe_[q] - (double) re_[q] * thenIm_[q];
            double off = std::atan2 (c, a) - 2.0 * kPi * (((long long) k * back) % size_) / size_; off -= 2.0 * kPi * std::round (off / (2.0 * kPi));
            const double w = 2.0 * kPi * k / size_ + off / back; if (w < 2.0 * kPi * 25.0 / fs() || w > 0.9 * kPi) continue;
            // Between two bins the peak looks smaller than it is: a parabola through the logarithms.
            const double l = 0.5 * std::log ((double) power_[q - 1] + 1e-20), m = 0.5 * std::log ((double) power_[q]), r = 0.5 * std::log ((double) power_[q + 1] + 1e-20), bend = l - 2.0 * m + r, d = bend < -1e-9 ? std::clamp (0.5 * (l - r) / bend, -0.5, 0.5) : 0.0;
            const Found f { w, scale * std::exp (m - 0.25 * (l - r) * d), std::atan2 ((double) im_[q], (double) re_[q]) + 0.5 * kPi + w * half };
            int at = std::min (n, kPartials); while (at > 0 && found_[(size_t) at - 1].amp < f.amp) --at;
            if (at >= kPartials) continue;
            for (int j = std::min (n, kPartials - 1); j > at; --j) found_[(size_t) j] = found_[(size_t) j - 1];
            found_[(size_t) at] = f; n = std::min (n + 1, kPartials);
        }
        return n;
    }
    void setUp (int) override
    {
        size_ = 4096 * (fs() > 120000.0 ? 4 : fs() > 60000.0 ? 2 : 1); fft_.prepare (size_); past_.prepare (size_ + size_ / 8 + 64); picks_.prepare (fs()); window_.resize ((size_t) size_);
        for (int i = 0; i < size_; ++i) window_[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / size_));
        time_.assign ((size_t) size_, 0.0f); for (auto* v : { &re_, &im_, &thenRe_, &thenIm_, &power_ }) v->assign ((size_t) size_ / 2 + 1, 0.0f);
        for (auto* g : { &dry_, &wet_, &level_ }) g->prepare (fs(), 12.0);
    }
    void changed (int index) noexcept override
    {
        // Dry is at unity at seven.
        const auto taper = [] (double v) { return v * v / 49.0; }; dry_.set (taper (value (dry))); wet_.set (taper (value (effect))); level_.set (gain (level));
        if (index == speed && mode_ == automatic && newest_ >= 0 && choirs_[(size_t) newest_].used) { auto& h = choirs_[(size_t) newest_]; const double at = h.level; fadeAuto (h); h.level = at; if (! decay_) h.aim = 1.0; }
    }
    History past_; PickDetector picks_; RealFft fft_; std::array<Choir, kChoirs> choirs_; std::array<Found, kPartials> found_ {}; std::vector<float> window_, time_, re_, im_, thenRe_, thenIm_, power_; Glide dry_, wet_, level_;
    int size_ = 4096, newest_ = -1, wait_ = -1, mode_ = 0, step_ = 0; bool down_ = false, decay_ = false;
};
} // namespace

void addStandingAir (Registry& r)
{
    EffectInfo i;
    i.id = "pitch.standing-air"; i.name = "Standing Air"; i.category = "Pitch"; i.reference = "Electro-Harmonix Superego"; i.method = Method::behavioural;
    i.note = "After the maker's manual: Latch stacks what is held, Momentary holds while the pedal is down, Auto takes each new note by itself; Speed / Layer means fading, the strength of older layers or dying away, Gliss slides one held sound into the next. "
             "How the original holds a sound is not published; ours plays up to 64 partials as oscillators. In Latch each press of Pedal takes another sound, and changing the mode lets go. The effects loop is left out; Level is an addition.";
    i.params = { knob ("speed", "Speed / Layer", Unit::none, 0.0f, 10.0f, 5.0f), knob ("gliss", "Gliss", Unit::none, 0.0f, 10.0f, 0.0f), knob ("dry", "Dry", Unit::none, 0.0f, 10.0f, 7.0f), knob ("effect", "Effect", Unit::none, 0.0f, 10.0f, 5.5f),
                 pick ("mode", "Mode", { "Latch", "Momentary", "Auto" }, 2), toggle ("press", "Pedal", false), knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f) };
    addBlock<StandingAir> (r, i);
}
} // namespace mr::pitch
