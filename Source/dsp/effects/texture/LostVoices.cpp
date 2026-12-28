#include "LostVoices.h"

namespace mr::texture::lost
{
namespace
{
// Two heads running through a short line, one fading in while the other jumps back.
class Shifter
{
public:
    void prepare (double fs, double seconds) { size_ = seconds * fs; line_.prepare ((int) size_ + 8); }
    void clear() noexcept { line_.reset(); at_ = 0.0; }
    double process (double x, double ratio) noexcept
    {
        line_.push (x);
        at_ = wrap (at_ + (1.0 - ratio) / size_);
        const double g = 0.5 - 0.5 * std::cos (kTurn * at_);
        return g * line_.read (2.0 + at_ * size_) + (1.0 - g) * line_.read (2.0 + wrap (at_ + 0.5) * size_);
    }
private:
    dsp::DelayLine line_;
    double size_ = 1000, at_ = 0;
};

// --- reverb ------------------------------------------------------------------------------
class SlowFog final : public Voice // eight long lines that never stand still
{
public:
    void prepare (double fs) override
    {
        fs_ = fs; constexpr std::array<double, 8> ms { 61.3, 73.9, 89.1, 101.7, 113.3, 131.9, 149.3, 167.1 };
        for (size_t i = 0; i < 8; ++i) { size_[i] = 0.001 * ms[i] * fs; line_[i].prepare ((int) (size_[i] + 0.012 * fs)); dull_[i].set (fs, 2600.0); wave_[i].prepare (fs); wave_[i].setRate (0.23 + 0.071 * (double) i); }
        smear_[0].prepare ((int) (0.05 * fs)); smear_[1].prepare ((int) (0.05 * fs)); low_.set (fs, 110.0); clear();
    }
    void clear() noexcept override { for (auto& l : line_) l.reset(); for (auto& d : dull_) d.reset(); for (auto& s : smear_) s.reset(); for (size_t i = 0; i < 8; ++i) wave_[i].reset (0.125 * (double) i); low_.reset(); }
    void set (double time, double) noexcept override { const double t = between (1.6, 24.0, time); for (size_t i = 0; i < 8; ++i) keep_[i] = std::pow (10.0, -3.0 * size_[i] / (t * fs_)); }
    void process (double& l, double& r) noexcept override
    {
        const double a0 = smear_[0].tap ((int) (0.0431 * fs_)), a1 = low_.high (l) + 0.72 * a0; smear_[0].push (a1); const double a = a0 - 0.72 * a1;
        const double b0 = smear_[1].tap ((int) (0.0377 * fs_)), b1 = r + 0.72 * b0; smear_[1].push (b1); const double b = b0 - 0.72 * b1;
        std::array<double, 8> y; double sum = 0.0;
        for (size_t i = 0; i < 8; ++i) { y[i] = keep_[i] * dull_[i].low (line_[i].read (size_[i] + 0.0035 * fs_ * (1.0 + wave_[i].next()))); sum += y[i]; }
        sum *= 0.25; l = r = 0.0;
        for (size_t i = 0; i < 8; ++i) { line_[i].push (0.45 * (i & 1 ? b : a) + y[i] - sum); (i & 1 ? r : l) += (i & 2 ? -0.62 : 0.62) * y[i]; }
    }
private:
    double fs_ = 48000; std::array<dsp::DelayLine, 8> line_; std::array<dsp::DelayLine, 2> smear_; std::array<double, 8> size_ {}, keep_ {}; std::array<dsp::OnePole, 8> dull_; std::array<dsp::Lfo, 8> wave_; dsp::OnePole low_;
};
class ClearAir final : public Voice // a figure of eight: two arms, each feeding the other
{
public:
    void prepare (double fs) override
    {
        fs_ = fs; constexpr std::array<double, 10> ms { 4.77, 3.60, 12.73, 9.31, 30.51, 22.58, 141.7, 149.6, 60.48, 89.2 };
        for (size_t i = 0; i < 10; ++i) { n_[i] = (int) (0.001 * ms[i] * fs); line_[i].prepare (n_[i] + 4); }
        n_[10] = (int) (0.1064 * fs); n_[11] = (int) (0.0964 * fs); line_[10].prepare (n_[10] + 4); line_[11].prepare (n_[11] + 4);
        for (auto& d : dull_) d.set (fs, 7500.0); clear();
    }
    void clear() noexcept override { for (auto& l : line_) l.reset(); for (auto& d : dull_) d.reset(); one_ = two_ = 0.0; }
    void set (double time, double) noexcept override { keep_ = std::pow (10.0, -3.0 * 0.31 / between (0.7, 14.0, time)); }
    void process (double& l, double& r) noexcept override
    {
        double x = 0.5 * (l + r);
        x = pass (0, x, 0.75); x = pass (1, x, 0.75); x = pass (2, x, 0.625); x = pass (3, x, 0.625);
        const double a = one_, b = two_;
        double u = pass (4, x + keep_ * b, -0.7), v = pass (5, x + keep_ * a, -0.7);
        const double u1 = delay (6, u), v1 = delay (7, v);
        u = pass (8, keep_ * dull_[0].low (u1), 0.5); v = pass (9, keep_ * dull_[1].low (v1), 0.5);
        one_ = delay (10, u); two_ = delay (11, v);
        l = 0.75 * (u1 + line_[10].tap (n_[10] / 3) - line_[7].tap (n_[7] / 2)); r = 0.75 * (v1 + line_[11].tap (n_[11] / 2) - line_[6].tap (n_[6] / 3));
    }
private:
    double delay (size_t i, double x) noexcept { const double y = line_[i].tap (n_[i] - 1); line_[i].push (x); return y; }
    double pass (size_t i, double x, double g) noexcept { const double y = line_[i].tap (n_[i] - 1), v = x + g * y; line_[i].push (v); return y - g * v; }
    double fs_ = 48000, keep_ = 0.5, one_ = 0, two_ = 0; std::array<dsp::DelayLine, 12> line_; std::array<int, 12> n_ {}; std::array<dsp::OnePole, 2> dull_;
};
// --- pitch ---------------------------------------------------------------------------------
class SwellingOctaves final : public Voice // the attack is taken away and the octaves rise in its place
{
public:
    void prepare (double fs) override { fs_ = fs; for (auto& s : up_) s.prepare (fs, 0.055); down_.prepare (fs, 0.085); ear_.prepare (fs); ear_.set (2.0, 60.0); for (auto& d : wide_) d.prepare ((int) (0.04 * fs)); tone_.set (fs, 3800.0); fall_ = pole (6.0, fs); wave_.prepare (fs); wave_.setRate (0.6); clear(); }
    void clear() noexcept override { for (auto& s : up_) s.clear(); down_.clear(); ear_.reset(); for (auto& d : wide_) d.reset(); tone_.reset(); swell_ = slow_ = 0.0; wave_.reset(); }
    void set (double time, double ms) noexcept override { rise_ = pole (1.0 / (kTurn * (ms > 0.0 ? 0.0004 * ms : between (0.05, 1.4, time))), fs_); }
    void process (double& l, double& r) noexcept override
    {
        const double x = 0.5 * (l + r), e = ear_.process (std::abs (x));
        slow_ += 0.2 * fall_ * (e - slow_);
        const bool hit = e > 1.7 * slow_ + 0.004; // a new note pushes the swell down again
        swell_ += hit ? -fall_ * 3.0 * swell_ : rise_ * ((e > 0.0015 ? 1.0 : 0.0) - swell_);
        const double y = 1.5 * swell_ * tone_.low (0.75 * up_[0].process (x, 2.0) + 0.45 * up_[1].process (x, 2.9966) + 0.55 * down_.process (x, 0.5)), w = wave_.next();
        for (auto& d : wide_) d.push (y);
        l = 0.6 * (y + wide_[0].read (fs_ * (0.013 + 0.003 * w))); r = 0.6 * (y + wide_[1].read (fs_ * (0.019 - 0.004 * w)));
    }
private:
    double fs_ = 48000, rise_ = 0, fall_ = 0, swell_ = 0, slow_ = 0; std::array<Shifter, 2> up_; Shifter down_; dsp::Envelope ear_; std::array<dsp::DelayLine, 2> wide_; dsp::OnePole tone_; dsp::Lfo wave_;
};
class SteppingRepeats final : public Voice // every repeat a fifth higher than the last, the other side an octave lower
{
public:
    void prepare (double fs) override { fs_ = fs; for (auto& d : line_) d.prepare ((int) (1.3 * fs)); for (auto& s : shift_) s.prepare (fs, 0.048); for (auto& t : tone_) t.set (fs, 4200.0); move_ = pole (3.0, fs); clear(); }
    void clear() noexcept override { for (auto& d : line_) d.reset(); for (auto& s : shift_) s.clear(); for (auto& t : tone_) t.reset(); late_ = want_; }
    void set (double time, double ms) noexcept override { want_ = fs_ * std::min (1.2, ms > 0.0 ? 0.001 * ms : between (0.08, 1.1, time)); if (late_ <= 0.0) late_ = want_; }
    void process (double& l, double& r) noexcept override
    {
        late_ += move_ * (want_ - late_);
        const double a = line_[0].read (late_), b = line_[1].read (late_ * 0.75);
        line_[0].push (l + 0.6 * loopLimit (tone_[0].low (shift_[0].process (a, 1.4983)))); line_[1].push (r + 0.55 * loopLimit (tone_[1].low (shift_[1].process (b, 0.5))));
        l = 0.85 * a + 0.2 * b; r = 0.85 * b + 0.2 * a;
    }
private:
    double fs_ = 48000, late_ = 0, want_ = 0, move_ = 0; std::array<dsp::DelayLine, 2> line_; std::array<Shifter, 2> shift_; std::array<dsp::OnePole, 2> tone_;
};
// --- movement ---------------------------------------------------------------------------------
class RingingPhase final : public Voice // Time adds stages; the notches are struck by every note
{
public:
    void prepare (double fs) override { fs_ = fs; wave_.prepare (fs); wave_.setRate (0.37); ear_.prepare (fs); ear_.set (2.0, 240.0); ease_ = pole (12.0, fs); clear(); }
    void clear() noexcept override { for (auto& s : state_) s.fill (0.0); back_ = {}; wave_.reset(); ear_.reset(); stages_ = want_; }
    void set (double time, double) noexcept override { want_ = 2.0 + 10.0 * time; }
    void process (double& l, double& r) noexcept override
    {
        stages_ += ease_ * (want_ - stages_);
        const double e = std::min (1.0, 4.0 * ear_.process (std::max (std::abs (l), std::abs (r)))), w = wave_.at(), v = wave_.at (0.25); wave_.advance();
        l = side (0, l, std::exp2 (0.9 * w + 1.9 * e)); r = side (1, r, std::exp2 (0.9 * v + 1.9 * e));
    }
private:
    double side (size_t s, double x, double open) noexcept
    {
        const double g = std::min (0.6, kPi * 260.0 * open / fs_), k = (g - 1.0) / (g + 1.0); // small angles: the tangent is the angle
        double y = soft (x - 0.8 * back_[s]), out = 0.0;
        for (size_t i = 0; i < 12; ++i)
        {
            double& z = state_[s][i]; const double p = k * y + z; z = y - k * p; y = p;
            if (i & 1) out += std::max (0.0, 1.0 - 0.5 * std::abs ((double) (i + 1) - stages_)) * y; // between two even counts both taps sound
        }
        back_[s] = out;
        return 0.75 * (x - out);
    }
    double fs_ = 48000, stages_ = 6, want_ = 6, ease_ = 0; std::array<std::array<double, 12>, 2> state_ {}; std::array<double, 2> back_ {}; dsp::Lfo wave_; dsp::Envelope ear_;
};
class BandDrift final : public Voice // the spectrum in ten pieces, each with a tide of its own
{
public:
    void prepare (double fs) override { fs_ = fs; for (size_t i = 0; i < 10; ++i) { band_[i].set (fs, 90.0 * std::exp2 (0.68 * (double) i), 1.9); wave_[i].prepare (fs); } clear(); }
    void clear() noexcept override { for (auto& b : band_) b.reset(); for (size_t i = 0; i < 10; ++i) wave_[i].reset (wrap (0.382 * (double) i)); }
    void set (double time, double ms) noexcept override { const double hz = ms > 0.0 ? 1000.0 / ms : between (7.0, 0.15, time); for (size_t i = 0; i < 10; ++i) wave_[i].setRate (hz * (0.7 + 0.083 * (double) i)); }
    void process (double& l, double& r) noexcept override
    {
        const double x = 0.5 * (l + r); l = r = 0.0;
        for (size_t i = 0; i < 10; ++i)
        {
            const double b = 0.95 * band_[i].process (x).band * (i & 1 ? -1.0 : 1.0), a = 0.5 + 0.5 * wave_[i].at(), c = 0.5 + 0.5 * wave_[i].at (0.3); wave_[i].advance();
            l += a * a * b; r += c * c * b;
        }
        l *= 1.5; r *= 1.5;
    }
private:
    double fs_ = 48000; std::array<dsp::Svf, 10> band_; std::array<dsp::Lfo, 10> wave_;
};
// --- delay ----------------------------------------------------------------------------------------
class TapeEcho final : public Voice // two heads on one loop, the second one feeds the first
{
public:
    void prepare (double fs) override { fs_ = fs; line_.prepare ((int) (2.6 * fs)); high_.set (fs, 3300.0); low_.set (fs, 120.0); slow_.prepare (fs); slow_.setRate (0.8); slow_.setShape (dsp::Lfo::Shape::drift); quick_.prepare (fs); quick_.setRate (6.1); move_ = pole (1.6, fs); clear(); }
    void clear() noexcept override { line_.reset(); high_.reset(); low_.reset(); slow_.reset(); quick_.reset(); late_ = want_; }
    void set (double time, double ms) noexcept override { want_ = fs_ * std::min (1.2, ms > 0.0 ? 0.001 * ms : between (0.06, 1.1, time)); if (late_ <= 0.0) late_ = want_; }
    void process (double& l, double& r) noexcept override
    {
        late_ += move_ * (want_ - late_);
        const double off = fs_ * (0.0016 * (1.0 + slow_.next()) + 0.00012 * (1.0 + quick_.next())), a = line_.read (late_ + off + 1.0), b = line_.read (2.0 * late_ + off * 1.4 + 1.0);
        line_.push (0.8 * soft (1.25 * (0.5 * (l + r) + 0.58 * low_.high (high_.low (b + 0.15 * a)))));
        l = a + 0.3 * b; r = 0.3 * a + b;
    }
private:
    double fs_ = 48000, late_ = 0, want_ = 0, move_ = 0; dsp::DelayLine line_; dsp::OnePole high_, low_; dsp::Lfo slow_, quick_;
};
class TumblingGrains final : public Voice
{
public:
    explicit TumblingGrains (uint32_t seed) : dice_ (seed) {}
    void prepare (double fs) override { fs_ = fs; line_.prepare ((int) (2.6 * fs)); dice_.prepare (fs); clear(); }
    void clear() noexcept override { line_.reset(); dice_.clear(); for (auto& g : grain_) g = {}; echo_ = 0.0; }
    void set (double time, double ms) noexcept override { reach_ = std::min (1.4, ms > 0.0 ? 0.002 * ms : between (0.1, 1.4, time)); size_ = 0.045 + 0.13 * std::sqrt (reach_ / 1.4); }
    void process (double& l, double& r) noexcept override
    {
        line_.push (0.5 * (l + r) + 0.45 * loopLimit (echo_));
        if (dice_.next (3.6 / size_))
            for (auto& g : grain_) if (g.length <= 0.0)
            {
                const double u = dice_.unit(); g.step = u < 0.55 ? 1.0 : (u < 0.75 ? 2.0 : (u < 0.9 ? -1.0 : 0.5));
                g.length = fs_ * size_ * (0.6 + 0.8 * dice_.unit()); g.pos = 0.0; g.at = 4.0 + g.length + dice_.unit() * reach_ * fs_; g.pan = dice_.unit();
                break;
            }
        double a = 0.0, b = 0.0;
        for (auto& g : grain_) if (g.length > 0.0)
        {
            const double u = g.pos / g.length, w = 4.0 * u * (1.0 - u) * line_.read (g.at); a += (1.0 - g.pan) * w; b += g.pan * w;
            g.at += 1.0 - g.step; if ((g.pos += 1.0) >= g.length) g.length = 0.0;
        }
        echo_ = 0.6 * (a + b); l = 1.25 * a; r = 1.25 * b;
    }
private:
    struct Grain { double at = 0, step = 1, pos = 0, length = 0, pan = 0.5; };
    double fs_ = 48000, reach_ = 0.5, size_ = 0.1, echo_ = 0; dsp::DelayLine line_; std::array<Grain, 8> grain_ {}; Dice dice_;
};
// --- synth ----------------------------------------------------------------------------------------------
class PulseVoice final : public Voice // every second wave of the string strikes a small set of resonators
{
public:
    void prepare (double fs) override { fs_ = fs; for (auto& f : find_) f.set (fs, 230.0); ear_.prepare (fs); ear_.set (3.0, 90.0); rest_.set (fs, 40.0); clear(); }
    void clear() noexcept override { for (auto& f : find_) f.reset(); for (auto& b : body_) b.reset(); ear_.reset(); rest_.reset(); above_ = odd_ = false; since_ = 0; }
    void set (double time, double) noexcept override { const double q = between (1.5, 24.0, time); constexpr std::array<double, 4> hz { 330.0, 870.0, 1310.0, 2350.0 }; for (size_t i = 0; i < 4; ++i) body_[i].set (fs_, hz[i], q); make_ = 1.0 / std::sqrt (q); }
    void process (double& l, double& r) noexcept override
    {
        const double x = 0.5 * (l + r), e = ear_.process (std::abs (x)), y = find_[1].low (find_[0].low (rest_.high (x)));
        double pulse = 0.0; ++since_;
        if (! above_ && y > 0.12 * e + 1.0e-4) { above_ = true; if (since_ > (int) (fs_ / 900.0)) { since_ = 0; odd_ = ! odd_; if (odd_) pulse = std::min (1.0, 3.0 * e) * fs_ / 1500.0; } }
        else if (above_ && y < -0.12 * e) above_ = false;
        std::array<double, 4> v; for (size_t i = 0; i < 4; ++i) v[i] = body_[i].process (pulse).band;
        l = 1.1 * make_ * (v[0] + 0.8 * v[1] + 0.25 * v[3]); r = 1.1 * make_ * (v[0] + 0.8 * v[2] - 0.25 * v[3]);
    }
private:
    double fs_ = 48000, make_ = 0.5; std::array<dsp::OnePole, 2> find_; dsp::OnePole rest_; std::array<dsp::Svf, 4> body_; dsp::Envelope ear_; bool above_ = false, odd_ = false; int since_ = 0;
};
class KindredStrings final : public Voice // eight open strings that ring along, never plucked themselves
{
public:
    void prepare (double fs) override
    {
        fs_ = fs; constexpr std::array<double, 8> hz { 82.407, 110.0, 146.83, 196.0, 246.94, 329.63, 493.88, 659.26 };
        for (size_t i = 0; i < 8; ++i) { late_[i] = fs / hz[i]; line_[i].prepare ((int) late_[i] + 8); dull_[i].set (fs, 5200.0); }
        low_.set (fs, 70.0); clear();
    }
    void clear() noexcept override { for (auto& l : line_) l.reset(); for (auto& d : dull_) d.reset(); low_.reset(); }
    void set (double time, double) noexcept override { const double t = between (0.5, 14.0, time); for (size_t i = 0; i < 8; ++i) keep_[i] = std::pow (10.0, -3.0 * late_[i] / (t * fs_)); make_ = 0.62 / std::sqrt (t); }
    void process (double& l, double& r) noexcept override
    {
        const double x = low_.high (0.5 * (l + r)); l = r = 0.0;
        for (size_t i = 0; i < 8; ++i)
        {
            const double lag = fs_ / (kTurn * 5200.0), y = line_[i].read (late_[i] - lag); // the filter's own delay belongs to the string
            line_[i].push (0.35 * x + keep_[i] * dull_[i].low (y));
            l += (i & 1 ? 0.45 : 1.0) * y; r += (i & 1 ? 1.0 : 0.45) * y;
        }
        l = soft (make_ * l); r = soft (make_ * r);
    }
private:
    double fs_ = 48000, make_ = 0.3; std::array<dsp::DelayLine, 8> line_; std::array<double, 8> late_ {}, keep_ {}; std::array<dsp::OnePole, 8> dull_; dsp::OnePole low_;
};
// --- lo-fi ---------------------------------------------------------------------------------------------------
class WideEnsemble final : public Voice // six players around one, three slow and three quick
{
public:
    void prepare (double fs) override { fs_ = fs; line_.prepare ((int) (0.09 * fs)); wave_.prepare (fs); quick_.prepare (fs); wave_.setRate (0.55); quick_.setRate (5.3); ease_ = pole (4.0, fs); clear(); }
    void clear() noexcept override { line_.reset(); wave_.reset(); quick_.reset(); far_ = want_; }
    void set (double time, double) noexcept override { want_ = between (0.006, 0.045, time); }
    void process (double& l, double& r) noexcept override
    {
        far_ += ease_ * (want_ - far_); line_.push (0.5 * (l + r)); l = r = 0.0;
        for (int i = 0; i < 6; ++i)
        {
            const double y = line_.read (fs_ * (far_ * (0.55 + 0.13 * i) + 0.0019 * (1.0 + wave_.at (i / 6.0)) + 0.00022 * (1.0 + quick_.at (i / 3.0))));
            (i & 1 ? r : l) += 0.72 * y; (i & 1 ? l : r) += (i & 2 ? -0.18 : 0.18) * y;
        }
        wave_.advance(); quick_.advance();
    }
private:
    double fs_ = 48000, far_ = 0.02, want_ = 0.02, ease_ = 0; dsp::DelayLine line_; dsp::Lfo wave_, quick_;
};
class OldCopy final : public Voice // held samples of a low rate, a weak motor and a memory with holes
{
public:
    explicit OldCopy (uint32_t seed) : dice_ (seed) {}
    void prepare (double fs) override { fs_ = fs; for (auto& d : line_) d.prepare ((int) (0.06 * fs)); dice_.prepare (fs); sag_.prepare (fs); sag_.setShape (dsp::Lfo::Shape::triangle); edge_ = pole (25.0, fs); for (auto& b : band_) b.set (fs, 1150.0, 0.42); clear(); }
    void clear() noexcept override { for (auto& d : line_) d.reset(); for (auto& b : band_) b.reset(); dice_.clear(); sag_.reset(); hold_ = {}; clock_ = gap_ = to_ = 0.0; left_ = 0; }
    void set (double time, double) noexcept override { rate_ = between (2.4, 0.25, time); sag_.setRate (rate_); age_ = 0.3 + 0.7 * time; }
    void process (double& l, double& r) noexcept override
    {
        if (left_ > 0) { if (--left_ == 0) to_ = 0.0; } else if (dice_.next (1.8 * age_)) { left_ = (int) (fs_ * (0.02 + 0.14 * dice_.unit())); to_ = 0.4 + 0.6 * dice_.unit(); }
        gap_ += edge_ * (to_ - gap_);
        const double late = 1.0 + fs_ * (0.013 + std::min (0.011, 0.006 * age_ / rate_) * sag_.next());
        clock_ += std::min (1.0, 9000.0 / fs_); const bool tick = clock_ >= 1.0; if (tick) clock_ -= 1.0;
        std::array<double*, 2> io { &l, &r };
        for (size_t s = 0; s < 2; ++s)
        {
            line_[s].push (0.35 * soft (3.2 * *io[s]));
            if (tick) hold_[s] = line_[s].read (late);
            *io[s] = 2.6 * (1.0 - gap_) * band_[s].process (hold_[s]).band + 0.0022 * dice_.both();
        }
    }
private:
    double fs_ = 48000, rate_ = 0.7, age_ = 0.6, clock_ = 0, gap_ = 0, to_ = 0, edge_ = 0; int left_ = 0; std::array<dsp::DelayLine, 2> line_; std::array<dsp::Svf, 2> band_; std::array<double, 2> hold_ {}; dsp::Lfo sag_; Dice dice_;
};
} // namespace

std::array<std::unique_ptr<Voice>, kVoices> makeVoices (uint32_t seed)
{
    return { std::make_unique<SlowFog>(), std::make_unique<ClearAir>(), std::make_unique<SwellingOctaves>(), std::make_unique<SteppingRepeats>(), std::make_unique<RingingPhase>(), std::make_unique<BandDrift>(),
             std::make_unique<TapeEcho>(), std::make_unique<TumblingGrains> (seed), std::make_unique<PulseVoice>(), std::make_unique<KindredStrings>(), std::make_unique<WideEnsemble>(), std::make_unique<OldCopy> (seed * 31u + 7u) };
}
} // namespace mr::texture::lost
