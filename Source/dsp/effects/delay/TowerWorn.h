#pragma once
// The machines of Clock Tower that are worse than numbers on purpose: Lo-Fi, dTape, dBucket.
#include "TowerDigital.h"

namespace mr::delay::tower
{
// Lo-Fi. A line whose clock and word can be turned down to 750 Hz and 4 bits, with nothing in front of it that would keep
// high tones from folding. Its sound is blended with the whole one, goes through one of eight small loudspeakers, and a
// record may lie under it: first the dust that only comes with the repeats, then dust that is always there.
class LoFi final : public Work
{
public:
    void setup (double fs) override { p_.setup (fs); fs_ = fs; for (auto& c : clock_) c.prepare (fs); for (auto* g : { &blend_, &moving_, &still_, &small_ }) g->prepare (fs, 20.0); }
    void clear() noexcept override { p_.clear(); for (auto& c : clock_) c.clear(); for (auto& s : box_) for (auto& b : s) b.reset(); dust_ = dsp::Noise (0x33A17D01u); for (auto& t : tick_) t = {}; rumble_ = air_ = 0.0; high_ = 0.0; rest_ = 0; past_[0].fill (0.0f); past_[1].fill (0.0f); at_ = 0; }
    void aim (const Hands& h, bool now) noexcept override
    {
        p_.aim (h, now); for (auto& c : clock_) c.set (h.bits, std::min (h.rate, 0.98 * fs_), h.rate < 0.98 * fs_); blend_.to (h.lofi, now); moving_.to (std::min (1.0, 2.0 * h.vinyl), now); still_.to (std::max (0.0, 2.0 * h.vinyl - 1.0), now); small_.to (h.shape > 0 ? 1.0 : 0.0, now);
        lag_ = std::min (kPast - 1, (int) std::lround (h.rate < 0.98 * fs_ ? 2.0 + 0.5 * fs_ / h.rate : 2.0)); if (h.shape > 0 && (h.shape != model_ || now)) { model_ = h.shape; build(); } tail_ = loopTail (h.seconds, around (h));
    }
    void run (const double (*in)[2], double (*out)[2], int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            p_.sway.s.next(); const double back = p_.back.next(), wet = p_.level(), b = blend_.next(), moving = moving_.next(), still = still_.next(), small = small_.next(); double e[2];
            rest_ = std::abs (in[i][0]) + std::abs (in[i][1]) > 2.0e-5 ? 0 : std::min (rest_ + 1, 1 << 20); ++at_;
            for (size_t c = 0; c < 2; ++c)
            {
                const double y = p_.voice[c].process (p_.read (c)); clock_[c].fade (rest_ > 4800);
                // The clock stands in the loop. The whole sound waits as long as the steps are late, so that the two blend.
                const double x = loopLimit (in[i][c] + back * y); past_[c][at_ % kPast] = (float) x; const double worn = clock_[c].process (std::clamp (x, -1.0, 1.0)), whole = past_[c][(at_ + kPast - (size_t) lag_) % kPast];
                p_.line[c].write (whole + b * (worn - whole)); e[c] = y;
            }
            if (small > 0.0) for (size_t c = 0; c < 2; ++c) { double v = e[c]; for (auto& q : box_[c]) v = q.process (v); if (model_ >= 4 && model_ != 6) v = v / std::sqrt (1.0 + 1.4 * v * v); e[c] += small * (v - e[c]); }
            high_ = std::max ({ std::abs (e[0]), std::abs (e[1]), high_ * 0.9997 });
            if (moving > 0.0 || still > 0.0) { const double loud = moving * std::min (0.10, 0.6 * high_) + 0.030 * still; double d[2]; dust (d); for (int c = 0; c < 2; ++c) e[c] += loud * d[c]; }
            for (int c = 0; c < 2; ++c) out[i][c] = wet * e[c];
        }
        noisy_ = still_.value() > 0.0;
    }
    double tail() const noexcept override { return noisy_ ? kLongestTail : tail_; }

private:
    static constexpr int kPast = 160;
    struct Tick { double a = 0.0, b = 0.0, turn = 0.0, keep = 0.0, side = 0.0; };
    // Clicks of a scratched record fall at random, each a short ring of its own pitch; under them hiss and the bearing.
    void dust (double* d) noexcept
    {
        d[0] = d[1] = 0.0; const double r = 0.5 + 0.5 * dust_.next(); if (r < 11.0 / fs_) { auto& t = tick_[(size_t) (next_ = (next_ + 1) & 3)]; const double kind = 0.5 + 0.5 * dust_.next(), hz = 900.0 * std::pow (6.0, kind); t.turn = 2.0 * kPi * hz / fs_; t.keep = std::exp (-1.0 / (0.0006 * (1.6 - kind) * fs_)); t.a = 0.0; t.b = 0.35 + 0.9 * std::pow (0.5 + 0.5 * dust_.next(), 3.0); t.side = 0.7 * dust_.next(); }
        for (auto& t : tick_) { if (t.b * t.b + t.a * t.a < 1.0e-10) { t.a = t.b = 0.0; continue; } const double c = 1.0 - 0.5 * t.turn * t.turn, s = t.turn, a = t.keep * (c * t.a + s * t.b), b = t.keep * (c * t.b - s * t.a); t.a = a; t.b = b; d[0] += a * (1.0 - t.side); d[1] += a * (1.0 + t.side); }
        const double w = dust_.next(); air_ += 0.5 * (w - air_); rumble_ += 0.0040 * (dust_.next() - rumble_); for (int c = 0; c < 2; ++c) d[c] += 0.035 * (w - air_) * (c == 0 ? 1.0 : -0.8) + 0.9 * rumble_;
    }
    void build() noexcept
    {
        // low edge, its Q, high edge, its Q, one peak, its Q and dB, another one
        struct Box { double low, ql, high, qh, p1, q1, d1, p2, q2, d2; };
        static constexpr Box box[8] { { 130, 1.1, 4200, 0.9, 380, 1.0, 4, 2300, 1.6, 4 },           // small portable amplifier
            { 330, 1.3, 3100, 1.0, 900, 1.8, 7, 2100, 3.0, 6 },                                    // horn of a wind-up phonograph
            { 240, 1.0, 3600, 0.9, 700, 1.3, 4, 1700, 2.0, 3 },                                    // clock radio of the seventies
            { 480, 1.6, 3500, 1.5, 1400, 2.2, 9, 2700, 3.0, 6 },                                   // megaphone with a battery
            { 260, 0.8, 2700, 0.8, 620, 3.0, 9, 1500, 3.5, 6 },                                    // cone to shout through
            { 420, 1.0, 2400, 1.4, 1000, 2.5, 8, 1900, 4.0, 4 },                                   // old telephone at the ear
            { 300, 1.2, 3400, 1.8, 1100, 1.0, 3, 2900, 3.0, 5 },                                   // mobile telephone
            { 550, 1.4, 2900, 1.2, 1250, 3.5, 10, 2200, 2.0, 4 } };                                // intercom of a house
        const auto& b = box[(size_t) std::clamp (model_ - 1, 0, 7)]; for (auto& s : box_) { s[0].highpass (fs_, b.low, b.ql); s[1].highpass (fs_, 0.7 * b.low, 0.7); s[2].lowpass (fs_, b.high, b.qh); s[3].lowpass (fs_, 1.25 * b.high, 0.7); s[4].peak (fs_, b.p1, b.q1, b.d1); s[5].peak (fs_, b.p2, b.q2, b.d2); }
    }
    Pair p_; std::array<Converter, 2> clock_; std::array<std::array<dsp::Biquad, 6>, 2> box_; Glide blend_, moving_, still_, small_; dsp::Noise dust_; std::array<Tick, 4> tick_; std::array<std::array<float, (size_t) kPast>, 2> past_ {};
    double fs_ = 48000.0, rumble_ = 0.0, air_ = 0.0, high_ = 0.0, tail_ = 1.0; int model_ = 0, next_ = 0, rest_ = 0, lag_ = 2; size_t at_ = 0; bool noisy_ = false;
};

// dTape. A loop of tape under a playback head that slides. The tape is a length: what was written at a place is heard
// when that place comes by, so a slow transport, a turned dial and a crease all bend the pitch by themselves. Recording
// lifts the treble before the tape and playback takes it back, so high notes are the first to fill it. Bias decides how
// much the tape takes and how much treble it keeps.
//   in + repeats > treble up > tape (Bias) > treble down > head: gap and bump (Tape Speed) > wear (Tape Age) > creases (Crinkle) > contour > out, repeats
class TapeWork final : public Work
{
public:
    void setup (double fs) override
    {
        fs_ = fs; for (int c = 0; c < 2; ++c) { track_[c].prepare (2.75 * fs); over_[(size_t) c].setFactor (2); thin_[(size_t) c].prepare (fs); up_[c].set (fs, 3200.0); downs_[c].set (fs, 1280.0); } far_.prepare (fs, 120.0, 1.0); for (auto* g : { &back_, &wet_, &force_, &width_, &loss_ }) g->prepare (fs, 20.0);
    }
    void clear() noexcept override { for (int c = 0; c < 2; ++c) { track_[c].clear(); over_[(size_t) c].reset(); up_[c].reset(); downs_[c].reset(); thin_[(size_t) c].clear(); gap_[(size_t) c].reset(); bump_[(size_t) c].reset(); treble_[(size_t) c].reset(); age_[(size_t) c].reset(); crease_[c].reset(); last_[c] = 0.0; } dice_ = dsp::Noise (0x7A9E10CCu); a_ = 0.1; b_ = 0.37; c_ = 0.71; walk_ = slow_ = slope_ = 0.0; count_ = 0; dip_ = goal_ = 0.0; dipLeft_ = 0; old_ = -1.0; }
    void aim (const Hands& h, bool now) noexcept override
    {
        // Published: 60 to 2500 ms at normal speed, half of that when the tape runs fast.
        const double seconds = h.fast ? std::clamp (h.seconds, 0.030, 1.25) : std::clamp (h.seconds, 0.060, 2.5); far_.to (seconds, now); const double bias = h.grit, off = bias - 0.17;
        back_.to (h.hold ? 1.0 : 1.12 * h.repeats, now); wet_.to (h.wet, now);
        force_.to (dsp::dbToGain (off < 0.0 ? 2.0 * off : 2.6 * off), now);                                                    // a hotter bias pushes the tape
        width_.to (dsp::dbToGain (off <= 0.0 ? 0.0 : -15.0 * off), now);                                                       // and leaves it less room
        const double level = off <= 0.0 ? 0.0 : -8.5 * off; loss_.to (dsp::dbToGain (level), now); for (auto& t : treble_) t.highShelf (fs_, 2600.0, 0.6, off < 0.0 ? -16.0 * off : -11.0 * off);
        for (size_t c = 0; c < 2; ++c) { gap_[c].lowpass (fs_, h.fast ? 9200.0 : 5600.0, h.fast ? 0.72 : 0.64); bump_[c].peak (fs_, h.fast ? 118.0 : 66.0, 0.9, h.fast ? 1.6 : 2.6); thin_[c].set (28.0 * std::pow (14.0, h.contour), h.contour > 0.002, now); }
        age2_.to (std::log2 (h.fast ? 11000.0 : 8500.0) - 3.5 * h.filter, now); if (now) old_ = -1.0;
        crinkle_ = h.speed; wow_ = 0.0095 * h.depth * h.depth; turn_ = h.fast ? 2.0 : 1.0; tail_ = loopTail (seconds, std::min (1.0, 1.12 * h.repeats * dsp::dbToGain (level)));
    }
    void run (const double (*in)[2], double (*out)[2], int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            // The transport: the capstan once around, the idler, the motor, and a walk that never comes back to the same place.
            const double far = far_.next(), back = back_.next(), wet = wet_.next(), force = force_.next(), width = width_.next(), loss = loss_.next();
            a_ += 0.83 * turn_ / fs_; b_ += 5.7 * turn_ / fs_; c_ += 11.9 * turn_ / fs_; for (double* p : { &a_, &b_, &c_ }) if (*p >= 1.0) *p -= 1.0;
            if (--count_ <= 0) { count_ = 32; const double s = 32.0 / fs_; walk_ += 2.4 * s * (-walk_) + 0.9 * std::sqrt (s) * dice_.next(); slope_ = (walk_ - slow_) / 32.0; crease (s); if (age2_.moving() || old_ != age2_.value()) { for (int k = 0; k < 8 && age2_.moving(); ++k) age2_.next(); old_ = age2_.value(); for (auto& f : age_) f.lowpass (fs_, std::exp2 (old_), 0.56); } }
            slow_ += slope_; dip_ += 0.004 * 48000.0 / fs_ * (goal_ - dip_);
            const double error = wow_ * (0.55 * std::sin (2.0 * kPi * a_) + 0.20 * std::sin (2.0 * kPi * b_) + 0.10 * std::sin (2.0 * kPi * c_) + 0.9 * slow_) - 0.02 * crinkle_ * dip_; const double step = (1.0 + error) / fs_;
            for (size_t c = 0; c < 2; ++c)
            {
                track_[c].advance (step); double y = track_[c].play (0, far);
                y -= 0.60 * downs_[c].high (y);                                                          // playback: what was lifted goes down again
                y = age_[c].process (gap_[c].process (y)); y = treble_[c].process (y) * loss;
                // Where the tape is creased it leaves the head for a moment: treble first, then everything.
                crease_[c].set (fs_, 9000.0 * std::pow (0.05, std::min (1.0, dip_))); if (dip_ > 1.0e-4) y = (1.0 - 0.75 * dip_ * dip_) * (y + std::min (1.0, 3.0 * dip_) * (crease_[c].low (y) - y)); else (void) crease_[c].low (y);
                y = thin_[c].process (y); const double x = in[i][c] + back * y; const double lifted = x + 1.5 * up_[c].high (x);
                const double k = 1.0 / width; const double m = over_[c].process (force * lifted, [k] (double v) { const double u = std::abs (0.8 * k * v); return v / std::pow (1.0 + std::pow (u, 1.8), 1.0 / 1.8); }); last_[c] = std::abs (m) < 1.0e-20 ? 0.0 : m;
                track_[c].record (last_[c] / force); out[i][c] = wet * bump_[c].process (y);
            }
        }
    }
    double tail() const noexcept override { return tail_; }

private:
    // Creases, splices and dirt come at random, more and deeper with the dial.
    void crease (double s) noexcept
    {
        if (dipLeft_ > 0) { if (--dipLeft_ == 0) goal_ = 0.0; return; }
        if (crinkle_ > 0.0 && 0.5 + 0.5 * dice_.next() < s * (0.5 + 6.5 * crinkle_) * turn_) { const double deep = 0.5 + 0.5 * dice_.next(), wide = 0.5 + 0.5 * dice_.next(); goal_ = crinkle_ * (0.25 + 0.75 * deep * deep); dipLeft_ = 1 + (int) ((0.012 + 0.075 * wide) / (s * turn_)); }
    }
    Track track_[2]; TimeGlide far_; Glide back_, wet_, force_, width_, loss_, age2_; std::array<dsp::Oversampler, 2> over_; dsp::OnePole up_[2], downs_[2], crease_[2]; std::array<dsp::Biquad, 2> gap_, bump_, treble_, age_; std::array<Cut, 2> thin_ { Cut { Cut::Kind::low }, Cut { Cut::Kind::low } }; dsp::Noise dice_;
    double fs_ = 48000.0, a_ = 0.0, b_ = 0.0, c_ = 0.0, walk_ = 0.0, slow_ = 0.0, slope_ = 0.0, dip_ = 0.0, goal_ = 0.0, crinkle_ = 0.0, wow_ = 0.0, turn_ = 1.0, last_[2] {}, tail_ = 1.0, old_ = -1.0; int count_ = 0, dipLeft_ = 0;
};

// dBucket. One or two chips of 4096 buckets. The clock is what the time asks for, 5.1 kHz for 400 ms on one chip, so
// long times on Single fold what lies above half of it and mirror what lies below. At every step a little of a charge
// stays behind and joins the next one, more of a large charge than of a small one: that dulls and bends the sound, and it
// is what Grit turns up; the last quarter of the dial makes the loss itself uneven, which is noise.
//   in + repeats > low-pass > soft end of the first bucket > 2048 or 4096 samples at the clock (Range, Grit) > low-pass > (Filter) > out, repeats
class BucketWork final : public Work
{
public:
    void setup (double fs) override
    {
        fs_ = fs; for (auto& r : ring_) r.assign (4096, 0.0f); for (auto& o : over_) o.setFactor (2); far_.prepare (fs, 90.0, 1.0); for (auto* g : { &back_, &wet_, &leave_, &uneven_, &bright_ }) g->prepare (fs, 20.0); for (auto& d : dark_) d.prepare (fs); sway_.prepare (fs, 30.0);
        for (auto* set : { &front_, &end_ }) for (auto& s : *set) { s[0].set (fs, 3600.0, 0.541); s[1].set (fs, 3600.0, 1.307); } for (auto& s : shine_) s.highShelf (fs, 2100.0, 0.7, 10.0); for (auto& s : still_) s.set (fs, 11.0);
    }
    void clear() noexcept override { for (auto& r : ring_) std::fill (r.begin(), r.end(), 0.0f); for (auto& o : over_) o.reset(); for (auto* set : { &front_, &end_ }) for (auto& s : *set) for (auto& f : s) f.reset(); for (auto& d : dark_) d.clear(); for (auto& s : still_) s.reset(); for (auto& s : shine_) s.reset(); at_ = 0; phase_ = 0.0; turn_ = 0.0; dice_ = dsp::Noise (0xB0CCE701u); for (int c = 0; c < 2; ++c) { held_[c] = was_[c] = out_[c] = more_[c] = 0.0; for (double& r : rest_[c]) r = 0.0; } }
    void aim (const Hands& h, bool now) noexcept override
    {
        // Published: 40 to 400 ms with one chip, 80 to 800 ms with two.
        const double seconds = h.twice ? std::clamp (h.seconds, 0.080, 0.800) : std::clamp (h.seconds, 0.040, 0.400); size_ = h.twice ? 4096 : 2048; far_.to (seconds, now); back_.to (h.hold ? 1.02 : 1.16 * h.repeats, now); wet_.to (h.wet, now);
        const double g = std::min (1.0, h.grit / 0.75); leave_.to ((0.006 + 0.21 * g * g) * (h.twice ? 1.35 : 1.0), now); uneven_.to (0.0018 * g + 0.30 * std::pow (std::max (0.0, h.grit - 0.70) / 0.30, 2.0), now);
        // Noon is neutral. Above it the loop gets darker, below it only what is heard gets brighter.
        const double f = 2.0 * h.filter - 1.0; for (auto& d : dark_) d.set (3600.0 * std::pow (0.15, std::max (0.0, f)), f > 0.01, now); bright_.to (std::max (0.0, -f), now); rate_ = 0.10 * std::pow (60.0, h.speed); sway_.to (h.depth * h.depth * std::min (0.10, 0.026 / rate_), now); tail_ = loopTail (seconds, std::min (1.0, 1.16 * h.repeats));
    }
    void run (const double (*in)[2], double (*out)[2], int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double back = back_.next(), wet = wet_.next(), leave = leave_.next(), uneven = uneven_.next(), bright = bright_.next(); turn_ += rate_ / fs_; if (turn_ >= 1.0) turn_ -= 1.0;
            const double seconds = far_.next() * (1.0 + sway_.next() * (std::abs (4.0 * turn_ - 2.0) - 1.0)), step = size_ / (seconds * fs_); double x[2];
            for (size_t c = 0; c < 2; ++c)
            {
                // What the last sample time held, on the average, is what the host hears of the steps.
                double e = end_[c][1].process (end_[c][0].process (out_[c]).low).low; e = dark_[c].process (still_[c].high (e)); const double sum = in[i][c] + back * e;
                x[c] = front_[c][1].process (front_[c][0].process (sum).low).low; x[c] = over_[c].process (x[c], [] (double v) { return v >= 0.0 ? v / std::sqrt (1.0 + 0.55 * v * v) : v / std::sqrt (1.0 + 0.85 * v * v); });
                const double lit = shine_[c].process (e); out[i][c] = wet * (e + bright * (lit - e)); out_[c] = more_[c]; more_[c] = 0.0;
            }
            // The instants of the clock between this sample of the host and the last one.
            double from = 0.0, next = (1.0 - phase_) / step; const auto keep = [&] (double to) noexcept { const double late = 0.5 * (to * to - from * from); for (int c = 0; c < 2; ++c) { more_[c] += held_[c] * late; out_[c] += held_[c] * (to - from - late); } from = to; };
            while (next <= 1.0)
            {
                keep (next); const size_t mask = 4095; ++at_;
                for (size_t c = 0; c < 2; ++c)
                {
                    ring_[c][at_ & mask] = (float) (was_[c] + next * (x[c] - was_[c])); double q = ring_[c][(at_ - (size_t) size_ + 1) & mask];
                    // The losses of all steps, gathered in three places.
                    for (double& r : rest_[c]) { const double part = std::clamp (leave * (1.0 + 1.6 * q) + uneven * dice_.next() * (0.03 + std::abs (q)) / (0.25 + leave), 0.0, 0.85); const double gives = (1.0 - part) * q + r; r = part * q; q = gives; }
                    held_[c] = std::abs (q) < 1.0e-20 ? 0.0 : q;
                }
                next += 1.0 / step;
            }
            phase_ = 1.0 - (next - 1.0) * step; keep (1.0); was_[0] = x[0]; was_[1] = x[1];
        }
    }
    double tail() const noexcept override { return tail_; }

private:
    std::array<std::vector<float>, 2> ring_; std::array<dsp::Oversampler, 2> over_; TimeGlide far_; Glide back_, wet_, leave_, uneven_, bright_, sway_; std::array<std::array<dsp::Svf, 2>, 2> front_, end_; std::array<Cut, 2> dark_ { Cut { Cut::Kind::high }, Cut { Cut::Kind::high } }; std::array<dsp::Biquad, 2> shine_; dsp::OnePole still_[2]; dsp::Noise dice_;
    double fs_ = 48000.0, phase_ = 0.0, turn_ = 0.0, rate_ = 0.5, held_[2] {}, was_[2] {}, out_[2] {}, more_[2] {}, rest_[2][3] {}, tail_ = 1.0; size_t at_ = 0; int size_ = 2048;
};
} // namespace mr::delay::tower
