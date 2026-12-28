// Three companded delay lines, left, centre and right, with a sine of its own rate and a
// fixed pair of sines to choose from.
#include "Bucket.h"
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
class ThreeLineChorus : public ModEffect
{
public:
    enum Param { speed, left, centre, right, mix, lfo, enhance, output, level, notes };
    explicit ThreeLineChorus (const EffectInfo& i) : ModEffect (i, 2) {}

private:
    static constexpr std::array<double, 3> kRest { 7.5, 8.5, 9.5 };   // milliseconds; with 2.5 to either side 5 to 12
    static constexpr double kSlowHz = 0.2, kFastHz = 5.0;             // of the fixed pair
    static constexpr double kSlowMs = 2.2, kFastMs = 0.12;            // to either side at full depth
    static constexpr double kFactor = 0.62;                           // of one line against the direct sound
    static constexpr double kPad = 0.35;                              // rack level into the compander

    void build() override
    {
        over_.enable (factor() > 1);
        before_[0].lowpass (rate(), 9000.0, 0.5412); before_[1].lowpass (rate(), 9000.0, 1.3066);
        squeeze_.prepare (rate(), 1.0e-6);
        for (size_t i = 0; i < 3; ++i)
        {
            Line& d = line_[i];
            d.bucket.prepare ({ 1024, Bucket::ceilingAt (15.0), 0.25e-3 }, rate(), 0xC5u + 131u * (uint32_t) i);
            d.after[0].lowpass (rate(), 9000.0, 0.5412); d.after[1].lowpass (rate(), 9000.0, 1.3066);
            d.stretch.prepare (rate(), 1.0e-6);
            d.treble.set (rate(), 3000.0);
            d.lifted.seconds (fs(), 0.005); d.size.seconds (fs(), 0.03);
        }
        for (Phase* p : { &manual_, &slow_, &fast_ }) p->prepare (fs());
        for (Lag* g : { &byHand_, &preset_ }) g->seconds (fs(), 0.05);
        apart_.seconds (fs(), 0.004);
        slow_.setHz (kSlowHz); fast_.setHz (kFastHz);
    }
    void clear() noexcept override
    {
        over_.reset(); squeeze_.reset();
        for (auto& f : before_) f.reset();
        for (auto& d : line_) { d.bucket.reset(); for (auto& f : d.after) f.reset(); d.stretch.reset(); d.treble.reset(); d.lifted.snap (d.lift); d.size.snap (d.depth); }
        for (Phase* p : { &manual_, &slow_, &fast_ }) p->reset();
        byHand_.snap (wantHand_); preset_.snap (wantPreset_); apart_.snap (picked (output));
    }
    void dials() noexcept override
    {
        const double hz = sweepHz (notes, value (speed), 0.03, 20.0);
        manual_.setHz (hz);
        half_ = 2.5 / 7.0 * chorusWidthMs (hz, 1.0);
        for (int i = 0; i < 3; ++i) line_[(size_t) i].depth = value (left + i) / 100.0;
        const int e = picked (enhance);
        line_[0].lift = line_[2].lift = e == 1 || e == 3 ? 1.0 : 0.0; line_[1].lift = e >= 2 ? 1.0 : 0.0;
        // Together each of the two oscillators keeps 0.7 of its size.
        static constexpr double hand[4] { 1.0, 0.0, 0.7, 0.0 }, fixed[4] { 0.0, 1.0, 0.7, 0.0 };
        wantHand_ = hand[(size_t) picked (lfo)]; wantPreset_ = fixed[(size_t) picked (lfo)];
        const Blend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet * kFactor / kPad); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (manual_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        const double hand = half_ * byHand_.next (wantHand_), preset = preset_.next (wantPreset_);
        double clock[3], lift[3];
        for (size_t i = 0; i < 3; ++i)
        {
            Line& d = line_[i];
            const double third = (double) i / 3.0;
            const double ms = hand * sine (manual_.at (third)) + preset * (kSlowMs * sine (slow_.at (third)) + kFastMs * sine (fast_.at (third)));
            clock[i] = 512.0e3 / (kRest[i] + d.size.next (d.depth) * ms);
            lift[i] = d.lifted.next (d.lift);
        }
        for (Phase* p : { &manual_, &slow_, &fast_ }) p->advance();
        const double dry = dry_.next(), wet = wet_.next(), out = level_.next();
        // Stereo: left hears the left and the centre line, right the centre and the right one.
        // Mono: both hear all three.
        const double apart = apart_.next (picked (output)), across = 1.0 - apart, size = wet * (0.8 + 0.2 * apart);
        over_.process (l, r, [&] (double& a, double& b) noexcept
        {
            const double into = squeeze_.process (before_[1].process (before_[0].process (0.5 * kPad * (a + b))), 7.0);
            double w[3];
            for (size_t i = 0; i < 3; ++i)
            {
                Line& d = line_[i];
                const double y = d.stretch.process (d.after[1].process (d.after[0].process (d.bucket.process (into, clock[i]))));
                w[i] = size * (y + lift[i] * d.treble.high (y));
            }
            a = dry * a + w[0] + w[1] + across * w[2];
            b = dry * b + w[2] + w[1] + across * w[0];
        });
        l *= out; r *= out;
    }

    struct Line
    {
        Bucket bucket;
        std::array<dsp::Biquad, 2> after;
        Expander stretch;
        dsp::OnePole treble;
        Lag lifted, size;
        double depth = 0.5, lift = 0.0;
    };
    StereoOversampler over_;
    std::array<Line, 3> line_;
    std::array<dsp::Biquad, 2> before_;
    Compressor squeeze_;
    Phase manual_, slow_, fast_;
    Lag byHand_, preset_, apart_;
    Ramp dry_, wet_, level_;
    double half_ = 1.0, wantHand_ = 1.0, wantPreset_ = 0.0;
};
} // namespace

void addThreeLineChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.three-line-chorus";
    i.name = "Three Line Chorus";
    i.reference = "Dytronics CS-5 Tri-Stereo Chorus";
    i.method = Method::behavioural;
    i.note = "Follows the published controls, rate range and routing. No schematic is public: delays of 5 to 12 ms, 120 degrees between the lines, the fixed pair at 0.2 and 5 Hz, the filters at 9 kHz and one compressor for three expanders are choices. "
             "The lines are fed with the sum of both sides; the direct sound stays stereo. Level and Note are additions, Note sets the manual oscillator.";
    i.params = {
        hertz ("rate", "Rate", 0.03f, 7.45f, 0.5f, 0.246f, true),
        percent ("left", "Depth Left", 65.0f),
        percent ("centre", "Depth Centre", 35.0f),
        percent ("right", "Depth Right", 65.0f),
        percent ("mix", "Mix", 50.0f),
        choice ("lfo", "LFO", { "Manual", "Preset", "Both", "Off" }, 0),
        choice ("enhance", "Enhance", { "Off", "Sides", "Centre", "All" }, 0),
        choice ("output", "Output", { "Mono", "Stereo" }, 1),
        decibels ("level", "Level", -12.0f, 12.0f, -1.0f),
        note(),
    };
    addBlock<ThreeLineChorus> (r, i);
}
} // namespace mr::modulation
