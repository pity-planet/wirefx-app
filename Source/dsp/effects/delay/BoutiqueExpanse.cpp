// Echo Expanse. A clean stereo pair of lines whose two sides wander on their own and trade a
// little of their repeats, and behind them a wide figure-eight reverb that hears both the
// playing and the echoes. The lines can be read backwards, whole or while a switch is held,
// and in Swell every note grows out of nothing before it reaches anything.
//   in > swell > lines (forward or backward) > voice > crossed feedback;   swell + echoes > reverb;   all > out
#include "BoutiqueBits.h"
#include "Swell.h"

namespace mr::delay
{
namespace
{
using namespace boutique;

// Two halves that feed each other: swaying all-pass, line, damper, all-pass, line. In front
// of them four short all-passes; the ear stands at fourteen places inside.
class ExpanseRoom
{
public:
    void prepare (double fs)
    {
        constexpr double in[4] { 4.77, 3.59, 12.73, 9.31 }, sway[2] { 22.6, 30.5 }, a[2] { 149.6, 141.7 }, pass[2] { 60.5, 89.2 }, b[2] { 125.0, 106.3 };
        for (size_t k = 0; k < 4; ++k) in_[k].prepare (0.001 * in[k] * fs, k < 2 ? 0.75 : 0.625);
        for (size_t s = 0; s < 2; ++s)
        {
            sway_[s].prepare (0.001 * sway[s] * fs, -0.70, 0.003 * fs); pass_[s].prepare (0.001 * pass[s] * fs, 0.50);
            na_[s] = (int) (0.001 * a[s] * fs); nb_[s] = (int) (0.001 * b[s] * fs); a_[s].prepare (na_[s] + 8); b_[s].prepare (nb_[s] + 8);
            hand_[s].prepare (fs, s == 0 ? 0.8 : 1.05); hand_[s].set (0.00055 * fs, true);
            damp_[s].set (fs, 5400.0); thin_[s].set (fs, 55.0);
        }
        band_.set (fs, 9000.0); keep_.prepare (fs, 40.0); fs_ = fs;
        clear();
    }
    void clear() noexcept
    {
        for (auto& p : in_) p.clear();
        for (size_t s = 0; s < 2; ++s) { sway_[s].clear(); pass_[s].clear(); a_[s].reset(); b_[s].reset(); hand_[s].clear(); damp_[s].reset(); thin_[s].reset(); }
        band_.reset();
    }
    void set (double seconds, bool now) noexcept { keep_.to (std::pow (10.0, -3.0 * 0.36 / (2.0 * seconds)), now); }
    void process (double x, double& left, double& right) noexcept
    {
        x = band_.low (x);
        for (auto& p : in_) x = p.process (x);
        const double keep = keep_.next(), from[2] { b_[1].tap (nb_[1] - 1), b_[0].tap (nb_[0] - 1) };
        for (size_t s = 0; s < 2; ++s)
        {
            const double v = sway_[s].process (x + keep * from[s], hand_[s].next()), d = a_[s].tap (na_[s] - 1);
            a_[s].push (quiet (v));
            b_[s].push (quiet (pass_[s].process (keep * thin_[s].high (damp_[s].low (d)))));
        }
        const auto at = [this] (const dsp::DelayLine& l, double ms) noexcept { return l.tap ((int) (0.001 * ms * fs_)); };
        left  = at (a_[1], 8.9)  + at (a_[1], 99.9) - pass_[1].tap (0.52) + at (b_[1], 67.1) - at (a_[0], 66.9) - pass_[0].tap (0.18) - at (b_[0], 35.8);
        right = at (a_[0], 11.9) + at (a_[0], 121.9) - pass_[0].tap (0.68) + at (b_[0], 89.8) - at (a_[1], 70.9) - pass_[1].tap (0.11) - at (b_[1], 4.1);
        left *= 0.55; right *= 0.55;
    }

private:
    std::array<Pass, 4> in_;
    std::array<Pass, 2> sway_, pass_;
    std::array<dsp::DelayLine, 2> a_, b_;
    std::array<int, 2> na_ {}, nb_ {};
    std::array<dsp::OnePole, 2> damp_, thin_;
    std::array<Wander, 2> hand_ { Wander (0xA4093822u), Wander (0x299F31D0u) };
    dsp::OnePole band_;
    Glide keep_;
    double fs_ = 48000.0;
};

class EchoExpanse : public EchoBlock
{
public:
    enum Param { time, feedback, tone, mix, decay, room, mode, ratio, flip, note, swell, endless, direct };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (endless) ? kLongestTail : std::max (1.3 * value (decay), loopTail (2.0 * seconds(), 0.97 * share (feedback))) + 0.5; }

private:
    double seconds() const noexcept { constexpr double part[6] { 1.0, 0.75, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25 }; return std::max (0.010, 0.001 * timeMs (time, note) * part[choice (ratio)]); }
    struct Reader { int back = 0; double gain = 0.0; };
    void setup() override
    {
        const double fs = sampleRate();
        for (size_t c = 0; c < 2; ++c) { line_[c].prepare (4.8 * fs); tap_[c].prepare (fs, 60.0); hand_[c].prepare (fs, c == 0 ? 0.55 : 0.7); hand_[c].set (0.00042 * fs, true); }
        room_.prepare (fs); swell_.prepare (fs); tone_.prepare (fs / kFilterStep, 25.0);
        for (auto* g : { &fb_, &wet_, &space_, &turn_, &grow_, &direct_ }) g->prepare (fs, 18.0);
        turn_.prepare (fs, 45.0);
    }
    void clear() noexcept override
    {
        for (size_t c = 0; c < 2; ++c) { line_[c].clear(); hand_[c].clear(); high_[c].reset(); low_[c].reset(); }
        room_.clear(); swell_.clear(); reader_ = {}; which_ = 0; left_ = 0; fade_ = 1.0; count_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), s = seconds();
        for (auto& t : tap_) t.to (s * fs, now);
        length_ = std::max (512, (int) (s * fs)); edge_ = 1.0 / std::max (240.0, 0.18 * length_);
        fb_.to (on (endless) ? 1.0 : 0.97 * share (feedback), now);
        wet_.to (0.85 * share (mix), now); space_.to (0.94 * share (room), now); direct_.to (share (direct), now); room_.set (value (decay), now);
        tone_.to (share (tone), now); tune();
        const int m = choice (mode);
        turn_.to ((m == 1) != on (flip) ? 1.0 : 0.0, now);       // held in Reverse the line runs forward, and the other way round
        grow_.to (m == 2 ? 1.0 : 0.0, now); swell_.set (value (swell), -44.0);
    }
    // Dark on the left, thin and bright on the right.
    void tune() noexcept
    {
        const double t = tone_.value(), fs = sampleRate();
        for (size_t c = 0; c < 2; ++c) { high_[c].set (fs, 900.0 * std::pow (18.0, std::min (1.0, 1.5 * t)), kButterworth); low_[c].set (fs, 30.0 * std::pow (22.0, std::max (0.0, 2.0 * t - 1.0))); }
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            if (tone_.moving() && --count_ <= 0) { count_ = kFilterStep; tone_.next(); tune(); }
            const double fb = fb_.next(), wet = wet_.next(), space = space_.next(), turn = turn_.next(), grow = grow_.next();
            const double open = 1.0 + grow * (1.35 * swell_.next (std::max (std::abs (l[i]), std::abs (r[i]))) - 1.0);
            // Two readers take turns walking into the past; what one leaves the other takes over at equal power.
            for (auto& q : reader_) q.back += 2;
            if (--left_ <= 0) { which_ ^= 1; reader_[which_].back = 4; left_ = length_; fade_ = 0.0; }
            if (fade_ < 1.0) { fade_ = std::min (1.0, fade_ + edge_); reader_[which_].gain = std::sin (0.5 * kPi * fade_); reader_[which_ ^ 1].gain = std::cos (0.5 * kPi * fade_); }
            double w[2];
            for (size_t c = 0; c < 2; ++c)
            {
                double y = 0.0;
                const double sway = hand_[c].next();
                if (turn < 1.0) y = (1.0 - turn) * tap_[c].read (line_[c], sway + (c == 1 ? 0.0065 * sampleRate() : 0.0));
                if (turn > 0.0) for (const auto& q : reader_) if (q.gain > 1.0e-6) y += turn * q.gain * line_[c].at (std::min (q.back + (c == 1 ? 240 : 0), (int) line_[c].longest()));
                w[c] = low_[c].high (high_[c].process (y).low);
            }
            const double xl = open * l[i], xr = open * r[i];
            line_[0].write (xl + loopLimit (fb * (0.8 * w[0] + 0.2 * w[1]))); line_[1].write (xr + loopLimit (fb * (0.8 * w[1] + 0.2 * w[0])));
            double sl, sr;
            room_.process (0.5 * (xl + xr) + 0.45 * wet * (w[0] + w[1]), sl, sr);
            const double dry = direct_.next(); l[i] = (float) (dry * xl + wet * w[0] + space * sl); r[i] = (float) (dry * xr + wet * w[1] + space * sr);
        }
    }

    std::array<Line, 2> line_;
    std::array<FadeTap, 2> tap_;
    std::array<Wander, 2> hand_ { Wander (0x082EFA98u), Wander (0xEC4E6C89u) };
    std::array<dsp::Svf, 2> high_;
    std::array<dsp::OnePole, 2> low_;
    ExpanseRoom room_;
    Swell swell_;
    std::array<Reader, 2> reader_ {};
    Glide fb_, wet_, space_, turn_, grow_, direct_, tone_;
    size_t which_ = 0;
    int length_ = 9600, left_ = 0, count_ = 0;
    double fade_ = 1.0, edge_ = 0.01;
};
} // namespace

void addEchoExpanse (Registry& r)
{
    EffectInfo i;
    i.id = "delay.expanse"; i.name = "Echo Expanse";
    i.reference = "EarthQuaker Devices Avalanche Run V2";
    i.note = "A stereo echo that runs into a wide reverb, with backward lines, a switch that turns their direction while it is held, and a swell that lets every note grow. "
             "Our own design after the published controls and behaviour.";
    i.params = {
        timeParam ("time", "Time", 20.0, 2000.0, 560.0), percentParam ("feedback", "Repeats", 48.0), percentParam ("tone", "Tone", 45.0), percentParam ("mix", "Echo Mix", 62.0),
        secondsParam ("decay", "Reverb Decay", 0.4, 20.0, 5.5), percentParam ("room", "Reverb Mix", 50.0), choiceParam ("mode", "Mode", { "Normal", "Reverse", "Swell" }, 0),
        choiceParam ("ratio", "Ratio", { "1/4", "1/8D", "1/4T", "1/8", "1/8T", "1/16" }, 0), switchParam ("flip", "Turn Direction", false), noteParam(),
        timeParam ("swell", "Swell Time", 50.0, 1500.0, 420.0), switchParam ("endless", "Endless Tail", false), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<EchoExpanse> (r, i);
}
} // namespace mr::delay
