// Two tape decks a few milliseconds apart. The second one wanders, and may overtake the first.
#include "Swell.h"
#include "TapWork.h"
#include "TapeVoice.h"

namespace mr::delay
{
namespace
{
class SecondTake : public EchoBlock
{
public:
    enum Param { time1, time, moddepth, modrate, sat2, vol2, sat1, vol1, wow1, wow2, pol2, speed, texture, lowcut, highcut, pan1, pan2, envthresh, level };
    static constexpr double kPull = 0.012;          // pitch swing of the modulation at 100 %
    static constexpr double kWidest = 0.010;        // seconds it may move the deck to either side
    static constexpr double kNudge = 0.006;         // seconds an attack may push it back
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return 0.06 + 0.001 * std::max (value (time1), value (time)); }

private:
    // A first-order pair of record lift and playback cut that cancels: bass below 50 Hz
    // (3180 us) and treble above 3.2 kHz (50 us). Only what lies between the two notices.
    struct Lift
    {
        dsp::OnePole up, down;
        void prepare (double fs, double hz) noexcept { fs_ = fs; g_ = std::tan (kPi * hz / fs); set (1.0); }
        void clear() noexcept { up.reset(); down.reset(); }
        void set (double times) noexcept
        {
            times_ = times;
            up.set (fs_, fs_ / kPi * std::atan (g_ * times)); down.set (fs_, fs_ / kPi * std::atan (g_));
        }
        double treble (double x) noexcept   { return x + (times_ - 1.0) * up.high (x); }
        double trebleBack (double x) noexcept { return (x + (times_ - 1.0) * down.low (x)) / times_; }
        // For the bass the two corners change places.
        double bass (double x) noexcept     { return x + (times_ - 1.0) * down.low (x); }
        double bassBack (double x) noexcept { return x - (times_ - 1.0) / times_ * up.low (x); }

    private:
        double fs_ = 48000.0, g_ = 0.1, times_ = 1.0;
    };
    // Both decks hear the same sound, so it is lifted and resampled once per channel.
    struct Feed { Lift treble, bass; dsp::HalfBand<12> up { 0.02 }; };
    // The tape: a ring read by 16 points, which is enough for a sound that passes once.
    class Loop
    {
    public:
        static constexpr int kNearest = 9;
        void prepare (int samples)
        {
            size_t n = 64; while ((int) n < samples + 32) n <<= 1;
            data_.assign (n + 16, 0.0f); mask_ = n - 1; w_ = 0;
        }
        void clear() noexcept { std::fill (data_.begin(), data_.end(), 0.0f); w_ = 0; }
        void write (double x) noexcept
        {
            w_ = (w_ + 1) & mask_;
            data_[w_] = (float) x;
            if (w_ < 16) data_[mask_ + 1 + w_] = (float) x; // the start again behind the end
        }
        double read (double delay) const noexcept        // 0 is the sample written last
        {
            const int i = (int) delay;
            return Kernel<16>::get().read (data_.data() + ((w_ - (size_t) (i + 8)) & mask_), delay - i);
        }

    private:
        std::vector<float> data_ = std::vector<float> (80, 0.0f);
        size_t mask_ = 63, w_ = 0;
    };
    struct Side
    {
        Loop line;
        Lift treble, bass;
        dsp::HalfBand<12> down { 0.02 };
        dsp::OnePole top;
        dsp::Biquad bump;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
    };
    struct Deck
    {
        explicit Deck (uint32_t seed) : wow (seed) {}
        std::array<Side, 2> side;
        Carriage place;
        Unsteady wow;
        Seat seat;
        Glide drive, make;
        double lost = 0.0;                          // seconds the motor has fallen behind
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& q : feed_) { q.treble.prepare (fs, 3183.1); q.bass.prepare (fs, 50.05); }
        for (auto& d : deck_)
        {
            for (auto& s : d.side)
            {
                s.line.prepare ((int) (0.25 * fs));
                s.treble.prepare (fs, 3183.1); s.bass.prepare (fs, 50.05);
                s.low.prepare (fs); s.high.prepare (fs);
            }
            d.place.prepare (fs, 150.0, 0.8, 2.0);  // a hand on the flange: the pitch bends, and never runs backwards
            d.wow.prepare (fs, 0.6, { { 0.8, 0.5 }, { 6.1, 0.35 }, { 13.0, 0.2 } });
            d.seat.prepare (fs); d.drive.prepare (fs, 15.0); d.make.prepare (fs, 15.0);
        }
        nudge_.prepare (fs, 150.0, 0.8, 2.0);
        mod_.prepare (fs); onset_.prepare (fs); level_.prepare (fs, 10.0);
        rest_ = std::exp (-1.0 / (1.2 * fs));
    }
    void clear() noexcept override
    {
        for (auto& q : feed_) { q.treble.clear(); q.bass.clear(); q.up.reset(); }
        for (auto& d : deck_)
        {
            for (auto& s : d.side) { s.line.clear(); s.treble.clear(); s.bass.clear(); s.down.reset(); s.top.reset(); s.bump.reset(); s.low.clear(); s.high.clear(); }
            d.wow.clear(); d.lost = 0.0;
        }
        mod_.clear(); onset_.clear(); gate_.reset(); noise_ = dsp::Noise (0x1D872B41u);
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        const int k = choice (speed);
        constexpr double turning[3] { 0.5, 1.0, 2.0 }, corner[3] { 9000.0, 16000.0, 21000.0 }, bump[3] { 32.0, 56.0, 100.0 };
        turning_ = turning[k];
        // Texture: up to 12 dB of treble and 6 dB of bass more on the way into the tape.
        const double treble = std::pow (4.0, share (texture)), bass = std::pow (2.0, share (texture));
        for (auto& q : feed_) { q.treble.set (treble); q.bass.set (bass); }
        for (auto& d : deck_) for (auto& s : d.side)
        {
            s.top.set (fs, corner[k]); s.bump.peak (fs, bump[k], 0.9, 1.5);
            s.treble.set (treble); s.bass.set (bass);
            s.low.set (value (lowcut), ! atMin (lowcut), now); s.high.set (value (highcut), ! atMax (highcut), now);
        }
        const auto load = [&] (Deck& d, double sat, double db, double pan, double sign)
        {
            // 0 VU, 1 % third harmonic, is reached by -18 dBFS at two thirds of the dial.
            const double g = sat > 0.0 ? dsp::dbToGain (36.0 * sat - 14.0) : 0.0, a = 0.107 * g;
            d.drive.to (g, now); d.make.to (g > 0.0 ? a / magnetise (a) : 1.0, now);
            d.seat.set (sign * (db > -59.99 ? std::sqrt (0.5) * dsp::dbToGain (db) : 0.0), pan, now);
        };
        load (deck_[0], share (sat1), value (vol1), share (pan1), 1.0);
        load (deck_[1], share (sat2), value (vol2), share (pan2), choice (pol2) == 1 ? -1.0 : 1.0);
        deck_[0].place.to (0.001 * value (time1), now); deck_[1].place.to (0.001 * value (time), now);
        deck_[0].wow.set (Unsteady::dial (share (wow1)), now); deck_[1].wow.set (Unsteady::dial (share (wow2)), now);
        mod_.set (value (modrate), std::min (kWidest, share (moddepth) * kPull / (2.0 * kPi * value (modrate))), now);
        listens_ = ! atMax (envthresh);
        onset_.set (value (envthresh));
        if (! listens_ || now) nudge_.to (0.0, now);
        level_.to (dsp::dbToGain (value (level)), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), least = Loop::kNearest, most = 0.245 * fs;
        if (gate_.step (l, r, n, false, tailSeconds() * fs)) { feed_[1] = feed_[0]; for (auto& d : deck_) d.side[1] = d.side[0]; }
        const bool two = gate_.stereo();
        for (int i = 0; i < n; ++i)
        {
            if (onset_.step (std::max (std::abs ((double) l[i]), std::abs ((double) r[i]))) && listens_) nudge_.to (kNudge * (0.5 + 0.5 * noise_.next()), false);
            mod_.next();
            const double moved = mod_.sine() + nudge_.next(), g = level_.next();
            const double in[2] { l[i], r[i] };
            double fast[2][2] {};                   // at twice the rate
            for (size_t c = 0; c < (two ? 2u : 1u); ++c) feed_[c].up.up (feed_[c].bass.bass (feed_[c].treble.treble (in[c])), fast[c][0], fast[c][1]);
            double out[2] {};
            for (size_t k = 0; k < 2; ++k)
            {
                auto& d = deck_[k];
                const double error = d.wow.next (turning_);
                d.lost = error == 0.0 && std::abs (d.lost) < 1.0e-9 ? 0.0 : std::clamp (rest_ * d.lost + error / fs, -0.008, 0.008);
                const double seconds = d.place.next() + d.lost + (k == 1 ? moved : 0.0);
                const double at = std::clamp (seconds * fs - Pen::kLag - 1.0, least, most), drive = d.drive.next(), make = d.make.next();
                double y[2] {};
                for (size_t c = 0; c < (two ? 2u : 1u); ++c)
                {
                    auto& s = d.side[c];
                    y[c] = s.high.process (s.low.process (s.bump.process (s.top.low (s.line.read (at)))));
                    const auto tape = [drive, make] (double v) noexcept { return drive > 1.0e-6 ? make * kTapeCurve (drive * v) / drive : v; };
                    const double t = s.down.down (tape (fast[c][0]), tape (fast[c][1]));
                    s.line.write (s.treble.trebleBack (s.bass.bassBack (t)));
                }
                if (! two) y[1] = y[0];
                d.seat.next();
                d.seat.add (y[0], y[1], out[0], out[1]);
            }
            l[i] = (float) (g * out[0]); r[i] = (float) (g * out[1]);
        }
    }

    std::array<Feed, 2> feed_;
    std::array<Deck, 2> deck_ { Deck (0x2F6E2B17u), Deck (0x7A5662D3u) };
    Sweep mod_;
    Onset onset_;
    Carriage nudge_;
    Glide level_;
    StereoGate gate_;
    dsp::Noise noise_;
    bool listens_ = false;
    double turning_ = 1.0, rest_ = 0.0;
};
} // namespace

void addSecondTake (Registry& r)
{
    EffectInfo i;
    i.id = "delay.doubler"; i.name = "Second Take";
    i.reference = "Line 6 HX ADT (automatic double tracking)";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "There is no dry sound, both decks are tape. Shortest delay 0.5 ms. Env Threshold at 0 dB is off; below it every attack pushes deck 2 back by up to 6 ms.";
    i.params = {
        { "time1", "Delay 1", Unit::milliseconds, 0.0f, 20.0f, 12.0f }, { "time", "Delay 2", Unit::milliseconds, 0.0f, 200.0f, 34.0f, 0.5f }, modDepthParam (20.0),
        hertzParam ("modrate", "Mod Rate", 0.05, 5.0, 0.25, 0.35, true), percentParam ("sat2", "Saturate 2", 25.0), decibelParam ("vol2", "Deck 2 Level", -60.0, 6.0, 0.0),
        percentParam ("sat1", "Saturate 1", 20.0), decibelParam ("vol1", "Deck 1 Level", -60.0, 6.0, 0.0), percentParam ("wow1", "Wow and Flutter 1", 10.0), percentParam ("wow2", "Wow and Flutter 2", 25.0),
        choiceParam ("pol2", "Deck 2 Polarity", { "Normal", "Inverted" }, 0), choiceParam ("speed", "Tape Speed", { "7.5 ips", "15 ips", "30 ips" }, 1), percentParam ("texture", "Texture", 50.0),
        hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35), highCutParam(), percentParam ("pan1", "Deck 1 Pan", -80.0, -100.0, 100.0), percentParam ("pan2", "Deck 2 Pan", 80.0, -100.0, 100.0),
        decibelParam ("envthresh", "Env Threshold", -60.0, 0.0, 0.0), levelParam(),
    };
    addBlock<SecondTake> (r, i);
}
} // namespace mr::delay
