// The GCB-95 against a real one: its response was measured with a sweep at three places of the treadle and
// published by CCRMA, Stanford (464, 838 and 2252 Hz; Q 9.4, 4.0 and 1.9). The maker prints 350 Hz to 2.2 kHz,
// a published analysis up to 18 dB of gain at the peak.
#include "FilterTestTools.h"

using namespace filtertest;

int main()
{
    Subject u ("filter.wah-buffered"); u.set ("level", 0.0);
    struct Place { const char* name; double position, hz, q; std::vector<std::pair<double, double>> skirt; double room; };
    // skirt: Hz and dB against the peak, read from the published curves.
    const Place places[] { { "heel", 0, 464, 9.4, { { 955, -22.0 }, { 1592, -28.4 }, { 2228, -31.8 } }, 3.0 },
                           { "middle", 5, 838, 4.0, { { 318, -19.0 }, { 1592, -14.8 }, { 2228, -19.5 } }, 3.5 },
                           { "toe", 10, 2252, 1.9, { { 637, -16.8 }, { 955, -13.0 }, { 1273, -9.0 } }, 2.0 } };
    double last = 0.0;
    for (const auto& p : places)
    {
        u.set ("position", p.position); const Response r (u); const auto top = r.peak (300.0, 3200.0); const std::string at = std::string (p.name) + ": ";
        share (at + "peak, Hz", top.hz, p.hz, 5.0);
        near (at + "height, dB (published: up to 18)", top.db, 18.0, 2.0);
        for (const auto& [hz, want] : p.skirt) near (at + std::to_string ((int) hz) + " Hz against the peak, dB", r.gainDb (hz) - top.db, want, p.room);
        share (at + "Q", top.q, p.q, 30.0);
        last = top.hz;
    }
    (void) last;
    // Under the foot: no tenth of the way may jump by more than half an octave, none may stand still.
    double most = 0, least = 9, before = 0; for (int k = 0; k <= 10; ++k) { u.set ("position", k); const double hz = Response (u).peak (300.0, 3200.0).hz; if (k) { const double step = std::log2 (hz / before); most = std::max (most, step); least = std::min (least, step); } before = hz; }
    between ("largest step of a tenth of the way, octaves", most, 0.0, 0.5);
    between ("smallest step, octaves", least, 0.05, 1.0);
    return finish();
}
