// The magnetic drum machine: delay.drum, against the voltages and levels of the redrawn
// schematic, a small-signal solver in another language, and the mechanics of the drum.
#include "DelayTestCircuit.h"
#include "../Source/dsp/effects/delay/DrumCircuit.h"
using namespace delaytest;

namespace
{
using C = d::DrumCircuit;

void parts()
{
    std::printf ("--- netlists of the drum machine\n");
    constexpr double fine = 4 * fs;
    d::Net input, mixer, record, playback, output;
    C::input (input); const auto pots = C::mixer (mixer); C::record (record); const int trimmer = C::playback (playback, fine); const auto knobs = C::output (output);
    yes ("all five solve", input.prepare (fine) && mixer.prepare (fine) && record.prepare (fine) && playback.prepare (fine) && output.prepare (fine));
    const auto volts = [] (const char* name, double got, double want) { near (std::string (name) + ", V", got, want, 0.2 * want); };
    volts ("V4A plate", input.dc ("p"), 80); volts ("V5 plates", mixer.dc ("p"), 130); volts ("V5 cathodes", mixer.dc ("k1"), 0.7); volts ("V6A plate", record.dc ("p"), 130);
    volts ("V1 plate", playback.dc ("p"), 120); volts ("V3A plate", output.dc ("p3"), 170); volts ("V3A cathode", output.dc ("k3"), 1.4);

    const auto rec = [&] (double f, int out) { return netGain (record, f, 1.0e-3, 0, 1, out, fine); };
    near ("record input divider at 1 kHz, dB", rec (1000, 1), -11.1, 0.5);
    near ("record stage from its grid, 1 kHz, dB", rec (1000, 0) - rec (1000, 1), 15.4, 1.5);
    near ("record treble lift, 10 kHz re 1 kHz, dB", rec (10000, 0) - rec (1000, 0), 11.7, 1);
    // The trimmer in the playback stage: 14.2 dB between its ends at 5 kHz.
    const auto play = [&] (double ohms, double f, int out) { playback.setResistor (trimmer, ohms); return netGain (playback, f, 1.0e-4, 0, 1, out, fine); };
    near ("playback trimmer, 10k against 0 at 5 kHz, dB", play (10.0e3, 5000, 0) - play (1, 5000, 0), -10.0 + 24.6, 1.2);
    // The reference took 75k of plate resistance. At the 1.2 mA of the printed voltages the
    // tube has about 45k; the shelf then lies 4 dB higher, 50k || 47k against 75k || 47k and grid loading.
    near ("playback trimmer at 0, 5 kHz re 100 Hz without the head, dB", play (1, 5000, 0) - play (1, 5000, 1) - play (1, 100, 0), -24.6 + 4.0, 1.2);
    double top = -100, at = 0;
    for (double f = 7000; f < 16000; f *= 1.01) { const double g = play (200, f, 1); if (g > top) { top = g; at = f; } }
    near ("resonance of 900 mH with 220 pF, Hz (damping moves the peak a little)", at, 11300, 0.08 * 11300);
    // Tone: at the volume pot, reference 22.8, 22.1, 19.5 dB at 1 kHz.
    for (auto [t, want] : { std::pair { 0.0, 22.80 }, std::pair { 0.5, 22.12 }, std::pair { 1.0, 19.51 } }) { output.setPot (knobs.tone, t); near ("tone stage at 1 kHz, Tone " + std::to_string (10 * t).substr (0, 4) + ", dB", netGain (output, 1000, 1.0e-4, 0, 2, 1, fine), want, 1); }
    // The mixer squashes: 26 dB more in give clearly less than 26 dB more out.
    mixer.setPot (pots.input, 1.0);
    const double soft = netGain (mixer, 500, 0.02, 0, 2, 0, fine), hard = netGain (mixer, 500, 2.0, 0, 2, 0, fine);
    between ("mixer: gain lost at 2 V against 20 mV, dB", soft - hard, 3, 25);
    between ("solver failures", (double) (mixer.failures() + record.failures()), 0, 0);
}

Unit& still (Unit& u) { return u.set ("mix", 100).set ("wow", 0).set ("volume", 10); }

void machine()
{
    std::printf ("--- delay.drum\n");
    Unit u ("delay.drum");
    const auto hits = [&] (const std::string& what, std::initializer_list<double> times, double tolerance)
    {
        u.settle();
        const auto x = burst (28800, fs, 2000, 0.05, 0, 960, 480);
        const auto y = u.run (x).l;
        int k = 0;
        for (double ms : times) near (what + ", echo " + std::to_string (++k) + ", ms", (centre (y, (int) (48 * ms) - 480, 1920) - centre (x, 0, 960)) / 48, ms, tolerance * ms);
        return y;
    };
    still (u).set ("time", 300).set ("heads", 11).set ("selector", 0).set ("length", 10);
    const auto once = hits ("Echo, all heads", { 75, 150, 225, 300 }, 0.002);
    // At 375 ms the first head would come round again.
    between ("Echo: 2 kHz where the next repeat would be, against the last echo, dB", level (once, 18000, 960, fs, 2000) - level (once, 14400, 960, fs, 2000), -200, -60);
    u.set ("selector", 2).set ("heads", 0).set ("length", 0);
    hits ("Swell with head 1", { 75, 150, 225, 300 }, 0.002);
    // One head coming back: 75 ms apart for ever, each softer.
    u.set ("selector", 1).set ("length", 5).settle();
    const auto rep = u.run (burst (28800, fs, 2000, 0.01, 0, 960, 480)).l;
    between ("Repeat, head 1: second echo against the first, dB", level (rep, 7200, 960, fs, 2000) - level (rep, 3600, 960, fs, 2000), -20, -2);
    for (double rate : { 44100.0, 96000.0 }) near ("head 4 at " + std::to_string ((int) rate) + " Hz, 300 ms", burstRepeatMs ("delay.drum", 300, 120, [] (Unit& v) { still (v).set ("selector", 0); }, rate), 300, 0.1);
    near ("1/4 at 150 bpm, ms", burstRepeatMs ("delay.drum", 400, 150, [] (Unit& v) { still (v).set ("selector", 0).set ("note", 10); }), 400, 0.1);

    // Once per turn: 71 rpm at 300 ms.
    u.defaults(); still (u).set ("wow", 100).set ("selector", 0).set ("heads", 0).settle();
    const auto w = u.run (sine ((int) (13 * fs), fs, 1000, 0.05)).l;
    const auto hz = track (w, (int) fs, (int) (11.9 * fs), fs, 1000, 960);
    double best = 0, at = 0, mean = 0;
    for (double v : hz) mean += v / (double) hz.size();
    for (double f = 0.6; f < 8; f += 0.005) { Complex sum = 0; for (size_t i = 0; i < hz.size(); ++i) sum += (hz[i] - mean) * (0.5 - 0.5 * std::cos (2 * kPi * (double) i / (double) hz.size())) * std::polar (1.0, -2 * kPi * f * (double) i * 16 / fs); if (std::abs (sum) > best) { best = std::abs (sum); at = f; } }
    near ("strongest line of the pitch error, Hz", at, 71.0 / 60, 0.03 * 1.183);
    // The heavy drum: 2.5 s both ways.
    u.defaults(); still (u).set ("selector", 0).set ("heads", 3).settle();
    Signal l = sine ((int) (4 * fs), fs, 500, 0.05), r = l;
    u.run (l.data(), r.data(), (int) fs); u.set ("time", 450); u.run (l.data() + (int) fs, r.data() + (int) fs, (int) (3 * fs));
    const double a = 1 / 0.3, b = 1 / 0.45, tau = 2.5;
    const auto speed = [&] (double t) { return t < 0 ? a : b + (a - b) * std::exp (-t / tau); };
    const auto way = [&] (double t) { return t < 0 ? a * t : b * t + (a - b) * tau * (1 - std::exp (-t / tau)); };
    const auto pitchOf = track (l, (int) fs, (int) (2.9 * fs), fs, 480, 480);
    double off = 0;
    for (size_t i = 0; i < pitchOf.size(); ++i)
    {
        const double t = (16.0 * (double) (i + 1) + 240 - 8) / fs;
        double lo = t - 1, hi = t;
        for (int k = 0; k < 50; ++k) { const double m = 0.5 * (lo + hi); (way (t) - way (m) > 1 ? lo : hi) = m; }
        off = std::max (off, std::abs (pitchOf[i] - 500 * speed (t) / speed (lo)));
    }
    between ("300 to 450 ms: pitch against the 2.5 s law, largest error, Hz", off, 0, 3);

    // Response of one echo through record amplifier, wire, head and playback stage: the
    // published limit is 10 to 12 kHz. The tone stage is taken out by its own netlist.
    d::Net output; const auto knobs = C::output (output); output.setPot (knobs.tone, 0.5); output.setPot (knobs.volume, 1.0); output.prepare (fs);
    u.defaults(); still (u).set ("selector", 0);
    const auto path = [&] (double f) { u.settle(); const auto y = u.run (sine (48000, fs, f, 0.002)).l; return level (y, 24000, 24000, fs, f) - netGain (output, f, 1.0e-4, 0, 2); };
    const double ref = path (1000);
    near ("one echo at 500 Hz re 1 kHz, dB", path (500) - ref, -0.4, 1);
    near ("one echo at 5 kHz re 1 kHz, dB", path (5000) - ref, 0.3, 1.5);
    near ("one echo at 12 kHz re 1 kHz, dB", path (12000) - ref, -3, 2);
    // Dry sound, and the drive of tubes and wire.
    u.defaults().set ("mix", 0).settle();
    const auto h = u.run (pulse (48000, 0.02)).l;
    near ("dry sound at 1 kHz, dB", response (h, 0, 48000, fs, 1000) - db (0.02), 0, 0.5);
    u.set ("drythru", 1).settle();
    const auto x = noise (4800, 0.3, 3); const auto o = u.run (x);
    double diff = 0; for (size_t i = 0; i < x.size(); ++i) diff = std::max (diff, (double) std::abs (o.l[i] - x[i]));
    between ("Flat Dry Path, Mix 0: output against input", diff, 0, 1.0e-6);
    u.defaults(); still (u).set ("selector", 0).set ("heads", 0).settle();
    const auto vu = u.run (sine (72000, fs, 500, fromDb (-18))).l;
    near ("-18 dBFS at Input 5: third harmonic, dB", level (vu, 36000, 36000, fs, 1500) - level (vu, 36000, 36000, fs, 500), -40, 5);

    u.defaults().set ("mix", 100).set ("wow", 0).set ("heads", 0);
    double pitchAt = 0;
    between ("one head: the loop starts by itself at Length", onset (u, "length", pitchAt, 60), 7, 9.9);
    between ("its pitch, Hz", pitchAt, 100, 12000);
    u.set ("length", 10).set ("selector", 2).settle();
    double top = 0; bool finite = true;
    for (int s = 0; s < 20; ++s) { const auto y = u.run (s == 0 ? pulse ((int) fs, 0.5) : Signal ((size_t) fs)); for (float v : y.l) finite = finite && std::isfinite (v); top = std::max (top, peak (y.l)); }
    yes ("Swell, Length 10 for 20 s: finite", finite); between ("Swell, Length 10 for 20 s: peak, dBFS", db (top), -60, 6);
}
} // namespace

int main()
{
    parts(); machine();
    common ("delay.drum", { .cpuLimit = 6.0, .loud = 16.0 });
    return finish();
}
