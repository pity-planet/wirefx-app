// The desktop app around the plug-in: a window with the system's own title bar,
// and the audio device. Settings and the input switch are part of the interface.
#include "PluginEditor.h"

#if JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#if JUCE_WINDOWS
 #define NOMINMAX
 #include <windows.h>
#endif

namespace
{
class RigWindow : public juce::DocumentWindow
{
public:
    explicit RigWindow (juce::AudioProcessor& p)
        : DocumentWindow (juce::String (brand::name) + " " + juce::String (brand::version).fromLastOccurrenceOf (" ", false, false), theme::ground, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setResizable (true, false);
        setContentOwned (p.createEditorIfNeeded(), true);
        const auto frame = getContentComponentBorder();
        setResizeLimits (1040 + frame.getLeftAndRight(), 660 + frame.getTopAndBottom(), 4000, 3000);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
       #if JUCE_WINDOWS
        // Title bar and taskbar each get the drawing that was made for their size.
        if (auto* peer = getPeer()) for (const bool big : { false, true })
        {
            const auto window = (HWND) peer->getNativeHandle(); const auto dpi = GetDpiForWindow (window); const int size = GetSystemMetricsForDpi (big ? SM_CXICON : SM_CXSMICON, dpi);
            if (const auto icon = LoadImageW (GetModuleHandleW (nullptr), L"APPICON", IMAGE_ICON, size, size, LR_SHARED)) SendMessageW (window, WM_SETICON, big ? ICON_BIG : ICON_SMALL, (LPARAM) icon);
        }
       #endif
    }
    ~RigWindow() override { clearContentComponent(); } // the editor goes before its processor
    void closeButtonPressed() override { juce::JUCEApplicationBase::quit(); }
   #if JUCE_MAC
    // Here the window comes to the front without anything in it that has the keys: until the first press of the mouse no short cut would arrive.
    void activeWindowStatusChanged() override
    {
        DocumentWindow::activeWindowStatusChanged();
        if (isActiveWindow()) juce::MessageManager::callAsync ([safe = SafePointer<RigWindow> (this)] { if (safe != nullptr && safe->isActiveWindow()) if (auto* now = getCurrentlyFocusedComponent(); now == nullptr || now == safe.getComponent()) if (auto* c = safe->getContentComponent()) c->grabKeyboardFocus(); });
    }
   #endif
};

// Every audio interface has a level of its own, and so has every guitar and bass. The gain that was set for one comes
// back when it is plugged in again; one that is new begins with the gain in use.
class InputMemory : private juce::Timer
{
public:
    InputMemory (juce::AudioDeviceManager& d, RigProcessor& r, juce::PropertiesFile& f) : devices_ (d), rig_ (r), file_ (f)
    {
        gains_ = juce::JSON::parse (file_.getValue ("inputGains")); if (! gains_.isObject()) gains_ = new juce::DynamicObject(); startTimer (500);
    }
    static juce::String keyOf (const juce::String& device, mr::SourceKind kind) { return device + (kind == mr::SourceKind::bass ? "|bass" : kind == mr::SourceKind::line ? "|line" : "|guitar"); }

private:
    void timerCallback() override
    {
        if (auto* d = devices_.getCurrentAudioDevice(); d == nullptr || ! d->isPlaying()) return;
        const auto name = devices_.getAudioDeviceSetup().inputDeviceName; if (name.isEmpty()) return;
        auto c = rig_.inputs(); const auto key = keyOf (name, c.kind); const juce::Identifier id (key.isEmpty() ? "none" : key);
        if (key != key_)
        {
            key_ = key; const auto kept = gains_[id];
            if (const auto* a = kept.getArray(); a != nullptr && a->size() == 2) { c.instrumentDb = juce::jlimit (-24.0f, 24.0f, (float) (*a)[0]); c.micDb = juce::jlimit (-24.0f, 24.0f, (float) (*a)[1]); rig_.setInputs (c); }
            else keep (id, c);
        }
        else if (c.instrumentDb != instrument_ || c.micDb != mic_) keep (id, c);
        instrument_ = c.instrumentDb; mic_ = c.micDb;
    }
    void keep (const juce::Identifier& id, const InputChoice& c)
    {
        gains_.getDynamicObject()->setProperty (id, juce::Array<juce::var> { (double) c.instrumentDb, (double) c.micDb }); file_.setValue ("inputGains", juce::JSON::toString (gains_, true));
    }

    juce::AudioDeviceManager& devices_; RigProcessor& rig_; juce::PropertiesFile& file_; juce::var gains_; juce::String key_; float instrument_ = 0.0f, mic_ = 0.0f;
};

// The rig, the drums and the settings are written every five seconds when something has changed, so that hours of building do not hang on a clean end.
// It also knows whether the last run came to one: a mark is set at the start and taken away at the end.
class Keeper : private juce::Timer
{
public:
    explicit Keeper (juce::PropertiesFile& f) : file_ (f)
    {
        // Only the first copy that runs judges; a second window beside it would take the mark of the first for a crash.
        alone_ = lock_.enter (0); if (! alone_) return; if (file_.getBoolValue ("running")) ends_ = file_.getIntValue ("badEnds") + 1; file_.setValue ("badEnds", ends_); file_.setValue ("running", true);
        // Twice in a row: the rig itself may be what ends it. It is put aside, not thrown away.
        if (ends_ >= 2) { file_.setValue ("rigBefore", file_.getValue ("filterState")); file_.removeValue ("filterState"); } file_.saveIfNeeded();
    }
    int ends() const noexcept { return ends_; }
    void start (RigProcessor& r) { rig_ = &r; seen_ = revision(); r.getStateInformation (last_); startTimer (5000); }
    void bringBack() { juce::MemoryBlock b; if (rig_ != nullptr && b.fromBase64Encoding (file_.getValue ("rigBefore"))) rig_->setStateInformation (b.getData(), (int) b.getSize()); }
    void end() { stopTimer(); if (alone_) { file_.setValue ("running", false); file_.setValue ("badEnds", 0); } }

private:
    uint64_t revision() const { return rig_->edit ([] (mr::Engine& e) { return e.revision(); }); }
    void timerCallback() override
    {
        if (rig_ == nullptr || juce::ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) return; const auto now = revision(); const bool look = ++turn_ % 12 == 0;      // once a minute also what has no revision, such as a pattern of the drums
        if (now == seen_ && ! look) return; seen_ = now; juce::MemoryBlock b; rig_->getStateInformation (b); if (b == last_) return; last_ = b; if (standaloneApp().save) standaloneApp().save();
    }
    juce::PropertiesFile& file_; juce::InterProcessLock lock_ { "wirefx running" }; bool alone_ = false; int ends_ = 0, turn_ = 0; RigProcessor* rig_ = nullptr; uint64_t seen_ = 0; juce::MemoryBlock last_;
};

class RigApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return brand::name; }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override          { return true; }

    void initialise (const juce::String&) override
    {
        juce::PropertiesFile::Options o;
        o.applicationName = brand::before;
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        const auto old = o.getDefaultFile(); o.applicationName = brand::file; brand::carriedOver (o.getDefaultFile(), old);
        settings_.setStorageParameters (o); keeper_ = std::make_unique<Keeper> (*settings_.getUserSettings());

        // The holder opens the device, restores the last rig and keeps the input
        // muted until the player switches it on, so that nothing howls at start.
        holder_ = std::make_unique<juce::StandalonePluginHolder> (settings_.getUserSettings(), false);
        auto& app = standaloneApp();
        app.audioSettings = [this] { holder_->showAudioSettingsDialog(); };
        app.inputMuted    = [this] { return (bool) holder_->getMuteInputValue().getValue(); };
        app.muteInput     = [this] (bool mute) { holder_->getMuteInputValue().setValue (mute); };
        app.deviceName    = [this]() -> juce::String
        {
            auto* d = holder_->deviceManager.getCurrentAudioDevice();
            if (d == nullptr) return theme::ko ("No audio device");
            return d->getName() + "   " + juce::String (juce::roundToInt (d->getCurrentSampleRate())) + " Hz, " + juce::String (d->getCurrentBufferSizeSamples()) + theme::ko (" samples, round trip ")
                 + juce::String (1000.0 * (d->getInputLatencyInSamples() + d->getOutputLatencyInSamples() + d->getCurrentBufferSizeSamples()) / juce::jmax (1.0, d->getCurrentSampleRate()), 1) + " ms";
        };
        app.devices = &holder_->deviceManager;
        app.save = [this] { holder_->saveAudioDeviceState(); holder_->savePluginState(); settings_.saveIfNeeded(); };   // together: a crash must not leave the device without its channels
        app.firstRun = [this] { return ! settings_.getUserSettings()->getBoolValue ("welcomed"); };
        app.welcomed = [this] { settings_.getUserSettings()->setValue ("welcomed", true); settings_.saveIfNeeded(); };
        app.firstTime = [this] (const juce::String& what) { auto& f = *settings_.getUserSettings(); auto told = juce::StringArray::fromLines (f.getValue ("levelTold")); if (told.contains (what)) return false; told.add (what); told.removeEmptyStrings(); f.setValue ("levelTold", told.joinIntoString ("\n")); return true; };
        app.brokeOff = keeper_->ends(); app.bringBack = [this] { keeper_->bringBack(); };
        if (auto* rig = dynamic_cast<RigProcessor*> (holder_->processor.get())) { memory_ = std::make_unique<InputMemory> (holder_->deviceManager, *rig, *settings_.getUserSettings()); keeper_->start (*rig); }
        window_ = std::make_unique<RigWindow> (*holder_->processor);
    }

    void shutdown() override
    {
        if (holder_ != nullptr) holder_->savePluginState();
        if (keeper_ != nullptr) keeper_->end(); window_.reset(); memory_.reset();
        standaloneApp() = {};
        holder_.reset(); keeper_.reset();
        settings_.saveIfNeeded();
    }

    void systemRequestedQuit() override { quit(); }

private:
    juce::ApplicationProperties settings_;
    std::unique_ptr<juce::StandalonePluginHolder> holder_;
    std::unique_ptr<InputMemory> memory_; std::unique_ptr<Keeper> keeper_;
    std::unique_ptr<RigWindow> window_;
};
} // namespace

juce::JUCEApplicationBase* juce_CreateApplication();
juce::JUCEApplicationBase* juce_CreateApplication() { return new RigApp(); }
#endif
