// Draws devices into one PNG, without the engine or an audio device:
//   DeviceSheet out.png <height> <columns> <block id> [<block id> ...]
// An id may end in "!" to show the block switched off, or in "@120": while a string is plucked twice a second, after 120 ms of it. "+" before it: only its sign.
#include "../Source/dsp/Catalog.h"
#include "../Source/plugin/device/Device.h"
#include "../Source/plugin/device/Face.h"

#include <cstring>
#include <iostream>

using namespace juce;

int main (int argc, char** argv)
{
    if (argc < 5) { std::cout << "DeviceSheet out.png height columns id..." << std::endl; return 2; }
    ScopedJuceInitialiser_GUI gui; SharedResourcePointer<theme::Look> look;
    static mr::Registry registry; mr::registerAll (registry);
    const int h = String (argv[2]).getIntValue(), columns = jmax (1, String (argv[3]).getIntValue());
    std::vector<Image> pictures; double slowest = 0.0; String slow;
    for (int i = 4; i < argc; ++i)
    {
        String id (argv[i]); const bool sign = id.startsWithChar ('+'); id = id.trimCharactersAtStart ("+"); const int after = id.contains ("@") ? id.fromFirstOccurrenceOf ("@", false, false).getIntValue() : -1; id = id.upToFirstOccurrenceOf ("@", false, false); auto played = std::make_shared<float> (0.0f); const bool on = ! id.endsWithChar ('!'); id = id.trimCharactersAtEnd ("!");
        const auto* def = registry.find (id.toStdString()); if (def == nullptr) { std::cout << "unknown: " << id << std::endl; continue; }
        auto values = std::make_shared<std::vector<float>>(); for (const auto& p : def->info.params) values->push_back (p.def);
        device::Context c; c.def = def; c.get = [values] (int p) { return (*values)[(size_t) p]; }; c.set = [values] (int p, float v) { (*values)[(size_t) p] = v; };
        c.enabled = [on] { return on; }; c.levelIn = [played] { return *played; }; c.levelOut = [played] { return *played * 1.2f; }; 
        // A string plucked twice a second runs through the effect itself, so that what it says about itself is true.
        auto fx = std::shared_ptr<mr::Effect> (def->create()); fx->prepare (48000.0, 800); for (int p = 0; p < (int) values->size(); ++p) fx->setParameter (p, (*values)[(size_t) p]); fx->reset();
        c.readout = [fx] (const char* n) { for (int k = 0; k < fx->numReadouts(); ++k) if (std::strcmp (fx->readoutName (k), n) == 0) return fx->readout (k); return std::numeric_limits<float>::quiet_NaN(); };
        auto heard = std::make_shared<float> (0.0f); if (after >= 0) c.levelOut = [heard] { return *heard; };
        std::vector<float> left (800), right (800); int sample = 0; const auto pluck = [&] { float in = 0.0f; for (int k = 0; k < 800; ++k, ++sample) { const double t = (sample % 24000) / 48000.0, x = 0.6 * std::exp (-3.0 * t) * std::sin (2.0 * 3.141592653589793 * 196.0 * t); left[(size_t) k] = right[(size_t) k] = (float) x; in = jmax (in, (float) std::abs (x)); } mr::Block b; b.left = left.data(); b.right = right.data(); b.numSamples = 800; fx->process (b); *played = in; *heard = 0.0f; for (const float x : left) *heard = jmax (*heard, std::abs (x)); };
        if (sign) { Image im (Image::RGB, roundToInt ((float) h * 1.6f), h, true); { Graphics g (im); g.fillAll (Colours::black); if (h > 60) device::portrait (g, im.getBounds().toFloat().reduced (2.0f), c); else device::miniature (g, im.getBounds().toFloat().reduced (2.0f), def->info); } pictures.push_back (im); continue; }
        auto v = device::DeviceView::create (c); v->title = device::text (def->info.reference); v->note = "Large card"; v->setSize (roundToInt ((float) h * (v->aspect() > 0.0f ? v->aspect() : 2.2f)), h);
        for (int k = 0; k < 60; ++k) v->tick (1.0f / 60.0f); for (int k = 0; k * 1000 / 60 < after; ++k) { pluck(); v->tick (1.0f / 60.0f); }
        pictures.push_back (v->createComponentSnapshot (v->getLocalBounds(), true, 1.0f));
        const auto t0 = Time::getMillisecondCounterHiRes(); for (int k = 0; k < 5; ++k) v->createComponentSnapshot (v->getLocalBounds(), true, 1.0f);
        if (const double ms = (Time::getMillisecondCounterHiRes() - t0) / 5.0; ms > slowest) { slowest = ms; slow = id; }
        String rest; for (const int p : v->details()) rest << device::text (def->info.params[(size_t) p].name) << ", "; std::cout << id << "  drawer: " << rest << std::endl;
    }
    if (pictures.empty()) return 1;
    int w = 0, rows = ((int) pictures.size() + columns - 1) / columns;
    for (int r = 0; r < rows; ++r) { int x = 12; for (int k = 0; k < columns && r * columns + k < (int) pictures.size(); ++k) x += pictures[(size_t) (r * columns + k)].getWidth() + 12; w = jmax (w, x); }
    Image sheet (Image::RGB, w, rows * (h + 12) + 12, true);
    { // the picture is complete only when its Graphics is gone
    Graphics g (sheet); g.fillAll (theme::panel);
    for (int r = 0; r < rows; ++r) { int x = 12; for (int k = 0; k < columns && r * columns + k < (int) pictures.size(); ++k) { const auto& p = pictures[(size_t) (r * columns + k)]; g.drawImageAt (p, x, 12 + r * (h + 12)); x += p.getWidth() + 12; } }
    }
    const auto file = File::getCurrentWorkingDirectory().getChildFile (String (argv[1])); file.deleteFile();
    if (auto o = file.createOutputStream()) PNGImageFormat().writeImageToStream (sheet, *o);
    std::cout << "slowest repaint " << slowest << " ms (" << slow << ")" << std::endl; return 0;
}
