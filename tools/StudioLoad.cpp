// What the studio costs, without a device: the time that the audio thread needs, pieces that came too late from the disk,
// and memory with short and with long files. Everything is written into a temporary folder that is removed at the end.
//   StudioLoad run <case> <samples per block> <minutes> [preset]     in real time: none, empty, rec1, play8, play7rec1
//   StudioLoad memory [preset]                                       eight files of 1 and of 30 minutes
#include "../Source/plugin/PluginProcessor.h"
#include "../Source/plugin/SongEdit.h"
#include "../Source/plugin/StarterRigs.h"
#include "../Tests/app/OwnDocuments.h"

#include <cstdio>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <psapi.h>
 #pragma comment (lib, "psapi.lib")
#endif

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
using namespace juce;

namespace
{
constexpr double kRate = 48000.0;
struct Memory { double owned = 0.0, resident = 0.0; };                       // MiB: what the program has asked for, and what of it is in memory
#if JUCE_WINDOWS
Memory memory() { PROCESS_MEMORY_COUNTERS_EX m {}; m.cb = sizeof (m); GetProcessMemoryInfo (GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*) &m, sizeof (m)); return { (double) m.PrivateUsage / 1048576.0, (double) m.WorkingSetSize / 1048576.0 }; }
void hurry() { SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); }      // as the thread of an audio device has it
double busy (bool all) { FILETIME a, b, k, u; if (all) GetProcessTimes (GetCurrentProcess(), &a, &b, &k, &u); else GetThreadTimes (GetCurrentThread(), &a, &b, &k, &u); const auto s = [] (FILETIME f) { return (double) (((uint64) f.dwHighDateTime << 32) | f.dwLowDateTime) * 1.0e-7; }; return s (k) + s (u); }
#else
Memory memory() { return {}; }
double busy (bool) { return 0.0; }
void hurry() {}
#endif
File sound (const File& f, double minutes)
{
    std::unique_ptr<OutputStream> o (f.createOutputStream()); auto w = WavAudioFormat().createWriterFor (o, AudioFormatWriterOptions().withSampleRate (kRate).withNumChannels (2).withBitsPerSample (24)); AudioBuffer<float> b (2, 48000); Random r (1); for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.1f * (float) std::sin (0.03 * i * (c + 1)) + 0.02f * r.nextFloat());
    for (int s = 0; s < (int) (minutes * 60.0); ++s) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); return f;
}
void preset (RigProcessor& p, const String& name) { if (name.isEmpty()) { p.loadStarter (0); return; } for (auto& s : starterRigs (p.registry())) if (String (s.name) == name) { p.edit ([&] (mr::Engine& e) { e.load (std::move (s.rig)); }); return; } std::printf ("no preset of that name\n"); }
std::unique_ptr<RigProcessor> rig (int block, const String& name) { std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter())); p->setPlayConfigDetails (2, 2, kRate, block); p->prepareToPlay (kRate, block); InputChoice in; in.instrument = 0; p->setInputs (in); preset (*p, name); return p; }
}

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IONBF, 0); ScopedJuceInitialiser_GUI gui; const OwnDocuments documents; const auto arg = [&] (int i) { return argc > i ? String::fromUTF8 (argv[i]) : String(); }; String error; const auto home = documents.folder.getChildFile ("Song");
    const auto fill = [&] (Tracks& t, const File& f, int tracks) { const auto to = home.getChildFile ("Audio").getChildFile (f.getFileName()); if (f != to) f.moveFileTo (to); std::unique_ptr<AudioFormatReader> r (WavAudioFormat().createReaderFor (to.createInputStream().release(), true)); const auto n = r->lengthInSamples; r.reset(); t.edit ([&] (song::State& s) { s.files.clear(); for (int i = 0; i < tracks; ++i) { s.files.push_back ({ to.getFileName(), "Long", n, 2 }); song::Clip c; c.file = i; c.length = n; auto& x = s.tracks[(size_t) i]; x.gainDb = -18.0f; x.clips = { c }; } }); };
    if (arg (1) == "memory")
    {
        auto p = rig (128, arg (2)); AudioBuffer<float> b (2, 128); MidiBuffer m; const auto play = [&] (double seconds) { for (int i = 0; i < (int) (seconds * kRate / 128.0); ++i) { b.clear(); if (p->studioIfAny() != nullptr) for (int k = 0; k < 400 && ! p->studio().buffered(); ++k) Thread::sleep (1); p->processBlock (b, m); } }; play (3.0); const auto bare = memory(); std::printf ("rig alone (as in a plug-in): %.1f MiB asked for, %.1f in memory\n", bare.owned, bare.resident);
        auto& t = p->studio(); t.create (home, error); play (1.0); const auto empty = memory(); std::printf ("with an empty song: %+.1f MiB asked for, %+.1f in memory\n", empty.owned - bare.owned, empty.resident - bare.resident);
        for (const double minutes : { 1.0, 30.0 })
        {
            fill (t, sound (documents.folder.getChildFile ("sound " + String (minutes, 0) + ".wav"), minutes), 8); t.seek (0); play (0.1); t.play (true); play (20.0); t.stop(); t.seek ((song::Frame) (kRate * minutes * 40.0)); play (0.1); t.play (true); play (10.0); for (int i = 0; i < 1200 && t.peaks (7, (song::Frame) (kRate * (minutes * 60.0 - 1.0)), (song::Frame) kRate, 1).at (0) <= 0.0f; ++i) Thread::sleep (50);
            const auto now = memory(); std::printf ("eight stereo tracks of %.0f minutes, played and drawn: %+.1f MiB asked for, %+.1f in memory, %d pieces late\n", minutes, now.owned - bare.owned, now.resident - bare.resident, t.missed()); t.stop();
        }
        t.setCountIn (0); t.edit ([] (song::State& s) { s.tracks[7].clips.clear(); }); t.seek (0); play (0.1); t.record (7, Tracks::From::rig, 0, error); play (20.0); const auto now = memory(); std::printf ("seven of 30 minutes and one being recorded: %+.1f MiB asked for, %+.1f in memory\n", now.owned - bare.owned, now.resident - bare.resident); t.stop(); return 0;
    }
    const auto what = arg (2); const int block = jmax (16, arg (3).getIntValue()); const double minutes = jmax (0.05, arg (4).getDoubleValue()); auto p = rig (block, arg (5)); if (what != "none") { auto& t = p->studio(); t.create (home, error); t.setCountIn (0); if (const int n = what == "play8" ? 8 : what == "play7rec1" ? 7 : 0; n > 0) fill (t, sound (documents.folder.getChildFile ("sound.wav"), minutes + 0.2), n); }
    AudioBuffer<float> b (2, block); MidiBuffer m; Random dice (3); int64 done = 0; for (int i = 0; i < 400; ++i) { b.clear(); p->processBlock (b, m); } if (what != "none") { auto& t = p->studio(); for (int i = 0; i < 2000 && ! t.buffered(); ++i) Thread::sleep (1); if (what == "rec1" || what == "play7rec1") { if (! t.record (7, Tracks::From::rig, 0, error)) std::printf ("%s\n", error.toRawUTF8()); } else t.play (true); }
    hurry(); const auto t0 = Time::getMillisecondCounterHiRes(); const double cpu0 = busy (false), all0 = busy (true); double inside = 0.0, worst = 0.0; int over = 0; int64 count = 0; const double each = 1000.0 * block / kRate; auto ticked = t0;
    while ((double) done < minutes * 60.0 * kRate)
    {
        const double now = Time::getMillisecondCounterHiRes() - t0; if ((double) done / kRate * 1000.0 > now) { if (Time::getMillisecondCounterHiRes() - ticked > 100.0 && what != "none") { ticked = Time::getMillisecondCounterHiRes(); p->studio().tick(); } Thread::sleep (1); continue; }
        for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) b.setSample (c, i, 0.1f * (dice.nextFloat() - 0.5f)); const auto a = Time::getMillisecondCounterHiRes(); p->processBlock (b, m); const double ms = Time::getMillisecondCounterHiRes() - a; inside += ms; worst = jmax (worst, ms); over += ms > each; ++count; done += block;
    }
    const double real = minutes * 60.0, thread = busy (false) - cpu0, all = busy (true) - all0; std::printf ("%-10s %4d samples %5.1f min  %-24s audio thread %5.2f %% of real time (its own clock %5.2f %%), all threads %5.2f %%, longest block %.2f of %.2f ms, %d of %lld over, pieces late %d", what.toRawUTF8(), block, minutes, arg (5).isEmpty() ? "empty rig" : arg (5).toRawUTF8(), inside / (real * 10.0), 100.0 * thread / real, 100.0 * all / real, worst, each, over, (long long) count, what == "none" ? 0 : p->studio().missed());
    if (what == "rec1" || what == "play7rec1") { auto& t = p->studio(); const bool ok = t.stop(); const auto& c = t.state().tracks[7].clips; std::printf (", take %s, %lld of %lld samples", ok ? "whole" : "NOT WHOLE", c.empty() ? 0ll : (long long) c[0].length, (long long) done); } std::printf ("\n"); return 0;
}
