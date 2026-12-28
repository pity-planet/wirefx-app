// The ordinary microphone channel in one block: low cut, gate, de-esser, leveller,
// three bands and some warmth, with one dial each.
//
// The curves are those of the single blocks. All of them share one set of
// detectors, and the gains are worked out every eighth sample; in between they run
// in straight lines.
#include "ToneBands.h"

namespace mr::vocal
{
namespace
{
struct Places { double highs, body, presence, air; };           // Hz
constexpr Places kPlaces[3] { { 5500.0, 160.0, 3500.0, 16000.0 },  // voice
                              { 4500.0, 180.0, 2500.0, 9000.0 },   // guitar
                              { 2500.0, 80.0, 1200.0, 5000.0 } };  // bass

// Mostly second harmonic. Beyond -1 and 1 the curve goes on as a straight line.
inline double warm (double v, double h) noexcept
{
    if (v > 1.0)  return 1.0 - h * (2.0 / 3.0) + (1.0 - h) * (v - 1.0);
    if (v < -1.0) return -1.0 - h * (4.0 / 3.0) + (1.0 + 3.0 * h) * (v + 1.0);
    return v * (1.0 + h * v * (v * (1.0 / 3.0) - 1.0));
}

class VoiceStrip : public ParamBlock
{
public:
    enum Param { lowCut, gateAmount, deEss, levelling, body, air, presence, warmth, output, source };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const double control = fs / kStep;
        cut_.prepare (fs);
        for (auto& b : bands_) b.prepare (fs);
        pitch_.prepare (control, 15.0); levelling_.prepare (control, 12.0); makeup_.prepare (control, 40.0);
        warmth_.prepare (fs, 12.0); output_.prepare (fs, 12.0); warmed_.prepare (fs, 10.0);
        for (auto& s : side_) { s.over.setFactor (2); s.rest.set (fs, 5.0); }

        whole_ = onePole (3.0, fs); part_ = onePole (2.0, fs); drop_ = std::exp (-1000.0 / (peaks::fall * fs));
        window_ = onePole (phrase::window, control);
        open_ = onePole (1.0, control); close_ = onePole (120.0, control); wait_ = (int) std::lround (0.040 * control);
        rise_ = onePole (sibilance::rise, control); fall_ = onePole (25.0, control);
        attack1_ = onePole (peaks::attack, control); release1_ = onePole (peaks::release, control);
        attack2_ = onePole (phrase::attack, control); quick_ = onePole (phrase::quick, control); slow_ = onePole (phrase::slow, control);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        cut_.reset(); for (auto& b : bands_) b.reset();
        for (Ease* e : { &pitch_, &levelling_, &makeup_, &warmth_, &output_ }) e->snap();
        warmed_.snap(); twin_.reset(); tune();
        for (auto& s : side_) { s.high.reset(); s.shelf = {}; s.over.reset(); s.rest.reset(); }
        power_ = highs_ = peak_ = phrasePower_ = 0.0;
        gate_ = tame_ = first_ = second_[0] = second_[1] = 0.0; held_ = 0; clock_ = 0;
        a_.snap (1.0); g_.snap (corner_); gain_.snap (gainOf (makeup_.value()));
        for (auto& s : shown_) s.show (0.0);
    }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { side_[1] = side_[0]; cut_.part(); for (auto& band : bands_) band.part(); });
        float* const io[2] { b.left, b.right };
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (clock_ == 0) for (auto& band : bands_) band.control();
            cut_.tick(); warmed_.tick(); for (auto& band : bands_) band.tick();
            double x[2], p = 0.0, h = 0.0, top = 0.0;
            for (int s = 0; s < sides; ++s)
            {
                x[s] = cut_.process (s, io[s][i]);
                const double v = side_[(size_t) s].high.process (x[s]);
                p += x[s] * x[s]; h += v * v; top = std::max (top, std::abs (x[s]));
            }
            if (sides == 2) { p *= 0.5; h *= 0.5; }
            power_ += whole_ * (p - power_);
            highs_ += part_ * (h - highs_);
            peak_ = std::max (top, peak_ * drop_);
            if (clock_ % kStep == 0) steer();
            clock_ = (clock_ + 1) % kControlStep;

            const double a = a_.next(), g = g_.next(), gain = gain_.next(), bend = warmth_.next(), out = output_.next();
            const bool warmNow = warmed_[1] > 0.0;
            for (int s = 0; s < sides; ++s)
            {
                Side& side = side_[(size_t) s];
                double y = gain * side.shelf.process (x[s], a, g);
                for (auto& band : bands_) y = band.process (s, y);
                if (warmNow)
                {
                    const double w = side.rest.high (side.over.process (y, [bend] (double v) noexcept { return warm (v, bend); }));
                    y += warmed_[1] * (w - y);
                }
                io[s][i] = (float) (out * y);
            }
            if (sides == 1) io[1][i] = io[0][i];
        }
        shown_[0].show (gate_); shown_[1].show (tame_); shown_[2].show (first_ + 0.5 * (second_[0] + second_[1]));
    }

    double tailSeconds() const noexcept override             { return 0.2; }
    int numReadouts() const noexcept override                 { return 3; }
    const char* readoutName (int i) const noexcept override   { return i == 0 ? "Gate, dB" : (i == 1 ? "De-ess, dB" : "Level, dB"); }
    float readout (int i) const noexcept override             { return shown_[(size_t) std::clamp (i, 0, 2)].read(); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case lowCut:    cut_.set (value (lowCut), ! atMin (lowCut)); break;
            case levelling: levelling_.set (value (levelling)); makeup_.set (levellerMakeup (value (levelling), 0.8 * value (levelling))); break;
            case body:      bands_[0].setGain (value (body)); break;
            case presence:  bands_[1].setGain (value (presence)); break;
            case air:       bands_[2].setGain (value (air)); break;
            case warmth:
                if (warmed_.set (atMin (warmth) ? 0 : 1) && ! atMin (warmth)) for (auto& s : side_) { s.over.reset(); s.rest.reset(); }
                if (! atMin (warmth)) warmth_.set (0.0015 * value (warmth));   // on the way out the curve stays
                break;
            case output:    output_.set (dsp::dbToGain (value (output))); break;
            case source:
            {
                const Places& p = kPlaces[std::clamp (choice (source), 0, 2)];
                pitch_.set (std::log (p.highs));
                bands_[0].setPitch (p.body); bands_[1].setPitch (p.presence); bands_[2].setPitch (p.air);
                break;
            }
            default:        break;                            // Gate and De-ess are read in steer()
        }
    }

private:
    static constexpr int kStep = 8;

    static void follow (double& now, double wanted, double attack, double release) noexcept
    {
        now += (wanted > now ? attack : release) * (wanted - now);
        if (wanted == 0.0 && now < 1.0e-6) now = 0.0;
    }
    void tune() noexcept
    {
        const double hz = std::exp (pitch_.value());
        for (auto& s : side_) s.high.highpass (fs_, hz, kButterworth);
        corner_ = std::tan (kPi * sibilance::cornerRatio * hz / fs_);
    }

    // All gains, from the levels at the input of the gate. What an earlier stage takes
    // away is subtracted from the level that a later one is shown.
    void steer() noexcept
    {
        if (pitch_.moving()) { pitch_.next(); tune(); }
        const double knob = levelling_.next(), peakKnob = 0.8 * knob;
        const double level = levelOf (power_), share = 10.0 * std::log10 ((highs_ + 1.0e-12) / (power_ + 1.0e-12));

        const double wanted = atMin (gateAmount) ? 0.0 : std::min (15.0, expand (0.5 * value (gateAmount) - 80.0 - level, 2.0, gate::knee));
        if (wanted <= gate_) { follow (gate_, wanted, open_, open_); held_ = wait_; }
        else if (held_ > 0) --held_;
        else follow (gate_, wanted, close_, close_);

        follow (tame_, power_ > sibilance::quiet ? std::clamp (share + 12.0, 0.0, 0.16 * value (deEss)) : 0.0, rise_, fall_);
        const double part = std::min (1.0, highs_ / (power_ + 1.0e-12));
        const double before = gate_ - (tame_ > 0.0 ? 10.0 * std::log10 (1.0 - part * (1.0 - gainOf (-2.0 * tame_))) : 0.0);

        phrasePower_ += window_ * (power_ - phrasePower_);
        if (knob > 0.0 || first_ > 0.0 || second_[1] > 0.0)
        {
            const double top = 20.0 * std::log10 (peak_ + 1.0e-9) - before;
            follow (first_, strength (peakKnob) * squeeze (top - peaks::threshold (peakKnob), peaks::ratio, peaks::knee), attack1_, release1_);
            const double rest = strength (knob) * squeeze (levelOf (phrasePower_) - before - first_ - phrase::threshold (knob), phrase::ratio, phrase::knee);
            follow (second_[0], rest, attack2_, quick_);
            follow (second_[1], rest, attack2_, slow_);
        }

        const double a = tame_ > 0.0 ? gainOf (-0.5 * tame_) : 1.0;
        a_.to (a, kStep); g_.to (corner_ * std::sqrt (a), kStep);
        gain_.to (gainOf (makeup_.next() - gate_ - first_ - 0.5 * (second_[0] + second_[1])), kStep);
    }

    struct Side { dsp::Biquad high; SoftShelf shelf; dsp::Oversampler over; dsp::OnePole rest; };
    double fs_ = 48000.0;
    LowCut<1> cut_;
    std::array<ToneBand, 3> bands_ { bodyBand(), presenceBand(), airBand() };
    std::array<Side, 2> side_;
    Twin twin_;
    Ease pitch_, levelling_, makeup_, warmth_, output_;       // logarithm of the frequency, percent, dB, bend, factor
    Fade<2> warmed_;
    double corner_ = 0.3;
    double whole_ = 1.0, part_ = 1.0, drop_ = 1.0, window_ = 1.0;
    double open_ = 1.0, close_ = 1.0, rise_ = 1.0, fall_ = 1.0, attack1_ = 1.0, release1_ = 1.0, attack2_ = 1.0, quick_ = 1.0, slow_ = 1.0;
    double power_ = 0.0, highs_ = 0.0, peak_ = 0.0, phrasePower_ = 0.0; // mean squares and an amplitude
    double gate_ = 0.0, tame_ = 0.0, first_ = 0.0, second_[2] {};       // reductions in dB
    int wait_ = 0, held_ = 0, clock_ = 0;
    Ramp a_, g_, gain_;                                       // shelf, shelf, factor of gate and leveller
    std::array<Readout, 3> shown_;
};
} // namespace

void addVoiceStrip (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.strip";
    i.name = "Voice Strip";
    i.method = Method::utility;
    i.note = "The curves of Breath Keeper, Sibilance Tamer and Steady Voice with one dial each; the breath rule, Listen and the finer controls are only in the single blocks. "
             "Source places the bands. For a bass set Low Cut to 20 to 30 Hz.";
    i.params = {
        dial ("lowCut", "Low Cut", Unit::hertz, 20.0f, 300.0f, 70.0f, 0.5f),
        dial ("gate", "Gate", Unit::percent, 0.0f, 100.0f, 30.0f),
        dial ("deEss", "De-ess", Unit::percent, 0.0f, 100.0f, 50.0f),
        dial ("level", "Level", Unit::percent, 0.0f, 100.0f, 40.0f),
        dial ("body", "Body", Unit::decibel, -12.0f, 12.0f, 0.0f),
        dial ("air", "Air", Unit::decibel, -12.0f, 12.0f, 2.0f),
        dial ("presence", "Presence", Unit::decibel, -12.0f, 12.0f, 1.0f),
        dial ("warmth", "Warmth", Unit::percent, 0.0f, 100.0f, 20.0f),
        dial ("output", "Output", Unit::decibel, -24.0f, 12.0f, 0.0f),
        choiceParam ("source", "Source", { "Voice", "Guitar", "Bass" }, 0),
    };
    addBlock<VoiceStrip> (r, i);
}
} // namespace mr::vocal
