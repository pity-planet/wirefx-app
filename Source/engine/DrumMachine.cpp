#include "DrumMachine.h"
#include "DrumBus.h"
#include "DrumKits.h"

#include <atomic>
#include <limits>

namespace mr
{
using namespace drums;

namespace
{
constexpr int kChunk = 256;                       // samples handled at a time
constexpr int kNumParams = (int) DrumParam::count, kNumVoiceParams = (int) DrumVoiceParam::count;
constexpr double kEarly = 1.0e-6;                 // tolerance for rounding, in quarters or steps

// --- patterns as the audio thread sees them: one atomic per step ------------------
uint32_t pack (DrumStep s) noexcept
{
    return (uint32_t) s.velocity | (uint32_t) s.probability << 8 | (uint32_t) s.ratchet << 16 | (uint32_t) (uint8_t) s.shift << 24;
}
DrumStep unpackStep (uint32_t v) noexcept { return { (uint8_t) v, (uint8_t) (v >> 8), (uint8_t) (v >> 16), (int8_t) (uint8_t) (v >> 24) }; }

struct LiveTrack
{
    std::atomic<uint32_t> head { 0 };             // sound, length, swing
    std::array<std::atomic<uint32_t>, kDrumSteps> steps {};
};
struct TrackHead { int sound, length, swing; };
uint32_t pack (TrackHead h) noexcept     { return (uint32_t) h.sound | (uint32_t) h.length << 8 | (uint32_t) h.swing << 16; }
TrackHead unpackTrack (uint32_t v) noexcept { return { (int) (v & 255u), (int) (v >> 8 & 255u), (int) (v >> 16 & 255u) }; }

struct LiveSection
{
    std::atomic<uint32_t> head { 0 };             // bars, steps per quarter
    std::array<LiveTrack, kDrumTracks> tracks;
    int bars() const noexcept { return (int) (head.load (std::memory_order_relaxed) & 255u); }
};
uint32_t packSection (int bars, int grid) noexcept { return (uint32_t) bars | (uint32_t) grid << 8; }

uint32_t packMeter (const DrumMeter& m) noexcept { return (uint32_t) m.beats | (uint32_t) m.unit << 8; }
uint32_t packGroups (const DrumMeter& m) noexcept
{
    uint32_t v = 0;
    for (size_t i = 0; i < m.groups.size(); ++i) v |= (uint32_t) (m.groups[i] & 15u) << (4 * i);
    return v;
}
DrumMeter unpackMeter (uint32_t meter, uint32_t groups) noexcept
{
    DrumMeter m;
    m.beats = (int) (meter & 255u); m.unit = (int) (meter >> 8);
    for (size_t i = 0; i < m.groups.size(); ++i) m.groups[i] = (uint8_t) (groups >> (4 * i) & 15u);
    return m;
}

struct LivePattern
{
    std::atomic<uint32_t> meter { 0 }, groups { 0 };
    std::atomic<float> bpm { 120.0f }, swing { 50.0f };
    std::atomic<int> swingUnit { 16 };
    std::array<LiveSection, kNumDrumSections> sections;

    explicit LivePattern (const DrumPattern& p)
    {
        meter = packMeter (p.meter); groups = packGroups (p.meter);
        bpm = (float) p.bpm; swing = p.swing; swingUnit = p.swingUnit;
        for (size_t s = 0; s < sections.size(); ++s)
        {
            const auto& from = p.sections[s];
            sections[s].head = packSection (from.bars, from.stepsPerQuarter);
            for (size_t t = 0; t < (size_t) kDrumTracks; ++t)
            {
                auto& to = sections[s].tracks[t];
                to.head = pack (TrackHead { from.tracks[t].sound, from.tracks[t].length, from.tracks[t].swing });
                for (size_t i = 0; i < (size_t) kDrumSteps; ++i) to.steps[i] = pack (from.tracks[t].steps[i]);
            }
        }
    }
    void read (DrumPattern& p) const
    {
        p.meter = unpackMeter (meter, groups);
        p.bpm = bpm; p.swing = swing; p.swingUnit = swingUnit;
        for (size_t s = 0; s < sections.size(); ++s)
        {
            auto& to = p.sections[s];
            const uint32_t head = sections[s].head;
            to.bars = (int) (head & 255u); to.stepsPerQuarter = (int) (head >> 8);
            for (size_t t = 0; t < (size_t) kDrumTracks; ++t)
            {
                const auto h = unpackTrack (sections[s].tracks[t].head);
                to.tracks[t].sound = h.sound; to.tracks[t].length = h.length; to.tracks[t].swing = h.swing;
                for (size_t i = 0; i < (size_t) kDrumSteps; ++i) to.tracks[t].steps[i] = unpackStep (sections[s].tracks[t].steps[i]);
            }
        }
    }
};

uint32_t pack (const DrumSongEntry& e) noexcept { return (uint32_t) e.pattern | (uint32_t) e.section << 12 | (uint32_t) e.bars << 16 | (e.fill ? 1u << 24 : 0u); }
DrumSongEntry unpackEntry (uint32_t v) noexcept { return { (int) (v & 4095u), (int) (v >> 12 & 15u), (int) (v >> 16 & 255u), (v >> 24 & 1u) != 0 }; }

// --- requests of the control thread, in order -------------------------------------
struct Request
{
    enum class What { start, stop, finish, toggle, pause, resume, fill, hit };
    What what = What::stop;
    int sound = 0;
    float velocity = 0.0f;
};

class RequestQueue                                // one writer, one reader
{
public:
    bool push (Request r) noexcept
    {
        const uint32_t w = write_.load (std::memory_order_relaxed);
        if (w - read_.load (std::memory_order_acquire) >= kSize) return false;
        slots_[w % kSize] = r;
        write_.store (w + 1, std::memory_order_release);
        return true;
    }
    bool pop (Request& r) noexcept
    {
        for (;;)
        {
            const uint32_t i = read_.load (std::memory_order_relaxed), dropped = dropped_.load (std::memory_order_acquire);
            if (i == write_.load (std::memory_order_acquire)) return false;
            r = slots_[i % kSize];
            read_.store (i + 1, std::memory_order_release);
            if (r.what != Request::What::hit || (int32_t) (dropped - i) <= 0) return true;
        }
    }
    void dropHits() noexcept { dropped_.store (write_.load (std::memory_order_relaxed), std::memory_order_release); }   // for the writer
private:
    static constexpr uint32_t kSize = 256;
    std::array<Request, kSize> slots_ {};
    std::atomic<uint32_t> write_ { 0 }, read_ { 0 }, dropped_ { 0 };   // strokes before dropped_ are skipped
};

// --- what the sequencer is playing ------------------------------------------------
enum class Kind { idle, wait, countIn, click, loop, fill, intro, ending };

struct Segment
{
    Kind kind = Kind::idle;
    int pattern = -1, section = 0, variation = 0;
    uint32_t meterBits = 0, groupBits = 0, sectionBits = 0;  // as they were when it began
    double origin = 0.0;                          // where its first step lies, in quarters
    double barLength = 4.0, unit = 1.0, step = 0.25;
    int beats = 4, bars = 1;
    int64_t bar = 0;                              // the bar being played, counted from the origin
    std::array<int64_t, kDrumTracks> next {};     // the step each track plays next
    int64_t click = 0;                            // the metronome's next tick
};

// What happens at the next point where something may change.
struct Plan
{
    double at = 0.0;
    bool barLine = true, change = false, stop = false, disarm = true, crash = false, phrase = false;
    int entry = -2;                               // -2: stay with the song entry, -1: not in a song
    double entryOrigin = 0.0;
    int entryBar = 0;
    Segment segment;
};

struct PendingHit { double at = 0.0; int track = 0, sound = 0; float velocity = 0.0f; };

int64_t firstStep (double from, double step) noexcept { return (int64_t) std::ceil (from / step - kEarly); }
int wrap (int64_t i, int n) noexcept { const int64_t r = i % n; return (int) (r < 0 ? r + n : r); }

uint32_t scramble (uint32_t x) noexcept { x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; return x ^ (x >> 16); }

// Control thread only: the first call of every new thread takes a lock, as with any
// static object inside a function. The audio thread gets by with the constant.
constexpr float kFaderBottom = -60.0f;            // the lowest notch of every fader is off

const ParamSpec& paramSpec (int i)
{
    static const std::array<ParamSpec, (size_t) kNumParams> specs { {
        { "level", "Level", Unit::decibel, kFaderBottom, 12.0f, 0.0f, 1.0f, {}, false },
        { "low", "Low", Unit::decibel, -12.0f, 12.0f, 0.0f, 1.0f, {}, false },
        { "high", "High", Unit::decibel, -12.0f, 12.0f, 0.0f, 1.0f, {}, false },
        { "compThreshold", "Comp Threshold", Unit::decibel, -40.0f, 0.0f, -12.0f, 1.0f, {}, false },
        { "compRatio", "Comp Ratio", Unit::ratio, 1.0f, 20.0f, 2.5f, 0.4f, {}, false },
        { "compAttack", "Comp Attack", Unit::milliseconds, 0.1f, 100.0f, 10.0f, 0.4f, {}, false },
        { "compRelease", "Comp Release", Unit::milliseconds, 20.0f, 1000.0f, 140.0f, 0.4f, {}, false },
        { "compMakeup", "Comp Gain", Unit::decibel, 0.0f, 24.0f, 1.0f, 1.0f, {}, false },
        { "room", "Room", Unit::percent, 0.0f, 100.0f, 30.0f, 1.0f, {}, false },
        { "roomDecay", "Room Decay", Unit::seconds, 0.1f, 2.5f, 0.45f, 0.5f, {}, false },
        { "humanize", "Looseness", Unit::percent, 0.0f, 100.0f, 0.0f, 1.0f, {}, false },
        { "clickLevel", "Click Level", Unit::decibel, kFaderBottom, 6.0f, -9.0f, 1.0f, {}, false },
        { "clickDivision", "Click Division", Unit::choice, 0.0f, 3.0f, 0.0f, 1.0f, { "Beats", "Halves", "Thirds", "Quarters" }, false },
    } };
    return specs[(size_t) std::clamp (i, 0, kNumParams - 1)];
}

const ParamSpec& voiceParamSpec (int i)
{
    static const std::array<ParamSpec, (size_t) kNumVoiceParams> specs { {
        { "level", "Level", Unit::decibel, kFaderBottom, 12.0f, 0.0f, 1.0f, {}, false },
        { "pan", "Pan", Unit::percent, -100.0f, 100.0f, 0.0f, 1.0f, {}, false },
        { "tune", "Tune", Unit::semitones, -24.0f, 24.0f, 0.0f, 1.0f, {}, false },
        { "decay", "Decay", Unit::percent, 20.0f, 400.0f, 100.0f, 0.5f, {}, false },
        { "tone", "Tone", Unit::percent, -100.0f, 100.0f, 0.0f, 1.0f, {}, false },
    } };
    return specs[(size_t) std::clamp (i, 0, kNumVoiceParams - 1)];
}

float limited (const ParamSpec& s, float v) noexcept { return std::isfinite (v) ? std::clamp (v, s.min, s.max) : s.def; }
double faderGain (float db) noexcept { return db <= kFaderBottom ? 0.0 : dsp::dbToGain (db); }
} // namespace

double TapTempo::tap (double now) noexcept
{
    constexpr int size = 8;
    if (count_ > 0)
    {
        const double gap = now - times_[count_ - 1];
        if (gap < 0.12) return 0.0;               // a bouncing switch, or time running backwards
        if (gap > 2.4) count_ = 0;                // slower than 25 bpm: a new start
        else if (count_ > 1)
        {
            // One tap far off the pulse so far means that a new tempo has begun.
            const double mean = (times_[count_ - 1] - times_[0]) / (count_ - 1);
            if (gap < 0.7 * mean || gap > 1.4 * mean) { times_[0] = times_[count_ - 1]; count_ = 1; }
        }
    }
    if (count_ == size) { for (int i = 1; i < size; ++i) times_[i - 1] = times_[i]; --count_; }
    times_[count_++] = now;
    if (count_ < 2) return 0.0;

    // Least-squares line through the taps: steadier than the average gap, which
    // only looks at the first and the last one.
    const double n = count_, middle = (n - 1.0) / 2.0;
    double top = 0.0, bottom = 0.0;
    for (int i = 0; i < count_; ++i) { top += (i - middle) * times_[i]; bottom += (i - middle) * (i - middle); }
    return 60.0 * bottom / top;
}

// ====================================================================================
struct DrumMachine::Impl
{
    // --- written by the control thread, read by both -----------------------------------
    std::array<std::atomic<float>, (size_t) kNumParams> params {};
    std::array<std::array<std::atomic<float>, (size_t) kNumVoiceParams>, kNumDrumSounds> voiceParams {};
    std::atomic<int> mode { 0 }, clock { 0 }, feel { (int) Feel::normal }, countIn { 0 }, autoFill { 0 }, switchAt { 0 };
    std::atomic<int> pattern { 0 }, variation { 0 }, kit { 0 }, songLength { 0 };
    std::atomic<bool> intro { false }, ending { true }, crashAfterFill { true }, metronome { false }, songLoop { true };
    std::atomic<double> ownBpm { 120.0 };
    std::atomic<uint32_t> mutes { 0 }, solos { 0 };
    std::atomic<uint32_t> clickMeter { packMeter ({}) }, clickGroups { packGroups ({}) };
    std::array<std::atomic<uint32_t>, (size_t) kMaxSongEntries> song {};
    std::array<std::atomic<LivePattern*>, (size_t) kMaxPatterns> bank {};
    RequestQueue requests;

    // --- control thread only -------------------------------------------------------------
    struct Names { std::string id, name, genre, kit; };
    std::vector<Names> names;
    int numFactory = 0;
    bool pauseWanted = false;
    TapTempo taps;
    struct Retired { std::unique_ptr<LivePattern> pattern; uint64_t epoch; };
    std::vector<Retired> retired;

    // --- written by the audio thread --------------------------------------------------------
    std::atomic<uint64_t> epoch { 0 };            // odd while process() runs
    std::atomic<uint64_t> statusBits { 0 };
    std::atomic<double> statusPosition { 0.0 }, statusBpm { 120.0 };
    std::atomic<float> statusReduction { 0.0f };
    std::array<std::atomic<uint32_t>, kNumDrumSounds> hits {};
    std::array<std::atomic<float>, kNumDrumSounds> hitLevels {};

    // --- audio thread only ---------------------------------------------------------------------
    double fs = 48000.0;
    std::vector<Kit> kits;
    std::vector<VoiceSpec> clickSpecs;
    struct Slot
    {
        std::array<DrumVoice, 2> voices;          // the kit in use and the one ringing out
        size_t now = 0;
        int kit = -1;
        std::array<float, (size_t) kNumVoiceParams> applied {};
        double level = 1.0, pan = 0.0, tune = 1.0, decay = 1.0, tone = 0.0;
    };
    std::array<Slot, kNumDrumSounds> slots;
    std::array<DrumVoice, kNumClickSounds> clicks;
    float appliedClick = 1000.0f;

    BusCompressor compressor;
    std::array<float, 5> appliedComp { -1000.0f, 0, 0, 0, 0 };
    DrumRoom room;
    dsp::Smoother roomLevel, busLevel, lowDb, highDb;
    std::array<dsp::Biquad, 2> lowShelf, highShelf;
    int shelfTick = 0;
    bool shelves = false;
    std::array<float, kChunk> dryL {}, dryR {}, roomL {}, roomR {}, clickL {}, clickR {};

    struct Settings
    {
        Mode mode = Mode::pattern;
        Clock clock = Clock::rig;
        double feel = 1.0, humanize = 0.0;
        int countIn = 0, autoFill = 0, pattern = 0, variation = 0, songLength = 0, division = 1;
        bool intro = false, atSectionEnd = false, crash = true, click = false, songLoop = true;
        uint32_t audible = 0xFFFFu;
    } set;

    bool armed = false, running = false, paused = false, hostPlaying = false;
    // Clock::rig while others play on the Transport's bars, see holdBars().
    bool held = false, onGrid = false, wasOnGrid = false;
    double gridAt = 0.0, gridNext = 0.0;          // where the Transport is, in our quarters, and where it should be next
    // Quarters. Worked out from the samples since the last change of tempo instead
    // of being added up, or rounding would shift hits after a few hours.
    double position = 0.0, increment = 0.0, bpm = 120.0;
    double anchor = 0.0;
    int64_t elapsed = 0;
    void moveTo (double p) noexcept { position = anchor = p; elapsed = 0; }
    void setIncrement (double v) noexcept { if (v != increment) { moveTo (position); increment = v; } }
    void advance (int n) noexcept { elapsed += n; position = anchor + (double) elapsed * increment; }
    Segment current;
    Plan plan;
    std::array<bool, kDrumTracks> early {};       // this track has already begun what comes after plan.at
    bool wantEnding = false, wantFill = false;
    double fillAt = 0.0;
    int phraseBar = 0;
    int songEntry = -1, songBar = 0;
    double songOrigin = 0.0;
    std::array<PendingHit, 256> pending {};
    int numPending = 0;
    uint32_t serial = 0;
    dsp::Noise dice { 0x2545F491u };

    Impl();
    ~Impl() { for (auto& p : bank) delete p.load(); }

    // --- helpers of the control thread -----------------------------------------------------------
    LivePattern* live (int i) const noexcept { return i >= 0 && i < kMaxPatterns ? bank[(size_t) i].load (std::memory_order_seq_cst) : nullptr; }
    LiveTrack* track (int p, int s, int t) const noexcept
    {
        auto* l = live (p);
        return l != nullptr && s >= 0 && s < kNumDrumSections && t >= 0 && t < kDrumTracks ? &l->sections[(size_t) s].tracks[(size_t) t] : nullptr;
    }
    void replace (int index, std::unique_ptr<LivePattern> next);
    void collect();
    void push (Request::What what, int sound = 0, float velocity = 0.0f) noexcept { requests.push ({ what, sound, velocity }); }

    // --- audio thread -----------------------------------------------------------------------------
    void process (float* left, float* right, int n, const Transport&) noexcept;
    void readSettings() noexcept;
    void handleRequests() noexcept;
    void readGrid (const Transport&, double ppq) noexcept;
    void follow (const Transport&, double ppq, int n) noexcept;
    double untilBar() const noexcept;
    double besideGrid() const noexcept;
    void alignToGrid() noexcept;
    void sequence (int n) noexcept;
    void renderVoices (int from, int n) noexcept;
    void renderBus (float* left, float* right, int n) noexcept;
    void publish() noexcept;

    void trigger (int sound, double velocity) noexcept;
    void play (const Segment&, int track, int64_t step) noexcept;
    void tick() noexcept;

    Segment make (Kind, int pattern, int section, double origin, double start) const noexcept;
    double swung (const Segment&, double x, int share) const noexcept;
    double timeOf (const Segment&, int track, int64_t step, double part = 0.0) const noexcept;
    double clickLength (const Segment& s) const noexcept { return s.unit / set.division; }
    bool outdated (const Segment&) const noexcept;
    int fillSection (const Segment&) const noexcept;

    void begin() noexcept;
    void halt() noexcept;
    void locate (double at, bool atNextBar) noexcept;
    void catchUp (double at) noexcept;
    void makePlan() noexcept;
    int  firstPattern() const noexcept { return set.mode == Mode::song && set.songLength > 0 ? entryAt (0).pattern : set.pattern; }
    void planStart (double at) noexcept;
    void planMain (double at) noexcept;
    void planEntry (int entry, double origin, int bar, double start) noexcept;
    void planEnding (double at) noexcept;
    void cross() noexcept;
    void enterBar() noexcept;
    void askForFill() noexcept;

    int entryBars (const DrumSongEntry&) const noexcept;
    double entryLength (const DrumSongEntry&) const noexcept;
    bool locateSong (double at, int& entry, int& bar, double& origin) const noexcept;
    DrumSongEntry entryAt (int i) const noexcept { return unpackEntry (song[(size_t) std::clamp (i, 0, kMaxSongEntries - 1)].load (std::memory_order_relaxed)); }
};

DrumMachine::Impl::Impl()
{
    for (int i = 0; i < kNumParams; ++i) params[(size_t) i] = paramSpec (i).def;
    for (auto& v : voiceParams) for (int i = 0; i < kNumVoiceParams; ++i) v[(size_t) i] = voiceParamSpec (i).def;
    for (const auto& p : factoryDrumPatterns())
    {
        bank[names.size()] = new LivePattern (p);
        names.push_back ({ p.id, p.name, p.genre, p.kit });
    }
    numFactory = (int) names.size();
}

// --- replacing whole patterns ---------------------------------------------------------------
// The audio thread looks a pattern up again in every block and never keeps the
// pointer. An old one can therefore go as soon as the block that may still be
// using it is over. The order of these sequentially consistent operations makes
// sure that either we see the block, or the block sees the new pointer.
void DrumMachine::Impl::replace (int index, std::unique_ptr<LivePattern> next)
{
    std::unique_ptr<LivePattern> old (bank[(size_t) index].exchange (next.release(), std::memory_order_seq_cst));
    const uint64_t e = epoch.load (std::memory_order_seq_cst);
    if (old != nullptr && (e & 1u) != 0) retired.push_back ({ std::move (old), e });
    collect();
}

void DrumMachine::Impl::collect()
{
    const uint64_t e = epoch.load (std::memory_order_seq_cst);
    std::erase_if (retired, [e] (const Retired& r) { return r.epoch != e; });
}

// ====================================================================================
// Audio thread
void DrumMachine::Impl::process (float* left, float* right, int n, const Transport& transport) noexcept
{
    const uint64_t e = epoch.load (std::memory_order_relaxed);
    epoch.store (e + 1, std::memory_order_seq_cst);

    readSettings();
    double ppq = transport.ppq;
    readGrid (transport, ppq);
    handleRequests();
    for (int done = 0; done < n;)
    {
        const int m = std::min (kChunk, n - done);
        follow (transport, ppq, m);
        sequence (m);
        renderBus (left + done, right + done, m);
        ppq += m * (std::isfinite (transport.bpm) ? transport.bpm : bpm) / (60.0 * fs);
        done += m;
    }
    publish();
    epoch.store (e + 2, std::memory_order_seq_cst);
}

void DrumMachine::Impl::readSettings() noexcept
{
    constexpr auto relaxed = std::memory_order_relaxed;
    set.mode = (Mode) mode.load (relaxed);
    set.clock = (Clock) clock.load (relaxed);
    static constexpr double feels[] { 0.5, 1.0, 2.0 };
    set.feel = feels[std::clamp (feel.load (relaxed), 0, 2)];
    set.countIn = countIn.load (relaxed); set.autoFill = autoFill.load (relaxed);
    set.pattern = pattern.load (relaxed); set.variation = variation.load (relaxed);
    set.songLength = songLength.load (relaxed); set.songLoop = songLoop.load (relaxed);
    set.intro = intro.load (relaxed); set.crash = crashAfterFill.load (relaxed); set.click = metronome.load (relaxed);
    set.atSectionEnd = switchAt.load (relaxed) == (int) SwitchAt::sectionEnd;
    const uint32_t solo = solos.load (relaxed);
    set.audible = (solo != 0 ? solo : 0xFFFFu) & ~mutes.load (relaxed);

    const auto value = [this] (DrumParam p) noexcept { return params[(size_t) p].load (std::memory_order_relaxed); };
    set.humanize = value (DrumParam::humanize) * 0.01;
    const int division = 1 + std::clamp ((int) std::lround (value (DrumParam::clickDivision)), 0, 3);
    if (division != set.division)
    {
        set.division = division;
        current.click = firstStep (position - current.origin, clickLength (current));
    }

    // Kits. The new one takes over the voice that is not in use, the old one rings out.
    const int wanted = std::clamp (kit.load (relaxed), 0, kNumKits - 1);
    for (size_t i = 0; i < slots.size(); ++i)
    {
        auto& s = slots[i];
        bool fresh = false;
        if (s.kit != wanted)
        {
            auto& other = s.voices[1 - s.now];
            if (other.active()) other.choke (0.02);
            else { other.load (kits[(size_t) wanted].voices[i]); s.now = 1 - s.now; s.kit = wanted; fresh = true; }
        }
        for (size_t p = 0; p < s.applied.size(); ++p)
        {
            const float v = voiceParams[i][p].load (relaxed);
            if (v != s.applied[p]) { s.applied[p] = v; fresh = true; }
        }
        if (! fresh) continue;
        s.level = faderGain (s.applied[(size_t) DrumVoiceParam::level]);
        s.pan = 0.01 * s.applied[(size_t) DrumVoiceParam::pan];
        s.tune = std::pow (2.0, s.applied[(size_t) DrumVoiceParam::tune] / 12.0);
        s.decay = 0.01 * s.applied[(size_t) DrumVoiceParam::decay];
        s.tone = 0.01 * s.applied[(size_t) DrumVoiceParam::tone];
        for (auto& v : s.voices) v.set (s.level, s.pan, s.tune, s.decay, s.tone);
    }

    if (const float v = value (DrumParam::clickLevel); v != appliedClick)
    {
        appliedClick = v;
        for (auto& c : clicks) c.set (faderGain (v), 0.0, 1.0, 1.0, 0.0);
    }
    const std::array<float, 5> comp { value (DrumParam::compThreshold), value (DrumParam::compRatio), value (DrumParam::compAttack), value (DrumParam::compRelease), value (DrumParam::compMakeup) };
    if (comp != appliedComp) { appliedComp = comp; compressor.set (comp[0], comp[1], comp[2], comp[3], comp[4]); }
    room.setDecay (value (DrumParam::roomDecay) * kits[(size_t) wanted].roomScale);
    roomLevel.set (0.01 * value (DrumParam::room));
    lowDb.set (value (DrumParam::low));
    highDb.set (value (DrumParam::high));
    busLevel.set (faderGain (value (DrumParam::level)));
}

void DrumMachine::Impl::handleRequests() noexcept
{
    // One queue full per block. More would mean that somebody writes while we read.
    Request r;
    for (int i = 0; i < 256 && requests.pop (r); ++i)
    {
        switch (r.what)
        {
            case Request::What::start:  armed = true; paused = false; if (set.clock != Clock::host) begin(); break;
            case Request::What::stop:   halt(); break;
            case Request::What::finish:
                if (current.kind >= Kind::click) { wantEnding = true; paused = false; }
                else halt();                      // nothing has been played yet that could end
                break;
            case Request::What::toggle:
                if (! armed) { armed = true; paused = false; if (set.clock != Clock::host) begin(); }
                else if (running && ! wantEnding && current.kind >= Kind::click && current.kind != Kind::ending && ending.load (std::memory_order_relaxed)) wantEnding = true;
                else halt();                      // the second press does not wait for the ending
                break;
            case Request::What::pause:  paused = armed; break;
            case Request::What::resume: paused = false; break;
            case Request::What::fill:   askForFill(); break;
            case Request::What::hit:    trigger (r.sound, r.velocity); break;
        }
    }
    if (current.kind != Kind::idle) makePlan();   // settings or requests may have changed what comes next
}

// Where the Transport is while others play on its bars.
void DrumMachine::Impl::readGrid (const Transport& transport, double ppq) noexcept
{
    onGrid = held && set.clock == Clock::rig && transport.playing && std::isfinite (ppq) && std::isfinite (transport.bpm);
    gridAt = ppq * set.feel;
}

// How long the music has to wait for its bar line. Not positive: it can begin at once.
double DrumMachine::Impl::untilBar() const noexcept
{
    if (! onGrid) return 0.0;
    const Segment s = make (Kind::wait, set.mode == Mode::metronome ? -1 : firstPattern(), 0, 0.0, 0.0);
    const double inside = gridAt - std::floor (gridAt / s.barLength + kEarly) * s.barLength;
    return inside < 1.0e-4 ? -std::max (0.0, inside) : s.barLength - inside;   // a hair behind the line is on it
}

// How far the Transport is ahead of us, seen from the nearest bar line of the two.
double DrumMachine::Impl::besideGrid() const noexcept
{
    const double off = gridAt - (position - current.origin);
    return off - current.barLength * std::round (off / current.barLength);
}

// Goes on at the place in the bar where the Transport is.
void DrumMachine::Impl::alignToGrid() noexcept
{
    if (std::abs (besideGrid()) < 1.0e-5) return;
    const double inside = std::max (0.0, gridAt - std::floor (gridAt / current.barLength + kEarly) * current.barLength);
    moveTo (current.origin + (double) current.bar * current.barLength + inside);
    numPending = 0;
    early.fill (false);
    if (fillAt < position) wantFill = false;      // its moment has passed
    catchUp (position);
    makePlan();
}

// Works out where we are and how fast we move for the next n samples.
void DrumMachine::Impl::follow (const Transport& transport, double ppq, int n) noexcept
{
    readGrid (transport, ppq);
    if (set.clock != Clock::host)
    {
        const double wanted = set.clock == Clock::own ? ownBpm.load (std::memory_order_relaxed) : transport.bpm;
        bpm = std::isfinite (wanted) ? std::clamp (wanted, 20.0, 400.0) : 120.0;
        const double step = bpm * set.feel / (60.0 * fs);
        setIncrement (step);
        hostPlaying = false;
        if (armed && current.kind == Kind::idle) begin();
        // What can put us beside the bars of the others: a pause, another feel, a jump or a
        // start of the Transport. A pattern in another metre may cross them on purpose.
        const bool moved = ! running || ! wasOnGrid || std::abs (gridAt - gridNext) > 0.02;
        running = armed && ! paused;
        if (running && onGrid && current.kind != Kind::idle)
        {
            if (moved) alignToGrid();
            // A tempo ramp of a host: as below.
            else if (const double off = besideGrid(); std::abs (off) > 1.0e-7 && std::abs (off) < 0.02) setIncrement (step + std::clamp (off / n, -0.25 * step, 0.25 * step));
        }
        wasOnGrid = onGrid;
        gridNext = gridAt + n * step;
        return;
    }

    bpm = std::isfinite (transport.bpm) ? std::clamp (transport.bpm, 5.0, 999.0) : 120.0;
    const double step = bpm * set.feel / (60.0 * fs), at = ppq * set.feel;
    setIncrement (step);
    if (! transport.playing || ! armed || paused || ! std::isfinite (ppq))
    {
        running = false;
        hostPlaying = transport.playing;
        return;
    }
    if (! running)
    {
        // Started by the host: at once. Switched on while it plays: at the next bar.
        locate (at, hostPlaying);
        running = true;
    }
    else
    {
        const double off = at - position;
        if (std::abs (off) > 0.02) locate (at, false);
        // Small differences are rounding or a tempo ramp. Running a little faster or
        // slower through this block cannot skip or repeat a step, a jump could.
        else setIncrement (step + std::clamp (off / n, -0.25 * step, 0.25 * step));
    }
    hostPlaying = true;
}

void DrumMachine::Impl::sequence (int n) noexcept
{
    enum class Event { none, change, step, earlyStep, pendingHit, click };
    int done = 0;
    dryL.fill (0.0f); dryR.fill (0.0f); roomL.fill (0.0f); roomR.fill (0.0f); clickL.fill (0.0f); clickR.fill (0.0f);

    while (running)
    {
        Event event = Event::none;
        double at = std::numeric_limits<double>::max();
        int which = 0;

        // At equal times the change comes first, so that what follows belongs to it.
        if (current.kind != Kind::idle) { event = Event::change; at = plan.at; }
        const auto* p = live (current.pattern);
        const bool tracks = p != nullptr && current.kind >= Kind::loop;
        const bool nextTracks = plan.change && plan.segment.kind >= Kind::loop && live (plan.segment.pattern) != nullptr;
        if (tracks || nextTracks)
        {
            const int64_t border = firstStep (plan.at - current.origin, current.step);
            for (int t = 0; t < kDrumTracks; ++t)
            {
                const size_t i = (size_t) t;
                if (tracks && (current.next[i] < border || (! plan.change && ! plan.stop)))
                {
                    const double when = timeOf (current, t, current.next[i]);
                    if (when < at) { at = when; event = Event::step; which = t; }
                }
                else if (nextTracks && ! early[i] && ! (tracks && current.next[i] > border))
                {
                    // A step pulled ahead of the beat sounds before its own section begins.
                    const double when = timeOf (plan.segment, t, plan.segment.next[i]);
                    if (when < at) { at = when; event = Event::earlyStep; which = t; }
                }
            }
        }
        for (int i = 0; i < numPending; ++i) if (pending[(size_t) i].at < at) { at = pending[(size_t) i].at; event = Event::pendingHit; which = i; }
        if (current.kind != Kind::idle && current.kind != Kind::wait)
        {
            const double when = current.origin + (double) current.click * clickLength (current);
            if (when < at) { at = when; event = Event::click; }
        }

        if (event == Event::none) break;
        const double offset = std::ceil ((at - position) / increment - kEarly);
        if (offset >= n) break;
        const int sample = std::max (done, (int) std::max (offset, 0.0));
        renderVoices (done, sample - done);
        done = sample;

        switch (event)
        {
            case Event::change:     cross(); break;
            case Event::step:       play (current, which, current.next[(size_t) which]++); break;
            case Event::earlyStep:  play (plan.segment, which, plan.segment.next[(size_t) which]); early[(size_t) which] = true; break;
            case Event::click:      tick(); break;
            case Event::pendingHit:
            {
                const auto h = pending[(size_t) which];
                pending[(size_t) which] = pending[(size_t) --numPending];
                if ((set.audible >> h.track & 1u) != 0) trigger (h.sound, h.velocity);
                break;
            }
            case Event::none: break;
        }
    }
    renderVoices (done, n - done);
    if (running) advance (n);
}

void DrumMachine::Impl::trigger (int sound, double velocity) noexcept
{
    if (sound < 0 || sound >= kNumDrumSounds || velocity <= 0.0) return;
    auto& slot = slots[(size_t) sound];
    auto& voice = slot.voices[slot.now];
    if (voice.spec() == nullptr) return;
    for (uint32_t s = 0, chokes = voice.spec()->chokes; chokes != 0; ++s, chokes >>= 1)
        if ((chokes & 1u) != 0) for (auto& v : slots[s].voices) v.choke (0.05);
    voice.trigger (velocity);
    hitLevels[(size_t) sound].store ((float) std::min (velocity, 1.0), std::memory_order_relaxed);
    hits[(size_t) sound].fetch_add (1, std::memory_order_relaxed);
}

void DrumMachine::Impl::play (const Segment& s, int t, int64_t k) noexcept
{
    const auto* p = live (s.pattern);
    if (p == nullptr) return;
    const auto& from = p->sections[(size_t) s.section].tracks[(size_t) t];
    const auto head = unpackTrack (from.head.load (std::memory_order_relaxed));
    const auto step = unpackStep (from.steps[(size_t) wrap (k, std::max (head.length, 1))].load (std::memory_order_relaxed));
    if (step.velocity == 0) return;
    if (step.probability < 100 && 50.0 * (dice.next() + 1.0) >= step.probability) return;
    double velocity = step.velocity / 127.0;
    if (set.humanize > 0.0) velocity = std::clamp (velocity * (1.0 + 0.2 * set.humanize * dice.next()), 0.01, 1.0);
    if ((set.audible >> t & 1u) != 0) trigger (head.sound, velocity);
    for (int j = 1; j < step.ratchet && numPending < (int) pending.size(); ++j)
        pending[(size_t) numPending++] = { timeOf (s, t, k, (double) j / step.ratchet), t, head.sound, (float) velocity };
}

void DrumMachine::Impl::tick() noexcept
{
    const int64_t i = current.click++;
    if (! set.click && current.kind != Kind::click && current.kind != Kind::countIn) return;
    const int unit = wrap (i, set.division) != 0 ? -1 : wrap ((i - wrap (i, set.division)) / set.division, current.beats);
    int sound = kClickBeat;
    double velocity = unit < 0 ? 0.3 : 0.5;
    if (unit == 0) { sound = kClickBar; velocity = 1.0; }
    for (uint32_t g = current.groupBits, at = 0; unit > 0 && g != 0; g >>= 4)
    {
        at += g & 15u;
        if ((int) at == unit) { sound = kClickGroup; velocity = 0.7; }
    }
    clicks[(size_t) sound].trigger (velocity);
}

// --- time ---------------------------------------------------------------------------------------
double DrumMachine::Impl::swung (const Segment& s, double x, int share) const noexcept
{
    const auto* p = live (s.pattern);
    if (p == nullptr) return x;
    const double a = 0.5 + (0.01 * p->swing.load (std::memory_order_relaxed) - 0.5) * 0.01 * share;
    // A triplet grid has no straight off-beats that could be late.
    if (a <= 0.5 || (s.sectionBits >> 8) % 3 == 0) return x;
    // Every pair of off-beat units is bent so that its middle comes at `a`. The bend
    // starts over at each bar line and keeps the order of everything in between.
    const double pair = p->swingUnit.load (std::memory_order_relaxed) == 8 ? 1.0 : 0.5;
    const double bar = std::floor (x / s.barLength + kEarly) * s.barLength, y = std::max (0.0, x - bar);
    const double whole = std::floor (y / pair + kEarly), f = std::max (0.0, y / pair - whole);
    const double bent = f < 0.5 ? 2.0 * a * f : a + 2.0 * (1.0 - a) * (f - 0.5);
    return bar + std::min ((whole + bent) * pair, s.barLength);
}

double DrumMachine::Impl::timeOf (const Segment& s, int t, int64_t k, double part) const noexcept
{
    const auto* p = live (s.pattern);
    if (p == nullptr) return std::numeric_limits<double>::max();
    const auto& from = p->sections[(size_t) s.section].tracks[(size_t) t];
    const auto head = unpackTrack (from.head.load (std::memory_order_relaxed));
    double shift = 0.01 * unpackStep (from.steps[(size_t) wrap (k, std::max (head.length, 1))].load (std::memory_order_relaxed)).shift;
    if (set.humanize > 0.0)
    {
        // Up to 12 ms. A hash rather than a dice: the same step gives the same time
        // however often it is asked for.
        const uint32_t h = scramble ((uint32_t) k * 2654435761u ^ (uint32_t) (t + 1) * 40503u ^ serial * 9176u);
        shift += set.humanize * 0.012 * bpm / 60.0 / s.step * (h / 2147483648.0 - 1.0);
    }
    shift = std::clamp (shift, -0.5, 0.5);
    return s.origin + swung (s, ((double) k + shift + part) * s.step, head.swing);
}

Segment DrumMachine::Impl::make (Kind kind, int pattern_, int section, double origin, double start) const noexcept
{
    Segment s;
    s.kind = kind; s.pattern = pattern_; s.section = section; s.origin = origin;
    const auto* p = live (pattern_);
    const bool own = kind == Kind::click || p == nullptr;
    s.meterBits = own ? clickMeter.load (std::memory_order_relaxed) : p->meter.load (std::memory_order_relaxed);
    s.groupBits = own ? clickGroups.load (std::memory_order_relaxed) : p->groups.load (std::memory_order_relaxed);
    s.beats = std::max (1, (int) (s.meterBits & 255u));
    s.unit = 4.0 / std::max (1, (int) (s.meterBits >> 8));
    s.barLength = s.beats * s.unit;
    if (p != nullptr && kind >= Kind::loop)
    {
        s.sectionBits = p->sections[(size_t) section].head.load (std::memory_order_relaxed);
        s.bars = std::max (1, (int) (s.sectionBits & 255u));
        s.step = 1.0 / std::max (1, (int) (s.sectionBits >> 8));
    }
    const double from = start - origin;
    s.bar = (int64_t) std::floor (from / s.barLength + kEarly);
    s.next.fill (firstStep (from, s.step));
    s.click = firstStep (from, clickLength (s));
    return s;
}

// The metre, the grid or the length has been edited while this was playing.
bool DrumMachine::Impl::outdated (const Segment& s) const noexcept
{
    if (s.kind == Kind::click) return s.meterBits != clickMeter.load (std::memory_order_relaxed) || s.groupBits != clickGroups.load (std::memory_order_relaxed);
    const auto* p = live (s.pattern);
    return p != nullptr && (s.meterBits != p->meter.load (std::memory_order_relaxed) || s.groupBits != p->groups.load (std::memory_order_relaxed)
                            || s.sectionBits != p->sections[(size_t) s.section].head.load (std::memory_order_relaxed));
}

int DrumMachine::Impl::fillSection (const Segment& s) const noexcept
{
    const auto* p = live (s.pattern);
    if (p == nullptr) return -1;
    const int own = kFillA + std::clamp (s.variation, 0, kDrumVariations - 1);
    if (p->sections[(size_t) own].bars() > 0) return own;
    for (int f = kFillA; f <= kFillD; ++f) if (p->sections[(size_t) f].bars() > 0) return f;
    return -1;
}

// --- song ---------------------------------------------------------------------------------------------
int DrumMachine::Impl::entryBars (const DrumSongEntry& e) const noexcept
{
    if (e.bars > 0) return e.bars;
    const auto* p = live (e.pattern);
    return p != nullptr ? std::max (1, p->sections[(size_t) std::clamp (e.section, 0, kNumDrumSections - 1)].bars()) : 1;
}

double DrumMachine::Impl::entryLength (const DrumSongEntry& e) const noexcept
{
    const auto* p = live (e.pattern);
    const uint32_t m = p != nullptr ? p->meter.load (std::memory_order_relaxed) : clickMeter.load (std::memory_order_relaxed);
    return entryBars (e) * 4.0 * (m & 255u) / std::max (1u, m >> 8);
}

bool DrumMachine::Impl::locateSong (double at, int& entry, int& bar, double& origin) const noexcept
{
    double total = 0.0;
    for (int i = 0; i < set.songLength; ++i) total += entryLength (entryAt (i));
    if (total <= 0.0 || at < -kEarly) return false;
    double start = 0.0;
    if (at >= total - kEarly)
    {
        if (! set.songLoop) return false;
        start = std::floor (at / total + kEarly) * total;
    }
    for (int i = 0; i < set.songLength; ++i)
    {
        const auto e = entryAt (i);
        const double length = entryLength (e);
        if (at < start + length - kEarly)
        {
            entry = i; origin = start;
            bar = (int) std::floor ((at - start) / (length / entryBars (e)) + kEarly);
            return true;
        }
        start += length;
    }
    return false;
}

// --- state changes --------------------------------------------------------------------------------------
void DrumMachine::Impl::halt() noexcept
{
    armed = running = paused = false;
    wantEnding = wantFill = false;
    numPending = 0;
    early.fill (false);
    current = {};
    songEntry = -1;
}

// From the top, on our own clock. Position 0 is the first bar line.
void DrumMachine::Impl::begin() noexcept
{
    const double wait = untilBar();
    moveTo (-wait);
    wantEnding = wantFill = false;
    numPending = phraseBar = songBar = 0;
    songEntry = -1;
    early.fill (false);
    ++serial;
    plan = {};
    if (wait > 0.0)
    {
        current = make (Kind::wait, set.mode == Mode::metronome ? -1 : firstPattern(), 0, 0.0, -wait);
        current.bar = -1;                         // also when the line is so near that rounding says 0
        makePlan();
        return;
    }
    current = {};
    planStart (0.0);
    if (plan.stop) { halt(); return; }
    cross();
}

// What comes first: the count-in, the intro, or the music itself.
void DrumMachine::Impl::planStart (double at) noexcept
{
    const auto* p = live (set.pattern);
    const bool withIntro = set.intro && set.mode == Mode::pattern && p != nullptr && p->sections[kIntro].bars() > 0;
    if (set.countIn > 0 && set.mode != Mode::metronome)
    {
        plan.segment = make (Kind::countIn, firstPattern(), 0, at, at);
        plan.segment.bars = set.countIn;
    }
    else if (withIntro) plan.segment = make (Kind::intro, set.pattern, kIntro, at, at);
    else { planMain (at); return; }
    plan.at = at;
    plan.change = true;
}

// Jumps to a position of the host.
void DrumMachine::Impl::locate (double at, bool atNextBar) noexcept
{
    moveTo (at);
    wantEnding = wantFill = false;
    numPending = phraseBar = songBar = 0;
    songEntry = -1;
    early.fill (false);
    ++serial;
    plan = {};

    if (atNextBar || (set.mode == Mode::song && at < -kEarly))
    {
        current = make (Kind::wait, firstPattern(), 0, 0.0, at);
        makePlan();
        return;
    }
    current = {};
    planMain (at);
    if (plan.stop) return;                        // behind the end of the song: stay silent
    cross();
    catchUp (at);
}

// Skips what lies before `at`. Hosts round their positions, so a step that lies a hair
// before the jump still counts.
void DrumMachine::Impl::catchUp (double at) noexcept
{
    if (current.kind >= Kind::loop)
        for (int t = 0; t < kDrumTracks; ++t)
        {
            int64_t k = firstStep (at - current.origin, current.step) - 1;
            while (timeOf (current, t, k) < at - 1.0e-4) ++k;
            current.next[(size_t) t] = k;
        }
    current.click = (int64_t) std::ceil ((at - 1.0e-4 - current.origin) / clickLength (current));
}

void DrumMachine::Impl::planEntry (int entry, double origin, int bar, double start) noexcept
{
    const auto e = entryAt (entry);
    const int section = std::clamp (e.section, 0, kNumDrumSections - 1);
    plan.segment = make (Kind::loop, e.pattern, section, origin, start);
    plan.segment.variation = section < kDrumVariations ? section : 0;
    plan.change = plan.phrase = true;
    plan.entry = entry; plan.entryOrigin = origin; plan.entryBar = bar;
}

// Whatever the mode asks for, starting at `at`.
void DrumMachine::Impl::planMain (double at) noexcept
{
    const double origin = set.clock == Clock::host ? 0.0 : at;
    plan.at = at;
    if (set.mode == Mode::song)
    {
        int entry = 0, bar = 0;
        double start = at;
        const bool found = set.clock == Clock::host ? locateSong (at, entry, bar, start) : set.songLength > 0;
        if (found) planEntry (entry, start, bar, at);
        else { plan.stop = true; plan.disarm = set.clock != Clock::host; }
        return;
    }
    plan.change = plan.phrase = true;
    plan.entry = -1;
    if (set.mode == Mode::metronome) { plan.segment = make (Kind::click, -1, 0, origin, at); return; }
    const auto* p = live (set.pattern);
    const int section = p != nullptr && p->sections[(size_t) set.variation].bars() > 0 ? set.variation : kVariationA;
    plan.segment = make (Kind::loop, set.pattern, section, origin, at);
    plan.segment.variation = set.variation;
}

void DrumMachine::Impl::planEnding (double at) noexcept
{
    const auto* p = live (current.pattern);
    if (current.kind != Kind::click && p != nullptr && p->sections[kEnding].bars() > 0)
    {
        plan.change = true;
        plan.segment = make (Kind::ending, current.pattern, kEnding, at, at);
        plan.segment.variation = current.variation;
    }
    else plan.stop = true;
}

void DrumMachine::Impl::makePlan() noexcept
{
    plan = {};
    const double line = current.origin + (double) (current.bar + 1) * current.barLength;
    plan.at = line;
    const bool last = current.bar + 1 >= current.bars;

    switch (current.kind)
    {
        case Kind::idle:
            break;

        case Kind::wait:
            if (set.clock != Clock::host) planStart (line);
            else if (set.mode != Mode::song || line > -kEarly) planMain (line);
            break;

        case Kind::countIn:
            if (! last) break;
            if (const auto* p = live (set.pattern); set.intro && set.mode == Mode::pattern && p != nullptr && p->sections[kIntro].bars() > 0)
            {
                plan.change = true;
                plan.segment = make (Kind::intro, set.pattern, kIntro, line, line);
            }
            else planMain (line);
            break;

        case Kind::click:
            if (wantEnding) plan.stop = true;
            else if (set.mode != Mode::metronome || outdated (current)) planMain (line);
            break;

        case Kind::intro:
            if (wantEnding) planEnding (line);
            else if (last) planMain (line);
            break;

        case Kind::ending:
            if (last) plan.stop = true;
            break;

        case Kind::fill:
            if (wantEnding) { planEnding (line); break; }
            if (set.mode == Mode::song && songEntry >= 0 && songBar + 1 < entryBars (entryAt (songEntry)))
                planEntry (songEntry, songOrigin, songBar + 1, line);
            else if (set.mode == Mode::song && songEntry >= 0)
            {
                const int next = songEntry + 1 < set.songLength ? songEntry + 1 : (set.songLoop ? 0 : -1);
                if (next >= 0) planEntry (next, line, 0, line);
                else { plan.stop = true; plan.disarm = set.clock != Clock::host; }
            }
            else planMain (line);
            plan.crash = set.crash && plan.change;
            break;

        case Kind::loop:
        {
            const int fill = wantFill ? fillSection (current) : -1;
            if (fill < 0) wantFill = false;       // there is nothing to play
            if (fill >= 0 && fillAt < line - kEarly)
            {
                plan.at = fillAt;
                plan.barLine = false;
                plan.change = true;
                plan.segment = make (Kind::fill, current.pattern, fill, line - current.barLength, fillAt);
                plan.segment.variation = current.variation;
                break;
            }
            if (wantEnding) { planEnding (line); break; }
            const bool inSong = set.mode == Mode::song && songEntry >= 0;
            if (inSong && songBar + 1 >= entryBars (entryAt (songEntry)))
            {
                const int next = songEntry + 1 < set.songLength ? songEntry + 1 : (set.songLoop ? 0 : -1);
                if (next >= 0) planEntry (next, line, 0, line);
                else { plan.stop = true; plan.disarm = set.clock != Clock::host; }
                break;
            }
            if (! inSong && (set.mode != Mode::pattern || songEntry >= 0)) { planMain (line); break; }
            if (fill >= 0)
            {
                plan.change = true;
                plan.segment = make (Kind::fill, current.pattern, fill, line, line);
                plan.segment.variation = current.variation;
                break;
            }
            const bool other = ! inSong && (set.pattern != current.pattern || set.variation != current.variation);
            const bool sectionEnd = (current.bar + 1) % current.bars == 0;
            if (other && (! set.atSectionEnd || sectionEnd)) planMain (line);
            else if (outdated (current))
            {
                const double origin = set.clock == Clock::host && ! inSong ? 0.0 : line;
                plan.change = true;
                plan.segment = make (Kind::loop, current.pattern, current.section, origin, line);
                plan.segment.variation = current.variation;
            }
            break;
        }
    }
}

// The moment plan.at has been reached.
void DrumMachine::Impl::cross() noexcept
{
    const Plan p = plan;
    if (p.stop)
    {
        if (p.disarm) halt();
        else { current = {}; numPending = 0; early.fill (false); wantFill = false; songEntry = -1; }
        return;
    }

    const int64_t border = firstStep (p.at - current.origin, current.step);
    if (! p.change)
    {
        for (size_t t = 0; t < early.size(); ++t) if (early[t] && current.next[t] == border) ++current.next[t];
        ++current.bar;
    }
    else
    {
        // A first step that was pulled ahead and has sounded must not sound again.
        const bool played = current.kind >= Kind::loop;
        Segment next = p.segment;
        for (size_t t = 0; t < early.size(); ++t) if (early[t] || (played && current.next[t] > border)) ++next.next[t];
        current = next;
        ++serial;
        if (current.kind == Kind::fill) wantFill = false;
        if (current.kind == Kind::ending) wantFill = wantEnding = false;
    }
    early.fill (false);

    if (p.barLine) { ++phraseBar; ++songBar; }
    if (p.phrase) phraseBar = 0;
    if (p.entry >= 0) { songEntry = p.entry; songBar = p.entryBar; songOrigin = p.entryOrigin; }
    if (p.entry == -1) songEntry = -1;

    if (p.crash)
        if (const auto* l = live (current.pattern); l != nullptr && current.kind == Kind::loop)
        {
            bool there = false;                   // the pattern may have its own
            for (int t = 0; t < kDrumTracks && ! there; ++t)
            {
                const auto& from = l->sections[(size_t) current.section].tracks[(size_t) t];
                const auto head = unpackTrack (from.head.load (std::memory_order_relaxed));
                there = head.sound == kCrash && unpackStep (from.steps[(size_t) wrap (current.next[(size_t) t], std::max (head.length, 1))].load (std::memory_order_relaxed)).velocity > 0;
            }
            if (! there && (set.audible >> kCrash & 1u) != 0) trigger (kCrash, 0.85);
        }

    enterBar();
    makePlan();
}

// Fills that nobody has to ask for start in the middle of the last bar.
void DrumMachine::Impl::enterBar() noexcept
{
    if (current.kind != Kind::loop || wantFill || fillSection (current) < 0) return;
    bool due = false;
    if (set.mode == Mode::song && songEntry >= 0)
    {
        const auto e = entryAt (songEntry);
        due = e.fill && songBar == entryBars (e) - 1;
    }
    else due = set.autoFill > 0 && phraseBar % set.autoFill == set.autoFill - 1;
    if (! due) return;

    int groups = 0;
    for (uint32_t g = current.groupBits; g != 0; g >>= 4) ++groups;
    double offset = 0.0;
    for (int i = 0; i < groups / 2; ++i) offset += (double) (current.groupBits >> (4 * i) & 15u) * current.unit;
    if (offset <= 0.0) offset = current.unit * std::floor (0.5 * current.beats);
    wantFill = true;
    fillAt = current.origin + (double) current.bar * current.barLength + offset;
}

void DrumMachine::Impl::askForFill() noexcept
{
    if (! running || current.kind != Kind::loop || wantFill || fillSection (current) < 0) return;
    const double bar = current.origin + (double) current.bar * current.barLength;
    double beat = bar;
    for (uint32_t g = current.groupBits; g != 0 && beat < position - kEarly; g >>= 4) beat += (g & 15u) * current.unit;
    if (beat < position - kEarly) beat = bar + current.barLength;
    wantFill = true;
    fillAt = beat;
}

// --- sound ------------------------------------------------------------------------------------------------
void DrumMachine::Impl::renderVoices (int from, int n) noexcept
{
    if (n <= 0) return;
    const size_t at = (size_t) from;
    for (auto& s : slots) for (auto& v : s.voices) if (v.active()) v.render (&dryL[at], &dryR[at], &roomL[at], &roomR[at], n);
    float unused[kChunk], unused2[kChunk];
    for (auto& c : clicks) if (c.active())
    {
        std::fill (unused, unused + n, 0.0f); std::fill (unused2, unused2 + n, 0.0f);
        c.render (&clickL[at], &clickR[at], unused, unused2, n);
    }
}

void DrumMachine::Impl::renderBus (float* left, float* right, int n) noexcept
{
    if (roomLevel.target() > 0.0 || roomLevel.moving())
    {
        bool any = ! room.idle();
        for (int i = 0; i < n && ! any; ++i) any = roomL[(size_t) i] != 0.0f || roomR[(size_t) i] != 0.0f;
        if (any)
        {
            room.process (roomL.data(), roomR.data(), n);
            for (int i = 0; i < n; ++i)
            {
                const float g = (float) (2.0 * roomLevel.next());
                dryL[(size_t) i] += g * roomL[(size_t) i];
                dryR[(size_t) i] += g * roomR[(size_t) i];
            }
        }
        else roomLevel.snap (roomLevel.target());
    }
    else if (! room.idle()) room.reset();

    compressor.process (dryL.data(), dryR.data(), n);

    float peakIn = 0.0f, peakOut = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        if (shelfTick == 0 && (lowDb.moving() || highDb.moving()))
        {
            const double l = lowDb.next(), h = highDb.next();
            for (auto& f : lowShelf)  f.lowShelf (fs, 140.0, 0.707, l);
            for (auto& f : highShelf) f.highShelf (fs, 5000.0, 0.707, h);
            shelves = true;
            if (! lowDb.moving() && ! highDb.moving() && lowDb.target() == 0.0 && highDb.target() == 0.0)
            {
                shelves = false;                  // flat again: out of the way, bit for bit
                lowDb.snap (0.0); highDb.snap (0.0);
                for (auto& f : lowShelf) f.reset();
                for (auto& f : highShelf) f.reset();
            }
        }
        shelfTick = (shelfTick + 1) & 31;
        float l = dryL[(size_t) i], r = dryR[(size_t) i];
        if (shelves)
        {
            peakIn = std::max ({ peakIn, std::abs (l), std::abs (r) });
            l = (float) highShelf[0].process (lowShelf[0].process (l));
            r = (float) highShelf[1].process (lowShelf[1].process (r));
            peakOut = std::max ({ peakOut, std::abs (l), std::abs (r) });
        }
        const float g = (float) busLevel.next();
        left[i]  += g * l + clickL[(size_t) i];
        right[i] += g * r + clickR[(size_t) i];
    }
    // Left alone, the filters would fade into denormal numbers, which are slow.
    if (shelves && peakIn == 0.0f && peakOut < 1.0e-9f)
    {
        for (auto& f : lowShelf) f.reset();
        for (auto& f : highShelf) f.reset();
    }
}

void DrumMachine::Impl::publish() noexcept
{
    uint64_t bits = (running ? 1u : 0u) | (armed ? 2u : 0u) | (paused ? 4u : 0u) | (current.kind == Kind::countIn ? 8u : 0u);
    double inside = 0.0;
    if (current.kind != Kind::idle)
    {
        inside = std::max (0.0, position - current.origin);
        const int64_t bar = (int64_t) std::floor (inside / current.barLength + kEarly);
        const int beat = std::clamp ((int) ((inside - (double) bar * current.barLength) / current.unit + kEarly), 0, current.beats - 1);
        bits |= (uint64_t) (current.pattern + 1) << 8 | (uint64_t) current.section << 20 | (uint64_t) current.variation << 24
              | (uint64_t) beat << 28 | (uint64_t) (bar & 0xFFFF) << 36 | (uint64_t) (songEntry + 1) << 52;
    }
    statusBits.store (bits, std::memory_order_relaxed);
    statusPosition.store (inside, std::memory_order_relaxed);
    statusBpm.store (bpm * set.feel, std::memory_order_relaxed);
    statusReduction.store ((float) compressor.reductionDb(), std::memory_order_relaxed);
}

// ====================================================================================
// Public interface
DrumMachine::DrumMachine() : impl_ (std::make_unique<Impl>()) {}
DrumMachine::~DrumMachine() = default;

void DrumMachine::prepare (double sampleRate, int)
{
    auto& m = *impl_;
    m.fs = sampleRate;
    if (m.kits.empty())
    {
        for (int i = 0; i < kNumKits; ++i) m.kits.push_back (buildKit (i));
        for (int i = 0; i < kNumClickSounds; ++i) m.clickSpecs.push_back (buildClick (i));
    }
    m.compressor.prepare (sampleRate);
    m.room.prepare (sampleRate);
    m.roomLevel.prepare (sampleRate, 15.0);
    m.busLevel.prepare (sampleRate, 5.0);
    m.lowDb.prepare (sampleRate / 32.0, 15.0);
    m.highDb.prepare (sampleRate / 32.0, 15.0);
    reset();
}

void DrumMachine::reset() noexcept
{
    auto& m = *impl_;
    Request r;
    while (m.requests.pop (r)) {}
    m.halt();
    m.moveTo (0.0);
    m.hostPlaying = false;
    m.dice = dsp::Noise (0x2545F491u);
    if (m.kits.empty()) return;                   // not prepared yet
    // The random numbers start over as well, so the same song renders the same twice.
    uint32_t seed = 101;
    for (auto& s : m.slots)
    {
        for (auto& v : s.voices) v.prepare (m.fs, seed += 7919);
        s.kit = -1;                               // loads the kit again, always into the first voice
        s.now = 1;
    }
    for (size_t i = 0; i < m.clicks.size(); ++i) { m.clicks[i].prepare (m.fs, seed += 7919); m.clicks[i].load (m.clickSpecs[i]); }
    m.appliedClick = 1000.0f;
    m.appliedComp[0] = -1000.0f;
    m.compressor.reset();
    m.room.reset();
    for (auto& f : m.lowShelf) f.reset();
    for (auto& f : m.highShelf) f.reset();
    m.readSettings();
    m.roomLevel.snap (m.roomLevel.target());
    m.busLevel.snap (m.busLevel.target());
    m.shelfTick = 0;
    m.publish();
}

void DrumMachine::process (float* left, float* right, int n, const Transport& t) noexcept
{
    if (n > 0 && ! impl_->kits.empty()) impl_->process (left, right, n, t);
}

void DrumMachine::holdBars (bool hold) noexcept { impl_->held = hold; }

DrumMachine::Bar DrumMachine::bar() const noexcept
{
    const auto& m = *impl_;
    if (! m.running || m.set.clock != Clock::rig || m.current.kind <= Kind::wait) return {};
    return { true, (m.position - m.current.origin - (double) m.current.bar * m.current.barLength) / m.set.feel, m.current.barLength / m.set.feel };
}

// --- running ------------------------------------------------------------------------------------------------
void DrumMachine::start() noexcept          { impl_->pauseWanted = false; impl_->push (Request::What::start); }
void DrumMachine::stop() noexcept           { impl_->pauseWanted = false; impl_->push (Request::What::stop); }
void DrumMachine::finish() noexcept         { impl_->pauseWanted = false; impl_->push (Request::What::finish); }
void DrumMachine::toggle() noexcept         { impl_->pauseWanted = false; impl_->push (Request::What::toggle); }
void DrumMachine::setPaused (bool on) noexcept { impl_->pauseWanted = on; impl_->push (on ? Request::What::pause : Request::What::resume); }
void DrumMachine::fill() noexcept           { impl_->push (Request::What::fill); }
void DrumMachine::transition() noexcept
{
    // In this order: were the variation to change first, a bar line in between
    // could switch without the fill.
    fill();
    setVariation ((variation() + 1) % kDrumVariations);
}
void DrumMachine::hit (int sound, float velocity) noexcept { impl_->push (Request::What::hit, sound, std::clamp (velocity, 0.0f, 1.0f)); }
void DrumMachine::forgetHits() noexcept { impl_->requests.dropHits(); }

const char* DrumMachine::commandName (DrumCommand c) noexcept
{
    static constexpr const char* names[(size_t) DrumCommand::count]
    {
        "Start / Stop", "Start", "Stop", "Finish", "Pause", "Fill", "Fill to Next", "Next Variation", "Variation A", "Variation B", "Variation C", "Variation D",
        "Next Pattern", "Previous Pattern", "Next Kit", "Accent", "Metronome", "Time Feel"
    };
    return c >= DrumCommand::startStop && c < DrumCommand::count ? names[(size_t) c] : "";
}

void DrumMachine::command (DrumCommand c) noexcept
{
    const int n = std::max (1, numPatterns());
    switch (c)
    {
        case DrumCommand::startStop:       toggle(); break;
        case DrumCommand::start:           start(); break;
        case DrumCommand::stop:            stop(); break;
        case DrumCommand::finish:          finish(); break;
        case DrumCommand::pause:           setPaused (! impl_->pauseWanted); break;
        case DrumCommand::fill:            fill(); break;
        case DrumCommand::transition:      transition(); break;
        case DrumCommand::nextVariation:   setVariation ((variation() + 1) % kDrumVariations); break;
        case DrumCommand::variationA:      setVariation (0); break;
        case DrumCommand::variationB:      setVariation (1); break;
        case DrumCommand::variationC:      setVariation (2); break;
        case DrumCommand::variationD:      setVariation (3); break;
        case DrumCommand::nextPattern:     selectPattern ((selectedPattern() + 1) % n); break;
        case DrumCommand::previousPattern: selectPattern ((selectedPattern() + n - 1) % n); break;
        case DrumCommand::nextKit:         selectKit ((selectedKit() + 1) % numKits()); break;
        case DrumCommand::accent:          hit (kKick, 0.9f); hit (kCrash, 0.95f); break;
        case DrumCommand::metronome:       setMetronome (! metronome()); break;
        case DrumCommand::feel:            setFeel ((Feel) (((int) feel() + 1) % 3)); break;
        case DrumCommand::count:           break;
    }
}

void DrumMachine::setMode (Mode v) noexcept           { impl_->mode = (int) v; }
DrumMachine::Mode DrumMachine::mode() const noexcept  { return (Mode) impl_->mode.load(); }
void DrumMachine::setClock (Clock v) noexcept          { impl_->clock = (int) v; }
DrumMachine::Clock DrumMachine::clock() const noexcept { return (Clock) impl_->clock.load(); }
void DrumMachine::setFeel (Feel v) noexcept            { impl_->feel = (int) v; }
DrumMachine::Feel DrumMachine::feel() const noexcept   { return (Feel) impl_->feel.load(); }
void DrumMachine::setTempo (double v) noexcept         { if (std::isfinite (v)) impl_->ownBpm = std::clamp (v, 20.0, 400.0); }
double DrumMachine::tempo() const noexcept             { return impl_->ownBpm; }
double DrumMachine::tapTempo (double secondsNow) noexcept
{
    const double v = impl_->taps.tap (secondsNow);
    if (v > 0.0) setTempo (v);
    return v;
}
void DrumMachine::setCountIn (int v) noexcept          { impl_->countIn = std::clamp (v, 0, 4); }
int  DrumMachine::countIn() const noexcept             { return impl_->countIn; }
void DrumMachine::setIntro (bool v) noexcept           { impl_->intro = v; }
bool DrumMachine::intro() const noexcept               { return impl_->intro; }
void DrumMachine::setEnding (bool v) noexcept          { impl_->ending = v; }
bool DrumMachine::ending() const noexcept              { return impl_->ending; }
void DrumMachine::setAutoFill (int v) noexcept         { impl_->autoFill = std::clamp (v, 0, 64); }
int  DrumMachine::autoFill() const noexcept            { return impl_->autoFill; }
void DrumMachine::setCrashAfterFill (bool v) noexcept  { impl_->crashAfterFill = v; }
bool DrumMachine::crashAfterFill() const noexcept      { return impl_->crashAfterFill; }
void DrumMachine::setSwitchAt (SwitchAt v) noexcept    { impl_->switchAt = (int) v; }
DrumMachine::SwitchAt DrumMachine::switchAt() const noexcept { return (SwitchAt) impl_->switchAt.load(); }
void DrumMachine::setMetronome (bool v) noexcept       { impl_->metronome = v; }
bool DrumMachine::metronome() const noexcept           { return impl_->metronome; }
void DrumMachine::setMetronomeMeter (const DrumMeter& meter) noexcept
{
    int sum = 0;
    for (auto g : meter.groups) sum += g;
    const DrumMeter plain = DrumMeter::of (meter.beats, meter.unit);
    const DrumMeter& m = plain.beats == meter.beats && plain.unit == meter.unit && sum == meter.beats ? meter : plain;
    impl_->clickMeter = packMeter (m);
    impl_->clickGroups = packGroups (m);
}
DrumMeter DrumMachine::metronomeMeter() const noexcept { return unpackMeter (impl_->clickMeter, impl_->clickGroups); }

// --- choosing ------------------------------------------------------------------------------------------------
void DrumMachine::selectPattern (int index, bool withKitAndTempo) noexcept
{
    if (index < 0 || index >= numPatterns()) return;
    impl_->pattern = index;
    if (! withKitAndTempo) return;
    if (const auto* p = impl_->live (index)) setTempo (p->bpm);
    if (const int k = findKit (impl_->names[(size_t) index].kit); k >= 0) selectKit (k);
}
int  DrumMachine::selectedPattern() const noexcept     { return impl_->pattern; }
void DrumMachine::setVariation (int v) noexcept        { impl_->variation = std::clamp (v, 0, kDrumVariations - 1); }
int  DrumMachine::variation() const noexcept           { return impl_->variation; }
int  DrumMachine::numKits() noexcept                   { return kNumKits; }
const DrumKitInfo& DrumMachine::kitInfo (int i) noexcept
{
    static const std::vector<DrumKitInfo> infos = []
    {
        std::vector<DrumKitInfo> v;
        for (int k = 0; k < kNumKits; ++k) v.push_back ({ kitText (k).id, kitText (k).name, kitText (k).note });
        return v;
    }();
    return infos[(size_t) std::clamp (i, 0, kNumKits - 1)];
}
int DrumMachine::findKit (const std::string& id) noexcept
{
    for (int i = 0; i < kNumKits; ++i) if (id == kitText (i).id) return i;
    return -1;
}
void DrumMachine::selectKit (int i) noexcept           { if (i >= 0 && i < kNumKits) impl_->kit = i; }
int  DrumMachine::selectedKit() const noexcept         { return impl_->kit; }

// --- mix -------------------------------------------------------------------------------------------------------
const ParamSpec& DrumMachine::spec (DrumParam p)       { return paramSpec ((int) p); }
const ParamSpec& DrumMachine::spec (DrumVoiceParam p)  { return voiceParamSpec ((int) p); }
void  DrumMachine::set (DrumParam p, float v) noexcept { if (p >= DrumParam::level && p < DrumParam::count) impl_->params[(size_t) p] = limited (spec (p), v); }
float DrumMachine::get (DrumParam p) const noexcept    { return p >= DrumParam::level && p < DrumParam::count ? impl_->params[(size_t) p].load() : 0.0f; }
void  DrumMachine::set (int sound, DrumVoiceParam p, float v) noexcept
{
    if (sound >= 0 && sound < kNumDrumSounds && p >= DrumVoiceParam::level && p < DrumVoiceParam::count) impl_->voiceParams[(size_t) sound][(size_t) p] = limited (spec (p), v);
}
float DrumMachine::get (int sound, DrumVoiceParam p) const noexcept
{
    return sound >= 0 && sound < kNumDrumSounds && p >= DrumVoiceParam::level && p < DrumVoiceParam::count ? impl_->voiceParams[(size_t) sound][(size_t) p].load() : 0.0f;
}
namespace
{
void setBit (std::atomic<uint32_t>& bits, int i, bool on) noexcept { if (i >= 0 && i < kDrumTracks) { if (on) bits |= 1u << i; else bits &= ~(1u << i); } }
}
void DrumMachine::setMute (int t, bool on) noexcept    { setBit (impl_->mutes, t, on); }
bool DrumMachine::muted (int t) const noexcept         { return t >= 0 && t < kDrumTracks && (impl_->mutes >> t & 1u) != 0; }
void DrumMachine::setSolo (int t, bool on) noexcept    { setBit (impl_->solos, t, on); }
bool DrumMachine::soloed (int t) const noexcept        { return t >= 0 && t < kDrumTracks && (impl_->solos >> t & 1u) != 0; }

// --- patterns ----------------------------------------------------------------------------------------------------
int DrumMachine::numPatterns() const noexcept          { return (int) impl_->names.size(); }
int DrumMachine::numFactoryPatterns() const noexcept   { return impl_->numFactory; }
namespace { const std::string kNoText; }
const std::string& DrumMachine::patternId (int i) const    { return i >= 0 && i < numPatterns() ? impl_->names[(size_t) i].id : kNoText; }
const std::string& DrumMachine::patternName (int i) const  { return i >= 0 && i < numPatterns() ? impl_->names[(size_t) i].name : kNoText; }
const std::string& DrumMachine::patternGenre (int i) const { return i >= 0 && i < numPatterns() ? impl_->names[(size_t) i].genre : kNoText; }
int DrumMachine::findPattern (const std::string& id) const noexcept
{
    for (int i = 0; i < numPatterns(); ++i) if (impl_->names[(size_t) i].id == id) return i;
    return -1;
}

DrumPattern DrumMachine::pattern (int i) const
{
    DrumPattern p;
    const auto* l = impl_->live (i);
    if (l == nullptr) return p;
    const auto& n = impl_->names[(size_t) i];
    p.id = n.id; p.name = n.name; p.genre = n.genre; p.kit = n.kit;
    l->read (p);
    return p;
}

bool DrumMachine::setPattern (int i, DrumPattern p)
{
    if (i < 0 || i >= numPatterns()) return false;
    sanitise (p);
    if (i < impl_->numFactory) p.id = impl_->names[(size_t) i].id;
    impl_->names[(size_t) i] = { p.id, p.name, p.genre, p.kit };
    impl_->replace (i, std::make_unique<LivePattern> (p));
    return true;
}

int DrumMachine::addPattern (DrumPattern p)
{
    if (numPatterns() >= kMaxPatterns) return -1;
    sanitise (p);
    impl_->replace (numPatterns(), std::make_unique<LivePattern> (p));
    impl_->names.push_back ({ p.id, p.name, p.genre, p.kit });
    return numPatterns() - 1;
}

bool DrumMachine::removeLastPattern()
{
    const int i = numPatterns() - 1;
    if (i < impl_->numFactory) return false;
    if (selectedPattern() == i) impl_->pattern = i - 1;
    impl_->names.pop_back();
    impl_->replace (i, nullptr);
    return true;
}

bool DrumMachine::restorePattern (int i)
{
    if (i < 0 || i >= impl_->numFactory) return false;
    auto all = factoryDrumPatterns();
    return setPattern (i, std::move (all[(size_t) i]));
}

DrumStep DrumMachine::step (int p, int s, int t, int i) const noexcept
{
    const auto* track = impl_->track (p, s, t);
    return track != nullptr && i >= 0 && i < kDrumSteps ? unpackStep (track->steps[(size_t) i]) : DrumStep {};
}
void DrumMachine::setStep (int p, int s, int t, int i, DrumStep v) noexcept
{
    auto* track = impl_->track (p, s, t);
    if (track == nullptr || i < 0 || i >= kDrumSteps) return;
    v.velocity = std::min<uint8_t> (v.velocity, 127);
    v.probability = std::min<uint8_t> (v.probability, 100);
    v.ratchet = std::clamp<uint8_t> (v.ratchet, 1, 8);
    v.shift = std::clamp<int8_t> (v.shift, -50, 50);
    track->steps[(size_t) i] = pack (v);
}
namespace
{
template <typename Fn> void edit (LiveTrack* track, Fn&& change) noexcept
{
    if (track == nullptr) return;
    auto h = unpackTrack (track->head);
    change (h);
    track->head = pack (h);                       // only the control thread writes it
}
}
void DrumMachine::setTrackLength (int p, int s, int t, int v) noexcept { edit (impl_->track (p, s, t), [v] (TrackHead& h) { h.length = std::clamp (v, 1, kDrumSteps); }); }
void DrumMachine::setTrackSound (int p, int s, int t, int v) noexcept  { edit (impl_->track (p, s, t), [v] (TrackHead& h) { h.sound = std::clamp (v, 0, kNumDrumSounds - 1); }); }
void DrumMachine::setTrackSwing (int p, int s, int t, int v) noexcept  { edit (impl_->track (p, s, t), [v] (TrackHead& h) { h.swing = std::clamp (v, 0, 100); }); }
void DrumMachine::setSectionBars (int p, int s, int bars) noexcept
{
    auto* l = impl_->live (p);
    if (l == nullptr || s < 0 || s >= kNumDrumSections) return;
    auto& head = l->sections[(size_t) s].head;
    head = packSection (std::clamp (bars, 0, 64), std::max (1, (int) (head.load() >> 8)));
}
void DrumMachine::setMeter (int p, const DrumMeter& meter) noexcept
{
    auto* l = impl_->live (p);
    if (l == nullptr) return;
    const DrumMeter plain = DrumMeter::of (meter.beats, meter.unit);
    int sum = 0;
    for (auto g : meter.groups) sum += g;
    const bool fits = plain.beats == meter.beats && plain.unit == meter.unit && sum == meter.beats;
    l->groups = packGroups (fits ? meter : plain);
    l->meter = packMeter (plain);
}
DrumMeter DrumMachine::meter (int p) const noexcept
{
    const auto* l = impl_->live (p);
    return l != nullptr ? unpackMeter (l->meter, l->groups) : DrumMeter {};
}
void DrumMachine::setSwing (int p, float percent, int unit) noexcept
{
    auto* l = impl_->live (p);
    if (l == nullptr || ! std::isfinite (percent)) return;
    l->swingUnit = unit == 8 ? 8 : 16;
    l->swing = std::clamp (percent, 50.0f, 80.0f);
}

// --- song ---------------------------------------------------------------------------------------------------------
void DrumMachine::setSong (const std::vector<DrumSongEntry>& entries) noexcept
{
    const int n = std::min ((int) entries.size(), kMaxSongEntries);
    for (int i = 0; i < n; ++i)
    {
        auto e = entries[(size_t) i];
        e.pattern = std::clamp (e.pattern, 0, kMaxPatterns - 1);
        e.section = std::clamp (e.section, 0, kNumDrumSections - 1);
        e.bars = std::clamp (e.bars, 0, 255);
        impl_->song[(size_t) i] = pack (e);
    }
    impl_->songLength = n;
}
std::vector<DrumSongEntry> DrumMachine::song() const
{
    std::vector<DrumSongEntry> out;
    for (int i = 0; i < impl_->songLength; ++i) out.push_back (impl_->entryAt (i));
    return out;
}
void DrumMachine::setSongLoop (bool v) noexcept        { impl_->songLoop = v; }
bool DrumMachine::songLoop() const noexcept            { return impl_->songLoop; }

// --- display --------------------------------------------------------------------------------------------------------
DrumStatus DrumMachine::status() const noexcept
{
    const uint64_t b = impl_->statusBits;
    DrumStatus s;
    s.running = (b & 1u) != 0; s.armed = (b & 2u) != 0; s.paused = (b & 4u) != 0; s.countIn = (b & 8u) != 0;
    s.pattern = (int) (b >> 8 & 0xFFFu) - 1;
    s.section = (int) (b >> 20 & 15u); s.variation = (int) (b >> 24 & 15u);
    s.beat = (int) (b >> 28 & 255u); s.bar = (int) (b >> 36 & 0xFFFFu); s.songEntry = (int) (b >> 52 & 0xFFu) - 1;
    s.position = impl_->statusPosition; s.bpm = impl_->statusBpm; s.gainReductionDb = impl_->statusReduction;
    return s;
}
uint32_t DrumMachine::hitCount (int sound) const noexcept    { return sound >= 0 && sound < kNumDrumSounds ? impl_->hits[(size_t) sound].load() : 0u; }
float    DrumMachine::hitVelocity (int sound) const noexcept { return sound >= 0 && sound < kNumDrumSounds ? impl_->hitLevels[(size_t) sound].load() : 0.0f; }
} // namespace mr
