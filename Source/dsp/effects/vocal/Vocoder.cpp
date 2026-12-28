// Talking Bands: the loudness of up to forty bands of the voice opens the same bands
// of another sound, a built-in chord or whatever arrives on the sidechain.
#include "VoiceBlocks.h"
#include "VoiceEngine.h"

namespace mr::vocal
{
namespace
{
constexpr int kMaxBands = 40, kLayouts[] { 16, 20, 24, 32, 40 };
constexpr double kLowestBand = 100.0, kHighestBand = 9000.0;
// Neighbours overlap and add up there. With this speech is as loud as it went in, within
// half a decibel for 16 to 40 bands.
constexpr double kOverlap = 0.71;
using Bands = std::array<float, kMaxBands>;

// Two equal state-variable band-passes in series for every band, 1 at the centre.
// One array per quantity, so that the compiler can work on eight bands at once.
class BandBank
{
public:
    void reset() noexcept { for (auto* a : { &s1_, &s2_, &t1_, &t2_ }) a->fill (0.0f); }
    void set (double fs, int bands, double semitones) noexcept
    {
        const double step = std::log2 (kHighestBand / kLowestBand) / (bands - 1);
        k_ = (float) (2.0 * std::sinh (0.5 * std::log (2.0) * step));
        for (int b = 0; b < kMaxBands; ++b)
        {
            const double f = kLowestBand * std::exp2 (std::min (b, bands - 1) * step + semitones / 12.0);
            const double g = std::tan (kPi * std::min (f / fs, 0.47));
            g_[(size_t) b] = (float) g;
            d_[(size_t) b] = (float) (1.0 / (1.0 + g * (g + k_)));
            // White noise of rms 1 leaves this band with the power pi / 4 * width / (fs / 2).
            whiten_[(size_t) b] = (float) std::sqrt (0.5 * fs / (0.25 * kPi * k_ * std::min (f, 0.47 * fs)));
        }
    }
    const Bands& whitening() const noexcept { return whiten_; }
    void process (float x, int bands, Bands& result) noexcept
    {
        const float k = k_;
        const float* __restrict g = g_.data();
        const float* __restrict d = d_.data();
        float* __restrict s1 = s1_.data(); float* __restrict s2 = s2_.data();
        float* __restrict t1 = t1_.data(); float* __restrict t2 = t2_.data();
        float* __restrict out = result.data();
        for (int i = 0; i < bands; ++i)
        {
            const float h1 = (x - (g[i] + k) * s1[i] - s2[i]) * d[i], b1 = g[i] * h1 + s1[i], l1 = g[i] * b1 + s2[i];
            s1[i] = g[i] * h1 + b1; s2[i] = g[i] * b1 + l1;
            const float y = k * b1;
            const float h2 = (y - (g[i] + k) * t1[i] - t2[i]) * d[i], b2 = g[i] * h2 + t1[i], l2 = g[i] * b2 + t2[i];
            t1[i] = g[i] * h2 + b2; t2[i] = g[i] * b2 + l2;
            out[i] = k * b2;
        }
    }
    void settle() noexcept { for (auto* a : { &s1_, &s2_, &t1_, &t2_ }) for (float& v : *a) if (std::abs (v) < 1.0e-20f) v = 0.0f; }

private:
    Bands g_ {}, d_ {}, whiten_ {}, s1_ {}, s2_ {}, t1_ {}, t2_ {};
    float k_ = 0.2f;
};

struct Chord { const char* name; int notes; std::array<int, 4> step; };
constexpr Chord kChords[] {
    { "Unison",     1, { 0 } },            { "Octaves",   2, { 0, 12 } },         { "Fifths",     3, { 0, 7, 12 } },
    { "Major",      4, { 0, 7, 12, 16 } }, { "Minor",     4, { 0, 7, 12, 15 } },  { "Sus2",       4, { 0, 7, 12, 14 } },
    { "Sus4",       4, { 0, 7, 12, 17 } }, { "Major7",    4, { 0, 7, 11, 16 } },  { "Minor7",     4, { 0, 7, 10, 15 } },
    { "Dominant7",  4, { 0, 7, 10, 16 } }, { "Diminished", 4, { 0, 6, 12, 15 } },
};

// One band-limited oscillator per note.
class ChordOscillator
{
public:
    void reset() noexcept { for (size_t i = 0; i < 4; ++i) phase_[i] = std::fmod (0.37 * (double) i, 1.0); }
    void set (double fs, const Chord& c, double root, bool pulse) noexcept
    {
        notes_ = c.notes; pulse_ = pulse;
        for (int i = 0; i < notes_; ++i) step_[(size_t) i] = 440.0 * std::exp2 ((root + c.step[(size_t) i] - 69.0) / 12.0) / fs;
        gain_ = 1.0 / std::sqrt ((double) notes_);
    }
    double next() noexcept
    {
        double y = 0.0;
        for (size_t i = 0; i < (size_t) notes_; ++i)
        {
            double& p = phase_[i];
            const double d = step_[i];
            p += d; if (p >= 1.0) p -= 1.0;
            const double a = saw (p, d);
            if (! pulse_) { y += a; continue; }
            double q = p + 0.75; if (q >= 1.0) q -= 1.0;
            y += a - saw (q, d);            // high for a quarter of the period, no offset
        }
        return gain_ * y;
    }

private:
    // A ramp whose jump is rounded over the two samples around it.
    static double saw (double p, double d) noexcept
    {
        double v = 2.0 * p - 1.0;
        if (p < d)            { const double t = p / d;         v -= t + t - t * t - 1.0; }
        else if (p > 1.0 - d) { const double t = (p - 1.0) / d; v -= t * t + t + t + 1.0; }
        return v;
    }
    std::array<double, 4> phase_ {}, step_ {};
    double gain_ = 1.0;
    int notes_ = 1;
    bool pulse_ = false;
};

class Vocoder final : public ParamBlock
{
public:
    enum Param { bands, carrier, root, chord, unvoiced, formant, release, attack, octave, shape, flatten, spread, level };
    using ParamBlock::ParamBlock;

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        hiss_.prepare (fs_);
        soft_ = onePole (3.0, fs_);
        mean_ = (float) onePole (30.0, fs_); quick_ = onePole (3.0, fs_);
        formant_.prepare (fs_ / kControlStep, 20.0);
        level_.prepare (fs_, 15.0); wide_.prepare (fs_, 15.0);
        source_.prepare (fs_, 10.0); chordFade_.prepare (fs_, 10.0);
        updateAll();
        reset();
    }
    void reset() noexcept override
    {
        hiss_.reset(); twin_.reset(); formant_.snap(); level_.snap(); wide_.snap(); source_.snap();
        for (auto& o : chords_) o.reset();
        chordFade_.set (0); chordFade_.snap(); playing_ = 0; setChord (0); stale_ = false;
        noise_ = dsp::Noise (0x7A1Cu);
        h_ = carrierNow_ = door_ = 0.0; age_ = 1; gone_ = 0; clock_ = 0; first_ = true;
        layout();
        mute_.snap (1.0); closing_ = false;
        shown_[0].show (0.0); shown_[1].show (0.0);
    }
    double tailSeconds() const noexcept override { return 0.014 * value (release) + 0.1; }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { hiss_.part(); });
        const bool external = choice (carrier) == 2 || (choice (carrier) == 0 && b.sidechain != nullptr);
        source_.set (external ? 1 : 0);
        if (first_) { source_.snap(); first_ = false; }

        for (int i = 0; i < b.numSamples; ++i)
        {
            if (clock_ == 0) control();
            clock_ = (clock_ + 1) % kControlStep;

            const double x[2] { b.left[i], b.right[i] };
            h_ += soft_ * (0.01 * value (unvoiced) * hiss_.process (x, sides) - h_);

            source_.tick(); chordFade_.tick();
            double c = 0.0;
            if (source_[1] > 0.0 && b.sidechain != nullptr) c += source_[1] * sane (b.sidechain[i]);
            if (source_[0] > 0.0) for (int k = 0; k < 2; ++k) if (chordFade_[k] > 0.0) c += source_[0] * chordFade_[k] * chords_[(size_t) k].next();
            carrierNow_ += quick_ * (c * c - carrierNow_);

            // After silence all bands of a carrier begin in step, which would be a click of its
            // own: it fades in for 5 ms, and the means of the bands start afresh. When it has
            // been gone for 0.3 s the consonants go as well.
            gone_ = carrierNow_ > 2.5e-7 ? 0 : std::min (gone_ + 1, 1 << 24); // -66 dBFS
            if (gone_ == 0 && door_ == 0.0) age_ = 0;
            if (gone_ == 0) door_ = std::min (1.0, door_ + 200.0 / fs_);
            else if (gone_ > 0.3 * fs_) door_ = std::max (0.0, door_ - 20.0 / fs_);
            age_ = std::min (age_ + 1, 1 << 24);

            voice_.process ((float) (sides == 1 ? x[0] : 0.5 * (x[0] + x[1])), count_, v_);
            carrierBank_.process ((float) c, count_, c_);
            v_[0] = (float) lowest (sides == 1 ? x[0] : 0.5 * (x[0] + x[1]));
            open();
            // Consonants are carried by noise. It has filters of its own, so that the carrier
            // is as even as before when the vowel comes back.
            const double w = std::sqrt (3.0) * noise_.next();
            if (h_ > 1.0e-4) { noiseBank_.process ((float) w, count_, n_); hiss(); }
            // Where two neighbours meet their phases are half a turn apart. Every second band
            // is turned over, so that they add up there instead of leaving a gap.
            float odd = 0.0f, even = 0.0f;
            for (int k = 0; k + 1 < count_; k += 2) { odd += y_[(size_t) k]; even -= y_[(size_t) k + 1]; }

            const double m = mute_.next(), g = kOverlap * door_ * level_.next() * m * m * (3.0 - 2.0 * m), apart = wide_.next();
            const double near = apart > 0.0 ? 1.4142135623730951 * equalPower (-apart) : 1.0, far = apart > 0.0 ? 1.4142135623730951 * equalPower (apart) : 1.0;
            b.left[i]  = (float) audible (g * (near * odd + far * even));
            b.right[i] = (float) audible (g * (far * odd + near * even));
        }
        shown_[0].show (h_); shown_[1].show (external && b.sidechain != nullptr ? 1.0 : 0.0);
    }

    int numReadouts() const noexcept override               { return 2; }
    const char* readoutName (int i) const noexcept override { return i <= 0 ? "Unvoiced, 0 to 1" : "Sidechain in use, 0 or 1"; }
    float readout (int i) const noexcept override           { return shown_[i <= 0 ? 0 : 1].read(); }

private:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case root: case chord: case octave: case shape: stale_ = true; break;
            case formant: formant_.set (value (formant)); break;
            case attack:  attack_ = (float) onePole (value (attack), fs_); break;
            case release: release_ = (float) onePole (value (release), fs_); break;
            case spread:  wide_.set (0.01 * value (spread)); break;
            case level:   level_.set (gainOf (value (level))); break;
            default: break;
        }
    }
    void setChord (int which) noexcept
    {
        chords_[(size_t) which].set (fs_, kChords[choice (chord)], 36.0 + choice (root) + 12.0 * (choice (octave) - 1), choice (shape) == 1);
    }
    void layout() noexcept
    {
        count_ = kLayouts[choice (bands)];
        voice_.set (fs_, count_, 0.0); carrierBank_.set (fs_, count_, formant_.value()); noiseBank_.set (fs_, count_, formant_.value());
        voice_.reset(); carrierBank_.reset(); noiseBank_.reset();
        loud_.fill (0.0f); strong_.fill (0.0f); recent_.fill (0.0f);
        door_ = 0.0;                        // the new filters know no carrier yet: it comes in as after a silence
        const double edge = kLowestBand * std::exp2 (0.5 * std::log2 (kHighestBand / kLowestBand) / (count_ - 1));
        low_[0].highpass (fs_, 35.0, kButterworth);
        for (size_t i = 0; i < 2; ++i) low_[i + 1].lowpass (fs_, edge, kButterworth4[i]);
        for (auto& f : low_) f.reset();
        balance_.fill (1.0f); towards_.fill (0.0f);
    }

    // The lowest band of the voice reaches down to 35 Hz: the first harmonic of a deep
    // voice, a bass or a low string lies below 100 Hz and has to open something.
    double lowest (double x) noexcept
    {
        for (auto& f : low_) x = f.process (x);
        return x;
    }

    // One sample of every band: follows the voice, evens out the carrier, multiplies.
    void open() noexcept
    {
        const float up = attack_, down = release_, quick = (float) quick_, mean = std::max (mean_, 1.0f / (float) age_);
        const float* __restrict v = v_.data(); const float* __restrict c = c_.data(); const float* __restrict towards = towards_.data();
        float* __restrict loud = loud_.data();     float* __restrict strong = strong_.data();
        float* __restrict recent = recent_.data(); float* __restrict balance = balance_.data();
        float* __restrict y = y_.data();
        const int n = count_;
        for (int i = 0; i < n; ++i)
        {
            const float e = v[i] * v[i], away = e - loud[i];
            loud[i] += (away > 0.0f ? up : down) * away;
        }
        for (int i = 0; i < n; ++i)
        {
            // When a string is struck again its mean is late, and dividing by it would shout. So
            // the mean counts for no less than half of the last 3 ms and a small part of this sample.
            const float p = c[i] * c[i];
            strong[i] += mean * (p - strong[i]);
            recent[i] += quick * (p - recent[i]);
            balance[i] += (1.0f / kControlStep) * towards[i];
            const float a = 0.5f * recent[i], b = 0.03f * p, ab = a > b ? a : b;
            y[i] = c[i] * balance[i] * std::sqrt (loud[i] / ((strong[i] > ab ? strong[i] : ab) + 1.0e-7f));
        }
    }

    // Fades from the carrier to noise of the same strength in every band.
    void hiss() noexcept
    {
        const float much = (float) std::sqrt (h_), rest = (float) std::sqrt (1.0 - h_);
        const float* __restrict noise = n_.data(); const float* __restrict whiten = noiseBank_.whitening().data(); const float* __restrict loud = loud_.data();
        float* __restrict y = y_.data();
        const int n = count_;
        for (int i = 0; i < n; ++i) y[i] = rest * y[i] + much * noise[i] * whiten[i] * std::sqrt (loud[i]);
    }

    // Every 16 samples: what changes slowly.
    void control() noexcept
    {
        // Another number of bands means other filters, and those start from silence: the
        // sound goes out for 5 ms and comes back. To the new filters a voice in the middle
        // of a word is a jolt that sounds in every band, so its first 3 ms do not count.
        const int fade = std::max (1, (int) (0.005 * fs_));
        if (! closing_ && count_ != kLayouts[choice (bands)]) { closing_ = true; settling_ = 0; mute_.to (0.0, fade); }
        else if (closing_ && ! mute_.moving())
        {
            if (settling_ == 0) { layout(); settling_ = 1 + (int) (0.003 * fs_ / kControlStep); }
            else if (--settling_ == 0) { loud_.fill (0.0f); closing_ = false; mute_.to (1.0, fade); }
        }

        if (formant_.moving()) { formant_.next(); carrierBank_.set (fs_, count_, formant_.value()); noiseBank_.set (fs_, count_, formant_.value()); }
        if (stale_ && ! chordFade_.moving())
        {
            // The new chord keeps the phases, so that a note both have in common goes on.
            const int other = 1 - playing_;
            chords_[(size_t) other] = chords_[(size_t) playing_];
            playing_ = other; stale_ = false;
            setChord (other); chordFade_.set (other);
        }

        // Flatten: at 100 % every band of the carrier has the same strength, at 0 only
        // the mean of all bands is brought to it.
        double all = 0.0;
        for (int k = 0; k < count_; ++k) all += strong_[(size_t) k];
        const double power = 0.5 * (1.0 - 0.01 * value (flatten));
        for (int k = 0; k < count_; ++k)
        {
            const size_t j = (size_t) k;
            const double wanted = power > 0.0 ? std::pow ((strong_[j] + 1.0e-7) / (all / count_ + 1.0e-7), power) : 1.0;
            towards_[j] = (float) wanted - balance_[j];
            if (loud_[j] < 1.0e-20f) loud_[j] = 0.0f;
            if (strong_[j] < 1.0e-20f) strong_[j] = 0.0f;
            if (recent_[j] < 1.0e-20f) recent_[j] = 0.0f;
        }
        voice_.settle(); carrierBank_.settle();
        if (carrierNow_ < 1.0e-20) carrierNow_ = 0.0;
    }

    double fs_ = 48000.0, soft_ = 1.0, quick_ = 1.0, h_ = 0.0;
    double carrierNow_ = 0.0, door_ = 0.0;  // power of the carrier in 3 ms, and whether it is let in
    int age_ = 1, gone_ = 0;                // samples since it set in, since it stopped
    float attack_ = 1.0f, release_ = 1.0f, mean_ = 1.0f;
    int count_ = 24, clock_ = 0, playing_ = 0, settling_ = 0;
    bool first_ = true, stale_ = false, closing_ = false;
    HissDetector hiss_;
    Twin twin_;
    BandBank voice_, carrierBank_, noiseBank_;
    std::array<dsp::Biquad, 3> low_;
    Bands v_ {}, c_ {}, n_ {}, y_ {}, loud_ {}, strong_ {}, recent_ {}, balance_ {}, towards_ {}; // band signals, powers, Flatten
    std::array<ChordOscillator, 2> chords_;
    Fade<2> chordFade_, source_;            // source 0: chord, 1: sidechain
    dsp::Noise noise_;
    Ease formant_, level_, wide_;
    Ramp mute_;
    std::array<Readout, 2> shown_;
};
} // namespace

void addVocoder (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.vocoder";
    i.name = "Talking Bands";
    i.method = Method::utility;
    i.note = "Carrier Auto takes the sidechain when something is routed to it, otherwise the built-in chord. The lowest bands need about 10 ms to speak.";
    std::vector<std::string> names;
    for (const auto& c : kChords) names.push_back (c.name);
    i.params = {
        choiceParam ("bands", "Bands", { "16", "20", "24", "32", "40" }, 2),
        choiceParam ("carrier", "Carrier", { "Auto", "Chord", "Sidechain" }, 0),
        keyParam ("root", "Root", 9),
        choiceParam ("chord", "Chord", names, 4),
        dial ("unvoiced", "Unvoiced", Unit::percent, 0.0f, 100.0f, 70.0f),
        dial ("formant", "Formant", Unit::semitones, -12.0f, 12.0f, 0.0f),
        dial ("release", "Release", Unit::milliseconds, 5.0f, 500.0f, 25.0f, 0.5f),
        dial ("attack", "Attack", Unit::milliseconds, 1.0f, 50.0f, 3.0f, 0.5f),
        choiceParam ("octave", "Octave", { "-1", "0", "+1", "+2" }, 1),
        choiceParam ("shape", "Shape", { "Saw", "Pulse" }, 0),
        dial ("flatten", "Flatten", Unit::percent, 0.0f, 100.0f, 100.0f),
        dial ("spread", "Spread", Unit::percent, 0.0f, 100.0f, 0.0f),
        dial ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
    };
    addBlock<Vocoder> (r, i);
}
} // namespace mr::vocal
