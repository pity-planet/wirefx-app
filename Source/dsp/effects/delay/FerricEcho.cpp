// Tape machine with three ways of making time: a motor that runs faster or slower past one
// fixed head, the same motor past several heads, and a head that slides along a steady tape.
// The tape is one mono track. Width comes from the heads: they stand at different places,
// or, where there is only one, from a second gap that is never quite straight.
#include "Stage.h"
#include "TapeVoice.h"

namespace mr::delay
{
namespace
{
// Two springs. A chain of all-passes in each lets low tones arrive before high ones, so
// every pass along the wire is a chirp and not a click.
class SpringPair
{
public:
    void prepare (double fs)
    {
        constexpr double ms[2] { 34.3, 41.9 };
        for (size_t k = 0; k < 2; ++k)
        {
            auto& w = wire_[k];
            w.line.prepare (0.001 * ms[k] * fs + 64.0); w.home = 0.001 * ms[k] * fs;
            w.dark.set (fs, 3600.0); w.thin.set (fs, 170.0);
        }
        turn_ = 1.0 / fs; clear();
    }
    void clear() noexcept { for (auto& w : wire_) { w.line.clear(); w.dark.reset(); w.thin.reset(); w.state.fill (0.0); } phase_ = 0.0; }
    void process (double x, double& l, double& r) noexcept
    {
        phase_ += 0.83 * turn_; if (phase_ >= 1.0) phase_ -= 1.0;
        const double sway = 6.0 * (phase_ < 0.5 ? 4.0 * phase_ - 1.0 : 3.0 - 4.0 * phase_);
        const double a = pass (wire_[0], x, sway), b = pass (wire_[1], -x, -sway);
        l = a + 0.35 * b; r = b + 0.35 * a;
    }

private:
    static constexpr size_t kLinks = 16;
    struct Wire { Line line; dsp::OnePole dark, thin; std::array<double, kLinks> state {}; double home = 100.0; };
    static double pass (Wire& w, double x, double sway) noexcept
    {
        double v = w.dark.low (x - 0.68 * w.line.read (w.home + sway));
        for (double& s : w.state) { const double y = s - 0.62 * v; s = v + 0.62 * y; v = y; }
        w.line.write (v);
        return w.thin.high (v);
    }
    std::array<Wire, 2> wire_;
    double phase_ = 0.0, turn_ = 0.0;
};

class FerricEcho : public EchoBlock
{
public:
    enum Param { time, feedback, mix, age, wow, machine, pattern, crinkle, bias, contour, spring, note, width, level };
    enum Machine { fixedHead, manyHeads, slidingHead };
    static constexpr double kLongest = 1.6; // seconds
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        return std::min (kLongestTail, 2.0 + loopTail (0.001 * timeMs (time, note), turnsOver() ? 1.0 : 1.12 * share (feedback)));
    }

private:
    // One playback gap: where it stands (1 is Time), how loud it is, where it is heard, and
    // how much of it goes round again.
    struct Gap { double place = 1.0, gain = 0.0, side = 0.0, again = 0.0; };
    struct Way
    {
        dsp::Svf top, bump; dsp::OnePole bass; dsp::Biquad fall;
        void clear() noexcept { top.reset(); bump.reset(); bass.reset(); fall.reset(); }
        double process (double x) noexcept { x = top.process (fall.process (x)).low; return bass.high (x + 0.36 * bump.process (x).band); }
    };

    bool turnsOver() const noexcept { return choice (machine) == slidingHead && choice (pattern) == 2; } // nothing is erased

    void setup() override
    {
        const double fs = sampleRate();
        track_.prepare ((kLongest * 1.3 + 0.05) * fs); motor_.prepare (fs); motor_.times (0.16, 0.24); slide_.prepare (fs, 60.0, 0.8, 0.8);
        flutter_.prepare (fs, 0.9, { { 0.9, 0.5 }, { 6.3, 0.35 }, { 13.7, 0.2 } });
        skew_.prepare (fs, 1.0, { { 0.37, 0.6 }, { 2.9, 0.25 } }); skew_.set (1.0, true);
        contact_.prepare (fs); springs_.prepare (fs); pen_.setFactor (2); dip_.prepare (fs);
        lift_.highShelf (fs, 2600.0, kButterworth, kLift);
        for (auto& w : way_) w.fall.highShelf (fs, 2600.0, kButterworth, -kLift);
        for (auto* g : { &fb_, &drive_, &lean_, &under_, &out_, &spring_, &apart_ }) g->prepare (fs, 20.0);
        top_.prepare (fs / kFilterStep, 40.0); balance_.prepare (fs);
    }
    void clear() noexcept override
    {
        track_.clear(); flutter_.clear(); skew_.clear(); contact_.clear(); springs_.clear(); pen_.reset(); lift_.reset();
        for (auto& w : way_) w.clear();
        count_ = 0;
    }
    void arrange() noexcept // the heads of the machine that is in use
    {
        gap_.fill ({});
        const int p = kind_ % 3;
        if (kind_ / 3 != manyHeads) { gap_[0] = { 1.0, 0.72, -1.0, 1.4 }; gap_[1] = { 1.0, 0.72, 1.0, 0.0 }; }
        else if (p == 0)            { gap_[0] = { 0.75, 0.95, -0.9, 0.25 }; gap_[1] = { 1.0, 0.95, 0.9, 0.75 }; }
        else if (p == 1)            { gap_[0] = { 0.5, 0.95, 0.9, 0.3 }; gap_[1] = { 1.0, 0.95, -0.9, 0.7 }; }
        else                        { gap_[0] = { 1.0 / 3.0, 0.85, -0.9, 0.2 }; gap_[1] = { 2.0 / 3.0, 0.85, 0.9, 0.2 }; gap_[2] = { 1.0, 0.9, 0.0, 0.6 }; }
        for (auto& g : gap_) if (kind_ / 3 != manyHeads) g.again = std::min (g.again, 1.0);
    }
    // Speed of the tape against 19 cm/s. A fixed head that stands near needs a slow tape for
    // the same time, and a slow tape is dull and unsteady.
    double pace (double seconds) const noexcept
    {
        constexpr double place[3] { 1.0, 0.62, 0.36 };
        const int p = choice (pattern);
        if (choice (machine) == slidingHead) return p == 1 ? 0.5 : 1.0;
        return std::clamp ((choice (machine) == fixedHead ? place[p] : 1.0) * 0.40 / seconds, 0.3, 1.8);
    }
    void update (bool now) noexcept override
    {
        const double seconds = 0.001 * timeMs (time, note), old = share (age);
        pace_ = pace (seconds);
        dip_.to (3 * choice (machine) + choice (pattern), now);
        if (now) { kind_ = dip_.value(); arrange(); }
        motor_.to (1.0 / seconds, now); slide_.to (seconds, now);
        const double b = 0.02 * value (bias) - 1.0, over = std::max (0.0, b), less = std::max (0.0, -b);
        top_.to (std::log (std::min (0.42 * sampleRate(), 13500.0 * std::pow (pace_, 0.65) * std::pow (0.13, old) * (1.0 - 0.45 * over) * (1.0 + 0.3 * less))), now);
        flutter_.set (std::min (0.03, Unsteady::dial (share (wow)) * std::pow (pace_, -0.5) * (1.0 + 1.2 * old) + 0.004 * share (crinkle) * share (crinkle)), now);
        contact_.set (share (crinkle), 0.7 * share (crinkle));
        // Too much bias takes level away and makes the tape clip sooner; too little tears the small waves.
        drive_.to (1.5 * dsp::dbToGain (9.0 * over + 4.0 * old), now); lean_.to (0.12 + 0.3 * over, now); under_.to (less, now);
        out_.to (dsp::dbToGain (-6.0 * over + 1.5 * less), now);
        for (auto& w : way_) w.bass.set (sampleRate(), 18.0 * std::pow (28.0, share (contour)));
        fb_.to (turnsOver() ? 0.94 + 0.08 * share (feedback) : 1.12 * share (feedback), now);
        spring_.to (1.5 * share (spring) * std::min (1.0, 2.0 * share (mix)), now);
        apart_.to (share (width), now);
        balance_.set (share (mix), value (level), now);
        if (now) { top_.snap (top_.target()); tune(); }
    }
    void tune() noexcept
    {
        const double fs = sampleRate(), f = std::exp (top_.value());
        for (auto& w : way_) { w.top.set (fs, f, 0.62); w.bump.set (fs, 88.0 * std::sqrt (pace_), 0.9); }
    }
    static double shape (double v, double lean, double rest, double under) noexcept
    {
        if (under > 0.0) v -= 0.0275 * under * std::tanh (20.0 * v);
        const double a = v + lean;
        return a / std::sqrt (1.0 + a * a) - rest;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), tick = 1.0 / fs;
        for (int i = 0; i < n; ++i)
        {
            const double hush = dip_.next();
            if (dip_.value() != kind_)
            {
                const bool other = (dip_.value() / 3 == slidingHead) != (kind_ / 3 == slidingHead);
                kind_ = dip_.value(); arrange();
                if (other) track_.clear();
            }
            if (top_.moving() && --count_ <= 0) { count_ = kFilterStep; top_.next(); tune(); }
            const bool slides = kind_ / 3 == slidingHead, single = kind_ / 3 != manyHeads;
            const double speed = motor_.next(), along = slide_.next(), step = (slides ? 1.0 : speed) * (1.0 + flutter_.next (pace_)) * tick;
            track_.advance (step, slides ? along : 0.0);
            clock_ += tick; if (clock_ >= 700.0) clock_ -= 700.0;
            contact_.step (clock_, 7.0);

            // The second gap of a single head leans: it reads a few milliseconds later and never the same twice.
            const double apart = apart_.next(), late = apart * (0.0060 + 0.0016 * std::clamp (skew_.next (1.0), -1.8, 1.8)) * fs * step, near = step * (Pen::kLag + 1.0);
            double middle = 0.0, side = 0.0, again = 0.0;
            for (int k = 0; k < 3; ++k)
            {
                const Gap& g = gap_[(size_t) k];
                if (g.gain == 0.0) break;
                const double v = track_.play (k, (slides ? 0.0 : g.place) - near + (single && k == 1 ? late : 0.0));
                middle += g.gain * v; side += g.gain * g.side * v; again += g.again * v;
            }
            const double drive = drive_.next(), bright = out_.next() * contact_.gain() / drive;
            const double m = way_[0].process (bright * middle + 0.4 * contact_.thump()), s = apart * way_[1].process (bright * side), back = way_[2].process (bright * again);

            const double dry = 0.5 * ((double) l[i] + r[i]), lean = lean_.next(), under = under_.next(), rest = lean / std::sqrt (1.0 + lean * lean);
            const double in = drive * lift_.process (dry + fb_.next() * back);
            track_.record (pen_.process (in, [lean, rest, under] (double v) { return shape (v, lean, rest, under); }));

            balance_.next();
            const double wet = hush * balance_.wet.value(), wire = spring_.next();
            double a = 0.0, b = 0.0;
            if (wire > 0.0) springs_.process (0.6 * dry + 0.8 * hush * m, a, b);
            l[i] = (float) (balance_.dry.value() * l[i] + wet * (m + s) + wire * a);
            r[i] = (float) (balance_.dry.value() * r[i] + wet * (m - s) + wire * b);
        }
    }

    static constexpr double kLift = 6.0;            // dB of treble that goes onto the tape and comes off again
    Track track_;
    Motor motor_;
    Carriage slide_;
    Unsteady flutter_ { 0x2C1B3C6Du }, skew_ { 0x297A2D39u };
    Contact contact_;
    SpringPair springs_;
    dsp::Oversampler pen_;
    dsp::Biquad lift_;
    std::array<Way, 3> way_;                        // middle, sides, and what goes round again
    std::array<Gap, 3> gap_ {};
    Dip dip_;
    Glide fb_, drive_, lean_, under_, out_, spring_, apart_, top_;
    Balance balance_;
    double pace_ = 1.0, clock_ = 0.0;
    int kind_ = 0, count_ = 0;
};
} // namespace

void addFerricEcho (Registry& r)
{
    EffectInfo i;
    i.id = "delay.ferric"; i.name = "Ferric Echo";
    i.reference = "Strymon El Capistan";
    i.note = "A tape echo with a fixed, a multiple and a sliding head, wear, creases, bias and two springs. Our own design after the published controls and behavior. "
             "The tape itself is mono; the width comes from the heads.";
    i.params = {
        timeParam ("time", "Time", 40.0, 1600.0, 440.0), percentParam ("feedback", "Repeats", 45.0), mixParam (30.0), percentParam ("age", "Tape Age", 35.0), percentParam ("wow", "Wow and Flutter", 45.0),
        choiceParam ("machine", "Head Type", { "Fixed", "Multi", "Sliding" }, 1), choiceParam ("pattern", "Head Mode", { "A", "B", "C" }, 0), percentParam ("crinkle", "Tape Crinkle", 25.0), percentParam ("bias", "Tape Bias", 50.0),
        percentParam ("contour", "Low Contour", 25.0), percentParam ("spring", "Spring Reverb", 20.0), noteParam(), percentParam ("width", "Head Spread", 60.0), levelParam(),
    };
    addBlock<FerricEcho> (r, i);
}
} // namespace mr::delay
