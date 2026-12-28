// Plays impulse responses: speaker cabinets, rooms, anything linear.
// One or two files, up to ten seconds each, without added delay.
#include "Convolver.h"
#include "FileBlocks.h"
#include "FileSupport.h"
#include "SincResampler.h"
#include "WavFile.h"

#include <array>
#include <cstdio>
#include <new>

namespace mr
{
namespace
{
using dsp::kPi;
using dsp::Smoother;
using namespace file;

constexpr double kMaxSeconds = 10.0;
constexpr double kMaxOffsetMs = 10.0;   // travel of the offset control
constexpr double kMaxSearchMs = 20.0;   // how far apart two files may be for the automatic alignment
constexpr int kChunk = 128;
constexpr int kControlInterval = 32;

// --- preparation, control thread ------------------------------------------------

struct Source { std::string name; Recording audio; };
using Sources = std::vector<Source>;    // none, one or two

size_t transformSize (size_t atLeast) { size_t n = 64; while (n < atLeast) n <<= 1; return n; }

// Power gain for a signal with equal energy per octave from 50 Hz to 10 kHz, which is
// closer to what an instrument does with a cabinet than white noise would be.
// The average of both sides for a stereo response.
double musicalPower (const Response& r, double fs)
{
    const size_t n = transformSize (std::max ({ r.left.size(), r.right.size(), (size_t) (fs / 10.0) }));
    std::vector<float> re (r.left), im (r.right);
    re.resize (n, 0.0f); im.resize (n, 0.0f);
    SplitFft ((int) n).forward (re, im);
    const auto at = [&] (size_t k) { return (double) re[k] * re[k] + (double) im[k] * im[k]; };
    double sum = 0.0, weights = 0.0;
    for (size_t k = 1; k < n / 2; ++k)
    {
        const double f = (double) k * fs / (double) n;
        if (f < 50.0 || f > 10000.0) continue;
        // A bin and its mirror image together hold twice the power of left plus right.
        sum += (at (k) + at (n - k)) * (r.stereo() ? 0.25 : 0.5) / f; weights += 1.0 / f;
    }
    return sum / weights;
}

double energy (const std::vector<float>& h, size_t count)
{
    double e = 0.0;
    for (size_t i = 0; i < std::min (count, h.size()); ++i) e += (double) h[i] * h[i];
    return e;
}

// Samples at the start that hold less than a hundred-millionth of the energy.
size_t silentStart (const std::vector<float>& h)
{
    const double limit = 1.0e-8 * energy (h, h.size());
    double e = 0.0; size_t i = 0;
    for (; i < h.size(); ++i) { e += (double) h[i] * h[i]; if (e > limit) break; }
    return i;
}

// How many samples later than `a` the response `b` arrives: the peak of their correlation.
// Its sign is ignored, a microphone behind the cabinet is still the same sound.
int arrival (const Response& a, const Response& b, double fs)
{
    const size_t reach = (size_t) (kMaxSearchMs * 0.001 * fs), length = (size_t) (0.05 * fs) + reach, n = transformSize (2 * length);
    std::vector<float> ar (n, 0.0f), ai (n, 0.0f), br (n, 0.0f), bi (n, 0.0f);
    for (size_t i = 0; i < length; ++i)
        for (int s = 0; s < 2; ++s)
        {
            if (i < a.side (s).size()) ar[i] += a.side (s)[i];
            if (i < b.side (s).size()) br[i] += b.side (s)[i];
        }
    const SplitFft fft ((int) n);
    fft.forward (ar, ai); fft.forward (br, bi);
    std::vector<float> re (n), im (n);
    for (size_t k = 0; k < n; ++k)
    {
        // The conjugate of conj (A) B; a second forward transform then gives the correlation.
        re[k] = ar[k] * br[k] + ai[k] * bi[k];
        im[k] = ai[k] * br[k] - ar[k] * bi[k];
    }
    fft.forward (re, im);
    int best = 0; float peak = std::abs (re[0]);
    for (int lag = 1; lag <= (int) reach; ++lag)
        for (int l : { lag, -lag })
            if (const float c = std::abs (re[(size_t) (l + (int) n) & (n - 1)]); c > peak * 1.0001f) { peak = c; best = l; }
    return best;
}

Response toResponse (const Recording& r, double fs)
{
    const int rate = (int) std::lround (fs);
    const auto limit = (size_t) std::ceil (kMaxSeconds * fs);
    Response out;
    for (size_t c = 0; c < r.channels.size(); ++c)
    {
        auto h = resample (r.channels[c], r.sampleRate, rate, limit);
        // Convolution adds up taps, and at another rate there is another number of them.
        if (r.sampleRate != rate) for (auto& x : h) x *= (float) ((double) r.sampleRate / rate);
        if (r.shortened)
        {
            const size_t fade = std::min (h.size(), (size_t) (0.02 * fs));
            for (size_t i = 0; i < fade; ++i) h[h.size() - 1 - i] *= (float) Ramp::smooth ((double) i / (double) fade);
        }
        (c == 0 ? out.left : out.right) = std::move (h);
    }
    return out;
}

// --- one set of responses with everything that belongs to it ----------------------

// Delay that changes by fading between two places instead of sliding, which would bend the pitch.
class StepDelay
{
public:
    void prepare (int longest, int fadeSamples)
    {
        size_t n = 4; while ((int) n < longest + 2) n <<= 1;
        for (auto& r : ring_) r.assign (n, 0.0f);
        length_ = std::max (1, fadeSamples);
        reset (0);
    }
    void reset (int delay) noexcept
    {
        for (auto& r : ring_) std::fill (r.begin(), r.end(), 0.0f);
        now_ = next_ = std::clamp (delay, 0, (int) ring_[0].size() - 1); left_ = 0; w_ = 0;
    }
    void process (float* l, float* r, int n, int target) noexcept
    {
        const size_t mask = ring_[0].size() - 1;
        target = std::clamp (target, 0, (int) mask);
        for (int i = 0; i < n; ++i)
        {
            w_ = (w_ + 1) & mask;
            ring_[0][w_] = l[i]; ring_[1][w_] = r[i];
            if (left_ == 0 && target != now_) { next_ = target; left_ = length_; }
            const size_t a = (w_ - (size_t) now_) & mask;
            l[i] = ring_[0][a]; r[i] = ring_[1][a];
            if (left_ > 0)
            {
                const size_t b = (w_ - (size_t) next_) & mask;
                const float g = (float) (1.0 - (double) left_ / length_);
                l[i] += g * (ring_[0][b] - l[i]); r[i] += g * (ring_[1][b] - r[i]);
                if (--left_ == 0) now_ = next_;
            }
        }
    }
private:
    std::vector<float> ring_[2];
    size_t w_ = 0;
    int now_ = 0, next_ = 0, left_ = 0, length_ = 1;
};

struct Controls { const float* blend; double offsetMs; bool align, flip, match; };

class ResponseSet
{
public:
    ResponseSet (const Sources& sources, double fs) : fs_ (fs)
    {
        std::vector<Response> responses;
        for (const auto& s : sources) responses.push_back (toResponse (s.audio, fs));
        if (responses.size() == 2)
        {
            // When the second file arrives late, its silent start is left out here, so that
            // lining the two up does not have to delay the first one.
            auto& b = responses[1];
            lag_ = arrival (responses[0], b, fs);
            size_t silent = silentStart (b.left);
            if (b.stereo()) silent = std::min (silent, silentStart (b.right));
            advanced_ = std::clamp (lag_, 0, (int) silent);
            for (auto* h : { &b.left, &b.right }) if (! h->empty()) h->erase (h->begin(), h->begin() + advanced_);
        }
        for (size_t k = 0; k < responses.size(); ++k)
        {
            const auto& r = responses[k];
            match_[k] = std::clamp (1.0 / std::sqrt (std::max (musicalPower (r, fs), 1.0e-12)), 0.01, 100.0);
            seconds_ = std::max (seconds_, (double) std::max (r.left.size(), r.right.size()) / fs);
            gain_[k].prepare (fs, 10.0);
            delay_[k].prepare ((int) ((2.0 * kMaxOffsetMs + kMaxSearchMs) * 0.001 * fs) + 1, (int) (0.01 * fs));
        }
        convolver_.prepare (responses);
    }

    int count() const noexcept         { return convolver_.numResponses(); }
    double seconds() const noexcept    { return seconds_; }
    double match (int k) const noexcept { return match_[(size_t) k]; }
    double lagMs() const noexcept      { return 1000.0 * lag_ / fs_; }

    void reset() noexcept { convolver_.reset(); fresh_ = true; }

    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const Controls& c) noexcept
    {
        if (count() == 0) { std::copy_n (inL, n, outL); std::copy_n (inR, n, outR); return; }

        float* l[2] { outL, second_[0] }; float* r[2] { outR, second_[1] };
        convolver_.process (inL, inR, l, r, n);

        // Distance the second one has to be moved back, after what was cut from its start.
        const int offset = (int) std::lround (c.offsetMs * 0.001 * fs_) + (c.align ? -lag_ : 0) + advanced_;
        const int wait[2] { std::max (0, -offset), std::max (0, offset) };
        for (int k = 0; k < count(); ++k)
        {
            const double g = (c.match ? match_[(size_t) k] : 1.0) * (k == 1 && c.flip ? -1.0 : 1.0);
            auto& s = gain_[(size_t) k];
            if (fresh_) { s.snap (g); if (count() == 2) delay_[(size_t) k].reset (wait[k]); } else s.set (g);
            if (count() == 2) delay_[(size_t) k].process (l[k], r[k], n, wait[k]);
            for (int i = 0; i < n; ++i) { const float v = (float) s.next(); l[k][i] *= v; r[k][i] *= v; }
        }
        fresh_ = false;
        if (count() == 2)
            for (int i = 0; i < n; ++i) { outL[i] += c.blend[i] * (l[1][i] - outL[i]); outR[i] += c.blend[i] * (r[1][i] - outR[i]); }
    }

private:
    double fs_;
    Convolver convolver_;
    std::array<StepDelay, 2> delay_;
    std::array<Smoother, 2> gain_;
    std::array<double, 2> match_ { 1.0, 1.0 };
    float second_[2][kChunk] {};
    double seconds_ = 0.0;
    int lag_ = 0, advanced_ = 0;
    bool fresh_ = true;
};

// Second-order cut on both sides. At the end of its travel it is faded out completely.
class CutFilter
{
public:
    explicit CutFilter (bool high) noexcept : high_ (high) {}
    void prepare (double fs) noexcept { fs_ = fs; hz_.prepare (fs / kControlInterval, 15.0); in_.prepare (fs, 10.0); }
    void set (double hz, bool on) noexcept { hz_.set (std::log (hz)); in_.set (on); }
    void reset() noexcept { l_.reset(); r_.reset(); hz_.snap (hz_.target()); in_.snap (in_.rising()); design(); }
    void control() noexcept { if (hz_.moving()) { hz_.next(); design(); } }
    void process (float& l, float& r) noexcept
    {
        const double a = l_.process (l), b = r_.process (r), g = in_.next();
        if (g <= 0.0) return;
        l = (float) (l + g * (a - l)); r = (float) (r + g * (b - r));
    }
private:
    void design() noexcept
    {
        const double f = std::exp (hz_.value()), q = std::sqrt (0.5);
        for (auto* b : { &l_, &r_ }) { if (high_) b->lowpass (fs_, f, q); else b->highpass (fs_, f, q); }
    }
    bool high_;
    double fs_ = 48000.0;
    Smoother hz_;
    Ramp in_;
    dsp::Biquad l_, r_;
};

std::string number (double v, const char* format) { char text[32]; std::snprintf (text, sizeof text, format, v); return text; }

class IrBlock : public FileEffect
{
public:
    enum Param { lowCut, highCut, blend, offset, pan, level, align, flip, match, numParams };
    static constexpr float kLowest = 20.0f, kHighest = 20000.0f;

    IrBlock() { active_ = std::make_unique<ResponseSet> (Sources {}, 48000.0); }
    ~IrBlock() override { delete fading_; }

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        swap_.clear();
        delete fading_; fading_ = nullptr;
        active_ = std::make_unique<ResponseSet> (sources_, fs_);
        report (*active_);
        blend_.prepare (fs_, 10.0); left_.prepare (fs_, 10.0); right_.prepare (fs_, 10.0);
        low_.prepare (fs_); high_.prepare (fs_);
        cross_.prepare (fs_, 30.0);
        for (int i = 0; i < numParams; ++i) apply (i);
        reset();
    }

    void reset() noexcept override
    {
        // A set that was being faded out, or one that is waiting, need no fade now.
        if (fading_ != nullptr) { swap_.retire (fading_); fading_ = nullptr; }
        if (swap_.canRetire()) if (auto* next = swap_.take()) { swap_.retire (active_.release()); active_.reset (next); }
        active_->reset();
        blend_.snap (blend_.target()); left_.snap (left_.target()); right_.snap (right_.target());
        low_.reset(); high_.reset();
        cross_.snap (true);
        counter_ = 0;
        started_ = false;
    }

    void setParameter (int index, float value) noexcept override
    {
        if (index < 0 || index >= numParams || ! std::isfinite (value)) return;
        values_[(size_t) index] = value;
        apply (index);
    }

    void process (Block& b) noexcept override
    {
        const FlushTiny guard;
        for (int done = 0; done < b.numSamples;)
        {
            if (! started_) { if (swap_.waiting()) reset(); started_ = true; } // nothing was heard yet that would have to be faded out
            if (fading_ == nullptr && swap_.canRetire())
                if (auto* next = swap_.take()) { fading_ = active_.release(); active_.reset (next); cross_.snap (false); cross_.set (true); }

            const int n = std::min (kChunk, b.numSamples - done);
            float* l = b.left + done; float* r = b.right + done;
            for (int i = 0; i < n; ++i) { in_[0][i] = clean (l[i]); in_[1][i] = clean (r[i]); mix_[i] = (float) blend_.next(); }
            const Controls c { mix_, values_[offset], values_[align] >= 0.5f, values_[flip] >= 0.5f, values_[match] >= 0.5f };
            active_->process (in_[0], in_[1], out_[0], out_[1], n, c);
            if (fading_ != nullptr)
            {
                fading_->process (in_[0], in_[1], old_[0], old_[1], n, c);
                for (int i = 0; i < n; ++i)
                {
                    const float g = (float) Ramp::smooth (cross_.next());
                    for (int s = 0; s < 2; ++s) out_[s][i] = old_[s][i] + g * (out_[s][i] - old_[s][i]);
                }
                if (cross_.done()) { swap_.retire (fading_); fading_ = nullptr; }
            }
            for (int i = 0; i < n; ++i)
            {
                if (--counter_ <= 0) { counter_ = kControlInterval; low_.control(); high_.control(); }
                float x = out_[0][i], y = out_[1][i];
                low_.process (x, y); high_.process (x, y);
                l[i] = (float) (x * left_.next()); r[i] = (float) (y * right_.next());
            }
            done += n;
        }
    }

    double tailSeconds() const noexcept override { return tail_.load (std::memory_order_relaxed); }

    bool loadResource (const std::string& resource, std::string& error) override
    {
        try
        {
            Sources next;
            const auto [first, second] = splitImpulsePaths (resource);
            if (first.empty() && ! second.empty()) { error = "The first impulse response is missing."; return false; }
            for (const auto& path : { first, second })
            {
                if (path.empty()) continue;
                Source s { fileName (path), {} };
                std::string why;
                if (! readWav (toPath (path), kMaxSeconds, s.audio, why)) { error = s.name + ": " + why; return false; }
                if (s.audio.channels.size() > 2)
                {
                    error = s.name + ": the file has " + std::to_string (s.audio.channels.size()) + " channels. Only mono and stereo responses can be used.";
                    return false;
                }
                double e = 0.0;
                for (const auto& c : s.audio.channels) e += energy (c, c.size());
                if (e <= 1.0e-20) { error = s.name + ": the file contains only silence."; return false; }
                next.push_back (std::move (s));
            }
            if (fs_ > 0.0)
            {
                auto set = std::make_unique<ResponseSet> (next, fs_);
                report (*set);
                swap_.reclaim();
                swap_.publish (std::move (set));
            }
            sources_ = std::move (next);
            return true;
        }
        catch (const std::bad_alloc&)     { error = "There is not enough memory for this file."; }
        catch (const std::exception& e)   { error = std::string ("The file could not be loaded: ") + e.what(); }
        return false;
    }

    void collectGarbage() override { swap_.reclaim(); }

    std::string describeResource() const override
    {
        std::string text;
        for (const auto& s : sources_)
        {
            if (! text.empty()) text += "  +  ";
            text += s.name + (s.audio.channels.size() == 2 ? ", stereo, " : ", mono, ") + number ((double) s.audio.length() / s.audio.sampleRate, "%.2f s");
            if (s.audio.shortened) text += " (shortened)";
        }
        return text;
    }

    int numReadouts() const noexcept override { return 3; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "Length, s" : (i == 1 ? "Second arrives later by, ms" : (i == 2 ? "Level match, dB" : "")); }
    float readout (int i) const noexcept override { return i >= 0 && i < 3 ? readouts_[(size_t) i].load (std::memory_order_relaxed) : 0.0f; }

private:
    void apply (int index) noexcept
    {
        const auto v = [this] (Param p) { return (double) values_[p]; };
        switch (index)
        {
            case lowCut:  low_.set (std::clamp (v (lowCut), 20.0, 2000.0), values_[lowCut] > kLowest); break;
            case highCut: high_.set (std::clamp (v (highCut), 200.0, 20000.0), values_[highCut] < kHighest); break;
            case blend:   blend_.set (std::clamp (v (blend) / 100.0, 0.0, 1.0)); break;
            case pan:
            case level:
            {
                // Constant power, unity in the middle.
                const double g = std::sqrt (2.0) * dsp::dbToGain (v (level)), a = (std::clamp (v (pan) / 100.0, -1.0, 1.0) + 1.0) * kPi / 4.0;
                left_.set (g * std::cos (a)); right_.set (g * std::sin (a));
                break;
            }
            default: break; // read where they are used
        }
    }

    void report (const ResponseSet& s) noexcept
    {
        tail_.store (s.seconds(), std::memory_order_relaxed);
        readouts_[0].store ((float) s.seconds(), std::memory_order_relaxed);
        readouts_[1].store ((float) s.lagMs(), std::memory_order_relaxed);
        readouts_[2].store ((float) dsp::gainToDb (s.match (0)), std::memory_order_relaxed);
    }

    // control thread
    Sources sources_;
    double fs_ = 0.0;

    // shared
    Swap<ResponseSet> swap_;
    std::atomic<double> tail_ { 0.0 };
    std::array<std::atomic<float>, 3> readouts_ {};

    // audio thread
    std::array<float, numParams> values_ { kLowest, kHighest, 50.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f };
    std::unique_ptr<ResponseSet> active_; // never null
    ResponseSet* fading_ = nullptr;
    Ramp cross_;
    Smoother blend_, left_, right_;
    CutFilter low_ { false }, high_ { true };
    int counter_ = 0;
    bool started_ = false;
    float in_[2][kChunk] {}, out_[2][kChunk] {}, old_[2][kChunk] {}, mix_[kChunk] {};
};
} // namespace

void registerIrBlock (Registry& r)
{
    EffectInfo i;
    i.id = "file.impulse";
    i.name = "Echo Print";
    i.category = "Cabinet";
    i.method = Method::behavioural;
    i.note = "Convolves the signal with one or two recorded impulse responses (WAV, mono or stereo, up to 10 s) without adding delay. "
             "Auto align moves the second one to where it matches the first best; Offset comes on top of that. "
             "Level match brings every response to the same level for a signal with equal energy in each octave. "
             "Low cut and High cut are out of the signal path at the ends of their travel.";
    i.params = {
        { "lowcut",  "Low cut",     Unit::hertz,        IrBlock::kLowest, 1000.0f, IrBlock::kLowest, 0.35f },
        { "highcut", "High cut",    Unit::hertz,        1000.0f, IrBlock::kHighest, IrBlock::kHighest, 0.5f },
        { "blend",   "Blend",       Unit::percent,      0.0f, 100.0f, 50.0f },
        { "offset",  "Offset",      Unit::milliseconds, (float) -kMaxOffsetMs, (float) kMaxOffsetMs, 0.0f },
        { "pan",     "Pan",         Unit::percent,      -100.0f, 100.0f, 0.0f },
        { "level",   "Level",       Unit::decibel,      -36.0f, 12.0f, 0.0f },
        { "align",   "Auto align",  Unit::onOff,        0.0f, 1.0f, 1.0f },
        { "flip",    "Flip second", Unit::onOff,        0.0f, 1.0f, 0.0f },
        { "match",   "Level match", Unit::onOff,        0.0f, 1.0f, 1.0f },
    };
    r.add ({ i, [] { return std::make_unique<IrBlock>(); } });
}
} // namespace mr
