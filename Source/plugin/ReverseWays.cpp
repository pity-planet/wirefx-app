#include "ReverseWays.h"

#include "Starts.h"

#include <map>

namespace reverse
{
const std::array<About, 4>& ways()
{
    static const std::array<About, 4> w { {
        { "Rise", "A space that grows after the note and stops", "Play it live" },
        { "Flip", "The last moment comes back to front", "Play it live, or turn a loop" },
        { "Before", "A swell that grows up to a recorded hit", "For a recorded clip" },
        { "Low Anchor", "Lows stay dry in the middle, the top swells", "Play it live" } } };
    return w;
}
const std::vector<Voice>& voices()
{
    static const std::vector<Voice> v {
        { rise, "Back Bloom", "reverb.back-bloom", "Reflections that get louder up to the last one", {}, "time", "rise", "mix", "tail", { "cut", "smear", "lowcut", "tone" } },
        { rise, "Vanish", "reverb.vanish", "The note is gone, only its space comes", {}, "length", "rise", "dry", "", { "follow", "sens", "lowcut", "liveliness" } },
        { rise, "Flip Anchor, Rise", "reverb.flip-anchor", "The same growth with a hall that can be held", { { "shape", 1.0f }, { "anchor", 0.0f } }, "time", "rise", "mix", "tail", { "cut", "spread", "lowcut", "hold" } },
        { rise, "Velvet Blur, Reverse", "reverb.velvet-blur", "The reversed blur without its fuzz", { { "mode", 1.0f }, { "fuzzon", 0.0f }, { "bluron", 1.0f } }, "decay", "", "blend", "", { "depth", "filter" } },
        { rise, "Rack Eight, Reverse", "reverb.rack-eight", "A dark digital rack from the first years", { { "mode", 4.0f }, { "balance", 0.0f }, { "infinite", 0.0f } }, "decay", "", "blend", "", { "lowdamp", "highdamp", "character", "dynamics" } },
        { rise, "Short rack swell", "reverb.gated-burst", "A gated hall whose door opens slowly", { { "rise", 90.0f } }, "decay", "rise", "mix", "", { "lowfilter", "predelay" } },
        { rise, "Harmonic Return", "reverb.back-bloom", "A high partial grows and stays when the swell has stopped", {}, "time", "rise", "mix", "tail", { "cut", "lowcut" }, "dynamics.feedback-harmonics", { { "type", 4.0f }, { "attack", 5500.0f }, { "release", 900.0f }, { "gain", -12.0f } } },

        { flip, "Flip Anchor", "reverb.flip-anchor", "Window and reading speed set apart, then spread", { { "shape", 0.0f }, { "anchor", 0.0f } }, "time", "rise", "mix", "tail", { "speed", "spread", "lowcut", "hold" } },
        { flip, "Two Skies", "reverb.two-skies", "Backward beside a hall, or into it", {}, "reverse", "", "mix", "decay", { "route", "balance", "lowcuta", "lowcutb" } },
        { flip, "Backward Room", "delay.backroom", "Turned round first, then into a room", { { "order", 0.0f }, { "reverse", 1.0f }, { "modulation", 0.0f }, { "volume", 0.0f } }, "stretch", "", "room", "decay", { "pace", "dry" } },
        { flip, "Twin Reversal", "reverb.twin-reversal", "Two machines in a row, each with a way back", {}, "time", "", "mix", "", { "program", "shift", "feedback", "regen" } },
        { flip, "Long Return", "reverb.long-return", "Every echo grows into its beat", {}, "time", "", "mix", "body", { "feedback", "infinite", "letgo", "lowcut" } },

        { anchor, "Swelling top", "reverb.flip-anchor", "What is above the crossover grows and stops", { { "shape", 1.0f }, { "anchor", 1.0f } }, "time", "rise", "mix", "tail", { "cross", "width", "hold", "cut" } },
        { anchor, "Backward top", "reverb.flip-anchor", "What is above the crossover comes back to front", { { "shape", 0.0f }, { "anchor", 1.0f } }, "time", "rise", "mix", "tail", { "cross", "width", "hold", "speed" } },
    };
    return v;
}
std::vector<int> voicesOf (Way w) { std::vector<int> r; for (int i = 0; i < (int) voices().size(); ++i) if (voices()[(size_t) i].way == w) r.push_back (i); return r; }

int indexOf (const mr::EffectInfo& e, const char* param) { for (size_t i = 0; i < e.params.size(); ++i) if (e.params[i].id == param) return (int) i; return -1; }

int voiceOf (const mr::EffectInfo& e, const std::vector<float>& values)
{
    for (int i = 0; i < (int) voices().size(); ++i)
    {
        const auto& v = voices()[(size_t) i]; if (e.id != v.effectId || *v.behind != 0) continue; bool is = true;
        // A block with several modes counts only in the one that is backward.
        for (const auto& [id, value] : v.fixed) if (const int p = indexOf (e, id); p >= 0 && p < (int) values.size() && ! e.params[(size_t) p].choices.empty()) is = is && juce::roundToInt (values[(size_t) p]) == juce::roundToInt (value);
        if (const int p = indexOf (e, "anchor"); p >= 0) for (const auto& [id, value] : v.fixed) if (std::string (id) == "anchor") is = is && (values[(size_t) p] > 0.5f) == (value > 0.5f);
        if (is) return i;
    }
    return -1;
}

void setLows (const mr::EffectInfo& e, Way way, int instrument, std::vector<float>& values)
{
    const auto put = [&] (const char* id, float v) { if (const int p = indexOf (e, id); p >= 0 && p < (int) values.size()) values[(size_t) p] = juce::jlimit (e.params[(size_t) p].min, e.params[(size_t) p].max, v); };
    constexpr float cut[] { 120.0f, 250.0f, 250.0f }, cross[] { 150.0f, 180.0f, 250.0f }; const auto k = (size_t) juce::jlimit (0, 2, instrument);
    if (e.id == "reverb.flip-anchor" && way == anchor) { put ("anchor", 1.0f); put ("cross", cross[k]); put ("lowcut", 70.0f); return; }
    put ("lowcut", cut[k]); put ("lowcuta", cut[k] + 40.0f); put ("lowcutb", cut[k]); if (e.id == "reverb.rack-eight") put ("lowdamp", instrument == 0 ? 35.0f : 85.0f); if (e.id == "reverb.gated-burst") put ("lowfilter", instrument == 0 ? -4.0f : -12.0f);
}

std::vector<float> valuesFor (const mr::Registry& all, const Voice& v, int instrument, float& levelDb)
{
    levelDb = 0.0f; const auto* def = all.find (v.effectId); if (def == nullptr) return {}; std::vector<float> values; for (const auto& p : def->info.params) values.push_back (p.def);
    // The first start of this block for that instrument that is this way; without one the first of all that is.
    static const char* const who[] { "guitar", "bass", "keys" }; const std::string me = who[juce::jlimit (0, 2, instrument)]; const int number = (int) (&v - voices().data()); std::string why; bool found = false;
    for (const bool mine : { true, false }) for (const auto* s : startsFor (v.effectId))
    {
        std::vector<float> x; if (found || (mine && me != s->instrument) || ! startValues (all, *s, x, why)) continue; const int is = voiceOf (def->info, x); if (is != number && ! (*v.behind != 0 && is >= 0 && voices()[(size_t) is].effectId == std::string (v.effectId))) continue;
        values = x; levelDb = s->levelDb; found = true;
    }
    for (const auto& [id, value] : v.fixed) if (const int p = indexOf (def->info, id); p >= 0) values[(size_t) p] = value;
    setLows (def->info, v.way, instrument, values); for (const auto& [id, value] : v.fixed) if (const int p = indexOf (def->info, id); p >= 0) values[(size_t) p] = value;
    return values;
}

juce::StringArray words (const std::string& id)
{
    static const std::map<std::string, const char*> own {
        { "reverb.flip-anchor", "BL-44|Old Blood Noise BL-44|reverse delay|octave down reverse|low anchor|bass reverse reverb|half speed reverse" }, { "reverb.back-bloom", "Holy Grail Max reverse|Oceans 11 reverse|rise" }, { "reverb.vanish", "Polara reverse" }, { "reverb.two-skies", "Ventris reverse" }, { "reverb.long-return", "Cathedral reverse|reverse echo" },
        { "reverb.twin-reversal", "Lore|reverse rising|reverse octave up|reverse sinking|reverse octave down|back to forward|reverse into forward|pitch duel" }, { "reverb.rack-eight", "Context 2 reverse|rack reverse" }, { "reverb.velvet-blur", "Loomer reverse" }, { "reverb.gated-burst", "RFX-2000 reverse|MercuryX gate|nonlinear reverse" }, { "reverb.shaped-tail", "MercuryX gate|nonlinear reverse" },
        { "delay.backroom", "Minim reverse" }, { "delay.turned-solo", "Boomerang III|reverse solo" }, { "delay.rewind", "" }, { "delay.reverie", "" }, { "delay.gyre", "" } };
    juce::StringArray r; const auto i = own.find (id); if (i == own.end()) return r; r.addTokens (juce::String (i->second), "|", ""); r.removeEmptyStrings();
    // In Korean: played backwards, backward; for the reverbs shoegaze and reverse reverb twice.
    if (id == "reverb.gated-burst" || id == "reverb.shaped-tail") return r;      // gates that can be made to rise: found by their own names, not among the reverses
    for (const char* w : { "\xec\x97\xad\xec\x9e\xac\xec\x83\x9d", "\xec\x97\xad\xeb\xb0\xa9\xed\x96\xa5" }) r.add (juce::String::fromUTF8 (w));
    if (id.rfind ("reverb.", 0) == 0) for (const char* w : { "reverse reverb", "reverse verb", "backward reverb", "shoegaze", "\xec\x8a\x88\xea\xb2\x8c\xec\x9d\xb4\xec\xa7\x95", "\xec\x97\xad\xec\x9e\x94\xed\x96\xa5", "\xeb\xa6\xac\xeb\xb2\x84\xec\x8a\xa4 \xeb\xa6\xac\xeb\xb2\x84\xeb\xb8\x8c" }) r.add (juce::String::fromUTF8 (w));
    return r;
}
juce::String startsIn (const mr::EffectInfo& e)
{
    const auto list = startsFor (e.id); if (list.empty()) return {};
    for (const auto& [id, value] : list.front()->values) if (const int p = indexOf (e, id); p >= 0) if (const auto& c = e.params[(size_t) p].choices; c.size() > 1 && (size_t) value < c.size() && c[(size_t) value].find ("Revers") != std::string::npos) return "starts in " + juce::String::fromUTF8 (c[(size_t) value].c_str());
    return {};
}
}
