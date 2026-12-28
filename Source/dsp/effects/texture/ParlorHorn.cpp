// A wind-up gramophone, part by part. A spring drives the platter and a brake catches it when it
// runs too fast, so the speed saws up and down. Needle, dirt and hum push one diaphragm that gets
// stiffer the further it moves, and the diaphragm blows into a horn of five widening pieces.
#include "Parts.h"

namespace mr::texture
{
namespace
{
class Horn // travelling waves both ways; each joint turns a part of them back
{
public:
    void prepare (double fs)
    {
        length_ = std::max (2, (int) std::lround (0.00031 * fs));
        for (auto& f : out_) f.assign ((size_t) length_, 0.0f);
        for (auto& b : back_) b.assign ((size_t) length_, 0.0f);
        air_.set (fs, 2100.0);
    }
    void clear() noexcept { for (auto& f : out_) std::fill (f.begin(), f.end(), 0.0f); for (auto& b : back_) std::fill (b.begin(), b.end(), 0.0f); air_.reset(); at_ = 0; }
    double process (double x) noexcept
    {
        constexpr double k = -0.32;
        const auto p = (size_t) at_;
        std::array<double, kPieces> f {}, b {};
        for (size_t i = 0; i < kPieces; ++i) { f[i] = out_[i][p]; b[i] = back_[i][p]; }
        const double turned = -0.68 * air_.low (f[kPieces - 1]);
        out_[0][p] = (float) (x + 0.74 * b[0]);
        for (size_t i = 0; i + 1 < kPieces; ++i)
        {
            out_[i + 1][p] = (float) ((1.0 + k) * f[i] - k * b[i + 1]);
            back_[i][p] = (float) (k * f[i] + (1.0 - k) * b[i + 1]);
        }
        back_[kPieces - 1][p] = (float) turned;
        if (++at_ == length_) at_ = 0;
        return f[kPieces - 1] + turned;
    }

private:
    static constexpr size_t kPieces = 5;
    std::array<std::vector<float>, kPieces> out_, back_;
    dsp::OnePole air_;
    int length_ = 2, at_ = 0;
};

class ParlorHorn : public EchoBlock
{
public:
    enum Param { low, high, warble, noise, dust, wet, dry, bend, amount, level };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return 0.1; }

private:
    static constexpr double kResonance = 880.0;

    void setup() override
    {
        const double fs = sampleRate();
        dt_ = 1.0 / fs;
        record_.prepare ((int) (3.7 * fs)); horn_.prepare (fs); dice_.prepare (fs);
        for (auto* g : { &warble_, &hush_, &dust_, &wet_, &dry_, &out_, &lowCut_, &highCut_ }) g->prepare (fs, 25.0);
        finger_.prepare (fs, 90.0); groan_.lowpass (fs, 160.0, 1.0); scratch_.set (fs, 900.0);
        // How loud is the horn? Play it a stretch of noise with the spectrum of a guitar.
        horn_.clear(); disc_ = move_ = 0.0;
        dsp::Noise n (0x2F0B4C47u); dsp::OnePole a, b, c; a.set (fs, 350.0); b.set (fs, 2200.0); c.set (fs, 90.0);
        double in = 0.0, heard = 0.0;
        for (int i = 0; i < (int) (0.3 * fs); ++i)
        {
            const double x = 1.3 * std::sqrt (fs / 48000.0) * c.high (b.low (a.low (n.next()))), y = horn_.process (diaphragm (x));
            in += x * x; heard += y * y;
        }
        make_ = std::clamp (std::sqrt (in / std::max (heard, 1.0e-12)), 0.05, 40.0);
    }
    void clear() noexcept override
    {
        record_.reset(); horn_.clear(); dice_.clear(); groan_.reset(); scratch_.reset(); for (auto& s : cut_) s.reset();
        noise_ = dsp::Noise (0x94D049BBu); disc_ = move_ = 0.0; lag_ = 0.004 * sampleRate(); old_ = lag_; fade_ = 0.0;
        speed_ = 0.0; brake_ = false; limit_ = 0.6; angle_ = hum_ = 0.0; count_ = 0; down_ = false; finger_.snap (0.0);
    }
    void update (bool now) noexcept override
    {
        warble_.to (0.04 * std::pow (share (warble), 1.3), now); hush_.to (share (noise) * share (noise), now);
        dust_.to (0.9 * share (dust) * share (dust), now); wet_.to (share (wet), now); dry_.to (share (dry), now); out_.to (dsp::dbToGain (value (level)), now);
        lowCut_.to (std::log2 (value (low)), now); highCut_.to (std::log2 (value (high)), now);
        if (now) cuts();
        finger_.to (on (bend) ? value (amount) / 12.0 : 0.0, now);
        if (down_ && ! on (bend)) home();
        down_ = on (bend);
    }
    void cuts() noexcept { cut_[0].set (sampleRate(), std::exp2 (lowCut_.value()), 0.75); cut_[1].set (sampleRate(), std::exp2 (highCut_.value()), 0.75); }
    // The needle goes back to where the record is being cut.
    void home() noexcept { old_ = lag_; fade_ = 1.0; lag_ = 0.004 * sampleRate(); }
    double diaphragm (double force) noexcept
    {
        constexpr double w = 2.0 * kPi * kResonance;
        move_ += dt_ * w * (force - disc_ * (1.0 + 7.0 * disc_ * disc_) - 0.62 * move_);
        disc_ = std::clamp (disc_ + dt_ * w * move_, -1.2, 1.2);
        return move_;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), white = std::sqrt (fs / 48000.0), home0 = 0.004 * fs;
        for (int i = 0; i < n; ++i)
        {
            for (auto* g : { &warble_, &hush_, &dust_, &wet_, &dry_, &out_, &lowCut_, &highCut_, &finger_ }) g->next();
            if ((++count_ & 15) == 0 && (lowCut_.moving() || highCut_.moving())) cuts();
            const double x = 0.5 * ((double) l[i] + r[i]);
            record_.push (x);

            // Spring and brake: up at one rate until the brake bites, down at another until it lets go.
            speed_ += dt_ * (brake_ ? -5.5 : 3.1);
            if (brake_ ? speed_ < -limit_ : speed_ > limit_) { brake_ = ! brake_; limit_ = 0.35 + 0.65 * dice_.unit(); }
            angle_ = wrap (angle_ + 1.3 * dt_);
            const double error = warble_.value() * (0.8 * speed_ + 0.45 * std::sin (2.0 * kPi * angle_)), held = finger_.value();
            lag_ += 1.0 - std::exp2 (-held) * (1.0 + error);
            if (! down_) lag_ += (home0 + 0.35 * fs * warble_.value() - lag_) * 0.9 * dt_;
            lag_ = std::max (lag_, 1.0);
            if (lag_ > 3.5 * fs) home();
            double needle = record_.read (lag_);
            if (fade_ > 0.0) { needle += fade_ * (record_.read (old_) - needle); fade_ = std::max (0.0, fade_ - 60.0 * dt_); }

            const double loud = hush_.value();
            hum_ = wrap (hum_ + 50.0 * dt_);
            double dirt = 0.0;
            if (dust_.value() > 0.0 && dice_.next (26.0 * std::exp2 (-held))) { const double u = dice_.unit(); dirt = dust_.value() * (0.1 + u * u * u) * (dice_.both() < 0.0 ? -9.0 : 9.0) * white * white; }
            const double surface = loud * (0.05 * white * scratch_.high (noise_.next()) + 0.03 * std::sin (2.0 * kPi * hum_) + 0.02 * std::sin (6.0 * kPi * hum_) + 0.5 * white * groan_.process (noise_.next()) * (0.6 + 0.4 * std::sin (2.0 * kPi * angle_)));
            double y = make_ * horn_.process (diaphragm (needle + surface + dirt));
            y = cut_[1].process (cut_[0].process (y).high).low;
            const double w = 1.15 * wet_.value() * y;
            l[i] = (float) (out_.value() * (dry_.value() * l[i] + w)); r[i] = (float) (out_.value() * (dry_.value() * r[i] + w));
        }
    }

    dsp::DelayLine record_;
    Horn horn_;
    dsp::Biquad groan_;
    dsp::OnePole scratch_;
    std::array<dsp::Svf, 2> cut_;
    Glide warble_, hush_, dust_, wet_, dry_, out_, lowCut_, highCut_, finger_;
    Dice dice_ { 0x61C88647u };
    dsp::Noise noise_;
    double dt_ = 0, make_ = 1, disc_ = 0, move_ = 0, lag_ = 1, old_ = 1, fade_ = 0, speed_ = 0, limit_ = 0.6, angle_ = 0, hum_ = 0;
    unsigned count_ = 0;
    bool brake_ = false, down_ = false;
};
} // namespace

void addParlorHorn (Registry& r)
{
    EffectInfo i;
    i.id = "texture.parlor-horn"; i.name = "Parlor Horn"; i.reference = "Glowfly Albert";
    i.note = "A wind-up gramophone: brake-governed motor, dirt and hum on the needle, a stiff diaphragm and a horn. Bend is a finger on the record. Our own design after the published controls.";
    i.params = { hertzParam ("lowcut", "Low Cut", 40.0, 1500.0, 230.0, 0.4), hertzParam ("highcut", "High Cut", 700.0, 12000.0, 4200.0, 0.4), percentParam ("warble", "Warble", 52.0), percentParam ("noise", "Noise", 38.0),
        percentParam ("dust", "Dust", 48.0), percentParam ("wet", "Wet", 100.0), percentParam ("dry", "Dry", 0.0), switchParam ("bend", "Bend", false), { "bendamount", "Bend Amount", Unit::semitones, 1.0f, 24.0f, 7.0f },
        decibelParam ("level", "Level", -24.0, 12.0, 5.0) };
    addBlock<ParlorHorn> (r, i);
}
} // namespace mr::texture
