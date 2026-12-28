// Blocks 95 to 110 without signal, beyond AmpTestThreeRest: plate and cathode voltage of
// every stage, and where it clips. Each tube is held at two grid voltages with the rest of
// the amplifier around it: far below cut-off the plate rises to its supply, with the grid
// at the cathode it falls to where the load line ends. Then the output stage: what its tubes
// burn at rest, against what they may.
#include "AmpTestMoreDData.h"

int main()
{
    using namespace amptest;
    using namespace amptest::more;
    FlushDenormals quiet;
    for (int i = kFirst; i < kLast; ++i)
    {
        const auto& b = blockAt (i);
        double worst = 0.0, worstClip = 0.0; std::string where = "-", whereClip = "-"; int stages = 0;
        Rig rig (b);
        rig.settle();
        const auto at = [] (Rig& r, const char* node) { return std::strcmp (node, "0") == 0 ? 0.0 : r.dc[(size_t) r.net.node (node)]; };
        each (clips, b.id, [&] (const Clip& c)
        {
            ++stages;
            for (const auto& [node, want] : { std::pair<const char*, double> { c.plate, c.plateV }, { c.cathode, c.cathodeV } })
            {
                const double e = std::abs (at (rig, node) - want) / std::max (std::abs (want), 0.5);
                if (! (e <= worst)) { worst = e; where = std::string (c.tube) + " " + node; }
            }
            if (c.up <= 0.0) return;
            const double feed = at (rig, c.feed), cathode = at (rig, c.cathode), plate = at (rig, c.plate);
            for (const bool cut : { true, false })
            {
                Changed held (b);
                // A follower whose grid hangs on this plate would hold it down: taken out, as the
                // figures of the specification are those of the stage alone.
                for (auto& p : held.parts) if (p.kind == mr::amp::Kind::triode && std::strcmp (p.ref, c.tube) != 0 && std::strcmp (p.nodes[1], c.plate) == 0) p.value *= 1.0e-6;
                held.parts.push_back (mr::amp::V ("TEST.k", c.cathode, cathode));
                held.parts.push_back (mr::amp::V ("TEST.g", c.grid, cathode - (cut ? 40.0 : 0.0)));
                held.parts.push_back (mr::amp::V ("TEST.b", c.feed, feed));
                held.data.parts = held.parts.data(); held.data.numParts = (int) held.parts.size();
                Rig one (held.data);
                double got = NAN;
                if (one.settle()) got = cut ? at (one, c.plate) - plate : plate - at (one, c.plate);
                const double want = cut ? c.up : c.down, e = std::abs (got - want) / want;
                if (! (e <= worstClip)) { worstClip = e; whereClip = std::string (c.tube) + (cut ? " cut off" : " at zero grid voltage"); }
            }
        });
        between (std::string (b.id) + ": plates and cathodes of " + std::to_string (stages) + " stages (" + where + ")", worst, 0, 0.02);
        between (std::string (b.id) + ": swing to both ends of the load line (" + whereClip + ")", worstClip, 0, 0.02);
    }
    return finish();
}
