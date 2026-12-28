// The two bucket-brigade pedals solved from component values: delay.dusk and
// delay.longbucket. Reference numbers come from a small-signal solver in another
// language that shares no code with the plugin, and from the published bench procedures.
#include "DelayTestCircuit.h"
#include "../Source/dsp/effects/delay/DuskCircuit.h"
#include "../Source/dsp/effects/delay/LongCircuit.h"
using namespace delaytest;

namespace
{

void chip()
{
    std::printf ("--- the chip's noise\n");
    d::Bucket b; b.prepare (96000, 4096); b.setChip (4096, 1.9, d::Bucket::noise (0.5));
    Signal y (192000); for (auto& v : y) v = (float) b.process (0.0, 100000.0);
    near ("Noise 50 %, 100 kHz clock: A-weighted, mV (data sheet: 0.4)", 1000 * weighted (y, 48000, 96000), 0.4, 0.05);
}

void duskParts()
{
    std::printf ("--- delay.dusk, its netlists\n");
    d::Net front, before, after, mixer;
    d::DuskCircuit::front (front); d::DuskCircuit::before (before); d::DuskCircuit::after (after); const auto pots = d::DuskCircuit::mixer (mixer);
    yes ("all four solve", front.prepare (fs) && before.prepare (fs) && after.prepare (fs) && mixer.prepare (fs));
    // Treble lift: 0.24, 7.68, 14.19 dB by nodal analysis; the input follower costs a little.
    const double follower = netGain (front, 100) - 0.24;
    near ("input follower with 10k in front of 470k, dB", follower, -0.35, 0.15);
    near ("treble lift at 1 kHz, dB", netGain (front, 1000) - follower, 7.68, 0.25);
    near ("treble lift at 5 kHz, dB", netGain (front, 5000) - follower, 14.19, 0.25);
    // Emitter currents: 0.24, 0.41 and 0.35 mA.
    near ("follower in front of the chain, mA", before.dc ("e") / 10, 0.24, 0.02);
    near ("first follower behind it, mA", after.dc ("e") / 10, 0.41, 0.02);
    near ("second follower behind it, mA", after.dc ("y") / 10, 0.35, 0.02);
    const double low = netGain (before, 100);
    near ("filter before the chain, -3 dB at, Hz", cornerOf ([&] (double f) { return netGain (before, f); }, 1000, low - 3.0103, 9000), 2580, 0.08 * 2580);
    const double foot = netGain (after, 100);
    near ("filters behind it at 1.5 kHz re 100 Hz, dB", netGain (after, 1500) - foot, 4.4, 1);
    near ("filters behind it, -3 dB at, Hz", cornerOf ([&] (double f) { return netGain (after, f); }, 2000, foot - 3.0103, 9000), 3000, 240);
    double top = -100, at = 0;
    for (double f = 1000; f < 2600; f *= 1.03) { const double g = netGain (before, f) + netGain (after, f) - low - foot; if (g > top) { top = g; at = f; } }
    near ("whole filter: peak, dB (ideal followers would give 11.7)", top, 5.2, 0.7);
    near ("whole filter: peak at, Hz (ideal followers would give 1970)", at, 1640, 90);
    // Repeat pot into 22k against the 20k of the input: -0.83 dB at the end.
    mixer.setPot (pots.intensity, 1.0);
    near ("repeat at full Intensity against the input, dB", netGain (mixer, 2000, 1.0e-3, 2, 4, 2) + db (20.0 / 22.0) - netGain (mixer, 2000, 1.0e-3, 0, 4, 1), -0.83, 0.1);
    between ("solver failures", (double) (front.failures() + before.failures() + after.failures() + mixer.failures()), 0, 0);
}

void dusk()
{
    std::printf ("--- delay.dusk\n");
    const auto bare = [] (Unit& u) -> Unit& { return u.set ("mix", 100).set ("intensity", 0).set ("echo", 10).set ("noise", 0); };
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        near ("energy centre of the repeat at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs ("delay.dusk", 250, 120, [&] (Unit& u) { bare (u).set ("time", 250); }, rate, 0.1), 250, 0.05);
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.dusk", 400, 150, [&] (Unit& u) { bare (u).set ("note", 10); }, fs, 0.1), 400, 0.1);
    Unit u ("delay.dusk");
    u.set ("time", 200).settle().quiet (480);
    near ("clock at 200 ms, Hz", u.fx().readout (0), 10240, 51.2);
    u.set ("stages", 2).set ("time", 1000).settle().quiet (480);
    near ("16384 stages at 1000 ms: clock, Hz", u.fx().readout (0), 8192, 41);
    near ("16384 stages at 1000 ms: repeat, ms", firstRepeatMs ("delay.dusk", 1000, 120, [&] (Unit& v) { bare (v).set ("stages", 2).set ("time", 1000); }, fs, 0.1), 1000, 5);

    // Lift and cut cancel on the dry path.
    u.defaults().set ("mix", 0).settle();
    const auto h = u.run (pulse (48000, 0.02)).l;
    double lo = 100, hi = -100;
    for (double f : { 50.0, 100.0, 300.0, 1000.0, 3000.0, 5000.0 }) { const double g = response (h, 0, 48000, fs, f) - db (0.02); lo = std::min (lo, g); hi = std::max (hi, g); }
    between ("dry sound, 50 Hz to 5 kHz: lowest, dB", lo, -0.8, 0.05);
    between ("dry sound, 50 Hz to 5 kHz: unevenness, dB", hi - lo, 0, 0.4);

    // The loop starts by itself near 6 of 10, at the peak of its filters.
    u.defaults().set ("time", 200).set ("mix", 100).set ("noise", 0);
    double hz = 0;
    between ("oscillation starts at Intensity", onset (u, "intensity", hz, 500), 5.5, 7.5);
    between ("its pitch, Hz", hz, 1400, 1800);
    u.set ("intensity", 10).settle();
    double top = 0; bool finite = true;
    for (int s = 0; s < 20; ++s) { const auto y = u.run (s == 0 ? pulse ((int) fs, 0.5) : Signal ((size_t) fs)); for (float x : y.l) finite = finite && std::isfinite (x); top = std::max (top, peak (y.l)); }
    yes ("Intensity 10 for 20 s: finite", finite);
    between ("Intensity 10 for 20 s: peak, dBFS", db (top), -30, 12);

    // The clock changes at once: halving the time lifts what is stored by an octave.
    u.defaults(); bare (u).set ("time", 300).settle();
    Signal l = sine (48000, fs, 400, 0.05), r = l;
    u.run (l.data(), r.data(), 28800); u.set ("time", 150); u.run (l.data() + 28800, r.data() + 28800, 19200);
    near ("300 to 150 ms: pitch of what was stored, Hz", pitch (l, 28800 + 1200, 5200, fs, 800), 800, 8);
    near ("300 to 150 ms: pitch afterwards, Hz", pitch (l, 28800 + 9600, 9000, fs, 400), 400, 1);

    // The compander: noise under a pause and under a tone. Hiss breathes with the signal.
    u.defaults(); bare (u).set ("noise", 100).set ("time", 250).settle();
    const auto still = u.quiet (48000).l;
    const auto loud = u.run (sine (96000, fs, 200, 0.25)).l;
    // What is left of the tone's own spectrum: 1.1 to 1.5 kHz between the harmonics.
    const auto hiss = [] (const Signal& s, int from) { double e = 0; int k = 0; for (double f = 1110; f < 1500; f += 13.7) if (std::abs (std::remainder (f, 200.0)) > 30) { e += std::norm (tone (s, from, 40000, fs, f)); ++k; } return 10 * std::log10 (e / k); };
    between ("Noise 100 %, in a pause, dBFS", db (rms (still, 24000, 24000)), -200, -70);
    between ("noise under a tone against a pause, dB", hiss (loud, 50000) - hiss (still, 7000), 15, 90);
    // Echo and dry agree in sign.
    u.defaults().set ("mix", 100).set ("intensity", 0).set ("noise", 0).set ("time", 100).settle();
    const auto e = u.run (burst (19200, fs, 200, 0.05, 0, 4800, 1200)).l;
    between ("repeat against the input: turn of the phase at 200 Hz, degrees", std::abs (std::arg (tone (e, 4800, 4800, fs, 200) * std::polar (1.0, 2 * kPi * 200 * 0.1))) * 180 / kPi, 0, 90);
    // Right side at half the time.
    u.set ("scale", 50).set ("time", 300).settle();
    const auto two = u.run (pulse (24000, 0.1));
    near ("Time Scale 50 %: right repeat, ms", centre (two.r, 3000, 20000) * 1000 / fs, 150, 0.3);
    near ("Time Scale 50 %: left repeat, ms", centre (two.l, 3000, 20000) * 1000 / fs, 300, 0.3);
}

void longParts()
{
    std::printf ("--- delay.longbucket, its netlists\n");
    d::Net preamp, lift, before, after, mixer;
    const int level = d::LongCircuit::preamp (preamp), feedback = d::LongCircuit::lift (lift), blend = d::LongCircuit::mixer (mixer);
    d::LongCircuit::before (before); d::LongCircuit::after (after);
    yes ("all five solve", preamp.prepare (fs) && lift.prepare (fs) && before.prepare (fs) && after.prepare (fs) && mixer.prepare (fs));
    // LEVEL at 0, 0.1 and 1 of its track; the audio taper has 0.1 at a third of the turn.
    for (auto [turn, want] : { std::array<double, 2> { 0.0, -13.15 }, std::array<double, 2> { 1.0 / 3.0, 1.72 }, std::array<double, 2> { 1.0, 20.06 } })
    {
        preamp.setPot (level, turn);
        near ("preamp at 1 kHz, Level " + std::to_string (10 * turn).substr (0, 4) + ", dB", netGain (preamp, 1000), want, 0.25);
    }
    // The bench procedure looks at the first chip behind the compressor, which halves decibels.
    lift.setPot (feedback, 0.0);
    const auto bench = [&] (double f) { return 0.5 * netGain (lift, f, 1.0e-3, 0, 2, 1) + netGain (before, f); };
    const double ref = bench (250);
    near ("bench response at 900 Hz re 250 Hz, dB", bench (900) - ref, 0.5, 0.4);
    near ("bench response at 2.5 kHz, dB", bench (2500) - ref, 2.0, 0.4);
    near ("bench response at 3.8 kHz, dB", bench (3800) - ref, -0.15, 0.4);
    const auto both = [&] (double f) { return netGain (before, f) + netGain (after, f); };
    const double mid = both (250);
    // Unity needs 153k in the feedback of the second gain stage; the trimmer stands 32k above that.
    near ("compressor to expander at 250 Hz, dB", mid, db (185.0 / 153.0), 0.3);
    near ("both filters, -3 dB at, Hz", cornerOf (both, 2500, mid - 3.0103, 9000), 3670, 0.03 * 3670);
    // Expander: 1.0 V peak to peak in, 0.625 out; the published window is 0.6 to 0.8.
    d::Compander open; open.prepare (fs, d::LongCircuit::kRectifier);
    double top = 0;
    for (int i = 0; i < 48000; ++i) { const double y = open.expand (0.5 * std::sin (2 * kPi * 250 * i / fs), d::LongCircuit::kOpenLoad * d::LongCircuit::kLeak); if (i > 24000) top = std::max (top, y); }
    near ("expander, 250 Hz, 1.0 V in: V peak to peak", 2 * top, 0.625, 0.03 * 0.625 + 0.004);
    near ("chorus rate from its parts, Hz", d::LongCircuit::rate (2.2e-6), 0.947, 0.001);
    near ("vibrato rate from its parts, Hz", d::LongCircuit::rate (0.47e-6), 4.433, 0.001);
    // Treble cut and make-up behind the expander: 180k over 240k at low frequencies.
    mixer.setPot (blend, 1.0);
    near ("echo to the jack at 250 Hz, Blend 10, dB", netGain (mixer, 250, 1.0e-3, 1, 2), db (180.0 / 240.0), 0.2);
}

void longbucket()
{
    std::printf ("--- delay.longbucket\n");
    const auto bare = [] (Unit& u) -> Unit& { return u.set ("blend", 10).set ("feedback", 0).set ("mod", 0).set ("noise", 0); };
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        near ("energy centre of the repeat at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs ("delay.longbucket", 380, 120, [&] (Unit& u) { bare (u).set ("time", 380); }, rate, 0.1), 380, 0.05);
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.longbucket", 400, 150, [&] (Unit& u) { bare (u).set ("note", 10); }, fs, 0.1), 400, 0.1);
    Unit u ("delay.longbucket");
    bare (u).set ("time", 490).settle().quiet (480); near ("longest delay: clock, Hz (measured on a unit: 8350)", u.fx().readout (0), 8350, 84);
    u.set ("time", 53).settle().quiet (480);         near ("shortest delay: clock, Hz (measured on a unit: 76970)", u.fx().readout (0), 76970, 0.02 * 76970);

    // Response of a repeat. The compander doubles what the filters do and halves the lift;
    // the published procedure reads it at the expander, before that doubling, so half of it is compared.
    const auto wet = [&] (double f) { u.settle(); const auto y = u.run (sine (60000, fs, f, 0.03)).l; return level (y, 34000, 24000, fs, f) - db (0.03); };
    // Undo the treble cut behind the expander: 180k || 150p || (330k + 120p) over 240k.
    const auto cut = [] (double f) { const Complex s (0, 2 * kPi * f); return db (std::abs (1.0 / (1 / 180.0e3 + s * 150.0e-12 + 1.0 / (330.0e3 + 1.0 / (s * 120.0e-12))) / 240.0e3)); };
    const auto bench = [&] (double f) { return 0.5 * (wet (f) - cut (f)); };
    u.set ("time", 60);
    double ref = bench (250), top = -100, at = 0;
    for (double f = 1500; f < 3600; f *= 1.06) { const double g = bench (f) - ref; if (g > top) { top = g; at = f; } }
    near ("at the expander, fast clock: peak re 250 Hz, dB", top, 3, 1);
    between ("at the expander, fast clock: peak at, Hz", at, 2000, 3000);
    between ("at the expander, fast clock: 5 kHz re the peak, dB", bench (5000) - ref - top, -40, -6);
    u.set ("time", 490);
    ref = bench (250);
    near ("at the expander, longest delay: 2.5 kHz re 250 Hz, dB", bench (2500) - ref, 0, 1);
    near ("at the expander, longest delay: 3.2 kHz re 250 Hz, dB", bench (3200) - ref, -3, 1);

    // Modulation: pitch of a repeat. A triangle on the delay is a square on the pitch.
    u.set ("time", 100).set ("mod", 10).set ("modmode", 0).settle();
    const auto y = u.run (sine ((int) (8 * fs), fs, 1000, 0.05)).l;
    const auto hz = track (y, (int) fs, (int) (6.8 * fs), fs, 1000, 960);
    double mean = 0, best = 0, rate = 0;
    const size_t whole = (size_t) (6 / 0.947 * fs / 16); // six turns
    for (size_t i = 0; i < whole; ++i) mean += hz[i] / (double) whole;
    for (double f = 0.3; f < 8; f += 0.005) { Complex sum = 0; for (size_t i = 0; i < hz.size(); ++i) sum += (hz[i] - mean) * (0.5 - 0.5 * std::cos (2 * kPi * (double) i / (double) hz.size())) * std::polar (1.0, -2 * kPi * f * (double) i * 16 / fs); if (std::abs (sum) > best) { best = std::abs (sum); rate = f; } }
    near ("Chorus: rate, Hz", rate, 0.947, 0.05 * 0.947);
    near ("Chorus: mean pitch, Hz", mean, 1000, 0.5);
    // 4 % of 100 ms, up and down in a period: slope 4 x 0.004 x 0.947 = 1.52 %.
    double flat = 0; for (double v : hz) flat += std::abs (std::abs (v - 1000) - 15.2) < 3.0 ? 1.0 / (double) hz.size() : 0.0;
    between ("Chorus: share of the time at one of two pitches, 15.2 Hz up or down", flat, 0.7, 1);
    u.set ("modmode", 1).settle();
    const auto v = u.run (sine ((int) (4 * fs), fs, 1000, 0.05)).l;
    const auto vz = track (v, (int) fs, (int) (2.9 * fs), fs, 1000, 960);
    best = 0; mean = 0; for (double q : vz) mean += q / (double) vz.size();
    for (double f = 1; f < 9; f += 0.01) { Complex sum = 0; for (size_t i = 0; i < vz.size(); ++i) sum += (vz[i] - mean) * (0.5 - 0.5 * std::cos (2 * kPi * (double) i / (double) vz.size())) * std::polar (1.0, -2 * kPi * f * (double) i * 16 / fs); if (std::abs (sum) > best) { best = std::abs (sum); rate = f; } }
    near ("Vibrato: rate, Hz", rate, 4.433, 0.05 * 4.433);

    u.defaults(); bare (u).set ("time", 200);
    double pitchOf = 0;
    between ("oscillation starts at Feedback", onset (u, "feedback", pitchOf, 60), 5, 7.5);
    between ("its pitch, somewhere in the flat band, Hz", pitchOf, 60, 3700);
    u.set ("feedback", 10).settle();
    double loud = 0; bool finite = true;
    for (int s = 0; s < 20; ++s) { const auto o = u.run (s == 0 ? pulse ((int) fs, 0.5) : Signal ((size_t) fs)); for (float x : o.l) finite = finite && std::isfinite (x); loud = std::max (loud, peak (o.l)); }
    yes ("Feedback 10 for 20 s: finite", finite);
    between ("Feedback 10 for 20 s: peak, dBFS", db (loud), -30, 6);

    // Blend at the middle with a short delay: a comb. Echo and dry have opposite signs,
    // so 250 Hz x 100 ms = 25 turns is a notch and half a turn further a peak.
    u.defaults().set ("blend", 5).set ("feedback", 0).set ("mod", 0).set ("noise", 0).set ("time", 100);
    double hi = -100, lo = 100;
    for (double f = 240; f < 262; f += 1.0) { const double g = wet (f); hi = std::max (hi, g); lo = std::min (lo, g); }
    between ("Blend 5, 240 to 262 Hz in steps of 1 Hz: peaks above notches, dB", hi - lo, 8, 60);
    // The preamp overdrives, and the dry sound with it.
    u.defaults().set ("blend", 0).set ("level", 10).settle();
    const auto dirty = u.run (sine (48000, fs, 300, 0.25)).l;
    between ("Level 10, -12 dBFS: third harmonic, dB", level (dirty, 9600, 36000, fs, 900) - level (dirty, 9600, 36000, fs, 300), -20, -8);
    // Folded harmonics of a clipped 3.1 kHz tone: the 17th falls to 4700 Hz.
    u.settle(); const auto high = u.run (sine (48000, fs, 3100, 0.25)).l;
    between ("Level 10, 3.1 kHz: folded harmonic at 4700 Hz, dB", level (high, 9600, 36000, fs, 4700) - level (high, 9600, 36000, fs, 3100), -200, -60);
}
} // namespace

int main()
{
    chip(); duskParts(); dusk(); longParts(); longbucket();
    common ("delay.dusk", { .cpuLimit = 6.0, .loud = 16.0, .tiltDb = 1.5 }); // ten poles behind a compander: 1.5 dB at 3 kHz are 2 % of the corner
    common ("delay.longbucket", { .cpuLimit = 6.0, .loud = 8.0 });
    return finish();
}
