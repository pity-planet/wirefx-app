#pragma once
// What the pitch-tracked synthesizer blocks share: one string in, a voice made from
// scratch out, mixed with the undelayed input.

#include "BlockTools.h"
#include "Voice.h"

namespace mr::pitch
{
struct Sides { double left = 0.0, right = 0.0; };

class SynthBlock : public PitchBlock
{
public:
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            string_ = mono (b, i);
            note_.push (string_);
            // The level of the string while a note is there, then the release.
            const double level = note_.gate() ? note_.level() : 0.0;
            follow_ = level > follow_ ? level : level + release_ * (follow_ - level);
            if (follow_ < 1.0e-7) follow_ = 0.0;
            const Sides y = voice();
            const double m = mix_.next(), g = level_.next(), d = g * dryShare (m);
            b.left[i]  = (float) (d * b.left[i]  + g * m * y.left);
            b.right[i] = (float) (d * b.right[i] + g * m * y.right);
        }
        showVoiceDelay (2.0 * fs() / note_.hertz());     // the detector needs about two periods
    }
    void reset() noexcept override
    {
        note_.reset(); follow_ = 0.0;
        mix_.snap(); level_.snap();
        resetVoice();
    }
    double tailSeconds() const noexcept override { return 0.1 + 6.9 * releaseMs_ / 1000.0; }

protected:
    // Indices of the parameters all of them have; -1 for none.
    SynthBlock (const EffectInfo& info, int mix, int level, int instrument) : PitchBlock (info), pMix_ (mix), pLevel_ (level), pInstrument_ (instrument) {}

    virtual void prepareVoice() = 0;                     // may allocate
    virtual void resetVoice() noexcept = 0;
    virtual void tune() noexcept = 0;                    // some parameter is new
    virtual Sides voice() noexcept = 0;                  // one sample, about as loud as the string
    virtual double dryShare (double mix) const noexcept  { return 1.0 - mix; }

    // Loudness of the voice: silent while a pick waits for its pitch.
    double loudness() const noexcept { return trim_ * follow_ * note_.mute(); }
    // Makes up for what the filter takes, and for the chords a single voice leaves out:
    // a phrase of both then comes out about as loud as it went in.
    void setTrim (double db) noexcept { trim_ = dsp::dbToGain (db); }
    void setRelease (double ms) noexcept { releaseMs_ = ms; release_ = std::exp (-1000.0 / (std::max (ms, 1.0) * fs())); }

    Follower note_;
    std::shared_ptr<const WaveTables> waves_;
    double string_ = 0.0;

private:
    void setUp (int) final
    {
        note_.prepare (fs());
        waves_ = WaveTables::get (fs());
        mix_.prepare (fs(), 8.0); level_.prepare (fs(), 8.0);
        setRelease (12.0);
        prepareVoice();
    }
    void changed (int index) noexcept final
    {
        if (index == pInstrument_ && pInstrument_ >= 0) note_.setRange (rangeFor (whole (index)));
        if (index == pMix_) mix_.set (share (index));
        if (index == pLevel_) level_.set (gain (index));
        tune();
    }
    int pMix_, pLevel_, pInstrument_;
    Glide mix_, level_;
    double follow_ = 0.0, release_ = 0.99, releaseMs_ = 12.0, trim_ = 1.0;
};

// A phase that counts periods.
struct Phase
{
    double at = 0.0;
    double next (double hertz, double sampleRate) noexcept { const double p = at; at += hertz / sampleRate; at -= std::floor (at); return p; }
};

// Slow oscillator.
class Sway
{
public:
    void reset (double phase = 0.0) noexcept { at_ = phase; }
    void advance (double hertz, double sampleRate) noexcept { at_ += hertz / sampleRate; at_ -= std::floor (at_); }
    double sine (double offset = 0.0) const noexcept { return std::sin (2.0 * kPi * (at_ + offset)); }
    double triangle (double offset = 0.0) const noexcept { double p = at_ + offset; p -= std::floor (p); return p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p; }
private:
    double at_ = 0.0;
};
} // namespace mr::pitch
