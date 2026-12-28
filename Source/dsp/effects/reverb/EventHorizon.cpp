// Event Horizon: a space larger than any building, with a decay that can be turned round.
//
//   in -> predelay -> (+) -> four all-passes -> long line -+-> 64 taps a side -> tank -> shelves -> out
//                      ^                                   |
//                      +------ Feedback x quarter turn <---+  read at the end of the taps
//
// Gravity below zero: the taps cover the swell time and grow towards its end, the tank is
// short. Above zero: the taps are a short falling cluster and the tank gives the decay.
// The way round holds only all-passes, a delay and a rotation, so its gain is the feedback
// itself and it cannot run away. Without end, the tank has no losses and stands still.
#include "Extras.h"

namespace mr::reverb
{
namespace
{
constexpr int kLines = 8, kTaps = 64;

class AllPass
{
public:
    void prepare (int length) { data_.assign ((size_t) length, 0.0f); p_ = 0; }
    void clear() noexcept     { std::fill (data_.begin(), data_.end(), 0.0f); p_ = 0; }
    int length() const noexcept { return (int) data_.size(); }
    float process (float x, float g) noexcept
    {
        float& cell = data_[(size_t) p_];
        const float old = cell, v = settled (x - g * old);
        cell = v;
        if (++p_ == (int) data_.size()) p_ = 0;
        return old + g * v;
    }
private:
    std::vector<float> data_ = std::vector<float> (1, 0.0f);
    int p_ = 0;
};

int nextPrime (int n) noexcept
{
    for (n |= 1;; n += 2)
    {
        bool prime = true;
        for (int d = 3; d * d <= n && prime; d += 2) prime = n % d != 0;
        if (prime) return n;
    }
}

constexpr double kLineMs[kLines]   { 113.7, 139.3, 167.1, 199.9, 239.3, 283.7, 331.1, 389.9 };
constexpr double kInnerMs[kLines]  { 7.1, 8.9, 11.3, 13.9, 17.3, 19.1, 23.3, 27.7 };
constexpr double kInputMs[2][4]    { { 5.3, 12.1, 23.9, 41.3 }, { 5.9, 11.3, 26.3, 38.9 } };
constexpr double kPredelayMax = 2000.0, kSwellMax = 8.0, kShortTank = 0.9;

class EventHorizon : public ReverbBlock
{
public:
    enum { gravityP, sizeP, feedbackP, predelayP, modP, mixP, rateP, lowP, highP, resonanceP, swellP, holdP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;

    int numReadouts() const noexcept override { return kBands + 2; }
    const char* readoutName (int i) const noexcept override
    {
        return i == kBands ? "Swell s" : i == kBands + 1 ? "Tank level dB" : ReverbBlock::readoutName (i);
    }
    float readout (int i) const noexcept override
    {
        return i == kBands ? rise_.load (std::memory_order_relaxed) : i == kBands + 1 ? shownLevel_.load (std::memory_order_relaxed) : ReverbBlock::readout (i);
    }

protected:
    void build() override
    {
        const auto samples = [this] (double ms) { return std::max (1, (int) std::lround (0.001 * ms * fs_)); };
        for (int c = 0; c < 2; ++c)
        {
            before_[c].prepare (samples (kPredelayMax) + kGrid);
            space_[c].prepare (samples (1000.0 * kSwellMax) + kGrid);
            for (int k = 0; k < 4; ++k) input_[c][k].prepare (nextPrime (samples (kInputMs[c][k])));
            block_[c].set (fs_, 25.0);
        }
        length_ = 64; while (length_ < samples (kLineMs[kLines - 1] + 12.0)) length_ <<= 1;
        memory_.assign ((size_t) (length_ * kLines), 0.0f);
        for (int i = 0; i < kLines; ++i) inner_[i].prepare (nextPrime (samples (kInnerMs[i])));
        for (auto* g : { &feed_, &round_, &enter_ }) g->prepare (fs_, 15.0);
        depth_.prepare (fs_, 40.0);
        for (auto* g : { &low_, &high_, &q_ }) g->prepare (fs_, 30.0);
        creep_ = 1.0 - std::exp (-kGrid / (0.030 * fs_));
        drift_ = 1.0 - std::exp (-kGrid / (0.150 * fs_));
        fadeStep_ = (float) (1.0 / (0.050 * fs_));
        release_ = (float) std::exp (-kGrid / (0.5 * fs_));

        // Where the taps sit: one in each of 64 equal steps, moved about inside it.
        dsp::Noise noise (0x51AC3u);
        for (int c = 0; c < 2; ++c) for (int k = 0; k < kTaps; ++k)
        {
            place_[c][k] = (k + 0.5 + 0.45 * noise.next()) / kTaps;
            sign_[c][k] = noise.next() < 0.0 ? -1.0f : 1.0f;
        }
    }

    void clear() noexcept override
    {
        for (int c = 0; c < 2; ++c)
        {
            before_[c].clear(); space_[c].clear(); block_[c].reset(); lowShelf_[c].reset(); highShelf_[c].reset();
            for (auto& a : input_[c]) a.clear();
        }
        std::fill (memory_.begin(), memory_.end(), 0.0f);
        for (auto& a : inner_) a.clear();
        for (float& s : damped_) s = 0.0f;
        w_ = 0; peak_ = 0.0f;
        for (int i = 0; i < kLines; ++i) phase_[i] = i / (double) kLines;
    }

    void settings (bool now) noexcept override
    {
        mix (value (mixP), dsp::dbToGain (value (levelP)));
        const int hold = choice (holdP);
        freeze_ = hold == 2;
        const bool endless = hold != 0 || atMax (feedbackP);
        const double g = 0.01 * value (gravityP), size = 0.01 * value (sizeP);
        const bool inverse = g < 0.0;

        const double back = endless ? 0.0 : 0.0095 * value (feedbackP); // stops at 0.95 below the end stop
        feed_.set (freeze_ ? 0.0 : 1.0);
        enter_.set (freeze_ ? 0.0 : 1.0);
        round_.set (back);
        // One pass through a line bends the pitch by 14 cents at most, however fast the motion is.
        const double rate = value (rateP), sway = std::min (0.004, 0.0081 / (2.0 * kPi * rate));
        turn_ = rate * kGrid / fs_;
        depth_.set (endless ? 0.0 : 0.01 * value (modP) * sway * fs_);
        low_.set (value (lowP)); high_.set (value (highP));
        q_.set (0.5 * std::pow (8.0, 0.1 * value (resonanceP)));

        const double decay = inverse ? kShortTank : std::pow (60.0, g);
        const double scale = 0.10 * std::pow (10.0, size);
        if (! endless || now) scale_ = scale;                             // a held tank keeps its walls
        double gain = 0.0;
        for (int i = 0; i < kLines; ++i)
        {
            goal_[i] = nextPrime ((int) (0.001 * kLineMs[i] * scale_ * fs_));
            const double round = goal_[i] + inner_[i].length();
            const double mid = std::pow (10.0, -3.0 * round / (decay * fs_)), top = std::pow (10.0, -3.0 * round / (0.4 * decay * fs_));
            const double a = pole (std::max (top / mid, 0.05));
            gainGoal_[i] = endless ? 1.0f : (float) std::min (0.99995, mid / onePole (a, 1000.0));
            poleGoal_[i] = endless ? 0.0f : (float) a;
            gain += (1.0 - mid * mid) / kLines;
        }
        if (! endless || now) { loudness_ = 2.3 * std::pow (gain, 0.40); trim (loudness_); } // held sound keeps the level it had
        for (int b = 0; b < kBands; ++b)
        {
            const double round = goal_[3] + inner_[3].length(), loss = gainGoal_[3] * onePole (poleGoal_[3], kBandHz[b]);
            show (b, endless ? kNever : -3.0 * round / (fs_ * std::log10 (loss)));
        }

        wanted_.predelay = (int) std::lround (0.001 * value (predelayP) * fs_);
        wanted_.window = (int) std::lround ((inverse ? value (swellP) : 0.12 + 0.6 * size) * fs_);
        // dB from the first tap to the last. Falling taps fade faster than the tank, so that the tank sets the decay.
        wanted_.slope = inverse ? 6.0 + 34.0 * -g : -(24.0 + 60.0 * wanted_.window / (fs_ * decay));
        rise_.store (inverse ? (float) value (swellP) : 0.0f, std::memory_order_relaxed);

        const double window = wanted_.window / fs_;
        const double again = back > 0.001 ? window * 3.0 / -std::log10 (back) : 0.0;
        trails (isOn (trailsP), endless ? kNever : 0.001 * value (predelayP) + window + decay + again + 0.15);

        if (now)
        {
            for (auto* s : { &feed_, &round_, &enter_, &depth_, &low_, &high_, &q_ }) s->snap();
            for (int i = 0; i < kLines; ++i) { gain_[i] = gainGoal_[i]; pole_[i] = poleGoal_[i]; at_[i] = goal_[i]; swayed_[i] = goal_[i]; }
            lay (now_, wanted_); fade_ = 1.0f; fading_ = false;
            shelves();
        }
    }

    void tick() noexcept override
    {
        for (auto* s : { &feed_, &round_, &enter_, &depth_ }) s->tick();
        const bool tone = ! (low_.resting() && high_.resting() && q_.resting());
        low_.tick(); high_.tick(); q_.tick();
        if (tone) shelves();

        // The limit of layers without end: above it the oldest sound gives way.
        peak_ = std::max (peak_ * release_, loud_); loud_ = 0.0f;
        const float over = peak_ * (float) loudness_ / kFull - 1.0f;
        guard_ = over > 0.0f ? std::max (0.7f, 1.0f - 0.15f * over) : 1.0f;
        shownLevel_.store ((float) dsp::gainToDb (peak_), std::memory_order_relaxed);

        for (int i = 0; i < kLines; ++i)
        {
            towards (gain_[i], gainGoal_[i]); towards (pole_[i], poleGoal_[i]);
            const double gap = goal_[i] - at_[i];
            at_[i] = std::abs (gap) < 0.01 ? goal_[i] : at_[i] + std::clamp (drift_ * gap, -0.4 * kGrid, 0.4 * kGrid);
            phase_[i] += turn_ * (1.0 - 0.043 * i);
            if (phase_[i] >= 1.0) phase_[i] -= std::floor (phase_[i]);
            const double before = swayed_[i];
            const double d = depth_.end();
            swayed_[i] = at_[i] + (d == 0.0 ? 0.0 : d * (1.0 + std::sin (2.0 * kPi * phase_[i])));
            head_[i] = before; step_[i] = (swayed_[i] - before) / kGrid;
        }
        if (! fading_ && ! (wanted_ == now_.plan)) { old_ = now_; lay (now_, wanted_); fade_ = 0.0f; fading_ = true; }
    }

    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const float* in[2] { l, r };
        float x[2][kGrid], back[2][kGrid], sent[2][kGrid] {};
        float f[kGrid], turnedIn[kGrid], way[kGrid];
        for (int i = 0; i < n; ++i) { f[i] = feed_.next(); turnedIn[i] = round_.next(); way[i] = enter_.next(); }
        float mixIn[kGrid];
        for (int i = 0; i < n; ++i) { if (fading_) fade_ = std::min (1.0f, fade_ + fadeStep_); mixIn[i] = fade_; }

        for (int c = 0; c < 2; ++c)
        {
            float clean[kGrid];
            for (int i = 0; i < n; ++i) clean[i] = (float) block_[c].high (in[c][i]);
            before_[c].write (clean, n);
            pick (x[c], before_[c].run (now_.plan.predelay), before_[c].run (old_.plan.predelay), mixIn, n);
            // The end of the taps, read before this run is written: it lies far behind.
            pick (back[c], space_[c].run (now_.plan.window), space_[c].run (old_.plan.window), mixIn, n);
        }
        for (int i = 0; i < n; ++i)
        {
            x[0][i] = f[i] * x[0][i] - turnedIn[i] * back[1][i];
            x[1][i] = f[i] * x[1][i] + turnedIn[i] * back[0][i];
        }
        for (int c = 0; c < 2; ++c)
        {
            for (auto& a : input_[c]) for (int i = 0; i < n; ++i) x[c][i] = a.process (x[c][i], 0.62f);
            space_[c].write (x[c], n);
            for (int k = 0; k < kTaps; ++k) addScaled (sent[c], space_[c].run (now_.delay[c][k]), now_.gain[c][k], n);
            if (fading_)
            {
                float older[kGrid] {};
                for (int k = 0; k < kTaps; ++k) addScaled (older, space_[c].run (old_.delay[c][k]), old_.gain[c][k], n);
                for (int i = 0; i < n; ++i) sent[c][i] = older[i] + mixIn[i] * (sent[c][i] - older[i]);
            }
            for (int i = 0; i < n; ++i) sent[c][i] *= way[i];
            before_[c].move (n); space_[c].move (n);
        }
        if (fading_ && fade_ >= 1.0f) fading_ = false;

        tank (sent, outL, outR, n);
        for (int i = 0; i < n; ++i)
        {
            outL[i] = (float) highShelf_[0].process (lowShelf_[0].process (outL[i]));
            outR[i] = (float) highShelf_[1].process (lowShelf_[1].process (outR[i]));
        }
    }

private:
    static constexpr float kFull = 1.5f; // peak of a line at the output, full scale is 1
    struct Layout
    {
        int predelay = 0, window = 4800; double slope = 0.0;
        bool operator== (const Layout& o) const noexcept { return predelay == o.predelay && window == o.window && slope == o.slope; }
    };
    struct Taps { Layout plan; int delay[2][kTaps] {}; float gain[2][kTaps] {}; };

    void lay (Taps& t, const Layout& plan) noexcept
    {
        t.plan = plan;
        for (int c = 0; c < 2; ++c)
        {
            double power = 0.0;
            for (int k = 0; k < kTaps; ++k)
            {
                t.delay[c][k] = (int) (place_[c][k] * plan.window);
                const double g = dsp::dbToGain (plan.slope * place_[c][k]);
                t.gain[c][k] = (float) g * sign_[c][k]; power += g * g;
            }
            const float even = (float) (1.0 / std::sqrt (power));
            for (float& g : t.gain[c]) g *= even;
        }
    }
    static void pick (float* to, const float* a, const float* b, const float* m, int n) noexcept
    {
        for (int i = 0; i < n; ++i) to[i] = m[i] >= 1.0f ? a[i] : b[i] + m[i] * (a[i] - b[i]);
    }
    void towards (float& v, float goal) const noexcept
    {
        const float d = goal - v;
        v = std::abs (d) < 1.0e-6f ? goal : v + (float) creep_ * d;
    }
    // One-pole low-pass y = (1 - a) x + a y1: its level at f, and the a that gives `ratio` at 6 kHz.
    double onePole (double a, double f) const noexcept { return (1.0 - a) / std::sqrt (1.0 - 2.0 * a * std::cos (2.0 * kPi * f / fs_) + a * a); }
    double pole (double ratio) const noexcept
    {
        const double r = ratio * ratio, p = 1.0 - r, q = 1.0 - r * std::cos (2.0 * kPi * 6000.0 / fs_);
        return p < 1.0e-9 ? 0.0 : (q - std::sqrt (q * q - p * p)) / p;
    }
    void shelves() noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            lowShelf_[c].lowShelf (fs_, 350.0, q_.end(), low_.end());
            highShelf_[c].highShelf (fs_, 2000.0, q_.end(), high_.end());
        }
    }

    void tank (const float (&sent)[2][kGrid], float* outL, float* outR, int n) noexcept
    {
        const int mask = length_ - 1;
        alignas (32) float g[kLines], a[kLines], v[kLines];
        for (int i = 0; i < kLines; ++i) { g[i] = gain_[i] * guard_; a[i] = pole_[i]; }
        for (int s = 0; s < n; ++s)
        {
            for (int i = 0; i < kLines; ++i)
            {
                const float* m = memory_.data() + (size_t) i * (size_t) length_;
                const int k = (int) head_[i]; const float t = (float) (head_[i] - k);
                const float y1 = m[(w_ - k) & mask];
                if (t == 0.0f) v[i] = y1;
                else
                {
                    const float y0 = m[(w_ - k + 1) & mask], y2 = m[(w_ - k - 1) & mask], y3 = m[(w_ - k - 2) & mask];
                    const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                    v[i] = ((c3 * t + c2) * t + c1) * t + y1;
                }
                head_[i] += step_[i];
            }
            outL[s] = 0.5f * (v[0] - v[2] + v[4] - v[6]);
            outR[s] = 0.5f * (v[1] - v[3] + v[5] - v[7]);
            for (int i = 0; i < kLines; ++i)
            {
                damped_[i] = (1.0f - a[i]) * v[i] + a[i] * damped_[i];
                v[i] = g[i] * damped_[i];
                loud_ = std::max (loud_, std::abs (v[i]));
            }
            // Hadamard: every line feeds every line, and no energy is made.
            for (int h = 1; h < kLines; h <<= 1)
                for (int i = 0; i < kLines; i += 2 * h)
                    for (int j = i; j < i + h; ++j) { const float p = v[j], q = v[j + h]; v[j] = p + q; v[j + h] = p - q; }
            for (int i = 0; i < kLines; ++i)
            {
                const float e = 0.5f * sent[i & 1][s] * ((i & 2) ? -1.0f : 1.0f);
                v[i] = inner_[i].process (0.35355339059f * v[i] + e, 0.55f);
                memory_[(size_t) i * (size_t) length_ + (size_t) ((w_ + 1) & mask)] = v[i];
            }
            w_ = (w_ + 1) & mask;
        }
    }

    Tape before_[2], space_[2];
    AllPass input_[2][4], inner_[kLines];
    dsp::OnePole block_[2];
    dsp::Biquad lowShelf_[2], highShelf_[2];
    std::vector<float> memory_;
    Glide feed_, round_, enter_, depth_, low_, high_, q_;
    Layout wanted_;
    Taps now_, old_;
    double place_[2][kTaps] {}, goal_[kLines] {}, at_[kLines] {}, head_[kLines] {}, step_[kLines] {}, swayed_[kLines] {}, phase_[kLines] {};
    float sign_[2][kTaps] {}, gain_[kLines] {}, gainGoal_[kLines] {}, pole_[kLines] {}, poleGoal_[kLines] {}, damped_[kLines] {};
    double creep_ = 1.0, drift_ = 1.0, turn_ = 0.0, scale_ = 1.0, loudness_ = 1.0;
    float fade_ = 1.0f, fadeStep_ = 1.0f, release_ = 0.0f, peak_ = 0.0f, loud_ = 0.0f, guard_ = 1.0f;
    int length_ = 64, w_ = 0;
    bool fading_ = false, freeze_ = false;
    std::atomic<float> rise_ { 0.0f }, shownLevel_ { -180.0f };
};
} // namespace

void addEventHorizon (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.event-horizon"; i.name = "Event Horizon"; i.reference = "Eventide Blackhole";
    i.note = "The original algorithm is closed. Follows its published controls: a gravity knob that turns the decay round, size, predelay, feedback around the whole structure up to infinite and freeze, low and high shelves at 350 Hz and 2 kHz with resonance. "
             "Network, ranges and knob laws are our own. Swell Time, which can follow the tempo, is an addition: below zero, Gravity sets how steeply the sound rises and Swell Time how long. "
             "Turning Size bends the pitch of the tail; a held tail keeps its size and does not move.";
    i.params = {
        linear ("gravity", "Gravity", Unit::percent, -100, 100, 46),
        linear ("size", "Size", Unit::percent, 0, 100, 95),
        linear ("feedback", "Feedback", Unit::percent, 0, 100, 34),
        { "predelay", "Predelay", Unit::milliseconds, 0.0f, (float) kPredelayMax, 70.0f, 0.4f, {}, true },
        linear ("moddepth", "Mod Depth", Unit::percent, 0, 100, 30),
        linear ("mix", "Mix", Unit::percent, 0, 100, 46),
        logParam ("modrate", "Mod Rate", Unit::hertz, 0.05f, 5, 0.4f, true),
        linear ("low", "Low", Unit::decibel, -15, 15, -3),
        linear ("high", "High", Unit::decibel, -15, 15, -3),
        linear ("resonance", "Resonance", Unit::none, 0, 10, 2),
        logParam ("swell", "Swell Time", Unit::seconds, 0.25f, (float) kSwellMax, 2, true),
        choices ("hold", "Hold", { "Off", "Infinite", "Freeze" }, 0),
        linear ("level", "Level", Unit::decibel, -24, 12, 0),
        choices ("trails", "Trails", { "Off", "On" }, 1)
    };
    addBlock<EventHorizon> (r, i);
}
} // namespace mr::reverb
