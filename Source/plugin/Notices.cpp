#include "Notices.h"
#include "MidiTargets.h"
#include "PluginEditor.h"
#include "Replace.h"

using namespace juce;
using K = mr::BlockTrouble::Kind;

namespace
{
String text (const std::string& s) { return String::fromUTF8 (s.c_str()); }
String fileName (const std::string& path) { return text (path).replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false); }
String tempo (double bpm) { return std::abs (bpm - std::round (bpm)) < 0.05 ? String (roundToInt (bpm)) : String (bpm, 1); }
bool same (const std::vector<mr::BlockTrouble>& a, const std::vector<mr::BlockTrouble>& b) { return std::equal (a.begin(), a.end(), b.begin(), b.end(), [] (auto& x, auto& y) { return x.block == y.block && x.kind == y.kind && x.reason == y.reason && x.givenUp == y.givenUp; }); }
}

const mr::BlockTrouble* Notices::of (mr::BlockId id) const { for (const auto& t : now_) if (t.block == id) return &t; return nullptr; }

String Notices::brief (const mr::BlockTrouble& t)
{
    switch (t.kind)
    {
        case K::missingEffect:  return "Not in this version";
        case K::missingFile:    return "File is missing";
        case K::unreadableFile: return "File is damaged";
        case K::faulty:         break;
    }
    return t.givenUp ? "Failed, silent" : "Failed, muted";
}

void Notices::tick()
{
    struct Seen { std::vector<mr::BlockTrouble> troubles; uint64_t rig; double offered, heard; mr::TempoOwner owner; std::vector<mr::Binding> waiting, bindings; bool lent; };
    auto s = o.rig.edit ([] (mr::Engine& e) { return Seen { e.troubles(), e.rigNumber(), e.takesTempoLater() ? 0.0 : e.offeredTempo(), e.state().bpm, e.tempoOwner(), e.waiting(), e.state().bindings, &e.state() != &e.ownState() }; });
    if (s.lent) return;                                     // another rig is listened to for a moment
    const bool other = std::exchange (rig_, s.rig) != s.rig;
    if (other) { told_.clear(); lines_.clear(); freed_ = false; }
    look (s.troubles);
    for (const auto& b : o.rig.pedals()) s.bindings.push_back (b);
    sayLearned (s.bindings);
    if (const auto t = o.rig.pedalTrouble(); t.isNotEmpty()) lines_.push_back ({ t, {}, {} });
    sayTempo (s.offered, s.heard, s.owner, other);

    // The first time a knob waits it is explained; afterwards the player knows.
    for (const auto& b : s.waiting)
        if (knobs_.insert (b.sourceIndex).second)
            if (const auto* k = o.block (b.block))
            {
                const auto* d = o.def (k->effectId); const bool one = d != nullptr && b.target == mr::Binding::Target::parameter && isPositiveAndBelow (b.param, (int) jmin (d->info.params.size(), k->values.size()));
                lines_.push_back ({ "CC " + String (b.sourceIndex) + " takes over when it meets " + (one ? text (d->info.params[(size_t) b.param].name) + " " + device::format (d->info.params[(size_t) b.param], k->values[(size_t) b.param]) : String ("the value")), {}, {} });
            }

    if (! lines_.empty() && o.quiet()) { const auto l = std::move (lines_.front()); lines_.pop_front(); o.message (l.text, l.action, l.go); }
}

void Notices::look (const std::vector<mr::BlockTrouble>& all)
{
    if (! same (all, now_)) { now_ = all; o.refresh(); }
    std::vector<mr::BlockTrouble> fresh; for (const auto& t : now_) if (told_.insert (t.block).second) fresh.push_back (t);
    if (fresh.empty()) return;
    const auto& t = fresh.front(); const auto id = t.block;
    const auto name = [this] (mr::BlockId i) { const auto* b = o.block (i); const auto* d = b != nullptr ? o.def (b->effectId) : nullptr; return d != nullptr ? fullName (d->info) : String ("An effect"); };
    if (fresh.size() > 1) lines_.push_back ({ String ((int) fresh.size()) + " effects do not work as they were saved", "Show the first", [this, id] { show (id); } });
    else if (t.kind == K::missingEffect) lines_.push_back ({ "An effect of this rig is not in this version", "Show it", [this, id] { show (id); } });
    else if (t.kind == K::faulty) lines_.push_back ({ name (id) + (t.givenUp ? " has failed and stays silent" : " has failed and is tried again"), "Show it", [this, id] { show (id); } });
    else lines_.push_back ({ fileName (t.file) + (t.kind == K::missingFile ? " is missing" : " cannot be read"), "Show it", [this, id] { show (id); } });
}

// The sheet of the Play page says this itself.
void Notices::sayLearned (const std::vector<mr::Binding>& all)
{
    const int now = o.rig.learned();
    if (std::exchange (learned_, now) != now && o.place() != RigEditor::playPlace)
        for (const auto& b : all)
            if (b.source == mr::Binding::Source::midiCc && std::none_of (before_.begin(), before_.end(), [&] (auto& x) { return x.source == b.source && x.sourceIndex == b.sourceIndex && x.midiChannel == b.midiChannel && x.target == b.target && x.block == b.block && x.param == b.param; }))
                o.message (miditargets::learned (o, b));
    before_ = all;
}

// While something runs that needs the tempo, another rig does not take it away. It says what it was made for.
void Notices::sayTempo (double offered, double heard, mr::TempoOwner owner, bool otherRig)
{
    using T = mr::TempoOwner; const bool fresh = offered > 0.0 && (offered != offered_ || otherRig), free = offered > 0.0 && owner == T::rig && owner_ != T::rig && ! freed_;
    offered_ = offered; owner_ = owner; if (! fresh && ! free) return;
    const bool loop = owner == T::loop || (owner == T::held && o.rig.loopTempo); if (owner == T::held && ! loop) return;       // the player has locked it and knows
    const auto to = tempo (offered); const auto take = [this, to]
    {
        const auto [later, who] = o.rig.edit ([] (mr::Engine& e) { e.takeTempo(); return std::pair (e.takesTempoLater(), e.tempoOwner()); });
        o.refresh(); if (later) o.message (to + (who == T::song ? " BPM as soon as the song stops" : " BPM as soon as the loops are cleared"));
    };
    if (owner == T::rig) freed_ = true;
    if (owner == T::rig) lines_.push_back ({ "This preset was made at " + to + " BPM", "Take " + to, take });
    else lines_.push_back ({ String (loop ? "The loop keeps " : owner == T::song ? "The song keeps " : "The drums keep ") + tempo (owner == T::song && o.rig.hostTempo() > 0.0 ? o.rig.hostTempo() : heard) + " BPM", "Take " + to + (owner == T::drums ? "" : " after it"), take });
}

void Notices::show (mr::BlockId id)
{
    const auto* b = o.block (id); if (b == nullptr) return;
    Selection s; s.kind = Selection::Kind::block; s.block = id; s.cell = b->cell; o.showTab (RigEditor::rigPlace); o.select (s);
}

void Notices::retry (mr::BlockId id)
{
    std::string why; const auto was = of (id) != nullptr ? of (id)->kind : K::faulty;
    const bool ok = o.rig.edit ([&] (mr::Engine& e) { return e.retry (id, why); });
    now_ = o.rig.edit ([] (mr::Engine& e) { return e.troubles(); }); o.refresh();
    if (! ok) { o.message (text (why)); return; }
    o.message (was == K::faulty ? "Trying again" : "The file is back");
}

// ==== on a card =======================================================================
Rectangle<float> Notices::button (Rectangle<float> tile) { return Rectangle<float> (jmin (62.0f, tile.getWidth() - 14.0f), 22.0f).withPosition (tile.getX() + 7.0f, tile.getBottom() - 28.0f); }
void Notices::sign (Graphics& g, Rectangle<float> a, float alpha)
{
    const auto c = a.getCentre(); const float r = jmin (a.getWidth(), a.getHeight()) * 0.5f;
    g.setColour (theme::alarm.withMultipliedAlpha (alpha)); g.drawEllipse (Rectangle<float> (2.0f * r - 1.5f, 2.0f * r - 1.5f).withCentre (c), 1.5f);
    g.fillRoundedRectangle (c.x - 0.9f, c.y - r * 0.52f, 1.8f, r * 0.62f, 0.9f); g.fillEllipse (Rectangle<float> (2.2f, 2.2f).withCentre ({ c.x, c.y + r * 0.42f }));
}
void Notices::paint (Graphics& g, const mr::BlockTrouble& t, Rectangle<float> tile, Rectangle<float> in, float alpha, bool over)
{
    const bool again = canRetry (t); const auto b = button (tile); if (again) in.setBottom (jmin (in.getBottom(), b.getY() - 2.0f)); in.removeFromTop (3.0f);
    const float side = jlimit (10.0f, 14.0f, in.getHeight() * 0.5f); sign (g, in.removeFromLeft (side).withHeight (side).translated (0.0f, 1.0f), alpha); in.removeFromLeft (5.0f);
    g.setColour (Colours::white.withAlpha (alpha)); g.setFont (theme::font (11.0f)); g.drawFittedText (brief (t), in.toNearestInt(), Justification::topLeft, jmax (1, (int) (in.getHeight() / 12.5f)), 0.8f);
    if (again) { theme::fill (g, b, 9.0f, theme::field (over).withMultipliedAlpha (alpha)); theme::write (g, "Try again", b, theme::font (11.0f), theme::ink.withMultipliedAlpha (alpha), Justification::centred); }
}
