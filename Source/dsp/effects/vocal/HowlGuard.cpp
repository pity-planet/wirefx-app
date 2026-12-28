// Finds a loudspeaker that starts to howl into the microphone and puts a narrow
// notch there. Sound without a howl passes untouched.
//
// A howl is one lonely sine that grows or stands still. A voice or a string is a
// family of partials, and none of them stands as still.
#include "VocalDsp.h"

#include "../utility/Fft.h"

#include <bit>

namespace mr::vocal
{
namespace
{
constexpr int kNotches = 12, kCandidates = 12, kHistory = 48;
constexpr double kOverlap = 8.0;            // transforms per window

inline float fastLog2 (float x) noexcept    // x > 0, error below 1e-6
{
    const uint32_t bits = std::bit_cast<uint32_t> (x), shift = (bits - 0x3F3504F3u) & 0xFF800000u; // mantissa in 0.707..1.414
    const float m = std::bit_cast<float> (bits - shift), t = (m - 1.0f) / (m + 1.0f), u = t * t;
    return (float) ((int32_t) shift >> 23) + t * (2.88539008f + u * (0.961796694f + u * (0.577078016f + u * 0.412198583f)));
}
inline float powerToDb (float p) noexcept   { return 3.01029996f * fastLog2 (p + 1.0e-20f); }

// Peaks of the spectrum of the last 85 ms.
class Spectrum
{
public:
    void prepare (double fs)
    {
        // The same length in time at every rate, so the same width of a bin.
        size_ = 4096;
        while (size_ * 64000.0 < 4096.0 * fs) size_ *= 2;
        half_ = size_ / 2; hop_ = (int) (size_ / kOverlap); binHz_ = fs / size_;
        fft_.prepare (half_);
        window_.resize ((size_t) size_); ring_.resize ((size_t) size_);
        for (int i = 0; i < size_; ++i) window_[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / size_));
        cos_.resize ((size_t) half_ / 2 + 1); sin_.resize (cos_.size());
        for (size_t k = 0; k < cos_.size(); ++k) { const double a = 2.0 * kPi * (double) k / size_; cos_[k] = (float) std::cos (a); sin_[k] = (float) std::sin (a); }
        for (auto* v : { &re_, &im_, &db_, &level_, &hz_ }) v->assign ((size_t) half_ + 1, 0.0f);
        reset();
    }
    void reset() noexcept { std::fill (ring_.begin(), ring_.end(), 0.0f); at_ = 0; count_ = 0; }

    // True when a new transform is due.
    bool push (double x) noexcept
    {
        ring_[(size_t) at_] = (float) x;
        at_ = (at_ + 1) & (size_ - 1);
        if (++count_ < hop_) return false;
        count_ = 0;
        return true;
    }

    void run() noexcept
    {
        // The real signal as a complex one of half the length.
        const float* const w = window_.data();
        for (int i = 0; i < half_; ++i)
        {
            const int a = (at_ + 2 * i) & (size_ - 1);              // at_ is always even here
            re_[(size_t) i] = ring_[(size_t) a] * w[2 * i];
            im_[(size_t) i] = ring_[(size_t) a + 1] * w[2 * i + 1];
        }
        fft_.forward (re_.data(), im_.data());
        // 0 dB is a sine of amplitude 1: a Hann window of N samples makes N / 4 of it.
        const float scale = (float) (16.0 / ((double) size_ * size_));
        for (int k = 1; k <= half_ / 2; ++k)
        {
            const size_t a = (size_t) k, b = (size_t) (half_ - k);
            const float er = 0.5f * (re_[a] + re_[b]), ei = 0.5f * (im_[a] - im_[b]), or_ = 0.5f * (im_[a] + im_[b]), oi = 0.5f * (re_[b] - re_[a]);
            const float c = cos_[a], s = sin_[a], tr = or_ * c + oi * s, ti = oi * c - or_ * s;
            const float pa = (er + tr) * (er + tr) + (ei + ti) * (ei + ti), pb = (er - tr) * (er - tr) + (ei - ti) * (ei - ti);
            db_[a] = powerToDb (scale * pa);
            db_[b] = powerToDb (scale * pb);
        }
        db_[0] = db_[(size_t) half_] = -200.0f;
        // A local maximum gets its place between the bins from a parabola through
        // three levels in dB; other bins count as empty.
        std::fill (level_.begin(), level_.end(), -200.0f);
        for (size_t k = 4; k + 8 < (size_t) half_; ++k)
        {
            const float l = db_[k - 1], m = db_[k], r = db_[k + 1];
            if (m < -95.0f || m < l || m <= r) continue;
            const float d = 0.5f * (l - r) / (l - 2.0f * m + r);
            level_[k] = m - 0.25f * (l - r) * d;
            hz_[k] = (float) (((double) k + d) * binHz_);
        }
    }

    int bins() const noexcept             { return half_; }
    int hop() const noexcept              { return hop_; }
    bool isPeak (int k) const noexcept    { return level_[(size_t) k] > -199.0f; }
    double level (int k) const noexcept   { return level_[(size_t) k]; }
    double hertz (int k) const noexcept   { return hz_[(size_t) k]; }
    int bin (double hz) const noexcept    { return (int) (hz / binHz_); }

    // How far a peak stands above the bins 5 to 7 away.
    double prominence (int k) const noexcept
    {
        float around = -200.0f;
        for (int j = 5; j <= 7; ++j) around = std::max (around, std::max (k >= j ? db_[(size_t) (k - j)] : -200.0f, db_[(size_t) std::min (k + j, half_)]));
        return level (k) - around;
    }
    // The strongest peak close to a frequency, or -200.
    double strongest (double hz) const noexcept               { return strongest (hz, std::max (9.0, 0.006 * hz)); }
    double strongest (double hz, double reach) const noexcept
    {
        const int from = std::max (4, bin (hz - reach) - 1), to = std::min (half_ - 9, bin (hz + reach) + 2);
        double best = -200.0;
        for (int k = from; k <= to; ++k) if (level (k) > best && std::abs (hertz (k) - hz) < reach) best = level (k);
        return best;
    }

private:
    utility::Fft fft_;
    int size_ = 4096, half_ = 2048, hop_ = 512, at_ = 0, count_ = 0;
    double binHz_ = 11.72;
    std::vector<float> window_, ring_, cos_, sin_, re_, im_, db_, level_, hz_;
};

// What stands around a frequency: other partials, the few harmonics of an amplifier at
// its limit, or nothing.
enum class Company { family, clipped, none };

// One frequency followed from transform to transform.
struct Track
{
    struct Point { double cents = 0.0, level = 0.0; };
    std::array<Point, (size_t) kHistory> points {};
    int next = 0, count = 0;                // all points
    int lonely = 0, single = 0;             // how many of the newest had no company, or no family, without a gap
    double cents = 0.0;

    void add (double c, double level, Company company) noexcept
    {
        points[(size_t) next] = { c, level };
        next = (next + 1) % kHistory;
        count = std::min (count + 1, kHistory);
        lonely = company == Company::none ? std::min (lonely + 1, kHistory) : 0;
        single = company != Company::family ? std::min (single + 1, kHistory) : 0;
        cents = c;
    }
    void forget() noexcept { count = lonely = single = 0; }

    struct Course { double wander, rise, fallen, uneven; }; // cents from the mean, dB, dB below the highest, dB between one step and the mean step
    Course course (int n) const noexcept
    {
        const auto at = [&] (int i) -> const Point& { return points[(size_t) ((next - n + i + kHistory) % kHistory)]; };
        double mean = 0.0;
        for (int i = 0; i < n; ++i) mean += (at (i).cents - at (0).cents) / n;
        Course c { 0.0, at (n - 1).level - at (0).level, 0.0, 0.0 };
        for (int i = 0; i < n; ++i)
        {
            c.fallen = std::max (c.fallen, at (i).level - at (n - 1).level);
            c.wander = std::max (c.wander, std::abs (at (i).cents - at (0).cents - mean));
            if (i > 0) c.uneven = std::max (c.uneven, std::abs (at (i).level - at (i - 1).level - c.rise / (n - 1)));
        }
        return c;
    }
};

class HowlGuard : public ParamBlock
{
public:
    enum Param { sensitivity, depth, width, hold, notches, clear, lowest };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        spectrum_.prepare (fs);
        for (auto& n : notch_) n.gain.prepare (fs / kControlStep, 20.0);
        width_.prepare (fs / kControlStep, 20.0);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        spectrum_.reset(); twin_.reset(); width_.snap();
        for (auto& n : notch_) n.end();
        tracks_ = {}; following_ = 0;
        now_ = 0; clock_ = 0; active_ = 0; newest_ = 0.0; emptied_ = false;
        show();
    }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { for (auto& n : notch_) n.filter[1] = n.filter[0]; });
        float* const io[2] { b.left, b.right };
        if (emptied_) { emptied_ = false; for (auto& n : notch_) n.part = 0.0; following_ = 0; }
        for (int i = 0; i < b.numSamples; ++i)
        {
            ++now_;
            if (spectrum_.push (sides == 1 ? io[0][i] : 0.5 * ((double) io[0][i] + io[1][i]))) { spectrum_.run(); search(); }
            if (clock_ == 0) steer();
            clock_ = (clock_ + 1) % kControlStep;
            if (active_ == 0) continue;                       // the input is the output
            for (int s = 0; s < sides; ++s)
            {
                double x = io[s][i];
                for (int n = 0; n < active_; ++n) x = notch_[(size_t) order_[(size_t) n]].filter[(size_t) s].process (x);
                io[s][i] = (float) x;
            }
            if (sides == 1) io[1][i] = io[0][i];
        }
        show();
    }

    double tailSeconds() const noexcept override              // the lowest notch there can be, at half its depth
    {
        return std::max (0.05, std::log (1000.0) * quality() * gainOf (-0.25 * value (depth)) / (kPi * value (lowest)));
    }
    int numReadouts() const noexcept override                 { return 3; }
    const char* readoutName (int i) const noexcept override   { return i == 0 ? "Active notches" : (i == 1 ? "Newest notch, Hz" : "Deepest notch, dB"); }
    float readout (int i) const noexcept override             { return shown_[(size_t) std::clamp (i, 0, 2)].read(); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case width: width_.set (value (width)); break;
            case clear: if (isOn (clear)) emptied_ = true; break;  // the press counts, not how long it is held
            default:    break;                                     // read where they are used
        }
    }

private:
    struct Notch
    {
        bool used = false;
        double hz = 0.0, part = 0.0, opened = 0.0;            // part of Depth, 0.5 or 1; dB given back since Hold ended
        double nextHz = 0.0;                                  // where it goes once it has opened, or 0
        long long hit = 0;                                    // when it was last confirmed
        Ease gain;                                            // dB, 0 or below
        std::array<dsp::Biquad, 2> filter;
        void end() noexcept { used = false; part = opened = nextHz = 0.0; gain.snap (0.0); for (auto& f : filter) { f.reset(); f.bypass(); } }
        double aim() const noexcept { return nextHz > 0.0 ? nextHz : hz; }
    };

    // --- one transform later ---
    void search() noexcept
    {
        // The strongest peaks that stand out from what is around them.
        std::array<int, (size_t) kCandidates> found {};
        int n = 0;
        const int from = std::max (4, spectrum_.bin (value (lowest)) - 1), to = std::min (spectrum_.bins() - 9, spectrum_.bin (12000.0) + 1);
        for (int k = from; k <= to; ++k)
        {
            if (! spectrum_.isPeak (k) || spectrum_.level (k) < -55.0) continue;
            if (spectrum_.hertz (k) < value (lowest) || spectrum_.hertz (k) > 12000.0 || spectrum_.prominence (k) < 15.0) continue;
            int at = n < kCandidates ? n++ : kCandidates;
            while (at > 0 && spectrum_.level (found[(size_t) at - 1]) < spectrum_.level (k)) { if (at < kCandidates) found[(size_t) at] = found[(size_t) at - 1]; --at; }
            if (at < kCandidates) found[(size_t) at] = k;
        }

        // Join them with the tracks of the last transform. A track that finds nothing ends.
        std::array<bool, (size_t) (2 * kCandidates)> kept {};
        std::array<int, (size_t) kCandidates> now {};
        for (int c = 0; c < n; ++c)
        {
            const double hz = spectrum_.hertz (found[(size_t) c]), cents = 1200.0 * std::log2 (hz);
            int slot = -1;
            for (int t = 0; t < following_ && slot < 0; ++t)
                if (const int s = followed_[(size_t) t]; ! kept[(size_t) s] && std::abs (tracks_[(size_t) s].cents - cents) < 25.0) slot = s;
            if (slot < 0)
            {
                slot = 0;
                while (kept[(size_t) slot] || wasFollowed (slot)) ++slot; // 24 places for 12 old and 12 new ones
                tracks_[(size_t) slot].forget();
            }
            kept[(size_t) slot] = true; now[(size_t) c] = slot;
            tracks_[(size_t) slot].add (cents, spectrum_.level (found[(size_t) c]), companyOf (hz, spectrum_.level (found[(size_t) c])));
        }
        followed_ = now; following_ = n;

        for (int c = 0; c < n; ++c)
        {
            Track& t = tracks_[(size_t) now[(size_t) c]];
            if (howls (t)) { hit (spectrum_.hertz (found[(size_t) c])); t.forget(); }
        }
    }
    bool wasFollowed (int slot) const noexcept
    {
        for (int t = 0; t < following_; ++t) if (followed_[(size_t) t] == slot) return true;
        return false;
    }

    // One sine by itself, or a partial of a note?
    Company companyOf (double hz, double level) const noexcept
    {
        const double floor = level - (46.0 - 0.12 * value (sensitivity));
        for (int m = 2; m <= 12 && hz / m >= 60.0; ++m)       // it may be partial m of hz / m
        {
            int others = 0;
            for (int j = std::max (1, m - 3); j <= m + 3; ++j) if (j != m && spectrum_.strongest (hz / m * j) > floor) ++others;
            if (others >= (m > 6 ? 3 : 2)) return Company::family;
        }
        // The third and fourth formant of a low voice lift partials up to the fortieth. There
        // the places are so close that most neighbours have to be found, and near their place.
        for (int m = 13; m <= 40 && hz / m >= 60.0; ++m)
        {
            int others = 0;
            for (int j = m - 3; j <= m + 3; ++j) if (j != m && spectrum_.strongest (hz / m * j, std::max (7.0, 0.1 * hz / m)) > level - 24.0) ++others;
            if (others >= 4) return Company::family;
        }
        double overtone = -200.0;
        for (int m = 2; m <= 6; ++m) if (hz * m < 0.45 * fs_) overtone = std::max (overtone, spectrum_.strongest (hz * m));
        if (overtone <= floor) return Company::none;
        // An amplifier cuts off both halves of the wave alike: hardly any second harmonic.
        return 2.0 * hz < 0.45 * fs_ && spectrum_.strongest (2.0 * hz) > level - 20.0 ? Company::family : Company::clipped;
    }

    static bool howls (const Track& t) noexcept
    {
        if (t.lonely >= 8)  { const auto c = t.course (8);  if (c.wander < 4.0 && c.rise > 3.0 && c.uneven < 2.0) return true; }
        if (t.lonely >= 28) { const auto c = t.course (28); if (c.wander < 4.0 && c.fallen < 1.0) return true; }
        // An amplifier at its limit adds odd harmonics, so the howl is no longer alone. It
        // stands stiller than any sung note, and a string would have lost more or have a
        // second harmonic.
        const double level = t.points[(size_t) ((t.next + kHistory - 1) % kHistory)].level;
        if (level > -10.0 && t.single >= 40) { const auto c = t.course (40); if (c.wander < 1.5 && std::abs (c.rise) < 1.0) return true; }
        return false;
    }

    void hit (double hz) noexcept
    {
        newest_ = hz;
        for (auto& n : notch_)
            if (n.used && n.part > 0.0 && std::abs (std::log2 (n.aim() / hz)) < 0.5 * value (width)) { n.part = 1.0; n.opened = 0.0; n.hit = now_; return; }
        int used = 0;
        Notch *empty = nullptr, *oldest = nullptr;
        for (auto& n : notch_)
        {
            if (! n.used) { if (empty == nullptr) empty = &n; continue; }
            if (n.part > 0.0) ++used;
            if (oldest == nullptr || n.hit < oldest->hit) oldest = &n;
        }
        Notch* const place = oldest == nullptr || (empty != nullptr && used < most()) ? empty : oldest;
        if (place == nullptr) return;                         // cannot be: a notch is either empty or used
        Notch& n = *place;
        if (n.used) n.nextHz = hz; else { n.used = true; n.hz = hz; }
        n.part = 0.5; n.opened = 0.0; n.hit = now_;
    }
    double quality() const noexcept { return 0.5 / std::sinh (0.34657359027997264 * width_.value()); } // ln (2) / 2
    int most() const noexcept { return std::clamp ((int) std::lround (value (notches)), 1, kNotches); }

    // --- every kControlStep samples ---
    void steer() noexcept
    {
        const bool widthMoves = width_.moving();
        width_.next();
        int used = 0;
        for (auto& n : notch_) if (n.used && n.part > 0.0) ++used;
        active_ = 0;
        for (size_t i = 0; i < notch_.size(); ++i)
        {
            Notch& n = notch_[i];
            if (! n.used) continue;
            if (used > most() && isOldest (n)) { n.part = 0.0; --used; }
            if ((double) (now_ - n.hit) > value (hold) * fs_) n.opened += kControlStep / fs_;
            const double aim = std::max (0.0, n.part * value (depth) - n.opened);
            n.gain.set (n.nextHz > 0.0 ? 0.0 : -aim);
            bool changed = widthMoves || n.gain.moving();
            n.gain.next();
            if (n.nextHz > 0.0 && n.gain.value() > -0.05)     // open: go to the new place
            {
                n.hz = n.nextHz; n.nextHz = 0.0; n.gain.snap (0.0);
                for (auto& f : n.filter) f.reset();
                changed = true;
            }
            else if (n.nextHz <= 0.0 && aim <= 0.0 && n.gain.value() > -0.01) { n.end(); continue; }
            if (changed) for (auto& f : n.filter) f.peak (fs_, n.hz, quality(), n.gain.value());
            order_[(size_t) active_++] = (int) i;
        }
    }
    bool isOldest (const Notch& n) const noexcept
    {
        for (const auto& o : notch_) if (o.used && o.part > 0.0 && o.hit < n.hit) return false;
        return n.part > 0.0;
    }

    void show() noexcept
    {
        double deepest = 0.0;
        for (const auto& n : notch_) if (n.used) deepest = std::min (deepest, n.gain.value());
        shown_[0].show (active_); shown_[1].show (newest_); shown_[2].show (deepest);
    }

    double fs_ = 48000.0;
    Spectrum spectrum_;
    std::array<Track, (size_t) (2 * kCandidates)> tracks_ {};
    std::array<int, (size_t) kCandidates> followed_ {};       // places in tracks_ in use
    int following_ = 0;
    std::array<Notch, (size_t) kNotches> notch_;
    std::array<int, (size_t) kNotches> order_ {};             // notches that are not at 0 dB
    int active_ = 0, clock_ = 0;
    Ease width_;                                              // octaves
    Twin twin_;
    long long now_ = 0;                                       // samples since reset()
    double newest_ = 0.0;
    bool emptied_ = false;
    std::array<Readout, 3> shown_;
};
} // namespace

void addHowlGuard (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.howl-guard";
    i.name = "Howl Guard";
    i.method = Method::utility;
    i.note = "A howl is heard for 0.1 to 0.4 s before it is found. Whistling, pure electronic tones and feedback that a guitarist plays on purpose look the same to it: "
             "leave it out of a guitar row.";
    i.params = {
        dial ("sensitivity", "Sensitivity", Unit::percent, 0.0f, 100.0f, 50.0f),
        dial ("depth", "Depth", Unit::decibel, 6.0f, 30.0f, 18.0f),
        dial ("width", "Width (octaves)", Unit::none, 0.03f, 0.33f, 0.1f, 0.6f),
        dial ("hold", "Hold", Unit::seconds, 2.0f, 120.0f, 30.0f, 0.5f),
        dial ("notches", "Notches", Unit::none, 1.0f, 12.0f, 12.0f),
        switchParam ("clear", "Clear", false),
        dial ("lowest", "Lowest", Unit::hertz, 80.0f, 500.0f, 100.0f, 0.6f),
    };
    addBlock<HowlGuard> (r, i);
}
} // namespace mr::vocal
