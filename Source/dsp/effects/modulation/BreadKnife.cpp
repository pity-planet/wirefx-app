// Cuts what is played into bars of sixteen slices and throws them about the room.
//
// Fifty bars in five banks. In the first three a slice has a loudness; in the last two it has a pitch as well, an
// octave, a fifth or a ninth of whatever sounds just then, so a held chord plays a tune. Attack and Duty shape every slice,
// and six ways of placing them decide where it is heard: two of them with the shadow of a head.
#include "Movement.h"
#include "../pitch/SpliceReader.h"

namespace mr::modulation
{
namespace
{
using namespace movement;
constexpr int kSlices = 16, kBars = 10, kBanks = 5;
// Our own bars. A digit is a loudness, a dash holds the slice before it, a dot is silence.
constexpr const char* kCuts[kBanks][kBars] {
    { "9.7.9.7.9.7.9.7.", "9.9.9.9.9.9.9.9.", "9-..9-..9-..9-..", "9...7...9...7...", "9797979797979797", "9-7-9-7-9-7-9-7-", ".9.7.9.7.9.7.9.7", "9---7---9---7---", "9.99.9.99.99.9.9", "99999999........" },
    { "9..9..9.9..9..9.", "9..7..9..7..9.7.", "9--9--9-9--9--9-", "9..9.9..9..9.9..", "9.7.99.79.7.99.7", ".99..99..99..99.", "9...9..9..9.9...", "9-.7-.9-.7-.9-7-", "99.99.99.99.99.9", "9..99..99..99..9" },
    { "9876987698769876", "2468246824682468", "9753975397539753", "9.5.7.3.9.5.7.3.", "1.3.5.7.9.7.5.3.", "9999777755553333", "9-5-8-4-7-3-6-2-", "9..5..3.9..5..3.", "3579.3579.3579.3", "9.4.9.4.99449944" },
    { "9797979797979797", "9.9.9.9.9.9.9.9.", "9-7-9-7-9-7-9-7-", "9..9..9.9..9..9.", "9999999999999999", "9.7.9.7.9.7.9.7.", "9-..9-..9-..9-..", "97.997.997.997.9", "9.99.9.99.99.9.9", "9876987698769876" },
    { "9797979797979797", "9.9.9.9.9.9.9.9.", "9-9-9-9-9-9-9-9-", "9..9..9.9..9..9.", "9999999999999999", "9.7.9.7.9.7.9.7.", "9---9---9---9---", "97.997.997.997.9", "9.99.9.99.99.9.9", "9.5.7.3.9.5.7.3." } };
constexpr signed char kTunes[2][kBars][kSlices] {
    { { 0, 0, 12, 12, 0, 0, 12, 12, 0, 0, 12, 12, 24, 24, 12, 12 }, { 0, 0, 12, 0, 0, 0, 24, 0, 0, 0, 12, 0, -12, 0, 12, 0 }, { 12, 0, 0, 0, 12, 0, 24, 0, 12, 0, 0, 0, 12, 0, -12, 0 }, { 0, 0, 0, 12, 0, 0, 24, 0, 0, 0, 0, 12, 0, 0, -12, 0 }, { 0, 12, 24, 12, 0, 12, 24, 12, 0, 12, 24, 12, 0, 12, 24, 12 },
      { 24, 0, 12, 0, 0, 0, 12, 0, 24, 0, 12, 0, 0, 0, -12, 0 }, { 0, 0, 0, 0, 12, 0, 0, 0, 24, 0, 0, 0, 12, 0, 0, 0 }, { 0, 12, 0, 24, 0, 12, 0, 24, 0, 12, 0, 24, 0, 12, 0, 24 }, { 12, 0, 0, 24, 0, 12, 0, 0, 24, 0, 12, 0, 0, 24, 0, 12 }, { 24, 12, 0, -12, 24, 12, 0, -12, 24, 12, 0, -12, 24, 12, 0, -12 } },
    { { 0, 7, 12, 19, 12, 7, 0, 7, 0, 7, 12, 19, 24, 19, 12, 7 }, { 0, 0, 7, 0, 12, 0, 7, 0, 14, 0, 12, 0, 7, 0, 5, 0 }, { 0, 0, 7, 0, 12, 0, 14, 0, 19, 0, 14, 0, 12, 0, 7, 0 }, { 0, 0, 0, 7, 0, 0, 12, 0, 14, 0, 0, 12, 0, 0, 7, 0 }, { 0, 7, 14, 7, 0, 7, 14, 21, 0, 7, 14, 7, 12, 5, 0, 5 },
      { 19, 0, 12, 0, 7, 0, 0, 0, 19, 0, 12, 0, 14, 0, 7, 0 }, { 0, 0, 0, 0, 7, 0, 0, 0, 12, 0, 0, 0, 5, 0, 0, 0 }, { 0, 12, 0, 7, 19, 0, 7, 12, 0, 14, 12, 0, 7, 0, 0, 5 }, { 0, 0, 7, 12, 0, 14, 0, 12, 7, 0, 5, 0, 0, 7, 0, 12 }, { 24, 0, 19, 0, 14, 0, 12, 0, 24, 0, 19, 0, 17, 0, 12, 0 } } };
constexpr bool whole() { for (int b = 0; b < kBanks; ++b) for (int k = 0; k < kBars; ++k) { int n = 0; while (kCuts[b][k][n] != 0) ++n; if (n != kSlices) return false; } return true; }
static_assert (whole());

class BreadKnife : public ModEffect
{
public:
    enum Param { pattern, bank, tempo, attack, duty, effect, direct, place, level, notes };
    explicit BreadKnife (const EffectInfo& i) : ModEffect (i, 1) {}
    bool mayLink() const noexcept override { return picked (place) == 0; }
    double tailSeconds() const noexcept override { return 0.1; }
private:
    struct Slice { double loud = 0.0; int since = 0, holds = 0; };
    static Slice slice (const char* text, int i) noexcept
    {
        int start = i; while (start > 0 && text[start] == '-') --start; if (text[start] < '1' || text[start] > '9') return {};
        int end = start; while (end + 1 < kSlices && text[end + 1] == '-') ++end; return { (text[start] - '0') / 9.0, i - start, end - start };
    }
    void build() override
    {
        bar_.prepare (fs()); for (auto& m : memory_) m.prepare ((int) (0.2 * fs()) + 1024); for (auto& v : voice_) { v.prepare (fs()); v.setSeam (pitch::SpliceReader::Seam::smart); v.setSegment (0.022); }
        for (auto& e : ear_) e.prepare ((int) (0.002 * fs()) + 8); gate_.seconds (fs(), 0.0007); gate2_.seconds (fs(), 0.0007); side_.seconds (fs(), 0.004); front_.seconds (fs(), 0.01); share_.seconds (fs(), 0.004);
    }
    void clear() noexcept override { bar_.reset(); for (auto& m : memory_) m.reset(); for (auto& v : voice_) { v.setBase (0.0); v.reset(); } for (auto& e : ear_) e.reset(); for (auto& d : dull_) d = 0.0; gate_.snap (0.0); gate2_.snap (0.0); side_.snap (0.0); front_.snap (1.0); share_.snap (picked (bank) >= 3 ? 1.0 : 0.0); last_ = -1; count_ = 0; dice_ = dsp::Noise (0x5120u); where_ = 0.0; dip_ = 1.0; room_ = picked (place); }
    void dials() noexcept override
    {
        bar_.setHz (sweepHz (notes, value (tempo), 0.6, 5.0) / 4.0); length_ = 0.08 + 0.092 * value (duty); accent_ = value (attack) / 5.0 - 1.0;
        to (wet_, std::pow (value (effect) / 7.0, 2.0)); to (dry_, std::pow (value (direct) / 7.0, 2.0)); to (level_, dsp::dbToGain (value (level)));
    }
    void beforeBlock (int n) noexcept override { followSong (bar_, notes, n); }
    void frame (double& l, double& r) noexcept override
    {
        const double at = kSlices * bar_.at(), turn = bar_.at(); bar_.advance(); const int i = std::min ((int) at, kSlices - 1), b = picked (bank), p = picked (pattern); const Slice s = slice (kCuts[b][p], i); const double since = at - i + s.since;
        const bool begins = i != last_ && s.loud > 0.0 && s.since == 0; last_ = i;
        const double open = s.loud > 0.0 && since < s.holds + length_ ? s.loud * (1.0 + accent_ * std::exp (-since / (accent_ > 0.0 ? 0.15 : 0.3))) : 0.0, gate = gate2_.next (gate_.next (open));
        // --- the tune: a slice sounds from the memory at its own speed
        memory_[0].push ((float) (l / kFullScaleVolts)); memory_[1].push ((float) (r / kFullScaleVolts)); const double tune = share_.next (b >= 3 ? 1.0 : 0.0); double a = l, c = r;
        if (tune > 1.0e-3)
        {
            if (--count_ <= 0) { count_ = 4; const double speed = b >= 3 ? std::exp2 (kTunes[b - 3][p][i] / 12.0) : 1.0; for (auto& v : voice_) v.setSpeed (speed); }
            const double y = kFullScaleVolts * voice_[0].next (memory_[0].newest()), z = linked() ? y : kFullScaleVolts * voice_[1].next (memory_[1].newest()); a += tune * (y - a); c += tune * (z - c);
        }
        a *= gate; c *= gate;
        // --- the place: -1 left, 1 right; for the last two also in front or behind
        if (picked (place) != room_) { dip_ -= 1.0 / (0.004 * fs()); if (dip_ <= 0.0) { dip_ = 0.0; room_ = picked (place); } } else dip_ = std::min (1.0, dip_ + 1.0 / (0.004 * fs()));
        const int mode = room_; double to = 0.0, ahead = 1.0;
        switch (mode)
        {
            case 1: to = (i / 2) % 2 == 0 ? -0.8 : 0.8; break;                                     // fixed: every slice has its side, the same in each bar
            case 2: if (begins) where_ = std::round (1.49 * dice_.next()); to = where_; break;
            case 3: if (begins) where_ = where_ > 0.0 ? -1.0 : 1.0; to = where_; break;
            case 4: to = std::sin (2.0 * kPi * turn); break;
            case 5: { const int q = (i / 2) % 4; to = q == 0 ? -1.0 : q == 2 ? 1.0 : 0.0; ahead = q == 1 ? 1.0 : q == 3 ? -1.0 : 0.3; break; }
            case 6: to = std::sin (4.0 * kPi * turn); ahead = std::cos (4.0 * kPi * turn); break;
            default: break;
        }
        const double x = side_.next (to), f = front_.next (ahead);
        if (mode > 0)
        {
            const double m = 0.5 * (a + c), q = 0.25 * kPi * (1.0 + x); double left = 1.4142 * std::cos (q) * m, right = 1.4142 * std::sin (q) * m;
            if (mode >= 5)
            {
                // The far ear hears later and duller, both hear less treble from behind.
                ear_[0].push (m); ear_[1].push (m); const double late = 0.00066 * fs(), dl = 1.0 + late * std::max (0.0, x), dr = 1.0 + late * std::max (0.0, -x); const double rear = std::max (0.0, -f), hl = 1.0 - 0.75 * std::max (0.0, x) - 0.2 * rear, hr = 1.0 - 0.75 * std::max (0.0, -x) - 0.2 * rear;
                const double u = ear_[0].read (dl), v = ear_[1].read (dr); dull_[0] += low_() * (u - dull_[0]); dull_[1] += low_() * (v - dull_[1]);
                left = (1.0 - 0.45 * std::max (0.0, x)) * (dull_[0] + hl * (1.0 - 0.65 * rear) * (u - dull_[0])); right = (1.0 - 0.45 * std::max (0.0, -x)) * (dull_[1] + hr * (1.0 - 0.65 * rear) * (v - dull_[1]));
            }
            a = left; c = right;
        }
        const double g = level_.next(), w = wet_.next() * dip_, d = dry_.next(); l = g * (d * l + w * a); r = g * (d * r + w * c);
    }
    double low_() const noexcept { return 1.0 - std::exp (-2.0 * kPi * 1800.0 / fs()); }
    Phase bar_; std::array<pitch::History, 2> memory_; std::array<pitch::SpliceReader, 2> voice_; std::array<dsp::DelayLine, 2> ear_; std::array<double, 2> dull_ {}; Lag gate_, gate2_, side_, front_, share_; Ramp wet_, dry_, level_; dsp::Noise dice_;
    double length_ = 0.5, accent_ = 0.0, where_ = 0.0, dip_ = 1.0; int last_ = -1, count_ = 0, room_ = 0;
};
} // namespace

void addBreadKnife (Registry& r)
{
    EffectInfo i;
    i.id = "modulation.bread-knife"; i.name = "Bread Knife"; i.method = Method::behavioural; i.reference = "BOSS SL-20 Slicer";
    i.note = "After the maker's manual: ten patterns in five banks, Attack, Duty, both levels, and every output mode. The original's fifty patterns are not documented, so all of them are ours; banks 4 and 5 give each slice a pitch, which makes a tune of a held chord. "
             "Tempo counts beats of four slices. The two 3D modes use our own shadow of a head. The loop recorder is left out; Level and Note are additions.";
    std::vector<std::string> bars; for (int n = 1; n <= kBars; ++n) bars.push_back (std::to_string (n));
    i.params = { choice ("pattern", "Pattern", std::move (bars), 0), choice ("bank", "Bank", { "1", "2", "3", "4 Octaves", "5 Harmonies" }, 0), hertz ("tempo", "Tempo", 0.6f, 5.0f, 2.0f, 0.55f, true), knob ("attack", "Attack", 7.0f), knob ("duty", "Duty", 4.0f),
                 knob ("effect", "Effect Level", 7.5f), knob ("direct", "Direct Level", 0.0f), choice ("place", "Output Mode", { "Mono", "Stereo Fixed", "Random", "Ping-Pong", "Auto", "3D Cross", "3D Panner" }, 0), decibels ("level", "Level", -12.0f, 12.0f, 2.0f), note() };
    addBlock<BreadKnife> (r, i);
}
} // namespace mr::modulation
