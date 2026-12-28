// Gilt Heads: a digital machine that remembers a drum. The drum has one record head and four playback heads at even steps, but the hand can turn
// its speed, which the old machine could not: from 40 ms to a second for the last head, and everything on the drum bends with it.
//
//   in > two transistors (dry sound too) -+-------------------------------------------> x dry
//                                         +-> (+) > coating > drum > heads of the program -+-> tone > x wet
//                                              ^                                          |
//                                              +--- Swell <--- iron of the heads <--------+
//
// The maker says of the preamplifier: two silicon transistors with much clean headroom, from unity to heavy overdrive, more headroom on 18 V. How they are wired is not
// published. Here they are a pair of opposite kinds that hold each other: the first hears the string at its base and what comes out at its emitter, the second one drives the
// output, and the trimmer lets a part of the way back run to ground. So with the trimmer down nearly all of the gain is spent on staying straight, and with it
// up there is no more of it left.
//
// The drum turns once in 2.8 times the way to the last head. It does not run quite evenly, and a sound was written at one place and is read at another: how far a head is off
// depends on what the drum did between the two, which is another stretch of its turn for every head. So each head bends in its own measure and at its own moment. A place that
// stands out on the drum comes by one head after the other, and each reads it a little louder. Short times flutter, long ones sway.
#include "BoutiqueBits.h"
#include "../../core/CircuitEffect.h"

namespace mr::delay
{
namespace
{
// Two silicon transistors in one loop. Volts in, volts out, both from their rest.
//
//   the second one, whose emitter sits at the supply, has the current i;     its base asks for w = Vt ln (1 + i / Is), over 10k to the supply
//   the first one gives j = w / 10k + i / 200;                                so its emitter stands at  e = base - Vt ln (j / Is)
//   the output, 2.2k to ground and 10k back to that emitter, stands at        y = (i + e / 10k) (2.2k || 10k),  and no higher than the supply less what is left over the second one
//   and at the emitter:  j + (y - e) / 10k = (e - capacitor) / trimmer
//
// So one number is unknown, i. It is looked for as u with i = I ln (1 + e^u), which is nearly straight where the pair works and where it is shut; j and the voltage of the first
// transistor hang on u alone and are read from a table.
struct Curves
{
    static constexpr double kVt = 0.02585, kIs = 1.0e-14, kBase = 10.0e3, kUnit = 50.0e-6, kFrom = -30.0, kStep = 0.125; static constexpr int kSize = 1840;         // up to 10 mA
    Curves() { for (int k = 0; k <= kSize; ++k) { const double u = kFrom + k * kStep, i = kUnit * (u > 35.0 ? u : std::log1p (std::exp (u))), w = kVt * std::log1p (i / kIs), j = w / kBase + i / 200.0; amps[(size_t) k] = i; first[(size_t) k] = j; drop[(size_t) k] = kVt * std::log1p (j / kIs); } }
    std::array<double, (size_t) kSize + 1> amps {}, first {}, drop {};
};
const Curves kCurves;
class Pair
{
public:
    void prepare (double fs) noexcept { over_.setFactor (fs > 80000.0 ? 2 : 4); const double each = fs * over_.factor(); half_ = 1.0 / (2.0 * each * 22.0e-6); in_.set (each, 7.0); out_.set (fs, 9.0); clear(); }
    void clear() noexcept { over_.reset(); in_.reset(); out_.reset(); rest(); }
    void supply (double volts) noexcept { if (volts != volts_) { volts_ = volts; rest(); } }
    // Times the string: from 1 on. What the base of the second one draws costs the pair 3 % on its way back; the end of the trimmer is where that is made up.
    void gain (double g) noexcept { to_ = 1.0 / (kBack / (1.031 * g - 1.0) + half_); }
    double process (double volts) noexcept { return out_.high (over_.process (volts, [this] (double v) { return solve (0.645 * volts_ + in_.high (v), to_) - idle_; })); }

private:
    static constexpr double kBack = 10.0e3, kLoad = 2.2e3, kBoth = 1.0 / (1.0 / kBack + 1.0 / kLoad);
    void rest() noexcept { held_ = 0.0; flow_ = 0.0; u_ = 40.0; for (int k = 0; k < 4; ++k) idle_ = solve (0.645 * volts_, 0.0); held_ = foot_; }
    // siemens: what the emitter sees on its way to ground, the capacitor of 22 uF included.
    double solve (double base, double siemens) noexcept
    {
        constexpr double from = Curves::kFrom, step = Curves::kStep; const auto& amps = kCurves.amps; const auto& first = kCurves.first; const auto& drop = kCurves.drop;
        const double past = held_ + half_ * flow_, top = volts_ - 0.12; double lo = from, hi = from + Curves::kSize * step - 0.001, y = 0.0, e = 0.0, u = std::clamp (u_, lo, hi);
        for (int n = 0; n < 24; ++n)
        {
            const double p = (u - from) / step; const auto at = (size_t) p; const double t = p - (double) at, di = amps[at + 1] - amps[at], dj = first[at + 1] - first[at], db = drop[at + 1] - drop[at], j = first[at] + t * dj;
            e = base - drop[at] - t * db; y = (amps[at] + t * di + e / kBack) * kBoth; double dy = (di - db / kBack) * kBoth;
            if (y > top - 0.8) { const double x = std::exp (std::min (40.0, (y - top) / 0.05)); y -= 0.05 * std::log1p (x); dy /= 1.0 + x; }                       // the second one has no more volts to give
            const double f = 1.0033 * j + (y - e) / kBack - (e - past) * siemens, slope = (1.0033 * dj + (dy + db) / kBack + db * siemens) / step, d = f / slope;
            if (std::abs (d) < 1.0e-4 * (1.0 + std::abs (u))) { u -= d; y -= dy / step * d; e += db / step * d; break; }
            if (f > 0.0) hi = u; else lo = u; u = u - d > lo && u - d < hi ? u - d : 0.5 * (lo + hi);
        }
        u_ = u; foot_ = e; if (siemens > 0.0) { const double i = (e - past) * siemens; held_ += half_ * (i + flow_); flow_ = i; } return y;
    }
    dsp::Oversampler over_; dsp::OnePole in_, out_; double volts_ = 9.0, half_ = 0.1, to_ = 0.0, held_ = 0.0, flow_ = 0.0, u_ = 40.0, idle_ = 0.0, foot_ = 0.0;
};

class GiltHeads : public EchoBlock
{
public:
    enum Param { mix, program, swell, time, tone, preamp, wobble, volts, note, width };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return loopTail (0.001 * timeMs (time, note), 0.98 * share (swell)); }

private:
    // One bit for every head. Those the old machine had come first in its own order; 7, 10 and 11 it did not have.
    static constexpr std::array<int, 12> kHeads { 0b1000, 0b0011, 0b0110, 0b1100, 0b0101, 0b1010, 0b1001, 0b0111, 0b1110, 0b1011, 0b1101, 0b1111 };
    void setup() override
    {
        const double fs = sampleRate();
        for (auto& c : side_)
        {
            c.gate.prepare (fs); c.drum.prepare (1.12 * fs); c.tilt.prepare (fs, 850.0); c.thin.set (fs, 95.0); c.moves.set (fs, 12.0); c.press.highShelf (fs, 2600.0, 0.6, 5.0); c.release.highShelf (fs, 2600.0, 0.6, -5.0); c.ease.highShelf (fs, 2600.0, 0.6, -5.0);
            for (int h = 0; h < 4; ++h) c.gap[(size_t) h].lowpass (fs, 7600.0 - 650.0 * h, 0.62); c.ring[0].peak (fs, 2750.0, 3.2, 1.5); c.ring[1].peak (fs, 4300.0, 3.6, 1.2);
        }
        for (int h = 0; h < 4; ++h)
        {
            // Between the record head and this one lies the angle a. Off by S (now) - S (when it was written), S being what the drum has run ahead or behind: once, three times and eleven times a turn.
            static constexpr double tall[3] { 0.56, 0.157, 0.067 }, late[3] { 0.0, 1.1, 0.0 }, times[3] { 1.0, 3.0, 11.0 }; const double a = 2.0 * kPi * 0.25 * (h + 1) / kTurn; bump_[(size_t) h] = { std::cos (a), std::sin (a) };
            for (size_t k = 0; k < 3; ++k) { const double p = tall[k] * (1.0 - std::cos (times[k] * a)), q = tall[k] * std::sin (times[k] * a); ahead_[(size_t) h][k] = { p * std::cos (late[k]) - q * std::sin (late[k]), p * std::sin (late[k]) + q * std::cos (late[k]) }; }
        }
        pushed_ = 0.0; place_.prepare (fs, 60.0, fs); for (auto* g : { &again_, &dry_, &wet_, &push_, &bend_, &open_ }) g->prepare (fs, 14.0); push_.prepare (fs, 3.0); for (auto& g : head_) g.prepare (fs, 12.0); for (auto& g : send_) g.prepare (fs, 12.0); hand_.prepare (fs, 0.7);
    }
    void clear() noexcept override { for (auto& c : side_) { c.gate.clear(); c.drum.clear(); c.coat.clear(); (void) c.coat.process (0.0, 0.09); c.tilt.clear(); c.thin.reset(); c.moves.reset(); c.press.reset(); c.release.reset(); c.ease.reset(); for (auto& g : c.gap) g.reset(); for (auto& g : c.ring) g.reset(); c.back = 0.0; } hand_.clear(); turn_ = 0.0; one_ = true; alike_ = 0; }
    void update (bool now) noexcept override
    {
        const double ms = timeMs (time, note), m = share (mix); place_.to (0.001 * ms * sampleRate(), now); const int set = kHeads[(size_t) choice (program)]; int used = 0; for (int h = 0; h < 4; ++h) used += set >> h & 1;
        for (int h = 0; h < 4; ++h) { const bool on = (set >> h & 1) != 0; head_[(size_t) h].to (on ? 1.0 / std::sqrt ((double) used) : 0.0, now); send_[(size_t) h].to (on ? 1.0 / used : 0.0, now); }
        again_.to (1.03 * share (swell), now); open_.to (share (width), now); push_.to (dsp::dbToGain (3.6 * value (preamp)), now); bend_.to (0.1 * value (wobble) * (0.45 + 1.3 * share (swell)), now); hand_.set (0.10, now); pace_ = 1.0 / (kTurn * 0.001 * ms * sampleRate());
        dry_.to (std::cos (0.5 * kPi * m), now); wet_.to (1.35 * std::sin (0.5 * kPi * m), now); for (auto& c : side_) { c.gate.supply (choice (volts) == 1 ? 18.0 : 9.0); c.tilt.set (1.7 * (value (tone) - 5.0), now); }
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double place = place_.next(), g = again_.next(), d = dry_.next(), w = wet_.next(), push = push_.next(), bend = bend_.next(), drift = hand_.next(), wide = open_.next(); turn_ += pace_; if (turn_ >= 1.0) turn_ -= 1.0;
            const double p = 2.0 * kPi * turn_, sn[3] { std::sin (p), (3.0 - 4.0 * std::sin (p) * std::sin (p)) * std::sin (p), std::sin (11.0 * p) }, cs[3] { std::cos (p), (4.0 * std::cos (p) * std::cos (p) - 3.0) * std::cos (p), std::cos (11.0 * p) }; double play[4], send[4], where[4], tall[4]; for (int h = 0; h < 4; ++h) { play[h] = head_[(size_t) h].next(); send[h] = send_[(size_t) h].next(); }
            for (size_t h = 0; h < 4; ++h)
            {
                double off = 0.0; for (size_t k = 0; k < 3; ++k) off += ahead_[h][k][0] * sn[k] + ahead_[h][k][1] * cs[k]; const double at = 0.25 * (double) (h + 1) * place;
                where[h] = std::max (17.0, at + bend * 0.0011 * (place * off + 4.0 * drift * at)); tall[h] = 1.0 + 0.10 * bend * (cs[0] * bump_[h][0] + sn[0] * bump_[h][1]);
            }
            // Three quarters of the loudness the trimmer adds to a string of 0.3 V are taken back: it is there for its edge. Past 3.5 V there is no more to add.
            if (push != pushed_) { pushed_ = push; const double much = 0.3 * push / 3.5; taken_ = std::pow (push / std::cbrt (1.0 + much * much * much), -0.75); for (auto& c : side_) c.gate.gain (push); }
            float* const side[2] { l + i, r + i };
            // One preamplifier is worked out while both sides bring it the same.
            if (l[i] != r[i]) { if (one_) { side_[1].gate = side_[0].gate; one_ = false; } alike_ = 0; } else if (! one_ && ++alike_ > (int) (3.0 * sampleRate())) one_ = true;
            const double first = side_[0].gate.process (kFullScaleVolts * l[i]), hot[2] { first, one_ ? first : side_[1].gate.process (kFullScaleVolts * r[i]) };
            for (int c = 0; c < 2; ++c)
            {
                auto& s = side_[(size_t) c]; const double x = taken_ * hot[c] / kFullScaleVolts;
                s.drum.write (0.80 * s.coat.process (1.25 * s.press.process (x + g * s.back), 0.09)); double heard = 0.0, back = 0.0;
                for (int h = 0; h < 4; ++h) { if (play[h] == 0.0 && send[h] == 0.0) continue; const double v = tall[h] * s.gap[(size_t) h].process (s.drum.read (where[h])); heard += play[h] * (1.0 + ((h + c) % 2 == 0 ? wide : -wide)) * v; back += send[h] * v; }
                s.back = boutique::quiet (s.thin.high (s.ring[1].process (s.ring[0].process (s.release.process (back))))); *side[c] = (float) (d * x + w * s.tilt.process (s.moves.high (s.ease.process (heard))));      // a head hears only what changes: the coating bends one side more and leaves an offset
            }
        }
    }
    struct Side
    {
        Pair gate; Line drum; boutique::Round coat; Tilt tilt; dsp::OnePole thin, moves; dsp::Biquad press, release, ease; std::array<dsp::Biquad, 4> gap; std::array<dsp::Biquad, 2> ring; double back = 0.0;
    };
    std::array<Side, 2> side_; TimeGlide place_; Glide again_, dry_, wet_, push_, bend_, open_; std::array<Glide, 4> head_, send_; boutique::Wander hand_ { 0xA54FF53Au }; double turn_ = 0.0, pace_ = 0.0, pushed_ = 0.0, taken_ = 1.0; bool one_ = true; int alike_ = 0;
    static constexpr double kTurn = 2.82;        // of the way to the last head
    std::array<std::array<double, 2>, 4> bump_ {}; std::array<std::array<std::array<double, 2>, 3>, 4> ahead_ {};
};
} // namespace

void addGiltHeads (Registry& r)
{
    EffectInfo i;
    i.id = "delay.gilt-heads"; i.name = "Gilt Heads"; i.reference = "Catalinbread Echorec";
    i.note = "Mix, Program, Swell, Delay Time and Tone, and the two trimmers inside, preamplifier and modulation. Published and kept: 40 to 1000 ms with the heads at even quarters of it, twelve programs of which 1 is one head and 12 all four, a preamplifier of two silicon transistors with much clean headroom, from unity to heavy overdrive, that the dry sound passes too, 9 or 18 V, "
             "a tone control that is flat in the middle, more sway with more Swell. Which heads the other programs join follows a comparison with the switch of the old machine. How the two transistors are wired is not published: here they are a pair in one loop, and the trimmer opens it. That pair, how uneven the drum runs, the coating and the iron are ours. Each head hears the drum at an angle of its own, so each bends at its own moment. Three quarters of the loudness the trimmer adds are taken back. The pedal is mono; Note and Width, which sets the heads left and right in turn, are added.";
    i.params = {
        percentParam ("mix", "Mix", 20.0), choiceParam ("program", "Program Select", { "1: 4", "2: 1+2", "3: 2+3", "4: 3+4", "5: 1+3", "6: 2+4", "7: 1+4", "8: 1+2+3", "9: 2+3+4", "10: 1+2+4", "11: 1+3+4", "12: 1+2+3+4" }, 11), percentParam ("swell", "Swell", 34.0),
        timeParam ("time", "Delay Time", 40.0, 1000.0, 330.0), knobParam ("tone", "Tone", 5.0), knobParam ("preamp", "Preamp Trimmer", 0.0), knobParam ("wobble", "Modulation Trimmer", 4.0), choiceParam ("volts", "Supply", { "9 V", "18 V" }, 0), noteParam(), percentParam ("width", "Width", 0.0),
    };
    addBlock<GiltHeads> (r, i);
}
} // namespace mr::delay
