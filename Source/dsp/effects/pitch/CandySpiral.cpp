// EarthQuaker Devices Rainbow Machine: a small reverb chip that runs the pitch program of its
// own ROM, on a clock that a knob slows down, with an analogue loop around it.
//
// What is known, and from where:
//   The maker's manual: Pitch from a fourth below to a third above with unison in the middle;
//   Tracking is the lag; Secondary goes on in the direction of Pitch; Magic feeds both voices
//   back on themselves and each other. The chip's data sheet and application note 1: the
//   program shifts by up to a quarter of the speed either way, which is just that fourth and
//   that third; two read places half a window of 4096 samples apart, with straight lines
//   between samples and a cross-fade in eighths of the window. A tracing of the board that
//   was published by a maker of kits: Tracking turns the clock (1 nF, 4.7 to 29.7 kOhm), the
//   left output runs into the right input, so the second voice is the first one shifted
//   again, and the loop is an op-amp of gain 1 to 3.5 with diodes across it, mixed half and
//   half with the guitar.
//
// Values are in volts and ohms; 1.0 of the block is 4.36 V.
#include "Boutique.h"
#include "BlockTools.h"

namespace mr::pitch
{
namespace spiral
{
enum Param : int
{
    pPrimary, pPitch, pSecondary, pMagic, pTone, pTracking, pMagicOn, pDry, pSpread, pLevel, pVoice, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.candy-spiral";
    i.name = "Candy Spiral";
    i.category = "Pitch";
    i.reference = "EarthQuaker Devices Rainbow Machine";
    i.method = Method::behavioural;
    i.note = "The chip of the original with its pitch program: two read places chase each other through a window that Tracking "
             "makes longer by slowing the clock, 26 to 103 ms behind. The second voice is the first one shifted again; Magic "
             "sends both round. Lags outside that range, Dry, Spread, Level and the plain octave are ours.";
    i.params = {
        knob ("primary", "Primary", Unit::percent, 0.0f, 200.0f, 95.0f),
        knob ("pitch", "Pitch", Unit::semitones, -5.0f, 4.0f, 4.0f),
        knob ("secondary", "Secondary", Unit::percent, -100.0f, 100.0f, 45.0f),
        knob ("magic", "Magic", Unit::percent, 0.0f, 100.0f, 68.0f),
        knob ("tone", "Tone", Unit::hertz, 400.0f, 14000.0f, 7000.0f, 0.4f),
        knob ("tracking", "Tracking", Unit::milliseconds, 0.0f, 500.0f, 110.0f, 0.5f, true),
        toggle ("magicOn", "Magic On", true),
        knob ("dry", "Dry", Unit::percent, 0.0f, 100.0f, 80.0f),
        knob ("spread", "Spread", Unit::percent, 0.0f, 100.0f, 50.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -3.0f),
        pick ("voice", "Second Voice", { "Shifted again", "Octave" }, 0),
    };
    return i;
}

constexpr double kVolts = 4.36;
constexpr double kFull = 1.5;                               // the converters clip at 3 V from peak to peak
constexpr double kFastest = 80000.0, kSlowest = 20200.0;    // the RC clock at the two ends of Tracking
constexpr double kWindow = 4096.0, kInside = 32.0;          // samples of the window; what the converters take
constexpr double kInput = 1.0 + 10.0 / 4.7, kDryShare = 15.0 / 62.0;
// The maker's manual of 2020 has the harmony as loud as the guitar at about two o'clock, with a boost above. That is
// 100 % here; the traced board, wide open, stays 1.3 dB below (the maker calls the second version twice as loud).
constexpr double kUnity = 1.3;

// Four points, third order: y[0] is the oldest, the place lies between y[1] and y[2].
double hermite (const std::array<double, 4>& y, double f) noexcept
{
    const double c1 = 0.5 * (y[2] - y[0]), c2 = y[0] - 2.5 * y[1] + 2.0 * y[2] - 0.5 * y[3], c3 = 0.5 * (y[3] - y[0]) + 1.5 * (y[1] - y[2]);
    return ((c3 * f + c2) * f + c1) * f + y[1];
}
void slide (std::array<double, 4>& y, double x) noexcept { y[0] = y[1]; y[1] = y[2]; y[2] = y[3]; y[3] = x; }

// Six poles, as steep as a converter needs to be here.
class Steep
{
public:
    void reset() noexcept { for (auto& f : f_) f.reset(); }
    void set (double fs, double hz) noexcept { constexpr double q[3] { 0.5176, 0.7071, 1.9319 }; for (size_t k = 0; k < 3; ++k) f_[k].set (fs, hz, q[k]); }
    double next (double x) noexcept { for (auto& f : f_) x = f.process (x).low; return x; }
private:
    std::array<dsp::Svf, 3> f_;
};

// The chip: two channels, each a window of memory that is read at two places at once. A ramp
// moves both; where one of them has to jump, only the other is heard.
class Chip
{
public:
    void prepare() { for (auto& m : memory_) m.prepare ((int) kWindow + 4); }
    void reset() noexcept { for (auto& m : memory_) m.reset(); ramp_ = { 0.3, 0.3 }; }
    // `move`: how much faster than the clock the memory is read, one for each channel.
    std::array<double, 2> tick (double left, double right, const std::array<double, 2>& move, double window) noexcept
    {
        std::array<double, 2> y;
        const double in[2] { left, right };
        for (size_t k = 0; k < 2; ++k)
        {
            memory_[k].push (in[k]);
            double& p = ramp_[k];
            p -= move[k] / window; p -= std::floor (p);
            const double q = p < 0.5 ? p + 0.5 : p - 0.5;
            const double a = std::clamp (4.0 * std::min (p, 1.0 - p) - 0.5, 0.0, 1.0);
            y[k] = a * memory_[k].readLinear (p * (window - 1.0)) + (1.0 - a) * memory_[k].readLinear (q * (window - 1.0));
        }
        return y;
    }
private:
    std::array<dsp::DelayLine, 2> memory_;
    std::array<double, 2> ramp_ { 0.3, 0.3 };
};

// The op-amp of the loop: gain 1 + Magic / 10 kOhm, with 2.2 nF and two diodes across the knob.
class Loop
{
public:
    void prepare (double fs) noexcept { c_ = 2.0 * fs * 2.2e-9; }
    void reset() noexcept { y_ = i_ = 0.0; }
    double next (double v, double ohms) noexcept
    {
        constexpr double is = 2.52e-9, vt = 1.752 * 0.02585;
        const double g = 1.0 / std::max (ohms, 10.0), push = v * 1.0e-4 + c_ * y_ + i_;
        double y = std::clamp (y_, -0.8, 0.8);
        for (int k = 0; k < 6; ++k)
        {
            const double e = std::exp (y / vt), f = c_ * y + g * y + is * (e - 1.0 / e) - push, slope = c_ + g + is / vt * (e + 1.0 / e);
            const double step = std::clamp (f / slope, -0.08, 0.08);
            y -= step;
            if (std::abs (step) < 1.0e-7) break;
        }
        i_ = c_ * (y - y_) - i_;            // the current of the capacitor
        y_ = y;
        return v + y;
    }
private:
    double c_ = 0.0, y_ = 0.0, i_ = 0.0;
};

// A resistor and a capacitor in line, seen from the node behind them.
struct Branch
{
    double rc = 1.0, h = 0.0;
    void prepare (double fs, double farad) noexcept { rc = 0.5 / (fs * farad); }
    double conduct (double ohms) const noexcept { return 1.0 / (ohms + rc); }
    void step (double source, double node, double g) noexcept { h += 2.0 * rc * (source - h - node) * g; }
};

class CandySpiral : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        chip_.reset(); loop_.reset(); wobble_.reset();
        for (auto& f : before_) f.reset();
        for (auto& f : after_) f.reset();
        for (auto& f : inside_) f.reset();
        for (auto& p : tone_) p.reset();
        for (auto& e : extra_) e.reset();
        for (auto& e : codec_) e.reset();
        for (auto* a : { &in_[0], &in_[1], &out_[0], &out_[1] }) a->fill (0.0);
        guitar_.h = across_.h = round_.h = 0.0;
        for (auto* g : { &move1_, &move2_, &magic_, &closed_, &primary_, &second_, &dry_, &spread_, &level_, &clock_, &window_, &more_, &cut_ }) g->snap();
        o1_ = o2_ = 0.0; at_ = 0.0; turn_ = 0; clockNow_ = 0.0;
    }

    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--turn_ <= 0) { turn_ = kTurn; retune(); }

            // The node where the guitar, the first voice and the loop meet, each through 1 kOhm.
            const double left = kInput * kVolts * b.left[i], right = kInput * kVolts * b.right[i], x = 0.5 * (left + right);
            const double fb = loop_.next (o1_, 25000.0 * magic_.next()), on = closed_.next();
            constexpr double gs = 1.0e-3, gi = 1.0e-5;
            const double ga = guitar_.conduct (1000.0), gb = across_.conduct (1000.0), open = on > 1.0e-4 ? 2000.0 * (1.0 / on - 1.0) : 1.0e9;
            const double gc = round_.conduct (open), sum = ga + gs + gi, sumB = gb + gs + gi, gg = 1.0e-4 * (1.0 + on);
            const double node = (gs * ((x - guitar_.h) * ga / sum + (o1_ - across_.h) * gb / sumB) + (fb - round_.h) * gc)
                              / (2.0 * gs + gc + gg - gs * gs * (1.0 / sum + 1.0 / sumB));
            const double inL = ((x - guitar_.h) * ga + node * gs) / sum, inR = ((o1_ - across_.h) * gb + node * gs) / sumB;
            guitar_.step (x, inL, ga); across_.step (o1_, inR, gb); round_.step (fb, node, gc);
            slide (in_[0], before_[0].next (inL)); slide (in_[1], before_[1].next (inR));

            // As many ticks of the chip's clock as fall into this sample.
            const double window = window_.next(), rate = clockNow_ / fs();
            const std::array<double, 2> move { move1_.next(), move2_.next() };
            at_ += rate;
            while (at_ >= 1.0)
            {
                at_ -= 1.0;
                const double f = std::clamp (1.0 - at_ / rate, 0.0, 1.0);
                codec_[0].push (full (hermite (in_[0], f))); codec_[1].push (full (hermite (in_[1], f)));
                const auto y = chip_.tick (codec_[0].tap ((int) kInside), codec_[1].tap ((int) kInside), move, window);
                slide (out_[0], inside_[0].next (y[0])); slide (out_[1], inside_[1].next (y[1]));
            }
            const double more = more_.next();
            for (size_t k = 0; k < 2; ++k)
            {
                extra_[k].push (after_[k].next (hermite (out_[k], at_)));
                (k == 0 ? o1_ : o2_) = more <= 1.0 ? extra_[k].tap (0) : extra_[k].read (more);
            }

            // Two knobs, then the tone knob, then the stage that adds the guitar. The tone knob hangs on
            // the summing point of that stage: turned dark, the guitar itself gets a little brighter.
            const double near = 1.0 - 0.75 * spread_.next(), one = primary_.next() * o1_, two = second_.next() * o2_;
            const double dry = dry_.next() * kDryShare, g = level_.next() / kVolts;
            const double wet[2] { one + near * two, near * one + two }, guitar[2] { dry * left, dry * right };
            for (size_t k = 0; k < 2; ++k)
            {
                const double w = tone_[k].low (0.05 * (guitar[k] * ohms_ - wet[k] * (20.0 - ohms_)));
                (k == 0 ? b.left : b.right)[i] = (float) (g * (guitar[k] * (1.0 + share_) - share_ * w));
            }
        }
        showVoiceDelay ((0.5 * window_.value() + kInside) * fs() / std::max (1.0, clockNow_) + more_.value());
    }

    double tailSeconds() const noexcept override
    {
        const double round = isOn (pMagicOn) ? 0.47 * (1.0 + 2.5 * share (pMagic)) : 0.23, once = 0.05 + 0.0021 * value (pTracking);
        return round > 0.9 ? 60.0 : 0.3 + once * (1.0 + 6.91 / -std::log (round));
    }

private:
    static constexpr int kTurn = 16;

    static double full (double v) noexcept
    {
        v /= kFull;
        const double a = std::abs (v);
        return kFull * (a <= 0.85 ? v : std::copysign (0.85 + 0.15 * std::tanh ((a - 0.85) / 0.15), v));
    }
    // What a 10 kOhm knob lets through that feeds 10 kOhm, against fully open.
    static double knobLaw (double x) noexcept
    {
        if (x >= 1.0) return x;
        const double low = 10.0 * x / (1.0 + x);
        return low / (low + 10.0 * (1.0 - x) + 1.0) * 1.2;
    }
    void retune() noexcept
    {
        // An RC clock is never quite still: with the pitch in the middle that is what makes a chorus of it.
        clockNow_ = std::exp2 (clock_.next()) * (1.0 + 0.004 * wobble_.next());
        const double hz = 0.44 * std::min (clockNow_, fs());
        for (auto& f : before_) f.set (fs(), hz);
        for (auto& f : after_) f.set (fs(), hz);
        for (auto& f : inside_) f.set (clockNow_, std::min (0.46 * clockNow_, 0.44 * fs()));
        // From the corner of the tone knob to its place: 47 nF at the wiper of 10 kOhm.
        const double tone = std::exp2 (cut_.next()), kilo = std::min (4.999, 1.0e-3 / (2.0 * kPi * tone * 47.0e-9));
        ohms_ = 10.0 - std::sqrt (100.0 - 20.0 * kilo); share_ = 10.0 / (20.0 - ohms_);
        for (auto& p : tone_) p.set (fs(), tone);
    }
    void setUp (int) override
    {
        chip_.prepare(); loop_.prepare (fs());
        for (auto& e : extra_) e.prepare ((int) (0.41 * fs()));
        for (auto& e : codec_) e.prepare ((int) kInside + 4);
        guitar_.prepare (fs(), 1.0e-6); across_.prepare (fs(), 1.0e-6); round_.prepare (fs(), 0.5e-6);
        wobble_.prepare (fs() / kTurn, 0.7);
        for (auto* g : { &move1_, &move2_ }) g->prepare (fs(), 1.5);
        for (auto* g : { &magic_, &closed_, &primary_, &second_, &dry_, &spread_, &level_ }) g->prepare (fs(), 10.0);
        for (auto* g : { &clock_, &cut_ }) g->prepare (fs() / kTurn, 40.0);
        window_.prepare (fs(), 60.0); more_.prepare (fs(), 90.0);
    }
    void changed (int) noexcept override
    {
        // The program moves by a quarter of the speed at most. The middle of the knob is not quite unison: the
        // maker's own chorus setting has it there and lets the stars fall.
        const double one = std::clamp (ratioOf (value (pPitch)) - 1.0, -0.25, 0.25) - 0.002;
        const bool up = one > 0.0, against = value (pSecondary) < 0.0;
        double two = against ? (1.0 - one) / (1.0 + one) - 1.0 : one;
        if (whole (pVoice) == 1 && std::abs (value (pPitch)) > 0.05f) two = up != against ? 1.0 : -0.5;
        move1_.set (one); move2_.set (two);
        magic_.set (share (pMagic)); closed_.set (isOn (pMagicOn) ? 1.0 : 0.0);
        primary_.set (kUnity * knobLaw (share (pPrimary)) / 1.2); second_.set (kUnity * knobLaw (std::abs (share (pSecondary))) / 1.2);
        dry_.set (share (pDry)); spread_.set (share (pSpread)); level_.set (gain (pLevel)); cut_.set (std::log2 (value (pTone)));

        // Tracking: first the clock, from its fastest to its slowest; below that the window gets shorter, beyond it a
        // plain delay is added.
        const double lag = 0.001 * value (pTracking), middle = 0.5 * kWindow + kInside, fastest = middle / kFastest, slowest = middle / kSlowest;
        clock_.set (std::log2 (std::clamp (middle / std::max (lag, 1.0e-4), kSlowest, kFastest)));
        window_.set (std::clamp (kWindow * lag / fastest, 512.0, kWindow));
        more_.set (std::max (0.0, lag - slowest) * fs());
    }

    Chip chip_;
    Loop loop_;
    Drift wobble_ { 0x7A3C11E5u };
    Branch guitar_, across_, round_;
    std::array<Steep, 2> before_, after_, inside_;
    std::array<dsp::OnePole, 2> tone_;
    std::array<dsp::DelayLine, 2> extra_, codec_;
    std::array<std::array<double, 4>, 2> in_ {}, out_ {};
    Glide move1_, move2_, magic_, closed_, primary_, second_, dry_, spread_, level_, clock_, window_, more_, cut_;
    double o1_ = 0.0, o2_ = 0.0, at_ = 0.0, clockNow_ = 32768.0, ohms_ = 1.0, share_ = 0.5;
    int turn_ = 0;
};
} // namespace spiral

void addCandySpiral (Registry& r) { addBlock<spiral::CandySpiral> (r, spiral::info()); }
} // namespace mr::pitch
