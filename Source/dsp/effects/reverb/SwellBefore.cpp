#include "SwellBefore.h"

#include "ReverseParts.h"

namespace mr::reverb
{
using namespace boutique;
using namespace reverses;

int64_t firstHit (const float* l, const float* r, int64_t frames, double fs)
{
    if (l == nullptr || frames <= 0) return -1; if (r == nullptr) r = l;
    const auto at = [&] (int64_t i) { const float v = std::max (std::abs (l[i]), std::abs (r[i])); return std::isfinite (v) ? v : 0.0f; };
    float top = 0.0f; for (int64_t i = 0; i < frames; ++i) top = std::max (top, at (i)); if (top < 1.0e-4f) return -1;
    // The first place that is worth hearing beside the loudest one, and from there back to where it came out of the quiet:
    // a finger on the string before the note does not count, the first half of its rise does.
    const float loud = 0.1f * top; int64_t i = 0; while (at (i) < loud) ++i;
    const int64_t most = (int64_t) (0.03 * fs), calm = std::max<int64_t> (1, (int64_t) (0.002 * fs)); int64_t where = i, still = 0;
    for (int64_t k = i; k-- > 0 && i - k < most && still < calm;) { if (at (k) > 0.2f * loud) { where = k; still = 0; } else ++still; }
    return where;
}

bool renderBefore (const float* left, const float* right, int64_t frames, double fs, const BeforeSettings& s, Before& made, std::string& error, const std::function<bool (float)>& goOn)
{
    made = {}; if (right == nullptr) right = left;
    if (left == nullptr || frames <= 0 || ! (fs >= 8000.0 && fs <= 768000.0)) { error = "There is no sound in this clip."; return false; }
    const auto within = [] (double v, double low, double high, double usual) { return std::isfinite (v) ? std::clamp (v, low, high) : usual; };
    const double seconds = within (s.seconds, 0.1, 8.0, 1.5), feed = within (s.feed, 0.05, 10.0, 0.6), depth = 20.0 + 0.4 * within (s.rise, 0.0, 100.0, 50.0), under = 0.01 * within (s.under, 0.0, 100.0, 0.0), width = 0.01 * within (s.width, 0.0, 100.0, 100.0);
    const int64_t hit = firstHit (left, right, frames, fs); if (hit < 0) { error = "There is no sound in this clip."; return false; }

    // The piece from the hit on, let go softly, and played backwards into the hall.
    const int64_t piece = std::min<int64_t> (frames - hit, (int64_t) (feed * fs)), lead = std::max<int64_t> (1, std::llround (seconds * fs)), soft = std::max<int64_t> (1, std::min<int64_t> (piece / 2, (int64_t) (0.05 * fs)));
    const auto in = [&] (const float* x, int64_t i) { const float v = x[hit + i]; const int64_t rest = piece - 1 - i; return std::isfinite (v) ? v * (rest < soft ? (float) smooth ((double) rest / (double) soft) : 1.0f) : 0.0f; };
    Air air; air.prepare (fs, 1.0); air.set (seconds * 60.0 / depth, 0.8 * within (s.tone, 600.0, 16000.0, 7000.0), true); air.clear();
    Edges edges; edges.prepare (fs); edges.set (within (s.lowCut, 20.0, 1000.0, 120.0), within (s.tone, 600.0, 16000.0, 7000.0), true);
    std::vector<float> l ((size_t) (piece + lead)), r (l.size()); const int64_t total = (int64_t) l.size();
    for (int64_t at = 0; at < total; at += kGrid)
    {
        if ((at & 0xFFFF) == 0 && goOn && ! goOn ((float) at / (float) total)) { error = "Stopped."; return false; }
        const int n = (int) std::min<int64_t> (kGrid, total - at); air.tick (0.7); edges.tick(); float a[kGrid], b[kGrid];
        for (int i = 0; i < n; ++i) { const int64_t k = piece - 1 - (at + i); a[i] = k >= 0 ? in (left, k) : 0.0f; b[i] = k >= 0 ? in (right, k) : 0.0f; air.run (a[i], b[i]); }
        edges.process (a, b, n);
        for (int i = 0; i < n; ++i) { const float m = 0.5f * (a[i] + b[i]), d = 0.5f * (float) width * (a[i] - b[i]); l[(size_t) (at + i)] = m + d; r[(size_t) (at + i)] = m - d; }
    }
    // Round again. What was the hall's answer to the hit now ends on it: sample `lead` is the hit.
    std::reverse (l.begin(), l.end()); std::reverse (r.begin(), r.end());

    // It begins out of nothing, and ends on the hit within twelve milliseconds or goes on under the clip as far as it was fed.
    const int64_t grow = std::max<int64_t> (1, lead / 5), stop = std::max<int64_t> (1, std::min<int64_t> (lead / 2, (int64_t) (0.012 * fs)));
    for (int64_t i = 0; i < grow; ++i) { const float g = (float) smooth ((double) i / (double) grow); l[(size_t) i] *= g; r[(size_t) i] *= g; }
    for (int64_t i = 0; i < stop; ++i) { const float g = (float) (1.0 + (under - 1.0) * smooth ((double) (i + 1) / (double) stop)); l[(size_t) (lead - stop + i)] *= g; r[(size_t) (lead - stop + i)] *= g; }
    if (under > 0.0) for (int64_t i = lead; i < total; ++i) { l[(size_t) i] *= (float) under; r[(size_t) i] *= (float) under; } else { l.resize ((size_t) lead); r.resize ((size_t) lead); }

    // As loud as it was asked for beside the clip, measured where it is loudest: just before the hit, and just after it.
    const auto power = [] (const float* a, const float* b, int64_t n) { double p = 0.0; for (int64_t i = 0; i < n; ++i) if (const double v = 0.5 * ((double) a[i] * a[i] + (double) b[i] * b[i]); std::isfinite (v)) p += v; return p / (double) std::max<int64_t> (1, n); };
    const int64_t last = std::min<int64_t> (lead, (int64_t) (0.1 * fs)), first = std::min<int64_t> (frames - hit, (int64_t) (0.3 * fs)); double was = power (l.data() + (lead - last), r.data() + (lead - last), last), want = power (left + hit, right + hit, first);
    if (! (was > 1.0e-14) || ! (want > 1.0e-14)) { error = "There is no sound in this clip."; return false; }
    const float gain = (float) (std::sqrt (want / was) * dsp::dbToGain (within (s.levelDb, -40.0, 12.0, -4.0))); for (auto* side : { &l, &r }) for (float& v : *side) v *= gain;
    made.left = std::move (l); made.right = std::move (r); made.lead = lead; made.hit = hit; if (goOn) goOn (1.0f); return true;
}
} // namespace mr::reverb
