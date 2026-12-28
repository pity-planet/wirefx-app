// Smeared Repeats: a stereo echo whose repeats can blur until they are a room, a row of up to 30 repeats that are
// counted and may fade in as well as out, and an echo that waits for your notes and turns them round.
// A sound that comes in the middle goes to the left line first and from there to the right: it bounces.
//   echo:    in > line -+> four all-passes x Decay > filter > feedback
//   taps:    in > 12 s of memory > up to 30 places on a slope > filter
//   reverse: in > stretches cut at the notes, read backwards > up to 25 replays, closer the more there are > filter, feedback
#include "Backward.h"
#include "IconParts.h"
#include "Space.h"
#include "Swell.h"

namespace mr::delay
{
namespace
{
using namespace boutique;

class SmearedRepeats : public EchoBlock
{
public:
    enum Param { blend, decay, filter, repeats, time, mode, note, turn, bounce, level };
    enum Mode { echoLong, echoShort, echoMod, tapsLong, tapsShort, tapsTurn, reverse };
    static constexpr double kRoom = 12.2;
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override
    {
        const int m = choice (mode);
        if (m >= tapsLong && m <= tapsTurn) return std::min (kRoom, seconds() * count()) + 0.1;
        return loopTail (2.2 * seconds(), loopGain()) + (m < echoMod ? 3.0 * share10 (decay) : 0.0);
    }

private:
    struct Place { int at = 0; double gain = 0.0; };
    struct Side
    {
        Line line, spread; std::array<Smear, 4> blur; Cut dull { Cut::Kind::high }, thin { Cut::Kind::low }; FadeTap tap; Pull glide;
        void clear() noexcept { line.clear(); spread.clear(); for (auto& b : blur) b.clear(); dull.clear(); thin.clear(); }
    };
    double share10 (int i) const noexcept { return 0.1 * value (i); }
    double most() const noexcept { constexpr double ms[7] { 3000, 1000, 300, 3000, 1000, 1000, 3000 }; return ms[choice (mode)]; }
    // The dial goes to the end of the mode that is chosen.
    double seconds() const noexcept
    {
        const double top = most();
        if (choice (note) > 0) return 0.001 * noteMs (choice (note), bpm(), 10.0, top);
        return 0.001 * std::max (choice (mode) == echoMod ? 2.0 : 10.0, top * std::pow (share10 (time), 1.8));
    }
    int count() const noexcept { return 1 + (int) std::lround (29.0 * std::pow (share10 (repeats), 1.6)); }
    double loopGain() const noexcept { return choice (mode) == echoMod ? 1.05 * share10 (repeats) : 0.98 * share10 (repeats); }

    void setup() override
    {
        const double fs = sampleRate(); constexpr double ms[2][4] { { 19.3, 31.7, 47.9, 67.1 }, { 22.7, 35.3, 43.1, 71.9 } };
        for (size_t c = 0; c < 2; ++c)
        {
            auto& s = side_[c]; s.line.prepare (kRoom * fs); s.spread.prepare (3.1 * fs); s.tap.prepare (fs); s.glide.prepare (fs, 60.0); s.dull.prepare (fs); s.thin.prepare (fs);
            for (size_t k = 0; k < 4; ++k) s.blur[k].prepare ((double) ((int) (0.001 * ms[c][k] * fs) | 1), 0.62);
        }
        turned_.prepare (fs); wild_.prepare (fs); onset_.prepare (fs); onset_.set (-42.0); lfo_.prepare (fs); dip_.prepare (fs); entry_.prepare (fs); balance_.prepare (fs); fade_ = 1.0 / (0.030 * fs);
        for (auto* g : { &fb_, &haze_, &turnOn_, &bounce_ }) g->prepare (fs, 15.0);
    }
    void clear() noexcept override
    {
        for (auto& s : side_) s.clear();
        turned_.clear(); wild_.clear(); onset_.clear(); lfo_.clear(); since_ = 0; mix_ = 1.0; ghost_ = false;
    }
    void update (bool now) noexcept override { dip_.to (choice (mode), now); balance_.set (share10 (blend), value (level), now); settle (now); }
    void settle (bool now) noexcept
    {
        const double fs = sampleRate(), d = share10 (decay), f = share10 (filter); const int m = dip_.value();
        for (auto& s : side_) { s.glide.to (seconds() * fs, now); s.tap.to (seconds() * fs, now); }
        fb_.to (loopGain(), now); haze_.to (m < echoMod ? d : 0.0, now); lfo_.set (0.62, m == echoMod ? 0.0055 * fs * d * d : 0.0, now); turnOn_.to (on (turn) && m == tapsTurn ? 1.0 : 0.0, now); bounce_.to (on (bounce) ? 1.0 : 0.0, now);
        // Middle of the dial: nothing. To the left the treble goes, to the right the bass.
        const double left = std::clamp (1.0 - 2.0 * f, 0.0, 1.0), up = std::clamp (2.0 * f - 1.0, 0.0, 1.0);
        for (auto& s : side_) { s.dull.set (16000.0 * std::pow (0.022, left), left > 0.02, now); s.thin.set (60.0 * std::pow (50.0, up), up > 0.02, now); }
        const double stretch = seconds() * fs; turned_.length (stretch); turned_.loop (loopGain()); wild_.length (6.0 * fs);
        voices_ = m == reverse ? 1 + (int) std::lround (24.0 * std::pow (d, 1.35)) : 1; if (now) { choir_ = choirNow(); turned2_ = 1.0; }
        // The places of the counted repeats. A new row fades in while the old one leaves.
        std::array<Place, 30> next {}; const int n = m >= tapsLong && m <= tapsTurn ? count() : 0; double power = 0.0;
        for (int k = 0; k < n; ++k)
        {
            const double x = n > 1 ? (double) k / (n - 1) : 0.0, slope = 2.0 * d - 1.0;                  // -1 only the first, 0 all alike, 1 from nothing to full
            double g = slope <= 0.0 ? std::pow (std::max (0.0, 1.0 + slope), 6.0 * x + (k > 0 ? 0.4 : 0.0)) : std::pow (std::max (1.0e-3, (k + 1.0) / n), 2.2 * slope);
            const double at = (k + 1.0) * stretch; if (at > (kRoom - 0.05) * fs) g = 0.0;
            next[(size_t) k] = { std::min ((int) at, (int) (kRoom * fs) - 1), g }; power += g * g;
        }
        const double even = power > 1.0 ? std::pow (power, -0.25) : 1.0; for (auto& p : next) p.gain *= even;
        bool same = n == rows_; for (int k = 0; k < n && same; ++k) same = next[(size_t) k].at == row_[(size_t) k].at && std::abs (next[(size_t) k].gain - row_[(size_t) k].gain) < 1.0e-6;
        if (now) { row_ = next; rows_ = n; mix_ = 1.0; ghost_ = false; }
        else if (! same) { if (mix_ >= 1.0) { old_ = row_; oldRows_ = rows_; row_ = next; rows_ = n; mix_ = 0.0; } else ghost_ = true; }
    }
    struct Choir { int voices = 1; double gap = 0.0; };
    Choir choirNow() const noexcept { return { voices_, seconds() * sampleRate() / voices_ }; }
    static double toned (Side& s, double x) noexcept { return s.thin.process (s.dull.process (x)); }
    static double row (const Line& l, const std::array<Place, 30>& p, int n, int side) noexcept
    {
        double y = 0.0;
        for (int k = 0; k < n; ++k) if (p[(size_t) k].gain > 0.0) y += ((k & 1) == side ? 1.0 : 0.30) * p[(size_t) k].gain * l.at (p[(size_t) k].at);
        return y;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const int had = dip_.value(); const double heard = dip_.next(); if (dip_.value() != had) { for (auto& s : side_) s.clear(); turned_.clear(); entry_.shut(); settle (true); }
            const int m = dip_.value(); const double fb = fb_.next(), haze = haze_.next(), gate = entry_.next(), back = turnOn_.next(); balance_.next(); lfo_.next();
            const double in[2] { gate * l[i], gate * r[i] }; double wet[2] {};
            const double hop = bounce_.next(), pong = l[i] == r[i] ? hop : 0.0;
            if (m <= echoMod)
            {
                double y[2];
                for (size_t c = 0; c < 2; ++c)
                {
                    auto& s = side_[c]; const double sway = lfo_.sine (c == 0 ? 0.0 : 0.33) + lfo_.depth();
                    double v = m == echoMod ? s.line.read (std::max (s.glide.next() + sway, (double) Line::kNearest)) : s.tap.read (s.line);
                    // Blurred again on every turn: an echo first, a room after a few of them.
                    if (haze > 0.0) { double b = v; for (auto& a : s.blur) b = a.process (b); v += haze * (b - v); }
                    y[c] = toned (s, v);
                }
                // The round trip through both lines loses as much as one turn of a single one.
                if (pong >= 1.0 || pong <= 0.0)
                {
                    const bool goes = pong > 0.0; side_[0].line.write (loopLimit (in[0] + fb * (goes ? y[1] : y[0])));
                    side_[1].line.write (loopLimit ((goes ? 0.0 : in[1]) + (goes ? 1.0 : fb) * (goes ? y[0] * std::max (0.7, fb) : y[1])));
                }
                else // the switch is being thrown
                {
                    side_[0].line.write (loopLimit (in[0] + fb * dsp::lerp (y[0], y[1], pong))); side_[1].line.write (loopLimit ((1.0 - pong) * in[1] + dsp::lerp (fb * y[1], y[0] * std::max (0.7, fb), pong)));
                }
                for (size_t c = 0; c < 2; ++c) wet[c] = y[c];
            }
            else if (m < reverse)
            {
                for (size_t c = 0; c < 2; ++c)
                {
                    auto& s = side_[c]; double v = mix_ > 0.0 ? mix_ * row (s.line, row_, rows_, (int) c) : 0.0; if (mix_ < 1.0) v += (1.0 - mix_) * row (s.line, old_, oldRows_, (int) c);
                    wet[c] = toned (s, v);
                }
                if (mix_ < 1.0) { mix_ = std::min (1.0, mix_ + fade_); if (mix_ >= 1.0 && ghost_) { ghost_ = false; settle (false); } }
                if (back > 0.0) { const bool start = back < 0.02; wild_.step (side_[0].line, side_[1].line, start && since_ == 0); since_ = 1; for (size_t c = 0; c < 2; ++c) wet[c] += back * wild_.read (side_[c].line, 0.0); } else since_ = 0;
                side_[0].line.write (in[0]); side_[1].line.write (in[1]);
            }
            else
            {
                // A note that begins asks for a new stretch, if the last one is not too young.
                const bool struck = onset_.step (0.5 * (in[0] + in[1])); ++since_;
                if (turned2_ < 1.0) turned2_ = std::min (1.0, turned2_ + fade_); else if (const Choir next = choirNow(); next.voices != choir_.voices || (next.voices > 1 && next.gap != choir_.gap)) { choirWas_ = choir_; choir_ = next; turned2_ = 0.0; }
                const bool cut = struck && voices_ == 1 && since_ > (int) (0.45 * seconds() * sampleRate()); if (cut) since_ = 0;
                if (turned_.step (side_[0].line, side_[1].line, cut)) since_ = 0;
                for (size_t c = 0; c < 2; ++c)
                {
                    auto& s = side_[c]; const double v = turned_.read (s.line, 0.0); double y = v;
                    s.spread.write (v);
                    // Another number of voices, or another distance between them, comes up beside the ones that sound.
                    const auto many = [&] (const Choir& q) { if (q.voices < 2) return v; const double g = 1.0 / std::sqrt ((double) q.voices); double sum = g * v; for (int k = 1; k < q.voices; ++k) sum += g * ((k & 1) == (int) c ? 1.25 : 0.65) * s.spread.at ((int) (q.gap * k)); return sum; };
                    y = many (choir_); double few = choir_.voices > 1 ? 1.0 : 0.0; if (turned2_ < 1.0) { y = dsp::lerp (many (choirWas_), y, turned2_); few = dsp::lerp (choirWas_.voices > 1 ? 1.0 : 0.0, few, turned2_); }
                    const double t = toned (s, y); s.line.write (loopLimit (in[c] + 0.85 * fb * (few >= 1.0 ? v : few <= 0.0 ? t : dsp::lerp (t, v, few)))); wet[c] = 2.0 * loopLimit (0.5 * t);
                }
            }
            const double dry = balance_.dry.value(), w = balance_.wet.value() * heard;
            l[i] = (float) (dry * l[i] + w * wet[0]); r[i] = (float) (dry * r[i] + w * wet[1]);
        }
    }

    Choir choir_, choirWas_; double turned2_ = 1.0;
    Glide bounce_;
    std::array<Side, 2> side_;
    std::array<Place, 30> row_ {}, old_ {};
    Backward turned_, wild_;
    Onset onset_;
    Sweep lfo_;
    Dip dip_;
    Entry entry_;
    Glide fb_, haze_, turnOn_;
    Balance balance_;
    double mix_ = 1.0, fade_ = 0.001;
    int rows_ = 0, oldRows_ = 0, voices_ = 1, since_ = 0;
    bool ghost_ = false;
};
} // namespace

void addSmearedRepeats (Registry& r)
{
    EffectInfo i;
    i.id = "delay.smeared-repeats"; i.name = "Smeared Repeats";
    i.reference = "Electro-Harmonix Stereo Memory Man with Hazarai";
    i.note = "The modes, their times and the changing jobs of Decay and Repeats follow the manual: blur, depth of the modulation, slope of the counted repeats, number of replays. How the original blurs and where it cuts a reversed note is not published and is our own. "
             "The looper is left out; there are blocks for it. Reverse Hold is the footswitch of the mode with + Reverse. Mono Bounce, Note and Level are added.";
    i.params = {
        knobParam ("blend", "Blend", 4.2), knobParam ("decay", "Decay", 3.5), knobParam ("filter", "Filter", 4.2), knobParam ("repeats", "Repeats", 4.5), knobParam ("time", "Delay", 6.2),
        choiceParam ("mode", "Mode", { "Echo 3 s", "Echo 1 s", "Echo 300 ms + Mod", "Multi-Tap 3 s", "Multi-Tap 1 s", "Multi-Tap 1 s + Reverse", "Reverse Echo" }, SmearedRepeats::echoShort),
        noteParam(), switchParam ("turn", "Reverse Hold", false), switchParam ("bounce", "Mono Bounce", true), levelParam(),
    };
    addBlock<SmearedRepeats> (r, i);
}
} // namespace mr::delay
