// A record player seen from the needle. The platter has an angle: dirt sits at fixed angles, so its
// crackle comes round again with every turn. The groove is a store that the needle can jump
// back in, by a tempo of its own, with a knock at every landing. Wow and doubling follow behind it.
#include "Parts.h"

namespace mr::texture
{
namespace
{
class DustyGroove : public EchoBlock
{
public:
    enum Param { speed, flutter, ramp, hiss, blend, level, wave, color, crackle, skips, skip, ramped, often, note, skipNote };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (skip) ? delay::kLongestTail : 2.0; }

private:
    static constexpr int kMarks = 40;
    struct Mark { double angle, size, place; bool large; };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& g : groove_) g.prepare ((int) (2.2 * fs));
        for (auto& t : line_) t.prepare ((int) (0.08 * fs));
        dsp::Noise n (0x165667B1u);
        for (auto& m : mark_) { const double u = 0.5 + 0.5 * n.next(); m = { 0.5 + 0.5 * n.next(), (0.15 + 0.85 * u * u) * (n.next() < 0.0 ? -1.0 : 1.0), 0.5 + 0.4 * n.next(), n.next() > 0.65 }; }
        for (size_t s = 0; s < 2; ++s) { tick_[s].set (fs, 3100.0, 1.8); pop_[s].set (fs, 380.0, 1.0); air_[s].set (fs, 1600.0); }
        knock_.set (fs, 95.0, 1.6);
        for (auto* g : { &depth_, &hiss_, &dry_, &wet_, &out_, &dust_, &manual_ }) g->prepare (fs, 20.0);
        for (auto& g : shape_) g.prepare (fs, 20.0);
        rate_.prepare (fs, 50.0); hold_.prepare (fs, 3.0); swap_.prepare (fs); dice_.prepare (fs);
        ease_ = pole (28.0, fs);
    }
    void clear() noexcept override
    {
        for (auto& g : groove_) g.reset();
        for (auto& t : line_) t.reset();
        for (size_t s = 0; s < 2; ++s) { tick_[s].reset(); pop_[s].reset(); air_[s].reset(); tone_[s].reset(); }
        knock_.reset(); dice_.clear(); noise_ = dsp::Noise (0x27D4EB2Fu);
        platter_ = wave_ = 0.0; octave_ = 0.0; late_ = 0.0; stored_ = 0; length_ = place_ = turns_ = 0; looping_ = false; resume_ = 1.0; stop_ = {};
        hold_.snap (0.0); hit_ = 0.0;
    }
    void update (bool now) noexcept override
    {
        const double f = share (flutter);
        rate_.to (std::log2 (noteHz (choice (note), value (speed), bpm(), 0.1, 10.0)), now);
        depth_.to (0.06 * std::pow (f, 1.3), now); manual_.to (atMin (flutter) ? 1.0 : 0.0, now);
        hiss_.to (0.05 * share (hiss) * share (hiss), now); dust_.to (on (crackle) ? 0.24 : 0.0, now);
        dry_.to (std::min (1.0, 2.0 - 2.0 * share (blend)), now); wet_.to (std::min (1.0, 2.0 * share (blend)), now); out_.to (dsp::dbToGain (value (level)), now);
        for (int i = 0; i < 3; ++i) shape_[(size_t) i].to (i == choice (wave) ? 1.0 : 0.0, now);
        swap_.to (choice (color), now); if (now) design();
        // Distance from the middle: how fast; side: where to. The middle does nothing.
        const double far = 0.01 * value (ramp);
        goal_ = on (ramped) && std::abs (far) > 0.02 ? (far > 0.0 ? 2.3 : -3.0) : 0.0;
        pace_ = between (0.5, 14.0, std::abs (far)) / sampleRate();
        const double seconds = choice (skipNote) > 0 ? 0.001 * noteMs (choice (skipNote), bpm(), 60.0, 2000.0) : std::array<double, 3> { 0.9, 0.45, 0.225 }[(size_t) choice (skips)];
        wanted_ = std::max (64, (int) (seconds * sampleRate()));
    }
    void design() noexcept
    {
        for (auto& t : tone_) if (swap_.is() == 0) t.set (sampleRate(), 650.0, 1.1); else t.set (sampleRate(), 1500.0, 1.1);
    }
    // One turn of the groove: the end runs into what stood before the beginning, then the needle lands.
    void needle (double& l, double& r) noexcept
    {
        const double fs = sampleRate();
        const int seam = (int) (0.004 * fs) + 1;
        if (! looping_ && hold_.value() <= 0.0 && (on (skip) || (value (often) > 0.0 && dice_.next (0.9 * share (often) * share (often)))) && stored_ > wanted_ + seam)
        {
            looping_ = true; length_ = wanted_; place_ = 0; turns_ = on (skip) ? 1 : 1 + (int) (3.0 * dice_.unit()); hold_.set (1.0); hit_ = 1.0;
        }
        const double held = hold_.next();
        if (! looping_ && held <= 0.0)
        {
            // Writing goes on without a step after a jump.
            resume_ = std::min (1.0, resume_ + 1.0 / seam);
            groove_[0].push (l * resume_ + stop_[0] * (1.0 - resume_)); groove_[1].push (r * resume_ + stop_[1] * (1.0 - resume_));
            stored_ = std::min (stored_ + 1, 1 << 28);
            return;
        }
        std::array<double, 2> y {};
        const int d = length_ - 1 - place_, left = length_ - place_;
        const double t = left <= seam ? 1.0 - (double) left / (seam + 1) : 0.0;
        for (size_t s = 0; s < 2; ++s) y[s] = groove_[s].tap (d) + (t > 0.0 ? t * (groove_[s].tap (d + length_) - groove_[s].tap (d)) : 0.0);
        if (++place_ >= length_)
        {
            place_ = 0; hit_ = 1.0;
            if (! on (skip) && --turns_ <= 0 && looping_) { looping_ = false; hold_.set (0.0); }
        }
        if (looping_ && ! on (skip) && value (often) <= 0.0) { looping_ = false; hold_.set (0.0); }
        if (! looping_) { resume_ = 0.0; stored_ = 0; stop_ = { groove_[0].tap (0), groove_[1].tap (0) }; }
        l += held * (y[0] - l); r += held * (y[1] - r);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), white = std::sqrt (fs / 48000.0);
        for (int i = 0; i < n; ++i)
        {
            if (swap_.next()) design();
            for (auto* g : { &depth_, &hiss_, &dry_, &wet_, &out_, &dust_, &manual_, &rate_ }) g->next();
            for (auto& g : shape_) g.next();
            octave_ += std::clamp (goal_ - octave_, -pace_, pace_);
            const double hz = std::exp2 (std::clamp (rate_.value() + octave_, -5.0, 4.5));
            double a = l[i], b = r[i];
            needle (a, b);

            // Wow as a lag: round, straight, or the slow climb and quick fall of a bent record.
            wave_ = wrap (wave_ + hz / fs);
            const double p = wave_, saw = p < 0.86 ? 0.5 - 0.5 * std::cos (kPi * p / 0.86) : 0.5 + 0.5 * std::cos (kPi * (p - 0.86) / 0.14);
            const double shape = shape_[0].value() * (0.5 - 0.5 * std::cos (2.0 * kPi * p)) + shape_[1].value() * (p < 0.5 ? 2.0 * p : 2.0 - 2.0 * p) + shape_[2].value() * 0.75 * saw;
            const double moving = 0.0012 + std::min (0.022, depth_.value() / (2.5 * hz)) * shape;
            const double doubling = 0.015 + 0.035 * std::clamp ((rate_.value() + 3.33) / 6.65, 0.0, 1.0); // Speed as a lag, with Flutter at zero
            late_ += ease_ * (moving + manual_.value() * (doubling - moving) - late_);
            line_[0].push (a); line_[1].push (b);
            const double back = 1.0 + fs * late_;
            std::array<double, 2> y { line_[0].read (back), line_[1].read (back + 0.00025 * fs) };

            // The platter turns at 33 a minute, whatever the wow does.
            const double before = platter_;
            platter_ = wrap (platter_ + 0.5556 * std::exp2 (0.35 * octave_) / fs);
            std::array<double, 2> small {}, large {};
            if (dust_.value() > 0.0)
                for (const auto& m : mark_)
                    if (before <= platter_ ? (m.angle > before && m.angle <= platter_) : (m.angle > before || m.angle <= platter_))
                    {
                        const double v = m.size * (0.7 + 0.3 * noise_.next()) * fs;
                        auto& into = m.large ? large : small; const double scale = 2.0 / (kPi * (m.large ? 380.0 : 3100.0));
                        into[0] += v * scale * (1.0 - m.place); into[1] += v * scale * m.place;
                    }
            const double thud = knock_.process (hit_ * fs / (kPi * 95.0)).band; hit_ = 0.0;
            for (size_t s = 0; s < 2; ++s)
            {
                const auto t = tone_[s].process (y[s]);
                y[s] = swap_.is() == 0 ? 1.35 * t.high : (swap_.is() == 2 ? 1.1 * t.low : y[s]);
                y[s] = swap_.gain() * y[s] + dust_.value() * (tick_[s].process (small[s]).band + pop_[s].process (large[s]).band) + hiss_.value() * white * air_[s].high (noise_.next()) + 0.12 * thud;
            }
            l[i] = (float) (out_.value() * (dry_.value() * l[i] + kMake * wet_.value() * y[0]));
            r[i] = (float) (out_.value() * (dry_.value() * r[i] + kMake * wet_.value() * y[1]));
        }
    }

    static constexpr double kMake = 0.95;
    std::array<dsp::DelayLine, 2> groove_, line_;
    std::array<Mark, kMarks> mark_ {};
    std::array<dsp::Svf, 2> tick_, pop_, tone_;
    std::array<dsp::OnePole, 2> air_;
    dsp::Svf knock_;
    std::array<Glide, 3> shape_;
    Glide depth_, hiss_, dry_, wet_, out_, dust_, manual_, hold_, rate_;
    Swap swap_;
    Dice dice_ { 0xA24BAED4u };
    dsp::Noise noise_;
    std::array<double, 2> stop_ {};
    double platter_ = 0, wave_ = 0, octave_ = 0, goal_ = 0, pace_ = 0, late_ = 0, resume_ = 1, hit_ = 0, ease_ = 0;
    int wanted_ = 1000, length_ = 0, place_ = 0, turns_ = 0, stored_ = 0;
    bool looping_ = false;
};
} // namespace

void addDustyGroove (Registry& r)
{
    EffectInfo i;
    i.id = "texture.dusty-groove"; i.name = "Dusty Groove"; i.reference = "SolidGoldFX NU-33";
    i.note = "A turntable with dirt that comes round with every turn, bent-record wow, hiss and a needle that jumps back in time. Our own design after the published controls.";
    i.params = { hertzParam ("speed", "Speed", 0.1, 10.0, 0.9, 0.4, true), percentParam ("flutter", "Flutter", 55.0), percentParam ("ramp", "Ramp", 40.0, -100.0, 100.0), percentParam ("hiss", "Hiss", 35.0),
        percentParam ("blend", "Blend", 85.0), decibelParam ("level", "Level", -24.0, 12.0, 0.0), choiceParam ("wave", "Wave", { "Sine", "Triangle", "Bent Record" }, 2),
        choiceParam ("color", "Color", { "High-Pass", "Off", "Low-Pass" }, 1), switchParam ("crackle", "Crackle", true), choiceParam ("skiptempo", "Skip Tempo", { "Slow", "Medium", "Fast" }, 1),
        switchParam ("skip", "Skip", false), switchParam ("ramped", "Ramp Hold", false), percentParam ("often", "Loose Needle", 35.0), noteParam ("note", "Speed Note"), noteParam ("skipnote", "Skip Note") };
    addBlock<DustyGroove> (r, i);
}
} // namespace mr::texture
