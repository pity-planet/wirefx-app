// The K5000S kind from the inside: the 64 partials of a source as bars that are drawn with the mouse - how strong, how fast they
// come, how long they last, what stays - over them the partials as they sound just now, and the curve of the formant filter. A
// line for the time shows the sound at any moment after the key was struck.
#include "Page.h"

#include "../../dsp/effects/synth/PartialEdit.h"

using namespace juce;
using namespace mr::synth;

namespace device
{
namespace
{
class PagePartials final : public Page
{
public:
    explicit PagePartials (Context c) : Page (std::move (c), { "Partials", "Shaping" }) {}

private:
    enum What { level, rise, last, stay }; static constexpr float kFloor = -60.0f;
    void read() override { std::string why; fromText (ctx.data ? ctx.data() : std::string(), edits_, why); as<HasPartials> ([this] (HasPartials& p) { now_ = p.partials (choice ("sound"), true); was_ = p.partials (choice ("sound"), false); }); sound_ = choice ("sound"); }
    PartialRow& row() { return now_[(size_t) source_]; }
    // Only what is another number than in the sound is kept.
    void keep (bool drag) { auto all = edits_; std::erase_if (all, [this] (const PartialEdit& e) { return e.sound == sound_; }); for (int s = 0; s < 2; ++s) for (int n = 0; n < kDrawn; ++n) { const float a = now_[(size_t) s].level[(size_t) n], b = was_[(size_t) s].level[(size_t) n]; const auto& c = now_[(size_t) s].course[(size_t) n]; if (std::abs (a - b) > 1.0e-6f || ! (c == was_[(size_t) s].course[(size_t) n])) all.push_back ({ sound_, s, n, a, c }); } write (toText (all), drag); }

    void place (Rectangle<float> a) override
    {
        if (part() == 1)
        {
            auto top = a.removeFromTop (a.getHeight() * 0.5f); a.removeFromTop (10.0f); shape_ = top.removeFromLeft (top.getWidth() * 0.5f); top.removeFromLeft (16.0f); auto chooser = top.removeFromTop (46.0f); keys ("ff-shape", chooser.removeFromLeft (150.0f)); chooser.removeFromLeft (10.0f); keys ("group", chooser.removeFromLeft (190.0f)); top.removeFromTop (6.0f); dials ({ "ff-bias", "ff-depth", "ff-env", "ff-lfo", "ff-speed" }, top); auto two = a.removeFromTop (a.getHeight()); dials ({ "morph", "bright", "even-odd", "harm-low", "harm-high", "tilt", "comb", "comb-space", "stretch", "slope" }, two); lightAt = shape_.getCentre(); lightSize = 150.0f; return;
        }
        auto head = a.removeFromTop (28.0f); a.removeFromTop (10.0f); keys ("sound", head.removeFromLeft (170.0f), false); head.removeFromLeft (10.0f); const auto button = [&] (const String& t, float w, std::function<void()> go, std::function<bool()> on, const String& tip = {}) { word (head.removeFromLeft (w), t, std::move (go), std::move (on), tip); head.removeFromLeft (5.0f); };
        for (int s = 0; s < 2; ++s) button (s == 0 ? "Source 1" : "Source 2", 72.0f, [this, s] { source_ = s; }, [this, s] { return source_ == s; }); head.removeFromLeft (10.0f); const char* const whats[] { "Level", "Rise", "Lasts", "Stays" }; const char* const tips[] { "How strong each partial is", "How long it takes to come", "How long until it has fallen", "What is left of it while the key is down" }; for (int w = 0; w < 4; ++w) button (whats[w], 56.0f, [this, w] { what_ = w; }, [this, w] { return what_ == w; }, tips[w]); head.removeFromLeft (10.0f);
        button ("Odd only", 72.0f, [this] { for (int n = 1; n < kDrawn; n += 2) row().level[(size_t) n] = 0.0f; keep (false); }, {}, "Takes the even partials out"); button ("As it was", 74.0f, [this] { now_[(size_t) source_] = was_[(size_t) source_]; keep (false); }, {}, "Brings the drawn source back");
        auto low = a.removeFromBottom (jlimit (60.0f, 84.0f, a.getHeight() * 0.30f)); a.removeFromBottom (10.0f); dials ({ "morph", "balance", "bright", "ff-bias", "ff-depth", "part-time", "slope", "even-odd", "attack", "release" }, low); time_ = a.removeFromBottom (22.0f); a.removeFromBottom (6.0f); bars_ = a; lightAt = { bars_.getX() + bars_.getWidth() * 0.2f, bars_.getCentreY() }; lightSize = 140.0f;
    }
    static float up (float amp) { return jlimit (0.0f, 1.0f, (20.0f * std::log10 (jmax (amp, 1.0e-6f)) - kFloor) / (6.0f - kFloor)); } static float amp (float y) { return y <= 0.01f ? 0.0f : std::pow (10.0f, (kFloor + y * (6.0f - kFloor)) / 20.0f); }
    static float upTime (float t, float lo, float hi) { return jlimit (0.0f, 1.0f, std::log (jmax (t, lo) / lo) / std::log (hi / lo)); } static float timeAt (float y, float lo, float hi) { return lo * std::pow (hi / lo, y); }
    float get (int n) const { const auto& r = now_[(size_t) source_]; const auto& c = r.course[(size_t) n]; return what_ == level ? up (r.level[(size_t) n]) : what_ == rise ? upTime (c.rise, 0.001f, 10.0f) : what_ == last ? upTime (c.fall, 0.02f, 30.0f) : c.second; }
    void put (int n, float y)
    {
        auto& r = row(); auto& c = r.course[(size_t) n]; if (what_ == level) r.level[(size_t) n] = amp (y); else if (what_ == rise) c.rise = timeAt (y, 0.001f, 10.0f); else if (what_ == last) { const float by = timeAt (y, 0.02f, 30.0f) / jmax (0.005f, c.fall); c.fall *= by; c.go = jlimit (0.005f, 60.0f, c.go * by); } else { c.first = c.second = y < 0.02f ? 0.0f : y; }
    }
    int at (float x) const { return jlimit (0, kDrawn - 1, (int) ((x - bars_.getX()) / bars_.getWidth() * (float) kDrawn)); } float high (float y) const { return jlimit (0.0f, 1.0f, (bars_.getBottom() - 4.0f - y) / (bars_.getHeight() - 8.0f)); }

    void draw (Graphics& g) override
    {
        if (part() == 1) { drawShape (g); return; }
        ground (g, bars_); const float w = bars_.getWidth() / (float) kDrawn, tall = bars_.getHeight() - 8.0f, base = bars_.getBottom() - 4.0f; const auto& r = now_[(size_t) source_]; const float stretch = value ("part-time") * 0.01f, t = when_ < 0.0f ? -1.0f : timeAt (when_, 0.01f, 20.0f);
        for (int n = 0; n < kDrawn; ++n)
        {
            const float x = bars_.getX() + w * (float) n + w * 0.18f, bw = w * 0.64f, set_ = get (n); const bool silent = r.level[(size_t) n] <= 0.0f, here = n == over_; float y = set_; if (what_ == level && t >= 0.0f) y = up (r.level[(size_t) n] * r.course[(size_t) n].at (t / jmax (0.01f, stretch)));
            if (what_ == level && t >= 0.0f && ! silent) { g.setColour (pale (0.22f)); g.fillRoundedRectangle (x, base - tall * set_, bw, tall * set_, 1.5f); } g.setColour (here ? white() : pale (silent && what_ != level ? 0.18f : 0.92f)); g.fillRoundedRectangle (x, base - jmax (1.5f, tall * y), bw, jmax (1.5f, tall * y), 1.5f);
            const float live = up (now[(size_t) source_][(size_t) n]); if (what_ == level && live > 0.0f) { g.setColour (white()); g.fillRect (x - 1.0f, base - tall * live - 1.0f, bw + 2.0f, 2.0f); }
        }
        for (const int n : { 1, 8, 16, 32, 64 }) name (g, Rectangle<float> (30.0f, 12.0f).withCentre ({ bars_.getX() + w * ((float) n - 0.5f), bars_.getY() + 8.0f }), String (n), Justification::centred);
        ground (g, time_, 0.10f); if (t >= 0.0f) { const float x = time_.getX() + time_.getWidth() * when_; g.setColour (white()); g.fillRoundedRectangle (x - 2.0f, time_.getY() + 2.0f, 4.0f, time_.getHeight() - 4.0f, 2.0f); }
        const auto c = r.course[(size_t) jmax (0, over_)]; const auto left = t < 0.0f ? String ("Pull here to see the partials at a moment after the key") : "After " + (t < 1.0f ? String (roundToInt (t * 1000.0f)) + " ms" : String (t, 2) + " s") + ". Double-click: as they are written"; name (g, time_.reduced (12.0f, 0.0f), left); if (over_ >= 0) name (g, time_.reduced (12.0f, 0.0f), "Partial " + String (over_ + 1 + (source_ == 1 && choice ("group") == 1 ? 64 : 0)) + ":  " + (r.level[(size_t) over_] <= 0.0f ? String ("off") : String (20.0f * std::log10 (r.level[(size_t) over_]), 1) + " dB") + ",  comes in " + String (roundToInt (c.rise * 1000.0f)) + " ms,  lasts " + String (c.fall, 2) + " s" + (c.loop ? ",  goes round" : ""), Justification::centredRight, true);
    }
    void drawShape (Graphics& g)
    {
        // The formant filter as the sound meets it: where the partials of the key struck last lie, and how strong they come through.
        ground (g, shape_); const auto w = shape_.reduced (8.0f, 10.0f); float top = 1.0e-6f; for (const auto& s : now) for (const float v : s) top = jmax (top, v); for (int s = 0; s < 2; ++s) for (int n = 0; n < kDrawn; ++n) { const float v = up (now[(size_t) s][(size_t) n]); if (v <= 0.0f) continue; const float x = w.getX() + w.getWidth() * std::log2 ((float) n + 1.0f) / 6.02f; g.setColour (s == 0 ? pale() : white (0.8f)); g.fillRoundedRectangle (x + (s == 0 ? 0.0f : 3.0f), w.getBottom() - v * w.getHeight(), 2.2f, v * w.getHeight(), 1.0f); }
        const float shift = reads ("Formant shift"); name (g, w.withHeight (14.0f), top > 1.0e-5f ? "What sounds, partial 1 to 64" : "Play a key: its partials stand here"); name (g, w.withHeight (14.0f), "Formants " + String (shift >= 0.0f ? "+" : "") + String (shift, 1) + " st", Justification::centredRight);
    }

    bool press (const MouseEvent& e) override { hold_ = 0; if (part() == 1) return false; if (time_.contains (e.position)) { hold_ = 2; when_ = jlimit (0.0f, 1.0f, (e.position.x - time_.getX()) / time_.getWidth()); return true; } if (! bars_.contains (e.position)) return false; hold_ = 1; last_ = e.position; over_ = at (e.position.x); put (over_, high (e.position.y)); keep (true); return true; }
    void pull (const MouseEvent& e) override
    {
        if (hold_ == 2) { when_ = jlimit (0.0f, 1.0f, (e.position.x - time_.getX()) / time_.getWidth()); return; } if (hold_ != 1) return; const int a = at (last_.x), b = at (e.position.x); const float ya = high (last_.y), yb = high (e.position.y); for (int n = jmin (a, b); n <= jmax (a, b); ++n) put (n, a == b ? yb : ya + (yb - ya) * (float) (n - a) / (float) (b - a)); last_ = e.position; over_ = b; keep (true);
    }
    void twice (const MouseEvent& e) override { if (part() == 0 && time_.contains (e.position)) when_ = -1.0f; else if (part() == 0 && bars_.contains (e.position)) { const int n = at (e.position.x); row().level[(size_t) n] = was_[(size_t) source_].level[(size_t) n]; row().course[(size_t) n] = was_[(size_t) source_].course[(size_t) n]; keep (false); } }
    void hover (Point<float> p) override { const int n = part() == 0 && bars_.contains (p) ? at (p.x) : -1; if (n != over_) { over_ = n; repaint(); } }
    bool moves (float) override
    {
        if (choice ("sound") != sound_) { read(); return true; } bool any = false; as<HasPartials> ([&] (HasPartials& p) { for (int s = 0; s < 2; ++s) for (int n = 0; n < kDrawn; ++n) { const float v = p.partialNow (s, n); any = any || v != now[(size_t) s][(size_t) n]; now[(size_t) s][(size_t) n] = v; } }); return any;
    }

    std::vector<PartialEdit> edits_; PartialSound now_, was_; std::array<std::array<float, kDrawn>, 2> now {}; Rectangle<float> bars_, time_, shape_; Point<float> last_; int source_ = 0, what_ = level, over_ = -1, hold_ = 0, sound_ = -1; float when_ = -1.0f;
};
} // namespace
std::unique_ptr<DeviceView> pagePartials (Context c) { return std::make_unique<PagePartials> (std::move (c)); }
} // namespace device
