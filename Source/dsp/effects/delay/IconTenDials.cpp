// Ten Dials: two delays of three seconds, A and B, and nine ways to treat them. Seven dials always mean the same, the
// other three change their job with the algorithm. Delay Mix walks from A on both sides over A left and B right
// to B on both sides.
//   L in + (own or other feedback) > line A > treatment > \ Delay Mix
//   R in + (own or other feedback) > line B > treatment > /
#include "Backward.h"
#include "IconParts.h"
#include "Grit.h"
#include "Space.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
using namespace boutique;

class TenDials : public EchoBlock
{
public:
    enum Param { mix, delaymix, timeA, timeB, backA, backB, extra, depth, speed, filter, algorithm, noteA, noteB, level };
    enum Way { digital, vintage, tape, modulated, ducked, band, pong, taps, reverse };
    static constexpr double kLongest = 3.0;
    static constexpr int kTaps = 10;
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override
    {
        if (choice (algorithm) == pong) return loopTail (seconds (0) + seconds (1), share (backA) * share (backA));
        return std::max (loopTail (seconds (0), gain (0)), loopTail (seconds (1), gain (1)));
    }

private:
    struct Side
    {
        Line line; FadeTap tap, round; Pull glide; Cut dull { Cut::Kind::high }, thin { Cut::Kind::low }; dsp::Svf band; Converter words; LeanRound curve; dsp::Biquad bump, top; Backward turned; std::array<Smear, 3> blur;
        void clear() noexcept { line.clear(); dull.clear(); thin.clear(); band.reset(); words.clear(); curve.clear(); bump.reset(); top.reset(); turned.clear(); for (auto& b : blur) b.clear(); }
    };
    double seconds (int c) const noexcept { return 0.001 * std::max (1.0, timeMs (timeA + c, noteA + c)); }
    double gain (int c) const noexcept { const int w = choice (algorithm); return share (backA + c) * (w == tape ? 1.1 : w == reverse ? 0.92 : 1.0); }
    double hertz() const noexcept { const double x = share (speed); return 0.03 + 4.97 * x * x; }

    void setup() override
    {
        const double fs = sampleRate(); constexpr double ms[2][3] { { 7.3, 13.9, 23.3 }, { 8.9, 16.3, 20.7 } };
        for (size_t c = 0; c < 2; ++c)
        {
            auto& s = side_[c]; s.line.prepare (Backward::reach (kLongest * fs, fs) + 64.0); s.tap.prepare (fs); s.round.prepare (fs); s.glide.prepare (fs, 80.0); s.dull.prepare (fs); s.thin.prepare (fs); s.words.prepare (fs); s.turned.prepare (fs);
            for (size_t k = 0; k < 3; ++k) s.blur[k].prepare ((double) ((int) (0.001 * ms[c][k] * fs) | 1), 0.62);
        }
        dip_.prepare (fs); entry_.prepare (fs); lfo_.prepare (fs); balance_.prepare (fs); follow_.prepare (fs); wow_.prepare (fs, 1.0, { { 0.55, 0.5 }, { 1.3, 0.3 } }); flutter_.prepare (fs, 0.1, { { 7.1, 0.5 }, { 12.7, 0.4 }, { 21.0, 0.2 } });
        for (auto* g : { &fb_[0], &fb_[1], &a_[0], &a_[1], &b_[0], &b_[1], &amount_, &drive_, &duckDepth_ }) g->prepare (fs, 14.0);
        fade_ = 1.0 / (0.040 * fs);
    }
    void clear() noexcept override
    {
        for (auto& s : side_) s.clear(); lfo_.clear(); follow_.reset(); wow_.clear(); flutter_.clear(); phase_ = 0.0; count_ = 0; hush_ = 1.0; hiss_ = dsp::Noise (0x9E3779B9u); mix_ = 1.0; again_ = false;
    }
    void update (bool now) noexcept override
    {
        dip_.to (choice (algorithm), now); balance_.set (share (mix), value (level), now);
        const double t = share (delaymix); a_[0].to (std::min (1.0, 2.0 - 2.0 * t), now); b_[0].to (std::max (0.0, 2.0 * t - 1.0), now); b_[1].to (std::min (1.0, 2.0 * t), now); a_[1].to (std::max (0.0, 1.0 - 2.0 * t), now);
        settle (now);
    }
    void settle (bool now) noexcept
    {
        const double fs = sampleRate(), x = share (extra), d = share (depth), v = share (speed), f = share (filter); const int w = dip_.value(); if (now) { now_ = shapeNow(); band_ = bandNow(); turned_ = bandMix_ = 1.0; }
        const bool sways = w == digital || w == vintage || w == modulated || w == reverse;
        lfo_.set (hertz(), sways ? (w == modulated ? 0.0100 : 0.0036) * fs * d * d : 0.0, now);
        for (int c = 0; c < 2; ++c)
        {
            auto& s = side_[(size_t) c]; const double t = seconds (c) * fs; s.tap.prepare (fs, w == digital ? 2.0 * std::pow (100.0, x) : 40.0); s.tap.to (t, now); s.round.to (std::min (std::floor (t), std::floor (kLongest * fs)), now); s.glide.to (t, now); fb_[(size_t) c].to (gain (c), now);
            const bool both = w == vintage, plain = w == digital || w == modulated || w == ducked || w == taps || w == reverse;
            s.dull.set (both ? 9000.0 * std::pow (0.16, f) : w == modulated ? (f > 0.5 ? 16000.0 * std::pow (0.035, 2.0 * f - 1.0) : 16000.0) : 16000.0 * std::pow (0.035, f), both || (plain && f > (w == modulated ? 0.51 : 0.01)), now);
            s.thin.set (both ? 60.0 * std::pow (8.0, f) : 60.0 * std::pow (30.0, 1.0 - 2.0 * f), both || (w == modulated && f < 0.49), now);
            s.words.set (w == vintage ? 24.0 - 18.0 * x : 24.0, std::min (fs, 36000.0), w == vintage);
            s.bump.peak (fs, 95.0, 0.9, 4.0 * f); s.top.lowpass (fs, 13000.0 * std::pow (0.24, f), 0.62);
            s.turned.length (std::max (0.03, seconds (c)) * fs); s.turned.loop (gain (c));
        }
        drive_.to (w == tape ? dsp::dbToGain (22.0 * x - 4.0) : 1.0, now); wow_.set (w == tape ? 0.012 * d * d : 0.0, now); flutter_.set (w == tape ? 0.0028 * v * v : 0.0, now);
        amount_.to (w == pong || w == taps ? x : w == band ? 1.0 : 0.0, now); reso_ = 0.6 * std::pow (16.0, x);
        duckDepth_.to (w == ducked ? 40.0 * x : 0.0, now); threshold_ = dsp::dbToGain (-36.0 - 30.0 * d); release_ = 1.0 - std::exp (-1.0 / (0.001 * 500.0 * std::pow (0.02, v) * fs));
        if (w == taps) lay (now);
    }
    // Ten places on each line, with a slope and with steps that get wider or narrower.
    void lay (bool now) noexcept
    {
        std::array<std::array<int, kTaps>, 2> place {}; std::array<double, kTaps> height {}; const double bend = std::exp2 (3.0 * (share (speed) - 0.5) * -1.0), slope = 2.0 * share (depth) - 1.0; double power = 0.0;
        for (int k = 0; k < kTaps; ++k) { const double x = (k + 1.0) / kTaps; for (int c = 0; c < 2; ++c) place[(size_t) c][(size_t) k] = std::max (8, (int) (std::pow (x, bend) * seconds (c) * sampleRate())); height[(size_t) k] = std::pow (10.0, -1.2 * slope * (x - 0.5) * 2.0 * 0.5); power += height[(size_t) k] * height[(size_t) k]; }
        for (auto& h : height) h *= 1.35 / std::sqrt (power);
        if (now) { place_ = place; height_ = height; mix_ = 1.0; return; }
        if (place == place_ && height == height_) return;
        if (mix_ < 1.0) { again_ = true; return; }
        oldPlace_ = place_; oldHeight_ = height_; place_ = place; height_ = height; mix_ = 0.0;
    }
    double row (size_t c) const noexcept
    {
        const Line& l = side_[c].line; double y = 0.0, z = 0.0;
        for (size_t k = 0; k < kTaps; ++k) y += height_[k] * l.at (place_[c][k]);
        if (mix_ < 1.0) { for (size_t k = 0; k < kTaps; ++k) z += oldHeight_[k] * l.at (oldPlace_[c][k]); y = mix_ * y + (1.0 - mix_) * z; }
        return y;
    }
    // Of the Mod Delay: four shapes in step, four against each other, on one dial. The next one comes up beside the last.
    int bandNow() const noexcept { const double f = share (filter); return f < 0.334 ? 0 : f < 0.667 ? 1 : 2; }
    int shapeNow() const noexcept { return (int) std::min (7.0, 8.0 * share (extra)); }
    double wave (size_t c) const noexcept { const double y = shape (now_, c); return turned_ >= 1.0 ? y : dsp::lerp (shape (then_, c), y, turned_ * turned_ * (3.0 - 2.0 * turned_)); }
    double shape (int kind, size_t c) const noexcept
    {
        const double turn = phase_ + (kind >= 4 && c == 1 ? 0.5 : 0.0), p = turn - std::floor (turn);
        switch (kind & 3)
        {
            case 0:  return std::sin (2.0 * kPi * p);
            case 1:  return p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p;
            case 2:  { const double s = std::sin (2.0 * kPi * p); return 2.0 * std::abs (s) - 1.0; }
            default: return std::tanh (6.0 * std::sin (2.0 * kPi * p));
        }
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), turn = hertz() / fs;
        for (int i = 0; i < n; ++i)
        {
            const int had = dip_.value(); const double heard = dip_.next(); if (dip_.value() != had) { for (auto& s : side_) s.clear(); entry_.shut(); settle (true); }
            const int w = dip_.value(); const double gate = entry_.next(), in[2] { gate * l[i], gate * r[i] }; double y[2] {};
            balance_.next(); lfo_.next(); phase_ += turn; if (phase_ >= 1.0) phase_ -= 1.0;
            const double amount = amount_.next(), drive = drive_.next(), depthDb = duckDepth_.next(), late = w == tape ? 1.0 + wow_.next (1.0) + flutter_.next (1.0) : 1.0;
            if (turned_ < 1.0) turned_ = std::min (1.0, turned_ + 0.5 * fade_); else if (const int kind = shapeNow(); kind != now_) { then_ = now_; now_ = kind; turned_ = 0.0; }
            if (w == band && --count_ <= 0)
            {
                count_ = 8; for (int c = 0; c < 2; ++c) side_[(size_t) c].band.set (fs, 700.0 * std::exp2 (2.8 * share (depth) * std::sin (2.0 * kPi * (phase_ + 0.25 * c))), reso_);
            }
            if (w == pong && --count_ <= 0) { count_ = 8; for (int c = 0; c < 2; ++c) side_[(size_t) c].band.set (fs, 900.0 * std::exp2 (2.4 * share (depth) * std::sin (2.0 * kPi * (phase_ + 0.5 * c))), 1.6); }
            if (w == ducked)
            {
                const double e = follow_.process (std::max (std::abs (in[0]), std::abs (in[1]))), want = e > threshold_ ? dsp::dbToGain (-std::min (depthDb, 20.0 * std::log10 (e / threshold_) * 4.0)) : 1.0;
                hush_ += (want < hush_ ? 0.02 : release_) * (want - hush_);
            }
            for (size_t c = 0; c < 2; ++c)
            {
                auto& s = side_[c]; double v = 0.0;
                switch (w)
                {
                    case tape: v = s.top.process (s.bump.process (s.line.read (std::max (s.glide.next() * late, 17.0)))); break;
                    case modulated: v = s.line.read (std::max (s.glide.next() + lfo_.depth() * (1.0 + wave (c)), 17.0)); break;
                    case taps: v = row (c); break;
                    case reverse: s.turned.step (s.line, s.line, false); v = s.turned.read (s.line, lfo_.sine (0.25 * (double) c) + lfo_.depth()); break;
                    case vintage: v = s.line.read (std::max (s.glide.next() + lfo_.triangle (0.25 * (double) c) + lfo_.depth(), 17.0)); break;
                    default: v = s.tap.read (s.line, lfo_.sine (0.25 * (double) c) + lfo_.depth()); break;
                }
                v = s.thin.process (s.dull.process (v));
                if ((w == pong || w == taps) && amount > 0.0) { double b = v; for (auto& a : s.blur) b = a.process (b); v += amount * (b - v); }
                y[c] = v;
            }
            if (mix_ < 1.0) { mix_ = std::min (1.0, mix_ + fade_); if (mix_ >= 1.0 && again_) { again_ = false; lay (false); } }
            const double ga = fb_[0].next(), gb = fb_[1].next();
            for (size_t c = 0; c < 2; ++c)
            {
                auto& s = side_[c]; double x = in[c];
                if (w == pong) { x = (c == 0 ? 0.5 * (in[0] + in[1]) : 0.0) + (c == 0 ? ga : 1.0) * y[c ^ 1]; const auto o = s.band.process (x); x += share (filter) * (1.1 * o.band - x); x = loopLimit (x); }
                else if (w == tape) { x += (c == 0 ? ga : gb) * y[c]; x = s.curve.process (drive * x, 0.10) / std::pow (drive, 0.8) + 2.0e-5 * hiss_.next(); }
                else if (w == taps) x += loopLimit ((c == 0 ? ga : gb) * s.round.read (s.line));
                else x += loopLimit ((c == 0 ? ga : gb) * y[c]);
                if (w == vintage) x = s.words.process (std::clamp (x, -1.0, 1.0));
                s.line.write (quiet (std::clamp (x, -2.0, 2.0)));
                if (w == band)
                {
                    const auto o = s.band.process (y[c]); const double top = 1.0 / std::sqrt (std::max (1.0, reso_));
                    const auto kind = [&] (int k) { return k == 0 ? top * o.low : k == 1 ? 1.2 * o.band / std::sqrt (reso_) : top * o.high; };
                    if (c == 0) { if (bandMix_ < 1.0) bandMix_ = std::min (1.0, bandMix_ + fade_); else if (const int wants = bandNow(); wants != band_) { bandWas_ = band_; band_ = wants; bandMix_ = 0.0; } }
                    y[c] = amount * (bandMix_ >= 1.0 ? kind (band_) : dsp::lerp (kind (bandWas_), kind (band_), bandMix_));
                }
                if (w == ducked) y[c] *= hush_;
            }
            const double dry = balance_.dry.value(), wet = balance_.wet.value() * heard, la = a_[0].next(), lb = b_[0].next(), ra = a_[1].next(), rb = b_[1].next();
            l[i] = (float) (dry * l[i] + wet * (la * y[0] + lb * y[1])); r[i] = (float) (dry * r[i] + wet * (ra * y[0] + rb * y[1]));
        }
    }

    std::array<Side, 2> side_;
    std::array<std::array<int, kTaps>, 2> place_ {}, oldPlace_ {};
    std::array<double, kTaps> height_ {}, oldHeight_ {};
    Dip dip_;
    Entry entry_;
    Sweep lfo_;
    dsp::Envelope follow_;
    Unsteady wow_ { 0x3C6EF372u }, flutter_ { 0x5851F42Du };
    dsp::Noise hiss_;
    Balance balance_;
    std::array<Glide, 2> fb_, a_, b_;
    Glide amount_, drive_, duckDepth_;
    double phase_ = 0.0, reso_ = 1.0, hush_ = 1.0, threshold_ = 0.01, release_ = 0.01, mix_ = 1.0, fade_ = 0.001;
    int count_ = 0, now_ = 0, then_ = 0, band_ = 0, bandWas_ = 0; double turned_ = 1.0, bandMix_ = 1.0;
    bool again_ = false;
};
} // namespace

void addTenDials (Registry& r)
{
    EffectInfo i;
    i.id = "delay.ten-dials"; i.name = "Ten Dials";
    i.reference = "Eventide TimeFactor";
    i.note = "Nine of its algorithms, with the ten dials in their places and the jobs the guide gives to them: Xnob is crossfade, bits, saturation, wave, ratio, resonance or slur; Depth and Speed are wow and flutter with Tape Echo, threshold and release with Ducked Delay, taper and spread with MultiTap. "
             "What happens behind the dials is our own; the looper is left out, there are blocks for it. Both notes and Level are added.";
    i.params = {
        mixParam (32.0), percentParam ("delaymix", "Delay Mix", 50.0), timeParam ("timea", "Delay A", 1.0, 3000.0, 500.0, 0.36), timeParam ("timeb", "Delay B", 1.0, 3000.0, 375.0, 0.36), percentParam ("backa", "Feedback A", 38.0), percentParam ("backb", "Feedback B", 38.0),
        percentParam ("extra", "Xnob", 40.0), percentParam ("depth", "Depth", 20.0), percentParam ("speed", "Speed", 35.0), percentParam ("filter", "Filter", 25.0),
        choiceParam ("algorithm", "Algorithm", { "Digital Delay", "Vintage Delay", "Tape Echo", "Mod Delay", "Ducked Delay", "Band Delay", "Filter Pong", "MultiTap", "Reverse" }, 0),
        noteParam ("notea", "Note A"), noteParam ("noteb", "Note B"), levelParam(),
    };
    addBlock<TenDials> (r, i);
}
} // namespace mr::delay
