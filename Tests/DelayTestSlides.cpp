// The two machines with a sliding record head: delay.slide and delay.valveslide, against
// the factory drawings and a small-signal solver in another language.
#include "DelayTestCircuit.h"
#include "../Source/dsp/effects/delay/SlideCircuit.h"
#include "../Source/dsp/effects/delay/ValveCircuit.h"
using namespace delaytest;

namespace
{
void volts (const std::string& name, double got, double want) { near (name + ", V", got, want, 0.2 * want); } // the drawings say +/-20 %

void transistors()
{
    std::printf ("--- delay.slide, its netlists\n");
    using C = d::SlideCircuit;
    d::Net preamp, alone, record, playback, output;
    constexpr double fine = 4 * fs;                              // where the trapezoidal rule bends nothing audible
    const auto pots = C::preamp (preamp); const auto free = C::preamp (alone, false); const auto rec = C::record (record); C::playback (playback); C::output (output);
    yes ("all five solve", preamp.prepare (fine) && alone.prepare (fine) && record.prepare (fine) && playback.prepare (fs) && output.prepare (fs));
    volts ("FET drain", preamp.dc ("d"), 14.4); volts ("FET source", preamp.dc ("s"), 1.1);
    volts ("Q1 base", playback.dc ("b"), 1.2); volts ("Q1 emitter", playback.dc ("e1"), 0.6); near ("Q1 collector, V (one diode drop above Q2's emitter)", playback.dc ("c1"), 3, 0.75);
    near ("Q2 emitter, V (printed 2.4, and 3 at its base)", playback.dc ("e2"), 2.4, 0.7); volts ("Q2 collector", playback.dc ("c2"), 15);
    volts ("Q3 base", record.dc ("b3"), 1.0); volts ("Q3 emitter", record.dc ("e3"), 0.4); volts ("Q3 collector", record.dc ("c3"), 12.2);
    volts ("Q4 base", record.dc ("b4"), 2.2); volts ("Q4 collector", record.dc ("c4"), 14.3);

    near ("input to the FET's coupling capacitor without the record amplifier, 1 kHz, dB", netGain (alone, 1000, 1.0e-3, 0, 1, 0, fine), 12.7, 1.5);
    alone.setPot (free.volume, 0.0); preamp.setPot (pots.volume, 0.0);
    const auto dry = [&] (double f) { return netGain (alone, f, 1.0e-3, 0, 1, 1, fine); };
    near ("dry sound into 1 M, Echo Volume 0, 1 kHz, dB", dry (1000), 1.6, 1);
    near ("the same, -3 dB at, Hz", cornerOf (dry, 5000, dry (1000) - 3.01, 40000), 17600, 1760);
    // The bright capacitor of the trimmer into Q3's base loads the FET: a sweet top, not a dull one.
    const auto real = [&] (double f) { return netGain (preamp, f, 1.0e-3, 0, 1, 1, fine); };
    near ("dry sound with the record amplifier at the FET, 1 kHz, dB", real (1000), 1.4, 0.5);
    near ("the same, -3 dB at, Hz", cornerOf (real, 2000, real (1000) - 3.01, 23000), 12500, 1500);

    for (auto [f, want] : { std::pair { 1000.0, 54.7 }, std::pair { 5000.0, 46.1 }, std::pair { 10000.0, 45.2 } }) near ("playback amplifier at " + std::to_string ((int) f) + " Hz, dB", netGain (playback, f, 1.0e-5), want, 0.5);
    // Sustain wiper to head: +7.0 dB from 1 to 10 kHz, and 226 Hz of bass cut.
    record.setPot (rec.sustain, 1.0);
    const auto loop = [&] (double f) { return netGain (record, f, 1.0e-3, 1, 2, 0, fine); };
    near ("record treble lift for repeats, 10 kHz re 1 kHz, dB", loop (10000) - loop (1000), 7.0, 1);
    near ("bass cut for repeats, 100 Hz re 1 kHz, dB", loop (100) - loop (1000), -8.47, 1);
    record.setPot (rec.sustain, 0.0);
    // From the input: the FET stage without load times the record amplifier, as the reference was computed.
    const auto in = [&] (double f) { return netGain (record, f, 1.0e-3, 0, 2, 0, fine) + netGain (preamp, f, 1.0e-3, 0, 1, 0, fine); };
    near ("record treble lift for the dry signal, trimmer in the middle, 10 kHz re 1 kHz, dB", in (10000) - in (1000), 21.1, 1.5);
    between ("solver failures", (double) (preamp.failures() + record.failures()), 0, 0);
}

void tubes()
{
    std::printf ("--- delay.valveslide, its netlists\n");
    using C = d::ValveCircuit;
    d::Net preamp, record, playback;
    const auto pots = C::preamp (preamp); const auto rec = C::record (record); C::playback (playback);
    yes ("all three solve", preamp.prepare (4 * fs) && record.prepare (4 * fs) && playback.prepare (4 * fs));
    // Cathodes tell the current. The printed V2 plates do not fit them: 82 V over 100k would
    // be 0.83 mA, 0.8 V over 2.2k is 0.36 mA. The circuit agrees with the cathodes.
    volts ("V1A plate, sheet with 47k in the supply", playback.dc ("p1"), 90); volts ("V1A cathode", playback.dc ("k1"), 0.7);
    volts ("V1B plate", playback.dc ("p2"), 80);
    volts ("V2A cathode", preamp.dc ("k"), 0.9); volts ("V2B cathode", record.dc ("k"), 0.8);
    preamp.setPot (pots.volume, 0.0);
    d::Net p, q, r; const auto pp = C::preamp (p); const auto rr = C::record (r); C::playback (q); constexpr double fine = 4 * fs; p.prepare (fine); q.prepare (fine); r.prepare (fine); p.setPot (pp.volume, 0.0);
    near ("input to the record level pot at 1 kHz, dB", netGain (p, 1000, 1.0e-3, 0, 1, 0, fine), 27.4, 1);
    for (auto [f, want] : { std::pair { 100.0, 14.5 }, std::pair { 1000.0, 14.5 }, std::pair { 10000.0, 14.1 } }) near ("dry sound into 1 M at " + std::to_string ((int) f) + " Hz, dB", netGain (p, f, 1.0e-3, 0, 1, 1, fine), want, 1);
    near ("playback amplifier, 5 kHz re 1 kHz, dB", netGain (q, 5000, 1.0e-4, 0, 1, 0, fine) - netGain (q, 1000, 1.0e-4, 0, 1, 0, fine), -14.3, 0.7);
    near ("playback amplifier at 1 kHz, dB", netGain (q, 1000, 1.0e-4, 0, 1, 0, fine), 58.4, 1);
    r.setPot (rr.repeats, 0.0); r.setPot (rr.level, 1.0);
    near ("record treble lift, 10 kHz re 1 kHz, dB", netGain (r, 10000, 1.0e-3, 0, 2, 0, fine) - netGain (r, 1000, 1.0e-3, 0, 2, 0, fine), 14.7, 1.5);
    between ("solver failures", (double) (p.failures() + q.failures() + r.failures()), 0, 0);
    (void) rec;
}

// What a player hears: the first echo is as full as the sound itself, softer than it, and each one after it is darker and thinner.
void echoes()
{
    for (const std::string id : { "delay.slide", "delay.valveslide" })
    {
        std::printf ("--- %s, the echoes\n", id.c_str());
        Unit u (id); u.defaults().set ("time", 400).set ("wow", 0).set ("age", 0);
        const auto part = [&] (int n, double f) { u.settle(); const auto y = u.run (burst ((int) (1.5 * fs), fs, f, 0.03, 0, 12000, 1200)).l; return level (y, n * 19200 + 2400, 7200, fs, f) - level (burst (14400, fs, f, 0.03, 0, 12000, 1200), 2400, 7200, fs, f); };
        for (double f : { 100.0, 400.0, 3000.0, 6000.0 }) between ("the sound itself against 1 kHz at " + std::to_string ((int) f) + " Hz, dB", part (0, f) - part (0, 1000), -2, 1.5);
        for (double f : { 120.0, 200.0, 400.0, 2000.0, 3000.0 }) between ("first echo against 1 kHz at " + std::to_string ((int) f) + " Hz, dB", part (1, f) - part (1, 1000), -4.5, 2);
        between ("first echo at 6 kHz", part (1, 6000) - part (1, 1000), -16, -4);
        for (double f : { 100.0, 4000.0 }) between ("what the second echo loses more than at 1 kHz, at " + std::to_string ((int) f) + " Hz, dB", part (2, f) - part (1, f) - (part (2, 1000) - part (1, 1000)), -14, -2);
    }
}

void machines()
{
    const auto still = [] (Unit& u) -> Unit& { return u.maybe ("sustain", 0).maybe ("repeats", 0).set ("mix", 100).set ("wow", 0).set ("age", 0); };
    for (const std::string id : { "delay.slide", "delay.valveslide" })
    {
        std::printf ("--- %s\n", id.c_str());
        const double ms = id == "delay.slide" ? 380 : 330;
        for (double rate : { 44100.0, 48000.0, 96000.0 }) near ("time of the repeat at " + std::to_string ((int) rate) + " Hz, ms", burstRepeatMs (id, ms, 120, [&] (Unit& u) { still (u).set ("time", ms); }, rate), ms, 0.1);
        near ("1/4 at 150 bpm, ms", burstRepeatMs (id, 400, 150, [&] (Unit& u) { still (u).set ("note", 10); }), 400, 0.1);

        // The slider moves from 200 to 400 ms within a second: the piece recorded meanwhile
        // is stretched, and is heard one delay later.
        Unit u (id); still (u).set ("time", 200).settle();
        Signal l = sine ((int) (3.5 * fs), fs, 1000, 0.02), r = l;
        int at = 0;
        const auto play = [&] (int n) { u.run (l.data() + at, r.data() + at, n); at += n; };
        play ((int) fs);
        for (int k = 0; k < 750; ++k) { u.set ("time", 200 + 200.0 * (k + 1) / 750); play (64); }
        play ((int) l.size() - at);
        near ("slider moving: pitch before the piece arrives, Hz", pitch (l, (int) (1.02 * fs), (int) (0.16 * fs), fs, 1000), 1000, 1);
        near ("slider moving away: pitch of the piece, Hz", pitch (l, (int) (1.5 * fs), (int) (0.6 * fs), fs, 833), 1000 / 1.2, 0.02 * 833);
        near ("pitch of all that is recorded after the stop, Hz", pitch (l, (int) (2.6 * fs), (int) (0.8 * fs), fs, 1000), 1000, 0.5);

        // The loop.
        const char* knob = id == "delay.slide" ? "sustain" : "repeats";
        u.defaults().set ("mix", 100).set ("wow", 0).set ("time", 200);
        double hz = 0;
        between ("oscillation starts at", onset (u, knob, hz, 60), 7, 9.7);
        between ("its pitch, Hz", hz, 100, 6000);
        u.set (knob, 10).settle();
        double top = 0; bool finite = true;
        for (int s = 0; s < 20; ++s) { const auto y = u.run (s == 0 ? pulse ((int) fs, 0.5) : Signal ((size_t) fs)); for (float x : y.l) finite = finite && std::isfinite (x); top = std::max (top, peak (y.l)); }
        yes ("full repeats for 20 s: finite", finite); between ("full repeats for 20 s: peak, dBFS", db (top), -30, 6);
    }

    std::printf ("--- delay.slide, sound\n");
    Unit u ("delay.slide");
    still (u).set ("sustain", 3).set ("time", 200).set ("volume", 9);
    const auto passes = [&] (double f) { u.settle(); const auto y = u.run (burst (48000, fs, f, 0.003, 0, 7000, 2400)).l; return level (y, 19200, 7000, fs, f) - level (y, 9600, 7000, fs, f); };
    // The electronics alone cut 10.7 dB when the wiper is driven. At 3 of 10 its 105k move the
    // corner from 226 to 184 Hz, and the tape takes 2.4 dB more at 1 kHz than at 100 Hz.
    const auto corner = [] (double f0) { return db (100 / std::hypot (100, f0)) - db (1000 / std::hypot (1000, f0)); };
    near ("bass cut in the repeats: 100 Hz against 1 kHz, repeat 2 re 1, dB", passes (100) - passes (1000), -10.7 + 2.4 + corner (184.5) - corner (225.8), 0.7);
    u.set ("sustain", 0).set ("volume", 9);
    between ("adjustment note: -20 dB (77.5 mV) at 1 kHz in, echo against it, dB", [&] { u.set ("mix", 100).settle(); const double a = 0.0775 * std::sqrt (2.0) / 4.3629; return level (u.run (sine (72000, fs, 1000, a)).l, 38400, 33600, fs, 1000) - db (a); } (), 0, 20);
    // Dry only, Echo Volume 0. The block runs at twice the rate, so the axis is hardly bent.
    u.defaults().set ("mix", 0).set ("volume", 0).settle();
    const auto h = u.run (pulse (48000, 0.01)).l;
    near ("dry sound at 1 kHz, dB", response (h, 0, 48000, fs, 1000) - db (0.01), 1.4, 0.5);
    u.set ("drythru", 1).settle();
    const auto x = noise (4800, 0.3, 3); const auto o = u.run (x);
    double diff = 0; for (size_t i = 0; i < x.size(); ++i) diff = std::max (diff, (double) std::abs (o.l[i] - x[i]));
    between ("Flat Dry Path, Mix 0: output against input", diff, 0, 1.0e-6);
    u.defaults(); still (u).set ("time", 400).set ("scale", 50).settle();
    const auto two = u.run (burst (28800, fs, 1000, 0.02, 0, 1440, 720));
    near ("Time Scale 50 %: right repeat, ms", (centre (two.r, 8000, 5000) - 720) / 48, 200, 0.3);
    near ("Time Scale 50 %: left repeat, ms", (centre (two.l, 17000, 6000) - 720) / 48, 400, 0.3);
    // Spread turns the wow of the right side round.
    u.defaults(); still (u).set ("wow", 100).set ("spread", 100).set ("time", 300).settle();
    const auto w = u.run (sine ((int) (6 * fs), fs, 1000, 0.02));
    const auto a = track (w.l, (int) fs, (int) (4.5 * fs), fs, 1000, 1440), b = track (w.r, (int) fs, (int) (4.5 * fs), fs, 1000, 1440);
    double ab = 0, aa = 0, bb = 0; for (size_t i = 0; i < a.size(); ++i) { ab += (a[i] - 1000) * (b[i] - 1000); aa += std::pow (a[i] - 1000, 2); bb += std::pow (b[i] - 1000, 2); }
    between ("Spread 100: correlation of the pitch errors left and right", ab / std::sqrt (aa * bb), -1, -0.9);

    std::printf ("--- delay.valveslide, sound\n");
    Unit v ("delay.valveslide");
    still (v).set ("time", 200).set ("record", 8).settle();
    const auto y = v.run (sine (72000, fs, 220, fromDb (-12))).l;
    const double second = level (y, 38400, 33600, fs, 440), third = level (y, 38400, 33600, fs, 660), first = level (y, 38400, 33600, fs, 220);
    between ("Record Level 8, 220 Hz at -12 dBFS: second harmonic, dB", second - first, -40, -3);
    between ("second harmonic against the third, dB", second - third, -6, 60);
    echoes();
}
} // namespace

int main()
{
    transistors(); tubes(); machines();
    common ("delay.slide", { .cpuLimit = 6.0, .levelDb = 4.5, .loud = 16.0 });
    common ("delay.valveslide", { .cpuLimit = 6.0, .levelDb = 4.5, .loud = 16.0 });
    return finish();
}
