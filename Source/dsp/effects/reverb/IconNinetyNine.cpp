// Ninety-Nine: one knob for the program and nothing to edit. Everything happens in half a second of memory at 31.25
// kHz: a ring of four stations, each two all-passes and a stretch of memory, or a row of 24 places in it, or both in
// turn. The row can rise: then the reverb blooms or plays backwards. A capacitor behind the converter takes the edge off.
//   ring:  in > station > loss > station > loss > station > loss > station > loss > back; outputs from eight places
//   row:   in > four all-passes > 24 places with a slope (flat: gate, rising: reverse) > (into the ring: bloom)
#include "IconCells.h"

#include <cstdio>

namespace mr::reverb
{
namespace
{
using namespace icon;

enum class Way { ring, gate, reverse, bloom, flange, chorus, delay, shift };
struct Program { Way way = Way::ring; double seconds = 1.0, size = 0.6, tone = 6000.0, again = 0.0, rate = 0.3, depth = 0.5; int side = 0; };
constexpr const char* kTone[3] { "Bright", "Warm", "Dark" };
constexpr double kEdge[3] { 11000.0, 5600.0, 2900.0 };

// What stands behind each number. Families and their order as on the original, the rest is ours.
Program programOf (int number) noexcept
{
    Program p; const int k = (number - 1) % 3; p.tone = kEdge[k];
    if (number <= 29)      { const double x = (number - 1) / 28.0; p.seconds = 0.2 * std::pow (90.0, std::pow (x, 0.92)); p.size = number <= 9 ? 0.34 + 0.03 * k : number <= 20 ? 0.60 + 0.04 * k : 0.92 + 0.04 * k; }
    else if (number <= 39) { p.way = Way::gate; const int q = (number - 30) % 5; p.seconds = 0.10 + 0.085 * q; p.side = number >= 35 ? 1 : 0; p.tone = kEdge[q % 3]; }
    else if (number <= 49)
    {
        p.way = Way::reverse; p.seconds = 0.14 + 0.08 * ((number - 40) % 5); p.tone = kEdge[(number - 40) % 3];
        if (number == 45) { p.way = Way::bloom; p.seconds = 0.36; p.size = 0.95; p.again = 4.5; p.tone = 6500.0; } if (number == 49) { p.way = Way::bloom; p.seconds = 0.47; p.size = 1.0; p.again = 9.0; p.tone = 4200.0; }
        if (number == 47 || number == 48) p.again = number == 47 ? 0.45 : 0.66;
    }
    else if (number <= 59) { p.way = Way::flange; const int q = number - 50; p.rate = 0.07 * std::pow (1.55, q); p.depth = 1.0 - 0.07 * q; p.again = q % 3 == 0 ? 0.6 : 0.3; p.side = q & 1; p.tone = 12000.0; }
    else if (number <= 69) { p.way = Way::chorus; const int q = number - 60; p.rate = 0.18 * std::pow (1.35, q); p.depth = 0.35 + 0.065 * q; p.tone = 11000.0; }
    else if (number <= 89) { p.way = Way::delay; const int q = (number - 70) % 10; p.seconds = 0.05 + 0.05 * q; p.again = number >= 80 ? 0.55 : 0.0; p.tone = number >= 80 ? 6000.0 : 11000.0; }
    else                   { p.way = Way::shift; const int q = number - 90; p.seconds = 0.12 + 0.038 * q; p.side = q; p.tone = kEdge[q % 2]; p.again = q >= 5 ? 0.4 : 0.0; }
    return p;
}
std::string nameOf (int number)
{
    const auto p = programOf (number); char s[64]; const char* tone = p.tone > 9000.0 ? kTone[0] : p.tone > 4500.0 ? kTone[1] : kTone[2]; const int ms = (int) std::lround (1000.0 * p.seconds);
    switch (p.way)
    {
        case Way::ring:    std::snprintf (s, sizeof s, "%02d %s %s %.1f s", number, number <= 9 ? "Small" : number <= 20 ? "Medium" : "Large", tone, p.seconds); break;
        case Way::gate:    std::snprintf (s, sizeof s, "%02d %s Gate %s %d ms", number, p.side ? "Fast" : "Soft", tone, ms); break;
        case Way::reverse: std::snprintf (s, sizeof s, "%02d Reverse %s %d ms%s", number, tone, ms, p.again > 0.0 ? " Regen" : ""); break;
        case Way::bloom:   std::snprintf (s, sizeof s, "%02d Bloom %s", number, number == 45 ? "1" : "2"); break;
        case Way::flange:  std::snprintf (s, sizeof s, "%02d Flange %.2f Hz%s", number, p.rate, p.side ? " Pan" : ""); break;
        case Way::chorus:  std::snprintf (s, sizeof s, "%02d Chorus %.1f Hz", number, p.rate); break;
        case Way::delay:   std::snprintf (s, sizeof s, "%02d Delay %d ms%s", number, ms, p.again > 0.0 ? " Regen" : ""); break;
        default:           std::snprintf (s, sizeof s, "%02d Taps %d ms%s", number, ms, p.again > 0.0 ? " Regen" : ""); break;
    }
    return s;
}

class NinetyNine : public ReverbBlock
{
public:
    enum Param { program, mix, input, level, trails };
    static constexpr int S = 4, kRow = 24;
    using ReverbBlock::ReverbBlock;

protected:
    static constexpr double kA[S] { 9.7, 13.1, 11.3, 15.7 }, kB[S] { 21.7, 26.3, 19.1, 29.9 }, kM[S] { 57.7, 71.9, 63.1, 79.3 };   // with everything at full size: 0.42 s
    void build() override
    {
        clock_.prepare (fs_, 31250.0, 13000.0); const double fs = clock_.rate(); for (int s = 0; s < S; ++s) { a_[s].prepare (0.001 * kA[s] * fs + 4.0); b_[s].prepare (0.001 * kB[s] * fs + 4.0); m_[s].prepare (0.001 * kM[s] * fs + 4.0); }
        row_.prepare (0.53 * fs); boil_.prepare (fs, { 3.7, 5.9, 8.9, 12.7 }); change_.prepare (fs_); lfo_.prepare (fs_);
    }
    void clear() noexcept override { clock_.clear(); for (int s = 0; s < S; ++s) { a_[s].clear(); b_[s].clear(); m_[s].clear(); dull_[s] = 0.0f; } row_.clear(); boil_.clear(); lfo_.reset(); for (auto& t : top_) t.reset(); back_ = 0.0f; for (auto& p : place_) p = 60.0; }
    void settings (bool now) noexcept override { change_.ask (choice (program) + 1, now); in_ = (float) dsp::dbToGain (value (input)); reverb::ReverbBlock::mix (value (mix), dsp::dbToGain (value (level) - 0.5 * value (input))); aim(); }
    void aim() noexcept
    {
        const auto p = programOf (change_.program()); const double fs = clock_.rate(), ring = p.way == Way::bloom ? p.again : p.seconds; now_ = p; double all = 0.0;
        for (int s = 0; s < S; ++s) { na_[s] = prime (0.001 * kA[s] * p.size * fs); nb_[s] = prime (0.001 * kB[s] * p.size * fs); nm_[s] = prime (0.001 * kM[s] * p.size * fs); const double sum = 1.2 * (na_[s] + nb_[s]) + nm_[s]; all += sum; pass_[s] = (float) toGain (sum / fs, ring); }
        // The treble lasts a third to a half as long: one pole per station, the same for all.
        soft_ = (float) (1.0 - std::exp (-2.0 * kPi * p.tone * (ring > 3.0 ? 1.15 : 0.95) / fs)); share_ = (float) std::clamp (0.30 + 0.12 * std::log2 (p.tone / 2900.0) - 0.05 * std::log2 (std::max (1.0, ring)), 0.15, 0.6);
        for (auto& t : top_) t.set (fs, 7204.0);
        double power = 0.0; const bool rises = p.way == Way::reverse || p.way == Way::bloom, soft = p.way == Way::gate && p.side == 0;
        for (int k = 0; k < kRow; ++k)
        {
            const double x = (k + 0.6) / kRow, h = rises ? std::pow (x, 1.7) : soft ? std::min (1.0, 3.2 * (1.0 - x) + 0.05) : 1.0, jitter = 0.45 / kRow * std::sin (9.1 * k * k + 1.0); power += h * h;
            for (int c = 0; c < 2; ++c) { at_[c][k] = std::clamp ((int) ((x + jitter * (c == 0 ? 1.0 : -0.9)) * p.seconds * fs) + 1, 1, row_.room()); tall_[c][k] = (float) (h * (((k * 7 + 3 * c) >> 1 & 1) != 0 ? -1.0 : 1.0)); }
        }
        for (auto& c : tall_) for (float& h : c) h *= (float) (1.0 / std::sqrt (power));
        lfo_.rate (p.rate); trim (p.way == Way::ring ? 1.7 * evened (0.5 * all / fs, p.seconds) : p.way == Way::bloom ? 0.52 * evened (0.5 * all / fs, p.again) : p.way == Way::gate || p.way == Way::reverse ? 1.1 : 0.85);
        const double lasts = p.way == Way::ring ? p.seconds : p.way == Way::bloom ? p.again + 0.5 : p.again > 0.0 ? 4.0 : 0.7; reverb::ReverbBlock::trails (isOn (trails), 1.15 * lasts); for (int b = 0; b < kBands; ++b) show (b, decayOf ((1.2 * (na_[1] + nb_[1]) + nm_[1]) / fs, pass_[1] * shelfed (share_, soft_, kBandHz[b], fs)));
    }
    void tick() noexcept override { if (change_.tick()) { emptied(); clear(); aim(); } lfo_.tick(); }
    static float word (float x) noexcept { return std::nearbyint (std::clamp (x, -2.0f, 2.0f) * 32768.0f) / 32768.0f; }
    void ring (float in, float& x, float& y) noexcept
    {
        float v = m_[S - 1].at (nm_[S - 1]);
        for (int s = 0; s < S; ++s)
        {
            dull_[s] = settled (dull_[s] + soft_ * (v - dull_[s])); v = pass_[s] * (share_ * v + (1.0f - share_) * dull_[s]) + (s == 0 ? in : s == 2 ? -0.7f * in : 0.0f);
            const float d = a_[s].at (na_[s]), u = v - 0.5f * d; a_[s].write (u); v = d + 0.5f * u; const float e = b_[s].at (nb_[s]), w = v - 0.5f * e; b_[s].write (w); v = e + 0.5f * w;
            const float next = m_[s].at (nm_[s]); m_[s].write (word (v)); v = next;
        }
        const auto tap = [this] (int s, float share) { return m_[s].at (1 + (int) (share * nm_[s])); };
        x = 0.62f * (tap (0, 0.13f) - tap (1, 0.61f) + tap (2, 0.37f) + tap (3, 0.82f)); y = 0.62f * (tap (1, 0.17f) - tap (2, 0.71f) + tap (3, 0.29f) + tap (0, 0.88f));
    }
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override
    {
        clock_.process (l, r, outL, outR, n, [this] (float a, float b, float& x, float& y)
        {
            const auto& p = now_; const double fs = clock_.rate(); const float in = word (in_ * 0.5f * (a + b));
            const auto glide = [this] (int k, double want) { place_[k] += 0.02 * (want - place_[k]); return std::clamp (place_[k], 3.0, (double) row_.room() - 3.0); };
            switch (p.way)
            {
                case Way::ring: ring (boil_.process (in, 0.6f), x, y); break;
                case Way::gate: case Way::reverse: case Way::bloom:
                {
                    row_.write (word (boil_.process (in + back_, 0.62f))); x = y = 0.0f; for (int k = 0; k < kRow; ++k) { x += tall_[0][k] * row_.at (at_[0][k]); y += tall_[1][k] * row_.at (at_[1][k]); }
                    if (p.way == Way::reverse) back_ = (float) p.again * row_.at (std::min (row_.room(), (int) (p.seconds * fs)));
                    if (p.way == Way::bloom) { const float u = x, v = y; ring (0.8f * (u + v), x, y); x = 0.45f * u + x; y = 0.45f * v + y; } break;
                }
                case Way::flange:
                {
                    row_.write (in + (float) p.again * back_); const double w = 0.5 + 0.5 * lfo_.at(), w2 = 0.5 + 0.5 * lfo_.at (0.25); x = row_.read (glide (0, 5.0 + 0.0065 * fs * p.depth * w)); y = row_.read (glide (1, 5.0 + 0.0065 * fs * p.depth * w2)); back_ = 0.5f * (x + y);
                    if (p.side) { const float q = (float) (0.5 + 0.45 * lfo_.at (0.1)); x *= q; y *= 1.0f - q; } break;
                }
                case Way::chorus: row_.write (in); x = y = 0.0f; for (int k = 0; k < 4; ++k) (k & 1 ? y : x) += 0.72f * row_.read (glide (k, fs * (0.012 + 0.004 * k + 0.0042 * p.depth * lfo_.at (0.25 * k)))); break;
                case Way::delay: row_.write (in + (float) p.again * back_); x = row_.at (std::min (row_.room(), (int) (p.seconds * fs))); dull_[0] = settled (dull_[0] + soft_ * (x - dull_[0])); back_ = dull_[0]; y = x; break;
                default:
                {
                    row_.write (in + (float) p.again * back_); constexpr float part[4] { 1.0f, 0.64f, 0.83f, 0.41f }; x = y = 0.0f; for (int k = 0; k < 4; ++k) (((k + p.side) & 1) ? y : x) += (0.9f - 0.12f * k) * row_.at (std::max (2, (int) (part[k] * p.seconds * fs))); back_ = 0.5f * (x + y); break;
                }
            }
            x = (float) top_[0].low (x); y = (float) top_[1].low (y);
        });
        change_.process (outL, outR, n);
    }

private:
    SlowClock clock_;
    Line a_[S], b_[S], m_[S], row_;
    Chain<4> boil_;
    Turn lfo_;
    Change change_;
    Program now_;
    dsp::OnePole top_[2];
    int na_[S] {}, nb_[S] {}, nm_[S] {}, at_[2][kRow] {}; float pass_[S] {}, dull_[S] {}, tall_[2][kRow] {}, soft_ = 1.0f, share_ = 0.4f, back_ = 0.0f, in_ = 1.0f; double place_[4] {};
};
} // namespace

void addNinetyNine (Registry& r)
{
    std::vector<std::string> names; for (int p = 1; p <= 99; ++p) names.push_back (nameOf (p));
    EffectInfo i;
    i.id = "reverb.ninety-nine"; i.name = "Ninety-Nine";
    i.reference = "Alesis MidiVerb II";
    i.note = "99 programs and nothing to edit, in the families of the original: 1 to 29 reverb, 30 to 39 gate, 40 to 49 reverse with both Blooms at 45 and 49, 50 to 59 flange, 60 to 69 chorus, 70 to 89 delay, 90 to 99 special. Half a second of memory, 31.25 kHz, 16 bits and the 7.2 kHz capacitor are published. "
             "The programs themselves are not copied: their times, tones and names are our own. The triggered flanges run free. Trails is added.";
    i.params = { choices ("program", "Program", names, 44), icon::percent ("mix", "Mix", 34.0f), linear ("input", "Input", Unit::decibel, -12.0f, 12.0f, 0.0f), linear ("level", "Output", Unit::decibel, -24.0f, 12.0f, 0.0f), icon::tailSwitch() };
    addBlock<NinetyNine> (r, i);
}
} // namespace mr::reverb
