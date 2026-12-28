// A clean boost with punch: a flat gain, and on top of it the front of every note, found
// by two followers of different speed, comes out harder and brighter than what follows.
#include "Shapes.h"
#include "Voice.h"

namespace mr::drive
{
namespace
{
constexpr float kLevel = 32.0f;                                         // a boost is louder than bypass: Level takes that back

class ClearPush final : public Voice
{
public:
    ClearPush() : Voice ({ 4, 20.0, false, 0, true }) { setParameter (drive, 40.0f); setParameter (level, kLevel); }
    static EffectInfo describe()
    {
        EffectInfo i;
        i.id = "drive.clear-push"; i.name = "Clear Push"; i.category = "Drive"; i.reference = "BOSS CLEAN BOOST (GX-10/GX-100, GT-1000)";
        i.note = "The controls and their ranges are the maker's, and so are the peaking Bottom and Tone and the loss above 7 kHz that were measured on a unit of this series. The rest of the original is not public: "
                 "up to 24 dB of flat gain, and up to 1.5 dB more level and 15 dB more treble in the first moments of a note, are our idea of a clean boost with punch. The bend starts one decibel below full scale.";
        i.params = commonParams ("boost", "Boost", 40);
        i.params[level].def = kLevel;
        return i;
    }

private:
    struct Side { Curve::Memory memory; Ramp gain, front; dsp::OnePole air; double quick = 0.0, slow = 0.0; };
    void prepareVoice() override
    {
        // Straight up to -1 dBFS on one side and to 0 dBFS on the other: a trace of the
        // second harmonic is the first thing to be heard.
        curve_.set ([] (double x) { constexpr double knee = 0.891; return shapes::lopsided (x, 0.934, 1.06, [x] (double v) { return shapes::hard (v, x >= 0.0 ? 1.0 - knee / 0.934 : 1.0 - 1.0 / 1.06); }); }, 8.0);
        const auto per = [this] (double ms) { return 1.0 - std::exp (-1000.0 / (ms * rate())); };
        quickUp_ = per (0.4); quickDown_ = per (60.0); slowUp_ = per (28.0); slowDown_ = per (90.0);
        for (auto& s : side_) s.air.set (rate(), 1700.0);
    }
    void resetVoice (int c) noexcept override { auto& s = side_[c]; s.memory = curve_.rest(); s.air.reset(); s.quick = s.slow = 0.0; s.gain.to (gain_, 1, true); s.front.to (0.0, 1, true); }
    void shareVoice() noexcept override { side_[1] = side_[0]; }
    void tune (double amount) noexcept override
    {
        gain_ = dsp::dbToGain (24.0 * amount);
        for (auto& s : side_)
        {
            // 0 while a note rings, 1 when the quick follower stands 9 dB above the slow one.
            const double ahead = s.quick > 1.0e-4 ? std::clamp ((dsp::gainToDb (s.quick / (s.slow + 1.0e-5)) - 1.5) / 7.5, 0.0, 1.0) : 0.0;
            s.gain.to (gain_, 32, false); s.front.to (ahead, 32, false);
        }
    }
    double before (int c, double x) noexcept override
    {
        auto& s = side_[c];
        const double now = std::abs (x);
        s.quick += (now > s.quick ? quickUp_ : quickDown_) * (now - s.quick);
        s.slow += (s.quick > s.slow ? slowUp_ : slowDown_) * (s.quick - s.slow);
        const double front = s.front.next();
        return s.gain.next() * ((1.0 + 0.2 * front) * x + 4.6 * front * s.air.high (x));
    }
    double core (int c, double x) noexcept override { return curve_.process (side_[c].memory, x); }

    Curve curve_;
    Side side_[2];
    double gain_ = 1.0, quickUp_ = 0.1, quickDown_ = 0.01, slowUp_ = 0.01, slowDown_ = 0.001;
};
} // namespace

void addClearPush (Registry& r) { r.add ({ ClearPush::describe(), [] { return std::make_unique<ClearPush>(); } }); }
} // namespace mr::drive
