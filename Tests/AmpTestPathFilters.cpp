// Amplifiers without a netlist, small signals: every filter point of the specification, each
// filter alone, at every sample rate; and whole paths against the same path on paper.
#include "AmpTestPathData.h"

#include "../Source/dsp/core/Dsp.h"

using namespace pathtest;

namespace
{
constexpr double kRates[] { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };

void points()
{
    std::printf ("\nEvery filter, pot, network and switch of the specification alone, worst of six sample rates, dB off\n");
    double above = 0.0;
    for (const auto& p : filters)
    {
        const Bench alone (find (p.block), p.element);
        const auto set = list (p.set, 3);
        std::vector<double> hz;
        for (double f : p.hz) if (f > 0.0) hz.push_back (f);
        double worst = 0.0;
        for (double fs : kRates)
        {
            // The passive network stands between two tubes, where the rate is 352.8 kHz at least.
            if (alone.parts.front().kind == Kind::ladder && fs < 150000.0) continue;
            const auto got = response (alone.data, fs, set, hz);
            for (size_t i = 0; i < hz.size(); ++i)
            {
                const double off = std::abs (got[i] - p.db[i]);
                if (hz[i] <= 10000.0) worst = std::max (worst, off); else if (hz[i] < 0.4 * fs) above = std::max (above, off);
                if (hz[i] <= 10000.0 && off > 0.25) std::printf ("      %.0f Hz at %.1f kHz: %.2f dB, expected %.2f\n", hz[i], fs / 1000.0, got[i], p.db[i]);
            }
        }
        char what[96]; std::snprintf (what, sizeof what, ", %.0f Hz %+.1f dB", hz[hz.size() / 2], p.db[hz.size() / 2]);
        between (std::string (p.block) + ": " + p.element + what, worst, 0.0, 0.25);
    }
    std::printf ("      points above 10 kHz, worst: %.2f dB\n", above);
}

// Order and place of everything, and what the specification has no points for: corners,
// pots, networks, splits. Sixteen settings of each block.
void wholePaths()
{
    std::printf ("\nWhole paths against the same path on paper, 30 Hz to 10 kHz, dB off\n");
    const PathTable table = pathTable();
    for (int b = 0; b < table.size; ++b)
    {
        const PathData& d = table.blocks[b];
        dsp::Noise random (0x51A7u + (uint32_t) b);
        double worst = 0.0; std::string where;
        for (int round = 0; round < 16; ++round)
        {
            std::vector<Set> set;
            for (int i = 0; i < d.numControls; ++i)
            {
                const Control& c = d.controls[i];
                if (i == d.hum) continue;
                double x = round == 0 ? c.def : c.min + (c.max - c.min) * (0.5 + 0.5 * random.next());
                if (c.choices != nullptr || c.unit == Unit::onOff) x = std::round (x);
                bool compressor = false;
                for (int k = 0; k < d.numParts; ++k) compressor = compressor || (d.parts[k].kind == Kind::compressor && (d.parts[k].amount.param == i || d.parts[k].only.param == i));
                if (compressor) x = c.unit == Unit::decibel ? c.max : c.min;
                // The notch at the lowest middle has a test of its own; a pot at its end is silence.
                for (int k = 0; k < d.numParts; ++k) if (d.parts[k].v[1] > 0.0 && d.parts[k].kind == Kind::peak && d.parts[k].amount.param == i) x = std::max (x, d.parts[k].amount.lo + 1.0);
                if (c.unit == Unit::none && c.choices == nullptr && ! compressor) x = std::max (x, 0.5);
                set.push_back ({ i, (float) x });
            }
            const double fs = kRates[round % 6];
            const std::vector<double> hz { 30.0, 80.0, 200.0, 500.0, 1200.0, 3000.0, 6000.0, 10000.0 };
            const Paper paper (d, set);
            // So quiet that no curve bends, whatever the gain is.
            double most = -200.0;
            for (double f : hz) most = std::max (most, paper.decibels (f) - d.trimDb - (d.level >= 0 ? set[(size_t) (d.level < d.hum || d.hum < 0 ? d.level : d.level - 1)].value : 0.0));
            const auto got = response (d, fs, set, hz, std::min (1.0e-4, 1.0e-4 * std::pow (10.0, -most / 20.0)));
            for (size_t i = 0; i < hz.size(); ++i)
            {
                const double want = paper.decibels (hz[i]), off = std::abs (got[i] - want);
                if (off > 0.25) std::printf ("      round %d, %.0f Hz at %.1f kHz: %.2f dB, on paper %.2f\n", round, hz[i], fs / 1000.0, got[i], want);
                if (! (off <= worst)) { worst = off; char t[64]; std::snprintf (t, sizeof t, "%.0f Hz at %.1f kHz", hz[i], fs / 1000.0); where = t; }
            }
        }
        between (std::string (d.id) + ": worst at " + where, worst, 0.0, 0.25);
    }
}

// Characteristics the specification states in words.
void words()
{
    std::printf ("\nStated in words\n");
    {
        const PathData& d = find ("amp.flat-bass");
        std::vector<double> hz;
        for (double f = 20.0; f <= 20000.0; f *= 1.2) hz.push_back (f);
        hz.push_back (20000.0);
        double worst = 0.0;
        for (double fs : kRates)
        {
            const auto got = response (d, fs, {}, hz);
            const auto [lo, hi] = std::minmax_element (got.begin(), got.end());
            worst = std::max (worst, *hi - *lo);
        }
        between ("amp.flat-bass: flat from 20 Hz to 20 kHz with the bands at zero, dB", worst, 0.0, 0.1);
    }
    for (double centre : { 50.0, 400.0, 3000.0 })
    {
        // Lowest middle of amp.definition-650: a notch with Q 10 and at least 15 dB.
        const Bench alone (find ("amp.definition-650"), "Middle");
        const std::vector<Set> set { { 3, -12.0f }, { 4, (float) centre } };
        const auto at = [&] (double f) { return response (alone.data, 48000.0, set, { f }, 1.0e-4, 2.0)[0]; };
        char name[96]; std::snprintf (name, sizeof name, "amp.definition-650: middle at its lowest, %.0f Hz, depth in dB", centre);
        between (name, -at (centre), 15.0, 25.0);
        double edge[2];
        for (int side = 0; side < 2; ++side)
        {
            double a = centre, b = side == 0 ? 0.5 * centre : 2.0 * centre;        // 3 dB down somewhere between
            for (int i = 0; i < 30; ++i) { const double m = std::sqrt (a * b); if (at (m) < -3.0103) a = m; else b = m; }
            edge[side] = a;
        }
        between ("  its Q", centre / (edge[1] - edge[0]), 9.0, 11.0);
    }
    {
        const Bench cut (find ("amp.little-four-band"), "Vintage filter");
        const auto corner = [&] (float knob) { double a = 100.0, b = 20000.0; const auto low = response (cut.data, 96000.0, { { 6, knob } }, { 20.0 })[0];
                                               for (int i = 0; i < 24; ++i) { const double m = std::sqrt (a * b); if (response (cut.data, 96000.0, { { 6, knob } }, { m })[0] > low - 3.0) a = m; else b = m; } return a; };
        between ("amp.little-four-band: corner of the vintage filter turned up, Hz", corner (10.0f), 240.0, 260.0);
        between ("  turned down, Hz", corner (0.0f), 19000.0, 21000.0);
    }
    {
        // Adaptive shaping: the corner of the treble cut runs down with the gain control.
        const PathData& d = find ("amp.gain-hammer");
        const Bench alone (d, "Adaptive gain shaping");
        for (const auto& [knob, hz] : { std::pair { 0.0f, 6000.0 }, std::pair { 5.0f, 3873.0 }, std::pair { 10.0f, 2500.0 } })
        {
            // The lift at 800 Hz is taken out by its own numbers.
            const std::vector<Set> set { { 0, knob }, { 6, 1.0f } };
            const auto got = response (alone.data, 96000.0, set, { 20.0, hz });
            const double a = std::pow (10.0, 0.6 * knob / 40.0), w = hz / 800.0;
            const Complex s (0.0, w), lift = (s * s + s * a / 0.7 + 1.0) / (s * s + s / (a * 0.7) + 1.0);
            char name[96]; std::snprintf (name, sizeof name, "amp.gain-hammer: treble cut at gain %.0f, dB at %.0f Hz", knob, hz);
            between (name, got[1] - got[0] - db (std::abs (lift)), -3.26, -2.76);
        }
    }
    {
        // Bands of amp.clear-bass-drive add up to a flat response when all have the same gain.
        const PathData& d = find ("amp.clear-bass-drive");
        std::vector<Part> parts { split ("", 120.0, 900.0, 1), pour (1), pour (2) };
        PathData only = d; only.parts = parts.data(); only.numParts = 3; only.trimDb = 0.0;
        std::vector<double> hz;
        for (double f = 20.0; f <= 10000.0; f *= 1.15) hz.push_back (f);
        double worst = 0.0;
        for (double v : response (only, 48000.0, {}, hz)) worst = std::max (worst, std::abs (v));
        between ("amp.clear-bass-drive: sum of the three bands against flat, dB", worst, 0.0, 0.05);
    }
    {
        // Lows of amp.definition-650 leave ahead of the drive at 350 Hz: two halves, each 6 dB down there.
        const PathData& d = find ("amp.definition-650");
        const Part* cut = nullptr;
        for (int i = 0; i < d.numParts; ++i) if (d.parts[i].kind == Kind::split) cut = &d.parts[i];
        yes ("amp.definition-650: has a split", cut != nullptr);
        if (cut != nullptr) for (int half = 0; half < 2; ++half)
        {
            const std::vector<Part> parts { *cut, blend ("", 1, at (half)) };          // the lane or what stays
            PathData only = d; only.parts = parts.data(); only.numParts = 2; only.trimDb = 0.0;
            const auto got = response (only, 48000.0, {}, { 175.0, 350.0, 700.0 });
            const double far = -10.0 * std::log10 (1.0 + 16.0) * 2.0, near = -10.0 * std::log10 (1.0 + 1.0 / 16.0) * 2.0;
            const double want[3] { half ? far : near, -6.0206, half ? near : far };
            for (int i = 0; i < 3; ++i) between (std::string (half ? "  driven half at " : "  clean half at ") + std::to_string (175 << i) + " Hz, dB", got[(size_t) i], want[i] - 0.25, want[i] + 0.25);
        }
    }
    {
        // The two lower bands of amp.clear-bass-drive, 120 and 900 Hz.
        const PathData& d = find ("amp.clear-bass-drive");
        const auto low = [] (double f, double c) { return -20.0 * std::log10 (1.0 + std::pow (f / c, 4.0)); };
        for (int band = 1; band <= 2; ++band)
        {
            const std::vector<Part> parts { d.parts[0], blend ("", band, at (0.0)) };
            PathData only = d; only.parts = parts.data(); only.numParts = 2; only.trimDb = 0.0;
            const std::vector<double> hz { 60.0, 120.0, 240.0, 900.0, 1800.0 };
            const auto got = response (only, 48000.0, {}, hz, 1.0e-3);
            double off = 0.0;
            for (size_t i = 0; i < hz.size(); ++i) off = std::max (off, std::abs (got[i] - (band == 1 ? low (hz[i], 120.0) : low (120.0, hz[i]) + low (hz[i], 900.0))));
            between (band == 1 ? "amp.clear-bass-drive: low band, 60 Hz to 1.8 kHz, dB off" : "  middle band, dB off", off, 0.0, 0.25);
        }
    }
    {
        // Polarity turns the signal over and does nothing else.
        const Bench whole (find ("amp.tube-mic-channel"));
        std::vector<double> y[2];
        for (int turned = 0; turned < 2; ++turned) { Rig rig (whole.data, 48000.0, { { 5, (float) turned } }); y[turned] = rig.run (sine (48000.0, 440.0, 1.0e-3, 0.2)); }
        double most = 0.0, off = 0.0;
        for (size_t i = 0; i < y[0].size(); ++i) { most = std::max (most, std::abs (y[0][i])); off = std::max (off, std::abs (y[0][i] + y[1][i])); }
        between ("amp.tube-mic-channel: polarity, what is left of the sum of both, dB", db (off / most), -300.0, -40.0);
    }
    {
        // Blend at nothing is the input, only later.
        const PathData& d = find ("amp.dark-seven");
        const Bench whole (d);
        const std::vector<double> hz { 50.0, 1000.0, 10000.0 };
        const auto got = response (whole.data, 48000.0, { { 2, 0.0f } }, hz);
        for (size_t i = 0; i < hz.size(); ++i) between ("amp.dark-seven: blend at 0, dB at " + std::to_string ((int) hz[i]) + " Hz", got[i], -0.05, 0.05);
    }
    {
        // Every volume control turned down is silence.
        const PathTable table = pathTable();
        double loudest = 0.0; int count = 0;
        for (int b = 0; b < table.size; ++b) for (int i = 0; i < table.blocks[b].numParts; ++i)
        {
            const PathData& d = table.blocks[b]; const Part& p = d.parts[i];
            if (p.kind != Kind::gain || p.amount.way != Way::audio15 || p.amount.lo > kSilent) continue;
            // Where a clean path runs around the volume control, it is turned off.
            std::vector<Set> set { { p.amount.param, 0.0f } };
            for (int k = 0; k < d.numParts; ++k) if (d.parts[k].kind == Kind::blend) set.push_back ({ d.parts[k].amount.param, d.controls[d.parts[k].amount.param].max });
            Rig rig (d, 48000.0, set);
            for (double v : rig.run (sine (48000.0, 440.0, 1.0, 0.2))) loudest = std::max (loudest, std::abs (v));
            ++count;
        }
        between ("volume and level at 0, loudest of all, volts", loudest, 0.0, 0.0);
        between ("  controls tried", count, 13, 17);
    }
    for (const auto& p : gains)
    {
        const Bench alone (find (p.block), p.element);
        for (int k = 0; k < 2; ++k)
        {
            const auto got = response (alone.data, 48000.0, { { p.param, (float) p.turn[k] } }, { p.hz, p.corner });
            between (std::string (p.block) + ": " + p.element + " at " + std::to_string ((int) p.turn[k]) + ", dB", got[0], p.db[k] - 0.25, p.db[k] + 0.25);
            // At its corner the part that is fed back has fallen by 3 dB: 1 + (G - 1) / (1 + j).
            const double g = std::pow (10.0, p.db[k] / 20.0), want = db (std::abs (1.0 + (g - 1.0) / Complex (1.0, 1.0)));
            between ("  at the corner of its feedback, dB", got[1], want - 0.3, want + 0.3);
        }
    }
}
} // namespace

int main (int argc, char** argv)
{
    FlushDenormals quiet;
    const std::string part = argc > 1 ? argv[1] : "";
    if (part.empty() || part == "points") points();
    if (part.empty() || part == "paths") wholePaths();
    if (part.empty() || part == "words") words();
    return finish();
}
