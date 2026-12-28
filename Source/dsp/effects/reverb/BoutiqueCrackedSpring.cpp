// Cracked Spring: three cheap echo chips and a coil in a ring that wears out as it goes round.
//
//   in -> Attack: a preamp that gives way -> (+) -> chip 1 -> chip 2 -> chip 3 -> coil --+--> voice -> out
//                                             ^                                          |
//                                             +---- Regeneration <- crackle <- limiter <-+
//   chip: a line on a slow clock (Size), the sound held in steps, a dull filter, soft walls
#include "BoutiqueParts.h"

namespace mr::reverb
{
namespace
{
using namespace boutique;

class CrackedSpring : public ReverbBlock
{
public:
    enum { attackP, sizeP, regenP, levelP, voiceP, havocP, trailsP, directP };
    using ReverbBlock::ReverbBlock;
    static constexpr double kMs[3] { 23.9, 31.3, 41.7 };
    static constexpr double kMost = 9.0;

protected:
    void build() override
    {
        for (int i = 0; i < 3; ++i) chip_[i].line.prepare (0.001 * kMs[i] * kMost * fs_ + 64.0);
        coil_[0].prepare (fs_, 4100.0, 54, 0.6); coil_[1].prepare (fs_, 3700.0, 38, 0.62);
        pre_.prepare (fs_); thin_.set (fs_, 130.0); block_.set (fs_, 60.0); ear_.prepare (fs_, 3.0, 120.0);
        for (auto* g : { &round_, &even_ }) g->prepare (fs_, 60.0);
        tone_.prepare (fs_); floor_.prepare (fs_);
    }
    void clear() noexcept override
    {
        for (auto& c : chip_) { c.line.clear(); c.dull.s = c.dull2.s = 0.0f; c.held = 0.0f; c.phase = 0.0; }
        for (auto& c : coil_) c.clear();
        pre_.clear(); thin_.reset(); block_.reset(); ear_.clear(); tone_.clear(); floor_.clear(); sway_.clear(); ring_ = 0.0f; noise_ = dsp::Noise (0x3AAu); fall_ = 0.0; crack_ = 1.0f; crackGoal_ = 1.0f;
        for (int i = 0; i < 3; ++i) { size_[i].set (goal (i), true); chip_[i].at.jump (size_[i].now); }
    }
    double goal (int i) const noexcept { return std::min (kMost, between (0.75, 6.0, 0.01 * value (sizeP)) * (1.0 + 0.5 * fall_)) * 0.001 * kMs[i] * fs_; }
    void settings (bool now) noexcept override
    {
        const double drive = 0.01 * value (attackP); pre_.set (2.0 + 44.0 * drive, 0.25 + 0.3 * drive, now); even_.set (0.42 / std::pow (dsp::dbToGain (44.0 * drive), 0.36));
        const bool bright = choice (voiceP) == 1;
        tone_.set (bright ? 5200.0 : 1900.0, bright ? 1.1 : 0.8, now); floor_.set (bright ? 240.0 : 90.0, 0.8, now);
        levels (0.01 * value (directP), atMin (levelP) ? 0.0 : 0.5 * dsp::dbToGain (value (levelP)));
        const double g = 0.0107 * value (regenP);
        trails (isOn (trailsP), g > 0.93 || isOn (havocP) ? kNever : 1.5 + 0.6 * 3.0 / std::max (0.05, -std::log10 (std::max (0.01, g))));
        for (int b = 0; b < kBands; ++b) show (b, g > 0.93 ? kNever : 0.5 + 0.1 * between (0.75, 6.0, 0.01 * value (sizeP)) * 3.0 / -std::log10 (std::max (0.01, g)));
        if (now) { for (auto* v : { &round_, &even_ }) v->snap(); round_.snap (g); for (int i = 0; i < 3; ++i) size_[i].set (goal (i), true); }
    }
    void tick() noexcept override
    {
        // Havoc: small sizes collapse, middle ones fade slowly, large ones hold.
        const double size = 0.01 * value (sizeP), g = 0.0107 * value (regenP); const bool havoc = isOn (havocP);
        round_.set (havoc ? (size < 0.35 ? 1.3 : size < 0.65 ? 0.985 : 1.08) : g);
        const double sinks = havoc && size < 0.35 ? 1.0 : 0.0; fall_ += (sinks > fall_ ? 0.00022 : 0.004) * 48000.0 / fs_ * (16.0 * sinks - fall_);
        for (auto* v : { &round_, &even_ }) v->tick();
        pre_.tick(); tone_.tick(); floor_.tick(); sway_.tick (0.7, fs_);
        const double wear = std::clamp (0.55 * g + 0.0045 * value (attackP) + 0.05 * fall_, 0.0, 1.0);
        for (int i = 0; i < 3; ++i)
        {
            size_[i].set (goal (i), false); const double samples = size_[i].tick (0.35); auto& c = chip_[i];
            c.at.aim (samples + 0.00025 * fs_ * (1.0 + sway_.at[i]));
            // The chip has so many cells: the longer it takes, the slower they are filled.
            const double rate = std::clamp (700.0 / (samples / fs_), 2600.0, 0.9 * fs_); c.step = rate / fs_;
            c.dull.k = c.dull2.k = (float) Dull::of (std::min (0.36 * rate, 6200.0), fs_); c.unit = (float) std::exp2 (-10.5 + 3.5 * wear);
        }
        // Loose contacts, more of them as the tail gets quiet.
        if (noise_.next() > 1.0 - 0.02 * wear * wear * 48000.0 / fs_) crackGoal_ = (float) (0.25 + 0.5 * wear * std::abs (noise_.next()));
        else crackGoal_ += 0.035f * (1.0f - crackGoal_);

    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        ear_.listen (l, r, n);
        for (int i = 0; i < n; ++i)
        {
            const float x = even_.next() * pre_.process ((float) thin_.high (0.5f * (l[i] + r[i])));
            float v = x + round_.next() * ring_, y[3];
            for (int k = 0; k < 3; ++k)
            {
                auto& c = chip_[k]; const float d = c.line.read (c.at.next());
                if ((c.phase += c.step) >= 1.0) { c.phase -= std::floor (c.phase); c.held = c.unit * std::trunc (v / c.unit); }  // no filter in front: it folds
                c.line.write (c.held); v = tame (c.dull2.run (c.dull.run (d)) * 1.25f) * 0.92f; y[k] = v;
            }
            crack_ += 0.02f * (crackGoal_ - crack_);
            const float a = coil_[0].run (v); ring_ = settled ((float) block_.high (crack_ * tame (a)));
            const float b = coil_[1].run (0.7f * (y[0] - y[1]));
            outL[i] = crack_ * (0.8f * a + 0.55f * y[0] + 0.35f * b); outR[i] = crack_ * (0.8f * b + 0.55f * y[1] + 0.45f * a - 0.3f * y[0]);
        }
        tone_.process (outL, outR, n, Tone::Kind::low); floor_.process (outL, outR, n, Tone::Kind::high);
    }
private:
    struct Chip { Ring line; Mover at; Dull dull, dull2; float held = 0.0f, unit = 0.001f; double phase = 0.0, step = 0.5; };
    Chip chip_[3];
    Chirp coil_[2];
    Stretch size_[3];
    Sways<3> sway_;
    Fuzz pre_;
    Ear ear_;
    Tone tone_, floor_;
    Glide round_, even_;
    dsp::OnePole thin_, block_;
    dsp::Noise noise_;
    float ring_ = 0.0f, crack_ = 1.0f, crackGoal_ = 1.0f;
    double fall_ = 0.0;
};
} // namespace

void addCrackedSpring (Registry& r)
{
    EffectInfo i;
    i.id = "reverb.cracked-spring"; i.name = "Cracked Spring"; i.reference = "Caroline Guitar Company Meteore";
    i.note = "A preamp that breaks up feeds three rough echo stages and a coil in a ring that loses steps, treble and contact on every round until it sings by itself; Havoc collapses, fades or holds it, depending on Size. "
             "Our own design after the published controls and behaviour. The dry sound always passes in the original.";
    i.params = { percent ("attack", "Attack", 50), percent ("size", "Size", 42), percent ("regen", "Regeneration", 62), linear ("level", "Reverb Level", Unit::decibel, -40, 12, 0),
                 choices ("voice", "Voice", { "Dark", "Bright" }, 1), toggle ("havoc", "Havoc"), tailSwitch(), percent ("direct", "Direct Level", 100) };
    addBlock<CrackedSpring> (r, i);
}
} // namespace mr::reverb
