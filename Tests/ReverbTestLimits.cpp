// Where a reverb is easily wrong and nobody looks: at the ends of the knobs, long after
// the last note, while something is switched, at 192 kHz.
#include "ReverbTestTools.h"
#include "../Source/dsp/effects/reverb/Springs.h"

#include <random>

using namespace reverbtest;

namespace
{
using Knobs = std::vector<std::pair<const char*, double>>;
std::string text (const std::string& id, const Knobs& knobs)
{
    std::string s = id;
    for (const auto& [k, v] : knobs) { char t[48]; std::snprintf (t, sizeof t, ", %s %.4g", k, v); s += t; }
    return s;
}
void turn (Unit& u, const Knobs& knobs) { for (const auto& [k, v] : knobs) u.set (k, v); }

// --- after the last note -------------------------------------------------------------
// Three seconds of noise, then silence. The tail has to fall all the time, from two
// seconds on at no less than three quarters of the speed that tailSeconds() promises.
struct Fall { double db, least, rise; };
Fall fall (Unit& u)
{
    u.reset(); u.run (noise (3.0, 48000.0, 0.1, 21));
    const double told = u.fx().tailSeconds(), seconds = std::clamp (told + 1.0, 6.0, 20.0);
    const Pair p = u.run (Signal ((size_t) (48000 * seconds), 0.0));
    const double first = energy (p, 1.0, 2.0);
    double last = powerDb (first), rise = -999.0;
    for (double t = 2.0; t + 1.0 <= seconds; t += 1.0) { const double e = powerDb (energy (p, t, t + 1.0)); if (last > -150.0) rise = std::max (rise, e - last); last = e; }
    return { first > 1.0e-14 ? last - powerDb (first) : -999.0, std::max (-0.75 * 60.0 * (seconds - 2.0) / std::max (told, 0.2), -90.0), rise };
}
void falls (const std::string& id, const Knobs& knobs)
{
    Unit u (id, 48000.0, 480); u.wet(); turn (u, knobs);
    const Fall f = fall (u);
    between (text (id, knobs) + ": fall in dB", f.db, -1000.0, f.least);
    between (text (id, knobs) + ": and never a louder second", f.rise, -1000.0, 0.2);
}

void endings()
{
    // An octave of nothing is nothing: an offset that comes out of the voice in step with
    // what went in may not build up.
    for (double pitch : { 0.0, 1.0 }) for (double damping : { 0.0, 10.0 }) falls ("reverb.overtone", { { "decay", 15 }, { "damping", damping }, { "pitch", pitch }, { "modulation", 0 } });
    for (double tone : { 0.0, 10.0 }) falls ("reverb.octave-haze", { { "decay", 20 }, { "intensity", 100 }, { "tone", tone } });
    // Springs whose treble is to last nearly as long as the rest.
    for (double decay : { 1.0, 2.13, 6.0 }) falls ("reverb.boxed-springs", { { "decay", decay }, { "tone", 9 } });
    falls ("reverb.combo-spring", { { "time", 10 }, { "highdamp", -50 }, { "lowdamp", -50 } });
    falls ("reverb.drip-tank", { { "drip", 100 }, { "springs", 3 } });
    falls ("reverb.loose-coil", { { "length", 10 }, { "tension", 0 }, { "tone", 10 } });

    // And every block with its knobs anywhere, often at their ends.
    std::mt19937 dice (77);
    for (const auto& id : all())
    {
        Fall worst { -999.0, 0.0, -999.0 };
        for (int trial = 0; trial < 2; ++trial)
        {
            Unit u (id, 48000.0, 480);
            for (const auto& p : u.info().params)
            {
                static const std::vector<std::string> leave { "hold", "trails", "carryover", "level", "level1", "level2", "mix", "dry", "wet", "direct", "lowcut", "highcut", "hicut", "locut" };
                if (std::find (leave.begin(), leave.end(), p.id) != leave.end()) continue;
                const int kind = (int) (dice() % 5); const double r = kind < 2 ? 0.0 : (kind < 4 ? 1.0 : (double) (dice() % 1001) / 1000.0);
                const bool seconds = p.unit == mr::Unit::seconds;
                u.set (p.id, p.unit == mr::Unit::choice ? std::floor (r * ((double) p.choices.size() - 0.001)) : (seconds ? p.min * std::pow ((double) p.max / p.min, r) : p.min + r * (p.max - p.min)));
            }
            u.wet();
            const Fall f = fall (u);
            if (f.db - f.least > worst.db - worst.least) { worst.db = f.db; worst.least = f.least; }
            worst.rise = std::max (worst.rise, f.rise);
        }
        between (id + ": knobs anywhere, fall in dB", worst.db, -1000.0, worst.least);
        between (id + ": and never a louder second", worst.rise, -1000.0, 0.5);
    }

    // The block has to run as long as something is to be heard.
    const auto told = [] (const std::string& id, const Knobs& knobs)
    {
        Unit u (id); u.wet(); turn (u, knobs); u.reset();
        const Pair in = u.run (noise (0.6, 48000.0, 0.1, 9));
        const double says = u.fx().tailSeconds();
        const Pair p = u.run (Signal ((size_t) (48000 * (1.6 * says + 1.0)), 0.0));
        double top = 0.1 * energy (in, 0.5, 0.6), heard = 0.0;
        for (double t = 0.0; t + 0.01 < (double) p.size() / 48000.0; t += 0.01) { const double e = energy (p, t, t + 0.01); top = std::max (top, e); if (e > 1.0e-6 * top) heard = t + 0.01; }
        between (text (id, knobs) + ": heard for, against tailSeconds()", heard / says, 0.0, 1.05);
    };
    told ("reverb.glint-bloom", { { "decay", 0.9 }, { "feedback", 28 }, { "delay", 420 }, { "predelay", 58 } });
    told ("reverb.shaped-tail", { { "decay", 2 }, { "shape", 7 }, { "diffusion", 100 }, { "predelay", 250 }, { "latedry", 100 } });
    told ("reverb.slow-bloom", { { "decay", 2 }, { "rise", 2 }, { "lowgain", 7.5 } });
    told ("reverb.boxed-springs", { { "decay", 2.13 }, { "tone", 9 } });
    told ("reverb.octave-haze", { { "decay", 5 }, { "intensity", 100 }, { "tone", 10 } });
}

// Every kind of coil and every decay at the rates that change the inner one: a pass may
// never give back more than it takes.
void springs()
{
    using namespace mr::reverb;
    std::vector<std::pair<Coil, bool>> coils;
    for (const Coil& c : { Coil { 0.033, 4100 }, Coil { 0.041, 4500 }, Coil { 0.024, 5200 }, Coil { 0.031, 5600 }, Coil { 0.038, 5000 }, Coil { 0.046, 5400 } }) coils.push_back ({ c, false });
    for (double turns : { 200.0, 700.0 }) for (double hz : { 2600.0, 5400.0 }) coils.push_back ({ { kCoilConstant * turns / hz, hz }, true });
    for (double fs : { 44100.0, 48000.0 })
    {
        double worst = -999.0; std::string where;
        for (const auto& [coil, exact] : coils) for (double t : { 0.3, 2.0, 10.0 }) for (double high : { 0.2, 0.6, 0.98 })
        {
            SpringBank bank; bank.prepare (fs, 0.1, 1, exact); bank.set (&coil, 1); bank.decay (0, t, 1.0, high); bank.settle();
            const double one = 0.5 + 0.3 * t, two = one + std::max (0.5, 0.4 * t); double a = 0.0, b = 0.0; float y[4] {};
            for (int i = 0; i < (int) (fs * (two + 0.25)); ++i)
            {
                bank.process (i == 0 ? 0.5f : 0.0f, y);
                const double s = i / fs, e = (double) y[0] * y[0];
                if (s >= one && s < one + 0.25) a += e;
                if (s >= two) b += e;
            }
            const double off = a < 1.0e-16 ? -999.0 : powerDb (b / a) + std::min (60.0, 0.75 * 60.0 * (two - one) / t); // dB above three quarters of the wanted fall
            if (off > worst) { worst = off; char s[64]; std::snprintf (s, sizeof s, "%.0f ms, %.0f Hz, %.1f s, %.2f", 1000.0 * coil.seconds, coil.transition, t, high); where = s; }
        }
        between ("springs at " + std::to_string ((int) fs) + " Hz: slowest fall against three quarters of the wanted one, dB (" + where + ")", worst, -999.0, 0.0);
    }
}

// --- while something is switched -------------------------------------------------------
// Sound from the last time a part was in use may not come back with it.
void oldSound()
{
    const auto check = [] (const std::string& id, const char* knob, double there, double away, const Knobs& knobs)
    {
        Unit u (id); u.wet(); turn (u, knobs); u.set (knob, there).reset();
        u.run (noise (0.5, 48000.0, 0.1)); u.set (knob, away);
        u.run (noise (9.0, 48000.0, 1.0e-7, 3)); u.set (knob, there); // so quiet that nothing is heard, but not silence
        const Pair p = u.run (noise (0.6, 48000.0, 1.0e-7, 4));
        double top = 0.0; for (size_t i = 0; i < p.size(); ++i) top = std::max ({ top, std::abs (p.l[i]), std::abs (p.r[i]) });
        between (id + ": " + knob + " there and back, old sound, dBFS", db (top), -400.0, -100.0);
    };
    check ("reverb.near-air", "size", 1, 2, {}); check ("reverb.near-air", "size", 0, 1, {});
    check ("reverb.halo", "type", 0, 1, { { "decay", 0.3 } }); check ("reverb.halo", "type", 1, 0, { { "decay", 0.3 } });
    check ("reverb.interval-tank", "mode", 0, 1, { { "decay", 0.5 } }); check ("reverb.interval-tank", "mode", 1, 0, { { "decay", 0.5 } });
    check ("reverb.overtone", "pitch", 0, 1, { { "decay", 1 } });
    check ("reverb.two-spaces", "type1", 0, 1, { { "time1", 0.3 }, { "time2", 0.3 } });
    check ("reverb.slow-bloom", "rise", 2, 0, { { "decay", 0.3 } });
    check ("reverb.warm-room", "size", 1, 0, {}); check ("reverb.motion-hall", "size", 2, 0, { { "decay", 0.3 } });
}

// A low tone sounds, a knob jumps from end to end. What appears above 4 kHz and belongs
// to neither end is a click.
void clicks()
{
    const auto top = [] (Signal s, double from, double to)
    {
        for (double q : { 0.541196, 1.306563 }) Biquad::make (Biquad::high, 48000.0, 4000.0, q).run (s);
        double m = 0.0; for (size_t i = (size_t) (from * 48000); i < std::min (s.size(), (size_t) (to * 48000)); ++i) m = std::max (m, std::abs (s[i]));
        return m;
    };
    const auto check = [&top] (const std::string& id, const char* knob, const Knobs& knobs = {})
    {
        double still = 0.0; Pair p { {}, {}, 48000.0 };
        const Unit probe (id); const auto& spec = probe.info().params[(size_t) probe.index (knob)];
        const int ends = spec.unit == mr::Unit::choice ? (int) spec.choices.size() : 2;
        const auto place = [&] (int k) { return spec.unit == mr::Unit::choice ? (double) (k % ends) : (double) (k % 2 ? spec.max : spec.min); };
        for (int k = 0; k < ends; ++k) { Unit u (id); turn (u, knobs); u.set (knob, place (k)).reset(); const Pair q = u.run (sine (1.8, 48000.0, 330.0, 0.1)); still = std::max ({ still, top (q.l, 1.2, 1.7), top (q.r, 1.2, 1.7) }); }
        Unit u (id); turn (u, knobs); u.set (knob, place (0)).reset();
        const Signal tone = sine (3.0, 48000.0, 330.0, 0.1);
        for (size_t at = 0, k = 0; at < tone.size(); ++k)
        {
            const size_t end = std::min (tone.size(), at + (k == 0 ? 57600u : 8640u));
            if (k > 0) u.set (knob, place ((int) k));
            const Pair q = u.run (Signal (tone.begin() + (long long) at, tone.begin() + (long long) end));
            p.l.insert (p.l.end(), q.l.begin(), q.l.end()); p.r.insert (p.r.end(), q.r.begin(), q.r.end()); at = end;
        }
        between (id + ": " + knob + " from end to end, click against the tone, dB", db (std::max (0.0, std::max (top (p.l, 1.1, 2.9), top (p.r, 1.1, 2.9)) - 2.0 * still) / 0.1), -400.0, -35.0);
    };
    for (const char* id : { "reverb.combo-spring", "reverb.boxed-springs", "reverb.brown-tank" }) check (id, std::string (id) == "reverb.combo-spring" ? "time" : "decay");
    check ("reverb.combo-spring", "highdamp"); check ("reverb.drip-tank", "drip");
    check ("reverb.near-air", "size"); check ("reverb.near-air", "diffusion"); check ("reverb.halo", "type"); check ("reverb.interval-tank", "mode"); check ("reverb.interval-tank", "pitchmix");
    check ("reverb.two-spaces", "type1"); check ("reverb.two-spaces", "type2"); check ("reverb.two-spaces", "duckpost", { { "ducksens", 80 } });
    check ("reverb.warm-room", "size"); check ("reverb.warm-room", "duckpost", { { "ducksens", 80 } }); check ("reverb.warm-room", "tone");
    check ("reverb.slow-bloom", "ducking"); check ("reverb.slow-bloom", "rise"); check ("reverb.big-space", "ducking");
    check ("reverb.shaped-tail", "diffusion"); check ("reverb.shaped-tail", "decay", { { "latedry", 100 } }); check ("reverb.shaped-tail", "shape");
    check ("reverb.sky-wash", "spread"); check ("reverb.swirl-hall", "density"); check ("reverb.motion-room", "diffusion"); check ("reverb.twin-voice", "density"); check ("reverb.motion-hall", "size");
    check ("reverb.brown-tank", "tone"); check ("reverb.brown-tank", "mixer"); check ("reverb.brown-tank", "dwell"); check ("reverb.loose-coil", "tension"); check ("reverb.overtone", "pitch");
}

// --- high rates and full scale ------------------------------------------------------------
void high()
{
    for (const auto& id : all())
    {
        Unit u (id, 192000.0), v (id); plain (u); plain (v);
        // Quiet noise instead of a pulse: the drives of the springs bend a pulse in another way at every rate.
        const auto level = [] (Unit& x)
        {
            x.reset(); Signal s = noise (1.5, x.fs(), 0.003 * std::sqrt (x.fs() / 48000.0), 6);
            const Pair p = x.run (s); Signal l = p.l, r = p.r;
            for (double q : { 0.541196, 1.306563 }) for (Signal* y : { &l, &r }) { Biquad::make (Biquad::low, x.fs(), 5000.0, q).run (*y); Biquad::make (Biquad::high, x.fs(), 200.0, q).run (*y); }
            return powerDb ((energy (l, x.fs(), 0.3, 1.5) + energy (r, x.fs(), 0.3, 1.5)) / x.fs());
        };
        close (id + ": level at 192 kHz against 48 kHz, dB", level (u) - level (v), 0.0, 1.0);
        // A square wave at full scale, then the decay.
        Signal s ((size_t) 96000); for (size_t i = 0; i < s.size(); ++i) s[i] = (i / 960) % 2 ? 1.0 : -1.0;
        u.reset(); const Pair p = u.run (s);
        double top = 0.0; for (size_t i = 0; i < p.size(); ++i) top = std::max ({ top, std::abs (p.l[i]), std::abs (p.r[i]) });
        between (id + ": square wave at full scale and 192 kHz, largest sample", top, 0.0, 8.0);
    }
}

// --- as voiced -------------------------------------------------------------------------------
// The colour of every reverb and how its energy is spread over time, against what they
// were when all other checks were made. Nothing here comes from an original; the table
// is there so that a filter or a level that changes by accident does not go unnoticed.
// Numbers: 63 Hz to 8 kHz in third octaves against 1 kHz, then the share of the energy in
// the first 5, 30 and 100 ms, all in dB.
constexpr double kVoiceHz[7] { 63, 125, 250, 500, 2000, 4000, 8000 };
std::array<double, 10> voiceOf (const std::string& id)
{
    Unit u (id); u.wet();
    double wait = 0.0;
    if (const int i = u.find ("predelay"); i >= 0) { wait = u.info().params[(size_t) i].min; u.set ("predelay", wait); }
    if (u.find ("highcut") >= 0) u.set ("highcut", 20000);
    Pair h = u.impulse (4.0, 0.05);
    const auto cut = (size_t) (48.0 * wait);
    for (Signal* s : { &h.l, &h.r }) s->erase (s->begin(), s->begin() + (long long) cut);
    if (u.find ("mixer") >= 0) for (Signal* s : { &h.l, &h.r }) std::fill (s->begin(), s->begin() + 960, 0.0); // the dry sound
    const auto band = [&h] (double hz) { return powerDb (energy (third (h.l, 48000.0, hz), 48000.0, 0.0, 4.0) + energy (third (h.r, 48000.0, hz), 48000.0, 0.0, 4.0)); };
    std::array<double, 10> v {};
    const double middle = band (1000.0), all = energy (h, 0.0, 4.0);
    for (size_t b = 0; b < 7; ++b) v[b] = band (kVoiceHz[b]) - middle;
    const double until[3] { 0.005, 0.030, 0.100 };
    for (size_t t = 0; t < 3; ++t) v[7 + t] = std::max (-40.0, powerDb (energy (h, 0.0, until[t]) / all));
    return v;
}
void voices()
{
    static const std::vector<std::pair<std::string, std::array<double, 10>>> table
    {
        { "reverb.open-hall", { -13.1, -6.3, -3.8, -2.7, 3.5, 4.7, 2.9, -10.6, -7.4, -1.8 } },
        { "reverb.mellow-hall", { -9.5, -6.0, -3.0, -0.9, -0.6, -3.6, -8.2, -40.0, -40.0, -11.9 } },
        { "reverb.motion-hall", { -12.9, -8.3, -4.5, -1.7, 2.7, 3.7, 3.4, -40.0, -24.2, -3.6 } },
        { "reverb.big-space", { -9.7, -8.0, -5.1, -2.4, 0.7, 0.5, 0.4, -40.0, -40.0, -8.5 } },
        { "reverb.long-space", { -6.3, -5.8, -2.4, -4.1, 1.7, 2.4, 1.5, -40.0, -40.0, -11.2 } },
        { "reverb.swirl-hall", { -11.7, -8.1, -3.8, -2.0, 2.5, 3.6, 3.4, -40.0, -40.0, -4.0 } },
        { "reverb.orbit-hall", { -11.3, -8.9, -4.8, -2.6, 2.6, 2.9, -2.1, -40.0, -15.2, -4.2 } },
        { "reverb.sky-wash", { -14.8, -9.8, -6.4, -2.2, 0.2, -0.5, -2.0, -40.0, -40.0, -22.1 } },
        { "reverb.deep-cavern", { -9.0, -8.7, -5.7, -2.8, 0.9, 1.7, 1.5, -40.0, -40.0, -1.7 } },
        { "reverb.warm-room", { -14.6, -11.7, -8.8, -6.3, 1.2, 3.4, 4.1, -4.9, -0.8, -0.0 } },
        { "reverb.off-mic", { -16.8, -12.8, -7.3, -2.9, 3.9, 5.6, 3.7, -6.0, -0.6, -0.1 } },
        { "reverb.motion-room", { -4.3, -3.0, -1.0, -1.3, 1.5, 4.8, 4.3, -8.3, -3.1, -0.6 } },
        { "reverb.near-air", { -12.2, -8.8, -8.4, -2.9, 2.1, 4.6, 5.2, -40.0, -2.6, -0.1 } },
        { "reverb.small-space", { -10.1, -12.3, -5.1, -3.1, 2.6, 4.9, 5.3, -7.4, -1.1, -0.1 } },
        { "reverb.echo-chamber", { -11.5, -8.3, -7.5, 0.4, 4.3, 7.2, 3.5, -5.7, -1.1, -0.4 } },
        { "reverb.stairwell", { -6.1, -10.8, -5.0, -2.7, 3.0, 4.2, 4.0, -7.8, -3.6, -1.4 } },
        { "reverb.tiled-bath", { -3.1, -5.4, -6.6, -3.1, 4.3, 4.3, 5.8, -4.2, -0.6, -0.2 } },
        { "reverb.bright-sheet", { -10.7, -9.4, -6.7, -2.8, 3.5, 6.5, 7.6, -6.9, -6.8, -2.9 } },
        { "reverb.motion-plate", { -11.6, -9.2, -6.5, -1.5, 2.9, 5.0, 5.1, -20.2, -5.0, -1.5 } },
        { "reverb.studio-plate", { -13.5, -11.0, -6.7, -2.7, 2.6, 4.4, 1.8, -23.5, -9.0, -2.4 } },
        { "reverb.twin-loop", { -12.6, -9.4, -6.1, -3.0, 2.2, 3.0, 1.0, -40.0, -16.1, -5.1 } },
        { "reverb.quick-sheet", { -12.1, -9.8, -6.7, -2.5, 2.6, 4.9, 4.6, -40.0, -19.3, -3.7 } },
        { "reverb.two-spaces", { -14.1, -10.1, -7.7, -5.0, 1.7, 3.6, 3.9, -6.5, -2.1, -1.0 } },
        { "reverb.combo-spring", { -45.4, -25.4, -13.6, -5.0, 2.9, -2.0, -27.6, -40.0, -29.3, -4.4 } },
        { "reverb.brown-tank", { -29.9, -15.6, -10.0, -5.5, 6.1, 3.3, -23.8, -40.0, -27.8, -4.1 } },
        { "reverb.drip-tank", { -21.7, -8.5, -4.8, -1.8, 5.8, 9.5, -18.0, -40.0, -25.0, -3.5 } },
        { "reverb.boxed-springs", { -13.8, -9.4, -5.6, -3.1, 2.5, 1.0, -37.6, -40.0, -12.5, -4.1 } },
        { "reverb.loose-coil", { -16.1, -10.3, -7.5, -2.5, 2.3, -3.3, -33.9, -40.0, -9.2, -3.2 } },
        { "reverb.slow-bloom", { -10.7, -4.7, -4.8, -2.6, 0.0, -2.0, -5.1, -40.0, -40.0, -33.4 } },
        { "reverb.glint-bloom", { -12.7, -8.1, -5.5, -2.7, 1.7, 2.6, 1.1, -40.0, -40.0, -17.5 } },
        { "reverb.shaped-tail", { -11.1, -10.2, -6.1, -2.9, 3.0, 5.4, 6.4, -40.0, -40.0, -22.6 } },
        { "reverb.repeat-haze", { -5.6, -16.1, -5.5, -1.4, 2.8, 3.3, 3.4, -23.6, -6.5, -2.4 } },
        { "reverb.grain-pad", { -14.0, -7.2, -6.1, -1.9, 2.7, 4.4, 4.8, -40.0, -40.0, -9.1 } },
        { "reverb.twin-voice", { -12.6, -8.9, -6.5, -3.0, 2.7, 5.5, 6.7, -40.0, -40.0, -5.2 } },
        { "reverb.halo", { -12.5, -10.3, -6.0, -2.1, 2.7, 3.9, 3.2, -40.0, -40.0, -8.4 } },
        { "reverb.interval-tank", { -11.4, -8.6, -6.8, -3.3, 1.8, 3.4, -0.5, -40.0, -25.6, -8.6 } },
        { "reverb.octave-haze", { -12.1, -10.2, -5.9, -3.0, 2.1, 3.0, 2.3, -40.0, -40.0, -13.9 } },
        { "reverb.overtone", { -11.9, -9.4, -5.6, -3.0, 2.2, 3.8, 3.8, -40.0, -18.1, -6.7 } },
        { "reverb.event-horizon", { -10.0, -8.1, -4.4, -3.5, 2.6, 4.1, 3.0, -40.0, -40.0, -24.5 } }
    };
    for (const auto& id : all())
    {
        const auto v = voiceOf (id);
        const auto listed = std::find_if (table.begin(), table.end(), [&id] (const auto& a) { return a.first == id; });
        if (listed == table.end()) { yes (id + ": is in the table of voices", false); continue; }
        double colour = 0.0, spread = 0.0;
        for (size_t k = 0; k < 7; ++k) colour = std::max (colour, std::abs (v[k] - listed->second[k]));
        for (size_t k = 7; k < 10; ++k) spread = std::max (spread, std::abs (v[k] - listed->second[k]));
        between (id + ": colour, largest difference to the table, dB", colour, 0.0, 1.0);
        between (id + ": energy over time, largest difference to the table, dB", spread, 0.0, 0.7);
    }
}

// --- as loud as the others -------------------------------------------------------------------
void loudness()
{
    // Four strummed chords at -18 dBFS, with the knobs as they come and with the reverb alone.
    Signal x (48000 * 6);
    for (size_t bar = 0; bar < 4; ++bar) for (double hz : { 110.0, 164.81, 220.0, 277.18, 329.63 }) for (int n = 1; n < 24; ++n)
        for (size_t i = 0; i < 72000; ++i) { const double t = (double) i / 48000.0; x[72000 * bar + i] += std::sin (2.0 * kPi * hz * n * t + n) * std::exp (-t * (1.5 + 0.004 * hz * n)) / n; }
    double e = 0.0; for (double v : x) e += v * v / (double) x.size();
    for (double& v : x) v *= fromDb (-18.0) / std::sqrt (e);
    const double in = powerDb (2.0 * energy (x, 48000.0, 1.5, 6.0));
    // What the reverbs alone are balanced to, dB against the input.
    static const std::vector<std::pair<std::string, double>> alone 
    {
        { "reverb.open-hall", 3.1 }, { "reverb.mellow-hall", 1.9 }, { "reverb.motion-hall", -2.5 }, { "reverb.big-space", -0.8 }, { "reverb.long-space", 1.0 },
        { "reverb.swirl-hall", 1.1 }, { "reverb.orbit-hall", -1.5 }, { "reverb.sky-wash", 0.5 }, { "reverb.deep-cavern", -2.8 }, { "reverb.warm-room", 2.9 },
        { "reverb.off-mic", 2.3 }, { "reverb.motion-room", -0.1 }, { "reverb.near-air", -1.3 }, { "reverb.small-space", -0.2 }, { "reverb.echo-chamber", -0.9 },
        { "reverb.stairwell", -1.9 }, { "reverb.tiled-bath", -2.5 }, { "reverb.bright-sheet", 3.0 }, { "reverb.motion-plate", -1.5 }, { "reverb.studio-plate", -1.1 },
        { "reverb.twin-loop", -2.4 }, { "reverb.quick-sheet", 0.9 }, { "reverb.two-spaces", 4.2 }, { "reverb.combo-spring", 1.6 }, { "reverb.brown-tank", -0.7 },
        { "reverb.drip-tank", -0.5 }, { "reverb.boxed-springs", -2.9 }, { "reverb.loose-coil", 4.9 }, { "reverb.slow-bloom", -0.6 }, { "reverb.glint-bloom", 1.1 },
        { "reverb.shaped-tail", -1.9 }, { "reverb.repeat-haze", -0.3 }, { "reverb.grain-pad", -2.4 }, { "reverb.twin-voice", 3.5 }, { "reverb.halo", -1.5 },
        { "reverb.interval-tank", -0.3 }, { "reverb.octave-haze", -3.5 }, { "reverb.overtone", -1.2 }, { "reverb.event-horizon", 1.5 }
    };
    for (const auto& id : all())
    {
        Unit u (id); u.reset();
        close (id + ": as it comes, level against bypass, dB", powerDb (energy (u.run (x), 1.5, 6.0)) - in, 0.0, 3.0);
        Unit w (id); w.wet().reset();
        const double got = powerDb (energy (w.run (x), 1.5, 6.0)) - in;
        const auto listed = std::find_if (alone.begin(), alone.end(), [&id] (const auto& a) { return a.first == id; });
        if (listed == alone.end()) yes (id + ": is in the table of levels", false); else close (id + ": the reverb alone, dB", got, listed->second, 1.0);
    }
}
} // namespace

int main (int argc, char** argv)
{
    const std::string part = argc > 1 ? argv[1] : "";
    const auto wanted = [&part] (const char* name) { return part.empty() || part == name; };
    if (wanted ("endings")) endings();
    if (wanted ("springs")) springs();
    if (wanted ("old")) oldSound();
    if (wanted ("clicks")) clicks();
    if (wanted ("high")) high();
    if (wanted ("loudness")) { loudness(); voices(); }
    if (part == "table") for (const auto& id : all()) { std::printf ("        { \"%s\", {", id.c_str()); const auto v = voiceOf (id); for (size_t k = 0; k < v.size(); ++k) std::printf ("%s %.1f", k ? "," : "", v[k]); std::printf (" } },\n"); }
    return finish();
}
