// Crumble Chip. A memory with one bit per place: each bit says only up or down, and the size of
// the step follows how long the bits agree. A long time means a slow clock, and then the steps
// are too few for what is played: loud notes tear, soft ones rustle. The preamplifier sits
// in front of the memory and inside the loop, so every pass is broken up once more.
//   in + sum > preamplifier > one-bit coder > 44000 places > decoder > steep low-pass > out, sum
#include "BoutiqueBits.h"

namespace mr::delay
{
namespace
{
using namespace boutique;
class CrumbleChip : public EchoBlock
{
public:
    enum Param { time, feedback, attack, level, sharp, havoc, havoclevel, division, note, modrate, moddepth, mix };
    static constexpr double kPlaces = 44000.0, kLeast = 0.0012, kMost = 0.10;
    static constexpr size_t kMask = 65535;
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (havoc) ? kLongestTail : loopTail (seconds(), 1.12 * share (feedback) * std::pow (stage(), 0.35)); }

private:
    double seconds() const noexcept
    {
        constexpr double part[3] { 1.0, 0.75, 2.0 / 3.0 };
        return std::max (0.040, 0.001 * timeMs (time, note) * part[choice (division)]);
    }
    double stage() const noexcept { return dsp::dbToGain (21.0 * share (attack)); }
    void setup() override
    {
        const double fs = sampleRate();
        bits_.assign (kMask + 1, 0.0f); fastest_ = std::min (4.0 * fs, 200000.0);
        low_.set (fs, 85.0);
        time_.prepare (fs, 90.0); corner_.prepare (fs / kFilterStep, 25.0);
        for (auto* g : { &fb_, &gain_, &trim_, &wet_ }) g->prepare (fs, 25.0);
        balance_.prepare (fs); sweep_.prepare (fs); wander_.prepare (fs, 1.7); wander_.set (0.0016, true);
    }
    void clear() noexcept override
    {
        std::fill (bits_.begin(), bits_.end(), 0.0f);
        smooth_.clear(); low_.reset(); pre_.clear(); up_.reset(); down_.reset(); sweep_.clear(); wander_.clear();
        w_ = 0; run_ = 0; phase_ = guess_ = held_ = x1_ = back_ = 0.0; stepSize_ = kLeast; count_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double t = seconds(), g = stage();
        time_.to (t, now);
        corner_.to (std::log (std::clamp (900.0 / t, 1500.0, 6500.0) * std::exp2 (2.4 * share (sharp) - 1.5)), now); smooth_.set (sampleRate(), std::exp (corner_.value()));
        gain_.to (g, now); trim_.to (std::pow (g, -0.65), now);
        fb_.to (on (havoc) ? 1.0 + 1.6 * share (havoclevel) : 1.12 * share (feedback), now);
        balance_.set (share (mix), 0.0, now); wet_.to (dsp::dbToGain (value (level)), now);
        sweep_.set (value (modrate), 0.045 * share (moddepth) * t, now);
    }
    void code (double x, double clock) noexcept
    {
        const bool up = x > guess_;
        run_ = ((run_ << 1) | (up ? 1u : 0u)) & 7u;
        stepSize_ += run_ == 0u || run_ == 7u ? 1500.0 / clock * (kMost - stepSize_) : 120.0 / clock * (kLeast - stepSize_);
        guess_ = std::clamp (0.9992 * guess_ + (up ? stepSize_ : -stepSize_), -1.3, 1.3);
        bits_[++w_ & kMask] = (float) guess_;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            if (corner_.moving() && --count_ <= 0) { count_ = kFilterStep; corner_.next(); smooth_.set (fs, std::exp (corner_.value())); }
            sweep_.next(); balance_.next();
            const double t = (time_.next() + sweep_.sine()) * (1.0 + wander_.next());
            // Down to 220 ms the whole memory is used; below, the clock is at its fastest and the memory is cut short.
            const double clock = std::min (fastest_, kPlaces / t), rate = clock / fs;
            const auto far = (size_t) std::clamp (t * clock, 32.0, kPlaces);
            double v[2];
            up_.up (0.5 * ((double) l[i] + r[i]) + fb_.next() * back_, v[0], v[1]);
            const double k = gain_.next() / 0.62;
            for (double& s : v) s = pre_.process (k * s, 0.32);
            const double x = 0.62 * trim_.next() * down_.down (v[0], v[1]);
            double from = 0.0, sum = 0.0, next = (1.0 - phase_) / rate;
            for (; next <= 1.0; next += 1.0 / rate)
            {
                sum += held_ * (next - from); from = next;
                code (x1_ + next * (x - x1_), clock);
                held_ = bits_[(w_ - far) & kMask];
            }
            phase_ = 1.0 - (next - 1.0) * rate;
            sum += held_ * (1.0 - from);
            x1_ = x;
            back_ = low_.high (smooth_.process (sum));
            const double dry = balance_.dry.value(), wet = balance_.wet.value() * wet_.next() * back_;
            l[i] = (float) (dry * l[i] + wet); r[i] = (float) (dry * r[i] + wet);
        }
    }

    std::vector<float> bits_;
    size_t w_ = 0;
    unsigned run_ = 0;
    double fastest_ = 192000.0, phase_ = 0.0, guess_ = 0.0, stepSize_ = kLeast, held_ = 0.0, x1_ = 0.0, back_ = 0.0;
    dsp::HalfBand<12> up_ { 0.02 }, down_ { 0.02 };
    Round pre_;
    Steep smooth_;
    dsp::OnePole low_;
    Glide time_, corner_, fb_, gain_, trim_, wet_;
    Balance balance_;
    Sweep sweep_;
    Wander wander_ { 0x71D67FFFu };
    int count_ = 0;
};
} // namespace

void addCrumbleChip (Registry& r)
{
    EffectInfo i;
    i.id = "delay.crumble"; i.name = "Crumble Chip";
    i.reference = "Caroline Guitar Company Kilobyte";
    i.note = "A one-bit echo memory whose clock slows down as the time gets longer, with a preamplifier of up to 21 dB in the loop that breaks the repeats up, and a switch that sends it into oscillation. "
             "Our own design after the published controls and behaviour.";
    i.params = {
        timeParam ("time", "Clock", 40.0, 600.0, 340.0), percentParam ("feedback", "Sum", 50.0), percentParam ("attack", "Attack", 60.0), levelParam(), percentParam ("sharp", "Sharpness", 60.0),
        switchParam ("havoc", "Havoc", false), percentParam ("havoclevel", "Havoc Level", 50.0), choiceParam ("division", "Division", { "1/4", "1/8D", "1/4T" }, 0),
        noteParam(), modRateParam(), modDepthParam (12.0), mixParam (50.0),
    };
    addBlock<CrumbleChip> (r, i);
}
} // namespace mr::delay
