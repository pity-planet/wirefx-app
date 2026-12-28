// One recording, two playback decks. The reference deck runs a few milliseconds late, so the
// other one can overtake it. That deck has mass: a hand pushes it, a spring calls it back.
#include "Parts.h"

namespace mr::texture
{
namespace
{
class TwinDecks : public EchoBlock
{
public:
    enum Param { saturation, blend, lag, wobble, type, level, voice, low, high, spread, sweep, note };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return 1.1; }

private:
    static constexpr double kReference = 0.004;
    struct Side
    {
        dsp::Oversampler over;
        dsp::Biquad lift, drop, bump, top;
        dsp::OnePole trimLow;
        dsp::Svf trimHigh;
        dsp::DelayLine tape, second;
        double place = 0, velocity = 0;       // of the deck's reel, in seconds
        dsp::Noise hand;
        double push = 0;
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& s : side_)
        {
            s.over.setFactor (2); s.lift.highShelf (fs, 3200.0, 0.7, 7.0); s.drop.highShelf (fs, 3200.0, 0.7, -7.0);
            s.tape.prepare ((int) (0.56 * fs)); s.second.prepare ((int) (0.56 * fs));
        }
        ear_.prepare (fs); ear_.set (8.0, 420.0);
        for (auto* g : { &drive_, &one_, &two_, &sign_, &bounce_, &out_, &spread_, &wobble_, &trimLow_, &trimHigh_ }) g->prepare (fs, 20.0);
        lag_.prepare (fs, 180.0); hold_.prepare (fs, 120.0); swap_.prepare (fs);
        dt_ = 1.0 / fs; push_ = pole (1.2, fs);
    }
    void clear() noexcept override
    {
        uint32_t seed = 0x1D872B41u;
        for (auto& s : side_)
        {
            s.over.reset(); s.lift.reset(); s.drop.reset(); s.bump.reset(); s.top.reset(); s.trimLow.reset(); s.trimHigh.reset(); s.tape.reset(); s.second.reset();
            s.place = s.velocity = s.push = 0; s.hand = dsp::Noise (seed); seed = seed * 69069u + 5u;
        }
        ear_.reset(); turn_ = 0.0; count_ = 0;
    }
    void design() noexcept
    {
        const double fs = sampleRate(); const bool small = swap_.is() == 1;
        for (auto& s : side_) { s.bump.peak (fs, small ? 95.0 : 60.0, 0.9, small ? 3.0 : 2.0); s.top.lowpass (fs, small ? 8200.0 : 17000.0, 0.7); }
    }
    void update (bool now) noexcept override
    {
        swap_.to (choice (voice), now); if (now) design();
        const double b = share (blend);
        drive_.to (dsp::dbToGain (-3.0 + 27.0 * share (saturation)), now);
        one_.to (std::min (1.0, 2.0 - 2.0 * b), now); two_.to (std::min (1.0, 2.0 * b), now);
        sign_.to (choice (type) == 1 ? -1.0 : 1.0, now); bounce_.to (choice (type) == 2 ? 1.0 : 0.0, now);
        out_.to (dsp::dbToGain (value (level)), now); spread_.to (share (spread), now); hold_.to (on (sweep) ? 1.0 : 0.0, now);
        const double ms = choice (note) > 0 ? timeMs (lag, note, 40.0, 500.0) : value (lag);
        lag_.to (0.001 * ms, now);
        wobble_.to (share (wobble) * (0.0011 + 0.045 * std::min (0.4, std::abs (0.001 * ms) * 4.0)), now);
        trimLow_.to (std::log2 (between (15.0, 500.0, share (low))), now); trimHigh_.to (std::log2 (between (20000.0, 1500.0, share (high))), now);
        if (now) trims();
    }
    void trims() noexcept
    {
        for (auto& s : side_) { s.trimLow.set (sampleRate(), std::exp2 (trimLow_.value())); s.trimHigh.set (sampleRate(), std::exp2 (trimHigh_.value()), 0.7); }
    }
    // Pushed at random, pulled back by a spring of 0.45 Hz with little friction.
    double reel (Side& s) noexcept
    {
        constexpr double w = 2.0 * kPi * 0.45;
        s.push += push_ * (s.hand.next() - s.push);
        s.velocity += dt_ * (-w * w * s.place - 0.55 * w * s.velocity + w * w * 110.0 * std::sqrt (1.0 / (dt_ * 48000.0)) * s.push);
        s.place += dt_ * s.velocity;
        return std::clamp (s.place, -1.6, 1.6);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            if (swap_.next()) design();
            for (auto* g : { &drive_, &one_, &two_, &sign_, &bounce_, &out_, &spread_, &wobble_, &trimLow_, &trimHigh_, &lag_, &hold_ }) g->next();
            if ((++count_ & 15) == 0) trims();
            const bool small = swap_.is() == 1;
            const double loud = ear_.process (std::max (std::abs (l[i]), std::abs (r[i])));
            const double alc = small ? std::min (6.0, 0.3 / std::max (loud, 0.01)) : 1.0, d = drive_.value();
            const auto curve = [d] (double v) noexcept { const double u = d * v; return u / std::sqrt (1.0 + u * u); };
            const double back = kMake * 0.25 / curve (0.25);
            const std::array<double, 2> x { l[i], r[i] };
            for (size_t s = 0; s < 2; ++s)
            {
                auto& t = side_[s];
                double y = t.drop.process (back * t.over.process (t.lift.process (alc * x[s]), curve));
                y = t.trimHigh.process (t.trimLow.high (t.top.process (t.bump.process (y)))).low;
                t.tape.push (y);
            }
            // The hand on the flange: the lag swings through zero for as long as it is held.
            turn_ = wrap (turn_ + 0.16 * dt_);
            const double swing = 0.0012 - 0.0036 * std::cos (2.0 * kPi * turn_), held = hold_.value();
            const double target = lag_.value() + held * (swing - lag_.value()), move = wobble_.value() * (1.0 - 0.7 * held);
            const double a = reel (side_[0]), b = a + spread_.value() * (reel (side_[1]) - a);
            const auto late = [&] (double reelPlace) noexcept { return fs * std::max (0.0, kReference + target + move * reelPlace) + 1.0; };
            const double bounce = bounce_.value(), first = kReference * fs + 1.0;
            const double lagLeft = side_[0].tape.read (late (a)), lagRight = side_[1].tape.read (late (b));
            // Bounce: both sides go into the left lag, and what it plays goes into the right one.
            const double turnOne = 0.5 * (lagLeft + side_[1].tape.read (late (a)));
            side_[0].second.push (turnOne);
            const double turnTwo = side_[0].second.read (std::max (1.0, fs * (target + move * b)));
            const double g = out_.value() * swap_.gain(), two = two_.value() * sign_.value();
            l[i] = (float) (g * (one_.value() * side_[0].tape.read (first) + two * (lagLeft + bounce * (turnOne - lagLeft))));
            r[i] = (float) (g * (one_.value() * side_[1].tape.read (first) + two * (lagRight + bounce * (turnTwo - lagRight))));
        }
    }

    static constexpr double kMake = 0.72;
    std::array<Side, 2> side_;
    dsp::Envelope ear_;
    Glide drive_, one_, two_, sign_, bounce_, out_, spread_, wobble_, trimLow_, trimHigh_, lag_, hold_;
    Swap swap_;
    double dt_ = 0, push_ = 0, turn_ = 0;
    unsigned count_ = 0;
};
} // namespace

void addTwinDecks (Registry& r)
{
    EffectInfo i;
    i.id = "texture.twin-decks"; i.name = "Twin Decks"; i.reference = "Strymon Deco V2";
    i.note = "Tape saturation and a second deck that can fall behind or overtake the first: flanging through zero, doubling, slapback, echo. Our own design after the published behaviour.";
    i.params = { percentParam ("saturation", "Saturation", 58.0), percentParam ("blend", "Blend", 50.0), { "lag", "Lag Time", Unit::milliseconds, -3.0f, 500.0f, 24.0f, 0.35f, {}, true }, percentParam ("wobble", "Wobble", 60.0),
        choiceParam ("type", "Type", { "Sum", "Invert", "Bounce" }, 2), decibelParam ("level", "Volume", -24.0, 12.0, 0.0), choiceParam ("voice", "Voice", { "Studio", "Cassette" }, 0),
        percentParam ("lowtrim", "Low Trim", 0.0), percentParam ("hightrim", "High Trim", 0.0), percentParam ("spread", "Spread", 70.0), switchParam ("sweep", "Hand Flange", false), noteParam() };
    addBlock<TwinDecks> (r, i);
}
} // namespace mr::texture
