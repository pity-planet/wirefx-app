// Four or six taps on one line, each at its own share of the time, with level and place.
#include "TapWork.h"

namespace mr::delay
{
namespace
{
class TapField : public EchoBlock
{
public:
    enum Param { time, feedback, mix, count, diffusion, highcut, lowcut, modrate, moddepth, scale1, level1, pan1, note = scale1 + 18, spread };
    static constexpr int kTaps = 6;
    static constexpr double kDepth = 0.004;         // seconds at Mod Depth 100
    using EchoBlock::EchoBlock;

    double tailSeconds() const noexcept override { return 0.02 + loopTail (0.001 * timeMs (time, note), share (feedback)); }

private:
    struct Channel
    {
        Line line;
        FadeTap loop;
        std::array<FadeTap, kTaps> tap;
        Cut low { Cut::Kind::low }, high { Cut::Kind::high };
        std::array<Spreader, 2> spread;
    };

    void setup() override
    {
        const double fs = sampleRate();
        around_ = (int) std::lround (0.0133 * fs);  // both sides need the same time in all
        for (int c = 0; c < 2; ++c)
        {
            auto& q = ch_[(size_t) c];
            q.line.prepare ((2.5 + kDepth) * fs); q.loop.prepare (fs);
            for (auto& t : q.tap) t.prepare (fs);
            q.low.prepare (fs); q.high.prepare (fs);
            const int first = (int) std::lround ((c == 0 ? 0.00503 : 0.00691) * fs);
            q.spread[0].prepare (first); q.spread[1].prepare (around_ - first);
        }
        for (auto& s : seat_) s.prepare (fs);
        for (auto& g : early_) g.prepare (fs, 15.0); for (auto& g : sway_) g.prepare (fs, 15.0);
        fb_.prepare (fs, 10.0); smear_.prepare (fs, 20.0); balance_.prepare (fs); sweep_.prepare (fs);
    }
    void clear() noexcept override
    {
        for (auto& q : ch_) { q.line.clear(); q.low.clear(); q.high.clear(); for (auto& s : q.spread) s.clear(); }
        sweep_.clear();
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate(), samples = 0.001 * timeMs (time, note) * fs, least = Line::kNearest;
        const int used = choice (count) == 0 ? 4 : 6;
        double power = 0.0;
        for (int k = 0; k < used; ++k) power += std::pow (share (level1 + 3 * k), 2.0);
        const double even = evenPower (power), depth = share (moddepth) * kDepth * fs;
        for (int k = 0; k < kTaps; ++k)
        {
            const auto n = (size_t) k;
            const double place = std::max (share (scale1 + 3 * k) * samples - 1.0, least);
            // A tap that goes through the diffuser is read earlier by the time that takes.
            const bool early = share (diffusion) > 0.0 && place - around_ >= least;
            const double from = early ? place - around_ : place;
            early_[n].to (early ? 1.0 : 0.0, now);
            for (auto& q : ch_) q.tap[n].to (from, now);
            if (now || depth > 0.0) sway_[n].to (depth > 0.0 ? std::min (1.0, 0.95 * (from - least) / depth) : 0.0, now);        // without depth nothing hangs on it: it stays, while the sweep dies away
            seat_[n].set (k < used ? even * share (level1 + 3 * k) : 0.0, share (pan1 + 3 * k), now);
        }
        for (auto& q : ch_)
        {
            q.loop.to (samples - 1.0, now);
            q.low.set (value (lowcut), ! atMin (lowcut), now); q.high.set (value (highcut), ! atMax (highcut), now);
        }
        fb_.to (share (feedback), now); smear_.to (0.65 * share (diffusion), now);
        balance_.set (share (mix), 0.0, now); sweep_.set (value (modrate), depth, now);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double turn = 0.5 * share (spread);
        for (int i = 0; i < n; ++i)
        {
            const double fb = fb_.next(), g = smear_.next();
            balance_.next(); sweep_.next();
            const double swing[2] { sweep_.sine(), sweep_.sine (turn) };
            double plain[2] {}, spreading[2] {};
            for (size_t k = 0; k < kTaps; ++k)
            {
                seat_[k].next();
                const double e = early_[k].next(), reach = sway_[k].next();
                if (seat_[k].silent()) continue;
                double a = 0.0, b = 0.0;
                seat_[k].add (ch_[0].tap[k].read (ch_[0].line, swing[0] * reach), ch_[1].tap[k].read (ch_[1].line, swing[1] * reach), a, b);
                plain[0] += (1.0 - e) * a; plain[1] += (1.0 - e) * b;
                spreading[0] += e * a; spreading[1] += e * b;
            }
            for (int c = 0; c < 2; ++c)
            {
                auto& q = ch_[(size_t) c];
                float& x = c == 0 ? l[i] : r[i];
                // The loop is as long as the whole pattern and takes no tap with it. The cuts
                // stand in front of the line, so a pass meets them once.
                q.line.write (q.high.process (q.low.process (x + loopLimit (fb * q.loop.read (q.line)))));
                const double w = plain[c] + q.spread[1].process (q.spread[0].process (spreading[c], g), g);
                x = (float) (balance_.dry.value() * x + balance_.wet.value() * w);
            }
        }
    }

    std::array<Channel, 2> ch_;
    std::array<Seat, kTaps> seat_;
    std::array<Glide, kTaps> early_;                // 1: read early and sent through the diffuser
    std::array<Glide, kTaps> sway_;
    Glide fb_, smear_;
    Balance balance_;
    Sweep sweep_;
    int around_ = 0;
};
} // namespace

void addTapField (Registry& r)
{
    EffectInfo i;
    i.id = "delay.taps"; i.name = "Tap Field";
    i.reference = "Line 6 HX Multitap 4 and Multitap 6";
    i.note = "Built from published controls, ranges and descriptions. The inside of the original is not public; the structure here is our own. "
             "The taps together are never louder than one tap at full level. Taps shorter than 14 ms are not diffused.";
    i.params = {
        timeParam ("time", "Time", 20.0, 2500.0, 800.0), feedbackParam (35.0), mixParam (58.0), choiceParam ("count", "Taps", { "4", "6" }, 0),
        percentParam ("diffusion", "Diffusion", 20.0), highCutParam(), hertzParam ("lowcut", "Low Cut", 20.0, 1000.0, 20.0, 0.35), modRateParam(), modDepthParam (0.0),
    };
    constexpr double tap[6][3] { { 25.0, 70.0, -60.0 }, { 50.0, 80.0, 60.0 }, { 75.0, 90.0, -60.0 }, { 100.0, 100.0, 0.0 }, { 62.5, 60.0, 80.0 }, { 87.5, 60.0, -80.0 } };
    for (int k = 0; k < 6; ++k)
    {
        const std::string number = std::to_string (k + 1), name = "Tap " + number;
        i.params.push_back (percentParam (("scale" + number).c_str(), (name + " Scale").c_str(), tap[k][0], 1.0, 100.0));
        i.params.push_back (percentParam (("level" + number).c_str(), (name + " Level").c_str(), tap[k][1]));
        i.params.push_back (percentParam (("pan" + number).c_str(), (name + " Pan").c_str(), tap[k][2], -100.0, 100.0));
    }
    i.params.push_back (noteParam());
    i.params.push_back (percentParam ("spread", "Modulation Spread", 0.0));
    addBlock<TapField> (r, i);
}
} // namespace mr::delay
