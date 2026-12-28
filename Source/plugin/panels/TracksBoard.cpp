#include "TracksBoard.h"
#include "../Light.h"

#include <limits>

using namespace juce;
using song::Frame; using song::Where;

namespace
{
String timeOf (double seconds) { return seconds < 1.0 ? String (roundToInt (seconds * 1000.0)) + " ms" : String (seconds, 2) + " s"; }
String dB (float v) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; }
}

TracksBoard::TracksBoard (RigEditor& o) : o_ (o) { setWantsKeyboardFocus (true); setTitle ("Tracks"); }

// ==== where things are ====
const song::Clip* TracksBoard::clipOf (const Where& w) const { return isPositiveAndBelow (w.track, song::kTracks) && isPositiveAndBelow (w.clip, (int) t().state().tracks[(size_t) w.track].clips.size()) ? &t().state().tracks[(size_t) w.track].clips[(size_t) w.clip] : nullptr; }
Rectangle<float> TracksBoard::clipArea (const Where& w) const { const auto* c = clipOf (w); return c == nullptr ? Rectangle<float>() : row (w.track).reduced (0.0f, 3.0f).withLeft (xOf (c->at)).withRight (xOf (c->end())).withTrimmedRight (1.0f); }
Point<float> TracksBoard::handle (const Where& w, bool start) const { const auto a = clipArea (w); const auto* c = clipOf (w); return c == nullptr ? Point<float>() : Point<float> (start ? jlimit (a.getX() + 7.0f, jmax (a.getX() + 7.0f, a.getRight() - 7.0f), xOf (c->at + c->fadeIn)) : jlimit (jmin (a.getX() + 7.0f, a.getRight() - 7.0f), a.getRight() - 7.0f, xOf (c->end() - c->fadeOut)), a.getY() + 7.0f); }
Rectangle<float> TracksBoard::badge (int track, int k) const { const auto& c = t().state().tracks[(size_t) track].choices[(size_t) k]; const float a = jmax ((float) kHead, xOf (c.from)), b = jmin ((float) getWidth(), xOf (c.to)); return b - a < 48.0f ? Rectangle<float>() : Rectangle<float> (b - 47.0f, row (track).getBottom() - 23.0f, 42.0f, 16.0f); }
TracksBoard::Head TracksBoard::headOf (int i) const
{
    const auto r = row (i).withWidth ((float) kHead - 14.0f).reduced (4.0f, 6.0f); Head h; h.arm = Rectangle<float> (26.0f, 26.0f).withCentre ({ r.getX() + 13.0f, r.getCentreY() }); auto a = r.withTrimmedLeft (36.0f); auto top = a.removeFromTop (a.getHeight() * 0.5f); h.solo = top.removeFromRight (24.0f).withSizeKeepingCentre (22.0f, 18.0f); top.removeFromRight (2.0f); h.mute = top.removeFromRight (24.0f).withSizeKeepingCentre (22.0f, 18.0f); top.removeFromRight (2.0f); h.keys = top.removeFromRight (24.0f).withSizeKeepingCentre (22.0f, 18.0f); h.name = top.withTrimmedRight (4.0f); h.pan = a.removeFromRight (50.0f).withTrimmedLeft (8.0f); h.gain = a.withTrimmedRight (6.0f); return h;
}
bool TracksBoard::solos() const { for (const auto& x : t().state().tracks) if (x.solo && ! x.mute) return true; return false; }
Rectangle<float> TracksBoard::soloArea() const { return solos() ? Rectangle<float> (4.0f, 3.0f, 92.0f, 22.0f) : Rectangle<float>(); }
Rectangle<float> TracksBoard::mixText() const { return { (float) kHead - 72.0f, 4.0f, 54.0f, 20.0f }; }
Rectangle<float> TracksBoard::mixArea() const { return Rectangle<float> (40.0f, 4.0f, (float) kHead - 118.0f, 20.0f).withLeft (solos() ? 106.0f : 40.0f); }
TracksBoard::Drag TracksBoard::zoneAt (Point<float> p) const
{
    Drag d; d.from = p; if (p.y < (float) kRuler) { d.zone = p.x >= (float) kHead ? ruler : soloArea().contains (p) ? release : mixArea().expanded (4.0f, 2.0f).contains (p) ? mixGain : mixText().contains (p) ? mixPeak : none; return d; } d.track = rowAt (p.y); if (d.track < 0) return d;
    if (p.x < (float) kHead) { const auto h = headOf (d.track); d.zone = h.arm.expanded (3.0f).contains (p) ? arm : h.mute.contains (p) ? mute : h.solo.contains (p) ? solo : h.keys.contains (p) ? keys : h.gain.contains (p) ? gain : h.pan.contains (p) ? pan : h.name.contains (p) ? name : none; return d; }
    const auto& x = t().state().tracks[(size_t) d.track]; d.zone = lane; for (int k = 0; k < (int) x.choices.size(); ++k) if (badge (d.track, k).contains (p)) { d.zone = takes; d.choice = k; return d; }
    for (int k = 0; k < (int) x.clips.size(); ++k)
    {
        const auto a = clipArea ({ d.track, k }); if (p.x < a.getX() - 3.0f || p.x > a.getRight() + 3.0f || (d.clip >= 0 && p.x < a.getX())) continue; d.clip = k; const float edge = jmin (7.0f, a.getWidth() * 0.25f); const bool wide = a.getWidth() > 40.0f && p.y < a.getY() + 15.0f;
        d.zone = wide && p.getDistanceFrom (handle ({ d.track, k }, true)) < 8.0f ? fadeL : wide && p.getDistanceFrom (handle ({ d.track, k }, false)) < 8.0f ? fadeR : p.x < a.getX() + edge ? edgeL : p.x > a.getRight() - edge ? edgeR : body;
    }
    return d;
}

String TracksBoard::getTooltip()
{
    switch (hover_.zone)
    {
        case arm: return "Record goes on this track. Press again to disarm it";
        case mute: return "Mute"; case solo: return "Hear only this track, and others with S"; case keys: return "Notes on this track, and their editor";
        case gain: return "Level. Double-click for 0 dB"; case pan: return "Left and right. Double-click for the center"; case name: return "Double-click to rename, right-click for more";
        case ruler: return "Drag to mark a part, right-click to clear it. A press moves the line"; case edgeL: case edgeR: return "Pull to make it shorter or longer";
        case body: return theme::keys ("Drag to move, with Ctrl to copy, with Shift to choose several. The arrow keys move by a beat, with Shift by a bar, with Alt a little"); case fadeL: return "Pull for a fade in. Double-click for none"; case fadeR: return "Pull for a fade out. Double-click for none";
        case takes: return "Another take of this place (N)"; case mixGain: return "Level of the whole song"; case mixPeak: return "The highest peak so far. In red it was too loud. Press to clear"; case release: return "Hear all tracks again"; case none: case lane: break;
    }
    return {};
}

// ==== the view ====
void TracksBoard::zoom (double by, float x) { const Frame keep = frameAt (x); each_ = jlimit (rate() / 1200.0, jmax (rate() / 4.0, (double) jmax ((Frame) rate() * 30, t().state().length()) / (double) jmax (100, getWidth() - kHead) * 1.2), each_ * by); left_ = jmax ((Frame) 0, keep - (Frame) ((double) (x - (float) kHead) * each_)); repaint(); }
void TracksBoard::showAll() { each_ = jmax (rate() / 200.0, (double) jmax ((Frame) (rate() * 20.0), t().state().length()) / (double) jmax (100, getWidth() - kHead) * 1.06); left_ = 0; repaint(); }
void TracksBoard::follow() { const float x = xOf (t().position()); if (t().playing() && drag_.zone == none && (x > (float) getWidth() * 0.92f || x < (float) kHead)) left_ = jmax ((Frame) 0, t().position() - (Frame) (((double) getWidth() - kHead) * 0.12 * each_)); repaint(); }
void TracksBoard::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) { if (e.mods.isCommandDown()) zoom (w.deltaY > 0 ? 0.8 : 1.25, jmax ((float) kHead, e.position.x)); else { left_ = jmax ((Frame) 0, left_ - (Frame) ((double) (std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * 420.0 * each_)); repaint(); } }

// ==== what is done to the song ====
void TracksBoard::choose (int tr, Frame at) { chosen.clear(); const auto& c = t().state().tracks[(size_t) tr].clips; for (int k = 0; k < (int) c.size(); ++k) if (c[(size_t) k].at == at) chosen.push_back ({ tr, k }); }
void TracksBoard::chooseAll() { chosen.clear(); for (int i = 0; i < song::kTracks; ++i) for (int k = 0; k < (int) t().state().tracks[(size_t) i].clips.size(); ++k) chosen.push_back ({ i, k }); repaint(); }
void TracksBoard::removeChosen()
{
    auto all = std::exchange (chosen, {}); if (all.empty()) return; std::sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.track != b.track ? a.track < b.track : a.clip > b.clip; });
    t().edit ([&] (song::State& s) { for (const auto& w : all) { auto& c = s.tracks[(size_t) w.track].clips; if (w.clip < (int) c.size()) c.erase (c.begin() + w.clip); } }); done();
}
void TracksBoard::splitHere()
{
    const auto at = t().position(); int n = 0; std::vector<int> rows; for (const auto& w : chosen) if (std::find (rows.begin(), rows.end(), w.track) == rows.end()) rows.push_back (w.track); if (rows.empty()) rows.push_back (here);
    t().edit ([&] (song::State& s) { for (const int i : rows) for (int k = 0; k < (int) s.tracks[(size_t) i].clips.size(); ++k) if (song::split (s.tracks[(size_t) i], k, at)) { ++n; break; } }); chosen.clear(); say (n > 0 ? "Split" : "Nothing to split here. Move the line into a clip", {}, {}); done();
}
void TracksBoard::doubleIt()
{
    if (chosen.empty()) return; Frame a = std::numeric_limits<Frame>::max(), b = 0; for (const auto& w : chosen) if (const auto* c = clipOf (w)) { a = jmin (a, c->at); b = jmax (b, c->end()); } if (b <= a) return;
    const auto way = song::nearest (t().state(), chosen, b - a, 0, true); if (! way) return; std::vector<Where> now; t().edit ([&] (song::State& s) { now = song::move (s, chosen, *way, 0, true); }); chosen = now; done();
}
void TracksBoard::nudge (int way, const ModifierKeys& m)
{
    const double by = m.isAltDown() ? rate() * 0.01 : m.isShiftDown() ? bar() : beat(); if (chosen.empty()) { if (t().recording()) return; const auto at = t().position(); t().seek (jmax ((Frame) 0, m.isAltDown() ? at + (Frame) (by * way) : (Frame) std::llround ((way > 0 ? std::floor ((double) at / by + 1.001) : std::ceil ((double) at / by - 1.001)) * by))); repaint(); return; }
    const Frame f = (Frame) std::llround (by * way); if (! song::fits (t().state(), chosen, f, 0, false)) { say (way < 0 ? "Something stands before it" : "Something stands behind it", {}, {}); return; } std::vector<Where> now; t().edit ([&] (song::State& s) { now = song::move (s, chosen, f, 0, false); }); chosen = now; done();
}
void TracksBoard::nudgeTrack (int way)
{
    if (chosen.empty()) return; if (! song::fits (t().state(), chosen, 0, way, false)) { say ("There is no room on that track", {}, {}); return; } std::vector<Where> now; t().edit ([&] (song::State& s) { now = song::move (s, chosen, 0, way, false); }); chosen = now; if (! now.empty()) here = now[0].track; done();
}
void TracksBoard::releaseSolo() { t().edit ([] (song::State& s) { for (auto& x : s.tracks) x.solo = false; }); done(); }
void TracksBoard::setFade (bool in, double seconds) { t().edit ([&] (song::State& s) { for (const auto& w : chosen) if (isPositiveAndBelow (w.clip, (int) s.tracks[(size_t) w.track].clips.size())) { auto& c = s.tracks[(size_t) w.track].clips[(size_t) w.clip]; (in ? c.fadeIn : c.fadeOut) = (int) jmin ((Frame) (seconds * rate()), c.length - (in ? c.fadeOut : c.fadeIn)); } }); done(); }

// Several takes of one place: heard at once when another one is chosen, also while it plays.
void TracksBoard::playTake (int track, int k, int version) { t().edit ([&] (song::State& s) { song::choose (s.tracks[(size_t) track], k, version); }); chosen.clear(); done(); }
void TracksBoard::takeMenu (PopupMenu& m, int track, int k) const { const auto& c = t().state().tracks[(size_t) track].choices[(size_t) k]; for (int i = 0; i < (int) c.versions.size(); ++i) m.addItem (200 + i, c.versions[(size_t) i].name, true, i == c.chosen); }
void TracksBoard::pickTake (int track, int k)
{
    const auto& c = t().state().tracks[(size_t) track].choices[(size_t) k]; if (c.versions.size() == 2) { playTake (track, k, 1 - c.chosen); return; }
    PopupMenu m; takeMenu (m, track, k); m.addSeparator(); m.addItem (1, "Keep only the one that is heard"); m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (badge (track, k).toNearestInt())), [safe = SafePointer<TracksBoard> (this), track, k] (int r) { if (safe == nullptr || r == 0) return; if (r >= 200) safe->playTake (track, k, r - 200); else { safe->t().edit ([&] (song::State& s) { song::keepOnly (s.tracks[(size_t) track], k); }); safe->done(); } });
}
void TracksBoard::nextTake()
{
    const auto* c = one(); const int track = c != nullptr ? chosen[0].track : here, k = song::choiceAt (t().state().tracks[(size_t) track], c != nullptr ? c->at + c->length / 2 : t().position()); if (k < 0) { say ("There is only one take here", {}, {}); return; } const auto& x = t().state().tracks[(size_t) track].choices[(size_t) k]; const int next = (x.chosen + 1) % (int) x.versions.size(); const auto text = x.versions[(size_t) next].name; playTake (track, k, next); say (text + " is heard now", {}, {});
}

// ==== the mouse ====
void TracksBoard::mouseMove (const MouseEvent& e)
{
    const auto z = zoneAt (e.position); setMouseCursor (z.zone == edgeL || z.zone == edgeR || z.zone == gain || z.zone == pan || z.zone == mixGain || z.zone == fadeL || z.zone == fadeR ? MouseCursor::LeftRightResizeCursor : z.zone == body ? MouseCursor::DraggingHandCursor : z.zone == none || z.zone == lane ? MouseCursor::NormalCursor : MouseCursor::PointingHandCursor);
    if (z.track != hover_.track || z.clip != hover_.clip || z.zone != hover_.zone) { hover_ = z; repaint(); }
}
void TracksBoard::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus(); drag_ = zoneAt (e.position); last_ = e.position.x; drag_.start = frameAt (e.position.x); const int i = drag_.track; const bool popup = e.mods.isPopupMenu(), twice = e.getNumberOfClicks() > 1; if (t().recording()) { if (drag_.zone != ruler && drag_.zone != lane) say ("Stop the recording first", {}, {}); drag_.zone = none; return; }
    const auto flip = [&] (bool song::Track::* what) { t().edit ([i, what] (song::State& s) { auto& x = s.tracks[(size_t) i]; x.*what = ! (x.*what); }); done(); };
    switch (drag_.zone)
    {
        case arm: if (here == i) arms = ! arms; else { here = i; arms = true; } repaint(); break;
        case mute: flip (&song::Track::mute); break;
        case solo: flip (&song::Track::solo); break;
        case release: releaseSolo(); break;
        case mixPeak: mixTop = 0.0f; repaint(); break;
        case takes: pickTake (i, drag_.choice); drag_.zone = none; break;
        case keys:
        {
            // An empty track becomes one for notes; one that is shows them.
            const auto& tr = t().state().tracks[(size_t) i]; here = i; if (tr.notes.is) { if (openRoll) openRoll (i); }
            else if (! tr.clips.empty()) say ("This track holds audio. Notes need an empty one", {}, {}); else { t().edit ([i] (song::State& x) { x.tracks[(size_t) i].notes.is = true; }); say ("Notes go on this track now. Press R and play an instrument", {}, {}); done(); }
            drag_.zone = none; repaint(); break;
        }
        case body: case edgeL: case edgeR: case fadeL: case fadeR:
        {
            const Where w { i, drag_.clip }; here = i; if (e.mods.isShiftDown() && drag_.zone == body) { if (const auto f = std::find (chosen.begin(), chosen.end(), w); f != chosen.end()) chosen.erase (f); else chosen.push_back (w); drag_.zone = none; repaint(); break; }
            if (! isChosen (i, drag_.clip) || (drag_.zone != body && ! popup)) chosen = { w }; drag_.was = *clipOf (w); if (popup) { menu(); drag_.zone = none; } else if (twice && (drag_.zone == fadeL || drag_.zone == fadeR)) { setFade (drag_.zone == fadeL, 0.0); drag_.zone = none; } repaint(); break;
        }
        case gain: case pan: if (twice) { const bool p = drag_.zone == pan; t().edit ([i, p] (song::State& s) { (p ? s.tracks[(size_t) i].pan : s.tracks[(size_t) i].gainDb) = 0.0f; }); drag_.zone = none; done(); } break;
        case mixGain: if (twice) { t().edit ([] (song::State& s) { s.masterDb = 0.0f; }); drag_.zone = none; done(); } break;
        case lane: here = i; if (! e.mods.isShiftDown()) chosen.clear(); if (popup) { trackMenu (i); drag_.zone = none; } else if (twice && t().state().tracks[(size_t) i].notes.is && openRoll) { openRoll (i); drag_.zone = none; } repaint(); break;
        case name: here = i; if (popup) { trackMenu (i); drag_.zone = none; } else if (twice) rename (i); repaint(); break;
        case ruler: if (popup) { t().setCycle (0, 0); repaint(); drag_.zone = none; } break;
        case none: break;
    }
}
void TracksBoard::mouseDrag (const MouseEvent& e)
{
    if (drag_.zone == none || (! drag_.moved && e.getDistanceFromDragStart() < 4)) return; drag_.moved = true; const bool free = e.mods.isAltDown(); const int i = drag_.track; const float step = e.position.x - last_; last_ = e.position.x; const Frame by = frameAt (e.position.x) - drag_.start;
    switch (drag_.zone)
    {
        case ruler: t().setCycle (near (jmin (drag_.start, frameAt (e.position.x)), free), near (jmax (drag_.start, frameAt (e.position.x)), free)); break;
        case gain: case pan: { const bool p = drag_.zone == pan; t().edit ([&] (song::State& s) { auto& x = s.tracks[(size_t) i]; if (p) x.pan = jlimit (-1.0f, 1.0f, x.pan + step / 70.0f); else x.gainDb = jlimit (-60.0f, 12.0f, x.gainDb + step * 0.28f); }, drag_.began); drag_.began = true; break; }
        case mixGain: t().edit ([&] (song::State& s) { s.masterDb = jlimit (-60.0f, 12.0f, s.masterDb + step * 0.28f); }, drag_.began); drag_.began = true; break;
        case lane:
        {
            // A net over the clips: all that it touches are chosen.
            drag_.net = Rectangle<float> (drag_.from, e.position); chosen.clear(); for (int r = 0; r < song::kTracks; ++r) for (int k = 0; k < (int) t().state().tracks[(size_t) r].clips.size(); ++k) if (clipArea ({ r, k }).intersects (drag_.net)) chosen.push_back ({ r, k }); break;
        }
        case body:
        {
            // Nothing is changed before it is let go: what is shown is where it would stand.
            Frame least = std::numeric_limits<Frame>::max(); int lo = song::kTracks, hi = 0; for (const auto& w : chosen) if (const auto* c = clipOf (w)) { least = jmin (least, c->at); lo = jmin (lo, w.track); hi = jmax (hi, w.track); }
            drag_.by = jmax (-least, near (drag_.was.at + by, free) - drag_.was.at); const int r = rowAt (jlimit ((float) kRuler, row (song::kTracks - 1).getBottom() - 1.0f, e.position.y)); drag_.tracks = r < 0 ? 0 : jlimit (-lo, song::kTracks - 1 - hi, r - i); drag_.copy = e.mods.isCommandDown(); drag_.goal = song::nearest (t().state(), chosen, drag_.by, drag_.tracks, drag_.copy); break;
        }
        case edgeL: case edgeR: case fadeL: case fadeR:
        {
            auto c = drag_.was; const Frame least = (Frame) (rate() * 0.02), file = t().state().files[(size_t) c.file].length; const auto [before, behind] = song::between (t().state().tracks[(size_t) i], drag_.clip); auto z = drag_.zone;
            if (z == edgeL) { const Frame a = jlimit (jmax (before, c.at - c.from), jmax (jmax (before, c.at - c.from), c.end() - least), near (c.at + by, free)); c.from += a - c.at; c.length -= a - c.at; c.at = a; }
            else if (z == edgeR) { const Frame most = jmin (behind, c.at + file - c.from), b = jlimit (jmin (c.at + least, most), most, near (c.end() + by, free)); c.length = b - c.at; }
            else if (z == fadeL) c.fadeIn = (int) jlimit ((Frame) 0, c.length - c.fadeOut, frameAt (e.position.x) - c.at); else c.fadeOut = (int) jlimit ((Frame) 0, c.length - c.fadeIn, c.end() - frameAt (e.position.x));
            c.fadeIn = (int) jmin ((Frame) c.fadeIn, c.length); c.fadeOut = (int) jmin ((Frame) c.fadeOut, c.length - c.fadeIn); const int k = drag_.clip; t().edit ([&] (song::State& s) { s.tracks[(size_t) i].clips[(size_t) k] = c; }, drag_.began); drag_.began = true; break;
        }
        default: break;
    }
    repaint();
}
void TracksBoard::mouseUp (const MouseEvent& e)
{
    const auto d = std::exchange (drag_, {}); if ((d.zone == ruler || d.zone == lane) && ! d.moved) t().seek (near (d.start, e.mods.isAltDown()));
    if (d.zone == body && d.moved)
    {
        if (! d.goal) say (t().state().tracks[(size_t) jlimit (0, song::kTracks - 1, d.track + d.tracks)].notes.is ? "That track is for notes" : "There is no room for it on that track", {}, {});
        else if (*d.goal != 0 || d.tracks != 0) { std::vector<Where> now; t().edit ([&] (song::State& s) { now = song::move (s, chosen, *d.goal, d.tracks, d.copy); }); chosen = now; if (! now.empty()) here = now[0].track; if (*d.goal != d.by) say ("Put where it fits, next to the other clip", {}, {}); done(); }
    }
    else if (d.moved && d.zone != lane && d.zone != ruler) done(); repaint();
}

// ==== menus ====
void TracksBoard::menu()
{
    const auto* c = one(); PopupMenu m, takeList, in, out; m.addItem (1, "Split at the line"); m.addItem (2, chosen.size() > 1 ? "Copy them behind themselves" : "Copy behind it"); if (c != nullptr) m.addItem (3, "Repeat this part (cycle)"); m.addSeparator();
    const int track = chosen.empty() ? -1 : chosen[0].track, k = c != nullptr ? song::choiceAt (t().state().tracks[(size_t) track], c->at + c->length / 2) : -1; if (k >= 0) { takeMenu (takeList, track, k); takeList.addSeparator(); takeList.addItem (7, "Keep only the one that is heard"); m.addSubMenu ("Takes", takeList); }
    const std::pair<double, const char*> fades[] { { 0.0, "None" }, { 0.01, "10 ms" }, { 0.05, "50 ms" }, { 0.25, "0.25 s" }, { 1.0, "1 s" }, { 4.0, "4 s" } }; for (int i = 0; i < 6; ++i) { in.addItem (20 + i, fades[i].second); out.addItem (30 + i, fades[i].second); } m.addSubMenu ("Fade in", in); m.addSubMenu ("Fade out", out); m.addSeparator(); m.addItem (4, "Louder by 3 dB"); m.addItem (5, "Softer by 3 dB");
    if (c != nullptr) { const auto& f = t().state().files[(size_t) c->file]; m.addSeparator(); if (t().lost (c->file)) m.addItem (9, "Find the missing file..."); else m.addItem (8, f.dry ? "Put the rig on this plain take" : "Put the rig on it, once more"); } m.addSeparator(); m.addItem (6, "Remove");
    m.showMenuAsync (PopupMenu::Options().withMousePosition(), [safe = SafePointer<TracksBoard> (this), track, k] (int r)
    {
        if (safe == nullptr || r == 0 || safe->chosen.empty()) return; auto& b = *safe; const auto* x = b.clipOf (b.chosen[0]); if (x == nullptr) return; const double seconds[] { 0.0, 0.01, 0.05, 0.25, 1.0, 4.0 };
        if (r == 1) b.splitHere(); else if (r == 2) b.doubleIt(); else if (r == 3) { b.t().setCycle (x->at, x->end()); b.repaint(); } else if (r == 6) b.removeChosen(); else if (r == 7) { b.t().edit ([&] (song::State& s) { song::keepOnly (s.tracks[(size_t) track], k); }); b.done(); } else if (r == 8) { if (b.again) b.again (track); } else if (r == 9) { if (b.find) b.find (x->file); } else if (r >= 200) b.playTake (track, k, r - 200); else if (r >= 30) b.setFade (false, seconds[r - 30]); else if (r >= 20) b.setFade (true, seconds[r - 20]);
        else { b.t().edit ([&] (song::State& s) { for (const auto& w : b.chosen) if (isPositiveAndBelow (w.clip, (int) s.tracks[(size_t) w.track].clips.size())) { auto& c = s.tracks[(size_t) w.track].clips[(size_t) w.clip]; c.gainDb = jlimit (-60.0f, 24.0f, c.gainDb + (r == 4 ? 3.0f : -3.0f)); } }); b.done(); }
    });
}
void TracksBoard::noteMenu (int i, int r, const String& id)
{
    if (r == 11) { if (openRoll) openRoll (i); return; } if (r == 12) { if (freeze) freeze (i); return; } if (r == 15) { if (openSound) openSound (i); return; } if (r == 13) t().unfreeze (i);
    else t().edit ([&] (song::State& s) { auto& p = s.tracks[(size_t) i].notes; if (r == 10) p.is = true; else if (r == 14) p = {}; else { p.instrument = id; p.settings.clear(); p.resource = {}; if (const auto* d = o_.def (id.toStdString())) for (const auto& x : d->info.params) p.settings.push_back (x.def); } }); done(); if (r > 100 && openSound) openSound (i);
}
void TracksBoard::trackMenu (int i)
{
    here = i; repaint(); PopupMenu m; const auto& x = t().state().tracks[(size_t) i]; const auto part = x.notes; const bool still = ! t().recording(); m.addItem (1, "Rename"); if (! part.is) m.addItem (2, "Send through the rig", still, x.through); m.addSeparator(); m.addItem (3, "Remove everything on it", still && (! x.clips.empty() || ! part.takes.empty())); m.addSeparator();
    if (! part.is) m.addItem (10, "Use this track for notes", still && x.clips.empty()); else { m.addItem (11, "Edit notes"); m.addItem (15, "Sound of its instrument", still && part.instrument.isNotEmpty() && ! part.frozen); m.addItem (12, "Freeze", still && ! part.frozen && part.end() > 0); m.addItem (13, "Unfreeze", still && part.frozen); m.addItem (14, "Use this track for audio", still && part.takes.empty()); }
    PopupMenu own; std::vector<String> ids; own.addItem (100, "The instrument of the rig", still, part.instrument.isEmpty()); for (const auto& d : o_.rig.registry().all()) if (d->info.instrument) { ids.push_back (d->info.id); own.addItem (100 + (int) ids.size(), fullName (d->info), still, part.instrument == String (d->info.id)); } if (part.is) m.addSubMenu ("Instrument", own, ! part.frozen);
    m.showMenuAsync (PopupMenu::Options().withMousePosition(), [safe = SafePointer<TracksBoard> (this), i, ids] (int r)
    {
        if (safe == nullptr || r == 0) return; if (r == 1) { safe->rename (i); return; } if (r >= 10) { safe->noteMenu (i, r, r > 100 ? ids[(size_t) (r - 101)] : String()); return; } const auto& s0 = safe->t().state(); const bool on = r == 2 && ! s0.tracks[(size_t) i].through, plain = ! s0.tracks[(size_t) i].clips.empty() && s0.files[(size_t) s0.tracks[(size_t) i].clips[0].file].dry;
        safe->t().edit ([&] (song::State& s) { if (r == 2) { for (auto& k : s.tracks) k.through = false; s.tracks[(size_t) i].through = on; } else { auto& k = s.tracks[(size_t) i]; k.clips.clear(); k.choices.clear(); k.notes.takes.clear(); k.notes.frozen = false; } }); safe->chosen.clear(); if (on) safe->say (plain ? "This track now plays the rig in place of your instrument" : "It goes through the rig now. It was not recorded plain, so the rig is on it twice", {}, {}); safe->done();
    });
}
void TracksBoard::rename (int i)
{
    auto* w = new AlertWindow ("Name of the track", {}, MessageBoxIconType::NoIcon, this); w->addTextEditor ("n", t().state().tracks[(size_t) i].name); w->addButton ("OK", 1, KeyPress (KeyPress::returnKey)); w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    w->enterModalState (true, ModalCallbackFunction::create ([safe = SafePointer<TracksBoard> (this), w, i] (int r) { const auto n = w->getTextEditorContents ("n").trim(); if (r == 1 && safe != nullptr && n.isNotEmpty()) { safe->t().edit ([&] (song::State& s) { s.tracks[(size_t) i].name = n; }); safe->done(); } }), true);
}

// ==== the picture ====
void TracksBoard::paint (Graphics& g)
{
    const auto& s = t().state(); const float bottom = row (song::kTracks - 1).getBottom(); const auto [from, to] = t().cycle(); const int taking = t().recordingOn(); const bool carried = drag_.zone == body && drag_.moved;
    {
        Graphics::ScopedSaveState keep (g); g.reduceClipRegion (kHead, 0, getWidth() - kHead, getHeight()); paintRuler (g, bottom); if (to > from) { const auto a = Rectangle<float> (xOf (from), 0.0f, jmax (2.0f, xOf (to) - xOf (from)), bottom); g.setColour (Colours::white.withAlpha (0.07f)); g.fillRect (a); g.setColour (theme::ink); g.fillRoundedRectangle (a.withHeight (4.0f), 2.0f); }
        for (int i = 0; i < song::kTracks; ++i)
        {
            const auto r = row (i); const auto& tr = s.tracks[(size_t) i]; if (i == here) { g.setColour (Colours::white.withAlpha (0.045f)); g.fillRect (r); } for (int k = 0; k < (int) tr.clips.size(); ++k) paintClip (g, i, k, carried && ! drag_.copy && isChosen (i, k)); if (tr.notes.is) paintNotes (g, tr, i);
            for (int k = 0; k < (int) tr.choices.size(); ++k) if (const auto b = badge (i, k); ! b.isEmpty()) { const auto& c = tr.choices[(size_t) k]; const bool over = hover_.zone == takes && hover_.track == i && hover_.choice == k; theme::fill (g, b, 8.5f, theme::ink.withAlpha (over ? 1.0f : 0.88f)); theme::write (g, String (c.chosen + 1) + " of " + String (c.versions.size()), b, theme::strong (10.5f), theme::night, Justification::centred); }
            if (i == taking) paintTake (g, r); if (i == drop_) { const float a = xOf (dropAt_), b = dropLong_ > 0 ? xOf (dropAt_ + dropLong_) : (float) getWidth(); g.setColour (Colours::white.withAlpha (0.16f)); g.fillRoundedRectangle (r.reduced (0.0f, 3.0f).withLeft (a).withRight (jmax (a + 4.0f, b)), 8.0f); }
        }
        if (carried) paintGhosts (g); if (drag_.zone == lane && drag_.moved) { g.setColour (Colours::white.withAlpha (0.08f)); g.fillRect (drag_.net); g.setColour (theme::ink.withAlpha (0.7f)); g.drawRect (drag_.net, 1.0f); }
        const float x = xOf (t().position()); g.setColour (taking >= 0 ? theme::record : theme::ink); g.fillRect (x - 0.75f, 0.0f, 1.5f, bottom); Path p; p.addTriangle (x - 6.0f, 0.0f, x + 6.0f, 0.0f, x, 9.0f); g.fillPath (p);
    }
    for (int i = 0; i < song::kTracks; ++i) paintHead (g, i); paintMix (g);
}
void TracksBoard::paintRuler (Graphics& g, float bottom)
{
    // Bars, and beats as soon as there is room for them; the same marks as on every scale.
    const double b = beat(); const int beats = t().state().beats; const double whole = b * beats, wide = whole / each_; int every = 1; while (wide * every < 46.0) every *= 2; const auto first = (int64) ((double) left_ / whole); const bool fine = b / each_ > 9.0;
    for (int64 k = first; ; ++k) { const float x = xOf ((Frame) std::llround ((double) k * whole)); if (x > (float) getWidth()) break; const bool named = k % every == 0; g.setColour (Colours::white.withAlpha (named ? 0.60f : 0.30f)); g.fillRect (x, named ? 14.0f : 20.0f, 1.5f, named ? 14.0f : 8.0f); if (named) theme::write (g, String (k + 1), { x + 5.0f, 9.0f, 40.0f, 14.0f }, theme::caption(), theme::dim); g.setColour (Colours::white.withAlpha (named ? 0.07f : 0.035f)); g.fillRect (x, (float) kRuler, 1.0f, bottom - (float) kRuler); if (fine) for (int j = 1; j < beats; ++j) { g.setColour (Colours::white.withAlpha (0.25f)); g.fillRect (xOf ((Frame) std::llround (((double) k + (double) j / beats) * whole)), 23.0f, 1.0f, 5.0f); } }
}
void TracksBoard::paintClip (Graphics& g, int i, int k, bool ghostly)
{
    const auto& tr = t().state().tracks[(size_t) i]; const auto& c = tr.clips[(size_t) k]; const auto& file = t().state().files[(size_t) c.file]; const bool on = isChosen (i, k), quiet = tr.mute || ghostly, lost = t().lost (c.file); const auto a = clipArea ({ i, k }); if (a.getRight() < (float) kHead || a.getX() > (float) getWidth()) return; const auto shape = theme::smooth (a, jmin (8.0f, a.getWidth() * 0.4f));
    if (lost)
    {
        // Its place and its length stay; there is only nothing to hear.
        g.setColour (theme::alarm.withAlpha (0.08f)); g.fillPath (shape); Path dashed; const float dash[] { 5.0f, 4.0f }; PathStrokeType (1.4f).createDashedStroke (dashed, shape, dash, 2); g.setColour (theme::alarm); g.fillPath (dashed); if (a.getWidth() > 60.0f) theme::write (g, "Missing: " + file.name, Rectangle<float> (jmax (a.getX(), (float) kHead) + 8.0f, a.getY(), a.getWidth() - 16.0f, a.getHeight()), theme::caption(), theme::alarm); if (on) { g.setColour (theme::ink); g.strokePath (shape, PathStrokeType (1.8f)); } return;
    }
    g.setColour (Colours::white.withAlpha (ghostly ? 0.05f : on ? 0.20f : 0.11f)); g.fillPath (shape);
    const float x0 = jmax (a.getX(), (float) kHead), x1 = jmin (a.getRight(), (float) getWidth()); const int n = jmax (1, (int) ((x1 - x0) / 3.0f)); const Frame f0 = c.from + (Frame) ((double) (x0 - a.getX()) * each_), len = (Frame) ((double) (n * 3) * each_); const float loud = Decibels::decibelsToGain (c.gainDb); const auto p = t().peaks (c.file, f0, len, n); const auto in = a.reduced (0.0f, 6.0f).withTrimmedTop (jmin (8.0f, a.getHeight() * 0.12f)); g.setColour (Colours::white.withAlpha (quiet ? 0.28f : 0.90f));
    for (int q = 0; q < (int) p.size(); ++q)
    {
        const Frame at = f0 - c.from + (Frame) ((q + 0.5) * 3.0 * each_), left = c.length - at; const float fade = (c.fadeIn > 0 && at < c.fadeIn ? jmax (0.0f, (float) at / (float) c.fadeIn) : 1.0f) * (c.fadeOut > 0 && left < c.fadeOut ? jmax (0.0f, (float) left / (float) c.fadeOut) : 1.0f), h = jlimit (1.5f, in.getHeight(), p[(size_t) q] * std::sqrt (loud * fade) * in.getHeight()); g.fillRect (x0 + (float) q * 3.0f + 0.5f, in.getCentreY() - h * 0.5f, 1.8f, h);
    }
    // What fades is drawn as the line it follows; the two dots at the top are pulled.
    const auto slope = [&] (bool start) { const float w = (float) ((double) (start ? c.fadeIn : c.fadeOut) / each_); if (w < 3.0f) return; const float x = start ? a.getX() : a.getRight(), y = start ? x + w : x - w; g.setColour (theme::ink.withAlpha (quiet ? 0.3f : 0.8f)); g.drawLine (x, a.getBottom() - 2.0f, y, a.getY() + 7.0f, 1.2f); }; slope (true); slope (false);
    const bool near1 = ! ghostly && a.getWidth() > 40.0f && ((hover_.track == i && hover_.clip == k) || on); if (near1) for (const bool start : { true, false }) { const auto h = handle ({ i, k }, start); const bool hot = hover_.track == i && hover_.clip == k && hover_.zone == (start ? fadeL : fadeR); g.setColour (theme::ink); g.fillEllipse (Rectangle<float> (hot ? 10.0f : 7.0f, hot ? 10.0f : 7.0f).withCentre (h)); }
    if (a.getWidth() > 60.0f) theme::write (g, file.title + (file.dry ? String::fromUTF8 (" · plain") : String()), Rectangle<float> (jmax (a.getX(), (float) kHead) + (near1 ? 18.0f : 8.0f), a.getY() + 1.0f, a.getWidth() - (near1 ? 36.0f : 16.0f), 14.0f), theme::caption(), theme::ink.withAlpha (ghostly ? 0.35f : 0.75f)); if (on && ! ghostly) { g.setColour (theme::ink); g.strokePath (shape, PathStrokeType (1.8f)); }
    if ((drag_.zone == fadeL || drag_.zone == fadeR) && drag_.moved && drag_.track == i && drag_.clip == k) { const bool start = drag_.zone == fadeL; const auto h = handle ({ i, k }, start); const auto w = Rectangle<float> (64.0f, 18.0f).withCentre ({ start ? h.x + 42.0f : h.x - 42.0f, h.y + 10.0f }); theme::fill (g, w, 9.0f, theme::lifted); theme::write (g, timeOf ((double) (start ? c.fadeIn : c.fadeOut) / rate()), w, theme::caption(), theme::ink, Justification::centred); }
}
// Where the clips would stand. In red what would lie over something else, in white the place they get instead.
void TracksBoard::paintGhosts (Graphics& g)
{
    const bool right = drag_.goal && *drag_.goal == drag_.by; const auto draw = [&] (Frame by, bool good) { for (const auto& w : chosen) if (const auto* c = clipOf (w)) { const auto a = row (w.track + drag_.tracks).reduced (0.0f, 3.0f).withLeft (xOf (c->at + by)).withRight (xOf (c->end() + by)).withTrimmedRight (1.0f); const auto shape = theme::smooth (a, jmin (8.0f, a.getWidth() * 0.4f)); g.setColour (good ? Colours::white.withAlpha (0.24f) : theme::alarm.withAlpha (0.16f)); g.fillPath (shape); if (good) { g.setColour (theme::ink); g.strokePath (shape, PathStrokeType (1.8f)); } else { Path dashed; const float dash[] { 5.0f, 4.0f }; PathStrokeType (1.4f).createDashedStroke (dashed, shape, dash, 2); g.setColour (theme::alarm); g.fillPath (dashed); } } };
    if (! right) draw (drag_.by, false); if (drag_.goal) draw (*drag_.goal, true);
}
// The notes of every take that is on, each as long as it is held; the brighter, the harder it was struck.
void TracksBoard::paintNotes (Graphics& g, const song::Track& tr, int i)
{
    int low = 127, high = 0; Frame first = std::numeric_limits<Frame>::max(), last = 0; for (const auto& k : tr.notes.takes) if (k.on) for (const auto& n : k.notes) { low = jmin (low, n.note); high = jmax (high, n.note); first = jmin (first, n.at); last = jmax (last, n.end()); }
    const auto r = row (i).reduced (0.0f, 3.0f); if (last == 0) { theme::write (g, "Press R and play an instrument, or double-click to write notes", r.withLeft ((float) kHead + 12.0f), theme::caption(), theme::faint); return; }
    const auto a = r.withLeft (xOf (first)).withRight (jmax (xOf (first) + 6.0f, xOf (last))); if (a.getRight() < (float) kHead || a.getX() > (float) getWidth()) return; g.setColour (Colours::white.withAlpha (0.11f)); g.fillPath (theme::smooth (a, jmin (8.0f, a.getWidth() * 0.4f)));
    const auto in = a.reduced (0.0f, 7.0f); const float step = in.getHeight() / (float) jmax (6, high - low + 1), tall = jlimit (2.0f, 5.0f, step * 0.8f), top = in.getCentreY() - step * (float) (high - low + 1) * 0.5f;
    for (const auto& k : tr.notes.takes) if (k.on) for (const auto& n : k.notes) { const float x = xOf (n.at), w = jmax (2.0f, xOf (n.end()) - x - 1.0f); if (x > (float) getWidth() || x + w < (float) kHead) continue; g.setColour (Colours::white.withAlpha ((tr.mute ? 0.3f : 1.0f) * (0.45f + 0.55f * n.strength))); g.fillRoundedRectangle (x, top + step * (float) (high - n.note) + (step - tall) * 0.5f, w, tall, jmin (2.0f, tall * 0.5f)); }
    const auto word = tr.notes.frozen ? String ("Frozen") : t().missing (i) ? "Its instrument is missing: " + tr.notes.instrument : String(); if (word.isNotEmpty()) theme::write (g, word, a.withTrimmedLeft (7.0f).withHeight (14.0f), theme::caption(), t().missing (i) ? theme::alarm : theme::ink.withAlpha (0.75f));
}
void TracksBoard::paintTake (Graphics& g, Rectangle<float> r) { const auto pos = t().position(); const auto from = pos - (Frame) (t().recorded() * rate()); const auto a = r.reduced (0.0f, 3.0f).withLeft (xOf (jmax ((Frame) 0, from))).withRight (xOf (pos)); if (t().recorded() <= 0.0) return; g.setColour (theme::record.withAlpha (0.42f)); g.fillRoundedRectangle (a, 6.0f); }

// One scale for a fader and its level: marks that light up with the sound, and the mark that is pulled.
namespace { void fader (Graphics& g, Rectangle<float> a, float level, float db) { const auto s = a.withSizeKeepingCentre (a.getWidth(), 10.0f); const int n = jmax (8, (int) (s.getWidth() / 5.0f)); const float lit = jlimit (0.0f, 1.0f, 1.0f + Decibels::gainToDecibels (level, -48.0f) / 48.0f), at = jlimit (0.0f, 1.0f, (db + 60.0f) / 72.0f); for (int k = 0; k < n; ++k) { const float u = ((float) k + 0.5f) / (float) n; g.setColour (u <= lit ? (level > 0.99f ? theme::alarm : theme::ink) : Colours::white.withAlpha (0.24f)); g.fillRect (s.getX() + (s.getWidth() - 1.5f) * (float) k / (float) (n - 1), s.getY() + 2.0f, 1.5f, 6.0f); } g.setColour (theme::ink); g.fillRoundedRectangle (s.getX() + (s.getWidth() - 3.0f) * at, s.getY() - 2.0f, 3.0f, 14.0f, 1.5f); } }
void TracksBoard::paintHead (Graphics& g, int i)
{
    const auto& tr = t().state().tracks[(size_t) i]; const auto h = headOf (i); const auto r = row (i); const bool armed = i == here && arms, runs = t().recordingOn() == i; if (i == here) theme::fill (g, r.withWidth ((float) kHead - 10.0f).reduced (0.0f, 2.0f), 12.0f, Colours::white.withAlpha (0.09f));
    g.setColour (theme::record.withAlpha (armed ? 1.0f : 0.40f)); if (armed || runs) g.fillEllipse (h.arm.reduced (runs ? 3.0f : 6.0f)); else g.drawEllipse (h.arm.reduced (6.5f), 1.6f); theme::write (g, (tr.name.isEmpty() ? "Track " + String (i + 1) : tr.name) + (tr.through ? String::fromUTF8 (" → Rig") : String()), h.name, i == here ? theme::bodyStrong() : theme::body(), tr.mute ? theme::faint : theme::ink);
    const auto key = [&] (Rectangle<float> a, const char* s, bool on) { theme::fill (g, a, 6.0f, on ? theme::ink : Colours::white.withAlpha (0.10f)); theme::write (g, s, a, on ? theme::strong (11.0f) : theme::font (11.0f), on ? theme::night : theme::dim, Justification::centred); }; key (h.mute, "M", tr.mute); key (h.solo, "S", tr.solo); key (h.keys, "", tr.notes.is);
    { const auto k = h.keys.withSizeKeepingCentre (12.0f, 9.0f); g.setColour (tr.notes.is ? theme::night : theme::dim); for (int j = 0; j < 3; ++j) g.fillRoundedRectangle (k.getX() + 4.4f * (float) j, k.getY(), 3.2f, 9.0f, 1.0f); }
    fader (g, h.gain, levels[(size_t) i], tr.gainDb); const auto q = h.pan.withSizeKeepingCentre (h.pan.getWidth(), 10.0f); for (int k = 0; k < 9; ++k) { g.setColour (Colours::white.withAlpha (k == 4 ? 0.55f : 0.24f)); g.fillRect (q.getX() + (q.getWidth() - 1.5f) * (float) k / 8.0f, q.getY() + 2.0f, 1.5f, 6.0f); } g.setColour (theme::ink); g.fillRoundedRectangle (q.getX() + (q.getWidth() - 3.0f) * (tr.pan + 1.0f) * 0.5f, q.getY() - 2.0f, 3.0f, 14.0f, 1.5f);
    if (drag_.track == i && drag_.moved && (drag_.zone == gain || drag_.zone == pan)) { const auto v = drag_.zone == gain ? dB (tr.gainDb) : std::abs (tr.pan) < 0.01f ? String ("Center") : String (roundToInt (std::abs (tr.pan) * 100.0f)) + (tr.pan < 0 ? " left" : " right"); theme::fill (g, h.name, 6.0f, theme::ground); theme::write (g, v, h.name, theme::bodyStrong(), theme::ink); }
}
// The whole mix, above the tracks: its fader, its level, and the highest there was until it is pressed.
void TracksBoard::paintMix (Graphics& g)
{
    const auto a = mixArea(); if (const auto s = soloArea(); ! s.isEmpty()) { theme::fill (g, s, 11.0f, hover_.zone == release ? theme::ink : theme::ink.withAlpha (0.9f)); theme::write (g, "Release solo", s, theme::strong (11.5f), theme::night, Justification::centred); } else theme::write (g, "Mix", { 5.0f, a.getY(), 34.0f, a.getHeight() }, theme::body(), theme::ink); fader (g, a, mix, t().state().masterDb);
    const bool over = mixTop > 1.0f; const auto text = drag_.zone == mixGain && drag_.moved ? dB (t().state().masterDb) : mixTop <= 0.0001f ? String() : dB (Decibels::gainToDecibels (mixTop)); if (over && drag_.zone != mixGain) theme::fill (g, mixText(), 6.0f, theme::alarm); theme::write (g, text, mixText(), over && drag_.zone != mixGain ? theme::strong (11.5f) : theme::caption(), over && drag_.zone != mixGain ? theme::night : theme::dim, Justification::centred);
}
