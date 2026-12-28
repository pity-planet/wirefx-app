#pragma once
// What the studio opens in place of its tracks: a look at everything before it is written into one file, and the sound of
// the instrument that a track has to itself. And the work that takes a while, beside the window.
#include "../PluginEditor.h"

class Job : private juce::Thread, private juce::AsyncUpdater
{
public:
    using Go = std::function<bool (float part)>;                              // false: it was stopped, give up
    // work runs on a thread of its own and says true, or what was wrong. done comes on the message thread and may delete this.
    Job (const juce::String& what, std::function<bool (const Go&, juce::String& error)> work, std::function<void (bool ok, const juce::String& error)> done) : Thread ("Studio"), text (what), work_ (std::move (work)), done_ (std::move (done)) { startThread(); }
    ~Job() override { stopThread (-1); cancelPendingUpdate(); }
    const juce::String text; std::atomic<float> part { -1.0f };               // below 0: nobody can say how far it is
private:
    void run() override { ok_ = work_ ([this] (float p) { part.store (p); return ! threadShouldExit(); }, error_); if (! threadShouldExit()) triggerAsyncUpdate(); }
    void handleAsyncUpdate() override { stopThread (-1); const auto d = std::move (done_); const bool ok = ok_; const auto e = error_; d (ok, e); }
    std::function<bool (const Go&, juce::String&)> work_; std::function<void (bool, const juce::String&)> done_; juce::String error_; bool ok_ = false;
};

// What its keys and menus do, for whoever has no mouse: the tests.
class TracksBoard;
struct StudioPanel : Panel
{
    virtual TracksBoard& board() = 0; virtual juce::Component* sheet() const = 0; virtual bool busy() const = 0; virtual void take() = 0; virtual void toggle() = 0; virtual void openExport() = 0;
    virtual void addDrums (int bars) = 0; virtual void addLoop (int track) = 0; virtual void freeze (int track) = 0; virtual void putRigOn (int track) = 0; virtual void reconnect (int file, const juce::File& with) = 0; virtual void close() = 0;
};
struct ExportSheet : juce::Component { virtual bool ready() const = 0; virtual std::optional<float> peak() const = 0; virtual void choose (unsigned tracks) = 0; virtual void fit (bool) = 0; virtual void write (const juce::File&) = 0; virtual juce::String said() const = 0; };

std::unique_ptr<juce::Component> makeExportPage (RigEditor&, std::function<void()> close);
std::unique_ptr<juce::Component> makeInstrumentPage (RigEditor&, int track, std::function<void()> close, std::function<void()> changed);
