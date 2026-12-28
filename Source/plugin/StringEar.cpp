#include "StringEar.h"

#include <algorithm>
#include <cmath>

namespace keys
{
namespace { double midiOf (double hz) noexcept { return 69.0 + 12.0 * std::log2 (std::max (hz, 1.0) / 440.0); } }

void StringEar::prepare (double sampleRate)
{
    fs_ = sampleRate; follow_.prepare (fs_); follow_.setThreshold (0.0025); set (range_, least_, bends_); reset();
}

void StringEar::reset() noexcept
{
    follow_.reset(); now_ = -1; asked_ = blind_ = jump_ = 0; sincePick_ = 1 << 24; last_ = sent_ = newer_ = 0.0;
    shown_.store (-1, std::memory_order_relaxed); clear_.store (0.0f, std::memory_order_relaxed); level_.store (0.0f, std::memory_order_relaxed);
}

void StringEar::set (Range r, float sure, bool bends) noexcept
{
    range_ = r; least_ = std::clamp (sure, 0.70f, 0.99f); bends_ = bends;
    follow_.setRange (r == bass ? mr::pitch::NoteRange::bass() : r == both ? mr::pitch::NoteRange::full() : mr::pitch::NoteRange::guitar());
}

// A string is never quite in tune. The first tenth of a semitone is taken as in tune, a whole one is a whole one.
float StringEar::bent (double a) noexcept
{
    const double d = std::abs (a); return (float) (d < 0.1 ? 0.0 : d < 1.0 ? std::copysign ((d - 0.1) / 0.9, a) : a);
}

// Over as much of the note as there is, and over a whole period of the lowest string if there is that much. A harmonic
// that rings louder than its string looks like the note for a moment, but not for that long.
double StringEar::alike (double period, double least) const noexcept
{
    const auto& t = follow_.tracker(); const int lag = (int) std::lround (period), age = t.age(), most = std::min (t.longest(), t.smooth().size() - lag - 8), window = std::min (most, std::max ((int) (least * period), age - lag - (int) (0.001 * fs_)));
    if (lag < 4 || window < 16) return 0.0; const float* x = t.smooth().newest(); double a = 1.0e-12, b = 0.0, both = 0.0; for (int i = 0; i < window; i += 3) { const double u = x[-i], v = x[-i - lag]; a += u * u; b += v * v; both += u * v; } return 2.0 * both / (a + b);
}
double StringEar::check (double period) const noexcept
{
    if (alike (period, 1.0) >= least_) return period; const double longest = fs_ / (range_ == guitar ? 60.0 : 29.0);
    for (int k = 2; k <= 5 && k * period < longest; ++k) if ((double) follow_.tracker().age() > (k + 0.5) * period)
    {
        // The multiple of a rough value is rougher still: the best place near it.
        double best = 0.0, at = 0.0; const int reach = std::max (1, (int) (0.02 * k * period)); for (int d = -reach; d <= reach; ++d) if (const double q = alike (k * period + d, 1.0); q > best) { best = q; at = k * period + d; } if (best >= least_) return at;
    }
    return 0.0;
}

int StringEar::listen (const float* x, int n, Note* out, int room) noexcept
{
    int count = 0; const auto say = [&] (Note::What what, int note, float value, int at) { if (count < room) out[count++] = { what, note, value, at }; };
    const auto stop = [&] (int at) { if (now_ >= 0) say (Note::What::off, now_, 0.0f, at); now_ = -1; jump_ = 0; sent_ = 0.0; };
    const double longest = range_ == guitar ? 1.0 / 60.0 : 1.0 / 29.0;
    for (int i = 0; i < n; ++i)
    {
        follow_.push (x[i]); const auto& t = follow_.tracker(); if (sincePick_ < (1 << 24)) ++sincePick_;
        if (t.picked()) { asked_ = (int) (0.25 * fs_); sincePick_ = 0; jump_ = 0; }
        else if (follow_.started() && now_ < 0 && asked_ == 0) asked_ = (int) (0.25 * fs_);      // it was there before anything was struck
        if (t.fresh() && t.locked())
        {
            const double found = check (t.period()), m = midiOf (fs_ / std::max (found > 0.0 ? found : t.period(), 1.0)), period = (found > 0.0 ? found : t.period()) / fs_; blind_ = 0;
            // Until two periods have gone by, the octave above can look like the note. How long one waits for that is the price of being sure.
            const double wait = least_ < 0.80f ? 0.0 : std::min (2.0 * period, longest) + 0.006;
            if (asked_ > 0)
            {
                if (t.sure() && found > 0.0 && follow_.gate() && (double) t.age() >= wait * fs_)
                {
                    const int note = std::clamp ((int) std::lround (m), 0, 127); const double db = 20.0 * std::log10 (std::max (follow_.strength(), 1.0e-5));
                    if (now_ >= 0) say (Note::What::off, now_, 0.0f, i); now_ = note; asked_ = 0; jump_ = 0; last_ = m; sent_ = 0.0;
                    say (Note::What::on, note, (float) std::clamp (0.2 + 0.8 * (db + 42.0) / 36.0, 0.1, 1.0), i);
                    delay_.store ((float) (1000.0 * std::min ((double) t.age(), 9.999 * fs_) / fs_), std::memory_order_relaxed);
                    if (bends_) if (const float b = bent (m - note); b != 0.0f) { say (Note::What::bend, note, b, i); sent_ = b; }
                }
            }
            else if (now_ >= 0)
            {
                if (std::abs (m - last_) > 0.7)
                {
                    if (found <= 0.0) continue;
                    // Somewhere else all at once, without a pick: a hammer-on when it stays there. An octave is more often a mistake, so it has to stay longer.
                    if (jump_ > 0 && std::abs (m - newer_) < 0.4) ++jump_; else jump_ = 1; newer_ = m;
                    const double octaves = std::abs (m - last_) / 12.0; const bool octave = std::abs (octaves - std::round (octaves)) < 0.03;
                    if (jump_ >= (octave ? 12 : 2))
                    {
                        const int note = std::clamp ((int) std::lround (m), 0, 127), was = now_; last_ = m; jump_ = 0;
                        if (note != was) { const double db = 20.0 * std::log10 (std::max (follow_.level(), 1.0e-5)); now_ = note; sent_ = 0.0; say (Note::What::on, note, (float) std::clamp (0.2 + 0.8 * (db + 42.0) / 36.0, 0.1, 1.0), i); say (Note::What::off, was, 0.0f, i); }
                    }
                }
                else
                {
                    last_ = m; jump_ = 0; const double away = m - now_;
                    if (bends_ && std::abs (away) <= 12.0) { if (const float b = bent (away); std::abs (b - sent_) > 0.02 || (b == 0.0f && sent_ != 0.0)) { say (Note::What::bend, now_, b, i); sent_ = b; } }
                    else if (std::abs (away) > 0.62) { const int note = std::clamp ((int) std::lround (m), 0, 127), was = now_; now_ = note; sent_ = 0.0; say (Note::What::on, note, (float) std::clamp (follow_.level() * 4.0, 0.2, 1.0), i); say (Note::What::off, was, 0.0f, i); }
                }
            }
        }
        else if (! t.locked()) ++blind_;
        if (asked_ > 0) --asked_;
        // The last note goes on until the next one is known, but not for longer than a short pause.
        if (now_ >= 0 && ((! follow_.gate() && asked_ == 0) || (asked_ > 0 && sincePick_ > (int) (0.09 * fs_)) || (asked_ == 0 && blind_ > (int) (0.12 * fs_)))) stop (i);
    }
    const auto& t = follow_.tracker(); shown_.store (now_, std::memory_order_relaxed); clear_.store (t.locked() ? (float) std::clamp (t.clarity(), 0.0, 1.0) : 0.0f, std::memory_order_relaxed);
    level_.store ((float) follow_.level(), std::memory_order_relaxed); if (now_ >= 0) cents_.store ((float) (100.0 * (last_ - now_)), std::memory_order_relaxed);
    return count;
}
} // namespace keys
