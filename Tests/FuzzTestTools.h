#pragma once
// Shared by the FuzzTest programs: running a block, measuring what comes out, and a
// second circuit solver to compare with.
//
// The reference solver shares no code with the one being tested. It keeps every node
// as an unknown, finds the operating point by lowering a leakage to ground step by
// step, and calculates the small-signal response with complex numbers at one frequency
// at a time instead of stepping through time. The netlists in the tests are typed in
// from the specification a second time, so that a wrong value or a wrong connection
// in either place shows up.

#include "../Source/dsp/effects/fuzz/Pedal.h"
#include "../Source/dsp/effects/fuzz/register.h"
#include "FuzzTestNumbers.h"

#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>

namespace fuzztest
{
constexpr double kPi = 3.14159265358979323846;
using Complex = std::complex<double>;

// --- checks -----------------------------------------------------------------------
inline int failed = 0, total = 0;

inline bool between (const std::string& name, double got, double lo, double hi)
{
    const bool ok = std::isfinite (got) && got >= lo && got <= hi;
    ++total; if (! ok) ++failed;
    std::printf ("%s  %-74s %-11.5g range %.5g .. %.5g\n", ok ? "ok  " : "FAIL", name.c_str(), got, lo, hi);
    return ok;
}
inline bool near (const std::string& name, double got, double want, double tolerance) { return between (name, got, want - tolerance, want + tolerance); }
inline bool yes (const std::string& name, bool ok) { return between (name, ok ? 1 : 0, 1, 1); }
inline int  finish() { std::printf ("\n%d checks, %d failed\n", total, failed); return failed ? 1 : 0; }
inline void title (const std::string& t) { std::printf ("\n%s\n", t.c_str()); }

inline double db (double gain) { return 20.0 * std::log10 (std::max (std::abs (gain), 1.0e-10)); }
inline double fromDb (double d) { return std::pow (10.0, d / 20.0); }
// Keeps the largest difference seen; one that is not a number counts as very large.
inline void take (double& most, double difference) { most = std::max (most, std::isfinite (difference) ? std::abs (difference) : 1.0e3); }
inline double audio (double t)  { return t < 0.5 ? 0.3 * t : 0.15 + 1.7 * (t - 0.5); } // pot track, by hand

// --- the block ----------------------------------------------------------------------
struct Tone { double level = 0.0, dc = 0.0, low = 0.0, high = 0.0; std::array<double, 10> h {}; };

class Unit
{
public:
    explicit Unit (const std::string& id, double fs = 48000.0) : fs_ (fs)
    {
        mr::registerFuzz (registry_);
        def_ = registry_.find (id);
        if (def_ == nullptr) { std::printf ("FAIL  no block %s\n", id.c_str()); std::exit (1); }
        fx_ = def_->create();
        fx_->prepare (fs, 512);
        fx_->reset();
    }
    int index (const std::string& id) const
    {
        for (size_t i = 0; i < def_->info.params.size(); ++i) if (def_->info.params[i].id == id) return (int) i;
        std::printf ("FAIL  %s has no parameter %s\n", def_->info.id.c_str(), id.c_str());
        std::exit (1);
    }
    bool has (const std::string& id) const { for (const auto& p : def_->info.params) if (p.id == id) return true; return false; }
    // Sets controls and starts from rest.
    Unit& set (std::initializer_list<std::pair<const char*, double>> values)
    {
        for (const auto& [id, v] : values) fx_->setParameter (index (id), (float) v);
        fx_->reset();
        return *this;
    }
    Unit& turn (const char* id, double v) { fx_->setParameter (index (id), (float) v); return *this; } // while playing
    Unit& defaults()
    {
        for (size_t i = 0; i < def_->info.params.size(); ++i) fx_->setParameter ((int) i, def_->info.params[i].def);
        fx_->reset();
        return *this;
    }
    mr::Effect& fx()                   { return *fx_; }
    const mr::EffectInfo& info() const { return def_->info; }
    double fs() const                  { return fs_; }
    mr::fuzz::Inspect& inside()        { return dynamic_cast<mr::fuzz::Inspect&> (*fx_); }
    long long failures()               { auto* i = dynamic_cast<mr::fuzz::Inspect*> (fx_.get()); return i == nullptr ? 0 : i->failures(); }

    void run (std::vector<float>& l, std::vector<float>& r, int block = 64)
    {
        for (size_t i = 0; i < l.size(); i += (size_t) block)
        {
            mr::Block b;
            b.left = l.data() + i; b.right = r.data() + i;
            b.numSamples = (int) std::min ((size_t) block, l.size() - i);
            fx_->process (b);
        }
    }
    std::vector<float> play (const std::vector<float>& in) { auto l = in, r = in; run (l, r); return l; }

    // Response to a sine in volts at the plug, measured in volts at the output.
    Tone tone (double hz, double volts, double settle = 0.5, double measure = 0.5, double inputDc = 0.0)
    {
        const int from = (int) (settle * fs_), n = std::max (1, (int) (std::round (measure * hz) / hz * fs_ + 0.5));
        std::vector<float> in ((size_t) (from + n));
        for (size_t i = 0; i < in.size(); ++i) in[i] = (float) ((inputDc + volts * std::sin (2.0 * kPi * hz * (double) i / fs_)) / mr::kFullScaleVolts);
        const auto out = play (in);
        std::vector<double> y ((size_t) n);
        for (int i = 0; i < n; ++i) y[(size_t) i] = out[(size_t) (from + i)] * mr::kFullScaleVolts;
        return analyse (y, hz / fs_, from);
    }
    // Small-signal gain in dB.
    double gain (double hz, double volts = 1.0e-5, double settle = 0.4)
    {
        return db (tone (hz, volts, settle, std::max (0.1, 8.0 / hz)).h[1] / volts);
    }

    static Tone analyse (const std::vector<double>& y, double cyclesPerSample, int offset = 0)
    {
        Tone t;
        const double n = (double) y.size();
        t.low = 1.0e9; t.high = -1.0e9;
        for (double v : y) { t.dc += v / n; t.low = std::min (t.low, v); t.high = std::max (t.high, v); }
        for (double v : y) t.level += (v - t.dc) * (v - t.dc) / n;
        t.level = std::sqrt (t.level);
        for (int k = 1; k < 10; ++k)
        {
            if (k * cyclesPerSample >= 0.5) break;
            Complex s;
            for (size_t i = 0; i < y.size(); ++i) s += (y[i] - t.dc) * std::polar (1.0, -2.0 * kPi * std::fmod (k * cyclesPerSample * (double) (offset + (int) i), 1.0));
            t.h[(size_t) k] = 2.0 * std::abs (s) / n;
        }
        return t;
    }

private:
    mr::Registry registry_;
    const mr::EffectDef* def_ = nullptr;
    std::unique_ptr<mr::Effect> fx_;
    double fs_;
};

// Drives one of a block's circuits directly with a sine and watches a node.
inline Tone watch (mr::fuzz::Net& net, const std::string& node, double hz, double volts, int settle = 60, int periods = 4)
{
    const int n = (int) std::lround (net.rate() / hz);
    net.reset();
    std::vector<double> y;
    y.reserve ((size_t) (n * periods));
    for (int i = 0; i < n * (settle + periods); ++i)
    {
        net.process (volts * std::sin (2.0 * kPi * i / n));
        if (i >= n * settle) y.push_back (net.voltage (node));
    }
    return Unit::analyse (y, 1.0 / n);
}

// --- the reference ---------------------------------------------------------------------
struct Transistor { double is, bf, br; bool pnp = false; };
struct Junction   { double is = 2.52e-9, n = 1.752; };

class Reference
{
public:
    void R (const std::string& a, const std::string& b, double ohms)   { parts_.push_back ({ 'R', { at (a), at (b) }, { ohms } }); }
    void C (const std::string& a, const std::string& b, double farads) { parts_.push_back ({ 'C', { at (a), at (b) }, { farads } }); }
    void L (const std::string& a, const std::string& b, double henry)  { parts_.push_back ({ 'L', { at (a), at (b) }, { henry }, extra_++ }); }
    void supply (const std::string& a, double volts)                   { parts_.push_back ({ 'V', { at (a), -1 }, { volts, 0.0 }, extra_++ }); }
    void input (const std::string& a, double dc = 0.0)                 { parts_.push_back ({ 'V', { at (a), -1 }, { dc, 1.0 }, extra_++ }); }
    void pot (const std::string& low, const std::string& wiper, const std::string& high, double ohms, double part) { R (low, wiper, ohms * part + 1.0); R (wiper, high, ohms * (1.0 - part) + 1.0); }
    void Q (const std::string& c, const std::string& b, const std::string& e, const Transistor& t) { parts_.push_back ({ 'Q', { at (c), at (b), at (e) }, { t.is, t.bf, t.br, t.pnp ? -1.0 : 1.0 } }); }
    void D (const std::string& a, const std::string& b, const Junction& j = {}) { parts_.push_back ({ 'D', { at (a), at (b) }, { j.is, j.n * kVt } }); }
    void J (const std::string& d, const std::string& g, const std::string& s, double idss, double vp, double lambda) { parts_.push_back ({ 'J', { at (d), at (g), at (s) }, { idss / (vp * vp), vp, lambda } }); }
    // Linear op-amp with a gain and, if wanted, a gain-bandwidth product in Hz.
    void O (const std::string& p, const std::string& m, const std::string& o, double gain, double bandwidth = 0.0) { parts_.push_back ({ 'O', { at (p), at (m), at (o) }, { gain, bandwidth }, extra_++ }); }
    // v (s, 0) = ratio * v (p, 0)
    void T (const std::string& p, const std::string& s, double ratio) { parts_.push_back ({ 'T', { at (p), at (s) }, { ratio }, extra_++ }); }

    // Operating point. False when Newton does not get there.
    bool solve()
    {
        const size_t n = nodes_.size() + (size_t) extra_;
        x_.assign (n, 0.0);
        bool ok = false;
        for (double leak : { 1.0e-2, 1.0e-3, 1.0e-4, 1.0e-5, 1.0e-6, 1.0e-7, 1.0e-8, 1.0e-9, 1.0e-10, 1.0e-12 }) ok = iterate (leak);
        solved_ = ok;
        return ok;
    }
    double dc (const std::string& node) const { const auto it = nodes_.find (node); return it == nodes_.end() ? 0.0 : x_[(size_t) it->second]; }

    // Complex gain from the input to a node, in the linear circuit at the operating point.
    Complex response (double hz, const std::string& node) const { return response (hz)[(size_t) nodes_.at (node)]; }
    double  gain (double hz, const std::string& node) const { return solved_ ? db (std::abs (response (hz, node))) : std::nan (""); }

    std::vector<Complex> response (double hz) const
    {
        const size_t n = x_.size(), first = nodes_.size();
        const Complex jw (0.0, 2.0 * kPi * hz);
        std::vector<Complex> m (n * (n + 1));
        const auto a = [&] (int r, int c, Complex v) { if (r >= 0 && c >= 0) m[(size_t) r * (n + 1) + (size_t) c] += v; };
        const auto branch = [&] (int p, int q, Complex y) { a (p, p, y); a (q, q, y); a (p, q, -y); a (q, p, -y); };
        for (size_t i = 0; i < first; ++i) a ((int) i, (int) i, 1.0e-12);
        for (const auto& e : parts_)
        {
            const int k = (int) first + e.extra;
            const auto& t = e.t; const auto& v = e.v;
            switch (e.kind)
            {
                case 'R': branch (t[0], t[1], 1.0 / v[0]); break;
                case 'C': branch (t[0], t[1], jw * v[0]); break;
                case 'L': a (t[0], k, 1.0); a (t[1], k, -1.0); a (k, t[0], 1.0); a (k, t[1], -1.0); a (k, k, -jw * v[0]); break;
                case 'V': a (t[0], k, 1.0); a (k, t[0], 1.0); m[(size_t) k * (n + 1) + n] = v[1]; break;
                case 'O':
                {
                    // out / difference = gain / (1 + j f gain / bandwidth)
                    const Complex inverse = 1.0 / v[0] + (v[1] > 0.0 ? Complex (0.0, hz / v[1]) : Complex());
                    a (t[2], k, 1.0); a (k, t[0], 1.0); a (k, t[1], -1.0); a (k, t[2], -inverse);
                    break;
                }
                case 'T': a (t[1], k, 1.0); a (t[0], k, -v[0]); a (k, t[1], 1.0); a (k, t[0], -v[0]); break;
                case 'D': { const double g = v[0] / v[1] * std::exp ((volt (t[0]) - volt (t[1])) / v[1]); branch (t[0], t[1], g); break; }
                case 'Q':
                {
                    const double be = v[3] * (volt (t[1]) - volt (t[2])), bc = v[3] * (volt (t[1]) - volt (t[0]));
                    const double gf = v[0] / kVt * std::exp (be / kVt), gr = v[0] / kVt * std::exp (bc / kVt);
                    branch (t[1], t[2], gf / v[1]); branch (t[1], t[0], gr / v[2]);
                    a (t[0], t[1], gf - gr); a (t[0], t[2], -gf); a (t[0], t[0], gr);
                    a (t[2], t[1], gr - gf); a (t[2], t[2], gf);  a (t[2], t[0], -gr);
                    break;
                }
                case 'J':
                {
                    double id, gm, gds; channel (e, volt (t[1]) - volt (t[2]), volt (t[0]) - volt (t[2]), id, gm, gds);
                    a (t[0], t[1], gm); a (t[0], t[2], -gm); a (t[2], t[1], -gm); a (t[2], t[2], gm);
                    branch (t[0], t[2], gds);
                    break;
                }
            }
        }
        return eliminate (m, n);
    }

private:
    static constexpr double kVt = 0.02585;
    struct Part { char kind; std::array<int, 3> t { -1, -1, -1 }; std::vector<double> v; int extra = 0; Part (char k, std::vector<int> n, std::vector<double> values, int e = 0) : kind (k), v (std::move (values)), extra (e) { for (size_t i = 0; i < n.size(); ++i) t[i] = n[i]; } };

    int at (const std::string& name) { return name == "0" ? -1 : nodes_.try_emplace (name, (int) nodes_.size()).first->second; }
    double volt (int n) const { return n < 0 ? 0.0 : x_[(size_t) n]; }

    // Square-law channel with drain-source voltage of either sign, no gate current.
    static void channel (const Part& e, double vgs, double vds, double& id, double& gm, double& gds)
    {
        if (vds < 0.0) { double g, d; channel (e, vgs - vds, -vds, id, g, d); id = -id; gm = -g; gds = g + d; return; }
        const double over = vgs - e.v[1], m = 1.0 + e.v[2] * vds;
        id = gm = gds = 0.0;
        if (over <= 0.0) return;
        const double q = vds < over ? (2.0 * over - vds) * vds : over * over;
        id = e.v[0] * q * m;
        gm = 2.0 * e.v[0] * std::min (vds, over) * m;
        gds = e.v[0] * ((vds < over ? 2.0 * (over - vds) : 0.0) * m + q * e.v[2]);
    }

    template <typename T>
    static std::vector<T> eliminate (std::vector<T>& m, size_t n)
    {
        const size_t w = n + 1;
        for (size_t c = 0; c < n; ++c)
        {
            size_t best = c;
            for (size_t r = c + 1; r < n; ++r) if (std::abs (m[r * w + c]) > std::abs (m[best * w + c])) best = r;
            if (best != c) for (size_t q = c; q < w; ++q) std::swap (m[best * w + q], m[c * w + q]);
            for (size_t r = c + 1; r < n; ++r)
            {
                const T f = m[r * w + c] / m[c * w + c];
                if (f != T()) for (size_t q = c; q < w; ++q) m[r * w + q] -= f * m[c * w + q];
            }
        }
        std::vector<T> x (n);
        for (size_t r = n; r-- > 0;)
        {
            T s = m[r * w + n];
            for (size_t q = r + 1; q < n; ++q) s -= m[r * w + q] * x[q];
            x[r] = s / m[r * w + r];
        }
        return x;
    }

    bool iterate (double leak)
    {
        const size_t n = x_.size(), first = nodes_.size();
        for (int round = 0; round < 9000; ++round)
        {
            std::vector<double> m (n * (n + 1), 0.0);
            const auto a = [&] (int r, int c, double v) { if (r >= 0 && c >= 0) m[(size_t) r * (n + 1) + (size_t) c] += v; };
            const auto rhs = [&] (int r, double v) { if (r >= 0) m[(size_t) r * (n + 1) + n] += v; };
            const auto branch = [&] (int p, int q, double y) { a (p, p, y); a (q, q, y); a (p, q, -y); a (q, p, -y); };
            // Current i0 + g (v - v0) from p to q.
            const auto source = [&] (int p, int q, double i) { rhs (p, -i); rhs (q, i); };
            const auto diode = [&] (int p, int q, double is, double vt, double v) { const double e = std::exp (std::min (v / vt, std::log (1.0 / is))), g = is * e / vt; branch (p, q, g); source (p, q, is * (e - 1.0) - g * v); };
            for (size_t i = 0; i < first; ++i) a ((int) i, (int) i, leak);
            for (const auto& e : parts_)
            {
                const int k = (int) first + e.extra;
                const auto& t = e.t; const auto& v = e.v;
                switch (e.kind)
                {
                    case 'R': branch (t[0], t[1], 1.0 / v[0]); break;
                    case 'C': break;
                    case 'L': a (t[0], k, 1.0); a (t[1], k, -1.0); a (k, t[0], 1.0); a (k, t[1], -1.0); a (k, k, -1.0e-6); break;
                    case 'V': a (t[0], k, 1.0); a (k, t[0], 1.0); rhs (k, v[0]); break;
                    case 'O': a (t[2], k, 1.0); a (k, t[0], 1.0); a (k, t[1], -1.0); a (k, t[2], -1.0 / v[0]); break;
                    case 'T': a (t[1], k, 1.0); a (t[0], k, -v[0]); a (k, t[1], 1.0); a (k, t[0], -v[0]); break;
                    case 'D': diode (t[0], t[1], v[0], v[1], volt (t[0]) - volt (t[1])); break;
                    case 'Q':
                    {
                        const double p = v[3], be = p * (volt (t[1]) - volt (t[2])), bc = p * (volt (t[1]) - volt (t[0]));
                        const double top = std::log (1.0 / v[0]); // one ampere
                        const double ef = std::exp (std::min (be / kVt, top)), er = std::exp (std::min (bc / kVt, top));
                        const double gf = v[0] * ef / kVt, gr = v[0] * er / kVt;
                        // Base-emitter and base-collector diodes, then the transport current.
                        branch (t[1], t[2], gf / v[1]); source (t[1], t[2], p * (v[0] / v[1] * (ef - 1.0) - gf / v[1] * be));
                        branch (t[1], t[0], gr / v[2]); source (t[1], t[0], p * (v[0] / v[2] * (er - 1.0) - gr / v[2] * bc));
                        a (t[0], t[1], gf - gr); a (t[0], t[2], -gf); a (t[0], t[0], gr);
                        a (t[2], t[1], gr - gf); a (t[2], t[2], gf);  a (t[2], t[0], -gr);
                        source (t[0], t[2], p * (v[0] * (ef - er) - gf * be + gr * bc));
                        break;
                    }
                    case 'J':
                    {
                        const double vgs = volt (t[1]) - volt (t[2]), vds = volt (t[0]) - volt (t[2]);
                        double id, gm, gds; channel (e, vgs, vds, id, gm, gds); gds += 1.0e-9;
                        a (t[0], t[1], gm); a (t[0], t[2], -gm); a (t[2], t[1], -gm); a (t[2], t[2], gm);
                        branch (t[0], t[2], gds); source (t[0], t[2], id - gm * vgs - gds * vds);
                        break;
                    }
                }
            }
            const auto next = eliminate (m, n);
            // Plain Newton with a step limited to 20 mV per round where junctions are
            // involved: slow and safe.
            double largest = 0.0;
            for (size_t i = 0; i < first; ++i) largest = std::max (largest, std::abs (next[i] - x_[i]));
            // Should it run in circles, the steps get shorter and shorter.
            const double calm = round < 4500 ? 1.0 : 1500.0 / (round + 1);
            const double part = calm * (largest > 0.02 ? std::max (0.02 / largest, 0.02) : 1.0);
            for (size_t i = 0; i < n; ++i) x_[i] += part * (next[i] - x_[i]);
            if (! std::isfinite (largest)) return false;
            if (largest < 1.0e-10) return true;
        }
        return false;
    }

    std::map<std::string, int> nodes_;
    std::vector<Part> parts_;
    std::vector<double> x_;
    int extra_ = 0;
    bool solved_ = false;
};

// The guitar in front: kind 0 single coil, 1 wide coil, 2 buffer. Returns the factor the volume control puts on the
// signal. The capacitances lie behind a resistor of the size the source has at its resonance, the root of L over C: 60 and
// 80 kohm. Three sustain fuzzes keep them bare, as they were when their sound was approved (`undamped`).
inline double addGuitar (Reference& r, int kind, double share, bool undamped = false)
{
    r.input ("in");
    if (kind == 2) { r.R ("in", "jack", 1.0e3); return share; }
    const double h = kind == 0 ? 2.2 : 4.1, ohms = kind == 0 ? 6.5e3 : 12.0e3, farads = kind == 0 ? 110.0e-12 : 130.0e-12, track = kind == 0 ? 250.0e3 : 500.0e3;
    r.R ("in", "jack", std::max (share * track, 1.0));
    r.R ("in", "pt", std::max ((1.0 - share) * track, 1.0));
    const char* leg = undamped ? "jack" : "leg";
    r.L ("pt", "pr", h); r.R ("pr", "jack", ohms); r.C ("pt", leg, farads);
    r.C ("in", leg, 500.0e-12);
    if (! undamped) r.R ("leg", "jack", kind == 0 ? 60.0e3 : 80.0e3);
    return share;
}

// Largest difference in dB between a block and a reference over some frequencies.
inline double worst (Unit& u, const Reference& r, double factor, const std::string& node, std::initializer_list<double> hz, double settle = 0.4)
{
    double most = 0.0;
    for (double f : hz)
    {
        const double got = u.gain (f, 1.0e-5, settle), want = r.gain (f, node) + db (factor);
        if (! (std::abs (got - want) <= 0.25)) std::printf ("      %6.0f Hz: block %.3f dB, reference %.3f dB\n", f, got, want);
        take (most, got - want);
    }
    return most;
}

// Puts a block into the state a row of the specification describes: controls at their
// defaults, level at 10, no trim, a buffer in front, then the listed ones.
// The specification calculates with positions of the wiper. The Attack of the Jordan Boss Tone has had a logarithmic track
// since one of its two drawings and the player's hand asked for it, so its dial stands elsewhere for the same wiper.
inline double dialOf (const Unit& u, const Setting& k)
{
    if (u.info().id != "fuzz.reed" || std::string (k.id) != "attack") return k.value;
    const double share = 0.1 * k.value; return 10.0 * (share < 0.15 ? share / 0.3 : 0.5 + (share - 0.15) / 1.7);
}
inline void arrange (Unit& u, const std::vector<Setting>& knobs)
{
    u.defaults();
    if (u.has ("level")) u.turn ("level", 10.0);
    if (u.has ("trim")) u.turn ("trim", 0.0);
    if (u.has ("pickup")) u.turn ("pickup", 2.0);
    for (const auto& k : knobs) if (u.has (k.id) || std::string (k.id) != "pickup") u.turn (k.id, dialOf (u, k));
    u.fx().reset();
}
inline std::string describe (const std::vector<Setting>& knobs)
{
    std::string s;
    for (const auto& k : knobs) { char t[48]; std::snprintf (t, sizeof t, " %s %g", k.id, k.value); s += t; }
    return s;
}

// All small-signal rows of the specification for this block, plug to output.
inline void checkGains (Unit& u, double tolerance = 0.25)
{
    for (const auto& row : kGains)
    {
        if (u.info().id != row.block || std::string (row.node) != "out") continue;
        arrange (u, row.knobs);
        double most = 0.0;
        for (size_t i = 0; i < row.hz.size(); ++i)
        {
            const double got = u.gain (row.hz[i]);
            if (! (std::abs (got - row.db[i]) <= tolerance)) std::printf ("      %6.0f Hz: block %.3f dB, specification %.3f dB\n", row.hz[i], got, row.db[i]);
            take (most, got - row.db[i]);
        }
        between ("gain at 5 frequencies against the specification," + describe (row.knobs) + ", dB", most, 0, tolerance);
    }
}

// All waveforms of the specification inside one of the circuits: extremes and the first
// five harmonics, both against the size of the wave.
inline void checkWaves (Unit& u, int net, double tolerance = 0.02, int settle = 60)
{
    for (const auto& row : kWaves)
    {
        if (u.info().id != row.block) continue;
        arrange (u, row.knobs);
        const Tone t = watch (u.inside().net (net), row.node, row.hz, row.volts, settle);
        double most = std::max (std::abs (t.low - row.low), std::abs (t.high - row.high)) / (row.high - row.low), wrong = 0.0;
        for (size_t k = 0; k < row.harmonics.size(); ++k) wrong = std::max (wrong, std::abs (t.h[k + 1] - row.harmonics[k]) / *std::max_element (row.harmonics.begin(), row.harmonics.end()));
        char name[128];
        std::snprintf (name, sizeof name, "%s at %g Hz, %g V in,%s", row.node, row.hz, row.volts, describe (row.knobs).c_str());
        between (std::string (name) + ": extremes", most, 0, tolerance);
        between (std::string (name) + ": harmonics 1-5", wrong, 0, tolerance);
    }
}
} // namespace fuzztest
