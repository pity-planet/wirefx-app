// Twelve-Way Loop. The heads are bolted down at 1, 2, 3 and 4, and the motor sets the time, so
// a turn of Repeat Rate bends everything on the tape. The tape remembers: its magnetism follows
// the field only after a dead zone. One mixing bus feeds both the ear and Intensity; tone
// controls stand behind it, outside the loop. Next to it stands a stereo reverb of five kinds.
//   in > saturation > (+ bus x intensity) > field with a dead zone > tape > heads of the mode > bus > tone > out
#include "BoutiqueBits.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
using namespace boutique;

// Four rooms from one ring: four stations, each two all-passes, a line and a damper, fed on
// the left at one side of the ring and on the right at the other. The springs are something
// else: two loops with a chain of first-order all-passes in each, so every round is a longer chirp.
class TwelveWayRoom
{
public:
    enum Kind { spring, hall, plate, room, ambience };
    void prepare (double fs)
    {
        fs_ = fs;
        for (size_t k = 0; k < 4; ++k) { a_[k].prepare (0.001 * kA[k] * fs, 0.62); b_[k].prepare (0.001 * kB[k] * fs, 0.55, 0.003 * fs); line_[k].prepare ((int) (0.001 * kD[k] * fs) + 8); sway_[k].prepare (fs, 0.55 + 0.17 * (double) k); sway_[k].set (0.00035 * fs, true); }
        stretch_ = std::max (1, (int) std::lround (fs / 12000.0));
        for (size_t s = 0; s < 2; ++s) { coil_[s].prepare ((int) (0.05 * fs)); chain_[s].assign ((size_t) (kChain * stretch_), 0.0f); bite_[s].set (fs, 3900.0); }
        for (auto* f : { &in_, &out_[0], &out_[1] }) f->lowpass (fs, 4300.0, 0.9);
        thin_.set (fs, 130.0);
        clear();
    }
    void clear() noexcept
    {
        for (size_t k = 0; k < 4; ++k) { a_[k].clear(); b_[k].clear(); line_[k].reset(); damp_[k].reset(); sway_[k].clear(); }
        for (size_t s = 0; s < 2; ++s) { coil_[s].reset(); std::fill (chain_[s].begin(), chain_[s].end(), 0.0f); bite_[s].reset(); }
        in_.reset(); out_[0].reset(); out_[1].reset(); thin_.reset(); last_ = 0.0; at_ = 0;
    }
    void set (int kind, double stretch) noexcept
    {
        constexpr double size[5] { 1.0, 1.0, 0.58, 0.36, 0.17 }, seconds[5] { 2.6, 3.0, 2.0, 0.9, 0.45 }, damp[5] { 0.0, 5200.0, 8200.0, 5600.0, 7600.0 };
        kind_ = kind;
        if (kind == spring) { for (size_t s = 0; s < 2; ++s) hold_[s] = -std::pow (10.0, -3.0 * (kCoil[s] + 0.011) / (seconds[0] * stretch)); return; }
        for (size_t k = 0; k < 4; ++k)
        {
            const double z = size[kind];
            a_[k].length (0.001 * kA[k] * z * fs_); b_[k].length (0.001 * kB[k] * z * fs_); n_[k] = std::max (8, (int) (0.001 * kD[k] * z * fs_));
            keep_[k] = std::pow (10.0, -3.0 * 0.001 * (kA[k] + kB[k] + kD[k]) * z / (seconds[kind] * stretch));
            damp_[k].set (fs_, damp[kind]);
        }
    }
    void process (double l, double r, double& left, double& right) noexcept
    {
        left = right = 0.0;
        if (kind_ == spring)
        {
            const double x = in_.process (thin_.high (0.5 * (l + r)));
            for (size_t s = 0; s < 2; ++s)
            {
                float v = (float) (x + hold_[s] * bite_[s].low (coil_[s].tap ((int) (kCoil[s] * fs_) - 1)));
                float* z = chain_[s].data() + at_ * kChain;
                for (int k = 0; k < kChain; ++k) { const float u = v - 0.58f * z[k]; v = 0.58f * u + z[k]; z[k] = u; }
                coil_[s].push (quiet (v));
                left += v; right += s == 0 ? v : -v;
            }
            if (++at_ >= stretch_) at_ = 0;
            left = 0.75 * out_[0].process (left); right = 0.75 * out_[1].process (right);
            return;
        }
        double v = last_;
        for (size_t k = 0; k < 4; ++k)
        {
            if (k == 0) v += 0.5 * l; else if (k == 2) v += 0.5 * r;
            v = b_[k].process (a_[k].process (v), sway_[k].next());
            const double d = line_[k].tap (n_[k] - 1);
            line_[k].push (quiet (v));
            v = keep_[k] * damp_[k].low (d);
            (k & 1 ? right : left) += v + 0.6 * b_[k].tap (0.37); (k & 1 ? left : right) += (k < 2 ? 0.7 : -0.7) * line_[k].tap (n_[k] / 3);
        }
        last_ = v;
    }

private:
    static constexpr int kChain = 22;
    static constexpr double kA[4] { 13.1, 17.3, 11.9, 19.7 }, kB[4] { 29.3, 23.9, 31.7, 26.1 }, kD[4] { 61.3, 53.9, 71.9, 47.3 }, kCoil[3] { 0.0331, 0.0389, 0.0437 };
    double fs_ = 48000.0, last_ = 0.0;
    int kind_ = spring, stretch_ = 4, at_ = 0;
    std::array<Pass, 4> a_, b_;
    std::array<dsp::DelayLine, 4> line_;
    std::array<dsp::OnePole, 4> damp_;
    std::array<Wander, 4> sway_ { Wander (0x243F6A88u), Wander (0x85A308D3u), Wander (0x13198A2Eu), Wander (0x03707344u) };
    std::array<int, 4> n_ { 8, 8, 8, 8 };
    std::array<double, 4> keep_ {};
    std::array<dsp::DelayLine, 3> coil_;
    std::array<std::vector<float>, 3> chain_;
    std::array<dsp::OnePole, 3> bite_;
    std::array<double, 3> hold_ {};
    std::array<dsp::Biquad, 2> out_;
    dsp::Biquad in_;
    dsp::OnePole thin_;
};

class TwelveWayLoop : public EchoBlock
{
public:
    enum Param { time, feedback, echo, mode, reverb, kind, bass, treble, saturation, wow, aged, warp, twist, revtime, note, direct };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (warp) || on (twist) ? kLongestTail : std::max (3.2 * 0.01 * value (revtime), loopTail (0.004 * timeMs (time, note), 1.15 * share (feedback))); }

private:
    static constexpr int kModes[12] { 0b0001, 0b0010, 0b0100, 0b0011, 0b0110, 0b0101, 0b0111, 0b1001, 0b1100, 0b1101, 0b1011, 0b1111 };
    struct Side
    {
        Track tape;
        Round amp, field;
        dsp::Biquad bump, top;
        dsp::OnePole low, air;
        Shelf bass { Shelf::Kind::low, 180.0 }, treble { Shelf::Kind::high, 2600.0 };
        double magnet = 0.0;
        void clear() noexcept { tape.clear(); amp.clear(); field.clear(); bump.reset(); top.reset(); low.reset(); air.reset(); bass.clear(); treble.clear(); magnet = 0.0; }
    };
    void setup() override
    {
        const double fs = sampleRate();
        for (auto& s : side_) { s.tape.prepare (4.3 * 0.75 * fs); s.bump.peak (fs, 95.0, 0.8, 2.0); s.low.set (fs, 48.0); s.bass.prepare (fs); s.treble.prepare (fs); }
        motor_.prepare (fs);
        wow_.prepare (fs, 0.8, { { 1.9, 0.38 }, { 8.7, 0.30 }, { 15.0, 0.20 } });
        contact_.prepare (fs); room_.prepare (fs);
        for (auto& g : tap_) g.prepare (fs, 12.0);
        for (auto* g : { &gain_, &fb_, &wet_, &space_, &direct_ }) g->prepare (fs, 18.0);
        dense_.prepare (fs, 90.0); top_.prepare (fs / kFilterStep, 40.0); type_.prepare (fs);
    }
    void clear() noexcept override { for (auto& s : side_) s.clear(); wow_.clear(); contact_.clear(); room_.clear(); position_ = 0.0; count_ = 0; }
    void update (bool now) noexcept override
    {
        const int heads = kModes[choice (mode)], used = (heads & 1) + (heads >> 1 & 1) + (heads >> 2 & 1) + (heads >> 3 & 1);
        for (int h = 0; h < 4; ++h) tap_[(size_t) h].to (heads >> h & 1 ? std::pow (used, -0.45) : 0.0, now);
        dense_.to (used == 4 ? 1.0 : 0.0, now);                  // all four: the heads stand unevenly, which is denser
        const bool twisted = on (twist), old = on (aged);
        const double speed = 1000.0 / timeMs (time, note);
        motor_.times (twisted ? 1.6 : 0.45, twisted ? 1.6 : 0.70);
        motor_.to (twisted ? 5.0 * speed : speed, now);          // Twist: the motor runs up and the loop runs away
        fb_.to (twisted ? 1.35 : (on (warp) ? 1.12 : 1.15 * share (feedback)), now);
        wet_.to (0.44 * share (echo), now); space_.to (0.80 * share (reverb), now); direct_.to (share (direct), now);
        gain_.to (dsp::dbToGain (26.0 * share (saturation) - 6.0), now);
        for (auto& s : side_) { s.bass.set (0.10 * value (bass), now); s.treble.set (0.10 * value (treble), now); }
        wow_.set (Unsteady::dial (share (wow)) * (old ? 1.5 : 1.0), now);
        contact_.set (old ? 0.62 : 0.0, 0.0);
        top_.to (std::log (old ? 3100.0 : 6400.0), now); zone_ = old ? 0.030 : 0.010; tune();
        type_.to (choice (kind), now); room_.set (type_.value(), share (revtime)); shown_ = type_.value();
    }
    void tune() noexcept { for (auto& s : side_) { s.top.lowpass (sampleRate(), std::exp (top_.value()), 0.75); s.air.set (sampleRate(), 1.8 * std::exp (top_.value())); } }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            if (top_.moving() && --count_ <= 0) { count_ = kFilterStep; top_.next(); tune(); }
            const double dip = type_.next();
            if (type_.value() != shown_) { shown_ = type_.value(); room_.clear(); room_.set (shown_, share (revtime)); }
            const double step = motor_.next() * (1.0 + wow_.next (1.0)) / fs, gain = gain_.next(), fb = fb_.next(), wet = wet_.next(), dense = dense_.next();
            position_ += step; contact_.step (position_, 0.0);
            const double touch = contact_.gain();
            for (auto& g : tap_) g.next();
            constexpr double even[4] { 1.0, 2.0, 3.0, 4.0 }, uneven[4] { 1.0, 1.618, 2.732, 4.0 };
            double y[2];
            for (size_t c = 0; c < 2; ++c)
            {
                Side& s = side_[c];
                const double x = c == 0 ? l[i] : r[i];
                s.tape.advance (step);
                double bus = 0.0;
                for (size_t h = 0; h < 4; ++h)
                    if (const double g = tap_[h].value(); g > 0.0) // the tape runs a hair askew: each side meets the heads at another moment
                        bus += g * s.tape.play ((int) h, dsp::lerp (even[h], uneven[h], dense) + (c == 0 ? -1.0 : 1.0) * (0.0025 + 0.0045 * (double) h) - 3.0 * step);
                bus = s.air.low (s.top.process (s.bump.process (s.low.high (touch * bus))));
                const double field = s.amp.process (gain * x, 0.18) * 0.62 + 0.80 * fb * bus;
                s.magnet = std::clamp (s.magnet, field - zone_, field + zone_);
                s.tape.record (0.7 * s.field.process ((field + 0.75 * (s.magnet - field)) / 0.7));
                y[c] = wet * 3.0 * loopLimit (s.treble.process (s.bass.process (bus)) / 3.0);
            }
            double sl = 0.0, sr = 0.0;
            if (const double g = space_.next(); g > 0.0) { room_.process (l[i] + 0.5 * y[0], r[i] + 0.5 * y[1], sl, sr); sl *= g * dip; sr *= g * dip; }
            const double dry = direct_.next(); l[i] = (float) (dry * l[i] + y[0] + sl); r[i] = (float) (dry * r[i] + y[1] + sr);
        }
    }

    std::array<Side, 2> side_;
    Motor motor_;
    Unsteady wow_ { 0x2545F491u };
    Contact contact_;
    TwelveWayRoom room_;
    std::array<Glide, 4> tap_;
    Glide gain_, fb_, wet_, space_, direct_, dense_, top_;
    Dip type_;
    double position_ = 0.0, zone_ = 0.01;
    int count_ = 0, shown_ = 0;
};
} // namespace

void addTwelveWayLoop (Registry& r)
{
    EffectInfo i;
    i.id = "delay.twelveway"; i.name = "Twelve-Way Loop";
    i.reference = "BOSS RE-202 Space Echo";
    i.note = "A stereo tape loop with four fixed heads in twelve combinations and a motor that sets the time, new or aged tape, a saturating input, five stereo reverbs and a switch that spins the loop up. "
             "Our own design after the published controls and behaviour.";
    i.params = {
        timeParam ("time", "Repeat Rate", 50.0, 700.0, 165.0), percentParam ("feedback", "Intensity", 46.0), percentParam ("echo", "Echo Volume", 60.0),
        choiceParam ("mode", "Mode", { "1: 1", "2: 2", "3: 3", "4: 1+2", "5: 2+3", "6: 1+3", "7: 1+2+3", "8: 1+4", "9: 3+4", "10: 1+3+4", "11: 1+2+4", "12: 1+2+3+4" }, 10),
        percentParam ("reverb", "Reverb Volume", 32.0), choiceParam ("kind", "Reverb Type", { "Spring", "Hall", "Plate", "Room", "Ambience" }, 0),
        percentParam ("bass", "Bass", 0.0, -100.0, 100.0), percentParam ("treble", "Treble", 0.0, -100.0, 100.0), percentParam ("saturation", "Saturation", 45.0), percentParam ("wow", "Wow and Flutter", 45.0),
        switchParam ("aged", "Aged Tape", false), switchParam ("warp", "Endless Repeat", false), switchParam ("twist", "Twist", false), percentParam ("revtime", "Reverb Time", 100.0, 40.0, 200.0), noteParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<TwelveWayLoop> (r, i);
}
} // namespace mr::delay
