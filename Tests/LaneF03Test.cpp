// Fender Hot Rod Deluxe, Peavey 6505+, Randall RG80 and RG100 of 1997 (LaneHotRod.cpp, LaneBlockTwo.cpp, LaneColdSteel.cpp), the Triple
// Rectifier in LaneThree.cpp and the Roland JC-40 (TwoTen.cpp): what their own parts have to do, against the figures printed on the drawings and in the
// manuals. The checks that hold for every amplifier are in LaneAmpTest.cpp.
#define main laneAmpMain
#include "LaneAmpTest.cpp"
#undef main
#include "../Source/dsp/effects/amp/TwoTen.h"

#include <complex>

namespace
{
double db (double x) { return 20.0 * std::log10 (std::abs (x) + 1.0e-12); }
// How loud a small tone comes out on the left or the right, in dB against the input.
double tone (const EffectDef& d, Set set, double hz, double peak = 0.001, bool right = false)
{
    set.push_back ({ "ripple", 0.0f }); std::vector<float> v; for (const auto& p : d.info.params) v.push_back (p.def); for (const auto& [n, x] : set) if (const int i = at (d, n); i >= 0) v[(size_t) i] = x;
    std::vector<float> l (24000); for (size_t i = 0; i < l.size(); ++i) l[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / kFs) * std::min (1.0, (double) i / 2400.0)); auto r = l;
    auto fx = d.create(); fx->prepare (kFs, 240); for (size_t i = 0; i < v.size(); ++i) fx->setParameter ((int) i, v[i]); fx->reset(); play (*fx, l, r); const auto& y = right ? r : l;
    std::complex<double> z = 0; const size_t whole = (size_t) (std::floor (12000.0 * hz / kFs) * kFs / hz); for (size_t i = 24000 - whole; i < 24000; ++i) z += (double) y[i] * std::polar (2.0 / (double) whole, -2.0 * kPi * hz * (double) i / kFs); return db (std::abs (z) / peak);
}
// The circuit by itself with its dials at a part of their way: volts at its nodes for a tone at the jack.
struct Bench
{
    const amp::lane::LaneData& d; amp::Network n; std::vector<double> rest;
    Bench (const amp::lane::LaneData& data, const Set& set, std::vector<std::string> watch, double ohms) : d (data)
    {
        amp::Network::Options o; o.watch = { d.amp.speaker, d.amp.preampOut }; for (auto& w : watch) o.watch.push_back (w); o.speakerOhm = ohms; o.speakerParameter = d.shown - 1; o.fluxLimit = 0.2; n.prepare (d.amp, 192000.0, o);
        std::vector<float> front, inner ((size_t) (d.amp.numKnobs - d.shown)); for (int i = 0; i < d.shown; ++i) { float v = tenth (i, d.amp.knobs[i].def); for (const auto& [k, x] : set) if (std::strcmp (k, d.amp.knobs[i].id) == 0) v = x; front.push_back (v); }
        std::vector<float> shownAs = front; for (int i = 0; i < d.shown; ++i) if (ranged (i)) shownAs[(size_t) i] = d.ranges[i][0] + front[(size_t) i] * 0.1f * (d.ranges[i][1] - d.ranges[i][0]);
        d.derive (shownAs.data(), inner.data()); const auto put = [&] (int i, float v) { if (d.amp.knobs[i].choices != nullptr) n.setSwitch (i, (int) v); else n.setPosition (i, v / 10.0); };
        for (int i = 0; i < d.shown; ++i) put (i, front[(size_t) i]); for (size_t i = 0; i < inner.size(); ++i) put (d.shown + (int) i, inner[i]); n.setIdleCurrent (1.0); n.refresh(); check (std::string (d.amp.id) + ": comes to rest", n.solveDc (rest), 1, 1);
    }
    bool ranged (int i) const { return d.ranges != nullptr && d.ranges[i][1] > d.ranges[i][0]; }
    float tenth (int i, float v) const { return ranged (i) ? 10.0f * (v - d.ranges[i][0]) / (d.ranges[i][1] - d.ranges[i][0]) : v; }
    double peak (const char* node, double volts, double hz) { n.start (rest); const int at = n.node (node); double low = 1e9, high = -1e9; for (int i = 0; i < 38400; ++i) { n.step (volts * std::sin (2.0 * kPi * hz * i / 192000.0)); if (i > 19200) { const double v = n.voltage (at); low = std::min (low, v); high = std::max (high, v); } } return 0.5 * (high - low); }
    double idle() const { return 1000.0 * n.plateCurrent ("OUT.V1", rest); }
};

void own (const Registry& all)
{
    {   // Hot Rod Deluxe: 4 mV at 1 kHz, Drive, every dial in the middle, reverb and presence down (notes 4 and 8 of the drawing)
        const Set half { { "channel", 1.0f }, { "volume", 5 }, { "drive", 5 }, { "treble", 5 }, { "bass", 5 }, { "middle", 5 }, { "master", 5 }, { "reverb", 0 }, { "presence", 0 }, { "load", 1 } }; const double in = 0.004 * std::sqrt (2.0);
        Bench b (amp::lane::hotRod(), half, { "a.p", "w", "b.p", "g3", "c.p", "g4", "d.p", "p", "m", "PI.a", "PI.b", "OUT.p1" }, 8.0);
        for (const auto& [name, node, printed] : { std::tuple<const char*, const char*, double> { "TP2", "a.p", 0.180 }, { "TP4", "w", 0.013 }, { "TP5", "b.p", 0.252 }, { "TP7", "g3", 0.033 }, { "TP8", "c.p", 0.850 }, { "TP10", "g4", 0.580 }, { "TP11", "d.p", 13.3 }, { "TP13", "p", 1.20 }, { "TP23", "m", 0.744 }, { "TP24", "PI.a", 11.5 }, { "TP25", "PI.b", 11.5 }, { "TP27", "OUT.p1", 66.5 }, { "TP29", "spk", 5.34 } })
            check (std::string ("HRD: volts at ") + name + ", dB against the drawing", db (b.peak (node, in, 1000.0) / std::sqrt (2.0) / printed), -2.0, 4.0);
        check ("HRD: a tube idles at 30 mA", b.idle(), 26, 34); auto red = half; red[0].second = 2.0f; Bench m (amp::lane::hotRod(), red, {}, 8.0); check ("HRD: More Drive adds 12.7 dB", db (m.peak ("p", 1.0e-5, 1000.0) / b.peak ("p", 1.0e-5, 1000.0)), 11.5, 14.0);
        const auto& d = *all.find ("amp.road-combo-40"); const auto lit = [&] (double hz) { return tone (d, { { "bright", 1.0f } }, hz) - tone (d, {}, hz); }; check ("HRD: Bright lifts 4 kHz of Normal", lit (4000.0), 3.0, 8.0); check ("HRD: and not 100 Hz", lit (100.0), -0.5, 0.5); check ("HRD: and not Drive", tone (d, { { "channel", 1.0f }, { "bright", 1.0f } }, 4000.0) - tone (d, { { "channel", 1.0f } }, 4000.0), -0.01, 0.01);
        check ("HRD: its dials go from 1 to 12", d.info.params[2].min == 1.0f && d.info.params[2].max == 12.0f && d.info.params[8].max == 12.0f, 1, 1);
    }
    {   // 6505+: handbook, page 7
        const auto& d = *all.find ("amp.block-letter-two"); const Set r { { "channel", 0.0f } }, l { { "channel", 1.0f } }; const auto with = [] (Set s, std::initializer_list<std::pair<const char*, float>> more) { for (const auto& m : more) s.push_back (m); return s; };
        check ("6505+: how much more gain Crunch has with the dial at its end, dB (the handbook: 24 dB less at the input)", tone (d, with (r, { { "crunch", 1.0f }, { "gain1", 10.0f } }), 1000.0, 1e-4) - tone (d, with (r, { { "gain1", 10.0f } }), 1000.0, 1e-4), 20.0, 34.0);
        const auto bright = [&] (double hz) { return tone (d, with (r, { { "bright", 1.0f } }), hz) - tone (d, r, hz); }; check ("6505+: Bright gives 6 dB at 2 kHz", bright (2000.0), 2.5, 7.5); check ("6505+: and nothing at 100 Hz", bright (100.0), -0.5, 0.5);
        for (int c = 0; c < 2; ++c) { const char* p = c == 0 ? "presence1" : "presence2"; const char* q = c == 0 ? "resonance1" : "resonance2"; const auto s = c == 0 ? r : l; check (std::string ("6505+: ") + p + " gives about 10 dB at 2 kHz", tone (d, with (s, { { p, 10.0f }, { "load", 1.0f } }), 2000.0, 1e-4) - tone (d, with (s, { { p, 0.0f }, { "load", 1.0f } }), 2000.0, 1e-4), 5.0, 14.0); check (std::string ("6505+: ") + q + " gives about 10 dB at the cabinet's resonance", tone (d, with (s, { { q, 10.0f } }), 90.0, 1e-4) - tone (d, with (s, { { q, 0.0f } }), 90.0, 1e-4), 6.0, 20.0); }
        check ("6505+: Lead is darker while Crunch is out, dB at 5 kHz", tone (d, l, 5000.0, 1e-4) - tone (d, with (l, { { "crunch", 1.0f } }), 5000.0, 1e-4), -6.0, -1.0);
        Bench b (amp::lane::blockTwo(), { { "channel", 0.0f }, { "gain1", 5.0f }, { "post1", 8.0f }, { "load", 1 } }, {}, 8.0); const double v = b.peak ("spk", 0.3, 400.0); check ("6505+: watts at the peaks at full tilt, the supply held", v * v / 16.0, 110.0, 230.0);
    }
    {   // Randall
        Bench r (amp::lane::coldSteel(), { { "channel", 1.0f }, { "gain2", 10.0f }, { "load", 1 } }, { "m", "d2", "g2", "s2", "po" }, 8.0); check ("RG100: two zeners of 3.9 V hold the red channel", r.peak ("m", 0.2, 500.0), 4.2, 4.9); check ("RG100: a drain stays between ground and 24 V", r.peak ("d2", 0.5, 500.0), 5.0, 12.0);
        const auto& d = *all.find ("amp.cold-steel-100"); const Set g { { "channel", 0.0f }, { "treble", 5.0f } }; const auto lift = [&] (double hz) { auto s = g; s.push_back ({ "load", 1.0f }); return tone (d, g, hz) - tone (d, s, hz); };
        check ("RG100: the current is what it holds, so the loudspeaker's resonance comes out in full, dB", lift (90.0) - lift (400.0), 10.0, 20.0); check ("RG100: and its coil, dB at 8 kHz", lift (8000.0) - lift (400.0), 5.0, 14.0);
        { auto s = g; s.push_back ({ "ohms", 0.0f }); check ("RG100: the switch for 2 to 4 ohm takes gain, dB", tone (d, s, 400.0) - tone (d, g, 400.0), -6.5, -4.5); }
        Bench w (amp::lane::coldSteel(), { { "channel", 1.0f }, { "master2", 10.0f }, { "load", 1 } }, {}, 8.0); const double v = w.peak ("spk", 0.1, 500.0); check ("RG100: watts into 8 ohm at the rails", v * v / 16.0, 95.0, 125.0);
    }
    {   // Triple Rectifier: six tubes where the Dual has four
        const auto watts = [] (float h) { Bench b (amp::lane::three(), { { "channel", 0.0f }, { "gain1", 8.0f }, { "master1", 10.0f }, { "head", h }, { "load", 1 } }, {}, 8.0); const double v = b.peak ("spk", 0.5, 400.0); return v * v / 16.0; }; const double two = watts (0.0f), three = watts (1.0f); check ("Rectifier: watts of the Dual at the peaks", two, 95.0, 220.0); check ("Rectifier: the Triple has more", three / two, 1.08, 1.7);
    }
    {   // JC-40: service notes, pages 17 and 24 to 27; manual, pages 4 and 5
        using namespace amp::ten; const auto& d = *all.find ("amp.two-ten-40"); const Set dry { { "chorus", 1.0f }, { "reverb", 0.0f } };
        check ("JC-40: Phones give 4 dB less of a side to the other ear at 1 kHz", db (phones (1000.0, false) / phones (1000.0, true)), 3.0, 5.0); check ("JC-40: Line Out has fallen at 8 kHz, dB against 400 Hz", db (lineOut (8000.0) / lineOut (400.0)), -30.0, -8.0); check ("JC-40: the hollow at 219 Hz", db (lineOut (219.0) / lineOut (60.0)), -4.5, -1.0);
        for (const double hz : { 100.0, 400.0, 2000.0, 6000.0 }) { auto s = dry; s.push_back ({ "output", 1.0f }); check ("JC-40: Line Out follows the drawing at " + std::to_string ((int) hz) + " Hz", tone (d, s, hz) - tone (d, dry, hz) - db (lineOut (hz)) + db (intoLoudspeaker (hz)) - (tone (d, s, 1000.0) - tone (d, dry, 1000.0) - db (lineOut (1000.0)) + db (intoLoudspeaker (1000.0))), -1.0, 1.0); }
        auto run = [&] (const Set& set, std::vector<float> l, std::vector<float> r) { std::vector<float> v; for (const auto& p : d.info.params) v.push_back (p.def); for (const auto& [n, x] : set) v[(size_t) at (d, n)] = x; auto fx = d.create(); fx->prepare (kFs, 240); for (size_t i = 0; i < v.size(); ++i) fx->setParameter ((int) i, v[i]); fx->reset(); play (*fx, l, r); return std::make_pair (l, r); };
        const auto x = strum (0.6, 0.1); const std::vector<float> none (x.size(), 0.0f); const auto off = run (dry, x, x), wide = run ({ { "chorus", 3.0f }, { "reverb", 0.0f } }, x, x); check ("JC-40: Off is the same on both sides", off.first == off.second, 1, 1); check ("JC-40: with the chorus the left side stays plain", wide.first == off.first, 1, 1); check ("JC-40: and the right one does not", wide.second == off.second, 0, 0);
        check ("JC-40: Speed and Depth do nothing at Fixed", run ({ { "chorus", 3.0f }, { "speed", 9.0f }, { "depth", 9.0f } }, x, x) == run ({ { "chorus", 3.0f } }, x, x), 1, 1); check ("JC-40: they do at Manual", run ({ { "chorus", 2.0f }, { "speed", 9.0f } }, x, x) == run ({ { "chorus", 2.0f } }, x, x), 0, 0);
        check ("JC-40: what comes in on the left stays there, dB", rmsDb (run (dry, x, none).second), -400.0, -120.0);
        // clean is clean: harmonics of 200 Hz at a loud guitar's level
        { std::vector<float> s (24000); for (size_t i = 0; i < s.size(); ++i) s[i] = (float) (0.125 * std::sin (2.0 * kPi * 200.0 * (double) i / kFs)); const auto y = run (dry, s, s).first; double h[10] {}; for (int n = 1; n < 10; ++n) { std::complex<double> z = 0; for (size_t i = 12000; i < 24000; ++i) z += (double) y[i] * std::polar (1.0, -2.0 * kPi * 200.0 * n * (double) i / kFs); h[n] = std::norm (z); } double sum = 0; for (int n = 2; n < 10; ++n) sum += h[n]; check ("JC-40: distortion of a clean tone, %", 100.0 * std::sqrt (sum / h[1]), 0.0, 0.3); }
        { const auto loud = run ({ { "chorus", 1.0f }, { "reverb", 0.0f }, { "volume", 10.0f } }, strum (0.6, 0.5), strum (0.6, 0.5)).first; double top = 0; for (const float v : loud) top = std::max (top, (double) std::abs (v)); check ("JC-40: the power amplifiers end at their rails", top, 0.34, 0.52); }
    }
}
} // namespace

int main()
{
#if defined (_M_X64) || defined (__x86_64__)
    _mm_setcsr (_mm_getcsr() | 0x8040u);
#endif
    Registry all; registerAll (all); own (all); std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
