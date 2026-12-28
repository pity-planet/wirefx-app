// Swarm Taps: up to thirty-two reading places on two lines, all moving. A chorus with the taps close
// together, a cloud with them far apart, a reverse or gated reverb with a slope over them.
//
//   per side: in + way back -> drive -> four all-passes (diffusion) -> line -> up to 16 taps -> tone -> out
//   the way back leaves behind the last tap. Three slow and three fast sines, a third of a turn
//   apart, move the taps in turn, as in a string ensemble.
#include "../reverb/StudioParts.h"

namespace mr::modulation
{
namespace
{
using namespace reverb;
using namespace reverb::studio;

struct Swarm { const char* name; int taps; double slope, fast, reach, top; float cross; };    // per side; slope added; share of the fast sines; ms at full depth; Hz; to the other side
constexpr Swarm kSwarms[]
{
    { "Two Taps",      1,  0.0, 0.00, 5.0, 15000, 0.00f },
    { "Four Taps",     2,  0.0, 0.10, 5.0, 14000, 0.25f },
    { "Six Voices",    3,  0.0, 0.22, 4.0, 9000,  0.30f },
    { "Eight Spread",  4,  0.0, 0.10, 6.0, 13000, 0.35f },
    { "Sixteen",       8,  0.0, 0.08, 7.0, 13000, 0.35f },
    { "Swarm 32",      16, 0.0, 0.06, 7.0, 13000, 0.40f },
    { "Rising 32",     16, 0.9, 0.04, 6.0, 11000, 0.40f },
    { "Falling 32",    16, -0.8, 0.04, 6.0, 12000, 0.40f },
    { "Dark 32",       16, 0.2, 0.10, 9.0, 4200,  0.40f }
};

class SwarmTaps : public ReverbBlock
{
public:
    enum { modeP, mixP, delayP, spreadP, depthP, rateP, feedbackP, diffusionP, driveP, slopeP, cloudP, lowcutP, highcutP, widthP };
    using ReverbBlock::ReverbBlock;
    int numReadouts() const noexcept override { return 0; }
protected:
    void build() override
    {
        for (size_t c = 0; c < 2; ++c)
        {
            side_[c].line.prepare (2.2 * fs_);
            for (auto& a : side_[c].cloud) a.line.prepare (0.085 * fs_);
        }
        for (Glide* g : { &back_, &smear_, &drive_, &width_, &depth_ }) g->prepare (fs_, 35.0);
        for (auto& t : slow_) t.prepare (fs_);
        low_.prepare (fs_); high_.prepare (fs_); scene_.prepare (fs_);
        glide_ = 1.0 - std::exp (-kGrid / (0.12 * fs_));
    }
    void clear() noexcept override { forget(); low_.clear(); high_.clear(); scene_.rest(); for (auto& t : slow_) t.reset(); swarm_ = choice (modeP); }
    void settings (bool now) noexcept override
    {
        if (now) swarm_ = choice (modeP); else if (choice (modeP) != swarm_) scene_.ask();
        design (now);
        mix (value (mixP), 1.0);
        const double g = 0.0095 * value (feedbackP);
        trails (true, 0.4 + 0.001 * value (delayP) * (1.0 + 3.0 / std::max (0.02, -std::log10 (std::max (g, 0.001)))));
    }
    void tick() noexcept override
    {
        if (scene_.due()) { swarm_ = choice (modeP); forget(); design (true); }
        for (Glide* g : { &back_, &smear_, &drive_, &width_, &depth_ }) g->tick();
        low_.tick(); high_.tick();
        const Swarm& s = kSwarms[swarm_];
        slow_[0].rate (value (rateP)); slow_[1].rate (std::min (9.0, 6.3 * value (rateP)));
        for (auto& t : slow_) t.tick();
        double sway[6];
        for (int k = 0; k < 6; ++k) sway[k] = depth_.end() * (slow_[0].at (k / 6.0) + s.fast * slow_[1].at (k / 6.0 + 0.1));
        for (size_t c = 0; c < 2; ++c)
            for (int k = 0; k < s.taps; ++k)
            {
                Tap& p = side_[c].taps[(size_t) k];
                p.at.tick (glide_, sway[(2 * k + (c == 1 ? 3 : 0)) % 6]);
                p.gain += 0.05f * (p.goal - p.gain);
            }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        const Swarm& s = kSwarms[swarm_];
        const float* const in[2] { l, r };
        float gate[kGrid], back[kGrid], smear[kGrid], drive[kGrid], sum[2][kGrid], come[kGrid];
        for (int t = 0; t < n; ++t) { gate[t] = scene_.next(); come[t] = scene_.enter(); back[t] = back_.next(); smear[t] = smear_.next(); drive[t] = drive_.next(); }
        for (size_t c = 0; c < 2; ++c)
        {
            Side& a = side_[c];
            for (int t = 0; t < n; ++t)
            {
                float x = come[t] * in[c][t] + back[t] * a.held[(at_ + t) % kGrid];
                x = 1.6f * soften (0.625f * drive[t] * x) / std::sqrt (drive[t]);
                if (smear[t] > 0.0f) for (auto& p : a.cloud) x = p.process (x, smear[t]);
                float y = 0.0f, e = 0.0f;
                for (int k = 0; k < s.taps; ++k) { Tap& p = a.taps[(size_t) k]; e = a.line.soft (p.at.next()); y += p.gain * e; }
                a.line.write (x);
                a.last[t] = e; sum[c][t] = y;
            }
        }
        low_.process (sum[0], sum[1], n); high_.process (sum[0], sum[1], n);
        const float straight = std::sqrt (1.0f - s.cross * s.cross);
        for (int t = 0; t < n; ++t)
        {
            for (size_t c = 0; c < 2; ++c) { Side& a = side_[c]; a.tone += 0.35f * (a.last[t] - a.tone); a.held[(at_ + t) % kGrid] = gate[t] * a.tone; }
            const float a = straight * sum[0][t] - s.cross * sum[1][t], b = straight * sum[1][t] + s.cross * sum[0][t], w = width_.next(), m = 0.5f * (a + b), d = 0.5f * w * (a - b);
            outL[t] = gate[t] * (m + d); outR[t] = gate[t] * (m - d);
        }
        at_ = (at_ + n) % kGrid;
    }
private:
    struct Tap { Place at; float gain = 0.0f, goal = 0.0f; };
    struct Side { Line line; std::array<Still, 4> cloud; std::array<Tap, 16> taps; float held[kGrid] {}, last[kGrid] {}; float tone = 0.0f; };
    void forget() noexcept
    {
        for (auto& s : side_) { s.line.reset(); s.tone = 0.0f; for (auto& a : s.cloud) a.reset(); for (float& v : s.held) v = 0.0f; }
        at_ = 0;
    }
    void design (bool now) noexcept
    {
        const Swarm& s = kSwarms[swarm_];
        static constexpr double kCloud[2][4] { { 0.0061, 0.0103, 0.0173, 0.0257 }, { 0.0067, 0.0097, 0.0181, 0.0243 } };
        const double base = 0.001 * value (delayP) * fs_, spread = 0.01 * value (spreadP), slope = std::clamp (0.01 * value (slopeP) + s.slope, -1.0, 1.0);
        dsp::Noise random (0x2F8Du);
        for (size_t c = 0; c < 2; ++c)
        {
            Side& a = side_[c];
            double e = 0.0;
            for (int k = 0; k < s.taps; ++k)
            {
                // taps lie between a part of the delay and all of it, uneven so that nothing beats
                const double x = s.taps == 1 ? 1.0 : ((double) k + 1.0 - (k + 1 < s.taps ? 0.4 * (0.5 + 0.5 * random.next()) : 0.03 * (double) c)) / s.taps;
                Tap& p = a.taps[(size_t) k];
                p.at.set (std::max (6.0, base * (1.0 - spread * (1.0 - x))) + 0.0012 * s.reach * 0.01 * value (depthP) * fs_, now);
                const double db = slope >= 0.0 ? -30.0 * slope * (1.0 - x) : 30.0 * slope * x;
                p.goal = (float) (std::pow (10.0, db / 20.0) * (s.taps > 3 && random.next() < 0.0 ? -1.0 : 1.0)); e += (double) p.goal * p.goal;
            }
            for (int k = 0; k < s.taps; ++k) { Tap& p = a.taps[(size_t) k]; p.goal *= (float) (1.0 / std::sqrt (e)); if (now) p.gain = p.goal; }
            for (size_t k = 0; k < 4; ++k) a.cloud[k].delay = std::max (20, (int) (kCloud[c][k] * 0.03 * std::max (value (cloudP), 4.0) * fs_));
        }
        back_.set (0.0095 * value (feedbackP)); smear_.set (0.0074 * value (diffusionP)); drive_.set (dsp::dbToGain (value (driveP))); width_.set (0.01 * value (widthP));
        depth_.set (0.00001 * value (depthP) * s.reach * fs_ * std::pow (0.4 / std::max (0.1, (double) value (rateP)), 0.7));
        low_.set (value (lowcutP), ! atMin (lowcutP), now); high_.set (std::min ({ s.top, (double) value (highcutP), 0.45 * fs_ }), true, now);
        if (now) for (Glide* g : { &back_, &smear_, &drive_, &width_, &depth_ }) g->snap();
    }
    std::array<Side, 2> side_;
    std::array<Turn, 2> slow_;
    Glide back_, smear_, drive_, width_, depth_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
    Scene scene_;
    double glide_ = 0.01;
    int swarm_ = 0, at_ = 0;
};
} // namespace

void addStudioFlanges (Registry&);          // StudioFlanges.cpp

// Both studio movers.
void addStudioMovers (Registry& r)
{
    std::vector<std::string> names;
    for (const auto& s : kSwarms) names.push_back (s.name);
    addTo<SwarmTaps> (r, "Modulation", { "modulation.swarm-taps", "Swarm Taps", "", "Valhalla DSP UberMod",
        "Two to thirty-two moving taps with diffusion and drive in front: chorus, ensemble, clouds, reverse and gated reverbs. Our own design after the published behaviour.",
        Method::behavioural,
        { choices ("mode", "Mode", names, 4), percent ("mix", "Mix", 42.0f), logParam ("delay", "Delay", Unit::milliseconds, 2.0f, 2000.0f, 90.0f, true), percent ("spread", "Spread", 85.0f),
          percent ("depth", "Depth", 45.0f), logParam ("rate", "Rate", Unit::hertz, 0.02f, 8.0f, 0.45f, true), percent ("feedback", "Feedback", 20.0f), percent ("diffusion", "Diffusion", 35.0f),
          linear ("drive", "Drive", Unit::decibel, 0.0f, 24.0f, 3.0f), percent ("slope", "Slope", 0.0f, -100.0f, 100.0f), percent ("diffsize", "Diff Size", 40.0f),
          lowCutParam (60.0f), highCutParam (13000.0f), percent ("width", "Width", 100.0f) } });
    addStudioFlanges (r);
}
} // namespace mr::modulation
