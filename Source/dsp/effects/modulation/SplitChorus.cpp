// A chorus for everything below a crossover and another one for everything above it.
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
class SplitChorus : public ModEffect
{
public:
    enum Param { xover, lowRate, lowDepth, highRate, highDepth, direct, lowPre, highPre, lowLevel, highLevel, level, lowNote, highNote };
    explicit SplitChorus (const EffectInfo& i) : ModEffect (i, 1) {}
    double tailSeconds() const noexcept override { return 0.1; }

private:
    void build() override
    {
        for (auto& b : band_) { b.turn.prepare (fs()); b.sway.prepare (fs()); for (auto& line : b.line) line.prepare ((int) (0.06 * fs())); }
        for (auto& s : split_) s.prepare (fs());
    }
    void clear() noexcept override
    {
        for (auto& b : band_) { b.turn.reset(); b.sway.snap(); for (auto& line : b.line) line.reset(); }
        for (auto& s : split_) s.reset();
    }
    void dials() noexcept override
    {
        static constexpr int dial[2][5] { { lowRate, lowDepth, lowPre, lowLevel, lowNote }, { highRate, highDepth, highPre, highLevel, highNote } };
        for (size_t b = 0; b < 2; ++b)
        {
            Band& e = band_[b];
            const double hz = sweepHz (dial[b][4], value (dial[b][0]), 0.05, 20.0);
            e.turn.setHz (hz);
            e.sway.set (value (dial[b][2]), chorusWidthMs (hz, value (dial[b][1]) / 100.0));
            to (e.level, value (dial[b][3]) / 100.0);
        }
        for (auto& s : split_) s.set (value (xover));
        to (direct_, value (direct) / 100.0); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (band_[0].turn, lowNote, n); followSong (band_[1].turn, highNote, n); }
    void frame (double& l, double& r) noexcept override
    {
        const auto left = split_[0].process (l), right = split_[1].process (r);
        const double in[2][2] { { left.low, right.low }, { left.high, right.high } };
        double wet[2] { 0.0, 0.0 };
        for (size_t b = 0; b < 2; ++b)
        {
            Band& e = band_[b];
            e.sway.step();
            const double gain = e.level.next(), u = sine (e.turn.at());
            for (size_t s = 0; s < 2; ++s)
            {
                e.line[s].push (in[b][s]);
                wet[s] += gain * e.line[s].read (0.001 * fs() * e.sway.at (s == 0 ? u : -u));
            }
            e.turn.advance();
        }
        const double out = level_.next(), dry = direct_.next();
        l = out * (dry * l + wet[0]);
        r = out * (dry * r + wet[1]);
    }

    struct Band { Phase turn; Sway sway; Ramp level; std::array<dsp::DelayLine, 2> line; };
    std::array<Band, 2> band_;
    std::array<BandSplit, 2> split_;
    Ramp direct_, level_;
};
} // namespace

void addSplitChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.split-chorus";
    i.name = "Split Chorus";
    i.method = Method::behavioural;
    i.note = "Follows the published control list. The crossover of fourth order, sine sweeps in opposite phase left and right and the sweep width are choices. Level and the two Notes are additions.";
    i.params = {
        hertz ("xover", "Crossover", 100.0f, 4000.0f, 500.0f, 0.348f, false),
        hertz ("lowrate", "Low Rate", 0.05f, 10.0f, 0.5f, 0.255f, true),
        percent ("lowdepth", "Low Depth", 30.0f),
        hertz ("highrate", "High Rate", 0.05f, 10.0f, 0.9f, 0.255f, true),
        percent ("highdepth", "High Depth", 55.0f),
        percent ("direct", "Direct Mix", 100.0f),
        timeMs ("lowpre", "Low Pre-delay", 40.0f, 6.0f),
        timeMs ("highpre", "High Pre-delay", 40.0f, 3.0f),
        percent ("lowlevel", "Low Level", 70.0f),
        percent ("highlevel", "High Level", 80.0f),
        decibels ("level", "Level", -12.0f, 12.0f, -2.0f),
        note ("lownote", "Low Note"),
        note ("highnote", "High Note"),
    };
    addBlock<SplitChorus> (r, i);
}
} // namespace mr::modulation
