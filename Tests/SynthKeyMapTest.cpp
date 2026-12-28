// The map of the card sampler: what an SFZ file says is what is heard, key by key; what is missing is named; loops of a file
// run without a seam; several files find their keys by themselves; a sample is taken from what comes in; and all of it is
// there again when the rig is opened, also when the files have moved. All files are made here.
#include "../Source/dsp/Catalog.h"
#include "../Source/dsp/blocks/WavWrite.h"
#include "../Source/dsp/effects/synth/Instrument.h"
#include "../Source/dsp/effects/synth/KeyMap.h"
#include "../Source/engine/Engine.h"
#include "bench/AllocationHooks.h"

#include <cstdio>
#include <cstring>
#include <fstream>

using namespace mr;
namespace
{
constexpr double kRate = 48000.0, kTau = 6.283185307179586; int bad = 0, checks = 0;
void check (const char* what, bool ok, double value = 0.0) { ++checks; std::printf ("%s  %-96s %.4g\n", ok ? "ok  " : "FAIL", what, value); if (! ok) ++bad; }
double db (double x) { return 20.0 * std::log10 (x + 1.0e-12); }
NoteEvent on (int note, float hard = 1.0f) { NoteEvent e; e.note = (unsigned char) note; e.value = hard; return e; }
NoteEvent off (int note) { NoteEvent e; e.kind = NoteEvent::Kind::off; e.note = (unsigned char) note; return e; }
std::vector<float> tone (double hz, double seconds, double level = 0.5, double rate = kRate) { std::vector<float> x ((size_t) (seconds * rate)); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (level * std::sin (kTau * hz * (double) i / rate)); return x; }
struct At { int at; NoteEvent e; };
struct Rig
{
    Registry r; const EffectDef* d = nullptr; std::unique_ptr<Effect> fx; long long taken = 0; std::vector<float> l, rr, in;
    Rig() { registerAll (r); d = r.find ("synth.sample-keys"); fx = d->create(); fx->prepare (kRate, 256); for (size_t i = 0; i < d->info.params.size(); ++i) fx->setParameter ((int) i, d->info.params[i].def); set ("converter", 2); set ("filter", 20000); set ("spread", 0); set ("keylevel", 0); fx->reset(); }
    void set (const std::string& id, float v) { for (size_t i = 0; i < d->info.params.size(); ++i) if (d->info.params[i].id == id) { fx->setParameter ((int) i, v); return; } std::printf ("no %s\n", id.c_str()); ++bad; }
    std::string load (const std::string& p) { std::string e; return fx->loadResource (p, e) ? "" : e; }
    std::string say() const { return dynamic_cast<const OwnWork*> (fx.get())->remarks(); }
    synth::MapView view() const { return dynamic_cast<const synth::HasKeyMap*> (fx.get())->mapView(); }
    void play (const std::vector<At>& what, int total) { l.assign ((size_t) total, 0.0f); if (in.size() >= l.size()) std::copy (in.begin(), in.begin() + total, l.begin()); rr = l; size_t next = 0; std::vector<NoteEvent> now; now.reserve (64); for (int at = 0; at < total; at += 256) { const int n = std::min (256, total - at); now.clear(); while (next < what.size() && what[next].at < at + n) { now.push_back (what[next].e); now.back().offset = what[next].at - at; ++next; } Block b; b.left = l.data() + at; b.right = rr.data() + at; b.numSamples = n; b.notes = now.data(); b.numNotes = (int) now.size(); { bench::AllocationWatch w; fx->process (b); taken += w.count(); } fx->collectGarbage(); } }
    // The tone that is heard, by its crossings of zero over the middle part, and its level.
    struct Heard { double hz = 0.0, level = 0.0; };
    Heard listen (int note, float hard = 1.0f) { play ({ { 0, on (note, hard) } }, 24000); const auto h = hear (6000, 22000); play ({ { 0, off (note) } }, 48000); return h; }
    Heard hear (int from, int to) const { double first = -1.0, last = 0.0, sum = 0.0; int n = 0; for (int i = from; i < to; ++i) { const double a = l[(size_t) i - 1], b = l[(size_t) i]; sum += b * b; if (a < 0.0 && b >= 0.0) { const double at = i - 1 + a / (a - b); if (first < 0.0) first = at; else ++n; last = at; } } return { n > 0 ? n * kRate / (last - first) : 0.0, std::sqrt (sum / (to - from)) }; }
};
void text (const std::filesystem::path& p, const std::string& s) { std::filesystem::create_directories (p.parent_path()); std::ofstream (p, std::ios::binary) << s; }
void wav (const std::filesystem::path& p, const std::vector<float>& x, double rate = kRate) { std::string e; if (! file::writeWav (p, { x }, rate, e)) { std::printf ("%s\n", e.c_str()); ++bad; } }
// The loop and the key that samplers write into a file.
void marks (const std::filesystem::path& p, uint32_t key, uint32_t from, uint32_t last) { std::ofstream f (p, std::ios::binary | std::ios::app); const auto u32 = [&f] (uint32_t v) { f.write ((const char*) &v, 4); }; f.write ("smpl", 4); u32 (60); for (const uint32_t v : { 0u, 0u, 0u, key, 0u, 0u, 0u, 1u, 0u, 0u, 0u, from, last, 0u, 0u }) u32 (v); }
double steepest (const std::vector<float>& x, int from) { double d = 0.0; for (size_t i = (size_t) from; i + 1 < x.size(); ++i) d = std::max (d, (double) std::abs (x[i + 1] - 2.0f * x[i] + x[i - 1])); return d; }
double cents (double a, double b) { return a > 0.0 ? 1200.0 * std::log2 (a / b) : 9999.0; }
} // namespace

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0); const auto dir = std::filesystem::temp_directory_path() / "mr-key-map-test"; std::filesystem::remove_all (dir); std::filesystem::create_directories (dir / "wav" / "low"); const auto name = [&] (const char* n) { return file::toText (dir / n); };
    const double c3 = synth::hertz (48), c4 = synth::hertz (60), c5 = synth::hertz (72);
    wav (dir / "wav" / "low" / "C3 soft.wav", tone (c3, 2.0, 0.1)); wav (dir / "wav" / "low" / "C3 hard.wav", tone (3 * c3, 2.0, 0.4)); wav (dir / "wav" / "C4.wav", tone (c4, 2.0, 0.4)); wav (dir / "wav" / "C5.wav", tone (c5, 2.0, 0.4));
    {   // --- text of the format ---
        text (dir / "all.sfz", "// a comment\r\n<control> default_path=wav/ #define $TOP 84 #define $TOPPED 1\r\n#include \"parts/low.sfz\"\r\n/* two\r\nlines <region> sample=never.wav */\r\n<group> lokey=c#4 hikey=$TOP ampeg_release=0.05 cutoff=900\r\n<region> sample=C4.wav hikey=f#4 pitch_keycenter=c4 tune=50\r\n<region> sample=C5.wav lokey=67 pitch_keycenter=72 volume=-6 pan=-100\r\n<region> sample=lost one.wav key=90\r\n<region> sample=gone/two.wav key=91 // and why\r\n<region> trigger=release sample=C4.wav\r\n<region> locc64=64 sample=C4.wav\r\n<region> sample=*sine key=100\r\n");
        text (dir / "parts" / "low.sfz", "<group> hikey=60 pitch_keycenter=48\n<region> sample=low\\C3 soft.wav lovel=1 hivel=63\n<region> sample=low\\C3 hard.wav lovel=64\n");
        Rig g; const auto e = g.load (name ("all.sfz")); if (! e.empty()) std::printf ("      %s\n", e.c_str()); check ("a file with an include, defines, comments, a group and a default path is read", e.empty()); const auto s = g.say(); std::printf ("      %s\n", s.c_str());
        check ("the two recordings that are missing are named", s.find ("2 of 6") != std::string::npos && s.find ("lost one.wav") != std::string::npos && s.find ("gone/two.wav") != std::string::npos); check ("and the opcode that is not used", s.find ("cutoff") != std::string::npos); check ("and that three regions need a pedal, a release or a generator", s.find ("3 regions") != std::string::npos);
        const auto v = g.view(); check ("four zones are there for the page", v.map.zones.size() == 4 && v.sfz && v.own, (double) v.map.zones.size());
        double worst = 0.0; for (const int k : { 36, 48, 60 }) worst = std::max (worst, std::abs (cents (g.listen (k, 0.3f).hz, synth::hertz (k)))); check ("low keys, soft: the soft recording at the right pitch, cents", worst < 0.5, worst);
        worst = 0.0; for (const int k : { 36, 48, 60 }) worst = std::max (worst, std::abs (cents (g.listen (k, 0.9f).hz, 3.0 * synth::hertz (k)))); check ("struck hard: the other recording, cents", worst < 0.5, worst);
        check ("from C#4 on the third one, half a semitone up as written, cents", std::abs (cents (g.listen (62).hz, synth::hertz (62.5))) < 0.5, cents (g.listen (62).hz, synth::hertz (62.5)));
        const auto a = g.listen (66), b = g.listen (67); check ("at the border the next one takes over", std::abs (cents (a.hz, synth::hertz (66.5))) < 1.0 && std::abs (cents (b.hz, synth::hertz (67))) < 1.0, cents (b.hz, synth::hertz (67)));
        g.play ({ { 0, on (67) } }, 24000); double left = 0.0, right = 0.0; for (int i = 4000; i < 20000; ++i) { left += g.l[(size_t) i] * g.l[(size_t) i]; right += g.rr[(size_t) i] * g.rr[(size_t) i]; } check ("its place is the left side, dB between the sides", 10.0 * std::log10 (left / (right + 1.0e-20)) > 60.0, 10.0 * std::log10 (left / (right + 1.0e-20))); g.play ({ { 0, off (67) } }, 24000);
        const double soft = g.listen (48, 0.3f).level, hard = g.listen (48, 0.9f).level; check ("the levels of the recordings against each other stay, 12 dB", std::abs (db (hard / soft) - 12.04) < 0.1, db (hard / soft));
        check ("above its last key nothing sounds", g.listen (85).level < 1.0e-6, g.listen (85).level); check ("a missing one is silent, not something else", g.listen (90).level < 1.0e-6);
        check ("memory is not asked for while playing", g.taken == 0, (double) g.taken);
        Rig f; text (dir / "none.sfz", "<region> sample=a.wav <region> sample=b.wav"); const auto why = f.load (name ("none.sfz")); std::printf ("      %s\n", why.c_str()); check ("all recordings missing: refused, by name", why.find ("a.wav, b.wav") != std::string::npos);
        text (dir / "ring.sfz", "#include \"ring.sfz\"\n<region> sample=wav/C4.wav"); const auto ring = f.load (name ("ring.sfz")); std::printf ("      %s\n", ring.substr (0, 90).c_str()); check ("a file that includes itself ends", true); text (dir / "word.sfz", "Dear reader, this is a letter."); check ("a letter is refused", ! f.load (name ("word.sfz")).empty());
        int alive = 0; unsigned q = 5; const std::string whole = "<control>default_path=wav/ #define $A 3\n<group>lokey=1 hikey=$A0 loop_mode=loop_continuous<region>sample=C4.wav loop_start=5 loop_end=900 seq_length=2 seq_position=1 key=c4\n<region> sample=C5.wav pitch_keytrack=0 off_by=2 group=2 sw_last=3";
        for (int k = 0; k < 300; ++k) { auto broken = whole; for (int m = 0; m < 6; ++m) { q = q * 1664525u + 1013904223u; broken[(q >> 8) % broken.size()] = (char) (32 + (q >> 20) % 95); } text (dir / "broken.sfz", broken); Rig& x = f; x.load (name ("broken.sfz")); x.play ({ { 0, on (20 + k % 60) } }, 512); bool sane = true; for (const float s2 : x.l) sane = sane && std::isfinite (s2) && std::abs (s2) < 10.0f; alive += sane ? 1 : 0; } check ("300 damaged files: read or refused, nothing breaks", alive == 300, alive);
    }
    {   // --- turns, switches, chokes ---
        text (dir / "turns.sfz", "<control> default_path=wav/\n<region> sample=C4.wav key=60 seq_length=2 seq_position=1\n<region> sample=C5.wav key=60 seq_length=2 seq_position=2 pitch_keycenter=60\n<group> sw_lokey=24 sw_hikey=25 key=62\n<region> sample=C4.wav sw_last=24 pitch_keycenter=62\n<region> sample=C5.wav sw_last=25 pitch_keycenter=62\n<region> sample=C4.wav key=70 pitch_keycenter=70 group=1 off_by=2\n<region> sample=C5.wav key=71 pitch_keycenter=71 group=2 loop_mode=one_shot\n"); Rig g; check ("turns, key switches and chokes", g.load (name ("turns.sfz")).empty());
        const double a = g.listen (60).hz, b = g.listen (60).hz, c = g.listen (60).hz; check ("one key takes turns between two recordings", std::abs (a - c4) < 0.1 && std::abs (b - c5) < 0.1 && std::abs (c - c4) < 0.1, b);
        const double first = g.listen (62).hz; g.listen (25); const double second = g.listen (62).hz; check ("a low key switches the recording", std::abs (first - c4) < 0.1 && std::abs (second - c5) < 0.1, second);
        g.play ({ { 0, on (70) }, { 24000, on (71) } }, 48000); const auto after = g.hear (30000, 46000); check ("a zone ends the one it chokes", std::abs (after.hz - c5) < 0.1, after.hz); g.play ({ { 0, off (71) } }, 24000); check ("one shot plays on when the key is let go", g.hear (12000, 23000).level > 0.05, g.hear (12000, 23000).level);
    }
    {   // --- loops of the file ---
        const int cycle = 480; std::vector<float> one ((size_t) cycle); for (int i = 0; i < cycle; ++i) one[(size_t) i] = (float) (0.4 * std::sin (kTau * i / cycle) + 0.2 * std::sin (kTau * 3 * i / cycle)); wav (dir / "one.wav", one); marks (dir / "one.wav", 43, 0, (uint32_t) cycle - 1);
        text (dir / "one.sfz", "<region> sample=one.wav pitch_keycenter=43"); Rig g; check ("one wave with a loop mark, as a map", g.load (name ("one.sfz")).empty()); const auto h = g.listen (43); check ("one wave as a loop: its pitch, cents", std::abs (cents (h.hz, 100.0)) < 0.01, cents (h.hz, 100.0));
        g.play ({ { 0, on (43) } }, 48000); double worst = 0.0; const double loudest = [&] { double m = 0.0; for (int i = 9000; i < 48000; ++i) m = std::max (m, (double) std::abs (g.l[(size_t) i])); return m; }(); for (int i = 9000; i < 48000; ++i) worst = std::max (worst, (double) std::abs (g.l[(size_t) i] - g.l[(size_t) (i - 480)])); check ("no seam: what comes back is the same, dB below the peak", db (worst / loudest) < -80.0, db (worst / loudest));
        wav (dir / "mark.wav", [] { auto x = tone (300.0, 1.0); for (size_t i = 24000; i < x.size(); ++i) x[i] *= 0.1f; return x; }()); marks (dir / "mark.wav", 62, 8000, 15999); Rig m; m.load (name ("mark.wav")); m.set ("looppoints", 1); m.play ({ { 0, on (62) } }, 96000); const auto root = m.fx->readout (0); m.play ({ { 0, on ((int) std::lround (root)) } }, 96000);
        const auto v = m.view(); check ("a WAV shows where its loop is", v.files.size() == 1 && v.files[0].marks && std::abs (v.files[0].loopFrom - 8000.0 / 48000) < 1.0e-6 && std::abs (v.files[0].loopTo - 16000.0 / 48000) < 1.0e-6, v.files[0].loopTo); const double late = m.hear (60000, 95000).level, early = m.hear (4000, 9000).level; check ("Loop Points: File stays inside of it, dB between late and early", std::abs (db (late / early)) < 0.1, db (late / early)); check ("without a step", steepest (m.l, 3000) < 1.2 * 0.8 * std::pow (kTau * 300.0 * 1.05 / kRate, 2.0), steepest (m.l, 3000));
        Rig o; o.load (name ("mark.wav")); o.set ("loop", 1); o.play ({ { 0, on (62) } }, 96000); check ("the dials are asked first unless the file is chosen", o.hear (60000, 95000).level < 0.01, o.hear (60000, 95000).level);
    }
    {   // --- several files find their keys; a border is pulled under a held key ---
        Rig g; const std::string three = name ("wav/C5.wav") + "\n" + name ("wav/low/C3 soft.wav") + "\n" + name ("wav/C4.wav"); check ("three files at once", g.load (three).empty() && g.view().files.size() == 3); const auto v = g.view().map.zones; for (const auto& z : v) std::printf ("      take %d  %d-%d  root %.4f\n", z.take, z.low, z.high, z.root); check ("spread over the keys by their pitch", v[1].low == 0 && v[1].high == 54 && v[2].low == 55 && v[2].high == 66 && v[0].low == 67 && v[0].high == 127, v[2].low); double worst = 0.0; for (const int k : { 40, 54, 55, 60, 66, 67, 80 }) worst = std::max (worst, std::abs (cents (g.listen (k).hz, synth::hertz (k)))); check ("every key in tune, cents", worst < 1.0, worst);
        std::vector<synth::ZoneEdit> edits { { 1, 0, 57, 0, 127, v[1].root, 0.0 } }; std::string e; auto* own = dynamic_cast<OwnWork*> (g.fx.get()); g.play ({ { 0, on (60) } }, 24000); const double before = g.hear (6000, 22000).level; own->loadData (synth::toText (edits), e); g.play ({}, 24000); check ("the key that is held sounds on while a border is pulled", std::abs (db (g.hear (100, 22000).level / before)) < 0.1, db (g.hear (100, 22000).level / before)); const auto w = g.view().map.zones; check ("and the map has the new border", w[1].high == 57, w[1].high);
        std::vector<synth::ZoneEdit> back; check ("the text says the same when it is read again", synth::fromText (synth::toText (edits), back, e) && back.size() == 1 && back[0].high == 57 && synth::toText (back) == synth::toText (edits)); check ("another text is refused", ! own->loadData ("steps 1\n", e) && ! e.empty()); check ("memory is not asked for while playing", g.taken == 0, (double) g.taken);
    }
    {   // --- a sample of what comes in ---
        Rig g; auto* take = dynamic_cast<synth::TakesSample*> (g.fx.get()); g.in.assign (48000, 0.0f); const auto t = tone (synth::hertz (57), 0.5, 0.3); std::copy (t.begin(), t.end(), g.in.begin() + 12000); check ("the sampler listens", take->listen (5.0)); g.play ({}, 48000); check ("for a second", std::abs (take->listened() - 1.0) < 0.01, take->listened()); check ("and hears it", std::abs (take->heard() - 0.3f) < 0.01f); std::vector<std::vector<float>> x; double rate = 0.0; check ("nothing is handed out while it runs", ! take->collect (x, rate)); take->stopListening(); g.in.clear(); g.play ({}, 256); check ("then the take without the silence, seconds", take->collect (x, rate) && x.size() == 1 && std::abs ((double) x[0].size() / rate - 0.534) < 0.01, x.empty() ? 0.0 : (double) x[0].size() / rate);
        std::string e; check ("written beside and renamed", file::writeWav (dir / "samples" / "take.wav", x, rate, e) && ! std::filesystem::exists (dir / "samples" / "take.wav.part")); g.load (name ("samples/take.wav")); const auto h = g.listen (69); check ("and played an octave up, cents", std::abs (cents (h.hz, 440.0)) < 1.0, cents (h.hz, 440.0)); check ("memory is not asked for while listening", g.taken == 0, (double) g.taken);
        g.in.assign (4800, 0.0f); take->listen (5.0); take->stopListening(); g.play ({}, 4800); check ("silence is no sample", ! take->collect (x, rate));
    }
    {   // --- kept in the rig, and found again ---
        Registry r; registerAll (r); std::string e; Engine a (r); a.prepare (kRate, 256); const auto id = a.addBlock ("synth.sample-keys", { 0, 0 }); check ("a rig with the map", a.setResource (id, name ("all.sfz"), e) && a.setData (id, synth::toText ({ { 0, 0, 40, 1, 127, 48.0, -3.0 } }), e)); const auto saved = toJson (a.state());
        std::string why; const auto again = rigFromJson (saved, why); Engine b (r); b.prepare (kRate, 256); b.load (*again); const auto* map = dynamic_cast<const synth::HasKeyMap*> (b.effectFor (id)); const auto v = map->mapView(); check ("opened again: files and borders", v.map.zones.size() == 4 && v.map.zones[0].high == 40 && toJson (b.state()) == saved, v.map.zones.empty() ? -1 : v.map.zones[0].high);
        a.undo(); check ("undo takes the border back", dynamic_cast<const synth::HasKeyMap*> (a.effectFor (id))->mapView().map.zones[0].high == 60 && a.state().blocks[0].data.empty()); a.redo(); check ("redo brings it again", dynamic_cast<const synth::HasKeyMap*> (a.effectFor (id))->mapView().map.zones[0].high == 40);
        std::filesystem::rename (dir / "wav", dir / "moved"); Engine c (r); c.prepare (kRate, 256); c.load (*again); check ("folder moved: not played, the rig keeps the path", ! dynamic_cast<const synth::HasKeyMap*> (c.effectFor (id))->mapView().own && toJson (c.state()) == saved); check ("and says what is missing", ! c.setResource (id, name ("all.sfz"), e) && e.find ("C4.wav") != std::string::npos);
        file::finder() = [&] (const std::string& gone) { for (const auto& f : std::filesystem::recursive_directory_iterator (dir)) if (f.path().filename() == file::toPath (gone).filename()) return file::toText (f.path()); return std::string(); };
        Engine f (r); f.prepare (kRate, 256); f.load (*again); check ("with somebody who looks for them they are found again", dynamic_cast<const synth::HasKeyMap*> (f.effectFor (id))->mapView().map.zones.size() == 4 && toJson (f.state()) == saved);
        std::filesystem::rename (dir / "all.sfz", dir / "parts" / "all.sfz"); Engine g (r); g.prepare (kRate, 256); g.load (*again); check ("the map itself too", dynamic_cast<const synth::HasKeyMap*> (g.effectFor (id))->mapView().own); file::finder() = {};
        RigState old; BlockState plain; plain.id = 3; plain.effectId = "synth.sample-keys"; old.blocks.push_back (plain); check ("a rig without work of its own is written as before", toJson (old).find ("\"data\"") == std::string::npos);
    }
    std::error_code ec; std::filesystem::remove_all (dir, ec); std::printf ("%d checks, %d failed\n", checks, bad); return bad > 0 ? 1 : 0;
}
