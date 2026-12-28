// Three bands side by side, each with a job of its own: the lows go through a compressor,
// the mids and the highs through one of the family's circuits each.
#include "Borrowed.h"
#include "Desk.h"

#include <atomic>
#include <cstring>

namespace mr::drive
{
namespace
{
class Delta : public Effect
{
    enum { midDrive, highDrive, lowLevel, midLevel, highLevel, lowComp, midType, highType, midVoice, highVoice, turbo, lowLp, midHp, midLp, highHp, highLp, compType, compMode, compRatio, lowMute, midMute, highMute, numParams };
public:
    static EffectInfo describe()
    {
        const std::vector<std::string> types { "Off", "Copper", "Umber", "Twin tight", "Twin raw", "Flint" }, voices { "Flat", "Low", "Mid", "Both" };
        const auto db = mr::Unit::decibel;
        return behaves ("drive.delta", "Delta Band Distortion", "Darkglass Entropia (Anagram)",
                        "The original is a closed digital design whose parameters, ranges and defaults are published and followed. The drives in the mid and the high band are the circuits of Copper, Umber, Twin Ridge (both of its paths) and Flint, with nothing but the distorted signal; which circuits the original really has is known by name only. "
                        "Voice turns the switches those circuits have: Grunt and Attack, Growl and Bite, or in their place the Era and Filter controls. The slopes of 12 dB per octave, the times of the compressor and the 12 dB of Turbo are ours. Two drives at once cost as much as the two blocks do.",
                        { dial ("mid-drive", "Mid Drive", 0, 10, 5), dial ("high-drive", "High Drive", 0, 10, 5), dial ("low-level", "Low Level", -24, 12, 0, db), dial ("mid-level", "Mid Level", -24, 12, 0, db), dial ("high-level", "High Level", -24, 12, 0, db),
                          dial ("low-comp", "Low Comp", 0, 10, 5), picker ("mid-type", "Mid Type", 2, types), picker ("high-type", "High Type", 1, types), picker ("mid-voice", "Mid Voice", 2, voices), picker ("high-voice", "High Voice", 2, voices), toggle ("turbo", "Turbo", true),
                          sweep ("low-lp", "Low LP", 40, 20000, 250), sweep ("mid-hp", "Mid HP", 20, 16000, 250), sweep ("mid-lp", "Mid LP", 100, 20000, 800), sweep ("high-hp", "High HP", 20, 16000, 800), sweep ("high-lp", "High LP", 1000, 20000, 20000),
                          picker ("comp-type", "Comp Type", 1, { "Off", "FET", "SCI" }),
                          picker ("comp-mode", "Comp Mode", 0, { "Fast / Fast", "Fast / Medium", "Fast / Slow", "Medium / Fast", "Medium / Medium", "Medium / Slow", "Slow / Fast", "Slow / Medium", "Slow / Slow" }),
                          picker ("comp-ratio", "Comp Ratio", 0, { "4:1", "8:1", "12:1", "20:1" }), toggle ("low-mute", "Low Mute", false), toggle ("mid-mute", "Mid Mute", false), toggle ("high-mute", "High Mute", false) });
    }

    Delta()
    {
        const auto info = describe();
        for (int i = 0; i < numParams; ++i) { list_[i] = info.params[(size_t) i].unit == mr::Unit::choice; smooth_[i].snap (info.params[(size_t) i].def); picked_[i] = (int) std::lround (info.params[(size_t) i].def); }
    }

    int numReadouts() const noexcept override             { return 1; }
    const char* readoutName (int) const noexcept override { return "Gain reduction"; }
    float readout (int) const noexcept override           { return shown_.load (std::memory_order_relaxed); }

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        ready_ = true;
        constexpr const char* id[numDrives] { "drive.copper", "drive.umber", "drive.twin-ridge", "drive.flint" };
        for (auto& band : band_)
            for (int d = 0; d < numDrives; ++d)
            {
                auto& b = band.drive[d];
                ready_ = b.take (id[d]) && ready_;
                if (! ready_) return;
                b.set ("blend", d == flint ? 100.0 : 10.0);       // nothing but the drive
                push_[d] = b.index (d == flint ? "distortion" : "drive");
                turned_[d] = { b.index ("grunt"), b.index ("attack"), b.index ("era"), b.index ("growl"), b.index ("bite"), b.index ("filter"), b.index ("mod") };
                b.prepare (sampleRate, kChunk);
                factor_[d] = b.oversampling();
            }
        for (auto& s : smooth_) s.prepare (sampleRate / kChunk, 12.0);
        for (auto& s : sense_) s.prepare (sampleRate);
        fadeOut_ = 1.0 / (0.003 * sampleRate); fadeIn_ = 1.0 / (0.008 * sampleRate);
        reset();
    }
    void reset() noexcept override
    {
        for (auto& s : smooth_) s.snap (s.target());
        fade_ = 1.0; wrong_ = false; left_ = 0;
        pick();
    }
    void setParameter (int index, float value) noexcept override
    {
        smooth_[index].set (list_[index] ? std::round (value) : value);
        wrong_ = wrong_ || list_[index];
    }
    double tailSeconds() const noexcept override { return 0.6; }

    // The circuits work on short pieces of sound, whatever the host's blocks are: the
    // boundaries stay where they are in time, so block sizes do not matter.
    void process (Block& b) noexcept override
    {
        if (! ready_) return;
        for (int i = 0; i < b.numSamples;)
        {
            if (left_ == 0) { left_ = kChunk; tune (false); }
            const int n = std::min (left_, b.numSamples - i);
            chunk (b.left + i, b.right + i, n);
            left_ -= n; i += n;
        }
    }

private:
    static constexpr int kChunk = 32;
    enum { copper, umber, twin, flint, numDrives };
    struct Knobs { int grunt, attack, era, growl, bite, filter, mod; };
    struct Band { Borrowed drive[numDrives]; };
    static int circuitOf (int type) noexcept { constexpr int of[6] { -1, copper, umber, twin, twin, flint }; return of[type]; }

    void pick() noexcept
    {
        for (int i = 0; i < numParams; ++i) if (list_[i]) { picked_[i] = (int) std::lround (smooth_[i].target()); smooth_[i].snap (smooth_[i].target()); }
        wrong_ = false;
        if (! ready_) return;
        for (int k = 0; k < 2; ++k)
        {
            const int type = picked_[midType + k], voice = picked_[midVoice + k], d = circuitOf (type);
            if (d < 0) continue;
            auto& b = band_[k].drive[d];
            const auto& t = turned_[d];
            const bool low = voice == 1 || voice == 3, mid = voice == 2 || voice == 3;
            if (d == copper) { b.set (t.grunt, low ? 2.0 : 0.0); b.set (t.attack, mid ? 1.0 : 0.0); }
            if (d == twin)   { b.set (t.growl, low ? 1.0 : 0.0); b.set (t.bite, mid ? 1.0 : 0.0); b.set (t.mod, type == 3 ? 10.0 : 0.0); }
            constexpr double era[4] { 5.0, 10.0, 0.0, 2.5 }, filter[4] { 4.0, 8.0, 1.0, 6.0 }; // no switches here, so the tone control stands in
            if (d == umber)  b.set (t.era, era[voice]);
            if (d == flint)  b.set (t.filter, filter[voice]);
            b.set (push_[d], smooth_[midDrive + k].value());
            b.reset();
        }
        // What stays clean takes as long as the circuit next to it: the one in the mid band, if any.
        const int beside = circuitOf (picked_[midType]), other = circuitOf (picked_[highType]), factor = beside >= 0 ? factor_[beside] : (other >= 0 ? factor_[other] : 4);
        for (int c = 0; c < 2; ++c) { clean_[c].setFactor (factor); clean_[c].reset(); sense_[c].reset(); for (auto& f : filter_[c]) f.reset(); }
        loud_[0] = loud_[1] = 0.0; ticks_ = 0;
        tune (true);
    }

    void tune (bool now) noexcept
    {
        if (! now) for (int i = 0; i < numParams; ++i) if (! list_[i]) smooth_[i].next();
        const auto value = [this] (int p) { return smooth_[p].value(); };
        // At the bottom of its range a high-pass is out of the way.
        const auto from = [&value] (int p) { const double hz = value (p); return hz * dsp::lerp (0.15, 1.0, std::clamp (0.5 * (hz - 20.0), 0.0, 1.0)); };
        for (auto& f : filter_)
        {
            f[0].lowpass (fs_, value (lowLp), 0.7071);
            f[1].highpass (fs_, from (midHp), 0.7071); f[2].lowpass (fs_, value (midLp), 0.7071);
            f[3].highpass (fs_, from (highHp), 0.7071); f[4].lowpass (fs_, value (highLp), 0.7071);
        }
        // How loud the bare drives are at the same settings, evened out.
        constexpr double even[6] { 0.0, -1.0, -3.0, -7.5, -4.0, -3.0 };
        for (int k = 0; k < 2; ++k)
        {
            const int type = picked_[midType + k], d = circuitOf (type);
            if (d >= 0) band_[k].drive[d].set (push_[d], value (midDrive + k));
            level_[k + 1].to (dsp::dbToGain (value (midLevel + k) + even[type]) * (1.0 - value (midMute + k)), kChunk, now);
        }
        push12_.to (dsp::dbToGain (12.0 * value (turbo)), kChunk, now);

        const int type = picked_[compType], mode = picked_[compMode];
        constexpr double attack[3] { 0.8, 6.0, 25.0 }, release[3] { 60.0, 180.0, 500.0 }, ratios[4] { 4.0, 8.0, 12.0, 20.0 };
        rise_ = 1.0 - std::exp (-1000.0 / (attack[mode / 3] * fs_)); fall_ = 1.0 - std::exp (-1000.0 / (release[mode % 3] * fs_));
        ratio_ = ratios[picked_[compRatio]]; threshold_ = -10.0 - 3.0 * value (lowComp); knee_ = type == 1 ? 2.0 : 14.0;
        if (now) for (auto& s : squeeze_) s.to (type == 0 ? 1.0 : dsp::dbToGain (-compressed (-18.0, threshold_, ratio_, knee_)), 1, true);
        level_[0].to (dsp::dbToGain (value (lowLevel)) * (1.0 - value (lowMute)), kChunk, now);
    }

    void chunk (float* left, float* right, int n) noexcept
    {
        float* const io[2] { left, right };
        float part[2][2][kChunk];                                 // band, channel
        double clean[2][kChunk];
        const int type[2] { picked_[midType], picked_[highType] }, comp = picked_[compType];
        for (int i = 0; i < n; ++i)
        {
            double low[2];
            for (int c = 0; c < 2; ++c)
            {
                auto& f = filter_[c];
                const double x = io[c][i];
                low[c] = f[0].process (x);
                part[0][c][i] = (float) f[2].process (f[1].process (x)); part[1][c][i] = (float) f[4].process (f[3].process (x));
                // FET listens to the peaks as they come, SCI to the level behind them.
                const double level = sense_[c].process (low[c]);
                const double now = comp == 1 ? std::abs (low[c]) : level;
                loud_[c] += (now > loud_[c] ? rise_ : fall_) * (now - loud_[c]);
            }
            if (i + 1 == n) shown_.store (comp > 0 ? (float) -std::min (compressed (dsp::gainToDb (loud_[0]) - 3.01, threshold_, ratio_, knee_), compressed (dsp::gainToDb (loud_[1]) - 3.01, threshold_, ratio_, knee_)) : 0.0f, std::memory_order_relaxed);
            if (comp > 0 && (++ticks_ & 3) == 0)
                for (int c = 0; c < 2; ++c) squeeze_[c].to (dsp::dbToGain (compressed (dsp::gainToDb (loud_[c]) - 3.01, threshold_, ratio_, knee_) - compressed (-18.0, threshold_, ratio_, knee_)), 4, false);
            const double g = level_[0].next(), push = push12_.next();
            for (int c = 0; c < 2; ++c) clean[c][i] = g * squeeze_[c].next() * low[c];
            for (int k = 0; k < 2; ++k)
            {
                gain_[k][i] = level_[k + 1].next();
                for (int c = 0; c < 2; ++c)
                    if (type[k] == 0) clean[c][i] += gain_[k][i] * part[k][c][i]; else part[k][c][i] *= (float) push;
            }
        }
        for (int k = 0; k < 2; ++k) if (type[k] > 0) band_[k].drive[circuitOf (type[k])].process (part[k][0], part[k][1], n);
        for (int i = 0; i < n; ++i)
        {
            if (wrong_ || fade_ < 1.0) fade_ = wrong_ ? std::max (0.0, fade_ - fadeOut_) : std::min (1.0, fade_ + fadeIn_);
            for (int c = 0; c < 2; ++c)
            {
                double y = clean_[c].process (clean[c][i], [] (double v) { return v; });
                for (int k = 0; k < 2; ++k) if (type[k] > 0) y += gain_[k][i] * part[k][c][i];
                io[c][i] = (float) (fade_ * y + 1.0e-20);
            }
        }
        if (wrong_ && fade_ <= 0.0) pick();
    }

    double fs_ = 48000.0, loud_[2] {}, rise_ = 0.1, fall_ = 0.01, threshold_ = -25.0, ratio_ = 4.0, knee_ = 2.0, fade_ = 1.0, fadeOut_ = 0.01, fadeIn_ = 0.01;
    bool ready_ = false, wrong_ = false, list_[numParams] {};
    int picked_[numParams] {}, push_[numDrives] {}, factor_[numDrives] {}, left_ = 0;
    unsigned ticks_ = 0;
    Knobs turned_[numDrives] {};
    Band band_[2];
    dsp::Smoother smooth_[numParams];
    dsp::Biquad filter_[2][5];
    dsp::Oversampler clean_[2];
    Quadrature sense_[2];
    Ramp squeeze_[2], push12_, level_[3];
    double gain_[2][kChunk] {};
    std::atomic<float> shown_ { 0.0f };
};
} // namespace

void addDeltaDistortion (Registry& r) { enter<Delta> (r); }
} // namespace mr::drive
