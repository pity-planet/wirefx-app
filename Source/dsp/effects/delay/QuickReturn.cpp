// Quick Return: ten echoes on one selector, and one memory of forty seconds for all of them. A type is a way to read this memory: how many readers walk through
// it, in which direction, and what stands between them and the ear. What goes round is kept apart from what is heard, so a repeat never gets muddy.
//
//   2290        the crisp one: what is heard is lighter below and brighter above than what goes round. A hand takes it back by 4 dB while you play, and far behind sways a second reader
//   Analog      a row of buckets whose clock slows down with the time, so a long echo is a dark one; its end sinks faster than the note did
//   Tape        the coating takes loud highs less well than soft ones; a motor that warbles, a head without the top
//   LoFi        two bad clocks one behind the other that drift apart: the dirt never lies on the same tones twice
//   Dynamic     the hand goes far down, and what stays while you play is thin as well: the echo opens when you stop
//   Modulated   the readers sway against each other inside the loop, so every repeat swims further than the one before
//   Ping Pong   the two sides feed each other and only the left one hears the playing; left is bright, right is warm
//   Slap        one hard answer and five readers behind it on each side: the walls of a small tiled room
//   Reverse     two readers walk back at the same time, half a piece apart, each piece swells and hands over to the next
//   Looper      the memory is played round; what is played over it stands in front, older layers step back
#include "BoutiqueBits.h"
#include "Stage.h"

namespace mr::delay
{
namespace
{
class QuickReturn : public EchoBlock
{
public:
    enum Param { time, feedback, levelP, type, subdivision, transport, killDry, note, directP };
    enum Type { clean, analog, tape, lofi, dynamic, modulated, pingpong, slap, reverse, looper };
    static constexpr double kLongest = 7000.0, kTake = 40.0;
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override
    {
        const int k = choice (type); if (k == looper) return choice (transport) >= 2 ? kLongestTail : 0.05;
        const double t = 0.001 * milliseconds (k), g = loop (k); return k == reverse ? std::min (kLongestTail, 2.1 * t + loopTail (1.6 * t, g)) : loopTail (t * (k == pingpong ? 2.0 : 1.0), g * (k == pingpong ? g : 1.0));
    }
    int numReadouts() const noexcept override { return 1; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Loop length" : ""; }     // seconds
    float readout (int i) const noexcept override { return i == 0 ? shown_.load (std::memory_order_relaxed) : 0.0f; }

private:
    double milliseconds (int k) const noexcept { return timeMs (time, note, 20.0, k == slap ? 300.0 : kLongest); }
    double loop (int k) const noexcept { const double x = share (feedback); return k == slap ? 0.55 * x : k == analog ? 1.10 * x : k == tape ? 1.07 * x : k == reverse ? 0.80 * x : x; }

    // Both sides, and how much of it has been written since it was emptied: what lies behind that is silence, so to empty it costs nothing.
    class Memory
    {
    public:
        static constexpr int kPad = 48, kNear = 17;
        void prepare (double samples) { Kernel<32>::get(); size_ = (int) std::ceil (samples) + kPad; for (auto& d : data_) d.assign ((size_t) (size_ + kPad), 0.0f); empty(); }
        void empty() noexcept { age_ = w_ = 0; if (size_ > kPad) for (int i = 0; i < 40; ++i) write (0.0, 0.0); }      // the kernel reaches 16 samples past a place
        void write (double l, double r) noexcept
        {
            if (++w_ == size_) w_ = 0;
            const double v[2] { l, r }; for (int c = 0; c < 2; ++c) { const float x = std::abs (v[c]) < 1.0e-20 ? 0.0f : (float) v[c]; data_[c][(size_t) w_] = x; if (w_ < kPad) data_[c][(size_t) (size_ + w_)] = x; }
            age_ = std::min (age_ + 1, size_ - kPad);
        }
        double read (int c, double delay) const noexcept
        {
            const double d = std::max (delay, (double) kNear); const int i = (int) d; if (i + 17 > age_) return 0.0;
            const double f = d - i; const float* x = data_[c].data(); return f == 0.0 ? x[place (i)] : Kernel<32>::get().read (x + place (i + 16), f);
        }
        float& cell (int c, int i) noexcept { return data_[c][(size_t) i]; }

    private:
        int place (int delay) const noexcept { const int p = w_ - delay; return p < 0 ? p + size_ : p; }
        std::vector<float> data_[2]; int size_ = kPad, w_ = 0, age_ = 0;
    };

    // Where a reader stands. A new time fades in, 25 ms, without a change of pitch.
    class Head
    {
    public:
        void prepare (double fs) noexcept { step_ = 1.0 / (0.025 * fs); }
        void to (double samples, bool now) noexcept { want_ = std::max ((double) Memory::kNear, std::round (samples)); if (now) { here_ = want_; at_ = 1.0; } }
        void step() noexcept { if (at_ < 1.0) { at_ += step_; if (at_ >= 1.0) { at_ = 1.0; here_ = next_; } } else if (want_ != here_) { next_ = want_; at_ = 0.0; } }
        double here() const noexcept { return here_; }
        double read (const Memory& m, int c, double sway) const noexcept { const double a = m.read (c, here_ + sway); return at_ >= 1.0 ? a : a + at_ * at_ * (3.0 - 2.0 * at_) * (m.read (c, next_ + sway) - a); }
    private:
        double want_ = 100.0, here_ = 100.0, next_ = 100.0, at_ = 1.0, step_ = 0.001;
    };

    // Compares the stroke with the loudest of the last seconds and not with a fixed level: a soft hand moves it as far as a hard one.
    class Hand
    {
    public:
        void prepare (double fs) noexcept { fall_ = std::exp (-1.0 / (0.055 * fs)); forget_ = std::exp (-1.0 / (4.0 * fs)); down_ = 1.0 - std::exp (-1.0 / (0.010 * fs)); up_ = 1.0 - std::exp (-1.0 / (0.170 * fs)); clear(); }
        void clear() noexcept { level_ = away_ = 0.0; own_ = 0.003; }
        double next (double a, double b) noexcept      // 0: nobody plays, 1: right in it
        {
            level_ = std::max ({ level_ * fall_, std::abs (a), std::abs (b) }); own_ = std::max ({ own_ * forget_, level_, 0.003 });
            const double t = std::clamp ((level_ / own_ - 0.10) / 0.32, 0.0, 1.0), want = t * t * (3.0 - 2.0 * t); away_ += (want > away_ ? down_ : up_) * (want - away_); return away_;
        }
    private:
        double level_ = 0.0, own_ = 0.003, away_ = 0.0, fall_ = 0.0, forget_ = 0.0, down_ = 1.0, up_ = 1.0;
    };

    struct Buckets
    {
        dsp::Svf a, b; boutique::Round round; dsp::OnePole thin; double left[3] {}, rate = 48000.0, peak = 0.0, slack = 0.0, quick = 0.0, slow = 0.0;
        void prepare (double fs) noexcept { rate = fs; thin.set (fs, 60.0); quick = 1.0 - std::exp (-1.0 / (0.004 * fs)); slow = 1.0 - std::exp (-1.0 / (0.090 * fs)); clock (0.4); }
        // The clock is what makes the time, so the filter that keeps it out has to come down with it.
        void clock (double seconds) noexcept { const double f = std::clamp (3400.0 * std::pow (0.3 / seconds, 0.55), 1300.0, 5200.0); a.set (rate, f, 0.56); b.set (rate, 1.15 * f, 0.95); }
        void clear() noexcept { a.reset(); b.reset(); round.clear(); (void) round.process (0.0, 0.16); thin.reset(); for (double& v : left) v = 0.0; peak = slack = 0.0; }
        double fill (double x) noexcept { double y = b.process (a.process (x).low).low; for (double& v : left) { const double was = v; v = y; y = 0.87 * y + 0.13 * was; } return thin.high (0.86 * round.process (1.16 * y, 0.16)); }
        // Behind the row something opens it again. It follows the note, and at its end it closes a little faster.
        double open (double x) noexcept { const double v = std::abs (x); peak += (v > peak ? quick : slow) * (v - peak); slack += slow * 0.35 * (peak - slack); return x * std::clamp (1.25 * peak / (slack + 0.25 * peak + 1.0e-5), 0.55, 1.18); }
    };
    struct Reel
    {
        boutique::Round round, sheen; dsp::OnePole split, top; dsp::Biquad bump; dsp::OnePole thin;
        void prepare (double fs) noexcept { split.set (fs, 1900.0); top.set (fs, 5600.0); bump.peak (fs, 98.0, 0.8, 1.8); thin.set (fs, 40.0); }
        void clear() noexcept { round.clear(); sheen.clear(); split.reset(); top.reset(); bump.reset(); thin.reset(); }
        // Loud highs wipe themselves off the coating while they are written.
        double process (double x) noexcept { const double low = split.low (x), high = 0.055 * sheen.process ((x - low) / 0.055); return thin.high (bump.process (top.low (0.71 * round.process (1.41 * (low + high))))); }
    };
    // Nothing in front of these clocks keeps high tones out: they come back as others. The second one runs slower and wanders.
    struct Cheap
    {
        dsp::Biquad low, high; double held = 0.0, again = 0.0, one = 0.0, two = 0.0, fast = 0.15, slow = 0.1;
        void prepare (double fs) noexcept { fast = 7350.0 / fs; slow = 5480.0 / fs; low.highpass (fs, 210.0, 0.8); high.lowpass (fs, 2700.0, 1.15); clear(); }
        void clear() noexcept { low.reset(); high.reset(); held = again = one = two = 0.0; }
        double process (double x, double drift) noexcept
        {
            one += fast; if (one >= 1.0) { one -= 1.0; const double a = std::min (1.0, 1.5 * std::abs (x)), c = std::log1p (30.0 * a) / 3.4339872, q = std::floor (31.0 * c + 0.5) / 31.0; held = std::copysign ((std::exp (3.4339872 * q) - 1.0) / 45.0, x); }
            two += slow * (1.0 + drift); if (two >= 1.0) { two -= 1.0; again = held; }
            return high.process (low.process (0.45 * held + 0.55 * again));
        }
    };
    // A reader that walks towards the past, piece after piece.
    struct Piece
    {
        int at = 0, length = 1000; double gone = 1.0;
        void begin (int samples, int from) noexcept { length = std::max (64, samples); at = std::min (from, length - 1); gone = 1.0; }
        void step (int want, double quick) noexcept
        {
            ++at; if (length - at > want) gone -= quick;       // the dial went down: this piece has become too long
            if (at >= length || gone <= 0.0) begin (want, 0);
        }
        double read (const Memory& m, int c) const noexcept { return m.read (c, 2.0 * at + 18.0); }
        double window() const noexcept { const double p = (double) at / length, u = p < 0.76 ? p / 0.76 : (1.0 - p) / 0.24; return gone * u * u * (3.0 - 2.0 * u); }
    };
    // The memory as a loop. The end of a take is laid over its beginning, 9 ms.
    class Rounds
    {
    public:
        void prepare (double fs) noexcept { most_ = (int) (kTake * fs); fade_ = 1.0 / (0.009 * fs); dark_[0].set (fs, 7500.0); dark_[1].set (fs, 7500.0); clear(); }
        void clear() noexcept { length_ = at_ = have_ = 0; wish_ = asked_; takes_ = false; run_ = enter_ = over_ = tail_ = 0.0; for (auto& d : dark_) d.reset(); }
        void ask (int wish) noexcept { if (wish != asked_) asked_ = wish_ = wish; }
        int length() const noexcept { return length_; }
        void step (Memory& m, double l, double r, double out[2]) noexcept
        {
            const double in[2] { l, r }; out[0] = out[1] = 0.0;
            if (wish_ != have_)
            {
                const bool still = have_ == 0 && run_ <= 0.0; have_ = wish_;
                if (takes_) end (m, have_ >= 2); else if (still) at_ = 0;
            }
            // A new take begins when the old loop has gone.
            if (have_ == 1 && ! takes_ && run_ <= 0.0) { takes_ = true; length_ = at_ = 0; enter_ = 0.0; }
            if (takes_ && length_ >= most_) { end (m, true); have_ = wish_ = 2; }
            if (takes_) { enter_ = std::min (1.0, enter_ + fade_); for (int c = 0; c < 2; ++c) m.cell (c, length_) = (float) (enter_ * in[c]); ++length_; return; }
            run_ = std::clamp (run_ + (have_ >= 2 ? fade_ : -fade_), 0.0, 1.0); over_ = std::clamp (over_ + (have_ == 3 ? fade_ : -fade_), 0.0, 1.0);
            if (length_ == 0) run_ = 0.0;
            if (run_ <= 0.0) return;
            for (int c = 0; c < 2; ++c)
            {
                float& x = m.cell (c, at_); double y = x; const double soft = dark_[c].low (y); out[c] = run_ * y;
                // While one plays over it, what was there steps 1.4 dB back and loses a little of its top. Only then.
                if (over_ > 0.0) y = loopLimit (y + over_ * (0.85 * (0.45 * y + 0.55 * soft) - y + in[c]));
                if (tail_ > 0.0) y += tail_ * in[c];
                x = (float) y;
            }
            tail_ = std::max (0.0, tail_ - fade_); if (++at_ >= length_) at_ = 0;
        }
    private:
        // The take is over. When it goes round at once, what is still being played is laid over its beginning; when it stops, its end is faded.
        void end (Memory& m, bool round) noexcept
        {
            takes_ = false; at_ = 0; run_ = round ? 1.0 : 0.0; tail_ = round ? 1.0 : 0.0; if (round) return;
            const int n = std::min (length_, (int) (1.0 / fade_)); for (int i = 0; i < n; ++i) for (int c = 0; c < 2; ++c) m.cell (c, length_ - 1 - i) *= (float) (i * fade_);
        }
        int most_ = 48000, length_ = 0, at_ = 0, have_ = 0, wish_ = 0, asked_ = 0; bool takes_ = false; double run_ = 0.0, enter_ = 0.0, over_ = 0.0, tail_ = 0.0, fade_ = 0.01; dsp::OnePole dark_[2];
    };

    void setup() override
    {
        const double fs = sampleRate(); memory_.prepare (kTake * fs + 64.0); for (auto* h : { &quarter_, &eighth_ }) h->prepare (fs);
        for (int c = 0; c < 2; ++c) { buckets_[c].prepare (fs); reel_[c].prepare (fs); cheap_[c].prepare (fs); keep_[c].set (fs, 95.0); body_[c].set (fs, 420.0); wall_[c].set (fs, 5200.0); far_[c].set (fs, 2300.0); }
        for (int c = 0; c < 2; ++c) { crisp_[c].highShelf (fs, 3200.0, 0.6, 2.8); light_[c].lowShelf (fs, 190.0, 0.6, -3.6); } bright_.highShelf (fs, 2600.0, 0.6, 3.5); warm_.set (fs, 2100.0); rounds_.prepare (fs); hand_.prepare (fs); kind_.prepare (fs); warble_.prepare (fs, 5.1); warble_.set (0.16, true); drift_.prepare (fs, 0.7); drift_.set (0.035, true);
        for (auto* g : { &again_, &dry_, &wet_, &dotted_ }) g->prepare (fs, 14.0); deep_.prepare (fs, 120.0); second_ = 1.0 / fs; quick_ = 1.0 / (0.012 * fs);
    }
    void clear() noexcept override { forget(); rounds_.clear(); entry_ = 1.0; turn_ = swim_ = 0.0; shown_.store (0.0f, std::memory_order_relaxed); }
    void forget() noexcept
    {
        memory_.empty(); for (int c = 0; c < 2; ++c) { buckets_[c].clear(); reel_[c].clear(); cheap_[c].clear(); for (auto* f : { &keep_[c], &body_[c], &wall_[c], &far_[c] }) f->reset(); }
        for (int c = 0; c < 2; ++c) { crisp_[c].reset(); light_[c].reset(); } bright_.reset(); warm_.reset(); hand_.clear(); warble_.clear(); drift_.clear();
    }
    void update (bool now) noexcept override
    {
        kind_.to (choice (type), now); rounds_.ask (choice (type) == looper ? choice (transport) : 0);
        const double x = share (levelP); dry_.to (on (killDry) ? 0.0 : share (directP), now); wet_.to (1.60 * std::pow (x, 1.4), now); lay (now);
    }
    void lay (bool now) noexcept
    {
        const int k = kind_.value(), s = choice (subdivision); const double fs = sampleRate(), t = 0.001 * milliseconds (k) * fs;
        // The dotted eighth is three quarters of the quarter. With both, the quarter goes round and the eighth falls in between.
        const double main = s == 1 ? 0.75 * t : t, other = 0.75 * t; quarter_.to (main - 1.0, now); eighth_.to (other - 1.0, now); long_ = (int) main; short_ = s == 2 ? (int) other : long_;
        if (now) { piece_[0].begin (long_, 0); piece_[1].begin (short_, short_ / 2); } for (auto& b : buckets_) b.clock (main / fs);
        again_.to (loop (k), now); swims (main / fs, now); dotted_.to (s == 2 ? 0.85 : 0.0, now);
    }
    // Every pass bends a repeat by 8 cents once more. The passes only add up when the sway stands at about the same place each time, so its pace follows the time.
    void swims (double seconds, bool now) noexcept { const double hz = seconds < 0.33 ? 0.57 : seconds < 0.62 ? 0.19 / seconds : 0.95 * std::max (1.0, std::floor (0.7 * seconds + 0.5)) / seconds; pace_ = hz / sampleRate(); deep_.to (0.00463 / (2.0 * kPi * hz) * sampleRate(), now); }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            const int before = kind_.value(); const double open = kind_.next(); if (kind_.value() != before) { forget(); if (before == looper || kind_.value() == looper) rounds_.clear(); lay (true); entry_ = 0.0; }
            const int k = kind_.value(); const double g = again_.next(), d = dry_.next(), w = open * wet_.next(), two = dotted_.next(); entry_ = std::min (1.0, entry_ + quick_);
            const double x[2] { entry_ * l[i], entry_ * r[i] }; double heard[2] {}, next[2] {};
            turn_ += second_; if (turn_ >= 1000.0) turn_ -= 1000.0;
            quarter_.step(); eighth_.step();
            const auto sine = [&] (double hz, double turn) { return std::sin (2.0 * kPi * (hz * turn_ + turn)); };    // hz: a whole number of turns in 1000 s
            switch (k)
            {
                case looper: rounds_.step (memory_, x[0], x[1], heard); break;
                case clean:
                {
                    const double hold = 1.0 - 0.38 * hand_.next (l[i], r[i]);
                    for (int c = 0; c < 2; ++c)
                    {
                        const double still = quarter_.read (memory_, c, 0.0), side = 0.010 * fs + 0.0030 * fs * sine (0.330, 0.25 * c), sway = quarter_.read (memory_, c, side) + two * eighth_.read (memory_, c, side);
                        heard[c] = hold * (1.07 * crisp_[c].process (light_[c].process (still + two * eighth_.read (memory_, c, 0.0))) + 0.31 * (sway - body_[c].low (sway))); next[c] = x[c] + loopLimit (g * keep_[c].high (still));
                    }
                    break;
                }
                case dynamic:
                {
                    const double away = hand_.next (l[i], r[i]), hold = std::exp (-1.75 * away);
                    for (int c = 0; c < 2; ++c) { const double still = quarter_.read (memory_, c, 0.0), y = still + two * eighth_.read (memory_, c, 0.0); heard[c] = 1.12 * hold * (y - 0.92 * away * body_[c].low (y)); next[c] = x[c] + loopLimit (g * keep_[c].high (still)); }
                    break;
                }
                case analog:
                    for (int c = 0; c < 2; ++c) { const double y = quarter_.read (memory_, c, 0.0); heard[c] = 0.96 * buckets_[c].open (y + two * eighth_.read (memory_, c, 0.0)); next[c] = loopLimit (buckets_[c].fill (x[c] + g * y)); }
                    break;
                case tape:
                {
                    const double sway = fs * (0.00102 + 0.00030 * sine (1.150, 0.0) + 0.00007 * sine (6.900, 0.11) + 0.00060 * warble_.next());
                    for (int c = 0; c < 2; ++c) { const double y = quarter_.read (memory_, c, sway); heard[c] = y + two * eighth_.read (memory_, c, sway); next[c] = loopLimit (reel_[c].process (x[c] + g * y)); }
                    break;
                }
                case lofi:
                {
                    const double off = drift_.next();
                    for (int c = 0; c < 2; ++c) { const double y = quarter_.read (memory_, c, 0.0); heard[c] = 1.15 * (y + two * eighth_.read (memory_, c, 0.0)); next[c] = loopLimit (cheap_[c].process (x[c] + g * y, c == 0 ? off : -0.6 * off)); }
                    break;
                }
                case modulated:
                {
                    swim_ += pace_; if (swim_ >= 1.0) swim_ -= 1.0;
                    const double s = deep_.next() * std::sin (2.0 * kPi * swim_), wide = 0.0034 * fs; double y[2];
                    for (int c = 0; c < 2; ++c) y[c] = quarter_.read (memory_, c, wide + (c == 0 ? s : -s));
                    for (int c = 0; c < 2; ++c) { heard[c] = 0.86 * y[c] + 0.50 * quarter_.read (memory_, 1 - c, wide + 0.0071 * fs + (c == 0 ? -0.7 * s : 0.7 * s)) + two * eighth_.read (memory_, c, wide + (c == 0 ? s : -s)); next[c] = x[c] + loopLimit (g * keep_[c].high (0.84 * y[c] + 0.16 * y[1 - c])); }
                    break;
                }
                case pingpong:
                {
                    const double a = quarter_.read (memory_, 0, 0.0), b = quarter_.read (memory_, 1, 0.0), ea = two * eighth_.read (memory_, 0, 0.0), eb = two * eighth_.read (memory_, 1, 0.0), left = a + eb, right = b + ea;
                    heard[0] = 1.20 * bright_.process (left - 0.50 * body_[0].low (left)); heard[1] = 1.50 * warm_.low (right); next[0] = 1.35 * 0.5 * (x[0] + x[1]) + loopLimit (g * keep_[0].high (b)); next[1] = loopLimit (g * a);
                    break;
                }
                case slap:
                {
                    static constexpr double at[2][5] { { 0.0067, 0.0113, 0.0179, 0.0263, 0.0381 }, { 0.0053, 0.0131, 0.0199, 0.0241, 0.0427 } }, loud[2][5] { { 0.52, -0.40, 0.42, 0.30, -0.26 }, { -0.48, 0.44, 0.34, -0.34, 0.24 } };
                    for (int c = 0; c < 2; ++c)
                    {
                        const double y = quarter_.read (memory_, c, 0.0); double close = 0.0, late = 0.0; for (int v = 0; v < 5; ++v) (v < 2 ? close : late) += loud[c][v] * quarter_.read (memory_, (c + v) & 1, std::round (at[c][v] * fs));
                        heard[c] = 0.70 * (0.92 * y + two * eighth_.read (memory_, c, 0.0) + wall_[c].low (close) + 1.35 * far_[c].low (late)); next[c] = x[c] + loopLimit (g * keep_[c].high (y));
                    }
                    break;
                }
                case reverse:
                {
                    piece_[0].step (long_, quick_); piece_[1].step (short_, quick_); const double a = piece_[0].window(), b = piece_[1].window();
                    for (int c = 0; c < 2; ++c) { const double p = a * piece_[0].read (memory_, c), q = b * piece_[1].read (memory_, c); heard[c] = 1.35 * ((c == 0 ? 1.15 : 0.75) * p + (c == 0 ? 0.75 : 1.15) * q); next[c] = x[c] + loopLimit (g * keep_[c].high (p + q)); }
                    break;
                }
                default: break;
            }
            if (k != looper) memory_.write (next[0], next[1]);
            l[i] = (float) (d * l[i] + w * heard[0]); r[i] = (float) (d * r[i] + w * heard[1]);
        }
        shown_.store (kind_.value() == looper ? (float) (rounds_.length() / fs) : 0.0f, std::memory_order_relaxed);
    }

    Memory memory_; Head quarter_, eighth_; Hand hand_; Buckets buckets_[2]; Reel reel_[2]; Cheap cheap_[2]; Piece piece_[2]; Rounds rounds_; Dip kind_; boutique::Wander warble_ { 0x9B05688Cu }, drift_ { 0x510E527Fu };
    dsp::OnePole keep_[2], body_[2], wall_[2], far_[2], warm_; dsp::Biquad bright_, crisp_[2], light_[2]; Glide again_, dry_, wet_, dotted_, deep_;
    double second_ = 0.0, quick_ = 0.0, turn_ = 0.0, swim_ = 0.0, pace_ = 0.0, entry_ = 1.0; int long_ = 1000, short_ = 1000; std::atomic<float> shown_ { 0.0f };
};
} // namespace

void addQuickReturn (Registry& r)
{
    EffectInfo i;
    i.id = "delay.quick-return"; i.name = "Quick Return"; i.reference = "TC Electronic Flashback Delay";
    i.note = "Delay, Feedback, Delay Level, the nine delay types and the looper of the selector, and the switch for quarters, dotted eighths or both. Kept as printed: 20 to 7000 ms, 300 ms at most on Slap, dry sound that always passes unless Kill Dry takes it out, 40 s of loop, on Reverse with Feedback down only the reversed sound. "
             "What a type is meant to be follows the maker's descriptions; how it does it is ours: the crisp voice of 2290 that steps back by 4 dB while you play, with a faint movement behind it, the thin echo of Dynamic that opens when you stop, repeats that swim further on Modulated, a bright and a warm side on Ping Pong, the small tiled room behind Slap, overlapping pieces on Reverse, older layers of the loop that step back. "
             "TonePrint, a place for settings from a computer, holds none here. Note and Direct Level are added; the loop is not stored with the preset.";
    i.params = {
        timeParam ("time", "Delay", 20.0, 7000.0, 460.0, 0.33), feedbackParam (32.0), percentParam ("level", "Delay Level", 40.0), choiceParam ("type", "Delay Type", { "2290", "Analog", "Tape", "LoFi", "Dynamic", "Modulated", "Ping Pong", "Slap", "Reverse", "Looper" }, 0),
        choiceParam ("subdivision", "Subdivision", { "1/4", "1/8D", "1/4 + 1/8D" }, 0), choiceParam ("transport", "Looper", { "Stop", "Record", "Play", "Overdub" }, 0), switchParam ("killdry", "Kill Dry", false), noteParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<QuickReturn> (r, i);
}
} // namespace mr::delay
