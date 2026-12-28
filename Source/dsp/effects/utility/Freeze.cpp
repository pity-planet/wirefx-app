// Holds the sound of one short moment for as long as a switch is down.
//
// Capture     At the press the last N samples are analysed, and the N samples that ended
//             N/8 earlier. The step of the phase between the two spectra gives the true
//             frequency of every partial. Right after an attack, when most of the window
//             would lie in front of the note, a shorter one is taken.
// Resynthesis Frames of N samples, one every N/4. In each of them a partial, which is
//             a peak of the spectrum with the bins around it, has moved on by its own
//             frequency; the bins in between, noise, get a new random phase.
// Load        A press needs two spectra and four frames. They are made one after another in
//             steps of 0.67 ms, so that no audio block has to carry all of them. The held
//             sound begins 3.3 ms after the press, in step with the input.
//
// Left and right are turned by the same angle in every bin, which keeps the picture
// of a stereo signal and keeps a mono signal mono.
#include "Fft.h"
#include "UtilityDsp.h"

namespace mr::utility
{
namespace
{
constexpr int kSizes = 3;                   // choices of Window
constexpr int kReach = 4;                   // bins on each side that belong to a partial
constexpr int kOverlap = 4;                 // frames that sound at the same time
constexpr double kWindowSum = 1.5;          // four overlapping squared Hann windows

struct Plan                                 // everything that depends on N
{
    int n = 0;
    Fft fft;
    std::vector<float> window, cosine, sine; // Hann, and one turn in N steps

    void prepare (int size)
    {
        n = size;
        fft.prepare (size);
        window.resize ((size_t) size); cosine.resize ((size_t) size); sine.resize ((size_t) size);
        for (size_t i = 0; i < window.size(); ++i)
        {
            const double a = 2.0 * kPi * (double) i / size;
            cosine[i] = (float) std::cos (a); sine[i] = (float) std::sin (a);
            window[i] = (float) (0.5 - 0.5 * std::cos (a));
        }
    }
};

struct Spectrum { std::vector<float> re, im; }; // left in the real part, right in the imaginary part of the signal

// One held sound.
class Voice
{
public:
    void prepare (int longest)
    {
        for (auto* v : { &lRe_, &lIm_, &rRe_, &rIm_, &power_ }) v->assign ((size_t) longest / 2 + 1, 0.0f);
        for (auto* v : { &sumL_, &sumR_ }) v->assign ((size_t) longest, 0.0f);
        partials_.clear();
        partials_.reserve ((size_t) longest / 4);
        silence();
    }
    void silence() noexcept { active_ = held_ = false; at_ = 0.0; }

    bool active() const noexcept { return active_; }
    bool held() const noexcept   { return held_; }
    double level() const noexcept { return active_ ? at_ : 0.0; }
    void release() noexcept      { held_ = false; }
    void hurry() noexcept        { hurried_ = true; }   // an old sound that makes room for a new one

    // `now` ended `age` samples ago, `before` an eighth of a window earlier. The first frame is
    // due one `slot` from now, and the sound starts with the last of the first four.
    void capture (const Plan& plan, const Spectrum& now, const Spectrum& before, int age, int slot, uint32_t seed) noexcept
    {
        plan_ = &plan; slot_ = slot; lag_ = age + kOverlap * slot; random_ = seed | 1u;
        analyse (now, before);
        active_ = held_ = true; hurried_ = false; at_ = 0.0;
        read_ = 0; played_ = 0;
        toStart_ = kOverlap; toFrame_ = slot;
    }

    bool frameDue() const noexcept  { return toFrame_ == 0; }
    int untilFrame() const noexcept { return toFrame_; }

    void nextFrame (Spectrum& work) noexcept
    {
        // Three frames that would have started before the sound are part of it from its
        // first sample.
        if (toStart_ > 0) --toStart_;
        addFrame (toStart_ > 0 ? (int64_t) -toStart_ * (plan_->n / kOverlap) : played_, work);
        toFrame_ = toStart_ > 0 ? slot_ : plan_->n / kOverlap;
    }

    // Adds `count` samples, never past the next frame. `up` and `down` are the steps of the fades.
    void render (double* l, double* r, int count, double up, double down, double quick) noexcept
    {
        toFrame_ -= count;
        if (toStart_ > 0) { if (! held_) silence(); return; } // let go before it began
        const size_t mask = (size_t) plan_->n - 1;
        for (int i = 0; i < count; ++i)
        {
            if (held_) { if (at_ < 1.0) { at_ = std::min (1.0, at_ + up); gain_ = std::sin (0.5 * kPi * at_); } }
            else
            {
                at_ -= hurried_ ? std::max (down, quick) : down;
                if (at_ <= 0.0) { silence(); return; }
                gain_ = std::sin (0.5 * kPi * at_);
            }
            l[i] += gain_ * sumL_[read_];
            r[i] += gain_ * sumR_[read_];
            read_ = (read_ + 1) & mask;
        }
        played_ += count;
    }

private:
    struct Partial { int from, to; double step; }; // bins, and radians per sample

    void analyse (const Spectrum& now, const Spectrum& before) noexcept
    {
        const int n = plan_->n, half = n / 2, hop = n / 8;
        float top = 0.0f;
        for (int k = 0; k <= half; ++k)
        {
            const auto i = (size_t) k;
            split (now, k, lRe_[i], lIm_[i], rRe_[i], rIm_[i]);
            power_[i] = lRe_[i] * lRe_[i] + lIm_[i] * lIm_[i] + rRe_[i] * rRe_[i] + rIm_[i] * rIm_[i];
            top = std::max (top, power_[i]);
        }
        const float floor = top * 1.0e-6f; // -60 dB
        const auto isPeak = [&] (int k)
        {
            const float* p = power_.data() + k;
            return p[0] > floor && p[0] > p[-1] && p[0] >= p[1] && p[0] > p[-2] && p[0] >= p[2];
        };
        const auto next = [&] (int k) { while (k <= half - 3 && ! isPeak (k)) ++k; return k <= half - 3 ? k : -1; };

        partials_.clear();
        int border = 1; // the first bin that is still free
        for (int k = next (2); k >= 0;)
        {
            const int after = next (k + 1);
            int end = half - 1;
            if (after >= 0) // neighbours meet in the lowest bin between them
            {
                end = k;
                for (int j = k + 1; j < after; ++j) if (power_[(size_t) j] < power_[(size_t) end]) end = j;
            }
            const int to = std::min (end, k + kReach);
            partials_.push_back ({ std::max (border, k - kReach), to, stepOf (k, before, hop) });
            border = std::max (end, to) + 1;
            k = after;
        }
    }

    // How fast the phase of a peak runs, weighted over both sides.
    double stepOf (int k, const Spectrum& before, int hop) const noexcept
    {
        const auto i = (size_t) k;
        float lr, li, rr, ri;
        split (before, k, lr, li, rr, ri);
        const double re = (double) lRe_[i] * lr + (double) lIm_[i] * li + (double) rRe_[i] * rr + (double) rIm_[i] * ri;
        const double im = (double) lIm_[i] * lr - (double) lRe_[i] * li + (double) rIm_[i] * rr - (double) rRe_[i] * ri;
        const double centre = 2.0 * kPi * k / plan_->n;
        return centre + std::remainder (std::atan2 (im, re) - centre * hop, 2.0 * kPi) / hop;
    }

    void split (const Spectrum& s, int k, float& lr, float& li, float& rr, float& ri) const noexcept
    {
        const auto a = (size_t) k, b = (size_t) ((plan_->n - k) & (plan_->n - 1));
        lr = 0.5f * (s.re[a] + s.re[b]); li = 0.5f * (s.im[a] - s.im[b]);
        rr = 0.5f * (s.im[a] + s.im[b]); ri = 0.5f * (s.re[b] - s.re[a]);
    }

    // `start` counts from the first sample of the sound. Everything before that is only
    // computed, not kept.
    void addFrame (int64_t start, Spectrum& work) noexcept
    {
        const Plan& p = *plan_;
        const int n = p.n, half = n / 2;
        float* const re = work.re.data(); float* const im = work.im.data();
        re[0] = im[0] = re[half] = im[half] = 0.0f;

        const auto put = [&] (int k, float c, float s)
        {
            const auto i = (size_t) k;
            const float lr = lRe_[i] * c - lIm_[i] * s, li = lRe_[i] * s + lIm_[i] * c;
            const float rr = rRe_[i] * c - rIm_[i] * s, ri = rRe_[i] * s + rIm_[i] * c;
            re[k] = lr - ri;     im[k] = li + rr;
            re[n - k] = lr + ri; im[n - k] = rr - li;
        };
        const auto noise = [&] (int from, int to)
        {
            for (int k = from; k < to; ++k)
            {
                random_ ^= random_ << 13; random_ ^= random_ >> 17; random_ ^= random_ << 5;
                const size_t turn = random_ >> 8 & (uint32_t) (n - 1);
                // Four frames of the same partial add up in step, frames of noise only in
                // power. The spread over the frame costs as much again: 6 dB together.
                put (k, 2.0f * p.cosine[turn], 2.0f * p.sine[turn]);
            }
        };
        int k = 1;
        const double shift = (double) (start + n + lag_); // since the start of the analysed window
        for (const auto& partial : partials_)
        {
            noise (k, partial.from);
            const double a = std::fmod (partial.step * shift, 2.0 * kPi);
            const auto c = (float) std::cos (a), s = (float) std::sin (a);
            for (k = partial.from; k <= partial.to; ++k) put (k, c, s);
        }
        noise (k, half);

        p.fft.forward (im, re); // exchanged arrays: the inverse

        const float scale = (float) (1.0 / (kWindowSum * n));
        const int skip = start < 0 ? (int) -start : 0, tail = n - n / kOverlap;
        const size_t mask = (size_t) n - 1, at = start < 0 ? 0 : read_;
        for (int i = skip; i < n; ++i)
        {
            const float w = scale * p.window[(size_t) i];
            const size_t to = (at + (size_t) (i - skip)) & mask;
            // The last quarter is ground no earlier frame has touched.
            if (i >= tail) { sumL_[to] = w * re[i]; sumR_[to] = w * im[i]; }
            else           { sumL_[to] += w * re[i]; sumR_[to] += w * im[i]; }
        }
    }

    const Plan* plan_ = nullptr;
    std::vector<float> lRe_, lIm_, rRe_, rIm_, power_;
    std::vector<float> sumL_, sumR_;        // overlapping frames, a ring of N samples
    std::vector<Partial> partials_;
    size_t read_ = 0;
    int64_t played_ = 0;
    int toFrame_ = 0, slot_ = 1;
    int lag_ = 0;                           // from the end of the analysed window to the first sample
    int toStart_ = 0;                       // frames still to come before the sound begins
    uint32_t random_ = 1;
    bool active_ = false, held_ = false, hurried_ = false;
    double at_ = 0.0, gain_ = 0.0;          // position in the fade, and what it amounts to
};

class HeldFrame : public ParamBlock
{
public:
    enum Param { freeze, level, fadeIn, fadeOut, dry, window, tone };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const int shortest = fs >= 88000.0 ? 4096 : 2048, longest = shortest << (kSizes - 1);
        for (int i = 0; i < kSizes; ++i) plans_[(size_t) i].prepare (shortest << i);
        for (auto* s : { &spectra_[0], &spectra_[1], &work_ }) { s->re.assign ((size_t) longest, 0.0f); s->im.assign ((size_t) longest, 0.0f); }
        for (auto& side : ring_) side.assign ((size_t) longest * 2, 0.0f);
        for (auto& v : voices_) v.prepare (longest);
        slot_ = (int) std::lround (fs / 1500.0);
        pause_ = (int) std::lround (0.050 * fs);
        wet_.prepare (fs, 10.0); dry_.prepare (fs, 10.0);
        tone_.prepare (fs);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        for (auto& side : ring_) std::fill (side.begin(), side.end(), 0.0f);
        for (auto& v : voices_) v.silence();
        wet_.snap(); dry_.snap(); tone_.snap();
        write_ = 0; soundFor_ = 0; quietFor_ = pause_;
        taken_ = nullptr;
        seed_ = 0x51ED270Bu;
        pressed_ = false;
        // Down already when the sound starts: nobody pressed at a certain moment, so
        // the first sound that fills the window is held.
        waiting_ = isOn (freeze);
    }

    void process (Block& b) noexcept override
    {
        if (pressed_) { pressed_ = false; take(); }
        for (int done = 0; done < b.numSamples;)
        {
            // Up to the next piece of work, or the end of the scratch buffer.
            int n = std::min (b.numSamples - done, kChunk);
            if (taken_ != nullptr && toSecond_ == 0) hold();
            if (taken_ != nullptr) n = std::min (n, toSecond_);
            for (auto& v : voices_) if (v.active())
            {
                if (v.frameDue()) v.nextFrame (work_);
                n = std::min (n, v.untilFrame());
            }

            float* const l = b.left + done; float* const r = b.right + done;
            const size_t mask = ring_[0].size() - 1;
            bool full = false;
            for (int i = 0; i < n; ++i)
            {
                ring_[0][write_] = l[i]; ring_[1][write_] = r[i];
                write_ = (write_ + 1) & mask;
                if (waiting_ && fills (l[i], r[i])) { full = true; n = i + 1; }
            }
            render (l, r, n);
            done += n;
            if (taken_ != nullptr) toSecond_ -= n;
            if (full) { waiting_ = false; take(); }
        }
    }

    double tailSeconds() const noexcept override
    {
        bool sounds = taken_ != nullptr;
        for (const auto& v : voices_) sounds = sounds || v.active();
        return sounds ? 1.0 / (down_ * fs_) : 0.0; // Fade Out, or the shortest there is
    }

    int numReadouts() const noexcept override              { return 1; }
    const char* readoutName (int) const noexcept override  { return "Held %"; }
    float readout (int) const noexcept override            { return shown_.load (std::memory_order_relaxed); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case freeze:
                pressed_ = isOn (freeze);
                waiting_ = false; taken_ = nullptr;
                if (! pressed_) for (auto& v : voices_) v.release();
                break;
            case level:   wet_.set (dsp::dbToGain (value (level))); break;
            case dry:     dry_.set (atMin (dry) ? 0.0 : dsp::dbToGain (value (dry))); break;
            case fadeIn:  up_ = step (value (fadeIn)); break;
            case fadeOut: down_ = step (value (fadeOut)); break;
            case window:  break;            // read at the next press; what sounds keeps its own length
            default:      tone_.set (value (tone), ! atMax (tone)); break;
        }
    }

private:
    static constexpr int kChunk = 64, kVoices = 4;

    double step (double ms) const noexcept { return 1000.0 / (std::max (ms, 2.0) * fs_); } // no fade at all would click

    // Counts the samples since a sound began, with pauses of up to 50 ms in it. True once it
    // is as long as both windows that a press looks at.
    bool fills (float l, float r) noexcept
    {
        quietFor_ = std::max (std::abs (l), std::abs (r)) > 1.0e-3f ? 0 : std::min (quietFor_ + 1, pause_);
        soundFor_ = quietFor_ < pause_ ? soundFor_ + 1 : 0;
        const int n = plans_[(size_t) choice (window)].n;
        return soundFor_ >= n + n / 8;
    }

    // Energy of `count` samples of the input that began `ago` samples in the past.
    double energy (int ago, int count) const noexcept
    {
        const size_t mask = ring_[0].size() - 1, from = write_ - (size_t) ago;
        double sum = 0.0;
        for (size_t i = 0; i < (size_t) count; ++i) for (const auto& side : ring_) { const double v = side[(from + i) & mask]; sum += v * v; }
        return sum;
    }

    // The chosen window, or a shorter one if most of it would lie in front of the note. The
    // sign of that is an oldest part, three eighths of it, 10 dB softer than the newest.
    // Below that share the longer window still tells low notes apart better.
    const Plan& fitting() const noexcept
    {
        auto k = (size_t) choice (window);
        for (; k > 0; --k)
        {
            const int n = plans_[k].n, part = 3 * n / 8;
            if (10.0 * energy (n, part) >= energy (part, part)) break;
        }
        return plans_[k];
    }

    // Spectrum of the N samples that ended `ago` samples in the past.
    void analyse (const Plan& p, Spectrum& s, int ago) const noexcept
    {
        const size_t mask = ring_[0].size() - 1, from = write_ - (size_t) (p.n + ago);
        for (int i = 0; i < p.n; ++i)
        {
            const float w = p.window[(size_t) i];
            s.re[(size_t) i] = w * ring_[0][(from + (size_t) i) & mask];
            s.im[(size_t) i] = w * ring_[1][(from + (size_t) i) & mask];
        }
        p.fft.forward (s.re.data(), s.im.data());
    }

    void take() noexcept
    {
        taken_ = &fitting();
        toSecond_ = slot_;
        analyse (*taken_, spectra_[0], 0);
    }

    // One step later: the second spectrum, and a voice for the sound.
    void hold() noexcept
    {
        analyse (*taken_, spectra_[1], slot_ + taken_->n / 8);
        // The sound before this one may finish its fade, anything older hurries up.
        const Voice* last = nullptr; Voice* free = nullptr;
        for (auto& v : voices_) if (v.active() && (last == nullptr || v.level() > last->level())) last = &v;
        for (auto& v : voices_)
        {
            v.release();
            if (v.active() && &v != last) v.hurry();
            if (free == nullptr || v.level() < free->level()) free = &v;
        }
        seed_ = seed_ * 1664525u + 1013904223u;
        free->capture (*taken_, spectra_[0], spectra_[1], slot_, slot_, seed_);
        taken_ = nullptr;
    }

    void render (float* l, float* r, int n) noexcept
    {
        std::array<double, kChunk> heldL {}, heldR {};
        double most = 0.0;
        for (auto& v : voices_) if (v.active())
        {
            v.render (heldL.data(), heldR.data(), n, up_, down_, 1000.0 / (30.0 * fs_));
            most = std::max (most, v.level());
        }
        shown_.store ((float) (100.0 * most), std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            const auto k = (size_t) i;
            const double d = dry_.next(), w = wet_.next();
            tone_.process (heldL[k], heldR[k]);
            l[i] = (float) (d * l[i] + w * heldL[k]);
            r[i] = (float) (d * r[i] + w * heldR[k]);
        }
    }

    double fs_ = 48000.0, up_ = 1.0, down_ = 1.0;
    std::array<Plan, kSizes> plans_;
    std::array<std::vector<float>, 2> ring_; // the input, twice the longest window
    std::array<Spectrum, 2> spectra_;        // at the press, and an eighth of a window before
    Spectrum work_;
    std::array<Voice, kVoices> voices_;
    size_t write_ = 0;
    const Plan* taken_ = nullptr;            // window of a press whose second spectrum is still to be made
    int slot_ = 32, toSecond_ = 0;           // samples from one piece of work to the next, and left until that spectrum
    int soundFor_ = 0, quietFor_ = 0, pause_ = 2400;
    uint32_t seed_ = 1;
    bool pressed_ = false, waiting_ = false;
    Glide wet_, dry_;
    Cut tone_ { Cut::Kind::high };
    std::atomic<float> shown_ { 0.0f };
};
} // namespace

void addHeldFrame (Registry& r)
{
    EffectInfo i;
    i.id = "utility.freeze";
    i.name = "Held Frame";
    i.reference = "BOSS ME-90 pedal effect FREEZE";
    i.method = Method::behavioural;
    i.note = "The original's method is not published. The held sound is resynthesised from one short frame of the signal, "
             "with the frequency of every partial taken from its phase. Use Long for bass and low chords; "
             "right after an attack a shorter window is taken than the chosen one.";
    i.params = {
        dial ("freeze", "Freeze", Unit::onOff, 0.0f, 1.0f, 0.0f),
        dial ("level", "Level", Unit::decibel, -40.0f, 6.0f, 0.0f),
        dial ("fadeIn", "Fade In", Unit::milliseconds, 0.0f, 3000.0f, 10.0f, 0.35f, true),
        dial ("fadeOut", "Fade Out", Unit::milliseconds, 0.0f, 10000.0f, 300.0f, 0.35f, true),
        dial ("dry", "Dry", Unit::decibel, -60.0f, 0.0f, 0.0f),
        choiceParam ("window", "Window", { "Short", "Medium", "Long" }, 1),
        dial ("tone", "Tone", Unit::hertz, 500.0f, 20000.0f, 20000.0f, 0.3f),
    };
    addBlock<HeldFrame> (r, i);
}
} // namespace mr::utility
