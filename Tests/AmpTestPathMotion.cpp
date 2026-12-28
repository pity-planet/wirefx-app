// Amplifiers without a netlist, everything that takes time: compressors against their static
// curve and time constants, transformers that saturate, controls that move without a noise
// of their own, switches in silence.
#include "AmpTestPathData.h"

using namespace pathtest;

namespace
{
constexpr double kFs = 48000.0;

// Gain in dB at each moment: output against input, both turned to 0 Hz and averaged over a
// period of the tone.
std::vector<double> gainOverTime (const std::vector<double>& in, const std::vector<double>& out, double hz)
{
    const auto n = (size_t) std::lround (kFs / hz);
    std::vector<double> g (in.size(), 0.0);
    Complex a = 0.0, b = 0.0;
    for (size_t i = 0; i < in.size(); ++i)
    {
        const auto turn = [hz] (size_t k) { return std::polar (1.0, -2.0 * kPi * hz * (double) k / kFs); };
        a += in[i] * turn (i); b += out[i] * turn (i);
        if (i >= n) { a -= in[i - n] * turn (i - n); b -= out[i - n] * turn (i - n); }
        g[i] = db (std::abs (b)) - db (std::abs (a));
    }
    return g;
}

void dynamicsPoints()
{
    std::printf ("\nCompressors: ratio, attack and release as stated, 10 %%\n");
    for (const auto& c : dynamics)
    {
        const std::string name = std::string (c.block) + ": " + c.element;
        const Bench alone (find (c.block), c.element);
        std::vector<Set> set { { c.param, c.value } };
        if (c.gate >= 0) set.push_back ({ c.gate, 1.0f });
        // Static curve: two levels above the threshold.
        const auto settled = [&] (double level) { Rig rig (alone.data, kFs, set); const auto x = sine (kFs, 1000.0, std::pow (10.0, level / 20.0), 1.5); return db (std::abs (tone (rig.run (x), kFs, 1000.0, 0.2))); };
        const double a = settled (c.threshold + 6.0), b = settled (c.threshold + 16.0);
        between (name + ", ratio", 10.0 / (b - a), 0.9 * c.ratio, 1.1 * c.ratio);
        const double quiet = settled (c.threshold - 6.0) - (c.threshold - 6.0);
        between ("  below the threshold it is a fixed gain, difference in dB", settled (c.threshold - 20.0) - (c.threshold - 20.0) - quiet, -0.05, 0.05);
        // The straight line through both, followed back to where it meets the fixed gain.
        const double slope = (b - a) / 10.0;
        between ("  threshold, dB off", ((a - quiet) - (c.threshold + 6.0)) / (slope - 1.0) - 6.0, -0.5, 0.5);
        between ("  most it takes away, dB", settled (c.threshold - 6.0) + 66.0 - settled (c.threshold + 60.0), 0.98 * std::min (c.most, 60.0 * (1.0 - 1.0 / c.ratio)), 1.02 * std::min (c.most, 60.0 * (1.0 - 1.0 / c.ratio)));

        // A step of 20 dB up, half a second later down again: 63 % of the way.
        std::vector<double> x;
        const double low = std::pow (10.0, (c.threshold - 4.0) / 20.0), high = std::pow (10.0, (c.threshold + 16.0) / 20.0);
        const auto up = (size_t) (0.5 * kFs), down = (size_t) (1.5 * kFs), end = (size_t) (2.7 * kFs);
        for (size_t i = 0; i < end; ++i) x.push_back ((i >= up && i < down ? high : low) * std::sin (2.0 * kPi * 1000.0 * (double) i / kFs));
        Rig rig (alone.data, kFs, set);
        const auto g = gainOverTime (x, rig.run (x), 1000.0);
        const auto crossing = [&] (size_t from, double g0, double g1) { const double goal = g0 + (1.0 - std::exp (-1.0)) * (g1 - g0); size_t i = from + 48; while (i < g.size() && (g1 < g0 ? g[i] > goal : g[i] < goal)) ++i; return 1000.0 * ((double) (i - from) - 24.0) / kFs; };
        between ("  attack, ms", crossing (up, g[up - 1], g[down - 1]), 0.9 * c.attack, 1.1 * c.attack);
        between ("  release, ms", crossing (down, g[down - 1], g[end - 1]), 0.9 * c.release, 1.1 * c.release);

        // Its control at 0, or its switch off, leaves the signal alone.
        const Control& knob = alone.data.controls[c.param];
        if (c.gate >= 0 || knob.unit == Unit::none)
        {
            const std::vector<Set> off = c.gate >= 0 ? std::vector<Set> { { c.param, c.value }, { c.gate, 0.0f } } : std::vector<Set> { { c.param, 0.0f } };
            Rig still (alone.data, kFs, off);
            const auto y = still.run (x);
            double apart = 0.0;
            for (size_t i = 0; i < x.size(); ++i) apart = std::max (apart, std::abs (y[i] - x[i]) / high);
            between ("  off: difference from the input", apart, 0.0, 1.0e-6);
        }
    }
}

void transformerPoints()
{
    std::printf ("\nTransformers: 1 dB of compression where stated, and their corners\n");
    for (const auto& t : transformers)
    {
        const std::string name = std::string (t.block) + ": " + t.element;
        const Bench alone (find (t.block), t.element);
        const double peak = 0.774597 * std::sqrt (2.0) * std::pow (10.0, t.dbu / 20.0);
        const auto gain = [&] (double level, double hz, double fs) { Rig rig (alone.data, fs); return db (std::abs (tone (rig.run (sine (fs, hz, level, 1.0)), fs, hz, 0.5)) / level); };
        for (double fs : { 44100.0, 48000.0, 192000.0 })
        {
            char text[96]; std::snprintf (text, sizeof text, ", %+.0f dBu at %.0f Hz, %.1f kHz: dB", t.dbu, t.hz, fs / 1000.0);
            between (name + text, gain (peak, t.hz, fs) - gain (0.001 * peak, t.hz, fs), -1.05, -0.95);
        }
        between ("  the same level at 400 Hz, dB", gain (peak, 400.0, kFs) - gain (0.001 * peak, 400.0, kFs), -0.01, 0.01);
        const auto r = response (alone.data, 192000.0, {}, { t.low, 1000.0, 20000.0 }, 1.0e-4, 1.0);
        between ("  at its lower corner, dB", r[0] - r[1], -3.26, -2.76);
        between ("  at 20 kHz, dB", r[2] - r[1] + 10.0 * std::log10 (1.0 + std::pow (20000.0 / t.high, 2.0)), -0.25, 0.25);
    }
}

// Fourth-order high-pass, twice.
std::vector<double> above (const std::vector<double>& x, double fs, double hz)
{
    dsp::Biquad f[4];
    for (int i = 0; i < 4; ++i) f[i].highpass (fs, hz, i % 2 == 0 ? 0.5412 : 1.3066);
    std::vector<double> y (x.size());
    for (size_t i = 0; i < x.size(); ++i) { double v = x[i]; for (auto& b : f) v = b.process (v); y[i] = v; }
    return y;
}

// Every control from one end to the other and back under a quiet low tone. What the ear would
// catch as zipper or click lies far above the tone; the largest it reaches counts. The limit is
// against the louder of the two settings.
void movingControls()
{
    std::printf ("\nControls thrown from end to end under 110 Hz: largest sound above 2.5 kHz against the tone, dB\n");
    const PathTable table = pathTable();
    for (int b = 0; b < table.size; ++b)
    {
        const PathData& d = table.blocks[b];
        const Bench whole (d);
        double worst = -300.0; std::string where = "-";
        for (int i = 0; i < d.numControls; ++i)
        {
            const Control& c = d.controls[i];
            if (i == d.hum) continue;
            Rig rig (whole.data, kFs);
            const double level = 0.001;
            std::vector<double> y;
            const auto x = sine (kFs, 110.0, level, 1.2);
            const auto piece = (size_t) (0.3 * kFs);
            for (int part = 0; part < 4; ++part)
            {
                if (part > 0) rig.fx().setParameter (i, part == 2 ? c.min : c.max);
                const auto out = rig.run ({ x.begin() + (std::ptrdiff_t) (piece * (size_t) part), x.begin() + (std::ptrdiff_t) (piece * (size_t) (part + 1)) });
                y.insert (y.end(), out.begin(), out.end());
            }
            const auto noise = above (y, kFs, 2500.0);
            double tone1 = 0.0, most = 0.0;
            for (size_t k = (size_t) (0.25 * kFs); k < y.size(); ++k) { tone1 = std::max (tone1, std::abs (y[k])); most = std::max (most, std::abs (noise[k])); }
            const double r = db (most / tone1);
            if (r > worst) { worst = r; where = c.id; }
        }
        between (std::string (d.id) + ": worst control " + where, worst, -300.0, -50.0);
    }
}

// The path of a value from one end of its control to the other: no steps from one control
// interval to the next, no corner where it sets out, and it arrives.
void smoothness()
{
    std::printf ("\nThe gain while a control moves, against the larger end\n");
    const PathData& d = find ("amp.flat-bass");
    const Bench whole (d);
    for (const char* id : { "gain", "bass", "level" }) for (int down = 0; down < 2; ++down)
    {
        int i = 0; while (std::strcmp (d.controls[i].id, id) != 0) ++i;
        Rig rig (whole.data, kFs, { { i, down ? d.controls[i].max : d.controls[i].min } });
        rig.run (std::vector<double> ((size_t) kFs, 1.0e-3));
        rig.fx().setParameter (i, down ? d.controls[i].min : d.controls[i].max);
        const auto y = rig.run (std::vector<double> ((size_t) (0.4 * kFs), 1.0e-3));
        double most = 0.0, bend = 0.0;
        const double larger = std::max (std::abs (y.front()), std::abs (y.back()));
        for (size_t k = 1; k < y.size(); ++k) most = std::max (most, std::abs (y[k] - y[k - 1]) / larger);
        for (size_t k = 2; k < y.size(); ++k) bend = std::max (bend, std::abs (y[k] - 2.0 * y[k - 1] + y[k - 2]) / larger);
        between (std::string (id) + (down ? " down" : " up") + ": largest change per sample", most, 0.0, 0.005);
        between ("  bend of the ramp", bend, 0.0, 4.0e-4);
        between ("  still moving after 0.35 s", std::abs (y.back() - y[y.size() - 2400]) / larger, 0.0, 1.0e-3);
    }
}

void switchesInSilence()
{
    std::printf ("\nSwitches while nothing plays\n");
    const PathTable table = pathTable();
    double loudest = 0.0; std::string where = "-";
    for (int b = 0; b < table.size; ++b)
    {
        const PathData& d = table.blocks[b];
        Rig rig (d, kFs);
        const std::vector<double> quiet (2400, 0.0);
        rig.run (quiet);
        for (int i = 0; i < d.numControls; ++i)
        {
            const Control& c = d.controls[i];
            if (c.choices == nullptr && c.unit != Unit::onOff) continue;
            for (float v = c.min; v <= c.max; v += 1.0f) { rig.fx().setParameter (i, v); for (double y : rig.run (quiet)) if (std::abs (y) > loudest) { loudest = std::abs (y); where = std::string (d.id) + " " + c.id; } }
        }
    }
    between ("loudest thump, dBFS (" + where + ")", db (loudest / kFullScaleVolts), -700.0, -100.0);
}
} // namespace

int main (int argc, char** argv)
{
    FlushDenormals quiet;
    const std::string part = argc > 1 ? argv[1] : "";
    if (part.empty() || part == "dynamics") dynamicsPoints();
    if (part.empty() || part == "transformers") transformerPoints();
    if (part.empty() || part == "controls") { movingControls(); smoothness(); }
    if (part.empty() || part == "switches") switchesInSilence();
    return finish();
}
