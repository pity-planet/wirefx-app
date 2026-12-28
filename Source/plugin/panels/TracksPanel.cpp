// The small studio: eight tracks on one time line. A file is dropped where it belongs, a track is armed, and
// the red button records what this track listens to while the others are heard. Everything is moved with the mouse or
// the arrow keys and can be taken back; the files themselves are never changed. The song is saved by itself. (07_DAW.md)
#include "../PluginEditor.h"
#include "../Light.h"
#include "../Along.h"
#include "../OfflineRig.h"
#include "NoteRoll.h"
#include "StudioPages.h"
#include "TracksBoard.h"

using namespace juce;

namespace
{
using song::Frame;
using From = Tracks::From;
String digits (double seconds) { const int t = jmax (0, (int) seconds); return String (t / 60) + ":" + String (t % 60).paddedLeft ('0', 2) + "." + String ((int) (jmax (0.0, seconds) * 10.0) % 10); }
const From kInputs[] { From::rig, From::input, From::mic, From::drums, From::loops };                 // in the order of the switch
const char* const kSounds = "wav;aif;aiff;flac;mp3;ogg";

class TracksPanel : public StudioPanel, public FileDragAndDropTarget
{
public:
    explicit TracksPanel (RigEditor& o) : o_ (o), board_ (o)
    {
        addAndMakeVisible (board_); board_.openRoll = [this] (int i) { open (makeNoteRoll (t(), i, [this] { MessageManager::callAsync ([safe = SafePointer<TracksPanel> (this)] { if (safe != nullptr) safe->close(); }); }, [this] { dirty(); })); }; board_.openSound = [this] (int i) { open (makeInstrumentPage (o_, i, [safe = SafePointer<TracksPanel> (this)] { if (safe != nullptr) safe->close(); }, [this] { dirty(); })); };
        board_.say = [this] (const String& s, const String& action, std::function<void()> go) { o_.message (s, action, std::move (go)); }; board_.changed = [this] { dirty(); showKeys(); }; board_.freeze = [this] (int i) { freeze (i); }; board_.again = [this] (int i) { putRigOn (i); }; board_.find = [this] (int f) { find (f); }; setWantsKeyboardFocus (true);
        const auto button = [this] (TextButton& b, const char* text, const char* tip, std::function<void()> fn, bool toggles = false) { b.setButtonText (text); b.setTooltip (tip); b.onClick = std::move (fn); b.setClickingTogglesState (toggles); b.setMouseClickGrabsKeyboardFocus (false); b.setWantsKeyboardFocus (false); addAndMakeVisible (b); };
        button (name_, "Song", "New song, open another one, keep the rig with it", [this] { songMenu(); }); button (play_, "Play", "Play or stop (Space)", [this] { toggle(); }); button (record_, "Record", "Record on the armed track (R). With a part marked above, only that part", [this] { take(); });
        button (along_, "Along", "What plays along with the song and is never in a take: the click, the drum machine, the loops", [this] { alongMenu(); }); button (snap_, "Snap", "Clips move from beat to beat. Hold Alt to place them freely", [this] { board_.snap = snap_.getToggleState(); }, true); snap_.setToggleState (true, dontSendNotification);
        button (add_, "Add", "An audio file, bars of the drums, or a loop. Files can also be dropped where they belong", [this] { addMenu(); }); button (export_, "Export", "Look at everything once more, then write one WAV", [this] { openExport(); });
        button (monitor_, "Monitor", "Whether the rig is heard here. Off for an interface that plays the instrument back by itself. What is recorded stays the same", [this] { o_.rig.monitor = monitor_.getToggleState(); if (! o_.rig.monitor) o_.message ("The rig is not heard here any more. It is recorded as before"); }, true);
        source_.setItems ({ "Rig", "Plain", "Mic", "Drums", "Loops" }); source_.setTooltip ("What this track records: the finished sound of the rig, the plain instrument, the plain microphone, only the drums, only the loops. Everything else is heard but not in the take"); source_.onPick = [this] (int i) { if (! ready()) return; const int to = (int) kInputs[i], on = board_.here; t().edit ([&] (song::State& s) { s.tracks[(size_t) on].input = to; }); dirty(); showKeys(); }; addAndMakeVisible (source_);
        count_.setItems ({ "0", "1", "2" }); count_.setTooltip ("Bars of click before a recording"); count_.choose (1); count_.onPick = [this] (int i) { count_.choose (i); }; addAndMakeVisible (count_);
        tempo_.setSliderStyle (Slider::LinearBar); tempo_.setRange (30.0, 300.0, 0.1); tempo_.setSkewFactorFromMidPoint (120.0); tempo_.setTextValueSuffix (" BPM"); tempo_.setNumDecimalPlacesToDisplay (1); tempo_.setTooltip ("Tempo of the song: drag or double-click. Clips stay where they are and keep their speed"); tempo_.onDragStart = [this] { pulls_ = false; }; tempo_.onDragEnd = [this] { pulls_ = false; }; tempo_.setWantsKeyboardFocus (false);
        tempo_.onValueChange = [this] { if (! ready()) return; const double bpm = tempo_.getValue(); t().edit ([bpm] (song::State& s) { s.bpm = bpm; }, pulls_); pulls_ = tempo_.isMouseButtonDown(); dirty(); board_.repaint(); }; addAndMakeVisible (tempo_);
    }
    ~TracksPanel() override { job_.reset(); String e; if (o_.rig.studioIfAny() != nullptr && t().isOpen() && t().changed() && ! t().recording()) t().save (e); }
    Tracks& t() const { return o_.rig.studio(); }

    void sync() override { if (! t().isOpen()) { const auto all = songs(); if (! all.isEmpty()) load (all.getFirst()); } if (! seen_ && board_.getWidth() > 0) { seen_ = true; board_.showAll(); } showKeys(); board_.repaint(); }
    void tick() override
    {
        if (const auto n = o_.rig.blocksPlayed(); n != blocks_) { blocks_ = n; heardAt_ = Time::getMillisecondCounter(); }
        if (sheet_ != nullptr) sheet_->repaint(); { const int on = board_.here; t().listen (isVisible() && t().isOpen() && t().state().tracks[(size_t) on].notes.is && t().state().tracks[(size_t) on].notes.instrument.isNotEmpty() ? on : -1); }
        t().tick(); o_.rig.along.tick(); if (const auto w = o_.rig.along.said(); w.isNotEmpty()) o_.message (w); if (sheet_ == nullptr) for (int i = 0; i < song::kTracks; ++i) board_.levels[(size_t) i] = jmax (t().level (i), board_.levels[(size_t) i] * 0.88f); { const float m = t().master(); board_.mix = jmax (m, board_.mix * 0.88f); board_.mixTop = jmax (board_.mixTop, m); }
        if (t().playing() || was_ != t().position() || t().recording()) { board_.follow(); repaint (clock_.getUnion (place_).toNearestInt()); } else board_.repaint(); was_ = t().position();
        if (t().isOpen() && t().changed() && ! t().recording() && Time::getMillisecondCounter() - dirtyAt_ > 1500) { String e; if (! t().save (e)) { o_.message (e); dirtyAt_ = Time::getMillisecondCounter() + 20000; } repaint (foot_.toNearestInt()); } if (const bool r = t().recording(); r != ran_) { if (! r && t().isOpen()) tellTaken(); ran_ = r; } showKeys();
        if (const auto s = o_.talks() ? String() : status(); s != said_ || job_ != nullptr) { said_ = s; repaint (foot_.toNearestInt()); }
    }
    Rectangle<int> spare() override { return count_.getBounds().withLeft (count_.getRight() + 16).withRight (getWidth()); }
    void resized() override
    {
        auto a = getLocalBounds(); const bool slim = getWidth() < 1100; auto top = a.removeFromTop (44).withTrimmedLeft (316); a.removeFromTop (theme::space::m); auto low = a.removeFromBottom (theme::control); a.removeFromBottom (theme::space::m); board_.setBounds (a); if (sheet_ != nullptr) sheet_->setBounds (a); const int gap = theme::space::s;
        const auto put = [gap] (Rectangle<int>& r, Component& c, int w) { c.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (w, theme::control)); r.removeFromLeft (gap); }; export_.setBounds (top.removeFromRight (70).withSizeKeepingCentre (70, theme::control)); top.removeFromRight (gap); add_.setBounds (top.removeFromRight (52).withSizeKeepingCentre (52, theme::control)); top.removeFromRight (gap);
        put (top, name_, slim ? 86 : jlimit (110, 200, top.getWidth() / 5)); put (top, play_, slim ? 58 : 74); put (top, record_, slim ? 70 : 84); clock_ = top.removeFromLeft (slim ? 104 : 140).toFloat(); top.removeFromLeft (gap); auto two = top.removeFromLeft (84); top.removeFromLeft (gap); place_ = two.removeFromTop (18).toFloat(); tempo_.setBounds (two.withHeight (24)); put (top, along_, slim ? jmax (50, top.getWidth()) : jlimit (70, 150, top.getWidth()));
        source_.setBounds (low.removeFromLeft (slim ? 280 : 340)); low.removeFromLeft (theme::space::m); monitor_.setBounds (low.removeFromLeft (78)); low.removeFromLeft (gap); snap_.setBounds (low.removeFromLeft (58)); low.removeFromLeft (theme::space::m); countText_ = low.removeFromLeft (82).toFloat(); count_.setBounds (low.removeFromLeft (108)); foot_ = low.withTrimmedLeft (theme::space::l).toFloat();
    }
    void paint (Graphics& g) override
    {
        light::dots (g, digits ((double) t().position() / board_.rate()), clock_.withSizeKeepingCentre (clock_.getWidth(), 26.0f), t().recording() ? theme::record : theme::ink, Justification::centred); theme::write (g, "Bars before", countText_, theme::body(), theme::ink); { const double beats = (double) t().position() / board_.beat(); const int per = t().state().beats; theme::write (g, "Bar " + String ((int) (beats / per + 1.0e-6) + 1) + "." + String ((int) std::fmod (beats + 1.0e-6, (double) per) + 1), place_, theme::caption(), theme::dim, Justification::centred); }
        if (const auto s = status(); ! o_.talks()) theme::write (g, s, foot_, theme::body(), trouble_ ? theme::alarm : theme::faint, Justification::centredRight);
    }
    bool keyPressed (const KeyPress& k) override
    {
        const auto c = CharacterFunctions::toLowerCase (k.getTextCharacter()); const auto m = k.getModifiers(); const bool plain = ! m.isAnyModifierKeyDown(); const int code = k.getKeyCode(); if (k == KeyPress::escapeKey) { if (sheet_ != nullptr) close(); else if (! board_.chosen.empty()) { board_.chosen.clear(); board_.repaint(); } else return false; return true; } if (sheet_ != nullptr) return false;
        if (k == KeyPress::spaceKey) { toggle(); return true; } if (plain && c == 'r') { take(); return true; } if (plain && c == 's') { board_.splitHere(); return true; } if (plain && c == 'n') { board_.nextTake(); return true; } if (k == KeyPress::homeKey) { t().seek (0); board_.repaint(); return true; } if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { board_.removeChosen(); return true; }
        if (k == KeyPress ('d', ModifierKeys::commandModifier, 0)) { board_.doubleIt(); return true; } if (k == KeyPress ('a', ModifierKeys::commandModifier, 0)) { board_.chooseAll(); return true; } if (k == KeyPress ('z', ModifierKeys::commandModifier, 0)) { board_.chosen.clear(); t().undo(); dirty(); board_.repaint(); return true; } if (k == KeyPress ('y', ModifierKeys::commandModifier, 0) || k == KeyPress ('z', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0)) { board_.chosen.clear(); t().redo(); dirty(); board_.repaint(); return true; }
        if (code == KeyPress::leftKey || code == KeyPress::rightKey) { board_.nudge (code == KeyPress::leftKey ? -1 : 1, m); return true; } if (code == KeyPress::upKey || code == KeyPress::downKey) { const int way = code == KeyPress::upKey ? -1 : 1; if (m.isShiftDown()) board_.nudgeTrack (way); else board_.here = jlimit (0, song::kTracks - 1, board_.here + way); showKeys(); board_.repaint(); return true; }
        if (plain && (c == '+' || c == '-')) { board_.zoom (c == '+' ? 0.8 : 1.25, (float) board_.getWidth() * 0.5f); return true; } if (plain && c == 'f') { board_.showAll(); return true; } return false;
    }

    bool isInterestedInFileDrag (const StringArray& f) override { return ! f.isEmpty() && File (f[0]).hasFileExtension (kSounds); }
    // How long it is is known before it is let go, and so whether it fits there.
    void fileDragEnter (const StringArray& f, int, int) override { AudioFormatManager m; m.registerBasicFormats(); const std::unique_ptr<AudioFormatReader> r (m.createReaderFor (File (f[0]))); held_ = r != nullptr && r->sampleRate > 0.0 ? (Frame) ((double) r->lengthInSamples / r->sampleRate * board_.rate()) : 0; }
    void fileDragMove (const StringArray&, int x, int y) override { const auto [r, at] = dropAt (x, y); board_.setDrop (r, r >= 0 && held_ > 0 ? song::room (t().state().tracks[(size_t) r], at, held_) : at, held_); }
    void fileDragExit (const StringArray&) override { board_.setDrop (-1, 0, 0); }
    void filesDropped (const StringArray& f, int x, int y) override { const auto [r, at] = dropAt (x, y); board_.setDrop (-1, 0, 0); bring (File (f[0]), r < 0 ? board_.here : r, at); }

    void bring (const File& f) override { if (! ready()) return; int to = -1; for (int i = 0; i < song::kTracks && to < 0; ++i) if (const auto& x = t().state().tracks[(size_t) i]; x.clips.empty() && ! x.notes.is) to = i; bring (f, to < 0 ? board_.here : to, t().position()); }
    TracksBoard& board() override { return board_; } Component* sheet() const override { return sheet_.get(); } bool busy() const override { return job_ != nullptr; }
    void openExport() override { if (t().recording()) return; o_.rig.along.play (false); open (makeExportPage (o_, [safe = SafePointer<TracksPanel> (this)] { if (safe != nullptr) safe->close(); })); }
    void close() override { sheet_.reset(); board_.setVisible (true); if (isShowing()) grabKeyboardFocus(); showKeys(); repaint(); }
    void stopTake() override { if (t().recording()) finish(); else o_.rig.along.play (false); showKeys(); }
    void work (Band what, int = 0) override { if (what == Band::backing) toggle(); }

private:
    // Tests name another folder with the property "songs" of the window.
    File place() const { const auto own = o_.getProperties()["songs"].toString(); return own.isNotEmpty() ? File (own) : RigProcessor::presetFolder().getSiblingFile ("Songs"); }
    Array<File> songs() const { Array<File> r; if (place().isDirectory()) for (const auto& f : place().findChildFiles (File::findDirectories, false)) if (f.getChildFile ("song.json").existsAsFile()) r.add (f); struct Late { static int compareElements (const File& a, const File& b) { const auto x = a.getChildFile ("song.json").getLastModificationTime(), y = b.getChildFile ("song.json").getLastModificationTime(); return x > y ? -1 : x < y ? 1 : 0; } } late; r.sort (late); return r; }
    bool ready() { if (t().isOpen()) return true; return make(); }
    bool make() { if (o_.rig.getSampleRate() > 0.0) t().prepare (o_.rig.getSampleRate()); String e; File f = place().getChildFile ("Song " + Time::getCurrentTime().formatted ("%Y-%m-%d")); for (int i = 2; f.exists(); ++i) f = place().getChildFile ("Song " + Time::getCurrentTime().formatted ("%Y-%m-%d") + " " + String (i)); if (! t().create (f, e)) { o_.message (e); return false; } const double bpm = o_.state.bpm; t().edit ([bpm] (song::State& s) { s.bpm = bpm; }); board_.chosen.clear(); board_.showAll(); return true; }
    void load (const File& f)
    {
        String e; if (! t().open (f, e)) { o_.message (e); return; } board_.chosen.clear(); board_.mixTop = 0.0f; board_.showAll(); const auto gone = t().lostFiles();
        if (const auto back = t().takeRecovered(); ! back.isEmpty()) o_.message ("A recording that had not been finished is back on " + back.joinIntoString (", "), "Take it away", [this, n = back.size()] { for (int i = 0; i < n; ++i) t().undo(); dirty(); board_.repaint(); }); else if (! gone.empty()) o_.message (gone.size() == 1 ? "A file of this song is missing" : String (gone.size()) + " files of this song are missing", "Find", [this, k = gone[0]] { find (k); });
    }
    void dirty() { dirtyAt_ = Time::getMillisecondCounter(); }
    void open (std::unique_ptr<Component> page) { sheet_ = std::move (page); addAndMakeVisible (*sheet_); sheet_->setBounds (board_.getBounds()); board_.setVisible (false); if (isShowing()) sheet_->grabKeyboardFocus(); showKeys(); }
    std::pair<int, Frame> dropAt (int x, int y) const { const auto p = board_.getLocalPoint (this, Point<int> (x, y)).toFloat(); return { board_.rowAt (p.y), p.x < (float) TracksBoard::kHead ? 0 : board_.near (board_.frameAt (p.x), false) }; }

    // ---- playing and recording
public:
    void toggle() override { if (t().recording()) { finish(); return; } if (! t().isOpen()) { o_.message ("There is nothing to play yet"); return; } if (! t().playing()) { if (! sounds()) { o_.noSound(); return; } checkLoops(); } o_.rig.along.play (! t().playing()); showKeys(); }
    // The device is there when a block has come lately. Asked by itself, because the window looks for them as well.
    bool sounds() const { return o_.rig.blocksPlayed() != blocks_ || Time::getMillisecondCounter() - heardAt_ < 600; }
    void checkLoops() { if (! t().state().withLoops) return; if (const auto bpm = o_.rig.along.tempoOfLoops(); bpm && std::abs (*bpm - t().state().bpm) > 0.05) o_.message ("The loops run at " + String (*bpm, 1) + " BPM and drift from the song", "Use their tempo", [this, x = *bpm] { t().edit ([x] (song::State& s) { s.bpm = x; }); dirty(); showKeys(); }); }
    void finish() { if (! t().stop()) o_.message ("The disk did not take all of this recording. What there is has been kept"); o_.rig.along.play (false); showKeys(); board_.repaint(); }
    void take() override
    {
        if (t().recording()) { finish(); return; } if (! board_.arms) { o_.message ("No track is armed. Press the red lamp of one first"); return; } const int on = board_.here; const bool open1 = t().isOpen(), keys = open1 && t().state().tracks[(size_t) on].notes.is; const auto what = open1 ? (From) t().state().tracks[(size_t) on].input : From::rig; const auto in = o_.rig.inputs(); if (! sounds()) { o_.noSound(); return; }
        if (! keys && ((what == From::mic && in.mic < 0) || (what == From::input && in.instrument < 0))) { o_.message (what == From::mic ? "No microphone is chosen" : "No input is chosen for the instrument", "Choose one", [this] { o_.openSettings(); }); return; } if (! ready()) return; if (t().playing()) o_.rig.along.play (false); String e; const auto [a, b] = t().cycle(); const bool part = b > a; const Frame bar = (Frame) board_.bar(); const int bars = part && a >= bar ? 0 : count_.chosen(); t().setCountIn (bars * t().state().beats); if (part) t().seek (jmax ((Frame) 0, a - bar));
        Frame keysLate = 0, late = o_.rig.rigLatency(); if (auto* m = standaloneApp().devices) if (auto* d = m->getCurrentAudioDevice()) { keysLate = d->getOutputLatencyInSamples(); late += d->getInputLatencyInSamples() + d->getOutputLatencyInSamples(); }      // keys answer to what was heard, which left earlier
        // What does not go through the device is not late by it, and a plain take has not gone through the rig.
        bool through = false; for (const auto& x : t().state().tracks) through = through || (x.through && ! x.mute); if (what == From::drums || what == From::loops) late = 0; else if (what != From::rig) late -= o_.rig.rigLatency(); else if (through) late = o_.rig.rigLatency(); const double hush = bars == 0 ? o_.rig.along.silence() : 0.0; checkLoops();
        if (keys ? ! t().recordNotes (on, keysLate, e, part ? b : 0, part ? a : 0, hush) : ! t().record (on, what, late, e, part ? b : 0, part ? a : 0, hush)) o_.message (e); else o_.rig.along.begun(); board_.chosen.clear(); showKeys();
    }
private:
    // What became of the take, and the one thing that is likely to be wanted next.
    void tellTaken()
    {
        const auto x = t().takeTaken(); dirty(); board_.repaint(); if (x.track < 0) { o_.message ("Take recorded", "Undo", [this] { t().undo(); dirty(); board_.repaint(); }); return; } const auto name = t().state().tracks[(size_t) x.track].name; const auto pick = [this, x] (int v) { t().edit ([&] (song::State& s) { auto& tr = s.tracks[(size_t) x.track]; if (isPositiveAndBelow (x.choice, (int) tr.choices.size())) song::choose (tr, x.choice, v < 0 ? (int) tr.choices[(size_t) x.choice].versions.size() - 1 : v); }); dirty(); board_.repaint(); };
        if (x.early && ! x.used) o_.message ("Stopped early: the old take stays", "Hear the short one", [pick] { pick (-1); }); else if (x.choice >= 0) { const int before = (int) t().state().tracks[(size_t) x.track].choices[(size_t) x.choice].versions.size() - 2; o_.message ("New take on " + name + ". The old one is kept", "Hear the old one", [pick, before] { pick (jmax (0, before)); }); }
        else if (x.dry) o_.message ("Plain take on " + name, "Send it through the rig", [this, i = x.track] { t().edit ([i] (song::State& s) { for (auto& k : s.tracks) k.through = false; s.tracks[(size_t) i].through = true; }); dirty(); board_.repaint(); }); else o_.message ("Take recorded on " + name, "Undo", [this] { t().undo(); dirty(); board_.repaint(); });
    }
    void showKeys()
    {
        const bool p = t().playing(), r = t().recording(), has = t().isOpen(), page = sheet_ != nullptr; if (const String s = p || r ? "Stop" : "Play"; play_.getButtonText() != s) play_.setButtonText (s); record_.setToggleState (r, dontSendNotification); record_.setColour (TextButton::textColourOffId, theme::record); record_.setColour (TextButton::textColourOnId, theme::record); const auto n = has ? t().folder().getFileName() : String ("New song"); if (name_.getButtonText() != n) name_.setButtonText (n); export_.setEnabled (has && t().state().length() > 0 && job_ == nullptr && ! r && ! page); add_.setEnabled (job_ == nullptr && ! r && ! page); record_.setEnabled (! page);
        monitor_.setToggleState (o_.rig.monitor.load(), dontSendNotification); { const int in = has ? t().state().tracks[(size_t) board_.here].input : 0; for (int i = 0; i < 5; ++i) if ((int) kInputs[i] == in) source_.choose (i); } source_.setEnabled (! r); if (! tempo_.isMouseButtonDown()) tempo_.setValue (has ? t().state().bpm : o_.state.bpm, dontSendNotification);
        StringArray w; if (t().click()) w.add ("Click"); if (has && t().state().withDrums) w.add ("Drums"); if (has && t().state().withLoops) w.add ("Loops"); const auto text = w.isEmpty() ? String ("Along") : w.joinIntoString (", "); if (along_.getButtonText() != text) along_.setButtonText (text); along_.setToggleState (! w.isEmpty(), dontSendNotification);
    }
    String status()
    {
        trouble_ = false; if (job_ != nullptr) { const float p = job_->part.load(); return job_->text + (p >= 0.0f ? " " + String (roundToInt (p * 100.0f)) + "%" : String()); } if (! t().isOpen()) return "Drop an audio file on a track, or press Record. The song is made by itself"; if (t().recording()) return "Recording on " + t().state().tracks[(size_t) jmax (0, t().recordingOn())].name;
        if (Time::getMillisecondCounter() - looked_ > 1000) { looked_ = Time::getMillisecondCounter(); gone_ = (int) t().lostFiles().size(); } if (gone_ > 0) { trouble_ = true; return gone_ == 1 ? "A file is missing. Right-click its clip to find it" : String (gone_) + " files are missing. Right-click a clip to find them"; } const auto [a, b] = t().cycle(); if (b > a) return "Record takes only the marked part. Right-click above to clear it";
        const auto& x = t().state().tracks[(size_t) board_.here]; if (board_.arms && ! x.notes.is && (x.input == (int) From::input || x.input == (int) From::mic)) return "You hear the rig now. The take is plain, and is heard plain"; if (t().converts()) return "The device runs at " + String (t().rate() / 1000.0, 1) + " kHz, the song at " + String (t().state().rate / 1000.0, 1) + ": converted as it plays"; return t().changed() ? "Not saved yet" : "Saved";
    }

    // ---- what takes a while
    using Work = std::function<bool (const Job::Go&, String&)>;
    void run (const String& what, Work work, std::function<void()> then) { job_ = std::make_unique<Job> (what, std::move (work), [this, then = std::move (then)] (bool ok, const String& error) { job_.reset(); if (ok) then(); else o_.message (error); showKeys(); repaint(); board_.repaint(); }); showKeys(); repaint(); }
    void bring (const File& f, int track, Frame at)
    {
        if (job_ != nullptr || ! ready()) return; auto made = std::make_shared<song::Audio>(); const auto home = t().folder(); run ("Reading the file", [f, home, rate = t().state().rate, made] (const Job::Go& go, String& e) { return Tracks::bring (f, home, rate, *made, e, [&go] { return ! go (-1.0f); }); }, [this, home, made, track, at] { if (home == t().folder()) put (*made, track, at); });
    }
    // Its place in time matters most: when there is no room, another track takes it at the same moment.
    void put (const song::Audio& a, int track, Frame at, Frame length = 0)
    {
        const bool first = t().state().files.empty(); if (length <= 0) length = a.length; const auto& s = t().state(); const auto fits = [&] (int i) { const auto& x = s.tracks[(size_t) i]; return ! x.notes.is && song::room (x, at, length) == at; }; int to = track; for (int i = 0; ! fits (to) && i < song::kTracks; ++i) if (fits ((track + i) % song::kTracks)) to = (track + i) % song::kTracks; if (s.tracks[(size_t) to].notes.is) { o_.message ("There is no free track for it"); return; }
        t().edit ([&] (song::State& x) { x.files.push_back (a); auto& r = x.tracks[(size_t) to]; song::Clip c; c.file = (int) x.files.size() - 1; c.length = length; c.at = song::room (r, at, length); song::place (r, c); }); if (to != track) o_.message ("Put on " + s.tracks[(size_t) to].name + ": there was no room on " + s.tracks[(size_t) track].name); if (first) board_.showAll(); board_.here = to; dirty();
    }
    void addMenu()
    {
        const auto [a, b] = t().cycle(); const double bpm = t().isOpen() ? t().state().bpm : o_.state.bpm; const int beats = t().state().beats, marked = b > a ? roundToInt ((double) (b - a) / board_.bar()) : 0; PopupMenu m, drums, loops; m.addItem (1, "Audio file..."); for (const int n : { 1, 2, 4, 8, 16 }) drums.addItem (100 + n, String (n) + (n == 1 ? " bar" : " bars")); if (marked > 0) { drums.addSeparator(); drums.addItem (100 + marked, "The marked part, " + String (marked) + (marked == 1 ? " bar" : " bars")); } m.addSubMenu ("Drums as they are set now", drums);
        bool any = false; for (int i = 0; i < mr::Looper::kTracks; ++i) { const auto l = o_.rig.along.loop (i, bpm, beats); any = any || l; const bool even = l && std::abs (l->bars - std::round (l->bars)) < 0.01 && l->bars > 0.5; loops.addItem (10 + i, "Loop " + String (i + 1) + (l ? ", " + (even ? String (roundToInt (l->bars)) + (l->bars > 1.5 ? " bars, " : " bar, ") : String()) + String (l->seconds, 2) + " s" : ", empty"), l.has_value()); } m.addSubMenu ("A loop, as long as it is", loops, any);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (add_), [safe = SafePointer<TracksPanel> (this)] (int r) { if (safe == nullptr || r == 0) return; if (r == 1) safe->choose(); else if (r > 100) safe->addDrums (r - 100); else safe->addLoop (r - 10); });
    }
    Frame lineBar() const { const auto [a, b] = t().cycle(); const double bar = board_.bar(); return b > a ? a : (Frame) std::llround (std::round ((double) t().position() / bar) * bar); }
public:
    void addDrums (int bars) override
    {
        if (job_ != nullptr || ! ready()) return; const auto set = o_.rig.along.drums (t().state(), bars); if (set.name.isEmpty()) { o_.message ("Choose a pattern on the page Drums first"); return; } auto made = std::make_shared<song::Audio>(); const auto home = t().folder(); const Frame at = lineBar(), length = (Frame) std::llround (board_.bar() * bars);
        run ("Making " + String (bars) + (bars == 1 ? " bar" : " bars") + " of drums", [&reg = o_.rig.registry(), set, home, bars, made] (const Job::Go& go, String& e) { const auto f = home.getChildFile ("Audio").getChildFile ("Drums " + File::createLegalFileName (set.name) + ", " + String (bars) + (bars == 1 ? " bar" : " bars") + ".wav").getNonexistentSibling (false); if (! Along::render (reg, set, f, e, [&go] { return ! go (-1.0f); })) return false; std::unique_ptr<AudioFormatReader> r (WavAudioFormat().createReaderFor (f.createInputStream().release(), true)); if (r == nullptr) { e = "The file could not be read"; return false; } *made = { f.getFileName(), set.name, r->lengthInSamples, 2, false, "drums" }; return true; },
             [this, home, made, at, length] { if (home != t().folder()) return; put (*made, board_.here, at, length); t().edit ([] (song::State& s) { s.withDrums = false; }, true); showKeys(); });
    }
    void addLoop (int i) override
    {
        if (job_ != nullptr || ! ready()) return; const auto l = o_.rig.along.loop (i, t().state().bpm, t().state().beats); if (! l) return; auto made = std::make_shared<song::Audio>(); const auto home = t().folder(); auto* looper = o_.rig.edit ([] (mr::Engine& e) { return &e.looper(); }); const Frame at = lineBar() + (Frame) std::llround (l->begins * t().state().rate);
        run ("Taking loop " + String (i + 1), [looper, i, home, rate = t().state().rate, made] (const Job::Go&, String& e) { const auto f = File::createTempFile ("wav").getSiblingFile ("Loop " + String (i + 1) + ".wav"); f.deleteFile(); std::string why; if (! looper->saveTrack (i, f.getFullPathName().toStdString(), why)) { e = ui::text (why); return false; } const bool ok = Tracks::bring (f, home, rate, *made, e); f.deleteFile(); made->from = "loop " + String (i + 1); return ok; },
             [this, home, made, at, i] { if (home != t().folder()) return; put (*made, board_.here, at); o_.message ("Loop " + String (i + 1) + " is on a track. The loop itself rests meanwhile"); });
    }
    void freeze (int i) override
    {
        if (job_ != nullptr) return; if (t().recording()) { o_.message ("Stop the take first"); return; } const auto part = t().state().tracks[(size_t) i].notes; auto made = std::make_shared<Tracks::Render>();
        run ("Freezing " + t().state().tracks[(size_t) i].name, [&reg = o_.rig.registry(), set = OfflineRig::of (o_.rig, t().state()), part, folder = t().folder().getChildFile ("Audio"), i, made] (const Job::Go& go, String& e) { return OfflineRig::freeze (reg, set, part, folder, "frozen " + String (i + 1), *made, e, go); }, [this, i, part, made] { if (t().frozen (i, part, *made)) dirty(); else o_.message ("The notes were changed meanwhile. Freeze the track again"); });
    }
    // The chosen clip through the rig as it is now: a new take beside the plain one, so that both can be heard in turn.
    void putRigOn (int track) override
    {
        const auto* c = board_.one(); if (c == nullptr || job_ != nullptr) return; const auto clip = *c; const auto& s = t().state(); song::Clip flat = clip; flat.at = 0; flat.gainDb = 0.0f; flat.fadeIn = flat.fadeOut = 0; const bool mic = s.files[(size_t) clip.file].from == "mic"; String e; const auto plain = t().mix (clip.at, clip.length, e, 1u << track, false); if (plain == nullptr) { o_.message (e); return; } const auto set = OfflineRig::of (o_.rig, s); const auto rig = o_.name(); const auto home = t().folder(); auto made = std::make_shared<song::Audio>(); auto tail = std::make_shared<Frame> (0); ignoreUnused (flat);
        run ("Putting the rig on it", [&reg = o_.rig.registry(), set, plain, track, mic, clip, home, rig, made, tail] (const Job::Go& go, String& error) { const auto f = home.getChildFile ("Audio").getChildFile (File::createLegalFileName ("through " + rig) + ".wav").getNonexistentSibling (false); if (! OfflineRig::send (reg, set, *plain, track, mic, clip.at, clip.length, f, *tail, error, go)) return false; *made = { f.getFileName(), rig, *tail, 2 }; return true; },
             [this, track, clip, made, home, rig] { if (home != t().folder()) return; t().edit ([&] (song::State& x) { x.files.push_back (*made); auto& r = x.tracks[(size_t) track]; song::Clip n; n.file = (int) x.files.size() - 1; n.at = clip.at; n.length = jmin (clip.length, made->length); song::retake (r, clip.at, clip.end(), n, rig, x.files[(size_t) clip.file].title, true); r.through = false; }); board_.chosen.clear(); dirty(); o_.message ("The rig is on it now. N goes back to the plain take"); });
    }

    // ---- files that are gone
private:
    void find (int file)
    {
        if (job_ != nullptr || ! isPositiveAndBelow (file, (int) t().state().files.size())) return; const auto name = t().state().files[(size_t) file].name; chooser_ = std::make_unique<FileChooser> ("Where is " + name + "?", File::getSpecialLocation (File::userMusicDirectory), "*." + String (kSounds).replace (";", ";*."));
        chooser_->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<TracksPanel> (this), file] (const FileChooser& c) { if (safe != nullptr && c.getResult() != File()) safe->reconnect (file, c.getResult()); });
    }
public:
    // The others that are missing are looked for in the same folder, by their names.
    void reconnect (int file, const File& with) override
    {
        std::vector<std::pair<int, File>> all { { file, with } }; for (const int k : t().lostFiles()) if (k != file) if (const auto f = with.getSiblingFile (t().state().files[(size_t) k].name); f.existsAsFile()) all.push_back ({ k, f }); auto made = std::make_shared<std::vector<song::Audio>>(); const auto home = t().folder();
        run (all.size() > 1 ? "Bringing " + String (all.size()) + " files back" : String ("Bringing the file back"), [all, home, rate = t().state().rate, made] (const Job::Go& go, String& e) { for (const auto& [k, f] : all) { song::Audio a; if (! Tracks::bring (f, home, rate, a, e, [&go] { return ! go (-1.0f); })) return false; made->push_back (a); } return true; }, [this, all, made, home] { if (home != t().folder()) return; for (size_t i = 0; i < all.size(); ++i) t().reconnect (all[i].first, (*made)[i]); looked_ = 0; dirty(); o_.message (all.size() > 1 ? String (all.size()) + " files are back in the song" : String ("The file is back in the song")); });
    }

private:
    void choose() { chooser_ = std::make_unique<FileChooser> ("Choose an audio file", File::getSpecialLocation (File::userMusicDirectory), "*." + String (kSounds).replace (";", ";*.")); chooser_->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<TracksPanel> (this)] (const FileChooser& c) { if (safe != nullptr && c.getResult() != File()) safe->bring (c.getResult(), safe->board_.here, safe->t().isOpen() ? safe->t().position() : 0); }); }
    void alongMenu()
    {
        const bool has = t().isOpen(); PopupMenu m; m.addItem (1, "Click", true, t().click()); m.addItem (2, "The drum machine, from bar 1", true, has && t().state().withDrums); m.addItem (3, "The loops, from bar 1", true, has && t().state().withLoops); if (const auto bpm = o_.rig.along.tempoOfLoops(); bpm && (! has || std::abs (*bpm - t().state().bpm) > 0.05)) { m.addSeparator(); m.addItem (4, "Tempo from the loops: " + String (*bpm, 1) + " BPM"); } m.addSeparator(); m.addItem (5, "Tempo from the rig: " + String (o_.state.bpm, 1) + " BPM", has);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (along_), [safe = SafePointer<TracksPanel> (this)] (int r) { if (safe == nullptr || r == 0) return; auto& p = *safe; if (r == 1) p.t().setClick (! p.t().click()); else if (p.ready()) { const double loops = p.o_.rig.along.tempoOfLoops().value_or (120.0), rig = p.o_.state.bpm; p.t().edit ([&] (song::State& s) { if (r == 2) s.withDrums = ! s.withDrums; else if (r == 3) s.withLoops = ! s.withLoops; else s.bpm = r == 4 ? loops : rig; }); if (r <= 3 && p.t().playing() && ! p.t().recording()) { const auto at = p.t().position(); p.o_.rig.along.play (false); p.t().seek (at); p.o_.rig.along.play (true); } p.dirty(); } p.showKeys(); p.board_.repaint(); });
    }
    void songMenu()
    {
        PopupMenu m, all; m.addItem (1, "New song"); const auto list = songs(); for (int i = 0; i < jmin (30, list.size()); ++i) all.addItem (100 + i, list[i].getFileName(), true, list[i] == t().folder()); m.addSubMenu ("Open", all, ! list.isEmpty()); m.addItem (2, "Show the folder", t().isOpen()); m.addSeparator(); m.addItem (4, "Keep rig, drums and loops with this song", t().isOpen()); m.addItem (5, "Bring back rig, drums and loops", t().isOpen() && t().folder().getChildFile ("Session").isDirectory());
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (name_), [safe = SafePointer<TracksPanel> (this), list] (int r) { if (safe == nullptr || r == 0) return; auto& p = *safe; if (p.t().recording()) { p.o_.message ("Stop the recording first"); return; } if (p.job_ != nullptr) { p.o_.message (p.job_->text + ". A moment"); return; } String e; if (r == 4) { p.o_.message (p.o_.rig.keepSession (p.t().folder().getChildFile ("Session"), e) ? "Kept with the song" : e); return; } if (r == 5) { const bool ok = p.o_.rig.bringSession (p.t().folder().getChildFile ("Session"), e); p.o_.selection = {}; p.o_.refresh(); p.o_.selectFirst(); p.o_.message (ok ? "Rig, drums and loops are back" : e); return; } if (r != 2 && p.t().isOpen() && p.t().changed() && ! p.t().save (e)) { p.o_.message (e); return; } if (r == 2) { p.t().folder().revealToUser(); return; } p.o_.rig.along.play (false); p.close(); if (r == 1) p.make(); else p.load (list[r - 100]); p.showKeys(); p.repaint(); });
    }

    RigEditor& o_; TracksBoard board_; TextButton name_, play_, record_, along_, snap_, add_, export_, monitor_; theme::Segments source_, count_; Slider tempo_; Rectangle<float> clock_, place_, foot_, countText_; std::unique_ptr<FileChooser> chooser_; std::unique_ptr<Component> sheet_; Frame was_ = -1, held_ = 0; uint32 dirtyAt_ = 0, looked_ = 0, blocks_ = 0, heardAt_ = 0; int gone_ = 0; String said_; bool ran_ = false, seen_ = false, pulls_ = false, trouble_ = false; std::unique_ptr<Job> job_;
};
} // namespace

std::unique_ptr<Panel> makeTracksPanel (RigEditor& o) { return std::make_unique<TracksPanel> (o); }
