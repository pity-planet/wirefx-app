// The small studio, without a device: what is played stands where it was put, to the sample; what is
// recorded is the rig alone; what was cut or moved comes back; and a song opens again as it was left.
#include "OwnDocuments.h"
#include "../../Source/plugin/SongEdit.h"
#include "../../Source/plugin/TakeWriter.h"

#include <cstdio>

using namespace juce;

namespace
{
int checks = 0, bad = 0;
void check (const char* what, bool ok, const String& more = {}) { ++checks; if (! ok) ++bad; std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", what, more.isEmpty() ? "" : "  ", more.toRawUTF8()); }
void wav (const File& f, double rate, int channels, const std::function<float (int64, int)>& at, int64 n)
{
    f.deleteFile(); std::unique_ptr<OutputStream> s (f.createOutputStream()); auto w = WavAudioFormat().createWriterFor (s, AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (channels).withBitsPerSample (24)); AudioBuffer<float> b (channels, 8192);
    for (int64 k = 0; k < n; k += 8192) { const int m = (int) jmin ((int64) 8192, n - k); for (int c = 0; c < channels; ++c) for (int i = 0; i < m; ++i) b.setSample (c, i, at (k + i, c)); w->writeFromAudioSampleBuffer (b, 0, m); }
}
std::vector<float> readBack (const File& f, int channel = 0) { std::unique_ptr<AudioFormatReader> r (WavAudioFormat().createReaderFor (f.createInputStream().release(), true)); if (r == nullptr) return {}; AudioBuffer<float> b (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); const auto* p = b.getReadPointer (channel); return { p, p + b.getNumSamples() }; }

struct Player
{
    Tracks& t; Random random { 5 }; std::function<float (int64)> rig = [] (int64) { return 0.0f; }; int64 at = 0;
    // Plays so many samples in blocks of changing size. The disk is given the time it has in a real device.
    std::vector<float> run (int64 n, int fixed = 0)
    {
        std::vector<float> all; all.reserve ((size_t) n); std::vector<float> l (4096), r (4096), a (4096); while ((int64) all.size() < n)
        {
            const int m = (int) jmin (n - (int64) all.size(), (int64) (fixed > 0 ? fixed : 1 + random.nextInt (1024))); std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f); for (int i = 0; i < m; ++i) a[(size_t) i] = rig (at + i);
            float* out[] { l.data(), r.data() }; const float* in[] { a.data(), a.data() }; for (int k = 0; k < 400 && ! t.buffered(); ++k) Thread::sleep (1); t.begin (m); if (const auto* s = t.send()) for (int i = 0; i < m; ++i) a[(size_t) i] = 2.0f * s[0][i]; const Tracks::Sides sources[] { in, in, nullptr, nullptr, in }; t.end (out, 2, sources, m); /* what is sent comes back twice as loud: the rig of this test */ all.insert (all.end(), l.begin(), l.begin() + m); at += m;
        }
        return all;
    }
};
double level (const std::vector<float>& x, size_t from, size_t to) { double s = 0.0; for (size_t i = from; i < jmin (to, x.size()); ++i) s += x[i] * x[i]; return std::sqrt (s / (double) jmax ((size_t) 1, jmin (to, x.size()) - from)); }
// How far a stretch is from a sine of this frequency that begins at the given time, seconds.
double beside (const std::vector<float>& x, size_t from, size_t to, double hz, double rate, double begins, double high) { double w = 0.0; for (size_t i = from; i < jmin (to, x.size()); ++i) w = jmax (w, std::abs (x[i] - high * std::sin (MathConstants<double>::twoPi * hz * ((double) i / rate - begins)))); return w; }
File fileOf (const Tracks& t, int track, int clip) { const auto& c = t.state().tracks[(size_t) track].clips; return isPositiveAndBelow (clip, (int) c.size()) ? t.folder().getChildFile ("Audio").getChildFile (t.state().files[(size_t) c[(size_t) clip].file].name) : File(); }

// Another rate of the device: the song keeps its pitch and its places, and what is recorded fits it.
void rates (const File& root)
{
    std::printf ("\nAnother rate of the device\n"); String error; using song::Frame; const auto home = root.getChildFile ("Rates"), a = root.getChildFile ("sine.wav"); wav (a, 48000.0, 1, [] (int64 i, int) { return 0.5f * (float) std::sin (MathConstants<double>::twoPi * 1000.0 * (double) i / 48000.0); }, 96000);
    { Tracks t; t.prepare (48000.0); t.create (home, error); song::Audio f; Tracks::bring (a, home, 48000.0, f, error); t.place (f, 0, 24000); check ("a song at 48 kHz", t.save (error), error); }
    for (const double rate : { 44100.0, 96000.0, 88200.0 })
    {
        Tracks t; t.prepare (rate); t.open (home, error); Player p { t }; t.seek (0); p.run (64); const auto late = t.missed(); t.play (true); const auto x = p.run ((int64) (rate * 2.6)); const auto from = (size_t) (rate * 0.5); const double off = beside (x, from + 200, (size_t) (rate * 2.49), 1000.0, rate, 0.5, 0.5);
        check (("at " + String (rate / 1000.0, 1) + " kHz it plays at its own pitch, to the sample").toRawUTF8(), t.converts() && off < 2.0e-3 && level (x, 0, from - 100) == 0.0, "worst " + String (off, 6)); check ("  it says where it is in the time of the song, and stops at its end", ! t.playing() && std::abs (t.position() - (Frame) (48000 * 2.55)) < 2400, String (t.position())); check ("  nothing came late", t.missed() == late);
        t.seek (72000); p.run (64); check ("  found again after a jump", std::abs (t.position() - 72000) <= 1, String (t.position()));
    }
    Tracks t; t.prepare (44100.0); t.open (home, error); Player p { t }; p.rig = [&p] (int64 i) { return 0.4f * (float) std::sin (MathConstants<double>::twoPi * 500.0 * (double) i / 44100.0); }; t.setCountIn (0); t.seek (48000); p.run (64); const auto o = p.at; check ("a take begins at 44.1 kHz in a song at 48", t.record (2, Tracks::From::rig, 441, error), error); p.run (88200); check ("  and ends well", t.stop());
    const auto& c = t.state().tracks[2].clips; const auto x = readBack (fileOf (t, 2, 0)); std::unique_ptr<AudioFormatReader> r (WavAudioFormat().createReaderFor (fileOf (t, 2, 0).createInputStream().release(), true)); check ("  its file has the rate of the song", r != nullptr && r->sampleRate == 48000.0 && c.size() == 1 && std::abs (c[0].length - 96000) <= 2, c.empty() ? String() : String (c[0].length)); check ("  its place is that of the song, the latency taken off", c.size() == 1 && std::abs (c[0].at - (48000 - 480)) <= 1, c.empty() ? String() : String (c[0].at));
    const double off = beside (x, 100, 95000, 500.0, 48000.0, -(double) o / 44100.0, 0.4); check ("  and what is in it has its pitch", off < 2.0e-3, String (off, 6)); r.reset();
    t.prepare (48000.0); check ("the device changes while the song is open: nothing moves", ! t.converts() && c.size() == 1 && t.state().tracks[0].clips[0].at == 24000); t.seek (0); t.edit ([] (song::State& s) { s.tracks[2].mute = true; }); Player q { t }; q.run (64); t.play (true); const auto y = q.run (100000); check ("  and it plays on at its pitch", beside (y, 24200, 99000, 1000.0, 48000.0, 0.5, 0.5) < 1.0e-4); t.stop();
}

// Files that are gone, and a disk that is full.
void trouble (const File& root)
{
    std::printf ("\nMissing files and a full disk\n"); String error; using song::Frame; const auto home = root.getChildFile ("Trouble"), a = root.getChildFile ("backing.wav"); wav (a, 48000.0, 2, [] (int64 i, int) { return 0.3f * (float) std::sin (0.03 * (double) i); }, 120000);
    { Tracks t; t.prepare (48000.0); t.create (home, error); song::Audio f; Tracks::bring (a, home, 48000.0, f, error); t.place (f, 0, 10000); t.place (f, 1, 200000); t.save (error); } const auto inside = home.getChildFile ("Audio").getChildFile ("backing.wav"), aside = root.getChildFile ("elsewhere.wav"); inside.moveFileTo (aside);
    {
        Tracks t; t.prepare (48000.0); check ("a song opens without its file", t.open (home, error), error); const auto l = t.lostFiles(); check ("  it names what is missing", l.size() == 2 && t.lost (l[0]), String (l.size())); check ("  the clip keeps its place and its length", t.state().tracks[0].clips.size() == 1 && t.state().tracks[0].clips[0].at == 10000 && t.state().tracks[0].clips[0].length == 120000);
        Player p { t }; t.seek (20000); p.run (64); t.play (true); auto x = p.run (4000); check ("  it plays silence there", level (x, 0, 4000) == 0.0); t.stop();
        aside.copyFileTo (inside); for (int i = 0; i < 100 && t.lost (l[0]); ++i) Thread::sleep (50); check ("the file is put back: found by itself", ! t.lost (l[0])); t.seek (20000); p.run (64); t.play (true); x = p.run (4000); check ("  and heard", level (x, 200, 4000) > 0.15, String (level (x, 200, 4000))); t.stop();
    }
    inside.deleteFile();
    {
        Tracks t; t.prepare (48000.0); t.open (home, error); const auto l = t.lostFiles(); const auto shorter = root.getChildFile ("other take.wav"); wav (shorter, 44100.0, 2, [] (int64 i, int) { return 0.2f * (float) std::sin (0.05 * (double) i); }, 44100); song::Audio made; check ("another file is brought in for it, whatever its rate", Tracks::bring (shorter, home, 48000.0, made, error), error); for (const int k : l) t.reconnect (k, made);
        check ("  the clip stands where it stood", t.lostFiles().empty() && t.state().tracks[0].clips[0].at == 10000 && t.state().tracks[0].clips[0].length == 120000); Player p { t }; t.seek (20000); p.run (64); t.play (true); const auto x = p.run (4000); check ("  and sounds", level (x, 200, 4000) > 0.1); t.stop(); t.undo(); t.undo(); check ("  Undo takes it back", ! t.lostFiles().empty()); t.redo(); t.redo(); check ("  Redo too", t.lostFiles().empty()); t.save (error);
    }
    // The disk takes 70 MB more, then nothing.
    const auto json = home.getChildFile ("song.json").loadFileAsString(); float ramp = 0.0f; ignoreUnused (ramp);
    {
        Tracks t; t.prepare (48000.0); t.open (home, error); Player p { t }; p.rig = [] (int64 i) { return 0.4f * (float) std::sin (0.11 * (double) i); }; t.setCountIn (0); t.seek (300000); p.run (64); const auto o = p.at; Disk::room.store ((int64) 60 * 1024 * 1024); const bool began = t.record (3, Tracks::From::rig, 0, error); Disk::room.store (400000); check ("a take begins while there is room", began, error); p.run (48000 * 2); for (int i = 0; i < 100 && t.recording(); ++i) { Thread::sleep (10); t.tick(); }
        check ("the disk is full: the take ends by itself", ! t.recording() && ! t.playing()); const auto& c = t.state().tracks[3].clips; const auto x = readBack (fileOf (t, 3, 0)); double off = 1.0; if (! x.empty()) { off = 0.0; for (size_t i = 0; i < x.size(); ++i) off = jmax (off, (double) std::abs (x[i] - p.rig (o + (int64) i))); } check ("  what there was room for is on the track, and right", c.size() == 1 && c[0].at == 300000 && c[0].length == (Frame) x.size() && x.size() > 50000 && off < 1.0e-6, String (x.size()) + " frames, off " + String (off, 8));
        check ("  no new take begins", ! t.record (4, Tracks::From::rig, 0, error), error); Disk::room.store (100); check ("  the song cannot be saved, and says so", ! t.save (error), error); check ("  and the one on the disk is the last good one", home.getChildFile ("song.json").loadFileAsString() == json && t.changed());
        const auto mix = root.getChildFile ("full.wav"); mix.replaceWithText ("the finished file"); check ("  an export fails and leaves the file that was there", ! t.mixdown (mix, 0, 48000, error) && mix.loadFileAsString() == "the finished file", error); song::Audio f; const int n = home.getChildFile ("Audio").getNumberOfChildFiles (File::findFiles); check ("  a file that does not fit leaves nothing behind", ! Tracks::bring (a, home, 48000.0, f, error) && home.getChildFile ("Audio").getNumberOfChildFiles (File::findFiles) == n, error);
    }
    Disk::room.store (-1); { Tracks t; t.prepare (48000.0); t.open (home, error); const auto& c = t.state().tracks[3].clips; check ("closed without saving, opened again: the take is offered back", t.takeRecovered().size() == 1 && c.size() == 1 && c[0].at == 300000); check ("  and with room again the song is saved", t.save (error) && home.getChildFile ("Audio").findChildFiles (File::findFiles, false, "*.note").isEmpty(), error); }
}

// Several takes of one place.
void takes (const File& root)
{
    std::printf ("\nTakes\n"); String error; using song::Frame; const auto home = root.getChildFile ("Takes"); Tracks t; t.prepare (48000.0); t.create (home, error); t.setCountIn (0); Player p { t }; float loud = 0.1f; p.rig = [&loud] (int64) { return loud; }; const auto& tr = t.state().tracks[0]; const auto heard = [&] (Frame at) { t.seek (at); p.run (64); t.play (true); const auto x = p.run (600); t.stop(); p.run (200); return x[400]; };
    p.run (64); t.record (0, Tracks::From::rig, 0, error); p.run (96000); t.stop(); check ("the first take of an empty place is just there", tr.clips.size() == 1 && tr.choices.empty() && t.takeTaken().choice == -1); const auto first = tr.clips; p.run (200);
    loud = 0.2f; t.seek (24000); p.run (64); t.record (0, Tracks::From::rig, 480, error, 72000, 48000); p.run (24000 + 24000 + 100); check ("a part goes on until its last tone has come in", t.recording()); p.run (1000); t.tick(); check ("  and ends", ! t.recording()); const auto now = t.takeTaken();
    check ("both takes are kept", tr.choices.size() == 1 && tr.choices[0].from == 48000 && tr.choices[0].to == 72000 && tr.choices[0].versions.size() == 2 && tr.choices[0].chosen == 1 && now.choice == 0 && now.used && ! now.early); check ("  the new one fills the part exactly", tr.clips.size() == 3 && tr.clips[1].at == 48000 && tr.clips[1].end() == 72000 && tr.clips[1].from == 480); check ("  it is heard", std::abs (heard (60000) - 0.2f) < 1.0e-5f, String (heard (60000)));
    t.edit ([] (song::State& s) { song::choose (s.tracks[0], 0, 0); }); check ("the old one is chosen: heard as before", std::abs (heard (60000) - 0.1f) < 1.0e-5f, String (heard (60000))); t.edit ([] (song::State& s) { song::choose (s.tracks[0], 0, 1); }); check ("  and the new one again", std::abs (heard (60000) - 0.2f) < 1.0e-5f); t.undo(); check ("  each choice is one step of Undo", tr.choices[0].chosen == 0); t.redo();
    loud = 0.3f; t.seek (24000); p.run (64); t.record (0, Tracks::From::rig, 0, error, 72000, 48000); p.run (24000 + 9000); t.stop(); const auto brief = t.takeTaken(); check ("stopped early: what was heard stays", brief.early && ! brief.used && tr.choices[0].chosen == 1 && std::abs (heard (60000) - 0.2f) < 1.0e-5f && std::abs (heard (50000) - 0.2f) < 1.0e-5f); check ("  the short one waits as a take of its own", tr.choices[0].versions.size() == 3 && tr.choices[0].versions[2].name.contains ("short"), tr.choices[0].versions.back().name);
    t.edit ([] (song::State& s) { song::choose (s.tracks[0], 0, 2); }); check ("  chosen, it goes over into the one before", std::abs (heard (50000) - 0.3f) < 1.0e-5f && std::abs (heard (62000) - 0.2f) < 1.0e-5f, String (heard (50000)) + " " + String (heard (62000)));
    check ("saved and opened with all takes", t.save (error), error); { Tracks again; again.prepare (48000.0); check ("  the same", again.open (home, error) && again.state() == t.state(), error); }
    t.edit ([] (song::State& s) { song::choose (s.tracks[0], 0, 1); s.tracks[0].clips[1].gainDb = -6.0f; song::choose (s.tracks[0], 0, 0); song::choose (s.tracks[0], 0, 1); }); check ("a take that was edited comes back as it was left", tr.clips[1].gainDb == -6.0f && tr.choices[0].versions.size() == 3);
    t.edit ([] (song::State& s) { std::vector<song::Where> all; for (int k = 0; k < (int) s.tracks[0].clips.size(); ++k) all.push_back ({ 0, k }); song::move (s, all, 12000, 2, false); }); const auto& to = t.state().tracks[2]; check ("moved to another track, the other takes go along", tr.choices.empty() && to.choices.size() == 1 && to.choices[0].from == 60000 && to.choices[0].versions[0].clips[0].at == 60000); t.edit ([] (song::State& s) { song::choose (s.tracks[2], 0, 0); }); check ("  and can be chosen there", to.clips.size() == 3 && to.clips[1].at == 60000 && to.clips[1].from == 48000); t.edit ([] (song::State& s) { song::keepOnly (s.tracks[2], 0); }); check ("only the one that is heard is kept, when asked", to.choices.empty() && to.clips.size() == 3); ignoreUnused (first);
}

// Clips that are moved together, and where they fit.
void moving()
{
    std::printf ("\nMoving\n"); using namespace song; State s; for (int i = 0; i < 3; ++i) s.files.push_back ({ "a.wav", "a", 100000, 2 }); s.tracks[0].clips = { { 0, 0, 0, 1000 }, { 1, 0, 2000, 1000 }, { 2, 0, 5000, 1000 } }; s.tracks[1].clips = { { 0, 0, 500, 1000 } };
    check ("a clip fits where nothing is", fits (s, { { 0, 0 } }, 1000, 0, false)); check ("  not over another one", ! fits (s, { { 0, 0 } }, 1500, 0, false)); check ("  not over its own place when it is copied", ! fits (s, { { 0, 0 } }, 500, 0, true)); check ("  and not before the start", ! fits (s, { { 0, 0 } }, -1, 0, false)); const auto by = nearest (s, { { 0, 0 } }, 1700, 0, false); check ("the nearest place is offered", by && *by == 1000, by ? String (*by) : String()); const auto far = nearest (s, { { 0, 0 } }, 2900, 0, false); check ("  on the other side when that is nearer", far && *far == 3000, far ? String (*far) : String());
    auto x = s; const auto now = move (x, { { 0, 0 }, { 0, 1 }, { 1, 0 } }, 7000, 1, false); check ("three clips of two tracks go together", x.tracks[0].clips.size() == 1 && x.tracks[1].clips.size() == 2 && x.tracks[2].clips.size() == 1 && x.tracks[1].clips[0].at == 7000 && x.tracks[1].clips[1].at == 9000 && x.tracks[2].clips[0].at == 7500 && now.size() == 3); x = s; move (x, { { 0, 2 } }, 1000, 0, true); check ("copied: the first one stays", x.tracks[0].clips.size() == 4);
    check ("room for a new one", room (s.tracks[0], 2500, 2000) == 3000 && room (s.tracks[0], 1100, 500) == 1100, String (room (s.tracks[0], 2500, 2000))); const auto edge = between (s.tracks[0], 1); check ("an edge can be pulled as far as the next clip", edge.first == 1000 && edge.second == 5000);
    s.tracks[3].notes.is = true; check ("nothing is put on a track for notes", ! fits (s, { { 0, 0 } }, 0, 3, false));
}

// One clock for all that plays along.
void clocks (const File& root)
{
    std::printf ("\nThe clock\n"); String error; using song::Frame; Tracks t; t.prepare (48000.0); t.create (root.getChildFile ("Clock"), error); t.edit ([] (song::State& s) { s.bpm = 100.0; }); mr::Transport c; std::vector<float> l (4096), r (4096); float* out[] { l.data(), r.data() }; Random dice { 9 };
    const auto block = [&] (int m, int& did) { did = t.begin (m, false); const bool on = t.clock (c); t.end (out, 2, nullptr, did); return on; }; int did = 0; check ("it stands still while the song does", ! block (256, did) && did == 256); t.setCycle (48000, 96000); t.seek (40000); block (64, did); t.play (true);
    double worst = 0.0, next = -1.0; Frame at = 40000; int jumps = 0; const double beat = 28800.0; for (int i = 0; i < 600; ++i) { if (! block (1 + dice.nextInt (1500), did)) break; const double want = (double) at / beat; double off = c.ppq - want; off -= 3360.0; worst = jmax (worst, std::abs (off)); if (next >= 0.0 && std::abs (c.ppq - next) > 1.0e-6) ++jumps; at += did; next = c.ppq + did / beat; if (at >= 96000) at -= 48000; }
    check ("every block begins at the beat of the song, also after the loop comes round", worst < 1.0e-6 && c.bpm == 100.0 && jumps > 5, "worst " + String (worst, 9) + " quarters, " + String (jumps) + " rounds"); t.stop(); block (4096, did); block (64, did); t.setCycle (0, 0); t.seek (0); t.setCountIn (4); block (64, did); t.record (0, Tracks::From::rig, 0, error); block (64, did); check ("the bar before a take counts up to it", std::abs (c.ppq - (3360.0 - 4.0)) < 1.0e-6, String (c.ppq)); t.stop(); block (4096, did); check ("  and is over when it is stopped", ! t.playing() && t.position() == 0 && std::abs (l[2000]) == 0.0f); block (64, did);
    t.seek (0); block (64, did); t.play (true, 0.05); int quiet = 0; while (quiet < 100000 && t.position() == 0) { block (64, did); quiet += did; } check ("a moment of silence before it, when the drums are to come in on the bar", quiet >= 2400 && quiet <= 2400 + 128, String (quiet)); t.stop();
}
} // namespace

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0); ScopedJuceInitialiser_GUI gui; const OwnDocuments documents; const auto root = File::getSpecialLocation (File::tempDirectory).getChildFile ("mr-tracks-" + String::toHexString (Random::getSystemRandom().nextInt64())); root.createDirectory(); String error; const double rate = 48000.0; using song::Frame;
    const auto a = root.getChildFile ("a.wav"), b = root.getChildFile ("b.wav"); const auto ramp = [] (int64 i, int) { return 0.5f * (float) ((i * 7919) % 65536 - 32768) / 32768.0f; };
    wav (a, rate, 1, ramp, 200000); wav (b, rate, 2, [] (int64 i, int c) { return c == 0 ? 0.25f * (float) std::sin (0.05 * (double) i) : -0.125f; }, 70001);
    Tracks t; t.prepare (rate); const auto home = root.getChildFile ("Song"); check ("a new song", t.create (home, error), error); song::Audio fa, fb; check ("a file comes in", Tracks::bring (a, home, rate, fa, error) && fa.length == 200000 && fa.channels == 1, error); check ("  and a second one", Tracks::bring (b, home, rate, fb, error) && fb.length == 70001, error);

    // D1: two files, each in its place, heard together.
    t.place (fa, 0, 1000); t.place (fb, 1, 50000); Player p { t }; t.seek (0); t.play (true); auto out = p.run (210000); double worst = 0.0; Frame where = -1; int count = 0;
    for (Frame i = 500; i < 210000; ++i) { float want = 0.0f; if (i >= 1000 && i < 201000) want += ramp (i - 1000, 0); if (i >= 50000 && i < 120001) want += 0.25f * (float) std::sin (0.05 * (double) (i - 50000)); const double off = std::abs (out[(size_t) i] - want); if (off > worst) { worst = off; where = i; } if (off > 1.0e-5) ++count; }
    check ("both stand where they were put, to the sample", worst < 1.0e-5, "worst " + String (worst, 8) + " at " + String (where) + ", " + String (count) + " off"); check ("  no piece came late", t.missed() == 0, String (t.missed())); check ("  it stops at the end by itself", ! t.playing());
    t.seek (120000 - 300); t.play (true); out = p.run (4000); worst = 0.0; for (int i = 100; i < 4000; ++i) { const Frame k = 119700 + i; float want = ramp (k - 1000, 0); if (k < 120001) want += 0.25f * (float) std::sin (0.05 * (double) (k - 50000)); worst = jmax (worst, (double) std::abs (out[(size_t) i] - want)); } check ("found again after a jump, with the last sample of the second file", worst < 1.0e-5, String (worst, 8)); t.stop();

    // D2: the backing, the click and the bars before it are heard, and only the rig is in the take.
    t.setClick (true); t.setCountIn (2); t.seek (30000); p.run (128); check ("a take begins", t.record (2, Tracks::From::rig, 0, error), error); out = p.run (48000 + 40000); float heard = 0.0f; for (int i = 48000 + 2000; i < 88000; ++i) heard = jmax (heard, std::abs (out[(size_t) i])); check ("the backing is heard meanwhile", heard > 0.3f, String (heard)); check ("  and it ends well", t.stop());
    { const auto& c = t.state().tracks[2].clips; const bool one = c.size() == 1; check ("the take stands where the song was", one && c[0].at == 30000 && c[0].length == 40000, one ? String (c[0].at) + " + " + String (c[0].length) : String ("none")); const auto x = one ? readBack (home.getChildFile ("Audio").getChildFile (t.state().files[(size_t) c[0].file].name)) : std::vector<float>(); float top = 0.0f; for (const float v : x) top = jmax (top, std::abs (v)); check ("a silent rig gives a silent take: no backing, no click", ! x.empty() && top == 0.0f, String (top)); }
    p.rig = [] (int64 i) { return 0.4f * (float) std::sin (0.11 * (double) i); }; t.setCountIn (0); t.seek (60000); p.run (128); const auto from = p.at; t.record (3, Tracks::From::rig, 500, error); p.run (30000); t.stop();
    { const auto& c = t.state().tracks[3].clips; const auto x = c.empty() ? std::vector<float>() : readBack (home.getChildFile ("Audio").getChildFile (t.state().files[(size_t) c[0].file].name)); double off = 1.0; if (x.size() == 30000) { off = 0.0; for (size_t i = 0; i < x.size(); ++i) off = jmax (off, (double) std::abs (x[i] - p.rig (from + (int64) i))); } check ("what was played is in the file, all of it", off < 1.0e-6, String (off, 9) + " of " + String (x.size())); check ("  put earlier by the latency", ! c.empty() && c[0].at == 59500, c.empty() ? String() : String (c[0].at)); }
    t.undo(); check ("Undo takes the take off the track, not off the disk", t.state().tracks[3].clips.empty() && home.getChildFile ("Audio").getChildFile ("take 002.wav").existsAsFile()); t.redo(); check ("  and Redo puts it back", t.state().tracks[3].clips.size() == 1);

    // D3: cutting, moving, mixing; the files stay as they are.
    const auto size = home.getChildFile ("Audio").getChildFile (fa.name).getSize(); MemoryBlock whole; home.getChildFile ("Audio").getChildFile (fa.name).loadFileAsData (whole); const auto untouched = [&] { MemoryBlock now; home.getChildFile ("Audio").getChildFile (fa.name).loadFileAsData (now); return now == whole; };
    t.setClick (false); t.edit ([] (song::State& s) { song::split (s.tracks[0], 0, 100000); s.tracks[0].clips[1].at += 5000; s.tracks[1].mute = true; s.tracks[2].mute = true; s.tracks[3].mute = true; s.tracks[0].gainDb = -6.0f; s.tracks[0].pan = 0.5f; }); check ("cut and moved", t.state().tracks[0].clips.size() == 2 && t.state().tracks[0].clips[1].at == 105000);
    const float g = Decibels::decibelsToGain (-6.0f) * 0.5f; t.seek (90000); p.run (2048); t.play (true); out = p.run (30000); worst = 0.0; for (int i = 200; i < 30000; ++i) { const Frame k = 90000 + i; if ((k > 99900 && k < 100000) || (k >= 105000 && k < 105100)) continue; const float want = k < 100000 ? ramp (k - 1000, 0) : k < 105000 ? 0.0f : ramp (k - 6000, 0); worst = jmax (worst, (double) std::abs (out[(size_t) i] - g * want)); } check ("  heard like that, 6 dB down and to the right", worst < 1.0e-5, String (worst, 8)); { float jump1 = 0.0f; for (int i = 9990; i < 10010; ++i) if (90000 + i >= 99998 && 90000 + i <= 100000) jump1 = jmax (jump1, std::abs (out[(size_t) i])); check ("  the cut itself is not heard: both edges come from nothing", jump1 < 0.02f && std::abs (out[15000]) < 0.02f, String (jump1)); } t.stop(); check ("  and the file is untouched", home.getChildFile ("Audio").getChildFile (fa.name).getSize() == size && untouched());
    { song::Track x; song::place (x, { 0, 0, 0, 1000 }); song::place (x, { 1, 0, 400, 200 }); check ("a clip put into another one leaves both ends of it", x.clips.size() == 3 && x.clips[0].length == 400 && x.clips[2].at == 600 && x.clips[2].from == 600 && x.clips[2].length == 400); }
    check ("saved", t.save (error), error); const auto kept = t.state(); { Tracks again; again.prepare (rate); check ("open again: everything where it was", again.open (home, error) && again.state() == kept, error); }

    // D4: one part is played again, and the whole goes into one file.
    t.edit ([] (song::State& s) { s.tracks[3].mute = false; }); const auto was = t.state().tracks[3].clips[0]; p.rig = [] (int64) { return 0.2f; }; t.seek (70000); p.run (128); t.record (3, Tracks::From::rig, 0, error, 74000); p.run (9000); t.tick(); check ("the part ends by itself", ! t.recording() && ! t.playing());
    { const auto& c = t.state().tracks[3].clips; check ("  and stands between the two ends of the old take", c.size() == 3 && c[0].end() == 70000 && c[1].at == 70000 && c[1].end() == 74000 && c[2].at == 74000 && c[2].end() == was.end(), String (c.size())); } t.undo(); check ("  Undo brings the old take back", t.state().tracks[3].clips.size() == 1 && t.state().tracks[3].clips[0] == was);
    t.seek (66000); p.run (128); t.record (3, Tracks::From::rig, 0, error, 74000, 70000); { const auto x = p.run (9000); float before = 0.0f; for (int i = 200; i < 3900; ++i) before = jmax (before, std::abs (x[(size_t) i])); check ("with a run-up: the old take is heard until the part begins", before > 0.2f, String (before)); } t.tick();
    { const auto& c = t.state().tracks[3].clips; check ("  and only the part is taken", c.size() == 3 && c[1].at == 70000 && c[1].length == 4000, String (c.size())); } t.undo();
    const auto mix = root.getChildFile ("mix.wav"); t.edit ([] (song::State& s) { s.tracks[2].mute = s.tracks[3].mute = true; }); check ("exported", t.mixdown (mix, 90000, 30000, error), error); { const auto x = readBack (mix); worst = 1.0; if (x.size() == 30000) { worst = 0.0; for (int i = 200; i < 30000; ++i) worst = jmax (worst, (double) std::abs (x[(size_t) i] - out[(size_t) i])); } check ("  sounds as it did when it was played", worst < 1.0e-6, String (worst, 9)); }
    check ("an export that is stopped leaves the finished file alone", ! t.mixdown (mix, 0, 200000, error, [] (float) { return false; }) && readBack (mix).size() == 30000);

    // D5: a plain take goes through the rig again and is recorded on another track; what a crash leaves behind comes back.
    t.edit ([] (song::State& s) { for (auto& x : s.tracks) { x.mute = false; x.solo = false; x.gainDb = 0.0f; x.pan = 0.0f; } for (int i = 1; i < 8; ++i) s.tracks[(size_t) i].clips.clear(); s.tracks[0].clips.resize (1); s.tracks[0].through = true; }); t.setCountIn (0); t.seek (20000); p.run (128); { const auto dry = p.run (10); t.record (5, Tracks::From::rig, 0, error); const auto x = p.run (20000); float direct = 0.0f; for (const float v : x) direct = jmax (direct, std::abs (v)); t.stop(); const auto& c = t.state().tracks[5].clips; const auto y = c.empty() ? std::vector<float>() : readBack (home.getChildFile ("Audio").getChildFile (t.state().files[(size_t) c[0].file].name)); double off = 1.0; if (y.size() == 20000) { off = 0.0; for (int i = 200; i < 20000; ++i) off = jmax (off, (double) std::abs (y[(size_t) i] - 2.0f * ramp (20000 + i - 1000, 0))); } check ("a plain take goes through the rig and is recorded again", off < 1.0e-5 && direct == 0.0f, String (off, 8) + ", heard beside the rig " + String (direct)); }
    { t.save (error); const auto lost = home.getChildFile ("Audio").getChildFile ("take 900.wav"); wav (lost, rate, 2, [] (int64, int) { return 0.1f; }, 30000); lost.withFileExtension ("note").replaceWithText ("6 50000 300"); Tracks again; again.prepare (rate); again.open (home, error); const auto& c = again.state().tracks[6].clips; check ("a take that a crash had left behind is on its track again", c.size() == 1 && c[0].at == 49700 && c[0].length == 30000 && again.takeRecovered().size() == 1 && lost.withFileExtension ("note").exists()); again.save (error); check ("  and its note goes only when the song is saved with it", ! lost.withFileExtension ("note").exists()); }

    // Eight long files: no more memory than eight short ones, and nothing late.
    { const auto big = root.getChildFile ("long.wav"); wav (big, rate, 2, [] (int64 i, int) { return 0.1f * (float) std::sin (0.01 * (double) i); }, (int64) rate * 60); song::Audio f; Tracks::bring (big, home, rate, f, error); for (int i = 0; i < 8; ++i) t.place (f, i, 0); t.edit ([] (song::State& s) { for (auto& x : s.tracks) { x.mute = false; x.gainDb = -18.0f; x.pan = 0.0f; x.through = false; } }); t.setCycle (0, 0); t.seek (0); t.play (true); const int late = t.missed(); const auto t0 = Time::getMillisecondCounterHiRes(); p.run ((int64) rate * 20, 128); const double ms = Time::getMillisecondCounterHiRes() - t0; check ("eight tracks at 128 samples: nothing late", t.missed() == late, String (t.missed() - late)); std::printf ("      20 s of eight stereo tracks in %.0f ms, %.2f %% of real time, reading included\n", ms, ms / 200.0); t.stop();
      Thread::sleep (300); check ("the picture of a file is there", t.peaks (t.state().tracks[0].clips[0].file, 0, (Frame) rate * 60, 100).size() == 100); }
    { song::Audio f; const auto c = root.getChildFile ("c.wav"); wav (c, 44100.0, 1, [] (int64 i, int) { return 0.5f * (float) std::sin (0.0627 * (double) i); }, 44100); check ("another sample rate is made to fit", Tracks::bring (c, home, rate, f, error) && std::abs (f.length - 48000) <= 1, String (f.length)); }
    t.stop(); rates (root); trouble (root); takes (root); moving(); clocks (root);
    root.deleteRecursively(); std::printf ("%d checks, %d failed\n", checks, bad); return bad > 0 ? 1 : 0;
}
