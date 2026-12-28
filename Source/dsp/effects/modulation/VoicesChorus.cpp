// Two to four voices spread evenly over the turn of one oscillator, so that their
// average delay stands still.
#include "Voices.h"

namespace mr::modulation
{
using namespace parts;

namespace
{
class VoicesChorus : public ModEffect
{
public:
    enum Param { speed, depth, voices, mix, lowCut, shelf, level, width, notes };
    explicit VoicesChorus (const EffectInfo& i) : ModEffect (i, 1) {}
    double tailSeconds() const noexcept override { return 0.1; }

private:
    static constexpr std::array<double, 4> kRest { 5.0, 8.1, 11.7, 16.0 }; // milliseconds

    void build() override
    {
        turn_.prepare (fs()); over_.prepare (fs()); sway_.prepare (fs());
        for (auto& s : side_) { s.band.prepare (fs()); s.line.prepare ((int) (0.04 * fs())); }
    }
    void clear() noexcept override
    {
        turn_.reset(); sway_.snap(); over_.snap (picked (voices)); spread();
        for (auto& s : side_) { s.band.reset(); s.shelf.reset(); s.line.reset(); }
    }
    void unlink() noexcept override { side_[1] = side_[0]; }
    void dials() noexcept override
    {
        const double hz = sweepHz (notes, value (speed), 0.05, 20.0);
        turn_.setHz (hz);
        sway_.set (0.0, chorusWidthMs (hz, value (depth) / 100.0));
        width_ = value (width) / 100.0;
        spread();
        for (auto& s : side_) { s.band.set (value (lowCut), 20000.0); s.shelf.set (fs(), 2500.0, value (shelf)); }
        const EvenBlend b (value (mix));
        to (dry_, b.dry); to (wet_, b.wet); to (level_, dsp::dbToGain (value (level)));
    }
    // From the left to the right, every voice with the same power and all of them with that of one.
    void spread() noexcept
    {
        count_ = over_.now() + 2;
        for (int v = 0; v < count_; ++v)
        {
            const double angle = 0.25 * kPi * (1.0 + width_ * (2.0 * v / (count_ - 1) - 1.0)), size = std::sqrt (2.0 / count_);
            place_[(size_t) v] = { size * std::cos (angle), size * std::sin (angle) };
        }
    }
    void beforeBlock (int n) noexcept override { followSong (turn_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        if (over_.step (picked (voices))) spread();
        const size_t sides = linked() ? 1u : 2u;
        const double in[2] { l, r };
        for (size_t s = 0; s < sides; ++s) side_[s].line.push (side_[s].shelf.process (side_[s].band.process (in[s])));
        sway_.step();
        double wet[2] { 0.0, 0.0 };
        for (int v = 0; v < count_; ++v)
        {
            const double delay = 0.001 * fs() * (kRest[(size_t) v] + sway_.at (sine (turn_.at ((double) v / count_))));
            const double a = side_[0].line.read (delay);
            wet[0] += place_[(size_t) v][0] * a;
            wet[1] += place_[(size_t) v][1] * (sides == 1 ? a : side_[1].line.read (delay));
        }
        turn_.advance();
        const double out = level_.next(), dry = out * dry_.next(), gain = out * wet_.next() * over_.gain();
        l = dry * l + gain * wet[0];
        r = dry * r + gain * wet[1];
    }

    struct Side { WetBand band; TrebleShelf shelf; dsp::DelayLine line; };
    std::array<Side, 2> side_;
    Phase turn_;
    Sway sway_;
    Changeover over_;
    Ramp dry_, wet_, level_;
    std::array<std::array<double, 2>, 4> place_ {}; // left and right share of every voice
    int count_ = 3;
    double width_ = 0.8;
};
} // namespace

void addVoicesChorus (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.voices-chorus";
    i.name = "Choir Chorus";
    i.method = Method::behavioural;
    i.note = "Follows the published voice counts and the filters that act on the chorus only. The phases, spread evenly over the turn, resting delays of 5 to 16 ms, the shelf at 2.5 kHz and all ranges are choices. Level, Width and Note are additions.";
    i.params = {
        hertz ("rate", "Rate", 0.05f, 10.0f, 0.7f, 0.255f, true),
        percent ("depth", "Depth", 45.0f),
        choice ("voices", "Voices", { "2", "3", "4" }, 1),
        percent ("mix", "Mix", 45.0f),
        hertz ("lowcut", "Low Cut", 20.0f, 800.0f, 20.0f, 0.348f, false),
        decibels ("shelf", "High Shelf", -12.0f, 12.0f, 0.0f),
        decibels ("level", "Level", -12.0f, 12.0f, 0.0f),
        percent ("width", "Width", 80.0f),
        note(),
    };
    addBlock<VoicesChorus> (r, i);
}
} // namespace mr::modulation
