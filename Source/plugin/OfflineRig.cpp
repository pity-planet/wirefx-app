#include "OfflineRig.h"
#include "TakeWriter.h"

using namespace juce;

OfflineRig::Setup OfflineRig::of (RigProcessor& r, const song::State& s)
{
    Setup x; x.rate = s.rate; x.bpm = s.bpm; x.beats = s.beats; r.edit ([&] (mr::Engine& e) { x.rig = e.state(); x.globals = e.globals(); x.gains = e.rigGains(); x.keys = e.keysGains(); }); x.globals.tunerMutes = false; return x;
}
OfflineRig::OfflineRig (const mr::Registry& registry, const Setup& s, song::Frame at) : engine_ (std::make_unique<mr::Engine> (registry)), set_ (s)
{
    for (auto& x : room_) x.assign ((size_t) kBlock, 0.0f); engine_->prepare (s.rate, kBlock); engine_->setGlobals (s.globals); engine_->levelWith ([g = s.gains, k = s.keys] (const mr::RigState&, auto& all, auto& keys) { all = g; keys = k; }); engine_->load (s.rig);
    // A moment of silence first: the rig fades in, captures and rooms are in their place, and its latency is known.
    const int warm = (int) (s.rate * 0.4) / kBlock * kBlock; ppq_ = 840.0 * s.beats + ((double) at - warm) * s.bpm / (60.0 * s.rate); std::vector<float> l ((size_t) kBlock), r ((size_t) kBlock); for (int i = 0; i < warm; i += kBlock) { play (nullptr, nullptr, nullptr, 0, l.data(), r.data(), kBlock); engine_->collectGarbage(); } late_ = engine_->latencySamples();
}
OfflineRig::~OfflineRig() = default;
void OfflineRig::play (const float* const* in, const float* mic, const mr::NoteEvent* notes, int count, float* l, float* r, int n)
{
    std::array<mr::NoteEvent, 512> now; for (int at = 0; at < n;)
    {
        const int m = jmin (kBlock, n - at); std::array<const float*, mr::kNumInputs> inputs {}; if (in != nullptr) { inputs[0] = in[0] + at; inputs[1] = in[1] + at; } if (mic != nullptr) inputs[2] = mic + at; int k = 0; for (int i = 0; i < count && k < (int) now.size(); ++i) if (const auto& e = notes[i]; e.offset >= at && (e.offset < at + m || at + m >= n)) { now[(size_t) k] = e; now[(size_t) k++].offset = jmin (e.offset - at, m - 1); }
        float* out[2] { room_[0].data(), room_[1].data() }; float* rig[2] { l + at, r + at }; mr::AudioIO io; io.unhurried = true; io.inputs = inputs.data(); io.numInputs = mr::kNumInputs; io.outputs = out; io.numOutputs = 2; io.rig = rig; io.notes = now.data(); io.numNotes = k; io.numSamples = m; io.useHostTempo = true; io.host.bpm = set_.bpm; io.host.ppq = ppq_; io.host.playing = true; engine_->process (io); ppq_ += m * set_.bpm / (60.0 * set_.rate); at += m;
    }
    engine_->collectGarbage();
}
bool OfflineRig::freeze (const mr::Registry& registry, const Setup& s, const song::NotePart& part, const File& audio, const String& name, Tracks::Render& made, String& error, const std::function<bool (float)>& goOn)
{
    if (part.instrument.isNotEmpty()) return Tracks::render (part, s.rate, s.bpm, audio, name, {}, 0, made, error, goOn);
    bool any = false; for (const auto& b : s.rig.blocks) if (const auto* d = registry.find (b.effectId)) any = any || (d->info.instrument && b.enabled); if (! any) { error = "There is no instrument in the rig that these notes could play"; return false; }
    song::Frame at = std::numeric_limits<song::Frame>::max(); for (const auto& t : part.takes) if (t.on && ! t.notes.empty()) at = jmin (at, t.notes.front().at); OfflineRig rig (registry, s, at == std::numeric_limits<song::Frame>::max() ? 0 : at);
    return Tracks::render (part, s.rate, s.bpm, audio, name, [&rig] (const mr::NoteEvent* e, int count, float* l, float* r, int n) { rig.play (nullptr, nullptr, e, count, l, r, n); }, rig.latency(), made, error, goOn);
}
bool OfflineRig::send (const mr::Registry& registry, const Setup& s, const Tracks::Mix& mix, int track, bool mic, song::Frame from, song::Frame length, const File& to, song::Frame& written, String& error, const std::function<bool (float)>& goOn)
{
    const auto fail = [&] (const char* x) { error = x; return false; }; OfflineRig rig (registry, s, from); TemporaryFile temp (to); auto disk = std::make_unique<Disk> (temp.getFile()); if (disk->out->failedToOpen()) return fail ("The disk does not take the file"); std::unique_ptr<OutputStream> stream (std::move (disk)); auto w = WavAudioFormat().createWriterFor (stream, AudioFormatWriterOptions().withSampleRate (s.rate).withNumChannels (2).withBitsPerSample (24)); if (w == nullptr) return fail ("Cannot write this file");
    constexpr int n = 2048; std::vector<float> a ((size_t) n), b ((size_t) n), l ((size_t) n), r ((size_t) n); int drop = rig.latency(), still = 0; written = 0; const song::Frame most = length + rig.latency() + (song::Frame) (s.rate * 10.0);
    for (song::Frame at = 0; at < most && still < (int) (s.rate * 0.5); at += n)
    {
        std::fill (a.begin(), a.end(), 0.0f); std::fill (b.begin(), b.end(), 0.0f); if (at < length) Tracks::read (mix, track, from + at, (int) jmin ((song::Frame) n, length - at), a.data(), b.data()); const float* in[] { a.data(), b.data() }; rig.play (mic ? nullptr : in, mic ? a.data() : nullptr, nullptr, 0, l.data(), r.data(), n);
        const int skip = jmin (drop, n); drop -= skip; const float* d[] { l.data() + skip, r.data() + skip }; if (skip < n) { if (! w->writeFromFloatArrays (d, 2, n - skip)) { w.reset(); return fail ("The disk is full"); } written += n - skip; }
        float top = 0.0f; for (int i = 0; i < n; ++i) top = jmax (top, std::abs (l[(size_t) i]), std::abs (r[(size_t) i])); still = at >= length + rig.latency() && top < 1.0e-4f ? still + n : 0; if (goOn && ! goOn (jlimit (0.0f, 1.0f, (float) at / (float) length))) { w.reset(); return fail ("Stopped"); }
    }
    w->flush(); w.reset(); return temp.overwriteTargetFileWithTemporary() || fail ("The file could not be written");
}
