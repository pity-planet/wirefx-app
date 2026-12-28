#include "PartialBender.h"

namespace mr::pitch
{
namespace
{
constexpr int kLook = 32, kTune = 8;            // slow samples between two looks, and between two steps of a bend
constexpr double kFloor = -55.0;                // dB under the loudest partial
} // namespace

void PartialBender::prepare (double sampleRate)
{
    fs_ = sampleRate; room_.prepare (fs_); rate_ = fs_ / room_.divide();
    ear_.prepare (rate_, 10800.0); ear_.setVoices (OctaveBank::plain);
    picks_.prepare (rate_);
    for (auto& f : edge_) f.highpass (rate_, 2500.0, 0.7071);
    late_.prepare ((int) (0.01 * rate_));
    fall_ = std::exp (-1.0 / (0.006 * rate_)); ease_ = (float) (1.0 - std::exp (-2.0 * kPi * 14.0 / rate_));
    reset();
}

void PartialBender::reset() noexcept
{
    room_.reset(); ear_.reset(); picks_.reset(); late_.reset();
    for (auto& f : edge_) f.reset();
    for (auto* l : { &re_, &im_, &c_, &s_, &amp_, &step_, &hr_, &hi_, &hc_, &hs_, &near_[0], &near_[1], &near_[2], &near_[3] }) l->fill (0.0f);
    seen_.fill (0.0); off_.fill (0.0); hertz_.fill (0.0); goal_.fill (0.0); used_.fill (false); heard_.fill (false);
    tick_ = top_ = playing_ = 0; tuned_ = speed_; scratch_ = 0.0;
}

// Which partials sound, and who plays them.
void PartialBender::follow() noexcept
{
    std::array<OctaveBank::Partial, kVoices> found;
    const int count = ear_.partials (found.data(), kVoices, kFloor);
    heard_.fill (false);
    for (int k = 0; k < count; ++k)
    {
        const auto& p = found[(size_t) k];
        int best = -1; double near = std::max (9.0, 0.02 * p.hertz);
        for (int v = 0; v < top_; ++v)
            if (used_[(size_t) v] && ! heard_[(size_t) v]) { const double d = std::abs (hertz_[(size_t) v] - p.hertz); if (d < near) { near = d; best = v; } }
        const auto i = (size_t) std::max (best, 0);
        if (best >= 0) hertz_[i] += 0.5 * (p.hertz - hertz_[i]);           // half the way: two partials close together make the ear waver
        else
        {
            for (int v = 0; v < kVoices && best < 0; ++v) if (! used_[(size_t) v]) best = v;
            if (best < 0) continue;
            const auto n = (size_t) best;
            used_[n] = heard_[n] = true; hertz_[n] = p.hertz; goal_[n] = p.level; re_[n] = 1.0f; im_[n] = 0.0f; amp_[n] = 0.0f;
            hr_[n] = 1.0f; hi_[n] = 0.0f; seen_[n] = off_[n] = 0.0; for (auto& l : near_) l[n] = 0.0f;
            top_ = std::max (top_, best + 1);
            continue;
        }
        heard_[i] = true; goal_[i] = p.level;
    }
    playing_ = 0;
    for (int v = 0; v < top_; ++v)
    {
        const auto i = (size_t) v;
        if (! used_[i]) { amp_[i] = step_[i] = 0.0f; continue; }
        if (! heard_[i]) { goal_[i] *= 0.7; if (goal_[i] < 1.0e-6) { used_[i] = false; goal_[i] = 0.0; } }
        // How far the partial has turned against its oscillator since the last look. The stronger of two partials decides, whatever the weaker one does.
        const double angle = std::atan2 ((double) near_[3][i], (double) near_[2][i]);
        double turned = angle - seen_[i]; turned -= 2.0 * kPi * std::round (turned / (2.0 * kPi)); seen_[i] = angle;
        if (heard_[i]) off_[i] = std::clamp (off_[i] + 0.035 * turned * rate_ / (2.0 * kPi * kLook), -5.0, 5.0);
        // Above 11 kHz nothing comes out, and the last bit before it gives way.
        const double room = std::clamp ((SlowRoom::kTop - 200.0 - hertz_[i] * speed_) / 900.0, 0.0, 1.0);
        step_[i] = (float) ((goal_[i] * room - amp_[i]) / kLook);
        // The turning pointer loses or gains a little with each step.
        const float size = 1.5f - 0.5f * (re_[i] * re_[i] + im_[i] * im_[i]);
        re_[i] *= size; im_[i] *= size;
        const float still = 1.5f - 0.5f * (hr_[i] * hr_[i] + hi_[i] * hi_[i]);
        hr_[i] *= still; hi_[i] *= still;
        if (used_[i]) ++playing_;
    }
    while (top_ > 0 && ! used_[(size_t) top_ - 1]) { --top_; amp_[(size_t) top_] = step_[(size_t) top_] = 0.0f; }
    tune();
}

void PartialBender::tune() noexcept
{
    tuned_ = speed_;
    const double plain = 2.0 * kPi / rate_, unit = plain * speed_;
    for (int v = 0; v < top_; ++v)
    {
        const auto i = (size_t) v; const double hz = hertz_[i] + off_[i], w = std::min (unit * hz, kPi), h = plain * hz;
        c_[i] = (float) std::cos (w); s_[i] = (float) std::sin (w); hc_[i] = (float) std::cos (h); hs_[i] = (float) std::sin (h);
    }
}

double PartialBender::play (double x) noexcept
{
    ear_.process (x);
    if (tick_ % kLook == 0) follow();
    else if (tick_ % kTune == 0 && tuned_ != speed_) tune();
    tick_ = (tick_ + 1) % kLook;

    Vec total; const Vec in ((float) x), ease (ease_);
    for (int v = 0; v < top_; v += kLanes)
    {
        const auto i = (size_t) v;
        const Vec re = Vec::load (&re_[i]), im = Vec::load (&im_[i]), c = Vec::load (&c_[i]), s = Vec::load (&s_[i]);
        const Vec a = Vec::load (&amp_[i]) + Vec::load (&step_[i]), nr = mulSub (re, c, im * s), ni = mulAdd (re, s, im * c);
        nr.store (&re_[i]); ni.store (&im_[i]); a.store (&amp_[i]);
        total = mulAdd (a, ni, total);
        // The ear: the string times the pointer that turns the other way, and two low-passes at 14 Hz.
        const Vec hr = Vec::load (&hr_[i]), hi = Vec::load (&hi_[i]), hc = Vec::load (&hc_[i]), hs = Vec::load (&hs_[i]), pr = mulSub (hr, hc, hi * hs), pi = mulAdd (hr, hs, hi * hc);
        pr.store (&hr_[i]); pi.store (&hi_[i]);
        Vec n0 = Vec::load (&near_[0][i]), n1 = Vec::load (&near_[1][i]), n2 = Vec::load (&near_[2][i]), n3 = Vec::load (&near_[3][i]);
        n0 = mulAdd (ease, in * pr - n0, n0); n1 = mulAdd (ease, Vec (0.0f) - in * pi - n1, n1); n2 = mulAdd (ease, n0 - n2, n2); n3 = mulAdd (ease, n1 - n3, n3);
        n0.store (&near_[0][i]); n1.store (&near_[1][i]); n2.store (&near_[2][i]); n3.store (&near_[3][i]);
    }
    // The scratch of the pick, as late as the oscillators are.
    late_.push (edge_[1].process (edge_[0].process (x)));
    if (picks_.push (x)) scratch_ = 1.0; else scratch_ *= fall_;
    return sum (total) + 0.8 * scratch_ * late_.tap ((int) (0.004 * rate_));
}
} // namespace mr::pitch
