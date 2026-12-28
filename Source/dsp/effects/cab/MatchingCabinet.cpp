// One block that holds the cabinets that go with a range of amplifiers.
#include "CabBlock.h"

#include <cstdio>

namespace mr::cab
{
namespace
{
struct Pairing { const char* amplifier; const char* cabinet; double trim; }; // trim: dB, as Body::trim, for the microphone this block starts with

// The pairing is ours. Which types of the original stand behind every row is in the
// components of the block in research/specs/cab.json. Presets store the row.
constexpr Pairing kPairings[] {
    { "Neutral wide",      "cab.plain-412", -0.81 },
    { "Neutral open",      "cab.plain-212", -1.93 },
    { "Crunch closed",     "cab.weave-412m", -2.96 },
    { "Modern closed",     "cab.deep-412", -4.06 },
    { "Hot-rodded closed", "cab.modern-412t", -2.46 },
    { "Solid state",       "cab.solid-212", 3.57 },
    { "Big stage",         "cab.stage-212k", -4.19 },
    { "Delta",             "cab.delta-112k", 1.69 },
    { "Tweed",             "cab.tweed-410", 1.88 },
    { "Chapel",            "cab.chapel-212g", -0.32 },
    { "Mixed pair",        "cab.mixed-212", 2.26 },
    { "Coastal",           "cab.coast-112", -3.72 },
    { "Slab",              "cab.slab-412", -2.11 },
    { "Crosswise",         "cab.cross-412", 2.97 },
    { "Bass sealed 8x10",  "cab.flag-b810", -3.75 },
    { "Bass ported 4x10",  "cab.yellow-b410", 1.17 },
    { "Bass 2x15",         "cab.dome-b215", 2.73 },
    { "Bass folded horn",  "cab.fold-b118", -0.52 },
    { "Bass clear 4x10",   "cab.hall-b410", 4.19 },
    { "Bass warm 4x10",    "cab.amber-b410", -1.18 },
    { "Bass modern 4x10",  "cab.north-b410", 4.29 },
};

class MatchingCabinet : public CabinetBlock
{
public:
    MatchingCabinet (const std::vector<Cabinet>& cabinets, const std::vector<ParamSpec>& params) : CabinetBlock (sourcesOf (cabinets), params), cabinets_ (cabinets), amplifier_ (find ("amp"))
    {
        int next = 0;
        for (const auto& c : cabinets_) { first_.push_back (next); next += (int) CabinetBlock::sourcesOf (c).size(); }
    }

    static std::vector<ParamSpec> controls (const Cabinet& first)
    {
        std::vector<std::string> names;
        for (const auto& p : kPairings) names.push_back (p.amplifier);
        std::vector<ParamSpec> p { { "amp", "Amp Type", Unit::choice, 0.0f, (float) names.size() - 1.0f, 0.0f, 1.0f, names } };
        const auto rest = CabinetBlock::controls (first);
        p.insert (p.end(), rest.begin(), rest.end());
        return p;
    }

protected:
    void describe (Scene& s) const noexcept override
    {
        const auto i = (size_t) choice (amplifier_);
        arrange (s, cabinets_[i], first_[i]);
        s.trim = dsp::dbToGain (kPairings[i].trim);
    }

private:
    static std::vector<Source> sourcesOf (const std::vector<Cabinet>& cabinets)
    {
        std::vector<Source> all;
        for (const auto& c : cabinets) for (auto& s : CabinetBlock::sourcesOf (c)) all.push_back (std::move (s));
        return all;
    }

    std::vector<Cabinet> cabinets_;
    std::vector<int> first_;        // source of each cabinet
    int amplifier_;
};
} // namespace

void addMatchingCabinet (Registry& r)
{
    std::vector<Cabinet> cabinets;
    for (const auto& p : kPairings) if (const auto c = cabinetIn (r, p.cabinet)) cabinets.push_back (*c);
    if (cabinets.size() != std::size (kPairings)) return;

    EffectInfo i;
    i.id = "cab.matched"; i.name = "Matching Cabinet"; i.reference = "ORIGINAL setting of the BOSS GT-1000 and GX-100 speaker simulator";
    i.category = "Guitar Cabinet";
    i.method = Method::behavioural;
    i.note = "Holds 21 of our calculated cabinets, not captured from real ones, and plays the one that goes with the type of amplifier. The maker of the original does not publish its pairing, so this one is ours. "
             "Driver, box, horn and front are those the cabinet's own block starts with; the settings of the microphones stay when the type changes. "
             "Loud notes give way a little, as the loudspeaker does; its distortion is left out.";
    i.params = MatchingCabinet::controls (cabinets.front());
    if (! r.add ({ i, [cabinets, params = i.params] { return std::make_unique<MatchingCabinet> (cabinets, params); } }))
        std::fprintf (stderr, "cab: %s is registered twice\n", i.id.c_str());
}
} // namespace mr::cab
