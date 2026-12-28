// One key by itself: a bend and a brightness that move one key and not the one beside it (MPE, a string that is bent),
// on all fifteen instruments. SynthKeyTouchTest --table prints what each of them does.
#include "../Source/dsp/core/Effect.h"
#include "../Source/dsp/effects/synth/register.h"

#include <cmath>
#include <algorithm>
#include <complex>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

using namespace mr;
namespace
{
int bad = 0, total = 0; constexpr double kRate = 48000.0;
void check (const std::string& what, bool ok, const std::string& more = {}) { ++total; if (! ok) ++bad; std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", what.c_str(), more.empty() ? "" : "   ", more.c_str()); }
std::string num (double v) { char b[64]; std::snprintf (b, sizeof b, "%.3g", v); return b; }
using K = NoteEvent::Kind; struct Ev { K kind; int note; float value; int at; };

std::vector<float> play (const EffectDef& d, const std::vector<Ev>& all, int length)
{
    auto e = d.create(); e->prepare (kRate, 256); for (size_t i = 0; i < d.info.params.size(); ++i) { const auto& p = d.info.params[i]; float v = p.def; if (p.id == "chorus" || p.id == "ensemble") v = p.min; e->setParameter ((int) i, v); } e->reset(); std::vector<float> y;
    for (int at = 0; at < length; at += 256) { std::vector<float> l (256), r (256); std::vector<NoteEvent> now; for (const auto& x : all) if (x.at >= at && x.at < at + 256) { NoteEvent n; n.kind = x.kind; n.note = (unsigned char) x.note; n.value = x.value; n.offset = x.at - at; now.push_back (n); } Block b; b.left = l.data(); b.right = r.data(); b.numSamples = 256; b.notes = now.data(); b.numNotes = (int) now.size(); e->process (b); for (int i = 0; i < 256; ++i) y.push_back (0.5f * (l[(size_t) i] + r[(size_t) i])); }
    return y;
}
double hzOf (double note) { return 440.0 * std::exp2 ((note - 69.0) / 12.0); }
// How much there is near a note, its octaves above and below counted with it: an instrument may sound an octave lower.
double at (const std::vector<float>& y, double note, int from, int n)
{
    double sum = 0.0; for (const int octave : { -12, 0, 12 }) for (const double off : { -0.12, 0.0, 0.12 }) { const double w = 2.0 * 3.14159265358979 * hzOf (note + octave + off) / kRate; std::complex<double> s = 0; for (int i = 0; i < n; ++i) s += (double) y[(size_t) (from + i)] * (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * i / n)) * std::polar (1.0, -w * i); sum += std::norm (s); } return 10.0 * std::log10 (sum / n + 1.0e-14);
}
double centre (const std::vector<float>& y, int from, int n) { double a = 0, b = 0; for (int i = from + 1; i < from + n; ++i) { const double d = y[(size_t) i] - y[(size_t) i - 1]; a += d * d; b += (double) y[(size_t) i] * y[(size_t) i]; } return std::sqrt (a / std::max (b, 1.0e-20)) * kRate / 6.283185; }
double rms (const std::vector<float>& y, int from, int n) { double s = 0; for (int i = from; i < from + n; ++i) s += (double) y[(size_t) i] * y[(size_t) i]; return std::sqrt (s / n); }
}

int main (int argc, char** argv)
{
    const bool table = argc > 1 && std::strcmp (argv[1], "--table") == 0; Registry reg; registerSynth (reg); check ("fifteen instruments", reg.all().size() == 15);
    const std::set<std::string> single { "synth.acid-line", "synth.three-osc", "synth.patch-panel" }, apart { "synth.eight-drones" };      // apart: its voices have pitches of their own, whatever key it is
    const std::set<std::string> flat { "synth.breath-and-bore" };                                                                  // no brightness of its own
    if (table) std::printf ("instrument               bent key dB   the other dB   dark Hz  as it is  bright Hz\n");
    for (const auto& d : reg.all())
    {
        const auto& id = d->info.id; const int S = 48000, from = 30000, n = 16384; const bool poly = single.count (id) == 0 && apart.count (id) == 0;
        // Two keys, a tritone apart, so that few of their partials meet; the upper one is bent up by a semitone and a half.
        const std::vector<Ev> plain { { K::on, 50, 0.8f, 0 }, { K::on, 56, 0.8f, 200 } }; auto bent = plain; bent.push_back ({ K::keyBend, 56, 1.5f, 6000 }); const auto a = play (*d, plain, S + 4096), b = play (*d, bent, S + 4096);
        if (single.count (id) != 0 || id == "synth.breath-and-bore")
        {
            const auto one = play (*d, { { K::on, 57, 0.8f, 0 } }, S + 4096), up = play (*d, { { K::on, 57, 0.8f, 0 }, { K::keyBend, 57, 1.5f, 6000 } }, S + 4096), other = play (*d, { { K::on, 57, 0.8f, 0 }, { K::keyBend, 50, 1.5f, 6000 } }, S + 4096);
            const double gone = at (one, 57, from, n) - at (up, 57, from, n), come = at (up, 58.5, from, n) - at (one, 58.5, from, n); check (id + ": its key is bent", gone > 12.0 && come > 12.0, num (gone) + " dB gone, " + num (come) + " dB come"); check (id + ":   and not by a key that is not down", one == other);
        }
        else if (poly)
        {
            const double gone = at (a, 56, from, n) - at (b, 56, from, n), come = at (b, 57.5, from, n) - at (a, 57.5, from, n), stays = at (b, 50, from, n) - at (a, 50, from, n); if (table) std::printf ("%-24s %6.1f %6.1f   %6.1f\n", id.c_str(), -gone, come, stays);
            check (id + ": the bent key goes, the one beside it stays", gone > 8.0 && come > 8.0 && std::abs (stays) < 4.0, num (gone) + " dB gone, " + num (come) + " dB come, the other " + num (stays) + " dB");
        }
        else check (id + ": a bend is heard", a != b);
        // From the first sample on, and forgotten with the next note of that key.
        const auto start = play (*d, { { K::on, 57, 0.8f, 0 }, { K::keyBend, 57, 1.5f, 0 }, { K::off, 57, 0.0f, 20000 } }, 24576), late = play (*d, { { K::keyBend, 57, 1.5f, 0 }, { K::on, 57, 0.8f, 0 }, { K::off, 57, 0.0f, 20000 } }, 24576), none = play (*d, { { K::on, 57, 0.8f, 0 }, { K::off, 57, 0.0f, 20000 } }, 24576); check (id + ": a new note starts without the old bend", late == none && start != none);
        if (flat.count (id) == 0)
        {
            double c[3]; int i = 0; for (const float t : { 0.0f, 0.5f, 1.0f }) c[i++] = centre (play (*d, { { K::on, 45, 0.8f, 0 }, { K::keyTimbre, 45, t, 0 } }, 24576), 8000, 12000); if (table) std::printf ("%-24s %34.0f %8.0f %8.0f\n", id.c_str(), c[0], c[1], c[2]); const bool open = id == "synth.cloud-keys", shut = id == "synth.eight-drones"; check (id + (open ? ": CC74 makes it darker; it is as bright as it gets" : shut ? ": CC74 makes it brighter; it is as dark as it gets" : ": CC74 makes it darker and brighter"), (shut || c[0] < 0.97 * c[1]) && (open || c[2] > 1.03 * c[1]), num (c[0]) + " " + num (c[1]) + " " + num (c[2]) + " Hz");
            const auto all = play (*d, { { K::timbre, 0, 1.0f, 0 }, { K::on, 45, 0.8f, 0 } }, 24576); check (id + ":   for all keys as well", centre (all, 8000, 12000) > (open ? 0.97 : 1.03) * c[1]);
        }
        // The furthest it can be asked for, in pieces: nothing breaks.
        std::vector<Ev> wild { { K::on, 45, 1.0f, 0 }, { K::on, 60, 1.0f, 10 }, { K::on, 76, 1.0f, 20 } }; for (int i = 0; i < 300; ++i) { wild.push_back ({ i % 2 ? K::keyBend : K::keyTimbre, i % 3 == 0 ? 45 : i % 3 == 1 ? 60 : 76, i % 2 ? (float) ((i * 37) % 97 - 48) : (float) (i % 5) * 0.25f, 100 + i * 150 }); } wild.push_back ({ K::keyBend, 60, std::numeric_limits<float>::quiet_NaN(), 47000 }); const auto y = play (*d, wild, S + 4096); float top = 0.0f; bool fine = true; for (const float x : y) { top = std::max (top, std::abs (x)); fine = fine && std::isfinite (x); } check (id + ": wild bends stay within bounds", fine && top < 4.0f, num (top));
    }
    std::printf ("\n%d checks, %d failed\n", total, bad); return bad ? 1 : 0;
}
