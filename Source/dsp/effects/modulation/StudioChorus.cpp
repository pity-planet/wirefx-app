// Clean chorus with two engines and four ways of placing them.
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
class StudioChorus : public ModEffect
{
public:
    enum Param { rateA, depthA, effectA, mode, preA, waveA, direct, lowA, highA, rateB, depthB, preB, effectB, waveB, lowB, highB, level, spread, notes };
    enum Mode { mono, split, stereo, dual };
    explicit StudioChorus (const EffectInfo& i) : ModEffect (i, 1) {}
    double tailSeconds() const noexcept override { return 0.1; }

private:
    void build() override
    {
        for (auto& e : engine_) { e.turn.prepare (fs()); e.sway.prepare (fs()); e.wave.prepare (fs()); }
        for (auto& s : side_) { s.band.prepare (fs()); s.line.prepare ((int) (0.06 * fs())); }
        over_.prepare (fs()); apart_.seconds (fs(), 0.05);
    }
    void clear() noexcept override
    {
        over_.snap (picked (mode)); apart_.snap (offset_);
        for (size_t e = 0; e < 2; ++e) { engine_[e].turn.reset(); engine_[e].sway.snap(); engine_[e].wave.snap (picked (e == 0 ? waveA : waveB)); }
        tune();
        for (auto& s : side_) { s.band.reset(); s.line.reset(); }
    }
    void dials() noexcept override
    {
        for (int e = 0; e < 2; ++e)
        {
            Engine& g = engine_[(size_t) e];
            const double hz = e == 0 ? sweepHz (notes, value (rateA), 0.05, 20.0) : value (rateB);
            g.turn.setHz (hz);
            g.sway.set (value (e == 0 ? preA : preB), chorusWidthMs (hz, value (e == 0 ? depthA : depthB) / 100.0));
            to (g.level, value (e == 0 ? effectA : effectB) / 100.0);
        }
        to (direct_, value (direct) / 100.0); to (level_, dsp::dbToGain (value (level)));
        offset_ = value (spread) / 360.0;
        tune();
    }
    // In Dual the right side has the filters of the second engine.
    void tune() noexcept
    {
        const bool two = over_.now() == dual;
        side_[0].band.set (value (lowA), value (highA));
        side_[1].band.set (value (two ? lowB : lowA), value (two ? highB : highA));
    }
    void beforeBlock (int n) noexcept override { followSong (engine_[0].turn, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        if (over_.step (picked (mode))) tune();
        const int now = over_.now();
        const double apart = apart_.next (offset_);
        const double both = 0.5 * (l + r), in[2] { now == mono || now == split ? both : l, now == mono || now == split ? both : r };
        double wetLevel[2];
        for (size_t e = 0; e < 2; ++e) { engine_[e].sway.step(); engine_[e].wave.step (picked (e == 0 ? waveA : waveB)); wetLevel[e] = engine_[e].level.next(); }
        double wet[2];
        for (size_t s = 0; s < 2; ++s)
        {
            Side& d = side_[s];
            d.line.push (d.band.process (in[s]));
            const size_t e = now == dual ? s : 0;
            const Engine& g = engine_[e];
            const double at = g.turn.at (s == 0 ? 0.0 : apart + (now == stereo ? 0.5 : 0.0));
            wet[s] = wetLevel[e] * d.line.read (0.001 * fs() * g.sway.at (g.wave (at)));
        }
        for (auto& e : engine_) e.turn.advance();
        const double out = level_.next() * over_.gain(), dry = direct_.next();
        l = out * (now == split ? dry * both : dry * l + wet[0]);
        r = out * (now == split ? wet[1] : dry * r + wet[1]);
    }

    struct Engine { Phase turn; Sway sway; Waver wave; Ramp level; };
    struct Side { WetBand band; dsp::DelayLine line; };
    std::array<Engine, 2> engine_;
    std::array<Side, 2> side_;
    Changeover over_;
    Lag apart_;
    Ramp direct_, level_;
    double offset_ = 0.0;
};
} // namespace

void addStudioChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.studio-chorus";
    i.name = "Studio Chorus";
    i.method = Method::behavioural;
    i.note = "Follows the published modes and controls of two digital units and a general-purpose digital chorus. Those give their dials as 0 to 100: the sweep of up to 7 ms, narrower at fast rates so that the pitch stays in hand, is a choice. "
             "Mono and Direct / Effect feed one voice with the sum of both sides. Depth 2, Level, Spread and Note are additions; Note sets Rate only, Rate 2 keeps its own dial.";
    i.params = {
        hertz ("rate", "Rate", 0.05f, 10.0f, 0.8f, 0.255f, true),
        percent ("depth", "Depth", 45.0f),
        percent ("effect", "Effect Level", 100.0f),
        choice ("mode", "Mode", { "Mono", "Direct / Effect", "Stereo", "Dual" }, 2),
        timeMs ("predelay", "Pre-delay", 40.0f, 4.0f),
        waveform ("wave", "Waveform", 1),
        percent ("direct", "Direct Level", 100.0f),
        hertz ("lowcut", "Low Cut", 20.0f, 800.0f, 20.0f, 0.348f, false),
        hertz ("highcut", "High Cut", 500.0f, 20000.0f, 20000.0f, 0.348f, false),
        hertz ("rate2", "Rate 2", 0.05f, 10.0f, 0.6f, 0.255f, true),
        percent ("depth2", "Depth 2", 45.0f),
        timeMs ("predelay2", "Pre-delay 2", 40.0f, 6.0f),
        percent ("effect2", "Effect Level 2", 100.0f),
        waveform ("wave2", "Waveform 2", 1),
        hertz ("lowcut2", "Low Cut 2", 20.0f, 800.0f, 20.0f, 0.348f, false),
        hertz ("highcut2", "High Cut 2", 500.0f, 20000.0f, 20000.0f, 0.348f, false),
        decibels ("level", "Level", -12.0f, 12.0f, -2.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<StudioChorus> (r, i);
}
} // namespace mr::modulation
