// The DX7 kind from the inside. Operators: who bends whom, drawn as the instrument is wired just now; one of them is chosen, and
// its envelope, its level across the keyboard and its numbers stand beside it. Voice: the sounds, the slots of a file, and what
// belongs to all six. What is changed is kept with the rig and lies over the voice it was made of.
#include "Page.h"

#include "../../dsp/effects/synth/FmVoice.h"

using namespace juce;
using namespace mr::synth;

namespace device
{
namespace
{
class PageFm final : public Page
{
public:
    explicit PageFm (Context c) : Page (std::move (c), { "Operators", "Voice" }) {}

private:
    int sound() const { return choice ("sound"); } int slot() const { return jlimit (1, 32, roundToInt (value ("slot"))); }
    void look() { as<HasFmVoices> ([this] (HasFmVoices& f) { now_ = f.voiceOf (sound(), slot(), true); was_ = f.voiceOf (sound(), slot(), false); names_ = f.voicesOfFile(); for (int o = 0; o < 6; ++o) loud_[(size_t) o] = f.loudnessOf (o); }); }
    void read() override { std::string why; fromText (ctx.data ? ctx.data() : std::string(), edits_, why); look(); }
    // One number of the voice is another one now. A voice that is as it was leaves nothing behind.
    void change (const std::function<void (FmVoice&)>& to, bool drag)
    {
        look(); auto v = now_; to (v); auto all = edits_; std::erase_if (all, [this] (const FmEdit& e) { return e.sound == sound() && (sound() > 0 || e.slot == slot()); }); if (! v.sounds (was_)) { FmEdit e; e.sound = sound(); e.slot = slot(); e.print = printOf (was_); e.voice = v; all.push_back (e); } write (toText (all), drag);
    }
    int way() const { const int own = choice ("algorithm"); return own > 0 ? own - 1 : now_.algorithm; }
    FmOperator& op() { return now_.op[(size_t) op_]; } const FmOperator& op() const { return now_.op[(size_t) op_]; }

    // --- who bends whom: those that are heard stand at the bottom, whoever bends one stands above it
    void wire()
    {
        std::array<int, 6> row {}; std::array<float, 6> at {}; std::array<bool, 6> placed {}; const unsigned heard = HasFmVoices::heard (way()); float x = 0.0f; int rows = 1;
        const std::function<void (int, int)> put = [&] (int o, int up) { if (placed[(size_t) o]) return; placed[(size_t) o] = true; row[(size_t) o] = up; rows = jmax (rows, up + 1); const float from = x; float sum = 0.0f; int n = 0; for (int m = 0; m < 6; ++m) if ((HasFmVoices::wiring (way(), o) >> m & 1u) != 0 && ! placed[(size_t) m]) { put (m, up + 1); sum += at[(size_t) m]; ++n; } if (n == 0) { at[(size_t) o] = from; x = from + 1.0f; } else at[(size_t) o] = sum / (float) n; };
        for (int o = 0; o < 6; ++o) if ((heard >> o & 1u) != 0) put (o, 0); const float cw = jmin (88.0f, wires_.getWidth() / jmax (1.0f, x)), ch = jmin (84.0f, wires_.getHeight() / (float) jmax (rows, 2)), left = wires_.getCentreX() - cw * x * 0.5f;
        for (int o = 0; o < 6; ++o) box_[(size_t) o] = Rectangle<float> (jmin (62.0f, cw - 12.0f), jmin (46.0f, ch - 18.0f)).withCentre ({ left + cw * (at[(size_t) o] + 0.5f), wires_.getBottom() - 18.0f - ch * ((float) row[(size_t) o] + 0.42f) });
    }

    void place (Rectangle<float> a) override
    {
        look(); const float gap = 18.0f;
        if (part() == 0)
        {
            wires_ = a.removeFromLeft (a.getWidth() * 0.33f); a.removeFromLeft (gap); auto low = a.removeFromBottom (46.0f); a.removeFromBottom (12.0f); envelope_ = a.removeFromLeft (a.getWidth() * 0.56f); a.removeFromLeft (gap); scaling_ = a; wire(); lightAt = box_[(size_t) op_].getCentre(); lightSize = 150.0f;
            struct One { int field; const char* name; }; const One all[] { { 16, "Output" }, { 17, "Pitch" }, { 18, "Coarse" }, { 19, "Fine" }, { 20, "Detune" }, { 13, "Rate scaling" }, { 15, "Velocity" }, { 14, "Tremolo" } }; const float w = low.getWidth() / 8.0f;
            for (int i = 0; i < 8; ++i)
            {
                const int k = all[i].field; Field f; f.r = Rectangle<float> (low.getX() + w * (float) i, low.getY(), w - 6.0f, low.getHeight()); f.name = all[i].name; f.hi = kFmFields[k].most; f.home = fieldOf (was_.op[(size_t) op_], k); f.get = [this, k] { return (int) fieldOf (op(), k); }; f.put = [this, k] (int v, bool drag) { change ([this, k, v] (FmVoice& x) { fieldOf (x.op[(size_t) op_], k) = (uint8_t) v; }, drag); };
                if (k == 20) f.show = [] (int v) { return (v > 7 ? "+" : "") + String (v - 7); }; if (k == 17) f.show = [] (int v) { return String (v != 0 ? "Fixed" : "Ratio"); };
                if (k == 18) f.show = [this] (int v) { return op().fixed != 0 ? String (roundToInt (std::pow (10.0, v & 3))) + " Hz" : v == 0 ? String ("0.50") : String (v) + ".00"; }; field (std::move (f));
            }
            word (Rectangle<float> (64.0f, 22.0f).withPosition (scaling_.getX(), scaling_.getY()), "", [this] { change ([this] (FmVoice& v) { auto& c = v.op[(size_t) op_].leftCurve; c = (uint8_t) ((c + 1) & 3); }, false); }); word (Rectangle<float> (64.0f, 22.0f).withPosition (scaling_.getRight() - 64.0f, scaling_.getY()), "", [this] { change ([this] (FmVoice& v) { auto& c = v.op[(size_t) op_].rightCurve; c = (uint8_t) ((c + 1) & 3); }, false); });
            return;
        }
        auto left = a.removeFromLeft (a.getWidth() * 0.54f); a.removeFromLeft (gap); auto head = left.removeFromTop (30.0f); left.removeFromTop (12.0f); keys ("sound", head.removeFromLeft (jmin (190.0f, head.getWidth() * 0.4f)), false); head.removeFromLeft (8.0f);
        const auto press_ = [&] (const String& t, float w, std::function<void()> go, const String& tip) { word (head.removeFromLeft (w).withSizeKeepingCentre (w, 28.0f), t, std::move (go), {}, tip); head.removeFromLeft (6.0f); };
        press_ ("Load .syx", 82.0f, [this] { ctx.choose ("Load DX7 voices", "*.syx", false, [this] (const StringArray& f) { const auto why = takeFiles (ctx, f, 0); ctx.tell (why.isEmpty() ? "Loaded: " + File (f[0]).getFileName() : why); again(); }); }, "One voice or a bank of 32");
        press_ ("Save voice", 84.0f, [this] { save(); }, "This voice as a file that the original reads"); press_ ("As it was", 78.0f, [this] { change ([this] (FmVoice& v) { v = was_; }, false); again(); }, "Takes back every change of this voice");
        slots_ = left; const float ch = left.getHeight() / 8.0f, cw = left.getWidth() / 4.0f; for (int i = 0; i < (int) names_.size() && i < 32; ++i) word (Rectangle<float> (left.getX() + cw * (float) (i / 8), left.getY() + ch * (float) (i % 8), cw - 6.0f, jmin (24.0f, ch - 3.0f)), String (i + 1) + "  " + String (names_[(size_t) i]).trim(), [this, i] { set ("sound", 0.0f); set ("slot", (float) (i + 1)); again(); }, [this, i] { return sound() == 0 && slot() == i + 1; });
        if (names_.empty()) { const auto& own = ctx.params()[(size_t) id ("sound")].choices; for (int i = 1; i < (int) own.size(); ++i) word (Rectangle<float> (left.getX() + cw * (float) ((i - 1) / 6), left.getY() + 38.0f + (ch * 8.0f - 38.0f) / 6.0f * (float) ((i - 1) % 6), cw - 6.0f, jmin (24.0f, ch - 1.0f)), text (own[(size_t) i]), [this, i] { set ("sound", (float) i); again(); }, [this, i] { return sound() == i; }); }
        const float w = a.getWidth() / 4.0f; bend_ = a.removeFromTop (a.getHeight() - 3.0f * 50.0f - 8.0f); a.removeFromTop (8.0f); const int all[] { 8, 9, 10, 18, 11, 12, 16, 15, 13, 17, 14 };
        for (int i = 0; i < 11; ++i)
        {
            const int k = all[i]; Field f; f.r = Rectangle<float> (a.getX() + w * (float) (i % 4), a.getY() + 50.0f * (float) (i / 4), w - 6.0f, 46.0f); f.name = kFmCommon[k].name; f.hi = kFmCommon[k].most; f.home = commonOf (was_, k); f.get = [this, k] { return k == 8 ? way() : (int) commonOf (now_, k); };
            f.put = [this, k] (int v, bool drag) { if (k == 8 && choice ("algorithm") > 0) { set ("algorithm", 0.0f); drag = false; } change ([k, v] (FmVoice& x) { commonOf (x, k) = (uint8_t) v; }, drag); };
            if (k == 8) f.show = [] (int v) { return String (v + 1); }; if (k == 18) f.show = [] (int v) { return (v > 24 ? "+" : "") + String (v - 24) + " st"; }; if (k == 10 || k == 15) f.show = [] (int v) { return String (v != 0 ? "On" : "Off"); }; if (k == 16) f.show = [] (int v) { static const char* const n[] { "Triangle", "Saw down", "Saw up", "Square", "Sine", "Random" }; return String (n[jlimit (0, 5, v)]); }; field (std::move (f));
        }
    }
    void save()
    {
        look(); auto c = std::make_shared<FileChooser> ("Save this voice", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (File::createLegalFileName (String (now_.name).trim().isEmpty() ? String ("Voice") : String (now_.name).trim()) + ".syx"), "*.syx");
        c->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [c, safe = SafePointer<PageFm> (this)] (const FileChooser& f) { if (safe == nullptr || f.getResult() == File()) return; const auto d = toSyx (safe->now_); const bool ok = f.getResult().withFileExtension ("syx").replaceWithData (d.data(), d.size()); if (safe->ctx.tell) safe->ctx.tell (ok ? "Saved: " + f.getResult().getFileName() : String ("This voice could not be saved. Check the disk")); });
    }

    // --- the envelope: rates go sideways, levels up
    static constexpr float kWide[4] { 0.24f, 0.24f, 0.24f, 0.20f };
    Point<float> stage (const std::array<uint8_t, 4>& r, const std::array<uint8_t, 4>& l, int i, Rectangle<float> a) const { float x = a.getX(); for (int k = 0; k <= i; ++k) { x += a.getWidth() * kWide[k] * (0.06f + 0.94f * (99.0f - (float) r[(size_t) k]) / 99.0f); if (k == 2 && i == 3) x = jmax (x, a.getX() + a.getWidth() * 0.62f); } return { x, a.getBottom() - a.getHeight() * (float) l[(size_t) i] / 99.0f }; }
    void bars (Graphics& g, Rectangle<float> a, const std::array<uint8_t, 4>& r, const std::array<uint8_t, 4>& l, int chosen) const
    {
        ground (g, a.expanded (10.0f, 8.0f)); Path p; p.startNewSubPath (a.getX(), a.getBottom() - a.getHeight() * (float) l[3] / 99.0f); for (int i = 0; i < 4; ++i) { const auto q = stage (r, l, i, a); if (i == 3) p.lineTo (jmax (p.getCurrentPosition().x, a.getX() + a.getWidth() * 0.62f), p.getCurrentPosition().y); p.lineTo (q); } g.setColour (pale()); g.strokePath (p, PathStrokeType (2.2f, PathStrokeType::curved, PathStrokeType::rounded)); g.setColour (white (0.16f)); g.fillRect (a.getX() + a.getWidth() * 0.62f, a.getY(), 1.0f, a.getHeight());
        for (int i = 0; i < 4; ++i) { const auto q = stage (r, l, i, a); grip (g, q, i == chosen); } const auto w = a.withHeight (14.0f).translated (0.0f, -3.0f); if (chosen >= 0) name (g, w, "Rate " + String (chosen + 1) + "  " + String ((int) r[(size_t) chosen]) + "     Level " + String (chosen + 1) + "  " + String ((int) l[(size_t) chosen]), Justification::centredRight, true);
    }
    float across (int key) const { const int away = key - (op().breakPoint + 21), group = (std::abs (away) + 1) / 3; if (group == 0) return 0.0f; const int c = away < 0 ? op().leftCurve : op().rightCurve; const float d = (float) (away < 0 ? op().leftDepth : op().rightDepth) / 99.0f, s = c == 0 || c == 3 ? 7.31f * (float) group : 3.0f * (std::exp2 (0.25f * (float) group) - 1.0f); return (c >= 2 ? 1.0f : -1.0f) * d * jmin (s, 99.0f) / 99.0f; }
    float keyAt (float x) const { return jmap (x, scaling_.getX(), scaling_.getRight(), 21.0f, 120.0f); } float xOf (float key) const { return jmap (key, 21.0f, 120.0f, scaling_.getX(), scaling_.getRight()); }

    void draw (Graphics& g) override
    {
        if (part() == 0)
        {
            const unsigned heard = HasFmVoices::heard (way()); const auto [from, to] = HasFmVoices::loop (way());
            for (int o = 0; o < 6; ++o) for (int m = 0; m < 6; ++m) if ((HasFmVoices::wiring (way(), o) >> m & 1u) != 0) { const auto a = box_[(size_t) m], b = box_[(size_t) o]; Path p; p.startNewSubPath (a.getCentreX(), a.getBottom()); const float half = (a.getBottom() + b.getY()) * 0.5f; p.lineTo (a.getCentreX(), half); p.lineTo (b.getCentreX(), half); p.lineTo (b.getCentreX(), b.getY()); g.setColour (pale (0.35f + 0.65f * jlimit (0.0f, 1.0f, loud_[(size_t) m] * 1.4f))); g.strokePath (p, PathStrokeType (2.0f, PathStrokeType::curved)); }
            { const auto a = box_[(size_t) from], b = box_[(size_t) to]; const float x = jmax (a.getRight(), b.getRight()) + 9.0f; Path p; p.startNewSubPath (a.getCentreX(), a.getBottom()); p.lineTo (a.getCentreX(), a.getBottom() + 6.0f); p.lineTo (x, a.getBottom() + 6.0f); p.lineTo (x, b.getY() - 6.0f); p.lineTo (b.getCentreX(), b.getY() - 6.0f); p.lineTo (b.getCentreX(), b.getY()); const int fb = jlimit (0, 7, now_.feedback + roundToInt (value ("feedback"))); g.setColour (pale (fb > 0 ? 0.8f : 0.25f)); g.strokePath (p, PathStrokeType (1.5f)); name (g, Rectangle<float> (18.0f, 12.0f).withPosition (x + 3.0f, b.getCentreY() - 6.0f), String (fb)); }
            float low = 0.0f; for (int o = 0; o < 6; ++o) if ((heard >> o & 1u) != 0) { const auto a = box_[(size_t) o]; low = jmax (low, a.getBottom()); } for (int o = 0; o < 6; ++o) if ((heard >> o & 1u) != 0) { const auto a = box_[(size_t) o]; g.setColour (white (0.35f + 0.65f * jlimit (0.0f, 1.0f, loud_[(size_t) o] * 1.4f))); g.fillRect (a.getCentreX() - 1.0f, a.getBottom(), 2.0f, low + 14.0f - a.getBottom()); } g.setColour (white (0.5f)); g.fillRect (wires_.getX() + 10.0f, low + 14.0f, wires_.getWidth() - 20.0f, 2.0f);
            for (int o = 0; o < 6; ++o)
            {
                const auto a = box_[(size_t) o]; const bool here = o == op_, plays = value (("op" + String (o + 1) + "-on").toRawUTF8()) > 0.5f; const auto& x = now_.op[(size_t) o]; theme::fill (g, a, 9.0f, theme::ground); theme::fill (g, a, 9.0f, here ? white() : Colours::white.withAlpha (plays ? 0.16f : 0.06f)); const auto c = here ? theme::night : white (plays ? 1.0f : 0.45f);
                theme::write (g, String (o + 1), a.withTrimmedBottom (a.getHeight() * 0.40f), theme::strong (15.0f), c, Justification::centred); const auto t = ! plays ? String ("off") : x.fixed != 0 ? String (roundToInt (std::pow (10.0, (x.coarse & 3) + 0.01 * x.fine))) + " Hz" : String ((x.coarse == 0 ? 0.5 : (double) x.coarse) * (1.0 + 0.01 * x.fine), 2); theme::write (g, t, a.withTrimmedTop (a.getHeight() * 0.50f), theme::font (10.5f), c, Justification::centred);
                const float v = jlimit (0.0f, 1.0f, loud_[(size_t) o] * 1.4f); g.setColour (pale()); g.fillRoundedRectangle (a.getX(), a.getY() - 4.0f, a.getWidth() * v, 2.5f, 1.2f);
            }
            name (g, wires_.withHeight (14.0f), "Algorithm " + String (way() + 1)); auto e = envelope_.reduced (10.0f, 8.0f); bars (g, e, op().rate, op().level, point_);
            // How its level changes across the keyboard: up is louder than written, down is softer.
            ground (g, scaling_); const auto s = scaling_.reduced (0.0f, 10.0f); const float y0 = s.getCentreY(); Path p; for (int k = 21; k <= 120; k += 3) { const Point<float> q (xOf ((float) k), y0 - across (k) * s.getHeight() * 0.46f); if (k == 21) p.startNewSubPath (q); else p.lineTo (q); } g.setColour (white (0.14f)); g.fillRect (s.getX() + 6.0f, y0, s.getWidth() - 12.0f, 1.0f); g.setColour (pale()); g.strokePath (p, PathStrokeType (2.0f, PathStrokeType::curved)); const float x = jlimit (s.getX() + 6.0f, s.getRight() - 6.0f, xOf ((float) (op().breakPoint + 21))); g.setColour (white (0.5f)); g.fillRect (x - 0.5f, s.getY() + 18.0f, 1.0f, s.getHeight() - 34.0f); grip (g, { x, y0 }, hold_ == 10);
            static const char* const curves[] { "- line", "- bend", "+ bend", "+ line" }; name (g, Rectangle<float> (scaling_.getX(), scaling_.getY(), 64.0f, 22.0f), curves[op().leftCurve], Justification::centred); name (g, Rectangle<float> (scaling_.getRight() - 64.0f, scaling_.getY(), 64.0f, 22.0f), curves[op().rightCurve], Justification::centred); auto foot = scaling_.reduced (10.0f, 4.0f).removeFromBottom (14.0f); name (g, foot, "Depth " + String ((int) op().leftDepth)); name (g, foot, noteName (op().breakPoint + 21), Justification::centred); name (g, foot, "Depth " + String ((int) op().rightDepth), Justification::centredRight); return;
        }
        auto b = bend_.reduced (10.0f, 8.0f); bars (g, b, now_.pitchRate, now_.pitchLevel, point_); name (g, b.withHeight (14.0f).translated (0.0f, -3.0f), "Pitch envelope"); g.setColour (white (0.16f)); g.fillRect (b.getX(), b.getBottom() - b.getHeight() * 50.0f / 99.0f, b.getWidth(), 1.0f);
        if (names_.empty()) { g.setColour (theme::faint.withMultipliedAlpha (lit())); g.setFont (theme::body()); g.setFont (theme::caption()); g.drawFittedText ("Its own sounds. Load a .syx from your DX7, one voice or a bank of 32, and its slots stand here.", slots_.withHeight (32.0f).toNearestInt(), Justification::topLeft, 2); }
    }

    bool press (const MouseEvent& e) override
    {
        hold_ = -1; if (part() == 1) { const auto b = bend_.reduced (10.0f, 8.0f); point_ = nearest (e.position, now_.pitchRate, now_.pitchLevel, b); if (point_ >= 0) hold_ = 20 + point_; return hold_ >= 0; }
        for (int o = 0; o < 6; ++o) if (box_[(size_t) o].expanded (4.0f).contains (e.position)) { op_ = o; again(); return true; }
        if (envelope_.contains (e.position)) { point_ = nearest (e.position, op().rate, op().level, envelope_.reduced (10.0f, 8.0f)); hold_ = point_; return point_ >= 0; }
        if (scaling_.contains (e.position)) { const float x = xOf ((float) (op().breakPoint + 21)); hold_ = std::abs (e.position.x - x) < 12.0f ? 10 : e.position.x < x ? 11 : 12; last_ = e.position; rest_ = (float) (hold_ == 11 ? op().leftDepth : op().rightDepth); return true; } return false;
    }
    int nearest (Point<float> p, const std::array<uint8_t, 4>& r, const std::array<uint8_t, 4>& l, Rectangle<float> a) const { int best = -1; float d = 26.0f; for (int i = 0; i < 4; ++i) if (const float n = p.getDistanceFrom (stage (r, l, i, a)); n < d) { d = n; best = i; } return best; }
    void pull (const MouseEvent& e) override
    {
        const auto points = [&] (Rectangle<float> a, int i, const std::array<uint8_t, 4>& r) { float from = a.getX(); for (int k = 0; k < i; ++k) from += a.getWidth() * kWide[k] * (0.06f + 0.94f * (99.0f - (float) r[(size_t) k]) / 99.0f); if (i == 3) from = jmax (from, a.getX() + a.getWidth() * 0.62f); const float part_ = (e.position.x - from) / (a.getWidth() * kWide[i]); return std::pair ((uint8_t) jlimit (0, 99, roundToInt (99.0f - (part_ - 0.06f) / 0.94f * 99.0f)), (uint8_t) jlimit (0, 99, roundToInt ((a.getBottom() - e.position.y) / a.getHeight() * 99.0f))); };
        if (hold_ >= 20) { const auto [r, l] = points (bend_.reduced (10.0f, 8.0f), hold_ - 20, now_.pitchRate); change ([this, r = r, l = l] (FmVoice& v) { v.pitchRate[(size_t) (hold_ - 20)] = r; v.pitchLevel[(size_t) (hold_ - 20)] = l; }, true); }
        else if (hold_ >= 0 && hold_ < 4) { const auto [r, l] = points (envelope_.reduced (10.0f, 8.0f), hold_, op().rate); change ([this, r = r, l = l] (FmVoice& v) { v.op[(size_t) op_].rate[(size_t) hold_] = r; v.op[(size_t) op_].level[(size_t) hold_] = l; }, true); }
        else if (hold_ == 10) { const auto k = (uint8_t) jlimit (0, 99, roundToInt (keyAt (e.position.x)) - 21); change ([this, k] (FmVoice& v) { v.op[(size_t) op_].breakPoint = k; }, true); }
        else if (hold_ == 11 || hold_ == 12) { const int c = hold_ == 11 ? op().leftCurve : op().rightCurve; rest_ = jlimit (0.0f, 99.0f, rest_ + (e.position.y - last_.y) * (c >= 2 ? -0.7f : 0.7f)); last_ = e.position; const auto d = (uint8_t) roundToInt (rest_); change ([this, d] (FmVoice& v) { (hold_ == 11 ? v.op[(size_t) op_].leftDepth : v.op[(size_t) op_].rightDepth) = d; }, true); }
    }
    void letGo (const MouseEvent&) override { hold_ = -1; }
    void twice (const MouseEvent& e) override { for (int o = 0; o < 6; ++o) if (box_[(size_t) o].contains (e.position)) { const auto p = "op" + String (o + 1) + "-on"; set (p.toRawUTF8(), value (p.toRawUTF8()) > 0.5f ? 0.0f : 1.0f); } }
    bool moves (float) override { std::array<float, 6> was = loud_; as<HasFmVoices> ([this] (HasFmVoices& f) { for (int o = 0; o < 6; ++o) loud_[(size_t) o] = f.loudnessOf (o); }); const int key_ = sound() * 100 + slot() * (sound() == 0 ? 1 : 0) + 100000 * way(); if (key_ != shown_) { shown_ = key_; again(); return true; } return was != loud_; }

    FmVoice now_, was_; std::vector<FmEdit> edits_; std::vector<std::string> names_; std::array<float, 6> loud_ {}; std::array<Rectangle<float>, 6> box_; Rectangle<float> wires_, envelope_, scaling_, bend_, slots_; Point<float> last_; int op_ = 0, point_ = -1, hold_ = -1, shown_ = -1; float rest_ = 0.0f;
};
} // namespace
std::unique_ptr<DeviceView> pageFm (Context c) { return std::make_unique<PageFm> (std::move (c)); }
} // namespace device
