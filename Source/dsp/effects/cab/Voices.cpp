// Bass cabinets with stored settings. The originals are fixed captured responses of which
// only the labels are published; these are our own settings of our own cabinets.
#include "CabBlock.h"

#include <cstdio>

namespace mr::cab
{
namespace
{
// A peaking section. Written as a = 10^(dB / 40), which is what peakPower() wants.
struct Tone
{
    Tone (double centre, double width, double db) : hz (centre), q (width), a (std::pow (10.0, db / 40.0)) {}
    double hz, q, a;
};

struct Voice
{
    const char* name;
    const char* cabinet;                                    // id of its block
    const char* microphone; double position, distance;      // 0 to 10, cm
    double reflections;                                     // percent
    std::vector<Tone> tone {}; double highCut = 0.0;        // second order, Hz; 0 for none
    const char* microphone2 = nullptr; double position2 = 0.0, distance2 = 0.0, blend = 0.0; // blend in percent
};

struct Set { const char* id; const char* name; const char* reference; const char* note; std::vector<Voice> voices; };

// The cabinets are the neutral ones of this family, and one that is only heard here.
const Cabinet kBox212 {
    .id = "box.b212", .name = "2x12",
    .box = Box::closed, .driver = "gen12b", .rows = 2,
    .width = 480.0, .height = 760.0, .depth = 440.0, .litres = 113.3, .lined = true };

const std::vector<Set> kSets {
    { "cab.voice-four", "Four Microphone Bass", "Artist cabinet set of Darkglass Anagram, \"Dave\" (Beta 52A, D 12 E, MD 421, MD 441)",
      "One bass cabinet heard through four microphones. Of the original only the names of the microphones are published, not the cabinet, the positions or the processing.",
      {
          { "Curved",  "cab.plain-b810", "m52",  3.0,  8.0, 10.0 },
          { "Vintage", "cab.plain-b810", "m12e", 4.0, 10.0, 10.0 },
          { "Tom",     "cab.plain-b810", "m421", 2.3,  8.0, 10.0 },
          { "Precise", "cab.plain-b810", "m441", 2.3, 12.0, 10.0 },
      } },
    { "cab.voice-boxes", "Three Box Bass", "Artist cabinet set of Darkglass Anagram, \"Jon\" (2x12, 4x10, 8x10)",
      "Three sizes of bass cabinet heard through one microphone. Of the original only the sizes are published, not the makes, the microphones or the positions.",
      {
          { "2x12", "box.b212",       "m421", 2.3, 10.0, 10.0 },
          { "4x10", "cab.plain-b410", "m421", 2.3, 10.0, 10.0 },
          { "8x10", "cab.plain-b810", "m421", 2.3, 10.0, 10.0 },
      } },
    { "cab.voice-five", "Five Voice Bass", "Artist cabinet set of Darkglass Anagram, \"Forrester\" (Bitey, Clear, Monster, Punch, Thick)",
      "Five finished bass cabinet sounds after five words for their character, which is all that is published about the original.",
      {
          { "Biting", "cab.plain-b410", "m88",  0.0,  5.0, 10.0, { { 2500.0, 1.2, 3.0 } } },
          { "Clear",  "cab.plain-b410", "c87",  2.3, 30.0,  0.0 },
          { "Huge",   "cab.plain-b810", "m6",   4.0,  6.0, 10.0, { { 70.0, 0.9, 2.0 } } },
          { "Punchy", "cab.plain-b410", "m52",  2.3, 10.0, 10.0, { { 120.0, 1.0, 2.0 }, { 320.0, 1.0, -2.0 } } },
          { "Thick",  "cab.plain-b115", "r121", 6.0,  8.0, 10.0, { { 220.0, 0.9, 2.0 } } },
      } },
    { "cab.voice-six", "Six Voice Bass", "Artist cabinet set of Darkglass Anagram, \"Nolly\" (Blend, AllTheMids, ScoopyDoo, RolledOff, VintageStack, Mega-Meld-IR)",
      "Six finished bass cabinet sounds after six words for their character, which is all that is published about the original.",
      {
          { "Blended",     "cab.plain-b810", "m421",  2.3,  8.0, 10.0, {}, 0.0, "c47f", 3.0, 15.0, 50.0 },
          { "Mid Forward", "cab.plain-b410", "m57",   4.0, 10.0, 10.0, { { 700.0, 0.8, 4.0 } } },
          { "Scooped",     "cab.plain-b810", "m6",    2.3, 10.0, 10.0, { { 500.0, 0.8, -4.0 } } },
          { "Rolled Off",  "cab.plain-b115", "r4038", 8.0, 15.0, 10.0, {}, 2500.0 },
          { "Old Stack",   "cab.plain-b215", "m12",   5.0, 15.0, 10.0 },
          { "Wide Blend",  "cab.plain-b810", "c47f",  2.3, 12.0, 30.0, {}, 0.0, "r121", 4.0, 10.0, 45.0 },
      } },
};

constexpr int kMostVoices = 16;

// dB for every voice, as Body::trim: what keeps it as loud as it was.
constexpr double kTrims[4][6] {
    { -4.08, -1.42, -2.71, -0.79 },
    { -2.33, -1.20, -2.63 },
    { -0.40, 0.13, -1.89, -1.24, -1.17 },
    { -2.57, -1.31, -2.42, -0.80, -1.50, -2.41 } };

// Setup::colour. `which`: the number of the set times kMostVoices, plus the number of the voice.
double colour (double hz, int which) noexcept
{
    const Voice& v = kSets[(size_t) (which / kMostVoices)].voices[(size_t) (which % kMostVoices)];
    double power = 1.0;
    for (const auto& t : v.tone) power *= peakPower (hz, t.hz, t.q, t.a);
    if (v.highCut > 0.0) { const double x = hz / v.highCut, x2 = x * x; power /= 1.0 + x2 * x2; }
    return 10.0 * std::log10 (power);
}

class StoredVoices : public CabBlock
{
public:
    // `cabinets`: one for each voice, in the same order.
    StoredVoices (int set, const std::vector<Cabinet>& cabinets, const std::vector<ParamSpec>& params) : CabBlock (sourcesOf (cabinets), params)
    {
        const auto& voices = kSets[(size_t) set].voices;
        for (size_t i = 0; i < voices.size(); ++i)
        {
            const Voice& v = voices[i];
            Take t;
            t.one.source = (int) i;
            t.one.microphone = microphone (v.microphone);
            t.one.position = v.position / 10.0; t.one.distance = v.distance / 100.0;
            t.one.horn = 0.0;
            t.one.close = true;
            t.trim = dsp::dbToGain (kTrims[(size_t) set][i]);
            if (! v.tone.empty() || v.highCut > 0.0) { t.one.colour = colour; t.one.setting = set * kMostVoices + (int) i; }
            t.reflections = v.reflections;
            t.both = v.microphone2 != nullptr;
            if (t.both)
            {
                t.two = t.one;
                t.two.microphone = microphone (v.microphone2);
                t.two.position = v.position2 / 10.0; t.two.distance = v.distance2 / 100.0;
                t.blend = v.blend / 100.0;
            }
            takes_.push_back (t);
        }
        voice_ = find ("voice"); reflections_ = find ("reflections"); damping_ = find ("damping");
    }

    static std::vector<ParamSpec> controls (const Set& s)
    {
        std::vector<std::string> names;
        for (const auto& v : s.voices) names.push_back (v.name);
        return {
            { "voice",       "Voice",             Unit::choice,  0.0f, (float) names.size() - 1.0f, 0.0f, 1.0f, names },
            { "mix",         "Mix",               Unit::percent, 0.0f, 100.0f, 100.0f },
            { "level",       "Level",             Unit::decibel, -12.0f, 12.0f, 0.0f },
            { "lowcut",      "Low Cut",           Unit::hertz,   20.0f, 500.0f, 20.0f, 0.4f },
            { "highcut",     "High Cut",          Unit::hertz,   1000.0f, 20000.0f, 20000.0f, 0.5f },
            { "reflections", "Extra Reflections", Unit::percent, 0.0f, 100.0f, 0.0f },
            { "damping",     "Amp Damping",       Unit::ratio,   1.0f, 50.0f, 10.0f, 0.4f },
        };
    }

protected:
    void describe (Scene& s) const noexcept override
    {
        const Take& t = takes_[(size_t) choice (voice_)];
        s.part[0] = t.one; s.part[2] = t.two;
        s.second = t.both; s.blend = t.blend; s.trim = t.trim;
        const Cone* cone = sourceAt (t.one.source).character; const Capsule* a = capsule (t.one.microphone); const Capsule* b = t.both ? capsule (t.two.microphone) : a;
        if (cone != nullptr) { s.give.squeeze = cone->squeeze; s.give.attack = cone->attack; }
        if (a != nullptr && b != nullptr) { s.give.soften = a->soften + t.blend * (b->soften - a->soften); s.give.ms = a->ms + t.blend * (b->ms - a->ms); }
        for (int i : { 0, 2 })
        {
            Setup& one = s.part[(size_t) i];
            one.reflections = (t.reflections + value (reflections_)) / 100.0;
            one.damping = value (damping_);
        }
    }

private:
    struct Take { Setup one, two; double reflections = 0.0, blend = 0.0, trim = 1.0; bool both = false; };

    static std::vector<Source> sourcesOf (const std::vector<Cabinet>& cabinets)
    {
        std::vector<Source> all;
        for (const auto& c : cabinets) all.emplace_back (c, false);
        return all;
    }

    std::vector<Take> takes_;
    int voice_, reflections_, damping_;
};
} // namespace

void addVoices (Registry& r)
{
    for (size_t n = 0; n < kSets.size(); ++n)
    {
        const Set& s = kSets[n];
        std::vector<Cabinet> cabinets;
        Cabinet both = kBox212; both.body = body (both.id);
        for (const auto& v : s.voices)
            if (v.cabinet == std::string_view (kBox212.id)) cabinets.push_back (both);
            else if (const auto c = cabinetIn (r, v.cabinet)) cabinets.push_back (*c);
        if (cabinets.size() != s.voices.size()) continue;

        EffectInfo i;
        i.id = s.id; i.name = s.name; i.reference = s.reference;
        i.category = "Bass Cabinet";
        i.method = Method::behavioural;
        i.note = std::string (s.note) + " The settings are our own, for our own calculated cabinets and microphones: not captured and not copied. "
                 "Loud notes give way a little, as the loudspeaker does; its distortion is left out.";
        i.params = StoredVoices::controls (s);
        if (! r.add ({ i, [n, cabinets, params = i.params] { return std::make_unique<StoredVoices> ((int) n, cabinets, params); } }))
            std::fprintf (stderr, "cab: %s is registered twice\n", s.id);
    }
}
} // namespace mr::cab
