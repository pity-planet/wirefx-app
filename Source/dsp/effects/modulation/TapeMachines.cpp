// Tape without echo: a machine that has eaten its tape.
#include "Movement.h"

#include <atomic>

namespace mr::modulation
{
namespace
{
using namespace movement;

// --- chewed tape -------------------------------------------------------------------------------
class ChewedTape : public ModEffect
{
public:
    enum Param { flutter, feedback, distortion, mix, level, speed, dropouts, lowcut, highcut, notes };
    explicit ChewedTape (const EffectInfo& i) : ModEffect (i, 2) {}
    double tailSeconds() const noexcept override { return rings_.load (std::memory_order_relaxed); }

private:
    static constexpr double kCents = 100.0;            // largest change of pitch at full Flutter
    static constexpr double kEcho = 0.035;             // seconds between the head and its echo
    static constexpr double kCeiling = 3.0;
    static constexpr int kCreases = 8;

    // The way one damaged spot moves the tape while it passes: nothing at either end, a few
    // uneven swings between them. Scaled so that the steepest part has a slope of 1 per turn.
    struct Crease
    {
        std::array<double, 3> size {}, phase {};
        double scale = 1.0;
        double at (double p) const noexcept
        {
            double sum = 0.0;
            for (size_t k = 0; k < 3; ++k) sum += size[k] * std::sin (2.0 * kPi * (kWaves[k] * p + phase[k]));
            return scale * (0.5 - 0.5 * std::cos (2.0 * kPi * p)) * sum;
        }
        static constexpr std::array<double, 3> kWaves { 2.0, 3.0, 5.0 };
    };
    struct Side
    {
        void reset() noexcept { over.reset(); line.reset(); muffled.reset(); returned.reset(); band.reset(); back = 0.0; }
        dsp::Oversampler over;
        dsp::DelayLine line;
        dsp::OnePole muffled, returned;
        parts::WetBand band;
        double back = 0.0;
    };

    void build() override
    {
        dsp::Noise random (0x2B5Du);
        lowest_ = highest_ = 0.0;
        for (auto& c : crease_)
        {
            for (size_t k = 0; k < 3; ++k) { c.size[k] = 0.6 + 0.4 * random.next(); c.phase[k] = random.next(); }
            c.scale = 1.0;
            double steep = 0.0;
            constexpr int n = 720;
            for (int i = 0; i < n; ++i) steep = std::max (steep, std::abs (c.at ((i + 1.0) / n) - c.at ((double) i / n)) * n);
            c.scale = 1.0 / steep;
            for (int i = 0; i < n; ++i) { const double v = c.at ((double) i / n); lowest_ = std::min (lowest_, v); highest_ = std::max (highest_, v); }
        }
        // At the slowest speed the tape has the most time to run away.
        longest_ = (centsToRatio (kCents) - 1.0) / 0.05 * (highest_ - lowest_);
        for (auto& s : side_)
        {
            s.over.setFactor (factor());
            s.line.prepare ((int) ((longest_ + kEcho) * fs()) + 8);
            s.muffled.set (fs(), 700.0); s.returned.set (fs(), 3500.0);
            s.band.prepare (fs());
        }
        turn_.prepare (fs());
        reach_.seconds (fs(), 0.25);
    }
    void clear() noexcept override
    {
        for (auto& s : side_) s.reset();
        turn_.reset(); last_ = 0.0; back_ = false;
        random_ = dsp::Noise (0x6F43u);
        throwCrease();
        reach_.snap (wanted_);
        hole_ = 0; holeLength_ = 1; holeDepth_ = 0.0; wait_ = (int) (0.4 * fs());
    }
    void unlink() noexcept override { side_[1] = side_[0]; }
    void dials() noexcept override
    {
        turn_.setHz (sweepHz (notes, value (speed), 0.05, 6.0));
        // Seconds of delay per unit of a crease: a slope of 1 per turn becomes the wanted pitch.
        wanted_ = (centsToRatio (kCents * value (flutter) / 100.0) - 1.0) / turn_.hz();
        loop_ = value (feedback) / 100.0;
        const double drive = dsp::dbToGain (-14.0 + 34.0 * value (distortion) / 100.0);
        to (in_, drive / kCeiling); to (out_, kCeiling / drive); // small signals pass the loop unchanged
        torn_ = value (dropouts) / 100.0;
        const EvenBlend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet * std::pow (std::max (1.0, drive), 0.55) * std::pow (1.0 - loop_ * loop_, 0.4)); to (level_, dsp::dbToGain (value (level)));
        for (auto& s : side_) s.band.set (value (lowcut), value (highcut));
        // Turns through the loop until 60 dB are gone, each the echo and the longest delay long.
        rings_.store (0.3 + (turnsToSilence (loop_) + 1.0) * (kEcho + wanted_ * (highest_ - lowest_)), std::memory_order_relaxed);
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void throwCrease() noexcept
    {
        which_ = std::min (kCreases - 1, (int) (0.5 * (random_.next() + 1.0) * kCreases));
        weight_ = 0.925 + 0.075 * random_.next(); // 0.85 to 1
    }
    // Now and then the tape leaves the head: up to 20 dB and most of the treble are gone for
    // 40 to 140 ms.
    double hole() noexcept
    {
        if (hole_ > 0)
        {
            const double e = std::min (1.0, 2.0 * std::sin (kPi * hole_ / holeLength_)) * holeDepth_;
            if (--hole_ == 0)
            {
                // The more of them, the closer together: up to four per turn of the reel.
                const double mean = std::clamp (1.0 / (turn_.hz() * (0.5 + 3.5 * torn_)), 0.12, 6.0);
                wait_ = (int) (-std::log (0.5 * (random_.next() + 1.0) + 1.0e-4) * mean * fs());
            }
            return e;
        }
        if (--wait_ <= 0)
        {
            holeLength_ = hole_ = (int) ((0.09 + 0.05 * random_.next()) * fs());
            holeDepth_ = torn_ * (0.75 + 0.25 * random_.next());
        }
        return 0.0;
    }
    void frame (double& l, double& r) noexcept override
    {
        // One turn of the reel brings the damaged spot round once. While the song pulls the
        // reel back over its start the crease stays the same.
        const double p = turn_.at();
        if (p - last_ > 0.5) back_ = true;
        else if (last_ - p > 0.5) { if (! back_) throwCrease(); back_ = false; }
        last_ = p;
        const double reach = reach_.next (wanted_);
        const double delay = std::min (1.0 + fs() * reach * (weight_ * crease_[(size_t) which_].at (p) - lowest_), longest_ * fs());
        turn_.advance();
        const double e = hole(), gain = 1.0 - 0.9 * e, echo = delay + kEcho * fs();
        const double level = level_.next(), dry = level * dry_.next(), wet = level * wet_.next(), in = in_.next(), out = out_.next();
        const auto run = [&] (Side& s, double x) noexcept
        {
            const double taped = s.over.process (x + loop_ * s.back, [&] (double v) noexcept { return out * soft (in * v); });
            s.line.push (taped);
            s.back = s.returned.low (s.line.read (echo));
            const double y = s.line.read (delay), dull = s.muffled.low (y);
            return dry * x + wet * s.band.process (gain * (y + e * (dull - y)));
        };
        l = run (side_[0], l);
        r = linked() ? l : run (side_[1], r);
    }

    std::array<Side, 2> side_;
    std::array<Crease, kCreases> crease_;
    Phase turn_;
    dsp::Noise random_;
    Lag reach_;
    Ramp in_, out_, dry_, wet_, level_;
    std::atomic<double> rings_ { 10.0 };
    double wanted_ = 0.0, lowest_ = 0.0, highest_ = 0.0, longest_ = 0.1, loop_ = 0.0, torn_ = 0.0, last_ = 0.0, weight_ = 1.0, holeDepth_ = 0.0;
    int which_ = 0, hole_ = 0, holeLength_ = 1, wait_ = 0;
    bool back_ = false;
};
} // namespace

void addChewedTape (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.chewed-tape";
    i.name = "Chewed Tape";
    i.method = Method::behavioural;
    i.note = "Built from a published description of a damaged tape; everything else is our own. A damaged spot comes round once per turn of the reel and bends the pitch by up to a semitone, never twice in the same way. "
             "Between its visits the sound drops out at random, and an echo 35 ms behind the head feeds the damage back. At slow speeds the wet sound runs up to a tenth of a second late. Level, Dropouts and Note are additions.";
    i.params = {
        percent ("flutter", "Flutter", 70.0f),
        percent ("feedback", "Feedback", 45.0f, 90.0f),
        percent ("distortion", "Distortion", 65.0f),
        percent ("mix", "Mix", 100.0f),
        decibels ("level", "Level", -12.0f, 12.0f, -1.0f),
        hertz ("speed", "Speed", 0.05f, 6.0f, 0.5f, 0.279f, true),
        percent ("dropouts", "Dropouts", 30.0f),
        hertz ("lowcut", "Low Cut", 20.0f, 800.0f, 60.0f, 0.348f, false),
        hertz ("highcut", "High Cut", 500.0f, 20000.0f, 5000.0f, 0.348f, false),
        note(),
    };
    addBlock<ChewedTape> (r, i);
}
} // namespace mr::modulation
