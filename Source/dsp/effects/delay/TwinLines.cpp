// Two complete delays behind each other, next to each other or one per ear. Each has
// one of four voices, and each voice has its own way of following the time control.
#include "Stage.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
// A clock or a motor counts the passes; a sound comes out when it is one pass old.
// This finds how many samples ago that was.
class Journey
{
public:
    void prepare (double samples) { size_t n = 64; while ((double) n < samples + 8.0) n <<= 1; place_.assign (n, 0.0); mask_ = n - 1; clear(); }
    void clear() noexcept { place_[0] = x_ = 0.0; pen_ = at_ = 0; }
    void advance (double step) noexcept { x_ += step; ++pen_; place_[(size_t) pen_ & mask_] = x_; }
    double delay (double distance) noexcept
    {
        const double c = x_ - distance;
        const int64_t oldest = std::max<int64_t> (0, pen_ - (int64_t) mask_ + 1);
        const auto place = [this] (int64_t i) { return place_[(size_t) i & mask_]; };
        if (pen_ <= oldest || c < place (oldest)) return (double) mask_; // nothing has come this far: the line is silent there
        int64_t i = std::clamp (at_, oldest, pen_ - 1);
        while (i < pen_ - 1 && place (i + 1) <= c) ++i;
        while (i > oldest && place (i) > c) --i;
        at_ = i;
        const double a = place (i), b = place (i + 1);
        return (double) (pen_ - i) - (b > a ? std::min (1.0, (c - a) / (b - a)) : 0.0);
    }

private:
    std::vector<double> place_ = std::vector<double> (64, 0.0);
    size_t mask_ = 63;
    int64_t pen_ = 0, at_ = 0;
    double x_ = 0.0;
};

class TwinLines : public EchoBlock
{
public:
    enum Param { time, feedback, time2, feedback2, mix, mode, level1, level2, type1, type2, highcut, highcut2, modrate, moddepth, ducksens, duckpre, duckpost, note1, note2, lowcut, spread };
    enum Routing { series, parallel, ears };
    enum Type { clean, pan, analog, tape };
    static constexpr double kLongest = 2.0, kDepth = 0.004; // seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        const double a = loopTail (seconds (0), share (feedback)), b = loopTail (seconds (1), share (feedback2));
        return choice (mode) == series ? std::min (kLongestTail, a + b) : std::max (a, b);
    }

private:
    struct Side
    {
        Line line;
        Intake intake;
        FadeTap tap;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
        DarkVoice dark { 3500.0 };
        dsp::OnePole loss;      // of the tape, 6 kHz
        Pen pen;
        void clear() noexcept { line.clear(); intake.clear(); low.clear(); high.clear(); dark.clear(); loss.reset(); pen.clear(); }
    };
    struct Delay
    {
        explicit Delay (uint32_t seed) noexcept : wow (seed) {}
        std::array<Side, 2> side;
        FadeTap half;           // the tap of the Pan voice
        Journey way;
        TimeGlide seconds;
        Glide fb, level;
        Motor motor;
        Unsteady wow;
        Dip type;
    };
    double seconds (int k) const noexcept { return 0.001 * (k == 0 ? timeMs (time, note1) : timeMs (time2, note2)); }

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& d : delay_)
        {
            for (auto& s : d.side)
            {
                s.line.prepare ((kLongest * 1.05 + kDepth) * fs);
                s.intake.prepare (fs); s.tap.prepare (fs); s.low.prepare (fs); s.high.prepare (fs); s.dark.prepare (fs);
                s.loss.set (fs, 6000.0);
            }
            d.half.prepare (fs); d.way.prepare ((kLongest * 1.05 + kDepth) * fs);
            d.seconds.prepare (fs, 40.0, 1.0); d.fb.prepare (fs, 10.0); d.level.prepare (fs, 10.0);
            d.motor.prepare (fs); d.motor.times (0.8, 0.8);
            d.wow.prepare (fs, 0.6, { { 0.9, 1.0 }, { 6.3, 0.35 }, { 11.7, 0.15 } });
            d.type.prepare (fs);
        }
        turn_.prepare (fs, 15.0); route_.prepare (fs); balance_.prepare (fs); sweep_.prepare (fs); duck_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& d : delay_) { for (auto& s : d.side) s.clear(); d.way.clear(); d.wow.clear(); }
        sweep_.clear(); duck_.reset();
    }
    // What a voice is late by itself, one sample for reading before writing included.
    double lag (int type) const noexcept
    {
        if (type == analog) return 1.0 + delay_[0].side[0].dark.lag();
        if (type == tape)   return 1.0 + Pen::kLag + sampleRate() / (2.0 * kPi * 6000.0);
        return 1.0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), least = Line::kNearest;
        const double swing = share (moddepth) * kDepth * fs;
        double room = 1.0e9;
        for (int k = 0; k < 2; ++k)
        {
            Delay& d = delay_[(size_t) k];
            const double t = seconds (k), samples = t * fs;
            const int type = choice (k == 0 ? type1 : type2);
            d.type.to (type, now);
            d.seconds.to (t, now);
            d.motor.to (1.0 / t, now);
            d.wow.set (0.0015, now);
            d.fb.to (share (k == 0 ? feedback : feedback2), now);
            d.level.to (share (k == 0 ? level1 : level2), now);
            d.half.to (std::max (0.5 * samples - 1.0, least), now);
            // While a machine runs up or down, the shorter of both times counts.
            const double shortest = type >= analog ? std::min ({ samples, d.seconds.value() * fs, fs / d.motor.speed() }) - lag (type) : (type == pan ? 0.5 : 1.0) * samples - 1.0;
            room = std::min (room, shortest);
            for (auto& s : d.side)
            {
                s.tap.to (std::max (samples - 1.0, least), now);
                s.low.set (value (lowcut), ! atMin (lowcut), now);
                s.high.set (value (k == 0 ? highcut : highcut2), ! atMax (k == 0 ? highcut : highcut2), now);
                s.intake.nearest (shortest - std::min (swing, 0.95 * std::max (0.0, shortest - least)), now);
            }
        }
        route_.to (choice (mode), now);
        turn_.to (0.5 * share (spread), now);
        balance_.set (share (mix), 0.0, now);
        sweep_.set (value (modrate), std::min (swing, 0.95 * std::max (0.0, room - least)), now);
        duck_.set (share (ducksens), share (duckpre), share (duckpost), now);
    }
    static double voice (Side& s, int type, double x) noexcept
    {
        if (type == analog) return s.dark.process (x);
        if (type == tape)   return s.pen.process (s.loss.low (x));
        return x;
    }
    // One sample of one delay. `both`: the second channel is needed. `more` has already passed the ducking.
    void step (Delay& d, const double (&in)[2], const double (&more)[2], double pre, const double (&swing)[2], bool both, double (&out)[2]) noexcept
    {
        const double fs = sampleRate(), gain = d.type.next(), fb = d.fb.next();
        const int type = d.type.value();
        const double glide = 1.0 / d.seconds.next(), speed = d.motor.next();
        const double pass = (type == tape ? speed * (1.0 + d.wow.next (1.0)) : glide) / fs;
        const double far = type >= analog ? d.way.delay (1.0 - lag (type) * pass) : 0.0;
        for (size_t c = 0; c < 2; ++c)
        {
            Side& s = d.side[c];
            if (c == 1 && ! both) { out[1] = out[0]; break; }
            double w = type >= analog ? s.line.read (far + swing[c]) : (type == pan && c == 1 ? d.half : s.tap).read (s.line, swing[c]);
            out[c] = gain * s.high.process (s.low.process (voice (s, type, w)));
        }
        // A dip while the voice changes, on the way in as well: a step in the line would be heard later.
        const double x[2] { gain * in[0], gain * in[1] }, y[2] { gain * more[0], gain * more[1] };
        // Pan: both lines hold the same sound, only the places where they are read differ.
        // An ear that needs no second channel keeps a copy, in case it is needed later.
        const bool same = type == pan || ! both;
        d.side[0].intake.write (d.side[0].line, x[0], pre, y[0] + loopLimit (fb * out[0]));
        d.side[1].intake.write (d.side[1].line, same ? x[0] : x[1], pre, (same ? y[0] : y[1]) + loopLimit (fb * (same ? out[0] : out[1])));
        d.way.advance (pass);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double turn = turn_.next(), change = route_.next();
            const int m = route_.value();
            balance_.next(); sweep_.next();
            duck_.step (l[i], r[i]);
            const double pre = duck_.pre(), wet = change * balance_.wet.value() * duck_.post();
            const double swing[2] { sweep_.sine(), sweep_.sine (turn) }, turned[2] { swing[1], swing[0] };
            // `change` dips while the routing changes: what is heard and what goes into the lines.
            const double x[2] { change * l[i], change * r[i] }, middle = 0.5 * (x[0] + x[1]), centre[2] { middle, middle }, none[2] { 0.0, 0.0 };
            const double g0 = delay_[0].level.next(), g1 = delay_[1].level.next();
            const bool pan0 = delay_[0].type.value() == pan, pan1 = delay_[1].type.value() == pan;
            double a[2], b[2], y[2];
            if (m == ears)
            {
                const double left[2] { x[0], x[0] }, right[2] { x[1], x[1] };
                step (delay_[0], left, none, pre, swing, pan0, a);
                step (delay_[1], right, none, pre, turned, pan1, b);
                y[0] = g0 * a[0] + (pan1 ? g1 * b[1] : 0.0);
                y[1] = g1 * b[0] + (pan0 ? g0 * a[1] : 0.0);
            }
            else
            {
                step (delay_[0], pan0 ? centre : x, none, pre, swing, true, a);
                for (size_t c = 0; c < 2; ++c) a[c] *= g0;
                const double both = 0.5 * change * (a[0] + a[1]), joined[2] { both, both }, on[2] { change * a[0], change * a[1] };
                step (delay_[1], pan1 ? centre : x, m == parallel ? none : (pan1 ? joined : on), pre, swing, true, b);
                for (size_t c = 0; c < 2; ++c) y[c] = a[c] + g1 * b[c];
            }
            l[i] = (float) (balance_.dry.value() * l[i] + wet * y[0]);
            r[i] = (float) (balance_.dry.value() * r[i] + wet * y[1]);
        }
    }

    std::array<Delay, 2> delay_ { Delay (0x9E3779B9u), Delay (0x7F4A7C15u) };
    Glide turn_;
    Dip route_;
    Balance balance_;
    Sweep sweep_;
    SoftDucker duck_;
};
} // namespace

void addTwinLines (Registry& r)
{
    EffectInfo i;
    i.id = "delay.twin"; i.name = "Twin Lines";
    i.reference = "BOSS GX / GT Dual delay; Line 6 HX Dual Delay";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Clean and Pan cross-fade when the time moves, Analog bends like a clocked chain, Tape like a motor that needs 0.8 s. Analog is a low-pass at 3.5 kHz with a soft curve; Tape has wow, the curve of the medium and one pole at 6 kHz.";
    const std::vector<std::string> voices { "Clean", "Pan", "Analog", "Tape" };
    i.params = {
        timeParam ("time", "Time 1", 1.0, 2000.0, 300.0), percentParam ("feedback", "Feedback 1", 40.0), timeParam ("time2", "Time 2", 1.0, 2000.0, 630.0), percentParam ("feedback2", "Feedback 2", 40.0),
        mixParam (40.0), choiceParam ("mode", "Routing", { "Series", "Parallel", "L / R" }, 2), percentParam ("level1", "Level 1", 100.0, 0.0, 120.0), percentParam ("level2", "Level 2", 100.0, 0.0, 120.0),
        choiceParam ("type1", "Voice 1", voices, 2), choiceParam ("type2", "Voice 2", voices, 3), highCutParam(), hertzParam ("highcut2", "High Cut 2", 500.0, 20000.0, 20000.0, 0.35),
        modRateParam(), modDepthParam (0.0), duckSensParam(), duckPreParam(), duckPostParam(), noteParam ("note_time", "Time 1 Note"), noteParam ("note_time2", "Time 2 Note"),
        hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35), percentParam ("spread", "Modulation Spread", 0.0),
    };
    addBlock<TwinLines> (r, i);
}
} // namespace mr::delay
