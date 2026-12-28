// The white digital delay of 1986. The converter stands inside an analog loop, so every repeat is measured in twelve bits
// again, and the time is the clock: a memory of fixed length is filled faster or slower. Turn the time and the pitch bends.
#include "EchoBlock.h"
#include "Net.h"

namespace mr::delay
{
namespace
{
// Follower -> lifting stage, eleven decibels up above 3.3 kHz, and the summing stage that takes them away again.
void chalkFront (Net& n)
{
    n.input ("e");
    n.C ("e", "a", 4.7e-6);    n.R ("a", "m", 56.0e3);
    n.C ("a", "x", 2.2e-9);    n.R ("x", "m", 22.0e3);
    n.R ("m", "o", 22.0e3);    n.C ("m", "o", 47.0e-12);
    n.opamp ("0", "m", "o");
    n.output ("o");
}
void chalkMixer (Net& n)
{
    n.input ("dry");           n.R ("dry", "m", 22.0e3);
    n.input ("wet");           n.C ("wet", "w", 1.0e-6);   n.R ("w", "m", 22.0e3);
    n.R ("m", "o", 56.0e3);    n.C ("m", "o", 68.0e-12);
    n.C ("m", "y", 2.2e-9);    n.R ("y", "o", 22.0e3);
    n.opamp ("0", "m", "o");
    n.C ("o", "z", 10.0e-6);   n.R ("z", "0", 100.0e3);
    n.output ("z");
}

// Converter, memory and converter back, all on one clock that has nothing to do with the rate of the host. Between two
// samples the wave is a cubic; what comes out is a staircase, taken here as its mean over one sample.
class ClockedMemory
{
public:
    static constexpr int kLongest = 16384;                    // words of the L range: 20.5 kHz at 800 ms, four times that at 200 ms
    static constexpr double kFull = 1.0, kSteps = 2048.0;     // volts at full scale, twelve bits

    void prepare() { line_.assign ((size_t) kMask + 1, 0.0f); clear(); }
    void clear() noexcept { std::fill (line_.begin(), line_.end(), 0.0f); in_.fill (0.0); at_ = 0; place_ = 0; phase_ = 0.0; out_ = 0.0; held_ = false; }
    void hold (bool on) noexcept { if (on && ! held_) place_ = 0; held_ = on; }
    bool held() const noexcept { return held_; }

    // `ticks` of the clock in one sample, at most two; `words` is the length of the memory that is used.
    double process (double x, double ticks, int words) noexcept
    {
        in_[0] = in_[1]; in_[1] = in_[2]; in_[2] = in_[3]; in_[3] = x;
        double sum = 0.0, from = 0.0, next = (1.0 - phase_) / ticks;
        while (next < 1.0)
        {
            sum += out_ * (next - from); from = next;
            tick (between (next), words);
            next += 1.0 / ticks;
        }
        phase_ = 1.0 - (next - 1.0) * ticks;
        return sum + out_ * (1.0 - from);
    }

private:
    static constexpr uint32_t kMask = 65535;
    static constexpr int kSeam = 160;                         // words over which a held loop closes
    double between (double t) const noexcept
    {
        const double a = in_[0], b = in_[1], c = in_[2], d = in_[3];
        return (((0.5 * (d - a) + 1.5 * (b - c)) * t + a - 2.5 * b + 2.0 * c - 0.5 * d) * t + 0.5 * (c - a)) * t + b;
    }
    void tick (double x, int words) noexcept
    {
        if (held_)
        {
            const uint32_t from = at_ - (uint32_t) words + (uint32_t) place_;
            out_ = line_[from & kMask];
            const int left = words - place_;
            if (left <= kSeam) { const double g = 1.0 - (double) left / kSeam; out_ += g * (line_[(from - (uint32_t) words) & kMask] - out_); }
            if (++place_ >= words) place_ = 0;
            return;
        }
        out_ = line_[(at_ - (uint32_t) words) & kMask];
        line_[at_ & kMask] = (float) (std::nearbyint (std::clamp (x / kFull, -1.0, 1.0 - 1.0 / kSteps) * kSteps) / kSteps * kFull);
        ++at_;
    }
    std::vector<float> line_;
    std::array<double, 4> in_ {};
    uint32_t at_ = 0;
    int place_ = 0;
    double phase_ = 0.0, out_ = 0.0;
    bool held_ = false;
};

// Low-pass of the fifth order, once in front of the converter and once behind it.
struct SteepSeven
{
    void set (double fs, double hz) noexcept { pole.set (fs, hz); a.lowpass (fs, hz, 0.618); b.lowpass (fs, hz, 1.618); }
    void clear() noexcept { pole.reset(); a.reset(); b.reset(); }
    double process (double x) noexcept { return b.process (a.process (pole.low (x))); }
    dsp::OnePole pole;
    dsp::Biquad a, b;
};

class ChalkLine : public EchoBlock
{
public:
    enum Param { elevel, fback, dtime, mode, pedal, note, output, level };
    enum Mode { s50, m200, l800, holding };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return choice (mode) == holding ? (on (pedal) ? kLongestTail : 0.1) : loopTail (seconds(), loopGain()); }
    int numReadouts() const noexcept override              { return 1; }
    const char* readoutName (int) const noexcept override  { return "Time ms"; }
    float readout (int) const noexcept override            { return shown_.load (std::memory_order_relaxed); }

private:
    static constexpr double kRest = 3.6;                      // op-amps on nine volts
    int words() const noexcept { constexpr int w[] { 1024, 4096, 16384, 16384 }; return w[choice (mode)]; }
    // From a quarter of the range to all of it.
    double seconds() const noexcept
    {
        constexpr double top[] { 0.050, 0.200, 0.800, 0.800 };
        const double most = top[choice (mode)];
        if (choice (note) > 0) return 0.001 * noteMs (choice (note), bpm(), 250.0 * most, 1000.0 * most);
        return most * (0.25 + 0.075 * value (dtime));
    }
    double loopGain() const noexcept { return 1.03 * 0.1 * value (fback); }

    struct Channel
    {
        Net front, mixer;
        SteepSeven before, after;
        dsp::OnePole low;                                     // 40 Hz, the lower end of the delay sound
        ClockedMemory memory;
        double back = 0.0;
        void clear() noexcept { front.reset(); mixer.reset(); before.clear(); after.clear(); low.reset(); memory.clear(); back = 0.0; }
    };

    void setup() override
    {
        const double fs = sampleRate();
        over_ = fs > 60000.0 ? 1 : 2;
        const double rate = fs * over_;
        for (auto& c : ch_)
        {
            c.front = Net(); c.mixer = Net(); chalkFront (c.front); chalkMixer (c.mixer);
            for (auto* n : { &c.front, &c.mixer }) { [[maybe_unused]] const bool ok = n->prepare (rate); assert (ok); }
            c.before.set (rate, 7600.0); c.after.set (rate, 7600.0); c.low.set (rate, 40.0);  // both together: 3 dB down at 7 kHz
            c.memory.prepare();
        }
        for (auto& u : up_) u.setFactor (over_);
        time_.prepare (fs, 60.0, 1.0);
        for (auto* g : { &fb_, &wet_, &apart_, &level_ }) g->prepare (fs, 8.0);
        hush_.prepare (fs, 1.5);
    }
    void clear() noexcept override { for (auto& c : ch_) c.clear(); for (auto& u : up_) u.reset(); gate_.reset(); used_ = words(); }
    void update (bool now) noexcept override
    {
        if (now) used_ = words();
        time_.to (seconds(), now);
        const bool loop = choice (mode) == holding;
        fb_.to (loop ? 0.0 : loopGain(), now);
        wet_.to (loop && ! on (pedal) ? 0.0 : 0.1 * value (elevel), now);
        apart_.to (choice (output) == 1 ? 1.0 : 0.0, now); level_.to (dsp::dbToGain (value (level)), now);
        hush_.to (1.0, now);
        if (now) for (auto& c : ch_) c.memory.hold (loop && on (pedal));
    }
    double run (Channel& c, double x, double ticks, double& alone) noexcept
    {
        const double p = std::clamp (c.front.process (x), -kRest, kRest);
        const double wet = c.after.process (c.low.high (c.memory.process (c.before.process (p + c.back), ticks, used_)));
        c.back = fb_.value() * wet;
        const double heard = hush_.value() * wet_.value() * wet, in[2] { (1.0 - apart_.value()) * p, heard };
        alone = x;
        c.mixer.process (in);
        return std::clamp (c.mixer.out (0), -1.15 * kRest, 1.15 * kRest);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        if (gate_.step (l, r, n, false, tailSeconds() * sampleRate())) { ch_[1] = ch_[0]; up_[1] = up_[0]; }
        const bool two = gate_.stereo(), want = choice (mode) == holding && on (pedal);
        for (int i = 0; i < n; ++i)
        {
            fb_.next(); wet_.next(); apart_.next(); hush_.next();
            const double gain = level_.next(), seconds = time_.next();
            // The length of the memory changes in silence, and so does a loop that begins or ends.
            if (used_ != words() || ch_[0].memory.held() != want)
            {
                hush_.set (0.0);
                if (! hush_.moving()) { used_ = words(); for (auto& c : ch_) c.memory.hold (want); hush_.set (1.0); }
            }
            const double ticks = std::clamp (used_ / seconds, 5000.0, 90000.0) / (sampleRate() * over_);
            const double a = l[i] * kFullScaleVolts, b = r[i] * kFullScaleVolts;
            double plain = 0.0;
            const double y = up_[0].process (a, [&] (double v) noexcept { return run (ch_[0], v, ticks, plain); });
            const double z = two ? up_[1].process (b, [&] (double v) noexcept { return run (ch_[1], v, ticks, plain); }) : y;
            // A plug in DIRECT OUT: the delay alone from the first jack, the guitar from the second.
            const double s = apart_.value();
            l[i] = (float) (gain * (y + 0.5 * s * (z - y)) / kFullScaleVolts);
            r[i] = (float) (gain * ((1.0 - s) * z + s * 0.5 * (a + b)) / kFullScaleVolts);
        }
        shown_.store ((float) (1000.0 * time_.value()), std::memory_order_relaxed);
    }

    std::array<Channel, 2> ch_;
    std::array<dsp::Oversampler, 2> up_;
    TimeGlide time_;
    Glide fb_, wet_, apart_, level_, hush_;
    StereoGate gate_;
    int over_ = 2, used_ = 16384;
    std::atomic<float> shown_ { 0.0f };
};
} // namespace

void addChalkLine (Registry& r)
{
    EffectInfo i;
    i.id = "delay.chalk-line"; i.name = "Chalk Line";
    i.reference = "BOSS DD-3 Digital Delay"; i.method = Method::behavioural;
    i.note = "The model with the converter in an analog loop, as it was made until about 2014: twelve bits, measured anew at every repeat, and a clock that sets the time, so that turning D.Time bends the pitch. Both are described, the second by the manual for Hold. "
             "Times, the 40 Hz to 7 kHz of the delay sound, Hold and Direct Out follow the owner's manual and page 3 of the service notes. The lift in front of the converter and the sum behind it have the values of the circuit diagram on pages 16 and 17, which belongs to the later board. "
             "How many words the memory has is not published: 16384 are taken, a clock of 20.5 kHz at 800 ms. The slope of the filters, full scale and the end of F.Back just past endless are ours. "
             "Note, Output and Level are additions; Hold Pedal is the foot switch, which only Hold needs.";
    i.params = {
        knobParam ("elevel", "E.Level", 5.0), knobParam ("fback", "F.Back", 3.5), knobParam ("dtime", "D.Time", 5.5),
        choiceParam ("mode", "Mode", { "S 50 ms", "M 200 ms", "L 800 ms", "Hold" }, 2), switchParam ("pedal", "Hold Pedal", false),
        noteParam(), choiceParam ("output", "Output", { "Output", "Output + Direct Out" }, 0), decibelParam ("level", "Level", -12.0, 12.0, 0.0),
    };
    addBlock<ChalkLine> (r, i);
}
} // namespace mr::delay
