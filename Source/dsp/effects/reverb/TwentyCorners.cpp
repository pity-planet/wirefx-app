// Twenty Corners: a vault with twenty corners and thirty passages between them, the web of a dodecahedron, and a voice an octave
// below and one above that sing into it.
//
//   in -+-> Dry Signal --+
//       +-> -1 ----------+-> (Reverse: pieces read backwards) -> vault -> tone -> out
//       +-> +1 ----------+                                         |
//            ^------------------- Shimmer: Diminish <--------------+
//
// Three passages meet in every corner, and sound walks through each of them both ways. What a corner does with the three waves that arrive
// is one turn around the diagonal of the three: at 0 degrees every wave goes back the way it came, so that the passages answer one by one, bare
// and rough; at 180 degrees a ninth of it comes back and the rest goes on into the two others. Whatever the angle, nothing is lost. Every second corner
// turns the other way, or the sound would run round the twelve windows of the vault in one direction. That angle is how diffuse the walls are.
#include "IconCells.h"

namespace mr::reverb
{
namespace
{
using namespace icon;
enum Mode { hall, reverse, shimmer };

class Vault
{
public:
    static constexpr int V = 20, W = 24, L = 3 * W;          // corners, corners filled up to whole vectors, waves
    Vault() noexcept
    {
        // Ten corners in an outer ring, ten inside; a passage leads inwards from each, and inside every corner is joined to the next but one.
        int to[V][3]; for (int i = 0; i < 10; ++i) { to[i][0] = (i + 1) % 10; to[i][1] = (i + 9) % 10; to[i][2] = 10 + i; to[10 + i][0] = 10 + (i + 2) % 10; to[10 + i][1] = 10 + (i + 8) % 10; to[10 + i][2] = i; }
        for (int l = 0; l < L; ++l) { from_[l] = -1; ms_[l] = 20.0; }
        for (int v = 0; v < V; ++v) for (int p = 0; p < 3; ++p) { const int u = to[v][p]; int q = 0; while (to[u][q] != v) ++q; from_[q * W + u] = p * W + v; }
        // Lengths: every passage has its own, and is a little longer one way than the other, as if two people walked along its two walls.
        int n = 0; for (int v = 0; v < V; ++v) for (int p = 0; p < 3; ++p) { const int u = to[v][p]; if (u < v) continue; const double ms = 8.3 * std::pow (3.7, ((n * 11) % 30) / 29.0); ms_[p * W + v] = ms; int q = 0; while (to[u][q] != v) ++q; ms_[q * W + u] = ms * (1.035 + 0.05 * ((n * 7) % 5) / 4.0); ++n; }
    }
    void prepare (double fs) { fs_ = fs; size_ = 1024; while ((double) size_ < 0.001 * 34.0 * kLargest * fs + 64.0) size_ <<= 1; row_ = size_ + 5 * 16; past_.assign (row_ * L, 0.0f); clear(); }
    void clear() noexcept { age_ = at_ = 0; for (int l = 0; l < L; ++l) dull_[l] = 0.0f; for (int k = 0; k < 6; ++k) { turn_[k] = 0.17 * k; } }
    static constexpr double kLargest = 1.75, kMeanMs = 17.6;
    void aim (double size, double seconds, double high, double corner, double degrees, bool now) noexcept
    {
        for (int l = 0; l < L; ++l) { goal_[l] = std::round (0.001 * ms_[l] * size * fs_); if (now) len_[l] = goal_[l]; const double t = goal_[l] / fs_; full_[1][l] = (float) toGain (t, seconds); bright_[1][l] = (float) toGain (t, seconds * high); if (now) { full_[0][l] = full_[1][l]; bright_[0][l] = bright_[1][l]; } }
        const double a = degrees * kPi / 180.0; own_[1] = (float) ((1.0 + 2.0 * std::cos (a)) / 3.0); next_[1] = (float) ((1.0 - std::cos (a) - std::sqrt (3.0) * std::sin (a)) / 3.0); last_[1] = (float) ((1.0 - std::cos (a) + std::sqrt (3.0) * std::sin (a)) / 3.0);
        k_ = (float) (1.0 - std::exp (-2.0 * kPi * std::min (corner, 0.45 * fs_) / fs_)); if (now) { own_[0] = own_[1]; next_[0] = next_[1]; last_[0] = last_[1]; }
    }
    void run (const float* inL, const float* inR, float* outL, float* outR) noexcept
    {
        alignas (32) float v[kGrid][L]; const auto mask = (uint32_t) size_ - 1;
        double sway[6]; for (int k = 0; k < 6; ++k) { turn_[k] += (0.19 + 0.083 * k) * kGrid / fs_; turn_[k] -= std::floor (turn_[k]); sway[k] = 0.00016 * fs_ * std::sin (2.0 * kPi * turn_[k]); }
        for (int l = 0; l < L; ++l)
        {
            const int f = from_[l]; if (f < 0) { for (auto& row : v) row[l] = 0.0f; continue; }
            const double a = len_[f], b = goal_[f] + (f % 5 == 2 ? sway[(f / 5) % 6] : 0.0), most = 0.09 * kGrid, z = std::abs (b - a) <= most ? b : a + (b > a ? most : -most); len_[f] = z; const float* const m = past_.data() + (size_t) f * row_;
            if (a == z && a == std::floor (a)) { const auto back = (uint32_t) a; for (int i = 0; i < kGrid; ++i) v[i][l] = back > age_ + (uint32_t) i ? 0.0f : m[(at_ + (uint32_t) i - back) & mask]; }
            else for (int i = 0; i < kGrid; ++i) { const double back = a + (z - a) * i / kGrid; const auto k = (uint32_t) back; const auto g = (float) (back - k); const uint32_t p = at_ + (uint32_t) i - k; v[i][l] = k + 2 > age_ + (uint32_t) i ? 0.0f : m[p & mask] + g * (m[(p - 1) & mask] - m[p & mask]); }
        }
        for (int l = 0; l < L; ++l) { full_[0][l] += 0.2f * (full_[1][l] - full_[0][l]); bright_[0][l] += 0.2f * (bright_[1][l] - bright_[0][l]); }
        const float own = own_[0], d0 = 0.06f * (own_[1] - own) / kGrid, one = next_[0], d1 = 0.06f * (next_[1] - one) / kGrid, two = last_[0], d2 = 0.06f * (last_[1] - two) / kGrid;
        for (int i = 0; i < kGrid; ++i)
        {
            float* const __restrict x = v[i]; alignas (32) float l[8] {}, r[8] {}; for (int n = 0; n < L; n += 8) for (int k = 0; k < 8; ++k) { l[k] += kEar[0][(size_t) (n + k)] * x[n + k]; r[k] += kEar[1][(size_t) (n + k)] * x[n + k]; } outL[i] = ((l[0] + l[4]) + (l[1] + l[5])) + ((l[2] + l[6]) + (l[3] + l[7])); outR[i] = ((r[0] + r[4]) + (r[1] + r[5])) + ((r[2] + r[6]) + (r[3] + r[7]));
            for (int n = 0; n < L; ++n) { dull_[n] = settled (dull_[n] + k_ * (x[n] - dull_[n])); x[n] = bright_[0][n] * x[n] + (full_[0][n] - bright_[0][n]) * dull_[n]; }
            // The door: where the sound enters, it goes into all three passages of two corners a side.
            for (int p = 0; p < 3; ++p) { x[p * W + 0] += 0.41f * inL[i]; x[p * W + 13] -= 0.41f * inL[i]; x[p * W + 5] += 0.41f * inR[i]; x[p * W + 18] -= 0.41f * inR[i]; }
            const float c0 = own + d0 * (float) i, c1 = one + d1 * (float) i, c2 = two + d2 * (float) i; alignas (32) float y[L];
            for (int n = 0; n < W; ++n) { const float g = n & 1 ? c2 : c1, h = n & 1 ? c1 : c2, a = x[n], b = x[n + W], c = x[n + 2 * W]; y[n] = c0 * a + g * b + h * c; y[n + W] = c0 * b + g * c + h * a; y[n + 2 * W] = c0 * c + g * a + h * b; }
            for (int n = 0; n < L; ++n) x[n] = settled (y[n]);
        }
        for (int l = 0; l < L; ++l) { if (from_[l] < 0) continue; float* const m = past_.data() + (size_t) l * row_; for (int i = 0; i < kGrid; ++i) m[(at_ + (uint32_t) i) & mask] = v[i][l]; }
        own_[0] += d0 * kGrid; next_[0] += d1 * kGrid; last_[0] += d2 * kGrid; at_ += kGrid; age_ = std::min (age_ + kGrid, (uint32_t) size_);
    }

private:
    static const std::array<std::array<float, L>, 2> kEar;
    double fs_ = 48000.0, ms_[L] {}, len_[L] {}, goal_[L] {}, turn_[6] {}; int from_[L] {}; size_t size_ = 1024, row_ = 1104; std::vector<float> past_; uint32_t at_ = 0, age_ = 0;
    alignas (32) float dull_[L] {}, full_[2][L] {}, bright_[2][L] {}; float own_[2] {}, next_[2] {}, last_[2] {}, k_ = 0.5f;
};
// Every wave is heard a little by both ears, by each as if it came from a direction of its own.
const std::array<std::array<float, Vault::L>, 2> Vault::kEar = [] { std::array<std::array<float, L>, 2> e {}; for (int l = 0; l < L; ++l) { const double a = 2.399963 * l + 0.4; e[0][(size_t) l] = (float) (0.30 * std::cos (a)); e[1][(size_t) l] = (float) (0.30 * std::cos (a + (l % 3 == 0 ? -0.5 : 0.5) * kPi)); } return e; }();

// A voice an octave away: three places run through the last moment at the other speed, a third of the way apart, each as loud as a hill.
class OctaveVoice
{
public:
    void prepare (double fs, double speed, double ms, double top, double bottom) { fs_ = fs; speed_ = speed; span_ = std::round (0.001 * ms * fs); size_ = 256; while ((double) size_ < span_ + 32.0) size_ <<= 1; past_.assign (size_, 0.0f); top_.lowpass (fs, std::min (top, 0.4 * fs), 0.6); out_.lowpass (fs, std::min (0.9 * top * speed, 0.42 * fs), 0.7071); low_.set (fs, bottom); clear(); }
    void clear() noexcept { std::fill (past_.begin(), past_.end(), 0.0f); at_ = 0; run_ = 0.0; top_.reset(); out_.reset(); low_.reset(); }
    float process (float x) noexcept
    {
        past_[at_] = settled ((float) low_.high (top_.process (x))); double y = 0.0;
        for (int h = 0; h < 3; ++h)
        {
            double p = run_ + h / 3.0; p -= std::floor (p); const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * p), back = 2.0 + (speed_ > 1.0 ? 1.0 - p : p) * span_; const auto k = (size_t) back; const double f = back - (double) k;
            const double a = past_[(at_ - k + size_) & (size_ - 1)], b = past_[(at_ - k - 1 + size_) & (size_ - 1)]; y += w * (a + f * (b - a));
        }
        at_ = (at_ + 1) & (size_ - 1); run_ += std::abs (speed_ - 1.0) / span_; if (run_ >= 1.0) run_ -= 1.0; return (float) out_.process (0.94 * y);
    }
private:
    double fs_ = 48000.0, speed_ = 2.0, span_ = 4000.0, run_ = 0.0; std::vector<float> past_; size_t size_ = 256, at_ = 0; dsp::Biquad top_, out_; dsp::OnePole low_;
};

// Takes what is played in pieces and plays each piece backwards as soon as it is whole. A note after a silence begins a piece of its own.
class Backwards
{
public:
    void prepare (double fs) { fs_ = fs; size_ = 1024; while ((double) size_ < 3.5 * fs) size_ <<= 1; for (auto& p : past_) p.assign (size_, 0.0f); clear(); }
    void clear() noexcept { for (auto& p : past_) std::fill (p.begin(), p.end(), 0.0f); at_ = 0; since_ = 0; for (auto& h : head_) h = {}; which_ = 0; quick_ = 0.0; still_ = 1 << 28; }
    void aim (double seconds) noexcept { piece_ = std::max (64, (int) std::lround (seconds * fs_)); }
    void run (float x, float z, float& l, float& r) noexcept
    {
        past_[0][at_] = settled (x); past_[1][at_] = settled (z); const double a = std::max (std::abs (x), std::abs (z)); quick_ += (a > quick_ ? 0.02 : 1.0 / (0.05 * fs_)) * (a - quick_);
        if (quick_ < 0.0010) still_ = std::min (still_ + 1, 1 << 28); else { if (still_ > (int) (0.12 * fs_)) since_ = 0; still_ = 0; }
        if (++since_ >= piece_) { since_ = 0; Head& h = head_[which_ = 1 - which_]; h.start = (int64_t) at_ + (int64_t) size_; h.gone = 0; h.length = piece_ + fade(); head_[1 - which_].length = std::min (head_[1 - which_].length, head_[1 - which_].gone + fade()); }
        l = r = 0.0f;
        for (auto& h : head_)
        {
            if (h.gone >= h.length) continue; const double f = fade(), in = std::min (1.0, h.gone / f), out = std::min (1.0, (h.length - h.gone) / f), u = std::min (in, out); const auto g = (float) (u * u * (3.0 - 2.0 * u)); const auto k = (size_t) (h.start - h.gone) & (size_ - 1); l += g * past_[0][k]; r += g * past_[1][k]; ++h.gone;
        }
        at_ = (at_ + 1) & (size_ - 1);
    }
private:
    struct Head { int64_t start = 0; int gone = 0, length = 0; };
    int fade() const noexcept { return std::max (8, std::min (piece_ / 3, (int) (0.022 * fs_))); }
    double fs_ = 48000.0, quick_ = 0.0; std::vector<float> past_[2]; size_t size_ = 1024, at_ = 0; int since_ = 0, piece_ = 4800, which_ = 0, still_ = 0; Head head_[2];
};

class TwentyCorners : public ReverbBlock
{
public:
    enum { dryP, timeP, diminishP, tweakP, mixP, modeP, signalP, downP, upP, trailsP };
    using ReverbBlock::ReverbBlock;

protected:
    void build() override
    {
        vault_.prepare (fs_); back_.prepare (fs_); down_.prepare (fs_, 0.5, 118.0, 2600.0, 45.0); up_.prepare (fs_, 2.0, 83.0, 4300.0, 70.0);
        for (auto* g : { &signal_, &low_, &high_, &again_, &pass_, &turned_ }) g->prepare (fs_, 25.0); top_.prepare (fs_, 40.0); bottom_.prepare (fs_, 40.0); for (auto& t : thin_) t.set (fs_, 22.0);
    }
    void clear() noexcept override { wipe(); goal_ = 1.0; pass_.snap (1.0); }
    void wipe() noexcept { vault_.clear(); back_.clear(); down_.clear(); up_.clear(); for (auto& t : thin_) t.reset(); at_ = 0; for (auto& row : in_) for (float& v : row) v = 0.0f; for (auto& row : out_) for (float& v : row) v = 0.0f; for (float& v : tops_) v = 0.0f; for (float& v : lows_) v = 0.0f; ring_ = 0.0f; }
    void settings (bool now) noexcept override
    {
        if (now) { mode_ = choice (modeP); goal_ = 1.0; }
        const double m = 0.01 * value (mixP); levels (std::min (1.0, 2.0 * (1.0 - m)) * 0.1 * value (dryP), std::min (1.0, 2.0 * m));
        signal_.set (0.1 * value (signalP)); low_.set (1.15 * square (0.1 * value (downP))); high_.set (1.05 * square (0.1 * value (upP))); if (now) for (auto* g : { &signal_, &low_, &high_ }) g->snap();
        voice (now);
    }
    static double square (double x) noexcept { return x * (0.45 + 0.55 * x); }
    void voice (bool now) noexcept
    {
        const double t = 0.1 * value (timeP), d = 0.1 * value (diminishP), k = 0.1 * value (tweakP); double seconds, size, angle, high = 0.55, corner = 4200.0, top = 11000.0, bottom = 0.0, again = 0.0;
        if (mode_ == hall) { seconds = 0.35 * std::pow (80.0, t); size = 0.42 + 1.28 * t; angle = 24.0 + 138.0 * d; high = 0.72 * std::pow (0.10, k); corner = 5200.0 * std::pow (0.22, k); top = 15000.0 * std::pow (0.17, k * k); }
        else if (mode_ == reverse) { seconds = 0.30 * std::pow (42.0, d); size = 1.0; angle = 148.0; high = 0.5; top = 900.0 * std::pow (16.0, k); bottom = 0.75 * k * k; back_.aim (0.10 * std::pow (15.0, t)); }
        else { seconds = 0.60 * std::pow (50.0, t); size = 1.45; angle = 30.0 + 132.0 * k; high = 0.42; again = 0.06 + 0.74 * std::pow (d, 0.8); top = 9500.0;      /* with Diminish at zero a little is left, says the manual */ }
        const double pass = 0.001 * Vault::kMeanMs * size; vault_.aim (size, seconds, high, corner, angle, now); top_.set (1.0 - std::exp (-2.0 * kPi * std::min (top, 0.45 * fs_) / fs_)); bottom_.set (bottom); turned_.set (mode_ == reverse ? 1.0 : 0.0);
        // The way back into the voices is measured in what is heard, not in what goes round inside: a longer tail does not run away.
        level_ = evened (pass, seconds); again_.set (again * 1.7); if (now) for (auto* g : { &top_, &bottom_, &again_, &turned_ }) g->snap();
        constexpr double loud[3] { 2.55, 3.05, 2.65 }; trim (loud[mode_] * level_); trails (isOn (trailsP), 1.2 * seconds * (1.0 + 2.5 * again) + 3.2);
        for (int b = 0; b < kBands; ++b) { const double a = 1.0 / (1.0 + std::pow (kBandHz[b] / corner, 2.0)); show (b, seconds / (a + (1.0 - a) / high)); }
    }
    void tick() noexcept override
    {
        if (choice (modeP) != mode_ && goal_ > 0.0) goal_ = 0.0;
        if (goal_ == 0.0 && pass_.end() < 0.002f) { mode_ = choice (modeP); wipe(); voice (true); goal_ = 1.0; pass_.snap (0.0); }
        pass_.set (goal_); for (auto* g : { &signal_, &low_, &high_, &again_, &pass_, &turned_, &top_, &bottom_ }) g->tick();
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const float again = again_.next() * (float) level_, s = signal_.next(), below = low_.next(), above = high_.next(), song = 0.5f * (l[i] + r[i]) + again * ring_, voices = below * down_.process (song) + above * up_.process (song);
            float x[2] { s * l[i] + voices, s * r[i] + voices }; const float turned = turned_.next();
            if (mode_ == reverse) { float a = 0.0f, b = 0.0f; back_.run (x[0], x[1], a, b); x[0] = turned * a; x[1] = turned * b; }
            for (int c = 0; c < 2; ++c) in_[c][at_] = settled ((float) thin_[c].high (x[c]));
            float y[2] { out_[0][at_], out_[1][at_] }; if (++at_ == kGrid) { at_ = 0; vault_.run (in_[0], in_[1], out_[0], out_[1]); }
            ring_ = 0.5f * (y[0] + y[1]);
            const float k = top_.next(), cut = bottom_.next(), pass = pass_.next(); for (int c = 0; c < 2; ++c) { tops_[c] = settled (tops_[c] + k * (y[c] - tops_[c])); lows_[c] = settled (lows_[c] + 0.03f * (tops_[c] - lows_[c])); y[c] = pass * (tops_[c] - cut * lows_[c]); }
            outL[i] = y[0]; outR[i] = y[1];
        }
    }

private:
    Vault vault_; Backwards back_; OctaveVoice down_, up_; dsp::OnePole thin_[2]; Glide signal_, low_, high_, again_, pass_, turned_, top_, bottom_; int mode_ = hall, at_ = 0; double goal_ = 1.0, level_ = 1.0;
    float in_[2][kGrid] {}, out_[2][kGrid] {}, tops_[2] {}, lows_[2] {}, ring_ = 0.0f;
};
} // namespace

void addTwentyCorners (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.twenty-corners"; i.name = "Twenty Corners"; i.reference = "Walrus Audio Descent";
    i.note = "After the maker's manual: the three modes, the row of Dry Signal, -1 and +1 that decides what the reverb is fed with, and what Reverb Time, Diminish and Tweak do in each mode: length, diffusion and damping in Hall; pre-delay, length and tone in Reverse; length, feedback and diffusion in Shimmer. "
             "Wet Mix is even at noon and Dry Mix takes the instrument out. How the maker builds the reverb is not published: the vault, the seconds, the length of the pieces and the two octave voices are ours. The three presets and the glide of the expression pedal are the app's own.";
    i.params = { icon::knob ("dry", "Dry Mix", 10.0f), icon::knob ("time", "Reverb Time", 5.0f), icon::knob ("diminish", "Diminish", 7.0f), icon::knob ("tweak", "Tweak", 4.0f), icon::percent ("mix", "Wet Mix", 32.0f),
                 choices ("mode", "Mode", { "Hall", "Reverse", "Shimmer" }, hall), icon::knob ("signal", "Dry Signal", 8.0f), icon::knob ("down", "-1", 0.0f), icon::knob ("up", "+1", 2.5f), icon::tailSwitch() };
    addBlock<TwentyCorners> (r, i);
}
} // namespace mr::reverb
