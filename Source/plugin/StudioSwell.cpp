#include "StudioSwell.h"

using namespace juce;
using song::Frame;

void pushSong (song::State& s, Frame by)
{
    for (auto& t : s.tracks)
    {
        for (auto& c : t.clips) c.at += by;
        for (auto& take : t.notes.takes) { for (auto& n : take.notes) n.at += by; for (auto& c : take.controls) c.at += by; }
        t.notes.renderAt += by;
    }
}

bool SwellJob::take (const Tracks& studio, int track, int clip, const mr::reverb::BeforeSettings& s, String& error)
{
    const auto no = [&] (const char* why) { error = why; return false; };
    if (! studio.isOpen()) return no ("Open a song first"); if (studio.recording()) return no ("Stop the recording first"); const auto& song = studio.state();
    if (! isPositiveAndBelow (track, song::kTracks) || ! isPositiveAndBelow (clip, (int) song.tracks[(size_t) track].clips.size())) return no ("Choose a clip first");
    like_ = song.tracks[(size_t) track]; clip_ = like_.clips[(size_t) clip]; if (! isPositiveAndBelow (clip_.file, (int) song.files.size())) return no ("The sound of this clip is missing");
    settings_ = s; track_ = track; rate_ = song.rate; name_ = song.files[(size_t) clip_.file].title; folder_ = studio.folder(); made_ = {};
    AudioFormatManager formats; formats.registerBasicFormats(); const std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (folder_.getChildFile ("Audio").getChildFile (song.files[(size_t) clip_.file].name))); if (r == nullptr) return no ("The sound of this clip cannot be read");
    // From its beginning to the first hit, and what is fed from there. A clip that is silent for a minute has no hit worth looking for.
    const Frame n = jlimit ((Frame) 1, (Frame) ((60.0 + jlimit (0.05, 10.0, s.feed)) * rate_), clip_.length); sound_.setSize (2, (int) n); sound_.clear(); if (! r->read (&sound_, 0, (int) n, clip_.from, true, true)) return no ("The sound of this clip cannot be read"); if (r->numChannels == 1) sound_.copyFrom (1, 0, sound_, 0, 0, (int) n);
    return true;
}
bool SwellJob::render (String& error, const std::function<bool (float)>& goOn)
{
    std::string why; if (! mr::reverb::renderBefore (sound_.getReadPointer (0), sound_.getReadPointer (1), sound_.getNumSamples(), rate_, settings_, made_, why, goOn)) { error = String (why).trimCharactersAtEnd ("."); return false; } return true;
}
Frame SwellJob::missing() const { return jmax ((Frame) 0, made_.lead - made_.hit - clip_.at); }

bool SwellJob::put (Tracks& studio, SwellRoom room, SwellPut& done, String& error)
{
    done = {}; if (made_.left.empty()) { error = "There is no swell yet"; return false; } if (! studio.isOpen() || studio.folder() != folder_) { error = "Another song is open now"; return false; } if (studio.recording()) { error = "Stop the recording first"; return false; }
    done.missing = missing(); if (done.missing > 0 && room == SwellRoom::ask) return true;
    const auto& now = studio.state(); const Frame bar = jmax ((Frame) 1, (Frame) std::llround (now.rate * 60.0 / now.bpm * now.beats)), push = done.missing > 0 && room == SwellRoom::push ? (done.missing + bar - 1) / bar * bar : 0, skip = done.missing > 0 && room == SwellRoom::cut ? done.missing : 0;
    const Frame length = (Frame) made_.left.size() - skip, at = jmax ((Frame) 0, clip_.at + made_.hit - made_.lead + push + skip); if (skip >= made_.lead) { error = "There is no room at all in front of this clip. Move the song later instead"; return false; }
    // An empty track, the next one first. Else one that holds only swells and is free there.
    int to = -1; const auto empty = [&] (int i) { const auto& t = now.tracks[(size_t) i]; return t.clips.empty() && ! t.notes.is; }; const auto free = [&] (int i) { const auto& t = now.tracks[(size_t) i]; if (! t.name.startsWith ("Swell") || t.notes.is) return false; for (const auto& c : t.clips) if (c.at + push < at + length && c.end() + push > at) return false; return true; };
    for (int k = 1; to < 0 && k < song::kTracks; ++k) if (free ((track_ + k) % song::kTracks)) to = (track_ + k) % song::kTracks;
    for (int k = 1; to < 0 && k < song::kTracks; ++k) if (empty ((track_ + k) % song::kTracks)) to = (track_ + k) % song::kTracks;
    if (to < 0) { error = "All eight tracks are in use. Empty one for the swell"; return false; }

    // Its sound becomes a file of the song, whole or not at all: written elsewhere first, then brought in as every other file is.
    const auto temp = File::getSpecialLocation (File::tempDirectory).getNonexistentChildFile (File::createLegalFileName (("Swell before " + name_).substring (0, 60)), ".wav"); song::Audio made; bool ok = false; float over = 0.0f;
    { std::unique_ptr<OutputStream> o (temp.createOutputStream()); if (o != nullptr) { auto w = WavAudioFormat().createWriterFor (o, AudioFormatWriterOptions().withSampleRate (rate_).withNumChannels (2).withBitsPerSample (24)); float top = 0.0f; for (const auto* x : { &made_.left, &made_.right }) for (const float v : *x) top = jmax (top, std::abs (v)); if (top > 0.95f) { over = Decibels::gainToDecibels (top / 0.95f); for (auto* x : { &made_.left, &made_.right }) for (float& v : *x) v *= 0.95f / top; }      // the file ends at full scale, the clip does not
        const float* d[] { made_.left.data() + skip, made_.right.data() + skip }; ok = w != nullptr && w->writeFromFloatArrays (d, 2, (int) length) && w->flush(); } }
    ok = ok && Tracks::bring (temp, folder_, now.rate, made, error); temp.deleteFile(); if (! ok) { if (error.isEmpty()) error = "The disk does not take the file"; return false; }
    const auto cycle = studio.cycle(); const bool fresh = empty (to); studio.edit ([&] (song::State& s)
    {
        if (push > 0) pushSong (s, push); s.files.push_back (made); song::Clip c; c.file = (int) s.files.size() - 1; c.at = at; c.length = made.length; c.gainDb = clip_.gainDb + over; if (skip > 0) c.fadeIn = (int) jmin (made.length / 2, (Frame) (0.05 * s.rate));
        auto& t = s.tracks[(size_t) to]; if (fresh) { t.name = "Swell"; t.gainDb = like_.gainDb; t.pan = like_.pan; t.mute = t.solo = t.through = false; } song::place (t, c);
    });
    if (push > 0 && cycle.second > cycle.first) studio.setCycle (cycle.first + push, cycle.second + push);
    done.track = to; done.at = at; done.length = made.length; done.pushed = push; return true;
}
bool swellBefore (Tracks& studio, int track, int clip, const mr::reverb::BeforeSettings& s, SwellRoom room, SwellPut& done, String& error) { SwellJob j; return j.take (studio, track, clip, s, error) && j.render (error) && j.put (studio, room, done, error); }
