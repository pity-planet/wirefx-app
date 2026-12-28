// Takes away what a mouth close to a microphone adds below the voice: the thump of
// a P or B, steps and rumble, and the rise of the lows of a directional microphone.
#include "VocalDsp.h"

namespace mr::vocal
{
namespace
{
class PopGuard : public ParamBlock
{
public:
    enum Param { lowCut, pop, distance, popCut, recovery, slope };
    using ParamBlock::ParamBlock;

    void prepare (double fs, int) override
    {
        fs_ = fs;
        const double control = fs / kStep;
        base_.prepare (control, 15.0); top_.prepare (control, 15.0); closeness_.prepare (control, 20.0);
        order_.prepare (fs, 20.0);
        low_.lowpass (fs, 60.0, kButterworth);
        mid_[0].highpass (fs, 250.0, kButterworth); mid_[1].lowpass (fs, 2000.0, kButterworth);
        thump_.prepare (fs); thump_.set (0.3, 30.0);
        body_.prepare (fs);  body_.set (3.0, 30.0);
        up_ = onePole (1.5, fs);
        hold_ = (int) std::lround (0.030 * fs); longest_ = (int) std::lround (0.150 * fs); pause_ = (int) std::lround (0.300 * fs);
        updateAll(); reset();
    }

    void reset() noexcept override
    {
        base_.snap(); top_.snap(); closeness_.snap(); order_.snap(); twin_.reset();
        low_.reset(); for (auto& m : mid_) m.reset();
        thump_.reset(); body_.reset();
        place_ = 0.0; held_ = found_ = locked_ = clock_ = 0;
        for (auto& s : side_) s = {};
        g_.snap (corner()); tune();
        placeMouth (true);
        show();
    }

    void process (Block& b) noexcept override
    {
        const int sides = twin_.sides (b, [this] { side_[1] = side_[0]; });
        float* const io[2] { b.left, b.right };
        for (int i = 0; i < b.numSamples; ++i)
        {
            // The lows of the microphone go first: a deep note close to it is no thump.
            pole_.next(); lift_.next();
            double x[2] {};
            for (int s = 0; s < sides; ++s)
            {
                Side& side = side_[(size_t) s];
                const double v = (io[s][i] - side.lows) * pole_.value(), low = v + side.lows;
                side.lows = low + v;
                x[s] = io[s][i] - lift_.value() * low;
            }
            detect (sides == 1 ? x[0] : 0.5 * (x[0] + x[1]));
            if (clock_ == 0)
            {
                base_.next(); top_.next();
                g_.to (corner(), kStep);
                if (closeness_.moving()) { closeness_.next(); placeMouth (false); }
            }
            clock_ = (clock_ + 1) % kStep;
            if (g_.moving()) { g_.next(); tune(); }
            order_.tick();

            const double g = g_.value(), gentle = order_[0], steep = order_[1];
            for (int s = 0; s < sides; ++s)
            {
                Side& side = side_[(size_t) s];
                double y = 0.0;
                if (steep > 0.0)  y += steep * side.cut[1].high (side.cut[0].high (x[s], g, kDamp[0], d_[0]), g, kDamp[1], d_[1]);
                if (gentle > 0.0) y += gentle * side.cut[2].high (x[s], g, kDamp[2], d_[2]);
                io[s][i] = (float) y;
            }
            if (sides == 1) io[1][i] = io[0][i];
        }
        show();
    }

    double tailSeconds() const noexcept override              { return 0.1; }
    int numReadouts() const noexcept override                 { return 2; }
    const char* readoutName (int i) const noexcept override   { return i == 0 ? "Cutoff, Hz" : "Pop active"; }
    float readout (int i) const noexcept override             { return i == 0 ? cutoff_.read() : active_.read(); }

protected:
    void update (int index) noexcept override
    {
        switch (index)
        {
            case lowCut:   base_.set (std::log (value (lowCut))); break;
            case pop:      on_ = ! atMin (pop); ratio_ = dsp::dbToGain (24.0 - 0.15 * value (pop)); break;
            case distance: closeness_.set (value (distance)); break;
            case popCut:   top_.set (std::log (value (popCut))); break;
            case recovery: down_ = onePole (value (recovery), fs_); break;
            default:
                if (order_.set (choice (slope)))
                    for (auto& s : side_) { if (choice (slope) == 1) s.cut[0] = s.cut[1] = {}; else s.cut[2] = {}; }
        }
    }

private:
    static constexpr int kStep = 8;
    static constexpr double kFar = 30.0;                    // cm, where the lows are taken as even
    static constexpr double kDamp[3] { 1.0 / kButterworth4[0], 1.0 / kButterworth4[1], 1.0 / kButterworth };

    // A thump has far more below 60 Hz than between 250 Hz and 2 kHz, and it is short.
    // What stays on for longer is a low note: the detector lets go of it and waits
    // until 300 ms have passed without one.
    void detect (double x) noexcept
    {
        const double lows = thump_.process (std::abs (low_.process (x)));
        const double mids = body_.process (std::abs (mid_[1].process (mid_[0].process (x))));
        const bool like = on_ && lows > 0.01 && lows > mids * ratio_;
        if (locked_ > 0) locked_ = like ? pause_ : locked_ - 1;
        else if (like) { if (held_ <= 0) found_ = 0; held_ = hold_; }
        if (held_ > 0) { --held_; if (++found_ > longest_) { held_ = 0; locked_ = pause_; } }

        if (held_ > 0) place_ += up_ * (1.0 - place_);
        else if (place_ > 0.0) { place_ -= down_ * place_; if (place_ < 1.0e-4) place_ = 0.0; }
    }

    double hertz() const noexcept  { return std::exp (base_.value() + place_ * std::max (0.0, top_.value() - base_.value())); }
    double corner() const noexcept { return std::tan (kPi * hertz() / fs_); }
    void tune() noexcept { const double g = g_.value(); for (size_t i = 0; i < 3; ++i) d_[i] = 1.0 / (1.0 + g * (g + kDamp[i])); }

    // An ideal cardioid at r lifts the lows as (s + w) / s with w = c / (2 r). This is
    // the way back from r to 30 cm: (s + w (30 cm)) / (s + w (r)), written as the
    // input minus a part of its lows. At 30 cm that part is 0.
    void placeMouth (bool now) noexcept
    {
        const double hz = 343.0 / (0.02 * closeness_.value()) / (2.0 * kPi), g = std::tan (kPi * hz / fs_);
        const double pole = g / (1.0 + g), lift = 1.0 - closeness_.value() / kFar;
        if (now) { pole_.snap (pole); lift_.snap (lift); } else { pole_.to (pole, kStep); lift_.to (lift, kStep); }
    }

    void show() noexcept { cutoff_.show (hertz()); active_.show (place_); }

    struct Side { std::array<CutSection, 3> cut; double lows = 0.0; };
    double fs_ = 48000.0;
    Ease base_, top_, closeness_;                // logarithms of the two cutoffs, cm
    Ramp g_, pole_, lift_;
    std::array<double, 3> d_ {};
    Fade<2> order_;                         // 12 or 24 dB per octave
    std::array<Side, 2> side_;
    Twin twin_;
    int clock_ = 0;

    dsp::Biquad low_;
    std::array<dsp::Biquad, 2> mid_;
    dsp::Envelope thump_, body_;
    bool on_ = true;
    double ratio_ = 4.0, up_ = 1.0, down_ = 1.0, place_ = 0.0; // place: 0 Low Cut, 1 Pop Cut
    int hold_ = 0, longest_ = 0, pause_ = 0, held_ = 0, found_ = 0, locked_ = 0;
    Readout cutoff_, active_;
};
} // namespace

void addPopGuard (Registry& r)
{
    EffectInfo i;
    i.id = "vocal.pop-guard";
    i.name = "Pop Guard";
    i.method = Method::utility;
    i.note = "Nothing is delayed, so the first 3 to 5 ms of a plosive pass. Distance undoes the bass rise of an ideal cardioid; real microphones differ by a few dB. "
             "Closer than 10 cm a deep voice needs it, or the start of a low note counts as a plosive. "
             "For a bass set Low Cut to 20 to 30 Hz and Pop to 20 % or less.";
    i.params = {
        dial ("lowCut", "Low Cut", Unit::hertz, 20.0f, 250.0f, 70.0f, 0.5f),
        dial ("pop", "Pop", Unit::percent, 0.0f, 100.0f, 80.0f),
        dial ("distance", "Distance (cm)", Unit::none, 2.0f, 30.0f, 30.0f),
        dial ("popCut", "Pop Cut", Unit::hertz, 120.0f, 400.0f, 250.0f, 0.7f),
        dial ("recovery", "Recovery", Unit::milliseconds, 30.0f, 300.0f, 60.0f, 0.6f),
        choiceParam ("slope", "Slope", { "12 dB/oct", "24 dB/oct" }, 1),
    };
    addBlock<PopGuard> (r, i);
}
} // namespace mr::vocal
