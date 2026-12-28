// The drums page. Its subject is the grid of steps: blue is a step that plays, the brighter the
// louder, and beats are apart from each other by space. Above it, what plays: start, the four
// parts, the pattern and the kit. Below it, how the whole kit sounds. The pads to play by hand, the
// mixer and the lists of patterns and kits take the place of the grid while they are open.
#include "../PluginEditor.h"
#include "../device/Material.h"
namespace device { float pressPart (float db); }          // Press.h: how far along a meter

#include <map>
#include <optional>
#include <set>

using namespace juce;

// How a menu gets onto the screen. A test puts its own function here, so that nothing opens.
std::function<void (PopupMenu&, const PopupMenu::Options&, std::function<void (int)>)> showDrumMenu
    = [] (PopupMenu& m, const PopupMenu::Options& o, std::function<void (int)> done) { m.showMenuAsync (o, std::move (done)); };

using theme::ko;
using theme::write;
using ui::text;

namespace
{
using R = Rectangle<float>;
using P = Point<float>;

R     disc (P c, float r)                       { return { c.x - r, c.y - r, r * 2.0f, r * 2.0f }; }
float widthOf (const Font& f, const String& s)  { return GlyphArrangement::getStringWidth (f, s); }
void  pill (Graphics& g, R a, Colour c)         { g.setColour (c); g.fillRoundedRectangle (a, jmin (18.0f, a.getHeight() * 0.5f)); }

// A step that plays: the louder, the brighter. grey: its row is not heard.
Colour hitColour (float loud, bool copy, bool grey)
{
    const float x = (copy ? 0.6f : 1.0f) * (0.26f + 0.74f * loud);
    return grey ? theme::panel.interpolatedWith (Colours::white, 0.10f + 0.18f * x) : theme::panel.interpolatedWith (theme::accent, x).interpolatedWith (Colours::white, copy ? 0.0f : 0.9f * jmax (0.0f, loud - 0.8f));
}

constexpr int kMostColumns = 128;
int barColumns (const mr::DrumPattern& p, int section) { return jlimit (1, kMostColumns, roundToInt (p.meter.quarters() * p.sections[(size_t) section].stepsPerQuarter)); }
int drumColumns (const mr::DrumPattern& p, int section) { return jlimit (1, kMostColumns, p.sections[(size_t) section].bars * barColumns (p, section)); }

// The length of a row that plays nothing yet: the whole part, or as many of its bars as a row can hold.
int wholeRow (const mr::DrumPattern& p, int section)
{
    const int bar = barColumns (p, section), bars = jmax (1, p.sections[(size_t) section].bars); int use = bars;
    while (use > 1 && (use * bar > mr::kDrumSteps || bars % use != 0)) --use;
    return jmin (mr::kDrumSteps, use * bar);
}

// Whether a factory pattern still is as it came. A print of each is enough to tell.
size_t printOf (const mr::DrumPattern& p) { return std::hash<std::string>() (mr::toText (p)); }
bool isOriginal (int i, const mr::DrumPattern& p)
{
    static const auto prints = [] { std::vector<size_t> v; for (auto& x : mr::factoryDrumPatterns()) v.push_back (printOf (x)); return v; }();
    return i < 0 || i >= (int) prints.size() || printOf (p) == prints[(size_t) i];
}

struct Knob { const char* name; const char* tip; int param; bool down = false; };   // param -1: the swing of the pattern. down: a lower value is more of what the name says
const Knob kKnobs[] {
    { "Swing", "Delays every second step. 50% is straight, 66% is a shuffle",          -1 },
    { "Room",  "How much of the room you hear around the drums",                       (int) mr::DrumParam::room },
    { "Level", "Volume of the whole kit",                                              (int) mr::DrumParam::level },
    { "Low",   "Bass of the whole kit, cut or boost",                                  (int) mr::DrumParam::low },
    { "High",  "Treble of the whole kit, cut or boost",                                (int) mr::DrumParam::high },
    { "Compress", "Compression of the whole kit. Turn it up for a tighter, denser sound", (int) mr::DrumParam::compThreshold, true },
    { "Humanize", "Small differences in timing and volume, as if a drummer were playing", (int) mr::DrumParam::humanize } };
constexpr int kNumKnobs = (int) std::size (kKnobs), kAlways = 3; // the first three are always there, the others with the mixer
String volumeText (float db) { return db <= -60.0f ? ko ("Off") : String (db, 1) + " dB"; }                // the lowest notch is silent
String panText (float v)     { const int p = roundToInt (v); return p == 0 ? ko ("Center") : (p < 0 ? ko ("Left ") : ko ("Right ")) + String (std::abs (p)); }
constexpr float kChip = 28.0f;                                   // height of the buttons above a list
float backWidth() { static const float w = 38.0f + widthOf (theme::body(), ko ("Back to steps")); return w; }
constexpr int   kQuiet = 10;                                     // ticks without a block of sound, a third of a second, until the page says so
constexpr size_t kMostBack = 60;                                 // changes of one pattern that can be taken back

// The parts of the pattern. While the chosen one still waits for its bar, a line marks the one that plays.
struct Parts : theme::Segments
{
    int plays = -1;
    void paint (Graphics& g) override
    {
        Segments::paint (g); if (plays < 0) return;
        const float w = ((float) getWidth() - 6.0f) * 0.25f; g.setColour (theme::onText); g.fillRoundedRectangle (R (14.0f, 2.0f).withCentre ({ 3.0f + w * ((float) plays + 0.5f), (float) getHeight() - 7.0f }), 1.0f);
    }
    String getTooltip() override { return ko ("Part ") + String::charToString ((juce_wchar) ('A' + jlimit (0, 3, getMouseXYRelative().x * 4 / jmax (1, getWidth())))) + ko (" of the pattern. Changes at the next bar"); }
};

class DrumPanel : public Panel, public TooltipClient, private KeyListener
{
public:
    explicit DrumPanel (RigEditor&);
    ~DrumPanel() override { owner_.removeKeyListener (this); }
    void resized() override { arrange(); }
    void paint (Graphics&) override;
    void tick() override;
    bool shows (Band what) override { return what == Band::drums; }                       // the click without drums has its key in the line at the foot
    void sync() override { effectsNext_ = false; listen(); snapshot (false); arrange(); repaint(); }
    void mouseDown (const MouseEvent&) override;
    void mouseDrag (const MouseEvent&) override;
    void mouseUp (const MouseEvent&) override;
    void mouseMove (const MouseEvent&) override;
    void mouseExit (const MouseEvent&) override { over_ = 0; overStep_ = { -1, -1 }; repaint(); }
    void aim (P);                                                    // what the mouse is over
    void mouseDoubleClick (const MouseEvent&) override;
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails&) override;
    bool keyPressed (const KeyPress&) override;
    bool keyPressed (const KeyPress& k, Component*) override { return k == KeyPress::spaceKey && isVisible() && keyPressed (k); }      // on its way to the window, wherever the focus is
    String getTooltip() override;

private:
    enum View { steps, pads, mixer, patterns, kits };                // the first three have a segment of their own
    enum Id { kStart = 1, kFill, kPattern, kKit, kClick, kMake, kVar = 10, kKnob = 20, kPad = 100, kMute = 200, kSolo = 300, kFader = 400, kPan = 500,
              kGenre = 600, kBank = 700, kBack = 800, kTempo, kUndo, kRedo, kReset, kCard = 1000, kKitCard = 2000 };
    struct Zone { R r; int id; };
    struct Card { int index; String name, genre, meter, tempo; std::vector<std::array<int, 3>> dots; int columns = 16; };      // dots: row, step, velocity
    struct Track { bool mute = false, solo = false; float level = 0.0f, pan = 0.0f; };
    struct Drag { int id = 0, t = -1, i = -1, mode = 0; float from = 0.0f; P at; bool wasOn = false; uint8 velocity = 0; };
    using Kept = std::shared_ptr<const mr::DrumPattern>;             // 43 KB each: not on the stack, and not copied around
    struct Change { Kept pattern; uint64_t rows = 0; int part = 0; };                                   // a pattern as it was. rows: see chosen_
    struct History { std::vector<Change> back, ahead; Kept now; int kind = 0; uint32 time = 0; };
    struct Hand { Change was; int index = -1, kind = 0; };

    template <typename Fn> auto drums (Fn&& fn) { return owner_.rig.edit ([&] (mr::Engine& x) { return fn (x.drums()); }); }
    void snapshot (bool mine = true);                                // mine: called right after a change that was made here
    void measure();                                                  // how long the rows are and how many columns they need
    void deal();                                                     // the cards of the pattern list
    void arrange();
    void arrangeSteps();
    void arrangePatterns();
    void show (View v) { view_ = view_ == v ? steps : v; tabs_.choose (view_ <= mixer ? (int) view_ : -1); if (view_ == patterns) deal(); scroll_ = 0.0f; arrange(); if (view_ == patterns) showChosen(); repaint(); }
    void showChosen();
    void add (R r, int id) { zones_.push_back ({ r, id }); }
    int  zoneAt (P) const;
    R    zone (int id) const { for (auto& z : zones_) if (z.id == id) return z.r; return {}; }
    Colour field (int id) const { return theme::field (over_ == id, drag_.id == id); }
    R    stepRect (int row, int i) const;
    std::pair<int, int> stepAt (P, bool clampRow = false) const;
    void press();                                                    // the start of anything that is done on the page
    void act (int id, P);
    void startStop();
    void setStep (int t, int i, mr::DrumStep);
    void stepMenu (int t, int i);

    // Every change of a pattern lies between begin() and keep() and is one step back, however
    // long the gesture was. Changes of the same kind right after each other count as one.
    Kept copyOf (int pattern) { return drums ([&] (mr::DrumMachine& d) { return std::make_shared<const mr::DrumPattern> (d.pattern (pattern)); }); }
    void begin (int kind = 0);
    void keep();
    void letGo();                                                    // another pattern or part has come: the hand lets go of the old one
    void travel (bool back);
    void restore();
    const History* history() const { const auto it = histories_.find (p_); return it == histories_.end() ? nullptr : &it->second; }
    bool canUndo() const { const auto* h = history(); return h != nullptr && ! h->back.empty(); }
    bool canRedo() const { const auto* h = history(); return h != nullptr && ! h->ahead.empty(); }
    uint64_t rowBit (int t) const { return (uint64_t) 1 << (v_ * mr::kDrumTracks + t); }

    // The meter of the processor load moves with every block of sound. When it stands still, no sound is running.
    bool listen() { const float now = owner_.rig.meters().cpu.load(); const bool moves = ! exactlyEqual (now, load_); load_ = now; if (moves) { quiet_ = 0; sent_ = false; } return moves; }
    bool silent() const { return quiet_ >= kQuiet; }
    template <typename Fn> bool ask (Fn&&);                          // for what the next block of sound will do
    void sayWhy();
    double tempoNow() const { return (silent() && ownClock_) || st_.bpm <= 1.0 ? rigBpm_ * feel_ : st_.bpm; }
    // The preset's tempo is not the pattern's, and it is ours to set.
    bool offersTempo() const { return p_ >= 0 && ownClock_ && foreign_ < 6 && std::abs (rigBpm_ - pat_.bpm) >= 0.5; }
    float knob01 (int k) const;
    void setKnob (int k, float x01);
    String knobText (int k) const;
    const mr::DrumSection& sec() const { return pat_.sections[(size_t) v_]; }
    int trackLength (int t) const { return length_[(size_t) t]; }
    bool runsThrough (int t) const { return columns_ % trackLength (t) != 0; }                          // against the bar, see the K! lines of the factory patterns
    int columnNow (int t) const { return runsThrough (t) ? step_ % trackLength (t) : now_; }            // where the light of a row is
    bool swings() const { return sec().stepsPerQuarter % 3 != 0; }                                      // triplets have no straight off-beats that could be late

    bool anySolo() const { for (auto& t : tracks_) if (t.solo) return true; return false; }
    bool heard (int t) const { return ! tracks_[(size_t) t].mute && (tracks_[(size_t) t].solo || ! anySolo()); }

    void paintBar (Graphics&);
    void paintFoot (Graphics&);
    void paintButton (Graphics&, int id, const String&, bool on = false, bool can = true);
    void paintKnob (Graphics&, int k);
    void paintSmall (Graphics&, int id);
    void paintGridLayer (Graphics&);
    void paintScroll (Graphics&, float shown, float at);
    void paintSteps (Graphics&);
    void paintPads (Graphics&);
    void paintPatterns (Graphics&);
    void paintKits (Graphics&);
    void paintMixer (Graphics&);

    RigEditor& owner_;
    Parts parts_;
    theme::Segments tabs_;
    std::vector<Zone> zones_;
    std::vector<Card> cards_;
    StringArray genres_;
    int genre_ = -1;
    mr::DrumPattern pat_;
    mr::DrumStatus st_;
    int p_ = -1, v_ = 0, kit_ = 0;
    bool metronome_ = false;
    std::array<Track, mr::kDrumTracks> tracks_ {};
    std::array<uint32_t, mr::kNumDrumSounds> counts_ {};
    std::array<float, mr::kNumDrumSounds> energy_ {};                // the light of the last stroke
    std::array<float, (size_t) mr::DrumParam::count> params_ {};
    std::array<std::array<float, kMostColumns>, mr::kDrumTracks> pop_ {};     // the light a step keeps for a moment
    std::vector<float> offset_;                                      // gaps before every column
    std::vector<int> beatOf_;
    std::array<int, mr::kDrumTracks> length_ {};                     // steps of a row before it repeats
    std::map<int, uint64_t> chosen_;                                 // for each pattern the rows whose length was picked from the menu, see rowBit()
    std::map<int, History> histories_;
    std::optional<Hand> held_;                                       // the pattern before the change that is going on
    bool edited_ = false;                                            // a factory pattern that is not as it came
    bool effectsNext_ = false;                                       // the tempo was the last thing changed here. It belongs to the undo of the window
    bool wentBack_ = false;                                          // "Back to steps" was pressed: the second click of a double-click must not hit what lies there now
    float load_ = -1.0f; int quiet_ = 0; bool sent_ = false;         // sent_: something waits for the next block of sound
    double rigBpm_ = 120.0, feel_ = 1.0; bool ownClock_ = true, offered_ = false; int foreign_ = 0, shownBpm_ = 0;
    material::Spring shake_;                                         // Play says no
    int columns_ = 16, rows_ = 8, now_ = -1, step_ = -1;             // now_: the column, step_: counted since the part began
    bool ending_ = false;                                            // Stop was pressed, the ending is on its way
    float scroll_ = 0.0f, scrollMax_ = 0.0f, columnWidth_ = 20.0f, rowHeight_ = 24.0f;
    int first_ = 0;
    View view_ = steps;
    R bar_, body_, foot_, grid_, head_, ruler_;
    Image layer_; bool layerDirty_ = true; float layerScale_ = 0.0f;
    bool wasRunning_ = false;
    int over_ = 0; std::pair<int, int> overStep_ { -1, -1 };
    Drag drag_;
};

DrumPanel::DrumPanel (RigEditor& o) : owner_ (o)
{
    setWantsKeyboardFocus (true);                                    // for the keys in keyPressed(). All others go on to the window
    owner_.addKeyListener (this);
    parts_.setItems ({ "A", "B", "C", "D" }); parts_.setTitle (ko ("Part")); parts_.onPick = [this] (int i) { press(); act (kVar + i, {}); drag_ = {}; };
    tabs_.setItems ({ ko ("Steps"), ko ("Pads"), ko ("Mixer") }); tabs_.setTooltip (ko ("Steps: write the pattern. Pads: play the sounds by hand. Mixer: volume, pan, mute and solo for every sound"));
    tabs_.onPick = [this] (int i) { press(); drag_ = {}; if (view_ != i) show ((View) i); }; tabs_.choose (steps);
    for (auto* s : { (theme::Segments*) &parts_, &tabs_ }) { s->setMouseCursor (MouseCursor::PointingHandCursor); addAndMakeVisible (s); }
    drums ([&] (mr::DrumMachine& d)
    {
        if (d.selectedPattern() < 0 && d.numPatterns() > 0) d.selectPattern (0);
        for (int i = 0; i < mr::kNumDrumSounds; ++i) counts_[(size_t) i] = d.hitCount (i);
    });
    deal(); snapshot();
}

// The list opens where the pattern in use is.
void DrumPanel::showChosen()
{
    const auto z = zone (kCard + jmax (0, p_)); if (z.isEmpty() || z.getBottom() <= grid_.getBottom()) return;
    scroll_ = jlimit (0.0f, scrollMax_, z.getCentreY() - grid_.getCentreY()); arrange();
}

void DrumPanel::deal()
{
    cards_.clear(); genres_.clear();
    drums ([&] (mr::DrumMachine& d)
    {
        for (int i = 0; i < d.numPatterns(); ++i)
        {
            const auto p = d.pattern (i); Card c; c.index = i; c.name = text (p.name); c.genre = text (p.genre);
            c.meter = text (mr::drumMeterToText (p.meter)).upToFirstOccurrenceOf (":", false, false); c.tempo = String (roundToInt (p.bpm)) + " BPM";
            c.columns = jmin (32, drumColumns (p, 0)); int row = 0;
            for (auto& t : p.sections[0].tracks)
            {
                if (t.silent() || row > 3) continue;
                for (int s = 0; s < c.columns; ++s) if (const int vel = t.steps[(size_t) (s % jmax (1, t.length))].velocity; vel > 0) c.dots.push_back ({ row, s, vel });
                ++row;
            }
            genres_.addIfNotAlreadyThere (c.genre); cards_.push_back (std::move (c));
        }
    });
    if (genre_ >= genres_.size()) genre_ = -1;
}

void DrumPanel::snapshot (bool mine)
{
    bool changed = false; rigBpm_ = owner_.rig.edit ([] (mr::Engine& e) { return e.state().bpm; });
    drums ([&] (mr::DrumMachine& d)
    {
        // Changed under the hand by somebody else, as when a DAW loads a project: the hand lets go, and there is nothing of its own to undo.
        if (! mine && held_ && ! (d.pattern (p_) == pat_)) { held_.reset(); letGo(); }
        const int p = d.selectedPattern(), v = d.variation(); if (p != p_ || v != v_) letGo();
        st_ = d.status(); if (silent()) st_.running = st_.armed = false;
        kit_ = d.selectedKit(); metronome_ = d.metronome(); ownClock_ = d.clock() == mr::DrumMachine::Clock::rig; feel_ = d.feel() == mr::DrumMachine::Feel::half ? 0.5 : d.feel() == mr::DrumMachine::Feel::twice ? 2.0 : 1.0;
        auto now = p >= 0 ? d.pattern (p) : mr::DrumPattern::blank();
        if (p != p_ || v != v_ || ! (now == pat_)) { p_ = p; v_ = v; pat_ = std::move (now); changed = layerDirty_ = true; }
        measure();
        for (int t = 0; t < mr::kDrumTracks; ++t)
        {
            const int s = sec().tracks[(size_t) t].sound; auto& k = tracks_[(size_t) t]; const Track before = k;
            k = { d.muted (t), d.soloed (t), d.get (s, mr::DrumVoiceParam::level), d.get (s, mr::DrumVoiceParam::pan) };
            if (before.mute != k.mute || before.solo != k.solo) layerDirty_ = true;
        }
        for (size_t i = 0; i < params_.size(); ++i) params_[i] = d.get ((mr::DrumParam) i);
        for (int s = 0; s < mr::kNumDrumSounds; ++s)
            if (const auto c = d.hitCount (s); c != counts_[(size_t) s])
            {
                counts_[(size_t) s] = c; const float vel = jlimit (0.25f, 1.0f, d.hitVelocity (s));
                energy_[(size_t) s] = vel;
            }
    });
    parts_.choose (v_); for (int i = 0; i < 4; ++i) parts_.setStrong (i, pat_.sections[(size_t) i].bars > 0);
    if (const int plays = st_.running && st_.variation != v_ ? st_.variation : -1; plays != parts_.plays) { parts_.plays = plays; parts_.repaint(); }
    if (! changed) return;
    edited_ = ! isOriginal (p_, pat_);
    // Not changed on this page: a project was opened. What could be taken back is not there any more.
    if (! held_) if (const auto h = histories_.find (p_); h != histories_.end() && ! (*h->second.now == pat_)) histories_.erase (h);
    arrange();                                                       // whoever asked: the columns on the page are those of the part in view
}

// An empty row comes from the factory with 16 steps, whatever the metre is. In a bar of 12 or 26
// it would run against the others, so it takes the length of the part with its first step.
void DrumPanel::measure()
{
    const int bar = barColumns (pat_, v_), part = drumColumns (pat_, v_), whole = wholeRow (pat_, v_); int most = part; const auto known = chosen_.find (p_); const uint64_t picked = known == chosen_.end() ? 0 : known->second;
    for (int t = 0; t < mr::kDrumTracks; ++t)
    {
        const auto& tr = sec().tracks[(size_t) t]; const bool open = tr.length == mr::DrumTrack {}.length && tr.silent() && (picked & rowBit (t)) == 0;
        const int len = open ? whole : jlimit (1, mr::kDrumSteps, tr.length); if (len != length_[(size_t) t]) { length_[(size_t) t] = len; layerDirty_ = true; }
        most = jmax (most, len);
    }
    columns_ = most > part ? jmin (kMostColumns, (most + bar - 1) / bar * bar) : part;                  // a longer row shows all its steps
}

void DrumPanel::tick()
{
    const auto oldPattern = p_; const int oldKit = kit_, oldV = v_, oldBeat = st_.running ? st_.beat : -1; const bool before = silent(); const float oldPress = st_.gainReductionDb;
    if (! listen() && quiet_ < kQuiet && ++quiet_ == kQuiet && std::exchange (sent_, false))
    {
        // Pressed just as the sound went away. Neither the drums nor a stroke may play by themselves when it comes back.
        drums ([] (mr::DrumMachine& d) { d.forgetHits(); if (! d.status().armed) d.stop(); }); sayWhy();
    }
    snapshot (false);
    const bool here = st_.running && st_.pattern == p_ && st_.section == v_;
    const int step = here ? (int) std::fmod (jmax (0.0, st_.position) * sec().stepsPerQuarter + 1.0e-6, 1.0e9) : -1, now = step < 0 ? -1 : step % columns_; if (! st_.armed) ending_ = false;
    const bool played = st_.running != wasRunning_; wasRunning_ = st_.running; bool move = step != step_ || (st_.running ? st_.beat : -1) != oldBeat, bar = silent() != before;
    if (const int bpm = roundToInt (tempoNow()); bpm != shownBpm_) { shownBpm_ = bpm; bar = true; }
    foreign_ = ! silent() && std::abs (st_.bpm - rigBpm_ * feel_) > 0.05 ? jmin (6, foreign_ + 1) : 0;                    // a host sets the tempo
    if (const bool offer = offersTempo(); offer != offered_) { offered_ = offer; if (view_ == patterns) { arrange(); move = true; } }
    now_ = now;
    if (std::exchange (step_, step) != step && step >= 0)
        for (int t = 0; t < mr::kDrumTracks; ++t) if (const int vel = sec().tracks[(size_t) t].steps[(size_t) (step % trackLength (t))].velocity; vel > 0) pop_[(size_t) t][(size_t) columnNow (t)] = 0.4f + 0.6f * (float) vel / 127.0f;
    const auto fade = [&] (float& x, float k) { if (x > 0.0f) { x *= k; if (x < 0.02f) x = 0.0f; move = true; } };
    for (auto& e : energy_) fade (e, 0.84f);
    for (auto& row : pop_) for (auto& e : row) fade (e, 0.76f);
    bar |= shake_.moving(); shake_.step (1.0f / 30.0f);
    if (p_ != oldPattern || v_ != oldV || kit_ != oldKit || played) { repaint(); return; }
    if (bar) repaint (bar_.expanded (8.0f).toNearestInt());
    if (std::abs (st_.gainReductionDb - oldPress) > 0.05f) for (int k = 0; k < kNumKnobs; ++k) if (kKnobs[k].param == (int) mr::DrumParam::compThreshold && ! zone (kKnob + k).isEmpty()) repaint (zone (kKnob + k).expanded (2.0f).toNearestInt());
    if ((move && view_ <= mixer) || layerDirty_) repaint (body_.expanded (8.0f).toNearestInt());
}

// --- layout ---------------------------------------------------------------------------------------------------

void DrumPanel::arrange()
{
    // A large window gives the page more space around it, not larger controls.
    using namespace theme::space; zones_.clear(); layerDirty_ = true; scrollMax_ = 0.0f;
    auto a = getLocalBounds().withSizeKeepingCentre (jmin (getWidth(), 1560), jmin (getHeight(), 900)).toFloat(); if (a.getWidth() < 200.0f || a.getHeight() < 120.0f) return;
    const bool wide = a.getWidth() > 1180.0f, tall = a.getHeight() > 640.0f; const float gap = tall ? xl : l;
    bar_ = a.removeFromTop (theme::control); a.removeFromTop (gap); foot_ = a.removeFromBottom (40.0f); a.removeFromBottom (gap); body_ = a;
    auto b = bar_; const auto skip = [&b] (float w) { b.removeFromLeft (w); };
    add (b.removeFromLeft (wide ? 104.0f : 92.0f), kStart); skip (s); parts_.setBounds (b.removeFromLeft (wide ? 176.0f : 140.0f).toNearestInt()); skip (s); add (b.removeFromLeft (56.0f), kFill); skip (gap);
    tabs_.setBounds (b.removeFromRight (wide ? 228.0f : 192.0f).toNearestInt()); b.removeFromRight (gap);
    const float kit = jmin (240.0f, b.getWidth() * 0.42f); add (b.removeFromLeft (jmin (380.0f, b.getWidth() - kit - s)), kPattern); skip (s); add (b.removeFromLeft (kit), kKit);
    auto f = foot_; add (f.removeFromRight (104.0f).withSizeKeepingCentre (104.0f, theme::control), kClick);
    for (int k = 0; k < (view_ == mixer ? kNumKnobs : kAlways); ++k) { add (f.removeFromLeft (104.0f), kKnob + k); f.removeFromLeft (s); }

    measure();
    if (view_ == steps) arrangeSteps();
    else if (view_ == patterns) arrangePatterns();
    else if (view_ == pads)
    {
        const float w = jmin (150.0f, (body_.getHeight() - 3.0f * m) * 0.25f, (body_.getWidth() - 3.0f * m) * 0.25f); const auto c = body_.withSizeKeepingCentre (4.0f * w + 3.0f * m, 4.0f * w + 3.0f * m);
        for (int i = 0; i < 16; ++i) add ({ c.getX() + (w + m) * (float) (i % 4), c.getY() + (w + m) * (float) (3 - i / 4), w, w }, kBank + i);
    }
    else if (view_ == kits)
    {
        auto c = body_; add (c.removeFromTop (kChip).withWidth (backWidth()), kBack); c.removeFromTop (l);
        const int n = mr::DrumMachine::numKits(), perRow = jlimit (1, n, (int) ((c.getWidth() + m) / 240.0f)), rows = (n + perRow - 1) / perRow; const float w = (c.getWidth() + m) / (float) perRow, h = jmin (108.0f, (c.getHeight() + m) / (float) rows);
        for (int i = 0; i < n; ++i) add ({ c.getX() + w * (float) (i % perRow), c.getY() + h * (float) (i / perRow), w - m, h - m }, kKitCard + i);
    }
    else
    {
        const float w = body_.getWidth() / (float) mr::kDrumTracks, high = jmin (body_.getHeight(), 500.0f);
        for (int t = 0; t < mr::kDrumTracks; ++t)
        {
            auto c = R (body_.getX() + w * (float) t, body_.getY(), w, high); c.removeFromTop (36.0f);
            const auto ms = c.removeFromBottom (kChip).withSizeKeepingCentre (2.0f * kChip, kChip); add (ms.withWidth (kChip), kMute + t); add (ms.withTrimmedLeft (kChip), kSolo + t);
            add (c.removeFromTop (56.0f), kPan + t); c.removeFromTop (s); c.removeFromBottom (s); add (c, kFader + t);
        }
    }
}

void DrumPanel::arrangeSteps()
{
    using namespace theme::space; auto c = body_; ruler_ = c.removeFromTop (kChip); c.removeFromTop (xs);
    rows_ = jlimit (1, mr::kDrumTracks, (int) (c.getHeight() / kChip)); rowHeight_ = jmin (44.0f, c.getHeight() / (float) rows_); c = c.withHeight (rowHeight_ * (float) rows_);
    scrollMax_ = (float) (mr::kDrumTracks - rows_); scroll_ = jlimit (0.0f, scrollMax_, scroll_); first_ = roundToInt (scroll_);
    head_ = c.removeFromLeft (164.0f); if (scrollMax_ > 0.0f) c.removeFromRight (m); grid_ = c;
    for (int row = 0; row < rows_; ++row)
    {
        const int t = row + first_; auto h = head_.withY (head_.getY() + rowHeight_ * (float) row).withHeight (rowHeight_); h.removeFromRight (m);
        add (h.removeFromRight (kChip).withSizeKeepingCentre (kChip, kChip), kSolo + t); add (h.removeFromRight (kChip).withSizeKeepingCentre (kChip, kChip), kMute + t); add (h, kPad + t);
    }
    // Undo, redo and the way back to the original: above the names, as soon as there is something to take back.
    if (auto h = ruler_; edited_ || canUndo() || canRedo())
    {
        add (h.removeFromLeft (kChip), kUndo); h.removeFromLeft (xs); add (h.removeFromLeft (kChip), kRedo); h.removeFromLeft (xs);
        if (edited_) add (h.removeFromLeft (60.0f), kReset);
    }
    // Where the beats begin. A group of them stands a little apart, a bar twice as far.
    beatOf_.assign ((size_t) columns_, -1); offset_.assign ((size_t) columns_, 0.0f);
    const float per = 4.0f / (float) pat_.meter.unit * (float) sec().stepsPerQuarter; std::vector<int> starts; int unit = 0;
    for (auto n : pat_.meter.groups) { if (n == 0) break; starts.push_back (unit); unit += n; }
    const float gap = columns_ > 48 ? xs : columns_ > 20 ? s : m; float sum = 0.0f;
    for (int i = 0; i < columns_; ++i)
    {
        const float u = (float) i / per; const int whole = roundToInt (u), inBar = whole % jmax (1, pat_.meter.beats);
        if (std::abs (u - (float) whole) < 0.01f) { beatOf_[(size_t) i] = whole; if (i > 0 && std::find (starts.begin(), starts.end(), inBar) != starts.end()) sum += inBar == 0 ? 2.0f * gap : gap; }
        offset_[(size_t) i] = sum;
    }
    columnWidth_ = (grid_.getWidth() - sum) / (float) columns_;
    if (sec().bars == 0) add (grid_.withSizeKeepingCentre (136.0f, theme::control).translated (0.0f, 24.0f), kMake);
}

void DrumPanel::arrangePatterns()
{
    using namespace theme::space; auto c = body_; add ({ c.getX(), c.getY(), backWidth(), kChip }, kBack); float x = c.getX() + backWidth() + l, y = c.getY(); const float left = x;
    for (int i = -1; i < genres_.size(); ++i)
    {
        const float w = 20.0f + widthOf (theme::bodyStrong(), i < 0 ? ko ("All") : genres_[i]);
        if (x + w > c.getRight()) { x = left; y += kChip + xs; }
        add ({ x, y, w, kChip }, kGenre + i + 1); x += w + xs;
    }
    c.setTop (y + kChip + l); grid_ = c; c.removeFromRight (l); constexpr float high = 100.0f; const int n = jmax (1, (int) ((c.getWidth() + m) / 230.0f)); const float w = (c.getWidth() + m) / (float) n; int k = 0;
    for (auto& card : cards_) if (genre_ < 0 || card.genre == genres_[genre_])
    {
        const R z (c.getX() + w * (float) (k % n), c.getY() + high * (float) (k / n) - scroll_, w - m, high - m);
        if (card.index == p_ && offersTempo()) { const float tw = 24.0f + widthOf (theme::body(), ko ("Set ") + card.tempo); add ({ z.getRight() - s - tw, z.getBottom() - s - kChip, tw, kChip }, kTempo); }
        add (z, kCard + card.index); ++k;
    }
    scrollMax_ = jmax (0.0f, high * (float) ((k + n - 1) / n) - m - c.getHeight());
    if (scroll_ > scrollMax_) { scroll_ = scrollMax_; arrange(); }
}

int DrumPanel::zoneAt (P p) const
{
    for (auto& z : zones_) if (z.r.contains (p) && ((z.id != kTempo && z.id < kCard) || z.id >= kKitCard || grid_.contains (p))) return z.id;
    return 0;
}

R DrumPanel::stepRect (int row, int i) const
{
    if (offset_.empty()) return {};
    i = jlimit (0, (int) offset_.size() - 1, i);
    return R (grid_.getX() + columnWidth_ * (float) i + offset_[(size_t) i], grid_.getY() + rowHeight_ * (float) row, columnWidth_, rowHeight_).reduced (jmin (2.0f, columnWidth_ * 0.09f), 2.0f);
}

std::pair<int, int> DrumPanel::stepAt (P p, bool clampRow) const
{
    if (view_ != steps || zones_.empty() || sec().bars == 0 || (! clampRow && ! grid_.contains (p))) return { -1, -1 };
    const int row = jlimit (0, rows_ - 1, (int) ((p.y - grid_.getY()) / rowHeight_)); int best = 0;
    for (int i = 0; i < (int) offset_.size(); ++i) if (p.x >= grid_.getX() + columnWidth_ * (float) i + offset_[(size_t) i] - 2.0f) best = i;
    return { row + first_, best };
}

// --- playing and editing --------------------------------------------------------------------------------------

void DrumPanel::begin (int kind)
{
    keep(); if (p_ < 0) return;
    const auto known = chosen_.find (p_); held_ = Hand { { copyOf (p_), known == chosen_.end() ? 0 : known->second, v_ }, p_, kind };
}

void DrumPanel::keep()
{
    if (! held_) return;
    auto hand = std::move (*held_); held_.reset(); auto now = copyOf (hand.index); if (*now == *hand.was.pattern) return;
    auto& h = histories_[hand.index]; const uint32 time = Time::getMillisecondCounter();
    if (h.now != nullptr && ! (*h.now == *hand.was.pattern)) h = {};
    if (hand.kind == 0 || hand.kind != h.kind || h.back.empty() || time - h.time > 1200) h.back.push_back (std::move (hand.was));
    if (h.back.size() > kMostBack) h.back.erase (h.back.begin());
    h.ahead.clear(); h.now = std::move (now); h.kind = hand.kind; h.time = time; effectsNext_ = false; arrange(); repaint();
}

void DrumPanel::letGo()
{
    keep(); if (drag_.t >= 0 || drag_.id == kKnob) drag_ = {};
}

void DrumPanel::travel (bool back)
{
    letGo(); const auto it = histories_.find (p_); auto* from = it == histories_.end() ? nullptr : back ? &it->second.back : &it->second.ahead;
    if (from == nullptr || from->empty()) { owner_.message (back ? ko ("Nothing to undo in this pattern") : ko ("Nothing to redo in this pattern")); return; }
    auto& h = it->second; auto c = std::move (from->back()); from->pop_back();
    (back ? h.ahead : h.back).push_back ({ std::move (h.now), chosen_[p_], c.part }); chosen_[p_] = c.rows; h.kind = 0;
    drums ([&] (mr::DrumMachine& d) { d.setPattern (p_, *c.pattern); }); h.now = copyOf (p_);
    snapshot(); if (view_ == patterns) deal(); arrange(); repaint();
    if (c.part != v_) owner_.message ((back ? ko ("Undone in part ") : ko ("Redone in part ")) + String::charToString ((juce_wchar) ('A' + c.part)));
}

void DrumPanel::restore()
{
    begin(); chosen_.erase (p_); drums ([&] (mr::DrumMachine& d) { d.restorePattern (p_); }); snapshot(); keep(); arrange(); repaint();
    owner_.message (ko ("This is the original pattern again. Undo brings your changes back"));
}

void DrumPanel::setStep (int t, int i, mr::DrumStep s)
{
    drums ([&] (mr::DrumMachine& d)
    {
        if (p_ < 0) return;
        if (const int len = trackLength (t); len != sec().tracks[(size_t) t].length) d.setTrackLength (p_, v_, t, len);
        d.setStep (p_, v_, t, i % trackLength (t), s);
    });
    snapshot(); repaint();
}

void DrumPanel::stepMenu (int t, int i)
{
    auto s = sec().tracks[(size_t) t].steps[(size_t) (i % trackLength (t))]; const int len = trackLength (t);
    PopupMenu m; m.addSectionHeader (ko ("Hits in this step")); for (int r : { 1, 2, 3, 4, 6, 8 }) m.addItem (100 + r, String (r) + (r == 1 ? ko (" hit") : ko (" hits")), true, s.velocity > 0 && s.ratchet == r);
    m.addSectionHeader (ko ("How often it plays")); for (int c : { 100, 75, 50, 25, 10 }) m.addItem (200 + c, c == 100 ? ko ("Every time") : String (c) + ko ("% of the time"), true, s.velocity > 0 && s.probability == c);
    PopupMenu time; for (int h : { -40, -20, 0, 20, 40 }) time.addItem (400 + h, h == 0 ? ko ("On time") : String (std::abs (h)) + (h < 0 ? ko ("% early") : ko ("% late")), true, s.velocity > 0 && s.shift == h);
    m.addSeparator(); m.addSubMenu (ko ("Timing"), time);
    std::set<int> lengths { 3, 4, 5, 6, 7, 8, 12, 16, 24, 32, 48, 64, wholeRow (pat_, v_), len };
    PopupMenu l; for (int n : lengths) if (n > 2 || n == len) l.addItem (500 + n, String (n) + (n == 1 ? ko (" step") : ko (" steps")), true, len == n); m.addSubMenu (ko ("Row length"), l);
    m.addSeparator(); if (s.velocity > 0) m.addItem (1, ko ("Clear this step")); m.addItem (2, ko ("Clear the row"), ! sec().tracks[(size_t) t].silent());
    m.addSeparator(); m.addItem (3, ko ("Undo the last change"), canUndo()); m.addItem (4, ko ("Restore the original pattern"), edited_);
    const auto r = stepRect (t - first_, i).toNearestInt(); Component::SafePointer<DrumPanel> safe (this); const Kept was = std::make_shared<const mr::DrumPattern> (pat_);
    showDrumMenu (m, PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (r)), [safe, t, i, s, was, p = p_, v = v_] (int choice) mutable
    {
        if (safe == nullptr || choice == 0) return;
        safe->snapshot (false); if (safe->p_ != p || safe->v_ != v) { safe->owner_.message (ko ("Another part came up meanwhile. Nothing was changed")); return; }
        if (! (safe->pat_ == *was)) { safe->owner_.message (ko ("The pattern has changed meanwhile. Your choice was not used")); return; }
        if (choice == 3) { safe->travel (true); return; }
        if (choice == 4) { safe->restore(); return; }
        safe->begin();
        if (choice == 2) { safe->drums ([&] (mr::DrumMachine& d) { for (int k = 0; k < mr::kDrumSteps; ++k) d.setStep (p, v, t, k, {}); }); safe->snapshot(); safe->keep(); safe->repaint(); return; }
        if (choice > 500) { safe->chosen_[p] |= safe->rowBit (t); safe->drums ([&] (mr::DrumMachine& d) { d.setTrackLength (p, v, t, choice - 500); }); safe->snapshot(); safe->keep(); safe->arrange(); safe->repaint(); return; }
        if (choice == 1) s = {}; else if (s.velocity == 0) s.velocity = 100;
        if (choice >= 360) s.shift = (int8_t) (choice - 400); else if (choice > 200) s.probability = (uint8_t) (choice - 200); else if (choice > 100) s.ratchet = (uint8_t) (choice - 100);
        safe->setStep (t, i, s); safe->keep();
    });
}

float DrumPanel::knob01 (int k) const
{
    if (kKnobs[k].param < 0) return jlimit (0.0f, 1.0f, (pat_.swing - 50.0f) / 30.0f);
    const auto& s = mr::DrumMachine::spec ((mr::DrumParam) kKnobs[k].param);
    const float x = std::pow (jlimit (0.0f, 1.0f, (params_[(size_t) kKnobs[k].param] - s.min) / (s.max - s.min)), s.skew); return kKnobs[k].down ? 1.0f - x : x;
}
void DrumPanel::setKnob (int k, float x)
{
    x = jlimit (0.0f, 1.0f, x); if (kKnobs[k].down) x = 1.0f - x;
    drums ([&] (mr::DrumMachine& d)
    {
        if (kKnobs[k].param < 0) { if (p_ >= 0) d.setSwing (p_, 50.0f + 30.0f * x, pat_.swingUnit); return; }
        const auto& s = mr::DrumMachine::spec ((mr::DrumParam) kKnobs[k].param); d.set ((mr::DrumParam) kKnobs[k].param, s.min + (s.max - s.min) * std::pow (x, 1.0f / s.skew));
    });
    snapshot(); repaint();
}
String DrumPanel::knobText (int k) const
{
    if (kKnobs[k].param < 0) return String (roundToInt (pat_.swing)) + "%";
    const auto p = (mr::DrumParam) kKnobs[k].param; const float v = params_[(size_t) kKnobs[k].param];
    if (kKnobs[k].down) return String (roundToInt (100.0f * knob01 (k))) + "%";
    return p == mr::DrumParam::room || p == mr::DrumParam::humanize ? String (roundToInt (v)) + "%" : p == mr::DrumParam::level ? volumeText (v) : String (v, 1) + " dB";
}

void DrumPanel::sayWhy()
{
    shake_.velocity = 260.0f;
    owner_.message (RigProcessor::standalone() ? ko ("No sound is running. Choose an audio device in Settings") : ko ("No sound is running. Press play in your DAW or arm the track"));
}

// The machine keeps what it is told until the next block of sound. Without sound it would all happen later, by itself.
template <typename Fn> bool DrumPanel::ask (Fn&& fn)
{
    listen(); if (silent()) { sayWhy(); return false; }
    drums (fn); listen(); sent_ = true; return true;                 // only a block after this look at the meter has surely taken it
}

void DrumPanel::startStop() { if (ask ([] (auto& d) { d.toggle(); })) ending_ = st_.running && ! ending_; }

void DrumPanel::press() { wentBack_ = effectsNext_ = false; keep(); drag_ = {}; }

void DrumPanel::act (int id, P at)
{
    if (id == kStart) startStop();
    else if (id == kFill) { if (st_.running) ask ([] (auto& d) { d.fill(); }); }
    else if (id == kBack) { show (view_); wentBack_ = true; }
    else if (id == kUndo) travel (true);
    else if (id == kRedo) travel (false);
    else if (id == kReset) restore();
    else if (id == kTempo) { owner_.rig.edit ([&] (mr::Engine& x) { x.setTempo (pat_.bpm); }); effectsNext_ = true; owner_.message (ko ("The tempo is now ") + String (roundToInt (pat_.bpm)) + " BPM"); }
    else if (id == kClick) drums ([] (auto& d) { d.setMetronome (! d.metronome()); });
    else if (id == kPattern) show (patterns);
    else if (id == kKit) show (kits);
    else if (id == kMake) { begin(); drums ([&] (auto& d) { auto p = pat_; p.sections[(size_t) v_] = p.sections[0]; if (p_ >= 0) d.setPattern (p_, p); }); snapshot(); keep(); }
    else if (id >= kVar && id < kVar + 4) drums ([&] (auto& d) { d.setVariation (id - kVar); });
    else if ((id >= kPad && id < kPad + 100) || (id >= kBank && id < kBank + 16))
    {
        const auto z = zone (id); const int sound = id >= kBank ? id - kBank : sec().tracks[(size_t) (id - kPad)].sound;
        const float far = jlimit (0.0f, 1.0f, id >= kBank ? at.getDistanceFrom (z.getCentre()) / (z.getHeight() * 0.6f) : 0.2f);
        if (ask ([&] (auto& d) { d.hit (sound, 1.0f - 0.55f * far); })) energy_[(size_t) sound] = 1.0f;
    }
    else if (id >= kMute && id < kMute + 100) drums ([&] (auto& d) { d.setMute (id - kMute, ! d.muted (id - kMute)); });
    else if (id >= kSolo && id < kSolo + 100) drums ([&] (auto& d) { d.setSolo (id - kSolo, ! d.soloed (id - kSolo)); });
    else if (id >= kGenre && id < kGenre + 100) { genre_ = id - kGenre - 1; scroll_ = 0.0f; arrange(); }
    else if (id >= kCard && id < kKitCard) { drums ([&] (auto& d) { d.selectPattern (id - kCard, true); }); }
    else if (id >= kKitCard) drums ([&] (auto& d) { d.selectKit (id - kKitCard); });
    snapshot(); if (id >= kVar) arrange(); repaint();
}

void DrumPanel::mouseDown (const MouseEvent& e)
{
    if (e.getNumberOfClicks() > 1 && wentBack_) return;
    press(); drag_.at = e.position;
    if (const int id = zoneAt (e.position); id != 0)
    {
        drag_.id = id;
        if (id >= kKnob && id < kKnob + kNumKnobs) { drag_.from = knob01 (id - kKnob); if (kKnobs[id - kKnob].param < 0) begin(); }
        else if (id >= kFader && id < kFader + 100) drag_.from = tracks_[(size_t) (id - kFader)].level;
        else if (id >= kPan && id < kPan + 100) drag_.from = tracks_[(size_t) (id - kPan)].pan;
        else act (id, e.position);
        repaint(); return;
    }
    const auto [t, i] = stepAt (e.position); if (t < 0) return;
    if (e.mods.isPopupMenu()) { stepMenu (t, i); return; }
    begin();
    auto s = sec().tracks[(size_t) t].steps[(size_t) (i % trackLength (t))];
    drag_.t = t; drag_.i = i; drag_.wasOn = s.velocity > 0; drag_.velocity = s.velocity > 0 ? s.velocity : (uint8) 100;
    pop_[(size_t) t][(size_t) i] = 1.0f;
    if (! drag_.wasOn) { s = {}; s.velocity = 100; setStep (t, i, s); }
}

void DrumPanel::mouseDrag (const MouseEvent& e)
{
    if (held_) snapshot (false);                                     // is it still the pattern the hand took hold of?
    const float dy = drag_.at.y - e.position.y, dx = e.position.x - drag_.at.x; const int id = drag_.id;
    if (id >= kKnob && id < kKnob + kNumKnobs) { setKnob (id - kKnob, drag_.from + dy / 160.0f); return; }
    if (id >= kFader && id < kFader + 200)
    {
        const bool pan = id >= kPan; const int t = id - (pan ? kPan : kFader); const auto param = pan ? mr::DrumVoiceParam::pan : mr::DrumVoiceParam::level; const auto& s = mr::DrumMachine::spec (param);
        const float travel = pan ? 120.0f : jmax (40.0f, zone (id).getHeight() - 38.0f);
        drums ([&] (auto& d) { d.set (sec().tracks[(size_t) t].sound, param, jlimit (s.min, s.max, drag_.from + (dy + (pan ? dx : 0.0f)) / travel * (s.max - s.min))); }); snapshot(); repaint(); return;
    }
    if (drag_.t < 0) return;
    if (drag_.mode == 0 && jmax (std::abs (dx), std::abs (dy)) > 5.0f) drag_.mode = std::abs (dy) > std::abs (dx) ? 1 : 2;    // velocity or drawing
    if (drag_.mode == 1)
    {
        auto s = sec().tracks[(size_t) drag_.t].steps[(size_t) (drag_.i % trackLength (drag_.t))]; s.velocity = (uint8_t) jlimit (1, 127, roundToInt ((float) drag_.velocity + dy * 0.9f)); setStep (drag_.t, drag_.i, s);
    }
    else if (drag_.mode == 2)
    {
        const int to = stepAt (e.position, true).second; if (to < 0) return;                                              // no steps there
        const int step = to >= drag_.i ? 1 : -1;
        for (int i = drag_.i; drag_.t >= 0; i += step)               // -1: another part has come, see letGo()
        {
            auto s = sec().tracks[(size_t) drag_.t].steps[(size_t) (i % trackLength (drag_.t))];
            if ((s.velocity > 0) == drag_.wasOn) { if (drag_.wasOn) s = {}; else { s = {}; s.velocity = drag_.velocity; pop_[(size_t) drag_.t][(size_t) i] = 1.0f; } setStep (drag_.t, i, s); }
            if (i == to) break;
        }
    }
}

void DrumPanel::mouseUp (const MouseEvent&)
{
    if (held_) snapshot (false);
    if (drag_.t >= 0 && drag_.mode == 0 && drag_.wasOn) setStep (drag_.t, drag_.i, {});
    drag_ = {}; keep(); repaint();
}

void DrumPanel::aim (P p)
{
    const int id = zoneAt (p); const auto s = id == 0 ? stepAt (p) : std::pair<int, int> { -1, -1 };
    if (id != over_ || s != overStep_) { over_ = id; overStep_ = s; repaint(); }
    setMouseCursor (id != 0 || s.first >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}
void DrumPanel::mouseMove (const MouseEvent& e) { aim (e.position); }

void DrumPanel::mouseDoubleClick (const MouseEvent& e)
{
    const int id = zoneAt (e.position);
    if (id >= kKnob && id < kKnob + kNumKnobs)
    {
        const int k = id - kKnob; if (kKnobs[k].param < 0) { begin(); setKnob (k, 0.0f); keep(); }
        else { drums ([&] (auto& d) { d.set ((mr::DrumParam) kKnobs[k].param, mr::DrumMachine::spec ((mr::DrumParam) kKnobs[k].param).def); }); snapshot(); repaint(); }
    }
    else if (id >= kFader && id < kFader + 200) { const bool pan = id >= kPan; drums ([&] (auto& d) { d.set (sec().tracks[(size_t) (id - (pan ? kPan : kFader))].sound, pan ? mr::DrumVoiceParam::pan : mr::DrumVoiceParam::level, 0.0f); }); snapshot(); repaint(); }
    else if (id >= kCard && view_ != steps) show (view_);     // chosen: back to the steps
}

void DrumPanel::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (drag_.id != 0 || drag_.t >= 0) return;
    const int id = zoneAt (e.position); const float by = w.isReversed ? -w.deltaY : w.deltaY;
    if (id >= kKnob && id < kKnob + kNumKnobs) { const int k = id - kKnob; const bool swing = kKnobs[k].param < 0; if (swing) begin (kKnob); setKnob (k, knob01 (k) + by * 0.12f); if (swing) keep(); aim (e.position); return; }
    if (id >= kFader && id < kFader + 200)
    {
        const bool pan = id >= kPan; const int t = id - (pan ? kPan : kFader); const auto param = pan ? mr::DrumVoiceParam::pan : mr::DrumVoiceParam::level; const auto& s = mr::DrumMachine::spec (param); const auto& now = tracks_[(size_t) t];
        drums ([&] (auto& d) { d.set (sec().tracks[(size_t) t].sound, param, jlimit (s.min, s.max, (pan ? now.pan : now.level) + by * 0.05f * (s.max - s.min))); }); snapshot(); aim (e.position); repaint(); return;
    }
    if (scrollMax_ <= 0.0f || ! body_.contains (e.position)) return;
    scroll_ = jlimit (0.0f, scrollMax_, scroll_ - w.deltaY * (view_ == steps ? 6.0f : 240.0f)); arrange(); aim (e.position); repaint();
}

// The page takes only these keys. Space belongs to the app: in a DAW it is the DAW's.
bool DrumPanel::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::spaceKey && RigProcessor::standalone()) { startStop(); snapshot(); repaint(); return true; }
    if (k == KeyPress (KeyPress::escapeKey) && view_ != steps) { show (view_); return true; }
    const bool back = k == KeyPress ('z', ModifierKeys::commandModifier, 0), on = k == KeyPress ('y', ModifierKeys::commandModifier, 0) || k == KeyPress ('z', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0);
    if ((! back && ! on) || histories_.empty() || std::exchange (effectsNext_, false)) return false;      // nothing was edited here: the undo of the window
    travel (back); return true;
}

String DrumPanel::getTooltip()
{
    const int id = over_; const auto sound = [this] (int t) { return String (mr::drumSoundName (sec().tracks[(size_t) t].sound)); };
    if (id == kStart && silent()) return ko ("No sound is running, so the drums cannot start");
    if (id == kStart) return st_.running ? ko ("Plays an ending, then stops. Press again to stop at once") : ko ("Start the drums");
    if (id == kFill) return st_.running ? ko ("Play a fill until the end of the bar") : ko ("Plays a fill while the drums are running");
    if (id == kClick) return ko ("Play a metronome with the drums");
    if (id == kBack || (id == kPattern && view_ == patterns) || (id == kKit && view_ == kits)) return ko ("Go back to the steps");
    if (id == kPattern) return ko ("Choose a pattern");
    if (id == kKit) return ko ("Choose a drum kit");
    if (id == kUndo) return canUndo() ? theme::keys (ko ("Undo the last change of this pattern (Ctrl+Z)")) : ko ("Nothing to undo in this pattern");
    if (id == kRedo) return canRedo() ? theme::keys (ko ("Redo the change of this pattern (Ctrl+Y)")) : ko ("Nothing to redo in this pattern");
    if (id == kReset) return ko ("Restore the original pattern, all parts and the swing. You can undo this");
    if (id == kTempo) return ko ("Play this pattern at the tempo it was written for. This changes the tempo of the preset");
    if (id >= kCard && id < kKitCard) return ko ("Click to choose this pattern. Double-click to choose it and go back to the steps");
    if (id == kMake) return ko ("Start with a copy of part A");
    if (id == kKnob && ! swings()) return ko ("This pattern is written in triplets, so swing does not change it");
    if (id >= kKnob && id < kKnob + kNumKnobs) return ko (kKnobs[id - kKnob].tip);
    if (id >= kMute && id < kMute + mr::kDrumTracks) return ko ("Mute ") + sound (id - kMute);
    if (id >= kSolo && id < kSolo + mr::kDrumTracks) return ko ("Hear only ") + sound (id - kSolo);
    if (id >= kPad && id < kPad + mr::kDrumTracks) return ko ("Click to hear ") + sound (id - kPad);
    if (id >= kBank && id < kBank + (int) mr::kNumDrumSounds) return ko ("Play ") + mr::drumSoundName (id - kBank) + ko (". Louder in the middle");
    if (id >= kFader && id < kFader + mr::kDrumTracks) return sound (id - kFader) + ko (" volume. Double-click to reset");
    if (id >= kPan && id < kPan + mr::kDrumTracks) return sound (id - kPan) + ko (" left or right. Double-click to reset");
    if (id >= kKitCard) return text (mr::DrumMachine::kitInfo (id - kKitCard).note) + (view_ == kits ? ko (" Double-click to choose it and go back to the steps") : String());
    return {};
}

// --- drawing --------------------------------------------------------------------------------------------------

void DrumPanel::paint (Graphics& g)
{
    if (zones_.empty()) return;
    paintBar (g); paintFoot (g);
    if (! g.clipRegionIntersects (body_.expanded (8.0f).toNearestInt())) return;
    if (view_ == steps) paintSteps (g); else if (view_ == pads) paintPads (g); else if (view_ == patterns) paintPatterns (g); else if (view_ == kits) paintKits (g); else paintMixer (g);
}

// As the buttons of theme::Look.
void DrumPanel::paintButton (Graphics& g, int id, const String& t, bool on, bool can)
{
    const auto z = zone (id); if (z.isEmpty()) return;
    pill (g, z, (on ? theme::accent.darker (over_ == id ? 0.08f : 0.0f) : can ? field (id) : theme::field()).withMultipliedAlpha (can ? 1.0f : 0.4f));
    write (g, t, z, theme::body(), (on ? theme::night : theme::ink).withMultipliedAlpha (can ? 1.0f : 0.4f), Justification::centred);
}

void chevron (Graphics& g, P at, float dx, float dy)                 // its tip lies at `at`
{
    Path a; if (dx != 0.0f) { a.startNewSubPath (at.x - dx, at.y - 4.5f); a.lineTo (at); a.lineTo (at.x - dx, at.y + 4.5f); } else { a.startNewSubPath (at.x - 4.5f, at.y - dy); a.lineTo (at); a.lineTo (at.x + 4.5f, at.y - dy); }
    g.strokePath (a, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
}

void DrumPanel::paintBar (Graphics& g)
{
    {   // Without sound it cannot be used, and it shakes its head when it is pressed.
        const bool on = st_.running || st_.armed, down = drag_.id == kStart, over = over_ == kStart; const auto z = zone (kStart).translated (jlimit (-6.0f, 6.0f, shake_.value), 0.0f); const float can = silent() ? 0.4f : 1.0f;
        pill (g, z, (on ? theme::accent.withAlpha (down ? 0.32f : over ? 0.27f : 0.20f) : theme::accent.darker (down ? 0.25f : over ? 0.08f : 0.0f)).withMultipliedAlpha (can));
        const String word = ! on ? ko ("Play") : ending_ || st_.section == mr::kEnding ? ko ("Ending") : ko ("Stop"); const auto f = theme::bodyStrong(); const float w = widthOf (f, word), x = z.getCentreX() - (w + 20.0f) * 0.5f, y = z.getCentreY(); const auto ink = (on ? theme::ink : theme::night).withMultipliedAlpha (can);
        g.setColour (ink); if (on) g.fillRoundedRectangle (x, y - 5.5f, 11.0f, 11.0f, 2.5f); else { Path t; t.addTriangle (x, y - 6.5f, x, y + 6.5f, x + 11.5f, y); g.fillPath (t.createPathWithRoundedCorners (2.0f)); }
        write (g, word, R (x + 20.0f, y - 12.0f, w + 6.0f, 24.0f), f, ink);
    }
    paintButton (g, kFill, ko ("Fill"), st_.running && st_.section >= mr::kFillA && st_.section <= mr::kFillD, st_.running);

    // A list: what it is, what is chosen, and as much of the rest as there is room for.
    const auto list = [&] (int id, const String& what, const String& name, StringArray rest, bool open)
    {
        const auto z = zone (id); pill (g, z, open ? theme::field (true) : field (id)); auto t = z.withTrimmedLeft (14.0f).withTrimmedRight (32.0f);
        write (g, what, t.removeFromLeft (widthOf (theme::body(), what) + 8.0f), theme::body(), theme::faint); write (g, name, t.removeFromLeft (jmin (t.getWidth(), widthOf (theme::bodyStrong(), name) + 10.0f)), theme::bodyStrong(), theme::ink);
        for (auto& s : rest) if (widthOf (theme::caption(), s) <= t.getWidth()) { write (g, s, t, theme::caption(), theme::dim, Justification::centredRight); break; }
        g.setColour (theme::dim); chevron (g, { z.getRight() - 17.0f, z.getCentreY() + (open ? -2.0f : 2.0f) }, 0.0f, open ? -4.0f : 4.0f);
    };
    const auto dot = ko (" · "), genre = text (pat_.genre), meter = text (mr::drumMeterToText (pat_.meter)).upToFirstOccurrenceOf (":", false, false), bpm = String (roundToInt (tempoNow())) + " BPM";
    list (kPattern, ko ("Pattern"), text (pat_.name), { genre + dot + meter + dot + bpm, meter + dot + bpm, bpm }, view_ == patterns);
    list (kKit, ko ("Kit"), text (mr::DrumMachine::kitInfo (kit_).name), {}, view_ == kits);
}

void DrumPanel::paintFoot (Graphics& g)
{
    for (int k = 0; k < kNumKnobs; ++k) if (! zone (kKnob + k).isEmpty()) paintKnob (g, k);
    paintButton (g, kClick, ko ("Metronome"), metronome_); if (view_ != steps || sec().bars == 0) return;
    const auto f = theme::caption(); const R z (zone (kKnob + kAlways - 1).getRight() + 24.0f, foot_.getY(), zone (kClick).getX() - zone (kKnob + kAlways - 1).getRight() - 48.0f, foot_.getHeight());
    const String draw = ko ("Drag sideways to draw, up or down for volume."), more = ko (" Right-click a step for rolls, chance and timing."), scroll = scrollMax_ > 0.0f ? ko (" Scroll for more sounds.") : String();
    for (const auto& s : { draw + more + scroll, draw + ko (" Right-click for more.") + scroll, draw + scroll }) if (widthOf (f, s) <= z.getWidth()) { write (g, s, z, f, theme::faint, Justification::centred); break; }
}

// As every dial of the app.
void dial (Graphics& g, P c, float r, float x, bool centred, bool, float alpha = 1.0f) { theme::dial (g, c, r + 2.0f, x, centred ? 0.5f : 0.0f, alpha); }

void DrumPanel::paintKnob (Graphics& g, int k)
{
    const auto z = zone (kKnob + k); const float can = k == 0 && ! swings() ? 0.4f : 1.0f; const auto t = z.withTrimmedLeft (44.0f);
    dial (g, { z.getX() + 18.0f, z.getCentreY() }, 16.0f, knob01 (k), k == 3 || k == 4, over_ == kKnob + k || drag_.id == kKnob + k, can);
    write (g, kKnobs[k].name, t.withHeight (18.0f).translated (0.0f, 2.0f), theme::caption(), theme::dim.withMultipliedAlpha (can)); write (g, knobText (k), t.withHeight (20.0f).translated (0.0f, 18.0f), theme::body(), theme::ink.withMultipliedAlpha (can));
    // What the compressor of the kit takes away just now.
    if (kKnobs[k].param == (int) mr::DrumParam::compThreshold) if (const float part = device::pressPart (st_.gainReductionDb); part > 0.02f) { const float w = 44.0f; g.setColour (Colours::white.withAlpha (0.16f)); g.fillRoundedRectangle (t.getX(), z.getBottom() - 1.5f, w, 2.5f, 1.25f); g.setColour (theme::ink); g.fillRoundedRectangle (t.getX() + w * (1.0f - part), z.getBottom() - 1.5f, w * part, 2.5f, 1.25f); }
}

// Mute and solo are only letters until they are used.
void DrumPanel::paintSmall (Graphics& g, int id)
{
    const bool solo = id >= kSolo; const auto& t = tracks_[(size_t) (id - (solo ? kSolo : kMute))]; const bool on = solo ? t.solo : t.mute; const auto z = zone (id).reduced (1.0f);
    if (on || over_ == id) pill (g, z, on ? theme::onFill() : field (id));
    write (g, solo ? "S" : "M", z, on ? theme::strong (12.0f) : theme::caption(), on ? theme::onText : over_ == id ? theme::ink : theme::faint, Justification::centred);
}

void DrumPanel::paintScroll (Graphics& g, float shown, float at)
{
    const R track (body_.getRight() - 4.0f, grid_.getY() + 2.0f, 4.0f, grid_.getHeight() - 4.0f); const float h = jmax (24.0f, track.getHeight() * shown);
    g.setColour (theme::lifted); g.fillRoundedRectangle (track.withHeight (h).translated (0.0f, (track.getHeight() - h) * at), 2.0f);
}

float stepRadius (R a) { return jmin (6.0f, a.getWidth() * 0.3f, a.getHeight() * 0.3f); }

// The steps while nothing plays, kept as a picture until something is edited.
void DrumPanel::paintGridLayer (Graphics& g)
{
    if (sec().bars == 0) return;
    for (int row = 0; row < rows_; ++row)
    {
        const int t = row + first_, len = trackLength (t); const auto& tr = sec().tracks[(size_t) t]; const bool grey = ! heard (t);
        for (int i = 0; i < columns_; ++i)
        {
            const auto a = stepRect (row, i); const auto& s = tr.steps[(size_t) (i % len)]; const bool copy = i >= len;       // copy: the row begins again
            if (s.velocity == 0) { theme::fill (g, a, stepRadius (a), Colours::white.withAlpha (copy ? 0.035f : 0.06f)); theme::edged (g, a, stepRadius (a), copy ? 0.4f : 0.7f); continue; }
            theme::fill (g, a, stepRadius (a), hitColour ((float) s.velocity / 127.0f, copy, grey));
            auto in = a.reduced (jmin (4.0f, a.getWidth() * 0.12f), 4.0f);
            if (s.ratchet > 1) { const float w = a.getWidth() / (float) s.ratchet; g.setColour (theme::panel); for (int q = 1; q < s.ratchet; ++q) g.fillRect (a.getX() + w * (float) q - 1.0f, a.getY(), 2.0f, a.getHeight()); }      // cut into its hits
            const auto mark = Colours::white.withAlpha (grey ? 0.5f : 0.9f); g.setColour (mark);
            if (s.shift != 0 && in.getWidth() > 9.0f) { const float side = s.shift < 0 ? -1.0f : 1.0f; chevron (g, { s.shift < 0 ? in.getX() + 2.0f : in.getRight() - 2.0f, in.getCentreY() }, side * 4.0f, 0.0f); }                        // early or late: an arrow at that side
            if (s.probability < 100) { const auto b = in.removeFromBottom (3.0f); g.setColour (theme::panel.withAlpha (0.5f)); g.fillRoundedRectangle (b, 1.5f); g.setColour (mark); g.fillRoundedRectangle (b.withWidth (jmax (3.0f, b.getWidth() * (float) s.probability / 100.0f)), 1.5f); }
        }
    }
}

void DrumPanel::paintSteps (Graphics& g)
{
    const auto area = grid_.expanded (4.0f); const float scale = jlimit (1.0f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (layerDirty_ || ! approximatelyEqual (scale, layerScale_))
    {
        layer_ = Image (Image::ARGB, jmax (1, roundToInt (area.getWidth() * scale)), jmax (1, roundToInt (area.getHeight() * scale)), true); layerScale_ = scale; layerDirty_ = false;
        Graphics lg (layer_); lg.addTransform (AffineTransform::translation (-area.getX(), -area.getY()).scaled (scale)); paintGridLayer (lg);
    }
    g.setOpacity (1.0f); g.drawImage (layer_, area);
    for (const int id : { kUndo, kRedo }) if (const auto z = zone (id); ! z.isEmpty())
    {
        const bool back = id == kUndo, can = back ? canUndo() : canRedo(); pill (g, z, (can ? field (id) : theme::field()).withMultipliedAlpha (can ? 1.0f : 0.4f));
        Path p; p.startNewSubPath (-5.0f, -1.7f); p.lineTo (1.5f, -1.7f); p.cubicTo (6.6f, -1.7f, 6.6f, 5.0f, 1.5f, 5.0f); p.lineTo (-1.8f, 5.0f); p.startNewSubPath (-2.0f, -4.7f); p.lineTo (-5.0f, -1.7f); p.lineTo (-2.0f, 1.3f);
        g.setColour (theme::ink.withAlpha (can ? 1.0f : 0.4f)); g.strokePath (p, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded), AffineTransform::scale (back ? 1.0f : -1.0f, 1.0f).translated (z.getCentreX() + (back ? -0.4f : 0.4f), z.getCentreY() - 0.2f));
    }
    paintButton (g, kReset, ko ("Reset"));

    // Names of sounds that play are bright, the others wait. A stroke lights them for a moment.
    for (int row = 0; row < rows_; ++row)
    {
        const int t = row + first_; const auto& tr = sec().tracks[(size_t) t]; const auto c = ! heard (t) ? theme::faint.withAlpha (0.6f) : tr.silent() || sec().bars == 0 ? theme::faint : theme::ink;
        write (g, mr::drumSoundName (tr.sound), zone (kPad + t), theme::body(), over_ == kPad + t ? theme::ink : c.interpolatedWith (theme::onText, heard (t) ? energy_[(size_t) tr.sound] : 0.0f)); paintSmall (g, kMute + t); paintSmall (g, kSolo + t);
    }
    if (sec().bars == 0)
    {
        write (g, ko ("This pattern has no part ") + String::charToString ((juce_wchar) ('A' + v_)) + ko (" yet"), grid_.withSizeKeepingCentre (400.0f, 24.0f).translated (0.0f, -16.0f), theme::body(), theme::dim, Justification::centred);
        paintButton (g, kMake, ko ("Copy part A")); return;
    }
    for (int i = 0; i < columns_; ++i) if (const int b = beatOf_[(size_t) i]; b >= 0)
    {
        const int beats = jmax (1, pat_.meter.beats), inBar = b % beats; const float w = columnWidth_ * 4.0f / (float) pat_.meter.unit * (float) sec().stepsPerQuarter; if (w < 16.0f && inBar != 0) continue;
        const bool now = st_.running && now_ >= 0 && st_.beat == inBar && now_ >= i && now_ < i + (int) (w / columnWidth_ + 0.5f), bar = inBar == 0 && columns_ > barColumns (pat_, v_);
        write (g, bar ? ko ("Bar ") + String (b / beats + 1) : String (inBar + 1), R (stepRect (0, i).getX() + 1.0f, ruler_.getBottom() - 18.0f, 60.0f, 18.0f), now ? theme::strong (12.0f) : theme::caption(), now ? theme::ink : bar ? theme::dim : theme::faint);
    }
    for (int row = 0; row < rows_; ++row) if (const int t = row + first_; heard (t)) for (int i = 0; i < columns_; ++i)
        if (const float e = pop_[(size_t) t][(size_t) i]; e > 0.03f && sec().tracks[(size_t) t].steps[(size_t) (i % trackLength (t))].velocity > 0) { const auto a = stepRect (row, i); theme::fill (g, a, stepRadius (a), Colours::white.withAlpha (0.5f * e)); }
    // One outline round the step that plays. A row that runs against the bar has its own.
    if (now_ >= 0 && now_ < columns_) for (int row = 0, end = 0; row < rows_; row = end)
    {
        const bool own = runsThrough (row + first_); end = row + 1; while (! own && end < rows_ && ! runsThrough (end + first_)) ++end;
        const int i = jmin (columns_ - 1, own ? columnNow (row + first_) : now_); const auto a = stepRect (row, i).getUnion (stepRect (end - 1, i)).expanded (jmin (2.0f, columnWidth_ * 0.09f)); theme::ring (g, a, stepRadius (stepRect (row, i)) + 2.0f, theme::ink.withAlpha (0.6f), 1.5f);
    }
    if (overStep_.first >= first_ && overStep_.first < first_ + rows_ && drag_.t < 0) { const auto a = stepRect (overStep_.first - first_, jmin (overStep_.second, columns_ - 1)); theme::fill (g, a, stepRadius (a), Colours::white.withAlpha (0.10f)); }
    if (drag_.t >= first_ && drag_.t < first_ + rows_ && drag_.mode == 1)
    {
        const auto a = stepRect (drag_.t - first_, drag_.i), b = R (44.0f, 28.0f).withCentre ({ a.getCentreX(), a.getY() - 18.0f }).constrainedWithin (getLocalBounds().toFloat());
        theme::fill (g, b, 8.0f, theme::lifted); write (g, String ((int) sec().tracks[(size_t) drag_.t].steps[(size_t) (drag_.i % trackLength (drag_.t))].velocity), b, theme::bodyStrong(), theme::ink, Justification::centred);
    }
    if (scrollMax_ > 0.0f) paintScroll (g, (float) rows_ / (float) mr::kDrumTracks, (float) first_ / scrollMax_);
}

void DrumPanel::paintPads (Graphics& g)
{
    for (int s = 0; s < 16; ++s)
    {
        const auto z = zone (kBank + s); const float e = energy_[(size_t) s]; theme::fill (g, z, theme::cardRadius, field (kBank + s)); if (e > 0.0f) theme::fill (g, z, theme::cardRadius, theme::accent.withAlpha (0.8f * e));
        write (g, mr::drumSoundName (s), z.reduced (8.0f, 0.0f), theme::body(), theme::ink, Justification::centred);
    }
}

// The way from a list back to the steps.
void paintBack (Graphics& g, R z, Colour c)
{
    pill (g, z, c); g.setColour (theme::ink); chevron (g, { z.getX() + 13.0f, z.getCentreY() }, -4.5f, 0.0f); write (g, ko ("Back to steps"), z.withTrimmedLeft (24.0f), theme::body(), theme::ink);
}

void DrumPanel::paintPatterns (Graphics& g)
{
    paintBack (g, zone (kBack), field (kBack));
    for (int i = -1; i < genres_.size(); ++i)
    {
        const int id = kGenre + i + 1; const auto z = zone (id); const bool on = genre_ == i; if (on || over_ == id) pill (g, z, on ? Colour (0xff5b5b60) : field (id));      // as the light tile of theme::Segments
        write (g, i < 0 ? ko ("All") : genres_[i], z, on ? theme::bodyStrong() : theme::body(), on || over_ == id ? theme::ink : theme::dim, Justification::centred);
    }
    if (scrollMax_ > 0.0f) paintScroll (g, grid_.getHeight() / (grid_.getHeight() + scrollMax_), scroll_ / scrollMax_);
    Graphics::ScopedSaveState save (g); g.reduceClipRegion (grid_.expanded (2.0f, 0.0f).toNearestInt());
    for (auto& z : zones_)
    {
        if (z.id < kCard || z.id >= kKitCard || z.r.getBottom() < grid_.getY() || z.r.getY() > grid_.getBottom()) continue;
        const auto& card = cards_[(size_t) (z.id - kCard)]; const bool on = card.index == p_; const auto offer = on ? zone (kTempo) : R();
        theme::fill (g, z.r, theme::cardRadius, over_ == z.id ? theme::lift : theme::card); if (on) theme::ring (g, z.r.reduced (1.0f), theme::cardRadius - 1.0f, theme::accent, 2.0f);
        auto in = z.r.reduced (12.0f); write (g, card.name, in.removeFromTop (18.0f), theme::bodyStrong(), theme::ink); write (g, card.meter + ko (" · ") + card.tempo, in.removeFromTop (16.0f), theme::caption(), theme::dim); in.removeFromTop (8.0f);
        if (! offer.isEmpty()) in.setRight (offer.getX() - 12.0f);
        const float w = in.getWidth() / (float) card.columns, h = in.getHeight() / 4.0f;
        for (auto& d : card.dots) { g.setColour (theme::ink.withAlpha (0.25f + 0.55f * (float) d[2] / 127.0f)); g.fillRoundedRectangle (R (in.getX() + w * (float) d[1], in.getY() + h * (float) d[0], w, h).reduced (0.8f, 1.0f), 1.0f); }
        // It plays at the tempo of the preset. This takes over the one it was written for.
        if (! offer.isEmpty()) paintButton (g, kTempo, ko ("Set ") + card.tempo);
    }
}

void DrumPanel::paintKits (Graphics& g)
{
    paintBack (g, zone (kBack), field (kBack)); write (g, ko ("Choose a kit. Your steps stay the same."), zone (kBack).withX (zone (kBack).getRight() + 16.0f).withWidth (420.0f), theme::body(), theme::dim);
    for (int i = 0; i < mr::DrumMachine::numKits(); ++i)
    {
        const auto z = zone (kKitCard + i); const auto& info = mr::DrumMachine::kitInfo (i); auto in = z.reduced (16.0f, 12.0f);
        theme::fill (g, z, theme::cardRadius, over_ == kKitCard + i ? theme::lift : theme::card); if (i == kit_) theme::ring (g, z.reduced (1.0f), theme::cardRadius - 1.0f, theme::accent, 2.0f);
        write (g, text (info.name), in.removeFromTop (22.0f), theme::heading(), theme::ink); in.removeFromTop (8.0f); g.setColour (theme::dim); g.setFont (theme::caption()); g.drawFittedText (text (info.note), in.toNearestInt(), Justification::topLeft, 4, 1.0f);
    }
}

void DrumPanel::paintMixer (Graphics& g)
{
    const auto& ls = mr::DrumMachine::spec (mr::DrumVoiceParam::level); const auto& ps = mr::DrumMachine::spec (mr::DrumVoiceParam::pan); const float w = body_.getWidth() / (float) mr::kDrumTracks; const bool narrow = widthOf (theme::body(), ko ("Closed hat")) > w - 8.0f;
    for (int t = 0; t < mr::kDrumTracks; ++t)
    {
        const int sound = sec().tracks[(size_t) t].sound; const auto& k = tracks_[(size_t) t]; const bool on = heard (t); const auto strip = R (body_.getX() + w * (float) t, body_.getY(), w, body_.getHeight()); const auto small = theme::caption();
        const String name = mr::drumSoundName (sound); g.setFont (theme::body()); g.setColour ((on ? theme::ink : theme::faint).interpolatedWith (theme::onText, on ? energy_[(size_t) sound] : 0.0f)); g.drawFittedText (narrow ? name.replaceCharacter (' ', '\n') : name, strip.withHeight (34.0f).toNearestInt(), Justification::centred, 2, 1.0f);
        const auto pz = zone (kPan + t), fz = zone (kFader + t); const bool live = over_ == kFader + t || drag_.id == kFader + t; const float alpha = on ? 1.0f : 0.4f, x = fz.getCentreX();
        dial (g, { pz.getCentreX(), pz.getY() + 20.0f }, 15.0f, (k.pan - ps.min) / (ps.max - ps.min), true, over_ == kPan + t || drag_.id == kPan + t, alpha); write (g, panText (k.pan), pz.withTop (pz.getBottom() - 18.0f), small, theme::dim.withMultipliedAlpha (alpha), Justification::centred);

        const auto rail = fz.withTrimmedTop (10.0f).withTrimmedBottom (28.0f); const auto yAt = [&] (float db) { return rail.getBottom() - rail.getHeight() * jlimit (0.0f, 1.0f, (db - ls.min) / (ls.max - ls.min)); }; const float y = yAt (k.level);
        g.setColour (theme::faint.withAlpha (0.6f)); g.fillRect (R (20.0f, 1.0f).withCentre ({ x, yAt (0.0f) }));                 // where nothing is louder or softer
        g.setColour (theme::lifted); g.fillRoundedRectangle (R (4.0f, rail.getHeight()).withCentre (rail.getCentre()), 2.0f); g.setColour (theme::accent.withMultipliedAlpha (alpha)); g.fillRoundedRectangle (R (x - 2.0f, y, 4.0f, rail.getBottom() - y), 2.0f);
        g.setColour (on ? Colours::white : theme::faint); g.fillEllipse (disc ({ x, y }, live ? 9.5f : 8.5f)); write (g, volumeText (k.level).upToFirstOccurrenceOf (" dB", false, false), fz.withTop (fz.getBottom() - 18.0f), small, theme::dim.withMultipliedAlpha (alpha), Justification::centred);
        paintSmall (g, kMute + t); paintSmall (g, kSolo + t);
    }
}
} // namespace

std::unique_ptr<Panel> makeDrumPanel (RigEditor& o) { return std::make_unique<DrumPanel> (o); }
