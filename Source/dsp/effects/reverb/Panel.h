#pragma once
// The control panel in front of an engine: level, filters, pre-delay, tone, ducking, hold.
// It finds its knobs by their ids. What sounds is the engine, and every block has one of
// its own; Engine below only keeps the books (which delays there are, how they glide and
// sway, how long the sound lasts) and knows nothing of how they are joined.

#include "Cells.h"
#include "Networks.h"
#include "Parts.h"
#include "Sections.h"

namespace mr::reverb::own
{
struct Space
{
    double decay = 2.0, low = 1.0, lowHz = 250.0, high = 0.5, highHz = 4000.0;   // as in Curve
    double density = 1.0, depth = 0.0, rate = 0.5;                                // 0 .. 2 with 1 as listed, 0 .. 1, Hz
    bool hold = false;
    std::array<double, 8> own {};                                                 // knobs only this engine has
};

class Engine
{
public:
    virtual ~Engine() = default;
    void start (double fs) { fs_ = fs; slots_.clear(); build(); out_.prepare (fs, 40.0); }
    void forget() noexcept
    {
        for (size_t i = 0; i < slots_.size(); ++i) { slots_[i].line->clear(); slots_[i].phase = std::fmod (0.381966 * (double) i, 1.0); }
        empty(); fresh_ = true;
    }
    void aim (const Space& s, bool now) noexcept
    {
        const bool endless = s.hold != now_.hold;
        goal_ = s; now_.hold = s.hold; now_.own = s.own;
        if (now || endless) now_ = s;
        still_ = false;
        if (now) { design(); still_ = true; out_.snap(); lay (true); }
    }
    void tick() noexcept
    {
        if (! still_)
        {
            bool there = true;
            const auto go = [&there] (double& v, double goal) { v += 0.03 * (goal - v); if (std::abs (goal - v) < 1.0e-3 * std::abs (goal) + 1.0e-6) v = goal; else there = false; };
            double rate = 1.0 / now_.decay; go (rate, 1.0 / goal_.decay); now_.decay = rate < 1.0e-8 ? kNever : 1.0 / rate;
            go (now_.low, goal_.low); go (now_.lowHz, goal_.lowHz); go (now_.high, goal_.high); go (now_.highHz, goal_.highHz);
            go (now_.density, goal_.density); go (now_.depth, goal_.depth); go (now_.rate, goal_.rate);
            if (there) now_ = goal_;
            still_ = there;
            design();
        }
        out_.tick(); move(); lay (fresh_); fresh_ = false;
    }
    float loudness() noexcept { return out_.next(); }
    double shown (double hz) const noexcept { return now_.hold ? kNever : model_.decay (hz, fs_, 0.1); }

protected:
    virtual void build() = 0;                               // prepare and list every delay
    virtual void empty() noexcept {}                        // silence in what is no listed delay
    virtual void design() noexcept = 0;                     // losses and gains for now_
    virtual void move() noexcept {}                         // once per grid step
    // A delay of `ms`; `sway`: how far it moves at full depth, in ms, on a sine of its own.
    void add (Line& line, double ms, double sway = 0.0, double most = 1.0) { line.prepare (fs_, ms * most + 2.0 * sway + 2.0); slots_.push_back ({ &line, ms, sway, 0.0, 1.0 + 0.07 * (double) ((5 * slots_.size()) % 9) }); }
    // `free`: the engine moves this one itself, also between the samples.
    void length (size_t slot, double ms, bool free = false) noexcept { slots_[slot].ms = ms; slots_[slot].free = free; }
    // A short decay needs shorter ways; `ms` is the longest one in a loop.
    void fit (double ms) noexcept { scale_ = std::clamp (now_.decay / (0.008 * ms), 0.12, 1.0); }
    void lose (Loss& f, double ms) const noexcept { f.corners (fs_, now_.lowHz, now_.highHz); f.set (0.001 * ms * scale_, now_.decay, now_.low, now_.high); }
    // Longer tails hold more energy; part of that is taken back. `ms`: one pass.
    void even (double gain, double ms) noexcept
    {
        model_.corners (fs_, now_.lowHz, now_.highHz); model_.set (0.1, now_.decay, now_.low, now_.high);
        if (! now_.hold) out_.set (gain * std::pow (1.0 - std::pow (10.0, -0.006 * ms * scale_ / std::min (now_.decay, 60.0)), 0.3));
    }
    double fs_ = 48000.0, scale_ = 1.0, pull_ = 0.0;        // pull_: all delays longer or shorter by this part
    Space now_, goal_;

private:
    struct Slot { Line* line; double ms, sway, phase, speed; bool free = false; };
    void lay (bool now) noexcept
    {
        for (auto& s : slots_)
        {
            s.phase += now_.rate * s.speed * kGrid / fs_; s.phase -= std::floor (s.phase);
            double to = 0.001 * s.ms * scale_ * fs_; if (! s.free) to = std::round (to);
            if (now_.depth > 0.0 && ! now_.hold) to += to * pull_ + now_.depth * std::min (s.sway, 0.2 * s.ms * scale_) * 0.001 * fs_ * std::sin (2.0 * kPi * s.phase);
            if (now) s.line->jump (to); else s.line->to (to);
        }
    }
    std::vector<Slot> slots_;
    Loss model_;
    Glide out_;
    bool still_ = false, fresh_ = true;
};

template <typename E>
class Panel : public ReverbBlock
{
public:
    explicit Panel (const EffectInfo& info) : ReverbBlock (info)
    {
        const auto find = [&info] (std::initializer_list<const char*> ids)
        {
            for (size_t i = 0; i < info.params.size(); ++i) for (const char* id : ids) if (info.params[i].id == id) return (int) i;
            return -1;
        };
        time_ = find ({ "time", "decay" }); level_ = find ({ "level" }); direct_ = find ({ "direct" }); wetP_ = find ({ "wet" }); dryP_ = find ({ "dry" }); mix_ = find ({ "mix" });
        tone_ = find ({ "tone" }); density_ = find ({ "density", "diffusion" }); predelay_ = find ({ "predelay" }); depth_ = find ({ "moddepth", "modulation", "motion", "motrange", "mod" });
        rate_ = find ({ "modrate", "motrate", "rate", "speedrate" }); lowfreq_ = find ({ "lowfreq" }); lowgain_ = find ({ "lowgain" }); damping_ = find ({ "damping" });
        lowdamp_ = find ({ "lowdamp" }); highdamp_ = find ({ "highdamp" }); lowcut_ = find ({ "lowcut" }); highcut_ = find ({ "highcut" }); locut_ = find ({ "locut" }); hicut_ = find ({ "hicut" });
        sens_ = find ({ "ducksens" }); duckpre_ = find ({ "duckpre" }); duckpost_ = find ({ "duckpost" }); ducking_ = find ({ "ducking" }); hold_ = find ({ "hold" }); trails_ = find ({ "trails", "carryover" });
        for (size_t k = 0; k < own_.size(); ++k) own_[k] = k >= std::size (E::kOwn) || E::kOwn[k] == nullptr ? -1 : find ({ E::kOwn[k] });
        for (const auto& p : info.params) spec_.push_back ({ p.min, p.max, p.def });
    }

protected:
    void build() override
    {
        engine_.start (fs_); low_.prepare (fs_); high_.prepare (fs_); tilt_.prepare (fs_); delay_.prepare (fs_, predelay_ >= 0 ? spec_[(size_t) predelay_].max : 1.0);
        ducker_.prepare (fs_, 5.0, 200.0); pre_.prepare (fs_, 25.0); post_.prepare (fs_, 25.0); feed_.prepare (fs_, 10.0);
    }
    void clear() noexcept override { engine_.forget(); low_.clear(); high_.clear(); tilt_.clear(); delay_.clear(); ducker_.clear(); before_.snap (1.0); after_.snap (1.0); }
    void settings (bool now) noexcept override
    {
        const auto v = [this] (int i, double other) { return i < 0 ? other : value (i); };
        if (mix_ >= 0)       mix (value (mix_), LineSection::gain (v (level_, 0.0)));
        else if (wetP_ >= 0) levels (0.1 * v (dryP_, 10.0), 0.1 * value (wetP_));
        else                 levels (0.01 * v (direct_, 100.0), 0.01 * v (level_, 50.0));

        const Curve& c = E::kCurve; Space s;
        s.hold = hold_ >= 0 && isOn (hold_); s.decay = s.hold ? kNever : v (time_, c.mid);
        s.low = c.low; s.lowHz = c.lowHz; s.high = c.high; s.highHz = c.highHz;
        if (lowdamp_ >= 0) { s.low = StudioSection::damped (c.low, value (lowdamp_)); s.high = StudioSection::damped (c.high, value (highdamp_)); }
        if (lowgain_ >= 0) { s.low = bassRatio (c.low, value (lowgain_)); s.lowHz = value (lowfreq_); }
        if (damping_ >= 0) s.highHz = spec_[(size_t) damping_].max > 100.0f ? c.highHz * value (damping_) / spec_[(size_t) damping_].usual : dampingCorner (value (damping_), 4.0 * c.highHz, c.highHz, 0.25 * c.highHz);
        const bool tilted = tone_ >= 0 && spec_[(size_t) tone_].min < 0.0f;
        if (tone_ >= 0 && ! tilted) s.high = trebleRatio (c.high, value (tone_));
        if (density_ >= 0) { const auto& d = spec_[(size_t) density_]; s.density = d.usual < d.max ? densityOf (value (density_), d.min, d.max, d.usual) : value (density_) / d.max; }
        s.depth = depth_ >= 0 ? value (depth_) / spec_[(size_t) depth_].max : E::kDepth; s.rate = v (rate_, E::kRate);
        for (size_t k = 0; k < own_.size(); ++k) s.own[k] = v (own_[k], 0.0);
        engine_.aim (s, now);
        for (int b = 0; b < kBands; ++b) show (b, s.hold ? kNever : engine_.shown (kBandHz[b]));

        if (locut_ >= 0)
        {
            low_.set (25.0 * std::pow (24.0, 0.1 * value (locut_)), value (locut_) > 1.0e-3, now); high_.set (18000.0 * std::pow (1.0 / 12.0, 0.1 * value (hicut_)), value (hicut_) > 1.0e-3, now);
        }
        else if (lowcut_ >= 0) { low_.set (value (lowcut_), ! atMin (lowcut_), now); high_.set (value (highcut_), ! atMax (highcut_), now); }
        front_ = direct_ >= 0 || locut_ >= 0;
        tilt_.set (tilted ? 6.0 / 50.0 * value (tone_) : 0.0, now);
        delay_.set (v (predelay_, 0.0), now);
        ducker_.threshold (sens_ >= 0 ? -10.0 - 0.5 * value (sens_) : -34.0);
        pre_.set (0.3 * v (duckpre_, 0.0)); post_.set (ducking_ >= 0 ? 0.22 * value (ducking_) : 0.3 * v (duckpost_, 0.0)); feed_.set (s.hold ? 0.0 : 1.0);
        if (now) { pre_.snap(); post_.snap(); feed_.snap(); }
        trails (trails_ < 0 || isOn (trails_), s.hold ? kNever : s.decay * std::max ({ 1.0, s.low, s.high }) * E::kLonger + 0.001 * v (predelay_, 0.0) + E::kLate);
    }
    void tick() noexcept override
    {
        engine_.tick(); low_.tick(); high_.tick(); tilt_.tick(); ducker_.tick(); pre_.tick(); post_.tick(); feed_.tick();
        before_.set (ducker_.gain (pre_.end())); before_.tick(); after_.set (ducker_.gain (post_.end())); after_.tick();
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid];
        ducker_.listen (l, r, n);
        for (int i = 0; i < n; ++i) { x[0][i] = l[i]; x[1][i] = r[i]; }
        if (front_) { low_.process (x[0], x[1], n); high_.process (x[0], x[1], n); }
        delay_.process (x[0], x[1], n);
        for (int i = 0; i < n; ++i) { const float g = before_.next() * feed_.next(); x[0][i] *= g; x[1][i] *= g; }
        engine_.process (x[0], x[1], outL, outR, n);
        for (int i = 0; i < n; ++i) { const float g = after_.next() * engine_.loudness(); outL[i] *= g; outR[i] *= g; }
        if (! front_) { low_.process (outL, outR, n); high_.process (outL, outR, n); }
        tilt_.process (outL, outR, n);
    }

private:
    struct Range { float min, max, usual; };
    E engine_;
    std::vector<Range> spec_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
    Tilt tilt_;
    PreDelay delay_;
    Ducker ducker_;
    Glide before_, after_, pre_, post_, feed_;             // the first two are not prepared: they follow at once
    int time_, level_, direct_, wetP_, dryP_, mix_, tone_, density_, predelay_, depth_, rate_, lowfreq_, lowgain_, damping_, lowdamp_, highdamp_, lowcut_, highcut_, locut_, hicut_, sens_, duckpre_, duckpost_, ducking_, hold_, trails_;
    std::array<int, 8> own_ {};
    bool front_ = false;
};
} // namespace mr::reverb::own
