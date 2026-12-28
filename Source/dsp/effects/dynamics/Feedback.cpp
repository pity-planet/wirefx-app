// Two ways to make a note feed back: a held single note with its octave, and a
// harmonic picked from a chord. Both add a synthetic tone to the direct signal.
#include "DynamicsDsp.h"

#include <complex>

namespace mr::dynamics
{
namespace
{
inline double cents (double a, double b) noexcept { return 1200.0 * std::log2 (a / b); }

// --- single notes ---------------------------------------------------------------------------
// Running normalised autocorrelation at about 12 kHz. Every lag forgets at the same
// rate, so the work is the same in every sample.
class NoteTracker
{
public:
    static constexpr double kLowest = 40.0, kHighest = 1200.0;

    void prepare (double fs)
    {
        every_ = std::max (1, (int) std::lround (fs / 12000.0));
        rate_ = fs / every_;
        for (auto& f : smooth_) f.lowpass (fs, 1800.0, kButterworth);
        lags_ = (int) std::ceil (rate_ / kLowest) + 2;
        shortest_ = std::max (3, (int) std::floor (rate_ / (kHighest * 1.05)));
        past_.assign ((size_t) (2 * lags_), 0.0f);
        product_.assign ((size_t) lags_, 0.0f); power_.assign ((size_t) lags_, 0.0f); score_.assign ((size_t) lags_, 0.0f);
        forget_ = (float) std::exp (-1.0 / (0.020 * rate_));
        reset();
    }
    void reset() noexcept
    {
        for (auto& f : smooth_) f.reset();
        for (auto* v : { &past_, &product_, &power_, &score_ }) std::fill (v->begin(), v->end(), 0.0f);
        at_ = count_ = scan_ = 0; hz_ = 0.0; clear_ = 0.0;
    }
    // True when a new estimate is there, every four milliseconds or so.
    bool push (double x) noexcept
    {
        const double y = smooth_[1].process (smooth_[0].process (x));
        if (++count_ < every_) return false;
        count_ = 0;
        at_ = at_ == 0 ? lags_ - 1 : at_ - 1;                 // newest first, twice, so that all lags lie in a row
        const float v = std::abs (y) < 1.0e-9 ? 0.0f : (float) y;
        past_[(size_t) at_] = past_[(size_t) (at_ + lags_)] = v;
        const float* p = past_.data() + at_; float* a = product_.data(); float* b = power_.data();
        const float f = forget_, vv = v * v;
        for (int k = 0; k < lags_; ++k) { a[k] = f * a[k] + v * p[k]; b[k] = f * b[k] + vv + p[k] * p[k]; }
        if (++scan_ < (int) (0.004 * rate_)) return false;
        scan_ = 0;
        estimate();
        return true;
    }
    double hz() const noexcept    { return hz_; }             // 0 when there is no clear pitch
    double clear() const noexcept { return clear_; }

private:
    double top (int k, double& height) const noexcept
    {
        const double a = score_[(size_t) k - 1], b = score_[(size_t) k], c = score_[(size_t) k + 1], d = a - 2.0 * b + c;
        const double x = d < 0.0 ? std::clamp (0.5 * (a - c) / d, -0.5, 0.5) : 0.0;
        height = b - 0.25 * (a - c) * x;
        return k + x;
    }
    void estimate() noexcept
    {
        hz_ = 0.0; clear_ = 0.0;
        if (power_[0] < 1.0e-8f) return;
        for (int k = 0; k < lags_; ++k) score_[(size_t) k] = power_[(size_t) k] > 0.0f ? 2.0f * product_[(size_t) k] / power_[(size_t) k] : 0.0f;
        // Peaks after the first zero crossing; the first one that is nearly as high as the highest is the period.
        int from = 1;
        while (from < lags_ - 1 && score_[(size_t) from] > 0.0f) ++from;
        from = std::max (from, shortest_);
        double best = 0.0, h;
        for (int k = from; k + 1 < lags_; ++k) if (isPeak (k)) { top (k, h); best = std::max (best, h); }
        if (best < 0.75) return;
        double lag = 0.0;
        for (int k = from; k + 1 < lags_; ++k) if (isPeak (k)) { const double x = top (k, h); if (h > 0.93 * best) { lag = x; clear_ = h; break; } }
        if (lag <= 0.0) return;
        // Later repetitions of the period divide the error of the peak's position.
        const double first = lag;
        for (int n = 2; (n + 0.1) * first < lags_ - 2; ++n)
        {
            const int near = (int) std::lround (n * lag);
            int k = near;
            for (int q = std::max (near - 2, 1); q <= std::min (near + 2, lags_ - 2); ++q) if (score_[(size_t) q] > score_[(size_t) k]) k = q;
            if (! isPeak (k)) break;
            const double x = top (k, h);
            if (h < 0.85 * best) break;
            lag = x / n;
        }
        const double f = rate_ / lag;
        hz_ = f >= kLowest && f <= kHighest ? f : 0.0;
    }
    bool isPeak (int k) const noexcept { return score_[(size_t) k] > 0.0f && score_[(size_t) k] >= score_[(size_t) k - 1] && score_[(size_t) k] > score_[(size_t) k + 1]; }

    dsp::Biquad smooth_[2];
    std::vector<float> past_, product_, power_, score_;
    double rate_ = 12000.0, hz_ = 0.0, clear_ = 0.0;
    float forget_ = 0.99f;
    int every_ = 4, lags_ = 302, shortest_ = 9, at_ = 0, count_ = 0, scan_ = 0;
};

// Amplitude that reaches 90 % of its goal in the rise time and falls in its own.
class Bloom
{
public:
    void rise (double fs, double seconds) noexcept { up_ = 1.0 - std::exp (-2.302585 / (std::max (seconds, 0.001) * fs)); }
    void fall (double fs, double seconds) noexcept { down_ = 1.0 - std::exp (-4.605170 / (std::max (seconds, 0.001) * fs)); }  // to -40 dB
    void reset() noexcept                          { v_ = 0.0; }
    double next (bool on) noexcept                 { v_ += on ? up_ * (1.0 - v_) : -down_ * v_; if (! on && v_ < 1.0e-5) v_ = 0.0; return v_; }
    double value() const noexcept                  { return v_; }
private:
    double up_ = 0.001, down_ = 0.001, v_ = 0.0;
};

class HeldNote final : public DynBlock
{
public:
    enum Param { trigger, mode, depth, rise, octRise, feedback, octFeedback, vibRate, vibDepth };
    explicit HeldNote (const EffectInfo& info) : DynBlock (info, "Feedback") {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        tracker_.prepare (fs);
        vibrato_.prepare (fs);
        for (auto* g : { &gain_[0], &gain_[1], &bend_ }) g->prepare (fs, 30.0);
        for (auto& b : bloom_) b.fall (fs, 0.2);
        duck_.prepare (fs, 12.0);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        tracker_.reset(); vibrato_.reset();
        for (auto* g : { &gain_[0], &gain_[1], &bend_ }) g->snap();
        for (int v = 0; v < 2; ++v) { bloom_[v].reset(); phase_[v] = 0.0; ring_[v].reset(); level_[v].prepare (fs_); level_[v].set (2.0, 60.0); lift_[v] = 0.0; }
        pitch_ = candidate_ = heard_ = 0.0; steady_ = lost_ = 0.0; changing_ = 0.0;
        duck_.set (1.0); duck_.snap();
        show (-100.0);
    }
    double tailSeconds() const noexcept override { return 0.5; }

    void process (Block& b) noexcept override
    {
        const double tick = 1.0 / fs_;
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double in = 0.5 * ((double) b.left[i] + b.right[i]);
            if (tracker_.push (in)) listen (tracker_.hz());
            steady_ += tick; lost_ += tick;

            const bool sounding = on_ && pitch_ > 0.0 && lost_ < kLost;
            const double wobble = std::exp2 (bend_.next() * vibrato_.next() / 1200.0);
            const double dip = duck_.next();
            if (changing_ > 0.0 && (changing_ -= tick) <= 0.0) take();
            double y = 0.0;
            for (int v = 0; v < 2; ++v)
            {
                const double a = bloom_[v].next (sounding && changing_ <= 0.0) * gain_[v].next() * dip;
                if (a < 1.0e-7) { if (! sounding) lift_[v] = 0.0; continue; }
                const double f = pitch_ * (v + 1) * wobble;
                if (osc_)
                {
                    // Sine with a little second and third harmonic.
                    phase_[v] += f * tick; phase_[v] -= std::floor (phase_[v]);
                    const double w = 2.0 * kPi * phase_[v];
                    y += a * (std::sin (w) + 0.10 * std::sin (2.0 * w) + 0.05 * std::sin (3.0 * w));
                }
                else
                {
                    // A string of its own: a narrow resonator that the guitar keeps going. The level loop
                    // turns it up only as far as Depth allows, so it cannot run away.
                    ring_[v].set (fs_, std::min (f, 0.4 * fs_), quality_);
                    const double r = ring_[v].process (in).band / quality_, e = level_[v].process (std::abs (r));
                    const double wanted = std::min (1.0 / (e + 1.0e-6), most_);
                    lift_[v] += (wanted < lift_[v] ? 0.004 : 0.0006) * 48000.0 * tick * (wanted - lift_[v]);
                    y += a * std::clamp (0.9 * lift_[v] * r, -1.0, 1.0);
                }
            }
            b.left[i] = toFloat (b.left[i] + y); b.right[i] = toFloat (b.right[i] + y);
        }
        show (std::max (-100.0, toDb (bloom_[0].value() * gain_[0].value())));
    }

protected:
    void update (int index) noexcept override
    {
        const auto seconds = [] (double percent) { return 0.05 * std::pow (100.0, 0.01 * percent); };
        switch (index)
        {
            case trigger:     on_ = isOn (trigger); if (on_ && bloom_[0].value() < 0.01) { pitch_ = 0.0; steady_ = 0.0; } break;
            case mode:        osc_ = choice (mode) == 1; break;
            case depth:
                // How readily the resonator builds; for the oscillators, how sure of the pitch they have to be.
                quality_ = 15.0 * std::pow (20.0, 0.01 * value (depth));
                most_ = 4.0 * std::pow (100.0, 0.01 * value (depth));
                settle_ = 0.30 * std::pow (0.0711, 0.01 * value (depth));   // 300 to 21 ms, 80 ms in the middle
                break;
            case rise:        bloom_[0].rise (fs_, seconds (value (rise))); break;
            case octRise:     bloom_[1].rise (fs_, seconds (value (octRise))); break;
            case feedback:    gain_[0].set (loud (value (feedback))); break;
            case octFeedback: gain_[1].set (loud (value (octFeedback))); break;
            case vibRate:     vibrato_.setRate (0.5 * std::pow (20.0, 0.01 * value (vibRate))); break;
            case vibDepth:    bend_.set (0.5 * value (vibDepth)); break;
            default:          break;
        }
    }

private:
    static constexpr double kLost = 1.5;                      // seconds without a pitch before it lets go
    static double loud (double percent) noexcept { const double k = 0.01 * percent; return 0.25 * k * std::sqrt (k); }

    void listen (double hz) noexcept
    {
        if (hz <= 0.0) { candidate_ = 0.0; return; }
        if (candidate_ <= 0.0 || std::abs (cents (hz, candidate_)) > 20.0) { candidate_ = hz; heard_ = 1.0; steady_ = 0.0; }
        else { heard_ = std::min (heard_ + 1.0, 60.0); candidate_ += (hz - candidate_) / heard_; }
        if (steady_ < settle_) return;
        lost_ = 0.0;
        if (pitch_ <= 0.0) { if (on_) { pitch_ = candidate_; phase_[0] = phase_[1] = 0.0; } }
        else if (std::abs (cents (candidate_, pitch_)) > 60.0) { if (changing_ <= 0.0) { changing_ = 0.06; duck_.set (0.0); } }
        else pitch_ = candidate_;                             // the average settles while the note holds
    }
    void take() noexcept
    {
        changing_ = 0.0; duck_.set (1.0);
        if (candidate_ > 0.0) pitch_ = candidate_;
        for (int v = 0; v < 2; ++v) { bloom_[v].reset(); ring_[v].reset(); lift_[v] = 0.0; }
    }

    double fs_ = 48000.0;
    NoteTracker tracker_;
    dsp::Lfo vibrato_;
    Bloom bloom_[2];
    Glide gain_[2], bend_, duck_;
    dsp::Svf ring_[2];
    dsp::Envelope level_[2];
    double phase_[2] {}, lift_[2] {}, pitch_ = 0.0, candidate_ = 0.0, heard_ = 0.0, steady_ = 0.0, lost_ = 0.0, changing_ = 0.0;
    double quality_ = 60.0, most_ = 40.0, settle_ = 0.08;
    bool on_ = false, osc_ = true;
};

// --- chords ------------------------------------------------------------------------------------
// Spectrum of the last 170 ms at about 6 kHz: which partials are there, how loud, how high.
class ChordEar
{
public:
    static constexpr int kSize = 1024;
    struct Partial { double hz = 0.0, amp = 0.0; };

    void prepare (double fs)
    {
        every_ = std::max (1, (int) std::lround (fs / 6000.0));
        rate_ = fs / every_;
        for (auto& f : smooth_) f.lowpass (fs, 2200.0, kButterworth);
        ring_.assign (kSize, 0.0f);
        window_.resize (kSize); work_.resize (kSize); turn_.resize (kSize / 2); level_.resize (kSize / 2 + 1);
        for (int i = 0; i < kSize; ++i) window_[(size_t) i] = (0.5 - 0.5 * std::cos (2.0 * kPi * i / kSize)) * 4.0 / kSize;
        for (int i = 0; i < kSize / 2; ++i) turn_[(size_t) i] = std::polar (1.0, -2.0 * kPi * i / kSize);
        hop_ = std::max (1, (int) std::lround (0.005 * rate_));
        reset();
    }
    void reset() noexcept { for (auto& f : smooth_) f.reset(); std::fill (ring_.begin(), ring_.end(), 0.0f); at_ = count_ = wait_ = found_ = 0; }
    bool push (double x) noexcept
    {
        const double y = smooth_[1].process (smooth_[0].process (x));
        if (++count_ < every_) return false;
        count_ = 0;
        ring_[(size_t) at_] = (float) y;
        at_ = (at_ + 1) & (kSize - 1);
        if (++wait_ < hop_) return false;
        wait_ = 0;
        analyse();
        return true;
    }
    // Fundamental of the lowest or of the loudest group of partials, 0 when there is none.
    double reference (bool loudest) const noexcept
    {
        if (found_ == 0) return 0.0;
        double top = 0.0;
        for (int i = 0; i < found_; ++i) top = std::max (top, partials_[(size_t) i].amp);
        if (! loudest)
        {
            for (int i = 0; i < found_; ++i) if (partials_[(size_t) i].amp > 0.08 * top) return partials_[(size_t) i].hz;
            return 0.0;
        }
        double best = 0.0, hz = 0.0;
        for (int i = 0; i < found_; ++i)
        {
            const auto& p = partials_[(size_t) i];
            if (p.amp < 0.08 * top || p.hz > 1500.0) continue;
            double sum = 0.0;
            for (int k = 0; k < found_; ++k)
            {
                const double n = partials_[(size_t) k].hz / p.hz, whole = std::round (n);
                if (whole >= 1.0 && whole <= 8.0 && std::abs (n - whole) < 0.03 * whole) sum += partials_[(size_t) k].amp / (whole * whole);
            }
            if (sum > best) { best = sum; hz = p.hz; }
        }
        return hz;
    }

private:
    void analyse() noexcept
    {
        for (int i = 0; i < kSize; ++i)
        {
            // In bit-reversed order straight away.
            unsigned r = 0; for (unsigned v = (unsigned) i, k = 0; k < 10; ++k, v >>= 1) r = (r << 1) | (v & 1u);
            work_[r] = ring_[(size_t) ((at_ + i) & (kSize - 1))] * window_[(size_t) i];
        }
        for (int len = 2; len <= kSize; len <<= 1)
        {
            const int half = len / 2, step = kSize / len;
            for (int i = 0; i < kSize; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const auto w = turn_[(size_t) (k * step)]; const auto a = work_[(size_t) (i + k)], q = work_[(size_t) (i + k + half)];
                    const std::complex<double> t (q.real() * w.real() - q.imag() * w.imag(), q.real() * w.imag() + q.imag() * w.real());
                    work_[(size_t) (i + k)] = a + t; work_[(size_t) (i + k + half)] = a - t;
                }
        }
        double top = 0.0;
        for (int k = 0; k <= kSize / 2; ++k) { level_[(size_t) k] = std::sqrt (std::norm (work_[(size_t) k])); if (k > 5) top = std::max (top, level_[(size_t) k]); }
        found_ = 0;
        if (top < 1.0e-5) return;
        for (int k = 6; k < kSize / 2 - 1 && found_ < (int) partials_.size(); ++k)
        {
            const double a = level_[(size_t) k - 1], b = level_[(size_t) k], c = level_[(size_t) k + 1];
            if (b < 0.01 * top || b < a || b <= c) continue;
            // Two lines of a Hann window: the ratio of the two largest bins gives the place between them.
            const bool right = c > a; const double r = (right ? c : a) / b, d = (2.0 * r - 1.0) / (r + 1.0);
            const double place = k + (right ? d : -d);
            // The side lobes of a strong line are no partials.
            bool lobe = false;
            for (int q = std::max (2, k - 4); q <= std::min (kSize / 2, k + 4); ++q) if (level_[(size_t) q] > 12.0 * b) lobe = true;
            if (! lobe) partials_[(size_t) found_++] = { place * rate_ / kSize, b };
        }
    }

    dsp::Biquad smooth_[2];
    std::vector<float> ring_;
    std::vector<double> window_, level_;
    std::vector<std::complex<double>> work_, turn_;
    std::array<Partial, 48> partials_ {};
    double rate_ = 6000.0;
    int every_ = 8, hop_ = 30, at_ = 0, count_ = 0, wait_ = 0, found_ = 0;
};

class HarmonicTable final : public DynBlock
{
public:
    enum Param { gain, type, attack, release, dryKill, dryLevel, reference, silence, onset, offset, retrigger, trails };
    enum Type { fixedTypes = 8, highToLow = 8, midToLow, randomOnset, randomTrigger };
    explicit HarmonicTable (const EffectInfo& info) : DynBlock (info, "Feedback") {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        ear_.prepare (fs);
        hold_.prepare ((int) std::ceil (0.014 * fs));
        past_.assign (kPast, -120.0);
        for (auto* g : { &gain_, &dry_ }) g->prepare (fs, 12.0);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        ear_.reset(); hold_.reset(); std::fill (past_.begin(), past_.end(), -120.0);
        for (auto& v : voices_) { v.amp = v.goal = v.phase = 0.0; v.on = false; v.quick = false; }
        for (auto* g : { &gain_, &dry_ }) g->snap();
        random_ = dsp::Noise (0x51F0AD3u);
        base_ = 0.0; level_ = 0.0; db_ = -120.0; top_ = -120.0; harmonic_ = 0.0; last_ = 0; current_ = 0; quiet_ = true; at_ = 0; since_ = 1.0;
        again_ = halted_ = false; low_ = 0.0; wait_ = 0;
        show (-100.0);
    }
    double tailSeconds() const noexcept override { return trails_ ? 1.5 * releaseSeconds_ : 0.05; }

    void process (Block& b) noexcept override
    {
        const double tick = 1.0 / fs_;
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double in = 0.5 * ((double) b.left[i] + b.right[i]);
            level_ = hold_.process (std::max (std::abs ((double) b.left[i]), std::abs ((double) b.right[i])));
            since_ += tick;
            if (ear_.push (in)) decide();
            double y = 0.0;
            for (auto& v : voices_)
            {
                v.amp += v.on ? up_ * (v.goal - v.amp) : (v.quick ? quick_ : down_) * (0.0 - v.amp);
                if (! v.on && v.amp < 1.0e-6) { v.amp = 0.0; continue; }
                v.phase += v.hz * tick; v.phase -= std::floor (v.phase);
                y += v.amp * std::sin (2.0 * kPi * v.phase);
            }
            y *= gain_.next();
            const double d = dry_.next();
            b.left[i] = toFloat (d * b.left[i] + y); b.right[i] = toFloat (d * b.right[i] + y);
        }
        double sum = 0.0; for (const auto& v : voices_) sum = std::max (sum, v.amp);
        show (std::max (-100.0, toDb (sum * gain_.value())));
    }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case gain:      gain_.set (gainOrOff (gain)); break;
            case type:      type_ = choice (type); again_ = true; break;
            case attack:    up_ = 1.0 - std::exp (-2.302585 * 1000.0 / (value (attack) * fs_)); break;                       // 90 % at the setting
            case release:   releaseSeconds_ = 0.001 * value (release); down_ = 1.0 - std::exp (-4.60517 / (releaseSeconds_ * fs_)); quick_ = 1.0 - std::exp (-1.0 / (0.005 * fs_)); break; // -40 dB
            case dryKill: case dryLevel: dry_.set (choice (dryKill) != 0 ? 0.0 : gainOrOff (dryLevel)); break;
            case reference: loudest_ = choice (reference) == 1; break;
            case silence:   silence_ = value (silence); break;
            case onset:     onsetDb_ = value (onset); break;
            case offset:    offset_ = value (offset); break;
            case retrigger: if (isOn (retrigger)) again_ = true; break;
            case trails:    trails_ = isOn (trails); break;
            default:        break;
        }
    }

private:
    static constexpr int kPast = 20;                          // frames of 5 ms: 100 ms
    struct Voice
    {
        double hz = 0.0, amp = 0.0, goal = 0.0, phase = 0.0;
        bool on = false, quick = false;
    };

    void decide() noexcept
    {
        db_ = std::max (-120.0, toDb (level_));
        const double ago = past_[(size_t) at_], shortAgo = past_[(size_t) ((at_ + kPast - 5) % kPast)];
        past_[(size_t) at_] = db_;
        if (++at_ >= kPast) at_ = 0;

        // The feedback stops in silence and when the strings are stopped, not when they fade.
        // After a stop by hand it waits for the strings to be struck again.
        if (db_ < offset_ && ago > db_ + 12.0) { halted_ = true; low_ = db_; }
        if (halted_) { low_ = std::min (low_, db_); if (db_ >= offset_ || db_ > low_ + 9.0) halted_ = false; }
        if (db_ < silence_ || halted_) { letGo(); quiet_ = true; harmonic_ = 0.0; return; }

        const bool struck = db_ > shortAgo + onsetDb_ && since_ > 0.12 && onsetDb_ > 0.0;
        const bool pick = quiet_ || db_ > top_ + 6.0;
        if (struck) since_ = 0.0;
        if (pick) top_ = db_; else top_ = std::max (top_, db_);

        const double f = ear_.reference (loudest_);
        if (f <= 0.0) return;
        const bool moved = base_ <= 0.0 || std::abs (cents (f, base_)) > 40.0;
        if (moved) { if (++wait_ < 5 && base_ > 0.0) return; base_ = f; top_ = db_; }   // a new note has to last 25 ms
        else { wait_ = 0; base_ += 0.2 * (f - base_); }

        const bool fresh = quiet_ || moved || again_;
        quiet_ = false; again_ = false;
        double h = harmonic_;
        if (type_ < fixedTypes) { constexpr double table[fixedTypes] { 0.5, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0 }; h = table[(size_t) type_]; }
        else if (type_ <= midToLow)
        {
            // The highest harmonic below the limit, then one lower for every 6 dB the string has lost.
            const double limit = type_ == highToLow ? 1200.0 : 500.0, start = std::max (1.0, std::ceil (limit / base_) - 1.0);
            h = std::max (1.0, start - std::floor ((top_ - db_) / 6.0));
            if (! fresh && harmonic_ > 0.0) h = std::min (h, harmonic_);                // it only goes down
        }
        else if (fresh || harmonic_ < 2.0 || (type_ == randomOnset && struck))
        {
            int n = 2 + std::min (6, (int) (0.5 * (random_.next() + 1.0) * 7.0));
            if (n == last_) n = n == 8 ? 2 : n + 1;                                      // never the same twice in a row
            last_ = n; h = n;
        }
        if (h != harmonic_ || moved || voices_[(size_t) current_].on == false) { harmonic_ = h; start (h * base_); }
        else voices_[(size_t) current_].hz = h * base_;
    }
    void letGo() noexcept { for (auto& v : voices_) { v.on = false; v.quick = ! trails_; } }
    void start (double hz) noexcept
    {
        letGo();
        for (auto& v : voices_) v.quick = false;                                         // a change of harmonic always cross-fades
        current_ = 0;
        for (int i = 1; i < (int) voices_.size(); ++i) if (voices_[(size_t) i].amp < voices_[(size_t) current_].amp) current_ = i;
        auto& v = voices_[(size_t) current_];
        v.hz = std::min (hz, 0.45 * fs_); v.on = true;
        v.goal = std::min (1.0, fromDb (top_));                                          // as loud as the note was when it was struck
    }

    double fs_ = 48000.0;
    ChordEar ear_;
    SlidingMax hold_;
    std::vector<double> past_;
    std::array<Voice, 4> voices_;
    dsp::Noise random_ { 0x51F0AD3u };
    Glide gain_, dry_;
    double up_ = 0.001, down_ = 0.001, quick_ = 0.01, releaseSeconds_ = 0.6, silence_ = -50.0, onsetDb_ = 9.0, offset_ = -45.0;
    double base_ = 0.0, level_ = 0.0, db_ = -120.0, top_ = -120.0, harmonic_ = 0.0, since_ = 1.0, low_ = 0.0;
    int type_ = highToLow, last_ = 0, current_ = 0, at_ = 0, wait_ = 0;
    bool loudest_ = false, trails_ = true, quiet_ = true, again_ = false, halted_ = false;
};
} // namespace

void addFeedback (Registry& r)
{
    const auto percent = [] (const char* id, const char* name, float def) { return linear (id, name, Unit::percent, 0.0f, 100.0f, def); };
    EffectInfo i;
    i.method = Method::behavioural;
    i.id = "dynamics.feedback-note"; i.name = "Held Note"; i.reference = "BOSS FEEDBACKER (GX-100, GT-1000)";
    i.note = "Closed effect; its controls and the difference between the two modes are published. Pitch tracking, the resonator with its level loop, the oscillators and all ranges are ours. For clean single notes. "
             "Map Trigger to a momentary switch. In Osc, Depth sets how long a note has to be steady before it starts.";
    i.params = { toggle ("trigger", "Trigger", false), choices ("mode", "Mode", { "Normal", "Osc" }, 1), percent ("depth", "Depth", 50), percent ("rise", "Rise Time", 40), percent ("octRise", "Octave Rise Time", 60),
                 percent ("feedback", "Feedback", 50), percent ("octFeedback", "Octave Feedback", 30), percent ("vibRate", "Vibrato Rate", 40), percent ("vibDepth", "Vibrato Depth", 20) };
    addBlock<HeldNote> (r, i);

    i.id = "dynamics.feedback-harmonics"; i.name = "Harmonic Table"; i.reference = "Line 6 Feedbacker";
    i.note = "Closed effect, but its release notes define every type, threshold and switch. Analysis, synthesis, the 6 dB per glide step and the random set are ours. "
             "Dry Kill set to Always needs a host that keeps the block running while it is bypassed; inside the block it acts like On.";
    i.params = { linear ("gain", "Feedback Gain", Unit::decibel, -40, 6, -12),
                 choices ("type", "Feedback Type", { "-Octave", "Unison", "+Octave", "Oct +5th", "+2 Octaves", "2 Oct +3rd", "2 Oct +5th", "2 Oct +7th", "High to Low", "Mid to Low", "Random Onset", "Random Trigger" }, 8),
                 logParam ("attack", "Attack", Unit::milliseconds, 20, 8000, 800, 500), logParam ("release", "Release", Unit::milliseconds, 20, 8000, 600, 500), choices ("dryKill", "Dry Kill", { "Off", "On", "Always" }, 0),
                 linear ("dryLevel", "Dry Level", Unit::decibel, -60, 6, 0), choices ("reference", "Reference", { "Lowest", "Loudest" }, 0), linear ("silence", "Silence Threshold", Unit::decibel, -80, 0, -50),
                 linear ("onset", "Onset Threshold", Unit::decibel, 0, 24, 9), linear ("offset", "Offset Threshold", Unit::decibel, -80, 0, -45), toggle ("retrigger", "Retrigger", false), toggle ("trails", "Trails", true) };
    addBlock<HarmonicTable> (r, i);
}
} // namespace mr::dynamics
