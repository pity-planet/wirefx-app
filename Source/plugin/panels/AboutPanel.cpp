#include "AboutPanel.h"

#include "../Brand.h"
#include "../Posters.h"
#include "../Theme.h"
#include "../brand/Logo.h"

using namespace juce;
namespace
{
class About final : public Component
{
public:
    About (RigEditor& o, std::function<void()> back) : owner_ (o)
    {
        setTitle ("About"); setWantsKeyboardFocus (true); setOpaque (true);
        for (auto* b : { &back_, &copy_, &before_, &next_ }) { addAndMakeVisible (*b); b->setMouseClickGrabsKeyboardFocus (false); } theme::role (back_, theme::Role::bare);
        back_.setButtonText ("< Settings"); back_.onClick = std::move (back); copy_.setButtonText ("Copy details for a report"); copy_.setTooltip ("Version, system, audio device and preset, as text for a message"); copy_.onClick = [this] { SystemClipboard::copyTextToClipboard (details()); copy_.setButtonText ("Copied"); };
        before_.setButtonText ("<"); next_.setButtonText (">"); before_.setTitle ("Previous poster"); next_.setTitle ("Next poster"); before_.onClick = [this] { step (-1); }; next_.onClick = [this] { step (1); };
    }
    void resized() override
    {
        auto r = getLocalBounds(); back_.setBounds (r.removeFromTop (theme::control).removeFromLeft (110).translated (-12, 0)); r.removeFromTop (theme::space::m); r.removeFromBottom (theme::space::m);
        const bool wide = r.getWidth() >= 760; left_ = r.removeFromLeft (wide ? jlimit (340, 520, r.getWidth() * 42 / 100) : r.getWidth()); if (! wide) { right_ = {}; } else { r.removeFromLeft (theme::space::xxl); right_ = r; }
        before_.setVisible (wide); next_.setVisible (wide); if (wide) { auto foot = right_.removeFromBottom (theme::control); next_.setBounds (foot.removeFromRight (44)); foot.removeFromRight (theme::space::s); before_.setBounds (foot.removeFromRight (44)); name_ = foot; right_.removeFromBottom (theme::space::s); } line();
        copy_.setBounds (left_.getX(), left_.getY() + 222, 210, theme::control);
    }
    void paint (Graphics& g) override
    {
        using namespace theme; g.fillAll (ground); auto a = left_.toFloat(); const auto line = [&] (const String& s, float high, const Font& f, Colour c) { write (g, s, a.removeFromTop (high), f, c); };
        brand::drawName (g, a.removeFromTop (46.0f), ink); a.removeFromTop (14.0f); line (String (brand::version), 20.0f, bodyStrong(), ink); line ("Multi-effects for guitar, bass, voice and keys", 22.0f, body(), dim); a.removeFromTop (22.0f);
        const auto of = [&] (const char* what, brand::Mark m, const String& after) { auto row = a.removeFromTop (28.0f); write (g, what, row.removeFromLeft (92.0f), body(), faint); row.removeFromLeft (brand::drawMark (g, m, row.withSizeKeepingCentre (row.getWidth(), 24.0f)) + 14.0f); write (g, after, row, caption(), faint); a.removeFromTop (12.0f); };
        of ("Branch", brand::Mark::wire, "Multi-effects, hardware and software"); of ("Made by", brand::Mark::yhk, brand::rights()); a.setTop ((float) copy_.getBottom() + 26.0f);
        const auto words = [&] (const char* s, float gap) { const auto f = caption(); const auto lines = wrap (s, f, a.getWidth()); paragraph (g, s, a.removeFromTop (17.0f * (float) lines.size()), f, faint, 17.0f); a.removeFromTop (gap); };
        words ("Free software under the AGPL 3.0 or later: you may use it, change it and pass it on. The source comes on request.", 10.0f);
        words ("The names of devices say what an effect follows. They belong to their owners, who have nothing to do with this app.", 20.0f);
        // The other branches of the house, where there is room for all of them.
        if (a.getHeight() > 150.0f)
        {
            line ("More of yhk.", 28.0f, heading(), ink); a.removeFromTop (4.0f); struct Branch { brand::Mark mark; const char* what; }; static constexpr Branch all[] { { brand::Mark::web, "Projects" }, { brand::Mark::wild, "Open source" }, { brand::Mark::way, "A record of life" }, { brand::Mark::weave, "Writing, music, pictures" }, { brand::Mark::work, "The job" } };
            for (const auto& b : all) { if (a.getHeight() < 24.0f) break; auto row = a.removeFromTop (22.0f); brand::drawMark (g, b.mark, row.removeFromLeft (176.0f)); write (g, b.what, row, caption(), faint); a.removeFromTop (12.0f); }
        }
        if (! right_.isEmpty()) { brand::drawPoster (g, shown_, right_.toFloat()); write (g, brand::posterName (shown_), name_.toFloat(), bodyStrong(), ink); write (g, String (shown_ + 1) + " of " + String (brand::posters()), name_.toFloat().withTrimmedLeft (130.0f), body(), faint); }
    }
    void mouseUp (const MouseEvent& e) override { if (right_.contains (e.getPosition()) && ! e.mouseWasDraggedSinceMouseDown()) step (1); }
    bool keyPressed (const KeyPress& k) override { if (k == KeyPress::leftKey) step (-1); else if (k == KeyPress::rightKey) step (1); else if (k == KeyPress::escapeKey) back_.onClick(); else return false; return true; }

private:
    void step (int by) { const int n = brand::posters(); shown_ = (shown_ + by + n) % n; line(); repaint(); }
    // The name stands under the left edge of the poster and the arrows under its right one, whatever its shape.
    void line()
    {
        if (right_.isEmpty()) return; const auto& im = brand::poster (shown_); if (im.isNull()) return; const float k = jmin ((float) right_.getWidth() / (float) im.getWidth(), (float) right_.getHeight() / (float) im.getHeight()); auto foot = Rectangle<int> (roundToInt ((float) im.getWidth() * k), theme::control).withX (right_.getCentreX() - roundToInt ((float) im.getWidth() * k * 0.5f)).withY (right_.getBottom() + theme::space::s);
        next_.setBounds (foot.removeFromRight (44)); foot.removeFromRight (theme::space::s); before_.setBounds (foot.removeFromRight (44)); name_ = foot;
    }
    String details() const
    {
        StringArray s; s.add (String (brand::name) + " " + brand::version); s.add (SystemStats::getOperatingSystemName() + (SystemStats::isOperatingSystem64Bit() ? ", 64 bit" : "") + ", " + SystemStats::getCpuModel().trim() + ", " + String (SystemStats::getMemorySizeInMegabytes() / 1024) + " GB");
        if (auto* m = standaloneApp().devices) { if (auto* d = m->getCurrentAudioDevice()) s.add (d->getTypeName() + ": " + d->getName() + ", " + String (roundToInt (d->getCurrentSampleRate())) + " Hz, " + String (d->getCurrentBufferSizeSamples()) + " samples"); else s.add ("No audio device"); } else s.add (String (PluginHostType().getHostDescription()) + ", " + String (roundToInt (owner_.rig.getSampleRate())) + " Hz");
        s.add ("CPU " + String (roundToInt (owner_.rig.meters().cpu.load() * 100.0f)) + " %, preset " + String::fromUTF8 (owner_.state.name.c_str())); s.add ("What happened: "); return s.joinIntoString ("\r\n");
    }
    RigEditor& owner_; TextButton back_, copy_, before_, next_; Rectangle<int> left_, right_, name_; int shown_ = 0;
};
} // namespace

std::unique_ptr<Component> makeAbout (RigEditor& o, std::function<void()> back) { return std::make_unique<About> (o, std::move (back)); }
