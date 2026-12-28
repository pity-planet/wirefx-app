// Vast Nave: three aisles beside each other, and in the middle one the walls sing.
//
//              +-> aisle: all-pass, all-pass, long delay, loss -+
//   in, spread +-> middle aisle: the same, with pitch shifters  +-> arches -> back, sides crossed
//              +-> aisle: all-pass, all-pass, long delay, loss -+
//
// Each aisle has a left and a right wall. The arches are a reflection between the three
// aisles, which neither makes nor takes energy. Only part of the middle aisle is shifted,
// never more than its losses leave room for. Four places along every wall are heard.
#include "Cells.h"
#include "Extras.h"
#include "PitchVoice.h"
#include "Sections.h"

namespace mr::reverb
{
namespace
{
using namespace knob;
using own::Line;
using own::Loss;

class VastNave : public ReverbBlock
{
public:
    enum { decayP, modP, mixP, lowP, vectorP, highP, predelayP, speedP, densityP, attackP, vectormixP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr int kAisles = 3;
    static constexpr double kFirst[kAisles][2] { { 23.7, 26.3 }, { 31.9, 29.3 }, { 37.1, 40.7 } }, kSecond[kAisles][2] { { 53.9, 50.3 }, { 61.3, 66.1 }, { 74.9, 71.3 } },
                            kLong[kAisles][2] { { 109.3, 116.9 }, { 142.7, 134.3 }, { 167.9, 176.3 } };
    static constexpr double kEntry[4][2] { { 5.3, 6.1 }, { 9.7, 8.9 }, { 15.1, 16.3 }, { 22.1, 20.9 } };

protected:
    void build() override
    {
        for (int a = 0; a < kAisles; ++a) for (int c = 0; c < 2; ++c) { first_[a][c].prepare (fs_, kFirst[a][c] + 8.0); second_[a][c].prepare (fs_, kSecond[a][c] + 8.0); long_[a][c].prepare (fs_, kLong[a][c] + 8.0); }
        for (int k = 0; k < 4; ++k) for (int c = 0; c < 2; ++c) entry_[k][c].prepare (fs_, kEntry[k][c] + 2.0);
        for (uint32_t c = 0; c < 2; ++c) voice_[c].prepare (fs_, { 2, 90.0, 9.0, 0.0 }, 2.0, 0x9A7Eu + c);
        thin_.set (fs_, 65.0); swell_.prepare (fs_); delay_.prepare (fs_, 500.0); shelf_.prepare (fs_, 250.0, 3200.0);
        for (auto* g : { &hand_, &sung_, &kept_, &shown_, &dense_, &depth_ }) g->prepare (fs_, 40.0);
    }
    void clear() noexcept override
    {
        for (int a = 0; a < kAisles; ++a) for (int c = 0; c < 2; ++c) { first_[a][c].clear(); second_[a][c].clear(); long_[a][c].clear(); loss_[a][c].clear(); }
        for (auto& k : entry_) for (auto& l : k) l.clear();
        for (auto& v : voice_) v.reset();
        thin_.clear(); swell_.clear(); delay_.clear(); shelf_.clear();
        for (int k = 0; k < 2 * kAisles; ++k) phase_[k] = std::fmod (0.381966 * k, 1.0);
        lay (true);
    }
    void settings (bool now) noexcept override
    {
        static constexpr double steps[6][2] { { 0.0, 0.0 }, { -12.0, -12.0 }, { -0.28, -0.17 }, { 0.17, 0.28 }, { 7.0, 7.0 }, { 12.0, 12.0 } };
        mix (value (mixP), LineSection::gain (value (levelP)));
        const double low = 0.01 * value (lowP), high = 0.01 * value (highP), decay = value (decayP), longest = decay * std::max (1.0, 0.4 + low);
        delay_.set (value (predelayP), now); shelf_.set (-4.0 + 8.0 * low, -4.0 + 9.0 * high, now);
        double mean = 0.0;
        for (int a = 0; a < kAisles; ++a) for (int c = 0; c < 2; ++c)
        {
            const double t = 0.001 * (kFirst[a][c] + kSecond[a][c] + kLong[a][c]); mean += t / (2 * kAisles);
            loss_[a][c].corners (fs_, 300.0, 2400.0 * std::pow (3.2, high)); loss_[a][c].set (t, decay, 0.4 + low, 0.12 + 0.6 * high);
        }
        for (int b = 0; b < kBands; ++b) show (b, loss_[1][0].decay (kBandHz[b], fs_, 0.001 * (kFirst[1][0] + kSecond[1][0] + kLong[1][0])));
        const int v = choice (vectorP); const bool wide = std::abs (steps[v][0]) > 1.0; const double part = v == 0 ? 0.0 : 0.01 * value (vectormixP);
        // An interval adds in power, a small slide can add in step: then the parts share one.
        const Return round = Return::of (0.72 * part, 0.0, steps[v][0], 2 * kAisles, mean, longest);
        sung_.set (round.gain); kept_.set (round.keep); shown_.set (wide ? 0.8 * part : 0.35 * part);
        for (size_t c = 0; c < 2; ++c) voice_[c].tune (PitchVoice::ratioOf (steps[v][c]), 8500.0);
        swell_.time (0.001 * value (attackP)); hand_.set (atMin (attackP) ? 0.0 : 1.0);
        dense_.set (0.18 + 0.0052 * value (densityP)); depth_.set (0.01 * value (modP)); rate_ = value (speedP);
        if (now) for (auto* g : { &hand_, &sung_, &kept_, &shown_, &dense_, &depth_ }) g->snap();
        trim (0.95 * std::pow (1.0 - std::pow (10.0, -6.0 * mean / decay), 0.3));
        trails (isOn (trailsP), longest * Return::longer (part) + 0.001 * (value (predelayP) + value (attackP)) + 0.6);
        if (now) lay (true);
    }
    void tick() noexcept override { swell_.tick(); shelf_.tick(); for (auto* g : { &hand_, &sung_, &kept_, &shown_, &dense_, &depth_ }) g->tick(); lay (false); }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid];
        swell_.listen (l, r, n);
        for (int i = 0; i < n; ++i) { const float g = 1.0f + hand_.next() * (swell_.next() - 1.0f); x[0][i] = g * l[i]; x[1][i] = g * r[i]; }
        delay_.process (x[0], x[1], n);
        for (int i = 0; i < n; ++i)
        {
            const float g = dense_.next(), sung = sung_.next(), kept = kept_.next(), shown = shown_.next(); (void) depth_.next();
            float in[2] { x[0][i], x[1][i] }, y[2] {}, v[kAisles][2];
            for (auto& k : entry_) for (int c = 0; c < 2; ++c) in[c] = k[c].pass (in[c], g);
            for (int a = 0; a < kAisles; ++a) for (int c = 0; c < 2; ++c)
            {
                const Line& wall = long_[a][c]; const float s = a == 1 ? -1.0f : 1.0f;
                y[c] += s * (0.55f * wall.tap (0.31f) + 0.42f * second_[a][c].tap (0.62f)); y[1 - c] -= s * 0.38f * wall.tap (0.73f);
                v[a][c] = loss_[a][c].run (long_[a][c].read());
                y[c] += 0.5f * s * v[a][c];
            }
            for (int c = 0; c < 2; ++c)
            {
                const float w = thin_.high (c, voice_[(size_t) c].process (v[1][c]));
                y[c] += shown * w; v[1][c] = kept * v[1][c] + sung * w;
            }
            for (int c = 0; c < 2; ++c) { const float s = 0.66666667f * (v[0][c] + v[1][c] + v[2][c]); for (int a = 0; a < kAisles; ++a) v[a][c] -= s; }
            for (int a = 0; a < kAisles; ++a) for (int c = 0; c < 2; ++c)
            {
                const float from = c == 0 ? v[a][1] : (a == 2 ? v[a][0] : -v[a][0]);
                long_[a][c].push (second_[a][c].pass (first_[a][c].pass (0.57735027f * (a == 1 ? -in[c] : in[c]) + from, 0.58f), -0.5f));
            }
            outL[i] = y[0]; outR[i] = y[1];
        }
        shelf_.process (outL, outR, n);
    }

private:
    void lay (bool now) noexcept
    {
        const double sway = 0.001 * fs_ * std::min (2.2, 0.55 / rate_) * depth_.end();
        for (int a = 0; a < kAisles; ++a) for (int c = 0; c < 2; ++c)
        {
            double& p = phase_[2 * a + c]; p += rate_ * (1.0 + 0.11 * a - 0.07 * c) * kGrid / fs_; p -= std::floor (p);
            const auto put = [now] (Line& line, double to) { if (now) line.jump (to); else line.to (to); };
            const auto at = [this] (double ms) { return std::round (0.001 * ms * fs_); };
            put (first_[a][c], at (kFirst[a][c]) + (sway == 0.0 ? 0.0 : sway * std::sin (2.0 * kPi * p)));
            put (second_[a][c], at (kSecond[a][c]) + (sway == 0.0 ? 0.0 : 0.6 * sway * std::cos (2.0 * kPi * p)));
            put (long_[a][c], at (kLong[a][c]));
        }
        for (int k = 0; k < 4; ++k) for (int c = 0; c < 2; ++c) { const double to = std::round (0.001 * kEntry[k][c] * fs_); if (now) entry_[k][c].jump (to); else entry_[k][c].to (to); }
    }
    Line first_[kAisles][2], second_[kAisles][2], long_[kAisles][2], entry_[4][2];
    Loss loss_[kAisles][2];
    std::array<PitchVoice, 2> voice_;
    Corner thin_;
    Swell swell_;
    PreDelay delay_;
    ShelfPair shelf_;
    Glide hand_, sung_, kept_, shown_, dense_, depth_;
    double phase_[2 * kAisles] {}, rate_ = 0.5;
};
} // namespace

void addVastNave (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.vast-nave"; i.name = "Vast Nave"; i.reference = "Meris Mercury7, Cathedra";
    i.note = "A very large moving church whose tail passes a pitch shifter on every turn, from a slight slide to stacked fifths and octaves; Attack swells the notes into it. Our own design after the published controls.";
    i.params = { decay (0.8f, 60, 7), percent ("modulate", "Modulate", 50), knob::mix (42), percent ("lofreq", "Lo Frequency", 55), choices ("vector", "Pitch Vector", { "Off", "Octave Down", "Slide Down", "Slide Up", "Fifth Up", "Octave Up" }, 5), percent ("hifreq", "Hi Frequency", 68),
                 predelay (0, 500, 0), logParam ("modspeed", "Mod Speed", Unit::hertz, 0.05f, 5, 0.5f, true), percent ("density", "Density", 65), logParam ("attack", "Attack", Unit::milliseconds, 5, 3000, 5, true), percent ("vectormix", "Vector Mix", 55), levelDb(), knob::trails() };
    addBlock<VastNave> (r, i);
}
} // namespace mr::reverb
