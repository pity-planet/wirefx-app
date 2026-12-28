// Swaying Hall: the stereo reverb pedal of 2002. Left and right have a tank each, six lines, and hand each other a
// share of what they hold, small in a room and large in a hall, so a sound that comes from the left stays there for a while.
// Modulate puts two voices, a few cents above and below, in front of the hall: the detuned reverb the pedal is known for.
//   in > tone > (spring: two chirping coils | modulate: two detuned voices) > 3 all-passes per side
//      > left 6 x [ line, losses, all-pass ] <> right 6 x [ line, losses, all-pass ] > (gate) > out
#include "BoutiqueParts.h"
#include "IconCells.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

class SwayingHall : public ReverbBlock
{
public:
    enum Param { effect, tone, time, mode, level, trails, direct };
    enum Mode { spring, plate, hall, room, gated, modulate };
    static constexpr int N = 6;
    using ReverbBlock::ReverbBlock;

protected:
    static constexpr double kLine[2][N] { { 43.1, 55.3, 63.7, 71.3, 49.9, 79.1 }, { 45.7, 52.1, 66.9, 74.3, 47.3, 82.7 } }, kPass[2][N] { { 9.7, 14.3, 11.9, 17.3, 8.3, 13.1 }, { 10.3, 13.7, 12.7, 16.1, 7.9, 15.1 } };
    struct Kind { double size, build, cross, high, highHz, sway, wait; };
    static constexpr Kind kKinds[6] { { 0.50, 0.40, 0.30, 0.40, 2600.0, 0.10, 0.000 }, { 0.62, 0.66, 0.55, 0.55, 5600.0, 0.14, 0.002 }, { 1.00, 0.55, 0.42, 0.34, 3900.0, 0.22, 0.018 }, { 0.44, 0.60, 0.18, 0.44, 4300.0, 0.08, 0.005 }, { 0.42, 0.70, 0.60, 0.80, 6000.0, 0.05, 0.000 }, { 1.12, 0.60, 0.50, 0.36, 4200.0, 0.50, 0.022 } };
    void build() override
    {
        for (int c = 0; c < 2; ++c) { line_[c].prepare (0.001 * 83.0 * 1.15 * fs_ + 0.004 * fs_); pass_[c].line.prepare (0.001 * 17.5 * 1.15 * fs_ + 8.0); soft_[c].prepare (fs_, c == 0 ? std::array<double, 3> { 3.3, 6.1, 10.3 } : std::array<double, 3> { 3.7, 5.3, 11.1 }); front_[c].prepare (0.05 * fs_ + 8.0); voice_[c].prepare (0.060 * fs_); coil_[c].prepare (fs_, 4200.0 + 500.0 * c, 40 + 6 * c, 0.62); }
        change_.prepare (fs_); drift_.prepare (fs_, 0x9B05688Cu); drift_.pace (0.8); tilt_.prepare (fs_); fall_ = std::exp (-1.0 / (0.015 * fs_)); for (auto& t : thin_) t.set (fs_, 70.0); for (auto& e : edge_) e.lowpass (fs_, 4600.0, 0.65);
    }
    void clear() noexcept override { for (int c = 0; c < 2; ++c) { line_[c].clear(); pass_[c].clear(); loss_[c].clear(); soft_[c].clear(); front_[c].clear(); voice_[c].clear(); coil_[c].clear(); thin_[c].reset(); edge_[(size_t) c].reset(); } tilt_.clear(); drift_.reset(); grain_ = 0.0; level_ = 0.0; gate_ = 0.0f; open_ = 0; armed_ = true; }
    void settings (bool now) noexcept override
    {
        change_.ask (choice (mode), now); const double a = 0.1 * value (effect), g = dsp::dbToGain (value (level)); levels (0.01 * value (direct) * g, g * (0.3 * a + 0.7 * a * a) * 1.2); tilt_.set (1.5 * (value (tone) - 5.0), now); aim (now);
    }
    double seconds() const noexcept { const double x = 0.1 * value (time); switch (change_.program()) { case spring: return 0.8 * std::pow (4.5, x); case gated: return 1.8; case room: return 0.25 * std::pow (12.0, x); case plate: return 0.5 * std::pow (11.0, x); default: return 0.8 * std::pow (12.5, x); } }
    void aim (bool now) noexcept
    {
        const int m = change_.program(); const Kind& k = kKinds[m]; const double t = seconds(); double mean = 0.0;
        for (int c = 0; c < 2; ++c)
        {
            loss_[c].corners (fs_, 210.0, k.highHz); for (int i = 0; i < N; ++i) { const int a = prime (0.001 * kLine[c][i] * k.size * fs_), b = prime (0.001 * kPass[c][i] * k.size * fs_); line_[c].length (i, a); pass_[c].line.length (i, b); mean += (a + b) / (2.0 * N); loss_[c].set (i, a + b, t, m == hall || m == modulate ? 1.15 : 1.0, k.high); }
            if (now) { line_[c].jump(); pass_[c].line.jump(); loss_[c].jump(); }
        }
        build_ = (float) k.build; s_ = (float) std::sin (k.cross * 0.5 * kPi); c_ = (float) std::cos (k.cross * 0.5 * kPi); reach_ = 0.001 * k.sway * fs_; wait_ = 1 + (int) (k.wait * fs_); holds_ = (int) ((0.05 + 0.040 * value (time)) * fs_);
        trim (3.0 * evened (mean / fs_, t) * (m == spring ? 1.25 : m == gated ? 1.2 : 1.0)); reverb::ReverbBlock::trails (isOn (trails), m == gated ? 0.8 : 1.1 * t); for (int b = 0; b < kBands; ++b) show (b, loss_[0].decay (0, line_[0].goal (0) + pass_[0].line.goal (0), kBandHz[b]));
    }
    void tick() noexcept override
    {
        if (change_.tick()) { emptied(); clear(); aim (true); }
        tilt_.tick(); drift_.tick(); for (int c = 0; c < 2; ++c) { for (int i = 0; i < N; ++i) line_[c].sway (i, reach_ * drift_.at (c * N + i)); line_[c].tick(); pass_[c].line.tick(); loss_[c].tick(); }
    }
    // Six lines: a reflection and a step on, so that nothing goes straight back where it came from.
    static void stir (float* v) noexcept { float s = 0.0f; for (int i = 0; i < N; ++i) s += v[i]; s *= 2.0f / N; const float first = v[0]; for (int i = 0; i + 1 < N; ++i) v[i] = v[i + 1] - s; v[N - 1] = first - s; }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const int m = change_.program(); float x[kGrid], y[kGrid]; for (int i = 0; i < n; ++i) { x[i] = l[i]; y[i] = r[i]; } tilt_.process (x, y, n);
        for (int i = 0; i < n; ++i)
        {
            float in[2] { (float) thin_[0].high (x[i]), (float) thin_[1].high (y[i]) }, coil[2] {};
            if (m == modulate)
            {
                // A long grain keeps the voices smooth; they cross over at equal power because they are nearly the same sound.
                const double length = 0.045 * fs_; grain_ += (std::exp2 (9.0 / 1200.0) - 1.0) / length; if (grain_ >= 1.0) grain_ -= 1.0; const double p = grain_, q = p < 0.5 ? p + 0.5 : p - 0.5, h = 0.5 - 0.5 * std::cos (2.0 * kPi * p);
                for (int c = 0; c < 2; ++c) { voice_[c].write (in[c]); const double u = c == 0 ? 1.0 - p : p, w = c == 0 ? 1.0 - q : q; const float d = (float) (h * voice_[c].read (3.0 + u * length) + (1.0 - h) * voice_[c].read (3.0 + w * length)); in[c] = 0.45f * in[c] + 0.85f * d; }
            }
            if (m == spring) for (int c = 0; c < 2; ++c) { coil[c] = coil_[c].run ((float) edge_[(size_t) c].process (in[c])); in[c] = 0.75f * coil[c]; }
            alignas (32) float v[2][8] {}; for (int c = 0; c < 2; ++c) { front_[c].write (in[c]); in[c] = soft_[c].process (front_[c].at (wait_), build_); line_[c].read (v[c]); loss_[c].process (v[c]); pass_[c].process (v[c], build_); }
            float out[2]; for (int c = 0; c < 2; ++c) out[c] = 0.48f * (v[c][0] - v[c][1] + v[c][2] + v[c][3] - v[c][4] - v[c][5]) + (m == spring ? 0.55f * coil[c] : 0.0f);
            stir (v[0]); stir (v[1]); for (int k = 0; k < N; ++k) { const float a = v[0][k], b = v[1][k]; v[0][k] = c_ * a - s_ * b + (k & 1 ? -0.5f : 0.5f) * in[0]; v[1][k] = s_ * a + c_ * b + (k & 1 ? -0.5f : 0.5f) * in[1]; }
            line_[0].write (v[0]); line_[1].write (v[1]);
            if (m == gated)
            {
                level_ = std::max (level_ * fall_, (double) std::max (std::abs (l[i]), std::abs (r[i]))); if (level_ < 0.006) armed_ = true; if (armed_ && level_ > 0.014) { armed_ = false; open_ = holds_; }
                if (open_ > 0) { --open_; gate_ += 0.01f * (1.0f - gate_); } else gate_ = settled (gate_ * 0.9974f); out[0] *= gate_; out[1] *= gate_;
            }
            outL[i] = out[0]; outR[i] = out[1];
        }
        change_.process (outL, outR, n);
    }

private:
    Bank<N> line_[2];
    Passes<N> pass_[2];
    Losses<N> loss_[2];
    Chain<3> soft_[2];
    Line front_[2], voice_[2];
    boutique::Chirp coil_[2];
    Tilt tilt_;
    Drift<2 * N> drift_;
    Change change_;
    dsp::OnePole thin_[2];
    std::array<dsp::Biquad, 2> edge_;
    float build_ = 0.6f, s_ = 0.0f, c_ = 1.0f, gate_ = 0.0f; int wait_ = 1, holds_ = 0, open_ = 0; double reach_ = 0.0, grain_ = 0.0, level_ = 0.0, fall_ = 0.99; bool armed_ = true;
};
} // namespace

void addSwayingHall (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.swaying-hall"; i.name = "Swaying Hall";
    i.reference = "BOSS RV-5 Digital Reverb";
    i.note = "Its four knobs and six modes, stereo in and out. The dry sound always passes, as on the pedal. The tanks, the times behind the dial and the detuning of Modulate by nine cents are our own. Level, Trails and Direct Level are added.";
    i.params = { icon::knob ("effect", "E.Level", 5.2f), icon::knob ("tone", "Tone", 5.0f), icon::knob ("time", "Time", 5.0f), choices ("mode", "Mode", { "Spring", "Plate", "Hall", "Room", "Gate", "Modulate" }, 5), icon::outLevel(), icon::tailSwitch(), icon::percent ("direct", "Direct Level", 100.0f) };
    addBlock<SwayingHall> (r, i);
}
} // namespace mr::reverb
