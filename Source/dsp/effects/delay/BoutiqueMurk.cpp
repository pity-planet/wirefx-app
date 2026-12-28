// Murk Bucket. No compander here: one compressor stands in front of the chain and inside the
// loop, so notes and repeats are levelled together and a runaway is held where the compressor
// holds it. The buckets leak and smear, and a random hand never leaves the clock alone.
//   in x boost + feedback > compressor (listens to its own output) > buckets > low-pass > tilt > out, feedback
#include "BoutiqueBits.h"

namespace mr::delay
{
namespace
{
using namespace boutique;
class MurkBucket : public EchoBlock
{
public:
    enum Param { time, feedback, tone, mix, level, drift, press, note, hold };
    static constexpr size_t kPlaces = 4096;        // 8192 stages
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), on (hold) ? 1.0 : 1.2 * share (feedback)); }
    int numReadouts() const noexcept override             { return 1; }
    const char* readoutName (int) const noexcept override { return "Gain reduction"; }
    float readout (int) const noexcept override           { return shown_.load (std::memory_order_relaxed); }

private:
    void setup() override
    {
        const double fs = sampleRate();
        place_.assign (2 * kPlaces, 0.0f);
        heavy_.prepare (fs, 0.35); quick_.prepare (fs, 2.6);
        level_.prepare (fs); level_.set (3.0, 210.0);
        bass_.prepare (fs); treble_.prepare (fs); dip_.peak (fs, 420.0, 0.8, -2.5); thin_.set (fs, 40.0);
        time_.prepare (fs, 90.0); fb_.prepare (fs, 15.0); boost_.prepare (fs, 30.0); balance_.prepare (fs); corner_.prepare (fs / kFilterStep, 60.0);
    }
    void clear() noexcept override
    {
        std::fill (place_.begin(), place_.end(), 0.0f);
        for (auto* f : { &in_, &a_, &b_ }) f->reset();
        level_.reset(); bass_.clear(); treble_.clear(); dip_.reset(); thin_.reset(); heavy_.clear(); quick_.clear(); noise_ = dsp::Noise (0x3C6EF372u);
        phase_ = held_ = smear_ = back_ = x1_ = 0.0; gain_ = 1.0; w_ = 0; count_ = 0; tick_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double seconds = 0.001 * timeMs (time, note), tilt = 0.01 * value (tone), lift = 9.0 * std::abs (tilt);
        time_.to (seconds, now);
        corner_.to (std::log (std::clamp (1050.0 / seconds, 1900.0, 4800.0)), now); tune();
        bass_.set (tilt < 0.0 ? lift : 0.0, now); treble_.set (tilt > 0.0 ? lift : 0.0, now); // one end is lifted, as on the pedal
        const double peak = dsp::dbToGain (tilt < 0.0 ? lift : 0.5 * lift);                     // the low-pass takes half of the upper lift
        fb_.to ((on (hold) ? 1.4 : 1.2 * share (feedback)) / peak, now);
        balance_.set (share (mix), value (level), now);
        const int d = choice (drift);
        heavy_.set (d == 2 ? 0.020 : (d == 1 ? 0.006 : 0.0), now); quick_.set (d == 2 ? 0.0075 : (d == 1 ? 0.0022 : 0.0), now);
        const bool heavy = choice (press) == 1;
        ratio_ = heavy ? 4.5 : 1.0; threshold_ = dsp::dbToGain (heavy ? -21.0 : -17.0);
        boost_.to (dsp::dbToGain (heavy ? 14.0 : 5.0), now);
        droop_ = std::exp (-0.35 * seconds);
    }
    void tune() noexcept
    {
        const double fs = sampleRate(), f = std::exp (corner_.value());
        in_.set (fs, 1.3 * f, kButterworth); a_.set (fs, 1.1 * f, 0.54119610); b_.set (fs, 1.1 * f, 1.30656296);
        lag_ = 0.62 / f;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            if (corner_.moving() && --count_ <= 0) { count_ = kFilterStep; corner_.next(); tune(); }
            const double fb = fb_.next();
            const double clock = std::min ((double) kPlaces / std::max (0.004, time_.next() - lag_) * (1.0 + heavy_.next() + quick_.next()), 4.0 * fs), rate = clock / fs;
            balance_.next();
            const double in = boost_.next() * 0.5 * ((double) l[i] + r[i]) + fb * back_, y = gain_ * in, e = level_.process (std::abs (y));
            if ((tick_++ & 7) == 0) want_ = e > threshold_ ? std::pow (threshold_ / e, ratio_) : 1.0;
            gain_ += 0.02 * (48000.0 / fs) * (std::max (want_, 0.02) - gain_);

            const double x = in_.process (y).low;
            double from = 0.0, sum = 0.0, next = (1.0 - phase_) / rate;
            for (; next <= 1.0; next += 1.0 / rate)
            {
                sum += held_ * (next - from); from = next;
                const double v = 0.55 * bent ((x1_ + next * (x - x1_)) / 0.55) + 1.1e-5 * noise_.next();
                smear_ += 0.80 * (v - smear_);        // some charge always stays behind
                w_ = (w_ + 1) % kPlaces;
                held_ = droop_ * place_[w_]; place_[w_] = (float) quiet (smear_);
            }
            phase_ = 1.0 - (next - 1.0) * rate;
            sum += held_ * (1.0 - from);
            x1_ = x;
            back_ = thin_.high (treble_.process (bass_.process (dip_.process (b_.process (a_.process (sum).low).low))));
            const double dry = balance_.dry.value(), wet = 1.5 * balance_.wet.value() * back_;
            l[i] = (float) (dry * l[i] + wet); r[i] = (float) (dry * r[i] + wet);
        }
        shown_.store ((float) std::max (0.0, -dsp::gainToDb (gain_)), std::memory_order_relaxed);
    }

    std::atomic<float> shown_ { 0.0f };
    std::vector<float> place_;
    dsp::Svf in_, a_, b_;
    dsp::Envelope level_;
    Shelf bass_ { Shelf::Kind::low, 260.0 }, treble_ { Shelf::Kind::high, 1500.0 };
    dsp::Biquad dip_;
    dsp::OnePole thin_;
    Wander heavy_ { 0x5BD1E995u }, quick_ { 0x1B873593u };
    dsp::Noise noise_;
    Glide time_, fb_, corner_, boost_;
    Balance balance_;
    double phase_ = 0.0, held_ = 0.0, smear_ = 0.0, back_ = 0.0, x1_ = 0.0, gain_ = 1.0, want_ = 1.0, ratio_ = 1.0, threshold_ = 0.1, droop_ = 1.0, lag_ = 0.0;
    size_t w_ = 0;
    int count_ = 0;
    uint32_t tick_ = 0;
};
} // namespace

void addMurkBucket (Registry& r)
{
    EffectInfo i;
    i.id = "delay.murk"; i.name = "Murk Bucket";
    i.reference = "Fairfield Circuitry Meet Maude";
    i.note = "A dark bucket-brigade echo with a clock that wanders at random and a compressor in front of the chain, inside the loop, which levels notes and repeats and holds a runaway. "
             "Our own design after the published controls and behaviour.";
    i.params = {
        timeParam ("time", "Time", 50.0, 500.0, 380.0), feedbackParam (55.0), percentParam ("tone", "Tone", -20.0, -100.0, 100.0), mixParam (50.0), levelParam(),
        choiceParam ("drift", "Random Drift", { "Off", "Light", "Heavy" }, 2), choiceParam ("press", "Compression", { "Light", "Heavy" }, 1), noteParam(), switchParam ("hold", "Runaway", false),
    };
    addBlock<MurkBucket> (r, i);
}
} // namespace mr::delay
