// Button Loop: a short loop of tape in a small case, three playback heads behind push buttons and valves around them.
// A permanent magnet wipes the tape. It leaves it magnetised in one direction, so the next sound is
// written lopsided and in more noise, and a trace of the last round stays and comes back once per turn.
//   in x gain > valve > + (heads > valve x Repeat) > tape > heads that are pressed > valve > x Echo > out
#include "IconParts.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
using namespace boutique;

class ButtonLoop : public EchoBlock
{
public:
    enum Param { gain, echo, repeat, head1, head2, head3, time, note, age, wow, noise, level, direct };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return std::max (2.0 * kTurn * last(), loopTail (last(), 1.25 * squared (repeat))); }

private:
    static constexpr double kHead[3] { 0.34, 0.65, 1.0 }, kTurn = 3.7; // places of the heads and length of the loop, in distances of the third head
    double squared (int i) const noexcept { const double x = 0.1 * value (i); return x * (0.35 + 0.65 * x); }
    double last() const noexcept { return 0.001 * timeMs (time, note); }

    void setup() override
    {
        const double fs = sampleRate();
        track_.prepare (kTurn * 0.61 * fs); motor_.prepare (fs); motor_.times (0.35, 0.45); contact_.prepare (fs);
        wow_.prepare (fs, 0.9, { { 1.6, 0.50 }, { 8.3, 0.32 }, { 25.0, 0.12 } });          // capstan and a rubber wheel that is never quite round
        front_.setFactor (2); pen_.setFactor (2);
        for (auto* g : { &in_, &fb_, &wet_, &dull_, &direct_ }) g->prepare (fs, 14.0);
        for (auto& g : down_) g.prepare (fs, 5.0);
        out_.prepare (fs, 12.0); rumble_.set (fs, 85.0); couple_.set (fs, 60.0); lift_.highShelf (fs, 2600.0, 0.6, 5.0); bump_.peak (fs, 170.0, 0.7, 2.5); hollow_.peak (fs, 620.0, 0.8, 1.5);
    }
    void clear() noexcept override
    {
        track_.clear(); contact_.clear(); wow_.clear(); front_.reset(); pen_.reset(); rumble_.reset(); couple_.reset(); lift_.reset(); bump_.reset(); hollow_.reset(); top_.reset(); tube_.clear(); back_ = 0.0; count_ = 0; hiss_ = dsp::Noise (0x41C64E6Du);
    }
    void update (bool now) noexcept override
    {
        const double a = share (age);
        motor_.to (1.0 / last(), now); in_.to (dsp::dbToGain (24.0 * 0.1 * value (gain) - 8.0), now); fb_.to (1.25 * squared (repeat), now); wet_.to (0.9 * squared (echo), now); direct_.to (share (direct), now); out_.to (dsp::dbToGain (value (level)), now);
        for (int h = 0; h < 3; ++h) down_[(size_t) h].to (on (head1 + h) ? 1.0 : 0.0, now);
        wow_.set (1.6 * Unsteady::dial (share (wow)), now); contact_.set (a, 0.22 * a);
        ghost_ = 0.010 + 0.045 * a; dc_ = 0.10 + 0.16 * a; floor_ = 7.0e-4 * share (noise) * (0.6 + a);
        dull_.to (std::log (5600.0 * std::pow (0.45, a)), now); tune();
    }
    void tune() noexcept { top_.lowpass (sampleRate(), std::min (std::exp (dull_.value()) * std::pow (std::clamp (motor_.speed() * 0.32, 0.4, 1.6), 0.5), 0.44 * sampleRate()), 0.62); }
    // A triode bends one way first: the grid side is hard, the other one long.
    static double valve (double v) noexcept { const double u = v + 0.28; return (u / std::sqrt (1.0 + u * u) - 0.26963) * 1.1201; }

    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            if (--count_ <= 0) { count_ = kFilterStep; if (dull_.moving() || std::abs (motor_.speed() - tuned_) > 1.0e-3) { dull_.next(); tuned_ = motor_.speed(); tune(); } }
            const double speed = motor_.next() * (1.0 + wow_.next (1.0)), step = speed / fs, g = in_.next(), out = out_.next(), wet = wet_.next(), fb = fb_.next(), dry = direct_.next();
            track_.advance (step); contact_.step (track_.position(), kTurn);
            // The heads are wired side by side: two pressed together load each other.
            double flux = 0.0, load = 0.45;
            for (size_t h = 0; h < 3; ++h) { const double d = down_[h].next(); load += 0.55 * d; if (d > 0.0) flux += d * track_.play ((int) h, kHead[h] - 6.0 * step); }
            const double again = track_.play (3, kTurn - 6.0 * step);
            const double heard = contact_.gain() * flux / std::max (1.0, load) + contact_.thump() + floor_ * hiss_.next();
            const double play = top_.process (tube_.process (0.6 * hollow_.process (bump_.process (couple_.high (heard))), 0.16)) / 0.6;     // the second valve
            const double x = front_.process (g * rumble_.high (0.5 * ((double) l[i] + r[i])), [] (double v) { return valve (v); });
            back_ = play;
            const double write = lift_.process (x + fb * back_);
            track_.record (quiet (pen_.process (write, [this] (double v) { const double u = 0.8 * v + dc_; return (magnetise (u) - magnetise (dc_)) * 1.25; }) + ghost_ * again));
            const double w = wet * play;
            l[i] = (float) (out * (dry * l[i] + w)); r[i] = (float) (out * (dry * r[i] + w));
        }
    }

    Track track_;
    Motor motor_;
    Unsteady wow_ { 0x6A09E667u };
    Contact contact_;
    dsp::Oversampler front_, pen_;
    dsp::OnePole rumble_, couple_;
    dsp::Biquad lift_, bump_, hollow_, top_;
    dsp::Noise hiss_;
    LeanRound tube_;
    std::array<Glide, 3> down_;
    Glide in_, fb_, wet_, dull_, out_, direct_;
    double back_ = 0.0, ghost_ = 0.01, dc_ = 0.1, floor_ = 0.0, tuned_ = 0.0;
    int count_ = 0;
};
} // namespace

void addButtonLoop (Registry& r)
{
    EffectInfo i;
    i.id = "delay.button-loop"; i.name = "Button Loop";
    i.reference = "Watkins Copicat Mk II";
    i.note = "Three heads behind push buttons, a valve in front and the magnet that wipes the tape: it leaves a lopsided, noisier tape and a trace of the last round. Built from descriptions; the distances of the heads, the length of the loop and all filters are estimated. "
             "Mono behind an untouched dry sound. Head 3 Time stands for the speed of the later models; it, Note, Tape Age, Wow and Flutter, Noise, Level and Direct Level are added.";
    i.params = {
        knobParam ("gain", "Gain", 4.0), knobParam ("echo", "Echo", 4.7), knobParam ("repeat", "Repeat", 5.0), switchParam ("head1", "Head 1", false), switchParam ("head2", "Head 2", true), switchParam ("head3", "Head 3", true),
        timeParam ("time", "Head 3 Time", 180.0, 600.0, 330.0), noteParam(), percentParam ("age", "Tape Age", 35.0), percentParam ("wow", "Wow and Flutter", 45.0), percentParam ("noise", "Noise", 30.0), levelParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<ButtonLoop> (r, i);
}
} // namespace mr::delay
