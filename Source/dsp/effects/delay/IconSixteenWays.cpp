// Sixteen Ways: one machine with a model switch and the same five knobs for every model. Two lines of 5 s,
// a voice in the loop that belongs to the model, and what only one model has: four heads, a filter that
// travels, an old converter, a turned tape, a gate that listens to the player, a loop of 14 seconds.
//   in > (gate, swell) + repeats > voice of the medium > line > heads > voice of the player > out, repeats
#include "Backward.h"
#include "BoutiqueBits.h"
#include "Grit.h"
#include "IconParts.h"
#include "IconTake.h"
#include "Stage.h"
#include "Swell.h"
#include "Tape.h"

namespace mr::delay
{
namespace
{
using namespace boutique;

enum Model { tube, tape, heads, sweep, analog, chorused, lores, digital, wobble, rhythm, stereo, pingpong, reverse, dynamic, swelling, looper, models };

struct Medium { double thinHz, bodyHz, bodyDb, topHz, topQ, drive, lean, wow; bool bends; };   // drive 0: numbers only
constexpr Medium kMedia[models]
{
    {  95.0, 1100.0, 3.5,  4600.0, 0.60, 1.9, 0.26, 0.45, true },     // valve echo of 1961
    {  60.0, 1900.0, 2.5,  6600.0, 0.66, 1.3, 0.09, 0.26, true },     // its transistor successor
    { 105.0,  800.0, 2.0,  5400.0, 0.72, 1.5, 0.12, 0.30, true },     // tape loop with several heads
    {  90.0, 1000.0, 2.5,  6200.0, 0.62, 1.6, 0.20, 0.35, true },
    {  55.0,  320.0, 2.0,  2900.0, 0.58, 1.4, 0.10, 0.00, true },     // one chip of buckets
    {  45.0,  240.0, 2.5,  3500.0, 0.64, 1.2, 0.20, 0.00, true },     // two of them with a vibrato
    {  25.0, 1000.0, 0.0, 12000.0, 0.70, 0.0, 0.00, 0.00, false },
    {  20.0, 1000.0, 0.0, 16000.0, 0.70, 0.0, 0.00, 0.00, false },
    {  20.0, 1000.0, 0.0, 16000.0, 0.70, 0.0, 0.00, 0.00, false },
    {  20.0, 1000.0, 0.0, 16000.0, 0.70, 0.0, 0.00, 0.00, false },
    {  20.0, 1000.0, 0.0, 16000.0, 0.70, 0.0, 0.00, 0.00, false },
    {  20.0, 1000.0, 0.0, 16000.0, 0.70, 0.0, 0.00, 0.00, false },
    {  20.0, 1000.0, 0.0, 16000.0, 0.70, 0.0, 0.00, 0.00, false },
    {  20.0, 1000.0, 0.0, 16000.0, 0.70, 0.0, 0.00, 0.00, false },
    {  95.0, 1100.0, 3.0,  5000.0, 0.60, 1.5, 0.18, 0.00, true },
    {  20.0, 1000.0, 0.0, 16000.0, 0.70, 0.0, 0.00, 0.00, false },
};

class SixteenWays : public EchoBlock
{
public:
    enum Param { model, time, repeats, tweak, tweez, mix, note, transport, half, backward, level };
    static constexpr double kLoop = 14.0, kRoom = 5.1;
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override
    {
        if (choice (model) == looper && choice (transport) != LoopTake::stopped) return kLongestTail;
        return loopTail (std::max (span(), choice (model) == stereo ? right() : 0.0), std::max (loopGain(), choice (model) == stereo ? 0.105 * value (tweez) : 0.0));
    }

private:
    struct Side
    {
        Line line; LeanRound curve; dsp::OnePole thin; dsp::Biquad body, top; TwoTone tone;
        Cut dull { Cut::Kind::high }; dsp::Svf travel; GritStage grit; FadeTap tap; Pull glide; double back = 0.0;
        void clear() noexcept { line.clear(); curve.clear(); thin.reset(); body.reset(); top.reset(); tone.clear(); dull.clear(); travel.reset(); grit.clear(); back = 0.0; }
    };
    double loopGain() const noexcept
    {
        const double x = 0.1 * value (repeats); const int m = choice (model);
        return kMedia[m].drive > 0.0 ? 1.12 * x : (m == reverse ? 0.9 * x : x);                     // the tapes and buckets run away at the end, the numbers hold
    }
    double knob (int i, double low, double high) const noexcept { return low * std::pow (high / low, 0.1 * value (i)); }
    // The Rhythmic model chooses one of six notes with its time knob.
    double span() const noexcept
    {
        const int m = choice (model); const double most = m == reverse ? 1250.0 : m == looper ? 2500.0 : 2500.0;
        if (m == rhythm && choice (note) == 0)
        {
            constexpr double beats[6] { 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 0.75, 1.0 };
            const double at = std::log (value (time) / 20.0) / std::log (125.0);
            return std::clamp (beats[(size_t) std::clamp ((int) (6.0 * at), 0, 5)] * 60.0 / bpm(), 0.020, 2.5);
        }
        return 0.001 * std::clamp (timeMs (time, note, 20.0, 2500.0), 20.0, most);
    }
    double right() const noexcept { return 0.001 * knob (tweak, 20.0, 2500.0); }

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& s : side_)
        {
            s.line.prepare (kRoom * fs); s.tone.prepare (fs, 260.0, 2100.0); s.dull.prepare (fs); s.grit.prepare (fs); s.tap.prepare (fs); s.glide.prepare (fs, 90.0);
        }
        turned_.prepare (fs); second_.prepare (fs); dip_.prepare (fs); entry_.prepare (fs); swell_.prepare (fs); duck_.prepare (fs); balance_.prepare (fs);
        wow_.prepare (fs, 0.7, { { 0.9, 0.45 }, { 6.8, 0.30 }, { 12.5, 0.18 } }); lfo_.prepare (fs);
        for (auto* g : { &fb_, &other_, &spread_, &echo_, &rate_, &drive_ }) g->prepare (fs, 15.0);
        for (auto& g : head_) g.prepare (fs, 12.0);
        take_.prepare (fs, kLoop);
    }
    void clear() noexcept override
    {
        for (auto& s : side_) s.clear();
        turned_.clear(); swell_.clear(); duck_.reset(); wow_.clear(); lfo_.clear(); phase_ = 0.0; count_ = 0; again_ = true; take_.clear();
    }
    void update (bool now) noexcept override
    {
        dip_.to (choice (model), now); settle (now); take_.ask (choice (transport));
    }
    // Everything that belongs to the model which is sounding just now.
    void settle (bool now) noexcept
    {
        const double fs = sampleRate(); const int m = dip_.value(); const Medium& k = kMedia[m]; const double a = 0.1 * value (tweak), b = 0.1 * value (tweez), seconds = span();
        for (size_t c = 0; c < 2; ++c)
        {
            auto& s = side_[c]; const double t = m == stereo && c == 1 ? right() : seconds;
            s.glide.to (t * fs, now); s.tap.to (t * fs, now);
            s.thin.set (fs, k.thinHz); s.body.peak (fs, k.bodyHz, 0.7, k.bodyDb); s.top.lowpass (fs, std::min (k.topHz, 0.45 * fs), k.topQ);
            const bool tones = m == tape || m == analog || m == digital;
            s.tone.set (tones ? 24.0 * a - 12.0 : 0.0, tones ? 24.0 * b - 12.0 : 0.0, now);
            s.dull.set (knob (tweak, 700.0, 16000.0), m == lores, now);
            s.grit.set (0.0, m == lores ? std::round (24.0 - 18.0 * b) : 24.0, fs, false, now);
        }
        fb_.to (loopGain(), now); other_.to (b, now); spread_.to (m == pingpong ? b : 1.0, now);
        // Twelve o'clock on Tweak is half way between two echoes of the other side.
        const double swing = m == chorused || m == wobble || m == rhythm || m == reverse ? 0.0042 * b * b : m == looper ? 0.0030 * a * a : 0.0;
        lfo_.set (m == looper || m == swelling ? 0.7 : knob (tweak, 0.08, 8.0), swing * fs, now);
        wow_.set (Unsteady::dial (m == tube ? 0.15 + 0.85 * a : m == swelling ? a : k.wow), now);
        drive_.to (m == tube ? 0.7 + 5.0 * b * b : std::max (k.drive, 1.0), now);
        rate_.to (knob (tweak, 0.05, 6.0), now);
        // Which heads are down: none, the first of the pair, the second, both.
        for (size_t h = 0; h < 4; ++h) { const int zone = (int) std::min (3.0, 4.0 * (h < 2 ? a : b)); head_[h].to ((zone >> (h & 1) & 1) != 0 ? 1.0 : 0.0, now); }
        turned_.length (seconds * fs); turned_.loop (0.09 * value (repeats));
        swell_.set (knob (tweez, 30.0, 1500.0), -45.0);
        duck_.set (1.0 - a, 0.0, b);
        echo_.to (m == looper ? b : 1.0, now);
        balance_.set (0.1 * value (mix), value (level), now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        for (int i = 0; i < n; ++i)
        {
            const int had = dip_.value(); const double heard = dip_.next(); if (dip_.value() != had) { for (auto& s : side_) s.clear(); turned_.clear(); entry_.shut(); again_ = true; settle (true); }
            const int m = dip_.value(); const Medium& k = kMedia[m]; const bool warm = k.drive > 0.0;
            balance_.next(); lfo_.next(); const double fb = fb_.next(), push = drive_.next(), other = other_.next(), spread = spread_.next(), drift = 1.0 + wow_.next (1.0), echo = echo_.next(), pace = rate_.next();
            for (auto& g : head_) g.next();
            const double in[2] { l[i], r[i] };
            double wet[2] {}, gate = entry_.next(), after = 1.0;
            if (m == dynamic) { duck_.step (in[0], in[1]); after = duck_.post(); }
            if (m == swelling) gate *= swell_.next (0.5 * (in[0] + in[1]));
            if (m == reverse) turned_.step (side_[0].line, side_[1].line, false);
            if (m == sweep)
            {
                phase_ += pace / fs; phase_ -= std::floor (phase_);
                if (--count_ <= 0) { count_ = 8; const double hz = 260.0 * std::exp2 (4.2 * (0.5 - 0.5 * std::cos (2.0 * kPi * phase_))); for (auto& s : side_) s.travel.set (fs, hz, 1.8); }
            }
            double raw[2] {};
            for (size_t c = 0; c < 2; ++c)
            {
                auto& s = side_[c]; const double sway = lfo_.sine (c == 0 ? 0.0 : 0.25) + lfo_.depth();
                double y = 0.0;
                if (m == reverse) y = turned_.read (s.line, sway);
                else if (m == heads)
                {
                    const double t = s.glide.next(); constexpr double place[4] { 0.25, 0.5, 0.75, 1.0 };
                    for (size_t h = 0; h < 4; ++h) if (const double g = head_[h].value(); g > 0.0) y += 0.62 * g * s.line.read (place[h] * t / drift);
                }
                else if (k.bends) y = s.line.read (s.glide.next() / drift + sway);
                else y = s.tap.read (s.line, sway);
                if (warm) y = s.top.process (s.body.process (s.thin.high (y)));
                if (m == sweep) { const auto o = s.travel.process (y); y += other * (1.25 * o.band - 0.8 * y); }
                raw[c] = y;
            }
            if (m == pingpong)
            {
                // One line goes round; the other side hears it a part of the time later and in between as loud.
                auto& s = side_[0]; const double late = 0.1 * value (tweak) * s.tap.delay(); second_.to (std::min (std::floor (s.tap.delay() + late), std::floor (s.line.longest())), again_); again_ = false;
                const double other2 = second_.read (s.line) * std::pow (std::max (fb, 1.0e-3), 0.1 * value (tweak));
                raw[1] = other2;
            }
            for (size_t c = 0; c < 2; ++c)
            {
                auto& s = side_[c];
                const double x = gate * (m == pingpong ? (c == 0 ? 0.5 * (in[0] + in[1]) : 0.0) : in[c]), g = m == stereo && c == 1 ? 1.05 * other : fb, again = m == pingpong && c == 1 ? 0.0 : g * raw[c];
                double w = 0.0;
                if (warm) w = s.curve.process (push * (x + again), k.lean) / push;
                else { w = x + loopLimit (again); if (m == lores) w = s.grit.process (w, x); }
                s.line.write (quiet (std::clamp (w, -4.0, 4.0)));
                double y = raw[c];
                if (m == tape || m == analog || m == digital) y = s.tone.process (y);
                if (m == lores) y = s.dull.process (y);
                wet[c] = y;
            }
            if (spread < 1.0) { const double mid = 0.5 * (wet[0] + wet[1]); wet[0] = mid + spread * (wet[0] - mid); wet[1] = mid + spread * (wet[1] - mid); }
            const double dry = balance_.dry.value(), amount = balance_.wet.value() * heard * after;
            if (m == looper)
            {
                // Echoes go onto the tape. Mix is the loudness of the loop, the player stays as he is.
                const double a = in[0] + echo * wet[0], b = in[1] + echo * wet[1]; double x = 0.0, y = 0.0; take_.step (a, b, on (half), on (backward), 0.98, x, y);
                l[i] = (float) (dry * a + amount * x); r[i] = (float) (dry * b + amount * y);
                continue;
            }
            l[i] = (float) (dry * in[0] + amount * wet[0]); r[i] = (float) (dry * in[1] + amount * wet[1]);
        }
    }

    FadeTap second_;                    // Ping Pong: where the other side hears the line
    bool again_ = true;                 // it begins there
    std::array<Side, 2> side_;
    Backward turned_;
    Dip dip_;
    Entry entry_;
    Swell swell_;
    Ducker duck_;
    Unsteady wow_ { 0x2545F491u };
    Sweep lfo_;
    std::array<Glide, 4> head_;
    Glide fb_, other_, spread_, echo_, rate_, drive_;
    Balance balance_;
    LoopTake take_;
    double phase_ = 0.0;
    int count_ = 0;
};
} // namespace

void addSixteenWays (Registry& r)
{
    EffectInfo i;
    i.id = "delay.sixteen-ways"; i.name = "Sixteen Ways";
    i.reference = "Line 6 DL4 Delay Modeler";
    i.note = "All sixteen models behind the same knobs, with the jobs the manual gives to Tweak and Tweez. How the original works inside is not published: the voices of tape and buckets, the ranges of both knobs and the six notes of the rhythmic model are our own. "
             "Multi-Head: Tweak puts down heads 1 and 2, Tweez heads 3 and 4. Loop Sampler: 14 seconds, 28 at half speed. The three loop switches stand for the pedal's footswitches; Note and Level are added.";
    i.params = {
        choiceParam ("model", "Model", { "Tube Echo", "Tape Echo", "Multi-Head", "Sweep Echo", "Analog Echo", "Analog w/ Mod", "Lo Res Delay", "Digital Delay", "Digital w/ Mod", "Rhythmic Delay", "Stereo Delays", "Ping Pong", "Reverse", "Dynamic Delay", "Auto-Volume Echo", "Loop Sampler" }, tape),
        timeParam ("time", "Delay Time", 20.0, 2500.0, 420.0, 0.36), knobParam ("repeats", "Repeats", 4.0), knobParam ("tweak", "Tweak", 5.0), knobParam ("tweez", "Tweez", 5.0), knobParam ("mix", "Mix", 1.9), noteParam(),
        choiceParam ("transport", "Loop", { "Stop", "Record", "Play", "Overdub" }, 0), switchParam ("half", "Half Speed", false), switchParam ("backward", "Loop Reverse", false), levelParam(),
    };
    addBlock<SixteenWays> (r, i);
}
} // namespace mr::delay
