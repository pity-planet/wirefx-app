// Tomorrow Hall: a clean modern reverb with an echo machine in front of it.
//
//   in -> echo (one line per side, read straight or in grains) -+-> echo out
//      `-------------------------------------------------------+-> colour -> spread over eight channels
//        -> three steps of [ eight short delays, Hadamard matrix ]: 512 echoes after the third, no all-pass
//        -> loop of [ eight lines, loss, eight delays, Hadamard matrix, turning planes ] -> out
//
// Nothing in here is interpolated and no delay ever moves. The tail lives because the matrix does:
// four planes turn slowly, each at a speed of its own, so the resonances wander while a held note
// keeps its exact pitch and its highs.
#include "StudioParts.h"

namespace mr::reverb
{
namespace
{
using namespace studio;
constexpr size_t C = 8;

// Eight delays of whole samples side by side; new lengths are faded in.
class Bundle
{
public:
    void prepare (double longest) { size_t n = 64; while ((double) n < longest + 8.0) n <<= 1; mask_ = n - 1; data_.assign (n * C, 0.0f); at_ = 0; }
    void reset() noexcept { std::fill (data_.begin(), data_.end(), 0.0f); }
    void aim (size_t c, double samples) noexcept { next_[c] = std::clamp ((int) std::lround (samples), 1, (int) mask_ - 2); }
    void arrive() noexcept { now_ = next_; }
    int  aimed (size_t c) const noexcept { return next_[c]; }
    void read (float* out, float share) const noexcept
    {
        for (size_t c = 0; c < C; ++c) out[c] = data_[((at_ - (size_t) now_[c]) & mask_) * C + c];
        if (share > 0.0f) for (size_t c = 0; c < C; ++c) out[c] += share * (data_[((at_ - (size_t) next_[c]) & mask_) * C + c] - out[c]);
    }
    void write (const float* in) noexcept { float* const d = data_.data() + (at_ & mask_) * C; for (size_t c = 0; c < C; ++c) d[c] = settled (in[c]); ++at_; }
private:
    std::vector<float> data_ = std::vector<float> (64 * C, 0.0f);
    std::array<int, C> now_ {}, next_ {};
    size_t mask_ = 63, at_ = 0;
};

struct Hall
{
    const char* name; double loop, step, decay, low, high, highHz; float direct; bool endless, open;  // ms; ms; against the knobs; of the first step in the output
};
constexpr Hall kHalls[]
{
    { "Room",      45.0,  19.0, 0.55, 0.95, 1.10, 6500, 0.55f, false, false },
    { "Chamber",   67.0,  14.0, 0.75, 1.00, 1.05, 6000, 0.50f, false, false },
    { "Plate",     75.0,  7.0,  0.85, 0.80, 1.45, 9000, 0.70f, false, false },
    { "Hall",      106.0,  36.0, 1.00, 1.15, 1.00, 5200, 0.30f, false, false },
    { "Cathedral", 139.0, 58.0, 1.80, 1.20, 0.75, 3800, 0.10f, false, false },
    { "Space",     187.0, 91.0, 2.60, 1.00, 1.00, 5000, 0.00f, false, false },
    { "Frozen",    163.0, 83.0, 1.00, 1.00, 1.00, 9000, 0.00f, true,  false },
    { "Nonlinear", 60.0,  64.0, 1.00, 1.00, 1.00, 9000, 0.35f, false, true }
};
struct Echo { const char* name; double top, bottom; float push; int grains; double speed; bool back; double scatter; };   // Hz, Hz, saturation, how many, speed, backwards, wander in shares of the time
constexpr Echo kEchoes[]
{
    { "Off",          20000, 15,  0.0f, 0, 1.0, false, 0.0 },
    { "Modern",       16000, 60,  0.0f, 0, 1.0, false, 0.0 },
    { "Tape",         5200,  90,  1.0f, 0, 1.0, false, 0.0 },
    { "Digital",      10500, 40,  0.3f, 0, 1.0, false, 0.0 },
    { "Analog",       3200,  80,  0.8f, 0, 1.0, false, 0.0 },
    { "Lo-Fi",        2300,  320, 1.6f, 0, 1.0, false, 0.0 },
    { "Detune",       12000, 90,  0.0f, 4, 1.0, false, 0.02 },
    { "Reverse",      9000,  80,  0.0f, 2, 1.0, true,  0.0 },
    { "Reverse Up",   8000,  120, 0.0f, 2, 2.0, true,  0.0 },
    { "Reverse Down", 9000,  60,  0.0f, 2, 0.5, true,  0.0 },
    { "Sparkle",      9000,  300, 0.0f, 4, 2.0, false, 0.5 },
    { "Swarm",        10000, 90,  0.0f, 4, 1.0, false, 1.0 }
};

class Forerunner
{
public:
    void prepare (double fs)
    {
        fs_ = fs;
        for (auto& s : side_) s.line.prepare (6.3 * fs);
        low_.prepare (fs); high_.prepare (fs); back_.prepare (fs, 30.0); turn_.prepare (fs); scene_.prepare (fs);
        glide_ = 1.0 - std::exp (-kGrid / (0.14 * fs));
    }
    void clear() noexcept { forget(); low_.clear(); high_.clear(); turn_.reset(); scene_.rest(); }
    void set (int kind, double ms, double feedback, double detune, bool now) noexcept
    {
        if (now) kind_ = kind; else if (kind != wanted_) scene_.ask();
        wanted_ = kind; ms_ = ms; feedback_ = feedback; detune_ = detune;
        design (now);
    }
    void tick() noexcept
    {
        if (scene_.due()) { kind_ = wanted_; forget(); design (true); }
        low_.tick(); high_.tick(); back_.tick(); turn_.rate (0.61); turn_.tick();
        const double sway = kEchoes[kind_].push > 0.7f ? 0.0004 * fs_ : 0.0;
        side_[0].at.tick (glide_, sway * turn_.at()); side_[1].at.tick (glide_, sway * turn_.at (0.3));
    }
    void run (const float* l, const float* r, float* outL, float* outR, int n) noexcept
    {
        const Echo& e = kEchoes[kind_];
        const float* const in[2] { l, r }; float* const out[2] { outL, outR };
        float gate[kGrid], back[kGrid], come[kGrid];
        for (int t = 0; t < n; ++t) { gate[t] = scene_.next() * (kind_ == 0 ? 0.0f : 1.0f); come[t] = scene_.enter(); back[t] = back_.next(); }
        for (size_t c = 0; c < 2; ++c)
        {
            Side& s = side_[c];
            for (int t = 0; t < n; ++t)
            {
                float x = come[t] * in[c][t] + back[t] * s.held[(at_ + t) % kGrid];
                const float p = 0.4f + 0.6f * e.push;
                x = 2.0f * soften (0.5f * p * x) / p;
                const double d = s.at.next();
                out[c][t] = e.grains > 0 ? cloud (s, e, d) : s.line.read (d);
                s.line.write (x);
            }
        }
        low_.process (outL, outR, n); high_.process (outL, outR, n);
        for (int t = 0; t < n; ++t)
        {
            // repeats cross over a little each time and grow wider
            const float a = gate[t] * outL[t], b = gate[t] * outR[t];
            side_[0].held[(at_ + t) % kGrid] = 0.8f * a + 0.6f * b; side_[1].held[(at_ + t) % kGrid] = 0.8f * b - 0.6f * a;
            outL[t] = a; outR[t] = b;
        }
        at_ = (at_ + n) % kGrid;
    }
private:
    struct Grain { double along = 0.0, speed = 1.0, from = 8.0; };
    struct Side { Line line; Place at; std::array<Grain, 4> grain; float held[kGrid] {}; };
    float cloud (Side& s, const Echo& e, double d) noexcept
    {
        const double length = e.back ? std::max (d, 0.03 * fs_) : (e.scatter > 0.1 ? 0.16 : 0.07) * fs_;
        float y = 0.0f;
        for (int k = 0; k < e.grains; ++k)
        {
            Grain& g = s.grain[(size_t) k];
            g.along += 1.0 / length;
            if (g.along >= 1.0)
            {
                g.along -= 1.0;
                const double cents = detune_ * (k % 2 == 0 ? 1.0 : -1.0) * (&s == &side_[0] ? 1.0 : -0.8);
                g.speed = e.speed * std::exp2 (cents / 1200.0) * (kind_ == 10 && noise_.next() > 0.3 ? 2.0 : 1.0);
                const double wander = e.scatter * d * (0.5 + 0.5 * noise_.next());
                g.from = e.back ? 8.0 : 8.0 + d + wander + std::max (0.0, g.speed - 1.0) * length;
            }
            const double w = 2.0 * std::min (g.along, 1.0 - g.along), at = e.back ? g.from + (1.0 + g.speed) * g.along * length : g.from + (1.0 - g.speed) * g.along * length;
            y += (float) (w * w * (3.0 - 2.0 * w)) * s.line.soft (at);
        }
        return e.grains == 4 ? 0.72f * y : y;
    }
    void forget() noexcept
    {
        for (auto& s : side_) { s.line.reset(); for (float& v : s.held) v = 0.0f; for (size_t k = 0; k < 4; ++k) s.grain[k] = { 0.5 * (double) (k % 2) + 0.25 * (double) (k / 2), kEchoes[kind_].speed, 0.004 * fs_ + (kEchoes[kind_].back ? 0.0 : 0.33 * fs_) }; }
        at_ = 0;
    }
    void design (bool now) noexcept
    {
        const Echo& e = kEchoes[kind_];
        const double t = std::max (0.001 * ms_ * fs_ - kGrid, 6.0);
        side_[0].at.set (t, now); side_[1].at.set (t * 1.0, now);
        back_.set (feedback_); if (now) back_.snap();
        low_.set (e.bottom, true, now); high_.set (std::min (e.top, 0.45 * fs_), true, now);
    }
    double fs_ = 48000.0, glide_ = 0.01, ms_ = 300.0, feedback_ = 0.0, detune_ = 0.0;
    int kind_ = 0, wanted_ = 0, at_ = 0;
    std::array<Side, 2> side_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
    Glide back_;
    Turn turn_;
    Scene scene_;
    dsp::Noise noise_ { 0x3C6Fu };
};

inline void hadamard8 (float* v) noexcept
{
    for (size_t h = 4; h > 0; h /= 2)
        for (size_t i = 0; i < C; i += 2 * h)
            for (size_t j = i; j < i + h; ++j) { const float a = v[j], b = v[j + h]; v[j] = a + b; v[j + h] = a - b; }
    for (size_t i = 0; i < C; ++i) v[i] *= 0.35355339f;
}

class TurningHall
{
public:
    void prepare (double fs)
    {
        fs_ = fs;
        for (auto& s : step_) s.prepare (0.32 * fs);
        lines_.prepare (0.63 * fs); inner_.prepare (0.32 * fs);
        for (auto& t : plane_) t.prepare (fs);
        morph_.prepare (fs); level_.prepare (fs, 60.0); direct_.prepare (fs, 40.0); back_.prepare (fs, 20.0); entry_.prepare (fs, 40.0);
        for (Cut* c : cuts()) c->prepare (fs);
    }
    void clear() noexcept
    {
        for (auto& s : step_) s.reset();
        lines_.reset(); inner_.reset(); for (auto& l : loss_) l.reset();
        for (size_t i = 0; i < plane_.size(); ++i) plane_[i].reset();
        for (Cut* c : cuts()) c->clear();
        morph_.reset(); ring_ = 0.0;
    }
    struct Dials { int hall = 3, colour = 1; double decay = 3, size = 1, rate = 0.3, depth = 0.5, low = 1.1, high = 0.5; };
    void set (const Dials& d, bool now) noexcept
    {
        d_ = d;
        const bool dark = d.colour == 2, studio = d.colour == 3;
        const double top = dark ? 8000.0 : 10000.0;
        lowA_.set (600.0, studio, now); lowB_.set (600.0, studio, now); highA_.set (top, dark || studio, now); highB_.set (top, dark || studio, now);
        due_ = true;
        if (now) design (true);
    }
    double seconds() const noexcept { return kHalls[d_.hall].endless ? kNever : (kHalls[d_.hall].open ? 0.5 * d_.size : d_.decay * kHalls[d_.hall].decay); }
    void tick() noexcept
    {
        if (due_ && ! morph_.busy()) design (false);
        for (Glide* g : { &level_, &direct_, &entry_ }) g->tick();
        const double loud = std::sqrt (ring_) * 2.0 * level_.end() * 2.2;
        back_.set (kHalls[d_.hall].open ? 0.0 : 1.0 - 0.2 * std::clamp (loud - 1.0, 0.0, 1.0)); back_.tick();
        for (Cut* c : cuts()) c->tick();
        for (auto& l : loss_) l.tick();
        static constexpr double kSpeeds[4] { 1.0, 0.73, 1.29, 0.57 };
        for (size_t k = 0; k < 4; ++k)
        {
            plane_[k].rate (kSpeeds[k] * d_.rate); plane_[k].tick();
            // at full depth the planes turn right round, below it they rock
            const double a = kPi * d_.depth * plane_[k].at (0.13 * (double) k);
            cosine_[k] = (float) std::cos (a); sine_[k] = (float) std::sin (a);
        }
    }
    void run (float* l, float* r, float* outL, float* outR, int n) noexcept
    {
        for (Cut* c : cuts()) c->process (l, r, n);
        float sum = 0.0f;
        for (int t = 0; t < n; ++t)
        {
            const float share = morph_.place(), e = entry_.next(), x = e * l[t], y = e * r[t], near = direct_.next(), g = level_.next(), back = back_.next();
            alignas (32) float v[C] { x, y, -x, y, x, -y, x, y }, d[C];
            float a = 0.0f, b = 0.0f;
            for (size_t k = 0; k < step_.size(); ++k)
            {
                step_[k].read (d, share); step_[k].write (v);
                for (size_t c = 0; c < C; ++c) v[c] = kFlip[k][c] * d[c];
                hadamard8 (v);
                if (k == 1) { a = near * (v[0] - v[3] + v[4]); b = near * (v[1] + v[2] - v[5]); }
            }
            lines_.read (d, share);
            for (size_t c = 0; c < C; ++c) d[c] = loss_[c].process (d[c]);
            alignas (32) float w[C];
            inner_.read (w, share); inner_.write (d);
            if (back <= 0.0f) { a += 1.3f * (v[0] - v[2] + v[4] + v[6]); b += 1.3f * (v[1] + v[3] - v[5] + v[7]); }
            else
            {
                a += d[0] - d[2] + d[4] - d[6] + 0.8f * (w[1] - w[5]); b += d[1] + d[3] - d[5] - d[7] + 0.8f * (w[2] - w[6]);
            }
            hadamard8 (w);
            for (size_t k = 0; k < 4; ++k) { const float p = w[2 * k], q = w[2 * k + 1]; w[2 * k] = cosine_[k] * p - sine_[k] * q; w[2 * k + 1] = sine_[k] * p + cosine_[k] * q; }
            // the next round meets other partners
            for (size_t c = 0; c < C; ++c) d[c] = back * w[(c + 3) % C] + v[c];
            lines_.write (d);
            sum += d[0] * d[0] + d[3] * d[3];
            if (morph_.advance()) arrive();
            outL[t] = g * a; outR[t] = g * b;
        }
        ring_ += 0.008 * (0.5 * sum / (float) n - ring_);
    }
private:
    static constexpr float kFlip[3][C] { { 1, -1, 1, 1, -1, 1, -1, -1 }, { -1, 1, 1, -1, 1, 1, -1, 1 }, { 1, 1, -1, 1, 1, -1, -1, 1 } };
    std::array<Cut*, 4> cuts() noexcept { return { &lowA_, &lowB_, &highA_, &highB_ }; }
    void arrive() noexcept { for (auto& s : step_) s.arrive(); lines_.arrive(); inner_.arrive(); }
    void design (bool now) noexcept
    {
        due_ = false;
        const Hall& h = kHalls[d_.hall];
        const double ms = 0.001 * fs_ * d_.size;
        static constexpr double kScatter[3][C] { { 0.09, 0.61, 0.27, 0.93, 0.43, 0.16, 0.77, 0.52 }, { 0.71, 0.13, 0.97, 0.37, 0.24, 0.83, 0.49, 0.58 }, { 0.33, 0.88, 0.07, 0.56, 0.99, 0.41, 0.21, 0.69 } };
        static constexpr double kLines[C] { 0.671, 1.283, 0.827, 1.451, 0.733, 1.127, 0.919, 1.019 }, kInner[C] { 0.83, 0.31, 0.67, 0.19, 0.97, 0.43, 0.23, 0.59 };
        for (size_t k = 0; k < 3; ++k) for (size_t c = 0; c < C; ++c) step_[k].aim (c, 2.0 + h.step * ms * (k == 0 ? 0.45 : (k == 1 ? 0.9 : 1.55)) * kScatter[k][c]);
        const Decay decay ({ std::min (kNever, seconds()), d_.low * h.low, 260.0, std::min (1.0, d_.high * h.high * (d_.colour == 0 ? 1.4 : 1.0)), h.highHz * (d_.colour == 2 ? 0.7 : 1.0) }, fs_);
        double all = 0.0;
        for (size_t c = 0; c < C; ++c)
        {
            lines_.aim (c, h.loop * ms * kLines[c]); inner_.aim (c, 0.62 * h.loop * ms * kInner[c]);
            const double t = (lines_.aimed (c) + inner_.aimed ((c * 5) % C)) / fs_;
            loss_[c].set (decay.at ((lines_.aimed (c) + inner_.aimed (c)) / fs_), now); all += t / C;
        }
        const double kept = std::pow (10.0, -6.0 * all / std::min (std::max (seconds(), 0.1), 12.0));
        level_.set (h.open ? 0.50 : 0.70 * std::pow (1.0 - kept, 0.42)); direct_.set (h.open ? 0.0 : h.direct * 1.2); entry_.set (0.35355339);
        if (now) { arrive(); morph_.reset(); level_.snap(); direct_.snap(); entry_.snap(); back_.snap (h.open ? 0.0 : 1.0); } else morph_.start (true);
    }
    double fs_ = 48000.0, ring_ = 0.0;
    Dials d_;
    bool due_ = false;
    std::array<Bundle, 3> step_;
    Bundle lines_, inner_;
    std::array<Loss, C> loss_;
    std::array<Turn, 4> plane_;
    float cosine_[4] { 1, 1, 1, 1 }, sine_[4] {};
    Morph morph_;
    Glide level_, direct_, back_, entry_;
    Cut lowA_ { Cut::Kind::low }, lowB_ { Cut::Kind::low }, highA_ { Cut::Kind::high }, highB_ { Cut::Kind::high };
};

class StudioFuture : public ReverbBlock
{
public:
    enum { modeP, mixP, decayP, echoP, timeP, balanceP, feedbackP, sizeP, colourP, detuneP, depthP, rateP, bassP, highP, widthP, lowcutP, highcutP };
    using ReverbBlock::ReverbBlock;
protected:
    void build() override
    {
        fore_.prepare (fs_); hall_.prepare (fs_); low_.prepare (fs_); high_.prepare (fs_);
        for (Glide* g : { &echo_, &wet_, &width_ }) g->prepare (fs_, 25.0);
    }
    void clear() noexcept override { fore_.clear(); hall_.clear(); low_.clear(); high_.clear(); }
    void settings (bool now) noexcept override
    {
        TurningHall::Dials d;
        d.hall = choice (modeP); d.colour = choice (colourP); d.decay = value (decayP); d.size = std::exp2 ((value (sizeP) - 50.0) / 50.0); d.rate = value (rateP); d.depth = 0.01 * value (depthP);
        d.low = value (bassP); d.high = value (highP);
        hall_.set (d, now);
        fore_.set (choice (echoP), value (timeP), 0.0095 * value (feedbackP), value (detuneP), now);
        const double b = 0.01 * value (balanceP);
        echo_.set (std::min (1.0, 2.0 - 2.0 * b)); wet_.set (std::min (1.0, 2.0 * b)); width_.set (0.01 * value (widthP));
        if (now) for (Glide* g : { &echo_, &wet_, &width_ }) g->snap();
        low_.set (value (lowcutP), ! atMin (lowcutP), now); high_.set (std::min (value (highcutP), 0.45 * fs_), ! atMax (highcutP), now);
        levels (std::min (1.0, 2.0 - 0.02 * value (mixP)), 1.45 * std::min (1.0, 0.02 * value (mixP)));   // the room may be louder than the note
        const double g = 0.0095 * value (feedbackP), t = hall_.seconds();
        trails (true, t >= kNever ? 3600.0 : t * std::max ({ 1.0, d.low * 1.2 }) + 0.6 + (choice (echoP) == 0 ? 0.0 : 0.002 * value (timeP) * (1.0 + 3.0 / std::max (0.02, -std::log10 (std::max (g, 0.001))))));
        const Decay curve ({ t, d.low, 260.0, d.high, 5000.0 }, fs_);
        for (int k = 0; k < kBands; ++k) show (k, 3.0 / std::max (1.0e-9, curve.loss (curve.at (0.05), k)));
    }
    void tick() noexcept override { fore_.tick(); hall_.tick(); low_.tick(); high_.tick(); echo_.tick(); wet_.tick(); width_.tick(); }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float el[kGrid], er[kGrid], a[kGrid], b[kGrid];
        fore_.run (l, r, el, er, n);
        for (int t = 0; t < n; ++t) { a[t] = l[t] + 0.8f * el[t]; b[t] = r[t] + 0.8f * er[t]; }
        hall_.run (a, b, outL, outR, n);
        for (int t = 0; t < n; ++t)
        {
            const float e = echo_.next(), g = wet_.next(), w = width_.next(), x = g * outL[t] + 0.8f * e * el[t], y = g * outR[t] + 0.8f * e * er[t], m = 0.5f * (x + y), s = 0.5f * w * (x - y);
            outL[t] = m + s; outR[t] = m - s;
        }
        low_.process (outL, outR, n); high_.process (outL, outR, n);
    }
private:
    Forerunner fore_;
    TurningHall hall_;
    Cut low_ { Cut::Kind::low }, high_ { Cut::Kind::high };
    Glide echo_, wet_, width_;
};
} // namespace

void addStudioFuture (Registry& r)
{
    std::vector<std::string> halls, echoes;
    for (const auto& h : kHalls) halls.push_back (h.name);
    for (const auto& e : kEchoes) echoes.push_back (e.name);
    addTo<StudioFuture> (r, "Reverb", { "reverb.tomorrow-hall", "Tomorrow Hall", "", "Valhalla DSP FutureVerb",
        "A clean reverb whose mixing matrix turns while its delays stand still, with an echo machine of twelve kinds in front. Our own design after the published behaviour.",
        Method::behavioural,
        { choices ("mode", "Mode", halls, 3), percent ("mix", "Mix", 42.0f), logParam ("decay", "Decay", Unit::seconds, 0.2f, 30.0f, 3.0f), choices ("echomode", "Echo Mode", echoes, 6),
          logParam ("echotime", "Echo Time", Unit::milliseconds, 5.0f, 2000.0f, 360.0f, true), percent ("balance", "Echo/Reverb", 68.0f), percent ("feedback", "Echo Feedback", 32.0f), percent ("size", "Size", 50.0f),
          choices ("color", "Color", { "Bright", "Neutral", "Dark", "Studio" }, 0), linear ("detune", "Detune", Unit::cents, 0.0f, 100.0f, 14.0f), percent ("moddepth", "Turn Depth", 45.0f),
          logParam ("modrate", "Turn Rate", Unit::hertz, 0.02f, 4.0f, 0.22f, true), linear ("bassmult", "Bass Mult", Unit::ratio, 0.25f, 3.0f, 1.1f), linear ("highmult", "High Mult", Unit::ratio, 0.05f, 1.0f, 0.5f),
          percent ("width", "Width", 100.0f), lowCutParam (70.0f), highCutParam (16000.0f) } });
}
} // namespace mr::reverb
