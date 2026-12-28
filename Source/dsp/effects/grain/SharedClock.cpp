// Shared Clock: two machines inside one converter whose sample rate is a knob. Everything
// here counts in ticks of that clock, so slowing it makes loops and echoes longer, lower
// and coarser at once. The wet machine and the micro looper record each other.
#include "Parts.h"
#include "../delay/Space.h"

namespace mr::grain
{
namespace
{
class SharedClock : public EchoBlock
{
public:
    enum Param { time, mix, length, wetmod, loopmod, clock, wetmode, loopmode, routing, loop, freeze, overdub, smooth, spread, fade, balance, tone, level, note };
    enum WetMode { reverb, echo, slip };
    enum LoopMode { envelope, tape, stretch };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (loop) || on (freeze) ? kLongestTail : 20.0; }

private:
    static constexpr double kTop = 64000.0;             // fastest clock
    static constexpr double kRoom = 64000.0;            // ticks of loop: 1 s at the fastest clock, 32 s at the slowest
    static constexpr double kEdge = 256.0, kSplice = 64.0;
    struct Slice { double at = 0.0, speed = 1.0, age = 0.0, length = 0.0, fade = kSplice; };

    void setup() override
    {
        mixer_.prepare (sampleRate());
        rate_.prepare (sampleRate(), 6.0); drift_.prepare (sampleRate(), 60.0);
        ears_.prepare (kTop, 4.6); wet_.prepare (kTop, 2.2);       // sizes in ticks
        tank_.prepare (32000.0, 0.7); meter_.prepare (32000.0); meter_.set (1.0, 40.0);
        for (auto* g : { &smear_, &loopGain_, &wetGain_, &direct_, &dub_, &shut_, &feedback_, &plays_, &loops_, &fresh_ }) g->prepare (32000.0, 12.0);
        span_.prepare (32000.0, 90.0);
    }
    void clear() noexcept override
    {
        ears_.reset(); wet_.reset(); tank_.clear(); meter_.reset();
        for (auto& f : guard_) f.reset();
        for (auto& f : dull_) f.reset();
        slice_ = {}; now_ = 0; from_ = -4.0 * kRoom; region_ = kRoom / 4; place_ = 0.0; pass_ = 0.0; restart_ = true; holding_ = false; dubAt_ = 0.0;
        slip_ = {}; slipNow_ = 0; tapOld_ = tapNew_ = 0.0; tapFade_ = 1.0;
        phase_ = 0.0; before_ = last_ = older_ = {}; turn_ = 0.0;
    }
    void update (bool now) noexcept override
    {
        constexpr double steps[] { 2000, 3000, 4000, 6000, 8000, 12000, 16000, 24000, 32000, 48000, 64000 };
        double hz = value (clock);
        if (! on (smooth)) { double best = steps[0]; for (double s : steps) if (std::abs (std::log (s / hz)) < std::abs (std::log (best / hz))) best = s; hz = best; }
        rate_.to (hz, now); drift_.to (hz, now); glide_ = on (smooth);
        for (auto& f : guard_) f.lowpass (sampleRate(), std::min (0.45 * hz, 0.45 * sampleRate()), 0.7071);
        for (auto& f : dull_) f.set (32000.0, atMax (tone) ? 15600.0 : std::min (15600.0, value (tone) * 32000.0 / hz));

        T_ = choice (note) > 0 ? std::clamp (0.001 * timeMs (time, note, 20.0, 32000.0) * hz, 1280.0, kTop) : 0.001 * value (time) * kTop;
        span_.to (T_, now);
        const double big = std::clamp (std::log (T_ / 1280.0) / std::log (kTop / 1280.0), 0.0, 1.0);
        frozen_ = on (freeze); fresh_.to (frozen_ ? 0.0 : 1.0, now);
        const double m = share (wetmod);
        smear_.to (m, now);
        wetMode_ = choice (wetmode);
        feedback_.to (frozen_ ? 1.0 : (wetMode_ == echo ? m : 0.2 + 0.5 * big), now);
        tank_.set (0.8 + 7.0 * big, 9000.0);
        const double turn = 2.0 * m - 1.0;
        slipSpeed_ = std::copysign (semitones (std::round (24.0 * std::abs (turn)) - 12.0), turn);
        if (now) { mode_ = wetMode_; shut_.snap (1.0); }

        loopMode_ = choice (loopmode);
        size_ = share (length);
        const double k = 0.02 * value (loopmod) - 1.0;                     // -1..1
        constexpr double octave[] { 0.5, 1.0, 2.0, 4.0 };
        tapeSpeed_ = std::copysign (octave[(size_t) std::min (3.0, std::abs (k) * 4.0)], k);
        travel_ = std::round (k * 32.0) / 32.0;
        listen_ = dsp::dbToGain (-14.0 - 0.5 * value (loopmod));
        route_ = choice (routing); plays_.to (route_ == 2 ? 0.0 : 1.0, now); loops_.to (route_ == 0 ? 0.0 : route_ == 1 ? 0.7 : 1.0, now);
        const double b = 0.01 * value (balance);
        wetGain_.to (std::min (1.0, 1.0 - b), now); loopGain_.to (std::min (1.0, 1.0 + b), now);
        direct_.to (route_ == 0 ? 1.0 : 0.4, now);
        wide_ = share (spread); keep_ = share (fade);
        want_ = on (loop);
        dub_.to (on (overdub) && want_ ? 1.0 : 0.0, now);
        mixer_.set (share (mix), value (level), 0.9, now);
    }

    // --- the micro looper: a loop cut into slices, and a rule which slice follows -----------------
    void choose() noexcept
    {
        const Slice& s = slice_[(size_t) now_];
        double p = restart_ ? 0.0 : s.at - from_;
        Slice n;
        const double size = std::min (region_, std::max (240.0, region_ * std::pow (240.0 / region_, 1.0 - size_)));
        if (loopMode_ == tape)
        {
            const double part = std::max (1200.0, region_ * std::pow (1.0 / 64.0, 1.0 - size_)), v = tapeSpeed_, lead = kSplice * std::abs (v);
            if (v > 0.0) { if (p >= part - lead - 1.0 || p < -lead) p = -lead; }
            else if (restart_ || p > part + lead || p <= lead + 1.0) p = part + lead;
            n.speed = v;
            n.length = std::clamp ((v > 0.0 ? part - p : p) / std::abs (v), 2.0 * kSplice, 1024.0);
        }
        else if (loopMode_ == envelope)
        {
            if (meter_.value() > listen_ && ! restart_) p = place_;       // somebody plays: the same slice again
            else if (p >= region_ - kSplice) p = 0.0;
            n.length = size + kSplice;
        }
        else
        {
            n.length = std::min (size, 0.5 * region_); n.fade = 0.5 * n.length;
            p = (restart_ ? 0.0 : place_) + travel_ * n.fade;
            p -= std::floor (p / region_) * region_;
        }
        place_ = p; restart_ = false;
        n.at = from_ + p;
        now_ ^= 1; slice_[(size_t) now_] = n;
    }
    Pair playLoop (Pair in) noexcept
    {
        if (want_ != holding_)
        {
            holding_ = want_; restart_ = true; pass_ = 0.0;
            if (holding_) { region_ = std::max (16.0 * kEdge, std::min (kRoom, ears_.now() - 2.0 * kEdge)); from_ = ears_.now() - region_ - kEdge; dubAt_ = 0.0; }
        }
        // Nobody holds a loop: it renews itself four times per length, so it follows the player.
        if (! holding_ && ++pass_ >= kRoom / 4) { pass_ = 0.0; region_ = kRoom / 4; from_ = ears_.now() - region_ - kEdge; restart_ = true; }

        const Slice& c = slice_[(size_t) now_];
        if (c.age >= c.length - c.fade) choose();
        Pair out;
        for (auto& s : slice_)
        {
            if (s.age >= s.length) continue;
            out += ears_.read (s.at) * (rise (s.age / s.fade) * rise ((s.length - s.age) / s.fade));
            s.at += s.speed; s.age += 1.0;
        }
        if (const double d = dub_.next(); d > 0.0 && holding_)
        {
            ears_.overwrite (from_ + dubAt_, limit (in * d), 1.0 - d * (1.0 - keep_));
            if ((dubAt_ += 1.0) >= region_) dubAt_ = 0.0;
        }
        return out;
    }

    // --- the wet machine ------------------------------------------------------------------------------
    Pair playWet (Pair in) noexcept
    {
        shut_.set (wetMode_ == mode_ ? 1.0 : 0.0);
        const double open = shut_.next();
        if (wetMode_ != mode_ && open < 0.001) { mode_ = wetMode_; wet_.reset(); tapFade_ = 1.0; tapNew_ = T_; slip_ = {}; }
        const double fresh = fresh_.next(); const Pair x = in * (fresh * open);      // what is recorded has no edges
        Pair out;
        if (mode_ == reverb)
        {
            constexpr double at[] { 0.11, 0.19, 0.31, 0.43, 0.56, 0.69, 0.84, 1.0 };
            const double T = span_.next(), now = wet_.now(), m = smear_.next();
            for (int k = 0; k < 8; ++k)
            {
                const Pair t = wet_.read (now - at[k] * T - 4.0);
                out += panned (t * (0.47 - 0.035 * k), ((k & 1) ? 1.0 : -1.0) * wide_);
                if (k == 7) wet_.record (limit (x + t * feedback_.value()), true);
            }
            Pair hall; tank_.process (0.8 * out.mid(), hall.l, hall.r, turn_);
            out = out * std::min (1.0, 2.0 - 2.0 * m) + hall * std::min (0.5, m);
        }
        else if (mode_ == echo)
        {
            if (tapFade_ >= 1.0 && std::abs (T_ - tapNew_) > 0.5) { tapOld_ = tapNew_; tapNew_ = T_; tapFade_ = tapOld_ > 0.0 ? 0.0 : 1.0; }
            const double now = wet_.now();
            Pair t = wet_.read (now - tapNew_ - 4.0);
            if (tapFade_ < 1.0) { t = blend (wet_.read (now - tapOld_ - 4.0), t, rise (tapFade_)); tapFade_ += 1.0 / 600.0; }
            // Each repeat changes sides.
            wet_.record (limit (blend (x, { x.mid() * 1.4, 0.0 }, wide_) + blend (t, { t.r, t.l }, wide_) * feedback_.value()), true);
            out = t;
        }
        else
        {
            wet_.record (x, fresh > 0.0);
            const double room = std::max (1200.0, T_), v = slipSpeed_;
            if (const Slice& c = slip_[(size_t) slipNow_]; c.age >= c.length - c.fade)
            {
                Slice n; n.speed = v; n.length = frozen_ ? room / std::abs (v) : room;
                n.fade = std::min (0.25 * n.length, 500.0);
                n.at = wet_.now() - 8.0 - (v > 0.0 ? (frozen_ ? v : std::max (0.0, v - 1.0)) * n.length : 0.0);
                slipNow_ ^= 1; slip_[(size_t) slipNow_] = n;
            }
            for (int k = 0; k < 2; ++k)
            {
                Slice& s = slip_[(size_t) k];
                if (s.age >= s.length) continue;
                const Pair p = wet_.read (s.at) * (rise (s.age / s.fade) * rise ((s.length - s.age) / s.fade));
                out += panned (p, 0.8 * wide_ * std::sin (2.0 * kPi * turn_));
                s.at += s.speed; s.age += 1.0;
            }
        }
        turn_ += 0.4 / 32000.0; if (turn_ >= 1.0) turn_ -= 1.0;
        out = out * open;
        return { dull_[0].low (out.l), dull_[1].low (out.r) };
    }

    Pair tick (Pair in) noexcept
    {
        meter_.process (in.peak());
        const Pair looped = playLoop (in);
        const double plays = plays_.next(), loops = loops_.next(); feedback_.next(); const Pair wet = playWet (in * plays + looped * loops);
        ears_.record (limit (in + wet * 0.35), ! holding_);        // the looper hears the wet machine
        return wet * wetGain_.next() + looped * (loopGain_.next() * direct_.next());
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double a = rate_.next(), b = drift_.next(), step = (glide_ ? b : a) / sampleRate();
            const Pair x { guard_[0].process (l[i]), guard_[1].process (r[i]) };
            phase_ += step;
            while (phase_ >= 1.0)
            {
                phase_ -= 1.0;
                older_ = last_;
                last_ = tick (blend (x, before_, std::min (1.0, phase_ / step)));
            }
            before_ = x;
            mixer_.mix (l[i], r[i], blend (older_, last_, phase_));
        }
    }

    Memory<float> ears_, wet_;
    delay::Tank<8> tank_;
    dsp::Envelope meter_;
    Mixer mixer_;
    std::array<dsp::Biquad, 2> guard_;
    std::array<dsp::OnePole, 2> dull_;
    Glide rate_, drift_, span_, smear_, loopGain_, wetGain_, direct_, dub_, shut_, feedback_, plays_, loops_, fresh_;
    std::array<Slice, 2> slice_ {}, slip_ {};
    Pair before_, last_, older_;
    double phase_ = 0.0, T_ = 1280.0, slipSpeed_ = 1.0, size_ = 0.5, tapeSpeed_ = 1.0, travel_ = 1.0, listen_ = 0.1;
    double from_ = 0.0, region_ = 16000.0, place_ = 0.0, pass_ = 0.0, dubAt_ = 0.0, keep_ = 1.0, wide_ = 0.5;
    double tapOld_ = 0.0, tapNew_ = 0.0, tapFade_ = 1.0, turn_ = 0.0;
    int now_ = 0, slipNow_ = 0, mode_ = 0, wetMode_ = 0, loopMode_ = 0, route_ = 0;
    bool frozen_ = false, holding_ = false, want_ = false, restart_ = true, glide_ = false;
};
} // namespace

void addSharedClock (Registry& r)
{
    EffectInfo i;
    i.id = "grain.sharedclock"; i.name = "Shared Clock";
    i.reference = "Chase Bliss MOOD MKII";
    i.note = "A wet machine and a micro looper that record each other, both running at a sample rate you turn by hand: slower is longer, lower and coarser. "
             "Our own design after the published controls and modes. Without Loop switched on the looper renews itself; Time is given for the fastest clock.";
    i.params = {
        timeParam ("time", "Time", 20.0, 1000.0, 260.0), mixParam (50.0), percentParam ("length", "Length", 80.0),
        percentParam ("wetmod", "Modify Wet", 60.0), percentParam ("loopmod", "Modify Loop", 80.0), hertzParam ("clock", "Clock", 2000.0, 64000.0, 32000.0, 0.4),
        choiceParam ("wetmode", "Wet Mode", { "Reverb", "Delay", "Slip" }, 0), choiceParam ("loopmode", "Loop Mode", { "Envelope", "Tape", "Stretch" }, 1),
        choiceParam ("routing", "Wet Hears", { "Input", "Input + Loop", "Loop" }, 1),
        switchParam ("loop", "Loop", false), switchParam ("freeze", "Freeze", false), switchParam ("overdub", "Overdub", false),
        switchParam ("smooth", "Smooth Clock", false), percentParam ("spread", "Spread", 60.0), percentParam ("fade", "Loop Keep", 100.0),
        percentParam ("balance", "Wet / Loop", 0.0, -100.0, 100.0), hertzParam ("tone", "Tone", 500.0, 20000.0, 20000.0, 0.35), levelParam(), noteParam(),
    };
    addGrain<SharedClock> (r, i);
}
} // namespace mr::grain
