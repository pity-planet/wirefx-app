// A sustainer that hears every register by itself: four bands with a gain each, tied so
// that none of them runs away from the others.
#include "ToneTilt.h"

namespace mr::dynamics
{
namespace
{
// Four bands with a gain each, tied so that none of them runs away from the others.
class Registers : public DynBlock
{
public:
    explicit Registers (const EffectInfo& info, double a, double b, double c) : DynBlock (info), hz_ { a, b, c } {}

    void prepare (double fs, int) override
    {
        fs_ = fs;
        for (auto& f : follower_) f.prepare (fs, longestHold());
        for (auto& s : split_) s.set (fs, hz_[0], hz_[1], hz_[2]);
        for (auto* g : { &amount_, &slope_, &level_, &direct_ }) g->prepare (fs, 12.0);
        tilt_.prepare (fs);
        glide_ = 1.0 - std::exp (-1000.0 / (4.0 * fs));
        watch_.prepare (fs);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        for (auto* g : { &amount_, &slope_, &level_, &direct_ }) g->snap();
        for (auto& f : follower_) f.reset();
        for (auto& s : split_) s.reset();
        for (double& g : gain_) g = resting();
        for (double& w : weight_) w = 0.0;
        tilt_.reset(); watch_.reset();
        show (0.0);
    }
    void process (Block& b) noexcept override
    {
        if (watch_.starts (b)) { split_[1] = split_[0]; tilt_.copy(); }
        const bool stereo = watch_.two();
        const int channels = stereo ? 2 : 1;
        for (int i = 0; i < b.numSamples; ++i)
        {
            tilt_.tick();
            const double in[2] { b.left[i], b.right[i] };
            double x[2][4] {};
            for (int c = 0; c < channels; ++c) split_[(size_t) c].process (in[c], x[c]);
            const double amount = amount_.next(), s = slope_.next(), o = level_.next(), d = direct_.next();

            double wanted[4], heardDb[4], sum = 0.0, votes = 0.0;
            for (int n = 0; n < 4; ++n)
            {
                auto& f = follower_[(size_t) n];
                const double heard = stereo ? std::max (std::abs (x[0][n]), std::abs (x[1][n])) : std::abs (x[0][n]);
                heardDb[n] = f.levelDb (heard);
                wanted[n] = own (f, n, heardDb[n], amount, s);
            }
            for (int n = 0; n < 4; ++n)
            {
                // A band has a say in the average when it holds more than silence and more than what
                // leaks into it from its neighbours: 18, 45 or 70 dB below them.
                constexpr double leak[4] { 0.0, 18.0, 45.0, 70.0 };
                double least = -75.0;
                for (int m = 0; m < 4; ++m) if (m != n) least = std::max (least, heardDb[m] - leak[std::abs (m - n)]);
                const double vote = std::clamp ((heardDb[n] - least) / 4.0, 0.0, 1.0);
                weight_[n] += (vote > weight_[n] ? 0.02 : 2.0e-4) * std::min (1.0, 48000.0 / fs_) * (vote - weight_[n]);
                sum += weight_[n] * wanted[n]; votes += weight_[n];
            }
            double y[2] {};
            for (int n = 0; n < 4; ++n)
            {
                double g = wanted[n];
                if (votes > 0.05) { const double mean = sum / votes, share = std::min (1.0, votes); g = lerpDb (g, std::clamp (g, mean - 0.5 * kSpread, mean + 0.5 * kSpread), share); }
                gain_[n] += glide_ * (g - gain_[n]);
                const double k = fromDb (gain_[n]);
                for (int c = 0; c < channels; ++c) y[c] += k * x[c][n];
            }
            for (int c = 0; c < channels; ++c) y[c] = o * tilt_.process (c, y[c]) + d * in[c];
            b.left[i] = toFloat (y[0]); b.right[i] = stereo ? toFloat (y[1]) : b.left[i];
        }
        show (shown());
    }

protected:
    static constexpr double kSpread = 6.0;
    static double lerpDb (double a, double b, double t) noexcept { return a + t * (b - a); }
    virtual double longestHold() const noexcept = 0;
    virtual double resting() const noexcept = 0;                                                   // gain in silence, dB
    virtual double own (DbFollower& f, int band, double db, double amount, double slope) noexcept = 0;  // gain a band asks for, dB
    virtual double shown() const noexcept = 0;

    double fs_ = 48000.0, hz_[3];
    std::array<DbFollower, 4> follower_;
    double gain_[4] {};
    Glide amount_, slope_, level_, direct_;
    ToneTilt tilt_;

private:
    std::array<FourBands, 2> split_;
    double weight_[4] {}, glide_ = 1.0;
    SideWatch watch_;
};

// Lifts what is quiet in its own range.
class StringSense final : public Registers
{
public:
    enum Param { sustain, attack, level, tone, ratio, directMix };
    explicit StringSense (const EffectInfo& info) : Registers (info, 180.0, 700.0, 2500.0) {}

protected:
    double longestHold() const noexcept override { return 16.0; }
    double resting() const noexcept override { return amount_.value(); }
    double shown() const noexcept override { return std::max (0.0, amount_.value() - 0.25 * (gain_[0] + gain_[1] + gain_[2] + gain_[3])); }
    double own (DbFollower& f, int band, double db, double most, double slope) noexcept override
    {
        // Target per band for the falling spectrum of a guitar; a pink signal gets the same gain everywhere.
        constexpr double target[4] { -13.5, -14.3, -14.4, -12.5 };
        const double lift = std::clamp (slope * (target[band] - db), 0.0, most);
        // A hard pick keeps more of its front: the drop slows down with the jump that asks for it.
        const double drop = most - lift, jump = std::max (0.0, drop - f.value());
        if (jump > 1.0) { const double back = f.value(), next = f.follow (drop); f.nudge (back + (next - back) / (1.0 + firmness_ * jump)); }
        else f.follow (drop);
        return most - f.value();
    }
    void update (int index) noexcept override
    {
        switch (index)
        {
            case sustain:   amount_.set (0.3 * value (sustain)); break;
            case ratio:     slope_.set (ratioSlope (choice (ratio))); break;
            case attack:
            {
                constexpr double back[4] { 900.0, 500.0, 200.0, 80.0 };
                const double ms = 0.6 * std::pow (30.0, 0.01 * value (attack));
                for (int n = 0; n < 4; ++n) follower_[(size_t) n].setTimes (ms, back[n]);
                firmness_ = 0.6 * 0.01 * value (attack);
                break;
            }
            case level:     level_.set (dsp::dbToGain (value (level))); break;
            case tone:      tilt_.set (value (tone)); break;
            case directMix: direct_.set (0.01 * value (directMix)); break;
            default:        break;
        }
    }
private:
    double firmness_ = 0.05;
};
} // namespace

void addStringSense (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.register-sustain";
    i.name = "String Sense";
    i.reference = "BOSS X-COMP / X-COMPRESSOR";
    i.method = Method::behavioural;
    i.note = "Follows a closed process that treats pitch ranges separately. Only the idea and the controls are published; bands, lift and coupling are our own design.";
    i.params = { percent ("sustain", "Sustain", 50.0f), percent ("attack", "Attack", 50.0f), linear ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f), toneKnob(),
                 choices ("ratio", "Ratio", ratioSteps(), 10), percent ("directMix", "Direct Mix", 0.0f) };
    addBlock<StringSense> (r, i);
}
} // namespace mr::dynamics
