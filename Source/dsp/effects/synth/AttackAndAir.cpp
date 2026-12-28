// A short recorded-sounding attack and a synthesised rest, put together as one note. Two tones of two partials each;
// one of seven structures says for each tone which partial is a synthesiser (S), which an attack wave (P), and
// whether the second is heard itself or as the product of both (ring).
//
// What was published and is followed: the list of structures; that the wave generator only ever makes a pulse and
// the saw is made from it behind the filter, by multiplying with a cosine; that attack waves pass no filter; five
// stages for loudness and filter, a pitch envelope of five levels and four times; eight chorus types; an equaliser
// and a chorus for each tone, one reverb for all. The attack waves are computed below from modes, combs and noise.
//
// The player's own recordings can take the place of the first attack wave of each tone (OwnWaves.h): up to four files.
#include "Instrument.h"
#include "OwnWaves.h"

#include <cstdint>
#include <cstring>
#include <memory>
#include <string>

namespace mr::synth
{
namespace
{
constexpr double kTwoPi = 6.283185307179586;
constexpr int kTick = 16, kBodies = 20, kTaps = 26, kOwn = 4;

// --- Attack waves ------------------------------------------------------------------------------------------------
enum A { aHammer, aFelt, aBreath, aChiff, aNylon, aSteel, aBow, aChime, aBell, aClick, aSpit, aWood, aMetal, aSkin, aTap, aSlap, aBlock, aHarp, aClack, aScrape, aSteam, aCoin,
         aAirLoop, aVoices, aStrings, aWind, aRotor, aGlass, numAttacks };
const char* const kAttackNames[] = { "Hammer", "Felt", "Breath", "Chiff", "Nylon pluck", "Steel pluck", "Bow", "Chime", "Small bell", "Click", "Spit", "Wood bar", "Metal bar", "Skin", "Glass tap", "Slap", "Hollow block", "Harp", "Key clack", "Scrape", "Steam", "Coin",
    "Air, loop", "Voices, loop", "Strings, loop", "Wind, loop", "Rotor, loop", "Glass, loop" };
static_assert (std::size (kAttackNames) == numAttacks);

struct Attack { bool loop = false; float follow = 1.0f; double root = 261.6255653; std::array<std::vector<float>, 3> at; std::array<int, 3> size {}; double from = -1.0, to = 0.0; };   // sizes without the guards: one before, three after. from: of a recording that loops only in part, below 0 the whole wave

class Maker
{
public:
    static constexpr double kRate = 48000.0, kC = 261.6255653;
    std::vector<double> x; double root = kC;
    Maker (double seconds, uint32_t seed) : x ((size_t) (seconds * kRate)), n_ (seed * 2654435u + 77u) {}
    double chance() noexcept { n_ ^= n_ << 13; n_ ^= n_ >> 17; n_ ^= n_ << 5; return (double) n_ / 4294967296.0; }

    // One mode: a rotating pair, damped. `t60` in seconds, `late`: it rises this long.
    void mode (double hz, double amp, double t60, double late = 0.0)
    {
        if (hz > 15000.0) return; const double d = std::exp (-6.908 / (t60 * kRate)), c = std::cos (kTwoPi * hz / kRate) * d, s = std::sin (kTwoPi * hz / kRate) * d, p = kTwoPi * chance(); double u = amp * std::cos (p), v = amp * std::sin (p); const size_t n = (size_t) std::min ((double) x.size(), 2.0 * t60 * kRate + 1.0);      // to -120 dB
        for (size_t i = 0; i < n; ++i) { const double r = late > 0.0 ? 1.0 - std::exp (-(double) i / (late * kRate)) : 1.0; x[i] += r * v; const double t = u * c - v * s; v = v * c + u * s; u = t; }
    }
    // A string touched at `place` of its length: the comb of the touch, stiffness, losses that grow with frequency.
    void string (double place, double soft, double t60, double loss, double stiff, double amp = 1.0) { for (int k = 1; k < 56; ++k) { const double hz = root * k * std::sqrt (1.0 + stiff * k * k); mode (hz, amp * std::abs (std::sin (0.5 * kTwoPi * k * place)) / std::pow (k, 0.9) * std::exp (-k * soft), t60 / (1.0 + loss * k * k * 0.01 + 0.06 * k)); } }
    // Noise through a two-pole band, with a rise and a fall. The wave is a ring if `around`, so a loop has no seam.
    void gust (double hz, double q, double amp, double rise, double t60, bool around = false)
    {
        std::vector<double> w (x.size()); for (auto& v : w) v = 2.0 * chance() - 1.0; const double r = std::exp (-0.5 * kTwoPi * hz / (q * kRate)), a = 2.0 * r * std::cos (kTwoPi * hz / kRate), b = -r * r, g = (1.0 - r * r) * 0.8 * std::sqrt (q); double y1 = 0.0, y2 = 0.0, x1 = 0.0, x2 = 0.0;
        for (int turn = around ? 0 : 1; turn < 2; ++turn) for (size_t i = 0; i < x.size(); ++i) { const double y = g * (w[i] - x2) + a * y1 + b * y2; x2 = x1; x1 = w[i]; y2 = y1; y1 = y; if (turn == 1) { const double t = (double) i / kRate; x[i] += around ? amp * y : amp * y * (1.0 - std::exp (-t / std::max (rise, 1.0e-5))) * std::exp (-6.908 * t / t60); } }
    }
    // For loops: a line that fits a whole number of times.
    void line (double hz, double amp) { const double bins = std::round (hz * (double) x.size() / kRate); if (bins >= 1.0) mode (bins * kRate / (double) x.size(), amp, 1.0e9); }

    Attack done (bool loop, float follow)
    {
        Attack a; a.loop = loop; a.follow = follow; a.root = root; double peak = 1e-9, power = 1e-12; for (const double v : x) { peak = std::max (peak, std::abs (v)); power += v * v; } const double g = loop ? 0.26 / std::sqrt (power / (double) x.size()) : 0.8 / peak; const size_t n = x.size();
        std::array<double, 63> kernel {}; for (int j = -31; j <= 31; ++j) { const double u = 0.5 * kTwoPi * 0.45 * j; kernel[(size_t) (j + 31)] = 0.45 * (j == 0 ? 1.0 : std::sin (u) / u) * (0.42 + 0.5 * std::cos (kTwoPi * j / 64.0) + 0.08 * std::cos (2.0 * kTwoPi * j / 64.0)); }
        for (size_t i = 0; i < n; ++i) x[i] *= loop ? g : g * std::min (1.0, (double) (n - 1 - i) / 900.0); auto now = x;
        for (size_t l = 0; l < 3; ++l)
        {
            const int m = (int) now.size(); a.size[l] = m; a.at[l].assign ((size_t) m + 4, 0.0f); for (int i = -1; i < m + 3; ++i) if (loop || (i >= 0 && i < m)) a.at[l][(size_t) (i + 1)] = (float) now[(size_t) ((i + m) % m)];
            std::vector<double> half ((size_t) m / 2); for (int i = 0; i < m / 2; ++i) { double s = 0.0; for (int j = -31; j <= 31; ++j) { int at = 2 * i + j; if (loop) at = (at + m) % m; else if (at < 0 || at >= m) continue; s += kernel[(size_t) (j + 31)] * now[(size_t) at]; } half[(size_t) i] = s; } now = std::move (half);
        }
        return a;
    }
private:
    uint32_t n_;
};

Attack attack (int a)
{
    static constexpr double lengths[] { 0.6, 0.6, 0.35, 0.28, 0.5, 0.5, 0.4, 0.8, 0.7, 0.05, 0.2, 0.3, 0.7, 0.3, 0.35, 0.25, 0.15, 0.7, 0.08, 0.3, 0.4, 0.5, 0.75, 0.75, 0.75, 0.75, 0.75, 0.75 };
    Maker m (lengths[a], (uint32_t) a + 1u); const double c = Maker::kC; const double bin = Maker::kRate / (double) m.x.size();
    if (a >= aAirLoop) m.root = std::round (c / bin) * bin;
    const auto modes = [&] (std::initializer_list<std::pair<double, double>> all, double base, double t60, double tilt) { for (const auto& [r, amp] : all) m.mode (base * r, amp, t60 / std::pow (r, tilt)); };
    switch (a)
    {
        case aHammer: m.string (0.12, 0.05, 0.9, 1.0, 0.00035); m.gust (380, 1.2, 0.5, 0.0004, 0.06); m.gust (2600, 0.8, 0.16, 0.0002, 0.03); return m.done (false, 1.0f);
        case aFelt:   m.string (0.14, 0.22, 0.8, 1.5, 0.0003); m.gust (260, 1.0, 0.4, 0.001, 0.08); return m.done (false, 1.0f);
        case aBreath: for (int k = 1; k < 5; ++k) m.gust (c * k, 14.0, 0.9 / k, 0.025, 0.42); m.gust (3400, 0.9, 0.5, 0.012, 0.3); m.mode (c, 0.22, 0.5, 0.05); return m.done (false, 1.0f);
        case aChiff:  m.mode (c, 0.5, 0.7, 0.045); m.mode (c * 2.02, 0.5, 0.12, 0.008); m.mode (c * 3.05, 0.5, 0.09, 0.005); m.mode (c * 5.1, 0.2, 0.06, 0.003); m.gust (2100, 1.4, 0.7, 0.006, 0.12); return m.done (false, 1.0f);
        case aNylon:  m.string (0.21, 0.13, 0.6, 1.6, 0.00005); m.gust (190, 3.0, 0.3, 0.0005, 0.07); return m.done (false, 1.0f);
        case aSteel:  m.string (0.09, 0.015, 0.8, 0.35, 0.00012); m.gust (5200, 1.0, 0.25, 0.0002, 0.012); return m.done (false, 1.0f);
        case aBow:    for (int k = 1; k < 26; ++k) m.mode (c * k * (1.0 + 0.004 * (m.chance() - 0.5)), 1.0 / k, 0.8, 0.012 + 0.05 * m.chance()); m.gust (1500, 0.8, 0.5, 0.004, 0.1); m.gust (4200, 1.0, 0.3, 0.008, 0.16); return m.done (false, 1.0f);
        case aChime:  modes ({ { 1, 0.6 }, { 2.0, 0.35 }, { 3.0, 0.45 }, { 4.16, 0.5 }, { 5.43, 0.3 }, { 6.79, 0.26 }, { 8.21, 0.16 } }, c * 2.0, 1.1, 0.45); return m.done (false, 1.0f);
        case aBell:   modes ({ { 0.5, 0.2 }, { 1, 0.6 }, { 1.19, 0.4 }, { 1.5, 0.22 }, { 2, 0.55 }, { 2.51, 0.22 }, { 2.66, 0.2 }, { 3.01, 0.26 }, { 4.17, 0.22 }, { 5.43, 0.15 }, { 6.8, 0.1 } }, c * 2.0, 1.0, 0.7); return m.done (false, 1.0f);
        case aClick:  m.gust (3100, 2.0, 1.0, 0.00005, 0.012); m.mode (1240, 0.5, 0.012); return m.done (false, 0.3f);
        case aSpit:   for (int k = 1; k < 20; ++k) m.mode (c * k * (0.985 + 0.0006 * k), std::exp (-std::pow ((k - 5.0) / 5.0, 2)) + 0.4 / k, 0.13, 0.004 + 0.0015 * k); m.gust (900, 1.4, 0.7, 0.002, 0.06); return m.done (false, 1.0f);
        case aWood:   modes ({ { 1, 1.0 }, { 3.93, 0.45 }, { 9.24, 0.2 } }, c, 0.32, 0.9); m.gust (1100, 1.2, 0.35, 0.0003, 0.02); return m.done (false, 1.0f);
        case aMetal:  modes ({ { 1, 0.9 }, { 2.756, 0.55 }, { 5.404, 0.4 }, { 8.933, 0.24 }, { 13.34, 0.12 } }, c, 1.2, 0.5); m.gust (6000, 1.5, 0.2, 0.0002, 0.012); return m.done (false, 1.0f);
        case aSkin:   modes ({ { 1, 1.0 }, { 1.594, 0.6 }, { 2.136, 0.4 }, { 2.296, 0.35 }, { 2.653, 0.25 }, { 2.918, 0.2 }, { 3.6, 0.15 } }, c * 0.75, 0.3, 0.8); m.gust (1700, 0.7, 0.5, 0.0004, 0.03); return m.done (false, 1.0f);
        case aTap:    modes ({ { 1, 0.7 }, { 2.32, 0.4 }, { 4.25, 0.35 }, { 6.63, 0.2 }, { 9.38, 0.1 } }, c * 3.0, 0.35, 0.5); m.gust (4600, 2.0, 0.3, 0.0001, 0.01); return m.done (false, 1.0f);
        case aSlap:   m.string (0.05, 0.01, 0.35, 1.2, 0.0004); m.gust (2300, 0.7, 0.8, 0.0003, 0.02); m.gust (700, 2.0, 0.4, 0.0005, 0.04); return m.done (false, 1.0f);
        case aBlock:  modes ({ { 1, 1.0 }, { 1.52, 0.5 }, { 2.71, 0.25 } }, c * 2.0, 0.09, 0.4); m.gust (2000, 1.6, 0.3, 0.0002, 0.012); return m.done (false, 1.0f);
        case aHarp:   m.string (0.31, 0.07, 1.0, 0.9, 0.00002); m.gust (320, 2.0, 0.12, 0.001, 0.05); return m.done (false, 1.0f);
        case aClack:  m.gust (1450, 2.2, 0.9, 0.0002, 0.025); m.mode (410, 0.5, 0.04); m.gust (5200, 1.2, 0.35, 0.0001, 0.01); return m.done (false, 0.3f);
        case aScrape: for (int g = 0; g < 9; ++g) { Maker one (0.03, (uint32_t) (900 + g)); one.gust (2400 + 260 * g, 3.0, 1.0, 0.0005, 0.02); const size_t at = (size_t) ((0.004 + 0.021 * g) * Maker::kRate); for (size_t i = 0; i < one.x.size() && at + i < m.x.size(); ++i) m.x[at + i] += one.x[i] * (0.5 + 0.06 * g); } return m.done (false, 0.5f);
        case aSteam:  m.gust (5200, 0.7, 1.0, 0.03, 0.34); m.gust (2300, 1.0, 0.5, 0.015, 0.3); return m.done (false, 0.4f);
        case aCoin:   modes ({ { 1, 0.6 }, { 1.007, 0.5 }, { 1.71, 0.5 }, { 2.43, 0.42 }, { 3.38, 0.34 }, { 4.44, 0.2 } }, c * 8.0, 0.7, 0.4); return m.done (false, 1.0f);
        case aAirLoop: for (int k = 1; k < 5; ++k) m.gust (m.root * k, 22.0 * k, 0.9 / k, 0, 1, true); m.gust (3000, 0.8, 0.16, 0, 1, true); return m.done (true, 1.0f);
        case aVoices: for (int k = 1; k < 26; ++k) { const double hz = m.root * k, f = 1.0 / (1.0 + std::pow ((hz - 520.0) / 190.0, 2)) + 0.5 / (1.0 + std::pow ((hz - 1050.0) / 190.0, 2)) + 0.13 / (1.0 + std::pow ((hz - 2700.0) / 420.0, 2)) + 0.012; for (int v = -2; v <= 2; ++v) m.line (hz + bin * v, f / std::sqrt (k) * (0.4 + 0.6 * m.chance())); } m.gust (2600, 0.9, 0.05, 0, 1, true); return m.done (true, 1.0f);
        case aStrings: for (int k = 1; k < 44; ++k) for (int v = -1; v <= 1; ++v) m.line (m.root * k + bin * v * (k < 12 ? 1 : 2), 1.0 / k / (1.0 + k * 0.03) * (0.5 + 0.5 * m.chance())); m.gust (3800, 0.8, 0.035, 0, 1, true); return m.done (true, 1.0f);
        case aWind:   m.gust (900, 1.6, 0.8, 0, 1, true); m.gust (2700, 2.2, 0.35, 0, 1, true); m.gust (260, 1.2, 0.5, 0, 1, true); return m.done (true, 0.6f);
        case aRotor:  for (const auto& [k, amp] : { std::pair { 1, 1.0 }, { 2, 0.7 }, { 3, 0.55 }, { 4, 0.3 }, { 6, 0.2 }, { 8, 0.25 } }) { m.line (m.root * k, amp); m.line (m.root * k + bin * 5, amp * 0.28); m.line (m.root * k - bin * 5, amp * 0.28); } return m.done (true, 1.0f);
        default:      for (const auto& [r, amp] : { std::pair { 1.0, 1.0 }, { 2.0, 0.35 }, { 2.32, 0.18 }, { 4.25, 0.22 }, { 6.63, 0.1 } }) { m.line (m.root * r, amp); m.line (m.root * r + bin, amp * 0.6); } return m.done (true, 1.0f);
    }
}
const std::vector<Attack>& attacks() { static const std::vector<Attack> all = [] { std::vector<Attack> v; for (int a = 0; a < numAttacks; ++a) v.push_back (attack (a)); return v; }(); return all; }

// --- Tones -------------------------------------------------------------------------------------------------------
struct Five { float t1, l1, t2, l2, t3, l3, t4, sus, t5; };                          // five times, four levels; it starts and ends at nothing
struct Bend { float l0, t1, l1, t2, l2, t3, sus, t4, end; };                         // semitones and seconds
constexpr Five strike (float d, float rel = 0.12f) { return { 0.001f, 1, d * 0.12f, 0.72f, d * 0.33f, 0.38f, d * 0.55f, 0, rel }; }
constexpr Five hold (float a, float rel = 0.12f)   { return { a, 1, 0.05f, 1, 0.05f, 1, 0.05f, 1, rel }; }
constexpr Five pad (float a, float d, float s, float rel) { return { a, 0.9f, a * 0.4f, 1, d, 0.5f + 0.5f * s, d, s, rel }; }
constexpr Five late (float wait, float a, float s, float rel) { return { wait, 0.08f, a, 1, 0.3f, 0.5f + 0.5f * s, 0.6f, s, rel }; }   // comes in behind the attack
constexpr Bend kLevel { 0, 0.01f, 0, 0.01f, 0, 0.01f, 0, 0.01f, 0 }, kScoop { -0.9f, 0.05f, 0.12f, 0.06f, 0, 0.01f, 0, 0.1f, 0 }, kDrop { 9, 0.02f, 3, 0.05f, 0.6f, 0.1f, 0, 0.1f, 0 };

enum Osc { square, saw };
struct Part { Osc osc; int att; float semi, cents, width, pwm, cut, res, track, env; Five tvf, tva; float level; };        // cut: the note it opens to; env in semitones; res 0 to 30
struct Tone { int structure; Part a, b; Bend pitch; float vibrato, lfo2, wobble; int chorus; float rate, depth, balance, low, high, level; };
struct Recipe { const char* name; Tone upper, lower; int reverb; float space, gain; };
enum Ch { cOff, cChorus1, cChorus2, cFlanger1, cFlanger2, cFeedback, cTremolo, cChorusTremolo, cDimension };
enum Rv { rOff, rSmall, rMedium, rHall, rChapel, rGate, rReverse, rCross, rSlap };

constexpr Part hit (int att, float level, Five e, float semi = 0) { return { saw, att, semi, 0, 0, 0, 100, 4, 0.5f, 12, e, e, level }; }
constexpr Part tone (Osc o, float cents, float width, float cut, float res, float env, Five f, Five a, float level, float semi = 0, float pwm = 0) { return { o, aFelt, semi, cents, width, pwm, cut, res, 0.5f, env, f, a, level }; }

const Recipe kRecipes[] {
    { "First light", { 3, hit (aChiff, 0.9f, hold (0.001f, 0.2f)), tone (saw, 3, 0, 78, 6, 22, late (0.06f, 0.5f, 0.5f, 0.7f), late (0.05f, 0.25f, 0.8f, 0.8f), 0.8f), kLevel, 0.03f, 0.4f, 0, cChorus1, 0.6f, 0.5f, 0.45f, 0, 2, 1 }, { 1, tone (square, -4, 30, 74, 8, 16, pad (0.6f, 1.5f, 0.4f, 1.0f), pad (0.25f, 1.2f, 0.8f, 1.0f), 0.6f, 0, 35), tone (saw, 5, 0, 70, 4, 14, pad (0.9f, 1.5f, 0.5f, 1.0f), pad (0.35f, 1.5f, 0.8f, 1.1f), 0.6f), kLevel, 0.02f, 0.3f, 2, cDimension, 0.3f, 0.6f, 0.5f, 1, 0, 0.8f }, rHall, 0.3f, 0.174f },
    { "Glass morning", { 3, hit (aChime, 0.9f, strike (1.6f, 0.6f)), tone (square, 4, 20, 88, 5, 12, strike (2.5f, 0.8f), pad (0.02f, 1.5f, 0.45f, 0.9f), 0.6f), kLevel, 0, 0.5f, 0, cChorus2, 0.5f, 0.5f, 0.5f, -1, 3, 0.9f }, { 6, hit (aTap, 0.6f, strike (0.8f, 0.5f)), hit (aVoices, 0.8f, pad (0.5f, 1.0f, 0.8f, 1.4f)), kLevel, 0.04f, 0.4f, 0, cDimension, 0.3f, 0.6f, 0.5f, 0, 1, 0.9f }, rHall, 0.36f, 0.29f },
    { "Felt and air", { 3, hit (aHammer, 1, strike (1.2f, 0.25f)), tone (saw, 0, 0, 66, 2, 30, strike (2.2f, 0.3f), strike (5.0f, 0.3f), 0.8f), kLevel, 0, 0.5f, 0, cChorus1, 0.4f, 0.3f, 0.25f, 1, 1, 1 }, { 6, hit (aFelt, 0.7f, strike (1.5f, 0.3f)), hit (aAirLoop, 0.5f, pad (0.25f, 2.0f, 0.5f, 0.8f)), kLevel, 0, 0.5f, 0, cOff, 0.5f, 0.3f, 0.3f, 0, 2, 0.7f }, rMedium, 0.22f, 0.54f },
    { "Struck wire", { 4, hit (aSteel, 0.3f, strike (2.4f, 0.3f)), tone (square, 0, 0, 92, 10, 10, strike (2.4f, 0.3f), strike (4.0f, 0.4f), 2.2f, 7), kLevel, 0, 0.5f, 0, cChorus2, 0.7f, 0.4f, 0.4f, 0, 1, 1.7f }, { 3, hit (aHarp, 0.45f, strike (1.4f, 0.4f)), tone (square, -6, 40, 76, 12, 18, strike (2.4f, 0.4f), strike (5.0f, 0.5f), 1.1f, -12), kLevel, 0, 0.5f, 0, cChorus1, 0.5f, 0.4f, 0.4f, 1, 0, 0.55f }, rMedium, 0.26f, 0.4f },
    { "Night choir", { 6, hit (aVoices, 1, pad (0.35f, 1.0f, 0.85f, 1.0f)), hit (aAirLoop, 0.5f, pad (0.6f, 1.0f, 0.8f, 1.3f), 12), kScoop, 0.10f, 0.4f, 0, cChorus2, 0.5f, 0.6f, 0.5f, 0, 1, 1 }, { 1, tone (square, -5, 45, 68, 3, 10, pad (0.7f, 1.0f, 0.6f, 1.0f), pad (0.5f, 1.0f, 0.8f, 1.2f), 0.6f, 0, 40), tone (saw, 6, 0, 64, 2, 12, pad (1.0f, 1.0f, 0.6f, 1.0f), pad (0.7f, 1.0f, 0.8f, 1.2f), 0.5f, -12), kLevel, 0.05f, 0.25f, 2, cDimension, 0.3f, 0.6f, 0.5f, 2, -1, 0.7f }, rChapel, 0.42f, 0.19f },
    { "Nylon room", { 3, hit (aNylon, 0.7f, strike (1.4f, 0.12f)), tone (square, 0, 55, 62, 4, 30, strike (1.3f, 0.15f), strike (3.6f, 0.16f), 1.0f), kLevel, 0, 0.5f, 0, cOff, 0.5f, 0.3f, 0.3f, 1, 1, 1 }, { 3, hit (aHarp, 0.5f, strike (1.0f, 0.2f)), tone (saw, 4, 0, 58, 2, 26, strike (1.0f, 0.2f), strike (2.0f, 0.2f), 0.4f), kLevel, 0, 0.5f, 0, cChorus1, 0.5f, 0.4f, 0.4f, 0, 0, 0.6f }, rSmall, 0.3f, 0.4f },
    { "Brass rise", { 3, hit (aSpit, 0.8f, hold (0.001f, 0.1f)), tone (saw, 0, 0, 66, 5, 36, { 0.03f, 0.75f, 0.09f, 1, 0.3f, 0.8f, 0.8f, 0.6f, 0.2f }, { 0.02f, 0.8f, 0.08f, 1, 0.3f, 0.9f, 0.6f, 0.85f, 0.14f }, 0.9f), kScoop, 0.05f, 0.4f, 0, cChorus1, 0.5f, 0.3f, 0.35f, 0, 2, 1 }, { 1, tone (saw, 7, 0, 62, 3, 34, pad (0.09f, 0.6f, 0.55f, 0.2f), pad (0.05f, 0.5f, 0.85f, 0.18f), 0.8f), tone (saw, -7, 0, 62, 3, 34, pad (0.12f, 0.6f, 0.55f, 0.2f), pad (0.06f, 0.5f, 0.85f, 0.18f), 0.8f), kScoop, 0.05f, 0.4f, 0, cChorus2, 0.4f, 0.4f, 0.4f, 2, 0, 0.8f }, rMedium, 0.2f, 0.153f },
    { "Bowed ensemble", { 3, hit (aBow, 0.8f, hold (0.02f, 0.25f)), tone (saw, 4, 0, 88, 2, 14, pad (0.3f, 1.0f, 0.6f, 0.5f), late (0.05f, 0.3f, 0.9f, 0.45f), 0.8f), kLevel, 0.14f, 0.4f, 0, cChorus2, 0.6f, 0.6f, 0.5f, 0, 2, 1 }, { 6, hit (aStrings, 0.9f, pad (0.18f, 0.6f, 0.9f, 0.6f)), hit (aStrings, 0.4f, pad (0.3f, 0.6f, 0.9f, 0.7f), 12), kLevel, 0.06f, 0.4f, 0, cDimension, 0.4f, 0.7f, 0.5f, 1, 0, 0.9f }, rHall, 0.32f, 0.175f },
    { "Wood and water", { 3, hit (aWood, 0.5f, strike (1.2f, 0.3f)), tone (square, 0, 0, 60, 18, 34, strike (0.7f, 0.3f), strike (2.4f, 0.4f), 0.8f, 12), kLevel, 0, 0.5f, 0, cChorusTremolo, 1.4f, 0.4f, 0.4f, 0, 1, 1 }, { 4, hit (aMetal, 0.22f, strike (2.6f, 0.6f)), tone (square, 3, 0, 84, 8, 10, strike (1.2f, 0.6f), strike (3.4f, 0.7f), 2.2f, 5), kLevel, 0, 0.5f, 0, cFlanger1, 0.2f, 0.5f, 0.35f, -2, 2, 1.6f }, rCross, 0.24f, 0.32f },
    { "Slap and square", { 3, hit (aSlap, 0.9f, strike (0.5f, 0.06f)), tone (square, 0, 0, 50, 9, 40, strike (0.5f, 0.08f), { 0.001f, 1, 0.2f, 0.85f, 0.5f, 0.7f, 1.2f, 0.55f, 0.08f }, 1), kLevel, 0, 0.5f, 0, cOff, 0.5f, 0.3f, 0.3f, 3, 1, 1 }, { 1, tone (saw, -4, 0, 46, 6, 34, strike (0.4f, 0.08f), { 0.001f, 1, 0.2f, 0.85f, 0.5f, 0.7f, 1.2f, 0.5f, 0.08f }, 0.7f), tone (square, 0, 0, 40, 0, 12, strike (0.6f, 0.08f), hold (0.002f, 0.08f), 0.6f, -12), kLevel, 0, 0.5f, 0, cChorus1, 0.3f, 0.3f, 0.2f, 3, 0, 0.8f }, rSmall, 0.08f, 0.285f },
    { "Steam organ", { 3, hit (aClack, 0.5f, strike (0.2f, 0.05f)), tone (square, 0, 0, 92, 2, 0, hold (0.003f, 0.08f), hold (0.003f, 0.08f), 0.7f), kLevel, 0.02f, 0.5f, 0, cChorusTremolo, 5.8f, 0.3f, 0.5f, 0, 0, 1 }, { 6, hit (aChiff, 0.6f, hold (0.001f, 0.1f), 12), hit (aRotor, 0.9f, hold (0.012f, 0.1f)), kLevel, 0.02f, 0.5f, 0, cChorus1, 0.8f, 0.4f, 0.4f, 1, 1, 0.9f }, rChapel, 0.2f, 0.158f },
    { "Ring of coins", { 7, hit (aCoin, 0.6f, strike (1.4f, 0.8f), -12), hit (aMetal, 1.4f, strike (3.2f, 0.9f), 7), kLevel, 0, 0.5f, 0, cChorus2, 0.8f, 0.5f, 0.5f, 0, 2, 2.2f }, { 3, hit (aBell, 0.6f, strike (1.8f, 0.8f)), tone (square, 5, 60, 80, 6, 12, pad (0.3f, 1.4f, 0.3f, 0.9f), pad (0.12f, 1.5f, 0.5f, 1.0f), 0.6f, 0, 30), kLevel, 0.03f, 0.3f, 3, cDimension, 0.3f, 0.6f, 0.5f, 0, 0, 0.9f }, rHall, 0.36f, 0.36f },
    { "Pipe in a hall", { 3, hit (aBreath, 0.8f, hold (0.004f, 0.15f)), tone (square, 0, 0, 74, 2, 10, late (0.03f, 0.12f, 0.8f, 0.2f), late (0.02f, 0.10f, 0.9f, 0.18f), 0.8f), kScoop, 0.12f, 0.5f, 2, cOff, 0.5f, 0.3f, 0.3f, 0, 1, 1 }, { 6, hit (aChiff, 0.4f, hold (0.002f, 0.15f)), hit (aAirLoop, 0.45f, pad (0.05f, 0.4f, 0.7f, 0.25f)), kLevel, 0.05f, 0.5f, 0, cChorus1, 0.4f, 0.3f, 0.3f, 0, 2, 1.2f }, rHall, 0.34f, 0.24f },
    { "Harp of light", { 3, hit (aHarp, 1, strike (1.8f, 0.7f)), tone (saw, 3, 0, 84, 8, 20, strike (1.6f, 0.7f), pad (0.08f, 1.6f, 0.3f, 1.0f), 0.5f), kLevel, 0, 0.4f, 0, cChorus2, 0.5f, 0.5f, 0.5f, 0, 2, 1 }, { 5, tone (square, -4, 25, 80, 4, 12, pad (0.4f, 1.5f, 0.5f, 1.2f), pad (0.3f, 1.2f, 0.6f, 1.2f), 0.7f), hit (aGlass, 1.2f, pad (0.5f, 1.0f, 0.7f, 1.2f), 12), kLevel, 0.03f, 0.3f, 2, cDimension, 0.3f, 0.6f, 0.5f, 0, 1, 0.8f }, rCross, 0.28f, 0.22f },
    { "Warm saws", { 1, tone (saw, 6, 0, 76, 6, 20, pad (0.05f, 1.0f, 0.4f, 0.5f), pad (0.02f, 0.8f, 0.85f, 0.4f), 0.8f), tone (saw, -6, 0, 76, 6, 20, pad (0.05f, 1.0f, 0.4f, 0.5f), pad (0.02f, 0.8f, 0.85f, 0.4f), 0.8f), kLevel, 0.03f, 0.4f, 0, cChorus1, 0.6f, 0.6f, 0.5f, 1, 0, 1 }, { 1, tone (square, 2, 20, 68, 4, 16, pad (0.1f, 1.0f, 0.4f, 0.5f), pad (0.04f, 0.8f, 0.85f, 0.4f), 0.6f, -12, 45), tone (saw, -3, 60, 72, 4, 16, pad (0.1f, 1.0f, 0.4f, 0.5f), pad (0.04f, 0.8f, 0.8f, 0.4f), 0.5f), kLevel, 0.03f, 0.35f, 2, cDimension, 0.4f, 0.6f, 0.5f, 1, 0, 0.8f }, rMedium, 0.18f, 0.113f },
    { "Skin and spark", { 3, hit (aSkin, 0.7f, strike (0.6f, 0.2f)), tone (square, 0, 70, 70, 16, 28, strike (0.4f, 0.2f), strike (0.7f, 0.25f), 0.5f), kDrop, 0, 0.5f, 0, cFlanger2, 0.3f, 0.5f, 0.3f, 2, 2, 1 }, { 7, hit (aBlock, 0.5f, strike (0.5f, 0.2f)), hit (aScrape, 2.2f, strike (0.8f, 0.3f)), kLevel, 0, 0.5f, 0, cTremolo, 6.0f, 0.5f, 0.5f, 0, 2, 1.5f }, rGate, 0.34f, 0.8f } };

// --- The instrument ----------------------------------------------------------------------------------------------
enum P { pSound, pMode, pUpStructure, pUpAttack, pLoStructure, pLoAttack, pTones, pPartials, pLoTune, pLoFine, pSecond, pWave, pPulse, pPwm, pCutoff, pReso, pTvfEnv, pTvfTime, pAttack, pDecay, pRelease, pVelocity, pPitchEnv,
         pLfoRate, pLfoDepth, pLfoDelay, pGlide, pLow, pHigh, pChorus, pChorusRate, pChorusBalance, pReverb, pReverbBalance, pColour, pLevel, pUpOwn, pLoOwn, numParams };
enum Mode { dual, whole, split };

// Five stages, straight lines between the levels.
struct Stage
{
    int at = 0; double t = 0.0, from = 0.0, value = 0.0; bool over = false, left = false;
    void go (double dt, const double* times, const double* levels, int hold, int last) noexcept          // stages 0 to hold-1 while the key is down
    {
        t += dt; for (int guard = 0; guard < 8 && ! over; ++guard) { if (at == hold && ! left) { value = levels[hold - 1]; t = 0.0; return; } const double T = std::max (times[at], 0.0008); if (t < T) { value = from + (levels[at] - from) * t / T; return; } t -= T; from = value = levels[at]; if (at == last) over = true; else ++at; }
    }
    void leave (int last) noexcept { if (! left) { left = true; at = last; from = value; t = 0.0; } }
};

struct Partial
{
    bool wave = false; const Part* p = nullptr; const Attack* a = nullptr; int octave = 0; double pos = 0.0, inc = 0.0; Stage tvf, tva; double duty = 0.5, g = 0.1, k = 1.0, d1 = 1.0, d2 = 1.0, s1 = 0, s2 = 0, s3 = 0, s4 = 0; float gain = 0.0f, step = 0.0f; bool isSaw = false, ended = false;
};
struct OwnSet;
struct Voice
{
    bool on = false, gate = false, held = false, killed = false; int note = 60, tones = 3; long long age = 0; double hard = 0.8, since = 0.0, kill = 1.0, squeeze = 0.0, pitch = 60.0; const Recipe* r = nullptr; const OwnSet* own = nullptr; int structure[2] {}; std::array<Partial, 4> part; std::array<Stage, 2> bend; float g1[2] {}, g2[2] {}, s1[2] {}, s2[2] {}, grain[2] {};
};

constexpr double kFlat = 0.62;                         // damping of the first pair of poles, which does not resonate
// The two-sample-wide smoothing of a step on each side: the integral of a cubic B-spline.
inline double rise (double t) noexcept { if (t < -1.0) { const double u = 2.0 + t; return u * u * u * u / 24.0; } return 0.5 + t * (2.0 / 3.0 - t * t * (1.0 / 3.0 + 0.125 * t)); }
inline double corner (double p, double inc) noexcept { if (p < 2.0 * inc) return -rise (-p / inc); if (p > 1.0 - 2.0 * inc) return rise ((p - 1.0) / inc); return 0.0; }
inline double cosine (double p) noexcept { const double x = kTwoPi * (0.25 - (p < 0.5 ? p : 1.0 - p)), y = x * x; return x * (1.0 - y * (1.0 / 6.0 - y * (1.0 / 120.0 - y * (1.0 / 5040.0 - y / 362880.0)))); }

// The recordings of one resource, made into attack waves.
struct OwnSet { std::vector<OwnWave> files; std::array<Attack, kOwn> waves; std::array<bool, kOwn> there {}; };

class AttackAndAir final : public Instrument, public OwnWork, public HasOwnFiles
{
public:
    bool loadResource (const std::string& path, std::string& error) override
    {
        try
        {
            auto next = std::make_shared<OwnSet>(); std::string say; next->files = readOwnWaves (path, kOwn, 3, 12.0, Short::hit, say); bool any = path.empty();
            for (size_t i = 0; i < next->files.size(); ++i)
            {
                const auto& f = next->files[i]; if (! f.there || f.levels.size() != 3) continue; Attack& a = next->waves[i]; a.loop = f.loops; a.root = f.root; if (f.loops) { a.from = f.from; a.to = f.to; } for (size_t l = 0; l < 3; ++l) { a.at[l] = f.levels[l]; a.size[l] = f.size[l]; } next->there[i] = any = true;
            }
            if (! any) { error = say; return false; } remarks_ = say; files_ = next; swap_.reclaim(); swap_.publish (std::make_unique<std::shared_ptr<const OwnSet>> (next)); return true;
        }
        catch (const std::exception& e) { error = std::string ("The file could not be loaded: ") + e.what(); }
        return false;
    }
    bool loadData (const std::string& text, std::string& error) override { if (text.empty()) return true; error = "This instrument keeps only files of yours."; return false; }
    std::string remarks() const override { return remarks_; }
    std::vector<OwnFile> ownFiles (int points) const override { return files_ != nullptr ? filesOf (files_->files, points) : std::vector<OwnFile>(); }
    void collectGarbage() override { swap_.reclaim(); }

    void prepare (double rate, int) override
    {
        rate_ = rate; over_ = rate < 70000.0 ? 2 : 1; inner_ = rate * over_; (void) attacks(); every_ = std::max (1, (int) std::lround (inner_ / 32000.0));
        for (auto& c : chorus_) c.line.assign ((size_t) (0.06 * rate) + 8, 0.0f); static constexpr double ms[] { 23.1, 27.7, 31.3, 36.7, 41.9, 47.3, 53.9, 61.1 }; for (size_t i = 0; i < 8; ++i) { room_[i].assign ((size_t) (ms[i] * 0.00145 * rate) + 8, 0.0f); ms_[i] = ms[i]; } echo_.assign ((size_t) (0.8 * rate) + 8, 0.0f); other_.assign (echo_.size(), 0.0f);
        for (int i = 0; i <= 23; ++i) { const int j = 2 * i - 23; const double u = 0.25 * kTwoPi * j, w = 0.42 + 0.5 * std::cos (kTwoPi * j / 48.0) + 0.08 * std::cos (2.0 * kTwoPi * j / 48.0); half_[(size_t) i] = (float) (0.5 * std::sin (u) / u * w); } float sum = 0.5f; for (const float h : half_) sum += h; for (auto& h : half_) h /= sum; mid_ = 0.5f / sum; reset();
    }
    void reset() noexcept override
    {
        perKey_.clear();
        for (auto& v : v_) v = Voice {}; s_ = p_; left_ = 0; age_ = 0; bend_ = bendTo_ = wheel_ = wheelTo_ = push_ = pushTo_ = breath_ = breathTo_ = 0.0; pedal_ = false; last_ = -1.0; quiet_ = true; still_ = 0; count_ = 0; clearTail(); out_ = (float) std::pow (10.0, value (pLevel) / 20.0); outStep_ = 0.0f;
    }
    void setParameter (int i, float v) noexcept override { if (i >= 0 && i < numParams) p_[(size_t) i] = std::isfinite (v) ? v : 0.0f; }
    double tailSeconds() const noexcept override { return 5.0; }

protected:
    KeyTouch perKey_;
    // Other recordings: what still plays one of the old ones fades before they go back.
    void begin (const Block&) noexcept override
    {
        if (leaving_ != nullptr) { for (const auto& v : v_) if (v.on && v.own == leaving_->get()) return; if (! swap_.canRetire()) return; swap_.retire (leaving_.release()); }
        if (! swap_.waiting()) return; auto* next = swap_.take(); if (next == nullptr) return; leaving_ = std::move (own_); own_.reset (next); if (leaving_ != nullptr) for (auto& v : v_) if (v.on && v.own == leaving_->get()) v.killed = true;
    }
    void event (const NoteEvent& e) noexcept override
    {
        perKey_.event (e);
        using K = NoteEvent::Kind;
        switch (e.kind)
        {
            case K::on:          if (e.value > 0.0f) start (e.note, e.value); else letGo (e.note); break;
            case K::off:         letGo (e.note); break;
            case K::bend:        bendTo_ = std::clamp ((double) e.value, -48.0, 48.0); break;
            case K::pressure:    pushTo_ = std::clamp ((double) e.value, 0.0, 1.0); break;
            case K::keyPressure: for (auto& v : v_) if (v.on && v.note == e.note) v.squeeze = std::clamp ((double) e.value, 0.0, 1.0); break;
            case K::modulation:  wheelTo_ = std::clamp ((double) e.value, 0.0, 1.0); break;
            case K::breath:      breathTo_ = std::clamp ((double) e.value, 0.0, 1.0); break;
            case K::sustain:     pedal_ = e.value >= 0.5f; if (! pedal_) for (auto& v : v_) if (v.on && v.held) release (v); break;
            case K::allOff:      pedal_ = false; for (auto& v : v_) if (v.on && (v.gate || v.held)) release (v); break;
            default: break;
        }
    }
    void render (float* l, float* r, int n) noexcept override
    {
        while (n > 0) { if (left_ == 0) { control(); left_ = kTick; } const int m = std::min (n, left_); if (! quiet_) chunk (l, r, m); l += m; r += m; n -= m; left_ -= m; }
    }

private:
    int choice (int i) const noexcept { return (int) std::lround (p_[(size_t) i]); }
    double value (int i) const noexcept { return s_[(size_t) i]; }
    static double times (double percent) noexcept { return std::exp2 (percent / 20.0); }
    const Recipe& recipe() const noexcept { return kRecipes[(size_t) std::clamp (choice (pSound), 0, (int) std::size (kRecipes) - 1)]; }
    static const Tone& toneOf (const Recipe& r, int t) noexcept { return t == 0 ? r.upper : r.lower; }
    static bool isWave (int structure, int partial) noexcept { return partial == 0 ? structure == 3 || structure == 4 || structure >= 6 : structure >= 5; }
    static bool rings (int structure) noexcept { return structure == 2 || structure == 4 || structure == 5 || structure == 7; }

    void start (int note, float hard) noexcept
    {
        for (auto& v : v_) if (v.on && ! v.killed && v.note == note && v.held) release (v);
        const int mode = choice (pMode), tones = mode == dual ? 3 : mode == whole ? 1 : note >= 60 ? 1 : 2, limit = mode == whole ? 16 : 8;
        const auto counts = [&] (const Voice& v) { return v.on && ! v.killed && (mode != split || v.tones == tones); }; int busy = 0; for (const auto& v : v_) busy += counts (v);
        while (busy >= limit) { Voice* w = nullptr; double least = 1e12; for (auto& v : v_) if (counts (v)) { double loud = 0.0; for (const auto& p : v.part) loud = std::max (loud, (double) p.gain); const double s = v.gate || v.held ? (v.gate ? 2.0e6 : 1.0e6) + 1.0e-3 * (double) (v.age % 100000000) : loud; /* what was let go and is quietest, then the oldest */ if (s < least) { least = s; w = &v; } } if (w == nullptr) break; w->killed = true; --busy; }
        Voice* b = nullptr; for (auto& v : v_) if (! v.on) { b = &v; break; } if (b == nullptr) for (auto& v : v_) if (v.killed && (b == nullptr || v.kill < b->kill)) b = &v; if (b == nullptr) b = &v_[0];
        *b = Voice {}; Voice& v = *b; v.on = v.gate = true; v.note = note; v.age = ++age_; v.hard = std::clamp ((double) hard, 0.0, 1.0); v.tones = tones; v.r = &recipe(); v.pitch = value (pGlide) > 1.0 && last_ >= 0.0 ? last_ : note; last_ = note;
        for (int t = 0; t < 2; ++t)
        {
            const Tone& T = toneOf (*v.r, t); const int own = choice (t == 0 ? pUpStructure : pLoStructure), wave = choice (t == 0 ? pUpAttack : pLoAttack); v.structure[t] = own > 0 ? std::min (own, 7) : T.structure; bool given = false; const int file = choice (t == 0 ? pUpOwn : pLoOwn) - 1; const OwnSet* set = own_ != nullptr && file >= 0 && file < kOwn && (*own_)->there[(size_t) file] ? own_->get() : nullptr;
            for (int k = 0; k < 2; ++k)
            {
                Partial& p = v.part[(size_t) (2 * t + k)]; p.p = k == 0 ? &T.a : &T.b; p.wave = isWave (v.structure[t], k); p.isSaw = choice (pWave) == 0 ? p.p->osc == saw : choice (pWave) == 2; p.pos = p.wave ? 0.0 : 0.23 * k + 0.11 * t;
                if (p.wave) { p.a = &attacks()[(size_t) (wave > 0 && ! given ? std::min (wave - 1, numAttacks - 1) : p.p->att)]; if (set != nullptr && ! given) { p.a = &set->waves[(size_t) file]; v.own = set; } given = true; p.octave = -1; }
            }
            v.bend[(size_t) t].from = v.bend[(size_t) t].value = T.pitch.l0;
        }
        if (quiet_) { clearTail(); quiet_ = false; } still_ = 0; look (v, 0, std::max (1, left_));
    }
    void letGo (int note) noexcept { for (auto& v : v_) if (v.on && v.gate && v.note == note) { if (pedal_) { v.gate = false; v.held = true; } else release (v); } }
    void release (Voice& v) noexcept { v.gate = v.held = false; for (auto& p : v.part) { p.tva.leave (4); p.tvf.leave (4); } for (auto& b : v.bend) b.leave (3); }

    void control() noexcept
    {
        const double dt = kTick / rate_, c = 1.0 - std::exp (-dt / 0.012), q = 1.0 - std::exp (-dt / 0.006); for (size_t i = 0; i < (size_t) numParams; ++i) s_[i] += (float) c * (p_[i] - s_[i]);
        bend_ += q * (bendTo_ - bend_); wheel_ += q * (wheelTo_ - wheel_); push_ += q * (pushTo_ - push_); breath_ += q * (breathTo_ - breath_); if (quiet_) return;
        perKey_.glide (q);
        bool any = false; for (auto& v : v_) if (v.on) { look (v, kTick, kTick * over_); any = any || v.on; }
        outStep_ = ((float) std::pow (10.0, value (pLevel) / 20.0) - out_) / kTick; effects();
        still_ = any || peak_ > 2.0e-7f ? 0 : still_ + 1; peak_ = 0.0f; if (still_ > (int) (0.75 * rate_ / kTick)) { quiet_ = true; clearTail(); }
    }

    void look (Voice& v, int samples, int n) noexcept
    {
        const double dt = samples / rate_; v.since += dt; if (v.killed) { if (v.kill <= 0.0) { v.on = false; return; } v.kill = std::max (0.0, v.kill - dt / 0.005); }
        const double glide = value (pGlide); v.pitch = glide > 1.0 ? v.pitch + (v.note - v.pitch) * (1.0 - std::exp (-dt / (0.00035 * glide))) : v.note;
        const double shade = std::max (push_, v.squeeze), sens = 0.01 * value (pVelocity), touch = 1.0 - sens + 1.5 * sens * v.hard * v.hard, up = std::min (1.0, 1.0 - 0.02 * value (pTones)), down = std::min (1.0, 1.0 + 0.02 * value (pTones)); bool alive = false;
        const double lfoTime = v.since - value (pLfoDelay), swing = std::clamp (lfoTime / 0.6, 0.0, 1.0), phase = v.since * value (pLfoRate), tri = 1.0 - 4.0 * std::abs (phase - std::floor (phase) - 0.5);
        for (int t = 0; t < 2; ++t)
        {
            if ((v.tones & (1 << t)) == 0) continue; const Tone& T = toneOf (*v.r, t); const Bend& B = T.pitch; { const double tt[] { B.t1, B.t2, B.t3, B.t4 }, ll[] { B.l1, B.l2, B.sus, B.end }; v.bend[(size_t) t].go (dt, tt, ll, 3, 3); }
            const double vib = (swing * (T.vibrato + 0.01 * value (pLfoDepth)) + 0.5 * wheel_ + 0.12 * shade) * tri, base = v.pitch + bend_ + perKey_.bend (v.note) + vib + v.bend[(size_t) t].value * 0.01 * value (pPitchEnv) + (t == 1 ? value (pLoTune) + 0.01 * value (pLoFine) : 0.0), slow = std::sin (kTwoPi * T.lfo2 * v.since); bool heard = false;
            for (int k = 0; k < 2; ++k)
            {
                Partial& p = v.part[(size_t) (2 * t + k)]; const Part& q = *p.p; const double at = times (value (pAttack)), de = times (value (pDecay)), re = times (value (pRelease)), ft = times (value (pTvfTime));
                { const double tt[] { q.tva.t1 * at, q.tva.t2 * de, q.tva.t3 * de, q.tva.t4 * de, std::min (15.0, q.tva.t5 * re) }, ll[] { q.tva.l1, q.tva.l2, q.tva.l3, q.tva.sus, 0.0 }; p.tva.go (dt, tt, ll, 4, 4); }
                const double level = p.tva.value * p.tva.value * q.level * touch * v.kill * (1.0 + 0.4 * breath_); p.step = ((float) level - p.gain) / (float) n;
                // A tone without sustain is over when its loudness has come to nothing, key down or not.
                const bool done = p.tva.over || (p.tva.at == 4 && p.tva.value <= 0.0) || (p.wave && p.ended); heard = heard || ! done;
                const double pitch = base + q.semi + 0.01 * q.cents + (k == 1 ? value (pSecond) : 0.0);
                if (p.wave)
                {
                    const double hz = hertz (60.0 + (pitch - 60.0) * p.a->follow) * 261.6255653 / p.a->root, ratio = std::min (64.0, hz / 261.6255653 * 48000.0 / inner_); if (p.octave < 0) p.octave = std::clamp ((int) std::ceil (std::log2 (ratio * over_ * 0.6)), 0, 2); p.inc = ratio / (1 << p.octave); continue;
                }
                p.inc = std::min (0.24, hertz (pitch) / inner_ * (p.isSaw ? 0.5 : 1.0));
                p.duty = 0.5 - 0.0047 * std::clamp (q.width + value (pPulse) + 0.5 * (q.pwm + value (pPwm)) * slow, 0.0, 100.0);
                { const Five& f = q.tvf; const double tt[] { f.t1 * ft, f.t2 * ft, f.t3 * ft, f.t4 * ft, std::min (15.0, f.t5 * re) }, ll[] { f.l1, f.l2, f.l3, f.sus, 0.0 }; p.tvf.go (dt, tt, ll, 4, 4); }
                const double note = 36.0 * perKey_.bright (v.note) + q.cut + value (pCutoff) + q.track * (v.note - 60) + (q.env + value (pTvfEnv)) * p.tvf.value + T.wobble * slow + 26.0 * sens * (v.hard - 0.8) + 18.0 * shade + 24.0 * breath_, res = std::clamp (q.res + value (pReso), 0.0, 30.0);
                p.g = std::tan (0.5 * kTwoPi * std::clamp (hertz (note), 16.0, 20000.0) / inner_); p.k = 1.35 * std::exp2 (-res / 7.2); p.d1 = 1.0 / (1.0 + p.g * (p.g + 2.0 * kFlat)); p.d2 = 1.0 / (1.0 + p.g * (p.g + p.k));
            }
            alive = alive || heard;
            // Partial 1 against partial 2, or against the ring of both.
            const double b = 0.02 * value (pPartials), one = std::min (1.0, 1.0 - b), two = std::min (1.0, 1.0 + b), g = (t == 0 ? up : down) * T.level * v.r->gain; v.s1[t] = (float) (g * one - v.g1[t]) / (float) n; v.s2[t] = (float) (g * two - v.g2[t]) / (float) n; if (samples == 0) { v.g1[t] = (float) (g * one); v.g2[t] = (float) (g * two); v.s1[t] = v.s2[t] = 0.0f; }
        }
        if (! alive && samples > 0) v.on = false;
    }

    static void make (Partial& p, float* out, int n) noexcept
    {
        float g = p.gain; const float s = p.step;
        if (p.wave)
        {
            const float* d = p.a->at[(size_t) std::max (0, p.octave)].data(); const int size = p.a->size[(size_t) std::max (0, p.octave)]; double x = p.pos; const double inc = p.inc, scale = 1.0 / (1 << std::max (0, p.octave)), end = p.a->to * scale, length = (p.a->to - p.a->from) * scale; const bool part = p.a->from >= 0.0;
            for (int i = 0; i < n; ++i)
            {
                g += s; if (part && x >= end) x -= length * (1.0 + std::floor ((x - end) / length)); if (x >= size) { if (p.a->loop) x -= size * std::floor (x / size); else { p.ended = true; out[i] = 0.0f; continue; } }
                const int at = (int) x; const float f = (float) (x - at), a = d[at], b = d[at + 1], c = d[at + 2], e = d[at + 3], c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.0f * c - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - c); out[i] = g * (((c3 * f + c2) * f + c1) * f + b); x += inc;
            }
            p.pos = x; p.gain = g; return;
        }
        // The generator makes a pulse, the filter filters it, and only then a cosine of the same period turns it into a saw of twice its pitch.
        double x = p.pos, s1 = p.s1, s2 = p.s2, s3 = p.s3, s4 = p.s4; const double inc = p.inc, duty = p.duty, G = p.g, k1 = G + 2.0 * kFlat, k2 = G + p.k, d1 = p.d1, d2 = p.d2, flat = 1.0 - 2.0 * duty;
        for (int i = 0; i < n; ++i)
        {
            double y = x - duty; if (y < 0.0) y += 1.0; double v = (x < duty ? 1.0 : -1.0) + 2.0 * (corner (x, inc) - corner (y, inc)) + flat;
            double hp = (v - k1 * s1 - s2) * d1, bp = G * hp + s1, lp = G * bp + s2; s1 = G * hp + bp; s2 = G * bp + lp; hp = (lp - k2 * s3 - s4) * d2; bp = G * hp + s3; lp = G * bp + s4; s3 = G * hp + bp; s4 = G * bp + lp;
            v = p.isSaw ? 1.2 * lp * cosine (x) : lp; g += s; out[i] = g * (float) (0.6 * v); x += inc; if (x >= 1.0) x -= 1.0;
        }
        p.pos = x; p.s1 = s1; p.s2 = s2; p.s3 = s3; p.s4 = s4; p.gain = g;
    }

    void chunk (float* l, float* r, int n) noexcept
    {
        const int m = n * over_, colour = choice (pColour); float bus[2][kTick * 2] {}, a[kTick * 2], b[kTick * 2]; const uint32_t mask = colour == 1 ? 0xffffc000u : 0xfffe0000u; const double dc = 1.0 - kTwoPi * 9.0 / rate_; int count = count_;
        for (auto& v : v_)
        {
            if (! v.on) continue;
            for (int t = 0; t < 2; ++t)
            {
                if ((v.tones & (1 << t)) == 0) continue; make (v.part[(size_t) (2 * t)], a, m); make (v.part[(size_t) (2 * t + 1)], b, m); const bool ring = rings (v.structure[t]); float g1 = v.g1[t], g2 = v.g2[t], grain = v.grain[t]; const float s1 = v.s1[t], s2 = v.s2[t]; count = count_;
                for (int i = 0; i < m; ++i)
                {
                    g1 += s1; g2 += s2; const double x = g1 * a[i] + g2 * (ring ? 3.2f * a[i] * b[i] : b[i]); float y = (float) x;
                    // The grain: what is lost when a sample keeps only its first few digits, held for one step of a 32 kHz clock.
                    if (colour > 0) { if (++count >= every_) { count = 0; uint32_t u; std::memcpy (&u, &y, 4); u &= mask; float cut; std::memcpy (&cut, &u, 4); grain = cut - y; } y += grain; }
                    bus[t][i] += y;
                }
                v.g1[t] = g1; v.g2[t] = g2; v.grain[t] = grain;
            }
        }
        count_ = colour > 0 ? (count_ + m) % every_ : 0;
        for (int i = 0; i < n; ++i)
        {
            double sumL = 0.0, sumR = 0.0;
            for (int t = 0; t < 2; ++t)
            {
                double x = over_ == 2 ? thin (t, bus[t][2 * i], bus[t][2 * i + 1]) : bus[t][i];
                Eq& q = eq_[(size_t) t]; { const double was = q.dcX; q.dcX = x; q.dcY = x - was + dc * q.dcY; x = q.dcY; } if (dark_ > 0.001) { q.d1 += darkK_ * (x - q.d1); q.d2 += darkK_ * (q.d1 - q.d2); x += dark_ * (q.d2 - x); }
                q.low += lowK_ * (x - q.low); q.high += highK_ * (x - q.high); x += q.lowG * q.low + q.highG * (x - q.high); chorus (chorus_[(size_t) t], x, sumL, sumR);
            }
            float ol = (float) sumL, or_ = (float) sumR; reverb (ol, or_); out_ += outStep_; ol *= out_; or_ *= out_; peak_ = std::max ({ peak_, std::abs (ol), std::abs (or_) }); l[i] += ol; r[i] += or_;
        }
    }

    // Two samples in, one out: a half-band filter of 47 points.
    double thin (int t, float a, float b) noexcept
    {
        auto& h = hist_[(size_t) t]; int& w = histAt_[(size_t) t]; w = (w + 1) & 31; h[0][(size_t) w] = h[0][(size_t) (w + 32)] = a; h[1][(size_t) w] = h[1][(size_t) (w + 32)] = b; const float* o = h[1].data() + w + 32 - 23; float s = 0.0f; for (int i = 0; i < 12; ++i) s += half_[(size_t) i] * (o[i] + o[23 - i]); return s + mid_ * h[0][(size_t) (w + 32 - 11)];
    }

    // --- the effects at the end
    struct Eq { double dcX = 0, dcY = 0, low = 0, high = 0, lowG = 0, highG = 0, d1 = 0, d2 = 0; };
    struct Chorus { std::vector<float> line; const Recipe* of = &kRecipes[0]; int at = 0, type = 0; double phase = 0, d[2] { 100, 100 }, ds[2] {}, am[2] { 1, 1 }, as[2] {}, wet = 0, ws = 0, dry = 1, drs = 0, back = 0, bs = 0, fade = 1, last = 0; };
    static constexpr struct { double ms[2], sweep[2], turn, back, am; } kChorus[] { { { 1, 1 }, { 0, 0 }, 0, 0, 0 }, { { 12, 14 }, { 2.6, 2.6 }, 0.5, 0, 0 }, { { 9, 19 }, { 3.4, 4.6 }, 0.25, 0, 0 }, { { 1.9, 1.9 }, { 1.4, 1.4 }, 0.25, 0.6, 0 }, { { 3.4, 3.9 }, { 2.6, 2.6 }, 0.5, -0.72, 0 }, { { 15, 17 }, { 3.2, 3.2 }, 0.5, 0.5, 0 }, { { 0.5, 0.5 }, { 0, 0 }, 0.5, 0, 0.7 }, { { 11, 13 }, { 2.4, 2.4 }, 0.5, 0, 0.5 }, { { 10.5, 10.5 }, { 1.7, 1.7 }, 0.5, 0, 0 } };
    void effects() noexcept
    {
        const Recipe& r = recipe(); const double dt = kTick / rate_; lowK_ = 1.0 - std::exp (-kTwoPi * 210.0 / rate_); highK_ = 1.0 - std::exp (-kTwoPi * 3600.0 / rate_); darkK_ = 1.0 - std::exp (-kTwoPi * 13500.0 / rate_); dark_ += 0.03 * ((choice (pColour) > 0 ? 1.0 : 0.0) - dark_);
        for (int t = 0; t < 2; ++t)
        {
            const Tone& next = toneOf (r, t); Eq& q = eq_[(size_t) t]; q.lowG += 0.012 * (std::pow (10.0, (next.low + value (pLow)) / 20.0) - 1.0 - q.lowG); q.highG += 0.012 * (std::pow (10.0, (next.high + value (pHigh)) / 20.0) - 1.0 - q.highG);
            Chorus& c = chorus_[(size_t) t]; const int own = choice (pChorus), want = std::clamp (own > 0 ? own - 1 : next.chorus, 0, 8); const bool same = c.type == want && c.of == &r; c.fade = std::clamp (c.fade + (same ? 1.0 : -1.0) * dt / 0.012, 0.0, 1.0); if (! same && c.fade <= 0.0 && c.wet < 1.0e-9) { c.type = want; c.of = &r; } const Tone& T = toneOf (*c.of, t);     // the line keeps what it holds, so nothing starts in the middle of a wave
            const auto& k = kChorus[c.type]; c.phase += dt * T.rate * value (pChorusRate); c.phase -= std::floor (c.phase); const double bal = c.type == cOff ? 0.0 : std::clamp (T.balance + 0.01 * value (pChorusBalance), 0.0, 1.0) * c.fade;
            for (int s = 0; s < 2; ++s) { const double w = std::sin (kTwoPi * (c.phase + s * k.turn)), depth = 0.4 + T.depth, d = std::max (1.5, 0.001 * rate_ * (k.ms[s] + k.sweep[s] * std::min (1.0, depth) * w)), am = 1.0 - k.am * std::min (1.0, depth) * (0.5 + 0.5 * w); if (c.wet < 1.0e-9 || c.d[s] == 100.0) { c.d[s] = d; c.am[s] = am; } c.ds[s] = (d - c.d[s]) / kTick; c.as[s] = (am - c.am[s]) / kTick; }
            c.ws = (std::min (1.0, 2.0 * bal) - c.wet) / kTick; c.drs = (std::min (1.0, 2.0 - 2.0 * bal) - c.dry) / kTick; c.bs = (k.back * c.fade - c.back) / kTick;
        }
        const int own = choice (pReverb), want = std::clamp (own > 0 ? own - 1 : r.reverb, 0, 8); const bool same = room == want && roomOf_ == &r; roomFade_ = std::clamp (roomFade_ + (same ? 1.0 : -1.0) * dt / 0.015, 0.0, 1.0); if (! same && roomFade_ <= 0.0 && space_ < 1.0e-6f) { room = want; roomOf_ = &r; clearRoom(); place(); feed_ = 0.0f; }
        spaceTo_ = (room == rOff ? 0.0 : std::clamp (roomOf_->space + 0.01 * value (pReverbBalance), 0.0, 1.0)) * roomFade_; spaceStep_ = (float) (spaceTo_ - space_) / kTick;
    }
    void chorus (Chorus& c, double x, double& l, double& r) noexcept
    {
        const int size = (int) c.line.size(); c.line[(size_t) c.at] = (float) (x + c.back * c.last); c.back += c.bs; double y[2];
        for (int s = 0; s < 2; ++s) { c.d[s] += c.ds[s]; c.am[s] += c.as[s]; double p = c.at - c.d[s]; if (p < 0.0) p += size; const int a = (int) p; const double f = p - a; y[s] = c.line[(size_t) a] + f * (c.line[(size_t) (a + 1 < size ? a + 1 : 0)] - c.line[(size_t) a]); }
        c.last = y[0]; if (++c.at >= size) c.at = 0; c.wet += c.ws; c.dry += c.drs; if (c.type == cDimension) { const double a = y[0] - 0.4 * y[1], b = y[1] - 0.4 * y[0]; y[0] = a; y[1] = b; } l += c.dry * x + c.wet * c.am[0] * y[0]; r += c.dry * x + c.wet * c.am[1] * y[1];
    }
    void place() noexcept
    {
        static constexpr double scale[] { 1, 0.45, 0.8, 1.35, 1.2, 1, 1, 1, 1 }, t60[] { 1, 0.45, 0.95, 2.1, 3.0, 1, 1, 1, 1 }, dull[] { 0.5, 0.5, 0.42, 0.34, 0.22, 0.5, 0.5, 0.5, 0.5 };
        for (size_t i = 0; i < 8; ++i) { len_[i] = std::clamp ((int) (0.001 * ms_[i] * scale[room] * rate_), 8, (int) room_[i].size() - 1); keep_[i] = (float) std::pow (10.0, -3.0 * len_[i] / (t60[room] * rate_)); } dull_ = (float) (1.0 - std::pow (1.0 - dull[room], 48000.0 / rate_));
        // Gates are a crowd of echoes under a lid: level for a sixth of a second, or growing towards the end.
        uint32_t d = 12345u; for (int i = 0; i < kTaps; ++i) for (int s = 0; s < 2; ++s) { d = d * 1103515245u + 12345u; const double u = (double) (d >> 8) / 16777216.0, t = (i + u) / kTaps, sign = (d >> 5) & 1u ? 1.0 : -1.0; tapAt_[(size_t) (2 * i + s)] = (int) ((0.006 + (room == rReverse ? 0.30 : 0.17) * t) * rate_); tapG_[(size_t) (2 * i + s)] = (float) (sign * (room == rReverse ? 0.62 * t * t : 0.34)); }
    }
    void reverb (float& l, float& r) noexcept
    {
        space_ += spaceStep_; if (room == rOff) return; feed_ = std::min (1.0f, feed_ + 1.0e-3f); const float il = feed_ * l, ir = feed_ * r; float wl = 0.0f, wr = 0.0f; const int size = (int) echo_.size();
        if (room <= rChapel)
        {
            float x[8], sum = 0.0f; for (size_t i = 0; i < 8; ++i) { x[i] = room_[i][(size_t) roomAt_[i]]; damp_[i] += dull_ * (x[i] - damp_[i]); x[i] = damp_[i] * keep_[i]; sum += x[i]; } sum *= 0.25f;
            for (size_t i = 0; i < 8; ++i) { room_[i][(size_t) roomAt_[i]] = sum - x[i] + 0.36f * (i % 2 == 0 ? il : ir) * (i % 4 < 2 ? 1.0f : -1.0f) + 1.0e-20f; if (++roomAt_[i] >= len_[i]) roomAt_[i] = 0; } wl = 0.8f * (x[0] - x[2] + x[4] - x[7]); wr = 0.8f * (x[1] - x[3] + x[5] - x[6]);
        }
        else
        {
            const auto back = [&] (const std::vector<float>& d, int n) { const int p = echoAt_ - n; return d[(size_t) (p < 0 ? p + size : p)]; }; const float in = 0.5f * (il + ir); float a = in, b = 0.0f;
            if (room == rCross) { const int n = (int) (0.31 * rate_); const float u = back (echo_, n), v = back (other_, n); a = in + 0.42f * v; b = u; wl = u; wr = v; }
            else if (room == rSlap) { wl = back (echo_, (int) (0.104 * rate_)); wr = back (echo_, (int) (0.121 * rate_)); }
            else for (int i = 0; i < kTaps; ++i) { wl += tapG_[(size_t) (2 * i)] * back (echo_, tapAt_[(size_t) (2 * i)]); wr += tapG_[(size_t) (2 * i + 1)] * back (echo_, tapAt_[(size_t) (2 * i + 1)]); }
            echo_[(size_t) echoAt_] = a; other_[(size_t) echoAt_] = b; if (++echoAt_ >= size) echoAt_ = 0;
        }
        const float s = space_, dry = 1.0f - 0.45f * s; l = dry * l + s * wl; r = dry * r + s * wr;
    }
    void clearRoom() noexcept { for (auto& d : room_) std::fill (d.begin(), d.end(), 0.0f); std::fill (echo_.begin(), echo_.end(), 0.0f); std::fill (other_.begin(), other_.end(), 0.0f); damp_ = {}; roomAt_ = {}; echoAt_ = 0; }
    void clearTail() noexcept
    {
        for (int t = 0; t < 2; ++t) { auto& c = chorus_[(size_t) t]; std::fill (c.line.begin(), c.line.end(), 0.0f); c.last = 0.0; const Tone& T = toneOf (recipe(), t); const int other = choice (pChorus); c.type = std::clamp (other > 0 ? other - 1 : T.chorus, 0, 8); c.of = roomOf_ = &recipe(); c.fade = 1.0; c.d[0] = c.d[1] = 100.0; eq_[(size_t) t] = {}; eq_[(size_t) t].lowG = std::pow (10.0, (T.low + value (pLow)) / 20.0) - 1.0; eq_[(size_t) t].highG = std::pow (10.0, (T.high + value (pHigh)) / 20.0) - 1.0; for (auto& h : hist_[(size_t) t]) h.fill (0.0f); }
        histAt_ = {}; clearRoom(); const int own = choice (pReverb); room = std::clamp (own > 0 ? own - 1 : recipe().reverb, 0, 8); roomFade_ = 1.0; place(); space_ = room == rOff ? 0.0f : (float) std::clamp (recipe().space + 0.01 * value (pReverbBalance), 0.0, 1.0); dark_ = choice (pColour) > 0 ? 1.0 : 0.0; effects(); for (auto& c : chorus_) { c.wet += c.ws * kTick; c.dry += c.drs * kTick; c.back += c.bs * kTick; c.ws = c.drs = c.bs = 0.0; for (int s = 0; s < 2; ++s) { c.am[s] += c.as[s] * kTick; c.as[s] = c.ds[s] = 0.0; } } spaceStep_ = 0.0f; feed_ = 1.0f; peak_ = 0.0f;
    }

    double rate_ = 48000.0, inner_ = 96000.0; int over_ = 2, every_ = 3, count_ = 0; std::array<float, (size_t) numParams> p_ {}, s_ {}; std::array<Voice, (size_t) kBodies> v_; int left_ = 0; long long age_ = 0; double last_ = -1.0;
    double bend_ = 0, bendTo_ = 0, wheel_ = 0, wheelTo_ = 0, push_ = 0, pushTo_ = 0, breath_ = 0, breathTo_ = 0; bool pedal_ = false, quiet_ = true; int still_ = 0; float peak_ = 0.0f, out_ = 1.0f, outStep_ = 0.0f;
    std::array<float, 24> half_ {}; float mid_ = 0.5f; std::array<std::array<std::array<float, 64>, 2>, 2> hist_ {}; std::array<int, 2> histAt_ {};
    std::array<Eq, 2> eq_; std::array<Chorus, 2> chorus_; double lowK_ = 0, highK_ = 0, darkK_ = 0, dark_ = 0; std::array<std::vector<float>, 8> room_; std::array<double, 8> ms_ {}; std::array<int, 8> len_ {}, roomAt_ {}; std::array<float, 8> keep_ {}, damp_ {}; std::vector<float> echo_, other_; int echoAt_ = 0, room = 0; const Recipe* roomOf_ = &kRecipes[0]; float dull_ = 0.4f, feed_ = 1.0f, space_ = 0.0f, spaceStep_ = 0.0f; double roomFade_ = 1.0, spaceTo_ = 0.0; file::Swap<std::shared_ptr<const OwnSet>> swap_; std::unique_ptr<std::shared_ptr<const OwnSet>> own_, leaving_; std::shared_ptr<const OwnSet> files_; std::string remarks_; std::array<int, (size_t) kTaps * 2> tapAt_ {}; std::array<float, (size_t) kTaps * 2> tapG_ {};
};

ParamSpec knob (const char* id, const char* name, Unit u, float lo, float hi, float def, float skew = 1.0f) { ParamSpec p; p.id = id; p.name = name; p.unit = u; p.min = lo; p.max = hi; p.def = def; p.skew = skew; return p; }
ParamSpec list (const char* id, const char* name, std::vector<std::string> c, int def = 0) { ParamSpec p; p.id = id; p.name = name; p.unit = Unit::choice; p.min = 0.0f; p.max = (float) (c.size() - 1); p.def = (float) def; p.choices = std::move (c); return p; }
} // namespace

void addAttackAndAir (mr::Registry& registry)
{
    EffectInfo i; i.id = "synth.attack-and-air"; i.name = "Attack and Air"; i.category = "Instrument"; i.reference = "Roland D-50"; i.method = Method::behavioural; i.instrument = true;
    i.note = "Two tones of two partials in the seven published structures: short attack waves computed for this block, synthesised sustain behind them, ring modulation, five-stage envelopes, chorus and reverb. Sound, structure, attack wave and waveform change with the next key; the slope of the filter and the times of the envelopes are guesses.";
    std::vector<std::string> sounds, waves { "From the sound" }; for (const auto& r : kRecipes) sounds.push_back (r.name); for (const auto* a : kAttackNames) waves.push_back (a); const auto pc = Unit::percent;
    const std::vector<std::string> structures { "From the sound", "1: S + S", "2: S + ring S S", "3: P + S", "4: P + ring P S", "5: S + ring S P", "6: P + P", "7: P + ring P P" };
    i.params = {
        list ("sound", "Sound", sounds), list ("key-mode", "Key mode", { "Dual", "Whole, upper only", "Split at C4" }), list ("upper-structure", "Upper structure", structures), list ("upper-attack", "Upper attack wave", waves), list ("lower-structure", "Lower structure", structures), list ("lower-attack", "Lower attack wave", waves),
        knob ("tone-balance", "Upper - lower", Unit::none, -50, 50, 0), knob ("partial-balance", "Partial 1 - 2", Unit::none, -50, 50, 0), knob ("lower-coarse", "Lower coarse", Unit::semitones, -24, 24, 0), knob ("lower-fine", "Lower fine", Unit::cents, -50, 50, 0), knob ("partial2-coarse", "Partial 2 coarse", Unit::semitones, -24, 24, 0),
        list ("wave", "Waveform", { "From the sound", "Square", "Saw" }), knob ("pulse-width", "Pulse width", pc, -100, 100, 0), knob ("pwm", "Pulse width LFO", pc, -100, 100, 0), knob ("cutoff", "Cutoff", Unit::semitones, -48, 48, 0), knob ("resonance", "Resonance", Unit::none, -30, 30, 0),
        knob ("tvf-env", "Filter envelope", Unit::semitones, -48, 48, 0), knob ("tvf-time", "Filter times", pc, -100, 100, 0), knob ("attack", "Attack", pc, -100, 100, 0), knob ("decay", "Decay", pc, -100, 100, 0), knob ("release", "Release", pc, -100, 100, 0), knob ("velocity", "Velocity", pc, 0, 100, 60),
        knob ("pitch-env", "Pitch envelope", pc, 0, 200, 100), knob ("lfo-rate", "LFO rate", Unit::hertz, 0.1f, 12, 5.2f), knob ("lfo-depth", "LFO depth", Unit::cents, 0, 100, 0), knob ("lfo-delay", "LFO delay", Unit::seconds, 0, 4, 0.5f), knob ("portamento", "Portamento", Unit::milliseconds, 0, 2000, 0, 0.4f),
        knob ("eq-low", "Low EQ", Unit::decibel, -12, 12, 0), knob ("eq-high", "High EQ", Unit::decibel, -12, 12, 0),
        list ("chorus", "Chorus", { "From the sound", "Off", "Chorus 1", "Chorus 2", "Flanger 1", "Flanger 2", "Feedback chorus", "Tremolo", "Chorus tremolo", "Dimension" }), knob ("chorus-rate", "Chorus rate", Unit::ratio, 0.25f, 4, 1, 0.4f), knob ("chorus-balance", "Chorus balance", pc, -100, 100, 0),
        list ("reverb", "Reverb", { "From the sound", "Off", "Small room", "Medium room", "Large hall", "Chapel", "Gate", "Reverse gate", "Cross delay", "Slapback" }), knob ("reverb-balance", "Reverb balance", pc, -100, 100, 0),
        list ("colour", "Colour", { "Clean", "Fine grain", "Coarse grain" }, 1), knob ("level", "Level", Unit::decibel, -24, 12, 0),
        list ("upper-own", "Upper own attack", { "Off", "File 1", "File 2", "File 3", "File 4" }), list ("lower-own", "Lower own attack", { "Off", "File 1", "File 2", "File 3", "File 4" }) };
    registry.add ({ i, [] { return std::make_unique<AttackAndAir>(); } });
}
} // namespace mr::synth
