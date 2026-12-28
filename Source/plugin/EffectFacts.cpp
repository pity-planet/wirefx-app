#include "EffectFacts.h"

#include <algorithm>
#include <iterator>
#include <string_view>

namespace
{
// Sorted by id: tools/dev/effect-facts.js puts new rows in and says what is missing. Every year has a source, see Kit/evidence/39-years.
constexpr EffectFact kFacts[] = {
#include "EffectFacts.inc"
};
constexpr bool sorted() { for (size_t i = 1; i < std::size (kFacts); ++i) if (! (std::string_view (kFacts[i - 1].id) < std::string_view (kFacts[i].id))) return false; return true; }
static_assert (sorted(), "EffectFacts.inc has to be sorted by id: a row at the wrong place is not found");
} // namespace

const EffectFact* factOf (const std::string& effectId) noexcept
{
    const std::string_view id (effectId); const auto i = std::lower_bound (std::begin (kFacts), std::end (kFacts), id, [] (const EffectFact& f, std::string_view s) { return std::string_view (f.id) < s; });
    return i != std::end (kFacts) && id == i->id ? i : nullptr;
}
