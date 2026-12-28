// Up to 64 taps on one memory, without any feedback: a table says when each of them comes,
// how loud and on which side. The sound is colored, smeared and chopped before it is stored,
// so all taps together cost hardly more than one.
#include "Stage.h"

namespace mr::delay
{
namespace
{
class SixtyFourTaps : public EchoBlock
{
public:
    enum Param { length, taps, spread, taper, slurm, tone, mix, chop, chopshape, choprate, predelay, width, note, level };
    static constexpr int kMost = 64, kPiece = 64;   // taps, samples worked at a time
    static constexpr double kLongest = 11.05;       // seconds: ten for the taps, one in front of them
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return 0.2 + 0.001 * (timeMs (length, note) + value (predelay)); }

private:
    struct Tap { int delay = 0; float left = 0.0f, right = 0.0f; };
    using Table = std::array<Tap, kMost>;
    struct Smearer
    {
        std::array<Line, 4> line;
        std::array<double, 4> home {}, phase {};
    };

    void setup() override
    {
        const double fs = sampleRate();
        size_ = (int) (kLongest * fs) + 4 * kPiece;
        for (auto& m : memory_) m.assign ((size_t) (size_ + kPiece), 0.0f);
        constexpr double ms[2][4] { { 9.1, 14.3, 21.7, 33.1 }, { 10.3, 13.1, 23.9, 30.7 } };
        for (size_t c = 0; c < 2; ++c) for (size_t k = 0; k < 4; ++k) { smear_[c].home[k] = 0.001 * ms[c][k] * fs; smear_[c].line[k].prepare (smear_[c].home[k] + 0.0012 * fs + 32.0); }
        for (auto& t : tilt_) t.prepare (fs, 900.0);
        blur_.prepare (fs, 30.0); deep_.prepare (fs, 20.0); balance_.prepare (fs);
        lfo_.prepare (fs); edge_.set (fs, 90.0);
        fadeStep_ = 1.0 / (0.040 * fs);
    }
    void clear() noexcept override
    {
        for (auto& m : memory_) std::fill (m.begin(), m.end(), 0.0f);
        for (size_t c = 0; c < 2; ++c) { for (auto& s : smear_[c].line) s.clear(); for (size_t k = 0; k < 4; ++k) smear_[c].phase[k] = 0.21 * (double) k + 0.4 * (double) c; }
        for (auto& t : tilt_) t.clear();
        lfo_.reset(); edge_.reset(); pen_ = 0; fade_ = 1.0; waits_ = false;
    }
    void deal (Table& t) const noexcept
    {
        const double fs = sampleRate(), all = 0.001 * timeMs (length, note) * fs, ahead = 0.001 * value (predelay) * fs;
        const double bend = std::exp2 (-1.7 * share (spread)), fall = share (taper), wide = share (width);
        const int count = std::clamp ((int) std::lround (value (taps)), 1, kMost);
        double power = 0.0;
        std::array<double, kMost> loud {};
        for (int k = 0; k < count; ++k)
        {
            const double u = (k + 1.0) / count, along = count > 1 ? k / (count - 1.0) : 0.0;
            // Spread to the left crowds the taps at the beginning, to the right at the end.
            t[(size_t) k].delay = std::clamp ((int) std::lround (ahead + all * std::pow (u, bend)), 1, size_ - 3 * kPiece);
            loud[(size_t) k] = dsp::dbToGain (-34.0 * (fall >= 0.0 ? fall * along : -fall * (1.0 - along)));
            power += loud[(size_t) k] * loud[(size_t) k];
        }
        const double even = std::min (1.0, 0.95 / std::sqrt (power));
        for (int k = 0; k < kMost; ++k)
        {
            auto& q = t[(size_t) k];
            if (k >= count) { q = {}; continue; }
            // Left and right in turn, never twice at the same place.
            const double pan = count == 1 ? 0.0 : wide * (k % 2 == 0 ? -1.0 : 1.0) * (0.45 + 0.55 * std::abs (std::sin (2.399963 * k + 1.0))), turn = 0.25 * kPi * (1.0 + pan), g = std::sqrt (2.0) * even * loud[(size_t) k];
            q.left = (float) (g * std::cos (turn)); q.right = (float) (g * std::sin (turn));
        }
    }
    void update (bool now) noexcept override
    {
        if (now) { deal (table_[0]); now_ = 0; fade_ = 1.0; waits_ = false; } else waits_ = true;
        for (auto& t : tilt_) t.set (0.12 * value (tone), now);
        blur_.to (share (slurm), now); deep_.to (share (chop), now);
        constexpr dsp::Lfo::Shape shapes[5] { dsp::Lfo::Shape::triangle, dsp::Lfo::Shape::rampUp, dsp::Lfo::Shape::rampDown, dsp::Lfo::Shape::square, dsp::Lfo::Shape::sampleHold };
        lfo_.setShape (shapes[choice (chopshape)]); lfo_.setRate (value (choprate));
        balance_.set (share (mix), value (level), now);
    }
    double smear (Smearer& s, double x, double amount) noexcept
    {
        constexpr double hz[4] { 0.31, 0.47, 0.73, 0.97 };
        const double g = 0.35 + 0.35 * amount, reach = 0.0009 * amount * sampleRate(), turn = 1.0 / sampleRate();
        double v = x;
        for (size_t k = 0; k < 4; ++k)
        {
            double& p = s.phase[k];
            p += hz[k] * turn; if (p >= 1.0) p -= 1.0;
            const double bow = p < 0.5 ? 1.0 - 8.0 * (p - 0.25) * (p - 0.25) * 2.0 : 8.0 * (p - 0.75) * (p - 0.75) * 2.0 - 1.0; // close to a sine
            const double d = s.line[k].read (s.home[k] + reach * bow), u = v - g * d;
            s.line[k].write (u); v = d + g * u;
        }
        const double share = std::min (1.0, 3.0 * amount);
        return x * std::sqrt (1.0 - share) + v * std::sqrt (share);
    }
    // Adds all taps of a table to a piece of output, one tap after the other.
    void gather (const Table& t, int from, int count, float* a, float* b) const noexcept
    {
        for (const auto& q : t)
        {
            if (q.left == 0.0f && q.right == 0.0f) continue;
            int at = from - q.delay; if (at < 0) at += size_;
            const float* x = memory_[0].data() + at; const float* y = memory_[1].data() + at;
            for (int i = 0; i < count; ++i) { a[i] += q.left * x[i]; b[i] += q.right * y[i]; }
        }
    }
    void run (float* l, float* r, int n) noexcept override
    {
        while (n > 0)
        {
            // Pieces end where the memory does; the first samples stand once more behind its end.
            const int count = std::min ({ n, kPiece, size_ - pen_ });
            for (int i = 0; i < count; ++i)
            {
                const double blur = blur_.next(), gate = 1.0 - deep_.next() * (0.5 - 0.5 * edge_.low (lfo_.next()));
                double a = tilt_[0].process (l[i]), b = tilt_[1].process (r[i]);
                if (blur > 0.0) { a = smear (smear_[0], a, blur); b = smear (smear_[1], b, blur); }
                const size_t at = (size_t) (pen_ + i);
                memory_[0][at] = (float) (gate * a); memory_[1][at] = (float) (gate * b);
                if (at < (size_t) kPiece) for (auto& m : memory_) m[(size_t) size_ + at] = m[at];
            }
            if (waits_ && fade_ >= 1.0) { waits_ = false; deal (table_[now_ ^ 1]); now_ ^= 1; fade_ = 0.0; }
            std::array<float, kPiece> a {}, b {}, c {}, d {};
            gather (table_[now_], pen_, count, a.data(), b.data());
            const bool fades = fade_ < 1.0;
            if (fades) gather (table_[now_ ^ 1], pen_, count, c.data(), d.data());
            for (int i = 0; i < count; ++i)
            {
                double x = a[(size_t) i], y = b[(size_t) i];
                if (fades) { fade_ = std::min (1.0, fade_ + fadeStep_); const double w = fade_ * fade_ * (3.0 - 2.0 * fade_); x = c[(size_t) i] + w * (x - c[(size_t) i]); y = d[(size_t) i] + w * (y - d[(size_t) i]); }
                balance_.next();
                l[i] = (float) (balance_.dry.value() * l[i] + balance_.wet.value() * x);
                r[i] = (float) (balance_.dry.value() * r[i] + balance_.wet.value() * y);
            }
            pen_ += count; if (pen_ >= size_) pen_ = 0;
            l += count; r += count; n -= count;
        }
    }

    std::array<std::vector<float>, 2> memory_;
    std::array<Table, 2> table_ {};
    std::array<Smearer, 2> smear_;
    std::array<Tilt, 2> tilt_;
    Glide blur_, deep_;
    dsp::Lfo lfo_;
    dsp::OnePole edge_;
    Balance balance_;
    size_t now_ = 0;
    int size_ = 1024, pen_ = 0;
    double fade_ = 1.0, fadeStep_ = 0.001;
    bool waits_ = false;
};
} // namespace

void addSixtyFourTaps (Registry& r)
{
    EffectInfo i;
    i.id = "delay.sixtyfour"; i.name = "Sixty-Four Taps";
    i.reference = "Eventide UltraTap";
    i.note = "Up to 64 taps inside one length of time, from a few clear echoes to swells, gated clouds and stutters. There is no feedback. Our own design after the published controls and behavior.";
    i.params = {
        timeParam ("length", "Length", 20.0, 10000.0, 2000.0, 0.35), { "taps", "Taps", Unit::none, 1.0f, 64.0f, 8.0f }, percentParam ("spread", "Spread", 0.0, -100.0, 100.0), percentParam ("taper", "Taper", 45.0, -100.0, 100.0),
        percentParam ("slurm", "Slurm", 20.0), percentParam ("tone", "Tone", -10.0, -100.0, 100.0), mixParam (42.0), percentParam ("chop", "Chop", 0.0),
        choiceParam ("chopshape", "Chop Shape", { "Triangle", "Rise", "Fall", "Square", "Random" }, 3), hertzParam ("choprate", "Chop Speed", 0.2, 20.0, 6.0, 0.4, true),
        timeParam ("predelay", "Pre-Delay", 0.0, 1000.0, 0.0), percentParam ("width", "Tap Width", 80.0), noteParam(), levelParam(),
    };
    addBlock<SixtyFourTaps> (r, i);
}
} // namespace mr::delay
