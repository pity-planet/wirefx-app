// Whether an effect ever reads memory that nobody has written: its sound then depends on what ran before it. Every effect is played twice from the start,
// once with one kind of rubbish in fresh memory and on the stack and once with another. The two have to be the same to the last bit.
//     UnsetTest [part of] [parts]
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/core/Effect.h"
#include "../Source/engine/EngineDsp.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <random>
#include <string>
#include <thread>
#include <vector>
#if defined(_MSC_VER)
 #include <malloc.h>
 #define NOT_INLINE __declspec(noinline)
#else
 #include <alloca.h>
 #define alloca __builtin_alloca
 #define NOT_INLINE __attribute__((noinline))
#endif

namespace { thread_local int rubbish = -1; void* filled (std::size_t n, void* p) { if (p == nullptr) throw std::bad_alloc(); if (rubbish >= 0) std::memset (p, rubbish, n); return p; } }
void* operator new (std::size_t n) { return filled (n, std::malloc (std::max<std::size_t> (n, 1))); }
void* operator new[] (std::size_t n) { return filled (n, std::malloc (std::max<std::size_t> (n, 1))); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
#if defined(_MSC_VER)
void* operator new (std::size_t n, std::align_val_t a) { return filled (n, _aligned_malloc (std::max<std::size_t> (n, 1), (std::size_t) a)); }
void* operator new[] (std::size_t n, std::align_val_t a) { return filled (n, _aligned_malloc (std::max<std::size_t> (n, 1), (std::size_t) a)); }
void operator delete (void* p, std::align_val_t) noexcept { _aligned_free (p); }
void operator delete[] (void* p, std::align_val_t) noexcept { _aligned_free (p); }
void operator delete (void* p, std::size_t, std::align_val_t) noexcept { _aligned_free (p); }
void operator delete[] (void* p, std::size_t, std::align_val_t) noexcept { _aligned_free (p); }
#endif

using namespace mr;
namespace
{
NOT_INLINE void soil (int with) { volatile char* p = static_cast<volatile char*> (alloca (48 * 1024)); for (int i = 0; i < 48 * 1024; ++i) p[i] = (char) with; }

std::vector<float> play (const EffectDef& d, int with, int way)
{
    constexpr int block = 128, blocks = 180; std::vector<float> out; out.reserve ((size_t) (2 * block * blocks)); std::vector<float> l (block), r (block); rubbish = with; soil (with); auto e = d.create(); e->prepare (48000.0, block); std::mt19937 dice (7u + (unsigned) way);
    const auto& ps = d.info.params; const auto turn = [&] (size_t i) { const auto& p = ps[i]; float v = p.min + (p.max - p.min) * (float) (dice() % 1001) / 1000.0f; if (! p.choices.empty()) v = std::round (v); e->setParameter ((int) i, v); };
    for (size_t i = 0; i < ps.size(); ++i) if (way == 0) e->setParameter ((int) i, ps[i].def); else turn (i); rubbish = -1; e->reset(); double beat = 0.0;
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < block; ++i) { const double t = (b * block + i) / 48000.0, s = std::fmod (t, 0.12); l[(size_t) i] = b > 120 ? 0.0f : (float) (0.4 * std::exp (-9.0 * s) * (std::sin (2.0 * 3.14159265358979 * 110.0 * t) + 0.6 * std::sin (2.0 * 3.14159265358979 * 329.6 * t))); r[(size_t) i] = 0.8f * l[(size_t) i]; }
        if (way > 0 && b % 30 == 29 && ! ps.empty()) turn (dice() % ps.size());
        Block x; x.left = l.data(); x.right = r.data(); x.numSamples = block; x.transport.bpm = 120.0; x.transport.playing = true; x.transport.ppq = beat; beat += block / 24000.0; NoteEvent n; if (d.info.instrument && b % 40 == 0) { n.kind = b % 80 == 0 ? NoteEvent::Kind::on : NoteEvent::Kind::off; n.note = 57; n.value = 0.8f; x.notes = &n; x.numNotes = 1; }
        soil (with); e->process (x); out.insert (out.end(), l.begin(), l.end()); out.insert (out.end(), r.begin(), r.end());
    }
    return out;
}
}

int main (int argc, char** argv)
{
    Registry reg; registerAll (reg); const engine::FlushDenormals flush; const int part = argc > 1 ? std::atoi (argv[1]) : 0, parts = argc > 2 ? std::atoi (argv[2]) : 1; int n = 0, k = 0, bad = 0;
    for (const auto& d : reg.all())
    {
        if (k++ % parts != part) continue; ++n; for (int way = 0; way < 2; ++way) { const auto a = play (*d, 0x00, way), b = play (*d, 0x3F, way); size_t at = 0; while (at < a.size() && std::memcmp (&a[at], &b[at], sizeof (float)) == 0) ++at; if (at < a.size()) { ++bad; std::printf ("FAIL  %s reads what nobody wrote (%s), from sample %d on: %g and %g\n", d->info.id.c_str(), way == 0 ? "as it comes" : "other settings", (int) (at / 256 * 128 + at % 128), (double) a[at], (double) b[at]); std::fflush (stdout); break; } }
    }
    std::printf ("%d effects, %d failed\n", n, bad); return bad != 0;
}
