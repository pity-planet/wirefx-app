// Works the recorder page with a mouse that is not there, the way a player does, and compares
// what happens with the recorder of the rig and with the sound that comes out. All files go into
// a folder of its own that is removed at the end:  RecorderPanelTest [folder for pictures] [part]
// Part 1 is the page by itself, part 2 what happens in the window around it, with long files and
// with many recordings; 0 or nothing runs both.
#include "OwnDocuments.h"
#include "../../Source/plugin/PluginEditor.h"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <new>
#include <thread>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
#if JUCE_WINDOWS
extern "C" { __declspec (dllimport) void* __stdcall CreateFileW (const wchar_t*, unsigned long, unsigned long, void*, unsigned long, unsigned long, void*); __declspec (dllimport) int __stdcall LockFile (void*, unsigned long, unsigned long, unsigned long, unsigned long); __declspec (dllimport) int __stdcall CloseHandle (void*); }
#endif
using namespace juce;

namespace
{
int total = 0, failed = 0;
void check (const String& name, bool ok, std::function<String()> say = {}) { const auto detail = say ? say() : String(); ++total; failed += ! ok; std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", name.toRawUTF8(), detail.isEmpty() ? "" : "   ", detail.toRawUTF8()); std::fflush (stdout); }

constexpr double kRate = 48000.0; constexpr int kBlock = 256;
const char* const kTone =       // 0.6 s of 440 Hz as MP3, 44.1 kHz mono: JUCE reads this format but does not write it
    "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"
;

// The page and the rig live on the message thread, the test on another one: like this the message
// loop runs as in the app, and the test can measure whether it ever stands still.
template <typename Fn> auto on (Fn&& fn) { if constexpr (std::is_void_v<decltype (fn())>) MessageManager::callSync ([&fn] { fn(); }); else return *MessageManager::callSync ([&fn] { return fn(); }); }
template <typename Fn> bool until (Fn&& fn, int ms = 8000) { const auto end = Time::getMillisecondCounter() + (uint32) ms; do { if (on (fn)) return true; Thread::sleep (5); } while (Time::getMillisecondCounter() < end); return on (fn); }

// Writes down every text that is drawn.
struct Reader final : LowLevelGraphicsSoftwareRenderer
{
    explicit Reader (const Image& i) : LowLevelGraphicsSoftwareRenderer (i) {}
    void drawGlyphs (Span<const uint16_t> glyphs, Span<const Point<float>> at, const AffineTransform& t) override
    {
        static std::map<Typeface*, std::map<int, juce_wchar>> books; auto face = getFont().getTypefacePtr(); auto& b = books[face.get()]; if (b.empty()) for (juce_wchar c = 32; c < 0x2100; ++c) if (const auto g = face->getNominalGlyphForCodepoint (c)) b.emplace ((int) *g, c);
        String s; for (const auto g : glyphs) { const auto i = b.find ((int) g); s << (i != b.end() ? String::charToString (i->second) : String ("?")); } texts.add (s); LowLevelGraphicsSoftwareRenderer::drawGlyphs (glyphs, at, t);
    }
    StringArray texts;
};
Image drawn (Component& c) { Image im (Image::RGB, c.getWidth(), c.getHeight(), true); Graphics g (im); g.fillAll (theme::panel); c.paintEntireComponent (g, true); return im; }
StringArray words (Component& c, Rectangle<int> in = {}) { Image im (Image::RGB, c.getWidth(), c.getHeight(), true); Reader r (im); { Graphics g (r); if (! in.isEmpty()) g.reduceClipRegion (in); c.paintEntireComponent (g, true); } return r.texts; }
bool says (const StringArray& all, const String& what) { for (const auto& s : all) if (s.contains (what)) return true; return false; }

struct Bench : private Timer
{
    std::unique_ptr<RigProcessor> p; std::unique_ptr<RigEditor> editor; std::unique_ptr<Panel> own; Panel* panel = nullptr; File takes;        // panel: the half "Quick" of a page of its own, or of the page in the window
    double last = 0.0, worst = 0.0; int beat = 0;

    Bench (const File& folder, RigProcessor* rig = nullptr) : takes (folder)
    {
        p.reset (rig != nullptr ? rig : dynamic_cast<RigProcessor*> (createPluginFilter())); p->setPlayConfigDetails (2, 2, kRate, kBlock); p->prepareToPlay (kRate, kBlock); p->loadStarter (0);
        editor = std::make_unique<RigEditor> (*p); editor->setSize (1280, 800); open (1232, 696); startTimer (5);
    }
    ~Bench() override { stopTimer(); close(); editor.reset(); p.reset(); }
    void close() { panel = nullptr; own.reset(); }
    // The page holds the recorder, the studio and the search for a tone. The first of them is meant here, and it alone looks for the folder of a test.
    static Panel& quick (Component& page) { for (auto* c : page.getChildren()) if (auto* q = dynamic_cast<Panel*> (c)) return *q; std::printf ("the page Record has changed\n"); std::exit (1); }
    void open (int w, int h) { close(); own = makeRecorderPanel (*editor); panel = &quick (*own); panel->getProperties().set ("recordings", takes.getFullPathName()); own->setSize (w, h); own->setVisible (true); own->sync(); }
    void timerCallback() override { const double now = Time::getMillisecondCounterHiRes(); if (last > 0.0) worst = jmax (worst, now - last); last = now; if (++beat % 6 == 0 && own != nullptr) own->tick(); }
    // The window as the app shows it, and its places.
    void window (int w, int h) { close(); editor->setSize (w, h); panel = nullptr;
        // Of all the panels of the window it is the one with a tape machine in it.
        for (auto* c : editor->getChildren()) if (dynamic_cast<Panel*> (c) != nullptr) for (auto* inside : c->getChildren()) if (auto* q = dynamic_cast<Panel*> (inside); q != nullptr && panel == nullptr) { std::vector<Button*> keys; all (*q, keys); for (auto* k : keys) if (k->getTitle().startsWith ("Play or pause")) panel = q; }
        if (panel == nullptr) { std::printf ("the page Record has changed\n"); std::exit (1); } panel->getProperties().set ("recordings", takes.getFullPathName()); }
    // The window is closed and opened again, while the rig goes on.
    void shut() { close(); editor.reset(); }
    void again (int w, int h) { editor = std::make_unique<RigEditor> (*p); window (w, h); }
    void tab (int place) { editor->showTab (place); }
    void rate (double hz) { p->setRateAndBufferSizeDetails (hz, kBlock); p->prepareToPlay (hz, kBlock); }

    // --- finding things
    std::vector<String> list() { std::vector<String> r; auto v = all<Button>(); std::stable_sort (v.begin(), v.end(), [this] (Button* a, Button* b) { return middle (a).y < middle (b).y; }); for (auto* b : v) if (b->getTitle().startsWith ("Load: ")) r.push_back (b->getParentComponent()->getTitle()); return r; }
    template <typename T> void all (Component& in, std::vector<T*>& r) { for (auto* c : in.getChildren()) { if (auto* t = dynamic_cast<T*> (c)) r.push_back (t); all (*c, r); } }
    template <typename T> std::vector<T*> all() { std::vector<T*> r; all (*panel, r); return r; }
    Button* button (const String& start, int nth = 0) { auto v = all<Button>(); std::stable_sort (v.begin(), v.end(), [this] (Button* a, Button* b) { return middle (a).y < middle (b).y; }); for (auto* b : v) if ((b->getButtonText().isNotEmpty() ? b->getButtonText() : b->getTitle()).startsWith (start) && nth-- == 0) return b; return nullptr; }
    int count (const String& start) { int n = 0; while (button (start, n) != nullptr) ++n; return n; }
    Point<float> middle (Component* c) { return panel->getLocalPoint (c, c->getLocalBounds().toFloat().getCentre()); }
    String said() { return panel->getDescription(); }
    String asked() { const auto a = panel->getProperties()["asked"].toString(); panel->getProperties().remove ("asked"); return a; }
    // Where the wave of the file is: between the buttons around it.
    Rectangle<float> wave() { using namespace theme; const auto c = button ("Choose")->getBounds().toFloat(), k = button ("Play or pause")->getBounds().toFloat(); return Rectangle<float>::leftTopRightBottom (2.0f * k.getCentreX() - c.getRight(), c.getCentreY() + 16.0f + (float) (space::xl + 24 + space::m), c.getRight(), k.getY() - (float) space::xl); }
    // The clock is made of dots: the same number drawn beside it says whether it shows that.
    bool clock (const String& n) { using namespace theme; Image is (Image::RGB, panel->getWidth(), panel->getHeight(), true), wanted (Image::RGB, 220, 64, true); { Graphics g (is); g.fillAll (theme::panel); panel->paintEntireComponent (g, true); } { Graphics g (wanted); g.fillAll (theme::panel); light::dots (g, n, { 0.0f, 10.0f, 220.0f, 44.0f }, theme::ink); } const int x0 = 104 + space::xl, y0 = 32 + space::xl; int lit = 0, other = 0; for (int y = 0; y < 64; ++y) for (int x = 0; x < 220; ++x) { const float a = is.getPixelAt (x0 + x, y0 + y).getBrightness(), b = wanted.getPixelAt (x, y).getBrightness(); lit += b > 0.5f; other += std::abs (a - b) > 0.2f; } return lit > 40 && other == 0; }
    void look() { if (own != nullptr) own->tick(); else panel->tick(); }

    // --- the hand: an event goes to whatever lies under the pointer
    Component* held = nullptr; Point<float> from; bool moved = false;
    MouseEvent event (Component* c, Point<float> at, int buttons, int clicks = 1) { return { Desktop::getInstance().getMainMouseSource(), c->getLocalPoint (panel, at), ModifierKeys (buttons), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, Time::getCurrentTime(), c->getLocalPoint (panel, from), Time::getCurrentTime(), clicks, moved }; }
    void press (Point<float> at) { held = panel->getComponentAt (at); if (held == nullptr) return; from = at; moved = false; held->mouseEnter (event (held, at, 0)); held->mouseMove (event (held, at, 0)); held->mouseDown (event (held, at, ModifierKeys::leftButtonModifier)); }
    void drag (Point<float> at)  { if (held == nullptr) return; moved = true; const auto a = from; for (int i = 1; i <= 8; ++i) held->mouseDrag (event (held, a + (at - a) * ((float) i / 8.0f), ModifierKeys::leftButtonModifier)); }
    void release (Point<float> at) { if (auto* c = std::exchange (held, nullptr)) { Component::SafePointer<Component> safe (c); c->mouseUp (event (c, at, ModifierKeys::leftButtonModifier)); if (safe != nullptr) c->mouseExit (event (c, at, 0)); } }
    void click (Point<float> at) { press (at); release (at); }
    void enter (const String& name) { static_cast<Component*> (button (name))->keyPressed (KeyPress (KeyPress::returnKey)); }
    // What can be done with a recording is shown once its line has been chosen.
    bool click (const String& name, int nth = 0) { auto* b = button (name, nth); if (b == nullptr) return false; if (! b->isVisible()) { click (panel->getLocalPoint (b->getParentComponent(), Point<float> ((float) b->getParentComponent()->getWidth() * 0.4f, 24.0f))); look(); look(); } click (middle (b)); return true; }
};

// --- sound
struct Sound { std::vector<float> l, r; };
double tone (const std::vector<float>& x, double hz, size_t skip = 4800)      // the amplitude of a sine in it
{
    double re = 0.0, im = 0.0, n = 0.0; if (x.size() <= skip) return 0.0;
    for (size_t i = skip; i < x.size(); ++i) { const double w = 0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * (double) (i - skip) / (double) (x.size() - skip)), a = MathConstants<double>::twoPi * hz * (double) i / kRate; re += w * x[i] * std::cos (a); im += w * x[i] * std::sin (a); n += w; }
    return 2.0 * std::sqrt (re * re + im * im) / n;
}
// The audio device: a player who holds a note of 300 Hz, and what comes out of the rig.
Sound play (RigProcessor& p, double seconds, float live = 0.1f)
{
    static int64 at = 0; Sound s; AudioBuffer<float> b (2, kBlock); MidiBuffer midi;
    for (int k = 0; k < roundToInt (seconds * kRate / kBlock); ++k)
    {
        for (int i = 0; i < kBlock; ++i, ++at) { const float v = live * (float) std::sin (MathConstants<double>::twoPi * 300.0 * (double) at / kRate); b.setSample (0, i, v); b.setSample (1, i, v); }
        p.processBlock (b, midi); s.l.insert (s.l.end(), b.getReadPointer (0), b.getReadPointer (0) + kBlock); s.r.insert (s.r.end(), b.getReadPointer (1), b.getReadPointer (1) + kBlock);
    }
    return s;
}
// Left 440 Hz with 0.4, right 1000 Hz with 0.2.
File write (AudioFormat& format, const File& file, double rate, int channels, int bits, double seconds)
{
    file.getParentDirectory().createDirectory(); std::unique_ptr<OutputStream> out = file.createOutputStream(); if (out == nullptr) return {};
    auto w = format.createWriterFor (out, AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (channels).withBitsPerSample (bits).withQualityOptionIndex (jmax (0, format.getQualityOptions().size() - 1))); if (w == nullptr) return {};
    AudioBuffer<float> b (channels, 65536); const auto all = (int64) (seconds * rate);
    for (int64 at = 0; at < all; at += b.getNumSamples())
    {
        const int n = (int) jmin ((int64) b.getNumSamples(), all - at);
        for (int c = 0; c < channels; ++c) { const double step = MathConstants<double>::twoPi * (c == 0 ? 440.0 : 1000.0) / rate; for (int i = 0; i < n; ++i) b.setSample (c, i, (c == 0 ? 0.4f : 0.2f) * (float) std::sin (step * (double) (at + i))); }
        if (! w->writeFromAudioSampleBuffer (b, 0, n)) return {};
    }
    return file;
}

// The oldest first. Of two in the same second the later one has a number behind its name.
Array<File> byAge (const File& folder) { auto r = folder.findChildFiles (File::findFiles, false, "*.wav"); std::sort (r.begin(), r.end(), [] (const File& a, const File& b) { return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0; }); return r; }

void run (const File& own, const File& pictures)
{
    const auto documents = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Modular Rig").getChildFile ("Recordings"); const auto files = [&] { return documents.getNumberOfChildFiles (File::findFiles); }; const int owners = files();
    const auto takes = own.getChildFile ("takes"), sounds = own.getChildFile ("sounds"); std::unique_ptr<Bench> bench; on ([&] { bench = std::make_unique<Bench> (takes); }); auto& t = *bench; auto& r = t.p->recorder;
    const auto near_ = [] (double a, double b, double by) { return std::abs (a - b) <= by; };
    const auto picture = [&] (const String& name) { if (pictures == File()) return; Thread::sleep (700); on ([&] { pictures.createDirectory(); const auto f = pictures.getChildFile (name + ".png"); f.deleteFile(); Image im (Image::RGB, t.panel->getWidth(), t.panel->getHeight(), true); { Graphics g (im); g.fillAll (theme::panel); g.drawImageAt (t.panel->createComponentSnapshot (t.panel->getLocalBounds(), true, 1.0f), 0, 0); } if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (im, *o); }); };
    const auto drop = [&] (const StringArray& f) { auto& d = dynamic_cast<FileDragAndDropTarget&> (*t.panel); if (! d.isInterestedInFileDrag (f)) return false; d.fileDragEnter (f, 900, 200); d.filesDropped (f, 900, 200); return true; };
    const auto loaded = [&] (const String& name) { return until ([&] { return ! t.said().startsWith ("Loading") && r.fileName().startsWith (name) && r.playing(); }, 60000); };
    const auto rows = [&] { return t.count ("Load: "); };

    // --- nothing loaded
    until ([&] { return t.panel->getDescription().isNotEmpty(); });
    check ("empty: the live input is on, nothing records or plays", on ([&] { return t.said() == "Live input is on" && ! r.recording() && ! r.playing() && ! t.button ("Restart")->isEnabled(); }), [&] { return String (on ([&] { return t.said(); })); });
    on ([&] { t.click ("Choose file"); }); check ("Choose file asks for a file", on ([&] { return t.asked(); }) == "choose");
    check ("without a file there is nothing to play, repeat or turn up", on ([&] { return ! t.button ("Play or pause")->isVisible() && ! t.button ("Loop")->isVisible() && ! t.all<Slider>()[0]->isVisible(); }));
    { const auto spot = on ([&] { const auto c = t.button ("Choose")->getBounds().toFloat(); return c.getCentre().translated (0, -40.0f); });
      on ([&] { t.press (spot); }); const bool early = on ([&] { return t.asked(); }).isNotEmpty(); on ([&] { t.release (spot); }); check ("a click into the empty field asks for a file, once it is let go", ! early && on ([&] { return t.asked(); }) == "choose");
      on ([&] { t.press (spot); t.drag ({ 5.0f, 5.0f }); t.release ({ 5.0f, 5.0f }); }); check ("a press that is dragged away does not", on ([&] { return t.asked(); }).isEmpty()); }
    for (const auto size : { Point<int> (968, 544), Point<int> (1840, 900), Point<int> (1232, 696) }) { on ([&] { t.open (size.x, size.y); }); picture ("empty-" + String (size.x)); }

    // --- recording
    on ([&] { t.click ("Record"); }); check ("Record starts", r.recording() && takes.getNumberOfChildFiles (File::findFiles) == 1);
    const auto heard = play (*t.p, 1.5); Thread::sleep (120); check ("the running recording is not in the list", on (rows) == 0); picture ("recording-middle");
    on ([&] { t.click ("Record"); }); check ("Record again stops", ! r.recording()); check ("and the recording appears in the list", until ([&] { return rows() == 1; }));
    {
        const auto f = takes.findChildFiles (File::findFiles, false, "*.wav")[0]; std::unique_ptr<AudioFormatReader> in (WavAudioFormat().createReaderFor (f.createInputStream().release(), true)); float worst = 1.0f;
        if (in != nullptr && in->lengthInSamples == (int64) heard.l.size()) { AudioBuffer<float> b (2, (int) in->lengthInSamples); in->read (&b, 0, b.getNumSamples(), 0, true, true); worst = 0.0f; for (size_t i = 0; i < heard.l.size(); ++i) worst = jmax (worst, std::abs (b.getSample (0, (int) i) - heard.l[i]), std::abs (b.getSample (1, (int) i) - heard.r[i])); }
        check ("the file holds what was heard, 24 bit", in != nullptr && in->bitsPerSample == 24 && worst < 3.0e-7f, [&] { return String ("largest difference " + String (worst, 9)); });
    }
    on ([&] { t.click ("Record"); t.click ("Record"); }); Thread::sleep (100); check ("no sound arrived: no empty file is left", ! r.recording() && takes.getNumberOfChildFiles (File::findFiles) == 1 && on (rows) == 1);
    on ([&] { t.click ("Record"); play (*t.p, 0.4); t.click ("Record"); }); check ("two quick presses, before the page has drawn itself: this recording is in the list as well", ! r.recording() && until ([&] { return rows() == 2; }), [&] { return String (on (rows)); });
    on ([&] { t.enter ("Record"); }); check ("Enter on the button starts too", until ([&] { return r.recording(); }));
    play (*t.p, 0.3); on ([&] { t.open (1232, 696); }); Thread::sleep (100); check ("window opened again meanwhile: goes on, and is not in the list", r.recording() && on (rows) == 2);
    on ([&] { t.rate (44100.0); }); check ("another sample rate ends the recording, and the page notices", until ([&] { return ! r.recording() && rows() == 3; })); on ([&] { t.rate (kRate); });
    check ("the owner's Documents folder is as it was", files() == owners);

    // --- the list
    on ([&] { t.click ("Listen", 2); }); { const auto a = on ([&] { return t.asked(); }); check ("Listen opens the recording of its own row", a.startsWith ("listen " + String (brand::file) + " ") && takes.getChildFile (a.fromFirstOccurrenceOf ("listen ", false, false)).existsAsFile(), [&] { return String (a); }); }
    on ([&] { t.click ("Show in folder", 0); }); { const auto a = on ([&] { return t.asked(); }); check ("Folder shows the file", a.startsWith ("reveal " + String (brand::file) + " "), [&] { return String (a); }); }
    on ([&] { t.click ("Load: ", 2); }); check ("Load plays the recording through the rig", loaded (String (brand::file) + " ") && near_ (r.length(), 1.5, 0.01), [&] { return r.fileName() + ", " + String (r.length(), 2) + " s, " + on ([&] { return t.said(); }); });
    { auto all = byAge (takes); all.getLast().deleteFile(); on ([&] { t.click ("Listen", 0); }); check ("a recording deleted elsewhere leaves the list when it is asked for", until ([&] { return rows() == 2; }) && on ([&] { return t.asked(); }).isEmpty());
      all.getReference (all.size() - 2).deleteFile(); on ([&] { t.click ("Load: ", 0); }); check ("the same when it is loaded, and the page says so", until ([&] { return rows() == 1 && t.said().containsIgnoreCase ("not found"); }), [&] { return String (on ([&] { return t.said(); })); }); }

    // --- every format, dropped. Usually a file is heard beside the instrument; these take its place.
    check ("a file does not silence the instrument unless that is asked for", ! r.throughRig()); on ([&] { r.setThroughRig (true); });
    WavAudioFormat wav; AiffAudioFormat aiff; FlacAudioFormat flac; OggVorbisAudioFormat ogg;
    const double factor = tone (play (*t.p, 0.0).l, 300.0), pass = [&] { on ([&] { r.setPlaying (false); }); play (*t.p, 0.2); return tone (play (*t.p, 0.5).l, 300.0) / 0.1; }(); ignoreUnused (factor); check ("not playing: the live input goes through", near_ (pass, 1.0, 0.03), [&] { return String ("gain " + String (pass, 3)); });
    struct Case { const char* name; AudioFormat& format; double rate; int channels, bits; };
    for (const auto& c : { Case { "mono 44.wav", wav, 44100, 1, 16 }, Case { "stereo 48.wav", wav, 48000, 2, 24 }, Case { "float 96.wav", wav, 96000, 2, 32 }, Case { "stereo 44.aiff", aiff, 44100, 2, 24 }, Case { "stereo 48.flac", flac, 48000, 2, 24 }, Case { "mono 44.FLAC", flac, 44100, 1, 16 }, Case { "stereo 44.ogg", ogg, 44100, 2, 16 } })
    {
        const auto f = write (c.format, sounds.getChildFile (c.name), c.rate, c.channels, c.bits, 1.2); const String stem = f.getFileNameWithoutExtension(); const bool taken = f != File() && on ([&] { return drop ({ f.getFullPathName() }); }) && loaded (stem);
        const auto s = play (*t.p, 0.9); const double a = tone (s.l, 440.0) / pass, b = tone (s.l, 1000.0) / pass, live = tone (s.l, 300.0), right = tone (s.r, 440.0) / pass, want = c.channels == 2 ? 0.2 : 0.4;
        check (String (c.name) + ": plays instead of the instrument", taken && near_ (r.length(), 1.2, 0.02) && near_ (a, want, 0.012) && near_ (right, want, 0.012) && near_ (b, c.channels == 2 ? 0.1 : 0.0, 0.006) && live < 0.002, [&] { return String (String (a, 3) + " + " + String (b, 3) + ", live " + String (live, 4) + ", " + String (r.length(), 2) + " s"); });
    }
    {
        const auto f = sounds.getChildFile ("tone.mp3"); { MemoryOutputStream m; Base64::convertFromBase64 (m, kTone); f.replaceWithData (m.getData(), m.getDataSize()); }
        const bool taken = on ([&] { return drop ({ f.getFullPathName() }); }) && loaded ("tone"); const auto s = play (*t.p, 0.45); const double a = tone (s.l, 440.0) / pass; check ("tone.mp3: plays instead of the instrument", taken && near_ (r.length(), 0.62, 0.06) && near_ (a, 0.48, 0.05), [&] { return String (String (a, 3) + ", " + String (r.length(), 2) + " s"); });
    }
    check ("the page says that a file plays", on ([&] { return t.said(); }) == "Playing. Your live input is muted");

    // --- files that do not work
    const auto broken = sounds.getChildFile ("broken.wav"), video = sounds.getChildFile ("clip.m4a"), text = sounds.getChildFile ("notes.txt"); for (const auto& f : { broken, video, text }) f.replaceWithText ("this is not music");
    for (const auto& f : { broken, video }) { const bool taken = on ([&] { return drop ({ f.getFullPathName() }); }); check (f.getFileName() + ": the page says what can be read, the old file stays", taken && until ([&] { return t.said().contains ("Use WAV, AIFF, FLAC, MP3 or OGG"); }) && r.fileName().startsWith ("tone") && r.playing(), [&] { return String (on ([&] { return t.said(); })); }); if (f == broken) picture ("error-middle"); }
    check ("a text file or nothing is not accepted", ! on ([&] { return drop ({ text.getFullPathName() }); }) && ! on ([&] { return drop ({}); }));
    check ("several files: the first that can be read", on ([&] { return drop ({ text.getFullPathName(), sounds.getChildFile ("mono 44.wav").getFullPathName() }); }) && loaded ("mono 44"));
    { const auto f = sounds.getChildFile ("endless.wav"); write (wav, f, 4000.0, 1, 8, 21.0 * 60.0); on ([&] { drop ({ f.getFullPathName() }); }); check ("more than 20 minutes: refused with the reason", until ([&] { return t.said().contains ("20 minutes"); }), [&] { return String (on ([&] { return t.said(); })); }); }
    on ([&] { dynamic_cast<FileDragAndDropTarget&> (*t.panel).fileDragEnter ({ broken.getFullPathName() }, 900, 200); }); picture ("dragging-middle"); on ([&] { dynamic_cast<FileDragAndDropTarget&> (*t.panel).fileDragExit ({}); }); check ("a file carried away again changes nothing", on ([&] { return t.button ("Choose")->isVisible(); }) && r.fileName().startsWith ("mono 44"));

    // --- transport
    on ([&] { drop ({ write (wav, sounds.getChildFile ("song.wav"), 44100, 2, 16, 8.0).getFullPathName() }); }); loaded ("song"); play (*t.p, 1.0);
    on ([&] { t.click ("Play or pause"); }); play (*t.p, 0.1); const double at = r.position(); const auto live = play (*t.p, 0.5); check ("Play pauses: the place is kept, the live input is back", ! r.playing() && near_ (r.position(), at, 0.001) && near_ (at, 1.0, 0.1) && near_ (tone (live.l, 300.0) / pass, 0.1, 0.004) && tone (live.l, 440.0) < 0.001, [&] { return String (String (at, 2) + " s"); }); check ("and the page says so", until ([&] { return t.said().startsWith ("Live input is on. Press Play"); }));
    on ([&] { t.click ("Play or pause"); }); play (*t.p, 0.5); check ("Play goes on from there", r.playing() && near_ (r.position(), at + 0.5, 0.05), [&] { return String (String (r.position(), 2) + " s"); });
    on ([&] { t.click ("Restart"); }); play (*t.p, 0.2); check ("Restart goes to the beginning and plays on", r.playing() && near_ (r.position(), 0.2, 0.05), [&] { return String (String (r.position(), 2) + " s"); });
    const auto wave = on ([&] { return t.wave(); }); const auto x = [&] (float part) { return Point<float> (wave.getX() + wave.getWidth() * part, wave.getCentreY()); };
    for (const float part : { 0.25f, 0.5f, 0.75f }) { on ([&] { t.click (x (part)); }); play (*t.p, 0.02); check ("a click into the wave goes to " + String (roundToInt (part * 100)) + " %", near_ (r.position() / r.length(), part, 0.012), [&] { return String (String (r.position(), 2) + " s"); }); }
    on ([&] { t.press (x (0.75f)); t.drag (x (0.10f)); t.release (x (0.10f)); }); play (*t.p, 0.02); check ("dragging in the wave follows the pointer", near_ (r.position() / r.length(), 0.10, 0.012), [&] { return String (String (r.position(), 2) + " s"); });
    on ([&] { t.press (x (0.5f)); t.drag ({ 2.0f, 2.0f }); t.release ({ 2.0f, 2.0f }); }); play (*t.p, 0.02); check ("dragged out to the left: the beginning", r.position() < 0.08, [&] { return String (String (r.position(), 2) + " s"); });
    on ([&] { t.click (x (0.5f)); t.click (Point<float> (wave.getX() + 20.0f, wave.getY() - 20.0f)); }); play (*t.p, 0.02); check ("a click on the name neither moves nor asks", near_ (r.position() / r.length(), 0.5, 0.012) && on ([&] { return t.asked(); }).isEmpty());
    on ([&] { t.click ("Choose file"); }); check ("Choose file asks while another one plays", on ([&] { return t.asked(); }) == "choose" && r.playing());
    check ("Loop is on at first and shown so", r.looping() && on ([&] { return t.button ("Loop")->getToggleState(); })); on ([&] { t.click (x (0.95f)); }); play (*t.p, 1.0); check ("with Loop the file begins again", r.playing() && r.position() < 1.0, [&] { return String (String (r.position(), 2) + " s"); });
    on ([&] { t.click ("Loop"); }); check ("Loop off", ! r.looping() && ! on ([&] { return t.button ("Loop")->getToggleState(); })); on ([&] { t.click (x (0.95f)); }); const auto after = play (*t.p, 1.0); check ("without Loop it stops at the end and the live input is back", ! r.playing() && tone ({ after.l.end() - 12000, after.l.end() }, 300.0, 0) / pass > 0.09 && until ([&] { return t.said().startsWith ("Live input is on"); }));
    on ([&] { t.enter ("Play or pause"); }); check ("Enter on Play starts it from the beginning", until ([&] { return r.playing(); })); play (*t.p, 0.2); check ("from the beginning", r.position() < 0.3, [&] { return String (String (r.position(), 2) + " s"); });
    on ([&] { t.enter ("Loop"); }); check ("Enter on Loop turns it on", until ([&] { return r.looping(); }));

    // --- level
    auto* level = on ([&] { return t.all<Slider>()[0]; }); const auto knob = [&] (double v) { return on ([&] { return t.panel->getLocalPoint (level, Point<float> (level->getPositionOfValue (v), (float) level->getHeight() * 0.5f)); }); }; const auto loud = [&] { play (*t.p, 0.15); return tone (play (*t.p, 0.5).l, 440.0) / pass; };
    const double before = loud(); const auto from = knob (0.0), to = knob (-6.0); on ([&] { t.press (from); t.drag (to); t.release (to); }); check ("Level by dragging: the file gets quieter by as much", near_ (level->getValue(), -6.0, 0.6) && near_ (r.gain(), level->getValue(), 1.0e-4) && near_ (Decibels::gainToDecibels (loud() / before), r.gain(), 0.1), [&] { return String (String (r.gain(), 1) + " dB, " + String (Decibels::gainToDecibels (loud() / before), 2) + " dB measured"); });
    { const float was = r.gain(); on ([&] { level->keyPressed (KeyPress (KeyPress::rightKey)); }); check ("the arrow keys move it by 0.1", near_ (r.gain(), was + 0.1, 1.0e-3), [&] { return String (String (r.gain(), 2)); }); }
    { auto* box = on ([&] { return t.all<Label>()[0]; }); on ([&] { box->setText ("-12", sendNotificationSync); }); check ("a typed number is taken", near_ (r.gain(), -12.0, 1.0e-4), [&] { return String (String (r.gain(), 1)); }); on ([&] { static_cast<Component*> (level)->mouseDoubleClick (t.event (level, knob (0.0), ModifierKeys::leftButtonModifier, 2)); }); check ("a double click gives 0 dB", r.gain() == 0.0f && on ([&] { return box->getText(); }) == "0.0 dB", [&] { return String (on ([&] { return box->getText(); })); }); }
    on ([&] { t.press (knob (0.0)); t.drag ({ 1231.0f, 600.0f }); t.release ({ 1231.0f, 600.0f }); }); check ("and its end is +12 dB", near_ (r.gain(), 12.0, 1.0e-4)); on ([&] { r.setGain (-3.0f); t.open (1232, 696); }); check ("a page opened again shows level, file and loop", on ([&] { return t.all<Slider>()[0]->getValue() == -3.0 && t.button ("Loop")->getToggleState(); }) && until ([&] { return t.said().startsWith ("Playing"); })); on ([&] { r.setGain (0.0f); t.panel->sync(); });

    // --- long files
    const auto noise = [&] { return File::getSpecialLocation (File::tempDirectory).getNumberOfChildFiles (File::findDirectories, String (brand::file) + "*"); }; const int leftovers = noise(); const auto big = write (flac, sounds.getChildFile ("evening.flac"), 44100, 2, 16, 19.0 * 60.0); const auto start = Time::getMillisecondCounterHiRes(); on ([&] { drop ({ big.getFullPathName() }); });
    check ("19 minutes: the page says that it loads", on ([&] { return t.said(); }) == "Loading evening"); picture ("loading-middle"); play (*t.p, 0.2); check ("the file before keeps playing", r.playing() && r.fileName().startsWith ("song")); on ([&] { t.click ("Loop"); }); check ("and the buttons work meanwhile", ! r.looping() && on ([&] { return t.said().startsWith ("Loading"); })); on ([&] { t.click ("Loop"); });
    { const bool done = loaded ("evening"); const double all = Time::getMillisecondCounterHiRes() - start; check ("then it plays", done && near_ (r.length(), 19.0 * 60.0, 0.1), [&] { return String (String (all / 1000.0, 1) + " s"); }); }
    play (*t.p, 0.5); picture ("playing-middle"); on ([&] { drop ({ big.getFullPathName() }); drop ({ broken.getFullPathName() }); drop ({ sounds.getChildFile ("stereo 48.flac").getFullPathName() }); }); check ("three files in a row: the last one plays", loaded ("stereo 48"));
    on ([&] { drop ({ big.getFullPathName() }); }); Thread::sleep (100); on ([&] { t.close(); }); Thread::sleep (200); on ([&] { t.open (1232, 696); }); check ("window closed while a file loads: the old file stays", r.fileName().startsWith ("stereo 48") && r.playing()); check ("nothing is left in the temporary folder", noise() == leftovers);

    { const auto f = sounds.getChildFile ("Late night improvisation in E minor with the neck pickup, second try.wav"); sounds.getChildFile ("stereo 48.wav").copyFileTo (f); on ([&] { t.open (968, 544); drop ({ f.getFullPathName() }); }); check ("a long name", loaded ("Late night")); on ([&] { r.setPlaying (false); }); until ([&] { return t.said().startsWith ("Live"); }); picture ("name-small"); on ([&] { drop ({ broken.getFullPathName() }); }); until ([&] { return t.said().startsWith ("Unreadable"); }); picture ("error-small"); }

    // --- instrument and microphone together
    { InputChoice c; c.instrument = 0; c.mic = 1; t.p->setInputs (c); on ([&] { t.p->loadStarter (5); r.setPlaying (false); drop ({ sounds.getChildFile ("stereo 48.wav").getFullPathName() }); }); const bool ok = loaded ("stereo 48"); play (*t.p, 0.5); const auto& m = t.p->meters(); const float inst = m.input[0].load(), mic = m.input[2].load();
      check ("instrument and microphone: the instrument gets both sides of the file", ok && inst > 0.2f && inst < 0.35f, [&] { return String ("instrument " + String (inst, 2)); }); std::printf ("note  the microphone channel carries %.2f of the file\n", mic); on ([&] { t.p->loadStarter (0); }); t.p->setInputs ({}); }

    // --- many recordings, every size
    for (int i = 0; i < 12; ++i) { const auto f = takes.getChildFile ("Modular Rig 2026-11-" + String (i + 10) + " 21-0" + String (i % 10) + "-30.wav"); write (wav, f, 48000, 2, 24, 0.5 + i); } takes.getChildFile ("Modular Rig 2026-11-22 09-00-00.wav").replaceWithText ({});
    for (const auto size : { Point<int> (968, 544), Point<int> (1232, 696), Point<int> (1840, 900) })
    {
        const auto name = String (size.x) + " x " + String (size.y); on ([&] { t.open (size.x, size.y); }); until ([&] { return rows() == 14; }); Thread::sleep (700); check (name + ": all recordings are in the list", on (rows) == 14, [&] { return String (String (on (rows))); });
        String poor; const auto tidy = on ([&] { std::vector<Component*> v; const auto name = [] (Component* c) { return c->getTitle() + c->getName() + " " + c->getBounds().toString(); }; for (auto* c : t.panel->getChildren()) if (c->isVisible()) v.push_back (c); for (size_t i = 0; i < v.size(); ++i) { if (! t.panel->getLocalBounds().contains (v[i]->getBounds())) poor << name (v[i]) << " sticks out; "; for (size_t k = i + 1; k < v.size(); ++k) if (v[i]->getBounds().intersects (v[k]->getBounds())) poor << name (v[i]) << " on " << name (v[k]) << "; "; } return poor.isEmpty(); }); check (name + ": nothing overlaps or sticks out", tidy, [&] { return poor; });
        auto* list = on ([&] { return t.all<Viewport>()[0]; }); const auto spot = on ([&] { return list->getBounds().toFloat().getCentre(); });
        const auto seen = [&] { auto* last = t.button ("Load: ", 13); const auto c = t.middle (last); return list->getBounds().toFloat().contains (c) && t.panel->getComponentAt (c) != nullptr; }; MouseWheelDetails w {}; w.deltaY = -0.3f; for (int i = 0; i < 60; ++i) on ([&] { auto* c = t.panel->getComponentAt (spot); c->mouseWheelMove (t.event (c, spot, 0), w); });
        check (name + ": the wheel reaches the oldest one", on (seen)); on ([&] { t.click ("Load: ", 13); }); check (name + ": and it plays", loaded ("Modular Rig 2026-11-10 21-00-30"), [&] { return String (r.fileName()); }); w.deltaY = 0.3f; for (int i = 0; i < 60; ++i) on ([&] { auto* c = t.panel->getComponentAt (spot); c->mouseWheelMove (t.event (c, spot, 0), w); });
        on ([&] { t.click ("Record"); }); play (*t.p, 1.2, 0.5f); for (int i = 0; i < 12; ++i) { play (*t.p, 0.03, 0.2f + 0.05f * (float) i); Thread::sleep (30); } check (name + ": records while a file plays", r.recording() && r.playing()); picture ("full-" + String (size.x)); on ([&] { t.click ("Record"); }); until ([&] { return rows() == 15; }); byAge (takes).getLast().deleteFile();
        picture ("list-" + String (size.x));
    }
    check ("the owner's Documents folder is still as it was", files() == owners); on ([&] { bench.reset(); });
}

void around (const File& own, const File& pictures)
{
    const auto takes = own.getChildFile ("takes-2"), sounds = own.getChildFile ("sounds-2"); std::unique_ptr<Bench> bench; on ([&] { bench = std::make_unique<Bench> (takes); }); auto& t = *bench; auto& r = t.p->recorder; WavAudioFormat wav; FlacAudioFormat flac;
    const auto near_ = [] (double a, double b, double by) { return std::abs (a - b) <= by; }; const auto now = [] { return Time::getMillisecondCounterHiRes(); };
    const auto picture = [&] (const String& name, Component& c) { if (pictures == File()) return; on ([&] { pictures.createDirectory(); const auto f = pictures.getChildFile (name + ".png"); f.deleteFile(); const auto im = drawn (c); if (auto o = f.createOutputStream()) PNGImageFormat().writeImageToStream (im, *o); }); };
    const auto drop = [&] (const File& f) { on ([&] { auto& d = dynamic_cast<FileDragAndDropTarget&> (*t.panel); d.fileDragEnter ({ f.getFullPathName() }, 900, 200); d.filesDropped ({ f.getFullPathName() }, 900, 200); }); };
    const auto loaded = [&] (const String& name) { return until ([&] { return ! t.said().startsWith ("Loading") && r.fileName().startsWith (name) && r.playing(); }, 60000); };
    const auto said = [&] { return on ([&] { return t.said(); }); }; const auto rows = [&] { return t.count ("Load: "); };
    const auto big = write (flac, sounds.getChildFile ("evening.flac"), 44100, 2, 16, 19.0 * 60.0), small = write (wav, sounds.getChildFile ("small.wav"), 44100, 2, 16, 3.0), broken = sounds.getChildFile ("broken.wav"), song = sounds.getChildFile ("song.mp3"); broken.replaceWithText ("this is not music");
    { MemoryOutputStream m; Base64::convertFromBase64 (m, kTone); FileOutputStream o (song); for (int i = 0; i < 1700; ++i) o.write (m.getData(), m.getDataSize()); }

    // --- the first file is a long one
    double full = now(); drop (big); Thread::sleep (60); picture ("first-loading-middle", *t.panel); on ([&] { t.click ("Play or pause"); }); check ("Play while the first file loads: waits for it instead of asking for another", said() == "Loading evening" && on ([&] { return t.asked(); }).isEmpty(), [&] { return String (said()); });
    on ([&] { t.click (t.button ("Choose")->getBounds().toFloat().getCentre().translated (0, -40.0f)); }); check ("a click into the field does not ask either", on ([&] { return t.asked(); }).isEmpty()); check ("and then it plays", loaded ("evening"), [&] { return String (String (roundToInt (now() - full)) + " ms"); }); full = now() - full; const double soon = jlimit (150.0, 600.0, full * 0.1);      // a busy computer is slow in everything
    for (const auto& f : { big, song })
    {
        drop (f); Thread::sleep (200); const bool busy = said().startsWith ("Loading"); const double took = on ([&] { const double a = now(); t.close(); return now() - a; }); on ([&] { t.open (1232, 696); });
        check ("closing the window while " + f.getFileName() + " loads does not wait for it", busy && took < soon, [&] { return String (String (roundToInt (took)) + " ms"); });
        drop (f); Thread::sleep (100); const double a = now(); drop (small); const bool plays = loaded ("small"); check ("the right file after the wrong " + f.getFileName() + " comes at once", plays && now() - a < soon, [&] { return String (String (roundToInt (now() - a)) + " ms"); });
    }
    check ("nothing is left in the temporary folder", File::getSpecialLocation (File::tempDirectory).getNumberOfChildFiles (File::findFilesAndDirectories, String (brand::file) + "*") == 0);
    { // The window goes on drawing and answering while a long file is taken in. A real stop comes with each of three loads, one that a busy computer makes does not.
        const auto set = write (wav, sounds.getChildFile ("whole set.wav"), 48000, 1, 16, 19.5 * 60.0); double least = 1.0e9; bool all = true; String each;
        for (int i = 0; i < 3; ++i) { on ([&] { r.setPlaying (false); t.last = t.worst = 0.0; }); drop (set); all = loaded ("whole set") && all; Thread::sleep (80); const double stop = on ([&] { return t.worst; }); least = jmin (least, stop); each << roundToInt (stop) << " "; }
        check ("a file of 19 minutes is taken in, and the window never stands still for 0.1 s", all && least < 100.0, [&] { return String ("longest stops " + each + "ms"); }); on ([&] { r.setPlaying (false); });
    }
    { // A long file goes to the recorder as a copy at the sample rate of the rig: it must be what the recorder itself makes of the file.
        for (const double hz : { 44100.0, 48000.0, 96000.0 })
        {
            const auto f = write (flac, sounds.getChildFile ("half " + String (hz, 0) + ".flac"), hz, 2, 24, 31.3); drop (f); const bool there = loaded ("half " + String (hz, 0)); Recorder same; same.prepare (kRate, kBlock); String error; const bool too = same.loadFile (f, error); same.setPlaying (true); on ([&] { r.setPlaying (false); }); play (*t.p, 0.1); on ([&] { r.seek (0.0); r.setPlaying (true); });
            AudioBuffer<float> a (1, kBlock), b (1, kBlock); double worst = 0.0; for (int k = 0; k < (int) (31.0 * kRate) / kBlock; ++k) { a.clear(); b.clear(); r.processInput (a, 1); same.processInput (b, 1); if (k > 8) for (int i = 0; i < kBlock; ++i) worst = jmax (worst, (double) std::abs (a.getSample (0, i) - b.getSample (0, i))); }
            check ("a long file at " + String (hz, 0) + " Hz sounds as the recorder itself reads it", there && too && near_ (r.length(), same.length(), 1.0e-9) && worst < 1.0e-6, [&] { return String ("largest difference " + String (worst, 9) + ", " + String (r.length(), 3) + " s"); });
        }
    }

    // --- an unreadable file while another one plays
    drop (small); loaded ("small"); drop (broken); check ("an unreadable file: the page says so", until ([&] { return t.said().startsWith ("Unreadable file"); }) && r.playing()); Thread::sleep (3000); check ("long enough to read it", said().startsWith ("Unreadable file"));
    check ("then it says again that the file plays beside the instrument", until ([&] { return t.said() == "Playing beside your live input"; }, 6000) && r.playing(), [&] { return String (said()); }); on ([&] { r.setPlaying (false); });

    // --- a recording that ends by itself while another page is open
    on ([&] { t.window (1040, 660); t.tab (4); }); Thread::sleep (200); on ([&] { t.click ("Record"); }); play (*t.p, 3.2); check ("in the window: Record starts", r.recording() && says (on ([&] { return words (*t.editor); }), "Recording. You can use the other pages while it runs"));
    Thread::sleep (5300); on ([&] { t.tab (5); }); Thread::sleep (100); check ("later, with Settings open, nothing is said about it", ! says (on ([&] { return words (*t.editor); }), "Recording")); on ([&] { t.rate (96000.0); });
    check ("the sample rate changes: the window says that the recording ended and why, in full", ! r.recording() && until ([&] { return words (*t.editor).contains ("Recording stopped and saved: the sample rate changed"); }, 1500)); picture ("ended-elsewhere", *t.editor);
    on ([&] { t.tab (4); }); Thread::sleep (300); const auto machine = on ([&] { return t.panel->getLocalBounds().withWidth (440).withHeight (190); }); { const auto w = on ([&] { return words (*t.panel, machine); }); check ("the tape machine still says so", w.contains ("Stopped early. Saved. The sample rate changed"), [&] { return w.joinIntoString (" | "); }); check ("its clock shows the length of the recording", on ([&] { return t.clock ("0:03"); }), [&] { return w.joinIntoString (" | "); }); }
    picture ("ended-small", *t.panel); check ("and the recording is in the list", until ([&] { return rows() == 1; })); on ([&] { t.rate (kRate); }); Thread::sleep (100); check ("back at the old sample rate the clock is right as well", on ([&] { return t.clock ("0:03"); }));
    on ([&] { t.click ("Record"); }); Thread::sleep (60); { const auto w = on ([&] { return words (*t.panel, machine); }); check ("the next recording begins at 0:00 and without the old words", on ([&] { return t.clock ("0:00"); }) && w.contains ("Recording. Press again to save") && ! says (w, "Stopped early"), [&] { return w.joinIntoString (" | "); }); }
   #if JUCE_WINDOWS
    { // A locked file cannot be written to, like one on a full disk.
        play (*t.p, 1.0); on ([&] { t.tab (0); }); void* h = CreateFileW (byAge (takes).getLast().getFullPathName().toWideCharPointer(), 0x80000000ul, 3, nullptr, 3, 0, nullptr); const bool locked = LockFile (h, 0, 0, 0xffffffffu, 0x7fffffffu) != 0; std::thread sound ([&] { for (int i = 0; i < 40 && r.recording(); ++i) { play (*t.p, 0.2); Thread::sleep (20); } });
        const bool told = until ([&] { return words (*t.editor).contains ("Recording stopped early: the disk is full or was removed"); }, 4000); sound.join(); CloseHandle (h); check ("the disk takes no more: the window says so while Effects is open", locked && told && ! r.recording());
        on ([&] { t.tab (4); }); Thread::sleep (100); const auto w = on ([&] { return words (*t.panel, machine); }); check ("and the tape machine too", w.contains ("Stopped early. The disk may be full"), [&] { return w.joinIntoString (" | "); });
    }
   #endif
    // --- the same while no window is open: a DAW closes it and opens it again as it likes
    {
        const auto window = [&] { return on ([&] { return words (*t.editor); }); }; const auto tape = [&] { return on ([&] { return words (*t.panel, machine); }); }; const auto start = [&] (double seconds) { on ([&] { t.tab (4); }); Thread::sleep (60); on ([&] { t.click ("Record"); }); play (*t.p, seconds); return r.recording(); }; const auto open = [&] { on ([&] { t.again (1040, 660); }); }; const auto shut = [&] { on ([&] { t.shut(); }); };
        const auto page = [&] { on ([&] { t.tab (4); }); Thread::sleep (250); return tape(); }; const auto line = [] (const StringArray& w) { return [w] { return w.joinIntoString (" | "); }; }; const String rateSaid ("Recording stopped and saved: the sample rate changed"), diskSaid ("Recording stopped early: the disk is full or was removed"); const int files = byAge (takes).size(); on ([&] { t.rate (kRate); }); shut(); open();
        bool ran = start (3.2); shut(); on ([&] { t.rate (96000.0); }); open(); check ("the sample rate changes while the window is closed: opened again, it says that the recording ended and why", ran && ! r.recording() && until ([&] { return words (*t.editor).contains (rateSaid); }, 1500), line (window())); picture ("ended-closed", *t.editor);
        auto w = page(); check ("so does the tape machine, with the length of the recording", w.contains ("Stopped early. Saved. The sample rate changed") && on ([&] { return t.clock ("0:03"); }), line (w)); check ("and the recording is in the list", on (rows) == files + 1 && byAge (takes).size() == files + 1);
        shut(); open(); Thread::sleep (600); w = window(); check ("opened once more: the window does not say it again", ! w.contains (rateSaid), line (w)); w = page(); check ("the tape machine still does", says (w, "Stopped early") && on ([&] { return t.clock ("0:03"); }), line (w));
        on ([&] { t.rate (kRate); }); ran = start (2.2); shut(); on ([&] { t.rate (96000.0); t.rate (kRate); }); open(); check ("the sample rate changes and comes back while the window is closed: the same reason", ran && until ([&] { return words (*t.editor).contains (rateSaid); }, 1500), line (window())); w = page(); check ("and the length of this one", w.contains ("Stopped early. Saved. The sample rate changed") && on ([&] { return t.clock ("0:02"); }), line (w));
       #if JUCE_WINDOWS
        // On a full disk a file can be written to, but not grow: here everything behind its end is locked.
        ran = start (1.4); Thread::sleep (200); shut(); { const auto last = byAge (takes).getLast(); void* h = CreateFileW (last.getFullPathName().toWideCharPointer(), 0x80000000ul, 3, nullptr, 3, 0, nullptr); const bool locked = LockFile (h, (unsigned long) last.getSize(), 0, 0xffffffffu, 0x7ffffff0u) != 0; for (int i = 0; i < 30; ++i) { play (*t.p, 0.2); Thread::sleep (10); } CloseHandle (h); ran = ran && locked && ! r.recording(); }
        open(); check ("the disk takes no more while the window is closed: opened again, it says so", ran && until ([&] { return words (*t.editor).contains (diskSaid); }, 1500), line (window())); w = page(); check ("the tape machine shows how much was saved, not how long the rig went on", w.contains ("Stopped early. The disk may be full") && on ([&] { return t.clock ("0:01"); }), line (w));
        on ([&] { t.click ("Load: ", 0); }); check ("and that much can be played", loaded (String (brand::file) + " ") && near_ (r.length(), 1.4, 0.02), [&] { return String (said()) + ", " + String (r.length(), 2) + " s"; }); on ([&] { r.setPlaying (false); });
       #endif
        ran = start (1.2); shut(); play (*t.p, 1.0); open(); w = page(); check ("opened while it still records: it goes on, with its clock", ran && r.recording() && w.contains ("Recording. Press again to save") && on ([&] { return t.clock ("0:02"); }) && ! says (w, "Stopped early"), line (w));
        { const int before = on (rows); on ([&] { t.click ("Record"); }); check ("Record then stops and saves it", ! r.recording() && until ([&] { return rows() == before + 1; }) && window().contains ("Recording saved, 0:02"), line (window())); } shut(); open(); Thread::sleep (600); w = window(); const auto m = page(); check ("stopped by hand: nothing is reported when the window is opened again", ! w.joinIntoString (" ").contains ("ecording s") && (m.contains ("Records what you hear") || m.contains ("Saved. Press again for another one")), line (m));
        { const int before = byAge (takes).size(); on ([&] { t.click ("Record"); }); ran = r.recording(); shut(); on ([&] { t.rate (96000.0); }); open(); check ("no sound ever came: it says that, and leaves no empty file", ran && until ([&] { return words (*t.editor).contains ("Nothing was recorded. Check the audio device in Settings"); }, 1500) && byAge (takes).size() == before, line (window())); on ([&] { t.rate (kRate); }); }
        { // A plug-in that is removed while it records and one that is added later can get the same place in memory.
            struct Room { alignas (RigProcessor) unsigned char memory[sizeof (RigProcessor)]; }; const auto room = std::make_unique<Room>(); std::unique_ptr<Bench> other; const auto add = [&] { on ([&] { other = std::make_unique<Bench> (own.getChildFile ("takes-3"), new (room->memory) RigProcessor()); other->window (1040, 660); other->tab (4); }); Thread::sleep (500); }; const auto remove = [&] { on ([&] { other->shut(); auto* rig = other->p.release(); other.reset(); rig->~RigProcessor(); }); };
            add(); on ([&] { other->click ("Record"); }); play (*other->p, 1.0); ran = other->p->recorder.recording(); remove(); add(); const auto [all, tapes] = on ([&] { return std::pair (words (*other->editor), words (*other->panel, machine)); }); check ("another rig knows nothing of it", ran && ! all.joinIntoString (" ").contains ("topped") && ! all.contains ("Nothing was recorded. Check the audio device in Settings") && tapes.contains ("Records what you hear") && on ([&] { return other->clock ("0:00"); }), line (tapes)); remove();
        }
    }
    { // Every message has to fit beside the tabs of the smallest window.
        String cut; for (const char* m : { "Recording. You can use the other pages while it runs", "Recording stopped and saved: the sample rate changed", "Recording stopped early: the disk is full or was removed", "Nothing was recorded. Check the audio device in Settings", "This recording is no longer in the folder", "Recording saved, 12:34" }) { on ([&] { t.editor->message (m); }); if (! until ([&] { return words (*t.editor).contains (m); }, 1500)) cut << m << "; "; }
        check ("the messages fit into the smallest window", cut.isEmpty(), [&] { return String (cut); });
    }

    // --- names, and more recordings than the list shows at first
    takes.deleteRecursively(); const auto year = Time::getCurrentTime().getYear();
    for (const char* n : { "Modular Rig 2024-11-22 20-15-07.wav", "Modular Rig 2024-11-22 20-15-14.wav", "Modular Rig 2024-11-22 20-16-00.wav", "Modular Rig 2023-05-08 09-03-05.wav", "Modular Rig 2023-05-08 09-03-05 (2).wav" }) write (wav, takes.getChildFile (n), 48000, 2, 24, 0.4); { const auto mine = write (wav, takes.getChildFile ("Slow blues.wav"), 48000, 2, 24, 0.4); mine.setLastModificationTime (Time (2022, 0, 1, 12, 0)); } on ([&] { t.open (968, 544); }); Thread::sleep (400);
    { const auto names = on ([&] { return t.list(); }); const std::vector<String> want { "Nov 22 2024, 20:16", "Nov 22 2024, 20:15:14", "Nov 22 2024, 20:15:07", "May 8 2023, 09:03:05 (2)", "May 8 2023, 09:03:05", "Slow blues" }; String all; for (const auto& n : names) all << n << "; "; check ("recordings of the same minute have names of their own", names == want, [&] { return String (all); }); }
    { const auto w = on ([&] { return words (*t.panel); }); check ("and they are drawn in full in the smallest window", w.contains ("Nov 22 2024, 20:15:14") && w.contains ("Nov 22 2024, 20:15:07"), [&] { return w.joinIntoString (" | "); }); } picture ("names-small", *t.panel);
    const auto player = [&] { return t.panel->getLocalBounds().withLeft (t.all<Viewport>()[0]->getRight() + 8); }; on ([&] { t.click ("Load: ", 2); }); check ("the player uses the same name", loaded ("Modular Rig 2024-11-22 20-15-07") && until ([&] { return says (words (*t.panel, player()), "Nov 22 2024, 20:15:07"); }, 1000), [&] { return on ([&] { return words (*t.panel, player()); }).joinIntoString (" | "); });
    on ([&] { t.open (1232, 696); }); check ("with more room it says that this is a recording", until ([&] { return words (*t.panel, player()).contains ("Recorded Nov 22 2024, 20:15:07"); }, 1000), [&] { return on ([&] { return words (*t.panel, player()); }).joinIntoString (" | "); }); on ([&] { t.open (968, 544); });
    takes.getChildFile ("Modular Rig 2024-11-22 20-15-14.wav").deleteFile(); on ([&] { t.panel->sync(); }); check ("alone in its minute it needs no seconds", on ([&] { return t.list(); })[1] == "Nov 22 2024, 20:15"); on ([&] { r.setPlaying (false); });
    { const auto last = Time::getCurrentTime() - RelativeTime::days (200); const auto f = write (wav, takes.getChildFile (last.formatted ("Modular Rig %Y-%m-%d %H-%M-%S") + ".wav"), 48000, 2, 24, 0.4); on ([&] { t.panel->sync(); }); const auto name = on ([&] { return t.list(); })[0]; check ("the year only where the month could mean another one", ! name.contains (String (last.getYear())), [&] { return name + ", " + String (year); }); }

    takes.deleteRecursively(); for (int i = 0; i < 97; ++i) write (wav, takes.getChildFile ((Time::getCurrentTime() - RelativeTime::hours (i * 5 + 1)).formatted ("Modular Rig %Y-%m-%d %H-%M-%S") + ".wav"), 48000, 1, 16, 0.2); on ([&] { t.panel->sync(); }); Thread::sleep (100);
    auto* view = on ([&] { return t.all<Viewport>()[0]; }); const auto wheel = [&] { const auto spot = on ([&] { return view->getBounds().toFloat().getCentre(); }); MouseWheelDetails w {}; w.deltaY = -0.3f; for (int i = 0; i < 160; ++i) on ([&] { auto* c = t.panel->getComponentAt (spot); c->mouseWheelMove (t.event (c, spot, 0), w); }); };
    const auto reach = [&] (Button* b) { return on ([&] { auto* c = b != nullptr ? t.panel->getComponentAt (t.middle (b)) : nullptr; return c != nullptr && (c == b || c == b->getParentComponent()); }); };
    check ("97 recordings: 40 are listed, and the list says how many more there are", on (rows) == 40 && on ([&] { auto* b = t.button ("Show older recordings (57)"); return b != nullptr && b->isVisible(); })); wheel(); check ("the wheel reaches that button", reach (on ([&] { return t.button ("Show older"); }))); Thread::sleep (300); picture ("older-small", *t.panel); check ("its words are drawn in full", on ([&] { return words (*t.panel); }).contains ("Show older recordings (57)"));
    on ([&] { t.click ("Show older"); }); check ("pressed: 80", on (rows) == 80 && on ([&] { return t.button ("Show older recordings (17)") != nullptr; })); wheel(); on ([&] { t.click ("Show older"); }); check ("pressed again: all 97, and the button goes", on (rows) == 97 && ! on ([&] { return t.button ("Show older")->isVisible(); })); wheel(); check ("the oldest one can be reached", reach (on ([&] { return t.button ("Load: ", 96); }))); on ([&] { bench.reset(); });
}
} // namespace

int main (int argc, char** argv)
{
    RigProcessor::libraryAtStart = false;                 // the sizes below are those of a window without the list
    const OwnDocuments documents; ScopedJuceInitialiser_GUI gui; const auto here = File::getCurrentWorkingDirectory(); const auto own = here.getNonexistentChildFile ("recorder-test", {}, false); own.createDirectory();
   #if JUCE_WINDOWS      // what the page puts there is counted as well
    { const auto temp = own.getChildFile ("temp"); temp.createDirectory(); _putenv_s ("TMP", temp.getFullPathName().toRawUTF8()); }
   #endif
    std::thread test ([&] { const auto pictures = argc > 1 ? here.getChildFile (String (argv[1])) : File(); const int part = argc > 2 ? String (argv[2]).getIntValue() : 0; if (part == 0 || part == 1) run (own, pictures); if (part == 0 || part == 2) around (own, pictures); MessageManager::callAsync ([] { MessageManager::getInstance()->stopDispatchLoop(); }); });
    MessageManager::getInstance()->runDispatchLoop(); test.join(); own.deleteRecursively();
    std::printf ("\n%d checks, %d failed\n", total, failed); return failed != 0;
}
