// Amplifiers without a netlist, what every block has to get right whatever is inside it:
// descriptions, level at the default setting, stereo, reset, block sizes, latency, rough
// treatment, memory, processor time.
//
//   AmpTestPathContract            the checks
//   AmpTestPathContract --trims    writes scripts/amp-path-trims.json for the present sound to the screen
#include "AmpTestPathTools.h"
#include "bench/AllocationHooks.h"

#include <chrono>
#include <thread>

using namespace pathtest;

namespace
{
using Samples = std::vector<float>;
Registry& all() { static Registry r; static const bool filled = (addPathBlocks (r), true); (void) filled; return r; }

struct Voice
{
    explicit Voice (const EffectDef& d, double fs = 48000.0, int block = 512) : def (d), fx (d.create())
    {
        fx->prepare (fs, block);
        for (size_t i = 0; i < d.info.params.size(); ++i) fx->setParameter ((int) i, d.info.params[i].def);
        fx->reset();
    }
    int find (const char* id) const { for (size_t i = 0; i < def.info.params.size(); ++i) if (def.info.params[i].id == id) return (int) i; return -1; }
    void run (Samples& l, Samples& r, int size = 512)
    {
        for (size_t i = 0; i < l.size(); i += (size_t) size)
        {
            Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min<size_t> ((size_t) size, l.size() - i);
            const mr::bench::AudioCall watched;
            fx->process (b);
        }
    }
    Samples mono (Samples x, int size = 512) { Samples r = x; run (x, r, size); return x; }
    const EffectDef& def;
    std::unique_ptr<Effect> fx;
};
double furthest (const Samples& a, const Samples& b) { double d = 0.0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); return d; }
double peakOf (const Samples& x) { double p = 0.0; for (float v : x) p = std::isfinite (v) ? std::max (p, (double) std::abs (v)) : 1.0e9; return p; }

struct Level { double weighted = 0.0, plain = 0.0; };
Level level (const EffectDef& def, bool power)
{
    const auto phrase = mr::bench::guitarPhrase (48000.0);
    Voice v (def, 48000.0, 64);
    if (const int i = v.find ("powerAmp"); i >= 0) { v.fx->setParameter (i, power ? 1.0f : 0.0f); v.fx->reset(); }
    mr::bench::Stereo in, out;
    in.l = in.r = out.l = out.r = phrase;
    v.run (out.l, out.r, 64);
    const auto end = (size_t) (mr::bench::kPhraseSounding * 48000.0);
    return { mr::bench::loudnessDb (out) - mr::bench::loudnessDb (in), mr::bench::powerDb (mr::bench::power (out.l, 0, end)) - mr::bench::kPlayingLevelDb };
}

void trims()
{
    const PathTable t = pathTable();
    std::printf ("{\n");
    for (int i = 0; i < t.size; ++i)
    {
        const auto& d = t.blocks[i];
        const auto& def = *all().all()[(size_t) i];
        std::printf (" \"%s\": { \"power\": %.1f, \"preamp\": %.1f }%s\n", d.id, d.trimDb - level (def, true).plain, d.powerAmp >= 0 ? d.preampTrimDb - level (def, false).plain : 0.0, i + 1 < t.size ? "," : "");
    }
    std::printf ("}\n");
}

void descriptions()
{
    std::printf ("\nDescriptions\n");
    const PathTable t = pathTable();
    between ("blocks in the table", t.size, 17, 17);
    between ("blocks in the registry", (double) all().all().size(), 17, 17);
    bool complete = true, sane = true, honest = true, unique = true;
    for (const auto& d : all().all())
    {
        const auto& i = d->info;
        complete = complete && i.id.rfind ("amp.", 0) == 0 && ! i.name.empty() && ! i.reference.empty() && i.category == "Amp" && i.params.size() >= 4;
        honest = honest && i.method == Method::behavioural && i.note.rfind ("Behavioural:", 0) == 0;
        for (size_t a = 0; a < i.params.size(); ++a)
        {
            const auto& p = i.params[a];
            sane = sane && p.min < p.max && p.def >= p.min && p.def <= p.max && ! p.id.empty() && ! p.name.empty() && p.skew > 0.0f && (p.unit != Unit::choice || p.max == (float) p.choices.size() - 1.0f);
            for (size_t b = 0; b < a; ++b) unique = unique && p.id != i.params[b].id;
        }
    }
    yes ("id, name, reference and controls of every block", complete);
    yes ("every block says that it is behavioural", honest);
    yes ("ranges and defaults of every parameter", sane);
    yes ("no parameter twice in a block", unique);
}

void defaults()
{
    std::printf ("\nDefault setting against bypass, guitar phrase at -18 dBFS\n");
    for (const auto& d : all().all())
    {
        const Level on = level (*d, true);
        between (d->info.id + ": level, dB", on.plain, -1.0, 1.0);
        between ("  loudness, dB", on.weighted, -3.0, 3.0);
        Voice v (*d);
        if (v.find ("powerAmp") < 0) continue;
        const Level off = level (*d, false);
        between ("  level without the power amplifier, dB", off.plain, -1.0, 1.0);
        between ("  loudness without it, dB", off.weighted, -3.0, 3.0);
    }
}

Samples strum (double low, double peak, double seconds, double fs)
{
    Samples x ((size_t) (seconds * fs));
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / fs, fall = std::exp (-4.0 * t);
        x[i] = (float) (peak * fall * (0.5 * std::sin (2.0 * kPi * low * t) + 0.3 * std::sin (2.0 * kPi * 1.5 * low * t) + 0.2 * std::sin (2.0 * kPi * 4.0 * low * t + 1.0)));
    }
    return x;
}

void handling()
{
    std::printf ("\nAll blocks together, the worst of them\n");
    double stereo = 0.0, centred = 0.0, again = 0.0, silence = 0.0, sizes = 0.0, idle = 0.0, back = 0.0;
    const Samples low = strum (82.0, 0.5, 0.5, 48000.0), high = strum (196.0, 0.3, 0.5, 48000.0);
    for (const auto& d : all().all())
    {
        Voice v (*d);
        idle = std::max (idle, peakOf (v.mono (Samples (9600, 0.0f))));
        const Samples left = (v.fx->reset(), v.mono (low)), right = (v.fx->reset(), v.mono (high));
        Samples l = low, r = high;
        v.fx->reset(); v.run (l, r);
        stereo = std::max ({ stereo, furthest (l, left), furthest (r, right) });
        v.fx->reset(); l = r = low; v.run (l, r);
        centred = std::max (centred, furthest (l, r)); again = std::max (again, furthest (l, left));
        v.mono (high); v.fx->reset();
        silence = std::max (silence, peakOf (v.mono (Samples (4800, 0.0f))));
        for (int size : { 1, 7, 64, 2048 }) { v.fx->reset(); sizes = std::max (sizes, furthest (v.mono (low, size), left)); }
        // Different sides, then the same one on both: they come together again.
        v.fx->reset(); l = low; r = high; v.run (l, r);
        l = r = Samples (72000, 0.0f); v.run (l, r);
        l = r = high; v.run (l, r);
        back = std::max (back, furthest (l, r));
    }
    between ("nothing in, nothing out, dBFS", db (idle), -700.0, -200.0);
    between ("left and right do not hear each other", stereo, 0.0, 1.0e-6);
    between ("a mono signal stays in the centre", centred, 0.0, 0.0);
    between ("  also after a stereo one", back, 0.0, 1.0e-5);
    between ("the same again after reset()", again, 0.0, 0.0);
    between ("silence after reset(), dBFS", db (silence), -700.0, -200.0);
    between ("blocks of 1, 7, 64 and 2048 samples against 512", sizes, 0.0, 0.0);
}

void latency()
{
    std::printf ("\nLatency: delay of low and middle frequencies against the reported samples\n");
    double worst = 0.0; std::string where = "-"; int longest = 0;
    const PathTable t = pathTable();
    for (int b = 0; b < t.size; ++b) for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        // The curves of a block alone: filters turn the phase as they should, which is no delay.
        const PathData& d = t.blocks[b];
        std::vector<Part> parts;
        for (int i = 0; i < d.numParts; ++i) if (d.parts[i].kind == Kind::clip || d.parts[i].kind == Kind::power) { parts.push_back (d.parts[i]); parts.back().lane = 0; parts.back().only = {}; parts.back().amount = at (0.0); }
        if (parts.empty()) { parts.push_back (clip ("", at (0.0), 1.0, 1.0, 0.9, 2.0)); }
        for (auto& p : parts) if (p.shape == Shape::bipolar) p = clip ("", at (0.0), 1.0, 1.0, 0.9, 2.0);
        PathData only = d; only.parts = parts.data(); only.numParts = (int) parts.size(); only.trimDb = 0.0;
        Rig rig (only, fs);
        std::vector<double> x (8192, 0.0); x[0] = 1.0e-3;
        const auto y = rig.run (x);
        double sum = 0.0, moment = 0.0;
        for (size_t i = 0; i < y.size(); ++i) { sum += y[i]; moment += (double) i * y[i]; }
        const int reported = rig.fx().latencySamples();
        const double off = std::abs (moment / sum - reported);
        longest = std::max (longest, reported);
        if (off > worst) { worst = off; char text[96]; std::snprintf (text, sizeof text, "%s at %.1f kHz: %.2f, reported %d", d.id, fs / 1000.0, moment / sum, reported); where = text; }
    }
    between ("samples off (" + where + ")", worst, 0.0, 0.75);
    between ("longest reported, samples", longest, 1, 8);
}

void roughTreatment()
{
    std::printf ("\nRough treatment: full scale and beyond, square waves, noise, every control thrown about\n");
    dsp::Noise random (0x9A7Eu);
    double loudest = 0.0, after = 0.0, quietAgain = 0.0; std::string where = "-";
    for (const auto& d : all().all())
    {
        for (double fs : { 44100.0, 96000.0, 192000.0 })
        {
            Voice v (*d, fs, 2048);
            for (int part = 0; part < 24; ++part)
            {
                for (size_t p = 0; p < d->info.params.size(); ++p)
                {
                    const auto& s = d->info.params[p];
                    if (s.id.rfind ("level", 0) == 0 && s.unit == Unit::decibel) continue;    // its 20 dB would only hide the rest
                    const double x = random.next();
                    v.fx->setParameter ((int) p, x > 0.8 ? s.max : (x < -0.8 ? s.min : (float) (s.min + (s.max - s.min) * (0.5 + 0.5 * random.next()))));
                }
                Samples l ((size_t) (0.03 * fs)), r (l.size());
                for (size_t i = 0; i < l.size(); ++i)
                {
                    const double time = (double) i / fs, square = std::fmod (time * (part % 2 ? 110.0 : 4000.0), 1.0) < 0.5 ? 1.0 : -1.0;
                    l[i] = (float) (part % 4 == 0 ? 2.0 * random.next() : square); r[i] = (float) (part % 3 == 0 ? 0.0 : -square);
                }
                const int size = 1 + (int) (1023.5 * (1.0 + random.next()));
                v.run (l, r, size);
                const double peak = std::max (peakOf (l), peakOf (r));
                if (peak > loudest) { loudest = peak; where = d->info.id; }
            }
            // Everything back to normal: it has to come out of it.
            for (size_t p = 0; p < d->info.params.size(); ++p) v.fx->setParameter ((int) p, d->info.params[p].def);
            const Samples wait ((size_t) (1.5 * fs), 0.0f);
            const auto rest = v.mono (wait);
            quietAgain = std::max (quietAgain, peakOf ({ rest.end() - 1000, rest.end() }));
            const Samples x = strum (110.0, 0.2, 0.4, fs);
            const auto worn = v.mono (x);
            Voice fresh (*d, fs, 2048);
            after = std::max (after, furthest (worn, fresh.mono (x)));
        }
    }
    between ("loudest sample, dBFS (" + where + ")", db (loudest), -40.0, 60.0); // every boost of a tone section at once, and no power amplifier to stop it
    between ("silent again after 1.5 s, dBFS", db (quietAgain), -700.0, -100.0);
    between ("plays like a new one after that, largest difference", after, 0.0, 1.0e-3);

    // What is no number, or absurd, must not stay inside.
    double left = 0.0;
    for (const auto& d : all().all())
    {
        Voice v (*d);
        Samples bad (512, 0.0f); bad[100] = std::numeric_limits<float>::quiet_NaN(); bad[200] = std::numeric_limits<float>::infinity(); bad[300] = 1.0e30f;
        v.mono (bad);
        v.mono (Samples (4800, 0.0f));
        const Samples x = strum (110.0, 0.2, 0.4, 48000.0);
        const auto y = v.mono (x);
        Voice fresh (*d);
        left = std::max (left, furthest (y, fresh.mono (x)));
    }
    between ("NaN, infinity and 1e30 at the input leave nothing behind", left, 0.0, 1.0e-3);
}

// On a thread that has never seen the block, with controls and switches moving and a reset
// on the way: nothing may allocate or wait there.
void freshThread()
{
    std::printf ("\nMade here, played on a new thread\n");
    long long memory = 0, waiting = 0;
    for (const auto& d : all().all())
    {
        Voice v (*d, 48000.0, 64);
        std::thread ([&]
        {
            const mr::bench::FlushToZero audioThread (true);
            dsp::Noise random (0x71D3u);
            Samples l (64), r (64);
            for (int k = 0; k < 400; ++k)
            {
                for (size_t i = 0; i < l.size(); ++i) { l[i] = 0.3f * (float) random.next(); r[i] = k % 40 < 20 ? l[i] : 0.3f * (float) random.next(); }
                Block b; b.left = l.data(); b.right = r.data(); b.numSamples = 64;
                const auto i = (size_t) (0.5 * (1.0 + random.next()) * 0.999 * (double) d->info.params.size());
                const auto& s = d->info.params[i];
                float x = s.min + (s.max - s.min) * (float) (0.5 * (1.0 + random.next()));
                if (s.unit == Unit::choice || s.unit == Unit::onOff) x = std::round (x);
                const mr::bench::AllocationWatch watch;
                v.fx->setParameter ((int) i, x);
                v.fx->process (b);
                if (k % 100 == 99) v.fx->reset();
                memory += watch.count(); waiting += watch.waits();
            }
        }).join();
    }
    between ("allocations and frees", (double) memory, 0.0, 0.0);
    between ("calls that can wait", (double) waiting, 0.0, 0.0);
}

void time()
{
    std::printf ("\nProcessor time at 48 kHz in blocks of 64, percent of a core\n");
    using Clock = std::chrono::steady_clock;
    for (const auto& d : all().all())
    {
        const auto measure = [&d] (int c)                    // mono, stereo, stereo with every control on its way
        {
            Voice v (*d, 48000.0, 64);
            const Samples a = strum (82.0, 0.5, 0.25, 48000.0), b = c > 0 ? strum (110.0, 0.4, 0.25, 48000.0) : a;
            std::vector<double> best (a.size() / 64, 1.0e9);
            for (int pass = 0; pass < 8; ++pass)
            {
                Samples l = a, r = b;
                for (size_t i = 0; i < best.size(); ++i)
                {
                    if (c == 2) for (size_t p = 0; p < d->info.params.size(); ++p) if (d->info.params[p].unit != Unit::choice && d->info.params[p].unit != Unit::onOff) v.fx->setParameter ((int) p, (float) (d->info.params[p].min + (d->info.params[p].max - d->info.params[p].min) * (0.5 + 0.4 * std::sin (0.1 * (double) i))));
                    Block k; k.left = l.data() + 64 * i; k.right = r.data() + 64 * i; k.numSamples = 64;
                    const auto t0 = Clock::now();
                    v.fx->process (k);
                    best[i] = std::min (best[i], std::chrono::duration<double> (Clock::now() - t0).count());
                }
            }
            double sum = 0.0;
            for (double s : best) sum += s;
            return 100.0 * sum / ((double) best.size() * 64.0 / 48000.0);
        };
        double percent[3] { measure (0), measure (1), measure (2) };
        // A machine busy with other things gets two more tries.
        for (int k = 0; k < 2 && percent[1] > 3.0; ++k) percent[1] = std::min (percent[1], measure (1));
        std::printf ("      %-26s mono %.2f, stereo %.2f, controls moving %.2f\n", d->info.id.c_str(), percent[0], percent[1], percent[2]);
        between (d->info.id + ": stereo", percent[1], 0.0, 3.0);
    }
}
} // namespace

int main (int argc, char** argv)
{
    const mr::bench::FlushToZero audioThread (true);
    const std::string part = argc > 1 ? argv[1] : "";
    if (part == "--trims") { trims(); return 0; }
    if (part.empty() || part == "descriptions") descriptions();
    if (part.empty() || part == "defaults") defaults();
    if (part.empty() || part == "handling") handling();
    if (part.empty() || part == "latency") latency();
    if (part.empty() || part == "rough") roughTreatment();
    if (part.empty() || part == "threads") freshThread();
    if (part.empty() || part == "time") time();
    between ("allocations, frees and calls that can wait, inside process()", (double) mr::bench::AudioCall::faults, 0.0, 0.0);
    return finish();
}
