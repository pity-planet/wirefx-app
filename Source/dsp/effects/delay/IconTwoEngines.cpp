// Two Engines: two complete echoes that run at once, each in one of twelve modes, side by side, one after the other,
// or one per channel. Every engine has the same knobs; Thing 1 and Thing 2 change their job with the mode.
//   parallel  in > A, in > B, both      serial  in > A > B      left and right  L > A, R > B
#include "Backward.h"
#include "IconParts.h"
#include "Grit.h"
#include "Pitch.h"
#include "Space.h"
#include "Swell.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
using namespace boutique;

enum Mode { digital, tape, analog, multi, wobble, filter, ambient, room, reverse, stutter, lofi, whisky };
struct Knobs { int mode = 0; double seconds = 0.4, mix = 0.3, feedback = 0.4, volume = 1.0, tone = 0.5, one = 0.5, two = 0.3; };

// One echo. Mono in the middle of its loop, wide behind it where the mode is.
class EchoEngine
{
public:
    static constexpr double kLongest = 1.6;
    explicit EchoEngine (uint32_t seed) noexcept : wow_ (seed), hiss_ (seed ^ 0x55AA55AAu), seed_ (seed) {}
    void prepare (double fs)
    {
        fs_ = fs; line_.prepare (Backward::reach (kLongest * fs, fs) + 64.0); tap_.prepare (fs); glide_.prepare (fs, 80.0); dip_.prepare (fs); entry_.prepare (fs); wow_.prepare (fs, 0.9, { { 0.8, 0.45 }, { 6.1, 0.3 }, { 13.0, 0.15 } }); lfo_.prepare (fs);
        turned_.prepare (fs); swell_.prepare (fs); tank_.prepare (fs, 1.0); tilt_.prepare (fs, 900.0); grit_.prepare (fs); level_.prepare (fs); level_.set (3.0, 180.0);
        for (auto& s : shift_) s.prepare (fs, 50.0);
        for (auto& b : blur_) b.prepare ((double) ((int) (0.001 * (&b == &blur_[0] ? 17.3 : &b == &blur_[1] ? 29.9 : 41.7) * fs) | 1), 0.6);
        for (auto* g : { &dry_, &wet_, &fb_, &one_, &two_, &drive_ }) g->prepare (fs, 14.0);
    }
    void clear() noexcept
    {
        line_.clear(); wow_.clear(); lfo_.clear(); turned_.clear(); swell_.clear(); tank_.clear(); tilt_.clear(); grit_.clear(); level_.reset(); curve_.clear(); body_.reset(); top_.reset(); thin_.reset(); travel_.reset(); swirl_.clear();
        for (auto& s : shift_) s.clear(); for (auto& b : blur_) b.clear(); phase_ = 0.0; count_ = 0; hiss_ = dsp::Noise (seed_ ^ 0x55AA55AAu); chop_ = 1.0;
    }
    double dry() const noexcept { return dryNow_; }
    double tail() const noexcept
    {
        const double t = loopTail (k_.mode == whisky || k_.mode == reverse ? 1.5 * k_.seconds : k_.seconds, gain()); return k_.mode == room ? t + 0.6 * std::pow (14.0, k_.two) : t;
    }
    void set (const Knobs& k, bool now) noexcept
    {
        k_ = k; dip_.to (k.mode, now); dry_.to (dryGain (k.mix), now); wet_.to (wetGain (k.mix) * k.volume, now); tilt_.set (18.0 * (k.tone - 0.5), now); settle (now);
    }
    void process (double x, double& left, double& right) noexcept
    {
        const int had = dip_.value(); const double heard = dip_.next(); if (dip_.value() != had) { clear(); entry_.shut(); settle (true); }
        const int m = dip_.value(); const double one = one_.next(), two = two_.next(), fb = fb_.next(), dry = dry_.next(), wet = wet_.next() * heard, drive = drive_.next();
        x *= entry_.next(); phase_ += turn_; if (phase_ >= 1.0) phase_ -= 1.0; lfo_.next();
        double y = 0.0, side = 0.0, in = x, back = 0.0;
        switch (m)
        {
            case digital: y = tap_.read (line_, lfo_.sine() + lfo_.depth()); back = y; break;
            case tape:
            case analog:
            case lofi:
                y = top_.process (body_.process (thin_.high (line_.read (std::max (glide_.next() * (1.0 + wow_.next (1.0)) + lfo_.sine() + lfo_.depth(), 17.0))))); back = y; break;
            case multi:
            {
                // Five places in one of five patterns, each darker or thinner than the one before.
                const double t = glide_.next(); constexpr double place[5][5] { { 0.2, 0.4, 0.6, 0.8, 1.0 }, { 0.25, 0.375, 0.625, 0.75, 1.0 }, { 0.12, 0.27, 0.45, 0.68, 1.0 }, { 0.33, 0.5, 0.67, 0.83, 1.0 }, { 0.125, 0.25, 0.5, 0.75, 1.0 } };
                if (rowMix_ < 1.0) rowMix_ = std::min (1.0, rowMix_ + 1.0 / (0.030 * fs_)); else if (row_ != pattern_) { rowWas_ = row_; row_ = pattern_; rowMix_ = 0.0; }
                const auto& p = place[(size_t) row_]; const auto& o = place[(size_t) rowWas_];
                for (size_t q = 0; q < 5; ++q) { double v = line_.at (std::max (16, (int) (p[q] * t))); if (rowMix_ < 1.0) { const double w = line_.at (std::max (16, (int) (o[q] * t))); v = w + rowMix_ * (v - w); } y += 0.42 * v; side += two * (q % 2 == 0 ? 0.42 : -0.42) * v; }
                back = line_.at ((int) std::max (16.0, t)); y = smooth_.low (y) * 0.5 + 0.5 * y; break;
            }
            case wobble:
            {
                y = tap_.read (line_); back = y; const double a = 0.5 - 0.5 * std::cos (2.0 * kPi * phase_), b = 0.5 - 0.5 * std::cos (2.0 * kPi * (phase_ + 0.5));
                const double gl = 1.0 - one * a, gr = 1.0 - one * b; side = 0.5 * (gl - gr) * y; y *= 0.5 * (gl + gr) * (1.0 + 0.4 * one); break;
            }
            case filter:
            {
                y = tap_.read (line_); back = y; if (--count_ <= 0) { count_ = 8; travel_.set (fs_, 220.0 * std::exp2 (4.0 * one + 1.6 * std::pow (0.5 - 0.5 * std::cos (2.0 * kPi * phase_), 2.0)), 3.2); }
                const auto o = travel_.process (y); y = 0.75 * o.low + 0.35 * o.band; side = 0.25 * o.band; break;
            }
            case ambient:
            {
                in = x * swell_.next (x); y = tap_.read (line_); for (auto& b : blur_) y = b.process (y); back = y;
                // A slow flanger that is only heard at the sides.
                const double f = swirl_.process (y, 0.0035 * fs_ * (1.1 + std::sin (2.0 * kPi * phase_))); side = 0.9 * two * f; break;
            }
            case room:
            {
                y = tap_.read (line_); back = y; double a = 0.0, b = 0.0; tank_.process (0.55 * (x * 0.35 + y), a, b, phase_); const double w = 0.75 * one; side = w * 0.5 * (a - b); y = (1.0 - 0.6 * one) * y + w * 0.5 * (a + b); break;
            }
            case reverse:
            {
                turned_.step (line_, line_, false); y = smooth_.low (turned_.read (line_, 0.0)); const double e = level_.process (std::abs (y)); y *= std::pow (0.12 / std::max (e, 0.02), 0.7 * two); back = y; break;
            }
            case stutter:
            {
                const double gate = std::sin (2.0 * kPi * phase_) > 0.0 ? 1.0 : 0.0; chop_ += ease_ * (gate - chop_); in = x * chop_; y = tap_.read (line_); back = y; side = two * y * std::sin (2.0 * kPi * phase_ * 0.5); break;
            }
            default: // whisky: two lines at pitches of their own
            {
                const double v = line_.read (std::max (glide_.next() - shift_[0].latency(), 17.0)), a = shift_[0].process (v), b = shift_[1].process (v); y = 0.62 * (a + b); side = 0.5 * (a - b); back = 0.55 * (a + b); break;
            }
        }
        double w = in + loopLimit (fb * back);
        if (m == tape || m == analog || m == lofi) { w = curve_.process (drive * (in + fb * back), m == analog ? 0.08 : 0.2) / std::pow (drive, 0.75) + noise_ * hiss_.next(); if (m == lofi) w = grit_.process (w, in); }
        line_.write (quiet (std::clamp (w, -2.0, 2.0)));
        y = tilt_.process (y);
        dryNow_ = dry; left = wet * (y + side); right = wet * (y - side);              // the echoes alone
    }

private:
    double gain() const noexcept { const int m = k_.mode; return k_.feedback * (m == tape || m == analog || m == lofi ? 1.1 : m == whisky || m == reverse ? 0.9 : m == ambient ? 0.96 : 1.0); }
    void settle (bool now) noexcept
    {
        const int m = dip_.value(); const double t = std::clamp (k_.seconds, 0.020, kLongest) * fs_, a = k_.one, b = k_.two;
        tap_.to (t, now); glide_.to (t, now); fb_.to (gain(), now); one_.to (a, now); two_.to (b, now);
        double hz = 0.4, depth = 0.0, drive = 1.0;
        switch (m)
        {
            case digital: hz = 0.1 * std::pow (60.0, b); depth = 0.004 * a * a; break;
            case tape:    thin_.set (fs_, 80.0); body_.peak (fs_, 1300.0, 0.6, 3.0); top_.lowpass (fs_, 4300.0, 0.6); drive = 1.7; wow_.set (Unsteady::dial (0.15 + 0.85 * a), now); hz = 0.3 * std::pow (20.0, b); depth = 0.0006 * a; noise_ = 6.0e-5; break;
            case analog:  thin_.set (fs_, 60.0); body_.peak (fs_, 300.0, 0.7, 2.5); top_.lowpass (fs_, 3100.0, 0.7); drive = dsp::dbToGain (2.0 + 20.0 * a); wow_.set (0.0, now); hz = 0.7; depth = 0.0030 * b * b; noise_ = 3.0e-5; break;
            case lofi:    thin_.set (fs_, 120.0 * std::pow (4.0, a)); body_.peak (fs_, 900.0, 1.6, 3.0 + 6.0 * a); top_.lowpass (fs_, 6000.0 * std::pow (0.3, a), 1.0); drive = dsp::dbToGain (24.0 * b); wow_.set (Unsteady::dial (0.4 + 0.6 * a), now); noise_ = 1.6e-4 * a; grit_.set (0.0, 14.0 - 7.0 * a, 26000.0 * std::pow (0.28, a), true, now); break;
            case multi:   pattern_ = (int) std::min (4.0, 5.0 * a); if (now) { row_ = pattern_; rowMix_ = 1.0; } smooth_.set (fs_, 1800.0); break;
            case wobble:  hz = 0.3 * std::pow (30.0, b); break;
            case filter:  hz = 0.15 * std::pow (40.0, b); break;
            case ambient: hz = 0.23; swell_.set (60.0 * std::pow (30.0, a), -45.0); break;
            case room:    hz = 0.31; tank_.set (0.6 * std::pow (14.0, b), 5200.0 - 2200.0 * b, 0.35); break;
            case reverse: smooth_.set (fs_, 16000.0 * std::pow (0.07, a)); turned_.length (t); turned_.loop (gain()); break;
            case stutter: hz = 1.5 * std::pow (12.0, a); ease_ = 1.0 - std::exp (-1.0 / (0.0025 * fs_)); break;
            default:      shift_[0].set (std::round (24.0 * a) - 12.0); shift_[1].set (std::round (24.0 * b) - 12.0); break;
        }
        lfo_.set (hz, depth * fs_, now); turn_ = hz / fs_; drive_.to (drive, now);
    }
    // Two samples of memory and a place between them are enough for a flanger that is only heard at the sides.
    struct Swirl
    {
        dsp::DelayLine line; bool ready = false;
        void clear() noexcept { line.reset(); }
        double process (double x, double delay) noexcept { line.push (std::abs (x) < 1.0e-18 ? 0.0 : x); return line.read (std::min (delay + 1.0, (double) line.maxDelay())); }
    };

public:
    void allot() { swirl_.line.prepare ((int) (0.010 * fs_) + 16); }

private:
    Knobs k_;
    double fs_ = 48000.0;
    Line line_;
    FadeTap tap_;
    Backward turned_;
    Swell swell_;
    Tank<4> tank_;
    Tilt tilt_;
    GritStage grit_;
    LeanRound curve_;
    Unsteady wow_;
    Sweep lfo_;
    Dip dip_;
    std::array<Shifter, 2> shift_;
    std::array<Smear, 3> blur_;
    Swirl swirl_;
    dsp::Envelope level_;
    dsp::OnePole thin_, smooth_;
    dsp::Biquad body_, top_;
    dsp::Svf travel_;
    dsp::Noise hiss_;
    Pull glide_;
    Entry entry_;
    Glide dry_, wet_, fb_, one_, two_, drive_;
    double phase_ = 0.0, turn_ = 0.0, chop_ = 1.0, ease_ = 0.01, noise_ = 0.0, dryNow_ = 1.0;
    int count_ = 0, pattern_ = 0, row_ = 0, rowWas_ = 0; double rowMix_ = 1.0;
    uint32_t seed_;
};

class TwoEngines : public EchoBlock
{
public:
    enum Param { time, mix, feedback, volume, tone, one, two, mode, time2, mix2, feedback2, volume2, tone2, one2, two2, mode2, route, note, note2, level, whole };
    enum Route { single, parallel, serial, apart };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { const double a = engine_[0].tail(), b = engine_[1].tail(); return std::min (kLongestTail, choice (route) == single ? a : choice (route) == serial ? a + b : std::max (a, b)); }

private:
    void setup() override { for (auto& e : engine_) { e.prepare (sampleRate()); e.allot(); } way_.prepare (sampleRate()); for (auto* g : { &level_, &keep_, &wet_ }) g->prepare (sampleRate(), 12.0); }
    void clear() noexcept override { for (auto& e : engine_) e.clear(); }
    void update (bool now) noexcept override
    {
        for (int e = 0; e < 2; ++e)
        {
            const int k = e == 0 ? (int) time : (int) time2; Knobs q; q.seconds = 0.001 * timeMs (k, note + e, 20.0, 1200.0); q.mix = share (k + 1); q.feedback = share (k + 2); q.volume = dsp::dbToGain (value (k + 3)); q.tone = share (k + 4); q.one = share (k + 5); q.two = share (k + 6); q.mode = choice (k + 7);
            engine_[(size_t) e].set (q, now);
        }
        way_.to (choice (route), now); level_.to (dsp::dbToGain (value (level)), now);
        // Mix over both: in the middle each engine has the mix of its own dial. Below it the dry sound comes back, above it leaves.
        keep_.to (std::min (1.0, 2.0 * share (whole)), now); wet_.to (share (whole), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double heard = way_.next(), g = level_.next(), left = heard * l[i], right = heard * r[i], mid = 0.5 * (left + right); double al = 0.0, ar = 0.0, bl = 0.0, br = 0.0;
            auto& a = engine_[0]; auto& b = engine_[1]; double dl = 1.0, dr = 1.0;
            switch (way_.value())
            {
                case parallel: a.process (mid, al, ar); b.process (mid, bl, br); al += bl; ar += br; dl = dr = 0.5 * (a.dry() + b.dry()); break;
                case serial:   a.process (mid, al, ar); b.process (a.dry() * mid + 0.5 * (al + ar), bl, br); al = b.dry() * al + bl; ar = b.dry() * ar + br; dl = dr = a.dry() * b.dry(); break;
                case apart:    a.process (left, al, ar); b.process (right, bl, br); al = 0.5 * (al + ar); ar = 0.5 * (bl + br); dl = a.dry(); dr = b.dry(); break;
                default:       a.process (mid, al, ar); dl = dr = a.dry(); break;
            }
            const double keep = keep_.next(), far = std::min (1.0, 2.0 - 2.0 * wet_.next()), wet = heard * keep;
            dl = far * (1.0 + keep * (dl - 1.0)); dr = far * (1.0 + keep * (dr - 1.0));
            l[i] = (float) (g * (dl * l[i] + wet * al)); r[i] = (float) (g * (dr * r[i] + wet * ar));
        }
    }

    std::array<EchoEngine, 2> engine_ { EchoEngine (0x243F6A88u), EchoEngine (0x85A308D3u) };
    Dip way_;
    Glide level_, keep_, wet_;
};
} // namespace

void addTwoEngines (Registry& r)
{
    EffectInfo i;
    i.id = "delay.two-engines"; i.name = "Two Engines";
    i.reference = "Empress Echosystem";
    i.note = "Both engines, their twelve modes, the three routings and the jobs of Thing 1 and Thing 2 follow the manual. Of the sub-modes one stands for each mode: Pristine, Old Tape, BBD, Preset Pattern, Trem Delay, Filter Pulse, Triggered Swell, Hall, Reverse Delay, Chop, Old Timer and Christopher Glitchens. "
             "The sound of every mode is our own. The pedal has one row of knobs for the engine that is chosen, here each engine has its own. Notes, Level and the Mix over both are added.";
    const std::vector<std::string> modes { "Digital", "Tape", "Analog", "Multi", "Mod", "Filter", "Ambient", "Delay + Reverb", "Reverse", "Stutter", "Lo-Fi", "Whisky" };
    i.params = {
        timeParam ("time", "Delay Time", 20.0, 1200.0, 440.0), percentParam ("mix", "A Mix", 16.0), feedbackParam (42.0), decibelParam ("volume", "Output", -24.0, 6.0, 0.0), percentParam ("tone", "Tone", 45.0), percentParam ("one", "Thing 1", 45.0), percentParam ("two", "Thing 2", 35.0), choiceParam ("mode", "Mode", modes, tape),
        timeParam ("time2", "B Delay Time", 20.0, 1200.0, 660.0), percentParam ("mix2", "B Mix", 11.0), percentParam ("feedback2", "B Feedback", 40.0), decibelParam ("volume2", "B Output", -24.0, 6.0, 0.0), percentParam ("tone2", "B Tone", 45.0), percentParam ("one2", "B Thing 1", 50.0), percentParam ("two2", "B Thing 2", 40.0), choiceParam ("mode2", "B Mode", modes, room),
        choiceParam ("route", "Engines", { "A Only", "Parallel", "Serial", "Left / Right" }, TwoEngines::parallel), noteParam(), noteParam ("note2", "B Note"), levelParam(), percentParam ("whole", "Mix", 50.0),
    };
    addBlock<TwoEngines> (r, i);
}
} // namespace mr::delay
