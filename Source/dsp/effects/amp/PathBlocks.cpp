// Puts the paths of the table into the registry.
#include "Path.h"

#include <cmath>

namespace mr::amp::path
{
void addPathBlocks (Registry& registry)
{
    const PathTable table = pathTable();
    for (int i = 0; i < table.size; ++i)
    {
        const PathData& data = table.blocks[i];
        EffectInfo info;
        info.id = data.id; info.name = data.name; info.category = "Amp"; info.reference = data.reference; info.note = data.note;
        info.method = Method::behavioural;
        for (int k = 0; k < data.numControls; ++k)
        {
            const Control& c = data.controls[k];
            ParamSpec p;
            p.id = c.id; p.name = c.name; p.unit = c.unit; p.min = c.min; p.max = c.max; p.def = c.def;
            // The octaves of a frequency share the travel evenly around its middle.
            if (c.unit == Unit::hertz) p.skew = (float) (std::log (0.5) / std::log ((std::sqrt ((double) c.min * c.max) - c.min) / ((double) c.max - c.min)));
            if (c.choices != nullptr)
            {
                std::string word;
                for (const char* s = c.choices;; ++s) if (*s == '|' || *s == 0) { p.choices.push_back (word); word.clear(); if (*s == 0) break; } else word += *s;
            }
            info.params.push_back (std::move (p));
        }
        registry.add ({ std::move (info), [&data] { return makePath (data); } });
    }
}
} // namespace mr::amp::path
