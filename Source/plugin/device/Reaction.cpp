#include "Reaction.h"
#include "Device.h"
#include "../Kinds.h"

using namespace juce;

namespace device
{
float partOf (const mr::ParamSpec& s, float v)  { return s.max > s.min ? std::pow (jlimit (0.0f, 1.0f, (v - s.min) / (s.max - s.min)), s.skew) : 0.0f; }
float valueAt (const mr::ParamSpec& s, float t) { return s.min + (s.max - s.min) * std::pow (jlimit (0.0f, 1.0f, t), 1.0f / jmax (0.01f, s.skew)); }

// The one value a card shows: how much for what drives, how long for what rings on, how fast for what moves.
int headline (const mr::EffectInfo& info)
{
    static const std::map<String, std::vector<const char*>> first {
        { "drive", { "gain", "drive", "distortion", "dist", "overdrive", "grunge", "crunch", "volume", "boost", "level" } }, { "fuzz", { "sustain", "fuzz", "gain", "attack", "drive", "volume" } }, { "amp", { "gain", "volume", "drive", "volumeb", "volume1", "pre" } },
        { "dynamics", { "sustain", "compress", "compression", "threshold", "input", "ratio", "sens", "open" } }, { "filter", { "freq", "frequency", "cutoff", "midfreq", "sens", "position", "range" } }, { "modulation", { "rate", "speed", "depth", "intensity" } },
        { "delay", { "time", "delay", "time1", "delaytime", "mix" } }, { "reverb", { "decay", "time", "length", "mids", "level", "size", "mix" } }, { "pitch", { "interval", "shift1", "pitch", "shift", "octave", "mix" } }, { "cab", { "distance", "position", "mic", "lowcut" } },
        { "texture", { "wow", "age", "mix" } }, { "synth", { "cutoff", "brightness", "modulation", "timbre", "position", "scan", "pressure", "morph", "level" } }, { "grain", { "size", "density", "mix" } }, { "vocal", { "amount", "mix", "level" } } };
    const auto family = theme::familyOf (info.id); const auto i = first.find (family); const auto& p = info.params;
    // A level that the one Mix moves says nothing that the Mix does not say.
    const auto one = mr::OneMix::of (info); const auto may = [&] (size_t k) { return isDial (p[k]) && ! one.moves ((int) k); };
    if (i != first.end()) for (const auto* want : i->second) for (size_t k = 0; k < p.size(); ++k) if (may (k) && String (p[k].id).equalsIgnoreCase (want)) return (int) k;
    for (size_t k = 0; k < p.size(); ++k) if (may (k)) return (int) k; return -1;
}
// A number and its unit apart: the number may be drawn in dots.
std::pair<String, String> valueParts (const mr::ParamSpec& s, double v)
{
    const auto whole = format (s, v); const auto number = whole.initialSectionContainingOnly ("0123456789.-+"); return { number, whole.substring (number.length()).trim() };
}

const Reaction::Reads& Reaction::readsOf (const mr::EffectInfo& info)
{
    // The card of a delay may have a dial more than its tile, and an index into the longer list is not one into the shorter: each is kept for itself.
    static std::map<std::pair<std::string, size_t>, Reads> kept; const auto key = std::make_pair (info.id, info.params.size()); const auto i = kept.find (key); if (i != kept.end()) return i->second; auto& r = kept[key];
    const auto find = [&] (std::initializer_list<const char*> names) { for (const auto* n : names) for (size_t k = 0; k < info.params.size(); ++k) if (isDial (info.params[k]) && (String (info.params[k].id).equalsIgnoreCase (n) || text (info.params[k].name).equalsIgnoreCase (n))) return (int) k; return -1; };
    const auto kind = kindOf (info.id); const std::string c = signOfKind (info.id); const auto all = text (info.name) + " " + text (info.reference); const auto has = [&] (const char* w) { return all.containsIgnoreCase (w); };
    r.hue = (light::Hue) hueOf (info.id); r.main = headline (info);
    r.rate = find ({ "rate", "speed", "freq1" }); r.depth = find ({ "depth", "intensity", "width", "amount" }); r.time = find ({ "time", "delay", "delaytime", "time1", "repeat rate", "delay time" }); r.feedback = find ({ "feedback", "repeats", "regen", "regeneration", "intensity", "repeat" });
    r.decay = find ({ "decay", "dwell", "length", "time", "size", "tail", "reverb time" }); r.place = find ({ "freq", "frequency", "cutoff", "position", "center", "midfreq", "mid freq", "range", "treadle", "pedal" });
    if (c == "boost" || c == "overdrive" || c == "distortion" || c == "fuzz") { r.way = Way::burst; r.across = find ({ "tone", "filter", "treble", "high", "cut" }); r.up = r.main; }
    else if (c == "amp") { r.way = Way::bloom; r.across = find ({ "treble", "tone", "high", "presence" }); r.up = r.main; }
    else if (c == "cab" || c == "mic" || c == "nam" || c == "ir") { r.way = Way::air; r.across = find ({ "position", "pos", "low cut", "lowcut" }); r.up = find ({ "distance", "high cut", "highcut" }); }
    else if (c == "compressor") { r.way = Way::squeeze; r.across = find ({ "attack", "ratio", "tone" }); r.up = r.main; }
    else if (c == "gate") { r.way = Way::door; r.across = find ({ "release", "decay", "hold" }); r.up = r.main; }
    else if (c == "eq" || c == "wah" || c == "filter") { r.way = Way::sweep; r.across = r.place; r.up = find ({ "gain", "resonance", "res", "q", "peak", "level" }); }
    else if (c == "modulation") { r.way = Way::sway; r.pulse = has ("tremolo") || text (kind.name).containsIgnoreCase ("trem"); r.across = r.rate; r.up = r.depth; }
    else if (c == "delay") { r.way = has ("reverse") ? Way::reverse : Way::repeat; r.across = r.time; r.up = r.feedback; }
    else if (c == "reverb") { r.way = has ("reverse") ? Way::reverse : Way::spread; r.across = r.decay; r.up = find ({ "mix", "blend", "level", "reverb" }); }
    else if (c == "pitch" || c == "synth" || c == "simulator") { r.way = Way::lift; r.up = r.main; r.across = find ({ "mix", "blend", "detune", "tone" }); }
    else if (c == "texture" || c == "grain") { r.way = Way::scatter; r.across = r.main; r.up = find ({ "mix", "blend", "depth", "density" }); }
    else if (c == "instrument") { r.way = Way::bloom; r.up = r.main; r.across = find ({ "resonance", "decay", "release", "env" }); }
    else if (c == "vocal") { r.way = Way::air; r.up = r.main; }
    else r.up = r.main;
    if (r.across == r.up) r.across = -1; return r;
}

bool Reaction::step (float dt, const mr::EffectInfo& info, const float* v, float in, float out, float extra)
{
    const auto& r = readsOf (info); const auto& p = info.params; dt = jlimit (0.0f, 0.05f, dt);
    const auto part = [&] (int k, float otherwise) { return k >= 0 ? partOf (p[(size_t) k], v[k]) : otherwise; };
    const auto loud = [] (float x) { return jlimit (0.0f, 1.0f, 1.0f + Decibels::gainToDecibels (x, -48.0f) / 48.0f); };
    const auto follow = [dt] (float& x, float to, float up, float down) { x += (to - x) * (1.0f - std::exp (-dt / (to > x ? up : down))); };
    const auto seconds = [&] (int k, float shortest, float times, float otherwise) { if (k < 0) return otherwise; const auto& s = p[(size_t) k]; return s.unit == mr::Unit::milliseconds ? v[k] * 0.001f : s.unit == mr::Unit::seconds ? v[k] : shortest * std::pow (times, partOf (s, v[k])); };

    const float a = loud (in), b = loud (out); follow (fast_, a, 0.004f, 0.07f); wait_ -= dt; for (auto& h : hits_) h.age += dt; age += dt;
    if (fast_ > slow_ + 0.12f && a > 0.12f && wait_ <= 0.0f) { hits_[(size_t) next_] = { 0.0f, a }; next_ = (next_ + 1) % (int) hits_.size(); wait_ = 0.09f; age = 0.0f; energy_ = first_ = jmax (energy_, a); }
    follow (slow_, a, 0.09f, 0.13f); follow (active, jmax (a, b) > 0.02f ? 1.0f : 0.0f, 0.03f, 1.1f); lamps = {}; auto& one = lamps[0]; auto& two = lamps[1];
    switch (r.way)
    {
        case Way::burst:  follow (level, b * b, 0.006f, 0.15f); one = { 0, 0, 1.0f + 0.34f * level, 1.0f + 0.34f * level, level }; needle = level; break;
        case Way::bloom:  follow (level, b * b, 0.022f, 0.62f); follow (sag_, level, 0.24f, 0.24f); one = { 0, -0.10f * level, 1.0f + 0.55f * sag_ - 0.22f * jmax (0.0f, level - sag_), 1.0f + 0.55f * sag_ - 0.22f * jmax (0.0f, level - sag_), level }; needle = level; break;
        case Way::air:    follow (level, b * b, 0.008f, 0.09f); one = { 0.16f * level, 0, 1.0f + 0.16f * level, 1.0f + 0.42f * level, level * 0.9f }; needle = level; break;
        case Way::squeeze:
        {
            const float gr = std::isnan (extra) ? jlimit (0.0f, 1.0f, fast_ - 0.35f) : jlimit (0.0f, 1.0f, std::abs (extra) / 20.0f); follow (sag_, gr, 0.012f, 0.10f); follow (level, b, 0.02f, 0.25f); one = { 0, 0, 1.0f + 0.25f * sag_, 1.0f - 0.66f * sag_, level * 0.85f }; needle = sag_; break;
        }
        case Way::door:
        {
            const float open = ! std::isnan (extra) ? jlimit (0.0f, 1.0f, 1.0f + extra / 40.0f) : b > 0.02f && b > a * 0.5f ? 1.0f : 0.0f; follow (level, open, 0.02f, 0.14f); one = { 0, 0, 0.16f + 0.84f * level, 1.05f, level * (0.35f + 0.65f * b) }; needle = b; break;
        }
        case Way::sweep:  { follow (level, b, 0.012f, 0.18f); const float at = jlimit (0.0f, 1.0f, part (r.place, 0.5f)); one = { (at - 0.5f) * 1.1f + 0.10f * level, 0, 0.82f, 1.0f + 0.2f * level, level }; needle = at; break; }
        case Way::sway:
        {
            float hz = 1.0f; if (r.rate >= 0) { const auto& s = p[(size_t) r.rate]; hz = s.unit == mr::Unit::hertz ? v[r.rate] : s.unit == mr::Unit::milliseconds ? 1000.0f / jmax (20.0f, v[r.rate]) : s.unit == mr::Unit::seconds ? 1.0f / jmax (0.05f, v[r.rate]) : 0.1f * std::pow (90.0f, partOf (s, v[r.rate])); }
            phase_ = std::fmod (phase_ + dt * jlimit (0.03f, r.pulse ? 0.85f * kFlashes : 9.0f, hz) * (active > 0.01f ? 1.0f : 0.0f), 1.0f); const float d = 0.25f + 0.75f * part (r.depth, 0.6f), s = std::sin (phase_ * MathConstants<float>::twoPi), k = std::cos (phase_ * MathConstants<float>::twoPi); follow (level, b, 0.02f, 0.4f);
            if (r.pulse) one = { 0, 0, 1.0f + 0.25f * d * s * active, 1.0f + 0.25f * d * s * active, level * (1.0f - d * (0.5f - 0.5f * s)) }; else one = { 0.62f * d * s * active, 0.22f * d * k * active, 0.92f, 0.92f, level * 0.8f }; needle = 0.5f + 0.5f * s * d * active; break;
        }
        case Way::repeat:
        {
            const float t = jlimit (1.0f / kFlashes, 3.0f, seconds (r.time, 0.05f, 20.0f, 0.35f)), back = jlimit (0.25f, 0.92f, 0.2f + 0.72f * part (r.feedback, 0.35f)); level = 0.0f; std::array<Lamp, 3> best {}; needle = 0.0f;
            for (const auto& h : hits_)
            {
                if (h.power <= 0.0f || h.age > t * 12.0f) continue; const int n = (int) (h.age / t); const float left = h.age - (float) n * t, power = h.power * std::pow (back, (float) n) * std::exp (-left / jlimit (0.05f, 0.30f, t * 0.45f)); if (h.age == age) needle = left / t * jlimit (0.0f, 1.0f, h.power * std::pow (back, (float) n) * 2.0f);
                Lamp l { -0.26f + 0.22f * (float) jmin (n, 5), 0, n == 0 ? 0.95f : 0.72f, n == 0 ? 0.95f : 0.72f, power }; for (auto& x : best) if (l.power > x.power) std::swap (l, x);
            }
            lamps = best; level = best[0].power; if (level < 0.02f) lamps[0] = { 0, 0, 1, 1, 0 }; break;
        }
        case Way::spread:
        {
            const float t = jlimit (0.2f, 14.0f, seconds (r.decay, 0.35f, 24.0f, 1.8f)); if (a > energy_) energy_ = first_ = a; energy_ *= std::exp (-3.4f * dt / t); level = energy_; const float s = 0.86f + 0.95f * (first_ > 0.01f ? 1.0f - energy_ / first_ : 0.0f); one = { 0, -0.06f, s, s, energy_ * 0.95f }; if (energy_ < 0.01f) first_ = 0.0f; needle = energy_; break;
        }
        case Way::reverse:
        {
            const float t = jlimit (0.2f, 2.0f, seconds (r.time >= 0 ? r.time : r.decay, 0.3f, 6.0f, 0.7f)); level = 0.0f; needle = 0.0f; for (const auto& h : hits_) if (h.age < t * 1.2f) { const float u = h.age / t, w = h.power * (u < 1.0f ? u * u : jmax (0.0f, 1.0f - (u - 1.0f) * 8.0f)); if (w > level) { level = w; needle = jmin (1.0f, u); one = { -0.3f + 0.3f * jmin (1.0f, u), 0, 0.6f + 0.6f * jmin (1.0f, u), 0.6f + 0.6f * jmin (1.0f, u), w }; } } break;
        }
        case Way::lift:   { follow (level, b, 0.01f, 0.22f); const float up = r.main >= 0 && p[(size_t) r.main].min < 0.0f ? 2.0f * part (r.main, 0.5f) - 1.0f : 0.5f; one = { -0.22f, 0.12f, 0.78f, 0.78f, level * 0.75f }; two = { 0.26f, 0.12f - 0.62f * up * jmin (1.0f, active), 0.62f, 0.62f, level }; needle = level; break; }
        case Way::scatter:
        {
            follow (level, b, 0.01f, 0.30f); phase_ += dt; if (phase_ > 1.0f / kFlashes && active > 0.02f) { phase_ = 0.0f; hits_[(size_t) next_] = { 90.0f, 0.0f }; sag_ = random_.nextFloat(); energy_ = random_.nextFloat(); first_ = random_.nextFloat(); }
            one = { sag_ * 1.1f - 0.55f, energy_ * 0.8f - 0.4f, 0.55f, 0.55f, level * 0.9f }; two = { 0.55f - first_ * 1.1f, 0.4f - sag_ * 0.8f, 0.38f, 0.38f, level }; if (active < 0.02f) one = {}; needle = level; break;
        }
        case Way::plain:  follow (level, b, 0.02f, 0.25f); one = { 0, 0, 1, 1, level }; needle = level; break;
    }
    // Quiet on purpose: one looks at the strings, not at the screen. The light keeps its place and breathes; how a kind
    // moves can be told, no more. Nothing jumps: everything is followed at the pace of an eye.
    // A light that has flashed three times within a second does not rise a fourth time, however fast one plays.
    clock_ += dt; const bool enough = clock_ - flashes_[0] < 1.1f;
    for (size_t i = 0; i < lamps.size(); ++i)
    {
        auto& l = lamps[i]; auto& k = seen_[i]; if (enough) l.power = jmin (l.power, k.power / 0.55f); const float reach = light::calm ? 0.0f : 0.30f; const auto glide = [&] (float& x, float to) { follow (x, to, 0.16f, 0.16f); };
        if (k.power < 0.01f && i > 0) { k.x = l.x * reach; k.y = l.y * reach; } glide (k.x, l.x * reach); glide (k.y, l.y * reach); glide (k.sx, 1.0f + (l.sx - 1.0f) * reach); glide (k.sy, 1.0f + (l.sy - 1.0f) * reach); follow (k.power, l.power * 0.55f, 0.07f, 0.45f); l = k;
    }
    { float most = 0.0f; for (const auto& k : seen_) most = jmax (most, k.power); trough_ = jmin (trough_, most); if (most > trough_ + 0.1f) { if (! risen_) { flashes_[0] = flashes_[1]; flashes_[1] = flashes_[2]; flashes_[2] = clock_; risen_ = true; } crest_ = jmax (crest_, most); if (most < crest_ - 0.1f) { risen_ = false; trough_ = crest_ = most; } } else crest_ = most; }
    follow (seenNeedle_, needle, 0.05f, 0.22f); needle = seenNeedle_;
    return active > 0.01f || level > 0.01f || energy_ > 0.01f || seen_[0].power > 0.004f;
}

namespace
{
// Round, finely grained, black at its edge: kept once per colour and drawn where and as large as it is wanted.
const Image& lamp (light::Hue hue, bool bright)
{
    static std::map<int, Image> kept; auto& im = kept[(int) hue * 2 + (bright ? 1 : 0)]; if (! im.isNull()) return im; constexpr int n = 288; im = Image (Image::ARGB, n, n, true); Image::BitmapData px (im, Image::BitmapData::writeOnly); uint32 grain = 0x9e3779b9u;
    for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i)
    {
        const float x = ((float) i + 0.5f) / (float) n * 2.0f - 1.0f, y = ((float) j + 0.5f) / (float) n * 2.0f - 1.0f, u2 = x * x + y * y; if (u2 >= 1.0f) continue; const float t = std::pow (1.0f - u2, 1.6f); const auto c = light::colourAt (hue, t * (bright ? 0.92f : 0.52f)); uint8 q[3]; float most = 0.0f;
        for (int k = 0; k < 3; ++k) { grain ^= grain << 13; grain ^= grain >> 17; grain ^= grain << 5; const float s = c[(size_t) k] * jmin (1.0f, t * 3.0f) + (float) (grain & 0xffff) / 65536.0f; q[k] = (uint8) jlimit (0.0f, 255.0f, s); most = jmax (most, (float) q[k]); }
        ((PixelARGB*) px.getPixelPointer (i, j))->setARGB ((uint8) jlimit (most, 255.0f, 255.0f * jmin (1.0f, t * 1.5f)), q[0], q[1], q[2]);
    }
    return im;
}
// The same in the size in which it rests, so that it can be laid down without being drawn anew: that is most of what a light costs.
const Image& lampOf (light::Hue hue, bool bright, int size)
{
    static std::map<std::tuple<int, bool, int>, Image> kept; if (kept.size() > 48) kept.clear(); auto& im = kept[{ (int) hue, bright, size }]; if (im.isNull()) im = lamp (hue, bright).rescaled (size, size, Graphics::mediumResamplingQuality); return im;
}
}
void shine (Graphics& g, Point<float> c, float radius, light::Hue hue, const Reaction& r, float rest, float alpha, bool still)
{
    if (theme::contrast) return;       // high contrast: no light, edges instead
    const auto put = [&] (const Image& im, const Reaction::Lamp& l, float opacity)
    {
        if (opacity < 0.01f) return; const float rx = radius * l.sx, ry = radius * l.sy, half = (float) im.getWidth() * 0.5f; g.setOpacity (jmin (1.0f, opacity));
        g.drawImageTransformed (im, AffineTransform::translation (-half, -half).scaled (rx / half, ry / half).translated (c.x + l.x * radius, c.y + l.y * radius));
    };
    const float scale = jlimit (0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor()); const int size = jmax (8, roundToInt (2.0f * radius * scale));
    const auto lay = [&] (bool bright, float opacity) { if (opacity < 0.01f) return; const auto& im = lampOf (hue, bright, size); const float x = std::round ((c.x - radius) * scale), y = std::round ((c.y - radius) * scale); g.setOpacity (jmin (1.0f, opacity)); g.drawImageTransformed (im, scale == 1.0f ? AffineTransform::translation (x, y) : AffineTransform::translation (x, y).scaled (1.0f / scale)); };
    if (still) { lay (false, (rest / 0.52f) * alpha); lay (true, r.lamps[0].power * 0.7f * alpha); g.setOpacity (1.0f); return; }
    auto first = r.lamps[0]; if (std::abs (first.x) + std::abs (first.y) + std::abs (first.sx - 1.0f) + std::abs (first.sy - 1.0f) < 0.004f) lay (false, (rest / 0.52f) * alpha); else put (lamp (hue, false), first, (rest / 0.52f) * alpha); for (const auto& l : r.lamps) put (lamp (hue, true), l, l.power * alpha); g.setOpacity (1.0f);
}
}
