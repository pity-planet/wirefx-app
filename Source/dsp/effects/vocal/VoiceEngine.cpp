#include "VoiceEngine.h"

namespace mr::vocal
{
namespace
{
const std::array<double, 1026> kFall = []
{
    std::array<double, 1026> t {};
    for (size_t i = 0; i < t.size(); ++i) t[i] = 0.5 + 0.5 * std::cos (kPi * std::min ((double) i / 1024.0, 1.0));
    return t;
}();

const std::array<Scale, numScales> kScales { {
    { "Major",            7,  { 0, 2, 4, 5, 7, 9, 11 } },
    { "Minor",            7,  { 0, 2, 3, 5, 7, 8, 10 } },
    { "Harmonic Minor",   7,  { 0, 2, 3, 5, 7, 8, 11 } },
    { "Melodic Minor",    7,  { 0, 2, 3, 5, 7, 9, 11 } },
    { "Dorian",           7,  { 0, 2, 3, 5, 7, 9, 10 } },
    { "Phrygian",         7,  { 0, 1, 3, 5, 7, 8, 10 } },
    { "Lydian",           7,  { 0, 2, 4, 6, 7, 9, 11 } },
    { "Mixolydian",       7,  { 0, 2, 4, 5, 7, 9, 10 } },
    { "Major Pentatonic", 5,  { 0, 2, 4, 7, 9 } },
    { "Minor Pentatonic", 5,  { 0, 3, 5, 7, 10 } },
    { "Blues",            6,  { 0, 3, 5, 6, 7, 10 } },
    { "Chromatic",        12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
} };

// Place of the maximum between two samples, from three neighbours; `top` is its height.
double vertex (double a, double b, double c, double& top) noexcept
{
    const double bend = a - 2.0 * b + c;
    if (! (std::abs (bend) > 1.0e-15)) { top = b; return 0.0; }
    const double x = std::clamp (0.5 * (a - c) / bend, -0.5, 0.5);
    top = b - 0.25 * (a - c) * x;
    return x;
}

// The largest |x| within half a period around `centre`, as far as the sound is known.
// `near` is what a pulse at the edge loses against one in the middle: of two equal
// peaks in a period the marks shall keep to one.
double strongest (const History& h, double centre, double period, double near) noexcept
{
    const int64_t first = (int64_t) std::ceil (centre - 0.5 * period), last = std::min ((int64_t) (centre + 0.5 * period), h.newest() - 1);
    if (last <= first) return centre;
    const int64_t stride = std::max<int64_t> (1, (last - first) / 64);
    const double fall = 4.0 * near / (period * period);
    const auto height = [&] (int64_t i) { const double away = (double) i - centre; return std::abs (h.sample (i)) * (1.0 - fall * away * away); };
    int64_t best = first;
    double top = -1.0;
    const auto look = [&] (int64_t i) { const double v = height (i); if (v > top) { top = v; best = i; } };
    for (int64_t i = first; i <= last; i += stride) look (i);
    const int64_t coarse = best;
    for (int64_t i = std::max (first, coarse - stride + 1); i <= std::min (last, coarse + stride - 1); ++i) look (i);
    return (double) best + vertex (height (best - 1), top, height (best + 1), top);
}
} // namespace

const Scale& scaleOf (int id) noexcept { return kScales[(size_t) std::clamp (id, 0, (int) numScales - 1)]; }

ParamSpec keyParam (std::string id, std::string name, int def)
{
    return choiceParam (std::move (id), std::move (name), { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, def);
}

double Scale::nearest (double cents, int key) const noexcept
{
    const double octave = std::floor ((cents - 100.0 * key) / 1200.0) * 1200.0 + 100.0 * key;
    double best = 1.0e9;
    for (int o = -1; o <= 1; ++o)
        for (int i = 0; i < size; ++i)
        {
            const double note = octave + 1200.0 * o + 100.0 * step[(size_t) i];
            if (std::abs (note - cents) < std::abs (best - cents)) best = note;
        }
    return best;
}

double Scale::move (double note, int key, int steps) const noexcept
{
    const int semitones = (int) std::lround (note / 100.0) - key;
    const int octave = (int) std::floor (semitones / 12.0), degree = semitones - 12 * octave;
    int place = 0;
    for (int i = 0; i < size; ++i) if (std::abs (step[(size_t) i] - degree) < std::abs (step[(size_t) place] - degree)) place = i;
    const int moved = place + steps, over = (int) std::floor ((double) moved / size);
    return note + 100.0 * (12 * over + step[(size_t) (moved - over * size)] - step[(size_t) place]);
}

double fallCurve (double x) noexcept
{
    const double p = std::clamp (x, 0.0, 1.0) * 1024.0;
    const size_t i = (size_t) p;
    return kFall[i] + (p - (double) i) * (kFall[i + 1] - kFall[i]);
}

// --- pitch ---------------------------------------------------------------------------------
void PitchTracker::prepare (double sampleRate)
{
    fs_ = sampleRate;
    divide_ = std::max (1, (int) std::lround (fs_ / 12000.0));
    low_[0].lowpass (fs_, 2200.0, kButterworth4[0]);
    low_[1].lowpass (fs_, 2200.0, kButterworth4[1]);
    const size_t window = (size_t) (longestPeriod (fs_, 3) / divide_ + 1), lags = window + 4;
    coarseSize_ = 64;
    while (coarseSize_ < window + lags + 4) coarseSize_ <<= 1;
    coarse_.assign (2 * coarseSize_, 0.0);
    sum_.assign (lags, 0.0);
    match_.assign (lags, 0.0);
    setRange (2);
}

void PitchTracker::setRange (int range) noexcept
{
    longest_ = longestPeriod (fs_, range);
    window_ = (longest_ + divide_ - 1) / divide_;
    shortest_ = std::max (2, (int) (fs_ / kHighestHz / divide_) - 1);
    hop_ = (int) std::lround (std::max (32.0 * fs_ / 48000.0, longest_ / 8.0));
    reset();
}

void PitchTracker::reset() noexcept
{
    for (auto& f : low_) f.reset();
    std::fill (coarse_.begin(), coarse_.end(), 0.0);
    std::fill (sum_.begin(), sum_.end(), 0.0);
    coarseAt_ = 0; phase_ = 0; refresh_ = 0; untilNext_ = hop_;
    list_[0] = {}; count_ = 1;
    holding_ = false;
}

bool PitchTracker::push (const History& sound) noexcept
{
    const double x = low_[1].process (low_[0].process (sound.sample (sound.newest()) + 1.0e-20));
    if (phase_ == 0)
    {
        coarseAt_ = (coarseAt_ + coarseSize_ - 1) & (coarseSize_ - 1);
        coarse_[coarseAt_] = coarse_[coarseAt_ + coarseSize_] = std::abs (x) < 1.0e-15 ? 0.0 : x;
        // For every lag the product of the newest pair comes in and that of the oldest goes out.
        const double* const c = coarse_.data() + coarseAt_;
        const double* const old = c + window_;
        double* const s = sum_.data();
        const double in = c[0], out = old[0];
        const int lags = window_ + 3;
        for (int l = 0; l < lags; ++l) s[l] += in * c[l] - out * old[l];
    }
    if (++phase_ >= divide_) phase_ = 0;
    if (--untilNext_ > 0) return false;
    untilNext_ = hop_;
    estimate (sound);
    return true;
}

void PitchTracker::estimate (const History& sound) noexcept
{
    const double* const c = coarse_.data() + coarseAt_;
    const int w = window_, last = window_ + 2;

    // One lag per estimate is summed afresh, so that rounding cannot build up.
    double fresh = 0.0;
    for (int i = 0; i < w; ++i) fresh += c[i] * c[i + refresh_];
    sum_[(size_t) refresh_] = fresh;
    if (++refresh_ > last) refresh_ = 0;

    double own = 0.0;
    for (int i = 0; i < w; ++i) own += c[i] * c[i];
    Estimate e;
    double lag = 0.0;
    if (own > 1.0e-6 * w)                   // -60 dBFS
    {
        double other = own;
        for (int l = 0; l <= last; ++l)
        {
            match_[(size_t) l] = own + other > 1.0e-9 ? 2.0 * sum_[(size_t) l] / (own + other) : 0.0;
            other += c[l + w] * c[l + w] - c[l] * c[l];
        }
        const double* const m = match_.data();
        int first = shortest_;
        while (first < last && m[first] > 0.0 && m[first] < m[first - 1]) ++first; // the slope next to lag 0
        double best = 0.0, top = 0.0;
        for (int pass = 0; pass < 2 && lag == 0.0; ++pass)
            for (int l = first; l < last; ++l)
            {
                if (! (m[l] > 0.0 && m[l] >= m[l - 1] && m[l] > m[l + 1])) continue;
                const double x = vertex (m[l - 1], m[l], m[l + 1], top);
                if (pass == 0) best = std::max (best, top);
                else if (top >= 0.9 * best) { lag = l + x; break; }
            }
        if (lag > 0.0) lag = refine (sound, rightOctave (c, lag, top, first) * divide_, e.clarity);
    }
    e.note = lag > 0.0 && lag <= 1.01 * longest_ && e.clarity > (holding_ ? 0.75 : 0.85);
    e.period = e.note ? lag : latest().period;
    e.position = (double) sound.newest() - 0.5 * ((double) longest_ + (e.note ? lag : (double) longest_) - 1.0);
    holding_ = e.note;
    list_[(size_t) count_++ & kMask] = e;
}

// A formant on the second harmonic makes a sound that nearly repeats twice in a period,
// and pulses of unequal strength one that repeats best every second period. The odd
// harmonics tell: in a voice they follow the line through their neighbours, in the
// other two cases they are far below it.
double PitchTracker::rightOctave (const double* c, double lag, double height, int first) const noexcept
{
    const double* const m = match_.data();
    const auto peakNear = [&] (double about, double& top)
    {
        const int from = std::max (first, (int) (0.94 * about)), to = std::min (window_ + 1, (int) std::ceil (1.06 * about));
        double at = 0.0; top = 0.0;
        for (int l = from; l <= to; ++l) if (m[l] > top && m[l] >= m[l - 1] && m[l] > m[l + 1]) at = l + vertex (m[l - 1], m[l], m[l + 1], top);
        return at;
    };
    // An octave that has been found is not given up as easily as it was found.
    const double before = holding_ ? latest().period / divide_ : 0.0;
    const auto habit = [before] (double one, double two) { return std::abs (before - one) < 0.08 * one ? 3.0 : (std::abs (before - two) < 0.08 * two ? -3.0 : 0.0); };
    double top = 0.0;
    if (const double twice = peakNear (2.0 * lag, top); twice > 0.0 && top > height + 0.02 && oddLines (c, twice) > -18.0 + habit (lag, twice)) return twice;
    if (const double half = peakNear (0.5 * lag, top);  half > 0.0 && top > 0.7 && oddLines (c, lag) < -20.0 + habit (half, lag)) return half;
    return lag;
}

// Level of the odd harmonics of a period against the mean of their neighbours, in dB.
// Under a Hann window of two periods every harmonic lies on a zero of the next one.
double PitchTracker::oddLines (const double* c, double period) const noexcept
{
    constexpr size_t most = 13;
    std::array<double, most> re {}, im {}, x {}, y {}, turnX {}, turnY {};
    size_t n = 0;
    for (; n < most && (double) (n + 1) * fs_ < 2600.0 * period * divide_; ++n)
    {
        const double w = 2.0 * kPi * (double) (n + 1) / period;
        x[n] = 1.0; turnX[n] = std::cos (w); turnY[n] = std::sin (w);
    }
    if (n < 2) return 0.0;
    const double stepX = std::cos (kPi / period), stepY = std::sin (kPi / period);
    double windowX = std::cos (0.5 * kPi / period), windowY = std::sin (0.5 * kPi / period);
    const int size = std::min ((int) std::ceil (2.0 * period), 2 * window_ + 2);
    for (int i = 0; i < size; ++i)
    {
        const double v = (1.0 - windowX) * c[i];
        for (size_t k = 0; k < most; ++k)
        {
            re[k] += v * x[k]; im[k] += v * y[k];
            const double next = x[k] * turnX[k] - y[k] * turnY[k];
            y[k] = x[k] * turnY[k] + y[k] * turnX[k]; x[k] = next;
        }
        const double next = windowX * stepX - windowY * stepY;
        windowY = windowX * stepY + windowY * stepX; windowX = next;
    }
    double loudest = 1.0e-20;
    for (size_t k = 0; k < n; ++k) { re[k] = re[k] * re[k] + im[k] * im[k] + 1.0e-20; loudest = std::max (loudest, re[k]); }
    double sum = 0.0, all = 0.0;
    for (size_t k = 0; k < n; k += 2)
    {
        // Weak neighbours may be noise, so they count less: with the fourth root of the power.
        const double around = std::sqrt (re[k > 0 ? k - 1 : 1] * re[k + 1 < n ? k + 1 : k - 1]), weight = std::sqrt (std::sqrt (around / loudest));
        sum += weight * std::clamp (10.0 * std::log10 (re[k] / around), -40.0, 12.0);
        all += weight;
    }
    return sum / all;
}

// The same comparison at the full rate for five lags. The sum of squared differences
// is small near the right lag, so its rounding is small as well.
double PitchTracker::refine (const History& sound, double guess, double& clarity) const noexcept
{
    const float* const x = sound.at (sound.newest());
    int middle = std::max (4, (int) std::lround (guess));
    for (int attempt = 0; attempt < 4; ++attempt)
    {
        const float* const y = x - middle;
        double d0 = 0, d1 = 0, d2 = 0, d3 = 0, d4 = 0, own = 0, other = 0;
        for (int i = 0; i < longest_; ++i)
        {
            const double a = x[-i], b = y[-i];
            const double e0 = a - y[-i + 2], e1 = a - y[-i + 1], e2 = a - b, e3 = a - y[-i - 1], e4 = a - y[-i - 2];
            d0 += e0 * e0; d1 += e1 * e1; d2 += e2 * e2; d3 += e3 * e3; d4 += e4 * e4;
            own += a * a; other += b * b;
        }
        const auto square = [y] (int i) { return (double) y[i] * y[i]; };
        const int n = longest_;
        const double w1 = other + square (1) - square (1 - n), w0 = w1 + square (2) - square (2 - n);
        const double w3 = other + square (-n) - square (0), w4 = w3 + square (-n - 1) - square (-1);
        const auto match = [own] (double d, double w) { return own + w > 1.0e-12 ? 1.0 - d / (own + w) : 0.0; };
        const double m[5] { match (d0, w0), match (d1, w1), match (d2, other), match (d3, w3), match (d4, w4) };
        int best = 0;
        for (int k = 1; k < 5; ++k) if (m[k] > m[best]) best = k;
        if (best == 0 || best == 4)
        {
            middle += best == 0 ? -2 : 2;
            if (middle < 4 || middle > longest_ + 4 * divide_) break;
            continue;
        }
        // A parabola finds the place to start from, the curve through all five the maximum:
        // for a high voice with strong upper harmonics the parabola alone is 2 cents off.
        double lag = best - 2 + vertex (m[best - 1], m[best], m[best + 1], clarity);
        const double c1 = (m[0] - 8.0 * m[1] + 8.0 * m[3] - m[4]) / 12.0, c2 = (-m[0] + 16.0 * m[1] - 30.0 * m[2] + 16.0 * m[3] - m[4]) / 24.0;
        const double c3 = (-m[0] + 2.0 * m[1] - 2.0 * m[3] + m[4]) / 12.0, c4 = (m[0] - 4.0 * m[1] + 6.0 * m[2] - 4.0 * m[3] + m[4]) / 24.0;
        for (int i = 0; i < 3; ++i)
        {
            const double slope = c1 + lag * (2.0 * c2 + lag * (3.0 * c3 + lag * 4.0 * c4)), bend = 2.0 * c2 + lag * (6.0 * c3 + lag * 12.0 * c4);
            if (bend < -1.0e-15) lag = std::clamp (lag - slope / bend, best - 3.0, best - 1.0);
        }
        return middle + lag;
    }
    clarity = 0.0;
    return 0.0;
}

PitchTracker::Estimate PitchTracker::at (double position) const noexcept
{
    // Entries are one hop apart, but a change of the period shifts them by up to half a window.
    const int64_t newest = count_ - 1, oldest = std::max<int64_t> (0, count_ - kMask);
    const double behind = (double) (list_[(size_t) newest & kMask].position - position) / hop_;
    int64_t i = std::clamp (newest - (int64_t) std::clamp (behind, 0.0, 2000.0) + 8, oldest, newest);
    while (i > oldest && list_[(size_t) i & kMask].position > position) --i;
    Estimate a = list_[(size_t) i & kMask];
    if (i < newest)
    {
        const Estimate& b = list_[(size_t) (i + 1) & kMask];
        if (a.note && b.note && b.position > a.position && std::abs (a.period - b.period) < 0.1 * a.period)
        {
            const double u = std::clamp ((position - a.position) / (b.position - a.position), 0.0, 1.0);
            a.period += u * (b.period - a.period);
        }
    }
    a.position = position;
    return a;
}

// --- pulses ------------------------------------------------------------------------------------
int64_t PulseMarks::firstFrom (double position) const noexcept
{
    int64_t low = std::max<int64_t> (0, count_ - kMask), high = count_;
    while (low < high)
    {
        const int64_t middle = (low + high) / 2;
        if (mark (middle) < position) low = middle + 1; else high = middle;
    }
    return low;
}

double PulseMarks::nearest (double position, const History& h, const PitchTracker& t) noexcept
{
    // Nobody has asked for a second: begin again close by.
    if (count_ == 0 || position - mark (count_ - 1) > fs_) { list_[0] = position - period_; count_ = 1; checked_ = 0; seeded_ = false; }
    while (mark (count_ - 1) < position) extend (h, t);
    const int64_t i = firstFrom (position);
    if (i == 0 || i <= count_ - kMask) return mark (i);
    return position - mark (i - 1) < mark (i) - position ? mark (i - 1) : mark (i);
}

double PulseMarks::after (double m, const History& h, const PitchTracker& t) noexcept
{
    while (mark (count_ - 1) <= m + 1.0) extend (h, t);
    return mark (firstFrom (m + 1.0));
}

void PulseMarks::extend (const History& h, const PitchTracker& t) noexcept
{
    const double last = mark (count_ - 1);
    const auto e = t.at (last);
    double next;
    if (! e.note)
    {
        next = last + std::min (period_, 0.012 * fs_);
        seeded_ = false;
    }
    else if (! seeded_ || std::abs (e.period - period_) > 0.2 * e.period)
    {
        // The start of a note: its strongest pulse within one period.
        next = strongest (h, last + e.period, e.period, 0.0);
        seeded_ = true; checked_ = count_ - 1;
    }
    else
    {
        next = last + e.period;
        // Where was the pulse around the last mark that is completely known? Go there slowly.
        for (int64_t i = count_ - 1; i > checked_; --i)
        {
            const double m = mark (i);
            if (m + 0.5 * e.period > (double) h.newest()) continue;
            const double away = strongest (h, m, e.period, 0.3) - m;
            next += 0.25 * std::clamp (away, -0.125 * e.period, 0.125 * e.period);
            checked_ = i;
            break;
        }
    }
    if (e.note) period_ = e.period;
    list_[(size_t) count_++ & kMask] = std::max (next, last + 8.0);
}

// --- notes --------------------------------------------------------------------------------------
void NoteFollower::prepare (double sampleRate, int hop) noexcept
{
    fs_ = sampleRate; hop_ = hop;
    reset();
}

void NoteFollower::reset() noexcept
{
    pushed_ = begin_ = entries_ = 0;
    far_ = position_ = 0.0; gap_ = fs_;
    calm();
    now_ = {}; again_ = false;
    list_[0] = {};
}

// The mean over exactly one cycle has no vibrato in it, whatever its rate and width are.
// Until one is known a cycle is taken to be 180 ms.
void NoteFollower::calm() noexcept
{
    window_ = cycle_ = std::clamp ((int) std::lround (0.18 * fs_ / hop_), 1, (int) kMask);
    since_ = 0; low_ = rose_ = false;
    swing_ = top_ = 0.0;
}

// `away` is the distance of the pitch from its mean, 0 while it may be on the way to
// another note. A cycle lasts from one way up through the mean to the next.
void NoteFollower::watchVibrato (double away) noexcept
{
    const double seconds = ++since_ * hop_ / fs_, edge = std::max (4.0, 0.25 * swing_);
    top_ = std::max (top_, std::abs (away));
    if (low_ && away > edge)
    {
        if (rose_ && top_ > 10.0 && seconds > 0.11 && seconds < 0.31) cycle_ = since_;
        swing_ = top_; top_ = 0.0; since_ = 0; low_ = false; rose_ = true;
    }
    else if (away < -edge) low_ = true;
    if (seconds > 0.35) { const double kept = top_; calm(); swing_ = kept; } // no vibrato, or no more
    window_ += window_ < cycle_ ? 1 : (window_ > cycle_ ? -1 : 0);
}

const NoteInfo& NoteFollower::push (const PitchTracker::Estimate& e, double position) noexcept
{
    now_.fresh = now_.afterPause = false;
    now_.note = e.note;
    if (! e.note) gap_ += hop_;
    else
    {
        const double p = 6900.0 + 1200.0 * std::log2 (fs_ / (e.period * reference_)), jump = std::abs (p - now_.slow);
        const bool paused = gap_ > 0.03 * fs_ || pushed_ == 0;
        // A new note is further away than the vibrato reaches, or stays away for longer.
        far_ = ! paused && jump > std::max (70.0, 1.25 * swing_) ? far_ + hop_ : 0.0;
        gap_ = 0.0;
        if (paused || far_ > (jump > std::max (150.0, 1.5 * swing_) ? 0.008 : 0.08) * fs_)
        {
            begin_ = pushed_; far_ = 0.0;
            calm();
            now_.fresh = true; now_.afterPause = paused; now_.held = 0.0;
        }
        else now_.held += hop_ / fs_;

        pitches_[(size_t) pushed_++ & kMask] = p;
        const int64_t from = std::max (begin_, pushed_ - window_);
        double sum = 0.0;
        for (int64_t i = from; i < pushed_; ++i) sum += pitches_[(size_t) i & kMask];
        now_.pitch = p;
        now_.slow = sum / (double) (pushed_ - from);
        watchVibrato (far_ > 0.0 ? 0.0 : p - now_.slow);

        const double near = scale_->nearest (now_.slow, key_);
        if (now_.fresh || again_ || std::abs (now_.slow - near) + 15.0 < std::abs (now_.slow - now_.target)) now_.target = near;
        again_ = false;
    }
    position_ = position;
    list_[(size_t) entries_++ & kMask] = now_;
    return now_;
}

const NoteInfo& NoteFollower::at (double position) const noexcept
{
    if (entries_ == 0) return now_;
    const double behind = std::ceil (std::clamp ((position_ - position) / hop_, 0.0, 2000.0));
    const int64_t i = std::max (std::max<int64_t> (0, entries_ - kMask), entries_ - 1 - (int64_t) behind);
    return list_[(size_t) i & kMask];
}

// --- all of it -------------------------------------------------------------------------------------
void Listener::prepare (double sampleRate, double reachSeconds)
{
    fs_ = sampleRate;
    // Behind the furthest distance lie the grain itself and the periods it may move back.
    sound.prepare ((int) std::ceil (reachSeconds * fs_) + 5 * longestPeriod (fs_, 3));
    tracker.prepare (fs_);
    marks.prepare (fs_);
    setRange (2);
}

void Listener::setRange (int range) noexcept
{
    delay_ = voiceDelay (fs_, range);
    tracker.setRange (range);
    marks.reset();
    notes.prepare (fs_, tracker.hop());
}

void Listener::reset() noexcept
{
    sound.reset(); tracker.reset(); marks.reset(); notes.reset();
}
} // namespace mr::vocal
