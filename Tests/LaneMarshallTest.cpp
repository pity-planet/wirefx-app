// The Marshalls with several channels: JCM2000 DSL100, JVM410H, JCM900 4100 (LaneTwinLead.cpp, LaneQuadLead.cpp, LaneNineties.cpp).
//
//   LaneMarshallTest            the checks
//   LaneMarshallTest <part>     those whose id has this in it
//
// The drawings of these amplifiers give hardly any voltages, so what is held here is what the circuit itself has to do: which dial speaks in
// which channel, where a clipper sits, what a switch does to the tone, how the reverbs begin and end. None of the originals was at hand.
#define main laneAmpMain
#include "LaneAmpTest.cpp"
#undef main

#include <complex>

namespace
{
struct Mode { float channel; const char* dial; float value; };
struct Marshall { const char* id; const amp::lane::LaneData& data; int channels; std::vector<Mode> modes; };
const std::vector<Marshall>& marshalls()
{
    static const std::vector<Marshall> list {
        { "amp.twin-lead-100", amp::lane::twinLead(), 2, { { 0, "mode1", 0 }, { 0, "mode1", 1 }, { 1, "mode2", 0 }, { 1, "mode2", 1 } } },
        { "amp.quad-lead-100", amp::lane::quadLead(), 4, { { 0, "mode1", 0 }, { 0, "mode1", 1 }, { 0, "mode1", 2 }, { 1, "mode2", 0 }, { 1, "mode2", 1 }, { 1, "mode2", 2 }, { 2, "mode3", 0 }, { 2, "mode3", 1 }, { 2, "mode3", 2 }, { 3, "mode4", 0 }, { 3, "mode4", 1 }, { 3, "mode4", 2 } } },
        { "amp.nineties-lead-100", amp::lane::nineties(), 2, { { 0, "output", 0 }, { 0, "output", 1 }, { 1, "output", 0 }, { 1, "output", 1 } } } };
    return list;
}
Set with (std::initializer_list<std::pair<const char*, float>> a, const Mode& m) { Set s (a); s.push_back ({ m.dial, m.value }); return s; }

// How loud a small tone comes out, in dB against the input.
double tone (const EffectDef& d, int channel, const Set& set, double hz, double peak = 0.001)
{
    std::vector<float> x (24000); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / kFs) * std::min (1.0, (double) i / 2400.0)); auto s = set; s.push_back ({ "ripple", 0.0f }); const auto y = through (d, values (d, channel, s), x);
    std::complex<double> z = 0; const size_t whole = (size_t) (std::floor (12000.0 * hz / kFs) * kFs / hz); for (size_t i = 24000 - whole; i < 24000; ++i) z += (double) y[i] * std::polar (2.0 / (double) whole, -2.0 * kPi * hz * (double) i / kFs); return 20.0 * std::log10 (std::abs (z) / peak + 1e-12);
}
double loudestBack (const std::vector<float>& z, double hz)      // of what comes back from above 24 kHz, against all of it
{
    std::vector<double> part (48000); double power = 0.0, most = 0.0;
    for (size_t i = 0; i < part.size(); ++i) { const double t = 2.0 * kPi * (double) i / (double) part.size(); part[i] = z[i + 14400] * (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2.0 * t) - 0.01168 * std::cos (3.0 * t)); power += part[i] * part[i]; }
    for (int n = 25; n < 170; ++n)
    {
        double f = std::fmod (n * hz, kFs); if (f > 0.5 * kFs) f = kFs - f; if (f < 100.0 || f > 20000.0 || std::abs (f - hz * std::round (f / hz)) < 25.0) continue;
        const double w = 2.0 * kPi * f / kFs, k = 2.0 * std::cos (w); double s1 = 0.0, s2 = 0.0; for (const double x : part) { const double s0 = x + k * s1 - s2; s2 = s1; s1 = s0; }
        most = std::max (most, (s1 * s1 + s2 * s2 - k * s1 * s2) * 2.0 * 2.0044 / (double) part.size());
    }
    return 10.0 * std::log10 (std::max (most, 1e-20) / power);
}

void whole (const Registry& all, const Marshall& a)
{
    const std::string id = a.id; const auto* found = all.find (id); check (id + ": is registered", found != nullptr, 1, 1); if (found == nullptr) return; const auto& d = *found;
    for (const auto& p : d.info.params) check (id + ": " + p.id + " has a name", ! p.name.empty() && p.id[0] != '_', 1, 1);
    check (id + ": has a kind", kindOf (id).order < 900, 1, 1); check (id + ": has a cabinet", ! cabinetFor (id).empty() && all.find (cabinetFor (id)) != nullptr, 1, 1);
    const auto phrase = strum (0.4, 0.18), loud = strum (0.4, 0.9), silence = std::vector<float> (phrase.size(), 0.0f);

    std::vector<std::vector<double>> sound;
    for (int c = 0; c < a.channels; ++c)
    {
        const auto name = id + " channel " + std::to_string (c + 1); sound.push_back (bands (through (d, values (d, c, {}), phrase)));
        check (name + ": loudness against the input at half of it, dB", rmsDb (through (d, values (d, c, {}), strum (0.4, 0.09))) + 6.0 - rmsDb (phrase), -8.0, 12.0);
        for (int e = 0; e < c; ++e) check (name + ": apart from channel " + std::to_string (e + 1) + ", dB", apart (sound[(size_t) e], sound.back()), 2.0, 200.0);
    }
    auto sine = std::vector<float> (48000 + 14400); for (size_t i = 0; i < sine.size(); ++i) sine[i] = (float) (0.25 * std::sin (2.0 * kPi * 997.0 * (double) i / kFs));
    for (const auto& m : a.modes) check (id + " " + std::to_string ((int) m.channel + 1) + "/" + m.dial + std::to_string ((int) m.value) + ": the loudest that came back from above 24 kHz, dB", loudestBack (through (d, values (d, (int) m.channel, with ({ { "ripple", 0.0f } }, m)), sine), 997.0), -300.0, -60.0);

    // --- every dial and switch is heard, and those with a number only in the channel of that number
    for (size_t p = 1; p < d.info.params.size(); ++p)
    {
        const auto& s = d.info.params[p]; const bool supply = s.id == "ripple" || s.id == "biasShift" || s.id == "sag"; const auto& in = supply ? loud : s.id == "hum" ? silence : phrase; double most = 0.0; std::vector<double> moved;
        for (int c = 0; c < a.channels; ++c)
        {
            Set awake; if (s.id == "masterTwo") awake = { { "select", 1.0f } }; if (s.id == "select") awake = { { "masterTwo", 8.0f } }; if (s.id == "volume1" && a.channels == 4) awake = { { "mode1", 1.0f } }; if (s.id == "reverbSwitch") awake = { { "reverb1", 7.0f }, { "reverb2", 7.0f }, { "reverb3", 7.0f }, { "reverb4", 7.0f } };
            auto v = values (d, c, awake); std::vector<std::vector<double>> seen { bands (through (d, v, in)) };
            for (float x = s.min; x <= s.max; x += s.choices.empty() && s.unit != Unit::onOff ? s.max - s.min : 1.0f) if (x != v[p]) { auto w = v; w[p] = x; seen.push_back (bands (through (d, w, in))); }
            double m = 0.0; for (size_t i = 0; i < seen.size(); ++i) for (size_t k = 0; k < i; ++k) m = std::max (m, apart (seen[i], seen[k])); most = std::max (most, m); moved.push_back (m);
        }
        check (id + ": " + s.id + " does something, dB", most, supply ? 0.03 : 0.25, 300.0);
        if (std::isdigit ((unsigned char) s.id.back()) != 0) for (int c = 0; c < a.channels; ++c) if (c != s.id.back() - '1') check (id + ": " + s.id + " is silent in channel " + std::to_string (c + 1) + ", dB", moved[(size_t) c], 0.0, 1.0e-6);
    }

    // --- anything at the input, everything turned up; then silence; then as after the first reset(). And at other sample rates
    for (int c = 0; c < a.channels; ++c)
    {
        auto fx = d.create(); fx->prepare (kFs, 240); for (size_t i = 0; i < d.info.params.size(); ++i) { const auto& s = d.info.params[i]; fx->setParameter ((int) i, i == 0 ? (float) c : s.id == "level" || s.id == "hum" || s.id == "ripple" || s.id == "load" ? s.def : s.choices.empty() || s.id.compare (0, 4, "mode") == 0 ? s.max : s.def); } fx->reset();
        std::vector<float> l ((size_t) (1.2 * kFs)), r; unsigned seed = 9; for (size_t i = 0; i < l.size(); ++i) { seed = seed * 1664525u + 1013904223u; const double t = (double) i / kFs; l[i] = t < 0.3 ? ((int) (t * 200.0) % 2 ? 4.0f : -4.0f) : t < 0.6 ? (float) (seed >> 8) / 8388608.0f - 1.0f : t < 0.9 ? 2.0f : 0.0f; } l[700] = std::numeric_limits<float>::infinity(); l[900] = std::numeric_limits<float>::quiet_NaN(); r = l; for (auto& x : r) x *= -0.5f;
        play (*fx, l, r); double top = 0.0; bool finite = true; for (const auto* s : { &l, &r }) for (const float x : *s) { finite = finite && std::isfinite (x); top = std::max (top, (double) std::abs (x)); }
        const auto name = id + " channel " + std::to_string (c + 1); check (name + ": numbers all the way", finite, 1, 1); check (name + ": bounded", top, 0.05, 8.0);
        std::vector<float> still ((size_t) (7.0 * kFs), 0.0f), other = still; play (*fx, still, other); check (name + ": falls quiet, dBFS", rmsDb (still, 6.0), -300.0, -60.0);
        auto x = phrase, y = phrase; for (size_t i = 0; i < d.info.params.size(); ++i) fx->setParameter ((int) i, i == 0 ? (float) c : d.info.params[i].def); fx->reset(); play (*fx, x, y); const auto fresh = through (d, values (d, c, {}), phrase); double off = 0.0; for (size_t i = 0; i < x.size(); ++i) off = std::max (off, (double) std::abs (x[i] - fresh[i])); check (name + ": the same after reset()", off, 0.0, 1.0e-4);
    }
    double at48 = 0.0; for (const double fs : { 48000.0, 44100.0, 88200.0, 96000.0, 192000.0 })
    {
        auto fx = d.create(); fx->prepare (fs, 240); const auto v = values (d, 1, {}); for (size_t i = 0; i < v.size(); ++i) fx->setParameter ((int) i, v[i]); fx->reset(); std::vector<float> l ((size_t) (0.8 * fs)), r; for (size_t i = 0; i < l.size(); ++i) { const double t = (double) i / fs; l[i] = (float) (0.1 * std::exp (-3.0 * t) * (std::sin (2.0 * kPi * 110.0 * t) + std::sin (2.0 * kPi * 440.0 * t))); } r = l; play (*fx, l, r); double s = 0.0; for (const float x : l) s += (double) x * x; const double db = 10.0 * std::log10 (s / (double) l.size()); if (fs == 48000.0) at48 = db; check (id + ": as loud at " + std::to_string ((int) fs) + " Hz, dB", db - at48, -0.6, 0.6);
    }

    // --- the reverb: it rings on, it dies away, at 0 there is none, and each channel has its own
    std::vector<float> knock ((size_t) (4.0 * kFs), 0.0f); for (int i = 0; i < 2400; ++i) knock[(size_t) i] = (float) (0.1 * std::sin (2.0 * kPi * 700.0 * i / kFs) * std::sin (kPi * i / 2400.0));
    for (int c = 0; c < a.channels; ++c)
    {
        const std::string mine = "reverb" + std::to_string (c + 1), name = id + " " + mine; Set none { { mine.c_str(), 0.0f } }, some { { mine.c_str(), 6.0f } }; for (int e = 0; e < a.channels; ++e) if (e != c) none.push_back ({ e == 0 ? "reverb1" : e == 1 ? "reverb2" : e == 2 ? "reverb3" : "reverb4", 8.0f });
        const auto wet = through (d, values (d, c, some), knock), dry = through (d, values (d, c, none), knock); const double hit = rmsDb (wet, 0.0, 0.05), later = rmsDb (wet, 0.3, 0.8), end = rmsDb (wet, 3.0, 3.5);
        check (name + ": half a second later against the note, dB", later - hit, -45.0, -8.0); check (name + ": and without it, though the others are open", rmsDb (dry, 0.3, 0.8) - later, -300.0, -15.0); check (name + ": it dies away, dB in 2.7 s", later - end, 25.0, 300.0);
    }
}

void own (const Registry& all)
{
    // DSL100: the modes, Tone Shift, Deep
    {
        const auto& d = *all.find ("amp.twin-lead-100"); const auto t = [&] (int c, Set s, double hz) { return tone (d, c, s, hz); };
        const double clean = t (0, { { "mode1", 0.0f } }, 400.0), crunch = t (0, { { "mode1", 1.0f } }, 400.0), one = t (1, { { "mode2", 0.0f } }, 400.0), two = t (1, { { "mode2", 1.0f } }, 400.0);
        check ("DSL: Crunch has more gain than Clean, dB", crunch - clean, 15.0, 40.0); check ("DSL: Lead 1 more than Crunch", one - crunch, 3.0, 30.0); check ("DSL: Lead 2 more than Lead 1", two - one, 4.0, 20.0);
        check ("DSL: Clean is hollow in the middle, dB against 3 kHz", t (0, { { "mode1", 0.0f } }, 3000.0) - clean, 12.0, 40.0);
        const double mids = t (0, { { "toneShift", 1.0f }, { "middle", 0.0f } }, 600.0) - t (0, { { "toneShift", 0.0f }, { "middle", 0.0f } }, 600.0); check ("DSL: Tone Shift takes middle away, dB at 600 Hz", mids, -20.0, -3.0);
        const double deep = t (0, { { "deep", 1.0f }, { "load", 1.0f } }, 70.0) - t (0, { { "deep", 0.0f }, { "load", 1.0f } }, 70.0), above = t (0, { { "deep", 1.0f }, { "load", 1.0f } }, 1000.0) - t (0, { { "deep", 0.0f }, { "load", 1.0f } }, 1000.0); check ("DSL: Deep lifts 70 Hz, dB", deep, 3.0, 12.0); check ("DSL: and leaves 1 kHz, dB", above, -1.0, 1.0);
    }
    // JVM410H: every colour has more gain than the one before; Resonance; its reverb rings on over a change of channel. In Clean the volume dial
    // comes in with orange and takes away what the stage in front of it gives: there only the last grid gets more
    {
        const auto& d = *all.find ("amp.quad-lead-100"); const char* modes[] { "mode1", "mode2", "mode3", "mode4" };
        for (int c = 0; c < 4; ++c) { double last = 0.0; for (int m = 0; m < 3; ++m) { const double now = tone (d, c, { { modes[c], (float) m }, { "volume1", 10.0f } }, 600.0, 0.0002); if (m > 0) check (std::string ("JVM: ") + modes[c] + " " + std::to_string (m) + " has more gain than " + std::to_string (m - 1) + ", dB", now - last, c == 0 && m == 1 ? -1.0 : 1.5, 60.0); last = now; } }
        {   // from the jack to the plate in front of the follower, OD2 red, gain all the way up: the designer names 114 dB from his own simulation
            const auto& j = amp::lane::quadLead(); amp::Network n; amp::Network::Options o; o.watch = { j.amp.speaker, j.amp.preampOut, "d.p" }; n.prepare (j.amp, 192000.0, o); std::vector<float> dial; for (int i = 0; i < j.shown; ++i) dial.push_back (std::strcmp (j.amp.knobs[i].id, "channel") == 0 ? 3.0f : std::strcmp (j.amp.knobs[i].id, "mode4") == 0 ? 2.0f : std::strcmp (j.amp.knobs[i].id, "gain4") == 0 ? 10.0f : j.amp.knobs[i].def); dial.resize ((size_t) j.amp.numKnobs); j.derive (dial.data(), dial.data() + j.shown);
            for (int i = 0; i < j.amp.numKnobs; ++i) if (j.amp.knobs[i].choices != nullptr) n.setSwitch (i, (int) dial[(size_t) i]); else n.setPosition (i, dial[(size_t) i] / 10.0); n.refresh(); std::vector<double> rest; check ("JVM: comes to rest", n.solveDc (rest), 1, 1); n.start (rest); std::complex<double> z = 0; for (int i = 0; i < 38400; ++i) { const double w = 2.0 * kPi * i / 192.0; n.step (3.0e-7 * std::sin (w) * std::min (1.0, i / 1920.0)); if (i >= 19200) z += n.voltage (n.node ("d.p")) * std::polar (2.0 / 19200.0, -w); }
            check ("JVM: the most gain of its preamplifier, dB at 1 kHz", 20.0 * std::log10 (std::abs (z) / 3.0e-7), 112.0, 116.5);
        }
        check ("JVM: Resonance lifts 70 Hz, dB", tone (d, 1, { { "resonance", 10.0f }, { "load", 1.0f } }, 70.0) - tone (d, 1, { { "resonance", 0.0f }, { "load", 1.0f } }, 70.0), 3.0, 14.0);
        check ("JVM: Presence lifts 5 kHz, dB", tone (d, 1, { { "presence", 10.0f }, { "load", 1.0f } }, 5000.0) - tone (d, 1, { { "presence", 0.0f }, { "load", 1.0f } }, 5000.0), 2.0, 14.0);
        auto fx = d.create(); fx->prepare (kFs, 240); const auto v = values (d, 1, { { "reverb2", 8.0f }, { "ripple", 0.0f } }); for (size_t i = 0; i < v.size(); ++i) fx->setParameter ((int) i, v[i]); fx->reset(); auto x = strum (0.4, 0.1), y = x; play (*fx, x, y); fx->setParameter (0, 2.0f); fx->setParameter (at (d, "reverb3"), 0.0f); std::vector<float> l (24000, 0.0f), r = l; play (*fx, l, r); check ("JVM: the room rings on when the channel changes, dB against the note", rmsDb (l, 0.1, 0.4) - rmsDb (x), -60.0, -10.0);
    }
    // JCM900: the bridge holds channel B near two volts, the diodes hold channel A near three, and triodes are weaker
    {
        const auto& d = amp::lane::nineties(); for (int c = 0; c < 2; ++c)
        {
            amp::Network n; amp::Network::Options o; o.watch = { d.amp.speaker, d.amp.preampOut, "h", "o4", "o4n" }; n.prepare (d.amp, 192000.0, o); std::vector<float> dial; for (int i = 0; i < d.shown; ++i) dial.push_back (d.amp.knobs[i].def); dial.resize ((size_t) d.amp.numKnobs); dial[0] = (float) c; dial[1] = 0.0f; dial[2] = 8.0f; if (c == 0) dial[1] = 9.0f; d.derive (dial.data(), dial.data() + d.shown);
            for (int i = 0; i < d.amp.numKnobs; ++i) if (d.amp.knobs[i].choices != nullptr) n.setSwitch (i, (int) dial[(size_t) i]); else n.setPosition (i, dial[(size_t) i] / 10.0); n.refresh(); std::vector<double> rest; check ("900: comes to rest", n.solveDc (rest), 1, 1); n.start (rest);
            double up = 0.0, down = 0.0; for (int i = 0; i < 19200; ++i) { n.step (0.2 * std::sin (2.0 * kPi * 500.0 * i / 192000.0)); const double v = c == 1 ? n.voltage (n.node ("h")) : n.voltage (n.node ("o4")) - n.voltage (n.node ("o4n")); up = std::max (up, v); down = std::min (down, v); } check (c == 1 ? "900: channel B is held at, V" : "900: channel A is held at, V", up, c == 1 ? 1.4 : 2.6, c == 1 ? 2.4 : 3.6); check ("900: and alike below", -down / up, 0.9, 1.1);
        }
        const auto& e = *all.find ("amp.nineties-lead-100"); const auto x = strum (0.4, 0.5); const double both = rmsDb (through (e, values (e, 1, { { "master2", 9.0f } }), x)) - rmsDb (through (e, values (e, 1, { { "master2", 9.0f }, { "output", 1.0f } }), x)); check ("900: Low gives less than High, dB", both, 1.5, 7.0);
    }
}
} // namespace

int main (int argc, char** argv)
{
#if defined (_M_X64) || defined (__x86_64__)
    _mm_setcsr (_mm_getcsr() | 0x8040u);
#endif
    Registry all; registerAll (all); if (argc < 2) own (all);
    std::vector<std::thread> crew; for (const auto& a : marshalls()) if (argc < 2 || std::strstr (a.id, argv[1]) != nullptr) crew.emplace_back ([&all, &a]
    {
#if defined (_M_X64) || defined (__x86_64__)
        _mm_setcsr (_mm_getcsr() | 0x8040u);
#endif
        whole (all, a);
    });
    for (auto& t : crew) t.join();
    std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
