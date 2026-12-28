// The BOSS BD-2 and its relatives: the fast solver against the complete netlist, the block
// against published measurements of real units, and what a player asks of it: it cleans up,
// it breaks up by the hand, a note dies away without a rattle, Gain rises evenly.
//
// The published numbers were read off the plots of kanengomibako's page on the BD-2 (June 2022,
// a unit of 2009): the small-signal response at Tone 50 % with Gain 0 and 100 %, and the
// spectrum of 500 Hz at 20 % distortion. They describe one unit and are no proof for ours.
#include "../Source/dsp/effects/drive/BluesEngine.h"
#include "../Source/dsp/effects/drive/CypressEngine.h"
#include "../Source/dsp/effects/drive/RedwoodEngine.h"
#include "../Source/dsp/effects/drive/SequoiaEngine.h"
#include "DriveTestContractCheck.h"

using namespace drivetest;
using drive::blues::BluesEffect;

namespace
{
struct Tone { double level = 0.0, h[12] {}, thd = 0.0, up = 0.0, down = 0.0; };
Samples sine (double hz, double dbfs, double seconds, double fs = kFs)
{
    Samples x ((size_t) (seconds * fs)); const double a = std::pow (10.0, dbfs / 20.0);
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (a * std::sin (2.0 * kPi * hz * (double) i / fs));
    return x;
}
Tone play (Subject& s, double hz, double dbfs, double fs = kFs)
{
    s.reset(); const Samples y = s.run (sine (hz, dbfs, 0.5, fs)); const size_t n = (size_t) (0.25 * fs);
    Tone t; const double one = std::abs (line (y, hz, n, fs)); double sum = 0.0;
    for (int k = 2; k < 12; ++k) { const double a = k * hz < 0.45 * fs ? std::abs (line (y, k * hz, n, fs)) : 0.0; t.h[k] = db (a / one); sum += a * a; }
    t.level = db (one); t.thd = 100.0 * std::sqrt (sum) / one;
    for (size_t i = y.size() - n; i < y.size(); ++i) { t.up = std::max (t.up, (double) y[i]); t.down = std::min (t.down, (double) y[i]); }
    return t;
}
void byNet (Subject& s) { if (auto* a = dynamic_cast<BluesEffect*> (&s.fx())) a->solveByNet (true); else if (auto* b = dynamic_cast<drive::OwnEngine<drive::CypressEngine>*> (&s.fx())) b->solveByNet (true); }
double unsolved (Subject& s) { if (auto* a = dynamic_cast<BluesEffect*> (&s.fx())) return (double) a->counters().failures; if (auto* b = dynamic_cast<drive::OwnEngine<drive::CypressEngine>*> (&s.fx())) return (double) b->engineState().unsolved; return 0.0; }
} // namespace

int main()
{
    struct Which { const char* id; const char* knob; const char* mode; int position; };
    section ("The solver against the complete netlist");
    for (const Which w : { Which { "drive.cedar", "gain", nullptr, 0 }, { "drive.cypress", "gain", "mode", 0 }, { "drive.cypress", "gain", "mode", 1 } })
    {
        Subject quick (w.id), whole (w.id);
        whole.pedal().solveWhole (true); whole.fx().prepare (kFs, 128); byNet (whole);
        double small = 0.0, loud = 0.0, lines = 0.0;
        for (const auto& [g, t, l] : { std::array<double, 3> { 0, 5, 6 }, { 4, 0, 6 }, { 6, 10, 7 }, { 10, 5, 3 } })
        {
            for (auto* s : { &quick, &whole }) { s->set (w.knob, g); s->set ("tone", t); s->set ("level", l); if (w.mode != nullptr) s->set (w.mode, w.position); }
            const std::vector<double> hz { 45, 82, 125, 200, 500, 1000, 3000, 6000, 10000 };
            const auto a = gains (quick, hz), b = gains (whole, hz);
            for (size_t i = 0; i < hz.size(); ++i) small = std::max (small, std::abs (db (std::abs (a[i] / b[i]))));
            for (double in : { -36.0, -18.0, -6.0 }) for (double f : { 110.0, 880.0 })
            {
                const Tone x = play (quick, f, in), y = play (whole, f, in);
                loud = std::max (loud, std::abs (x.level - y.level));
                for (int k = 2; k < 8; ++k) if (y.h[k] > -40.0) lines = std::max (lines, std::abs (x.h[k] - y.h[k]));
            }
        }
        const std::string name = std::string (w.id) + (w.position ? ", second position" : "");
        within (name + ": small signals, dB", small, 0.0, 0.15);
        within (name + ": level of driven tones, dB", loud, 0.0, 0.2);
        within (name + ": harmonics above -40 dBc, dB", lines, 0.0, 2.5);
        within (name + ": steps without an answer", unsolved (quick), 0.0, 0.0);
    }

    section ("BD-2: published measurements of a real unit");
    {
        Subject s ("drive.cedar");
        const std::vector<double> hz { 60, 80, 100, 125, 200, 300, 500, 1000, 2000, 5000, 8000, 10000, 15000 };
        const double none[] { -15.9, -11.5, -7.5, -3.3, -4.7, -3.3, -1.3, 0, -0.2, -0.2, -0.2, -0.3, -0.8 }, full[] { -14.8, -10.1, -5.9, -1.6, -3.0, -1.8, -0.3, 0, -0.8, -3.5, -6.5, -8.5, -13.1 };
        double atOne[2] {}; int row = 0;
        for (const auto& [g, want] : { std::pair<double, const double*> { 0.0, none }, { 10.0, full } })
        {
            s.set ("gain", g); const auto r = gains (s, hz); double off = 0.0;
            for (size_t i = 0; i < hz.size(); ++i) off = std::max (off, std::abs (db (std::abs (r[i] / r[7])) - want[i]));
            within ("response at Gain " + std::to_string ((int) g) + ", largest distance, dB", off, 0.0, 1.0); atOne[row++] = db (std::abs (r[7]));
        }
        within ("Gain from 0 to 10 at 1 kHz, published 34.9 dB", atOne[1] - atOne[0], 33.9, 36.5);
        // 20 % distortion at 500 Hz. The page gives neither knobs nor level; these fit.
        s.set ("gain", 0); s.set ("tone", 10); double lo = -60.0, hi = 0.0;
        for (int i = 0; i < 12; ++i) { const double m = 0.5 * (lo + hi); (play (s, 500, m).thd < 20.0 ? lo : hi) = m; }
        const Tone t = play (s, 500, hi); const double want[] { 0, 0, -27.8, -14.5, -34.7, -34.1, -50.3, -33.0, -41.1, -37.6 }; double off = 0.0;
        for (int k = 2; k < 10; ++k) off = std::max (off, std::abs (t.h[k] - want[k]));
        within ("spectrum of 500 Hz at 20 % distortion, harmonics 2 to 9, dB", off, 0.0, 3.5);
    }

    section ("BD-2: the player's hand");
    {
        Subject s ("drive.cedar");
        const auto dirt = [&] (double g, double in) { s.set ("gain", g); return play (s, 220, in).thd; };
        within ("Gain 1.5, -36 dBFS (69 mV): clean, %", dirt (1.5, -36), 0.0, 1.0);
        within ("Gain 1.5, -18 dBFS: pushed, %", dirt (1.5, -18), 15.0, 30.0);
        within ("Gain 3.8, -36 dBFS: the soft hand, %", dirt (3.8, -36), 0.0, 3.0);
        within ("Gain 3.8, -24 dBFS: the hard one, %", dirt (3.8, -24), 20.0, 30.0);
        within ("Gain 6.8, -36 dBFS: held open, %", dirt (6.8, -36), 20.0, 33.0);
        double before = 0.0, most = 0.0, least = 99.0;
        for (int g = 0; g <= 10; ++g) { s.set ("gain", g); const double now = db (std::abs (gains (s, { 1000.0 })[0])); if (g > 0) { most = std::max (most, now - before); least = std::min (least, now - before); } before = now; }
        within ("Gain, largest step from one number to the next, dB", most, 2.0, 5.5);
        within ("Gain, smallest step, dB", least, 2.0, 5.5);
    }

    section ("Decay, rates, blocks, folding");
    for (const Which w : { Which { "drive.cedar", "gain", nullptr, 0 }, { "drive.cypress", "gain", "mode", 1 }, { "drive.redwood", "gain", "phat", 1 } })
    {
        const std::string id = w.id; Subject s (id); if (w.mode != nullptr) s.set (w.mode, w.position); s.set (w.knob, 8);
        // a string dying away by 14 dB a second: what comes out never gets louder again, and neither do its highs
        Samples x ((size_t) (7.0 * kFs)); for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / kFs; x[i] = (float) (std::pow (10.0, (-12.0 - 14.0 * t) / 20.0) * (std::sin (2 * kPi * 110 * t) + 0.4 * std::sin (2 * kPi * 220 * t + 0.4))); }
        s.reset(); const Samples y = s.run (x); double rise = 0.0, crackle = 0.0, low = 1e9, lowHigh = 1e9; dsp::OnePole hp[3]; for (auto& h : hp) h.set (kFs, 4000.0); const size_t per = 4800;
        for (size_t i = 0; i + per <= y.size(); i += per) { double a = 0.0, b = 0.0; for (size_t j = i; j < i + per; ++j) { double v = y[j]; a += v * v; for (auto& h : hp) v = h.high (v); b += v * v; } a = db (std::sqrt (a / per)); b = db (std::sqrt (b / per)); if (i > per) { rise = std::max (rise, a - low); crackle = std::max (crackle, b - lowHigh); } low = std::min (low, a); lowHigh = std::min (lowHigh, b); if (b < -150.0) lowHigh = std::max (lowHigh, -150.0); }
        within (id + ": a dying note gets louder again by, dB", rise, 0.0, 1.0); within (id + ": its highs, dB", crackle, 0.0, 1.0);
        s.reset(); double quiet = 0.0; for (float v : s.run (Samples (4800, 0.0f))) quiet = std::max (quiet, (double) std::abs (v));
        within (id + ": silence after reset(), dBFS", db (quiet), -400.0, -120.0);
        double rates = 0.0; const double want = play (s, 500, -18).level; for (double fs : { 44100.0, 96000.0 }) { Subject r (id, fs); if (w.mode != nullptr) r.set (w.mode, w.position); r.set (w.knob, 8); rates = std::max (rates, std::abs (play (r, 500, -18, fs).level - want)); }
        within (id + ": 44.1 and 96 against 48 kHz, dB", rates, 0.0, 0.05);
        double blocks = 0.0; Samples ref; for (size_t size : { (size_t) 64, (size_t) 128, (size_t) 256 }) { s.reset(); Samples l = sine (196, -12, 0.3), r = l; for (size_t i = 0; i < l.size(); i += size) { Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min (size, l.size() - i); s.fx().process (b); } if (ref.empty()) ref = l; for (size_t i = 0; i < l.size(); ++i) blocks = std::max (blocks, (double) std::abs (l[i] - ref[i])); }
        within (id + ": blocks of 64, 128 and 256", blocks, 0.0, 0.0);
        for (const auto& [hz, limit] : { std::pair<double, double> { 1010.0, -75.0 }, { 4010.0, -50.0 } })
        {
            Subject d (id); if (w.mode != nullptr) d.set (w.mode, w.position); d.reset(); const Samples z = d.run (sine (hz, -18, 0.9)); const double one = std::abs (line (z, hz, 24000)); double worst = 0.0;
            for (double f = 50; f < 20000; f += 10) if (std::abs (f / hz - std::round (f / hz)) * hz > 25.0) worst = std::max (worst, std::abs (line (z, f, 24000)));
            within (id + ": folded products of " + std::to_string ((int) hz) + " Hz, dBc", db (worst / one), -200.0, limit);
        }
    }

    section ("The relatives differ where their parts do");
    {
        const std::vector<double> hz { 125, 700, 1000, 5000 };
        const auto response = [&] (const char* id, const char* mode, int position) { Subject s (id); if (mode != nullptr) s.set (mode, position); s.set (s.info().params[0].id, 5); s.set ("level", 6); std::vector<double> v; for (const auto& c : gains (s, hz)) v.push_back (db (std::abs (c))); return v; };
        const auto bd = response ("drive.cedar", nullptr, 0), ws = response ("drive.cypress", "mode", 0), wc = response ("drive.cypress", "mode", 1), kd = response ("drive.redwood", "phat", 0), ku = response ("drive.redwood", "phat", 1), sf = response ("drive.sequoia", "phat", 0), sp = response ("drive.sequoia", "phat", 1);
        within ("BD-2W Standard against the BD-2 at 700 Hz, published as nearly the same, dB", ws[1] - bd[1], -0.6, 0.6);
        within ("BD-2W Custom against Standard at 700 Hz, published simulation +2.4 dB", wc[1] - ws[1], 1.7, 2.7);
        within ("  and at 5 kHz, published simulation -1.6 dB", wc[3] - ws[3], -2.2, -1.2);
        within ("Keeley Phat Mod, switch down, is no stock BD-2: 125 Hz, dB", kd[0] - bd[0], 1.5, 3.5);
        within ("  switch up against down at 125 Hz, dB", ku[0] - kd[0], 1.5, 3.5);
        double same = 0.0; for (size_t i = 0; i < hz.size(); ++i) same = std::max ({ same, std::abs (sf[i] - kd[i]), std::abs (sp[i] - ku[i]) });
        within ("Super Phat Mod: part for part the Phat Mod, as its maker says, dB", same, 0.0, 0.05);
    }
    // Stereo, reset, rough treatment, switches: what every block of the family has to get right.
    for (size_t i = 0; i < Subject::all().size(); ++i) if (Subject::all()[i]->info.id == "drive.cypress") checkContract (i, i + 3);
    return finish();
}
