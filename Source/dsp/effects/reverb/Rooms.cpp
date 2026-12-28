// Nine enclosed spaces. The first reflections are worked out from the walls of a room,
// each block has a room of its own, and the tail behind them is built in another way
// in each: scattering walls, a ring, lines with all-passes, two groups of lines that
// exchange energy.
#include "HallSets.h"
#include "Sections.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

double longestDecay (const Curve& c) noexcept { return c.mid * std::max ({ 1.0, c.low, c.high }); }

// --- Off Mic ----------------------------------------------------------------------------------
// A pair of microphones 1.2 m apart and well away from the source, in a treated live
// room. Nearly everything is in the first 30 ms; a ring of six sections adds a trace of
// a tail that grows with the square root of the time.
class OffMic : public ReverbBlock
{
public:
    enum { timeP, levelP, toneP, densityP, predelayP, depthP, rateP, restP };
    using ReverbBlock::ReverbBlock;
    static constexpr Room kRoom { { 9.4, 7.2, 4.1 }, { 2.6, 3.1, 1.0 }, { { { 6.1, 3.0, 1.8 }, { 6.1, 4.2, 1.8 } } },
        { surface::panel, surface::gypsum, surface::mixed (surface::gypsum, surface::acousticTile, 0.4), surface::mixed (surface::panel, surface::acousticTile, 0.4),
          surface::wood, surface::mixed (surface::gypsum, surface::acousticTile, 0.5) } };
    static constexpr DiffuserSet<2> kEntry { { 97, 149 }, { 0.6, 0.6 } };
    static constexpr RingSet<6> kRing { { 113, 179, 139, 227, 163, 197 }, { 347, 283, 401, 331, 439, 373 }, { 821, 1109, 967, 1399, 919, 1249 }, 0.6 };
    static constexpr Curve kCurve { 0.6, 1.0, 200.0, 0.7, 6000.0 };

protected:
    void build() override
    {
        section_.prepare (fs_);
        walls_.prepare (fs_, kRoom, 16, 9000.0);
        far_.set (fs_, 12000.0); thin_.set (fs_, 120.0);        // 1.6 dB at 8 kHz, and the bass a distant microphone lacks
        diffuser_.prepare (fs_, kEntry);
        ring_.prepare (fs_, kRing, 3.0, kSwayMs);
        ring_.delay.moving ({ 1, 4 });
        turn_.prepare (fs_); depth_.prepare (fs_, 60.0);
    }
    void clear() noexcept override { section_.clear(); walls_.clear(); far_.clear(); thin_.clear(); diffuser_.reset(); ring_.reset(); turn_.reset(); }
    void settings (bool now) noexcept override
    {
        section_.set (*this, { toneP, predelayP, restP }, now);
        levels (0.01 * value (restP + StudioSection::direct), 0.01 * value (levelP));
        const double dense = densityOf (value (densityP), 1, 10, 6);
        diffuser_.density (kEntry, dense, now); ring_.gain (denser (0.2, kRing.gain, dense), now);
        turn_.rate (value (rateP));
        depth_.set (0.01 * value (depthP) * kSwayMs * 0.001 * fs_); if (now) depth_.snap();
        curve_ = kCurve; curve_.mid = value (timeP);
        curve_.low = StudioSection::damped (curve_.low, value (restP + StudioSection::lowdamp));
        curve_.high = StudioSection::damped (curve_.high, value (restP + StudioSection::highdamp));
        trails (isOn (restP + StudioSection::carry), longestDecay (curve_) + 0.001 * value (predelayP) + 0.05);
        due_ = true;
        if (now) design (true);
    }
    void tick() noexcept override
    {
        section_.tick(); diffuser_.tick(); ring_.tick(); turn_.tick(); depth_.tick();
        ring_.delay.sway (1, depth_.end() * (float) turn_.at()); ring_.delay.sway (4, -depth_.end() * (float) turn_.at());
        if (due_ && ! ring_.busy() && ! diffuser_.busy()) design (false);
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float xl[kGrid], xr[kGrid];
        section_.in (l, r, xl, xr, n);
        const float* const in[2] { xl, xr }; float* const out[2] { outL, outR };
        walls_.process (in, out, n, kWallLevel);
        for (int i = 0; i < n; ++i)
        {
            alignas (32) float to[8] {}, e[8];
            float a = xl[i], b = xr[i];
            diffuser_.process (a, b);
            ringIn<6> (to, a, b);
            ring_.process (to, e);
            ringOut<6> (ring_, e, a, b);
            outL[i] = thin_.high (0, far_.low (0, outL[i])) + kTailLevel * a;
            outR[i] = thin_.high (1, far_.low (1, outR[i])) + kTailLevel * b;
        }
        section_.out (outL, outR, n);
    }

private:
    static constexpr double kSwayMs = 0.3;
    static constexpr float kWallLevel = 1.11f, kTailLevel = 0.446f;
    void design (bool now) noexcept
    {
        due_ = false;
        const Plan plan (curve_, fs_, kRing.size (curve_.mid, kCurve.mid)), whole (curve_, fs_, std::min (1.0, plan.scale));
        Primes primes;
        diffuser_.design (kEntry, whole, primes, now);
        ring_.design (kRing, plan, primes, now, depth_.goal());
        walls_.fade (curve_, kCurve);
        for (int b = 0; b < kBands; ++b) show (b, ring_.balance().decay (b));
    }
    StudioSection section_;
    Reflections walls_;
    Corner far_, thin_;
    Diffuser<2> diffuser_;
    Ring<6> ring_;
    Turn turn_;
    Glide depth_;
    Curve curve_;
    bool due_ = false;
};

} // namespace

void addOffMic (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.off-mic"; i.name = "Off Mic"; i.reference = "BOSS GT-1000 and GX-100 AMBIENCE, GX-100 STUDIO";
    i.note = "The original algorithm is closed. Follows its controls, ranges and description of a distant microphone. The room, the two microphone places and the laws behind the knobs are our own.";
    i.params = { knob::time (0.8f), effectLevel (40), tone(), density (6), preDelay (200, 0), modDepth (0), modRate() };
    studioRest (i.params);
    addBlock<OffMic> (r, i);
}
} // namespace mr::reverb
