#include "PluginProcessor.h"
#include "TakeWriter.h"

using namespace juce;

double Along::silence() const
{
    const auto* t = rig_.studioIfAny(); if (t == nullptr || ! t->isOpen() || ! (t->state().withDrums || t->state().withLoops)) return 0.0; const double rate = jmax (8000.0, t->rate()); return jmax (0.06, 3.0 * rig_.getBlockSize() / rate);
}
void Along::play (bool on)
{
    auto& t = rig_.studio(); if (! on) { t.play (false); stop(); return; } if (! t.isOpen() || t.playing()) return; t.play (true, silence()); begun();
}
// Whoever is told to start waits for the next bar line. With more than a bar to be counted that would be too early.
void Along::begun() { runs_ = true; const auto& t = rig_.studio(); waits_ = t.lead() > t.state().beats - 0.05; if (! waits_) start(); }
void Along::start()
{
    auto& t = rig_.studio(); const auto& s = t.state(); waits_ = false; const bool twice = s.withDrums && onTrack ("drums"); if (twice) said_ = "The drums are on a track here, so the drum machine rests";
    rig_.edit ([&] (mr::Engine& e)
    {
        if (s.withDrums && ! twice) { auto& d = e.drums(); clock_ = (int) d.clock(); d.setClock (mr::DrumMachine::Clock::rig); d.start(); drums_ = true; }
        if (s.withLoops) { bool any = false; for (int i = 0; i < mr::Looper::kTracks; ++i) any = any || e.looper().status (i).length > 0; 
            if (any)
            {
                // They wait for the bar line, whatever the looper is set to, and from there on they keep to the song.
                auto set = e.looper().settings(); quantise_ = (int) set.quantise; bar_ = set.beatsPerBar; from_ = t.position(); set.quantise = mr::Looper::Quantise::bar; set.beatsPerBar = s.beats; e.looper().setSettings (set); loops_ = true;
                using A = mr::Looper::Action; std::array<bool, mr::Looper::kTracks> here {}; bool some = false; for (int i = 0; i < mr::Looper::kTracks; ++i) if (e.looper().status (i).length > 0 && onTrack ("loop " + String (i + 1))) { here[(size_t) i] = some = true; said_ = "Loop " + String (i + 1) + " is on a track here, so the loop itself rests"; }
                if (! some) e.looper().perform (A::startOver); else for (int i = 0; i < mr::Looper::kTracks; ++i) if (e.looper().status (i).length > 0) { if (here[(size_t) i]) { if (e.looper().status (i).state == mr::Looper::State::playing) { e.looper().perform (A::stop, i); e.looper().perform (A::stop, i); } } else e.looper().perform (A::play, i); }
            }
        }
    });
}
void Along::giveBack() { if (quantise_ >= 0) rig_.edit ([&] (mr::Engine& e) { auto set = e.looper().settings(); set.quantise = (mr::Looper::Quantise) quantise_; set.beatsPerBar = bar_; e.looper().setSettings (set); }); quantise_ = -1; }
void Along::stop()
{
    waits_ = false; giveBack();
    if (! drums_ && ! loops_) { runs_ = false; return; }
    rig_.edit ([&] (mr::Engine& e) { if (drums_) { e.drums().stop(); e.drums().setClock ((mr::DrumMachine::Clock) clock_); } if (loops_) { e.looper().perform (mr::Looper::Action::stopAll); e.looper().perform (mr::Looper::Action::stopAll); } }); runs_ = drums_ = loops_ = false;
}
void Along::tick()
{
    auto* t = rig_.studioIfAny(); if (t == nullptr || ! t->isOpen()) return; if (! t->playing()) { if (runs_) stop(); return; } if (waits_ && t->lead() <= t->state().beats - 0.05) start(); if (quantise_ >= 0 && t->position() - from_ > (int64) (t->state().rate * 60.0 / t->state().bpm * (t->state().beats + 0.5))) giveBack();
    // The same thing from a track and from the machine it came from would only be louder and hollow.
    rig_.edit ([&] (mr::Engine& e)
    {
        if (e.drums().status().running && onTrack ("drums")) { e.drums().stop(); said_ = "The drums are on a track here, so the drum machine rests"; }
        for (int i = 0; i < mr::Looper::kTracks; ++i) if (const auto s = e.looper().status (i); s.state == mr::Looper::State::playing && ! e.looper().track (i).mute && onTrack ("loop " + String (i + 1))) { giveBack(); e.looper().perform (mr::Looper::Action::stop, i); said_ = "Loop " + String (i + 1) + " is on a track here, so the loop itself rests"; }
    });
}
String Along::said() { return std::exchange (said_, {}); }
bool Along::onTrack (const String& from) const
{
    const auto* t = rig_.studioIfAny(); if (t == nullptr || ! t->isOpen()) return false; const auto& s = t->state(); const auto at = t->position(); const int taking = t->recordingOn(); bool solo = false; for (const auto& x : s.tracks) solo = solo || (x.solo && ! x.mute);
    for (int i = 0; i < song::kTracks; ++i) if (const auto& x = s.tracks[(size_t) i]; i != taking && ! x.mute && (! solo || x.solo)) for (const auto& c : x.clips) if (at >= c.at && at < c.end() && s.files[(size_t) c.file].from == from) return true; return false;
}

Along::Bars Along::drums (const song::State& s, int bars) const
{
    Bars b; b.rate = s.rate; b.bpm = s.bpm; b.beats = s.beats; b.bars = jlimit (1, 256, bars); rig_.edit ([&] (mr::Engine& e) { b.drums = String::fromUTF8 (e.drumsToJson().c_str()); if (const int p = e.drums().selectedPattern(); p >= 0) b.name = String::fromUTF8 (e.drums().patternName (p).c_str()); }); return b;
}
bool Along::render (const mr::Registry& registry, const Bars& b, const File& to, String& error, const std::function<bool()>& stop)
{
    const auto fail = [&] (const char* s) { error = s; return false; }; constexpr int block = 256; auto engine = std::make_unique<mr::Engine> (registry); engine->prepare (b.rate, block); engine->load ({}); std::string why; if (! engine->drumsFromJson (b.drums.toStdString(), why)) return fail ("The drums could not be read");
    // No count-in, no intro and no click: the first bar is the first of the pattern.
    auto& d = engine->drums(); d.setCountIn (0); d.setIntro (false); d.setMetronome (false); d.setClock (mr::DrumMachine::Clock::rig); const double beat = b.rate * 60.0 / b.bpm; const int64 lead = (int64) std::ceil (beat), body = (int64) std::llround (beat * b.beats * b.bars), ring = (int64) (b.rate * 4.0);
    TemporaryFile temp (to); auto disk = std::make_unique<Disk> (temp.getFile()); if (disk->out->failedToOpen()) return fail ("The disk does not take the file"); std::unique_ptr<OutputStream> stream (std::move (disk)); auto w = WavAudioFormat().createWriterFor (stream, AudioFormatWriterOptions().withSampleRate (b.rate).withNumChannels (2).withBitsPerSample (24)); if (w == nullptr) return fail ("Cannot write this file");
    std::array<std::array<float, block>, 6> x {}; float* out[2] { x[0].data(), x[1].data() }; float* rig[2] { x[2].data(), x[3].data() }; float* drums[2] { x[4].data(), x[5].data() }; mr::AudioIO io; io.unhurried = true; io.outputs = out; io.numOutputs = 2; io.rig = rig; io.drums = drums; io.useHostTempo = true; io.host.bpm = b.bpm; io.host.playing = true; int still = 0; bool ends = false;
    d.start(); for (int64 at = -lead; at < body + ring && still < (int) (b.rate * 0.25);)
    {
        const int n = (int) jmin ((int64) block, at < 0 ? -at : at < body ? body - at : (int64) block); if (at >= body && ! ends) { ends = true; d.stop(); } io.numSamples = n; io.host.ppq = 840.0 * b.beats + (double) at / beat; engine->process (io);
        if (at >= 0) { if (! w->writeFromFloatArrays (drums, 2, n)) { w.reset(); return fail ("The disk is full"); } if (at >= body) { float top = 0.0f; for (int i = 0; i < n; ++i) top = jmax (top, std::abs (drums[0][i]), std::abs (drums[1][i])); still = top < 1.0e-5f ? still + n : 0; } }
        at += n; if (stop && stop()) { w.reset(); return fail ("Stopped"); }
    }
    w->flush(); w.reset(); return temp.overwriteTargetFileWithTemporary() || fail ("The file could not be written");
}

std::optional<Along::Loop> Along::loop (int track, double bpm, int beats) const
{
    std::optional<Loop> r; const double rate = rig_.getSampleRate(); if (rate <= 0.0) return r;
    rig_.edit ([&] (mr::Engine& e)
    {
        const auto s = e.looper().status (track); using S = mr::Looper::State; if (s.length <= 0 || s.state == S::recording || s.state == S::armed) return; Loop l; l.track = track; l.seconds = s.length / rate; l.bars = l.seconds * bpm / 60.0 / beats; l.runs = s.state == S::playing || s.state == S::overdubbing;
        // How far its start lies behind that of the first one that runs in step: both places are of the same block only when they were read twice alike.
        if (l.runs && s.inStep) for (int k = 0; k < 20; ++k)
        {
            int first = -1; for (int i = 0; i < mr::Looper::kTracks && first < 0; ++i) if (const auto o = e.looper().status (i); o.inStep && o.length > 0 && (o.state == S::playing || o.state == S::overdubbing)) first = i; if (first < 0 || first == track) break;
            const auto a = e.looper().status (first), b = e.looper().status (track), again = e.looper().status (first); if (a.position != again.position) continue; l.begins = (double) (((a.position - b.position) % b.length + b.length) % b.length) / rate; const double beat = 60.0 / bpm, near = std::round (l.begins / beat) * beat; if (std::abs (near - l.begins) < 0.02) l.begins = near; break;
        }
        r = l;
    });
    return r;
}
std::optional<double> Along::tempoOfLoops() const { std::optional<double> r; rig_.edit ([&] (mr::Engine& e) { if (e.looper().master().length > 0) if (const double t = e.looper().tempoForLoop(); t > 0.0) r = t; }); return r; }
