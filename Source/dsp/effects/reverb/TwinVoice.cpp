// Twin Voice: two loops that sing to each other.
//
//   left:  in -> all-pass, all-pass, delay, loss -> all-pass, delay, loss -+-> right loop
//   right: in -> all-pass, all-pass, delay, loss -> all-pass, delay, loss -+-> left loop
//                                                                          |
//                voice 1 hears the left end, voice 2 the right end <-------+
//                each goes through three long all-passes and joins the other loop half-way
//
// So an interval never jumps out: it blooms, a third of a second later, on the other side.
// What a voice adds is taken from the plain sound, so the tail cannot grow.
#include "Panel.h"
#include "PitchVoice.h"

namespace mr::reverb
{
namespace
{
using namespace knob;

class TwoSingers : public own::Engine
{
public:
    static constexpr const char* kOwn[4] { "pitch1", "level1", "pitch2", "level2" };
    static constexpr Curve kCurve { 3.5, 0.95, 250.0, 0.55, 5000.0 };
    static constexpr double kDepth = 0.2, kRate = 0.5, kLonger = 1.5, kLate = 0.5;
    static constexpr double kFirst[2][3] { { 31.7, 47.9, 103.3 }, { 34.3, 44.1, 97.7 } }, kSecond[2][2] { { 23.9, 131.9 }, { 26.3, 139.3 } }, kChoir[2][3] { { 19.7, 37.3, 61.1 }, { 17.9, 41.9, 57.7 } }, kEntry[2][4] { { 6.7, 14.3, 23.9, 39.7 }, { 7.3, 13.1, 25.1, 38.3 } };

    void process (const float* xl, const float* xr, float* outL, float* outR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            float x[2] { xl[i], xr[i] }, end[2], sung[2], y[2];
            for (size_t c = 0; c < 2; ++c)
            {
                for (auto& e : entry_[c]) x[c] = e.pass (x[c], dense_);
                end[c] = loss_[c][1].run (long_[c].read());
                const float s = settled (thin_.high ((int) c, voice_[c].process (end[c])));
                sung[c] = s; for (auto& e : choir_[c]) sung[c] = e.pass (sung[c], 0.6f);
            }
            for (size_t c = 0; c < 2; ++c)
            {
                const float k = keep_[1 - c].next(), g = gain_[1 - c].next(), way = way_[c].read();
                const float in = x[c] + (c == 0 ? k : -k) * end[1 - c];
                way_[c].push (loss_[c][0].run (second_[c].pass (first_[c].pass (in, mesh_), -mesh_)));
                const float half = way + g * sung[1 - c];
                long_[c].push (third_[c].pass (half, 0.5f));
                y[c] = 0.55f * way + 0.5f * end[c] + 0.4f * long_[c].tap (0.38f) - 0.35f * way_[1 - c].tap (0.61f) + show_[1 - c].next() * sung[1 - c];
            }
            outL[i] = y[0]; outR[i] = y[1];
        }
    }

protected:
    void build() override
    {
        for (size_t c = 0; c < 2; ++c)
        {
            add (first_[c], kFirst[c][0], 0.4); add (second_[c], kFirst[c][1]); add (way_[c], kFirst[c][2], 0.3); add (third_[c], kSecond[c][0], 0.35); add (long_[c], kSecond[c][1]);
            for (size_t k = 0; k < 3; ++k) add (choir_[c][k], kChoir[c][k], 0.3);
            for (size_t k = 0; k < 4; ++k) add (entry_[c][k], kEntry[c][k]);
            voice_[c].prepare (fs_, { 2, 85.0, 11.0, 0.0 }, 4.0, 0x2B1Du + (uint32_t) c);
        }
        thin_.set (fs_, 75.0);
        for (auto* set : { &keep_, &gain_, &show_ }) for (auto& g : *set) g.prepare (fs_, 40.0);
        quick_ = true;
    }
    void empty() noexcept override { for (auto& c : loss_) for (auto& f : c) f.clear(); for (auto& v : voice_) v.reset(); thin_.clear(); quick_ = true; }
    void design() noexcept override
    {
        fit (200.0);
        for (size_t c = 0; c < 2; ++c) { lose (loss_[c][0], kFirst[c][0] + kFirst[c][1] + kFirst[c][2]); lose (loss_[c][1], kSecond[c][0] + kSecond[c][1]); }
        dense_ = (float) denser (0.05, 0.62, now_.density); mesh_ = (float) denser (0.2, 0.55, now_.density); even (2.35, 170.0);
    }
    void move() noexcept override
    {
        const double pass = 0.17 * scale_, last = now_.decay * std::max ({ 1.0, now_.low, now_.high });
        for (size_t c = 0; c < 2; ++c)
        {
            const double steps = now_.own[2 * c], level = 0.01 * now_.own[2 * c + 1];
            voice_[c].tune (PitchVoice::ratioOf (steps), 9500.0);
            const Return r = Return::of (0.72 * level, 0.0, steps, 4, pass, last);
            keep_[c].set (r.keep); gain_[c].set (r.gain); show_[c].set (0.85 * level);
            for (auto* g : { &keep_[c], &gain_[c], &show_[c] }) { if (quick_) g->snap(); g->tick(); }
        }
        quick_ = false;
    }

private:
    own::Line first_[2], second_[2], way_[2], third_[2], long_[2], choir_[2][3], entry_[2][4];
    own::Loss loss_[2][2];
    std::array<PitchVoice, 2> voice_;
    std::array<Glide, 2> keep_, gain_, show_;
    Corner thin_;
    float dense_ = 0.6f, mesh_ = 0.55f;
    bool quick_ = true;
};
} // namespace

void addTwinVoice (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.twin-voice"; i.name = "Twin Voice"; i.reference = "BOSS GT-1000 and GX-100 SHIMMER";
    i.note = "Follows the published controls, ranges and description. Two loops hand each other their tail, each through a pitch voice of its own; the structure is our own.";
    i.params = { knob::time (4.5f), effectLevel (42), tone(), density (7), preDelay (200, 10), modDepth (20), linear ("pitch1", "Pitch 1", Unit::semitones, -24, 24, 12), percent ("level1", "Level 1", 50),
                 linear ("pitch2", "Pitch 2", Unit::semitones, -24, 24, 7), percent ("level2", "Level 2", 30), modRate() };
    studioRest (i.params);
    addBlock<own::Panel<TwoSingers>> (r, i);
}
} // namespace mr::reverb
