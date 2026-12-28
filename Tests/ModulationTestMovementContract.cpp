// What the blocks from the studio tremolo to the still detune have to do whatever they
// are: the dials of the specification, tempo, repeatable output, silence after reset,
// one path for two equal sides, and no harm from any setting.
#include "ModulationTestTools.h"

#include <limits>

using namespace modulationtest;

namespace
{
// Dials as in research/specs/modulation.json: id:unit:lowest:highest:default:skew:tempo.
// `note`: a Note dial of ours follows them. `sweep`: settings that make the movement easy to
// follow on a steady tone, null where it is random, not periodic, or not in the tone itself.
struct Row { const char* id; const char* name; const char* reference; bool note; const char* sweep; const char* dials; };
const Row kRows[] {
    { "studio-tremolo", "Studio Tremolo", "", true, "",
      "rate:hertz:0.1:20:5:0.255:sync depth:percent:0:100:70:1:free wave:percent:0:100:30:1:free mode:choice:0:1:0:1:free rise:seconds:0:5:0:1:sync trigger:choice:0:1:1:1:free mix:percent:0:100:100:1:free level:decibel:-12:12:1:1:free" },
    { "follow-panner", "Touch Panner", "", true, "sense=0",
      "speed:hertz:0.05:15:1.5:0.238:sync depth:percent:0:100:80:1:free shape:choice:0:2:1:1:free sense:percent:-100:100:30:1:free mix:percent:0:100:100:1:free level:decibel:-12:12:0:1:free" },
    { "pattern-slicer", "Pattern Slicer", "", true, "",
      "pattern:choice:0:19:0:1:free rate:hertz:0.25:8:2:0.366:sync duty:percent:1:99:50:1:free attack:percent:0:100:50:1:free effect:percent:0:100:100:1:free direct:percent:0:100:0:1:free trigger:choice:0:1:0:1:free level:decibel:-12:12:2:1:free" },
    { "warp-vibe", "Warp Vibe", "", true, "",
      "rate:hertz:0.05:10:1.2:0.255:sync intensity:percent:0:100:60:1:free warp:none:-1:1:0:1:free spread:none:0:10:5:1:free mix:percent:0:100:50:1:free level:decibel:-12:12:0:1:free" },
    { "dynamic-flanger", "Touch Flanger", "MicMix Dynaflanger 265 (one model table names it, another calls the model an original of its maker)", true, nullptr,
      "source:choice:0:2:2:1:free rate:hertz:0.25:4:0.5:0.431:sync depth:percent:0:100:70:1:free manual:percent:0:100:50:1:free recycle:percent:0:100:30:1:free mix:percent:0:100:50:1:free phasing:choice:0:1:0:1:free dynamics:percent:0:100:60:1:free tracking:choice:0:1:0:1:free detector:choice:0:1:0:1:free lag:milliseconds:1:500:40:0.22:free decay:milliseconds:20:2000:300:0.289:free maxdelay:milliseconds:1:12:6.4:1:sync level:decibel:-12:12:0:1:free" },
    { "endless-phaser", "Endless Phaser", "", true, "",
      "speed:hertz:0.01:3:0.15:0.238:sync feedback:percent:0:100:40:1:free direction:choice:0:2:0:1:free mix:percent:0:100:50:1:free width:percent:0:100:60:1:free level:decibel:-12:12:0:1:free" },
    { "warble-filter", "Saucer Warble", "", true, "depth=60",
      "speed:hertz:0.1:12:1.5:0.279:sync depth:percent:0:100:40:1:free freq:hertz:150:3000:700:0.408:free q:ratio:0.5:12:2:0.391:free mix:percent:0:100:70:1:free level:decibel:-12:12:0:1:free" },
    { "twin-sweep", "Twin Sweep", "", true, "",
      "speed:hertz:0.05:12:1.2:0.247:sync depth:percent:0:100:60:1:free freq:hertz:200:3000:800:0.438:free q:ratio:0.7:15:4:0.401:free mix:percent:0:100:60:1:free level:decibel:-12:12:2:1:free" },
    { "tumble-filter", "Tumble Filter", "", true, nullptr,
      "speed:hertz:0.2:16:4:0.302:sync depth:percent:0:100:70:1:free freq:hertz:150:3000:700:0.408:free q:ratio:0.7:15:5:0.401:free mix:percent:0:100:100:1:free level:decibel:-12:12:1:1:free glide:milliseconds:0:50:3:1:free" },
    { "carrier-ring", "Carrier Ring", "", true, nullptr,
      "freq:hertz:1:5000:220:0.162:free depth:percent:0:100:100:1:free shape:choice:0:1:0:1:free amfm:percent:0:100:0:1:free mix:percent:0:100:50:1:free lforate:hertz:0.02:20:1:0.199:sync lfo:percent:0:100:0:1:free lfoshape:choice:0:3:0:1:free amfreq:hertz:0.1:50:5:0.22:free am:percent:0:100:0:1:free level:decibel:-12:12:0:1:free" },
    { "tracking-ring", "Tracking Ring", "", true, nullptr,
      "freq:percent:0:100:50:1:free intelligent:choice:0:1:1:1:free modrate:hertz:0.05:15:1:0.238:sync moddepth:percent:0:100:0:1:free effect:percent:0:100:100:1:free direct:percent:0:100:50:1:free level:decibel:-12:12:-1:1:free" },
    { "ramp-ring", "Ramp Ring", "", false, nullptr,
      "hold:choice:0:1:0:1:free freq:percent:0:100:50:1:free rise:seconds:0.02:5:0.8:0.246:sync fall:seconds:0.02:5:0.5:0.246:sync ring:percent:0:100:80:1:free octave:percent:0:100:30:1:free direct:percent:0:100:70:1:free level:decibel:-12:12:0:1:free" },
    { "frequency-shift", "Frequency Shift", "", false, nullptr,
      "freq:hertz:0:1000:5:0.3:free direction:choice:0:2:0:1:free mix:percent:0:100:50:1:free feedback:percent:0:90:0:1:free level:decibel:-12:12:0:1:free" },
    { "tape-colour", "Tape Colour", "", false, nullptr,
      "wow:percent:0:100:25:1:free saturation:percent:0:100:30:1:free speed:choice:0:2:1:1:free texture:percent:0:100:10:1:free lowcut:hertz:20:500:20:0.387:free highcut:hertz:500:20000:16000:0.348:free level:decibel:-12:12:0:1:free" },
    { "chewed-tape", "Chewed Tape", "", true, nullptr,
      "flutter:percent:0:100:50:1:free feedback:percent:0:90:20:1:free distortion:percent:0:100:30:1:free mix:percent:0:100:100:1:free level:decibel:-12:12:1:1:free speed:hertz:0.05:6:0.5:0.279:sync dropouts:percent:0:100:30:1:free lowcut:hertz:20:800:60:0.348:free highcut:hertz:500:20000:8000:0.348:free" },
    { "take-doubler", "Loose Double", "", false, nullptr,
      "voices:choice:0:3:0:1:free slop:percent:0:100:40:1:free dry:decibel:-60:6:-1:1:free wet:decibel:-60:6:-3:1:free sense:percent:0:100:50:1:free timing:milliseconds:5:50:18:1:sync source:choice:0:1:0:1:free width:percent:0:100:100:1:free highcut:hertz:500:20000:12000:0.348:free" },
    { "still-detune", "Still Detune", "", false, nullptr,
      "detune:cents:-50:50:8:1:free mix:percent:0:100:50:1:free voices:choice:0:1:1:1:free lowcut:hertz:20:800:20:0.348:free highcut:hertz:500:20000:20000:0.348:free level:decibel:-12:12:-1:1:free width:percent:0:100:0:1:free delay:milliseconds:0:40:0:1:sync" },
};

const char* unitName (mr::Unit u)
{
    switch (u)
    {
        case mr::Unit::percent: return "percent"; case mr::Unit::decibel: return "decibel"; case mr::Unit::hertz: return "hertz";
        case mr::Unit::milliseconds: return "milliseconds"; case mr::Unit::seconds: return "seconds"; case mr::Unit::cents: return "cents";
        case mr::Unit::ratio: return "ratio"; case mr::Unit::choice: case mr::Unit::onOff: return "choice"; case mr::Unit::none: return "none";
        default: return "?";
    }
}
std::vector<std::string> split (const std::string& s, char at) { std::vector<std::string> v; std::istringstream i (s); for (std::string w; std::getline (i, w, at);) v.push_back (w); return v; }

bool sameDial (const mr::ParamSpec& p, const std::string& wanted)
{
    const auto w = split (wanted, ':');
    const auto is = [&w] (size_t i, double got) { return std::abs (std::stod (w[i]) - got) < 1.0e-5 * (1.0 + std::abs (got)); };
    return p.id == w[0] && w[1] == unitName (p.unit) && is (2, p.min) && is (3, p.max) && is (4, p.def) && is (5, p.skew) && p.tempoSync == (w[6] == "sync");
}

// Period of what the block does to a tone, from the best match of a stretch with a later one.
double repeatHz (Unit& u, double guess)
{
    const double fs = 48000.0;
    u.settle();
    const std::vector<Complex> y = follow (u.run (sine ((int) ((2.0 + 2.6 / guess) * fs), fs, 700.0, 0.05)).l, fs, 700.0, 2, 48, (int) (2.0 * fs)).v;
    const int lo = (int) (0.7e3 / guess), hi = (int) (1.4e3 / guess), n = (int) (1.1e3 / guess);
    std::vector<double> miss;
    for (int lag = lo; lag <= hi; ++lag) { double e = 0.0; for (int i = 0; i < n && i + lag < (int) y.size(); ++i) e += std::norm (y[(size_t) i] - y[(size_t) (i + lag)]); miss.push_back (e); }
    const size_t k = (size_t) (std::min_element (miss.begin(), miss.end()) - miss.begin());
    double lag = lo + (double) k;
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
} // namespace

int main()
{
    for (const Row& row : kRows)
    {
        const std::string name = row.id;
        Unit u (name);
        const auto& info = u.info();
        const auto dials = split (row.dials, ' ');
        near (name + ": number of dials", (double) info.params.size(), (double) dials.size() + (row.note ? 1 : 0), 0.0);
        std::string wrong;
        for (size_t i = 0; i < dials.size() && i < info.params.size(); ++i) if (! sameDial (info.params[i], dials[i])) wrong += " " + dials[i];
        yes (name + ": dials as specified" + wrong, wrong.empty());
        yes (name + ": name, reference, method and note", info.name == row.name && info.reference == row.reference && ! info.note.empty() && info.method == mr::Method::behavioural);

        // A quarter note at 120 bpm is half a second.
        if (row.note && row.sweep != nullptr)
        {
            { std::istringstream s (row.sweep); for (std::string w; s >> w;) u.set (w.substr (0, w.find ('=')), std::stod (w.substr (w.find ('=') + 1))); }
            u.set ("note", 10).tempo (120.0, true);
            within (name + ": sweep on quarter notes at 120 bpm, Hz", repeatHz (u, 2.0), 2.0, 1.0);
        }

        // The same again after reset(), and in blocks of another length.
        Unit a (name), b (name, 48000.0, 480);
        for (Unit* x : { &a, &b }) { if (name == "ramp-ring") x->set ("hold", 1); x->settle(); }
        const Signal l = noise (48000, 0.2, 3), r = noise (48000, 0.2, 4);
        const Stereo first = a.run (l, r), other = b.run (l, r);
        a.settle();
        const Stereo again = a.run (l, r);
        between (name + ": repeats after reset(), dB", difference (first, again), -400.0, -120.0);
        between (name + ": blocks of 64 against 480, dB", difference (first, other), -400.0, -100.0);
        a.settle();
        between (name + ": nothing left after reset(), dBFS", db (peak (a.run (Signal (4800)).l)), -400.0, -120.0);

        // Equal sides stay equal, and a shared path gives what two would. The filters of the
        // twin sweep and the places of a panner differ on purpose.
        Unit c (name), d (name);
        for (Unit* x : { &c, &d }) { if (name == "ramp-ring") x->set ("hold", 1); x->settle(); }
        const Stereo joined = c.run (l);
        Signal nudged = l; nudged[0] += 1.0e-6f; // enough to keep the sides apart
        const Stereo apart = d.run (l, nudged);
        double worst = 0.0; for (size_t i = 0; i < l.size(); ++i) worst = std::max ({ worst, (double) std::abs (joined.l[i] - apart.l[i]), (double) std::abs (joined.r[i] - apart.r[i]) });
        between (name + ": one path or two, dB", db (worst), -400.0, -70.0);

        // Every dial at either end, with a full-scale square wave.
        Unit e (name, 44100.0, 32);
        bool ok = true; double loudest = 0.0;
        for (int round = 0; round < 12; ++round)
        {
            int k = 0;
            for (const auto& p : info.params) { e.fx().setParameter (k, round == 0 ? p.min : (round == 1 ? p.max : ((round * 7919 + k * 104729) % 3 == 0 ? p.min : ((round + k) % 2 == 0 ? p.max : p.def)))); ++k; }
            Signal s (13230); for (size_t i = 0; i < s.size(); ++i) s[i] = (i / 110) % 2 == 0 ? 1.0f : -1.0f;
            const Stereo out = e.run (s);
            ok = ok && finite (out); loudest = std::max ({ loudest, peak (out.l), peak (out.r) });
        }
        yes (name + ": finite at every end of every dial", ok);
        between (name + ": loudest output there, dBFS", db (loudest), -20.0, 40.0);
        // Something not finite at the input does not stay inside.
        Signal bad (4800, 0.1f); bad[100] = std::numeric_limits<float>::quiet_NaN();
        e.settle(); e.run (bad);
        yes (name + ": recovers from a NaN at the input", finite (e.run (Signal (4800, 0.1f))));

        // The tail it promises, with everything at the far end that could make it long.
        for (const auto& p : info.params) if (p.id == "feedback" || p.id == "recycle") u.set (p.id, p.max);
        u.set (info.params.back().id == "note" ? "note" : info.params[0].id, info.params.back().id == "note" ? 0 : info.params[0].def).settle();
        const double tail = u.fx().tailSeconds();
        const int gone = 9600 + (int) (tail * 48000.0);
        Signal burst = noise (gone + 4800, 0.25, 9); std::fill (burst.begin() + 9600, burst.end(), 0.0f);
        const Stereo rest = u.run (burst);
        between (name + text (": after its tail of %.2f s at most feedback, dB", tail), db (std::max (rms (rest.l, gone, 4800), rms (rest.r, gone, 4800)) / 0.144), -400.0, -60.0);
    }
    return finish();
}
