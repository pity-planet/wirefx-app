// Long Memory: an echo that never forgets. Three minutes are kept together with a map of how
// loud every quarter of a second was. At the end of each echo length the machine decides
// whether the next repeat is the usual one or a fragment looked up in the map.
#include "Parts.h"

namespace mr::grain
{
namespace
{
class LongMemory : public EchoBlock
{
public:
    enum Param { amount, repeats, size, modify, spread, scan, modifier, manual, collect, hold, tone, width, level, note };
    enum Kind { steppedSpeed, stability, trimmer, smoothSpeed, filter, dropper };
    static constexpr double kMinutes = 180.0; // seconds
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (hold) ? kLongestTail : delay::loopTail (0.002 * timeMs (size, note), share (repeats)); }

private:
    static constexpr int kMap = 768;                     // quarter seconds
    struct Voice
    {
        double at = -1.0e9, old = 0.0, fade = 1.0;       // places in the memory
        double from = 0.0, to = 0.0;                     // the piece it repeats when a modifier bends it
        double gain = 0.0, target = 0.0;
    };

    void setup() override
    {
        const double fs = sampleRate();
        memory_.prepare (fs, kMinutes + 1.0, true);
        for (auto* g : { &back_, &wet_, &out_, &speed_ }) g->prepare (fs, 15.0);
        fadeStep_ = 1.0 / (0.007 * fs); soft_ = 1.0 - std::exp (-1.0 / (0.004 * fs)); quarter_ = 0.25 * fs;
    }
    void clear() noexcept override
    {
        memory_.reset(); dice_.reset(); map_.fill (0.0f); voice_ = {};
        for (auto& f : dull_) f.reset();
        for (auto& f : shape_) f.reset();
        for (auto& f : dark_) f.reset();
        left_ = 0.0; gate_ = 1.0; open_ = true; drop_ = 0; wow_ = 0.0; back2_ = {}; recalled_ = false; cell_ = -1;
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), n = 0.001 * timeMs (size, note) * fs;
        if (n != length_) { length_ = n; left_ = 0.0; early_ = true; }  // a new size starts a new repeat, without bending the pitch
        back_.to (share (repeats), now); wet_.to (1.15 * share (amount), now); out_.to (dsp::dbToGain (value (level)), now);
        x_ = 0.01 * value (modify); kind_ = choice (modifier);
        const double a = std::abs (x_);
        double speed = 1.0;
        constexpr double up[] { 1.0, 1.5, 2.0, 3.0, 4.0 }, down[] { 1.0, 0.75, 0.5, -0.5, -1.0, -2.0 };
        if (kind_ == steppedSpeed) speed = x_ >= 0.0 ? up[(size_t) std::lround (4.0 * a)] : down[(size_t) std::lround (5.0 * a)];
        if (kind_ == smoothSpeed) speed = x_ >= 0.0 ? 1.0 + a : 1.0 - 2.0 * a;
        speed_.to (speed, now);
        part_ = kind_ == trimmer ? std::exp2 (-5.0 * a) : 1.0;
        const bool bent = speed != 1.0 || part_ < 0.999;
        if (bent != bent_) { bent_ = bent; left_ = 0.0; }
        for (auto& f : shape_) f.set (fs, x_ < 0.0 ? 18000.0 * std::exp2 (-6.0 * a) : 25.0 * std::exp2 (6.5 * a), 1.2);
        for (auto& f : dark_) f.set (fs, 16000.0 * std::pow (1.0 - 0.9 * a, 1.6));
        for (auto& f : dull_) f.set (fs, value (tone));
        chance_ = share (scan); byHand_ = on (manual); keepsAll_ = on (collect); wide_ = share (width);
        constexpr double parts[] { 0.0, 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0, 8.0 };
        spread_ = parts[(size_t) std::lround (11.0 * share (spread))];
    }

    double loudness (double place, double span) const noexcept
    {
        float top = 0.0f;
        const auto first = (int64_t) (place / quarter_), last = std::min ((int64_t) ((place + span) / quarter_), first + 7);
        for (int64_t k = std::max<int64_t> (0, first); k <= last; ++k) top = std::max (top, map_[(size_t) (k % kMap)]);
        return top;
    }
    void go (Voice& v, double place) noexcept { if (v.fade >= 1.0) { v.old = v.at; v.fade = 0.0; } v.at = place; }
    void aim (Voice& v, double from) noexcept
    {
        v.from = x_ < 0.0 ? from + length_ * (1.0 - part_) : from; v.to = v.from + length_ * part_;
        const double start = bent_ && speed_.target() < 0.0 ? v.to - 1.0 : v.from;
        if (std::abs (v.at - start) > 1.0) go (v, start);               // the usual echo just runs on
    }
    void decide() noexcept
    {
        const double now = memory_.now() - memory_.margin(), usual = now - length_;
        const double cells = std::floor (std::min (usual, kMinutes * sampleRate() - 2.0 * length_) / length_); // whole repeats that lie further back
        double back = 0.0;
        if (byHand_) back = std::min (std::max (0.0, cells), std::round (chance_ * chance_ * kMinutes * sampleRate() / length_));
        else if (cells >= 2.0 && dice_.chance (chance_))
        {
            // Of a handful of places the loudest wins: silence is not worth remembering.
            double best = -1.0;
            for (int k = 0; k < 10; ++k)
            {
                const double b = 1.0 + std::floor (dice_.unit() * (cells - 1.0)), loud = loudness (usual - b * length_, length_) * (0.7 + 0.3 * dice_.unit());
                if (loud > best) { best = loud; back = b; }
            }
        }
        recalled_ = back > 0.0;
        aim (voice_[0], usual - back * length_);
        aim (voice_[1], usual - (back + spread_) * length_);
        voice_[0].target = 1.0; voice_[1].target = spread_ > 0.0 ? 0.75 : 0.0;
    }
    Pair play (Voice& v, double speed, double sway) noexcept
    {
        v.gain += soft_ * (v.target - v.gain);
        v.at += speed; v.old += speed;
        if (bent_ && v.fade >= 1.0)
        {
            if (v.at >= v.to) go (v, v.from); else if (v.at < v.from) go (v, v.to - 1.0);
        }
        Pair s;
        if (v.gain > 1.0e-5)
        {
            s = memory_.read (v.at - sway);
            if (v.fade < 1.0) s = blend (memory_.read (v.old - sway), s, rise (v.fade));
        }
        if (v.fade < 1.0) v.fade = std::min (1.0, v.fade + fadeStep_);
        return s * v.gain;
    }

    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), a = std::abs (x_);
        for (int i = 0; i < n; ++i)
        {
            const Pair in { l[i], r[i] };
            const bool frozen = on (hold);
            const Pair fresh = limit (in + back2_ * back_.next());
            memory_.record (fresh, ! frozen);
            if (! frozen)
            {
                const auto cell = (int64_t) (memory_.now() / quarter_);
                float& m = map_[(size_t) (cell % kMap)];
                if (cell != cell_) { cell_ = cell; m = 0.0f; }
                m = std::max (m, (float) fresh.peak());
            }
            // While the size is turned one repeat after the other is begun, each when the last one has been faded in.
            if ((left_ -= 1.0) <= 0.0 && ! (early_ && (voice_[0].fade < 1.0 || voice_[1].fade < 1.0))) { early_ = false; left_ += length_; if (left_ < 1.0) left_ = length_; decide(); }

            double sway = 0.0;
            if (kind_ == stability && a > 0.01)
            {
                wow_ += (x_ < 0.0 ? 0.45 : 1.9) / fs; if (wow_ >= 1.0) wow_ -= 1.0;
                sway = fs * a * (x_ < 0.0 ? 0.005 : 0.0011) * (1.0 + std::sin (2.0 * kPi * wow_)) + fs * a * 0.00012 * (1.0 + std::sin (2.0 * kPi * 8.0 * wow_));
            }
            const double speed = speed_.next(), still = std::min (1.0, 12.0 * std::abs (speed));
            const Pair first = play (voice_[0], speed, sway) * still, second = play (voice_[1], speed, sway) * still;
            Pair wet = panned (first, -0.45 * wide_ * (spread_ > 0.0 ? 1.0 : 0.0)) + panned (second, 0.85 * wide_);

            if (kind_ == filter && a > 0.01)
            {
                const auto p = shape_[0].process (wet.l), q = shape_[1].process (wet.r);
                wet = x_ < 0.0 ? Pair { p.low, q.low } : Pair { p.high, q.high };
            }
            if (kind_ == stability && a > 0.01)
                wet = Pair { dark_[0].low (wet.l), dark_[1].low (wet.r) } + Pair { 0.0008 * a * dice_.both(), 0.0008 * a * dice_.both() };
            if (kind_ == dropper && a > 0.01 && --drop_ <= 0)
            {
                open_ = ! open_;
                const double ms = open_ ? 30.0 + 700.0 * (1.0 - a) * (0.3 + dice_.unit()) : (x_ < 0.0 ? 80.0 + 250.0 * dice_.unit() : 10.0 + 60.0 * dice_.unit());
                drop_ = (int) (0.001 * ms * fs);
            }
            gate_ += soft_ * ((kind_ != dropper || a <= 0.01 || open_ ? 1.0 : 0.0) - gate_);
            wet = wet * gate_;
            wet = { dull_[0].low (wet.l), dull_[1].low (wet.r) };
            // Collect writes whatever is heard back into the memory. Otherwise recalled fragments are heard once.
            back2_ = keepsAll_ ? wet * 0.7 : wet * (recalled_ ? 0.0 : (spread_ > 0.0 ? 0.6 : 1.0));

            const Pair out = limit (wet * wet_.next());
            const double g = out_.next();
            l[i] = (float) (g * (in.l + out.l)); r[i] = (float) (g * (in.r + out.r));
        }
    }

    Memory<int16_t> memory_;
    std::array<float, kMap> map_ {};
    std::array<Voice, 2> voice_ {};
    std::array<dsp::OnePole, 2> dull_, dark_;
    std::array<dsp::Svf, 2> shape_;
    Dice dice_ { 0x6C078965u };
    bool early_ = false;
    Glide back_, wet_, out_, speed_;
    Pair back2_;
    double length_ = 0.0, left_ = 0.0, fadeStep_ = 0.01, soft_ = 0.01, quarter_ = 12000.0, x_ = 0.0, part_ = 1.0, chance_ = 0.0, spread_ = 0.0;
    double wide_ = 1.0, gate_ = 1.0, wow_ = 0.0;
    int64_t cell_ = -1;
    int kind_ = 0, drop_ = 0;
    bool bent_ = false, byHand_ = false, keepsAll_ = false, open_ = true, recalled_ = false;
};
} // namespace

void addLongMemory (Registry& r)
{
    EffectInfo i;
    i.id = "grain.longmemory"; i.name = "Long Memory";
    i.reference = "Chase Bliss Habit";
    i.note = "An echo with three minutes of memory that brings back fragments of what was played earlier, always in step with the echo. "
             "Our own design after the published controls; what the modifiers do on either side of the middle is our own choice.";
    i.params = {
        percentParam ("amount", "Echo Level", 65.0), percentParam ("repeats", "Repeats", 45.0), timeParam ("size", "Size", 50.0, 60000.0, 450.0, 0.25),
        percentParam ("modify", "Modify", -30.0, -100.0, 100.0), percentParam ("spread", "Spread", 45.0), percentParam ("scan", "Scan", 45.0),
        choiceParam ("modifier", "Modifier", { "Stepped Speed", "Stability", "Trimmer", "Smooth Speed", "Filter", "Dropper" }, 1),
        switchParam ("manual", "Scan by Hand", false), switchParam ("collect", "Collect", false), switchParam ("hold", "Hold", false),
        hertzParam ("tone", "Tone", 500.0, 20000.0, 9000.0, 0.35), percentParam ("width", "Width", 80.0), levelParam(), noteParam(),
    };
    addGrain<LongMemory> (r, i);
}
} // namespace mr::grain
