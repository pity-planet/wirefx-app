// Two rigs on one's own playing: play a phrase once, it goes round, and A and B are heard on it in turn, equally loud.
// While the bar is open the two lists choose B. The rig and its history stay as they are until "Apply B"; "Cancel" has
// nothing to put back, because nothing was changed. The sound itself: Compare.h.
#include "ComparePanel.h"
#include "../Phrases.h"
#include "../Light.h"
#include "../PluginEditor.h"

using namespace juce;

namespace compare
{
File notesFile() { return RigProcessor::presetFolder().getSiblingFile ("Comparison notes.txt"); }

namespace
{
String clock (double s) { const int n = (int) s; return String (n / 60) + ":" + String (n % 60).paddedLeft ('0', 2); }
String decibels (float v) { return String (std::abs (v), 1) + " dB"; }
std::string plain (mr::RigState r) { r.name.clear(); return mr::toJson (r); }

// A or B: what it is, white when it is what one hears.
class EarKey : public Button
{
public:
    explicit EarKey (const String& letter) : Button (letter), letter_ (letter) { setWantsKeyboardFocus (false); }
    void show (const String& name, const String& note, float part = -1.0f) { if (name == name_ && note == note_ && part == part_) return; name_ = name; note_ = note; part_ = part; setTitle (letter_ + ", " + name); repaint(); }
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto a = getLocalBounds().toFloat(); const bool on = getToggleState(), can = isEnabled(); const float alpha = can ? 1.0f : 0.45f;
        theme::fill (g, a, theme::cardRadius, on ? theme::accent.darker (down ? 0.25f : over ? 0.08f : 0.0f) : theme::field (over && can, down && can)); auto in = a.reduced (14.0f, 6.0f);
        theme::write (g, letter_, in.removeFromLeft (24.0f), theme::title(), (on ? theme::night : theme::ink).withMultipliedAlpha (alpha)); in.removeFromLeft (6.0f);
        if (part_ >= 0.0f) { auto low = in.removeFromBottom (12.0f); theme::meter (g, low.withHeight (8.0f), part_); g.setColour (theme::ink); g.setFont (theme::bodyStrong()); g.drawFittedText (name_, in.toNearestInt(), Justification::centredLeft, 1, 0.85f); return; }
        const auto up = in.removeFromTop (in.getHeight() * 0.54f); g.setColour ((on ? theme::night : theme::ink).withMultipliedAlpha (alpha)); g.setFont (theme::bodyStrong()); g.drawFittedText (name_, up.toNearestInt(), Justification::centredLeft, 1, 0.85f);
        theme::write (g, note_, in, theme::caption(), (on ? theme::night : theme::dim).withMultipliedAlpha (alpha));
    }
private:
    const String letter_; String name_, note_; float part_ = -1.0f;
};

// The knobs of B, in a small window of their own: turning them changes B alone.
class Knobs : public Component
{
public:
    Knobs (RigEditor& o, Bar& bar) : owner_ (o), bar_ (bar)
    {
        const auto* c = bar.candidate(); addAndMakeVisible (which_); addAndMakeVisible (view_); view_.setViewedComponent (&inside_, false); view_.setScrollBarsShown (true, false); view_.setScrollBarThickness (6); which_.setTitle ("Effect of B");
        std::vector<const mr::BlockState*> order; if (c != nullptr) for (const auto& b : c->rig.blocks) if (const auto* d = o.def (b.effectId); d != nullptr && ! d->info.params.empty()) order.push_back (&b);
        std::stable_sort (order.begin(), order.end(), [] (auto* a, auto* b) { return a->cell.row * 100 + a->cell.column < b->cell.row * 100 + b->cell.column; });
        int first = 0; for (const auto* b : order) { ids_.push_back (b->id); which_.addItem (fullName (o.def (b->effectId)->info) + (b->enabled ? "" : ", off"), (int) ids_.size()); if (first == 0 && (c->block == b->id || (c->block == 0 && b->enabled && theme::familyOf (b->effectId) == "amp"))) first = (int) ids_.size(); }
        which_.onChange = [this] { fill(); }; setSize (360, 330); which_.setSelectedId (jmax (1, first), dontSendNotification); fill();
    }
    void resized() override { auto a = getLocalBounds().reduced (14, 12); a.removeFromTop (26); which_.setBounds (a.removeFromTop (34)); a.removeFromTop (8); view_.setBounds (a); inside_.setSize (jmax (1, view_.getWidth() - 10), (int) rows_.size() * 38); for (size_t i = 0; i < rows_.size(); ++i) rows_[i]->setBounds (0, (int) i * 38, inside_.getWidth(), 36); }
    void paint (Graphics& g) override { theme::write (g, "Knobs of B", getLocalBounds().reduced (14, 10).removeFromTop (22).toFloat(), theme::heading(), theme::ink); theme::write (g, "A stays as it is", getLocalBounds().reduced (14, 10).removeFromTop (22).toFloat(), theme::caption(), theme::faint, Justification::centredRight); }
private:
    void fill()
    {
        rows_.clear(); const auto* c = bar_.candidate(); const int k = which_.getSelectedId() - 1; if (c == nullptr || ! isPositiveAndBelow (k, (int) ids_.size())) return; const auto id = ids_[(size_t) k];
        for (const auto& b : c->rig.blocks) if (b.id == id) if (const auto* d = owner_.def (b.effectId)) for (int i = 0; i < (int) jmin (b.values.size(), d->info.params.size()); ++i)
        {
            auto r = std::make_unique<ParamControl> (d->info.params[(size_t) i], [safe = SafePointer<Bar> (&bar_), id, i] (float v) { if (safe != nullptr) safe->turn (id, i, v); }); r->setRow(); r->set (b.values[(size_t) i]); inside_.addAndMakeVisible (*r); rows_.push_back (std::move (r));
        }
        resized();
    }
    RigEditor& owner_; Bar& bar_; ComboBox which_; Viewport view_; Component inside_; std::vector<std::unique_ptr<ParamControl>> rows_; std::vector<mr::BlockId> ids_;
};

// A line of one's own about two candidates.
class Words : public Component
{
public:
    explicit Words (std::function<void (const String&)> done) : done_ (std::move (done))
    {
        text_.setFont (theme::body()); text_.setIndents (10, 9); text_.setInputRestrictions (200); text_.setTitle ("What is wrong with both"); save_.setButtonText ("Keep"); theme::role (save_, theme::Role::primary); addAndMakeVisible (text_); addAndMakeVisible (save_);
        text_.onReturnKey = save_.onClick = [this] { const auto t = text_.getText().trim(); if (t.isNotEmpty() && done_) done_ (t); if (auto* box = findParentComponentOfClass<CallOutBox>()) box->dismiss(); }; setSize (380, 96);
    }
    void visibilityChanged() override { if (isShowing()) text_.grabKeyboardFocus(); }
    void resized() override { auto a = getLocalBounds().reduced (14, 12); a.removeFromTop (26); a.setHeight (36); save_.setBounds (a.removeFromRight (70)); a.removeFromRight (8); text_.setBounds (a); }
    void paint (Graphics& g) override { theme::write (g, "What is wrong with both?", getLocalBounds().reduced (14, 10).removeFromTop (22).toFloat(), theme::heading(), theme::ink); theme::fill (g, text_.getBounds().toFloat(), theme::fieldRadius, theme::field()); }
private:
    TextEditor text_; TextButton save_; std::function<void (const String&)> done_;
};

} // namespace

const std::array<std::pair<Wrong, const char*>, 4>& wrongs() { static const std::array<std::pair<Wrong, const char*>, 4> all { { { Wrong::muddy, "The low end is muddy" }, { Wrong::sharp, "It is too sharp" }, { Wrong::weak, "It has no power" }, { Wrong::cut, "Notes are cut off" } } }; return all; }

std::vector<Idea> ideas (Wrong w, const mr::RigState& a, const mr::Registry& registry)
{
    std::vector<Idea> list; constexpr const char* eq = "filter.eq-param2"; const auto* tone = registry.find (eq);
    // The row that is heard first: its first effect and its last one.
    int row = -1; for (int r = 0; r < mr::kRows && row < 0; ++r) if (a.rows[(size_t) r].source != mr::RowSource::none) row = r;
    const mr::BlockState *first = nullptr, *last = nullptr, *amp = nullptr; for (const auto& b : a.blocks) if (b.cell.row == row) { if (first == nullptr || b.cell.column < first->cell.column) first = &b; if (last == nullptr || b.cell.column > last->cell.column) last = &b; if (b.enabled && theme::familyOf (b.effectId) == "amp" && amp == nullptr) amp = &b; }
    const auto equalizer = [&] (const char* name, const char* note, bool front, std::array<float, 4> db)
    {
        if (tone == nullptr || row < 0) return;
        list.push_back ({ name, note, [&registry, row, cell = front ? (first != nullptr ? first->cell : mr::Cell { row, 0 }) : (last != nullptr ? last->cell : mr::Cell { row, 0 }), front, db, any = first != nullptr] (mr::Engine& e)
        {
            const auto id = any ? e.insertBlock ("filter.eq-param2", cell, ! front) : e.addBlock ("filter.eq-param2", cell); if (id == 0) return id; int steps = 1; const char* names[] { "low", "lowMid", "highMid", "high" }; const auto& ps = registry.find ("filter.eq-param2")->info.params;
            for (size_t k = 0; k < 4; ++k) for (size_t i = 0; i < ps.size(); ++i) if (ps[i].id == names[k] && db[k] != 0.0f) { const auto r = e.revision(); e.setParameter (id, (int) i, jlimit (ps[i].min, ps[i].max, db[k])); steps += e.revision() != r; } e.joinSteps (steps); return id;
        } });
    };
    const auto knob = [&] (const mr::BlockState* b, const char* param, float by, const char* name)
    {
        const auto* d = b != nullptr ? registry.find (b->effectId) : nullptr; if (d == nullptr) return;
        for (size_t i = 0; i < jmin (d->info.params.size(), b->values.size()); ++i) if (const auto& p = d->info.params[i]; p.id == param && p.unit != mr::Unit::choice)
        {
            const float v = jlimit (p.min, p.max, b->values[i] + by * (p.max - p.min)); if (std::abs (v - b->values[i]) < 0.02f * (p.max - p.min)) return;
            list.push_back ({ name, "of " + fullName (d->info), [id = b->id, i, v] (mr::Engine& e) { const auto r = e.revision(); e.setParameter (id, (int) i, v); return e.revision() != r ? id : mr::BlockId (0); } }); return;
        }
    };
    switch (w)
    {
        case Wrong::muddy: equalizer ("Less low end", "equalizer behind the last effect", false, { -5.0f, -2.5f, 0.0f, 0.0f }); equalizer ("Less low end into the rig", "equalizer in front of everything", true, { -8.0f, -2.0f, 0.0f, 0.0f }); knob (amp, "bass", -0.25f, "Less bass"); break;
        case Wrong::sharp: equalizer ("Softer highs", "equalizer behind the last effect", false, { 0.0f, 0.0f, -2.0f, -5.0f }); knob (amp, "treble", -0.25f, "Less treble"); knob (amp, "presence", -0.30f, "Less presence"); break;
        case Wrong::weak:  equalizer ("More middle", "equalizer behind the last effect", false, { 0.0f, 3.0f, 2.5f, 0.0f }); knob (amp, "gain", -0.20f, "Less gain, so that the attack stands out"); break;
        case Wrong::cut:
            for (const auto& b : a.blocks) if (const String id (b.effectId); b.enabled && (id.contains ("gate") || id.contains ("expander") || id.contains ("shutter"))) if (const auto* d = registry.find (b.effectId)) list.push_back ({ "Without the gate", fullName (d->info) + " off", [id2 = b.id] (mr::Engine& e) { e.setEnabled (id2, false); return id2; } });
            if (registry.find ("dynamics.clean-comp") != nullptr && row >= 0) list.push_back ({ "Longer notes", "a compressor in front", [row, cell = first != nullptr ? first->cell : mr::Cell { row, 0 }, any = first != nullptr] (mr::Engine& e) { return any ? e.insertBlock ("dynamics.clean-comp", cell, false) : e.addBlock ("dynamics.clean-comp", cell); } });
            break;
    }
    return list;
}

namespace
{
// The first twenty seconds of a file from its first sound on, as an instrument plays it.
bool readPhrase (const File& f, double rate, bool toMic, Phrase& out, String& why)
{
    AudioFormatManager formats; formats.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (f)); if (r == nullptr || r->sampleRate < 8000.0 || r->lengthInSamples <= 0) { why = "This file cannot be read. Use WAV, AIFF or FLAC"; return false; }
    const auto most = (int64) (120.0 * r->sampleRate); AudioBuffer<float> b (2, (int) jmin (most, r->lengthInSamples)); r->read (&b, 0, b.getNumSamples(), 0, true, true); if (r->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
    std::vector<float> x ((size_t) b.getNumSamples()); float top = 0.0f; for (size_t i = 0; i < x.size(); ++i) { x[i] = 0.5f * (b.getSample (0, (int) i) + b.getSample (1, (int) i)); top = jmax (top, std::abs (x[i])); }
    if (top < 0.001f) { why = "This file is silent at its beginning"; return false; } size_t from = 0; while (from < x.size() && std::abs (x[from]) < jmin (0.0063f, top * 0.1f)) ++from; from -= jmin (from, (size_t) (0.05 * r->sampleRate));
    x.erase (x.begin(), x.begin() + (std::ptrdiff_t) from); if ((double) x.size() > kLongest * r->sampleRate) x.resize ((size_t) (kLongest * r->sampleRate));
    x = resampled (x, roundToInt (r->sampleRate), roundToInt (rate)); const int fade = jmin ((int) x.size(), (int) (0.006 * rate)); for (int i = 0; i < fade; ++i) { const float g = (float) i / (float) fade; x[(size_t) i] *= g; x[x.size() - 1 - (size_t) i] *= g; }
    out.rate = rate; for (auto& c : out.in) c.assign (x.size(), 0.0f); if (toMic) out.in[2] = std::move (x); else { out.in[1] = x; out.in[0] = std::move (x); } return true;
}

class ComparePanel : public Bar, private Thread
{
public:
    explicit ComparePanel (RigEditor& o) : Thread ("Reading a phrase"), owner_ (o)
    {
        setTitle ("Compare"); for (auto* b : std::initializer_list<Button*> { &a_, &b_, &again_, &live_, &file_, &now_, &adjust_, &neither_, &cancel_, &apply_, &made_, &both_ }) { b->setWantsKeyboardFocus (false); addChildComponent (b); }
        a_.setTooltip ("What is set now (A)"); b_.setTooltip ("The candidate (B)"); a_.onClick = [this] { listen (Ear::a); }; b_.onClick = [this] { listen (Ear::b); };
        again_.setButtonText ("New phrase"); again_.setTooltip ("Play another phrase. B stays"); again_.onClick = [this] { ask(); }; live_.setButtonText ("Play live"); live_.setTooltip ("Hear your instrument through A. Press again to go on with the phrase"); live_.onClick = [this] { listen (booth().chosen() == Ear::live ? before_ : Ear::live); };
        file_.setButtonText ("Use a file"); file_.setTooltip ("A plain recording in place of your playing, up to 20 seconds of it"); file_.onClick = [this] { choose(); }; now_.setButtonText ("Loop it now"); now_.setTooltip ("The phrase ends here"); theme::role (now_, theme::Role::primary); now_.onClick = [this] { booth().loopNow(); };
        adjust_.setButtonText ("Adjust B"); adjust_.setTooltip ("The knobs of B. A stays as it is"); adjust_.onClick = [this] { CallOutBox::launchAsynchronously (std::make_unique<Knobs> (owner_, *this), owner_.getLocalArea (this, adjust_.getBounds()), &owner_); };
        neither_.setButtonText ("Neither"); neither_.setTooltip ("Say what is wrong with both and get something to try"); neither_.onClick = [this] { menu(); }; for (auto* b : { &again_, &live_, &file_, &neither_, &adjust_ }) theme::role (*b, theme::Role::plain);
        made_.setButtonText ("Play one for me"); made_.setTooltip ("Eight seconds of plain strings, for when nobody has a hand free"); theme::role (made_, theme::Role::primary); made_.onClick = [this] { playMade(); };
        both_.setButtonText ("Compare A and B"); both_.setTooltip ("This phrase on what is set now and on something else, equally loud"); both_.onClick = [this] { begin(); };
        cancel_.setButtonText ("Cancel"); cancel_.setTooltip ("Nothing was changed, and nothing will be"); cancel_.onClick = [this] { if (free_) cancel ({}); else cancel ("Nothing was changed"); }; apply_.setButtonText ("Apply B"); apply_.setTooltip ("B becomes the rig. One undo brings A back"); theme::role (apply_, theme::Role::primary); apply_.onClick = [this] { apply(); };
    }
    ~ComparePanel() override { stopThread (8000); if (auto* b = owner_.rig.boothIfAny()) b->stop(); }

    bool running() const override { return running_; }
    const Candidate* candidate() const override { return candidate_ ? &*candidate_ : nullptr; }

    void begin() override
    {
        if (running_) { ask(); return; }
        // The phrase that goes round already is the one to compare on.
        if (free_ && booth().stage() == Stage::looping) { free_ = false; running_ = true; candidate_.reset(); looping(); arrange(); owner_.resized(); owner_.repaint(); return; } free_ = false;
        if (const auto why = busy(); why.isNotEmpty()) { owner_.message (why + ". Finish it first, then compare"); return; }
        if (owner_.rig.getSampleRate() <= 0.0) { owner_.noSound(); return; }
        candidate_.reset(); running_ = true; still_ = 0; blocks_ = owner_.rig.blocksPlayed(); setVisible (true); if (! ask()) return; owner_.resized(); owner_.repaint();
    }
    bool free() const override { return free_; }
    void beginFree() override
    {
        if (running_) return; if (free_) { cancel ({}); return; } if (const auto why = busy(); why.isNotEmpty()) { owner_.message (why + ". Finish it first"); return; } if (owner_.rig.getSampleRate() <= 0.0) { owner_.noSound(); return; }
        free_ = true; candidate_.reset(); still_ = 0; blocks_ = owner_.rig.blocksPlayed(); setVisible (true); Phrase p; if (phrases::last (owner_.rig.getSampleRate(), voice(), p) && booth().give (std::move (p))) { seen_ = Stage::off; said_ = {}; ours_ = false; } else if (! ask()) return; owner_.resized(); owner_.repaint();
    }
    void offer (Candidate c) override
    {
        if (! running_) return; candidate_ = std::move (c); said_ = {}; if (booth().chosen() != Ear::live) booth().hear (Ear::b); before_ = Ear::b; renderB(); arrange();
    }
    void offerEffect (const std::string& id, mr::Cell where, Spot spot) override
    {
        const auto* d = owner_.def (id); if (! running_ || d == nullptr) return; const auto* old = spot == Spot::here ? owner_.blockAt (where) : nullptr; const auto* was = old != nullptr ? owner_.def (old->effectId) : nullptr;
        Candidate c; c.name = fullName (d->info); c.note = was != nullptr ? "in place of " + fullName (was->info) : "added to A"; c.change = [this, id, where, spot] (mr::Engine& e) { return owner_.put (e, id, where, spot); }; c.apply = [this, id, where, spot] { owner_.place (id, where, spot); };
        if (! make (c)) { owner_.message ("This row is full. Use another row"); return; } offer (std::move (c));
    }
    void listen (Ear e) override
    {
        if (! running_ || booth().stage() != Stage::looping || (e == Ear::b && ! candidate_)) return;
        if (e != Ear::live) before_ = e; if (! hushed_) booth().hear (e); arrange();
    }
    void turn (mr::BlockId id, int param, float value) override
    {
        if (! candidate_) return; for (auto& b : candidate_->rig.blocks) if (b.id == id && isPositiveAndBelow (param, (int) b.values.size()) && b.values[(size_t) param] != value) { b.values[(size_t) param] = value; turned_ = true; turnedAt_ = Time::getMillisecondCounter(); }
    }
    bool take (const File& f) override
    {
        if (! (running_ || free_) || isThreadRunning()) return false; fileToRead_ = f; said_ = "Reading " + f.getFileName(); repaint(); startThread (Priority::low); return true;
    }
    void apply() override
    {
        if (! running_ || ! candidate_ || ! booth().ready (Side::b)) return; const auto c = std::move (*candidate_); const auto m = booth().matched(); finish(); if (! c.apply) return; c.apply();
        // What was turned on B belongs to it: in the same step of undo.
        owner_.rig.edit ([&] (mr::Engine& e)
        {
            int steps = 1; const auto now = e.state();
            for (const auto& w : c.rig.blocks) for (const auto& b : now.blocks) if (b.cell == w.cell && b.effectId == w.effectId) for (size_t i = 0; i < jmin (b.values.size(), w.values.size()); ++i) if (b.values[i] != w.values[i]) { const auto r = e.revision(); e.setParameter (b.id, (int) i, w.values[i]); steps += e.revision() != r; }
            if (steps > 1) e.joinSteps (steps);
        });
        owner_.refresh(); owner_.message (c.name + " plays now" + (std::abs (m.db) >= 0.5f ? ", " + decibels (m.db) + (m.db < 0.0f ? " louder" : " quieter") + " than in the comparison" : String()), "Undo", [safe = SafePointer<RigEditor> (&owner_)] { if (safe != nullptr) safe->undo(); });
    }
    void cancel (const String& why) override { if (! running_ && ! free_) return; finish(); if (why.isNotEmpty()) owner_.message (why); }

    void tick() override
    {
        if (! running_ && ! free_) return; auto& b = booth(); b.tick();
        if (b.broken()) { cancel (free_ ? "The sound device has changed, so the phrase ended" : "The sound device has changed, so the comparison ended. Nothing was changed"); return; } if (const auto why = busy(); why.isNotEmpty()) { cancel (why + (free_ ? ", so the phrase ended" : ", so the comparison ended")); return; }
        if (b.tooShort()) said_ = "That was too short. Play for at least a second"; const auto played = owner_.rig.blocksPlayed(); still_ = played == blocks_ ? still_ + 1 : 0; blocks_ = played;
        // The master belongs to what is heard. While the tuner mutes, the phrase is silent as well.
        const auto [master, mutes] = owner_.rig.edit ([] (mr::Engine& e) { return std::pair (e.globals().outputGainDb, e.tunerOn() && e.globals().tunerMutes); }); b.setMaster (master);
        if (! free_ && mutes && ! hushed_ && b.stage() == Stage::looping && b.chosen() != Ear::live) { hushed_ = true; b.hear (Ear::live); } else if (! mutes && hushed_) { hushed_ = false; b.hear (before_); }
        if (const auto s = b.stage(); s != seen_) { seen_ = s; if (s == Stage::looping) looping(); if (s == Stage::taking) said_ = {}; arrange(); }
        if (seen_ == Stage::looping && running_) { follow(); if (turned_ && Time::getMillisecondCounter() - turnedAt_ > 250) { turned_ = false; renderB(); } keys(); } repaint();
    }

    String text() const override
    {
        const auto* b = owner_.rig.boothIfAny(); if (b == nullptr || (! running_ && ! free_)) return {}; if (still_ > 45) return "No sound is running. Choose a device in Settings";
        if (seen_ != Stage::looping) return said_.isNotEmpty() ? said_ : seen_ == Stage::taking ? String ("It loops when you stop") : String ("It begins with your first note and loops when you stop");
        if (free_) return b->own() ? "You are playing. The phrase comes back when you stop" : "Change what you like, or just play: your own playing comes first";
        if (! candidate_) return "Choose a preset or an effect in the list. It becomes B, and A stays as it is";
        if (b->trouble (Side::b) == Trouble::missing) return "B needs " + b->why (Side::b) + ", which is not on this computer. You hear A"; if (b->trouble (Side::b) == Trouble::memory) return "There is not enough memory for B. You hear A";
        if (b->loading (Side::b)) return b->has (Side::b) ? "B is loading, you hear B as it was" : "B is loading, you hear A"; if (b->loading (Side::a)) return "A has changed and is loading"; if (hushed_) return "The tuner is on. The phrase goes on when it is off"; if (b->chosen() == Ear::live) return "You hear your instrument through A";
        const auto& m = b->matched(); using Is = Match::Is; if (m.is == Is::bSilent) return "B is silent on this phrase, so nothing is matched"; if (m.is == Is::aSilent) return "A is silent on this phrase, so nothing is matched";
        if (m.is == Is::noRoom) return "B is turned up by " + decibels (m.db) + ". More would clip: it stays " + decibels (m.off) + " quieter"; if (std::abs (m.db) < 0.05f) return "Equally loud, nothing had to be matched"; return "Equally loud: B is turned " + String (m.db < 0.0f ? "down" : "up") + " by " + decibels (m.db);
    }

    void resized() override { arrange(); }
    bool keyPressed (const KeyPress& k) override
    {
        if (! running_ || k.getModifiers().isAnyModifierKeyDown()) return false; const auto c = CharacterFunctions::toLowerCase (k.getTextCharacter());
        if (c == 'a' || c == 'b') { listen (c == 'a' ? Ear::a : Ear::b); return true; } return false;
    }
    void paint (Graphics& g) override
    {
        // One light: it lies under what is heard.
        const auto a = getLocalBounds().toFloat(); const auto* b = owner_.rig.boothIfAny(); if (b == nullptr) return; const bool loop = seen_ == Stage::looping; const auto heard = b->heard();
        const float x = ! loop || free_ || heard == Ear::live ? (float) left_.getCentreX() : heard == Ear::b ? (float) b_.getBounds().getCentreX() : (float) a_.getBounds().getCentreX(); theme::fill (g, a, theme::panelRadius, theme::card);
        light::surface (g, a, theme::panelRadius, light::Hue::sky, { x, a.getHeight() * 0.62f, a.getWidth() * 0.20f, a.getHeight() * 0.56f, 0.46f });

        auto left = left_.toFloat(); auto line = left.removeFromTop (16.0f);
        if (! loop)
        {
            const bool taking = seen_ == Stage::taking || seen_ == Stage::taken; if (taking) { theme::write (g, "Taking your phrase", line, theme::caption(), theme::dim); g.setColour (theme::record); g.fillEllipse (Rectangle<float> (8.0f, 8.0f).withCentre ({ line.getRight() - 6.0f, line.getCentreY() })); }
            else theme::write (g, "Your input", line, theme::caption(), theme::dim); left.removeFromTop (8.0f); if (taking) light::dots (g, clock (b->position()), left.removeFromTop (30.0f), theme::ink); else theme::meter (g, left.removeFromTop (12.0f), 1.0f + Decibels::gainToDecibels (jmax (owner_.rig.meters().input[0].load(), owner_.rig.meters().input[2].load()), -54.0f) / 54.0f);
            auto t = middle_.toFloat(); theme::write (g, taking ? "Play on" : "Play a phrase", t.removeFromTop (t.getHeight() * 0.54f), theme::title(), theme::ink, Justification::bottomLeft); g.setColour (said_.isNotEmpty() || still_ > 45 ? theme::ink : theme::dim); g.setFont (theme::body()); g.drawFittedText (text(), t.withTrimmedTop (4.0f).toNearestInt(), Justification::topLeft, 1, 0.8f); return;
        }
        theme::write (g, "Your playing", line, theme::caption(), theme::dim); { auto t = line; theme::write (g, clock (b->length()), t.removeFromRight (26.0f), theme::caption(), theme::faint, Justification::centredRight); light::dots (g, clock (b->position()), t.withSizeKeepingCentre (t.getWidth(), 11.0f), theme::ink, Justification::centredRight); }
        const auto wave = left.withTrimmedTop (2.0f).withHeight (24.0f); const double at = b->length() > 0.0 ? b->position() / b->length() : 0.0; const int n = (int) (wave.getWidth() / 4.0f);
        if (! marks_.empty()) for (int i = 0; i < n; ++i) { const float h = jmax (2.0f, wave.getHeight() * marks_[(size_t) i * marks_.size() / (size_t) n]); g.setColour (Colours::white.withAlpha (((double) i + 0.5) / n <= at ? 1.0f : 0.30f)); g.fillRect (wave.getX() + (float) i * 4.0f, wave.getCentreY() - h * 0.5f, 2.0f, h); }
        if (free_) { auto t = middle_.toFloat(); theme::write (g, b->own() ? "Your playing" : "Your phrase goes round", t.removeFromTop (t.getHeight() * 0.54f), theme::title(), theme::ink, Justification::bottomLeft); g.setColour (theme::dim); g.setFont (theme::body()); g.drawFittedText (text(), t.withTrimmedTop (4.0f).toNearestInt(), Justification::topLeft, 1, 0.8f); return; }
        g.setFont (theme::body()); g.setColour (candidate_ ? theme::ink : theme::dim); g.drawFittedText (said_.isNotEmpty() ? said_ : text(), line_, Justification::centredLeft, 1, 0.8f);
    }

private:
    Booth& booth() { return owner_.rig.booth(); }
    // Whatever is being recorded goes on, and a comparison would be in it.
    String busy()
    {
        if (owner_.rig.recorder.recording() || (owner_.rig.studioIfAny() != nullptr && owner_.rig.studioIfAny()->recording())) return "A recording is running"; using S = mr::Looper::State;
        return owner_.rig.edit ([] (mr::Engine& e) { for (int i = 0; i < mr::Looper::kTracks; ++i) if (const auto s = e.looper().status (i).state; s == S::recording || s == S::overdubbing) return true; return false; }) ? "The looper is recording" : "";
    }
    bool ask()
    {
        said_ = {}; seen_ = Stage::off; if (! booth().listen (owner_.rig.getSampleRate())) { finish(); owner_.message ("There is not enough memory for a comparison"); return false; } arrange(); return true;
    }
    void finish()
    {
        running_ = turned_ = hushed_ = free_ = false; candidate_.reset(); said_ = {}; seen_ = Stage::off; marks_.clear(); booth().stop(); setVisible (false); owner_.resized(); owner_.repaint();
    }

    void looping()
    {
        const auto p = booth().phrase(); marks_.assign (120, 0.0f); float top = 1.0e-6f; if (p != nullptr) { for (int i = 0; i < p->length(); ++i) { auto& m = marks_[(size_t) ((int64) i * (int64) marks_.size() / p->length())]; for (const auto& c : p->in) m = jmax (m, std::abs (c[(size_t) i])); top = jmax (top, m); } } for (auto& m : marks_) m = std::sqrt (m / top);
        if (p != nullptr && ! ours_) phrases::keep (*p); ours_ = false; said_ = {}; if (free_) { booth().hear (Ear::rig); return; } renderA(); before_ = candidate_ ? Ear::b : Ear::a; booth().hear (before_); if (candidate_) renderB(); else if (! owner_.showsPresets() && ! owner_.showsLibrary()) owner_.showPresets (true);
    }
    bool voice() const { const auto in = owner_.rig.inputs(); return in.instrument < 0 && in.mic >= 0; }
    void playMade()
    {
        if (voice()) { said_ = "For a voice sing a phrase of your own, or take a file"; repaint(); return; } const bool bass = owner_.rig.inputs().kind == mr::SourceKind::bass; auto p = phrases::made (owner_.rig.getSampleRate(), bass, jlimit (-24.0f, -8.0f, (float) owner_.rig.playedDb));
        if (booth().give (std::move (p))) { ours_ = true; seen_ = Stage::off; said_ = {}; } repaint();
    }
    mr::RigState current() { return owner_.rig.edit ([] (mr::Engine& e) { return e.state(); }); }
    mr::RigState timed (mr::RigState r) const { if (const double host = owner_.rig.hostTempo(); host > 0.0) r.bpm = host; r.levelsDb = owner_.rig.wantedLevels (r); r.keysDb = owner_.rig.wantedKeys (r); return r; }      // as it is played here: at the tempo of the DAW, and as loud
    void renderA() { base_ = current(); baseText_ = plain (base_); revision_ = owner_.rig.edit ([] (mr::Engine& e) { return e.revision(); }); changed_ = false; booth().set (Side::a, timed (base_), owner_.rig.edit ([] (mr::Engine& e) { return e.globals(); })); }
    void renderB() { if (candidate_ && booth().stage() == Stage::looping) booth().set (Side::b, timed (candidate_->rig), owner_.rig.edit ([] (mr::Engine& e) { return e.globals(); })); }
    // B out of A, on an engine that nobody hears. false: there is no place for it.
    bool make (Candidate& c)
    {
        mr::Engine trial (owner_.rig.registry()); trial.load (current()); c.block = c.change (trial); if (c.block == 0) return false; c.rig = trial.state(); return true;
    }
    // A pedal, a scene or the DAW may change the rig meanwhile. Then A is that, and a B made out of the old one is made again.
    void follow()
    {
        const auto now = owner_.rig.edit ([] (mr::Engine& e) { return e.revision(); }); if (now != revision_) { revision_ = now; changed_ = true; changedAt_ = Time::getMillisecondCounter(); } if (! changed_ || Time::getMillisecondCounter() - changedAt_ < 300) return; changed_ = false;
        if (plain (current()) == baseText_) return; renderA(); if (! candidate_ || ! candidate_->change) return;
        auto c = *candidate_; c.rig = {}; if (! make (c)) { candidate_.reset(); booth().drop(); before_ = Ear::a; said_ = "The rig has changed, and B has no place in it any more"; arrange(); return; }
        for (const auto& w : candidate_->rig.blocks) if (w.id == candidate_->block) for (auto& b : c.rig.blocks) if (b.id == c.block && b.effectId == w.effectId) b.values = w.values; candidate_ = std::move (c); renderB();
    }
    void menu()
    {
        const auto a = current(); PopupMenu m; m.addSectionHeader ("What is wrong with both?"); auto all = std::make_shared<std::vector<std::pair<String, Idea>>>();
        for (const auto& [w, name] : wrongs()) { PopupMenu sub; sub.addSectionHeader ("Something to try, not a diagnosis"); for (auto& i : ideas (w, a, owner_.rig.registry())) { all->push_back ({ name, i }); sub.addItem ((int) all->size(), i.name + ", " + i.note); } if (w == Wrong::cut) sub.addItem (1000, "Look at the gate in front of the rig"); sub.addSeparator(); sub.addItem (900 + (int) w, "Only note it down"); m.addSubMenu (name, sub); }
        m.addItem (1001, "In your own words..."); m.showMenuAsync (PopupMenu::Options().withTargetComponent (&neither_), [safe = SafePointer<ComparePanel> (this), all] (int r)
        {
            if (safe == nullptr || r == 0 || ! safe->running_) return; if (r == 1000) { safe->note ("Notes are cut off"); safe->owner_.openGate(); return; }
            if (r == 1001) { CallOutBox::launchAsynchronously (std::make_unique<Words> ([safe] (const String& t) { if (safe != nullptr) safe->note (t); }), safe->owner_.getLocalArea (safe, safe->neither_.getBounds()), &safe->owner_); return; }
            if (r >= 900) { safe->note (wrongs()[(size_t) r - 900].second); return; } const auto& [why, idea] = (*all)[(size_t) r - 1]; safe->note (why); safe->attempt (idea);
        });
    }
public:
    void attempt (const Idea& i) override
    {
        if (! running_ || booth().stage() != Stage::looping) return;
        Candidate c; c.name = i.name; c.note = i.note; c.change = i.change; c.apply = [this, change = i.change] { owner_.rig.edit ([&] (mr::Engine& e) { change (e); }); }; if (make (c)) offer (std::move (c)); else owner_.message ("This rig has no place for that");
    }
    // Beside the presets: what was heard, and what was wrong with it.
    void note (const String& why) override
    {
        const auto f = notesFile(); f.getParentDirectory().createDirectory(); const auto old = f.existsAsFile() ? f.loadFileAsString() : String ("What was wrong with both, as you noted it while comparing.\n\n");
        const bool ok = f.replaceWithText (old + Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M") + "   A: " + String::fromUTF8 (base_.name.c_str()) + "   B: " + (candidate_ ? candidate_->name : String ("none")) + "   " + why + "\n", false, false, "\n"); owner_.message (ok ? "Noted: " + why : "The note could not be written");
    }
private:

    void choose()
    {
        chooser_ = std::make_unique<FileChooser> ("A plain recording, without effects", File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac"); chooser_->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe = SafePointer<ComparePanel> (this)] (const FileChooser& c) { if (safe != nullptr && c.getResult().existsAsFile()) safe->take (c.getResult()); });
    }
    void run() override
    {
        auto p = std::make_shared<Phrase>(); String why; const auto in = owner_.rig.inputs(); try { readPhrase (fileToRead_, owner_.rig.getSampleRate(), in.instrument < 0 && in.mic >= 0, *p, why); } catch (const std::bad_alloc&) { why = "There is not enough memory for this file"; }
        MessageManager::callAsync ([safe = SafePointer<ComparePanel> (this), p, why] { if (safe == nullptr || (! safe->running_ && ! safe->free_)) return; safe->said_ = why; if (why.isEmpty()) { if (safe->booth().give (std::move (*p))) safe->seen_ = Stage::off; else safe->said_ = "This file is too short. At least one second is needed"; } safe->repaint(); });
    }

    void keys()
    {
        auto& b = booth(); const auto heard = b.heard(); a_.setToggleState (heard == Ear::a, dontSendNotification); b_.setToggleState (heard == Ear::b, dontSendNotification); live_.setToggleState (b.chosen() == Ear::live, dontSendNotification);
        a_.show (String::fromUTF8 (base_.name.c_str()), "What is set now"); const bool load = b.loading (Side::b); if (candidate_) b_.show (candidate_->name, candidate_->note, load ? b.progress (Side::b) : -1.0f); else b_.show ("Choose one in the list", "A preset or an effect");
        b_.setEnabled (candidate_.has_value()); apply_.setEnabled (b.ready (Side::b) && ! turned_); adjust_.setEnabled (candidate_.has_value()); neither_.setEnabled (candidate_.has_value());
    }
    void arrange()
    {
        const bool loop = seen_ == Stage::looping && (running_ || free_), slim = getWidth() < 1100; auto a = getLocalBounds().reduced (theme::space::l, theme::space::m); if (a.getWidth() < 300) return;
        for (auto* c : std::initializer_list<Component*> { &a_, &b_, &again_, &live_, &adjust_, &neither_, &apply_ }) c->setVisible (loop && running_); const bool on = running_ || free_; for (auto* c : { &file_, &made_ }) c->setVisible (on && ! loop && seen_ != Stage::taking); now_.setVisible (on && seen_ == Stage::taking); cancel_.setVisible (on); both_.setVisible (loop && free_); if (loop && free_) again_.setVisible (true); cancel_.setButtonText (free_ && loop ? "Stop" : "Cancel");
        auto right = a.removeFromRight (slim ? 176 : 196); a.removeFromRight (theme::space::l); left_ = a.removeFromLeft (slim ? 176 : 216); a.removeFromLeft (theme::space::xl); middle_ = a;
        const int h = (right.getHeight() - theme::space::s) / 2, w = (right.getWidth() - theme::space::s) / 2; auto up = right.removeFromTop (h), low = right.removeFromBottom (h);
        if (loop && running_) { adjust_.setBounds (up.removeFromLeft (w)); neither_.setBounds (up.removeFromRight (w)); cancel_.setBounds (low.removeFromLeft (w)); apply_.setBounds (low.removeFromRight (w)); } else { made_.setBounds (up); now_.setBounds (up); both_.setBounds (up); file_.setBounds (low.removeFromLeft (w)); cancel_.setBounds (seen_ == Stage::taking ? low.getUnion (file_.getBounds()) : low.removeFromRight (w)); }
        if (loop && free_) { again_.setBounds (file_.getBounds()); repaint(); return; }
        auto foot = left_; foot = foot.removeFromBottom (theme::controlSmall - 2); again_.setBounds (foot.removeFromLeft ((foot.getWidth() - theme::space::s) / 2)); live_.setBounds (foot.removeFromRight (again_.getWidth()));
        line_ = a.removeFromBottom (18); a.removeFromBottom (theme::space::xs); a_.setBounds (a.removeFromLeft ((a.getWidth() - theme::space::s) / 2)); b_.setBounds (a.removeFromRight (a_.getWidth())); if (loop && running_) keys(); repaint();
    }

    RigEditor& owner_; EarKey a_ { "A" }, b_ { "B" }; TextButton again_, live_, file_, now_, adjust_, neither_, cancel_, apply_, made_, both_; bool free_ = false, ours_ = false; Rectangle<int> left_, middle_, line_;
    std::optional<Candidate> candidate_; mr::RigState base_; std::string baseText_; uint64_t revision_ = 0; bool changed_ = false, running_ = false, turned_ = false, hushed_ = false; uint32 changedAt_ = 0, turnedAt_ = 0;
    Stage seen_ = Stage::off; Ear before_ = Ear::a; String said_; std::vector<float> marks_; File fileToRead_; std::unique_ptr<FileChooser> chooser_; uint32 blocks_ = 0; int still_ = 0;
};
} // namespace
} // namespace compare

std::unique_ptr<compare::Bar> makeComparePanel (RigEditor& o) { return std::make_unique<compare::ComparePanel> (o); }
