// Blocks that give the string itself another behaviour: a buzzing bridge and a note that
// never ends.
#include "BlockTools.h"
#include "Fft.h"

namespace mr::pitch
{
// ---------------------------------------------------------------------------------------
namespace sitar
{
enum Param : int
{
    pDepth, pBuzz, pResonance, pSens, pEffect, pTone, pDirect, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.sitar";
    i.name = "Raga Bridge";
    i.category = "Pitch";
    i.reference = "BOSS GT-1000 SITAR SIM.";
    i.method = Method::behavioural;
    i.note = "Controls and their direction follow the guide. The buzz follows the known physics of a curved "
             "bridge; amounts are tuned by ear. No sympathetic strings: the original does not mention them.";
    i.params = {
        knob ("depth", "Depth", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("buzz", "Buzz", Unit::percent, 0.0f, 100.0f, 80.0f),
        knob ("resonance", "Resonance", Unit::percent, 0.0f, 100.0f, 70.0f),
        knob ("sens", "Sensitivity", Unit::percent, 0.0f, 100.0f, 60.0f),
        knob ("effect", "Effect", Unit::percent, 0.0f, 100.0f, 75.0f),
        knob ("tone", "Tone", Unit::decibel, -12.0f, 12.0f, 0.0f),
        knob ("direct", "Direct", Unit::percent, 0.0f, 100.0f, 0.0f),
    };
    return i;
}

class RagaBridge : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        tracker_.reset(); over_.reset(); line_.reset(); comb_.reset(); swing_.reset(); damp_.reset(); crisp_.reset(); shelf_.reset(); drift_.reset();
        for (auto* g : { &depth_, &buzz_, &resonance_, &effect_, &direct_ }) g->snap();
        open_ = level_ = power_ = 0.0; hertz_ = 110.0; phase_ = 0.0; pick_ = 0.0;
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            tracker_.push (x);
            if (tracker_.fresh()) hertz_ += (tracker_.picked() || std::abs (tracker_.hertz() / hertz_ - 1.0) > 0.03 ? 1.0 : 0.2) * (tracker_.hertz() - hertz_);
            power_ += calm_ * (x * x - power_);
            level_ += calm_ * (std::sqrt (2.0 * power_) - level_);

            // Closed below the threshold; above it the stronger pick opens further.
            const auto& picks = tracker_.picks();
            if (picks.level() < floor_) pick_ = 0.0;
            else if (picks.level() >= threshold_ && (pick_ <= 0.0 || ! picks.strengthKnown()))
                pick_ = 0.55 + 0.45 * std::clamp ((dsp::gainToDb (std::max (picks.strength(), picks.level())) - dsp::gainToDb (threshold_)) / 24.0, 0.0, 1.0);
            open_ += (pick_ > open_ ? quick_ : slow_) * (pick_ - open_);
            if (open_ < 1.0e-6) open_ = 0.0;

            // How deep the string swings, 0 to 1, half way at about -24 dBFS.
            const double swing = level_ * level_ / (level_ * level_ + 0.0036), buzz = buzz_.next();
            // The end of the string wanders along the curved bridge and back once per
            // period. The time it takes away bends the wave: a slope of nearly one makes
            // it almost stand still for a moment, which is full of partials.
            const double slope = 0.95 * buzz * swing, period = fs() * kOver / hertz_, reach = slope * period / (2.0 * kPi), unit = 1.0 / std::max (level_, 1.0e-4);
            swing_.set (fs() * kOver, 1.6 * hertz_, 0.7071);
            double y = over_.process (x, [&] (double v)
            {
                line_.push (v);
                const double d = std::clamp (swing_.process (v).low * unit, -1.5, 1.5);
                return line_.read (2.0 + reach * 0.5 * (d + std::sqrt (d * d + 0.0025)));
            });
            // Where it touches down, the treble speaks louder.
            y += (dsp::dbToGain (17.0 * buzz * swing) - 1.0) * crisp_.process (y).high;

            // A resonance on the note, whose brightness comes and goes.
            phase_ += 0.6 / fs(); if (phase_ >= 1.0) phase_ -= 1.0;
            damp_.set (fs(), 1100.0 * std::exp2 (1.4 * std::sin (2.0 * kPi * phase_)));
            const double r = resonance_.next(), back = 0.93 * r;
            const double ring = damp_.low (comb_.read (std::clamp (fs() / hertz_ - 1.0, 2.0, (double) comb_.maxDelay())));
            y -= drift_.low (y);                                 // the bend leaves a constant part
            comb_.push (y + back * ring);
            y += 1.1 * r * back * ring * (1.0 - 0.55 * back);

            const double share = depth_.next() * open_;
            shelf_.next();
            const double wet = effect_.next() * shelf_.process (0, x + share * (y - x)), d = direct_.next();
            b.left[i]  = (float) (d * b.left[i]  + wet);
            b.right[i] = (float) (d * b.right[i] + wet);
        }
        showVoiceDelay (2.0 / kOver);
    }
    double tailSeconds() const noexcept override
    {
        const double back = 0.93 * share (pResonance);
        return 0.05 + (back > 0.05 ? 6.91 / -std::log (back) / 82.0 : 0.0);
    }

private:
    static constexpr int kOver = 4;
    void setUp (int) override
    {
        tracker_.prepare (fs()); tracker_.setRange (NoteRange::full());
        over_.setFactor (kOver);
        line_.prepare ((int) (fs() * kOver / 25.0 / 6.0 * 1.6) + 16); comb_.prepare ((int) (fs() / 25.0) + 16);
        crisp_.set (fs(), 1800.0, 0.7071); drift_.set (fs(), 8.0); shelf_.prepare (fs(), Shelf::Side::high, 2500.0, 0.7071);
        calm_ = 1.0 - std::exp (-1.0 / (0.006 * fs())); quick_ = 1.0 - std::exp (-1.0 / (0.004 * fs())); slow_ = 1.0 - std::exp (-1.0 / (0.15 * fs()));
        for (auto* g : { &depth_, &buzz_, &resonance_, &effect_, &direct_ }) g->prepare (fs(), 8.0);
    }
    void changed (int) noexcept override
    {
        depth_.set (share (pDepth)); buzz_.set (share (pBuzz)); resonance_.set (share (pResonance)); effect_.set (share (pEffect)); direct_.set (share (pDirect));
        threshold_ = dsp::dbToGain (-10.0 - 0.5 * value (pSens)); floor_ = 0.18 * threshold_;       // it closes 15 dB further down
        shelf_.set (value (pTone));
    }

    Tracker tracker_;
    dsp::Oversampler over_;
    dsp::DelayLine line_, comb_;
    dsp::Svf swing_, crisp_;
    dsp::OnePole damp_, drift_;
    Shelf shelf_;
    Glide depth_, buzz_, resonance_, effect_, direct_;
    double open_ = 0.0, level_ = 0.0, power_ = 0.0, hertz_ = 110.0, phase_ = 0.0, pick_ = 0.0;
    double calm_ = 0.0, quick_ = 0.0, slow_ = 0.0, threshold_ = 0.01, floor_ = 0.002;
};
} // namespace sitar

// ---------------------------------------------------------------------------------------
namespace hold
{
enum Param : int
{
    pTrigger, pRise, pEffect, pSource, pTone, pDirect, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.hold";
    i.name = "Held Note";
    i.category = "Pitch";
    i.reference = "BOSS GT-1000 SOUND HOLD";
    i.method = Method::behavioural;
    i.note = "Trigger, rise and level follow the guide, including the single-note restriction. Pressed in silence it waits for the next "
             "note. Chord is our addition.";
    i.params = {
        toggle ("trigger", "Trigger", true),
        knob ("rise", "Rise Time", Unit::milliseconds, 10.0f, 3000.0f, 150.0f, 0.3f),
        knob ("effect", "Hold Level", Unit::percent, 0.0f, 120.0f, 60.0f),
        pick ("source", "Source", { "Single note", "Chord" }, 0),
        knob ("tone", "Tone", Unit::hertz, 200.0f, 16000.0f, 16000.0f, 0.3f),
        knob ("direct", "Direct", Unit::percent, 0.0f, 100.0f, 100.0f),
    };
    return i;
}

// Repeats whole periods of one note. The periods are evened out in level and played in
// an order made by chance, so that no rhythm of a loop appears.
class PeriodLoop
{
public:
    void prepare (double sampleRate)
    {
        fs_ = sampleRate; kernel_ = &ReadKernels::shared();
        store_.assign ((size_t) (0.75 * fs_) + 4096, 0.0f);
    }
    void reset() noexcept { length_ = 0; random_ = dsp::Noise (0x4D17u); }
    bool ready() const noexcept { return length_ > 0; }
    void capture (const Tracker& t, const History& past) noexcept
    {
        period_ = t.period();
        // The part of the note after the pick, as far as it goes back.
        const int most = std::min ((int) store_.size() - 1024, past.size() - 1024);
        const double old = std::min ((double) t.age() - 0.02 * fs_, 0.7 * fs_);
        periods_ = (int) std::clamp (old / period_, 4.0, (double) most / period_ - 2.0);
        length_ = (int) std::ceil (periods_ * period_) + 32;
        const float* x = past.newest() - length_ + 1;

        // Every sample gets the level of the newest period: gains per period, joined by lines.
        const auto power = [&] (int k) { double s = 1.0e-12; const int from = std::max (0, length_ - 1 - (int) ((k + 1) * period_)); for (int n = 0; n < (int) period_; ++n) s += (double) x[from + n] * x[from + n]; return s; };
        const double reference = power (0);
        double before = 1.0, now = 1.0;
        int k = -1;
        for (int n = length_ - 1; n >= 0; --n)
        {
            const double at = (length_ - 1 - n) / period_ - 0.5;
            const int cell = (int) std::floor (at);
            if (cell > k) { before = now; k = cell; now = std::clamp (std::sqrt (reference / power (std::min (k + 1, periods_ - 1))), 0.1, 10.0); }
            store_[(size_t) n] = (float) (x[n] * dsp::lerp (before, now, std::clamp (at - k, 0.0, 1.0)));
        }
        place_ = length_ - 24 - 2.0 * period_; other_ = place_;
        fade_ = 0; left_ = 0;
    }
    double next() noexcept
    {
        if (left_ <= 0 && fade_ == 0)
        {
            // Two to six periods, then a jump by whole periods to somewhere else.
            const double fade = std::min (std::max (period_, 0.012 * fs_), 0.25 * periods_ * period_);
            fadeLength_ = fade_ = std::max (8, (int) fade);
            const double longest = std::max (2.0, std::min (6.0, 0.4 * periods_));
            left_ = (int) ((2.0 + (longest - 2.0) * (0.5 + 0.5 * random_.next())) * period_);
            const double first = 16.0, last = length_ - 24.0 - fadeLength_ - left_ - fadeLength_;
            const int down = (int) std::floor ((place_ - first) / period_), up = (int) std::floor ((last - place_) / period_);
            other_ = place_;
            if (up >= -down)
            {
                int jump = -down + (int) ((0.5 + 0.5 * random_.next()) * (up + down + 0.999));
                if (jump == 0 && up + down > 0) jump = up > 0 ? 1 : -1;
                place_ += jump * period_;
            }
            else place_ -= down * period_;
        }
        const float* newest = store_.data() + length_ - 1;
        const auto at = [&] (double p) { return ReadKernels::read (kernel_->forSpeed (1.0), newest, std::clamp (length_ - 1 - p, 9.0, length_ - 10.0)); };
        double y = at (place_);
        if (fade_ > 0)
        {
            const double in = 0.5 - 0.5 * std::cos (kPi * (1.0 - (double) fade_ / fadeLength_));
            y = dsp::lerp (at (other_), y, in);
            other_ += 1.0; --fade_;
        }
        else --left_;
        place_ += 1.0;
        return y;
    }
private:
    double fs_ = 48000.0, period_ = 100.0, place_ = 0.0, other_ = 0.0;
    const ReadKernels* kernel_ = nullptr;
    std::vector<float> store_;
    dsp::Noise random_;
    int periods_ = 0, length_ = 0, fade_ = 0, fadeLength_ = 1, left_ = 0;
};

// Holds a whole spectrum: sizes from a window of 170 ms, phases that go on turning with
// the frequency measured at every peak.
class SpectrumHold
{
public:
    void prepare (double sampleRate)
    {
        size_ = 8192 * (sampleRate > 120000.0 ? 4 : (sampleRate > 60000.0 ? 2 : 1));
        fft_.prepare (size_);
        window_.resize ((size_t) size_);
        for (int i = 0; i < size_; ++i) window_[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / size_));
        for (auto* v : { &time_, &sum_ }) v->assign ((size_t) size_, 0.0f);
        for (auto* v : { &re_, &im_, &oldRe_, &oldIm_, &yr_, &yi_ }) v->assign ((size_t) size_ / 2 + 1, 0.0f);
        for (auto* v : { &speed_, &turn_ }) v->assign ((size_t) size_ / 2 + 1, 0.0);
    }
    int  span() const noexcept { return size_ + size_ / 8; }
    void capture (const History& past) noexcept
    {
        const int half = size_ / 2, back = size_ / 8;
        const auto look = [&] (int late, std::vector<float>& re, std::vector<float>& im)
        {
            const float* x = past.newest() - late - size_ + 1;
            for (int i = 0; i < size_; ++i) time_[(size_t) i] = x[i] * window_[(size_t) i];
            fft_.forward (time_.data(), re.data(), im.data());
        };
        look (back, oldRe_, oldIm_); look (0, re_, im_);
        const auto power = [&] (int k) { return (double) re_[(size_t) k] * re_[(size_t) k] + (double) im_[(size_t) k] * im_[(size_t) k]; };
        // One speed for all bins around a peak.
        int first = 0;
        for (int k = 1; k < half; ++k)
        {
            if (! (power (k) >= power (k - 1) && power (k) > power (k + 1))) continue;
            const size_t n = (size_t) k;
            const double a = (double) re_[n] * oldRe_[n] + (double) im_[n] * oldIm_[n], b = (double) im_[n] * oldRe_[n] - (double) re_[n] * oldIm_[n];
            double off = std::atan2 (b, a) - 2.0 * kPi * (((long long) k * back) % size_) / size_;
            off -= 2.0 * kPi * std::round (off / (2.0 * kPi));
            const double w = 2.0 * kPi * k / size_ + off / back;
            int last = k + 1, next = k + 1;
            while (next < half && ! (power (next) >= power (next - 1) && power (next) > power (next + 1))) ++next;
            for (int m = k + 1; m <= next && m < half; ++m) if (power (m) < power (last)) last = m;
            for (int m = first; m <= last; ++m) speed_[(size_t) m] = w;
            first = last + 1;
        }
        for (int m = first; m <= half; ++m) speed_[(size_t) m] = 2.0 * kPi * m / size_;
        std::fill (turn_.begin(), turn_.end(), 0.0);
        std::fill (sum_.begin(), sum_.end(), 0.0f);
        at_ = count_ = 0;
        // Three frames that would have come before, so that the sound is there at once.
        for (int k = -3; k < 0; ++k) frame (k);
    }
    double next() noexcept
    {
        const int hop = size_ / 4;
        if (count_ == 0) { frame (0); for (size_t k = 0; k < turn_.size(); ++k) turn_[k] = std::fmod (turn_[k] + speed_[k] * hop, 2.0 * kPi); }
        const double y = sum_[(size_t) at_];
        sum_[(size_t) at_] = 0.0f;
        at_ = (at_ + 1) & (size_ - 1);
        if (++count_ >= hop) count_ = 0;
        return y;
    }
private:
    // Adds the frame that starts `early` hops from now.
    void frame (int early) noexcept
    {
        const int half = size_ / 2, hop = size_ / 4;
        double angle = 1.0e9;
        float c = 1.0f, s = 0.0f;
        for (int k = 0; k <= half; ++k)
        {
            const size_t n = (size_t) k;
            const double a = turn_[n] + speed_[n] * hop * early;
            if (a != angle) { angle = a; c = (float) std::cos (a); s = (float) std::sin (a); }
            yr_[n] = re_[n] * c - im_[n] * s; yi_[n] = re_[n] * s + im_[n] * c;
        }
        yi_[0] = yi_[(size_t) half] = 0.0f;
        fft_.inverse (yr_.data(), yi_.data(), time_.data());
        for (int i = std::max (0, -early * hop); i < size_; ++i)
            sum_[(size_t) ((at_ + early * hop + i) & (size_ - 1))] += time_[(size_t) i] * window_[(size_t) i] * (float) (2.0 / 3.0);
    }
    int size_ = 8192, at_ = 0, count_ = 0;
    RealFft fft_;
    std::vector<float> window_, time_, sum_, re_, im_, oldRe_, oldIm_, yr_, yi_;
    std::vector<double> speed_, turn_;
};

class HeldNote : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        tracker_.reset(); past_.reset(); loop_.reset(); tone_.reset();
        effect_.snap(); direct_.snap(); fade_ = 0.0; wanted_ = held_ = false; armed_ = isOn (pTrigger); quiet_ = true; wait_ = 0;
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            tracker_.push (x); past_.push ((float) x);
            // Pressed while nothing sounds, it takes the first note that comes, once its pitch is known.
            const bool sounds = tracker_.picks().level() > 1.0e-3;
            wait_ = armed_ && sounds ? wait_ + 1 : 0;
            if (armed_ && ! sounds) quiet_ = true;
            const bool ripe = sounds && (! quiet_ || (tracker_.age() > (int) (0.06 * fs()) && (tracker_.sure() || wait_ > (int) (0.25 * fs()))));
            if (armed_ && ripe && (! held_ || fade_ <= 0.0))
            {
                armed_ = quiet_ = false; held_ = true; fade_ = 0.0;
                chord_ = whole (pSource) == 1;
                if (chord_) spectrum_.capture (past_); else loop_.capture (tracker_, past_);
                wanted_ = isOn (pTrigger);
            }
            double y = 0.0;
            if (held_)
            {
                // In with the rise time, out with the same but at most half a second. A new
                // note over an old one waits five milliseconds for the old one to go.
                const double ms = value (pRise);
                if (armed_ && ripe) fade_ -= 1.0 / (0.005 * fs());
                else fade_ += wanted_ ? 1000.0 / (ms * fs()) : -1000.0 / (std::min (ms, 500.0) * fs());
                fade_ = std::clamp (fade_, 0.0, 1.0);
                if (fade_ > 0.0) y = smoothStep (fade_) * (chord_ ? spectrum_.next() : loop_.next());
                else if (! wanted_ && ! armed_) held_ = false;
            }
            y = effect_.next() * tone_.process (y);
            if (! held_ && std::abs (y) < 1.0e-7) { tone_.reset(); y = 0.0; }
            const double d = direct_.next();
            b.left[i]  = (float) (d * b.left[i]  + y);
            b.right[i] = (float) (d * b.right[i] + y);
        }
    }
    double tailSeconds() const noexcept override { return isOn (pTrigger) ? 60.0 : 0.51; }

private:
    void setUp (int) override
    {
        tracker_.prepare (fs()); tracker_.setRange (NoteRange::full());
        loop_.prepare (fs()); spectrum_.prepare (fs()); tone_.prepare (fs(), 16000.0);
        past_.prepare (std::max ((int) (0.8 * fs()) + 4096, spectrum_.span() + 64));
        effect_.prepare (fs(), 6.0); direct_.prepare (fs(), 6.0);
    }
    void changed (int index) noexcept override
    {
        effect_.set (share (pEffect)); direct_.set (share (pDirect));
        if (index == pTone) tone_.set (value (pTone));
        if (index == pTrigger) { wanted_ = isOn (pTrigger); armed_ = wanted_; quiet_ = false; }
    }

    Tracker tracker_;
    History past_;
    PeriodLoop loop_;
    SpectrumHold spectrum_;
    ToneCut tone_;
    Glide effect_, direct_;
    double fade_ = 0.0;
    int wait_ = 0;
    bool wanted_ = false, held_ = false, armed_ = false, chord_ = false, quiet_ = false;
};
} // namespace hold

void addSmoothNeck (Registry&);

void addStrings (Registry& r)
{
    addBlock<sitar::RagaBridge> (r, sitar::info());
    addSmoothNeck (r);
    addBlock<hold::HeldNote> (r, hold::info());
}
} // namespace mr::pitch
