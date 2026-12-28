// Tide and Tank: a tremolo and a reverb of an amplifier in one pedal, after the Strymon Flint. The tremolos are in Tremolos.h.
// The reverbs are three machines of three decades:
//
//   '60s   two springs as what they are, masses that pull at each other: 432 of them in the first spring, 550 in the second,
//          each spring wound of two pieces that are joined in the middle. Nothing here says how late a pitch comes: low notes
//          run ahead, those near the limit of the wire crawl, and above it nothing gets through
//   '70s   eight delay lines side by side. Each has two ways back with a filter in each: the lows return from the end of the
//          line, the highs from a nearer place, so the two halves of a note beat in measures of their own. Forty places a side
//          are read at once, which is why it is dense from the start
//   '80s   twelve early reflections that feed a long loop and a short one: all-pass, moving delay, loss, one behind the other;
//          the two meet at two crossings and trade a part of what they carry, never more than they have
//
//   in > [ reverb > tremolo ] or [ tremolo > reverb ] > out
#include "Tremolos.h"

namespace mr::strymon
{
namespace
{
double after (double samples, double seconds, double fs) noexcept { return std::pow (10.0, -3.0 * samples / (seconds * fs)); }

// --- '60s ------------------------------------------------------------------------------
class SpringPair
{
public:
    void prepare (double fs)
    {
        fs_ = fs; build (0, 0.0330, 4350.0, 3950.0); build (1, 0.0412, 4050.0, 4500.0);
        for (auto& f : drive_) f.setFactor (4);
        in_[0].highpass (fs, 78.0, 0.62); in_[1].lowpass (fs, 5200.0, 0.75); for (auto& f : out_) f.highpass (fs, 66.0, 0.6); clear();
    }
    void clear() noexcept { for (auto& s : spring_) { std::fill (s.u.begin(), s.u.end(), 0.0f); std::fill (s.v.begin(), s.v.end(), 0.0f); std::fill (s.f.begin(), s.f.end(), 0.0f); } for (auto& f : in_) f.reset(); for (auto& f : out_) f.reset(); for (auto& f : drive_) f.reset(); }
    void aim (double seconds) noexcept { seconds_ = seconds; keep_ = (float) (1.0 - 13.8155 / (seconds * fs_)); rub_ = (float) (0.00055 * fs_ / 48000.0 * std::clamp (2.2 / seconds, 0.6, 2.4)); }
    double seconds() const noexcept { return seconds_; }
    void run (const float* x, float* l, float* r, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            // One half of a small double triode pushes the coil. It runs out of current before it runs out of voltage.
            const double y = in_[1].process (in_[0].process (x[i])), p = drive_[0].process (2.4 * y, [] (double v) { return v >= 0.0 ? v / (1.0 + 0.32 * v) : v / std::sqrt (1.0 + 0.22 * v * v); });
            float a[2]; for (size_t k = 0; k < 2; ++k) a[k] = step (spring_[k], (float) p);
            l[i] = (float) out_[0].process (0.92 * a[0] + 0.50 * a[1]); r[i] = (float) out_[1].process (0.50 * a[0] - 0.92 * a[1]);
        }
    }
private:
    struct Spring { int n = 0; std::vector<float> u, v, f, k; float in = 0.0f, out = 0.0f; };
    // The limit of the wire: 2 sqrt (k / m) seen through a leapfrog. A wave needs 1 / (pi f) seconds from one mass to the next.
    void build (size_t at, double seconds, double one, double two)
    {
        auto& s = spring_[at]; const double k1 = std::pow (std::sin (kPi * one / fs_), 2.0), k2 = std::pow (std::sin (kPi * two / fs_), 2.0); const int a = (int) (0.55 * seconds * kPi * one), b = (int) (0.45 * seconds * kPi * two); s.n = a + b;
        s.u.assign ((size_t) s.n + 16, 0.0f); s.v = s.f = s.k = s.u; for (int i = 0; i <= s.n; ++i) { const double t = std::clamp ((i - a + 6) / 12.0, 0.0, 1.0); s.k[(size_t) i] = (float) (k1 + (k2 - k1) * t); }
        // A push next to one fixed end, a pull read off the other: the share of the push that gets into the wire goes with the wire's
        // stiffness, and so it is as strong at every rate.
        s.in = (float) (k1 / std::sin (kPi * one / 48000.0)); s.out = 1.0f;
    }
    float step (Spring& s, float push) noexcept
    {
        const int n = s.n; float* const u = s.u.data(); float* const v = s.v.data(); float* const f = s.f.data(); const float* const k = s.k.data(); const float keep = keep_, rub = rub_ / k[1];
        // f[i]: what the wire between i and i + 1 pulls with; the wire itself warms up a little, the more the faster it is bent.
        // 0 and n + 1 are the ends of the frame.
        for (int i = 0; i <= n; ++i) f[i] = k[i] * ((u[i + 1] - u[i]) + rub * (v[i + 1] - v[i]));
        for (int i = 1; i <= n; ++i) v[i] = keep * v[i] + (f[i] - f[i - 1]);
        v[1] += 0.55f * s.in * push; v[2] += 0.45f * s.in * push; v[n + 1] = 0.0f;
        for (int i = 1; i <= n; ++i) u[i] += v[i];
        u[n + 1] = 0.0f; return s.out * u[n];
    }
    double fs_ = 48000.0, seconds_ = 2.0; float keep_ = 1.0f, rub_ = 0.0f; std::array<Spring, 2> spring_; std::array<dsp::Biquad, 2> in_, out_; std::array<dsp::Oversampler, 1> drive_;
};

// --- '70s ------------------------------------------------------------------------------
class SideBySide
{
public:
    static constexpr int kLines = 8, kPlaces = 5;
    void prepare (double fs)
    {
        fs_ = fs; size_t n = 256; while ((double) n < 0.19 * fs + 2.0 * kGrid + 64.0) n <<= 1; mask_ = (int) n - 1; for (auto& d : data_) d.assign (n + kGrid, 0.0f);
        static constexpr double length[kLines] { 97.3, 108.1, 118.9, 131.7, 143.3, 154.9, 167.1, 178.7 };
        for (int j = 0; j < kLines; ++j)
        {
            whole_[j] = (int) (0.001 * length[j] * fs); near_[j] = (int) (0.001 * length[j] * (0.58 + 0.043 * ((5 * j) % 8)) * fs);
            for (int c = 0; c < 2; ++c) for (int t = 0; t < kPlaces; ++t)
            {
                // Places by a rule of thumb of the time: a share of the line that no other line has, later ones wider apart.
                const double share = (0.055 + 0.945 * std::pow ((t + 0.5 + 0.38 * wave (0.317 * (j * 5 + t * 3 + c * 7) + 0.13 * c)) / kPlaces, 1.22)); place_[c][j][t] = kGrid + (int) (share * (whole_[j] - 2 * kGrid)); sign_[c][j][t] = (float) (((j * 3 + t * 5 + c * (j + t)) % 4 < 2 ? 1.0 : -1.0) * std::exp (-1.1 * share));
            }
        }
        for (auto& g : smooth_) g.prepare (fs, 40.0); clear();
    }
    void clear() noexcept { for (auto& d : data_) std::fill (d.begin(), d.end(), 0.0f); w_ = 0; for (auto& s : state_) s.fill (0.0f); }
    void aim (double seconds, double tops, bool now) noexcept { seconds_ = seconds; for (int j = 0; j < kLines; ++j) { smooth_[(size_t) j].aim (after (whole_[j], seconds, fs_), now); smooth_[(size_t) (kLines + j)].aim (after (near_[j], std::min (seconds * tops, 40.0), fs_), now); } corner_ = (float) (1.0 - std::exp (-2.0 * kPi * 1350.0 / fs_)); }
    void tick() noexcept { for (auto& g : smooth_) g.tick(); }
    double seconds() const noexcept { return seconds_; }
    void run (const float* x, float* l, float* r, int n) noexcept
    {
        // The two halves of every way back: a low-pass twice over and what it leaves twice over. Their sizes add up to one at every
        // pitch, so a line can never give back more than it got.
        for (int i = 0; i < n; ++i)
        {
            const int at = (w_ + i) & mask_; const float in = x[i];
            for (int j = 0; j < kLines; ++j)
            {
                auto& d = data_[(size_t) j]; auto& s = state_[(size_t) j]; const float a = d[(size_t) ((at - whole_[j]) & mask_)], b = d[(size_t) ((at - near_[j]) & mask_)];
                s[0] += corner_ * (a - s[0]); s[1] += corner_ * (s[0] - s[1]); s[2] += corner_ * (b - s[2]); const float h = b - s[2]; s[3] += corner_ * (h - s[3]); const float back = smooth_[(size_t) j].next() * s[1] + smooth_[(size_t) (kLines + j)].next() * (h - s[3]);
                const float y = (j & 1 ? -in : in) + back; d[(size_t) at] = y; if (at < kGrid) d[(size_t) (at + mask_ + 1)] = y;
            }
        }
        std::fill_n (l, n, 0.0f); std::fill_n (r, n, 0.0f);
        for (int j = 0; j < kLines; ++j) for (int t = 0; t < kPlaces; ++t) { const float* const a = data_[(size_t) j].data() + ((w_ - place_[0][j][t]) & mask_); const float* const b = data_[(size_t) j].data() + ((w_ - place_[1][j][t]) & mask_); const float g = sign_[0][j][t], h = sign_[1][j][t]; for (int i = 0; i < n; ++i) { l[i] += g * a[i]; r[i] += h * b[i]; } }
        w_ = (w_ + n) & mask_;
    }
private:
    double fs_ = 48000.0, seconds_ = 2.0; int mask_ = 255, w_ = 0, whole_[kLines] {}, near_[kLines] {}, place_[2][kLines][kPlaces] {}; float sign_[2][kLines][kPlaces] {}, corner_ = 0.1f;
    std::array<std::vector<float>, kLines> data_; std::array<std::array<float, 4>, kLines> state_ {}; std::array<Glide, 2 * kLines> smooth_;
};

// --- '80s ------------------------------------------------------------------------------
class TwoLoops
{
public:
    static constexpr int kStations = 6, kEarly = 12;         // 0 to 3 the long loop, 4 and 5 the short one
    void prepare (double fs)
    {
        fs_ = fs; early_.prepare (0.09 * fs); for (size_t s = 0; s < kStations; ++s) { pass_[s].prepare (0.001 * kPass[s] * fs); next_[s].prepare (0.001 * kNext[s] * fs); hold_[s].prepare (0.001 * kHold[s] * fs + 0.002 * fs); turn_[s].rate (fs, 0.31 + 0.117 * (double) s); }
        for (int e = 0; e < kEarly; ++e) { const double x = (e + 0.4) / kEarly; when_[e] = (int) ((0.0065 + 0.068 * std::pow (x, 1.35)) * fs * (e & 1 ? 1.031 : 1.0)); how_[e] = (float) (0.62 * std::exp (-1.15 * x) * (e % 5 == 2 ? -1.0 : 1.0)); }
        for (auto& g : gain_) g.prepare (fs, 40.0); clear();
    }
    void clear() noexcept { early_.clear(); for (auto& p : pass_) p.clear(); for (auto& p : next_) p.clear(); for (auto& h : hold_) h.clear(); lost_.fill (0.0f); deep_.fill (0.0f); for (size_t s = 0; s < kStations; ++s) turn_[s].reset (0.17 * (double) s); back_[0] = back_[1] = 0.0f; }
    void aim (double seconds, double tops, bool now) noexcept
    {
        seconds_ = seconds; for (size_t s = 0; s < kStations; ++s) { const double way = 0.001 * (kPass[s] + kNext[s] + kHold[s]) * fs_; gain_[s].aim (after (way, seconds, fs_), now); }
        dark_ = (float) std::exp (-2.0 * kPi * (1800.0 + 7000.0 * tops) / fs_); floor_ = (float) (1.0 - std::exp (-2.0 * kPi * 42.0 / fs_)); lows_ = seconds > 100.0 ? 0.0f : 0.09f;
    }
    void tick() noexcept { for (auto& g : gain_) g.tick(); for (size_t s = 0; s < kStations; ++s) { sway_[s] = goal_[s]; turn_[s].advance (kGrid); goal_[s] = 0.00032 * fs_ * (1.0 + wave (turn_[s].at())); } }
    double seconds() const noexcept { return seconds_; }
    void run (const float* inL, const float* inR, float* l, float* r, int n, int from) noexcept
    {
        constexpr float c = 0.8253f, s = 0.5647f;           // the crossings turn by 34.4 degrees: a part changes the loop, nothing is won
        for (int i = 0; i < n; ++i)
        {
            early_.push (0.5f * (inL[i] + inR[i])); float e[4] {}; for (int k = 0; k < kEarly; ++k) e[k & 3] += how_[k] * early_.at (when_[k]); const float side = 0.35f * (inL[i] - inR[i]), f = (float) (from + i) / kGrid;
            float a = back_[0] + e[0] + side, b = back_[1] + e[1] - side;
            a = go (0, a, f); const float one = a; a = go (1, a + 0.8f * e[2], f); b = go (4, b, f); const float three = b; { const float t = c * a - s * b; b = s * a + c * b; a = t; }
            a = go (2, a + 0.8f * e[3], f); const float two = a; a = go (3, a, f); b = go (5, b, f); { const float t = c * a + s * b; b = c * b - s * a; a = t; } back_[0] = a; back_[1] = b;
            l[i] = 0.55f * (e[0] + e[2]) + 0.62f * one - 0.50f * two + 0.45f * three + 0.35f * next_[1].at ((int) (0.4 * kNext[1] * 0.001 * fs_)); r[i] = 0.55f * (e[1] + e[3]) + 0.62f * two + 0.50f * three - 0.45f * a + 0.35f * next_[3].at ((int) (0.6 * kNext[3] * 0.001 * fs_));
        }
    }
private:
    static constexpr double kPass[kStations] { 17.3, 23.9, 19.7, 27.1, 14.9, 21.1 }, kNext[kStations] { 31.7, 41.3, 36.1, 46.9, 25.7, 33.7 }, kHold[kStations] { 61.3, 83.9, 71.9, 97.7, 47.3, 53.9 };
    static float pass (Line& d, double samples, float x, float g) noexcept { const float z = d.at ((int) samples - 1), y = x - g * z; d.push (y); return z + g * y; }
    // One station: two all-passes, a delay whose length sways, what the air takes, what is too low.
    float go (size_t k, float x, float f) noexcept
    {
        x = pass (pass_[k], 0.001 * kPass[k] * fs_, x, 0.55f); x = pass (next_[k], 0.001 * kNext[k] * fs_, x, 0.45f); hold_[k].push (x); const double back = 0.001 * kHold[k] * fs_ - 40.0 + sway_[k] + f * (goal_[k] - sway_[k]); x = hold_[k].curve (back);
        lost_[k] = x + dark_ * (lost_[k] - x); x = lost_[k]; deep_[k] += floor_ * (x - deep_[k]); return gain_[k].next() * (x - (lows_ > 0.0f ? 0.5f : 0.02f) * deep_[k]);
    }
    double fs_ = 48000.0, seconds_ = 2.0; Line early_; std::array<Line, kStations> pass_, next_, hold_; std::array<Turn, kStations> turn_; std::array<Glide, kStations> gain_; std::array<double, kStations> sway_ {}, goal_ {}; std::array<float, kStations> lost_ {}, deep_ {}; float back_[2] {}, dark_ = 0.2f, floor_ = 0.0f, lows_ = 0.1f, how_[kEarly] {}; int when_[kEarly] {};
};

class TideAndTank : public Frame
{
public:
    enum Param { trem, intensity, speed, verb, mix, decay, colour, tremOn, verbOn, tremBoost, verbBoost, order, wait, level, spill };
    enum { harmonic, tube, photo, sixties, seventies = 1, eighties = 2 };
    using Frame::Frame;
    double tailSeconds() const noexcept override { return on (verbOn) && on (spill) ? std::min (60.0, 1.15 * seconds() + 0.001 * value (wait) + 0.15) : 0.25; }

private:
    double seconds() const noexcept { const double x = part (decay); const int k = choice (verb); return k == 0 ? 0.7 * std::pow (6.4, x) : (k == 1 ? 0.45 : 0.6) * std::pow (k == 1 ? 24.0 : 25.0, x) * (x > 0.9 ? std::pow (60.0, 10.0 * (x - 0.9)) : 1.0); }
    void build() override
    {
        harm_.prepare (fs_); tube_.prepare (fs_); photo_.prepare (fs_); springs_.prepare (fs_); lines_.prepare (fs_); loops_.prepare (fs_); for (auto& w : wait_) w.prepare (0.13 * fs_);
        for (auto* g : { &dry_, &wet_, &depth_, &tremGain_ }) g->prepare (fs_, 14.0); pre_.prepare (fs_, 30.0); doorTrem_.prepare (fs_); doorVerb_.prepare (fs_); doorOrder_.prepare (fs_);
    }
    void clear() noexcept override
    {
        harm_.clear(); tube_.clear(); photo_.clear(); springs_.clear(); lines_.clear(); loops_.clear(); for (auto& w : wait_) w.clear(); for (auto& t : tops_) { t[0].reset(); t[1].reset(); } turn_.reset(); rise_ = 0.0f;
    }
    void aim (bool now) noexcept override
    {
        doorTrem_.ask (choice (trem) + 3 * (int) on (tremOn), now); doorVerb_.ask (choice (verb), now); doorOrder_.ask (choice (order), now); turn_.rate (fs_, value (speed)); set (now);
    }
    void set (bool now) noexcept
    {
        depth_.aim (part (intensity), now); tremGain_.aim (doorTrem_.program() >= 3 ? dsp::dbToGain (value (tremBoost)) : 1.0, now); drive_ = on (level) ? 0.316 : 1.0;
        // Half and half stands at three o'clock: five sixths of the way, on a dial that turns 270 degrees.
        const double share = std::pow (part (mix), std::log (0.5) / std::log (5.0 / 6.0)), up = on (verbOn) ? dsp::dbToGain (value (verbBoost)) : 1.0; const bool wet = on (verbOn);
        dry_.aim (wet ? std::min (1.0, 2.0 * (1.0 - share)) * up : 1.0, now); wet_.aim (wet ? std::min (1.0, 2.0 * share) * up : 0.0, now); pre_.aim (std::max (1.0, 0.001 * value (wait) * fs_), now);
        const double c = part (colour), t = std::min (seconds(), 5000.0);
        // Turned round for what plays: a type that is on its way out keeps its own time.
        switch (doorVerb_.program()) { case 0: springs_.aim (t); trim_ = (float) (0.31 / std::pow (std::max (0.7, t), 0.38)); break; case 1: lines_.aim (t, 0.22 + 0.72 * c, now); trim_ = (float) (0.26 / std::pow (std::max (1.0, std::min (t, 12.0)), 0.32)); break; default: loops_.aim (t, c, now); trim_ = (float) (1.75 / std::pow (std::max (1.0, std::min (t, 12.0)), 0.30)); }
        const double corner = (doorVerb_.program() == 0 ? 900.0 : 1300.0) * std::pow (doorVerb_.program() == 0 ? 6.5 : 9.5, c); for (auto& s : tops_) { s[0].set (fs_, corner); s[1].set (fs_, 1.7 * corner); }
    }
    void tick() noexcept override
    {
        if (doorTrem_.tick()) { harm_.clear(); tube_.clear(); photo_.clear(); set (false); tremGain_.snap(); }
        if (doorVerb_.tick()) { springs_.clear(); lines_.clear(); loops_.clear(); for (auto& w : wait_) w.clear(); rise_ = 0.0f; set (true); }
        doorOrder_.tick(); for (auto* g : { &dry_, &wet_, &depth_, &tremGain_, &pre_ }) g->tick(); if (doorVerb_.program() == 1) lines_.tick(); if (doorVerb_.program() == 2) loops_.tick();
    }
    void tremble (float* l, float* r, int n) noexcept
    {
        const int kind = doorTrem_.program(); if (kind < 3) { for (int i = 0; i < n; ++i) { const float g = tremGain_.next() * (doorTrem_.open() ? 1.0f : doorTrem_.at (place() + i)); l[i] *= g; r[i] *= g; turn_.advance(); } return; }
        for (int i = 0; i < n; ++i)
        {
            const double p = turn_.at(), d = depth_.next(), g = tremGain_.next() * (doorTrem_.open() ? 1.0f : doorTrem_.at (place() + i)); float* const x[2] { l + i, r + i };
            for (size_t c = 0; c < 2; ++c) { const double in = *x[c]; *x[c] = (float) (g * (kind == 3 ? harm_.run (c, in, p, d, drive_) : kind == 4 ? tube_.run (c, in, p, d, drive_) : photo_.run (c, in, p, d, drive_))); } turn_.advance();
        }
    }
    void reverberate (float* l, float* r, int n) noexcept
    {
        if (dry_.still (1.0f) && wet_.still (0.0f)) return;
        float a[kGrid], b[kGrid], m[kGrid], x[kGrid], y[kGrid];
        for (int i = 0; i < n; ++i) { rise_ = std::min (1.0f, rise_ + (float) (250.0 / fs_)); wait_[0].push (rise_ * l[i]); wait_[1].push (rise_ * r[i]); const double back = pre_.next(); a[i] = wait_[0].curve (back); b[i] = wait_[1].curve (back); m[i] = 0.5f * (a[i] + b[i]); }
        switch (doorVerb_.program()) { case 0: springs_.run (m, x, y, n); break; case 1: lines_.run (m, x, y, n); break; default: loops_.run (a, b, x, y, n, place()); }
        for (int i = 0; i < n; ++i) { const float d = dry_.next(), w = wet_.next() * trim_ * (doorVerb_.open() ? 1.0f : doorVerb_.at (place() + i)); l[i] = d * l[i] + w * (float) tops_[0][1].low (tops_[0][0].low (x[i])); r[i] = d * r[i] + w * (float) tops_[1][1].low (tops_[1][0].low (y[i])); }
    }
    void run (float* l, float* r, int n) noexcept override
    {
        if (doorOrder_.program() == 0) { reverberate (l, r, n); tremble (l, r, n); } else { tremble (l, r, n); reverberate (l, r, n); }
        if (! doorOrder_.open()) for (int i = 0; i < n; ++i) { const float g = doorOrder_.at (place() + i); l[i] *= g; r[i] *= g; }
    }

    HarmonicTremolo harm_; TubeTremolo tube_; PhotoTremolo photo_; SpringPair springs_; SideBySide lines_; TwoLoops loops_; std::array<Line, 2> wait_; std::array<std::array<dsp::OnePole, 2>, 2> tops_;
    Glide dry_, wet_, depth_, tremGain_, pre_; Door doorTrem_, doorVerb_, doorOrder_; Turn turn_; double drive_ = 1.0; float trim_ = 1.0f, rise_ = 0.0f;
};
} // namespace

void addTideAndTank (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.tide-and-tank"; i.name = "Tide and Tank"; i.reference = "Strymon Flint"; i.category = "Modulation";
    i.note = "Both halves of the pedal: three tremolos and three reverbs, in either order. Published by the maker and followed here: how each tremolo works, that the slowest speed is near 1 Hz, the two springs, the parallel lines with several outputs and filtered ways back, the early reflections in front of loops of all-passes, delays and filters with moving delays; "
             "Mix is half and half at three o'clock and has no dry sound at its end, '70s and '80s hardly end at the right stop of Decay, both boosts reach 3 dB up and down, Line gives 10 dB more room. "
             "Not published, and so our own: the top speed, the seconds of Decay, the milliseconds of Pre-Delay, all corners and lengths. The two switches for the halves stand for the two foot switches.";
    i.params = {
        pick ("tremolo", "Tremolo", { "'61 harm", "'63 tube", "'65 photo" }, 1), dial ("intensity", "Intensity", 5.5f), evenly ("speed", "Speed", Unit::hertz, 0.95f, 11.0f, 4.2f, true),
        pick ("reverb", "Reverb", { "'60s", "'70s", "'80s" }, 0), dial ("mix", "Mix", 6.1f), dial ("decay", "Decay", 5.0f), dial ("color", "Color", 5.5f),
        pick ("tremon", "Tremolo On", { "Off", "On" }, 1), pick ("verbon", "Reverb On", { "Off", "On" }, 1),
        decibels ("tremboost", "Tremolo Boost/Cut", -3.0f, 3.0f, 0.0f), decibels ("verbboost", "Reverb Boost/Cut", -3.0f, 3.0f, 0.0f), pick ("order", "Effect Order", { "Reverb > Tremolo", "Tremolo > Reverb" }, 0),
        { "predelay", "Pre-Delay", Unit::milliseconds, 0.0f, 120.0f, 0.0f }, pick ("input", "Input Level", { "Instrument", "Line" }, 0), pick ("spill", "Spillover", { "Off", "On" }, 1),
    };
    add<TideAndTank> (r, i);
}
} // namespace mr::strymon
