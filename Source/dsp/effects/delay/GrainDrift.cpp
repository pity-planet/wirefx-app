// Granular delay. The memory is played back in overlapping grains, and every grain
// draws its own delay, pitch, direction or silence when it begins.
#include "Stage.h"

#include <cstdint>

namespace mr::delay
{
namespace
{
class GrainDrift : public EchoBlock
{
public:
    enum Param { time, pitch, grain, param, feedback, mix, mode, freeze, autofreeze, spread, note, grainnote, lfonote, lowcut, highcut, level };
    enum Mode { delayDensity, delayLfo, delayPitch, delayRandom, delayReverse, pitchDetune, pitchDensity, pitchLfo };
    static constexpr double kLongest = 2.5, kLongestGrain = 0.5; // seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        if (on (freeze)) return kLongestTail;
        return loopTail (0.001 * (timeMs (time, note) + 2.0 * timeMs (grain, grainnote)) + kReach, share (feedback));
    }

private:
    static constexpr double kReach = 0.025;  // seconds in which a pitched grain looks for a place that fits
    static constexpr int kPoints = 64;       // compared per candidate
    struct Channel
    {
        Line ring, dull, loop; // memory, the same for grains that read fast, and the way back of the pitch modes
        Steep edge;
        FadeTap tap;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
    };
    struct Grain { double place = 0.0, speed = 1.0, left = 1.0, right = 1.0; bool alive = false; };
    enum class Hold { open, wanted, closing, held };

    void setup() override
    {
        const double fs = sampleRate();
        // Twice as fast or backwards a grain reaches its own length further back.
        const double room = (kLongest + 3.0 * kLongestGrain + 0.2) * fs;
        for (auto& c : ch_) { c.ring.prepare (room); c.dull.prepare (room); c.loop.prepare (kLongest * fs + 64.0); c.tap.prepare (fs); c.low.prepare (fs); c.high.prepare (fs); }
        for (auto* g : { &fb_, &away_ }) g->prepare (fs, 10.0);
        balance_.prepare (fs);
        stride_ = std::max (1, (int) std::lround (fs / 6000.0));
        step_ = std::max (1, (int) std::lround (fs / 12000.0));
        reach_ = (int) (kReach * fs);
        near_.assign ((size_t) (reach_ + kPoints * stride_ + 8), 0.0f);
        closeStep_ = 1.0 / (0.005 * fs);
        fall_ = std::exp (-1.0 / (0.050 * fs));
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) { c.ring.clear(); c.dull.clear(); c.loop.clear(); c.edge.clear(); c.low.clear(); c.high.clear(); }
        noise_ = dsp::Noise (0x5BD1E995u);
        grain_[0] = grain_[1] = {};
        pen_ = 0; age_ = 0.0; at_ = 1.0; lfo_ = 0.0; env_ = 0.0; gate_ = 1.0; blend_ = 1.0; planned_ = 1.0e9;
        hold_ = Hold::open; safe_ = 0; loud_ = false; loudFor_ = 0;
    }
    double chance() noexcept { return 0.5 + 0.5 * noise_.next(); }
    bool pitched() const noexcept { return mode_ >= pitchDetune; }

    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        for (auto& c : ch_) { c.low.set (value (lowcut), ! atMin (lowcut), now); c.high.set (value (highcut), ! atMax (highcut), now); }
        mode_ = std::clamp (choice (mode), 0, (int) pitchLfo);
        amount_ = share (param);
        half_ = std::max (8.0, 0.0005 * timeMs (grain, grainnote) * fs);
        delay_ = std::round (0.001 * timeMs (time, note) * fs);
        shift_ = value (pitch);
        spread_ = share (spread);
        fb_.to (share (feedback), now);
        balance_.set (share (mix), value (level), now);
        even_ = std::min (1.0, share (feedback) * share (feedback) * 1.5);
        // In the pitch modes the sound comes at once and Time is the distance of the repeats.
        away_.to (pitched() ? 1.0 : 0.0, now);
        for (auto& c : ch_) c.tap.to (std::max ((double) Line::kNearest, delay_ - half_), now);
        const double hz = choice (lfonote) > 0 ? 1000.0 / noteMs (choice (lfonote), bpm(), 100.0, 20000.0) : 0.05 * std::pow (200.0, amount_);
        lfoStep_ = hz / fs;

        const double swing = mode_ == delayPitch || mode_ == pitchDetune ? 12.0 * amount_ * amount_ : 0.0;
        const double top = std::clamp ((mode_ == pitchLfo ? std::abs (shift_) : shift_) + swing, 0.0, 12.0);
        for (auto& c : ch_) c.edge.set (fs, 0.42 * fs / std::exp2 (top / 12.0));
        autoStart_ = share (autofreeze) > 0.0 ? dsp::dbToGain (-6.0 - 0.54 * value (autofreeze)) : 1.0e9;
        ask_ = on (freeze);
    }

    // -1..1, one turn per period.
    double triangle() const noexcept { return lfo_ < 0.25 ? 4.0 * lfo_ : (lfo_ < 0.75 ? 2.0 - 4.0 * lfo_ : 4.0 * lfo_ - 4.0); }

    void begin() noexcept
    {
        const double fs = sampleRate(), margin = Line::kNearest + 3.0;
        // Freezing waits until every grain that sounds keeps clear of the place where the pen stops.
        if (hold_ == Hold::wanted && ++safe_ > 1) hold_ = Hold::closing;
        const bool keep = hold_ != Hold::open;

        grain_[1] = grain_[0];
        Grain g;
        g.alive = true;
        double semis = shift_, d = pitched() ? 0.0 : delay_;
        const double a = chance(), b = chance(), c = chance(); // always three, so that turning a knob does not deal anew
        bool back = false;
        switch (mode_)
        {
            case delayDensity: case pitchDensity: g.alive = a < 0.08 + 0.92 * amount_ || amount_ >= 0.999; break;
            case delayLfo:     d *= 0.5 + 0.5 * triangle(); break;
            case delayRandom:  d *= 1.0 - amount_ * a; break;
            case delayPitch: case pitchDetune: semis += 12.0 * amount_ * amount_ * (2.0 * a - 1.0); break;
            case delayReverse: back = b < amount_ || amount_ >= 0.999; break;
            case pitchLfo:     semis *= triangle(); break;
            default: break;
        }
        const double pace = semis == 0.0 ? 1.0 : std::exp2 (std::clamp (semis, -12.0, 12.0) / 12.0);
        g.speed = back ? -pace : pace;
        const double pan = spread_ * (2.0 * c - 1.0);
        g.left = 1.0 - std::max (0.0, pan); g.right = 1.0 - std::max (0.0, -pan);

        const double length = 2.0 * half_;
        // The middle of the grain lies at the wanted delay; it must not run into the pen.
        double ahead = 0.5 * (g.speed - 1.0) * length;          // how much further back it starts
        double start = d + ahead;
        double least = margin + std::max (0.0, 2.0 * ahead);
        if (keep)
        {
            least = margin + 0.006 * fs + std::max (0.0, g.speed) * length;
            // Held: the last stretch of memory runs past again and again.
            const double far = std::max (d, pitched() ? std::max (delay_, least + length) : least + length);
            const double span = std::max (1.0, far - least);
            if (hold_ == Hold::held) start = mode_ == delayRandom || mode_ == delayLfo ? least + std::fmod (std::max (0.0, d - least) + span - std::fmod (age_, span), span)
                                                                                       : far - std::fmod (age_, span);
            else start = std::max (start, least);
        }
        start = std::min (std::max (start, least), ch_[0].ring.longest() - length - reach_ - 2.0);
        if (pace == 1.0) start = std::round (start);

        Grain& old = grain_[1];
        g.place = (double) pen_ - start;
        if (pen_ == 0) old = g;                                 // the very first note keeps its attack
        const bool joined = old.alive && old.speed == g.speed && std::abs (old.place - g.place) < 0.5;
        bool fits = false;
        if ((pace != 1.0 || hold_ == Hold::held) && ! back && old.alive && old.speed > 0.0 && g.alive && ! joined)
        {
            if (hold_ != Hold::held) g.place = std::min ((double) pen_ - least, g.place + 0.5 * reach_);
            g.place -= fit (old.place, g.place);
            fits = true;
        }
        blend_ = joined || fits || ! old.alive || ! g.alive ? 1.0 : even_;
        grain_[0] = g;
        // A grain that already sounds never lasts longer than was planned when it began.
        slope_ = 1.0 / std::min (half_, planned_);
        planned_ = half_;
        at_ = 0.0;
    }

    float mono (double place) const noexcept
    {
        const int d = (int) ((double) (pen_ - 1) - place);
        if (d < 0 || d >= (int) ch_[0].ring.longest()) return 0.0f;
        return (float) (ch_[0].ring.at (d) + ch_[1].ring.at (d));
    }
    // How far back from `fresh` the memory looks most like it does at `old`. Without this, grains
    // would meet in any phase and a shifted note would land on the nearest multiple of the grain rate.
    double fit (double old, double fresh) noexcept
    {
        std::array<float, kPoints> want;
        const double o = std::floor (old), f = std::floor (fresh);
        for (int k = 0; k < kPoints; ++k) want[(size_t) k] = mono (o - k * stride_);
        const int size = reach_ + (kPoints - 1) * stride_ + 1;
        for (int k = 0; k < size; ++k) near_[(size_t) k] = mono (f - k);
        const auto score = [&] (int off) noexcept
        {
            float sum = 0.0f, power = 1.0e-9f;
            const float* x = near_.data() + off;
            for (int k = 0; k < kPoints; ++k) { const float v = x[k * stride_]; sum += v * want[(size_t) k]; power += v * v; }
            return sum <= 0.0f ? 0.0f : sum * sum / power * (1.0f - 0.03f * (float) off / (float) reach_);
        };
        int best = 0; float top = 0.0f;
        for (int off = 0; off <= reach_; off += step_) { const float s = score (off); if (s > top) { top = s; best = off; } }
        const int middle = best;
        for (int off = std::max (0, middle - step_ + 1); off < std::min (reach_, middle + step_); ++off) { const float s = score (off); if (s > top) { top = s; best = off; } }
        return best + (old - o) - (fresh - f); // the fraction of the old place goes on
    }

    double read (const Channel& c, const Grain& g) const noexcept
    {
        if (! g.alive) return 0.0;
        const Line& l = std::abs (g.speed) > 1.0 ? c.dull : c.ring;
        const double d = (double) (pen_ - 1) - g.place;
        if (d < 0.0 || d >= l.longest()) return 0.0;
        return std::abs (g.speed) == 1.0 ? l.at ((int) std::lround (d)) : l.read (d);
    }

    void listen (double x) noexcept
    {
        env_ = std::max (std::abs (x), env_ * fall_);
        // A loud note is recorded until it fills Time and one grain, then held until it has fallen by 6 dB.
        if (env_ >= autoStart_) loud_ = true; else if (env_ < 0.5 * autoStart_) loud_ = false;
        loudFor_ = loud_ ? std::min (loudFor_ + 1, 1 << 30) : 0;
        const bool want = ask_ || (loud_ && loudFor_ > (int) std::max (2.0 * half_, delay_));
        if (want && hold_ == Hold::open) { hold_ = Hold::wanted; safe_ = 0; }
        else if (! want && hold_ != Hold::open) hold_ = Hold::open;
        if (hold_ == Hold::closing || hold_ == Hold::held)
        {
            gate_ = std::max (0.0, gate_ - closeStep_);
            if (gate_ == 0.0 && hold_ == Hold::closing) { hold_ = Hold::held; age_ = 0.0; }
        }
        else gate_ = std::min (1.0, gate_ + closeStep_);
    }

    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            listen (std::max (std::abs (l[i]), std::abs (r[i])));
            if (at_ >= 1.0) begin();
            at_ += slope_;
            lfo_ += lfoStep_; if (lfo_ >= 1.0) lfo_ -= 1.0;

            const double turn = std::min (1.0, at_), sine = std::sin (0.5 * kPi * turn);
            double in = sine * sine, out = 1.0 - in;            // add up to one: grains that agree are heard as one
            if (blend_ < 1.0) { in = dsp::lerp (sine, in, blend_); out = dsp::lerp (std::sqrt (std::max (0.0, 1.0 - sine * sine)), out, blend_); }

            const double fb = fb_.next(), away = away_.next();
            const bool writes = hold_ != Hold::held;
            balance_.next();
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                const double a = in * read (q, grain_[0]), b = out * read (q, grain_[1]);
                const double y = q.high.process (q.low.process (a + b));
                q.loop.write (y);
                double back = y;
                if (away > 0.0) back = dsp::lerp (y, q.tap.read (q.loop), away);
                if (writes)
                {
                    const double fresh = gate_ * (x + loopLimit (fb * back));
                    q.ring.write (fresh); q.dull.write (q.edge.process (fresh));
                }
                double heard = y;
                if (spread_ > 0.0 || grain_[0].left != 1.0 || grain_[0].right != 1.0 || grain_[1].left != 1.0 || grain_[1].right != 1.0) heard *= in * (c == 0 ? grain_[0].left : grain_[0].right) + (1.0 - in) * (c == 0 ? grain_[1].left : grain_[1].right);
                x = (float) (balance_.dry.value() * x + balance_.wet.value() * heard);
            }
            for (auto& g : grain_) g.place += g.speed;
            if (writes) ++pen_; else age_ += 1.0;
        }
    }

    std::array<Channel, 2> ch_;
    std::array<Grain, 2> grain_ {};  // the one that comes, and the one that goes
    std::vector<float> near_;
    Glide fb_, away_;
    Balance balance_;
    dsp::Noise noise_;
    int64_t pen_ = 0;
    int mode_ = 0, stride_ = 8, step_ = 4, reach_ = 1200, safe_ = 0, loudFor_ = 0;
    double amount_ = 0.5, half_ = 2000.0, delay_ = 20000.0, shift_ = 0.0, spread_ = 0.0, even_ = 0.0;
    double lfo_ = 0.0, lfoStep_ = 0.0, at_ = 1.0, slope_ = 0.001, blend_ = 1.0, planned_ = 1.0e9;
    double env_ = 0.0, fall_ = 0.999, autoStart_ = 1.0e9, gate_ = 1.0, closeStep_ = 0.004, age_ = 0.0;
    Hold hold_ = Hold::open;
    bool ask_ = false, loud_ = false;
};
} // namespace

void addGrainDrift (Registry& r)
{
    EffectInfo i;
    i.id = "delay.graindrift"; i.name = "Grain Drift";
    i.reference = "Red Panda Particle";
    i.note = "Built from published controls, modes and descriptions: five delay modes and three pitch modes, grain size, a pitch range of one octave each way, and freezing. "
             "The algorithm of the original is not public; the structure, the laws of chance and the grain sizes here are our own. "
             "The one Delay/Pitch knob is two knobs here: Pitch also works in the delay modes, and in the pitch modes Time sets the distance of the repeats. "
             "Freeze has its own switch and Auto Freeze its own knob instead of the upper half of the grain control.";
    i.params = {
        timeParam ("time", "Time", 20.0, 2500.0, 380.0), { "pitch", "Pitch", Unit::semitones, -12.0f, 12.0f, 0.0f, 1.0f, {} },
        timeParam ("grain", "Grain", 10.0, 500.0, 70.0), percentParam ("param", "Param", 60.0), feedbackParam (50.0), mixParam (48.0),
        choiceParam ("mode", "Mode", { "Delay Density", "Delay LFO", "Delay Pitch", "Delay Random", "Delay Reverse", "Pitch Detune", "Pitch Density", "Pitch LFO" }, 3),
        switchParam ("freeze", "Freeze", false), percentParam ("autofreeze", "Auto Freeze", 0.0), percentParam ("spread", "Spread", 70.0),
        noteParam(), noteParam ("grainnote", "Grain Note"), noteParam ("lfonote", "LFO Note"),
        hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35), highCutParam(), levelParam(),
    };
    addBlock<GrainDrift> (r, i);
}
} // namespace mr::delay
