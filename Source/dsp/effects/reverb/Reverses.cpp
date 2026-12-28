// Reverbs that come before the end instead of after the beginning. Each turns time round in its own way:
//
//   Back Bloom    a list of 96 reflections a side that grow towards a sudden last one: every sound swells
//                 for the same time, soft or loud, and a new note may cut what still swells
//   Vanish        two tanks take turns: a note gets an empty tank whose door opens slowly and falls shut,
//                 at a set time or when the next note is due. The played sound itself is left out
//   Two Skies     the last stretch of sound read backwards, and a hall, side by side or one into the other
//   Long Return   an echo with feedback, a growing burst for each of its repeats, a hall behind them that
//                 can be held and is let go slowly
//   Held Air      catches a note or chord at its height, keeps it, and slides from it to the next one
#include "HeldGrains.h"
#include "ReverseParts.h"
#include "../delay/Backward.h"
#include "../filter/Strikes.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;
using namespace reverses;

ParamSpec lowCut (std::string id, std::string name, float def)  { return logParam (std::move (id), std::move (name), Unit::hertz, 20, 1000, def); }
ParamSpec highCut (std::string id, std::string name, float def) { return logParam (std::move (id), std::move (name), Unit::hertz, 600, 16000, def); }
ParamSpec length (std::string id, std::string name, float min, float max, float def) { return logParam (std::move (id), std::move (name), Unit::milliseconds, min, max, def, true); }

// ------------------------------------------------------------------------------------------
class BackBloom : public ReverbBlock
{
public:
    enum { timeP, mixP, toneP, riseP, smearP, cutP, lowCutP, tailP, modP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;

protected:
    void build() override
    {
        rising_.prepare (fs_, 3.05 * fs_, 0xB10u); watch_.prepare (fs_); watch_.setThreshold (-46.0); edges_.prepare (fs_); wow_.prepare (fs_, 0x77u); air_.prepare (fs_, 0.8); tail_.prepare (fs_, 25.0); smear_.prepare (fs_, 25.0);
        constexpr double ms[2][4] { { 3.1, 7.3, 12.7, 19.9 }, { 3.7, 6.7, 13.9, 18.7 } };
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) cloud_[c][k].prepare (0.001 * ms[c][k] * fs_);
    }
    void clear() noexcept override { rising_.clear(); watch_.reset(); edges_.clear(); wow_.clear(); air_.clear(); for (auto& c : cloud_) for (auto& p : c) p.clear(); }
    void settings (bool now) noexcept override
    {
        const double seconds = 0.001 * value (timeP);
        rising_.design (seconds * fs_, 10.0 + 0.44 * value (riseP), now);
        edges_.set (value (lowCutP), value (toneP), now); wow_.set (0.6, 0.35 * value (modP), 0.4, now);
        air_.set (0.4 + 0.03 * value (tailP), 5200.0, now); tail_.set (0.011 * value (tailP)); smear_.set (0.0062 * value (smearP));
        if (now) { tail_.snap(); smear_.snap(); }
        mix (value (mixP), dsp::dbToGain (value (levelP)));
        trails (isOn (trailsP), seconds + 0.4 + (value (tailP) > 0.0f ? 0.4 + 0.03 * value (tailP) : 0.0));
        for (int b = 0; b < kBands; ++b) show (b, seconds);
    }
    void tick() noexcept override { edges_.tick(); wow_.tick(); air_.tick (0.6); tail_.tick(); smear_.tick(); }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid];
        const bool cutting = isOn (cutP);
        for (int i = 0; i < n; ++i)
        {
            if (watch_.process (0.5 * (l[i] + r[i])) && cutting) rising_.cut();
            const float g = smear_.next(); float a = l[i], b = r[i];
            for (auto& p : cloud_[0]) a = p.run (a, g);
            for (auto& p : cloud_[1]) b = p.run (b, g);
            x[0][i] = a; x[1][i] = b;
        }
        rising_.process (x[0], x[1], outL, outR, n);
        for (int i = 0; i < n; ++i) { outL[i] *= 2.0f; outR[i] *= 2.0f; }
        // What may stay after the end: a short room that only hears the swell.
        for (int i = 0; i < n; ++i) { float a = outL[i], b = outR[i]; air_.run (a, b); const float t = tail_.next(); outL[i] += t * a; outR[i] += t * b; }
        edges_.process (outL, outR, n); wow_.process (outL, outR, n);
    }
private:
    Rising<96> rising_;
    filter::Strikes watch_;
    Edges edges_;
    Wow wow_;
    Air air_;
    Pass cloud_[2][4];
    Glide tail_, smear_;
};

// ------------------------------------------------------------------------------------------
class Vanish : public ReverbBlock
{
public:
    enum { lengthP, liveP, levelP, followP, dryP, riseP, lowCutP, sensP, trailsP };
    using ReverbBlock::ReverbBlock;

protected:
    void build() override { for (auto& t : lane_) t.air.prepare (fs_, 1.0); watch_.prepare (fs_); edges_.prepare (fs_); late_[0].prepare (0.012 * fs_); late_[1].prepare (0.012 * fs_); shut_ = (float) (1.0 - std::exp (-1.0 / (0.0025 * fs_))); }
    void clear() noexcept override
    {
        for (auto& t : lane_) { t.air.clear(); t.gain = 0.0f; t.age = 0.0; t.running = false; }
        watch_.reset(); edges_.clear(); for (auto& m : late_) m.clear(); now_ = 0; since_ = 1.0e9; gap_ = 0.0;
    }
    void settings (bool now) noexcept override
    {
        watch_.setThreshold (-24.0 - 0.36 * value (sensP));
        for (auto& t : lane_) t.air.set (std::max (3.0, 0.004 * value (lengthP)), between (1300.0, 14000.0, 0.01 * value (liveP)), now);
        edges_.set (value (lowCutP), between (2600.0, 15000.0, 0.01 * value (liveP)), now);
        levels (isOn (dryP) ? 1.0 : 0.0, dsp::dbToGain (value (levelP)));
        trails (isOn (trailsP), 0.001 * value (lengthP) + 0.1);
        for (int b = 0; b < kBands; ++b) show (b, 0.001 * value (lengthP));
    }
    void tick() noexcept override { for (auto& t : lane_) t.air.tick (0.8); edges_.tick(); }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const int late = (int) (0.006 * fs_);
        for (int i = 0; i < n; ++i)
        {
            since_ += 1.0;
            if (watch_.process (0.5 * (l[i] + r[i])))
            {
                // The time between two notes is where the next one is expected.
                if (since_ < 4.2 * fs_) gap_ = gap_ > 0.0 && since_ > 0.5 * gap_ && since_ < 2.0 * gap_ ? 0.5 * (gap_ + since_) : since_;
                since_ = 0.0;
                lane_[now_].running = false; now_ ^= 1;
                Lane& t = lane_[now_]; t.air.clear(); t.gain = 0.0f; t.age = 0.0; t.running = true;
                t.length = isOn (followP) && gap_ > 0.1 * fs_ ? std::clamp (gap_ - 0.004 * fs_, 0.1 * fs_, 4.0 * fs_) : 0.001 * value (lengthP) * fs_;
            }
            // The tank hears the note six milliseconds late, with its very beginning.
            late_[0].write (l[i]); late_[1].write (r[i]);
            const float a = late_[0].at (late), b = late_[1].at (late);
            float sum[2] {};
            for (int k = 0; k < 2; ++k)
            {
                Lane& t = lane_[k];
                if (! t.running && t.gain <= 1.0e-6f) { t.gain = 0.0f; continue; }
                float want = 0.0f;
                if (t.running)
                {
                    t.age += 1.0; const double u = t.age / t.length;
                    if (u >= 1.0) t.running = false; else want = rise (u);
                }
                // It opens along the curve and shuts within eight milliseconds.
                t.gain = want >= t.gain ? want : t.gain + shut_ * (want - t.gain);
                float x = t.running ? a : 0.0f, y = t.running ? b : 0.0f; t.air.run (x, y);
                sum[0] += t.gain * x; sum[1] += t.gain * y;
            }
            outL[i] = 2.6f * sum[0]; outR[i] = 2.6f * sum[1];
        }
        edges_.process (outL, outR, n);
    }
private:
    struct Lane { Air air; float gain = 0.0f; double age = 0.0, length = 48000.0; bool running = false; };
    // 40 dB from the first moment to the last at the middle of Rise.
    float rise (double u) const noexcept { return (float) std::pow (u, 0.6 + 0.032 * value (riseP)); }
    Lane lane_[2];
    filter::Strikes watch_;
    Edges edges_;
    Ring late_[2];
    double since_ = 1.0e9, gap_ = 0.0;
    float shut_ = 0.01f;
    int now_ = 0;
};

// ------------------------------------------------------------------------------------------
class TwoSkies : public ReverbBlock
{
public:
    enum { reverseP, decayP, balanceP, mixP, routeP, lowCutAP, lowCutBP, toneAP, toneBP, waitP, spreadP, modP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;

protected:
    void build() override
    {
        for (auto& m : line_) m.prepare (delay::Backward::reach (2.02 * fs_, fs_) + 0.04 * fs_);
        back_.prepare (fs_); air_.prepare (fs_, 1.25); first_.prepare (fs_); second_.prepare (fs_); change_.prepare (fs_); wow_.prepare (fs_, 0x99u);
        for (auto* g : { &a_, &b_, &through_, &wide_ }) g->prepare (fs_, 25.0);
        for (auto& m : wait_) m.prepare (0.52 * fs_);
        constexpr double ms[2][3] { { 11.3, 23.9, 37.1 }, { 13.1, 21.7, 41.3 } };
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) cloud_[c][k].prepare (0.001 * ms[c][k] * fs_);
    }
    void clear() noexcept override
    {
        for (auto& m : line_) m.clear(); back_.clear(); air_.clear(); first_.clear(); second_.clear(); wow_.clear(); for (auto& m : wait_) m.clear();
        for (auto& c : cloud_) for (auto& p : c) p.clear();
        waitNow_ = waitOld_ = -1; waitFade_ = 1.0f;
    }
    void settings (bool now) noexcept override
    {
        change_.ask (choice (routeP), now); route (now);
        back_.length (0.001 * value (reverseP) * fs_);
        air_.set (value (decayP), 0.62 * value (toneBP), now); first_.set (value (lowCutAP), value (toneAP), now); second_.set (value (lowCutBP), value (toneBP), now);
        wow_.set (0.4, 0.4 * value (modP), 0.5, now); depth_ = 0.02 * value (modP); wide_.set (0.01 * value (spreadP)); if (now) wide_.snap();
        const int w = std::max (1, (int) (0.001 * value (waitP) * fs_));
        if (w != waitNow_) { waitOld_ = waitNow_ < 0 ? w : waitNow_; waitNow_ = w; waitFade_ = now ? 1.0f : 0.0f; }
        mix (value (mixP), dsp::dbToGain (value (levelP)));
        trails (isOn (trailsP), 0.0022 * value (reverseP) + value (decayP) + 0.3);
        for (int b = 0; b < kBands; ++b) show (b, value (decayP));
    }
    void route (bool now) noexcept
    {
        const double m = 0.01 * value (balanceP);
        a_.set (std::min (1.0, 2.0 * (1.0 - m))); b_.set (std::min (1.0, 2.0 * m)); through_.set (change_.program() == 1 ? 1.0 : 0.0);
        if (now) for (auto* g : { &a_, &b_, &through_ }) g->snap();
    }
    void tick() noexcept override
    {
        if (change_.tick()) { route (true); air_.clear(); }
        air_.tick (depth_); first_.tick(); second_.tick(); wow_.tick(); for (auto* g : { &a_, &b_, &through_, &wide_ }) g->tick();
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float sky[2][kGrid], hall[2][kGrid];
        for (int i = 0; i < n; ++i)
        {
            const float x[2] { l[i], r[i] };
            back_.step (line_[0], line_[1], false);
            for (int c = 0; c < 2; ++c)
            {
                line_[c].write (x[c]);
                float v = (float) back_.read (line_[c], 0.0);
                for (auto& p : cloud_[c]) v = p.run (v, 0.6f);
                sky[c][i] = v;
            }
        }
        first_.process (sky[0], sky[1], n); wow_.process (sky[0], sky[1], n);
        for (int i = 0; i < n; ++i)
        {
            const float s = through_.next(); waitFade_ = std::min (1.0f, waitFade_ + (float) (1.0 / (0.03 * fs_)));
            for (int c = 0; c < 2; ++c)
            {
                wait_[c].write (s * 1.3f * sky[c][i] + (1.0f - s) * (c == 0 ? l[i] : r[i]));
                hall[c][i] = wait_[c].at (waitNow_); if (waitFade_ < 1.0f) hall[c][i] = waitFade_ * hall[c][i] + (1.0f - waitFade_) * wait_[c].at (waitOld_);
            }
            air_.run (hall[0][i], hall[1][i]);
        }
        second_.process (hall[0], hall[1], n);
        for (int i = 0; i < n; ++i)
        {
            const float a = 0.72f * a_.next(), b = 1.25f * b_.next(), m = 0.5f * (hall[0][i] + hall[1][i]), w = wide_.next();
            outL[i] = a * sky[0][i] + b * (m + w * (hall[0][i] - m)); outR[i] = a * sky[1][i] + b * (m + w * (hall[1][i] - m));
        }
        change_.process (outL, outR, n);
    }
private:
    delay::Line line_[2];
    delay::Backward back_;
    Air air_;
    Edges first_, second_;
    Changeover change_;
    Wow wow_;
    Pass cloud_[2][3];
    Ring wait_[2];
    Glide a_, b_, through_, wide_;
    double depth_ = 0.3;
    float waitFade_ = 1.0f;
    int waitNow_ = -1, waitOld_ = 1;
};

// ------------------------------------------------------------------------------------------
class LongReturn : public ReverbBlock
{
public:
    enum { timeP, feedbackP, decayP, toneP, mixP, holdP, letGoP, bodyP, lowCutP, modP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;

protected:
    void build() override
    {
        for (auto& e : echo_) e.prepare (2.1 * fs_); rising_.prepare (fs_, 1.6 * fs_, 0x10E6u); air_.prepare (fs_, 1.4); edges_.prepare (fs_); keeper_.prepare (fs_, 0.7);
        for (auto* g : { &again_, &body_ }) g->prepare (fs_, 25.0);
        for (auto& t : thin_) t.set (fs_, 60.0);
        constexpr double ms[2][3] { { 5.9, 11.3, 23.1 }, { 6.7, 12.7, 20.3 } };
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) cloud_[c][k].prepare (0.001 * ms[c][k] * fs_);
    }
    void clear() noexcept override
    {
        for (auto& e : echo_) e.clear(); rising_.clear(); held_ = false; going_ = left_ = 0.0; air_.hold (false); air_.clear(); edges_.clear(); keeper_.clear(); for (auto& c : cloud_) for (auto& p : c) p.clear(); for (auto& t : thin_) t.reset();
        for (auto& d : dull_) d.s = 0.0f;
    }
    void settings (bool now) noexcept override
    {
        time_.set (0.001 * value (timeP) * fs_, now); rising_.design (std::min (0.92 * value (timeP) * 0.001, 1.5) * fs_, 30.0, now);
        again_.set (0.0093 * value (feedbackP)); body_.set (0.01 * value (bodyP)); if (now) { again_.snap(); body_.snap(); }
        edges_.set (value (lowCutP), value (toneP), now);
        const bool hold = isOn (holdP);
        // Let go: what was held fades in the time set for it, whatever the decay says.
        if (held_ && ! hold) going_ = left_ = value (letGoP);
        held_ = hold; air_.hold (hold); set (now);
        mix (value (mixP), dsp::dbToGain (value (levelP)));
        const double g = std::max (0.001, 0.0093 * value (feedbackP));
        trails (isOn (trailsP), held_ ? kNever : 0.001 * value (timeP) * (1.0 + 3.0 / std::max (0.03, -std::log10 (g))) + std::max ((double) value (decayP), going_) + 0.5);
        for (int b = 0; b < kBands; ++b) show (b, held_ ? kNever : value (decayP));
    }
    void set (bool now) noexcept { air_.set (going_ > 0.0 ? std::max (going_, 0.2) : value (decayP), 0.7 * value (toneP), now); }
    void tick() noexcept override
    {
        if (going_ > 0.0) { left_ -= kGrid / fs_; if (left_ <= 0.0) { going_ = left_ = 0.0; set (false); } }
        at_.aim (time_.tick()); air_.tick (0.02 * value (modP)); edges_.tick(); again_.tick(); body_.tick();
        for (auto& d : dull_) d.k = (float) Dull::of (std::min (9000.0, 1.3 * value (toneP)), fs_);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float loop[2][kGrid], x[2][kGrid];
        for (int i = 0; i < n; ++i)
        {
            const double at = std::max (8.0, at_.next()); const float g = again_.next();
            for (int c = 0; c < 2; ++c) loop[c][i] = (float) thin_[c].high ((c == 0 ? l[i] : r[i]) + g * dull_[c].run (echo_[c].read (at)));
            // The loop crosses from side to side; it is kept from growing sample by sample.
            echo_[0].write (tame (loop[1][i])); echo_[1].write (tame (loop[0][i]));
            for (int c = 0; c < 2; ++c) { float v = loop[c][i]; for (auto& p : cloud_[c]) v = p.run (v, 0.55f); x[c][i] = v; }
        }
        rising_.process (x[0], x[1], outL, outR, n);
        for (int i = 0; i < n; ++i)
        {
            float a = 1.6f * outL[i], b = 1.6f * outR[i]; air_.run (a, b);
            const float s = body_.next(); outL[i] = 1.15f * outL[i] + s * 1.5f * a; outR[i] = 1.15f * outR[i] + s * 1.5f * b;
        }
        edges_.process (outL, outR, n); keeper_.process (outL, outR, n);
    }
private:
    Ring echo_[2];
    Rising<72> rising_;
    Air air_;
    Edges edges_;
    Stretch time_;
    Mover at_;
    Keeper keeper_;
    Pass cloud_[2][3];
    Dull dull_[2];
    dsp::OnePole thin_[2];
    Glide again_, body_;
    double going_ = 0.0, left_ = 0.0;
    bool held_ = false;
};

// ------------------------------------------------------------------------------------------
class HeldAir : public ReverbBlock
{
public:
    enum { freezeP, modeP, riseP, slideP, effectP, dryP, fallP, airP, toneP, sensP, levelP };
    using ReverbBlock::ReverbBlock;

protected:
    void build() override
    {
        for (auto& v : lane_) v.grains.prepare (fs_, kPiece); tracker_.prepare (fs_); tracker_.setRange (pitch::NoteRange::full()); watch_.prepare (fs_); air_.prepare (fs_, 1.0); edges_.prepare (fs_); share_.prepare (fs_, 25.0);
    }
    void clear() noexcept override
    {
        for (auto& v : lane_) { v.grains.clear(); v.hertz = 0.0; v.gain = 0.0f; }
        tracker_.reset(); watch_.reset(); air_.clear(); edges_.clear(); now_ = 0; due_ = -1; whole_ = 0.0f; at_ = 1.0; ratio_ = 0.0; pressed_ = taken_ = false;
    }
    void settings (bool now) noexcept override
    {
        watch_.setThreshold (-24.0 - 0.36 * value (sensP)); share_.set (0.01 * value (airP)); if (now) share_.snap();
        air_.set (2.6, 0.7 * value (toneP), now); edges_.set (35.0, value (toneP), now);
        const double g = dsp::dbToGain (value (levelP)); levels (0.01 * value (dryP) * g, 0.0115 * value (effectP) * g);
        // In Switch the air is there while the foot is down. In Every Note the foot keeps what is there.
        const bool foot = isOn (freezeP);
        if (foot && ! pressed_ && choice (modeP) == 0) due_ = std::max (0, (int) (kCaught * fs_) - watch_.since());
        pressed_ = foot;
        trails (true, held() ? kNever : 0.007 * value (fallP) + 2.7);
        for (int b = 0; b < kBands; ++b) show (b, held() ? kNever : 0.007 * value (fallP));
    }
    bool held() const noexcept { return isOn (freezeP); }
    void tick() noexcept override { air_.tick (0.3); edges_.tick(); share_.tick(); }   // little movement: a held tone would swim in it
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const bool every = choice (modeP) == 1;
        const double upTo = 1000.0 / (value (riseP) * fs_), slide = 1000.0 / (std::max (30.0, (double) value (slideP)) * fs_);
        const float fall = (float) (1.0 - std::exp (-1000.0 / (value (fallP) * fs_)));
        for (int i = 0; i < n; ++i)
        {
            const double x = 0.5 * (l[i] + r[i]);
            tracker_.push (x);
            for (auto& v : lane_) v.grains.hear (l[i], r[i]);
            // A note is caught as soon as there is enough of it.
            if (watch_.process (x) && (every ? ! pressed_ : due_ == kWaiting)) due_ = (int) (kCaught * fs_);
            if (due_ >= 0 && due_ != kWaiting && --due_ < 0) { if (watch_.alive()) take(); else if (! every) due_ = kWaiting; }
            const bool sounding = every ? pressed_ || watch_.alive() : pressed_ && lane_[now_].grains.there();
            if (sounding && taken_) whole_ = std::min (1.0f, whole_ + (float) upTo); else { whole_ -= fall * whole_; if (whole_ < 1.0e-5f) { whole_ = 0.0f; taken_ = taken_ && sounding; } }
            float a = 0.0f, b = 0.0f;
            if (whole_ > 0.0f)
            {
                at_ = std::min (1.0, at_ + slide);
                const double p = smooth (at_); const float w = whole_ * whole_ * (3.0f - 2.0f * whole_);
                for (int k = 0; k < 2; ++k)
                {
                    const bool newer = k == now_; const double g = newer ? std::sin (0.5 * kPi * p) : std::cos (0.5 * kPi * p);
                    if (! newer && at_ >= 1.0) continue;
                    float u, v; lane_[k].grains.play (u, v, std::exp2 (ratio_ * (newer ? p - 1.0 : p)));
                    a += (float) g * u; b += (float) g * v;
                }
                a *= w; b *= w;
            }
            float c = 1.5f * a, d = 1.5f * b; air_.run (c, d);
            const float s = share_.next();
            outL[i] = (1.0f - 0.4f * s) * a + s * 1.1f * c; outR[i] = (1.0f - 0.4f * s) * b + s * 1.1f * d;
        }
        edges_.process (outL, outR, n);
    }
private:
    static constexpr int kWaiting = 1 << 30;
    static constexpr double kPiece = 0.21, kCaught = 0.225;   // seconds
    struct Lane { HeldGrains grains; double hertz = 0.0; float gain = 0.0f; };
    void take() noexcept
    {
        due_ = -1;
        const bool ringing = taken_ && whole_ > 0.02f;
        const double before = lane_[now_].hertz;
        now_ ^= 1; Lane& v = lane_[now_];
        v.grains.take (1.0, kPiece); v.hertz = tracker_.sure() && tracker_.clarity() > 0.85 ? tracker_.hertz() : 0.0; taken_ = true;
        // Two single notes slide into each other; a chord has no one pitch and is faded over.
        ratio_ = ringing && before > 0.0 && v.hertz > 0.0 ? std::clamp (std::log2 (v.hertz / before), -1.0, 1.0) : 0.0;
        at_ = ringing ? 0.0 : 1.0;
    }
    Lane lane_[2];
    pitch::Tracker tracker_;
    filter::Strikes watch_;
    Air air_;
    Edges edges_;
    Glide share_;
    double at_ = 1.0, ratio_ = 0.0;
    float whole_ = 0.0f;
    int now_ = 0, due_ = -1;
    bool pressed_ = false, taken_ = false;
};
} // namespace

void addReverses (Registry& r)
{
    EffectInfo i;
    i.method = Method::behavioural;
    i.id = "reverb.back-bloom"; i.name = "Back Bloom"; i.reference = "Electro-Harmonix Oceans 11, reverse mode";
    i.note = "Every sound grows for the set time and stops: a list of reflections that get louder up to the last one, behind a short cloud. New Note Cuts keeps an old chord from swelling into the next. "
             "Our own design after the published behaviour; curve, density and ranges are ours. Tail puts a short room behind the end.";
    i.params = { length ("time", "Time", 100, 3000, 750), percent ("mix", "Mix", 58), highCut ("tone", "Tone", 6500), percent ("rise", "Rise", 45), percent ("smear", "Smear", 75), turnedOn ("cut", "New Note Cuts"),
                 lowCut ("lowcut", "Low Cut", 60), percent ("tail", "Tail", 0), percent ("mod", "Mod", 15), outLevel(), tailSwitch() };
    addBlock<BackBloom> (r, i);

    i.id = "reverb.vanish"; i.name = "Vanish"; i.reference = "DigiTech Polara, Reverse type";
    i.note = "The note is gone and only its reverb comes, from nothing to full: each note fills an empty tank whose door opens slowly and falls shut, after the set time or, with Follow Playing, when the next note is due. "
             "Follows the published controls (Level, Liveliness, Decay); how it is made is ours. Dry Sound brings the note back.";
    i.params = { length ("length", "Decay", 120, 4000, 800), percent ("liveliness", "Liveliness", 60), outLevel(), turnedOn ("follow", "Follow Playing"), toggle ("dry", "Dry Sound"), percent ("rise", "Rise", 45),
                 lowCut ("lowcut", "Low Cut", 30), percent ("sens", "Sensitivity", 60), tailSwitch() };
    addBlock<Vanish> (r, i);

    i.id = "reverb.two-skies"; i.name = "Two Skies"; i.reference = "Source Audio Ventris Dual Reverb, reverse engine with a second one";
    i.note = "Two spaces at once: the last stretch of sound read backwards through a cloud, and a hall. Side by side, or the first into the second, each with a low cut and a tone, so a bass can keep its lows out of one of them. "
             "Our own design after the published idea of two independent engines; both engines and all ranges are ours.";
    i.params = { length ("reverse", "Reverse Time", 80, 2000, 620), logParam ("decay", "Hall Decay", Unit::seconds, 0.3f, 20, 3.2f), percent ("balance", "Reverse / Hall", 45), percent ("mix", "Mix", 50), choices ("route", "Route", { "Side by Side", "Reverse into Hall" }, 0),
                 lowCut ("lowcuta", "Reverse Low Cut", 160), lowCut ("lowcutb", "Hall Low Cut", 90), highCut ("tonea", "Reverse Tone", 7000), highCut ("toneb", "Hall Tone", 6000), linear ("wait", "Hall Predelay", Unit::milliseconds, 0, 500, 20, true),
                 percent ("spread", "Hall Width", 100), percent ("mod", "Mod", 20), outLevel(), tailSwitch() };
    addBlock<TwoSkies> (r, i);

    i.id = "reverb.long-return"; i.name = "Long Return"; i.reference = "Electro-Harmonix Cathedral, reverse mode";
    i.note = "The delay time is the length of the swell: every repeat of the echo comes as a burst of its own that grows into its beat, with a hall behind it. Infinite holds the hall while you play on, and Let Go sets how slowly it leaves. "
             "Feedback, delay up to two seconds and the infinite switch are published; the rest is ours.";
    i.params = { length ("time", "Time", 60, 2000, 560), percent ("feedback", "Feedback", 40), logParam ("decay", "Reverb Time", Unit::seconds, 0.3f, 20, 2.6f), highCut ("tone", "Tone", 5200), percent ("mix", "Mix", 50), toggle ("infinite", "Infinite"),
                 logParam ("letgo", "Let Go", Unit::seconds, 0.2f, 20, 5), percent ("body", "Hall", 55), lowCut ("lowcut", "Low Cut", 80), percent ("mod", "Mod", 25), outLevel(), tailSwitch() };
    addBlock<LongReturn> (r, i);

    i.id = "reverb.held-air"; i.name = "Held Air"; i.reference = "Electro-Harmonix Pico Deep Freeze";
    i.note = "Catches a note or chord just after its pick, lets it grow and keeps it. Every Note goes with your playing and Freeze keeps what is there; Switch sounds only while Freeze is down. From one single note to the next it slides, chords fade over. "
             "Our own design after the published functions; the caught sound, the slide and all ranges are ours.";
    i.params = { toggle ("freeze", "Freeze"), choices ("mode", "Mode", { "Switch", "Every Note" }, 1), length ("rise", "Rise", 5, 4000, 350), length ("slide", "Slide", 30, 3000, 260), percent ("effect", "Effect", 80), percent ("dry", "Dry", 100),
                 length ("fall", "Fall", 10, 8000, 500), percent ("air", "Air", 40), highCut ("tone", "Tone", 7000), percent ("sens", "Sensitivity", 60), outLevel() };
    addBlock<HeldAir> (r, i);
}
} // namespace mr::reverb
