#include "CabBlock.h"

#include <cstdio>

namespace mr::cab
{
namespace
{
constexpr double kFadeMs = 30.0;

std::vector<std::string> microphoneNames (bool withOff)
{
    std::vector<std::string> names;
    if (withOff) names.push_back ("Off");
    for (const auto& m : microphones()) names.push_back (m.name);
    return names;
}

const char* aboutDriver (Origin o)
{
    switch (o)
    {
        case Origin::published: return "";
        case Origin::scaled:    return "The driver's Q and compliance are not published; they are scaled from a user's measurement of a related one. ";
        case Origin::partly:    return "Some values of the driver are assumed or belong to a sister model. ";
        case Origin::estimated: return "The driver has no public data; ours are an estimate. ";
        case Origin::own:       return "The driver is a neutral type of our own. ";
    }
    return "";
}
} // namespace

// --- the block -----------------------------------------------------------------------
CabBlock::CabBlock (std::vector<Source> sources, const std::vector<ParamSpec>& params) : sources_ (std::move (sources))
{
    for (const auto& p : params)
    {
        ids_.push_back (p.id);
        ranges_.push_back ({ p.min, p.max, p.unit == Unit::choice || p.unit == Unit::onOff });
        values_.push_back (p.def);
    }
    lowCutAt_ = find ("lowcut"); highCutAt_ = find ("highcut"); mixAt_ = find ("mix"); levelAt_ = find ("level");
}

int CabBlock::find (const char* id) const noexcept
{
    for (size_t i = 0; i < ids_.size(); ++i) if (ids_[i] == id) return (int) i;
    return -1;
}

void CabBlock::prepare (double sampleRate, int)
{
    fs_ = sampleRate;
    // 64 samples and 2048 at 48 kHz, and the same times at other rates.
    int block = 64;
    while (block * 50000.0 < 64.0 * sampleRate) block *= 2;
    length_ = (int) std::ceil (2048.0 * sampleRate / 48000.0 / block) * block;

    grid_.prepare (sampleRate);
    for (auto& s : sources_) s.prepare (grid_);
    builder_.prepare (grid_, sources_, block, length_);
    player_.prepare (block, length_, (int) (0.001 * kFadeMs * sampleRate));
    wetL_.assign ((size_t) block, 0.0f); wetR_.assign ((size_t) block, 0.0f);

    output_.prepare (sampleRate);
    motor_.prepare (sampleRate);
    for (size_t i = 0; i < values_.size(); ++i) setParameter ((int) i, (float) values_[i]);
    changed_ = true; waiting_ = false; built_ = {};
    reset();
}

void CabBlock::reset() noexcept
{
    player_.clear();
    settle();
    motor_.snap();
    output_.snap();
}

// The response for the present settings plays from now on, without a fade.
void CabBlock::settle() noexcept
{
    if (! changed_ && ! waiting_ && ! builder_.busy() && ! player_.fading()) return;
    wanted_ = {};
    describe (wanted_);
    builder_.begin (wanted_, player_.reserve());
    builder_.finish();
    built_ = wanted_;
    motor_.set (built_.give);
    player_.jump();
    changed_ = waiting_ = false;
}

void CabBlock::setParameter (int index, float v) noexcept
{
    if (index < 0 || index >= (int) values_.size() || ! std::isfinite (v)) return;
    const Range& r = ranges_[(size_t) index];
    double x = std::clamp ((double) v, r.min, r.max);
    if (r.stepped) x = std::floor (x + 0.5);
    const bool moved = x != values_[(size_t) index];
    values_[(size_t) index] = x;
    if (index == lowCutAt_)       output_.setLowCut (x);
    else if (index == highCutAt_) output_.setHighCut (x);
    else if (index == mixAt_)     output_.setMix (x);
    else if (index == levelAt_)   output_.setLevel (x);
    else if (moved)               changed_ = true;
}

double CabBlock::tailSeconds() const noexcept
{
    return length_ / fs_ + Output::ringing (value (lowCutAt_));
}

// Between two partitions: a share of the calculation, and the start of a fade.
void CabBlock::boundary() noexcept
{
    player_.transform();
    if (! builder_.busy() && ! waiting_ && changed_)
    {
        changed_ = false;
        wanted_ = {};
        describe (wanted_);
        if (! (wanted_ == built_)) builder_.begin (wanted_, player_.reserve());
    }
    if (builder_.busy() && builder_.advance()) { built_ = wanted_; waiting_ = true; }
    if (waiting_ && ! player_.fading()) { player_.crossOver(); motor_.set (built_.give); waiting_ = false; }
    player_.tails();
}

void CabBlock::process (Block& b) noexcept
{
    for (int done = 0; done < b.numSamples;)
    {
        float* l = b.left + done; float* r = b.right + done;
        const int n = std::min (b.numSamples - done, player_.room());
        const bool complete = player_.process (l, r, wetL_.data(), wetR_.data(), n);
        motor_.process (l, r, wetL_.data(), wetR_.data(), n);
        output_.process (l, r, wetL_.data(), wetR_.data(), n);
        if (complete) boundary();
        done += n;
    }
}

// --- one cabinet ----------------------------------------------------------------------
std::vector<Source> CabinetBlock::sourcesOf (const Cabinet& c)
{
    std::vector<Source> s { Source (c, false) };
    if (c.otherDriver[0] != 0) s.emplace_back (c, true);
    return s;
}

CabinetBlock::CabinetBlock (const Cabinet& c, const std::vector<ParamSpec>& params) : CabinetBlock (sourcesOf (c), params) { cabinet_ = c; }

CabinetBlock::CabinetBlock (std::vector<Source> sources, const std::vector<ParamSpec>& params)
    : CabBlock (std::move (sources), params),
      mic_ (find ("mic")), position_ (find ("position")), distance_ (find ("distance")), angle_ (find ("angle")),
      mic2_ (find ("mic2")), blend_ (find ("blend")), position2_ (find ("position2")), distance2_ (find ("distance2")), angle2_ (find ("angle2")),
      align_ (find ("align")), invert2_ (find ("invert2")), reflections_ (find ("reflections")), damping_ (find ("damping")), spread_ (find ("spread")),
      speaker_ (find ("speaker")), front_ (find ("front")), horn_ (find ("horn")), room_ (find ("room")) {}

void CabinetBlock::arrange (Scene& s, const Cabinet& c, int source) const noexcept
{
    const auto option = [&] (int index) { return index < 0 ? c.optionDefault : choice (index); };
    const int speaker = c.otherDriver[0] != 0 ? option (speaker_) : 0;
    s.drivers = speaker == 2 ? 2 : 1;
    s.second = choice (mic2_) > 0;
    s.invert = s.second && choice (invert2_) != 0;
    s.blend = s.second ? value (blend_) / 100.0 : 0.0;
    s.spread = s.second ? value (spread_) / 100.0 : 0.0;
    s.room = room_ < 0 ? 0.0 : value (room_) / 100.0;

    Setup one;
    one.microphone = choice (mic_);
    one.position = value (position_) / 10.0;
    one.distance = value (distance_) / 100.0;
    one.angle = value (angle_) * dsp::kPi / 180.0;
    one.reflections = value (reflections_) / 100.0;
    one.damping = value (damping_);
    one.horn = c.hornFrom > 0.0 ? value (horn_) : -100.0;
    one.angled = c.angledFront && option (front_) == 0;
    one.close = c.body != nullptr;

    Setup two = one;
    two.microphone = std::max (choice (mic2_) - 1, 0);
    two.position = value (position2_) / 10.0;
    two.distance = value (distance2_) / 100.0;
    two.angle = value (angle2_) * dsp::kPi / 180.0;
    if (s.second && choice (align_) == 0)
    {
        const double apart = (two.distance - one.distance) / kSound;
        one.late = std::max (0.0, -apart); two.late = std::max (0.0, apart);
    }
    if (c.body != nullptr)
    {
        // Of both loudspeakers, and of both microphones by their share.
        s.trim = dsp::dbToGain (c.body->trim);
        const Cone* first = sourceAt (source + (speaker == 2 ? 0 : speaker)).character; const Cone* last = speaker == 2 ? sourceAt (source + 1).character : first;
        const Capsule* a = capsule (one.microphone); const Capsule* b = s.second ? capsule (two.microphone) : a;
        const double share = s.second ? s.blend : 0.0;
        if (first != nullptr && last != nullptr) { s.give.squeeze = 0.5 * (first->squeeze + last->squeeze); s.give.attack = 0.5 * (first->attack + last->attack); }
        s.give.soften = (1.0 - share) * (a != nullptr ? a->soften : 0.0) + share * (b != nullptr ? b->soften : 0.0);
        s.give.ms = (1.0 - share) * (a != nullptr ? a->ms : 1.0) + share * (b != nullptr ? b->ms : 1.0);
    }
    for (int d = 0; d < s.drivers; ++d)
    {
        one.source = two.source = source + (speaker == 2 ? d : speaker);
        s.part[(size_t) d] = one;
        if (s.second) s.part[(size_t) (2 + d)] = two;
    }
}

std::vector<ParamSpec> CabinetBlock::controls (const Cabinet& c)
{
    const float mics = (float) cab::microphones().size();
    std::vector<ParamSpec> p {
        { "mic",      "Microphone",  Unit::choice,  0.0f, mics - 1.0f, (float) microphone (c.microphone), 1.0f, microphoneNames (false) },
        { "position", "Position",    Unit::none,    0.0f, 10.0f, 2.3f },
        { "distance", "Distance cm", Unit::none,    1.0f, 60.0f, (float) c.distance, 0.4f },
        { "angle",    "Angle",       Unit::degrees, 0.0f, 60.0f, 0.0f },
        { "mic2",     "Second Mic",  Unit::choice,  0.0f, mics, 0.0f, 1.0f, microphoneNames (true) },
        { "blend",    "Blend",       Unit::percent, 0.0f, 100.0f, 50.0f },
    };
    if (c.option[0] != nullptr)
    {
        std::vector<std::string> names { c.option[0], c.option[1] };
        if (c.otherDriver[0] != 0) names.push_back ("Both");
        const float last = (float) names.size() - 1.0f;
        p.push_back ({ c.angledFront ? "front" : "speaker", c.angledFront ? "Front" : "Speaker", Unit::choice, 0.0f, last, (float) c.optionDefault, 1.0f, names });
    }
    if (c.hornFrom > 0.0) p.push_back ({ "horn", "Horn", Unit::decibel, -30.0f, 6.0f, 0.0f });
    const std::vector<ParamSpec> rest {
        { "position2",   "Position 2",        Unit::none,    0.0f, 10.0f, 5.0f },
        { "distance2",   "Distance 2 cm",     Unit::none,    1.0f, 60.0f, 15.0f, 0.4f },
        { "angle2",      "Angle 2",           Unit::degrees, 0.0f, 60.0f, 0.0f },
        { "align",       "Align",             Unit::onOff,   0.0f, 1.0f, 1.0f },
        { "invert2",     "Invert 2",          Unit::onOff,   0.0f, 1.0f, 0.0f },
        { "reflections", "Early Reflections", Unit::percent, 0.0f, 100.0f, 10.0f },
        { "damping",     "Amp Damping",       Unit::ratio,   1.0f, 50.0f, 10.0f, 0.4f },
        { "lowcut",      "Low Cut",           Unit::hertz,   20.0f, 500.0f, 20.0f, 0.4f },
        { "highcut",     "High Cut",          Unit::hertz,   1000.0f, 20000.0f, 20000.0f, 0.5f },
        { "spread",      "Spread",            Unit::percent, 0.0f, 100.0f, 0.0f },
        { "mix",         "Mix",               Unit::percent, 0.0f, 100.0f, 100.0f },
        { "level",       "Level",             Unit::decibel, -12.0f, 12.0f, (float) c.level },
        { "room",        "Room",              Unit::percent, 0.0f, 100.0f, c.lined ? 10.0f : 22.0f },
    };
    p.insert (p.end(), rest.begin(), rest.end());
    return p;
}

void add (Registry& r, const Cabinet& row)
{
    Cabinet c = row;
    c.body = body (c.id);
    EffectInfo i;
    i.id = c.id; i.name = c.name; i.reference = c.reference;
    i.category = c.lined ? "Bass Cabinet" : "Guitar Cabinet";
    i.method = Method::behavioural;
    i.note = "Calculated from driver, box and microphone data, not captured from a cabinet. ";
    if (c.note[0] != 0) i.note += std::string (c.note) + " ";
    i.note += aboutDriver (driver (c.driver).origin); // stops here if a table names a driver that does not exist
    if (c.otherDriver[0] != 0) driver (c.otherDriver);
    if (c.box == Box::open) i.note += "How far the back is open is our estimate. ";
    i.note += "Loud notes give way a little, as the loudspeaker does; its distortion is left out.";
    i.params = CabinetBlock::controls (c);
    if (! r.add ({ i, [c, params = i.params] { return std::make_unique<CabinetBlock> (c, params); } }))
        std::fprintf (stderr, "cab: %s is registered twice\n", c.id);
}

std::optional<Cabinet> cabinetIn (const Registry& r, const char* id)
{
    if (const auto* def = r.find (id))
        if (const auto fx = def->create(); const auto* block = dynamic_cast<const CabinetBlock*> (fx.get())) return block->cabinet();
    std::fprintf (stderr, "cab: %s is not registered yet\n", id);
    return std::nullopt;
}
} // namespace mr::cab
