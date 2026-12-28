// The Marshalls TSL100, JMP-1, Major, Vintage Modern 2466 and Valvestate 8100 (LaneTripleLead.cpp, LaneRackFour.cpp, LaneMajor.cpp, LaneTwoRange.cpp,
// LaneHybrid.cpp): what their own parts have to do. The checks that hold for every amplifier are in LaneAmpTest.cpp. None of the originals was at hand.
#define main laneAmpMain
#include "LaneAmpTest.cpp"
#undef main

#include <complex>

namespace
{
// How loud a small tone comes out, in dB against the input.
double tone (const EffectDef& d, int channel, Set set, double hz, double peak = 0.001)
{
    set.push_back ({ "ripple", 0.0f }); std::vector<float> x (24000); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2.0 * kPi * hz * (double) i / kFs) * std::min (1.0, (double) i / 2400.0)); const auto y = through (d, values (d, channel, set), x);
    std::complex<double> z = 0; const size_t whole = (size_t) (std::floor (12000.0 * hz / kFs) * kFs / hz); for (size_t i = 24000 - whole; i < 24000; ++i) z += (double) y[i] * std::polar (2.0 / (double) whole, -2.0 * kPi * hz * (double) i / kFs); return 20.0 * std::log10 (std::abs (z) / peak + 1e-12);
}
// The circuit by itself: the largest volts at some of its nodes for a tone at the jack, or the amperes of a tube at rest.
struct Bench
{
    const amp::lane::LaneData& d; amp::Network n; std::vector<double> rest;
    Bench (const amp::lane::LaneData& data, const Set& set, std::vector<std::string> watch, double ohms = 16.0, bool speaker = true) : d (data)
    {
        amp::Network::Options o; o.watch = { d.amp.speaker, d.amp.preampOut }; for (auto& w : watch) o.watch.push_back (w); if (speaker) { o.speakerOhm = ohms; o.speakerParameter = d.shown - 1; o.fluxLimit = 0.1; } n.prepare (d.amp, 192000.0, o);
        std::vector<float> front, inner ((size_t) (d.amp.numKnobs - d.shown)); for (int i = 0; i < d.shown; ++i) { float v = d.amp.knobs[i].def; for (const auto& [k, x] : set) if (std::strcmp (k, d.amp.knobs[i].id) == 0) v = x; front.push_back (v); }
        d.derive (front.data(), inner.data()); const auto put = [&] (int i, float v) { if (d.amp.knobs[i].choices != nullptr) n.setSwitch (i, (int) v); else { const auto* r = d.ranges != nullptr && i < d.shown && d.ranges[i][1] > d.ranges[i][0] ? d.ranges[i] : nullptr; n.setPosition (i, r != nullptr ? (v - r[0]) / (r[1] - r[0]) : v / 10.0); } };
        for (int i = 0; i < d.shown; ++i) put (i, front[(size_t) i]); for (size_t i = 0; i < inner.size(); ++i) put (d.shown + (int) i, inner[i]); n.setIdleCurrent (1.0); n.refresh(); check (std::string (d.amp.id) + ": comes to rest", n.solveDc (rest), 1, 1);
    }
    double peak (const char* node, double volts, double hz) { n.start (rest); const int at = n.node (node); double low = 1e9, high = -1e9; for (int i = 0; i < 19200; ++i) { n.step (volts * std::sin (2.0 * kPi * hz * i / 192000.0)); if (i > 9600) { const double v = n.voltage (at); low = std::min (low, v); high = std::max (high, v); } } return 0.5 * (high - low); }
};

void own (const Registry& all)
{
    {   // TSL100
        const auto& d = *all.find ("amp.triple-lead-100"); const double clean = tone (d, 0, {}, 400.0), crunch = tone (d, 1, {}, 400.0), lead = tone (d, 2, { { "gain3", 5.5f }, { "volume3", 4.5f } }, 400.0);
        check ("TSL: Crunch has more gain than Clean, dB", crunch - clean, 10.0, 50.0); check ("TSL: Lead has more than Crunch", lead - crunch, 6.0, 30.0);
        check ("TSL: Mid Boost lifts the middle of Clean, dB at 400 Hz", tone (d, 0, { { "midBoost", 1.0f } }, 400.0) - clean, 5.0, 25.0);
        for (int c = 1; c < 3; ++c) { const char* m = c == 1 ? "middle2" : "middle3"; const char* s = c == 1 ? "toneShift2" : "toneShift3"; check ("TSL: Tone Shift hollows channel " + std::to_string (c + 1) + ", dB at 600 Hz", tone (d, c, { { s, 1.0f }, { m, 0.0f } }, 600.0) - tone (d, c, { { s, 0.0f }, { m, 0.0f } }, 600.0), -20.0, -2.0); }
        check ("TSL: Deep lifts 70 Hz of Lead, dB", tone (d, 2, { { "deep2", 1.0f }, { "load", 1.0f } }, 70.0) - tone (d, 2, { { "load", 1.0f } }, 70.0), 3.0, 14.0); check ("TSL: and of Clean, where it is never quite off", tone (d, 0, { { "deep1", 1.0f }, { "load", 1.0f } }, 70.0) - tone (d, 0, { { "load", 1.0f } }, 70.0), 1.5, 10.0);
        const auto watts = [] (float vpr) { Bench b (amp::lane::tripleLead(), { { "channel", 0.0f }, { "gain1", 8.0f }, { "middle1", 10.0f }, { "volume1", 10.0f }, { "vpr", vpr }, { "load", 1.0f } }, {}); const double v = b.peak ("spk", 0.6, 400.0); return v * v / 32.0; };
        const double full = watts (0.0f), less = watts (1.0f); check ("TSL: watts at the peaks at full tilt, the supply held", full, 90.0, 230.0); check ("TSL: V.P.R. leaves less of them", less / full, 0.2, 0.65);        // the handbook says 25 W of 100 to 120
        const auto small = [&] (float vpr) { return tone (d, 0, { { "vpr", vpr } }, 400.0); }; check ("TSL: V.P.R. takes from soft notes, dB", small (1.0f) - small (0.0f), -13.0, -4.0);
    }
    {   // JMP-1
        const auto& d = *all.find ("amp.rack-four");
        for (int c = 0; c < 2; ++c) { Bench b (amp::lane::rackFour(), { { "channel", (float) c }, { "gain", 20.0f } }, { "d", "h", "b" }, 8.0, false); check ("JMP-1: the bridge holds the first grid near two volts", b.peak ("d", 0.3, 500.0), 1.6, 2.6); if (c == 0) check ("JMP-1: the switch lets no more pass than its supply", b.peak ("h", 0.3, 500.0), 5.0, 6.8); }
        for (const auto& [dial, hz] : { std::pair<const char*, double> { "bass", 120.0 }, { "middle", 780.0 }, { "treble", 5000.0 }, { "presence", 3500.0 } }) { const double none = tone (d, 2, { { dial, 0.0f } }, hz), up = tone (d, 2, { { dial, 6.0f } }, hz) - none, down = tone (d, 2, { { dial, -6.0f } }, hz) - none; check (std::string ("JMP-1: ") + dial + " up, dB", up, 3.0, 16.0); check (std::string ("JMP-1: ") + dial + " down takes what up gives", up + down, -1.5, 1.5); }
        check ("JMP-1: Clean 2 is brighter than Clean 1, dB", tone (d, 3, {}, 4000.0) - tone (d, 3, {}, 150.0) - tone (d, 2, {}, 4000.0) + tone (d, 2, {}, 150.0), 3.0, 14.0);
        for (int c = 0; c < 4; ++c) check ("JMP-1: Bass Shift lifts the bass of channel " + std::to_string (c + 1) + " against its middle, dB", tone (d, c, { { "gain", 3.0f }, { "bassShift", 1.0f } }, c < 2 ? 200.0 : 60.0) - tone (d, c, { { "gain", 3.0f } }, c < 2 ? 200.0 : 60.0) - tone (d, c, { { "gain", 3.0f }, { "bassShift", 1.0f } }, 1500.0) + tone (d, c, { { "gain", 3.0f } }, 1500.0), c < 2 ? 3.0 : -12.0, c < 2 ? 14.0 : 12.0);
        const auto filter = [&] (double hz) { return tone (d, 2, { { "output", 1.0f } }, hz) - tone (d, 2, {}, hz); }; const double mid = filter (500.0); check ("JMP-1: the loudspeaker filter has a bump at 126 Hz, dB", filter (126.0) - mid, 2.0, 7.0); check ("JMP-1: lifts 3 kHz", filter (3000.0) - mid, 1.0, 7.0); check ("JMP-1: and ends at 5 kHz", filter (10000.0) - mid, -60.0, -18.0);
        check ("JMP-1: its dials have the ranges of the display", d.info.params[1].max == 20.0f && d.info.params[2].max == 20.0f && d.info.params[3].min == -6.0f && d.info.params[6].max == 6.0f, 1, 1);
    }
    {   // Major
        const auto& d = *all.find ("amp.london-200"); Bench b (amp::lane::london200(), { { "volumeI", 10.0f }, { "volumeII", 0.0f }, { "middle", 10.0f }, { "load", 1.0f } }, { "OUT.s1", "OUT.p1", "k3" }); const double v = b.peak ("spk", 0.5, 400.0); check ("Major: watts at full tilt", v * v / 32.0, 190.0, 420.0);
        check ("Major: the screens follow the plates by 43 of 100", b.peak ("OUT.s1", 0.02, 400.0) / b.peak ("OUT.p1", 0.02, 400.0), 0.40, 0.45); check ("Major: 600 V at the plates", b.rest[(size_t) b.n.node ("OUT.p1")], 570.0, 610.0); check ("Major: a KT88 idles below its 42 W, W", 0.5 * b.n.plateCurrent ("OUT.V1", b.rest) * 600.0, 15.0, 40.0);
        check ("Major: Presence takes the feedback away from the treble, dB at 4 kHz", tone (d, 0, { { "presence", 10.0f }, { "load", 1.0f } }, 4000.0) - tone (d, 0, { { "presence", 0.0f }, { "load", 1.0f } }, 4000.0), 5.0, 25.0);
    }
    {   // Vintage Modern
        const auto& d = *all.find ("amp.two-range-100"); Bench b (amp::lane::twoRange(), {}, {}); check ("2466: 80 mA for two tubes, as printed", 1000.0 * b.n.plateCurrent ("OUT.V1", b.rest), 72.0, 90.0);
        const Set bodyOnly { { "volumeDetail", 0.0f } }, detailOnly { { "volumeBody", 0.0f } }; check ("2466: Body is the bass, Detail the treble, dB", (tone (d, 0, bodyOnly, 90.0) - tone (d, 0, bodyOnly, 2500.0)) - (tone (d, 0, detailOnly, 90.0) - tone (d, 0, detailOnly, 2500.0)), 20.0, 80.0);
        check ("2466: Mid Boost lifts Body at 500 Hz, dB", tone (d, 0, { { "volumeDetail", 0.0f }, { "midBoost", 1.0f } }, 500.0) - tone (d, 0, bodyOnly, 500.0), 5.0, 20.0); check ("2466: High has more gain than Low, dB", tone (d, 1, {}, 700.0, 0.0002) - tone (d, 0, {}, 700.0, 0.0002), 15.0, 45.0);
        // a burst, and what is there half a second later: louder and darker with the dial
        const auto late = [&] (float dial, double hz) { std::vector<float> x (48000, 0.0f); for (int i = 0; i < 4800; ++i) x[(size_t) i] = (float) (0.01 * std::sin (2.0 * kPi * hz * i / kFs) * std::sin (kPi * i / 4800.0)); return rmsDb (through (d, values (d, 0, { { "reverb", dial }, { "ripple", 0.0f } }), x), 0.3, 0.8); };
        check ("2466: the dial opens the reverb, dB from 3 to 9 at 400 Hz", late (9.0f, 400.0) - late (3.0f, 400.0), 7.0, 10.5); check ("2466: and it gets darker with it, dB at 4 kHz", late (9.0f, 4000.0) - late (3.0f, 4000.0), -1.0, 6.0);
    }
    {   // Valvestate
        const auto& d = *all.find ("amp.hybrid-100"); const auto& h = amp::lane::hybrid(); { Bench b (h, { { "channel", 1.0f }, { "gain2", 20.0f }, { "overdrive", 1.0f } }, { "d", "b" }, 4.0); check ("8100: two diodes hold the boost channel near 1.7 V", b.peak ("d", 0.2, 500.0), 1.4, 2.1); }
        { Bench b (h, { { "channel", 0.0f }, { "crunch", 1.0f }, { "gain1", 10.0f } }, { "b" }, 4.0); check ("8100: and Crunch", b.peak ("b", 0.2, 500.0), 1.4, 2.2); }
        {   // 58 times behind 15.8 ohm: into 4 ohm 4.94 k / (4 + 15.8)
            Bench b (h, { { "channel", 0.0f }, { "master", 1.0f }, { "load", 1.0f } }, { "pc", "po" }, 4.0); const double in = b.peak ("pc", 0.002, 1000.0), y = b.peak ("spk", 0.002, 1000.0); check ("8100: the power section into 4 ohm, times", y / in, 9.5, 14.5);
        }
        { Bench b (h, { { "channel", 0.0f }, { "gain1", 8.0f }, { "master", 10.0f }, { "load", 1.0f } }, {}, 4.0); const double v = b.peak ("spk", 0.8, 400.0); check ("8100: watts into 4 ohm just before it clips", 0.125 * std::min (v, 28.3) * std::min (v, 28.3), 85.0, 125.0); }
        const auto shape = [&] (float dial, double hz) { return tone (d, 1, { { "gain2", 5.0f }, { "contour", dial }, { "load", 1.0f } }, hz); }; check ("8100: Contour high hollows 700 Hz against 4 kHz, dB", shape (10.0f, 700.0) - shape (10.0f, 4000.0) - shape (0.0f, 700.0) + shape (0.0f, 4000.0), -40.0, -8.0);
        check ("8100: OD2 has more gain than OD1, dB", tone (d, 1, { { "overdrive", 1.0f } }, 700.0, 0.0002) - tone (d, 1, {}, 700.0, 0.0002), 10.0, 24.0); check ("8100: the boost gain goes to 20", d.info.params[6].max, 20, 20);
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
