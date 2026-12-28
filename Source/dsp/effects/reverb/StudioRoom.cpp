// Deep Room: early reflections and tail as two rooms, one behind the other. The network is the
// one in StudioTank.h; no other block uses it.
#include "StudioParts.h"
#include "StudioTank.h"

namespace mr::reverb
{
namespace
{
using namespace studio;

struct Place3
{
    const char* name;
    double size, early, attack, shape, diffusion, density, speed, depth, low, high, top; // m, m, ms, .., against the knobs, highest Hz of the tail
    StudioWalls walls;
    StudioColour colour;
};
constexpr Place3 kPlaces[]
{
    { "Large Room",    26, 22,   0, 0.0, 0.80, 0.70, 1.0, 1.0, 1.00, 1.00, 20000, StudioWalls::concert, StudioColour::now },
    { "Medium Room",   14, 12,   0, 0.0, 0.82, 0.72, 1.1, 0.8, 1.00, 1.00, 20000, StudioWalls::room,    StudioColour::now },
    { "Bright Room",   17, 11,   0, 0.0, 0.90, 0.76, 1.3, 1.2, 0.85, 1.60, 20000, StudioWalls::scatter, StudioColour::now },
    { "Large Chamber", 20,  8,   0, 0.0, 0.95, 0.82, 0.8, 0.7, 1.00, 1.00, 16000, StudioWalls::chamber, StudioColour::now },
    { "Dark Room",     24, 20,   0, 0.0, 0.55, 0.60, 1.2, 1.5, 1.15, 0.80, 11000, StudioWalls::room,    StudioColour::seventies },
    { "Dark Chamber",  16,  9,   0, 0.0, 0.92, 0.80, 0.8, 0.6, 1.10, 0.70, 9000,  StudioWalls::chamber, StudioColour::eighties },
    { "Dark Space",    52, 36, 160, 0.4, 0.90, 0.78, 0.7, 1.4, 1.20, 0.65, 8000,  StudioWalls::scatter, StudioColour::seventies },
    { "Dense Room",    11, 16,  45, -0.4, 1.00, 0.88, 1.0, 0.8, 0.95, 1.10, 18000, StudioWalls::scatter, StudioColour::now },
    { "Far Hall",      60, 48, 260, 0.6, 0.92, 0.80, 0.6, 1.2, 1.15, 0.85, 14000, StudioWalls::concert, StudioColour::now }
};

class StudioRoom : public ReverbBlock
{
public:
    enum { modeP, mixP, decayP, preP, balanceP, sizeP, earlyP, diffusionP, depthP, rateP, bassP, bassHzP, highP, highHzP, widthP, lowcutP, highcutP };
    using ReverbBlock::ReverbBlock;
protected:
    void build() override          { tank_.prepare (fs_); }
    void clear() noexcept override { fresh_ = true; }
    void settings (bool now) noexcept override
    {
        const Place3& p = kPlaces[choice (modeP)];
        const double big = std::exp2 ((value (sizeP) - 50.0) / 28.0), deep = 0.005 * kPi * value (balanceP);
        StudioTankSettings s;
        s.size = p.size * big; s.earlySize = p.early * std::exp2 ((value (earlyP) - 50.0) / 28.0);
        s.decay = value (decayP); s.lowDecay = value (bassP) * p.low; s.lowHz = value (bassHzP); s.highDecay = std::min (1.0, value (highP) * p.high); s.highHz = value (highHzP);
        s.preDelayMs = value (preP); s.attackMs = p.attack * std::min (2.0, big); s.shape = p.shape;
        s.diffusion = std::min (1.0, p.diffusion * (0.4 + 0.012 * value (diffusionP))); s.density = std::min (1.0, p.density * (0.6 + 0.008 * value (diffusionP)));
        s.modRate = value (rateP) * p.speed; s.modDepth = std::min (1.0, 0.01 * value (depthP) * p.depth);
        s.early = 1.55 * std::cos (deep); s.late = 1.35 * std::sin (deep); s.walls = p.walls; s.colour = p.colour;
        s.lowCutHz = value (lowcutP); s.highCutHz = std::min (p.top, (double) value (highcutP)); s.width = 0.01 * value (widthP);
        tank_.set (s);
        if (now || fresh_) { tank_.reset(); fresh_ = false; }
        levels (std::min (1.0, 2.0 - 0.02 * value (mixP)), 1.1 * std::min (1.0, 0.02 * value (mixP)));   // the room may be louder than the note
        trails (true, tank_.tailSeconds());
        const Decay curve ({ s.decay, s.lowDecay, s.lowHz, s.highDecay, s.highHz }, fs_);
        for (int b = 0; b < kBands; ++b) show (b, 3.0 / std::max (1.0e-6, curve.loss (curve.at (0.05), b)));
    }
    void tick() noexcept override {}
    void render (const float* l, const float* r, float* outL, float* outR, int n) noexcept override { tank_.process (l, r, outL, outR, n); }
private:
    StudioTank tank_;
    bool fresh_ = true;
};
} // namespace

void addStudioRoom (Registry& r)
{
    std::vector<std::string> names;
    for (const auto& p : kPlaces) names.push_back (p.name);
    addTo<StudioRoom> (r, "Reverb", { "reverb.deep-room", "Deep Room", "", "Valhalla DSP Room",
        "Early reflections of a room and a tail behind them, each with a size of its own, from a medium room to a far hall. Our own design, image sources and sixteen moving lines, after the published behaviour.",
        Method::behavioural,
        { choices ("mode", "Mode", names, 0), percent ("mix", "Mix", 42.0f), logParam ("decay", "Decay", Unit::seconds, 0.1f, 60.0f, 2.2f), linear ("predelay", "Pre-Delay", Unit::milliseconds, 0.0f, 500.0f, 8.0f, true),
          percent ("depth", "Early/Late", 62.0f), percent ("size", "Late Size", 50.0f), percent ("earlysize", "Early Size", 50.0f), percent ("diffusion", "Diffusion", 50.0f),
          percent ("moddepth", "Mod Depth", 40.0f), logParam ("modrate", "Mod Rate", Unit::hertz, 0.05f, 6.0f, 0.5f, true),
          linear ("bassmult", "Bass Mult", Unit::ratio, 0.2f, 3.0f, 1.15f), logParam ("bassfreq", "Bass Freq", Unit::hertz, 60.0f, 1200.0f, 260.0f),
          linear ("highmult", "High Mult", Unit::ratio, 0.05f, 1.0f, 0.5f), logParam ("highfreq", "High Freq", Unit::hertz, 700.0f, 16000.0f, 4800.0f),
          percent ("width", "Width", 100.0f, 0.0f, 150.0f), lowCutParam (60.0f), highCutParam (16000.0f) } });
}
} // namespace mr::reverb
