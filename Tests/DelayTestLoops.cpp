// The two tape loop machines solved from the service notes: delay.orbit and
// delay.quadloop. Reference numbers come from the notes themselves, from a small-signal
// solver in another language, and from measurements of a machine's motor.
#include "DelayTestCircuit.h"
#include "../Source/dsp/effects/delay/LoopCircuit.h"
using namespace delaytest;

namespace
{
using Loop = d::LoopCircuit;
using Model = Loop::Model;

void parts()
{
    std::printf ("--- netlists of the loop machines\n");
    d::Net preamp, playback, record, plainRecord, output, plain;
    const int volume = Loop::preamp (preamp); Loop::playback (playback);
    const auto pots = Loop::record (record, Model::tone); Loop::record (plainRecord, Model::plain);
    const auto tone = Loop::output (output, Model::tone); Loop::output (plain, Model::plain);
    yes ("all six solve", preamp.prepare (fs) && playback.prepare (fs) && record.prepare (fs) && plainRecord.prepare (fs) && output.prepare (fs) && plain.prepare (fs));
    // Voltages printed in the drawing, 20 %.
    const auto volts = [] (const char* name, double got, double want) { near (std::string (name) + ", V", got, want, 0.2 * want); };
    volts ("Q5 base", playback.dc ("b"), 5); volts ("Q1 collector", preamp.dc ("c1"), 12.5); volts ("Q12 emitter", preamp.dc ("e2"), 14); volts ("Q2 base", preamp.dc ("c2"), 7);
    volts ("Q3 base", record.dc ("b3"), 1.5); volts ("Q3 collector", record.dc ("c3"), 7.5);
    volts ("Q4 base", record.dc ("b4"), 2); volts ("Q4 emitter", record.dc ("e4"), 1.5); volts ("Q4 collector", record.dc ("c4"), 10);
    volts ("Q8 base", output.dc ("b8"), 4.7); volts ("Q8 collector", output.dc ("c8"), 9.5);

    near ("playback amplifier at 200 Hz, dB", netGain (playback, 200, 1.0e-4, 0, 1, 1), 51.9, 0.5);
    near ("playback amplifier at 1 kHz, dB", netGain (playback, 1000, 1.0e-4, 0, 1, 1), 38.8, 0.5);
    near ("playback amplifier at 5 kHz, dB", netGain (playback, 5000, 1.0e-4, 0, 1, 1), 24.9, 0.5);
    // 120k over 270 ohm would be 53 dB with endless loop gain; the nodal analysis finds
    // 49.9, and 17.0 dB from the jack through the volume pot and 47k.
    preamp.setPot (volume, 1.0);
    near ("jack to J at 1 kHz, Input Volume 10, dB", netGain (preamp, 1000), 17.01, 0.3);
    near ("jack to J at 10 kHz, dB", netGain (preamp, 10000), 15.55, 0.9);
    // Treble lift of Q4: +12.7 dB from 100 Hz to 10 kHz with Intensity shut.
    record.setPot (pots.intensity, 0.0);
    near ("record treble lift, 10 kHz re 100 Hz, dB", netGain (record, 10000, 1.0e-3, 0, 2) - netGain (record, 100, 1.0e-3, 0, 2), 12.7, 1);
    const auto shift = [&] (int pot, double f) { output.setPot (tone.bass, 0.5); output.setPot (tone.treble, 0.5); const double mid = netGain (output, f, 1.0e-3, 0, 2);
        output.setPot (pot, 1.0); const double up = netGain (output, f, 1.0e-3, 0, 2) - mid; output.setPot (pot, 0.0); return std::pair { up, netGain (output, f, 1.0e-3, 0, 2) - mid }; };
    const auto [bassUp, bassDown] = shift (tone.bass, 100); const auto [trebleUp, trebleDown] = shift (tone.treble, 5000);
    near ("Bass 10 at 100 Hz, dB", bassUp, 12.4, 1.5); near ("Bass 0 at 100 Hz, dB", bassDown, -11.8, 1.5);
    near ("Treble 10 at 5 kHz, dB", trebleUp, 11.4, 1.5); near ("Treble 0 at 5 kHz, dB", trebleDown, -11.4, 1.5);
    // 3.9k over 2.2k is 5.0 dB; the output mixer (22k and what lies behind it, 10.7k) takes 1.1 dB of it.
    const double load = 3.9e3 * 32.7e3 / 36.6e3 / 3.9e3;
    near ("plain echo stage at 1 kHz, base to collector without the mixer's load, dB", netGain (plain, 1000, 1.0e-3, 0, 2, 1) - db (load), 5.0, 0.5);
    // 6.2 V spikes on a 1.4 V square at Q4's collector: the peak is 4.4 times the flat part.
    double top = 0, flat = 0;
    record.reset();
    for (int i = 0; i < 24000; ++i) { const double x[] { (i / 60) % 2 == 0 ? 0.35 : -0.35, 0.0 }; record.process (x); if (i > 12000) { top = std::max (top, record.out()); if (i % 60 == 59) flat = std::max (flat, std::abs (record.out())); } }
    between ("square wave at the record head: spike over the flat end", top / flat, 3, 5.5);
    between ("solver failures", (double) (record.failures() + plainRecord.failures()), 0, 0);
}

// Head 1 alone, whatever the block comes in with.
Unit& still (Unit& u) { return u.set ("mix", 100).set ("intensity", 0).set ("echo", 10).set ("wow", 0).set ("age", 0).maybe ("heads", 0).maybe ("pair12", 1).maybe ("pair34", 0); }

double wetTone (Unit& u, double hz, double amp, double seconds = 1.6)
{
    u.settle();
    const int n = (int) (seconds * fs);
    return level (u.run (sine (n, fs, hz, amp)).l, n - 24000, 24000, fs, hz) - db (amp);
}

// Pitch of a tone while the motor runs from one time to another, against the exponential law.
double glideError (const char* id, double from, double to, double tau)
{
    Unit u (id); still (u).set ("time", from).settle();
    const double length = 3.5;
    Signal l = sine ((int) ((1 + length) * fs), fs, 500, 0.05), r = l;
    u.run (l.data(), r.data(), (int) fs); u.set ("time", to); u.run (l.data() + (int) fs, r.data() + (int) fs, (int) (length * fs));
    const double a = 1000 / from, b = 1000 / to;
    const auto speed = [&] (double t) { return t < 0 ? a : b + (a - b) * std::exp (-t / tau); };
    const auto way = [&] (double t) { return t < 0 ? a * t : b * t + (a - b) * tau * (1 - std::exp (-t / tau)); };
    const auto hz = track (l, (int) fs, (int) ((length - 0.1) * fs), fs, 500 * std::sqrt (b / a), 240);
    double off = 0;
    for (size_t i = 0; i < hz.size(); ++i)
    {
        const double t = (16.0 * (double) (i + 1) + 120 - 8) / fs;
        double lo = t - 0.5, hi = t;
        for (int k = 0; k < 50; ++k) { const double m = 0.5 * (lo + hi); (way (t) - way (m) > 1 ? lo : hi) = m; }
        off = std::max (off, std::abs (hz[i] - 500 * speed (t) / speed (lo)));
    }
    return off;
}

void motion()
{
    std::printf ("--- transport\n");
    Unit u ("delay.orbit");
    still (u).set ("time", 100).set ("heads", 6).settle();
    auto h = u.run (pulse (24000, 0.05, 100)).l;
    int k = 0;
    for (double ms : { 100.0, 190.0, 275.0 }) near ("orbit, head " + std::to_string (++k) + ", ms", (centre (h, 100 + (int) (48 * ms) - 1500, 3000) - 100) * 1000 / fs, ms, 0.005 * ms);
    u.set ("spacing", 1).settle(); h = u.run (pulse (24000, 0.05, 100)).l; k = 0;
    for (double ms : { 100.0, 200.0, 300.0 }) near ("orbit, even spacing, head " + std::to_string (++k) + ", ms", (centre (h, 100 + (int) (48 * ms) - 1500, 3000) - 100) * 1000 / fs, ms, 0.5);
    Unit q ("delay.quadloop");
    still (q).set ("time", 170).set ("pair12", 3).set ("pair34", 3).settle(); h = q.run (pulse (48000, 0.05, 100)).l; k = 0;
    for (double ms : { 170.0, 323.0, 467.5, 612.0 }) near ("quadloop, head " + std::to_string (++k) + ", ms", (centre (h, 100 + (int) (48 * ms) - 1500, 3000) - 100) * 1000 / fs, ms, 0.005 * ms);
    for (const char* id : { "delay.orbit", "delay.quadloop" }) near (std::string (id) + ": 1/4 at 150 bpm, ms", burstRepeatMs (id, 400, 150, [] (Unit& v) { still (v).set ("note", 10); }), 400, 0.1);
    for (double rate : { 44100.0, 48000.0, 96000.0 }) near ("orbit at " + std::to_string ((int) rate) + " Hz, 150 ms", burstRepeatMs ("delay.orbit", 150, 120, [] (Unit& v) { still (v).set ("time", 150); }, rate), 150, 0.05);

    // A tone bends as the ratio of the speeds at playback and at recording.
    between ("orbit, 69 to 177 ms: pitch against the 1.89 s law, largest error, Hz", glideError ("delay.orbit", 69, 177, 1.89), 0, 8);
    between ("orbit, 177 to 69 ms: pitch against the 1.07 s law, largest error, Hz", glideError ("delay.orbit", 177, 69, 1.07), 0, 12);
    between ("quadloop, 69 to 177 ms: the same motor, Hz", glideError ("delay.quadloop", 69, 177, 1.89), 0, 8);

    // Splice: once per 4.5 m at 276 mm/s, 16.3 s.
    u.defaults(); still (u).set ("time", 100).set ("heads", 0).set ("splice", 100).settle();
    std::vector<double> dips;
    bool inside = false;
    const auto x = sine ((int) (36 * fs), fs, 1000, 0.1);
    const auto y = u.run (x).l;
    // The tone alone: the thump of the splice lies far below it in pitch.
    const double usual = level (y, 9600, 4800, fs, 1000);
    for (int i = 9600; i + 480 < (int) y.size(); i += 240) { const bool low = level (y, i, 480, fs, 1000) < usual - 8; if (low && ! inside) dips.push_back (i / fs); inside = low; }
    near ("splice: dropouts in 36 s", (double) dips.size(), 3, 0);
    if (dips.size() == 3) for (int turn : { 1, 2 }) near ("splice: one turn of the loop, s", dips[(size_t) turn] - dips[(size_t) turn - 1], 16.3, 0.03 * 16.3);
}

void sound()
{
    std::printf ("--- delay.orbit, sound\n");
    Unit u ("delay.orbit");
    u.set ("mix", 0).settle();
    const auto dry = u.run (pulse (48000, 0.02)).l;
    near ("dry sound at 1 kHz with Input Volume 5, dB", response (dry, 0, 48000, fs, 1000) - db (0.02), 0, 0.3);
    u.set ("drythru", 1).settle();
    const auto x = noise (24000, 0.4, 3);
    const auto o = u.run (x);
    double diff = 0; for (size_t i = 0; i < x.size(); ++i) diff = std::max (diff, (double) std::abs (o.l[i] - x[i]));
    between ("Flat Dry Path, Mix 0: output against input", diff, 0, 1.0e-6);

    // Treble goes with the speed: reproduce losses at 400 and 156 mm/s with 5 um.
    u.defaults(); still (u);
    const auto fall = [&] (double ms) { u.set ("time", ms); return wetTone (u, 8000, 0.003) - wetTone (u, 1000, 0.003); };
    const double fast = fall (69), slow = fall (177);
    const auto theory = [] (double speed) { const auto loss = [&] (double f) { const double w = speed * 1000 / f, t = 2 * kPi * 10 / w, g = kPi * 3 / w; return -54.6 * 5 / w + db ((1 - std::exp (-t)) / t) + db (std::sin (g) / g); }; return loss (8000) - loss (1000); };
    between ("8 kHz against 1 kHz: lost more at 177 than at 69 ms, dB", fast - slow, 8, 30);
    near ("the same against reproduce theory, dB", fast - slow, theory (27.6 / 0.069) - theory (27.6 / 0.177), 0.7);

    // 0 VU at -18 dBFS: about 1 % third harmonic. The hiss of a machine at its limit lies 60 dB below, A-weighted.
    u.set ("time", 150).settle();
    const auto vu = u.run (sine (96000, fs, 500, fromDb (-18))).l;
    near ("-18 dBFS at Input 5: third harmonic of the repeat, dB", level (vu, 48000, 48000, fs, 1500) - level (vu, 48000, 48000, fs, 500), -40, 4);
    u.set ("age", 100).settle();
    const auto hiss = u.quiet ((int) (4 * fs)).l;
    u.set ("age", 0);
    const double zero = wetTone (u, 1000, fromDb (-18)) - 18;
    near ("Tape Age 100: hiss below 0 VU, A-weighted, dB", zero - db (std::sqrt (2.0) * weighted (hiss, 48000, fs)), 60, 4);

    // The loop starts by itself near three quarters of the pot, as the service notes draw it: head 1, Repeat Rate
    // in the middle. A click is small against the hiss, so the hiss of a worn tape is left out here. The drawing says 7.5; 6 is 2 dB of loop gain below it.
    u.defaults().set ("mix", 100).set ("wow", 0).set ("heads", 0).set ("time", 106).set ("age", 0);
    double hz = 0;
    between ("oscillation starts at Intensity", onset (u, "intensity", hz, 60), 6.0, 8.5);
    between ("its pitch, Hz", hz, 60, 4000);
    u.set ("intensity", 10).set ("echo", 10).settle();
    double top = 0, late = 0;
    for (int s = 0; s < 20; ++s) { const auto y = u.run (s == 0 ? pulse ((int) fs, 0.5) : Signal ((size_t) fs)); top = std::max (top, peak (y.l)); if (s > 14) late = peak (y.l); }
    between ("Intensity 10 for 20 s: peak, dBFS", db (top), -30, 6);
    between ("and it goes on, dBFS", db (late), -40, 6);
    // Every pass loses treble and low bass.
    u.defaults(); still (u).set ("intensity", 6).set ("time", 150);
    const auto fallOf = [&] (double f) { u.settle(); const auto y = u.run (burst (48000, fs, f, 0.03, 0, 4800, 1500)).l; return level (y, 14400, 5000, fs, f) - level (y, 7200, 5000, fs, f); };
    const double mid = fallOf (800);
    between ("repeat 2 against 1: 5 kHz against 800 Hz, dB", fallOf (5000) - mid, -40, -5);
    between ("repeat 2 against 1: 60 Hz against 800 Hz, dB", fallOf (60) - mid, -20, -1.5);

    // Heads left, right and in the middle.
    u.defaults(); still (u).set ("heads", 6).set ("time", 100).set ("spread", 100).settle();
    const auto s = u.run (pulse (24000, 0.05));
    const auto side = [&] (int ms) { return db (rms (s.l, 48 * ms - 300, 700) / rms (s.r, 48 * ms - 300, 700)); };
    between ("Head Spread 100: first head, left over right, dB", side (100), 20, 200);
    between ("Head Spread 100: second head, dB", side (190), -200, -20);
    near ("Head Spread 100: third head, dB", side (275), 0, 0.5);

    // The smaller machine has no tone stage: its repeats sound like the other's with both knobs in the middle.
    std::printf ("--- delay.quadloop, sound\n");
    Unit a ("delay.orbit"), b ("delay.quadloop");
    still (a).set ("time", 100); still (b).set ("time", 100);
    const double ref = wetTone (b, 1000, 0.003) - wetTone (a, 1000, 0.003);
    double worst = 0;
    for (double f : { 100.0, 300.0, 3000.0, 5000.0 }) worst = std::max (worst, std::abs (wetTone (b, f, 0.003) - wetTone (a, f, 0.003) - ref));
    between ("against orbit with both tone knobs at 5, 100 Hz to 5 kHz, largest difference, dB", worst, 0, 1.5);
}
} // namespace

int main()
{
    parts(); motion(); sound();
    common ("delay.orbit", { .cpuLimit = 6.0, .loud = 16.0 });
    common ("delay.quadloop", { .cpuLimit = 6.0, .loud = 16.0 });
    return finish();
}
