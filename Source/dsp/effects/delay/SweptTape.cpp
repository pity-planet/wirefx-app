// Echo with a filter in its loop that travels up and down in octaves. The filter is what
// colors it: its two integrators give way when they are driven, so a resonance that meets a
// loud repeat gets thicker instead of higher, and the loop can never run off.
#include "Stage.h"
#include "TapeVoice.h"

namespace mr::delay
{
namespace
{
// State-variable filter whose integrators saturate.
class ThickFilter
{
public:
    struct Out { double low, band, high; };
    void clear() noexcept { a_ = b_ = 0.0; }
    void set (double fs, double hz, double q) noexcept { g_ = std::tan (kPi * std::min (hz, 0.45 * fs) / fs); k_ = 1.0 / q; d_ = 1.0 / (1.0 + g_ * (g_ + k_)); }
    Out process (double x) noexcept
    {
        const double high = (x - (g_ + k_) * a_ - b_) * d_, band = g_ * high + a_, low = g_ * band + b_;
        a_ = give (g_ * high + band); b_ = give (g_ * band + low);
        return { low, band, high };
    }

private:
    static double give (double v) noexcept { return v / std::sqrt (1.0 + 0.30 * v * v); } // 0.13 dB at -20 dBFS peaks, never above 1.83
    double g_ = 0.1, k_ = 1.0, d_ = 1.0, a_ = 0.0, b_ = 0.0;
};

class SweptTape : public EchoBlock
{
public:
    enum Param { time, feedback, mix, sweeprate, sweepdepth, start, reso, filter, shape, duty, lowcut, highcut, drythru, note, colour, wow, scale, level, spread, headroom };
    enum Filter { band, lowPass, highPass };
    enum Shape { sine, triangle, square, rampUp, rampDown };
    static constexpr int kTune = 8;                 // samples between two settings of the filter
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    struct Channel
    {
        Track tape;
        Carriage head;
        ThickFilter swept;
        dsp::OnePole gap, thin;
        dsp::Oversampler pen, front;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
        double place = 0.0;                         // of the filter, 0..1 of its range
        void clear() noexcept { tape.clear(); swept.clear(); gap.reset(); thin.reset(); pen.reset(); front.reset(); low.clear(); high.clear(); place = 0.0; }
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : ch_)
        {
            c.tape.prepare (2.6 * fs); c.head.prepare (fs, 20.0, 0.8, 0.9); c.low.prepare (fs); c.high.prepare (fs);
            c.gap.set (fs, 6200.0); c.thin.set (fs, 75.0); c.pen.setFactor (2); c.front.setFactor (2);
        }
        wow_.prepare (fs, 0.8, { { 1.1, 0.35 }, { 8.6, 0.3 }, { 27.0, 0.15 } });
        for (auto* g : { &fb_, &plain_, &filtered_, &lows_, &bands_, &highs_, &flat_, &tint_, &push_ }) g->prepare (fs, 15.0);
        for (auto* g : { &start_, &octaves_, &q_ }) g->prepare (fs / kTune, 20.0);
        ease_ = 1.0 - std::exp (-kTune / (0.0015 * fs));
        balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_) c.clear();
        wow_.clear(); gate_.reset(); phase_ = 0.0; count_ = 0;
    }
    // Where in its range the filter stands at a moment of the turn. The duty cycle is the
    // share of the turn that rises; on a ramp it is the moment half of the way is done.
    double travel (double turn) const noexcept
    {
        const double p = turn - std::floor (turn), d = share (duty);
        const double half = p < d ? 0.5 * p / d : 0.5 + 0.5 * (p - d) / (1.0 - d); // 0 to 0.5 rises, the rest falls
        switch (choice (shape))
        {
            case triangle: return half < 0.5 ? 2.0 * half : 2.0 - 2.0 * half;
            case square:   return half < 0.5 ? 1.0 : 0.0;
            case rampUp:   return half;
            case rampDown: return 1.0 - half;
            default:       return 0.5 - 0.5 * std::cos (2.0 * kPi * half);
        }
    }
    void aim (bool now) noexcept
    {
        const double other = 0.5 * share (spread);
        for (int c = 0; c < 2; ++c)
        {
            auto& q = ch_[(size_t) c];
            q.place += (now ? 1.0 : ease_) * (travel (phase_ + (c == 0 ? 0.0 : other)) - q.place); // rounds the jumps of square and ramps
            q.swept.set (sampleRate(), std::min (std::exp2 (start_.value() + octaves_.value() * q.place), 18000.0), q_.value());
        }
    }
    void update (bool now) noexcept override
    {
        const double seconds = 0.001 * timeMs (time, note);
        ch_[0].head.to (seconds, now); ch_[1].head.to (std::max (0.020, seconds * share (scale)), now);
        for (auto& c : ch_) { c.low.set (value (lowcut), ! atMin (lowcut), now); c.high.set (value (highcut), ! atMax (highcut), now); }
        wow_.set (Unsteady::dial (share (wow)), now);
        start_.to (std::log2 (value (start)), now); octaves_.to (4.0 * share (sweepdepth), now);

        // The first tenth of Sweep Depth brings the filter in; at 0 the repeats are plain tape.
        const int kind = choice (filter);
        const double in = std::min (1.0, 10.0 * share (sweepdepth)), res = share (reso);
        const double q = kind == band ? 0.7 * std::pow (17.0, res) : kButterworth * std::pow (7.0, res);
        q_.to (q, now);
        // Band-pass: one at its peak, with the plain repeat beside it. The other two stand half
        // of their peak in dB below one, so the peak is half of itself above.
        const double top = kind == band || q <= kButterworth * 1.001 ? 1.0 : q / std::sqrt (1.0 - 0.25 / (q * q)), take = in * (kind == band ? 0.65 : 1.0);
        plain_.to (1.0 - take, now); filtered_.to (take, now);
        bands_.to (kind == band ? 1.0 / q : 0.0, now);
        lows_.to (kind == lowPass ? 1.0 / std::sqrt (top) : 0.0, now); highs_.to (kind == highPass ? 1.0 / std::sqrt (top) : 0.0, now);
        fb_.to (share (feedback) / std::max (1.0, std::sqrt (top)), now);
        flat_.to (on (drythru) ? 1.0 : 0.0, now); tint_.to (share (colour), now);
        push_.to (dsp::dbToGain (8.0 - value (headroom)), now);
        balance_.set (share (mix), value (level), now);
        if (now) aim (true);
    }
    // Even and odd harmonics together, slope one at rest.
    static double bend (double v) noexcept { const double a = v + 0.22; return (a / std::sqrt (1.0 + a * a) - 0.21486) * 1.0735; }

    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), turn = value (sweeprate) / fs;
        const bool apart = share (scale) < 0.9999 || (share (spread) > 0.0 && share (sweepdepth) > 0.0);
        if (gate_.step (l, r, n, apart, tailSeconds() * fs))
        {
            const Carriage own = ch_[1].head;       // its place may differ by Time Scale
            ch_[1] = ch_[0]; ch_[1].head = own;
        }
        const bool two = gate_.stereo();
        for (int i = 0; i < n; ++i)
        {
            phase_ += turn; phase_ -= std::floor (phase_);
            if (--count_ <= 0) { count_ = kTune; start_.next(); octaves_.next(); q_.next(); aim (false); }
            balance_.next();
            const double fb = fb_.next(), plain = plain_.next(), filtered = filtered_.next(), a = lows_.next(), b = bands_.next(), h = highs_.next(), flat = flat_.next(), tint = tint_.next(), push = push_.next();
            const double step = (1.0 + wow_.next (1.0)) / fs;
            const double ahead[2] { ch_[0].head.next(), ch_[1].head.next() };
            for (int k = 0; k < (two ? 2 : 1); ++k)
            {
                auto& q = ch_[(size_t) k];
                float& x = k == 0 ? l[i] : r[i];
                q.tape.advance (step, ahead[k]);
                double w = q.tape.play (0, -step * (Pen::kLag + 1.0));
                const double dull = q.gap.low (w);
                w += tint * (dull - w); w -= tint * q.thin.low (w);
                if (filtered > 0.0)
                {
                    const auto o = q.swept.process (w);
                    w = plain * w + filtered * (a * o.low + b * o.band + h * o.high);
                }
                w = loopLimit (q.high.process (q.low.process (w)));
                const double in = x + loopLimit (fb * w), v = q.pen.process (push * in, [tint] (double s) { return s + tint * (bend (s) - s); }) / push;
                q.tape.record (std::clamp (v, -4.0, 4.0));
                double dry = x;
                if (flat < 1.0) dry = lerp (q.front.process (push * x, [] (double s) { return bend (s); }) / push, dry, flat);
                x = (float) (balance_.dry.value() * dry + balance_.wet.value() * w);
            }
            if (! two) r[i] = l[i];
        }
    }
    static double lerp (double a, double b, double t) noexcept { return dsp::lerp (a, b, t); }

    std::array<Channel, 2> ch_;
    Unsteady wow_ { 0x41C64E6Du };
    Glide fb_, plain_, filtered_, lows_, bands_, highs_, flat_, tint_, push_, start_, octaves_, q_;
    Balance balance_;
    StereoGate gate_;
    double phase_ = 0.0, ease_ = 1.0;
    int count_ = 0;
};
} // namespace

void addSweptTape (Registry& r)
{
    EffectInfo i;
    i.id = "delay.sweep"; i.name = "Swept Tape";
    i.reference = "Line 6 Sweep Echo";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The filter itself saturates and gives the repeats their color. Sweep Depth 0 leaves plain tape repeats, 100 % is four octaves up from the start.";
    i.params = {
        timeParam ("time", "Time", 20.0, 2500.0, 470.0), feedbackParam (58.0), mixParam (58.0), hertzParam ("sweeprate", "Sweep Speed", 0.05, 8.0, 0.35, 0.35, true),
        percentParam ("sweepdepth", "Sweep Depth", 60.0), hertzParam ("start", "Start Frequency", 80.0, 2000.0, 250.0, 0.5), percentParam ("reso", "Resonance", 35.0),
        choiceParam ("filter", "Filter", { "Band-Pass", "Low-Pass", "High-Pass" }, 0), choiceParam ("shape", "Shape", { "Sine", "Triangle", "Square", "Ramp Up", "Ramp Down" }, 0),
        percentParam ("duty", "Duty Cycle", 50.0, 5.0, 95.0), hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35), highCutParam(), switchParam ("drythru", "Flat Dry Path", true),
        noteParam(), percentParam ("colour", "Tape Colour", 70.0), percentParam ("wow", "Wow and Flutter", 35.0), scaleParam(), decibelParam ("level", "Level", -24.0, 12.0, 3.0),
        percentParam ("spread", "Sweep Spread", 60.0), decibelParam ("headroom", "Headroom", -18.0, 18.0, 0.0),
    };
    addBlock<SweptTape> (r, i);
}
} // namespace mr::delay
