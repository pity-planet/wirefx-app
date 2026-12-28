#pragma once
// Shared by the amplifier tests: the shape of the expected numbers, a way to run a
// network with chosen settings, and measurements on it.
#include "../Source/dsp/effects/amp/Network.h"
#include "../Source/dsp/effects/amp/Supply.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <map>
#include <set>
#include <string>
#include <vector>

#if defined (_M_X64) || defined (__x86_64__)
 #include <xmmintrin.h>
#endif

namespace amptest
{
// As on an audio thread.
struct FlushDenormals
{
#if defined (_M_X64) || defined (__x86_64__)
    FlushDenormals() noexcept { _mm_setcsr (_mm_getcsr() | 0x8040u); }
#else
    FlushDenormals() noexcept {}
#endif
};

constexpr double kPi = 3.14159265358979323846;

// --- expected numbers, see AmpTestData*.h ------------------------------------------
struct Setting  { int param = -1; float value = 0.0f; };       // in the units of the parameter
struct Volt     { const char* block = nullptr; const char* node = ""; double printed = 0, computed = 0; Setting set[8]; };
struct Stage    { const char* block = nullptr; const char* tube = ""; double plate = 0, cathode = 0, grid = 0, milliamps = 0; };
struct Output   { const char* block = nullptr; double milliamps = 0, grid = 0, screenMilliamps = 0, watts = 0, ratedWatts = 0, load = 0, supplyMilliamps = 0, ripple = 0; };
struct Response { const char* block = nullptr; const char* node = ""; Setting set[8]; double hz[5] {}, db[5] {}; };
struct Feedback { const char* block = nullptr; const char* parts = ""; double db[3] {}; }; // gain at 100, 1000 and 5000 Hz without these parts
struct Level    { const char* block = nullptr; const char* node = ""; Setting set[8]; double hz = 0, input = 0, printed = 0, computed = 0; };

// --- bookkeeping ------------------------------------------------------------------------
inline int failed = 0, total = 0;
inline void between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-62s %-12.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
}
inline int finish() { std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }

// A block with some of its parts changed.
struct Changed
{
    std::vector<mr::amp::Part> parts;
    mr::amp::BlockData data;
    explicit Changed (const mr::amp::BlockData& d) : parts (d.parts, d.parts + d.numParts), data (d) { data.parts = parts.data(); }
    Changed (const Changed&) = delete;
    Changed& operator= (const Changed&) = delete;
    int scale (const char* ref, double factor) { int n = 0; for (auto& p : parts) if (std::strcmp (p.ref, ref) == 0) { p.value *= factor; ++n; } return n; }
};

// --- a network with settings ----------------------------------------------------------------
// The solver keeps room for a limited number of watched nodes in each cluster and says so when there are more. They are
// then measured in several runs of the same amplifier. measure (first, some) builds its amplifier before anything else.
template <typename Fn> void inBatches (const std::vector<std::string>& nodes, Fn&& measure)
{
    const std::function<void (size_t, size_t)> run = [&] (size_t first, size_t count)
    {
        try { measure (first, std::vector<std::string> (nodes.begin() + (std::ptrdiff_t) first, nodes.begin() + (std::ptrdiff_t) (first + count))); }
        catch (const std::runtime_error&) { if (count < 2) throw; run (first, count / 2); run (first + count / 2, count - count / 2); }
    };
    run (0, nodes.size());
}

struct Options
{
    double rate = 192000.0;
    bool undivided = false, loudspeaker = false;
    bool asDrawn = true;        // see Network::Options
    bool supply = true;         // the chain of filters behind an ideal source; off: ideal voltages everywhere
};

class Rig
{
public:
    Rig (const mr::amp::BlockData& data, const std::vector<std::string>& watch = {}, const Options& options = {}) : data_ (data), options_ (options)
    {
        mr::amp::Network::Options o;
        o.undivided = options.undivided; o.asDrawn = options.asDrawn; o.watch = watch;
        load_ = knob ("load");
        if (load_ >= 0) { o.speakerParameter = load_; for (int i = 0; i < data.numParts; ++i) if (std::strcmp (data.parts[i].ref, "RL") == 0) o.speakerOhm = data.parts[i].value; }
        net.prepare (data, options.rate, o);
        if (load_ >= 0) net.setSwitch (load_, options.loudspeaker ? 0 : 1);
        net.refresh();
    }
    int knob (const char* id) const { for (int i = 0; i < data_.numKnobs; ++i) if (std::strcmp (data_.knobs[i].id, id) == 0) return i; return -1; }
    void set (int param, float value)
    {
        const auto& k = data_.knobs[param];
        if (k.choices != nullptr || k.unit == mr::Unit::onOff) net.setSwitch (param, (int) std::lround (value)); else net.setPosition (param, value / 10.0);
    }
    template <size_t N> void set (const Setting (&settings)[N]) { for (const auto& s : settings) if (s.param >= 0) set (s.param, s.value); }
    void set (const char* id, float value) { const int i = knob (id); if (i >= 0) set (i, value); }
    // Steady state at the present settings.
    bool settle()
    {
        net.refresh();
        dc.clear();
        if (! net.solveDc (dc)) return false;
        net.start (dc);
        count_ = net.numSupplies();
        if (count_ == 0 || ! options_.supply) { count_ = 0; return true; }
        for (int i = 0; i < 4; ++i) net.step (0.0, true);
        mr::amp::PowerSupply::Point point;
        net.supplyCurrents (point.amps.data());
        net.start (dc);
        std::vector<std::string> names;
        for (int i = 0; i < count_; ++i) { names.push_back (net.supplyName (i)); point.volts[(size_t) i] = supplyVolts_[i] = dc[(size_t) net.supplyNode (i)]; supplyMove_[i] = 0.0; }
        supply_.prepare (data_, options_.rate / kSteps, names);
        supply_.setSag (0.0);
        supply_.use (point); supply_.start();
        step_ = 0;
        return true;
    }
    // One step of network and supply.
    void step (double input)
    {
        for (int i = 0; i < count_; ++i) { supplyVolts_[i] += supplyMove_[i]; net.moveSupply (i, supplyVolts_[i]); }
        const bool last = ++step_ >= kSteps;
        net.step (input, last);
        if (! last) return;
        step_ = 0;
        if (count_ == 0) return;
        double amps[mr::amp::PowerSupply::kMaxNodes], volts[mr::amp::PowerSupply::kMaxNodes];
        net.supplyCurrents (amps);
        supply_.step (amps, volts);
        for (int i = 0; i < count_; ++i) supplyMove_[i] = (volts[i] - supplyVolts_[i]) / kSteps;
    }
    double parallel (const char* tube) const { for (const auto& p : partsOf (tube)) return p; return 1.0; }
    double volts (const std::string& node) const { const int n = net.node (node); return n < 0 ? NAN : net.voltage (n); }

    mr::amp::Network net;
    std::vector<double> dc;
private:
    // Number of parallel tubes in a socket for the present switch positions.
    std::vector<double> partsOf (const char* tube) const
    {
        for (int i = 0; i < data_.numParts; ++i)
        {
            const auto& p = data_.parts[i];
            if (std::strcmp (p.ref, tube) != 0) continue;
            bool here = true;
            for (const auto& w : p.when) here = here && (w.param < 0 || ((w.mask >> net.switchOf (w.param)) & 1u) != 0);
            if (here) return { p.value };
        }
        return {};
    }
    static constexpr int kSteps = 4;
    const mr::amp::BlockData& data_;
    Options options_;
    int load_ = -1, count_ = 0, step_ = 0;
    mr::amp::PowerSupply supply_;
    double supplyVolts_[mr::amp::PowerSupply::kMaxNodes] {}, supplyMove_[mr::amp::PowerSupply::kMaxNodes] {};
};

// Gain in dB from the input to each node at each frequency, all sines at once. The
// frequencies have to be whole numbers of hertz.
inline std::vector<std::vector<double>> response (Rig& rig, const std::vector<std::string>& nodes, const std::vector<double>& hz, double amplitude, double rate, double window = 1.0, double wait = 0.4)
{
    struct Tone { double c, s, x, y; };
    std::vector<Tone> tones;
    for (double f : hz) { const double w = 2.0 * kPi * f / rate; tones.push_back ({ std::cos (w), std::sin (w), 0.0, 1.0 }); }
    std::vector<int> index;
    for (const auto& n : nodes) index.push_back (rig.net.node (n));
    std::vector<std::vector<double>> re (nodes.size(), std::vector<double> (hz.size(), 0.0)), im = re;
    const int before = (int) (wait * rate), count = (int) (window * rate);
    for (int i = 0; i < before + count; ++i)
    {
        double in = 0.0;
        for (auto& t : tones) { const double x = t.x * t.c + t.y * t.s, y = t.y * t.c - t.x * t.s; t.x = x; t.y = y; in += x; }
        rig.step (amplitude * in);
        if (i < before) continue;
        for (size_t n = 0; n < nodes.size(); ++n)
        {
            // Raised cosine: what drifts slowly stays out of the result.
            const double v = (rig.net.voltage (index[n]) - rig.dc[(size_t) index[n]]) * (1.0 - std::cos (2.0 * kPi * (i - before) / count));
            for (size_t f = 0; f < hz.size(); ++f) { re[n][f] += v * tones[f].x; im[n][f] += v * tones[f].y; }
        }
    }
    for (size_t n = 0; n < nodes.size(); ++n) for (size_t f = 0; f < hz.size(); ++f) re[n][f] = 20.0 * std::log10 (2.0 * std::hypot (re[n][f], im[n][f]) / count / amplitude + 1.0e-12);
    return re;
}

// The loudest a sine makes the loudspeaker, and how far the output grids go.
struct Swing
{
    double fundamental = 0, grid = -1.0e9;
    double watts (double load) const { return fundamental * fundamental / 2.0 / load; }
};
inline Swing swing (Rig& rig, double level, double hz, double rate = 192000.0)
{
    const int spk = rig.net.node ("spk"), wait = (int) (0.15 * rate), count = (int) (8.0 * rate / hz);
    double re = 0.0, im = 0.0;
    Swing s;
    for (int i = 0; i < wait + count; ++i)
    {
        const double p = 2.0 * kPi * hz * i / rate;
        rig.step (level * std::sin (p));
        if (i < wait) continue;
        const double v = rig.net.voltage (spk);
        re += v * std::sin (p); im += v * std::cos (p);
        for (const char* t : { "OUT.V1", "OUT.V2" }) s.grid = std::max (s.grid, rig.net.gridNow (t));
    }
    s.fundamental = 2.0 * std::hypot (re, im) / count;
    return s;
}

template <size_t N>
inline std::string settingText (const Setting (&s)[N], const mr::amp::BlockData& data)
{
    std::string t;
    for (const auto& x : s) if (x.param >= 0) t += std::string (t.empty() ? "" : ", ") + data.knobs[x.param].id + " " + std::to_string ((int) x.value);
    return t.empty() ? "default" : t;
}
} // namespace amptest
