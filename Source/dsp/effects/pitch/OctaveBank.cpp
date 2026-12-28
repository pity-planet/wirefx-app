#include "OctaveBank.h"

namespace mr::pitch
{
namespace
{
// Low-pass for the change of rate, unity gain, cutoff as a share of the rate.
template <size_t N>
void lowpassKernel (std::array<float, N>& k, double cutoff, double gain)
{
    double total = 0.0;
    std::array<double, N> v {};
    for (size_t i = 0; i < N; ++i)
    {
        const double x = (double) i - 0.5 * (double) (N - 1), a = 2.0 * kPi * cutoff * x;
        const double w = 0.42 + 0.5 * std::cos (2.0 * kPi * x / (double) N) + 0.08 * std::cos (4.0 * kPi * x / (double) N);
        v[i] = w * (std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a);
        total += v[i];
    }
    for (size_t i = 0; i < N; ++i) k[i] = (float) (gain * v[i] / total);
}

// Distance of a band to the next one: half a bandwidth in the lows, where the notes
// of a chord have to be told apart, a little more in the treble.
double spacing (double f)
{
    const double wide = std::clamp ((f - 500.0) / 1500.0, 0.0, 1.0);
    return (0.5 + 0.45 * wide) * OctaveBank::halfWidth (f) * 3.0 * kPi / 8.0; // equivalent width of three poles
}
double after (double f) { return f + spacing (f + 0.5 * spacing (f)); }
} // namespace

void OctaveBank::prepare (double sampleRate, double highest)
{
    fs_ = sampleRate;
    double border = 28.0;
    while (border < std::min (1000.0, highest)) border = after (border);
    build (tiers_[0], fs_ / kDivide, 28.0, border);
    build (tiers_[1], fs_, border, highest);
    // Bands on both sides of the border need each other's distance.
    tiers_[0].toRight[(size_t) tiers_[0].count - 1] = (float) (1.0 / (border - tiers_[0].centre[(size_t) tiers_[0].count - 1]));
    if (tiers_[1].count > 0) tiers_[1].toLeft[0] = tiers_[0].toRight[(size_t) tiers_[0].count - 1];
    lowpassKernel (downKernel_, 0.5 / kDivide, 1.0);
    lowpassKernel (upKernel_, 0.5 / kDivide, (double) kDivide);
    fade_ = 1.0 / (0.003 * fs_);
    extra_ = (kDownTaps - 1 + kUpTaps - 1 + 1) / 2;
    reset();
}

void OctaveBank::build (Tier& t, double rate, double first, double last)
{
    t.count = 0;
    for (double f = first; t.count < kTierSize && f < last - 0.01; f = after (f)) t.centre[(size_t) t.count++] = f;
    for (int b = 0; b < kTierSize; ++b)
    {
        const size_t i = (size_t) b;
        if (b >= t.count) { t.poleR[i] = t.poleI[i] = t.feed[i] = t.toOffset[i] = t.calm[i] = 0.0f; t.toLeft[i] = t.toRight[i] = 1.0f; continue; }
        const double c = t.centre[i], left = b > 0 ? c - t.centre[i - 1] : spacing (c), right = b + 1 < t.count ? t.centre[i + 1] - c : spacing (c);
        const double r = std::exp (-2.0 * kPi * halfWidth (c) / rate), w = 2.0 * kPi * c / rate;
        t.poleR[i] = (float) (r * std::cos (w)); t.poleI[i] = (float) (r * std::sin (w)); t.feed[i] = (float) (1.0 - r);
        // Im (1 / H) of one pole = r sin (d) / (1 - r) for a partial d radians off the centre.
        t.toOffset[i] = (float) ((1.0 - r) / r * rate / (2.0 * kPi));   // Hz per unit
        t.calm[i] = (float) (1.0 - std::exp (-2.0 * kPi * 0.8 * halfWidth (c) / rate));
        t.toLeft[i] = (float) (1.0 / left); t.toRight[i] = (float) (1.0 / right);
    }
    t.interval = std::max (1, (int) std::lround (rate / 3000.0));
    t.glide = (float) (1.0 - std::exp (-1000.0 * t.interval / (6.0 * rate)));
    t.gateGoal.fill (1.0f);
}

void OctaveBank::reset() noexcept
{
    for (auto& t : tiers_)
    {
        for (auto& l : t.re) l.fill (0.0f);
        for (auto& l : t.im) l.fill (0.0f);
        for (auto& l : t.means) l.fill (0.0f);
        for (auto* l : { &t.half1R, &t.half1I, &t.half2R, &t.half2I, &t.share, &t.size, &t.offset }) l->fill (0.0f);
        t.gate = t.gateGoal;
        t.tick = 0;
    }
    downLine_.fill (0.0f);
    for (auto& l : slow_) l.fill (0.0f);
    for (auto& l : late_) l.fill (0.0f);
    count_ = place_ = 0;
    wait_.fill (0); open_.fill (1.0);
}

// Two neighbours with the same partial must not hold opposite halves of its phase.
bool OctaveBank::opposed (const Tier& a, size_t i, const Lane& ar, const Lane& ai, const Tier& b, size_t j, const Lane& br, const Lane& bi) noexcept
{
    if (a.share[i] * a.size[i] < 1.0e-6f || b.share[j] * b.size[j] < 1.0e-6f || ar[i] * br[j] + ai[i] * bi[j] >= 0.0f) return false;
    // Only when both see the same frequency.
    return std::abs (a.centre[i] + a.offset[i] - b.centre[j] - b.offset[j]) < 0.35 * (b.centre[j] - a.centre[i]);
}

// The weaker one turns over; it usually is weak because the partial only just
// reaches it, so nothing is heard.
void OctaveBank::align (Tier& t, Lane& re, Lane& im) noexcept
{
    for (size_t i = 0; i + 1 < (size_t) t.count; ++i)
    {
        if (! opposed (t, i, re, im, t, i + 1, re, im)) continue;
        const size_t k = t.share[i] * t.size[i] < t.share[i + 1] * t.size[i + 1] ? i : i + 1;
        re[k] = -re[k]; im[k] = -im[k];
    }
}

void OctaveBank::alignTiers() noexcept
{
    Tier &a = tiers_[0], &b = tiers_[1];
    if (b.count == 0) return;
    const size_t i = (size_t) a.count - 1;
    if (opposed (a, i, a.half1R, a.half1I, b, 0, b.half1R, b.half1I)) { b.half1R[0] = -b.half1R[0]; b.half1I[0] = -b.half1I[0]; }
    if (opposed (a, i, a.half2R, a.half2I, b, 0, b.half2R, b.half2I)) { b.half2R[0] = -b.half2R[0]; b.half2I[0] = -b.half2I[0]; }
}

OctaveBank::Out OctaveBank::run (Tier& t, double input) noexcept
{
    const Vec x ((float) (2.0 * input)); // half of a real wave turns the other way
    const Vec one (1.0f), zero (0.0f), half (0.5f), faint (1.0e-8f), tiny (1.0e-18f);
    Vec d1, d2, u1, u2, p0;
    for (int band = 0; band < t.count; band += kLanes)
    {
        const size_t b = (size_t) band;
        const Vec ar = Vec::load (&t.poleR[b]), ai = Vec::load (&t.poleI[b]), g = Vec::load (&t.feed[b]);
        Vec inR = x, inI = zero, lastR, lastI;
        for (int k = 0; k < kPoles; ++k)
        {
            const Vec r = Vec::load (&t.re[k][b]), i = Vec::load (&t.im[k][b]);
            const Vec nr = mulAdd (g, inR, ar * r - ai * i), ni = mulAdd (g, inI, ar * i + ai * r);
            nr.store (&t.re[k][b]); ni.store (&t.im[k][b]);
            lastR = inR; lastI = inI; inR = nr; inI = ni;
        }

        // Where the partial lies: the last pole's input over its output is 1 / H.
        // A second partial near by makes it swing at the beat; averages over two poles
        // calm it down.
        const Vec calm = Vec::load (&t.calm[b]);
        const auto mean = [&] (int which, Vec v)
        {
            float *p = &t.means[2 * which][b], *r = &t.means[2 * which + 1][b];
            Vec m = Vec::load (p), n = Vec::load (r);
            m = mulAdd (calm, v - m, m); m.store (p);
            n = mulAdd (calm, m - n, n); n.store (r);
            return n;
        };
        const Vec power = mean (0, mulAdd (inR, inR, inI * inI)), before = mean (1, mulAdd (lastR, lastR, lastI * lastI));
        const Vec crossR = mean (2, mulAdd (lastR, inR, lastI * inI)), crossI = mean (3, lastI * inR - lastR * inI);
        const Vec q = crossI / (power + tiny);
        // One partial makes the two poles fully coherent, two of equal strength do not.
        const Vec purity = mulAdd (crossR, crossR, crossI * crossI) / (power * before + tiny * tiny);
        const Vec clean = larger (smaller ((purity - Vec (0.6f)) * Vec (1.0f / 0.3f), one), zero);
        const Vec off = q * Vec::load (&t.toOffset[b]);
        const Vec d = smaller (choose (off < zero, zero - off * Vec::load (&t.toLeft[b]), off * Vec::load (&t.toRight[b])), one);
        const Vec share = clean * (one - d * d * (Vec (3.0f) - (d + d)));
        // Undo the three poles: times (1 + j q)^3. Outside of its share a band is silent anyway.
        const Vec c = smaller (larger (q, Vec (-1.2f)), Vec (1.2f)), cc = c * c;
        const Vec kr = one - Vec (3.0f) * cc, ki = c * (Vec (3.0f) - cc);
        const Vec zr = inR * kr - inI * ki, zi = inR * ki + inI * kr;
        const Vec squared = mulAdd (zr, zr, zi * zi) + tiny, size = root (squared);
        // Below -80 dBFS the band fades out.
        const Vec weight = share * Vec::load (&t.gate[b]) * (squared / (squared + faint));
        share.store (&t.share[b]); size.store (&t.size[b]); off.store (&t.offset[b]);

        const Vec cr = zr / size, ci = zi / size;                   // the bare phase
        const auto halve = [&] (Vec pr, Vec pi, Lane& stateR, Lane& stateI, Vec& hr, Vec& hi)
        {
            // cos and sin of half the angle, then the sign nearest to the last one
            hr = root (larger (half * (one + pr), zero));
            hi = root (larger (half * (one - pr), zero));
            hi = choose (pi < zero, zero - hi, hi);
            const Vec turn = hr * Vec::load (&stateR[b]) + hi * Vec::load (&stateI[b]);
            hr = choose (turn < zero, zero - hr, hr);
            hi = choose (turn < zero, zero - hi, hi);
            hr.store (&stateR[b]); hi.store (&stateI[b]);
        };
        const Vec loud = weight * size;
        if (voices_ & (down1 | down2))
        {
            Vec hr, hi;
            halve (cr, ci, t.half1R, t.half1I, hr, hi);
            d1 = mulAdd (hr, loud, d1);
            if (voices_ & down2) { Vec ir, ii; halve (hr, hi, t.half2R, t.half2I, ir, ii); d2 = mulAdd (ir, loud, d2); }
        }
        if (voices_ & (up1 | up2))
        {
            const Vec sr = cr * cr - ci * ci, si = (cr + cr) * ci;
            u1 = mulAdd (sr, loud, u1);
            if (voices_ & up2) u2 = mulAdd (sr * sr - si * si, loud, u2);
        }
        if (voices_ & plain) p0 = mulAdd (zr, weight, p0);
    }

    if (++t.tick >= t.interval)
    {
        t.tick = 0;
        if (voices_ & (down1 | down2)) align (t, t.half1R, t.half1I);
        if (voices_ & down2) align (t, t.half2R, t.half2I);
        if (&t == &tiers_[1] && (voices_ & (down1 | down2))) alignTiers();
        const Vec glide (t.glide);
        for (size_t b = 0; b < (size_t) t.count; b += kLanes)
        {
            const Vec g = Vec::load (&t.gate[b]);
            mulAdd (glide, Vec::load (&t.gateGoal[b]) - g, g).store (&t.gate[b]);
        }
    }
    return { sum (d1), sum (d2), sum (u1), sum (u2), sum (p0) };
}

OctaveBank::Out OctaveBank::process (double x) noexcept
{
    // Down to a quarter of the rate, up again, one short kernel each way.
    for (size_t i = 0; i + 1 < downLine_.size(); ++i) downLine_[i] = downLine_[i + 1];
    downLine_.back() = (float) x;
    if (count_ == 0)
    {
        const Out y = run (tiers_[0], dot (downLine_.data(), downKernel_.data(), kDownTaps));
        for (size_t v = 0; v < numVoices; ++v)
        {
            auto& line = slow_[v];
            for (size_t i = line.size() - 1; i > 0; --i) line[i] = line[i - 1];
            line[0] = (float) y[v];
        }
    }
    const Out high = run (tiers_[1], x);
    Out out {};
    place_ = (place_ + 1) & 63;
    for (size_t v = 0; v < numVoices; ++v)
    {
        late_[v][(size_t) place_] = (float) high[v];
        if ((voices_ & (1 << v)) == 0) continue;
        double s = late_[v][(size_t) ((place_ - extra_) & 63)];
        for (size_t i = 0; i < slow_[v].size(); ++i) s += (double) upKernel_[(size_t) count_ + i * kDivide] * slow_[v][i];
        if (open_[v] < 1.0)
        {
            if (wait_[v] > 0) { --wait_[v]; continue; }
            open_[v] = std::min (1.0, open_[v] + fade_);
            s *= smoothStep (open_[v]);
        }
        out[v] = s;
    }
    count_ = (count_ + 1) % kDivide;
    return out;
}

int OctaveBank::partials (Partial* out, int most, double floorDb) const noexcept
{
    float loudest = 1.0e-4f;
    for (const auto& t : tiers_) for (size_t b = 0; b < (size_t) t.count; ++b) loudest = std::max (loudest, t.share[b] * t.size[b]);
    const float floor = loudest * (float) dsp::dbToGain (floorDb);
    int found = 0, band = 0;
    float lastShare = 0.0f;
    for (const auto& t : tiers_)
        for (size_t b = 0; b < (size_t) t.count && found < most; ++b, ++band)
        {
            if (t.share[b] < 0.35f || t.size[b] < floor) continue;
            const double hertz = t.centre[b] + t.offset[b];
            if (found > 0 && hertz - out[found - 1].hertz < 0.6 * spacing (hertz))
            {
                if (t.share[b] > lastShare) { out[found - 1] = { hertz, t.size[b], band }; lastShare = t.share[b]; }
                continue;
            }
            out[found++] = { hertz, t.size[b], band };
            lastShare = t.share[b];
        }
    return found;
}
} // namespace mr::pitch
