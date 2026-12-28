#include "OneMix.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace mr
{
namespace
{
// Where the names of the dials do not say it, or say something else.
struct Special { std::string_view id, own, dry, gate, wet, second; };
constexpr Special kSpecial[]
{
    { "delay.gyre",             "effect", {}, {}, {}, {} },            // called Level, but it blends from the dry sound to the turning one
    { "reverb.brown-tank",      "mixer",  {}, {}, {}, {} },
    { "delay.expanse",          {}, "direct", {}, "mix", "room" },     // its Echo Mix is a level beside a dry sound that always passes
    { "delay.saltreel",         {}, "direct", {}, "mix", {} },
    { "delay.quartet",          {}, "direct", {}, "echo", "spring" },
    { "delay.twelveway",        {}, "direct", {}, "echo", "reverb" },
    { "delay.hotreel",          {}, "direct", {}, "echo", {} },
    { "delay.fuzztide",         {}, "direct", "dry", "delay", {} },
    { "delay.backroom",         {}, "dry", {}, "room", "volume" },
    { "delay.two-engines",      "whole",  {}, {}, {}, {} },            // over the mixes of its two engines
    { "delay.warmhall",         {}, "direct", {}, "echo", "hall" },
    { "delay.turned-solo",      {}, "beside", {}, "sololevel", "looplevel" },
    { "delay.doubler",          {}, {}, {}, {}, {} },                  // two tape decks, no dry sound
    { "reverb.vanish",          {}, {}, {}, {}, {} },                  // its dry sound is a switch, and off
    { "reverb.two-spaces",      {}, "direct", {}, "level1", "level2" },
    { "reverb.grand-foyer",     {}, "direct", "killdry", "level", {} },
    { "delay.quick-return",     {}, "direct", "killdry", "level", {} },
};

bool dial (const ParamSpec& s) noexcept { return s.unit != Unit::choice && s.unit != Unit::onOff; }
int find (const EffectInfo& info, std::string_view id)
{
    if (! id.empty()) for (size_t i = 0; i < info.params.size(); ++i) if (info.params[i].id == id) return (int) i;
    return -1;
}
int findDial (const EffectInfo& info, std::initializer_list<std::string_view> ids)
{
    for (const auto id : ids) if (const int i = find (info, id); i >= 0 && dial (info.params[(size_t) i])) return i;
    return -1;
}

// How far up a level stands: 1 is full, 0 dB or the 100 % and the 10 of a dial. The lowest decibel is silence.
double part (const ParamSpec& s, float v) noexcept
{
    if (s.unit == Unit::decibel) return v <= s.min + 0.01f ? 0.0 : std::pow (10.0, v / 20.0);
    return std::max (0.0, (double) v / (s.unit == Unit::percent ? 100.0 : s.max));
}
float value (const ParamSpec& s, double part) noexcept
{
    const double v = s.unit == Unit::decibel ? (part <= 0.0 ? s.min : 20.0 * std::log10 (part)) : part * (s.unit == Unit::percent ? 100.0 : s.max);
    return (float) std::clamp (v, (double) s.min, (double) s.max);
}
} // namespace

OneMix OneMix::of (const EffectInfo& info)
{
    OneMix m; const std::string_view id = info.id;
    if (! id.starts_with ("delay.") && ! id.starts_with ("reverb.")) return m;
    m.kind = Kind::around;
    for (const auto& s : kSpecial)
        if (s.id == id)
        {
            if (const int i = find (info, s.own); i >= 0) { m.kind = Kind::own; m.own = i; return m; }
            m.dry = find (info, s.dry); m.gate = find (info, s.gate); m.kills = s.gate == "killdry";
            for (const auto w : { s.wet, s.second }) if (const int i = find (info, w); i >= 0) m.wet.push_back (i);
            if (m.dry >= 0 && ! m.wet.empty()) m.kind = Kind::levels;
            return m;
        }
    if (const int i = findDial (info, { "mix", "blend" }); i >= 0) { m.kind = Kind::own; m.own = i; return m; }
    m.dry = findDial (info, { "direct", "dry" });
    if (const int i = findDial (info, { "effect", "wet", "fx", "echo", "level" }); i >= 0) m.wet.push_back (i);
    if (m.dry >= 0 && ! m.wet.empty()) m.kind = Kind::levels;
    return m;
}

bool OneMix::moves (int p) const noexcept { return kind == Kind::levels && (p == dry || std::find (wet.begin(), wet.end(), p) != wet.end()); }

float OneMix::read (const EffectInfo& info, const Values& v, float around) const noexcept
{
    const auto at = [&] (int p) { const auto& s = info.params[(size_t) p]; return part (s, (size_t) p < v.size() ? v[(size_t) p] : s.def); };
    if (kind == Kind::own) { const auto& s = info.params[(size_t) own]; const float x = (size_t) own < v.size() ? v[(size_t) own] : s.def; return s.max > s.min ? std::clamp ((x - s.min) / (s.max - s.min), 0.0f, 1.0f) : 0.0f; }
    if (kind != Kind::levels) return std::clamp (around, 0.0f, 1.0f);
    const double d = cut (v) ? 0.0 : at (dry); double w = 0.0; for (const int p : wet) w = std::max (w, at (p));
    if (d + w <= 0.0) return 0.0f;
    return (float) (w <= d ? 0.5 * w / d : 1.0 - 0.5 * d / w);
}

std::vector<std::pair<int, float>> OneMix::set (const EffectInfo& info, const Values& v, float mix) const
{
    std::vector<std::pair<int, float>> r; const double m = std::clamp ((double) mix, 0.0, 1.0); const auto spec = [&] (int p) -> const ParamSpec& { return info.params[(size_t) p]; };
    if (kind == Kind::own) { const auto& s = spec (own); r.emplace_back (own, (float) (s.min + (s.max - s.min) * m)); return r; }
    if (kind != Kind::levels) return r;
    const auto at = [&] (int p) { return part (spec (p), (size_t) p < v.size() ? v[(size_t) p] : spec (p).def); };
    const bool off = cut (v);
    // How several levels of the effect stand to one another stays; where all of them are down, as the effect comes.
    std::vector<double> shares; double w = 0.0; for (const int p : wet) { shares.push_back (at (p)); w = std::max (w, shares.back()); }
    double most = w; if (w <= 0.0) { shares.clear(); for (const int p : wet) { shares.push_back (part (spec (p), spec (p).def)); most = std::max (most, shares.back()); } }
    for (auto& s : shares) s = most > 0.0 ? s / most : 1.0;
    // The louder of the two stays where it is, so that nothing jumps.
    const double d = off ? 0.0 : at (dry), top = std::max (d, w), full = top > 1.0e-6 ? top : 1.0;
    double nd = full * std::min (1.0, 2.0 * (1.0 - m)), nw = full * std::min (1.0, 2.0 * m), fits = 1.0;
    // Not every dial goes as far as the other one: then both give way.
    if (const double end = part (spec (dry), spec (dry).max); nd > end) fits = end / nd;
    for (size_t i = 0; i < wet.size(); ++i) if (const double end = part (spec (wet[i]), spec (wet[i]).max), x = nw * shares[i]; x > end) fits = std::min (fits, end / x);
    nd *= fits; nw *= fits;
    if (wet.size() > 1) nw = std::max (nw, 1.0e-5);          // -100 dB: nobody hears it, and it keeps how the two stand to one another
    if (off && m < 1.0) r.emplace_back (gate, kills ? 0.0f : 1.0f);
    r.emplace_back (dry, value (spec (dry), nd));
    for (size_t i = 0; i < wet.size(); ++i) r.emplace_back (wet[i], value (spec (wet[i]), nw * shares[i]));
    return r;
}
} // namespace mr
