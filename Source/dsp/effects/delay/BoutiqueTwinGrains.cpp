// Twin Grains. Two machines in a row, each with a feedback of its own: first an echo, whose
// kind the program chooses, then a cloud of eight windows that listens to that echo and
// throws it left and right, backwards, an octave away, in patterns or as chance will have it.
//   in + feedback > echo (backward, forward, dark, taps) > + regen > cloud > tone > out
#include "BoutiqueBits.h"

namespace mr::delay
{
namespace
{
using namespace boutique;
class TwinGrains : public EchoBlock
{
public:
    enum Param { program, time, feedback, regen, size, mix, moddepth, modrate, tone, dive, direction, note, level };
    enum Program { backward, up, down, taps, chance };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return std::min (kLongestTail, loopTail (0.002 * timeMs (time, note), 0.96 * share (feedback)) + loopTail (0.6, 0.9 * share (regen))); }

private:
    struct Grain { double back = 0.0, speed = 1.0, at = 1.0, step = 0.0, left = 0.0, right = 0.0; };
    struct Reader { int back = 0; double gain = 0.0; };
    void setup() override
    {
        const double fs = sampleRate();
        echo_.prepare (3.6 * fs); cloud_.prepare (2.6 * fs); tap_.prepare (fs, 60.0);
        for (size_t k = 0; k < 2; ++k) { edge_[k].set (fs, 0.19 * fs, k == 0 ? 0.541 : 1.307); dull_[k].set (fs, 2500.0, k == 0 ? 0.541 : 1.307); }
        thin_.set (fs, 60.0); sway_.prepare (fs, 0.7); program_.prepare (fs); lid_.prepare (fs / kFilterStep, 20.0);
        for (auto* g : { &fb_, &regen_, &depth_ }) g->prepare (fs, 18.0);
        balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        echo_.clear(); cloud_.clear(); curve_.clear(); thin_.reset();
        for (auto* f : { &edge_[0], &edge_[1], &dull_[0], &dull_[1], &low_[0], &low_[1] }) f->reset();
        for (auto& f : high_) f.reset();
        for (auto& g : grain_) g = {};
        reader_ = {}; which_ = 0; left_ = 0; fade_ = 1.0; wait_ = 0.0; phase_ = 0.0; bend_ = 0.0; noise_ = dsp::Noise (0x9216D5D9u); sway_.clear(); turn_ = 0; count_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        delay_ = 0.001 * timeMs (time, note) * fs; tap_.to (delay_, now);
        fb_.to (0.96 * share (feedback), now); regen_.to (0.90 * share (regen), now);
        const double s = share (size);
        rate_ = 1.2 * std::pow (12.0, 1.0 - s);                                      // dice per second in the program of chance
        length_ = (choice (program) == chance ? 1.6 / rate_ : 0.022 * std::pow (20.0, s)) * fs;
        depth_.to (share (moddepth), now); sway_.set (0.10 * share (moddepth), now); step_ = value (modrate) / fs;
        balance_.set (share (mix), value (level), now);
        lid_.to (share (tone), now); tune();
        program_.to (choice (program), now);
        goal_ = on (dive) ? (choice (direction) == 0 ? -2.0 : 2.0) : 0.0;             // octaves
        ease_ = 1.0 - std::exp (-1.0 / ((on (dive) ? 0.45 : 0.12) * fs));
    }
    void tune() noexcept { const double t = lid_.value(), fs = sampleRate(); for (size_t c = 0; c < 2; ++c) { low_[c].set (fs, 450.0 * std::pow (26.0, t), 1.05); high_[c].set (fs, 20.0 * std::pow (14.0, std::max (0.0, 2.0 * t - 1.0))); } }
    double dice() noexcept { return 0.5 + 0.5 * noise_.next(); }
    void begin (int p) noexcept
    {
        const double a = dice(), b = dice(), c = dice(), length = std::max (240.0, length_ * (0.9 + 0.2 * a));
        wait_ += 0.25 * length * (0.85 + 0.3 * b);
        Grain* g = &grain_[0];
        for (auto& k : grain_) if (k.at > g->at) g = &k;
        if (g->at < 0.98) return;                                                     // all of them still sound
        turn_ = (turn_ + 1) & 3;
        double speed = 1.0, back = 0.0;
        switch (p)
        {
            case backward: speed = -1.0; back = 0.5 * length * c; break;
            case up:       speed = 2.0;  back = 0.35 * length * c; break;
            case down:     speed = 0.5;  back = 0.35 * length * c; break;
            case taps:     back = delay_ * (0.25 + 0.25 * turn_) * 0.75 + 0.12 * length * c; break;  // the second pattern walks through the first
            default:       speed = c < 0.34 ? 2.0 : (c < 0.62 ? 0.5 : (c < 0.86 ? -1.0 : 1.0)); back = 0.3 * length * b; break;
        }
        const double ahead = std::max (0.0, (speed * std::exp2 (std::max (0.0, bend_)) - 1.0) * length); // a fast one needs a head start
        *g = { std::min (Line::kNearest + 6.0 + ahead + back, cloud_.longest() - 2.0), speed, 0.0, 1.0 / length, 0.0, 0.0 };
        const double pan = 0.25 * kPi * (1.0 + (turn_ & 1 ? 1.0 : -1.0) * (0.45 + 0.5 * dice()));
        g->left = 0.78 * std::cos (pan); g->right = 0.78 * std::sin (pan);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            if (lid_.moving() && --count_ <= 0) { count_ = kFilterStep; lid_.next(); tune(); }
            const double dip = program_.next(), x = 0.5 * ((double) l[i] + r[i]);
            const int p = program_.value();
            // --- the echo
            double e = 0.0;
            if (p == backward)
            {
                for (auto& q : reader_) q.back += 2;
                if (--left_ <= 0) { which_ ^= 1; reader_[which_].back = 4; left_ = (int) delay_; fade_ = 0.0; }
                if (fade_ < 1.0) { fade_ = std::min (1.0, fade_ + 1.0 / (0.2 * delay_)); reader_[which_].gain = std::sin (0.5 * kPi * fade_); reader_[which_ ^ 1].gain = std::cos (0.5 * kPi * fade_); }
                for (const auto& q : reader_) if (q.gain > 1.0e-6) e += q.gain * echo_.at (std::min (q.back, (int) echo_.longest()));
            }
            else
            {
                e = tap_.read (echo_);
                if (p == taps) { const double d = tap_.delay(); e = 0.62 * e + 0.42 * echo_.at ((int) (0.27 * d)) - 0.46 * echo_.at ((int) (0.53 * d)) + 0.50 * echo_.at ((int) (0.79 * d)); }
                else if (p == down) e = dull_[1].process (dull_[0].process (0.8 * curve_.process (1.6 * e, 0.15) / 1.28).low).low;
            }
            e = thin_.high (e);
            echo_.write (dip * x + loopLimit (dip * fb_.next() * (p == taps ? 0.7 : 1.0) * e));
            // --- the cloud
            bend_ += ease_ * (goal_ - bend_);
            phase_ += step_; phase_ -= std::floor (phase_);
            const double pitch = std::exp2 (bend_ + 0.075 * depth_.next() * std::sin (2.0 * kPi * phase_) + 0.4 * sway_.next());
            if ((wait_ -= 1.0) <= 0.0) begin (p);
            double gl = 0.0, gr = 0.0;
            for (auto& g : grain_)
            {
                if (g.at >= 1.0) continue;
                const double w = 4.0 * g.at * (1.0 - g.at), y = w * w * cloud_.read (g.back);
                gl += g.left * y; gr += g.right * y;
                g.back = std::clamp (g.back + 1.0 - g.speed * pitch, Line::kNearest + 1.0, cloud_.longest() - 1.0);
                g.at += g.step;
            }
            cloud_.write (edge_[1].process (edge_[0].process (dip * (e + loopLimit (regen_.next() * 0.72 * (gl + gr)))).low).low);
            // --- both to the ear; while the pitch dives the straight echo steps back
            const double straight = 0.42 * e * std::max (0.0, 1.0 - 2.0 * std::abs (bend_));
            balance_.next();
            const double wet = 1.15 * dip * balance_.wet.value(), dry = balance_.dry.value();
            l[i] = (float) (dry * l[i] + wet * high_[0].high (low_[0].process (1.25 * gl + straight).low));
            r[i] = (float) (dry * r[i] + wet * high_[1].high (low_[1].process (1.25 * gr + straight).low));
        }
    }

    Line echo_, cloud_;
    FadeTap tap_;
    Round curve_;
    std::array<Grain, 8> grain_ {};
    std::array<Reader, 2> reader_ {};
    std::array<dsp::Svf, 2> edge_, dull_, low_;
    std::array<dsp::OnePole, 2> high_;
    dsp::OnePole thin_;
    dsp::Noise noise_;
    Wander sway_ { 0xD1310BA6u };
    Glide fb_, regen_, depth_, lid_;
    Balance balance_;
    Dip program_;
    size_t which_ = 0;
    int left_ = 0, turn_ = 0, count_ = 0;
    double delay_ = 20000.0, length_ = 4800.0, rate_ = 4.0, wait_ = 0.0, fade_ = 1.0, phase_ = 0.0, step_ = 0.0, bend_ = 0.0, goal_ = 0.0, ease_ = 0.001;
};
} // namespace

void addTwinGrains (Registry& r)
{
    EffectInfo i;
    i.id = "delay.twingrains"; i.name = "Twin Grains";
    i.reference = "Walrus Audio Fable";
    i.note = "An echo and a cloud of grains in a row, each with its own feedback, in five pairings: backward, octave up, octave down, taps and chance, with a switch that lets the pitch dive or rise. "
             "Our own design after the published programs and controls.";
    i.params = {
        choiceParam ("program", "Program", { "Backward", "Octave Up", "Octave Down", "Taps", "Chance" }, 1), timeParam ("time", "Time", 60.0, 1500.0, 420.0), percentParam ("feedback", "Feedback", 40.0),
        percentParam ("regen", "Regen", 45.0), percentParam ("size", "X", 62.0), mixParam (55.0), modDepthParam (30.0), modRateParam(), percentParam ("tone", "Tone", 65.0),
        switchParam ("dive", "Dive", false), choiceParam ("direction", "Dive Direction", { "Down", "Up" }, 0), noteParam(), levelParam(),
    };
    addBlock<TwinGrains> (r, i);
}
} // namespace mr::delay
