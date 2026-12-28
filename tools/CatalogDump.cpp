// Prints every registered block with its parameters as JSON. The interface's
// layouts are planned and checked against this list.
#include "../Source/dsp/Catalog.h"

#include <cstdio>
#include <string>

static std::string q (const std::string& s)
{
    std::string r = "\"";
    for (const char c : s) { if (c == '"' || c == '\\') r += '\\'; if ((unsigned char) c >= 0x20) r += c; }
    return r + "\"";
}

int main()
{
    static const char* units[] { "none", "percent", "decibel", "hertz", "milliseconds", "seconds", "semitones", "cents", "ratio", "degrees", "bpm", "choice", "onOff" };
    mr::Registry registry; mr::registerAll (registry);
    std::printf ("[\n"); bool first = true;
    for (const auto& d : registry.all())
    {
        const auto& i = d->info;
        std::printf ("%s{\"id\":%s,\"name\":%s,\"category\":%s,\"reference\":%s,\"method\":%d,\"params\":[", first ? "" : ",\n", q (i.id).c_str(), q (i.name).c_str(), q (i.category).c_str(), q (i.reference).c_str(), (int) i.method);
        for (size_t k = 0; k < i.params.size(); ++k)
        {
            const auto& p = i.params[k];
            std::printf ("%s{\"id\":%s,\"name\":%s,\"unit\":\"%s\",\"min\":%g,\"max\":%g,\"def\":%g,\"sync\":%s,\"choices\":[", k ? "," : "", q (p.id).c_str(), q (p.name).c_str(), units[(int) p.unit], p.min, p.max, p.def, p.tempoSync ? "true" : "false");
            for (size_t c = 0; c < p.choices.size(); ++c) std::printf ("%s%s", c ? "," : "", q (p.choices[c]).c_str());
            std::printf ("]}");
        }
        std::printf ("]}"); first = false;
    }
    std::printf ("\n]\n");
}
