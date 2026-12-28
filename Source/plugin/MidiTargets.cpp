#include "MidiTargets.h"
#include "PluginEditor.h"
#include "Replace.h"
#include "SetList.h"

using namespace juce;
using T = mr::Binding::Target;

namespace
{
String text (const std::string& s) { return String::fromUTF8 (s.c_str()); }
mr::Binding make (T target, int param = 0, mr::BlockId block = 0) { mr::Binding b; b.target = target; b.param = param; b.block = block; return b; }
// With the effect it belongs to.
String whole (const RigEditor& o, const mr::Binding& b) { const auto* k = o.block (b.block); const auto* d = k != nullptr && ! mr::ofStage (b) ? o.def (k->effectId) : nullptr; return miditargets::name (o, b) + (d != nullptr ? ", " + fullName (d->info) : String()); }
bool sameHand (const mr::Binding& a, const mr::Binding& b) { return a.source == b.source && a.sourceIndex == b.sourceIndex && (a.midiChannel == b.midiChannel || a.midiChannel == 0 || b.midiChannel == 0); }
}

namespace miditargets
{
String name (const RigEditor& o, const mr::Binding& b)
{
    switch (b.target)
    {
        case T::enabled:  return "On / off";
        case T::mix:      return "Mix";
        case T::level:    return "Level";
        case T::tempoTap: return "Tap tempo";
        case T::tuner:    return "Tuner";
        case T::looper:   { const auto n = text (mr::Looper::commandName (b.param)); return n.isEmpty() ? String ("Looper") : "Looper: " + n; }
        case T::drums:    { const auto n = text (mr::DrumMachine::commandName ((mr::DrumCommand) b.param)); return n.isEmpty() ? String ("Drums") : "Drums: " + n; }
        case T::scene:
        {
            const auto number = "Scene " + String (b.param + 1); if (! isPositiveAndBelow (b.param, mr::kNumScenes)) return number;
            const auto called = text (o.state.scenes[(size_t) b.param].name); return called.isEmpty() || called == number ? number : number + ", " + called;
        }
        case T::keys:     { const char* const names[] { "All notes off", "Hold", "Arpeggio", "Steps" }; return "Keys: " + String (names[jlimit (0, 3, b.param)]); }
        case T::preset:   return b.param == 1 ? "Next preset" : "Previous preset";
        case T::parameter: break;
    }
    if (b.param == mr::kOneMix) return "Mix";
    const auto* k = o.block (b.block); const auto* d = k != nullptr ? o.def (k->effectId) : nullptr;
    return d != nullptr && isPositiveAndBelow (b.param, (int) d->info.params.size()) ? text (d->info.params[(size_t) b.param].name) : String ("-");
}

bool isPress (const mr::Binding& b) { return b.target != T::parameter && b.target != T::mix && b.target != T::level; }

void fill (const RigEditor& o, PopupMenu& m, std::vector<mr::Binding>& list, int first)
{
    const auto add = [&] (PopupMenu& to, const mr::Binding& b, const String& called = {}) { to.addItem (first + (int) list.size(), called.isEmpty() ? name (o, b) : called); list.push_back (b); };

    m.addSectionHeader ("In every preset"); add (m, make (T::preset, 1)); add (m, make (T::preset, 0));
    PopupMenu scenes, looper, drums;
    for (int i = 0; i < mr::kNumScenes; ++i) add (scenes, make (T::scene, i));
    m.addSubMenu ("Scenes", scenes); add (m, make (T::tempoTap)); add (m, make (T::tuner));

    // The track that is chosen first: one pedal is enough for a loop.
    constexpr int each = mr::Looper::kTracks + 1; const auto command = [] (int c) { return text (mr::Looper::commandName (c)); };
    for (int a = 0; a < (int) mr::Looper::Action::count; ++a) if (const auto n = command (a * each); n.isNotEmpty()) add (looper, make (T::looper, a * each), n);
    looper.addSeparator();
    for (int t = 1; t < each; ++t) { PopupMenu track; for (int a = 0; a < (int) mr::Looper::Action::count; ++a) if (const auto n = command (a * each + t); n.isNotEmpty()) add (track, make (T::looper, a * each + t), n); looper.addSubMenu ("Track " + String (t), track); }
    m.addSubMenu ("Looper", looper);
    for (int c = 0; c < (int) mr::DrumCommand::count; ++c) add (drums, make (T::drums, c), text (mr::DrumMachine::commandName ((mr::DrumCommand) c)));
    m.addSubMenu ("Drums", drums);

    PopupMenu keys; for (int c = 0; c < 4; ++c) add (keys, make (T::keys, c), name (o, make (T::keys, c)).fromFirstOccurrenceOf (": ", false, false)); m.addSubMenu ("Keys", keys);

    if (o.state.blocks.empty()) return;
    m.addSeparator(); m.addSectionHeader ("Only in " + text (o.state.name));
    for (const auto& b : o.state.blocks)
    {
        const auto* d = o.def (b.effectId); if (d == nullptr) continue;
        PopupMenu sub; add (sub, make (T::enabled, 0, b.id)); if (! d->info.params.empty()) sub.addSeparator();
        for (int i = 0; i < (int) d->info.params.size(); ++i) add (sub, make (T::parameter, i, b.id));
        sub.addSeparator(); add (sub, make (T::mix, 0, b.id), "Mix of the whole effect"); add (sub, make (T::level, 0, b.id), "Level of the effect");
        m.addSubMenu (fullName (d->info), sub);
    }
}

String learned (const RigEditor& o, const mr::Binding& b)
{
    const auto who = words::control (b); const auto here = [&] (bool stage) { for (const auto& x : o.state.bindings) if (sameHand (x, b) && ! mr::sameJob (x, b) && (stage || ! mr::ofStage (x))) return whole (o, x); return String(); };
    if (! mr::ofStage (b))
    {
        // The preset comes first: what this pedal does everywhere else rests here.
        for (const auto& x : o.rig.pedals()) if (sameHand (x, b)) return who + " now controls " + whole (o, b) + ". In this preset it no longer does " + name (o, x);
        return who + " now controls " + whole (o, b);
    }
    if (const auto other = here (true); other.isNotEmpty()) return who + " now controls " + name (o, b) + ", but not in this preset: here it controls " + other;
    if (b.target == T::preset) return who + " now plays the " + (b.param == 1 ? "next " : "previous ") + (setlist::playerFor (o.rig)->list().songs.empty() ? "preset" : "song of the set list");
    return who + " now controls " + name (o, b) + " in every preset";
}

void forget (RigEditor& o, const std::vector<mr::Binding>& all)
{
    if (all.empty()) return;
    const auto what = whole (o, all[0]); StringArray who; for (const auto& b : all) who.addIfNotAlreadyThere (words::control (b));
    std::vector<std::function<void()>> back; for (const auto& b : all) back.push_back (o.rig.dropPedal (b)); o.refresh();
    o.message (who.joinIntoString (", ") + (who.size() == 1 ? " no longer controls " : " no longer control ") + what, "Undo", [&o, back] { for (const auto& fn : back) fn(); o.refresh(); });
}
}
