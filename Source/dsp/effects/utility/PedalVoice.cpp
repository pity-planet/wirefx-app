// Vowels under a pedal: five resonances that move from one vowel to another.
#include "UtilityDsp.h"

namespace mr::utility
{
namespace
{
constexpr size_t kFormants = 5;

// Formants of sung vowels: centre in Hz, level in dB, bandwidth in Hz. `makeUp`
// brings a guitar-like spectrum back to the level of the input, in dB.
struct Sung { double hz[kFormants], db[kFormants], width[kFormants], makeUp; };

constexpr Sung kSung[2][5] {
    {   // bass: A E I O U
        { { 600, 1040, 2250, 2450, 2750 }, { 0,  -7,  -9,  -9, -20 }, { 60, 70, 110, 120, 130 }, 12.3 },
        { { 400, 1620, 2400, 2800, 3100 }, { 0, -12,  -9, -12, -18 }, { 40, 80, 100, 120, 120 }, 10.4 },
        { { 250, 1750, 2600, 3050, 3340 }, { 0, -30, -16, -22, -28 }, { 60, 90, 100, 120, 120 },  5.6 },
        { { 400,  750, 2400, 2600, 2900 }, { 0, -11, -21, -20, -40 }, { 40, 80, 100, 120, 120 }, 10.4 },
        { { 350,  600, 2400, 2675, 2950 }, { 0, -20, -32, -28, -36 }, { 40, 80, 100, 120, 120 },  9.5 },
    },
    {   // tenor
        { { 650, 1080, 2650, 2900, 3250 }, { 0,  -6,  -7,  -8, -22 }, { 80, 90, 120, 130, 140 }, 11.9 },
        { { 400, 1700, 2600, 3200, 3580 }, { 0, -14, -12, -14, -20 }, { 70, 80, 100, 120, 120 },  8.2 },
        { { 290, 1870, 2800, 3250, 3540 }, { 0, -15, -18, -20, -30 }, { 40, 90, 100, 120, 120 },  8.1 },
        { { 400,  800, 2600, 2800, 3000 }, { 0, -10, -12, -12, -26 }, { 70, 80, 100, 130, 135 },  8.2 },
        { { 350,  600, 2700, 2900, 3300 }, { 0, -20, -17, -14, -26 }, { 40, 60, 100, 120, 120 },  9.4 },
    },
};

class VowelTreadle : public ParamBlock
{
public:
    enum Param { pedal, from, to, focus, mix, level, voice };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const double slow = fs / kControlStep;
        for (auto& end : ends_) for (auto& g : end) g.prepare (slow, 15.0);
        pedal_.prepare (slow, 15.0); narrow_.prepare (slow, 15.0);
        mix_.prepare (fs, 10.0); level_.prepare (fs, 10.0);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        for (auto& end : ends_) for (auto& g : end) g.snap();
        pedal_.snap(); narrow_.snap(); mix_.snap(); level_.snap();
        for (auto& c : channels_) for (auto& f : c) f.reset();
        clock_ = 0;
        tune();
        for (size_t k = 0; k < kFormants; ++k) gain_[k] = goal_[k];
    }

    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (clock_ == 0) step();
            clock_ = (clock_ + 1) % kControlStep;
            double l = 0.0, r = 0.0;
            const double inL = b.left[i], inR = b.right[i];
            for (size_t k = 0; k < kFormants; ++k)
            {
                gain_[k] += slope_[k];
                l += gain_[k] * channels_[0][k].process (inL).band;
                r += gain_[k] * channels_[1][k].process (inR).band;
            }
            const double m = mix_.next(), g = level_.next();
            b.left[i] = (float) (g * (inL + m * (l - inL)));
            b.right[i] = (float) (g * (inR + m * (r - inR)));
        }
    }

    // The narrowest resonance, until it has fallen by 60 dB.
    double tailSeconds() const noexcept override { return value (mix) > 0.0 ? 6.91 / (kPi * 40.0 * widthFactor()) : 0.0; }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case pedal: pedal_.set (0.01 * value (pedal)); break;
            case from:  aim (0, choice (from)); break;
            case to:    aim (1, choice (to)); break;
            case focus: narrow_.set (std::log (widthFactor())); break;
            case mix:   mix_.set (0.01 * value (mix)); break;
            case level: level_.set (dsp::dbToGain (value (level))); break;
            default:    aim (0, choice (from)); aim (1, choice (to)); break;
        }
    }

private:
    // Per vowel: five centres (log Hz), five levels (dB), five bandwidths (log Hz), make-up (dB).
    using Vowel = std::array<Glide, 3 * kFormants + 1>;

    double widthFactor() const noexcept { return 4.0 * std::exp2 (-0.02 * value (focus)); } // 4, 2, 1 at 0, 50, 100

    void aim (size_t end, int vowel) noexcept
    {
        const Sung& s = kSung[choice (voice)][vowel];
        for (size_t k = 0; k < kFormants; ++k)
        {
            ends_[end][k].set (std::log (s.hz[k]));
            ends_[end][kFormants + k].set (s.db[k]);
            ends_[end][2 * kFormants + k].set (std::log (s.width[k]));
        }
        ends_[end][3 * kFormants].set (s.makeUp);
    }

    void step() noexcept
    {
        bool moved = pedal_.moving() || narrow_.moving();
        pedal_.next(); narrow_.next();
        for (auto& end : ends_) for (auto& g : end) if (g.moving()) { g.next(); moved = true; }
        if (moved) tune();
        for (size_t k = 0; k < kFormants; ++k)
        {
            slope_[k] = moved || gain_[k] != goal_[k] ? (goal_[k] - gain_[k]) / kControlStep : 0.0;
            if (std::abs (slope_[k]) < 1.0e-12) { slope_[k] = 0.0; gain_[k] = goal_[k]; }
        }
    }

    void tune() noexcept
    {
        const double p = pedal_.value(), wide = std::exp (narrow_.value());
        const auto between = [&] (size_t i) { return dsp::lerp (ends_[0][i].value(), ends_[1][i].value(), p); };
        const double makeUp = between (3 * kFormants);
        for (size_t k = 0; k < kFormants; ++k)
        {
            const double hz = std::exp (between (k)), q = hz / (wide * std::exp (between (2 * kFormants + k)));
            for (auto& c : channels_) c[k].set (fs_, hz, q);
            // Neighbours with opposite signs do not cancel each other in the gap between
            // them. The band output peaks at q, so it is divided by that.
            goal_[k] = ((k & 1) != 0 ? -1.0 : 1.0) * dsp::dbToGain (between (kFormants + k) + makeUp) / q;
        }
    }

    double fs_ = 48000.0;
    std::array<Vowel, 2> ends_;             // under the heel, under the toe
    Glide pedal_, narrow_, mix_, level_;
    std::array<std::array<dsp::Svf, kFormants>, 2> channels_;
    std::array<double, kFormants> gain_ {}, goal_ {}, slope_ {};
    int clock_ = 0;
};
} // namespace

void addVowelTreadle (Registry& r)
{
    const std::vector<std::string> vowels { "A", "E", "I", "O", "U" };
    EffectInfo i;
    i.id = "utility.pedal-voice";
    i.name = "Vowel Treadle";
    i.reference = "BOSS ME-90 pedal effect VOICE";
    i.method = Method::behavioural;
    i.note = "Bind Pedal to the expression pedal. The original publishes no parameters; the vowels come from general tables of sung formants.";
    i.params = {
        dial ("pedal", "Pedal", Unit::percent, 0.0f, 100.0f, 50.0f),
        choiceParam ("from", "Heel Vowel", vowels, 4),
        choiceParam ("to", "Toe Vowel", vowels, 0),
        dial ("focus", "Focus", Unit::percent, 0.0f, 100.0f, 50.0f),
        dial ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 100.0f),
        dial ("level", "Level", Unit::decibel, -20.0f, 12.0f, 0.0f),
        choiceParam ("voice", "Voice", { "Bass", "Tenor" }, 1),
    };
    addBlock<VowelTreadle> (r, i);
}
} // namespace mr::utility
