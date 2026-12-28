// Find a tone: a recording of a sound, a plain recording of the player's own playing, and three to five
// rigs that bring the one near to the other. Everything stays on this computer. The rig that plays is not
// touched until "Use this rig", and one undo brings it back. (Step 23, first stage)
#include "../Light.h"
#include "../Match.h"
#include "../PluginEditor.h"

using namespace juce;

namespace
{
const char* const kFiles = "*.wav;*.aif;*.aiff;*.flac";
constexpr double kLongest = 1200.0;                 // seconds of a file that are read

// A recording as a row of marks; a part of it is chosen by pulling over it.
class Strip : public Component, public SettableTooltipClient
{
public:
    std::function<void()> changed; double from = 0, to = 0, length = 0;
    void set (const match::Sound& s)
    {
        length = (double) s[0].size() / match::kRate; from = 0; to = length; peaks_.assign (400, 0.0f); if (s[0].empty()) { peaks_.clear(); repaint(); return; }
        float top = 1.0e-6f; for (size_t i = 0; i < s[0].size(); ++i) { auto& p = peaks_[i * peaks_.size() / s[0].size()]; p = jmax (p, std::abs (s[0][i])); top = jmax (top, p); } if (top > 0.001f) for (auto& p : peaks_) p /= top; repaint();
    }
    void paint (Graphics& g) override
    {
        const auto a = getLocalBounds().toFloat(); theme::fill (g, a, theme::fieldRadius, theme::field()); if (peaks_.empty()) return; const auto in = a.reduced (8.0f, 6.0f); const int n = (int) (in.getWidth() / 4.0f);
        for (int i = 0; i < n; ++i) { const double t = ((double) i + 0.5) / n * length; const float h = jmax (2.0f, in.getHeight() * peaks_[(size_t) i * peaks_.size() / (size_t) n]); g.setColour (Colours::white.withAlpha (t >= from && t <= to ? 1.0f : 0.26f)); g.fillRect (in.getX() + (float) i * 4.0f, in.getCentreY() - h * 0.5f, 2.0f, h); }
    }
    void mouseDown (const MouseEvent& e) override { start_ = time (e.x); }
    void mouseDrag (const MouseEvent& e) override { if (length <= 0 || e.getDistanceFromDragStart() < 4) return; from = jmin (start_, time (e.x)); to = jmax (start_, time (e.x)); repaint(); if (changed) changed(); }
    void mouseDoubleClick (const MouseEvent&) override { from = 0; to = length; repaint(); if (changed) changed(); }
private:
    double time (int x) const { return jlimit (0.0, length, (double) (x - 8) / jmax (1, getWidth() - 16) * length); }
    std::vector<float> peaks_; double start_ = 0;
};

match::Sound at48 (AudioBuffer<float>& b, double rate, const std::function<bool()>& stop)
{
    match::Sound s; for (size_t c = 0; c < 2; ++c) { const float* p = b.getReadPointer (jmin ((int) c, b.getNumChannels() - 1)); std::vector<float> x (p, p + b.getNumSamples()); s[c] = (int) rate == (int) match::kRate ? std::move (x) : resampled (x, (int) rate, (int) match::kRate, stop); } return s;
}
bool readPart (const File& f, int64 from, int64 length, AudioBuffer<float>& into, int at, float gain, String& why, const std::function<bool()>& stop)
{
    AudioFormatManager formats; formats.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (f)); if (r == nullptr) { why = "This file cannot be read. Use WAV, AIFF or FLAC."; return false; }
    AudioBuffer<float> b (2, 65536); for (int64 k = 0; k < length && ! stop(); k += 65536) { const int n = (int) jmin ((int64) 65536, length - k); b.clear(); r->read (&b, 0, n, from + k, true, true); if (r->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, n); for (int c = 0; c < 2; ++c) into.addFrom (c, at + (int) k, b, c, 0, n, gain); } return true;
}

class MatchPanel : public Panel, private Thread, private Timer
{
public:
    explicit MatchPanel (RigEditor& o) : Thread ("Reading a recording"), o_ (o)
    {
        for (int i = 0; i < 2; ++i)
        {
            auto& s = side_[(size_t) i]; s.file.setButtonText ("Choose a file"); s.file.onClick = [this, i] { choose (i); }; s.track.setButtonText ("From the studio"); s.track.onClick = [this, i] { tracks (i); }; s.strip.setTitle (i == 0 ? "The sound you want" : "Your own playing"); s.strip.setTooltip ("Pull over a part to use only that one. Double-click for all of it.");
            s.strip.changed = [this] { repaint(); }; for (auto* c : std::initializer_list<Component*> { &s.file, &s.track, &s.strip }) addAndMakeVisible (c);
        }
        what_.setItems ({ "Guitar", "Bass" }); what_.choose (0); what_.onPick = [this] (int i) { if (! search_.running()) what_.choose (i); };
        go_.setButtonText ("Find the tone"); theme::role (go_, theme::Role::primary); go_.onClick = [this] { if (search_.running()) { search_.cancel(); go_.setEnabled (false); } else find(); };
        hear_.setItems ({ "Off", "The recording", "My playing, plain", "My playing, this rig" }); hear_.choose (0); hear_.onPick = [this] (int i) { listen (i); };
        use_.setButtonText ("Use this rig"); theme::role (use_, theme::Role::primary); use_.onClick = [this] { apply(); }; for (auto* c : std::initializer_list<Component*> { &what_, &go_, &hear_, &use_ }) addAndMakeVisible (c); setTitle ("Find a tone"); update();
    }
    ~MatchPanel() override { giveBack(); signalThreadShouldExit(); stopThread (4000); search_.stop(); }

    void tick() override
    {
        if (! isVisible()) return; if (search_.running()) { repaint (status_); return; } match::Result r; if (! search_.take (r)) return;
        result_ = std::move (r); chosen_ = 0; say (result_.fault != match::Fault::none ? match::explain (result_.fault, result_.faultInDry) : result_.note); update();
    }
    void visibilityChanged() override { if (! isVisible()) { listen (0); } }

    void resized() override
    {
        auto r = getLocalBounds().reduced (theme::pad); r.removeFromTop (40); const int half = (r.getWidth() - theme::gutter) / 2; auto top = r.removeFromTop (132);
        for (int i = 0; i < 2; ++i) { auto a = i == 0 ? top.removeFromLeft (half) : top.removeFromRight (half); auto& s = side_[(size_t) i]; s.area = a; a.reduce (12, 10); a.removeFromTop (22); s.strip.setBounds (a.removeFromTop (46)); a.removeFromTop (8); s.file.setBounds (a.removeFromLeft (118).withHeight (theme::controlSmall)); a.removeFromLeft (8); s.track.setBounds (a.removeFromLeft (128).withHeight (theme::controlSmall)); a.removeFromLeft (10); s.note = a.withHeight (theme::controlSmall); }
        r.removeFromTop (12); auto line = r.removeFromTop (theme::control); what_.setBounds (line.removeFromLeft (170)); line.removeFromLeft (12); go_.setBounds (line.removeFromLeft (150)); line.removeFromLeft (16); status_ = line; r.removeFromTop (12);
        auto foot = r.removeFromBottom (theme::control); use_.setBounds (foot.removeFromRight (140)); foot.removeFromRight (12); hear_.setBounds (foot.withWidth (jmin (foot.getWidth(), 600))); r.removeFromBottom (12); list_ = r.removeFromLeft (jmax (300, r.getWidth() * 45 / 100)); r.removeFromLeft (theme::gutter); why_ = r;
    }
    void paint (Graphics& g) override
    {
        g.fillAll (theme::ground); auto head = getLocalBounds().reduced (theme::pad).removeFromTop (28).toFloat(); theme::write (g, "Find a tone", head, theme::title(), theme::ink); theme::write (g, "Both recordings stay on this computer", head, theme::caption(), theme::faint, Justification::centredRight);
        for (int i = 0; i < 2; ++i) { const auto& s = side_[(size_t) i]; theme::fill (g, s.area.toFloat(), theme::cardRadius, theme::card); theme::write (g, i == 0 ? "The sound you want" : "Your own playing, without effects", s.area.reduced (12, 8).removeFromTop (20).toFloat(), theme::bodyStrong(), theme::ink); theme::write (g, s.sound[0].empty() ? s.name : s.name + "  " + String (s.strip.to - s.strip.from, 1) + " s", s.note.toFloat(), theme::caption(), theme::faint); }
        auto st = status_.toFloat(); if (search_.running()) { theme::meter (g, st.removeFromLeft (jmin (260.0f, st.getWidth())), search_.progress()); } else { g.setFont (theme::body()); g.setColour (theme::dim); g.drawFittedText (text_, status_, Justification::centredLeft, 2, 0.9f); }
        for (int i = 0; i < (int) result_.found.size(); ++i)
        {
            const auto a = row (i); const bool on = i == chosen_; const auto& c = result_.found[(size_t) i]; theme::fill (g, a, theme::cardRadius, on ? theme::ink : theme::card); auto in = a.reduced (14.0f, 6.0f); const auto up = in.removeFromTop (in.getHeight() * 0.5f);
            theme::write (g, String (c.title), up, theme::bodyStrong(), on ? theme::night : theme::ink); theme::write (g, match::name (c.kind), up, theme::caption(), on ? theme::night : theme::faint, Justification::centredRight); theme::write (g, String (c.line), in, theme::caption(), on ? theme::night : theme::dim);
        }
        if (! isPositiveAndBelow (chosen_, (int) result_.found.size())) return; const auto& c = result_.found[(size_t) chosen_]; const auto card = why_.toFloat();
        light::surface (g, card, theme::cardRadius, light::Hue::sky, { card.getWidth() * 0.86f, card.getHeight() * 0.1f, card.getWidth() * 0.4f, card.getHeight() * 0.42f, 0.36f }); auto a = card.reduced (16.0f, 12.0f);
        curve (g, a.removeFromTop (jmin (110.0f, a.getHeight() * 0.36f)), c); a.removeFromTop (8.0f); const float h = jmin (38.0f, a.getHeight() / 6.0f);
        for (const auto& q : c.reasons) { auto r = a.removeFromTop (h); for (int k = 0; k < 3; ++k) { g.setColour (Colours::white.withAlpha (k <= q.near ? 1.0f : 0.26f)); g.fillRect (r.getX() + (float) k * 5.0f, r.getCentreY() - 6.0f, 2.0f, 12.0f); } r.removeFromLeft (24.0f); theme::write (g, String (q.what), r.removeFromLeft (150.0f), theme::body(), theme::ink); theme::write (g, String (q.measured), r, theme::caption(), theme::dim); }
        String chain; for (const auto& b : c.rig.blocks) if (const auto* d = o_.rig.registry().find (b.effectId)) chain << (chain.isEmpty() ? "" : "  >  ") << String::fromUTF8 (d->info.name.c_str()); g.setFont (theme::caption()); g.setColour (theme::ink); g.drawFittedText (chain, a.toNearestInt(), Justification::centredLeft, 2, 0.9f);
    }
    void mouseDown (const MouseEvent& e) override { for (int i = 0; i < (int) result_.found.size(); ++i) if (row (i).contains (e.position)) { chosen_ = i; if (hear_.chosen() == 3) listen (3); repaint(); } }
    bool keyPressed (const KeyPress& k) override { const int n = (int) result_.found.size(), by = k == KeyPress::downKey ? 1 : k == KeyPress::upKey ? -1 : 0; if (by == 0 || n == 0) return false; chosen_ = jlimit (0, n - 1, chosen_ + by); if (hear_.chosen() == 3) listen (3); repaint(); return true; }

    // For the test: what a file dialog would bring, and the end of the search.
    void bring (int i, match::Sound s, const String& name) { auto& x = side_[(size_t) i]; x.sound = std::move (s); x.name = name; x.strip.set (x.sound); result_ = {}; update(); }

private:
    struct Side { TextButton file, track; Strip strip; match::Sound sound; String name { "Nothing chosen" }; Rectangle<int> area, note; };
    Rectangle<float> row (int i) const { const float h = jmin (62.0f, ((float) list_.getHeight() - 4.0f * 6.0f) / 5.0f); return { (float) list_.getX(), (float) list_.getY() + (float) i * (h + 6.0f), (float) list_.getWidth(), h }; }
    void say (const String& t) { text_ = t; repaint(); }
    void update()
    {
        const bool busy = search_.running(), both = ! side_[0].sound[0].empty() && ! side_[1].sound[0].empty(), any = ! busy && ! result_.found.empty(); go_.setButtonText (busy ? "Stop" : "Find the tone"); go_.setEnabled (busy || both); use_.setVisible (any); hear_.setVisible (any); theme::role (go_, any ? theme::Role::plain : theme::Role::primary);
        for (auto& s : side_) { s.file.setEnabled (! busy); s.track.setEnabled (! busy); } if (! both && ! busy && text_.isEmpty()) text_ = "Choose both recordings. A part where the instrument plays alone works best."; repaint();
    }
    // Level over frequency: marks for what was wanted, a line for what this rig does.
    void curve (Graphics& g, Rectangle<float> a, const match::Candidate& c)
    {
        const auto y = [&] (float d) { return jlimit (a.getY() + 14.0f, a.getBottom(), a.getCentreY() + 6.0f - d * a.getHeight() / 60.0f); }; const auto x = [&] (int i) { return a.getX() + 4.0f + (a.getWidth() - 8.0f) * (float) i / (float) (match::kBands - 1); }; Path p;
        for (int i = 0; i < match::kBands; ++i) { g.setColour (Colours::white.withAlpha (0.4f)); g.fillRect (x (i) - 1.0f, y (result_.target.bands[(size_t) i]), 2.0f, a.getBottom() - y (result_.target.bands[(size_t) i])); const Point<float> q (x (i), y (c.tone.bands[(size_t) i])); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); } g.setColour (theme::ink); g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved)); theme::write (g, "Marks: the recording. Line: your playing, this rig", a.withHeight (12.0f), theme::caption(), theme::faint);
    }

    void choose (int i)
    {
        chooser_ = std::make_unique<FileChooser> (i == 0 ? "A recording of the sound you want" : "Your own playing, without effects", File::getSpecialLocation (File::userMusicDirectory), kFiles);
        chooser_->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<MatchPanel> (this), i] (const FileChooser& c) { if (safe != nullptr && c.getResult().existsAsFile()) safe->read (i, c.getResult()); });
    }
    void read (int i, const File& f)
    {
        load (i, f.getFileNameWithoutExtension(), [f] (match::Sound& out, String& why, const std::function<bool()>& stop) { AudioFormatManager formats; formats.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (f)); if (r == nullptr || r->sampleRate < 8000.0 || r->lengthInSamples <= 0) { why = "This file cannot be read. Use WAV, AIFF or FLAC."; return; } if ((double) r->lengthInSamples / r->sampleRate > kLongest) { why = "This file is longer than 20 minutes. Cut out the part first."; return; }
            const double rate = r->sampleRate; const int64 n = r->lengthInSamples; r.reset(); AudioBuffer<float> b (2, (int) n); b.clear(); if (readPart (f, 0, n, b, 0, 1.0f, why, stop)) out = at48 (b, rate, stop); });
    }
    // One track of the studio as it stands, without its neighbours: the cycle if there is one, else all of it.
    void tracks (int i)
    {
        auto* t = o_.rig.studioIfAny(); if (t == nullptr || ! t->isOpen()) { say ("No song is open in the studio. Record or bring in a track there first."); return; } PopupMenu m; for (int k = 0; k < song::kTracks; ++k) if (! t->state().tracks[(size_t) k].clips.empty()) m.addItem (k + 1, t->state().tracks[(size_t) k].name); if (m.getNumItems() == 0) { say ("The song in the studio has no recordings yet."); return; }
        const auto cycle = t->cycle(); if (cycle.second > cycle.first) m.addSectionHeader ("Only the part that repeats is taken");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (side_[(size_t) i].track), [safe = SafePointer<MatchPanel> (this), i] (int r)
        {
            auto* s = safe == nullptr ? nullptr : safe->o_.rig.studioIfAny(); if (r == 0 || s == nullptr || ! s->isOpen()) return; const auto state = s->state(); const auto track = state.tracks[(size_t) r - 1]; const auto folder = s->folder().getChildFile ("Audio"); auto [from, to] = s->cycle(); if (to <= from) { from = 0; to = 0; for (const auto& c : track.clips) to = jmax (to, c.end()); }
            safe->load (i, track.name, [state, track, folder, from = from, to = to] (match::Sound& out, String& why, const std::function<bool()>& stop) { if ((double) (to - from) / state.rate > kLongest) { why = "This part is longer than 20 minutes. Set the cycle around a shorter one."; return; } AudioBuffer<float> b (2, (int) jmax ((song::Frame) 1, to - from)); b.clear();
                for (const auto& c : track.clips) { const auto a = jmax (from, c.at), e = jmin (to, c.end()); if (e <= a || c.file < 0 || c.file >= (int) state.files.size()) continue; if (! readPart (folder.getChildFile (state.files[(size_t) c.file].name), c.from + a - c.at, e - a, b, (int) (a - from), Decibels::decibelsToGain (c.gainDb), why, stop)) return; } out = at48 (b, state.rate, stop); });
        });
    }
    using Reader = std::function<void (match::Sound&, String&, const std::function<bool()>&)>;
    void load (int i, const String& name, Reader reader) { if (isThreadRunning()) { say ("Still reading. One moment."); return; } listen (0); reader_ = std::move (reader); readSide_ = i; readName_ = name; say ("Reading " + name); startThread (Priority::low); }
    void run() override
    {
        auto s = std::make_shared<match::Sound>(); String why; try { reader_ (*s, why, [this] { return threadShouldExit(); }); } catch (...) { why = "There is not enough memory for this file."; } if (threadShouldExit()) return;
        MessageManager::callAsync ([safe = SafePointer<MatchPanel> (this), s, why, i = readSide_, name = readName_] { if (safe == nullptr) return; if (why.isNotEmpty()) { safe->say (why); return; } safe->text_ = {}; safe->bring (i, std::move (*s), name); });
    }
    match::Sound chosen (const Side& s) const { const auto a = (size_t) (s.strip.from * match::kRate), b = jmin (s.sound[0].size(), (size_t) (s.strip.to * match::kRate)); match::Sound o; if (b > a) for (size_t c = 0; c < 2; ++c) o[c].assign (s.sound[c].begin() + (std::ptrdiff_t) a, s.sound[c].begin() + (std::ptrdiff_t) jmin (s.sound[c].size(), b)); return o; }
    void find() { listen (0); result_ = {}; text_ = {}; search_.start (o_.rig.registry(), chosen (side_[0]), chosen (side_[1]), what_.chosen() == 1 ? match::Instrument::bass : match::Instrument::guitar); update(); }

    // Through the player of the app, beside the instrument. Its switches are put back afterwards; a file that was
    // loaded there has to be loaded again, which is said.
    void timerCallback() override { if (! isShowing()) listen (0); }         // another place of the window was opened: nothing goes on playing unseen
    void giveBack() { stopTimer(); if (! lent_) return; auto& r = o_.rig.recorder; r.setPlaying (false); r.setLooping (loop_); r.setThroughRig (through_); r.setGain (gain_); lent_ = false; temp_.deleteFile(); }
    void listen (int i)
    {
        giveBack(); hear_.choose (i); if (i <= 0 || result_.found.empty()) return; auto& r = o_.rig.recorder; if (r.recording() || r.playing()) { hear_.choose (0); say ("Stop the recorder and its player first."); return; }
        const auto& s = i == 1 ? result_.wanted : i == 2 ? result_.before : result_.found[(size_t) chosen_].heard; const auto before = r.length() > 0.0 ? r.fileName() : String(); temp_ = File::getSpecialLocation (File::tempDirectory).getNonexistentChildFile ("Found tone", ".wav"); String why; { std::unique_ptr<OutputStream> o (temp_.createOutputStream()); if (o == nullptr) { hear_.choose (0); say ("There is no room for a temporary file."); return; } auto w = WavAudioFormat().createWriterFor (o, AudioFormatWriterOptions().withSampleRate (match::kRate).withNumChannels (2).withBitsPerSample (24)); const float* p[] { s[0].data(), s[1].data() }; if (w == nullptr || ! w->writeFromFloatArrays (p, 2, (int) s[0].size())) { hear_.choose (0); say ("The sound could not be prepared."); return; } }
        const auto sound = Recorder::read (temp_, jmax (8000.0, o_.rig.getSampleRate()), why); loop_ = r.looping(); through_ = r.throughRig(); gain_ = r.gain(); if (sound == nullptr || ! r.take (sound)) { temp_.deleteFile(); hear_.choose (0); say (why.isNotEmpty() ? why : "The sound could not be played."); return; } r.setThroughRig (false); r.setLooping (true); r.setGain (0.0f); r.seek (0.0); r.setPlaying (true); lent_ = true; startTimerHz (5); if (before.isNotEmpty() && ! before.startsWith ("Found tone")) say (before + " had to leave the player for this. Load it again when you need it.");
    }
    void apply()
    {
        if (! isPositiveAndBelow (chosen_, (int) result_.found.size())) return; listen (0); auto rig = result_.found[(size_t) chosen_].rig; const auto name = String (rig.name); o_.rig.edit ([&] (mr::Engine& e) { e.load (std::move (rig), true); }); o_.refresh();
        o_.message (name + " plays now", "Undo", [safe = SafePointer<RigEditor> (&o_)] { if (safe != nullptr) safe->undo(); });
    }

    RigEditor& o_; std::array<Side, 2> side_; theme::Segments what_, hear_; TextButton go_, use_; Rectangle<int> status_, list_, why_; String text_; match::Search search_; match::Result result_; int chosen_ = 0;
    Reader reader_; int readSide_ = 0; String readName_; std::unique_ptr<FileChooser> chooser_; File temp_; bool lent_ = false, loop_ = false, through_ = false; float gain_ = 0.0f;
};
} // namespace

std::unique_ptr<Panel> makeMatchPanel (RigEditor& o) { return std::make_unique<MatchPanel> (o); }
