#include "Tracks.h"
#include "Recorder.h"
#include "SongEdit.h"
#include "TakeWriter.h"

#include <map>
#include <set>

using namespace juce;

namespace song
{
namespace
{
var toVar (const Clip& c) { auto* y = new DynamicObject(); y->setProperty ("file", c.file); y->setProperty ("from", c.from); y->setProperty ("at", c.at); y->setProperty ("length", c.length); y->setProperty ("gain", c.gainDb); y->setProperty ("fadeIn", c.fadeIn); y->setProperty ("fadeOut", c.fadeOut); return var (y); }
std::vector<Clip> clipsFrom (const var& list, int files)
{
    std::vector<Clip> out; if (const auto* b = list.getArray()) for (const auto& y : *b) { Clip c; c.file = y["file"]; c.from = y["from"]; c.at = y["at"]; c.length = y["length"]; c.gainDb = jlimit (-90.0f, 24.0f, (float) y["gain"]); c.fadeIn = jmax (0, (int) y["fadeIn"]); c.fadeOut = jmax (0, (int) y["fadeOut"]); if (isPositiveAndBelow (c.file, files) && c.from >= 0 && c.at >= 0 && c.length > 0) out.push_back (c); } return out;
}
}
// Whatever is new since version 1 is written only when it is used, so that a song without it stays as it was and an older app opens it.
String toJson (const State& s)
{
    auto* o = new DynamicObject(); const var whole (o); o->setProperty ("format", "Modular Rig song"); o->setProperty ("version", 1); o->setProperty ("rate", s.rate); o->setProperty ("bpm", s.bpm); o->setProperty ("beats", s.beats); if (s.masterDb != 0.0f) o->setProperty ("master", s.masterDb); if (s.withDrums) o->setProperty ("withDrums", true); if (s.withLoops) o->setProperty ("withLoops", true); Array<var> files, tracks;
    for (const auto& f : s.files) { auto* x = new DynamicObject(); x->setProperty ("name", f.name); x->setProperty ("title", f.title); x->setProperty ("length", f.length); x->setProperty ("channels", f.channels); if (f.dry) x->setProperty ("dry", true); if (f.from.isNotEmpty()) x->setProperty ("from", f.from); files.add (var (x)); }
    for (const auto& t : s.tracks)
    {
        auto* x = new DynamicObject(); x->setProperty ("name", t.name); x->setProperty ("gain", t.gainDb); x->setProperty ("pan", t.pan); x->setProperty ("mute", t.mute); x->setProperty ("solo", t.solo); x->setProperty ("through", t.through); if (t.input != 0) x->setProperty ("input", t.input); Array<var> clips, choices;
        for (const auto& c : t.clips) clips.add (toVar (c));
        for (const auto& c : t.choices) { auto* y = new DynamicObject(); y->setProperty ("from", c.from); y->setProperty ("to", c.to); y->setProperty ("chosen", c.chosen); Array<var> takes; for (const auto& v : c.versions) { auto* z = new DynamicObject(); Array<var> in; for (const auto& k : v.clips) in.add (toVar (k)); z->setProperty ("name", v.name); z->setProperty ("clips", in); takes.add (var (z)); } y->setProperty ("takes", takes); choices.add (var (y)); }
        if (t.notes.is) x->setProperty ("notes", toVar (t.notes)); if (! choices.isEmpty()) x->setProperty ("choices", choices); x->setProperty ("clips", clips); tracks.add (var (x));
    }
    o->setProperty ("files", files); o->setProperty ("tracks", tracks); return JSON::toString (whole);
}
std::optional<State> fromJson (const String& text, String& error)
{
    const auto fail = [&] (const char* s) { error = s; return std::optional<State>(); }; const auto v = JSON::parse (text); if (v["format"].toString() != "Modular Rig song") return fail ("This is not a song of Modular Rig"); if ((int) v["version"] > 1) return fail ("This song was made by a newer version");
    State s; s.rate = v["rate"]; s.bpm = jlimit (20.0, 400.0, (double) v["bpm"]); s.beats = jlimit (1, 16, (int) v["beats"]); s.masterDb = jlimit (-60.0f, 12.0f, (float) v["master"]); s.withDrums = v["withDrums"]; s.withLoops = v["withLoops"]; if (! (s.rate >= 8000.0 && s.rate <= 384000.0)) return fail ("The song file is damaged");
    if (const auto* a = v["files"].getArray()) for (const auto& x : *a) s.files.push_back ({ x["name"].toString(), x["title"].toString(), jmax ((int64) 0, (int64) x["length"]), jlimit (1, 2, (int) x["channels"]), (bool) x["dry"], x["from"].toString() });
    if (const auto* a = v["tracks"].getArray()) for (int i = 0; i < jmin (kTracks, a->size()); ++i)
    {
        const auto& x = a->getReference (i); const int files = (int) s.files.size(); auto& t = s.tracks[(size_t) i]; t.name = x["name"].toString(); t.gainDb = jlimit (-90.0f, 12.0f, (float) x["gain"]); t.pan = jlimit (-1.0f, 1.0f, (float) x["pan"]); t.mute = x["mute"]; t.solo = x["solo"]; t.through = x["through"]; t.input = jlimit (0, (int) Tracks::From::mic, (int) x["input"]); t.notes = partFrom (x["notes"], files); t.clips = clipsFrom (x["clips"], files);
        if (const auto* b = x["choices"].getArray()) for (const auto& y : *b) { Choice c; c.from = jmax ((int64) 0, (int64) y["from"]); c.to = y["to"]; if (const auto* k = y["takes"].getArray()) for (const auto& z : *k) c.versions.push_back ({ z["name"].toString(), clipsFrom (z["clips"], files) }); c.chosen = y["chosen"]; if (c.to > c.from && isPositiveAndBelow (c.chosen, (int) c.versions.size())) t.choices.push_back (std::move (c)); }
    }
    return s;
}
bool split (Track& t, int i, Frame at)
{
    if (! isPositiveAndBelow (i, (int) t.clips.size())) return false; auto& c = t.clips[(size_t) i]; if (at <= c.at || at >= c.end()) return false; auto rest = c; rest.from += at - c.at; rest.length = c.end() - at; rest.at = at; rest.fadeIn = 0; c.length = at - c.at; c.fadeOut = 0; t.clips.insert (t.clips.begin() + i + 1, rest); return true;
}
void place (Track& t, Clip c)
{
    if (c.at < 0) { c.from -= c.at; c.length += c.at; c.at = 0; } if (c.length <= 0) return; std::vector<Clip> kept;
    for (const auto& x : t.clips)
    {
        if (x.end() <= c.at || x.at >= c.end()) { kept.push_back (x); continue; }
        if (x.at < c.at) { auto a = x; a.length = c.at - x.at; a.fadeOut = 0; kept.push_back (a); } if (x.end() > c.end()) { auto b = x; b.from += c.end() - x.at; b.length = x.end() - c.end(); b.at = c.end(); b.fadeIn = 0; kept.push_back (b); }
    }
    kept.push_back (c); std::sort (kept.begin(), kept.end(), [] (auto& a, auto& b) { return a.at < b.at; }); t.clips = std::move (kept);
}
} // namespace song

namespace
{
using song::Frame;
constexpr int kPage = 16384, kAhead = 6, kPeak = 512;      // frames of a piece that is read at once, pieces kept ready in front of the player, frames of one point of the picture
constexpr double kRamp = 0.0015;                            // seconds: long enough not to click, short enough to keep the first stroke
constexpr double kEdge = 0.002;                             // seconds: where a clip was cut out of a longer sound, so that the cut is not heard
constexpr int kFirstBar = 840;                              // bars that the clock of the song is ahead: a count-in never goes below nothing, and every pattern of up to eight bars begins with bar 1

struct Page { std::array<float, kPage> l, r; };
// A file of the song. Its pieces are brought in and taken away by the loader, at the rate of the device; the audio thread only looks whether one is there.
struct Source
{
    Source (const File& f, Frame n, std::shared_ptr<const RateChange> c) : file (f), length (n), change (std::move (c)), frames (change->length (n)), pages ((size_t) (frames / kPage + 1)), gone (! f.existsAsFile()) {}
    ~Source() { for (auto& p : pages) delete p.load(); }
    bool open() { if (reader != nullptr) return true; if (broken) return false; if (auto in = file.createInputStream()) reader.reset (WavAudioFormat().createReaderFor (in.release(), true)); broken = reader == nullptr; if (broken) gone.store (true); return ! broken; }
    std::unique_ptr<Page> read (int64 i)
    {
        auto p = std::make_unique<Page>(); p->l.fill (0.0f); p->r.fill (0.0f); if (! open()) return p; float* d[] { p->l.data(), p->r.data() }; const Frame at = i * kPage; const int n = (int) jlimit ((Frame) 0, (Frame) kPage, change->length (reader->lengthInSamples) - at); if (n <= 0) return p;
        if (change->same()) { reader->read (d, reader->numChannels > 1 ? 2 : 1, at, n); if (reader->numChannels < 2) p->r = p->l; return p; }
        const Frame first = change->first (at), last = change->last (at + n - 1), a = jmax ((Frame) 0, first), b = jmin (reader->lengthInSamples, last + 1); AudioBuffer<float> in (2, (int) (last - first + 1)); in.clear(); if (b > a) reader->read (&in, (int) (a - first), (int) (b - a), a, true, true); for (int c = 0; c < 2; ++c) change->make (at, n, in.getReadPointer (c), first, d[c]); return p;
    }
    const File file; const Frame length; const std::shared_ptr<const RateChange> change; const Frame frames; std::vector<std::atomic<Page*>> pages; std::unique_ptr<AudioFormatReader> reader; bool broken = false; std::atomic<bool> gone { false };      // length: in samples of the song, frames: of the device
    std::vector<uint8> peak; std::atomic<int> looked { 0 };          // points of the picture that are ready
};
struct Part { std::shared_ptr<Source> source; song::Clip clip; float gain = 1.0f; };
struct Lane { std::vector<Part> parts; float left = 1.0f, right = 1.0f; bool heard = false, through = false, mic = false; NoteLane notes; };
struct Plan { std::array<Lane, song::kTracks> lanes; Frame length = 0; double beat = 24000.0, bpm = 120.0; int beats = 4; float master = 1.0f; bool anyNotes = false; };      // never changed once it is handed over. In samples of the device

// One stretch of one track, added to l and r. page: where a piece comes from.
template <typename GetPage>
float pour (const Lane& t, Frame pos, int n, float* l, float* r, float fromL, float toL, float fromR, float toR, GetPage&& page)
{
    float top = 0.0f; const float k = 1.0f / (float) jmax (1, n);
    for (const auto& p : t.parts)
    {
        const auto& c = p.clip; const Frame a = jmax (pos, c.at), b = jmin (pos + n, c.end()); if (a >= b) continue;
        for (Frame at = a; at < b;)
        {
            const Frame in = c.from + at - c.at; const int64 index = in / kPage; const int offset = (int) (in % kPage), m = (int) jmin (b - at, (Frame) (kPage - offset)); const Page* q = in < p.source->frames ? page (*p.source, index) : nullptr;
            if (q != nullptr) for (int i = 0; i < m; ++i)
            {
                const Frame here = at + i - c.at, left = c.end() - 1 - (at + i); float g = p.gain; if (here < c.fadeIn) g *= (float) here / (float) c.fadeIn; if (left < c.fadeOut) g *= (float) left / (float) c.fadeOut;
                const int o = (int) (at + i - pos); const float u = (float) o * k, x = q->l[(size_t) (offset + i)] * g * (fromL + (toL - fromL) * u), y = q->r[(size_t) (offset + i)] * g * (fromR + (toR - fromR) * u); l[o] += x; r[o] += y; top = jmax (top, std::abs (x), std::abs (y));
            }
            at += m;
        }
    }
    return top;
}

// The clips of one track in the samples that are played, cut edges softened. Two that were one before go on without a seam.
template <typename GetSource>
void lay (std::vector<Part>& out, const std::vector<song::Clip>& clips, const std::vector<song::Audio>& files, const RateChange& r, double rate, GetSource&& source)
{
    const int edge = (int) (rate * kEdge);
    for (size_t i = 0; i < clips.size(); ++i)
    {
        const auto& c = clips[i]; if (! isPositiveAndBelow (c.file, (int) files.size())) continue; const bool from = i > 0 && song::joined (clips[i - 1], c), to = i + 1 < clips.size() && song::joined (c, clips[i + 1]); Part p { source (c.file), c, Decibels::decibelsToGain (c.gainDb, -90.0f) }; auto& d = p.clip;
        d.at = r.there (c.at); d.length = r.there (c.end()) - d.at; d.from = from && ! out.empty() ? out.back().clip.from + out.back().clip.length : r.there (c.from); d.fadeIn = (int) r.there (c.fadeIn); d.fadeOut = (int) r.there (c.fadeOut);
        const int most = (int) jmin ((Frame) edge, d.length / 2); if (c.from > 0 && ! from) d.fadeIn = jmax (d.fadeIn, most); if (c.from + c.length < files[(size_t) c.file].length && ! to) d.fadeOut = jmax (d.fadeOut, most); if (d.length > 0) out.push_back (std::move (p));
    }
}
void levels (Lane& l, const song::Track& t, bool heard) { const float g = Decibels::decibelsToGain (t.gainDb, -90.0f); l.heard = heard; l.through = t.through; l.left = heard ? g * jmin (1.0f, 1.0f - t.pan) : 0.0f; l.right = heard ? g * jmin (1.0f, 1.0f + t.pan) : 0.0f; }
bool anySolo (const song::State& s) { for (const auto& t : s.tracks) if (t.solo && ! t.mute) return true; return false; }
bool fromMic (const song::State& s, const song::Track& t) { return ! t.clips.empty() && s.files[(size_t) t.clips.front().file].from == "mic"; }
bool sounds (const song::Track& t, bool solo) { return ! t.mute && (! solo || t.solo); }
song::NoteTake together (const song::NotePart& p) { song::NoteTake all; for (const auto& t : p.takes) if (t.on) { all.notes.insert (all.notes.end(), t.notes.begin(), t.notes.end()); all.controls.insert (all.controls.end(), t.controls.begin(), t.controls.end()); } song::sort (all); return all; }
void sound (float* l, float* r, int n, double& age, double rate, float tone) { for (int i = 0; i < n; ++i) { if (const double t = age / rate; t < 0.05) { const float x = 0.35f * (float) (std::sin (MathConstants<double>::twoPi * tone * t) * std::exp (-t * 90.0)); l[i] += x; r[i] += x; } age += 1.0; } }
constexpr const char* kFull = "The disk is full";
} // namespace

struct Tracks::Impl : Thread
{
    Impl() : Thread ("Tracks"), change (std::make_shared<RateChange> (48000, 48000)) { for (auto* set : { &mix, &quiet, &heard, &into, &voice, &aside, &ticks }) for (auto& m : *set) m.resize ((size_t) Tracks::kMost, 0.0f); }
    ~Impl() override { stopThread (20000); finish(); delete plan.exchange (nullptr); for (auto& r : retired) delete r.plan; for (auto& r : retired) delete r.page; }

    // ---- what the audio thread uses. Every place here is in samples of the device.
    std::atomic<Plan*> plan { nullptr }; std::atomic<bool> want { false }, inside { false }, clicks { false }; std::atomic<Frame> jump { -1 }, shown { 0 }, cycleFrom { 0 }, cycleTo { 0 }; std::atomic<uint32> rounds { 0 }; std::atomic<int> late { 0 }, armed { -1 }, lead { 0 }, hush { 0 };
    std::atomic<Frame> until { 0 }, back { 0 }, punch { 0 }, began { -1 }; std::atomic<bool> ended { false }; std::atomic<From> from { From::rig }; std::array<std::atomic<float>, song::kTracks> tops {}; std::atomic<float> masterTop { 0.0f }, leadLeft { 0.0f };      // back: from here on the old take is heard again, although the new one is still coming in
    std::array<std::vector<float>, 2> mix, quiet, heard, into, voice, aside, ticks; const float* sides[2] {}; bool sends = false, sendsMic = false; struct Piece { int at, n; }; std::array<Piece, 64> pieces {}; int numPieces = 0;      // heard: this block for the output, ticks: the click, into: for the rig, voice: for its microphone, pieces: what of it belongs to the take
    Frame pos = 0; double clickAge = 1.0e9; float gate = 0.0f, step = 0.01f, clickTone = 1000.0f, master = 1.0f, masterWas = 1.0f; double rate = 48000.0, leadAt = 0.0; bool leading = false, counting = false; std::array<std::array<float, 2>, song::kTracks> last {}; std::unique_ptr<TakeWriter> take;
    bool runs = false; double clockAt = 0.0, clockBeat = 24000.0, clockBpm = 120.0; int clockBeats = 4;      // the clock of this block
    // ---- notes, the audio thread
    NotePlayer keys; std::atomic<bool> noteTake { false }, letGo { false }, began2 { false }; std::atomic<int> listens { -1 }; struct Stretch { int at, n; Frame pos; }; std::array<Stretch, 64> stretches {}; int numStretches = 0, blockSize = 0; bool sentLast = false; AbstractFifo fifo { 16384 }; std::vector<song::Heard> queue { 16384 }; std::array<std::array<float, 2>, song::kTracks> own {};
    void hear (Frame at, const mr::NoteEvent& e) noexcept { const auto w = fifo.write (1); if (w.blockSize1 > 0) queue[(size_t) w.startIndex1] = { at, e }; else late.fetch_add (1); }
    // ---- notes, the other threads. played: in samples of the song.
    std::vector<song::Heard> played; std::array<std::shared_ptr<NoteVoice>, song::kTracks> voices; CriticalSection noteLock, diskLock; uint32 noted = 0; size_t notedCount = 0;
    File running() const { return home.getChildFile ("Audio").getChildFile ("running.notes"); }
    void drain() { const ScopedLock l (noteLock); const auto r = fifo.read (fifo.getNumReady()); const auto add = [this] (song::Heard h) { h.at = change->back (h.at); played.push_back (h); }; for (int i = 0; i < r.blockSize1; ++i) add (queue[(size_t) (r.startIndex1 + i)]); for (int i = 0; i < r.blockSize2; ++i) add (queue[(size_t) (r.startIndex2 + i)]); }
    // Once a second what was played so far goes to the disk, beside it first: a crash costs a second.
    void keep()
    {
        drain(); const ScopedLock d (diskLock); if (! noteTake.load() || Time::getMillisecondCounter() - noted < 1000) return; noted = Time::getMillisecondCounter(); String s; { const ScopedLock l (noteLock); if (played.size() == notedCount) return; notedCount = played.size(); s << onTrack << " " << shift << "\n"; for (const auto& h : played) s << h.at << " " << (int) h.e.kind << " " << (int) h.e.note << " " << (int) h.e.channel << " " << h.e.value << "\n"; }
        Disk::text (running(), s);
    }
    static std::vector<song::Heard> readNotes (const File& f, int& track, Frame& shift)
    {
        std::vector<song::Heard> all; StringArray lines; f.readLines (lines); if (lines.isEmpty()) return all; track = lines[0].getIntValue(); shift = lines[0].fromFirstOccurrenceOf (" ", false, false).getLargeIntValue();
        for (int i = 1; i < lines.size(); ++i) { const auto w = StringArray::fromTokens (lines[i], " ", ""); if (w.size() < 5) continue; song::Heard h; h.at = w[0].getLargeIntValue(); h.e.kind = (mr::NoteEvent::Kind) jlimit (0, 11, w[1].getIntValue()); h.e.note = (unsigned char) jlimit (0, 127, w[2].getIntValue()); h.e.channel = (unsigned char) (w[3].getIntValue() & 15); h.e.value = w[4].getFloatValue(); all.push_back (h); } return all;
    }
    void addTake (song::State& s, int track, const std::vector<song::Heard>& all, Frame end, Frame earlier, const String& name) const { auto& p = s.tracks[(size_t) track].notes; p.is = true; auto t = song::takeFrom (all, end, earlier); t.name = name.isNotEmpty() ? name : "Take " + String (p.takes.size() + 1); if (! p.layers) for (auto& x : p.takes) x.on = false; p.takes.push_back (std::move (t)); }
    void finishNotes()
    {
        const int track = onTrack; armed.store (-1); while (inside.load()) Thread::yield(); noteTake.store (false); drain(); onTrack = -1; until.store (0); back.store (0); ended.store (false); const ScopedLock d (diskLock);
        if (played.empty()) { running().deleteFile(); return; } step1(); addTake (state, track, played, change->back (shown.load()), shift, {}); dirty = true; build(); played.clear();      // the copy on the disk stays until the song is saved with these notes in it
    }

    // ---- the message thread. Every place here is in samples of the song.
    song::State state; std::vector<song::State> before, after; File home; bool dirty = false; int beatsIn = 4, onTrack = -1; Frame shift = 0, partFrom = 0, partTo = 0; std::pair<Frame, Frame> cycle { 0, 0 }; std::vector<std::shared_ptr<Source>> sources; String takeName; StringArray backAgain, unsaved; Taken taken; std::shared_ptr<const RateChange> change;
    CriticalSection lock; std::shared_ptr<Plan> wanted;           // the loader's copy of the plan, and the lock between it and the message thread. The audio thread knows neither.
    struct Retired { Plan* plan; Page* page; uint32 round; }; std::vector<Retired> retired;
    // What the audio thread may still be looking at is kept until it has come round twice.
    void sweep() { const ScopedLock l (lock); const auto now = rounds.load(); std::erase_if (retired, [&] (auto& r) { if (now - r.round < 2) return false; delete r.plan; delete r.page; return true; }); }
    void retire (Page* p) { const ScopedLock l (lock); retired.push_back ({ nullptr, p, rounds.load() }); }
    void step1() { before.push_back (state); after.clear(); if (before.size() > 200) before.erase (before.begin()); }

    // The song or the device has another rate: everything that is laid out for the audio thread is laid out again.
    void tune (double r) { const auto keepAt = change->back (jump.load() >= 0 ? jump.load() : shown.load()); rate = r; step = (float) (1.0 / (kRamp * r)); change = std::make_shared<RateChange> (roundToInt (state.rate), roundToInt (r)); sources.clear(); for (auto& v : voices) v = nullptr; const auto [a, b] = cycle; cycleTo.store (0); cycleFrom.store (change->there (a)); cycleTo.store (b > a ? change->there (b) : 0); jump.store (change->there (keepAt)); }
    File audio() const { return home.getChildFile ("Audio"); }
    std::shared_ptr<Source> sourceOf (int file) { if (sources.size() < state.files.size()) sources.resize (state.files.size()); auto& s = sources[(size_t) file]; const auto& f = state.files[(size_t) file]; if (s == nullptr || s->length != f.length || s->file.getFileName() != f.name) s = std::make_shared<Source> (audio().getChildFile (f.name), f.length, change); return s; }
    NoteLane lane (size_t i)
    {
        NoteLane n; const auto& p = state.tracks[i].notes; auto& v = voices[i]; if (! p.is || p.instrument.isEmpty()) v = nullptr;
        else if (v == nullptr || v->id != p.instrument || v->resource != p.resource)
        {
            v = nullptr; if (Tracks::makeInstrument) if (auto e = Tracks::makeInstrument (p.instrument))
            {
                v = std::make_shared<NoteVoice>(); v->id = p.instrument; v->resource = p.resource; e->prepare (rate, Tracks::kMost); if (std::string why; p.resource.isNotEmpty()) e->loadResource (p.resource.toStdString(), why); v->dials = std::vector<std::atomic<float>> (p.settings.size()); for (size_t k = 0; k < p.settings.size(); ++k) { e->setParameter ((int) k, p.settings[k]); v->dials[k].store (p.settings[k]); } e->reset(); v->effect = std::move (e); v->l.resize ((size_t) Tracks::kMost); v->r.resize ((size_t) Tracks::kMost);
            }
        }
        else if (v->dials.size() == p.settings.size()) v->turn (p.settings);
        else { v = nullptr; return lane (i); }
        n.voice = v; n.layers = p.layers; n.on = p.is && ! p.frozen && (p.instrument.isEmpty() || v != nullptr); if (n.on) { auto all = together (p); if (! change->same()) { for (auto& x : all.notes) { const auto end = change->there (x.end()); x.at = change->there (x.at); x.length = jmax ((Frame) 1, end - x.at); } for (auto& x : all.controls) x.at = change->there (x.at); } n.notes = std::move (all.notes); n.controls = std::move (all.controls); } return n;
    }
    void build()
    {
        auto p = std::make_unique<Plan>(); const bool solo = anySolo (state); p->length = change->there (state.length()); p->bpm = state.bpm; p->beat = rate * 60.0 / state.bpm; p->beats = state.beats; p->master = Decibels::decibelsToGain (state.masterDb, -60.0f); const auto source = [this] (int f) { return sourceOf (f); };
        for (size_t i = 0; i < state.tracks.size(); ++i)
        {
            const auto& t = state.tracks[i]; auto& l = p->lanes[i]; levels (l, t, sounds (t, solo)); l.notes = lane (i); p->anyNotes = p->anyNotes || t.notes.is;
            if (const auto& np = t.notes; np.is && np.render >= 0 && (np.frozen || (np.instrument.isNotEmpty() && voices[i] == nullptr))) { song::Clip c; c.file = np.render; c.at = np.renderAt; c.length = np.renderLength; lay (l.parts, { c }, state.files, *change, rate, source); } if (! t.notes.is) lay (l.parts, t.clips, state.files, *change, rate, source); l.mic = fromMic (state, t);
        }
        auto copy = std::make_shared<Plan> (*p); { const ScopedLock l (lock); wanted = copy; } if (auto* old = plan.exchange (p.release())) { const ScopedLock l (lock); retired.push_back ({ old, nullptr, rounds.load() }); } notify();
    }

    // ---- the loader
    void run() override { uint32 looked = 0; while (! threadShouldExit()) { serve(); if (const auto now = Time::getMillisecondCounter(); now - looked > 1500) { looked = now; watch(); } sweep(); keep(); wait (12); } }
    static std::set<Source*> all (const Plan& p) { std::set<Source*> s; for (const auto& t : p.lanes) for (const auto& q : t.parts) s.insert (q.source.get()); return s; }
    // Files come and go: a drive that is taken off, a file that is put back where it was.
    void watch()
    {
        std::shared_ptr<Plan> p; { const ScopedLock l (lock); p = wanted; } if (p == nullptr) return; for (auto* s : all (*p))
        {
            const bool there = s->file.existsAsFile(); if (! there) { s->gone.store (true); continue; } if (! s->gone.load()) continue; s->reader.reset(); s->broken = false; if (! s->open()) continue;
            for (auto& q : s->pages) if (auto* old = q.exchange (nullptr)) retire (old); s->looked.store (0); s->gone.store (false);
        }
    }
    void ranges (const Plan& p, std::map<Source*, std::vector<std::pair<int64, int64>>>& out) const
    {
        const auto add = [&] (Frame at, int ahead) { for (const auto& t : p.lanes) for (const auto& q : t.parts) { const auto& c = q.clip; const Frame a = jmax (c.at, at - 2048), b = jmin (c.end(), at + (Frame) ahead * kPage); if (a >= b) continue; out[q.source.get()].push_back ({ (c.from + a - c.at) / kPage, (c.from + b - 1 - c.at) / kPage }); } };
        const auto j = jump.load(); const Frame at = j >= 0 ? j : shown.load(); add (at, kAhead); if (cycleTo.load() > cycleFrom.load()) add (cycleFrom.load(), 2);
    }
    void serve()
    {
        std::shared_ptr<Plan> p; { const ScopedLock l (lock); p = wanted; } if (p == nullptr) return; std::map<Source*, std::vector<std::pair<int64, int64>>> need; ranges (*p, need);
        // The nearest pieces first, all tracks in turn; then what is far away is given back.
        for (int64 k = 0; k <= kAhead + 2; ++k) for (auto& [s, r] : need) for (auto [a, b] : r) if (const auto i = a + k; i <= b && i < (int64) s->pages.size() && s->pages[(size_t) i].load() == nullptr) { s->pages[(size_t) i].store (s->read (i).release()); if (threadShouldExit()) return; }
        const auto every = all (*p);
        for (auto* s : every) { const auto n = need.find (s); for (size_t i = 0; i < s->pages.size(); ++i) { if (s->pages[i].load() == nullptr) continue; bool keepIt = false; if (n != need.end()) for (auto [a, b] : n->second) keepIt = keepIt || ((int64) i >= a - 1 && (int64) i <= b + 1); if (! keepIt) retire (s->pages[i].exchange (nullptr)); } }
        // The pictures, a little at a time, when nothing is urgent.
        for (auto* s : every) if (s->looked.load() < (int) (s->length / kPeak + 1) && s->open()) { look (*s); break; }
    }
    void look (Source& s)
    {
        const int points = (int) (s.length / kPeak + 1); if ((int) s.peak.size() != points) s.peak.assign ((size_t) points, 0); AudioBuffer<float> b (2, kPeak * 256); int at = s.looked.load(); const auto t0 = Time::getMillisecondCounter();
        while (at < points && ! threadShouldExit() && Time::getMillisecondCounter() - t0 < 25)
        {
            const Frame start = (Frame) at * kPeak; const int n = (int) jlimit ((Frame) 0, (Frame) b.getNumSamples(), s.length - start); b.clear(); if (n > 0) s.reader->read (&b, 0, n, start, true, true);
            for (int k = 0; k < 256 && at < points; ++k, ++at) { float top = 0.0f; const int a = k * kPeak, m = jlimit (0, kPeak, n - a); if (m > 0) top = jmax (b.getMagnitude (0, a, m), b.getMagnitude (1, a, m)); s.peak[(size_t) at] = (uint8) roundToInt (255.0f * std::sqrt (jmin (1.0f, top))); }
            s.looked.store (at);
        }
    }

    // ---- a take
    static song::Audio named (const String& file, Frame n, From what) { song::Audio a { file, "Take " + String (file.retainCharacters ("0123456789").getIntValue()), n, 2 }; a.dry = what == From::input || what == From::mic; a.from = what == From::drums ? "drums" : what == From::loops ? "loops" : what == From::mic ? "mic" : ""; if (what == From::drums) a.title = "Drums " + a.title.fromFirstOccurrenceOf (" ", false, false); if (what == From::loops) a.title = "Loops " + a.title.fromFirstOccurrenceOf (" ", false, false); return a; }
    // Puts a file on its track: the whole of it, or the asked part. One that ended before the part did is only laid beside what is there.
    void put (song::State& s, int track, const song::Audio& a, Frame start, Frame shift1, Frame from1, Frame to1)
    {
        s.files.push_back (a); song::Clip c; c.file = (int) s.files.size() - 1; c.length = a.length; c.at = start; auto& t = s.tracks[(size_t) track]; const bool part = to1 > from1; bool early = false;
        // The player heard the backing later than it left, and the take came in later still: it is put where it was meant.
        if (part) { c.from = jmin (shift1, a.length - 1); c.at = from1; c.length = jmin (to1 - from1, a.length - c.from); early = c.length < to1 - from1 - (Frame) (s.rate * 0.01); }
        else if (shift1 > 0) { const Frame x = jmin (shift1, a.length - 1); c.at -= jmin (x, start); if (x > start) { c.from += x - start; c.length -= x - start; } }
        c.fadeIn = c.fadeOut = (int) jmin (c.length / 2, (Frame) (s.rate * 0.003)); const Frame lo = part ? from1 : c.at, hi = part ? to1 : c.end(); const auto old = song::cut (t, lo, hi); const bool use = ! early || old.empty();
        const String was = old.size() == 1 ? s.files[(size_t) old[0].file].title : String ("Before"); taken = { track, song::retake (t, lo, hi, c, a.title + (early ? ", short" : ""), was, use), use, early, a.dry };
    }
    void finish()
    {
        if (noteTake.load()) { finishNotes(); return; }
        if (take == nullptr) return; const int track = onTrack; armed.store (-1); while (inside.load()) Thread::yield(); const Frame start = change->back (began.load()), n = take->frames.load(); auto done = std::move (take); done->stopThread (20000); done.reset(); onTrack = -1; until.store (0); back.store (0); ended.store (false);
        const auto file = audio().getChildFile (takeName), note = file.withFileExtension ("note"); if (n <= 0 || start < 0) { note.deleteFile(); file.deleteFile(); return; }
        // What was counted is what the audio thread handed over; what is in the file is what counts.
        std::unique_ptr<AudioFormatReader> r (WavAudioFormat().createReaderFor (file.createInputStream().release(), true)); const Frame there = r != nullptr ? r->lengthInSamples : 0; r.reset(); if (there <= 0) { note.deleteFile(); return; }
        step1(); put (state, track, named (takeName, there, from.load()), start, shift, partFrom, partTo); unsaved.add (note.getFullPathName()); dirty = true; build();
    }
};

Tracks::Tracks() : impl_ (std::make_unique<Impl>()) {}
Tracks::~Tracks() = default;

// ==== the audio thread ====
Tracks::Sides Tracks::send() const noexcept { return impl_->sends ? impl_->sides : nullptr; }
const float* Tracks::sendMic() const noexcept { return impl_->sendsMic ? impl_->voice[0].data() : nullptr; }
bool Tracks::clock (mr::Transport& t) const noexcept
{
    const auto& m = *impl_; if (! m.runs) return false; t.bpm = m.clockBpm; t.ppq = m.clockAt / m.clockBeat + (double) kFirstBar * m.clockBeats; t.playing = true; return true;
}
void Tracks::end (float* const* out, int outs, const Sides* sources, int n) noexcept
{
    auto& m = *impl_; n = jmin (n, kMost); { const float a = m.masterWas, k = (m.master - a) / (float) jmax (1, n); float top = 0.0f; for (int c = 0; c < jmin (2, outs); ++c) if (out[c] != nullptr) { const auto* x = m.heard[(size_t) c].data(); const auto* y = m.ticks[(size_t) c].data(); for (int i = 0; i < n; ++i) { const float v = x[i] * (a + k * (float) i); top = jmax (top, std::abs (v)); out[c][i] += v + y[i]; } } m.masterWas = m.master; if (top > m.masterTop.load()) m.masterTop.store (top); }
    if (m.take != nullptr) for (int k = 0; k < m.numPieces; ++k) { const auto [at, len] = m.pieces[(size_t) k]; const Sides what = sources != nullptr ? sources[(size_t) m.from.load()] : nullptr; const float* a = what != nullptr && what[0] != nullptr ? what[0] + at : m.quiet[0].data(); const float* b = what != nullptr && what[1] != nullptr ? what[1] + at : a; m.take->push (a, b, len); }
    m.numPieces = 0; m.inside.store (false);
}
int Tracks::begin (int total, bool whole) noexcept
{
    auto& m = *impl_; m.inside.store (true); m.rounds.fetch_add (1); const Plan* p = m.plan.load(); total = jmin (total, kMost); m.numPieces = 0; float* const out[2] { m.heard[0].data(), m.heard[1].data() }; for (size_t c = 0; c < 2; ++c) for (auto* x : { &m.heard, &m.into, &m.voice, &m.ticks }) std::fill ((*x)[c].begin(), (*x)[c].begin() + total, 0.0f);
    m.numStretches = 0; m.keys.start(); if (m.letGo.exchange (false)) for (int t = 0; t < song::kTracks; ++t) m.keys.release (t, 0); m.sides[0] = m.into[0].data(); m.sides[1] = m.into[1].data(); m.sends = m.sendsMic = false; m.runs = false; if (p != nullptr) { m.master = p->master; for (const auto& l : p->lanes) if (l.through && l.heard && (m.want.load() || m.gate > 0.0f)) (l.mic ? m.sendsMic : m.sends) = true; }
    int done = 0; if (p != nullptr) while (done < total)
    {
        int n = total - done; const bool want = m.want.load(); const Frame j = m.jump.load(); const bool moves = j >= 0; if (! want && m.leading) { m.leading = false; m.gate = 0.0f; m.leadLeft.store (0.0f); }      // stopped before it had begun
        if (! want && m.gate <= 0.0f) { if (! whole && done > 0) break; if (moves) { m.jump.store (-1); m.pos = j; } m.leading = false; m.shown.store (m.pos); for (int t = 0; t < song::kTracks; ++t) m.keys.release (t, done); done = total; break; }
        if (moves && m.gate <= 0.0f) { if (! whole && done > 0) break; m.jump.store (-1); m.pos = j; m.leading = false; }
        const bool leaving = m.jump.load() >= 0; if (leaving) n = jmin (n, jmax (1, (int) std::ceil (m.gate / m.step)));      // first quiet, then the new place; a take waits for it
        // Bars in front of a take: only the click is heard, and the song waits. Or a moment of silence, so that the drums know the bar before it comes.
        if (! leaving) { const int beats = m.lead.exchange (0), hush = m.hush.exchange (0); if (beats > 0 || hush > 0) { m.leading = true; m.counting = beats > 0; m.leadAt = beats > 0 ? (double) beats * p->beat : (double) hush; } }
        if (done == 0) { m.runs = true; m.clockAt = (double) m.pos - (m.leading ? m.leadAt : 0.0); m.clockBeat = p->beat; m.clockBpm = p->bpm; m.clockBeats = p->beats; }
        if (m.leading && ! leaving)
        {
            n = (int) jmin ((double) n, std::ceil (m.leadAt)); auto* tl = m.ticks[0].data() + done; auto* tr = m.ticks[1].data() + done;
            for (int i = 0; m.counting && i < n; ++i) { const double left = m.leadAt - i, phase = std::fmod (left, p->beat); if (phase < 1.0 || i == 0) { const auto k = (int) std::lround (left / p->beat); if (std::abs (left - (double) k * p->beat) < 1.0) { m.clickAge = 0.0; m.clickTone = k % p->beats == 0 ? 1760.0f : 1175.0f; } } sound (tl + i, tr + i, 1, m.clickAge, m.rate, m.clickTone); }
            m.leadAt -= n; if (m.leadAt <= 0.5) m.leading = false; m.leadLeft.store (m.leading ? (float) (m.leadAt / p->beat) : 0.0f); done += n; m.gate = 1.0f; continue;
        }
        const Frame from = m.cycleFrom.load(), to = m.cycleTo.load(), stopAt = m.until.load(); const int on = m.armed.load(); const bool cycles = to > from && on < 0 && m.pos < to; if (cycles) n = (int) jmin ((Frame) n, to - m.pos); if (on >= 0 && stopAt > m.pos) n = (int) jmin ((Frame) n, stopAt - m.pos); const Frame punch = on >= 0 ? m.punch.load() : 0; if (punch > m.pos) n = (int) jmin ((Frame) n, punch - m.pos);
        const bool takes = on >= 0 && m.pos >= punch; const Frame back = takes ? m.back.load() : 0; if (back > m.pos) n = (int) jmin ((Frame) n, back - m.pos); const bool rest = takes && (back == 0 || m.pos < back);
        auto* l = m.mix[0].data(); auto* r = m.mix[1].data(); auto* sl = m.aside[0].data(); auto* sr = m.aside[1].data(); for (auto* x : { l, r, sl, sr }) std::fill (x, x + n, 0.0f);
        for (size_t t = 0; t < p->lanes.size(); ++t)
        {
            const auto& lane = p->lanes[t]; auto& was = m.last[t]; const bool rests = rest && (int) t == on; const float a = rests ? 0.0f : lane.left, b = rests ? 0.0f : lane.right; if (m.gate <= 0.0f) was = { a, b }; if (a == 0.0f && b == 0.0f && was[0] == 0.0f && was[1] == 0.0f) continue;
            const float top = pour (lane, m.pos, n, lane.through ? sl : l, lane.through ? sr : r, was[0], a, was[1], b, [&m] (const Source& s, int64 i) -> const Page* { const auto* q = s.pages[(size_t) i].load(); if (q == nullptr) m.late.fetch_add (1); return q; }); was = { a, b }; if (top > m.tops[t].load()) m.tops[t].store (top);
        }
        if (m.clicks.load()) for (int i = 0; i < n; ++i) { const double at = (double) (m.pos + i), k = std::floor (at / p->beat + 1.0e-9); if (at - k * p->beat < 1.0) { m.clickAge = 0.0; m.clickTone = (int64) k % p->beats == 0 ? 1760.0f : 1175.0f; } sound (m.ticks[0].data() + done + i, m.ticks[1].data() + done + i, 1, m.clickAge, m.rate, m.clickTone); }
        for (size_t t = 0; t < p->lanes.size(); ++t) { const auto& lane = p->lanes[t]; const bool rests = rest && (int) t == on && ! (m.noteTake.load() && lane.notes.layers); if (! want || leaving || rests || ! lane.heard || ! lane.notes.on) m.keys.release ((int) t, done); else m.keys.run ((int) t, lane.notes, p, m.pos, n, done); }
        if (takes && want && ! leaving && m.noteTake.load() && m.numStretches < (int) m.stretches.size()) m.stretches[(size_t) m.numStretches++] = { done, n, m.pos };
        const bool falls = ! want || leaving; auto& into = m.sendsMic ? m.voice : m.into; for (int i = 0; i < n; ++i) { m.gate = falls ? jmax (0.0f, m.gate - m.step) : jmin (1.0f, m.gate + m.step); const auto o = (size_t) (done + i); out[0][o] += l[i] * m.gate; out[1][o] += r[i] * m.gate; into[0][o] = sl[i] * m.gate; into[1][o] = sr[i] * m.gate; }
        // The take: from the very sample at which the song began to run.
        if (takes && want && ! leaving && (m.noteTake.load() || m.take != nullptr)) { Frame none = -1; m.began.compare_exchange_strong (none, m.pos); if (m.take != nullptr && m.numPieces < (int) m.pieces.size()) m.pieces[(size_t) m.numPieces++] = { done, n }; }
        m.pos += n; done += n; const bool wraps = cycles && m.pos >= to; if (wraps) m.pos = from; if (on >= 0 && ! leaving && stopAt > 0 && m.pos >= stopAt) { m.armed.store (-1); m.want.store (false); m.ended.store (true); }
        if (on < 0 && ! cycles && ! leaving && m.pos >= p->length + (Frame) (m.rate * 0.05) && p->length > 0) m.want.store (false);
        m.shown.store (m.pos); if (wraps && ! whole) break;
    }
    else done = total; m.blockSize = done; return done;
}

void Tracks::notes (const mr::NoteEvent* live, int count, const mr::NoteEvent*& out, int& outCount, const mr::NoteEvent* taken, int takenCount) noexcept
{
    auto& m = *impl_; const Plan* p = m.plan.load(); out = live; outCount = count; if (p == nullptr || (! p->anyNotes && ! m.keys.busy() && ! m.noteTake.load() && ! m.sentLast)) return;
    const int on = m.noteTake.load() ? m.armed.load() : -1, chosen = on >= 0 ? on : m.listens.load(); const int to = isPositiveAndBelow (chosen, song::kTracks) && p->lanes[(size_t) chosen].notes.voice != nullptr ? chosen + 1 : 0;
    // A key that is held as the take begins belongs to it, and so does a pedal that is moved later.
    if (m.numStretches > 0 && ! m.began2.exchange (true) && taken == nullptr) for (const auto& e : m.keys.down()) if (e.value > 0.0f) m.hear (m.stretches[0].pos, e);
    for (int i = 0; i < count; ++i) m.keys.live (live[i], to); const auto* keep = taken != nullptr ? taken : live; if (taken != nullptr) count = takenCount;
    for (int i = 0; i < count; ++i) for (int k = 0; k < m.numStretches; ++k) if (const auto& s = m.stretches[(size_t) k]; keep[i].offset >= s.at && keep[i].offset < s.at + s.n) { m.hear (s.pos + keep[i].offset - s.at, keep[i]); break; }
    m.keys.finish(); out = m.keys.events (0); outCount = m.keys.count (0); m.sentLast = m.keys.busy();
    for (int t = 0; t < song::kTracks; ++t) if (auto* v = p->lanes[(size_t) t].notes.voice.get(); v != nullptr && v->effect != nullptr)
    {
        v->follow(); const int n = m.blockSize, events = m.keys.count (t + 1); if (events > 0) { if (v->rest <= 0) m.own[(size_t) t] = { p->lanes[(size_t) t].left, p->lanes[(size_t) t].right }; v->rest = (int) (m.rate * 2.0); } if (v->rest <= 0 || n <= 0) continue; std::fill (v->l.begin(), v->l.begin() + n, 0.0f); std::fill (v->r.begin(), v->r.begin() + n, 0.0f);
        mr::Block b; b.left = v->l.data(); b.right = v->r.data(); b.numSamples = n; b.notes = m.keys.events (t + 1); b.numNotes = events; if (! clock (b.transport)) b.transport.bpm = p->bpm; v->effect->process (b);
        const auto& lane = p->lanes[(size_t) t]; auto& was = m.own[(size_t) t]; const float k = 1.0f / (float) n; float top = 0.0f; for (int i = 0; i < n; ++i) { const float u = (float) i * k, x = v->l[(size_t) i] * (was[0] + (lane.left - was[0]) * u), y = v->r[(size_t) i] * (was[1] + (lane.right - was[1]) * u); m.heard[0][(size_t) i] += x; m.heard[1][(size_t) i] += y; top = jmax (top, std::abs (v->l[(size_t) i]), std::abs (v->r[(size_t) i])); }
        was = { lane.left, lane.right }; v->rest = top > 1.0e-5f ? (int) (m.rate * 2.0) : v->rest - n; if (top > m.tops[(size_t) t].load()) m.tops[(size_t) t].store (top);
    }
}

// ==== notes ====
std::function<std::unique_ptr<mr::Effect> (const String&)> Tracks::makeInstrument;
bool Tracks::missing (int t) const { return isPositiveAndBelow (t, song::kTracks) && impl_->state.tracks[(size_t) t].notes.instrument.isNotEmpty() && impl_->voices[(size_t) t] == nullptr; }
void Tracks::listen (int t) noexcept { impl_->listens.store (t); }
void Tracks::letGo() noexcept { impl_->letGo.store (true); }
void Tracks::retune (int t) { if (isPositiveAndBelow (t, song::kTracks) && impl_->voices[(size_t) t] != nullptr) impl_->voices[(size_t) t]->turn (impl_->state.tracks[(size_t) t].notes.settings); }
void Tracks::unfreeze (int t) { edit ([t] (song::State& s) { s.tracks[(size_t) t].notes.frozen = false; }); }
bool Tracks::render (const song::NotePart& part, double r, double bpm, const File& audio, const String& name, const Play& rig, int late, Render& made, String& error, const std::function<bool (float)>& goOn)
{
    const auto fail = [&] (const char* s) { error = s; return false; }; std::unique_ptr<mr::Effect> e; if (! part.is || part.end() <= 0) return fail ("There are no notes on this track");
    if (part.instrument.isNotEmpty()) { if (makeInstrument) e = makeInstrument (part.instrument); if (e == nullptr) return fail ("The instrument of this track is missing"); e->prepare (r, 512); if (std::string why; part.resource.isNotEmpty() && ! e->loadResource (part.resource.toStdString(), why)) return fail ("The file of this instrument cannot be read"); for (size_t k = 0; k < part.settings.size(); ++k) e->setParameter ((int) k, part.settings[k]); e->reset(); late = 0; }
    else if (! rig) return fail ("Give the track an instrument of its own to freeze it");
    NoteLane l; l.on = true; const auto all = together (part); l.notes = all.notes; l.controls = all.controls; const Frame from = all.notes.front().at, end = all.end(), most = end + late + (Frame) (r * 12.0); const auto file = audio.getChildFile (name + ".wav").getNonexistentSibling (false); TemporaryFile temp (file); auto disk = std::make_unique<Disk> (temp.getFile()); if (disk->out->failedToOpen()) return fail ("The disk does not take the file"); std::unique_ptr<OutputStream> stream (std::move (disk));
    auto w = WavAudioFormat().createWriterFor (stream, AudioFormatWriterOptions().withSampleRate (r).withNumChannels (2).withBitsPerSample (24)); if (w == nullptr) return fail ("Cannot write this file"); auto keys = std::make_unique<NotePlayer>(); std::vector<float> a (512), b (512); Frame at = from, written = 0; int still = 0, drop = late;
    for (; at < most && still < (int) r; at += 512)
    {
        std::fill (a.begin(), a.end(), 0.0f); std::fill (b.begin(), b.end(), 0.0f); keys->start(); if (at < end + 512) keys->run (0, l, &l, at, 512, 0); else keys->release (0, 0); keys->finish();
        if (e != nullptr) { mr::Block x; x.left = a.data(); x.right = b.data(); x.numSamples = 512; x.notes = keys->events (0); x.numNotes = keys->count (0); x.transport.bpm = bpm; x.transport.ppq = (double) at * bpm / (60.0 * r); x.transport.playing = true; e->process (x); } else rig (keys->events (0), keys->count (0), a.data(), b.data(), 512);
        // What the rig is late by is cut off in front, so that the notes stand where they were played.
        const int skip = jmin (drop, 512); drop -= skip; const float* d[] { a.data() + skip, b.data() + skip }; float top = 0.0f; for (int i = 0; i < 512; ++i) top = jmax (top, std::abs (a[(size_t) i]), std::abs (b[(size_t) i])); still = at >= end + late && top < 1.0e-5f ? still + 512 : 0;
        if (skip < 512) { if (! w->writeFromFloatArrays (d, 2, 512 - skip)) { w.reset(); return fail (kFull); } written += 512 - skip; } if (goOn && ! goOn (jlimit (0.0f, 1.0f, (float) (at - from) / (float) jmax ((Frame) 1, end - from)))) { w.reset(); return fail ("Stopped"); }
    }
    w->flush(); w.reset(); if (! temp.overwriteTargetFileWithTemporary()) return fail ("The file could not be written"); made.audio = { file.getFileName(), file.getFileNameWithoutExtension(), written, 2 }; made.at = from; return true;
}
bool Tracks::frozen (int track, const song::NotePart& of, const Render& r)
{
    if (! isPositiveAndBelow (track, song::kTracks) || recording()) return false; const auto& now = impl_->state.tracks[(size_t) track].notes; if (! (now.takes == of.takes && now.instrument == of.instrument && now.settings == of.settings && now.resource == of.resource)) return false;
    edit ([&] (song::State& s) { auto& t = s.tracks[(size_t) track]; auto a = r.audio; a.title = "Frozen " + t.name; s.files.push_back (a); t.notes.render = (int) s.files.size() - 1; t.notes.renderAt = r.at; t.notes.renderLength = a.length; t.notes.frozen = true; }); return true;
}
bool Tracks::freeze (int track, String& error, const Play& rig, int late)
{
    auto& m = *impl_; if (! isPositiveAndBelow (track, song::kTracks) || recording()) { error = "Stop the take first"; return false; } const auto part = m.state.tracks[(size_t) track].notes; if (part.frozen) return true; Render r; return render (part, m.state.rate, m.state.bpm, m.audio(), "frozen " + String (track + 1), rig, late, r, error) && frozen (track, part, r);
}
bool Tracks::recordNotes (int track, Frame latency, String& error, Frame until, Frame start, double silence)
{
    auto& m = *impl_; const auto fail = [&] (const char* s) { error = s; return false; }; if (m.home == File()) return fail ("No song is open"); if (! isPositiveAndBelow (track, song::kTracks) || ! m.state.tracks[(size_t) track].notes.is) return fail ("Choose a track for notes"); if (m.state.tracks[(size_t) track].notes.frozen) return fail ("Unfreeze the track first"); if (recording()) return fail ("A take is running already");
    m.want.store (false); for (int i = 0; i < 40 && m.inside.load(); ++i) Thread::sleep (1); m.drain(); { const ScopedLock l (m.noteLock); m.played.clear(); m.notedCount = 0; } m.shift = m.change->back (jmax ((Frame) 0, latency)); m.onTrack = track; m.began.store (-1); m.began2.store (false); m.ended.store (false); m.until.store (until > 0 ? m.change->there (until) : 0); m.back.store (0); m.punch.store (m.change->there (start)); m.lead.store (m.beatsIn); m.hush.store ((int) (silence * m.rate)); m.noteTake.store (true); m.armed.store (track); m.want.store (true); return true;
}

// ==== the song ====
void Tracks::prepare (double r)
{
    auto& m = *impl_; if (r <= 0.0) return; m.gate = 0.0f; m.leading = false; if (m.rate == r) { m.step = (float) (1.0 / (kRamp * r)); return; }
    m.want.store (false); if (recording()) m.finish(); m.tune (r); if (m.home != File()) m.build(); else m.state.rate = r;
}
double Tracks::rate() const noexcept { return impl_->rate; }
bool Tracks::converts() const noexcept { return impl_->home != File() && ! impl_->change->same(); }
bool Tracks::isOpen() const noexcept { return impl_->home != File(); }
File Tracks::folder() const { return impl_->home; }
bool Tracks::changed() const noexcept { return impl_->dirty; }
const song::State& Tracks::state() const noexcept { return impl_->state; }
bool Tracks::create (const File& folder, String& error)
{
    if (folder.exists() && folder.getNumberOfChildFiles (File::findFilesAndDirectories) > 0) { error = "There is a folder of that name already"; return false; } if (folder.getChildFile ("Audio").createDirectory().failed()) { error = "Cannot create the folder"; return false; }
    auto& m = *impl_; stop(); m.home = folder; m.state = {}; m.state.rate = m.rate; for (int i = 0; i < song::kTracks; ++i) m.state.tracks[(size_t) i].name = "Track " + String (i + 1); m.before.clear(); m.after.clear(); m.unsaved.clear(); m.cycle = {}; m.tune (m.rate); m.jump.store (0); m.build(); if (! m.isThreadRunning()) m.startThread (Thread::Priority::high); return save (error);
}
bool Tracks::open (const File& folder, String& error)
{
    const auto text = folder.getChildFile ("song.json").loadFileAsString(); if (text.isEmpty()) { error = "There is no song in this folder"; return false; } auto s = song::fromJson (text, error); if (! s) return false; auto& m = *impl_; stop(); m.home = folder; m.state = std::move (*s); m.before.clear(); m.after.clear(); m.unsaved.clear(); m.dirty = false; m.cycle = {}; m.tune (m.rate); m.jump.store (0); m.build(); if (! m.isThreadRunning()) m.startThread (Thread::Priority::high);
    // Takes that a crash or a full disk has left behind: the file is whole up to the last few seconds, and its note says where it belongs.
    m.backAgain.clear(); for (const auto& note : m.audio().findChildFiles (File::findFiles, false, "*.note"))
    {
        const auto file = note.withFileExtension ("wav"); const auto words = StringArray::fromTokens (note.loadFileAsString(), " ", ""); bool known = false; for (const auto& f : m.state.files) known = known || f.name == file.getFileName(); if (known) { note.deleteFile(); continue; }
        std::unique_ptr<AudioFormatReader> r; if (file.existsAsFile() && words.size() >= 3) r.reset (WavAudioFormat().createReaderFor (file.createInputStream().release(), true)); const Frame n = r != nullptr ? r->lengthInSamples : 0; r.reset(); if (n < (Frame) (m.state.rate * 0.1)) { note.deleteFile(); continue; } const int track = jlimit (0, song::kTracks - 1, words[0].getIntValue());
        auto a = Impl::named (file.getFileName(), n, (From) jlimit (0, (int) From::mic, words[5].getIntValue())); a.title = "Recovered take"; edit ([&] (song::State& x) { m.put (x, track, a, words[1].getLargeIntValue(), words[2].getLargeIntValue(), words[3].getLargeIntValue(), words[4].getLargeIntValue()); }); m.unsaved.add (note.getFullPathName()); m.backAgain.add (m.state.tracks[(size_t) track].name);
    }
    if (m.running().existsAsFile()) { int track = 0; Frame shift = 0; const auto all = Impl::readNotes (m.running(), track, shift); if (! all.empty()) { track = jlimit (0, song::kTracks - 1, track); edit ([&] (song::State& x) { m.addTake (x, track, all, all.back().at + (Frame) (m.state.rate * 0.1), shift, "Recovered take"); }); m.backAgain.add (m.state.tracks[(size_t) track].name); } else m.running().deleteFile(); }
    m.taken = {}; return true;
}
StringArray Tracks::takeRecovered() { return std::exchange (impl_->backAgain, {}); }
bool Tracks::save (String& error)
{
    auto& m = *impl_; if (m.home == File()) { error = "No song is open"; return false; } const auto file = m.home.getChildFile ("song.json"), next = m.home.getChildFile ("song.next"); if (! Disk::text (next, song::toJson (m.state))) { next.deleteFile(); error = "The disk does not take the song. It is still as it was saved last"; return false; }
    // The last ten versions stay beside it.
    if (file.existsAsFile()) { const auto old = m.home.getChildFile ("Backups"); old.createDirectory(); file.copyFileTo (old.getChildFile ("song " + Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".json")); auto all = old.findChildFiles (File::findFiles, false, "song *.json"); all.sort(); for (int i = 0; i < all.size() - 10; ++i) all[i].deleteFile(); }
    if (! next.replaceFileIn (file)) { error = "The song could not be replaced"; return false; } m.dirty = false;
    // Only now a take needs no note of its own any more.
    for (const auto& n : m.unsaved) File (n).deleteFile(); m.unsaved.clear(); if (! m.noteTake.load()) m.running().deleteFile(); return true;
}
void Tracks::edit (const std::function<void (song::State&)>& fn, bool join)
{
    auto& m = *impl_; auto s = m.state; fn (s); if (s == m.state) return; if (! join || m.before.empty()) { m.before.push_back (m.state); if (m.before.size() > 200) m.before.erase (m.before.begin()); } m.after.clear(); m.state = std::move (s); m.dirty = true; m.build();
}
bool Tracks::canUndo() const noexcept { return ! impl_->before.empty() && ! recording(); }
bool Tracks::canRedo() const noexcept { return ! impl_->after.empty() && ! recording(); }
void Tracks::undo() { auto& m = *impl_; if (! canUndo()) return; m.after.push_back (std::move (m.state)); m.state = std::move (m.before.back()); m.before.pop_back(); m.dirty = true; m.build(); }
void Tracks::redo() { auto& m = *impl_; if (! canRedo()) return; m.before.push_back (std::move (m.state)); m.state = std::move (m.after.back()); m.after.pop_back(); m.dirty = true; m.build(); }

bool Tracks::bring (const File& from, const File& songFolder, double rate, song::Audio& made, String& error, const std::function<bool()>& stop)
{
    const auto fail = [&] (const char* s) { error = s; return false; }; AudioFormatManager formats; formats.registerBasicFormats(); const std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (from)); if (r == nullptr || r->sampleRate <= 0.0 || r->numChannels == 0 || r->lengthInSamples <= 0) return fail ("Unreadable file. Use WAV, AIFF, FLAC, MP3 or OGG");
    const auto to = songFolder.getChildFile ("Audio").getChildFile (File::createLegalFileName (from.getFileNameWithoutExtension()) + ".wav").getNonexistentSibling (false); if (to.getParentDirectory().createDirectory().failed()) return fail ("Cannot create the folder"); const int sides = jmin (2, (int) r->numChannels); auto disk = std::make_unique<Disk> (to); if (disk->out->failedToOpen()) return fail ("The disk does not take the file"); std::unique_ptr<OutputStream> stream (std::move (disk));
    auto w = WavAudioFormat().createWriterFor (stream, AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (sides).withBitsPerSample (24)); if (w == nullptr) return fail ("Cannot use this sample rate"); const auto give = [&] (const char* s) { w.reset(); to.deleteFile(); return fail (s); };
    // Piece by piece, whatever its length. Another rate goes through the same filter as when it is played.
    const RateChange change (roundToInt (r->sampleRate), roundToInt (rate)); const Frame n = change.length (r->lengthInSamples); AudioBuffer<float> in, out (sides, 16384);
    for (Frame at = 0; at < n; at += out.getNumSamples())
    {
        const int m = (int) jmin ((Frame) out.getNumSamples(), n - at); if (stop && stop()) return give ("Stopped"); const Frame first = change.first (at), last = change.last (at + m - 1), a = jmax ((Frame) 0, first), b = jmin (r->lengthInSamples, last + 1); in.setSize (sides, (int) (last - first + 1), false, false, true); in.clear();
        if (b > a && ! r->read (&in, (int) (a - first), (int) (b - a), a, true, sides > 1)) return give ("The file is damaged"); for (int c = 0; c < sides; ++c) change.make (at, m, in.getReadPointer (c), first, out.getWritePointer (c)); if (! w->writeFromAudioSampleBuffer (out, 0, m)) return give (kFull);
    }
    w->flush(); w.reset(); made = {}; made.length = n; made.name = to.getFileName(); made.title = from.getFileNameWithoutExtension(); made.channels = sides; return true;
}
void Tracks::place (const song::Audio& a, int track, Frame at)
{
    if (isPositiveAndBelow (track, song::kTracks) && a.length > 0) edit ([&] (song::State& s) { s.files.push_back (a); auto& t = s.tracks[(size_t) track]; song::Clip c; c.file = (int) s.files.size() - 1; c.length = a.length; c.at = song::room (t, jmax ((Frame) 0, at), a.length); song::place (t, c); });
}
bool Tracks::lost (int file) const { const auto& m = *impl_; return isPositiveAndBelow (file, (int) m.sources.size()) && m.sources[(size_t) file] != nullptr && m.sources[(size_t) file]->gone.load(); }
std::vector<int> Tracks::lostFiles() const
{
    const auto& m = *impl_; std::set<int> used; for (const auto& t : m.state.tracks) { for (const auto& c : t.clips) used.insert (c.file); for (const auto& c : t.choices) for (const auto& v : c.versions) for (const auto& x : v.clips) used.insert (x.file); if (t.notes.is && t.notes.render >= 0) used.insert (t.notes.render); }
    std::vector<int> r; for (const int f : used) if (isPositiveAndBelow (f, (int) m.state.files.size()) && (isPositiveAndBelow (f, (int) m.sources.size()) && m.sources[(size_t) f] != nullptr ? m.sources[(size_t) f]->gone.load() : ! m.audio().getChildFile (m.state.files[(size_t) f].name).existsAsFile())) r.push_back (f); return r;
}
void Tracks::reconnect (int file, const song::Audio& made) { edit ([&] (song::State& s) { if (isPositiveAndBelow (file, (int) s.files.size())) { auto& f = s.files[(size_t) file]; f.name = made.name; f.length = made.length; f.channels = made.channels; } });
    // It may have the very name it had: then nothing in the song has changed, but it has to be opened anew.
    auto& m = *impl_; if (isPositiveAndBelow (file, (int) m.sources.size())) { m.sources[(size_t) file] = nullptr; m.build(); }
}

void Tracks::play (bool on, double silence) { auto& m = *impl_; if (! on) { stop(); return; } if (m.home == File() || m.want.load()) return; if (position() >= m.state.length() && m.cycle.second <= m.cycle.first) seek (0); m.hush.store ((int) (silence * m.rate)); m.want.store (true); }
bool Tracks::playing() const noexcept { return impl_->want.load(); }
Frame Tracks::position() const noexcept { const auto j = impl_->jump.load(); return impl_->change->back (j >= 0 ? j : impl_->shown.load()); }
void Tracks::seek (Frame f) { auto& m = *impl_; if (recording()) return; m.jump.store (m.change->there (jmax ((Frame) 0, f))); m.notify(); }
bool Tracks::buffered() const
{
    auto& m = *impl_; std::shared_ptr<Plan> p; { const ScopedLock l (m.lock); p = m.wanted; } if (p == nullptr) return true; std::map<Source*, std::vector<std::pair<int64, int64>>> need; m.ranges (*p, need); for (auto& [s, r] : need) for (auto [a, b] : r) for (auto i = a; i <= b && i < (int64) s->pages.size(); ++i) if (s->pages[(size_t) i].load() == nullptr) return false; return true;
}
void Tracks::setCycle (Frame a, Frame b) { auto& m = *impl_; m.cycle = { a, b > a ? b : 0 }; m.cycleTo.store (0); m.cycleFrom.store (m.change->there (a)); m.cycleTo.store (b > a ? m.change->there (b) : 0); m.notify(); }
std::pair<Frame, Frame> Tracks::cycle() const noexcept { return impl_->cycle; }
void Tracks::setClick (bool on) { impl_->clicks.store (on); }
bool Tracks::click() const noexcept { return impl_->clicks.load(); }
void Tracks::setCountIn (int b) { impl_->beatsIn = jlimit (0, 16, b); }
int Tracks::countIn() const noexcept { return impl_->beatsIn; }
double Tracks::lead() const noexcept { const auto& m = *impl_; const int waits = m.lead.load(); return ! m.want.load() ? 0.0 : waits > 0 ? (double) waits : (double) m.leadLeft.load(); }

bool Tracks::record (int track, From what, Frame latency, String& error, Frame until, Frame start, double silence)
{
    auto& m = *impl_; const auto fail = [&] (const char* s) { error = s; return false; }; if (m.home == File()) return fail ("No song is open"); if (! isPositiveAndBelow (track, song::kTracks)) return fail ("Choose a track"); if (m.state.tracks[(size_t) track].notes.is) return fail ("This track is for notes"); if (recording()) return fail ("A take is running already");
    if (Disk::free (m.home) < (int64) 50 * 1024 * 1024) return fail ("There is hardly any room left on the disk"); m.want.store (false); for (int i = 0; i < 40 && m.inside.load(); ++i) Thread::sleep (1);
    const auto audio = m.audio(); const String plain = what == From::input || what == From::mic ? " dry" : ""; int k = 1; while (audio.getNumberOfChildFiles (File::findFiles, "take " + String (k).paddedLeft ('0', 3) + "*") > 0) ++k; m.takeName = "take " + String (k).paddedLeft ('0', 3) + plain + ".wav"; auto t = TakeWriter::create (audio.getChildFile (m.takeName), m.rate, m.state.rate); if (t == nullptr) return fail ("Cannot create the file");
    latency = jmax ((Frame) 0, latency); m.take = std::move (t); m.shift = m.change->back (latency); m.onTrack = track; m.from.store (what); m.partTo = jmax ((Frame) 0, until); m.partFrom = until > 0 ? (start > 0 ? start : position()) : 0; m.began.store (-1); m.ended.store (false);
    // A part goes on being taken for as long as its last tone is on the way, while the old take is heard again.
    m.back.store (until > 0 ? m.change->there (until) : 0); m.until.store (until > 0 ? m.change->there (until) + latency : 0); m.punch.store (m.change->there (start)); m.lead.store (m.beatsIn); m.hush.store ((int) (silence * m.rate));
    audio.getChildFile (m.takeName).withFileExtension ("note").replaceWithText (String (track) + " " + String (jmax (start, position())) + " " + String (m.shift) + " " + String (m.partFrom) + " " + String (m.partTo) + " " + String ((int) what)); m.armed.store (track); m.want.store (true); return true;
}
Tracks::Taken Tracks::takeTaken() { return std::exchange (impl_->taken, {}); }
bool Tracks::recording() const noexcept { return impl_->take != nullptr || impl_->noteTake.load(); }
int Tracks::recordingOn() const noexcept { return impl_->onTrack; }
double Tracks::recorded() const noexcept { if (impl_->noteTake.load()) { const auto from = impl_->began.load(); return from < 0 ? 0.0 : (double) (impl_->shown.load() - from) / impl_->rate; } return impl_->take != nullptr ? (double) impl_->take->frames.load() / impl_->rate : 0.0; }
bool Tracks::stop() { auto& m = *impl_; m.want.store (false); m.lead.store (0); m.hush.store (0); if (m.noteTake.load()) { m.finish(); return true; } if (m.take == nullptr) return true; m.armed.store (-1); while (m.inside.load()) Thread::yield(); m.take->stopThread (20000); const bool ok = ! m.take->failed.load() && ! m.take->lost.load(); m.finish(); return ok; }
void Tracks::tick() { auto& m = *impl_; if (m.noteTake.load() ? m.ended.load() : m.take != nullptr && (m.ended.load() || m.take->failed.load())) stop(); }
float Tracks::level (int t) noexcept { return isPositiveAndBelow (t, song::kTracks) ? impl_->tops[(size_t) t].exchange (0.0f) : 0.0f; }
float Tracks::master() noexcept { return impl_->masterTop.exchange (0.0f); }
int Tracks::missed() const noexcept { return impl_->late.load(); }
std::vector<float> Tracks::peaks (int file, Frame from, Frame length, int points) const
{
    auto& m = *impl_; if (! isPositiveAndBelow (file, (int) m.sources.size()) || m.sources[(size_t) file] == nullptr || points <= 0 || length <= 0) return {}; const auto& s = *m.sources[(size_t) file]; const int ready = s.looked.load(); std::vector<float> r ((size_t) points, 0.0f);
    for (int i = 0; i < points; ++i) { const auto a = (int) ((from + length * i / points) / kPeak), b = jmax (a + 1, (int) ((from + length * (i + 1) / points) / kPeak)); for (int k = a; k < jmin (b, ready); ++k) r[(size_t) i] = jmax (r[(size_t) i], (float) s.peak[(size_t) k] / 255.0f); } return r;
}

// ==== into one file ====
struct Tracks::Mix
{
    Plan plan; double rate = 48000.0; Frame from = 0, length = 0; mutable std::map<const Source*, std::pair<int64, std::unique_ptr<Page>>> held;      // sources of its own, so that the player is not disturbed
    void make (Frame at, int n, float* l, float* r, int only = -1) const { std::fill (l, l + n, 0.0f); std::fill (r, r + n, 0.0f); for (int i = 0; i < song::kTracks; ++i) if (const auto& t = plan.lanes[(size_t) i]; t.heard && (only < 0 || only == i)) pour (t, at, n, l, r, t.left, t.left, t.right, t.right, [this] (const Source& s, int64 k) -> const Page* { auto& h = held[&s]; if (h.second == nullptr || h.first != k) h = { k, const_cast<Source&> (s).read (k) }; return h.second.get(); }); }
};
std::shared_ptr<Tracks::Mix> Tracks::mix (Frame from, Frame length, String& error, unsigned which, bool asHeard, const std::vector<Extra>& extras) const
{
    const auto& m = *impl_; const auto& s = m.state; if (m.home == File() || length <= 0) { error = "There is nothing to export yet"; return nullptr; } auto x = std::make_shared<Mix>(); x->rate = s.rate; x->from = from; x->length = length; x->plan.master = Decibels::decibelsToGain (s.masterDb, -60.0f); const bool solo = asHeard && anySolo (s); const auto same = std::make_shared<const RateChange> (1, 1); std::map<int, std::shared_ptr<Source>> own;
    const auto source = [&] (int f) { auto& o = own[f]; if (o == nullptr) o = std::make_shared<Source> (m.audio().getChildFile (s.files[(size_t) f].name), s.files[(size_t) f].length, same); return o; };
    for (int i = 0; i < song::kTracks; ++i)
    {
        const auto& t = s.tracks[(size_t) i]; auto& l = x->plan.lanes[(size_t) i]; levels (l, t, (which >> i & 1u) != 0 && (! asHeard || sounds (t, solo))); if (! l.heard) continue; const Extra* extra = nullptr; for (const auto& e : extras) if (e.track == i) extra = &e;
        if (extra != nullptr) { song::Clip c; c.at = extra->at; c.length = extra->length; if (t.through) l.left = l.right = 1.0f; l.parts.push_back ({ std::make_shared<Source> (extra->file, extra->length, same), c, 1.0f }); continue; }      // through the rig its fader stands in front of it
        if (t.notes.is && t.notes.render >= 0 && (t.notes.frozen || missing (i))) { song::Clip c; c.file = t.notes.render; c.at = t.notes.renderAt; c.length = t.notes.renderLength; lay (l.parts, { c }, s.files, *same, s.rate, source); }
        else if (t.notes.is && t.notes.end() > 0) { error = "Freeze \"" + t.name + "\" first, so that its notes are in the file"; return nullptr; }
        else if (t.through && ! t.clips.empty()) { error = "\"" + t.name + "\" goes through the rig. Record it on another track first"; return nullptr; }
        else if (! t.notes.is) lay (l.parts, t.clips, s.files, *same, s.rate, source);
    }
    return x;
}
bool Tracks::read (const Mix& m, int track, Frame at, int n, float* l, float* r) { m.make (at, n, l, r, track); return true; }
std::optional<float> Tracks::peak (const Mix& m, const std::function<bool (float)>& goOn)
{
    std::vector<float> a (4096), b (4096); float top = 0.0f; for (Frame at = 0; at < m.length; at += 4096) { const int n = (int) jmin ((Frame) 4096, m.length - at); m.make (m.from + at, n, a.data(), b.data()); for (int i = 0; i < n; ++i) top = jmax (top, std::abs (a[(size_t) i]), std::abs (b[(size_t) i])); if (goOn && ! goOn ((float) (at + n) / (float) m.length)) return {}; } return top * m.plan.master;
}
bool Tracks::write (const Mix& m, const File& to, float gainDb, String& error, const std::function<bool (float)>& goOn)
{
    // Written beside the target and put in its place at the end.
    const auto fail = [&] (const char* s) { error = s; return false; }; TemporaryFile temp (to); auto disk = std::make_unique<Disk> (temp.getFile()); if (disk->out->failedToOpen()) return fail ("The disk does not take the file"); std::unique_ptr<OutputStream> stream (std::move (disk)); auto w = WavAudioFormat().createWriterFor (stream, AudioFormatWriterOptions().withSampleRate (m.rate).withNumChannels (2).withBitsPerSample (24)); if (w == nullptr) return fail ("Cannot write this file");
    std::vector<float> a (4096), b (4096); const float* d[] { a.data(), b.data() }; const float g = m.plan.master * Decibels::decibelsToGain (gainDb, -90.0f);
    for (Frame at = 0; at < m.length; at += 4096)
    {
        const int n = (int) jmin ((Frame) 4096, m.length - at); m.make (m.from + at, n, a.data(), b.data()); if (g != 1.0f) { FloatVectorOperations::multiply (a.data(), g, n); FloatVectorOperations::multiply (b.data(), g, n); }
        if (! w->writeFromFloatArrays (d, 2, n)) { w.reset(); return fail (kFull); } if (goOn && ! goOn ((float) (at + n) / (float) m.length)) { w.reset(); return fail ("Stopped"); }
    }
    w->flush(); w.reset(); return temp.overwriteTargetFileWithTemporary() || fail ("The file could not be replaced");
}
bool Tracks::mixdown (const File& to, Frame from, Frame length, String& error, const std::function<bool (float)>& goOn) const { const auto m = mix (from, length, error); return m != nullptr && write (*m, to, 0.0f, error, goOn); }
