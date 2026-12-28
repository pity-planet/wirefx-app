// Microphones without a cabinet, on a small source in free air. Curves, patterns and
// sizes are those of Microphones.cpp; what a block adds are the switches of the original.
// Where every number comes from stands in the components of the block in
// research/specs/cab.json.
#include "CabBlock.h"

#include <cstdio>

namespace mr::cab
{
namespace
{
constexpr double kPi = dsp::kPi;
constexpr double kPairTrim = -0.33; // dB, as Capsule::trim

// The controls all of them have.
ParamSpec distance (const char* id, const char* name, float start) { return { id, name, Unit::none, 1.0f, 100.0f, start, 0.4f }; }
const ParamSpec kAngle  { "angle",  "Angle",   Unit::degrees, 0.0f, 90.0f, 0.0f };
const ParamSpec kLowCut { "lowcut", "Low Cut", Unit::hertz,   20.0f, 500.0f, 20.0f, 0.4f };
const ParamSpec kMix    { "mix",    "Mix",     Unit::percent, 0.0f, 100.0f, 100.0f };
ParamSpec level (float start = 0.0f) { return { "level", "Level", Unit::decibel, -12.0f, 12.0f, start }; }

// A figure of eight hears nothing at exactly 90 degrees, and nothing cannot be brought to
// a loudness. Up to there its colour does not change, so the last tenth of a degree is
// left out.
double radians (double degrees) noexcept { return std::min (degrees, 89.9) * kPi / 180.0; }

// --- switches of the originals, in dB against the plain curve ------------------------------
// Straight lines over the logarithm of the frequency. Above the last point 0 dB; below the
// first one the line goes on if it starts with a slope, else 0 dB.
class Line
{
public:
    Line (std::initializer_list<Point> points)
    {
        for (const auto& p : points) { x_.push_back (std::log2 (p.hz)); y_.push_back (p.db); }
    }
    double at (double hz) const noexcept
    {
        const double x = std::log2 (hz);
        if (x >= x_.back() || (x <= x_.front() && y_.front() == 0.0)) return 0.0;
        size_t i = 1;
        while (x_[i] < x) ++i;
        return y_[i - 1] + (y_[i] - y_[i - 1]) * (x - x_[i - 1]) / (x_[i] - x_[i - 1]);
    }
private:
    std::vector<double> x_, y_;
};

double cut6 (double hz, double corner) noexcept  { const double x = corner / hz; return -10.0 * std::log10 (1.0 + x * x); }
double cut12 (double hz, double corner) noexcept { const double x = corner / hz, x2 = x * x; return -10.0 * std::log10 (1.0 + x2 * x2); }

const Line kM7Cut  { { 50, -11.5f }, { 63, -10 }, { 80, -8 }, { 100, -6.6f }, { 125, -5.2f }, { 160, -3.8f }, { 200, -2.7f }, { 250, -1.9f }, { 315, -1.1f }, { 400, -0.4f }, { 500, 0 } };
const Line kM7Lift { { 800, 0 }, { 1000, 0.4f }, { 1250, 1.7f }, { 1600, 1.9f }, { 2000, 2.6f }, { 2500, 3 }, { 3150, 3.1f }, { 4000, 2.7f }, { 5000, 2.4f }, { 6300, 2.4f }, { 8000, 2.5f }, { 10000, 2.7f }, { 12500, 0 } };
const Line kM906Dark   { { 2500, 0 }, { 3150, -1.6f }, { 4000, -3.1f }, { 5000, -1.9f }, { 6300, 0 } };
const Line kM906Bright { { 1600, 0 }, { 2500, 1.6f }, { 3150, 2.2f }, { 4000, 2.3f }, { 5000, 2 }, { 6300, 2.4f }, { 8000, 1.8f }, { 10000, 0 } };
const Line kC87Cut { { 50, -17.6f }, { 63, -16 }, { 80, -13.7f }, { 100, -11.6f }, { 125, -9.6f }, { 160, -8 }, { 200, -6.7f }, { 250, -5.4f }, { 315, -4.2f }, { 400, -3.2f }, { 500, -2.2f }, { 630, -1.4f }, { 800, -0.6f }, { 1000, 0 } };

// `at`: position of the switch, or first + (positions of the first) * second where there are two.
double switchM7 (double hz, int at) noexcept    { return ((at & 1) != 0 ? kM7Cut.at (hz) : 0.0) + ((at & 2) != 0 ? kM7Lift.at (hz) : 0.0); }
// A shelf of first order that has reached half its depth at 500 Hz, 1.5 dB deeper with every step.
double switchM421 (double hz, int at) noexcept
{
    const double x = hz / 500.0, x2 = x * x, g = std::pow (10.0, -1.5 * at / 20.0);
    return 10.0 * std::log10 ((x2 + g) / (x2 + 1.0 / g));
}
double switchM906 (double hz, int at) noexcept  { return at == 0 ? kM906Dark.at (hz) : (at == 2 ? kM906Bright.at (hz) : 0.0); }
double switchM20 (double hz, int at) noexcept   { return at == 1 && hz < 400.0 ? 2.25 * std::log2 (hz / 400.0) : 0.0; }
double switchC414s (double hz, int at) noexcept { return at == 0 ? 0.0 : (at == 3 ? cut6 (hz, 160.0) : cut12 (hz, 40.0 * at)); }
double switch75 (double hz, int at) noexcept    { return at == 0 ? 0.0 : cut12 (hz, 75.0 * at); }
double switchC47f (double hz, int at) noexcept  { return at == 0 ? 0.0 : cut6 (hz, 200.0); }
double switchC67 (double hz, int at) noexcept   { return at == 0 ? 0.0 : cut6 (hz, 100.0); }
double switchC87 (double hz, int at) noexcept   { return at == 0 ? 0.0 : kC87Cut.at (hz); }

// --- one microphone -------------------------------------------------------------------------
struct Switch { const char* id; const char* name; std::vector<std::string> positions; int start = 0; };
struct Pattern { const char* name; double pressure; };
constexpr Pattern omni { "Omni", 1.0 }, subcardioid { "Subcardioid", 0.7 }, cardioid { "Cardioid", 0.5 }, hypercardioid { "Hypercardioid", 0.25 }, eight { "Figure 8", 0.0 };

struct Solo
{
    const char* id; const char* reference;
    const char* key;                            // of the microphone
    const char* unsure;                         // which of its numbers are our estimate
    const char* note = "";
    std::vector<Switch> switches {};
    double (*colour) (double hz, int at) noexcept = nullptr;
    std::vector<Pattern> patterns {}; int pattern = 0;
    float level = 0.0f;                         // default of the Level control, dB; see Docs/cab-engine.md
};

class SoloMicrophone : public CabBlock
{
public:
    SoloMicrophone (const Solo& s, const std::vector<ParamSpec>& params) : CabBlock ({ Source::point (0.6) }, params), colour_ (s.colour)
    {
        microphone_ = microphone (s.key);
        distance_ = find ("distance"); angle_ = find ("angle"); pattern_ = find ("pattern");
        for (const auto& p : s.patterns) pressures_.push_back (p.pressure);
        for (const auto& w : s.switches) switches_.push_back ({ find (w.id), (int) w.positions.size() });
    }

    static std::vector<ParamSpec> controls (const Solo& s)
    {
        std::vector<ParamSpec> p { distance ("distance", "Distance cm", 10.0f), kAngle };
        if (! s.patterns.empty())
        {
            std::vector<std::string> names;
            for (const auto& x : s.patterns) names.push_back (x.name);
            p.push_back ({ "pattern", "Pattern", Unit::choice, 0.0f, (float) names.size() - 1.0f, (float) s.pattern, 1.0f, names });
        }
        for (const auto& w : s.switches) p.push_back ({ w.id, w.name, Unit::choice, 0.0f, (float) w.positions.size() - 1.0f, (float) w.start, 1.0f, w.positions });
        p.insert (p.end(), { kLowCut, kMix, level (s.level) });
        return p;
    }

protected:
    void describe (Scene& s) const noexcept override
    {
        Setup& one = s.part[0];
        one.microphone = microphone_;
        one.distance = value (distance_) / 100.0;
        one.angle = radians (value (angle_));
        if (! pressures_.empty()) one.pressure = pressures_[(size_t) choice (pattern_)];
        one.colour = colour_;
        one.close = true;
        if (const Capsule* c = capsule (microphone_)) { s.trim = dsp::dbToGain (c->trim); s.give.soften = c->soften; s.give.ms = c->ms; }
        for (size_t i = switches_.size(); i-- > 0;) one.setting = one.setting * switches_[i].positions + choice (switches_[i].index);
    }

private:
    struct Place { int index, positions; };
    double (*colour_) (double, int) noexcept;
    int microphone_, distance_, angle_, pattern_;
    std::vector<double> pressures_;
    std::vector<Place> switches_;
};

// --- the ideal one ----------------------------------------------------------------------------
class IdealMicrophone : public CabBlock
{
public:
    explicit IdealMicrophone (const std::vector<ParamSpec>& params) : CabBlock ({ Source::point (0.6) }, params), microphone_ (microphone ("flat")), distance_ (find ("distance")), room_ (find ("room")) {}

protected:
    void describe (Scene& s) const noexcept override
    {
        Setup& one = s.part[0];
        one.microphone = microphone_;
        one.distance = value (distance_) / 100.0;
        one.reflections = value (room_) / 100.0;
    }

private:
    int microphone_, distance_, room_;
};

// --- two on one source --------------------------------------------------------------------------
class MicrophonePair : public CabBlock
{
public:
    explicit MicrophonePair (const std::vector<ParamSpec>& params)
        : CabBlock ({ Source::point (0.6) }, params), barrel_ (microphone ("m57")), ribbon_ (microphone ("r121")),
          blend_ (find ("blend")), distance_ (find ("distance")), distance2_ (find ("distance2")), angle_ (find ("angle")), align_ (find ("align")), invert2_ (find ("invert2")) {}

protected:
    void describe (Scene& s) const noexcept override
    {
        Setup& one = s.part[0]; Setup& two = s.part[2];
        one.microphone = barrel_;                       two.microphone = ribbon_;
        one.distance = value (distance_) / 100.0;       two.distance = value (distance2_) / 100.0;
        one.angle = two.angle = radians (value (angle_));
        if (choice (align_) == 0)
        {
            const double apart = (two.distance - one.distance) / kSound;
            one.late = std::max (0.0, -apart); two.late = std::max (0.0, apart);
        }
        one.close = two.close = true;
        s.trim = dsp::dbToGain (kPairTrim);
        s.give.soften = 0.085; s.give.ms = 0.65; // between the two
        s.second = true;
        s.invert = choice (invert2_) != 0;
        s.blend = value (blend_) / 100.0;
    }

private:
    int barrel_, ribbon_, blend_, distance_, distance2_, angle_, align_, invert2_;
};

// --- table ----------------------------------------------------------------------------------------
constexpr const char* kUsual = "the distance of the published curve, the depth of the capsule and the size of the diaphragm";
constexpr const char* kSized = "the distance of the published curve and the depth of the capsule";
constexpr const char* kSmall = "the size of the diaphragm";

std::vector<Solo> table()
{
    return {
        { "cab.mic-m57", "Shure SM57", "m57", kSmall },
        { "cab.mic-m7", "Shure SM7 / SM7B", "m7", kUsual, "",
          { { "rolloff", "Bass Cut", { "Flat", "Cut" } }, { "presence", "Presence", { "Flat", "Lift" } } }, switchM7 },
        { "cab.mic-m421", "Sennheiser MD 421", "m421", kUsual, "The maker gives only the last step of Bass Cut, 6 dB below 500 Hz; the steps between are ours.",
          { { "rolloff", "Bass Cut", { "M", "2", "3", "4", "S" } } }, switchM421 },
        { "cab.mic-m409", "Sennheiser MD 409", "m409", kSmall, "Sources disagree about the pattern; the cardioid of the maker's sheet is used. At 5 cm it has 2 dB more at 50 Hz and 1 dB less around 200 Hz than the maker's curve." },
        { "cab.mic-m906", "Sennheiser e 906", "m906", kUsual, "",
          { { "voice", "Presence", { "Dark", "Normal", "Bright" }, 1 } }, switchM906 },
        { "cab.mic-m30", "Heil Sound PR 30", "m30", kSized },
        { "cab.mic-m40", "Heil Sound PR 40", "m40", kSized },
        { "cab.mic-m20", "Electro-Voice RE20", "m20", kUsual, "The maker calls the proximity effect very small without a figure; a fifth of the usual one is our estimate.",
          { { "tilt", "Bass Tilt", { "Flat", "Down" } } }, switchM20 },
        { "cab.mic-r121", "Royer R-121", "r121", kSized },
        { "cab.mic-r160", "Beyerdynamic M 160", "r160", nullptr, "The depth of the ribbon is set after the maker's curves at 2 and 10 cm." },
        { "cab.mic-r4038", "Coles 4038", "r4038", kSized },
        { "cab.mic-r84", "AEA R84", "r84", kSized, "The maker calls the proximity effect smaller than that of similar ribbons without a figure; 85 % of the usual one is our estimate." },
        { "cab.mic-c414s", "AKG C 414 XLS", "c414s", kSized, "",
          { { "basscut", "Bass Cut", { "Off", "40 Hz", "80 Hz", "160 Hz" } } }, switchC414s, { omni, subcardioid, cardioid, hypercardioid, eight }, 2 },
        { "cab.mic-c414t", "AKG C 414 B-TL II", "c414t", kSized, "",
          { { "basscut", "Bass Cut", { "Off", "75 Hz", "150 Hz" } } }, switch75, { omni, cardioid, hypercardioid, eight }, 1 },
        { "cab.mic-c451", "AKG C 451 B", "c451", kUsual, "",
          { { "basscut", "Bass Cut", { "Off", "75 Hz", "150 Hz" } } }, switch75 },
        { "cab.mic-c84", "Neumann KM 84", "c84", kSized },
        { "cab.mic-c47f", "Neumann U 47 fet", "c47f", kUsual, "The slope of Bass Cut, 6 dB per octave, is ours.",
          { { "basscut", "Bass Cut", { "Off", "200 Hz" } } }, switchC47f },
        { "cab.mic-c47", "Neumann U 47", "c47", kUsual, "", {}, nullptr, { omni, cardioid }, 1 },
        { "cab.mic-c67", "Neumann U 67", "c67", kUsual, "",
          { { "basscut", "Bass Cut", { "Off", "On" } } }, switchC67, { omni, cardioid, eight }, 1 },
        { "cab.mic-c87", "Neumann U 87", "c87", kSized, "The curve is that of the version in production today.",
          { { "basscut", "Bass Cut", { "Off", "On" } } }, switchC87, { omni, cardioid, eight }, 1 },
        { "cab.mic-m88", "Beyerdynamic M 88 TG", "m88", kSmall, "The depth of the capsule is set after the maker's curves at 2 and 10 cm. At 10 cm it has 2 dB more at 50 Hz than the maker's curve." },
        { "cab.mic-m52", "Shure Beta 52A", "m52", nullptr, "The depth of the capsule is set after the maker's curves at 3, 25 and 51 mm.", {}, nullptr, {}, 0, 1.0f },
        { "cab.mic-m112", "AKG D 112", "m112", kUsual },
        { "cab.mic-m12", "AKG D 12", "m12", kUsual },
        { "cab.mic-m6", "Audix D6", "m6", kUsual },
    };
}

void put (Registry& r, EffectInfo i, std::function<std::unique_ptr<Effect>()> create)
{
    i.category = "Microphone";
    i.method = Method::behavioural;
    if (const std::string id = i.id; ! r.add ({ std::move (i), std::move (create) })) std::fprintf (stderr, "cab: %s is registered twice\n", id.c_str());
}
} // namespace

void addSoloMicrophones (Registry& r)
{
    for (const auto& s : table())
    {
        EffectInfo i;
        i.id = s.id; i.name = microphones()[(size_t) microphone (s.key)].name; i.reference = s.reference;
        i.note = std::string (s.key) == "c84" ? "Calculated, not captured. No graph of this microphone could be opened, so its curve follows what is said about it: even, without a lift in the treble. "
                                              : "Calculated from the published response, pattern and size of the microphone, not captured. ";
        if (s.unsure != nullptr) i.note += std::string ("Our estimate: ") + s.unsure + ". ";
        if (s.note[0] != 0) i.note += std::string (s.note) + " ";
        if (! s.patterns.empty()) i.note += "The published curve belongs to the cardioid; the other patterns share it and differ in proximity effect and in what they hear from the side. ";
        if (microphones()[(size_t) microphone (s.key)].pressure == 0.0) i.note += "A figure of eight has the same colour from every side, so Angle does little here. ";
        i.note += "The source is 10 cm wide; within the last centimetres the lows therefore rise less than with the point-like sources of the makers' curves. "
                  "Every setting has the same loudness, so turning the microphone away does not make it quieter. "
                  "How it answers close up, and how it rounds off fast peaks, is our own description. For a dry or acoustic source, or behind a cabinet that is set to the Reference Microphone.";
        i.params = SoloMicrophone::controls (s);
        put (r, i, [s, params = i.params] { return std::make_unique<SoloMicrophone> (s, params); });
    }
    {
        EffectInfo i;
        i.id = "cab.mic-flat"; i.name = "Reference Microphone"; i.reference = "FLAT setting of the BOSS GT-1000 and GX-100";
        i.note = "An ideal microphone: calculated, not captured, without colour, pattern or proximity effect. At its default settings the signal passes unchanged. "
                 "Room adds the first reflections of floor, ceiling and three walls of a small room of our own design; Distance is only heard with it.";
        i.params = { { "distance", "Distance cm", Unit::none, 5.0f, 300.0f, 30.0f, 0.4f }, { "room", "Room", Unit::percent, 0.0f, 100.0f, 0.0f }, kMix, level() };
        put (r, i, [params = i.params] { return std::make_unique<IdealMicrophone> (params); });
    }
    {
        EffectInfo i;
        i.id = "cab.mic-pair"; i.name = "Barrel and Ribbon Pair"; i.reference = "BLEND A, B and C of the BOSS GT-1000 and GX-100 (Shure SM57 with Royer R-121)";
        i.note = "Two calculated microphones on one source, not captured: Barrel Dynamic and Figure Ribbon. The maker of the original says which one is louder in each of its "
                 "three settings but gives no figures; 30, 50 and 70 % ribbon are ours. With Align off the farther microphone hears the sound later.";
        i.params = { { "blend", "Blend", Unit::percent, 0.0f, 100.0f, 50.0f }, distance ("distance", "Distance cm", 5.0f), distance ("distance2", "Ribbon Distance cm", 5.0f), kAngle,
                     { "align", "Align", Unit::onOff, 0.0f, 1.0f, 1.0f }, { "invert2", "Invert Ribbon", Unit::onOff, 0.0f, 1.0f, 0.0f }, kMix, level() };
        put (r, i, [params = i.params] { return std::make_unique<MicrophonePair> (params); });
    }
}
} // namespace mr::cab
