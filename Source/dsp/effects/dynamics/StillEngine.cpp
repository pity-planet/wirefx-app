// A limiting amplifier for the bass round one chip that holds a true RMS detector, a gain cell and three op-amps.
//
// The chip, its feed-forward way and what the maker's sheet says about it are known, the drawing is not:
//
//   15, 5 and 3 ms for 10, 20 and 30 dB of grip, 8 ms for each dB of the way back
//   ratio from 1:1 to a wall, a sharp knee, 0.1 % of distortion, -95 dBV of noise, 9.6 V
//
// These are the figures of a detector that charges a capacitor through a diode from the logarithm of the squared wave: one capacitor and
// one current make all of them, and there is no Attack and no Release. What stands before and behind that detector is ours, and made for a bass:
//
//   the ear     listens to the string above the body. A shelf before the detector takes 8 dB from a low B, 7 from an E, and next to nothing from 300 Hz up. So a
//               low B neither pumps nor ripples in the gain, and as the overtones die first, the grip loosens while the fundamental still stands
//   the play    a gain that has come down follows at once when more is asked, but on its way back there is play, as between two cogs: up to 6 dB
//               may be asked less before it moves. The note swells and dies as the hand made it; when it is over the play is over too, and
//               where the string goes on, the play closes by itself from 0.6 s after the last grip, so no loud note weighs on the line behind it
//
// The threshold is an op-amp with a diode in its loop, the Ratio a plain track behind it, so half of its way is 2:1 and three quarters 4:1.
// The gain cell is clean until its op-amp meets the end of a single supply.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
namespace
{
class StillEngineModel
{
public:
    void prepare (double rate) noexcept { rate_ = rate; in_.set (rate, 3.4); ear_.set (rate, 1.6); body_.set (rate, kBody); out_.set (rate, 2.0); air_.set (rate, 43000.0); share_ = 1.0 - std::exp (-1.0 / (kTiming * rate)); pin_ = 1.0 - std::exp (-1.0 / (1.2e-4 * rate)); waits_ = (int) std::lround (0.6 * rate); creeps_ = 6.0 / rate; reset(); }
    void reset() noexcept { in_.reset(); ear_.reset(); body_.reset(); out_.reset(); air_.reset(); volts_ = kFloor; stand_ = down_ = 0.0; since_ = 0; }
    void setThreshold (double dbu) noexcept { start_ = dbu; }
    void setRatio (double p) noexcept       { slope_ = p; }
    void setGain (double db) noexcept       { up_ = db; }
    double tick (double volts) noexcept
    {
        const double x = in_.high (volts), e = ear_.high (x), h = kUnder * e + (1.0 - kUnder) * body_.high (e), square = h * h + kQuiet;
        // On the capacitor stands the logarithm of the mean square, in tenfold of its power. What flows in is the square against what is there.
        const double there = square * fastExp (-volts_);
        volts_ += there < 1.5 ? share_ * (there - 1.0) - 0.5 * share_ * share_ * (there - 1.0) * (there - 1.0) : std::log1p (share_ * (there - 1.0));
        // 0 dBu are 0.775 V of effective value.
        const double over = 4.342944819 * volts_ + 2.2185 - start_, open = over / kDiode;
        const double asked = slope_ * (open > 30.0 ? over : (open < -30.0 ? 0.0 : kDiode * std::log1p (fastExp (open))));
        // Between "at least what is asked" and "what is asked and the play" the gain stands still. The play closes with the note.
        if (asked > stand_ - 0.1) since_ = 0; else if (since_ < waits_) ++since_; else stand_ -= creeps_;
        stand_ = std::clamp (stand_, asked, asked + kPlay * asked / (asked + 1.0));
        // The control pin has a small capacitor: a turned Threshold is a slide and no row of steps.
        down_ += pin_ * (stand_ - down_);
        const double y = x * fromDb (up_ - down_);
        // The two halves of the cell are not quite alike: a trace of the second harmonic. Then the op-amp between ground and 9.6 V.
        const double z = out_.high (y + 0.0011 * y * y), a = std::abs (z);
        return air_.low (a < kRoom ? z : std::copysign (kRoom + 0.12 * std::tanh ((a - kRoom) / 0.12), z));
    }
    double reduction() const noexcept { return down_; }
private:
    static constexpr double kTiming = 0.0347, kQuiet = 3.0e-10, kFloor = -21.9, kDiode = 0.25, kRoom = 3.9, kUnder = 0.28, kBody = 110.0, kPlay = 6.0;       // 4.34 dB in 34.7 ms are 125 dB in a second
    dsp::OnePole in_, ear_, body_, out_, air_;
    double rate_ = 96000.0, share_ = 0.001, start_ = -10.0, slope_ = 0.5, up_ = 0.0, volts_ = kFloor, stand_ = 0.0, down_ = 0.0, pin_ = 1.0, creeps_ = 0.0;
    int since_ = 0, waits_ = 1;
};

class StillEngine final : public PedalBlock<StillEngineModel>
{
public:
    enum Param { threshold, ratio, gain, mix };
    explicit StillEngine (const EffectInfo& info) : PedalBlock (info, { 2, mix, -1, 1500.0, 0.0 }) {}
protected:
    void control (StillEngineModel& m, int index, double x) noexcept override
    {
        if (index == threshold) m.setThreshold (x); else if (index == ratio) m.setRatio (0.1 * x); else m.setGain (x);
    }
};
} // namespace

void addStillEngine (Registry& r)
{
    EffectInfo i;
    i.id = "dynamics.still-engine"; i.name = "Still Engine"; i.reference = "Keeley Bassist Limiting Amplifier"; i.method = Method::behavioural;
    i.note = "Threshold, Ratio and Gain round a chip with a true RMS detector and a gain cell, feed-forward, with a sharp knee. The published times follow by themselves from one capacitor: 15, 5 and 3 ms for 10, 20 and 30 dB, and 8 ms for each dB of the way back. Ratio goes from 1:1 over 2:1 in the middle to a wall. It is clean: 0.1 % until the op-amp meets the end of 9.6 volts. "
             "Two things are ours. The detector listens to the string above the body: a low B counts 8 dB less than a middle note, so it does not pump. And the gain has play on its way back: it stands still until 6 dB less are asked for, so a note swells and dies as it was played; 0.6 seconds after the last grip the play closes by itself, so a loud note does not weigh on what follows. "
             "A Threshold down to -50 dB and 20 dB of Gain are what excerpts of its manual and a review name; the upper end of Threshold, the course of the knobs and the room of the op-amp are estimates. Mix is an addition.";
    i.params = { linear ("threshold", "Threshold", Unit::decibel, -50.0f, 10.0f, -16.0f), knob ("ratio", "Ratio", 7.5f), linear ("gain", "Gain", Unit::decibel, 0.0f, 20.0f, 5.0f), mixParam() };
    addBlock<StillEngine> (r, i);
}
} // namespace mr::dynamics
