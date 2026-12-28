// Runs a path: smooth controls, resampling around the curves, side paths, stereo.
#include "Bound.h"
#include "PathElements.h"

#include "../drive/Shapes.h" // band splits that add up
#include "../../core/CircuitEffect.h"

#include <atomic>
#include <cstring>

namespace mr::amp::path
{
namespace
{
constexpr int kStep = 16;                                    // samples between two looks at the controls
constexpr int kMostTimes = 8, kLanes = 4;
static_assert (kStep * kMostTimes <= kLongest);
constexpr float kAbsurd = 1.0e4f;                            // +80 dBFS: something upstream has failed
constexpr double kBroken = 1.0e7;                            // volts: no path gets there
constexpr double kHeaterVolts = 30.0e-6, kMainsHz = 60.0;    // hum at the input with the control at 5, as in the other amplifiers

class PathEffect final : public Effect
{
public:
    explicit PathEffect (const PathData& data) : data_ (data), value_ ((size_t) data.numControls)
    {
        for (size_t i = 0; i < value_.size(); ++i) value_[i] = data.controls[i].def;
    }

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        // Everything between the first and the last curve, and around every side path, runs at the high rate.
        int first = data_.numParts, last = -1;
        for (int i = 0; i < data_.numParts; ++i)
        {
            const Part& p = data_.parts[i];
            if (isCurve (p.kind) || p.lane != 0) { first = std::min (first, i); last = std::max (last, i); }
        }
        const double wanted = 48000.0 * data_.oversampling;
        int times = last < 0 ? 1 : data_.oversampling;
        while (times > 1 && sampleRate * times > 1.2 * wanted) times /= 2;
        for (auto& r : over_) r.setFactor (times);
        // The resamplers and, a fraction of a sample each, the curves every signal passes.
        double delay = times > 1 ? Resampler::delay (times) : 0.0;
        for (int i = 0; i < data_.numParts; ++i)
        {
            const Part& p = data_.parts[i];
            if (p.lane == 0 && p.only.param < 0 && (p.kind == Kind::clip || p.kind == Kind::triode || p.kind == Kind::jfet || p.kind == Kind::power)) delay += Mean::kDelay / times;
        }
        latency_ = (int) std::lround (delay);

        const bool powered = std::any_of (data_.parts, data_.parts + data_.numParts, [] (const Part& p) { return p.kind == Kind::power; });
        trim_ = powered ? 1.0 : dsp::dbToGain (data_.trimDb);
        const Settings now = settings();
        units_.clear();
        units_.reserve ((size_t) data_.numParts);
        for (int i = 0; i < data_.numParts; ++i)
        {
            Unit u;
            u.part = &data_.parts[i];
            u.fast = i >= first && i <= last;
            const int stride = u.fast ? times : 1;
            const Element::Place at { fs_ * stride, fs_ / kStep, kStep * stride, stride };
            u.element = makeElement (*u.part, now, at, dsp::dbToGain (data_.trimDb), dsp::dbToGain (data_.preampTrimDb));
            u.stride = stride;
            for (auto& g : u.share) g.prepare (at.stepsPerSecond);
            if (u.part->kind == Kind::split)
            {
                // Three bands: the upper split comes first and the low band makes up for its phase.
                const double low = u.part->hz.hi, high = u.part->v[0];
                for (auto& s : u.split) { s.low.set (at.rate, low); if (high > 0.0) { s.high.set (at.rate, high); s.phase.set (at.rate, high); } }
            }
            units_.push_back (std::move (u));
        }
        level_.prepare (fs_ / kStep); hum_.prepare (fs_ / kStep);
        agreeNeeded_ = (int) (0.25 * fs_);
        ready_ = true;
        reset();
    }

    void reset() noexcept override
    {
        if (! ready_) return;
        aim(); step (true);
        rest();
        dirty_ = false; moving_ = true;
        left_ = 0; phase_ = 0.0; stereo_ = false; agree_ = 0;
        shown_.store (0.0f, std::memory_order_relaxed);
    }

    void setParameter (int index, float value) noexcept override { value_[(size_t) index] = value; dirty_ = true; }

    void process (Block& b) noexcept override
    {
        if (! ready_) return;
        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
        if (! same)
        {
            if (! stereo_) share();
            stereo_ = true; agree_ = 0;
        }
        float apart = 0.0f;
        for (int from = 0; from < b.numSamples;)
        {
            if (left_ <= 0)
            {
                left_ = kStep;
                if (dirty_) { aim(); dirty_ = false; moving_ = true; }
                if (moving_) moving_ = step (false);
                for (auto& u : units_) { if (u.element != nullptr) u.element->calm(); for (auto& c : u.even) for (auto& m : c) m.calm(); }
                double most = 0.0;
                for (const auto& u : units_) if (u.element != nullptr) most = std::max (most, u.share[0].value() * u.element->reduction());
                shown_.store ((float) most, std::memory_order_relaxed);
            }
            const int count = std::min (left_, b.numSamples - from);
            double hum[kStep];
            const double start = humWalk_.now;
            if (start > 0.0 || humWalk_.step != 0.0)
            {
                double g = start;
                for (int i = 0; i < count; ++i)
                {
                    phase_ += kMainsHz / fs_; if (phase_ >= 1.0) phase_ -= 1.0;
                    g += humWalk_.step;
                    hum[i] = g * (std::sin (2.0 * dsp::kPi * phase_) + 0.2 * std::sin (6.0 * dsp::kPi * phase_));
                }
                humWalk_.end = g;
            }
            else std::fill (hum, hum + count, 0.0);

            float* const side[2] { b.left + from, b.right + from };
            run (side, stereo_ ? 2 : 1, hum, count);
            if (stereo_) for (int i = 0; i < count; ++i) apart = std::max (apart, std::abs (side[0][i] - side[1][i]));
            else if (side[0] != side[1]) std::copy (side[0], side[0] + count, side[1]);
            bool lost = false;
            for (float* x : side) for (int i = 0; i < count; ++i) { lost = lost || ! std::isfinite (x[i]); x[i] = boundedOutput (x[i]); }
            if (lost) { reset(); return; }                   // never stay silent for good

            for (auto& u : units_) { if (u.element != nullptr) u.element->commit(); for (auto& w : u.walk) w.commit(); }
            levelWalk_.commit(); humWalk_.commit();
            left_ -= count; from += count;
        }
        // Back to one channel once both sides have given the same answer for a while.
        if (stereo_ && same)
        {
            agree_ = apart < 1.0e-6f ? agree_ + b.numSamples : 0;
            if (agree_ >= agreeNeeded_) { stereo_ = false; agree_ = 0; }
        }
    }

    int    latencySamples() const noexcept override { return latency_; }
    double tailSeconds() const noexcept override    { return 0.3; }

    int numReadouts() const noexcept override
    {
        for (int i = 0; i < data_.numParts; ++i) if (data_.parts[i].kind == Kind::compressor) return 1;
        return 0;
    }
    const char* readoutName (int) const noexcept override { return "Gain reduction"; }
    float readout (int) const noexcept override           { return shown_.load (std::memory_order_relaxed); }

private:
    struct Splitter
    {
        drive::Split low, high;
        drive::SplitPhase phase;
        void reset() noexcept { low.reset(); high.reset(); phase.reset(); }
    };
    struct Unit
    {
        const Part* part = nullptr;
        std::unique_ptr<Element> element;
        Splitter split[2];
        Mean even[2][2];
        Glide share[2];                                      // how much of it is heard; two shares for `channels`
        Walk walk[2];
        int stride = 1;
        bool fast = false;
    };

    Settings settings() const noexcept { return { &data_, value_.data() }; }
    void aim() noexcept
    {
        const Settings s = settings();
        for (auto& u : units_)
        {
            const Part& p = *u.part;
            if (u.element != nullptr) { u.element->aim (s); u.share[0].aim (s.active (p.only) ? 1.0 : 0.0); }
            else if (p.kind == Kind::channels) { const double c = s.of (p.amount); u.share[0].aim (c == 1.0 ? 0.0 : 1.0); u.share[1].aim (c == 0.0 ? 0.0 : 1.0); }
            else u.share[0].aim (s.of (p.amount));
        }
        level_.aim (dsp::dbToGain (data_.level < 0 ? 0.0 : value_[(size_t) data_.level]));
        const double hum = data_.hum < 0 ? 0.0 : value_[(size_t) data_.hum];
        // In proportion up to the normal amount at 5, then steeply up to a badly wired heater.
        hum_.aim (kHeaterVolts * hum / 5.0 * std::pow (10.0, 0.34 * std::max (0.0, hum - 5.0)));
    }
    bool step (bool now) noexcept
    {
        bool moving = false;
        const auto walk = [&] (Glide& g, Walk& w, int steps)
        {
            if (now) { g.snap(); w.snap (g.value()); return; }
            moving = g.step() || moving;
            w.to (g.value(), 1.0 / steps);
        };
        for (auto& u : units_)
        {
            if (u.element != nullptr) moving = u.element->step (now) || moving;
            for (int i = 0; i < 2; ++i)
            {
                const double before = u.walk[i].goal;
                walk (u.share[i], u.walk[i], kStep * u.stride);
                // Out of the path: it starts from rest next time.
                if (i == 0 && u.element != nullptr && before == 0.0 && u.walk[0].goal > 0.0) u.element->reset();
            }
        }
        walk (level_, levelWalk_, kStep);
        walk (hum_, humWalk_, kStep);
        return moving;
    }

    void rest() noexcept
    {
        for (auto& u : units_) { if (u.element != nullptr) u.element->reset(); for (auto& s : u.split) s.reset(); for (auto& c : u.even) for (auto& m : c) m = {}; }
        for (auto& r : over_) r.reset();
    }
    void share() noexcept
    {
        for (auto& u : units_) { if (u.element != nullptr) u.element->share(); u.split[1] = u.split[0]; for (int i = 0; i < 2; ++i) u.even[1][i] = u.even[0][i]; }
        over_[1] = over_[0];
    }

    void run (float* const* io, int channels, const double* hum, int count) noexcept
    {
        for (int c = 0; c < channels; ++c)                   // a filter would keep what is no number
            for (int i = 0; i < count; ++i) lane_[c][0][i] = (std::abs (io[c][i]) < kAbsurd ? kFullScaleVolts * io[c][i] : 0.0) + hum[i];
        const auto change = [&] (bool up)
        {
            double *const l = lane_[0][0], *const r = lane_[1][0];
            if (channels == 1) { if (up) over_[0].up (l, count, l); else over_[0].down (l, count, l); }
            else if (up) Resampler::up (over_[0], over_[1], l, r, count); else Resampler::down (over_[0], over_[1], l, r, count);
        };
        bool fast = false;
        for (auto& u : units_)
        {
            if (u.fast != fast) { change (u.fast); fast = u.fast; }
            play (u, channels, count * u.stride);
        }
        if (fast) change (false);

        bool well = true;
        for (int c = 0; c < channels; ++c)
        {
            double g = levelWalk_.now;
            for (int i = 0; i < count; ++i)
            {
                g += levelWalk_.step;
                const double y = lane_[c][0][i] * trim_;
                well = well && std::abs (y) < kBroken;       // also false for what is no number
                const float out = (float) (y * g * (1.0 / kFullScaleVolts));
                io[c][i] = std::abs (out) < 1.0e-20f ? 0.0f : out;
            }
            levelWalk_.end = g;
        }
        if (well) return;
        for (int c = 0; c < channels; ++c) std::fill (io[c], io[c] + count, 0.0f);
        rest();
    }

    void play (Unit& u, int channels, int n) noexcept
    {
        const double w = u.walk[0].now, step = u.walk[0].step;
        if (u.element != nullptr && w == 0.0 && step == 0.0) return;
        if (u.element != nullptr && w == 1.0 && step == 0.0)
        {
            double *const l = lane_[0][u.part->lane], *const r = lane_[1][u.part->lane];
            if (channels == 2) u.element->both (l, r, n); else u.element->run (0, l, n);
            return;
        }
        for (int c = 0; c < channels; ++c) play (u, c, lane_[c], n);
    }
    // Side paths, and elements on their way in or out.
    void play (Unit& u, int c, double (*lane)[kStep * kMostTimes], int n) noexcept
    {
        const Part& p = *u.part;
        double* const x = lane[0];
        double* const side = lane[p.lane];
        double w = u.walk[0].now;
        const double step = u.walk[0].step;
        switch (p.kind)
        {
            case Kind::keep:                                 // the delay of the two curves beside it
            {
                Mean one = u.even[c][0], two = u.even[c][1];
                for (int i = 0; i < n; ++i) side[i] = two.straight (one.straight (x[i]));
                u.even[c][0] = one; u.even[c][1] = two;
                return;
            }
            case Kind::split:
            {
                auto& s = u.split[c];
                double* const middle = p.v[0] > 0.0 ? lane[p.lane + 1] : nullptr;
                for (int i = 0; i < n; ++i)
                {
                    if (middle == nullptr) { const auto a = s.low.process (x[i]); side[i] = a.low; x[i] = a.high; continue; }
                    const auto a = s.low.process (x[i]);
                    const auto b = s.high.process (a.high);
                    side[i] = s.phase.process (a.low); middle[i] = b.low; x[i] = b.high;
                }
                return;
            }
            case Kind::pour:  for (int i = 0; i < n; ++i) { w += step; const double part = w * side[i]; x[i] += part; side[i] -= part; } u.walk[0].end = w; return;
            case Kind::blend: for (int i = 0; i < n; ++i) { w += step; x[i] = side[i] + w * (x[i] - side[i]); } u.walk[0].end = w; return;
            case Kind::channels:
            {
                double v = u.walk[1].now;
                for (int i = 0; i < n; ++i) { w += step; v += u.walk[1].step; x[i] = w * x[i] + v * side[i]; }
                u.walk[0].end = w; u.walk[1].end = v;
                return;
            }
            default: break;
        }
        double before[kStep * kMostTimes];
        std::copy (side, side + n, before);
        u.element->run (c, side, n);
        for (int i = 0; i < n; ++i) { w += step; side[i] = before[i] + w * (side[i] - before[i]); }
        u.walk[0].end = w;
    }

    const PathData& data_;
    std::vector<float> value_;                               // the controls as they were set
    std::vector<Unit> units_;
    Resampler over_[2];
    double lane_[2][kLanes][kStep * kMostTimes] {};          // channel, lane, sample
    Glide level_, hum_;
    Walk levelWalk_, humWalk_;
    double fs_ = 48000.0, trim_ = 1.0, phase_ = 0.0;
    int left_ = 0, latency_ = 0, agree_ = 0, agreeNeeded_ = 0;
    bool ready_ = false, dirty_ = false, moving_ = false, stereo_ = false;
    std::atomic<float> shown_ { 0.0f };
};
} // namespace

std::unique_ptr<Effect> makePath (const PathData& data) { return std::make_unique<PathEffect> (data); }
} // namespace mr::amp::path
