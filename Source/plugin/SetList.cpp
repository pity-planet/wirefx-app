#include "SetList.h"
#include "Light.h"
#include <map>

namespace setlist
{
using namespace juce;

File fileFor() { return (testFolder != File() ? testFolder : RigProcessor::presetFolder().getParentDirectory()).getChildFile ("Set list.json"); }
static File lastGood (const File& f) { return f.getSiblingFile (f.getFileNameWithoutExtension() + " (last good)" + f.getFileExtension()); }

static String toText (const List& l)
{
    Array<var> songs;
    for (const auto& s : l.songs) { auto* o = new DynamicObject(); o->setProperty ("title", s.title); o->setProperty ("source", s.source); o->setProperty ("notes", s.notes); o->setProperty ("bpm", s.bpm); o->setProperty ("scene", s.scene); songs.add (var (o)); }
    auto* o = new DynamicObject(); o->setProperty ("format", 1); o->setProperty ("name", l.name); o->setProperty ("at", l.at); o->setProperty ("count", songs.size()); o->setProperty ("songs", songs);
    return JSON::toString (var (o));
}
// A file that is cut short is no JSON; one whose songs are missing does not agree with its count.
static bool fromText (const String& text, List& out)
{
    var v; if (JSON::parse (text, v).failed() || ! v.isObject()) return false;
    const auto* songs = v["songs"].getArray(); if (songs == nullptr || (int) v["count"] != songs->size()) return false;
    List l; l.name = v["name"].toString();
    for (const auto& s : *songs)
    {
        if (! s.isObject()) return false;
        const double bpm = s["bpm"]; Song x; x.title = s["title"].toString(); x.source = s["source"].toString(); x.notes = s["notes"].toString(); x.bpm = std::isfinite (bpm) && bpm > 0.0 ? jlimit (20.0, 400.0, bpm) : 0.0; x.scene = jlimit (-1, mr::kNumScenes - 1, (int) s.getProperty ("scene", -1)); l.songs.push_back (x);
    }
    l.at = jlimit (-1, (int) l.songs.size() - 1, (int) v.getProperty ("at", -1)); out = std::move (l); return true;
}

bool write (const File& file, const List& l, String& error)
{
    file.getParentDirectory().createDirectory(); const auto text = toText (l); const auto fresh = file.getSiblingFile (file.getFileName() + ".new"), good = lastGood (file); List back;
    { FileOutputStream out (fresh); if (out.failedToOpen()) { error = "The set list cannot be written"; return false; } out.setPosition (0); out.truncate(); out.writeText (text, false, false, "\n"); out.flush(); if (out.getStatus().failed()) { error = "The disk does not take the set list"; return false; } }
    if (! fromText (fresh.loadFileAsString(), back) || back.songs.size() != l.songs.size()) { fresh.deleteFile(); error = "The set list did not reach the disk whole"; return false; }
    // Only a whole file may become the last good one. Between the two renames the backup is complete, and so is the new file.
    if (file.existsAsFile() && fromText (file.loadFileAsString(), back)) file.moveFileTo (good);
    if (! fresh.moveFileTo (file)) { error = "The set list is in use by another program"; return false; }
    return true;
}

Came read (const File& file, List& l)
{
    const auto good = lastGood (file), fresh = file.getSiblingFile (file.getFileName() + ".new");
    if (file.existsAsFile() && fromText (file.loadFileAsString(), l)) return Came::whole;
    const bool was = file.existsAsFile();
    // Broken off between the two renames: the new one is whole and only not in place yet.
    if (! was && fresh.existsAsFile() && fromText (fresh.loadFileAsString(), l)) { fresh.moveFileTo (file); return Came::whole; }
    if (good.existsAsFile() && fromText (good.loadFileAsString(), l)) { if (was) file.moveFileTo (file.getSiblingFile (file.getFileNameWithoutExtension() + " (damaged)" + file.getFileExtension())); good.copyFileTo (file); return Came::fromBackup; }
    if (was) file.moveFileTo (file.getSiblingFile (file.getFileNameWithoutExtension() + " (damaged)" + file.getFileExtension()));
    return was || good.existsAsFile() ? Came::lost : Came::nothing;
}

void begin (mr::RigState& r, const Song& s)
{
    if (s.bpm > 0.0) r.bpm = s.bpm;
    if (! isPositiveAndBelow (s.scene, mr::kNumScenes) || r.scenes[(size_t) s.scene].entries.empty()) return;
    for (const auto& e : r.scenes[(size_t) s.scene].entries) for (auto& b : r.blocks) if (b.id == e.block) { b.enabled = e.enabled; b.mix = e.mix; b.levelDb = e.levelDb; if (e.values.size() == b.values.size()) b.values = e.values; }
    r.activeScene = s.scene;
}

Player::Player (RigProcessor& r) : rig_ (r)
{
    came_ = setlist::read (fileFor(), list_); list_.at = -1;      // after a start nothing of it plays yet: the first press takes the first song
    if (came_ == Came::fromBackup) said_ = "The set list was damaged. The last good one is back";
    if (came_ == Came::lost) said_ = "The set list could not be read. The damaged file is kept beside it";
    if (const auto v = JSON::parse (fileFor().getSiblingFile ("Set list pedals.json").loadFileAsString()); v.isObject()) { pedals_[0] = jlimit (-1, 127, (int) v.getProperty ("next", -1)); pedals_[1] = jlimit (-1, 127, (int) v.getProperty ("previous", -1)); }
    prepare();
}

void Player::save() { String error; if (! write (fileFor(), list_, error)) said_ = error; }

bool Player::change (const std::function<void (List&)>& fn)
{
    auto l = list_; fn (l); l.at = jlimit (-1, (int) l.songs.size() - 1, l.at); if (l == list_) return false;
    before_.push_back (list_); if (before_.size() > 100) before_.erase (before_.begin());
    list_ = std::move (l); ++revision_; save(); prepare(); return true;
}
void Player::undo()
{
    if (before_.empty()) return;
    const auto playing = now() != nullptr ? now()->source : String(); const int at = list_.at; list_ = std::move (before_.back()); before_.pop_back();
    // What sounds is not undone here: the mark stays with its song.
    list_.at = -1; for (int i = 0; i < (int) list_.songs.size(); ++i) if (at >= 0 && list_.songs[(size_t) i].source == playing && (list_.at < 0 || std::abs (i - at) < std::abs (list_.at - at))) list_.at = i;
    ++revision_; save(); prepare();
}

Player::Prepared Player::read (int index) const
{
    Prepared p; const auto* s = song (index); if (s == nullptr) return p;
    p.index = index; p.song = *s; const File f (File::isAbsolutePath (s->source) ? File (s->source) : File()); p.session = f.isDirectory(); const auto file = p.session ? f.getChildFile ("rig and drums.dat") : f;
    if (! file.existsAsFile()) { p.why = s->title + ": the " + (s->source.endsWithIgnoreCase (".mrig") ? "preset" : "file") + " is missing"; return p; }
    p.stamp = file.getLastModificationTime(); String text = p.session ? String() : file.loadFileAsString(); std::string why;
    if (p.session) { MemoryBlock m; if (file.loadFileAsData (m)) if (const auto xml = AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize())) text = ValueTree::fromXml (*xml)["rig"].toString(); }
    p.rig = rig_.readRig (text, why);
    if (! p.rig) { p.why = s->title + ": the " + (p.session ? "session" : "preset") + " cannot be read"; return p; }
    if (! p.session) p.rig->name = file.getFileNameWithoutExtension().toStdString();
    begin (*p.rig, *s);
    // It plays, but not as it was meant: said before the song and not in it.
    for (const auto& b : p.rig->blocks)
    {
        if (rig_.registry().find (b.effectId) == nullptr) { p.why = s->title + ": an effect is missing in this version"; break; }
        const auto r = String::fromUTF8 (b.resource.c_str()); if (File::isAbsolutePath (r) && ! File (r).existsAsFile()) { p.why = s->title + ": " + File (r).getFileName() + " is missing"; break; }
    }
    return p;
}
void Player::prepare() { prepared_ = read (list_.at + 1); }

bool Player::go (int index)
{
    const auto* s = song (index); if (s == nullptr) return false;
    // What was prepared counts only as long as neither the song nor its file has changed.
    const File f (s->source); const auto file = f.isDirectory() ? f.getChildFile ("rig and drums.dat") : f;
    if (prepared_.index != index || ! (prepared_.song == *s) || ! prepared_.rig || file.getLastModificationTime() != prepared_.stamp) prepared_ = read (index);
    if (! prepared_.rig) { said_ = prepared_.why + ". The old sound plays on"; const auto why = prepared_.why; prepare(); ++revision_; return false; }
    if (prepared_.why.isNotEmpty()) said_ = prepared_.why;
    if (prepared_.session)
    {
        // Drums and loops of the session come with it. The rig is laid in once more with its scene and tempo, but only if that is another one than was saved.
        // What belongs to the room stays: sockets, gain, gate, master level, and how the window looks.
        const auto desk = rig_.inputs(); const auto level = rig_.edit ([] (mr::Engine& e) { return e.globals(); }); const bool list = rig_.library, small = rig_.librarySmall, cab = rig_.withCab, calm = light::calm; const float size = rig_.zoom;
        String error; const bool all = rig_.bringSession (File (s->source), error); rig_.setInputs (desk); rig_.edit ([&] (mr::Engine& e) { e.setGlobals (level); }); rig_.library = list; rig_.librarySmall = small; rig_.withCab = cab; rig_.zoom = size; light::calm = calm;
        if (! all) said_ = s->title + ": " + error;
        if (s->bpm > 0.0 || s->scene >= 0) rig_.edit ([&] (mr::Engine& e) { if (s->scene >= 0 && ! e.state().scenes[(size_t) s->scene].entries.empty()) e.recallScene (s->scene); if (s->bpm > 0.0) e.setTempo (s->bpm); });
    }
    else { rig_.edit ([&] (mr::Engine& e) { e.load (std::move (*prepared_.rig), true); if (e.tempoOwner() == mr::TempoOwner::drums && ! e.takeTempo() && s->bpm > 0.0 && e.state().bpm != s->bpm) e.setTempo (s->bpm); }); rig_.learnMidi (0, 0); }      // the list was made for this: only a loop or a song keeps its tempo
    list_.at = index; ++revision_; save(); prepare(); return true;
}
bool Player::step (int by)
{
    if (list_.songs.empty()) { said_ = "The set list is empty"; return false; }
    const int to = list_.at + by; if (! isPositiveAndBelow (to, (int) list_.songs.size())) { said_ = by > 0 ? "This is the last song" : "This is the first song"; return false; }
    return go (to);
}

void Player::midi (const uint8* d, int n) noexcept
{
    if (n < 2) return; const int kind = d[0] & 0xf0;
    if (kind == 0xc0) { program_.store (d[1] & 127); return; }
    if (kind != 0xb0 || n < 3) return;
    const int cc = d[1] & 127; const bool down = d[2] >= 64, fresh = down && ! pressed_[(size_t) cc]; pressed_[(size_t) cc] = down; if (! fresh) return;     // once for each press
    if (learning_.load() >= 0) { heard_.store (cc); return; }
    if (cc == pedals_[0].load()) steps_.fetch_add (1); else if (cc == pedals_[1].load()) steps_.fetch_sub (1);
}
void Player::setPedal (Pedal p, int cc)
{
    auto& other = pedals_[1 - (size_t) p]; if (cc >= 0 && other.load() == cc) other = -1;
    pedals_[(size_t) p] = cc; auto* o = new DynamicObject(); o->setProperty ("next", pedals_[0].load()); o->setProperty ("previous", pedals_[1].load());
    const auto f = fileFor().getSiblingFile ("Set list pedals.json"); f.getParentDirectory().createDirectory(); f.replaceWithText (JSON::toString (var (o))); ++revision_;     // JUCE writes that beside the file and renames it
}
void Player::tick()
{
    if (learning_.load() >= 0) if (const int cc = heard_.exchange (-1); cc >= 0) { const auto p = (Pedal) learning_.exchange (-1); setPedal (p, cc); said_ = "CC " + String (cc) + (p == Pedal::next ? " now takes the next song" : " now takes the song before"); }
    if (const int p = program_.exchange (-1); p >= 0 && ! list_.songs.empty()) { if (! isPositiveAndBelow (p, (int) list_.songs.size())) said_ = "There is no song " + String (p + 1) + " in the set list"; else if (p != list_.at) go (p); }
    // Two quick presses are two songs further, and the one between is not loaded.
    if (const int by = steps_.exchange (0); by != 0 && ! list_.songs.empty()) { const int to = jlimit (0, (int) list_.songs.size() - 1, list_.at + by); if (to != list_.at) go (to); else step (by); }
}
String Player::said() { return std::exchange (said_, {}); }

std::shared_ptr<Player> playerFor (RigProcessor& r)
{
    static CriticalSection lock; static std::map<RigProcessor*, std::weak_ptr<Player>> all; const ScopedLock l (lock);
    for (auto i = all.begin(); i != all.end();) i = i->second.expired() ? all.erase (i) : std::next (i);
    auto& w = all[&r]; auto p = w.lock(); if (p == nullptr) w = p = std::make_shared<Player> (r); return p;
}
bool key (RigProcessor& r, const KeyPress& k)
{
    const bool on = k.isKeyCode (KeyPress::pageDownKey), back = k.isKeyCode (KeyPress::pageUpKey); if (! on && ! back) return false;
    const auto p = playerFor (r); if (p->list().songs.empty()) return false; if (on) p->next(); else p->previous(); return true;
}
}
