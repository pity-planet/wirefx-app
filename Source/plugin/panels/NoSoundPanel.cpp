// "No sound?": the way of the signal in one line below the top of the window, on every page. It listens while the
// player plays, marks the point at which the signal ends, says why in one sentence and offers one thing to do.
#include "../Light.h"
#include "../PluginEditor.h"
#include "../SignalPath.h"
#include "ComparePanel.h"

using namespace juce;

namespace
{
class NoSoundPanel : public Panel
{
public:
    explicit NoSoundPanel (RigEditor& o) : owner_ (o), watch_ (o.rig)
    {
        setTitle ("No sound?"); for (auto* b : { &do_, &again_, &close_ }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (*b); } theme::role (do_, theme::Role::primary);
        again_.setButtonText ("Listen again"); again_.setTooltip ("Forget what was heard and listen from here on"); again_.onClick = [this] { watch_.start(); tick(); }; close_.setButtonText ("Close"); close_.onClick = [this] { shut(); }; do_.onClick = [this] { act(); };
    }
    void open() override { watch_.start(); setVisible (true); tick(); }
    void tick() override
    {
        if (! isVisible()) return; watch_.tick(); const auto& f = watch_.finding(); const bool can = f.act != path::Act::none; if (do_.isVisible() != can) do_.setVisible (can); if (can) { do_.setButtonText (f.doing); do_.setEnabled (! owner_.locked()); do_.setTooltip (owner_.locked() ? "The stage is locked. Hold Unlock first" : ""); } repaint();
    }
    void resized() override
    {
        auto a = getLocalBounds().reduced (theme::space::l, theme::space::m); auto right = a.removeFromRight (196); a.removeFromRight (theme::space::l); way_ = a; const int h = (right.getHeight() - theme::space::s) / 2, w = (right.getWidth() - theme::space::s) / 2;
        do_.setBounds (right.removeFromTop (h)); auto low = right.removeFromBottom (h); again_.setBounds (low.removeFromLeft (w + 14)); low.removeFromLeft (theme::space::s); close_.setBounds (low);
    }
    void paint (Graphics& g) override
    {
        using path::Is; const auto a = getLocalBounds().toFloat(); const auto& f = watch_.finding(); const auto& steps = watch_.steps(); auto r = way_.toFloat(); const auto says = r.removeFromBottom (20.0f); const float each = r.getWidth() / (float) path::kPoints; const auto x = [&] (int i) { return r.getX() + each * (float) i + 7.0f; }; const float y = r.getY() + 8.0f; const int end = (int) f.at;
        // One light, where the signal ends.
        theme::fill (g, a, theme::panelRadius, theme::card); const bool stops = f.found && steps[(size_t) end].is == Is::ends; light::surface (g, a, theme::panelRadius, stops ? light::Hue::coral : light::Hue::teal, { x (end), a.getHeight() * 0.1f, a.getWidth() * 0.16f, a.getHeight() * 0.95f, f.found ? 0.42f : 0.26f });
        for (int i = 0; i < path::kPoints; ++i)
        {
            const auto& s = steps[(size_t) i]; const bool ok = s.is == Is::passes, bad = s.is == Is::ends; const Point<float> c (x (i), y);
            if (i + 1 < path::kPoints) { g.setColour (Colours::white.withAlpha (ok ? 0.9f : 0.26f)); g.fillRect (c.x + 12.0f, y - 1.0f, each - 24.0f, 2.0f); }
            if (ok) { g.setColour (theme::ink); g.fillEllipse (Rectangle<float> (12.0f, 12.0f).withCentre (c)); }
            else if (bad) { g.setColour (theme::alarm); g.fillEllipse (Rectangle<float> (16.0f, 16.0f).withCentre (c)); g.setColour (theme::night); for (const float k : { -1.0f, 1.0f }) g.drawLine (c.x - 3.2f, c.y - 3.2f * k, c.x + 3.2f, c.y + 3.2f * k, 1.9f); }
            else { g.setColour (Colours::white.withAlpha (i == end ? 0.95f : 0.4f)); g.drawEllipse (Rectangle<float> (11.0f, 11.0f).withCentre (c), 1.6f); }
            auto t = Rectangle<float> (c.x - 7.0f, y + 10.0f, each - 6.0f, 32.0f); theme::write (g, path::nameOf ((path::Point) i), t.removeFromTop (17.0f), theme::bodyStrong(), ok || bad || i == end ? theme::ink : theme::faint); theme::write (g, s.is == Is::open && i > end ? String ("not checked yet") : s.shown, t, theme::caption(), bad ? theme::alarm : ok || i == end ? theme::dim : theme::faint);
        }
        g.setFont (theme::bodyStrong()); g.setColour (theme::ink); g.drawFittedText (f.says, says.toNearestInt(), Justification::centredLeft, 1, 0.75f);
    }

private:
    void shut() { setVisible (false); owner_.resized(); owner_.repaint(); }
    void act()
    {
        using path::Act; const auto f = watch_.finding(); auto& rig = owner_.rig; const auto save = [] { if (standaloneApp().save) standaloneApp().save(); }; const auto safe = Component::SafePointer<RigEditor> (&owner_);
        const auto undo = [safe] { if (safe != nullptr) safe->undo(); }; const auto inputs = [&] (const InputChoice& c, const String& what, const String& back) { const auto old = rig.inputs(); rig.setInputs (c); save(); owner_.message (what, back, [safe, old] { if (safe != nullptr) { safe->rig.setInputs (old); if (standaloneApp().save) standaloneApp().save(); } }); };
        switch (f.act)
        {
            case Act::none: return;
            case Act::chooseDevice: case Act::chooseInput: case Act::chooseOutput: owner_.openSettings(); break;
            case Act::inputOn: if (standaloneApp().muteInput) standaloneApp().muteInput (false); save(); break;
            case Act::backToInstrument: rig.recorder.setPlaying (false); owner_.message ("The file has stopped", "Play it again", [safe] { if (safe != nullptr) safe->rig.recorder.setPlaying (true); }); break;
            case Act::stopSong: if (auto* s = rig.studioIfAny()) s->play (false); break;
            case Act::playLive: owner_.comparison().listen (compare::Ear::live); break;
            case Act::useSocket: { auto c = rig.inputs(); auto& to = c.instrument >= 0 ? c.instrument : c.mic; const int was = to; to = f.value; if (c.instrument == f.value && c.mic == f.value) c.mic = was; c.stereo = false; inputs (c, "Input " + String (f.value + 1) + " is used now", "Undo"); break; }
            case Act::gateOpen: { auto c = rig.inputs(); (f.value == 0 ? c.instrumentGate : c.micGate).on = false; inputs (c, "The gate is off. Its settings are kept", "Turn it on again"); break; }
            case Act::showBlock: if (const auto* b = owner_.block (f.block)) { Selection s; s.kind = Selection::Kind::block; s.block = b->id; s.cell = b->cell; owner_.select (s); } break;
            case Act::rowOut: case Act::rowHeard: case Act::soloOff:
                rig.edit ([&] (mr::Engine& e)
                {
                    int steps = 0; for (int r = 0; r < mr::kRows; ++r)
                    {
                        auto s = e.state().rows[(size_t) r]; const auto was = s; if (f.act == Act::soloOff) s.solo = false; else if (r == f.value) { if (f.act == Act::rowHeard) s.mute = false; else { s.sink = s.sink == mr::RowSink::send || s.sink == mr::RowSink::both ? mr::RowSink::both : mr::RowSink::main; if (s.outputDb <= -60.0f) s.outputDb = 0.0f; } }
                        if (! (s == was)) { e.setRow (r, s); ++steps; }
                    }
                    if (steps > 1) e.joinSteps (steps);
                });
                owner_.refresh(); owner_.message (f.act == Act::soloOff ? String ("No row is on solo any more") : "Row " + String (f.value + 1) + " is heard now", "Undo", undo); break;
            case Act::masterUp: case Act::tunerHeard:
            {
                const auto old = rig.edit ([] (mr::Engine& e) { return e.globals(); }); auto g = old; if (f.act == Act::masterUp) g.outputGainDb = -12.0f; else g.tunerMutes = false; rig.edit ([&] (mr::Engine& e) { e.setGlobals (g); }); owner_.refresh();
                owner_.message (f.act == Act::masterUp ? "The master stands at -12 dB" : "You hear yourself while tuning", "Undo", [safe, old] { if (safe != nullptr) { safe->rig.edit ([&] (mr::Engine& e) { e.setGlobals (old); }); safe->refresh(); } }); break;
            }
        }
        watch_.start(); tick();
    }

    RigEditor& owner_; path::Watch watch_; TextButton do_, again_, close_; Rectangle<int> way_;
};
} // namespace

std::unique_ptr<Panel> makeNoSoundPanel (RigEditor& o) { return std::make_unique<NoSoundPanel> (o); }
