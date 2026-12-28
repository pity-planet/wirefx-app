// Four bass drives of a maker who publishes the controls and a sentence about each. All of
// them keep the bottom, each in a way of its own: squeezed beside the drive, added back
// below a clipper, not touched at all, or held at the level of the metal above it.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
constexpr const char* kPublished = "The controls and their ranges are the maker's, and so are the peaking Bottom and Tone and the loss above 7 kHz that were measured on a unit of this series. The rest of the original is not public: ";

EffectInfo about (const char* id, const char* name, const char* reference, const char* ours)
{
    EffectInfo i;
    i.id = id; i.name = name; i.category = "Drive"; i.reference = reference;
    i.note = std::string (kPublished) + ours;
    i.params = Voice::commonParams ("drive", "Drive", 50);
    return i;
}

// Level of a low band, and the gain a compressor makes of it, changed smoothly.
class LowKeeper
{
public:
    void prepare (double fs, double attackMs, double releaseMs) noexcept
    {
        sense_.prepare (fs);
        rise_ = 1.0 - std::exp (-1000.0 / (attackMs * fs)); fall_ = 1.0 - std::exp (-1000.0 / (releaseMs * fs));
    }
    void reset (double gain) noexcept { sense_.reset(); level_ = 0.0; gain_.to (gain, 1, true); }
    void listen (double x) noexcept { const double now = sense_.process (x); level_ += (now > level_ ? rise_ : fall_) * (now - level_); }
    // Amplitudes of a sine, in dB against full scale. `still`: the level whose gain is 0 dB.
    void aim (double threshold, double ratio, double still) noexcept
    {
        gain_.to (dsp::dbToGain (compressed (dsp::gainToDb (level_), threshold, ratio, 6.0) - compressed (still, threshold, ratio, 6.0)), 32, false);
    }
    double next() noexcept { return gain_.next(); }
    double gain() const noexcept { return gain_.value(); }
private:
    Quadrature sense_;
    Ramp gain_;
    double level_ = 0.0, rise_ = 0.01, fall_ = 0.001;
};
constexpr double kPlayed = -15.0; // peak of a sine at the usual -18 dBFS

// Above 180 Hz a soft, uneven drive; below only a little compression.
class LowDrive : public Voice
{
public:
    LowDrive() : Voice ({ 4, 25.0, false, 0, true }) {}
    static EffectInfo describe()
    {
        return about ("drive.low", "Low Drive", "BOSS BASS OVERDRIVE / BASS OD (GX-10/GX-100, GT-1000)",
                      "the split at 180 Hz, a compressor of 2:1 below it and a soft, uneven drive of 0 to 36 dB above it are our way to a bass overdrive that keeps the fundamental.");
    }
private:
    static constexpr double kCeiling = 0.13;
    struct Side { Split split; LowKeeper keeper; Curve::Memory curve; dsp::OnePole offset; Ramp gain; double low = 0.0; };
    void prepareVoice() override
    {
        curve_.set ([] (double x) { return shapes::lopsided (x, 1.0, 0.55, [] (double v) { return std::tanh (v); }); }, 14.0);
        for (auto& s : side_) { s.split.set (coreRate(), 180.0); s.keeper.prepare (rate(), 10.0, 150.0); s.offset.set (coreRate(), 30.0); }
    }
    void resetVoice (int c) noexcept override
    {
        auto& s = side_[c];
        s.split.reset(); s.keeper.reset (dsp::dbToGain (-compressed (kPlayed, -24.0, 2.0, 6.0))); s.curve = curve_.rest(); s.offset.reset(); s.gain.to (gain_, 1, true); s.low = 0.0;
    }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override
    {
        gain_ = dsp::dbToGain (36.0 * amount) / kCeiling;
        for (auto& s : side_) { s.gain.to (gain_, 32, false); s.keeper.aim (-24.0, 2.0, kPlayed); }
    }
    double before (int c, double x) noexcept override { auto& s = side_[c]; s.keeper.listen (s.low); s.keeper.next(); s.gain.next(); return x; }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const auto part = s.split.process (x);
        s.low = part.low;
        return s.keeper.gain() * part.low + s.offset.high (kCeiling * curve_.process (s.curve, s.gain.value() * part.high));
    }
    Curve curve_;
    Side side_[2];
    double gain_ = 1.0;
};

// A hard clipper that never sees the bottom, and the bottom laid underneath.
class LowDistortion : public Voice
{
public:
    LowDistortion() : Voice ({ 8, 25.0, false, 0, true }) {}
    static EffectInfo describe()
    {
        return about ("drive.low-dist", "Low Distortion", "BOSS BASS DS (GX-10/GX-100, GT-1000)",
                      "the high-pass at 200 Hz that only the clipper has, 14 to 48 dB of gain into a hard symmetric curve and the clean band below 120 Hz are our way to a bass distortion.");
    }
private:
    static constexpr double kCeiling = 0.125;
    struct Side { dsp::Biquad high, low, top; Curve::Memory curve; Ramp gain; };
    void prepareVoice() override
    {
        curve_.set ([] (double x) { return shapes::hard (x, 0.12); }, 1.2);
        for (auto& s : side_) { s.high.highpass (coreRate(), 200.0, 0.7071); s.low.lowpass (coreRate(), 120.0, 0.7071); s.top.lowpass (rate(), 3500.0, 0.7071); }
    }
    void resetVoice (int c) noexcept override { auto& s = side_[c]; s.high.reset(); s.low.reset(); s.top.reset(); s.curve = curve_.rest(); s.gain.to (gain_, 1, true); }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override { gain_ = dsp::dbToGain (14.0 + 34.0 * amount) / kCeiling; for (auto& s : side_) s.gain.to (gain_, 32, false); }
    double before (int c, double x) noexcept override { side_[c].gain.next(); return x; }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        // The clipped path is turned over: the two filters are half a period apart where they meet.
        return s.low.process (x) - kCeiling * curve_.process (s.curve, s.gain.value() * s.high.process (x));
    }
    double after (int c, double x) noexcept override { return side_[c].top.process (x); }
    Curve curve_;
    Side side_[2];
    double gain_ = 1.0;
};

// Only the band above the split is driven. The lows go through untouched.
class SplitDrive : public Voice
{
public:
    SplitDrive() : Voice ({ 4, 20.0, false, 0, true }) {}
    static EffectInfo describe()
    {
        return about ("drive.split", "Split Drive", "BOSS HI BAND DRIVE (GX-10/GX-100, GT-1000)",
                      "that only the upper band is distorted is published; the steep split at 400 Hz, which Bottom moves between 250 and 630 Hz, and the medium-hard curve behind 10 to 46 dB of gain are ours.");
    }
private:
    static constexpr double kCeiling = 0.11;
    struct Side { Split split; Curve::Memory curve; Ramp gain; };
    void prepareVoice() override { curve_.set ([] (double x) { return shapes::rounded (x, 4.0); }, 9.0); place (0.0); }
    void resetVoice (int c) noexcept override { auto& s = side_[c]; s.split.reset(); s.curve = curve_.rest(); s.gain.to (gain_, 1, true); }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void place (double turned) noexcept
    {
        if (turned == turned_) return;
        turned_ = turned;
        const double hz = 400.0 * std::pow (turned < 0.0 ? 400.0 / 250.0 : 630.0 / 400.0, turned / 50.0);
        for (auto& s : side_) s.split.set (coreRate(), hz);
    }
    void tune (double amount) noexcept override
    {
        gain_ = dsp::dbToGain (10.0 + 36.0 * amount) / kCeiling;
        for (auto& s : side_) s.gain.to (gain_, 32, false);
        place (control (bottom));
    }
    double before (int c, double x) noexcept override { side_[c].gain.next(); return x; }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const auto part = s.split.process (x);
        return part.low + kCeiling * curve_.process (s.curve, s.gain.value() * part.high);
    }
    Curve curve_;
    Side side_[2];
    double gain_ = 1.0, turned_ = 1.0e9;
};

// Two hard stages and a scoop above 100 Hz; below, the clean bass, held at the same level.
class LowIron : public Voice
{
public:
    LowIron() : Voice ({ 8, 25.0, false, 0, true }) {}
    static EffectInfo describe()
    {
        return about ("drive.low-iron", "Low Iron", "BOSS BASS METAL DISTORTION / BASS MT (GX-10/GX-100, GT-1000)",
                      "the two hard stages with 32 to 68 dB of gain, the dip of 9 dB at 450 Hz and the clean band below 100 Hz, which a 4:1 compressor keeps level with the distortion, are our way to extreme gain for bass.");
    }
private:
    static constexpr double kCeiling = 0.15, kSecond = 6.3;
    struct Side { Split split; LowKeeper keeper; Curve::Memory first, second; dsp::Biquad lead, between, scoop; Ramp gain; double low = 0.0; };
    void prepareVoice() override
    {
        first_.set ([] (double x) { return shapes::hard (x, 0.4); }, 1.5);
        second_.set ([] (double x) { return shapes::hard (x, 0.15); }, 1.2);
        for (auto& s : side_)
        {
            s.split.set (coreRate(), 100.0); s.keeper.prepare (rate(), 8.0, 120.0);
            // With this much gain even what is left of the lowest notes clips. Turned by about a
            // third of a period it does not add to the clean band, whatever Drive says.
            s.lead.highpass (coreRate(), 78.0, 0.5);
            s.between.lowpass (coreRate(), 5000.0, 0.7071); s.scoop.peak (rate(), 450.0, 0.8, -9.0);
        }
    }
    void resetVoice (int c) noexcept override
    {
        auto& s = side_[c];
        s.split.reset(); s.keeper.reset (dsp::dbToGain (-compressed (kPlayed, -30.0, 4.0, 6.0))); s.first = first_.rest(); s.second = second_.rest();
        s.lead.reset(); s.between.reset(); s.scoop.reset(); s.gain.to (gain_, 1, true); s.low = 0.0;
    }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override
    {
        gain_ = dsp::dbToGain (32.0 + 36.0 * amount) / (kSecond * kCeiling);
        for (auto& s : side_) { s.gain.to (gain_, 32, false); s.keeper.aim (-30.0, 4.0, kPlayed); }
    }
    double before (int c, double x) noexcept override { auto& s = side_[c]; s.keeper.listen (s.low); s.keeper.next(); s.gain.next(); return x; }
    double core (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const auto part = s.split.process (x);
        s.low = part.low;
        return s.keeper.gain() * part.low + kCeiling * second_.process (s.second, kSecond * s.between.process (first_.process (s.first, s.gain.value() * s.lead.process (part.high))));
    }
    double after (int c, double x) noexcept override { return side_[c].scoop.process (x); }
    Curve first_, second_;
    Side side_[2];
    double gain_ = 1.0;
};

template <class T> void put (Registry& r) { r.add ({ T::describe(), [] { return std::make_unique<T>(); } }); }
} // namespace

void addLowDrive (Registry& r)      { put<LowDrive> (r); }
void addLowDistortion (Registry& r) { put<LowDistortion> (r); }
void addSplitDrive (Registry& r)    { put<SplitDrive> (r); }
void addLowIron (Registry& r)       { put<LowIron> (r); }
} // namespace mr::drive
