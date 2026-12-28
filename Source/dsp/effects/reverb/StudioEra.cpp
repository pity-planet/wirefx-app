// Era Rack: the digital halls and plates of the seventies and eighties, and what they became.
//
//   in -> converters -> pre-delay -> four all-passes per side
//        -> a ring of four arms, each [ moving all-pass, all-pass, moving line, loss ];
//           opposite arms trade energy through a rotation, left enters arms 0 and 2, right 1 and 3
//        -> per side six taps along the lines, near ones for a sudden start, far ones for a slow one
//
// The programmes change lengths, all-pass gains, and what moves the ring: turning sines, a random
// walk or a chaotic system. "Gated" does not use the ring at all but a burst of taps under an envelope.
#include "StudioParts.h"

namespace mr::reverb
{
namespace
{
using namespace studio;

struct Lengths { double line[4], first[4], second[4]; };    // ms
constexpr Lengths kSets[]
{
    { { 97.3, 113.9, 89.1, 121.7 }, { 23.9, 31.3, 27.1, 35.9 }, { 61.7, 53.3, 67.9, 47.9 } },      // hall
    { { 61.1, 71.9, 55.7, 79.3 },   { 14.3, 19.7, 16.9, 21.1 }, { 41.3, 35.9, 45.7, 31.9 } },      // plate
    { { 33.7, 41.3, 29.1, 47.9 },   { 9.1, 12.7, 10.3, 14.3 },  { 23.3, 19.1, 26.9, 17.3 } },      // room
    { { 43.9, 52.7, 38.9, 58.3 },   { 17.3, 21.7, 19.1, 24.1 }, { 36.1, 31.3, 39.7, 28.1 } },      // chamber
    { { 151.3, 181.1, 139.9, 197.3 }, { 47.3, 61.1, 53.9, 67.3 }, { 103.9, 89.7, 113.1, 79.9 } }   // space
};
enum Mover { sines, walk, chaos };
struct Programme
{
    const char* name; int set; double scale; float in, loop; Mover mover; double speed, depth;
    double low, high; float slow, dirt, gain;               // decay of bass and treble against the knobs; start; roughness; level
};
constexpr Programme kProgrammes[]
{
    { "Concert Hall",    0, 1.00, 0.68f, 0.56f, sines, 1.0, 1.0, 1.10, 0.85, 0.45f, 0.0f, 1.0f },
    { "Bright Hall",     0, 0.92, 0.60f, 0.50f, sines, 1.4, 1.3, 0.95, 1.35, 0.25f, 0.0f, 1.0f },
    { "Plate",           1, 1.10, 0.76f, 0.62f, sines, 1.2, 0.8, 0.85, 1.20, 0.00f, 0.0f, 1.0f },
    { "Room",            2, 1.25, 0.62f, 0.52f, sines, 1.0, 0.7, 1.00, 1.00, 0.10f, 0.0f, 1.0f },
    { "Chamber",         3, 1.20, 0.72f, 0.66f, sines, 0.8, 0.5, 1.00, 1.00, 0.05f, 0.0f, 1.0f },
    { "Random Space",    4, 0.95, 0.70f, 0.62f, walk,  1.0, 1.6, 1.00, 0.95, 0.75f, 0.0f, 1.0f },
    { "Chorus Space",    4, 0.88, 0.70f, 0.60f, sines, 1.7, 2.4, 1.00, 1.05, 0.70f, 0.0f, 1.0f },
    { "Ambience",        2, 0.80, 0.74f, 0.45f, walk,  1.2, 0.8, 0.80, 1.20, 0.00f, 0.0f, 1.0f },
    { "Sanctuary",       0, 1.35, 0.72f, 0.64f, sines, 0.6, 0.9, 1.25, 0.70, 0.60f, 0.3f, 1.0f },
    { "Dirty Hall",      0, 1.05, 0.64f, 0.56f, sines, 1.3, 1.8, 1.10, 0.80, 0.40f, 1.0f, 1.0f },
    { "Dirty Plate",     1, 1.05, 0.74f, 0.60f, sines, 1.5, 1.6, 0.90, 1.00, 0.00f, 1.0f, 1.0f },
    { "Smooth Plate",    1, 1.12, 0.80f, 0.66f, walk,  0.8, 0.8, 0.90, 1.10, 0.05f, 0.0f, 1.0f },
    { "Smooth Room",     2, 1.15, 0.78f, 0.62f, walk,  0.8, 0.7, 1.00, 0.95, 0.10f, 0.0f, 1.0f },
    { "Smooth Random",   3, 1.30, 0.78f, 0.66f, walk,  0.7, 1.2, 1.00, 0.95, 0.35f, 0.0f, 1.0f },
    { "Gated",           1, 1.00, 0.76f, 0.50f, sines, 1.0, 0.5, 1.00, 1.00, 0.50f, 0.0f, 1.0f },
    { "Chaotic Hall",    0, 1.12, 0.66f, 0.58f, chaos, 1.0, 2.6, 1.10, 0.80, 0.45f, 0.5f, 1.0f },
    { "Chaotic Chamber", 3, 1.05, 0.72f, 0.64f, chaos, 1.1, 2.0, 1.00, 0.90, 0.05f, 0.5f, 1.0f }
};
constexpr int kProgrammeCount = (int) std::size (kProgrammes), kGated = 14;

class EraRing
{
public:
    struct Dials
    {
        int programme = 0, era = 1;                         // 0: seventies, 1: eighties, 2: now
        double decay = 2.5, preMs = 10.0, size = 1.0, attack = 0.5, rate = 0.5, depth = 0.4, early = 1.0, late = 1.0;
        double low = 1.2, lowHz = 300.0, high = 0.5, highHz = 5000.0;
    };
    void prepare (double fs)
    {
        fs_ = fs;
        const double ms = 0.001 * fs;
        for (auto& a : arm_) { a.line.prepare (197.3 * 2.0 * 1.4 * ms + 400.0); a.first.line.prepare (67.3 * 2.0 * 1.4 * ms + 400.0); a.second.line.prepare (113.1 * 2.0 * 1.4 * ms); }
        for (size_t c = 0; c < 2; ++c)
        {
            static constexpr double kFront[2][4] { { 4.13, 6.71, 11.27, 17.83 }, { 4.51, 6.19, 11.93, 16.97 } };
            for (size_t k = 0; k < 4; ++k) { front_[c][k].line.prepare (20.0 * ms); front_[c][k].delay = (int) (kFront[c][k] * ms); }
            burst_[c].prepare (0.62 * fs);
        }
        pre_.prepare (fs, 500.0); bandA_.prepare (fs); bandB_.prepare (fs); scene_.prepare (fs);
        for (auto& t : turn_) t.prepare (fs);
        walk_.prepare (fs, 0x2E71u);
        slow_.prepare (fs, 60.0); g1_.prepare (fs, 40.0); gIn_.prepare (fs, 40.0); level_.prepare (fs, 60.0);
        glide_ = 1.0 - std::exp (-kGrid / (0.06 * fs));
    }
    void clear() noexcept
    {
        forget(); pre_.clear(); bandA_.clear(); bandB_.clear(); scene_.rest(); walk_.reset();
        for (size_t i = 0; i < turn_.size(); ++i) turn_[i].reset();
        x_ = 0.7; y_ = 0.3; z_ = 24.0;
    }
    void set (const Dials& d, bool now) noexcept
    {
        const bool other = d.programme != d_.programme;
        d_ = d;
        if (other && ! now) scene_.ask(); else if (now) playing_ = d.programme;
        pre_.set (d.preMs, now);
        bandA_.set (d.era == 0 ? 7600.0 : 10800.0, d.era < 2, now); bandB_.set (d.era == 0 ? 8600.0 : 11500.0, d.era < 2, now);
        design (now);
    }
    void tick() noexcept
    {
        if (scene_.due()) { playing_ = d_.programme; forget(); design (true); }
        bandA_.tick(); bandB_.tick();
        for (Glide* g : { &slow_, &g1_, &gIn_, &level_ }) g->tick();
        const Programme& p = kProgrammes[playing_];
        const double rate = d_.rate * p.speed, reach = 0.0011 * fs_ * d_.depth * p.depth * std::pow (0.5 / std::max (rate, 0.1), 0.6) * (d_.era == 0 ? 1.5 : 1.0);
        double m[8] {};
        if (p.mover == sines)
        {
            static constexpr double kRates[4] { 0.79, 1.13, 0.93, 1.31 };
            for (size_t i = 0; i < 4; ++i) { turn_[i].rate (kRates[i] * rate); turn_[i].tick(); m[i] = turn_[i].at(); m[i + 4] = 0.6 * turn_[i].at (0.31); }
        }
        else if (p.mover == walk) { walk_.pace (0.42 / rate); walk_.tick(); for (int i = 0; i < 8; ++i) m[i] = walk_.at (i); }
        else
        {
            const double h = std::min (0.02, 2.2 * rate * kGrid / fs_);   // a slow weather system
            const double dx = 10.0 * (y_ - x_), dy = x_ * (28.0 - z_) - y_, dz = x_ * y_ - 2.667 * z_;
            x_ += h * dx; y_ += h * dy; z_ += h * dz;
            const double a = x_ / 20.0, b = y_ / 27.0, c = (z_ - 24.0) / 22.0;
            m[0] = a; m[1] = -b; m[2] = c; m[3] = -a; m[4] = 0.6 * b; m[5] = -0.6 * c; m[6] = -0.6 * a; m[7] = 0.6 * c;
        }
        for (size_t i = 0; i < 4; ++i)
        {
            double u = reach * m[i], v = 0.5 * reach * m[i + 4];
            if (d_.era == 0) { u = 0.25 * std::round (4.0 * u); v = 0.25 * std::round (4.0 * v); }   // no finer than those machines could
            arm_[i].first.at.tick (glide_, u); arm_[i].at.tick (glide_, v); arm_[i].second.at.tick (glide_);
            arm_[i].loss.tick();
        }
    }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept
    {
        float a[kGrid], b[kGrid];
        for (int i = 0; i < n; ++i) { a[i] = l[i]; b[i] = r[i]; }
        bandA_.process (a, b, n); bandB_.process (a, b, n);
        pre_.process (a, b, n);
        const Programme& p = kProgrammes[playing_];
        const float dirt = 0.0035f * p.dirt + (d_.era == 0 ? 0.0012f : (d_.era == 1 ? 0.0005f : 0.0f)), g2 = -0.85f;
        const bool gated = playing_ == kGated;
        for (int t = 0; t < n; ++t)
        {
            const float in = gIn_.next(), g = g1_.next(), slow = slow_.next(), w = scene_.next() * level_.next(), come = scene_.enter();
            float x = come * a[t], y = come * b[t];
            for (size_t k = 0; k < 4; ++k) { x = front_[0][k].process (x, in); y = front_[1][k].process (y, in); }
            float sl = 0.0f, sr = 0.0f;
            if (gated)
            {
                burst_[0].write (x); burst_[1].write (y);
                for (size_t k = 0; k < kTaps; ++k) { sl += is_.envelope[k] * sign_[0][k] * burst_[0].tap (is_.spot[0][k]); sr += is_.envelope[k] * sign_[1][k] * burst_[1].tap (is_.spot[1][k]); }
                if (age_ < 1.0f)         // the burst before it, while this one comes up
                {
                    float ol = 0.0f, od = 0.0f; for (size_t k = 0; k < kTaps; ++k) { ol += was_.envelope[k] * sign_[0][k] * burst_[0].tap (was_.spot[0][k]); od += was_.envelope[k] * sign_[1][k] * burst_[1].tap (was_.spot[1][k]); }
                    sl = ol + age_ * (sl - ol); sr = od + age_ * (sr - od); age_ = std::min (1.0f, age_ + (float) (1.0 / (0.025 * fs_)));
                }
                else if (waits_) { waits_ = false; was_ = is_; is_ = next_; age_ = 0.0f; }
                outL[t] = w * sl; outR[t] = w * sr;
                continue;
            }
            float e[4], v[4];
            double at[4];
            for (size_t i = 0; i < 4; ++i)
            {
                at[i] = arm_[i].at.next(); e[i] = arm_[i].line.read (at[i]);
                v[i] = arm_[i].loss.process (e[i]);
                if (dirt > 0.0f) v[i] += dirt * v[i] * (float) noise_.next();
            }
            // opposite arms trade
            const float v0 = kC * v[0] - kS * v[2], v2 = kS * v[0] + kC * v[2], v1 = kC * v[1] - kS * v[3], v3 = kS * v[1] + kC * v[3];
            const float into[4] { v3 + 0.7071f * x, v0 + 0.7071f * y, v1 - 0.7071f * x, v2 - 0.7071f * y };
            float near[4], far[4];
            for (size_t i = 0; i < 4; ++i)
            {
                float z = arm_[i].first.process (into[i], g);
                near[i] = z;
                z = arm_[i].second.process (z, g2 * g);
                far[i] = arm_[i].line.soft (0.43 * at[i]);
                arm_[i].line.write (z);
            }
            const float early = 1.0f - 0.8f * slow, late = 0.45f + 0.55f * slow;
            sl = early * (near[0] - near[1] - 0.8f * far[2]) + late * (e[0] + e[3] - e[2]) + 0.6f * far[1];
            sr = early * (near[1] + near[2] - 0.8f * far[3]) + late * (e[1] - e[2] + 0.7f * e[0]) - 0.6f * far[0];
            outL[t] = w * sl; outR[t] = w * sr;
        }
    }
    double tail() const noexcept { return d_.programme == kGated ? 0.9 + 0.001 * d_.preMs : d_.decay * std::max ({ 1.0, d_.low, d_.high }) + 0.001 * d_.preMs + 0.4; }

private:
    static constexpr float kC = 0.8253f, kS = 0.5646f;
    static constexpr size_t kTaps = 28;
    struct Arm { Pass first, second; Line line; Place at; Loss loss; };

    void forget() noexcept
    {
        for (auto& a : arm_) { a.line.reset(); a.first.line.reset(); a.second.line.reset(); a.loss.reset(); }
        for (auto& c : front_) for (auto& s : c) s.reset();
        for (auto& b : burst_) b.reset();
    }
    void design (bool now) noexcept
    {
        const Programme& p = kProgrammes[playing_];
        const Lengths& s = kSets[p.set];
        const double scale = p.scale * d_.size * 0.001 * fs_;
        const Decay decay ({ d_.decay, d_.low * p.low, d_.lowHz, std::min (1.0, d_.high * p.high * (d_.era == 0 ? 0.8 : 1.0)), d_.highHz }, fs_);
        double all = 0.0;
        for (size_t i = 0; i < 4; ++i)
        {
            const double a = s.line[i] * scale, b = s.first[i] * scale, c = s.second[i] * scale, sum = (a + b + c) / fs_;
            arm_[i].at.set (a, now); arm_[i].first.at.set (b, now); arm_[i].second.at.set (c, now);
            arm_[i].loss.set (decay.at (sum), now);
            all += 0.25 * sum;
        }
        slow_.set (std::clamp (p.slow + 1.2 * (d_.attack - 0.5), 0.0, 1.0));
        gIn_.set (std::min (0.82, p.in * d_.early)); g1_.set (std::min (0.75, p.loop * d_.late));
        const double kept = std::pow (10.0, -6.0 * all / std::min (d_.decay, 14.0));
        level_.set (playing_ == kGated ? 1.05 : 0.60 * std::pow (1.0 - kept, 0.4) * p.gain);
        if (now) for (Glide* g : { &slow_, &gIn_, &g1_, &level_ }) g->snap();

        // the burst: from cut off (attack 0) over flat to backwards (1)
        dsp::Noise random (0x91D3u);
        const double span = std::min (0.6, 0.26 * d_.size * std::clamp (d_.decay / 2.5, 0.4, 2.0)) * fs_;
        double e = 0.0;
        for (size_t k = 0; k < kTaps; ++k)
        {
            const double x = ((double) k + 0.5) / kTaps, db = d_.attack < 0.5 ? -40.0 * (0.5 - d_.attack) * x : -44.0 * (d_.attack - 0.5) * (1.0 - x);
            for (size_t c = 0; c < 2; ++c) { next_.spot[c][k] = 1 + (int) (span * std::clamp (x + 0.4 * random.next() / kTaps, 0.0, 1.0)); sign_[c][k] = random.next() > 0.0 ? 1.0f : -1.0f; }
            next_.envelope[k] = (float) std::pow (10.0, db / 20.0); e += next_.envelope[k] * next_.envelope[k];
        }
        for (float& v : next_.envelope) v *= (float) (1.0 / std::sqrt (e));
        if (now) { is_ = next_; age_ = 1.0f; waits_ = false; } else waits_ = next_.spot != is_.spot || next_.envelope != is_.envelope;
    }

    double fs_ = 48000.0, glide_ = 0.01, x_ = 0.7, y_ = 0.3, z_ = 24.0;
    Dials d_;
    int playing_ = 0;
    std::array<Arm, 4> arm_;
    std::array<std::array<Still, 4>, 2> front_;
    std::array<Line, 2> burst_;
    struct Burst { std::array<std::array<int, kTaps>, 2> spot {}; std::array<float, kTaps> envelope {}; };
    Burst is_, was_, next_; float age_ = 1.0f; bool waits_ = false;
    std::array<std::array<float, kTaps>, 2> sign_ {};
    PreDelay pre_;
    Cut bandA_ { Cut::Kind::high }, bandB_ { Cut::Kind::high };
    std::array<Turn, 4> turn_;
    Drift<8> walk_;
    dsp::Noise noise_ { 0x44E1u };
    Glide slow_, g1_, gIn_, level_;
    Scene scene_;
};

class StudioEra : public ReverbBlock
{
public:
    enum { modeP, mixP, decayP, preP, sizeP, eraP, attackP, depthP, rateP, bassP, bassHzP, highP, highHzP, earlyP, lateP, lowcutP, highcutP };
    using ReverbBlock::ReverbBlock;
protected:
    void build() override          { ring_.prepare (fs_); low_.prepare (fs_); high_.prepare (fs_); }
    void clear() noexcept override { ring_.clear(); low_.clear(); high_.clear(); }
    void settings (bool now) noexcept override
    {
        EraRing::Dials d;
        d.programme = choice (modeP); d.era = choice (eraP); d.decay = value (decayP); d.preMs = value (preP); d.size = 0.02 * std::max (value (sizeP), 10.0); d.attack = 0.01 * value (attackP);
        d.rate = value (rateP); d.depth = 0.01 * value (depthP); d.low = value (bassP); d.lowHz = value (bassHzP); d.high = value (highP); d.highHz = value (highHzP);
        d.early = 0.02 * value (earlyP); d.late = 0.02 * value (lateP);
        ring_.set (d, now);
        low_.set (value (lowcutP), ! atMin (lowcutP), now); high_.set (std::min (value (highcutP), 0.45 * fs_), ! atMax (highcutP), now);
        levels (std::min (1.0, 2.0 - 0.02 * value (mixP)), 1.7 * std::min (1.0, 0.02 * value (mixP)));   // the room may be louder than the note
        trails (true, ring_.tail());
        const Decay curve ({ d.decay, d.low, d.lowHz, d.high, d.highHz }, fs_);
        for (int b = 0; b < kBands; ++b) show (b, 60.0 * 0.05 / std::max (1.0e-6, curve.loss (curve.at (0.05), b)));
    }
    void tick() noexcept override { ring_.tick(); low_.tick(); high_.tick(); }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        ring_.run (l, r, outL, outR, n);
        low_.process (outL, outR, n); high_.process (outL, outR, n);
    }
private:
    EraRing ring_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
};
} // namespace

void addStudioEra (Registry& r)
{
    std::vector<std::string> names;
    for (const auto& p : kProgrammes) names.push_back (p.name);
    addTo<StudioEra> (r, "Reverb", { "reverb.era-rack", "Era Rack", "", "Valhalla DSP VintageVerb",
        "Seventeen programmes in the manner of early digital reverbs, with the converters and the movement of three eras. Our own design, a ring of four arms, after the published behaviour.",
        Method::behavioural,
        { choices ("mode", "Mode", names, 0), percent ("mix", "Mix", 42.0f), logParam ("decay", "Decay", Unit::seconds, 0.2f, 70.0f, 3.2f),
          linear ("predelay", "Pre-Delay", Unit::milliseconds, 0.0f, 500.0f, 18.0f, true), percent ("size", "Size", 50.0f), choices ("color", "Color", { "1970s", "1980s", "Now" }, 0),
          percent ("attack", "Attack", 32.0f), percent ("moddepth", "Mod Depth", 45.0f), logParam ("modrate", "Mod Rate", Unit::hertz, 0.05f, 8.0f, 0.6f, true),
          linear ("bassmult", "Bass Mult", Unit::ratio, 0.25f, 4.0f, 1.5f), logParam ("bassfreq", "Bass Freq", Unit::hertz, 60.0f, 1500.0f, 320.0f),
          linear ("highmult", "High Mult", Unit::ratio, 0.05f, 1.0f, 0.55f), logParam ("highfreq", "High Freq", Unit::hertz, 500.0f, 16000.0f, 5200.0f),
          percent ("earlydiff", "Early Diff", 50.0f), percent ("latediff", "Late Diff", 50.0f), lowCutParam (70.0f), highCutParam (14000.0f) } });
}
} // namespace mr::reverb
