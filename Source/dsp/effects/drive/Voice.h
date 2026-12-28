#pragma once
// Frame for the behavioural drives of the family: closed digital types whose maker
// publishes the controls, but not the inside. The frame does what they have in common;
// a voice adds its filters and its way of distorting. See Docs/drive-engine.md.
//
//   high-pass > Bottom > before() > [ core(), oversampled ] > after() > Tone > 7 kHz low-pass > Solo > Direct Mix > Level

#include "../../core/Dsp.h"
#include "../../core/Effect.h"

#include <functional>
#include <memory>
#include <vector>

namespace mr::drive
{
// A distortion curve without memory that hands on its mean over each step instead of
// instants, so that far less of it folds back. Outside -reach..reach the curve has to be
// constant. One Curve serves all channels; each keeps its own Memory.
class Curve
{
public:
    struct Memory { double x = 0.0, integral = 0.0, out = 0.0; };
    void set (const std::function<double (double)>& curve, double reach); // allocates
    Memory rest() const noexcept { return { 0.0, integral (0.0), at (0.0) }; }
    double at (double x) const noexcept;                                  // the curve itself
    double process (Memory&, double x) const noexcept;

private:
    double integral (double x) const noexcept;
    double reach_ = 1.0, cell_ = 1.0;
    std::vector<double> value_, sum_;                                     // curve and integral at the grid points
};

class Voice : public Effect
{
public:
    // The controls in this order; voices append their own.
    enum Param { drive, tone, level, bottom, direct, solo, soloLevel, numCommon };
    static std::vector<ParamSpec> commonParams (std::string driveId, std::string driveName, double driveDefault);

    void prepare (double sampleRate, int maxBlock) final;
    void reset() noexcept final;
    void setParameter (int index, float value) noexcept final;
    void process (Block&) noexcept final;
    double tailSeconds() const noexcept override { return 0.1; }

protected:
    // canShare: the voice has a shareVoice().
    struct Frame { int oversampling = 4; double highPassHz = 70.0; bool steepHighPass = false; int extraParams = 0; bool canShare = false; };
    explicit Voice (Frame);

    double rate() const noexcept { return fs_; }                            // of the filters around the core
    double coreRate() const noexcept { return fs_ * frame_.oversampling; }
    double extra (int index) const noexcept { return control (numCommon + index); }
    double control (int param) const noexcept { return smooth_[(size_t) param].value(); }   // as it stands now, on its way

    // Off the audio thread, after the rates are known: the place for tables.
    virtual void prepareVoice() {}
    virtual void resetVoice (int channel) noexcept = 0;
    // Every 32 samples and after a reset. `amount` is the Drive control from 0 to 1.
    virtual void tune (double amount) noexcept = 0;
    // The two filters run at the host's rate, the core at coreRate().
    virtual double before (int /*channel*/, double x) noexcept { return x; }
    virtual double core (int channel, double x) noexcept = 0;
    virtual double after (int /*channel*/, double x) noexcept { return x; }
    // Gives channel 1 the voice's state of channel 0. With this only one channel is
    // calculated as long as both carry the same signal.
    virtual void shareVoice() noexcept {}

private:
    static constexpr int kInterval = 32;
    struct Channel
    {
        dsp::Oversampler wet, dry;                                          // the dry signal takes the same way round
        dsp::OnePole rumble;
        dsp::Biquad high, bottom, tone, top, solo;
    };
    void controls (bool snap) noexcept;
    float run (int channel, float x) noexcept;

    Frame frame_;
    double fs_ = 48000.0, wet_ = 1.0, wetStep_ = 0.0, gain_ = 1.0, gainStep_ = 0.0;
    Channel channels_[2];
    std::vector<dsp::Smoother> smooth_;
    int counter_ = 0, same_ = 0;                                            // same_: samples since left and right differed
};
} // namespace mr::drive
