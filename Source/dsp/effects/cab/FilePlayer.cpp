// Plays a response from a WAV file, with the same convolution, cross-fade and controls as
// the calculated cabinets. Nothing is modelled.
//
// The control thread reads the file and brings it to the sample rate of the host. The
// audio thread takes it over, cuts it to Length, measures its level and transforms it, a
// little at a time between two partitions of sound; what was heard before plays on until
// the new response is complete and fades in. Length, Trim Start, Normalise and Invert go
// the same way, so none of them needs the file again.
#include "Output.h"
#include "Builder.h"

#include "../../blocks/FileBlocks.h"
#include "../../blocks/FileSupport.h"
#include "../../blocks/SincResampler.h"
#include "../../blocks/WavFile.h"

#include <cstdio>
#include <new>

namespace mr::cab
{
namespace
{
constexpr double kFadeMs = 30.0;
constexpr double kLongest = 0.17;           // end of the Length control, seconds
constexpr double kRead = 10.0;              // longest silence in front of a response, seconds
constexpr float  kSilent = 0.001f;          // of the peak: -60 dB
constexpr double kLeastLevel = 0.001;       // no file is lifted by more than 60 dB
constexpr int    kPortions = 32;            // a new response is spread over this many partitions

// Where the response in a recording begins, in samples.
size_t beginning (const std::vector<std::vector<float>>& channels)
{
    float peak = 0.0f;
    for (const auto& c : channels) for (float x : c) peak = std::max (peak, std::abs (x));
    size_t first = channels.front().size();
    for (const auto& c : channels)
        first = std::min (first, (size_t) (std::find_if (c.begin(), c.end(), [&] (float x) { return std::abs (x) >= kSilent * peak; }) - c.begin()));
    return first;
}

// What the audio thread gets.
struct Response
{
    Response() { channels[0] = { 1.0f }; }  // passes the signal on
    Response (const file::Recording& r, double fs)
    {
        const int rate = (int) std::lround (fs);
        std::vector<std::vector<float>> all;
        for (const auto& c : r.channels)
        {
            all.push_back (file::resample (c, r.sampleRate, rate, (size_t) -1));
            // Convolution adds up samples, and at another rate there is another number of them.
            if (r.sampleRate != rate) for (auto& x : all.back()) x *= (float) ((double) r.sampleRate / rate);
        }
        start = (int) beginning (all);
        for (size_t i = 0; i < all.size(); ++i) channels[i] = std::move (all[i]);
    }

    std::vector<float> channels[2];         // the second one is empty for a mono file
    int start = 0;                          // first sample that is not silence
};

class FilePlayer : public FileEffect
{
public:
    enum Param { mix, level, length, lowCut, highCut, trim, normalise, invert, numParams };

    static std::vector<ParamSpec> controls()
    {
        return {
            { "mix",       "Mix",        Unit::percent,      0.0f, 100.0f, 100.0f },
            { "level",     "Level",      Unit::decibel,      -12.0f, 12.0f, 0.0f },
            { "length",    "Length",     Unit::milliseconds, 10.0f, (float) (1000.0 * kLongest), 43.0f, 0.5f },
            { "lowcut",    "Low Cut",    Unit::hertz,        20.0f, 500.0f, 20.0f, 0.4f },
            { "highcut",   "High Cut",   Unit::hertz,        1000.0f, 20000.0f, 20000.0f, 0.5f },
            { "trim",      "Trim Start", Unit::onOff,        0.0f, 1.0f, 1.0f },
            { "normalise", "Normalise",  Unit::onOff,        0.0f, 1.0f, 1.0f },
            { "invert",    "Invert",     Unit::onOff,        0.0f, 1.0f, 0.0f },
        };
    }

    explicit FilePlayer (const std::vector<ParamSpec>& params)
    {
        for (size_t i = 0; i < numParams; ++i) { ranges_[i] = { params[i].min, params[i].max, params[i].unit == Unit::onOff }; values_[i] = params[i].def; }
    }

    void prepare (double sampleRate, int) override
    {
        // 64 samples and 8192 at 48 kHz, and the same times at other rates.
        int block = 64;
        while (block * 50000.0 < 64.0 * sampleRate) block *= 2;
        length_ = (int) std::ceil (8192.0 * sampleRate / 48000.0 / block) * block;
        block_ = block; fs_ = sampleRate;
        player_.prepare (block, length_, (int) (0.001 * kFadeMs * sampleRate));
        writer_.prepare (block);
        output_.prepare (sampleRate);
        for (auto* v : { &wet_[0], &wet_[1], &piece_ }) v->assign ((size_t) block, 0.0f);
        for (int i = 0; i < Builder::kCentres; ++i)
        {
            const double w = kTau * Builder::kBand[i] / sampleRate;
            spinRe_[i] = std::cos (w); spinIm_[i] = -std::sin (w);
        }
        swap_.clear();
        response_ = recording_.channels.empty() ? std::make_unique<Response>() : std::make_unique<Response> (recording_, sampleRate);
        for (int i = 0; i < numParams; ++i) setParameter (i, (float) values_[(size_t) i]);
        changed_ = true;
        reset();
    }

    // As with the calculated cabinets, this costs a whole calculation (about a millisecond)
    // if the file or a setting has just changed.
    void reset() noexcept override
    {
        player_.clear();
        takeOver();
        if (changed_ || writing_ || waiting_ || player_.fading())
        {
            begin();
            while (! write()) {}
            player_.jump();
            waiting_ = false;
        }
        output_.snap();
        started_ = false;
    }

    void setParameter (int index, float v) noexcept override
    {
        if (index < 0 || index >= numParams || ! std::isfinite (v)) return;
        const Range& r = ranges_[(size_t) index];
        double x = std::clamp ((double) v, r.min, r.max);
        if (r.stepped) x = std::floor (x + 0.5);
        const bool moved = x != values_[(size_t) index];
        values_[(size_t) index] = x;
        switch (index)
        {
            case mix:     output_.setMix (x); break;
            case level:   output_.setLevel (x); break;
            case lowCut:  output_.setLowCut (x); break;
            case highCut: output_.setHighCut (x); break;
            default:      changed_ = changed_ || moved; break;
        }
    }

    void process (Block& b) noexcept override
    {
        if (! started_) { if (swap_.waiting()) reset(); started_ = true; } // nothing was heard yet that would have to be faded out
        for (int done = 0; done < b.numSamples;)
        {
            float* l = b.left + done; float* r = b.right + done;
            const int n = std::min (b.numSamples - done, player_.room());
            const bool complete = player_.process (l, r, wet_[0].data(), wet_[1].data(), n);
            output_.process (l, r, wet_[0].data(), wet_[1].data(), n);
            if (complete) boundary();
            done += n;
        }
    }

    double tailSeconds() const noexcept override { return used_ / fs_ + Output::ringing (values_[lowCut]); }

    // An empty path takes the file out again.
    bool loadResource (const std::string& path, std::string& error) override
    {
        try
        {
            file::Recording next;
            const std::string name = file::fileName (path);
            double seconds = 0.0;
            if (! path.empty())
            {
                std::string why;
                if (! file::readWav (file::toPath (path), kRead + kLongest, next, why)) { error = name + ": " + why; return false; }
                if (next.channels.size() > 2)
                {
                    error = name + ": the file has " + std::to_string (next.channels.size()) + " channels. Only mono and stereo responses can be used.";
                    return false;
                }
                const size_t first = beginning (next.channels), all = next.length();
                if (first == all || std::all_of (next.channels.begin(), next.channels.end(), [&] (const auto& c) { return c[first] == 0.0f; })) { error = name + ": the file contains only silence."; return false; }
                seconds = (double) all / next.sampleRate;
                // The rest is never heard. A little more is kept, because the resampler looks ahead.
                const size_t keep = std::min (all, first + (size_t) ((kLongest + 0.02) * next.sampleRate));
                for (auto& c : next.channels) c.resize (keep);
            }
            if (fs_ > 0.0)
            {
                auto response = path.empty() ? std::make_unique<Response>() : std::make_unique<Response> (next, fs_);
                swap_.reclaim();
                swap_.publish (std::move (response));
            }
            recording_ = std::move (next); name_ = name; seconds_ = seconds;
            return true;
        }
        catch (const std::bad_alloc&)   { error = "There is not enough memory for this file."; }
        catch (const std::exception& e) { error = std::string ("The file could not be loaded: ") + e.what(); }
        return false;
    }

    void collectGarbage() override { swap_.reclaim(); }

    std::string describeResource() const override
    {
        if (recording_.channels.empty()) return {};
        char text[32];
        std::snprintf (text, sizeof text, "%.0f ms", 1000.0 * seconds_);
        return name_ + (recording_.channels.size() == 2 ? ", stereo, " : ", mono, ") + text;
    }

private:
    // --- audio thread ---
    void takeOver() noexcept
    {
        if (! swap_.canRetire()) return;
        if (Response* next = swap_.take()) { swap_.retire (response_.release()); response_.reset (next); changed_ = true; writing_ = false; }
    }

    // Between two partitions: a share of the calculation, and the start of a fade.
    void boundary() noexcept
    {
        player_.transform();
        takeOver();
        if (! writing_ && ! waiting_ && changed_) begin();
        if (writing_ && write()) waiting_ = true;
        if (waiting_ && ! player_.fading()) { player_.crossOver(); waiting_ = false; }
        player_.tails();
    }

    void begin() noexcept
    {
        const Response& r = *response_;
        sides_ = r.channels[1].empty() ? 1 : 2;
        from_ = values_[trim] != 0.0 ? r.start : 0;
        const int there = (int) r.channels[0].size() - from_, wanted = (int) std::lround (0.001 * values_[length] * fs_);
        used_ = std::min ({ there, wanted, length_ });
        fade_ = used_ < there ? used_ / 4 : 0;      // a file that ends by itself needs none
        gain_ = values_[invert] != 0.0 ? -1.0 : 1.0;
        measured_ = values_[normalise] != 0.0 ? (used_ + block_ - 1) / block_ : 0;
        steps_ = (measured_ + length_ / block_) * sides_;
        step_ = 0; energy_ = 0.0;
        changed_ = false; writing_ = true;
        player_.reserve().wide = sides_ == 2;
    }

    // A thirty-second of the work. True when the response is complete.
    bool write() noexcept
    {
        for (int k = (steps_ + kPortions - 1) / kPortions; k > 0 && step_ < steps_; --k, ++step_)
        {
            const int toMeasure = measured_ * sides_;
            if (step_ < toMeasure) measure (step_ / measured_, step_ % measured_);
            else
            {
                if (step_ == toMeasure && measured_ > 0) gain_ /= std::max (std::sqrt (energy_ / (Builder::kCentres * sides_)), kLeastLevel);
                const int partitions = length_ / block_, side = (step_ - toMeasure) / partitions, partition = (step_ - toMeasure) % partitions;
                cut (side, partition, gain_);
                writer_.write (player_.reserve(), side, partition, piece_.data());
            }
        }
        writing_ = step_ < steps_;
        return ! writing_;
    }

    // One partition of the response as it is played, into piece_.
    void cut (int side, int partition, double gain) noexcept
    {
        const float* x = response_->channels[side].data() + from_;
        const int first = partition * block_, hold = used_ - fade_;
        for (int i = 0; i < block_; ++i)
        {
            const int n = first + i;
            const double g = n < hold ? gain : (n < used_ ? gain * (0.5 + 0.5 * std::cos (dsp::kPi * (n - hold) / fade_)) : 0.0);
            piece_[(size_t) i] = n < used_ ? (float) (g * x[n]) : 0.0f;
        }
    }

    // The sum over all samples at the centres of the bands, one partition of it.
    void measure (int side, int partition) noexcept
    {
        constexpr int bands = Builder::kCentres;
        if (partition == 0) for (int k = 0; k < bands; ++k) { turnRe_[k] = 1.0; turnIm_[k] = sumRe_[k] = sumIm_[k] = 0.0; }
        cut (side, partition, 1.0);
        for (const float x : piece_)
            for (int k = 0; k < bands; ++k)
            {
                const double re = turnRe_[k], im = turnIm_[k];
                sumRe_[k] += x * re; sumIm_[k] += x * im;
                turnRe_[k] = re * spinRe_[k] - im * spinIm_[k]; turnIm_[k] = re * spinIm_[k] + im * spinRe_[k];
            }
        if (partition == measured_ - 1) for (int k = 0; k < bands; ++k) energy_ += sumRe_[k] * sumRe_[k] + sumIm_[k] * sumIm_[k];
    }

    // control thread
    file::Recording recording_;                 // cut to what can be heard, at its own rate
    std::string name_;
    double seconds_ = 0.0;                      // of the whole file

    file::Swap<Response> swap_;

    struct Range { double min = 0.0, max = 0.0; bool stepped = false; };
    std::array<Range, numParams> ranges_;
    std::array<double, numParams> values_ {};

    // audio thread
    std::unique_ptr<Response> response_;
    Player player_;
    KernelWriter writer_;
    Output output_;
    double fs_ = 0.0;
    int block_ = 64, length_ = 0;
    std::vector<float> wet_[2], piece_;
    bool changed_ = true;                       // a setting of the response, or the file
    bool writing_ = false, waiting_ = false;    // a response is being made; one waits for the end of a fade
    bool started_ = false;
    int sides_ = 1, from_ = 0, used_ = 0, fade_ = 0, measured_ = 0, steps_ = 0, step_ = 0; // of the response being made
    double gain_ = 1.0, energy_ = 0.0;
    double spinRe_[Builder::kCentres] {}, spinIm_[Builder::kCentres] {}, turnRe_[Builder::kCentres] {}, turnIm_[Builder::kCentres] {};
    double sumRe_[Builder::kCentres] {}, sumIm_[Builder::kCentres] {};
};
} // namespace

void addFilePlayer (Registry& r)
{
    EffectInfo i;
    i.id = "cab.file-loader"; i.name = "Response File Player"; i.reference = "User impulse response slots of Darkglass Anagram, BOSS GT-1000 and GX-100";
    i.category = "Cabinet";
    i.method = Method::utility;
    i.note = "Convolves the signal with a WAV file of your own, mono or stereo, up to 170 ms, without added delay. Nothing is modelled, no file is supplied and there is no access to online libraries. "
             "Without a file the signal passes unchanged. Normalise gives every file the loudness of the calculated cabinets.";
    i.params = FilePlayer::controls();
    if (! r.add ({ i, [params = i.params] { return std::make_unique<FilePlayer> (params); } }))
        std::fprintf (stderr, "cab: %s is registered twice\n", i.id.c_str());
}
} // namespace mr::cab
