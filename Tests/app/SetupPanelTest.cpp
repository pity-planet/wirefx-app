// Operates the Settings page with a hand that is not there, on audio devices that are not
// there: separate inputs and outputs like Windows Audio, one device for both like ASIO,
// devices that refuse, that know a single sample rate, that are pulled out while they play.
// What is chosen is compared with the device manager, with the processor and with the sound
// that arrives. Saves pictures when a folder is given:  SetupPanelTest [folder]
// No window, no real device. Delivers its own messages, which JUCE offers on Windows and Linux.
#define SAYS_WHERE_IT_FELL
#include "OwnDocuments.h"
#include "../../Source/plugin/PluginEditor.h"
#include "../../Source/plugin/StarterRigs.h"
#include <cstdio>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }

// The page once more, for the functions behind its menus: a menu would open on the screen.
#define makeSetupPanel makeSetupPanelInsideTest
#include "../../Source/plugin/panels/SetupPanel.cpp"
#undef makeSetupPanel

namespace test
{
int total = 0, failed = 0;
void check (const String& name, bool ok, const String& detail = {})
{
    ++total; failed += ! ok;
    std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", name.toRawUTF8(), detail.isEmpty() || ok ? "" : "\n        ", ok ? "" : detail.toRawUTF8()); std::fflush (stdout);
}
String utf8 (const char* s) { return String::fromUTF8 (s); }

// Delivers what is waiting: a chosen menu item and the manager's reports arrive as messages.
// Something may take its time on the way, so it is the quiet afterwards that counts.
void settle()
{
    struct Seen : Timer { int calls = 0; void timerCallback() override { ++calls; } } clock; clock.startTimer (5);
    while (clock.calls < 3) if (! detail::dispatchNextMessageOnSystemQueue (true)) Thread::sleep (1);
}

// ---- hardware ------------------------------------------------------------------------
struct Unit
{
    String name; int ins = 0, outs = 0;
    Array<double> rates { 44100.0, 48000.0, 96000.0 }; Array<int> sizes { 64, 128, 256, 512 };
    int preferred = 256; bool here = true, refuses = false, panel = false; double refusesRate = 0.0; String why;
    int opened = 0, panels = 0, nextPreferred = 0; std::function<void()> meanwhile;     // what happens while the driver's own window is open
};
using Units = std::vector<std::shared_ptr<Unit>>;

double pitch (int input) { return 210.0 + 170.0 * input; }     // every input of the hardware carries its own tone

struct Device : AudioIODevice
{
    static inline std::vector<Device*> alive; static inline int diedInside = 0; bool inside = false;
    std::shared_ptr<Unit> in, out; bool open_ = false; AudioIODeviceCallback* callback = nullptr;
    BigInteger activeIn, activeOut; double fs = 0.0; int block = 0; String last; int64 clock = 0;
    std::vector<std::vector<float>> heard;                     // per output of the hardware
    static inline int cable = -1;                              // the only input with something in it; -1: all of them

    Device (const String& n, const String& type, std::shared_ptr<Unit> i, std::shared_ptr<Unit> o) : AudioIODevice (n, type), in (std::move (i)), out (std::move (o)) { alive.push_back (this); }
    ~Device() override { diedInside += inside; close(); alive.erase (std::find (alive.begin(), alive.end(), this)); }

    static StringArray list (int n) { StringArray s; for (int i = 0; i < n; ++i) s.add ("Channel " + String (i + 1)); return s; }
    int numIns() const  { return in != nullptr ? in->ins : 0; }
    int numOuts() const { return out != nullptr ? out->outs : 0; }
    StringArray getInputChannelNames() override  { return list (numIns()); }
    StringArray getOutputChannelNames() override { return list (numOuts()); }
    Array<double> getAvailableSampleRates() override { if (in == nullptr || out == nullptr) return in != nullptr ? in->rates : out->rates; Array<double> r; for (const double x : in->rates) if (out->rates.contains (x)) r.add (x); return r; }
    Array<int> getAvailableBufferSizes() override    { return in != nullptr ? in->sizes : out->sizes; }
    int getDefaultBufferSize() override              { return in != nullptr ? in->preferred : out->preferred; }

    String open (const BigInteger& i, const BigInteger& o, double rate, int size) override
    {
        close(); last = {};
        if (getAvailableSampleRates().isEmpty()) return last = "The input and output devices don't share a common sample rate!";
        if (in != nullptr && in->refuses)  return last = in->why.isNotEmpty() ? in->why : String ("Couldn't open the input device!");
        if (out != nullptr && out->refuses) return last = out->why.isNotEmpty() ? out->why : String ("Couldn't open the output device!");
        if (in != nullptr && in->refusesRate == rate) return last = "Couldn't open the input device!";
        const auto keep = [] (BigInteger b, int n) { b.setRange (n, jmax (0, b.getHighestBit() + 1 - n), false); return b; };   // as WASAPI and ASIO do
        activeIn = keep (i, numIns()); activeOut = keep (o, numOuts()); fs = rate; block = size; open_ = true; heard.assign ((size_t) numOuts(), {});
        if (in != nullptr) ++in->opened; if (out != nullptr && out != in) ++out->opened;
        return {};
    }
    void close() override { stop(); open_ = false; }
    bool isOpen() override { return open_; }
    void start (AudioIODeviceCallback* c) override { if (open_ && c != nullptr) { c->audioDeviceAboutToStart (this); callback = c; } }
    void stop() override { if (auto* c = std::exchange (callback, nullptr)) c->audioDeviceStopped(); }
    bool isPlaying() override { return open_ && callback != nullptr; }
    String getLastError() override { return last; }
    int getCurrentBufferSizeSamples() override { return block; }
    double getCurrentSampleRate() override { return fs; }
    int getCurrentBitDepth() override { return 24; }
    BigInteger getActiveInputChannels() const override { return activeIn; }
    BigInteger getActiveOutputChannels() const override { return activeOut; }
    int getInputLatencyInSamples() override { return 96; }
    int getOutputLatencyInSamples() override { return 96; }
    bool hasControlPanel() const override { return in != nullptr && in->panel; }
    bool showControlPanel() override { const auto u = in; ++u->panels; inside = true; if (u->meanwhile) u->meanwhile(); if (std::find (alive.begin(), alive.end(), this) == alive.end()) return false; inside = false; if (in->nextPreferred > 0) in->preferred = in->nextPreferred; return true; }

    void play (double seconds, float level = 0.2f)
    {
        if (! isPlaying()) return;
        AudioBuffer<float> i (jmax (1, activeIn.countNumberOfSetBits()), block), o (jmax (1, activeOut.countNumberOfSetBits()), block);
        for (int n = roundToInt (seconds * fs / block); --n >= 0; clock += block)
        {
            o.clear(); int k = 0;
            for (int c = 0; c < numIns(); ++c) if (activeIn[c]) { for (int s = 0; s < block; ++s) i.setSample (k, s, (cable < 0 || cable == c ? level : 0.0f) * (float) std::sin (MathConstants<double>::twoPi * pitch (c) * (double) (clock + s) / fs)); ++k; }
            callback->audioDeviceIOCallbackWithContext (i.getArrayOfReadPointers(), k, o.getArrayOfWritePointers(), activeOut.countNumberOfSetBits(), block, {});
            k = 0; for (int c = 0; c < numOuts(); ++c) if (activeOut[c]) { const auto* d = o.getReadPointer (k++); heard[(size_t) c].insert (heard[(size_t) c].end(), d, d + block); }
        }
    }
};

struct Type : AudioIODeviceType
{
    Units units; bool separate; StringArray inNames, outNames; bool defaultsTo = true;
    Type (const String& name, bool s, Units u) : AudioIODeviceType (name), units (std::move (u)), separate (s) { scanForDevices(); }
    void scanForDevices() override { inNames.clear(); outNames.clear(); for (const auto& u : units) if (u->here) { if (u->ins > 0 || ! separate) inNames.add (u->name); if (u->outs > 0 || ! separate) outNames.add (u->name); } }
    StringArray getDeviceNames (bool input) const override { return input ? inNames : outNames; }
    int getDefaultDeviceIndex (bool) const override { return 0; }
    int getIndexOfDevice (AudioIODevice* d, bool input) const override { return d == nullptr ? -1 : (input ? inNames : outNames).indexOf (d->getName()); }
    bool hasSeparateInputsAndOutputs() const override { return separate; }
    AudioIODevice* createDevice (const String& o, const String& i) override
    {
        const auto find = [this] (const String& n, bool input) { for (const auto& u : units) if (u->here && n.isNotEmpty() && u->name == n && (! separate || (input ? u->ins : u->outs) > 0)) return u; return std::shared_ptr<Unit>(); };
        auto a = find (i, true), b = find (o, false); if (a == nullptr && b == nullptr) return nullptr;
        return new Device (o.isNotEmpty() ? o : i, getTypeName(), a, b);
    }
    void changed() { scanForDevices(); callDeviceChangeListeners(); }
};

// Everything this computer has. Survives a restart of the app.
struct World
{
    std::shared_ptr<Unit> laptopIn, laptopOut, linkIn, linkOut, monitor, koreanIn, koreanOut, busyIn, rackIn, rackOut, singleIn, monoOut, longIn, linkAsio, rackAsio, deadAsio, smallAsio;
    Units windows, asio; std::vector<Type*> types;
    World()
    {
        const auto add = [] (Units& to, const String& name, int ins, int outs) { auto u = std::make_shared<Unit>(); u->name = name; u->ins = ins; u->outs = outs; to.push_back (u); return u; };
        laptopIn = add (windows, "Microphone Array (Laptop Audio)", 2, 0); laptopIn->rates = { 48000.0 }; laptopOut = add (windows, "Speakers (Laptop Audio)", 0, 2); laptopOut->rates = { 44100.0, 48000.0 };
        linkIn = add (windows, "Line (Tonelink One)", 1, 0); linkOut = add (windows, "Speakers (Tonelink One)", 0, 2);
        monitor = add (windows, "MONITOR 27 (HDMI Graphics Audio)", 0, 2); monitor->rates = { 44100.0, 48000.0 };
        koreanIn = add (windows, utf8 ("마이크(한빛 오디오)"), 2, 0); koreanOut = add (windows, utf8 ("스피커(한빛 오디오)"), 0, 2);
        busyIn = add (windows, "Microphone (Busy Box)", 2, 0); busyIn->refuses = true;
        rackIn = add (windows, "Inputs (Rack 18)", 18, 0); rackOut = add (windows, "Outputs (Rack 18)", 0, 8);
        singleIn = add (windows, "Studio Input (One Rate)", 2, 0); singleIn->rates = { 96000.0 };
        monoOut = add (windows, "Radio (One Speaker)", 0, 1);
        longIn = add (windows, "Microphone Array (2- Smart Sound Technology for Digital Microphones with a Very Long Name)", 2, 0); longIn->refuses = true;
        deadAsio = add (asio, "Absent ASIO", 2, 2); deadAsio->refuses = true; deadAsio->why = "No Driver";
        linkAsio = add (asio, "Tonelink USB ASIO", 1, 2); linkAsio->panel = true; linkAsio->preferred = 128;
        rackAsio = add (asio, "Rack 18 ASIO", 18, 20); smallAsio = add (asio, "Small ASIO", 2, 2);
    }
    void unplug (std::initializer_list<std::shared_ptr<Unit>> gone) { set (gone, false); }
    void plug (std::initializer_list<std::shared_ptr<Unit>> back) { set (back, true); }
    void set (std::initializer_list<std::shared_ptr<Unit>> which, bool here)
    {
        for (const auto& u : which) { u->here = here; if (! here) for (auto* d : Device::alive) if (d->in == u || d->out == u) d->close(); }
        for (auto* t : types) t->changed();
        settle();
    }
};

// ---- the app around the page, as in StandaloneApp.cpp and JUCE's holder ------------------
// Its save() keeps what the one in StandaloneApp.cpp keeps, no more: the line is looked up there.
// JUCE writes which input is the guitar only with savePluginState().
String appSave()
{
    static const auto line = File (__FILE__).getParentDirectory().getParentDirectory().getParentDirectory().getChildFile ("Source/plugin/StandaloneApp.cpp").loadFileAsString().fromFirstOccurrenceOf ("app.save", false, false).upToFirstOccurrenceOf ("};", false, false);
    return line;
}
struct App : AudioIODeviceCallback
{
    World& world; PropertySet& settings; std::unique_ptr<RigProcessor> rig; AudioDeviceManager devices; AudioProcessorPlayer player;
    std::unique_ptr<RigEditor> editor; std::unique_ptr<Panel> page; int saves = 0, slow = 0; std::atomic<bool> muted { false }; AudioBuffer<float> empty { 2, 4096 };

    App (World& w, PropertySet& s) : world (w), settings (s), rig (dynamic_cast<RigProcessor*> (createPluginFilter()))
    {
        rig->setInputs ({});                                    // what the desktop app starts with
        Type* t[] { new Type ("Windows Audio", true, w.windows), new Type ("ASIO", false, w.asio), new Type ("DirectSound", true, {}) };
        w.types.assign (std::begin (t), std::end (t)); for (auto* x : t) devices.addAudioDeviceType (std::unique_ptr<AudioIODeviceType> (x));   // the real ones are only looked for when there are none
        devices.addAudioCallback (this); empty.clear();
        const auto xml = settings.getXmlValue ("audioSetup"); muted = settings.getBoolValue ("shouldMuteInput", false);
        devices.initialise (2, 2, xml.get(), true);
        if (MemoryBlock d; d.fromBase64Encoding (settings.getValue ("filterState")) && d.getSize() > 0) rig->setStateInformation (d.getData(), (int) d.getSize());
        player.setProcessor (rig.get());
        editor = std::make_unique<RigEditor> (*rig);            // its own settings page sees no devices; ours does
        auto& app = standaloneApp(); app.devices = &devices; app.save = [this] { ++saves; if (appSave().contains ("saveAudioDeviceState")) saveDevices(); if (appSave().contains ("savePluginState")) saveRig(); };
        app.inputMuted = [this] { return muted.load(); }; app.muteInput = [this] (bool m) { muted = m; };
        page = ::makeSetupPanel (*editor); page->setSize (1368, 744); page->setVisible (true); page->sync(); settle();
    }
    ~App() override
    {
        saveRig(); page = nullptr; editor = nullptr; standaloneApp() = {}; player.setProcessor (nullptr); saveDevices(); devices.removeAudioCallback (this); world.types.clear();
    }
    void saveRig() { MemoryBlock d; rig->getStateInformation (d); settings.setValue ("filterState", d.toBase64Encoding()); }
    void saveDevices() { const auto xml = devices.createStateXml(); settings.setValue ("audioSetup", xml.get()); settings.setValue ("shouldMuteInput", muted.load()); }

    void audioDeviceIOCallbackWithContext (const float* const* i, int ni, float* const* o, int no, int n, const AudioIODeviceCallbackContext& c) override { if (slow > 0) Thread::sleep (slow); player.audioDeviceIOCallbackWithContext (muted ? empty.getArrayOfReadPointers() : i, ni, o, no, n, c); }
    void audioDeviceAboutToStart (AudioIODevice* d) override { player.audioDeviceAboutToStart (d); }
    void audioDeviceStopped() override { player.audioDeviceStopped(); }

    // --- the hand -------------------------------------------------------------
    template <typename T> std::vector<T*> all() const { std::vector<T*> r; for (auto* c : page->getChildren()) if (auto* t = dynamic_cast<T*> (c)) r.push_back (t); return r; }
    enum Box { driver, input, output, rate, buffer, instrument, kind, mic, channels };
    enum Knob { instGain, micGain, level, tuner };
    ComboBox& box (Box b) const { return *all<ComboBox>()[(size_t) b]; }
    Slider& knob (Knob k) const { return *all<Slider>()[(size_t) k]; }
    Button& button (const String& text) const { for (auto* b : all<Button>()) if (b->getButtonText().startsWith (text)) return *b; std::printf ("no button %s\n", text.toRawUTF8()); std::exit (2); }
    String says() const { for (auto* l : all<Label>()) return l->getText(); return {}; }

    static MouseEvent event (Component& c, Point<float> p, Point<float> down, int clicks = 1, bool moved = false) { return { Desktop::getInstance().getMainMouseSource(), p, ModifierKeys (ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, Time::getCurrentTime(), down, Time::getCurrentTime(), clicks, moved }; }
    bool reachable (Component& c) const { auto* hit = page->getComponentAt (c.getBounds().getCentre()); return c.isVisible() && hit != nullptr && (hit == &c || c.isParentOf (hit)); }
    static void press (Component& c) { const auto at = c.getLocalBounds().toFloat().getCentre(); c.mouseDown (event (c, at, at)); c.mouseUp (event (c, at, at)); settle(); }
    void click (const String& text) { auto& b = button (text); if (reachable (b) && b.isEnabled()) press (b); }
    // A menu ends with the number of the item that was clicked, and that is what the box is given.
    bool pick (Box b, const String& text) { if (! choose (b, text)) return false; for (int i = 0; i < 400 && ! box (driver).isEnabled(); ++i) settle(); return true; }     // two drivers change over in a second and a half
    bool choose (Box b, const String& text)
    {
        auto& c = box (b); if (! reachable (c) || ! c.isEnabled()) return false;
        for (int i = 0; i < c.getNumItems(); ++i) if (c.getItemText (i).startsWith (text)) { c.setSelectedId (c.getItemId (i)); settle(); return true; }
        return false;
    }
    void inputOn() { if (muted) click ("Input on"); }
    void key (Box b, int code) { box (b).keyPressed (KeyPress (code)); settle(); }
    void drag (Knob k, float to)                                // from the middle of the track to a place along it
    {
        auto& s = knob (k); const float w = (float) s.getWidth() - 62.0f, y = (float) s.getHeight() * 0.5f; const Point<float> a (w * 0.5f, y), z (w * to, y);
        s.mouseDown (event (s, a, a)); for (int i = 1; i <= 8; ++i) s.mouseDrag (event (s, a + (z - a) * ((float) i / 8.0f), a, 1, true)); s.mouseUp (event (s, z, a, 1, true)); settle();
    }
    void doubleClick (Knob k) { auto& s = knob (k); const Point<float> a ((float) s.getWidth() * 0.3f, (float) s.getHeight() * 0.5f); s.mouseDoubleClick (event (s, a, a, 2)); settle(); }
    void type (Knob k, const String& text) { for (auto* c : knob (k).getChildren()) if (auto* l = dynamic_cast<Label*> (c)) l->setText (text, sendNotificationSync); settle(); }

    // --- what came of it -------------------------------------------------------
    Device* device() const { return dynamic_cast<Device*> (devices.getCurrentAudioDevice()); }
    bool plays() const { return device() != nullptr && device()->isPlaying(); }
    std::shared_ptr<Unit> in() const  { return plays() ? device()->in : nullptr; }
    std::shared_ptr<Unit> out() const { return plays() ? device()->out : nullptr; }
    double rateNow() const { return plays() ? device()->fs : 0.0; }
    int blockNow() const { return plays() ? device()->block : 0; }
    int channelsIn() const  { return plays() ? device()->activeIn.toInteger() : 0; }     // one bit for each
    int channelsOut() const { return plays() ? device()->activeOut.toInteger() : 0; }
    AudioDeviceManager::AudioDeviceSetup setup() const { return devices.getAudioDeviceSetup(); }
    String pair() const { return setup().inputDeviceName + " > " + setup().outputDeviceName; }
    static double amount (const std::vector<float>& x, double hz, double fs)
    { const size_t n = std::min (x.size(), (size_t) (fs * 0.2)); double a = 0, b = 0; for (size_t i = 0; i < n; ++i) { const double w = MathConstants<double>::twoPi * hz * (double) i / fs, s = x[x.size() - n + i]; a += s * std::sin (w); b += s * std::cos (w); } return n == 0 ? 0.0 : 2.0 * std::sqrt (a * a + b * b) / (double) n; }
    // The inputs of the hardware that reach the outputs through a row with this source: "1", "3 4".
    String hears (mr::RowSource source, double* loudness = nullptr)
    {
        mr::RigState s; s.rows[0].source = source; s.rows[0].sink = mr::RowSink::main; rig->edit ([&] (mr::Engine& e) { e.load (s); });
        auto* d = device(); if (d == nullptr || ! d->isPlaying()) return "silence"; for (auto& h : d->heard) h.clear(); d->play (0.6);
        String r; for (int c = 0; c < d->numIns(); ++c) { double most = 0; for (const auto& h : d->heard) most = std::max (most, amount (h, pitch (c), d->fs)); if (most > 0.01) { r << (r.isEmpty() ? "" : " ") << c + 1; if (loudness != nullptr) *loudness = most; } }
        return r.isEmpty() ? "silence" : r;
    }
    String guitar() { return hears (mr::RowSource::guitarStereo); }
    String voice()  { return hears (mr::RowSource::mic); }
    String comesOutOf()                                          // "3 4": the outputs of the hardware with sound
    { guitar(); String r; if (auto* d = device()) for (int c = 0; c < d->numOuts(); ++c) if (d->heard[(size_t) c].size() > 100 && FloatVectorOperations::findMaximum (d->heard[(size_t) c].data(), (int) d->heard[(size_t) c].size()) > 0.02f) r << (r.isEmpty() ? "" : " ") << c + 1; return r; }
    String saved (const char* attribute) const { const auto x = settings.getXmlValue ("audioSetup"); return x == nullptr ? String ("-") : x->getStringAttribute (attribute); }
    mr::GlobalSettings globals() const { return rig->edit ([] (mr::Engine& e) { return e.globals(); }); }
};

// ---- keys ---------------------------------------------------------------------------
// JUCE gives the focus only to what is showing. This stands on a desktop that nobody sees:
// it has no window of the system behind it.
struct Nowhere : Component
{
    explicit Nowhere (Component& c) { setSize (c.getWidth(), c.getHeight()); addAndMakeVisible (c); c.setTopLeftPosition (0, 0); setVisible (true); addToDesktop (0); }
    ~Nowhere() override { removeAllChildren(); removeFromDesktop(); }
    struct Peer : ComponentPeer
    {
        using ComponentPeer::ComponentPeer; Rectangle<int> at;
        void* getNativeHandle() const override { return nullptr; }
        void setVisible (bool) override {}
        void setTitle (const String&) override {}
        void setBounds (const Rectangle<int>& b, bool) override { at = b; }
        Rectangle<int> getBounds() const override { return at; }
        Point<float> localToGlobal (Point<float> p) override { return p; }
        Point<float> globalToLocal (Point<float> p) override { return p; }
        void setMinimised (bool) override {}
        bool isMinimised() const override { return false; }
        bool isShowing() const override { return true; }
        void setFullScreen (bool) override {}
        bool isFullScreen() const override { return false; }
        void setIcon (const Image&) override {}
        bool contains (Point<int> p, bool) const override { return component.getLocalBounds().contains (p); }
        OptionalBorderSize getFrameSizeIfPresent() const override { return OptionalBorderSize (BorderSize<int>()); }
        BorderSize<int> getFrameSize() const override { return {}; }
        bool setAlwaysOnTop (bool) override { return true; }
        void toFront (bool) override {}
        void toBehind (ComponentPeer*) override {}
        bool isFocused() const override { return true; }
        void grabFocus() override {}
        void repaint (const Rectangle<int>&) override {}
        void performAnyPendingRepaintsNow() override {}
        void setAlpha (float) override {}
        StringArray getAvailableRenderingEngines() override { return { "none" }; }
        void textInputRequired (Point<int>, TextInputTarget&) override {}
    };
    ComponentPeer* createNewPeer (const DesktopWindowOptions& o) override { return new Peer (*this, o.getStyleFlags()); }
};
Image look (Component& c, Rectangle<int> part, float scale = 1.0f) { return c.createComponentSnapshot (part, true, scale); }
int differ (const Image& a, const Image& b) { int n = 0; for (int y = 0; y < a.getHeight(); ++y) for (int x = 0; x < a.getWidth(); ++x) n += a.getPixelAt (x, y) != b.getPixelAt (x, y); return n; }
int beyond (const Image& with, const Image& without) { int n = 0; for (int y = 0; y < with.getHeight(); ++y) for (int x = 0; x < with.getWidth(); ++x) n += without.getPixelAt (x, y).getAlpha() == 0 && with.getPixelAt (x, y).getAlpha() > 24; return n; }     // drawn where the thing itself is not

// ---- looking ------------------------------------------------------------------------
File folder;
void picture (Panel& page, const String& name, int w, int h)
{
    const auto was = page.getBounds(); page.setSize (w, h); for (int i = 0; i < 40; ++i) page.tick();
    if (folder != File())
    {
        Image im (Image::RGB, w, h, true); { Graphics g (im); g.fillAll (theme::panel); g.drawImageAt (page.createComponentSnapshot (page.getLocalBounds(), true, 1.0f), 0, 0); }
        const auto f = folder.getChildFile (name + "-" + String (w) + ".png"); f.deleteFile(); if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (im, *o);
    }
    page.setBounds (was);
}
void picture (App& a, const String& name, int w, int h) { picture (*a.page, name, w, h); }
void closeUp (Component& page, const String& name, Rectangle<int> part, float scale)
{
    if (folder == File()) return; const auto s = look (page, part, scale); Image im (Image::RGB, s.getWidth(), s.getHeight(), true); { Graphics g (im); g.fillAll (theme::panel); g.drawImageAt (s, 0, 0); }
    const auto f = folder.getChildFile (name + ".png"); f.deleteFile(); if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (im, *o);
}

// Everything inside the page, nothing over something else, every word in its place.
void layout (Panel& page, const String& name)
{
    const auto was = page.getBounds();
    for (const auto& [w, h] : { std::pair (968, 544), std::pair (1368, 744), std::pair (2000, 1300) })
    {
        page.setSize (w, h); String wrong; std::vector<Component*> seen; for (auto* c : page.getChildren()) if (c->isVisible()) seen.push_back (c);
        const auto width = [] (const Font& f, const String& t) { return GlyphArrangement::getStringWidth (f, t); };
        for (auto* c : seen)
        {
            const auto title = c->getName().isNotEmpty() ? c->getName() : c->getTitle();
            if (! page.getLocalBounds().contains (c->getBounds()) || c->getWidth() < 40 || c->getHeight() < 18) wrong << title << " does not fit; ";
            for (auto* o : seen) if (o != c && ! dynamic_cast<Slider*> (o) && ! dynamic_cast<Slider*> (c) && o->getBounds().intersects (c->getBounds())) wrong << title << " touches " << o->getName() << "; ";
            if (auto* t = dynamic_cast<ToggleButton*> (c)) if (width (theme::font (14.0f), t->getButtonText()) > (float) t->getWidth() - 48.0f) wrong << title << " is squeezed; ";
            if (auto* t = dynamic_cast<TextButton*> (c)) if (width (theme::font (14.0f), t->getButtonText()) > (float) t->getWidth() - 12.0f) wrong << title << " is squeezed; ";
            if (auto* b = dynamic_cast<ComboBox*> (c)) if (! title.endsWith (" device")) if (width (theme::font (14.0f), b->getText()) > (float) b->getWidth() - 40.0f) wrong << title << " \"" << b->getText() << "\" is squeezed; ";
            if (auto* l = dynamic_cast<Label*> (c))
            {
                AttributedString s; s.setWordWrap (AttributedString::byWord); s.append (l->getText(), l->getFont(), theme::ink); TextLayout t; t.createLayout (s, (float) l->getWidth());
                if (t.getHeight() > (float) l->getHeight() + 1.0f) wrong << "message needs " << t.getHeight() << " of " << l->getHeight() << "; ";
            }
        }
        check (name + ", " + String (w) + " x " + String (h) + ": everything has room", wrong.isEmpty(), wrong);
    }
    page.setBounds (was);
}
void layout (App& a, const String& name) { layout (*a.page, name); }

// How far a word painted to the left of a control reaches, from where its card's text begins.
float painted (Panel& page, Component& beside)
{
    const auto a = beside.getBounds().withX (jmax (0, beside.getX() - 78)).withRight (beside.getX()); const auto im = look (page, a); const auto ground = im.getPixelAt (a.getWidth() - 1, 0);
    for (int x = a.getWidth(); --x >= 0;) for (int y = 0; y < im.getHeight(); ++y) if (im.getPixelAt (x, y).getBrightness() > ground.getBrightness() + 0.2f) return (float) x + 1.0f;
    return 0.0f;
}
} // namespace test

int main (int argc, char** argv)
{
    const OwnDocuments documents;
    RigProcessor::libraryAtStart = false;                 // the sizes below are those of a window without the list
    using namespace test; using A = App;
    ScopedJuceInitialiser_GUI gui; if (argc > 1) { folder = File::getCurrentWorkingDirectory().getChildFile (String (argv[1])); folder.createDirectory(); }
    World world; PropertySet settings; auto app = std::make_unique<App> (world, settings);
    const auto restart = [&] { app = nullptr; app = std::make_unique<App> (world, settings); };

    std::printf ("\n-- first start\n");
    check ("no window was opened and every device is a made-up one", Desktop::getInstance().getNumComponents() == 0 && app->devices.getAvailableDeviceTypes().size() == 3);
    check ("the page shows what is running", app->box (A::driver).getText() == "Windows Audio" && app->box (A::input).getText() == world.laptopIn->name && app->box (A::output).getText() == world.laptopOut->name, app->pair());
    check ("instrument on the first input, no microphone", app->box (A::instrument).getText() == "In 1" && app->box (A::mic).getText() == "Off");
    check ("the guitar row hears input 1, the voice row nothing", app->guitar() == "1" && app->voice() == "silence", app->guitar() + " / " + app->voice());
    check ("status: running", app->says().startsWith ("Running"), app->says());
    for (auto* c : app->page->getChildren()) if (c->isVisible()) check ("  reachable with the mouse, and named for screen readers: " + c->getName(), app->reachable (*c) && (c->getTitle().isNotEmpty() || dynamic_cast<Button*> (c) != nullptr || dynamic_cast<Label*> (c) != nullptr));
    layout (*app, "laptop"); picture (*app, "laptop", 968, 544); picture (*app, "laptop", 1368, 744); picture (*app, "laptop", 2000, 1300);

    for (const auto& [w, h] : { std::pair (968, 544), std::pair (1368, 744), std::pair (2000, 1300) })
    {
        app->page->setSize (w, h); const float is = painted (*app->page, app->box (A::rate)), whole = GlyphArrangement::getStringWidth (theme::body(), "Rate, buffer");
        check ("both lists of the row for rate and buffer are named, " + String (w) + " wide", is > whole * 0.9f && is < whole * 1.1f, String (is, 0) + " of " + String (whole, 0) + " px");
    }
    app->page->setSize (1368, 744);

    std::printf ("\n-- a small interface and a monitor\n");
    app->saves = 0;
    check ("the interface can be chosen as input", app->pick (A::input, "Line (Tonelink") && app->setup().inputDeviceName == world.linkIn->name && app->setup().outputDeviceName == world.laptopOut->name, app->pair());
    check ("  saved at once", app->saves > 0 && app->saved ("audioInputDeviceName") == world.linkIn->name);
    check ("  the monitor as output", app->pick (A::output, "MONITOR") && app->setup().outputDeviceName == world.monitor->name && app->out() == world.monitor, app->pair());
    check ("  one input, two outputs", app->channelsIn() == 1 && app->channelsOut() == 3);
    check ("  the guitar comes out of the monitor", app->guitar() == "1" && app->comesOutOf() == "1 2", app->guitar() + " out of " + app->comesOutOf());
    check ("  only one input to choose from, no stereo pair", app->box (A::instrument).getNumItems() == 2 && app->box (A::mic).getNumItems() == 2);
    check ("  the microphone on the same input as the guitar", app->pick (A::mic, "In 1") && app->voice() == "1" && app->guitar() == "1");
    check ("  and off again", app->pick (A::mic, "Off") && app->voice() == "silence" && app->rig->inputs().mic == -1);
    check ("  the instrument off: silence, the rest stays", app->pick (A::instrument, "Off") && app->guitar() == "silence" && app->rig->inputs().instrument == -1 && app->plays());
    check ("  and on", app->pick (A::instrument, "In 1") && app->guitar() == "1");

    std::printf ("\n-- rate and buffer\n");
    check ("rates both devices know", app->box (A::rate).getNumItems() == 2 && app->box (A::rate).getItemText (0) == "44.1 kHz" && app->box (A::rate).getItemText (1) == "48 kHz");
    check ("44.1 kHz", app->pick (A::rate, "44.1") && app->rateNow() == 44100.0 && app->rig->getSampleRate() == 44100.0 && app->saved ("audioDeviceRate").getDoubleValue() == 44100.0);
    app->key (A::rate, KeyPress::downKey); check ("arrow down: 48 kHz", app->rateNow() == 48000.0 && app->box (A::rate).getText() == "48 kHz");
    check ("a buffer of 64, with its duration", app->pick (A::buffer, "64") && app->blockNow() == 64 && app->box (A::buffer).getText().contains ("1.3 ms") && app->saved ("audioDeviceBufferSize") == "64", app->box (A::buffer).getText());
    check ("  the page names the delay", app->says().contains (String (1000.0 * (64 + 192) / 48000.0, 1) + " ms"), app->says());
    app->key (A::buffer, KeyPress::upKey); check ("arrow up at the first one: stays", app->blockNow() == 64); app->pick (A::buffer, "256");
    world.linkIn->sizes.add (2048); app->pick (A::output, "None"); app->pick (A::output, "MONITOR"); app->pick (A::buffer, "2048"); check ("a slow buffer: the page says what is faster", app->blockNow() == 2048 && app->says().contains ("smaller buffer") && app->says().contains ("ASIO"), app->says()); layout (*app, "slow"); app->pick (A::buffer, "256");
    world.linkIn->refusesRate = 44100.0; app->pick (A::rate, "44.1"); check ("a rate the device refuses after all: said, the old one stays", app->rateNow() == 48000.0 && app->box (A::rate).getText() == "48 kHz" && app->says().contains ("does not accept 44.1 kHz") && app->guitar() == "1", app->says()); world.linkIn->refusesRate = 0.0;
    { auto u = std::make_shared<Unit>(); u->rates = { 11025.0, 22050.0, 88200.0, 176400.0, 192000.0 }; world.monitor->rates.swapWith (u->rates); const auto keep = world.linkIn->rates; world.linkIn->rates = world.monitor->rates; app->pick (A::output, "None"); app->pick (A::output, "MONITOR");
      StringArray t; for (int i = 0; i < app->box (A::rate).getNumItems(); ++i) t.add (app->box (A::rate).getItemText (i)); check ("unusual rates are named correctly", t.joinIntoString (", ") == "11.025 kHz, 22.05 kHz, 88.2 kHz, 176.4 kHz, 192 kHz", t.joinIntoString (", "));
      world.monitor->rates = u->rates; world.linkIn->rates = keep; app->pick (A::output, "None"); app->pick (A::output, "MONITOR"); app->pick (A::rate, "48"); app->pick (A::buffer, "256"); }

    std::printf ("\n-- other languages\n");
    check ("Korean names", app->pick (A::input, utf8 ("마이크")) && app->pick (A::output, utf8 ("스피커")) && app->in() == world.koreanIn && app->out() == world.koreanOut && app->box (A::input).getText() == world.koreanIn->name, app->pair());
    check ("  In 2 as microphone beside the guitar", app->pick (A::mic, "In 2") && app->guitar() == "1" && app->voice() == "2", app->guitar() + " / " + app->voice());
    picture (*app, "korean", 968, 544);
    restart(); check ("  the same after a restart", app->pair() == world.koreanIn->name + " > " + world.koreanOut->name && app->guitar() == "1" && app->voice() == "2" && app->box (A::mic).getText() == "In 2", app->pair() + ", " + app->guitar() + " / " + app->voice());

    std::printf ("\n-- devices that refuse\n");
    app->pick (A::input, "Line (Tonelink"); app->pick (A::output, "MONITOR");
    const auto before = app->pair(); app->pick (A::input, "Microphone (Busy");
    check ("a device in use elsewhere: the sound goes on as before", app->pair() == before && app->plays() && app->guitar() == "1", app->pair());
    check ("  the page names the device and what to do, and keeps saying it", app->says().contains ("Busy Box") && app->says().containsIgnoreCase ("another program") && app->says().contains ("previous") && ! app->says().contains ("\n"), app->says());
    check ("  the lists show what is really used", app->box (A::input).getText() == world.linkIn->name);
    check ("  and that is what is saved", app->saved ("audioInputDeviceName") == world.linkIn->name);
    layout (*app, "refused"); picture (*app, "refused", 968, 544); picture (*app, "refused", 1368, 744);
    app->pick (A::input, "Studio Input");
    check ("no sample rate in common: said in words, the sound goes on", app->pair() == before && app->says().containsIgnoreCase ("sample rate") && app->says().contains ("None") && app->guitar() == "1", app->says());
    layout (*app, "no common rate"); picture (*app, "norate", 968, 544);
    check ("  the way it names works: output None, then the input", app->pick (A::output, "None") && app->pick (A::input, "Studio Input") && app->pick (A::output, "Speakers (Tonelink") && app->rateNow() == 96000.0 && app->guitar() == "1", app->pair());
    check ("  a single rate is shown as the only choice", app->box (A::rate).getNumItems() == 1 && app->box (A::rate).getText() == "96 kHz");
    world.busyIn->refuses = false; check ("free again: it opens and the complaint is gone", app->pick (A::output, "MONITOR") == true && app->pick (A::input, "Microphone (Busy") && app->in() == world.busyIn && app->says().startsWith ("Running"), app->pair() + ": " + app->says());

    { auto& c = app->box (A::rate); app->devices.sendChangeMessage(); const bool found = app->pick (A::rate, "44.1"); check ("a report from the devices in the same moment does not swallow a choice", found && app->rateNow() == 44100.0 && c.getText() == "44.1 kHz", c.getText()); app->pick (A::rate, "48"); }
    world.busyIn->refuses = true; app->pick (A::rate, "44.1"); check ("nothing opens any more, not even what was there: said, and both lists offer everything again", app->device() == nullptr && app->box (A::input).getText() == "None" && app->box (A::output).getText() == "None" && app->says().containsIgnoreCase ("does not accept 44.1 kHz") && app->says().contains ("Choose another"), app->says());
    app->pick (A::output, "Speakers (Tonelink"); check ("  one choice brings the sound back", app->plays());

    std::printf ("\n-- eighteen inputs\n");
    check ("18 inputs: each alone, and as pairs", app->pick (A::input, "Inputs (Rack") && app->box (A::instrument).getNumItems() == 1 + 18 + 9 && app->box (A::mic).getNumItems() == 19, String (app->box (A::instrument).getNumItems()));
    check ("  instrument on 5, microphone on 3", app->pick (A::instrument, "In 5") && app->pick (A::mic, "In 3") && app->guitar() == "5" && app->voice() == "3", app->guitar() + " / " + app->voice());
    check ("  the device opens these two only, the processor counts them from 0", app->channelsIn() == 20 && app->rig->inputs().instrument == 1 && app->rig->inputs().mic == 0 && app->saved ("audioDeviceInChans") == "10100");
    restart(); check ("  the same after a restart", app->guitar() == "5" && app->voice() == "3" && app->box (A::instrument).getText() == "In 5" && app->box (A::mic).getText() == "In 3", app->guitar() + " / " + app->voice());
    app->pick (A::instrument, "In 7 + 8"); check ("  stereo and a microphone are three channels: explained, nothing changes", app->says().containsIgnoreCase ("two inputs") && app->guitar() == "5" && app->voice() == "3" && app->box (A::instrument).getText() == "In 5", app->says());
    layout (*app, "too many inputs"); picture (*app, "rack", 968, 544); picture (*app, "rack", 2000, 1300);
    check ("  without the microphone it works", app->pick (A::mic, "Off") && app->pick (A::instrument, "In 7 + 8") && app->guitar() == "7 8" && app->rig->inputs().stereo && app->box (A::instrument).getText().startsWith ("In 7 + 8"), app->guitar());
    layout (*app, "stereo pair");
    check ("  a small interface next: the instrument moves to its first input", app->pick (A::input, "Line (Tonelink") && app->guitar() == "1" && app->box (A::instrument).getText() == "In 1", app->guitar() + ", " + app->box (A::instrument).getText());
    app->pick (A::input, "Inputs (Rack"); app->pick (A::instrument, "In 5"); app->pick (A::mic, "In 3");
    check ("  guitar and voice both find a place on a device with two inputs", app->pick (A::input, utf8 ("마이크")) && app->guitar() != "silence" && app->voice() != "silence" && app->guitar() != app->voice(), app->guitar() + " / " + app->voice());
    check ("  back on the big one everything is where it was plugged in", app->pick (A::input, "Inputs (Rack") && app->guitar() == "5" && app->voice() == "3", app->guitar() + " / " + app->voice()); app->pick (A::input, utf8 ("마이크"));

    std::printf ("\n-- nothing chosen\n");
    app->pick (A::mic, "Off"); app->pick (A::instrument, "In 2");
    check ("input None: said, no crash", app->pick (A::input, "None") && app->setup().inputDeviceName.isEmpty() && app->plays() && app->guitar() == "silence" && app->says().containsIgnoreCase ("input"), app->says());
    layout (*app, "no input");
    check ("  the input back: the instrument is heard as before", app->pick (A::input, utf8 ("마이크")) && app->guitar() == "2" && app->box (A::instrument).getText() == "In 2", app->guitar());
    check ("output None: said", app->pick (A::output, "None") && app->setup().outputDeviceName.isEmpty() && app->says().containsIgnoreCase ("output") && ! app->button ("Test sound").isEnabled() && ! app->box (A::channels).isEnabled(), app->says());
    check ("both None: said, not called an error of the device", app->pick (A::input, "None") && app->device() == nullptr && app->says().containsIgnoreCase ("choose"), app->says());
    picture (*app, "none", 968, 544); picture (*app, "none", 1368, 744); picture (*app, "none", 2000, 1300); layout (*app, "nothing chosen");
    check ("  and back", app->pick (A::output, "MONITOR") && app->pick (A::input, "Line (Tonelink") && app->guitar() == "1" && app->comesOutOf() == "1 2", app->pair() + ", " + app->guitar());

    check ("one speaker only: both sides come out of it", app->pick (A::output, "Radio") && app->box (A::channels).getNumItems() == 1 && app->box (A::channels).getText() == "Out 1" && app->comesOutOf() == "1", app->comesOutOf()); app->pick (A::output, "MONITOR");
    if (auto* d = app->device()) d->close(); app->page->tick(); settle(); check ("a device that stops by itself: said", app->says().contains ("stopped") && app->box (A::input).getText() == "None", app->says()); layout (*app, "stopped");
    check ("  choosing it again starts it", app->pick (A::output, "MONITOR") && app->plays() && app->in() == world.linkIn && app->guitar() == "1", app->pair() + ": " + app->says());

    std::printf ("\n-- pulled out while playing\n");
    app->saves = 0; world.unplug ({ world.linkIn }); app->page->tick(); settle();
    check ("the interface goes, the monitor stays: the page says so", app->says().contains ("Tonelink One") && app->says().containsIgnoreCase ("not connected") && ! app->says().startsWith ("Running"), app->says());
    check ("  the list does not show a device that is not there", app->box (A::input).getText() == "None");
    check ("  the choice is not forgotten", app->saved ("audioInputDeviceName") == world.linkIn->name); picture (*app, "pulled", 968, 544); layout (*app, "pulled");
    world.plug ({ world.linkIn }); check ("plugged in again: it plays again by itself", app->plays() && app->guitar() == "1" && app->says().startsWith ("Running"), app->pair() + ": " + app->says());
    app->pick (A::input, "Microphone Array (2-"); check ("a very long name leaves room for the advice", app->says().contains ("Smart Sound") && app->says().endsWith ("The previous setting stays."), app->says()); layout (*app, "long name");
    world.longIn->refuses = false; app->pick (A::input, "Microphone Array (2-"); picture (*app, "long", 968, 544); world.unplug ({ world.longIn, world.monitor }); check ("two different devices gone: both named", app->says().startsWith ("Smart Sound") && app->says().contains ("HDMI") && app->says().contains (" are not connected"), app->says()); layout (*app, "two gone"); picture (*app, "twogone", 968, 544);
    world.plug ({ world.longIn, world.monitor }); check ("  and both back", app->in() == world.longIn && app->out() == world.monitor, app->pair()); app->pick (A::input, "Line (Tonelink");
    app->pick (A::output, "Speakers (Tonelink"); world.unplug ({ world.linkIn, world.linkOut });
    check ("input and output go together: another device plays, and the page tells which", app->plays() && app->in() == world.laptopIn && app->says().contains ("Tonelink One") && app->says().contains ("Laptop"), app->says());
    check ("  the laptop's microphone does not howl through the amplifier: the input is off, on the page too, and the reason is given", app->muted && app->guitar() == "silence" && ! app->button ("Input on").getToggleState() && app->says().contains ("input off to prevent feedback"), app->guitar() + ": " + app->says());
    layout (*app, "replaced"); picture (*app, "replaced", 968, 544); picture (*app, "replaced", 2000, 1300);
    world.plug ({ world.linkIn, world.linkOut }); check ("  plugged in again: the input is on as before", ! app->muted && app->guitar() == "1" && app->button ("Input on").getToggleState() && app->says().startsWith ("Running"), app->says());
    world.unplug ({ world.linkIn, world.linkOut }); app->click ("Input on"); check ("  the player may switch it on all the same", ! app->muted && app->guitar() == "1" && app->says().containsIgnoreCase ("not connected") && ! app->says().contains ("input off"), app->says());
    world.unplug ({ world.koreanIn }); check ("  and it is not taken from him when some other device goes", ! app->muted && app->guitar() == "1"); world.plug ({ world.koreanIn });
    app->click ("Input on"); world.plug ({ world.linkIn, world.linkOut }); check ("  switched off by the player himself it stays off", app->muted && app->pair() == world.linkIn->name + " > " + world.linkOut->name && app->says().contains ("The input is off"), app->says()); layout (*app, "input off"); app->click ("Input on");
    app = nullptr; world.unplug ({ world.linkIn, world.linkOut }); app = std::make_unique<App> (world, settings);
    check ("the interface is missing at the start, the input was on: off, for the same reason", app->muted && app->guitar() == "silence" && app->says().contains ("input off to prevent feedback"), app->says());
    app->inputOn(); check ("  sound from the others, and the reason", app->in() == world.laptopIn && app->guitar() == "1" && app->says().contains ("Tonelink One") && app->says().containsIgnoreCase ("not connected"), app->says());
    check ("  the interface is still the saved choice", app->saved ("audioInputDeviceName") == world.linkIn->name && app->saved ("audioOutputDeviceName") == world.linkOut->name); picture (*app, "missing", 968, 544); picture (*app, "missing", 1368, 744);
    world.plug ({ world.linkIn, world.linkOut }); check ("  it takes over when it is plugged in", app->pair() == world.linkIn->name + " > " + world.linkOut->name && app->guitar() == "1", app->pair());
    world.unplug ({ world.linkIn, world.linkOut }); app->pick (A::output, "MONITOR"); check ("choosing something else ends the waiting; the input is switched on by the player", app->says().startsWith ("Running") && app->says().contains ("The input is off") && app->guitar() == "silence", app->says()); app->inputOn(); check ("  and then it is heard", app->guitar() == "1" && ! app->says().contains ("input is off"), app->says());
    world.plug ({ world.linkIn, world.linkOut }); check ("  the interface does not push in later", app->out() == world.monitor && app->in() == world.laptopIn, app->pair());
    app->pick (A::input, "Inputs (Rack"); app->pick (A::instrument, "In 5"); app->pick (A::mic, "In 3"); app->pick (A::output, "Outputs (Rack"); world.unplug ({ world.rackIn, world.rackOut }); restart(); app->inputOn();
    check ("guitar on 5 and voice on 3, started without that device", app->in() == world.laptopIn, app->pair());
    world.plug ({ world.rackIn, world.rackOut }); check ("  plugged in: guitar 5, voice 3", app->guitar() == "5" && app->voice() == "3", app->guitar() + " / " + app->voice());
    world.unplug ({ world.rackIn, world.rackOut }); app->pick (A::instrument, "In 1"); app->pick (A::mic, "Off"); app->inputOn(); check ("  a choice made on the other device counts from then on", app->guitar() == "1" && app->voice() == "silence", app->guitar() + " / " + app->voice());
    restart(); check ("  also after a restart", app->guitar() == "1" && app->voice() == "silence" && app->saved ("audioInputDeviceName") == world.laptopIn->name, app->guitar() + " / " + app->voice() + ", " + app->saved ("audioInputDeviceName")); world.plug ({ world.rackIn, world.rackOut });
    app->pick (A::input, "Line (Tonelink"); app->pick (A::output, "Speakers (Tonelink"); app = nullptr; world.linkIn->refuses = true; app = std::make_unique<App> (world, settings);
    check ("the interface is there but does not open: another one plays, input off, and the page says why", app->in() == world.laptopIn && app->muted && app->says().contains ("Tonelink One could not be opened") && app->says().contains ("another program") == false && app->says().contains ("Another program") && app->says().contains ("input off"), app->says()); layout (*app, "refused at the start"); picture (*app, "refusedstart", 968, 544);
    world.linkIn->refuses = false; app->pick (A::input, "Line (Tonelink"); app->inputOn(); check ("  free again, and chosen again", app->in() == world.linkIn && app->guitar() == "1" && app->says().startsWith ("Running"), app->says());

    std::printf ("\n-- the computer goes off without closing the app\n");
    {
        app->pick (A::input, "Microphone Array (Laptop"); app->pick (A::instrument, "In 2"); app->pick (A::mic, "In 1"); app->pick (A::kind, "Bass"); check ("guitar on 2, microphone on 1", app->guitar() == "2" && app->voice() == "1", app->guitar() + " / " + app->voice());
        app->saves = 0; app->drag (A::micGain, 0.25f); app->click ("Low cut 40"); const float db = app->rig->inputs().micDb; check ("  a level is not written at every step", app->saves == 0, String (app->saves));
        for (int i = 0; i < 200 && app->saves == 0; ++i) app->page->tick(); check ("  but soon after the last one, and once", app->saves == 1, String (app->saves)); for (int i = 0; i < 40; ++i) app->page->tick(); check ("  not again", app->saves == 1);
        check ("  the app's save function keeps the choice of inputs, not only the device", appSave().contains ("saveAudioDeviceState") && appSave().contains ("savePluginState"), "app.save in StandaloneApp.cpp needs holder_->savePluginState(), it is:" + appSave());
        PropertySet left (settings);                               // what is on the disk at this moment
        app = nullptr; app = std::make_unique<App> (world, left);
        check ("started again: every input is where it was", app->box (A::instrument).getText() == "In 2" && app->box (A::mic).getText() == "In 1" && app->guitar() == "2" && app->voice() == "1", app->guitar() + " / " + app->voice());
        check ("  with its type, level and low cut", app->rig->inputs().kind == mr::SourceKind::bass && app->rig->inputs().micDb == db && app->rig->inputs().instrumentCut, String (app->rig->inputs().micDb, 1));
        restart(); app->doubleClick (A::micGain); app->saves = 0; app->page->setVisible (false); check ("  a level changed just before another page opens is written too", app->saves == 1, String (app->saves)); app->page->setVisible (true);
        app->click ("Low cut 40"); app->pick (A::kind, "Guitar"); app->pick (A::mic, "Off"); app->pick (A::instrument, "In 1");
    }

    std::printf ("\n-- a recording runs\n");
    {
        app->pick (A::input, "Line (Tonelink"); app->pick (A::output, "Speakers (Tonelink"); app->pick (A::rate, "48"); auto& r = app->rig->recorder; const auto f = File::getCurrentWorkingDirectory().getNonexistentChildFile ("setup-take", ".wav"); String e;
        check ("it starts", r.startRecording (f, e) && r.recording(), e); app->device()->play (0.5);
        app->pick (A::buffer, "128"); check ("another buffer does not disturb it", r.recording() && app->says().startsWith ("Running"), app->says());
        app->pick (A::rate, "44.1"); check ("another sample rate ends it, and the page says so", ! r.recording() && app->rateNow() == 44100.0 && app->says().contains ("recording has ended") && app->says().contains ("Record page"), app->says()); layout (*app, "recording ended"); picture (*app, "taped", 968, 544);
        check ("  what was played until then is there", f.getSize() > 48000 * 2 * 3 * 4 / 10, String (f.getSize()) + " bytes"); f.deleteFile();
        app->pick (A::rate, "48"); check ("  the next change has nothing to say about it", app->says().startsWith ("Running"), app->says());
        check ("a second one", r.startRecording (f, e), e); app->device()->play (0.2); app->pick (A::driver, "ASIO"); check ("  another driver: the page says so when it has ended", r.recording() || app->says().contains ("recording has ended"), app->says()); r.stopRecording(); f.deleteFile(); app->pick (A::driver, "Windows Audio");
        app->pick (A::buffer, "256");
    }

    std::printf ("\n-- one device for both, like ASIO\n");
    app->pick (A::input, "Line (Tonelink"); app->pick (A::output, "MONITOR");
    {
        // The hand of a clock that needs the message thread: how long does the window stand still?
        struct Clock : Timer { double last = 0, longest = 0; void go() { last = Time::getMillisecondCounterHiRes(); startTimer (10); } void halt() { timerCallback(); stopTimer(); } void timerCallback() override { const double t = Time::getMillisecondCounterHiRes(); longest = jmax (longest, t - last); last = t; } } clock; clock.go();
        app->choose (A::driver, "ASIO"); clock.halt(); check ("another driver: the page says what is going on", app->says().contains ("Changing to ASIO") && app->box (A::driver).getText() == "ASIO", app->says());
        bool locked = true; for (auto b : { A::driver, A::input, A::output, A::rate, A::buffer, A::instrument, A::mic, A::channels }) locked = locked && ! app->box (b).isEnabled(); check ("  and no device can be changed meanwhile", locked && ! app->button ("Driver panel").isEnabled() && ! app->button ("Test sound").isEnabled());
        check ("  the lists keep their text", app->box (A::input).getText() == world.linkIn->name && app->box (A::instrument).getText() == "In 1" && app->box (A::rate).getText() == "48 kHz", app->box (A::instrument).getText()); layout (*app, "changing"); picture (*app, "changing", 968, 544); clock.go(); for (int i = 0; i < 400 && ! app->box (A::driver).isEnabled(); ++i) settle();
        clock.halt(); check ("  the window stays alive", clock.longest < 1000.0, String (clock.longest, 0) + " ms without an answer"); check ("  and the new driver plays", app->plays() && app->devices.getCurrentAudioDeviceType() == "ASIO" && app->says().startsWith ("Running"), app->says());
        app->pick (A::driver, "Windows Audio"); check ("  and back", app->in() == world.linkIn && app->out() == world.monitor, app->pair());
        app->choose (A::driver, "ASIO"); { PropertySet left (settings); app = nullptr; } app = std::make_unique<App> (world, settings); check ("closed in the middle of it: the old driver is still there", app->devices.getCurrentAudioDeviceType() == "Windows Audio" && app->in() == world.linkIn && app->guitar() == "1", app->pair());
    }
    check ("the other driver finds the same interface", app->pick (A::driver, "ASIO") && app->devices.getCurrentAudioDeviceType() == "ASIO" && app->in() == world.linkAsio && app->out() == world.linkAsio, app->pair() + ": " + app->says());
    check ("  one list for both, and the guitar is heard", ! app->box (A::output).isVisible() && app->box (A::input).getText() == world.linkAsio->name && app->guitar() == "1" && app->comesOutOf() == "1 2" && app->saved ("deviceType") == "ASIO");
    layout (*app, "ASIO"); picture (*app, "asio", 968, 544); picture (*app, "asio", 1368, 744);
    world.linkAsio->nextPreferred = 64; app->click ("Driver panel"); check ("the driver's own panel: opens, and its new buffer counts", world.linkAsio->panels == 1 && app->plays() && app->blockNow() == 64 && app->box (A::buffer).getText().startsWith ("64") && app->guitar() == "1", app->box (A::buffer).getText());
    {
        // Some drivers return only when their window is closed. Until then the device must live.
        const auto unit = world.linkAsio; auto* const d = app->device(); Device::diedInside = 0; unit->nextPreferred = 256; bool picked = false, late = false; String said, shown;
        unit->meanwhile = [&]
        {
            for (int i = 0; i < 5; ++i) app->page->tick(); world.unplug ({ world.monitor }); said = app->says(); shown = app->box (A::driver).getText();
            for (const auto& [b, text] : { std::pair (A::driver, "Windows"), std::pair (A::input, "Small"), std::pair (A::rate, "44.1"), std::pair (A::buffer, "512"), std::pair (A::channels, "Out"), std::pair (A::instrument, "Off"), std::pair (A::mic, "In 1") }) picked = app->choose (b, text) || picked;
            app->box (A::input).setSelectedId (app->box (A::input).getItemId (3)); settle(); app->click ("Driver panel"); late = app->device() != d;     // clicked in the last moment before the lists were locked
            layout (*app, "driver's window"); world.plug ({ world.monitor });
        };
        app->click ("Driver panel"); unit->meanwhile = {}; settle();
        check ("the driver's window stays open: no list can take its device away", ! picked && ! late && Device::diedInside == 0 && unit->panels == 2, String (Device::diedInside) + " devices deleted while their window was open");
        check ("  the page says what to do", said.contains ("own window is open") && shown == "ASIO", said);
        check ("  closed: everything works again, with the buffer that was set there", app->plays() && app->in() == unit && app->blockNow() == 256 && app->box (A::driver).isEnabled() && app->box (A::input).getText() == unit->name && app->says().startsWith ("Running") && app->guitar() == "1", app->box (A::input).getText() + ": " + app->says());
    }
    check ("20 outputs in pairs", app->pick (A::input, "Rack 18 ASIO") && app->box (A::channels).getNumItems() == 10 && app->setup().inputDeviceName == app->setup().outputDeviceName);
    check ("  3 + 4", app->pick (A::channels, "Out 3 + 4") && app->comesOutOf() == "3 4" && app->box (A::channels).getText() == "Out 3 + 4", app->comesOutOf());
    app->key (A::channels, KeyPress::downKey); check ("  arrow down: 5 + 6", app->comesOutOf() == "5 6", app->comesOutOf());
    app->pick (A::instrument, "In 9"); check ("  other inputs leave the outputs alone", app->guitar() == "9" && app->comesOutOf() == "5 6");
    check ("  a device with two outputs next: 1 + 2", app->pick (A::input, "Small ASIO") && app->comesOutOf() == "1 2" && app->guitar() == "1", app->comesOutOf() + ", " + app->guitar());
    check ("  no panel, no button for it", ! app->button ("Driver panel").isEnabled());
    app->pick (A::input, "Absent"); check ("a driver without its device: the last one stays in use", app->in() == world.smallAsio && app->guitar() == "1" && app->says().contains ("Absent ASIO"), app->says());
    app->pick (A::input, "Tonelink"); check ("back to Windows Audio: interface in, monitor out, as before", app->pick (A::driver, "Windows Audio") && app->in() == world.linkIn && app->out() == world.monitor && app->guitar() == "1", app->pair());
    app->pick (A::driver, "DirectSound"); check ("a driver without any device: said, the sound goes on", app->plays() && app->box (A::driver).getText() == "Windows Audio" && app->says().contains ("DirectSound") && app->guitar() == "1", app->says()); layout (*app, "empty driver");
    app->pick (A::input, "Microphone Array"); app->pick (A::output, "Speakers (Laptop"); restart(); world.linkAsio->here = false; app->pick (A::driver, "ASIO");
    check ("the first device of a driver refuses: no sound, but the list and a way back are named", app->device() == nullptr && app->devices.getCurrentAudioDeviceType() == "ASIO" && app->box (A::input).getNumItems() == 4 && app->says().contains ("Absent ASIO") && app->says().contains ("Windows Audio"), app->says());
    layout (*app, "driver refuses"); picture (*app, "refuses", 968, 544);
    check ("  the way back works", app->pick (A::driver, "Windows Audio") && app->in() == world.laptopIn && app->guitar() == "1", app->pair());
    app->pick (A::driver, "ASIO"); check ("  and so does another device from the list", app->pick (A::input, "Small") && app->guitar() == "1", app->pair()); world.linkAsio->here = true;
    app->pick (A::driver, "Windows Audio"); app->pick (A::input, "Line (Tonelink"); app->pick (A::output, "MONITOR");

    {
        for (const char* n : { "Windows Audio (Exclusive Mode)", "Windows Audio (Low Latency Mode)" }) app->devices.addAudioDeviceType (std::make_unique<Type> (n, true, world.windows)); app->page->sync();
        check ("the long names of Windows' drivers are shortened", app->box (A::driver).getItemText (3) == "Windows Audio, exclusive" && app->box (A::driver).getItemText (4) == "Windows Audio, low latency", app->box (A::driver).getItemText (4));
        check ("  and mean the right one", app->pick (A::driver, "Windows Audio, low") && app->devices.getCurrentAudioDeviceType() == "Windows Audio (Low Latency Mode)" && app->plays(), app->devices.getCurrentAudioDeviceType());
        layout (*app, "low latency"); picture (*app, "lowlatency", 968, 544); world.linkIn->rates.add (176400.0); world.monitor->rates.add (176400.0); world.linkIn->sizes.add (4096); app->pick (A::output, "None"); app->pick (A::output, "MONITOR"); app->pick (A::rate, "176"); app->pick (A::buffer, "4096"); layout (*app, "widest rate and buffer");
        world.linkIn->rates.removeLast(); world.monitor->rates.removeLast(); world.linkIn->sizes.removeLast(); app->pick (A::driver, "Windows Audio"); app->pick (A::input, "Line (Tonelink"); app->pick (A::output, "MONITOR"); app->pick (A::rate, "48"); app->pick (A::buffer, "256");
    }

    std::printf ("\n-- another driver that does not know the interface\n");
    {
        // The page must never open a microphone beside loudspeakers by itself and leave the input on.
        const auto wait = [&] { for (int i = 0; i < 400 && ! app->box (A::driver).isEnabled(); ++i) { settle(); app->page->tick(); } settle(); app->page->tick(); };
        const auto now = [&] { return app->pair() + ", input " + (app->muted ? "off" : "on") + ", guitar row hears " + app->guitar() + ": " + app->says(); };
        const auto laptop = [&] { return app->in() == world.laptopIn && app->out() == world.laptopOut; };
        // A day on which the desktop app has only ever run on ASIO.
        const auto fresh = [&] (const char* unit) { app->pick (A::driver, "ASIO"); wait(); app->pick (A::input, unit); app->inputOn(); restart(); app->inputOn(); };
        fresh ("Small"); check ("on ASIO, with an interface that has no other name", app->in() == world.smallAsio && app->guitar() == "1" && ! app->muted, now());
        app->pick (A::driver, "Windows Audio"); wait(); check ("Windows Audio knows no such device: laptop microphone and speakers, but the input is off", laptop() && app->muted && app->guitar() == "silence" && ! app->button ("Input on").getToggleState(), now());
        check ("  the page says what is missing, what runs and why nothing is heard", app->says().startsWith ("Small ASIO is not available with Windows Audio.") && app->says().contains ("Laptop Audio") && app->says().contains ("input off to prevent feedback"), app->says()); layout (*app, "no such device"); picture (*app, "nosuch", 968, 544); picture (*app, "nosuch", 1368, 744); picture (*app, "nosuch", 2000, 1300);
        app->page->setVisible (false); app->page->setVisible (true); app->page->sync(); check ("  still when the page is opened again", app->says().startsWith ("Small ASIO is not available"), app->says());
        app->pick (A::rate, "48"); app->pick (A::buffer, "128"); check ("  another buffer does not switch it on", app->muted && app->blockNow() == 128 && app->says().contains ("input off"), now());
        app->pick (A::driver, "ASIO"); wait(); check ("  back on ASIO: on again, as it was", app->in() == world.smallAsio && ! app->muted && app->guitar() == "1" && app->says().startsWith ("Running"), now());
        app->pick (A::driver, "Windows Audio"); wait(); check ("  and once more to Windows Audio: off again", app->muted && app->guitar() == "silence", now());
        app->click ("Input on"); check ("  the player may switch it on", ! app->muted && app->guitar() == "1" && app->says().startsWith ("Running"), now());
        world.unplug ({ world.laptopIn, world.laptopOut }); check ("  a device that goes after that is protected against like any other", app->muted || ! app->plays(), now()); world.plug ({ world.laptopIn, world.laptopOut });
        app->inputOn(); app->pick (A::driver, "ASIO"); wait(); app->pick (A::driver, "Windows Audio"); wait(); check ("  what he has heard is his own from then on", laptop() && ! app->muted && app->guitar() == "1", now());

        // The other way round: what stood there at the start and was never heard is not his choice.
        app = nullptr; settings.clear(); settings.setValue ("shouldMuteInput", true); app = std::make_unique<App> (world, settings); check ("the very first start: laptop, input off", laptop() && app->muted, now());
        app->pick (A::driver, "ASIO"); wait(); app->pick (A::input, "Small"); app->inputOn(); check ("  ASIO, input on", app->guitar() == "1", now());
        app->pick (A::driver, "Windows Audio"); wait(); check ("  back on Windows Audio the laptop's microphone does not come on by itself", laptop() && app->muted && app->guitar() == "silence" && app->says().contains ("The input is off"), now());
        app->pick (A::driver, "ASIO"); wait(); check ("  on ASIO it is on again", ! app->muted && app->guitar() == "1", now());

        // The same words in two names do not make them one thing.
        app->pick (A::driver, "Windows Audio"); wait(); app->pick (A::input, "Line (Tonelink"); app->pick (A::output, "Speakers (Tonelink"); app->inputOn(); app->devices.addAudioDeviceType (std::make_unique<Type> ("Third Driver", true, Units { world.laptopIn, world.laptopOut, world.singleIn, world.monoOut })); app->page->sync();
        app->pick (A::driver, "Third"); wait(); check ("\"One Rate\" and \"One Speaker\" are not taken for \"Tonelink One\"", app->muted && laptop() && app->says().startsWith ("Tonelink One is not available with Third Driver."), now()); layout (*app, "third driver");
        app->pick (A::driver, "Windows Audio"); wait(); check ("  back: on, with the interface", ! app->muted && app->in() == world.linkIn && app->guitar() == "1", now());
        app->pick (A::input, "None"); app->pick (A::output, "Speakers (Laptop"); app->pick (A::driver, "Third"); wait(); check ("  no input chosen: another driver does not bring one", app->setup().inputDeviceName.isEmpty() || app->muted, now());
        restart(); app->pick (A::driver, "Windows Audio"); wait();

        // Switched on at the top of the window while another page is open, then the device goes.
        fresh ("Small"); app->pick (A::driver, "Windows Audio"); wait(); check ("off once more", laptop() && app->muted, now()); app->page->setVisible (false); app->muted = false; world.unplug ({ world.laptopIn, world.laptopOut }); app->page->setVisible (true); app->page->sync();
        check ("  what the player has switched on elsewhere is his as well: the next device that stands in is off", app->plays() && ! laptop() && app->muted && app->says().startsWith ("Laptop Audio is not connected."), now()); world.plug ({ world.laptopIn, world.laptopOut }); check ("  and his comes back with the input on", laptop() && ! app->muted, now());

        // The longest that can be said: four names, a long driver, and a recording that has ended.
        {
            restart(); world.longIn->refuses = false; const auto rates = world.monoOut->rates; app->devices.addAudioDeviceType (std::make_unique<Type> ("Windows Audio (Low Latency Mode)", true, Units { world.longIn, world.monoOut })); app->page->sync();
            app->pick (A::input, "Inputs (Rack"); app->pick (A::output, "MONITOR"); app->pick (A::rate, "48"); app->inputOn(); auto& r = app->rig->recorder; const auto f = File::getCurrentWorkingDirectory().getNonexistentChildFile ("setup-take", ".wav"); String e; r.startRecording (f, e); app->device()->play (0.2); app->page->tick(); world.monoOut->rates = { 44100.0 };
            app->pick (A::driver, "Windows Audio, low"); wait(); app->page->setSize (968, 544); const auto small = app->says(); app->page->setSize (2000, 1300); const auto large = app->says(); app->page->setSize (1368, 744); r.stopRecording(); f.deleteFile(); world.monoOut->rates = rates;
            check ("four names in one sentence: the smallest window has a shorter one, with all that matters", small.length() <= large.length() && small.contains ("Rack 18") && small.contains ("HDMI") && small.contains ("input") && small.contains ("off") && small.contains ("recording has ended") && large.contains ("Radio") && large.contains ("low latency") && large.contains ("recording has ended"), small + " / " + large);
            layout (*app, "four names"); picture (*app, "fournames", 968, 544); picture (*app, "fournames", 1368, 744); world.longIn->refuses = true; app->pick (A::driver, "Windows Audio"); wait(); check ("  back on Windows Audio", app->in() == world.rackIn && app->out() == world.monitor && ! app->muted, now());
        }

        // The right device, but it does not open.
        fresh ("Tonelink"); world.linkIn->refuses = true; app->pick (A::driver, "Windows Audio"); wait(); check ("the same interface does not open there: no other one comes on in its place", ! laptop() || app->muted, now());
        check ("  the page says so and names the way back, and nothing about a setting that stays", app->says().contains ("Tonelink One could not be opened") && app->says().contains ("ASIO") && ! app->says().contains ("previous setting"), app->says()); layout (*app, "same device refuses");
        world.linkIn->refuses = false; app->pick (A::driver, "ASIO"); wait(); check ("  the way back works", app->in() == world.linkAsio && app->guitar() == "1", now());
    }
    std::printf ("\n-- the interface goes while the driver changes\n");
    for (const bool before : { true, false })
    {
        const auto wait = [&] { for (int i = 0; i < 400 && ! app->box (A::driver).isEnabled(); ++i) { settle(); app->page->tick(); } settle(); app->page->tick(); };
        const auto now = [&] { return app->pair() + ", input " + (app->muted ? "off" : "on") + ", guitar row hears " + app->guitar() + ": " + app->says(); };
        const String which = before ? "Windows Audio has played it before" : "Windows Audio has never played it";
        app->pick (A::driver, "ASIO"); wait(); app->pick (A::input, "Tonelink"); app->inputOn(); restart(); app->inputOn();
        if (before) { app->pick (A::driver, "Windows Audio"); wait(); app->pick (A::input, "Line (Tonelink"); app->pick (A::output, "Speakers (Tonelink"); app->pick (A::driver, "ASIO"); wait(); }
        check (which + ": on ASIO", app->in() == world.linkAsio && app->guitar() == "1", now());
        app->choose (A::driver, "Windows Audio"); world.unplug ({ world.linkIn, world.linkOut, world.linkAsio }); wait();
        check ("  pulled out meanwhile: laptop audio, the input off", app->in() == world.laptopIn && app->muted && app->guitar() == "silence", now());
        check ("  the page names it", app->says().contains ("Tonelink") && app->says().contains (before ? "is not connected" : "is not available") && app->says().contains ("input off to prevent feedback"), app->says()); layout (*app, "pulled while changing"); picture (*app, before ? "pulledmeanwhile" : "pulledmeanwhile2", 968, 544);
        if (before) check ("  it stays the choice", app->saved ("audioInputDeviceName") == world.linkIn->name && app->saved ("deviceType") == "Windows Audio", app->saved ("audioInputDeviceName"));
        world.plug ({ world.linkIn, world.linkOut, world.linkAsio }); check ("  plugged in again: it plays, the input is on", app->in() == world.linkIn && app->out() == world.linkOut && ! app->muted && app->guitar() == "1" && app->says().startsWith ("Running"), now());
        app->choose (A::driver, "ASIO"); world.unplug ({ world.linkAsio }); wait(); check ("  the other way: only its ASIO driver goes", app->in() != world.linkAsio && (app->muted || ! app->plays()), now()); world.plug ({ world.linkAsio }); check ("  and comes back", app->in() == world.linkAsio && app->guitar() == "1" && ! app->muted, now());
        app->pick (A::driver, "Windows Audio"); wait(); app->choose (A::driver, "ASIO"); for (auto& u : world.asio) u->here = false; world.unplug ({}); wait(); check ("  the new driver has lost everything: the old one goes on", app->devices.getCurrentAudioDeviceType() == "Windows Audio" && app->in() == world.linkIn && app->guitar() == "1" && app->says().contains ("ASIO finds no device"), now()); for (auto& u : world.asio) u->here = true; world.plug ({});
    }
    {
        // Guitar on 5 and voice on 3 of an interface that is away when its driver is chosen.
        const auto wait = [&] { for (int i = 0; i < 400 && ! app->box (A::driver).isEnabled(); ++i) { settle(); app->page->tick(); } settle(); };
        app->pick (A::driver, "Windows Audio"); wait(); app->pick (A::input, "Inputs (Rack"); app->pick (A::output, "Outputs (Rack"); app->pick (A::instrument, "In 5"); app->pick (A::mic, "In 3"); app->pick (A::channels, "Out 3"); app->pick (A::driver, "ASIO"); wait(); app->pick (A::input, "Small");
        world.unplug ({ world.rackIn, world.rackOut }); app->pick (A::driver, "Windows Audio"); wait(); check ("the big interface is away when its driver is chosen again: said, input off", app->muted && app->says().startsWith ("Rack 18 is not connected."), app->says());
        world.plug ({ world.rackIn, world.rackOut }); check ("  plugged in: guitar 5, voice 3, out of 3 + 4", app->guitar() == "5" && app->voice() == "3" && app->comesOutOf() == "3 4", app->guitar() + " / " + app->voice() + " out of " + app->comesOutOf());
        app->pick (A::mic, "Off"); app->pick (A::instrument, "In 1"); app->pick (A::input, "Line (Tonelink"); app->pick (A::output, "MONITOR"); app->inputOn();
    }
    std::printf ("\n-- the interface goes while a recording runs\n");
    for (const bool lookedAt : { true, false })
    {
        app->pick (A::input, "Line (Tonelink"); app->pick (A::output, "Speakers (Tonelink"); app->pick (A::rate, "44.1"); app->inputOn(); auto& r = app->rig->recorder; const auto f = File::getCurrentWorkingDirectory().getNonexistentChildFile ("setup-take", ".wav"); String e; r.startRecording (f, e); app->device()->play (0.3); app->page->tick();
        if (lookedAt) { for (auto* d : Device::alive) if (d->in == world.linkIn) d->close(); world.linkIn->here = world.linkOut->here = false; for (auto* t : world.types) t->changed(); app->page->tick(); settle(); } else world.unplug ({ world.linkIn, world.linkOut });     // the page looks before and after the report arrives
        check ("a device with another sample rate stands in: the recording has ended, and the page says so", app->rateNow() == 48000.0 && ! r.recording() && app->says().contains ("Tonelink One is not connected") && app->says().contains ("input off") && app->says().contains ("The recording has ended."), app->says()); layout (*app, "pulled while recording"); picture (*app, "pulledtaped", 968, 544); f.deleteFile();
        world.plug ({ world.linkIn, world.linkOut }); check ("  plugged in again: one still learns of it", app->in() == world.linkIn && app->says().contains ("recording has ended") && app->says().contains ("Record page"), app->says());
        app->pick (A::buffer, "128"); check ("  until the next change", app->says().startsWith ("Running"), app->says()); app->pick (A::buffer, "256");
        r.startRecording (f, e); app->device()->play (0.2); app->page->tick(); r.stopRecording(); app->page->tick(); f.deleteFile(); check ("  one that the player ends himself is not mentioned", app->says().startsWith ("Running"), app->says());
        app->pick (A::rate, "48"); r.startRecording (f, e); app->device()->play (0.2); app->page->tick(); world.unplug ({ world.linkIn, world.linkOut }); check ("  the same sample rate: it goes on, and nothing else is said", r.recording() == ! app->says().contains ("recording"), String ((int) r.recording()) + ", " + app->says()); r.stopRecording(); f.deleteFile(); world.plug ({ world.linkIn, world.linkOut });
    }
    app->pick (A::output, "MONITOR");

    std::printf ("\n-- levels and switches\n");
    { app->pick (A::instrument, "In 1"); const int opened = world.linkIn->opened; double soft = 0, loud = 0; app->hears (mr::RowSource::guitarStereo, &soft); app->saves = 0;
      app->drag (A::instGain, 0.75f); const float db = app->rig->inputs().instrumentDb; app->hears (mr::RowSource::guitarStereo, &loud);
      check ("gain drags, sounds louder by as much as it says", db > 6.0f && db < 18.0f && std::abs (Decibels::gainToDecibels (loud / soft) - db) < 1.0 && std::abs (app->knob (A::instGain).getValue() - db) < 0.05, String (db, 1) + " dB, heard " + String (Decibels::gainToDecibels (loud / soft), 1));
      check ("  without opening the device again or writing the file at every step", world.linkIn->opened == opened && app->saves == 0, String (world.linkIn->opened - opened) + " times opened, " + String (app->saves) + " times written");
      app->doubleClick (A::instGain); check ("  double click: 0 dB", app->rig->inputs().instrumentDb == 0.0f); app->type (A::instGain, "-6"); check ("  typed: -6 dB", app->rig->inputs().instrumentDb == -6.0f); app->type (A::instGain, "0"); }
    app->drag (A::micGain, 0.25f); check ("microphone gain", app->rig->inputs().micDb < -6.0f && app->rig->inputs().instrumentDb == 0.0f); app->doubleClick (A::micGain); check ("  back to 0", app->rig->inputs().micDb == 0.0f);
    app->click ("Low cut 40"); check ("low cut of the instrument", app->rig->inputs().instrumentCut && app->button ("Low cut 40").getToggleState()); app->click ("Low cut 40"); check ("  off", ! app->rig->inputs().instrumentCut);
    { const bool was = app->rig->inputs().micCut; app->click ("Low cut 80"); check ("low cut of the microphone", app->rig->inputs().micCut != was); app->click ("Low cut 80"); check ("  and back", app->rig->inputs().micCut == was); }
    app->pick (A::kind, "Bass"); check ("bass", app->rig->inputs().kind == mr::SourceKind::bass); app->key (A::kind, KeyPress::downKey); check ("line", app->rig->inputs().kind == mr::SourceKind::line); app->pick (A::kind, "Guitar"); check ("guitar", app->rig->inputs().kind == mr::SourceKind::guitar && app->guitar() == "1");
    app->drag (A::level, 0.3f); check ("output level", app->globals().outputGainDb < -10.0f && std::abs (app->globals().outputGainDb - app->knob (A::level).getValue()) < 0.05); app->doubleClick (A::level); check ("  back to 0", app->globals().outputGainDb == 0.0f);
    app->rig->edit ([] (mr::Engine& e) { auto g = e.globals(); g.outputGainDb = -9.0f; e.setGlobals (g); }); app->page->tick(); check ("the level control at the top of the window moves this one", std::abs (app->knob (A::level).getValue() + 9.0) < 0.05); app->doubleClick (A::level);
    app->type (A::tuner, "442"); check ("tuner 442 Hz", app->globals().tunerReferenceHz == 442.0f); app->doubleClick (A::tuner); check ("  440 again", app->globals().tunerReferenceHz == 440.0f);
    { const auto g = app->globals(); app->click ("Limiter"); check ("limiter", app->globals().limiter != g.limiter); app->click ("Limiter"); app->click ("Keep"); check ("echoes ring out", app->globals().spillover != g.spillover && app->globals().limiter == g.limiter); app->click ("Keep"); }
    for (const float hz : { 415.0f, 400.0f }) { app->rig->edit ([hz] (mr::Engine& e) { auto g = e.globals(); g.tunerReferenceHz = hz; e.setGlobals (g); }); app->page->sync(); app->click ("Limiter"); app->click ("Limiter"); check ("a pitch of " + String (hz, 0) + " Hz set on the Live page is not changed by a switch here", app->globals().tunerReferenceHz == hz, String (app->globals().tunerReferenceHz)); } app->page->sync(); app->doubleClick (A::tuner);
    app->saves = 0; app->click ("Input on"); check ("input off: silence, and remembered", app->muted && app->guitar() == "silence" && app->saves > 0); check ("  the page says so", app->says().contains ("The input is off"), app->says()); picture (*app, "muted", 968, 544); picture (*app, "muted", 1368, 744); app->click ("Input on"); check ("  on", ! app->muted && app->guitar() == "1");
    app->muted = true; app->page->tick(); check ("  switched elsewhere: the page follows", ! app->button ("Input on").getToggleState()); app->muted = false; app->page->tick(); check ("  and its text too", app->button ("Input on").getToggleState() && ! app->says().contains ("input is off"), app->says());
    app->pick (A::instrument, "Off"); app->hears (mr::RowSource::guitarStereo); app->click ("Test sound"); if (app->plays()) { auto* d = app->device(); for (auto& h : d->heard) h.clear(); d->play (0.5); check ("test sound: a string at the left, then one at the right, and quiet", FloatVectorOperations::findMaximum (d->heard[0].data(), (int) (0.3 * d->fs)) > 0.02f && FloatVectorOperations::findMaximum (d->heard[1].data(), (int) (0.3 * d->fs)) < 0.001f && FloatVectorOperations::findMaximum (d->heard[1].data() + (int) (0.36 * d->fs), (int) (0.1 * d->fs)) > 0.02f && FloatVectorOperations::findMaximum (d->heard[0].data(), (int) d->heard[0].size()) < 0.064f); d->play (1.2); } app->pick (A::instrument, "In 1");

    std::printf ("\n-- MIDI inputs, without the menu\n");
    { const MidiDeviceInfo nobody ("Foot Controller", "a device that does not exist"); const auto said = switchMidi (app->devices, nobody); check ("a MIDI input that does not open is named", said.contains ("Foot Controller") && ! app->devices.isMidiInputDeviceEnabled (nobody.identifier), said); }

    std::printf ("\n-- meters and pictures in use\n");
    check ("the rack once more", app->pick (A::input, "Inputs (Rack") && app->in() == world.rackIn, app->pair() + ": " + app->says()); app->pick (A::instrument, "In 5"); app->pick (A::mic, "In 3"); app->drag (A::instGain, 0.62f);
    { mr::RigState s; s.rows[0].source = mr::RowSource::guitarStereo; s.rows[1].source = mr::RowSource::mic; for (int i = 0; i < 2; ++i) s.rows[(size_t) i].sink = mr::RowSink::main; app->rig->edit ([&] (mr::Engine& e) { e.load (s); }); if (app->plays()) app->device()->play (0.4, 0.4f); }
    check ("both inputs and the output show a level", app->rig->meters().input[0].load() > 0.1f && app->rig->meters().input[2].load() > 0.1f && app->rig->meters().output[0].load() > 0.1f, String (app->rig->meters().input[0].load(), 3) + ", " + String (app->rig->meters().input[2].load(), 3) + ", out " + String (app->rig->meters().output[0].load(), 3) + "; " + app->pair() + ", " + app->box (A::instrument).getText() + ", " + app->box (A::mic).getText());
    layout (*app, "in use"); picture (*app, "use", 968, 544); picture (*app, "use", 1368, 744); picture (*app, "use", 2000, 1300);

    std::printf ("\n-- the search\n");
    {
        app->page->setSize (1368, 744); Nowhere window (*app->page); settle(); auto& page = *app->page; TextEditor* field = nullptr; settings::Found* found = nullptr; for (auto* c : page.getChildren()) { if (auto* t = dynamic_cast<TextEditor*> (c)) field = t; if (auto* f = dynamic_cast<settings::Found*> (c)) found = f; }
        const auto look_ = [&] (const String& words) { field->setText (words, true); settle(); StringArray names; for (auto* e : found->shown) names.add (e->name); return names; }; const auto type = [&] (int code, int mods = 0) { window.getPeer()->handleKeyPress (KeyPress (code, ModifierKeys (mods), 0)); settle(); }; const auto focused = [&] { auto* c = Component::getCurrentlyFocusedComponent(); while (c != nullptr && c->getParentComponent() != &page) c = c->getParentComponent(); return c != nullptr ? c->getName() : String ("nobody"); };
        check ("it stands at the top of the page", field != nullptr && found != nullptr && field->isVisible() && ! found->isVisible() && field->getY() < 10);
        StringArray lost; int asked = 0; for (auto* c : page.getChildren()) if (c->isVisible() && c != field && c != found && dynamic_cast<Label*> (c) == nullptr && dynamic_cast<ClearKey*> (c) == nullptr) { ++asked; const auto name = c->getName(); if (! c->isEnabled()) continue; if (! look_ (name).contains (name) || found->shown.front()->name != name) lost.add (name); } check ("every setting of the page is found by its name, and stands first", lost.isEmpty() && asked > 20, lost.joinIntoString (", ") + " of " + String (asked));
        for (const auto& [words, name] : { std::pair ("crackle", "Buffer"), std::pair ("latency", "Buffer"), std::pair ("howl", "Input on"), std::pair ("clipping", "Limiter"), std::pair ("animation", "Motion"), std::pair ("high contrast", "Contrast"), std::pair ("asio", "Driver"), std::pair ("440", "Tuner reference"), std::pair ("spillover", "Keep echo tails"), std::pair ("\xeb\xb2\x84\xed\x8d\xbc", "Buffer"), std::pair ("\xeb\x81\x8a\xea\xb9\x80", "Buffer"), std::pair ("noise gate", "Noise gate"), std::pair ("hum", "Noise gate"), std::pair ("matching cab", "Add matching cab"), std::pair ("set list", "Pedals for the next song"), std::pair ("metronome", "Metronome"), std::pair ("midi learn", "MIDI assignments") }) { const auto n = look_ (utf8 (words)); check ("  \"" + utf8 (words) + "\" finds " + name, n.contains (name), n.joinIntoString (", ")); }
        { const auto n = look_ ("count-in"); check ("  \"count-in\" finds both of them, and says where they are", n.contains ("Count-in for loops") && n.contains ("Count-in for songs") && found->shown[0]->where.isNotEmpty(), n.joinIntoString (", ")); picture (*app, "search", 1368, 744); picture (*app, "search", 968, 544); } look_ ("zzzz"); picture (*app, "search-nothing", 968, 544); check ("nothing found: it is said", found->isVisible() && found->shown.empty());
        field->grabKeyboardFocus(); look_ ("crackle"); type (KeyPress::returnKey); check ("Return goes there: the list is gone, and the buffer has the keys", ! found->isVisible() && field->isEmpty() && focused() == "Buffer", focused()); page.tick(); picture (*app, "search-found", 1368, 744);
        field->grabKeyboardFocus(); look_ ("input"); const auto second = found->shown.size() > 1 ? found->shown[1]->name : String(); type (KeyPress::downKey); type (KeyPress::returnKey); check ("arrow down and Return: the second one", focused() == second, focused() + ", " + second); field->grabKeyboardFocus(); look_ ("gain"); type (KeyPress::escapeKey); check ("Esc: the page as it was", ! found->isVisible() && field->isEmpty());
        look_ ("motion"); found->take(); settle(); auto& motion = *dynamic_cast<ComboBox*> (Component::getCurrentlyFocusedComponent()); motion.setSelectedId (2); settle(); check ("less motion, whatever the system says", light::calm && theme::still && comfort::stillness == comfort::Wish::on); motion.setSelectedId (1); settle(); check ("  and as the system has it", comfort::stillness == comfort::Wish::system && light::calm == comfort::system().stillness);
        auto& contrast = *dynamic_cast<ComboBox*> ([&]() -> Component* { for (auto* c : page.getChildren()) if (c->getName() == "Contrast") return c; return nullptr; }()); contrast.setSelectedId (2); settle(); check ("high contrast", theme::contrast); picture (*app, "contrast", 1368, 744); contrast.setSelectedId (1); settle();
    }

    std::printf ("\n-- the sound breaks up\n");
    {
        app->pick (A::buffer, "256"); Toast* toast = nullptr; for (auto* c : app->editor->getChildren()) if (auto* t = dynamic_cast<Toast*> (c)) toast = t; const int was = app->blockNow(), before = app->saves; const auto pass = [&] (double seconds) { for (const auto end = Time::getMillisecondCounterHiRes() + seconds * 1000.0; Time::getMillisecondCounterHiRes() < end;) { if (auto* d = app->device()) d->play ((double) d->block / d->fs); settle(); } }; const auto broke = [&] { return toast->text().contains ("broke up"); };
        pass (1.5); check ("as long as the sound is ready in time nothing is said", was == 256 && ! broke(), toast->text()); app->slow = 9; pass (4.0); app->slow = 0; check ("blocks that take longer than they last: said, with the next step", broke() && toast->text().contains ("512"), toast->text() + " " + String (app->devices.getXRunCount())); toast->act(); settle(); check ("  the button raises the buffer, and it is kept", app->blockNow() == 512 && app->saves > before && app->saved ("audioDeviceBufferSize") == "512", String (app->blockNow())); app->pick (A::buffer, "256"); app->page->sync();
    }

    std::printf ("\n-- the keyboard\n");
    {
        app->page->setSize (1368, 744); Nowhere window (*app->page); settle(); auto& page = *app->page; const auto focused = [&] { auto* c = Component::getCurrentlyFocusedComponent(); while (c != nullptr && c->getParentComponent() != &page) c = c->getParentComponent(); return c; };
        app->box (A::driver).grabKeyboardFocus(); check ("the first list has the keys", focused() == &app->box (A::driver)); 
        StringArray order, bare, wrong, odd; int card = 0; Component* before = nullptr;
        for (int i = 0; i < 40; ++i)
        {
            auto* const c = focused(); auto* const inner = Component::getCurrentlyFocusedComponent(); if (c == nullptr) break; order.add (c->getName());
            const int now = c->getBounds().getCentreX() * 3 / page.getWidth(); const bool head = c->getY() < app->box (A::driver).getY() - 60; if (head) {} else if (now < card || (before != nullptr && now == card && c->getY() < before->getY() - 6)) wrong.add (c->getName()); if (! head) { card = now; before = c; }
            const auto part = c->getBounds().expanded (6).getIntersection (page.getLocalBounds()); const auto with = look (page, part), own = look (*c, c->getLocalBounds()); if (c == &app->box (A::driver)) closeUp (page, "focus-list", { 0, 30, 400, 90 }, 3.0f); if (c->getName() == "Limiter") closeUp (page, "focus-switch", c->getBounds().expanded (12), 3.0f); if (c->getName() == "Input on") closeUp (page, "focus-input", c->getBounds().expanded (12), 3.0f);
            inner->moveKeyboardFocusToSibling (true); settle(); if (focused() == c) break;
            if (differ (with, look (page, part)) == 0) bare.add (c->getName()); if (dynamic_cast<ComboBox*> (c) != nullptr && beyond (own, look (*c, c->getLocalBounds())) > 0) odd.add (c->getName());
            if (focused() == &app->box (A::driver)) break;
        }
        const int expected = 32 - (app->button ("Driver panel").isEnabled() ? 0 : 1);
        check ("the Tab key reaches everything and walks one card after the other, downwards", order.size() == expected && order[0] == "Driver" && wrong.isEmpty(), order.joinIntoString (", ") + ". Out of order: " + wrong.joinIntoString (", "));
        check ("  one sees where the keys are", bare.isEmpty(), "No difference: " + bare.joinIntoString (", "));
        check ("  and a list keeps its shape", odd.isEmpty(), "Another shape: " + odd.joinIntoString (", "));
        // JUCE gives the focus back to the list after its menu. With the mouse, nothing must stay behind.
        auto& b = app->box (A::rate); app->button ("Limiter").grabKeyboardFocus(); settle(); const auto calm = look (b, b.getLocalBounds()); const auto at = b.getLocalBounds().toFloat().getCentre();
        b.mouseDown ({ Desktop::getInstance().getMainMouseSource(), at, ModifierKeys (ModifierKeys::rightButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &b, &b, Time::getCurrentTime(), at, Time::getCurrentTime(), 1, false });     // the right button opens no menu
        b.grabKeyboardFocus(); settle(); check ("chosen with the mouse: no ring stays around the list", focused() == &b && differ (calm, look (b, b.getLocalBounds())) == 0); b.moveKeyboardFocusToSibling (true); settle(); auto* c = focused(); const auto with = look (*c, c->getLocalBounds()); c->moveKeyboardFocusToSibling (true); settle(); check ("  the Tab key brings it back", differ (with, look (*c, c->getLocalBounds())) > 0);

        // A driver takes a second and a half, and meanwhile its list is locked. The keys must come back.
        const auto name = [&] { auto* x = focused(); return x != nullptr ? x->getName() : String ("nobody"); }; const auto type = [&] (int code) { window.getPeer()->handleKeyPress (KeyPress (code)); settle(); };
        const auto wait = [&] { for (int i = 0; i < 400 && ! app->box (A::driver).isEnabled(); ++i) { settle(); page.tick(); } settle(); Thread::sleep (120); settle(); page.tick(); };
        app->pick (A::driver, "Windows Audio"); wait(); app->box (A::kind).grabKeyboardFocus(); Component::getCurrentlyFocusedComponent()->moveKeyboardFocusToSibling (true); app->box (A::driver).grabKeyboardFocus(); settle(); const auto place = app->box (A::driver).getBounds(); const auto ring = look (page, place.withTrimmedLeft (place.getWidth() - 30).expanded (0, 2));
        type (KeyPress::downKey); wait(); check ("arrow down on the driver list: ASIO, and the list still has the keys", app->devices.getCurrentAudioDeviceType() == "ASIO" && name() == "Driver", app->devices.getCurrentAudioDeviceType() + ", the keys are with " + name());
        check ("  one sees it", differ (ring, look (page, place.withTrimmedLeft (place.getWidth() - 30).expanded (0, 2))) == 0);
        type (KeyPress::upKey); wait(); check ("  arrow up: Windows Audio again", app->devices.getCurrentAudioDeviceType() == "Windows Audio" && name() == "Driver", app->devices.getCurrentAudioDeviceType() + ", " + name());
        type (KeyPress::tabKey); check ("  Tab goes on to the next one", name() == "Input device", name());
        app->box (A::driver).grabKeyboardFocus(); type (KeyPress::downKey); app->button ("Limiter").grabKeyboardFocus(); wait(); check ("  gone on to something else meanwhile: the keys stay there", name() == "Limiter", name());
        app->pick (A::input, "Tonelink"); const int opened = world.linkAsio->panels; app->button ("Driver panel").grabKeyboardFocus(); type (KeyPress::returnKey); wait(); check ("Return on Driver panel: it opens, and the button keeps the keys", world.linkAsio->panels == opened + 1 && name() == "Driver panel", String (world.linkAsio->panels - opened) + " times opened, the keys are with " + name());
        world.linkAsio->meanwhile = [&] { world.linkAsio->panel = false; }; type (KeyPress::returnKey); wait(); world.linkAsio->meanwhile = {}; check ("  a button that cannot be used any more hands them to the driver list", ! app->button ("Driver panel").isEnabled() && name() == "Driver", name()); world.linkAsio->panel = true;
        app->box (A::driver).grabKeyboardFocus(); type (KeyPress::upKey); wait();
    }

    std::printf ("\n-- the first start\n");
    {
        using What = int; constexpr What guitar = 0, bass = 1, voice = 2, keys = 3; std::unique_ptr<Panel> page; bool asked = false; auto settings_ = std::make_unique<PropertySet>();
        const auto kids = [&] (auto* like) { using T = std::remove_pointer_t<decltype (like)>; std::vector<T*> v; for (auto* c : page->getChildren()) if (auto* t = dynamic_cast<T*> (c); t != nullptr && c->isVisible()) v.push_back (t); return v; };
        const auto list = [&] (const char* title) -> ComboBox& { for (auto* c : page->getChildren()) if (auto* b = dynamic_cast<ComboBox*> (c); b != nullptr && b->getTitle() == title) return *b; std::exit (3); }; const auto in = [&]() -> ComboBox& { return list ("Input device"); }; const auto out = [&]() -> ComboBox& { return list ("Output device"); };
        const auto button = [&] (const String& name) -> Button* { for (auto* b : kids ((Button*) nullptr)) if (b->getButtonText() == name) return b; return nullptr; }; const auto socket = [&] { for (auto* b : kids ((Button*) nullptr)) if (b->getButtonText().startsWith ("In ") && b->getToggleState()) return b->getButtonText(); return String ("none"); };
        const auto pick = [&] (What w) { kids ((theme::Segments*) nullptr).front()->onPick (w); settle(); }; const auto says = [&] { page->tick(); return page->getDescription(); };
        // In real time: the page counts seconds of playing.
        const auto pass = [&] (double seconds, float level = 0.0f, int cable = -1) { Device::cable = cable; for (const auto end = Time::getMillisecondCounterHiRes() + seconds * 1000.0; Time::getMillisecondCounterHiRes() < end;) { if (auto* d = app->device()) d->play ((double) d->block / d->fs, level); settle(); page->tick(); } Device::cable = -1; };
        const auto ready = [&] { for (int i = 0; i < 60 && (! in().isEnabled() || says().startsWith ("Connecting")); ++i) pass (0.1); pass (0.1); }; const auto take = [&] (ComboBox& b, const String& name) { for (int i = 0; i < b.getNumItems(); ++i) if (b.getItemText (i).startsWith (name)) { b.setSelectedId (b.getItemId (i)); settle(); ready(); return true; } return false; };
        const auto begin = [&] (bool first = true) { page = nullptr; app = nullptr; if (first) { settings_ = std::make_unique<PropertySet>(); settings_->setValue ("shouldMuteInput", true); } app = std::make_unique<App> (world, *settings_); asked = ! first; standaloneApp().firstRun = [&] { return ! asked; }; standaloneApp().welcomed = [&] { asked = true; }; page = makeWelcomePanel (*app->editor); page->setSize (1440, 860); page->open(); settle(); ready(); };
        const auto now = [&] { return app->pair() + ", " + app->devices.getCurrentAudioDeviceType() + ", " + socket() + ", " + (app->muted ? "off" : "on") + ": " + says(); };

        world.plug ({ world.linkIn, world.linkOut, world.rackIn, world.rackOut }); begin();
        check ("it shows what runs, with the input still off", in().getText() == world.laptopIn->name && out().getText() == world.laptopOut->name && app->muted, now()); check ("  a guitar has no business in the microphone of the computer", says().contains ("the microphone of the computer") && says().contains ("interface"), says());
        { StringArray names; for (int i = 1; i < in().getNumItems(); ++i) names.add (in().getItemText (i)); check ("ASIO stands first, and what is built in last", names[0].contains ("ASIO") && names[3].contains ("ASIO") && ! names[4].contains ("ASIO") && names[names.size() - 1].startsWith ("Microphone Array") && names[names.size() - 2].startsWith ("Microphone Array") && names.indexOf (world.linkIn->name) < names.indexOf (world.laptopIn->name), names.joinIntoString (", ")); }
        check ("an interface with many inputs opens, and shows eight of them", take (in(), "Inputs (Rack 18)") && app->in() == world.rackIn && button ("In 8") != nullptr && button ("In 9") == nullptr, now()); button ("In 3")->onClick(); settle(); check ("  its third input, chosen by hand", socket() == "In 3", now()); pass (1.2, 0.2f, 0); check ("  stays chosen, and the page says where something comes in", socket() == "In 3" && says() == "Nothing at In 3, but something at In 1", now());
        take (in(), "Inputs (Rack 18)"); page->setVisible (false); page = nullptr; begin(); take (in(), "Inputs (Rack 18)"); check ("the cable is in the second one: until something is played nobody claims anything", socket() == "In 1" && says() == "Play a string", now()); pass (1.0, 0.1f, 1); check ("  it finds the socket by itself", socket() == "In 2" && says().startsWith ("We hear you on In 2"), now()); check ("  all the time the input is off", app->muted);
        pass (3.4, 0.1f, 1); check ("  and sets the level: the hardest note belongs at -12 dB", says().startsWith ("Level set") && std::abs (app->rig->inputs().instrumentDb - 8.0f) < 0.3f, String (app->rig->inputs().instrumentDb, 2) + ", " + now()); pass (0.3, 0.2f, 1); check ("  a harder one later takes it down again", std::abs (app->rig->inputs().instrumentDb - 2.0f) < 0.3f, String (app->rig->inputs().instrumentDb, 2)); pass (0.3, 0.99f, 1); check ("  too much for the interface: it says which knob", says().startsWith ("Too loud at the interface"), says());
        check ("a driver of its own is input and output at once", take (in(), "Tonelink USB ASIO") && app->devices.getCurrentAudioDeviceType() == "ASIO" && app->plays() && out().getText().startsWith ("Tonelink USB ASIO"), now());
        take (in(), "Absent ASIO"); check ("one that refuses does no harm: what ran before runs again, and it is said", app->in() == world.linkAsio && app->plays() && says().contains ("Absent ASIO could not be opened"), now());
        { pick (bass); auto s = kids ((Button*) nullptr); Button* warm = nullptr; for (auto* x : s) if (x->getButtonText() == "Warm") warm = x; pass (0.3, 0.1f); warm->onClick(); settle(); }
        check ("a press on a sound: the bass preset, the input is on, and it is not asked again", ! page->isVisible() && ! app->muted && asked && app->editor->state.name == "Round Low" && app->rig->inputs().kind == mr::SourceKind::bass, ui::text (app->editor->state.name)); check ("  the presets are open beside it", app->editor->showsPresets()); check ("  and the bass is heard", app->guitar() != "silence", app->guitar());

        // Every sound there is, for all four.
        begin(); { StringArray lost; int n = 0; const auto all = starterRigs (app->rig->registry()); for (const What w : { guitar, bass, voice, keys }) { pick (w); for (auto* b : kids ((Button*) nullptr)) if (auto* s = dynamic_cast<SettableTooltipClient*> (b); s != nullptr && s->getTooltip().contains ("Plays the preset ")) { ++n; const auto name = s->getTooltip().fromFirstOccurrenceOf ("Plays the preset ", false, false).toStdString(); if (std::none_of (all.begin(), all.end(), [&] (auto& r) { return r.name == name; })) lost.add (name); } } check ("sixteen sounds to begin with, and all of them exist", n == 16 && lost.isEmpty(), String (n) + ", missing " + lost.joinIntoString (", ")); }
        pick (voice); check ("a voice may use the microphone of the computer", says() == "Say something", says()); pass (0.8, 0.05f); check ("  and is heard", says().startsWith ("We hear you"), says()); page->keyPressed (KeyPress (KeyPress::returnKey)); settle(); check ("Return takes the first sound: a voice goes to the microphone", app->rig->inputs().mic == 0 && app->rig->inputs().instrument < 0 && app->editor->state.name == "Close Voice" && ! app->muted, now());
        begin(); pick (keys); check ("keys: no socket, but a keyboard", ! in().isVisible() && list ("Keyboard").isVisible() && socket() == "none", says()); page->keyPressed (KeyPress (KeyPress::returnKey)); settle(); check ("  the sound, the keys on the screen, and no microphone beside them", app->editor->state.name == "Soft Tines, Slow Pan" && app->rig->inputs().instrument < 0 && app->rig->inputs().mic < 0 && app->editor->plays(), app->editor->state.name.c_str());

        // The interface is plugged in while the page is open.
        world.unplug ({ world.linkIn, world.linkOut, world.linkAsio }); begin(); world.plug ({ world.linkIn, world.linkOut, world.linkAsio }); pass (0.8); ready(); check ("an interface that comes later is chosen by itself, with its own driver", app->in() == world.linkAsio && says().contains ("found. Play a string") && app->muted, now());
        world.unplug ({ world.linkIn, world.linkOut, world.linkAsio }); begin(); world.linkAsio->refuses = true; world.plug ({ world.linkIn, world.linkOut, world.linkAsio }); pass (0.8); ready(); check ("  when that does not open, the one of Windows does", app->in() == world.linkIn && app->out() == world.linkOut && says().startsWith ("Tonelink One found"), now()); world.linkAsio->refuses = false;
        world.unplug ({ world.linkIn, world.linkOut, world.linkAsio, world.rackIn, world.rackOut }); begin(); world.plug ({ world.linkIn, world.rackIn, world.linkOut, world.rackOut, world.linkAsio }); pass (0.8); ready(); check ("  two at once are left to the player", app->in() == world.laptopIn, now());
        // It is there already, and Windows plays it: it gets the driver that was made for it.
        world.unplug ({ world.laptopIn, world.laptopOut, world.monitor, world.koreanIn, world.koreanOut }); begin(); check ("the interface is what the computer plays anyway: its own driver", app->in() == world.linkAsio && says() == "Play a string", now()); world.linkAsio->refuses = true; begin(); check ("  one that does not open is not even mentioned", app->in() == world.linkIn && app->plays() && says() == "Play a string", now()); world.linkAsio->refuses = false; standaloneApp().brokeOff = 0; world.plug ({ world.laptopIn, world.laptopOut, world.monitor, world.koreanIn, world.koreanOut });

        // From string to ear.
        world.rackIn->sizes = { 64, 256, 1024 }; world.rackIn->preferred = 1024; begin(); take (in(), "Inputs (Rack 18)"); auto* faster = button ("Make it faster"); check ("a long way to the ear: it offers to make it shorter", faster != nullptr && app->blockNow() == 1024, now()); if (faster != nullptr) { faster->onClick(); settle(); ready(); check ("  first the driver of its own", app->in() == world.rackAsio && app->blockNow() == 256, now()); } take (in(), "Inputs (Rack 18)"); world.rackAsio->refuses = true; if (auto* f = button ("Make it faster")) { f->onClick(); settle(); ready(); } check ("  that one refuses: what ran runs on", app->in() == world.rackIn, now()); if (auto* f = button ("Make it faster")) { f->onClick(); settle(); } check ("  then a smaller buffer, and after that nothing more is offered", app->blockNow() == 256 && button ("Make it faster") == nullptr, String (app->blockNow())); world.rackAsio->refuses = false; world.rackIn->sizes = { 64, 128, 256, 512 }; world.rackIn->preferred = 256;

        // From the settings: devices, sockets and what is played, and nothing else.
        take (in(), "Inputs (Rack 18)"); page->keyPressed (KeyPress (KeyPress::escapeKey)); settle(); check ("Esc and Skip leave the input off", ! page->isVisible() && app->muted && asked); app->muted = false;
        app->editor->startWith ("Heavy Steps"); { auto c = app->rig->inputs(); c.instrument = 0; c.mic = 1; c.instrumentDb = 3.0f; c.micGate.on = true; app->rig->setInputs (c); } const auto before = app->rig->inputs(); const auto rig = app->editor->state; const auto number = app->rig->edit ([] (mr::Engine& e) { return e.revision(); });
        page->open(); settle(); ready(); check ("from the settings: Done instead of the sounds, and the rig is silent meanwhile", button ("Done") != nullptr && button ("Clean") == nullptr && button ("Skip") == nullptr && app->muted, now()); pass (4.6, 0.2f, 4); check ("  it finds the socket here as well", socket() == "In 5" && says() == "We hear you on In 5", now()); button ("Done")->onClick(); settle();
        const bool same = app->rig->edit ([&] (mr::Engine& e) { return e.state().name == rig.name && e.revision() == number; }); check ("  Done: the rig is untouched", same && app->editor->state.name == rig.name);
        { const auto c = app->rig->inputs(); check ("  the instrument has another socket", ! page->isVisible() && ! app->muted && app->device()->activeIn[4] && app->device()->activeIn[1] && app->device()->activeIn.countNumberOfSetBits() == 2); check ("  the microphone, the levels and the gates are what they were", c.mic == 0 && c.instrument == 1 && c.instrumentDb == before.instrumentDb && c.micGate.on && c.instrumentGate.on == before.instrumentGate.on, String (c.mic) + " " + String (c.instrument)); check ("  guitar 5, voice 2", app->guitar() == "5" && app->voice() == "2", app->guitar() + " / " + app->voice()); }
        page = nullptr; app = nullptr;
    }
    std::printf ("\n-- inside a DAW\n");
    app = nullptr;
    {
        std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter())); p->setPlayConfigDetails (2, 2, 48000.0, 256); p->prepareToPlay (48000.0, 256); RigEditor editor (*p); auto page = ::makeSetupPanel (editor); page->setVisible (true); page->setSize (968, 544); page->sync();
        StringArray shown; ToggleButton* follow = nullptr; std::vector<ComboBox*> boxes; for (auto* c : page->getChildren()) { if (c->isVisible()) shown.add (c->getName()); if (auto* t = dynamic_cast<ToggleButton*> (c); t != nullptr && t->getButtonText().startsWith ("Follow")) follow = t; if (auto* b = dynamic_cast<ComboBox*> (c)) boxes.push_back (b); }
        check ("no device settings", ! boxes[0]->isVisible() && ! boxes[1]->isVisible() && ! boxes[8]->isVisible() && follow != nullptr && follow->isVisible(), shown.joinIntoString (", "));
        const bool was = p->followsHost(); App::press (*follow); check ("follow the DAW's tempo", p->followsHost() != was); App::press (*follow); check ("  and back", p->followsHost() == was);
        layout (*page, "in a DAW"); picture (*page, "daw", 968, 544); picture (*page, "daw", 1368, 744); picture (*page, "daw", 2000, 1300);
        check ("starts with the stereo track", boxes[5]->getText().startsWith ("In 1 + 2")); boxes[5]->setSelectedId (3); settle(); boxes[7]->setSelectedId (2); settle(); check ("right channel as instrument, left as microphone", p->inputs().instrument == 1 && ! p->inputs().stereo && p->inputs().mic == 0 && boxes[5]->getText() == "In 2" && boxes[7]->getText() == "In 1");
    }
    {
        std::unique_ptr<RigProcessor> p (dynamic_cast<RigProcessor*> (createPluginFilter())); const auto track = [&] (int ins) { AudioProcessor::BusesLayout l; l.inputBuses.add (AudioChannelSet::canonicalChannelSet (ins)); l.outputBuses.add (AudioChannelSet::stereo()); p->releaseResources(); const bool ok = p->setBusesLayout (l); p->setRateAndBufferSizeDetails (48000.0, 256); p->prepareToPlay (48000.0, 256); return ok; };
        const bool set = track (1); RigEditor editor (*p); auto page = ::makeSetupPanel (editor); page->setVisible (true); page->setSize (968, 544); page->sync(); std::vector<ComboBox*> boxes; String says; const auto look = [&] { boxes.clear(); for (auto* c : page->getChildren()) { if (auto* b = dynamic_cast<ComboBox*> (c)) boxes.push_back (b); if (auto* l = dynamic_cast<Label*> (c)) says = l->getText(); } }; look();
        const auto items = [&] (int b) { StringArray t; for (int i = 0; i < boxes[(size_t) b]->getNumItems(); ++i) t.add (boxes[(size_t) b]->getItemText (i)); return t.joinIntoString (", "); };
        check ("a mono track has one input, and only that is offered", set && items (5) == "Off, In 1" && items (7) == "Off, In 1" && boxes[5]->getText() == "In 1" && says.contains ("mono"), items (5) + " / " + items (7) + ", shown " + boxes[5]->getText()); layout (*page, "a mono track"); picture (*page, "mono", 968, 544);
        mr::RigState s; s.rows[0].source = mr::RowSource::guitarStereo; s.rows[0].sink = mr::RowSink::main; p->edit ([&] (mr::Engine& e) { e.load (s); });
        const auto peak = [&] { AudioBuffer<float> a (2, 256); MidiBuffer m; float top = 0; double t = 0; for (int k = 0; k < 300; ++k) { a.clear(); for (int i = 0; i < 256; ++i) a.setSample (0, i, 0.2f * (float) std::sin (t += 0.05)); p->processBlock (a, m); if (k > 200) top = jmax (top, a.getMagnitude (0, 256)); } return top; };
        check ("  it is heard", peak() > 0.1f); boxes[5]->setSelectedId (1); settle(); check ("  off is silent", peak() < 0.001f); boxes[5]->setSelectedId (2); settle(); check ("  every choice but Off can be heard", peak() > 0.1f && boxes[5]->getText() == "In 1");
        track (2); page->tick(); look(); check ("  the DAW makes the track stereo: both inputs, without opening the page again", items (5) == "Off, In 1, In 2, In 1 + 2" && ! says.contains ("mono"), items (5));
    }
    std::printf ("\n%d checks, %d failed\n", total, failed); return failed != 0;
}
