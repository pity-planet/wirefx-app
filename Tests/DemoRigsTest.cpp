// The two rigs for the feet, played and pressed (Source/plugin/DemoRigs.cpp).
//
// One bass, two parts: foot 1 takes the top away and leaves the low part as it was to the last bit, foot 2 adds the fifth
// to the top alone, the pedal moves the reverb of the top alone, and the two parts rendered one by one add up to what is
// heard live. A guitar over its loop: foot 1 makes the tail longer, foot 2 turns the hands round while the loop goes on
// as it was, foot 3 holds, and what the loop plays is in the sum once.
#include "bench/Signals.h"

#include "../Source/dsp/Catalog.h"
#include "../Source/engine/Engine.h"
#include "../Source/engine/Looper.h"
#include "../Source/plugin/RigMaker.h"
#include "../Source/plugin/DemoRigs.cpp"

#include <cstdio>
#include <functional>

using namespace mr;

namespace
{
constexpr double kRate = 48000.0; constexpr int kBlock = 128;
int total = 0, failed = 0;
void check (const char* name, bool ok, double got) { ++total; failed += ! ok; std::printf ("%s  %-78s %.1f\n", ok ? "ok  " : "FAIL", name, got); }

using Sound = std::array<std::vector<float>, 2>;
std::vector<float> phrase (double seconds, std::initializer_list<double> notes, double each, double length)
{
    std::vector<double> x ((size_t) (seconds * kRate), 0.0); double at = 0.05; for (const double hz : notes) { bench::addPluck (x, kRate, at, at + length, hz, 0.7, 0.16); at += each; }
    std::vector<float> y (x.size()); for (size_t i = 0; i < x.size(); ++i) y[i] = (float) (0.25 * x[i]); return y;
}
// what is played, and what the feet do at which block
Sound render (Engine& e, const std::vector<float>& x, const std::function<void (Engine&, int)>& act = {})
{
    Sound out; for (auto& o : out) o.assign (x.size() / kBlock * kBlock, 0.0f); std::vector<float> none (kBlock, 0.0f), send (kBlock);
    for (size_t at = 0; at + kBlock <= x.size(); at += kBlock)
    {
        if (act) act (e, (int) (at / kBlock)); const float* ins[] { &x[at], &x[at], none.data(), none.data(), none.data(), none.data() }; float* outs[] { &out[0][at], &out[1][at], send.data(), send.data() };
        AudioIO io; io.inputs = ins; io.numInputs = 6; io.outputs = outs; io.numOutputs = 4; io.numSamples = kBlock; e.process (io); if (at % (kBlock * 40) == 0) e.collectGarbage();
    }
    return out;
}
std::unique_ptr<Engine> engine (const Registry& r, const RigState& rig) { auto e = std::make_unique<Engine> (r); GlobalSettings g; g.limiter = false; e->setGlobals (g); e->prepare (kRate, kBlock); e->load (rig); return e; }
double level (const Sound& s, double from, double to) { double sum = 0; const auto a = (size_t) (from * kRate), b = std::min (s[0].size(), (size_t) (to * kRate)); for (const auto& c : s) for (size_t i = a; i < b; ++i) sum += (double) c[i] * c[i]; return 10.0 * std::log10 (sum / (2.0 * (double) (b - a)) + 1e-20); }
Sound minus (const Sound& a, const Sound& b) { Sound r = a; for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < std::min (a[c].size(), b[c].size()); ++i) r[c][i] = a[c][i] - b[c][i]; return r; }
Sound plus (const Sound& a, const Sound& b) { Sound r = a; for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < std::min (a[c].size(), b[c].size()); ++i) r[c][i] = a[c][i] + b[c][i]; return r; }
double tone (const Sound& s, double hz, double from, double to) { double re = 0, im = 0; const auto a = (size_t) (from * kRate), b = (size_t) (to * kRate); for (size_t i = a; i < b; ++i) { const double w = 2.0 * dsp::kPi * hz * (double) i / kRate, v = 0.5 * ((double) s[0][i] + s[1][i]) * (0.5 - 0.5 * std::cos (2.0 * dsp::kPi * (double) (i - a) / (double) (b - a))); re += v * std::cos (w); im += v * std::sin (w); } return 20.0 * std::log10 (4.0 * std::sqrt (re * re + im * im) / (double) (b - a) + 1e-12); }
using S = Binding::Source;
void press (Engine& e, int foot) { e.moveControl (S::footswitch, foot - 1, 1.0f); e.moveControl (S::footswitch, foot - 1, 0.0f); }
}

int main()
{
    Registry registry; registerAll (registry); std::vector<StarterRig> all; demoRigs (registry, all); check ("two rigs", all.size() == 2, (double) all.size()); if (all.size() != 2) return 1;
    {
        const auto& rig = all[0].rig; const auto x = phrase (6.0, { 55.0, 82.41, 73.42, 98.0, 55.0 }, 0.9, 0.8); auto lowOnly = rig, topOnly = rig; lowOnly.rows[1].mute = true; topOnly.rows[0].mute = true;
        const auto live = render (*engine (registry, rig), x), low = render (*engine (registry, lowOnly), x), top = render (*engine (registry, topOnly), x);
        check ("the two parts one by one add up to what is heard live, dB of the difference", level (minus (live, plus (low, top)), 0, 6) < level (live, 0, 6) - 90.0, level (minus (live, plus (low, top)), 0, 6) - level (live, 0, 6));
        check ("  and the top is a part worth hearing, dB beside the low one", std::abs (level (top, 0, 5) - level (low, 0, 5)) < 12.0, level (top, 0, 5) - level (low, 0, 5));
        auto quiet = engine (registry, rig); press (*quiet, 1); const auto off = render (*quiet, x); check ("foot 1 takes the top away: the low part alone, dB of the difference", level (minus (off, low), 1.0, 6) < level (low, 0, 6) - 90.0, level (minus (off, low), 1.0, 6) - level (low, 0, 6));
        press (*quiet, 1); check ("  a second press brings it back", quiet->state().blocks[2].values[6] > 0.5f, quiet->state().blocks[2].values[6]);
        // One long A: the octave is 110 Hz, its fifth 165. In the low part that partial is there anyway, so only the top is looked at.
        const auto a = phrase (3.0, { 55.0 }, 1.0, 2.8); const auto plain = render (*engine (registry, topOnly), a); auto fifth = engine (registry, topOnly); press (*fifth, 2); const auto both = render (*fifth, a); check ("foot 2 adds a voice to the top, dB more at its fifth", tone (both, 165.0, 0.6, 2.2) > tone (plain, 165.0, 0.6, 2.2) + 12.0, tone (both, 165.0, 0.6, 2.2) - tone (plain, 165.0, 0.6, 2.2));
        auto under = engine (registry, lowOnly); press (*under, 2); under->moveControl (S::expression, 0, 1.0f); const auto same = render (*under, x); check ("  neither foot 2 nor the pedal reaches the low part, dB of the difference", level (minus (same, low), 0, 6) < level (low, 0, 6) - 120.0, level (minus (same, low), 0, 6) - level (low, 0, 6));
        auto heel = engine (registry, topOnly), toe = engine (registry, topOnly); heel->moveControl (S::expression, 0, 0.0f); toe->moveControl (S::expression, 0, 1.0f); const auto dry = render (*heel, a), wet = render (*toe, a); check ("the pedal moves the reverb of the top, dB of the difference", level (minus (wet, dry), 0.5, 3) > level (dry, 0.5, 3) - 6.0, level (minus (wet, dry), 0.5, 3) - level (dry, 0.5, 3));
        const auto mono = [] (const Sound& s) { Sound m = s; for (size_t i = 0; i < s[0].size(); ++i) m[0][i] = m[1][i] = 0.5f * (s[0][i] + s[1][i]); return m; }; check ("  in mono no part gets lost, dB", level (mono (live), 0, 6) > level (live, 0, 6) - 3.0, level (mono (live), 0, 6) - level (live, 0, 6));
    }
    {
        const auto& rig = all[1].rig; const auto x = phrase (7.0, { 220.0, 329.63, 293.66 }, 0.6, 0.55); auto shortTail = engine (registry, rig), longTail = engine (registry, rig); press (*longTail, 1); const auto s = render (*shortTail, x), l = render (*longTail, x);
        check ("foot 1 makes the tail longer, dB two seconds after the strings beside the playing", level (l, 3.6, 4.2) > level (s, 3.6, 4.2) + 40.0 && level (l, 3.6, 4.2) > level (l, 0.3, 1.8) - 40.0, level (l, 3.6, 4.2) - level (l, 0.3, 1.8));
        // Held for as long as the foot is down: three seconds after the string has stopped it is still there, and it goes when the foot goes.
        auto hold = engine (registry, rig); const auto y = phrase (10.0, { 220.0 }, 1.0, 2.0); const int down = (int) (1.2 * kRate / kBlock), up = (int) (6.0 * kRate / kBlock); const auto h = render (*hold, y, [&] (Engine& e, int k) { if (k == down) e.moveControl (S::footswitch, 2, 1.0f); if (k == up) e.moveControl (S::footswitch, 2, 0.0f); });
        check ("foot 3 holds the chord, dB between second 4 and second 5.5", std::abs (level (h, 5.2, 5.8) - level (h, 3.6, 4.2)) < 2.0 && level (h, 5.2, 5.8) > level (h, 0.3, 1.0) - 30.0, level (h, 5.2, 5.8) - level (h, 3.6, 4.2)); check ("  and lets it go, dB", level (h, 9.0, 9.9) < level (h, 5.2, 5.8) - 40.0, level (h, 9.0, 9.9) - level (h, 5.2, 5.8));

        // The loop: recorded behind the rig, then the hands play over it, forward and turned round.
        const auto riff = phrase (2.0, { 110.0, 164.81, 146.83 }, 0.55, 0.45); std::vector<float> first = riff; first.resize ((size_t) (12.0 * kRate), 0.0f); const auto hands = phrase (5.0, { 440.0, 392.0, 329.63, 523.25 }, 0.8, 0.7); const std::vector<float> silence (hands.size(), 0.0f);
        const auto run = [&] (bool playing, bool loop, bool turned)
        {
            auto e = engine (registry, rig); Looper::Settings set = e->looper().settings(); set.follow = Looper::Follow::off; set.quantise = Looper::Quantise::off; set.position = Looper::Position::afterGrid; e->looper().setSettings (set);
            render (*e, first, [&] (Engine& q, int k) { if (k == 0) q.looper().perform (Looper::Action::record, 0); if (k == 750) q.looper().perform (Looper::Action::play, 0); });
            if (! loop) e->looper().perform (Looper::Action::clear, 0); if (turned) e->moveControl (S::footswitch, 1, 1.0f); return render (*e, playing ? hands : silence);
        };
        const auto loopAlone = run (false, true, false), handsAlone = run (true, false, false), over = run (true, true, false), turnedAlone = run (true, false, true), turnedOver = run (true, true, true);
        check ("there is a loop, dBFS", level (loopAlone, 0.5, 4.5) > -50.0, level (loopAlone, 0.5, 4.5));
        check ("loop and hands are in the sum once, dB of the difference", level (minus (over, plus (loopAlone, handsAlone)), 0.1, 4.5) < level (over, 0.1, 4.5) - 60.0, level (minus (over, plus (loopAlone, handsAlone)), 0.1, 4.5) - level (over, 0.1, 4.5));
        check ("foot 2 turns the hands round, dB of the difference", level (minus (turnedAlone, handsAlone), 0.5, 4.5) > level (handsAlone, 0.5, 4.5) - 3.0, level (minus (turnedAlone, handsAlone), 0.5, 4.5) - level (handsAlone, 0.5, 4.5));
        check ("  and the loop goes on as it was, dB of the difference", level (minus (minus (turnedOver, turnedAlone), loopAlone), 0.1, 4.5) < level (loopAlone, 0.1, 4.5) - 60.0, level (minus (minus (turnedOver, turnedAlone), loopAlone), 0.1, 4.5) - level (loopAlone, 0.1, 4.5));
        auto back = engine (registry, rig); back->moveControl (S::footswitch, 1, 1.0f); const bool there = back->state().blocks[0].values[0] > 0.5f; back->moveControl (S::footswitch, 1, 0.0f); check ("  the foot goes up and the hands are forward again", there && back->state().blocks[0].values[0] < 0.5f, back->state().blocks[0].values[0]);
    }
    std::printf ("%d checks, %d failed\n", total, failed); return failed != 0;
}
