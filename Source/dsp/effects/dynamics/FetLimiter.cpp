#include "DynamicsDsp.h"
#include "FetLimiter.h"
#include "Iron.h"

namespace mr::dynamics
{
namespace
{
// Both units run through this frame. The mono one is two independent units for a
// stereo signal; the stereo one ties the memory capacitors when Stereo link is on.
class FetLimiterBlock : public DynBlock
{
public:
    FetLimiterBlock (const EffectInfo& info, const FetUnit& unit) : DynBlock (info), unit_ (unit) {}

    void prepare (double fs, int) override
    {
        const int factor = factorFor (fs, 4);
        rate_ = fs * factor;
        for (auto& p : paths_) { p.over.setFactor (factor); p.dry.setFactor (factor); p.low.set (rate_, 48.0e3); p.high.set (rate_, 8.0); p.air.set (rate_, unit_.airHz); p.floor.lowShelf (rate_, unit_.floorHz, 0.6, unit_.floorDb); p.open.peak (rate_, unit_.openHz, 0.6, unit_.openDb); p.core.prepare (rate_, 60.0); p.core.set (unit_.coreLevel, unit_.coreShare, unit_.coreStanding); }
        for (auto& l : loops_)
        {
            l.prepare (rate_);
            for (auto& s : l.side)
            {
                s.junction = unit_.junction;
                s.stage.fet = Jfet::of (unit_.idss, unit_.pinch);
                s.stage.load = unit_.load; s.stage.gateShare = unit_.gateShare; s.stage.tap = unit_.tap;
                s.stage.gain = unit_.gain; s.stage.forward = unit_.forward; s.stage.high = unit_.high; s.stage.low = unit_.low;
            }
        }
        for (auto* g : { &input_, &output_, &attack_, &release_, &cut_ }) g->prepare (fs / kStep, 12.0);
        mix_.prepare (fs, 12.0);
        watch_.prepare (fs);
        updateAll();
        reset();
    }

    void reset() noexcept override
    {
        for (auto* g : { &input_, &output_, &attack_, &release_, &cut_, &mix_ }) g->snap();
        apply();
        inputNow_ = inputShare_; outputNow_ = outputShare_;
        for (auto& p : paths_) { p.over.reset(); p.dry.reset(); p.low.reset(); p.high.reset(); p.air.reset(); p.floor.reset(); p.open.reset(); p.core.reset(); p.grit = 0.0; }
        for (auto& l : loops_) l.reset();
        watch_.reset();
        dryRuns_ = false;
        counter_ = 0;
        show (shown());
    }

    void process (Block& b) noexcept override
    {
        const bool starts = watch_.starts (b), stereo = watch_.two();
        if (starts) { paths_[1] = paths_[0]; loops_[0].side[1] = loops_[0].side[0]; loops_[1] = loops_[0]; }
        else if (stereo && tied_ != wasTied_)
        {
            if (tied_) loops_[0].side[1] = loops_[1].side[0];
            else { loops_[1] = loops_[0]; loops_[1].side[0] = loops_[0].side[1]; }
        }
        wasTied_ = tied_;

        const int factor = paths_[0].over.factor();
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0)
            {
                counter_ = kStep;
                if (input_.moving() || output_.moving() || attack_.moving() || release_.moving() || cut_.moving())
                {
                    for (auto* g : { &input_, &output_, &attack_, &release_, &cut_ }) g->next();
                    apply();
                }
            }
            // The two level pots are gains and move in every sample, not once per step.
            inputNow_ += (inputShare_ - inputNow_) / counter_;
            outputNow_ += (outputShare_ - outputNow_) / counter_;
            const double wet = mix_.next();
            if (wet < 1.0 && ! dryRuns_) for (auto& p : paths_) p.dry.reset();
            dryRuns_ = wet < 1.0;

            float* io[2] { b.left + i, b.right + i };
            const int channels = stereo ? 2 : 1;
            if (counter_ == kStep) grit();
            double x[2][Resampler::kMost];
            for (int c = 0; c < channels; ++c) paths_[(size_t) c].over.up (*io[c] * kFullScaleVolts, x[c]);
            for (int n = 0; n < factor; ++n)
            {
                if (tied_ || channels == 1)
                {
                    auto& l = loops_[0];
                    for (int c = 0; c < channels; ++c) l.side[c].e = x[c][n] * inputNow_;
                    l.tick (channels);
                    for (int c = 0; c < channels; ++c) x[c][n] = line (paths_[(size_t) c], l.side[c].out);
                }
                else for (int c = 0; c < 2; ++c)
                {
                    auto& l = loops_[(size_t) c];
                    l.side[0].e = x[c][n] * inputNow_;
                    l.tick (1);
                    x[c][n] = line (paths_[(size_t) c], l.side[0].out);
                }
            }
            for (int c = 0; c < channels; ++c)
            {
                auto& p = paths_[(size_t) c];
                double y = p.over.down (x[c]) / kFullScaleVolts;
                if (dryRuns_)
                {
                    double d[Resampler::kMost];
                    p.dry.up (*io[c], d);
                    y = wet * y + (1.0 - wet) * p.dry.down (d);
                }
                *io[c] = toFloat (y);
            }
            if (channels == 1) *io[1] = *io[0];
        }
        show (shown());
    }

protected:
    static constexpr int kStep = 8;
    struct Path { Resampler over, dry; dsp::OnePole low, high, air; dsp::Biquad floor, open; Iron core; double grit = 0.0; };

    // Turns the knobs' values into the control side of one loop.
    virtual void configure (FetLoop<2>::Control& c) noexcept = 0;

    void apply() noexcept
    {
        using circuit::Taper; using circuit::taperFraction;
        inputShare_ = taperFraction (Taper::audio, 0.1 * input_.value());
        outputShare_ = taperFraction (Taper::audio, 0.1 * output_.value()) * unit_.lineGain;
        const double source = unit_.series + unit_.inputPot * inputShare_ * (1.0 - inputShare_);
        for (auto& l : loops_)
        {
            for (auto& s : l.side) { s.source = source; s.cut.set (rate_, cut_.value()); }
            auto& c = l.control;
            c.balance = unit_.controlBalance; c.limit = unit_.controlLimit; c.memory = unit_.memory; c.rest = unit_.rest;
            c.gateFeed = unit_.gateFeed; c.gateBlock = unit_.gateBlock; c.gateBleed = unit_.gateBleed;
            c.gateLift = -l.side[0].stage.restFor (unit_.idleDb, unit_.series); // the Q-bias trimmer
            c.couple = unit_.couple; c.feed = unit_.feed; c.kickC = unit_.kick;
            c.active = attack_.value() > 0.05;                     // the end of the Attack control is a switch
            configure (c);
        }
    }

    double line (Path& p, double v) noexcept
    {
        // The gate feedback straightens the channel only so far: the more current the FET takes, the more of a third harmonic is left.
        const double q = v / unit_.residueLevel;
        v /= std::sqrt (1.0 + p.grit * q * q);
        double y = v * outputNow_;
        if (unit_.lean > 0.0)
        {
            // Class A inside a feedback loop: a trace of a second harmonic, clean almost up to the limit, then it closes quickly.
            const double t = y / unit_.lineLimit;
            y -= unit_.lean * y * t;
            if (const double t2 = t * t; t2 > 0.06) { const double t4 = t2 * t2; y /= std::pow (1.0 + t4 * t4 * t2, 0.1); }
        }
        y = p.core.tick (std::clamp (y, -unit_.lineLimit, unit_.lineLimit));
        if (unit_.floorDb != 0.0) y = p.open.process (p.floor.process (y));
        y = unit_.trim * (y + unit_.air * p.air.high (y));
        return p.high.high (p.low.low (y));
    }

    FetUnit unit_;
    double rate_ = 192000.0, inputShare_ = 0.15, outputShare_ = 1.0, inputNow_ = 0.15, outputNow_ = 1.0;
    Glide input_, output_, attack_, release_, cut_, mix_;
    int ratio_ = 0;
    bool tied_ = false;

    // With all buttons in, the bias of the FET is off its trimmed point and little is cancelled any more: two units
    // gave 18 and 32 % of intermodulation where 4:1 gives 2, most of it already at a few dB of reduction.
    virtual bool upset() const noexcept { return false; }

private:
    void grit() noexcept
    {
        for (int c = 0; c < (watch_.two() ? 2 : 1); ++c)
        {
            const double db = tied_ ? loops_[0].reduction (c) : loops_[(size_t) c].reduction (0), s = std::min (std::max (dsp::dbToGain (db - unit_.idleDb) - 1.0, 0.0), 9.0);
            paths_[(size_t) c].grit = 2.0 * unit_.residue * (upset() ? 250.0 * s / (1.0 + 1.2 * s) : s / (1.0 + 0.35 * s));
        }
    }
    // Counted from the reduction at rest, as the meter's zero is.
    double shown() const noexcept
    {
        const double g = watch_.two() && ! tied_ ? std::max (loops_[0].reduction (0), loops_[1].reduction (0)) : loops_[0].reduction (0);
        return std::max (0.0, g - unit_.idleDb);
    }

    std::array<FetLoop<2>, 2> loops_;
    std::array<Path, 2> paths_;
    SideWatch watch_;
    int counter_ = 0;
    bool dryRuns_ = false, wasTied_ = false;
};

class FetMono final : public FetLimiterBlock
{
public:
    enum Param { input, output, attack, release, ratio, mix, scHp };
    explicit FetMono (const EffectInfo& info) : FetLimiterBlock (info, monoFetUnit()) {}

protected:
    void update (int index) noexcept override
    {
        const double x = value (index);
        switch (index)
        {
            case input:   input_.set (x); break;
            case output:  output_.set (x); break;
            case attack:  attack_.set (x); break;
            case release: release_.set (x); break;
            case ratio:   ratio_ = choice (ratio); apply(); break;
            case mix:     mix_.set (0.01 * x); break;
            case scHp:    cut_.set (x); break;
            default:      break;
        }
    }
    bool upset() const noexcept override { return ratio_ == 4; }
    void configure (FetLoop<2>::Control& c) noexcept override
    {
        c.gain = unit_.controlGain * monoTap (ratio_);
        // Counted from the Q-bias voltage, to which the ladder returns. The lift of the gate stands for it.
        c.offset = (c.gateLift - 10.0) * monoLadder (ratio_);
        const double p = 0.1 * attack_.value(), start = unit_.attackPot * p + 1.0;  // wiper joined to the start by 470 ohm and 22 nF
        c.attackA = parallel (start, unit_.attackStop);
        c.attackB = unit_.attackPot * (1.0 - p) + 1.0;
        c.release = monoRelease (0.1 * release_.value());
    }
};

class FetStereo final : public FetLimiterBlock
{
public:
    enum Param { input, output, attack, release, ratio, link, mix, scHp };
    explicit FetStereo (const EffectInfo& info) : FetLimiterBlock (info, stereoFetUnit()) {}

protected:
    void update (int index) noexcept override
    {
        const double x = value (index);
        switch (index)
        {
            case input:   input_.set (x); break;
            case output:  output_.set (x); break;
            case attack:  attack_.set (x); break;
            case release: release_.set (x); break;
            case ratio:   ratio_ = choice (ratio); apply(); break;
            case link:    tied_ = isOn (link); break;
            case mix:     mix_.set (0.01 * x); break;
            case scHp:    cut_.set (x); break;
            default:      break;
        }
    }
    void configure (FetLoop<2>::Control& c) noexcept override
    {
        c.gain = unit_.controlGain * stereoGain (ratio_);
        // CR10 takes back the drop of the rectifier diode, 0.72 V at 4 to 8 mA, and part of the follower's.
        c.offset = 2.0 * kStereoDiode - 0.72 - stereoOffset (ratio_);
        c.attackA = 0.0;
        c.attackB = unit_.attackPot * (1.0 - 0.1 * attack_.value()) + unit_.attackStop;
        c.release = stereoRelease (0.1 * release_.value());
    }
};
} // namespace

void addFetLimiters (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.fet-limiter";
    i.name = "Iron Needle";
    i.reference = "UREI 1176LN";
    i.method = Method::circuit;
    i.note = "Attenuator, preamp, ratio ladders, rectifier and timing network solved from the factory schematic as one closed loop. Preamp, control amplifier and line amplifier are ideal stages "
             "with their clip levels. The gain FET is a factory-selected part, so its values are nominal. What the FET leaves of a third harmonic, rising with the reduction and most with all buttons in, the class A output and the core of the transformer are behavioural and set to distortion measured on three units; the response is even, as printed. "
             "The printed release is the time constant of the memory: after a long loud passage a second capacitor behind the gate makes the way back several times longer. "
             "Two units run side by side for a stereo signal. Mix and the side chain filter are additions.";
    i.params = { knob ("input", "Input", 5.0f), knob ("output", "Output", 6.0f), knob ("attack", "Attack", 5.0f), knob ("release", "Release", 5.0f),
                 choices ("ratio", "Ratio", { "4:1", "8:1", "12:1", "20:1", "All" }, 0), mixParam(), sideLowCut() };
    addBlock<FetMono> (r, i);

    EffectInfo s;
    s.id = "dynamics.fet-limiter-stereo";
    s.name = "Twin Needle";
    s.reference = "UREI 1178 Dual Peak Limiter";
    s.method = Method::circuit;
    s.note = "Solved from the factory schematic as one closed loop: attenuator, preamp with its feed-forward, rectifier with ratio and threshold currents, timing, stereo tie. "
             "Op-amps are ideal with +-18 V supplies. The dual FET uses nominal values. The third harmonic that rises with the reduction, the core of the output transformer and the lean, open balance are behavioural and ours. Mix and the side chain filter are additions.";
    s.params = { knob ("input", "Input", 5.0f), knob ("output", "Output", 5.0f), knob ("attack", "Attack", 5.0f), knob ("release", "Release", 5.0f),
                 choices ("ratio", "Ratio", { "4:1", "8:1", "12:1", "20:1" }, 0), toggle ("link", "Stereo link", true), mixParam(), sideLowCut() };
    addBlock<FetStereo> (r, s);
}
} // namespace mr::dynamics
