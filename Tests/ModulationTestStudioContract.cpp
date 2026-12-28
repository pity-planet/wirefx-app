// What blocks 19 to 36 have to do whatever they model: identity and dials of the
// specification, tempo, repeatable output, silence after reset, one circuit for two
// equal sides, a true tail, and no harm from any setting.
#include "ModulationTestTools.h"

#include <limits>

using namespace modulationtest;

namespace
{
// Dials in the order of the specification with unit, range and default, additions of ours
// behind the semicolon. `prepare` makes the sweep easy to see.
struct Row { const char* id; const char* name; const char* reference; const char* dials; const char* noteDial; const char* prepare; };
const Row kRows[] {
    { "trem-pan", "Seesaw Trem-Pan", "Boss PN-2",
      "rate:hertz:0.07:7.7:2.5 depth:percent:0:100:70 mode:4:0 level:decibel:-12:12:1 duty:percent:10:90:50 edge:percent:0:100:50 spread:degrees:0:180:0;note:19:0", "note", "" },
    { "crossover-tremolo", "Crossover Tremolo", "",
      "speed:hertz:0.1:15:4 depth:percent:0:100:80 bass:hertz:100:3000:700 treble:hertz:100:3000:700 wave:percent:0:100:0 duty:percent:10:90:50 mix:percent:0:100:100 level:decibel:-12:12:0 phase:degrees:0:180:0;note:19:0", "note", "bass=300 treble=300" },
    { "step-tremolo", "Four Step Chopper", "Lightfoot Labs Goatkeeper",
      "speed:hertz:0.17:16:2 depth:percent:0:100:100 wave:6:0 duty:percent:5:95:50 pattern:switch:0 level:decibel:-12:12:2 step1:19:3 step2:19:4 step3:19:5 step4:19:6 edge:milliseconds:0.2:20:2 spread:degrees:0:180:0;note:19:0", "note", "" },
    { "rotary-tall", "Tall Rotary Cabinet", "Leslie 122",
      "speed:3:0 drive:none:0:10:2 hornlevel:decibel:-24:6:0 drumlevel:decibel:-24:6:0 distance:percent:0:100:40 mix:percent:0:100:100 ramp:ratio:0.25:4:1 slow:hertz:0.2:2:0.8 fast:hertz:3:10:6.67 spread:degrees:0:180:120 depth:percent:0:100:100 level:decibel:-12:12:0 headroom:decibel:-12:12:0", nullptr, "" },
    { "rotary-short", "Short Rotary Cabinet", "Leslie 145",
      "speed:3:0 drive:none:0:10:2 hornlevel:decibel:-24:6:0 drumlevel:decibel:-24:6:0 distance:percent:0:100:40 mix:percent:0:100:100 ramp:ratio:0.25:4:1 slow:hertz:0.2:2:0.8 fast:hertz:3:10:6.67 spread:degrees:0:180:120 depth:percent:0:100:100 level:decibel:-12:12:0 headroom:decibel:-12:12:0", nullptr, "" },
    { "rotary-drum", "Single Drum Rotary", "Fender Vibratone (Leslie 16)",
      "speed:3:0 drive:none:0:10:0 tone:none:0:10:5 distance:percent:0:100:30 mix:percent:0:100:100 ramp:ratio:0.25:4:1 slow:hertz:0.2:2:0.667 fast:hertz:3:10:5.67 spread:degrees:0:180:90 depth:percent:0:100:100 level:decibel:-12:12:0 headroom:decibel:-12:12:0", nullptr, "" },
    { "rotary-three", "Three Horn Tower", "Yamaha RA-200",
      "speed:2:0 slow:hertz:0.2:3:0.9 fast:hertz:3:10:6.5 drive:none:0:10:1 mix:percent:0:100:100 level:decibel:-12:12:0 ramp:seconds:0.2:8:1.5 drift:percent:0:100:30 separation:percent:0:100:60 wobble:percent:0:100:10 rotor2:decibel:-60:6:0 rotor3:decibel:-60:6:0 lowcut:hertz:20:500:20 highcut:hertz:1000:20000:12000 headroom:decibel:-12:12:0", nullptr, "" },
    { "rotary-free", "Free Rotary", "",
      "speed:2:0 slow:hertz:0.1:3:0.8 fast:hertz:2:12:6.7 balance:percent:0:100:50 drive:percent:0:100:15 distance:percent:0:100:40 rise:seconds:0.1:10:2 fall:seconds:0.1:10:3 level:decibel:-60:12:0 direct:percent:0:100:0", nullptr, "" },
    { "studio-chorus", "Studio Chorus", "",
      "rate:hertz:0.05:10:0.8 depth:percent:0:100:45 effect:percent:0:100:100 mode:4:2 predelay:milliseconds:0:40:4 wave:2:1 direct:percent:0:100:100 lowcut:hertz:20:800:20 highcut:hertz:500:20000:20000 rate2:hertz:0.05:10:0.6 depth2:percent:0:100:45 predelay2:milliseconds:0:40:6 effect2:percent:0:100:100 wave2:2:1 lowcut2:hertz:20:800:20 highcut2:hertz:500:20000:20000 level:decibel:-12:12:-2 spread:degrees:0:180:0;note:19:0", "note", "depth=100" },
    { "sweet-chorus", "Velvet Chorus", "",
      "rate:hertz:0.05:10:0.6 depth:percent:0:100:45 effect:percent:0:100:80 sweet:percent:0:100:30 bell:percent:0:100:20 predelay:milliseconds:0:40:5 wave:2:1 lowcut:hertz:20:800:20 highcut:hertz:500:20000:20000 output:2:1 direct:percent:0:100:100 level:decibel:-12:12:-2;note:19:0", "note", "depth=100 sweet=0" },
    { "split-chorus", "Split Chorus", "",
      "xover:hertz:100:4000:500 lowrate:hertz:0.05:10:0.5 lowdepth:percent:0:100:30 highrate:hertz:0.05:10:0.9 highdepth:percent:0:100:55 direct:percent:0:100:100 lowpre:milliseconds:0:40:6 highpre:milliseconds:0:40:3 lowlevel:percent:0:100:70 highlevel:percent:0:100:80 level:decibel:-12:12:-2;lownote:19:0 highnote:19:0", "highnote", "xover=100 highdepth=100" },
    { "voices-chorus", "Choir Chorus", "",
      "rate:hertz:0.05:10:0.7 depth:percent:0:100:45 voices:3:1 mix:percent:0:100:45 lowcut:hertz:20:800:20 shelf:decibel:-12:12:0 level:decibel:-12:12:0 width:percent:0:100:80;note:19:0", "note", "depth=100" },
    { "still-water-chorus", "Still Water Chorus", "Roland SDD-320 Dimension D",
      "sw1:switch:1 sw2:switch:0 sw3:switch:0 sw4:switch:0 mix:percent:0:100:50 level:decibel:-12:12:0 input:2:0 noise:percent:0:100:0;note:19:0", "note", "" },
    { "mirror-chorus", "Mirror Chorus", "Ampeg Liquifier",
      "rate:hertz:0.05:10:0.6 depth:percent:0:100:50 mix:percent:0:100:50 type:2:0 headroom:decibel:-12:12:0 level:decibel:-12:12:0 spread:degrees:0:180:0;note:19:0", "note", "depth=100 type=1" },
    { "three-line-chorus", "Three Line Chorus", "Dytronics CS-5 Tri-Stereo Chorus",
      "rate:hertz:0.03:7.45:0.5 left:percent:0:100:50 centre:percent:0:100:35 right:percent:0:100:50 mix:percent:0:100:50 lfo:4:0 enhance:4:0 output:2:1 level:decibel:-12:12:-1;note:19:0", "note", "left=100 centre=100" },
    { "studio-flanger", "Studio Flanger", "",
      "rate:hertz:0.02:10:0.25 depth:percent:0:100:60 resonance:percent:0:100:40 manual:percent:0:100:50 effect:percent:0:100:100 direct:percent:0:100:100 voicing:2:0 wave:2:0 separation:degrees:0:180:0 step:hertz:0:20:0 turbo:switch:0 lowdamp:decibel:-24:0:0 highdamp:decibel:-24:0:0 lowcut:hertz:20:800:20 highcut:hertz:500:20000:20000 level:decibel:-12:12:-2;note:19:0", "note", "" },
    { "studio-phaser", "Studio Phaser", "",
      "rate:hertz:0.01:20:0.4 depth:cents:0:10800:3600 stages:7:1 resonance:percent:0:100:30 centre:hertz:100:4000:750 mix:percent:0:100:50 separation:degrees:0:180:0 wave:2:0 step:hertz:0:20:0 biphase:switch:0 voicing:2:0 lowdamp:decibel:-24:0:0 highdamp:decibel:-24:0:0 lowcut:hertz:20:800:20 highcut:hertz:500:20000:20000 level:decibel:-12:12:0;note:19:0", "note", "" },
    { "studio-vibrato", "Studio Vibrato", "",
      "rate:hertz:0.1:20:4.2 depth:cents:0:100:20 wave:2:0 rise:seconds:0:5:0 trigger:switch:1 colour:percent:0:100:0 mix:percent:0:100:100 level:decibel:-12:12:0;note:19:0", "note", "depth=100 mix=50" },
};

const char* unitName (mr::Unit u)
{
    switch (u)
    {
        case mr::Unit::percent:      return "percent";
        case mr::Unit::decibel:      return "decibel";
        case mr::Unit::hertz:        return "hertz";
        case mr::Unit::milliseconds: return "milliseconds";
        case mr::Unit::seconds:      return "seconds";
        case mr::Unit::cents:        return "cents";
        case mr::Unit::ratio:        return "ratio";
        case mr::Unit::degrees:      return "degrees";
        default:                     return "none";
    }
}
std::string describe (const mr::ParamSpec& p)
{
    char s[160];
    if (p.unit == mr::Unit::choice)     std::snprintf (s, sizeof s, "%s:%d:%g", p.id.c_str(), (int) p.choices.size(), p.def);
    else if (p.unit == mr::Unit::onOff) std::snprintf (s, sizeof s, "%s:switch:%g", p.id.c_str(), p.def);
    else                                std::snprintf (s, sizeof s, "%s:%s:%g:%g:%g", p.id.c_str(), unitName (p.unit), p.min, p.max, p.def);
    return s;
}

// Rate at which the block repeats itself: the lag, between 0.7 and 1.4 times the guess, at
// which the demodulated tone looks most like itself.
double repeatHz (Unit& u, double guess)
{
    const double fs = 48000.0;
    u.settle();
    const Track t = follow (u.run (sine ((int) ((2.0 + 2.6 / guess) * fs), fs, 700.0, 0.01)).l, fs, 700.0, 2, 48, (int) (2.0 * fs));
    const std::vector<Complex>& y = t.v;
    const int lo = (int) (0.7e3 / guess), hi = (int) (1.4e3 / guess), n = (int) (1.1e3 / guess);
    double best = 1.0e30, scale = 0.0; int at = 1; std::vector<double> miss;
    for (int i = 1; i < n; ++i) scale += std::norm (y[(size_t) i] - y[(size_t) i - 1]);
    for (int lag = lo; lag <= hi; ++lag)
    {
        double e = 0.0;
        for (int i = 0; i < n && i + lag < (int) y.size(); ++i) e += std::norm (y[(size_t) i] - y[(size_t) (i + lag)]);
        miss.push_back (e);
        if (e < best) { best = e; at = lag; }
    }
    if (scale <= 0.0) return 0.0;
    double lag = at; const size_t k = (size_t) (at - lo);
    if (k > 0 && k + 1 < miss.size()) lag += 0.5 * (miss[k - 1] - miss[k + 1]) / (miss[k - 1] - 2.0 * miss[k] + miss[k + 1]);
    return 1000.0 / lag;
}
double difference (const Stereo& a, const Stereo& b)
{
    double e = 0.0, p = 1.0e-30;
    for (size_t i = 0; i < a.l.size(); ++i) { e += std::pow ((double) a.l[i] - b.l[i], 2.0) + std::pow ((double) a.r[i] - b.r[i], 2.0); p += std::pow ((double) a.l[i], 2.0) + std::pow ((double) a.r[i], 2.0); }
    return 10.0 * std::log10 (e / p + 1.0e-30);
}
bool finite (const Stereo& s) { for (const auto* c : { &s.l, &s.r }) for (float v : *c) if (! std::isfinite (v)) return false; return true; }

void check (const Row& row, size_t place)
{
    const std::string name = row.id;
    Unit u (name);
    const auto& info = u.info();
    std::string wanted = row.dials, got;
    for (char& c : wanted) if (c == ';') c = ' ';
    bool sync = true;
    for (const auto& p : info.params)
    {
        got += (got.empty() ? "" : " ") + describe (p);
        if (p.unit == mr::Unit::hertz && (p.id.find ("rate") != std::string::npos || p.id == "speed" || p.id == "slow" || p.id == "fast" || p.id == "step")) sync = sync && p.tempoSync;
        if (p.unit == mr::Unit::seconds || p.id.find ("predelay") == 0) sync = sync && p.tempoSync;
    }
    if (got != wanted) std::printf ("      %s\n      %s\n", got.c_str(), wanted.c_str());
    yes (name + ": dials, units, ranges and defaults as specified", got == wanted);
    yes (name + ": rates and times follow the tempo", sync);
    yes (name + ": name, reference, method and note", info.name == row.name && info.reference == row.reference && ! info.note.empty() && info.method == mr::Method::behavioural && info.category == "Modulation");
    mr::Registry all; mr::registerModulation (all);
    yes (name + ": at its place in the specification", place < all.all().size() && all.all()[place]->info.id == info.id);

    if (row.noteDial != nullptr) // a quarter note at 120 bpm is half a second
    {
        { std::istringstream s (row.prepare); for (std::string w; s >> w;) u.set (w.substr (0, w.find ('=')), std::stod (w.substr (w.find ('=') + 1))); }
        u.set (row.noteDial, 10).tempo (120.0, true);
        within (name + ": sweep on quarter notes at 120 bpm, Hz", repeatHz (u, 2.0), 2.0, 1.0);
    }

    // The same again after reset(), and in blocks of another length.
    Unit a (name), b (name, 48000.0, 480);
    const Signal l = noise (24000, 0.2, 3), r = noise (24000, 0.2, 4);
    a.settle(); b.settle();
    const Stereo first = a.run (l, r), other = b.run (l, r);
    a.settle();
    const Stereo again = a.run (l, r);
    between (name + ": repeats after reset(), dB", difference (first, again), -400.0, -120.0);
    between (name + ": blocks of 64 against 480, dB", difference (first, other), -400.0, -100.0);
    a.settle();
    between (name + ": nothing left after reset(), dBFS", db (peak (a.run (Signal (4800)).l)), -400.0, -60.0);

    // Two equal sides against two that the block has to treat as different.
    Unit c (name), d (name);
    c.settle(); d.settle();
    const Stereo joined = c.run (l);
    Signal nudged = l; nudged[0] += 1.0e-6f;
    const Stereo split = d.run (l, nudged);
    double worst = 0.0; for (size_t i = 0; i < l.size(); ++i) worst = std::max ({ worst, (double) std::abs (joined.l[i] - split.l[i]), (double) std::abs (joined.r[i] - split.r[i]) });
    between (name + ": equal sides together or apart, dB", db (worst), -400.0, -70.0);

    // The tail is not longer than the block says.
    c.settle();
    Signal burst = noise (4800, 0.5, 9); burst.resize (4800 + (size_t) (48000.0 * c.fx().tailSeconds()) + 4800, 0.0f);
    const Stereo rang = c.run (burst);
    between (name + ": left after tailSeconds(), dB", db ((peak (rang.l, (int) rang.l.size() - 4800, 4800) + 1.0e-9) / peak (rang.l)), -400.0, -60.0);

    // In silence the output ends at nothing, or at a number that costs the processor no extra time.
    c.settle(); c.run (noise (4800, 0.5, 2));
    c.run (Signal (48000 * 3));
    const Stereo end = c.run (Signal (4800));
    int slow = 0; for (const auto* side : { &end.l, &end.r }) for (float v : *side) slow += v != 0.0f && std::abs (v) < std::numeric_limits<float>::min();
    between (name + ": subnormal numbers after three seconds of silence", slow, 0, 0);

    // Every dial at either end, with a full-scale square wave.
    Unit e (name, 44100.0, 32);
    bool ok = true; double loudest = 0.0;
    for (int round = 0; round < 12; ++round)
    {
        int k = 0;
        for (const auto& p : info.params) { e.fx().setParameter (k, round == 0 ? p.min : (round == 1 ? p.max : ((round * 7919 + k * 104729) % 3 == 0 ? p.min : ((round + k) % 2 == 0 ? p.max : p.def)))); ++k; }
        Signal s (8820); for (size_t i = 0; i < s.size(); ++i) s[i] = (i / 110) % 2 == 0 ? 1.0f : -1.0f;
        const Stereo out = e.run (s);
        ok = ok && finite (out); loudest = std::max ({ loudest, peak (out.l), peak (out.r) });
    }
    yes (name + ": finite at every end of every dial", ok);
    between (name + ": loudest output there, dBFS", db (loudest), -20.0, 40.0);
    Signal bad (4800, 0.1f); bad[100] = std::numeric_limits<float>::quiet_NaN();
    e.settle(); e.run (bad);
    yes (name + ": recovers from a NaN at the input", finite (e.run (Signal (4800, 0.1f))));

    // Other sample rates: the same average tone.
    double at48 = 0.0;
    for (double fs : { 48000.0, 44100.0, 96000.0 })
    {
        Unit f (name, fs);
        f.settle();
        const Stereo y = f.run (sine ((int) (2.6 * fs), fs, 700.0, 0.05));
        const double level = db (std::hypot (rms (y.l, (int) (0.1 * fs), (int) (2.5 * fs)), rms (y.r, (int) (0.1 * fs), (int) (2.5 * fs))));
        if (fs == 48000.0) at48 = level; else near (name + text (": level of 700 Hz at %.1f kHz against 48 kHz, dB", fs / 1000.0), level - at48, 0.0, 0.3);
    }
}
} // namespace

// With a number: only that third of the blocks.
int main (int argc, char** argv)
{
    const int part = argc > 1 ? std::atoi (argv[1]) : -1;
    size_t place = 18;
    for (const Row& row : kRows) { if (part < 0 || (int) (place % 3) == part) check (row, place); ++place; }
    return finish();
}
