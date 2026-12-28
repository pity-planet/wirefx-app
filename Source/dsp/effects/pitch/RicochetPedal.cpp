// The bend of a treadle without the treadle: a footswitch and two dials that say how fast the pitch goes and how fast it
// comes back. Two programs, one for single notes and one for chords.
#include "PartialBender.h"
#include "TurningHeads.h"

namespace mr::pitch
{
namespace
{
enum Param : int { pShift, pReturn, pPitch, pRange, pFootswitch, pMode, pLevel };

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.wall-bounce";
    i.name = "Wall Bounce";
    i.category = "Pitch";
    i.reference = "DigiTech Whammy Ricochet";
    i.method = Method::behavioural;
    i.note = "Intervals, Range, both modes and their bands (Classic 20 Hz to 16 kHz, Chords 20 Hz to 11 kHz at half the sample rate) follow the owner's manual (pages 1 to 4 and 7); "
             "a review gives instant to about eight seconds for the two dials. Pitch moves evenly in semitones and turns back from where it is. "
             "The programs are not published and are ours: two heads that hand over all the time for Classic; for Chords oscillators that follow the partials of the sound. "
             "That 7TH is the minor one is our reading. The Momentary switch is left out: whether the footswitch holds or latches is set where it is assigned. Level is an addition.";
    i.params = {
        knob ("shift", "Shift", Unit::milliseconds, 5.0f, 8000.0f, 150.0f, 0.25f, true),
        knob ("return", "Return", Unit::milliseconds, 5.0f, 8000.0f, 150.0f, 0.25f, true),
        pick ("pitch", "Pitch", { "2ND", "4TH", "5TH", "7TH", "OCT", "2 OCT", "OCT + DRY" }, 4),
        pick ("range", "Range", { "Down", "Up" }, 1),
        toggle ("footswitch", "Footswitch", true),
        pick ("mode", "Mode", { "Classic", "Chords" }, 1),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
    };
    return i;
}

class WallBounce : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        now_ = goal(); move();
        chords_.reset(); classic_.reset();
        mode_.snap();
        aim(); wet_.snap(); dry_.snap();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double want = goal();
            if (now_ != want)
            {
                // Away from the played note with Shift, towards it with Return.
                const bool away = std::abs (want) > std::abs (now_) || want * now_ < 0.0;
                const double step = away ? shift_ : back_;
                now_ = want > now_ ? std::min (want, now_ + step) : std::max (want, now_ - step);
                move(); aim();
            }
            const double x = mono (b, i), m = mode_.next(), one = classic_.process (x), many = chords_.process (x);
            const double y = wet_.next() * (one + m * (many - one)), d = dry_.next();
            b.left[i]  = (float) (d * b.left[i]  + y);
            b.right[i] = (float) (d * b.right[i] + y);
        }
        showVoiceDelay (whole (pMode) == 1 ? chords_.delay() : classic_.delay());
    }
    int latencySamples() const noexcept override
    {
        if (! isOn (pFootswitch) || whole (pPitch) == 6) return 0;
        return (int) std::lround (whole (pMode) == 1 ? chords_.delay() : classic_.delay());
    }
    double tailSeconds() const noexcept override { return 0.12; }

private:
    double interval() const noexcept
    {
        constexpr double steps[7] { 2.0, 5.0, 7.0, 10.0, 12.0, 24.0, 12.0 };
        return (whole (pRange) == 1 ? 1.0 : -1.0) * steps[whole (pPitch)];
    }
    double goal() const noexcept { return isOn (pFootswitch) ? interval() : 0.0; }
    void move() noexcept
    {
        const double r = ratioOf (now_);
        chords_.setSpeed (r); classic_.setSpeed (r);
    }
    // At rest the string goes straight through, as in the pedal.
    void aim() noexcept
    {
        const bool bent = std::abs (now_) > 1.0e-9, both = whole (pPitch) == 6; const double g = gain (pLevel);
        wet_.set (bent ? g : 0.0); dry_.set (bent ? (both ? g : 0.0) : 1.0);
    }
    void setUp (int) override
    {
        chords_.prepare (fs()); classic_.prepare (fs());
        for (auto* g : { &wet_, &dry_, &mode_ }) g->prepare (fs(), 4.0);
    }
    void changed (int) noexcept override
    {
        const double size = std::abs (interval());
        shift_ = size / std::max (1.0, 0.001 * value (pShift) * fs()); back_ = size / std::max (1.0, 0.001 * value (pReturn) * fs());
        mode_.set (whole (pMode) == 1 ? 1.0 : 0.0);
        aim();
    }

    PartialBender chords_;
    TurningHeads classic_;
    Glide wet_, dry_, mode_;
    double now_ = 0.0, shift_ = 0.001, back_ = 0.001;
};
} // namespace

void addRicochetPedal (Registry& r) { addBlock<WallBounce> (r, info()); }
} // namespace mr::pitch
