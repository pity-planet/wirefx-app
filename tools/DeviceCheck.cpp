// Lays out the device of every block at the sizes the app gives it and lists what a player
// would trip over: knobs too small to grab, controls on top of each other or outside, and
// lettering that does not fit.   DeviceCheck [part of an id]...
// It sees the shared controls only. What a device draws by itself needs a look at a picture.
#include "../Source/dsp/Catalog.h"
#include "../Source/plugin/device/Device.h"

#include <iostream>

using namespace juce;

namespace
{
struct Box { const char* name; float w, h; };
constexpr Box boxes[] { { "smallest window", 640, 254 }, { "drawer open", 600, 330 }, { "default, 4 rows", 880, 330 }, { "default, 1 row", 880, 450 }, { "large window", 1900, 900 } };

float width (const String& t, Font f) { return GlyphArrangement::getStringWidth (f, t); }

// What can be seen of a control. A knob has empty corners, which may well lie over another.
std::vector<Rectangle<float>> seen (Component& c)
{
    auto a = c.getBounds().toFloat();
    if (dynamic_cast<device::FootSwitch*> (&c) != nullptr) { const float d = jmin (a.getWidth(), a.getHeight()) * 0.58f; return { a.withSizeKeepingCentre (d, d) }; }
    auto* k = dynamic_cast<device::Knob*> (&c); if (k == nullptr) return { a };
    std::vector<Rectangle<float>> r;
    if (k->showName)
    {
        const float letters = jlimit (13.0f, 17.0f, a.getHeight() * 0.16f); const auto name = a.removeFromBottom (letters + 3.0f);
        r.push_back (name.withSizeKeepingCentre (jmin (name.getWidth(), width (k->getTitle(), theme::font (letters * 0.8f))), letters * 0.8f));
    }
    const float d = jmin (a.getWidth(), a.getHeight()) * 0.76f; r.push_back (a.withSizeKeepingCentre (d, d)); return r;
}
} // namespace

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui; SharedResourcePointer<theme::Look> look;
    static mr::Registry registry; mr::registerAll (registry);
    int blocks = 0, bad = 0, problems = 0;
    for (const auto& def : registry.all())
    {
        const String id (def->info.id); bool wanted = argc < 2; for (int i = 1; i < argc; ++i) wanted = wanted || id.contains (argv[i]);
        if (! wanted) continue;
        ++blocks; const auto& params = def->info.params;
        std::vector<float> values; for (const auto& p : params) values.push_back (p.def);
        device::Context c; c.def = def.get(); c.get = [&] (int p) { return values[(size_t) p]; }; c.set = [&] (int p, float v) { values[(size_t) p] = v; }; c.enabled = [] { return true; };
        auto v = device::DeviceView::create (c); std::map<String, StringArray> found;
        for (const auto& b : boxes)
        {
            float h = b.h, w = h * v->aspect(); if (w > b.w) { if (w * 0.86f > b.w) h = b.w / (v->aspect() * 0.86f); w = b.w; }  // as in BlockPanel::resized
            v->setSize (roundToInt (w), roundToInt (h));
            const auto say = [&] (const String& what) { found[what].addIfNotAlreadyThere (b.name); };
            const auto nameOf = [] (Component* x) { return x->getTitle().isNotEmpty() ? x->getTitle() : String ("foot switch"); };
            for (int i = 0; i < v->getNumChildComponents(); ++i)
            {
                auto* a = v->getChildComponent (i); if (! a->isVisible()) continue;
                const auto r = a->getBounds(); const auto name = nameOf (a);
                if (! v->getLocalBounds().expanded (1).contains (r)) say (name + ": outside the device");
                if (auto* k = dynamic_cast<device::Knob*> (a))
                {
                    const float letters = k->showName ? jlimit (13.0f, 17.0f, (float) r.getHeight() * 0.16f) : 0.0f, room = jmin ((float) r.getWidth(), (float) r.getHeight() - (k->showName ? letters + 3.0f : 0.0f));
                    if (room * 0.7f < 20.0f) say (name + ": knob only " + String (roundToInt (jmax (0.0f, room * 0.7f))) + " px wide");
                    if (k->showName && width (name, theme::font (letters * 0.8f)) * 0.7f > (float) r.getWidth()) say (name + ": name cut off");
                }
                else if (auto* s = dynamic_cast<device::Selector*> (a))
                {
                    const mr::ParamSpec* spec = nullptr; for (const auto& p : params) if (device::text (p.name) == name) spec = &p;
                    const float fw = (float) r.getWidth(), fh = jmin (30.0f, (float) r.getHeight() - (s->showName ? 17.0f : 0.0f));
                    if (fh < 17.0f || fw < 34.0f) say (name + ": selector only " + String (roundToInt (fw)) + " x " + String (roundToInt (fh)) + " px");
                    if (spec != nullptr)
                    {
                        StringArray texts; if (spec->unit == mr::Unit::onOff) texts = { "Off", "On" }; else for (const auto& t : spec->choices) texts.add (device::text (t));
                        const int n = texts.size(); const bool keys = n <= 4 && fw / (float) jmax (1, n) > 30.0f; const float space = keys ? (fw - 6.0f) / (float) n - 2.0f : fw - 30.0f;
                        StringArray cut; for (const auto& t : texts) if (width (t, theme::strong (keys ? 12.0f : 12.5f)) * 0.75f > space) cut.add (t);
                        if (! cut.isEmpty()) say (name + ": choices cut off: " + cut.joinIntoString (", ", 0, 4) + (cut.size() > 4 ? " and " + String (cut.size() - 4) + " more" : String()));
                    }
                }
                for (int j = 0; j < i; ++j)
                {
                    auto* o = v->getChildComponent (j); if (! o->isVisible()) continue;
                    bool over = false; for (const auto& p : seen (*a)) for (const auto& q : seen (*o)) { const auto x = p.getIntersection (q); over = over || (x.getWidth() > 2.0f && x.getHeight() > 2.0f); }
                    if (over) say (name + " and " + nameOf (o) + ": on top of each other");
                }
            }
        }
        if (found.empty()) continue;
        ++bad; std::cout << id << std::endl;
        for (const auto& [what, where] : found) { ++problems; std::cout << "    " << what << "   [" << where.joinIntoString ("; ") << "]" << std::endl; }
    }
    std::cout << std::endl << blocks << " blocks, " << bad << " with problems, " << problems << " problems" << std::endl;
    return bad > 0;
}
