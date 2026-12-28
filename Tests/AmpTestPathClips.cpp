// Amplifiers without a netlist, large signals: every clipping level and gain of the
// specification, each element alone; the plate curves against a load line worked out
// elsewhere; knees, harmonics, feedback, blocking and folded harmonics.
#include "AmpTestPathData.h"

#include "../Source/dsp/effects/amp/PathShapes.h"

using namespace pathtest;

namespace
{
double middle (std::vector<double> v) { std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) (v.size() / 2), v.end()); return v[v.size() / 2]; }

// Output while the first half wave after silence stands at its top.
double firstPlateau (const PathData& d, double fs, const std::vector<Set>& set, double hz, double peak)
{
    Rig rig (d, fs, set);
    rig.run (std::vector<double> ((size_t) (0.02 * fs), 0.0));
    const auto y = rig.run (sine (fs, hz, peak, 1.0 / hz));
    const auto from = (size_t) (0.18 * fs / hz) + (size_t) rig.fx().latencySamples(), to = (size_t) (0.36 * fs / hz) + (size_t) rig.fx().latencySamples();
    return middle ({ y.begin() + (std::ptrdiff_t) from, y.begin() + (std::ptrdiff_t) to });
}
// From the lower to the upper end once a loud tone has settled.
double span (const PathData& d, double fs, const std::vector<Set>& set, double hz, double peak)
{
    Rig rig (d, fs, set);
    auto y = rig.run (sine (fs, hz, peak, 0.6));
    y.erase (y.begin(), y.end() - (std::ptrdiff_t) (fs * 0.1));
    std::sort (y.begin(), y.end());
    return y[y.size() * 95 / 100] - y[y.size() * 5 / 100];
}
double gainAt (const PathData& d, double fs, const std::vector<Set>& set, double hz, double peak)
{
    Rig rig (d, fs, set);
    return db (std::abs (tone (rig.run (sine (fs, hz, peak, 0.7)), fs, hz, 0.25)) / peak);
}

void levels()
{
    std::printf ("\nGain and limits, each element alone; limits as decibels off the stated volts\n");
    for (const auto& c : clips)
    {
        const std::string name = std::string (c.block) + ": " + c.element;
        const Bench alone (find (c.block), c.element);
        auto set = list (c.with, 2);
        const double limit = c.span > 0.0 ? 0.5 * c.span : std::max (c.up, c.down);
        const bool jfetOrInverter = c.span > 0.0, sides = alone.parts.front().kind == Kind::split;
        if (sides) set.push_back ({ 8, 1.0f }); // amp.definition-650: boost on, everything goes through the drive
        // The inverter behind its largest capacitor and below its corner, where its gain is the stated one.
        const bool inverter = alone.parts.back().kind == Kind::inverter;
        const double hz = 1000.0; // c.hz is for the limits: a cut behind the curve would round the top of a faster wave
        for (int k = 0; k < (c.param < 0 ? 1 : 2); ++k)
        {
            auto s = set;
            if (c.param >= 0) s.push_back ({ c.param, (float) c.turn[k] });
            if (inverter)
            {
                // 330k over 6.7k with the listed corner, the input capacitor taken into account.
                const auto& p = alone.parts.back();
                for (int size = 0; size < 3; ++size)
                {
                    const double in = p.hz.step[size], w = 2.0 * kPi * hz;
                    const double want = db (p.v[3] / p.v[2]) - db (std::hypot (1.0, w * p.v[3] * p.v[4])) - db (std::hypot (1.0, 1.0 / (w * p.v[2] * in)));
                    between (name + ", input capacitor " + std::to_string (size + 1) + ": dB off at 1 kHz", gainAt (alone.data, 48000.0, { { p.hz.param, (float) size } }, hz, 1.0e-3 * limit / 50.0) - want, -0.5, 0.5);
                }
                between (name + ": its resistors, dB", db (p.v[3] / p.v[2]), c.gain[0] - 0.5, c.gain[0] + 0.5);
                continue;
            }
            const double g = std::pow (10.0, c.gain[k] / 20.0), share = c.watts > 0.0 ? 0.3 : 0.002; // a power amplifier well above its crossover step
            const std::string at = c.param < 0 ? ", gain in dB" : ", gain at " + std::to_string ((int) c.turn[k]) + ", dB";
            between (name + at, gainAt (alone.data, 48000.0, s, hz, share * limit / g), c.gain[k] - 0.5, c.gain[k] + 0.5);
        }
        auto s = set;
        if (c.param >= 0) s.push_back ({ c.param, (float) c.turn[1] });
        const double g = std::pow (10.0, c.gain[1] / 20.0);
        for (double fs : { 48000.0, 192000.0 })
        {
            const std::string where = fs > 100000.0 ? " at 192 kHz" : " at 48 kHz";
            if (c.at > 0.0)
            {
                // Diodes never stop: stated where the curve without them would stand at so many volts.
                Rig rig (alone.data, fs, s);
                const auto y = rig.run (sine (fs, 200.0, c.at / g, 0.1));
                between (name + ", diode voltage" + where, db (*std::max_element (y.begin() + (std::ptrdiff_t) (0.05 * fs), y.end()) / c.up), -0.5, 0.5);
                continue;
            }
            if (jfetOrInverter || sides)
            {
                const double want = c.span > 0.0 ? c.span : c.up + c.down;
                between (name + ", from end to end" + where, db (span (alone.data, fs, inverter ? std::vector<Set> { { c.param, 0.0f }, { alone.parts.back().hz.param, 2.0f } } : s, 200.0, (inverter ? 60.0 : 30.0) * limit / g) / want), -0.5, 0.5);
                continue;
            }
            // Drive 26 dB beyond the limit.
            const double peak = 20.0 * limit / g;
            between (name + ", upper limit" + where, db (firstPlateau (alone.data, fs, s, std::min (c.hz, 1000.0), peak) / c.up), -0.5, 0.5);
            between (name + ", lower limit" + where, db (firstPlateau (alone.data, fs, s, std::min (c.hz, 1000.0), -peak) / -c.down), -0.5, 0.5);
        }
        if (c.watts > 0.0)
        {
            const double volts = firstPlateau (alone.data, 192000.0, s, 1000.0, 20.0 * limit / g);
            between (name + ", sine power into " + std::to_string ((int) c.load) + " ohm, W", volts * volts / 2.0 / c.load, 0.891 * c.watts, 1.122 * c.watts);
        }
    }
}

void plateCurves()
{
    std::printf ("\nPlate curves against the load line, largest difference as a part of the swing\n");
    for (const auto& p : plates)
    {
        const PlateStage stage (p.up, p.down, p.bias, p.feedback);
        double worst = 0.0;
        for (int i = 0; i < 5; ++i) worst = std::max (worst, std::abs (stage.curve (p.x[i]) - p.y[i]) / (p.up + p.down));
        yes (std::string (p.block) + ": " + p.element + " is a stage that can exist", stage.possible());
        const PathData& d = find (p.block);
        bool used = false;
        for (int i = 0; i < d.numParts; ++i) { const auto& q = d.parts[i]; used = used || (q.kind == Kind::triode && std::strcmp (q.name, p.element) == 0 && q.v[0] == p.up && q.v[1] == p.down && q.v[2] == p.bias && q.v[4] == p.feedback); }
        yes ("  the block has it", used);
        between ("  difference", worst, 0.0, 1.0e-4);
        std::printf ("      gain of the bare tube %.1f dB, grid conducts at %+.0f V of plate swing\n", db (stage.gain()), -stage.clamp());
        // The table the engine reads from.
        Curve table;
        table.build ([&stage] (double x) { return stage.curve (x); }, std::max (p.up, p.down));
        double off = 0.0;
        for (double x = 0.01; x < 2000.0; x *= 1.07) for (double sign : { 1.0, -1.0 }) off = std::max (off, std::abs (table.at (sign * x) - stage.curve (sign * x)) / std::max (1.0, std::abs (stage.curve (sign * x))));
        between ("  its table", off, 0.0, 2.0e-3);
    }
}

std::vector<double> harmonicsOf (const PathData& d, const std::vector<Set>& set, double hz, double peak, double fs = 192000.0)
{
    Rig rig (d, fs, set);
    const auto y = rig.run (sine (fs, hz, peak, 1.2));
    std::vector<double> h;
    for (int k = 1; k <= 5; ++k) h.push_back (db (std::abs (tone (y, fs, k * hz, 0.5))));
    return h;
}

void characters()
{
    std::printf ("\nCharacter\n");
    {
        const Bench alone (find ("amp.tube-mic-channel"), "First triode");
        const double g = std::pow (10.0, 33.0 / 20.0);
        const auto h = harmonicsOf (alone.data, {}, 1000.0, 13.0 / g);       // 20 dB below the ceiling of 130 V
        between ("amp.tube-mic-channel, first triode: second harmonic above the third, dB", h[1] - h[2], 29.0, 31.0);
        between ("  second harmonic below the tone, dB", h[0] - h[1], 25.0, 40.0);
    }
    {
        // 12 dB of feedback: 12 dB less second harmonic at the same output.
        const Bench with (find ("amp.tube-mic-channel"), "Second triode with feedback");
        Bench without (find ("amp.tube-mic-channel"), "Second triode with feedback");
        without.parts[0].v[4] = 0.0;
        const auto a = harmonicsOf (with.data, {}, 1000.0, 1.0), b = harmonicsOf (without.data, {}, 1000.0, 1.0);
        between ("  second triode: feedback takes off the second harmonic, dB", (b[1] - b[0]) - (a[1] - a[0]), 11.0, 13.0);
    }
    {
        // Straight up to half the ceiling, round from there.
        const Bench alone (find ("amp.neutral-bass"), "Soft stage");
        const auto below = harmonicsOf (alone.data, {}, 1000.0, 4.9), above = harmonicsOf (alone.data, {}, 1000.0, 7.0);
        between ("amp.neutral-bass, soft stage: third harmonic just below the knee, dB", below[2] - below[0], -400.0, -90.0);
        between ("  3 dB above it", above[2] - above[0], -60.0, -30.0);
    }
    {
        const Bench alone (find ("amp.flat-bass"), "Output");
        const auto below = harmonicsOf (alone.data, {}, 1000.0, 13.4), above = harmonicsOf (alone.data, {}, 1000.0, 15.0);
        between ("amp.flat-bass, output: third harmonic just below the ceiling, dB", below[2] - below[0], -400.0, -110.0);
        between ("  1 dB above it", above[2] - above[0], -45.0, -20.0);
    }
    for (const char* id : { "amp.blue-line-360", "amp.valve-di", "amp.brick-tube-750", "amp.carbine-900" })
    {
        // One-sided stages: second harmonic ahead of the third while the signal is small.
        const PathData& d = find (id);
        const char* element = std::strcmp (id, "amp.blue-line-360") == 0 ? "Input transistors" : std::strcmp (id, "amp.carbine-900") == 0 ? "Triode" : "First triode";
        const Bench alone (d, element);
        double g = 0.0, limit = 0.0;
        for (const auto& c : clips) if (std::strcmp (c.block, id) == 0 && std::strcmp (c.element, element) == 0) { g = std::pow (10.0, c.gain[0] / 20.0); limit = std::max (c.up, c.down); }
        const auto h = harmonicsOf (alone.data, {}, 1000.0, 0.15 * limit / g);
        between (std::string (id) + ", " + element + ": second harmonic above the third, dB", h[1] - h[2], 6.0, 60.0);
    }
    for (const char* id : { "amp.lift-and-shape", "amp.little-four-band", "amp.graphic-300", "amp.rack-rigid", "amp.gain-hammer" })
    {
        const PathData& d = find (id);
        const char* element = nullptr;
        for (int i = 0; i < d.numParts; ++i) if (d.parts[i].kind == Kind::clip && element == nullptr && d.parts[i].only.param < 0) element = d.parts[i].name;
        const Bench alone (d, element);
        const auto& p = alone.parts[0];
        const auto h = harmonicsOf (alone.data, {}, 1000.0, 1.4 * p.v[0] / std::pow (10.0, p.amount.hi / 20.0));
        between (std::string (id) + ", " + element + ": symmetric, second harmonic in dB", h[1] - h[0], -400.0, -90.0);
    }
    {
        // Small step where the halves of the power amplifier meet: harmonics rise again as the tone gets weaker.
        const Bench alone (find ("amp.blue-line-360"), "Power amplifier in the cabinet");
        const double g = std::pow (10.0, 30.0 / 20.0);
        const auto quiet = harmonicsOf (alone.data, {}, 1000.0, 0.5 / g), loud = harmonicsOf (alone.data, {}, 1000.0, 20.0 / g);
        between ("amp.blue-line-360, power amplifier: third harmonic at 0.5 V, dB", quiet[2] - quiet[0], -45.0, -25.0);
        between ("  at 20 V", loud[2] - loud[0], -80.0, -50.0);
    }
    {
        // Loud notes charge the 22 nF ahead of the second tube through its grid. The gain just
        // after the loud note has not recovered yet; 4.8 ms are 22 nF times 220k.
        const Bench alone (find ("amp.brick-tube-750"), "Overdrive cascade");
        const std::vector<Set> set { { 6, 1.0f }, { 7, 10.0f } };
        const double fs = 192000.0;
        // The recovery itself is taken out by a second run without the weak tone.
        const auto after = [&] (double loud, double ms)
        {
            std::vector<double> y, still;
            const size_t at = (size_t) (0.3 * fs);
            for (double weak : { 0.0, 0.002 })
            {
                Rig rig (alone.data, fs, set);
                auto x = sine (fs, 1000.0, loud, 0.3);
                const auto tail = sine (fs, 2000.0, weak, 0.2);
                x.insert (x.end(), tail.begin(), tail.end());
                still = y; y = rig.run (x);
            }
            for (size_t i = 0; i < y.size(); ++i) y[i] -= still[i];
            const auto level = [&] (double from, double to) { std::vector<double> part (y.begin() + (std::ptrdiff_t) (at + (size_t) (from * fs)), y.begin() + (std::ptrdiff_t) (at + (size_t) (to * fs))); return db (std::abs (tone (part, fs, 2000.0, to - from))); };
            return level (0.001 * ms - 0.001, 0.001 * ms + 0.001) - level (0.1, 0.15);
        };
        between ("amp.brick-tube-750, cascade: a weak tone 1.5 ms after a loud note, dB", after (2.0, 1.5), -60.0, -10.0);
        between ("  8 ms after it", after (2.0, 8.0), -5.0, -1.0);
        between ("  30 ms after it", after (2.0, 30.0), -0.3, 0.3);
        between ("  1.5 ms after a soft one", after (0.002, 1.5), -0.1, 0.1);
    }
    {
        // The source capacitor of the JFET: less gain for lows than at 1 kHz.
        const Bench alone (find ("amp.dark-seven"), "JFET booster");
        const auto r = response (alone.data, 48000.0, {}, { 60.0, 1000.0, 5000.0 });
        between ("amp.dark-seven, booster: 60 Hz against 1 kHz, dB", r[0] - r[1], -11.0, -6.0);
        between ("  5 kHz against 1 kHz, dB", r[2] - r[1], 0.5, 3.0);
    }
    {
        // Lows leave amp.definition-650 clean while the boost is off.
        const PathData& d = find ("amp.definition-650");
        const Bench alone (d, "Drive");
        for (float boost : { 0.0f, 1.0f })
        {
            const auto h = harmonicsOf (alone.data, { { 10, 34.0f }, { 8, boost } }, 60.0, 2.0);
            if (boost < 0.5f) { between ("amp.definition-650, drive: third harmonic of 60 Hz with boost off, dB", h[2] - h[0], -200.0, -40.0); between ("  its level against the input, dB", h[0] - db (2.0), -0.5, 0.5); }
            else between ("  with boost on", h[2] - h[0], -20.0, -5.0);
        }
    }
    {
        // Bands clipped apart: a low note leaves a high one alone, compared with one clipper for both.
        const PathData& d = find ("amp.clear-bass-drive");
        const Bench whole (d), one (d, "Middle band");
        const double fs = 48000.0;
        auto x = sine (fs, 60.0, 1.0, 1.0);
        const auto high = sine (fs, 3000.0, 0.3, 1.0);
        for (size_t i = 0; i < x.size(); ++i) x[i] += high[i];
        const auto products = [&] (const PathData& p)
        {
            Rig rig (p, fs, { { 0, 6.0f } });
            const auto y = rig.run (x);
            double side = 0.0;
            for (double f : { 2940.0, 2880.0, 3060.0, 3120.0 }) side = std::max (side, std::abs (tone (y, fs, f, 0.5)));
            return db (side) - db (std::abs (tone (y, fs, 3000.0, 0.5)));
        };
        const double apart = products (whole.data), together = products (one.data);
        between ("amp.clear-bass-drive: products of 60 Hz around 3 kHz, dB", apart, -200.0, -25.0);
        between ("  the same through one of its clippers, dB", together, -12.0, 20.0);
    }
}

// Folded harmonics of a tone at the default setting and with everything driven.
void folding()
{
    std::printf ("\nFolded harmonics of 1245 Hz, strongest one against the tone, dB\n");
    const PathTable table = pathTable();
    for (int b = 0; b < table.size; ++b)
    {
        const PathData& d = table.blocks[b];
        for (int hot = 0; hot < 2; ++hot)
        {
            constexpr double fs = 48000.0; constexpr int n = 48000;
            const double hz = 1245.0;
            std::vector<Set> set;
            if (hot) for (int i = 0; i < d.numControls; ++i) { const std::string id = d.controls[i].id; if (id == "gain" || id == "drive" || id == "drive1" || id == "drive2" || id == "overdrive" || id == "boost" || id == "channel") set.push_back ({ i, d.controls[i].unit == Unit::choice ? 1.0f : d.controls[i].max }); }
            Rig rig (d, fs, set);
            auto y = rig.run (sine (fs, hz, (hot ? 0.35 : 0.1) * kFullScaleVolts, 2.0));
            y.erase (y.begin(), y.end() - n);
            const double tone1 = std::abs (tone (y, fs, hz, 1.0));
            double worst = -200.0;
            for (int k = 20; k <= 340; ++k)
            {
                double f = std::fmod (k * hz, fs); if (f > 0.5 * fs) f = fs - f;
                if (f < 40.0 || f > 18000.0 || std::fmod (f, hz) < 6.0 || std::fmod (f, hz) > hz - 6.0) continue;
                worst = std::max (worst, db (std::abs (tone (y, fs, f, 1.0)) / tone1));
            }
            between (std::string (d.id) + (hot ? ", driven hard" : ", default, -20 dBFS"), worst, -200.0, hot ? -55.0 : -80.0);
        }
    }
}
} // namespace

int main (int argc, char** argv)
{
    FlushDenormals quiet;
    const std::string part = argc > 1 ? argv[1] : "";
    if (part.empty() || part == "levels") levels();
    if (part.empty() || part == "plates") plateCurves();
    if (part.empty() || part == "characters") characters();
    if (part.empty() || part == "folding") folding();
    return finish();
}
