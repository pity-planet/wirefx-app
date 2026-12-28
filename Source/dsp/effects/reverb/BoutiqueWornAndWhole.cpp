// Worn and Whole: two reverbs in one box, a broken one and a sound one.
//
//   worn    Mod    in -> two all-passes -> three lines round a mirror -> failing tape: speed, dropouts, hiss
//           Shim   two frames of the last moment take turns at standing still -> octave -> three lines
//           Black  a frame that only a loud note replaces                              -> three lines
//   whole   Hall, Plate   four paths, turned in pairs, delayed, turned the other way, delayed again
//           Spring        two chains of coils with a line each
//   side by side, worn into whole, or whole into worn
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

// Moments that stand still. A mark copies the last third of a second into the next of four
// frames; readers with overlapping windows walk over it at random until another frame is marked,
// and what the old frame's readers began they still finish.
class StillFrames
{
public:
    void prepare (double fs)
    {
        window_ = (int) (0.19 * fs); stray_ = (int) (0.14 * fs); length_ = window_ + stray_ + 8;
        for (auto& m : live_) m.prepare (length_);
        for (auto& f : frames_) for (auto& d : f.d) d.assign ((size_t) length_, 0.0f);
        turnC_ = std::cos (2.0 * kPi / window_); turnS_ = std::sin (2.0 * kPi / window_); clear();
    }
    void clear() noexcept
    {
        for (auto& m : live_) m.clear();
        for (auto& f : frames_) for (auto& v : f.voices) v = {};
        noise_ = dsp::Noise (0xF1u); now_ = -1; until_ = 0; turn_ = 0;
    }
    void hear (float l, float r) noexcept { live_[0].write (l); live_[1].write (r); }
    void mark() noexcept
    {
        turn_ = (turn_ + 1) % kFrames; now_ = turn_; until_ = 0;
        for (int c = 0; c < 2; ++c) for (int k = 0; k < length_; ++k) frames_[now_].d[c][(size_t) k] = live_[c].at (length_ - k);
    }
    void empty() noexcept { now_ = -1; }
    void read (float& l, float& r) noexcept
    {
        l = r = 0.0f;
        if (now_ >= 0 && --until_ <= 0)
        {
            until_ = window_ / kVoices; Frame& f = frames_[now_];
            f.voices[f.next] = { (int) (stray_ * (0.5 + 0.5 * noise_.next())), window_, 1.0, 0.0 }; f.next = (f.next + 1) % kVoices;
        }
        for (auto& f : frames_) for (auto& v : f.voices)
        {
            if (v.left <= 0) continue;
            const auto w = (float) (0.5 - 0.5 * v.c); const double c = v.c * turnC_ - v.s * turnS_; v.s = v.s * turnC_ + v.c * turnS_; v.c = c; --v.left;
            l += w * f.d[0][(size_t) v.place]; r += w * f.d[1][(size_t) v.place]; ++v.place;
        }
        l *= 0.8165f; r *= 0.8165f;
    }
private:
    static constexpr int kVoices = 4, kFrames = 4;
    struct Voice { int place = 0, left = 0; double c = 1.0, s = 0.0; };
    struct Frame { std::vector<float> d[2]; Voice voices[kVoices]; int next = 0; };
    Ring live_[2];
    Frame frames_[kFrames];
    dsp::Noise noise_;
    double turnC_ = 1.0, turnS_ = 0.0;
    int window_ = 9000, stray_ = 6000, length_ = 15000, now_ = -1, until_ = 0, turn_ = 0;
};

class WornAndWhole : public ReverbBlock
{
public:
    enum { mixP, decayP, modifyP, dwellP, predelayP, toneP, wornP, wholeP, routeP, wornOnP, wholeOnP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;
    static constexpr double kRound[3] { 53.3, 71.9, 89.3 }, kSmear[2][2] { { 7.9, 17.9 }, { 9.7, 15.1 } };
    static constexpr double kEarly[4] { 23.9, 31.7, 41.9, 53.1 }, kLate[4] { 61.7, 47.9, 83.3, 71.3 }, kSoft[4] { 9.1, 12.7, 16.3, 11.3 };

protected:
    void build() override
    {
        for (int i = 0; i < 3; ++i) { loop_[i].prepare (0.001 * kRound[i] * fs_ + 60.0); loopLength_[i] = prime (0.001 * kRound[i] * fs_); }
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 2; ++k) smear_[c][k].prepare (0.001 * kSmear[c][k] * fs_);
            coil_[c].prepare (fs_, c ? 4700.0 : 4350.0, 60, 0.62); wire_[c].prepare (0.05 * fs_); thin_[c].set (fs_, 120.0); hum_[c].set (fs_, 60.0);
        }
        for (int i = 0; i < 4; ++i) { early_[i].prepare (0.0016 * kEarly[i] * fs_ + 8.0); late_[i].prepare (0.0016 * kLate[i] * fs_ + 60.0); soft_[i].prepare (0.001 * kSoft[i] * fs_); }
        frame_.prepare (fs_);
        wow_.prepare (fs_, 0x7A9Eu); flutter_.prepare (fs_, 0x33u); octave_.prepare (fs_, 12.0, 0x99u); lag_.prepare (fs_, 200.0);
        dark_.prepare (fs_); clear_.prepare (fs_); ear_.prepare (fs_, 3.0, 160.0); tail_.prepare (fs_, 20.0, 260.0); drops_.prepare (fs_, 0xD0u); drops_.pace (0.16);
        worn_.prepare (fs_); whole_.prepare (fs_); route_.prepare (fs_);
        for (auto* g : { &blend_, &dirt_, &frozen_, &wornOn_, &wholeOn_, &push_ }) g->prepare (fs_, 20.0);
    }
    void clear() noexcept override
    {
        for (int i = 0; i < 3; ++i) { loop_[i].clear(); loopAt_[i].jump (loopLength_[i]); mirror_[i].s = 0.0f; }
        for (int c = 0; c < 2; ++c) { for (auto& p : smear_[c]) p.clear(); coil_[c].clear(); wire_[c].clear(); thin_[c].reset(); hum_[c].reset(); springBack_[c] = 0.0f; springDull_[c].s = 0.0f; }
        for (int i = 0; i < 4; ++i) { early_[i].clear(); late_[i].clear(); soft_[i].clear(); loss_[i].s = 0.0f; }
        frame_.clear();
        wow_.clear(); flutter_.clear(); octave_.clear(); lag_.clear(); dark_.clear(); clear_.clear(); ear_.clear(); tail_.clear(); drops_.reset(); sway_.clear();
        noise_ = dsp::Noise (0x71CEu); clock_ = 0.0; since_ = 1.0; waiting_ = -1.0; lastDb_ = -90.0; side_ = 0.0f;
    }
    void settings (bool now) noexcept override
    {
        worn_.ask (choice (wornP), now); whole_.ask (choice (wholeP), now); route_.ask (choice (routeP), now);
        if (now) shape();
        const double tone = 0.01 * value (toneP), m = 0.01 * value (modifyP);
        dark_.set (between (700.0, 9000.0, tone), 1.9, now); clear_.set (between (1500.0, 15000.0, tone) * (choice (wholeP) == 2 ? 0.7 : 1.0), 0.71, now);
        dirt_.set (m); wow_.set (0.55, 6.0 + 85.0 * m * m, 0.55, now); flutter_.set (7.3, 34.0 * m * m, 0.4, now);
        const double octave = 2.0 * m - 1.0; blend_.set (choice (wornP) == 1 ? std::sqrt (std::abs (octave)) : 0.0); octave_.set (octave < 0.0 ? -12.0 : 12.0, octave < 0.0 ? -12.0 : 12.0, now);
        frozen_.set (choice (wornP) == 2 ? 1.5 * m : 1.0);
        wornOn_.set (isOn (wornOnP) ? 1.0 : 0.0); wholeOn_.set (isOn (wholeOnP) ? 1.0 : 0.0); push_.set (0.75 + 0.007 * value (dwellP));
        lag_.set (value (predelayP), now);
        mix (value (mixP), dsp::dbToGain (value (levelP)));
        const double whole = isOn (wholeOnP) ? dwell() : 0.0, worn = ! isOn (wornOnP) ? 0.0 : choice (wornP) == 0 ? broken() : kNever;
        trails (isOn (trailsP), worn >= kNever ? kNever : worn + whole + 0.6);
        for (int b = 0; b < kBands; ++b) show (b, whole / (1.0 + std::pow (kBandHz[b] / 5000.0, 2.0)));
        if (now) for (auto* g : { &blend_, &dirt_, &frozen_, &wornOn_, &wholeOn_, &push_ }) g->snap();
    }
    double dwell() const noexcept  { return between (0.5, 14.0, 0.01 * value (dwellP)); }
    double broken() const noexcept { return between (0.4, 24.0, 0.01 * value (decayP)); }
    void tick() noexcept override
    {
        if (worn_.tick()) frame_.empty();
        if (whole_.tick()) shape();
        route_.tick();
        for (auto* g : { &blend_, &dirt_, &frozen_, &wornOn_, &wholeOn_, &push_ }) g->tick();
        wow_.tick(); flutter_.tick(); octave_.tick(); dark_.tick(); clear_.tick(); drops_.tick(); sway_.tick (0.4, fs_);
        const double grid = kGrid / fs_, db = ear_.db();
        // Shim: the frames swap at the pace of Decay. Black: a note above the threshold takes the place.
        since_ += grid;
        if (worn_.program() == 1)
        {
            clock_ += grid;
            if (clock_ >= between (0.1, 2.6, 0.01 * value (decayP)) && ! atMax (decayP)) { clock_ = 0.0; frame_.mark(); }
        }
        else if (worn_.program() == 2)
        {
            const double threshold = -58.0 + 0.5 * value (decayP);
            if (waiting_ < 0.0 && since_ > 0.12 && db > threshold && db > lastDb_ + 0.8 && ! atMax (decayP)) waiting_ = 0.21;   // hear the note, then keep it
            if (waiting_ >= 0.0 && (waiting_ -= grid) < 0.0) { frame_.mark(); since_ = 0.0; }
            lastDb_ = db;
        }
        const double seconds = worn_.program() == 0 ? broken() : 1.6;
        for (int i = 0; i < 3; ++i)
        {
            loopAt_[i].aim (loopLength_[i] + 0.0005 * fs_ * sway_.at[i]);
            loopKeep_[i] = (float) fading (loopLength_[i], seconds, fs_); mirror_[i].k = (float) Dull::of (worn_.program() == 0 ? 3600.0 : 6500.0, fs_);
        }
        for (int i = 0; i < 4; ++i)
        {
            lateAt_[i].aim (lateLength_[i] + 0.00026 * fs_ * sway_.at[3 + i]);
            keep_[i] = (float) fading (earlyLength_[i] + lateLength_[i] + soft_[i].length(), dwell(), fs_); loss_[i].k = (float) Dull::of (whole_.program() == 0 ? 4800.0 : 9500.0, fs_);
        }
        const double wire = 0.001 * 33.0 * fs_;
        for (int c = 0; c < 2; ++c) { springKeep_[c] = (float) fading (wire + coil_[c].delay(), 0.55 * dwell(), fs_); springDull_[c].k = (float) Dull::of (5200.0, fs_); }
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float a[2][kGrid], b[2][kGrid];
        ear_.listen (l, r, n);
        const int way = route_.program();
        std::copy (l, l + n, a[0]); std::copy (r, r + n, a[1]); std::copy (l, l + n, b[0]); std::copy (r, r + n, b[1]);
        float on[kGrid], off[kGrid];
        for (int i = 0; i < n; ++i) { on[i] = wornOn_.next(); off[i] = wholeOn_.next(); }
        // A half that is switched off lets what comes to it pass on.
        const auto passing = [n] (float (&to)[2][kGrid], const float (&dry)[2][kGrid], const float* g) { for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) to[c][i] = g[i] * to[c][i] + (1.0f - g[i]) * dry[c][i]; };
        const auto quiet = [n] (float (&x)[2][kGrid], const float* g) { for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) x[c][i] *= g[i]; };
        if (way == 0) { worn (a, n); whole (b, n); quiet (a, on); quiet (b, off); for (int i = 0; i < n; ++i) { outL[i] = 0.75f * (a[0][i] + b[0][i]); outR[i] = 0.75f * (a[1][i] + b[1][i]); } }
        else if (way == 1)
        {
            worn (a, n); passing (a, b, on); std::copy (&a[0][0], &a[0][0] + 2 * kGrid, &b[0][0]); whole (b, n);
            // The broken one stays audible through the other.
            for (int i = 0; i < n; ++i) { const float w = 1.0f - off[i] + 0.6f * off[i] * on[i]; outL[i] = off[i] * 0.8f * b[0][i] + w * a[0][i]; outR[i] = off[i] * 0.8f * b[1][i] + w * a[1][i]; }
        }
        else
        {
            whole (b, n); passing (b, a, off); std::copy (&b[0][0], &b[0][0] + 2 * kGrid, &a[0][0]); worn (a, n);
            for (int i = 0; i < n; ++i) { const float w = 1.0f - on[i] + 0.45f * off[i] * on[i]; outL[i] = on[i] * a[0][i] + w * b[0][i]; outR[i] = on[i] * a[1][i] + w * b[1][i]; }
        }
        route_.process (outL, outR, n);
    }
private:
    void shape() noexcept
    {
        const double s = 0.001 * fs_ * (whole_.program() == 0 ? 1.55 : 0.62);
        for (int i = 0; i < 4; ++i) { earlyLength_[i] = prime (s * kEarly[i]); lateLength_[i] = prime (s * kLate[i]); lateAt_[i].jump (lateLength_[i]); }
    }
    void worn (float (&x)[2][kGrid], int n) noexcept
    {
        const int program = worn_.program();
        for (int i = 0; i < n; ++i)
        {
            float in[2] { x[0][i], x[1][i] };
            if (program != 0)
            {
                frame_.hear (in[0], in[1]);
                float a[2]; frame_.read (a[0], a[1]);
                const float g = frozen_.next(); in[0] = g * a[0]; in[1] = g * a[1];
            }
            x[0][i] = in[0]; x[1][i] = in[1];
        }
        if (program == 1)
        {
            float o[2][kGrid]; std::copy (&x[0][0], &x[0][0] + 2 * kGrid, &o[0][0]); octave_.process (o[0], o[1], n);
            for (int i = 0; i < n; ++i) { const float b = blend_.next(); for (int c = 0; c < 2; ++c) x[c][i] = (1.0f - 0.45f * b) * x[c][i] + 1.1f * b * o[c][i]; }
        }
        const float wet = program == 0 ? 0.5f : 0.45f, straight = program == 0 ? 0.0f : 0.85f;
        for (int i = 0; i < n; ++i)
        {
            float in[2] { (float) hum_[0].high (x[0][i]), (float) hum_[1].high (x[1][i]) }, v[3];
            const float plain[2] { in[0], in[1] };
            for (int c = 0; c < 2; ++c) for (auto& p : smear_[c]) in[c] = p.run (in[c], 0.6f);
            for (int k = 0; k < 3; ++k) v[k] = loopKeep_[k] * mirror_[k].run (loop_[k].read (loopAt_[k].next()));
            const float s = (2.0f / 3.0f) * (v[0] + v[1] + v[2]);
            loop_[0].write (s - v[0] + 0.7f * in[0]); loop_[1].write (s - v[1] + 0.7f * in[1]); loop_[2].write (s - v[2] + 0.35f * (in[0] - in[1]));
            x[0][i] = wet * (v[0] + 0.7f * v[2] + 0.3f * v[1]) + straight * plain[0]; x[1][i] = wet * (v[1] - 0.7f * v[2] + 0.3f * v[0]) + straight * plain[1];
        }
        if (program == 0)
        {
            wow_.process (x[0], x[1], n); flutter_.process (x[0], x[1], n);
            tail_.listen (x[0], x[1], n);
            const float drop = (float) smooth ((drops_.at (0) - 0.42) / 0.3), hiss = 0.12f * tail_.value();
            for (int i = 0; i < n; ++i)
            {
                const float d = dirt_.next(), g = 1.0f + 7.0f * d * d, lost = 1.0f - 0.85f * d * drop; side_ += 0.02f * (lost - side_);
                for (int c = 0; c < 2; ++c) x[c][i] = side_ * tame (g * x[c][i]) / std::sqrt (g) + d * hiss * (float) noise_.next();
            }
        }
        dark_.process (x[0], x[1], n, Tone::Kind::low);
        worn_.process (x[0], x[1], n);
    }
    void whole (float (&x)[2][kGrid], int n) noexcept
    {
        lag_.process (x[0], x[1], n);
        for (int i = 0; i < n; ++i)
        {
            const float p = push_.next(), in[2] { p * (float) thin_[0].high (x[0][i]), p * (float) thin_[1].high (x[1][i]) };
            if (whole_.program() == 2)
            {
                float y[2];
                for (int c = 0; c < 2; ++c)
                {
                    const float d = wire_[c].at ((int) ((c ? 0.0371 : 0.0293) * fs_)); wire_[c].write (tame (0.8f * in[c] + 0.7f * springBack_[1 - c]));
                    y[c] = coil_[c].run (d); springBack_[c] = springKeep_[c] * springDull_[c].run (y[c]);
                }
                x[0][i] = 0.75f * (y[0] + 0.5f * y[1]); x[1][i] = 0.75f * (y[1] - 0.5f * y[0]);
                continue;
            }
            float v[4], w[4]; const float even = whole_.program() == 0 ? 0.48f : 0.4f;
            for (int k = 0; k < 4; ++k) v[k] = keep_[k] * loss_[k].run (late_[k].read (lateAt_[k].next()));
            v[0] += 0.7f * in[0]; v[1] += 0.7f * in[1];
            constexpr float c1 = 0.7660f, s1 = 0.6428f, c2 = 0.6691f, s2 = 0.7431f;         // 40 and 48 degrees
            w[0] = c1 * v[0] - s1 * v[2]; w[2] = s1 * v[0] + c1 * v[2]; w[1] = c1 * v[1] - s1 * v[3]; w[3] = s1 * v[1] + c1 * v[3];
            for (int k = 0; k < 4; ++k) { const float d = early_[k].at (earlyLength_[k]); early_[k].write (w[k]); w[k] = soft_[k].run (d, 0.57f); }
            v[0] = c2 * w[0] - s2 * w[1]; v[1] = s2 * w[0] + c2 * w[1]; v[2] = c2 * w[2] - s2 * w[3]; v[3] = s2 * w[2] + c2 * w[3];
            const float y0 = v[0] - v[3] + late_[1].at (lateLength_[1] / 3) - 0.8f * late_[2].at (lateLength_[2] * 5 / 8), y1 = v[1] + v[2] - late_[0].at (lateLength_[0] * 2 / 5) + 0.8f * late_[3].at (lateLength_[3] * 4 / 7);
            for (int k = 0; k < 4; ++k) late_[k].write (v[k]);
            x[0][i] = even * y0; x[1][i] = even * y1;
        }
        clear_.process (x[0], x[1], n, Tone::Kind::low);
        whole_.process (x[0], x[1], n);
    }
    Ring loop_[3], early_[4], late_[4], wire_[2];
    Pass smear_[2][2], soft_[4];
    Chirp coil_[2];
    StillFrames frame_;
    Mover loopAt_[3], lateAt_[4];
    Dull mirror_[3], loss_[4], springDull_[2];
    Sways<7> sway_;
    Wow wow_, flutter_;
    Shifter octave_;
    PreDelay lag_;
    Tone dark_, clear_;
    Ear ear_, tail_;
    Drift<1> drops_;
    Changeover worn_, whole_, route_;
    Glide blend_, dirt_, frozen_, wornOn_, wholeOn_, push_;
    dsp::OnePole thin_[2], hum_[2];
    dsp::Noise noise_;
    float loopKeep_[3] {}, keep_[4] {}, springKeep_[2] {}, springBack_[2] {}, side_ = 0.0f;
    int loopLength_[3] {}, earlyLength_[4] {}, lateLength_[4] {};
    double clock_ = 0.0, since_ = 0.0, waiting_ = -1.0, lastDb_ = -90.0;
};
} // namespace

void addWornAndWhole (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.worn-and-whole"; i.name = "Worn and Whole"; i.reference = "Chase Bliss Dark World";
    i.note = "Two separate reverbs: a worn one (failing tape, two frozen frames that take turns with an octave, or a frozen note that only a louder one replaces) and a whole one (hall, plate, spring), side by side or one into the other. "
             "Our own design after the published controls and behaviour.";
    i.params = { percent ("mix", "Mix", 52), percent ("decay", "Decay", 62), percent ("modify", "Modify", 62), percent ("dwell", "Dwell", 58), linear ("predelay", "Pre-Delay", Unit::milliseconds, 0, 200, 25, true), percent ("tone", "Tone", 62),
                 choices ("dark", "Worn Program", { "Mod", "Shim", "Black" }, 0), choices ("world", "Whole Program", { "Hall", "Plate", "Spring" }, 0),
                 choices ("route", "Routing", { "Parallel", "Worn > Whole", "Whole > Worn" }, 1), turnedOn ("darkon", "Worn"), turnedOn ("worldon", "Whole"), outLevel(), tailSwitch() };
    addBlock<WornAndWhole> (r, i);
}
} // namespace mr::reverb
