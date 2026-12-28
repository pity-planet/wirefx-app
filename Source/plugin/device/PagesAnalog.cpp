// Four instruments whose parts stand in a row: the Minimoog kind, where mixer and filter are one; the MS-20 kind, whose own wiring
// goes on under the cords that are put in; the Prophet-5 kind with its poly-modulation; and the JUNO-106 kind, where one
// envelope moves the filter and the loudness.
#include "PageFlow.h"

#include <complex>

using namespace juce;

namespace device
{
namespace
{
float sec (float ms) { return ms * 0.001f; }

// ==== Minimoog: three oscillators, a mixer that is already part of the filter, two contours
class PageThree final : public FlowPage
{
public:
    explicit PageThree (Context c) : FlowPage (std::move (c), { "Sound", "Movement" }) {}
private:
    std::vector<Module> modules() override
    {
        const auto osc = [this] (int n) { const auto w = "osc" + String (n) + "_wave", l = "osc" + String (n) + "_level"; return [this, n, w, l] (Graphics& g, Rectangle<float> r) { int k = choice (w.toRawUTF8()); if (n == 3 && k == 1) k = falling; waves (g, r, k, 0.25f + 0.75f * value (l.toRawUTF8()) * 0.01f); }; };
        if (part() == 0) return { { "Oscillator 1", 0.8f, osc (1), { "osc1_range", "osc1_wave" }, {}, false }, { "Oscillator 2", 0.9f, osc (2), { "osc2_range", "osc2_wave" }, { "osc2_freq" }, false }, { "Oscillator 3", 0.9f, osc (3), { "osc3_range", "osc3_wave" }, { "osc3_freq" } },
            { "Mixer, driving the filter", 1.35f, [this] (Graphics& g, Rectangle<float> r) { bars (g, r, { { "1", value ("osc1_level") * 0.01f }, { "2", value ("osc2_level") * 0.01f }, { "3", value ("osc3_level") * 0.01f }, { "Noise", value ("noise_level") * 0.01f }, { "Back", value ("feedback") * 0.01f } }); }, {}, { "osc1_level", "osc2_level", "osc3_level", "noise_level", "feedback" } },
            { "Filter", 1.1f, [this] (Graphics& g, Rectangle<float> r) { const float c = value ("cutoff"), top_ = c * std::exp2 (value ("contour")); filter (g, r, top_, value ("emphasis") * 0.01f, 4, false, pale (0.35f)); filter (g, r, c, value ("emphasis") * 0.01f); word_ (g, r, "opens to " + String (roundToInt (jmin (20000.0f, top_))) + " Hz"); }, {}, { "cutoff", "emphasis", "contour" } } };
        return { { "Filter contour", 1.0f, [this] (Graphics& g, Rectangle<float> r) { contour (g, r, sec (value ("f_attack")), sec (value ("f_decay")), value ("f_sustain") * 0.01f, value ("decay_on") > 0.5f ? sec (value ("f_decay")) : 0.01f); }, { "decay_on" }, { "f_attack", "f_decay", "f_sustain" }, false }, { "Loudness contour", 1.0f, [this] (Graphics& g, Rectangle<float> r) { contour (g, r, sec (value ("a_attack")), sec (value ("a_decay")), value ("a_sustain") * 0.01f, value ("decay_on") > 0.5f ? sec (value ("a_decay")) : 0.01f); }, { "trigger" }, { "a_attack", "a_decay", "a_sustain" }, false },
            { "Modulation", 1.1f, [this] (Graphics& g, Rectangle<float> r) { const float m = value ("mod_mix") * 0.01f; auto l = r; auto right = l.removeFromRight (r.getWidth() * 0.5f); waves (g, l.reduced (3.0f, 0.0f), choice ("osc3_wave") == 1 ? (int) falling : choice ("osc3_wave"), 1.0f - 0.8f * m); waves (g, right.reduced (3.0f, 0.0f), noise, 0.2f + 0.8f * m); }, { "osc_mod", "filter_mod", "osc3_keys", "noise" }, { "mod_mix", "wheel" }, false }, { "Keys", 1.0f, [this] (Graphics& g, Rectangle<float> r) { const float t = value ("glide_on") > 0.5f ? jlimit (0.02f, 0.9f, 0.2f * std::log10 (1.0f + value ("glide"))) : 0.004f; curve (g, r, 80, [t] (float x) { return x < 0.25f ? 0.2f : 0.2f + 0.6f * (1.0f - std::exp (-(x - 0.25f) / t)); }, pale()); }, { "priority", "glide_on", "track1", "track2" }, { "glide", "drift" }, false } };
    }
};

// ==== MS-20: its own wiring, and four cords
class PagePanel final : public FlowPage
{
public:
    explicit PagePanel (Context c) : FlowPage (std::move (c), { "Wiring", "Movement", "Cords" }) {}
private:
    static constexpr const char* kFrom[4] { "cord1_from", "cord2_from", "cord3_from", "cord4_from" }; static constexpr const char* kTo[4] { "cord1_to", "cord2_to", "cord3_to", "cord4_to" };
    const std::vector<std::string>& names (bool from) const { return ctx.params()[(size_t) id (from ? kFrom[0] : kTo[0])].choices; }
    std::vector<Module> modules() override
    {
        if (part() == 2) return {}; static const int one[] { triangle, saw, pulse, noise }, two[] { saw, square, narrow, steps };
        if (part() == 0) return { { "VCO 1", 0.9f, [this] (Graphics& g, Rectangle<float> r) { waves (g, r, one[jlimit (0, 3, choice ("vco1_wave"))], 0.3f + 0.007f * value ("vco1_level"), 2.0f, 0.5f - 0.0045f * value ("vco1_width")); }, { "vco1_wave", "vco1_scale" }, { "vco1_width", "vco1_level" } }, { "VCO 2", 0.9f, [this] (Graphics& g, Rectangle<float> r) { waves (g, r, two[jlimit (0, 3, choice ("vco2_wave"))], 0.3f + 0.007f * value ("vco2_level")); }, { "vco2_wave", "vco2_scale" }, { "vco2_pitch", "vco2_level" } },
            { "High-pass, resonant", 1.1f, [this] (Graphics& g, Rectangle<float> r) { filter (g, r, value ("hp_cutoff"), value ("hp_peak") * 0.0095f, 2, true); }, { "filter" }, { "hp_cutoff", "hp_peak", "hp_mg", "hp_eg" } }, { "Low-pass, resonant", 1.1f, [this] (Graphics& g, Rectangle<float> r) { filter (g, r, value ("lp_cutoff"), value ("lp_peak") * 0.0095f, 2, false); }, {}, { "lp_cutoff", "lp_peak", "lp_mg", "lp_eg" } }, { "Loudness, from EG 2", 1.1f, [this] (Graphics& g, Rectangle<float> r) { contour (g, r, sec (value ("eg2_attack")), sec (value ("eg2_decay")), value ("eg2_sustain") * 0.01f, sec (value ("eg2_release")), 0.0f, sec (value ("eg2_hold"))); }, {}, { "eg2_attack", "eg2_decay", "eg2_sustain", "eg2_release", "eg2_hold" } } };
        return { { "Generator", 1.0f, [this] (Graphics& g, Rectangle<float> r) { const float s = jlimit (0.02f, 0.98f, value ("mg_shape") * 0.01f); curve (g, r, 160, [s] (float t) { t = t * 2.0f - std::floor (t * 2.0f); return 0.04f + 0.92f * (t < s ? t / s : (1.0f - t) / (1.0f - s)); }, pale()); }, {}, { "mg_shape", "mg_rate" }, false }, { "EG 1, to the pitch", 1.0f, [this] (Graphics& g, Rectangle<float> r) { contour (g, r, sec (value ("eg1_attack")), 0.0f, 1.0f, sec (value ("eg1_release")), sec (value ("eg1_delay"))); }, {}, { "eg1_delay", "eg1_attack", "eg1_release" }, false }, { "Pitch from", 0.8f, [this] (Graphics& g, Rectangle<float> r) { bars (g, r, { { "Generator", value ("freq_mg") * 0.01f }, { "EG 1", value ("freq_eg1") * 0.01f } }); }, {}, { "freq_mg", "freq_eg1", "portamento" }, false }, { "What comes in", 0.9f, [this] (Graphics& g, Rectangle<float> r) { filter (g, r, value ("in_highcut"), 0.0f, 2, false); }, {}, { "in_level", "in_highcut" }, false } };
    }
    // Cords: outputs at the left, inputs at the right. What a cord replaces is said in its own line.
    void place (Rectangle<float> a) override
    {
        if (part() != 2) { FlowPage::place (a); return; } rows.clear(); board_ = a; lightAt = a.getCentre(); lightSize = 120.0f;
        word (Rectangle<float> (96.0f, 26.0f).withPosition (a.getCentreX() - 48.0f, a.getBottom() - 28.0f), "Pull all out", [this] { for (const auto* f : kFrom) set (f, 0.0f); }, {}, "Its own wiring is back at once");
    }
    Point<float> jack (bool from, int i) const { const int n = (int) names (from).size() - (from ? 1 : 0); const float h = board_.getHeight() / (float) n; return { from ? board_.getX() + board_.getWidth() * 0.27f : board_.getX() + board_.getWidth() * 0.70f, board_.getY() + h * ((float) i + 0.5f) }; }
    void draw (Graphics& g) override
    {
        if (part() != 2) { FlowPage::draw (g); if (part() == 0 && rows.size() > 4) { int in_ = 0; for (const auto* f : kFrom) in_ += choice (f) > 0 ? 1 : 0; if (in_ > 0) name (g, rows[4].box.withHeight (14.0f), String (in_) + (in_ == 1 ? " cord" : " cords") + " put in", Justification::centredRight); } return; }
        ground (g, board_.withSizeKeepingCentre (board_.getWidth() * 0.43f - 22.0f, board_.getHeight()).withX (jack (true, 0).x + 11.0f), 0.04f); const auto& a = names (true); const auto& b = names (false); const float ha = board_.getHeight() / (float) (a.size() - 1), hb = board_.getHeight() / (float) b.size(); const auto used = [this] (bool from, int k) { for (int i = 0; i < 4; ++i) if (choice (kFrom[i]) > 0 && (from ? choice (kFrom[i]) - 1 : choice (kTo[i])) == k) return true; return false; };
        const auto dot = [&] (Point<float> p, bool on_) { const float r = jmin (5.0f, ha * 0.42f); g.setColour (white (on_ ? 1.0f : 0.5f)); if (on_) g.fillEllipse (Rectangle<float> (2 * r, 2 * r).withCentre (p)); else g.drawEllipse (Rectangle<float> (2 * r, 2 * r).withCentre (p), 1.4f); };
        for (int i = 0; i + 1 < (int) a.size(); ++i) { const auto p = jack (true, i); dot (p, used (true, i)); name (g, Rectangle<float> (board_.getX(), p.y - ha * 0.5f, p.x - board_.getX() - 12.0f, ha), text (a[(size_t) i + 1]), Justification::centredRight); } for (int i = 0; i < (int) b.size(); ++i) { const auto p = jack (false, i); dot (p, used (false, i)); name (g, Rectangle<float> (p.x + 12.0f, p.y - hb * 0.5f, board_.getRight() - p.x - 12.0f, hb), text (b[(size_t) i])); }
        for (int i = 0; i < 4; ++i) if (choice (kFrom[i]) > 0 && i != hold_) { const auto p = jack (true, choice (kFrom[i]) - 1), q = jack (false, choice (kTo[i])); cord (g, p, q, pale (0.9f)); theme::write (g, String (i + 1), Rectangle<float> (16.0f, 14.0f).withCentre ({ (p.x + q.x) * 0.5f, (p.y + q.y) * 0.5f + 12.0f }), theme::strong (11.0f), white(), Justification::centred); } if (hold_ >= 0) cord (g, jack (true, from_), mouse_, white());
    }
    static void cord (Graphics& g, Point<float> a, Point<float> b, Colour c) { Path p; p.startNewSubPath (a); const float d = jmax (30.0f, (b.x - a.x) * 0.35f); p.cubicTo (a.x + d, a.y + 14.0f, b.x - d, b.y + 14.0f, b.x, b.y); g.setColour (c); g.strokePath (p, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded)); }
    bool press (const MouseEvent& e) override
    {
        hold_ = -1; mouse_ = e.position; if (part() != 2) return false; for (int i = 0; i < (int) names (false).size(); ++i) if (jack (false, i).getDistanceFrom (e.position) < 12.0f) for (int c = 0; c < 4; ++c) if (choice (kFrom[c]) > 0 && choice (kTo[c]) == i) { hold_ = c; from_ = choice (kFrom[c]) - 1; return true; }
        for (int i = 0; i + 1 < (int) names (true).size(); ++i) if (jack (true, i).getDistanceFrom (e.position) < jmax (8.0f, board_.getHeight() * 0.03f)) { for (int c = 0; c < 4 && hold_ < 0; ++c) if (choice (kFrom[c]) == 0) hold_ = c; if (hold_ < 0) { ctx.tell ("All four cords are put in. Take one by its right end"); return false; } from_ = i; return true; } return false;
    }
    void pull (const MouseEvent& e) override { mouse_ = e.position; }
    void letGo (const MouseEvent& e) override { const int c = std::exchange (hold_, -1); if (c < 0) return; for (int i = 0; i < (int) names (false).size(); ++i) if (jack (false, i).getDistanceFrom (e.position) < 14.0f) { set (kTo[c], (float) i); set (kFrom[c], (float) (from_ + 1)); return; } set (kFrom[c], 0.0f); }
    Rectangle<float> board_; Point<float> mouse_; int hold_ = -1, from_ = 0;
};

// ==== Prophet-5: two oscillators, the filter, and what the poly-modulation connects
class PageFive final : public FlowPage
{
public:
    explicit PageFive (Context c) : FlowPage (std::move (c), { "Voice", "Poly-Mod" }) {}
private:
    std::vector<Module> modules() override
    {
        static const int a[] { saw, pulse, saw }, b[] { saw, triangle, pulse, sharkfin, saw, triangle, sharkfin }; const auto oscA = [this] (Graphics& g, Rectangle<float> r) { waves (g, r, a[jlimit (0, 2, choice ("shape-a"))], 0.3f + 0.07f * value ("mix-a"), 2.0f, value ("width-a") * 0.01f); }; const auto oscB = [this] (Graphics& g, Rectangle<float> r) { waves (g, r, b[jlimit (0, 6, choice ("shape-b"))], 0.3f + 0.07f * value ("mix-b"), value ("low-b") > 0.5f ? 0.8f : 2.0f, value ("width-b") * 0.01f); };
        if (part() == 0) return { { "Oscillator A", 0.95f, oscA, { "shape-a", "sync" }, { "freq-a", "width-a", "mix-a" } }, { "Oscillator B", 0.95f, oscB, { "shape-b", "low-b" }, { "freq-b", "fine-b", "mix-b" } }, { "Filter", 1.1f, [this] (Graphics& g, Rectangle<float> r) { filter (g, r, value ("cutoff"), value ("resonance") * 0.1f); }, { "revision", "filter-keys" }, { "cutoff", "resonance", "env-amount" } }, { "Filter envelope", 1.0f, [this] (Graphics& g, Rectangle<float> r) { contour (g, r, value ("filter-attack"), value ("filter-decay"), value ("filter-sustain") * 0.1f, value ("filter-release")); }, {}, { "filter-attack", "filter-decay", "filter-sustain", "filter-release" }, false }, { "Loudness", 1.0f, [this] (Graphics& g, Rectangle<float> r) { contour (g, r, value ("amp-attack"), value ("amp-decay"), value ("amp-sustain") * 0.1f, value ("amp-release")); name (g, r.withHeight (12.0f), String (roundToInt (reads ("Voices"))) + " of " + (choice ("voices") == 1 ? "8" : "5") + " sound", Justification::centredRight); }, {}, { "amp-attack", "amp-decay", "amp-sustain", "amp-release" } } };
        return { { "From the filter envelope", 1.0f, [this] (Graphics& g, Rectangle<float> r) { contour (g, r, value ("filter-attack"), value ("filter-decay"), value ("filter-sustain") * 0.1f, value ("filter-release")); }, {}, { "poly-env" }, false }, { "From oscillator B", 1.0f, oscB, { "low-b", "keys-b" }, { "poly-osc-b", "freq-b" }, false } };
    }
    void place (Rectangle<float> a) override
    {
        if (part() == 0) { FlowPage::place (a); return; } goals_ = a.removeFromRight (a.getWidth() * 0.30f); mid_ = a.removeFromRight (a.getWidth() * 0.22f); FlowPage::place (a); lightAt = mid_.getCentre(); lightSize = 130.0f;
    }
    static constexpr const char* kGoals[3] { "poly-freq-a", "poly-width-a", "poly-filter" }; Rectangle<float> goal (int i) const { const float h = goals_.getHeight() / 3.0f; return Rectangle<float> (goals_.getX(), goals_.getY() + h * (float) i, goals_.getWidth(), h).reduced (0.0f, 8.0f); }
    void drawMore (Graphics& g) override
    {
        // Both sources go to every goal that is switched on; how thick a line is, is how much.
        if (part() == 0 || rows.size() < 2) return; const char* const words_[] { "Pitch of A", "Width of A", "Filter" }; const float much[] { value ("poly-env") * 0.1f, value ("poly-osc-b") * 0.1f };
        for (int i = 0; i < 3; ++i)
        {
            const auto b = goal (i); const bool on_ = value (kGoals[i]) > 0.5f; theme::fill (g, b, 12.0f, on_ ? white() : Colours::white.withAlpha (0.08f)); theme::write (g, words_[i], b.reduced (16.0f, 0.0f).withTrimmedBottom (b.getHeight() * 0.3f), theme::strong (15.0f), on_ ? theme::night : white (0.85f)); theme::write (g, on_ ? "Connected" : "Press to connect", b.reduced (16.0f, 0.0f).withTrimmedTop (b.getHeight() * 0.42f), theme::caption(), on_ ? theme::night : theme::faint);
            for (int s = 0; s < 2; ++s) { const auto from = Point<float> (mid_.getX() + 4.0f, mid_.getY() + mid_.getHeight() * (s == 0 ? 0.28f : 0.72f)), to = Point<float> (b.getX() - 4.0f, b.getCentreY()); Path p; p.startNewSubPath (from); p.cubicTo (mid_.getCentreX(), from.y, mid_.getCentreX(), to.y, to.x, to.y); g.setColour (on_ && much[s] > 0.0f ? pale (0.35f + 0.65f * much[s]) : Colours::white.withAlpha (0.10f)); g.strokePath (p, PathStrokeType (on_ ? 1.2f + 5.0f * much[s] : 1.0f, PathStrokeType::curved, PathStrokeType::rounded)); }
        }
        name (g, Rectangle<float> (mid_.getX() - 6.0f, mid_.getY() + mid_.getHeight() * 0.28f - 22.0f, 80.0f, 14.0f), "Envelope " + String (value ("poly-env"), 1)); name (g, Rectangle<float> (mid_.getX() - 6.0f, mid_.getY() + mid_.getHeight() * 0.72f - 22.0f, 80.0f, 14.0f), "Osc B " + String (value ("poly-osc-b"), 1));
    }
    bool press (const MouseEvent& e) override { if (part() != 1) return false; for (int i = 0; i < 3; ++i) if (goal (i).contains (e.position)) { set (kGoals[i], value (kGoals[i]) > 0.5f ? 0.0f : 1.0f); return true; } return false; }
    bool moves (float) override { const float v = reads ("Voices"); const bool other = v != seen_; seen_ = v; return other; } Rectangle<float> goals_, mid_; float seen_ = -1.0f;
};

// ==== JUNO-106: one oscillator from a clock, one envelope for two, a chorus with two sides
class PageDco final : public FlowPage
{
public:
    explicit PageDco (Context c) : FlowPage (std::move (c), { "Voice" }) {}
private:
    std::vector<Module> modules() override
    {
        return { { "DCO", 1.25f, [this] (Graphics& g, Rectangle<float> r) { const float w = 0.5f - 0.045f * value ("pwm"); const bool s = value ("saw") > 0.5f, p = value ("pulse") > 0.5f; const float sub_ = value ("sub") * 0.1f, n = value ("noise") * 0.1f, all = (s ? 1.0f : 0.0f) + (p ? 1.0f : 0.0f) + sub_ + n; curve (g, r, 220, [=] (float t) { const float x = t * 4.0f; float y = 0.0f; if (s) y += waveAt (saw, x); if (p) y += waveAt (pulse, x, w); y += sub_ * waveAt (square, x * 0.5f); y += n * waveAt (noise, t); return 0.5f + 0.46f * y / jmax (1.0f, all * 0.8f); }, pale()); word_ (g, r, all <= 0.01f ? "Nothing is switched on" : ""); }, { "pulse", "saw", "range", "pwm-by" }, { "sub", "noise", "pwm", "dco-lfo" } },
            { "High-pass", 0.55f, [this] (Graphics& g, Rectangle<float> r) { static const float at[] { 60.0f, 20.0f, 240.0f, 720.0f }; const int k = jlimit (0, 3, choice ("high-pass")); curve (g, r, 60, [k] (float t) { const float hz = 20.0f * std::pow (1000.0f, t), x = hz / at[k]; return (k == 0 ? 0.6f + 0.18f / (1.0f + x * x) : k == 1 ? 0.6f : 0.6f + 0.012f * 20.0f * std::log10 (x / std::sqrt (1.0f + x * x))); }, pale()); }, { "high-pass" }, {} }, { "Filter", 1.15f, [this] (Graphics& g, Rectangle<float> r) { filter (g, r, value ("frequency"), value ("resonance") * 0.1f); }, { "polarity" }, { "frequency", "resonance", "envelope", "filter-lfo", "follow" } }, { "Amplifier", 0.65f, [this] (Graphics& g, Rectangle<float> r) { if (choice ("amplifier") == 1) contour (g, r, 0.002f, 0.0f, 1.0f, 0.004f); else contour (g, r, value ("attack"), value ("decay"), value ("sustain") * 0.1f, value ("release")); }, { "amplifier" }, { "level" } }, { "Chorus", 0.75f, [this] (Graphics& g, Rectangle<float> r) { const int k = choice ("chorus"); const float rate = k == 2 ? 1.6f : k == 3 ? 5.0f : 1.0f, deep = k == 0 ? 0.0f : k == 3 ? 0.12f : 0.40f; for (const float side : { 1.0f, -1.0f }) curve (g, r, 90, [=] (float t) { return 0.5f + side * (deep * waveAt (triangle, t * rate) + (k == 0 ? 0.0f : 0.04f)); }, side > 0.0f ? pale() : white (0.75f)); word_ (g, r, k == 0 ? "Off" : "Left and right"); }, { "chorus", "chorus-noise" }, {} } };
    }
    float room() const override { return 104.0f; }
    void placeMore (Rectangle<float> r) override { low_ = r; auto b = r; envelope_ = b.removeFromLeft (b.getWidth() * 0.26f); b.removeFromLeft (14.0f); dials ({ "attack", "decay", "sustain", "release", "lfo-rate", "lfo-delay", "portamento", "velocity" }, b); }
    void drawMore (Graphics& g) override
    {
        // One envelope: a line to the filter, and one to the amplifier while that listens to it.
        ground (g, envelope_); contour (g, envelope_.reduced (9.0f, 8.0f), value ("attack"), value ("decay"), value ("sustain") * 0.1f, value ("release")); name (g, envelope_.reduced (9.0f, 5.0f).withHeight (13.0f), "The one envelope", Justification::centredRight, true); if (rows.size() < 5) return; const float y = envelope_.getY() - 7.0f; const auto line = [&] (float x, bool on_, float much) { g.setColour (on_ ? white (0.35f + 0.55f * much) : Colours::white.withAlpha (0.10f)); Path p; p.startNewSubPath (envelope_.getCentreX(), envelope_.getY()); p.lineTo (envelope_.getCentreX(), y); p.lineTo (x, y); g.strokePath (p, PathStrokeType (1.6f)); if (on_) arrow (g, { x, y }, { x, y - 9.0f }, white (0.35f + 0.55f * much)); }; line (rows[2].view.getCentreX(), value ("envelope") > 0.05f, value ("envelope") * 0.1f); line (rows[3].view.getCentreX(), choice ("amplifier") == 0, 1.0f);
    }
    Rectangle<float> low_, envelope_;
};
} // namespace
std::unique_ptr<DeviceView> pageThree (Context c) { return std::make_unique<PageThree> (std::move (c)); }
std::unique_ptr<DeviceView> pagePanel (Context c) { return std::make_unique<PagePanel> (std::move (c)); }
std::unique_ptr<DeviceView> pageFive (Context c)  { return std::make_unique<PageFive> (std::move (c)); }
std::unique_ptr<DeviceView> pageDco (Context c)   { return std::make_unique<PageDco> (std::move (c)); }
} // namespace device
