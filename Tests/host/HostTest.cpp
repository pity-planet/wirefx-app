// Loads the built VST3 the way a DAW does: scan, create, play, save, restore, open the editor.
#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>

using namespace juce;

static int failed = 0, total = 0;
static void check (const String& name, bool ok, const String& detail = {})
{
    ++total; failed += ok ? 0 : 1;
    std::cout << (ok ? "ok    " : "FAIL  ") << name << (detail.isEmpty() ? "" : "   " + detail) << std::endl;
}

struct Played { float peak = 0; bool finite = true; double load = 0; };
static Played play (AudioPluginInstance& p, double fs, int block, double seconds, double hz, bool stereo)
{
    AudioBuffer<float> b (jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
    MidiBuffer midi; Played r; int64 n = 0; const auto t0 = Time::getMillisecondCounterHiRes();
    for (int k = 0; k < (int) (seconds * fs / block); ++k)
    {
        for (int i = 0; i < block; ++i, ++n) for (int c = 0; c < b.getNumChannels(); ++c) b.setSample (c, i, 0.2f * (float) std::sin (MathConstants<double>::twoPi * (stereo && c == 1 ? hz * 1.5 : hz) * (double) n / fs));
        if (k % 50 == 7) midi.addEvent (MidiMessage::controllerEvent (1, 20, k % 128), 0);
        p.processBlock (b, midi); midi.clear();
        for (int c = 0; c < p.getTotalNumOutputChannels(); ++c) for (int i = 0; i < block; ++i) { const float v = b.getSample (c, i); r.finite = r.finite && std::isfinite (v); if (n > fs / 2) r.peak = jmax (r.peak, std::abs (v)); }
    }
    r.load = (Time::getMillisecondCounterHiRes() - t0) / 1000.0 / seconds;
    return r;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    if (argc < 2) return 2;
    VST3PluginFormat format; OwnedArray<PluginDescription> found;
    format.findAllTypesForFile (found, String::fromUTF8 (argv[1]));
    check ("scan finds one plug-in", found.size() == 1, found.isEmpty() ? "" : found[0]->name + ", " + found[0]->category);
    if (found.isEmpty()) return 1;

    String error;
    auto p = format.createInstanceFromDescription (*found[0], 48000.0, 512, error);
    check ("create", p != nullptr, error);
    if (p == nullptr) return 1;
    p->enableAllBuses();
    std::cout << "      " << p->getTotalNumInputChannels() << " in, " << p->getTotalNumOutputChannels() << " out, " << p->getParameters().size() << " parameters" << std::endl;

    for (double fs : { 44100.0, 48000.0, 96000.0 }) for (int block : { 32, 480, 2048 })
    {
        p->setRateAndBufferSizeDetails (fs, block); p->prepareToPlay (fs, block);
        const auto r = play (*p, fs, block, 1.5, 220.0, true);
        check ("plays at " + String (fs) + " Hz, blocks of " + String (block), r.finite && r.peak > 0.01f && r.peak <= 1.01f, "peak " + String (r.peak, 3) + ", load " + String (100 * r.load, 1) + " %");
        MessageManager::getInstance()->runDispatchLoopUntil (60);
        p->releaseResources();
    }

    MemoryBlock saved; p->getStateInformation (saved);
    check ("state is not empty", saved.getSize() > 200, String (saved.getSize()) + " bytes");
    auto q = format.createInstanceFromDescription (*found[0], 48000.0, 512, error);
    check ("second instance beside the first", q != nullptr, error);
    if (q != nullptr)
    {
        q->setStateInformation (saved.getData(), (int) saved.getSize());
        MemoryBlock again; q->getStateInformation (again);
        check ("state survives saving and loading", again == saved, String (again.getSize()) + " bytes");
        const char junk[] = "not a state at all";
        q->setStateInformation (junk, sizeof (junk)); q->getStateInformation (again);
        check ("a damaged state is ignored", again == saved);
    }

    bool opened = true;
    for (int i = 0; i < 10; ++i)
    {
        std::unique_ptr<AudioProcessorEditor> e (p->createEditorIfNeeded());
        opened = opened && e != nullptr && e->getWidth() > 600;
        if (e != nullptr && argc > 2) { e->addToDesktop (0); e->setVisible (true); }      // HostTest <plug-in> window: seen as well
        MessageManager::getInstance()->runDispatchLoopUntil (120);
    }
    check ("editor opens and closes ten times", opened);

    p->prepareToPlay (48000.0, 256);
    std::atomic<bool> stop { false }; std::atomic<bool> fine { true };
    std::thread audio ([&] { while (! stop) { const auto r = play (*p, 48000.0, 256, 0.25, 110.0, false); if (! r.finite) fine = false; } });
    for (int i = 0; i < 25; ++i) { p->setStateInformation (saved.getData(), (int) saved.getSize()); MessageManager::getInstance()->runDispatchLoopUntil (40); }
    stop = true; audio.join();
    check ("loading a project while sound is running", fine);
    q.reset(); p.reset();
    std::cout << "\n" << total << " checks, " << failed << " failed" << std::endl;
    return failed ? 1 : 0;
}
