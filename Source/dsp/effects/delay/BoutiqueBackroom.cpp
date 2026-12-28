// Backward Room. A room runs into a short echo, and a stage that turns stretches of sound round
// stands either in front of both or behind them: in front, the room blooms out of backward
// notes; behind, the whole tail is sucked back. The room breathes in two bands that take
// turns, a harmonic tremolo, a quarter turn apart on the two sides.
//   in > (reverse) > room x harmonic tremolo > echo > (reverse) > out, dry beside it
#include "BoutiqueBits.h"

namespace mr::delay
{
namespace
{
using namespace boutique;
class BackwardRoom : public EchoBlock
{
public:
    enum Param { room, decay, modulation, volume, time, feedback, reverse, order, pace, stretch, rate, note, dry };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return std::min (kLongestTail, 1.2 * value (decay) + loopTail (0.001 * timeMs (time, note), 0.95 * share (feedback)) + 0.003 * value (stretch)); }

private:
    static constexpr double kMs[4] { 47.3, 59.9, 71.7, 83.1 };
    struct Reader { int back = 0, speed = 1; double gain = 0.0; };
    void setup() override
    {
        const double fs = sampleRate();
        constexpr double early[2][3] { { 5.3, 11.9, 23.3 }, { 6.1, 13.7, 20.9 } };
        for (size_t c = 0; c < 2; ++c)
        {
            for (size_t k = 0; k < 3; ++k) early_[c][k].prepare (0.001 * early[c][k] * fs, 0.62);
            echo_[c].prepare (0.45 * fs); tape_[c].prepare (3.4 * fs); split_[c].set (fs, 760.0); dull_[c].set (fs, 5200.0); thin_[c].set (fs, 70.0);
            for (size_t k = 0; k < 2; ++k) edge_[c][k].set (fs, 0.20 * fs, k == 0 ? 0.541 : 1.307);
        }
        for (size_t k = 0; k < 4; ++k) { n_[k] = 0.001 * kMs[k] * fs; line_[k].prepare ((int) n_[k] + (int) (0.004 * fs)); hand_[k].prepare (fs, 0.45 + 0.13 * (double) k); hand_[k].set (0.0005 * fs, true); damp_[k].set (fs, 4700.0); }
        tap_.prepare (fs, 60.0); order_.prepare (fs);
        for (auto* g : { &wet_, &volume_, &fb_, &turn_, &depth_, &dry_ }) g->prepare (fs, 20.0);
        keep_.prepare (fs, 40.0);
    }
    void clear() noexcept override
    {
        for (size_t c = 0; c < 2; ++c) { for (auto& p : early_[c]) p.clear(); echo_[c].clear(); tape_[c].clear(); split_[c].reset(); dull_[c].reset(); thin_[c].reset(); for (auto& f : edge_[c]) f.reset(); }
        for (size_t k = 0; k < 4; ++k) { line_[k].reset(); hand_[k].clear(); damp_[k].reset(); }
        reader_ = {}; which_ = 0; left_ = 0; fade_ = 1.0; phase_ = 0.0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        wet_.to (1.25 * share (room), now); volume_.to (1.2 * share (volume), now); fb_.to (0.95 * share (feedback), now); dry_.to (share (dry), now);
        tap_.to (0.001 * timeMs (time, note) * fs, now);
        keep_.to (-3.0 / value (decay), now);
        depth_.to (share (modulation), now); step_ = value (rate) / fs;
        turn_.to (on (reverse) ? 1.0 : 0.0, now); order_.to (choice (order), now);
        length_ = std::max (512, (int) (0.001 * value (stretch) * fs)); speed_ = choice (pace) + 1;
    }
    // Stretches of the last sound, back to front, at one or two times the speed.
    void backwards (double& l, double& r, double turn) noexcept
    {
        for (auto& q : reader_) q.back += 1 + q.speed;
        if (--left_ <= 0) { which_ ^= 1; reader_[which_] = { 4, speed_, 0.0 }; left_ = length_; fade_ = 0.0; }
        if (fade_ < 1.0) { fade_ = std::min (1.0, fade_ + 1.0 / (0.22 * length_)); reader_[which_].gain = std::sin (0.5 * kPi * fade_); reader_[which_ ^ 1].gain = std::cos (0.5 * kPi * fade_); }
        for (size_t c = 0; c < 2; ++c)
        {
            double& x = c == 0 ? l : r;
            tape_[c].write (edge_[c][1].process (edge_[c][0].process (x).low).low);
            if (turn <= 0.0) continue;
            double y = 0.0;
            for (const auto& q : reader_) if (q.gain > 1.0e-6) y += q.gain * tape_[c].at (std::min (q.back, (int) tape_[c].longest()));
            x += turn * (1.15 * y - x);
        }
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            const double dip = order_.next(), turn = turn_.next(), wet = wet_.next(), volume = volume_.next(), fb = fb_.next(), depth = depth_.next(), dry = dry_.next();
            const bool first = order_.value() == 0;
            double x[2] { dip * l[i], dip * r[i] };
            if (first) backwards (x[0], x[1], turn);
            // --- the room: four swaying lines, mirrored in their common plane
            double in[2];
            for (size_t c = 0; c < 2; ++c) { in[c] = thin_[c].high (x[c]); for (auto& p : early_[c]) in[c] = p.process (in[c]); }
            if ((tick_++ & 15) == 0) { const double k = keep_.value(); for (size_t j = 0; j < 4; ++j) g_[j] = std::pow (10.0, k * 0.001 * kMs[j]); }
            keep_.next();
            double v[4], sum = 0.0;
            for (size_t k = 0; k < 4; ++k) { v[k] = damp_[k].low (line_[k].read (n_[k] - 1.0 + hand_[k].next())); sum += v[k]; }
            for (size_t k = 0; k < 4; ++k) line_[k].push (quiet (g_[k] * (v[k] - 0.5 * sum) + (k < 2 ? 1.0 : -1.0) * in[k & 1]));
            double w[2] { 0.62 * (v[0] + v[2] + 0.4 * v[3]), 0.62 * (v[1] - v[3] + 0.4 * v[2]) };
            phase_ += step_; phase_ -= std::floor (phase_);
            for (size_t c = 0; c < 2; ++c)
            {
                const double s = 0.5 + 0.5 * std::sin (2.0 * kPi * (phase_ + (c == 0 ? 0.0 : 0.25))), low = split_[c].low (w[c]);
                w[c] = wet * 1.2 * ((1.0 - depth * s) * low + (1.0 - depth * (1.0 - s)) * (w[c] - low));
            }
            // --- the echo hears the room and, softer, what went into it
            const double el = tap_.read (echo_[0]), er = echo_[1].read (std::max (tap_.delay() - 0.009 * fs, 16.0));
            const double e[2] { dull_[0].low (el), dull_[1].low (er) };
            echo_[0].write (0.55 * x[0] + w[0] + loopLimit (fb * e[1])); echo_[1].write (0.55 * x[1] + w[1] + loopLimit (fb * e[0]));
            const double front = first ? 0.75 * turn : 0.0;
            for (size_t c = 0; c < 2; ++c) w[c] += volume * e[c] + front * x[c];
            if (! first) backwards (w[0], w[1], turn);
            l[i] = (float) (dry * l[i] + dip * w[0]); r[i] = (float) (dry * r[i] + dip * w[1]);
        }
    }

    std::array<std::array<Pass, 3>, 2> early_;
    std::array<dsp::DelayLine, 4> line_;
    std::array<double, 4> n_ {}, g_ {};
    std::array<Wander, 4> hand_ { Wander (0x98DFB5ACu), Wander (0x2FFD72DBu), Wander (0xD01ADFB7u), Wander (0xB8E1AFEDu) };
    std::array<dsp::OnePole, 4> damp_;
    std::array<Line, 2> echo_, tape_;
    std::array<std::array<dsp::Svf, 2>, 2> edge_;
    std::array<dsp::OnePole, 2> split_, dull_, thin_;
    FadeTap tap_;
    std::array<Reader, 2> reader_ {};
    Glide wet_, volume_, fb_, turn_, depth_, dry_, keep_;
    Dip order_;
    size_t which_ = 0;
    int left_ = 0, length_ = 9600, speed_ = 1;
    uint32_t tick_ = 0;
    double fade_ = 1.0, phase_ = 0.0, step_ = 0.0;
};
} // namespace

void addBackwardRoom (Registry& r)
{
    EffectInfo i;
    i.id = "delay.backroom"; i.name = "Backward Room";
    i.reference = "Old Blood Noise Endeavors Minim";
    i.note = "A room with a harmonic tremolo runs into a short echo, and a stage that plays stretches backwards at normal or double speed stands before or behind them. "
             "Our own design after the published controls and behaviour.";
    i.params = {
        percentParam ("room", "Reverb Mix", 55.0), secondsParam ("decay", "Reverb Decay", 0.4, 15.0, 4.0), percentParam ("modulation", "Modulation", 60.0), percentParam ("volume", "Delay Volume", 50.0),
        timeParam ("time", "Delay Time", 40.0, 400.0, 380.0), feedbackParam (45.0), switchParam ("reverse", "Reverse", true), choiceParam ("order", "Reverse Place", { "First", "Last" }, 1),
        choiceParam ("pace", "Reverse Speed", { "Normal", "Double" }, 0), timeParam ("stretch", "Reverse Length", 120.0, 1000.0, 520.0), hertzParam ("rate", "Tremolo Rate", 0.1, 12.0, 3.2, 0.4, true),
        noteParam(), percentParam ("dry", "Dry", 85.0),
    };
    addBlock<BackwardRoom> (r, i);
}
} // namespace mr::delay
