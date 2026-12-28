// What makes six sines in 32 ways themselves: the wiring against two published descriptions, levels and depth of modulation
// against the published table, the envelope against Yamaha's own times, and voice files, whole ones and damaged ones.
#include "../Source/dsp/effects/synth/FmSix.cpp"
#include "bench/AllocationHooks.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <random>
#include <set>

using namespace mr; using namespace mr::synth;
namespace
{
int checks = 0, bad = 0; long long taken = 0;
void check (const char* what, bool ok, double value = 0.0) { ++checks; if (! ok) { ++bad; std::printf ("FAIL  %s  %.5g\n", what, value); } }
void near (const char* what, double got, double want, double within) { ++checks; if (! (std::abs (got - want) <= within)) { ++bad; std::printf ("FAIL  %s  %.5g instead of %.5g\n", what, got, want); } }
double db (double x) { return 20.0 * std::log10 (x + 1e-12); }

// --- playing ---
NoteEvent ev (NoteEvent::Kind k, int n = 60, double v = 0.0) { NoteEvent e; e.kind = k; e.note = (unsigned char) n; e.value = (float) v; return e; }
NoteEvent on (int n, double v = 100.0 / 127.0) { return ev (NoteEvent::Kind::on, n, v); }
NoteEvent off (int n) { return ev (NoteEvent::Kind::off, n); }
struct At { int at; NoteEvent e; };
const EffectDef& def() { static const Registry r = [] { Registry x; addFmSix (x); return x; }(); return *r.all()[0]; }
int index (const std::string& id) { const auto& p = def().info.params; for (size_t i = 0; i < p.size(); ++i) if (p[i].id == id) return (int) i; check (("a parameter called " + id).c_str(), false); return 0; }
struct Player
{
    std::unique_ptr<Effect> fx = def().create(); double rate; std::vector<std::filesystem::path> files;
    explicit Player (double r = 48000.0) : rate (r) { fx->prepare (r, 512); const auto& p = def().info.params; for (size_t i = 0; i < p.size(); ++i) fx->setParameter ((int) i, p[i].def); fx->reset(); }
    Player (Player&& o) noexcept : fx (std::move (o.fx)), rate (o.rate), files (std::move (o.files)) { o.files.clear(); }
    Player& operator= (Player&& o) noexcept { std::swap (fx, o.fx); std::swap (rate, o.rate); std::swap (files, o.files); return *this; }
    ~Player() { fx.reset(); std::error_code e; for (const auto& f : files) std::filesystem::remove (f, e); }
    Player& set (const std::string& id, double v) { fx->setParameter (index (id), (float) v); return *this; }
    bool load (const std::vector<uint8_t>& d, std::string& why) { static int n = 0; const auto f = std::filesystem::temp_directory_path() / ("six-op-test-" + std::to_string (std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string (++n) + ".syx"); std::ofstream (f, std::ios::binary).write ((const char*) d.data(), (std::streamsize) d.size()); files.push_back (f); const auto u = f.u8string(); return fx->loadResource (std::string (u.begin(), u.end()), why); }
    std::vector<float> play (const std::vector<At>& w, int total) { std::vector<float> l ((size_t) total), r ((size_t) total); std::vector<NoteEvent> now; size_t k = 0; for (int at = 0; at < total; at += 256) { const int n = std::min (256, total - at); now.clear(); while (k < w.size() && w[k].at < at + n) { now.push_back (w[k].e); now.back().offset = w[k].at - at; ++k; } Block b; b.left = l.data() + at; b.right = r.data() + at; b.numSamples = n; b.notes = now.data(); b.numNotes = (int) now.size(); { bench::AllocationWatch a; fx->process (b); taken += a.count(); } } return l; }
};
// One line of a spectrum, by its own window.
double line (const std::vector<float>& x, int at, int n, double hz, double rate = 48000.0) { std::complex<double> s = 0.0; double w = 0.0; for (int i = 0; i < n; ++i) { const double t = 2.0 * kPi * i / n, g = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t); s += g * (double) x[(size_t) (at + i)] * std::polar (1.0, -2.0 * kPi * hz * i / rate); w += g; } return 2.0 * std::abs (s) / w; }
double rms (const std::vector<float>& x, int at, int n) { double s = 0.0; for (int i = at; i < at + n; ++i) s += (double) x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / n); }

// --- writing voice files ---
std::vector<uint8_t> packed (const Patch& p)
{
    std::vector<uint8_t> d; for (int k = 5; k >= 0; --k) { const Op& o = p.op[(size_t) k]; for (auto v : o.rate) d.push_back (v); for (auto v : o.level) d.push_back (v); for (int v : { (int) o.breakPoint, (int) o.leftDepth, (int) o.rightDepth, o.leftCurve | o.rightCurve << 2, o.rateScaling | o.detune << 3, o.tremolo | o.velocity << 2, (int) o.output, o.fixed | o.coarse << 1, (int) o.fine }) d.push_back ((uint8_t) v); }
    for (auto v : p.pitchRate) d.push_back (v); for (auto v : p.pitchLevel) d.push_back (v); for (int v : { (int) p.algorithm, p.feedback | p.sync << 3, (int) p.lfoSpeed, (int) p.lfoDelay, (int) p.lfoPitch, (int) p.lfoLevel, p.lfoSync | p.lfoWave << 1 | p.lfoSense << 4, (int) p.transpose }) d.push_back ((uint8_t) v);
    for (int i = 0; i < 10; ++i) d.push_back ((uint8_t) (p.name[i] ? p.name[i] : ' ')); return d;
}
std::vector<uint8_t> plain (const Patch& p)
{
    std::vector<uint8_t> d; for (int k = 5; k >= 0; --k) { const Op& o = p.op[(size_t) k]; for (auto v : o.rate) d.push_back (v); for (auto v : o.level) d.push_back (v); for (int v : { o.breakPoint, o.leftDepth, o.rightDepth, o.leftCurve, o.rightCurve, o.rateScaling, o.tremolo, o.velocity, o.output, o.fixed, o.coarse, o.fine, o.detune }) d.push_back ((uint8_t) v); }
    for (auto v : p.pitchRate) d.push_back (v); for (auto v : p.pitchLevel) d.push_back (v); for (int v : { p.algorithm, p.feedback, p.sync, p.lfoSpeed, p.lfoDelay, p.lfoPitch, p.lfoLevel, p.lfoSync, p.lfoWave, p.lfoSense, p.transpose }) d.push_back ((uint8_t) v);
    for (int i = 0; i < 10; ++i) d.push_back ((uint8_t) (p.name[i] ? p.name[i] : ' ')); return d;
}
std::vector<uint8_t> wrapped (const std::vector<uint8_t>& data, int channel = 0)
{
    const bool bank = data.size() == 4096; std::vector<uint8_t> m { 0xF0, 0x43, (uint8_t) channel, (uint8_t) (bank ? 9 : 0), (uint8_t) (data.size() >> 7), (uint8_t) (data.size() & 127) }; unsigned s = 0; for (auto v : data) { m.push_back (v); s += v; } m.push_back ((uint8_t) ((128 - (s & 127)) & 127)); m.push_back (0xF7); return m;
}
std::vector<uint8_t> bankOf (const std::vector<Patch>& v) { std::vector<uint8_t> d; for (size_t i = 0; i < 32; ++i) for (auto b : packed (v[i % v.size()])) d.push_back (b); return d; }
bool same (const Patch& a, const Patch& b) { return plain (a) == plain (b); }

// Operator 1 alone at full level, square envelope, everything else silent.
Patch bare() { Patch p; p.algorithm = 31; p.lfoSense = 0; p.op[0].output = 99; std::snprintf (p.name, sizeof p.name, "BARE"); return p; }
Player with (const Patch& p, double rate = 48000.0) { Player x (rate); std::string why; check ("a voice written here loads", x.load (wrapped (plain (p)), why)); x.set ("sound", 0); return x; }
constexpr int S = 48000;

// ---------------------------------------------------------------------------------------------------------------
void wiring()
{
    // First description: the control table of the sound chip, read from photographs (K. Shirriff, "Yamaha DX7 chip reverse-engineering,
    // part 4"). For operators 6 to 1: where the next one's modulation comes from, whether the feedback register is loaded,
    // whether the sum is kept and added to, and by how many outputs the next one is divided (minus one).
    static const char* chip[32] {
        "1/100/0 1/000/0 1/000/1 0/001/0 1/010/1 5/011/0", "1/000/0 1/000/0 1/000/1 5/001/0 1/110/1 0/011/0", "1/100/0 1/000/1 0/001/0 1/010/0 1/010/1 5/011/0", "1/000/0 1/000/1 0/101/0 1/010/0 1/010/1 5/011/0",
        "1/100/2 0/001/0 1/010/2 0/011/0 1/010/2 5/011/0", "1/000/2 0/101/0 1/010/2 0/011/0 1/010/2 5/011/0", "1/100/0 0/001/0 2/011/1 0/001/0 1/010/1 5/011/0", "1/000/0 5/001/0 2/111/1 0/001/0 1/010/1 0/011/0",
        "1/000/0 0/001/0 2/011/1 5/001/0 1/110/1 0/011/0", "0/001/0 2/011/1 5/001/0 1/110/0 1/010/1 0/011/0", "0/101/0 2/011/1 0/001/0 1/010/0 1/010/1 5/011/0", "0/001/0 0/011/0 2/011/1 5/001/0 1/110/1 0/011/0",
        "0/101/0 0/011/0 2/011/1 0/001/0 1/010/1 5/011/0", "0/101/0 2/011/0 1/000/1 0/001/0 1/010/1 5/011/0", "0/001/0 2/011/0 1/000/1 5/001/0 1/110/1 0/011/0", "1/100/0 0/001/0 1/010/0 0/011/0 2/011/0 5/001/0",
        "1/000/0 0/001/0 1/010/0 5/011/0 2/111/0 0/001/0", "1/000/0 1/000/0 5/001/0 0/111/0 2/011/0 0/001/0", "1/100/2 4/001/2 0/011/0 1/010/0 1/010/2 5/011/0", "0/001/0 2/011/2 5/001/0 1/110/2 4/011/2 0/011/0",
        "1/001/3 3/001/3 5/011/0 1/110/3 4/011/3 0/011/0", "1/100/3 4/001/3 4/011/3 0/011/0 1/010/3 5/011/0", "1/100/3 4/001/3 0/011/0 1/010/3 0/011/3 5/011/0", "1/100/4 4/001/4 4/011/4 0/011/4 0/011/4 5/011/0",
        "1/100/4 4/001/4 0/011/4 0/011/4 0/011/4 5/011/0", "0/101/0 2/011/2 0/001/0 1/010/2 0/011/2 5/011/0", "0/001/0 2/011/2 5/001/0 1/110/2 0/011/2 0/011/0", "5/001/0 1/110/0 1/010/2 0/011/0 1/010/2 0/011/2",
        "1/100/3 0/001/0 1/010/3 0/011/3 0/011/3 5/011/0", "5/001/0 1/110/0 1/010/3 0/011/3 0/011/3 0/011/3", "1/100/4 0/001/4 0/011/4 0/011/4 0/011/4 5/011/0", "0/101/5 0/011/5 0/011/5 0/011/5 0/011/5 5/011/5" };
    for (int a = 0; a < 32; ++a)
    {
        // What the chip does with it, followed by hand: once around to fill the registers, once to read off.
        unsigned sum = 0, feedback = 0, late = 0, from[6] {}, outputs = 0; int select = 0, target = -1, source = -1, divide = 0, dividedBy[6] {}; const char* row = chip[a];
        for (int turnNo = 0; turnNo < 2; ++turnNo) for (int o = 5; o >= 0; --o)
        {
            const char* c = row + 8 * (5 - o); from[o] = select == 1 ? 1u << ((o + 1) % 6) : select == 2 ? sum : select == 3 ? late : select == 4 ? feedback : 0u; if (select == 5) target = o; dividedBy[o] = divide;
            const unsigned me = 1u << o; if (c[2] == '1') { feedback = me; source = o; } late = sum; sum = c[3] == '1' ? (c[4] == '1' ? sum | me : sum) : c[4] == '1' ? me : 0u; select = c[0] - '0'; divide = c[6] - '0'; if (o == 0) outputs = sum;
        }
        // Selection 3 takes the sum as it was before this operator joined it.
        const auto& w = kAlgorithms[(size_t) a]; bool links = true; for (int o = 0; o < 6; ++o) links = links && from[o] == w.from[o];
        check ("links as in the chip's table, algorithm", links, a + 1); check ("outputs as in the chip's table, algorithm", outputs == w.heard, a + 1); check ("feedback as in the chip's table, algorithm", source == w.source && target == w.target, a + 1);
        bool divided = true; for (int o = 0; o < 6; ++o) divided = divided && dividedBy[o] == ((w.heard >> o & 1u) != 0 ? w.heardCount - 1 : 0); check ("divided by the number of outputs, algorithm", divided, a + 1);
    }
    // Second description: the drawing in US patent 4,554,857 has 31 of them under older numbers. One of them (its 16) was dropped, two are missing.
    static constexpr Wiring drawn[31] { { { 2, 0, 4, 5, 6, 0 }, 13, 6, 6 }, { { 2, 0, 4, 5, 6, 0 }, 13, 2, 2 }, { { 2, 3, 0, 5, 6, 0 }, 14, 6, 6 }, { { 2, 3, 0, 5, 6, 0 }, 14, 4, 6 }, { { 2, 0, 4, 0, 6, 0 }, 135, 6, 6 }, { { 2, 0, 4, 0, 6, 0 }, 135, 5, 6 }, { { 2, 0, 45, 0, 6, 0 }, 13, 6, 6 }, { { 2, 0, 45, 0, 6, 0 }, 13, 2, 2 },
        { { 2, 3, 0, 56, 0, 0 }, 14, 3, 3 }, { { 2, 3, 0, 56, 0, 0 }, 14, 6, 6 }, { { 2, 0, 456, 0, 0, 0 }, 13, 2, 2 }, { { 2, 0, 456, 0, 0, 0 }, 13, 6, 6 }, { { 2, 0, 4, 56, 0, 0 }, 13, 6, 6 }, { { 2, 0, 4, 56, 0, 0 }, 13, 2, 2 }, { { 235, 0, 4, 0, 6, 0 }, 1, 6, 6 }, { { 246, 3, 0, 5, 0, 0 }, 1, 6, 6 }, { { 2, 3, 0, 6, 6, 0 }, 145, 6, 6 }, { { 234, 0, 0, 5, 6, 0 }, 1, 3, 3 },
        { { 3, 3, 0, 6, 6, 0 }, 1245, 3, 3 }, { { 3, 3, 0, 56, 0, 0 }, 124, 3, 3 }, { { 2, 0, 6, 6, 6, 0 }, 1345, 6, 6 }, { { 0, 0, 0, 6, 6, 0 }, 12345, 6, 6 }, { { 0, 3, 0, 6, 6, 0 }, 1245, 6, 6 }, { { 0, 0, 6, 6, 6, 0 }, 12345, 6, 6 }, { { 2, 0, 4, 5, 0, 0 }, 136, 5, 5 }, { { 0, 0, 4, 0, 6, 0 }, 1235, 6, 6 }, { { 0, 0, 4, 5, 0, 0 }, 1236, 5, 5 }, { { 0, 3, 0, 56, 0, 0 }, 124, 3, 3 }, { { 0, 3, 0, 56, 0, 0 }, 124, 6, 6 }, { { 0, 0, 0, 0, 6, 0 }, 12345, 6, 6 }, { { 0, 0, 0, 0, 0, 0 }, 123456, 6, 6 } };
    std::set<int> found; int strangers = 0; for (const auto& d : drawn) { int at = -1; for (int a = 0; a < 32; ++a) { const auto& w = kWirings[a]; if (std::equal (w.from, w.from + 6, d.from) && w.heard == d.heard && w.source == d.source && w.target == d.target) at = a + 1; } if (at < 0) ++strangers; else found.insert (at); }
    check ("30 of the 31 drawn in the patent are here", strangers == 1 && found.size() == 30, (double) found.size()); check ("and the two it lacks are 8 and 17", found.count (8) == 0 && found.count (17) == 0);
    // Third: the owner's manual counts who is heard.
    for (int a = 1; a <= 32; ++a) { const int n = kAlgorithms[(size_t) a - 1].heardCount; check ("as many outputs as the manual says, algorithm", a >= 7 && a <= 15 ? n == 2 : a >= 16 && a <= 18 ? n == 1 : a == 19 || a == 20 ? n == 3 : a >= 21 && a <= 23 ? n == 4 : a == 24 || a == 25 ? n == 5 : a == 32 ? n == 6 : n >= 2, a); }

    // And the sound does what the table says: who is heard alone, and who changes whom.
    Patch p = bare(); for (int o = 0; o < 6; ++o) { p.op[(size_t) o].output = 80; p.op[(size_t) o].coarse = (uint8_t) (o + 1); } p.feedback = 0; auto x = with (p); int wrong = 0;
    for (int a = 0; a < 32; ++a)
    {
        x.set ("algorithm", a + 1); std::array<std::vector<float>, 6> alone; const auto only = [&] (int m, int c) { for (int o = 0; o < 6; ++o) x.set ("op" + std::to_string (o + 1) + "-on", o == m || o == c ? 1 : 0); x.fx->reset(); return x.play ({ { 0, on (60) } }, 1500); };
        for (int o = 0; o < 6; ++o) { alone[(size_t) o] = only (o, o); if ((rms (alone[(size_t) o], 500, 1000) > 1e-3) != ((kAlgorithms[(size_t) a].heard >> o & 1u) != 0)) ++wrong; }
        for (int c = 0; c < 6; ++c) if ((kAlgorithms[(size_t) a].heard >> c & 1u) != 0) for (int m = 0; m < 6; ++m) if (m != c) { const auto both = only (m, c); double d = 0.0; for (size_t i = 500; i < 1500; ++i) d = std::max (d, (double) std::abs (both[i] - alone[(size_t) c][i] - alone[(size_t) m][i])); if ((d > 1e-3) != ((kAlgorithms[(size_t) a].from[c] >> m & 1u) != 0)) ++wrong; }
    }
    check ("played operator by operator, the 32 ways are heard as wired; wrong ones", wrong == 0, wrong);
}

void levels()
{
    // Full level at 99, 6 dB less for eight steps, 75 dB at 20's line and a faster fall below (Chowning and Bristow's table).
    Patch p = bare(); double full = 0.0; const double c3 = hertz (60);
    for (const auto& [level, less] : { std::pair { 99, 0.0 }, { 91, 6.02 }, { 50, 36.88 }, { 20, 59.46 }, { 10, 72.25 } }) { p.op[0].output = (uint8_t) level; auto x = with (p); const double l = line (x.play ({ { 0, on (60) } }, S / 2), S / 4, 8192, c3); if (level == 99) full = l; near ("output level, dB below 99", db (full / l), less, 0.1); }
    p.op[0].output = 99; for (const auto& [level, less] : { std::pair { 80, 13.55 }, { 50, 36.12 } }) { p.op[0].level = { 99, (uint8_t) level, (uint8_t) level, 0 }; auto x = with (p); near ("envelope level, dB below 99", db (full / line (x.play ({ { 0, on (60) } }, S / 2), S / 4, 8192, c3)), less, 0.1); }
    // Depth of modulation: the lines around a carrier are Bessel functions of the index in the same table.
    for (const auto& [level, depth] : { std::pair { 60, 0.4472 }, { 75, 1.6403 }, { 86, 4.2545 }, { 99, 13.1227 } })
    {
        Patch q = bare(); q.algorithm = 4; q.op[0].coarse = 10; q.op[1].output = (uint8_t) level; q.op[1].coarse = 1; auto x = with (q); const auto y = x.play ({ { 0, on (48) } }, S); const double f = hertz (48); double off_ = 0.0;
        for (int n = 0; n < 6; ++n) off_ = std::max (off_, std::abs (line (y, S / 4, 16384, (10 + n) * f) * 0.5 / full - std::abs (std::cyl_bessel_j ((double) n, depth)))); check ("lines of modulation as the table's index says, largest error", off_ < 0.02, off_);
    }
    // Across the keyboard: 22 dB per octave for a straight line at 99, nothing at the break point, never above the dial's 99.
    p = bare(); p.op[0].breakPoint = 39; p.op[0].leftDepth = p.op[0].rightDepth = 99; auto x = with (p); const auto at = [&] (int n) { x.fx->reset(); return db (rms (x.play ({ { 0, on (n) } }, S / 4), S / 8, S / 8)); };
    const double here = at (60); near ("level scaling an octave below, dB", at (48) - here, -22.0, 0.3); near ("level scaling an octave above, dB", at (72) - here, -22.0, 0.3); near ("beside the break point", at (61) - here, 0.0, 0.05);
    p.op[0].leftCurve = p.op[0].rightCurve = 3; x = with (p); near ("scaling cannot lift what is at 99", at (72) - here, 0.0, 0.05);
    // Velocity: a key at 100 plays the dial's level, softer keys less, and nothing changes at 0.
    p = bare(); x = with (p); const auto hit = [&] (double v) { x.fx->reset(); return db (rms (x.play ({ { 0, on (60, v) } }, S / 4), S / 8, S / 8)); }; near ("no velocity at 0, dB between soft and hard", hit (1.0) - hit (0.1), 0.0, 0.01); p.op[0].velocity = 7; x = with (p); check ("velocity at 7, dB between half and 100", hit (100.0 / 127.0) - hit (0.5) > 8.0); near ("a key at 100 plays the dial's level", hit (100.0 / 127.0), here, 0.1);
}

void envelopes()
{
    // Yamaha's manual: with rate 1 at 0 the sound takes about 40 seconds to its loudest. Measurement: rate 0 falls 0.2819 dB a second, rate 99 16165 dB.
    Patch p = bare(); p.op[0].rate = { 0, 99, 99, 99 }; auto x = with (p); auto y = x.play ({ { 0, on (60) } }, 44 * S); const double top = rms (y, 43 * S, S / 2); int reached = 0; while (reached + 480 < 44 * S && rms (y, reached, 480) < 0.995 * top) reached += 480; near ("rise at rate 0, seconds", reached / (double) S, 40.0, 1.5); std::printf ("      rise at rate 0: %.1f s\n", reached / (double) S);
    double before = 0.0; bool straight = true; for (int i = S; i < 38 * S; i += S) { const double l = db (rms (y, i, 4800)); straight = straight && l > before - 0.05 + (i == S ? -200.0 : 0.0); before = l; } check ("and never falls on its way", straight);
    for (const auto& [rate, speed] : { std::pair { 0, 0.2819 }, { 25, 4.51 }, { 50, 72.2 }, { 75, 1155.0 }, { 99, 16165.0 } })
    {
        p.op[0].rate = { 99, (uint8_t) rate, 99, 99 }; p.op[0].level = { 99, 0, 0, 0 }; x = with (p); const double span = std::min (4.0, 45.0 / speed); y = x.play ({ { 0, on (84) } }, 5 * S); const int n = 368, a = std::max (240, (int) (0.1 * span * S)), b = std::max (a + 96, (int) (span * S)); // eight periods of C5 fit in 368 samples closely enough
        const double fall = rate == 99 ? 0.0 : (db (rms (y, a, n)) - db (rms (y, b, n))) / ((b - a) / (double) S); if (rate != 99) near ("fall at a rate, dB a second", fall / speed, 1.0, 0.03);
        else { int quietAt = 0; for (int i = 0; i < S; ++i) if (std::abs (y[(size_t) i]) > 1e-5f) quietAt = i; near ("rate 99 from full to nothing, ms", quietAt / 48.0, 6.5, 2.0); }
    }
    // Rate scaling: three keys at a time, faster towards the top; level 4 is where a key begins and ends.
    p.op[0].rate = { 99, 40, 99, 99 }; p.op[0].rateScaling = 7; x = with (p); const auto fallAt = [&] (int note) { x.fx->reset(); const auto z = x.play ({ { 0, on (note) } }, S / 2); return (db (rms (z, 960, 960)) - db (rms (z, 2400, 960))) * S / 1440.0; }; const double low = fallAt (60), high = fallAt (84); check ("higher keys fall faster with rate scaling 7, times", high / low > 2.5 && high / low < 4.6, high / low);
    p = bare(); p.op[0].level = { 99, 99, 99, 80 }; p.op[0].rate = { 30, 99, 99, 40 }; x = with (p); y = x.play ({ { 0, on (60) }, { 3 * S, off (60) } }, 8 * S); near ("a key begins at level 4, dB", db (rms (y, 480, 960) / rms (y, 2 * S, S / 2)), -13.5, 1.5); near ("and ends there, still sounding", db (rms (y, 7 * S, S / 2) / rms (y, 2 * S, S / 2)), -13.5, 0.3);
    y = x.play ({ { 0, ev (NoteEvent::Kind::allOff) } }, S); check ("all off ends even that", rms (y, S / 2, S / 4) == 0.0);
}

void pitches()
{
    // Ratio with fine, one half at 0, fixed from 1 to 9772 Hz whatever the key.
    const auto strongest = [] (Player& x, int note, double want) { x.fx->reset(); const auto y = x.play ({ { 0, on (note) } }, S); double best = 0.0, at = 0.0; for (double c = -20.0; c <= 20.0; c += 0.5) { const double f = want * std::exp2 (c / 1200.0), l = line (y, S / 4, 32768, f); if (l > best) { best = l; at = c; } } return best > 0.01 ? at : 999.0; };
    Patch p = bare(); p.op[0].coarse = 0; auto x = with (p); near ("coarse 0 is one half, cents", strongest (x, 69, 220.0), 0.0, 1.0); p.op[0].coarse = 3; p.op[0].fine = 41; x = with (p); near ("coarse 3 fine 41, cents", strongest (x, 57, 220.0 * 4.23), 0.0, 1.0);
    p.op[0].fixed = 1; p.op[0].coarse = 2; p.op[0].fine = 64; x = with (p); near ("fixed, cents", strongest (x, 40, 436.5), 0.0, 1.0); near ("fixed under another key", strongest (x, 80, 436.5), 0.0, 1.0); p.op[0].coarse = 1; p.op[0].fine = 0; near ("lowest decade", fixedHertz (p.op[0]), 10.0, 0.001); p.op[0].coarse = 3; p.op[0].fine = 99; near ("highest fixed frequency, Hz", fixedHertz (p.op[0]), 9770.0, 5.0);
    p = bare(); p.transpose = 36; x = with (p); near ("transpose 36 is an octave up, cents", strongest (x, 60, hertz (72)), 0.0, 1.0); near ("detune from -7 to +7 at C3, Hz", 261.63 * (std::exp2 (detuneCents (14, 261.63) / 1200.0) - std::exp2 (detuneCents (0, 261.63) / 1200.0)), 1.2, 0.02);
    p = bare(); p.pitchLevel = { 50, 50, 50, 99 }; near ("pitch envelope at 99, semitones", pitchLevel (99), 48.0, 0.01); near ("at 0", pitchLevel (0), -48.0, 0.01); near ("at 50", pitchLevel (50), 0.0, 0.0);
    near ("slowest LFO, Hz", lfoHertz (0), 0.06, 0.001); near ("fastest LFO, Hz", lfoHertz (99), 50.0, 0.2); near ("vibrato at 99 and 7, semitones", pitchSense (7), 12.0, 0.0);
    // The LFO in the sound: a square at 7 and 99 makes two tones two octaves apart; amplitude at 99 and 3 breathes down to nothing.
    p = bare(); p.lfoWave = 3; p.lfoSpeed = 0; p.lfoPitch = 99; p.lfoSense = 7; x = with (p); x.set ("lfo-speed", 10); auto y = x.play ({ { 0, on (60) } }, 2 * S); check ("square vibrato: an octave up, then an octave down", line (y, 9600, 16384, hertz (72)) > 0.02 && line (y, S, 16384, hertz (48)) > 0.02);
    p = bare(); p.lfoWave = 4; p.lfoSpeed = 30; p.lfoLevel = 99; p.op[0].tremolo = 3; x = with (p); y = x.play ({ { 0, on (72) } }, S); double most = 0.0, least = 1.0; for (int i = S / 4; i < S - 960; i += 240) { const double l = rms (y, i, 480); most = std::max (most, l); least = std::min (least, l); } check ("level modulation at its fullest, dB", db (most / least) > 40.0, db (most / least));
    p.lfoDelay = 99; x = with (p); y = x.play ({ { 0, on (72) } }, 6 * S); most = 0.0; least = 1.0; for (int i = S / 4; i < 2 * S; i += 240) { const double l = rms (y, i, 480); most = std::max (most, l); least = std::min (least, l); } check ("delay 99 keeps it still for two seconds, dB", db (most / least) < 0.5, db (most / least));
}

void sound()
{
    // Feedback: a sine at 0, more and more of a saw from 1 to 6, noise at 7 and full level. The same at every sample rate.
    const auto harmonics = [] (int feedback, double rate) { Patch p = bare(); p.op[0].output = 0; p.op[5].output = 99; p.feedback = (uint8_t) feedback; auto x = with (p, rate); const auto y = x.play ({ { 0, on (57) } }, (int) rate); std::vector<double> h; for (int k = 1; k <= 12; ++k) h.push_back (line (y, (int) (rate / 4), 16384, 220.0 * k, rate)); return h; };
    const auto none = harmonics (0, 48000), some = harmonics (3, 48000), more = harmonics (5, 48000); check ("no feedback, no harmonics, dB", db (none[1] / none[0]) < -90.0, db (none[1] / none[0])); check ("feedback 5 has more of them than 3", more[4] > 3.0 * some[4] && some[1] > 0.02 * some[0]); std::printf ("      feedback 5, harmonics 2 to 6 in dB:"); for (size_t k = 1; k < 6; ++k) std::printf (" %.1f", db (more[k] / more[0])); std::printf ("\n");
    double apart = 0.0; for (const double r : { 44100.0, 96000.0 }) { const auto o = harmonics (5, r); for (size_t k = 0; k < 8; ++k) apart = std::max (apart, std::abs (db (o[k] / more[k]))); } check ("feedback the same at 44.1, 48 and 96 kHz, dB", apart < 0.5, apart);
    // Folding: C6, two operators and feedback at a bright setting. Whatever lies between the harmonics does not belong there.
    { Patch p = bare(); p.algorithm = 4; p.feedback = 5; for (int o : { 0, 2, 4 }) p.op[(size_t) o].output = 99; for (int o : { 1, 3, 5 }) p.op[(size_t) o].output = 82; p.op[3].coarse = 7; auto x = with (p); const auto y = x.play ({ { 0, on (84) } }, S); const double f = hertz (84); double worst = 0.0, best = 0.0; for (int k = 1; k < 20; ++k) { best = std::max (best, line (y, S / 4, 16384, k * f)); for (double part : { 0.15, 0.3, 0.45, 0.6, 0.8 }) worst = std::max (worst, line (y, S / 4, 16384, (k + part) * f)); }
      double folded = 0.0; for (double base : { 48000.0, 192000.0 }) for (int k = 20; k < 190; ++k) { const double g = std::abs (std::remainder (k * f, base)); if (g < 22000.0 && std::abs (std::remainder (g, f)) > 15.0) folded = std::max (folded, line (y, S / 4, 16384, g)); } worst = std::max (worst, folded); check ("folding at C6, dB", db (worst / best) < -60.0, db (worst / best)); std::printf ("      folding at C6: %.0f dB\n", db (worst / best)); }
    // Clicks: with a low sine nothing belongs above 5 kHz, whatever is done to it.
    const auto above = [] (const std::vector<float>& y, int from, int to) { double worst = 0.0, a = 0.0, b = 0.0, c = 0.0; for (int i = from; i < to; ++i) { const double s = y[(size_t) i], d = s - 3 * a + 3 * b - c; c = b; b = a; a = s; if (i > from + 3) worst = std::max (worst, std::abs (d)); } return worst; }; // third difference: 0 dB at 8 kHz, -90 dB at 250 Hz
    { Patch p = bare(); p.op[0].rate = { 60, 99, 99, 50 }; auto x = with (p); std::vector<At> w; for (int i = 0; i < 24; ++i) w.push_back ({ i * 2400, on (40 + i) }); const auto y = x.play (w, 3 * S); check ("stealing the 17th to 24th key makes no click", above (y, 0, 3 * S) < 2.0e-3, above (y, 0, 3 * S)); check ("never more than 16 and those fading", x.fx->readout (1) <= 16.0f, x.fx->readout (1)); }
    { Patch p = bare(); for (auto& o : p.op) o.output = 90; auto x = with (p); x.play ({ { 0, on (45) } }, S / 4); double worst = 0.0; for (const auto& [id, v] : { std::pair { "algorithm", 22.0 }, { "op2-coarse", 3.0 }, { "op1-on", 0.0 }, { "op1-on", 1.0 }, { "op1-level", -40.0 }, { "level", -12.0 }, { "algorithm", 32.0 }, { "sound", 7.0 }, { "transpose", 5.0 } }) { x.set (id, v); worst = std::max (worst, above (x.play ({}, 4800), 0, 4800)); } check ("turning dials under a held key makes no click", worst < 6.0e-3, worst); }
    // Key sync: with it every key begins alike, without it none does.
    for (const int sync : { 1, 0 }) { Patch p = bare(); p.sync = (uint8_t) sync; auto x = with (p); const auto y = x.play ({ { 0, on (60) }, { 12000, off (60) }, { 24000, on (60) } }, S); double d = 0.0; for (size_t i = 0; i < 4000; ++i) d = std::max (d, (double) std::abs (y[i] - y[i + 24000])); check (sync != 0 ? "with key sync two keys are alike" : "without it they are not", (d < 1e-4) == (sync != 0), d); }
    // One voice: legato keeps the envelope going, letting go returns to the key before. Glide passes the notes between.
    { Patch p = bare(); auto x = with (p); x.set ("mode", 1); const auto y = x.play ({ { 0, on (60) }, { 12000, on (67) }, { 24000, off (67) } }, 48000); check ("one voice: the last key, then the one before", line (y, 14000, 8192, hertz (67)) > 0.02 && line (y, 14000, 8192, hertz (60)) < 0.002 && line (y, 30000, 8192, hertz (60)) > 0.02); }
    { Patch p = bare(); auto x = with (p); x.set ("glide", 1000); const auto y = x.play ({ { 0, on (60) }, { 12000, on (72) } }, 48000); check ("portamento takes its second for an octave", line (y, 12000 + 24000 - 1024, 2048, hertz (66)) > line (y, 12000 + 24000 - 1024, 2048, hertz (72))); }
    // Touch: harder keys and pressure are brighter in the electric piano.
    { const auto bright = [] (double v, double press) { Player x; const auto y = x.play ({ { 0, ev (NoteEvent::Kind::pressure, 0, press) }, { 1, on (57, v) } }, S / 2); double s = 0.0; for (int k = 3; k < 20; ++k) s += line (y, 2400, 8192, 220.0 * k); return db (s / line (y, 2400, 8192, 220.0)); }; const double soft = bright (0.35, 0), hard = bright (1.0, 0), pressed = bright (0.35, 1.0); check ("harder is brighter, dB", hard - soft > 10.0, hard - soft); check ("pressure is brighter, dB", pressed - soft > 5.0, pressed - soft); }
    // Every sound of our own: as loud as the others, in range, silent again.
    { double lowest = 99.0, highest = -99.0; for (size_t s = 1; s <= sounds().size(); ++s) { Player x; x.set ("sound", (double) s); const int k = sounds()[s - 1].name == std::string ("Round Bass") ? 36 : 57; const auto y = x.play ({ { 0, on (k) }, { 0, on (k + 7) }, { 2 * S, off (k) }, { 2 * S, off (k + 7) } }, 12 * S); const double l = db (rms (y, 0, S)); lowest = std::min (lowest, l); highest = std::max (highest, l); check (sounds()[s - 1].name, rms (y, 11 * S, S) < 1e-4, db (rms (y, 11 * S, S))); } check ("the sounds are equally loud, dB apart", highest - lowest < 5.0, highest - lowest); check ("at least twelve of them", sounds().size() >= 12); }
}

void files()
{
    std::mt19937 q (5); const auto any = [&] { Patch p; for (auto& o : p.op) { for (auto& v : o.rate) v = (uint8_t) (q() % 100); for (auto& v : o.level) v = (uint8_t) (q() % 100); o.breakPoint = (uint8_t) (q() % 100); o.leftDepth = (uint8_t) (q() % 100); o.rightDepth = (uint8_t) (q() % 100); o.leftCurve = q() & 3; o.rightCurve = q() & 3; o.rateScaling = q() & 7; o.tremolo = q() & 3; o.velocity = q() & 7; o.output = (uint8_t) (q() % 100); o.fixed = q() & 1; o.coarse = q() & 31; o.fine = (uint8_t) (q() % 100); o.detune = (uint8_t) (q() % 15); }
        for (auto& v : p.pitchRate) v = (uint8_t) (q() % 100); for (auto& v : p.pitchLevel) v = (uint8_t) (q() % 100); p.algorithm = q() & 31; p.feedback = q() & 7; p.sync = q() & 1; p.lfoSpeed = (uint8_t) (q() % 100); p.lfoDelay = (uint8_t) (q() % 100); p.lfoPitch = (uint8_t) (q() % 100); p.lfoLevel = (uint8_t) (q() % 100); p.lfoSync = q() & 1; p.lfoWave = (uint8_t) (q() % 6); p.lfoSense = q() & 7; p.transpose = (uint8_t) (q() % 49); for (int i = 0; i < 10; ++i) p.name[i] = (char) ('A' + q() % 26); return p; };
    std::vector<Patch> all; for (int i = 0; i < 32; ++i) all.push_back (any()); std::vector<Patch> got; std::string why; const auto raw = bankOf (all), bank = wrapped (raw), one = wrapped (plain (all[3]), 5);
    check ("sizes of the two forms", bank.size() == 4104 && one.size() == 163);
    const auto equal = [&] (size_t from) { bool s = true; for (size_t i = 0; i < got.size(); ++i) s = s && same (got[i], all[(from + i) % 32]); return s; };
    check ("32 voices come back as written", readVoices (bank, got, why) && got.size() == 32 && equal (0)); check ("the same without header", readVoices (raw, got, why) && got.size() == 32 && equal (0)); check ("one voice comes back as written", readVoices (one, got, why) && got.size() == 1 && equal (3));
    auto several = wrapped (plain (all[0])); for (const std::vector<uint8_t>& m : { std::vector<uint8_t> { 0xF0, 0x41, 1, 2, 3, 0xF7 }, std::vector<uint8_t> { 0xF0, 0x43, 0x10, 1, 2, 3, 0xF7 }, wrapped (plain (all[1])), wrapped (plain (all[2])) }) several.insert (several.end(), m.begin(), m.end()); check ("several messages, others between them", readVoices (several, got, why) && got.size() == 3 && equal (0), (double) got.size());
    auto two = bank; two.insert (two.end(), bank.begin(), bank.end()); check ("two banks: the first 32", readVoices (two, got, why) && got.size() == 32 && equal (0));
    const auto refused = [&] (const char* what, std::vector<uint8_t> d) { why.clear(); check (what, ! readVoices (d, got, why) && ! why.empty()); if (! why.empty()) std::printf ("      %-38s \"%s\"\n", what, why.c_str()); };
    refused ("refused: empty", {}); { auto d = bank; d.resize (3000); refused ("refused: cut short", d); } { auto d = one; d.resize (4); refused ("refused: cut in the header", d); } { auto d = bank; d[100] ^= 1; refused ("refused: checksum", d); } { auto d = bank; d[100] |= 0x80; refused ("refused: a value above 127", d); } { auto d = bank; d[4] = 0x10; refused ("refused: length in the header", d); }
    { auto d = one; d.back() = 0; refused ("refused: no end", d); } { std::vector<uint8_t> d (500, 7); refused ("refused: no message", d); } refused ("refused: another maker", { 0xF0, 0x41, 1, 2, 3, 4, 5, 0xF7 }); { auto d = raw; d[9] = 200; refused ("refused: raw with a value above 127", d); } { auto d = several; d[d.size() - 20] ^= 3; refused ("refused: one of several damaged", d); }
    { std::vector<uint8_t> d (4096, 127); check ("values out of range are brought into it", readVoices (wrapped (d), got, why) && got.size() == 32); bool in = true; for (const auto& p : got) for (const auto& o : p.op) in = in && o.output == 99 && o.rate[0] == 99 && o.detune == 14 && o.fine == 99 && p.transpose == 48 && p.lfoWave == 5; check ("each of them", in); }
    for (int i = 0; i < 20000; ++i) { auto d = q() % 2 ? one : several; for (int k = 0; k < 3; ++k) d[q() % d.size()] = (uint8_t) q(); if (q() % 4 == 0) d.resize (q() % d.size()); readVoices (d, got, why); check ("nothing but voices or a reason", got.size() <= 32 && (got.size() > 0 || ! why.empty())); }

    // In the instrument: slots, a damaged file, taking the file out, and loading while it plays.
    Patch low = bare(), high = bare(); high.transpose = 36; std::vector<Patch> pair { low, high }; Player x; x.set ("sound", 0); check ("a bank loads", x.load (wrapped (bankOf (pair)), why)); const auto octave = [&] { x.fx->reset(); const auto y = x.play ({ { 0, on (60) } }, S / 2); return line (y, S / 4, 8192, hertz (72)) > line (y, S / 4, 8192, hertz (60)); };
    check ("slot 1", ! octave()); x.set ("slot", 2); check ("slot 2", octave()); x.set ("slot", 32); check ("slot 32", octave()); auto broken = wrapped (bankOf ({ low })); broken[50] ^= 2; check ("a damaged file is refused", ! x.load (broken, why)); check ("with its name and the reason", why.find (".syx: ") != std::string::npos && why.find ("checksum") != std::string::npos); check ("and the sound stays", octave());
    x.set ("sound", 1); const auto built = [&] { x.fx->reset(); return x.play ({ { 0, on (60) } }, 9600); }; const auto own = built(); x.set ("sound", 0); check ("no such file", ! x.fx->loadResource ("no/such/file.syx", why)); check ("an empty path takes it out", x.fx->loadResource ("", why)); check ("then the first of our own plays", built() == own);
    x.fx->reset(); x.play ({ { 0, on (45) }, { 0, on (52) } }, 4800); bool fine = true; for (int i = 0; i < 12; ++i) { check ("loads while it plays", x.load (wrapped (bankOf (all)), why)); x.set ("slot", 1 + i); for (float s : x.play ({}, 1000)) fine = fine && std::isfinite (s) && std::abs (s) < 4.0f; x.fx->collectGarbage(); } check ("and stays in range", fine);
    // Voices nobody would write: 200 random ones, played with everything.
    double most = 0.0; for (int i = 0; i < 200; ++i) { if (i % 32 == 0) { for (auto& p : all) p = any(); x.load (wrapped (bankOf (all)), why); } x.set ("slot", 1 + i % 32); x.fx->reset(); for (float s : x.play ({ { 0, ev (NoteEvent::Kind::modulation, 0, 1) }, { 0, on (24 + i % 80, 1.0) }, { 500, on (30 + i % 60, 0.4) }, { 1000, ev (NoteEvent::Kind::bend, 0, (i % 25) - 12) }, { 3000, off (24 + i % 80) } }, 6000)) { fine = fine && std::isfinite (s); most = std::max (most, (double) std::abs (s)); } } check ("random voices stay finite and below 1", fine && most < 1.0, most);
}
} // namespace

int main()
{
    wiring(); levels(); envelopes(); pitches(); sound(); files(); check ("no memory is asked for while playing", taken == 0, (double) taken);
    std::printf ("%d checks, %d failed\n", checks, bad); return bad > 0 ? 1 : 0;
}
