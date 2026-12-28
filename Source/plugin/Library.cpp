#include "Library.h"
#include <map>
#include "device/Face.h"
#include "PluginEditor.h"
#include "ReverseWays.h"

using namespace juce;

namespace
{
constexpr int kEdge = 12, kField = 36, kHead = 62, kFoot = 58;      // the foot has room for three lines

void chevron (Graphics& g, Point<float> c, float side, Colour colour)
{
    Path p; p.startNewSubPath (c.x - 2.5f * side, c.y - 5.0f); p.lineTo (c.x + 2.5f * side, c.y); p.lineTo (c.x - 2.5f * side, c.y + 5.0f);
    g.setColour (colour); g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
}
// A tag with its hole, for the makers.
void tag (Graphics& g, Point<float> at, Colour c) { Path p; p.startNewSubPath (-8.0f, 0.0f); p.lineTo (-3.0f, -5.5f); p.lineTo (7.5f, -5.5f); p.lineTo (7.5f, 5.5f); p.lineTo (-3.0f, 5.5f); p.closeSubPath(); g.setColour (c); g.strokePath (p, PathStrokeType (1.7f, PathStrokeType::curved), AffineTransform::translation (at.x, at.y)); g.fillEllipse (Rectangle<float> (2.8f, 2.8f).withCentre ({ at.x - 2.6f, at.y })); }
void star (Graphics& g, Point<float> c, bool full, Colour colour)
{
    Path p; p.addStar (c, 5, 3.6f, 7.6f); p = p.createPathWithRoundedCorners (1.2f); g.setColour (colour);
    if (full) g.fillPath (p); else g.strokePath (p, PathStrokeType (1.4f));
}
File memory()
{
    const auto all = File::getSpecialLocation (File::userApplicationDataDirectory); const char* const list = "Effect list.txt";
    return brand::carriedOver (all.getChildFile (brand::file).getChildFile (list), all.getChildFile (brand::before).getChildFile (list));
}
}

std::vector<const EffectEntry*> findEffects (const std::vector<EffectEntry>& all, const String& typed, int* best)
{
    const SearchQuery q (typed); std::vector<std::pair<int, const EffectEntry*>> hits; if (! q.empty()) for (const auto& e : all) if (const int s = q.score (e.names); s > 0) hits.push_back ({ s, &e });
    // What is meant comes first: the closest name, then what most people look for. The rest keeps the order of the list.
    const auto front = std::stable_partition (hits.begin(), hits.end(), [] (auto& h) { return h.first >= 80; });
    const auto fame = [] (const EffectEntry* e) { return e->rank > 0 ? e->rank : 1000; };
    std::stable_sort (hits.begin(), front, [&] (auto& a, auto& b) { const int x = a.first / 10, y = b.first / 10; return x != y ? x > y : fame (a.second) != fame (b.second) ? fame (a.second) < fame (b.second) : a.first > b.first; });
    if (best != nullptr) *best = (int) std::distance (hits.begin(), front); std::vector<const EffectEntry*> found; for (auto& h : hits) found.push_back (h.second); return found;
}

Library::Library (RigEditor& o) : owner_ (o), entries_ (effectEntries (o.rig.registry()))
{
    if (RigProcessor::libraryAtStart) { const auto lines = StringArray::fromLines (memory().loadFileAsString()); favourites_.addTokens (lines[0], " ", ""); recent_.addTokens (lines[1], " ", ""); favourites_.removeEmptyStrings(); recent_.removeEmptyStrings(); }
    search_.setFont (theme::body()); search_.setIndents (0, 7); search_.setTitle ("Search effects");
    search_.onTextChange = [this] { refill(); }; search_.addKeyListener (this); addAndMakeVisible (search_); addChildComponent (clear_);
    view_.setViewedComponent (&list_, false); view_.setScrollBarsShown (true, false); view_.setScrollBarThickness (6); addAndMakeVisible (view_);
    refill();
}
std::vector<const EffectEntry*> Library::like (const std::string& id) const
{
    std::vector<const EffectEntry*> all; const auto is = std::find_if (entries_.begin(), entries_.end(), [&] (auto& e) { return e.def->info.id == id; }); const auto k = kindOf (is != entries_.end() ? is->def->info.id : id);
    for (const auto& e : entries_) if (is != entries_.end() ? e.category == is->category && e.kind == is->kind : kindOf (e.def->info.id).category == k.category) all.push_back (&e); return all;
}
Library::~Library() { search_.removeKeyListener (this); }

void Library::lookFor (const String& words) { search_.setText (words, true); search_.grabKeyboardFocus(); }
void Library::keep() const { if (RigProcessor::libraryAtStart) { memory().getParentDirectory().createDirectory(); memory().replaceWithText (favourites_.joinIntoString (" ") + "\n" + recent_.joinIntoString (" ") + "\n"); } }
void Library::used (const std::string& id) { recent_.removeString (String (id)); recent_.insert (0, String (id)); while (recent_.size() > 20) recent_.remove (recent_.size() - 1); keep(); if ((page_ == home || page_ == recent) && ! searching()) { const int y = view_.getViewPositionY(); refill(); view_.setViewPosition (0, y); } }
void Library::mark (const String& id) { if (favourites_.contains (id)) favourites_.removeString (id); else favourites_.add (id); keep(); const int y = view_.getViewPositionY(); refill(); view_.setViewPosition (0, y); }

const mr::EffectDef* Library::chosen() const { const auto* b = owner_.selection.kind == Selection::Kind::block ? owner_.block (owner_.selection.block) : nullptr; return b != nullptr ? owner_.def (b->effectId) : nullptr; }
String Library::title() const { return page_ == favourites ? String ("Favorites") : page_ == recent ? String ("Recently used") : kind_.isNotEmpty() ? kind_ : page_ == makers ? String ("Makers") : page_ >= 0 ? String (categories()[(size_t) page_].name) : isShelf (page_) ? String (shelves()[(size_t) (firstShelf - page_)].name) : String(); }
int Library::above (int c) const { const int g = categories()[(size_t) c].group; return std::count_if (categories().begin(), categories().end(), [g] (auto& x) { return x.group == g; }) > 1 ? firstShelf - g : (int) home; }
bool Library::bassFirst() const { const auto in = owner_.rig.inputs(); return in.kind == mr::SourceKind::bass && in.instrument >= 0; }
void Library::open (const Row& r) { if (r.page == presets) owner_.searchPresets (search_.getText()); else go (r.page, page_ == home || isShelf (page_) ? String() : r.title); }
void Library::go (int page, const String& kind)
{
    if (page_ == home) homeAt_ = view_.getViewPositionY(); if (page == makers && page_ != makers) from_ = page_;
    slide_ = theme::still ? 0.0f : page == home || (isShelf (page) && page_ != home) || (kind.isEmpty() && kind_.isNotEmpty()) ? -40.0f : 40.0f; page_ = page; kind_ = kind; search_.setText ({}, false); refill(); view_.setViewPosition (0, page == home ? homeAt_ : 0);
}

void Library::refill()
{
    using T = Row::Type; rows_.clear(); int y = 0;
    // The makers with at least so many devices in a category (-1: in all of them), by name.
    const auto byMaker = [this] (int category, int least) { std::map<String, int> n; for (const auto& e : entries_) if (e.maker.isNotEmpty() && (category < 0 || e.category == category)) ++n[e.maker]; std::erase_if (n, [&] (auto& x) { return x.second < least; }); return n; };
    const auto add = [&] (T type, const EffectEntry* e, const String& t, int page, int count, int height) { rows_.push_back ({ type, e, t, page, count, y, height }); y += height; };
    if (searching())
    {
        // A name that fits stands at the top, without a heading. A code that is not here says so before what comes close.
        int last = -1, best = 0, n = 0; const auto found = findEffects (entries_, search_.getText(), &best);
        for (const auto* hit : found)
        {
            const auto& e = *hit; if (n++ < best) { add (T::effect, hit, {}, 0, 0, 48); continue; }
            if (e.category != last) { last = e.category; add (T::heading, nullptr, categories()[(size_t) last].name, 0, 0, 36); }
            add (T::effect, hit, {}, 0, 0, 48);
        }
        // Below what was found, so that the first row is the first effect.
        if (const int fit = owner_.presetsFor (search_.getText()); fit > 0) { y += 8; add (T::link, nullptr, String (fit) + (fit == 1 ? " preset with it" : " presets with it"), presets, fit, 38); }
    }
    else if (page_ == home)
    {
        add (T::link, nullptr, "Favorites", favourites, favourites_.size(), 36); add (T::link, nullptr, "Recently used", recent, recent_.size(), 36); add (T::link, nullptr, "Makers", makers, (int) byMaker (-1, 1).size(), 36);
        // Eleven shelves. Where only one category stands on a shelf it opens at once. For whoever plays a bass, what is made for it stands first.
        y += 10; std::vector<int> order; for (int s = 0; s < (int) shelves().size(); ++s) order.push_back (s); if (bassFirst()) std::stable_partition (order.begin(), order.end(), [] (int s) { return s == onShelf::forTheBass || s == onShelf::bassAmps; });
        for (const int s : order) { int one = -1, many = 0, n = 0; for (int c = 0; c < (int) categories().size(); ++c) if (categories()[(size_t) c].group == s) { one = c; ++many; n += (int) std::count_if (entries_.begin(), entries_.end(), [c] (auto& e) { return e.category == c; }); } if (n > 0) add (T::link, nullptr, shelves()[(size_t) s].name, many == 1 ? one : firstShelf - s, n, 46); }
    }
    else if (isShelf (page_))
    {
        const int s = firstShelf - page_; std::vector<const EffectEntry*> best; for (int c = 0; c < (int) categories().size(); ++c) if (categories()[(size_t) c].group == s) if (const auto n = (int) std::count_if (entries_.begin(), entries_.end(), [c] (auto& e) { return e.category == c; }); n > 0) add (T::link, nullptr, categories()[(size_t) c].name, c, n, 38);
        for (const auto& e : entries_) if (e.rank > 0 && categories()[(size_t) e.category].group == s) best.push_back (&e); std::stable_sort (best.begin(), best.end(), [] (auto* a, auto* b) { return a->rank < b->rank; }); if (best.size() > 10) best.resize (10);
        if (! best.empty()) { y += 6; add (T::heading, nullptr, "Popular", 0, 0, 36); for (auto* e : best) add (T::effect, e, {}, 0, 0, 48); }
    }
    else if (page_ == makers)
    {
        // Everything of one maker, the category one comes from first.
        if (kind_.isEmpty()) for (const auto& [name, count] : byMaker (-1, 1)) add (T::link, nullptr, name, makers, count, 36);
        else
        {
            std::vector<int> order; for (int c = 0; c < (int) categories().size(); ++c) order.push_back (c); std::stable_partition (order.begin(), order.end(), [this] (int c) { return c == from_; });
            for (const int c : order) { bool said = false; for (const auto& e : entries_) if (e.category == c && e.maker == kind_) { if (! std::exchange (said, true)) add (T::heading, nullptr, categories()[(size_t) c].name, 0, 0, 36); add (T::effect, &e, {}, 0, 0, 48); } }
        }
    }
    else if (page_ >= 0)
    {
        std::vector<const EffectEntry*> mine; std::vector<std::pair<String, int>> kinds;
        for (const auto& e : entries_) if (e.category == page_) { mine.push_back (&e); if (kinds.empty() || kinds.back().first != e.kind) kinds.push_back ({ e.kind, 0 }); ++kinds.back().second; }
        if (const String c (categories()[(size_t) page_].id); c == "amp" || c == "bass-amp") { add (T::choice, nullptr, "Add matching cab", page_, 0, 44); y += 6; }
        if (kind_.isNotEmpty()) { for (auto* e : mine) if (e->kind == kind_) add (T::effect, e, {}, 0, 0, 48); }
        else if (kinds.size() < 2 || mine.size() < 14)          // few enough to see them all
        {
            String last; for (auto* e : mine) { if (kinds.size() > 1 && e->kind != last) { last = e->kind; add (T::heading, nullptr, last, 0, 0, 36); } add (T::effect, e, {}, 0, 0, 48); }
        }
        else
        {
            // The kinds first, as words to open, then what most people look for.
            for (const auto& [name, count] : kinds) add (T::link, nullptr, name, page_, count, 38);
            if (const auto of = byMaker (page_, 3); of.size() > 1) { y += 6; add (T::heading, nullptr, "Makers", 0, 0, 36); for (const auto& [name, count] : of) add (T::link, nullptr, name, makers, count, 38); }
            auto best = mine; std::erase_if (best, [] (auto* e) { return e->rank == 0; }); std::stable_sort (best.begin(), best.end(), [] (auto* a, auto* b) { return a->rank < b->rank; });
            if (! best.empty()) { y += 6; add (T::heading, nullptr, "Popular", 0, 0, 36); for (auto* e : best) add (T::effect, e, {}, 0, 0, 48); }
        }
    }
    else for (const auto& id : page_ == favourites ? favourites_ : recent_) for (const auto& e : entries_) if (id == String (e.def->info.id)) add (T::effect, &e, {}, 0, 0, 48);
    chosen_ = -1; list_.over = -1; list_.part = 0; resized(); view_.setViewPosition (0, 0); repaint(); list_.repaint();
}

void Library::resized()
{
    auto a = getLocalBounds().reduced (kEdge, kEdge); { const auto field = a.removeFromTop (kField); search_.setBounds (field.withTrimmedLeft (34).withTrimmedRight (ClearKey::kRoom)); clear_.place (field); } a.removeFromTop (8); a.removeFromBottom (kFoot - kEdge);
    if (page_ != home && ! searching()) a.removeFromTop (kHead);
    view_.setTransform ({}); view_.setBounds (a.withTrimmedRight (-6)); const int high = rows_.empty() ? 0 : rows_.back().y + rows_.back().height;
    list_.setSize (view_.getWidth() - 10, jmax (view_.getHeight(), high));
}

void Library::paint (Graphics& g)
{
    const auto a = getLocalBounds().toFloat(); theme::sheet (g, a, theme::panelRadius);
    const auto field = a.reduced ((float) kEdge).withHeight ((float) kField); theme::fill (g, field, theme::panelRadius - (float) kEdge, Colours::white.withAlpha (0.08f));
    { const Point<float> c (field.getX() + 17.0f, field.getCentreY() - 1.0f); g.setColour (theme::faint); g.drawEllipse (Rectangle<float> (10.5f, 10.5f).withCentre (c), 1.6f); g.drawLine (c.x + 4.0f, c.y + 4.0f, c.x + 7.8f, c.y + 7.8f, 1.8f); }
    if (search_.isEmpty()) { g.setColour (theme::faint); g.setFont (theme::body()); g.drawText ("Search", field.withTrimmedLeft (35.0f), Justification::centredLeft); }
    if (page_ != home && ! searching())
    {
        auto head = Rectangle<float> (field.getX(), field.getBottom() + 8.0f, field.getWidth(), (float) kHead); auto back = head.removeFromTop (26.0f);
        chevron (g, { back.getX() + 6.0f, back.getCentreY() }, -1.0f, theme::accent); g.setColour (theme::accent.withAlpha (hover_ == 0 ? 0.75f : 1.0f)); g.setFont (theme::body()); g.drawText (page_ == makers && kind_.isNotEmpty() && from_ >= 0 ? String (categories()[(size_t) from_].name) : page_ == makers && kind_.isNotEmpty() ? String ("Makers") : kind_.isNotEmpty() ? String (categories()[(size_t) page_].name) : page_ >= 0 && isShelf (above (page_)) ? String (shelves()[(size_t) (firstShelf - above (page_))].name) : String ("Effects"), back.withTrimmedLeft (15.0f), Justification::centredLeft);
        g.setColour (theme::ink); g.setFont (theme::title()); g.drawFittedText (title(), head.withTrimmedBottom (6.0f).withTrimmedLeft (2.0f).toNearestInt(), Justification::centredLeft, 1, 0.8f);
    }
    {
        // What a click will do, before it is done.
        auto foot = a.withTop (a.getBottom() - (float) kFoot).reduced ((float) kEdge + 4.0f, 0.0f).withTrimmedBottom (6.0f);
        g.setColour (Colours::white.withAlpha (0.08f)); g.fillRect (a.reduced ((float) kEdge, 0.0f).withTop (a.getBottom() - (float) kFoot).withHeight (1.0f));
        g.setColour (theme::dim); g.setFont (theme::caption()); const auto lines = StringArray::fromLines (owner_.aimText (pointed())); foot = foot.withSizeKeepingCentre (foot.getWidth(), 15.0f * (float) lines.size()); for (const auto& s : lines) g.drawFittedText (s, foot.removeFromTop (15.0f).toNearestInt(), Justification::centred, 1, 0.72f);
    }
    if (rows_.empty())
    {
        g.setColour (theme::dim); g.setFont (theme::body());
        g.drawFittedText (searching() ? "Nothing found. Try the maker, the original model, or a word such as chorus or tape." : page_ == favourites ? "Press the star beside an effect to keep it here." : "Effects you add appear here.", view_.getBounds().reduced (12).withHeight (90), Justification::centredTop, 4);
    }
}

void Library::mouseMove (const MouseEvent& e)
{
    int now = -1; if (page_ != home && ! searching()) { if (Rectangle<int> (0, kEdge + kField + 4, getWidth() / 2, 32).contains (e.getPosition())) now = 0; }
    if (now != hover_) { hover_ = now; repaint(); } setMouseCursor (now >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}
void Library::mouseDown (const MouseEvent& e)
{
    mouseMove (e); if (hover_ == 0) back();
}

void Library::choose (int row)
{
    repaint(); chosen_ = row; if (isPositiveAndBelow (row, (int) rows_.size())) { const auto& r = rows_[(size_t) row]; const int top = view_.getViewPositionY(), h = view_.getHeight(); if (r.y < top) view_.setViewPosition (0, r.y); else if (r.y + r.height > top + h) view_.setViewPosition (0, r.y + r.height - h); }
    list_.repaint();
}

bool Library::keyPressed (const KeyPress& k, Component*)
{
    using T = Row::Type; const auto usable = [this] (int i) { return isPositiveAndBelow (i, (int) rows_.size()) && rows_[(size_t) i].type != T::heading; };
    if (k == KeyPress::escapeKey && owner_.carryBack()) return true;
    if (k == KeyPress::escapeKey) { if (searching()) { search_.setText ({}, true); } else if (page_ != home) back(); else owner_.leaveLibrary(); return true; }
    const int step = k == KeyPress::downKey ? 1 : k == KeyPress::upKey ? -1 : 0;
    if (step != 0) { int i = chosen_ + step; while (isPositiveAndBelow (i, (int) rows_.size()) && ! usable (i)) i += step; if (usable (i)) choose (i); return true; }
    // While nothing is being typed the keys for undo belong to the rig.
    if (search_.isEmpty() && k.getModifiers().isCommandDown() && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'Y' || k.getKeyCode() == 'z' || k.getKeyCode() == 'y')) { owner_.undo (k.getKeyCode() == 'Y' || k.getKeyCode() == 'y' || k.getModifiers().isShiftDown()); return true; }
    if (k.getKeyCode() == KeyPress::returnKey)
    {
        int i = chosen_; if (i < 0) for (i = 0; i < (int) rows_.size() && ! usable (i);) ++i;
        if (usable (i)) { const auto r = rows_[(size_t) i]; if (r.type == T::choice) owner_.rig.withCab = ! owner_.rig.withCab; else if (r.type == T::link) open (r); else { if (k.getModifiers().isShiftDown()) owner_.add (r.entry->def->info.id); else owner_.pick (r.entry->def->info.id); search_.grabKeyboardFocus(); } }
        return true;
    }
    return false;
}

// ==== rows ============================================================================
int Library::List::at (float y) const
{
    const auto& r = owner.rows_; const auto i = std::upper_bound (r.begin(), r.end(), y, [] (float v, const Row& x) { return v < (float) x.y; });
    if (i == r.begin()) return -1;
    const auto& hit = *std::prev (i); return y < (float) (hit.y + hit.height) && hit.type != Row::Type::heading ? (int) std::distance (r.begin(), i) - 1 : -1;
}

void Library::List::paint (Graphics& g)
{
    using T = Row::Type; const auto* now = owner.chosen(); const auto clip = g.getClipBounds(); const bool alone = owner.page_ >= 0 && ! owner.searching() && (owner.kind_.isNotEmpty() || std::none_of (owner.rows_.begin(), owner.rows_.end(), [] (auto& r) { return r.type == T::link; }));
    for (int i = 0; i < (int) owner.rows_.size(); ++i)
    {
        const auto& r = owner.rows_[(size_t) i]; if (r.y + r.height < clip.getY()) continue; if (r.y > clip.getBottom()) break;
        auto a = Rectangle<int> (0, r.y, getWidth(), r.height).toFloat(); const bool lit = over == i || owner.chosen_ == i;
        if (r.type == T::heading) { g.setColour (theme::faint); g.setFont (theme::strong (12.0f)); g.drawText (r.title, a.withTrimmedTop (10.0f).withTrimmedLeft (10.0f), Justification::centredLeft); continue; }
        if (lit) theme::fill (g, a.reduced (0.0f, 1.0f), theme::fieldRadius, Colours::white.withAlpha (held == i ? 0.13f : 0.07f));
        if (r.type == T::choice)
        {
            const bool on = owner.owner_.rig.withCab; const auto sw = Rectangle<float> (40.0f, 24.0f).withCentre ({ a.getRight() - 28.0f, a.getCentreY() }); g.setColour (theme::ink); g.setFont (theme::body()); g.drawText (r.title, a.withTrimmedLeft (10.0f), Justification::centredLeft);
            g.setColour (on ? theme::accent : theme::lifted); g.fillRoundedRectangle (sw, 12.0f); g.setColour (on ? theme::night : Colours::white); g.fillEllipse (Rectangle<float> (20.0f, 20.0f).withCentre ({ on ? sw.getRight() - 12.0f : sw.getX() + 12.0f, sw.getCentreY() })); continue;
        }
        if (r.type == T::link)
        {
            chevron (g, { a.getRight() - 12.0f, a.getCentreY() }, 1.0f, theme::faint.withAlpha (0.8f)); 
            // The categories have the sign that their effects carry in the rig.
            const bool first = owner.page_ == Library::home, home = first || Library::isShelf (owner.page_); const auto mark = Rectangle<float> (22.0f, 22.0f).withCentre ({ a.getX() + 19.0f, a.getCentreY() });
            // On the first page a shelf has its picture and, in small letters, what stands on it.
            const int s = ! first || (r.page < 0 && ! Library::isShelf (r.page)) ? -1 : r.page >= 0 ? categories()[(size_t) r.page].group : Library::firstShelf - r.page;
            if (s >= 0) { const auto& shelf = shelves()[(size_t) s]; device::signOf (g, mark, shelf.sign); auto t = a.withTrimmedLeft (42.0f).withTrimmedRight (22.0f).reduced (0.0f, 6.0f); g.setColour (theme::ink); g.setFont (theme::body()); g.drawText (r.title, t.removeFromTop (t.getHeight() * 0.56f), Justification::centredLeft, true); g.setColour (theme::faint); g.setFont (theme::caption()); g.drawText (shelf.holds, t, Justification::centredLeft, true); continue; }
            if (home && r.page >= 0) { const auto& c = categories()[(size_t) r.page]; device::signOf (g, mark, c.like != nullptr ? c.like : c.id); } else if (home && r.page == Library::favourites) star (g, mark.getCentre(), true, theme::dim); else if (home && r.page == Library::makers) tag (g, mark.getCentre(), theme::dim); else if (home) { g.setColour (theme::dim); g.drawEllipse (mark.reduced (3.5f), 1.7f); g.fillRect (mark.getCentreX() - 0.85f, mark.getCentreY() - 4.5f, 1.7f, 5.3f); g.fillRect (mark.getCentreX() - 0.85f, mark.getCentreY() - 0.85f, 4.6f, 1.7f); }
            g.setColour (theme::ink); g.setFont (theme::body()); g.drawText (r.title, a.withTrimmedLeft (home ? 42.0f : 10.0f).withTrimmedRight (56.0f), Justification::centredLeft, true); continue;
        }
        const auto& e = *r.entry; const bool kept = owner.favourites_.contains (String (e.def->info.id));
        device::miniature (g, a.withTrimmedLeft (6.0f).withWidth (38.0f).reduced (0.0f, 6.0f), e.def->info); auto t = a.withTrimmedLeft (52.0f).withTrimmedRight (lit ? 62.0f : kept ? 30.0f : 6.0f).reduced (0.0f, 5.5f);
        // Maker and model are the first thing to read. When both do not fit, the maker moves down.
        const auto full = fullName (e.def->info); const bool fits = GlyphArrangement::getStringWidth (theme::body(), full) <= t.getWidth() * 1.12f; const auto mode = reverse::startsIn (e.def->info), year = yearOf (e.def->info), under = (fits || e.maker.isEmpty() ? String() : e.maker + ", ") + (mode.isEmpty() ? e.kind : owner.searching() ? mode.substring (0, 1).toUpperCase() + mode.substring (1) : e.kind) + (year.isEmpty() ? String() : String::fromUTF8 (" \xc2\xb7 ") + year); ignoreUnused (alone);
        g.setColour (e.def == now ? theme::accent.brighter (0.25f) : theme::ink); g.setFont (e.def == now ? theme::bodyStrong() : theme::body()); g.drawFittedText (fits ? full : e.model, (under.isNotEmpty() ? t.removeFromTop (t.getHeight() * 0.56f) : t).toNearestInt(), Justification::centredLeft, 1, 0.85f);
        if (under.isNotEmpty()) { g.setColour (theme::faint); g.setFont (theme::caption()); g.drawText (under, t, Justification::centredLeft, true); }
        if (kept && ! lit) star (g, spot (r, 1).getCentre(), true, theme::faint);
        if (lit)
        {
            star (g, spot (r, 2).getCentre(), kept, over == i && part == 2 ? theme::ink : kept ? theme::dim : theme::faint);
            const auto m = spot (r, 1).getCentre(); g.setColour (over == i && part == 1 ? theme::accent : theme::accent.withAlpha (0.86f)); g.fillEllipse (Rectangle<float> (22, 22).withCentre (m)); g.setColour (theme::night);
            g.fillRoundedRectangle (m.x - 5.0f, m.y - 0.9f, 10.0f, 1.8f, 0.9f); g.fillRoundedRectangle (m.x - 0.9f, m.y - 5.0f, 1.8f, 10.0f, 0.9f);
        }
    }
}

String Library::List::getTooltip()
{
    const int i = at ((float) getMouseXYRelative().y); if (i < 0 || owner.rows_[(size_t) i].entry == nullptr) return {};
    if (part == 1) return "Add behind the chosen effect"; if (part == 2) return "Keep in Favorites";
    const auto& info = owner.rows_[(size_t) i].entry->def->info;
    return (fullName (info) + "\n" + whatItIs (info) + "\n" + soundOf (info)).trim();
}

void Library::List::mouseMove (const MouseEvent& e)
{
    const int i = at (e.position.y); int p = 0; if (i >= 0 && owner.rows_[(size_t) i].entry != nullptr) for (int k : { 1, 2 }) if (spot (owner.rows_[(size_t) i], k).contains (e.position)) p = k;
    if (i != over || p != part) { over = i; part = p; repaint(); owner.repaint(); }
    setMouseCursor (i < 0 ? MouseCursor::NormalCursor : p > 0 || owner.rows_[(size_t) i].entry == nullptr ? MouseCursor::PointingHandCursor : MouseCursor::DraggingHandCursor);
}
void Library::List::mouseDown (const MouseEvent& e) { mouseMove (e); held = over; carrying = false; owner.chosen_ = -1; repaint(); }
void Library::List::mouseDrag (const MouseEvent& e)
{
    if (held < 0 || part != 0 || owner.rows_[(size_t) held].entry == nullptr || (! carrying && e.getDistanceFromDragStart() < 6)) return;
    carrying = true; owner.owner_.carry (owner.rows_[(size_t) held].entry->def, e.getEventRelativeTo (&owner.owner_).position);
}
void Library::List::mouseUp (const MouseEvent& e)
{
    const int was = std::exchange (held, -1); const bool carried = std::exchange (carrying, false); repaint(); if (was < 0) return;
    if (carried) { owner.owner_.carry (nullptr, e.getEventRelativeTo (&owner.owner_).position); return; }
    if (at (e.position.y) != was) return;
    const auto r = owner.rows_[(size_t) was]; if (r.type == Row::Type::choice) { owner.owner_.rig.withCab = ! owner.owner_.rig.withCab; repaint(); } else if (r.entry == nullptr) owner.open (r); else if (part == 1) owner.owner_.add (r.entry->def->info.id); else if (part == 2) owner.mark (String (r.entry->def->info.id)); else owner.owner_.pick (r.entry->def->info.id);
}
