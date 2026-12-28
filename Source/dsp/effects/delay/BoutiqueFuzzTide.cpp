// Fuzz Tide. The fuzz stands behind everything: the played note and its repeats run into it
// together, so they fight for the same edge and the tail is squared up and hangs on. The
// modulator moves the time itself, as a sine or as a square.
//   in + feedback > round curve > line (time x modulator) > low-pass > feedback;   dry + echo > two clipping stages > out
#include "BoutiqueBits.h"

namespace mr::delay
{
namespace
{
using namespace boutique;
class FuzzTide : public EchoBlock
{
public:
    enum Param { time, delay, feedback, fuzz, speed, depth, shape, dry, note, ratenote, level, direct };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return loopTail (0.0014 * timeMs (time, note), 1.15 * share (feedback)); }

private:
    struct Fuzz
    {
        dsp::HalfBand<12> up { 0.02 }, down { 0.02 };
        dsp::OnePole thin, smooth;
        Round first, second;
        void clear() noexcept { up.reset(); down.reset(); thin.reset(); smooth.reset(); first.clear(); second.clear(); }
    };
    void setup() override
    {
        const double fs = sampleRate();
        line_.prepare (1.5 * fs);
        for (auto& f : fuzz_) { f.thin.set (fs, 95.0); f.smooth.set (fs, 5600.0); }
        a_.set (fs, 3600.0, 0.54119610); b_.set (fs, 3600.0, 1.30656296); low_.set (fs, 70.0);
        round_ = 1.0 - std::exp (-1.0 / (0.0016 * fs));
        time_.prepare (fs, 90.0);
        for (auto* g : { &fb_, &echo_, &dry_, &k1_, &k2_, &top_, &lean_, &dirty_, &out_, &square_, &depth_ }) g->prepare (fs, 18.0);
    }
    void clear() noexcept override { line_.clear(); for (auto& f : fuzz_) f.clear(); a_.reset(); b_.reset(); low_.reset(); tape_.clear(); phase_ = e1_ = e2_ = 0.0; gate_.reset(); }
    void update (bool now) noexcept override
    {
        const double f = share (fuzz), d = share (depth);
        time_.to (0.001 * timeMs (time, note) * sampleRate(), now);
        fb_.to (1.15 * share (feedback), now); echo_.to (1.35 * share (delay), now); dry_.to (on (dry) ? share (direct) : 0.0, now);
        step_ = (choice (ratenote) > 0 ? 1000.0 / noteMs (choice (ratenote), bpm(), 62.5, 20000.0) : value (speed)) / sampleRate();
        depth_.to (0.30 * d * d, now); square_.to (choice (shape) == 1 ? 1.0 : 0.0, now);
        k1_.to (dsp::dbToGain (32.0 * f), now); k2_.to (dsp::dbToGain (20.0 * f), now);
        top_.to (std::pow (0.14, std::min (1.0, 1.6 * f)), now); lean_.to (0.5 * f, now); dirty_.to (std::min (1.0, 12.0 * f), now);
        out_.to (dsp::dbToGain (value (level)), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        if (gate_.step (l, r, n, false, 0.5 * sampleRate())) fuzz_[1] = fuzz_[0];
        const bool two = gate_.stereo();
        const double lag = 0.42 * sampleRate() / 3600.0;
        for (int i = 0; i < n; ++i)
        {
            phase_ += step_; phase_ -= std::floor (phase_);
            e1_ += round_ * ((phase_ < 0.5 ? 1.0 : -1.0) - e1_); e2_ += round_ * (e1_ - e2_); // edges of 3 ms: a slide, no click
            const double sine = std::sin (2.0 * kPi * phase_), swing = sine + square_.next() * (e2_ - sine);
            const double w = low_.high (b_.process (a_.process (line_.read (time_.next() * (1.0 + depth_.next() * swing) - lag)).low).low);
            line_.write (quiet (0.9 * tape_.process ((0.5 * ((double) l[i] + r[i]) + fb_.next() * w) / 0.9)));

            const double echo = echo_.next() * w, dry = dry_.next(), k1 = k1_.next(), k2 = k2_.next(), top = top_.next(), lean = lean_.next(), dirty = dirty_.next(), out = out_.next();
            for (size_t c = 0; c < (two ? 2u : 1u); ++c)
            {
                float& x = c == 0 ? l[i] : r[i];
                Fuzz& q = fuzz_[c];
                const double sum = dry * x + echo;
                double v[2];
                q.up.up (q.thin.high (sum), v[0], v[1]);
                for (double& s : v) s = top * q.second.process (k2 * q.first.process (k1 * s / top, lean));
                x = (float) (out * (sum + dirty * (q.smooth.low (q.down.down (v[0], v[1])) - sum)));
            }
            if (! two) r[i] = l[i];
        }
    }

    Line line_;
    Round tape_;
    std::array<Fuzz, 2> fuzz_;
    dsp::Svf a_, b_;
    dsp::OnePole low_;
    Glide time_, fb_, echo_, dry_, k1_, k2_, top_, lean_, dirty_, out_, square_, depth_;
    StereoGate gate_;
    double phase_ = 0.0, step_ = 0.0, e1_ = 0.0, e2_ = 0.0, round_ = 1.0;
};
} // namespace

void addFuzzTide (Registry& r)
{
    EffectInfo i;
    i.id = "delay.fuzztide"; i.name = "Fuzz Tide";
    i.reference = "Death By Audio Echo Dream 2";
    i.note = "An echo with a modulator that swings its time in a sine or a square, and a fuzz behind everything, so that the tail is squared up and hangs on. "
             "Our own design after the published controls and behaviour.";
    i.params = {
        timeParam ("time", "Time", 30.0, 1000.0, 330.0), percentParam ("delay", "Delay", 75.0), feedbackParam (55.0), percentParam ("fuzz", "Fuzz", 55.0),
        hertzParam ("speed", "Speed", 0.05, 16.0, 1.6, 0.35, true), percentParam ("depth", "Depth", 38.0), choiceParam ("shape", "Shape", { "Sine", "Square" }, 0),
        switchParam ("dry", "Dry", true), noteParam(), noteParam ("ratenote", "Speed Note"), levelParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<FuzzTide> (r, i);
}
} // namespace mr::delay
