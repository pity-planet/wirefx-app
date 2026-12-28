// Two modulated delays with a reverb inside the loop: every pass is more of a cloud.
#include "Grit.h"
#include "Space.h"

namespace mr::delay
{
namespace
{
// A reverb that may stand in a loop with gain one. Two inputs, two outputs and four
// lines meet in one rotation: whatever goes in comes out again, stays inside or is lost,
// and nothing is added at any frequency. The angle sets the decay. It is also how much
// of a sound goes into the lines, so a long reverb lets more of the plain sound pass.
class Cloud
{
public:
    static constexpr double kSeconds[4] { 0.0371, 0.0437, 0.0533, 0.0619 };
    static constexpr double kSmear[2][4] { { 0.0023, 0.0037, 0.0059, 0.0081 }, { 0.0019, 0.0041, 0.0053, 0.0087 } };

    void prepare (double fs)
    {
        fs_ = fs; mean_ = 0.0;
        for (size_t k = 0; k < 4; ++k)
        {
            samples_[k] = (int) (kSeconds[k] * fs) | 1;
            mean_ += 0.25 * samples_[k];
            line_[k].prepare (samples_[k] + 8.0);
            for (size_t c = 0; c < 2; ++c) smear_[c][k].prepare (std::round (kSmear[c][k] * fs), 0.6);
        }
        turn_.prepare (fs / kFilterStep, 30.0);
        clear();
    }
    void clear() noexcept
    {
        for (auto& l : line_) l.clear();
        for (auto& side : smear_) for (auto& s : side) s.clear();
        low_.fill (0.0); count_ = 0;
    }
    // Samples by which the all-passes alone delay the energy of a sound.
    double lag() const noexcept { return std::round (0.020 * fs_); }
    void set (double decay, bool now) noexcept
    {
        // Left of the level after a pass through a line of mean length, for -60 dB after `decay`.
        turn_.to (std::acos (std::pow (10.0, -3.0 * mean_ / (fs_ * decay))), now);
        aim();
    }
    void process (double& l, double& r) noexcept
    {
        if (turn_.moving() && --count_ <= 0) { count_ = kFilterStep; turn_.next(); aim(); }
        for (size_t k = 0; k < 4; ++k) { l = smear_[0][k].process (l); r = smear_[1][k].process (r); }
        std::array<double, 4> s;
        for (size_t k = 0; k < 4; ++k)
        {
            low_[k] = (1.0 - damp_) * line_[k].at (samples_[k] - 1) + damp_ * low_[k]; // never above one
            s[k] = low_[k];
        }
        // The rotation: directions (1, 0, 1, 0) and (0, 1, 0, 1) of the lines against the inputs.
        const double half = 1.0 / std::sqrt (2.0), a = half * (s[0] + s[2]), b = half * (s[1] + s[3]);
        // What the two outputs do not take is lost at the same rate, so that every mode decays alike.
        const double inL = half * sin_ * l, inR = half * sin_ * r;
        l = sin_ * a + cos_ * l; r = sin_ * b + cos_ * r;
        s[0] = cos_ * s[0] - inL; s[2] = cos_ * s[2] - inL; s[1] = cos_ * s[1] - inR; s[3] = cos_ * s[3] - inR;
        // Hadamard matrix: every line feeds all four.
        const double p = s[0] + s[1], q = s[0] - s[1], u = s[2] + s[3], v = s[2] - s[3];
        line_[0].write (0.5 * (p + u)); line_[1].write (0.5 * (q + v)); line_[2].write (0.5 * (p - u)); line_[3].write (0.5 * (q - v));
    }

private:
    void aim() noexcept
    {
        sin_ = std::sin (turn_.value()); cos_ = std::cos (turn_.value());
        // One pole per line: from 6 kHz on the decay takes a third of the time.
        const double w = 2.0 * kPi * std::min (6000.0, 0.45 * fs_) / fs_, r = cos_ * cos_, a = 1.0 - r * r, b = 1.0 - r * r * std::cos (w);
        damp_ = a > 1.0e-9 ? std::clamp ((b - std::sqrt (std::max (0.0, b * b - a * a))) / a, 0.0, 0.98) : 0.0;
    }
    double fs_ = 48000.0, mean_ = 2000.0, damp_ = 0.0, sin_ = 0.0, cos_ = 1.0;
    std::array<Line, 4> line_;
    std::array<int, 4> samples_ {};
    std::array<double, 4> low_ {};
    std::array<std::array<Smear, 4>, 2> smear_;
    Glide turn_;
    int count_ = 0;
};

class Corona : public EchoBlock
{
public:
    enum Param { time, feedback, mix, revmix, revdecay, moddepth, modrate, scale, headroom, note, level };
    static constexpr double kDepth = 0.004;         // seconds at Mod Depth 100
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        const double t = 0.001 * timeMs (time, note), g = share (feedback);
        return std::min (kLongestTail, loopTail (t, g) + (g > 0.0 && share (revmix) > 0.0 ? value (revdecay) : 0.0));
    }

private:
    struct Channel { Line line; FadeTap tap, ahead; Ceiling ceiling; };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_) { c.line.prepare ((4.0 + kDepth) * fs); c.tap.prepare (fs); c.ahead.prepare (fs); }
        cloud_.prepare (fs);
        fb_.prepare (fs, 10.0); cloudy_.prepare (fs, 15.0); balance_.prepare (fs); sweep_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.line.clear(); c.ceiling.clear(); }
        cloud_.clear(); sweep_.clear();
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), samples = 0.001 * timeMs (time, note) * fs, least = Line::kNearest;
        double shortest = 1.0e9;
        for (int k = 0; k < 2; ++k)
        {
            auto& c = ch_[(size_t) k];
            const double place = std::max (samples * (k == 0 ? 1.0 : share (scale)) - 1.0, least);
            // The reverb is fed so much earlier that its cloud gathers around the beat, not behind it.
            const double ahead = std::max (place - cloud_.lag(), least);
            c.tap.to (place, now); c.ahead.to (ahead, now);
            c.ceiling.set (dsp::dbToGain (value (headroom)), dsp::dbToGain (value (headroom)));
            shortest = std::min (shortest, share (revmix) > 0.0 ? ahead : place);
        }
        cloud_.set (value (revdecay), now);
        cloudy_.to (share (revmix), now); fb_.to (share (feedback), now); balance_.set (share (mix), value (level), now);
        sweep_.set (value (modrate), std::min (share (moddepth) * kDepth * fs, 0.95 * (shortest - least)), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), m = cloudy_.next();
            balance_.next(); sweep_.next();
            const double swing[2] { sweep_.sine(), sweep_.sine (0.25) };
            const double w[2] { ch_[0].tap.read (ch_[0].line, swing[0]), ch_[1].tap.read (ch_[1].line, swing[1]) };
            double back[2] { w[0], w[1] };
            if (m > 0.0)
            {
                double a = ch_[0].ahead.read (ch_[0].line, swing[0]), b = ch_[1].ahead.read (ch_[1].line, swing[1]);
                cloud_.process (a, b);
                back[0] += m * (a - w[0]); back[1] += m * (b - w[1]);
            }
            for (int k = 0; k < 2; ++k)
            {
                auto& c = ch_[(size_t) k];
                float& x = k == 0 ? l[i] : r[i];
                c.line.write (c.ceiling.process (x + fb * back[k]));
                x = (float) (balance_.dry.value() * x + balance_.wet.value() * w[k]); // heard before the reverb: the first repeat is clear
            }
        }
    }

    std::array<Channel, 2> ch_;
    Cloud cloud_;
    Glide fb_, cloudy_;
    Balance balance_;
    Sweep sweep_;
};
} // namespace

void addCorona (Registry& r)
{
    EffectInfo i;
    i.id = "delay.corona"; i.name = "Corona";
    i.reference = "Line 6 HX Heliosphere";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The reverb in the loop never adds energy, so long decays keep more of the plain repeat. Headroom 0 dB passes everything up to full scale untouched.";
    i.params = {
        timeParam ("time", "Time", 20.0, 4000.0, 560.0), feedbackParam (45.0), mixParam (43.0), percentParam ("revmix", "Reverb Mix", 75.0),
        { "revdecay", "Reverb Decay", Unit::seconds, 0.3f, 10.0f, 4.5f, 0.4f }, modDepthParam (30.0), hertzParam ("modrate", "Rate", 0.05, 8.0, 0.5, 0.35, true),
        percentParam ("scale", "Scale", 75.0, 10.0, 100.0), decibelParam ("headroom", "Headroom", -18.0, 18.0, 0.0), noteParam(), levelParam(),
    };
    addBlock<Corona> (r, i);
}
} // namespace mr::delay
