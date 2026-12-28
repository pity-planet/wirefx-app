// Blocks 95 to 110: output stage and supply beyond AmpTestThreeRest and AmpTestThreePower.
// What the output tubes and their screens burn at rest, the ripple on the reservoir, the
// voltage at the loudspeaker where the grids begin to draw current, and with the real supply:
// the power it leaves, how far a loud note pulls it down, and how it comes back.
#include "AmpTestData3.h"
#include "AmpTestMoreDData.h"

int main()
{
    using namespace amptest;
    using namespace amptest::more;
    FlushDenormals quiet;
    for (int i = kFirst; i < kLast; ++i)
    {
        const auto& b = blockAt (i);
        const std::string id = b.id;
        each (part3::outputs, b.id, [&] (const Output& o)
        {
            Rig rig (b, { "OUT.p1", "OUT.s1" });
            rig.settle();
            const auto at = [&] (const char* node) { const int n = rig.net.node (node); return n < 0 ? NAN : rig.dc[(size_t) n]; };
            const double tubes = rig.parallel ("OUT.V1"), amps = rig.net.plateCurrent ("OUT.V1", rig.dc) / tubes, burnt = amps * at ("OUT.p1");
            double most = 0.0;
            for (int p = 0; p < b.numParts; ++p) if (std::strcmp (b.parts[p].ref, "OUT.V1") == 0) most = mr::amp::findTube (b.parts[p].model)->plateWatts;
            between (id + ": a plate at rest, share of its rated watts", burnt / most, 0.45, 0.8);

            // The supply alone, with the current that the amplifier draws at rest.
            std::vector<std::string> names;
            mr::amp::PowerSupply::Point point;
            for (int k = 0; k < 8; ++k) rig.net.step (0.0, true);
            rig.net.supplyCurrents (point.amps.data());
            for (int k = 0; k < rig.net.numSupplies(); ++k) { names.push_back (rig.net.supplyName (k)); point.volts[(size_t) k] = rig.dc[(size_t) rig.net.supplyNode (k)]; }
            point.sourceOhm = b.supply.sourceOhm;
            mr::amp::PowerSupply supply;
            supply.prepare (b, 48000.0, names);
            supply.calibrate (point); supply.use (point); supply.start();
            double lo = 1.0e9, hi = -1.0e9, mean = 0.0, volts[mr::amp::PowerSupply::kMaxNodes];
            for (int k = 0; k < 96000; ++k) { supply.step (point.amps.data(), volts); if (k >= 48000) { lo = std::min (lo, volts[0]); hi = std::max (hi, volts[0]); mean += volts[0] / 48000.0; } }
            std::printf ("      %s: ripple %.2f V, by charge balance %.2f V\n", b.id, hi - lo, o.ripple);
            between (id + ": mean of the first supply node, V", mean, 0.995 * point.volts[0], 1.005 * point.volts[0]);
            // The rectifier refills the reservoir for a part of the period, which the charge
            // balance leaves out: less ripple than that, never more.
            between (id + ": ripple against the charge balance", (hi - lo) / o.ripple, 0.55, 1.15);
        });

        // The same effect without its preamplifier: the input drives the node before the phase
        // inverter, so that nothing but the output stage clips. Power at the loudspeaker as a
        // share of the rated power, up to a tenth of distortion.
        Changed open (b);
        open.parts.push_back (mr::amp::gain ("TEST.in", "in", b.preampOut, 10.0));
        open.data.parts = open.parts.data(); open.data.numParts = (int) open.parts.size();
        mr::Registry alone;
        mr::amp::addBlocks (alone, mr::amp::Table { &open.data, 1 });
        const double trim = std::pow (10.0, b.trimDb / 20.0);
        const auto clean = [&] (double sag, double hz)
        {
            Player q (*alone.all()[0]);
            q.set ("sag", sag); q.set ("load", 1.0);
            double best = 0.0;
            for (double level = -44.0; level <= 6.0; level += 1.0)
            {
                q.reset();
                const auto y = q.play (sine (hz, std::pow (10.0, level / 20.0), 0.4));
                const double one = toneDb (y, 9600, 9600, hz), beside = std::max (toneDb (y, 9600, 9600, 3.0 * hz), toneDb (y, 9600, 9600, 2.0 * hz));
                if (beside > one - 20.0 && best > 0.1) break;
                if (beside < one - 20.0) best = std::max (best, std::pow (10.0, one / 10.0) / (trim * trim));
            }
            return best;
        };
        const double stiff = clean (0.0, 400.0), real = clean (5.0, 400.0);
        std::printf ("      %s: %.0f W up to 10 %% of distortion, %.0f W without sag, rated %.0f W\n", b.id, real * b.ratedWatts, stiff * b.ratedWatts, b.ratedWatts);
        between (id + ": power up to 10 % of distortion against the rating", real, 0.85, 1.45);

        Player p (b.id);
        if (p.effect().numReadouts() == 0) continue;
        // A loud low note, one second, then silence.
        double before = 0.0, least[3] {}, after = 0.0;
        for (int s = 0; s < 3; ++s)
        {
            p.defaults(); p.set ("sag", 5.0 * s); p.set ("ripple", 0.0); p.reset();
            std::vector<float> x = sine (isBass (i) ? 55.0 : 110.0, 0.35, 3.0);
            for (size_t k = 48000; k < x.size(); ++k) x[k] = 0.0f;
            double low = 1.0e9, start = 0.0, end = 0.0;
            p.play (x, [&] (int at) { const double v = p.effect().readout (0); if (at == 2432) start = v; if (at > 9600 && at < 48000) low = std::min (low, v); end = v; });
            least[s] = low; if (s == 1) { before = b.supply.node != nullptr ? start : 0.0; after = end; }
        }
        double rest = 0.0;
        { p.defaults(); p.set ("ripple", 0.0); p.reset(); p.play (std::vector<float> (24000, 0.0f), [&] (int) { rest = p.effect().readout (0); }); }
        std::printf ("      %s: %.0f V at rest, under a loud note %.0f V, %.0f V, %.0f V with Sag 0, 5, 10\n", b.id, rest, least[0], least[1], least[2]);
        between (id + ": Sag at 0, the supply stands, share of its voltage", least[0] / rest, 0.985, 1.01);
        between (id + ": Sag at 5 pulls it down, share", least[1] / rest, 0.6, 0.985);
        between (id + ": Sag at 10 further than at 5, share", least[2] / least[1], 0.7, 0.995);
        between (id + ": two seconds later it is back, share", after / rest, 0.995, 1.005);
        (void) before;
    }
    return finish();
}
