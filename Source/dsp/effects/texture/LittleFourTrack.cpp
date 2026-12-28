// A small cassette studio whose tape sticks. The playback head is a pointer into the tape: it
// hangs, falls behind and then hurries to catch up, and all the tricks of the touch switch (stopping,
// repeating, wearing out a loop, a mad motor) are things done to that pointer. Four loops
// of any length run into the same tape.
#include "Parts.h"

namespace mr::texture
{
namespace
{
class LittleFourTrack : public EchoBlock
{
public:
    enum Param { wow, flutter, dropouts, crinkle, squeeze, mix, noise, lowpass, highpass, trick, touch, touchTime, track, record, play, erase, loops, level, note };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return delay::kLongestTail; }
    int numReadouts() const noexcept override             { return 1; }
    const char* readoutName (int) const noexcept override { return "Gain reduction"; }
    float readout (int) const noexcept override           { return shown_.load (std::memory_order_relaxed); }

private:
    static constexpr double kLongest = 12.0, kTape = 3.2; // seconds
    enum class Trick { stop, repeat, wear, broken, crushed };
    struct Loop
    {
        enum class State { empty, arming, recording, playing };
        std::array<std::vector<float>, 2> data;
        State state = State::empty;
        int length = 0, at = 0, tail = 0;
        Glide gain;
    };

    void setup() override
    {
        const double fs = sampleRate();
        seam_ = (int) (0.008 * fs) + 1; full_ = (int) (kLongest * fs); base_ = 0.010 * fs;
        for (auto& t : loop_) { for (auto& d : t.data) d.assign ((size_t) (full_ + seam_ + 4), 0.0f); t.gain.prepare (fs, 4.0); }
        for (auto& t : tape_) t.prepare ((int) (kTape * fs));
        for (auto* g : { &wow_, &flutter_, &crease_, &press_, &dry_, &wet_, &hiss_, &loops_, &out_, &crush_, &low_, &high_ }) g->prepare (fs, 25.0);
        ear_.prepare (fs); ear_.set (8.0, 140.0); stick_.prepare (fs); fold_.prepare (fs);
        for (size_t s = 0; s < 2; ++s) { worn_[s].set (fs, 750.0); small_[s].set (fs, 2100.0); thin_[s].set (fs, 420.0); }
        step_ = pole (3.2, fs); start_ = pole (2.4, fs); grain_ = pole (90.0, fs); inertia_ = pole (28.0, fs); bend_ = pole (70.0, fs);
    }
    void clear() noexcept override
    {
        for (auto& t : loop_) { t.state = Loop::State::empty; t.length = t.at = t.tail = 0; t.gain.snap (0.0); }
        for (auto& t : tape_) t.reset();
        for (size_t s = 0; s < 2; ++s) { worn_[s].reset(); small_[s].reset(); thin_[s].reset(); for (auto& f : lp_[s]) f.reset(); for (auto& f : hp_[s]) f.reset(); }
        ear_.reset(); stick_.clear(); fold_.clear(); noise_ = dsp::Noise (0xB5297A4Du);
        lag_ = old_ = base_; speed_ = 1.0; fade_ = wowTo_ = wowAt_ = wheel_ = roughness_ = folded_ = foldTo_ = age_ = 0.0; resume_ = 1.0; last_ = {};
        event_ = hang_ = left_ = foldLeft_ = 0; frozen_ = touched_ = catching_ = starting_ = done_ = false; recording_ = -1; motorTo_ = 1.0; count_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double m = share (mix);
        wow_.to (0.045 * std::pow (share (wow), 1.3), now); flutter_.to (0.022 * std::pow (share (flutter), 1.3), now); crease_.to (share (crinkle), now); press_.to (share (squeeze), now);
        dry_.to (std::cos (0.5 * kPi * m), now); wet_.to (std::sin (0.5 * kPi * m), now); hiss_.to (0.03 * share (noise) * share (noise), now);
        loops_.to (dsp::dbToGain (value (loops)), now); out_.to (dsp::dbToGain (value (level)), now);
        low_.to (std::log2 (value (highpass)), now); high_.to (std::log2 (value (lowpass)), now); if (now) filters();
        length_ = std::max (4 * seam_, (int) (0.001 * timeMs (touchTime, note) * sampleRate()));
        const bool down = on (touch); const auto t = (Trick) choice (trick);
        if (down != touched_ || (down && t != doing_))
        {
            touched_ = down; doing_ = t; crush_.to (down && t == Trick::crushed ? 1.0 : 0.0, now);
            const bool freeze = down && (t == Trick::repeat || t == Trick::wear);
            if (freeze) { if (! frozen_) jump (base_ + length_); frozen_ = true; }
            else if (frozen_) { frozen_ = false; resume_ = 0.0; jump (base_); }
            age_ = 0.0; event_ = 0; if (! down) { catching_ = lag_ > 1.5 * base_; motorTo_ = 1.0; }
        }
        // The recorder: one track at a time, from the press of the switch to its release.
        const bool want = on (record); const int which = choice (track);
        if (recording_ >= 0 && (! want || which != recording_)) finish();
        if (! want) done_ = false;
        if (want && recording_ < 0 && ! done_) { recording_ = which; auto& l = loop_[(size_t) which]; l.state = Loop::State::arming; l.gain.set (0.0); }
        for (auto& l : loop_) if (l.state == Loop::State::playing) l.gain.to (on (play) && ! on (erase) ? 1.0 : 0.0, false);
    }
    void finish() noexcept
    {
        auto& l = loop_[(size_t) recording_];
        if (l.state == Loop::State::recording && l.at > 2 * seam_) { l.length = l.at; l.at = 0; l.tail = seam_; l.state = Loop::State::playing; l.gain.to (on (play) ? 1.0 : 0.0, false); }
        else { l.state = Loop::State::empty; l.length = 0; }
        recording_ = -1;
    }
    void filters() noexcept
    {
        const double fs = sampleRate(), lo = std::exp2 (low_.value()), hi = std::exp2 (high_.value());
        for (size_t s = 0; s < 2; ++s) { lp_[s][0].set (fs, hi, 0.62); lp_[s][1].set (fs, hi, 1.45); hp_[s][0].set (fs, lo, 0.5412); hp_[s][1].set (fs, lo, 1.3066); }
    }
    void jump (double to) noexcept { old_ = lag_; lag_ = to; fade_ = 1.0; }

    void studio (double l, double r, double& a, double& b) noexcept
    {
        for (auto& t : loop_)
        {
            const double g = t.gain.next();
            if (t.state == Loop::State::arming && g <= 0.0) { t.state = Loop::State::recording; t.at = 0; }
            if (t.state == Loop::State::recording)
            {
                t.data[0][(size_t) t.at] = (float) l; t.data[1][(size_t) t.at] = (float) r;
                if (++t.at >= full_) { finish(); done_ = true; }
            }
            else if (t.state == Loop::State::playing)
            {
                const auto i = (size_t) t.at, n = (size_t) t.length;
                if (t.tail > 0) { t.data[0][n + i] = (float) l; t.data[1][n + i] = (float) r; --t.tail; } // the sound goes on over the seam
                const double f = t.at < seam_ ? (double) t.at / seam_ : 1.0;
                const double gain = g * loops_.value();
                a += gain * (f * t.data[0][i] + (f < 1.0 ? (1.0 - f) * t.data[0][n + i] : 0.0));
                b += gain * (f * t.data[1][i] + (f < 1.0 ? (1.0 - f) * t.data[1][n + i] : 0.0));
                if (++t.at >= t.length) t.at = 0;
                if (g <= 0.0 && on (erase)) t.state = Loop::State::empty;
            }
        }
    }
    void motor() noexcept
    {
        const double fs = sampleRate(), d = share (dropouts);
        // Wow in small stutters: a new error now and then, reached softly.
        if (--hang_ <= 0) { hang_ = (int) (fs * (0.08 + 0.28 * stick_.unit())); wowTo_ = stick_.both(); }
        wowAt_ += step_ * (wowTo_ - wowAt_);
        wheel_ = wrap (wheel_ + 9.4 / fs);
        double target = 1.0 + 1.6 * wow_.value() * wowAt_ + flutter_.value() * std::sin (2.0 * kPi * wheel_) * (0.6 + 0.4 * wowTo_);
        if (event_ > 0) { if (--event_ == 0) catching_ = true; target *= 1.0 - (0.45 + 0.5 * d) * stuck_; }
        else if (! touched_ && ! catching_ && d > 0.0 && stick_.next (0.25 + 2.2 * d * d)) { event_ = (int) (fs * (0.03 + 0.13 * d * stick_.unit())); stuck_ = 0.6 + 0.4 * stick_.unit(); }
        if (catching_) { target *= 1.0 + std::min (0.7, 0.12 + 6.0 * (lag_ - base_) / fs); if (lag_ <= base_ * 1.05) catching_ = false; }
        else if (event_ == 0 && ! touched_) target += std::clamp (1.6 * (lag_ - base_) / fs, -0.2, 0.2);
        if (speed_ > 0.97) starting_ = false;
        double pull = starting_ ? start_ : bend_;                    // from a standstill the reels take their time
        if (touched_ && doing_ == Trick::stop) { target = -0.12; pull = std::min (bend_, 2.2 / length_); }
        if (touched_ && doing_ == Trick::broken)
        {
            if (--left_ <= 0) { constexpr std::array<double, 6> s { 0.5, 0.75, 1.0, 1.335, 0.25, 1.5 }; left_ = (int) (length_ * (0.4 + 0.9 * stick_.unit())); motorTo_ = s[(size_t) std::min (5, (int) (6.0 * stick_.unit()))]; }
            target = motorTo_; pull = inertia_;
            if (lag_ <= base_ && target > 1.0) jump (base_ + 0.45 * fs);
            if (lag_ > 1.8 * fs) jump (base_);
        }
        speed_ += pull * (target - speed_);
        if (speed_ < 0.0) { speed_ = 0.0; if (touched_ && doing_ == Trick::stop) { lag_ = base_; starting_ = true; } }
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), white = std::sqrt (fs / 48000.0), edge = 1.0 / (0.006 * fs);
        for (int i = 0; i < n; ++i)
        {
            for (auto* g : { &wow_, &flutter_, &crease_, &press_, &dry_, &wet_, &hiss_, &loops_, &out_, &crush_, &low_, &high_ }) g->next();
            if ((++count_ & 15) == 0 && (low_.moving() || high_.moving())) filters();
            double a = l[i], b = r[i];
            studio (l[i], r[i], a, b);
            const double e = ear_.process (std::max (std::abs (a), std::abs (b)));
            const double g = std::min (4.0, std::exp (-0.75 * press_.value() * std::log (std::max (e, 0.004) / 0.24)));
            if (i + 1 == n) shown_.store ((float) dsp::gainToDb (std::min (4.0, std::exp (0.75 * press_.value() * std::log (60.0))) / g), std::memory_order_relaxed);   // against the gain it has in silence
            std::array<double, 2> x { g * a, g * b };
            const double crush = crush_.value();
            for (size_t s = 0; s < 2; ++s)
            {
                if (crush > 0.0) { const double c = 0.42 * soft (7.0 * thin_[s].high (small_[s].low (x[s]))); x[s] += crush * (c - x[s]); }
                x[s] = lp_[s][1].process (lp_[s][0].process (hp_[s][1].process (hp_[s][0].process (x[s]).high).high).low).low;
                if (! frozen_) { last_[s] = x[s] * resume_ + (1.0 - resume_) * last_[s]; tape_[s].push (last_[s]); }
            }
            if (! frozen_) resume_ = std::min (1.0, resume_ + edge);

            motor();
            const double on1 = frozen_ ? 0.0 : 1.0;
            lag_ += on1 - speed_; old_ = std::max (1.0, old_ + on1 - speed_);
            if (frozen_ && lag_ <= base_) { jump (lag_ + length_); if (doing_ == Trick::wear) age_ = std::min (1.0, age_ + 0.11); }
            if (lag_ > (kTape - 0.1) * fs) jump (base_);
            lag_ = std::max (lag_, 1.0);

            // Creases in the tape: the sound rustles for a moment.
            const double crumpled = std::min (1.0, crease_.value() + 0.7 * crush + 0.5 * age_);
            if (foldLeft_ > 0) { if (--foldLeft_ == 0) foldTo_ = 0.0; }
            else if (crumpled > 0.0 && fold_.next (7.0 * crumpled)) { foldLeft_ = (int) (fs * (0.03 + 0.14 * fold_.unit())); foldTo_ = crumpled * (0.5 + 0.5 * fold_.unit()); }
            folded_ += grain_ * (foldTo_ - folded_);
            roughness_ += grain_ * (noise_.next() - roughness_);
            const double rustle = 1.0 - std::min (0.95, folded_ * std::abs (roughness_) * 1.9 / std::sqrt (grain_));
            const double loud = rustle * std::min (1.0, 3.5 * speed_) * (1.0 - 0.55 * age_);
            std::array<double, 2> y {};
            for (size_t s = 0; s < 2; ++s)
            {
                double v = tape_[s].read (lag_);
                if (fade_ > 0.0) v += fade_ * (tape_[s].read (old_) - v);
                const double dull = worn_[s].low (v);
                v += std::min (0.95, 1.1 * age_ + 0.5 * folded_) * (dull - v);
                y[s] = loud * v + hiss_.value() * white * noise_.next();
            }
            fade_ = std::max (0.0, fade_ - edge);
            l[i] = (float) (out_.value() * (dry_.value() * a + wet_.value() * y[0]));
            r[i] = (float) (out_.value() * (dry_.value() * b + wet_.value() * y[1]));
        }
    }

    std::atomic<float> shown_ { 0.0f };
    std::array<Loop, 4> loop_;
    std::array<dsp::DelayLine, 2> tape_;
    std::array<std::array<dsp::Svf, 2>, 2> lp_, hp_;
    std::array<dsp::OnePole, 2> worn_, small_, thin_;
    dsp::Envelope ear_;
    Glide wow_, flutter_, crease_, press_, dry_, wet_, hiss_, loops_, out_, crush_, low_, high_;
    Dice stick_ { 0x7FEB352Du }, fold_ { 0x846CA68Bu };
    dsp::Noise noise_;
    std::array<double, 2> last_ {};
    double base_ = 480, lag_ = 480, old_ = 480, speed_ = 1, fade_ = 0, wowTo_ = 0, wowAt_ = 0, wheel_ = 0, roughness_ = 0, folded_ = 0, foldTo_ = 0, age_ = 0, resume_ = 1, stuck_ = 0, motorTo_ = 1;
    double step_ = 0, start_ = 0, grain_ = 0.01, inertia_ = 0, bend_ = 0;
    int seam_ = 384, full_ = 1, length_ = 1000, event_ = 0, hang_ = 0, left_ = 0, foldLeft_ = 0, recording_ = -1;
    unsigned count_ = 0;
    Trick doing_ = Trick::stop;
    bool frozen_ = false, touched_ = false, catching_ = false, starting_ = false, done_ = false;
};
} // namespace

void addLittleFourTrack (Registry& r)
{
    EffectInfo i;
    i.id = "texture.little-four-track"; i.name = "Little Four-Track"; i.reference = "Kinotone Ribbons";
    i.note = "A cassette that sticks and hurries after itself, four free-running loops of up to 12 seconds and five tricks for one switch. Our own design after the published behaviour, without the original's reverb and synthesizer.";
    i.params = { percentParam ("wow", "Wow", 50.0), percentParam ("flutter", "Flutter", 35.0), percentParam ("dropouts", "Dropouts", 45.0), percentParam ("crinkle", "Crinkle", 45.0), percentParam ("squeeze", "Compression", 50.0), percentParam ("mix", "Mix", 100.0),
        percentParam ("noise", "Noise", 30.0), hertzParam ("lowpass", "Low-Pass", 400.0, 18000.0, 5200.0, 0.4), hertzParam ("highpass", "High-Pass", 20.0, 2000.0, 85.0, 0.4),
        choiceParam ("trick", "Touch Mode", { "Tape Stop", "Repeater", "Wearing Loop", "Broken Machine", "Crushed Cassette" }, 0), switchParam ("touch", "Touch", false), timeParam ("touchtime", "Touch Time", 40.0, 1200.0, 280.0),
        choiceParam ("track", "Track", { "1", "2", "3", "4" }, 0), switchParam ("record", "Record", false), switchParam ("play", "Play", true), switchParam ("erase", "Erase All", false),
        decibelParam ("loops", "Loop Level", -40.0, 6.0, 0.0), decibelParam ("level", "Volume", -24.0, 12.0, 0.0), noteParam ("note", "Touch Note") };
    addBlock<LittleFourTrack> (r, i);
}
} // namespace mr::texture
