// A small transform codec, starved of bits. Lapped cosine transform, middle and side, hearing
// bands with a masking threshold, one step size per band: what falls below half a step is
// gone. The choice of what survives is renewed at a rate of its own, packets of frames get lost,
// and the spectrum can be held, every line turning on at the speed it had.
#include "../utility/Fft.h"
#include "Parts.h"

namespace mr::texture
{
namespace
{
class ThinStream : public EchoBlock
{
public:
    enum Param { loss, speed, filter, freq, verb, global, mode, packets, slope, freeze, freezer, gate, level, note };
    using EchoBlock::EchoBlock;
    int latencySamples() const noexcept override { return 2 * n_; }
    double tailSeconds() const noexcept override { return on (freeze) ? delay::kLongestTail : 1.6; }

private:
    static constexpr int kBands = 24, kPast = 16;
    static constexpr std::array<double, kBands + 1> kEdges { 0, 100, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 96000 };
    using Line = std::vector<float>;

    struct Channel // middle or side
    {
        Line in, out, lap, re, im, lastRe, lastIm, mag, phase, turn, x, rawRe, rawIm;
        std::vector<char> alive;
        std::array<double, kBands> step {}, twist {};
        std::array<Line, kPast> past;
        double before = 0.0, make = 1.0;
    };
    struct Comb { dsp::DelayLine line; dsp::OnePole damp; int length = 1; };

    void setup() override
    {
        const double fs = sampleRate();
        n_ = 512 << std::clamp ((int) std::lround (std::log2 (fs / 48000.0)), 0, 2);
        const auto n = (size_t) n_;
        fft_.prepare (2 * n_);
        for (auto* v : { &window_, &preC_, &preS_, &endC_, &endS_, &a_, &b_ }) v->assign (2 * n, 0.0f);
        for (auto* v : { &postC_, &postS_, &turnC_, &turnS_, &shape_ }) v->assign (n, 1.0f);
        const double n0 = 0.5 * (n_ + 1);
        for (size_t i = 0; i < 2 * n; ++i)
        {
            const double d = (double) i;
            window_[i] = (float) std::sin (kPi * (d + 0.5) / (2 * n_));
            preC_[i] = (float) std::cos (kPi * d / (2 * n_)); preS_[i] = (float) std::sin (kPi * d / (2 * n_));
            endC_[i] = (float) std::cos (kPi * (d + n0) / (2 * n_)); endS_[i] = (float) std::sin (kPi * (d + n0) / (2 * n_));
        }
        for (size_t k = 0; k < n; ++k)
        {
            const double d = (double) k;
            postC_[k] = (float) std::cos (kPi * n0 * (d + 0.5) / n_); postS_[k] = (float) std::sin (kPi * n0 * (d + 0.5) / n_);
            turnC_[k] = (float) std::cos (kPi * n0 * d / n_); turnS_[k] = (float) std::sin (kPi * n0 * d / n_);
        }
        for (size_t b = 0; b <= kBands; ++b) edge_[b] = std::clamp ((int) std::lround (kEdges[b] / (0.5 * fs) * n_), 0, n_);
        edge_[kBands] = n_;
        for (auto& c : ch_)
        {
            c.in.assign (2 * n, 0.0f);
            for (auto* v : { &c.out, &c.lap, &c.re, &c.im, &c.lastRe, &c.lastIm, &c.mag, &c.phase, &c.turn, &c.x, &c.rawRe, &c.rawIm }) v->assign (n, 0.0f);
            for (auto& p : c.past) p.assign (n, 0.0f);
            c.alive.assign (n, 1);
        }
        constexpr std::array<double, 8> ms { 29.7, 37.1, 41.1, 43.7, 30.9, 36.3, 42.3, 45.1 };
        for (size_t i = 0; i < 8; ++i) { comb_[i].length = (int) (0.0014 * ms[i] * fs); comb_[i].line.prepare (comb_[i].length + 4); comb_[i].damp.set (fs, 3400.0); }
        for (size_t s = 0; s < 2; ++s) { spread_[s].prepare ((int) (0.01 * fs)); wide_[s] = (int) ((s == 0 ? 0.0051 : 0.0061) * fs); }
        ear_.prepare (fs); ear_.set (1.0, 90.0);
        for (auto* g : { &verb_, &out_ }) g->prepare (fs, 25.0);
        door_.prepare (fs, 8.0);
    }
    void clear() noexcept override
    {
        for (auto& c : ch_)
        {
            for (auto* v : { &c.in, &c.out, &c.lap, &c.re, &c.im, &c.lastRe, &c.lastIm, &c.mag, &c.phase, &c.turn, &c.x, &c.rawRe, &c.rawIm }) std::fill (v->begin(), v->end(), 0.0f);
            for (auto& p : c.past) std::fill (p.begin(), p.end(), 0.0f);
            std::fill (c.alive.begin(), c.alive.end(), (char) 1); c.step.fill (0.0); c.twist.fill (0.0); c.before = 0.0; c.make = 1.0;
        }
        for (auto& c : comb_) { c.line.reset(); c.damp.reset(); }
        for (auto& s : spread_) s.reset();
        ear_.reset(); door_.snap (1.0); dice_.clear();
        at_ = 0; now_ = 0; bad_ = good_ = loop_ = round_ = 0; wait_ = 0.0; held_ = 0.0f; caught_ = false; reshape_ = true;
    }
    void update (bool now) noexcept override
    {
        const double g = share (global);
        loss_ = g * share (loss);
        speed_ = noteHz (choice (note), value (speed), bpm(), 0.25, 40.0);
        verb_.to (0.6 * g * share (verb), now); out_.to (dsp::dbToGain (value (level)), now);
        reshape_ = true;
    }
    void reshape() noexcept
    {
        reshape_ = false;
        const double w = share (global) * share (filter), fs = sampleRate();
        if (w <= 0.0) { std::fill (shape_.begin(), shape_.end(), 1.0f); return; }
        const double half = std::exp2 (between (5.0, 0.18, w)), top = value (freq) * half, low = value (freq) / half;
        const double order = std::array<double, 3> { 2.0, 8.0, 32.0 }[(size_t) choice (slope)], make = 1.0 + 1.2 * w;
        for (int k = 0; k < n_; ++k)
        {
            const double f = (k + 0.5) * 0.5 * fs / n_;
            const double a = std::min (60.0, order * std::log (low / f)), b = std::min (60.0, order * std::log (f / top));
            shape_[(size_t) k] = (float) (make / std::sqrt ((1.0 + std::exp (a)) * (1.0 + std::exp (b))));
        }
    }

    void analyse (Channel& c) noexcept
    {
        const auto n = (size_t) n_;
        std::swap (c.lastRe, c.re); std::swap (c.lastIm, c.im);
        for (size_t i = 0; i < 2 * n; ++i) { const float v = window_[i] * c.in[i]; a_[i] = v * preC_[i]; b_[i] = -v * preS_[i]; }
        fft_.forward (a_.data(), b_.data());
        for (size_t k = 0; k < n; ++k) { c.re[k] = a_[k] * postC_[k] + b_[k] * postS_[k]; c.im[k] = b_[k] * postC_[k] - a_[k] * postS_[k]; }
        std::copy (c.in.begin() + n_, c.in.end(), c.in.begin());
    }
    void synthesise (Channel& c) noexcept
    {
        const auto n = (size_t) n_;
        for (size_t k = 0; k < n; ++k) { a_[k] = c.x[k] * turnC_[k]; b_[k] = c.x[k] * turnS_[k]; }
        std::fill (a_.begin() + n_, a_.end(), 0.0f); std::fill (b_.begin() + n_, b_.end(), 0.0f);
        fft_.forward (b_.data(), a_.data()); // exchanged: backwards
        const float scale = 2.0f / (float) n_;
        for (size_t i = 0; i < n; ++i)
        {
            c.out[i] = c.lap[i] + scale * window_[i] * (a_[i] * endC_[i] - b_[i] * endS_[i]);
            c.lap[i] = scale * window_[i + n] * (a_[i + n] * endC_[i + n] - b_[i + n] * endS_[i + n]);
        }
    }
    // Holds the spectrum. Solid stays; slushy leans towards what is played at the rate of Speed.
    void hold (Channel& c, bool first, double follow) noexcept
    {
        for (size_t k = 0; k < (size_t) n_; ++k)
        {
            const float re = c.re[k], im = c.im[k], size = std::sqrt (re * re + im * im);
            bool take = first;
            if (! first)
            {
                c.phase[k] += c.turn[k]; if (c.phase[k] > 3.14159265f) c.phase[k] -= 6.28318531f; else if (c.phase[k] < -3.14159265f) c.phase[k] += 6.28318531f;
                if (follow > 0.0) { take = size > 1.5f * c.mag[k]; c.mag[k] += (float) follow * (size - c.mag[k]); }
            }
            if (take)
            {
                if (first) c.mag[k] = size;
                c.phase[k] = std::atan2 (im, re);
                c.turn[k] = std::atan2 (im * c.lastRe[k] - re * c.lastIm[k], re * c.lastRe[k] + im * c.lastIm[k]);
            }
        }
    }
    // Which lines are worth their bits: masking by the neighbours, and a floor under the loudest band.
    void plan (Channel& c, const std::array<double, kBands>& e, double amount) noexcept
    {
        const double top = *std::max_element (e.begin(), e.end()), under = top * std::pow (10.0, -0.1 * (78.0 - 54.0 * amount));
        for (int b = 0; b < kBands; ++b)
        {
            double t = under;
            for (int m = 0; m < kBands; ++m) t = std::max (t, e[(size_t) m] * mask_[(size_t) (b - m + kBands)]);
            const double step = std::sqrt (12.0 * t);
            c.step[(size_t) b] = step; c.twist[(size_t) b] = kPi * dice_.both();
            for (int k = edge_[(size_t) b]; k < edge_[(size_t) b + 1]; ++k)
            {
                const auto i = (size_t) k;
                c.alive[i] = c.re[i] * c.re[i] + c.im[i] * c.im[i] > 0.6 * step * step;
            }
        }
    }
    void code (Channel& c, const Channel& other, bool side, bool renew) noexcept
    {
        const auto kind = choice (mode); // standard, inverse, jitter
        const double amount = std::min (1.0, loss_ * (side ? 1.2 : 1.0) * (kind == 2 ? 0.75 : 1.0));
        std::array<double, kBands> e {};
        double all = 0.0;
        for (size_t b = 0; b < kBands; ++b)
        {
            double sum = 0.0;
            for (int k = edge_[b]; k < edge_[b + 1]; ++k) sum += 0.5 * (c.re[(size_t) k] * c.re[(size_t) k] + c.im[(size_t) k] * c.im[(size_t) k]);
            all += sum; e[b] = sum / std::max (1, edge_[b + 1] - edge_[b]);
        }
        if (renew || all > 4.0 * c.before) { plan (c, e, amount); c.before = all; }
        const int stop = (int) (between (20000.0, 2400.0, std::pow (amount, 1.2)) / (0.5 * sampleRate()) * n_);
        double kept = 0.0;
        for (size_t b = 0; b < kBands; ++b)
        {
            const double step = c.step[b], turn = kind == 2 ? loss_ * c.twist[b] : 0.0;
            const float cs = (float) std::cos (turn), sn = (float) std::sin (turn), width = kind == 2 && side ? (float) (0.8 * loss_) : 0.0f;
            for (int k = edge_[b]; k < edge_[b + 1]; ++k)
            {
                const auto i = (size_t) k;
                const float x = cs * c.re[i] - sn * c.im[i] + width * (sn * other.re[i] + cs * other.im[i]);
                float y = x;
                if (amount > 0.001)
                {
                    y = 0.0f;
                    if (c.alive[i] && k < stop && step > 1.0e-12) y = (float) std::copysign (step * std::floor (std::abs (x) / step + 0.42), (double) x);
                }
                if (kind == 1) y = x - y;
                c.x[i] = y * shape_[i];
                kept += (double) y * y;
            }
        }
        // The decoder keeps the loudness, as far as there is something left to turn up.
        const double want = all > 1.0e-6 && kept > 1.0e-9 ? std::clamp (std::sqrt (all / kept), 0.7, kind == 1 ? 4.0 : 1.8) : c.make;
        c.make += 0.3 * (want - c.make);
        for (auto& v : c.x) v *= (float) c.make;
    }
    void frame() noexcept
    {
        const double fs = sampleRate(), hop = n_ / fs;
        if (reshape_) reshape();
        for (auto& c : ch_) analyse (c);
        const bool want = on (freeze), holding = want || held_ > 0.0f;
        if (holding)
        {
            double loud = 0.0; for (const float v : ch_[0].in) loud += v * v;
            const bool first = want && ! caught_, live = loud > 1.0e-4 * 2 * n_;
            for (auto& c : ch_) hold (c, first, want && live && choice (freezer) == 0 ? std::min (0.6, speed_ * hop) : 0.0);
            caught_ = want;
            held_ = std::clamp (held_ + (want ? 0.5f : -0.25f), 0.0f, 1.0f);
            for (auto& c : ch_)
                for (size_t k = 0; k < (size_t) n_; ++k)
                {
                    c.rawRe[k] = c.re[k]; c.rawIm[k] = c.im[k];
                    c.re[k] += held_ * (c.mag[k] * std::cos (c.phase[k]) - c.re[k]); c.im[k] += held_ * (c.mag[k] * std::sin (c.phase[k]) - c.im[k]);
                }
        }
        const double offset = 23.0 - 25.0 * loss_;
        for (int d = -kBands; d < kBands; ++d) mask_[(size_t) (d + kBands)] = std::pow (10.0, -0.1 * (offset + (d >= 0 ? 9.0 * d : -22.0 * d)));
        const bool renew = (wait_ -= hop) <= 0.0;
        if (renew) wait_ = 1.0 / speed_;
        code (ch_[0], ch_[1], false, renew); code (ch_[1], ch_[0], true, renew);
        if (holding) for (auto& c : ch_) { std::swap (c.re, c.rawRe); std::swap (c.im, c.rawIm); } // the next frame measures against the input

        // Packets: a run of good frames, a run of lost ones. The player fills the hole with silence or with the last ones it had.
        const int kind = choice (packets);
        if (kind == 0 || share (global) <= 0.0) bad_ = 0;
        else if (bad_ > 0) --bad_;
        else if (--good_ <= 0)
        {
            const double each = 1.0 / (speed_ * hop);
            bad_ = 1 + (int) (each * (0.2 + 0.7 * dice_.unit())); good_ = 1 + (int) (each * (0.6 + 2.4 * dice_.unit()) * (1.5 - loss_));
            loop_ = 1 + (int) (dice_.unit() * std::min (7.0, 0.5 * each)); round_ = 0;
        }
        const bool lost = bad_ > 0;
        for (auto& c : ch_)
        {
            if (lost && kind == 1) std::fill (c.x.begin(), c.x.end(), 0.0f);
            else if (lost) std::copy (c.past[(size_t) ((now_ - loop_ + round_ % loop_ + kPast) % kPast)].begin(), c.past[(size_t) ((now_ - loop_ + round_ % loop_ + kPast) % kPast)].end(), c.x.begin());
            else std::copy (c.x.begin(), c.x.end(), c.past[(size_t) now_].begin());
            synthesise (c);
        }
        if (lost) ++round_; else now_ = (now_ + 1) % kPast;
    }
    double tank (int s, double x) noexcept
    {
        double sum = 0.0;
        for (size_t i = 0; i < 4; ++i)
        {
            auto& c = comb_[i + 4 * (size_t) s];
            const double y = c.line.tap (c.length - 1);
            c.line.push (x + 0.84 * c.damp.low (y)); sum += y;
        }
        auto& p = spread_[(size_t) s];
        const double late = p.tap (wide_[(size_t) s] - 1), v = 0.4 * sum + 0.6 * late;
        p.push (v);
        return late - 0.6 * v;
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double shut = value (gate) <= -79.9 ? 0.0 : dsp::dbToGain (value (gate));
        for (int i = 0; i < n; ++i)
        {
            const double loud = ear_.process (std::max (std::abs (l[i]), std::abs (r[i])));
            door_.set (loud >= shut ? 1.0 : 0.0);
            const double open = door_.next(), v = verb_.next(), a = open * l[i], b = open * r[i], both = 0.35 * (a + b);
            const double x = a + v * tank (0, both), y = b + v * tank (1, both);
            const auto p = (size_t) at_;
            const double m = ch_[0].out[p], s = ch_[1].out[p], g = out_.next();
            ch_[0].in[(size_t) n_ + p] = (float) (0.5 * (x + y)); ch_[1].in[(size_t) n_ + p] = (float) (0.5 * (x - y));
            l[i] = (float) (g * (m + s)); r[i] = (float) (g * (m - s));
            if (++at_ == n_) { at_ = 0; frame(); }
        }
    }

    int n_ = 512, at_ = 0, now_ = 0, bad_ = 0, good_ = 0, loop_ = 1, round_ = 0;
    utility::Fft fft_;
    Line window_, preC_, preS_, postC_, postS_, turnC_, turnS_, endC_, endS_, a_, b_, shape_;
    std::array<int, kBands + 1> edge_ {};
    std::array<double, 2 * kBands> mask_ {};
    std::array<Channel, 2> ch_;
    std::array<Comb, 8> comb_;
    std::array<dsp::DelayLine, 2> spread_;
    std::array<int, 2> wide_ {};
    dsp::Envelope ear_;
    Glide verb_, out_, door_;
    Dice dice_ { 0x3C6EF372u };
    double loss_ = 0, speed_ = 8, wait_ = 0;
    float held_ = 0;
    bool caught_ = false, reshape_ = true;
};
} // namespace

void addThinStream (Registry& r)
{
    EffectInfo i;
    i.id = "texture.thin-stream"; i.name = "Thin Stream"; i.reference = "Chase Bliss Lossy";
    i.note = "A real transform codec at far too low a rate, with lost packets, a steep band filter and a spectral freeze. Our own design after the published controls; it adds about 21 ms of delay.";
    i.params = { percentParam ("loss", "Loss", 72.0), hertzParam ("speed", "Speed", 0.25, 40.0, 7.0, 0.4, true), percentParam ("filter", "Filter", 0.0), hertzParam ("freq", "Freq", 100.0, 8000.0, 1100.0, 0.35),
        percentParam ("verb", "Verb", 25.0), percentParam ("global", "Global", 100.0), choiceParam ("mode", "Mode", { "Standard", "Inverse", "Jitter" }, 0), choiceParam ("packets", "Packets", { "Clean", "Loss", "Repeat" }, 2),
        choiceParam ("slope", "Slope", { "6 dB", "24 dB", "96 dB" }, 1), switchParam ("freeze", "Freeze", false), choiceParam ("freezer", "Freezer", { "Slushy", "Solid" }, 1),
        decibelParam ("gate", "Gate", -80.0, -20.0, -80.0), decibelParam ("level", "Level", -24.0, 12.0, 0.0), noteParam() };
    addBlock<ThinStream> (r, i);
}
} // namespace mr::texture
