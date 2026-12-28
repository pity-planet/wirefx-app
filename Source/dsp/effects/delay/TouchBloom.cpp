// Between echo and reverb: four short lines in a rotation, all-passes, and a pair of
// moving filters that open with the strength of the picking. Hold freezes the trail.
#include "Space.h"
#include "Stage.h"

namespace mr::delay
{
namespace
{
class TouchBloom : public EchoBlock
{
public:
    enum Param { spreadtime, feedback, effect, tone, trigger, direct, mode, touch };
    enum Mode { monoOut, directEffect, stereoOut };
    static constexpr double kLongest = 0.113; // seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return on (trigger) ? kLongestTail : decay() + kLongest; }

private:
    static constexpr std::array<double, 4> kSmear { 0.0043, 0.0057, 0.0071, 0.0089 };
    struct Lane
    {
        Line line;
        FadeTap tap;
        Smear smear;
        Glide gain;
    };
    struct Ear
    {
        dsp::Svf band;
        Tilt tilt;
        Glide direct, dry, wet; // the own side, the middle of both, the trail
    };
    double decay() const noexcept { return 0.4 * std::pow (20.0, share (feedback)); } // 0.4 to 8 s

    void setup() override
    {
        const double fs = sampleRate();
        for (size_t k = 0; k < 4; ++k)
        {
            auto& q = lane_[k];
            q.line.prepare (kLongest * fs + 2.0); q.tap.prepare (fs, 60.0); q.smear.prepare (std::round (kSmear[k] * fs), 0.55); q.gain.prepare (fs, 10.0);
        }
        for (auto& e : ear_) { e.tilt.prepare (fs, 900.0); e.direct.prepare (fs, 10.0); e.dry.prepare (fs, 10.0); e.wet.prepare (fs, 10.0); }
        open_.prepare (fs, 5.0); frozen_.prepare (fs, 20.0); narrow_.prepare (fs, 15.0); touch_.prepare (fs, 15.0);
        hand_.prepare (fs);
        fall_ = std::exp (-1.0 / (0.040 * fs));
        up_ = 1.0 - std::exp (-1.0 / (0.004 * fs)); down_ = 1.0 - std::exp (-1.0 / (0.800 * fs));
    }
    void clear() noexcept override
    {
        for (auto& q : lane_) { q.line.clear(); q.smear.clear(); }
        for (auto& e : ear_) { e.band.reset(); e.tilt.clear(); }
        gate_.reset(); hand_.clear(); level_ = hard_ = 0.0; phase_ = 0.0; count_ = 0;
        colour();
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), seconds = decay();
        // The shortest line lies at 31 ms, the longest reaches 113 ms.
        constexpr double part[4] { 1.0, 1.213, 1.478, 1.7404 };
        const double first = 0.031 * std::pow (kLongest / part[3] / 0.031, share (spreadtime));
        const bool hold = on (trigger);
        for (size_t k = 0; k < 4; ++k)
        {
            auto& q = lane_[k];
            const double samples = std::round (first * part[k] * fs);
            q.tap.to (samples - 1.0, now);
            q.gain.to (hold ? 1.0 : std::pow (10.0, -3.0 * (samples / fs + kSmear[k]) / seconds), now);
        }
        open_.to (hold ? 0.0 : 1.0, now);
        frozen_.to (hold ? 1.0 : 0.0, now);
        touch_.to (share (touch), now);
        const int m = choice (mode);
        narrow_.to (m == stereoOut ? 0.0 : 1.0, now);
        const double d = share (direct), e = loudTop (share (effect), 0.5, 16.0);
        ear_[0].direct.to (m == directEffect ? 0.0 : d, now); ear_[1].direct.to (m == directEffect ? 0.0 : d, now);
        ear_[0].dry.to (m == directEffect ? d : 0.0, now);    ear_[1].dry.to (0.0, now);
        ear_[0].wet.to (m == directEffect ? 0.0 : e, now);    ear_[1].wet.to (e, now);
        for (auto& x : ear_) x.tilt.set (0.24 * value (tone), now); // 12 dB at the ends
    }
    // How far the sound is open, 0 to 1. Without Touch it stays half open.
    double openness() const noexcept { return std::clamp (0.5 + 1.25 * touch_.value() * (hard_ - 0.5), 0.0, 1.0); }
    void colour() noexcept
    {
        const double fs = sampleRate(), o = openness();
        gate_.set (fs, 600.0 * std::pow (13.0, o), 0.6);                  // what enters the trail: 600 Hz to 7.8 kHz
        const double centre = 400.0 * std::pow (3500.0 / 400.0, o);       // where the pair of filters stands
        ear_[0].band.set (fs, centre * std::exp2 (0.45 * std::sin (2.0 * kPi * phase_)), 1.6);
        ear_[1].band.set (fs, centre * std::exp2 (0.45 * std::sin (2.0 * kPi * (phase_ + 0.37))), 1.6);
        body_ = 0.70 - 0.55 * o;                                          // the plain trail steps back as they open
        width_ = 0.35 + 0.65 * o;
    }
    void listen (double x) noexcept
    {
        // Soft below -34 dBFS, hard above -14. The sound opens at once and closes slowly.
        level_ = std::max (x, level_ * fall_);
        const double t = level_ > 0.02 ? std::min (1.0, std::log (level_ / 0.02) / 2.302585093) : 0.0, want = t * t * (3.0 - 2.0 * t);
        hard_ += (want > hard_ ? up_ : down_) * (want - hard_);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        constexpr double turns = 0.31; // the filters wander, in Hz
        for (int i = 0; i < n; ++i)
        {
            const double open = open_.next(), frozen = frozen_.next(), narrow = narrow_.next(), middle = 0.5 * ((double) l[i] + r[i]);
            touch_.next();
            // Held, nothing of the input counts any more and the filters stand still.
            if (frozen < 0.5) listen (std::max (std::abs (l[i]), std::abs (r[i])));
            phase_ += (1.0 - frozen) * turns * (0.4 + 1.2 * openness()) / sampleRate(); phase_ -= std::floor (phase_);
            if (--count_ <= 0) { count_ = kFilterStep; colour(); }

            const double in = 0.5 * open * gate_.process (middle).low;
            std::array<double, 4> v;
            for (size_t k = 0; k < 4; ++k) v[k] = lane_[k].gain.next() * lane_[k].smear.process (lane_[k].tap.read (lane_[k].line));
            const double a = v[0] + v[1], b = v[0] - v[1], c = v[2] + v[3], d = v[2] - v[3];
            const double held = 0.5 * hand_.next (std::max ({ std::abs (v[0]), std::abs (v[1]), std::abs (v[2]), std::abs (v[3]) }), 0.6);
            const double back[4] { held * (a + c), held * (b + d), held * (a - c), held * (b - d) };
            for (size_t k = 0; k < 4; ++k) lane_[k].line.write (loopLimit (back[k] + ((k & 1) == 0 ? in : -in)));

            double out[2] { v[0] - v[2] + 0.5 * (v[1] + v[3]), v[1] - v[3] + 0.5 * (v[0] + v[2]) };
            const double m = 0.5 * (out[0] + out[1]);
            for (size_t e = 0; e < 2; ++e)
            {
                const double t = m + width_ * (out[e] - m);
                out[e] = ear_[e].tilt.process (body_ * t + 1.2 * ear_[e].band.process (t).band);
            }
            const double one = 0.5 * (out[0] + out[1]);
            for (size_t e = 0; e < 2; ++e)
            {
                auto& q = ear_[e];
                float& x = e == 0 ? l[i] : r[i];
                x = (float) (q.direct.next() * x + q.dry.next() * middle + q.wet.next() * (out[e] + narrow * (one - out[e])));
            }
        }
    }

    std::array<Lane, 4> lane_;
    std::array<Ear, 2> ear_;
    Glide open_, frozen_, narrow_, touch_;
    dsp::Svf gate_;
    SlowHand hand_;
    double fall_ = 0.0, up_ = 1.0, down_ = 1.0, level_ = 0.0, hard_ = 0.0, phase_ = 0.0, body_ = 0.4, width_ = 1.0;
    int count_ = 0;
};
} // namespace

void addTouchBloom (Registry& r)
{
    EffectInfo i;
    i.id = "delay.aura"; i.name = "Touch Bloom";
    i.reference = "BOSS TE-2 Tera Echo";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The maker describes only the result. Feedback sets a decay from 0.4 to 8 s. Playing counts as soft below -34 dBFS and as hard above -14 dBFS.";
    i.params = {
        percentParam ("spreadtime", "Spread Time", 50.0), percentParam ("feedback", "Feedback", 60.0), percentParam ("effect", "Effect Level", 75.0), percentParam ("tone", "Tone", 0.0, -50.0, 50.0),
        switchParam ("trigger", "Hold", false), percentParam ("direct", "Direct Level", 100.0), choiceParam ("mode", "Mode", { "Mono", "Direct / Effect", "Stereo" }, 2), percentParam ("touch", "Touch", 60.0),
    };
    addBlock<TouchBloom> (r, i);
}
} // namespace mr::delay
