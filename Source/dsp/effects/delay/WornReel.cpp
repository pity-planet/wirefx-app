// Three-head tape echo of no particular make: age, drive and unsteady speed on one knob each.
#include "Tape.h"

namespace mr::delay
{
namespace
{
class WornReel : public EchoBlock
{
public:
    enum Param { time, feedback, mix, heads, wow, age, drive, mode, highcut, note, modrate, moddepth, level, ducksens, duckpre, duckpost };
    static constexpr double kSpacing = 47.5;     // mm to the first head: 190 mm/s at 250 ms
    static constexpr double kSlowest = 95.0;     // mm/s, below which the losses grow no further
    static constexpr double kDepth = 0.004;      // seconds of sweep at 100 %
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        const auto& set = kSets[(size_t) choice (heads)];
        const double last = set[2] ? 3.0 : (set[1] ? 2.0 : 1.0);
        return loopTail (0.001 * timeMs (time, note) * last, share (feedback));
    }

private:
    static constexpr std::array<std::array<bool, 3>, 7> kSets { { { true, false, false }, { false, true, false }, { false, false, true },
        { true, true, false }, { false, true, true }, { true, false, true }, { true, true, true } } };

    struct Deck
    {
        explicit Deck (uint32_t seed) : wow (seed) {}
        Unsteady wow;
        Track track;
        Pen pen;
        Head head;
        Hiss hiss;
        Contact contact;
        dsp::Biquad lift, drop, bump;             // record and playback equalisation, low end of the head
        Cut high { Cut::Kind::high };
        double back = 0.0;
    };

    void setup() override
    {
        const double fs = sampleRate();
        shape_.prepare (fs, HeadShape::Out::flux);
        for (auto& d : deck_)
        {
            d.wow.prepare (fs, 0.7, { { 0.9, 0.5 }, { 7.3, 0.35 }, { 19.0, 0.2 } });
            d.track.prepare (3.2 * fs); d.head.prepare (shape_); d.hiss.prepare (fs, HeadShape::Out::flux); d.contact.prepare (fs);
            d.lift.highShelf (fs, 4000.0, kButterworth, 6.0); d.drop.highShelf (fs, 4000.0, kButterworth, -6.0);
            d.high.prepare (fs);
        }
        motor_.prepare (fs); motor_.times (0.8, 0.8);
        for (auto* g : { &into_, &fb_, &two_ }) g->prepare (fs, 15.0);
        for (auto& g : tap_) g.prepare (fs, 10.0);
        balance_.prepare (fs); sweep_.prepare (fs); duck_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& d : deck_)
        {
            d.wow.clear(); d.track.clear(); d.pen.clear(); d.head.clear(); d.hiss.clear(); d.contact.clear();
            d.lift.reset(); d.drop.reset(); d.bump.reset(); d.high.clear(); d.back = 0.0;
        }
        sweep_.clear(); duck_.reset(); count_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), seconds = 0.001 * timeMs (time, note), a = share (age);
        motor_.to (1.0 / seconds, now);          // the first head is one unit away
        const auto& set = kSets[(size_t) choice (heads)];
        const int used = (set[0] ? 1 : 0) + (set[1] ? 1 : 0) + (set[2] ? 1 : 0);
        for (size_t h = 0; h < 3; ++h) tap_[h].to (set[h] ? 1.0 / std::sqrt ((double) used) : 0.0, now);
        const double bump = 3.0 * a;
        for (auto& d : deck_)
        {
            d.wow.set (Unsteady::dial (share (wow)), now);
            d.hiss.set (-40.0 * (1.0 - a) - (a == 0.0 ? 200.0 : 0.0));
            d.contact.set (a, 0.0);
            d.bump.peak (fs, 60.0, 0.9, bump);
            d.high.set (value (highcut), ! atMax (highcut), now);
        }
        away_ = 1.0 + 19.0 * a;                   // micrometres between head and tape
        into_.to (4.0 + 20.0 * share (drive), now); // dB; 10 dB lift a guitar of -18 dBFS to 0 VU
        // Heads that play together arrive together at low frequencies: the loop counts them all, and the bump.
        fb_.to (share (feedback) / (std::sqrt ((double) used) * dsp::dbToGain (bump)), now);
        two_.to (choice (mode) == 1 ? 1.0 : 0.0, now);
        balance_.set (share (mix), value (level), now);
        sweep_.set (value (modrate), std::min (share (moddepth) * kDepth, 0.1 * seconds), now);
        duck_.set (share (ducksens), share (duckpre), share (duckpost));
        shape_.set (away_, 10.0, 3.0, std::max (kSlowest, kSpacing * motor_.speed()));
    }
    double echo (Deck& d, double x, double speed, double gain) noexcept
    {
        const double fs = sampleRate(), v = speed * (1.0 + d.wow.next (1.0)), step = v / fs;
        d.track.advance (step);
        d.contact.step (d.track.position(), 0.0);
        const double early = step * (shape_.lag() + Pen::kLag + 1.0) + v * sweep_.sine();
        double flux = 0.0;
        for (int h = 0; h < 3; ++h)
            if (const double g = tap_[(size_t) h].value(); g > 0.0) flux += g * d.track.play (h, (h + 1.0) - early);
        const double heard = (d.head.process (shape_, flux) * d.contact.gain() + d.hiss.next()) / gain;
        const double w = d.high.process (d.bump.process (d.drop.process (heard)));
        d.track.record (d.pen.process (gain * d.lift.process (x + d.back)));
        d.back = fb_.value() * w;
        return w;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double speed = motor_.next();
            if (--count_ <= 0) { count_ = 32; shape_.set (away_, 10.0, 3.0, std::max (kSlowest, kSpacing * speed)); gain_ = dsp::dbToGain (into_.value()); }
            into_.next(); fb_.next(); balance_.next(); sweep_.next();
            for (auto& g : tap_) g.next();
            const double two = two_.next();
            duck_.step (l[i], r[i]);
            const double pre = duck_.pre(), wet = balance_.wet.value() * duck_.post(), dry = balance_.dry.value();
            const double middle = 0.5 * ((double) l[i] + r[i]);
            const double wl = echo (deck_[0], pre * (middle + two * (l[i] - middle)), speed, gain_);
            // The second machine stands still in mono, and its tape is blank when it starts.
            const double wr = two > 0.0 ? echo (deck_[1], pre * (middle + two * (r[i] - middle)), speed * 0.997, gain_) : 0.0;
            l[i] = (float) (dry * l[i] + wet * wl);
            r[i] = (float) (dry * r[i] + wet * (wl + two * (wr - wl)));
        }
    }

    std::array<Deck, 2> deck_ { Deck (0x9E3779B9u), Deck (0x7F4A7C15u) };
    HeadShape shape_;
    Motor motor_;
    std::array<Glide, 3> tap_;
    Glide into_, fb_, two_;
    Balance balance_;
    Sweep sweep_;
    Ducker duck_;
    double away_ = 5.0, gain_ = 3.0;
    int count_ = 0;
};
} // namespace

void addWornReel (Registry& r)
{
    EffectInfo i;
    i.id = "delay.reel"; i.name = "Worn Reel";
    i.note = "Our own design of a common type. No particular unit is modelled. Losses at the head follow reproduce theory.";
    i.params = {
        timeParam ("time", "Time", 40.0, 1000.0, 250.0), feedbackParam (40.0), mixParam (50.0),
        choiceParam ("heads", "Heads", { "1", "2", "3", "1+2", "2+3", "1+3", "1+2+3" }, 1), percentParam ("wow", "Wow and Flutter", 45.0),
        percentParam ("age", "Tape Age", 40.0), percentParam ("drive", "Drive", 30.0), choiceParam ("mode", "Mode", { "Mono", "Stereo" }, 0),
        highCutParam(), noteParam(), modRateParam(), modDepthParam (0.0), levelParam(), duckSensParam(), duckPreParam(), duckPostParam(),
    };
    addBlock<WornReel> (r, i);
}
} // namespace mr::delay
