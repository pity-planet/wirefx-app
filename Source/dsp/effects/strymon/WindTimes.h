#pragma once
// The machines of Twelve Winds that live on time: Chorus, Flanger, Autoswell.
#include "WindParts.h"

namespace mr::strymon
{
// dBucket and Vibrato: a row of buckets with a clock that changes its pace. Multi: three lines a third of a turn apart, each moved by a
// slow and a quick wave. Detune: two readers that hand over to each other, no oscillator. Digital: one clean line a side, mirrored.
class ChorusWind : public Machine
{
public:
    void prepare (double fs) override { fs_ = fs; rise_.prepare (fs); for (auto& b : buckets_) b.prepare (fs); for (auto& d : line_) d.prepare (0.09 * fs); share_.prepare (fs); depth_.prepare (fs, 25.0); for (auto& c : cents_) c.prepare (fs, 25.0); clear(); }
    void clear() noexcept override { rise_.clear(); for (auto& b : buckets_) b.clear(); for (auto& d : line_) d.clear(); for (auto& t : tone_) t.reset(); turn_.reset(); quick_.reset(); reader_[0] = reader_[1] = 0.25; }
    void aim (const Wind& w, bool now) noexcept override
    {
        mode_ = w.chorus.mode; rate_ = w.hz; turn_.rate (fs_, w.hz); quick_.rate (fs_, std::min (11.0, 7.3 * std::sqrt (w.hz))); depth_.aim (w.depth, now); share_.aim (w.chorus.mix, now); const double db = 0.9 * w.chorus.tone; for (auto& t : tone_) t.highShelf (fs_, 1900.0, 0.6, db);
        const double c = 50.0 * w.travel - 25.0; cents_[0].aim (c, now); cents_[1].aim (c * (1.0 - 2.0 * w.depth), now); wide_ = w.depth;
    }
    void tick() noexcept override { share_.tick(); depth_.tick(); for (auto& c : cents_) c.tick(); }
    void run (float* l, float* r, int n, int) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double d = depth_.next(), p = turn_.at(); double y[2] {}; float* const x[2] { l + i, r + i }; const float in = rise_.next(); line_[0].push (in * l[i]); line_[1].push (in * r[i]);
            switch (mode_)
            {
                case 0: for (size_t c = 0; c < 2; ++c) { const double t = tent (turn_.at (c == 0 ? 0.0 : 0.25)), s = 0.0066 * std::exp (0.42 * d * (t * (1.35 - 0.35 * t * t))); y[c] = buckets_[c].run (in * *x[c], s); } break;
                case 1: { double v[3]; for (int k = 0; k < 3; ++k) v[k] = 0.5 * (line_[0].curve (at (k, p, d)) + line_[1].curve (at (k, p, d))); y[0] = 0.72 * v[0] + 0.52 * v[1]; y[1] = 0.72 * v[2] + 0.52 * v[1]; break; }
                case 2: { const double s = 0.0048 * std::exp (0.62 * d / (1.0 + 0.11 * std::max (0.0, rate_ - 1.0)) * wave (p)); for (size_t c = 0; c < 2; ++c) y[c] = buckets_[c].run (in * *x[c], s); break; }
                case 3: for (size_t c = 0; c < 2; ++c) y[c] = shift (c, cents_[c].next()); break;
                default: for (size_t c = 0; c < 2; ++c) y[c] = line_[c].curve (fs_ * (0.0125 + (c == 0 ? 0.0042 : -0.0042) * d * wave (p))); break;
            }
            const float a = share_.dry.next(), b = share_.wet.next(); for (size_t c = 0; c < 2; ++c) *x[c] = a * *x[c] + b * (float) tone_[c].process (y[c]); turn_.advance(); quick_.advance();
        }
    }
private:
    double at (int k, double p, double d) const noexcept { return fs_ * (0.0092 + 0.0021 * k + d * (0.0031 * wave (p + k / 3.0) + 0.00023 * wave (quick_.at (k / 3.0)))); }
    // Two readers half a window apart, each fades in while the other fades out.
    double shift (size_t c, double cents) noexcept
    {
        const double window = 0.052 * fs_, ratio = std::exp2 (cents / 1200.0); double& q = reader_[c]; q += (1.0 - ratio) / window; q -= std::floor (q); double sum = 0.0;
        for (int k = 0; k < 2; ++k) { double u = q + 0.5 * k; u -= std::floor (u); const double w = std::sin (kPi * u); sum += w * w * line_[c].curve (0.004 * fs_ + wide_ * (c == 1 ? 0.011 * fs_ : 0.0) + u * window); } return sum;
    }
    double fs_ = 48000.0, rate_ = 1.0, wide_ = 0.0; int mode_ = 0; std::array<Buckets, 2> buckets_; std::array<Line, 2> line_; std::array<dsp::Biquad, 2> tone_; Turn turn_, quick_; Share share_; Glide depth_; std::array<Glide, 2> cents_; std::array<double, 2> reader_ {}; Rise rise_;
};

// Six flangers: where the sweep goes, how it is bent on its way, what goes round and with which sign. Zero moves past the dry sound,
// which waits for it; the others never reach it.
class FlangerWind : public Machine
{
public:
    void prepare (double fs) override { fs_ = fs; rise_.prepare (fs); for (auto& d : wet_) d.prepare (0.05 * fs); for (auto& d : dry_) d.prepare (0.05 * fs); share_.prepare (fs); for (auto* g : { &regen_, &manual_, &depth_ }) g->prepare (fs, 25.0); clear(); }
    void clear() noexcept override { rise_.clear(); for (auto& d : wet_) d.clear(); for (auto& d : dry_) d.clear(); turn_.reset (0.5); for (auto& s : dull_) s = 0.0f; for (auto& s : floor_) s = 0.0f; for (auto& b : back_) b.snap (0.004 * fs_); first_ = true; }
    void aim (const Wind& w, bool now) noexcept override
    {
        kind_ = w.flanger.mode; turn_.rate (fs_, w.hz); depth_.aim (w.depth, now); manual_.aim (w.flanger.manual, now); static constexpr double most[6] { 0.80, 0.72, 0.95, 0.95, 0.86, 0.86 }; static constexpr double sign[6] { 1, -1, 1, -1, 1, -1 };
        regen_.aim (sign[kind_] * most[kind_] * (1.0 - std::pow (1.0 - w.flanger.regen, 1.6)), now); share_.aim (w.flanger.mix, now, kind_ == 3 || kind_ == 5 ? -1.0 : 1.0);
        static constexpr double corner[6] { 7200.0, 9500.0, 6200.0, 6200.0, 15000.0, 15000.0 }; soft_ = (float) (1.0 - std::exp (-2.0 * kPi * std::min (corner[kind_], 0.4 * fs_) / fs_)); low_ = (float) (1.0 - std::exp (-2.0 * kPi * (kind_ >= 4 ? 12.0 : 70.0) / fs_));
    }
    void tick() noexcept override
    {
        share_.tick(); for (auto* g : { &regen_, &manual_, &depth_ }) g->tick(); if (! first_) turn_.advance (kGrid);
        for (size_t c = 0; c < 2; ++c) { const double v = seconds (turn_.at (c == 0 ? 0.0 : kind_ >= 4 ? 0.06 : 0.17), depth_.end(), manual_.end()) * fs_; if (first_) back_[c].snap (v); else back_[c].go (v); } first_ = false;
    }
    void run (float* l, float* r, int n, int from) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float in = rise_.next(), g = regen_.next(), a = share_.dry.next(), b = share_.wet.next(), f = (float) (from + i + 1) / kGrid; float* const x[2] { l + i, r + i };
            for (size_t c = 0; c < 2; ++c)
            {
                dry_[c].push (in * *x[c]); const float y = wet_[c].curve (back_[c].at (f) - 1.0); dull_[c] += soft_ * (y - dull_[c]); floor_[c] += low_ * (dull_[c] - floor_[c]); const float back = dull_[c] - floor_[c];
                wet_[c].push (in * *x[c] + (float) bend (g * back, 1.1)); *x[c] = a * (kind_ >= 4 ? dry_[c].at ((int) (kStill * fs_)) : *x[c]) + b * dull_[c];
            }
        }
    }
private:
    static constexpr double kStill = 0.0036;
    double seconds (double p, double d, double m) const noexcept
    {
        const double u = 0.5 + 0.5 * tent (p), s = 0.5 - 0.5 * std::cos (2.0 * kPi * p);
        switch (kind_)
        {
            case 0: { const double centre = 0.0058 * std::pow (0.16, m); return centre * std::exp (1.15 * d * (2.0 * s - 1.0)); }                                     // silver: round turns, the same way up as down
            case 1: { const double top = 0.00042 + 0.0011 * (1.0 - m); return top + (0.0022 + 0.0075 * (1.0 - m)) * d * std::pow (u, 3.4); }                          // grey: hangs at the top, falls into the low end and comes back
            case 2: case 3: { const double top = 0.00034 * std::exp (1.2 * (1.0 - m)); return top * std::exp (3.15 * d * (1.0 - u) + 0.9 * (1.0 - m) * (1.0 - d)); }  // black: as far as a clock of 1 to 23 goes
            default: { const double past = kStill - 0.0024 * m; return past + 0.0062 * d * s * s * (1.0 - 0.25 * m) + 0.0009 * (1.0 - d) * (1.0 - 1.6 * m); }        // zero: a reel that is held back and let go
        }
    }
    double fs_ = 48000.0; int kind_ = 0; std::array<Line, 2> wet_, dry_; Turn turn_; Share share_; Glide regen_, manual_, depth_; std::array<Between, 2> back_; std::array<float, 2> dull_ {}, floor_ {}; float soft_ = 0.5f, low_ = 0.01f; bool first_ = true; Rise rise_;
};

// A hand on the volume that turns it up after every stroke, behind it a line that wavers.
class SwellWind : public Machine
{
public:
    static constexpr double kRise[23] { 0.08, 0.10, 0.12, 0.14, 0.17, 0.20, 0.25, 0.30, 0.35, 0.40, 0.50, 0.60, 0.70, 0.80, 0.90, 1.00, 1.20, 1.40, 1.70, 2.00, 2.50, 3.00, 4.00 };
    void prepare (double fs) override { fs_ = fs; for (auto& d : line_) d.prepare (0.04 * fs); depth_.prepare (fs, 25.0); for (auto& h : ear_) h.highpass (fs, 160.0, 0.7); clear(); }
    void clear() noexcept override { for (auto& d : line_) d.clear(); for (auto& h : ear_) h.reset(); turn_.reset(); quick_ = slow_ = 0.0; gone_ = 0.0; gain_ = 0.0; closing_ = false; since_ = 1.0; }
    void aim (const Wind& w, bool now) noexcept override { seconds_ = kRise[std::clamp (w.swell.rise, 0, 22)]; shape_ = w.swell.shape; turn_.rate (fs_, w.hz); depth_.aim (w.depth, now); }
    void tick() noexcept override { depth_.tick(); }
    double opened (double t) const noexcept
    {
        switch (shape_)
        {
            case 0: return (1.0 - std::exp (-4.6 * t)) / 0.98995;                    // quick, then slower and slower
            case 1: { const double u = 5.8 * t; return (1.0 - (1.0 + u) * std::exp (-u)) / 0.97943; }  // two in a row: begins and ends softly
            case 2: return t;
            default: return (std::exp (4.6 * t) - 1.0) / 98.4843;                    // slow, then quicker and quicker
        }
    }
    void run (float* l, float* r, int n, int) noexcept override
    {
        const double up = 1.0 - std::exp (-1.0 / (0.0009 * fs_)), down = 1.0 - std::exp (-1.0 / (0.035 * fs_)), late = 1.0 - std::exp (-1.0 / (0.045 * fs_)), let = 1.0 / (0.006 * fs_);
        for (int i = 0; i < n; ++i)
        {
            // A stroke: the quick ear hears twice what the slow one has got used to, and more than the room makes.
            const double h = std::hypot (ear_[0].process (l[i]), ear_[1].process (r[i])) * 0.7071; quick_ += (h > quick_ ? up : down) * (h - quick_); slow_ += late * (quick_ - slow_); since_ += 1.0 / fs_;
            if (quick_ > 1.75 * slow_ + 0.0032 && since_ > 0.055) { closing_ = true; since_ = 0.0; }
            if (closing_) { gain_ -= let; if (gain_ <= 0.0) { gain_ = 0.0; gone_ = 0.0; closing_ = false; } } else
            {
                // Nothing sounds: the hand turns the volume down and waits. Whatever moves the volume moves it by a hand's pace.
                if (quick_ < 0.0006) gone_ = 0.0; else gone_ = std::min (1.0, gone_ + 1.0 / (seconds_ * fs_)); const double to = opened (gone_); gain_ += std::clamp (to - gain_, -let, let);
            }
            const float d = depth_.next(), g = (float) gain_, w = 0.62f * std::min (1.0f, 3.0f * d); float* const x[2] { l + i, r + i };
            for (size_t c = 0; c < 2; ++c) { line_[c].push (g * *x[c]); const float y = line_[c].curve (fs_ * (0.0078 + 0.0029 * d * wave (turn_.at (0.25 * (double) c)))); *x[c] = (1.0f - 0.45f * w) * g * *x[c] + w * y; } turn_.advance();
        }
    }
private:
    double fs_ = 48000.0, seconds_ = 0.5, quick_ = 0.0, slow_ = 0.0, gone_ = 0.0, gain_ = 0.0, since_ = 1.0; int shape_ = 0; bool closing_ = false; std::array<Line, 2> line_; std::array<dsp::Biquad, 2> ear_; Turn turn_; Glide depth_;
};
} // namespace mr::strymon
