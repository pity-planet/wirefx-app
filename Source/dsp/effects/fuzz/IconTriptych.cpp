// Three old fuzzes behind one switch, each as a drawing of its habits and not of its
// parts, and a knob that goes on where the originals end.
#include "Pedal.h"
#include "Shapers.h"

namespace mr::fuzz
{
namespace
{
enum Role { level, fuzz, mode };

class TriptychVoice
{
public:
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.4;
    static constexpr bool kSilentSwitches = true;

    void prepare (double rate, double fs) noexcept
    {
        fs_ = fs;
        charge_ = 1.0 - std::exp (-1.0 / (0.004 * rate)); drain_ = 1.0 - std::exp (-1.0 / (0.060 * rate));
        out_.set (fs, 15.0); glide_ = 1.0 - std::exp (-1.0 / (0.004 * fs));
        voice();
    }
    void reset() noexcept
    {
        for (auto* f : { &shape_, &top_ }) f->reset();
        for (auto* f : { &bottom_, &load_, &out_ }) f->reset();
        round_.reset(); round2_.reset(); main_.reset(); gap_.reset(); fold_.reset();
        held_ = 0.0; amount_ = goal_;
    }
    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case level: level_ = 0.6 * circuit::taperFraction (Taper::audio, fraction (value)); break;
            // The middle of the knob is the most the original could do; beyond it lies the boost.
            case fuzz:  knob_ = value; gain(); break;
            case mode:  mode_ = std::clamp ((int) value, 0, 2); voice(); gain(); held_ = 0.0; break;
        }
    }
    double before (double x) noexcept
    {
        amount_ += glide_ * (goal_ - amount_);
        return amount_ * load_.low (bottom_.high (x));
    }
    double tick (double x) noexcept
    {
        switch (mode_)
        {
            // Round: a soft first stage, then one that is cut off on one side and gives way
            // on the other. Loud notes charge the input capacitor and move the bias.
            case 0:
            {
                const double a = round_ (0.5 * x + 0.10), y = main_ (3.2 * a - held_ - 0.32);
                held_ += y > 0.4 ? charge_ * (0.9 * (y - 0.4)) : -drain_ * held_;
                return y;
            }
            // Thin and torn: nothing below a threshold, a wall above it, more on one side.
            case 1:
            {
                const double y = gap_ (x + 0.35 * x / std::sqrt (1.0 + x * x));
                return 0.8 * y + 0.25 * round2_ (0.7 * x - 0.4);
            }
            // The octave: squared first and rectified after. A loud note is all square, and
            // the double frequency comes out as it dies away.
            default: return fold_ (1.25 * round_ (x)) + 0.10 * round2_ (0.4 * x);
        }
    }
    double after (double y) noexcept { return level_ * trim_ * top_.process (shape_.process (out_.high (y))); }

private:
    void gain() noexcept
    {
        static constexpr double low[] { 10.0, 22.0, 6.0 }, most[] { 46.0, 58.0, 38.0 };
        const auto m = (size_t) mode_;
        const double t = knob_ / 5.0;
        goal_ = dsp::dbToGain (t <= 1.0 ? low[m] + (most[m] - low[m]) * std::pow (std::max (t, 0.0), 0.7) : most[m] + 16.0 * (t - 1.0));
    }
    void voice() noexcept
    {
        gap_.curve.gap = 0.06; gap_.curve.hard = 1.0;
        fold_.curve.up = 1.0; fold_.curve.down = 0.86;
        switch (mode_)
        {
            case 0:  bottom_.set (fs_, 40.0);  load_.set (fs_, 3800.0); shape_.peak (fs_, 500.0, 0.6, 2.5); top_.lowpass (fs_, 6500.0, 0.6); trim_ = 0.62; break;
            case 1:  bottom_.set (fs_, 230.0); load_.set (fs_, 9000.0); shape_.highShelf (fs_, 1500.0, 0.707, 8.0); top_.lowpass (fs_, 8000.0, 0.7); trim_ = 0.36; break;
            default: bottom_.set (fs_, 90.0);  load_.set (fs_, 5000.0); shape_.peak (fs_, 1400.0, 0.7, 3.0); top_.lowpass (fs_, 6000.0, 0.7); trim_ = 1.05; break;
        }
    }

    double fs_ = 48000.0, charge_ = 1.0, drain_ = 1.0, glide_ = 1.0, held_ = 0.0, knob_ = 4.0, goal_ = 1.0, amount_ = 1.0, level_ = 1.0, trim_ = 1.0;
    int mode_ = 0;
    dsp::OnePole bottom_, load_, out_;
    dsp::Biquad shape_, top_;
    SoftLimit round_, round2_;
    Averaged<OneSided> main_;
    Averaged<GapLimit> gap_;
    Averaged<Rectifier> fold_;
};
} // namespace

void addTriptych (Registry& r)
{
    addPedal<TriptychVoice> (r, Method::behavioural, "fuzz.triptych", "Triptych Fuzz", "BOSS FZ-5 Fuzz",
        "The original is digital and closed. What the owner's manual says is followed: Face after a round germanium fuzz, MST after an early American one with a lot of treble, "
        "Octave after a pedal whose octave comes out as the note dies away; the middle of Fuzz is the most those could do, and beyond it lies a boost. "
        "Curves, filters and the amount of the boost are ours. Direct is an addition.",
        { dial (level, "level", "Level", 5.0f), dial (fuzz, "fuzz", "Fuzz", 4.5f), choice (mode, "mode", "Mode", { "Face", "MST", "Octave" }), direct(), trim (3.5f) });
}
} // namespace mr::fuzz
