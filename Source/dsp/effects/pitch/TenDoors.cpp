// Ten ways to harmonize in one box, with the ten knobs they share.
//
// Up to four heads read one memory. What makes the ten different is who steers the heads (a key, an oscillator, a
// foot, a list of steps), whether what they play goes back into the memory, and so is shifted again with every turn, or only
// into a delay of its own, and in two of them there is no head at all: one divides, one plays an oscillator.
#include "BlockTools.h"
#include "KeyMap.h"
#include "SpliceReader.h"

namespace mr::pitch
{
namespace
{
// Our own steps, in semitones; 99 is a rest.
constexpr int kSteps = 16;
constexpr signed char kRows[11][kSteps] {
    { 0, 4, 7, 12, 7, 4, 0, 4, 7, 12, 16, 12, 7, 4, 7, 4 },        { 0, 3, 7, 12, 15, 12, 7, 3, 0, 3, 7, 12, 15, 19, 15, 12 },  { 0, 99, 12, 99, 7, 99, 12, 99, 0, 99, 12, 99, 10, 99, 7, 99 },
    { 12, 7, 5, 0, 12, 7, 5, 0, 12, 7, 3, 0, 12, 7, 3, 0 },        { 0, 12, 0, 12, 0, 12, 0, 12, -5, 7, -5, 7, -5, 7, -5, 7 },   { 0, 2, 4, 7, 9, 12, 14, 16, 19, 16, 14, 12, 9, 7, 4, 2 },
    { 0, 0, 99, 12, 99, 0, 7, 99, 0, 0, 99, 12, 99, 10, 7, 99 },   { 24, 19, 12, 7, 24, 19, 12, 7, 22, 17, 12, 5, 22, 17, 12, 5 }, { 0, 7, 14, 21, 14, 7, 0, 99, -12, -5, 2, 9, 2, -5, -12, 99 },
    { 0, 1, 0, 99, 0, 6, 0, 99, 0, 11, 0, 99, 12, 6, 1, 99 },      { 0, 5, 10, 15, 20, 15, 10, 5, 0, 7, 2, 9, 4, 11, 6, 13 } };

// What Crystals leave behind them: four all-pass sections and two loops.
class Glow
{
public:
    void prepare (double sampleRate) { const double s = sampleRate / 48000.0; const int n[] { 241, 337, 557, 743 }, m[] { 3559, 4211 }; for (int k = 0; k < 4; ++k) { pass_[k].prepare ((int) (n[k] * s) + 8); long_[k] = (int) (n[k] * s); } for (int k = 0; k < 2; ++k) { loop_[k].prepare ((int) (m[k] * s) + 8); turn_[k] = (int) (m[k] * s); dull_[k].set (sampleRate, 5200.0); } reset(); }
    void reset() noexcept { for (auto& p : pass_) p.reset(); for (auto& l : loop_) l.reset(); for (auto& d : dull_) d.reset(); }
    void process (double x, double decay, double& left, double& right) noexcept
    {
        for (int k = 0; k < 4; ++k) { const double d = pass_[k].tap (long_[k] - 1), v = x - 0.62 * d; pass_[k].push (v); x = d + 0.62 * v; }
        const double a = loop_[0].tap (turn_[0] - 1), b = loop_[1].tap (turn_[1] - 1);
        loop_[0].push (x + decay * dull_[0].low (b)); loop_[1].push (x - decay * dull_[1].low (a)); left = a; right = b;
    }
private:
    dsp::DelayLine pass_[4], loop_[2]; dsp::OnePole dull_[2]; int long_[4] {}, turn_[2] {};
};

class TenDoors : public PitchBlock
{
public:
    enum Param { mix, pitchMix, pitchA, pitchB, delayA, delayB, depth, speed, knobX, knobY, effect, key, scale, pedal, level };
    enum Effect { diatonic, quadravox, harModulator, microPitch, vintage, flex, octaver, crystals, peggiator, synthonizer };
    using PitchBlock::PitchBlock;
    double tailSeconds() const noexcept override { return std::min (30.0, 0.3 + 0.001 * std::max (value (delayA), value (delayB)) * (1.0 + 6.9 / std::max (0.05, -std::log (std::max (0.02, 0.095 * std::max (value (knobX), value (knobY))))))); }
    void reset() noexcept override
    {
        memory_.reset(); tracker_.reset(); nearest_.reset(); glow_.reset(); over_.reset(); cut_[0].reset(); cut_[1].reset(); dcut_.reset();
        for (int k = 0; k < 4; ++k) { heads_[k].setBase (0.0); heads_[k].reset(); lines_[k].reset(); shift_[k].snap (0.0); last_[k] = 0.0; } back_[0].reset(); back_[1].reset();
        for (auto* g : { &mix_, &balance_, &a_, &b_, &x_, &y_, &foot_, &level_ }) g->snap();
        now_ = whole (effect); fade_ = enter_ = 1.0; phase_ = clock_ = 0.0; step_ = 0; env_ = 0.0; osc_[0] = osc_[1] = 0.0; loud_ = 0.0; count_ = 0; loop_ = 0.0; hertz_ = 110.0; gates_[0] = gates_[1] = 0.0; sweep_.reset(); top_ = 0.0; aim (true); steer (foot_.value()); for (auto& h : heads_) h.reset(); for (auto& c : cut_) c.reset(); phase_ = 0.0;
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double dryL = b.left[i], dryR = b.right[i], x = 0.5 * (dryL + dryR);
            if (whole (effect) != now_) { fade_ -= edge_; if (fade_ <= 0.0) { fade_ = 0.0; now_ = whole (effect); loop_ = 0.0; for (int k = 0; k < 4; ++k) { lines_[k].reset(); last_[k] = 0.0; } memory_.reset(); back_[0].reset(); back_[1].reset(); glow_.reset(); enter_ = 0.0; aim (true); steer (foot_.value()); for (auto& h : heads_) h.reset(); for (auto& c : cut_) c.reset(); } } else fade_ = std::min (1.0, fade_ + edge_);
            const bool listens = now_ == diatonic || now_ == quadravox || now_ == synthonizer; if (listens) { tracker_.push (x); if (tracker_.fresh() && tracker_.sure()) { nearest_.update (midiOf (tracker_.hertz())); hertz_ = tracker_.hertz(); aim (false); } }
            const double level1 = std::abs (x); loud_ += (level1 > loud_ ? quick_ : slack_) * (level1 - loud_);
            const double ka = x_.next(), kb = y_.next(), m = mix_.next(), pm = balance_.next(), foot = foot_.next(), g = level_.next(); a_.next(); b_.next();
            // What goes into the empty memory after a change comes up softly.
            enter_ = std::min (1.0, enter_ + 0.4 * edge_); memory_.push ((float) soft (enter_ * enter_ * (3.0 - 2.0 * enter_) * x + loop_)); const float* newest = memory_.newest();
            if (--count_ <= 0) { count_ = 8; steer (foot); }
            double v[4] {}; const int heads = now_ == quadravox ? 4 : now_ == crystals || now_ == synthonizer ? 0 : 2;
            for (int k = 0; k < heads; ++k) v[k] = heads_[k].next (newest);
            double left = 0.0, right = 0.0; const double la = std::min (1.0, 2.0 - 2.0 * pm), lb = std::min (1.0, 2.0 * pm);
            switch (now_)
            {
                case diatonic: for (int k = 0; k < 2; ++k) last_[k] = lines_[k].process (v[k] + 0.095 * (k == 0 ? ka : kb) * last_[k]); left = la * last_[0]; right = lb * last_[1]; loop_ = 0.0; break;
                case quadravox: for (int k = 0; k < 4; ++k) last_[k] = lines_[k].process (v[k]); left = 0.75 * la * (last_[0] + last_[2]); right = 0.75 * lb * (last_[1] + last_[3]); loop_ = 0.0; break;
                case harModulator: case vintage: left = la * v[0]; right = lb * v[1]; loop_ = 0.095 * (ka * v[0] + (now_ == vintage ? kb : ka) * v[1]) * (now_ == vintage ? 0.7 : 0.5); break;
                case microPitch: { for (int k = 0; k < 2; ++k) v[k] = cut_[k].process (v[k]); left = la * v[0]; right = lb * v[1]; loop_ = 0.0475 * ka * (v[0] + v[1]); break; }
                case flex: for (int k = 0; k < 2; ++k) v[k] = cut_[k].process (v[k]); left = right = 0.8 * (la * v[0] + lb * v[1]); loop_ = 0.0; break;
                case octaver:
                {
                    // Half and a quarter of the speed through a filter that the string opens, and the octave above from a rectifier.
                    const double sub = la * v[0] + lb * v[1]; sweep_.set (fs(), std::clamp (90.0 * std::exp2 (0.5 * value (depth) + 0.45 * value (speed) * std::min (1.0, 5.0 * loud_)), 40.0, 9000.0), 1.1);
                    const double fuzz = kb <= 0.0 ? 0.0 : over_.process (x, [&] (double q) { return std::tanh (40.0 * std::abs (q)); }); left = right = 1.1 * sweep_.process (sub).low + 0.03 * kb * dcut_.high (fuzz) * std::min (1.0, 6.0 * loud_); loop_ = 0.0; break;
                }
                case crystals:
                {
                    for (int k = 0; k < 2; ++k) v[k] = back_[k].next (newest, 0.001 * std::clamp (k == 0 ? value (delayA) : value (delayB), 30.0, 1400.0) * fs(), ratioOf (shift_[k].next()), memory_.size());
                    double gl = 0.0, gr = 0.0; glow_.process (0.6 * (la * v[0] + lb * v[1]), 0.55 + 0.042 * value (speed), gl, gr); left = la * v[0] + 0.09 * value (depth) * gl; right = lb * v[1] + 0.09 * value (depth) * gr; loop_ = 0.045 * (ka * v[0] + kb * v[1]); break;
                }
                case peggiator:
                {
                    clock_ += (1.0 + 0.55 * value (speed) * value (speed) * 0.25) / fs(); if (clock_ >= 1.0) { clock_ -= 1.0; step_ = (step_ + 1) % kSteps; aim (false); }
                    const double length = 0.12 + 0.088 * value (depth); for (int k = 0; k < 2; ++k) { const bool rest = kRows[row (k)][step_] == 99; const double want = ! rest && clock_ < length ? 1.0 : 0.0; gates_[k] += edge_ * 1.3 * (want - gates_[k]); v[k] *= gates_[k]; }
                    left = la * v[0] + 0.35 * lb * v[1]; right = lb * v[1] + 0.35 * la * v[0]; loop_ = 0.0; break;
                }
                default:
                {
                    // An organ for A, a filtered saw for B; both as loud as the string, coming in with Depth.
                    const double want = tracker_.locked() ? loud_ * 1.5 : 0.0; env_ += (want > env_ ? 1.0 - std::exp (-1.0 / (0.004 * std::pow (300.0, value (depth) / 10.0) * fs())) : slack_) * (want - env_);
                    const double fa = hertz_ * ratioOf (a_.value()) / fs(), fb = hertz_ * ratioOf (b_.value()) / fs(); osc_[0] += fa; osc_[0] -= std::floor (osc_[0]); osc_[1] += fb; osc_[1] -= std::floor (osc_[1]);
                    double organ = 0.0; const double part[] { 1.0, 0.6, 0.45, 0.35 }; const int foots[] { 1, 2, 3, 4 }; for (int k = 0; k < 4; ++k) if (foots[k] * fa < 0.45) organ += part[k] * std::sin (2.0 * kPi * foots[k] * osc_[0]);
                    double saw = 2.0 * osc_[1] - 1.0; if (osc_[1] < fb) { const double t = osc_[1] / fb; saw -= t + t - t * t - 1.0; } else if (osc_[1] > 1.0 - fb) { const double t = (osc_[1] - 1.0) / fb; saw -= t * t + t + t + 1.0; }
                    sweep_.set (fs(), std::clamp (hertz_ * std::exp2 (0.5 + 0.35 * value (speed)) + 2500.0 * loud_, 60.0, 9000.0), 1.6); saw = sweep_.process (saw).low;
                    const double y = env_ * (0.55 * la * organ + 0.8 * lb * saw); double gl = 0.0, gr = 0.0; glow_.process (0.5 * y, 0.6 + 0.035 * kb, gl, gr); left = y + 0.08 * ka * gl; right = y + 0.08 * ka * gr; loop_ = 0.0; break;
                }
            }
            const double heard = fade_ * fade_ * (3.0 - 2.0 * fade_); left *= heard; right *= heard; loop_ *= heard;
            b.left[i] = (float) (g * ((1.0 - m) * dryL + m * soft (left))); b.right[i] = (float) (g * ((1.0 - m) * dryR + m * soft (right)));
        }
        showVoiceDelay (0.0);
    }

private:
    static double soft (double v) noexcept { const double a = std::abs (v); return a < 0.8 ? v : std::copysign (0.8 + 0.3 * std::tanh ((a - 0.8) / 0.3), v); }
    int row (int k) const noexcept { return (int) std::lround (k == 0 ? value (knobX) : value (knobY)); }
    // In semitones: where each head has to go.
    void aim (bool at) noexcept
    {
        double to[4] {}; const auto steps = [] (double semis) { return (int) std::lround (semis * 7.0 / 12.0); };
        if (now_ == diatonic || now_ == quadravox)
        {
            const auto& s = kScales[(size_t) whole (scale)]; const int k = whole (key), note = nearest_.note() < -999 ? k : nearest_.note();
            to[0] = scaleShift (s, k, note, steps (value (pitchA))); to[1] = scaleShift (s, k, note, steps (value (pitchB))); to[2] = scaleShift (s, k, note, (int) std::lround (value (knobX)) - 5); to[3] = scaleShift (s, k, note, (int) std::lround (value (knobY)) - 5);
        }
        else if (now_ == peggiator) for (int k = 0; k < 2; ++k) { const int n = kRows[row (k)][step_]; to[k] = std::round (value (k == 0 ? pitchA : pitchB)) + (n == 99 ? 0 : n); }
        else if (now_ == octaver) { to[0] = -12.0; to[1] = -24.0; }
        else if (now_ == microPitch) { to[0] = 0.5 * std::abs (value (pitchA)) / 24.0; to[1] = -0.5 * std::abs (value (pitchB)) / 24.0; }
        else if (now_ == harModulator || now_ == crystals) { to[0] = std::round (value (pitchA)); to[1] = std::round (value (pitchB)); }
        else { to[0] = value (pitchA); to[1] = value (pitchB); }
        for (int k = 0; k < 4; ++k) if (at) shift_[k].snap (to[k]); else shift_[k].set (to[k]);
    }
    void steer (double foot) noexcept
    {
        const double swing = value (depth) / 10.0, hz = 0.05 * std::pow (240.0, value (speed) / 10.0); phase_ += 8.0 * hz / fs(); phase_ -= std::floor (phase_);
        const double wave = std::sin (2.0 * kPi * phase_);
        for (int k = 0; k < 4; ++k)
        {
            double p = now_ == crystals ? 0.0 : shift_[k].value() + (now_ == peggiator ? 0.5 : 0.12) * (shift_[k].target() - shift_[k].value()); if (now_ != crystals) { const double goal = shift_[k].target(); shift_[k].snap (p); shift_[k].set (goal); }
            const double turn = k == 0 ? 1.0 : -1.0;
            if (now_ == harModulator) p += (swing < 0.5 ? 0.6 * swing : 0.3 + 46.0 * (swing - 0.5) * (swing - 0.5)) * wave * (k == 0 ? 1.0 : value (knobY) > 5.0 ? -1.0 : 1.0);
            if (now_ == microPitch) p *= 1.0 + swing * wave * turn;
            if (now_ == flex) p = dsp::lerp (4.8 * ((k == 0 ? value (knobX) : value (knobY)) - 5.0), p, foot);
            if (now_ != crystals) heads_[k].setSpeed (ratioOf (p));
        }
        const bool loops = now_ == harModulator || now_ == vintage || now_ == microPitch || now_ == flex;
        const double ms[2] { value (delayA), value (delayB) };
        for (int k = 0; k < 4; ++k)
        {
            heads_[k].setBase (loops ? 0.001 * ms[k & 1] * fs() : 0.0);
            // Quadravox: the last one waits longest, the others a third of the way each.
            lines_[k].setSamples (now_ == quadravox ? 0.001 * ms[0] * (k + 1) / 4.0 * (1.0 + 0.001 * ms[1] * (k % 2)) * fs() : loops ? 0.0 : 0.001 * ms[k & 1] * fs());
            const int seam = now_ == vintage ? std::min (2, (int) (value (depth) / 3.4)) : 2; heads_[k].setSeam (seam == 0 ? SpliceReader::Seam::hard : seam == 1 ? SpliceReader::Seam::soft : SpliceReader::Seam::smart); heads_[k].setSegment (now_ == vintage ? 0.026 : 0.024);
        }
        const double top = now_ == microPitch ? 700.0 * std::exp2 (0.48 * value (knobY)) : now_ == flex ? 900.0 * std::exp2 (0.42 * (10.0 - value (depth))) : 16000.0; if (std::abs (top - top_) > 1.0) { top_ = top; for (auto& c : cut_) c.set (std::min (top, 16000.0)); }
    }
    void setUp (int) override
    {
        memory_.prepare ((int) (3.2 * fs()) + 4096); tracker_.prepare (fs()); glow_.prepare (fs()); over_.setFactor (2); dcut_.set (fs(), 60.0);
        for (auto& h : heads_) h.prepare (fs()); for (auto& l : lines_) l.prepare (fs(), 3100.0); for (auto& b : back_) b.prepare (fs()); for (auto& c : cut_) c.prepare (fs(), 16000.0); for (auto& s : shift_) s.prepare (fs(), 10.0);
        for (auto* g : { &mix_, &balance_, &a_, &b_, &x_, &y_, &level_ }) g->prepare (fs(), 12.0); foot_.prepare (fs(), 20.0);
        edge_ = 1.0 / (0.005 * fs()); quick_ = 1.0 - std::exp (-1.0 / (0.002 * fs())); slack_ = 1.0 - std::exp (-1.0 / (0.080 * fs()));
    }
    void changed (int index) noexcept override
    {
        mix_.set (share (mix)); balance_.set (share (pitchMix)); a_.set (value (pitchA)); b_.set (value (pitchB)); x_.set (value (knobX)); y_.set (value (knobY)); foot_.set (share (pedal)); level_.set (gain (level));
        if (index != mix && index != level) aim (false);
    }
    History memory_; Tracker tracker_; NearestNote nearest_; SpliceReader heads_[4]; ReverseReader back_[2]; FadeDelay lines_[4]; ToneCut cut_[2]; Glow glow_; dsp::Oversampler over_; dsp::OnePole dcut_; dsp::Svf sweep_;
    Glide shift_[4], mix_, balance_, a_, b_, x_, y_, foot_, level_;
    double last_[4] {}, gates_[2] {}, osc_[2] {}, fade_ = 1.0, enter_ = 1.0, edge_ = 0.005, phase_ = 0.0, clock_ = 0.0, env_ = 0.0, loud_ = 0.0, quick_ = 1.0, slack_ = 0.001, loop_ = 0.0, hertz_ = 110.0, top_ = 16000.0;
    int now_ = 0, count_ = 0, step_ = 0;
};
} // namespace

void addTenDoors (Registry& r)
{
    const auto tens = [] (const char* id, const char* name, float def) { return knob (id, name, Unit::none, 0.0f, 10.0f, def); };
    EffectInfo i;
    i.id = "pitch.ten-doors"; i.name = "Ten Doors"; i.category = "Pitch"; i.reference = "Eventide PitchFactor"; i.method = Method::behavioural;
    i.note = "The ten effects and what their knobs do follow the maker's guide; Key and Scale, which share knobs with Depth and Speed there, have controls of their own. How the original shifts is not published: ours reads a memory with one to four heads that look for their seams. "
             "MicroPitch takes Pitch A up and Pitch B down by at most 50 cents. H910/H949: Depth picks the seam, hard, soft or clean. PitchFlex: X and Y are the heel, the Pitch knobs the toe, Pedal the foot. HarPeggiator: X and Y pick one of our eleven rows. "
             "Octaver: X is not used, Y is the octave fuzz. The loops, the tap tempo and presets are left out; Level is an addition.";
    i.params = { knob ("mix", "Mix", Unit::percent, 0.0f, 100.0f, 50.0f), knob ("pitchMix", "Pitch Mix", Unit::percent, 0.0f, 100.0f, 50.0f), knob ("pitchA", "Pitch A", Unit::semitones, -24.0f, 24.0f, 7.0f), knob ("pitchB", "Pitch B", Unit::semitones, -24.0f, 24.0f, -7.0f),
                 knob ("delayA", "Delay A", Unit::milliseconds, 0.0f, 1500.0f, 12.0f, 0.4f, true), knob ("delayB", "Delay B", Unit::milliseconds, 0.0f, 1500.0f, 24.0f, 0.4f, true), tens ("depth", "Depth", 2.0f), tens ("speed", "Speed", 4.0f), tens ("x", "X Knob", 0.0f), tens ("y", "Y Knob", 6.0f),
                 pick ("effect", "Effect", { "Diatonic", "Quadravox", "HarModulator", "MicroPitch", "H910/H949", "PitchFlex", "Octaver", "Crystals", "HarPeggiator", "Synthonizer" }, 3), pick ("key", "Key", { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }, 9),
                 pick ("scale", "Scale", { "Major", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Minor", "Locrian", "Harmonic minor", "Melodic minor" }, 5), knob ("pedal", "Pedal", Unit::percent, 0.0f, 100.0f, 0.0f), knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f) };
    addBlock<TenDoors> (r, i);
}
} // namespace mr::pitch
