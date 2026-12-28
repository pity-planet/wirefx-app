// What the manual of the effects is written from: one line of JSON for every effect that stands in the lists, and its sign as a picture.
//     ManualData <folder>      writes effects.jsonl and signs/<id>.png there
#include "../Source/plugin/Library.h"
#include "../Source/plugin/PluginEditor.h"
#include "../Source/plugin/EffectFacts.h"
#include "../Source/plugin/OwnNames.h"
#include "../Source/plugin/Starts.h"
#include "../Source/plugin/device/Face.h"
#include "../Source/plugin/device/Relevance.h"

using namespace juce;

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui; if (argc < 2) return 1; const auto folder = File::getCurrentWorkingDirectory().getChildFile (String (argv[1])); const auto signs = folder.getChildFile ("signs"); signs.createDirectory(); mr::Registry reg; mr::registerAll (reg); const auto text = [] (const std::string& s) { return String::fromUTF8 (s.c_str()); }; String out; int n = 0;
    for (const auto& e : effectEntries (reg))
    {
        const auto& i = e.def->info; auto* o = new DynamicObject(); const var whole (o); std::vector<float> usual; for (const auto& p : i.params) usual.push_back (p.def); const auto sleep = relevance::of (i.id, i.params, usual.data());
        o->setProperty ("id", String (i.id)); o->setProperty ("category", String (categories()[(size_t) e.category].name)); o->setProperty ("shelf", String (shelves()[(size_t) categories()[(size_t) e.category].group].name)); o->setProperty ("kind", e.kind); o->setProperty ("maker", e.maker); o->setProperty ("model", e.model); o->setProperty ("own", ownNameOf (i.id) != nullptr); o->setProperty ("year", yearOf (i)); o->setProperty ("text", soundOf (i));
        o->setProperty ("how", i.method == mr::Method::circuit ? "circuit" : i.method == mr::Method::behavioural ? "behaviour" : "utility"); o->setProperty ("note", text (i.note)); if (const int l = relevance::leading (i, usual); l >= 0) o->setProperty ("leading", text (i.params[(size_t) l].name));
        Array<var> dials; for (size_t k = 0; k < i.params.size(); ++k)
        {
            const auto& p = i.params[k]; auto* q = new DynamicObject(); q->setProperty ("name", text (p.name)); q->setProperty ("from", device::format (p, p.min)); q->setProperty ("to", device::format (p, p.max)); q->setProperty ("usual", device::format (p, p.def));
            if (! p.choices.empty()) { Array<var> c; for (const auto& s : p.choices) c.add (text (s)); q->setProperty ("choices", c); q->removeProperty ("from"); q->removeProperty ("to"); } if (! std::isnan (p.edge)) q->setProperty ("breaksUpAt", device::format (p, p.edge)); if (k < sleep.size() && sleep[k] == relevance::away) q->setProperty ("otherChannel", true); dials.add (var (q));
        }
        o->setProperty ("dials", dials); Array<var> starts; for (const auto* s : startsFor (i.id))
        {
            auto* q = new DynamicObject(); q->setProperty ("name", text (s->name)); q->setProperty ("use", text (s->use)); String set; for (const auto& [id, v] : s->values) for (const auto& p : i.params) if (p.id == id) set << (set.isEmpty() ? "" : ", ") << text (p.name) << " " << device::format (p, v); q->setProperty ("set", set); starts.add (var (q));
        }
        o->setProperty ("starts", starts); out << JSON::toString (whole, true) << "\n";
        Image im (Image::ARGB, 192, 144, true); { Graphics g (im); device::miniature (g, { 8.0f, 6.0f, 176.0f, 132.0f }, i); } const auto f = signs.getChildFile (String (i.id) + ".png"); f.deleteFile(); if (auto s = f.createOutputStream()) PNGImageFormat().writeImageToStream (im, *s); ++n;
    }
    folder.getChildFile ("effects.jsonl").replaceWithText (out, false, false, "\n"); std::printf ("%d effects\n", n); return 0;
}
