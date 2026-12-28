// The presets, in the column at the left where the effects are as well: the rig stays in sight
// and changes at once with every click. The first page says what there is: the ones kept with a
// star, those played last, one's own, then by sound, for bass, for the voice, and by artist. The
// basses open by the way they are played, an artist of several records by the record.
//
// A row says its name, shows its devices, and says below what it is for and the knob to turn first, which is
// the one that macro 1 holds. A search looks through the page that is open first and then everywhere,
// and through the effects too. The arrows beside the name stay within the page, also while the list is
// closed. A preset that was changed and not saved can be brought back.
#include "../PluginEditor.h"
#include "../Posters.h"
#include "../StarterRigs.h"
#include "../device/Face.h"
#include "ComparePanel.h"

#include <map>
#include <set>
#include <tuple>

using namespace juce;
using ui::text;

namespace
{
constexpr int kEdge = 12, kRow = 54, kHome = 36, kCover = 96, kEffect = 52, kField = 36, kLink = 36, kHeading = 36;

// The name a preset is kept under: a file name that every system accepts, short enough for a card.
String legal (const String& typed)
{
    String s; for (auto t = typed.getCharPointer(); ! t.isEmpty();) if (const auto c = t.getAndAdvance(); c >= ' ' && c != 127) s << String::charToString (c);
    s = File::createLegalFileName (s).trimCharactersAtStart (" .").substring (0, 60).trimCharactersAtEnd (" .");
    const auto stem = s.upToFirstOccurrenceOf (".", false, false).trimEnd(); const auto last = stem.getLastCharacter(); // Windows keeps a few names for itself
    const bool port = stem.length() == 4 && (stem.startsWithIgnoreCase ("com") || stem.startsWithIgnoreCase ("lpt")) && last >= '0' && last <= '9';
    return port || StringArray ({ "con", "prn", "aux", "nul" }).contains (stem, true) ? stem + "_" + s.substring (stem.length()) : s;
}

// A rig without its name: two that are equal here sound and behave the same.
std::string sound (mr::RigState r) { r.name.clear(); return mr::toJson (r); }
// The rig after one of its scenes has been recalled.
mr::RigState inScene (mr::RigState r, int scene)
{
    r.activeScene = scene;
    for (const auto& e : r.scenes[(size_t) jlimit (0, mr::kNumScenes - 1, scene)].entries) for (auto& b : r.blocks) if (b.id == e.block) { b.enabled = e.enabled; b.values = e.values; b.mix = e.mix; b.levelDb = e.levelDb; }
    return r;
}
// The same effects in the same places, wherever their knobs are.
bool alike (const mr::RigState& a, const mr::RigState& b) { return std::equal (a.blocks.begin(), a.blocks.end(), b.blocks.begin(), b.blocks.end(), [] (auto& x, auto& y) { return x.id == y.id && x.effectId == y.effectId && x.cell == y.cell; }); }

// What an effect is, in the words that people search for: its name alone may not say it.
String kind (const mr::EffectInfo& e)
{
    const auto f = theme::familyOf (e.id), id = String (e.id).fromFirstOccurrenceOf (".", false, false); String s = f + " " + text (e.category);
    const auto any = [&] (std::initializer_list<const char*> list) { for (auto* w : list) if (id.contains (w)) return true; return false; };
    if (f == "drive") s << " overdrive distortion";
    else if (f == "fuzz") s << " distortion";
    else if (f == "amp" || id == "capture") s << " amplifier";
    else if (f == "cab" && ! id.startsWith ("mic-")) s << " cabinet speaker";
    else if (f == "delay") s << " echo";
    else if (f == "vocal") s << " voice";
    else if (f == "dynamics") s << (any ({ "gate", "expander", "shutter", "decay-keeper" }) ? " noise gate" : any ({ "bow", "swell" }) ? " volume swell" : id.startsWith ("feedback") ? " feedback sustain" : " compressor compression");
    else if (s.endsWith ("EQ")) s << " equalizer equaliser";
    else if (id.startsWith ("env-")) s << " envelope auto wah";
    for (auto* w : { "chorus", "flanger", "phaser", "tremolo", "vibrato", "vibe", "rotary", "ring", "doubler", "detune", "limiter", "octave", "harmony", "hall", "room", "plate", "spring", "tape" }) if (id.contains (w)) s << " " << w;
    return s;
}
#if JUCE_WINDOWS
const char* const kBin = "recycle bin";
#else
const char* const kBin = "trash";
#endif

struct Item
{
    String group, name, about, chain;                           // chain: the effects that are on, by the names people look for
    String who, tags;                                           // the artist it was made after, if any; words to look for, each between blanks
    String album, ways, place, turn, turnOn; int track = 0;     // see StarterRigs.h; the knob to turn first, and what it belongs to
    bool both = false;                                          // an instrument and a microphone are needed
    bool keys = false;                                          // keys play a part of it as well
    Plays plays = Plays::guitar;
    std::vector<const mr::EffectInfo*> devices;                 // up to four that make the sound, in the order of the rig
    std::vector<SearchText> names;
    File file;                                                  // own presets only
    bool damaged = false;                                       // the file cannot be read
    bool changed = false;                                       // one of the app that the player has saved over
    mr::RigState rig;
    bool own() const { return file != File(); }
};

String called (const String& s) { return s.length() > 34 ? s.substring (0, 32).trimEnd() + "..." : s; }

// How a guitar sounds, by the words the presets carry.
struct Sound { const char* name; const char* sign; std::vector<const char*> words; };
const std::vector<Sound>& sounds()
{
    static const std::vector<Sound> all {
        { "Clean", "amp", { "clean" } }, { "Crunch", "overdrive", { "crunch", "breakup", "overdrive" } }, { "High gain", "distortion", { "high gain", "metal", "hard rock", "djent" } },
        { "Fuzz", "fuzz", { "fuzz" } }, { "Lead", "boost", { "lead", "solo" } }, { "Chorus and movement", "modulation", { "chorus", "tremolo", "vibrato", "phaser", "flanger", "vibe" } },
        { "Echo", "delay", { "delay", "echo" } }, { "Ambient", "reverb", { "ambient" } }, { "Shoegaze", "texture", { "shoegaze" } }, { "Acoustic", "simulator", { "acoustic" } } };
    return all;
}
// The ways into the basses.
struct Way { const char* name; const char* word; };
const Way kWays[] { { "Record now", "record" }, { "Finger", "finger" }, { "Slap", "slap" }, { "Pick", "pick" }, { "Drive", "drive" } };

// Other names for a page, as they are typed. The page itself then stands above what was found.
struct Named { const char* title; const char* page; const char* names; };
const Named kNamed[] {
    { "My Bloody Valentine", "artist:My Bloody Valentine", "mbv|m.b.v.|mybloodyvalentine|마블발|마이 블러디 발렌타인|마이 블러디 밸런타인|마이블러디 발렌타인|kevin shields|케빈 쉴즈|케빈 실즈|loveless|러브리스|マイブラ|マイ・ブラッディ・ヴァレンタイン" },
    { "Slowdive", "artist:Slowdive", "slow dive|슬로우다이브|슬로다이브|스로우다이브|スロウダイヴ" }, { "Radiohead", "artist:Radiohead", "radio head|라디오헤드" }, { "Mac DeMarco", "artist:Mac DeMarco", "맥 드마르코|맥 디마르코|드마르코" },
    { "King Krule", "artist:King Krule", "킹 크룰|아치 마샬|archy marshall" }, { "John Mayer", "artist:John Mayer", "존 메이어" }, { "Hyukoh", "artist:Hyukoh", "혁오|혁오밴드|밴드 혁오|오혁|oh hyuk|hyuk oh" },
    { "Men I Trust", "artist:Men I Trust", "멘 아이 트러스트|맨 아이 트러스트|맨아이트러스트|멘아이트러스트|men i trust|menitrust|mit" }, { "Parasol", "artist:Parasol", "파라솔|밴드 파라솔|지윤해" },
    { "Jimi Hendrix", "artist:Jimi Hendrix", "지미 헨드릭스|지미헨드릭스|헨드릭스|hendrix|jimi" }, { "Stevie Ray Vaughan", "artist:Stevie Ray Vaughan", "스티비 레이 본|스티비레이본|srv|stevie ray|vaughan" }, { "Nirvana", "artist:Nirvana", "너바나|커트 코베인|kurt cobain" }, { "The Strokes", "artist:The Strokes", "스트록스|스트로크스|더 스트록스|strokes" }, { "Arctic Monkeys", "artist:Arctic Monkeys", "악틱 몽키즈|악틱몽키즈|악틱 몽키스|악틱|알렉스 터너|alex turner" }, { "Silica Gel", "artist:Silica Gel", "실리카겔|실리카 겔|silicagel" },
    { "Japanese bands", "place:Japan", "japan|japanese|j-rock|제이락|일본|일본 록|일본 밴드|邦ロック" }, { "Korean bands", "place:Korea", "korea|korean|k-rock|k-indie|한국|한국 밴드|한국 인디|국내|국내 밴드" } };

void chevron (Graphics& g, Point<float> c, float side, Colour colour)
{
    Path p; p.startNewSubPath (c.x - 2.5f * side, c.y - 5.0f); p.lineTo (c.x + 2.5f * side, c.y); p.lineTo (c.x - 2.5f * side, c.y + 5.0f); g.setColour (colour); g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
}
void star (Graphics& g, Point<float> c, bool full, Colour colour)
{
    Path p; p.addStar (c, 5, 3.6f, 7.6f); p = p.createPathWithRoundedCorners (1.2f); g.setColour (colour); if (full) g.fillPath (p); else g.strokePath (p, PathStrokeType (1.4f));
}

// --- the rows ----------------------------------------------------------------------
// A way to another page, a heading, a preset, or an effect that a search has found as well.
struct Entry { enum class Type { link, heading, preset, effect } type = Type::preset; int item = -1; String title, page, sign, note; int count = 0; const EffectEntry* effect = nullptr; int gap = 0, y = 0, height = kRow; };

class Rows : public Component, public TooltipClient
{
public:
    using T = Entry::Type;
    std::vector<Item> items;
    std::vector<Entry> lines;
    std::vector<int> shown;                                     // the presets among the lines
    StringArray kept;                                           // keys of those with a star
    String loaded, nothing;                                     // key of the preset that is playing; what is said when no row is shown
    std::function<void (int)> onLoad, onDelete, onKeep, onAdd, onOriginal;
    std::function<void (const Entry&)> onOpen;
    std::function<void (const File&, const String& typed, const String& name)> onRename;

    static String key (const Item& i) { return i.own() ? i.file.getFullPathName() : i.group + "/" + i.name; }
    Rows()
    {
        name_.setFont (theme::bodyStrong()); name_.setIndents (8, 5); name_.setTitle ("New name");
        name_.onReturnKey = [this] { finish (true); }; name_.onEscapeKey = [this] { finish (false); }; name_.onFocusLost = [this] { if (! name_.hasKeyboardFocus (true)) finish (true); };
        addChildComponent (name_);
    }
    void show (std::vector<Entry> list)
    {
        finish (true); lines = std::move (list); shown.clear(); int y = 0;
        for (auto& l : lines) { y += l.gap; l.y = y; l.height = l.type == T::link ? kLink : l.type == T::heading ? kHeading : l.type == T::effect ? kEffect : kRow; y += l.height; if (l.type == T::preset) shown.push_back (l.item); }
        over_ = -1; repaint();
    }
    int  high() const { return lines.empty() ? 0 : lines.back().y + lines.back().height; }
    int  rowOf (const String& k) const { for (int i = 0; i < (int) lines.size(); ++i) if (const auto* it = item (i)) if (key (*it) == k) return i; return -1; }
    void forget() { items.clear(); lines.clear(); shown.clear(); over_ = renaming_ = -1; name_.setVisible (false); }
    const Item* item (int line) const { return isPositiveAndBelow (line, (int) lines.size()) && lines[(size_t) line].type == T::preset ? &items[(size_t) lines[(size_t) line].item] : nullptr; }

    void paint (Graphics& g) override
    {
        if (lines.empty()) { g.setFont (theme::body()); g.setColour (theme::dim); g.drawFittedText (nothing, getLocalBounds().withHeight (110).reduced (10, 8), Justification::centredTop, 5); return; }
        const auto clip = g.getClipBounds();
        for (int i = 0; i < (int) lines.size(); ++i)
        {
            const auto& l = lines[(size_t) i]; if (l.y + l.height < clip.getY()) continue; if (l.y > clip.getBottom()) break;
            const auto a = Rectangle<int> (0, l.y, getWidth(), l.height).toFloat(); const bool lit = i == over_;
            if (l.type == T::heading) { theme::write (g, l.title, a.withTrimmedTop (10.0f).withTrimmedLeft (10.0f), theme::strong (12.0f), theme::faint); continue; }
            if (l.type == T::link)
            {
                if (lit) theme::fill (g, a.reduced (0.0f, 1.0f), theme::fieldRadius, theme::field (false, down_ == i)); const auto mark = Rectangle<float> (22.0f, 22.0f).withCentre ({ a.getX() + 19.0f, a.getCentreY() });
                if (l.sign == "plus") { const auto c = mark.getCentre(); g.setColour (theme::ink); g.drawLine (c.x - 5.5f, c.y, c.x + 5.5f, c.y, 1.8f); g.drawLine (c.x, c.y - 5.5f, c.x, c.y + 5.5f, 1.8f); }
                else if (l.sign == "star") star (g, mark.getCentre(), true, theme::dim);
                else if (l.sign == "first") { Path p; const auto c = mark.getCentre(); p.addTriangle (c.x - 4.6f, c.y - 6.4f, c.x - 4.6f, c.y + 6.4f, c.x + 6.6f, c.y); g.setColour (theme::dim); g.fillPath (p.createPathWithRoundedCorners (1.6f)); }
                else if (l.sign == "clock") { g.setColour (theme::dim); g.drawEllipse (mark.reduced (3.5f), 1.7f); const auto c = mark.getCentre(); g.drawLine (c.x, c.y, c.x, c.y - 4.6f, 1.6f); g.drawLine (c.x, c.y, c.x + 3.4f, c.y + 1.8f, 1.6f); }
                else if (l.sign == "own") { g.setColour (theme::dim); const auto c = mark.getCentre(); g.drawEllipse (Rectangle<float> (7.0f, 7.0f).withCentre ({ c.x, c.y - 3.6f }), 1.7f); Path p; p.addCentredArc (c.x, c.y + 7.4f, 6.4f, 6.0f, 0.0f, -MathConstants<float>::halfPi, MathConstants<float>::halfPi, true); g.strokePath (p, PathStrokeType (1.7f, PathStrokeType::curved, PathStrokeType::rounded)); }
                else if (l.sign.isNotEmpty()) device::signOf (g, mark, l.sign.toStdString());
                chevron (g, { a.getRight() - 12.0f, a.getCentreY() }, 1.0f, theme::faint.withAlpha (0.8f)); if (l.sign != "plus") theme::write (g, String (l.count), a.withTrimmedRight (26.0f), theme::caption(), theme::faint, Justification::centredRight);
                auto t = a.withTrimmedLeft (l.sign.isNotEmpty() ? 42.0f : 10.0f).withTrimmedRight (58.0f); theme::write (g, l.title, t, theme::body(), theme::ink);
                if (l.note.isNotEmpty()) theme::write (g, l.note, t.withTrimmedLeft (GlyphArrangement::getStringWidth (theme::body(), l.title) + 8.0f), theme::caption(), theme::faint);
                continue;
            }
            if (l.type == T::effect)
            {
                if (lit) theme::fill (g, a.reduced (0.0f, 1.0f), theme::fieldRadius, theme::field (false, down_ == i)); device::miniature (g, a.withTrimmedLeft (6.0f).withWidth (38.0f).reduced (0.0f, 7.0f), l.effect->def->info);
                auto t = a.withTrimmedLeft (52.0f).withTrimmedRight (6.0f).reduced (0.0f, 7.0f); theme::write (g, fullName (l.effect->def->info), t.removeFromTop (20.0f), theme::body(), theme::ink); theme::write (g, l.effect->kind, t, theme::caption(), theme::faint); continue;
            }
            const auto& it = items[(size_t) l.item]; const bool here = key (it) == loaded, starred = kept.contains (key (it));
            if (here || lit) theme::fill (g, a.reduced (0.0f, 1.0f), theme::fieldRadius, here ? theme::onFill() : theme::field (false, down_ == i));
            // Above the name and the devices, below what it is for and the knob to turn first. Under the pointer what can be done with it takes the place of the devices.
            const float edge = a.getRight() - 8.0f; auto t = a.withTrimmedLeft (10.0f).withTrimmedRight (8.0f).reduced (0.0f, 7.0f); auto up = t.removeFromTop (20.0f); float end = edge;
            if (lit)
            {
                end = place (i, 3).getX() - 2.0f; star (g, place (i, 2).getCentre(), starred, place (i, 2).contains (mouse_) ? theme::ink : theme::dim); const auto p = place (i, 3).reduced (3.0f); const bool at = place (i, 3).contains (mouse_); theme::fill (g, p, 8.0f, theme::lifted.brighter (at ? 0.2f : 0.0f)); const auto c = p.getCentre(); g.setColour (at ? theme::ink : theme::dim); g.fillRoundedRectangle (c.x - 5.0f, c.y - 0.9f, 10.0f, 1.8f, 0.9f); g.fillRoundedRectangle (c.x - 0.9f, c.y - 5.0f, 1.8f, 10.0f, 0.9f);
            }
            else if (renaming_ != i)
            {
                // The name has the right of way: as many devices as there is room for behind it.
                if (starred) { star (g, { edge - 6.0f, up.getCentreY() }, true, theme::dim); end -= 18.0f; } const float free = end - up.getX() - GlyphArrangement::getStringWidth (theme::bodyStrong(), it.name) - 10.0f; const int n = jmin ((int) it.devices.size(), (int) (free / 25.0f)); end -= 25.0f * (float) n; for (int k = 0; k < n; ++k) sign (g, { end + 25.0f * (float) k + 3.0f, up.getY() - 1.0f, 21.0f, 21.0f }, *it.devices[it.devices.size() - (size_t) n + (size_t) k]);
            }
            if (renaming_ != i) { g.setColour (here ? theme::onText : theme::ink); g.setFont (theme::bodyStrong()); g.drawFittedText (it.name, up.withRight (end - 6.0f).toNearestInt(), Justification::centredLeft, 1, 0.85f); }
            if (lit && it.own()) { pill (g, place (i, 1), "Rename", false); pill (g, place (i, 0), "Delete", false); t.setRight (place (i, 0).getX() - 8.0f); }
            else if (it.turn.isNotEmpty())                      // a small dial and the knob it stands for
            {
                const float wide = jmin (0.36f * a.getWidth(), GlyphArrangement::getStringWidth (theme::caption(), it.turn) + 2.0f); const auto r = t.withLeft (edge - wide);
                theme::write (g, it.turn, r, theme::caption(), theme::ink); const Point<float> c (r.getX() - 10.0f, r.getCentreY() + 0.5f); g.setColour (theme::dim); g.drawEllipse (Rectangle<float> (9.0f, 9.0f).withCentre (c), 1.3f); g.drawLine (c.x, c.y, c.x + 2.6f, c.y - 2.6f, 1.3f); t.setRight (c.x - 10.0f);
            }
            theme::write (g, (it.both ? "With a microphone: " : "") + (l.title.isNotEmpty() ? l.title : it.about), t, theme::caption(), theme::dim);
        }
    }
    String getTooltip() override
    {
        if (! isPositiveAndBelow (over_, (int) lines.size())) return {}; if (lines[(size_t) over_].type == T::effect) return "Add behind the chosen effect";
        const auto* it = item (over_); return it == nullptr ? String() : place (over_, 2).contains (mouse_) ? String ("Keep in Favorites") : place (over_, 3).contains (mouse_) ? String ("Add it in a free row. What plays now stays as it is") : (it->both ? "Needs an instrument and a microphone\n" : it->keys ? "Keys play a part of it: MIDI, or the letters A to P\n" : "") + it->about + "\n" + it->chain + (it->turn.isEmpty() ? String() : "\nTurn first: " + it->turn + ", " + it->turnOn + " (macro 1)");
    }
    void mouseMove (const MouseEvent& e) override { mouse_ = e.position; const int now = at (e.position.y); if (now != over_ || now >= 0) { over_ = now; repaint(); } setMouseCursor (now >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); }
    void mouseExit (const MouseEvent&) override { over_ = -1; mouse_ = { -1.0f, -1.0f }; repaint(); }
    void mouseDown (const MouseEvent& e) override
    {
        mouse_ = e.position; down_ = e.mods.isPopupMenu() ? -1 : at (e.position.y); repaint(); const int i = at (e.position.y); if (! e.mods.isPopupMenu() || item (i) == nullptr) return;
        const int n = lines[(size_t) i].item; PopupMenu m; m.addItem (1, "Load"); m.addItem (2, "Add in a free row"); m.addItem (3, kept.contains (key (*item (i))) ? "Take out of Favorites" : "Keep in Favorites"); if (item (i)->own()) { m.addSeparator(); m.addItem (4, "Rename"); m.addItem (5, "Delete"); } if (item (i)->changed) { m.addSeparator(); m.addItem (6, "Back to the original"); }
        m.showMenuAsync (PopupMenu::Options(), [safe = SafePointer<Rows> (this), n, k = key (*item (i))] (int r) { if (safe == nullptr || r == 0 || n >= (int) safe->items.size() || key (safe->items[(size_t) n]) != k) return; if (r == 4) { for (int j = 0; j < (int) safe->lines.size(); ++j) if (safe->lines[(size_t) j].type == T::preset && safe->lines[(size_t) j].item == n) { safe->rename (j); return; } return; } (r == 1 ? safe->onLoad : r == 2 ? safe->onAdd : r == 5 ? safe->onDelete : r == 6 ? safe->onOriginal : safe->onKeep) (n); });
    }
    void mouseUp (const MouseEvent& e) override
    {
        const int i = std::exchange (down_, -1); repaint(); if (i < 0 || i != at (e.position.y)) return; if (lines[(size_t) i].type != T::preset) { const auto l = lines[(size_t) i]; onOpen (l); return; }
        const int n = lines[(size_t) i].item; const bool own = items[(size_t) n].own();
        finish (true); if (own && place (i, 0).contains (e.position)) { onDelete (n); return; } if (own && place (i, 1).contains (e.position)) { rename (i); return; } if (place (i, 2).contains (e.position)) { onKeep (n); return; } if (place (i, 3).contains (e.position)) { onAdd (n); return; }
        onLoad (n);
    }
    // The rows are read again while a name is being typed on one of them: it goes on afterwards.
    std::pair<File, String> typing() const { const auto* it = item (renaming_); return it != nullptr ? std::pair (it->file, name_.getText()) : std::pair<File, String>(); }
    void typeOn (const std::pair<File, String>& t) { if (t.first != File()) for (int i = 0; i < (int) lines.size(); ++i) if (const auto* it = item (i); it != nullptr && it->file == t.first) { rename (i); name_.setText (t.second, false); } }
    // Under the pointer: 2 the star and 3 the plus at the end of the first line, 0 Delete and 1 Rename at the end of the second one, for one's own.
    Rectangle<float> place (int i, int which) const { const float y = (float) lines[(size_t) i].y, r = (float) getWidth(); return which == 2 ? Rectangle<float> (r - 32.0f, y + 2.0f, 28.0f, 26.0f) : which == 3 ? Rectangle<float> (r - 62.0f, y + 2.0f, 28.0f, 26.0f) : Rectangle<float> (which == 1 ? r - 62.0f : r - 118.0f, y + 28.0f, which == 1 ? 56.0f : 52.0f, 22.0f); }

private:
    int at (float y) const { for (int i = 0; i < (int) lines.size(); ++i) if (const auto& l = lines[(size_t) i]; y >= (float) l.y && y < (float) (l.y + l.height)) return l.type == T::heading ? -1 : i; return -1; }
    void pill (Graphics& g, Rectangle<float> a, const String& s, bool bad) const { theme::fill (g, a, 9.0f, bad ? theme::alarm : theme::lifted.brighter (a.contains (mouse_) ? 0.2f : 0.0f)); theme::write (g, s, a, theme::caption(), bad ? Colours::white : theme::ink, Justification::centred); }
    void rename (int i) { renaming_ = i; name_.setBounds (2, lines[(size_t) i].y + 5, getWidth() - 6, 26); name_.setText (item (i)->name, false); name_.setVisible (true); name_.selectAll(); if (isShowing()) name_.grabKeyboardFocus(); repaint(); }
    void finish (bool ok)
    {
        const int i = std::exchange (renaming_, -1); if (item (i) == nullptr) return; const auto typed = name_.getText().trim(), s = legal (typed); const auto& it = *item (i); name_.setVisible (false); repaint();
        if (ok && s != it.name) MessageManager::callAsync ([safe = SafePointer<Rows> (this), file = it.file, typed, s] { if (safe != nullptr) safe->onRename (file, typed, s); });
    }
    TextEditor name_; Point<float> mouse_ { -1.0f, -1.0f }; int over_ = -1, down_ = -1, renaming_ = -1;
    // The devices are drawn once and then only copied: a page of them would cost more than the rest of the window.
    std::map<const mr::EffectInfo*, Image> signs_;
    void sign (Graphics& g, Rectangle<float> a, const mr::EffectInfo& e)
    {
        constexpr int k = 3; auto& im = signs_[&e]; if (im.isNull()) { im = Image (Image::ARGB, roundToInt (a.getWidth()) * k, roundToInt (a.getHeight()) * k, true); Graphics h (im); h.addTransform (AffineTransform::scale ((float) k)); device::miniature (h, a.withZeroOrigin(), e); }
        g.setOpacity (1.0f); g.setImageResamplingQuality (Graphics::highResamplingQuality); g.drawImage (im, a);
    }
};

// --- the column --------------------------------------------------------------------
class RigBrowser : public Panel, public KeyListener, private Timer
{
public:
    explicit RigBrowser (RigEditor& o) : owner_ (o)
    {
        for (auto* c : std::initializer_list<Component*> { &search_, &new_, &view_, &name_, &save_ }) addAndMakeVisible (c);
        view_.setViewedComponent (&cards_, false); view_.setScrollBarsShown (true, false); view_.setScrollBarThickness (6); view_.setWantsKeyboardFocus (false);
        for (auto* e : { &search_, &name_ }) { e->setFont (theme::body()); e->setIndents (0, 8); e->onEscapeKey = [this] { escape(); }; }
        search_.setTitle ("Search presets"); addChildComponent (clear_); search_.addKeyListener (this); search_.onTextChange = [this] { filter(); view_.setViewPosition (0, 0); resized(); repaint(); };
        cards_.onOpen = [this] (const Entry& l)
        {
            if (l.effect != nullptr) { owner_.add (l.effect->def->info.id); return; }
            if (l.page == "effects") { owner_.searchEffects (search_.getText()); return; } if (l.page == "init") { startEmpty(); return; }
            go (l.page, l.title);
        };
        cards_.onKeep = [this] (int i) { const auto k = Rows::key (cards_.items[(size_t) i]); if (cards_.kept.contains (k)) cards_.kept.removeString (k); else cards_.kept.add (k); remember(); const int y = view_.getViewPositionY(); filter(); view_.setViewPosition (0, y); };
        if (RigProcessor::libraryAtStart) { const auto l = StringArray::fromLines (memory().loadFileAsString()); cards_.kept.addTokens (l[0], "\t", ""); recent_.addTokens (l[1], "\t", ""); tried_.addTokens (l[2], "\t", ""); for (auto* s : { &cards_.kept, &recent_, &tried_ }) s->removeEmptyStrings(); }
        new_.setButtonText ("+ New"); new_.setTooltip ("Start with an empty rig or a template"); theme::role (new_, theme::Role::bare); new_.onClick = [this] { if (page_ != "new") go ("new", "New"); };
        name_.setTitle ("Preset name"); name_.onTextChange = [this] { asked_ = {}; checkName(); repaint(); }; name_.onReturnKey = [this] { save(); };
        save_.onClick = [this] { save (asked_.isNotEmpty() && asked_ == target()); };
        cards_.onLoad = [this] (int i) { play (i); if (owner_.isShowing()) owner_.grabKeyboardFocus(); };      // the keys of the scenes and of the drums work again
        cards_.onAdd = [this] (int i) { addBeside (i); if (owner_.isShowing()) owner_.grabKeyboardFocus(); };
        cards_.onDelete = [this] (int i) { remove (i); }; cards_.onOriginal = [this] (int i) { original (i); }; cards_.onRename = [this] (const File& f, const String& typed, const String& s) { rename (f, typed, s); };
        startTimer (40);                                        // also while the column is closed: what plays is watched
    }
    ~RigBrowser() override { stopTimer(); if (compared_ != 0) owner_.rig.edit ([] (mr::Engine& e) { e.endAudition(); }); search_.removeKeyListener (this); }

    void open() override { search_.setText ({}, false); reload(); follow (true); showName (present()); asked_ = {}; filter(); resized(); reveal(); }
    void search (const String& words) override { if (cards_.items.empty()) reload(); trail_.clear(); page_ = pageTitle_ = {}; search_.setText (words, false); filter(); resized(); view_.setViewPosition (0, 0); repaint(); if (search_.isShowing()) search_.grabKeyboardFocus(); }
    String words() override { return search_.getText().trim(); }
    int  finds (const String& words) override { if (cards_.items.empty()) reload(); const SearchQuery q (words); return q.empty() ? 0 : (int) std::count_if (cards_.items.begin(), cards_.items.end(), [&] (auto& i) { return q.score (i.names) > 0; }); }
    void page (const String& page, const String& title) override { if (cards_.items.empty()) reload(); trail_.clear(); page_ = pageTitle_ = {}; go (page, title); }
    void sync() override { if (! cards_.items.empty()) again(); }                    // a file was saved elsewhere
    void tick() override { if (compared_ != 0) return; const bool other = follow (false); if (home_.isEmpty() == (began_ && began_->number != number_)) { resized(); repaint(); } if (other) { reveal(); cards_.repaint(); if (name_.getText() == shown_) showName (present()); } }      // unless a new name is being typed

    // The arrows beside the name. They go through what the list shows, in a search through what it found within the page.
    // Where the list shows only ways in, and while it is closed, they stay on the page that is open; on the first page
    // they stay with the instrument of the preset that plays.
    std::vector<int> around() const
    {
        const bool searching = search_.getText().trim().isNotEmpty(); if (! cards_.shown.empty() && (isVisible() || searching || page_.isNotEmpty())) return searching && inside_ > 0 ? std::vector<int> (cards_.shown.begin(), cards_.shown.begin() + inside_) : cards_.shown;
        const Item* now = nullptr; for (const auto& i : cards_.items) if (Rows::key (i) == cards_.loaded) now = &i;
        std::vector<int> all, near; for (int i = 0; i < (int) cards_.items.size(); ++i) { all.push_back (i); const auto& it = cards_.items[(size_t) i]; if (page_.isNotEmpty() ? on (it, page_) : now != nullptr && ! now->own() && it.plays == now->plays) near.push_back (i); }
        return near.empty() ? all : near;
    }
    void step (int by) override
    {
        if (cards_.items.empty()) { reload(); filter(); } follow (cards_.loaded.isEmpty()); const auto list = around();
        const int n = (int) list.size(); if (n == 0) return; int at = -1; const auto& here = owner_.comparing() && offered_.isNotEmpty() ? offered_ : cards_.loaded; for (int i = 0; i < n; ++i) if (Rows::key (cards_.items[(size_t) list[(size_t) i]]) == here) at = i;
        if (at < 0) at = by > 0 ? -1 : 0;
        for (int k = 0; k < n; ++k) { at = (at + by + n) % n; if (const auto& it = cards_.items[(size_t) list[(size_t) at]]; ! it.damaged && (! it.own() || it.file.existsAsFile())) { play (list[(size_t) at]); return; } }      // a file that cannot be read is passed over
    }

    bool altered() override
    {
        if (compared_ != 0) return true; const auto now = owner_.rig.edit ([] (mr::Engine& e) { return e.revision(); }); if (now == asked2_) return altered_; asked2_ = now;
        const auto p = playing(); return altered_ = linked_.isNotEmpty() && ! untouched (p);
    }
    // The original is listened to for as long as the name is held. Letting go brings back the rig, its
    // effects and all that Undo and Redo know: Engine::audition().
    bool compare (bool on) override
    {
        if (! on)
        {
            if (std::exchange (compared_, 0) != 0) { owner_.rig.edit ([] (mr::Engine& e) { e.endAudition(); }); asked2_ = 0; owner_.refresh(); }
            return true;
        }
        if (compared_ != 0 || ! altered()) return false;
        for (const auto& i : cards_.items) if (Rows::key (i) == linked_ && ! i.damaged)
        {
            watch(); auto r = i.rig; r.name = owner_.state.name; r = inScene (std::move (r), playing().rig.activeScene);
            compared_ = owner_.rig.edit ([&] (mr::Engine& e) { e.audition (std::move (r)); return e.rigNumber(); }); return true;
        }
        return false;
    }

    void resized() override
    {
        auto a = getLocalBounds().reduced (kEdge); field_[0] = a.removeFromTop (kField); search_.setBounds (field_[0].withTrimmedLeft (34).withTrimmedRight (ClearKey::kRoom)); clear_.place (field_[0]); a.removeFromTop (theme::space::s);
        const bool searching = search_.getText().trim().isNotEmpty(); new_.setVisible (! searching); head_ = title_ = {};
        if (! searching) { auto line = a.removeFromTop (30); new_.setBounds (line.removeFromRight (64)); head_ = line; if (page_.isNotEmpty()) title_ = a.removeFromTop (coverHere() >= 0 && getHeight() > 460 ? kCover : 32); a.removeFromTop (theme::space::xs); }
        home_ = {}; if (began_ && began_->number != number_) { home_ = a.removeFromTop (kHome); a.removeFromTop (theme::space::xs); }
        auto low = a.removeFromBottom (kField); save_.setBounds (low.removeFromRight (78)); low.removeFromRight (theme::space::s); field_[1] = low; name_.setBounds (low.withTrimmedLeft (12).withTrimmedRight (6)); a.removeFromBottom (theme::space::m);
        view_.setBounds (a.withTrimmedRight (-6)); fit();
    }
    void paint (Graphics& g) override
    {
        theme::sheet (g, getLocalBounds().toFloat(), theme::panelRadius); for (const auto& f : field_) theme::fill (g, f.toFloat(), theme::fieldRadius, theme::field());
        const Point<float> c ((float) field_[0].getX() + 17.0f, (float) field_[0].getCentreY() - 1.0f); g.setColour (theme::faint); g.drawEllipse (Rectangle<float> (10.5f, 10.5f).withCentre (c), 1.6f); g.drawLine (c.x + 4.0f, c.y + 4.0f, c.x + 7.8f, c.y + 7.8f, 1.8f);
        if (! head_.isEmpty() && page_.isEmpty()) theme::write (g, String ((int) cards_.items.size()) + " presets", head_.toFloat().withTrimmedLeft (10.0f), theme::caption(), theme::faint);
        else if (! head_.isEmpty()) { auto h = head_.toFloat(); chevron (g, { h.getX() + 6.0f, h.getCentreY() }, -1.0f, theme::accent); theme::write (g, trail_.empty() || trail_.back().title.isEmpty() ? String ("Presets") : trail_.back().title, h.withTrimmedLeft (18.0f), theme::body(), theme::accent.withAlpha (backLit_ ? 0.75f : 1.0f)); 
            if (title_.getHeight() < kCover) { g.setColour (theme::ink); g.setFont (theme::title()); g.drawFittedText (pageTitle_, title_.withTrimmedLeft (2), Justification::centredLeft, 1, 0.8f); }
            else
            {
                // A kind of sound has a cover, as a record has.
                auto t = title_.toFloat(); const auto at = brand::posterIn (coverHere(), t.withWidth (kCover)); brand::drawCover (g, coverHere(), at.withX (t.getX() + 2.0f)); t.removeFromLeft (at.getWidth() + 16.0f); const auto lines = theme::wrap (pageTitle_, theme::title(), t.getWidth()); const float h = 28.0f * (float) jmin (2, (int) lines.size()); t = t.withSizeKeepingCentre (t.getWidth(), h + 20.0f); g.setColour (theme::ink); g.setFont (theme::title()); g.drawFittedText (pageTitle_, t.removeFromTop (h).toNearestInt(), Justification::centredLeft, 2, 0.8f); theme::write (g, String ((int) cards_.shown.size() > 0 ? (int) cards_.shown.size() : count (page_)) + " presets", t, theme::caption(), theme::dim);
            }
        }
        if (! home_.isEmpty() && began_)
        {
            // The way back to the sound that played before one began to try others.
            const auto a = home_.toFloat(); theme::fill (g, a, theme::fieldRadius, theme::field (homeLit_)); const Point<float> m (a.getX() + 20.0f, a.getCentreY()); Path p; p.startNewSubPath (m.x + 5.0f, m.y + 4.5f); p.lineTo (m.x + 1.0f, m.y + 4.5f); p.addCentredArc (m.x + 0.5f, m.y + 0.5f, 4.0f, 4.0f, 0.0f, MathConstants<float>::pi, MathConstants<float>::twoPi); p.lineTo (m.x + 5.0f, m.y - 3.5f); p = {}; p.startNewSubPath (m.x - 5.0f, m.y - 1.5f); p.lineTo (m.x + 2.0f, m.y - 1.5f); p.cubicTo (m.x + 7.0f, m.y - 1.5f, m.x + 7.0f, m.y + 5.0f, m.x + 2.0f, m.y + 5.0f); p.lineTo (m.x - 2.0f, m.y + 5.0f); p.startNewSubPath (m.x - 2.0f, m.y - 4.7f); p.lineTo (m.x - 5.2f, m.y - 1.5f); p.lineTo (m.x - 2.0f, m.y + 1.7f);
            g.setColour (theme::ink); g.strokePath (p, PathStrokeType (1.7f, PathStrokeType::curved, PathStrokeType::rounded)); g.setFont (theme::body()); g.drawFittedText ("Back to " + began_->name, a.withTrimmedLeft (38.0f).withTrimmedRight (10.0f).toNearestInt(), Justification::centredLeft, 1, 0.85f);
        }
        if (search_.isEmpty()) theme::write (g, "Search presets", field_[0].toFloat().withTrimmedLeft (35.0f), theme::body(), theme::faint); if (name_.isEmpty()) theme::write (g, "Name", field_[1].toFloat().withTrimmedLeft (13.0f), theme::body(), theme::faint);
    }

    void mouseMove (const MouseEvent& e) override { const bool lit = page_.isNotEmpty() && head_.contains (e.getPosition()), home = home_.contains (e.getPosition()); if (lit != backLit_ || home != homeLit_) { backLit_ = lit; homeLit_ = home; repaint(); } setMouseCursor (lit || home ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor); }
    void mouseExit (const MouseEvent&) override { if (backLit_ || homeLit_) { backLit_ = homeLit_ = false; repaint(); } }
    void mouseUp (const MouseEvent& e) override { if (home_.contains (e.getPosition()) && home_.contains (e.getMouseDownPosition())) { goHome(); return; } if (page_.isNotEmpty() && head_.contains (e.getPosition()) && head_.contains (e.getMouseDownPosition())) back(); }

private:
    // Up and down in the search try one preset after the other, Return takes the first one found, Escape goes back.
    bool keyPressed (const KeyPress& k, Component*) override
    {
        if (k == KeyPress::upKey || k == KeyPress::downKey) { step (k == KeyPress::downKey ? 1 : -1); return true; }
        if (k == KeyPress (KeyPress::returnKey, ModifierKeys::shiftModifier, 0)) { if (search_.getText().trim().isNotEmpty() && ! cards_.shown.empty()) addBeside (cards_.shown[0]); return true; }
        if (k == KeyPress::returnKey) { if (search_.getText().trim().isNotEmpty() && ! cards_.shown.empty() && cards_.rowOf (cards_.loaded) < 0) play (cards_.shown[0]); if (owner_.plays() && owner_.isShowing()) owner_.grabKeyboardFocus(); return true; }      // the letters are keys now
        if (search_.isEmpty() && k.getModifiers().isCommandDown() && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z')) { owner_.undo (k.getModifiers().isShiftDown()); return true; }
        return false;
    }
    using Component::keyPressed;
    void escape()
    {
        if (search_.getText().isNotEmpty()) { search_.setText ({}, false); filter(); resized(); reveal(); repaint(); } else if (page_.isNotEmpty()) back(); else owner_.showPresets (false);
    }
    // ---- covers
    int coverHere() const { if (page_ == "first") return brand::coverOf ("First sounds"); if (page_.startsWith ("sound:")) return brand::coverOf (page_.substring (6)); if (page_.startsWith ("plays:")) return brand::coverOf (StringArray { "Guitar", "Bass", "Voice", "Keys" }[page_.substring (6).getIntValue()]); if (page_ == "basses" || page_.startsWith ("way:")) return brand::coverOf ("Bass"); return -1; }
    int coverFor (const Item& i) const
    {
        if (i.plays == Plays::bass) return brand::coverOf ("Bass"); if (i.plays == Plays::voice) return brand::coverOf ("Voice"); if (i.plays == Plays::keys) return brand::coverOf ("Keys"); if (i.who == "My Bloody Valentine" || i.who == "Slowdive" || i.group == "Shoegaze") return brand::coverOf ("Shoegaze");
        for (const auto& s : sounds()) if (i.group.containsIgnoreCase (s.name)) return brand::coverOf (s.name); for (const auto& s : sounds()) for (const auto* w : s.words) if (i.tags.containsIgnoreCase (String (" ") + w + " ")) return brand::coverOf (s.name);
        // One's own say nothing about it: what stands in the rig does.
        const auto has = [&] (const char* f) { return std::any_of (i.devices.begin(), i.devices.end(), [f] (auto* d) { return theme::familyOf (d->id) == f; }); }; return brand::coverOf (has ("fuzz") ? "Fuzz" : has ("drive") ? "Crunch" : has ("reverb") && has ("delay") ? "Ambient" : has ("delay") ? "Echo" : "Clean");
    }
    int cover() override { if (cards_.items.empty()) { reload(); filter(); follow (true); } if (coverOf_ != cards_.loaded) { coverOf_ = cards_.loaded; cover_ = -1; for (const auto& i : cards_.items) if (Rows::key (i) == cards_.loaded) cover_ = coverFor (i); } return cover_; }
    String coverOf_ { "?" }; int cover_ = -1;
    // ---- pages
    void go (const String& page, const String& title) { trail_.push_back ({ page_, pageTitle_, view_.getViewPositionY() }); page_ = page; pageTitle_ = title; search_.setText ({}, false); filter(); resized(); view_.setViewPosition (0, 0); reveal(); repaint(); }
    void back() { if (trail_.empty()) return; const auto t = trail_.back(); trail_.pop_back(); page_ = t.page; pageTitle_ = t.title; backLit_ = false; filter(); resized(); view_.setViewPosition (0, t.y); repaint(); }
    static File memory() { return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile (brand::file).getChildFile ("Preset list.txt"); }
    void remember() const { if (RigProcessor::libraryAtStart && memory().getParentDirectory().createDirectory().wasOk()) memory().replaceWithText (cards_.kept.joinIntoString ("\t") + "\n" + recent_.joinIntoString ("\t") + "\n" + tried_.joinIntoString ("\t") + "\n"); }
    bool on (const Item& i, const String& page) const
    {
        const auto what = page.upToFirstOccurrenceOf (":", false, false), which = page.fromFirstOccurrenceOf (":", false, false);
        const bool plain = i.group == "Templates"; if (what == "new") return plain; if (plain && what != "kept" && what != "recent") return false;       // boards to start from are no presets
        if (what == "all") return true; if (what == "own") return i.own(); if (what == "kept") return cards_.kept.contains (Rows::key (i)); if (what == "recent") return recent_.contains (Rows::key (i)) || tried_.contains (Rows::key (i)); if (what == "first") return firstSounds().contains (Rows::key (i)); if (what == "artists") return i.who.isNotEmpty();
        // The sound that was approved, and with it the others of its kind.
        if (what == "artist") return i.who == which || (which == "My Bloody Valentine" && i.group == "Shoegaze");
        if (what == "album") return i.album.isNotEmpty() && i.who + "/" + i.album == which; if (what == "loose") return i.who == which && i.album.isEmpty(); if (what == "songs") return i.who == which; if (what == "place") return i.place == which;
        if (what == "way") return i.plays == Plays::bass && (" " + i.ways + " ").contains (" " + which + " "); if (what == "basses") return i.plays == Plays::bass && ! i.own();
        if (what == "group") return i.group == which; if (what == "plays") return ((int) i.plays == which.getIntValue() || (i.keys && which.getIntValue() == (int) Plays::keys)) && ! i.own();
        if (what == "sound" && i.plays == Plays::guitar) for (const auto& s : sounds()) if (which == s.name) { if (i.group.containsIgnoreCase (s.name)) return true; for (const auto* w : s.words) if (i.tags.containsIgnoreCase (String (" ") + w + " ")) return true; }
        return false;
    }
    int count (const String& page) const { return (int) std::count_if (cards_.items.begin(), cards_.items.end(), [&] (auto& i) { return on (i, page); }); }
    std::vector<Entry> content() const
    {
        using T = Entry::Type; std::vector<Entry> l; const auto& all = cards_.items;
        const auto link = [&] (const String& title, const String& page, const String& sign, int n, int gap = 0) { Entry x; x.type = T::link; x.title = title; x.page = page; x.sign = sign; x.count = n; x.gap = gap; l.push_back (x); };
        const auto heading = [&] (const String& t) { Entry x; x.type = T::heading; x.title = t; l.push_back (x); }; const auto preset = [&] (int i, const String& about = {}) { Entry x; x.item = i; x.title = about; l.push_back (x); };
        const auto byKey = [&] (const StringArray& keys) { for (const auto& k : keys) for (int i = 0; i < (int) all.size(); ++i) if (Rows::key (all[(size_t) i]) == k) preset (i); };
        const auto artists = [&] { StringArray a; for (const auto& i : all) if (i.who.isNotEmpty()) a.addIfNotAlreadyThere (i.who); a.sortNatural(); return a; };
        if (page_ == "new")
        {
            link ("Init: nothing but a cable", "init", "plus", 0);
            for (const auto& [p, title] : { std::pair (Plays::guitar, "Guitar"), std::pair (Plays::bass, "Bass"), std::pair (Plays::voice, "Voice"), std::pair (Plays::keys, "Keys") }) { heading (title); for (int i = 0; i < (int) all.size(); ++i) if (on (all[(size_t) i], page_) && all[(size_t) i].plays == p) preset (i); }
        }
        else if (page_ == "kept") byKey (cards_.kept); else if (page_ == "first") byKey (firstSounds());
        else if (page_ == "recent") { byKey (recent_); StringArray only; for (const auto& k : tried_) if (! recent_.contains (k)) only.add (k); if (! only.isEmpty()) { heading (recent_.isEmpty() ? "Tried" : "Only tried"); byKey (only); } }
        else if (page_ == "artists") { for (const auto& a : artists()) link (a, "artist:" + a, {}, count ("artist:" + a)); }
        // The basses, by the way they are played. More: all of them, as the groups they came in.
        else if (page_ == kBasses) { for (const auto& w : kWays) link (w.name, String ("way:") + w.word, {}, count (String ("way:") + w.word)); link ("More", "basses", {}, count ("basses"), 12); }
        else if (page_.startsWith ("artist:") && recordsOf (page_.substring (7)) > 1)
        {
            const auto who = page_.substring (7); for (const auto& a : albums()) if (who == a.artist) { const auto page = "album:" + who + "/" + text (a.title); if (const int n = count (page); n > 0) { link (text (a.title), page, {}, n); l.back().note = String (a.year); } }
            if (const int n = count ("loose:" + who); n > 0) link ("Beyond the albums", "loose:" + who, {}, n); link ("All songs", "songs:" + who, {}, count ("songs:" + who), 12);
        }
        else if (page_.isNotEmpty())
        {
            // Under the name of the group they came in, or of the artist, when a page holds several.
            const bool byArtist = page_.startsWith ("place:") || page_ == "group:More artists" || page_ == "group:Famous Bass", byAlbum = page_.startsWith ("songs:"), ofBass = page_ == "basses" || page_.startsWith ("way:"); std::vector<std::pair<String, std::vector<int>>> parts;
            for (int i = 0; i < (int) all.size(); ++i) if (on (all[(size_t) i], page_)) { const auto h = byArtist ? all[(size_t) i].who : byAlbum ? all[(size_t) i].album : all[(size_t) i].group; auto at = std::find_if (parts.begin(), parts.end(), [&] (auto& p) { return p.first == h; }); if (at == parts.end()) at = parts.insert (parts.end(), { h, {} }); at->second.push_back (i); }
            if (byAlbum || page_.startsWith ("album:")) for (auto& [h, list] : parts) std::stable_sort (list.begin(), list.end(), [&] (int a, int b) { return all[(size_t) a].track < all[(size_t) b].track; });
            if (byAlbum) { const auto year = [] (const String& t) { int n = 0; for (const auto& a : albums()) if (t == text (a.title)) return n; else ++n; return 1000; }; std::stable_sort (parts.begin(), parts.end(), [&] (auto& a, auto& b) { return year (a.first) < year (b.first); }); }
            if (ofBass) std::stable_partition (parts.begin(), parts.end(), [] (auto& x) { return x.first.startsWith ("Bass"); });      // the plain ones before the players and the songs
            // What the heading, the page or the name says already is not said again.
            const auto use = [&] (int i, const String& h)
            {
                const auto& it = all[(size_t) i]; const auto rest = [&] { const auto r = it.about.fromFirstOccurrenceOf (": ", false, false); return r.substring (0, 1).toUpperCase() + r.substring (1); }; if (byArtist && h.isNotEmpty()) return rest();
                if (it.album.isNotEmpty() && (byAlbum || page_.startsWith ("album:")) && it.about.substring (0, 4).containsOnly ("0123456789")) return rest();
                if (ofBass && it.about.startsWith ("Bass: ")) return (it.who.isNotEmpty() ? it.who + ": " : String()) + it.about.substring (6); if (ofBass && it.who.isNotEmpty() && ! it.about.contains (it.who) && it.album.isNotEmpty()) return it.who + ", " + it.about; return String();
            };
            for (const auto& [h, list] : parts) { if (parts.size() > 1 && h.isNotEmpty()) heading (h == "Bass" ? String ("Basics") : h == "Famous Bass" ? String ("Famous players") : h == "Vocal" ? String ("Voice alone") : h == "Instrument + Vocal" ? String ("Voice and instrument") : h == "J-rock" ? String ("Japanese bands") : page_ == "artist:My Bloody Valentine" ? String (h == "Shoegaze" ? "More walls of sound" : "After Kevin Shields") : ofBass ? h.replace ("Bass ", "") : h); else if (byAlbum && parts.size() > 1) heading ("Beyond the albums"); for (const int i : list) preset (i, use (i, h)); }
        }
        else
        {
            link ("First sounds", "first", "first", firstSounds().size()); link ("Favorites", "kept", "star", count ("kept")); link ("Recently played", "recent", "clock", count ("recent")); link ("My presets", "own", "own", count ("own"));
            const auto guitar = [&] { heading ("Guitar"); for (const auto& s : sounds()) if (const int n = count (String ("sound:") + s.name); n > 0) link (s.name, String ("sound:") + s.name, s.sign, n); };
            // Their pages have the groups as headings. What is plugged in comes first.
            const auto others = [&]
            {
                heading ("Bass, voice, keys"); for (const auto& [p, title, sign] : { std::tuple (Plays::bass, "Bass", "cab"), std::tuple (Plays::voice, "Voice", "vocal"), std::tuple (Plays::keys, "Keys", "instrument") }) { const auto page = "plays:" + String ((int) p); if (const int n = count (page); n > 0) link (title, page, sign, n); }
            };
            const auto in = owner_.rig.inputs(); const bool first = (in.kind == mr::SourceKind::bass && in.instrument >= 0) || (in.instrument < 0 && in.mic >= 0); if (first) others(); guitar(); if (! first) others();
            heading ("Artists and songs"); const auto names = artists(); std::vector<std::pair<int, String>> most; for (const auto& a : names) if (const int n = count ("artist:" + a); n >= 20 || a == "My Bloody Valentine") most.push_back ({ a == "Slowdive" ? -2000 : a == "My Bloody Valentine" ? -1000 : -n, a }); std::stable_sort (most.begin(), most.end(), [] (auto& a, auto& b) { return a.first < b.first; });
            for (const auto& [n, a] : most) link (a, "artist:" + a, {}, count ("artist:" + a)); for (const auto& [title, page] : { std::pair ("Japanese bands", "place:Japan"), std::pair ("Korean bands", "place:Korea"), std::pair ("More bands", "group:More artists") }) if (const int n = count (page); n > 0) link (title, page, {}, n);
            link ("All artists", "artists", {}, names.size()); link ("All presets", "all", {}, count ("all"), 12);
        }
        return l;
    }
    // Ten to begin with, for what is plugged in: for a guitar one of each kind, otherwise the plain ones of their group.
    StringArray firstSounds() const
    {
        const auto in = owner_.rig.inputs(); const auto want = in.kind == mr::SourceKind::bass && in.instrument >= 0 ? Plays::bass : in.instrument < 0 && in.mic >= 0 ? Plays::voice : Plays::guitar; StringArray keys; if (in.kind == mr::SourceKind::line && in.instrument < 0) return firstKeys();
        if (want == Plays::guitar) { for (const char* n : { "Clear Morning", "Old Wooden Box", "Front Row", "Heavy Steps", "Long Cry", "Cotton Fuzz", "Glass Chorus", "Flickering Light", "Late Alley", "Stardust" }) for (const auto& i : cards_.items) if (! i.own() && i.name == n) keys.add (Rows::key (i)); }
        else for (const auto& i : cards_.items) if (! i.own() && i.plays == want && i.who.isEmpty() && (i.group == "Bass" || i.group == "Vocal") && keys.size() < 10) keys.add (Rows::key (i)); return keys;
    }
    StringArray firstKeys() const { StringArray keys; for (const char* n : { "Soft Tines, Slow Pan", "Strings Behind the Song", "Three-Voice Floor Bass", "Long Glide Lead", "Bells Far Apart", "Organ With Eight Wobbles", "Choir Between Two Vowels", "Felt Keys With Breath", "Glass Cloud Overhead", "Groove From One Key" }) for (const auto& i : cards_.items) if (! i.own() && i.name == n) keys.add (Rows::key (i)); return keys; }
    // How many records of an artist have presets here.
    int recordsOf (const String& who) const { return (int) std::count_if (albums().begin(), albums().end(), [&] (auto& a) { return who == a.artist && count ("album:" + who + "/" + text (a.title)) > 0; }); }
    void startEmpty()
    {
        mr::RigState r; r.name = "Empty"; r.rows[0].source = mr::RowSource::guitarStereo; r.rows[0].sink = mr::RowSink::main;
        const auto before = playing(); owner_.rig.edit ([&] (mr::Engine& e) { if (e.tempoOwner() != mr::TempoOwner::rig) r.bpm = e.state().bpm; e.load (std::move (r), true); }); keep (before); took ({}); loaded(); cards_.repaint();
    }
    void reveal()
    {
        const int row = cards_.rowOf (cards_.loaded); if (row < 0) return; const int y = cards_.lines[(size_t) row].y, top = view_.getViewPositionY(), room = view_.getViewHeight();
        if (y < top || y + kRow > top + room) view_.setViewPosition (0, jmax (0, y - room / 3));
    }
    void fit() { cards_.setSize (jmax (1, view_.getWidth() - 10), jmax (view_.getHeight(), cards_.high())); }

    // ---- contents
    Item make (mr::RigState rig, const String& group, const String& name, const String& about, const String& tags = {}, const StarterRig* facts = nullptr)
    {
        Item it; it.group = group; it.name = name; it.about = about; it.rig = std::move (rig); it.tags = " " + tags + " "; it.names = { SearchText (name), SearchText (group), SearchText (tags), SearchText (about) }; describe (it, facts); return it;
    }
    // What follows from the rig itself.
    void describe (Item& it, const StarterRig* facts = nullptr, bool again = false)
    {
        it.names.resize (4); it.devices.clear(); it.turn = it.turnOn = {}; const auto source = [&] (std::initializer_list<mr::RowSource> list) { for (const auto& r : it.rig.rows) for (const auto s : list) if (r.source == s) return true; return false; };
        const bool strings = source ({ mr::RowSource::guitarStereo, mr::RowSource::guitarLeft, mr::RowSource::guitarRight }), mic = source ({ mr::RowSource::mic }); it.both = strings && mic; it.keys = (strings || mic) && std::any_of (it.rig.blocks.begin(), it.rig.blocks.end(), [&] (auto& b) { const auto* d = owner_.def (b.effectId); return d != nullptr && d->info.instrument; });
        if (facts != nullptr) { it.who = text (facts->artist); it.album = text (facts->album); it.ways = text (facts->ways); it.place = text (facts->place); it.track = facts->track; it.plays = facts->plays; }
        // One's own do not say it: an instrument that nothing is plugged in for, or the microphone alone, can be seen.
        else if (! strings && ! again) it.plays = mic ? Plays::voice : std::any_of (it.rig.blocks.begin(), it.rig.blocks.end(), [&] (auto& b) { const auto* d = owner_.def (b.effectId); return d != nullptr && d->info.instrument; }) ? Plays::keys : Plays::guitar;
        StringArray chain;
        std::vector<const mr::BlockState*> order; for (const auto& b : it.rig.blocks) order.push_back (&b);
        std::sort (order.begin(), order.end(), [] (auto* a, auto* b) { return a->cell.row * 100 + a->cell.column < b->cell.row * 100 + b->cell.column; });
        for (const auto* b : order)
        {
            const auto* d = owner_.def (b->effectId); if (d == nullptr) continue;
            const auto n = ::nameOf (d->info); it.names.push_back (SearchText (n.maker + " " + n.model + " " + text (d->info.name) + " " + text (d->info.reference) + " " + kind (d->info))); if (b->enabled) chain.add (n.model);
        }
        // The four that make the sound: the amp and what drives it before everything else, then in the order of the rig.
        const auto weight = [] (const std::string& id) { const auto f = theme::familyOf (id); return f == "amp" ? 0 : f == "synth" || f == "fuzz" || f == "drive" || f == "vocal" ? 1 : f == "reverb" || f == "delay" || f == "texture" || f == "grain" ? 2 : f == "modulation" || f == "pitch" ? 3 : f == "cab" || f == "utility" ? 9 : 4; };
        std::vector<std::pair<int, const mr::BlockState*>> best; for (const auto* b : order) if (b->enabled && owner_.def (b->effectId) != nullptr && weight (b->effectId) < 9) best.push_back ({ weight (b->effectId), b }); std::stable_sort (best.begin(), best.end(), [] (auto& x, auto& y) { return x.first < y.first; }); if (best.size() > 4) best.resize (4);
        for (const auto* b : order) if (std::any_of (best.begin(), best.end(), [b] (auto& x) { return x.second == b; })) it.devices.push_back (&owner_.def (b->effectId)->info);
        for (const auto& b : it.rig.bindings) if (b.source == mr::Binding::Source::macro && b.sourceIndex == 0 && b.target == mr::Binding::Target::parameter && it.turn.isEmpty())
            for (const auto* k : order) if (const auto* d = k->id == b.block ? owner_.def (k->effectId) : nullptr; d != nullptr && isPositiveAndBelow (b.param, (int) d->info.params.size())) { it.turn = k->effectId == "utility.volume" ? String ("Second part") : text (d->info.params[(size_t) b.param].name); /* a path that a volume opens */ it.turnOn = ::nameOf (d->info).model; }
        it.chain = chain.joinIntoString (", ");
    }
    void reload()
    {
        if (starters_.empty()) for (auto& s : starterRigs (owner_.rig.registry())) starters_.push_back (make (s.rig, text (s.group), text (s.name), text (s.description), text (s.tags), &s));
        cards_.forget(); cards_.items = starters_; std::map<String, File> over; for (auto& f : RigProcessor::builtInFolder().findChildFiles (File::findFiles, false, "*.mrig")) over[f.getFileName()] = f;
        if (! over.empty()) for (auto& it : cards_.items) if (const auto f = over.find (RigProcessor::builtInFile (it.group, it.name).getFileName()); f != over.end()) { std::string why; if (auto r = owner_.rig.readRig (f->second.loadFileAsString(), why)) { it.rig = std::move (*r); it.changed = true; describe (it, nullptr, true); it.about = "Changed. " + it.about; } }
        auto files = RigProcessor::presetFolder().findChildFiles (File::findFiles, false, "*.mrig"); files.sort();
        for (auto& f : files)
        {
            std::string why; auto rig = owner_.rig.readRig (f.loadFileAsString(), why); const auto t = f.getLastModificationTime(); const int n = rig ? (int) rig->blocks.size() : 0; const bool damaged = ! rig.has_value();
            const auto day = String (t.getDayOfMonth()) + " " + t.getMonthName (true) + (t.getYear() == Time::getCurrentTime().getYear() ? String() : " " + String (t.getYear()));
            auto it = make (rig ? std::move (*rig) : mr::RigState(), kMine, f.getFileNameWithoutExtension(), damaged ? String ("Cannot be read") : "Yours, " + String (n) + (n == 1 ? " effect, " : " effects, ") + day); it.file = f; it.damaged = damaged; cards_.items.push_back (std::move (it));
        }
    }
    // A search goes through the page that is open, then through everything else, then the effects. When the words are the
    // name of a page, the way there stands first. Without a word the page from before is back.
    std::vector<Entry> pagesNamed (const SearchQuery& q) const
    {
        std::vector<Entry> r; const auto add = [&] (const char* title, const String& page, const String& sign) { if (page == page_ || std::any_of (r.begin(), r.end(), [&] (auto& e) { return e.page == page; })) return; Entry x; x.type = Entry::Type::link; x.title = title; x.page = page; x.sign = sign; x.count = count (page); if (x.count > 0) r.push_back (x); };
        for (const auto& n : kNamed) { bool is = SearchText (n.title).find (q.whole) == 3; for (const auto& w : StringArray::fromTokens (String::fromUTF8 (n.names), "|", "")) is = is || SearchText::compact (w) == q.whole; if (is) add (n.title, n.page, {}); }
        for (const auto& s : sounds()) if (SearchText::compact (s.name) == q.whole) add (s.name, String ("sound:") + s.name, s.sign);
        if (q.whole == "bass") add ("Bass", kBasses, "cab"); for (const auto& w : kWays) if (SearchText::compact (w.name) == q.whole || (page_ == kBasses && q.whole == w.word)) add (w.name, String ("way:") + w.word, {});
        return r;
    }
    void filter()
    {
        const SearchQuery q (search_.getText()); std::vector<Entry> list; inside_ = 0;
        if (q.empty()) list = content();
        else
        {
            using T = Entry::Type; std::vector<std::pair<int, int>> hits; for (int i = 0; i < (int) cards_.items.size(); ++i) if (const int s = q.score (cards_.items[(size_t) i].names); s > 0) hits.push_back ({ s, i });
            std::stable_sort (hits.begin(), hits.end(), [] (auto& a, auto& b) { return a.first / 10 > b.first / 10; });       // the closest name first
            const bool narrow = page_.isNotEmpty() && page_ != "all" && page_ != "artists"; if (narrow) std::stable_partition (hits.begin(), hits.end(), [this] (auto& h) { return on (cards_.items[(size_t) h.second], page_); });
            if (narrow) inside_ = (int) std::count_if (hits.begin(), hits.end(), [this] (auto& h) { return on (cards_.items[(size_t) h.second], page_); }); const int rest = (int) hits.size() - inside_;
            const auto heading = [&] (const String& t) { Entry x; x.type = T::heading; x.title = t; list.push_back (x); }; if (narrow) heading (inside_ > 0 ? "In " + pageTitle_ : "Nothing in " + pageTitle_);
            for (int i = 0; i < (int) hits.size(); ++i) { if (narrow && i == inside_) heading ("Everywhere else"); Entry x; x.item = hits[(size_t) i].second; list.push_back (x); }
            if (narrow && rest == 0 && hits.empty()) list.clear();
            if (effects_.empty()) effects_ = effectEntries (owner_.rig.registry(), true); const auto found = findEffects (effects_, search_.getText());
            // A few presets: the effects stand below them. Many: the way to the effects stands above, where it is seen.
            const auto all = [&] { Entry x; x.type = T::link; x.title = hits.empty() ? "All effects that fit" : "Effects that fit"; x.page = "effects"; x.count = (int) found.size(); return x; };
            const auto pages = pagesNamed (q);
            if (! found.empty() && hits.size() > 6) list.insert (list.begin(), all());
            else if (! found.empty())
            {
                Entry h; h.type = T::heading; h.title = "Effects"; list.push_back (h); constexpr size_t few = 6; for (size_t i = 0; i < std::min (few, found.size()); ++i) { Entry x; x.type = T::effect; x.effect = found[i]; list.push_back (x); }
                if (found.size() > few) list.push_back (all());
            }
            list.insert (list.begin(), pages.begin(), pages.end());
        }
        cards_.nothing = ! q.empty() ? "Nothing matches. Try an artist, a song, or the kind of an effect, such as chorus." : page_ == "kept" ? "Press the star beside a preset to keep it here." : page_ == "recent" ? "Presets you play appear here." : "Nothing of your own yet. Type a name below and press Save.";
        cards_.show (std::move (list)); fit();
    }

    uint64_t compared_ = 0, asked2_ = 0; bool altered_ = false;      // the number of the original while it is heard

    // ---- the rig that plays
    struct Playing { mr::RigState rig; bool edited; uint64_t number; double offered; };     // offered: its own tempo, while a loop keeps another one
    Playing playing() const { return owner_.rig.edit ([] (mr::Engine& e) { return Playing { e.state(), e.edited(), e.rigNumber(), e.offeredTempo() }; }); }
    // Whether it is still the preset that was loaded or saved here. To recall one of its scenes or to
    // move a pedal is playing, not editing. A tempo that was tapped counts, although it cannot be undone.
    bool untouched (const Playing& p) const
    {
        if (p.offered > 0.0) { auto own = p; own.rig.bpm = p.offered; own.offered = 0.0; return sound (p.rig) == base_ || untouched (own); }
        const auto is = sound (p.rig); if (is == base_) return true;
        for (auto& i : cards_.items) if (Rows::key (i) == linked_) return sound (inScene (i.rig, p.rig.activeScene)) == is || (onlyPlayed (i, p) && i.rig.bpm == p.rig.bpm);
        return false;
    }
    bool onlyPlayed (const Item& i, const Playing& p) const { return ! p.edited && base_ == here_ && alike (i.rig, p.rig); }
    // Notices that another rig is there: loaded from elsewhere, by the host or a file, or back again
    // because its loading was undone. The one that is back keeps the preset it belonged to. The link
    // to a preset also ends when none of its effects is left in the rig: before that file is written
    // over, there has to be a question.
    void timerCallback() override { if (compared_ == 0) { watch(); listen(); } }
    void watch()
    {
        owner_.rig.edit ([this] (mr::Engine& e)
        {
            if (e.revision() == revision_) return;
            revision_ = e.revision(); decltype (inRig_) now; for (const auto& b : e.state().blocks) now.insert ({ b.id, b.effectId });
            if (const auto n = e.rigNumber(); n != number_)
            {
                if (linkOf_ == number_) links_[number_] = { cards_.loaded, linked_, base_, here_ };
                if (links_.size() > 200) links_.erase (links_.begin());
                number_ = n; other_ = true; linked_ = {};
                if (const auto i = links_.find (n); i != links_.end())
                {
                    linkOf_ = n; cards_.loaded = i->second.card; linked_ = i->second.linked; base_ = i->second.base; here_ = i->second.here;
                    std::erase_if (kept_, [n] (auto& k) { return k.number == n; });
                }
            }
            else if (! inRig_.empty() && std::none_of (inRig_.begin(), inRig_.end(), [&] (auto& x) { return now.contains (x); })) linked_ = {};
            inRig_ = std::move (now);
        });
    }
    void showName (const String& s) { shown_ = s; name_.setText (s, false); checkName(); }
    void loaded() { owner_.selection = {}; owner_.refresh(); owner_.selectFirst(); seen_ = text (owner_.state.name); showName (present()); asked_ = {}; repaint(); }
    // What plays now is this preset, exactly as it was saved.
    void took (const String& card) { link (card, card, sound (playing().rig)); }
    // The rig that plays now belongs to this card: from here on it is watched.
    void link (const String& card, const String& linked, const std::string& base) { watch(); other_ = false; cards_.loaded = card; linked_ = linked; base_ = base; here_ = sound (playing().rig); linkOf_ = number_; }
    struct Kept { mr::RigState rig; String name, card, linked; std::string base; uint64_t number; };
    Kept heldFrom (const Playing& p) const { return { p.rig, present(), cards_.loaded, linked_, base_, p.number }; }
    void bring (const Kept& k) { owner_.rig.edit ([&] (mr::Engine& e) { e.load (k.rig, true); }); link (k.card, k.linked, k.base); trying (k.card); loaded(); reveal(); repaint(); }
    std::optional<Kept> last_, began_;                          // the sound before this one; the one that played when this round of trying began
    double stepped_ = -1000.0, tryFrom_ = 0.0, heard_ = 0.0; String try_, told_; StringArray tried_; Rectangle<int> home_; bool homeLit_ = false;
    // Called when another rig has been loaded over this one: changes that were not saved are not lost.
    void keep (const Playing& before)
    {
        if (before.rig.blocks.empty() || untouched (before)) return;
        kept_.push_back ({ before.rig, present(), cards_.loaded, linked_, base_, before.number }); if (kept_.size() > 20) kept_.erase (kept_.begin());
        owner_.message ("Your changes to " + called (kept_.back().name) + " were not saved", "Bring them back", [safe = SafePointer<RigBrowser> (this)] { if (safe != nullptr) safe->bringBack(); });
    }
    void bringBack()
    {
        if (kept_.empty()) return;
        auto k = std::move (kept_.back()); kept_.pop_back(); const auto before = playing();
        owner_.rig.edit ([&] (mr::Engine& e) { e.load (k.rig, true); }); keep (before);
        link (k.card, k.linked, k.base); loaded(); reveal(); say ("", k.name, " is back");
    }
    // While two rigs are compared a preset becomes B. The rig stays as it is until B is applied, which plays it as below.
    void offer (const Item& it)
    {
        if (it.damaged) { say ("", it.name, " cannot be read. The file is damaged or was made by a newer version"); return; } offered_ = Rows::key (it);
        compare::Candidate c; c.name = it.name; c.note = it.own() ? String ("your preset") : it.who.isNotEmpty() ? it.who : it.group; c.rig = it.rig; c.rig.name = it.name.toStdString();
        c.apply = [safe = SafePointer<RigBrowser> (this), k = offered_] { if (safe != nullptr) for (int n = 0; n < (int) safe->cards_.items.size(); ++n) if (Rows::key (safe->cards_.items[(size_t) n]) == k) { safe->play (n); return; } }; owner_.comparison().offer (std::move (c));
    }
    void play (int i)
    {
        if (owner_.comparing()) { offer (cards_.items[(size_t) i]); return; } offered_ = {};
        const auto it = cards_.items[(size_t) i]; String error; const auto before = playing();
        if (! it.own()) { auto r = it.rig; r.name = it.name.toStdString(); owner_.rig.edit ([&] (mr::Engine& e) { e.load (std::move (r), true); }); }
        else if (! it.file.existsAsFile()) { missing (it.name); return; }
        else if (! owner_.rig.loadRig (it.file, error)) { say ("", it.name, " cannot be read. The file is damaged or was made by a newer version"); return; }
        const auto k = Rows::key (it); const auto was = heldFrom (before); const double now = Time::getMillisecondCounterHiRes() * 0.001; const auto spoken = owner_.said();
        if (! before.rig.blocks.empty()) { last_ = was; if (! began_ || before.number != number_ || now - stepped_ > 60.0 || began_->number == before.number) began_ = was; } stepped_ = now;
        keep (before); took (k); trying (k); loaded(); resized(); reveal(); repaint(); cards_.repaint();      // keep() first: it compares with the preset before
        // With the list out of sight one line says what was loaded and which knob to turn; more urgent words stay.
        if (const auto now = owner_.said(); ! isVisible() && owner_.isShowing() && (now.isEmpty() || (now == spoken && now == told_))) { told_ = plain (it); owner_.message (told_); }
    }
    static String plain (const Item& it) { return it.name + ": " + it.about + (it.turn.isEmpty() ? String() : ". Turn " + it.turn + " first"); }
    // What was tried is not what was played: a preset gets into the list of the last ones when something came in for three seconds of the first ten,
    // when a note was played, or when it was changed, kept or saved. The others stand below, for whoever went past one too fast.
    void trying (const String& k)
    {
        if (try_.isNotEmpty() && try_ != k) { tried_.removeString (try_); tried_.insert (0, try_); if (tried_.size() > 20) tried_.removeRange (20, tried_.size()); }
        try_ = k; tryFrom_ = Time::getMillisecondCounterHiRes() * 0.001; heard_ = 0.0; remember();
    }
    void played() { if (try_.isEmpty()) return; const auto k = std::exchange (try_, String()); tried_.removeString (k); recent_.removeString (k); recent_.insert (0, k); if (recent_.size() > 100) recent_.removeRange (100, recent_.size()); remember(); if (page_ == "recent") { const int y = view_.getViewPositionY(); filter(); view_.setViewPosition (0, y); } }
    void listen()
    {
        if (try_.isEmpty()) return; const auto& m = owner_.rig.meters(); const double at = Time::getMillisecondCounterHiRes() * 0.001 - tryFrom_; if (jmax (m.input[0].load(), m.input[1].load(), m.input[2].load()) > 0.0056f && owner_.sounding()) heard_ += 0.04;
        if ((at > 10.0 && heard_ > 3.0) || owner_.rig.keys.router.stepNow() >= 0) played();
    }
    // The key \ : the sound before this one, and pressed again this one. What was changed on either of them comes back with it.
    void last() override
    {
        if (! last_) { owner_.message ("No other preset was played before this one"); return; } if (owner_.comparing()) { owner_.message ("Finish comparing first"); return; } auto to = std::move (*last_); last_ = heldFrom (playing()); bring (to); say ("", to.name, "");
    }
    void goHome() { if (! began_) return; auto to = std::move (*began_); began_.reset(); last_ = heldFrom (playing()); bring (to); resized(); say ("Back to ", to.name, ""); }
    void saveNow() override
    {
        if (cards_.items.empty()) { reload(); filter(); } follow (cards_.loaded.isEmpty()); if (linked_.isNotEmpty()) for (const auto& i : cards_.items) if (i.own() && Rows::key (i) == linked_) { showName (i.name); save(); return; } if (const auto* i = builtIn()) { saveOver (*i); return; }
        owner_.showPresets (true); if (name_.getText() == shown_) showName (present()); if (name_.isShowing()) { name_.grabKeyboardFocus(); name_.selectAll(); } owner_.message ("Type a name and press Return");
    }
    void find() override { if (search_.isShowing()) { search_.grabKeyboardFocus(); search_.selectAll(); } }
    // In the free rows of the rig that plays: a synth under the guitar, a second guitar beside the first.
    void addBeside (int i)
    {
        const auto it = cards_.items[(size_t) i]; if (it.damaged) { say ("", it.name, " cannot be read. The file is damaged or was made by a newer version"); return; } if (owner_.comparing()) { owner_.message ("Finish comparing first"); return; }
        if (playing().rig.blocks.empty()) { play (i); return; } const bool had = owner_.plays(); auto r = it.rig; r.name = it.name.toStdString(); const auto to = owner_.rig.addRig (std::move (r));
        if (! to.done) { say ("No room for ", it.name, ": it needs " + String (to.needs) + (to.needs == 1 ? " row, " : " rows, ") + (to.free == 0 ? String ("none is free") : String (to.free) + (to.free == 1 ? " is free" : " are free"))); return; }
        const auto k = Rows::key (it); recent_.removeString (k); recent_.insert (0, k); if (recent_.size() > 30) recent_.removeRange (30, recent_.size()); remember();
        owner_.refresh(); if (const auto* b = owner_.block (to.first)) { Selection s; s.kind = Selection::Kind::block; s.block = b->id; s.cell = b->cell; owner_.select (s); }
        StringArray rows; for (const int n : to.rows) rows.add (String (n + 1)); const auto last = rows[rows.size() - 1]; rows.remove (rows.size() - 1); const bool twice = had && std::any_of (it.rig.blocks.begin(), it.rig.blocks.end(), [&] (auto& b) { const auto* d = owner_.def (b.effectId); return d != nullptr && d->info.instrument; });
        owner_.message (called (it.name) + (rows.isEmpty() ? String (" is in row ") : " is in rows " + rows.joinIntoString (", ") + " and ") + last + (twice ? ". The keys play both" : ""), "Undo", [o = &owner_] { o->undo(); });
    }
    // The rig may change from elsewhere: the project, the menu, an earlier run of the app. What sounds
    // exactly like a preset is that preset, whatever the project calls it; otherwise the name decides.
    // Says whether another rig was loaded.
    bool follow (bool opening)
    {
        watch(); const bool swapped = std::exchange (other_, false);
        const auto now = text (owner_.state.name); const bool there = std::any_of (cards_.items.begin(), cards_.items.end(), [this] (auto& i) { return Rows::key (i) == cards_.loaded; });
        if (swapped && linkOf_ == number_ && (there || cards_.loaded.isEmpty())) { seen_ = now; return true; }      // its loading was undone
        const bool other = swapped || now != seen_ || (opening && ! there); if (! other && ! opening) return false;
        const auto rig = playing().rig; const auto is = sound (rig); if (! other && is == base_) return false;
        const Item* same = nullptr; int best = 0, equal = 0;
        for (auto& i : cards_.items)
            if (! i.damaged && i.rig.blocks.size() == rig.blocks.size() && sound (i.rig) == is)
            {
                const bool lit = Rows::key (i) == cards_.loaded; ++equal; // the card that is lit comes first, but after another rig was loaded the name does
                if (const int n = (lit ? (swapped ? 1 : 4) : 0) + (i.name == now ? 2 : 0) + 1; n > best) { best = n; same = &i; }
            }
        if (same != nullptr) { seen_ = now; took (Rows::key (*same)); if (best < 5 && equal > 1) linked_ = {}; return other; } // of several copies it may be any
        if (! other) return false;                              // the same preset, worked on in the window
        seen_ = now; linkOf_ = number_; const auto old = cards_.loaded; cards_.loaded = linked_ = {}; base_ = {}; if (is != here_) here_ = {};
        for (auto& i : cards_.items) if (i.name == now) { cards_.loaded = Rows::key (i); if (cards_.loaded == old) break; }
        return true;
    }
    // The name of the preset that plays: that of its row, if it has one.
    String present() const { for (auto& i : cards_.items) if (Rows::key (i) == cards_.loaded) return i.name; return text (owner_.state.name); }

    File fileFor (const String& s) const { return RigProcessor::presetFolder().getChildFile (s + ".mrig"); }
    // What Save writes to. A file that is there already keeps its name, whatever that is.
    String target() const { const auto s = File::createLegalFileName (name_.getText().trim()); return s.isNotEmpty() && fileFor (s).existsAsFile() ? s : legal (name_.getText()); }
    void checkName()
    {
        const auto s = target(); save_.setEnabled (s.isNotEmpty()); save_.setButtonText (asked_.isNotEmpty() && asked_ == s ? "Replace" : "Save"); theme::role (save_, asked_.isNotEmpty() ? theme::Role::primary : theme::Role::plain); save_.repaint();
    }
    // Whether what plays is this file with the player's own changes, so that it can be written over without a question.
    bool mine (const File& f) const
    {
        const auto p = playing(); const auto is = sound (p.rig);
        for (auto& i : cards_.items) if (i.file == f && ! i.damaged) return sound (i.rig) == is || (Rows::key (i) == linked_ && (p.edited || is == here_ || untouched (p) || onlyPlayed (i, p)));
        return false;
    }
    // Another preset of that name is there: the button asks once, and the second press replaces it.
    void save (bool sure = false)
    {
        if (const auto* i = builtIn(); i != nullptr && name_.getText().trim() == i->name) { saveOver (*i); return; }
        const auto s = target(); if (s.isEmpty()) return; const auto f = fileFor (s); String error; watch();
        if (! sure && f.existsAsFile() && ! mine (f)) { asked_ = s; checkName(); owner_.message ("You already have a preset named " + called (s), "Replace it", [safe = SafePointer<RigBrowser> (this), s] { if (safe != nullptr && safe->asked_ == s) safe->save (true); }); return; }
        // What the file said before, and what this rig belonged to: Undo puts both back.
        MemoryBlock text0; if (f.existsAsFile()) f.loadFileAsData (text0); const bool there = f.existsAsFile(), typed = name_.hasKeyboardFocus (true); const auto name0 = owner_.state.name; const Link link0 { cards_.loaded, linked_, base_, here_ };
        asked_ = {}; owner_.settleScene(); if (! owner_.rig.saveRig (f, error)) { say ("Could not save ", s, ". " + error); return; }
        const int y = view_.getViewPositionY(); reload(); filter(); view_.setViewPosition (0, y); owner_.refresh(); seen_ = text (owner_.state.name); began_.reset();
        String key; for (auto& i : cards_.items) if (i.file == f) key = Rows::key (i); // the file may have been there in other capitals
        took (key); showName (s); try_ = key; played(); resized(); repaint(); if (typed && owner_.isShowing()) owner_.grabKeyboardFocus();
        owner_.message ((there ? "Saved: " : "Saved in My presets: ") + called (s), "Undo", [safe = SafePointer<RigBrowser> (this), f, text0, there, name0, link0]
        {
            if (safe == nullptr) return; if (there) f.replaceWithData (text0.getData(), text0.getSize()); else f.moveToTrash(); safe->owner_.rig.edit ([&] (mr::Engine& e) { e.setName (name0); }); safe->owner_.refresh(); safe->seen_ = text (name0);
            safe->cards_.loaded = link0.card; safe->linked_ = link0.linked; safe->base_ = link0.base; safe->here_ = link0.here; safe->again(); safe->showName (safe->present()); safe->owner_.message (there ? "The preset is as it was before" : "Not saved");
        });
    }
    // The preset of the app that plays, when it may be written over.
    const Item* builtIn() const { if (owner_.rig.editBuiltIns && linked_.isNotEmpty()) for (const auto& i : cards_.items) if (! i.own() && Rows::key (i) == linked_) return &i; return nullptr; }
    void saveOver (const Item& it)
    {
        const auto f = RigProcessor::builtInFile (it.group, it.name); const auto name = it.name, k = Rows::key (it); String error; watch(); MemoryBlock text0; const bool there = f.existsAsFile(), typed = name_.hasKeyboardFocus (true); if (there) f.loadFileAsData (text0); const Link link0 { cards_.loaded, linked_, base_, here_ };
        asked_ = {}; owner_.settleScene(); if (! owner_.rig.saveRig (f, error, name)) { say ("Could not save ", name, ". " + error); return; }
        again(); owner_.refresh(); seen_ = text (owner_.state.name); began_.reset(); took (k); showName (name); try_ = k; played(); resized(); repaint(); if (typed && owner_.isShowing()) owner_.grabKeyboardFocus();
        owner_.message ("Saved over the built-in " + called (name), "Undo", [safe = SafePointer<RigBrowser> (this), f, text0, there, link0]
        {
            if (safe == nullptr) return; if (there) f.replaceWithData (text0.getData(), text0.getSize()); else f.moveToTrash(); safe->cards_.loaded = link0.card; safe->linked_ = link0.linked; safe->base_ = link0.base; safe->here_ = link0.here; safe->again(); safe->showName (safe->present()); safe->owner_.message ("The preset is as it was before");
        });
    }
    void original (int i)
    {
        const auto it = cards_.items[(size_t) i]; const auto f = RigProcessor::builtInFile (it.group, it.name); if (it.own() || ! f.existsAsFile()) return; MemoryBlock was; f.loadFileAsData (was); const bool plays = Rows::key (it) == cards_.loaded;
        MessageManager::callAsync ([safe = SafePointer<RigBrowser> (this), f, was, plays, k = Rows::key (it), name = it.name]
        {
            if (safe == nullptr) return; if (! f.moveToTrash()) { safe->say ("Could not put back ", name, ""); return; } safe->again();
            if (plays && ! safe->owner_.comparing()) for (int n = 0; n < (int) safe->cards_.items.size(); ++n) if (Rows::key (safe->cards_.items[(size_t) n]) == k) { safe->play (n); break; }
            safe->owner_.message (called (name) + " is the original again", "Undo", [safe, f, was, name] { if (safe != nullptr && ! f.exists() && f.replaceWithData (was.getData(), was.getSize())) { safe->again(); safe->say ("Your ", name, " is back"); } });
        });
    }
    void rename (const File& from, const String& typed, const String& s)
    {
        const auto old = from.getFileNameWithoutExtension(); if (from == File()) return;
        if (s.isEmpty()) { say ("", typed.isEmpty() ? old : typed, typed.isEmpty() ? " keeps its name" : " cannot be a name. Use letters or numbers"); return; }
        if (! from.existsAsFile()) { missing (old); return; }
        const auto to = fileFor (s); if (to.exists() && ! s.equalsIgnoreCase (old)) { say ("", s, " already exists. Choose another name"); return; }
        if (! from.moveFileTo (to)) { say ("Could not rename ", old, ""); return; }
        const auto was = from.getFullPathName(), is = to.getFullPathName();
        if (cards_.loaded == was) { cards_.loaded = is; owner_.rig.edit ([&] (mr::Engine& e) { e.setName (s.toStdString()); }); owner_.refresh(); seen_ = text (owner_.state.name); }
        if (linked_ == was) linked_ = is; for (auto* l : { &cards_.kept, &recent_ }) if (const int at = l->indexOf (was); at >= 0) l->set (at, is); remember();
        for (auto& k : kept_) { if (k.card == was) { k.card = is; k.name = s; k.rig.name = s.toStdString(); } if (k.linked == was) k.linked = is; }
        for (auto& [number, l] : links_) { if (l.card == was) l.card = is; if (l.linked == was) l.linked = is; }
        if (name_.getText() == old) showName (s); again(); say ("Renamed: ", s, "");
    }
    void remove (int i)
    {
        const auto f = cards_.items[(size_t) i].file; if (f == File()) return; const auto s = f.getFileNameWithoutExtension(); if (! f.existsAsFile()) { missing (s); return; }
        MemoryBlock was; f.loadFileAsData (was); const bool ok = f.moveToTrash();
        MessageManager::callAsync ([safe = SafePointer<RigBrowser> (this), ok, s, f, was]
        {
            if (safe == nullptr) return; safe->again(); if (! ok) { safe->say ("Could not delete ", s, ""); return; }
            safe->owner_.message (called (s) + " deleted", "Undo", [safe, f, was, s] { if (safe != nullptr && ! f.exists() && f.replaceWithData (was.getData(), was.getSize())) { safe->again(); safe->say ("", s, " is back"); } });
        });
    }
    // Reads the presets again without disturbing what is being done.
    void again() { const auto typing = cards_.typing(); const int y = view_.getViewPositionY(); reload(); filter(); view_.setViewPosition (0, y); cards_.typeOn (typing); checkName(); }
    void missing (const String& s) { say ("", s, " is not there any more. Its file was moved, renamed or deleted"); MessageManager::callAsync ([safe = SafePointer<RigBrowser> (this)] { if (safe != nullptr) safe->again(); }); }
    void say (const String& before, const String& name, const String& after) { owner_.message (before + called (name) + after); }

    RigEditor& owner_;
    TextEditor search_, name_; ClearKey clear_ { search_ }; TextButton new_, save_; Viewport view_; Rows cards_; std::array<Rectangle<int>, 2> field_;
    std::vector<Item> starters_; std::vector<EffectEntry> effects_; const String kMine { "My presets" }, kBasses { "plays:" + String ((int) Plays::bass) };
    int inside_ = 0;                                            // how many of the presets that were found lie on the page that is open
    struct Was { String page, title; int y = 0; }; std::vector<Was> trail_; String page_, pageTitle_; StringArray recent_; Rectangle<int> head_, title_; bool backLit_ = false;      // the page that is open; empty: the first one
    String offered_;                                            // key of the preset that is B while two rigs are compared
    String seen_, shown_, asked_;                               // the name of the rig when it was last looked at; what the page has put into the field for the name; the preset that Save would replace
    std::vector<Kept> kept_;                                    // rigs with changes that were not saved, the latest last
    String linked_;                                             // key of the preset that was surely loaded from or saved to; cards_.loaded may be a guess by name
    std::string base_, here_;                                   // the rig as that preset has it, and as it was last loaded or saved here
    struct Link { String card, linked; std::string base, here; };
    std::map<uint64_t, Link> links_;                            // of the rigs before this one, by the engine's number for them
    std::set<std::pair<mr::BlockId, std::string>> inRig_;     // of the rig when it was last looked at
    uint64_t revision_ = ~0ull, number_ = 0, linkOf_ = 0; bool other_ = false; // the engine's then; the rig the link above belongs to; another rig is there since the last follow()
};
} // namespace

std::unique_ptr<Panel> makeRigBrowser (RigEditor& o) { return std::make_unique<RigBrowser> (o); }
