// What the player changes in a voice of the DX7 kind: envelope, fixed frequency, scaling of one operator are heard as written,
// a key that is held goes on, the change stays with its sound and its slot, a rig brings it back together with the bank, and the
// voice can go out as a file that plays the same. The files are made here; none comes from an original.
#include "SynthOwnWork.h"

#include "../Source/dsp/effects/synth/FmVoice.h"

using namespace own;
namespace
{
using synth::FmEdit; using synth::FmVoice;
void bytes (const std::filesystem::path& p, const std::vector<uint8_t>& d) { std::ofstream (p, std::ios::binary).write ((const char*) d.data(), (std::streamsize) d.size()); }
FmVoice sine() { FmVoice v; v.algorithm = 31; v.op[0].output = 99; for (size_t o = 1; o < 6; ++o) v.op[o].output = 0; std::snprintf (v.name, sizeof (v.name), "ONE SINE"); return v; }
// 32 voices in the packed form; the numbers of a voice are folded together as the format has it.
std::vector<uint8_t> bankOf (const std::vector<FmVoice>& all)
{
    std::vector<uint8_t> d { 0xF0, 0x43, 0, 9, 0x20, 0 };
    for (size_t n = 0; n < 32; ++n)
    {
        const auto& v = all[n % all.size()]; for (int o = 5; o >= 0; --o) { const auto& x = v.op[(size_t) o]; for (const auto r : x.rate) d.push_back (r); for (const auto l : x.level) d.push_back (l); for (const int b : { (int) x.breakPoint, (int) x.leftDepth, (int) x.rightDepth, x.leftCurve | x.rightCurve << 2, x.rateScaling | x.detune << 3, x.tremolo | x.velocity << 2, (int) x.output, x.fixed | x.coarse << 1, (int) x.fine }) d.push_back ((uint8_t) b); }
        for (const auto r : v.pitchRate) d.push_back (r); for (const auto l : v.pitchLevel) d.push_back (l); for (const int b : { (int) v.algorithm, v.feedback | v.sync << 3, (int) v.lfoSpeed, (int) v.lfoDelay, (int) v.lfoPitch, (int) v.lfoLevel, v.lfoSync | v.lfoWave << 1 | v.lfoSense << 4, (int) v.transpose }) d.push_back ((uint8_t) b); for (size_t i = 0; i < 10; ++i) d.push_back (i < std::strlen (v.name) ? (uint8_t) v.name[i] : 32);
    }
    unsigned sum = 0; for (size_t i = 6; i < d.size(); ++i) sum += d[i]; d.push_back ((uint8_t) ((128u - (sum & 127u)) & 127u)); d.push_back (0xF7); return d;
}
const synth::HasFmVoices& voices (const Played& g) { return *dynamic_cast<const synth::HasFmVoices*> (g.fx.get()); }
std::string edit (Played& g, int sound, int slot, const std::function<void (FmVoice&)>& change) { FmEdit e; e.sound = sound; e.slot = slot; e.print = synth::printOf (voices (g).voiceOf (sound, slot, false)); e.voice = voices (g).voiceOf (sound, slot, true); change (e.voice); return g.write (synth::toText (std::vector<FmEdit> { e })); }
} // namespace

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0); const auto dir = fresh ("mr-fm-voice-test"); const auto name = [&] (const char* n) { return file::toText (dir / n); };
    const auto one = sine(); bytes (dir / "one.syx", synth::toSyx (one)); std::vector<FmVoice> all; for (int i = 0; i < 32; ++i) { auto v = one; v.op[0].coarse = (uint8_t) (1 + i % 8); v.op[0].fine = (uint8_t) i; std::snprintf (v.name, sizeof (v.name), "VOICE %d", i + 1); all.push_back (v); } bytes (dir / "bank.syx", bankOf (all));
    {
        Played g ("synth.six-op"); g.set ("sound", 0.0f); check ("one voice, written as the original sends it, is read", g.load (name ("one.syx")).empty() && voices (g).voicesOfFile().size() == 1); g.play ({ { 0, on (69) } }, 24000); check ("and is the sine it says, cents", std::abs (cents (g.peak (440.0, 4000, 16384), 440.0)) < 0.2, cents (g.peak (440.0, 4000, 16384), 440.0)); g.play ({ { 0, off (69) } }, 9600);
        // The three things the audit asks for, each heard by itself.
        check ("envelope: a slower first rate", edit (g, 0, 1, [] (FmVoice& v) { v.op[0].rate[0] = 40; }).empty()); g.play ({ { 0, on (69) } }, 96000); const double early = g.level (1000, 3000), late = g.level (80000, 95000); check ("starts soft and arrives, dB between", db (late / early) > 12.0 && late > 0.02, db (late / early)); g.play ({ { 0, off (69) } }, 9600);
        edit (g, 0, 1, [] (FmVoice& v) { v.op[0].rate[0] = 99; v.op[0].rate[1] = 50; v.op[0].level[1] = 0; }); g.play ({ { 0, on (69) } }, 48000); const double fall = db (g.level (19200, 19680) / g.level (9600, 10080)) / 0.2; check ("a second rate of 50 falls by 72 dB a second, as published", std::abs (fall + 72.0) < 4.0, fall); g.play ({ { 0, off (69) } }, 9600);
        edit (g, 0, 1, [&] (FmVoice& v) { v = one; v.op[0].fixed = 1; v.op[0].coarse = 2; v.op[0].fine = 50; }); double worst = 0.0; for (const int k : { 40, 60, 90 }) { g.play ({ { 0, on (k) } }, 24000); worst = std::max (worst, std::abs (cents (g.peak (316.2, 4000, 16384), 100.0 * std::sqrt (10.0)))); g.play ({ { 0, off (k) } }, 9600); } check ("fixed: 316 Hz under every key, cents", worst < 0.5, worst);
        edit (g, 0, 1, [&] (FmVoice& v) { v = one; v.op[0].breakPoint = 39; v.op[0].rightDepth = 99; v.op[0].rightCurve = 0; }); const auto levelAt = [&] (int k) { g.play ({ { 0, on (k) } }, 24000); const double l = g.level (6000, 24000); g.play ({ { 0, off (k) } }, 9600); return l; }; const double a = levelAt (72), b = levelAt (84); check ("scaling: 22 dB less for every octave above the break point", std::abs (db (b / a) + 22.0) < 1.0, db (b / a)); check ("memory is not asked for while playing", g.taken == 0, (double) g.taken);
    }
    {   // --- a held key goes on, and nothing clicks ---
        Played g ("synth.six-op"); g.set ("sound", 0.0f); g.load (name ("one.syx")); g.play ({ { 0, on (45) } }, 24000); double top = 0.0; const auto edge = [&] { double d = 0.0; for (size_t i = 3; i < g.l.size(); ++i) d = std::max (d, (double) std::abs (g.l[i] - 3 * g.l[i - 1] + 3 * g.l[i - 2] - g.l[i - 3])); return d; }; for (int k = 0; k < 40; ++k) { edit (g, 0, 1, [&] (FmVoice& v) { v.op[0].output = (uint8_t) (80 + k % 20); v.op[0].level[2] = (uint8_t) (99 - k); v.op[0].coarse = (uint8_t) (k < 20 ? 1 : 2); }); g.play ({}, 1200); top = std::max (top, edge()); } check ("forty changes under a held key: it sounds on", g.level (0, 1200) > 2.0e-4, g.level (0, 1200)); check ("without a click, dB of the sharpest corner", db (top) < -70.0, db (top)); edit (g, 0, 1, [] (FmVoice& v) { v.algorithm = 4; }); g.play ({}, 4800); check ("another wiring under a held key", g.level (2400, 4800) > 1.0e-3 && g.reads ("Algorithm") == 5.0f, g.reads ("Algorithm"));
    }
    {   // --- the change belongs to its sound ---
        Played g ("synth.six-op"), plain ("synth.six-op"); const auto was = voices (g).voiceOf (1, 1, false); check ("the sounds of the instrument can be changed too", edit (g, 1, 1, [] (FmVoice& v) { v.op[1].output = 0; v.op[3].output = 0; v.op[5].output = 0; }).empty() && ! voices (g).voiceOf (1, 1, true).sounds (was) && voices (g).voiceOf (1, 1, false).sounds (was));
        const auto sound = [] (Played& p, int s) { p.set ("sound", (float) s); p.fx->reset(); p.play ({ { 0, on (57) } }, 12000); return p.l; }; const auto apart = [] (const std::vector<float>& x, const std::vector<float>& y) { double d = 0.0; for (size_t i = 0; i < x.size(); ++i) d = std::max (d, (double) std::abs (x[i] - y[i])); return d; }; check ("sound 1 is another one", apart (sound (g, 1), sound (plain, 1)) > 0.01); check ("sound 2 is as it was", apart (sound (g, 2), sound (plain, 2)) == 0.0, apart (sound (g, 2), sound (plain, 2))); g.write (""); check ("an empty text brings the first one back", apart (sound (g, 1), sound (plain, 1)) == 0.0);
        std::vector<FmEdit> edits { { 0, 7, 123, one }, { 3, 1, 9, was } }, back; std::string e; check ("the text says the same when it is read again", synth::fromText (synth::toText (edits), back, e) && back.size() == 2 && back[0].slot == 7 && back[0].print == 123 && back[0].voice.sounds (one) && back[1].voice.sounds (was) && std::string (back[0].voice.name) == "ONE SINE"); check ("damaged ones are put right or refused", synth::fromText ("voices 1\nvoice 0 99 1\nop 9 200 -5\nop\nall 77 x\n", back, e) && back.size() == 1 && back[0].slot == 32 && back[0].voice.op[5].rate[0] == 99 && ! synth::fromText ("steps 1", back, e));
    }
    {   // --- a bank, a slot, a change: saved and opened ---
        Twice t ("synth.six-op"); std::string e; check ("a bank of 32 in a rig", t.a.setResource (t.id, name ("bank.syx"), e)); t.set ("sound", 0); t.set ("slot", 7); const auto* has = dynamic_cast<const synth::HasFmVoices*> (t.a.effectFor (t.id)); check ("its names are there to choose from", has->voicesOfFile().size() == 32 && has->voicesOfFile()[6] == "VOICE 7   ");
        FmEdit x; x.sound = 0; x.slot = 7; x.voice = has->voiceOf (0, 7, false); x.print = synth::printOf (x.voice); x.voice.op[0].rate[3] = 45; x.voice.op[1].output = 80; x.voice.algorithm = 0; check ("one voice of it changed", t.a.setData (t.id, synth::toText (std::vector<FmEdit> { x }), e)); check ("saved and opened: the same text", t.open()); const double d = t.apart ({ 57, 64 }); check ("the same sound", d < 1.0e-6, d);
        const auto* again = dynamic_cast<const synth::HasFmVoices*> (t.b.effectFor (t.id)); check ("the slot, the bank and the change are there", t.b.state().blocks[0].values[1] == 7.0f && again->voicesOfFile().size() == 32 && again->voiceOf (0, 7, true).sounds (x.voice) && ! again->voiceOf (0, 8, true).sounds (x.voice));
        check ("another file: the change does not lie over a stranger", t.b.setResource (t.id, name ("one.syx"), e) && again->voiceOf (0, 7, true).sounds (one)); t.b.undo(); check ("undo: the bank and the change again", dynamic_cast<const synth::HasFmVoices*> (t.b.effectFor (t.id))->voiceOf (0, 7, true).sounds (x.voice)); std::filesystem::remove (dir / "bank.syx"); Engine c (registry()); c.prepare (kRate, 256); c.load (*rigFromJson (t.saved, e)); check ("the file is gone: the voice that was changed is still there", dynamic_cast<const synth::HasFmVoices*> (c.effectFor (t.id))->voiceOf (0, 7, true).sounds (x.voice));
        // Out as a file, and in again.
        bytes (dir / "mine.syx", synth::toSyx (x.voice)); Played p ("synth.six-op"); p.set ("sound", 0.0f); check ("as a file of one voice", p.load (name ("mine.syx")).empty() && voices (p).voiceOf (0, 1, false).sounds (x.voice));
    }
    return finish (dir);
}
