// Touch Sampler: three short sample memories filled at a clock of their own. A touch, a cycle
// or the end of the sample fills the next one, and a scanning point walks through the finished
// one while overlapping (smooth) or gated (chopped) windows read around it.
#include "Parts.h"

namespace mr::grain
{
namespace
{
class TouchSampler : public EchoBlock
{
public:
    enum Param { size, movement, pitch, sense, rate, mix, mode, freeze, clock, direction, smear, fade, level, note };
    enum Mode { touchSmooth, touchChopped, cycleSmooth, cycleChopped, still, stutter, stretch, stretchTape };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (freeze) ? kLongestTail : 1.0 + 3.0 * value (fade); }

private:
    static constexpr int kSlots = 3, kWindows = 6, kFrames = 61000;     // one second at the fastest clock
    struct Slot { std::vector<float> data; int filled = 0, wanted = 0; double scan = 0.0, way = 1.0, gone = 0.0; };
    struct Window { int slot = -1; double at = 0.0, step = 1.0, age = 0.0, length = 1.0, edge = 0.5, gain = 1.0, pan = 0.0; };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& s : slot_) s.data.assign ((size_t) (2 * kFrames), 0.0f);
        onset_.prepare (fs); mixer_.prepare (fs);
        for (auto& d : early_) d.prepare ((int) (0.005 * fs) + 8);
        for (auto* g : { &speed_, &tune_ }) g->prepare (fs, 12.0);
        body_ = 0.0; soft_ = 1.0 - std::exp (-1.0 / (0.004 * fs));
    }
    void clear() noexcept override
    {
        for (auto& s : slot_) { s.filled = s.wanted = 0; s.scan = 0.0; s.way = 1.0; s.gone = 0.0; }
        for (auto& w : window_) w = {};
        for (auto& d : early_) d.reset();
        for (auto& g : guard_) g.reset();
        onset_.reset(); cycle_.reset (1.0); hop_.reset(); dice_.reset();
        now_ = 0; into_ = ready_ = -1; phase_ = 0.0; before_ = {}; body_ = 0.0; loud_ = 0.0; since_ = 0.0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        mode_ = choice (mode);
        hz_ = value (clock);
        for (auto& g : guard_) g.lowpass (fs, std::min (0.45 * hz_, 0.45 * fs), 0.7071);
        frames_ = std::clamp ((int) (0.001 * timeMs (size, note) * hz_), 200, kFrames - 4);
        move_ = share (movement);
        speed_.to (hz_ / fs, now);                                       // a sample keeps its words: turning the clock turns its pitch
        tune_.to (semitones (std::round (value (pitch))) * (mode_ == stretchTape ? std::max (0.05, move_) : 1.0), now);
        onset_.set (share (sense)); period_ = fs / value (rate);
        way_ = choice (direction); blur_ = share (smear);
        decay_ = std::exp (-1.0 / (std::max (0.05, value (fade)) * fs * 0.5));
        mixer_.set (share (mix), value (level), 0.95, now);
        frozen_ = on (freeze);
    }

    bool busy (int slot) const noexcept { for (const auto& w : window_) if (w.slot == slot) return true; return false; }
    void capture() noexcept
    {
        if (mode_ < stretch) ready_ = -1;
        if (frozen_ || into_ >= 0 || ready_ >= 0) return;
        for (int k = 0; k < kSlots; ++k)
            if (k != now_ && ! busy (k))
            {
                into_ = k; Slot& s = slot_[(size_t) k];
                s.filled = 0; s.wanted = mode_ == stutter ? std::min (frames_, std::max (200, (int) (period_ * speed_.value()))) : frames_;
                s.scan = 0.0; s.way = way_ == 1 ? -1.0 : 1.0; s.gone = 0.0;
                return;
            }
    }
    void write (Pair x) noexcept
    {
        if (into_ < 0) return;
        Slot& s = slot_[(size_t) into_];
        s.data[(size_t) (2 * s.filled)] = (float) x.l; s.data[(size_t) (2 * s.filled + 1)] = (float) x.r;
        ++s.filled;
        // Smooth and chopped playing may begin before the memory is full: the scanning point is slower than the pen.
        const int enough = mode_ == still || mode_ == stutter || move_ > 1.0 ? s.wanted : std::max (64, (int) (0.3 * s.wanted));
        if (mode_ < stretch && now_ != into_ && s.filled >= enough) take();
        if (s.filled >= s.wanted) { if (mode_ >= stretch && now_ != into_) ready_ = into_; into_ = -1; }
    }
    // The freshly filled memory becomes the one that is heard. Windows that still sound finish in the old one.
    void take() noexcept
    {
        now_ = into_ >= 0 ? into_ : now_;
        Slot& s = slot_[(size_t) now_];
        s.scan = way_ == 1 ? s.filled - 1.0 : 0.0; s.gone = 0.0; loud_ = 1.0; hop_.reset();
    }
    void open (double length, double edge, double gain, double jitter) noexcept
    {
        const Slot& s = slot_[(size_t) now_];
        if (s.filled < 64) return;
        for (auto& w : window_)
        {
            if (w.slot >= 0) continue;
            w.step = tune_.value() * speed_.value() * (way_ == 1 ? -1.0 : s.way);
            w.length = std::max (32.0, std::min (length, 0.95 * (s.filled - 4) / std::abs (w.step)));
            const double run = w.length * std::abs (w.step), last = std::max (0.0, s.filled - 3.0 - run);
            const double first = s.scan + jitter * dice_.both() * s.filled;
            w.at = w.step > 0.0 ? std::clamp (first, 0.0, last) : std::clamp (first, run, std::max (run, s.filled - 3.0));
            w.slot = now_; w.age = 0.0; w.edge = edge; w.gain = gain; w.pan = blur_ * dice_.both();
            return;
        }
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            const Pair in { l[i], r[i] };
            const double words = speed_.next(), tune = tune_.next();
            bool hit = onset_.step (in);
            since_ = hit ? 0.0 : since_ + 1.0;
            if (since_ > 2.0 * fs && onset_.sounding()) { hit = true; since_ = 0.0; }   // a steady sound is caught again now and then

            const bool cycle = cycle_.step (period_);
            Slot& s = slot_[(size_t) now_];
            if (mode_ == cycleSmooth || mode_ == cycleChopped || mode_ == stutter) { if (cycle) capture(); }
            else if (mode_ >= stretch)
            {
                // While the sample plays slower than it was taken, the next one is taken just in time.
                const bool over = s.gone >= s.filled - 1.0;
                if (into_ < 0 && ready_ < 0 && (s.filled < 64 || s.gone >= s.filled * std::max (0.0, 1.0 - move_))) capture();
                if (hit) { if (ready_ < 0) capture(); s.gone = std::max (s.gone, (double) s.filled); }
                if (over && ready_ >= 0) { into_ = ready_; take(); into_ = ready_ = -1; }
                else if (over && into_ >= 0 && into_ != now_ && slot_[(size_t) into_].filled >= 0.35 * slot_[(size_t) into_].wanted) take();
            }
            else if (hit) capture();

            // The recording side, a few milliseconds late so that the pick itself is on it.
            early_[0].push (in.l); early_[1].push (in.r);
            const int late = (int) (0.004 * fs);
            const Pair x { guard_[0].process (early_[0].tap (late)), guard_[1].process (early_[1].tap (late)) };
            phase_ += words;
            while (phase_ >= 1.0) { phase_ -= 1.0; write (blend (x, before_, std::min (1.0, phase_ / words))); }
            before_ = x;

            // The scanning point.
            Slot& c = slot_[(size_t) now_];
            if (c.filled > 64 && mode_ != still && mode_ != stutter)
            {
                c.scan += move_ * words * c.way; c.gone += move_ * words;
                if (way_ == 2) { if (c.scan >= c.filled - 1.0) c.way = -1.0; if (c.scan <= 0.0) c.way = 1.0; c.scan = std::clamp (c.scan, 0.0, c.filled - 1.0); }
                else if (mode_ < stretch || frozen_) { if (c.scan >= c.filled) c.scan -= c.filled; if (c.scan < 0.0) c.scan += c.filled; }
            }
            const double whole = c.wanted / std::max (1.0e-6, words * std::abs (tune));      // the sample's length as it is heard
            if (mode_ == stutter) { if (hop_.step (std::max (64.0, whole))) { c.scan = 0.0; open (whole, 0.03, 1.0, 0.0); } }
            else if (mode_ == touchChopped || mode_ == cycleChopped)
            {
                const double gap = std::max (0.03 * fs, 0.3 * whole);
                if (hop_.step (gap)) open (0.6 * gap, 0.04, 1.25, 0.15 * blur_);
            }
            else
            {
                const double length = std::clamp (mode_ == still ? whole : 0.45 * whole, 0.03 * fs, 0.4 * fs);
                if (hop_.step (0.25 * length)) open (length, 0.5, 0.62, (mode_ == still ? 0.12 : 0.0) + 0.2 * blur_);
            }

            Pair wet;
            for (auto& w : window_)
            {
                if (w.slot < 0) continue;
                const auto& d = slot_[(size_t) w.slot].data;
                const int k = std::clamp ((int) w.at, 0, kFrames - 2); const double f = std::clamp (w.at - k, 0.0, 1.0);
                const size_t a = (size_t) (2 * k);
                const double g = w.gain * rise (w.age / (w.edge * w.length)) * rise ((w.length - w.age) / (w.edge * w.length));
                wet += panned ({ g * (d[a] + f * (d[a + 2] - d[a])), g * (d[a + 1] + f * (d[a + 3] - d[a + 1])) }, w.pan);
                w.at += w.step;
                if ((w.age += 1.0) >= w.length) w.slot = -1;
            }
            // After a touch the sample dies away slowly unless it is frozen or still played.
            if (! frozen_ && mode_ < stretch && ! onset_.sounding()) loud_ *= decay_;
            body_ += soft_ * (loud_ - body_);
            mixer_.mix (l[i], r[i], wet * body_);
        }
    }

    std::array<Slot, kSlots> slot_;
    std::array<Window, kWindows> window_ {};
    std::array<dsp::DelayLine, 2> early_;
    std::array<dsp::Biquad, 2> guard_;
    Onset onset_;
    Pulse cycle_, hop_;
    Dice dice_ { 0x1F123BB5u };
    Mixer mixer_;
    Glide speed_, tune_;
    Pair before_;
    double hz_ = 32000.0, move_ = 0.25, period_ = 24000.0, blur_ = 0.0, decay_ = 1.0, phase_ = 0.0, body_ = 0.0, loud_ = 0.0, soft_ = 0.01, since_ = 0.0;
    int mode_ = 0, way_ = 0, frames_ = 8000, now_ = 0, into_ = -1, ready_ = -1;
    bool frozen_ = false;
};
} // namespace

void addTouchSampler (Registry& r)
{
    EffectInfo i;
    i.id = "grain.touchsampler"; i.name = "Touch Sampler";
    i.reference = "Cooper FX Outward V2";
    i.note = "Each touch, each cycle or the end of the last sample catches a new one, which is stretched, chopped, stuttered or frozen; its clock is a control. "
             "Our own design after the published modes and controls, whose knobs share functions on the original and stand apart here.";
    i.params = {
        timeParam ("size", "Sample Size", 20.0, 1000.0, 260.0), percentParam ("movement", "Movement", 30.0, 0.0, 200.0),
        ParamSpec { "pitch", "Pitch", Unit::semitones, -24.0f, 24.0f, 0.0f }, percentParam ("sense", "Sensitivity", 60.0),
        hertzParam ("rate", "Rate", 0.1, 20.0, 3.0, 0.35, true), mixParam (50.0),
        choiceParam ("mode", "Mode", { "Smooth Touch", "Chopped Touch", "Smooth Cycle", "Chopped Cycle", "Still", "Stutter", "Stretch", "Stretch Tape" }, 1),
        switchParam ("freeze", "Freeze", false), hertzParam ("clock", "Clock", 10000.0, 60000.0, 32000.0, 0.6),
        choiceParam ("direction", "Direction", { "Forward", "Reverse", "Back and Forth" }, 0), percentParam ("smear", "Smear", 30.0),
        ParamSpec { "fade", "Fade", Unit::seconds, 0.1f, 10.0f, 2.0f, 0.5f }, levelParam(), noteParam(),
    };
    addGrain<TouchSampler> (r, i);
}
} // namespace mr::grain
