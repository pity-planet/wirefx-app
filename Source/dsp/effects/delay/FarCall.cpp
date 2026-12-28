// Far Call: an echo and a room that share one way round.
//
//   in > (+) > line, 0 to 1500 ms > junction -+-> out
//         ^                          |  ^     |
//         |                        room (four all-passes a side, a short line, the air), which gives back all it gets
//         +---- Repeats ----------------------+
//
// The junction is a turn: what of the echo goes into the room is missing on the way past it, and comes back later. Reverb is the angle of the
// turn, so it does not add anything: with Reverb down the echo passes as it is, turned up it arrives as a room. Nothing on this way round gives
// more than it takes. That is why Repeats can go to the very end, the sound stays for ever and does not grow by itself. And with Time down only the
// room is left on the way round, and it returns so that it helps itself: what stays in the room at every turn rises from less than a half to nearly all of it.
// So Repeats becomes the room's length and its weight. Both are what the maker's card says of the pedal.
#include "BoutiqueBits.h"

namespace mr::delay
{
namespace
{
class FarCall : public EchoBlock
{
public:
    enum Param { mix, time, reverb, repeats, note, width };
    static constexpr double kMost = 1500.0;
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override
    {
        const double t = 0.001 * timeMs (time, note, 0.0, kMost), g = share (repeats), room = 5.0 * share (reverb); return g > 0.995 && t > 0.02 ? kLongestTail : std::min (kLongestTail, room + loopTail (t + 0.26 * share (reverb), std::min (0.995, g)));
    }

private:
    static constexpr double kPass[2][4] { { 23.7, 41.3, 67.9, 109.3 }, { 26.3, 38.9, 73.1, 101.9 } }, kGain[4] { 0.50, 0.58, 0.64, 0.70 }, kShort[2] { 17.3, 14.9 };
    void setup() override
    {
        const double fs = sampleRate();
        for (int c = 0; c < 2; ++c)
        {
            line_[c].prepare (0.001 * kMost * fs + 80.0); for (int k = 0; k < 4; ++k) pass_[c][k].prepare (0.001 * kPass[c][k] * fs, kGain[k], 0.0012 * fs + 8.0); back_[c].prepare ((int) (0.001 * kShort[c] * fs) + 4); short_[c] = std::max (4, (int) (0.001 * kShort[c] * fs)); air_[c].set (fs, 5200.0); thin_[c].set (fs, 22.0);
        }
        place_.prepare (fs, 45.0, fs); turn_.prepare (fs, 25.0); for (auto* g : { &again_, &past_, &open_, &dry_, &wet_ }) g->prepare (fs, 15.0); pace_ = 0.43 / fs;
    }
    void clear() noexcept override { for (int c = 0; c < 2; ++c) { line_[c].clear(); for (auto& p : pass_[c]) p.clear(); back_[c].reset(); air_[c].reset(); thin_[c].reset(); again1_[c] = 0.0; } phase_ = 0.0; cos_ = 1.0; sin_ = 0.0; at_ = -1.0; }
    void update (bool now) noexcept override
    {
        const double ms = timeMs (time, note, 0.0, kMost), m = share (mix); place_.to (std::round (0.001 * ms * sampleRate()), now); turn_.to (0.47 * kPi * std::pow (share (reverb), 0.8), now); const double past = 1.0 - std::exp (-ms / 0.8); again_.to (share (repeats) * (1.0 - 1.4 * past * (1.0 - past)), now);
        past_.to (past, now); open_.to (share (width), now); dry_.to (dryGain (m), now); wet_.to (1.06 * wetGain (m), now);
    }
    // Loud notes on a tail that never ends would pile up for ever: above half of full scale the sum bends.
    static double full (double x) noexcept { const double a = std::abs (x); return a <= 0.5 ? x : std::copysign (0.5 + 0.5 * (a - 0.5) / (0.5 + (a - 0.5)), x); }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            const double angle = turn_.next(); if (angle != at_) { at_ = angle; cos_ = std::cos (angle); sin_ = std::sin (angle); }
            const double place = place_.next(), g = again_.next(), past = past_.next(), wide = open_.next(), d = dry_.next(), w = wet_.next(); phase_ += pace_; if (phase_ >= 1.0) phase_ -= 1.0;
            const double sway = 0.00028 * sampleRate() * std::sin (2.0 * kPi * phase_); const double x[2] { l[i], r[i] }; double heard[2], u[2], echo[2]; const double least = std::min (1.0, 0.45 / std::max (cos_, 1.0e-6)), loses = least + (1.0 - least) * g * g, bright = 0.62 + 0.33 * g * g * g * g, room = std::min (1.0, 0.80 * (1.0 - loses * cos_) / std::max (sin_, 1.0e-6)) / loses;
            for (int c = 0; c < 2; ++c) { const double again = boutique::quiet (g * again1_[c]), in = full (thin_[c].high (x[c]) + again); line_[c].write (in); echo[c] = place < 0.5 ? in : place < Line::kNearest ? line_[c].at ((int) std::lround (place)) : line_[c].read (place); u[c] = loses * back_[c].tap (short_[c] - 1); }
            for (int c = 0; c < 2; ++c)
            {
                heard[c] = cos_ * echo[c] + sin_ * u[c]; const double u0 = u[c]; double v = sin_ * echo[c] - cos_ * u[c];
                v = pass_[c][0].process (v); v = pass_[c][1].process (v); v = pass_[c][2].process (v, c == 0 ? sway : -sway); v = pass_[c][3].process (v, c == 0 ? -1.4 * sway : 1.1 * sway); const double low = air_[c].low (v); u[c] = 0.997 * (low + bright * (v - low));
                again1_[c] = past * heard[c] - (1.0 - past) * room * u0;
            }
            back_[0].push (boutique::quiet (0.70710678 * (u[0] + u[1]))); back_[1].push (boutique::quiet (0.70710678 * (u[0] - u[1])));
            const double mid = 0.5 * (heard[0] + heard[1]), side = 0.5 * wide * (heard[0] - heard[1]); l[i] = (float) (d * x[0] + w * (mid + side)); r[i] = (float) (d * x[1] + w * (mid - side));
        }
    }

    Line line_[2]; boutique::Pass pass_[2][4]; dsp::DelayLine back_[2]; dsp::OnePole air_[2], thin_[2]; TimeGlide place_; Glide turn_, again_, past_, open_, dry_, wet_; int short_[2] { 4, 4 }; double again1_[2] {}, phase_ = 0.0, pace_ = 0.0, cos_ = 1.0, sin_ = 0.0, at_ = -1.0;
};
} // namespace

void addFarCall (Registry& r)
{
    EffectInfo i;
    i.id = "delay.far-call"; i.name = "Far Call"; i.reference = "EarthQuaker Devices Dispatch Master";
    i.note = "The four knobs in their order. Everything the maker's card says holds: 0 to 1500 ms, with Repeats at the end the echo stays for ever and does not run away, with Time and Repeats down only the reverb is left, and then Repeats sets its length, its depth and its tone. "
             "That echo and room lie on one way round, and how the room is built, is our reading of it: the program itself is not public. The pedal is mono; Note and Width are added.";
    i.params = { mixParam (22.0), { "time", "Time", Unit::milliseconds, 0.0f, 1500.0f, 430.0f, 0.6f, {}, true }, percentParam ("reverb", "Reverb", 38.0), percentParam ("repeats", "Repeats", 36.0), noteParam(), percentParam ("width", "Width", 80.0) };
    addBlock<FarCall> (r, i);
}
} // namespace mr::delay
