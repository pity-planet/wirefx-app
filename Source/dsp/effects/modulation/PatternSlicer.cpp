// A gate that plays rhythms: sixteen steps of four beats, each with a level and
// a length of its own.
#include "Movement.h"

namespace mr::modulation
{
namespace
{
using namespace movement;

constexpr int kSteps = 16, kPatterns = 20;

// Our own rhythms. A digit is a level from 1 to 9, a dash keeps the note before it,
// a dot is a rest.
constexpr const char* kRhythms[kPatterns] {
    "9767976797679767", "9.7.9.7.9.7.9.7.", "9..8..9..8..9.8.", "9--.9--.9--.9-9-", "9---....9---....",
    "..9...9...9...9.", "9.77.79.9.77.79.", "9..9..9...9.9...", "9876543298765432", "2345678923456789",
    "9------.7--.9---", "9..6..9..6..9..6", "99.99.99.99.99..", "9.......7.9.....", ".9.8.9.8.9.8.9.8",
    "9-7.9-7.9-7.9777", "9.5.93.5.93.5.95", "9-------5-------", "9.999.9.999.9.99", "9-.9-.9-.9-.8.8.",
};

constexpr bool allSixteen()
{
    for (const char* r : kRhythms) { int n = 0; while (r[n] != 0) ++n; if (n != kSteps) return false; }
    return true;
}
static_assert (allSixteen());

struct Step { double level = 0.0; int since = 0, holds = 0; }; // gain, steps since the note began, steps it is held beyond its own
using Rhythm = std::array<Step, kSteps>;

Rhythm parse (const char* text) noexcept
{
    Rhythm r;
    int start = -1;
    for (int i = 0; i < kSteps; ++i)
    {
        const char c = text[i];
        if (c >= '1' && c <= '9') { start = i; r[(size_t) i].level = (c - '0') / 9.0; }
        else if (c == '-' && start >= 0) { r[(size_t) i] = { r[(size_t) start].level, i - start, 0 }; for (int k = start; k <= i; ++k) r[(size_t) k].holds = i - start; }
        else start = -1;
    }
    return r;
}

// Running mean over 0.6 ms, twice: every jump becomes an edge of 1.2 ms, rounded at
// both ends, whose middle is 0.6 ms late whichever way it goes.
class Edge
{
public:
    void prepare (double sampleRate) noexcept { n_ = std::clamp ((int) std::lround (0.0006 * sampleRate), 1, kMost); reset(); }
    void reset() noexcept { for (auto& s : stage_) s = {}; at_ = 0; }
    double next (double x) noexcept
    {
        for (auto& s : stage_) { s.sum += x - s.past[(size_t) at_]; s.past[(size_t) at_] = x; x = s.sum / n_; }
        if (++at_ == n_) at_ = 0;
        return x;
    }
private:
    static constexpr int kMost = 256;
    struct Mean { double sum = 0.0; std::array<double, kMost> past {}; };
    std::array<Mean, 2> stage_;
    int n_ = 29, at_ = 0;
};

class PatternSlicer : public ModEffect
{
public:
    enum Param { pattern, speed, duty, attack, effect, direct, trigger, level, notes };
    explicit PatternSlicer (const EffectInfo& i) : ModEffect (i, 1) {}

private:
    void build() override
    {
        for (int i = 0; i < kPatterns; ++i) rhythm_[(size_t) i] = parse (kRhythms[i]);
        bar_.prepare (fs()); edge_.prepare (fs());
    }
    void clear() noexcept override { bar_.reset(); edge_.reset(); start_ = 0.0; held_ = picked (trigger) == 1; }
    void dials() noexcept override
    {
        bar_.setHz (sweepHz (notes, value (speed), 0.25, 8.0) / 4.0); // the rate is that of the beats
        length_ = value (duty) / 100.0;
        accent_ = value (attack) / 50.0 - 1.0;
        to (wet_, value (effect) / 100.0); to (dry_, value (direct) / 100.0); to (level_, dsp::dbToGain (value (level)));
        // The first step begins now, also while the pattern follows the song.
        const bool on = picked (trigger) == 1;
        if (on && ! held_) start_ = bar_.at();
        held_ = on;
    }
    void beforeBlock (int n) noexcept override { followSong (bar_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        const double at = kSteps * bar_.at (-start_);
        bar_.advance();
        const int i = std::min ((int) at, kSteps - 1);
        const Step& s = rhythm_[(size_t) picked (pattern)][(size_t) i];
        const double since = at - i + s.since; // in steps
        double open = 0.0;
        if (s.level > 0.0 && since < s.holds + length_)
            open = s.level * (1.0 + accent_ * std::exp (-since / (accent_ > 0.0 ? 0.15 : 0.25)));
        const double g = level_.next() * (dry_.next() + wet_.next() * edge_.next (open));
        l *= g; r *= g;
    }

    std::array<Rhythm, kPatterns> rhythm_;
    Phase bar_;
    Edge edge_;
    Ramp wet_, dry_, level_;
    double start_ = 0.0, length_ = 0.5, accent_ = 0.0;
    bool held_ = false;
};
} // namespace

void addPatternSlicer (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.pattern-slicer";
    i.name = "Pattern Slicer";
    i.method = Method::behavioural;
    i.note = "Follows the published controls. The twenty patterns are our own, not those of the original, whose contents are not documented. "
             "Rate counts beats of four steps. Attack at 50 % leaves the steps flat, above it adds up to 6 dB at their start, below it lets them swell in. Trigger starts the pattern again. "
             "Edges take 1.2 ms. Level and Note are additions.";
    std::vector<std::string> names;
    for (int n = 1; n <= kPatterns; ++n) names.push_back ("P" + std::to_string (n));
    i.params = {
        choice ("pattern", "Pattern", std::move (names), 0),
        hertz ("rate", "Rate", 0.25f, 8.0f, 2.0f, 0.366f, true),
        dial ("duty", "Duty", Unit::percent, 1.0f, 99.0f, 40.0f),
        percent ("attack", "Attack", 80.0f),
        percent ("effect", "Effect Level", 100.0f),
        percent ("direct", "Direct Mix", 0.0f),
        toggle ("trigger", "Trigger", false),
        decibels ("level", "Level", -12.0f, 12.0f, 2.0f),
        note(),
    };
    addBlock<PatternSlicer> (r, i);
}
} // namespace mr::modulation
