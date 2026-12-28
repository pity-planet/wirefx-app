#include "PluginEditor.h"
#include "Mac.h"
#include "panels/BandStrip.h"
#include "Lost.h"
#include "Replace.h"
#include "SetList.h"
#include "brand/Logo.h"
#include "StarterRigs.h"
#include "Starts.h"
#include "MyStarts.h"
#include "Light.h"
#include "device/Face.h"
#include "device/Press.h"
#include "device/Relevance.h"
#include "panels/MasterPanel.h"
#include "SourceNames.h"
#include "EffectFacts.h"
#include "OwnNames.h"
#include "Posters.h"
#include "panels/ComparePanel.h"
#include "ReverseWays.h"

#include <map>

using namespace juce;
using theme::ko;
using theme::font;
using theme::strong;

namespace
{
String text (const std::string& s) { return String::fromUTF8 (s.c_str()); }

String format (const mr::ParamSpec& s, double v)
{
    using U = mr::Unit;
    const auto num = [] (double x) { const double a = std::abs (x); return a >= 100 ? String (roundToInt (x)) : String (x, a >= 10 ? 1 : 2).replace ("-0.00", "0.00"); };
    switch (s.unit)
    {
        case U::percent:      return String (roundToInt (v)) + "%";
        case U::decibel:      return String (v, 1) + " dB";
        case U::hertz:        return v >= 1000 ? String (v / 1000, 2) + " kHz" : num (v) + " Hz";
        case U::milliseconds: return v >= 1000 ? String (v / 1000, 2) + " s" : num (v) + " ms";
        case U::seconds:      return num (v) + " s";
        case U::semitones:    return String (v, 1) + " st";
        case U::cents:        return String (roundToInt (v)) + " ct";
        case U::ratio:        return num (v) + " : 1";
        case U::degrees:      return String (roundToInt (v)) + ko ("°");
        case U::bpm:          return String (v, 1) + " BPM";
        default:              return s.max - s.min > 30 ? num (v) : String (v, 1);
    }
}

// What a block can be given to read, empty: nothing.
const char* fileKind (const std::string& id) { if (id == "file.capture") return "*.nam"; if (id == "synth.six-op") return "*.syx"; return id == "file.impulse" || id == "cab.file-loader" || id == "synth.wave-scan" || id == "synth.cloud-keys" || id == "synth.attack-and-air" || id == "synth.vector-path" ? "*.wav" : id == "synth.sample-keys" ? "*.wav;*.sfz" : ""; }
bool takesFile (const std::string& id) { return *fileKind (id) != 0; }

const char* methodName (mr::Method m) { return m == mr::Method::circuit ? "Circuit model" : m == mr::Method::behavioural ? "Behavioral model" : "Utility"; }

String sourceName (mr::RowSource s)
{
    switch (s)
    {
        case mr::RowSource::none:         return ko ("No input");
        case mr::RowSource::guitarStereo: return ko ("Instrument");
        case mr::RowSource::guitarLeft:   return ko ("Instrument L");
        case mr::RowSource::guitarRight:  return ko ("Instrument R");
        case mr::RowSource::mic:          return ko ("Mic");
        case mr::RowSource::aux:          return "Aux";
        case mr::RowSource::returnStereo: return ko ("Return");
    }
    return {};
}


// What a player calls the thing: maker and model of the hardware. Without a single
// original, the name it has on the first unit that offers it, then our own.
} // namespace
using Name = EffectName;
EffectName nameOf (const mr::EffectInfo& i)
{
    if (const char* own = ownNameOf (i.id)) return { kOwnMaker, own };
    if (i.id == "filter.acoustic-shimmer") return { "BOSS", "AC-2 Acoustic Simulator" }; if (i.id == "delay.sixteen-ways") return { {}, "DL4 Delay Modeler" }; if (i.id == "drive.morph") return { "Colorsound", "Overdriver, modified" };
    // What people look for, not what the player is called inside.
    if (i.id == "file.capture")    return { "NAM", ko ("NAM capture") };
    if (i.id == "file.impulse")    return { "IR", ko ("IR loader (dual)") };
    if (i.id == "cab.file-loader") return { "IR", ko ("IR loader (cab)") };
    static const std::map<std::string, EffectName> said { // One name, two things: the amp keeps it, what belongs to it says so.
        { "cab.swing-112", { "Gibson", "EH-185 Cabinet" } }, { "cab.ranch-112", { "Grammatico", "LaGrange Cabinet" } }, { "cab.chapel-112", { "Vox", "AC15 Cabinet" } }, { "modulation.valve-bias-tremolo", { "Vox", "AC15 Tremolo" } }, { "amp.rapture-red", { "Bogner", "Ecstasy 101B Red" } }, { "amp.rapture-blue", { "Bogner", "Ecstasy 101B Blue" } },
        { "amp.three-lane-100", { "Mesa/Boogie", "Dual / Triple Rectifier (three channels)" } }, { "amp.thick-british-100", { "Orange", "Rockerverb 100 MkIII Dirty" } }, { "amp.cascade-four", { "Mesa/Boogie", "Mark IV (one set of dials)" } },
        { "amp.twin-lead-100", { "Marshall", "JCM2000 DSL100" } }, { "amp.quad-lead-100", { "Marshall", "JVM410H" } }, { "amp.nineties-lead-100", { "Marshall", "JCM900 4100" } },
        { "amp.two-cone-120", { "Roland", "JC-120" } }, { "amp.transistor-chorus-120", { "Roland", "JC-120H (1984)" } },
        { "amp.striped-three", { "EVH", "5150III" } }, { "amp.black-combo-22", { "Fender", "Deluxe Reverb" } }, { "amp.black-combo-85", { "Fender", "Twin Reverb" } }, { "amp.chapel-thirty", { "Vox", "AC30/6 Top Boost" } }, { "amp.chapel-fifteen", { "Vox", "AC15 (both channels)" } },
        { "amp.triple-lead-100", { "Marshall", "JCM2000 TSL100" } }, { "amp.rack-four", { "Marshall", "JMP-1" } }, { "amp.london-200", { "Marshall", "Major 200 W" } }, { "amp.two-range-100", { "Marshall", "Vintage Modern 2466" } }, { "amp.hybrid-100", { "Marshall", "Valvestate 8100" } },
        { "amp.road-combo-40", { "Fender", "Hot Rod Deluxe" } }, { "amp.block-letter-two", { "Peavey", "6505+ / 5150 II" } }, { "amp.cold-steel-100", { "Randall", "RG80 / RG100" } }, { "amp.two-ten-40", { "Roland", "JC-40" } },
        { "amp.show-head-85", { "Fender", "Dual Showman 6G14-A" } }, { "amp.red-brick", { "A-Designs", "REDDI" } },
        { "amp.two-boosts", { "Sadowsky", "Outboard Bass Preamp" } }, { "amp.still-house", { "Alembic", "F-2B" } }, { "amp.harvest-bass", { "Demeter", "VTBP-201S" } }, { "amp.six-curves", { "Avalon", "U5" } },
        { "amp.london-lead", { "Marshall", "1959 / 1987 Super Lead" } }, { "amp.london-breaker-45", { "Marshall", "1962 Bluesbreaker" } }, { "amp.london-eighteen", { "Marshall", "1974 18 W" } }, { "amp.split-lead", { "Marshall", "JCM800 2205 / 2210" } },
        { "drive.redwood", { "BOSS", "BD-2 Keeley Phat Mod" } }, { "delay.frost", { "Strymon", "TimeLine Ice" } }, { "reverb.cumulus", { "Strymon", "BigSky Cloud" } }, { "reverb.gated-burst", { "AMS", "RMX16 NonLin" } }, { "delay.oilcan", { "Tel-Ray", "Oil can echo" } }, { "delay.room", { "BOSS", "Reverb delay" } }, { "dynamics.pedal-voices", { "BOSS", "Comp (five types)" } }, { "modulation.studio-chorus", { {}, "Studio Chorus" } }, { "dynamics.multi-limiter", { "BOSS", "Multiband Limiter" } }, { "dynamics.mastering", { "BOSS", "Mastering FX" } }, { "drive.heavy-finish", { "BOSS", "Mastering FX (Metal)" } }, { "filter.eq-bass7", { "BOSS", "Seven-band EQ (bass)" } }, { "fuzz.workbench", { "BOSS", "Custom Fuzz" } },
        { "fuzz.loam", { "Electro-Harmonix", "Big Muff (Triangle)" } }, { "fuzz.heather", { "Electro-Harmonix", "Big Muff (Ram\'s Head)" } }, { "fuzz.marl", { "Electro-Harmonix", "Big Muff (version 3)" } }, { "fuzz.peat", { "Sovtek", "Big Muff (Russian)" } }, { "fuzz.tuff", { "Electro-Harmonix", "Big Muff (op-amp)" } },
        { "drive.slate", { "BOSS", "DS-1 Distortion (1978)" } }, { "drive.shale", { "BOSS", "DS-1 Distortion (1994)" } }, { "drive.basalt", { "BOSS", "DS-1 Distortion (modified)" } }, { "drive.monsoon", { "EarthQuaker", "Life Pedal V2" } }, { "drive.drizzle", { "EarthQuaker", "Life Pedal V2 (boost)" } },
        { "drive.cliff", { "Z.Vex", "Box of Rock" } }, { "drive.ridge", { "Z.Vex", "Super Hard On" } }, { "dynamics.tight-gate", { "Horizon", "Precision Drive (gate)" } },
        { "cab.weave-412m", { "Marshall", "4x12 G12M-25" } }, { "cab.weave-412e", { "Marshall", "4x12 G12M-20" } }, { "cab.weave-412h", { "Marshall", "4x12 G12H-30" } }, { "cab.chapel-212", { "Vox", "AC30 2x12 Blue" } }, { "cab.chapel-212g", { "Vox", "AC30 2x12 Greenback" } }, { "cab.cast-112", { "Custom", "1x12 EVM12L" } }, { "cab.cream-112", { "Custom", "1x12 G12M-65" } }, { "cab.map-412g", { "Custom", "4x12 Governor" } }, { "cab.map-412c", { "Custom", "4x12 C90" } }, { "cab.voice-four", { "Artist set", "Dave" } }, { "cab.voice-boxes", { "Artist set", "Jon" } }, { "cab.voice-five", { "Artist set", "Forrester" } }, { "cab.voice-six", { "Artist set", "Nolly" } }, { "filter.wah-deep", { "Vox", "V847 (modified)" } } };
    if (const auto it = said.find (i.id); it != said.end()) return it->second;
    if (! i.reference.empty())
    {
        auto t = text (i.reference).replace ("Boss ", "BOSS ").replace ("BOSS Tone", "Boss Tone").replace ("M9/M13 and Helix Legacy ", "Legacy ").replace ("FX Junkie pack / HX ", String()).replace ("Line 6 HX ", "Line 6 ").replace ("Line 6 Helix ", "Line 6 ").replace ("Darkglass Anagram ", "Darkglass ");
        // Cut the explanations, but never down to the maker alone.
        for (const char* stop : { "; ", " (", ", ", " / ", " with ", " and " }) if (const auto shorter = t.upToFirstOccurrenceOf (stop, false, false).trim(); shorter.containsChar (' ')) t = shorter;
        t = t.replace ("MESA/Boogie", "Mesa/Boogie").replace ("Mesa Boogie", "Mesa/Boogie").replace ("ZVEX ", "Z.Vex ");
        // Makers of more than one word, and what is enough of the name.
        static const std::pair<const char*, const char*> makers[] {
            { "Origin Effects", "Origin Effects" },
            { "FMR Audio", "FMR" },
            { "Voodoo Lab", "Voodoo Lab" }, { "Carl Martin", "Carl Martin" }, { "Tech 21", "Tech 21" }, { "Line 6", "Line 6" }, { "Way Huge", "Way Huge" }, { "Pete Cornish", "Pete Cornish" }, { "Aguilar Amplification", "Aguilar" }, { "Two Notes", "Two Notes" }, { "Dr. Z", "Dr. Z" },
            { "Audio Kitchen", "Audio Kitchen" }, { "Paul Cochrane", "Paul Cochrane" }, { "Third Man", "Third Man" }, { "EarthQuaker Devices", "EarthQuaker" }, { "Walrus Audio", "Walrus Audio" }, { "Chase Bliss", "Chase Bliss" }, { "Old Blood Noise Endeavors", "Old Blood Noise" }, { "Red Panda", "Red Panda" },
            { "Hologram Electronics", "Hologram" }, { "Montreal Assembly", "Montreal Assembly" }, { "Fairfield Circuitry", "Fairfield" }, { "Caroline Guitar Company", "Caroline" }, { "Death By Audio", "Death By Audio" }, { "Gamechanger Audio", "Gamechanger" }, { "Source Audio", "Source Audio" }, { "Cooper FX", "Cooper FX" },
            { "Bananana Effects", "Bananana" }, { "Hudson Electronics", "Hudson" }, { "Rainger FX", "Rainger FX" }, { "KMA Machines", "KMA" }, { "Champion Leccy", "Champion Leccy" }, { "Horizon Devices", "Horizon" }, { "Wounded Paw", "Wounded Paw" }, { "Real McCoy Custom", "Real McCoy" }, { "Tone King", "Tone King" },
            { "Divided by 13", "Divided by 13" }, { "Thomas Organ", "Thomas Organ" }, { "Dan Armstrong", "Dan Armstrong" }, { "Hughes & Kettner", "Hughes & Kettner" }, { "Pro Co", "Pro Co" }, { "Ben Adrian", "Ben Adrian" }, { "Pladask Elektrisk", "Pladask" }, { "Heil Sound", "Heil" }, { "Nembrini Audio", "Nembrini" }, { "Craig Anderton", "Craig Anderton" },
            { "Mad Professor", "Mad Professor" }, { "Crowther Audio", "Crowther" }, { "Greer Amps", "Greer" },
            { "Sola Sound", "Sola Sound" }, { "Roger Mayer", "Roger Mayer" }, { "Prescription Electronics", "Prescription" },
            { "Neo Instruments", "Neo Instruments" },
            { "Lightfoot Labs", "Lightfoot Labs" }, { "Valhalla DSP", "Valhalla" }, { "TC Electronic", "TC Electronic" }, { "Tasty Chips", "Tasty Chips" }, { "Drolo", "Drolo" } };
        // An amp that a modeller has made up is called by its name there.
        if (t.containsIgnoreCase ("original \"")) return { t.upToFirstOccurrenceOf (" original", false, true), t.fromFirstOccurrenceOf ("\"", false, false).upToFirstOccurrenceOf ("\"", false, false).trim() };
        // Two makers for one pedal: the first is enough.
        if (const int cut = t.indexOf (" / "); cut > 0 && ! t.startsWith ("BOSS ")) t = t.upToFirstOccurrenceOf (" ", false, false) + " " + t.substring (cut + 3).fromFirstOccurrenceOf (" ", false, false);
        for (const auto& [full, brief] : makers) if (t.startsWithIgnoreCase (String (full) + " ")) return { brief, t.substring (String (full).length() + 1) };
        if (t.startsWith ("BOSS "))
        {
            // The unit an effect comes from is not its name: "GT-1000 / GX-100 HARMONIST" is the Harmonist.
            const auto rest = [] (const String& from)
            {
                StringArray words; for (auto w : StringArray::fromTokens (from, " ", ""))
                {
                    const bool unit = (w.startsWith ("GT") || w.startsWith ("GX") || w.startsWith ("ME-")) && w.substring (2).containsOnly ("-0123456789B,;"); if (unit || w == "/" || w == "and" || w == "BOSS" || w.isEmpty()) continue;
                    if (w == w.toUpperCase() && ! w.containsChar ('/'))
                    {
                        const auto letters = w.initialSectionNotContaining ("0123456789"), number = w.substring (letters.length());   // HALL1 is Hall 1, X-OVERDRIVE is X-Overdrive, DS-1 stays
                        if (letters.length() > 3 && number.containsOnly ("0123456789") && ! letters.endsWithChar ('-'))
                        {
                            StringArray parts; for (const auto& p : StringArray::fromTokens (letters, "-", "")) parts.add (p.substring (0, 1) + p.substring (1).toLowerCase()); w = parts.joinIntoString ("-") + (number.isEmpty() ? String() : " " + number);
                        }
                        else if (w == "FAT" || w == "MID" || w == "OCT") w = w.substring (0, 1) + w.substring (1).toLowerCase();
                    }
                    words.add (w);
                }
                return words.joinIntoString (" ").trimCharactersAtEnd (",;");
            };
            auto model = rest (t); if (model.isEmpty()) model = rest (text (i.reference).upToFirstOccurrenceOf (";", false, false).upToFirstOccurrenceOf (" (", false, false));
            if (model.isNotEmpty()) return { "BOSS", model.substring (0, 1).toUpperCase() + model.substring (1) };
        }
        else return t.containsChar (' ') ? Name { t.upToFirstOccurrenceOf (" ", false, false), t.fromFirstOccurrenceOf (" ", false, false) } : Name { {}, t };
    }
    const auto first = text (sourceNames (i.id)).upToFirstOccurrenceOf ("|", false, false);
    if (first.startsWith ("HX ")) return { kOwnMaker, text (i.name) };
    if (first.isNotEmpty())
    {
        auto model = first.fromFirstOccurrenceOf (" ", false, false); if (model == model.toUpperCase() && ! model.containsAnyOf ("0123456789-")) model = model.substring (0, 1) + model.substring (1).toLowerCase();
        return { first.upToFirstOccurrenceOf (" ", false, false), model };
    }
    return { {}, text (i.name) };
}
String fullName (const mr::EffectInfo& i) { const auto n = nameOf (i); return n.maker.isEmpty() || n.model.startsWithIgnoreCase (n.maker + " ") ? n.model : n.maker + " " + n.model; }
String shortMaker (const String& m)
{
    static const std::map<String, String> brief { { "Electro-Harmonix", "EHX" }, { "Gallien-Krueger", "GK" }, { "Mesa/Boogie", "Mesa" }, { "EarthQuaker", "EQD" }, { "Montreal Assembly", "Montreal" }, { "Universal Audio", "UA" }, { "Champion Leccy", "Champion" }, { "Dallas-Arbiter", "Arbiter" }, { "Hughes & Kettner", "H&K" }, { "Third Man", "Third Man" }, { "Source Audio", "Source" }, { "Chase Bliss", "CBA" }, { "TC Electronic", "TC" }, { "Thomas Organ", "Thomas" }, { "Dan Armstrong", "Armstrong" } };
    const auto i = brief.find (m); return i == brief.end() ? m : i->second;
}
std::vector<SourceNames> sourcesOf (const mr::EffectInfo& info)
{
    std::vector<SourceNames> r; const auto n = nameOf (info); const auto own = SearchText::compact (fullName (info)), model = SearchText::compact (n.model); StringArray seen { own, model, SearchText::compact (text (info.reference)) };
    for (const auto& s : StringArray::fromTokens (text (sourceNames (info.id)), "|", ""))
    {
        const auto unit = s.upToFirstOccurrenceOf (" ", false, false), name = s.fromFirstOccurrenceOf (" ", false, false).trim(); const auto key = SearchText::compact (name); if (key.isEmpty() || seen.contains (key) || seen.contains (SearchText::compact (s))) continue; seen.add (key);
        auto at = std::find_if (r.begin(), r.end(), [&] (auto& x) { return x.unit == unit; }); if (at == r.end()) { r.push_back ({ unit, {} }); at = std::prev (r.end()); } at->names.add (name);
    }
    return r;
}
namespace
{
// The names it has on other units: they are searched, not shown.
String unitsOf (const mr::EffectInfo& i) { String s; for (const auto& u : sourcesOf (i)) s << (s.isEmpty() ? "" : "\n") << "On " << u.unit << ": " << u.names.joinIntoString (", "); return s; }
} // namespace
String yearOf (const mr::EffectInfo& i) { const auto* f = factOf (i.id); return f != nullptr ? text (f->year) : String(); }
String whatItIs (const mr::EffectInfo& i)
{
    const auto k = kindOf (i.id); const auto family = text (categories()[(size_t) k.category].name), kind = text (k.name), year = yearOf (i), dot = String::fromUTF8 (" \xc2\xb7 ");
    return family + (kind.isEmpty() || kind == "More" || kind == family ? String() : dot + kind) + (year.isEmpty() ? String() : dot + year);
}
String soundOf (const mr::EffectInfo& i) { const auto* f = factOf (i.id); return f != nullptr ? text (f->text) : i.reference.empty() ? text (i.note) : String(); }
String madeHow (const mr::EffectInfo& i) { return (i.reference.empty() || ownNameOf (i.id) != nullptr ? String ("Made for this app.") : text (methodName (i.method)) + " of the original.") + "\n" + text (i.note); }

// ==== picture of what a block does ==================================================
// Not at low priority: on a busy computer closing the window would have to wait for it.
Preview::Preview() : Thread ("preview") { startThread (Thread::Priority::normal); }
Preview::~Preview() { stopThread (-1); }

void Preview::request (const mr::EffectDef* d, std::vector<float> values)
{
    { const ScopedLock l (lock_); def_ = d; values_ = std::move (values); wanted_ = true; }
    notify();
}

Preview::Picture Preview::latest() const { const ScopedLock l (lock_); return picture_; }

void Preview::run()
{
    while (! threadShouldExit())
    {
        const mr::EffectDef* d = nullptr; std::vector<float> v;
        { const ScopedLock l (lock_); if (wanted_) { d = def_; v = values_; wanted_ = false; } }
        if (d == nullptr) { wait (-1); continue; }
        auto p = compute (*d, v);
        { const ScopedLock l (lock_); if (def_ == d) picture_ = std::move (p); }
        ++version;
        wait (60); // while a knob is being turned
    }
}

// Runs a private copy of the effect with a test signal, so the picture is the
// sound and not a drawing of what it should be.
Preview::Picture Preview::compute (const mr::EffectDef& d, const std::vector<float>& values) const
{
    Picture p; const auto f = theme::familyOf (d.info.id);
    if (f == "file" || d.info.id == "cab.file-loader") return p;
    p.kind = f == "delay" || f == "reverb" ? Kind::decay : (f == "drive" || f == "fuzz" || f == "amp" || f == "dynamics" || f == "pitch" ? Kind::wave : Kind::response);

    constexpr double fs = 48000.0; constexpr int block = 256;
    const auto fx = d.create(); if (fx == nullptr) return {};
    for (size_t i = 0; i < values.size(); ++i) fx->setParameter ((int) i, values[i]);
    fx->prepare (fs, block); fx->reset();
    std::vector<float> l, r;
    const auto play = [&] (int n, auto&& source)
    {
        l.resize ((size_t) n); for (int i = 0; i < n; ++i) l[(size_t) i] = source (i); r = l;
        for (int i = 0; i < n && ! threadShouldExit(); i += block) { mr::Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = jmin (block, n - i); fx->process (b); }
    };
    if (p.kind == Kind::wave)
    {
        // Two periods of a 120 Hz tone at -12 dBFS, after it has settled.
        constexpr int period = 400, total = period * 48;
        const auto tone = [] (int i) { return 0.25f * (float) std::sin (MathConstants<double>::twoPi * i / period); };
        play (total, tone);
        float top = 0.26f; for (int i = total - 2 * period; i < total; ++i) top = jmax (top, std::abs (l[(size_t) i]));
        for (int i = 0; i < 2 * period; i += 4) { p.y.push_back (l[(size_t) (total - 2 * period + i)] / top); p.dry.push_back (tone (i) / top); }
    }
    else if (p.kind == Kind::response)
    {
        play (4800, [] (int) { return 0.0f; });
        play (8192, [] (int i) { return i == 0 ? 0.05f : 0.0f; });
        for (int k = 0; k < 160 && ! threadShouldExit(); ++k)
        {
            const double w = MathConstants<double>::twoPi * 30.0 * std::pow (16000.0 / 30.0, k / 159.0) / fs, c = 2.0 * std::cos (w); double s1 = 0, s2 = 0;
            for (float x : l) { const double s0 = x + c * s1 - s2; s2 = s1; s1 = s0; }
            const double db = Decibels::gainToDecibels (std::sqrt (jmax (0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) / 0.05, -80.0);
            p.y.push_back ((float) jlimit (-1.0, 1.0, db / 24.0));
        }
        // The ear does not follow every tooth of a room's comb, and neither does the line.
        if (f == "cab") { const auto raw = p.y; const int n = (int) raw.size(); for (int i = 0; i < n; ++i) { float sum = 0.0f, all = 0.0f; for (int k = -5; k <= 5; ++k) if (isPositiveAndBelow (i + k, n)) { const float w = 6.0f - (float) std::abs (k); sum += w * raw[(size_t) (i + k)]; all += w; } p.y[(size_t) i] = sum / all; } }
    }
    else
    {
        // A short tone burst and two seconds of what follows.
        play (96000, [] (int i) { return i < 960 ? 0.4f * (float) std::sin (0.09 * i) : 0.0f; });
        for (int k = 0; k < 200; ++k) { float m = 0; for (int i = 0; i < 480; ++i) m = jmax (m, std::abs (l[(size_t) (k * 480 + i)]), std::abs (r[(size_t) (k * 480 + i)])); p.y.push_back (jlimit (0.0f, 1.0f, 1.0f + Decibels::gainToDecibels (m / 0.4f, -60.0f) / 60.0f)); }
    }
    return p;
}

// ==== the list ======================================================================
std::vector<EffectEntry> effectEntries (const mr::Registry& all, bool replacedToo)
{
    std::vector<EffectEntry> list;
    for (const auto& d : all.all())
    {
        if (! replacedToo && ! replacedBy (d->info.id).empty()) continue;
        const auto n = nameOf (d->info); const auto units = unitsOf (d->info); const auto k = kindOf (d->info.id); const auto kind = text (k.name);
        std::vector<SearchText> names { SearchText (n.maker + " " + n.model) };
        for (const auto& u : StringArray::fromTokens (text (sourceNames (d->info.id)), "|", "")) names.push_back (SearchText (u));
        if (n.maker == "Electro-Harmonix") names.push_back (SearchText ("EHX " + n.model));      // as its owners write it
        if (n.maker == kOwnMaker) names.push_back (SearchText ("yhk Original " + n.model));      // the name they had up to test15e
        // Devices that are not here by themselves but are asked for: what comes closest.
        static const std::map<std::string, const char*> near { { "drive.flint", "RAT White Face|RAT Small Box" }, { "drive.tansy", "TS10|TS9DX" }, { "pitch.treadle", "Bass Whammy" }, { "filter.env-touch", "MXR M82 Bass Envelope Filter" }, { "filter.bass-chorus", "EHX Bass Clone|Electro-Harmonix Bass Clone" }, { "dynamics.feedback-harmonics", "DigiTech FreqOut" }, { "dynamics.feedback-note", "DigiTech FreqOut" }, { "reverb.twin-reversal", "reverse reverb|\xec\x97\xad\xec\x9e\x94\xed\x96\xa5|\xeb\xa6\xac\xeb\xb2\x84\xec\x8a\xa4 \xeb\xa6\xac\xeb\xb2\x84\xeb\xb8\x8c" }, { "reverb.velvet-blur", "reverse reverb|\xec\x97\xad\xec\x9e\x94\xed\x96\xa5" }, { "reverb.rack-eight", "reverse reverb|\xec\x97\xad\xec\x9e\x94\xed\x96\xa5" }, { "reverb.back-bloom", "reverse reverb|\xec\x97\xad\xec\x9e\x94\xed\x96\xa5" }, { "reverb.vanish", "reverse reverb|\xec\x97\xad\xec\x9e\x94\xed\x96\xa5" }, { "reverb.two-skies", "reverse reverb|\xec\x97\xad\xec\x9e\x94\xed\x96\xa5" }, { "reverb.long-return", "reverse reverb|\xec\x97\xad\xec\x9e\x94\xed\x96\xa5" } };
        if (const auto i = near.find (d->info.id); i != near.end()) for (const auto& w : StringArray::fromTokens (String::fromUTF8 (i->second), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (text (searchNamesA (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (text (searchNamesB (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (text (searchNamesLanes (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesWhole (d->info.id)), "|", "")) names.push_back (SearchText (w));
        static const std::map<std::string, const char*> nearFuzz { { "fuzz.tempest", "Superfuzz|Super Fuzz|Shin-ei FY-6|FY6|Unicord Super Fuzz|Companion Super Fuzz" }, { "fuzz.hornet", "FY2|Shin-ei Companion Fuzz|Companion Fuzz" }, { "fuzz.rasp", "Fuzz Rite|Mosrite Fuzz Rite" }, { "fuzz.flock", "Foxx Fuzz|FTM|Foxx Octave Fuzz" }, { "fuzz.simmer", "HP1|Harmonic Percolator|Albini Fuzz" }, { "fuzz.tundra", "Wooly Mammoth|ZVEX Mastotron" }, { "fuzz.thresher", "Fender Blender Fuzz" }, { "fuzz.bramble", "Buzz Around|Burns Buzzaround" }, { "fuzz.moor", "EQD Hoof|Hoof Fuzz|EQD Cloven Hoof" }, { "fuzz.brine", "Swollen Pickle|Pickle Fuzz|WHE401" }, { "fuzz.rind", "Big Cheese|Lovetone Cheese Source" }, { "fuzz.tether", "Phase Locked Loop|Analog Harmonizer" }, { "fuzz.rocker", "Kay F1|Kay Fuzz" }, { "fuzz.merlin", "Dunlop Octavio|Octavio|JHOC1|JH-OC1" }, { "fuzz.kestrel", "Fulltone Octafuzz|Octafuzz|Fulltone Octa Fuzz" }, { "fuzz.ochre", "Fulltone 69|Fulltone 69 MkII|69 Fuzz" }, { "fuzz.triptych", "FZ5" }, { "fuzz.forge", "Tone Bender MK1|Sola Sound MKI|Zonk Machine" }, { "fuzz.bellows", "Tone Bender MK2|Sola Sound MKII|Tone Bender Professional" }, { "fuzz.tongs", "Tone Bender MK3|Sola Sound MKIII|Park Fuzz|Vox Tone Bender MKIII" }, { "fuzz.ebb", "Experience Fuzz|Experience Pedal" } };
        if (const auto i = nearFuzz.find (d->info.id); i != nearFuzz.end()) for (const auto& w : StringArray::fromTokens (i->second, "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesD (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesWamplerA (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesWamplerC (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesWamplerB (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesComp01A (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesKeeley (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesWantedRoom (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesPreamps02A (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesOctaveFilter (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesGain06 (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesComp01B (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesR02Comps (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesCompacts (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesF02Strymon (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesChaseBliss (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesVibes (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesWalrus (d->info.id)), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : StringArray::fromTokens (String::fromUTF8 (searchNamesR03 (d->info.id)), "|", "")) names.push_back (SearchText (w));
        // Short forms and the names of close relatives, for the filters, pitch effects and compressors of StartsIconE.cpp.
        static const std::map<std::string, const char*> shortE {
            { "fuzz.cellar", "Bluebox|M103|M-103|octave fuzz|블루박스|블루 박스|옥타브 퍼즈" },
            { "filter.env-duck", "EHX Dr Q|Dr. Q|DoctorQ|Nano Doctor Q|Dr Quack|닥터큐|닥터 큐|envelope filter" },
            { "filter.env-current", "FX25|FX-25|FX25B|DOD envelope filter|envelope filter" },
            { "filter.env-coil", "TW1|T-Wah|Touch Wah|AW-2|AW2|터치와우|터치 와우" },
            { "filter.env-chopped", "M120|MX-120|MXR Envelope Filter|envelope filter|엔벨로프 필터" },
            { "filter.env-tongue", "EHX Q-Tron|QTron|Q Tron|Q-Tron Plus|Micro Q-Tron|Nano Q-Tron|큐트론|envelope filter" },
            { "filter.env-course", "Lovetone|Meat ball|Behringer Meatball|미트볼|envelope filter" },
            { "filter.wah-shutter", "Morley Power Wah|PWA|PWB|Morley wah|몰리|몰리 와우|optical wah" },
            { "filter.wah-spring", "Morley Bad Horsie|BadHorsie|VAI-1|VAI-2|Steve Vai wah|배드홀시|배드 홀시|optical wah" },
            { "filter.eq-compact7", "GE7|GE 7|Graphic Equalizer|보스 이큐|7 band EQ|seven band EQ" },
            { "filter.eq-small6", "M109|M109S|MXR 6 band EQ|MXR Six Band EQ|six band EQ" },
            { "dynamics.ota-squash", "Ross Compressor|Ross Comp|로스 컴프레서|Analogman CompROSSor" },
            { "dynamics.buffered-sustain", "CS2|CS 2|BOSS Compressor Sustainer|보스 컴프레서" },
            { "dynamics.trimmed-squash", "Keeley Compressor|Keeley 2-Knob|Keeley C4|Ross Compressor|킬리 컴프레서|킬리" },
            { "dynamics.photo-tilt", "Diamond Comp|CPR1|Comp SL|다이아몬드 컴프레서|optical compressor" },
            { "dynamics.valve-lights", "EHX Black Finger|White Finger|블랙핑거|블랙 핑거|tube compressor" },
            { "dynamics.fet-parallel", "Cali 76|Cali76-CD|Origin Cali76|1176 pedal|칼리76|칼리 76" },
            { "pitch.low-switch", "EHX Octave Multiplexer|EHX Octaver|옥타브 멀티플렉서" },
            { "pitch.choir-stack", "EHX Micro POG|Nano POG|MicroPOG|POG|마이크로 포그|포그" },
            { "pitch.splice-box", "H949|H910|Eventide H910 Harmonizer|Harmonizer|하모나이저|이븐타이드" },
            { "pitch.lever-shifter", "PS5|Super Shifter|슈퍼 시프터" },
            { "pitch.four-hands", "PS6|Harmonist|BOSS harmonizer|하모니스트" },
            { "pitch.standing-air", "EHX Superego|Super Ego|EHX Freeze|sound retainer|슈퍼에고|프리즈" },
            { "pitch.nine-tapes", "EHX Mel9|Mel 9|Mellotron pedal|멜로트론|멜9" },
            { "pitch.ten-doors", "Pitch Factor|Eventide Pitch Factor|H9 pitch|MicroPitch|Crystals|HarPeggiator|피치팩터|피치 팩터" },
            { "modulation.walnut-ring", "MF102|Moogerfooger 102|MF-102|Moog ring mod|무거푸거|링 모듈레이터" },
            { "modulation.bell-machine", "EHX Ring Thing|EHX Frequency Analyzer|RingThing|링띵|링 모듈레이터" },
            { "modulation.bread-knife", "SL20|BOSS Slicer|SL-2|SL2|슬라이서" },
            { "filter.eq-gyrator10", "M108|M108S|MXR 10 band EQ|MXR Ten Band EQ|10밴드 이큐" },
        };
        if (const auto i = shortE.find (d->info.id); i != shortE.end()) for (const auto& w : StringArray::fromTokens (String::fromUTF8 (i->second), "|", "")) names.push_back (SearchText (w));
        // Short forms and close relatives, for the echoes and reverbs of StartsIconF.cpp.
        static const std::map<std::string, const char*> shortF {
            { "delay.valveslide", "DL4 Tube Echo" }, { "delay.slide", "DL4 Tape Echo" }, { "delay.quadloop", "DL4 Multi-Head" }, { "delay.sweep", "DL4 Sweep Echo" }, { "delay.dusk", "DL4 Analog Echo|Way Huge Aqua-Puss|Aqua Puss|AquaPuss|아쿠아 퍼스|아쿠아퍼스" }, { "delay.longbucket", "DL4 Analog Echo with Mod" }, { "delay.converter", "DL4 Lo Res Delay" },
            { "delay.courtesy", "DL4 Dynamic Delay" }, { "delay.rewind", "DL4 Reverse" }, { "delay.volley", "DL4 Ping Pong" }, { "delay.swelltape", "DL4 Auto-Volume Echo" }, { "delay.twin", "DL4 Stereo Delays" },
            { "delay.sixteen-ways", "DL-4|Line6 DL4|DL4 MkII|Delay Modeler|green delay|loop sampler|디엘포|디엘4" },
            { "delay.clock-tower", "Time Line|TimeLine|Strymon delay|TimeLine Ice|dTape|dBucket|Strymon TimeLine MX|타임라인|스트라이몬 딜레이" },
            { "reverb.weather-map", "Big Sky|BigSky|BigSky MX|Strymon reverb|BigSky Cloud|Cloud reverb|Shimmer reverb|Magneto|Chorale|빅스카이|스트라이몬 리버브" },
            { "delay.button-loop", "Copycat|Copy Cat|WEM Copicat|Watkins Copycat|Wem|카피캣|코피캣" },
            { "delay.six-chains", "M118|MXR 118|MXR Analog Delay|green MXR delay|MXR delay|아날로그 딜레이" },
            { "delay.rose-bucket", "AD9|Ibanez Analog Delay|Maxon AD-9|Maxon AD9 Pro|Ibanez delay|아날로그 딜레이" },
            { "delay.eight-buckets", "AD999|AD-999 Pro|AD999X|Maxon delay|맥슨 딜레이|아날로그 딜레이" },
            { "delay.walnut-bucket", "Moogerfooger|MF104|MF-104|MF-104Z|MF-104M|Moog delay|무거푸거|무그 딜레이" },
            { "delay.elastic-bucket", "Rubber Neck|DigiTech Rubberneck|DOD delay|러버넥" },
            { "delay.smeared-repeats", "SMMH|SMMWH|SMM w/ Hazarai|Stereo Memory Man|EHX Hazarai|Memory Man digital|하자라이|메모리맨" },
            { "delay.swept-clock", "PCM42|PCM-42|Lexicon delay|렉시콘 딜레이" },
            { "delay.eight-modes", "DD7|DD-5|DD5|DD-6|DD6|디디세븐" },
            { "delay.ten-dials", "Time Factor|Eventide delay|Eventide H9|타임팩터|이븐타이드 딜레이" },
            { "delay.two-engines", "Echo System|Empress delay|에코시스템|엠프레스" },
            { "reverb.one-knob", "EHX Holy Grail|HolyGrail|Holy Grail Nano|Holier Grail|Holiest Grail|Flerb|홀리그레일|홀리 그레일" },
            { "reverb.slider-hall", "Lex 224|224X|224XL|224-X|Lexicon Hall|Concert Hall|렉시콘 224|렉시콘 홀" },
            { "reverb.wandering-hall", "480|480-L|Lex 480|LARC|Lexicon Hall|960L|Random Hall|렉시콘 480" },
            { "reverb.matrix-chamber", "PCM70|PCM-70|PCM 80|PCM80|PCM 60|Lexicon Hall|Tiled Room|렉시콘 피씨엠" },
            { "reverb.hung-steel", "EMT140|EMT-140|EMT plate|plate 140|Abbey Road plate|studio plate|이엠티 플레이트|이엠티" },
            { "reverb.lever-room", "EMT250|EMT-250|EMT 244|EMT 245|EMT 251|R2D2|이엠티 250" },
            { "reverb.preset-ninety", "SPX-90|SPX 90|SPX90II|SPX|Symphonic|야마하 SPX" },
            { "reverb.ninety-nine", "Midiverb 2|Midiverb|MidiVerb II|MV2|Alesis Bloom|Bloom|미디버브" },
            { "reverb.four-in-a-row", "Quadraverb GT|Quadraverb Plus|Quadraverb 2|Quadra Verb|쿼드라버브" },
            { "reverb.pocket-hall", "RV2|BOSS Digital Reverb|BOSS reverb|RV-3|RV3|보스 리버브" },
            { "reverb.swaying-hall", "RV5|RV-6|RV6|BOSS Digital Reverb|BOSS reverb|Modulate|보스 리버브" },
            { "reverb.dozen-spaces", "Space pedal|Eventide reverb|Eventide H9|ModEchoVerb|MangledVerb|Mangledverb|Blackhole|이븐타이드 스페이스" },
            { "reverb.clear-evening", "Blue Sky|BlueSky V2|Strymon reverb|블루스카이" },
        };
        if (const auto i = shortF.find (d->info.id); i != shortF.end()) for (const auto& w : StringArray::fromTokens (String::fromUTF8 (i->second), "|", "")) names.push_back (SearchText (w));
        for (const auto& w : reverse::words (d->info.id)) names.push_back (SearchText (w));
        for (const auto& s : { text (d->info.reference), text (d->info.name), String (d->info.id).replaceCharacter ('.', ' '), kind + " " + categories()[(size_t) k.category].name }) names.push_back (SearchText (s));
        list.push_back ({ d.get(), n.maker, n.model, units, std::move (names), kind, k.category, k.order, popularity (d->info.id), d->info.reference.empty() || String (d->info.reference).startsWith ("Line 6") || String (d->info.reference).startsWith ("Darkglass Anagram") || String (d->info.reference).startsWith ("BOSS G") || String (d->info.reference).startsWith ("BOSS ME") || String (d->info.reference).startsWith ("BOSS original") || d->info.id.find ("cab.plain") == 0 });
    }
    std::stable_sort (list.begin(), list.end(), [] (const EffectEntry& a, const EffectEntry& b) { if (a.category != b.category) return a.category < b.category; if (a.order != b.order) return a.order < b.order; if (a.fromUnit != b.fromUnit) return b.fromUnit; const int m = a.maker.compareIgnoreCase (b.maker); return m != 0 ? m < 0 : a.model.compareNatural (b.model) < 0; });
    return list;
}

// ==== grid ========================================================================
GridView::GridView (RigEditor& o) : owner_ (o) { setWantsKeyboardFocus (true); setTitle ("Rig"); }

bool GridView::rowUsed (int row) const
{
    const auto& s = owner_.state;
    if (s.rows[(size_t) row].source != mr::RowSource::none) return true;
    for (const auto& b : s.blocks) if (b.cell.row == row) return true;
    for (const auto& l : s.links) if (l.toRow == row) return true;
    return false;
}

int GridView::neededHeight() const
{
    int used = 0; for (int r = 0; r < mr::kRows; ++r) used += rowUsed (r) ? 1 : 0;
    return showAll_ ? 6 * 78 : used * (owner_.getHeight() >= 800 ? 130 : 108) + (used < mr::kRows ? 40 : 0);
}

void GridView::arrange()
{
    // The rig grows with what is on it: nine columns first, narrower ones when there are more,
    // and when they would get too narrow it scrolls.
    int last = -1; for (const auto& b : owner_.state.blocks) last = jmax (last, b.cell.column); for (const auto& l : owner_.state.links) last = jmax (last, l.boundary - 1);
    columns_ = jlimit (9, mr::kColumns, last + 2); const float room = (float) getWidth() - head_ - 20.0f;
    cellW_ = jlimit (86.0f, 124.0f, room / (float) columns_); columns_ = jlimit (columns_, mr::kColumns, (int) (room / cellW_)); scrollMost_ = jmax (0.0f, cellW_ * (float) columns_ - room); scroll_ = jlimit (0.0f, scrollMost_, scroll_);
    float weight = 0.0f; std::array<float, mr::kRows> w {}; bool spare = false;
    for (int r = 0; r < mr::kRows; ++r)
    {
        w[(size_t) r] = showAll_ || rowUsed (r) ? 1.0f : (spare ? 0.0f : 0.37f); // one free row to start from, or to drag something to
        if (! rowUsed (r)) spare = true;
        weight += w[(size_t) r];
    }
    const float unit = jmin (138.0f, (float) getHeight() / jmax (1.0f, weight));
    float y = 0.0f;
    for (size_t r = 0; r < mr::kRows; ++r) { rowY_[r] = y; rowH_[r] = unit * w[r]; y += rowH_[r]; }
}

Rectangle<float> GridView::cellArea (mr::Cell c) const { return { boundaryX (c.column), rowY_[(size_t) c.row], cellW_, rowH_[(size_t) c.row] }; }
mr::Cell GridView::cellAt (Point<float> p) const
{
    for (int r = 0; r < mr::kRows; ++r)
        if (p.y >= rowY_[(size_t) r] && p.y < rowY_[(size_t) r] + rowH_[(size_t) r])
            if (const int c = (int) std::floor ((p.x - head_ + scroll_) / cellW_); p.x >= head_ && c < columns_) return { r, c };
    return { -1, -1 };
}
GridView::Hook GridView::hookAt (Point<float> p) const
{
    for (int r = 0; r < mr::kRows; ++r)
        if (rowUsed (r) && std::abs (p.y - midY (r)) < 11.0f)
        {
            const int b = roundToInt ((p.x - head_ + scroll_) / cellW_);
            if (p.x > head_ - 3.0f && p.x < endX() - 9.0f && b >= 0 && b <= columns_ && std::abs (p.x - boundaryX (b)) < 7.0f) return { b, r };
        }
    return {};
}
Rectangle<float> GridView::linkTag (int index) const
{
    const auto& l = owner_.state.links[(size_t) index];
    const float y0 = midY (l.fromRow), y1 = midY (l.toRow);
    // In the gap next to the row the link leaves, where no tile can hide it.
    const float y = l.toRow > l.fromRow ? rowY_[(size_t) l.fromRow] + rowH_[(size_t) l.fromRow] : rowY_[(size_t) l.fromRow];
    int same = 0;
    for (int i = 0; i < index; ++i) if (owner_.state.links[(size_t) i].boundary == l.boundary) ++same;
    return Rectangle<float> (66.0f, 16.0f).withCentre ({ boundaryX (l.boundary) + (float) same * 14.0f, jlimit (jmin (y0, y1), jmax (y0, y1), y) });
}
int GridView::linkAt (Point<float> p) const
{
    for (int i = (int) owner_.state.links.size(); --i >= 0;) if (linkTag (i).expanded (2.0f, 4.0f).contains (p)) return i;
    return -1;
}

// ---- taking hold of the routing
Point<float> GridView::handle (const mr::Link& l, bool start) const
{
    const float down = l.toRow > l.fromRow ? 1.0f : -1.0f; return { boundaryX (l.boundary), start ? midY (l.fromRow) + 20.0f * down : midY (l.toRow) - 20.0f * down };
}
int GridView::rowAt (float y) const { for (int r = 0; r < mr::kRows; ++r) if (rowH_[(size_t) r] > 1.0f && y >= rowY_[(size_t) r] && y < rowY_[(size_t) r] + rowH_[(size_t) r]) return r; return -1; }
int GridView::gapAt (float y) const { int to = 0; for (int r = 0; r < mr::kRows; ++r) if (rowH_[(size_t) r] > 1.0f && r != held_.row && y > midY (r)) ++to; return jmin (to, mr::kRows - 1); }
int GridView::endOf (int row) const { int end = 0; for (const auto& b : owner_.state.blocks) if (b.cell.row == row) end = jmax (end, b.cell.column + 1); for (const auto& l : owner_.state.links) if (l.toRow == row) end = jmax (end, l.boundary); return end; }
GridView::Held GridView::gripAt (Point<float> p) const
{
    const int row = rowAt (p.y); const auto& links = owner_.state.links;
    if (p.x < head_ - 18.0f) return row >= 0 ? Held { Grip::row, row, {} } : Held();
    if (row >= 0 && rowUsed (row) && std::abs (p.y - midY (row)) < 14.0f)
    {
        if (p.x < head_ - 2.0f) return { scroll_ > 1.0f ? Grip::more : Grip::input, row, {} };
        if (p.x > endX() - 9.0f) return { scroll_ < scrollMost_ - 1.0f ? Grip::more : Grip::output, row, {} };
    }
    if (p.x < head_) return {};
    for (int i = (int) links.size(); --i >= 0;) for (const bool start : { true, false }) if (handle (links[(size_t) i], start).getDistanceFrom (p) < 9.0f) return { start ? Grip::start : Grip::end, links[(size_t) i].fromRow, links[(size_t) i] };
    if (const int i = linkAt (p); i >= 0) return { Grip::line, links[(size_t) i].fromRow, links[(size_t) i] };
    for (int i = (int) links.size(); --i >= 0;)
    {
        const auto& l = links[(size_t) i]; const float a = midY (l.fromRow), b = midY (l.toRow); if (std::abs (p.x - boundaryX (l.boundary)) < 5.0f && p.y > jmin (a, b) + 12.0f && p.y < jmax (a, b) - 12.0f) return { Grip::line, l.fromRow, l };
    }
    return {};
}
mr::Link GridView::goalOf (Point<float> p) const
{
    auto l = held_.link; l.boundary = boundaryAt (p.x); const int row = rowAt (p.y);
    // Pulled off the rig, or put back on the row it comes from: it goes.
    if (! getLocalBounds().toFloat().expanded (24.0f).contains (p)) { l.toRow = l.fromRow; return l; }
    if (row >= 0) { if (held_.grip == Grip::start) l.fromRow = row; else if (held_.grip == Grip::end) l.toRow = row; }
    return l;
}
void GridView::giveOutput (mr::Engine& x, int row, int& steps) const
{
    const auto& s = x.state(); auto r = s.rows[(size_t) row]; if (r.sink != mr::RowSink::none || std::any_of (s.links.begin(), s.links.end(), [row] (const mr::Link& l) { return l.fromRow == row; })) return;
    r.sink = mr::RowSink::main; x.setRow (row, r); ++steps;
}
void GridView::dropGrip (const MouseEvent& e)
{
    const auto was = std::exchange (held_, {}); const auto p = e.position; const int row = rowAt (p.y);
    if (was.grip == Grip::more) { const float page = cellW_ * 6.0f; scroll_ = jlimit (0.0f, scrollMost_, scroll_ + (e.getMouseDownX() > getWidth() / 2 ? page : -page)); return; }
    if ((float) e.getDistanceFromDragStart() < device::Turn::kDead)
    {
        if (was.grip == Grip::row || was.grip == Grip::input || was.grip == Grip::output) headMenu (was.row);
        return;
    }
    if (was.grip == Grip::row)
    {
        held_ = was; const int to = gapAt (p.y); held_ = {}; if (to != was.row) { cards_.clear(); owner_.rig.edit ([&] (mr::Engine& x) { x.moveRow (was.row, to); }); }
        owner_.select ({}); owner_.refresh(); return;
    }
    if (was.grip == Grip::input || was.grip == Grip::output)
    {
        if (row < 0 || row == was.row) return;
        const int at = endOf (was.row); const bool out = was.grip == Grip::output;
        owner_.rig.edit ([&] (mr::Engine& x)
        {
            int steps = 0; const auto revision = x.revision(); const auto step = [&] { if (x.revision() != revision) ++steps; };
            auto mine = x.state().rows[(size_t) was.row], other = x.state().rows[(size_t) row];
            if (! out)
            {
                // The two rows change their inputs. A row that was empty gets an output as well.
                std::swap (mine.source, other.source); std::swap (mine.inputDb, other.inputDb); x.setRow (was.row, mine); step(); x.setRow (row, other); ++steps; giveOutput (x, row, steps);
            }
            else
            {
                // Behind its last effect the row flows into the other one, and that one goes to the output.
                mr::Link l; l.boundary = at; l.fromRow = was.row; l.toRow = row; if (! x.setLink (l)) return; ++steps;
                if (mine.sink != mr::RowSink::none) { mine.sink = mr::RowSink::none; x.setRow (was.row, mine); ++steps; } giveOutput (x, row, steps);
            }
            if (steps > 1) x.joinSteps (steps);
        });
        owner_.refresh(); return;
    }
    // A split goes to another place, to another row, or away.
    held_ = was; const auto l = goalOf (p); held_ = {}; const auto old = was.link; if (l == old) return;
    const bool gone = l.fromRow == l.toRow;
    owner_.rig.edit ([&] (mr::Engine& x)
    {
        int steps = 1; if (gone) x.removeLink (old.boundary, old.fromRow, old.toRow); else if (! x.moveLink (old, l.boundary, l.fromRow, l.toRow)) return;
        // Whoever has lost the way out by this gets one.
        giveOutput (x, old.fromRow, steps); if (! gone) giveOutput (x, l.toRow, steps); if (steps > 1) x.joinSteps (steps);
    });
    Selection s; if (! gone) { s.kind = Selection::Kind::link; s.boundary = l.boundary; s.from = l.fromRow; s.to = l.toRow; } owner_.refresh(); owner_.select (s);
    if (gone) owner_.message ("Split removed", "Undo", [&o = owner_] { o.undo(); });
}
void GridView::showGoal (Graphics& g) const
{
    const auto band = [&] (int row) { if (row >= 0) theme::ring (g, { head_ - 14.0f, rowY_[(size_t) row] + 3.0f, (float) getWidth() - head_ + 12.0f, rowH_[(size_t) row] - 6.0f }, theme::cardRadius, theme::accent.withAlpha (0.7f), 1.5f); };
    const auto dot = [&] (Point<float> c, float d) { g.fillEllipse (Rectangle<float> (d, d).withCentre (c)); }; const int row = rowAt (mouse_.y); g.setColour (theme::accent);
    if (held_.grip == Grip::row)
    {
        const int to = gapAt (mouse_.y); float y = 0.0f; int n = 0; for (int r = 0; r < mr::kRows; ++r) if (rowH_[(size_t) r] > 1.0f && r != held_.row) { if (n++ == to) break; y = rowY_[(size_t) r] + rowH_[(size_t) r]; }
        if (to != held_.row) g.fillRoundedRectangle (0.0f, y - 1.5f, (float) getWidth(), 3.0f, 1.5f);
        const auto a = Rectangle<float> (head_ + 8.0f, 32.0f).withCentre ({ jmax (mouse_.x, head_ * 0.5f + 4.0f), mouse_.y }); const auto source = owner_.state.rows[(size_t) held_.row].source; g.setColour (theme::lifted); g.fillRoundedRectangle (a, 16.0f); theme::write (g, source == mr::RowSource::none ? "Row " + String (held_.row + 1) : sourceName (source), a, theme::bodyStrong(), theme::ink, Justification::centred);
    }
    else if (held_.grip == Grip::input || held_.grip == Grip::output)
    {
        const bool out = held_.grip == Grip::output; const Point<float> from (out ? boundaryX (endOf (held_.row)) : head_ - 9.0f, midY (held_.row)); if (row != held_.row) band (row);
        g.setColour (theme::accent); const Point<float> to (out ? from.x : mouse_.x, mouse_.y); g.drawLine ({ from, to }, 2.5f); dot (from, 8.0f); dot (to, 12.0f);
    }
    else
    {
        const auto l = goalOf (mouse_); const float x = boundaryX (l.boundary);
        if (l.fromRow == l.toRow) { theme::write (g, "Let go to remove", Rectangle<float> (130.0f, 20.0f).withCentre (mouse_.translated (0.0f, -20.0f)), theme::caption(), theme::ink, Justification::centred); g.setColour (theme::alarm); dot (mouse_, 12.0f); return; }
        g.drawLine (x, midY (l.fromRow), x, midY (l.toRow), 3.0f); dot (handle (l, true), 10.0f); dot (handle (l, false), 10.0f); if (held_.grip != Grip::line) band (row);
    }
}
void GridView::reveal (int column)
{
    if (scrollMost_ <= 0.0f || column < 0) return; const float room = (float) getWidth() - head_ - 20.0f, x = cellW_ * (float) column;
    scroll_ = jlimit (0.0f, scrollMost_, x < scroll_ ? x : x + cellW_ > scroll_ + room ? x + cellW_ - room : scroll_); repaint();
}
void GridView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (const auto c = cellAt (e.position); c.row >= 0 && mixArea (c).contains (e.position) && std::abs (w.deltaY) > 0.0f)
    {
        const auto* b = owner_.blockAt (c); owner_.setMixOf (b->id, jlimit (0.0f, 1.0f, owner_.mixOf (*b) + (w.deltaY > 0.0f ? 0.02f : -0.02f) * (e.mods.isShiftDown() ? 0.1f : 1.0f))); repaint(); return;
    }
    if (scrollMost_ <= 0.0f) { Component::mouseWheelMove (e, w); return; }
    scroll_ = jlimit (0.0f, scrollMost_, scroll_ - (std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * 260.0f); repaint();
}

GridView::Card& GridView::cardOf (const mr::BlockState& b)
{
    auto at = cards_.find (b.id); if (at != cards_.end()) return at->second; auto& c = cards_[b.id]; c.row = b.cell.row; c.x.snap ((float) b.cell.column);
    c.lift.stiffness = 360.0f; c.lift.damping = 17.0f; c.lift.value = theme::still ? 0.0f : -1.6f; return c;      // arrives small and springs up
}

void GridView::tick (bool light, bool sounds)
{
    // What the hand moves is drawn as a whole and at once; the rest only where it has changed.
    advance (light, sounds); if (busy()) repaint();
}
void GridView::advance (bool light, bool sounds)
{
    const double clock = Time::getMillisecondCounterHiRes(); const float dt = (float) jlimit (0.0, 0.05, (clock - last_) / 1000.0); last_ = clock; const auto& s = owner_.state; const auto& meters = owner_.rig.meters(); const auto ask = [this] (Rectangle<float> r) { repaint (r.getSmallestIntegerContainer()); };
    // Something is held at the edge of a long row: it moves on by itself.
    if (busy() && scrollMost_ > 0.0f && mouse_.y > 0.0f && mouse_.y < (float) getHeight())
        if (const float push = mouse_.x > (float) getWidth() - 36.0f ? 1.0f : mouse_.x > head_ && mouse_.x < head_ + 30.0f ? -1.0f : 0.0f; push != 0.0f) { scroll_ = jlimit (0.0f, scrollMost_, scroll_ + push * 520.0f * dt); if (carried_) aim (mouse_); }
    std::erase_if (cards_, [&] (const auto& x) { return owner_.block (x.first) == nullptr; });
    const int gap = carried_ && drop_.row >= 0 && dropSide_ != 0 ? drop_.column + (dropSide_ > 0 ? 1 : 0) : -1;
    for (const auto& b : s.blocks)
    {
        auto& c = cardOf (b); const auto t = tileArea (b.cell); if (t.getHeight() < 8.0f) continue; if (c.row != b.cell.row) { c.row = b.cell.row; c.x.snap ((float) b.cell.column); repaint(); }
        // The row parts at the gap while a block is held over it.
        const float lean = gap < 0 || b.cell.row != drop_.row || b.id == dragging_ ? 0.0f : b.cell.column >= gap ? 0.14f : -0.14f; c.x.target = (float) b.cell.column + lean; c.lift.target = hoverCell_ == b.cell || dragging_ == b.id ? 1.0f : 0.0f;
        if (c.x.moving()) { c.x.step (dt); ask ({ 0.0f, t.getY() - 8.0f, (float) getWidth(), t.getHeight() + 16.0f }); } if (c.lift.moving()) { c.lift.step (dt); ask (t.expanded (8.0f)); }
        const auto* d = owner_.def (b.effectId); if (d == nullptr || b.values.size() < d->info.params.size()) continue;
        const bool hears = light && sounds && b.enabled; const auto& m = meters.grid[(size_t) b.cell.row]; float extra = std::numeric_limits<float>::quiet_NaN();
        // How hard it presses, for everything that has a compressor or a gate in it. Which effects those are is asked once.
        static std::map<std::string, int> asked; auto& which = asked.try_emplace (b.effectId, -2).first->second;
        if (sounds && b.enabled && which != -1) extra = owner_.rig.edit ([&] (mr::Engine& e) { const auto* fx = e.effectFor (b.id); if (fx == nullptr) return std::numeric_limits<float>::quiet_NaN(); if (which == -2) which = device::pressOf (*fx); return which < 0 ? std::numeric_limits<float>::quiet_NaN() : fx->readout (which); });
        if (const float now = std::isnan (extra) ? 0.0f : std::round (device::pressPart (extra) * 32.0f) / 32.0f; now != c.pressed) { c.pressed = now; ask (t.expanded (1.0f)); } if (! hears) extra = std::numeric_limits<float>::quiet_NaN();
        c.light.step (dt, d->info, b.values.data(), hears ? m[(size_t) b.cell.column].load() : 0.0f, hears ? m[(size_t) b.cell.column + 1].load() : 0.0f, extra);
        if (const int now = roundToInt (c.light.lamps[0].power * (owner_.pace() == Effort::Pace::full ? 64.0f : 24.0f)); now != c.shown) { c.shown = now; if (b.enabled && ! theme::contrast) ask (t.expanded (1.0f)); }
    }
    // The way of the signal, in twenty-four steps of brightness.
    for (int r = 0; r < mr::kRows; ++r) for (int b = 0; b <= mr::kColumns; ++b)
    {
        const float v = sounds ? jlimit (0.0f, 1.0f, 1.0f + Decibels::gainToDecibels (meters.grid[(size_t) r][(size_t) b].load(), -54.0f) / 54.0f) : 0.0f; auto& was = wires_[(size_t) r][(size_t) b]; const int now = v > 0.02f ? 1 + roundToInt (v * 24.0f) : 0; if (now == was) continue; was = now; levels_[(size_t) r][(size_t) b] = now == 0 ? 0.0f : (float) (now - 1) / 24.0f;
        if (rowH_[(size_t) r] < 1.0f) continue; const float y = midY (r) - 3.0f; if (b == 0) ask ({ head_ - 18.0f, y - 5.0f, 24.0f, 16.0f }); if (b == mr::kColumns) ask ({ jmin (endX() - 9.0f, boundaryX (columns_)), y - 5.0f, (float) getWidth(), 16.0f });
        if (b < columns_) { if (owner_.blockAt ({ r, b }) != nullptr) { ask ({ boundaryX (b) - 1.0f, y, 7.0f, 6.0f }); ask ({ boundaryX (b + 1) - 6.0f, y, 7.0f, 6.0f }); } else ask ({ boundaryX (b), y, cellW_, 6.0f }); }
        for (const auto& l : s.links) if (l.fromRow == r && l.boundary == b) { const float a = midY (l.fromRow), z = midY (l.toRow); ask ({ boundaryX (b) - 3.0f, jmin (a, z), 6.0f, std::abs (z - a) }); }
    }
}

// One card per effect, the same for all: who it is, how it looks, its leading value in dots and on a scale,
// and the light of its kind, which answers what is played (device/Reaction.h).
void GridView::paintTile (Graphics& g, const mr::BlockState& b, Rectangle<float> t, bool chosen, float a, bool still)
{
    const auto* d = owner_.def (b.effectId); auto& c = cardOf (b); const auto shape = theme::smooth (t, jmin (20.0f, t.getHeight() * 0.20f));
    g.setColour (theme::ground.withAlpha (a)); g.fillPath (shape); g.setColour (Colours::white.withAlpha ((chosen ? 0.13f : hoverCell_ == b.cell ? 0.12f : 0.08f) * a)); g.fillPath (shape);
    if (d != nullptr && b.enabled) { Graphics::ScopedSaveState s (g); g.reduceClipRegion (shape); device::shine (g, { t.getCentreX(), t.getY() + t.getHeight() * 0.52f }, jmax (t.getWidth(), t.getHeight()) * 0.60f, device::Reaction::readsOf (d->info).hue, c.light, chosen ? 0.44f : 0.32f, a, true); }
    // What a compressor takes away lights the marks of its scale from the right, as on its meter; in a low row a line at its foot.
    if (d != nullptr && c.pressed > 0.02f && owner_.notices().of (b.id) == nullptr)
    {
        const bool room = t.getHeight() > 60.0f; const auto scale = scaleArea (b, t); const int marks = marksOn (scale); const float w = t.getWidth() - 16.0f, end = (float) (marks - 1); g.setColour (light::colour (device::Reaction::readsOf (d->info).hue, 0.86f).withMultipliedAlpha (a));
        if (! room) g.fillRoundedRectangle (t.getRight() - 8.0f - w * c.pressed, t.getBottom() - 4.0f, w * c.pressed, 2.0f, 1.0f);
        else if (relevance::leading (d->info, b.values) >= 0) for (int i = 0; i < marks; ++i) if ((end - (float) i) / end <= c.pressed) g.fillRect (scale.getX() + (scale.getWidth() - 1.2f) * (float) i / end - 0.7f, scale.getY(), 2.6f, scale.getHeight());
    }
    if (! still) { paintFace (g, b, t, chosen, a); return; }
    // At rest its lettering is a picture that lies on whole points of the screen: the words cost far more than the light.
    const float scale = jlimit (0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor()); const auto* top = getTopLevelComponent(); const auto from = top->getLocalPoint (this, t.expanded (2.0f).getTopLeft()) * scale; const Point<float> whole (std::floor (from.x), std::floor (from.y)), part = from - whole;
    const int lead = d != nullptr ? relevance::leading (d->info, b.values) : -1; const Card::Key key { d, b.enabled, chosen, theme::contrast, isPositiveAndBelow (lead, (int) b.values.size()) ? b.values[(size_t) lead] : 0.0f, t.getWidth(), t.getHeight(), part.x, part.y, scale, owner_.mixOf (b), b.pinned, hoverCell_ == b.cell && Notices::button (t).contains (mouse_), owner_.faultOf (b.id) };
    if (c.face.isNull() || ! (key == c.key))
    {
        c.key = key; c.face = Image (Image::ARGB, (int) std::ceil ((t.getWidth() + 4.0f) * scale) + 2, (int) std::ceil ((t.getHeight() + 4.0f) * scale) + 2, true); Graphics f (c.face);
        f.addTransform (AffineTransform::translation (2.0f - t.getX(), 2.0f - t.getY()).scaled (scale).translated (part)); paintFace (f, b, t, chosen, a);
    }
    const auto at = getLocalPoint (top, whole / scale); g.setOpacity (1.0f); g.drawImageTransformed (c.face, AffineTransform::scale (1.0f / scale).translated (at));
}
// The scale at the foot of a card. Under it lies the Mix of a delay or a reverb.
Rectangle<float> GridView::scaleArea (const mr::BlockState& b, Rectangle<float> t) const
{
    const bool tall = t.getHeight() > kTall; const float h = tall ? 9.0f : 7.0f, side = tall ? 12.0f : 9.0f, foot = (tall ? 11.0f : 7.0f) + (owner_.mixOf (b) >= 0.0f && ! mixArea (b.cell).isEmpty() ? 7.0f : 0.0f);
    return { t.getX() + side, t.getBottom() - foot - h, t.getWidth() - 2.0f * side, h };
}
// The name as a player says it: the whole one if it fits, else the code it begins with (BD-2, TS808), else as many of its words as fit.
String GridView::spoken (const String& model, const Font& f, float width)
{
    const auto fits = [&] (const String& s) { return GlyphArrangement::getStringWidth (f, s) * 0.80f <= width; }; if (fits (model)) return model;
    auto s = model.upToFirstOccurrenceOf (" (", false, false).upToFirstOccurrenceOf (",", false, false).upToFirstOccurrenceOf (" / ", false, false).trim(); if (fits (s)) return s;
    auto words = StringArray::fromTokens (s, " ", ""); const auto code = [&] (const String& w) { return w.length() > 2 && w.containsAnyOf ("0123456789") && w.containsAnyOf ("ABCDEFGHIJKLMNOPQRSTUVWXYZ") && fits (w); }; if (code (words[0])) return words[0];
    auto fewer = words; while (fewer.size() > 1) { fewer.remove (fewer.size() - 1); s = fewer.joinIntoString (" "); if (fewer.size() > 1 && fits (s)) return s; } if (s.length() < 4) for (const auto& w : words) if (code (w)) return w; return s;
}
// One name, the device in the middle, its leading value in dots and on a scale. In a low row the device stands beside the value.
void GridView::paintFace (Graphics& g, const mr::BlockState& b, Rectangle<float> t, bool chosen, float a) const
{
    const auto* d = owner_.def (b.effectId); const auto* bad = owner_.notices().of (b.id); const auto n = d != nullptr ? nameOf (d->info) : Name { {}, ko ("Missing block") }; const float lit = (b.enabled ? 1.0f : theme::asleep()) * a, r = jmin (20.0f, t.getHeight() * 0.20f); const bool room = t.getHeight() > 60.0f, tall = t.getHeight() > kTall;
    if (chosen) { const float w = theme::contrast ? 3.5f : 2.0f; g.setColour (Colours::white.withAlpha (a)); g.strokePath (theme::smooth (t.reduced (w * 0.5f), r - w * 0.5f), PathStrokeType (w)); } else if (theme::contrast) theme::ring (g, t.reduced (0.75f), r, Colours::white.withAlpha (0.62f * a), 1.5f);
    // On: a full circle. Off: an empty one. Pressed, it switches.
    if (switches (t)) { const float d = tall ? 8.0f : room ? 7.0f : 6.0f, off = room ? 14.0f : t.getHeight() < 28.0f ? t.getHeight() * 0.5f : jlimit (6.5f, 10.0f, t.getHeight() * 0.22f); const auto p = Rectangle<float> (d, d).withCentre ({ t.getRight() - (room ? off : 10.0f), t.getY() + off }); g.setColour (Colours::white.withAlpha (b.enabled ? a : 0.6f * a)); if (b.enabled) g.fillEllipse (p); else g.drawEllipse (p.reduced (0.7f), 1.4f); if (b.pinned) drawPin (g, p.getCentre().translated (-14.0f, 0.0f), Colours::white.withAlpha (0.92f * a)); }
    auto in = t.reduced (tall ? 12.0f : 9.0f, tall ? 9.0f : room ? 6.0f : 3.0f); const auto f = theme::strong (tall ? 13.5f : 12.5f);
    const auto picture = [&] (Rectangle<float> r, float high) { const float w = device::portraitAspect (d->info), h = jmin (high, r.getHeight(), r.getWidth() / w); device::miniature (g, r.withSizeKeepingCentre (h * w, h), d->info, lit); };
    if (! room)
    {
        if (t.getHeight() < 42.0f && switches (t)) in.removeFromRight ((b.pinned ? 20.0f : 6.0f) + (t.getHeight() < 28.0f ? 2.0f : 0.0f));      /* the dot is beside the name here, not above it */ const bool signed_ = d != nullptr && in.getHeight() > 26.0f && in.getWidth() > 54.0f; if (signed_) { const float side = jmin (22.0f, in.getHeight() - 8.0f); const auto pic = in.removeFromLeft (side * 1.05f).withSizeKeepingCentre (side * 1.05f, side); if (bad != nullptr) Notices::sign (g, pic.reduced (2.0f), a); else device::miniature (g, pic, d->info, lit); in.removeFromLeft (5.0f); }
        g.setColour (Colours::white.withAlpha (lit)); g.setFont (f); g.drawFittedText (spoken (n.model, f, in.getWidth()), in.toNearestInt(), Justification::centredLeft, 1, 0.80f); return;
    }
    {
        auto line = in.removeFromTop (tall ? 18.0f : 15.0f); const auto words = line.withTrimmedRight (b.pinned ? 27.0f : 13.0f); g.setColour (Colours::white.withAlpha (lit)); g.setFont (f); g.drawFittedText (spoken (n.model, f, words.getWidth()), words.toNearestInt(), Justification::centredLeft, 1, 0.78f);
    }
    if (bad != nullptr) Notices::paint (g, *bad, t, in, a, hoverCell_ == b.cell && Notices::button (t).contains (mouse_));
    if (d == nullptr || bad != nullptr) return;
    // The Mix of a delay or a reverb: a line as long as it is wet.
    if (const float mix = owner_.mixOf (b); mix >= 0.0f) if (const auto m = mixArea (b.cell); ! m.isEmpty()) { const auto line = m.withSizeKeepingCentre (m.getWidth(), 3.0f) + (t.getTopLeft() - tileArea (b.cell).getTopLeft()); g.setColour (Colours::white.withAlpha (0.20f * lit)); g.fillRoundedRectangle (line, 1.5f); g.setColour (Colours::white.withAlpha (lit)); g.fillRoundedRectangle (line.withWidth (jmax (3.0f, line.getWidth() * mix)), 1.5f); }
    const int lead = relevance::leading (d->info, b.values); const auto scale = scaleArea (b, t); in.setBottom (scale.getY() - (tall ? 6.0f : 3.0f));
    if (lead < 0 || lead >= (int) b.values.size()) { in.setBottom (t.getBottom() - (tall ? 14.0f : 8.0f)); const float side = jmin (tall ? 54.0f : 36.0f, in.getHeight() - 6.0f); picture (in, side); return; }
    const auto& s = d->info.params[(size_t) lead]; const float v = b.values[(size_t) lead], part = device::partOf (s, v); const int marks = marksOn (scale);
    for (int i = 0; i < marks; ++i) { g.setColour (Colours::white.withAlpha (0.36f * lit)); g.fillRect (scale.getX() + (scale.getWidth() - 1.2f) * (float) i / (float) (marks - 1), scale.getY() + scale.getHeight() * 0.30f, 1.2f, scale.getHeight() * 0.70f); }
    g.setColour (Colours::white.withAlpha (lit)); g.fillRect (scale.getX() + (scale.getWidth() - 2.4f) * part, scale.getY(), 2.4f, scale.getHeight());
    const auto [number, unit] = device::valueParts (s, v); const bool dots = light::canDot (number); const float high = tall ? 18.0f : 14.0f; const auto small = theme::font (tall ? 10.5f : 10.0f);
    Rectangle<float> say; if (tall) say = in.removeFromBottom (high); else { const auto pic = in.removeFromLeft (jmin (in.getHeight() * 1.3f, in.getWidth() * 0.46f)); picture (pic, in.getHeight() - 2.0f); in.removeFromLeft (4.0f); say = in.withSizeKeepingCentre (in.getWidth(), high); }
    // The number and its unit are one word and stand in the middle.
    const float uw = unit.isEmpty() ? 0.0f : GlyphArrangement::getStringWidth (small, unit) + 3.0f, most = say.getWidth() - uw;
    if (dots) { const float nw = jmin (most, light::dotsWidth (number, high)); auto word = tall ? say.withSizeKeepingCentre (nw + uw, high) : say.withLeft (say.getRight() - nw - uw); light::dots (g, number, word.removeFromLeft (nw), Colours::white.withAlpha (lit), Justification::centred); if (uw > 0.0f) theme::write (g, unit, word.withTrimmedLeft (3.0f).withTrimmedTop (high * 0.36f), small, Colours::white.withAlpha (0.80f * lit), Justification::bottomLeft); }
    else { g.setColour (Colours::white.withAlpha (lit)); g.setFont (theme::strong (12.0f)); g.drawFittedText (number + unit, say.toNearestInt(), tall ? Justification::centred : Justification::centredRight, 1, 0.7f); }
    if (tall) { in.removeFromTop (4.0f); in.removeFromBottom (7.0f); picture (in, 50.0f); }
}

void GridView::paint (Graphics& g)
{
    if (Time::getMillisecondCounterHiRes() - last_ > 60.0) advance (true, owner_.sounding());       // a picture of the window, which has no clock
    const auto& s = owner_.state; const auto level = [this] (int row, int b) { return levels_[(size_t) row][(size_t) b]; };

    std::array<int, mr::kRows> first, last; std::array<bool, mr::kRows> keys {};
    for (int r = 0; r < mr::kRows; ++r)
    {
        first[(size_t) r] = s.rows[(size_t) r].source != mr::RowSource::none ? 0 : 99;
        last[(size_t) r] = s.rows[(size_t) r].sink != mr::RowSink::none ? columns_ : 0;
        for (const auto& b : s.blocks) if (b.cell.row == r) { last[(size_t) r] = jmax (last[(size_t) r], b.cell.column + 1); if (const auto* d = owner_.def (b.effectId); d != nullptr && d->info.instrument) { first[(size_t) r] = jmin (first[(size_t) r], b.cell.column); keys[(size_t) r] = true; } }      // an instrument begins a signal of its own
    }
    for (const auto& l : s.links) { first[(size_t) l.toRow] = jmin (first[(size_t) l.toRow], l.boundary); last[(size_t) l.fromRow] = jmax (last[(size_t) l.fromRow], l.boundary); }

    // A thin line that grows brighter with what runs through it.
    const auto wire = [&] (Line<float> line, float v, bool mute)
    {
        g.setColour (theme::contrast ? theme::faint : theme::wire); g.drawLine (line, 2.5f);
        if (! mute && v > 0.02f) { g.setColour (theme::accent.withAlpha (jmin (1.0f, 0.35f + 0.8f * v))); g.drawLine (line, 2.5f); }
    };

    for (int r = 0; r < mr::kRows; ++r)
    {
        if (rowH_[(size_t) r] < 1.0f) continue;
        const auto& row = s.rows[(size_t) r]; const float y = rowY_[(size_t) r], h = rowH_[(size_t) r];
        auto head = Rectangle<float> (8.0f, y, head_ - 20.0f, h);
        if (rowUsed (r))
        {
            auto two = head.withSizeKeepingCentre (head.getWidth(), jmin (42.0f, h));
            g.setColour (row.mute ? theme::faint : theme::ink); g.setFont (strong (15.0f));
            g.drawText (row.source == mr::RowSource::none ? (keys[(size_t) r] ? ko ("Keys") : ko ("Split")) : sourceName (row.source), two.removeFromTop (22.0f), Justification::centredLeft, true);
            g.setColour (theme::faint); g.setFont (font (12.5f));
            g.drawText (row.mute ? ko ("Mute") : row.sink == mr::RowSink::none ? ko ("Row ") + String (r + 1) : ko ("Out ") + String (row.outputDb, 1) + " dB", two, Justification::centredLeft, true);
        }
        else { g.setColour (theme::faint); g.setFont (font (12.5f)); g.drawText (ko ("Row ") + String (r + 1), head, Justification::centredLeft, true); }

        // The ends of the row: where it gets its signal and where it goes. Hollow: from nowhere, to nowhere.
        if (rowUsed (r))
            for (const bool out : { false, true })
            {
                const Point<float> m (out ? endX() : head_ - 9.0f, midY (r));
                if (out ? scroll_ < scrollMost_ - 1.0f : scroll_ > 1.0f)
                {
                    const float side = out ? 1.0f : -1.0f; Path more; more.startNewSubPath (m.x - 2.5f * side, m.y - 5.0f); more.lineTo (m.x + 2.5f * side, m.y); more.lineTo (m.x - 2.5f * side, m.y + 5.0f);
                    g.setColour (hoverGrip_.grip == Grip::more ? theme::accent : theme::dim); g.strokePath (more, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded)); continue;
                }
                const bool on = out ? row.sink != mr::RowSink::none : row.source != mr::RowSource::none, over = held_.grip == Grip::none && hoverGrip_.row == r && hoverGrip_.grip == (out ? Grip::output : Grip::input); const auto a = Rectangle<float> (over ? 13.0f : 9.0f, over ? 13.0f : 9.0f).withCentre (m);
                if (on) { wire (out ? Line<float> (jmin (m.x, boundaryX (columns_)), m.y, m.x, m.y) : Line<float> (m.x, m.y, jmax (head_, boundaryX (0)), m.y), level (r, out ? mr::kColumns : 0), row.mute); g.setColour (over ? theme::accent : theme::faint); g.fillEllipse (a); } else { g.setColour (over ? theme::accent : theme::faint.withAlpha (0.6f)); g.drawEllipse (a.reduced (1.0f), 1.5f); }
            }
        Graphics::ScopedSaveState inside (g); g.reduceClipRegion (Rectangle<float> (head_, y, (float) getWidth() - head_ - 14.0f, h).toNearestInt());
        g.setColour (theme::lifted);
        for (int c = 0; c < columns_; ++c) g.fillEllipse (Rectangle<float> (3.0f, 3.0f).withCentre ({ boundaryX (c) + cellW_ * 0.5f, midY (r) }));
        for (int c = first[(size_t) r]; c < last[(size_t) r]; ++c) wire ({ boundaryX (c), midY (r), boundaryX (c + 1), midY (r) }, level (r, c), row.mute);
    }
    // From here on everything belongs to the columns; what is scrolled away ends at the names.
    g.saveState(); if (scrollMost_ > 0.0f) g.reduceClipRegion (Rectangle<float> (head_ - 2.0f, 0.0f, (float) getWidth() - head_ - 12.0f, (float) getHeight()).toNearestInt());
    for (const auto& l : s.links)
    {
        const bool moving = held_.link == l && (held_.grip == Grip::line || held_.grip == Grip::start || held_.grip == Grip::end), over = held_.grip == Grip::none && hoverGrip_.link == l && hoverGrip_.grip != Grip::none && hoverGrip_.grip != Grip::row && hoverGrip_.grip != Grip::input && hoverGrip_.grip != Grip::output;
        Graphics::ScopedSaveState faded (g); if (moving) g.setOpacity (0.3f); wire ({ boundaryX (l.boundary), midY (l.fromRow), boundaryX (l.boundary), midY (l.toRow) }, moving ? 0.0f : level (l.fromRow, l.boundary), false);
        if (over) for (const bool start : { true, false }) { const bool here = hoverGrip_.grip == (start ? Grip::start : Grip::end); const float d = here ? 14.0f : 10.0f; g.setColour (here ? theme::accent : theme::ink); g.fillEllipse (Rectangle<float> (d, d).withCentre (handle (l, start))); }
    }

    const auto& sel = owner_.selection;
    std::vector<const mr::BlockState*> order; for (const auto& b : s.blocks) order.push_back (&b);
    const auto isCarried = [this] (const mr::BlockState* b) { return carried_ && b->id == dragging_; };
    std::stable_partition (order.begin(), order.end(), [&] (const mr::BlockState* b) { return ! isCarried (b); });   // the one in the hand lies on top
    const int gap = carried_ && drop_.row >= 0 && dropSide_ != 0 ? drop_.column + (dropSide_ > 0 ? 1 : 0) : -1;
    for (const auto* each : order)
    {
        const auto& b = *each;
        auto t = tileArea (b.cell); if (t.getHeight() < 8.0f) continue;
        const auto& card = cardOf (b); const bool slides = card.x.value != (float) b.cell.column;
        t = isCarried (each) ? t + carriedBy_ : t.translated ((card.x.value - (float) b.cell.column) * cellW_, 0.0f); if (! g.clipRegionIntersects (t.expanded (12.0f).getSmallestIntegerContainer())) continue;
        const bool chosen = sel.kind == Selection::Kind::block && sel.block == b.id;
        const float a = isCarried (each) ? 0.88f : 1.0f, lift = card.lift.value;
        const float size = (isCarried (each) ? 0.78f : 1.0f) + 0.045f * lift; const auto mid = t.getCentre();
        Graphics::ScopedSaveState keep (g); if (lift != 0.0f || isCarried (each)) g.addTransform (AffineTransform::scale (size, size, mid.x, mid.y).translated (0.0f, -2.0f * jmax (0.0f, lift)));
        const bool tall = t.getHeight() > 60.0f; paintTile (g, b, t, chosen, a, lift == 0.0f && ! slides && ! isCarried (each));

        // Under the pointer every block offers to be replaced.
        if (tall && dragging_ == 0 && turning_ == 0 && hoverCell_ == b.cell && ! mixArea (b.cell).contains (mouse_) && ! owner_.notices().offers (b.id))
        {
            const auto k = swapBadge (b.cell); const bool over = k.contains (mouse_); const auto m = k.getCentre();
            g.setColour (Colours::black.withAlpha (0.35f)); g.fillEllipse (k.translated (0.0f, 1.5f)); g.setColour (over ? theme::accent : theme::lifted.brighter (0.15f)); g.fillEllipse (k);
            Path arrows; for (const float side : { -1.0f, 1.0f }) { const float y = m.y + 3.2f * side; arrows.startNewSubPath (m.x + 5.5f * side, y); arrows.lineTo (m.x - 5.5f * side, y); arrows.lineTo (m.x - 2.5f * side, y + 3.0f * side); }
            g.setColour (over ? theme::night : Colours::white); g.strokePath (arrows, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    }
    // The empty place that is chosen: the next effect goes there.
    if (sel.kind == Selection::Kind::cell && owner_.blockAt (sel.cell) == nullptr && dragging_ == 0)
        if (const auto t = tileArea (sel.cell); t.getHeight() > 8.0f)
        {
            const auto m = t.getCentre(); const float s = jmin (6.0f, t.getHeight() * 0.2f); theme::fill (g, t, theme::cardRadius, theme::ground.interpolatedWith (theme::panel, 0.4f)); theme::ring (g, t, theme::cardRadius, theme::accent, 2.0f);
            g.setColour (theme::onText); g.fillRoundedRectangle (m.x - s, m.y - 1.0f, 2.0f * s, 2.0f, 1.0f); g.fillRoundedRectangle (m.x - 1.0f, m.y - s, 2.0f, 2.0f * s, 1.0f);
        }
    // Between which two the next effect goes.
    if (const auto& a = owner_.aim(); a && a->spot != Spot::here) { const float x = boundaryX (a->cell.column + (a->spot == Spot::after ? 1 : 0)); g.setColour (theme::accent); g.fillRoundedRectangle (x - 1.5f, rowY_[(size_t) a->cell.row] + 8.0f, 3.0f, rowH_[(size_t) a->cell.row] - 16.0f, 1.5f); }

    for (int i = 0; i < (int) s.links.size(); ++i)
    {
        const auto& l = s.links[(size_t) i]; const auto t = linkTag (i);
        const bool chosen = sel.kind == Selection::Kind::link && sel.boundary == l.boundary && sel.from == l.fromRow && sel.to == l.toRow;
        g.setColour (chosen ? theme::ink : theme::lifted); g.fillRoundedRectangle (t, t.getHeight() * 0.5f);
        g.setColour (chosen ? theme::night : theme::ink); g.setFont (font (11.5f));
        const auto hz = String (roundToInt (l.crossoverHz));
        g.drawText (l.band == mr::Band::high ? hz + ko (" Hz +") : l.band == mr::Band::low ? hz + ko (" Hz -") : String (l.gainDb, 1) + " dB", t, Justification::centred);
    }

    const auto place = [&] (mr::Cell c, float alpha)
    {
        const auto t = tileArea (c); if (t.getHeight() < 8.0f) return;
        theme::fill (g, t, theme::cardRadius, theme::lift.withMultipliedAlpha (alpha));
        const auto m = t.getCentre(); g.setColour (theme::ink.withMultipliedAlpha (alpha)); g.fillRoundedRectangle (m.x - 7.0f, m.y - 1.0f, 14.0f, 2.0f, 1.0f); g.fillRoundedRectangle (m.x - 1.0f, m.y - 7.0f, 2.0f, 14.0f, 1.0f);
    };
    if (hoverCell_.row >= 0 && dragging_ == 0 && owner_.blockAt (hoverCell_) == nullptr) place (hoverCell_, 1.0f);
    if (carried_ && drop_.row >= 0 && dropSide_ == 0) theme::ring (g, tileArea (drop_), theme::cardRadius, theme::ink, 2.0f);
    if (gap >= 0)
    {
        // Beside a split the bar shows on which side of it the block goes in.
        bool split = false; for (const auto& l : s.links) split = split || (l.boundary == gap && (l.fromRow == drop_.row || l.toRow == drop_.row));
        const auto t = tileArea (drop_); const float x = boundaryX (gap) + (split ? -7.0f * (float) dropSide_ : 0.0f);
        g.setColour (Colours::white.withAlpha (0.18f)); g.fillRoundedRectangle (x - 5.0f, t.getY() - 3.0f, 10.0f, t.getHeight() + 6.0f, 5.0f);
        g.setColour (Colours::white); g.fillRoundedRectangle (x - 2.0f, t.getY(), 4.0f, t.getHeight(), 2.0f);
    }
    if (hoverLink_.boundary >= 0 && pulling_.boundary < 0)
    {
        const Point<float> m (boundaryX (hoverLink_.boundary), midY (hoverLink_.row));
        g.setColour (Colours::black.withAlpha (0.4f)); g.fillEllipse (Rectangle<float> (22, 22).withCentre (m.translated (0.0f, 1.5f))); g.setColour (theme::ink); g.fillEllipse (Rectangle<float> (22, 22).withCentre (m));
        g.setColour (theme::night); g.fillRoundedRectangle (m.x - 5.5f, m.y - 1.0f, 11.0f, 2.0f, 1.0f); g.fillRoundedRectangle (m.x - 1.0f, m.y - 5.5f, 2.0f, 11.0f, 1.0f);
    }
    g.restoreState();
    // Where the keys are: a thin line around the card, with a gap between the two. What is chosen has a thick edge of its own.
    if (showsKeys() && ! busy())
    {
        if (sel.kind == Selection::Kind::link) { for (int i = 0; i < (int) s.links.size(); ++i) if (const auto& l = s.links[(size_t) i]; sel.boundary == l.boundary && sel.from == l.fromRow && sel.to == l.toRow) { g.setColour (theme::ink); g.drawRoundedRectangle (linkTag (i).expanded (4.0f), 12.0f, 1.5f); } }
        else if (const auto t = tileArea (sel.cell).expanded (3.75f); t.getHeight() > 12.0f) theme::ring (g, t, jmin (20.0f, t.getHeight() * 0.20f) + 3.0f, theme::ink, 1.5f);
    }
    if (held_.grip != Grip::none && held_.grip != Grip::more && moved_) showGoal (g);
    if (pulling_.boundary >= 0) { const float x = boundaryX (pulling_.boundary); g.setColour (theme::ink); g.drawLine (x, midY (pulling_.row), x, mouse_.y, 2.5f); g.fillEllipse (Rectangle<float> (12, 12).withCentre ({ x, mouse_.y })); }
}

void GridView::mouseMove (const MouseEvent& e)
{
    if (hoverCell_.row >= 0) repaint (tileArea (hoverCell_).expanded (10.0f).getSmallestIntegerContainer());
    mouse_ = e.position;
    const auto grip = gripAt (e.position); const auto h = grip.grip != Grip::none ? Hook() : hookAt (e.position); const auto c = e.position.x < head_ || grip.grip != Grip::none || h.boundary >= 0 ? mr::Cell { -1, -1 } : cellAt (e.position);
    if (! (grip == hoverGrip_))
    {
        hoverGrip_ = grip; repaint(); const char* tips[] { "", "Drag to move the whole row\nClick for input, level, mute and solo", "Drag to another row to move this input there\nClick to choose the input", "Drag to another row to let this one flow into it\nClick for level and output", "Drag sideways to move the split\nPull it off the rig to remove it", "Drag to take the signal from another row", "Drag to send the signal to another row", "This row goes on. Click, or use the mouse wheel" }; setTooltip (tips[(int) grip.grip]);
    }
    // Over the small dial of a delay or a reverb: what it is and where it stands.
    const auto* under = c.row >= 0 ? owner_.blockAt (c) : nullptr; const bool dial = under != nullptr && mixArea (c).contains (e.position), left = overMix_ && ! dial; overMix_ = dial;
    if (left || h.boundary != hoverLink_.boundary || h.row != hoverLink_.row || ! (c == hoverCell_))
    {
        hoverLink_ = h; hoverCell_ = c; repaint(); if (grip.grip == Grip::none)
        {
        const auto* b = c.row >= 0 ? owner_.blockAt (c) : nullptr; const auto* d = b != nullptr ? owner_.def (b->effectId) : nullptr;
        setTooltip (h.boundary >= 0 ? ko ("Click to insert an effect here\nDrag to another row to split the signal") : d != nullptr ? (fullName (d->info) + "\n" + whatItIs (d->info) + "\n" + soundOf (d->info)).trim() : String());
        if (const auto* bad = b != nullptr && h.boundary < 0 ? owner_.notices().of (b->id) : nullptr) setTooltip (text (bad->reason));
        }
    }
    if (dial) { setTooltip ("Mix " + String (roundToInt (100.0f * owner_.mixOf (*under))) + " %\nDrag to change it, double-click to reset it, right-click for more"); setMouseCursor (MouseCursor::UpDownLeftRightResizeCursor); return; }
    setMouseCursor (grip.grip == Grip::line ? MouseCursor::LeftRightResizeCursor : grip.grip != Grip::none ? MouseCursor::DraggingHandCursor : h.boundary >= 0 || e.position.x < head_ || c.row >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}

void GridView::mouseDown (const MouseEvent& e)
{
    byKeys_ = false; gone_ = false; grabKeyboardFocus();
    dragging_ = 0; pulling_ = {}; drop_ = { -1, -1 }; dropSide_ = 0; carried_ = false; mouse_ = e.position;
    held_ = {}; moved_ = false;
    if (const auto grip = gripAt (e.position); grip.grip != Grip::none)
    {
        const bool routing = grip.grip == Grip::line || grip.grip == Grip::start || grip.grip == Grip::end;
        if (routing) { Selection s; s.kind = Selection::Kind::link; s.boundary = grip.link.boundary; s.from = grip.link.fromRow; s.to = grip.link.toRow; owner_.select (s); }
        if (e.mods.isPopupMenu()) { if (! routing) headMenu (grip.row); return; }
        held_ = grip; return;
    }
    if (e.position.x < head_) return;
    if (const auto h = hookAt (e.position); h.boundary >= 0 && ! e.mods.isPopupMenu()) { pulling_ = h; return; }
    const auto c = cellAt (e.position);
    if (c.row < 0) return;
    if (const auto* b = owner_.blockAt (c); b != nullptr && mixArea (c).contains (e.position))
    {
        const auto id = b->id; const auto* d = owner_.def (b->effectId); Selection s; s.kind = Selection::Kind::block; s.cell = c; s.block = id; owner_.select (s); again_ = false; byHand_ = 0;
        if (e.mods.isPopupMenu()) { owner_.panel().mixMenu(); return; }
        if (e.getNumberOfClicks() > 1 && d != nullptr) { const auto& card = device::cardOf (*d); owner_.setMixOf (id, device::partOf (card.def->info.params[(size_t) card.mix], card.def->info.params[(size_t) card.mix].def)); return; }
        if (const auto* now = owner_.block (id)) { turning_ = id; turnedTo_ = owner_.mixOf (*now); } return;
    }
    if (const auto* b = owner_.blockAt (c); b != nullptr && powerArea (c).contains (e.position) && ! e.mods.isPopupMenu()) { const auto id = b->id; const bool on = ! b->enabled; owner_.rig.edit ([&] (mr::Engine& x) { x.setEnabled (id, on); }); owner_.refresh(); return; }
    if (const auto* b = owner_.blockAt (c); b != nullptr && ! e.mods.isPopupMenu() && tileArea (c).getHeight() > 60.0f && Notices::button (tileArea (c)).contains (e.position) && owner_.notices().offers (b->id)) { owner_.notices().retry (b->id); return; }
    Selection s; s.cell = c; const auto pressed = owner_.blockAt (c) != nullptr ? owner_.blockAt (c)->id : 0; again_ = pressed != 0 && owner_.selection.kind == Selection::Kind::block && owner_.selection.block == pressed && byHand_ == pressed; byHand_ = again_ ? 0 : pressed;
    if (const auto* b = owner_.blockAt (c)) { s.kind = Selection::Kind::block; s.block = b->id; dragging_ = b->id; }
    else s.kind = Selection::Kind::cell;
    owner_.select (s);
    if (e.mods.isPopupMenu()) { dragging_ = 0; cellMenu (c); }
}
// Over the left half of a block: in front of it. Over the right half: behind it.
void GridView::aim (Point<float> p)
{
    drop_ = cellAt (p); dropSide_ = 0;
    if (drop_.row < 0) return;
    if (const auto* b = owner_.blockAt (drop_); b != nullptr && b->id != dragging_) dropSide_ = p.x < boundaryX (drop_.column) + cellW_ * 0.5f ? -1 : 1;
}

void GridView::offer (const mr::EffectDef* d, Point<float> p)
{
    if (d != nullptr)
    {
        dragging_ = 0; offered_ = d; mouse_ = p; carried_ = true; drop_ = { -1, -1 }; dropSide_ = 0;
        if (getLocalBounds().toFloat().contains (p) && p.x >= head_) aim (p);
    }
    else if (const auto* it = std::exchange (offered_, nullptr))
    {
        const auto where = drop_; const auto spot = dropSide_ < 0 ? Spot::before : dropSide_ > 0 ? Spot::after : Spot::here;
        carried_ = false; drop_ = { -1, -1 }; dropSide_ = 0; if (where.row >= 0) owner_.place (it->info.id, where, spot);
    }
    repaint();
}

Rectangle<float> GridView::mixArea (mr::Cell c) const
{
    const auto t = tileArea (c); const auto* b = t.getHeight() > 60.0f ? owner_.blockAt (c) : nullptr; if (b == nullptr || owner_.mixOf (*b) < 0.0f) return {};
    const float side = t.getHeight() > kTall ? 12.0f : 9.0f, foot = t.getHeight() > kTall ? 9.5f : 6.5f; return { t.getX() + side, t.getBottom() - foot - 6.0f, t.getWidth() - 2.0f * side, 12.0f };
}
bool GridView::swapsAt (Point<float> p) const
{
    const auto c = cellAt (p);
    return c.row >= 0 && owner_.blockAt (c) != nullptr && ! owner_.notices().offers (owner_.blockAt (c)->id) && tileArea (c).getHeight() > 60.0f && swapBadge (c).contains (p);
}

void GridView::insertAt (Hook h)
{
    const mr::Cell left { h.row, h.boundary - 1 }, right { h.row, h.boundary };
    if (h.boundary < columns_) owner_.openPicker (right, owner_.blockAt (right) != nullptr ? Spot::before : Spot::here);
    else owner_.openPicker (left, owner_.blockAt (left) != nullptr ? Spot::after : Spot::here);
}

// What is in the hand goes back to where it was, and letting go of the button changes nothing any more.
bool GridView::letGo()
{
    if (! busy()) return false; if (auto* b = owner_.block (dragging_); b != nullptr && carried_) { auto& c = cardOf (*b); c.x.value = (float) b->cell.column + carriedBy_.x / cellW_; c.x.velocity = 0.0f; }
    dragging_ = 0; pulling_ = {}; held_ = {}; hoverLink_ = {}; drop_ = { -1, -1 }; dropSide_ = 0; carried_ = moved_ = false; carriedBy_ = {}; gone_ = offered_ == nullptr; offered_ = nullptr; repaint(); return true;      // from the list: that one has the button
}
void GridView::mouseDrag (const MouseEvent& e)
{
    if (turning_ != 0) { const auto way = e.position - mouse_; mouse_ = e.position; const auto* on = owner_.block (turning_); const float wide = on != nullptr ? jmax (40.0f, mixArea (on->cell).getWidth()) : 200.0f; turnedTo_ = jlimit (0.0f, 1.0f, turnedTo_ + (way.x / wide - way.y / 200.0f) * (e.mods.isShiftDown() ? 0.1f : 1.0f)); owner_.setMixOf (turning_, turnedTo_); repaint(); return; }
    if (gone_) return; const bool far = (float) e.getDistanceFromDragStart() >= device::Turn::kDead;
    mouse_ = e.position; moved_ = moved_ || far;
    if (dragging_ != 0 && (carried_ || far)) { carried_ = true; carriedBy_ = e.getOffsetFromDragStart().toFloat(); aim (e.position); }
    repaint();
}

void GridView::mouseUp (const MouseEvent& e)
{
    if (turning_ != 0) { turning_ = 0; owner_.refresh(); repaint(); return; }
    if (std::exchange (gone_, false)) return; const bool click = (float) e.getDistanceFromDragStart() < device::Turn::kDead && ! carried_;
    if (held_.grip != Grip::none) { dropGrip (e); moved_ = false; repaint(); return; }
    // Off the rig: it goes. With Alt a second one stays behind.
    if (carried_ && dragging_ != 0 && ! getLocalBounds().toFloat().expanded (12.0f).contains (e.position))
    {
        const auto* b = owner_.block (dragging_); const auto* d = b != nullptr ? owner_.def (b->effectId) : nullptr; const auto name = d != nullptr ? fullName (d->info) : String ("Effect");
        owner_.rig.edit ([&] (mr::Engine& x) { x.removeBlock (dragging_); }); owner_.select ({}); owner_.refresh(); owner_.message (name + " removed", "Undo", [&o = owner_] { o.undo(); });
    }
    else if (carried_ && e.mods.isAltDown() && drop_.row >= 0)
    {
        mr::BlockId made = 0; owner_.rig.edit ([&] (mr::Engine& x)
        {
            // The copy needs a free cell first, then it goes to where it was dropped.
            const auto free = [&] (mr::Cell c) { return std::none_of (x.state().blocks.begin(), x.state().blocks.end(), [c] (const mr::BlockState& b) { return b.cell == c; }); };
            if (free (drop_)) { made = x.duplicateBlock (dragging_, drop_); return; }
            for (int c = mr::kColumns; --c >= 0 && made == 0;) if (free ({ drop_.row, c })) made = x.duplicateBlock (dragging_, { drop_.row, c });
            if (made != 0) { x.moveBlockBeside (made, drop_, dropSide_ > 0); x.joinSteps (2); }
        });
        owner_.refresh(); if (const auto* b = owner_.block (made)) { Selection s; s.kind = Selection::Kind::block; s.block = made; s.cell = b->cell; owner_.select (s); } else owner_.message ("No room here. Use another row");
    }
    else if (carried_)
    {
        // The card glides from the hand to its place.
        if (const auto* b = owner_.block (dragging_)) { auto& c = cardOf (*b); c.x.value = (float) b->cell.column + carriedBy_.x / cellW_; c.x.velocity = 0.0f; if (drop_.row >= 0) c.row = drop_.row; }
        if (drop_.row >= 0 && ! owner_.rig.edit ([&] (mr::Engine& x) { return x.moveBlockBeside (dragging_, drop_, dropSide_ > 0); }))
            owner_.message (ko ("This row is full. Use another row"));
        owner_.refresh();
    }
    else if (click && ! e.mods.isPopupMenu() && dragging_ != 0 && swapsAt (e.position)) owner_.openPicker (cellAt (e.position));
    else if (click && ! e.mods.isPopupMenu() && dragging_ != 0 && again_) { owner_.select ({}); }
    if (pulling_.boundary >= 0 && click) insertAt (pulling_);
    else if (pulling_.boundary >= 0)
    {
        const auto c = cellAt ({ jmax (e.position.x, head_ + 1.0f), e.position.y });
        if (c.row >= 0 && c.row != pulling_.row)
        {
            mr::Link l; l.boundary = pulling_.boundary; l.fromRow = pulling_.row; l.toRow = c.row;
            // The new way is heard at once: a row that leads nowhere goes to the main output.
            if (! owner_.rig.edit ([&] (mr::Engine& x) { int steps = 1; if (! x.setLink (l)) return false; giveOutput (x, l.toRow, steps); if (steps > 1) x.joinSteps (steps); return true; })) owner_.message (ko ("Cannot connect here"));
            owner_.refresh();
            Selection s; s.kind = Selection::Kind::link; s.boundary = l.boundary; s.from = l.fromRow; s.to = l.toRow; owner_.select (s);
        }
    }
    else if (click && ! e.mods.isPopupMenu() && dragging_ == 0 && e.position.x >= head_ && linkAt (e.position) < 0)
        if (const auto c = cellAt (e.position); c.row >= 0 && owner_.blockAt (c) == nullptr) owner_.openPicker (c);
    dragging_ = 0; pulling_ = {}; hoverLink_ = {}; drop_ = { -1, -1 }; dropSide_ = 0; carried_ = false;
    repaint();
}

void GridView::focusGained (FocusChangeType c) { if (c == focusChangedByTabKey) byKeys_ = true; repaint(); }

// A chosen split goes to another place, or leads to another row.
bool GridView::linkMoves (const KeyPress& k, int dr, int dc)
{
    const auto& sel = owner_.selection; const auto& links = owner_.state.links; const auto at = std::find_if (links.begin(), links.end(), [&] (const mr::Link& l) { return l.boundary == sel.boundary && l.fromRow == sel.from && l.toRow == sel.to; }); if (at == links.end()) return false;
    if (! k.getModifiers().isCommandDown() && ! k.getModifiers().isAltDown()) { const mr::Cell to { jlimit (0, mr::kRows - 1, at->fromRow + dr), jlimit (0, columns_ - 1, at->boundary + jmin (0, dc)) }; Selection s; s.cell = to; s.kind = Selection::Kind::cell; if (const auto* n = owner_.blockAt (to)) { s.kind = Selection::Kind::block; s.block = n->id; } owner_.select (s); return true; }
    const auto old = *at; auto l = old; l.boundary = jlimit (0, columns_, l.boundary + dc); for (int r = l.toRow + dr; dr != 0 && isPositiveAndBelow (r, mr::kRows); r += dr) if (r != l.fromRow) { l.toRow = r; break; } if (l == old) return true;
    owner_.rig.edit ([&] (mr::Engine& x) { int steps = 1; if (! x.moveLink (old, l.boundary, l.fromRow, l.toRow)) return; giveOutput (x, l.toRow, steps); if (steps > 1) x.joinSteps (steps); }); Selection s; s.kind = Selection::Kind::link; s.boundary = l.boundary; s.from = l.fromRow; s.to = l.toRow; owner_.refresh(); owner_.select (s); return true;
}

bool GridView::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey && letGo()) return true; if (busy()) return true; if (! std::exchange (byKeys_, true)) repaint();
    auto& sel = owner_.selection;
    const auto* b = sel.kind == Selection::Kind::block ? owner_.block (sel.block) : nullptr;
    if (k == KeyPress (KeyPress::deleteKey, ModifierKeys::shiftModifier, 0) && isPositiveAndBelow (sel.cell.row, mr::kRows)) { owner_.removeRow (sel.cell.row, true); return true; }
    if ((k == KeyPress::deleteKey || k == KeyPress::backspaceKey) && sel.kind == Selection::Kind::cell && owner_.blockAt (sel.cell) == nullptr) { if (owner_.rig.edit ([&] (mr::Engine& x) { return x.closeGap (sel.cell); })) owner_.refresh(); return true; }
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey)
    {
        if (b != nullptr) { const auto id = b->id; const auto cell = b->cell; owner_.rig.edit ([&] (mr::Engine& x) { x.removeBlock (id); }); owner_.refresh(); Selection s; s.kind = Selection::Kind::cell; s.cell = cell; owner_.select (s); return true; }
        if (sel.kind == Selection::Kind::link) { const auto l = sel; owner_.rig.edit ([&] (mr::Engine& x) { x.removeLink (l.boundary, l.from, l.to); }); owner_.select ({}); owner_.refresh(); return true; }
    }
    if (k == KeyPress::spaceKey && b != nullptr) { const auto id = b->id; const bool on = ! b->enabled; owner_.rig.edit ([&] (mr::Engine& x) { x.setEnabled (id, on); }); owner_.refresh(); return true; }
    if (k == KeyPress::returnKey) { const auto* there = owner_.blockAt (sel.cell); if (b != nullptr || sel.kind == Selection::Kind::link) owner_.toDevice(); else if (there != nullptr) { Selection s; s.kind = Selection::Kind::block; s.block = there->id; s.cell = sel.cell; owner_.select (s); } else owner_.openPicker (sel.cell); return true; }
    if (k == KeyPress (KeyPress::F10Key, ModifierKeys::shiftModifier, 0) && sel.kind != Selection::Kind::link) { cellMenu (sel.cell, true); return true; }
    // The splits, one after the other.
    if (! k.getModifiers().isAnyModifierKeyDown() && CharacterFunctions::toLowerCase (k.getTextCharacter()) == 's' && ! owner_.state.links.empty())
    {
        const auto& links = owner_.state.links; size_t next = 0; if (sel.kind == Selection::Kind::link) for (size_t i = 0; i < links.size(); ++i) if (links[i].boundary == sel.boundary && links[i].fromRow == sel.from && links[i].toRow == sel.to) next = (i + 1) % links.size();
        Selection s; s.kind = Selection::Kind::link; s.boundary = links[next].boundary; s.from = links[next].fromRow; s.to = links[next].toRow; owner_.select (s); return true;
    }
    if (k == KeyPress::escapeKey && sel.kind != Selection::Kind::none) { owner_.select ({}); return true; }
    if (b != nullptr && ! k.getModifiers().isAnyModifierKeyDown() && (k.getTextCharacter() == 'r' || k.getTextCharacter() == 'R')) { owner_.openPicker (b->cell); return true; }
    int dr = 0, dc = 0;
    if (k.isKeyCode (KeyPress::upKey)) dr = -1; else if (k.isKeyCode (KeyPress::downKey)) dr = 1;
    else if (k.isKeyCode (KeyPress::leftKey)) dc = -1; else if (k.isKeyCode (KeyPress::rightKey)) dc = 1; else return false;
    if (sel.kind == Selection::Kind::link) return linkMoves (k, dr, dc);
    // Nothing was chosen: the first press shows where one is.
    if (sel.kind == Selection::Kind::none) dr = dc = 0;
    const mr::Cell to { jlimit (0, mr::kRows - 1, sel.cell.row + dr), jlimit (0, columns_ - 1, sel.cell.column + dc) };
    if (b != nullptr && (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown())) { const auto id = b->id; owner_.rig.edit ([&] (mr::Engine& x) { x.moveBlock (id, to); }); owner_.refresh(); }
    Selection s; s.cell = to; s.kind = Selection::Kind::cell;
    if (const auto* n = owner_.blockAt (to)) { s.kind = Selection::Kind::block; s.block = n->id; }
    owner_.select (s);
    return true;
}
void GridView::headMenu (int row)
{
    auto r = owner_.state.rows[(size_t) row]; // copied into the menu callback, which edits it
    PopupMenu m, in, vol;
    const mr::RowSource sources[] { mr::RowSource::none, mr::RowSource::guitarStereo, mr::RowSource::guitarLeft, mr::RowSource::guitarRight, mr::RowSource::mic };
    for (int i = 0; i < 5; ++i) in.addItem (10 + i, sourceName (sources[i]), true, r.source == sources[i]);
    for (int i = 0; i < 13; ++i) vol.addItem (30 + i, String (12 - 3 * i) + " dB", true, std::abs (r.outputDb - (float) (12 - 3 * i)) < 0.1f);
    m.addSectionHeader ("Row " + String (row + 1));
    m.addSubMenu (ko ("In"), in);
    m.addSubMenu (ko ("Level"), vol);
    m.addItem (1, ko ("Send to main"), true, r.sink != mr::RowSink::none);
    m.addItem (2, ko ("Mute"), true, r.mute);
    m.addItem (3, ko ("Solo"), true, r.solo);
    m.addSeparator(); m.addItem (4, "Move up", row > 0); m.addItem (5, "Move down", row < mr::kRows - 1);
    const auto& blocks = owner_.state.blocks; const bool holds = std::any_of (blocks.begin(), blocks.end(), [row] (auto& b) { return b.cell.row == row; });
    m.addSeparator(); m.addItem (6, "Clear row", holds); m.addItem (7, "Delete row", holds || r.source != mr::RowSource::none || r.sink != mr::RowSink::none);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (Rectangle<float> (0, rowY_[(size_t) row], head_, rowH_[(size_t) row]).toNearestInt())),
        [safe = SafePointer<GridView> (this), row, r] (int id) mutable
        {
            if (safe == nullptr || id == 0) return;
            const mr::RowSource list[] { mr::RowSource::none, mr::RowSource::guitarStereo, mr::RowSource::guitarLeft, mr::RowSource::guitarRight, mr::RowSource::mic };
            if (id == 1) r.sink = r.sink == mr::RowSink::none ? mr::RowSink::main : mr::RowSink::none;
            else if (id == 2) r.mute = ! r.mute;
            else if (id == 3) r.solo = ! r.solo;
            else if (id == 4 || id == 5) { const int to = row + (id == 4 ? -1 : 1); safe->cards_.clear(); safe->owner_.rig.edit ([&] (mr::Engine& x) { x.moveRow (row, to); }); safe->owner_.select ({}); safe->owner_.refresh(); return; }
            else if (id == 6 || id == 7) { safe->owner_.removeRow (row, id == 7); return; }
            else if (id < 30) { r.source = list[id - 10]; if (r.source != mr::RowSource::none && r.sink == mr::RowSink::none) r.sink = mr::RowSink::main; }
            else r.outputDb = (float) (12 - 3 * (id - 30));
            safe->owner_.rig.edit ([&] (mr::Engine& x) { x.setRow (row, r); });
            safe->owner_.refresh();
        });
}
void RigEditor::removeRow (int row, bool whole)
{
    rig.edit ([&] (mr::Engine& x) { whole ? x.deleteRow (row) : x.clearRow (row); }); select ({}); refresh();
    message ("Row " + String (row + 1) + (whole ? " deleted" : " cleared"), "Undo", [this] { undo(); });
}
void GridView::cellMenu (mr::Cell c, bool byKeys)
{
    PopupMenu m, split;
    const auto* b = owner_.blockAt (c);
    const auto id = b != nullptr ? b->id : 0;
    if (b != nullptr)
    {
        m.addItem (4, ko ("Replace..."));
        m.addItem (5, ko ("Insert before..."));
        m.addItem (6, ko ("Insert after..."));
        m.addSeparator();
        m.addItem (1, b->enabled ? ko ("Off") : ko ("On"));
        m.addItem (7, "Stay: keep it as it is when you change presets", true, b->pinned);
        m.addItem (2, ko ("Duplicate"));
        m.addItem (3, ko ("Delete"));
        m.addItem (8, "On / off by MIDI pedal...");
        m.addSeparator();
    }
    // An empty place: something can be put there, or what stands behind it moves up.
    else { m.addItem (4, "Add an effect here..."); m.addItem (91, "Delete empty space", owner_.rig.edit ([c] (mr::Engine& x) { return x.emptyAt (c); }) > 0); m.addSeparator(); }
    for (int r = 0; r < mr::kRows; ++r) if (r != c.row) split.addItem (10 + r, "Row " + String (r + 1));
    m.addSubMenu (ko ("Send signal to"), split);
    m.addItem (90, "Delete row " + String (c.row + 1), owner_.state.rows[(size_t) c.row].source != mr::RowSource::none || owner_.state.rows[(size_t) c.row].sink != mr::RowSink::none || std::any_of (owner_.state.blocks.begin(), owner_.state.blocks.end(), [&] (auto& x) { return x.cell.row == c.row; }));
    if (byKeys) m.addItem (9, "This row...");          // with the mouse its name at the left is pressed
    const auto where = byKeys ? PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (tileArea (c).toNearestInt())) : PopupMenu::Options().withMousePosition();
    m.showMenuAsync (where, [safe = SafePointer<GridView> (this), id, c] (int pick)
    {
        if (safe == nullptr || pick == 0) return;
        auto& o = safe->owner_;
        if (pick == 8) { mr::Binding b; b.target = mr::Binding::Target::enabled; b.block = id; o.rig.learnMidi (b); o.message ("Press the pedal now", "Cancel", [&o] { o.rig.learnMidi (0, 0); }); return; }
        if (pick == 9) { safe->headMenu (c.row); return; } if (pick == 90) { o.removeRow (c.row, true); return; } if (pick == 91) { o.rig.edit ([&] (mr::Engine& x) { x.closeGap (c); }); o.refresh(); return; }
        if (pick >= 4 && pick <= 6) { o.openPicker (c, pick == 4 ? Spot::here : pick == 5 ? Spot::before : Spot::after); return; }
        o.rig.edit ([&] (mr::Engine& x)
        {
            if (pick == 1) { for (const auto& s : x.state().blocks) if (s.id == id) { x.setEnabled (id, ! s.enabled); break; } }
            else if (pick == 2) { for (int k = 1; k < mr::kColumns; ++k) if (x.duplicateBlock (id, { c.row, (c.column + k) % mr::kColumns }) != 0) break; }
            else if (pick == 3) x.removeBlock (id);
            else if (pick == 7) { for (const auto& s : x.state().blocks) if (s.id == id) { x.setPinned (id, ! s.pinned); break; } }
            else { mr::Link l; l.boundary = c.column; l.fromRow = c.row; l.toRow = pick - 10; x.setLink (l); }
        });
        o.refresh();
    });
}

// ==== one parameter =================================================================
ParamControl::ParamControl (const mr::ParamSpec& s, std::function<void (float)> changed) : spec_ (s), changed_ (std::move (changed))
{
    if (s.unit == mr::Unit::choice)
    {
        for (size_t i = 0; i < s.choices.size(); ++i) list_.addItem (text (s.choices[i]), (int) i + 1);
        list_.onChange = [this] { changed_ ((float) (list_.getSelectedId() - 1)); };
        addAndMakeVisible (list_);
    }
    else if (s.unit == mr::Unit::onOff)
    {
        toggle_.onClick = [this] { changed_ (toggle_.getToggleState() ? 1.0f : 0.0f); };
        addAndMakeVisible (toggle_);
    }
    else
    {
        knob_.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        knob_.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
        knob_.setNormalisableRange ({ (double) s.min, (double) jmax (s.max, s.min + 1.0e-6f), 0.0, (double) jmax (0.01f, s.skew) });
        knob_.setTextBoxStyle (Slider::TextBoxBelow, false, 96, 24);
        knob_.textFromValueFunction = [this] (double v) { return format (spec_, v); };
        knob_.valueFromTextFunction = [this] (const String& t) { return device::parse (spec_, t).value_or (knob_.getValue()); }; knob_.range = format (s, s.min) + " to " + format (s, s.max);
        knob_.setDoubleClickReturnValue (true, s.def);
        knob_.onValueChange = [this] { changed_ ((float) knob_.getValue()); }; knob_.onMenu = [this] { if (onMenu) onMenu(); };
        addAndMakeVisible (knob_);
    }
    for (Component* c : std::initializer_list<Component*> { &knob_, &list_, &toggle_ }) c->setTitle (text (s.name));
}

void ParamControl::setHue (Colour c)
{
    knob_.setColour (Slider::rotarySliderFillColourId, c);
    toggle_.setColour (ToggleButton::tickColourId, c);
}

void ParamControl::set (float v)
{
    if (spec_.unit == mr::Unit::choice) list_.setSelectedId (roundToInt (v) + 1, dontSendNotification);
    else if (spec_.unit == mr::Unit::onOff) toggle_.setToggleState (v >= 0.5f, dontSendNotification);
    else if (! knob_.isMouseButtonDown()) { knob_.setValue (v, dontSendNotification); knob_.updateText(); }
}

Rectangle<float> ParamControl::FootDial::number() const { return foot ? getLocalBounds().toFloat().withTrimmedLeft (40.0f).withTrimmedTop ((float) getHeight() * 0.5f) : Rectangle<float>(); }
void ParamControl::FootDial::paint (Graphics& g)
{
    if (! foot) { Slider::paint (g); return; } auto a = getLocalBounds().toFloat(); const auto d = a.removeFromLeft (34.0f); a.removeFromLeft (6.0f); const bool lit = isMouseOverOrDragging() || hasKeyboardFocus (true); const double zero = getMinimum() < 0.0 && getMaximum() > 0.0 ? valueToProportionOfLength (0.0) : 0.0;
    theme::dial (g, d.getCentre(), 16.0f, (float) valueToProportionOfLength (getValue()), (float) zero, isEnabled() ? 1.0f : 0.4f); if (hasKeyboardFocus (true)) theme::keysHere (g, getLocalBounds().toFloat(), theme::fieldRadius);
    const float mid = a.getCentreY(); theme::write (g, getTitle(), a.withTop (mid - 17.0f).withHeight (16.0f), theme::caption(), lit ? theme::ink : theme::dim); if (! typing()) theme::write (g, getTextFromValue (getValue()), a.withTop (mid).withHeight (18.0f), theme::bodyStrong(), theme::ink);
}
void ParamControl::setFoot()
{
    foot_ = true; if (spec_.unit == mr::Unit::choice || spec_.unit == mr::Unit::onOff) return; knob_.foot = true; knob_.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
}
int ParamControl::footWidth() const
{
    const int name = (int) std::ceil (GlyphArrangement::getStringWidth (theme::body(), text (spec_.name))); return spec_.unit == mr::Unit::onOff ? 44 + 8 + name + 4 : spec_.unit == mr::Unit::choice ? name + 8 + 88 : 104;
}
int ParamControl::wordWide() const { return (int) std::ceil (GlyphArrangement::getStringWidth (font (13.5f), text (spec_.name))) + 12; }
int ParamControl::named() const { return names > 0 ? names : close_ ? jmin (getWidth() * 38 / 100, (int) std::ceil (GlyphArrangement::getStringWidth (font (13.5f), text (spec_.name))) + 8) : getWidth() * 38 / 100; }
void ParamControl::setRow (bool close)
{
    row_ = true; close_ = close;
    knob_.setSliderStyle (Slider::LinearHorizontal); knob_.setTextBoxStyle (Slider::TextBoxRight, false, 72, 24); knob_.updateText();
}

void ParamControl::resized()
{
    if (foot_) { auto a = getLocalBounds(); knob_.setBounds (a); toggle_.setBounds (a.withWidth (44).withSizeKeepingCentre (44, 30)); list_.setBounds (a.removeFromRight (88).withSizeKeepingCentre (88, 32)); return; }
    if (row_)
    {
        auto a = getLocalBounds().withTrimmedLeft (named());
        knob_.setBounds (a); list_.setBounds (a.reduced (0, 2)); toggle_.setBounds (a.removeFromRight (44));
        return;
    }
    auto r = getLocalBounds(); r.removeFromTop (22);
    knob_.setBounds (r);
    list_.setBounds (r.withSizeKeepingCentre (jmin (150, r.getWidth() - 12), 34).translated (0, -8));
    toggle_.setBounds (r.withSizeKeepingCentre (40, 30).translated (0, -8));
}

void ParamControl::paint (Graphics& g)
{
    if (foot_) { if (spec_.unit == mr::Unit::onOff) theme::write (g, text (spec_.name), getLocalBounds().toFloat().withTrimmedLeft (52.0f), theme::body(), theme::dim); else if (spec_.unit == mr::Unit::choice) theme::write (g, text (spec_.name), getLocalBounds().toFloat(), theme::body(), theme::dim); return; }
    g.setColour (theme::dim); g.setFont (font (13.5f));
    if (row_) g.drawFittedText (text (spec_.name), getLocalBounds().removeFromLeft (named()).withTrimmedRight (close_ ? 2 : 8), Justification::centredLeft, 1, 0.8f);
    else g.drawFittedText (text (spec_.name), getLocalBounds().removeFromTop (20), Justification::centred, 1, 0.75f);
}

// ==== block panel =====================================================================
BlockPanel::BlockPanel (RigEditor& o) : owner_ (o)
{
    setTitle ("Chosen effect"); setMouseClickGrabsKeyboardFocus (false);
    on_.onClick = [this] { const bool v = on_.getToggleState(); owner_.rig.edit ([&] (mr::Engine& x) { x.setEnabled (sel_.block, v); }); owner_.refresh(); };
    file_.setButtonText (ko ("Load file")); file_.onClick = [this] { chooseFile(); };
    swap_.setButtonText (ko ("Replace")); swap_.setTooltip (ko ("Another effect in the same place (R)")); swap_.onClick = [this] { owner_.openPicker (sel_.cell); };
    remove_.setButtonText (ko ("Delete"));
    remove_.onClick = [this]
    {
        const auto s = sel_;
        owner_.rig.edit ([&] (mr::Engine& x) { if (s.kind == Selection::Kind::link) x.removeLink (s.boundary, s.from, s.to); else x.removeBlock (s.block); });
        owner_.select ({}); owner_.refresh();
    };
    more_.onClick = [this] { if (device_ != nullptr && device_->ctx.info().instrument) { page_ = ! page_; if (page_) owner_.roomForPage(); rebuild(); show (sel_); owner_.resized(); owner_.repaint(); return; } open_ = ! open_; if (device_ != nullptr) { rebuild(); show (sel_); return; } more_.setToggleState (open_, dontSendNotification); drawer_.target = open_ ? 1.0f : 0.0f; resized(); };
    drawer_.stiffness = 300.0f; drawer_.damping = 27.0f;
    pin_.setTooltip ("Stays in the rig as it is when you change presets");
    pin_.onClick = [this] { const auto* b = owner_.block (sel_.block); if (b == nullptr) return; const bool on = ! b->pinned; owner_.rig.edit ([&] (mr::Engine& x) { x.setPinned (sel_.block, on); }); owner_.refresh(); owner_.message (on ? title_ + " stays when you change presets" : title_ + " changes with the preset again"); };
    on_.setTitle ("Effect on"); on_.setTooltip ("On or off (Space in the rig)");
    retry_.setButtonText ("Try again"); theme::role (retry_, theme::Role::primary); retry_.onClick = [this] { owner_.notices().retry (sel_.block); };
    for (const bool next : { false, true })
    {
        auto& b = next ? forth_ : back_; b = std::make_unique<SignButton> (next ? SignButton::Sign::forth : SignButton::Sign::back, next ? "Next one of this kind" : "Previous one of this kind"); b->onClick = [this, next] { owner_.stepEffect (next ? 1 : -1); }; b->setMouseClickGrabsKeyboardFocus (false);
    }
    for (auto* c : std::initializer_list<Component*> { &on_, &swap_, &remove_, &file_, &more_, &pin_, &view_, &retry_, back_.get(), forth_.get() }) addChildComponent (c);
    int order = 1000; for (auto* b : std::initializer_list<Button*> { &on_, &retry_, &swap_, &file_, &more_, &pin_, &remove_ }) { b->setMouseClickGrabsKeyboardFocus (false); b->setExplicitFocusOrder (++order); } on_.setExplicitFocusOrder (1); back_->setExplicitFocusOrder (3); forth_->setExplicitFocusOrder (4); view_.setExplicitFocusOrder (900); view_.setWantsKeyboardFocus (false);      // the switch, the device, then what is done with it
    view_.setViewedComponent (&inside_, false); view_.setScrollBarsShown (true, false); view_.setScrollBarThickness (8);
}

void BlockPanel::show (const Selection& s)
{
    const auto* b = s.kind == Selection::Kind::block ? owner_.block (s.block) : nullptr;
    const std::string id = b != nullptr ? b->effectId : std::string();
    const bool same = s.kind == sel_.kind && id == effectId_ && s.block == sel_.block && s.boundary == sel_.boundary && s.from == sel_.from && s.to == sel_.to;
    sel_ = s; effectId_ = id;
    if (! same || (b != nullptr && wholeMix_ == nullptr && needsWholeMix (*b, owner_.def (id)))) { rebuild(); owner_.repaint(); }
    if (b != nullptr)
    {
        on_.setToggleState (b->enabled, dontSendNotification); pin_.setToggleState (b->pinned, dontSendNotification); pin_.setButtonText (b->pinned ? "Stays" : "Stay");
        for (size_t i = 0; i < rows_.size() && i < controls_.size(); ++i) if (rows_[i] < (int) b->values.size()) controls_[i]->set (b->values[(size_t) rows_[i]]);
        if (wholeMix_ != nullptr) wholeMix_->set (b->mix * 100.0f); if (level_ != nullptr) level_->set (b->levelDb);
        if (device_ != nullptr)
        {
            int now = -1; for (int i = 0; i < (int) sounds_.size() && now < 0; ++i) { const auto& x = sounds_[(size_t) i]; bool same_ = std::abs (x.levelDb - b->levelDb) < 0.05f && x.values.size() == b->values.size(); for (size_t k = 0; same_ && k < x.values.size(); ++k) same_ = std::abs (x.values[k] - b->values[k]) <= 1.0e-3f * jmax (1.0f, std::abs (x.values[k])); if (same_) now = i; }
            device_->start = now; device_->refresh();
        }
        fileName_ = b->resource.empty() ? (effectId_.starts_with ("synth.") ? String ("Built-in sounds. Load file takes your own ") + String (fileKind (effectId_)).replace ("*", "").replace (";", " or ") : ko ("No file yet")) : File::createFileWithoutCheckingPath (text (b->resource).trimStart().upToFirstOccurrenceOf ("|", false, false).upToFirstOccurrenceOf ("\n", false, false)).getFileName() + (text (b->resource).trim().containsChar ('\n') && effectId_.starts_with ("synth.") ? " and more" : "");
        if (device_ != nullptr && takesFile (id)) device_->say (fileName_ + "\n" + about_);
        mark();
        if (! same || b->values != drawn_) if (const auto* d = owner_.def (id); d != nullptr && ! d->info.instrument) { drawn_ = b->values; preview_.request (d, b->values); }
    }
    repaint();
}

void BlockPanel::add (const mr::ParamSpec& s, float value, std::function<void (float)> fn, int index)
{
    auto c = std::make_unique<ParamControl> (s, std::move (fn));
    c->set (value);
    if (index >= 0)
        c->onMenu = [this, index] { paramMenu (index); };
    inside_.addAndMakeVisible (*c);
    controls_.push_back (std::move (c));
}

// The mix around the whole block is only offered where the card has none, or where it does something.
bool BlockPanel::needsWholeMix (const mr::BlockState& b, const mr::EffectDef* d)
{
    const auto one = d != nullptr ? device::cardOf (*d).one : mr::OneMix(); if (d != nullptr && ! one.any() && b.mix == 1.0f) for (const auto& p : d->info.params) if (text (p.name).equalsIgnoreCase ("Mix")) return false;      // it has a dial of that name
    return ! one.any() || (one.kind != mr::OneMix::Kind::around && b.mix != 1.0f);
}
void BlockPanel::lead (int p) { if (device_ == nullptr) return; device_->picked = p; device_->refresh(); }
void BlockPanel::mixMenu() { const auto* d = owner_.def (effectId_); if (d != nullptr && device::cardOf (*d).mix >= 0) paramMenu (device::cardOf (*d).mix); }
void BlockPanel::paramMenu (int index)
{
            PopupMenu m, macro;
            for (int i = 0; i < 6; ++i) macro.addItem (10 + i, ko ("Macro ") + String (i + 1));
            m.addSubMenu (ko ("Assign to macro (DAW automation)"), macro);
            m.addItem (2, ko ("Type a value..."));
            m.addItem (3, ko ("Reset"));
            m.addSeparator();
            m.addItem (1, ko ("MIDI learn: click, then move a knob on your controller"));
            m.showMenuAsync (PopupMenu::Options().withMousePosition(), [safe = SafePointer<BlockPanel> (this), index] (int pick)
            {
                if (safe == nullptr || pick == 0) return;
                if (pick == 2 || pick == 3)
                {
                    const auto* b = safe->owner_.block (safe->sel_.block); const auto* d = b != nullptr ? safe->owner_.def (b->effectId) : nullptr; if (d == nullptr) return;
                    const auto& card = device::cardOf (*d); const bool made = card.made && index == card.mix; const auto spec = card.def->info.params[(size_t) index]; const auto id = b->id; const float stands = made ? 100.0f * safe->owner_.mixOf (*b) : index < (int) b->values.size() ? b->values[(size_t) index] : spec.def;
                    const auto apply = [safe, id, index, spec, made] (double v) { if (safe == nullptr) return; const float to = (float) jlimit ((double) spec.min, (double) spec.max, v); if (made) safe->owner_.setMixOf (id, 0.01f * to); else safe->owner_.rig.edit ([&] (mr::Engine& x) { x.setParameter (id, index, to); }); safe->owner_.refresh(); };
                    if (pick == 3) { apply (spec.def); return; }
                    // Where the number stands; a value that stands nowhere is asked for in a window.
                    if (safe->device_ != nullptr && safe->device_->typeNumber (index)) return;
                    for (size_t i = 0; i < safe->rows_.size() && i < safe->controls_.size(); ++i) if (safe->rows_[i] == index && device::isDial (spec))
                    {
                        if (d->info.instrument) { safe->page_ = true; safe->rebuild(); safe->show (safe->sel_); safe->owner_.resized(); return; }      // every one of its settings is on the panel
                        if (! safe->open_) { safe->open_ = true; safe->more_.setToggleState (true, dontSendNotification); safe->drawer_.snap (1.0f); safe->view_.setVisible (true); safe->view_.setAlpha (1.0f); safe->view_.setTransform ({}); safe->resized(); }
                        safe->view_.setViewPosition (0, jmax (0, (int) i * 38 - 38)); safe->controls_[i]->type(); return;
                    }
                    return;
                }
                const auto* d = safe->owner_.def (safe->effectId_); const int param = d != nullptr && index == device::cardOf (*d).mix ? device::cardOf (*d).binding() : index;
                if (pick == 1) { safe->owner_.rig.learnMidi (safe->sel_.block, param); safe->owner_.message (ko ("Waiting for a MIDI controller")); return; }
                safe->owner_.rig.assignMacro (pick - 10, safe->sel_.block, param);
                safe->owner_.message (ko ("Macro ") + String (pick - 9) + ko (" assigned"));
            });
}

std::unique_ptr<device::DeviceView> BlockPanel::makeDevice (const mr::BlockState& b, const mr::EffectDef& d)
{
    device::Context x; const auto id = b.id; const auto& card = device::cardOf (d); x.def = card.def; x.mix = card.mix;
    if (card.one.kind == mr::OneMix::Kind::levels) { x.levels = card.one.wet; x.levels.push_back (card.one.dry); } else if (card.made && card.one.own >= 0) x.levels = { card.one.own };
    x.get = [this, id, &d, &card] (int p) { const auto* now = owner_.block (id); if (card.made && p == card.mix) return now != nullptr ? 100.0f * owner_.mixOf (*now) : card.def->info.params[(size_t) p].def; return now != nullptr && p < (int) now->values.size() ? now->values[(size_t) p] : d.info.params[(size_t) p].def; };
    x.set = [this, id, &card] (int p, float v)
    {
        if (card.made && p == card.mix) { owner_.setMixOf (id, 0.01f * v); return; }
        // Into the copy first, so that the device sees its own change at once.
        for (auto& now : owner_.state.blocks) if (now.id == id && p < (int) now.values.size()) now.values[(size_t) p] = v;
        owner_.rig.edit ([&] (mr::Engine& e) { e.setParameter (id, p, v); });
    };
    x.step = [this] (bool begins) { owner_.rig.edit ([&] (mr::Engine& e) { if (begins) e.beginStep(); else e.endStep(); }); };
    x.menu = [this] (int p) { paramMenu (p); };
    x.enabled = [this, id] { const auto* now = owner_.block (id); return now == nullptr || now->enabled; };
    x.setEnabled = [this, id] (bool on) { owner_.rig.edit ([&] (mr::Engine& e) { e.setEnabled (id, on); }); owner_.refresh(); };
    const auto level = [this, id] (int after) { const auto* now = owner_.block (id); return now != nullptr && owner_.sounding() && owner_.pace() != Effort::Pace::still ? owner_.rig.meters().grid[(size_t) now->cell.row][(size_t) (now->cell.column + after)].load() : 0.0f; };
    x.levelIn = [level] { return level (0); }; x.levelOut = [level] { return level (1); };
    x.readout = [this, id] (const char* name)
    {
        return owner_.rig.edit ([&] (mr::Engine& e)
        {
            if (const auto* fx = e.effectFor (id)) for (int i = 0; i < fx->numReadouts(); ++i) if (String (fx->readoutName (i)).equalsIgnoreCase (name)) return fx->readout (i);
            return std::numeric_limits<float>::quiet_NaN();
        });
    };
    x.desk = &owner_.rig.keys; x.struck = [this] { if (owner_.dead()) owner_.noSound(); };
    x.down = [this] (int note) { return owner_.rig.keyDown (note); };
    x.picture = [this] (std::vector<float>& wet, std::vector<float>& dry)
    {
        auto p = preview_.latest(); wet = std::move (p.y); dry = std::move (p.dry);
        return p.kind == Preview::Kind::wave ? device::Context::Picture::wave : p.kind == Preview::Kind::response ? device::Context::Picture::response : p.kind == Preview::Kind::decay ? device::Context::Picture::decay : device::Context::Picture::none;
    };
    if (d.info.instrument) inside (x, id);
    return d.info.instrument && page_ ? device::makePage (std::move (x)) : device::DeviceView::create (std::move (x));
}

// What the page of an instrument needs beside its dials: what is made in it, its files, and a way to ask for them.
void BlockPanel::inside (device::Context& x, mr::BlockId id)
{
    x.data = [this, id] { return owner_.rig.edit ([&] (mr::Engine& e) { for (const auto& b : e.state().blocks) if (b.id == id) return b.data; return std::string(); }); };
    x.resource = [this, id] { return owner_.rig.edit ([&] (mr::Engine& e) { for (const auto& b : e.state().blocks) if (b.id == id) return b.resource; return std::string(); }); };
    x.setData = [this, id] (const std::string& t, bool drag) { std::string why; const bool ok = owner_.rig.edit ([&] (mr::Engine& e) { return e.setData (id, t, why, drag); }); return ok ? String() : text (why); };
    x.setResource = [this, id] (const std::string& t) { std::string why, more; const bool ok = owner_.rig.edit ([&] (mr::Engine& e) { const bool done = e.setResource (id, t, why); if (const auto* own = dynamic_cast<const mr::OwnWork*> (e.effectFor (id)); done && own != nullptr) more = own->remarks(); return done; }); owner_.refresh(); return ok ? text (more).upToFirstOccurrenceOf ("\n", false, false) : text (why); };
    x.with = [this, id] (const std::function<void (mr::Effect&)>& fn) { owner_.rig.edit ([&] (mr::Engine& e) { if (auto* fx = e.instrumentFor (id)) fn (*fx); }); };
    x.dock = [this] { owner_.showKeys (true); };
    x.tell = [this] (const String& s) { owner_.message (s); }; x.together = [this] (int n) { owner_.rig.edit ([n] (mr::Engine& e) { e.joinSteps (n); }); owner_.refresh(); };
    x.choose = [this] (const String& title, const String& kinds, bool several, std::function<void (const StringArray&)> then)
    {
        chooser_ = std::make_unique<FileChooser> (title, File(), kinds); chooser_->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | (several ? FileBrowserComponent::canSelectMultipleItems : 0), [safe = SafePointer<Component> (device_.get()), then] (const FileChooser& f) { StringArray all; for (const auto& r : f.getResults()) all.add (r.getFullPathName()); if (safe != nullptr && ! all.isEmpty()) { lost::remember (all); then (all); } });
    };
}

void BlockPanel::animate()
{
    // Sixty times a second is enough, whatever the screen can do, and half of it when the sound needs the time.
    const double now = Time::getMillisecondCounterHiRes(); if (now - last_ < (owner_.pace() == Effort::Pace::full || isMouseButtonDown (true) || drawer_.moving() ? 14.0 : 30.0)) return; const float dt = (float) jlimit (0.0, 0.05, (now - last_) / 1000.0); last_ = now;
    if (! isShowing()) return;
    if (device_ != nullptr) { device_->coarse = owner_.pace() != Effort::Pace::full; device_->tick (dt); }
    if (drawer_.moving())
    {
        drawer_.step (dt); view_.setVisible (! rows_.empty() && drawer_.value > 0.02f);
        view_.setTransform (AffineTransform::translation ((1.0f - drawer_.value) * 60.0f, 0.0f)); view_.setAlpha (jlimit (0.0f, 1.0f, drawer_.value));
    }
}

void BlockPanel::rebuild()
{
    naming_.reset(); controls_.clear(); common_.clear(); wholeMix_ = level_ = nullptr; rows_.clear(); device_.reset(); maker_ = {}; title_ = {}; about_ = {}; readouts_ = {}; more_.setTooltip ({});
    const bool isBlock = sel_.kind == Selection::Kind::block, isLink = sel_.kind == Selection::Kind::link;
    const auto id = sel_.block;
    if (isBlock)
        if (const auto* b = owner_.block (id))
        {
            const auto* d = owner_.def (b->effectId);
            if (d != nullptr)
            {
                const auto n = nameOf (d->info); maker_ = {}; title_ = fullName (d->info);
                // What the original is and what it sounds like. How it was made here stands behind All settings.
                about_ = whatItIs (d->info) + "\n" + soundOf (d->info); setTooltip (about_); more_.setTooltip (madeHow (d->info));
                device_ = makeDevice (*b, *d); device_->title = title_; device_->note = about_; addAndMakeVisible (*device_); device_->toBack();
                device_->onStart = [this] (int i) { playStart (i); }; device_->onStartMenu = [this] (int i) { startMenu (i); }; device_->onKeep = [this] { keepStart(); };
                resized(); listStarts();       // the device makes its controls when it is laid out
                // With the list open the card is narrower and shows fewer dials: the list has to hold just those that are not on it then. Counted before the list is there,
                // the two never agreed, and the card was made anew again and again: no dial could be held, and the microphones trembled.
                if (open_ && ! d->info.instrument && ! device_->details().empty()) { listing_ = true; resized(); }
                for (const int i : device_->details())
                {
                    rows_.push_back (i);
                    add (d->info.params[(size_t) i], i < (int) b->values.size() ? b->values[(size_t) i] : d->info.params[(size_t) i].def,
                         [this, id, i] (float v) { owner_.rig.edit ([&] (mr::Engine& x) { x.setParameter (id, i, v); }); }, i);
                    controls_.back()->setRow();
                }
                device_->pop(); listing_ = false;
            }
            else { title_ = ko ("Not in this version"); about_ = text (b->effectId) + "\nReplace it, or open this preset with a newer version"; }
            // In the order of the signal: what it listens to, how hard it is driven, how much of it is heard, how loud it leaves.
            const auto common = [this] (const mr::ParamSpec& s, float v, std::function<void (float)> fn) { auto p = std::make_unique<ParamControl> (s, std::move (fn)); p->setFoot(); p->set (v); addAndMakeVisible (*p); common_.push_back (std::move (p)); };
            if (b->effectId == "vocal.vocoder" || theme::familyOf (b->effectId) == "dynamics")
                common ({ "sidechain", "Listens to", mr::Unit::choice, 0.0f, (float) mr::kRows, 0.0f, 1.0f, { "Itself", "Row 1", "Row 2", "Row 3", "Row 4", "Row 5", "Row 6" } }, (float) (b->sidechainRow + 1), [this, id] (float v) { owner_.rig.edit ([&] (mr::Engine& x) { x.setSidechain (id, roundToInt (v) - 1); });
                    // Some compressors and gates listen to it only when told so.
                    const auto* e = owner_.block (id); const auto* d = e != nullptr ? owner_.def (e->effectId) : nullptr; if (d == nullptr) return;
                    for (int i = 0; i < (int) d->info.params.size(); ++i) if (d->info.params[(size_t) i].id == "sidechain") owner_.rig.edit ([&] (mr::Engine& x) { x.setParameter (id, i, v > 0.5f ? 1.0f : 0.0f); }); });
            // How many volts a pedal or an amp sees. It is taken back behind it, so only the break-up changes.
            if (const auto f = theme::familyOf (b->effectId); f == "drive" || f == "fuzz" || f == "amp") common ({ "input", "Input", mr::Unit::decibel, -24.0f, 12.0f, -6.0f }, b->inputDb, [this, id] (float v) { owner_.rig.edit ([&] (mr::Engine& x) { x.setInput (id, v); }); });
            // A delay or a reverb has its Mix on the card. Two of them would only be there because a preset uses this one too.
            const auto mixed = [&] { if (d == nullptr) return false; if (device::cardOf (*d).one.any()) return true; for (const auto& p : d->info.params) if (text (p.name).equalsIgnoreCase ("Mix")) return true; return false; };
            if (needsWholeMix (*b, d)) { common ({ "mix", mixed() ? "Whole mix" : "Mix", mr::Unit::percent, 0.0f, 100.0f, 100.0f }, b->mix * 100.0f, [this, id] (float v) { owner_.rig.edit ([&] (mr::Engine& x) { x.setMix (id, v / 100.0f); }); }); wholeMix_ = common_.back().get(); }
            common ({ "out", "Output", mr::Unit::decibel, -24.0f, 12.0f, 0.0f }, b->levelDb, [this, id] (float v) { owner_.rig.edit ([&] (mr::Engine& x) { x.setLevel (id, v); }); }); level_ = common_.back().get();
            // Echoes and rooms may ring out after they are switched off.
            if (mr::trailsByDefault (b->effectId)) common ({ "trails", "Ring out", mr::Unit::onOff, 0.0f, 1.0f, 1.0f }, b->trails ? 1.0f : 0.0f, [this, id] (float v) { owner_.rig.edit ([&] (mr::Engine& x) { x.setTrails (id, v > 0.5f); }); });
        }
    if (isLink)
        for (const auto& l : owner_.state.links)
            if (l.boundary == sel_.boundary && l.fromRow == sel_.from && l.toRow == sel_.to)
            {
                setTooltip ({}); maker_ = ko ("Split"); title_ = ko ("Row ") + String (l.fromRow + 1) + ko (" → Row ") + String (l.toRow + 1);
                about_ = ko ("Choose a band to send only that range. The original row keeps the full signal");
                const auto change = [this, key = l] (auto&& fn)
                {
                    owner_.rig.edit ([&] (mr::Engine& x) { for (const auto& now : x.state().links) if (now.boundary == key.boundary && now.fromRow == key.fromRow && now.toRow == key.toRow) { auto n = now; fn (n); x.setLink (n); break; } });
                    owner_.refresh();
                };
                add ({ "gain", "Level", mr::Unit::decibel, -60.0f, 12.0f, 0.0f, 2.2f }, l.gainDb, [change] (float v) { change ([v] (mr::Link& n) { n.gainDb = v; }); });
                add ({ "pan", "Pan", mr::Unit::percent, -100.0f, 100.0f, 0.0f }, l.pan * 100.0f, [change] (float v) { change ([v] (mr::Link& n) { n.pan = v / 100.0f; }); });
                add ({ "band", "Band", mr::Unit::choice, 0.0f, 2.0f, 0.0f, 1.0f, { "Full", "Low", "High" } }, (float) (int) l.band, [change] (float v) { change ([v] (mr::Link& n) { n.band = (mr::Band) roundToInt (v); }); });
                add ({ "split", "Split", mr::Unit::hertz, 40.0f, 8000.0f, 250.0f, 0.3f }, l.crossoverHz, [change] (float v) { change ([v] (mr::Link& n) { n.crossoverHz = v; }); });
                add ({ "invert", "Invert", mr::Unit::onOff, 0.0f, 1.0f, 0.0f }, l.invert ? 1.0f : 0.0f, [change] (float v) { change ([v] (mr::Link& n) { n.invert = v > 0.5f; }); });
            }
    int order = 100; for (auto& c : controls_) { c->setHue (theme::accent); c->setExplicitFocusOrder (++order); } order = 2000; for (auto& c : common_) c->setExplicitFocusOrder (++order); if (device_ != nullptr) device_->setExplicitFocusOrder (2); setWantsKeyboardFocus (title_.isEmpty()); atQuick_ = 0;
    const bool inner = device_ != nullptr && device_->ctx.info().instrument;      // an instrument opens a page of its own
    const bool drawer = open_ && ! inner && ! rows_.empty(); more_.setButtonText (inner ? "Panel" : "All settings"); more_.setToggleState (inner ? page_ : drawer, dontSendNotification); more_.setVisible (inner || ! rows_.empty()); on_.setVisible (isBlock);
    drawer_.snap (drawer ? 1.0f : 0.0f); view_.setTransform ({}); view_.setAlpha (1.0f);
    swap_.setVisible (isBlock); for (auto* b : { back_.get(), forth_.get() }) b->setVisible (isBlock && device_ != nullptr); pin_.setVisible (isBlock); remove_.setVisible (isBlock || isLink); retry_.setVisible (false);
    file_.setVisible (isBlock && takesFile (effectId_)); view_.setVisible (isLink || drawer);
    view_.setViewPosition (0, 0);
    resized(); mark();
}

void BlockPanel::mark()
{
    const auto* bad = sel_.kind == Selection::Kind::block ? owner_.notices().of (sel_.block) : nullptr;
    if (device_ != nullptr && (bad != nullptr || ! takesFile (effectId_))) device_->say (bad != nullptr ? text (bad->reason) : about_);
    if (const bool again = bad != nullptr && Notices::canRetry (*bad); again != retry_.isVisible()) { retry_.setVisible (again); resized(); }
}

void BlockPanel::listStarts()
{
    sounds_.clear(); const auto* d = owner_.def (effectId_); if (d == nullptr || device_ == nullptr) return; const auto& info = d->info; std::vector<device::DeviceView::Start> shown;
    { Sound s; s.name = "Default"; s.levelDb = info.levelDb; for (const auto& p : info.params) s.values.push_back (p.def); shown.push_back ({ s.name, "As the effect comes", false }); sounds_.push_back (std::move (s)); }
    for (const auto* x : startsFor (info.id)) { Sound s; std::string why; s.name = text (x->name); s.levelDb = x->levelDb; if (! startValues (owner_.rig.registry(), *x, s.values, why)) continue; shown.push_back ({ s.name, text (x->use), false }); sounds_.push_back (std::move (s)); }
    const auto mine = MyStarts::of (info); for (int i = 0; i < (int) mine.all.size(); ++i) { const auto& m = mine.all[(size_t) i]; shown.push_back ({ m.name, "Kept by you" + (m.instrument.isEmpty() ? String() : " for " + m.instrument) + ". Right-click for more", true }); sounds_.push_back ({ m.name, m.values, m.levelDb, i }); }
    device_->starts = std::move (shown); device_->startsChanged();
}
void BlockPanel::playStart (int i) { if (! isPositiveAndBelow (i, (int) sounds_.size())) return; const auto s = sounds_[(size_t) i]; owner_.rig.edit ([&] (mr::Engine& e) { owner_.setSound (e, sel_.block, s.values, s.levelDb); }); owner_.refresh(); }
String BlockPanel::playedBy() const { const auto* d = owner_.def (effectId_); return MyStarts::instrumentOf (owner_.state, sel_.block, d != nullptr && d->info.instrument, owner_.rig.inputs().kind); }
void BlockPanel::keepStart()
{
    const auto* b = owner_.block (sel_.block); const auto* d = owner_.def (effectId_); if (b == nullptr || d == nullptr) return; const auto values = b->values; const float level = b->levelDb; const auto who = playedBy();
    // The name is typed where the word stood: Return keeps it, Escape and a click elsewhere leave it.
    const auto mine = MyStarts::of (d->info); naming_ = std::make_unique<TextEditor>(); auto* const field = naming_.get(); field->setTitle ("Name of this sound"); field->setFont (theme::body()); field->setIndents (10, 5); field->setInputRestrictions (32); field->setSelectAllWhenFocused (true); field->setText ("My sound" + (mine.all.empty() ? String() : " " + String (mine.all.size() + 1)), false);
    auto at = device_->keepSpot.withSize (190, 28); at.setX (jmin (at.getX(), device_->keepSpot.getX(), jmax (0, device_->spot.getRight() - at.getWidth()))); device_->addAndMakeVisible (field); field->setBounds (at); field->toFront (true); field->grabKeyboardFocus(); field->selectAll();
    const auto shut = [safe = SafePointer<BlockPanel> (this)] { if (safe == nullptr || safe->naming_ == nullptr) return; const std::shared_ptr<TextEditor> old (std::move (safe->naming_)); old->setVisible (false); MessageManager::callAsync ([old] {}); if (safe->device_ != nullptr && safe->isShowing()) safe->owner_.toRig(); };
    field->onEscapeKey = shut; field->onFocusLost = shut;
    field->onReturnKey = [safe = SafePointer<BlockPanel> (this), d, values, level, who, shut]
    {
        if (safe == nullptr || safe->naming_ == nullptr) return; const auto name = safe->naming_->getText().trim(); shut(); if (name.isEmpty()) return; auto all = MyStarts::of (d->info); all.keep ({ name, values, level, who }); if (! all.save (d->info)) { safe->owner_.message ("This sound could not be kept. Check the disk"); return; }
        safe->listStarts(); safe->show (safe->sel_); safe->owner_.message ("Kept: " + name, "Start with it", [safe, d, name, who] { auto m = MyStarts::of (d->info); m.choose (who, name); m.save (d->info); if (safe != nullptr) safe->owner_.message (fullName (d->info) + " starts with " + name + (who.isEmpty() ? String() : " for " + who) + " from now on"); });
    };
}
void BlockPanel::startMenu (int i)
{
    const auto* d = owner_.def (effectId_); if (d == nullptr || ! isPositiveAndBelow (i, (int) sounds_.size())) return; const auto s = sounds_[(size_t) i]; const auto mine = MyStarts::of (d->info); const auto who = playedBy(), first = mine.firstFor (who); const auto whose = s.own >= 0 && s.own < (int) mine.all.size() ? mine.all[(size_t) s.own].instrument : String(); PopupMenu m; m.addItem (1, "Start with this one" + (who.isEmpty() ? String() : " for " + who), true, first == s.name); if (first.isNotEmpty()) m.addItem (2, "Start as the app suggests"); if (s.own >= 0) { m.addSeparator(); m.addItem (3, "Delete"); }
    m.showMenuAsync (PopupMenu::Options().withMousePosition(), [safe = SafePointer<BlockPanel> (this), d, s, who, whose] (int r) { if (safe == nullptr || r == 0) return; auto all = MyStarts::of (d->info); if (r == 1) all.choose (who, s.name); else if (r == 2) all.choose (who, {}); else all.remove (s.name, whose); all.save (d->info); safe->listStarts(); safe->show (safe->sel_); });
}

void BlockPanel::chooseFile()
{
    if (device_ != nullptr && device_->ctx.info().instrument)
    {
        // The instrument knows where a file of the player's is heard.
        const String kind (fileKind (effectId_)); device_->ctx.choose (kind == "*.syx" ? "Load DX7 voices" : "Load a sound", kind, effectId_ == "synth.sample-keys", [this] (const StringArray& f) { const auto why = device::takeFiles (device_->ctx, f, 0); owner_.message (why.isEmpty() ? "Loaded: " + File (f[0]).getFileName() + (f.size() > 1 ? " and " + String (f.size() - 1) + " more" : String()) : why); owner_.refresh(); }); return;
    }
    const String kind (fileKind (effectId_)); chooser_ = std::make_unique<FileChooser> (kind == "*.nam" ? "Load NAM" : kind == "*.syx" ? "Load DX7 voices" : effectId_.starts_with ("synth.") ? "Load a sound" : "Load IR", File(), kind);
    chooser_->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<BlockPanel> (this), id = sel_.block] (const FileChooser& f)
    {
        if (safe == nullptr || f.getResult() == File()) return;
        std::string error;
        const bool ok = safe->owner_.rig.edit ([&] (mr::Engine& x) { return x.setResource (id, f.getResult().getFullPathName().toStdString(), error); });
        safe->owner_.message (ok ? ko ("Loaded: ") + f.getResult().getFileName() : ko ("Could not open. ") + text (error));
        safe->owner_.refresh();
    });
}

void BlockPanel::tick()
{
    if (device_ != nullptr && ! device_->getBounds().isEmpty()) { if (device_->details() == rows_) agrees_ = 0; else if (++agrees_ < 4) { rebuild(); return; } }      // in another size more or fewer of its dials have room; never for ever
    if (preview_.version != seen_) { seen_ = preview_.version; if (device_ != nullptr) device_->repaint(); }
    if (device_ != nullptr || sel_.kind != Selection::Kind::block || theme::familyOf (effectId_) != "dynamics") return;
    const auto now = owner_.rig.edit ([&] (mr::Engine& x)
    {
        String s;
        if (const auto* e = x.effectFor (sel_.block)) for (int i = 0; i < jmin (2, e->numReadouts()); ++i) s << (i > 0 ? "   " : "") << text (e->readoutName (i)) << " " << String (e->readout (i), 1);
        return s;
    });
    if (now != readouts_) { readouts_ = now; repaint(); }
}

// Only a split has words of its own at the left; an effect says itself what it is.
Rectangle<int> BlockPanel::side() const { const auto a = beyond.subtractedFrom (getLocalBounds()).reduced (theme::pad); return device_ != nullptr ? a.withWidth (jmin (520, a.getWidth() / 2)).withHeight (100) : a.withWidth (jlimit (240, 300, a.getWidth() / 5)); }
light::Hue BlockPanel::hue() const { const auto* d = owner_.def (effectId_); return d != nullptr ? device::Reaction::readsOf (d->info).hue : light::Hue::steel; }

void BlockPanel::resized()
{
    using namespace theme; const auto whole = getLocalBounds(), inner = beyond.subtractedFrom (whole).reduced (pad); auto r = inner;
    auto bar = r.removeFromBottom (control); r.removeFromBottom (space::l); remove_.setBounds (bar.withWidth (72));
    if (sel_.kind == Selection::Kind::link)
    {
        r.removeFromLeft (side().getWidth() + space::xxl); view_.setBounds (r.withTrimmedTop (space::s)); const int n = (int) controls_.size(), cw = jmin (170, r.getWidth() / jmax (1, n));
        for (int i = 0; i < n; ++i) controls_[(size_t) i]->setBounds (i * cw, 0, cw, 132);
        inside_.setSize (jmax (1, n * cw), 132); return;
    }
    // Below, in one line: what is done with the effect, and what every effect has.
    for (auto* b : { &retry_, &swap_, &file_, &more_, &pin_, &remove_ }) if (b->isVisible()) { b->setBounds (bar.removeFromLeft (b == &remove_ ? 72 : b == &more_ ? 104 : b == &pin_ ? 68 : 88)); bar.removeFromLeft (space::s); }
    // What every effect has stands at the right edge; in a narrow window the dials come closer together, their numbers stay.
    bar.removeFromLeft (space::m); int dials = 0, fixed = 0; for (auto& c : common_) { fixed += space::m; if (const int w = c->footWidth(); w == 104) ++dials; else fixed += w; }
    if (! common_.empty()) { const int each = dials > 0 ? jlimit (78, 112, (bar.getWidth() - fixed) / dials) : 0; int whole_ = fixed + each * dials; auto right = bar.removeFromRight (jmin (bar.getWidth(), whole_)); for (auto& c : common_) { right.removeFromLeft (space::m); const int w = c->footWidth(); c->setBounds (right.removeFromLeft (w == 104 ? each : w).expanded (0, 2)); } }
    const bool drawer = (listing_ || (open_ && ! rows_.empty())) && (device_ == nullptr || ! device_->ctx.info().instrument);
    // The card stays as it is and all its dials with it: the list takes the place of the large scale. A bar that is long can be set finely.
    const auto list = [&] (Rectangle<int> d)
    {
        view_.setBounds (d); const int w = view_.getWidth() - 14; int names = 60; for (auto& c : controls_) names = jmax (names, c->wordWide()); for (auto& c : controls_) c->names = jmin (names, w * 38 / 100);      // the names take what they need, the bars all the rest
        for (size_t i = 0; i < controls_.size(); ++i) controls_[i]->setBounds (0, (int) i * 38, w, 36);
        inside_.setSize (jmax (1, w), jmax (1, (int) controls_.size() * 38));
    };
    if (drawer && device_ == nullptr) list (r.removeFromRight (r.getWidth() / 2));
    if (device_ != nullptr)
    {
        // The light of the effect reaches the edge of the surface and shines behind the line below.
        const int right = whole.getRight(); const bool turns = std::exchange (device_->listed, drawer) != drawer; device_->setTransform ({}); device_->margin = { r.getY(), 0, whole.getBottom() - r.getBottom(), right - r.getRight() }; const Rectangle<int> now (r.getX(), 0, right - r.getX(), whole.getBottom());
        if (device_->getBounds() == now) device_->resized(); else device_->setBounds (now); if (turns) device_->repaint(); if (drawer) list (r.withTrimmedLeft (device_->listFrom())); on_.setBounds (device_->spot + now.getPosition());
        const auto at = on_.getBounds().withSizeKeepingCentre (on_.getWidth(), 32); forth_->setBounds (at.getX() - 12 - 32, at.getY(), 32, 32); back_->setBounds (forth_->getX() - 32, at.getY(), 32, 32);
    }
    else on_.setBounds (inner.withTrimmedLeft (side().getWidth() - 42).withSize (42, 24));
}

static const struct { const char* category; const char* name; } kQuick[] { { "overdrive", "Drive" }, { "amp", "Amp" }, { "cab", "Cabinet" }, { "compressor", "Compressor" }, { "eq", "EQ" }, { "modulation", "Modulation" }, { "delay", "Delay" }, { "reverb", "Reverb" } };
std::array<Rectangle<float>, 8> BlockPanel::quick() const
{
    std::array<Rectangle<float>, 8> r; if (title_.isNotEmpty()) return r; const auto a = beyond.subtractedFrom (getLocalBounds()).toFloat().reduced ((float) theme::pad); const int cols = a.getWidth() > 760.0f ? 8 : 4, rows = 8 / cols; const float d = jlimit (40.0f, 76.0f, jmin (a.getWidth() / ((float) cols * 1.55f), (a.getHeight() - 70.0f) / (float) rows - 40.0f)), w = d * 1.50f, h = d + 26.0f + 14.0f; const float x0 = a.getCentreX() - w * (float) (cols - 1) * 0.5f - d * 0.5f, y0 = a.getCentreY() - h * (float) rows * 0.5f + 26.0f;
    for (int i = 0; i < 8; ++i) r[(size_t) i] = { x0 + w * (float) (i % cols), y0 + h * (float) (i / cols), d, d + 26.0f }; return r;
}
bool BlockPanel::takeKeys()
{
    if (title_.isEmpty()) { grabKeyboardFocus(); return true; }
    // The first dial of the device; without one, whatever comes first.
    const std::function<Component* (Component&, bool)> first = [&first] (Component& in, bool dials) -> Component* { std::vector<Component*> all; for (auto* c : in.getChildren()) if (c->isVisible() && c->isEnabled()) all.push_back (c); std::stable_sort (all.begin(), all.end(), [] (auto* a, auto* b) { return a->getY() != b->getY() ? a->getY() < b->getY() : a->getX() < b->getX(); }); for (auto* c : all) { if (dials ? dynamic_cast<device::Turn*> (c) != nullptr : c->getWantsKeyboardFocus()) return c; if (auto* f = first (*c, dials)) return f; } return nullptr; };
    auto* c = device_ != nullptr ? first (*device_, true) : view_.isVisible() ? first (inside_, true) : nullptr; if (c == nullptr) c = first (*this, false); if (c == nullptr) return false; c->grabKeyboardFocus(); return true;
}
bool BlockPanel::keyPressed (const KeyPress& k)
{
    if (title_.isNotEmpty() || k.getModifiers().isAnyModifierKeyDown()) return false; const auto q = quick(); const int cols = q[1].getY() == q[7].getY() ? 8 : 4; int to = atQuick_;
    if (k.isKeyCode (KeyPress::returnKey)) { owner_.openCategory (kQuick[atQuick_].category); return true; }
    if (k.isKeyCode (KeyPress::leftKey)) --to; else if (k.isKeyCode (KeyPress::rightKey)) ++to; else if (k.isKeyCode (KeyPress::upKey)) to -= cols; else if (k.isKeyCode (KeyPress::downKey)) to += cols; else return false;
    if (isPositiveAndBelow (to, 8)) atQuick_ = to; repaint(); return true;
}
void BlockPanel::mouseMove (const MouseEvent& e) { int at = -1; const auto q = quick(); for (int i = 0; i < 8; ++i) if (q[(size_t) i].expanded (8.0f, 4.0f).contains (e.position)) at = i; if (at != overQuick_) { overQuick_ = at; setMouseCursor (at >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); } }
void BlockPanel::mouseExit (const MouseEvent&) { if (overQuick_ >= 0) { overQuick_ = -1; repaint(); } }
void BlockPanel::mouseDown (const MouseEvent& e) { mouseMove (e); if (overQuick_ >= 0) owner_.openCategory (kQuick[overQuick_].category); }

void BlockPanel::paint (Graphics& g)
{
    if (title_.isEmpty())
    {
        const auto places = quick(); const auto a = places.front().getUnion (places.back()); const bool cell = sel_.kind == Selection::Kind::cell; theme::write (g, cell ? "What goes here?" : "What do you need?", a.withY (a.getY() - 52.0f).withHeight (32.0f), theme::title(), theme::ink, Justification::centred);
        for (size_t i = 0; i < places.size(); ++i) { const auto r = places[i]; const bool over = (int) i == overQuick_; auto t = r; const auto sign = t.removeFromTop (r.getHeight() - 26.0f); device::signOf (g, sign.reduced (over ? 0.0f : 3.0f), kQuick[i].category); if (hasKeyboardFocus (false) && (int) i == atQuick_) theme::keysHere (g, sign.expanded (4.0f), sign.getWidth() * 0.36f); g.setColour (over ? theme::ink : theme::dim); g.setFont (over ? theme::bodyStrong() : theme::body()); g.drawText (kQuick[i].name, t.expanded (12.0f, 0.0f), Justification::centredBottom); }
        return;
    }
    if (device_ != nullptr) return;
    using namespace theme; auto s = side(); s.removeFromBottom (common_.empty() ? control + space::l : control + 2 * space::l + control * (int) common_.size());
    g.setColour (dim); g.setFont (body()); g.drawText (maker_, s.removeFromTop (24).withTrimmedRight (52), Justification::centredLeft, true); s.removeFromTop (space::xs);
    const auto big = theme::title(); const bool two = GlyphArrangement::getStringWidth (big, title_) > (float) s.getWidth();
    g.setColour (ink); g.setFont (big); g.drawFittedText (title_, s.removeFromTop (two ? 62 : 32), Justification::centredLeft, 2, 0.8f); s.removeFromTop (space::xs);
    g.setColour (faint); g.setFont (caption()); g.drawFittedText (file_.isVisible() ? fileName_ : readouts_.isNotEmpty() ? readouts_ : about_, s.removeFromTop (36), Justification::topLeft, 2, 0.9f);
}

// ==== the tuner ===========================================================================
void TunerView::paint (Graphics& g)
{
    const auto a = getLocalBounds().toFloat(); DropShadow (Colours::black.withAlpha (0.45f), 24, { 0, 8 }).drawForPath (g, theme::smooth (a.reduced (16.0f), theme::panelRadius)); auto r = a.reduced (16.0f); theme::fill (g, r, theme::panelRadius, theme::lift); r = r.reduced (24.0f, 16.0f);
    const bool fine = valid_ && std::abs (cents_) < 3.0f; auto line = r.removeFromBottom (44.0f);
    if (valid_) theme::write (g, MidiMessage::getMidiNoteName (note_, true, false, 4), r, theme::display (72.0f), fine ? theme::good : theme::ink, Justification::centred); else theme::write (g, "Play a string", r, theme::title(), theme::dim, Justification::centred);
    const auto bar = line.removeFromTop (18.0f); for (int i = -25; i <= 25; ++i) { const bool mid = i == 0; g.setColour (Colours::white.withAlpha (mid ? 1.0f : i % 5 == 0 ? 0.55f : 0.30f)); const float h = mid ? 18.0f : i % 5 == 0 ? 12.0f : 8.0f; g.fillRect (bar.getCentreX() + bar.getWidth() * 0.5f * (float) i / 25.0f - 1.0f, bar.getBottom() - h, 2.0f, h); }
    if (valid_) { g.setColour (fine ? theme::good : theme::ink); g.fillRoundedRectangle (Rectangle<float> (4.0f, 24.0f).withCentre ({ bar.getCentreX() + bar.getWidth() * 0.5f * jlimit (-1.0f, 1.0f, cents_ / 50.0f), bar.getBottom() - 10.0f }), 2.0f); }
    theme::write (g, ! valid_ ? String() : fine ? String ("In tune") : String (roundToInt (std::abs (cents_))) + (cents_ < 0.0f ? " cents flat" : " cents sharp"), line, theme::body(), theme::dim, Justification::centred);
}

// ==== editor ==============================================================================
namespace { constexpr int kPlaces[] { RigEditor::rigPlace, RigEditor::playPlace, RigEditor::loopPlace, RigEditor::drumPlace, RigEditor::recordPlace }; }   // in the order of the switch at the top

RigEditor::RigEditor (RigProcessor& p) : AudioProcessorEditor (p), rig (p), grid_ (*this), blockPanel_ (*this), library_ (*this)
{
    p.ahead(); using Make = std::unique_ptr<Panel> (*) (RigEditor&);
    for (const Make make : { &makeLooperPanel, &makeDrumPanel, &makeStagePanel, &makeRecorderPanel, &makeSetupPanel }) pages_.push_back (make (*this));
    browser_ = makeRigBrowser (*this); welcome_ = makeWelcomePanel (*this); master_ = std::make_unique<MasterPanel> (*this);
    compare_ = makeComparePanel (*this); path_ = makeNoSoundPanel (*this); addChildComponent (*compare_); addChildComponent (*path_);
    level_ = makeLevelPanel (*this); addChildComponent (*level_);
    ask_.setTooltip ("No sound? Follows the signal and says where it ends"); theme::role (ask_, theme::Role::bare); ask_.onClick = [this] { showPath (! path_->isVisible()); };
    versus_.setButtonText ("Compare"); versus_.setTooltip ("Play a phrase once and hear two rigs on it, equally loud"); theme::role (versus_, theme::Role::bare); versus_.onClick = [this] { if (comparing()) compare_->cancel ("Nothing was changed"); else compare_->begin(); };
    ask_.setTitle ("No sound?"); free_.setButtonText ("Hands free"); free_.setTooltip ("Play a phrase once: it goes round while you turn knobs and try presets (Shift+Space)"); theme::role (free_, theme::Role::bare); free_.onClick = [this] { compare_->beginFree(); };
    for (auto* b : { &ask_, &versus_, &free_ }) { b->setMouseClickGrabsKeyboardFocus (false); addAndMakeVisible (b); }
    keysPanel_ = makeKeysPanel (*this); addAndMakeVisible (keysSign_); keysSign_.setMouseClickGrabsKeyboardFocus (false); keysSign_.setTooltip ("Keys: play the instruments, arpeggio, steps, MIDI. With an instrument in the rig the letters A to P play it at any time"); keysSign_.onClick = [this] { showKeys (! keysSign_.getToggleState() || tab_ == settingsPlace); };
    setLookAndFeel (&look_.get());
    for (const auto& d : rig.registry().all()) defs_.emplace (d->info.id, d.get());

    name_.onClick = [this] { showPresets (! showsPresets()); };
    name_.onHold = [this] (bool on) { if (on && comparing()) return false; const bool ok = browser_->compare (on); if (ok) refresh(); return ok; };
    name_.setTooltip (ko ("Browse and save presets. Hold it, or the key O, to hear the original"));
    before_.setTooltip ("Previous preset (Page up or [)"); before_.onClick = [this] { stepPreset (-1); }; next_.setTooltip ("Next preset (Page down or ]). The key \\ plays the last sound again"); next_.onClick = [this] { stepPreset (1); };
    undo_.setTooltip (theme::keys (ko ("Undo (Ctrl+Z)"))); undo_.onClick = [this] { undo(); };
    redo_.setTooltip (theme::keys (ko ("Redo (Ctrl+Y)"))); redo_.onClick = [this] { undo (true); };
    tap_.setButtonText (ko ("Tap")); tap_.setTooltip (ko ("Tap in time to set the tempo")); tap_.onClick = [this] { rig.edit ([] (mr::Engine& x) { x.tapTempo (Time::getMillisecondCounterHiRes() / 1000.0); }); };
    tuner_.setButtonText (ko ("Tuner")); tuner_.onClick = [this] { tuning_ = ! tuning_; rig.edit ([&] (mr::Engine& x) { x.setTunerActive (tuning_); }); tuner_.setToggleState (tuning_, dontSendNotification); tunerView_.setVisible (tuning_ && tab_ != playPlace); lower(); resized(); }; tuner_.setTooltip ("Tuner (T)");
    list_.onClick = [this] { borrowed_ = false; if (tab_ == rigPlace && ! presets_) showLibrary (! library_.isVisible()); else showPresets (! showsPresets()); };
    lists_.field = theme::panel; lists_.setItems ({ "Presets", "Effects" }); lists_.onPick = [this] (int i) { const auto from = i == 0 ? library_.words() : browser_->words(); if (from.isNotEmpty() && showsPresets() == (i != 0)) { if (i == 0) searchPresets (from); else searchEffects (from); } else if (i == 0) showPresets (true); else showLibrary (true); }; addChildComponent (lists_);
    addAndMakeVisible (corner_); corner_.setMouseClickGrabsKeyboardFocus (false); corner_.onClick = [this] { pressMeters(); }; corner_.onMenu = [this] { cornerMenu(); };
    gear_.setTooltip (theme::keys ("Settings (Ctrl+comma)")); gear_.onClick = [this] { showTab (tab_ == settingsPlace ? lastTab_ : (int) settingsPlace); };
    home_.setTooltip ("Back to the rig"); home_.onClick = [this] { showTab (rigPlace); }; addChildComponent (home_);
    theme::role (gate_, theme::Role::bare); gate_.setTooltip (ko ("Built-in noise gate in front of all effects, with its own settings")); gate_.onClick = [this] { openGate(); };
    masterKey_.setTooltip ("Preamp, equalizer, compressor and limiter of the whole output (M)"); masterKey_.onClick = [this] { openMaster (! masterOpen_); }; addAndMakeVisible (masterKey_);
    all_.setTooltip (ko ("Show all six rows")); all_.onClick = [this] { grid_.setShowAll (! grid_.showsAll()); all_.setToggleState (grid_.showsAll(), dontSendNotification); resized(); };
    for (auto* b : std::initializer_list<Button*> { &name_, &before_, &next_, &undo_, &redo_, &tap_, &tuner_, &gate_, &list_, &all_, &gear_ }) { b->setMouseClickGrabsKeyboardFocus (false); if (b->getTitle().isEmpty()) b->setTitle (b == &name_ ? "Presets" : b == &undo_ ? "Undo" : b == &redo_ ? "Redo" : b->getButtonText()); addAndMakeVisible (b); }      // the Tab key reaches them, the mouse leaves the keys with the rig

    lists_.setTitle ("Lists"); for (auto* s : { &places_, &lists_ }) s->takeKeys();
    scenes_.onPick = [this] (int i) { toScene (i); }; scenes_.onStore = [this] (int i) { toScene (i, true); }; scenes_.onAdd = [this] { return addScene(); };
    scenes_.onName = [this] (int i, const String& s) { rig.edit ([&] (mr::Engine& x) { x.nameScene (i, s.toStdString()); if (i == newScene_) x.joinSteps (2); }); newScene_ = -1; refresh(); };
    scenes_.onDelete = [this] (int i) { const auto was = sceneName (i); rig.edit ([i] (mr::Engine& x) { x.clearScene (i); }); refresh(); message (was + " deleted", "Undo", [this] { undo(); }); };
    scenes_.onCopy = [this] (int i)
    {
        int to = 0; while (to < mr::kNumScenes && ! state.scenes[(size_t) to].entries.empty()) ++to; if (to >= mr::kNumScenes) return; const auto name = sceneName (i) + " 2";
        rig.edit ([&] (mr::Engine& x) { x.putScene (to, x.state().scenes[(size_t) i].entries); x.nameScene (to, name.toStdString()); x.joinSteps (2); }); refresh(); message ("Copied to scene " + String (to + 1), "Undo", [this] { undo(); });
    };
    addAndMakeVisible (scenes_);
    tempo_.setTitle ("Tempo"); output_.setTitle ("Master level"); tempo_.setRange (30.0, 300.0, 0.1); tempo_.setSkewFactorFromMidPoint (120.0); tempo_.setTextValueSuffix (" BPM"); tempo_.setNumDecimalPlacesToDisplay (1);
    tempo_.setTooltip (ko ("Tempo: drag it, or click and type")); tempo_.onValueChange = [this] { rig.edit ([&] (mr::Engine& x) { x.setTempo (tempo_.getValue()); }); };
    output_.setSliderStyle (Slider::LinearHorizontal); output_.setRange (-40.0, 12.0, 0.1); output_.setDoubleClickReturnValue (true, 0.0); output_.setTextValueSuffix (" dB"); output_.setTextBoxStyle (Slider::TextBoxRight, false, 62, 22);
    output_.setTooltip (ko ("Master level")); output_.onValueChange = [this] { rig.edit ([&] (mr::Engine& x) { auto g = x.globals(); g.outputGainDb = (float) output_.getValue(); x.setGlobals (g); }); };
    addAndMakeVisible (tempo_); addAndMakeVisible (output_); addAndMakeVisible (lock_); lock_.setTitle ("Keep the tempo"); lock_.setMouseClickGrabsKeyboardFocus (false);
    lock_.onClick = [this]
    {
        if (rig.loopTempo) { message ("A loop was recorded at this tempo. Clear the loops to change it"); return; }
        rig.keepTempo = ! rig.keepTempo; rig.edit ([this] (mr::Engine& x) { x.holdTempo (rig.keepTempo); }); showTempo(); message (rig.keepTempo ? "The tempo stays when you change presets" : "Presets bring their own tempo again");
    };

    places_.setItems ({ "Rig", "Play", "Loop", "Drums", "Record" }); places_.setTitle ("Places"); places_.setTooltip (theme::keys ("Ctrl+1 to Ctrl+5")); places_.onPick = [this] (int i) { showTab (kPlaces[i]); };
    addAndMakeVisible (places_); addAndMakeVisible (grid_);
    addChildComponent (blockPanel_); addChildComponent (*master_); for (auto& p : pages_) addChildComponent (*p);
    addChildComponent (tunerView_); addChildComponent (curtain_); addChildComponent (library_); addChildComponent (*browser_); addChildComponent (*welcome_); addChildComponent (toast_);
    addChildComponent (*keysPanel_);      // behind the pages, which are counted in this order
    band_ = std::make_unique<BandStrip> (*this); addChildComponent (*band_);
    // The Tab key: the line at the top, the list, the message, the rig and its line, then the device that is chosen.
    int order = 0; for (auto* c : std::initializer_list<Component*> { &list_, &keysSign_, &before_, &name_, &next_, &places_, &tuner_, &lock_, &tempo_, &tap_, &output_, &ask_, &corner_, &gear_, compare_.get(), path_.get(), keysPanel_.get(), &lists_, &library_, browser_.get(), &toast_, &gate_, &scenes_, &free_, &versus_, &undo_, &redo_, &all_, &masterKey_, &grid_, &blockPanel_, master_.get() }) c->setExplicitFocusOrder (++order);
    for (auto& p : pages_) p->setExplicitFocusOrder (++order); band_->setExplicitFocusOrder (++order); level_->setExplicitFocusOrder (corner_.getExplicitFocusOrder());      // right behind the meters that open it

   #if JUCE_MAC
    mac::latinKeys();
   #endif
    comfort::apply(); look_->contrastChanged(); contrastShown_ = theme::contrast;
    refresh();
    selectFirst(); showTab (rigPlace);
    setResizable (true, true); setResizeLimits (1040, 660, 2600, 1700); 
    fit_ = fitting (Desktop::getInstance().getDisplays().getPrimaryDisplay()); if (RigProcessor::standalone()) Desktop::getInstance().setGlobalScaleFactor (rig.zoom * fit_);
    const auto* screen = Desktop::getInstance().getDisplays().getPrimaryDisplay();
    auto free = screen != nullptr ? screen->userArea : Rectangle<int> (1920, 1040);
    if (! RigProcessor::standalone() && fit_ < 1.0f) { setScaleFactor (host_); free = (free.toFloat() / fit_).toNearestInt(); }
    setSize (jlimit (1040, 1440, free.getWidth() - 40), jlimit (660, 860, free.getHeight() - 50));
    setWantsKeyboardFocus (true);
    startTimerHz (60);
    if (standaloneApp().firstRun && standaloneApp().firstRun()) welcome();      // before the window is seen: nobody has to look at a rig first
}

RigEditor::~RigEditor()
{
    stopTimer();
    if (tuning_) rig.edit ([] (mr::Engine& x) { x.setTunerActive (false); });
    setLookAndFeel (nullptr);
}

const mr::BlockState* RigEditor::block (mr::BlockId id) const { for (const auto& b : state.blocks) if (b.id == id) return &b; return nullptr; }
const mr::BlockState* RigEditor::blockAt (mr::Cell c) const { for (const auto& b : state.blocks) if (b.cell == c) return &b; return nullptr; }
float RigEditor::mixOf (const mr::BlockState& b) const
{
    const auto* d = def (b.effectId); if (d == nullptr) return -1.0f; const auto& one = device::cardOf (*d).one; return one.any() ? one.read (d->info, b.values, b.mix) : -1.0f;
}
void RigEditor::setMixOf (mr::BlockId id, float mix)
{
    rig.edit ([&] (mr::Engine& x) { x.setOneMix (id, mix); for (const auto& now : x.state().blocks) if (now.id == id) for (auto& b : state.blocks) if (b.id == id) { b.values = now.values; b.mix = now.mix; } });
}
void RigEditor::select (const Selection& s)
{
    // Whoever takes an effect in the hand has done with tuning: its controls stand where the tuner is.
    if (tuning_ && tab_ == rigPlace && (s.kind == Selection::Kind::block || s.kind == Selection::Kind::link)) tuner_.onClick();
    if (s.kind != Selection::Kind::none && masterOpen_) { masterOpen_ = false; master_->leave(); lower(); masterChanged(); resized(); }      // whoever chooses something wants to see it
    selection = s; aim_.reset(); library_.repaint(); if (s.kind == Selection::Kind::block || s.kind == Selection::Kind::cell) grid_.reveal (s.cell.column);
    const bool page = blockPanel_.pageOpen(); blockPanel_.show (s); if (page != blockPanel_.pageOpen()) resized();
    if (s.kind == Selection::Kind::block || s.kind == Selection::Kind::link) showTab (0);
    grid_.repaint(); repaint (stage_.getUnion (desk_));
}

// There is one list of effects, beside the rig. What was pressed in the rig says where the next one goes.
void RigEditor::openPicker (mr::Cell c, Spot spot)
{
    Selection s; s.cell = c; s.kind = Selection::Kind::cell; const auto* old = blockAt (c); if (old != nullptr) { s.kind = Selection::Kind::block; s.block = old->id; }
    const auto id = old != nullptr ? old->effectId : std::string(); select (s); aim_ = Aim { c, spot };
    if (library_.isVisible()) library_.lookFor(); else { showLibrary (true); borrowed_ = getWidth() < Library::kBeside; }
    if (spot == Spot::here && ! id.empty()) library_.lookAmong (id);         // whoever replaces an amp most likely wants another amp
    library_.repaint(); grid_.repaint();
}
String RigEditor::aimText (const std::string& candidate) const
{
    const auto at = aim_ ? aim_->cell : selection.cell; const auto* b = aim_ ? blockAt (at) : selection.kind == Selection::Kind::block ? block (selection.block) : nullptr; const auto* d = b != nullptr ? def (b->effectId) : nullptr;
    const auto what = d != nullptr ? fullName (d->info) : String ("this effect"); if (b == nullptr) return aim_ || selection.kind == Selection::Kind::cell ? "Click to add it here" : "Click to add to the rig";
    if (! aim_ || aim_->spot == Spot::here) return words::before (*this, swapOf (*this, b->id, candidate));
    return (aim_ && aim_->spot == Spot::before ? "Click to insert before " : aim_ && aim_->spot == Spot::after ? "Click to insert after " : "Click to replace ") + what;
}
void RigEditor::setSound (mr::Engine& e, mr::BlockId id, const std::vector<float>& values, float levelDb, int joined)
{
    int steps = joined; for (int i = 0; i < (int) values.size(); ++i) { const auto r = e.revision(); e.setParameter (id, i, values[(size_t) i]); if (e.revision() != r) ++steps; } { const auto r = e.revision(); e.setLevel (id, levelDb); if (e.revision() != r) ++steps; } if (steps > 1) e.joinSteps (steps);
}
mr::BlockId RigEditor::put (mr::Engine& x, const std::string& id, mr::Cell where, Spot spot)
{
    mr::BlockId made = 0; const auto before = x.state();
    const bool whole = x.attempt ([&]
    {
        if (const auto* old = blockAt (where); old != nullptr && spot == Spot::here) { made = old->id; x.replaceBlock (old->id, id); }
        else made = x.insertBlock (id, where, spot == Spot::after);
        if (const auto cab = cabinetFor (id); made != 0 && rig.withCab && ! cab.empty() && def (cab) != nullptr)
        {
            // The cabinet that follows the amp changes with it. A file of the player's own stays.
            mr::Cell at; for (const auto& b : x.state().blocks) if (b.id == made) at = b.cell; const auto* next = cabinetBehind (x.state().blocks, made);
            if (next == nullptr) { if (x.insertBlock (cab, at, true) == 0) return false; x.joinSteps (2); }      // the amp and its cabinet are one step, and come together or not at all
            else if (next->effectId != cab && next->effectId != "cab.file-loader") { if (x.replaceBlock (next->id, cab)) x.joinSteps (2); }
        }
        // It begins with the sound the player has chosen for it, or with the one the app suggests for this instrument.
        if (const auto* d = def (id); made != 0 && d != nullptr)
        {
            std::vector<float> values; float level = d->info.levelDb; const auto who = MyStarts::instrumentOf (x.state(), made, d->info.instrument, rig.inputs().kind);
            const bool chosen = MyStarts::of (d->info).firstFor (who).isNotEmpty(); if (MyStarts::begin (rig.registry(), d->info, who, values, level)) { setSound (x, made, values, level, 1); const auto r = x.revision(); x.shareWithScenes (made); if (x.revision() != r) x.joinSteps (2); }
            // The tone, the time and the controls stay as they were set, where the new one has a dial for them. A sound of the player's own is left alone.
            if (const auto was = std::find_if (before.blocks.begin(), before.blocks.end(), [&] (auto& b) { return b.id == made; }); was != before.blocks.end() && was->effectId != id)
                if (const auto* old = def (was->effectId)) { std::vector<float> now; for (const auto& b : x.state().blocks) if (b.id == made) now = b.values; const auto f = followed (old->info, was->values, d->info, now); const auto r = x.revision(); x.carryOver (made, before, f.controls, false); if (! chosen) x.carryOver (made, before, f.values, true); if (x.revision() != r) x.joinSteps (chosen ? 2 : 3); }
            // An instrument on a row that leads nowhere would be played and not heard.
            if (d->info.instrument) for (const auto& b : x.state().blocks) if (b.id == made) { int row = b.cell.row; auto r = x.state().rows[(size_t) row]; const auto& links = x.state().links; if (r.sink == mr::RowSink::none && std::none_of (links.begin(), links.end(), [row] (const mr::Link& l) { return l.fromRow == row; })) { r.sink = mr::RowSink::main; x.setRow (row, r); x.joinSteps (2); } break; }
        }
        return true;
    });
    return whole ? made : 0;
}
void RigEditor::place (const std::string& id, mr::Cell where, Spot spot)
{
    if (comparing()) { compare_->offerEffect (id, where, spot); return; }
    const auto made = rig.edit ([&] (mr::Engine& x) { return put (x, id, where, spot); });
    refresh();
    if (made != 0) library_.used (id);
    if (made == 0) { message (rig.withCab && ! cabinetFor (id).empty() ? "No room for this amp and its cabinet. Use another row" : "This row is full. Use another row"); return; }
    if (const auto* b = block (made)) where = b->cell;
    Selection s; s.kind = Selection::Kind::block; s.block = made; s.cell = where; select (s); grid_.grabKeyboardFocus();
}

void RigEditor::add (const std::string& id)
{
    auto where = selection.cell; auto spot = Spot::here;
    if (const auto* b = selection.kind == Selection::Kind::block ? block (selection.block) : nullptr) { where = b->cell; spot = Spot::after; }
    else if (selection.kind != Selection::Kind::cell || blockAt (where) != nullptr)
    {
        int row = 0; for (int r = mr::kRows; --r >= 0;) if (state.rows[(size_t) r].source != mr::RowSource::none) row = r;
        int last = -1; for (const auto& b : state.blocks) if (b.cell.row == row) last = jmax (last, b.cell.column);
        where = { row, jlimit (0, mr::kColumns - 1, last + 1) }; if (blockAt (where) != nullptr) spot = Spot::after;
    }
    place (id, where, spot);
}

void RigEditor::pick (const std::string& id)
{
    if (const auto to = std::exchange (aim_, std::nullopt); to && (to->spot != Spot::here || blockAt (to->cell) == nullptr)) { place (id, to->cell, to->spot); if (floating_ || borrowed_) giveBack(); return; }
    const auto* old = selection.kind == Selection::Kind::block ? block (selection.block) : nullptr; if (old == nullptr) { add (id); return; }
    if (old->effectId == id) return;
    const auto* was = def (old->effectId); const auto name = was != nullptr ? fullName (was->info) : String ("the old one");
    const auto swap = swapOf (*this, old->id, id); const auto which = old->id; place (id, old->cell, Spot::here); if (comparing()) { if (floating_ || borrowed_) giveBack(); return; } if (const auto* now = block (which); now == nullptr || now->effectId != id) return;
    if (floating_ || borrowed_) giveBack(); message (words::after (swap.cost, name), "Undo", [this] { undo(); });
}

// ---- the next one of the same kind
void RigEditor::stepEffect (int by)
{
    const auto* b = selection.kind == Selection::Kind::block ? block (selection.block) : nullptr; if (b == nullptr || locked_) return; const auto now = stepTo_.empty() ? b->effectId : stepTo_; const auto like = library_.like (now); const int n = (int) like.size(); if (n < 2) { message ("There is no other one of this kind"); return; }
    int at = 0; for (int i = 0; i < n; ++i) if (like[(size_t) i]->def->info.id == now) at = i; at = (at + by + n) % n; stepTo_ = like[(size_t) at]->def->info.id; stepWait_ = 7;
    stepSaid_ = fullName (like[(size_t) at]->def->info) + ", " + String (at + 1) + " of " + String (n) + (like[(size_t) at]->kind.isNotEmpty() ? " in " + like[(size_t) at]->kind : String()); message (stepSaid_);
}
void RigEditor::takeStep()
{
    const auto id = std::exchange (stepTo_, {}); const auto* b = selection.kind == Selection::Kind::block ? block (selection.block) : nullptr; if (b == nullptr || id == b->effectId) return; const auto where = b->cell; if (comparing()) { compare_->offerEffect (id, where, Spot::here); return; }
    const auto made = rig.edit ([&] (mr::Engine& x) {
        // One goes on from the first effect each time: a knob that the one in between does not have is not lost on the way.
        if (x.revision() == stepped_) x.undo(); const auto m = put (x, id, where, Spot::here); if (m != 0) stepped_ = x.revision(); return m;
    }); refresh(); if (made == 0) { message ("No room for this amp and its cabinet. Use another row"); return; }
    message (stepSaid_, "Undo", [this] { undo(); });
}
// ---- the line at the foot
static String inOneLine (const String& t) { auto s = t.trim().replace ("\r", "").replace ("\n", ".  "); while (s.contains ("..")) s = s.replace ("..", "."); return s; }
bool RigEditor::helps (const String& t) const { return rig.helpLine && t.isNotEmpty() && GlyphArrangement::getStringWidth (theme::body(), inOneLine (t)) < (float) helpArea().getWidth(); }
void RigEditor::lookUnder()
{
    String now; if (rig.helpLine && ! locked_ && carried_ == nullptr && ! grid_.busy() && ! ModifierKeys::currentModifiers.isAnyMouseButtonDown() && ! (toast_.isVisible() && toast_.getBottom() > getHeight() - 40))
        for (auto* c = Desktop::getInstance().getMainMouseSource().getComponentUnderMouse(); c != nullptr && c != this; c = c->getParentComponent()) if (auto* tip = dynamic_cast<TooltipClient*> (c); tip != nullptr && isParentOf (c)) if (const auto t = tip->getTooltip(); t.isNotEmpty()) { if (helps (t)) now = inOneLine (t); break; }
    if (now != help_) { help_ = now; repaint (helpArea()); }
}
void RigEditor::giveBack() { borrowed_ = false; showLibrary (false); }

// ==== the gate that is always there =======================================================
// One half for the instrument, one for the microphone. The level lies on the same scale as the
// threshold, so that it can be seen what stays open.
class GatePanel : public Component, private Timer
{
public:
    explicit GatePanel (RigProcessor& p) : rig (p)
    {
        const auto c = rig.inputs();
        for (int i = 0; i < 2; ++i)
        {
            auto& h = half[(size_t) i]; const auto& g = i == 0 ? c.instrumentGate : c.micGate; h.on.setToggleState (g.on, dontSendNotification); h.on.setTitle (i == 0 ? "Instrument gate" : "Microphone gate");
            for (auto* s : { &h.threshold, &h.release }) { s->setSliderStyle (Slider::LinearHorizontal); s->setTextBoxStyle (Slider::TextBoxRight, false, 66, 22); addAndMakeVisible (*s); }
            h.threshold.setRange (-90.0, -20.0, 0.5); h.threshold.setTextValueSuffix (" dB"); h.threshold.setValue (g.thresholdDb, dontSendNotification); h.release.setRange (20.0, 1500.0, 1.0); h.release.setSkewFactorFromMidPoint (250.0); h.release.setTextValueSuffix (" ms"); h.release.setValue (g.releaseMs, dontSendNotification);
            h.threshold.setTooltip ("Quieter than this is silenced"); h.release.setTooltip ("How long it takes to close"); h.learn.setButtonText ("Set from noise"); h.learn.setTooltip ("Mute the strings and press: listens for two seconds and sets the threshold just above the noise");
            h.on.onClick = h.threshold.onValueChange = h.release.onValueChange = [this] { store(); }; h.learn.onClick = [&h] { h.listening = 60; h.loudest = -120.0f; }; addAndMakeVisible (h.on); addAndMakeVisible (h.learn);
        }
        setSize (380, 356); startTimerHz (30);
    }
    void resized() override
    {
        for (int i = 0; i < 2; ++i)
        {
            auto& h = half[(size_t) i]; auto r = Rectangle<int> (18, 44 + i * 148, getWidth() - 36, 140); auto top = r.removeFromTop (28); h.on.setBounds (top.removeFromRight (42)); top.removeFromRight (10); h.learn.setBounds (top.removeFromRight (118)); r.removeFromTop (6);
            h.threshold.setBounds (r.removeFromTop (28).withTrimmedLeft (82)); h.meter = r.removeFromTop (12).withTrimmedLeft (82 + 8).withTrimmedRight (66 + 12).toFloat(); h.release.setBounds (r.removeFromTop (32).withTrimmedLeft (82));
        }
    }
    void paint (Graphics& g) override
    {
        g.setColour (theme::ink); g.setFont (strong (18.0f)); g.drawText ("Noise gate", 18, 10, 200, 26, Justification::centredLeft);
        for (int i = 0; i < 2; ++i)
        {
            const auto& h = half[(size_t) i]; const int y = 44 + i * 148; g.setColour (theme::ink); g.setFont (strong (15.0f)); g.drawText (i == 0 ? "Instrument" : "Microphone", 18, y, 130, 28, Justification::centredLeft);
            g.setColour (theme::dim); g.setFont (font (14.0f)); g.drawText ("Threshold", 18, h.threshold.getY(), 80, 28, Justification::centredLeft); g.drawText ("Release", 18, h.release.getY(), 80, h.release.getHeight(), Justification::centredLeft);
            const auto place = [&] (float db) { return h.meter.getWidth() * jlimit (0.0f, 1.0f, (db + 90.0f) / 70.0f); }; const auto bar = h.meter.withSizeKeepingCentre (h.meter.getWidth(), 5.0f);
            g.setColour (Colours::white.withAlpha (0.10f)); g.fillRoundedRectangle (bar, 2.5f); if (h.level > -89.0f) { g.setColour (h.open > 0.5f ? theme::good : theme::faint); g.fillRoundedRectangle (bar.withWidth (jmax (5.0f, place (h.level))), 2.5f); }
            g.setColour (theme::ink); g.fillRoundedRectangle (bar.getX() + place ((float) h.threshold.getValue()) - 1.0f, bar.getY() - 3.0f, 2.0f, 11.0f, 1.0f);
        }
        g.setColour (theme::faint); g.setFont (font (13.0f)); g.drawText ("Works before all effects and stays the same for every preset.", 18, getHeight() - 28, getWidth() - 36, 20, Justification::centredLeft);
    }
private:
    struct Half { ToggleButton on; Slider threshold, release; TextButton learn; Rectangle<float> meter; float level = -120.0f, open = 1.0f, loudest = -120.0f; int listening = 0; };
    void store()
    {
        auto c = rig.inputs(); for (int i = 0; i < 2; ++i) { const auto& h = half[(size_t) i]; (i == 0 ? c.instrumentGate : c.micGate) = { h.on.getToggleState(), (float) h.threshold.getValue(), (float) h.release.getValue() }; } rig.setInputs (c); if (standaloneApp().save) dirty = 20;
    }
    void timerCallback() override
    {
        for (int i = 0; i < 2; ++i)
        {
            auto& h = half[(size_t) i]; h.level = rig.gateLevel (i == 1); h.open = rig.gateOpen (i == 1); if (h.listening <= 0) continue;
            if (h.listening < 52) h.loudest = jmax (h.loudest, h.level); h.learn.setButtonText (--h.listening > 0 ? "Listening..." : "Set from noise");
            if (h.listening == 0 && h.loudest > -110.0f) { h.on.setToggleState (true, dontSendNotification); h.threshold.setValue (jlimit (-90.0f, -20.0f, h.loudest + 6.0f), sendNotificationSync); store(); }
        }
        if (dirty > 0 && --dirty == 0) standaloneApp().save(); repaint();
    }
    RigProcessor& rig; std::array<Half, 2> half; int dirty = 0;
};

// ==== the page of the whole output ========================================================
void RigEditor::openMaster (bool on)
{
    if (on && tab_ != rigPlace) showTab (rigPlace); if (on && tuning_) tuner_.onClick(); if (on == masterOpen_) return;
    if (on) { under_ = selection; masterOpen_ = true; selection = {}; aim_.reset(); blockPanel_.show (selection); master_->sync(); }
    else { masterOpen_ = false; master_->leave(); if (under_.kind != Selection::Kind::block || block (under_.block) != nullptr) { selection = under_; refresh(); } else selectFirst(); }
    lower(); masterChanged(); library_.repaint(); grid_.repaint(); resized(); repaint();
}
void RigEditor::lower()
{
    const bool here = tab_ == rigPlace; if (! masterOpen_ && master_->hasKeyboardFocus (true) && grid_.isShowing()) grid_.grabKeyboardFocus();
    blockPanel_.setVisible (here && ! masterOpen_ && ! tuning_ && ! tight_); master_->setVisible (here && masterOpen_ && ! tuning_);      // while one tunes, the tuner stands there
}
void RigEditor::masterChanged()
{
    bool undo = false, redo = false; const auto g = rig.edit ([&] (mr::Engine& x) { undo = x.canUndo(); redo = x.canRedo(); return x.globals(); });
    masterKey_.set (MasterPanel::works (g), masterOpen_); if (! output_.isMouseButtonDown()) output_.setValue (g.outputGainDb, dontSendNotification);
    undo_.setEnabled (undo || (masterOpen_ && master_->canUndo (false))); redo_.setEnabled (redo || (masterOpen_ && master_->canUndo (true)));
}

void RigEditor::openGate() { CallOutBox::launchAsynchronously (std::make_unique<GatePanel> (rig), gate_.getBounds(), this); }

// The pages are drawn for 1440 by 860 and keep their form down to 1340 by 790. The screen of a small notebook has less, and in a smaller window the devices change to
// their narrow form: there everything is drawn a little smaller instead, so that it looks the same everywhere. 100 % is this size.
float RigEditor::fitting (const Displays::Display* screen)
{
    if (screen == nullptr) return 1.0f; const auto free = screen->userArea.toFloat() * Desktop::getInstance().getGlobalScaleFactor();
    return jlimit (0.8f, 1.0f, std::floor (100.0f * jmin (free.getWidth() / 1380.0f, free.getHeight() / 840.0f)) / 100.0f);
}
// A DAW on Windows gives the scale of the screen: what the page takes off for a small one comes on top of that.
void RigEditor::setScaleFactor (float s) { host_ = s; AudioProcessorEditor::setScaleFactor (host_ * fit_); }
// The window has been taken to another screen, or the screen has another resolution: the size follows once the mouse has let go.
void RigEditor::fitScreen()
{
    if (! isShowing() || ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) return;
    auto& desktop = Desktop::getInstance(); const auto* screen = desktop.getDisplays().getDisplayForRect (getScreenBounds()); if (screen == nullptr) return;
    const auto whole = (screen->totalArea.toFloat() * desktop.getGlobalScaleFactor()).toNearestInt(); const bool fresh = screen_.isEmpty(); if (whole == screen_) return; screen_ = whole;
    const float fit = fitting (screen); if (approximatelyEqual (fit, fit_)) { if (fresh) return; } else { fit_ = fit; if (RigProcessor::standalone()) desktop.setGlobalScaleFactor (rig.zoom * fit_); else setScaleFactor (host_); }
    if (RigProcessor::standalone()) keepOnScreen();
}
void RigEditor::setZoom (float z)
{
    if (! RigProcessor::standalone()) return;
    rig.zoom = jlimit (0.8f, 1.6f, z); Desktop::getInstance().setGlobalScaleFactor (rig.zoom * fit_); message ("Zoom " + String (roundToInt (rig.zoom * 100.0f)) + "%"); if (standaloneApp().save) standaloneApp().save();
    keepOnScreen();
}
// The window may have become larger than the screen.
void RigEditor::keepOnScreen()
{
    MessageManager::callAsync ([safe = SafePointer<RigEditor> (this)]
    {
        if (safe == nullptr) return; auto* window = safe->getTopLevelComponent(); const auto* screen = Desktop::getInstance().getDisplays().getDisplayForRect (window->getScreenBounds()); if (screen == nullptr) return;
        const auto free = screen->userArea; safe->setSize (jmin (safe->getWidth(), jmax (1040, free.getWidth() - 16)), jmin (safe->getHeight(), jmax (660, free.getHeight() - 44))); window->setBounds (window->getBounds().constrainedWithin (free));
    });
}

void RigEditor::undo (bool again)
{
    // The last thing that was done goes first, whether it was done in the rig or on the page of the output.
    if (masterOpen_ && master_->canUndo (again)) { master_->undo (again); message (again ? "Redone" : "Undone"); return; }
    const bool done = rig.edit ([&] (mr::Engine& x) { const bool can = again ? x.canRedo() : x.canUndo(); if (again) x.redo(); else x.undo(); return can; });
    message (ko (! done ? (again ? "Nothing to redo" : "Nothing to undo") : again ? "Redone" : "Undone")); refresh();
}

void RigEditor::carry (const mr::EffectDef* d, Point<float> at)
{
    if (carryOff_) { carryOff_ = d != nullptr; return; }       // sent back: until the button is let go nothing is carried
    // The list gives the view free while it lies over the rig.
    if (floating_) library_.setAlpha (d != nullptr ? 0.0f : 1.0f);
    carried_ = d; carriedAt_ = at; grid_.offer (d, at - grid_.getPosition().toFloat()); repaint();
}

bool RigEditor::carryBack()
{
    if (carried_ == nullptr) return grid_.letGo(); grid_.letGo(); carried_ = nullptr; carryOff_ = true; if (floating_) library_.setAlpha (1.0f); repaint(); return true;
}
void RigEditor::paintOverChildren (Graphics& g)
{
    // What was drawn between paint() and here is what drawing costs.
    struct Clock { RigEditor& e; ~Clock() { e.drawn_ += Time::getMillisecondCounterHiRes() - e.drawnFrom_; } } clock { *this };
    if (g.clipRegionIntersects ({ 28, getHeight() - 27, 260, 22 }) && (welcome_ == nullptr || ! welcome_->isVisible())) { const float w = brand::drawMark (g, brand::Mark::yhk, { 28.0f, (float) getHeight() - 28.0f, 120.0f, 24.0f }, 0.85f); theme::write (g, brand::rights(), { 28.0f + w + 12.0f, (float) getHeight() - 21.0f, 200.0f, 15.0f }, theme::font (11.0f), theme::faint); }
    if (help_.isNotEmpty() && g.clipRegionIntersects (helpArea()))
    {
        // First what it is, brighter, then how it is used.
        const auto a = helpArea().toFloat(); const int cut = jmax (help_.indexOf (". "), 0); const auto first = cut > 0 ? help_.substring (0, cut + 1) : help_, rest = cut > 0 ? help_.substring (cut + 1).trim() : String(); theme::write (g, first, a, theme::body(), theme::ink); if (rest.isNotEmpty()) theme::write (g, rest, a.withTrimmedLeft (GlyphArrangement::getStringWidth (theme::body(), first) + 8.0f), theme::body(), theme::dim);
    }
    if (carried_ == nullptr) return;
    const auto a = Rectangle<float> (92.0f, 74.0f).withCentre (carriedAt_);
    theme::fill (g, a, theme::cardRadius, theme::lifted); if (theme::contrast) theme::ring (g, a, theme::cardRadius, theme::ink, 1.5f); const auto n = nameOf (carried_->info); auto t = a.reduced (9.0f, 7.0f); device::miniature (g, t.removeFromTop (30.0f).withWidth (40.0f), carried_->info); t.removeFromTop (2.0f);
    g.setColour (theme::dim); g.setFont (font (11.5f)); g.drawText (n.maker, t.removeFromTop (13.0f), Justification::centredLeft, true);
    g.setColour (theme::ink); g.setFont (strong (13.0f)); g.drawFittedText (n.model, t.toNearestInt(), Justification::topLeft, 1, 0.75f);
}

// Beside the place when there is room for both. A smaller window grows if the screen allows it,
// otherwise the column lies over the place.
void RigEditor::column (bool on)
{
    if (on && locked_) return;
    constexpr int both = Library::kBeside; floating_ = false;
    // On the rig it has a place of its own at every width, and a small window remembers for itself whether it is open.
    if (tab_ == rigPlace) { (getWidth() < both ? rig.librarySmall : rig.library) = on; resized(); if (on && selection.kind != Selection::Kind::none) grid_.reveal (selection.cell.column); repaint(); return; }
    if (on && getWidth() < both)
    {
        const auto* screen = Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()); aside_ = true;
        if (isShowing() && screen != nullptr && screen->userArea.getWidth() >= both + 20) setSize (both, getHeight());
        floating_ = getWidth() < both;
    }
    aside_ = on; resized(); repaint();
}
void RigEditor::showLibrary (bool on)
{
    if (on && tab_ != rigPlace) showTab (rigPlace); presets_ = false; column (on);
    if (on) library_.lookFor(); else if (isShowing()) grid_.grabKeyboardFocus();
}
void RigEditor::showPresets (bool on)
{
    const bool was = showsPresets(); if (on || tab_ == rigPlace) presets_ = true; column (on);
    if (! isShowing()) return; if (on && ! was) browser_->grabKeyboardFocus(); else if (! on) grabKeyboardFocus();
}

void RigEditor::searchPresets (const String& words) { showPresets (true); browser_->search (words); }
void RigEditor::searchEffects (const String& words) { showLibrary (true); library_.lookFor (words); }
int RigEditor::presetsFor (const String& words) { return browser_ != nullptr ? browser_->finds (words) : 0; }

void RigEditor::refresh()
{
    rig.edit ([&] (mr::Engine& x)
    {
        state = x.state(); seen_ = x.revision(); if (x.rigNumber() != saidOf_ && toast_.busy()) toast_.hide();
    });
    masterChanged(); showTempo();
    if (name_.title != text (state.name))
    {
        // A rig for a voice stays silent while the microphone is not assigned.
        if (needsMic_) { needsMic_ = false; toast_.hide(); } bool mic = false; for (const auto& r : state.rows) mic = mic || r.source == mr::RowSource::mic;
        if ((needsMic_ = mic && rig.inputs().mic < 0)) message ("This preset needs a microphone", "Choose one", [this] { openSettings(); });
    }
    name_.title = text (state.name); name_.repaint();
    scenes_.set (state); if (scenes_.wants (sceneRoom_) != scenes_.getWidth()) resized();
    if (selection.kind == Selection::Kind::block) { if (const auto* b = block (selection.block)) selection.cell = b->cell; else selection = {}; }
    blockPanel_.show (selection);
    if (const int h = grid_.neededHeight(); h != stageHeight_) { stageHeight_ = h; resized(); }
    grid_.arrange(); grid_.repaint(); library_.repaint(); if (keysPanel_->isVisible()) keysPanel_->sync();
}

// ---- the line at the foot (BandStrip.h)
int RigEditor::dock() const { return keysPanel_->isVisible() ? keysPanelHeight (getHeight()) + theme::gutter : 0; }
bool RigEditor::toDrums (const std::function<void (mr::DrumMachine&)>& fn)
{
    // Without sound the drums would keep this and start by themselves later.
    hears(); if (dead()) { noSound(); return false; } rig.edit ([&] (mr::Engine& x) { fn (x.drums()); }); hears(); asked_ = true; return true;
}
void RigEditor::watchBand()
{
    if (frame_ % (band_->isVisible() ? 2 : 6) != 0) return; band_->tick(); if (band_->wanted() != band_->isVisible()) { resized(); repaint(); } int lit = 0; if (! band_->isVisible()) for (int i = 0; i < 5; ++i) if ((band_->lamps() & (1 << kPlaces[i])) != 0) lit |= 1 << i; places_.setLamps (lit);
}
bool RigEditor::plays() const { for (const auto& b : state.blocks) if (b.enabled) if (const auto* d = def (b.effectId); d != nullptr && d->info.instrument) return true; return false; }

void RigEditor::showKeys (bool on)
{
    keysSign_.setToggleState (on, dontSendNotification); if (on && tab_ == settingsPlace) showTab (lastTab_); if (on && low()) blockPanel_.closePage(); keysPanel_->setVisible (on); resized(); repaint(); if (on) keysPanel_->open(); else if (isShowing()) grabKeyboardFocus();
}

void RigEditor::showTempo()
{
    const double host = rig.hostTempo(); const bool ours = host <= 0.0;
    if (ours != (tempo_.isEnabled() || rig.loopTempo))
    {
        tempo_.setEnabled (ours); tap_.setEnabled (ours); const auto why = RigProcessor::standalone() ? ko ("The song on the page Record sets the tempo while it plays") : ko ("Your DAW sets the tempo. To set it here, turn off Follow DAW tempo in Settings");
        tempo_.setTooltip (ours ? ko ("Tempo: drag it, or click and type") : why); tap_.setTooltip (ours ? ko ("Tap in time to set the tempo") : why);
    }
    // Locked by a loop: nobody changes it by accident. Locked by hand: presets leave it alone, the hand may still set it.
    const bool loop = rig.loopTempo, held = loop || rig.keepTempo; lock_.setVisible (ours); if (lock_.getToggleState() != held) lock_.setToggleState (held, dontSendNotification); if (ours && tap_.isEnabled() == loop) { tap_.setEnabled (! loop); tempo_.setEnabled (! loop); tempo_.setTooltip (loop ? "The loop keeps this tempo. Clear the loops to change it" : "Tempo: drag it, or click and type"); }
    lock_.setTooltip (loop ? "Kept by the loop" : held ? "The tempo stays when you change presets. Click to let presets bring their own" : "Keep this tempo when you change presets");
    if (ours) { double now = state.bpm; rig.edit ([&] (mr::Engine& x) { now = x.state().bpm; }); state.bpm = now; }
    tempo_.setValue (ours ? state.bpm : host, dontSendNotification);
}

bool RigEditor::hears()
{
    const auto now = rig.blocksPlayed(); if (now == played_) return false;
    played_ = now; silent_ = 0; asked_ = false; return true;
}

void RigEditor::openCategory (const std::string& c) { showLibrary (true); library_.openKind (! library_.bassFirst() ? c : c == "overdrive" ? "bass-drive" : c == "amp" ? "bass-amp" : c == "cab" ? "bass-cab" : c); }
void RigEditor::message (const String& s, const String& action, std::function<void()> go) { saidOf_ = rig.edit ([] (mr::Engine& x) { return x.rigNumber(); }); if (tab_ != rigPlace && isPositiveAndBelow (tab_ - 1, (int) pages_.size())) { auto& p = *pages_[(size_t) tab_ - 1]; toast_.room = p.spare() + p.getPosition(); } toast_.say (s, action.isEmpty() ? 4.0 : 7.0, action, std::move (go)); }

KeyPress RigEditor::keyOf (int place)
{
    for (int i = 0; i < 5; ++i) if (kPlaces[i] == place) return KeyPress ('1' + i, ModifierKeys::commandModifier, 0); return KeyPress (',', ModifierKeys::commandModifier, 0);
}
void RigEditor::comfortChanged()
{
    contrastShown_ = theme::contrast; look_->contrastChanged(); sendLookAndFeelChange(); grid_.lookAndFeelChanged(); repaint();
}

bool RigEditor::comparing() const { return compare_ != nullptr && compare_->running(); }
void RigEditor::lock (bool on)
{
    if (on) { showTab (playPlace); compare_->cancel(); toast_.hide(); if (aside_) column (false); } locked_ = on;
    for (auto* c : std::initializer_list<Component*> { &places_, &gear_, &list_, &keysSign_, &tempo_, &lock_, &versus_, &home_ }) { c->setInterceptsMouseClicks (! on, ! on); c->setWantsKeyboardFocus (! on); c->setAlpha (on ? 0.35f : 1.0f); } name_.setInterceptsMouseClicks (! on, ! on); name_.setWantsKeyboardFocus (! on); if (on && isShowing()) grabKeyboardFocus();
    keysPanel_->setVisible (! on && keysSign_.getToggleState() && tab_ != settingsPlace);      // the dock waits as well: MIDI plays on
    resized(); repaint(); message (on ? "Locked. Presets, songs, scenes, drums, loops, Tap, tuner and master still work" : "Unlocked");
}
bool RigEditor::lockedKey (const KeyPress& k)
{
    if (setlist::key (rig, k)) { refresh(); return true; } const auto typed = k.getModifiers().isAnyModifierKeyDown() ? juce_wchar (0) : k.getTextCharacter();
    if (k == KeyPress::pageUpKey || typed == '[' || k == KeyPress::pageDownKey || typed == ']') { stepPreset (k == KeyPress::pageUpKey || typed == '[' ? -1 : 1); return true; }
    if (typed >= '1' && typed <= '8') { const int i = typed - '1'; refresh(); if (state.scenes[(size_t) i].entries.empty()) message ("Scene " + String (i + 1) + " is empty"); else toScene (i); return true; }
    return k.getModifiers().isCommandDown();      // what the app would do with it otherwise does not happen, here or in the DAW
}

void RigEditor::showTab (int t)
{
    if (locked_ && t != playPlace) { refuse(); return; }
    if (t != settingsPlace) lastTab_ = t; if (t == settingsPlace || (t != tab_ && ! toast_.stays())) toast_.hide();      // what was said belongs to the place where it was said
    tab_ = t; int at = -1; for (int i = 0; i < 5; ++i) if (kPlaces[i] == t) at = i;
    places_.choose (at); gear_.setToggleState (t == settingsPlace, dontSendNotification);
    const bool here = t == rigPlace; for (auto* c : std::initializer_list<Component*> { &versus_, &free_, &grid_, &scenes_, &undo_, &redo_, &gate_, &all_, &masterKey_ }) c->setVisible (here); lower();
    for (int i = 0; i < (int) pages_.size(); ++i) pages_[(size_t) i]->setVisible (i + 1 == t);
    if (t > 0) pages_[(size_t) t - 1]->sync();
    if (tuning_) rig.edit ([] (mr::Engine& x) { x.setTunerActive (true); });   // leaving the Play page has switched it off
    tuner_.setVisible (t != playPlace); tunerView_.setVisible (tuning_ && t != playPlace);
    keysPanel_->setVisible (keysSign_.getToggleState() && t != settingsPlace);
    resized(); repaint(); if (here && hasKeyboardFocus (false)) grid_.grabKeyboardFocus();       // the page that had the keys is gone
}

void RigEditor::stepPreset (int by) { browser_->step (by); }
// What pedals have asked for since the last look. One after the other, as with the arrows: so the end of the list is found as there.
void RigEditor::stepByPedal() { for (int by = rig.takePresetSteps(); by != 0; by += by > 0 ? -1 : 1) stepPreset (by > 0 ? 1 : -1); }

// ---- scenes
String RigEditor::sceneName (int i) const { const auto& s = state.scenes[(size_t) i].name; return s.empty() ? "Scene " + String (i + 1) : text (s); }
void RigEditor::toScene (int i, bool store)
{
    if (rig.edit ([] (mr::Engine& x) { return x.revision(); }) != seen_) refresh();
    if (state.blocks.empty()) { message (ko ("There is nothing to save yet. Add an effect first")); return; }
    if (store) { rig.edit ([i] (mr::Engine& x) { x.storeScene (i); }); refresh(); message (sceneName (i) + " saved", "Undo", [this] { undo(); }); return; }
    // Never stored by accident: the same rule here, on the number keys and on the page Play.
    if (state.scenes[(size_t) i].entries.empty()) { message ("Scene " + String (i + 1) + " is empty", "Save this sound there", [this, i] { toScene (i, true); }); return; }
    const int was = state.activeScene; std::vector<mr::SceneState::Entry> turned; rig.edit ([&] (mr::Engine& x) { if (x.sceneAltered()) turned = x.sceneNow(); x.recallScene (i); }); refresh(); if (turned.empty() || locked_) return;
    message (was == i ? sceneName (i) + " is back as it was saved" : "Your change to " + sceneName (was) + " was not saved", "Keep it", [this, was, turned]
    {
        rig.edit ([&] (mr::Engine& x) { x.putScene (was, turned); if (x.state().activeScene == was) { x.recallScene (was); x.joinSteps (2); } }); refresh(); message (sceneName (was) + " saved with your change");
    });
}
int RigEditor::addScene()
{
    if (state.blocks.empty()) { message (ko ("There is nothing to save yet. Add an effect first")); return -1; } int to = 0; while (to < mr::kNumScenes && ! state.scenes[(size_t) to].entries.empty()) ++to; if (to >= mr::kNumScenes) return -1;
    rig.edit ([to] (mr::Engine& x) { x.storeScene (to); }); newScene_ = to; refresh(); message ("Scene " + String (to + 1) + " saved", "Undo", [this] { undo(); }); return to;
}
void RigEditor::settleScene() { rig.edit ([] (mr::Engine& x) { if (x.sceneAltered()) x.storeScene (x.state().activeScene); }); }
void RigEditor::Peak::step (float now, float dt) { if (now >= held) { held = now; wait = 60; } else if (wait > 0) --wait; else held = jmax (now, held * std::pow (10.0f, -20.0f * dt / 20.0f)); clip = clip || now >= 1.0f; }
void RigEditor::mouseDown (const MouseEvent& e) { if (locked_) for (auto* c : std::initializer_list<Component*> { &places_, &gear_, &list_, &keysSign_, &tempo_, &home_ }) if (c->isVisible() && c->getBounds().contains (e.getPosition())) refuse(); }
void RigEditor::cornerMenu()
{
    PopupMenu m; m.addItem (1, "CPU meter", true, rig.showCpu.load()); m.addItem (2, "Less motion (saves CPU)", true, light::calm); m.addItem (3, "Help line at the foot", true, rig.helpLine.load());
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (corner_), [safe = SafePointer<RigEditor> (this)] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == 1) safe->switchCpu(); else if (r == 2) safe->switchMotion(); else { safe->rig.helpLine = ! safe->rig.helpLine; safe->lookUnder(); if (standaloneApp().save) standaloneApp().save(); }
    });
}
void RigEditor::switchCpu() { rig.showCpu = ! rig.showCpu; resized(); repaint(); if (standaloneApp().save) standaloneApp().save(); }
void RigEditor::switchMotion() { comfort::stillness = light::calm ? comfort::Wish::off : comfort::Wish::on; comfort::apply(); comfortChanged(); if (standaloneApp().save) standaloneApp().save(); }

// ---- how loud the player comes in
std::array<Panel*, 3> RigEditor::strips() const { return { (Panel*) compare_.get(), path_.get(), level_.get() }; }
bool RigEditor::stripOpen() const { for (const auto* s : strips()) if (s->isVisible()) return true; return false; }
void RigEditor::showPath (bool on)  { level_->setVisible (false); if (on) path_->open(); else path_->setVisible (false); resized(); repaint(); }
void RigEditor::showLevel (bool on, bool measure)
{
    if (on) { path_->setVisible (false); level_->open(); if (measure) level_->begin(); } else level_->setVisible (false); resized(); repaint();
}
void RigEditor::pressMeters()
{
    const bool clip = peaks_[0].clip || peaks_[1].clip; for (auto& p : peaks_) p.clip = false; if (locked_) { if (! clip) refuse(); return; }
    if (! clip || ! level_->isVisible()) showLevel (! level_->isVisible());
}
// The meter falls slowly: for a moment after the gain was turned down it still shows how loud it was before.
static float waitFor (float db) { constexpr float falls = 43.0f; return 0.15f + jmax (0.0f, -db) / falls; }      // dB a second
void RigEditor::setGain (bool voice, float db, float hardest)
{
    auto c = rig.inputs(); auto& h = heard_[voice ? 1 : 0]; const float by = db - h.db; (voice ? c.micDb : c.instrumentDb) = db; rig.setInputs (c); if (hardest <= 0.0f) return; h.hard.begin (hardest); h.wait = waitFor (by); h.db = db;
}
// Sixty times a second. Whatever plays in place of the player is not taken for his playing.
void RigEditor::hearLevel (float seconds)
{
    const auto& c = rig.inputs(); const auto& m = rig.meters(); const auto& app = standaloneApp(); const auto* studio = rig.studioIfAny();
    if (frame_ % 30 == 0) if (const auto at = app.devices != nullptr ? app.devices->getAudioDeviceSetup().inputDeviceName : String(); at != heardAt_ || c.kind != heardKind_) { heardAt_ = at; heardKind_ = c.kind; for (auto& h : heard_) { h.hard.forget(); h.clipped = 0.0f; } }
    const bool his = sounding() && ! welcome_->isVisible() && ! (app.inputMuted && app.inputMuted()) && ! comparing() && ! (rig.recorder.playing() && rig.recorder.throughRig()) && ! (studio != nullptr && studio->playing());
    for (const bool voice : { false, true })
    {
        auto& h = heard_[voice ? 1 : 0]; const int at = voice ? c.mic : c.instrument; const float db = voice ? c.micDb : c.instrumentDb; const bool both = ! voice && c.stereo;
        if (at != h.socket || both != h.stereo) { h = {}; h.socket = at; h.stereo = both; h.db = db; } if (db != h.db) { h.hard.shift (db - h.db); h.wait = jmax (h.wait, waitFor (db - h.db)); h.db = db; } h.clipped = jmax (0.0f, h.clipped - seconds); h.wait = jmax (0.0f, h.wait - seconds); if (! his || at < 0) continue;
        if (h.wait <= 0.0f) h.hard.step (voice ? m.input[2].load() : jmax (m.input[0].load(), m.input[1].load()), seconds); if (jmax (rig.socket (at), both ? rig.socket (at + 1) : 0.0f) >= howhard::kClips) h.clipped = 5.0f;
    }
    const bool sings = c.instrument < 0 && c.mic >= 0, soft = heard (sings).hard.soft (sings, 8.0); if (soft != soft_) { soft_ = soft; repaint (meters_.expanded (2, 6)); } if (frame_ % 30 == 15 && his) sayLevel();
}
bool RigEditor::othersBusy()
{
    if (rig.recorder.recording() || (rig.studioIfAny() != nullptr && rig.studioIfAny()->recording())) return true; using S = mr::Looper::State;
    return rig.edit ([] (mr::Engine& e) { for (int i = 0; i < mr::Looper::kTracks; ++i) if (const auto s = e.looper().status (i).state; s == S::recording || s == S::overdubbing) return true; return false; });
}
// Said once for every interface and what is plugged into it, where it disturbs nobody: the word at the meter stays.
void RigEditor::sayLevel()
{
    if (! standaloneApp().firstTime || ! isShowing() || tab_ == playPlace || tab_ == settingsPlace || locked_ || comparing() || level_->isVisible() || talks()) return; const auto& c = rig.inputs();
    for (const bool voice : { false, true })
    {
        const auto& h = heard (voice); const bool clips = h.clipped > 0.0f; if (h.socket < 0 || (! clips && ! h.hard.soft (voice, 20.0)) || othersBusy()) continue;
        const String what = voice ? "voice" : c.kind == mr::SourceKind::bass ? "bass" : c.kind == mr::SourceKind::line ? "instrument" : "guitar"; if (! standaloneApp().firstTime (heardAt_ + "|" + what + (clips ? "|clips" : "|soft"))) continue;
        if (clips) message ("Too loud at the interface. Turn its gain knob down", "Show", [this] { showLevel (true); });
        else message (voice ? String ("Your voice comes in soft") : "Your " + what + " comes in soft, so pedals and amps hardly answer", "Set the level", [this] { showLevel (true, true); });
        return;
    }
}
// On the meter at the top: the marks where hard notes should end are taller, and a level that is too low has its word.
void RigEditor::paintLevel (Graphics& g)
{
    const auto a = meters_.toFloat(); const auto& c = rig.inputs(); const float y = a.getCentreY() - 8.0f, goal = howhard::goal (c.instrument < 0 && c.mic >= 0); const Rectangle<float> bar { a.getX() + 30.0f, y - 4.0f, a.getWidth() - 30.0f, 8.0f };
    theme::tallMarks (g, bar, 1.0f + (goal - howhard::kAround) / 54.0f, 1.0f + (goal + howhard::kAround) / 54.0f, jmin (1.0f, 1.0f + Decibels::gainToDecibels (inPeak_, -54.0f) / 54.0f)); if (soft_ && ! peaks_[0].clip) theme::write (g, "Soft", a.withY (y - 8.0f).withHeight (16.0f), theme::caption(), theme::ink);
}
void RigEditor::startWith (const char* preset)
{
    for (auto& p : starterRigs (rig.registry())) if (p.name == preset) { if (const auto f = RigProcessor::builtInFile (text (p.group), text (p.name)); f.existsAsFile()) { std::string why; if (auto r = rig.readRig (f.loadFileAsString(), why)) p.rig = std::move (*r); } p.rig.name = p.name; rig.edit ([&] (mr::Engine& x) { x.load (std::move (p.rig), true); }); break; }
    selection = {}; refresh(); selectFirst();
}
void RigEditor::selectFirst()
{
    // The effect with the knob to turn first: the one that macro 1 holds. Without one the amp or the drive, then whatever comes first.
    const mr::BlockState* first = nullptr; int knob = -1; for (int m = 0; m < 2 && first == nullptr; ++m) for (const auto& b : state.bindings) if (first == nullptr && b.source == mr::Binding::Source::macro && b.sourceIndex == m && b.target == mr::Binding::Target::parameter) if (const auto* x = block (b.block); x != nullptr && x->enabled && ! x->effectId.starts_with ("utility.")) { first = x; knob = b.param; }
    const auto before = [&] (const mr::BlockState& a) { return first == nullptr || a.cell.row < first->cell.row || (a.cell.row == first->cell.row && a.cell.column < first->cell.column); };
    if (first == nullptr) for (const auto& b : state.blocks) if (b.enabled && (b.effectId.starts_with ("amp.") || b.effectId.starts_with ("drive.")) && before (b)) first = &b;
    if (first == nullptr) for (const auto& b : state.blocks) if (b.enabled && (first == nullptr || b.cell.row < first->cell.row || (b.cell.row == first->cell.row && b.cell.column < first->cell.column))) first = &b;
    if (first == nullptr) return; Selection s; s.kind = Selection::Kind::block; s.block = first->id; s.cell = first->cell; if (masterOpen_) { under_ = s; return; } selection = s; blockPanel_.show (s); if (knob >= 0) blockPanel_.lead (knob); grid_.repaint(); library_.repaint();
}
void RigEditor::welcome() { welcome_->setBounds (getLocalBounds()); welcome_->open(); }

void RigEditor::timerCallback()
{
    ++frame_; const double clock = Time::getMillisecondCounterHiRes(); const float since = (float) jlimit (0.0, 0.25, (clock - lastFrame_) * 0.001); lastFrame_ = clock; const bool seen = isShowing();       // nothing is drawn for a window that nobody sees
    stepByPedal();
    if (rig.edit ([] (mr::Engine& x) { return x.revision(); }) != seen_) refresh();
    if (frame_ % 6 == 0) masterChanged(); if (masterOpen_ && tab_ == rigPlace) master_->tick();
    const auto& m = rig.meters();
    const auto fall = [] (float& p, float now) { p = jmax (now, p * 0.94f); };
    if (! hears() && ++silent_ == 20 && std::exchange (asked_, false))
    {
        // Space was pressed just as the sound went away.
        rig.edit ([] (mr::Engine& x) { if (! x.drums().status().armed) x.drums().stop(); }); noSound();
    }
    const bool runs = sounding();
    if (const auto* b = rig.boothIfAny()) fall (outPeak_, b->level());
    fall (inPeak_, runs ? jmax (m.input[0].load(), m.input[1].load(), m.input[2].load()) : 0.0f); fall (outPeak_, runs ? jmax (m.output[0].load(), m.output[1].load()) : 0.0f);
    peaks_[0].step (inPeak_, 1.0f / 60.0f); peaks_[1].step (outPeak_, 1.0f / 60.0f);
    if (frame_ % 12 == 0) if (const bool a = browser_->altered(); a != name_.altered) { name_.altered = a; name_.repaint(); }
    if (stepWait_ > 0 && --stepWait_ == 0) takeStep(); if (frame_ % 6 == 3 && seen) lookUnder();
    if (frame_ % 12 == 6 && tab_ == rigPlace) scenes_.setAltered (rig.edit ([] (mr::Engine& x) { return x.sceneAltered(); }));
    if (tuning_ && frame_ % 15 == 0) rig.edit ([] (mr::Engine& x) { x.setTunerActive (true); });   // the Play page has a switch of its own
    if (tunerView_.isVisible() && frame_ % 2 == 0) { const auto t = rig.edit ([] (mr::Engine& e) { return e.tuner(); }); tunerView_.set (t.valid, t.midiNote, t.cents); }
    if (frame_ % 6 == 0) { showTempo(); const auto c = rig.inputs(); const bool on = c.instrumentGate.on || c.micGate.on; gate_.setToggleState (on, dontSendNotification); gate_.setButtonText (on ? "Gate on" : "Gate off"); }
    // The sound comes first: when it runs short of time, the light is drawn half as often and then not at all.
    if (clock - measured_ > 250.0) { drawing_ = (float) (drawn_ / jmax (1.0, clock - measured_)); measured_ = clock; drawn_ = 0.0; } effort_.step (runs ? m.cpu.load() : 0.0f, drawing_, since);
    if (tab_ == 0 && seen && (frame_ % (pace() == Effort::Pace::full ? 1 : pace() == Effort::Pace::half ? 2 : 4) == 0 || grid_.busy())) grid_.tick (pace() != Effort::Pace::still, runs);
    if (frame_ % 30 == 0) fitScreen();
    if (frame_ % 60 == 0) { comfort::apply(); if (contrastShown_ != theme::contrast) comfortChanged(); }
    if (frame_ % 30 == 0) hearCrackles();
    if (tab_ == 0 && frame_ % 6 == 0) blockPanel_.tick();
    if (tab_ > 0 && frame_ % 2 == 0) pages_[(size_t) tab_ - 1]->tick();
    if (browser_->isVisible() && frame_ % 2 == 0) browser_->tick(); if (welcome_->isVisible() && frame_ % 2 == 0) welcome_->tick(); if (frame_ % 2 == 0) for (Panel* s : strips()) if (s->isVisible()) s->tick();
    if (frame_ % 6 == 0) notices_.tick();
    if (frame_ % 10 == 0) places_.setLamp (4, rig.recorder.recording() || (rig.studioIfAny() != nullptr && rig.studioIfAny()->recording()));         // it goes on while other places are open
    watchBand();
    hearLevel (since);
    if (frame_ == 90 && standaloneApp().brokeOff > 0 && ! welcome_->isVisible())
    {
        if (std::exchange (standaloneApp().brokeOff, 0) < 2) message (".wirefx did not close properly the last time. Your rig is back");
        else { startWith ("Old Wooden Box"); message ("Started with a plain rig, because the last one ended the app twice", "Bring back my rig", [this] { if (standaloneApp().bringBack) standaloneApp().bringBack(); selection = {}; refresh(); selectFirst(); }); }
    }
    // What keeps the player from being heard stays in sight until it is solved.
    if (frame_ % 10 == 0 && ! toast_.busy())
    {
        const auto& app = standaloneApp(); const bool dead = app.devices != nullptr && silent_ > 90, off = app.inputMuted && app.inputMuted(), deaf = ! off && ! dead && ! rig.monitor; const String what = tab_ == settingsPlace || welcome_->isVisible() ? "" : dead ? "No sound device is running" : off ? "The input is off, so that nothing howls" : deaf && tab_ != recordPlace ? "The rig is not heard here: its monitor is off" : "";
        const bool stood = toast_.stays();
        if (what.isEmpty()) { if (toast_.stays()) toast_.hide(); }
        else if (what != toast_.text()) { if (dead) toast_.say (what, 0.0, "Choose a device", [this] { openSettings(); }); else if (deaf) toast_.say (what, 0.0, "Turn it on", [this] { rig.monitor = true; }); else toast_.say (what, 0.0, "Turn it on", [] { if (standaloneApp().muteInput) standaloneApp().muteInput (false); if (standaloneApp().save) standaloneApp().save(); }); }
        if (stood != toast_.stays()) { resized(); repaint(); }
    }
    // Once in a run, when an instrument has come: it can be played with nothing but the computer's keyboard.
    if (static bool told = false; frame_ % 10 == 0 && ! told && RigProcessor::libraryAtStart && tab_ != settingsPlace && ! keysPanel_->isVisible() && ! welcome_->isVisible() && ! toast_.busy() && ! toast_.stays() && plays()) { told = true; message ("Press A to P to play the instrument, Z and X for the octave", "Show the keys", [this] { showKeys (true); }); }
    if (frame_ % 2 == 0) keysPanel_->tick(); if (frame_ % 10 == 0 && blockPanel_.pageOpen()) roomForPage();      // the window was made lower
    toast_.step (1.0f / 60.0f);
    // The meters are drawn again only when they would look different.
    const auto at = [] (float v, float most) { return roundToInt (jlimit (0.0f, 1.0f, 1.0f + Decibels::gainToDecibels (v, -54.0f) / 54.0f) * most); }; const float w = (float) meters_.getWidth(); const int load = runs && cpu_.isEmpty() && m.cpu.load() > 0.6f ? roundToInt (m.cpu.load() * 100.0f) : 0;
    if (! cpu_.isEmpty() && seen && frame_ % 15 == 0) if (const int c = runs ? roundToInt (m.cpu.load() * 100.0f) : -1; c != cpuShown_) { cpuShown_ = c; repaint (cpu_.expanded (2, 6)); }
    const std::array<int, 7> now { at (inPeak_, w * 0.2f), at (outPeak_, w * 0.2f), at (peaks_[0].held, w), at (peaks_[1].held, w), (int) peaks_[0].clip, (int) peaks_[1].clip + (m.limiter.load() > 0.3f ? 2 : 0), load }; if (seen && frame_ % (pace() == Effort::Pace::full ? 1 : pace() == Effort::Pace::half ? 2 : 4) == 0 && now != metersShown_) { metersShown_ = now; repaint (meters_.expanded (2, 6)); }
}

// The device counts how often the sound was not ready in time. Said when it goes on, with the way out of it.
void RigEditor::hearCrackles()
{
    auto* devices = standaloneApp().devices; auto* d = devices != nullptr ? devices->getCurrentAudioDevice() : nullptr; if (d == nullptr || ! d->isPlaying()) { crackles_.forget(); return; }
    if (! crackles_.heard (devices->getXRunCount(), Time::getMillisecondCounterHiRes() * 0.001) || welcome_->isVisible()) return;
    const int next = Crackles::larger (*d); if (next == 0) { message (Crackles::advice (0)); return; }
    message (Crackles::advice (next), "Use " + String (next), [this, next]
    {
        auto* all = standaloneApp().devices; if (all == nullptr) return; auto s = all->getAudioDeviceSetup(); const auto before = s; s.bufferSize = next;
        if (all->setAudioDeviceSetup (s, true).isNotEmpty()) { all->setAudioDeviceSetup (before, true); message ("The device does not take this buffer", "Settings", [this] { openSettings(); }); return; }
        if (standaloneApp().save) standaloneApp().save(); crackles_.forget(); message ("The buffer is " + String (next) + " now");
    });
}

void RigEditor::paint (Graphics& g)
{
    drawnFrom_ = Time::getMillisecondCounterHiRes(); g.fillAll (theme::ground);
    if (! logo_.isEmpty() && g.clipRegionIntersects (logo_.getSmallestIntegerContainer())) { if (wholeName_) brand::drawName (g, logo_.withSizeKeepingCentre (logo_.getWidth(), 24.0f).translated (0.0f, -2.0f), theme::ink); else brand::drawMark (g, logo_.withSizeKeepingCentre (logo_.getWidth(), 20.0f), theme::ink); }
    if (tab_ == rigPlace) { theme::sheet (g, stage_.toFloat(), theme::panelRadius); theme::sheet (g, desk_.toFloat(), theme::panelRadius);
        // The chosen card and its surface belong together: a line in the colour of its light, raised under the card. The output has its own at the end of the rows.
        if (! tuning_ && ! tight_ && (masterOpen_ || (selection.kind == Selection::Kind::block && blockPanel_.shows())))
        {
            const auto t = masterOpen_ ? masterKey_.getBounds().toFloat() : grid_.tileOf (selection.cell).translated ((float) grid_.getX(), (float) grid_.getY()); const float y = (float) desk_.getY() - 1.0f, l = jmax ((float) stage_.getX() + 24.0f, t.getX() + 6.0f), r = jmin ((float) stage_.getRight() - 24.0f, t.getRight() - 6.0f), up = 7.0f; const auto c = light::colour (masterOpen_ ? light::Hue::steel : blockPanel_.hue(), 0.82f);
            if (r - l > 20.0f) { Path p; p.startNewSubPath ((float) stage_.getX(), y); p.lineTo (l - 10.0f, y); p.cubicTo (l - 3.0f, y, l - 4.0f, y - up, l + 5.0f, y - up); p.lineTo (r - 5.0f, y - up); p.cubicTo (r + 4.0f, y - up, r + 3.0f, y, r + 10.0f, y); p.lineTo ((float) stage_.getRight(), y); g.setColour (c.withAlpha (0.55f)); g.strokePath (p, PathStrokeType (1.4f)); g.setColour (c); Path tab; tab.addRoundedRectangle (l + 2.0f, y - up - 1.0f, r - l - 4.0f, 5.0f, 2.5f); g.fillPath (tab); }
        }
    }
    else theme::sheet (g, stage_.getUnion (desk_).toFloat(), theme::panelRadius);

    // What comes in and what goes out, and beside it the load of the audio thread. Where that is hidden it is named only when it becomes a matter.
    const float cpu = sounding() ? rig.meters().cpu.load() : 0.0f;
    if (! cpu_.isEmpty() && g.clipRegionIntersects (cpu_.expanded (2, 6))) { const auto c = cpu_.toFloat(); const float y = c.getCentreY(); theme::write (g, "CPU", c.withY (y - 17.0f).withHeight (16.0f), theme::caption(), theme::faint, Justification::centredRight); theme::write (g, sounding() ? String (roundToInt (cpu * 100.0f)) + "%" : String ("-"), c.withY (y + 1.0f).withHeight (16.0f), theme::caption(), cpu > 0.85f ? theme::alarm : cpu > 0.6f ? theme::ink : theme::dim, Justification::centredRight); }
    if (! g.clipRegionIntersects (meters_.expanded (2, 6))) return; auto a = meters_.toFloat();
    if (cpu > 0.6f && cpu_.isEmpty()) { theme::write (g, "CPU " + String (roundToInt (cpu * 100.0f)) + "%", a, theme::caption(), cpu > 0.85f ? theme::alarm : theme::ink, Justification::centredRight); return; }
    const auto line = [&] (float y, float peak, const Peak& p, const char* label)
    {
        const auto at = [] (float v) { return 1.0f + Decibels::gainToDecibels (v, -54.0f) / 54.0f; }; const Rectangle<float> bar { a.getX() + 30.0f, y - 4.0f, a.getWidth() - 30.0f, 8.0f };
        theme::write (g, p.clip ? "CLIP" : label, a.withY (y - 8.0f).withHeight (16.0f), theme::caption(), p.clip ? theme::alarm : theme::faint); theme::meter (g, bar, at (peak));
        if (const float h = jmin (1.0f, at (p.held)); h > 0.04f) { g.setColour (p.held >= 1.0f ? theme::alarm : theme::ink); g.fillRect (bar.getX() + bar.getWidth() * h - 2.0f, bar.getY() - 1.0f, 2.0f, 10.0f); }
    };
    line (a.getCentreY() - 8.0f, inPeak_, peaks_[0], soft_ ? "" : "In"); paintLevel (g); line (a.getCentreY() + 8.0f, outPeak_, peaks_[1], rig.meters().limiter.load() > 0.3f ? "Limit" : "Out");      // the limiter at the output is at work
}

void RigEditor::resized()
{
    using namespace theme; const bool slim = getWidth() < 1280, fitted = toast_.fits();
   #if JUCE_MAC
    const bool marked = getWidth() >= 1200;     // on the screen of a MacBook Air the window opens with 1240: the mark has room there
   #else
    const bool marked = ! slim;
   #endif
    auto r = getLocalBounds().reduced (edge, 0); auto top = r.removeFromTop (60).reduced (0, 12); r.removeFromBottom (keysPanel_->isVisible() || (toast_.stays() && ! (tab_ == rigPlace && toast_.fits())) ? 32 : edge);   // what stays has the line at the foot to itself, and the keys leave it to the mark of the maker and the line of help

    for (Panel* s : strips()) if (s->isVisible()) { s->setBounds (r.removeFromTop (compare::Bar::kHeight)); r.removeFromTop (gutter); }

    // Left the preset, in the middle the places, right what belongs to all of them.
    // The preset stays where it is, whichever place is open: one presses its arrows again and again.
    auto left = top, right = top; wholeName_ = getWidth() >= 1400; logo_ = {}; if (marked) { logo_ = left.removeFromLeft (wholeName_ ? 92 : 40).toFloat(); left.removeFromLeft (space::m); } home_.setVisible (! logo_.isEmpty()); home_.setBounds (logo_.getSmallestIntegerContainer());
    list_.setBounds (left.removeFromLeft (control)); left.removeFromLeft (space::s);
    keysSign_.setBounds (left.removeFromLeft (control)); left.removeFromLeft (space::s); const bool keys = keysPanel_->isVisible();
    toast_.lift = 0; if (keys) { keysPanel_->setBounds (r.removeFromBottom (keysPanelHeight (getHeight()))); r.removeFromBottom (gutter); keysPanel_->toFront (false); toast_.lift = keysPanel_->getHeight(); }
    band_->setVisible (band_->wanted()); if (band_->isVisible()) { r = band_->lay (r, keys ? r.getBottom() : getHeight() - 30); toast_.lift += BandStrip::kHeight + space::s; } const int foot = band_->isVisible() ? band_->getY() : getHeight();      // above the line of help, and above the keys
    name_.setBounds (left.removeFromLeft (slim ? 176 : 232)); before_.setBounds (name_.getBounds().withWidth (TitleButton::kEnd)); next_.setBounds (name_.getBounds().removeFromRight (TitleButton::kEnd));
    gear_.setBounds (right.removeFromRight (control)); right.removeFromRight (space::m); meters_ = right.removeFromRight (slim ? 72 : 92); right.removeFromRight (space::s); cpu_ = {}; if (rig.showCpu) { cpu_ = right.removeFromRight (34); right.removeFromRight (space::s); } corner_.setBounds ((cpu_.isEmpty() ? meters_ : meters_.getUnion (cpu_)).expanded (6, 0));
    const bool words = getWidth() >= 1440; ask_.setButtonText (words ? "No sound?" : "?"); ask_.setBounds (right.removeFromRight (words ? 84 : 28)); right.removeFromRight (space::s);
    output_.setTextBoxStyle (slim ? Slider::NoTextBox : Slider::TextBoxRight, false, 58, 22); output_.setBounds (right.removeFromRight (slim ? 72 : getWidth() >= 1500 ? 164 : 140)); right.removeFromRight (space::m);
    tap_.setBounds (right.removeFromRight (48)); tempo_.setBounds (right.removeFromRight (slim ? 76 : 84)); lock_.setBounds (right.removeFromRight (slim ? 20 : 24)); right.removeFromRight (space::s); tuner_.setBounds (right.removeFromRight (62));
    const int wide = slim ? 60 : 76, w = 5 * wide + 6, lo = name_.getRight() + space::s, hi = tuner_.getX() - space::s; places_.setBounds (jlimit (lo, jmax (lo, hi - w), getWidth() / 2 - w / 2), top.getY(), jmin (w, hi - lo), control);

    // One column for both lists. Beside the rig it says which one it holds; beside the other places there are only presets.
    // The column ends above the mark of the maker.
    const bool here = tab_ == rigPlace, roomy = here || getWidth() >= Library::kBeside; if (roomy) floating_ = false; const bool open = here ? (getWidth() >= Library::kBeside ? rig.library : rig.librarySmall).load() : aside_ && (roomy || floating_), presets = presets_ || ! here; const int columnWidth = getWidth() >= Library::kBeside ? Library::kWidth : Library::kSmall;
    auto side = open && roomy ? r.removeFromLeft (columnWidth) : r.withWidth (Library::kWidth); side.removeFromBottom (jmax (0, side.getBottom() - jmin (getHeight() - 38, foot - space::s))); if (open && roomy) r.removeFromLeft (gutter); const auto whole = r;
    lists_.setVisible (open && here); if (here) { lists_.setBounds (side.removeFromTop (control)); side.removeFromTop (space::s); lists_.choose (presets ? 0 : 1); }
    library_.setBounds (side); library_.setVisible (open && ! presets); const bool fresh = open && presets && ! browser_->isVisible(); browser_->setBounds (side); browser_->setVisible (open && presets); if (fresh) browser_->open(); curtain_.setBounds (Rectangle<int> (0, 60, side.getRight() + gutter, foot - 60)); curtain_.setVisible (open && floating_); if (floating_) for (auto* c : std::initializer_list<Component*> { &curtain_, &library_, browser_.get(), &lists_ }) c->toFront (false);
    list_.setToggleState (open, dontSendNotification); list_.setTooltip (open ? "Hide the list" : "Show the list");

    // The rig: a line of what belongs to it, then the way of the signal, then the device that is chosen.
    // A small window has no room for a strip, the rig and the device: the device waits, unless one tunes or has the master open.
    tight_ = here && stripOpen() && r.getHeight() < (compare_->isVisible() ? 460 : 480) && ! tuning_ && ! masterOpen_; lower();
    stage_ = r.removeFromTop (jmin (grid_.neededHeight() + control + space::m + pad + space::m, tight_ ? r.getHeight() : r.getHeight() * (blockPanel_.pageOpen() && ! masterOpen_ ? 34 : getHeight() >= 800 ? 49 : 46) / 100));      // the page of an instrument needs the height more than empty rows do
    r.removeFromTop (gutter); desk_ = r;
    auto s = stage_.reduced (pad, 0).withTrimmedTop (space::l).withTrimmedBottom (space::m); auto head = s.removeFromTop (control); s.removeFromTop (space::s); grid_.setBounds (s.expanded (8, 0));
    gate_.setBounds (head.removeFromLeft (84).translated (-16, 0));   // its word stands above the names of the rows
    masterKey_.setBounds (head.removeFromRight (84).translated (16, 0)); all_.setBounds (head.removeFromRight (control)); head.removeFromRight (space::l); redo_.setBounds (head.removeFromRight (control)); head.removeFromRight (space::xs); undo_.setBounds (head.removeFromRight (control)); head.removeFromRight (space::s); const bool wideRow = stage_.getWidth() >= 860; versus_.setVisible (here && wideRow); if (wideRow) versus_.setBounds (head.removeFromRight (76)); free_.setBounds (head.removeFromRight (92));      // in a narrow row the comparison is reached from the strip
   
    head.removeFromLeft (space::xl); sceneRoom_ = jmin (slim ? 300 : 440, head.getWidth() - space::xl); scenes_.setBounds (head.removeFromLeft (scenes_.wants (sceneRoom_))); toast_.room = tab_ == rigPlace ? head.reduced (space::s, 0) : Rectangle<int>();
    blockPanel_.setBounds (desk_.withRight (getWidth()).withBottom (keys ? keysPanel_->getY() : toast_.stays() && ! toast_.fits() ? desk_.getBottom() : getHeight())); blockPanel_.beyond = { 0, 0, blockPanel_.getBottom() - desk_.getBottom(), getWidth() - desk_.getRight() }; master_->beyond = blockPanel_.beyond; if (master_->getBounds() == blockPanel_.getBounds()) master_->resized(); else master_->setBounds (blockPanel_.getBounds());
    if (tab_ == rigPlace && masterOpen_ && toast_.room.getWidth() < 340) toast_.room = master_->spare() + master_->getPosition();      // no room in the line above the rig
    if (tab_ != rigPlace) { stage_ = whole; desk_ = whole; } for (auto& p : pages_) p->setBounds (band_->page (whole));
    // The tuner covers neither the rig nor the meters: it stands where the device is, for as long as one tunes.
    tunerView_.setBounds (here && ! tight_ ? desk_.withSizeKeepingCentre (jmin (560, desk_.getWidth()), jmin (260, desk_.getHeight())) : Rectangle<int> (460, 220).withCentre ({ getWidth() / 2, 60 + 110 }));
    if (tab_ != rigPlace && isPositiveAndBelow (tab_ - 1, (int) pages_.size())) { auto& p = *pages_[(size_t) tab_ - 1]; toast_.room = p.spare() + p.getPosition(); }
    toast_.foot = Rectangle<int> (250, getHeight() - 29, getWidth() - 270, 28); welcome_->setBounds (getLocalBounds()); toast_.place(); if (welcome_->isVisible()) welcome_->toFront (false);
    // The height of the page hangs on whether the message has a place above, and that was the place of the page before: once more with the one of this page.
    if (toast_.stays() && toast_.fits() != fitted && ! again_) { const ScopedValueSetter<bool> once (again_, true); resized(); }
}

bool RigEditor::keyPressed (const KeyPress& k)
{
    if (locked_) return lockedKey (k); if (comparing() && compare_->keyPressed (k)) return true;
    if (k == KeyPress::escapeKey && carryBack()) return true;
    if (setlist::key (rig, k)) { refresh(); return true; }
    for (const int p : { rigPlace, playPlace, loopPlace, drumPlace, recordPlace }) if (k == keyOf (p)) { showTab (p); return true; }
    if (k == keyOf (settingsPlace)) { gear_.onClick(); return true; }
    if (k == KeyPress (KeyPress::returnKey, ModifierKeys::commandModifier, 0)) return toast_.act();
    if (k == KeyPress::escapeKey && rig.keys.router.stepNow() >= 0) { rig.keys.silence(); message ("All notes off"); return true; }
    if (k == KeyPress ('z', ModifierKeys::commandModifier, 0)) { undo(); return true; }
    if (k == KeyPress ('y', ModifierKeys::commandModifier, 0) || k == KeyPress ('z', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0)) { undo (true); return true; }
    if (k == KeyPress ('f', ModifierKeys::commandModifier, 0))
    {
        if (tab_ == settingsPlace) { pages_[(size_t) tab_ - 1]->search ({}); return true; }
        if (showsPresets()) { browser_->find(); return true; }      // in the list that is in sight
        if (tab_ != rigPlace) showTab (rigPlace); if (library_.isVisible()) library_.lookFor(); else showLibrary (true);
        return true;
    }
    if (k == KeyPress ('s', ModifierKeys::commandModifier, 0)) { if (comparing()) message ("Finish comparing first"); else browser_->saveNow(); return true; }
    if (k == KeyPress ('s', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0)) { saveAs(); return true; }
    if (k == KeyPress ('o', ModifierKeys::commandModifier, 0)) { openFile(); return true; }
    if (k.getModifiers().isCommandDown() && RigProcessor::standalone())
    {
        const int c = k.getKeyCode(); if (c == '+' || c == '=' || c == KeyPress::numberPadAdd) { setZoom (rig.zoom + 0.1f); return true; }
        if (c == '-' || c == KeyPress::numberPadSubtract) { setZoom (rig.zoom - 0.1f); return true; } if (c == '0' || c == KeyPress::numberPad0) { setZoom (1.0f); return true; }
    }
    const auto typed = k.getModifiers().isAnyModifierKeyDown() ? juce_wchar (0) : CharacterFunctions::toLowerCase (k.getTextCharacter());
    if (k == KeyPress::pageUpKey || typed == '[' || k == KeyPress::pageDownKey || typed == ']') { stepPreset (k == KeyPress::pageUpKey || typed == '[' ? -1 : 1); return true; }
    if (typed == '\\' || typed == (juce_wchar) 0x20a9) { browser_->last(); return true; }      // the won sign stands on the same key of a Korean keyboard
    // With the presets in sight up and down go through them; the rig takes its arrows before they come here.
    if ((k == KeyPress::upKey || k == KeyPress::downKey) && showsPresets()) { stepPreset (k == KeyPress::downKey ? 1 : -1); return true; }
    if (typed == 't') { if (tab_ != playPlace) tuner_.onClick(); return true; }
    if ((typed == ',' || typed == '.') && tab_ == rigPlace && selection.kind == Selection::Kind::block) { stepEffect (typed == '.' ? 1 : -1); return true; }
    if (typed == 'm' && tab_ == rigPlace) { openMaster (! masterOpen_); if (masterOpen_ && isShowing()) master_->grabKeyboardFocus(); return true; }
    if (typed == 'o') { if (name_.altered) name_.hold (true); return true; }
    // From the inside to the outside: the tuner, the settings, the master, the keys back to the rig, then the word CLIP.
    if (k == KeyPress::escapeKey)
    {
        if (tuning_) tuner_.onClick(); else if (tab_ == settingsPlace) showTab (lastTab_); else if (tab_ == rigPlace && masterOpen_) openMaster (false); else if (tab_ == rigPlace && ! grid_.hasKeyboardFocus (true) && ! hasKeyboardFocus (false)) grid_.grabKeyboardFocus();
        else if (compare_->free()) compare_->cancel(); else if (peaks_[0].clip || peaks_[1].clip) { for (auto& p : peaks_) p.clip = false; } else return false; return true;
    }
    if (k == KeyPress ('l', ModifierKeys::commandModifier, 0)) { showLibrary (! library_.isVisible()); return true; }
    if (! k.getModifiers().isAnyModifierKeyDown() && k.getTextCharacter() >= '1' && k.getTextCharacter() <= '8') { toScene (k.getTextCharacter() - '1'); return true; }
    if (k == KeyPress (KeyPress::spaceKey, ModifierKeys::shiftModifier, 0)) { if (! comparing()) compare_->beginFree(); return true; }
    if (k == KeyPress::spaceKey && RigProcessor::standalone())
    {
        band_->space(); return true;
    }
    return false;
}

bool RigEditor::keyStateChanged (bool) { if (name_.holding() && ! name_.isDown() && ! KeyPress::isKeyCurrentlyDown ('O')) name_.hold (false); return false; }

void RigEditor::saveAs()
{
    chooser_ = std::make_unique<FileChooser> (ko ("Save preset"), RigProcessor::presetFolder().getChildFile (File::createLegalFileName (text (state.name)) + ".mrig"), "*.mrig");
    chooser_->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [safe = SafePointer<RigEditor> (this)] (const FileChooser& f)
    {
        if (safe == nullptr || f.getResult() == File()) return;
        String error; const auto file = f.getResult().withFileExtension ("mrig");
        safe->settleScene(); const bool ok = safe->rig.saveRig (file, error);
        safe->message (ok ? ko ("Saved: ") + file.getFileNameWithoutExtension() : error);
        if (ok) { safe->refresh(); safe->browser_->sync(); }
    });
}
void RigEditor::openFile()
{
    chooser_ = std::make_unique<FileChooser> (ko ("Open preset"), RigProcessor::presetFolder(), "*.mrig");
    chooser_->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<RigEditor> (this)] (const FileChooser& f)
    {
        if (safe == nullptr || f.getResult() == File()) return;
        String error; if (! safe->rig.loadRig (f.getResult(), error)) { safe->message (error); return; }
        safe->selection = {}; safe->refresh();
    });
}
