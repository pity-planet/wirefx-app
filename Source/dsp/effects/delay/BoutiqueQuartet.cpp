// Magnetic Quartet. One record head and four playback heads that stand on a rail: Spacing slides
// them between four patterns, Time slides the whole rail, Speed is the motor. Every head has a
// level, a place in the picture and a switch that sends it back to the record head. Next to the
// machine stand a spring tank and a long loop for sound on sound.
//   in > preamplifier > (+ heads with feedback) > medium > four heads > level, place > tone > out
#include "BoutiqueBits.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
using namespace boutique;

// Two springs at about 12 kHz: chirp on the way in, then a loop each. Wide by its two pickups.
class QuartetSpring
{
public:
    void prepare (double fs)
    {
        every_ = std::max (1, (int) std::lround (fs / 12000.0)); const double inner = fs / every_;
        for (auto* f : { &in_[0], &in_[1] }) f->lowpass (fs, 4000.0, f == &in_[0] ? 0.541 : 1.307);
        for (auto& side : out_) { side[0].lowpass (fs, 4000.0, 0.541); side[1].lowpass (fs, 4000.0, 1.307); }
        for (size_t s = 0; s < 2; ++s) { length_[s] = (int) ((s == 0 ? 0.0365 : 0.0437) * inner); loop_[s].prepare (length_[s] + 8); turn_[s].set (inner, 2600.0); low_[s].set (inner, 140.0); }
        clear();
    }
    void clear() noexcept
    {
        for (auto& f : in_) f.reset();
        for (auto& side : out_) for (auto& f : side) f.reset();
        for (size_t s = 0; s < 2; ++s) { loop_[s].reset(); turn_[s].reset(); low_[s].reset(); chain_[s].fill (0.0f); was_[s] = now_[s] = 0.0; }
        count_ = 0;
    }
    void process (double x, double& left, double& right) noexcept
    {
        x = in_[1].process (in_[0].process (x));
        if (--count_ < 0)
        {
            count_ = every_ - 1;
            for (size_t s = 0; s < 2; ++s)
            {
                float v = (float) (low_[s].high (x) + 0.80 * turn_[s].low (loop_[s].tap (length_[s] - 1)));
                for (float& z : chain_[s]) { const float u = v - 0.62f * z; v = 0.62f * u + z; z = u; } // treble comes last
                loop_[s].push (quiet (s == 0 ? -v : v));
                was_[s] = now_[s]; now_[s] = v;
            }
        }
        const double f = 1.0 - (double) count_ / every_, a = was_[0] + f * (now_[0] - was_[0]), b = was_[1] + f * (now_[1] - was_[1]);
        left = out_[0][1].process (out_[0][0].process (a + 0.55 * b)); right = out_[1][1].process (out_[1][0].process (0.55 * a - b));
    }

private:
    int every_ = 4, count_ = 0;
    std::array<int, 2> length_ {};
    std::array<dsp::Biquad, 2> in_;
    std::array<std::array<dsp::Biquad, 2>, 2> out_;
    std::array<dsp::DelayLine, 2> loop_;
    std::array<dsp::OnePole, 2> turn_, low_;
    std::array<std::array<float, 28>, 2> chain_ {};
    std::array<double, 2> was_ {}, now_ {};
};

class MagneticQuartet : public EchoBlock
{
public:
    enum Param { time, feedback, spacing, rec, echo, type, speed, mechanics, wear, lowcut, spring, level1, level2, level3, level4, pan1, pan2, pan3, pan4, loop1, loop2, loop3, loop4, infinite, pause, sos, splice, note, direct };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (infinite) || on (sos) ? kLongestTail : std::max (value (spring) > 0.0 ? 3.0 : 0.0, loopTail (0.001 * timeMs (time, note, 100.0, 4000.0) / pace(), 1.12 * share (feedback))); }

private:
    struct Kind { double drive, lean, lowHz, bodyHz, bodyQ, bodyDb, topHz, wornHz, wow; };
    static constexpr Kind kKinds[3] {
        { 2.6, 0.30,  70.0, 340.0, 0.70, 4.5,  3700.0, 1300.0, 0.7 },   // steel drum: low middle, soon full
        { 1.7, 0.16,  45.0, 115.0, 0.90, 2.5,  6900.0, 2100.0, 1.0 },   // tape: the bump of the heads
        { 0.6, 0.04,  24.0,  62.0, 0.80, 1.0, 13500.0, 4200.0, 0.4 } }; // studio reel
    static constexpr double kLoopSeconds = 30.0;
    struct Voice                                          // behind the heads: left, right and the way back
    {
        dsp::Biquad low, body, top;
        void clear() noexcept { low.reset(); body.reset(); top.reset(); }
        double process (double x) noexcept { return top.process (body.process (low.process (x))); }
    };
    double pace() const noexcept { constexpr double p[3] { 0.5, 1.0, 2.0 }; return p[choice (speed)]; }

    void setup() override
    {
        const double fs = sampleRate();
        track_.prepare (4.3 * fs);
        for (auto& t : take_) t.assign ((size_t) (kLoopSeconds * fs), 0.0f);
        for (size_t k = 0; k < 2; ++k) { open_[0][k].prepare ((k == 0 ? 0.0031 : 0.0083) * fs, 0.55); open_[1][k].prepare ((k == 0 ? 0.0043 : 0.0067) * fs, 0.55); }
        motor_.prepare (fs); motor_.times (0.20, 0.28);
        wow_.prepare (fs, 0.8, { { 0.8, 0.40 }, { 5.4, 0.30 }, { 9.7, 0.20 } });
        for (auto& w : weave_) w.prepare (fs, 0.9);
        contact_.prepare (fs); springs_.prepare (fs);
        for (auto& g : place_) g.prepare (fs, 110.0);
        for (auto* g : { &gain_, &fb_, &wet_, &tank_, &tape_, &keep_, &haas_, &direct_ }) g->prepare (fs, 18.0);
        for (size_t h = 0; h < 4; ++h) { left_[h].prepare (fs, 15.0); right_[h].prepare (fs, 15.0); loop_[h].prepare (fs, 15.0); }
        tone_.prepare (fs / kFilterStep, 30.0); cut_.prepare (fs / kFilterStep, 30.0); kind_.prepare (fs);
    }
    void clear() noexcept override
    {
        track_.clear(); curve_.clear(); for (auto& v : voice_) v.clear(); for (auto& side : open_) for (auto& p : side) p.clear();
        wow_.clear(); contact_.clear(); springs_.clear(); for (auto& w : weave_) w.clear();
        position_ = 0.0; count_ = 0; at_ = length_ = 0; hadSos_ = hadSplice_ = false; age_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), v = pace();
        // Even, triplet, golden and silver; the dial moves from one to the next.
        constexpr double sets[4][4] { { 0.25, 0.5, 0.75, 1.0 }, { 1.0 / 6.0, 1.0 / 3.0, 2.0 / 3.0, 1.0 }, { 0.2361, 0.3820, 0.6180, 1.0 }, { 0.5858, 0.8284, 0.9289, 1.0 } };
        const double p = 3.0 * share (spacing); const auto a = (size_t) std::min (2.0, std::floor (p));
        const double rail = choice (note) > 0 ? std::clamp (0.001 * noteMs (choice (note), bpm(), 100.0, 2000.0) * v, 0.05, 2.0) : 0.001 * value (time);
        double fed = 0.0, apart = 0.0;
        for (size_t h = 0; h < 4; ++h)
        {
            place_[h].to (rail * dsp::lerp (sets[a][h], sets[a + 1][h], p - (double) a), now);
            const double turn = 0.0025 * kPi * (100.0 + value (pan1 + (int) h)), g = share (level1 + (int) h);
            left_[h].to (1.414 * g * std::cos (turn), now); right_[h].to (1.414 * g * std::sin (turn), now);
            fed += on (loop1 + (int) h) ? 1.0 : 0.0; apart = std::max (apart, std::abs (share (pan1 + (int) h)));
        }
        const double even = fed > 1.0 ? std::pow (fed, -0.75) : 1.0;
        for (size_t h = 0; h < 4; ++h) loop_[h].to (on (loop1 + (int) h) ? even : 0.0, now);
        haas_.to (0.8 * (1.0 - std::min (1.0, 2.5 * apart)), now);    // with all heads in the middle the sides are told apart by phase
        motor_.to (on (pause) ? 0.0 : v, now);
        const double m = share (mechanics);
        for (auto& w : weave_) w.set (0.00035 + 0.0011 * m, now);
        wow_.set (kKinds[choice (type)].wow * Unsteady::dial (0.12 + 0.88 * m), now);
        contact_.set (0.8 * m, 0.0);
        gain_.to (dsp::dbToGain (24.0 * share (rec) - 8.0), now);
        fb_.to (on (infinite) ? 1.06 : 1.12 * share (feedback), now);
        wet_.to (0.46 * share (echo), now); direct_.to (share (direct), now); tank_.to (1.1 * share (spring), now);
        cut_.to (std::log (20.0 * std::pow (60.0, share (lowcut))), now);
        kind_.to (choice (type), now); wear_ = share (wear); aim (now); tune();
        const bool open = on (sos), closed = open && on (splice);
        if (open && ! hadSos_) { at_ = 0; length_ = 0; age_ = 0; }
        if (closed && ! hadSplice_ && at_ > (int) (0.05 * fs)) { length_ = at_; at_ = 0; }
        if (open && ! closed && hadSplice_) { at_ = 0; length_ = 0; age_ = 0; }
        hadSos_ = open; hadSplice_ = closed;
        tape_.to (open ? 1.0 : 0.0, now);
        keep_.to (on (infinite) ? 1.0 : std::pow (std::max (share (feedback), 0.02), 0.4), now);
    }
    void aim (bool now) noexcept { const Kind& k = kKinds[kind_.value()]; tone_.to (dsp::lerp (std::log (k.topHz), std::log (k.wornHz), wear_), now); }
    void tune() noexcept
    {
        const double fs = sampleRate(); const Kind& k = kKinds[kind_.value()];
        const double top = std::min (std::exp (tone_.value()) * std::pow (std::max (motor_.speed(), 0.2), 0.55), 0.44 * fs), low = std::max (k.lowHz, std::exp (cut_.value()));
        for (auto& v : voice_) { v.low.highpass (fs, low, 0.6); v.body.peak (fs, k.bodyHz, k.bodyQ, k.bodyDb); v.top.lowpass (fs, top, 0.66); }
        round_ = 1.0 / dsp::dbToGain (0.8 * k.bodyDb); drive_ = k.drive; lean_ = k.lean;
    }
    // Sound on sound: the first round is open-ended, Splice closes it, and from then on
    // everything is written on top of what comes round. Where the ends meet, playing goes on.
    double loopTape (std::vector<float>& take, double x) noexcept
    {
        float& cell = take[(size_t) at_];
        if (length_ == 0) { cell = (float) (x * std::min (1.0, age_ / 480.0)); return 0.0; }
        const double old = cell;
        cell = (float) quiet (loopLimit (keep_.value() * old + x));
        return old;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            const double dip = kind_.next();
            if (--count_ <= 0) { count_ = kFilterStep; aim (false); if (tone_.moving() || cut_.moving() || std::abs (motor_.speed() - tuned_) > 1.0e-3) { tone_.next(); cut_.next(); tuned_ = motor_.speed(); tune(); } }
            const double motor = motor_.next(), step = motor > 2.0e-3 ? motor * (1.0 + wow_.next (1.0)) / fs : 0.0, live = std::min (1.0, 8.0 * motor);
            position_ += step; contact_.step (position_, 0.0);
            const double touch = contact_.gain() * live, gain = gain_.next(), fb = fb_.next() * round_, haas = haas_.next(), wet = wet_.next() * dip, tape = tape_.next();
            keep_.next();
            for (size_t h = 0; h < 4; ++h) { place_[h].next(); loop_[h].next(); left_[h].next(); right_[h].next(); }
            if (step > 0.0) track_.advance (step);
            double left = 0.0, right = 0.0, again = 0.0;
            for (size_t h = 0; h < 4; ++h)                    // every head has a weave of its own
            {
                const double gl = left_[h].value(), gr = right_[h].value(), k = loop_[h].value(), early = 2.0 * step + motor * weave_[h].next();
                if (gl + gr < 1.0e-6 && k == 0.0) continue;
                const double v = touch * track_.play ((int) h, place_[h].value() - early);
                left += gl * v; right += gr * v; again += k * v;
            }
            left = voice_[0].process (left); right = voice_[1].process (right); again = voice_[2].process (again);
            const double both = (double) l[i] + r[i], echoes = left + right;
            if (step > 0.0) track_.record (curve_.process (drive_ * (bent (0.45 * gain * both) / 0.9 + fb * again), lean_) / drive_);
            if (haas > 0.0)
            {
                left  += haas * (open_[0][1].process (open_[0][0].process (left))  - left);
                right += haas * (open_[1][1].process (open_[1][0].process (right)) - right);
            }
            const double heard[2] { wet * left, wet * right };
            double sl = 0.0, sr = 0.0; const double dry = direct_.next();
            if (const double t = tank_.next(); t > 0.0) { springs_.process (0.35 * both + 0.4 * echoes, sl, sr); sl *= t; sr *= t; }
            for (size_t c = 0; c < 2; ++c)
            {
                float& x = c == 0 ? l[i] : r[i];
                const double y = dry * x + heard[c] + (c == 0 ? sl : sr);
                x = (float) (tape > 0.0 ? y + tape * loopTape (take_[c], tape * y) : y);
            }
            if (tape > 0.0) { ++age_; if (++at_ >= (length_ > 0 ? length_ : (int) take_[0].size())) { if (length_ == 0) length_ = at_; at_ = 0; } }
        }
    }

    Track track_;
    Round curve_;
    std::array<Voice, 3> voice_;
    std::array<std::array<Pass, 2>, 2> open_;
    std::array<std::vector<float>, 2> take_;
    Motor motor_;
    Unsteady wow_ { 0x7F4A7C15u };
    std::array<Wander, 4> weave_ { Wander (0x1B873593u), Wander (0xCC9E2D51u), Wander (0x85EBCA6Bu), Wander (0xC2B2AE35u) };
    Contact contact_;
    QuartetSpring springs_;
    std::array<Glide, 4> place_, left_, right_, loop_;
    Glide gain_, fb_, wet_, tank_, tape_, keep_, haas_, direct_, tone_, cut_;
    Dip kind_;
    double position_ = 0.0, round_ = 1.0, drive_ = 1.0, lean_ = 0.0, wear_ = 0.0, tuned_ = 1.0;
    int count_ = 0, at_ = 0, length_ = 0;
    int64_t age_ = 0;
    bool hadSos_ = false, hadSplice_ = false;
};
} // namespace

void addMagneticQuartet (Registry& r)
{
    EffectInfo i;
    i.id = "delay.quartet"; i.name = "Magnetic Quartet";
    i.reference = "Strymon Volante";
    i.note = "A magnetic echo with three media and four playback heads on a movable rail, each with its own level, place and feedback, with a spring tank and a loop for sound on sound. "
             "Our own design after the published controls and behaviour.";
    i.params = {
        timeParam ("time", "Time", 200.0, 2000.0, 760.0), percentParam ("feedback", "Repeats", 45.0), percentParam ("spacing", "Spacing", 0.0), percentParam ("rec", "Rec Level", 45.0),
        percentParam ("echo", "Echo Level", 60.0), choiceParam ("type", "Type", { "Drum", "Tape", "Studio" }, 1), choiceParam ("speed", "Speed", { "Half", "Normal", "Double" }, 1),
        percentParam ("mechanics", "Mechanics", 35.0), percentParam ("wear", "Wear", 25.0), percentParam ("lowcut", "Low Cut", 15.0), percentParam ("spring", "Spring", 20.0),
        percentParam ("level1", "Head 1", 60.0), percentParam ("level2", "Head 2", 80.0), percentParam ("level3", "Head 3", 80.0), percentParam ("level4", "Head 4", 100.0),
        percentParam ("pan1", "Pan 1", -80.0, -100.0, 100.0), percentParam ("pan2", "Pan 2", 80.0, -100.0, 100.0), percentParam ("pan3", "Pan 3", -45.0, -100.0, 100.0), percentParam ("pan4", "Pan 4", 30.0, -100.0, 100.0),
        switchParam ("loop1", "Feedback 1", false), switchParam ("loop2", "Feedback 2", false), switchParam ("loop3", "Feedback 3", true), switchParam ("loop4", "Feedback 4", true),
        switchParam ("infinite", "Infinite", false), switchParam ("pause", "Pause", false), switchParam ("sos", "Sound on Sound", false), switchParam ("splice", "Splice", false), noteParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<MagneticQuartet> (r, i);
}
} // namespace mr::delay
