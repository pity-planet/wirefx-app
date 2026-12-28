// Matrix Chamber: the slim rack of 1985. One ring of six stations that both channels share, half a turn apart, and in
// front of it a row of six echoes with places of their own. Every station is a pair of all-passes and a delay; the
// first of each pair breathes: that is the chorus that keeps the rich programs alive.
//   in > six echoes (left and right in turn, with feedback) > roll-off > diffusion > station 1 > 2 > 3 > 4 > 5 > 6 > back to 1
#include "IconCells.h"

namespace mr::reverb
{
namespace
{
using namespace icon;

struct Room { const char* name; double size, high, build, early; bool steady; };
constexpr Room kRooms[4] { { "Concert Hall", 1.00, 0.22, 0.52, 0.45, false }, { "Rich Chamber", 0.52, 0.30, 0.64, 0.75, false }, { "Rich Plate", 0.40, 0.42, 0.70, 0.95, false }, { "Infinite", 0.90, 0.35, 0.62, 0.40, true } };

class MatrixChamber : public ReverbBlock
{
public:
    enum Param { program, mix, decay, size, bass, crossover, rolloff, diffusion, definition, chorus, chorusrate, predelay, echotime, echolevel, echoback, hold, level, trails };
    static constexpr int S = 6;
    using ReverbBlock::ReverbBlock;

protected:
    static constexpr double kFirst[S] { 17.3, 23.9, 14.7, 19.9, 26.3, 12.9 }, kSecond[S] { 41.1, 36.7, 47.3, 38.9, 44.7, 34.1 }, kDelay[S] { 61.7, 73.3, 55.1, 67.9, 79.1, 58.3 };
    void build() override
    {
        for (int s = 0; s < S; ++s) { first_[s].prepare (0.001 * kFirst[s] * kMost * fs_ + 0.004 * fs_); second_[s].prepare (0.001 * kSecond[s] * kMost * fs_); delay_[s].prepare (0.001 * kDelay[s] * kMost * fs_); }
        for (int c = 0; c < 2; ++c) { echo_[c].prepare (1.35 * fs_); spread_[c].prepare (fs_, c == 0 ? std::array<double, 3> { 4.3, 7.9, 12.7 } : std::array<double, 3> { 5.1, 6.7, 13.9 }); }
        turn_.prepare (fs_); change_.prepare (fs_); top_.prepare (fs_); wait_.prepare (fs_, 40.0); gap_.prepare (fs_, 60.0); shade_.prepare (fs_, 20.0); open_.prepare (fs_, 15.0);
    }
    static constexpr double kMost = 1.75;
    void clear() noexcept override
    {
        for (int s = 0; s < S; ++s) { first_[s].clear(); second_[s].clear(); delay_[s].clear(); at_[s].jump (std::max (8.0, len_[0][s])); } for (int c = 0; c < 2; ++c) { echo_[c].clear(); spread_[c].clear(); } top_.clear(); loss_.clear(); turn_.reset();
    }
    void settings (bool now) noexcept override
    {
        change_.ask (choice (program), now); reverb::ReverbBlock::mix (value (mix), dsp::dbToGain (value (level))); aim (now);
    }
    void aim (bool now) noexcept
    {
        const auto& p = kRooms[change_.program()]; const double k = p.size * (0.45 + 0.013 * value (size)), t = p.steady || isOn (hold) ? kNever : value (decay); double all = 0.0; loss_.corners (fs_, value (crossover), 5200.0);
        for (int s = 0; s < S; ++s)
        {
            len_[0][s] = prime (0.001 * kFirst[s] * k * fs_); len_[1][s] = prime (0.001 * kSecond[s] * k * fs_); len_[2][s] = prime (0.001 * kDelay[s] * k * fs_);
            const double sum = 1.25 * (len_[0][s] + len_[1][s]) + len_[2][s]; all += sum; loss_.set (s, sum, t, value (bass), p.high); for (int c = 0; c < 2; ++c) glide_[(size_t) (2 * s + c)].set (len_[c + 1][s], now); if (now) { at_[s].jump (len_[0][s]); now_[s] = len_[2][s]; }
        }
        if (now) loss_.jump();
        // Definition thins the second all-pass out: single reflections stay to be heard for longer.
        g1_ = (float) (0.25 + 0.0048 * value (diffusion)); g2_ = (float) (p.build * (1.0 - 0.0075 * value (definition))); top_.set (value (rolloff), now);
        if (now) { g1_.jump(); g2_.jump(); } swing_ = 0.0011 * fs_ * 0.01 * value (chorus) * (p.size > 0.9 ? 1.2 : 1.0); turn_.rate (value (chorusrate)); early_ = (float) p.early; keep_ = p.steady || isOn (hold);
        wait_.set (0.001 * value (predelay) * fs_ + 2.0); gap_.set (0.001 * value (echotime) * fs_); shade_.set (0.01 * value (echolevel)); if (now) { wait_.snap(); gap_.snap(); shade_.snap(); } back_ = (float) (0.0092 * value (echoback)); open_.set (keep_ && isOn (hold) ? 0.0 : p.steady ? 0.45 : 1.0); if (now) open_.snap();
        const double shown = keep_ ? 25.0 : t; trim (0.95 * evened (0.5 * all / fs_, shown)); reverb::ReverbBlock::trails (isOn (trails), keep_ ? 60.0 : 1.1 * t * std::max (1.0, value (bass)) + 0.002 * value (echotime) * value (echoback) * 0.1);
        for (int b = 0; b < kBands; ++b) show (b, loss_.decay (0, 1.25 * (len_[0][0] + len_[1][0]) + len_[2][0], kBandHz[b]));
    }
    // A room that never lets go is filled up in the end: far above full scale it gives way.
    static float bounded (float x) noexcept { const float a = std::abs (x); return a <= 1.0f ? x : std::copysign (1.0f + 0.7f * std::tanh ((a - 1.0f) / 0.7f), x); }
    // A length that rests is read on its sample; one that is turned, between two.
    static float glided (const Line& l, Slide& g, double& at) noexcept { at = std::clamp (g.next(), 4.0, (double) l.room() - 2.0); return g.rests() ? l.at ((int) std::lround (at)) : l.read (at); }
    void tick() noexcept override
    {
        if (change_.tick()) { emptied(); clear(); aim (true); }
        loss_.tick(); g1_.tick(); g2_.tick(); turn_.tick(); top_.tick(); wait_.tick(); gap_.tick(); shade_.tick(); open_.tick(); for (auto& g : glide_) g.tick();
        for (int s = 0; s < S; ++s) at_[s].aim (std::max (6.0, at_[s].at + std::clamp (len_[0][s] + (keep_ ? 0.4 : 1.0) * swing_ * turn_.at (s * 0.1618 + (s & 1 ? 0.5 : 0.0)) - at_[s].at, -0.4 * kGrid, 0.4 * kGrid)));
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        constexpr float place[6] { 1.0f, 0.667f, 0.5f, 0.833f, 0.333f, 0.75f }, height[6] { 0.8f, 0.7f, 0.62f, 0.55f, 0.5f, 0.45f };
        for (int i = 0; i < n; ++i)
        {
            const double wait = wait_.next(), gap = gap_.next(); const float shade = shade_.next(); float in[2], heard[2] {};
            for (int c = 0; c < 2; ++c) { const Line& e = echo_[c]; in[c] = e.read (wait); for (int k = 0; k < 6; ++k) heard[k & 1] += (((k >> 1) & 1) == c ? 1.0f : 0.35f) * height[k] * e.at (std::min (e.room(), (int) (wait + place[k] * gap) + 1)); }
            const float again[2] { echo_[1].at (std::min (echo_[1].room(), (int) gap + 1)), echo_[0].at (std::min (echo_[0].room(), (int) gap + 1)) }; echo_[0].write (l[i] + back_ * again[0]); echo_[1].write (r[i] + back_ * again[1]);
            const float open = open_.next(); float feed[2]; for (int c = 0; c < 2; ++c) feed[c] = open * spread_[c].process (top_.low (c, in[c] + shade * heard[c]), g1_);
            alignas (32) float v[S]; for (int s = 0; s < S; ++s) v[s] = glided (delay_[s], glide_[(size_t) (2 * s + 1)], now_[s]);
            loss_.process (v); float next[S];
            for (int s = 0; s < S; ++s)
            {
                // Left enters at stations 1 and 4, right at 2 and 5: they meet before one turn is done.
                float x = v[(s + 5) % S] + (s == 0 ? feed[0] : s == 1 ? feed[1] : s == 3 ? -0.7f * feed[0] : s == 4 ? -0.7f * feed[1] : 0.0f);
                const float d = first_[s].read (at_[s].next()), u = x - g1_ * d; first_[s].write (u); x = d + g1_ * u;
                double unused = 0.0; const float e = glided (second_[s], glide_[(size_t) (2 * s)], unused), w = x - g2_ * e; second_[s].write (w); next[s] = bounded (e + g2_ * w); delay_[s].write (next[s]);
            }
            const auto tap = [this] (int s, float share) { return glide_[(size_t) (2 * s + 1)].rests() ? delay_[s].at (2 + (int) (share * now_[s])) : delay_[s].read (2.0 + share * now_[s]); };
            outL[i] = 0.5f * (early_ * (next[0] - 0.6f * next[3]) + tap (1, 0.31f) - tap (3, 0.57f) + tap (4, 0.73f) - tap (5, 0.22f) + 0.7f * tap (2, 0.88f)) + shade * 0.35f * heard[0];
            outR[i] = 0.5f * (early_ * (next[1] - 0.6f * next[4]) + tap (2, 0.27f) - tap (4, 0.51f) + tap (5, 0.79f) - tap (0, 0.18f) + 0.7f * tap (3, 0.91f)) + shade * 0.35f * heard[1];
        }
        change_.process (outL, outR, n);
    }

private:
    struct Move { double at = 8.0, step = 0.0; void jump (double v) noexcept { at = v; step = 0.0; } void aim (double v) noexcept { step = (v - at) / kGrid; } double next() noexcept { const double v = at; at += step; return v; } };
    Line first_[S], second_[S], delay_[S], echo_[2];
    Chain<3> spread_[2];
    Losses<S> loss_;
    Move at_[S];
    std::array<Slide, 2 * S> glide_;
    Glide wait_, gap_, shade_;
    Turn turn_;
    Change change_;
    SoftPole top_;
    double len_[3][S] {}, now_[S] {}, swing_ = 0.0;
    Ease g1_ { 0.5 }, g2_ { 0.5 }; float early_ = 0.5f, back_ = 0.0f; Glide open_; bool keep_ = false;
};
} // namespace

void addMatrixChamber (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.matrix-chamber"; i.name = "Matrix Chamber";
    i.reference = "Lexicon PCM 70";
    i.note = "Concert Hall, Rich Chamber, Rich Plate and Infinite with the parameters of the original: size, bass multiply, crossover, roll-off, diffusion, definition, chorus, and the row of six echoes in front of the reverb, here with one time, one level and one feedback for all. "
             "The algorithms are not published; the ring, all lengths and depths are our own. Its delay and chord programs are left out. Hold, Level and Trails are added.";
    i.params = {
        choices ("program", "Program", { "Concert Hall", "Rich Chamber", "Rich Plate", "Infinite" }, 1), icon::percent ("mix", "Mix", 26.0f), logParam ("decay", "Reverb Time", Unit::seconds, 0.3f, 60.0f, 2.1f), icon::percent ("size", "Size", 45.0f), logParam ("bass", "Bass Multiply", Unit::ratio, 0.2f, 4.0f, 1.25f), logParam ("crossover", "Crossover", Unit::hertz, 100.0f, 10000.0f, 600.0f),
        logParam ("rolloff", "HF Roll-Off", Unit::hertz, 500.0f, 15000.0f, 8200.0f), icon::percent ("diffusion", "Diffusion", 80.0f), icon::percent ("definition", "Definition", 25.0f), icon::percent ("chorus", "Chorus Depth", 40.0f), logParam ("chorusrate", "Chorus Rate", Unit::hertz, 0.05f, 5.0f, 0.55f), linear ("predelay", "Pre-Delay", Unit::milliseconds, 0.0f, 400.0f, 12.0f),
        linear ("echotime", "Echo Time", Unit::milliseconds, 10.0f, 900.0f, 380.0f, true), icon::percent ("echolevel", "Echo Level", 0.0f), icon::percent ("echoback", "Echo Feedback", 20.0f), icon::toggle ("hold", "Hold", false), icon::outLevel(), icon::tailSwitch(),
    };
    addBlock<MatrixChamber> (r, i);
}
} // namespace mr::reverb
