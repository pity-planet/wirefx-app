// The four blocks with stored bass cabinet settings, and the block that picks a cabinet for
// an amplifier. Against the specification, a second calculation, and the blocks they are
// made of.
#include "CabTestBlocks.h"
#include "CabTestClicks.h"
#include "CabTestPhase.h"

#include <map>

using namespace cabtest;

namespace
{
constexpr double kFs = 48000.0;
double at (const Signal& h, double f) { return db (std::abs (gain (h, kFs, f))); }

const SpecCabinet& boxOf (const SpecVoice& v)
{
    for (const auto& b : kSpecOtherBoxes) if (std::string (v.cabinet) == b.id) return b;
    return specOf (v.cabinet);
}

struct Off { double high = 0, low = 0; };
Off compare (const Signal& h, const double (&table)[23])
{
    Off o;
    for (int i = 0; i < 23; ++i) { double& worst = table[i] > -15 ? o.high : o.low; worst = std::max (worst, std::abs (at (h, kHz[i]) - table[i])); }
    return o;
}

// Tone correction as a filter of the analogue world: peaking sections, and a high cut of second order.
Complex tone (const SpecVoice& v, double f)
{
    Complex h = 1.0;
    for (const auto& t : v.tone)
    {
        const double a = std::pow (10.0, t.db / 40.0);
        const Complex s (0.0, f / t.hz);
        h *= (s * s + s * a / t.q + 1.0) / (s * s + s / (a * t.q) + 1.0);
    }
    if (v.highCut > 0) { const Complex s (0.0, f / v.highCut); h /= s * s + std::sqrt (2.0) * s + 1.0; }
    return h; // of minimum phase by itself
}

// A voice in time, calculated a second time: each microphone levelled, the two added, levelled again.
std::vector<double> voiceResponse (const SpecVoice& v, double damping, double extra)
{
    const SpecCabinet& box = boxOf (v);
    const Theory theory (box);
    const auto one = [&] (const char* mic, double position, double cm)
    {
        Stand s; s.mic = &byKey (kSpecMics, mic); s.position = position / 10; s.distance = cm / 100; s.reflections = (v.reflections + extra) / 100; s.damping = damping;
        return finished (circleOf ([&] (double f) { return theory.magnitude (s, f) * std::abs (tone (v, f)); }, [&] (double f) { return theory.arrivals (s, f); }));
    };
    auto a = one (v.mic, v.position, v.distance);
    if (v.mic2[0] == 0) return a;
    const auto b = one (v.mic2, v.position2, v.distance2);
    for (size_t i = 0; i < a.size(); ++i) a[i] = (1 - v.blend / 100) * a[i] + v.blend / 100 * b[i];
    const double level = levelOf (a);
    for (auto& x : a) x /= level;
    return a;
}

std::map<std::string, std::vector<const SpecVoice*>> sets()
{
    std::map<std::string, std::vector<const SpecVoice*>> all;
    for (const auto& v : kSpecVoices) all[v.block].push_back (&v);
    return all;
}

void voices()
{
    std::printf ("Stored voices\n%-16s %-14s %-12s %-14s %s\n", "block", "voice", "table dB", "below -15 dB", "second calculation, dB");
    Random r; r.s = 18;
    double high = 0, low = 0, time = -200, level = 0;
    for (const auto& [id, list] : sets())
    {
        Unit u (id);
        const auto& names = u.info().params[(size_t) u.index ("voice")].choices;
        yes (id + ": as many voices as the specification", names.size() == list.size());
        std::vector<std::vector<double>> curves;
        for (size_t i = 0; i < list.size(); ++i)
        {
            const SpecVoice& v = *list[i];
            u.defaults(); u.set ("voice", (double) i);
            const Signal h = u.impulse (4096).first;
            const Off o = compare (h, v.table);
            double worst = apart (u.impulse (2048).first, voiceResponse (v, 10, 0));
            for (int k = 0; k < 3; ++k)
            {
                const double damping = std::pow (50.0, r.next()), extra = r.in (0, 100);
                const Signal x = u.set ("damping", damping).set ("reflections", extra).impulse (2048).first;
                worst = std::max (worst, apart (x, voiceResponse (v, damping, extra)));
                level = std::max (level, std::abs (db (pinkLevel ([&] (double f) { return std::abs (gain (x, kFs, f)); }))));
            }
            std::printf ("%-16s %-14s %-12.2f %-14.2f %.1f\n", id.c_str(), v.voice, o.high, o.low, worst);
            if (names[i] != v.voice) yes (id + ": name of voice " + std::to_string (i), false);
            high = std::max (high, o.high); low = std::max (low, o.low); time = std::max (time, worst);
            curves.emplace_back(); for (double f : kHz) if (f <= 6300) curves.back().push_back (at (h, f));
        }
        double least = 99; std::string pair;
        for (size_t a = 0; a < curves.size(); ++a)
            for (size_t b = a + 1; b < curves.size(); ++b)
            {
                double sum = 0; for (size_t i = 0; i < curves[a].size(); ++i) sum += std::pow (curves[a][i] - curves[b][i], 2);
                const double d = std::sqrt (sum / (double) curves[a].size());
                if (d < least) { least = d; pair = names[a] + " and " + names[b]; }
            }
        for (const auto& t : kSpecTwins)
            if (id == t.block)
            {
                yes (id + ": the most similar voices are " + pair, pair == std::string (t.one) + " and " + t.other);
                near ("      and they are apart by, dB RMS", least, t.db, 0.15);
            }
    }
    between ("tables of all voices above -15 dB, largest error dB", high, 0, 0.1);
    between ("below -15 dB, dB", low, 0, 0.2);
    between ("every voice at four settings against the second calculation, sample by sample, dB", time, -200, -70);
    between ("loudness of pink noise, dB", level, 0, 0.5);
}

// Without its own tone correction a voice has to be what a cabinet block says at the same settings.
void againstCabinets()
{
    std::printf ("\nVoices against the cabinet blocks they are made of\n");
    double worst = 0; int n = 0;
    for (const auto& [id, list] : sets())
        for (size_t i = 0; i < list.size(); ++i)
        {
            const SpecVoice& v = *list[i];
            if (! v.tone.empty() || v.highCut > 0 || registry().find (v.cabinet) == nullptr) continue;
            Unit a (id), b (v.cabinet);
            a.set ("voice", (double) i);
            b.mic ("mic", v.mic).set ("position", v.position).set ("distance", v.distance).set ("reflections", v.reflections);
            if (v.mic2[0] != 0) b.mic ("mic2", v.mic2).set ("position2", v.position2).set ("distance2", v.distance2).set ("blend", v.blend);
            const Signal x = a.impulse (2048).first, y = b.impulse (2048).first;
            for (size_t k = 0; k < x.size(); ++k) worst = std::max (worst, (double) std::abs (x[k] - y[k]));
            ++n;
        }
    between (std::to_string (n) + " voices, largest difference of a sample, dB", db (worst), -400, -120);
}

void pairings()
{
    std::printf ("\nMatching Cabinet: every type against the block of its cabinet, at the settings that block starts with and at three random ones\n");
    Unit u ("cab.matched");
    const auto& amp = u.info().params[0];
    yes ("Amp Type is the first control and has 21 types", amp.id == "amp" && amp.choices.size() == kSpecPairings.size() && amp.max == 20.0f);
    yes ("no Speaker, Front or Horn", [&] { for (const auto& p : u.info().params) if (p.id == "speaker" || p.id == "front" || p.id == "horn") return false; return true; }());
    Random r; r.s = 2001;
    double worst = 0; std::string where; int options = 0;
    for (size_t i = 0; i < kSpecPairings.size(); ++i)
    {
        Unit one (kSpecPairings[i].cabinet);
        if (amp.choices[i] != kSpecPairings[i].amplifier) yes ("name of type " + std::to_string (i), false);
        for (const auto& p : one.info().params) if (p.id == "speaker" || p.id == "front" || p.id == "horn") ++options;
        for (int k = 0; k < 4; ++k)
        {
            u.defaults(); one.defaults();
            u.set ("amp", (double) i);
            for (size_t n = 1; n < u.info().params.size(); ++n)
            {
                const auto& p = u.info().params[n];
                if (p.id == "level" || p.id == "mix") continue;
                // The block of the cabinet keeps its own speaker, front and horn; everything else is set alike.
                const double v = k == 0 ? one.info().params[(size_t) one.index (p.id)].def : (double) (float) r.in (p.min, p.max);
                u.set (p.id, v); one.set (p.id, v);
            }
            const auto [l, rr] = u.impulse (4096); const auto [ol, orr] = one.impulse (4096);
            double e = 0;
            for (size_t n = 0; n < l.size(); ++n) e = std::max ({ e, (double) std::abs (l[n] - ol[n]), (double) std::abs (rr[n] - orr[n]) });
            if (e > worst) { worst = e; where = kSpecPairings[i].cabinet; }
        }
    }
    between ("cabinets among them with a choice of speaker, front or horn", options, 5, 21);
    between ("largest difference of a sample" + (worst > 0 ? " (" + where + ")" : std::string()) + ", dB", db (worst), -400, -120);

    // The microphones stay where they are when the type changes.
    u.defaults(); u.mic ("mic", "r121").set ("position", 7).set ("distance", 20).set ("amp", 3);
    Unit deep ("cab.deep-412"); deep.mic ("mic", "r121").set ("position", 7).set ("distance", 20);
    const Signal x = u.impulse (2048).first, y = deep.impulse (2048).first;
    double off = 0; for (size_t k = 0; k < x.size(); ++k) off = std::max (off, (double) std::abs (x[k] - y[k]));
    between ("a microphone set before the type was changed stays, dB", db (off), -400, -120);
}

void turning()
{
    std::printf ("\nSwitching while 220 Hz plays\n");
    const Turn nothing = [] (Unit&, double) {};
    for (const auto& [id, list] : sets())
    {
        const int n = (int) list.size();
        clicks (id + ", all voices twice", id, nothing, [n] (Unit& u, double t) { u.set ("voice", std::min (2 * n - 1, (int) (2 * n * t)) % n); }, 2 * n);
    }
    clicks ("Extra Reflections and Amp Damping", "cab.voice-six", nothing, [] (Unit& u, double t) { u.set ("reflections", 100 * t).set ("damping", 50 - 49 * t); }, 40);
    clicks ("Amp Type through all 21", "cab.matched", nothing, [] (Unit& u, double t) { u.set ("amp", std::min (20.0, std::floor (21 * t))); }, 42);
}

void time()
{
    std::printf ("\nTime\n");
    using Clock = std::chrono::steady_clock;
    Unit u ("cab.matched", kFs, 128);
    Signal noise (48000); Random r; for (auto& x : noise) x = (float) r.in (-0.1, 0.1);
    double best = 1.0e9;
    for (int pass = 0; pass < 5; ++pass)
    {
        Signal l = noise, k = noise;
        const auto t0 = Clock::now(); u.run (l.data(), k.data(), 48000); best = std::min (best, std::chrono::duration<double> (Clock::now() - t0).count());
    }
    between ("Matching Cabinet, % of one core", 100 * best, 0, 2);
    double whole = 1.0e9;
    Unit v ("cab.voice-five"); v.set ("voice", 3);
    for (int k = 0; k < 40; ++k) { v.set ("damping", 2 + k); const auto t0 = Clock::now(); v.settle(); whole = std::min (whole, std::chrono::duration<double, std::micro> (Clock::now() - t0).count()); }
    between ("a whole new response with two tone sections, microseconds", whole, 0, 5000);
    const auto t0 = Clock::now(); const auto fx = registry().find ("cab.matched")->create(); fx->prepare (kFs, 512);
    between ("making and preparing the Matching Cabinet, ms", std::chrono::duration<double, std::milli> (Clock::now() - t0).count(), 0, 500);
}
} // namespace

int main()
{
    voices();
    againstCabinets();
    pairings();
    turning();
    time();
    return finish();
}
