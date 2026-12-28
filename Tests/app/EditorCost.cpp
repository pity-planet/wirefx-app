// What the drawing of the main window costs: at rest, while something is played, and with the audio short of time.
// Nothing is opened: the window stands on a desktop that nobody sees (Nowhere.h) and is drawn by JUCE's own software
// renderer, in the pieces that a real window would be asked for. The real window is drawn by Windows, on the graphics
// card: these figures are for comparing one version of the app with the next one, not for what the task manager shows.
//   EditorCost [seconds]
#include "plugin/PluginEditor.h"
#include "Nowhere.h"
#include <cstdio>
#include <thread>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }
using namespace juce;

#if JUCE_WINDOWS
extern "C" { __declspec(dllimport) void* __stdcall GetCurrentThread(); __declspec(dllimport) int __stdcall GetThreadTimes (void*, struct _FILETIME*, struct _FILETIME*, struct _FILETIME*, struct _FILETIME*); }
static double busy() { uint64 made = 0, gone = 0, kernel = 0, user = 0; GetThreadTimes (GetCurrentThread(), (struct _FILETIME*) &made, (struct _FILETIME*) &gone, (struct _FILETIME*) &kernel, (struct _FILETIME*) &user); return (double) (kernel + user) * 1.0e-4; }
#else
static double busy() { return Time::getMillisecondCounterHiRes(); }
#endif

int main (int argc, char** argv)
{
    RigProcessor::libraryAtStart = false; ScopedJuceInitialiser_GUI gui; const double seconds = argc > 1 ? String (argv[1]).getDoubleValue() : 5.0;
    std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter())); p->setPlayConfigDetails (2, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256);
    RigEditor editor (*p); editor.setSize (1440, 860); editor.startWith ("Glass Chorus"); nowhere::Desk desk (editor); auto& peer = desk.peer();

    // The sound runs on a thread of its own, at the pace of a device. held: how much of its time the engine is said to need, whatever it computes.
    std::atomic<bool> stop { false }; std::atomic<float> loud { 0.0f }, held { 0.2f }; std::atomic<bool> runs { true };
    std::thread sound ([&]
    {
        AudioBuffer<float> a (2, 256); MidiBuffer m; double t = 0.0, next = Time::getMillisecondCounterHiRes(); const double each = 256000.0 / 48000.0;
        while (! stop)
        {
            const double now = Time::getMillisecondCounterHiRes(); if (now < next) { Thread::sleep (1); continue; } next += each; if (now - next > 100.0) next = now; if (! runs) continue;
            // A string struck twice a second.
            for (int i = 0; i < 256; ++i) { t += 1.0 / 48000.0; const double since = std::fmod (t, 0.5); const float v = loud * (float) (std::exp (-since * 5.0) * std::sin (2.0 * 3.141592653589793 * 196.0 * t)); a.setSample (0, i, v); a.setSample (1, i, v); }
            p->processBlock (a, m); if (const float h = held; h > 0.0f) const_cast<std::atomic<float>&> (p->meters().cpu) = h;       // as if the effects had taken so long
        }
    });

    const auto run = [&] (const char* name)
    {
        const auto pass = [&] (double how, bool count)
        {
            int frames = 0, drawn = 0; double area = 0.0; const double from = Time::getMillisecondCounterHiRes(), work = busy(); double beat = from;
            while (Time::getMillisecondCounterHiRes() - from < how * 1000.0)
            {
                if (detail::dispatchNextMessageOnSystemQueue (true)) continue; const double now = Time::getMillisecondCounterHiRes(); if (now < beat) { Thread::sleep (1); continue; }
                beat = jmax (beat + 1000.0 / 60.0, now - 50.0); ++frames; const int n = peer.beat (now * 0.001); drawn += n > 0; area += n;
            }
            if (! count) return; const double spent = busy() - work, whole = (double) editor.getWidth() * editor.getHeight();
            std::printf ("%-44s  %5.1f of %4.1f frames a second drawn, %6.2f windows a second, %6.1f ms of CPU a second\n", name, drawn / how, frames / how, area / whole / how, spent / how); if (argc > 2) { std::printf ("    asked %d times; load %.2f\n", peer.asked, p->meters().cpu.load()); for (const auto& [r, n] : peer.where) if (n > 9) std::printf ("      %s  %d\n", r.toRawUTF8(), n); } peer.where.clear(); peer.asked = 0; std::fflush (stdout);
        };
        pass (3.0, false); pass (seconds, true);
    };
    std::printf ("%d x %d\n", editor.getWidth(), editor.getHeight());
    run ("at rest, silent"); loud = 0.3f; run ("a string struck twice a second"); editor.showTab (RigEditor::settingsPlace); loud = 0.0f; run ("Settings, silent"); editor.showTab (RigEditor::rigPlace);
    { Selection none; editor.select (none); } run ("nothing chosen, silent"); editor.selectFirst(); loud = 0.3f; held = 0.72f; run ("struck, the audio uses 72 % of its time"); held = 0.92f; run ("struck, the audio uses 92 % of its time"); held = 0.2f; std::this_thread::sleep_for (std::chrono::milliseconds (50));
    // What one part costs, drawn again and again.
    if (argc > 2)
    {
        auto* unit = [&]() -> Component* { std::function<Component* (Component&)> in = [&in] (Component& c) -> Component* { for (auto* x : c.getChildren()) { if (dynamic_cast<device::DeviceView*> (x) != nullptr) return x; if (auto* f = in (*x)) return f; } return nullptr; }; return in (editor); }();
        const auto part = [&] (const char* name, Rectangle<int> r) { const double was = busy(); for (int i = 0; i < 400; ++i) { peer.repaint (r); peer.beat (Time::getMillisecondCounterHiRes() * 0.001); } std::printf ("  %-20s %4d x %4d  %6.3f ms\n", name, r.getWidth(), r.getHeight(), (busy() - was) / 400.0); };
        auto& grid = *[&]() -> GridView* { for (auto* c : editor.getChildren()) if (auto* g = dynamic_cast<GridView*> (c)) return g; return nullptr; }(); const auto tile = editor.getLocalArea (&grid, grid.tileOf (editor.selection.cell).getSmallestIntegerContainer());
        part ("one card", tile); part ("a piece of the way", tile.withSizeKeepingCentre (8, 6).withX (tile.getRight() + 1)); if (unit != nullptr) { const auto u = editor.getLocalArea (unit, unit->getLocalBounds()); part ("the whole device", u); part ("its right half", u.withLeft (u.getCentreX())); part ("its left half", u.withRight (u.getCentreX())); } part ("the window", editor.getLocalBounds());
    }
    peer.minimised = true; run ("minimised, struck"); peer.minimised = false; runs = false; loud = 0.0f; run ("no device runs");
    stop = true; sound.join(); return 0;
}
