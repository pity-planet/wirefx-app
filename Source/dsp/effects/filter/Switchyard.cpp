// A rack filter for loops and instruments, whole: distortion, filter with one or two pairs of poles, and an oscillator that also is an
// envelope and a detector. The filter is a state variable loop of two transconductance integrators that run out of current when they
// are pushed, with diodes across the resonance; both stand inside the loop, so a hot signal opens it less and a whistle finds its own level.
#include "../../core/CircuitEffect.h"
#include "../drive/Linear.h"
#include "../drive/Voice.h"
#include "FilterBlock.h"

namespace mr::filter
{
namespace
{
constexpr double kVolts = kFullScaleVolts;

// One pair of poles. g1 and g2 fall as the two integrators get near what they can carry.
struct Pair
{
    double first = 0.0, second = 0.0, high = 0.0, band = 0.0;
    struct Out { double low, band, high; };
    static double carried (double v) noexcept { const double x = v / 2.4, a = 1.0 + x * x; return 1.0 / std::sqrt (a); }
    Out process (double x, double g, double damping) noexcept
    {
        const double g1 = g * carried (high), g2 = g * carried (band), k = damping + 0.12 * band * band / (1.0 + 0.05 * band * band);
        const double b = (g1 * (x - second) + first) / (1.0 + g1 * (k + g2)), low = g2 * b + second, h = x - k * b - low;
        first += 2.0 * g1 * h; second += 2.0 * g2 * b; high = h; band = b;
        return { low, b, h };
    }
};

class Switchyard final : public FilterBlock
{
public:
    enum Param { buzz, trim, buzzOn, frequency, type, resonance, fourPoles, filterOn, waveform, speed, division, depth, single, mix, level };
    explicit Switchyard (const EffectInfo& i) : FilterBlock (i, 2) { glide (frequency, 15.0); }
    double tailSeconds() const noexcept override { return 0.05 + ringSeconds (std::max (20.0, target (frequency)), 1.0 / std::max (0.02, damping (target (resonance)))); }

protected:
    static double damping (double knob) noexcept { const double r = 0.1 * knob; return 1.8 * std::pow (1.0 - r, 1.7) - 0.03 * r * r * r * r * r * r; }
    void start() override
    {
        // The distortion: a pair of diodes against one, behind as much gain as the knob asks for.
        curve_.set ([] (double v) { const double top = v > 0.0 ? 1.0 : 0.62; const double x = v / top; return top * x / std::pow (1.0 + std::pow (std::abs (x), 2.6), 1.0 / 2.6); }, 60.0);
        for (auto& s : side_) { s.over.setFactor (2); s.lows.set (2.0 * rate(), 90.0); s.highs.set (2.0 * rate(), 9000.0); }
        soft_ = 1.0 - std::exp (-1.0 / (0.00025 * rate())); rises_ = 1.0 - std::exp (-1.0 / (0.003 * rate())); falls_ = 1.0 - std::exp (-1.0 / (0.14 * rate())); quick_ = 1.0 - std::exp (-1.0 / (0.001 * rate())); slow_ = 1.0 - std::exp (-1.0 / (0.05 * rate()));
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { s.over.reset(); s.lows.reset(); s.highs.reset(); s.pair[0] = s.pair[1] = s.soft = {}; s.memory = curve_.rest(); }
        phase_ = 0.0; left_ = 0.0; smooth_ = 0.0; loud_ = fast_ = slowly_ = 0.0; held_ = 0.0; noise_ = dsp::Noise (0x51F15EEDu); wait_ = 0; for (int i = 0; i < kTick; ++i) sweep_[i] = mono_[i] = 0.0;
    }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return mixAndLevel (mix, level); }
    void control() noexcept override
    {
        static constexpr double parts[] { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 2.0, 4.0 }; const double way = fresh() ? 1.0 : 1.0 - std::exp (-1000.0 / (6.0 * tickRate()));
        rate_ = value (speed) * parts[selected (division)] / rate(); times_ = 1.0 / parts[selected (division)]; if (isOn (single)) rate_ = value (speed) / rate();
        const auto move = [&] (Step& s, double to) { s.from = fresh() ? to : s.to; s.to = fresh() ? to : s.to + way * (to - s.to); };
        for (int i = 0; i < 4; ++i) move (shape_[i], selected (type) == i ? 1.0 : 0.0);
        move (dirty_, isOn (buzzOn) ? 1.0 : 0.0); move (open_, isOn (filterOn) ? 1.0 : 0.0); move (four_, isOn (fourPoles) ? 1.0 : 0.0);
        move (gain_, std::pow (10.0, 0.24 * value (buzz)) * 1.3); move (out_, std::pow (0.2 * value (trim), 2.2) * 0.55); move (tame_, damping (value (resonance)));
        move (tune_, std::log2 (value (frequency))); move (reach_, 0.6 * value (depth)); if (! isOn (single)) left_ = 0.0;
    }
    // The oscillator is one for both sides and moves with every sample: at 100 Hz it is a tone by itself.
    void listen (const double* left, const double* right, int n) noexcept override
    {
        const int wave = selected (waveform); const bool once = isOn (single) && wave != 5;
        for (int i = 0; i < n; ++i)
        {
            const double in = std::max (std::abs (left[i]), std::abs (right[i])), t = (place() + i + 1.0) / kTick; loud_ += (in > loud_ ? rises_ : falls_) * (in - loud_);
            // Single Shot begins with a note that is played; the original is triggered by a button or by MIDI.
            fast_ += quick_ * (in - fast_); slowly_ += slow_ * (in - slowly_); if (wait_ > 0) --wait_; if (once && wait_ == 0 && fast_ > 0.004 && fast_ > 2.2 * slowly_) { left_ = times_; phase_ = 0.0; wait_ = (int) (0.08 * rate()); }
            double w = 0.0; const bool runs = ! once || left_ > 0.0;
            switch (wave) { case 0: w = 2.0 * phase_ - 1.0; break; case 1: w = 1.0 - 2.0 * phase_; break; case 2: w = phase_ < 0.5 ? 4.0 * phase_ - 1.0 : 3.0 - 4.0 * phase_; break; case 3: w = phase_ < 0.5 ? 1.0 : -1.0; break; case 4: w = held_; break; default: w = std::min (1.6, 6.0 * loud_); break; }
            if (once) w = runs ? 0.6 * (w + 1.0) : 0.0;
            if (runs) { phase_ += rate_; if (once) left_ -= rate_; if (phase_ >= 1.0) { phase_ -= std::floor (phase_); held_ = noise_.next(); } }
            smooth_ += soft_ * (w - smooth_); sweep_[(place() + i) % kTick] = smooth_ * reach_.at (t); mono_[(place() + i) % kTick] = 0.5 * (left[i] + right[i]);
        }
    }
    void render (int index, const double* in, double* out, int n) noexcept override
    {
        auto& s = side_[(size_t) index]; const double top = 0.45 * 2.0 * rate();
        for (int i = 0; i < n; ++i)
        {
            const int at = (place() + i) % kTick; const double t = (at + 1.0) / kTick, dirty = dirty_.at (t), open = open_.at (t), four = four_.at (t);
            // Four poles are mono: both sides are added in front of them.
            const double x = kVolts * (in[i] + four * open * (mono_[at] - in[i])), hz = std::clamp (drive::quickExp (0.6931471805599453 * (tune_.at (t) + sweep_[at])), 8.0, top), a = kPi * hz / (2.0 * rate()), aa = a * a;
            const double g = a * (15.0 - aa) / (15.0 - 6.0 * aa), k = tame_.at (t), gain = gain_.at (t), trims = out_.at (t), low = shape_[0].at (t), high = shape_[1].at (t), band = shape_[2].at (t), notch = shape_[3].at (t);
            out[i] = s.over.process (x, [&] (double v)
            {
                if (dirty > 1.0e-4) { const double y = s.highs.low (curve_.process (s.memory, std::clamp (gain * s.lows.high (v), -59.0, 59.0))); v += dirty * (trims * y - v); }
                if (open < 1.0e-4) return v;
                const auto pick = [&] (const Pair::Out& o) { return low * o.low + high * o.high + 1.2 * band * o.band + notch * (o.low + o.high); };
                double y = pick (s.pair[0].process (v, g, k));
                // The first pair keeps the flat shape of a Butterworth when there are two; the second one rings.
                if (four > 1.0e-4) y += four * (pick (s.pair[1].process (pick (s.soft.process (v, g, 1.3)), g, k)) - y);
                return v + open * (y - v);
            }) / kVolts;
        }
    }

private:
    struct Step { double from = 0.0, to = 0.0; double at (double t) const noexcept { return from + (to - from) * t; } };
    struct Side { dsp::Oversampler over; dsp::OnePole lows, highs; Pair pair[2], soft; drive::Curve::Memory memory; };
    std::array<Side, 2> side_; drive::Curve curve_; Step shape_[4], dirty_, open_, four_, gain_, out_, tame_, tune_, reach_;
    double sweep_[kTick] {}, mono_[kTick] {}, phase_ = 0.0, left_ = 0.0, rate_ = 0.0, times_ = 1.0, smooth_ = 0.0, soft_ = 1.0, loud_ = 0.0, rises_ = 1.0, falls_ = 1.0, fast_ = 0.0, slowly_ = 0.0, quick_ = 1.0, slow_ = 1.0, held_ = 0.0; int wait_ = 0; dsp::Noise noise_ { 0x51F15EEDu };
};
} // namespace

void addSwitchyard (Registry& r)
{
    EffectInfo i; i.id = "filter.switchyard"; i.name = "Switchyard Filter"; i.category = "Filter"; i.reference = "Electrix Filter Factory"; i.method = Method::behavioural;
    i.note = "The whole unit from its manual: Buzz with Trim in front, the filter from 10 Hz to 40 kHz as low-pass, high-pass, band-pass or notch, two poles for each side or four for both sides added together, resonance up to a whistle, the oscillator from 0.1 to 100 Hz with six shapes of which one follows the playing, divisions and Single Shot, and the mix over everything. "
             "No drawing was found, so the inside is ours: a loop of two transconductance integrators that run out of current, diodes across the resonance, a lopsided pair of diodes for Buzz. Sweep of up to six octaves, times of the follower and that Single Shot starts with a played note (there it is a button) are ours too. The three buttons that switch as long as they are held, tap tempo and the phono input are left out; Speed can follow the tempo.";
    i.params = { knob ("buzz", "Buzz", 3.0f), knob ("trim", "Trim", 4.0f), toggle ("buzz-on", "Buzz Engage", false), logDial ("frequency", "Frequency", Unit::hertz, 10.0f, 40000.0f, 900.0f), choice ("type", "Filter Type", { "Low Pass", "High Pass", "Band Pass", "Notch" }, 0), knob ("resonance", "Resonance", 5.0f),
                 toggle ("four-poles", "4 Pole Mono", false), toggle ("filter-on", "Filter Engage", true), choice ("waveform", "Waveform", { "Sawtooth", "Inverse Sawtooth", "Triangle", "Square", "Random", "Envelope Follow" }, 2), logDial ("speed", "Speed", Unit::hertz, 0.1f, 100.0f, 0.5f, true),
                 choice ("division", "Division", { "1:1", "2:1", "3:1", "4:1", "6:1", "1:2", "1:4" }, 0), knob ("depth", "Depth", 2.5f), toggle ("single", "Single Shot", false), percent ("mix", "Effect Mix", 100.0f), decibels ("level", "Level (added)", -24.0f, 12.0f, 0.0f) };
    addBlock<Switchyard> (r, i);
}
} // namespace mr::filter
