// Catches what was just played and repeats it in steps whose length, speed or pitch and
// tone move from where they are to an end value. While Hold is off it plays by itself: a note
// starts one run over all steps, softer and beside the live sound, and the next note after that
// run starts another.
#include "Caught.h"
#include "Swell.h"

namespace mr::delay
{
namespace
{
class StepRamp : public EchoBlock
{
public:
    enum Param { hold, first, last, steps, pitch, effect, ramp, speed, direction, boomerang, operation, hp, lp, noteFirst, noteLast, level, direct };
    enum Way { forward, reverse, both };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return on (hold) ? kLongestTail : 0.001 * std::max (timeMs (first, noteFirst), timeMs (last, noteLast)) * (value (steps) + 2.0); }

private:
    static constexpr double kLongest = 2.0;         // seconds of a piece
    static constexpr double kBeside = 0.41;         // level of a run that nobody asked for
    static constexpr double kSlip = 0.025;          // seconds a pitched reader may run ahead of the music, or fall behind it

    // One step being played. `from` and `to` are its ends in the direction of play.
    struct Step
    {
        double at = 0.0, other = 0.0, fade = 1.0, blend = 0.01; // the reader, the one it left, and how fast one follows the other
        double music = 0.0;                         // samples of the piece that should have gone by
        double rate = 1.0, start = 0.0, gain = 1.0;
        int way = 1, left = 0;
        bool pitched = false;
    };

    void setup() override
    {
        const double fs = sampleRate();
        fades_ = std::max (8, (int) std::lround (0.002 * fs));
        listener_.prepare ((int) (kLongest * fs) + 4096 + 2 * (int) (0.05 * fs));
        piece_.prepare ((int) std::ceil (kLongest * fs) + 1, (int) (0.05 * fs));
        for (size_t c = 0; c < 2; ++c) { low_[c].prepare (fs); high_[c].prepare (fs); }
        onset_.prepare (fs); onset_.set (-44.0);
        gain_.prepare (fs, 5.0); dry_.prepare (fs, 5.0); effect_.prepare (fs, 10.0); direct_.prepare (fs, 10.0); level_.prepare (fs, 10.0);
    }
    void clear() noexcept override
    {
        listener_.clear(); onset_.clear(); soon_ = -1; alone_ = false;
        for (size_t c = 0; c < 2; ++c) { low_[c].clear(); high_[c].clear(); }
        held_ = playing_ = waiting_ = false; gain_.to (0.0, true);
        now_ = old_ = Step(); oldLeft_ = 0;
    }

    // --- the sequence ------------------------------------------------------------------------
    int count() const noexcept { return choice (steps); }
    double along (int n) const noexcept { return count() > 1 ? (double) n / (count() - 1) : 0.0; }
    void begin (bool fresh) noexcept
    {
        const double fs = sampleRate(), t = along (step_);
        if (fresh) oldLeft_ = 0; else { old_ = now_; oldLeft_ = fades_; }
        // Lengths and corners on a scale of ratios, speed and semitones on a straight one.
        const double a = timeMs (first, noteFirst), b = timeMs (last, noteLast), length = std::round (0.001 * a * std::pow (b / a, t) * fs);
        now_ = Step();
        now_.way = choice (direction) == reverse || (choice (direction) == both && (played_ & 1) != 0) ? -1 : 1;
        now_.start = now_.way > 0 ? 0.0 : length;
        if (choice (ramp) == 0)
        {
            // Speed: the step holds the same sound, so it gets shorter or longer with it.
            const double s = 1.0 + t * (share (speed) - 1.0);
            now_.rate = s;
            now_.left = (int) std::lround (length / std::max (s, 0.1));
            now_.gain = std::min (1.0, 20.0 * s);    // a tape that hardly moves is hardly heard
        }
        else
        {
            now_.rate = std::exp2 (t * value (pitch) / 12.0);
            now_.pitched = std::abs (now_.rate - 1.0) > 1.0e-6;
            now_.left = (int) length;
        }
        now_.left = std::max (now_.left, 2 * fades_);
        now_.blend = now_.pitched ? 1.0 / (0.008 * fs) : 1.0 / fades_;
        now_.at = place (now_.start);
        const double lowest = 20.0 * std::pow (value (hp) / 20.0, t), highest = 20000.0 * std::pow (value (lp) / 20000.0, t);
        for (size_t c = 0; c < 2; ++c) { low_[c].set (lowest, lowest > 20.01, false); high_[c].set (highest, highest < 19990.0, false); }
        ++played_;
    }
    void advance() noexcept
    {
        const int end = count() - 1;
        if (alone_ && played_ > end) { gain_.to (0.0, false); alone_ = false; }  // the run is over; the last step fades
        if (step_ > end) step_ = end;                // Steps was turned down meanwhile
        else if (! on (boomerang)) { step_ = std::min (step_ + 1, end); up_ = true; }
        else if (up_) { if (step_ < end) ++step_; else { up_ = false; step_ = std::max (0, end - 1); } }
        else { if (step_ > 0) --step_; else { up_ = true; step_ = std::min (1, end); } }
        begin (false);
    }
    // Steps longer than the piece go round in it.
    double place (double x) const noexcept
    {
        const double n = piece_.length();
        return x >= 0.0 && x <= n ? x : x - n * std::floor (x / n);
    }

    // --- readers -----------------------------------------------------------------------------------
    void jump (Step& s, double to) const noexcept { s.other = s.at; s.at = to; s.fade = 0.0; }
    // Moves a pitched reader back to the music, to the place near there where the sound looks
    // like the one it leaves.
    void land (Step& s, double wanted) const noexcept
    {
        const double fs = sampleRate();
        const int length = (int) (0.010 * fs), stride = std::max (1, (int) (fs / 16000.0)), reach = (int) (0.0066 * fs), coarse = std::max (1, (int) (fs / 16000.0));
        const int here = (int) std::lround (s.at), there = (int) std::lround (wanted);
        const auto alike = [&] (int p) noexcept
        {
            double ab = 0.0, bb = 1.0e-12;
            for (int k = 0; k < length; k += stride)
            {
                const double x = piece_.at (0, here + s.way * k) + piece_.at (1, here + s.way * k), y = piece_.at (0, p + s.way * k) + piece_.at (1, p + s.way * k);
                ab += x * y; bb += y * y;
            }
            return ab > 0.0 ? ab * ab / bb : -ab * ab / bb;
        };
        int best = there;
        double top = alike (there);
        for (int p = there - reach; p <= there + reach; p += coarse) if (const double v = alike (p); v > top * 1.0001) { top = v; best = p; }
        for (int p = best - coarse, stop = best + coarse; p <= stop; ++p) if (const double v = alike (p); v > top) { top = v; best = p; }
        // Between two samples: the top of a parabola.
        const double a = alike (best - 1), c = alike (best + 1), bend = a - 2.0 * top + c;
        jump (s, best + (bend < 0.0 ? std::clamp (0.5 * (a - c) / bend, -0.5, 0.5) : 0.0) + (s.at - here));
    }
    void move (Step& s) const noexcept
    {
        const double n = piece_.length();
        s.music += s.pitched ? 1.0 : s.rate;
        s.at += s.way * s.rate; s.other += s.way * s.rate;
        s.fade = std::min (1.0, s.fade + s.blend);
        const double music = place (s.start + s.way * s.music);
        if (! s.pitched)
        {
            if (s.at > n || s.at < 0.0) jump (s, s.at > n ? s.at - n : s.at + n);
            return;
        }
        // `lead`: how far the reader is ahead of the music. At the start of a step it may be ahead,
        // at the end behind, so it stays within the step.
        const double slip = kSlip * sampleRate(), most = std::max (0.0, slip - s.music);
        double lead = (s.at - music) * s.way;
        if (lead > 0.5 * n) lead -= n; else if (lead < -0.5 * n) lead += n;
        if (s.fade < 1.0) return;
        if (s.rate > 1.0 && lead > most) land (s, std::clamp (music + s.way * (most - slip), 0.0, n));
        else if (s.rate < 1.0 && lead < most - slip) land (s, std::clamp (music + s.way * most, 0.0, n));
    }
    double hear (const Step& s, int c) const noexcept
    {
        const double y = piece_.read (c, s.at);
        if (s.fade >= 1.0) return s.gain * y;
        const double w = s.fade * s.fade * (3.0 - 2.0 * s.fade);
        return s.gain * (w * y + (1.0 - w) * piece_.read (c, s.other));
    }

    void update (bool now) noexcept override
    {
        const auto op = (Operation) choice (operation);
        effect_.to (op == Operation::muteAll || value (effect) <= -59.99 ? 0.0 : dsp::dbToGain (value (effect)), now); direct_.to (share (direct), now);
        level_.to (dsp::dbToGain (value (level)), now);
        if (on (hold) != held_)
        {
            held_ = on (hold);
            waited_ = soon_ = -1; alone_ = false;
            waiting_ = held_ && ! grab();
            gain_.to (held_ ? 1.0 : 0.0, false);
        }
        mute (now);
    }
    void mute (bool now) noexcept
    {
        const auto op = (Operation) choice (operation);
        dry_.to (held_ && (op == Operation::muteAll || (op == Operation::dryKill && ! waiting_)) ? 0.0 : 1.0, now);
    }
    int pieceLength() const noexcept { return (int) std::lround (0.001 * timeMs (first, noteFirst) * sampleRate()); }
    // Takes what was just played and starts. There may be nothing: then the switch waits
    // until a sound has come and gone on for the length of the first step.
    bool grab() noexcept
    {
        const int length = pieceLength();
        piece_.take (listener_, length);
        float top = 0.0f;
        for (int i = 0; i < length; ++i) top = std::max ({ top, std::abs (piece_.at (0, i)), std::abs (piece_.at (1, i)) });
        if (top < 1.0e-4f) return false;
        step_ = played_ = 0; up_ = playing_ = true;
        begin (true);
        return true;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float inL = l[i], inR = r[i];
            double w[2] {};
            const double g = gain_.next();
            if (playing_)
            {
                piece_.follow (inL, inR);
                const double in = oldLeft_ > 0 ? 1.0 - (double) oldLeft_ / fades_ : 1.0, up = in * in * (3.0 - 2.0 * in);
                for (int c = 0; c < 2; ++c)
                {
                    double y = up * hear (now_, c);
                    if (up < 1.0) y += (1.0 - up) * hear (old_, c);
                    w[c] = g * high_[(size_t) c].process (low_[(size_t) c].process (y));
                }
                move (now_);
                if (oldLeft_ > 0) { move (old_); --oldLeft_; }
                if (--now_.left <= 0) advance();
                if (! held_ && g == 0.0) playing_ = false;
            }
            listener_.write (inL, inR);
            if (! held_)
            {
                if (onset_.step (std::max (std::abs (inL), std::abs (inR))) && ! playing_ && soon_ < 0) soon_ = pieceLength();
                if (soon_ >= 0 && --soon_ < 0 && grab()) { alone_ = true; gain_.to (kBeside, false); }
            }
            if (waiting_)
            {
                if (waited_ < 0 && std::max (std::abs (inL), std::abs (inR)) > 1.0e-3f) waited_ = 0;
                if (waited_ >= 0 && ++waited_ >= pieceLength() - 3 * fades_ / 2) // the attack stands behind the fade
                { waiting_ = ! grab(); waited_ = -1; mute (false); }
            }
            const double dry = dry_.next() * direct_.next(), e = effect_.next(), out = level_.next();
            l[i] = (float) (out * (dry * inL + e * w[0])); r[i] = (float) (out * (dry * inR + e * w[1]));
        }
    }

    Listener listener_;
    Piece piece_;
    Step now_, old_;
    std::array<Cut, 2> low_ { Cut (Cut::Kind::low), Cut (Cut::Kind::low) }, high_ { Cut (Cut::Kind::high), Cut (Cut::Kind::high) };
    Ramp gain_, dry_;
    Onset onset_;
    Glide effect_, direct_, level_;
    bool alone_ = false;                            // a run by itself is under way
    int soon_ = -1;                                 // samples until the note that starts one is long enough
    bool held_ = false, playing_ = false, waiting_ = false, up_ = true;
    int step_ = 0, played_ = 0, waited_ = -1, oldLeft_ = 0, fades_ = 96;
};
} // namespace

void addStepRamp (Registry& r)
{
    EffectInfo i;
    i.id = "delay.tiles"; i.name = "Step Ramp";
    i.reference = "Line 6 HX Tesselator";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "Speed makes a step shorter as it gets faster, Pitch keeps its length. Below a tenth of the speed a step gets no longer; at 0 % the sound stops. "
             "Pressed in silence, it waits for a sound as long as the first step. While Hold is off, a note starts one soft run over all steps by itself.";
    i.params = {
        holdParam(), timeParam ("first", "First Step", 20.0, 2000.0, 500.0), timeParam ("last", "Last Step", 10.0, 2000.0, 62.5), { "steps", "Steps", Unit::none, 1.0f, 50.0f, 16.0f },
        { "pitch", "End Pitch", Unit::semitones, -12.0f, 12.0f, 0.0f }, effectParam (0.0), choiceParam ("ramp", "Ramp", { "Speed", "Pitch" }, 0), percentParam ("speed", "End Speed", 100.0, 0.0, 200.0),
        choiceParam ("direction", "Direction", { "Forward", "Reverse", "Forward / Reverse" }, 0), switchParam ("boomerang", "Boomerang", false), operationParam (1),
        hertzParam ("hp", "End High-Pass", 20.0, 4000.0, 20.0, 0.3), hertzParam ("lp", "End Low-Pass", 200.0, 20000.0, 20000.0, 0.3),
        noteParam ("note_first", "First Step Note"), noteParam ("note_last", "Last Step Note"), levelParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<StepRamp> (r, i);
}
} // namespace mr::delay
