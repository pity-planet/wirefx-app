// The octave pedal of 2020 with two natures. Vintage turns a wave that sits on its own lowest point over once for every
// swing of the string, as the brown one of 1982 did, but asks a cleaner question about when. Poly cuts the sound into
// eight bands and lets each be read at half or double speed by heads of its own, which jump where the wave looks alike.
#include "PitchBlock.h"

namespace mr::pitch
{
namespace
{
// One band, kept for a tenth of a second.
class Strip
{
public:
    void prepare (int samples) { size_t n = 256; while ((int) n < samples) n <<= 1; data_.assign (2 * n, 0.0f); n_ = n; w_ = 0; }
    void reset() noexcept { std::fill (data_.begin(), data_.end(), 0.0f); w_ = 0; }
    void push (double x) noexcept { w_ = (w_ + 1) & (n_ - 1); data_[w_] = data_[w_ + n_] = (float) x; }
    const float* newest() const noexcept { return data_.data() + n_ + w_; }
    double read (double delay) const noexcept
    {
        const double d = std::max (delay, 1.0); const int i = (int) d; const double f = d - i; const float* p = newest() - i;
        const double a = p[1], b = p[0], c = p[-1], e = p[-2];
        return (((0.5 * (e - a) + 1.5 * (b - c)) * f + a - 2.5 * b + 2.0 * c - 0.5 * e) * f + 0.5 * (c - a)) * f + b;
    }
private:
    std::vector<float> data_ = std::vector<float> (512, 0.0f);
    size_t n_ = 256, w_ = 0;
};

// How a band is read: the shortest and longest jump, the length that is compared and the length of a change, milliseconds.
struct Manner { double least, most, compared, change; int coarse; };

// Two heads over one band. The one that plays runs away from the present or catches up with it; before it has gone too
// far the other sets down where the last few milliseconds look most like those under the first, and takes over.
class Heads
{
public:
    // `start` is the delay with which every band begins: a partial that two neighbours share comes out of both in step.
    void prepare (double fs, const Manner& m, double speed, double start) noexcept
    {
        const double k = 0.001 * fs;
        least_ = (int) (m.least * k); most_ = (int) (m.most * k); compared_ = (int) (m.compared * k); change_ = std::max (16, (int) (m.change * k));
        coarse_ = std::max (1, (int) std::lround (m.coarse * fs / 48000.0)); drift_ = 1.0 - speed; start_ = start * k + 2.0;
        // The head that plays at double speed must be further back than it travels while the other one leaves.
        if (drift_ < 0.0) { least_ = std::max (least_, change_ + 8); most_ = std::max (most_, 2 * least_); }
        reset();
    }
    void reset() noexcept { at_ = old_ = start_; left_ = 0; }
    // `below` is the band underneath: where it reads now is where a partial that both have should be read here as well.
    double next (const Strip& s, const Heads* below, const Strip* under) noexcept
    {
        double y = s.read (at_);
        if (left_ > 0)
        {
            const double t = (double) left_ / change_, g = t * t * (3.0 - 2.0 * t), other = s.read (old_);
            // Alike: the shares add up to one. Strangers: their powers do.
            y = (1.0 - g) * y + g * other;
            y *= 1.0 + strange_ * (1.0 / std::sqrt (g * g + (1.0 - g) * (1.0 - g)) - 1.0);
            old_ += drift_; --left_;
        }
        at_ += drift_;
        if (left_ == 0 && (drift_ > 0.0 ? at_ > most_ + 2.0 : at_ < change_ * -drift_ + 2.0))
        {
            const double jump = find (s, below, under);
            old_ = at_; at_ += drift_ > 0.0 ? -jump : jump; left_ = change_;
        }
        return y;
    }
    // A new note: what lies further back is another one, so nothing is compared. All bands do it at once and are in step again.
    void seat() noexcept
    {
        if (left_ <= change_ / 2) old_ = at_;
        at_ = start_; left_ = change_; strange_ = 1.0;
    }
    double meanDelay() const noexcept { return 0.5 * most_; }

private:
    // How much of one stretch lies in the other, 0 to 1. `own` is the energy of the first.
    float alike (const float* a, float own, const float* b, int step) const noexcept
    {
        float ab = 0.0f, bb = 1.0e-12f;
        for (int m = 0; m < compared_; m += step) { ab += a[-m] * b[-m]; bb += b[-m] * b[-m]; }
        return ab > 0.0f ? ab * ab / (bb * own) : 0.0f;
    }
    float energy (const float* a, int step) const noexcept { float e = 1.0e-12f; for (int m = 0; m < compared_; m += step) e += a[-m] * a[-m]; return e; }
    double find (const Strip& s, const Heads* below, const Strip* under) noexcept
    {
        const int here = std::max (1, (int) std::lround (at_)), way = drift_ > 0.0 ? 1 : -1; // towards the present, or away from it
        const float *a = s.newest() - here, *n = below != nullptr ? s.newest() - std::max (1, (int) std::lround (below->at_)) : a;
        const int most = drift_ > 0.0 ? std::min (most_, here - 1) : most_, wide = 3 * coarse_, close = std::max (1, coarse_ / 2);
        if (most < least_ || energy (a, wide) < 1.0e-10f / (float) wide) { strange_ = 0.0; return std::max (1, std::min (most, (least_ + most_) / 2)); }
        // A halved sound prefers long jumps, there are fewer of them; a doubled one short ones, it is late enough.
        const float lean = 0.06f * (float) way / (float) most_;
        // The neighbour counts for as much as the two bands hold the same: a partial on the border between them.
        const float same = below != nullptr ? alike (a, energy (a, wide), under->newest() - here, wide) : 0.0f, both = 2.0f * same * same;
        const auto score = [&] (int k, int step, float own, float next) { const float* b = a + way * k; const float v = alike (a, own, b, step); return below != nullptr ? v + both * alike (n, next, b, step) : v; };
        int best = least_; float top = -1.0f;
        { const float own = energy (a, wide), next = energy (n, wide); for (int k = least_; k <= most; k += coarse_) { const float v = score (k, wide, own, next) * (1.0f + lean * (float) k); if (v > top) { top = v; best = k; } } }
        const float own = energy (a, close), next = energy (n, close);
        const int from = std::max (least_, best - coarse_), to = std::min (most, best + coarse_); top = -1.0f;
        for (int k = from; k <= to; ++k) { const float v = score (k, close, own, next); if (v > top) { top = v; best = k; } }
        strange_ = std::clamp (1.0 - std::sqrt ((double) alike (a, own, a + way * best, close)), 0.0, 1.0);
        if (best <= least_ || best >= most) return best;
        const double l = score (best - 1, close, own, next), r = score (best + 1, close, own, next), bend = l - 2.0 * top + r;
        // Both ends of the comparison were rounded to whole samples; the rest of the place itself is kept.
        return best + (bend < -1.0e-12 ? std::clamp (0.5 * (l - r) / bend, -0.5, 0.5) : 0.0);
    }
    int least_ = 48, most_ = 480, compared_ = 480, change_ = 240, coarse_ = 4, left_ = 0;
    double drift_ = 0.5, start_ = 2.0, at_ = 2.0, old_ = 2.0, strange_ = 0.0;
};

// Two and two poles: both sides together are flat.
struct Split
{
    void set (double fs, double hz) noexcept { for (auto* f : { &a, &b, &c }) f->set (fs, hz, 0.7071); }
    void reset() noexcept { a.reset(); b.reset(); c.reset(); }
    void run (double x, double& low, double& high) noexcept { const auto o = a.process (x); low = b.process (o.low).low; high = c.process (o.high).high; }
    dsp::Svf a, b, c;
};

// Says when a string has swung once. The wave without its upper partials has to climb over a share of its last peak and to
// come down through zero, and it may not do so again before six tenths of the last swing have gone by.
class Swing
{
public:
    void prepare (double fs) noexcept { fs_ = fs; set (false); reset(); }
    void set (bool bass) noexcept
    {
        rumble_.set (fs_, bass ? 24.0 : 50.0, 0.7071);
        for (auto& f : dark_) f.set (fs_, bass ? 130.0 : 260.0, 0.6);
        shortest_ = fs_ / (bass ? 420.0 : 1300.0); longest_ = fs_ / (bass ? 26.0 : 60.0);
    }
    void reset() noexcept { rumble_.reset(); for (auto& f : dark_) f.reset(); peak_ = last_ = 0.0; ready_ = false; since_ = 0.0; period_ = 0.01 * fs_; }
    // True on the sample at which one swing ends.
    bool push (double x) noexcept
    {
        const double v = dark_[1].process (dark_[0].process (rumble_.process (x).high).low).low;
        peak_ *= 1.0 - 0.7 / (period_ + 0.004 * fs_);
        peak_ = std::max (peak_, v);
        since_ += 1.0;
        // A hump as high as the last peak is a swing of its own however soon it comes: a higher note has begun.
        if (v > 1.0e-5 && (v > 0.8 * peak_ || (v > 0.35 * peak_ && since_ > 0.6 * period_))) ready_ = true;
        const bool done = ready_ && v <= 0.0 && last_ > 0.0;
        last_ = v;
        if (! done) { if (since_ > longest_) period_ = std::min (period_, 0.25 * longest_); return false; }
        ready_ = false;
        const double measured = std::clamp (since_, shortest_, longest_);
        // A swing much longer than the last is a new note or a missed one: believed at once. A little shorter: followed.
        period_ += (measured > 1.5 * period_ || measured < 0.7 * period_ ? 1.0 : 0.3) * (measured - period_);
        since_ = 0.0;
        return true;
    }
    double hertz() const noexcept { return fs_ / period_; }
private:
    dsp::Svf rumble_, dark_[2];
    double fs_ = 48000.0, peak_ = 0.0, last_ = 0.0, since_ = 0.0, period_ = 480.0, shortest_ = 37.0, longest_ = 800.0;
    bool ready_ = false;
};

// A pick: the loudness of four milliseconds against that of the last sixty.
class Struck
{
public:
    void prepare (double fs) noexcept { quick_ = 1.0 - std::exp (-1.0 / (0.004 * fs)); slow_ = 1.0 - std::exp (-1.0 / (0.060 * fs)); rest_ = (int) (0.070 * fs); reset(); }
    void reset() noexcept { now_ = before_ = 0.0; wait_ = 0; }
    bool push (double x) noexcept
    {
        const double e = x * x;
        now_ += quick_ * (e - now_); before_ += slow_ * (e - before_);
        if (wait_ > 0) { --wait_; return false; }
        if (now_ < 1.0e-6 || now_ < 6.0 * before_) return false;
        wait_ = rest_; return true;
    }
private:
    double quick_ = 0.01, slow_ = 0.0003, now_ = 0.0, before_ = 0.0;
    int rest_ = 3360, wait_ = 0;
};

// The wave lifted until its lowest point stands on zero: only so does turning it over give a strong tone an octave below.
struct Stand
{
    void prepare (double fs) noexcept { slow = 1.0 - std::exp (-1.0 / (0.035 * fs)); quick = 1.0 - std::exp (-1.0 / (0.0004 * fs)); }
    void reset() noexcept { floor = 0.0; }
    double process (double x) noexcept { floor += (x < floor ? quick : slow) * (x - floor); return x - floor; }
    double slow = 0.001, quick = 0.1, floor = 0.0;
};

class UmberOctave : public PitchBlock
{
public:
    enum { pDirect, pUp, pDown, pDeep, pMode, pInstrument, pOutput, pLevel, count };
    using PitchBlock::PitchBlock;
    double tailSeconds() const noexcept override { return 0.35; }

    void reset() noexcept override
    {
        for (auto& s : strip_) s.reset();
        for (auto& h : down_) h.reset();
        for (auto& h : up_) h.reset();
        for (auto& s : split_) s.reset();
        for (auto& q : turn_) for (auto& t : q) t.reset();
        swing_.reset(); pick_.reset(); for (auto& s : stand_) s.reset();
        for (auto* f : { &roof_, &roofUp_, &range_[0], &range_[1], &soft_[0], &soft_[1], &soft_[2], &soft_[3] }) f->reset();
        for (auto& c : couple_) c.reset();
        for (auto& g : glide_) g.snap();
        one_ = two_ = 1.0; turnOne_ = turnTwo_ = 1.0; wait_ = 0; at_ = corner(); tune();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i), poly = glide_[gPoly].next(), deep = glide_[gDeep].next(), low = glide_[gDown].next(), high = glide_[gUp].next();
            const bool turned = swing_.push (x);
            if (turned) { one_ = -one_; if (one_ > 0.0) two_ = -two_; }
            if (--wait_ <= 0) { wait_ = 16; at_ += 0.06 * (corner() - at_); tune(); }

            const bool struck = pick_.push (x);
            // Split in the middle first, then each half again: 3, 1 and 5, 0 2 4 6.
            double band[kBands], half4[2], quarter[4];
            split_[3].run (roof_.process (x).low, half4[0], half4[1]);
            split_[1].run (half4[0], quarter[0], quarter[1]); split_[5].run (half4[1], quarter[2], quarter[3]);
            // What the other splits do to the phase is done to every quarter as well, or neighbours would not add up.
            for (size_t k = 0; k < 4; ++k) for (auto& t : turn_[k]) quarter[k] = t.process (quarter[k]);
            for (size_t k = 0; k < 4; ++k) split_[2 * k].run (quarter[k], band[2 * k], band[2 * k + 1]);
            double half = 0.0, twice = 0.0;
            for (size_t k = 0; k < kBands; ++k)
            {
                strip_[k].push (band[k]);
                if (struck) { down_[k].seat(); up_[k].seat(); }
                if (poly > 0.0 || low > 0.0) half += down_[k].next (strip_[k], k > 0 ? &down_[k - 1] : nullptr, k > 0 ? &strip_[k - 1] : nullptr);
                twice += up_[k].next (strip_[k], k > 0 ? &up_[k - 1] : nullptr, k > 0 ? &strip_[k - 1] : nullptr);
            }
            half = range_[1].process (range_[0].process (half).low).low;

            // Vintage: a switch that takes a quarter of a millisecond, then the round filters.
            turnOne_ += quick_ * (one_ - turnOne_); turnTwo_ += quick_ * (two_ - turnTwo_);
            const double first = couple_[0].high (soft_[1].process (soft_[0].process (turnOne_ * stand_[0].process (x)).low).low);
            const double second = couple_[1].high (soft_[3].process (soft_[2].process (turnTwo_ * stand_[1].process (first)).low).low);

            const double wet = 1.15 * high * roofUp_.process (twice).low + low * dsp::lerp (0.62 * first, 1.15 * half, poly) + (1.0 - poly) * 0.42 * deep * second;
            const double d = glide_[gDirect].next(), apart = glide_[gApart].next(), g = glide_[gLevel].next();
            // A plug in DIRECT OUT: the octaves alone from the first jack, the string from the second.
            b.left[i]  = (float) (g * ((1.0 - apart) * d * b.left[i] + wet));
            b.right[i] = (float) (g * (d * dsp::lerp (b.right[i], x, apart) + (1.0 - apart) * wet));
        }
        showVoiceDelay (isOn (pMode) ? down_[2].meanDelay() : 0.0);
    }

private:
    static constexpr size_t kBands = 8;
    enum { gDirect, gUp, gDown, gDeep, gPoly, gApart, gLevel, glides };
    // RANGE: what may sound an octave lower, as octaves above 55 Hz. All the way left only the lowest note is let through.
    double corner() const noexcept
    {
        const double k = 0.1 * value (pDeep), wide = std::log2 (100.0 / 55.0) + 5.6 * k, lowest = std::log2 (std::clamp (1.12 * swing_.hertz(), 30.0, 400.0) / 55.0);
        return k < 0.12 ? lowest + smoothStep (k / 0.12) * (std::max (wide, lowest) - lowest) : std::max (wide, lowest);
    }
    void tune() noexcept { const double hz = 0.5 * 55.0 * std::exp2 (at_); range_[0].set (fs(), hz, 0.5412); range_[1].set (fs(), hz, 1.3066); }
    void heads() noexcept
    {
        const bool bass = isOn (pInstrument);
        // Narrow enough that a band seldom holds more than two partials of a chord; jumps as long as their beat needs.
        constexpr Manner guitar[kBands] { { 6.0, 26.0, 22.0, 8.0, 10 }, { 4.5, 26.0, 20.0, 7.0, 8 }, { 3.5, 24.0, 18.0, 6.0, 6 }, { 2.5, 22.0, 15.0, 5.0, 4 }, { 2.0, 18.0, 12.0, 4.0, 3 }, { 1.2, 14.0, 9.0, 3.0, 2 }, { 0.8, 10.0, 7.0, 2.0, 1 }, { 0.6, 6.0, 4.0, 1.5, 1 } };
        constexpr Manner strings[kBands] { { 12.0, 48.0, 40.0, 11.0, 14 }, { 9.0, 46.0, 36.0, 10.0, 12 }, { 7.0, 40.0, 30.0, 8.0, 10 }, { 5.0, 34.0, 24.0, 7.0, 7 }, { 3.5, 28.0, 20.0, 5.0, 5 }, { 2.0, 20.0, 14.0, 4.0, 3 }, { 1.0, 12.0, 8.0, 2.5, 2 }, { 0.7, 7.0, 5.0, 2.0, 1 } };
        for (size_t k = 0; k < kBands; ++k) { const auto& m = bass ? strings[k] : guitar[k]; down_[k].prepare (fs(), m, 0.5, 0.0); up_[k].prepare (fs(), m, 2.0, 1.1 * (bass ? strings : guitar)[0].change); }
        constexpr double edges[2][kBands - 1] { { 115.0, 165.0, 235.0, 335.0, 480.0, 800.0, 1600.0 }, { 58.0, 82.0, 118.0, 170.0, 260.0, 480.0, 1100.0 } };
        for (size_t k = 0; k < kBands - 1; ++k) split_[k].set (fs(), edges[bass ? 1 : 0][k]);
        for (size_t k = 0; k < 4; ++k)
        {
            size_t n = 0; turn_[k][n++].allpass (fs(), edges[bass ? 1 : 0][k < 2 ? 5 : 1], 0.70711);
            for (size_t o = 0; o < 4; ++o) if (o != k) turn_[k][n++].allpass (fs(), edges[bass ? 1 : 0][2 * o], 0.70711);
        }
        roof_.set (fs(), bass ? 5000.0 : 6500.0, 0.7071); roofUp_.set (fs(), bass ? 6500.0 : 9000.0, 0.7071);
        swing_.set (bass);
        for (int k = 0; k < 2; ++k) { soft_[k].set (fs(), bass ? 330.0 : 480.0, k == 0 ? 0.55 : 0.8); soft_[k + 2].set (fs(), bass ? 170.0 : 250.0, k == 0 ? 0.55 : 0.8); }
    }
    void setUp (int) override
    {
        for (auto& s : strip_) s.prepare ((int) (0.13 * fs()));
        swing_.prepare (fs()); pick_.prepare (fs()); for (auto& s : stand_) s.prepare (fs());
        for (auto& c : couple_) c.set (fs(), 7.0);
        for (auto& g : glide_) g.prepare (fs(), 6.0);
        quick_ = 1.0 - std::exp (-1.0 / (0.00025 * fs()));
        heads();
    }
    void changed (int index) noexcept override
    {
        const bool poly = isOn (pMode);
        glide_[gDirect].set (0.1 * value (pDirect)); glide_[gUp].set (0.1 * value (pUp)); glide_[gDown].set (0.1 * value (pDown));
        glide_[gDeep].set (0.1 * value (pDeep)); glide_[gPoly].set (poly ? 1.0 : 0.0); glide_[gApart].set (isOn (pOutput) ? 1.0 : 0.0); glide_[gLevel].set (gain (pLevel));
        if (index == pInstrument) heads();
    }

    std::array<Strip, kBands> strip_;
    std::array<Heads, kBands> down_, up_;
    std::array<Split, kBands - 1> split_;
    std::array<std::array<dsp::Biquad, 4>, 4> turn_;
    Swing swing_;
    Struck pick_;
    std::array<Stand, 2> stand_;
    dsp::Svf roof_, roofUp_, range_[2], soft_[4];
    std::array<dsp::OnePole, 2> couple_;
    std::array<Glide, glides> glide_;
    double one_ = 1.0, two_ = 1.0, turnOne_ = 1.0, turnTwo_ = 1.0, quick_ = 0.1, at_ = 3.0;
    int wait_ = 0;
};
} // namespace

void addUmberOctave (Registry& r)
{
    EffectInfo i;
    i.id = "pitch.umber-octave";
    i.name = "Umber Octave";
    i.category = "Pitch";
    i.reference = "BOSS OC-5 Octave";
    i.method = Method::behavioural;
    i.note = "Both natures of the pedal behind one switch, with the controls of the owner's manual: in Vintage the fourth knob is the level two octaves below and the pedal follows one note at a time, in Poly it is the range that sounds an octave lower, at the far left the lowest note of a chord alone. "
             "The program inside is not published. Vintage follows the principle of the OC-2, a wave that stands on zero and is turned over at every swing, with a detector of our own; Poly reads eight bands with moving heads that jump where the wave looks alike. Corners, windows and the meaning of Guitar and Bass are ours. "
             "Output with a plug in Direct Out gives the octaves on the left and the string on the right. Level is an addition.";
    const auto level = [] (const char* id, const char* name, float def) { return knob (id, name, Unit::none, 0.0f, 10.0f, def); };
    i.params = {
        level ("direct", "Direct Level", 7.0f), level ("up1", "+1 Oct Level", 0.0f), level ("down1", "-1 Oct Level", 6.0f), level ("down2", "-2 Oct / Range", 6.0f),
        pick ("mode", "Vintage / Poly", { "Vintage", "Poly" }, 1), pick ("instrument", "Guitar / Bass", { "Guitar", "Bass" }, 0),
        pick ("output", "Output", { "Output", "Output + Direct Out" }, 0), knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.9f),
    };
    addBlock<UmberOctave> (r, i);
}
} // namespace mr::pitch
