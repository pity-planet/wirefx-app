// Delay and reverb in one: the repeats go through a hall behind the loop, so the
// fourth repeat is as clear as the first.
#include "Space.h"
#include "Stage.h"

namespace mr::delay
{
namespace
{
class EchoRoom : public EchoBlock
{
public:
    enum Param { time, feedback, effect, note, room, decay, highcut, level, direct };
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override
    {
        return std::min (kLongestTail, loopTail (0.001 * timeMs (time, note), share (feedback)) + (value (room) > 0.0 ? value (decay) : 0.0));
    }

private:
    void setup() override
    {
        const double fs = sampleRate();
        line_.prepare (0.8 * fs); tap_.prepare (fs); tank_.prepare (fs, 0.9);
        for (size_t k = 0; k < 2; ++k) { diffuse_[k].prepare (std::round ((k == 0 ? 0.0031 : 0.0079) * fs), 0.6); high_[k].prepare (fs); }
        for (auto* g : { &fb_, &wet_, &send_, &gain_, &dry_ }) g->prepare (fs, 10.0);
        decay_.prepare (fs / kFilterStep, 30.0);
    }
    void clear() noexcept override
    {
        line_.clear(); tank_.clear();
        for (auto& d : diffuse_) d.clear();
        for (auto& h : high_) h.clear();
        phase_ = 0.0; count_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        tap_.to (std::max (0.001 * timeMs (time, note) * fs - 1.0, (double) Line::kNearest), now);
        for (auto& h : high_) h.set (value (highcut), ! atMax (highcut), now);
        decay_.to (std::log (value (decay)), now);
        tank_.set (std::exp (decay_.value()), 5500.0);
        fb_.to (share (feedback), now);
        wet_.to (loudTop (share (effect), 0.7, 4.0), now);
        // The energy in a hall grows with its decay; the control keeps the loudness.
        send_.to (0.55 * share (room) * std::sqrt (2.0 / value (decay)), now);
        gain_.to (dsp::dbToGain (value (level)), now); dry_.to (share (direct), now);
        turn_ = 0.37 / fs; sway_ = 0.0006 * fs;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            if (decay_.moving() && --count_ <= 0) { count_ = kFilterStep; tank_.set (std::exp (decay_.next()), 5500.0); }
            const double middle = 0.5 * ((double) l[i] + r[i]), w = tap_.read (line_);
            line_.write (middle + loopLimit (fb_.next() * w));
            double a = 0.0, b = 0.0;
            // Dry sound at -6 dB. The all-passes on the way in move a little, so that a steady
            // note never settles on the same tones of the hall.
            phase_ += turn_; if (phase_ >= 1.0) phase_ -= 1.0;
            const double sway = sway_ * std::sin (2.0 * kPi * phase_);
            tank_.process (send_.next() * diffuse_[1].process (diffuse_[0].process (0.5 * middle + w, sway), -sway), a, b);
            const double wet = wet_.next(), gain = gain_.next(), dry = dry_.next();
            l[i] = (float) (gain * (dry * l[i] + wet * high_[0].process (w + a)));
            r[i] = (float) (gain * (dry * r[i] + wet * high_[1].process (w + b)));
        }
    }

    Line line_;
    FadeTap tap_;
    Tank<8> tank_;
    std::array<Smear, 2> diffuse_;
    std::array<Cut, 2> high_ { Cut (Cut::Kind::high), Cut (Cut::Kind::high) };
    Glide fb_, wet_, send_, gain_, decay_, dry_;
    double phase_ = 0.0, turn_ = 0.0, sway_ = 0.0;
    int count_ = 0;
};
} // namespace

void addEchoRoom (Registry& r)
{
    EffectInfo i;
    i.id = "delay.room"; i.name = "Echo and Room";
    i.reference = "BOSS ME-90 +Reverb delay type";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The dry sound goes into the hall 6 dB softer than the repeats. Level and length of the original's reverb are not published.";
    i.params = {
        timeParam ("time", "Time", 10.0, 800.0, 380.0), feedbackParam (40.0), percentParam ("effect", "Effect Level", 60.0), noteParam(),
        percentParam ("room", "Reverb", 55.0), { "decay", "Decay", Unit::seconds, 0.5f, 6.0f, 2.0f, 0.5f, {} }, highCutParam (8000.0), levelParam(), percentParam ("direct", "Direct Level", 100.0),
    };
    addBlock<EchoRoom> (r, i);
}
} // namespace mr::delay
