#pragma once
// The digital machines of Clock Tower: Digital, Dual, Pattern, Reverse, Ice, Duck, Swell, Trem, Filter.
#include "TowerParts.h"

namespace mr::delay::tower
{
// A pair of lines with the common voice in the loop; most machines begin with it.
struct Pair
{
    Line line[2]; FadeTap tap[2]; Voice voice[2]; Sway sway; Glide back, wet; double fs = 48000.0;
    void setup (double rate) { fs = rate; for (int c = 0; c < 2; ++c) { line[c].prepare (kRoom * fs); tap[c].prepare (fs); voice[c].prepare (fs, c); } sway.prepare (fs); back.prepare (fs, 15.0); wet.prepare (fs, 10.0); }
    void clear() noexcept { for (int c = 0; c < 2; ++c) { line[c].clear(); voice[c].clear(); } sway.clear(); }
    void aim (const Hands& h, bool now, bool filtered = true) noexcept { for (int c = 0; c < 2; ++c) { tap[c].to (std::max (h.seconds * fs, 40.0), now); voice[c].set (h, now, filtered); } sway.set (h, now); back.to (around (h), now); wet.to (h.wet, now); }
    double level() noexcept { return wet.next() * voice[0].height(); }
    double read (size_t c) noexcept { return tap[c].read (line[c], sway.at (c)); }
    void write (size_t c, double x) noexcept { line[c].write (loopLimit (x)); }
};

// Digital. "Voiced": a trace more presence and a rounded top, once, behind the line. Repeat Dynamics turns the loop into
// an expander: the quieter a repeat is, the more of it is taken, so a long row of echoes ends sooner than it began.
class Digital final : public Work
{
public:
    void setup (double fs) override { p_.setup (fs); for (auto& f : near_) f.prepare (fs); on_.prepare (fs, 20.0); fall_ = std::exp (-1.0 / (0.060 * fs)); ease_ = 1.0 - std::exp (-1.0 / (0.012 * fs)); }
    void clear() noexcept override { p_.clear(); for (auto& f : near_) f.clear(); high_ = 0.0; hand_ = 1.0; }
    void aim (const Hands& h, bool now) noexcept override { p_.aim (h, now); on_.to (h.dynamics && ! h.hold ? 1.0 : 0.0, now); for (auto& f : near_) f.set (1.6, now); tail_ = loopTail (h.seconds, around (h)); }
    void run (const double (*in)[2], double (*out)[2], int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            p_.sway.s.next(); const double back = p_.back.next(), wet = p_.level(), on = on_.next(); double e[2] { p_.read (0), p_.read (1) };
            high_ = std::max ({ std::abs (e[0]), std::abs (e[1]), high_ * fall_ }); const double want = high_ >= kFrom ? 1.0 : std::pow (std::max (high_, 1.0e-6) / kFrom, 0.55); hand_ += ease_ * (want - hand_); const double hand = 1.0 + on * (hand_ - 1.0);
            for (size_t c = 0; c < 2; ++c) { const double y = p_.voice[c].process (e[c]); p_.write (c, in[i][c] + back * hand * y); out[i][c] = wet * near_[c].process (y); }
        }
        shown_ = 20.0 * std::log10 (std::max (1.0e-4, 1.0 + on_.value() * (hand_ - 1.0)));
    }
    double tail() const noexcept override { return tail_; }
    double opens() const noexcept override { return shown_; }

private:
    static constexpr double kFrom = 0.10;            // -20 dBFS
    Pair p_; std::array<Shelf, 2> near_ { Shelf { Shelf::Kind::high, 2600.0 }, Shelf { Shelf::Kind::high, 2600.0 } }; Glide on_; double tail_ = 1.0, high_ = 0.0, hand_ = 1.0, fall_ = 0.99, ease_ = 0.01, shown_ = 0.0;
};

// Dual. Two whole delays. Series: the second takes what the first one gives. Parallel: each takes the input and has a side to itself.
class Dual final : public Work
{
public:
    void setup (double fs) override { for (auto& p : d_) p.setup (fs); side_.prepare (fs, 20.0); }
    void clear() noexcept override { for (auto& p : d_) p.clear(); }
    void aim (const Hands& h, bool now) noexcept override
    {
        d_[0].aim (h, now); Hands second = h; second.seconds = h.seconds * h.ratio2; while (second.seconds > 2.5) second.seconds *= 0.5; while (second.seconds < 0.002) second.seconds *= 2.0;
        if (h.repeats2 >= 0.0) second.repeats = h.repeats2; second.wet = h.wet2; second.speed = std::min (1.0, h.speed * 0.94 + 0.03); d_[1].aim (second, now); side_.to (h.parallel ? 1.0 : 0.0, now);
        tail_ = loopTail (h.seconds, around (h)) + loopTail (second.seconds, around (second));
    }
    void run (const double (*in)[2], double (*out)[2], int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double side = side_.next(), mono = 0.5 * (in[i][0] + in[i][1]); for (auto& p : d_) p.sway.s.next(); const double b1 = d_[0].back.next(), b2 = d_[1].back.next(), w1 = d_[0].level(), w2 = d_[1].level();
            for (size_t c = 0; c < 2; ++c)
            {
                const double x = in[i][c] + side * (mono - in[i][c]), a = d_[0].voice[c].process (d_[0].read (c)), b = d_[1].voice[c].process (d_[1].read (c)); d_[0].write (c, x + b1 * a); d_[1].write (c, (1.0 - side) * a + side * x + b2 * b);
                // One side each: the first delay to the left, the second to the right.
                out[i][c] = w1 * a * (c == 0 ? 1.0 : 1.0 - side) + w2 * b * (c == 0 ? 1.0 - side : 1.0);
            }
        }
    }
    double tail() const noexcept override { return std::min (tail_, kLongestTail); }

private:
    Pair d_[2]; Glide side_; double tail_ = 1.0;
};

// Pattern. Sixteen rhythms of up to twelve places on one line; the last place goes round. The places are our own.
class Pattern final : public Work
{
public:
    static constexpr int kMost = 12; struct Place { double at, tall, side; };
    void setup (double fs) override { p_.setup (fs); step_ = 1.0 / (0.030 * fs); }
    void clear() noexcept override { p_.clear(); }
    void aim (const Hands& h, bool now) noexcept override { p_.aim (h, now); want_ = h.pattern; time_ = h.seconds * p_.fs; tail_ = loopTail (h.seconds, around (h)); if (now) { lay (now_); fade_ = 1.0; asked_[0] = want_; asked_[1] = time_; } }
    void run (const double (*in)[2], double (*out)[2], int n) noexcept override
    {
        if (fade_ >= 1.0 && (asked_[0] != want_ || asked_[1] != time_)) { std::swap (now_, old_); lay (now_); asked_[0] = want_; asked_[1] = time_; fade_ = 0.0; }
        for (int i = 0; i < n; ++i)
        {
            p_.sway.s.next(); const double back = p_.back.next(), wet = p_.level(); double y[2] {}; const double w = fade_ * fade_ * (3.0 - 2.0 * fade_);
            for (int k = 0; k < kMost; ++k) add (now_[k], w, y); if (fade_ < 1.0) { for (int k = 0; k < kMost; ++k) add (old_[k], 1.0 - w, y); fade_ = std::min (1.0, fade_ + step_); }
            // The voice works on the round; the places before it are heard as they were written.
            for (size_t c = 0; c < 2; ++c) { p_.write (c, p_.voice[c].process (in[i][c] + back * p_.read (c))); out[i][c] = wet * y[c]; }
        }
    }
    double tail() const noexcept override { return tail_; }

private:
    struct Tap { double at = 40.0, l = 0.0, r = 0.0; };
    void add (const Tap& t, double w, double* y) const noexcept { if (t.l == 0.0 && t.r == 0.0) return; y[0] += w * t.l * p_.line[0].read (t.at + p_.sway.at (0)); y[1] += w * t.r * p_.line[1].read (t.at + p_.sway.at (1)); }
    void lay (std::array<Tap, kMost>& to) const noexcept
    {
        static constexpr Place row[16][kMost] {
            { { 0.75, 0.85, -0.3 }, { 1.0, 0.75, 0.3 } },                                                                             // dotted against straight
            { { 0.5, 0.65, -0.4 }, { 1.0, 0.95, 0.2 } },
            { { 1.0 / 3, 0.75, -0.6 }, { 2.0 / 3, 0.75, 0.6 }, { 1.0, 0.8, 0 } },                                                     // triplets
            { { 0.25, 0.8, -0.6 }, { 0.5, 0.55, 0.3 }, { 0.75, 0.7, 0.6 }, { 1.0, 0.7, -0.2 } },
            { { 0.375, 0.8, -0.5 }, { 0.75, 0.75, 0.5 }, { 1.0, 0.7, 0 } },                                                           // three, three, two
            { { 0.25, 0.8, 0.5 }, { 1.0, 0.9, -0.3 } },
            { { 0.5, 0.6, -0.5 }, { 0.75, 0.9, 0.5 }, { 1.0, 0.6, 0 } },                                                              // gallop
            { { 2.0 / 3, 0.75, -0.4 }, { 1.0, 0.95, 0.4 } },                                                                          // shuffle
            { { 0.236, 0.65, -0.7 }, { 0.382, 0.7, 0.7 }, { 0.618, 0.8, -0.3 }, { 1.0, 0.6, 0.3 } },                                  // golden section
            { { 0.125, 0.18, -0.8 }, { 0.25, 0.26, 0.8 }, { 0.375, 0.34, -0.6 }, { 0.5, 0.43, 0.6 }, { 0.625, 0.52, -0.4 }, { 0.75, 0.61, 0.4 }, { 0.875, 0.7, -0.2 }, { 1.0, 0.8, 0.2 } },     // louder and louder
            { { 0.125, 0.8, 0.2 }, { 0.25, 0.7, -0.2 }, { 0.375, 0.61, 0.4 }, { 0.5, 0.52, -0.4 }, { 0.625, 0.43, 0.6 }, { 0.75, 0.34, -0.6 }, { 0.875, 0.26, 0.8 }, { 1.0, 0.18, -0.8 } },
            { { 0.5, 0.75, -0.6 }, { 0.75, 0.7, 0.6 }, { 0.875, 0.65, -0.6 }, { 0.9375, 0.6, 0.6 }, { 1.0, 0.7, 0 } },                 // faster and faster
            { { 0.0625, 0.65, 0.6 }, { 0.125, 0.65, -0.6 }, { 0.25, 0.7, 0.6 }, { 0.5, 0.7, -0.6 }, { 1.0, 0.75, 0 } },                // slower and slower
            { { 0.25, 0.8, -1.0 }, { 0.5, 0.75, 1.0 }, { 0.75, 0.7, -1.0 }, { 1.0, 0.65, 1.0 } },                                     // from side to side
            { { 0.1875, 0.7, -0.6 }, { 0.375, 0.7, 0.6 }, { 0.625, 0.65, -0.4 }, { 0.8125, 0.65, 0.4 }, { 1.0, 0.55, 0 } },            // five in sixteen
            { { 0.083, 0.56, -0.7 }, { 0.131, 0.50, 0.8 }, { 0.197, 0.46, -0.2 }, { 0.263, 0.44, 0.4 }, { 0.347, 0.40, -0.9 }, { 0.419, 0.37, 0.9 }, { 0.503, 0.34, 0.1 }, { 0.587, 0.31, -0.5 }, { 0.683, 0.28, 0.6 }, { 0.787, 0.26, -0.3 }, { 0.881, 0.24, 0.3 }, { 1.0, 0.22, 0 } } };   // first walls of a room
        const auto& r = row[(size_t) std::clamp (want_, 0, 15)];
        for (int k = 0; k < kMost; ++k) { const auto& q = r[k]; to[(size_t) k] = { std::max (40.0, std::round (q.at * time_)), q.tall * std::min (1.0, 1.0 - q.side), q.tall * std::min (1.0, 1.0 + q.side) }; }
    }
    Pair p_; std::array<Tap, kMost> now_ {}, old_ {}; int want_ = 0; double asked_[2] {}, time_ = 20000.0, fade_ = 1.0, step_ = 0.001, tail_ = 1.0;
};

// Reverse. What was played during one Time is played back from its end. A phrase that begins after a rest sets the grid,
// so its last note comes first. The repeats are made behind that, on a line of their own: they all run backwards.
//   in > store > reader that walks away from the pen > (+ feedback) > voice > line > back
class Reverse final : public Work
{
public:
    void setup (double fs) override { p_.setup (fs); for (auto& s : store_) s.prepare (2.0 * 2.5 * fs + 0.05 * fs); fall_ = std::exp (-1.0 / (0.080 * fs)); }
    void clear() noexcept override { p_.clear(); for (auto& s : store_) s.clear(); for (auto& r : reader_) r = {}; left_ = 0; high_ = 0.0; }
    void aim (const Hands& h, bool now) noexcept override { p_.aim (h, now); length_ = (int) std::max (0.02 * p_.fs, h.seconds * p_.fs); tail_ = 2.0 * h.seconds + loopTail (h.seconds, around (h)); }
    void run (const double (*in)[2], double (*out)[2], int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            p_.sway.s.next(); const double back = p_.back.next(), wet = p_.level(), loud = std::max (std::abs (in[i][0]), std::abs (in[i][1]));
            // Played after it was quiet: the stretch begins here and is turned round one Time later.
            if (loud > 0.006 && high_ < 0.0016) left_ = length_; high_ = std::max (loud, high_ * fall_);
            for (size_t c = 0; c < 2; ++c) store_[c].write (in[i][c]);
            if (--left_ <= 0) { left_ = length_; turn_ ^= 1; reader_[(size_t) turn_] = { 18.0, (double) length_, 0.0 }; }
            double e[2] {}; const double lap = std::min (0.010 * p_.fs, 0.2 * length_);
            for (auto& r : reader_) { if (r.life <= 0.0) continue; const double x = std::min ({ 1.0, r.age / lap, r.life / lap }), g = x * x * (3.0 - 2.0 * x); for (size_t c = 0; c < 2; ++c) e[c] += g * store_[c].read (r.far + p_.sway.s.depth() + p_.sway.at (c)); r.far += 2.0; r.age += 1.0; r.life -= 1.0; }
            for (size_t c = 0; c < 2; ++c) { const double y = p_.voice[c].process (e[c] + back * p_.read (c)); p_.write (c, y); out[i][c] = wet * y; }
        }
    }
    double tail() const noexcept override { return std::min (tail_, kLongestTail); }

private:
    struct Reader { double far = 18.0, life = 0.0, age = 0.0; };
    Pair p_; Line store_[2]; std::array<Reader, 2> reader_; int left_ = 0, length_ = 20000, turn_ = 0; double fall_ = 0.99, high_ = 0.0, tail_ = 1.0;
};

// Ice. Behind the line the echo is cut into slices, an eighth, a quarter or a half of Time long. A slice is played at the
// speed of its interval, and one that is over before its place is filled begins again: up an octave it is heard twice.
// Every other slice leans to the other side. Blend is on the line, so each round is cut and shifted again.
class Ice final : public Work
{
public:
    void setup (double fs) override { p_.setup (fs); for (int c = 0; c < 2; ++c) { thin_[c].prepare (4.0 * fs); } blend_.prepare (fs, 20.0); held_.prepare (fs, 20.0); }
    void clear() noexcept override { p_.clear(); for (int c = 0; c < 2; ++c) { thin_[c].clear(); edge_[c].clear(); } for (auto& v : voice_) v = {}; slot_ = 0.0; lean_ = 0.0; which_ = 0; }
    // Thirty steps, as on page 12 of the manual: an octave down to two up, with quarter and eighth tones around the note itself.
    static double semitones (int i) noexcept { return i <= 11 ? i - 12.0 : i <= 13 ? 0.25 * i - 3.5 : i <= 15 ? 0.25 * i - 3.25 : i <= 27 ? i - 15.0 : i == 28 ? 19.0 : 24.0; }
    void aim (const Hands& h, bool now) noexcept override
    {
        p_.aim (h, now); constexpr double part[3] { 0.125, 0.25, 0.5 }; time_ = std::max (h.seconds * p_.fs, 60.0); length_ = std::clamp (part[h.slice] * h.seconds, 0.030, 1.2) * p_.fs; speed_ = std::exp2 (semitones (h.interval) / 12.0);
        for (auto& e : edge_) e.set (p_.fs, std::min (17000.0, 0.42 * p_.fs / std::max (1.0, speed_))); blend_.to (h.blend, now); held_.to (h.hold ? 1.0 : 0.0, now); tail_ = loopTail (h.seconds + length_ / p_.fs, around (h));
    }
    void run (const double (*in)[2], double (*out)[2], int n) noexcept override
    {
        const double lap = 0.007 * p_.fs;
        for (int i = 0; i < n; ++i)
        {
            p_.sway.s.next(); const double back = p_.back.next(), wet = p_.level(), b = blend_.next(), held = held_.next();
            if ((slot_ -= 1.0) <= 0.0) { slot_ += length_; start (true); }
            double ice[2] {};
            for (auto& v : voice_)
            {
                if (v.gain <= 0.0 && v.way <= 0.0) continue; v.gain = std::clamp (v.gain + v.way / lap, 0.0, 1.0); const double g = std::sin (0.5 * kPi * v.gain);
                for (size_t c = 0; c < 2; ++c) ice[c] += g * (c == 0 ? v.left : v.right) * thin_[c].read (v.far + p_.sway.at (c)); v.far += 1.0 - speed_; v.gone += speed_;
                if (v.way > 0.0 && v.gone >= length_ - lap * speed_) { start (false); }
            }
            const double even = 1.0 / std::sqrt ((1.0 - b) * (1.0 - b) + b * b);
            for (size_t c = 0; c < 2; ++c) { // Held, the loop goes round as it is, or it would climb out of hearing.
                const double e = p_.read (c), y = p_.voice[c].process ((1.0 - b) * e + b * ice[c]), x = in[i][c] + back * (y + held * (e - y)); p_.write (c, x); thin_[c].write (edge_[c].process (loopLimit (x))); out[i][c] = wet * even * y; }
        }
    }
    double tail() const noexcept override { return std::min (tail_, kLongestTail); }

private:
    struct Cutting { double far = 100.0, gone = 0.0, gain = 0.0, way = 0.0, left = 1.0, right = 1.0; };
    void start (bool slice) noexcept
    {
        const Cutting old = voice_[(size_t) which_]; if (slice) lean_ = lean_ > 0.0 ? -1.0 : 1.0; for (auto& v : voice_) v.way = -1.0; which_ = (which_ + 1) % 3;
        // How old the beginning of the slice is by now. A new slice begins one length before what the plain echo plays.
        begun_ = slice ? time_ + length_ : begun_; auto& v = voice_[(size_t) which_]; v = {}; v.far = std::max (24.0 + 0.004 * p_.fs, begun_ + (slice ? 0.0 : since())); v.way = 1.0; v.left = lean_ > 0.0 ? 1.0 : 0.62; v.right = lean_ > 0.0 ? 0.62 : 1.0; (void) old; if (slice) slotLength_ = length_;
    }
    double since() const noexcept { return slotLength_ - slot_; }
    Pair p_; Line thin_[2]; Steep edge_[2]; Glide blend_, held_; std::array<Cutting, 3> voice_; double slot_ = 0.0, slotLength_ = 0.0, begun_ = 0.0, lean_ = 0.0, time_ = 20000.0, length_ = 5000.0, speed_ = 2.0, tail_ = 1.0; int which_ = 0;
};

// Duck. A listener on the dry sound turns the echoes down while somebody plays. Gate also closes the loop meanwhile.
class Duck final : public Work
{
public:
    void setup (double fs) override { p_.setup (fs); fs_ = fs; fall_ = std::exp (-1.0 / (0.018 * fs)); down_ = 1.0 - std::exp (-1.0 / (0.0035 * fs)); gate_.prepare (fs, 20.0); }
    void clear() noexcept override { p_.clear(); level_ = taken_ = 0.0; }
    void aim (const Hands& h, bool now) noexcept override { p_.aim (h, now); from_ = -8.0 - 50.0 * h.sense; ratio_ = 0.55 + 0.75 * h.sense; up_ = 1.0 - std::exp (-1.0 / (0.6 * std::max (0.01, h.release) * fs_)); gate_.to (h.gate ? 1.0 : 0.0, now); tail_ = loopTail (h.seconds, around (h)); hold_ = h.hold; }
    void run (const double (*in)[2], double (*out)[2], int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            p_.sway.s.next(); const double back = p_.back.next(), wet = p_.level(), gate = gate_.next();
            level_ = std::max ({ std::abs (in[i][0]), std::abs (in[i][1]), level_ * fall_ }); if ((i & 3) == 0) want_ = std::clamp (ratio_ * (20.0 * std::log10 (std::max (level_, 1.0e-6)) - from_), 0.0, 42.0);
            taken_ += (want_ > taken_ ? down_ : up_) * (want_ - taken_); const double g = std::exp (-0.115129254650 * taken_), loop = hold_ ? 1.0 : 1.0 - gate * std::min (1.0, taken_ / 9.0);
            for (size_t c = 0; c < 2; ++c) { const double y = p_.voice[c].process (p_.read (c)); p_.write (c, in[i][c] + back * loop * y); out[i][c] = wet * g * y; }
        }
    }
    double tail() const noexcept override { return tail_; }
    double takesAway() const noexcept override { return taken_; }

private:
    Pair p_; Glide gate_; double fs_ = 48000.0, level_ = 0.0, taken_ = 0.0, want_ = 0.0, from_ = -30.0, ratio_ = 1.0, fall_ = 0.99, down_ = 0.1, up_ = 0.001, tail_ = 1.0; bool hold_ = false;
};

// Swell. The input of the delay opens anew with every note, as if a hand lay on the volume of the guitar.
class SwellIn final : public Work
{
public:
    void setup (double fs) override { p_.setup (fs); fs_ = fs; hears_.prepare (fs); hears_.set (-46.0); shut_ = 1.0 / (0.006 * fs); }
    void clear() noexcept override { p_.clear(); hears_.clear(); place_ = 0.0; closing_ = false; }
    void aim (const Hands& h, bool now) noexcept override { p_.aim (h, now); open_ = 1.0 - std::exp (-1.0 / (0.45 * h.rise * fs_)); tail_ = loopTail (h.seconds, around (h)); }
    void run (const double (*in)[2], double (*out)[2], int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            p_.sway.s.next(); const double back = p_.back.next(), wet = p_.level(); if (hears_.step (0.5 * (in[i][0] + in[i][1]))) closing_ = true;
            if (closing_) { place_ -= shut_; if (place_ <= 0.0) { place_ = 0.0; closing_ = false; } } else place_ += open_ * (1.0 - place_);
            const double g = place_ * std::sqrt (place_); for (size_t c = 0; c < 2; ++c) { const double y = p_.voice[c].process (p_.read (c)); p_.write (c, g * in[i][c] + back * y); out[i][c] = wet * y; }
        }
    }
    double tail() const noexcept override { return tail_; }

private:
    Pair p_; Onset hears_; double fs_ = 48000.0, place_ = 0.0, open_ = 0.001, shut_ = 0.01, tail_ = 1.0; bool closing_ = false;
};

// Trem. The echoes pulse in a ratio to the delay time, the dry sound does not.
class Trem final : public Work
{
public:
    void setup (double fs) override { p_.setup (fs); wave_.prepare (fs); deep_.prepare (fs, 20.0); }
    void clear() noexcept override { p_.clear(); wave_.clear(); }
    void aim (const Hands& h, bool now) noexcept override { p_.aim (h, now); wave_.set (h.pace / h.seconds, h.wave, false); deep_.to (h.sweep, now); tail_ = loopTail (h.seconds, around (h)); }
    void run (const double (*in)[2], double (*out)[2], int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            p_.sway.s.next(); const double back = p_.back.next(), wet = p_.level(), deep = deep_.next(), low = 0.5 - 0.5 * wave_.next(), g = 1.0 - deep * low;
            for (size_t c = 0; c < 2; ++c) { const double y = p_.voice[c].process (p_.read (c)); p_.write (c, in[i][c] + back * y); out[i][c] = wet * g * y; }
        }
    }
    double tail() const noexcept override { return tail_; }

private:
    Pair p_; Wave wave_; Glide deep_; double tail_ = 1.0;
};

// Filter. A resonant low-pass that travels in a ratio to the delay time, around the Filter dial. Pre: its place at the
// moment of playing goes into the line and comes back with the echo. Post: it runs over whatever comes out.
class FilterSweep final : public Work
{
public:
    void setup (double fs) override { p_.setup (fs); fs_ = fs; wave_.prepare (fs); for (auto* g : { &deep_, &mid_, &q_, &place_ }) g->prepare (fs, 20.0); }
    void clear() noexcept override { p_.clear(); wave_.clear(); for (auto& s : f_) for (auto& f : s) f.reset(); count_ = 0; }
    void aim (const Hands& h, bool now) noexcept override
    {
        static constexpr int kind[9] { Wave::sine, Wave::sine, Wave::triangle, Wave::triangle, Wave::square, Wave::square, Wave::rampUp, Wave::rampDown, Wave::random };
        p_.aim (h, now, false); wave_.set (h.pace / h.seconds, kind[h.travel], h.travel < 6 && (h.travel & 1) != 0); deep_.to (2.6 * h.sweep, now); mid_.to (std::log2 (120.0) + 6.4 * (1.0 - h.filter), now); q_.to (h.q, now); place_.to (h.after ? 1.0 : 0.0, now); tail_ = loopTail (h.seconds, around (h));
    }
    void run (const double (*in)[2], double (*out)[2], int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            p_.sway.s.next(); const double back = p_.back.next(), wet = p_.level(), octave = mid_.next() + deep_.next() * wave_.next(), q = q_.next(), post = place_.next();
            if (--count_ <= 0) { count_ = 8; const double hz = std::clamp (std::exp2 (octave), 40.0, 16000.0); for (auto& s : f_) for (auto& f : s) f.set (fs_, hz, q); tame_ = 1.0 / std::sqrt (std::max (1.0, 0.6 * q)); }
            for (size_t c = 0; c < 2; ++c)
            {
                const double x = in[i][c], before = post < 1.0 ? x + (1.0 - post) * (tame_ * f_[0][c].process (x).low - x) : x, y = p_.voice[c].process (p_.read (c)); p_.write (c, before + back * y);
                out[i][c] = wet * (post > 0.0 ? y + post * (tame_ * f_[1][c].process (y).low - y) : y);
            }
        }
    }
    double tail() const noexcept override { return tail_; }

private:
    Pair p_; Wave wave_; std::array<std::array<dsp::Svf, 2>, 2> f_; Glide deep_, mid_, q_, place_; double fs_ = 48000.0, tame_ = 1.0, tail_ = 1.0; int count_ = 0;
};
} // namespace mr::delay::tower
