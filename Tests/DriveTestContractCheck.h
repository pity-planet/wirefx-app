#pragma once
// What every block of the family has to get right whatever is inside it: stereo, reset,
// block sizes, rough treatment, silent switches, and the shortcuts in a circuit's text.
// Each batch of blocks has a program of its own: DriveTestContract, DriveTestMiddleContract, DriveTestLateContract and,
// for everything that comes after them, DriveTestNewestContract.
#include "DriveTestTools.h"

namespace drivetest
{
// Two strums with different notes, 0.5 s.
inline Samples strum (double low, double peak, double seconds = 0.5, double fs = kFs)
{
    Samples x ((size_t) (seconds * fs));
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / fs, fall = std::exp (-4.0 * t);
        x[i] = (float) (peak * fall * (0.5 * std::sin (2.0 * kPi * low * t) + 0.3 * std::sin (2.0 * kPi * 1.5 * low * t) + 0.2 * std::sin (2.0 * kPi * 4.0 * low * t + 1.0)));
    }
    return x;
}
inline double peakOf (const Samples& x) { double p = 0.0; for (float v : x) p = std::isfinite (v) ? std::max (p, (double) std::abs (v)) : 1.0e9; return p; }
inline double furthest (const Samples& a, const Samples& b) { double d = 0.0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); return d; }

// What is left of `a` after the best fit of `b`, its slope and its bend, in dB: a
// fraction of a sample of delay does not count as a difference.
inline double apart (const Samples& a, const Samples& b)
{
    double m[3][4] {}, sum = 0.0, rest = 0.0;
    const auto basis = [&] (size_t i, double* f) { f[0] = b[i]; f[1] = 0.5 * ((double) b[i + 1] - b[i - 1]); f[2] = (double) b[i + 1] - 2.0 * b[i] + b[i - 1]; };
    for (size_t i = 1; i + 1 < a.size(); ++i) { double f[3]; basis (i, f); for (int r = 0; r < 3; ++r) { for (int c = 0; c < 3; ++c) m[r][c] += f[r] * f[c]; m[r][3] += f[r] * a[i]; } sum += (double) a[i] * a[i]; }
    for (int c = 0; c < 3; ++c) for (int r = 0; r < 3; ++r) if (r != c) { const double f = m[r][c] / m[c][c]; for (int q = 0; q < 4; ++q) m[r][q] -= f * m[c][q]; }
    for (size_t i = 1; i + 1 < a.size(); ++i) { double f[3]; basis (i, f); double e = a[i]; for (int r = 0; r < 3; ++r) e -= m[r][3] / m[r][r] * f[r]; rest += e * e; }
    return 10.0 * std::log10 (rest / sum + 1.0e-30);
}
inline Samples inBlocks (Subject& s, const Samples& x, int size)
{
    Samples l = x, r = x;
    for (size_t i = 0; i < l.size(); i += (size_t) size) { Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min<size_t> ((size_t) size, l.size() - i); s.fx().process (b); }
    return l;
}

// Circuits that are solved from a published schematic by an engine of their own instead of a netlist, and the program that
// compares each with that schematic. Any other block that calls itself a circuit has to be a netlist.
inline bool solvedByItsOwnEngine (const std::string& id)
{
    static const std::pair<const char*, const char*> known[] { { "drive.moss", "MossDriveTest" }, { "drive.chert", "DriveTestRats" }, { "drive.loess", "DriveTestRats" }, { "drive.gabbro", "DriveTestRats" },
        { "drive.tephra", "DriveTestTephra" }, { "drive.pumice", "DriveTestFillB" }, { "drive.ironstone", "DriveTestGain06" } };
    for (const auto& k : known) if (id == k.first) return true;
    return false;
}

// Blocks by their place in registerDrive().
inline void checkContract (size_t first, size_t last)
{
    std::vector<const EffectDef*> batch;
    for (size_t i = first; i < std::min (last, Subject::all().size()); ++i) batch.push_back (Subject::all()[i].get());

    section ("Descriptions");
    bool complete = true, sane = true, honest = true;
    for (const auto* def : batch)
    {
        const auto& i = def->info;
        complete = complete && i.id.rfind ("drive.", 0) == 0 && ! i.name.empty() && ! i.note.empty() && ! i.reference.empty() && i.category == "Drive" && ! i.params.empty();
        // Only what is solved from a schematic may call itself a circuit.
        honest = honest && (i.method == Method::behavioural || (i.method == Method::circuit && (solvedByItsOwnEngine (i.id) || dynamic_cast<drive::PedalEffect*> (def->create().get()) != nullptr)));
        for (const auto& p : i.params) sane = sane && p.min < p.max && p.def >= p.min && p.def <= p.max && ! p.id.empty() && ! p.name.empty();
    }
    yes ("id, name, note and reference of every block", complete);
    yes ("only what is solved from a schematic is called a circuit", honest);
    yes ("ranges and defaults of every parameter", sane);

    double stereo = 0.0, centred = 0.0, again = 0.0, silence = 0.0, blocks = 0.0, thump = 0.0, loudest = 0.0; std::string who[7];
    const auto worst = [&] (double& so, double now, int what, const std::string& id) { if (now > so) { so = now; who[what] = id; } };
    long long failures = 0, broken = 0;
    std::vector<std::pair<std::string, double>> cuts;
    const Samples low = strum (110.0, 0.35), high = strum (196.0, 0.25);
    for (const auto* def : batch)
    {
        const std::string id = def->info.id;
        Subject s (id);
        s.reset(); const Samples left = s.run (low);
        s.reset(); const Samples right = s.run (high);
        s.reset(); Samples l = low, r = high; s.run (l, r);
        worst (stereo, std::max (furthest (l, left), furthest (r, right)), 0, id);
        s.reset(); l = r = low; s.run (l, r);
        worst (centred, furthest (l, r), 1, id);
        worst (again, furthest (l, left), 2, id);
        s.run (high); s.reset();
        worst (silence, peakOf (s.run (Samples (4800, 0.0f))), 3, id);
        for (int size : { 1, 7, 512 }) { s.reset(); worst (blocks, furthest (inBlocks (s, low, size), left), 4, id); }

        // Every switch thrown while nothing plays, and the thump that remains.
        s.reset(); s.run (Samples (2400, 0.0f));
        for (size_t p = 0; p < def->info.params.size(); ++p)
        {
            const auto& spec = def->info.params[p];
            if (spec.unit != mr::Unit::choice && spec.unit != mr::Unit::onOff) continue;
            for (float v = 0.0f; v <= spec.max; v += 1.0f) { s.fx().setParameter ((int) p, v); worst (thump, peakOf (s.run (Samples (2400, 0.0f))), 5, id); }
            s.fx().setParameter ((int) p, spec.def);
        }

        // Rough treatment: full scale and beyond, every control in motion, three rates.
        for (double fs : { 44100.0, 96000.0 })
        {
            Subject x (id, fs);
            dsp::Noise random (0xD41Eu);
            const Samples loud = strum (82.0, fs < 50000.0 ? 1.0 : 2.0, 0.5, fs);
            for (int part = 0; part < 10; ++part)
            {
                for (size_t p = 0; p < def->info.params.size(); ++p) { const auto& spec = def->info.params[p]; x.fx().setParameter ((int) p, (float) (spec.min + (spec.max - spec.min) * (0.5 + 0.5 * random.next()))); }
                const size_t from = loud.size() * (size_t) part / 10, to = loud.size() * (size_t) (part + 1) / 10;
                Samples piece (loud.begin() + (std::ptrdiff_t) from, loud.begin() + (std::ptrdiff_t) to);
                for (auto& v : piece) v += (float) (0.05 * random.next());
                worst (loudest, peakOf (x.run (piece)), 6, id);
            }
            failures += x.unsolved(); broken += x.notFinite();
        }

        // The shortcuts of the text against the complete circuit.
        if (! s.isPedal()) continue;
        Subject quick (id), whole (id);
        quick.pedal().oversampleBy (8); quick.fx().prepare (kFs, 128);
        whole.pedal().oversampleBy (8); whole.pedal().solveWhole (true); whole.fx().prepare (kFs, 128);
        cuts.push_back ({ id, apart (quick.run (low), whole.run (low)) });
    }

    section ("All blocks together, the worst of them"); const auto at = [&] (const char* text, int what) { return std::string (text) + (who[what].empty() ? "" : " (" + who[what] + ")"); };
    within (at ("left and right do not hear each other", 0), stereo, 0.0, 1.0e-6);
    within (at ("a mono signal stays in the centre", 1), centred, 0.0, 0.0);
    within (at ("the same again after reset()", 2), again, 0.0, 1.0e-6);
    within (at ("silence after reset(), dBFS", 3), db (silence), -400.0, -120.0);
    within (at ("blocks of 1, 7 and 512 samples", 4), blocks, 0.0, 1.0e-6);
    within (at ("switches in silence, dBFS", 5), db (thump), -400.0, -60.0);
    within (at ("beaten hard with every control in motion: peak, dBFS", 6), db (loudest), -40.0, 40.0);
    within ("  samples the solver gave up on", (double) failures, 0.0, 0.0);
    within ("  samples that were not finite", (double) broken, 0.0, 0.0);

    if (! cuts.empty()) section ("Shortcuts in the text (R>, QB, QL, JB) against the complete circuit, dB");
    for (const auto& [id, d] : cuts) if (d > -200.0) within (id, d, -200.0, -50.0);
}
} // namespace drivetest
