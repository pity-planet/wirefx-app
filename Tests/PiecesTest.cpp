// Whether an effect gives the same bits when a block of 64 comes in pieces of 16: only then may a row be worked out by several cores in turn (Engine.cpp, relay).
//     PiecesTest [part of] [parts]          fails for every effect that does not and is not named in Whole.h
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Effect.h"
#include "../Source/engine/EngineDsp.h"
#include "../Source/engine/Whole.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace mr;
namespace
{
std::vector<float> play (const EffectDef& d, int piece, int way)
{
    constexpr int block = 64, blocks = 260; std::vector<float> out; out.reserve ((size_t) (2 * block * blocks)); std::vector<float> l (block), r (block); auto e = d.create(); e->prepare (48000.0, block); std::mt19937 dice (7u + (unsigned) way);
    const auto& ps = d.info.params; const auto turn = [&] (size_t i) { const auto& p = ps[i]; float v = p.min + (p.max - p.min) * (float) (dice() % 1001) / 1000.0f; if (! p.choices.empty()) v = std::round (v); e->setParameter ((int) i, v); };
    for (size_t i = 0; i < ps.size(); ++i) if (way == 0) e->setParameter ((int) i, ps[i].def); else turn (i); e->reset(); double beat = 0.0;
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < block; ++i) { const double t = (b * block + i) / 48000.0, s = std::fmod (t, 0.12); l[(size_t) i] = b > 190 ? 0.0f : (float) (0.4 * std::exp (-9.0 * s) * (std::sin (2.0 * 3.14159265358979 * 110.0 * t) + 0.6 * std::sin (2.0 * 3.14159265358979 * 329.6 * t))); r[(size_t) i] = way == 1 ? 0.8f * l[(size_t) i] : l[(size_t) i]; }
        if (way > 0 && b % 30 == 29 && ! ps.empty()) turn (dice() % ps.size());
        for (int at = 0; at < block; at += piece) { Block x; x.left = l.data() + at; x.right = r.data() + at; x.numSamples = piece; x.transport.bpm = 120.0; x.transport.playing = true; x.transport.ppq = beat; beat += piece / 24000.0; NoteEvent n; if (d.info.instrument && b % 40 == 0 && at == 0) { n.kind = b % 80 == 0 ? NoteEvent::Kind::on : NoteEvent::Kind::off; n.note = 57; n.value = 0.8f; x.notes = &n; x.numNotes = 1; }
        e->process (x); } out.insert (out.end(), l.begin(), l.end()); out.insert (out.end(), r.begin(), r.end());
    }
    return out;
}
}

int main (int argc, char** argv)
{
    Registry reg; registerAll (reg); const engine::FlushDenormals flush; const int part = argc > 1 ? std::atoi (argv[1]) : 0, parts = argc > 2 ? std::atoi (argv[2]) : 1; int n = 0, k = 0, bad = 0;
    for (const auto& d : reg.all())
    {
        if (d->info.instrument || engine::wants_whole (d->info.id) || k++ % parts != part) continue; ++n; for (int way = 0; way < 2; ++way) { const auto a = play (*d, 64, way); for (const int piece : { 8, 16 }) { const auto b = play (*d, piece, way); double most = 0.0, level = 1.0e-9; for (size_t i = 0; i < a.size(); ++i) { most = std::max (most, std::abs ((double) a[i] - b[i])); level = std::max (level, std::abs ((double) a[i])); } if (most > 0.0) { ++bad; std::printf ("FAIL  %s is not the same in pieces of %d: %.1f dB. It belongs into Source/engine/Whole.h\n", d->info.id.c_str(), piece, 20.0 * std::log10 (most / level)); std::fflush (stdout); way = 9; break; } } }
    }
    std::printf ("%d effects, %d failed\n", n, bad); return bad != 0;
}
