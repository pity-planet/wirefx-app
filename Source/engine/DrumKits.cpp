#include "DrumKits.h"

namespace mr::drums
{
double besselJ (int order, double x) noexcept
{
    // The trapezoid rule converges faster than any power for a periodic integrand.
    constexpr int n = 64;
    double sum = 0.0;
    for (int i = 0; i <= n; ++i)
    {
        const double t = dsp::kPi * i / n, v = std::cos (order * t - x * std::sin (t));
        sum += (i == 0 || i == n) ? 0.5 * v : v;
    }
    return sum / n;
}

const HeadMode& headMode (int index) noexcept
{
    static constexpr HeadMode modes[kNumHeadModes]
    {
        { 0, 2.404826 }, { 1, 3.831706 }, { 2, 5.135622 }, { 0, 5.520078 }, { 3, 6.380162 }, { 1, 7.015587 }, { 4, 7.588342 },
        { 2, 8.417244 }, { 0, 8.653728 }, { 5, 8.771484 }, { 3, 9.761023 }, { 6, 9.936110 }, { 1, 10.173468 }, { 4, 11.064709 },
        { 7, 11.086370 }, { 2, 11.619841 }, { 0, 11.791534 }, { 8, 12.225092 }, { 5, 12.338604 }, { 3, 13.015201 }, { 1, 13.323692 }
    };
    return modes[std::clamp (index, 0, kNumHeadModes - 1)];
}

std::vector<Partial> head (const Head& h)
{
    std::vector<Partial> out;
    double reference = 1.0, power = 0.0;
    dsp::Noise random (0x51ED270Bu + (uint32_t) (h.hz * 16.0));
    for (int i = 0; i < kNumHeadModes; ++i)
    {
        const auto& mode = headMode (i);
        const double ratio = std::pow (mode.zero / headMode (0).zero, h.stretch);
        // How well the stick reaches the mode, how well the mode reaches the
        // microphone, and the mass that moves with it.
        const double mass = std::pow (besselJ (mode.m + 1, mode.zero), 2.0) * (mode.m == 0 ? 1.0 : 0.5);
        double level = besselJ (mode.m, mode.zero * h.strike) * besselJ (mode.m, mode.zero * h.mic) / mass;
        if (i == 0) reference = level;
        level = level / reference * std::pow (ratio, h.tilt) * std::cos (mode.m * h.angle);
        const double w = 2.0 * dsp::kPi * h.hz * ratio * h.contactMs * 0.001;
        power += std::pow (level / (1.0 + w * w), 2.0);
        // The lowest mode pushes the most air, so it loses energy to it faster.
        const double t60 = h.t60 * (mode.m == 0 ? 1.0 : 1.2) / (1.0 + h.damping * (ratio - 1.0));
        const int copies = mode.m == 0 ? 1 : 2;
        for (int c = 0; c < copies; ++c)
        {
            Partial p;
            const double off = copies == 1 ? 0.0 : (c == 0 ? -1.0 : 1.0) * h.split * (0.7 + 0.3 * random.next());
            const double side = copies == 1 ? 0.0 : h.width * (c == 0 ? 1.0 : -1.0);
            p.hz = (float) (h.hz * ratio * (1.0 + off));
            p.t60 = (float) t60;
            p.pulse = (float) (level * (copies == 1 ? 1.0 : (c == 0 ? 0.6 : 0.4)));
            p.left = (float) (1.0 + side); p.right = (float) (1.0 - side);
            out.push_back (p);
        }
    }
    for (auto& p : out) p.pulse /= (float) std::sqrt (power);
    std::stable_sort (out.begin(), out.end(), [] (const Partial& a, const Partial& b) { return a.t60 > b.t60; });
    return out;
}

namespace
{
double curveAt (const std::vector<Point>& points, double hz, bool logarithmic)
{
    if (points.empty()) return logarithmic ? 1.0 : 0.0;
    if (hz <= points.front().hz) return points.front().value;
    for (size_t i = 1; i < points.size(); ++i)
        if (hz <= points[i].hz)
        {
            const double t = std::log (hz / points[i - 1].hz) / std::log (points[i].hz / points[i - 1].hz);
            return logarithmic ? std::exp (dsp::lerp (std::log (points[i - 1].value), std::log (points[i].value), t))
                               : dsp::lerp (points[i - 1].value, points[i].value, t);
        }
    return points.back().value;
}
} // namespace

std::vector<Partial> plate (const Plate& d)
{
    std::vector<Partial> out;
    dsp::Noise random (d.seed * 7919u + 13u);
    double pulsePower = 0.0, burstPower = 0.0;
    for (int i = 0; i < d.count; ++i)
    {
        // The modes of sheet metal crowd together without any harmonic order.
        const double u = (i + 0.5 + 0.45 * random.next()) / d.count;
        const double hz = d.low * std::pow (d.high / d.low, u);
        // Stick and ear are at different places, so the modes arrive with either sign.
        const double level = dsp::dbToGain (curveAt (d.level, hz, false)) * (1.0 + 0.6 * random.next()) * (random.next() < 0.0 ? -1.0 : 1.0);
        const double side = d.width * random.next();
        Partial p;
        p.hz = (float) hz;
        p.t60 = (float) (curveAt (d.t60, hz, true) * (1.0 + 0.2 * random.next()));
        p.pulse = p.burst = (float) level;
        p.left = (float) (1.0 + side); p.right = (float) (1.0 - side);
        const double w = 2.0 * dsp::kPi * hz * d.contactMs * 0.001, reach = 1.0 / (1.0 + w * w);
        pulsePower += 0.5 * level * level * reach * reach;
        burstPower += 0.5 * level * level;
        out.push_back (p);
    }
    // White noise of unit range through an envelope that falls 60 dB in burstDecay
    // leaves every mode with this amplitude on average.
    const double noise = std::sqrt (48000.0 * d.burstDecay * 0.0724 / 3.0);
    const double pulse = d.pulse / std::sqrt (std::max (pulsePower, 1.0e-12)), burst = d.burst / (noise * std::sqrt (std::max (burstPower, 1.0e-12)));
    for (auto& p : out) { p.pulse *= (float) pulse; p.burst *= (float) burst; }
    std::stable_sort (out.begin(), out.end(), [] (const Partial& a, const Partial& b) { return a.t60 > b.t60; });
    return out;
}

namespace
{
using Source = LayerSpec::Source;
using Shape = LayerSpec::Shape;

LayerSpec layer (Source source, Shape shape, double level, double hz, double q, double attackMs, double decay)
{
    LayerSpec l;
    l.source = source; l.shape = shape; l.level = (float) level; l.hz = (float) hz; l.q = (float) q;
    l.attackMs = (float) attackMs; l.decay = (float) decay;
    return l;
}
LayerSpec band (double level, double hz, double q, double attackMs, double decay) { return layer (Source::noise, Shape::bandpass, level, hz, q, attackMs, decay); }
LayerSpec high (double level, double hz, double attackMs, double decay)           { return layer (Source::noise, Shape::highpass, level, hz, 0.7, attackMs, decay); }
LayerSpec low  (double level, double hz, double attackMs, double decay)           { return layer (Source::noise, Shape::lowpass, level, hz, 0.7, attackMs, decay); }

struct Tone { double hz, t60, level, pan = 0.0; };
std::vector<Partial> tones (const std::vector<Tone>& list)
{
    std::vector<Partial> out;
    for (const auto& t : list)
        out.push_back ({ (float) t.hz, (float) t.t60, (float) t.level, 0.0f, (float) (1.0 - t.pan), (float) (1.0 + t.pan) });
    std::stable_sort (out.begin(), out.end(), [] (const Partial& a, const Partial& b) { return a.t60 > b.t60; });
    return out;
}
void append (std::vector<Partial>& to, const std::vector<Partial>& more, float level)
{
    for (auto p : more) { p.pulse *= level; p.burst *= level; to.push_back (p); }
    std::stable_sort (to.begin(), to.end(), [] (const Partial& a, const Partial& b) { return a.t60 > b.t60; });
}

constexpr uint32_t bit (int sound) { return 1u << sound; }

// --- acoustic families ---------------------------------------------------------
struct KickSize
{
    double hz = 56, t60 = 0.42, damping = 1.3, strike = 0.14, tension = 0.35;
    double contactMs = 1.0;                       // felt 1.5 and up, plastic 0.6
    double click = 0.6, clickHz = 3400, clickDecay = 0.022;
    double knock = 0.32, knockHz = 850;           // shell and head slap
};
VoiceSpec kick (const KickSize& k)
{
    VoiceSpec v;
    v.partials = head ({ .hz = k.hz, .t60 = k.t60, .damping = k.damping, .strike = k.strike, .mic = 0.35, .contactMs = k.contactMs, .stretch = 0.95, .width = 0.05 });
    v.contactMs = (float) k.contactMs; v.contactCurve = 0.4f; v.tension = (float) k.tension; v.scatter = 0.06f;
    v.layers[0] = band (k.click, k.clickHz, 0.7, 0.25, k.clickDecay); v.layers[0].curve = 2.2f; v.layers[0].brightness = 0.35f;
    v.layers[1] = band (k.knock, k.knockHz, 0.9, 0.4, 0.05); v.layers[1].curve = 1.8f;
    v.layers[2] = low (0.10, 160, 1.0, 0.12);
    v.room = 0.18f;
    return v;
}

struct SnareSize
{
    double hz = 188, t60 = 0.24, damping = 1.0, strike = 0.28, tension = 0.10, body = 1.0, contactMs = 0.22;
    double wires = 1.25, wireHz = 4300, wireDecay = 0.12, wireTail = 0.55, wireTailDecay = 0.36, buzz = 0.45;
    double crack = 1.5, crackHz = 2100, crackDecay = 0.04;
};
VoiceSpec snare (const SnareSize& s)
{
    VoiceSpec v;
    v.partials = head ({ .hz = s.hz, .t60 = s.t60, .damping = s.damping, .strike = s.strike, .mic = 0.6, .contactMs = s.contactMs, .stretch = 0.97, .width = 0.12 });
    v.radiates = true; v.body = (float) s.body; v.contactMs = (float) s.contactMs; v.contactCurve = 0.4f; v.tension = (float) s.tension; v.scatter = 0.15f;
    // Light strokes stay on the wires, hard ones add the crack of the stick.
    v.layers[0] = band (s.wires, s.wireHz, 0.45, 0.6, s.wireDecay);
    v.layers[0].tail = (float) s.wireTail; v.layers[0].tailDecay = (float) s.wireTailDecay; v.layers[0].buzz = (float) s.buzz;
    v.layers[0].curve = 1.6f; v.layers[0].brightness = 0.4f; v.layers[0].floorHz = 700.0f; v.layers[0].width = 0.25f;
    v.layers[1] = band (s.crack, s.crackHz, 0.6, 0.25, s.crackDecay); v.layers[1].curve = 2.1f; v.layers[1].brightness = 0.3f;
    v.layers[2] = band (0.5, 900, 0.7, 0.3, 0.07); v.layers[2].curve = 1.6f;
    v.room = 0.35f;
    return v;
}

struct TomSize { double hz = 110, t60 = 0.95, damping = 1.0, strike = 0.43, tension = 0.12, contactMs = 0.55, stick = 0.55, pan = 0.0, room = 0.35; };
VoiceSpec tom (const TomSize& t)
{
    VoiceSpec v;
    v.partials = head ({ .hz = t.hz, .t60 = t.t60, .damping = t.damping, .strike = t.strike, .mic = 0.5, .contactMs = t.contactMs, .stretch = 0.97, .split = 0.008, .width = 0.18 });
    v.radiates = true; v.contactMs = (float) t.contactMs; v.contactCurve = 0.45f; v.tension = (float) t.tension; v.scatter = 0.12f;
    v.layers[0] = band (t.stick, 2600, 0.6, 0.2, 0.03); v.layers[0].curve = 2.0f; v.layers[0].brightness = 0.4f;
    v.layers[1] = band (0.35, 420 + t.hz * 4.0, 0.6, 0.5, 0.13); v.layers[1].curve = 1.7f;
    v.pan = (float) t.pan; v.room = (float) t.room;
    return v;
}

struct HatSize { double low = 420, high = 16500, bright = 0.0, noise = 0.35, width = 0.35, decay = 1.0; uint32_t seed = 11; double pan = 0.22; };
enum class HatFoot { closed, open, pedal };
VoiceSpec hat (const HatSize& h, HatFoot foot)
{
    // The same pair of cymbals three times; only what holds them differs.
    VoiceSpec v;
    const bool open = foot == HatFoot::open, pedal = foot == HatFoot::pedal;
    const double d = h.decay * (open ? 1.0 : (pedal ? 0.075 : 0.085));
    v.radiates = true; v.contactMs = pedal ? 0.25f : 0.05f; v.contactCurve = 0.5f;
    v.burstAttackMs = open ? 1.2f : (pedal ? 1.5f : 0.3f); v.burstDecay = open ? 0.035f : 0.010f;
    v.burstHz = pedal ? 9000.0f : 18000.0f; v.burstBrightness = 0.7f; v.scatter = 0.25f; v.curve = 1.4f;
    v.partials = plate ({ .count = open ? 144 : 96, .low = h.low, .high = h.high,
        .level = { { 400, -20 }, { 900, -17 }, { 2500, -11 }, { 5000, -4 + h.bright }, { 8500, 0 + h.bright }, { 12000, -1 + h.bright }, { 16500, -7 + h.bright } },
        .t60 = { { 400, 1.0 * d }, { 1500, 1.15 * d }, { 5000, 1.0 * d }, { 10000, 0.8 * d }, { 16500, 0.5 * d } },
        .pulse = pedal ? 0.1 : 0.25, .burst = 1.0, .contactMs = v.contactMs, .burstDecay = v.burstDecay, .width = h.width, .seed = h.seed });
    v.layers[0] = high (h.noise, pedal ? 4200 : 7000, open ? 1.0 : 0.4, 0.75 * d);
    v.layers[0].width = (float) h.width; v.layers[0].brightness = 0.3f; v.layers[0].curve = 1.5f;
    if (! open) { v.layers[1] = band (pedal ? 0.30 : 0.10, pedal ? 700 : 1100, 0.9, 0.5, 0.03); v.layers[1].curve = 1.7f; }
    v.pan = (float) h.pan; v.room = 0.22f;
    if (! open) v.chokes = bit (kOpenHat);
    return v;
}

struct CrashSize { int count = 176; double low = 240, high = 16500, t60 = 2.6, bright = 0.0, wash = 0.45, burstDecay = 0.06, attackMs = 3.0, width = 0.6, pan = -0.35; uint32_t seed = 21; };
VoiceSpec crash (const CrashSize& c)
{
    VoiceSpec v;
    v.radiates = true; v.contactMs = 0.08f; v.curve = 1.5f; v.scatter = 0.25f;
    v.burstAttackMs = (float) c.attackMs; v.burstDecay = (float) c.burstDecay; v.burstHz = 15000.0f; v.burstBrightness = 1.1f;
    v.partials = plate ({ .count = c.count, .low = c.low, .high = c.high,
        .level = { { 240, -13 }, { 600, -7 }, { 1400, -3 }, { 3500, 0 }, { 7000, -1 + c.bright }, { 11000, -4 + c.bright }, { 16500, -11 + c.bright } },
        .t60 = { { 240, 1.35 * c.t60 }, { 900, 1.1 * c.t60 }, { 3000, 0.85 * c.t60 }, { 7000, 0.55 * c.t60 }, { 16500, 0.25 * c.t60 } },
        .pulse = 0.18, .burst = 1.0, .contactMs = v.contactMs, .burstDecay = c.burstDecay, .width = c.width, .seed = c.seed });
    v.layers[0] = high (c.wash, 5200, 2.0, 0.24 * c.t60); v.layers[0].tail = 0.35f; v.layers[0].tailDecay = (float) (0.55 * c.t60);
    v.layers[0].width = (float) c.width; v.layers[0].brightness = 0.5f;
    v.layers[1] = band (0.30, 1500, 0.5, 1.2, 0.18); v.layers[1].width = 0.4f; v.layers[1].curve = 1.8f;
    v.pan = (float) c.pan; v.room = 0.30f;
    return v;
}

struct RideSize { double low = 330, t60 = 3.2, ping = 1.0, wash = 0.55, bright = 0.0, stick = 0.16, pan = 0.38; uint32_t seed = 31; };
VoiceSpec ride (const RideSize& r)
{
    VoiceSpec v;
    v.radiates = true; v.contactMs = 0.045f; v.contactCurve = 0.6f; v.curve = 1.4f; v.scatter = 0.35f;
    v.burstAttackMs = 2.0f; v.burstDecay = 0.05f; v.burstHz = 11000.0f; v.burstBrightness = 1.6f;   // leaning into it opens the wash
    v.partials = plate ({ .count = 120, .low = r.low, .high = 14500,
        .level = { { 330, -13 }, { 700, -8 }, { 1500, -5 }, { 3000, -1 }, { 6000, 0 + r.bright }, { 10000, -5 + r.bright }, { 14500, -12 + r.bright } },
        .t60 = { { 330, 1.3 * r.t60 }, { 1200, r.t60 }, { 4000, 0.65 * r.t60 }, { 9000, 0.35 * r.t60 }, { 14500, 0.2 * r.t60 } },
        .pulse = 0.35, .burst = r.wash, .contactMs = 0.045, .burstDecay = 0.05, .width = 0.45, .seed = r.seed });
    // The ping: the small part of the cymbal right under the tip of the stick.
    append (v.partials, plate ({ .count = 40, .low = 2300, .high = 9500,
        .level = { { 2300, -5 }, { 3600, 0 }, { 6000, -1 }, { 9500, -6 } }, .t60 = { { 2300, 0.42 }, { 5000, 0.26 }, { 9500, 0.13 } },
        .pulse = r.ping, .burst = 0.05, .contactMs = 0.045, .burstDecay = 0.05, .width = 0.2, .seed = r.seed + 5 }), 1.0f);
    v.layers[0] = high (r.stick, 6500, 0.2, 0.05); v.layers[0].tail = 0.12f; v.layers[0].tailDecay = 0.7f; v.layers[0].width = 0.4f; v.layers[0].curve = 1.6f;
    v.pan = (float) r.pan; v.room = 0.22f;
    return v;
}

VoiceSpec crossStick (double tune, double decay, double noise = 0.8)
{
    VoiceSpec v;
    v.partials = tones ({ { 412 * tune, 0.075 * decay, 0.42 }, { 655 * tune, 0.060 * decay, 0.25, 0.1 }, { 1130 * tune, 0.055 * decay, 0.55, -0.1 },
                          { 1745 * tune, 0.060 * decay, 1.0 }, { 2590 * tune, 0.042 * decay, 0.75, 0.15 }, { 3820 * tune, 0.030 * decay, 0.6, -0.15 },
                          { 5470 * tune, 0.020 * decay, 0.45 }, { 7300 * tune, 0.014 * decay, 0.3 } });
    v.radiates = true; v.contactMs = 0.07f; v.curve = 1.4f; v.scatter = 0.2f;
    v.layers[0] = band (noise, 2900 * tune, 0.6, 0.12, 0.03); v.layers[0].brightness = 0.3f;
    v.pan = -0.08f; v.room = 0.35f;
    return v;
}

struct HandsSize { int people = 5; double strokeMs = 8.5, hz = 1350, tail = 0.45, tailDecay = 0.16, width = 0.5, air = 0.35; };
VoiceSpec hands (const HandsSize& h)
{
    VoiceSpec v;
    v.layers[0] = band (0.9, h.hz, 1.1, 0.25, 0.028); v.layers[0].strokes = h.people; v.layers[0].strokeMs = (float) h.strokeMs;
    v.layers[0].tail = (float) h.tail; v.layers[0].tailDecay = (float) h.tailDecay; v.layers[0].width = (float) h.width; v.layers[0].floorHz = 350.0f;
    v.layers[1] = band (h.air, h.hz * 2.7, 0.7, 0.25, 0.022); v.layers[1].strokes = h.people; v.layers[1].strokeMs = (float) (h.strokeMs * 0.93);
    v.layers[1].tail = (float) (h.tail * 0.6); v.layers[1].tailDecay = (float) (h.tailDecay * 0.7); v.layers[1].width = (float) h.width; v.layers[1].brightness = 0.4f;
    v.pan = 0.06f; v.room = 0.4f;
    return v;
}

VoiceSpec cowbell (double tune, double decay)
{
    // A folded steel sheet, open at the mouth: two strong modes and a few stray ones.
    VoiceSpec v;
    v.partials = tones ({ { 587 * tune, 0.30 * decay, 1.0 }, { 872 * tune, 0.24 * decay, 0.85, 0.1 }, { 1418 * tune, 0.16 * decay, 0.55, -0.1 },
                          { 2107 * tune, 0.14 * decay, 0.95 }, { 2934 * tune, 0.10 * decay, 1.1, 0.2 }, { 3661 * tune, 0.08 * decay, 1.0, -0.2 },
                          { 4873 * tune, 0.06 * decay, 1.3 }, { 6420 * tune, 0.04 * decay, 1.4 } });
    v.radiates = true; v.contactMs = 0.05f; v.contactCurve = 0.6f; v.curve = 1.4f; v.scatter = 0.2f;
    v.layers[0] = band (0.22, 3600, 0.7, 0.12, 0.014); v.layers[0].brightness = 0.3f;
    v.pan = 0.15f; v.room = 0.25f;
    return v;
}

VoiceSpec shaker (double hz, double attackMs, double decay, double density)
{
    VoiceSpec v;
    v.layers[0] = layer (Source::grains, Shape::bandpass, 1.0, hz, 0.9, attackMs, decay); v.layers[0].floorHz = 2500.0f;
    v.layers[0].density = (float) density; v.layers[0].width = 0.35f; v.layers[0].curve = 1.3f; v.layers[0].brightness = 0.15f;
    v.layers[1] = band (0.12, hz * 0.45, 1.2, attackMs * 1.3, decay * 0.8); v.layers[1].width = 0.2f;
    v.pan = -0.25f; v.room = 0.2f;
    return v;
}

VoiceSpec tambourine (double tune, double decay, uint32_t seed)
{
    // Pairs of small discs that keep knocking against each other.
    VoiceSpec v;
    v.burstAttackMs = 2.5f; v.burstDecay = (float) (0.11 * decay); v.burstHz = 16000.0f; v.radiates = true; v.contactMs = 0.1f; v.scatter = 0.3f; v.curve = 1.3f;
    v.partials = plate ({ .count = 48, .low = 2600 * tune, .high = 15000, .level = { { 2600, -9 }, { 4500, -2 }, { 7500, 0 }, { 11000, -2 }, { 15000, -9 } },
        .t60 = { { 2600, 0.30 * decay }, { 7000, 0.20 * decay }, { 15000, 0.10 * decay } }, .pulse = 0.12, .burst = 1.0, .contactMs = 0.1, .burstDecay = 0.11 * decay, .width = 0.4, .seed = seed });
    v.layers[0] = layer (Source::grains, Shape::highpass, 0.5, 6500, 0.7, 2.0, 0.16 * decay); v.layers[0].density = 1500.0f; v.layers[0].width = 0.4f;
    v.pan = -0.25f; v.room = 0.25f;
    return v;
}

struct SkinSize { double hz = 215, t60 = 0.38, damping = 0.9, strike = 0.55, contactMs = 0.55, slap = 0.7, slapHz = 1900, tension = 0.05, pan = 0.3; };
VoiceSpec skin (const SkinSize& s)
{
    // Thick hide on a long shell: the air inside pulls the modes towards a scale.
    VoiceSpec v;
    v.partials = head ({ .hz = s.hz, .t60 = s.t60, .damping = s.damping, .strike = s.strike, .mic = 0.55, .contactMs = s.contactMs, .stretch = 0.9, .split = 0.004, .width = 0.12 });
    v.radiates = true; v.contactMs = (float) s.contactMs; v.contactCurve = 0.5f; v.tension = (float) s.tension; v.scatter = 0.15f;
    v.layers[0] = band (s.slap, s.slapHz, 0.8, 0.25, 0.022); v.layers[0].curve = 2.2f; v.layers[0].brightness = 0.4f;
    v.pan = (float) s.pan; v.room = 0.28f;
    return v;
}

// --- circuits ------------------------------------------------------------------
struct PulseKick { double hz = 49, t60 = 1.3, sweep = 1.0, sweepMs = 6, click = 0.12, clickHz = 2500, drive = 0.0; };
VoiceSpec circuitKick (const PulseKick& k)
{
    // A resonator that is kicked by a pulse while its tuning drops back.
    VoiceSpec v;
    v.partials = tones ({ { k.hz, k.t60, 1.0 } });
    v.contactMs = 0.5f; v.contactCurve = 0.15f; v.sweep = (float) k.sweep; v.sweepMs = (float) k.sweepMs; v.scatter = 0.0f; v.curve = 1.4f;
    v.layers[0] = low (k.click, k.clickHz, 0.08, 0.008); v.layers[0].curve = 1.8f;
    v.drive = (float) k.drive; v.room = 0.08f;
    return v;
}

struct PulseSnare { double hz = 178, second = 331, t60 = 0.13, noise = 0.8, noiseHz = 1400, noiseDecay = 0.2, sweep = 0.0, drive = 0.0, top = 9000; };
VoiceSpec circuitSnare (const PulseSnare& s)
{
    VoiceSpec v;
    v.partials = tones ({ { s.hz, s.t60, 1.0 }, { s.second, s.t60 * 0.7, 0.6 } });
    v.contactMs = 0.2f; v.contactCurve = 0.15f; v.scatter = 0.0f; v.sweep = (float) s.sweep; v.sweepMs = 9.0f; v.curve = 1.4f;
    v.layers[0] = high (s.noise, s.noiseHz, 0.2, s.noiseDecay); v.layers[0].curve = 1.5f;
    v.layers[1] = band (0.35 * s.noise, s.top * 0.4, 0.5, 0.1, 0.03); v.layers[1].curve = 1.9f;
    v.drive = (float) s.drive; v.room = 0.15f;
    return v;
}

VoiceSpec circuitTom (double hz, double t60, double noise, double sweep, double pan)
{
    VoiceSpec v;
    v.partials = tones ({ { hz, t60, 1.0 }, { hz * 1.52, t60 * 0.45, 0.22 } });
    v.contactMs = 0.4f; v.contactCurve = 0.15f; v.scatter = 0.0f; v.sweep = (float) sweep; v.sweepMs = 24.0f; v.curve = 1.4f;
    v.layers[0] = low (noise, hz * 7.0, 0.3, t60 * 0.5); v.layers[0].curve = 1.6f;
    v.pan = (float) pan; v.room = 0.12f;
    return v;
}

constexpr std::array<float, 6> kMetalOne { 214.3f, 296.8f, 361.9f, 511.7f, 548.2f, 826.4f };
constexpr std::array<float, 6> kMetalTwo { 263.1f, 337.4f, 459.6f, 587.3f, 731.9f, 974.5f };

VoiceSpec circuitHat (const std::array<float, 6>& metal, double hz, double decay, double noise, bool open)
{
    VoiceSpec v;
    v.metalHz = metal;
    v.layers[0] = layer (Source::metal, Shape::bandpass, 1.6, hz, 1.1, 0.15, decay); v.layers[0].floorHz = (float) (hz * 0.72); v.layers[0].curve = 1.4f;
    if (noise > 0.0) { v.layers[1] = high (noise, hz * 0.85, 0.15, decay * 0.9); v.layers[1].width = 0.3f; }
    v.pan = 0.18f; v.room = 0.12f;
    if (! open) v.chokes = bit (kOpenHat);
    return v;
}

VoiceSpec circuitCymbal (const std::array<float, 6>& metal, double lowHz, double highHz, double decay, double noise, double pan)
{
    // A slow band and a fast one, so that the sound darkens as it fades.
    VoiceSpec v;
    v.metalHz = metal;
    v.layers[0] = layer (Source::metal, Shape::bandpass, 0.7, lowHz, 1.2, 0.3, decay); v.layers[0].floorHz = (float) (lowHz * 0.6);
    v.layers[1] = layer (Source::metal, Shape::highpass, 1.0, highHz, 0.8, 0.15, decay * 0.35); v.layers[1].tail = 0.2f; v.layers[1].tailDecay = (float) decay;
    if (noise > 0.0) { v.layers[2] = high (noise, highHz * 0.8, 0.5, decay * 0.55); v.layers[2].width = 0.6f; }
    v.pan = (float) pan; v.room = 0.15f;
    return v;
}

VoiceSpec circuitBell (double a, double b)
{
    VoiceSpec v;
    v.metalHz = { (float) a, (float) b, 0.0f, 0.0f, 0.0f, 0.0f };
    v.layers[0] = layer (Source::metal, Shape::bandpass, 2.4, 1.05 * b, 1.4, 0.15, 0.06); v.layers[0].tail = 0.45f; v.layers[0].tailDecay = 0.42f; v.layers[0].floorHz = 380.0f;
    v.pan = 0.12f; v.room = 0.12f;
    return v;
}

VoiceSpec circuitRim (double a, double b, double drive)
{
    VoiceSpec v;
    v.partials = tones ({ { a, 0.045, 0.6 }, { b, 0.030, 1.0 } });
    v.contactMs = 0.06f; v.scatter = 0.0f; v.curve = 1.3f; v.drive = (float) drive;
    v.layers[0] = high (0.12, 2500, 0.1, 0.012);
    v.pan = -0.06f; v.room = 0.12f;
    return v;
}

VoiceSpec circuitClap (double hz, double tailDecay, double strokeMs)
{
    VoiceSpec v;
    v.layers[0] = band (1.3, hz, 1.3, 0.15, 0.030); v.layers[0].strokes = 4; v.layers[0].strokeMs = (float) strokeMs;
    v.layers[0].tail = 0.5f; v.layers[0].tailDecay = (float) tailDecay; v.layers[0].floorHz = 500.0f; v.layers[0].width = 0.2f;
    v.room = 0.3f;
    return v;
}

VoiceSpec circuitSkin (double hz, double t60, double sweep, double pan)
{
    VoiceSpec v;
    v.partials = tones ({ { hz, t60, 1.0 }, { hz * 2.02, t60 * 0.4, 0.12 } });
    v.contactMs = 0.25f; v.contactCurve = 0.2f; v.scatter = 0.0f; v.sweep = (float) sweep; v.sweepMs = 5.0f; v.curve = 1.4f;
    v.layers[0] = band (0.08, hz * 6.0, 0.8, 0.1, 0.01);
    v.pan = (float) pan; v.room = 0.12f;
    return v;
}

void degrade (VoiceSpec& v, double rate, int bits, double cutoff) { v.crushHz = (float) rate; v.crushBits = bits; v.cutoffHz = (float) cutoff; }

// --- the kits --------------------------------------------------------------------
constexpr KitText kTexts[kNumKits]
{
    { "timber",  "Timber Room",    "Maple studio kit, close microphones, short natural room." },
    { "pocket",  "Tight Pocket",   "Small dry kit with taped heads and a high, snappy snare." },
    { "stone",   "Stone Hall",     "Large open drums and heavy cymbals in a big hard room." },
    { "wire",    "Soft Wire",      "Brushes and felt on a small open jazz kit." },
    { "anvil",   "Black Anvil",    "Fast metal kit: clicking kick, cutting snare, short bright cymbals." },
    { "palm",    "Palm and Hide",  "Hand drums, a wooden box, small metals and shakers." },
    { "copper",  "Copper Circuit", "Analog-style machine with a long deep kick and soft pulse-wave metal." },
    { "square",  "Square Volt",    "Analog-style machine with a hard swept kick and hissing cymbals." },
    { "dust",    "Dust Tape",      "Old records: a dead little kit at a low sample rate." },
    { "iron",    "Iron Yard",      "Overdriven circuits and struck scrap metal." },
};

// Brings every sound to the loudness its place in the kit asks for, so that kits
// can be swapped without touching the mixer. Measured by Tests/DrumTest.cpp --trims.
constexpr float kTrims[kNumKits][kNumDrumSounds]
{
    { -9.7f, -14.2f, -13.1f, -2.2f, -24.2f, -29.8f, -21.8f, -15.4f, -15.4f, -15.6f, -26.5f, -32.5f, -25.3f, -14.1f, -15.6f, -16.5f },
    { -7.3f, -9.7f, -11.8f, -2.3f, -22.3f, -27.9f, -20.3f, -12.5f, -12.2f, -12.2f, -25.7f, -32.2f, -22.3f, -28.2f, -12.9f, -13.4f },
    { -10.9f, -15.3f, -14.4f, -3.0f, -25.6f, -30.2f, -23.3f, -16.9f, -16.8f, -16.7f, -27.5f, -33.7f, -27.5f, -30.7f, -17.0f, -17.8f },
    { -11.8f, -11.4f, -13.5f, -8.1f, -21.3f, -28.5f, -21.9f, -15.9f, -15.9f, -16.2f, -25.9f, -31.8f, -24.2f, -14.3f, -15.7f, -16.8f },
    { -7.1f, -13.4f, -12.6f, -4.0f, -23.4f, -29.3f, -20.9f, -13.7f, -13.6f, -13.7f, -26.3f, -34.1f, -25.0f, -29.4f, -14.7f, -15.3f },
    { -6.0f, -9.9f, -10.5f, -0.4f, -10.5f, -24.2f, -10.7f, -10.2f, -10.6f, -13.9f, -25.3f, -32.2f, -23.7f, -14.3f, -15.9f, -16.8f },
    { -12.4f, -12.1f, -12.6f, -2.5f, -0.0f, -4.2f, -4.7f, -13.3f, -14.6f, -15.3f, -4.2f, -7.7f, -15.6f, -10.3f, -13.2f, -15.6f },
    { -13.2f, -13.0f, -13.8f, -3.5f, -5.1f, -9.0f, -8.2f, -10.8f, -13.0f, -14.5f, -13.4f, -12.0f, -15.7f, -11.5f, -9.9f, -13.1f },
    { -12.0f, -12.3f, -12.0f, 0.4f, -20.0f, -25.5f, -18.6f, -12.5f, -12.6f, -12.3f, -23.9f, -30.6f, -22.8f, -10.2f, -14.0f, -14.7f },
    { -15.7f, -18.1f, -20.5f, -13.3f, -14.4f, -18.4f, -18.2f, -16.9f, -18.8f, -19.5f, -27.1f, -31.4f, -26.7f, -14.0f, -4.7f, -11.7f },
};

Kit timber()
{
    Kit k; auto& v = k.voices;
    v[kKick] = kick ({});
    v[kSnare] = snare ({});
    v[kRim] = crossStick (1.0, 1.0);
    v[kClap] = hands ({});
    v[kClosedHat] = hat ({}, HatFoot::closed); v[kOpenHat] = hat ({}, HatFoot::open); v[kPedalHat] = hat ({}, HatFoot::pedal);
    v[kTomHigh] = tom ({ .hz = 158, .t60 = 0.75, .pan = -0.3 });
    v[kTomMid]  = tom ({ .hz = 114, .t60 = 0.95, .pan = 0.05 });
    v[kTomLow]  = tom ({ .hz = 79, .t60 = 1.2, .contactMs = 0.7, .pan = 0.4 });
    v[kCrash] = crash ({});
    v[kRide] = ride ({});
    v[kCowbell] = cowbell (1.0, 1.0);
    v[kShaker] = shaker (7200, 9.0, 0.10, 5200);
    v[kHandHigh] = skin ({ .hz = 222, .t60 = 0.34, .pan = 0.3 });
    v[kHandLow]  = skin ({ .hz = 163, .t60 = 0.46, .pan = 0.18 });
    return k;
}

Kit pocket()
{
    Kit k; auto& v = k.voices;
    k.roomScale = 0.6;
    v[kKick] = kick ({ .hz = 64, .t60 = 0.24, .damping = 1.9, .tension = 0.25, .contactMs = 0.8, .click = 0.5, .clickHz = 2700, .clickDecay = 0.016, .knock = 0.45, .knockHz = 620 });
    v[kSnare] = snare ({ .hz = 246, .t60 = 0.13, .damping = 1.6, .tension = 0.06, .body = 0.8, .contactMs = 0.24, .wires = 1.15, .wireHz = 4800, .wireDecay = 0.09, .wireTail = 0.25, .wireTailDecay = 0.17, .buzz = 0.35, .crack = 1.0, .crackHz = 2800, .crackDecay = 0.032 });
    v[kRim] = crossStick (1.12, 0.8);
    v[kClap] = hands ({ .people = 3, .strokeMs = 7.0, .hz = 1650, .tail = 0.5, .tailDecay = 0.13, .width = 0.35 });
    const HatSize pair { .low = 560, .bright = 1.5, .noise = 0.3, .width = 0.25, .decay = 0.62, .seed = 12 };
    v[kClosedHat] = hat (pair, HatFoot::closed); v[kOpenHat] = hat (pair, HatFoot::open); v[kPedalHat] = hat (pair, HatFoot::pedal);
    v[kTomHigh] = tom ({ .hz = 186, .t60 = 0.36, .damping = 1.5, .strike = 0.46, .tension = 0.08, .pan = -0.25, .room = 0.2 });
    v[kTomMid]  = tom ({ .hz = 136, .t60 = 0.42, .damping = 1.5, .strike = 0.46, .tension = 0.08, .pan = 0.05, .room = 0.2 });
    v[kTomLow]  = tom ({ .hz = 94, .t60 = 0.5, .damping = 1.5, .strike = 0.46, .tension = 0.08, .contactMs = 0.7, .pan = 0.35, .room = 0.2 });
    v[kCrash] = crash ({ .count = 160, .low = 340, .t60 = 1.5, .bright = 1.5, .wash = 0.4, .burstDecay = 0.045, .attackMs = 2.0, .seed = 22 });
    v[kRide] = ride ({ .low = 420, .t60 = 1.9, .ping = 1.15, .wash = 0.35, .bright = 1.0, .stick = 0.2, .seed = 32 });
    v[kCowbell] = cowbell (1.17, 0.55);
    v[kShaker] = tambourine (1.0, 0.75, 41);
    v[kHandHigh] = skin ({ .hz = 392, .t60 = 0.16, .contactMs = 0.32, .slap = 0.8, .slapHz = 2600, .pan = 0.3 });
    v[kHandLow]  = skin ({ .hz = 291, .t60 = 0.2, .contactMs = 0.36, .slap = 0.75, .slapHz = 2200, .pan = 0.2 });
    return k;
}

Kit stone()
{
    Kit k; auto& v = k.voices;
    k.roomScale = 1.7;
    v[kKick] = kick ({ .hz = 49, .t60 = 0.62, .damping = 1.0, .strike = 0.18, .tension = 0.5, .contactMs = 0.9, .click = 0.7, .clickHz = 3000, .clickDecay = 0.028, .knock = 0.4, .knockHz = 700 });
    v[kSnare] = snare ({ .hz = 162, .t60 = 0.38, .damping = 0.75, .tension = 0.16, .body = 1.15, .contactMs = 0.25, .wires = 1.15, .wireHz = 3600, .wireDecay = 0.16, .wireTail = 0.5, .wireTailDecay = 0.42, .buzz = 0.5, .crack = 1.6, .crackHz = 1700, .crackDecay = 0.05 });
    v[kRim] = crossStick (0.88, 1.3);
    v[kClap] = hands ({ .people = 6, .strokeMs = 9.5, .hz = 1150, .tail = 0.55, .tailDecay = 0.26, .width = 0.7 });
    const HatSize pair { .low = 330, .bright = -1.0, .noise = 0.4, .decay = 1.35, .seed = 13 };
    v[kClosedHat] = hat (pair, HatFoot::closed); v[kOpenHat] = hat (pair, HatFoot::open); v[kPedalHat] = hat (pair, HatFoot::pedal);
    v[kTomHigh] = tom ({ .hz = 128, .t60 = 1.25, .damping = 0.8, .tension = 0.2, .contactMs = 0.6, .stick = 0.7, .pan = -0.35, .room = 0.55 });
    v[kTomMid]  = tom ({ .hz = 93, .t60 = 1.45, .damping = 0.8, .tension = 0.2, .contactMs = 0.65, .stick = 0.7, .pan = 0.05, .room = 0.55 });
    v[kTomLow]  = tom ({ .hz = 66, .t60 = 1.7, .damping = 0.8, .tension = 0.2, .contactMs = 0.75, .stick = 0.7, .pan = 0.45, .room = 0.55 });
    v[kCrash] = crash ({ .count = 192, .low = 190, .t60 = 3.6, .bright = -0.5, .wash = 0.5, .burstDecay = 0.085, .attackMs = 4.0, .width = 0.7, .seed = 23 });
    v[kRide] = ride ({ .low = 260, .t60 = 4.2, .ping = 0.95, .wash = 0.8, .stick = 0.2, .seed = 33 });
    v[kCowbell] = cowbell (0.78, 1.5);
    v[kShaker] = tambourine (0.9, 1.25, 42);
    v[kHandHigh] = skin ({ .hz = 196, .t60 = 0.5, .slap = 0.75, .pan = 0.35 });
    v[kHandLow]  = skin ({ .hz = 141, .t60 = 0.66, .contactMs = 0.65, .slap = 0.7, .pan = 0.2 });
    for (int i : { kKick, kSnare, kCrash, kClap }) v[(size_t) i].room *= 1.5f;
    return k;
}

Kit wire()
{
    Kit k; auto& v = k.voices;
    k.roomScale = 0.9;
    v[kKick] = kick ({ .hz = 71, .t60 = 0.68, .damping = 0.9, .strike = 0.3, .tension = 0.15, .contactMs = 2.2, .click = 0.12, .clickHz = 1500, .clickDecay = 0.02, .knock = 0.15, .knockHz = 420 });
    // A fan of thin wires lands over several milliseconds instead of all at once.
    v[kSnare] = snare ({ .hz = 208, .t60 = 0.26, .tension = 0.03, .body = 0.45, .contactMs = 0.9, .wires = 1.0, .wireHz = 5000, .wireDecay = 0.15, .wireTail = 0.35, .wireTailDecay = 0.34, .buzz = 0.2, .crack = 0.45, .crackHz = 3300, .crackDecay = 0.05 });
    v[kSnare].layers[0].brightness = 0.6f; v[kSnare].layers[0].attackMs = 2.4f; v[kSnare].layers[1].attackMs = 1.2f; v[kSnare].layers[1].source = Source::grains; v[kSnare].layers[1].density = 7000.0f;
    v[kRim] = crossStick (0.96, 1.1, 0.55);
    // Not hands: the brush swept across the head.
    v[kClap].layers[0] = band (0.8, 3400, 0.5, 45.0, 0.42); v[kClap].layers[0].floorHz = 900.0f; v[kClap].layers[0].width = 0.4f; v[kClap].layers[0].curve = 1.1f;
    v[kClap].layers[1] = layer (Source::grains, Shape::highpass, 0.35, 5200, 0.7, 60.0, 0.36); v[kClap].layers[1].density = 5000.0f; v[kClap].layers[1].width = 0.5f; v[kClap].layers[1].curve = 1.1f;
    v[kClap].room = 0.3f;
    const HatSize pair { .low = 450, .bright = -2.0, .noise = 0.45, .decay = 0.95, .seed = 14 };
    v[kClosedHat] = hat (pair, HatFoot::closed); v[kOpenHat] = hat (pair, HatFoot::open); v[kPedalHat] = hat (pair, HatFoot::pedal);
    for (int i : { kClosedHat, kOpenHat }) { v[(size_t) i].burstAttackMs = 2.2f; v[(size_t) i].layers[0].attackMs = 1.6f; }
    v[kTomHigh] = tom ({ .hz = 184, .t60 = 0.8, .strike = 0.5, .tension = 0.05, .contactMs = 0.7, .stick = 0.45, .pan = -0.3 });
    v[kTomMid]  = tom ({ .hz = 138, .t60 = 0.95, .strike = 0.5, .tension = 0.05, .contactMs = 0.8, .stick = 0.45, .pan = 0.05 });
    v[kTomLow]  = tom ({ .hz = 98, .t60 = 1.15, .strike = 0.5, .tension = 0.05, .contactMs = 1.0, .stick = 0.45, .pan = 0.4 });
    v[kCrash] = crash ({ .count = 176, .low = 260, .t60 = 2.8, .bright = -2.0, .wash = 0.4, .burstDecay = 0.09, .attackMs = 7.0, .seed = 24 });
    v[kRide] = ride ({ .low = 290, .t60 = 3.6, .ping = 0.8, .wash = 0.6, .bright = -2.0, .stick = 0.14, .seed = 34 });
    v[kCowbell] = cowbell (1.08, 0.8);
    v[kShaker] = shaker (6400, 14.0, 0.12, 3600);
    v[kHandHigh] = skin ({ .hz = 236, .t60 = 0.32, .contactMs = 0.8, .slap = 0.35, .pan = 0.3 });
    v[kHandLow]  = skin ({ .hz = 172, .t60 = 0.44, .contactMs = 0.9, .slap = 0.3, .pan = 0.18 });
    return k;
}

Kit anvil()
{
    Kit k; auto& v = k.voices;
    k.roomScale = 0.8;
    v[kKick] = kick ({ .hz = 58, .t60 = 0.26, .damping = 1.6, .strike = 0.08, .tension = 0.45, .contactMs = 0.5, .click = 1.6, .clickHz = 4600, .clickDecay = 0.014, .knock = 0.35, .knockHz = 1500 });
    v[kSnare] = snare ({ .hz = 204, .t60 = 0.22, .damping = 1.1, .tension = 0.12, .contactMs = 0.16, .wires = 1.3, .wireHz = 5200, .wireDecay = 0.11, .wireTail = 0.35, .wireTailDecay = 0.24, .buzz = 0.4, .crack = 2.2, .crackHz = 2500, .crackDecay = 0.045 });
    v[kRim] = crossStick (1.05, 0.9, 1.0);
    v[kClap] = hands ({ .people = 5, .strokeMs = 7.5, .hz = 1500, .tail = 0.45, .tailDecay = 0.18, .air = 0.5 });
    const HatSize pair { .low = 380, .bright = 2.0, .noise = 0.4, .decay = 0.85, .seed = 15 };
    v[kClosedHat] = hat (pair, HatFoot::closed); v[kOpenHat] = hat (pair, HatFoot::open); v[kPedalHat] = hat (pair, HatFoot::pedal);
    v[kTomHigh] = tom ({ .hz = 146, .t60 = 0.55, .damping = 1.1, .tension = 0.18, .contactMs = 0.38, .stick = 0.9, .pan = -0.4 });
    v[kTomMid]  = tom ({ .hz = 104, .t60 = 0.65, .damping = 1.1, .tension = 0.18, .contactMs = 0.42, .stick = 0.9, .pan = 0.0 });
    v[kTomLow]  = tom ({ .hz = 72, .t60 = 0.8, .damping = 1.1, .tension = 0.18, .contactMs = 0.5, .stick = 0.9, .pan = 0.45 });
    v[kCrash] = crash ({ .count = 176, .low = 300, .t60 = 1.8, .bright = 2.0, .wash = 0.5, .burstDecay = 0.05, .attackMs = 1.8, .seed = 25 });
    v[kRide] = ride ({ .low = 380, .t60 = 2.4, .ping = 1.4, .wash = 0.4, .bright = 1.5, .stick = 0.25, .seed = 35 });
    v[kCowbell] = cowbell (0.92, 0.9);
    v[kShaker] = tambourine (1.1, 0.9, 43);
    v[kHandHigh] = skin ({ .hz = 240, .t60 = 0.28, .contactMs = 0.4, .slap = 0.9, .pan = 0.35 });
    v[kHandLow]  = skin ({ .hz = 168, .t60 = 0.36, .contactMs = 0.45, .slap = 0.85, .pan = 0.2 });
    return k;
}

Kit palm()
{
    Kit k; auto& v = k.voices;
    k.roomScale = 0.8;
    // A wooden box: the front board bends like a plate over a boxful of air.
    v[kKick].partials = tones ({ { 74, 0.26, 1.0 }, { 118, 0.16, 0.45 }, { 203, 0.10, 0.28, 0.1 }, { 341, 0.07, 0.20, -0.1 }, { 522, 0.05, 0.14 }, { 790, 0.035, 0.1 } });
    v[kKick].contactMs = 1.5f; v[kKick].tension = 0.12f; v[kKick].room = 0.2f;
    v[kKick].layers[0] = band (0.4, 1300, 0.7, 0.4, 0.02); v[kKick].layers[0].curve = 2.0f;
    v[kSnare].partials = tones ({ { 236, 0.09, 0.8 }, { 389, 0.075, 0.7, 0.1 }, { 611, 0.06, 0.5, -0.1 }, { 978, 0.045, 0.4 }, { 1530, 0.035, 0.35, 0.1 }, { 2310, 0.025, 0.25 } });
    v[kSnare].radiates = true; v[kSnare].contactMs = 0.2f; v[kSnare].room = 0.3f;
    v[kSnare].layers[0] = band (1.0, 4600, 0.5, 0.5, 0.07); v[kSnare].layers[0].curve = 1.8f; v[kSnare].layers[0].brightness = 0.4f; v[kSnare].layers[0].tail = 0.3f; v[kSnare].layers[0].tailDecay = 0.15f; v[kSnare].layers[0].floorHz = 900.0f; v[kSnare].layers[0].buzz = 0.3f;
    v[kSnare].layers[1] = band (1.4, 2400, 0.7, 0.2, 0.025); v[kSnare].layers[1].curve = 2.0f;
    // Two hardwood sticks.
    v[kRim].partials = tones ({ { 2480, 0.075, 1.0 }, { 2655, 0.06, 0.35, 0.1 }, { 5120, 0.03, 0.3 }, { 7600, 0.02, 0.18 } });
    v[kRim].radiates = true; v[kRim].contactMs = 0.06f; v[kRim].curve = 1.4f; v[kRim].room = 0.35f; v[kRim].pan = -0.2f; v[kRim].layers[0] = band (0.12, 4200, 0.8, 0.1, 0.008);
    v[kClap] = hands ({ .people = 2, .strokeMs = 5.0, .hz = 1900, .tail = 0.25, .tailDecay = 0.09, .width = 0.3 });
    // The hat's part goes to a small shaker, a ring of discs and a scraped gourd.
    v[kClosedHat] = shaker (8200, 5.0, 0.055, 6500); v[kClosedHat].pan = 0.2f; v[kClosedHat].chokes = bit (kOpenHat);
    v[kOpenHat] = tambourine (1.15, 1.0, 44); v[kOpenHat].pan = 0.2f;
    v[kPedalHat] = shaker (4200, 6.0, 0.05, 2400); v[kPedalHat].pan = 0.2f; v[kPedalHat].layers[0].floorHz = 1500.0f; v[kPedalHat].chokes = bit (kOpenHat);
    v[kTomHigh] = skin ({ .hz = 402, .t60 = 0.17, .contactMs = 0.28, .slap = 0.85, .slapHz = 2900, .pan = -0.3 });
    v[kTomMid]  = skin ({ .hz = 298, .t60 = 0.21, .contactMs = 0.32, .slap = 0.8, .slapHz = 2500, .pan = -0.15 });
    v[kTomLow]  = skin ({ .hz = 118, .t60 = 0.55, .contactMs = 0.8, .slap = 0.6, .slapHz = 1400, .tension = 0.1, .pan = 0.35 });
    v[kCrash] = crash ({ .count = 128, .low = 480, .t60 = 1.2, .bright = 1.0, .wash = 0.35, .burstDecay = 0.04, .attackMs = 1.5, .seed = 26 });
    v[kRide] = ride ({ .low = 700, .t60 = 1.6, .ping = 1.2, .wash = 0.25, .stick = 0.12, .seed = 36 });
    v[kCowbell] = cowbell (1.0, 0.7);
    v[kShaker] = shaker (6800, 12.0, 0.11, 4300);
    v[kHandHigh] = skin ({ .hz = 226, .t60 = 0.36, .slap = 0.9, .slapHz = 2100, .pan = 0.35 });
    v[kHandLow]  = skin ({ .hz = 164, .t60 = 0.48, .contactMs = 0.6, .slap = 0.7, .slapHz = 1700, .pan = 0.2 });
    return k;
}

Kit copper()
{
    Kit k; auto& v = k.voices;
    k.roomScale = 0.8;
    v[kKick] = circuitKick ({});
    v[kSnare] = circuitSnare ({});
    v[kRim] = circuitRim (482, 1690, 0.6);
    v[kClap] = circuitClap (1080, 0.22, 10.5);
    v[kClosedHat] = circuitHat (kMetalOne, 8600, 0.07, 0.0, false);
    v[kOpenHat] = circuitHat (kMetalOne, 8600, 0.55, 0.0, true);
    v[kPedalHat] = circuitHat (kMetalOne, 7600, 0.10, 0.0, false);
    v[kTomHigh] = circuitTom (168, 0.42, 0.10, 0.25, -0.3);
    v[kTomMid]  = circuitTom (124, 0.52, 0.10, 0.25, 0.0);
    v[kTomLow]  = circuitTom (84, 0.68, 0.10, 0.25, 0.3);
    v[kCrash] = circuitCymbal (kMetalOne, 3300, 7600, 1.9, 0.0, -0.25);
    v[kRide] = circuitCymbal (kMetalOne, 5200, 9000, 1.1, 0.0, 0.25);
    v[kCowbell] = circuitBell (561, 843);
    v[kShaker].layers[0] = band (1.0, 7000, 0.7, 6.0, 0.045); v[kShaker].layers[0].floorHz = 3500.0f; v[kShaker].pan = -0.2f; v[kShaker].room = 0.1f;
    v[kHandHigh] = circuitSkin (296, 0.19, 0.12, 0.3);
    v[kHandLow]  = circuitSkin (192, 0.27, 0.12, 0.2);
    return k;
}

Kit square()
{
    Kit k; auto& v = k.voices;
    k.roomScale = 0.8;
    v[kKick] = circuitKick ({ .hz = 53, .t60 = 0.42, .sweep = 3.4, .sweepMs = 13, .click = 0.45, .clickHz = 5200, .drive = 0.9 });
    v[kSnare] = circuitSnare ({ .hz = 186, .second = 338, .t60 = 0.12, .noise = 0.9, .noiseHz = 2100, .noiseDecay = 0.17, .sweep = 0.7, .drive = 0.4 });
    v[kRim] = circuitRim (610, 2240, 1.4);
    v[kClap] = circuitClap (1320, 0.17, 11.0);
    v[kClosedHat] = circuitHat (kMetalTwo, 8900, 0.06, 0.35, false);
    v[kOpenHat] = circuitHat (kMetalTwo, 8900, 0.42, 0.35, true);
    v[kPedalHat] = circuitHat (kMetalTwo, 7400, 0.09, 0.25, false);
    v[kTomHigh] = circuitTom (176, 0.36, 0.18, 0.8, -0.3);
    v[kTomMid]  = circuitTom (128, 0.44, 0.18, 0.8, 0.0);
    v[kTomLow]  = circuitTom (90, 0.56, 0.18, 0.8, 0.3);
    v[kCrash] = circuitCymbal (kMetalTwo, 4200, 5600, 1.6, 0.55, -0.25);
    v[kRide] = circuitCymbal (kMetalTwo, 5400, 7800, 1.2, 0.2, 0.25);
    v[kCowbell] = circuitBell (596, 874);
    v[kShaker].layers[0] = band (1.0, 9000, 0.7, 4.0, 0.05); v[kShaker].layers[0].floorHz = 4500.0f; v[kShaker].pan = -0.2f; v[kShaker].room = 0.1f;
    v[kHandHigh] = circuitSkin (372, 0.13, 0.3, 0.3);
    v[kHandLow]  = circuitSkin (248, 0.18, 0.3, 0.2);
    return k;
}

Kit dust()
{
    Kit k; auto& v = k.voices;
    k.roomScale = 0.7;
    v[kKick] = kick ({ .hz = 61, .t60 = 0.27, .damping = 2.2, .tension = 0.2, .contactMs = 1.7, .click = 0.3, .clickHz = 1800, .knock = 0.45, .knockHz = 420 });
    v[kKick].drive = 0.8f;
    v[kSnare] = snare ({ .hz = 198, .t60 = 0.17, .damping = 1.7, .tension = 0.05, .contactMs = 0.32, .wires = 1.15, .wireHz = 3000, .wireDecay = 0.09, .wireTail = 0.3, .wireTailDecay = 0.18, .buzz = 0.35, .crack = 1.4, .crackHz = 1500, .crackDecay = 0.045 });
    v[kSnare].drive = 0.6f;
    v[kRim] = crossStick (0.92, 0.8);
    v[kClap] = hands ({ .people = 4, .strokeMs = 9.0, .hz = 1100, .tail = 0.4, .tailDecay = 0.13, .width = 0.2 });
    const HatSize pair { .low = 500, .high = 11000, .bright = -2.0, .noise = 0.4, .width = 0.15, .decay = 0.6, .seed = 16 };
    v[kClosedHat] = hat (pair, HatFoot::closed); v[kOpenHat] = hat (pair, HatFoot::open); v[kPedalHat] = hat (pair, HatFoot::pedal);
    v[kTomHigh] = tom ({ .hz = 171, .t60 = 0.34, .damping = 1.5, .strike = 0.45, .contactMs = 0.7, .stick = 0.4, .pan = -0.15, .room = 0.2 });
    v[kTomMid]  = tom ({ .hz = 124, .t60 = 0.4, .damping = 1.5, .strike = 0.45, .contactMs = 0.8, .stick = 0.4, .pan = 0.0, .room = 0.2 });
    v[kTomLow]  = tom ({ .hz = 87, .t60 = 0.48, .damping = 1.5, .strike = 0.45, .contactMs = 0.9, .stick = 0.4, .pan = 0.15, .room = 0.2 });
    v[kCrash] = crash ({ .count = 144, .low = 300, .high = 11000, .t60 = 1.4, .bright = -2.0, .wash = 0.4, .burstDecay = 0.05, .width = 0.3, .pan = -0.15, .seed = 27 });
    v[kRide] = ride ({ .low = 380, .t60 = 1.8, .ping = 1.0, .wash = 0.45, .bright = -2.0, .stick = 0.12, .pan = 0.15, .seed = 37 });
    v[kCowbell] = cowbell (0.95, 0.6);
    v[kShaker] = shaker (5200, 10.0, 0.09, 3000);
    v[kHandHigh] = skin ({ .hz = 231, .t60 = 0.22, .contactMs = 0.7, .slap = 0.6, .slapHz = 1500, .pan = 0.12 });
    v[kHandLow]  = skin ({ .hz = 169, .t60 = 0.28, .contactMs = 0.8, .slap = 0.5, .slapHz = 1300, .pan = 0.08 });
    for (auto& voice : v) degrade (voice, 15600, 10, 6800);
    return k;
}

Kit iron()
{
    Kit k; auto& v = k.voices;
    k.roomScale = 1.3;
    v[kKick] = circuitKick ({ .hz = 46, .t60 = 0.55, .sweep = 5.0, .sweepMs = 9, .click = 0.7, .clickHz = 6500, .drive = 3.5 });
    v[kKick].layers[1] = band (0.35, 240, 0.8, 0.3, 0.10); v[kKick].room = 0.15f;
    v[kSnare] = circuitSnare ({ .hz = 158, .second = 407, .t60 = 0.14, .noise = 1.2, .noiseHz = 900, .noiseDecay = 0.23, .sweep = 1.2, .drive = 2.2, .top = 7000 });
    append (v[kSnare].partials, plate ({ .count = 30, .low = 480, .high = 7000, .level = { { 480, 0 }, { 7000, -4 } }, .t60 = { { 480, 0.3 }, { 7000, 0.12 } }, .pulse = 0.5, .burst = 0.0, .contactMs = 0.2, .seed = 51 }), 1.0f);
    v[kSnare].room = 0.4f;
    v[kRim].partials = plate ({ .count = 24, .low = 900, .high = 9000, .level = { { 900, 0 }, { 9000, -6 } }, .t60 = { { 900, 0.11 }, { 9000, 0.04 } }, .pulse = 1.0, .burst = 0.0, .contactMs = 0.05, .seed = 52 });
    v[kRim].radiates = true; v[kRim].contactMs = 0.05f; v[kRim].drive = 1.5f; v[kRim].room = 0.35f; v[kRim].layers[0] = high (0.25, 3000, 0.1, 0.012);
    v[kClap] = circuitClap (1650, 0.28, 13.0); v[kClap].drive = 1.8f; v[kClap].room = 0.5f;
    v[kClosedHat] = circuitHat (kMetalTwo, 7800, 0.05, 0.7, false); v[kOpenHat] = circuitHat (kMetalTwo, 7800, 0.36, 0.7, true); v[kPedalHat] = circuitHat (kMetalOne, 5200, 0.08, 0.5, false);
    for (int i : { kClosedHat, kOpenHat, kPedalHat }) { v[(size_t) i].drive = 1.2f; v[(size_t) i].crushHz = 21000.0f; }
    v[kTomHigh] = circuitTom (152, 0.36, 0.35, 1.6, -0.35); v[kTomMid] = circuitTom (104, 0.44, 0.35, 1.6, 0.0); v[kTomLow] = circuitTom (70, 0.58, 0.35, 1.6, 0.35);
    for (int i : { kTomHigh, kTomMid, kTomLow }) { v[(size_t) i].drive = 2.2f; v[(size_t) i].room = 0.35f; }
    // A steel sheet and a length of pipe.
    v[kCrash] = crash ({ .count = 176, .low = 140, .t60 = 2.4, .bright = -1.0, .wash = 0.7, .burstDecay = 0.07, .attackMs = 1.0, .width = 0.8, .seed = 28 }); v[kCrash].drive = 1.6f;
    v[kRide].partials = plate ({ .count = 28, .low = 620, .high = 9500, .level = { { 620, 0 }, { 3000, -3 }, { 9500, -10 } }, .t60 = { { 620, 1.4 }, { 3000, 0.7 }, { 9500, 0.25 } }, .pulse = 1.0, .burst = 0.0, .contactMs = 0.06, .width = 0.4, .seed = 53 });
    v[kRide].radiates = true; v[kRide].contactMs = 0.06f; v[kRide].pan = 0.3f; v[kRide].room = 0.35f; v[kRide].layers[0] = high (0.2, 6000, 0.1, 0.03);
    v[kCowbell].partials = tones ({ { 402, 0.5, 0.9 }, { 1107, 0.38, 0.7, 0.2 }, { 2171, 0.26, 0.5, -0.2 }, { 3589, 0.18, 0.35, 0.2 }, { 5362, 0.12, 0.25, -0.2 } });   // free bar: 1 : 2.76 : 5.4 : 8.9 : 13.3
    v[kCowbell].radiates = true; v[kCowbell].contactMs = 0.05f; v[kCowbell].drive = 0.8f; v[kCowbell].room = 0.35f;
    v[kShaker].layers[0] = layer (Source::grains, Shape::bandpass, 1.0, 6200, 1.4, 1.0, 0.09); v[kShaker].layers[0].density = 900.0f; v[kShaker].layers[0].width = 0.6f; v[kShaker].pan = -0.2f; v[kShaker].crushHz = 12000.0f;
    v[kHandHigh] = circuitSkin (438, 0.12, 2.4, 0.35); v[kHandLow] = circuitSkin (271, 0.17, 2.4, 0.2);
    for (int i : { kHandHigh, kHandLow }) v[(size_t) i].drive = 1.0f;
    return k;
}
} // namespace

const KitText& kitText (int index) noexcept { return kTexts[std::clamp (index, 0, kNumKits - 1)]; }

Kit buildKit (int index)
{
    constexpr std::array<Kit (*)(), kNumKits> makers { timber, pocket, stone, wire, anvil, palm, copper, square, dust, iron };
    const size_t i = (size_t) std::clamp (index, 0, kNumKits - 1);
    Kit k = makers[i]();
    for (size_t s = 0; s < k.voices.size(); ++s) k.voices[s].trimDb = kTrims[i][s];
    return k;
}

VoiceSpec buildClick (int sound)
{
    // Small wood blocks, higher for the more important beats.
    static constexpr double tune[kNumClickSounds] { 1.5, 1.12, 1.0 };
    const double t = tune[std::clamp (sound, 0, kNumClickSounds - 1)];
    VoiceSpec v;
    v.partials = tones ({ { 1420 * t, 0.055, 1.0 }, { 2310 * t, 0.035, 0.45 }, { 4050 * t, 0.018, 0.25 } });
    v.contactMs = 0.06f; v.scatter = 0.0f; v.curve = 1.0f; v.room = 0.0f;
    v.trimDb = -6.0f;
    return v;
}
} // namespace mr::drums
