// Eight fixed resonators whose levels are played by a step sequencer.
#include "FilterBlock.h"
#include "LoomCircuit.h"
#include "MotionDsp.h"
#include "../../core/CircuitEffect.h"       // kFullScaleVolts

namespace mr::filter
{
namespace
{
class ResonatorBank : public FilterBlock
{
public:
    enum Param { rateHz, pattern, envelope, mix, drive, voicing, band1, lfoOn = band1 + kBells, lfoRate, level, spread, direction };
    explicit ResonatorBank (const EffectInfo& i) : FilterBlock (i, kOver) { glide (rateHz, 0.0); glide (pattern, 0.0); glide (lfoRate, 0.0); }
    double tailSeconds() const noexcept override { return 0.2; }

protected:
    static constexpr int kOver = 2, kSteps = 16;

    void start() override
    {
        for (auto& s : side_) for (auto& b : s.bells) b.prepare (rate() * kOver);
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { s.up.reset(); s.down.reset(); for (auto& b : s.bells) b.reset(); }
        low_.reset();
        clock_.prepare (tickRate()); lfo_.prepare (tickRate());
        step_ = 0;
        for (auto& v : voices_) v = {};
        begin();
    }
    void follow() noexcept override {}
    bool paired() const noexcept override { return false; }         // odd bands left, even bands right, as far as Spread says
    Blend blend() const noexcept override { return { dsp::dbToGain (value (level)), 0.0 }; }

    void control() noexcept override
    {
        for (int k = 0; k < kCount; ++k) from_[k] = to_[k];
        // --- the sequencer. Pattern 1 holds every band open.
        clock_.setRate (value (rateHz));
        if (! fresh() && clock_.advance()) { step_ = (step_ + (selected (direction) == 0 ? 1 : kSteps - 1)) % kSteps; begin(); }
        const double sinceStep = value (rateHz) / tickRate();
        const bool still = (int) std::lround (value (pattern)) <= 1;
        const double open = still_.toward (still ? 1.0 : 0.0, 10.0, tickRate(), fresh());
        for (int b = 0; b < kBells; ++b)
        {
            const double played = play (voices_[b], sinceStep);
            to_[b] = value (band1 + b) / 100.0 * (played + (1.0 - played) * open);
        }
        // --- drive: the gains are not on the drawing. 0 dB at 3, up to 28 dB.
        to_[driven] = dsp::dbToGain (4.0 * (value (drive) - 3.0));
        to_[wet] = value (mix) / 100.0;
        to_[across] = 1.0 - value (spread) / 10.0;      // at 0 both sides carry all eight, like the original's mono jack
        // --- the bands. In the Bass voicing they land on their labels only with a standing
        // shift of 0.63; the oscillator moves the shift over its whole range.
        const double mids = to_[mid] = mids_.toward (selected (voicing) == 0 ? 1.0 : 0.0, 8.0, tickRate(), fresh());
        lfo_.setRate (value (lfoRate));
        if (! fresh()) lfo_.advance();
        const double rest = 0.63 * (1.0 - mids), shift = rest + (0.5 + 0.5 * lfo_.at() - rest) * swing_.toward (isOn (lfoOn) ? 1.0 : 0.0, 8.0, tickRate(), fresh());
        if (fresh() || shift != lastShift_ || mids != lastMids_)
        {
            for (int b = 0; b < kBells; ++b) side_[(size_t) (b & 1)].bells[(size_t) (b / 2)].aim (bellShape (b, mids, shift), fresh() ? 0 : kTick * kOver);
            const LowBand l = lowBand (shift);
            low_.set (rate() * kOver, l.hz);
            lowGain_ = l.gain;
            lastShift_ = shift; lastMids_ = mids;
        }
        if (fresh()) for (int k = 0; k < kCount; ++k) from_[k] = to_[k];
    }

    // The original has one input. Both sides pass the drive stage for the dry signal, and
    // their middle feeds the resonators, whose two halves are worked out here for both sides.
    void listen (const double* l, const double* r, int n) noexcept override
    {
        constexpr Rail supply {};
        const double* in[2] { l, r };
        for (int side = 0; side < 2; ++side)
            for (int i = 0; i < n; ++i)
            {
                double x[2];
                side_[(size_t) side].up.up (in[side][i] * kFullScaleVolts, x[0], x[1]);
                const double g = at (driven, i);
                for (int k = 0; k < 2; ++k) clean_[side][2 * i + k] = supply (g * x[k]);
            }
        for (int side = 0; side < 2; ++side)
            for (int i = 0; i < n; ++i)
            {
                const double lowShare = 1.0 - at (mid, i);
                for (int k = 0; k < 2; ++k)
                {
                    const double x = 0.5 * (clean_[0][2 * i + k] + clean_[1][2 * i + k]);
                    double sum = 0.0;
                    for (int b = 0; b < kBells / 2; ++b)
                    {
                        const int band = 2 * b + side;
                        double v = side_[(size_t) side].bells[(size_t) b].process (x);
                        if (band == 0) v += (lowGain_ * low_.low (x) - v) * lowShare;    // crosses over with the voicing
                        sum += at (band, i) * kPairVolts * std::tanh (v / kPairVolts);
                    }
                    rung_[side][2 * i + k] = sum;
                }
            }
    }
    void render (int side, const double*, double* out, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            double y[2];
            const double share = at (wet, i), other = at (across, i);
            for (int k = 0; k < 2; ++k)
            {
                const double dry = clean_[side][2 * i + k], rung = rung_[side][2 * i + k] + other * rung_[1 - side][2 * i + k];
                y[k] = dry + (kOutput * rung - dry) * share;
            }
            out[i] = side_[(size_t) side].down.down (y[0], y[1]) / kFullScaleVolts;
        }
    }

private:
    static constexpr double kOutput = 2.5;                  // of the resonators; ours

    // --- envelopes ----------------------------------------------------------------------
    // Rise and fall in steps, so that they stretch and shrink with the rate. Published:
    // choppy at 0, sharp with a fade at 2, even at 5, one step blending into the next at 6,
    // reversed from 8 on. The lengths are our own.
    struct Voice { double from = 0.0, top = 0.0, age = 1.0e9, now = 0.0; };
    struct Times { double rise, fall, round; };
    Times times() const noexcept
    {
        struct Point { double at, rise, fall, round; };
        static constexpr Point points[] { { 0.0, 0.02, 0.35, 0.0 }, { 2.0, 0.02, 1.8, 0.0 }, { 5.0, 0.5, 0.5, 1.0 }, { 6.0, 1.0, 1.0, 1.0 }, { 8.0, 0.9, 0.05, 1.0 }, { 10.0, 1.8, 0.02, 1.0 } };
        const double e = value (envelope);
        int k = 0; while (k < 4 && e > points[k + 1].at) ++k;
        const Point &a = points[k], &b = points[k + 1];
        const double t = (e - a.at) / (b.at - a.at), shortest = 0.003 * value (rateHz);       // never under 3 ms
        return { std::max (blendLog (a.rise, b.rise, t), shortest), std::max (blendLog (a.fall, b.fall, t), shortest), a.round + (b.round - a.round) * t };
    }
    double play (Voice& v, double steps) noexcept
    {
        const Times t = times();
        if (v.age < t.rise)
        {
            const double s = std::sin (0.5 * kPi * v.age / t.rise);
            v.now = v.from + (v.top - v.from) * s * s;
        }
        else
        {
            const double u = std::min ((v.age - t.rise) / t.fall, 1.0), c = std::cos (0.5 * kPi * u);
            v.now = v.top * ((1.0 - u) * (1.0 - u) * (1.0 - t.round) + c * c * t.round);
        }
        v.age += steps;
        return v.now;
    }
    // Our own patterns. One line per step, one digit per band from low to high: 0 to 9.
    void begin() noexcept
    {
        static const char* const patterns[11][kSteps] {
            { "90000000", "09000000", "00900000", "00090000", "00009000", "00000900", "00000090", "00000009", "00000090", "00000900", "00009000", "00090000", "00900000", "09000000", "90000000", "00000000" }, // up and back
            { "90000009", "00000000", "00900500", "00000000", "09000090", "00000000", "00095000", "00000000", "90000009", "00000000", "00050900", "00000000", "09000090", "00005000", "00090000", "00000500" }, // pairs from the edges
            { "99000000", "00000030", "00990000", "00000030", "00009900", "00000030", "00000099", "00000030", "99000000", "00000030", "00009900", "00000030", "00990000", "00000030", "00000099", "03030303" }, // bass and tick
            { "90900000", "00000000", "00000000", "09090000", "00000000", "00000000", "00909000", "00000000", "00000000", "00090900", "00000000", "00000000", "00009090", "00000000", "00000909", "00000000" }, // three against four
            { "90000000", "00005000", "03000000", "00000700", "00900000", "00000050", "00030000", "00000007", "00009000", "50000000", "00000300", "07000000", "00000090", "00500000", "00000003", "00070000" }, // drops
            { "99999999", "00000000", "00000000", "55500000", "00000000", "00000000", "00055500", "00000000", "99999999", "00000000", "55500000", "00000000", "00055500", "00000000", "00000555", "00000000" }, // chords
            { "90000900", "90000000", "00090000", "00090009", "09000000", "09000090", "00009000", "00909000", "90000900", "00000000", "00090009", "00090000", "09000090", "00000000", "00909000", "00009000" }, // two hands
            { "00000009", "00000090", "00000900", "00009000", "00090000", "00900000", "09000000", "90000000", "00000009", "00000900", "00090000", "09000000", "00000090", "00009000", "00900000", "90000000" }, // falling
            { "90000000", "95000000", "39500000", "03950000", "00395000", "00039500", "00003950", "00000395", "00000039", "00000059", "00000593", "00005930", "00059300", "00593000", "05930000", "59300000" }, // wave
            { "90909090", "00000000", "09090909", "00000000", "90909090", "00000000", "09090909", "03030303", "90909090", "00000000", "09090909", "00000000", "90909090", "30303030", "09090909", "00000000" }, // left and right
            { "90005000", "00000009", "00700000", "00000000", "09000600", "00000000", "00000070", "50000000", "00090000", "00000900", "00000000", "70005000", "00900000", "00000006", "09000000", "00007000" }, // wandering
        };
        const int which = std::clamp ((int) std::lround (value (pattern)) - 2, 0, 10);
        for (int b = 0; b < kBells; ++b)
            if (const int accent = patterns[which][step_][b] - '0'; accent > 0) { Voice& v = voices_[b]; v.from = v.now; v.top = accent / 9.0; v.age = 0.0; }
    }

    enum { driven = kBells, wet, mid, across, kCount };         // after the eight levels
    double at (int k, int i) const noexcept { return from_[k] + (to_[k] - from_[k]) * (place() + i + 1) / kTick; }

    struct Side { dsp::HalfBand<12> up { 0.02 }, down { 0.02 }; std::array<SweptFilter, kBells / 2> bells; };
    std::array<Side, 2> side_;
    dsp::OnePole low_;                                  // the first band in the Bass voicing
    double clean_[2][2 * kTick] {}, rung_[2][2 * kTick] {}; // behind the drive stage; odd and even bands
    double from_[kCount] {}, to_[kCount] {};
    Voice voices_[kBells];
    StepClock clock_;
    dsp::Lfo lfo_;
    Ease still_, mids_, swing_;
    double lastShift_ = -1.0, lastMids_ = -1.0, lowGain_ = 0.0;
    int step_ = 0;
};
} // namespace

void addResonatorBank (Registry& r)
{
    EffectInfo i;
    i.id = "filter.resonator-bank"; i.name = "Eight Bell Loom"; i.category = "Filter"; i.reference = "Moog Moogerfooger MF-105M MIDI MuRF";
    i.method = Method::circuit;
    i.note = "The eight resonators, both voicings, the shift by pulse width and the limiting of the level stages come from the values of the drawing. The gain of the drive stage, the resistance of the switches, "
             "the envelope lengths and the output level are not on it and are our own, and so are all step patterns. The input is one channel, as in the original; Pattern 1 stands still. Spread and Direction are controls of its digital namesake.";
    const ParamSpec pattern { "pattern", "Pattern", Unit::none, 1.0f, 12.0f, 2.0f, 1.0f, {}, false };   // whole numbers
    i.params = { logDial ("rate", "Rate", Unit::hertz, 0.5f, 20.0f, 4.5f, true), pattern, knob ("envelope", "Envelope", 2.0f), percent ("mix", "Mix", 100.0f), knob ("drive", "Drive", 3.0f), choice ("voicing", "Voicing", { "Mids", "Bass" }, 0) };
    for (int b = 1; b <= kBells; ++b) i.params.push_back (percent ("band" + std::to_string (b), "Band " + std::to_string (b), 100.0f));
    i.params.push_back (toggle ("lfo", "Shift LFO", false));
    i.params.push_back (logDial ("lfoRate", "Shift Rate", Unit::hertz, 0.08f, 20.0f, 0.5f, true));
    i.params.push_back (decibels ("level", "Level", -24.0f, 12.0f, 3.0f));
    i.params.push_back (knob ("spread", "Spread", 10.0f));
    i.params.push_back (choice ("direction", "Direction", { "Forward", "Backward" }, 0));
    addBlock<ResonatorBank> (r, i);
}
} // namespace mr::filter
