// Every block of the family against the specification: identity and controls. Then the
// coverage map: every model of the source lists has a block, and every block has a reason.
#include "CabTestBlocks.h"
#include "CabTestTools.h"

#include <fstream>
#include <map>
#include <set>
#include <sstream>

using namespace cabtest;

namespace
{
const char* unitName (mr::Unit u)
{
    switch (u)
    {
        case mr::Unit::none:         return "none";
        case mr::Unit::percent:      return "percent";
        case mr::Unit::decibel:      return "decibel";
        case mr::Unit::hertz:        return "hertz";
        case mr::Unit::milliseconds: return "milliseconds";
        case mr::Unit::ratio:        return "ratio";
        case mr::Unit::degrees:      return "degrees";
        case mr::Unit::choice:       return "choice";
        case mr::Unit::onOff:        return "onOff";
        default:                     return "?";
    }
}
std::string plain (std::string s) // small letters without spaces: "Figure 8" and "figure8" are the same
{
    s.erase (std::remove (s.begin(), s.end(), ' '), s.end());
    for (auto& c : s) c = (char) std::tolower ((unsigned char) c);
    return s;
}

void blocks()
{
    std::printf ("Blocks of the specification\n");
    int identity = 0, count = 0, controls = 0, captured = 0, named = 0; size_t place = 0; bool order = true;
    const char* brands[] { "marshall", "fender", "vox ", "mesa", "orange", "ampeg", "celestion", "jensen", "shure", "neumann", "akg", "royer", "sennheiser", "boss", "roland", "hiwatt", "bogner", "engl",
                           "diezel", "eminence", "electro-voice", "gibson", "silvertone", "matchless", "sunn", "soldano", "acoustic 36", "epifani", "swr", "ebs", "jbl", "cerwin", "heil", "beyer", "coles", "aea",
                           "audix", "darkglass", "anagram", "gt-1000", "gx-100", "sm57", "sm7", "beta 52", "md 4", "md421", "re20", "r-121", "r121", "u 47", "u 67", "u 87", "km 84", "c 414", "d 112", "nolly", "forrester" };
    for (const auto& s : kSpecBlocks)
    {
        const auto* def = registry().find (s.id);
        if (def == nullptr) { std::printf ("      %s is missing\n", s.id); continue; }
        ++count;
        const auto& i = def->info;
        while (place < registry().all().size() && registry().all()[place]->info.id != s.id) ++place;
        order = order && place < registry().all().size();
        const bool utility = std::string (s.method) == "utility";
        if (i.name != s.name || i.reference != s.reference || i.category != s.category || i.method != (utility ? mr::Method::utility : mr::Method::behavioural)) { ++identity; std::printf ("      identity of %s\n", s.id); }
        if (! utility && i.note.find ("not captured") == std::string::npos) { ++captured; std::printf ("      %s does not say that it is not captured\n", s.id); }

        // Product names belong into the reference only.
        std::string text = i.name + " " + i.note;
        for (const auto& p : i.params) { text += " " + p.name; for (const auto& c : p.choices) text += " " + c; }
        for (auto& c : text) c = (char) std::tolower ((unsigned char) c);
        for (const char* b : brands) if (text.find (b) != std::string::npos) { ++named; std::printf ("      %s names %s\n", s.id, b); }

        bool same = i.params.size() == s.controls.size();
        for (size_t k = 0; same && k < s.controls.size(); ++k)
        {
            const auto& p = i.params[k]; const auto& c = s.controls[k];
            const auto close = [] (float a, double b) { return std::abs (a - b) <= 1.0e-6 * (1 + std::abs (b)); };
            same = p.id == c.id && p.name == c.name && std::string (unitName (p.unit)) == c.unit && close (p.min, c.min) && close (p.max, c.max) && close (p.skew, c.skew) && p.choices.size() == c.choices.size() && ! p.tempoSync;
            // Level starts where a guitar comes out about as loud as it goes in, see Docs/cab-engine.md.
            same = same && (p.id == "level" && (std::string (s.kind) == "cabinet" || std::string (s.kind) == "microphone") ? std::abs (p.def) <= 6 : close (p.def, c.start));
            for (size_t n = 0; same && n < c.choices.size(); ++n) same = plain (p.choices[n]) == plain (c.choices[n]);
            if (! same) std::printf ("      %s: control %s\n", s.id, c.id);
        }
        if (! same) ++controls;
    }
    between ("blocks that exist", count, (double) kSpecBlocks.size(), (double) kSpecBlocks.size());
    between ("blocks in the registry", (double) registry().all().size(), (double) kSpecBlocks.size(), (double) kSpecBlocks.size());
    yes ("in the order of the specification", order);
    between ("wrong name, reference, category or method", identity, 0, 0);
    between ("wrong controls: id, name, unit, range, start, travel, choices", controls, 0, 0);
    between ("notes that do not say the response is calculated and not captured", captured, 0, 0);
    between ("product names outside the reference", named, 0, 0);
}

// The map is a list of flat objects, so its strings can be read without a parser.
std::string field (const std::string& object, const char* name)
{
    const std::string key = std::string ("\"") + name + "\":\"";
    const auto at = object.find (key);
    if (at == std::string::npos) return {};
    std::string s;
    for (size_t i = at + key.size(); i < object.size() && object[i] != '"'; ++i) { if (object[i] == '\\') ++i; s += object[i]; }
    return s;
}

void coverage()
{
    std::printf ("\nCoverage map\n");
    const std::string here = __FILE__;
    std::ifstream file (here.substr (0, here.find_last_of ("/\\")) + "/../Docs/catalog/cab.json");
    std::string line; int entries = 0, unknown = 0, empty = 0, twice = 0; std::set<std::string> used, keys;
    while (std::getline (file, line))
    {
        if (line.find ("\"key\"") == std::string::npos) continue;
        ++entries;
        const std::string block = field (line, "block");
        used.insert (block);
        if (registry().find (block) == nullptr) { ++unknown; std::printf ("      %s does not exist\n", block.c_str()); }
        if (! keys.insert (field (line, "key")).second) ++twice;
        if (field (line, "why").size() < 10 || field (line, "relation").empty()) ++empty;
    }
    int unused = 0;
    for (const auto& s : kSpecBlocks) if (s.reference[0] != 0 && used.count (s.id) == 0) { ++unused; std::printf ("      nothing points to %s\n", s.id); }
    between ("models of the source lists", entries, 227, 227);
    between ("that point to a block that does not exist", unknown, 0, 0);
    between ("listed twice", twice, 0, 0);
    between ("without a relation or a reason", empty, 0, 0);
    between ("blocks with a reference that no model points to", unused, 0, 0);
}
} // namespace

int main()
{
    blocks();
    coverage();
    return finish();
}
