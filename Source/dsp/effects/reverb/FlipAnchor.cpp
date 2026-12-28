// Flip Anchor: the one reverse block that is nobody's pedal. It does what none of the others can do: the window that is
// read backwards and the speed it is read with are set apart, and the lows need not go through any of it.
//
//   in -> crossover -> lows: to the middle, once, beside everything else
//                   -> top:  Flip   the last window backwards, at its own speed -> four all-passes
//                            Rise   four all-passes -> 96 reflections a side that grow and stop
//                            -> a hall that can be held -> low cut, tone -> width
//
// Flip. A new window begins every Time. It reads towards the past while the pen goes on, so a window covers Time x Speed
// of what was played: half speed gives the last half of it an octave lower, double speed all of it and as much again from
// before. The first note after a rest starts the clock, so its first sound comes one Time later and never by chance.
//
// Low Anchor. The dry sound is in the mix already. What is added beside it is only what the middle still lacks of the
// lows: level x low - dry x low. So they are there once at every place of Mix, and nothing in the way of the top delays them.
#include "ReverseParts.h"
#include "../filter/Strikes.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;
using namespace reverses;

class Window
{
public:
    static constexpr double kFastest = 2.0, kOverlap = 0.12;
    void prepare (double fs, double longest)
    {
        fs_ = fs; for (auto& m : memory_) m.prepare ((1.0 + kFastest) * longest * (1.0 + kOverlap) + 0.03 * fs + 64.0); clear();
    }
    void clear() noexcept { for (auto& m : memory_) m.clear(); for (auto& v : voices_) v = {}; next_ = 0; left_ = 0; fade_ = 1.0; quiet_ = 1 << 28; }
    // From the next window on. `rise` in dB, from its beginning to its end. `early`: how much sooner than after a whole window
    // the first one begins, for what makes it late behind it.
    void set (double samples, double speed, double rise, double early) noexcept { length_ = std::max (512, (int) std::lround (samples)); early_ = (int) early; speed_ = speed; rise_ = rise; }
    void run (float& l, float& r) noexcept
    {
        // The first sound after a rest that is as long as a window starts the clock.
        if (std::max (std::abs (l), std::abs (r)) > 0.004f) { if (quiet_ > length_) left_ = length_ - early_; quiet_ = 0; } else if (quiet_ < (1 << 28)) ++quiet_;
        if (--left_ < 0) begin();
        if (fade_ < 1.0)
        {
            fade_ = std::min (1.0, fade_ + step_);
            const double in = 0.5 - 0.5 * std::cos (kPi * fade_), out = 1.0 - in, norm = 1.0 / std::sqrt (in * in + out * out + 2.0 * like_ * in * out);
            for (size_t k = 0; k < voices_.size(); ++k) { Voice& v = voices_[k]; v.gain = k == now_ ? in * norm : fade_ >= 1.0 ? 0.0 : v.from * out * norm; }
        }
        float a = 0.0f, b = 0.0f;
        for (auto& v : voices_)
        {
            if (v.gain <= 0.0) continue;
            const float g = (float) (v.gain * v.level); a += g * memory_[0].read (v.back); b += g * memory_[1].read (v.back);
            v.back += 1.0 + v.speed; if (v.level < v.top) v.level = std::min (v.top, v.level * v.up);
        }
        memory_[0].write (l); memory_[1].write (r); l = a; r = b;
    }
private:
    struct Voice { double back = 2.0, speed = 1.0, gain = 0.0, from = 0.0, level = 1.0, up = 1.0, top = 1.0; };
    void begin() noexcept
    {
        const Voice& old = voices_[now_]; const int start = match (old.gain > 0.0 ? (int) old.back : -1);
        for (auto& v : voices_) v.from = v.gain;
        now_ = next_; next_ = (next_ + 1) % voices_.size();
        // Most of what the curve takes away from the whole window is given back.
        const double mean = rise_ > 0.1 ? (1.0 - std::pow (10.0, -0.1 * rise_)) / (0.1 * rise_ * std::log (10.0)) : 1.0, top = std::pow (mean, -0.35);
        voices_[now_] = { 2.0 + start, speed_, 0.0, 0.0, top * dsp::dbToGain (-rise_), dsp::dbToGain (rise_ / length_), top };
        fade_ = 0.0; step_ = 1.0 / std::max (64.0, kOverlap * length_); left_ = length_;
    }
    // Up to one period of 75 Hz back: where the wave, read backwards, goes on from what is being read. On the tape both
    // are read at one speed, so it does not matter which.
    int match (int old) noexcept
    {
        like_ = 1.0; if (old < 0) return 0;
        const int reach = (int) (fs_ / 75.0), stride = std::max (1, (int) (fs_ / 8000.0)); constexpr int points = 96;
        const auto at = [this] (int k) { return (double) memory_[0].at (k) + (double) memory_[1].at (k); };
        std::array<double, points> was; double aa = 1.0e-14; for (int k = 0; k < points; ++k) { was[(size_t) k] = at (old + k * stride); aa += was[(size_t) k] * was[(size_t) k]; }
        double best = -1.0; int where = 0;
        const auto like = [&] (int s) { double ab = 0.0, bb = 1.0e-14; for (int k = 0; k < points; ++k) { const double v = at (2 + s + k * stride); ab += was[(size_t) k] * v; bb += v * v; } return ab / std::sqrt (aa * bb); };
        const int coarse = std::max (1, (int) (fs_ / 16000.0)); for (int s = 0; s <= reach; s += coarse) if (const double v = like (s); v > best + 0.02) { best = v; where = s; }
        for (int s = std::max (0, where - coarse); s <= where + coarse; ++s) if (const double v = like (s); v > best) { best = v; where = s; }
        like_ = std::clamp (best, 0.0, 1.0); return best > 0.1 ? where : 0;
    }
    Ring memory_[2];
    std::array<Voice, 3> voices_ {};
    size_t now_ = 0, next_ = 0;
    double fs_ = 48000.0, speed_ = 1.0, rise_ = 0.0, fade_ = 1.0, step_ = 0.01, like_ = 1.0;
    int length_ = 24000, early_ = 0, left_ = 0, quiet_ = 1 << 28;
};

class FlipAnchor : public ReverbBlock
{
public:
    enum { shapeP, timeP, syncP, speedP, mixP, riseP, spreadP, tailP, anchorP, crossP, widthP, holdP, cutP, toneP, lowCutP, levelP, trailsP };
    using ReverbBlock::ReverbBlock;

    // How late it is, for the display: when the first sound comes and when the swell ends, both after the note.
    int numReadouts() const noexcept override { return 2; }
    const char* readoutName (int i) const noexcept override { return i == 0 ? "First sound ms" : i == 1 ? "Swell ends ms" : ""; }
    float readout (int i) const noexcept override { return i == 0 || i == 1 ? late_[i].load (std::memory_order_relaxed) : 0.0f; }

protected:
    void build() override
    {
        besides_ = true; window_.prepare (fs_, 2.02 * fs_); rising_.prepare (fs_, 2.05 * fs_, 0xF11Bu); watch_.prepare (fs_); watch_.setThreshold (-46.0);
        air_.prepare (fs_, 1.0); edges_.prepare (fs_); change_.prepare (fs_);
        for (auto* g : { &spread_, &width_, &anchor_, &tail_, &sway_ }) g->prepare (fs_, 25.0);
        for (auto* g : { &direct_, &whole_ }) g->prepare (fs_, 12.0);          // in step with the dry sound of the frame
        cross_.prepare (fs_, 20.0); alias_.prepare (fs_, 20.0);
        constexpr double ms[2][4] { { 3.7, 6.7, 11.3, 17.9 }, { 4.3, 6.1, 12.7, 16.5 } };
        cloudy_ = 1.0e9; for (int c = 0; c < 2; ++c) { double all = 0.0; for (int k = 0; k < 4; ++k) { cloud_[c][k].prepare (0.001 * ms[c][k] * fs_); all += cloud_[c][k].length(); } cloudy_ = std::min (cloudy_, all); }
    }
    void clear() noexcept override
    {
        window_.clear(); rising_.clear(); watch_.reset(); air_.clear(); edges_.clear();
        for (auto& c : cloud_) for (auto& p : c) p.clear();
        for (auto& c : low_) for (auto& f : c) f.reset();
        for (auto& c : top_) for (auto& f : c) f.reset();
        for (auto& c : band_) for (auto& f : c) f.reset();
        for (auto& s : beside_) std::fill (std::begin (s), std::end (s), 0.0f);
    }
    double milliseconds() const noexcept
    {
        // The same list of notes as in the echoes. One that is too long is halved until it fits.
        static constexpr double quarters[] { 0.0, 1.0 / 8, 1.0 / 6, 3.0 / 16, 1.0 / 4, 1.0 / 3, 3.0 / 8, 1.0 / 2, 2.0 / 3, 3.0 / 4, 1.0, 4.0 / 3, 3.0 / 2, 2.0, 8.0 / 3, 3.0, 4.0, 6.0, 8.0 };
        const int note = std::clamp (choice (syncP), 0, (int) std::size (quarters) - 1); if (note == 0) return value (timeP);
        double t = quarters[note] * 60000.0 / std::clamp (tempo(), 20.0, 400.0); while (t > 2000.0) t *= 0.5; while (t < 60.0) t *= 2.0; return t;
    }
    void settings (bool now) noexcept override
    {
        const double ms = milliseconds(), length = 0.001 * ms * fs_, speed = value (speedP), gain = dsp::dbToGain (value (levelP)); follow (choice (syncP) > 0);
        change_.ask (choice (shapeP), now);
        // Four all-passes make a sound as late as they are long together. The swell begins that much sooner, so that Time is what is heard.
        const double early = std::min (cloudy_, 0.5 * length); window_.set (length, speed, 0.24 * value (riseP), early); rising_.design (length - early, 10.0 + 0.44 * value (riseP), now);
        spread_.set (0.0064 * value (spreadP)); width_.set (0.01 * value (widthP)); anchor_.set (isOn (anchorP) ? 1.0 : 0.0);
        const bool hold = isOn (holdP); air_.hold (hold); air_.set (0.5 + 0.055 * value (tailP), 5200.0, now); tail_.set (std::max (0.0105 * value (tailP), hold ? 0.8 : 0.0)); sway_.set (hold ? 0.0 : 0.6);      // standing still nothing of it is lost
        edges_.set (value (lowCutP), value (toneP), now); cross_.set (std::log (value (crossP))); alias_.set (std::log (std::min (0.45, 0.42 / std::max (1.0, speed)) * fs_));
        const double m = 0.01 * value (mixP); mix (value (mixP), gain); direct_.set (std::min (1.0, 2.0 * (1.0 - m)) * gain); whole_.set (gain);
        if (now) { for (auto* g : { &spread_, &width_, &anchor_, &tail_, &sway_, &direct_, &whole_, &cross_, &alias_ }) g->snap(); tune(); }
        const bool flip = choice (shapeP) == 0; late_[0].store ((float) (flip ? ms : 0.0), std::memory_order_relaxed); late_[1].store ((float) (flip ? 2.0 * ms - 1000.0 * early / fs_ : ms), std::memory_order_relaxed);
        trails (isOn (trailsP), hold ? kNever : 0.001 * ms * (flip ? 1.0 + Window::kOverlap + std::max (1.0, speed) * (1.0 + Window::kOverlap) : 1.0) + 0.45 + (value (tailP) > 0.0f ? 0.5 + 0.055 * value (tailP) : 0.0));
    }
    void tune() noexcept
    {
        const double hz = std::exp ((double) cross_.end()), most = std::exp ((double) alias_.end());
        for (auto& c : low_) for (auto& f : c) f.set (fs_, hz);
        for (auto& c : top_) for (size_t k = 0; k < 2; ++k) c[k].set (fs_, hz, k == 0 ? 0.541196 : 1.306563);
        for (auto& c : band_) for (size_t k = 0; k < 2; ++k) c[k].set (fs_, most, k == 0 ? 0.541196 : 1.306563);
    }
    void tick() noexcept override
    {
        if (change_.tick()) { window_.clear(); rising_.clear(); for (auto& c : cloud_) for (auto& p : c) p.clear(); }
        const bool turning = ! (cross_.resting() && alias_.resting()); for (auto* g : { &spread_, &width_, &anchor_, &tail_, &sway_, &direct_, &whole_, &cross_, &alias_ }) g->tick(); if (turning) tune();
        air_.tick (sway_.end()); edges_.tick();
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        float x[2][kGrid]; const bool flip = change_.program() == 0, cutting = ! flip && isOn (cutP);
        for (int i = 0; i < n; ++i)
        {
            const float in[2] { l[i], r[i] }, a = anchor_.next(), d = direct_.next(), g = whole_.next(); float under[2];
            for (size_t c = 0; c < 2; ++c)
            {
                under[c] = (float) low_[c][1].low (low_[c][0].low (in[c]));
                x[c][i] = in[c] + a * ((float) top_[c][1].process (top_[c][0].process (in[c]).high).high - in[c]);
            }
            const float middle = 0.5f * g * (under[0] + under[1]);
            beside_[0][i] = a * (middle - d * under[0]); beside_[1][i] = a * (middle - d * under[1]);
            if (watch_.process (0.5 * (in[0] + in[1])) && cutting) rising_.cut();
        }
        if (flip)
            for (int i = 0; i < n; ++i)
            {
                const float g = spread_.next(); float a = (float) band_[0][1].process (band_[0][0].process (x[0][i]).low).low, b = (float) band_[1][1].process (band_[1][0].process (x[1][i]).low).low; window_.run (a, b);
                for (auto& p : cloud_[0]) a = p.run (a, g);
                for (auto& p : cloud_[1]) b = p.run (b, g);
                outL[i] = 1.2f * a; outR[i] = 1.2f * b;
            }
        else
        {
            for (int i = 0; i < n; ++i)
            {
                const float g = spread_.next(); float a = x[0][i], b = x[1][i];
                for (auto& p : cloud_[0]) a = p.run (a, g);
                for (auto& p : cloud_[1]) b = p.run (b, g);
                x[0][i] = a; x[1][i] = b;
            }
            rising_.process (x[0], x[1], outL, outR, n);
            for (int i = 0; i < n; ++i) { outL[i] *= 2.0f; outR[i] *= 2.0f; }
        }
        change_.process (outL, outR, n);
        for (int i = 0; i < n; ++i) { float a = outL[i], b = outR[i]; air_.run (a, b); const float t = tail_.next(); outL[i] += t * a; outR[i] += t * b; }
        edges_.process (outL, outR, n);
        for (int i = 0; i < n; ++i) { const float w = width_.next(), m = 0.5f * (outL[i] + outR[i]), s = 0.5f * w * (outL[i] - outR[i]); outL[i] = m + s; outR[i] = m - s; }
    }
private:
    Window window_;
    Rising<96> rising_;
    filter::Strikes watch_;
    Air air_;
    Edges edges_;
    Changeover change_;
    Pass cloud_[2][4];
    std::array<std::array<dsp::OnePole, 2>, 2> low_;       // 12 dB an octave, a quarter turn at the crossover: beside a dry sound of any level nothing cancels
    std::array<std::array<dsp::Svf, 2>, 2> top_, band_;    // 24 dB an octave, and what would fold when it is read faster
    Glide spread_, width_, anchor_, tail_, sway_, direct_, whole_, cross_, alias_;
    double cloudy_ = 0.0;
    std::atomic<float> late_[2] { 0.0f, 0.0f };
};
} // namespace

void addFlipAnchor (Registry& r)
{
    EffectInfo i;
    i.method = Method::behavioural;
    i.id = "reverb.flip-anchor"; i.name = "Flip Anchor";
    i.note = "Our own block, after no single device. Flip reads the last window backwards, and the window and the speed it is read with are set apart; Rise lets reflections grow and stop. "
             "Low Anchor keeps what lies under the crossover in the middle, once and dry, and sends only the top through it. Hold keeps the hall behind it. The first sound of Flip comes one Time after the note.";
    i.params = { choices ("shape", "Shape", { "Flip", "Rise" }, 0), logParam ("time", "Time", Unit::milliseconds, 60, 2000, 500, true),
                 choices ("sync", "Sync", { "Off", "1/32", "1/16T", "1/32D", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/1T", "1/2D", "1/1", "1/1D", "2/1" }, 0),
                 logParam ("speed", "Read Speed", Unit::ratio, 0.5f, 2.0f, 1.0f), percent ("mix", "Mix", 40), percent ("rise", "Rise", 50), percent ("spread", "Diffusion", 55), percent ("tail", "Tail", 20),
                 toggle ("anchor", "Low Anchor"), logParam ("cross", "Crossover", Unit::hertz, 60, 600, 180), percent ("width", "Top Width", 100), toggle ("hold", "Hold"), turnedOn ("cut", "New Note Cuts"),
                 logParam ("tone", "Tone", Unit::hertz, 600, 16000, 8500), logParam ("lowcut", "Low Cut", Unit::hertz, 20, 1000, 70), outLevel(), tailSwitch() };
    addBlock<FlipAnchor> (r, i);
}
} // namespace mr::reverb
