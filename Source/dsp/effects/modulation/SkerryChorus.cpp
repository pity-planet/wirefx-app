// Chorus, vibrato and flanger with one preamp and one long, clean delay line. One knob means
// the wet share in the first and the feedback in the last.
#include "Bucket.h"
#include "SweptPedal.h"
#include "Voices.h"

namespace mr::modulation
{
namespace
{
struct SkerryControl { double clock, dry, wet, feedback, drive; };

struct SkerryVoice
{
    static constexpr double kSwing = 7.5;                     // mains supply with room to spare

    void prepare (double rate, int side)
    {
        *this = SkerryVoice();
        input.set (rate, 8.0); block.set (rate, 40.0);
        for (size_t i = 0; i < 2; ++i) { const double q = i == 0 ? 0.541 : 1.307; before[i].lowpass (rate, 9500.0, q); after[i].lowpass (rate, 9500.0, q); }
        line.prepare ({ 1024, Bucket::ceilingAt (15.0), 0.2e-3 }, rate, 0x5CF1u + (uint32_t) side);
    }
    void reset() noexcept { input.reset(); block.reset(); for (auto& f : before) f.reset(); for (auto& f : after) f.reset(); line.reset(); }
    // The preamp leans: its upper half gives in a little earlier than the lower one.
    static double preamp (double v) noexcept { return rail (v, 0.62 * kSwing, 0.80 * kSwing); }
    double run (double x, const SkerryControl& c) noexcept
    {
        const double p = preamp (c.drive * input.high (x));
        const double out = after[1].process (after[0].process (line.read (c.clock)));
        // The feedback has no bass, and the summing stage in front of the line bends before it can run away.
        const double into = p + c.feedback * block.high (out);
        line.write (before[1].process (before[0].process (5.0 * soft (into / 5.0))));
        return rail (c.dry * p + c.wet * out, kSwing);
    }
    dsp::OnePole input, block;
    std::array<dsp::Biquad, 2> before, after;
    Bucket line;
};

class SkerryChorus : public SweptPedal<SkerryVoice, SkerryControl>
{
public:
    enum Param { speed_, width, intensity, gain, mode, output, mix, level, spread, notes };
    explicit SkerryChorus (const EffectInfo& i) : SweptPedal (i, { mix, level, spread, notes }) {}
    double tailSeconds() const noexcept override { return 1.0; }

private:
    enum Mode { chorus, vibrato, flanger };
    void build() override
    {
        SweptPedal::build();
        for (auto& l : lag_) l.prepare (fs(), 30.0);
        for (auto* l : { &low_, &high_, &dryShare_, &wetShare_, &back_, &drive_, &second_ }) l->seconds (fs(), 0.030);
    }
    void panel() noexcept override
    {
        const double hz = 0.1 * std::pow (100.0, value (speed_) / 10.0), w = value (width) / 10.0, k = value (intensity) / 10.0;
        speed (hz, 0.05, 20.0);
        const int m = picked (mode);
        // Milliseconds as logarithms: the sweep is even in octaves. Fast ones get narrower,
        // so that WIDTH stays a musical amount of detuning in the first two modes.
        const double narrow = m == flanger ? 1.0 : 1.0 / (1.0 + hertz() / 1.5), middle = std::log (m == flanger ? 2.2e-3 : 7.0e-3), half = m == flanger ? 1.75 * w : 0.75 * w * narrow;
        lowTo_ = middle - half; highTo_ = middle + half;
        dryTo_ = m == vibrato ? 0.0 : 1.0;
        wetTo_ = m == chorus ? k : 1.0;
        backTo_ = m == flanger ? 0.93 * k : 0.0;
        driveTo_ = dsp::dbToGain (-6.0 + 2.4 * value (gain));
        sideTo_ = picked (output) == 1 ? -1.0 : 1.0;
    }
    bool mayLink() const noexcept override { return SweptPedal::mayLink() && target (output) == 0.0f && second_.value() > 0.9999; }
    void clear() noexcept override
    {
        low_.snap (lowTo_); high_.snap (highTo_); dryShare_.snap (dryTo_); wetShare_.snap (wetTo_); back_.snap (backTo_); drive_.snap (driveTo_); second_.snap (sideTo_);
        SweptPedal::clear();
    }
    double steer (double p) const noexcept { return 0.5 * (low_.value() + high_.value()) + 0.5 * (high_.value() - low_.value()) * triangle (p); }
    void start (size_t s, double p) noexcept override { lag_[s].snap (steer (p)); clock_[s] = 512.0 * std::exp (-lag_[s].value()); }
    void move (size_t s, double p) noexcept override
    {
        if (s == 0) { low_.next (lowTo_); high_.next (highTo_); dryShare_.next (dryTo_); wetShare_.next (wetTo_); back_.next (backTo_); drive_.next (driveTo_); second_.next (sideTo_); }
        clock_[s] = 512.0 * std::exp (-lag_[s].next (steer (p)));
    }
    SkerryControl control (int s) noexcept override
    {
        // The gain knob keeps its loudness in part: half of what it adds goes away behind it.
        const double after = 1.0 / std::sqrt (drive_.value());
        return { clock_[(size_t) s], dryNow_ * dryShare_.value() * after, wetNow_ * wetShare_.value() * after * (s == 0 ? 1.0 : second_.value()), back_.value(), drive_.value() };
    }

    std::array<Lag, 2> lag_;
    Lag low_, high_, dryShare_, wetShare_, back_, drive_, second_;
    std::array<double, 2> clock_ { 1.0e5, 1.0e5 };
    double lowTo_ = -5.0, highTo_ = -5.0, dryTo_ = 1.0, wetTo_ = 1.0, backTo_ = 0.0, driveTo_ = 1.0, sideTo_ = 1.0;
};
} // namespace

void addSkerryChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.skerry-chorus";
    i.name = "Skerry Chorus";
    i.reference = "TC Electronic SCF Stereo Chorus Flanger";
    i.method = Method::behavioural;
    i.note = "Nothing on its circuit was found. Published are three modes, up to 15 ms of delay, 0.1 to 10 Hz, a preamp in front, and that Intensity is the wet share in chorus and the feedback in flanger. "
             "The rest is ours: a sweep even in octaves around 7 ms, or 2.2 ms for the flanger, that gets narrower when it is fast, the filters at 9.5 kHz and a preamp that leans when it is pushed. Intensity does nothing in Pitch Modulation. "
             "Stereo turns the wet signal over on the right, which leaves only the dry sound when both sides are summed, so Output starts at Mono. Output, Mix, Level, Spread and Note are additions.";
    i.params = {
        speedKnob ("speed", "Speed", 4.0f),
        knob ("width", "Width", 5.0f),
        knob ("intensity", "Intensity", 8.0f),
        knob ("gain", "Input Gain", 2.5f),
        choice ("mode", "Mode", { "Chorus", "Pitch Modulation", "Flanger" }, 0),
        choice ("output", "Output", { "Mono", "Stereo" }, 0),
    };
    addExtras (i.params, -2.0f);
    addBlock<SkerryChorus> (r, i);
}
} // namespace mr::modulation
