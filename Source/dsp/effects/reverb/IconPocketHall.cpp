// Pocket Hall: the first digital reverb in a pedal, 1987. Little memory and one chip: two long trains of four all-passes
// each run side by side, one a little longer than the other, and each closes on itself. Left and right are the sum
// and the difference of both trains. An equaliser stands in front, not behind: what it takes away never enters the room.
//   in > pre-equaliser > slow clock (32 kHz) > early reflections, four all-passes -+> train A: line > losses > 4 all-passes > back, in turn into B
//                                                                +> train B: the same, longer                > back, in turn into A
#include "IconCells.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

class PocketHall : public ReverbBlock
{
public:
    enum Param { effect, preeq, time, mode, level, trails, direct };
    enum Mode { room, hall1, hall2, plate, gated, panning };
    static constexpr int P = 4, kEarly = 9;
    using ReverbBlock::ReverbBlock;

protected:
    static constexpr double kLine[2] { 113.7, 131.9 }, kPass[2][P] { { 29.3, 41.7, 53.9, 23.1 }, { 33.1, 38.9, 61.3, 19.7 } };
    struct Kind { double size, build, early, high, highHz, wait; };
    static constexpr Kind kKinds[6] { { 0.42, 0.60, 0.80, 0.45, 4200.0, 0.004 }, { 0.82, 0.58, 0.40, 0.40, 3600.0, 0.016 }, { 1.12, 0.62, 0.25, 0.30, 2700.0, 0.030 }, { 0.50, 0.68, 0.15, 0.55, 5600.0, 0.001 }, { 0.40, 0.66, 0.50, 0.70, 5200.0, 0.001 }, { 1.0, 0.0, 0.0, 1.0, 9000.0, 0.0 } };
    void build() override
    {
        clock_.prepare (fs_, 32000.0, 12500.0); const double fs = clock_.rate(); for (int t = 0; t < 2; ++t) { line_[t].prepare (0.001 * kLine[t] * 1.15 * fs + 8.0); for (int p = 0; p < P; ++p) pass_[t][p].prepare (0.001 * kPass[t][p] * 1.15 * fs + 0.002 * fs); }
        front_.prepare (0.80 * fs); soft_.prepare (fs, { 3.1, 7.3, 12.7, 19.1 }); change_.prepare (fs_); turn_.prepare (fs_); fall_ = std::exp (-1.0 / (0.015 * fs));
    }
    void clear() noexcept override { clock_.clear(); for (int t = 0; t < 2; ++t) { line_[t].clear(); for (auto& p : pass_[t]) p.clear(); eq_[t].reset(); at_[t] = 0.0; } loss_.clear(); front_.clear(); soft_.clear(); turn_.reset(); level_ = 0.0; gate_ = 0.0f; open_ = 0; armed_ = true; arrived_ = false; echo_ = 0.1 * clock_.rate(); }
    double seconds() const noexcept { return 0.2 * std::pow (50.0, 0.1 * value (time)); }                          // 0.2 to 10 s, as published
    void settings (bool now) noexcept override
    {
        change_.ask (choice (mode), now); const double a = 0.1 * value (effect), g = dsp::dbToGain (value (level)); levels (0.01 * value (direct) * g, g * (0.25 * a + 0.75 * a * a) * 1.2); aim (now);
    }
    void aim (bool now) noexcept
    {
        const int m = change_.program(); const Kind& k = kKinds[m]; const double fs = clock_.rate(), t = m == gated ? 1.6 : seconds(); double mean = 0.0; loss_.corners (fs, 180.0, k.highHz);
        for (int q = 0; q < 2; ++q) { nl_[q] = prime (0.001 * kLine[q] * k.size * fs); double sum = nl_[q]; for (int p = 0; p < P; ++p) { np_[q][p] = prime (0.001 * kPass[q][p] * k.size * fs); sum += 1.16 * np_[q][p]; } mean += 0.5 * sum; loss_.set (q, sum, t, 1.05, k.high); if (now) at_[q] = np_[q][0]; } if (now) loss_.jump();
        build_ = (float) k.build; early_ = (float) k.early; wait_ = 1 + (int) (k.wait * fs); swing_ = 0.00035 * fs; turn_.rate (0.62);
        double power = 0.0; for (int e = 0; e < kEarly; ++e) { const double x = (e + 1.0) / kEarly, h = std::exp (-1.6 * x); power += h * h; for (int c = 0; c < 2; ++c) { place_[c][e] = 1 + (int) ((0.004 + 0.075 * k.size * std::pow (x, 1.3) * (1.0 + 0.09 * std::sin (4.0 * e + 2.0 * c))) * fs); tall_[c][e] = (float) (h * (std::sin (7.1 * e + 1.3 * c) > -0.2 ? 1.0 : -1.0)); } } for (auto& c : tall_) for (float& h : c) h *= (float) (1.0 / std::sqrt (power));
        // From dull to thin: the bass goes as the treble comes.
        const double v = value (preeq) - 5.0; for (auto& e : eq_) { e.set (fs, 1000.0 * std::exp2 (0.25 * v)); } loud_ = (float) dsp::dbToGain (std::min (0.0, 2.0 * v)); deep_ = (float) dsp::dbToGain (std::min (0.0, -1.8 * v));
        holds_ = (int) ((0.06 + 0.044 * value (time)) * fs); step_ = (0.05 + 0.065 * value (time)) * fs;
        trim (m == panning ? 0.75 : m == gated ? 1.5 : 1.75 * evened (mean / fs, t)); reverb::ReverbBlock::trails (isOn (trails), m == panning ? 4.0 : m == gated ? 0.8 : 1.1 * t); for (int b = 0; b < kBands; ++b) show (b, m == panning ? step_ / fs : loss_.decay (0, nl_[0] + 1.16 * (np_[0][0] + np_[0][1] + np_[0][2] + np_[0][3]), kBandHz[b]));
    }
    void tick() noexcept override { if (change_.tick()) { emptied(); clear(); aim (true); } loss_.tick(); turn_.tick(); for (int q = 0; q < 2; ++q) next_[q] = np_[q][0] + swing_ * turn_.at (0.5 * q); }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const int m = change_.program();
        clock_.process (l, r, outL, outR, n, [this, m] (float a, float b, float& x, float& y)
        {
            const float mono = 0.5f * (a + b), bottom = (float) eq_[0].low (mono), in = deep_ * bottom + loud_ * (mono - bottom);
            if (m == panning)
            {
                // Side to side, half as loud each time.
                const double way = 0.0015 * (step_ - echo_); arrived_ = arrived_ || std::abs (way) < 0.01; echo_ += arrived_ ? std::clamp (way, -2.0, 0.85) : way; const float p = front_.read (std::max (4.0, echo_)), q = front_.read (std::min (std::max (6.0, 2.0 * echo_), (double) front_.room() - 3.0)); front_.write (in + 0.42f * q); x = p; y = 0.72f * q; return;
            }
            front_.write (in); float first[2] {}; for (int c = 0; c < 2; ++c) for (int e = 0; e < kEarly; ++e) first[c] += tall_[c][e] * front_.at (place_[c][e]);
            const float feed = 0.85f * soft_.process (front_.at (wait_), 0.62f); float v[2] { line_[1].at (nl_[1]), line_[0].at (nl_[0]) }, out[2] {}; loss_.process (v);
            for (int q = 0; q < 2; ++q)
            {
                float u = v[q] + (q == 0 ? feed : 0.8f * feed) + 0.25f * early_ * first[q]; at_[q] += 0.06 * (next_[q] - at_[q]);
                for (int p = 0; p < P; ++p) { const float d = p == 0 ? pass_[q][0].read (std::max (4.0, at_[q])) : pass_[q][p].at (np_[q][p]), w = u - build_ * d; pass_[q][p].write (w); u = d + build_ * w; if (p == 1) out[q] += 0.45f * u; }
                line_[q].write (u); out[q] += 0.62f * line_[q].at (1 + (int) (0.37f * nl_[q])) - 0.45f * line_[q].at (1 + (int) (0.81f * nl_[q]));
            }
            x = early_ * first[0] + 0.72f * (out[0] + out[1]); y = early_ * first[1] + 0.72f * (out[0] - out[1]);
            if (m == gated)
            {
                level_ = std::max (level_ * fall_, (double) std::abs (mono)); if (level_ < 0.006) armed_ = true; if (armed_ && level_ > 0.014) { armed_ = false; open_ = holds_; }
                if (open_ > 0) { --open_; gate_ += 0.012f * (1.0f - gate_); } else gate_ = settled (gate_ * 0.9965f); x *= gate_; y *= gate_;
            }
        });
        change_.process (outL, outR, n);
    }

private:
    SlowClock clock_;
    Line line_[2], pass_[2][P], front_;
    Chain<4> soft_;
    Losses<2> loss_;
    dsp::OnePole eq_[2];
    Turn turn_;
    Change change_;
    int nl_[2] {}, np_[2][P] {}, place_[2][kEarly] {}, wait_ = 1, holds_ = 0, open_ = 0; float tall_[2][kEarly] {}, build_ = 0.6f, early_ = 0.4f, loud_ = 1.0f, deep_ = 1.0f, gate_ = 0.0f;
    double at_[2] {}, next_[2] {}, swing_ = 0.0, level_ = 0.0, fall_ = 0.99, step_ = 1000.0, echo_ = 1000.0; bool armed_ = true, arrived_ = false;
};
} // namespace

void addPocketHall (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.pocket-hall"; i.name = "Pocket Hall";
    i.reference = "BOSS RV-2 Digital Reverb";
    i.note = "Its four knobs and six modes: Room, Hall 1, Hall 2, Plate, Gate and Panning Delay, 0.2 to 10 s of reverb, the equaliser in front of the reverb. The trains of all-passes, their lengths and the ranges of the other modes are our own. The dry sound always passes, as on the pedal. Level, Trails and Direct Level are added.";
    i.params = { icon::knob ("effect", "E.Level", 5.2f), icon::knob ("preeq", "Pre EQ", 5.0f), icon::knob ("time", "Time", 5.8f), choices ("mode", "Mode", { "Room", "Hall 1", "Hall 2", "Plate", "Gate", "Panning Delay" }, 1), icon::outLevel(), icon::tailSwitch(), icon::percent ("direct", "Direct Level", 100.0f) };
    addBlock<PocketHall> (r, i);
}
} // namespace mr::reverb
