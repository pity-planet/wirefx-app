// Plays the notes of a guitar on a keyboard full of tapes.
//
// The notes are found in the chord; each one gets a tape of its own. A tape here is a wave with a fixed colour,
// a player's vibrato that was recorded with it, air, and a machine that never runs quite evenly. No
// recording is in here: every colour is a list of partials drawn after the instrument it is named for.
#include "BlockTools.h"
#include "ChordFinder.h"

namespace mr::pitch
{
namespace
{
constexpr int kTapes = 9, kLength = 1024, kOctaves = 8;

// What one tape is made of. Bodies: up to three broad resonances the partials pass; `odd` takes the even partials away.
struct Body { double hertz, width, gain; };
struct Tape
{
    const char* name; double slope, odd; Body bodies[3]; double octave;                   // dB per octave of the partials; share of the voice an octave below
    int players; double apart, vibrato, depth, shake, air, scoop, attack, top;            // how many, cents apart, Hz, cents, loudness that shakes along, breath, cents under at the start, seconds, Hz
};
constexpr Tape kTape[kTapes] {
    { "Orchestra",  -7.0, 0.0, { { 500, 1.2, 4 }, { 1500, 1.0, 3 }, { 0, 1, 0 } },     0.55, 3, 11, 5.1, 9,  0.05, 0.010, -12, 0.11, 6000 },
    { "Cello",      -7.5, 0.1, { { 250, 0.6, 6 }, { 700, 0.7, 5 }, { 2300, 0.8, 4 } }, 0.0,  1, 0,  5.4, 24, 0.10, 0.012, -25, 0.08, 5000 },
    { "Strings",    -5.5, 0.0, { { 450, 0.6, 3 }, { 1200, 0.9, 4 }, { 3000, 0.9, 5 } }, 0.0, 3, 14, 5.7, 14, 0.06, 0.012, -10, 0.12, 8000 },
    { "Flute",     -17.0, 0.0, { { 800, 0.9, 5 }, { 0, 1, 0 }, { 0, 1, 0 } },          0.0,  1, 0,  4.9, 7,  0.22, 0.060, -18, 0.05, 4500 },
    { "Clarinet",   -9.0, 0.9, { { 1500, 0.8, 5 }, { 3700, 0.7, 3 }, { 0, 1, 0 } },    0.0,  1, 0,  4.2, 3,  0.03, 0.012, -8,  0.04, 5000 },
    { "Saxophone",  -6.5, 0.0, { { 550, 0.7, 7 }, { 1350, 0.6, 7 }, { 2900, 0.7, 5 } }, 0.0, 1, 0,  5.2, 16, 0.12, 0.030, -45, 0.04, 6000 },
    { "Brass",      -5.0, 0.0, { { 1100, 1.0, 5 }, { 2300, 0.9, 4 }, { 0, 1, 0 } },    0.0,  2, 7,  5.0, 5,  0.04, 0.006, -30, 0.05, 7000 },
    { "Low choir",  -9.0, 0.0, { { 600, 0.45, 9 }, { 1040, 0.4, 8 }, { 2600, 0.5, 6 } }, 0.75, 4, 18, 4.8, 18, 0.08, 0.022, -20, 0.14, 4500 },
    { "High choir", -8.5, 0.0, { { 800, 0.45, 9 }, { 1150, 0.4, 8 }, { 2900, 0.5, 8 } }, 0.0, 4, 20, 5.3, 22, 0.08, 0.026, -16, 0.15, 6000 } };

// The colours, one wave for each octave of notes, so that no partial folds and the bodies stay where they are.
class Library
{
public:
    static const Library& shared() { static const Library l; return l; }                  // built once, call it from prepare()
    const float* wave (int tape, double hertz) const noexcept { const int o = std::clamp ((int) std::floor (std::log2 (hertz / kLowest) + 0.5), 0, kOctaves - 1); return data_.data() + (size_t) ((tape * kOctaves + o) * (kLength + 1)); }
private:
    static constexpr double kLowest = 41.2;
    Library() : data_ ((size_t) (kTapes * kOctaves * (kLength + 1)))
    {
        for (int t = 0; t < kTapes; ++t) for (int o = 0; o < kOctaves; ++o)
        {
            const Tape& tape = kTape[t]; const double hz = kLowest * std::exp2 ((double) o); float* w = data_.data() + (size_t) ((t * kOctaves + o) * (kLength + 1)); std::array<double, kLength> y {}; double sum = 0.0;
            // The wave serves notes up to 1.42 times its own: nothing beyond 9 kHz then, which is all a tape of this kind has anyway.
            for (int h = 1; h <= 200 && h * hz * 1.42 < 9000.0; ++h)
            {
                const double f = h * hz; double db = tape.slope * std::log2 ((double) h) - 12.0 * std::max (0.0, std::log2 (f / tape.top)); if (h % 2 == 0) db -= 34.0 * tape.odd * std::exp (-0.12 * h);
                for (const auto& b : tape.bodies) if (b.hertz > 0.0) { const double d = std::log2 (f / b.hertz) / b.width; db += b.gain * std::exp (-d * d); }
                const double a = std::pow (10.0, db / 20.0), turn = 2.399963 * h * h; sum += a * a;
                for (int n = 0; n < kLength; ++n) y[(size_t) n] += a * std::sin (2.0 * kPi * h * n / kLength + turn);
            }
            const double g = 0.7 / std::sqrt (std::max (sum, 1.0e-9)); for (int n = 0; n <= kLength; ++n) w[n] = (float) (g * y[(size_t) (n % kLength)]);
        }
    }
    std::vector<float> data_;
};

class NineTapes : public PitchBlock
{
public:
    enum Param { dry, effect, attack, sustain, preset, wow, level };
    using PitchBlock::PitchBlock;
    double tailSeconds() const noexcept override { return 0.3 + 0.12 * std::pow (45.0, value (sustain) / 10.0) * 7.0; }
    void reset() noexcept override
    {
        finder_.reset(); for (auto& v : voices_) v = {}; for (auto* g : { &dry_, &wet_, &level_ }) g->snap(); noise_ = dsp::Noise (0x4D3Eu); motor_ = drift_ = drag_ = 0.0; tape_ = whole (preset); swap_ = 1.0; top_.reset(); bottom_.reset(); sweep_.reset(); loud_ = 0.0; count_ = 0;
        aimTops();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            if (finder_.push (x)) listen();
            if (whole (preset) != tape_) { swap_ -= edge_; if (swap_ <= 0.0) { swap_ = 0.0; tape_ = whole (preset); aimTops(); } } else swap_ = std::min (1.0, swap_ + edge_);
            if (count_ == 0) steer();
            if (++count_ == kStep) count_ = 0;
            const Tape& t = kTape[tape_]; double y = 0.0;
            for (auto& v : voices_)
            {
                if (! v.used) continue;
                v.now += (v.goal > v.now ? v.up : fall_) * (v.goal - v.now);
                if (v.goal == 0.0 && v.now < 1.0e-5) { v = {}; continue; }
                double s = 0.0;
                for (int k = 0; k < t.players; ++k) s += read (v.wave, v.phase[(size_t) k], v.step[(size_t) k]);
                if (t.octave > 0.0) s = (1.0 - 0.45 * t.octave) * s + t.octave * t.players * 0.8 * read (v.under, v.phase[4], v.step[4]);
                y += v.now * v.shake * (s * together_ + t.air * v.air);
            }
            if (tape_ == 6) y = brass (y);
            // The head and the tape: a band from 60 Hz to what the tape has, and a soft top.
            y = bottom_.high (top_.process (y)); y = std::abs (y) < 0.5 ? y : std::copysign (0.5 + 0.4 * std::tanh ((std::abs (y) - 0.5) / 0.4), y);
            const double d = dry_.next(), w = wet_.next() * swap_, g = level_.next();
            b.left[i] = (float) (g * (d * b.left[i] + w * y)); b.right[i] = (float) (g * (d * b.right[i] + w * y));
        }
        showVoiceDelay (0.035 * fs());
    }
private:
    static constexpr int kStep = 16;
    struct Voice
    {
        bool used = false; int slot = -1, born = -1; double hertz = 110.0, goal = 0.0, now = 0.0, up = 0.001, age = 0.0, turn = 0.0, shake = 1.0, air = 0.0;
        std::array<double, 5> phase { 0.0, 0.31, 0.67, 0.14, 0.5 }, step {}; const float *wave = nullptr, *under = nullptr;
    };
    static double read (const float* w, double& phase, double step) noexcept
    {
        const double p = phase * kLength; const int k = (int) p; const float f = (float) (p - k); phase += step; if (phase >= 1.0) phase -= 1.0;
        return w[k] + f * (w[k + 1] - w[k]);
    }
    void listen() noexcept
    {
        const auto& notes = finder_.notes(); loud_ = finder_.level();
        for (auto& v : voices_) if (v.slot >= 0 && (! notes[(size_t) v.slot].on || notes[(size_t) v.slot].born != v.born)) { v.slot = -1; v.goal = 0.0; }
        for (int k = 0; k < ChordFinder::kSlots; ++k)
        {
            const auto& n = notes[(size_t) k]; if (! n.on || n.hertz > 1500.0) continue;
            Voice* mine = nullptr; for (auto& v : voices_) if (v.slot == k) mine = &v;
            if (mine == nullptr)
            {
                // The same note struck again takes its tape over, otherwise the quietest one goes.
                for (auto& v : voices_) if (v.used && v.slot < 0 && std::abs (std::log2 (v.hertz / n.hertz)) < 0.04) mine = &v;
                if (mine == nullptr) for (auto& v : voices_) if (! v.used) { mine = &v; break; }
                if (mine == nullptr) { mine = &voices_[0]; for (auto& v : voices_) if (v.slot < 0 && v.now < mine->now) mine = &v; }
                const double was = mine->used ? mine->now : 0.0; const auto phase = mine->phase; *mine = {}; mine->phase = phase; mine->used = true; mine->now = was; mine->slot = k; mine->born = n.born; mine->hertz = n.hertz; mine->turn = 0.13 * k; count_ = 0;                  // its wave is looked up at once
            }
            mine->hertz += 0.5 * (n.hertz - mine->hertz);
            // A tape has one loudness; how hard the string was struck shows a little, as in the original's volume.
            const double level = std::pow (std::max (loud_ * n.share, 1.0e-6) / 0.1, 0.45) * 0.24; mine->goal = loud_ > 1.5e-3 ? std::min (level, 0.42) : 0.0;
        }
    }
    // Everything slow: vibrato, the run of the machine, the breath.
    void steer() noexcept
    {
        const Tape& t = kTape[tape_]; const double dt = kStep / fs(), w = value (wow) / 10.0;
        motor_ += 0.9 * dt; motor_ -= std::floor (motor_); drift_ += dt * 1.3 * (noise_.next() * 12.0 - drift_); drag_ += dt * 40.0 * (noise_.next() * 6.0 - drag_);
        const double run = w * (5.0 * std::sin (2.0 * kPi * motor_) + 6.0 * drift_ + 2.2 * drag_);          // cents
        fall_ = 1.0 - std::exp (-1.0 / (0.12 * std::pow (45.0, value (sustain) / 10.0) * (tape_ == 6 ? 0.25 : 1.0) * fs())); together_ = 1.0 / std::sqrt ((double) t.players);
        for (auto& v : voices_)
        {
            if (! v.used) continue;
            v.age += dt; v.turn += t.vibrato * dt; v.turn -= std::floor (v.turn);
            // The player begins below the note and starts to shake when it stands.
            const double shake = std::sin (2.0 * kPi * v.turn), in = 1.0 - std::exp (-v.age / 0.35), cents = run + in * t.depth * shake + t.scoop * std::exp (-v.age / 0.045), base = v.hertz * std::exp2 (cents / 1200.0) / fs();
            for (int k = 0; k < t.players; ++k) v.step[(size_t) k] = std::min (0.45, base * (1.0 + 0.00057779 * t.apart * (k - 0.5 * (t.players - 1)) + 0.0004 * in * k * std::sin (2.0 * kPi * (v.turn * 0.83 + 0.27 * k))));
            v.step[4] = 0.5 * base; v.wave = shelf_->wave (tape_, v.hertz); v.under = shelf_->wave (tape_, 0.5 * v.hertz);
            v.shake = 1.0 + in * t.shake * shake; v.air = noise_.next() * 0.5 + 0.5 * v.air;
            const double slow = tape_ == 6 ? 0.012 : t.attack * 0.35 * std::pow (30.0, value (attack) / 10.0); v.up = 1.0 - std::exp (-1.0 / (slow * fs()));
        }
        if (tape_ == 6)
        {
            // Brass: Attack is how quickly it gets bright, Sustain how much the lips buzz at the start.
            double youngest = 9.0, most = 0.0; for (const auto& v : voices_) if (v.used && v.goal > 0.0) { youngest = std::min (youngest, v.age); most = std::max (most, v.now); }
            const double rise = 0.02 * std::pow (40.0, value (attack) / 10.0), open = 1.0 - std::exp (-youngest / rise); bright_ += 0.05 * ((most > 0.0 ? open : 0.0) - bright_);
            sweep_.set (fs(), 350.0 * std::exp2 (4.2 * bright_), 0.9); buzz_ = 0.9 * value (sustain) / 10.0 * std::exp (-youngest / 0.07);
        }
    }
    double brass (double y) noexcept { lip_ += 62.0 / fs(); lip_ -= std::floor (lip_); return sweep_.process (y * (1.0 + buzz_ * (lip_ < 0.4 ? 1.0 : -0.6))).low; }
    void aimTops() noexcept { top_.lowpass (fs(), std::min (kTape[tape_].top * 1.25, 0.45 * fs()), 0.65); }
    void setUp (int) override
    {
        finder_.prepare (fs()); shelf_ = &Library::shared(); bottom_.set (fs(), 60.0); edge_ = 1.0 / (0.006 * fs()); for (auto* g : { &dry_, &wet_, &level_ }) g->prepare (fs(), 12.0); tape_ = whole (preset); aimTops();
    }
    void changed (int) noexcept override { dry_.set (std::pow (value (dry) / 7.0, 2.0)); wet_.set (std::pow (value (effect) / 7.0, 2.0) * 0.75); level_.set (gain (level)); }

    ChordFinder finder_; const Library* shelf_ = nullptr; std::array<Voice, 10> voices_ {}; dsp::Noise noise_; dsp::Biquad top_; dsp::OnePole bottom_; dsp::Svf sweep_; Glide dry_, wet_, level_;
    double motor_ = 0.0, drift_ = 0.0, drag_ = 0.0, loud_ = 0.0, edge_ = 0.005, swap_ = 1.0, fall_ = 0.001, together_ = 1.0, bright_ = 0.0, buzz_ = 0.0, lip_ = 0.0; int tape_ = 0, count_ = 0;
};
} // namespace

void addNineTapes (Registry& r)
{
    std::vector<std::string> names; for (const auto& t : kTape) names.push_back (t.name);
    EffectInfo i;
    i.id = "pitch.nine-tapes"; i.name = "Nine Tapes"; i.category = "Pitch"; i.reference = "Electro-Harmonix Mel9"; i.method = Method::behavioural;
    i.note = "The nine sounds, the knobs and what Attack and Sustain do to the brass follow the maker's manual. The original shapes the guitar itself in a way that is not published; here up to eight notes are found in the chord and played on waves of our own, with a player's vibrato and an unsteady machine. "
             "No recording and no sample of a tape keyboard is used. A note speaks after about 40 ms, from 45 Hz to 1.4 kHz. Tape and Level are additions.";
    i.params = { knob ("dry", "Dry Vol", Unit::none, 0.0f, 10.0f, 4.0f), knob ("effect", "Effect Vol", Unit::none, 0.0f, 10.0f, 7.0f), knob ("attack", "Attack", Unit::none, 0.0f, 10.0f, 3.0f), knob ("sustain", "Sustain", Unit::none, 0.0f, 10.0f, 4.0f),
                 pick ("preset", "Preset", std::move (names), 0), knob ("wow", "Tape", Unit::none, 0.0f, 10.0f, 5.0f), knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f) };
    addBlock<NineTapes> (r, i);
}
} // namespace mr::pitch
