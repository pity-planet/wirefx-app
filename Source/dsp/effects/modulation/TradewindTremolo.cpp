// A small computer turns a light, and the light turns the guitar down.
//
// The wave is a program: a throb of three shapes, whose peak the Attack knob moves forward or back and which the Space knob makes
// shorter, so that silence is left between two of them. The sound itself never meets a converter. It goes through an op-amp that has
// a photocell in its feedback: light means little resistance and little gain. The cell obeys the light at once and forgets it slowly,
// the more slowly the darker it gets, so a square wave shuts quickly and opens round, and at high speed no longer opens all the way.
#include "MoreStages.h"
#include "SweptPedal.h"

namespace mr::modulation
{
namespace
{
struct TradewindControl { double pass, dry, wet; };

struct TradewindVoice
{
    static constexpr double kReach = 3.3;                     // an op-amp on 9 V, to each side
    void prepare (double rate, int) { *this = TradewindVoice(); input.set (rate, 1.0 / (2.0 * kPi * 470.0e3 * 47.0e-9)); output.set (rate, 1.0 / (2.0 * kPi * 100.0e3 * 1.0e-6)); }
    void reset() noexcept { input.reset(); output.reset(); }
    double run (double x, const TradewindControl& c) noexcept
    {
        const double v = rail (input.high (x), kReach);
        return output.high (rail (v * c.pass, kReach)) * c.wet + v * c.dry;
    }
    dsp::OnePole input, output;
};

class TradewindTremolo : public SweptPedal<TradewindVoice, TradewindControl>
{
public:
    enum Param { speed_, space, depth, level, attack, wave, divide, mix, trim, spread, notes };
    explicit TradewindTremolo (const EffectInfo& i) : SweptPedal (i, { mix, trim, spread, notes }) {}

private:
    static constexpr double kBack = 47.0e3, kDark = 1.5e6, kBright = 150.0;   // ohms: beside the cell, and the ends of the cell
    void build() override
    {
        SweptPedal::build();
        for (auto& c : cell_) c.prepare (fs(), 0.0022, 0.012, 10.0e3);
        for (auto* l : { &depth_, &space_, &attack_, &loud_ }) l->seconds (fs(), 0.015);
        for (auto& s : shape_) s.seconds (fs(), 0.010);
    }
    void panel() noexcept override
    {
        // Quarter, eighth, dotted eighth, triplet of the tapped tempo.
        static constexpr double kTimes[] { 1.0, 2.0, 4.0 / 3.0, 3.0 };
        const double base = sweepHz (notes, 0.5 * std::pow (20.0, value (speed_) / 10.0), 0.3, 12.0);
        turn_.setHz (std::min (20.0, base * kTimes[(size_t) picked (divide)]));
        depthTo_ = value (depth) / 10.0; spaceTo_ = value (space) / 10.0; attackTo_ = value (attack) / 10.0;
        loudTo_ = 4.4 * std::pow (value (level) / 10.0, 2.0);   // as loud as before at 12 o'clock, 13 dB more at the end
    }
    void clear() noexcept override
    {
        depth_.snap (depthTo_); space_.snap (spaceTo_); attack_.snap (attackTo_); loud_.snap (loudTo_);
        for (int k = 0; k < 3; ++k) shape_[(size_t) k].snap (picked (wave) == k ? 1.0 : 0.0);
        SweptPedal::clear();
    }
    // How far the volume is open, 0..1, at one place of the turn.
    double open (double p) const noexcept
    {
        // The square stays open for less of the turn, the round ones get narrower.
        const double held = 0.62 - 0.44 * space_.value(), width = 1.0 - 0.68 * space_.value();
        const double square = p < held ? 1.0 : 0.0;
        double round = 0.0, peak = 0.0;
        if (p < width)
        {
            const double u = p / width, top = 0.92 - 0.84 * attack_.value(), way = u < top ? u / top : (1.0 - u) / (1.0 - top);
            round = 0.5 - 0.5 * std::cos (kPi * way); peak = way * std::sqrt (way);
        }
        return shape_[0].value() * square + shape_[1].value() * peak + shape_[2].value() * round;
    }
    double steady (double p) const noexcept
    {
        const double pass = 1.0 - depth_.value() * (1.0 - open (p));
        return std::log (std::clamp (kBack * pass / std::max (1.0 - pass, 1.0e-3), kBright, kDark));
    }
    void start (size_t s, double p) noexcept override { cell_[s].snap (steady (p)); hear (s); }
    void move (size_t s, double p) noexcept override
    {
        if (s == 0) { depth_.next (depthTo_); space_.next (spaceTo_); attack_.next (attackTo_); loud_.next (loudTo_); for (int k = 0; k < 3; ++k) shape_[(size_t) k].next (picked (wave) == k ? 1.0 : 0.0); }
        cell_[s].next (steady (p)); hear (s);
    }
    void hear (size_t s) noexcept { const double ohms = std::exp (cell_[s].logOhms()); pass_[s] = loud_.value() * ohms / (kBack + ohms) * (kBack + kDark) / kDark; }
    TradewindControl control (int s) noexcept override { return { pass_[(size_t) s], dryNow_, wetNow_ }; }

    std::array<LitCell, 2> cell_;
    std::array<double, 2> pass_ { 1.0, 1.0 };
    std::array<Lag, 3> shape_;
    Lag depth_, space_, attack_, loud_;
    double depthTo_ = 0.7, spaceTo_ = 0.3, attackTo_ = 0.5, loudTo_ = 1.0;
};
} // namespace

void addTradewindTremolo (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.tradewind-tremolo";
    i.name = "Tradewind Tremolo";
    i.reference = "Wampler Latitude Tremolo Deluxe";
    i.method = Method::behavioural;
    i.note = "The Deluxe, with all it has: Speed, Space, Depth, Level, Attack, three waves, four subdivisions, and a tempo to tap, which is Note here. Published are what each control does, that a digital part steers an analog path, that its square is less hard than a digital one, that Attack leaves the square alone, and that Level is even at 12 o'clock. "
             "What turns the volume is not published. A photocell in the feedback of an op-amp stands here, because it gives that softened square; its values, 0.5 to 10 Hz on the Speed knob and the widths behind Space are ours. "
             "The Latitude Standard is another, smaller pedal with one round wave. Mix, Trim, Spread and Note are additions.";
    i.params = {
        speedKnob ("speed", "Speed", 5.0f),
        knob ("space", "Space", 2.0f),
        knob ("depth", "Depth", 7.0f),
        knob ("level", "Level", 5.5f),
        knob ("attack", "Attack", 5.0f),
        choice ("wave", "Waveform", { "Square", "Peak", "Sine" }, 2),
        choice ("divide", "Subdivision", { "Quarter", "Eighth", "Dotted Eighth", "Triplet" }, 0),
        percent ("mix", "Mix", 100.0f),
        decibels ("trim", "Trim", -12.0f, 12.0f, 0.0f),
        degrees ("spread", "Spread", 0.0f),
        note(),
    };
    addBlock<TradewindTremolo> (r, i);
}
} // namespace mr::modulation
