// Roland JC-40, the combo of 2015, whole: two jacks, Bright, tone, Distortion, reverb, vibrato and chorus, two power amplifiers, Line Out and Phones.
//
// Its name is that of the JC-120 (TwoCone.cpp), its circuit is not: no transistor stage, no bucket brigade, no springs. Read: the makers' service notes of November 2015
// (pages 3, 4, 12, 17 and the drawings of the main board, pages 24 to 27) and the owner's manual, pages 3 to 7. From the drawings:
//
//   * Each jack goes through one field effect transistor into two converters at once, one 22 times louder than the jack and one at two thirds of it, which end at 68 mV
//     and at 2.25 V. All between them and the way out is a program: both sides are played separately, so what comes in stereo stays it.
//   * The order: tone and Distortion, the loop, reverb, vibrato or chorus. The reverb is in front of the chorus, so in the right loudspeaker it sways too.
//   * Chorus: the plain sound left, the delayed one right (manual, page 5). At Fixed the dials Speed and Depth do nothing.
//   * The power amplifiers (TDA2050, 4 ohm each) take their feedback from the voltage over 22k and from the current over 0.1 ohm and 1k. That makes 1.7 ohm in front of the
//     loudspeaker: its resonance and its coil come out a little, by 3 and by 2 dB.
//   * Line Out and Phones have the makers' own picture of the loudspeaker in front of them: a hollow at 219 Hz, a low-pass of 897 Hz and a shelf that lifts what is above
//     465 Hz again. Phones let 4 dB less of each side into the other ear.
// The program itself is not published. Ours: the curves of tone and Bright, the two soft clippers of Distortion, the reverb (four lines that feed each other), speeds, depths and
// delays, that vibrato is on both sides, how loud the dial makes it; the rails of the power amplifiers follow from 20 W into 4 ohm.
#include "TwoTen.h"

#include "Bound.h"
#include "Constants.h"
#include "../../core/CircuitEffect.h"
#include "../../core/Dsp.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace mr::amp::ten
{
namespace
{
constexpr double kPi = 3.14159265358979323846, kInputVolts = 0.4 * kFullScaleVolts, kLowEnd = 2.25, kRail = 13.0;
constexpr int kGrid = 16;                                                     // samples between two looks at the dials

enum Param { bright, volume, treble, middle, bass, distortion, reverb, speed, depth, chorus, output, level, params };
enum Mode { vibrato, off, manual, fixed };
enum Way { speaker, line, ears };

// A fraction of polynomials in s, up to the second order, and what becomes of it at a sampling rate.
struct Fraction { double b[3], a[3]; };
std::complex<double> at (const Fraction& f, double hz) noexcept { const std::complex<double> s (0.0, 2.0 * kPi * hz); return (f.b[0] + s * (f.b[1] + s * f.b[2])) / (f.a[0] + s * (f.a[1] + s * f.a[2])); }
class Section
{
public:
    void set (const Fraction& f, double fs) noexcept
    {
        const double k = 2.0 * fs, n = 1.0 / (f.a[0] + f.a[1] * k + f.a[2] * k * k);
        b0_ = (f.b[0] + f.b[1] * k + f.b[2] * k * k) * n; b1_ = 2.0 * (f.b[0] - f.b[2] * k * k) * n; b2_ = (f.b[0] - f.b[1] * k + f.b[2] * k * k) * n;
        a1_ = 2.0 * (f.a[0] - f.a[2] * k * k) * n; a2_ = (f.a[0] - f.a[1] * k + f.a[2] * k * k) * n;
    }
    void clear() noexcept { z1_ = z2_ = 0.0; }
    double process (double x) noexcept { const double y = b0_ * x + z1_; z1_ = b1_ * x - a1_ * y + z2_; z2_ = b2_ * x - a2_ * y; return y; }
private:
    double b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0, z1_ = 0, z2_ = 0;
};
constexpr double w (double hz) { return 2.0 * kPi * hz; }
constexpr Fraction lowShelf (double hz, double gain)  { return { { w (hz) * gain, 1.0, 0.0 }, { w (hz), 1.0, 0.0 } }; }
constexpr Fraction highShelf (double hz, double gain) { return { { w (hz), gain, 0.0 }, { w (hz), 1.0, 0.0 } }; }
constexpr Fraction bell (double hz, double wide, double gain) { return { { w (hz) * w (hz), w (hz) * wide * gain, 1.0 }, { w (hz) * w (hz), w (hz) * wide, 1.0 } }; }
constexpr Fraction highPass (double hz) { return { { 0.0, 1.0, 0.0 }, { w (hz), 1.0, 0.0 } }; }
constexpr Fraction lowPass (double hz, double q) { return { { w (hz) * w (hz), 0.0, 0.0 }, { w (hz) * w (hz), w (hz) / q, 1.0 } }; }

// --- the parts of the drawing
// 3.3k and 3.3k with 0.22 uF past both and 0.22 uF from their middle to ground
constexpr double kTau = 3300.0 * 0.22e-6;
constexpr Fraction kHollow { { 1.0, 2.0 * kTau, kTau * kTau }, { 1.0, 3.0 * kTau, kTau * kTau } };
// 47k, 68k, 47k back, 8200 pF and 1200 pF
constexpr Fraction kDull { { 1.0, 0.0, 0.0 }, { 1.0, 1.2e-9 * 183.0e3, 68.0e3 * 47.0e3 * 8.2e-9 * 1.2e-9 } };
// An inverting amplifier: a resistor with a second one behind a capacitor beside it, a resistor with a capacitor back
constexpr Fraction lift (double direct, double farads, double beside, double back, double across) { return { { back / direct, back / direct * farads * (direct + beside), 0.0 }, { 1.0, farads * beside + back * across, farads * beside * back * across } }; }
constexpr Fraction kLine = lift (39.0e3, 8.2e-9, 2700.0, 27.0e3, 470.0e-12), kNear = lift (33.0e3, 8.2e-9, 3300.0, 6800.0, 4.7e-9), kFar = lift (47.0e3, 4.7e-9, 6800.0, 6800.0, 4.7e-9);
// Z / (Z + 1.72 ohm): the loudspeaker as everywhere in this program, 4 ohm, resonance at 95 Hz; as a bell and a shelf
constexpr double kInside = 22.0e3 / 823.0 * 0.1 * 1.8 / 2.8;
constexpr Fraction kCone = bell (95.0, 0.9, 1.40), kCoil = highShelf (2600.0, 1.26);

class Side
{
public:
    void prepare (double fs) noexcept
    {
        fs_ = fs; rate_ = 8.0 * fs; before_.set (highPass (170.0), fs); nose_.set (bell (850.0, 1.4, 1.7), fs); after_.set (lowPass (4600.0, 0.62), fs); steady_.set (highPass (24.0), fs); jack_.set (highPass (1.6), fs);
        hollow_.set (kHollow, fs); dull_.set (kDull, fs); line_.set (kLine, fs); near_.set (kNear, fs); far_.set (kFar, fs); block_.set (highPass (5.2), fs); cone_.set (kCone, fs); coil_.set (kCoil, fs);
        soft_ = 1.0 - std::exp (-w (5200.0) / rate_); over_.setFactor (8); power_.setFactor (4);
    }
    void clear() noexcept { for (auto* s : { &before_, &nose_, &after_, &steady_, &jack_, &hollow_, &dull_, &line_, &near_, &far_, &block_, &cone_, &coil_, &low_, &mid_, &high_, &shine_, &dip_, &name_ }) s->clear(); over_.reset(); power_.reset(); between_ = 0.0; }
    // Three bands around the sound that belongs to the name: a hollow at 480 Hz and 8 dB more above 1.9 kHz. At 5 they do nothing to it
    void tone (double bass, double middle, double treble, double shine) noexcept { low_.set (lowShelf (150.0, bass), fs_); mid_.set (bell (480.0, 1.5, middle), fs_); high_.set (highShelf (2100.0, treble), fs_); shine_.set (highShelf (1300.0, shine), fs_); dip_.set (bell (480.0, 1.1, 0.66), fs_); name_.set (highShelf (1900.0, 2.5), fs_); }
    double front (double volts, double drive, double share) noexcept
    {
        double x = std::clamp (jack_.process (volts), -kLowEnd, kLowEnd);     // the end of the quieter converter
        x = shine_.process (high_.process (name_.process (mid_.process (dip_.process (low_.process (x))))));
        const double pushed = drive * nose_.process (before_.process (x));
        // two clippers, the first one uneven; what lies above 5 kHz does not reach the second
        const double y = over_.process (pushed, [this, share] (double v)
        {
            if (share <= 0.0) return 0.0;
            const double u = v + 0.22, a = u / std::pow (1.0 + std::pow (std::abs (u), 1.8), 1.0 / 1.8); between_ += soft_ * (a - 0.212 - between_);
            const double b = 2.6 * between_, q = b * b; return b / std::sqrt (std::sqrt (1.0 + q * q));
        });
        return x + share * (kDirty * after_.process (steady_.process (y)) - x);
    }
    double loud (double volts) noexcept                                       // the power amplifier, 1 at its rails
    {
        return power_.process (coil_.process (cone_.process (block_.process (volts))) / kRail, [] (double v) { constexpr double k = 0.84; const double a = std::abs (v); return a < k ? v : std::copysign (k + (1.0 - k) * std::tanh ((a - k) / (1.0 - k)), v); });
    }
    double picture (double volts) noexcept { return dull_.process (hollow_.process (volts)); }
    double line (double x) noexcept { return line_.process (x); }
    double near (double x) noexcept { return near_.process (x); }
    double far (double x) noexcept { return far_.process (x); }
private:
    static constexpr double kDirty = 0.090;                                   // volts: as loud as a clean guitar that is played soft
    Section before_, nose_, after_, steady_, jack_, hollow_, dull_, line_, near_, far_, block_, cone_, coil_, low_, mid_, high_, shine_, dip_, name_; dsp::Oversampler over_, power_;
    double fs_ = 48000.0, rate_ = 192000.0, soft_ = 0.1, between_ = 0.0;
};

class Line
{
public:
    void prepare (int longest) { size_t n = 1; while (n < (size_t) longest + 8) n *= 2; x_.assign (n, 0.0f); }
    void clear() noexcept { std::fill (x_.begin(), x_.end(), 0.0f); at_ = 0; }
    void put (double v) noexcept { at_ = (at_ + 1) & (x_.size() - 1); x_[at_] = (float) v; }
    double ago (int n) const noexcept { return x_[(at_ - (size_t) n) & (x_.size() - 1)]; }
    double ago (double n) const noexcept                                      // a cubic through the four neighbours
    {
        const int i = (int) n; const double t = n - i, a = ago (i - 1), b = ago (i), c = ago (i + 1), d = ago (i + 2);
        return b + 0.5 * t * (c - a + t * (2.0 * a - 5.0 * b + 4.0 * c - d + t * (3.0 * (b - c) + d - a)));
    }
private:
    std::vector<float> x_; size_t at_ = 0;
};

// Three all-passes for each side, then four lines whose ends are mixed and come back darker and thinner. Left feeds the first two, right the others.
class Room
{
public:
    void prepare (double fs)
    {
        static constexpr double pass[6] { 5.13, 8.31, 12.71, 5.87, 7.69, 13.57 }, ring[4] { 33.1, 40.7, 47.9, 55.3 };
        for (size_t i = 0; i < 6; ++i) { passMs_[i] = (int) std::lround (pass[i] * 1.0e-3 * fs); pass_[i].prepare (passMs_[i]); } for (size_t i = 0; i < 4; ++i) { ringMs_[i] = (int) std::lround (ring[i] * 1.0e-3 * fs); ring_[i].prepare (ringMs_[i]); back_[i] = std::pow (10.0, -3.0 * ring[i] * 1.0e-3 / 1.9); }
        dark_ = 1.0 - std::exp (-w (4300.0) / fs); thin_ = 1.0 - std::exp (-w (95.0) / fs); for (auto& s : in_) s.set (lowPass (6200.0, 0.6), fs); for (auto& s : cut_) s.set (highPass (170.0), fs); clear();
    }
    void clear() noexcept { for (auto& l : pass_) l.clear(); for (auto& l : ring_) l.clear(); for (auto& s : in_) s.clear(); for (auto& s : cut_) s.clear(); d_.fill (0.0); t_.fill (0.0); }
    void process (double l, double r, double& outL, double& outR) noexcept
    {
        double x[2] { cut_[0].process (in_[0].process (l)), cut_[1].process (in_[1].process (r)) };
        for (size_t i = 0; i < 6; ++i) { double& v = x[i / 3]; auto& p = pass_[i]; const double old = p.ago (passMs_[i] - 1), in = v - 0.61 * old; p.put (in); v = old + 0.61 * in; }
        double e[4]; for (size_t i = 0; i < 4; ++i) e[i] = ring_[i].ago (ringMs_[i] - 1);
        for (size_t i = 0; i < 4; ++i) { d_[i] += dark_ * (e[i] - d_[i]); t_[i] += thin_ * (d_[i] - t_[i]); }
        const double a = d_[0] - t_[0], b = d_[1] - t_[1], c = d_[2] - t_[2], d = d_[3] - t_[3];
        ring_[0].put (x[0] + back_[0] * 0.5 * (a + b + c + d)); ring_[1].put (0.8 * x[0] + back_[1] * 0.5 * (a - b + c - d)); ring_[2].put (x[1] + back_[2] * 0.5 * (a + b - c - d)); ring_[3].put (0.8 * x[1] + back_[3] * 0.5 * (a - b - c + d));
        outL = 0.62 * (e[0] - 0.7 * e[3] + 0.4 * e[2]); outR = 0.62 * (e[2] - 0.7 * e[1] + 0.4 * e[0]);
    }
private:
    std::array<Line, 6> pass_; std::array<Line, 4> ring_; std::array<int, 6> passMs_ {}; std::array<int, 4> ringMs_ {}; std::array<double, 4> back_ {}, d_ {}, t_ {}; std::array<Section, 2> in_, cut_; double dark_ = 0.3, thin_ = 0.01;
};

class TwoTen final : public Effect
{
public:
    explicit TwoTen (const std::vector<ParamSpec>& specs) { for (size_t i = 0; i < (size_t) params; ++i) front_[i] = specs[i].def; }
    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate; for (auto& s : sides_) s.prepare (fs_); for (auto& l : sway_) l.prepare ((int) (0.020 * fs_)); room_.prepare (fs_);
        for (auto& s : slow_) s.prepare (fs_ / kGrid, 14.0); for (auto& s : quick_) s.prepare (fs_, 6.0); ready_ = true; reset();
    }
    void reset() noexcept override
    {
        if (! ready_) return;
        steer(); for (auto& s : slow_) s.snap (s.target()); for (auto& s : quick_) s.snap (s.target());
        for (auto& s : sides_) s.clear(); for (auto& l : sway_) l.clear(); room_.clear(); turn(); phase_ = 0.0; count_ = 0; rest_ = 0;
    }
    void setParameter (int index, float value) noexcept override { if (index >= 0 && index < params) { front_[(size_t) index] = value; steer(); } }
    double tailSeconds() const noexcept override { return 2.5; }

    void process (Block& b) noexcept override
    {
        if (! ready_) return;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--count_ <= 0) { count_ = kGrid; for (auto& s : slow_) { if (s.moving()) s.next(); else s.snap (s.target()); } turn(); }
            for (auto& s : quick_) s.next();
            double x[2] { b.left[i], b.right[i] }; for (double& v : x) if (! (std::abs (v) < 1.0e3)) v = 0.0;
            for (size_t k = 0; k < 2; ++k) x[k] = loudness_ * sides_[k].front (x[k] * kInputVolts, drive_, quick_[dirt].value());
            const double wet = quick_[hall].value();
            if (wet > 1.0e-6 || front_[reverb] > 0.0f || rest_ > 0) { double l, r; room_.process (x[0], x[1], l, r); x[0] += wet * l; x[1] += wet * r; }

            // One wave for both sides: a triangle with round corners
            phase_ += turn_; if (phase_ >= 1.0) phase_ -= 1.0;
            const double wave = std::asin (0.95 * std::sin (2.0 * kPi * phase_)) / 1.2532358975;
            for (size_t k = 0; k < 2; ++k) { sway_[k].put (x[k]); const double plain = quick_[k == 0 ? plainL : plainR].value(), moved = quick_[k == 0 ? movedL : movedR].value(); x[k] = plain * x[k] + (moved > 1.0e-7 ? moved * sway_[k].ago (std::max (2.0, middle_ + swing_ * wave)) : 0.0); }

            const double open[3] { quick_[toSpeaker].value(), quick_[toLine].value(), quick_[toEars].value() }; double y[2] { 0.0, 0.0 };
            if (open[0] > 0.0) for (size_t k = 0; k < 2; ++k) y[k] += open[0] * sides_[k].loud (x[k]);
            if (open[1] + open[2] > 0.0) { const double p[2] { sides_[0].picture (x[0]), sides_[1].picture (x[1]) }; for (size_t k = 0; k < 2; ++k) y[k] += open[1] * kLineTrim * sides_[k].line (p[k]) + open[2] * kEarTrim * (sides_[k].near (p[k]) + sides_[k].far (p[1 - k])); }
            const double g = quick_[gain].value(); b.left[i] = boundedOutput (g * y[0]); b.right[i] = boundedOutput (g * y[1]);
        }
    }
private:
    enum Slow { kBass, kMiddle, kTreble, kShine, kLoud, kDrive, kTurn, kMid, kSwing, slows };
    enum Quick { dirt, hall, plainL, plainR, movedL, movedR, toSpeaker, toLine, toEars, gain, quicks };
    void steer() noexcept
    {
        const auto db = [] (double x) { return std::pow (10.0, x / 20.0); };
        const auto turned = [this] (Param p, double down, double up) { const double x = front_[p] - 5.0; return x * (x < 0.0 ? down : up); };
        slow_[kBass].set (turned (bass, 2.5, 1.5)); slow_[kMiddle].set (turned (middle, 1.6, 1.0)); slow_[kTreble].set (turned (treble, 2.6, 1.3)); slow_[kShine].set (front_[bright] > 0.5f ? 7.0 : 0.0);
        const double v = 0.1 * front_[volume]; slow_[kLoud].set (v > 0.0 ? 200.0 * std::pow (v, 1.7) : 0.0);
        slow_[kDrive].set (10.0 + 5.2 * front_[distortion]);
        const int mode = (int) std::lround (front_[chorus]); const double hz = mode == fixed ? 0.62 : 0.3 * std::pow (30.0, 0.1 * front_[speed]), deep = 0.1 * front_[depth];
        slow_[kTurn].set (hz / fs_); slow_[kMid].set ((mode == vibrato ? 4.0 : 5.4) * 1.0e-3 * fs_);
        slow_[kSwing].set ((mode == vibrato ? std::min (3.2, deep * 27.0 / (2.0 * kPi * hz)) : mode == fixed ? 1.9 : 3.0 * deep * std::min (1.0, 0.9 / hz)) * 1.0e-3 * fs_);
        quick_[dirt].set (std::min (1.0, 4.0 * front_[distortion])); quick_[hall].set (0.085 * front_[reverb] * (0.3 + 0.07 * front_[reverb]));
        const bool right = mode == manual || mode == fixed, both = mode == vibrato; quick_[plainL].set (both ? 0.0 : 1.0); quick_[plainR].set (both || right ? 0.0 : 1.0); quick_[movedL].set (both ? 1.0 : 0.0); quick_[movedR].set (both || right ? 1.0 : 0.0);
        const int way = (int) std::lround (front_[output]); quick_[toSpeaker].set (way == speaker ? 1.0 : 0.0); quick_[toLine].set (way == line ? 1.0 : 0.0); quick_[toEars].set (way == ears ? 1.0 : 0.0);
        quick_[gain].set (kTrim * db (front_[level]));
    }
    void turn() noexcept
    {
        const auto db = [] (double x) { return std::pow (10.0, x / 20.0); };
        const std::array<double, 4> want { slow_[kBass].value(), slow_[kMiddle].value(), slow_[kTreble].value(), slow_[kShine].value() };
        if (want != toned_ || ! hasTone_) { toned_ = want; hasTone_ = true; for (auto& s : sides_) s.tone (db (want[0]), db (want[1]), db (want[2]), db (want[3])); }
        loudness_ = slow_[kLoud].value(); drive_ = db (slow_[kDrive].value()); turn_ = slow_[kTurn].value(); middle_ = slow_[kMid].value(); swing_ = std::min (slow_[kSwing].value(), middle_ - 4.0);
        rest_ = quick_[hall].value() > 1.0e-6 ? (int) (2.5 * fs_ / kGrid) : std::max (0, rest_ - 1);
    }
    static constexpr double kTrim = 0.38, kLineTrim = 0.123, kEarTrim = 0.263;
    std::array<float, params> front_ {}; std::array<Side, 2> sides_; std::array<Line, 2> sway_; Room room_; std::array<dsp::Smoother, slows> slow_; std::array<dsp::Smoother, quicks> quick_; std::array<double, 4> toned_ {};
    double fs_ = 48000.0, phase_ = 0.0, turn_ = 0.0, middle_ = 200.0, swing_ = 0.0, loudness_ = 1.0, drive_ = 1.0; int count_ = 0, rest_ = 0; bool ready_ = false, hasTone_ = false;
};
} // namespace

double lineOut (double hz) noexcept { return std::abs (at (kHollow, hz) * at (kDull, hz) * at (kLine, hz)); }
double phones (double hz, bool across) noexcept { return std::abs (at (kHollow, hz) * at (kDull, hz) * at (across ? kFar : kNear, hz)); }
double intoLoudspeaker (double hz) noexcept { return std::abs (at (kCone, hz) * at (kCoil, hz)) * 3.2 / (3.2 + kInside); }

void registerTwoTen (Registry& registry)
{
    EffectInfo info; info.id = "amp.two-ten-40"; info.name = "Two Ten Chorus 40"; info.category = "Amp"; info.reference = "Roland JC-40"; info.method = Method::behavioural;
    info.note = "Both inputs with Bright, tone, Distortion, reverb, vibrato and chorus on each side, both power amplifiers, Line Out and Phones. The amplifier is a computer between converters, unlike the JC-120. From the makers' service notes: the end of the converters, the order of the parts, the power amplifiers with their feedback from the current, the filter of Line Out and Phones with all its values. From the manual: the plain sound left and the delayed one right in the chorus, and that Speed and Depth do nothing at Fixed. The program is not published, so the curves of tone and Bright, the clippers of Distortion, the reverb, the speeds, depths and delays are ours, and that vibrato is on both sides. Nothing is plugged into the effect loop. Output chooses what is heard: the power amplifiers, for a cabinet behind it, or Line Out or Phones, which need none. Output and Level are added.";
    const auto dial = [&info] (const char* id, const char* name, float def) { ParamSpec p; p.id = id; p.name = name; p.max = 10.0f; p.def = def; info.params.push_back (p); };
    const auto key = [&info] (const char* id, const char* name, std::vector<std::string> choices, float def) { ParamSpec p; p.id = id; p.name = name; p.unit = Unit::choice; p.choices = std::move (choices); p.max = (float) (p.choices.size() - 1); p.def = def; info.params.push_back (p); };
    key ("bright", "Bright", { "Off", "On" }, 0.0f); dial ("volume", "Volume", 2.5f); dial ("treble", "Treble", 5.0f); dial ("middle", "Middle", 5.0f); dial ("bass", "Bass", 5.0f); dial ("distortion", "Distortion", 0.0f); dial ("reverb", "Reverb", 2.0f); dial ("speed", "Speed", 5.0f); dial ("depth", "Depth", 5.0f);
    key ("chorus", "Vib / Chorus", { "Vib", "Off", "Manual", "Fixed" }, 3.0f); key ("output", "Output", { "Loudspeakers", "Line Out", "Phones" }, 0.0f);
    ParamSpec p; p.id = "level"; p.name = "Level"; p.unit = Unit::decibel; p.min = -60.0f; p.max = 20.0f; p.def = 0.0f; info.params.push_back (p);
    const auto specs = info.params; registry.add ({ std::move (info), [specs] { return std::make_unique<TwoTen> (specs); } });
}
} // namespace mr::amp::ten
