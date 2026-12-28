// Where a set list is made: a sheet over the stage page with the songs in their order, and under
// them what belongs to the chosen one. Every change is saved at once and can be taken back.
#include "../PluginEditor.h"
#include "../SetList.h"

namespace
{
using namespace juce;
using theme::write;

class SetListPanel : public Panel
{
public:
    SetListPanel (RigEditor& e, std::function<void()> close) : o (e), set_ (setlist::playerFor (e.rig)), close_ (std::move (close))
    {
        setName ("Set list"); setWantsKeyboardFocus (true); addAndMakeVisible (view_); view_.setViewedComponent (&rows_, false); view_.setScrollBarsShown (true, false); view_.setScrollBarThickness (8); rows_.owner = this;
        const std::tuple<TextButton*, const char*, const char*> keys[] { { &add_, "Add", "Add a preset or a saved session" }, { &up_, "Up", "One place earlier" }, { &down_, "Down", "One place later" }, { &remove_, "Remove", "Take the song out of the list. The preset stays" },
            { &undo_, "Undo", "Take back the last change to the list" }, { &pedals_, "Pedals", "Choose the MIDI pedals for next and previous" }, { &scene_, "", "The scene the song begins with" }, { &done_, "Done", "" } };
        for (const auto& [b, text, tip] : keys) { b->setButtonText (text); b->setTooltip (tip); b->setWantsKeyboardFocus (false); addAndMakeVisible (*b); }
        theme::role (done_, theme::Role::bare); done_.onClick = [this] { leave(); if (close_) close_(); };
        for (auto* t : { &title_, &notes_, &bpm_ }) { t->setFont (theme::body()); t->setIndents (8, 8); addAndMakeVisible (*t); t->onReturnKey = [this] { leave(); }; t->onFocusLost = [this] { keep(); }; t->onEscapeKey = [this] { fill(); grabKeyboardFocus(); }; }
        title_.setName ("title"); title_.setInputRestrictions (80); notes_.setName ("notes"); notes_.setInputRestrictions (160); bpm_.setName ("bpm"); bpm_.setInputRestrictions (6, "0123456789.");
        title_.setTextToShowWhenEmpty ("Title", theme::faint); notes_.setTextToShowWhenEmpty ("Notes for you: capo 2, drop D, tacet until verse 2", theme::faint); bpm_.setTextToShowWhenEmpty ("As saved", theme::faint);
        add_.onClick = [this] { addMenu(); }; scene_.onClick = [this] { sceneMenu(); }; pedals_.onClick = [this] { pedalMenu(); };
        up_.onClick = [this] { move (-1); }; down_.onClick = [this] { move (1); }; undo_.onClick = [this] { set_->undo(); fill(); };
        remove_.onClick = [this] { const int i = chosen_; set_->change ([i] (setlist::List& l) { if (! isPositiveAndBelow (i, (int) l.songs.size())) return; l.songs.erase (l.songs.begin() + i); if (l.at >= i) --l.at; }); fill(); };
        fill();
    }
    void open() override { setVisible (true); toFront (true); chosen_ = jmax (0, set_->list().at); fill(); }
    void visibilityChanged() override { if (! isVisible()) { keep(); set_->stopLearning(); } }
    void tick() override
    {
        if (seen_ != set_->revision()) { seen_ = set_->revision(); const bool typing = title_.hasKeyboardFocus (true) || notes_.hasKeyboardFocus (true) || bpm_.hasKeyboardFocus (true); if (typing) { rows_.fit(); rows_.repaint(); } else fill(); }
        pedals_.setButtonText (set_->learning() ? "Press it" : "Pedals");
    }
    void addSong (const File& f)
    {
        setlist::Song s; s.source = f.getFullPathName(); s.title = f.isDirectory() ? f.getFileName() : f.getFileNameWithoutExtension(); const int at = jmin (chosen_ + 1, (int) set_->list().songs.size());
        set_->change ([&] (setlist::List& l) { l.songs.insert (l.songs.begin() + at, s); if (l.at >= at) ++l.at; }); chosen_ = at; fill();
    }
    void resized() override
    {
        using namespace theme; sheet_ = getLocalBounds().removeFromRight (jmin (560, getWidth())); auto a = sheet_.reduced (pad); auto head = a.removeFromTop (control); done_.setBounds (head.removeFromRight (64)); pedals_.setBounds (head.removeFromRight (90)); head_ = head; a.removeFromTop (space::m);
        auto foot = a.removeFromBottom (control); const int w = (foot.getWidth() - 4 * space::s) / 5; for (auto* b : { &add_, &up_, &down_, &remove_, &undo_ }) { b->setBounds (foot.removeFromLeft (w)); foot.removeFromLeft (space::s); } a.removeFromBottom (space::l);
        notes_.setBounds (a.removeFromBottom (control)); a.removeFromBottom (space::s); auto line = a.removeFromBottom (control); scene_.setBounds (line.removeFromRight (120)); line.removeFromRight (space::s); bpm_.setBounds (line.removeFromRight (90)); line.removeFromRight (space::s); title_.setBounds (line);
        labels_ = a.removeFromBottom (20); a.removeFromBottom (space::m); view_.setBounds (a); rows_.fit(); repaint();
    }
    void paint (Graphics& g) override
    {
        g.fillAll (theme::panel.withAlpha (0.55f)); theme::fill (g, sheet_.toFloat(), theme::panelRadius, theme::lift); write (g, "Set list", head_.toFloat(), theme::heading(), theme::ink);
        if (has()) for (auto* t : { &title_, &notes_, &bpm_ }) theme::fill (g, t->getBounds().toFloat(), theme::fieldRadius, theme::field());
        if (has()) { const auto l = labels_.toFloat(); for (const auto& [c, t] : { std::pair<Component*, const char*> (&title_, "Title"), { &bpm_, "Tempo" }, { &scene_, "Begins with" } }) write (g, t, l.withX ((float) c->getX()).withWidth ((float) c->getWidth()), theme::caption(), theme::dim); }
        else write (g, "Add the presets or sessions you play, in their order", view_.getBounds().toFloat(), theme::body(), theme::dim, Justification::centred);
    }
    void mouseDown (const MouseEvent& e) override { leave(); if (! sheet_.contains (e.getPosition()) && close_) close_(); }

private:
    struct Rows : Component
    {
        static constexpr int kRow = 52; SetListPanel* owner = nullptr; int over = -1;
        void fit() { setSize (jmax (10, owner->view_.getWidth() - 10), jmax (1, kRow * (int) owner->set_->list().songs.size())); }
        void paint (Graphics& g) override
        {
            const auto& l = owner->set_->list();
            for (int i = 0; i < (int) l.songs.size(); ++i)
            {
                auto a = Rectangle<int> (0, i * kRow, getWidth(), kRow - 4).toFloat(); const auto& s = l.songs[(size_t) i]; const bool on = i == owner->chosen_; if (on || i == over) theme::fill (g, a, theme::fieldRadius, on ? theme::accent : theme::field (true));
                const auto ink = on ? theme::night : theme::ink, dim = on ? theme::night.withAlpha (0.7f) : theme::dim; a = a.reduced (12.0f, 5.0f); write (g, String (i + 1), a.removeFromLeft (32.0f), theme::heading(), dim); if (i == l.at) write (g, "Playing", a.removeFromRight (60.0f), theme::caption(), dim, Justification::centredRight);
                StringArray more; if (s.bpm > 0.0) more.add (String (s.bpm, s.bpm == std::floor (s.bpm) ? 0 : 1) + " BPM"); if (s.scene >= 0) more.add ("Scene " + String (s.scene + 1)); if (s.notes.isNotEmpty()) more.add (s.notes);
                write (g, s.title, more.isEmpty() ? a : a.removeFromTop (20.0f), theme::bodyStrong(), ink); if (! more.isEmpty()) write (g, more.joinIntoString ("   "), a, theme::caption(), dim);
            }
        }
        void mouseMove (const MouseEvent& e) override { if (const int i = e.y / kRow; i != over) { over = i; repaint(); } }
        void mouseExit (const MouseEvent&) override { over = -1; repaint(); }
        void mouseDown (const MouseEvent& e) override { owner->leave(); if (const int i = e.y / kRow; isPositiveAndBelow (i, (int) owner->set_->list().songs.size())) { owner->chosen_ = i; owner->fill(); } }
        void mouseDoubleClick (const MouseEvent& e) override { owner->set_->go (e.y / kRow); }
    };
    bool has() const { return set_->song (chosen_) != nullptr; }
    void fill()
    {
        chosen_ = jlimit (0, jmax (0, (int) set_->list().songs.size() - 1), chosen_); const auto* s = set_->song (chosen_); seen_ = set_->revision(); shown_ = s != nullptr ? *s : setlist::Song();
        title_.setText (shown_.title, false); notes_.setText (shown_.notes, false); bpm_.setText (shown_.bpm > 0.0 ? String (shown_.bpm) : String(), false); scene_.setButtonText (shown_.scene < 0 ? String ("As saved") : "Scene " + String (shown_.scene + 1));
        for (Component* c : std::initializer_list<Component*> { &title_, &notes_, &bpm_, &scene_ }) c->setVisible (s != nullptr);
        up_.setEnabled (s != nullptr && chosen_ > 0); down_.setEnabled (s != nullptr && set_->song (chosen_ + 1) != nullptr); remove_.setEnabled (s != nullptr); undo_.setEnabled (set_->canUndo()); rows_.fit(); rows_.repaint(); repaint();
    }
    void leave() { keep(); if (title_.hasKeyboardFocus (true) || notes_.hasKeyboardFocus (true) || bpm_.hasKeyboardFocus (true)) grabKeyboardFocus(); }
    void keep()   // what was typed goes to the song it was typed for
    {
        const auto* s = set_->song (chosen_); if (s == nullptr || ! (*s == shown_)) return;
        auto n = *s; if (title_.getText().trim().isNotEmpty()) n.title = title_.getText().trim(); n.notes = notes_.getText().trim(); const double b = bpm_.getText().getDoubleValue(); n.bpm = b > 0.0 ? jlimit (20.0, 400.0, b) : 0.0;
        if (! (n == *s)) { set_->change ([&] (setlist::List& l) { l.songs[(size_t) chosen_] = n; }); fill(); }
    }
    void move (int by)
    {
        const int i = chosen_, to = i + by; if (set_->song (i) == nullptr || set_->song (to) == nullptr) return;
        set_->change ([&] (setlist::List& l) { std::swap (l.songs[(size_t) i], l.songs[(size_t) to]); if (l.at == i) l.at = to; else if (l.at == to) l.at = i; }); chosen_ = to; fill();
    }
    void sceneMenu()
    {
        PopupMenu m; m.addItem (1, "As saved", true, shown_.scene < 0); for (int i = 0; i < mr::kNumScenes; ++i) m.addItem (i + 2, "Scene " + String (i + 1), true, shown_.scene == i);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (scene_), [safe = SafePointer<SetListPanel> (this)] (int r) { if (safe == nullptr || r == 0 || ! safe->has()) return; safe->keep(); safe->set_->change ([&] (setlist::List& l) { l.songs[(size_t) safe->chosen_].scene = r - 2; }); safe->fill(); });
    }
    void pedalMenu()
    {
        if (set_->learning()) { set_->stopLearning(); return; }
        using P = setlist::Player::Pedal; PopupMenu m; const auto name = [this] (P p) { const int c = set_->pedal (p); return c < 0 ? String ("not set") : "CC " + String (c); };
        m.addItem (1, "Next song: " + name (P::next)); m.addItem (2, "Song before: " + name (P::previous)); m.addSeparator(); m.addItem (3, "Forget both", set_->pedal (P::next) >= 0 || set_->pedal (P::previous) >= 0); m.addSectionHeader ("Program change 1 to 128 takes that song");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (pedals_), [safe = SafePointer<SetListPanel> (this)] (int r) { if (safe == nullptr || r == 0) return; auto& s = *safe->set_; if (r == 3) { s.setPedal (P::next, -1); s.setPedal (P::previous, -1); } else { s.learn (r == 1 ? P::next : P::previous); safe->o.message ("Press the pedal now"); } });
    }
    void addMenu()
    {
        PopupMenu m; auto files = std::make_shared<Array<File>> (RigProcessor::presetFolder().findChildFiles (File::findFiles, true, "*.mrig")); files->sort(); PopupMenu mine; for (int i = 0; i < files->size(); ++i) mine.addItem (i + 10, (*files)[i].getFileNameWithoutExtension());
        m.addSubMenu ("My presets", mine, ! files->isEmpty()); m.addItem (1, "A preset file..."); m.addItem (2, "A saved session...");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (add_), [safe = SafePointer<SetListPanel> (this), files] (int r)
        {
            if (safe == nullptr || r == 0) return; if (r >= 10) { safe->addSong ((*files)[r - 10]); return; }
            const bool session = r == 2; safe->chooser_ = std::make_unique<FileChooser> (session ? "Choose the folder of a session" : "Choose a preset", RigProcessor::presetFolder(), session ? "" : "*.mrig");
            safe->chooser_->launchAsync (FileBrowserComponent::openMode | (session ? FileBrowserComponent::canSelectDirectories : FileBrowserComponent::canSelectFiles), [safe, session] (const FileChooser& c)
            {
                const auto f = c.getResult(); if (safe == nullptr || f == File()) return;
                if (session && ! f.getChildFile ("rig and drums.dat").existsAsFile()) { safe->o.message ("There is no session in this folder"); return; } safe->addSong (f);
            });
        });
    }

    RigEditor& o; std::shared_ptr<setlist::Player> set_; std::function<void()> close_; Viewport view_; Rows rows_; TextButton add_, up_, down_, remove_, undo_, pedals_, scene_, done_; TextEditor title_, notes_, bpm_;
    Rectangle<int> sheet_, head_, labels_; setlist::Song shown_; int chosen_ = 0; uint32 seen_ = 0; std::unique_ptr<FileChooser> chooser_;
};
}

std::unique_ptr<Panel> makeSetListPanel (RigEditor& e, std::function<void()> close) { return std::make_unique<SetListPanel> (e, std::move (close)); }
