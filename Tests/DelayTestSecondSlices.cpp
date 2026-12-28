// Captured pieces and slices: delay.fourshot and shards, against the numbers of the
// specification.
#include "DelayTestSecondTools.h"
using namespace delaytest;

namespace
{
const double fs = 48000.0;
int ms (double t) { return (int) std::lround (0.001 * t * fs); }

void fourshot()
{
    std::printf ("--- delay.fourshot\n");
    Unit u ("delay.fourshot");
    const auto x = noise ((int) fs, 0.2, 5);
    u.settle(); const auto off = u.run (x);
    yes ("Trigger off: output equals input", off.l == x && off.r == x);

    // A click 10 ms before the switch: it lies near the end of the caught quarter and is
    // heard once per shot, from the switch on.
    const auto shots = [&] (double time, double bpm, int note, double duty, double rate, double feedback, int length)
    {
        Unit v ("delay.fourshot", rate);
        v.tempo (bpm).set ("time", time).set ("note", note).set ("duty", duty).set ("direct", 0).set ("feedback", feedback).settle();
        const int at = (int) (0.6 * rate);
        Signal l = pulse (at + length, 0.5, at - (int) (0.090 * rate)), r = l;
        v.run (l.data(), r.data(), at);
        v.set ("trigger", 1);
        v.run (l.data() + at, r.data() + at, length);
        return Signal (l.begin() + at, l.end());
    };
    const auto spots = [] (const Signal& s, double least) { std::vector<double> v; for (int i = 1; i + 1 < (int) s.size(); ++i) if (std::abs (s[(size_t) i]) > least && std::abs (s[(size_t) i]) >= std::abs (s[(size_t) i - 1])) v.push_back (i); return v; };
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const auto hits = spots (shots (500, 120, 0, 60, rate, 0, (int) (0.5 * rate)), 0.4);
        const std::string r = " at " + std::to_string ((int) rate) + " Hz";
        between ("500 ms: shots per group" + r, (double) hits.size(), 4, 4);
        double worst = 0; for (size_t k = 1; k < hits.size(); ++k) worst = std::max (worst, std::abs ((hits[k] - hits[0]) * 1000 / rate - 125.0 * (double) k));
        between ("they come every 125 ms, largest error, ms" + r, worst, 0, 0.1);
        // The piece begins 125 ms before the switch and is heard 125 ms later: the click after 35 ms.
        near ("the first one, ms after the switch" + r, hits[0] * 1000 / rate, 35, 0.1);
    }
    for (auto [bpm, want] : { std::pair { 120.0, 125.0 }, std::pair { 150.0, 100.0 } })
    {
        const auto hits = spots (shots (900, bpm, 10, 100, fs, 0, (int) (0.5 * fs)), 0.4);
        near ("Note 1/4 at " + std::to_string ((int) bpm) + " bpm: sixteenths, ms", (hits.at (3) - hits.at (0)) / 48 / 3, want, 0.1);
    }
    {   // An odd time: no drift against the clock over 40 groups.
        Unit v ("delay.fourshot");
        v.set ("time", 333.3).set ("duty", 100).set ("feedback", 100).set ("direct", 0).settle();
        Signal l = pulse ((int) (14 * fs), 0.5, ms (30)), r = l;
        v.run (l.data(), r.data(), ms (80)); v.set ("trigger", 1); v.run (l.data() + ms (80), r.data() + ms (80), (int) (13.9 * fs));
        const auto hits = spots (l, 0.4);
        near ("333.3 ms, held for 13.9 s: number of shots", (double) hits.size(), std::floor (13.9 / 0.083325), 1);
        near ("the last of them against the grid, ms", (hits.back() - hits.front()) / 48 - 83.325 * (double) (hits.size() - 1), 0, 0.1);
        near ("Feedback 100: the piece stays as it is, dB", db (std::abs (l[(size_t) hits.back()]) / std::abs (l[(size_t) hits.front()])), 0, 0.01);
    }
    // Duty: how long each shot sounds, at half height.
    const auto open = [&] (double duty)
    {
        Unit v ("delay.fourshot");
        v.set ("duty", duty).set ("direct", 0).set ("feedback", 0).set ("trigger", 1);
        v.settle(); // from here on the shots start with the first sample
        Signal l ((size_t) (4 * fs), 0.25f), r = l;
        v.run (l.data(), r.data(), (int) l.size());
        int n = 0; const int from = ms (2000), all = ms (500);
        for (int i = from; i < from + all; ++i) if (l[(size_t) i] > 0.125f) ++n;
        return n / 48.0 / 4;
    };
    near ("Duty 50: each shot sounds for, ms", open (50), 62.5, 0.05 * 62.5);
    near ("Duty 20, ms", open (20), 25, 0.05 * 25);
    near ("Duty 80, ms", open (80), 100, 0.05 * 100);
    between ("Duty 100: nearly without a gap, ms", open (100), 123, 125);
    // A new piece every four shots, and Feedback: what stays of the old one.
    {
        Unit v ("delay.fourshot");
        const auto run = [&] (double feedback)
        {
            v.set ("time", 400).set ("duty", 100).set ("direct", 0).set ("feedback", feedback).set ("trigger", 0).settle();
            // 1 kHz until the switch, 3 kHz behind it.
            Signal l = sine (ms (200), fs, 1000, 0.2); const auto more = sine (ms (1400), fs, 3000, 0.2); l.insert (l.end(), more.begin(), more.end());
            Signal r = l;
            v.run (l.data(), r.data(), ms (200)); v.set ("trigger", 1); v.run (l.data() + ms (200), r.data() + ms (200), ms (1400));
            return l;
        };
        auto y = run (0);
        const auto at = [&] (int shot, double hz) { return level (y, ms (200 + 100 * shot + 5), ms (90), fs, hz) - db (0.2); };
        near ("shot 1 carries what was played before the switch, dB", at (0, 1000), 0, 0.3);
        near ("shot 4 still does, dB", at (3, 1000), 0, 0.3);
        near ("shot 5 carries what was played meanwhile, dB", at (4, 3000), 0, 0.3);
        between ("and nothing of the old piece, dB", at (4, 1000), -300, -60);
        y = run (60);
        near ("Feedback 60: the old piece in shot 5, dB", at (4, 1000), db (0.6), 0.3);
        near ("and the new one, dB", at (4, 3000), db (0.8), 0.3);
        near ("the old piece in shot 9, dB", at (8, 1000), db (0.36), 0.3);
    }
    {   // Released: silence within 5 ms. A new time waits for the next group.
        Unit v ("delay.fourshot");
        v.set ("direct", 0).set ("trigger", 1).settle();
        v.run (noise ((int) fs, 0.2, 5)); v.set ("trigger", 0);
        const auto y = v.run (noise ((int) fs, 0.2, 6)).l;
        between ("released: anything after 5 ms", peak (y, ms (5.1)), 0, 0);
        v.set ("time", 400).set ("duty", 100).set ("feedback", 0).settle();
        Signal l ((size_t) (2 * fs), 0.2f), r = l;
        v.run (l.data(), r.data(), ms (150)); v.set ("trigger", 1); v.run (l.data() + ms (150), r.data() + ms (150), ms (150));
        v.set ("time", 800); v.run (l.data() + ms (300), r.data() + ms (300), ms (1700));
        // The dips between the shots show where they begin.
        std::vector<double> dips; for (int i = ms (170); i < ms (1900); ++i) if (l[(size_t) i] < 0.02f && l[(size_t) i - 1] >= 0.02f) dips.push_back (i / 48.0 - 150);
        double worst = 0; const double want[] { 100, 200, 300, 400, 600, 800, 1000 };
        for (size_t k = 0; k < 7 && k < dips.size(); ++k) worst = std::max (worst, std::abs (dips[k] - want[k]));
        between ("Time 400 to 800 ms in the second shot: later shots begin on the old grid, then on the new one, ms", dips.size() < 7 ? 1e9 : worst, 0, 1);
    }
}

void shards()
{
    std::printf ("--- delay.shards\n");
    Unit u ("delay.shards");
    const auto plain = [&]() -> Unit& { u.defaults(); return single (u).set ("shuffle", 0).set ("octaves", 0).set ("reverse", 0).set ("drift", 0).set ("smooth", 0); };
    const auto calm = [] (Unit& v) { single (v).set ("shuffle", 0).set ("octaves", 0).set ("reverse", 0); };
    for (double rate : { 44100.0, 48000.0, 96000.0 }) near ("no chances: plain delay at " + std::to_string ((int) rate) + " Hz, ms", firstRepeatMs ("delay.shards", 500, 120, calm, rate), 500, 0.05);
    near ("1/4 at 150 bpm, ms", firstRepeatMs ("delay.shards", 400, 150, [&] (Unit& v) { calm (v); v.set ("note", 10); }), 400, 0.1);
    plain().set ("smooth", 100).settle();
    {
        const auto x = noise ((int) (2 * fs), 0.2, 3); const auto y = u.run (x).l;
        double worst = 0; for (int i = ms (500); i < (int) y.size(); ++i) worst = std::max (worst, (double) std::abs (y[(size_t) i] - x[(size_t) (i - ms (500))]));
        between ("no chances, Smoothing 100: still a plain delay, largest error", worst, 0, 1.0e-6);
    }
    // Same input, same deal: with Seq Drift 0 also from pass to pass.
    u.defaults(); single (u).set ("drift", 0).set ("smooth", 0).settle();
    const auto one = noise (ms (500), 0.2, 9);
    Signal many; for (int k = 0; k < 6; ++k) many.insert (many.end(), one.begin(), one.end());
    const auto a = u.run (many).l; u.settle(); const auto b = u.run (many).l;
    yes ("two runs of the same input are identical", a == b);
    {
        double worst = 0; for (int i = ms (1010); i < ms (2500); ++i) worst = std::max (worst, (double) std::abs (a[(size_t) i + (size_t) ms (500)] - a[(size_t) i])); // from the third pass on: octave slices reach into the one before
        between ("Seq Drift 0: every pass is dealt alike, largest difference", worst, 0, 1.0e-6);
        u.set ("drift", 100).settle(); const auto c = u.run (many).l;
        double other = 0; for (int i = ms (1010); i < ms (2500); ++i) other = std::max (other, (double) std::abs (c[(size_t) i + (size_t) ms (500)] - c[(size_t) i]));
        between ("Seq Drift 100: every pass is dealt anew, largest difference", other, 0.1, 1);
    }

    // Which slice is heard where: every slice of the input has a height of its own.
    const auto dealt = [&] (double shuffle, int passes, int divisions, int choice)
    {
        u.defaults(); single (u).set ("octaves", 0).set ("reverse", 0).set ("drift", 100).set ("smooth", 0).set ("shuffle", shuffle).set ("div", choice).set ("time", 200).settle();
        const int slice = ms (200) / divisions;
        Signal x ((size_t) (ms (200) * (passes + 1)));
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.05f * (float) (((int) i / slice) % divisions + 1);
        const auto y = u.run (x).l;
        std::vector<int> source;
        for (int k = divisions; k < divisions * (passes + 1); ++k) source.push_back ((int) std::lround (y[(size_t) (k * slice + slice * 3 / 4)] / 0.05) - 1);
        return source;
    };
    for (double chance : { 50.0, 20.0 })
    {
        const auto s = dealt (chance, 125, 8, 4);
        int moved = 0, wrong = 0; std::vector<int> from (8);
        for (size_t k = 0; k < s.size(); ++k) { if (s[k] < 0 || s[k] > 7) { ++wrong; continue; } if (s[k] != (int) k % 8) ++moved; ++from[(size_t) s[k]]; }
        const double sigma = 100 * std::sqrt (chance / 100 * (1 - chance / 100) / 1000);
        near ("Shuffle " + std::to_string ((int) chance) + ": slices moved out of 1000, %", moved / 10.0, chance, 3 * sigma + 0.3);
        between ("slices that are none of the eight", wrong, 0, 0);
        between ("rarest source out of 1000", *std::min_element (from.begin(), from.end()), 85, 125);
    }
    for (auto [choice, n] : { std::pair { 0, 2 }, std::pair { 6, 16 } })
    {
        const auto s = dealt (100, 60, n, choice);
        int stayed = 0, wrong = 0; for (size_t k = 0; k < s.size(); ++k) { if (s[k] == (int) k % n) ++stayed; if (s[k] < 0 || s[k] >= n) ++wrong; }
        between ("Shuffle 100 with " + std::to_string (n) + " slices: any that stay", stayed + wrong, 0, 0);
    }

    // Reverse: slices in order, each one backwards. A ramp in each slice shows both.
    {
        plain().set ("reverse", 100).set ("time", 400).set ("div", 1 + 1).settle(); // four slices of 100 ms
        Signal x ((size_t) ms (1200));
        for (size_t i = 0; i < x.size(); ++i) { const int k = (int) i / 4800 % 4, p = (int) i % 4800; x[i] = 0.1f * (float) (k + 1) + 0.05f * (float) p / 4800.0f; }
        const auto y = u.run (x).l;
        double worst = 0;
        for (int i = ms (400); i < ms (1200); ++i) { const int k = i / 4800 % 4, p = i % 4800; if (p < 200) continue; worst = std::max (worst, std::abs (y[(size_t) i] - (0.1 * (k + 1) + 0.05 * (4799 - p) / 4800))); }
        between ("Reverse 100: slices in order, each backwards, largest error", worst, 0, 1.0e-6);
        // As the specification puts it: a rising sweep falls.
        Signal s ((size_t) ms (1200)); double phase = 0;
        for (size_t i = 0; i < s.size(); ++i) { phase += 2 * kPi * 300 * std::pow (8.0, (double) (i % 4800) / 4800) / fs; s[i] = (float) (0.2 * std::sin (phase)); }
        u.settle(); const auto z = u.run (s).l;
        double least = 1e9;
        for (int k = 4; k < 12; ++k) { const auto hz = [&] (int from) { int up = 0; for (int i = from + 1; i < from + 1200; ++i) if (z[(size_t) i - 1] <= 0 && z[(size_t) i] > 0) ++up; return up * fs / 1200; }; least = std::min (least, std::log2 (hz (k * 4800 + 300) / hz (k * 4800 + 3400))); }
        between ("rising sweep per slice: smallest fall in a slice, octaves", least, 1, 3);
    }
    // Octaves: 440 Hz comes out as 220 and 880.
    {
        plain().set ("octaves", 100).set ("div", 0).set ("time", 1000).set ("drift", 100).settle();
        const auto y = u.run (sine ((int) (13 * fs), fs, 440, 0.2)).l;
        int up = 0, down = 0, other = 0; double worst = 0;
        for (int k = 2; k < 26; ++k)
        {
            const int from = k * 24000 + 2000, n = 20000;
            const double low = level (y, from, n, fs, 220), high = level (y, from, n, fs, 880), plainOne = level (y, from, n, fs, 440);
            const double want = high > low ? 880 : 220; (high > low ? up : down)++;
            if (plainOne > std::max (high, low) - 60) ++other;
            worst = std::max (worst, std::abs (cents (pitch (y, from, n, fs, want), want)));
        }
        between ("Octaves 100: slices up", up, 5, 19); between ("slices down", down, 5, 19);
        between ("slices with 440 Hz in them", other, 0, 0);
        between ("pitch, largest error, cents", worst, 0, 5);
        plain().set ("octaves", 100).set ("interval1", 12).set ("interval2", 12).set ("div", 0).set ("time", 1000).settle();
        const auto fold = u.run (sine ((int) (3 * fs), fs, 15000, 0.2)).l;
        between ("+12, 15 kHz in: 18 kHz out, dB", level (fold, (int) (2 * fs) + 2000, 20000, fs, 18000) - db (0.2), -300, -40);
        plain().set ("octaves", 100).set ("interval1", 7).set ("interval2", 7).set ("div", 0).set ("time", 1000).settle();
        const auto z = u.run (sine ((int) (3 * fs), fs, 440, 0.2)).l;
        near ("Interval 1 and 2 at +7, cents from 659.3 Hz", cents (pitch (z, (int) (2 * fs) + 2000, 20000, fs, 659.26), 659.255), 0, 5);
    }
    // Extremes: two octaves up, full overlap, two slices.
    {
        plain().set ("octaves", 100).set ("interval1", 24).set ("interval2", 24).set ("smooth", 100).set ("shuffle", 100).set ("div", 0).set ("time", 200).settle();
        const auto y = u.run (sine ((int) (4 * fs), fs, 300, 0.2)).l;
        near ("+24 in full overlap: cents from 1200 Hz", cents (pitch (y, (int) (2 * fs), 6000, fs, 1200), 1200), 0, 25); // the phase jumps from slice to slice
        between ("level of it, dB: equal power, up to 3 dB more where the waves meet", db (rms (y, (int) fs, (int) (2.8 * fs)) * std::sqrt (2.0) / 0.2), -3, 3.1);
    }
    // Slice Feedback: the slot plays its last turn again. Feedback: the ring gets it back.
    {
        plain().set ("time", 200).set ("slicefb", 50).set ("reverse", 100).set ("div", 0).settle();
        Signal x = pulse (ms (1100), 0.5, ms (30));
        auto y = u.run (x).l;
        for (int k = 1; k <= 3; ++k) near ("Slice Feedback 50, reversed: turn " + std::to_string (k) + " at the same place, height", std::abs (y[(size_t) (ms (200.0 * k + 70) - 1)]) / 0.5, std::pow (0.5, k - 1), 0.001);
        u.set ("slicefb", 0).set ("feedback", 50).settle();
        y = u.run (x).l;
        near ("Feedback 50, reversed: turn 2 is turned back, height", std::abs (y[(size_t) ms (430)]) / 0.5, 0.5, 0.001);
        near ("turn 3 as turn 1, height", std::abs (y[(size_t) (ms (670) - 1)]) / 0.5, 0.25, 0.001);
    }
    // At 100 % the ring holds; both feedbacks at 100 are scaled to 50 and 50.
    plain().set ("feedback", 100).settle();
    const auto start = u.run (burst ((int) fs, fs, 500, 0.2, 0, ms (480), 300)).l;
    Pair last; for (int k = 0; k < 29; ++k) last = u.quiet ((int) fs);
    near ("30 s at 100 %, dB", db (rms (last.l, 0, (int) fs) / rms (start, ms (500), ms (500))), 0, 0.01);
    u.defaults(); single (u).set ("feedback", 100).set ("slicefb", 100).set ("drift", 100).set ("smooth", 100).settle();
    double early = 0, late = 0;
    for (int s = 0; s < 30; ++s) { const auto o = u.run (s < 1 ? noise ((int) fs, 0.3, 5) : Signal ((size_t) fs)); (s < 4 ? early : late) = std::max (s < 4 ? early : late, peak (o.l)); }
    between ("both feedbacks at 100, 30 s: later peak against early peak", late / early, 0, 1.0);
    // Joints of slices that have nothing to do with each other do not click.
    u.defaults(); single (u).set ("octaves", 0).set ("smooth", 0).settle();
    const auto c = u.run (sine ((int) (5 * fs), fs, 200, 0.2)).l;
    between ("sharpest bend at the joints, 2 ms edges, against the tone's own", clickiness (c, (int) fs, (int) (4 * fs), fs, 200, 0.2), 1, 30);
}
} // namespace

// With any argument only the numbers of the specification, without the general checks.
int main (int argc, char**)
{
    fourshot(); shards();
    if (argc > 1) return finish();
    health ("delay.fourshot", { .play = [] (Unit& u) { u.set ("trigger", 1); }, .steady = [] (Unit& u) { u.set ("effect", 0); } });
    health ("delay.shards", { .steady = [] (Unit& u) { single (u).set ("shuffle", 0).set ("octaves", 0).set ("reverse", 0); } });
    return finish();
}
