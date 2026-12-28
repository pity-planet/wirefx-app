#include "StudioPages.h"
#include "../Along.h"
#include "../MyStarts.h"
#include "../OfflineRig.h"
#include "../SongEdit.h"
#include "../Starts.h"

using namespace juce;
using song::Frame;

namespace
{
String clockOf (double s) { const int t = jmax (0, (int) s); return String (t / 60) + ":" + String (t % 60).paddedLeft ('0', 2) + "." + String ((int) (jmax (0.0, s) * 10.0) % 10); }

// ==== before it is written: from where to where, which tracks, and how loud it gets ====
class ExportPage : public ExportSheet, private Timer
{
public:
    ExportPage (RigEditor& o, std::function<void()> close) : o_ (o), close_ (std::move (close))
    {
        setWantsKeyboardFocus (true); setTitle ("Export"); const auto add = [this] (Button& b, const char* text, const char* tip, std::function<void()> fn) { b.setButtonText (text); b.setTooltip (tip); b.onClick = std::move (fn); b.setMouseClickGrabsKeyboardFocus (false); b.setWantsKeyboardFocus (false); addAndMakeVisible (b); };
        add (back_, "Back", "To the tracks", [this] { MessageManager::callAsync (close_); }); add (release_, "Release solo", "Hear and export all tracks again", [this] { t().edit ([] (song::State& s) { for (auto& x : s.tracks) x.solo = false; }); asHeard(); }); add (fit_, "Bring it down to fit", "Lowers the file by as much as it is over. The song stays as it is", [this] { fits_ = fit_.getToggleState(); repaint(); }); fit_.setClickingTogglesState (true);
        add (write_, "Export WAV", "24 bit, at the sample rate of the song", [this] { where(); }); theme::role (write_, theme::Role::primary); range_.setItems ({ "Whole song", "Marked part" }); range_.choose (t().cycle().second > t().cycle().first ? 1 : 0); range_.onPick = [this] (int i) { if (i == 1 && t().cycle().second <= t().cycle().first) { o_.message ("Mark a part first: drag along the numbers above the tracks"); return; } range_.choose (i); look(); }; addAndMakeVisible (range_);
        asHeard(); startTimerHz (15);
    }
    ~ExportPage() override { job_.reset(); for (auto& e : extras_) e.file.deleteFile(); }

    void resized() override
    {
        auto a = getLocalBounds(); auto low = a.removeFromBottom (theme::control); a.removeFromBottom (theme::space::l); auto top = a.removeFromTop (theme::control); head_ = top.removeFromLeft (120).toFloat(); range_.setBounds (top.removeFromLeft (230)); top.removeFromLeft (theme::space::l); span_ = top.toFloat(); a.removeFromTop (theme::space::l);
        back_.setBounds (low.removeFromLeft (72)); write_.setBounds (low.removeFromRight (124)); low.removeFromRight (theme::space::m); fit_.setBounds (low.removeFromRight (160)); low.removeFromRight (theme::space::m); release_.setBounds (low.removeFromRight (110)); foot_ = low.reduced (theme::space::l, 0).toFloat();
        side_ = a.removeFromRight (jlimit (260, 380, a.getWidth() * 34 / 100)).toFloat(); a.removeFromRight (theme::space::xl); list_ = a.toFloat();
    }
    void paint (Graphics& g) override
    {
        const auto& s = t().state(); const auto [from, n] = span(); theme::write (g, "Export", head_, theme::title(), theme::ink); theme::write (g, clockOf ((double) from / s.rate) + String::fromUTF8 (" – ") + clockOf ((double) (from + n) / s.rate) + String::fromUTF8 (" · ") + clockOf ((double) n / s.rate) + " long", span_, theme::body(), theme::dim);
        for (int i = 0; i < song::kTracks; ++i)
        {
            const auto r = rowOf (i); const auto& x = s.tracks[(size_t) i]; const bool has = holds (i), in = has && on (i); theme::fill (g, r.reduced (0.0f, 2.0f), 12.0f, Colours::white.withAlpha (i == over_ && has ? 0.13f : in ? 0.09f : 0.035f)); const auto box = Rectangle<float> (20.0f, 20.0f).withCentre ({ r.getX() + 24.0f, r.getCentreY() });
            if (in) { theme::fill (g, box, 6.0f, theme::ink); Path p; p.startNewSubPath (box.getX() + 5.0f, box.getCentreY() + 0.5f); p.lineTo (box.getX() + 8.5f, box.getCentreY() + 4.0f); p.lineTo (box.getX() + 15.0f, box.getCentreY() - 4.5f); g.setColour (theme::night); g.strokePath (p, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded)); } else theme::ring (g, box.reduced (0.75f), 5.5f, Colours::white.withAlpha (has ? 0.5f : 0.18f));
            const float w = jmin (190.0f, r.getWidth() * 0.45f); theme::write (g, x.name.isEmpty() ? "Track " + String (i + 1) : x.name, { r.getX() + 48.0f, r.getY(), w, r.getHeight() }, in ? theme::bodyStrong() : theme::body(), has ? theme::ink : theme::faint); theme::write (g, about (i), r.withTrimmedLeft (54.0f + w).withTrimmedRight (12.0f), theme::caption(), bad (i) ? theme::alarm : theme::dim);
        }
        // How loud it gets, before it is written.
        theme::fill (g, side_, theme::panelRadius, theme::card); auto a = side_.reduced (24.0f); theme::write (g, "Highest peak", a.removeFromTop (24.0f), theme::heading(), theme::ink); a.removeFromTop (8.0f); auto big = a.removeFromTop (48.0f); const float shown = peak_ ? Decibels::gainToDecibels (*peak_, -90.0f) + (fits_ && over() > 0.0f ? -over() : 0.0f) : 0.0f; const bool loud = peak_ && over() > 0.0f && ! fits_;
        if (peak_) { const auto n = *peak_ < 0.00004f ? String ("-90.0") : (shown > 0.05f ? "+" : "") + String (shown, 1); light::dots (g, n, big, loud ? theme::alarm : theme::ink); theme::write (g, "dB", big.withTrimmedLeft (light::dotsWidth (n, big.getHeight()) + 12.0f).withTrimmedTop (22.0f), theme::heading(), loud ? theme::alarm : theme::dim); } else theme::write (g, job_ != nullptr ? "Listening..." : "", big, theme::title(), theme::dim); a.removeFromTop (12.0f); if (job_ != nullptr || peak_) theme::meter (g, a.removeFromTop (8.0f), job_ != nullptr && ! writing_ ? jmax (0.0f, job_->part.load()) : peak_ ? 1.0f + shown / 60.0f : 0.0f); a.removeFromTop (16.0f);
        const String word = ! peak_ ? (job_ != nullptr ? job_->text : error_) : *peak_ < 0.00004f ? String ("There is no sound in it. Look at mute, solo and the levels") : loud ? "Too loud by " + String (over(), 1) + " dB: it would be cut off at the top. Bring it down to fit, or pull the fader Mix down" : fits_ && over() > 0.0f ? "The file is written " + String (over(), 1) + " dB lower. The song stays as it is" : String ("Nothing is cut off"); AttributedString lines; lines.append (word, theme::body(), loud || (! peak_ && job_ == nullptr) ? theme::alarm : theme::dim); lines.setWordWrap (AttributedString::byWord); lines.draw (g, a.removeFromTop (72.0f));
        AttributedString never; never.append ("Never in the file: the click, the bars before a take, what you play now" + String (machines() ? ", and the drum machine and the loops. Add them as a clip to have them in it" : ""), theme::caption(), theme::faint); never.setWordWrap (AttributedString::byWord); never.draw (g, a.removeFromBottom (56.0f)); theme::write (g, writing_ && job_ != nullptr ? "Writing " + String (roundToInt (100.0f * jmax (0.0f, job_->part.load()))) + "%" : said_, foot_, theme::body(), theme::dim, Justification::centredRight);
    }
    void mouseMove (const MouseEvent& e) override { int now = -1; for (int i = 0; i < song::kTracks; ++i) if (rowOf (i).contains (e.position)) now = i; if (now != over_) { over_ = now; setMouseCursor (now >= 0 && holds (now) ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); repaint(); } }
    void mouseExit (const MouseEvent&) override { over_ = -1; repaint(); }
    void mouseDown (const MouseEvent& e) override { grabKeyboardFocus(); for (int i = 0; i < song::kTracks; ++i) if (rowOf (i).contains (e.position) && holds (i)) { which_ ^= 1u << i; look(); } }
    bool keyPressed (const KeyPress& k) override { if (k == KeyPress::escapeKey) { MessageManager::callAsync (close_); return true; } return false; }


private:
    Tracks& t() const { return o_.rig.studio(); }
    Rectangle<float> rowOf (int i) const { const float h = jmin (52.0f, list_.getHeight() / (float) song::kTracks); return list_.withHeight (h).translated (0.0f, h * (float) i); }
    bool holds (int i) const { const auto& x = t().state().tracks[(size_t) i]; return x.notes.is ? x.notes.end() > 0 || x.notes.frozen : ! x.clips.empty(); }
    bool on (int i) const { return (which_ >> i & 1u) != 0; }
    bool bad (int i) const { for (const auto& c : t().state().tracks[(size_t) i].clips) if (t().lost (c.file)) return true; return holds (i) && t().missing (i) && t().state().tracks[(size_t) i].notes.render < 0; }
    String about (int i) const
    {
        const auto& s = t().state(); const auto& x = s.tracks[(size_t) i]; if (! holds (i)) return "Empty"; if (bad (i)) return x.notes.is ? "Its instrument is missing" : "A file is missing: silence there"; bool solo = false; for (const auto& k : s.tracks) solo = solo || (k.solo && ! k.mute); String w = x.mute ? "Muted" : solo && ! x.solo ? "Silent here: another track is solo" : "Heard"; if (x.notes.is && ! x.notes.frozen) w << String::fromUTF8 (" · notes, rendered for the file"); if (x.through) w << String::fromUTF8 (" · goes through the rig"); if (on (i) && (x.mute || (solo && ! x.solo))) w << String::fromUTF8 (" · in the file all the same"); return w;
    }
    bool machines() const { return t().state().withDrums || t().state().withLoops || o_.rig.edit ([] (mr::Engine& e) { return e.drums().status().running; }); }
    std::pair<Frame, Frame> span() const { const auto [a, b] = t().cycle(); return range_.chosen() == 1 && b > a ? std::pair<Frame, Frame> (a, b - a) : std::pair<Frame, Frame> (0, t().state().length()); }
    float over() const { return peak_ ? jmax (0.0f, Decibels::gainToDecibels (*peak_, -90.0f) + 0.1f) : 0.0f; }      // a tenth of a dB is kept free
    void asHeard() { const auto& s = t().state(); bool solo = false; for (const auto& x : s.tracks) solo = solo || (x.solo && ! x.mute); which_ = 0; for (int i = 0; i < song::kTracks; ++i) if (const auto& x = s.tracks[(size_t) i]; holds (i) && ! x.mute && (! solo || x.solo)) which_ |= 1u << i; release_.setVisible (solo); look(); }

    // First what has to be rendered: notes, and tracks that go through the rig. Then the whole is listened to.
    void look()
    {
        peak_.reset(); error_ = {}; said_ = {}; job_.reset(); writing_ = false; struct Need { int track; song::NotePart notes; std::shared_ptr<Tracks::Mix> plain; bool mic; Frame length; }; std::vector<Need> need; const auto& s = t().state(); String e; const bool any = which_ != 0; write_.setEnabled (false); if (! any) { error_ = "No track is chosen"; repaint(); return; }
        for (int i = 0; i < song::kTracks; ++i) if (const auto& x = s.tracks[(size_t) i]; on (i) && holds (i) && ! std::any_of (extras_.begin(), extras_.end(), [i] (auto& k) { return k.track == i; }))
        {
            if (x.notes.is) { if (! x.notes.frozen && ! (t().missing (i) && x.notes.render >= 0)) need.push_back ({ i, x.notes, nullptr, false, 0 }); }
            else if (x.through) { const Frame n = x.clips.back().end(); need.push_back ({ i, {}, t().mix (0, n, e, 1u << i, false), s.files[(size_t) x.clips.front().file].from == "mic", n }); }
        }
        if (need.empty()) { listen(); return; } const auto setup = OfflineRig::of (o_.rig, s); auto made = std::make_shared<std::vector<Tracks::Extra>>(); const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("wirefx-export"); folder.createDirectory();
        job_ = std::make_unique<Job> (need.size() > 1 ? "Rendering " + String (need.size()) + " tracks first" : String ("Rendering a track first"), [&reg = o_.rig.registry(), setup, need, made, folder] (const Job::Go& go, String& error)
        {
            float base = 0.0f; const float each = 1.0f / (float) need.size(); const auto step = [&] (float p) { return go (base + p * each); };
            for (const auto& x : need)
            {
                Tracks::Extra a; a.track = x.track; if (x.plain != nullptr) { a.file = folder.getChildFile ("through " + String (x.track + 1) + ".wav").getNonexistentSibling (false); if (! OfflineRig::send (reg, setup, *x.plain, x.track, x.mic, 0, x.length, a.file, a.length, error, step)) return false; }
                else { Tracks::Render r; if (! OfflineRig::freeze (reg, setup, x.notes, folder, "notes " + String (x.track + 1), r, error, step)) return false; a.file = folder.getChildFile (r.audio.name); a.at = r.at; a.length = r.audio.length; } made->push_back (a); base += each;
            }
            return true;
        }, [this, made] (bool ok, const String& error) { job_.reset(); if (ok) { for (auto& x : *made) extras_.push_back (x); listen(); } else { for (auto& x : *made) x.file.deleteFile(); error_ = error; } repaint(); });
        repaint();
    }
    void listen()
    {
        const auto [from, n] = span(); String e; mix_ = t().mix (from, n, e, which_, false, extras_); if (mix_ == nullptr) { error_ = e; repaint(); return; } auto found = std::make_shared<std::optional<float>>();
        job_ = std::make_unique<Job> ("Looking for the highest peak", [mix = mix_, found] (const Job::Go& go, String&) { *found = Tracks::peak (*mix, go); return found->has_value(); }, [this, found] (bool, const String&) { job_.reset(); peak_ = *found; write_.setEnabled (true); fit_.setVisible (over() > 0.0f); if (over() <= 0.0f) { fits_ = false; fit_.setToggleState (false, dontSendNotification); } repaint(); }); fit_.setVisible (false); repaint();
    }
    void where()
    {
        const auto folder = t().folder().getChildFile ("Exports"); folder.createDirectory(); chooser_ = std::make_unique<FileChooser> ("Export", folder.getChildFile (t().folder().getFileName() + ".wav"), "*.wav");
        chooser_->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [safe = SafePointer<ExportPage> (this)] (const FileChooser& c) { if (safe != nullptr && c.getResult() != File()) safe->write (c.getResult().withFileExtension ("wav")); });
    }
public:
    bool ready() const override { return peak_.has_value() && job_ == nullptr; } std::optional<float> peak() const override { return peak_; } void choose (unsigned which) override { which_ = which; look(); } String said() const override { return said_.isNotEmpty() ? said_ : error_; } void fit (bool on) override { fits_ = on; fit_.setToggleState (on, dontSendNotification); repaint(); }
    void write (const File& to) override
    {
        if (mix_ == nullptr || ! peak_) return; const float down = fits_ ? -over() : 0.0f; writing_ = true; write_.setEnabled (false); job_ = std::make_unique<Job> ("Writing the file", [mix = mix_, to, down] (const Job::Go& go, String& error) { return Tracks::write (*mix, to, down, error, go); }, [this, to] (bool ok, const String& error)
        {
            job_.reset(); writing_ = false; write_.setEnabled (true); if (ok) { said_ = "Written: " + to.getFileName(); o_.message ("Exported: " + to.getFileName(), "Show it", [to] { to.revealToUser(); }); } else { said_ = error; o_.message (error); } repaint();
        });
    }
private:
    void timerCallback() override { if (job_ != nullptr) repaint(); }

    RigEditor& o_; std::function<void()> close_; TextButton back_, release_, fit_, write_; theme::Segments range_; Rectangle<float> head_, span_, list_, side_, foot_; unsigned which_ = 0; int over_ = -1; bool fits_ = false, writing_ = false; std::optional<float> peak_; String error_, said_; std::shared_ptr<Tracks::Mix> mix_; std::vector<Tracks::Extra> extras_; std::unique_ptr<FileChooser> chooser_; std::unique_ptr<Job> job_;
};

// ==== the instrument that a track has to itself: the same surface as on the page Rig, but its dials belong to the song ====
class InstrumentPage : public Component
{
public:
    InstrumentPage (RigEditor& o, int track, std::function<void()> close, std::function<void()> changed) : o_ (o), track_ (track), close_ (std::move (close)), changed_ (std::move (changed))
    {
        setWantsKeyboardFocus (true); setTitle ("Sound"); const auto add = [this] (Button& b, const char* text, const char* tip, std::function<void()> fn) { b.setButtonText (text); b.setTooltip (tip); b.onClick = std::move (fn); b.setMouseClickGrabsKeyboardFocus (false); b.setWantsKeyboardFocus (false); addAndMakeVisible (b); };
        add (back_, "Back", "To the tracks", [this] { MessageManager::callAsync (close_); }); add (file_, "Load file", "A sound for this instrument", [this] { load(); }); add (undo_, "Undo", "Take back the last change", [this] { if (t().canUndo()) t().undo(); tell(); refresh(); }); def_ = o_.def (part().instrument.toStdString()); if (def_ == nullptr) return;
        device::Context x; x.def = def_; x.get = [this] (int p) { return value (p); }; x.set = [this] (int p, float v) { turn (p, v); }; x.menu = [this] (int p) { turn (p, def_->info.params[(size_t) p].def); refresh(); }; x.enabled = [] { return true; }; x.setEnabled = [] (bool) {};
        x.levelIn = [] { return 0.0f; }; x.levelOut = [this] { level_ = jmax (t().level (track_), level_ * 0.9f); return level_; }; x.readout = [] (const char*) { return std::numeric_limits<float>::quiet_NaN(); }; x.picture = [] (std::vector<float>&, std::vector<float>&) { return device::Context::Picture::none; };
        x.play = [this] (int note, float hard) { mr::NoteEvent e; e.kind = hard < 0.0f ? mr::NoteEvent::Kind::off : mr::NoteEvent::Kind::on; e.note = (unsigned char) note; e.value = jmax (0.0f, hard); o_.rig.playKey (e); if (hard >= 0.0f && ! o_.hears()) o_.noSound(); }; x.down = [this] (int note) { return o_.rig.keyDown (note); };
        device_ = device::DeviceView::create (std::move (x)); device_->title = fullName (def_->info); addAndMakeVisible (*device_); device_->toBack(); device_->onStart = [this] (int i) { play (i); }; file_.setVisible (kindOfFile().isNotEmpty()); setSize (800, 500); starts(); name();
    }
    void resized() override
    {
        auto a = getLocalBounds(); auto low = a.removeFromBottom (theme::control); a.removeFromBottom (theme::space::m); back_.setBounds (low.removeFromLeft (72)); low.removeFromLeft (theme::space::m); undo_.setBounds (low.removeFromLeft (72)); low.removeFromLeft (theme::space::m); if (file_.isVisible()) file_.setBounds (low.removeFromLeft (96)); foot_ = low.withTrimmedLeft (theme::space::l).toFloat(); surface_ = a.toFloat(); auto in = a.reduced (theme::pad);
        // Everything that has no dial of its own on the surface stands beside it, so that nothing of the instrument is out of reach.
        if (device_ == nullptr) return; const bool wide = in.getWidth() > 760; auto side = wide ? in.removeFromRight (300) : Rectangle<int>(); if (wide) in.removeFromRight (theme::space::l); // The light goes on behind them.
        device_->margin = { theme::pad, theme::pad, theme::pad, theme::pad + (wide ? 300 + theme::space::l : 0) }; device_->setBounds (a);
        if (rows_.empty()) for (const int i : device_->details()) { auto c = std::make_unique<ParamControl> (def_->info.params[(size_t) i], [this, i] (float v) { turn (i, v); }); c->setRow(); c->set (value (i)); c->setHue (theme::accent); inside_.addAndMakeVisible (*c); rows_.push_back ({ i, std::move (c) }); } if (view_.getParentComponent() == nullptr) { view_.setViewedComponent (&inside_, false); view_.setScrollBarsShown (true, false); view_.setScrollBarThickness (8); addAndMakeVisible (view_); }
        view_.setVisible (wide && ! rows_.empty()); view_.setBounds (side); for (size_t i = 0; i < rows_.size(); ++i) rows_[i].second->setBounds (0, (int) i * 38, jmax (1, side.getWidth() - 14), 36); inside_.setSize (jmax (1, side.getWidth() - 14), jmax (1, (int) rows_.size() * 38));
    }
    void paint (Graphics& g) override { g.fillAll (Colours::black); theme::sheet (g, surface_, theme::panelRadius); if (def_ == nullptr) theme::write (g, "The instrument of this track is not in this version. Its notes are kept", surface_, theme::heading(), theme::dim, Justification::centred); theme::write (g, said_, foot_, theme::body(), theme::faint, Justification::centredRight); }
    bool keyPressed (const KeyPress& k) override { if (k == KeyPress::escapeKey) { MessageManager::callAsync (close_); return true; } if (k == KeyPress ('z', ModifierKeys::commandModifier, 0)) { undo_.onClick(); return true; } return false; }

private:
    String kindOfFile() const { const auto& id = def_->info.id; return id == "synth.six-op" ? "*.syx" : id == "synth.wave-scan" || id == "synth.sample-keys" || id == "synth.cloud-keys" ? "*.wav" : ""; }
    Tracks& t() const { return o_.rig.studio(); } const song::NotePart& part() const { return t().state().tracks[(size_t) track_].notes; }
    float value (int p) const { const auto& s = part().settings; return p < (int) s.size() ? s[(size_t) p] : def_->info.params[(size_t) p].def; }
    std::vector<float> all() const { std::vector<float> v; for (int i = 0; i < (int) def_->info.params.size(); ++i) v.push_back (value (i)); return v; }
    void tell() { if (changed_) changed_(); }
    // A dial that is pulled is one step of undo, not a hundred.
    void turn (int p, float v) { const auto now = Time::getMillisecondCounter(); const bool same = p == last_ && now - when_ < 700; last_ = p; when_ = now; auto s = all(); s[(size_t) p] = v; t().edit ([&] (song::State& x) { x.tracks[(size_t) track_].notes.settings = s; }, same); if (device_ != nullptr) device_->start = -1; tell(); }
    void refresh() { if (device_ != nullptr) device_->refresh(); for (auto& [i, c] : rows_) c->set (value (i)); name(); }
    void name() { const auto r = part().resource; said_ = r.isNotEmpty() ? File (r).getFileName() : String ("Only this track plays it, beside the rig. Its notes are heard with it at once"); repaint(); }
    void starts()
    {
        sounds_.clear(); std::vector<device::DeviceView::Start> shown; const auto& info = def_->info; { std::vector<float> v; for (const auto& p : info.params) v.push_back (p.def); shown.push_back ({ "Default", "As the instrument comes", false }); sounds_.push_back (std::move (v)); }
        for (const auto* s : startsFor (info.id)) { std::vector<float> v; std::string why; if (! startValues (o_.rig.registry(), *s, v, why)) continue; shown.push_back ({ ui::text (s->name), ui::text (s->use), false }); sounds_.push_back (std::move (v)); } for (const auto& m : MyStarts::of (info).all) { shown.push_back ({ m.name, "Kept by you", true }); sounds_.push_back (m.values); } device_->starts = std::move (shown); device_->startsChanged();
    }
    void play (int i) { if (! isPositiveAndBelow (i, (int) sounds_.size())) return; t().edit ([&] (song::State& x) { x.tracks[(size_t) track_].notes.settings = sounds_[(size_t) i]; }); device_->start = i; last_ = -1; tell(); refresh(); }
    void load()
    {
        chooser_ = std::make_unique<FileChooser> ("Load a sound", File(), kindOfFile()); chooser_->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<InstrumentPage> (this)] (const FileChooser& c)
        {
            if (safe == nullptr || c.getResult() == File()) return; auto& p = *safe; const auto f = c.getResult(); std::string why; const auto e = Tracks::makeInstrument (p.part().instrument); if (e != nullptr) e->prepare (48000.0, 512); if (e == nullptr || ! e->loadResource (f.getFullPathName().toStdString(), why)) { p.o_.message ("Could not open. " + ui::text (why)); return; }
            p.t().edit ([&] (song::State& s) { s.tracks[(size_t) p.track_].notes.resource = f.getFullPathName(); }); p.tell(); p.name(); p.o_.message ("Loaded: " + f.getFileName());
        });
    }

    RigEditor& o_; const int track_; std::function<void()> close_, changed_; const mr::EffectDef* def_ = nullptr; std::unique_ptr<device::DeviceView> device_; TextButton back_, file_, undo_; Rectangle<float> foot_, surface_; Viewport view_; Component inside_; std::vector<std::pair<int, std::unique_ptr<ParamControl>>> rows_; std::vector<std::vector<float>> sounds_; std::unique_ptr<FileChooser> chooser_; String said_; float level_ = 0.0f; int last_ = -1; uint32 when_ = 0; double before_ = 0.0;
    VBlankAttachment frames_ { this, [this] { const double now = Time::getMillisecondCounterHiRes(); if (now - before_ < 14.0) return; const float dt = (float) jlimit (0.0, 0.05, (now - before_) / 1000.0); before_ = now; if (device_ != nullptr && isShowing()) device_->tick (dt); } };
};
} // namespace

std::unique_ptr<Component> makeExportPage (RigEditor& o, std::function<void()> close) { return std::make_unique<ExportPage> (o, std::move (close)); }
std::unique_ptr<Component> makeInstrumentPage (RigEditor& o, int track, std::function<void()> close, std::function<void()> changed) { return std::make_unique<InstrumentPage> (o, track, std::move (close), std::move (changed)); }
