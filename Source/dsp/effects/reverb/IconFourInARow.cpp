// Four in a Row: the rack of 1989 that put four effects behind each other. Equaliser, pitch, delay, and a reverb of five
// types whose loops are all-passes inside all-passes: four of these eggs hand each other what they hold. Diffusion
// takes the way in apart, Density the first moment, the gate cuts the tail off.
//   in > three bands > chorus, flanger, phaser or detune > delay > diffusion > 4 x [ line, losses, all-pass( all-pass ) ] > gate > out
#include "IconCells.h"
#include "Networks.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

class FourInARow : public ReverbBlock
{
public:
    enum Param { type, decay, predelay, premix, diffusion, density, low, high, gate, gatehold, gaterelease, gatelevel, pitch, speed, depth, delay, feedback, delaymix, bass, middle, treble, reverbmix, mix, level, trails };
    enum Type { plate, room, chamber, hall, reverse };
    enum Pitch { off, chorus, flange, detune, phase };
    static constexpr int N = 4, kRow = 20;
    using ReverbBlock::ReverbBlock;

protected:
    static constexpr double kLine[2][N] { { 71.3, 83.9, 97.1, 89.7 }, { 77.9, 91.3, 103.3, 67.1 } }, kOuter[N] { 38.3, 45.1, 51.7, 42.9 }, kInner[N] { 13.1, 17.9, 11.7, 15.3 };
    struct Kind { double size, build, early; }; static constexpr Kind kKinds[5] { { 0.46, 0.66, 0.20 }, { 0.38, 0.56, 0.85 }, { 0.60, 0.62, 0.45 }, { 1.00, 0.55, 0.30 }, { 1.00, 0.66, 1.0 } };
    void build() override
    {
        for (int q = 0; q < 2; ++q) { line_[q].prepare (0.105 * fs_); for (int k = 0; k < N; ++k) { outer_[q][k].prepare (0.055 * fs_); inner_[q][k].prepare (0.020 * fs_); } }
        for (int c = 0; c < 2; ++c) { soft_[c].prepare (fs_, c == 0 ? std::array<double, 4> { 2.3, 4.1, 7.3, 11.9 } : std::array<double, 4> { 2.7, 3.7, 8.1, 10.9 }); front_[c].prepare (0.62 * fs_); echo_[c].prepare (1.55 * fs_); voice_[c].prepare (0.040 * fs_); }
        for (auto* t : { &lfo_, &breath_ }) t->prepare (fs_); change_.prepare (fs_); tone_.prepare (fs_, 180.0, 900.0, 4200.0); for (auto& h : held_) h.prepare (0.150 * fs_); for (auto* g : { &time_, &echoOn_, &wetPart_, &pre_, &gap_ }) g->prepare (fs_, 60.0); voiceOn_.prepare (fs_, 12.0); fall_ = std::exp (-1.0 / (0.020 * fs_));
    }
    void clear() noexcept override
    {
        for (int q = 0; q < 2; ++q) { line_[q].clear(); loss_[q].clear(); for (int k = 0; k < N; ++k) { outer_[q][k].clear(); inner_[q][k].clear(); } } for (int c = 0; c < 2; ++c) { soft_[c].clear(); front_[c].clear(); echo_[c].clear(); voice_[c].clear(); for (float& z : stage_[c]) z = 0.0f; ring_[c] = 0.0f; at_[c] = 0.012 * fs_; }
        tone_.clear(); held_[0].clear(); held_[1].clear(); lfo_.reset(); breath_.reset(); level_ = 0.0; open_ = 0; cut_ = 1.0f; armed_ = true; grain_ = 0.0;
    }
    void settings (bool now) noexcept override { change_.ask (choice (type) + (choice (type) == reverse ? 8 * (int) std::lround (value (decay)) : 0), now); reverb::ReverbBlock::mix (value (mix), dsp::dbToGain (value (level))); aim (now, now); }
    double seconds() const noexcept { return 0.25 * std::pow (72.0, value (decay) / 99.0); }
    // `now`: the tank jumps, it is empty. `all`: so does what stands in front of it, which is heard by itself and goes on at a change.
    void aim (bool now, bool all) noexcept
    {
        const int m = change_.program() % 8; const Kind& k = kKinds[m]; const double t = seconds(); double mean = 0.0;
        // Both ends can only last shorter than the middle, down to a fifth.
        const double lo = std::pow (0.2, -value (low) / 60.0), hi = 0.62 * std::pow (0.2, -value (high) / 60.0);
        for (int q = 0; q < 2; ++q)
        {
            loss_[q].corners (fs_, 280.0, m == plate ? 5600.0 : 4200.0);
            for (int i = 0; i < N; ++i) { const int a = prime (0.001 * kLine[q][i] * k.size * fs_); line_[q].length (i, a); no_[q][i] = prime (0.001 * kOuter[i] * k.size * (q ? 1.06 : 1.0) * fs_); ni_[q][i] = prime (0.001 * kInner[i] * k.size * (q ? 0.94 : 1.0) * fs_); const double sum = a + 1.15 * (no_[q][i] + ni_[q][i]); mean += sum / (2 * N); loss_[q].set (i, sum, t, lo, hi); }
            if (now) { line_[q].jump(); loss_[q].jump(); }
        }
        g_ = (float) (0.10 + 0.066 * value (diffusion)); build_ = (float) k.build; early_ = (float) k.early; const double pre = 0.001 * value (predelay) * fs_, share = 0.005 * (value (premix) + 99.0) * 200.0 / 198.0; pre_.set (pre + 2.0); late_ = (float) std::min (1.0, 2.0 * share); soon_ = (float) std::min (1.0, 2.0 - 2.0 * share);
        // Density pushes the tail towards the first reflection; at 1 there is a gap to be heard.
        gap_.set ((m == hall ? 0.0 : 0.0085 * (9.0 - value (density))) * fs_ + 2.0); if (now) { gap_.snap(); g_.jump(); } if (all) pre_.snap();
        const double span = m == reverse ? 0.10 + 0.0046 * (change_.program() / 8) : 0.060 * k.size;
        // Reverse has a row of its own for every decay, which counts as another program: its reflections would jump. Those of
        // the old one keep their places until it is silent.
        if (now || ! change_.going())
        {
            double power = 0.0; for (int e = 0; e < kRow; ++e) { const double x = (e + 0.7) / kRow, h = m == reverse ? std::pow (x, 1.8) : std::exp (-2.4 * x); power += h * h; for (int c = 0; c < 2; ++c) { place_[c][e] = std::clamp ((int) ((x + 0.02 * std::sin (8.3 * e + 2.0 * c)) * span * fs_) + 1, 1, front_[c].room()); tall_[c][e] = (float) (h * (std::sin (6.1 * e + 2.2 * c) > 0.0 ? 1.0 : -1.0)); } } for (auto& c : tall_) for (float& h : c) h *= (float) (1.0 / std::sqrt (power));
        }
        tail_ = m == reverse ? 0.0f : 1.0f; holds_ = (int) ((0.02 + 0.0085 * value (gatehold)) * fs_); close_ = (float) std::exp (-1.0 / ((0.001 + 0.0025 * value (gaterelease)) * fs_)); floor_ = (float) (0.01 * value (gatelevel));
        tone_.set (value (bass), value (middle), value (treble), 0.0, all);
        time_.set (0.001 * value (delay) * fs_); echoOn_.set (0.01 * value (delaymix)); wetPart_.set (0.01 * value (reverbmix)); if (all) { time_.snap(); echoOn_.snap(); wetPart_.snap(); voiceNow_ = choice (pitch); voiceOn_.snap (voiceNow_ != off ? 1.0 : 0.0); } back_ = (float) (0.01 * value (feedback)); if (all) again_ = back_; lfo_.rate (value (speed)); breath_.rate (0.41);
        trim (1.9 * (m == reverse ? 0.62 : evened (mean / fs_, t))); reverb::ReverbBlock::trails (isOn (trails), 1.1 * t + (value (delaymix) > 0.0 ? 0.001 * value (delay) * (1.0 + 6.9 / std::max (0.05, -std::log (std::max (0.01, 0.01 * value (feedback))))) : 0.0));
        for (int b = 0; b < kBands; ++b) show (b, m == reverse ? span : loss_[0].decay (0, line_[0].goal (0) + 1.15 * (no_[0][0] + ni_[0][0]), kBandHz[b]));
    }
    void tick() noexcept override
    {
        if (change_.tick()) { for (int q = 0; q < 2; ++q) { line_[q].clear(); loss_[q].clear(); for (int k = 0; k < N; ++k) { outer_[q][k].clear(); inner_[q][k].clear(); } } aim (true, false); }
        voiceOn_.set (choice (pitch) == voiceNow_ && voiceNow_ != off ? 1.0 : 0.0); voiceOn_.tick(); if (choice (pitch) != voiceNow_ && voiceOn_.end() < 1.0e-3f) { voiceNow_ = choice (pitch); for (int c = 0; c < 2; ++c) { ring_[c] = 0.0f; for (float& z : stage_[c]) z = 0.0f; } }
        g_.tick(); lfo_.tick(); breath_.tick(); tone_.tick(); for (auto* g : { &time_, &echoOn_, &wetPart_, &pre_, &gap_ }) g->tick(); for (int q = 0; q < 2; ++q) { for (int i = 0; i < N; ++i) line_[q].sway (i, 0.00022 * fs_ * breath_.at (0.13 * i + 0.4 * q)); line_[q].tick(); loss_[q].tick(); }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const int mode = voiceNow_; const double d = 0.01 * value (depth);
        for (int i = 0; i < n; ++i)
        {
            voiceShare_[0] = voiceShare_[1] = voiceOn_.next(); float x[2] { l[i], r[i] }; tone_.process (x[0], x[1]); const double when = time_.next(); const float echoes = echoOn_.next(), rooms = wetPart_.next(); float sound[2];
            for (int c = 0; c < 2; ++c)
            {
                float v = x[c];
                const float on = mode != off ? voiceShare_[c] : 0.0f;
                if (mode != off)
                {
                    voice_[c].write (v + (mode == flange ? 0.55f * ring_[c] : 0.0f)); const double turn = lfo_.at (0.25 * c); float w = 0.0f;
                    if (mode == phase) { const float a = (float) (0.55 - 0.38 * d * turn - 0.38 * (1.0 - d) * 0.2); w = v; for (float& z : stage_[c]) { const float u = -a * w + z; z = settled (w + a * u); w = u; } }
                    else
                    {
                        double want = 0.0; if (mode == chorus) want = fs_ * (0.014 + 0.0055 * d * turn); else if (mode == flange) want = fs_ * (0.0004 + 0.0052 * d * (0.5 + 0.5 * turn));
                        if (mode == detune)
                        {
                            // Two readers that walk a few cents fast or slow and hand over to each other.
                            const double cents = (c == 0 ? 1.0 : -1.0) * 24.0 * d, step = 1.0 - std::exp2 (cents / 1200.0), length = 0.030 * fs_; if (c == 0) { grain_ += std::abs (step) / length; grain_ -= std::floor (grain_); }
                            const double p = step < 0.0 ? 1.0 - grain_ : grain_, q = p + 0.5 - std::floor (p + 0.5), h = 0.5 - 0.5 * std::cos (2.0 * kPi * p); w = (float) (h * voice_[c].read (3.0 + p * length) + (1.0 - h) * voice_[c].read (3.0 + q * length));
                        }
                        else { at_[c] += 0.01 * (want - at_[c]); w = voice_[c].read (std::max (3.0, at_[c])); }
                    }
                    ring_[c] = w; v += on * (0.71f * (v + w) - v);
                }
                const float late = when < 5.0 ? 0.0f : echo_[c].read (std::min (when, (double) echo_[c].room() - 3.0)); { if (c == 0) again_ += 0.0015f * (back_ - again_); const float w = v + again_ * late; echo_[c].write (w / std::sqrt (1.0f + 0.06f * w * w)); }     // the loop of the echo gives way far above full scale
                 sound[c] = v; x[c] = v + echoes * late;
            }
            const float enter = change_.enter(); const double pre = pre_.next(), gap = gap_.next(); for (int c = 0; c < 2; ++c) { held_[c].write (x[c]); front_[c].write (late_ * held_[c].read (pre) + soon_ * held_[c].at (1)); }
            float feed[2], first[2] {}; for (int c = 0; c < 2; ++c) { const auto& f = front_[c]; feed[c] = enter * soft_[c].process (0.7f * f.read (gap), g_); for (int e = 0; e < kRow; ++e) first[c] += tall_[c][e] * f.at (place_[c][e]); }
            float a = early_ * first[0], b = early_ * first[1];
            if (tail_ > 0.0f)
            {
                alignas (32) float v[2][N]; for (int q = 0; q < 2; ++q) { line_[q].read (v[q]); loss_[q].process (v[q]); }
                for (int q = 0; q < 2; ++q)
                {
                    for (int k = 0; k < N; ++k)
                    {
                        // An all-pass whose delay holds another one.
                        auto& o = outer_[q][k]; auto& s = inner_[q][k]; const float e = o.at (no_[q][k]), p = s.at (ni_[q][k]), u = e - build_ * p; s.write (u); const float inside = p + build_ * u, w = v[q][k] - 0.5f * inside; o.write (w); v[q][k] = inside + 0.5f * w;
                    }
                    const float y = 0.55f * (v[q][0] - v[q][1] + v[q][2] - v[q][3]); (q == 0 ? a : b) += y;
                }
                // Each side mixes its own four; then the sides trade a quarter of their energy.
                for (int q = 0; q < 2; ++q) hadamard<N> (v[q]); for (int k = 0; k < N; ++k) { const float u = v[0][k], w = v[1][k]; v[0][k] = 0.866f * u - 0.5f * w; v[1][k] = 0.5f * u + 0.866f * w; }
                for (int q = 0; q < 2; ++q) { for (int k = 0; k < N; ++k) v[q][(size_t) k] += (k & 1 ? -0.62f : 0.62f) * feed[q]; line_[q].write (v[q]); }
            }
            if (isOn (gate))
            {
                level_ = std::max (level_ * fall_, (double) std::max (std::abs (l[i]), std::abs (r[i]))); if (level_ < 0.006) armed_ = true; if (armed_ && level_ > 0.016) { armed_ = false; open_ = holds_; }
                if (open_ > 0) { --open_; cut_ += 0.02f * (1.0f - cut_); } else cut_ = floor_ + close_ * (cut_ - floor_); a *= cut_; b *= cut_;
            }
            outL[i] = rooms * a + (mode != off ? 0.5f * voiceShare_[0] * ring_[0] : 0.0f) + echoes * (x[0] - sound[0]); outR[i] = rooms * b + (mode != off ? 0.5f * voiceShare_[1] * ring_[1] : 0.0f) + echoes * (x[1] - sound[1]);
        }
        change_.process (outL, outR, n);
    }

private:
    Bank<N> line_[2];
    Losses<N> loss_[2];
    Line outer_[2][N], inner_[2][N], front_[2], echo_[2], voice_[2];
    Chain<4> soft_[2];
    Shares tone_;
    Line held_[2];
    Turn lfo_, breath_;
    Glide time_, echoOn_, wetPart_, pre_, gap_, voiceOn_;
    Change change_;
    int no_[2][N] {}, ni_[2][N] {}, place_[2][kRow] {}, open_ = 0, holds_ = 0; float tall_[2][kRow] {}, stage_[2][4] {}, ring_[2] {}, build_ = 0.6f, early_ = 0.4f, late_ = 1.0f, soon_ = 0.0f, tail_ = 1.0f, close_ = 0.99f, floor_ = 0.0f, cut_ = 1.0f, back_ = 0.0f, again_ = 0.0f;
    Ease g_ { 0.5 }; int voiceNow_ = 0; float voiceShare_[2] {};
    double at_[2] {}, level_ = 0.0, fall_ = 0.99, grain_ = 0.0; bool armed_ = true;
};
} // namespace

void addFourInARow (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.four-in-a-row"; i.name = "Four in a Row";
    i.reference = "Alesis QuadraVerb";
    i.note = "Equaliser, pitch, delay and reverb behind each other as in its first configuration, with the parameters and scales of the manual: decay 0 to 99, diffusion and density 1 to 9, pre-delay with its own mix, decays of bass and treble that only get shorter, the gate with hold, release and level, five reverb types. "
             "What the numbers mean in seconds, and the algorithms, are not published and are our own. The equaliser has fixed corners. Mix, Level and Trails are added.";
    i.params = {
        choices ("type", "Reverb Type", { "Plate", "Room", "Chamber", "Hall", "Reverse" }, 3), linear ("decay", "Decay", Unit::none, 0.0f, 99.0f, 54.0f), linear ("predelay", "Pre-Delay", Unit::milliseconds, 1.0f, 140.0f, 14.0f), linear ("premix", "Pre-Delay Mix", Unit::none, -99.0f, 99.0f, 60.0f), linear ("diffusion", "Diffusion", Unit::none, 1.0f, 9.0f, 7.0f), linear ("density", "Density", Unit::none, 1.0f, 9.0f, 8.0f),
        linear ("low", "Low Decay", Unit::none, -60.0f, 0.0f, -6.0f), linear ("high", "High Decay", Unit::none, -60.0f, 0.0f, -14.0f), icon::toggle ("gate", "Gate", false), linear ("gatehold", "Gate Hold", Unit::none, 0.0f, 99.0f, 25.0f), linear ("gaterelease", "Gate Release", Unit::none, 0.0f, 99.0f, 10.0f), linear ("gatelevel", "Gated Level", Unit::none, 0.0f, 99.0f, 0.0f),
        choices ("pitch", "Pitch", { "Off", "Chorus", "Flange", "Detune", "Phase" }, 1), logParam ("speed", "Pitch Speed", Unit::hertz, 0.05f, 10.0f, 0.5f), icon::percent ("depth", "Pitch Depth", 40.0f), linear ("delay", "Delay", Unit::milliseconds, 1.0f, 1500.0f, 400.0f, true), icon::percent ("feedback", "Feedback", 25.0f, 0.0f, 99.0f), icon::percent ("delaymix", "Delay Level", 0.0f),
        linear ("bass", "EQ Low", Unit::decibel, -14.0f, 14.0f, 0.0f), linear ("middle", "EQ Mid", Unit::decibel, -14.0f, 14.0f, 0.0f), linear ("treble", "EQ High", Unit::decibel, -14.0f, 14.0f, 0.0f), icon::percent ("reverbmix", "Reverb Level", 80.0f), icon::percent ("mix", "Mix", 32.0f), icon::outLevel(), icon::tailSwitch(),
    };
    addBlock<FourInARow> (r, i);
}
} // namespace mr::reverb
