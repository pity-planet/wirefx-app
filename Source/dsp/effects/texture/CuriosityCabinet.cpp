// Seven small machines behind one selector, each built the way it works: a receiver that detects
// the envelope of a fading carrier, a recorder without bias, a reverb on a slow chip, a crusher, a
// transistor ladder, a record on a turning platter and a sampler that spits its slices back.
#include "Parts.h"

namespace mr::texture
{
namespace
{
struct Dials { double band = 0.5, move = 0.5, destruct = 0.5, vary = 0.5; }; // 0..1, already gliding
constexpr double kTurn = 2.0 * kPi;

struct Receiver // I and Q of a carrier, a neighbour station, noise; then the envelope, then automatic gain
{
    void prepare (double rate) noexcept { fs = rate; slow = pole (0.7, fs); follow = pole (7.0, fs); for (auto& f : tune) f.set (fs, 3000.0); block.set (fs, 60.0); clear(); }
    void clear() noexcept { noise = dsp::Noise (0x4CF5AD43u); fade = fadeIn = drift = driftIn = beat = 0.0; level = 1.0; for (auto& f : tune) f.reset(); block.reset(); }
    void process (double& l, double& r, const Dials& d) noexcept
    {
        fadeIn += slow * (0.5 + 3.0 * d.vary) * (noise.next() - fadeIn); fade += slow * (fadeIn - fade);
        driftIn += slow * (noise.next() - driftIn); drift += slow * (driftIn - drift);
        const double wave = std::clamp (0.5 + 1.9 * fade / std::sqrt (slow), 0.0, 1.0), off = std::clamp (3.4 * drift / std::sqrt (slow), -1.0, 1.0);
        const double carrier = 1.0 - d.destruct * (0.30 + 0.62 * wave), static_ = d.destruct * 0.16 * (0.3 + wave) * std::sqrt (fs / 48000.0);
        beat = wrap (beat + (500.0 + 2300.0 * d.vary + 900.0 * d.move * off) / fs);
        const double other = 0.10 * d.destruct * d.move * (0.4 + wave);
        const double x = tune[1].low (tune[0].low (0.5 * (l + r)));
        const double i = carrier + 1.5 * carrier * x + static_ * noise.next() + other * std::cos (kTurn * beat), q = static_ * noise.next() + other * std::sin (kTurn * beat);
        const double heard = std::sqrt (i * i + q * q);
        level += follow * (heard - level);
        l = r = 0.75 * block.high (heard) / std::max (level, 0.12);
    }
    double fs = 48000, slow = 0, follow = 0, fade = 0, fadeIn = 0, drift = 0, driftIn = 0, beat = 0, level = 1;
    dsp::Noise noise;
    std::array<dsp::OnePole, 2> tune;
    dsp::OnePole block;
};

struct Recorder // no bias: the tape ignores what is too soft and squashes what is too loud
{
    void prepare (double rate) { fs = rate; for (auto& d : line) d.prepare ((int) (0.05 * fs)); for (auto& o : over) o.setFactor (2); drift.prepare (fs); drift.setShape (dsp::Lfo::Shape::drift); tooth.prepare (fs); tooth.setRate (11.0); dice.prepare (fs); edge = pole (30.0, fs); clear(); }
    void clear() noexcept { for (auto& d : line) d.reset(); for (auto& o : over) o.reset(); drift.reset(); tooth.reset(); dice.clear(); gap = to = 0.0; left = 0; }
    void process (double& l, double& r, const Dials& d) noexcept
    {
        drift.setRate (0.4 + 4.0 * d.vary);
        const double late = fs * (0.012 + 0.0095 * d.move * drift.next() / (1.0 + 4.0 * d.vary) + 0.00012 * d.move * tooth.next()), dead = 0.004 + 0.05 * d.destruct * d.destruct, g = 1.5 + 6.0 * d.destruct;
        if (left > 0) { if (--left == 0) to = 0.0; } else if (dice.next (2.5 * d.destruct * d.destruct)) { left = (int) (fs * (0.02 + 0.12 * dice.unit())); to = 0.5 + 0.5 * dice.unit(); }
        gap += edge * (to - gap);
        const double back = 0.27 / soft (0.25 * g);
        std::array<double*, 2> io { &l, &r };
        for (size_t s = 0; s < 2; ++s)
        {
            line[s].push (back * over[s].process (*io[s], [&] (double v) noexcept { return soft (g * (v - dead * soft (v / dead))); }));
            *io[s] = (1.0 - gap) * line[s].read (late);
        }
    }
    double fs = 48000, gap = 0, to = 0, edge = 0; int left = 0;
    std::array<dsp::DelayLine, 2> line; std::array<dsp::Oversampler, 2> over; dsp::Lfo drift, tooth; Dice dice { 0xF1BBCDCBu };
};

struct SlowChip // one ring of all-passes and delays, run at a few kilohertz with few bits
{
    void prepare (double rate) { fs = rate; for (auto& d : ring) d.prepare (4096); wave.prepare (fs); wave.setRate (0.7); clear(); }
    void clear() noexcept { for (auto& d : ring) d.reset(); clock = back = a = b = oldA = oldB = in = 0.0; wave.reset(); }
    void process (double& l, double& r, const Dials& d) noexcept
    {
        in += 0.4 * (0.5 * (l + r) - in);
        const double w = wave.next(), rate = between (16000.0, 5000.0, d.destruct);
        clock += std::min (1.0, rate / fs);
        if (clock >= 1.0)
        {
            clock -= 1.0;
            const double steps = std::exp2 (11.0 - 5.0 * d.destruct), keep = 0.45 + 0.5 * d.vary;
            constexpr std::array<double, 6> size { 142, 379, 1557, 277, 908, 1327 };
            double x = std::floor ((0.7 * in + keep * back) * steps + 0.5) / steps;
            for (size_t i = 0; i < 6; ++i)
            {
                const double late = size[i] * (0.6 + 0.6 * (1.0 - 0.5 * d.destruct)) + 14.0 * d.move * (1.0 + w * (i & 1 ? 1.0 : -1.0));
                const double y = ring[i].read (late);
                if (i == 2 || i == 5) { ring[i].push (x); x = y; if (i == 2) { oldA = a; a = y; } else { oldB = b; b = y; } }
                else { const double v = x - 0.6 * y; ring[i].push (v); x = y + 0.6 * v; }
            }
            back = 0.98 * soft (x);
        }
        l = 1.3 * (oldA + (a - oldA) * clock); r = 1.3 * (oldB + (b - oldB) * clock);
    }
    double fs = 48000, clock = 0, back = 0, a = 0, b = 0, oldA = 0, oldB = 0, in = 0;
    std::array<dsp::DelayLine, 6> ring; dsp::Lfo wave;
};

struct Crusher
{
    void prepare (double rate) noexcept { fs = rate; wave.prepare (fs); wave.setRate (0.9); ear.prepare (fs); ear.set (4.0, 160.0); clear(); }
    void clear() noexcept { clock = a = b = 0.0; wave.reset(); ear.reset(); }
    void process (double& l, double& r, const Dials& d) noexcept
    {
        const double e = std::min (1.0, 3.0 * ear.process (std::max (std::abs (l), std::abs (r))));
        clock += std::min (1.0, between (22000.0, 900.0, d.vary) * std::exp2 (d.move * (1.1 * wave.next() + 1.5 * (e - 0.5))) / fs);
        if (clock >= 1.0) { clock -= std::floor (clock); const double steps = 0.5 * std::exp2 (10.0 - 8.2 * d.destruct); a = std::floor (l * 1.6 * steps + 0.5) / steps / 1.6; b = std::floor (r * 1.6 * steps + 0.5) / steps / 1.6; }
        l = a; r = b;
    }
    double fs = 48000, clock = 0, a = 0, b = 0; dsp::Lfo wave; dsp::Envelope ear;
};

struct Ladder
{
    void prepare (double rate) noexcept { fs = rate; for (auto& o : over) o.setFactor (2); wave.prepare (fs); ear.prepare (fs); ear.set (3.0, 220.0); clear(); }
    void clear() noexcept { for (auto& o : over) o.reset(); cap = {}; wave.reset(); ear.reset(); }
    void process (double& l, double& r, const Dials& d) noexcept
    {
        wave.setRate (0.2 + 3.0 * d.move);
        const double e = std::min (1.0, 3.2 * ear.process (std::max (std::abs (l), std::abs (r))));
        const double hz = std::min (9000.0, between (140.0, 3200.0, d.band) * std::exp2 (d.move * (1.0 * wave.next() + 2.4 * e))), g = 1.0 - std::exp (-kTurn * hz / (2.0 * fs));
        const double k = 3.7 * d.vary, push = 1.0 + 9.0 * d.destruct, back = (1.0 + 0.55 * k) * 0.25 / soft (0.25 * push);
        std::array<double*, 2> io { &l, &r };
        for (size_t s = 0; s < 2; ++s)
            *io[s] = back * over[s].process (*io[s], [&, s] (double v) noexcept
            {
                auto& c = cap[s];
                double x = soft (push * v - k * c[3]);
                for (auto& y : c) { y += g * (x - y); x = y; }
                return c[3];
            });
    }
    double fs = 48000; std::array<dsp::Oversampler, 2> over; std::array<std::array<double, 4>, 2> cap {}; dsp::Lfo wave; dsp::Envelope ear;
};

struct Platter // everything hangs on one angle: the bend, the scratch, the dirt
{
    void prepare (double rate) { fs = rate; for (auto& d : line) d.prepare ((int) (0.06 * fs)); dice.prepare (fs); for (auto& t : tick) t.set (fs, 2500.0, 1.5); clear(); }
    void clear() noexcept { for (auto& d : line) d.reset(); for (auto& t : tick) t.reset(); dice.clear(); angle = 0.0; }
    void process (double& l, double& r, const Dials& d) noexcept
    {
        const double hz = between (0.27, 1.3, d.vary);
        angle += hz / fs; bool scratch = false; if (angle >= 1.0) { angle -= 1.0; scratch = true; }
        const double bend = (0.62 * std::sin (kTurn * angle) + 0.22 * std::sin (2.0 * kTurn * angle + 1.0) + 0.16 * std::sin (3.0 * kTurn * angle + 2.0)) * 0.045 * d.move * d.move / (kTurn * hz);
        const double late = 1.0 + fs * (0.0155 + std::clamp (bend, -0.015, 0.015)), scale = fs / (kPi * 2500.0);
        double a = 0.0, b = 0.0;
        if (dice.next (3.0 + 45.0 * d.destruct)) { const double u = dice.unit(), v = 0.45 * d.destruct * (0.08 + u * u * u) * scale * (dice.both() < 0.0 ? -1.0 : 1.0), p = dice.unit(); a = 2.0 * v * p; b = 2.0 * v * (1.0 - p); }
        if (scratch) { a += 0.6 * d.destruct * scale; b += 0.5 * d.destruct * scale; }
        line[0].push (l); line[1].push (r);
        l = 1.05 * soft (line[0].read (late)) + tick[0].process (a).band; r = 1.05 * soft (line[1].read (late + 0.0002 * fs)) + tick[1].process (b).band;
    }
    double fs = 48000, angle = 0; std::array<dsp::DelayLine, 2> line; std::array<dsp::Svf, 2> tick; Dice dice { 0x5851F42Du };
};

struct Spitter // slices of what was just played, at other pitches, as loud as the player is now
{
    struct Slice { double at = 0, step = 0, pos = 0, length = 0, left = 0, right = 0; };
    void prepare (double rate) { fs = rate; line.prepare ((int) (2.2 * fs)); dice.prepare (fs); ear.prepare (fs); ear.set (3.0, 260.0); clear(); }
    void clear() noexcept { line.reset(); dice.clear(); ear.reset(); for (auto& s : slice) s = {}; wait = 0.0; }
    void process (double& l, double& r, const Dials& d) noexcept
    {
        const double e = std::min (1.0, 5.0 * ear.process (std::max (std::abs (l), std::abs (r))));
        line.push (0.5 * (l + r));
        if ((wait -= 1.0) <= 0.0)
        {
            const double each = between (0.42, 0.055, d.vary); wait = fs * each * (0.7 + 0.6 * dice.unit());
            for (auto& s : slice) if (s.length <= 0.0)
            {
                constexpr std::array<double, 7> ratio { 1.0, 2.0, 0.5, 1.4983, -1.0, 0.7492, -2.0 };
                s.step = ratio[(size_t) std::min (6.0, 7.0 * d.move * dice.unit())];
                s.length = fs * each * (0.8 + 1.2 * (1.0 - 0.6 * d.destruct) * dice.unit()); s.pos = 0.0;
                s.at = 4.0 + std::max (0.0, s.step - 1.0) * s.length + dice.unit() * (0.02 + 0.5 * d.destruct) * fs;
                const double p = 0.5 + 0.45 * dice.both(); s.left = std::sqrt (1.0 - p); s.right = std::sqrt (p);
                break;
            }
        }
        double a = 0.0, b = 0.0;
        for (auto& s : slice) if (s.length > 0.0)
        {
            const double edge = std::min (s.pos, s.length - s.pos) / (0.006 * fs), w = std::clamp (edge, 0.0, 1.0) * line.read (s.at);
            a += s.left * w; b += s.right * w; s.at += 1.0 - s.step; if ((s.pos += 1.0) >= s.length) s.length = 0.0;
        }
        l = 1.1 * e * a; r = 1.1 * e * b;
    }
    double fs = 48000, wait = 0; dsp::DelayLine line; std::array<Slice, 6> slice {}; Dice dice { 0x14057B7Eu }; dsp::Envelope ear;
};

class CuriosityCabinet : public EchoBlock
{
public:
    enum Param { engine, bandwidth, modulation, filter, destruct, vary, mix, level };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return choice (engine) == 2 ? 6.0 : 0.5; }

private:
    static constexpr size_t kEngines = 7;

    void setup() override
    {
        const double fs = sampleRate();
        radio_.prepare (fs); tape_.prepare (fs); chip_.prepare (fs); crush_.prepare (fs); ladder_.prepare (fs); vinyl_.prepare (fs); glitch_.prepare (fs);
        for (auto& g : gain_) g.prepare (fs, 9.0);
        for (auto* g : { &band_, &move_, &destruct_, &vary_, &dry_, &wet_, &out_, &low_, &high_ }) g->prepare (fs, 25.0);
    }
    void clear() noexcept override
    {
        radio_.clear(); tape_.clear(); chip_.clear(); crush_.clear(); ladder_.clear(); vinyl_.clear(); glitch_.clear();
        for (auto& s : hp_) s.reset(); for (auto& s : lp_) s.reset(); count_ = 0;
    }
    void update (bool now) noexcept override
    {
        const double b = share (bandwidth), f = 0.01 * value (filter), m = share (mix);
        for (size_t i = 0; i < kEngines; ++i) gain_[i].to ((int) i == choice (engine) ? 1.0 : 0.0, now);
        band_.to (b, now); move_.to (share (modulation), now); destruct_.to (share (destruct), now); vary_.to (share (vary), now);
        dry_.to (std::cos (0.5 * kPi * m), now); wet_.to (std::sin (0.5 * kPi * m), now); out_.to (dsp::dbToGain (value (level)), now);
        // Bandwidth closes in from both sides; the ladder has its own use for that dial. Filter takes one side only.
        const double w = choice (engine) == 4 ? 1.0 : b;
        low_.to (std::log2 (std::max (between (520.0, 25.0, w), f > 0.0 ? between (25.0, 2500.0, f) : 0.0)), now);
        high_.to (std::log2 (std::min (between (1900.0, 18000.0, w), f < 0.0 ? between (18000.0, 350.0, -f) : 18000.0)), now);
        if (now) edges();
    }
    void edges() noexcept { for (auto& s : hp_) s.set (sampleRate(), std::exp2 (low_.value()), 0.8); for (auto& s : lp_) s.set (sampleRate(), std::exp2 (high_.value()), 0.8); }
    template <typename Engine>
    void add (size_t i, Engine& e, double l, double r, const Dials& d, double& a, double& b) noexcept
    {
        const bool silent = gain_[i].value() <= 0.0;
        if (silent && gain_[i].target() <= 0.0) return;
        if (silent) e.clear(); // it starts from nothing
        const double g = gain_[i].next();
        e.process (l, r, d); a += g * l; b += g * r;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        for (int i = 0; i < n; ++i)
        {
            for (auto* g : { &band_, &move_, &destruct_, &vary_, &dry_, &wet_, &out_, &low_, &high_ }) g->next();
            if ((++count_ & 15) == 0 && (low_.moving() || high_.moving())) edges();
            const Dials d { band_.value(), move_.value(), destruct_.value(), vary_.value() };
            const double x = l[i], y = r[i]; double a = 0.0, b = 0.0;
            add (0, radio_, x, y, d, a, b); add (1, tape_, x, y, d, a, b); add (2, chip_, x, y, d, a, b); add (3, crush_, x, y, d, a, b);
            add (4, ladder_, x, y, d, a, b); add (5, vinyl_, x, y, d, a, b); add (6, glitch_, x, y, d, a, b);
            a = lp_[0].process (hp_[0].process (a).high).low; b = lp_[1].process (hp_[1].process (b).high).low;
            l[i] = (float) (out_.value() * (dry_.value() * x + wet_.value() * a)); r[i] = (float) (out_.value() * (dry_.value() * y + wet_.value() * b));
        }
    }

    Receiver radio_; Recorder tape_; SlowChip chip_; Crusher crush_; Ladder ladder_; Platter vinyl_; Spitter glitch_;
    std::array<Glide, kEngines> gain_;
    Glide band_, move_, destruct_, vary_, dry_, wet_, out_, low_, high_;
    std::array<dsp::Svf, 2> hp_, lp_;
    unsigned count_ = 0;
};
} // namespace

void addCuriosityCabinet (Registry& r)
{
    EffectInfo i;
    i.id = "texture.curiosity-cabinet"; i.name = "Curiosity Cabinet"; i.reference = "Source Audio Artifakt";
    i.note = "Seven lo-fi machines on one selector, each with an engine of its own. Our own design after the published list of engines; what each dial does inside an engine is our choice.";
    i.params = { choiceParam ("engine", "Engine", { "Radio", "Tape", "Slow Reverb", "Crush", "Ladder", "Vinyl", "Glitch" }, 0), percentParam ("bandwidth", "Bandwidth", 35.0), percentParam ("modulation", "Modulation", 55.0),
        percentParam ("filter", "Filter", 0.0, -100.0, 100.0), percentParam ("destruct", "Destruct", 60.0), percentParam ("vary", "Vary", 45.0), percentParam ("mix", "Mix", 100.0), decibelParam ("level", "Level", -24.0, 12.0, 0.0) };
    addBlock<CuriosityCabinet> (r, i);
}
} // namespace mr::texture
