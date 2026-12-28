// The Fairlight kind from the inside. Sample: the recording with the part that is played, its loop and the place where it sounds
// just now, a few thousandths of a second before and after the converter, and a way to take a sample of what comes in. Map: which
// recording lies under which keys, how hard they are struck, and what is missing.
#include "Page.h"
#include "../Lost.h"

#include "../../dsp/blocks/WavWrite.h"
#include "../../dsp/effects/synth/KeyMap.h"

using namespace juce;
using namespace mr::synth;

namespace device
{
namespace
{
class PageSampler final : public Page
{
public:
    explicit PageSampler (Context c) : Page (std::move (c), { "Sample", "Map" }) {}
    ~PageSampler() override { as<TakesSample> ([] (TakesSample& t) { t.stopListening(); }); }

private:
    void read() override
    {
        std::string why; fromText (ctx.data ? ctx.data() : std::string(), edits_, why); as<HasKeyMap> ([this] (HasKeyMap& m) { map_ = m.mapView(); file_ = jlimit (0, jmax (0, (int) map_.files.size() - 1), file_); wave_ = m.outline (file_, 420); }); zone_ = map_.map.zones.empty() ? -1 : jlimit (0, (int) map_.map.zones.size() - 1, zone_); sound_ = choice ("sound");
    }
    const MapView::File* file() const { return isPositiveAndBelow (file_, (int) map_.files.size()) ? &map_.files[(size_t) file_] : nullptr; }
    static String noteOf (double root) { const int k = roundToInt (root), c = roundToInt ((root - k) * 100.0); return noteName (jlimit (0, 127, k)) + (c == 0 ? String() : (c > 0 ? " +" : " ") + String (c)); }

    void place (Rectangle<float> a) override
    {
        read(); if (part() == 0)
        {
            auto head = a.removeFromTop (28.0f); a.removeFromTop (10.0f); keys ("sound", head.removeFromLeft (164.0f), false); head.removeFromLeft (8.0f);
            const auto button = [&] (const String& t, float w, std::function<void()> go, const String& tip, std::function<bool()> on = {}) { word (head.removeFromLeft (w), t, std::move (go), std::move (on), tip); head.removeFromLeft (6.0f); };
            button ("Load", 62.0f, [this] { load(); }, "One WAV, several at once, or a map (.sfz)"); button (listening_ ? "Stop" : "Record", 74.0f, [this] { record(); }, "Takes a sample of what comes into this block", [this] { return listening_; }); if (map_.own) button ("Built-in", 72.0f, [this] { files ({}); }, "Back to the sounds of the instrument");
            note (head, [this] { if (listening_) return "Listening, " + String (jmax (0.0, seconds_), 1) + " s. Play, then press Stop"; if (const auto* f = file()) return f->name.empty() ? String() : text (f->name) + ",  " + String (f->seconds, 2) + " s,  " + (f->pitched ? "found at " + noteOf (f->root) : "no pitch found"); return String(); });
            auto low = a.removeFromBottom (jlimit (64.0f, 96.0f, a.getHeight() * 0.36f)); a.removeFromBottom (12.0f); after_ = a.removeFromRight (jmin (200.0f, a.getWidth() * 0.24f)); a.removeFromRight (14.0f); wave__ = a;
            keys ("loop", low.removeFromLeft (150.0f).withHeight (46.0f)); { auto under = Rectangle<float> (150.0f, 30.0f).withPosition (low.getX() - 150.0f, low.getY() + 48.0f); if (low.getHeight() > 78.0f && file() != nullptr && file()->marks) keys ("looppoints", under, false); } low.removeFromLeft (14.0f); keys ("converter", low.removeFromLeft (170.0f).withHeight (46.0f)); low.removeFromLeft (14.0f); dials ({ "rate", "sampling", "filter", "crossfade", "attack", "damping", "tune" }, low);
            lightAt = { wave__.getX() + wave__.getWidth() * (float) reads ("Place") * 0.01f, wave__.getCentreY() }; lightSize = 130.0f; return;
        }
        auto side = a.removeFromRight (jmin (236.0f, a.getWidth() * 0.27f)); a.removeFromRight (16.0f); board_ = a.withTrimmedBottom (4.0f); lightAt = zone_ >= 0 ? zoneAt (map_.map.zones[(size_t) zone_]).getCentre() : board_.getCentre(); lightSize = 170.0f;
        auto head = side.removeFromTop (28.0f); word (head.removeFromLeft (head.getWidth() * 0.5f - 3.0f), "Add files", [this] { add(); }, {}, "More recordings beside those that are there"); head.removeFromLeft (6.0f); word (head, "As it was", [this] { write ({}); again(); }, {}, "Takes back what was pulled on the map"); side.removeFromTop (8.0f); about_ = side.removeFromTop (34.0f); side.removeFromTop (4.0f);
        if (zone_ >= 0 && map_.own)
        {
            struct One { const char* name; int lo, hi; std::function<int (const ZoneEdit&)> get; std::function<void (ZoneEdit&, int)> put; std::function<String (int)> show; }; const auto key = [] (int v) { return noteName (v); };
            const One all[] { { "Lowest key", 0, 127, [] (const ZoneEdit& e) { return e.low; }, [] (ZoneEdit& e, int v) { e.low = v; e.high = jmax (e.high, v); }, key }, { "Highest key", 0, 127, [] (const ZoneEdit& e) { return e.high; }, [] (ZoneEdit& e, int v) { e.high = v; e.low = jmin (e.low, v); }, key }, { "Recorded at", 0, 127, [] (const ZoneEdit& e) { return roundToInt (e.root); }, [] (ZoneEdit& e, int v) { e.root = v + (e.root - std::round (e.root)); }, key },
                { "Softest", 0, 127, [] (const ZoneEdit& e) { return e.soft; }, [] (ZoneEdit& e, int v) { e.soft = v; e.hard = jmax (e.hard, v); }, {} }, { "Hardest", 0, 127, [] (const ZoneEdit& e) { return e.hard; }, [] (ZoneEdit& e, int v) { e.hard = v; e.soft = jmin (e.soft, v); }, {} }, { "Level", -40, 12, [] (const ZoneEdit& e) { return roundToInt (e.gainDb); }, [] (ZoneEdit& e, int v) { e.gainDb = v; }, [] (int v) { return String (v) + " dB"; } } };
            const float w = side.getWidth() / 3.0f, h = jmin (46.0f, (side.getHeight() - 34.0f) / 2.0f); for (int i = 0; i < 6; ++i) { const auto& o = all[i]; Field f; f.r = Rectangle<float> (side.getX() + w * (float) (i % 3), side.getY() + (h + 2.0f) * (float) (i / 3), w - 6.0f, h); f.name = o.name; f.lo = o.lo; f.hi = o.hi; f.get = [this, get = o.get] { return get (zoneEdit (zone_)); }; f.home = o.get (written (zone_)); f.put = [this, put = o.put] (int v, bool drag) { auto e = zoneEdit (zone_); put (e, v); keep (e, drag); }; f.show = o.show; field (std::move (f)); }
            side.removeFromTop (2.0f * h + 10.0f); word (side.removeFromTop (24.0f).withWidth (side.getWidth() * 0.5f - 3.0f), "Mute", [this] { auto e = zoneEdit (zone_); e.mute = ! e.mute; keep (e, false); }, [this] { return isPositiveAndBelow (zone_, (int) map_.muted.size()) && map_.muted[(size_t) zone_]; }, "Leaves this recording out");
        }
    }

    // --- files
    void load() { ctx.choose ("Load a sound", "*.wav;*.sfz", true, [this] (const StringArray& f) { const auto why = takeFiles (ctx, f, 0); if (why.isNotEmpty()) ctx.tell (why); file_ = zone_ = 0; read(); again(); }); }
    void add() { ctx.choose ("Add recordings", "*.wav", true, [this] (const StringArray& f) { auto all = map_.own && ! map_.sfz ? ctx.resource() : std::string(); for (const auto& x : f) all += (all.empty() ? "" : "\n") + x.toStdString(); if (files (all) && ! edits_.empty()) { write ({}); ctx.together (2); } again(); }); }
    // What is being taken stands in the sampler itself until it stops; then it is a file like any other.
    void record()
    {
        if (listening_) { as<TakesSample> ([] (TakesSample& t) { t.stopListening(); }); waits_ = 60; return; } bool ok = false; as<TakesSample> ([&] (TakesSample& t) { ok = t.listen (30.0); }); if (! ok) { ctx.tell ("The last take is still running"); return; } listening_ = true; waits_ = -1; again();
    }
    void finish()
    {
        std::vector<std::vector<float>> x; double rate = 0.0; bool got = false; as<TakesSample> ([&] (TakesSample& t) { got = t.collect (x, rate); }); listening_ = false; waits_ = -1; if (! got) { ctx.tell ("Nothing came in. Is something plugged in, and is this row's input on?"); again(); return; }
        const auto f = lost::samples().getNonexistentChildFile ("Sample " + Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S"), ".wav", false); std::string why; if (! mr::file::writeWav (mr::file::toPath (f.getFullPathName().toStdString()), x, rate, why)) { ctx.tell (text (why)); again(); return; } const auto said = takeFiles (ctx, { f.getFullPathName() }, 0); ctx.tell (said.isEmpty() ? "Sample taken: " + f.getFileName() : said); read(); again();
    }

    // --- the map
    ZoneEdit written (int i) const { const auto& z = map_.map.zones[(size_t) i]; return { i, z.low, z.high, z.soft, z.hard, z.root, z.gainDb, map_.muted[(size_t) i] }; }
    ZoneEdit zoneEdit (int i) const { for (const auto& e : edits_) if (e.zone == i) return e; return isPositiveAndBelow (i, (int) map_.map.zones.size()) ? written (i) : ZoneEdit {}; }
    void keep (const ZoneEdit& e, bool drag) { auto all = edits_; std::erase_if (all, [&] (const ZoneEdit& o) { return o.zone == e.zone; }); all.push_back (e); std::sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.zone < b.zone; }); write (toText (all), drag); }
    float xOf (float key) const { return board_.getX() + board_.getWidth() * (key - 12.0f) / 109.0f; } float yOf (float vel) const { return board_.getBottom() - 20.0f - (board_.getHeight() - 20.0f) * vel / 128.0f; }
    Rectangle<float> zoneAt (const Zone& z) const { return Rectangle<float>::leftTopRightBottom (xOf ((float) jmax (12, z.low)), yOf ((float) z.hard + 1.0f), xOf ((float) jmin (120, z.high) + 1.0f), yOf ((float) z.soft)); }

    float at (const char* p) const { return value (p) * 0.01f; }
    void draw (Graphics& g) override
    {
        if (part() == 1) { drawMap (g); return; }
        ground (g, wave__); const auto w = wave__.reduced (6.0f, 10.0f); const float s = at ("start"), e = at ("end"); outline (g, w, wave_, pale (0.45f)); { Graphics::ScopedSaveState keep_ (g); g.reduceClipRegion (Rectangle<float> (w.getX() + w.getWidth() * s, w.getY(), w.getWidth() * jmax (0.0f, e - s), w.getHeight()).toNearestInt()); outline (g, w, wave_, pale()); }
        // The loop: the dials' or the file's own, as the instrument plays it.
        if (loops()) { const auto [a, b] = loop(); const auto r = Rectangle<float>::leftTopRightBottom (w.getX() + w.getWidth() * a, w.getY(), w.getX() + w.getWidth() * b, w.getBottom()); g.setColour (white (0.10f)); g.fillRect (r); for (const float x : { r.getX(), r.getRight() }) { g.setColour (white (0.8f)); g.fillRect (x - 0.75f, w.getY(), 1.5f, w.getHeight()); grip (g, { x, w.getBottom() - 6.0f }, false); } name (g, Rectangle<float> (r.getX() + 6.0f, w.getY(), 120.0f, 14.0f), fromFile() ? "Loop of the file" : "Loop"); }
        for (const float x : { s, e }) { g.setColour (white (0.55f)); g.fillRect (w.getX() + w.getWidth() * x - 0.5f, w.getY(), 1.0f, w.getHeight()); grip (g, { w.getX() + w.getWidth() * x, w.getY() + 6.0f }, false); }
        if (reads ("Voices") > 0.5f) { const float x = w.getX() + w.getWidth() * reads ("Place") * 0.01f; g.setColour (white()); g.fillRect (x - 1.0f, w.getY(), 2.0f, w.getHeight()); }
        // Six thousandths of a second where it sounds: the line is the recording, the steps are what the converter makes of it.
        ground (g, after_); auto z = after_.reduced (8.0f, 8.0f); const auto words = z.removeFromBottom (14.0f); name (g, words, choice ("converter") == 2 ? "Clean: no converter" : "Before and after the converter", Justification::centred); if (listening_) { theme::meter (g, z.withSizeKeepingCentre (z.getWidth(), 14.0f), level_); return; } if (near_.size() > 8)
        {
            const int n = (int) near_.size(); const float mid = z.getCentreY(), tall = z.getHeight() * 0.46f; curve (g, z, n, [&] (float t) { return 0.5f + 0.48f * near_[(size_t) jmin (n - 1, (int) (t * (float) (n - 1) + 0.5f))]; }, pale (0.6f), 1.6f); if (choice ("converter") == 2) return;
            const float rate = value ("rate"), in = std::pow (10.0f, value ("sampling") / 20.0f), full = choice ("converter") == 0 ? 128.0f : 32768.0f; const int steps = jlimit (2, 400, (int) (0.006f * rate)); Path p; for (int k = 0; k < steps; ++k) { const float v = near_[(size_t) jmin (n - 1, k * n / steps)], y = jlimit (-1.0f, 1.0f, std::floor (v * in * full + 0.5f) / full) / jmax (1.0f, in), x0 = z.getX() + z.getWidth() * (float) k / (float) steps, x1 = z.getX() + z.getWidth() * (float) (k + 1) / (float) steps; if (k == 0) p.startNewSubPath (x0, mid - y * tall); else p.lineTo (x0, mid - y * tall); p.lineTo (x1, mid - y * tall); } g.setColour (white()); g.strokePath (p, PathStrokeType (1.4f));
        }
    }
    bool fromFile() const { return file() != nullptr && file()->marks && choice ("loop") == 0 && (map_.sfz || map_.files.size() > 1 || choice ("looppoints") == 1); } bool loops() const { return choice ("loop") == 2 || fromFile() || (choice ("loop") == 0 && ! map_.sfz && looks_); }
    std::pair<float, float> loop() const { if (fromFile()) return { (float) file()->loopFrom, (float) file()->loopTo }; const float s = at ("start"), all = jmax (0.01f, at ("end") - s), a = s + all * at ("loopstart"); return { a, jmin (at ("end"), a + all * at ("looplength")) }; }

    void drawMap (Graphics& g)
    {
        ground (g, board_.withTrimmedBottom (20.0f)); for (int k = 12; k <= 120; k += 12) { const float x = xOf ((float) k); g.setColour (white (0.10f)); g.fillRect (x, board_.getY(), 1.0f, board_.getHeight() - 20.0f); name (g, Rectangle<float> (40.0f, 14.0f).withPosition (x + 2.0f, board_.getBottom() - 16.0f), noteName (k)); }
        const int last = last_; for (int i = 0; i < (int) map_.map.zones.size(); ++i)
        {
            const auto& z = map_.map.zones[(size_t) i]; const auto r = zoneAt (z).reduced (1.0f); if (r.getWidth() <= 0.0f) continue; const bool here = i == zone_ && map_.own, mute = map_.muted[(size_t) i]; const float round = jmin (6.0f, r.getWidth() * 0.4f); g.setColour (pale (mute ? 0.10f : i == last ? 0.75f : here ? 0.50f : 0.28f)); g.fillRoundedRectangle (r, round); if (here) { g.setColour (white (mute ? 0.5f : 1.0f)); g.drawRoundedRectangle (r.reduced (1.0f), round, 2.0f); }
            if (r.getWidth() > 30.0f && r.getHeight() > 16.0f && isPositiveAndBelow (z.take, (int) map_.files.size())) { const auto t = text (map_.files[(size_t) z.take].name); const auto f = here ? theme::strong (11.5f) : theme::font (11.5f); auto tag = r.reduced (5.0f, 5.0f).withHeight (17.0f); if (here) { tag = tag.withWidth (jmin (tag.getWidth(), GlyphArrangement::getStringWidth (f, t) + 14.0f)); theme::fill (g, tag, 8.5f, white()); } theme::write (g, t, tag.reduced (6.0f, 0.0f), f, here ? theme::night : white (0.95f)); }
            const float x = xOf ((float) z.root + 0.5f); if (here && x > board_.getX() && x < board_.getRight()) grip (g, { x, board_.getBottom() - 20.0f }, false);
        }
        for (int k = 12; k <= 120; ++k) if (ctx.down && ctx.down (k)) { g.setColour (white()); g.fillRect (xOf ((float) k), board_.getBottom() - 22.0f, jmax (2.0f, board_.getWidth() / 109.0f - 1.0f), 3.0f); }
        const auto what = map_.own && zone_ >= 0 ? text (map_.files[(size_t) map_.map.zones[(size_t) zone_].take].name) : String ("Built-in sound: one recording over all keys"); name (g, about_.withHeight (16.0f), what, Justification::centredLeft, true);
        const auto why = text (map_.remarks); g.setColour (why.isEmpty() ? theme::faint : theme::warn); g.setFont (theme::font (11.0f)); g.drawFittedText (why.isEmpty() ? map_.own ? "Pull the edges of a field, or its corner for how hard" : "Load several recordings, or an .sfz" : why.replace ("\n", ". "), about_.withTrimmedTop (16.0f).toNearestInt(), Justification::topLeft, why.isEmpty() ? 1 : 2, 0.8f);
    }

    bool press (const MouseEvent& e) override
    {
        hold_ = none; if (part() == 1)
        {
            if (! map_.own) return false; int hit = -1; for (int i = (int) map_.map.zones.size(); --i >= 0;) if (zoneAt (map_.map.zones[(size_t) i]).expanded (3.0f, 0.0f).contains (e.position)) { hit = i; if (i == zone_) break; } if (hit < 0) return false; if (hit != zone_) { zone_ = hit; file_ = map_.map.zones[(size_t) hit].take; again(); } const auto r = zoneAt (map_.map.zones[(size_t) hit]); hold_ = e.position.x < r.getX() + 7.0f ? left_ : e.position.x > r.getRight() - 7.0f ? right_ : e.position.y < r.getY() + 7.0f ? top_ : e.position.y > r.getBottom() - 7.0f ? bottom_ : none; return true;
        }
        if (! wave__.contains (e.position)) return false; const auto w = wave__.reduced (6.0f, 10.0f); const auto xAt = [&] (float t) { return std::abs (e.position.x - (w.getX() + w.getWidth() * t)); }; const auto [a, b] = loop(); const bool high = e.position.y < w.getCentreY(); struct { int what; float d; } all[] { { start_, xAt (at ("start")) + (high ? 0.0f : 6.0f) }, { end_, xAt (at ("end")) + (high ? 0.0f : 6.0f) }, { from_, loops() ? xAt (a) + (high ? 6.0f : 0.0f) : 999.0f }, { to_, loops() ? xAt (b) + (high ? 6.0f : 0.0f) : 999.0f } }; float best = 16.0f; for (const auto& o : all) if (o.d < best) { best = o.d; hold_ = o.what; } return hold_ != none;
    }
    void pull (const MouseEvent& e) override
    {
        if (part() == 1) { if (hold_ == none || zone_ < 0) return; auto z = zoneEdit (zone_); const int k = jlimit (0, 127, (int) std::floor (12.0f + 109.0f * (e.position.x - board_.getX()) / board_.getWidth())), v = jlimit (0, 127, roundToInt (128.0f * (board_.getBottom() - 20.0f - e.position.y) / (board_.getHeight() - 20.0f))); if (hold_ == left_) z.low = jmin (k, z.high); else if (hold_ == right_) z.high = jmax (k, z.low); else if (hold_ == top_) z.hard = jmax (v, z.soft); else if (hold_ == bottom_) z.soft = jmin (v, z.hard); if (! (z == zoneEdit (zone_))) keep (z, true); return; }
        const auto w = wave__.reduced (6.0f, 10.0f); const float t = jlimit (0.0f, 1.0f, (e.position.x - w.getX()) / w.getWidth()); if (hold_ == start_) set ("start", 100.0f * jmin (t, at ("end") - 0.01f)); else if (hold_ == end_) set ("end", 100.0f * jmax (t, at ("start") + 0.01f));
        else
        {
            // The dials take over from the marks of the file where those stand.
            const auto [a, b] = loop(); if (fromFile()) { if (map_.sfz || map_.files.size() > 1) { ctx.tell ("This map brings its own loops. Set Loop to On to use the dials"); hold_ = none; return; } put (a, b); set ("looppoints", 0.0f); } if (hold_ == from_) put (jmin (t, b - 0.002f), b); else put (a, jmax (t, a + 0.002f));
        }
    }
    void put (float a, float b) { const float s = at ("start"), all = jmax (0.01f, at ("end") - s); set ("loopstart", 100.0f * jlimit (0.0f, 0.95f, (a - s) / all)); set ("looplength", 100.0f * jlimit (0.002f, 1.0f, (b - a) / all)); }

    bool moves (float) override
    {
        if (listening_) { bool goes = false; as<TakesSample> ([&] (TakesSample& t) { const double s = t.listened(); goes = s >= 0.0; if (goes) seconds_ = s; level_ = jmax (level_ * 0.92f, t.heard()); }); if (! goes) finish(); else if (waits_ > 0 && --waits_ == 0) { ctx.tell ("No sound is running, so nothing can be taken"); listening_ = false; again(); } return true; }
        if (choice ("sound") != sound_ && ! map_.own) { read(); again(); return true; } const float place_ = reads ("Place"), voices = reads ("Voices"); const auto w = wave__.reduced (6.0f, 10.0f); if (part() == 0) lightAt = { w.getX() + w.getWidth() * (voices > 0.5f ? place_ : 50.0f) * 0.01f, w.getCentreY() };
        // The converter's picture follows ten times a second.
        if (++frames_ % 6 == 0) as<HasKeyMap> ([&] (HasKeyMap& m) { last_ = voices > 0.5f ? m.lastZone() : -1; near_ = m.piece (file_, voices > 0.5f ? place_ * 0.01 : 0.12, 0.006, 160); looks_ = m.rings (file_); }); const bool other = place_ != seen_ || voices > 0.5f; seen_ = place_; return other || frames_ % 6 == 0;
    }

    enum { none, start_, end_, from_, to_, left_, right_, top_, bottom_ }; MapView map_; std::vector<ZoneEdit> edits_; std::vector<float> wave_, near_; int file_ = 0, zone_ = 0, hold_ = none, sound_ = 0, frames_ = 0, waits_ = -1, last_ = -1; bool listening_ = false, looks_ = false; double seconds_ = 0.0; float level_ = 0.0f, seen_ = -1.0f; Rectangle<float> wave__, after_, board_, about_;
};
} // namespace
std::unique_ptr<DeviceView> pageSampler (Context c) { return std::make_unique<PageSampler> (std::move (c)); }
} // namespace device
