// Hot Reel. Everything, dry sound included, first passes the preamplifier: one FET on 22 V whose
// curve is worked out from its bias, cut off on one side and out of supply on the other. The
// tape runs at one speed and the record head slides, so a turn of Delay bends only what is
// recorded during the move. Behind the playback head the program decides what kind of echo it is.
//   in > FET > dry;   FET x record level + echo x sustain > tape > playback > program > echo volume, sustain
#include "BoutiqueBits.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
using namespace boutique;
class HotReel : public EchoBlock
{
public:
    enum Param { time, feedback, echo, rec, depth, program, preamp, note, hold, level, direct };
    enum Program { reel, dark, rotary, filter, chorus, vibrato };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (hold) ? kLongestTail : loopTail (0.001 * timeMs (time, note), 1.15 * share (feedback)); }

private:
    static constexpr int kSteps = 1536;                          // of the FET's curve, -8 to +16 V
    struct Input { dsp::HalfBand<12> up { 0.02 }, down { 0.02 }; dsp::OnePole block; double last = 0.0; };

    // Source follower equation of a square-law FET (3.41 mA, -1.6 V, 3.3k), solved for the
    // current; 22k at the drain run out of the 21.3 V at 0.84 mA.
    static double drain (double v) noexcept
    {
        const double u = v > -1.6 ? (std::sqrt (1.0 + 17.58 * (v + 1.6)) - 1.0) / 8.791 : 0.0, i = 1.332 * u * u, r = i / 0.842;
        return i / std::pow (1.0 + r * r * r * r, 0.25);
    }
    double curve (double v) const noexcept
    {
        const double p = std::clamp ((v + 8.0) * (kSteps / 24.0), 0.0, kSteps - 1.001); const auto i = (size_t) p;
        return curve_[i] + (p - (double) i) * (curve_[i + 1] - curve_[i]);
    }
    void setup() override
    {
        const double fs = sampleRate(), slope = (drain (0.001) - drain (-0.001)) / 0.002;
        curve_.resize (kSteps + 1);
        for (int i = 0; i <= kSteps; ++i) curve_[(size_t) i] = (float) ((drain (-8.0 + i * 24.0 / kSteps) - drain (0.0)) / slope);
        for (auto& q : input_) q.block.set (fs, 28.0);
        tape_.prepare (1.0 * fs); line_.prepare ((int) (0.06 * fs));
        wow_.prepare (fs, 0.8, { { 1.1, 0.35 }, { 8.2, 0.32 }, { 26.0, 0.14 } });
        slider_ = 0.3; ease_ = 1.0 - std::exp (-1.0 / (0.035 * fs));
        lift_.highShelf (fs, 2400.0, kButterworth, 4.0); body_.peak (fs, 900.0, 0.45, 2.5); thin_.highpass (fs, 105.0, 0.65);
        cross_.set (fs, 800.0);
        for (auto* g : { &fb_, &wet_, &rec_, &gain_, &trim_, &depth_, &direct_ }) g->prepare (fs, 18.0);
        sweep_.prepare (fs / kFilterStep, 40.0); program_.prepare (fs);
        for (auto& w : wander_) { w.prepare (fs, 0.6); w.set (0.00025 * fs, true); }
    }
    void clear() noexcept override
    {
        for (auto& q : input_) { q.up.reset(); q.down.reset(); q.block.reset(); q.last = 0.0; }
        tape_.clear(); line_.reset(); wow_.clear(); curveTape_.clear();
        lift_.reset(); body_.reset(); thin_.reset(); cross_.reset(); for (auto* f : { &a_, &b_, &peak_ }) f->reset();
        for (auto& w : wander_) w.clear();
        phase_ = horn_ = drum_ = 0.0; spin_ = 1.0; count_ = 0; gate_.reset();
    }
    void update (bool now) noexcept override
    {
        target_ = 0.001 * timeMs (time, note); if (now) slider_ = target_;
        fb_.to (on (hold) ? 1.35 : 1.15 * share (feedback), now); wet_.to (1.05 * share (echo), now); direct_.to (share (direct), now);
        rec_.to (dsp::dbToGain (24.0 * share (rec) - 10.0), now); depth_.to (share (depth), now);
        const double g = dsp::dbToGain (value (preamp));
        gain_.to (kFullScaleVolts * 0.55 * g, now); trim_.to (dsp::dbToGain (value (level)) / (kFullScaleVolts * 0.55 * std::pow (g, 0.72)), now);
        program_.to (choice (program), now); voice();
        sweep_.to (std::log (220.0 * std::pow (26.0, share (depth))), now);
    }
    void voice() noexcept
    {
        const int p = program_.value();
        const double top = p == dark ? 2300.0 : (p >= chorus ? 3000.0 : (p == filter ? 9000.0 : 5200.0));
        a_.set (sampleRate(), top, 0.54119610); b_.set (sampleRate(), top, 1.30656296);
        wow_.set (Unsteady::dial (p == reel ? 0.15 + 0.85 * share (depth) : 0.18), false);
        shown_ = p;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), slow = 48000.0 / fs;
        if (gate_.step (l, r, n, false, 0.5 * fs)) input_[1] = input_[0];
        const bool two = gate_.stereo();
        for (int i = 0; i < n; ++i)
        {
            const double dip = program_.next(), depth = depth_.next(), gain = gain_.next(), trim = trim_.next();
            if (program_.value() != shown_) voice();
            if (--count_ <= 0) { count_ = kFilterStep; sweep_.next(); peak_.set (fs, std::exp (sweep_.value()), 5.0); }
            double pre[2];
            for (size_t c = 0; c < (two ? 2u : 1u); ++c)
            {
                Input& q = input_[c];
                double v[2];
                q.up.up (gain * (c == 0 ? l[i] : r[i]), v[0], v[1]);
                for (double& s : v) { const double y = curve (s); s = 0.5 * (y + q.last); q.last = y; }
                pre[c] = trim * q.block.high (q.down.down (v[0], v[1]));
            }
            if (! two) pre[1] = pre[0];

            const double way = std::clamp (ease_ * (target_ - slider_), -0.8 / fs, 2.0 / fs), step = (1.0 + wow_.next (1.0)) / fs;
            slider_ += way;
            tape_.advance (step, slider_);
            double y = tape_.play (0, -14.0 / fs);
            y = b_.process (a_.process (thin_.process (body_.process (y))).low).low;

            double left = 0.0, right = 0.0;
            const int p = shown_;
            if (p == filter) { y = 0.36 * peak_.process (y).low; left = right = 2.0 * y; } // its peak of 14 dB stays below a loop gain of two
            else if (p == rotary)
            {
                // Bass from a drum that turns slowly, treble from a horn that follows its speed up and down.
                spin_ += 0.000022 * slow * (0.7 + 6.2 * depth - spin_);
                horn_ += spin_ / fs; horn_ -= std::floor (horn_); drum_ += 0.83 * spin_ / fs; drum_ -= std::floor (drum_);
                const double low = cross_.low (y), high = y - low, s = std::sin (2.0 * kPi * horn_), k = std::cos (2.0 * kPi * horn_), d = std::sin (2.0 * kPi * drum_);
                line_.push (high);
                const double reach = 0.00042 * fs, rest = 0.0016 * fs;
                left  = 1.5 * line_.read (rest + reach * s) * (0.72 + 0.40 * k) + low * (0.9 + 0.22 * d);
                right = 1.5 * line_.read (rest - reach * s) * (0.72 - 0.40 * k) + low * (0.9 - 0.22 * d);
            }
            else if (p == reel) left = right = y;
            else
            {
                // A second line behind the head swings: slowly and mixed with the head for a chorus, faster and alone for a vibrato.
                phase_ += (p == dark ? 0.35 : (p == chorus ? 0.75 : 5.4)) / fs; phase_ -= std::floor (phase_);
                const double turn = phase_ < 0.5 ? 4.0 * phase_ - 1.0 : 3.0 - 4.0 * phase_, round = 1.5 * turn - 0.5 * turn * turn * turn;
                const double reach = depth * (p == vibrato ? 0.00115 : (p == chorus ? 0.0042 : 0.0024)) * fs, rest = 0.0075 * fs;
                line_.push (y);
                const double a = line_.read (rest + reach * round + wander_[0].next()), b = p == vibrato ? a : line_.read (rest - reach * round + wander_[1].next());
                if (p == vibrato) { left = right = y = a; }
                else { left = 0.62 * (y + a); right = 0.62 * (y + b); if (p == chorus) y = 0.5 * (y + a); }
            }
            const double back = fb_.next() * y;
            tape_.record (quiet (0.72 * curveTape_.process ((lift_.process (rec_.next() * 0.5 * (pre[0] + pre[1])) + back) / 0.72, 0.14)));
            const double wet = wet_.next() * dip, dry = direct_.next();
            l[i] = (float) (dry * pre[0] + wet * left); r[i] = (float) (dry * pre[1] + wet * right);
        }
    }

    std::vector<float> curve_;
    std::array<Input, 2> input_;
    Track tape_;
    Round curveTape_;
    dsp::DelayLine line_;
    Unsteady wow_ { 0x452821E6u };
    std::array<Wander, 2> wander_ { Wander (0x38D01377u), Wander (0xBE5466CFu) };
    dsp::Biquad lift_, body_, thin_;
    dsp::OnePole cross_;
    dsp::Svf a_, b_, peak_;
    Glide fb_, wet_, rec_, gain_, trim_, depth_, direct_, sweep_;
    Dip program_;
    StereoGate gate_;
    double slider_ = 0.3, target_ = 0.3, ease_ = 1.0, phase_ = 0.0, horn_ = 0.0, drum_ = 0.0, spin_ = 1.0;
    int count_ = 0, shown_ = 0;
};
} // namespace

void addHotReel (Registry& r)
{
    EffectInfo i;
    i.id = "delay.hotreel"; i.name = "Hot Reel";
    i.reference = "Catalinbread Belle Epoch Deluxe";
    i.note = "A tape echo with a sliding record head behind a FET preamplifier on 22 V that colors and drives the dry sound too, with six echo programs from plain tape to rotary, filter, chorus and vibrato. "
             "Our own design after the published controls and behaviour.";
    i.params = {
        timeParam ("time", "Echo Delay", 80.0, 800.0, 310.0), percentParam ("feedback", "Echo Sustain", 45.0), percentParam ("echo", "Echo Volume", 54.0), percentParam ("rec", "Record Level", 55.0),
        percentParam ("depth", "Depth", 45.0), choiceParam ("program", "Echo Program", { "Reel", "Dark", "Rotary", "Filter", "Chorus", "Vibrato" }, 0),
        decibelParam ("preamp", "Preamp Drive", -6.0, 24.0, 6.0), noteParam(), switchParam ("hold", "Runaway", false), levelParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<HotReel> (r, i);
}
} // namespace mr::delay
