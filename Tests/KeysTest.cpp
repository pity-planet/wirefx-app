// The way from a hand to the instruments: Source/plugin/Keys.* and StringEar.*, without a window and without sound.
#include "../Source/plugin/Keys.cpp"
#include "../Source/plugin/StringEar.cpp"

#include "../Source/engine/KeyZone.h"

#include <cstdio>
#include <map>
#include <set>

using namespace keys;
namespace
{
int bad = 0, total = 0;
void check (const std::string& what, bool ok, const std::string& more = {}) { ++total; if (! ok) ++bad; std::printf ("%s  %s%s%s\n", ok ? "ok  " : "FAIL", what.c_str(), more.empty() ? "" : "   ", more.c_str()); }
struct Out { long long at; Event e; };
constexpr double kRate = 48000.0;

// Runs the router in blocks and keeps what comes out, with its place in time.
struct Hand
{
    Desk desk; Router& r = desk.router; std::vector<Out> all, taken; long long now = 0; Beat beat; int block = 256; std::vector<std::pair<long long, std::array<unsigned char, 3>>> midi; std::vector<float> quiet; bool ownBeat = true; std::array<int, 128> on {}; int worst = 0, orphans = 0;
    Hand() { r.prepare (kRate); }
    void set (const std::function<void (Setup&)>& f) { desk.change (f); }
    void at (int offset, int a, int b, int c) { midi.push_back ({ now + offset, { (unsigned char) a, (unsigned char) b, (unsigned char) c } }); }
    void run (int n)
    {
        const long long end = now + n; while (now < end)
        {
            const int m = (int) std::min<long long> (block, end - now); desk.begin(); for (const auto& x : midi) if (x.first >= now && x.first < now + m) r.midi (x.second.data(), (x.second[0] & 0xf0) == 0xd0 ? 2 : 3, (int) (x.first - now));
            quiet.assign ((size_t) m, 0.0f); const float* in[] { quiet.data(), quiet.data(), quiet.data() };
            for (int p = 0; p < m;) { const int k = std::min (m - p, 128); r.run (p, k, in, 3, beat); if (beat.playing && ownBeat) beat.ppq += k * beat.bpm / 60.0 / kRate; int last = 0;
                for (int i = 0; i < r.count(); ++i) { const auto& e = r.out()[i]; if (e.offset < last || e.offset >= k) ++worst; last = e.offset; if (e.kind == Kind::on) { if (on[e.note]++ > 0) ++orphans; } else if (e.kind == Kind::off) { if (--on[e.note] < 0) ++orphans; } all.push_back ({ now + p + e.offset, e }); }
                for (int i = 0; i < r.takenCount(); ++i) taken.push_back ({ now + p + r.taken()[i].offset, r.taken()[i] }); p += k; }
            now += m;
        }
    }
    int held() const { int n = 0; for (const int x : on) n += x; return n; }
    std::vector<Out> of (Kind k) const { std::vector<Out> v; for (const auto& o : all) if (o.e.kind == k) v.push_back (o); return v; }
    std::string text() const { std::string s; for (const auto& o : all) if (o.e.kind == Kind::on) s += std::to_string (o.e.note) + " "; else if (o.e.kind == Kind::off) s += "-" + std::to_string (o.e.note) + " "; return s; }
    void forget() { all.clear(); taken.clear(); }
    bool clean() const { return worst == 0 && orphans == 0; }
};
std::string num (double v) { char b[64]; std::snprintf (b, sizeof b, "%.4g", v); return b; }

void owners()
{
    std::printf ("\nWho holds a note\n");
    { Hand h; h.desk.play (60, 0.8f, From::letters); h.at (100, 0x90, 60, 90); h.run (1000); h.desk.play (60, -1.0f, From::letters); h.run (1000); check ("a key that two inputs hold goes on when one lets go", h.held() == 1 && h.r.down (60), h.text()); h.at (0, 0x80, 60, 0); h.run (500); check ("and ends with the last one", h.held() == 0 && ! h.r.down (60) && h.clean(), h.text()); }
    { Hand h; h.desk.play (60, 0.8f, From::letters); h.desk.play (64, 0.8f, From::letters); h.at (10, 0x90, 67, 90); h.run (600); h.desk.letGo (From::letters); h.run (600); check ("focus lost: only the letters let go", h.held() == 1 && h.on[67] == 1, h.text()); h.desk.silence(); h.run (600); check ("all notes off reaches everybody", h.held() == 0 && ! h.of (Kind::allOff).empty()); h.at (0, 0x80, 67, 0); h.run (300); check ("a key that comes up afterwards does nothing", h.held() == 0 && h.clean()); }
    { Hand h; Event p; p.kind = Kind::sustain; p.value = 1.0f; h.desk.send (p, From::letters); h.at (5, 0xb0, 64, 127); h.run (600); p.value = 0.0f; h.desk.send (p, From::letters); h.run (600); const auto a = h.of (Kind::sustain); check ("two pedals: up when both are up", a.size() >= 1 && a.back().e.value >= 0.5f); h.at (0, 0xb0, 64, 0); h.run (600); check ("  then it is up", h.of (Kind::sustain).back().e.value == 0.0f); }
    { Hand h; h.set ([] (Setup& s) { s.transpose = 5; }); h.at (0, 0x90, 60, 90); h.run (300); h.set ([] (Setup& s) { s.transpose = -7; }); h.run (300); h.at (0, 0x80, 60, 0); h.run (300); check ("the transpose is moved while a key is down: the note that sounds is the one that ends", h.held() == 0 && h.text() == "65 -65 ", h.text()); h.at (0, 0x90, 2, 90); h.run (300); check ("a note below the lowest one is left out", h.held() == 0); }
    { Hand h; for (int i = 0; i < 400; ++i) h.desk.play (40 + i % 40, 0.8f, From::screen); for (int i = 0; i < 40; ++i) h.desk.play (40 + i, -1.0f, From::screen); h.run (2000); check ("a full queue: nothing hangs", h.held() == 0, std::to_string (h.held())); }
    { Hand h; h.block = 512; for (int i = 0; i < 6000; ++i) h.at (i / 4, 0xe0, i & 127, 64); for (int i = 0; i < 100; ++i) h.at (i, 0x90, i, 100); for (int i = 0; i < 100; ++i) h.at (1200 + i, 0x80, i, 0); h.run (4000); check ("a flood of the wheel: every off comes through", h.held() == 0 && h.clean(), std::to_string (h.r.lost()) + " left out"); }
}

void fromMidi()
{
    std::printf ("\nMIDI\n");
    { Hand h; h.at (100, 0x90, 60, 127); h.at (400, 0x90, 60, 0); h.at (500, 0x93, 62, 64); h.at (600, 0x83, 62, 100); h.run (1000); const auto a = h.of (Kind::on), b = h.of (Kind::off); check ("keys at their very sample, strength 0 is an off", a.size() == 2 && a[0].at == 100 && b[0].at == 400 && a[1].at == 500 && b[1].at == 600); check ("how fast it was let go is passed on", std::abs (b[1].e.value - 100.0f / 127.0f) < 1e-4f); }
    { Hand h; h.set ([] (Setup& s) { s.channel = 3; }); h.at (0, 0x90, 60, 90); h.at (5, 0x92, 62, 90); h.at (6, 0xe0, 0, 100); h.run (300); check ("one channel is heard and no other", h.on[62] == 1 && h.on[60] == 0 && h.of (Kind::bend).empty()); h.set ([] (Setup& s) { s.channel = 1; }); h.run (100); h.at (0, 0x82, 62, 0); h.run (300); check ("another channel is chosen while a key is down: it still ends", h.held() == 0); }
    { const auto hard = [] (Touch t, int v) { Hand h; h.set ([&] (Setup& s) { s.touch = t; s.strength = 64; }); h.at (0, 0x90, 60, v); h.run (200); return h.of (Kind::on)[0].e.value; }; check ("touch: light is louder, heavy softer, full stays full, fixed is the number", hard (Touch::light, 40) > hard (Touch::played, 40) && hard (Touch::heavy, 40) < hard (Touch::played, 40) && std::abs (hard (Touch::light, 127) - 1.0f) < 1e-5f && std::abs (hard (Touch::heavy, 127) - 1.0f) < 1e-5f && std::abs (hard (Touch::fixed, 3) - 64.0f / 127.0f) < 1e-5f, num (hard (Touch::light, 40)) + " " + num (hard (Touch::played, 40)) + " " + num (hard (Touch::heavy, 40))); }
    { Hand h; h.set ([] (Setup& s) { s.pedalReversed = true; }); h.at (0, 0xb0, 64, 0); h.run (100); check ("a pedal that works the other way round", h.of (Kind::sustain).size() == 1 && h.of (Kind::sustain)[0].e.value == 1.0f); }
    { Hand h; h.at (0, 0xe0, 127, 127); h.at (50, 0xe0, 0, 64); h.at (100, 0xe0, 0, 0); h.run (300); auto a = h.of (Kind::bend); check ("the wheel: two semitones, the middle is nothing", a.size() == 3 && std::abs (a[0].e.value - 2.0f) < 1e-4f && a[1].e.value == 0.0f && a[2].e.value == -2.0f); h.set ([] (Setup& s) { s.bend = 12.0f; }); h.run (10); h.forget(); h.at (0, 0xe0, 0, 0); h.run (100); check ("  its range is chosen", h.of (Kind::bend)[0].e.value == -12.0f);
      h.at (0, 0xb0, 101, 0); h.at (1, 0xb0, 100, 0); h.at (2, 0xb0, 6, 7); h.at (3, 0xb0, 38, 50); h.run (50); h.forget(); h.at (0, 0xe0, 0, 0); h.run (100); check ("  or told by the keyboard: RPN 0", std::abs (h.of (Kind::bend)[0].e.value + 7.5f) < 1e-4f, num (h.of (Kind::bend)[0].e.value)); }
    { Hand h; h.at (0, 0xb0, 74, 127); h.at (40, 0xb0, 74, 64); h.at (80, 0xb0, 1, 127); h.at (90, 0xb0, 2, 127); h.at (120, 0xd0, 127, 0); h.run (300); const auto t = h.of (Kind::timbre); check ("CC74: brightness, and 64 is as it is", t.size() == 2 && t[0].e.value == 1.0f && t[1].e.value == 0.5f && h.of (Kind::modulation).size() == 1 && h.of (Kind::breath).size() == 1 && h.of (Kind::pressure).size() == 1); }
    { Hand h; h.desk.play (72, 0.8f, From::screen); h.at (0, 0x90, 60, 90); h.at (1, 0x91, 61, 90); h.run (200); h.at (0, 0xb0, 123, 0); h.run (200); check ("CC123 ends the keys of its channel and nobody else's", h.on[60] == 0 && h.on[61] == 1 && h.on[72] == 1); h.at (0, 0xb1, 120, 0); h.desk.play (72, -1.0f, From::screen); h.run (300); check ("CC120 as well, and with nothing left everything is told to be quiet", h.held() == 0 && ! h.of (Kind::allOff).empty()); }

    std::printf ("\nMPE\n");
    {
        Hand h; h.at (0, 0xb0, 101, 0); h.at (1, 0xb0, 100, 6); h.at (2, 0xb0, 6, 15); h.run (100); check ("the keyboard asks for a zone and gets it", h.r.zoneNow() == 15, std::to_string (h.r.zoneNow())); h.forget();
        h.at (0, 0xe1, 0, 96); h.at (1, 0x91, 60, 100); h.at (2, 0x92, 64, 100); h.at (100, 0xe1, 0, 80); h.at (110, 0xd2, 127, 0); h.at (120, 0xb2, 74, 100); h.at (130, 0xe0, 127, 127); h.run (400); const auto b = h.of (Kind::keyBend), p = h.of (Kind::keyPressure), t = h.of (Kind::keyTimbre);
        check ("a key bends by itself, from its first sample on, and the one beside it stays", b.size() == 2 && b[0].e.note == 60 && std::abs (b[0].e.value - 24.0f) < 0.01f && b[0].at == h.of (Kind::on)[0].at && std::abs (b[1].e.value - 12.0f) < 0.01f, std::to_string (b.size()));
        check ("pressure and CC74 of one key", p.size() == 1 && p[0].e.note == 64 && t.size() == 1 && t[0].e.note == 64); check ("the wheel of the first channel is for all", h.of (Kind::bend).size() == 1 && std::abs (h.of (Kind::bend)[0].e.value - 2.0f) < 1e-3f);
        h.at (0, 0xb3, 101, 0); h.at (1, 0xb3, 100, 0); h.at (2, 0xb3, 6, 24); h.at (10, 0xe2, 0, 0); h.run (100); check ("the range told on one of them holds for all of them", std::abs (h.of (Kind::keyBend).back().e.value + 24.0f) < 1e-3f, num (h.of (Kind::keyBend).back().e.value));
        h.at (0, 0x81, 60, 0); h.at (1, 0x82, 64, 0); h.run (100); check ("and they end", h.held() == 0 && h.clean());
        h.forget(); h.at (0, 0x91, 60, 90); h.at (4, 0x92, 60, 90); h.at (50, 0x81, 60, 0); h.run (100); check ("two fingers on one note: it ends with the second", h.on[60] == 1); h.at (0, 0xb0, 123, 0); h.run (100); check ("  all notes off on the first channel clears the zone", h.held() == 0);
        h.at (0, 0xb0, 101, 0); h.at (1, 0xb0, 100, 6); h.at (2, 0xb0, 6, 0); h.run (50); check ("the zone is taken back", h.r.zoneNow() == 0);
    }
    { Hand h; h.set ([] (Setup& s) { s.zone = Zone::both; s.members = 15; }); h.run (10); check ("two zones of seven", h.r.zoneNow() == 7 + 16 * 7); h.at (0, 0x9e, 50, 90); h.at (1, 0xee, 0, 0); h.at (2, 0x91, 60, 90); h.at (3, 0xef, 0, 0); h.run (50); check ("the upper one counts down from channel 15", h.of (Kind::keyBend).size() == 1 && h.of (Kind::keyBend)[0].e.note == 50 && h.of (Kind::bend).size() == 1); }
}

void made()
{
    std::printf ("\nHold, arpeggio, steps\n"); const double beat = 60.0 / 120.0 * kRate;
    { Hand h; h.set ([] (Setup& s) { s.hold = true; }); h.desk.play (60, 0.8f, From::letters); h.desk.play (64, 0.8f, From::letters); h.run (500); h.desk.play (60, -1, From::letters); h.desk.play (64, -1, From::letters); h.run (500); check ("held keys stay", h.held() == 2); h.desk.play (67, 0.8f, From::letters); h.run (500); check ("  until something else is struck", h.held() == 1 && h.on[67] == 1, h.text()); h.desk.play (67, -1, From::letters); h.run (100); h.desk.perform (Command::hold); h.run (100); check ("  or the pedal is pressed again", h.held() == 0 && h.clean()); }
    {
        Hand h; h.set ([] (Setup& s) { s.play = Play::arpeggio; s.rate = 5; s.gate = 0.5f; }); h.run (1000); h.at (77, 0x90, 60, 100); h.at (77, 0x90, 67, 100); h.at (77, 0x90, 64, 100); h.run ((int) (beat * 2)); const auto a = h.of (Kind::on), b = h.of (Kind::off);
        bool even = a.size() == 8; double worst = 0; for (size_t i = 1; i < a.size(); ++i) worst = std::max (worst, std::abs ((double) (a[i].at - a[0].at) - (double) i * beat / 4)); check ("nothing else runs: it begins with the key, then in sixteenths", even && a[0].at == 1077 && worst <= 1.0, std::to_string (a.size()) + " notes, off by " + num (worst) + " samples"); check ("  from low to high", h.text().rfind ("60 -60 64 -64 67 -67 60", 0) == 0, h.text().substr (0, 40)); check ("  half as long as the step", std::abs ((double) (b[0].at - a[0].at) - beat / 8) <= 1.0);
        h.at (0, 0x80, 60, 0); h.at (0, 0x80, 64, 0); h.at (0, 0x80, 67, 0); h.run ((int) beat); check ("  it ends with the keys", h.held() == 0 && h.clean()); check ("  the take can have the three keys", [&] { int n = 0; for (const auto& t : h.taken) n += t.e.kind == Kind::on; return n; }() == 3);
    }
    {
        Hand h; h.beat.heard = true; h.beat.ppq = 7.03; h.set ([] (Setup& s) { s.play = Play::arpeggio; s.rate = 5; }); h.run (10); h.at (0, 0x90, 60, 100); h.run ((int) beat); const auto a = h.of (Kind::on); const auto ppq = [&] (long long at) { return 7.03 + (double) at / beat; };
        check ("beside the drums: a key that is a little late sounds at once, and then on the beat", a.size() == 5 && a[0].at == 10 && std::abs (ppq (a[1].at) - 7.25) < 1e-3 && std::abs (ppq (a[2].at) - 7.5) < 1e-3, a.size() > 1 ? num (ppq (a[1].at)) : "");
        Hand g; g.beat.heard = true; g.beat.ppq = 7.2; g.set ([] (Setup& s) { s.play = Play::arpeggio; s.rate = 5; }); g.at (0, 0x90, 60, 100); g.run ((int) beat); check ("  one that is a little early waits for it", std::abs (7.2 + (double) g.of (Kind::on)[0].at / beat - 7.25) < 1e-3);
    }
    {
        // Swing, tempo, a jump of the beat.
        Hand h; h.beat.heard = true; h.set ([] (Setup& s) { s.play = Play::arpeggio; s.rate = 3; s.swing = 2.0f / 3.0f; }); h.at (0, 0x90, 60, 100); h.run ((int) (beat * 2)); const auto a = h.of (Kind::on); check ("swing: long, short", a.size() == 4 && std::abs ((double) (a[1].at - a[0].at) / beat - 2.0 / 3.0) < 1e-3 && std::abs ((double) (a[2].at - a[1].at) / beat - 1.0 / 3.0) < 1e-3);
        h.beat.ppq = 0.5 * std::floor (h.beat.ppq * 2.0) - 64.0; h.forget(); h.run ((int) beat); check ("the beat jumps far back: it goes on there", h.of (Kind::on).size() >= 1 && h.of (Kind::on).size() <= 3 && h.held() <= 1 && h.clean(), std::to_string (h.of (Kind::on).size()));
        int many = 0; for (int i = 0; i < 200; ++i) { h.beat.ppq += (i % 2 ? 1 : -1) * 1.0e-3; h.forget(); h.run (128); many += (int) h.of (Kind::on).size(); } check ("a beat that trembles strikes nothing twice", many <= (int) std::ceil (200 * 128 / beat * 2.0) + 1, std::to_string (many) + " in " + num (200 * 128 / beat) + " beats");
    }
    {
        Hand h; h.beat.heard = true; h.set ([] (Setup& s) { s.play = Play::arpeggio; s.hold = true; }); h.at (0, 0x90, 60, 100); h.at (99, 0x80, 60, 0); h.run ((int) beat); h.beat.playing = false; h.run (2000); check ("the DAW stops: silence", h.held() == 0); h.forget(); h.run ((int) beat); check ("  and it stays silent", h.of (Kind::on).empty()); h.at (0, 0x90, 62, 100); h.run ((int) beat); check ("  a key plays all the same", h.of (Kind::on).size() >= 3); h.beat.playing = true; h.beat.ppq = 100.0; h.forget(); h.run ((int) beat); check ("  and falls into the beat when it goes on", h.of (Kind::on).size() == 4 && h.clean(), std::to_string (h.of (Kind::on).size()));
    }
    for (const auto& [way, want] : { std::pair (Way::down, std::string ("79 76 72 67 64 60 ")), { Way::upDown, "60 64 67 72 76 79 76 72 67 64 60 " }, { Way::played, "64 60 67 76 72 79 " } })
    {
        Hand h; h.set ([w = way] (Setup& s) { s.play = Play::arpeggio; s.way = w; s.octaves = 2; }); for (const int n : { 64, 60, 67 }) h.desk.play (n, 0.8f, From::screen); h.run (1); h.forget(); h.desk.silence(); h.run (300); h.forget(); for (const int n : { 64, 60, 67 }) h.desk.play (n, 0.8f, From::screen); h.run ((int) (3 * beat)); std::string s; for (const auto& o : h.of (Kind::on)) s += std::to_string (o.e.note) + " ";
        // The first key is struck before the others are down.
        check (std::string ("way: ") + (way == Way::down ? "down" : way == Way::upDown ? "up and down" : "as played"), s.find (want.substr (3)) != std::string::npos, s);
    }
    { Hand h; h.set ([] (Setup& s) { s.play = Play::arpeggio; s.way = Way::chord; s.gate = 1.0f; }); for (const int n : { 60, 64, 67 }) h.at (0, 0x90, n, 100); h.run ((int) beat); check ("chord: all at once", h.of (Kind::on).size() >= 10 && h.held() == 3 && h.clean(), std::to_string (h.of (Kind::on).size())); }
    {
        Hand h; h.set ([] (Setup& s) { s.play = Play::arpeggio; }); h.at (0, 0xb0, 64, 127); h.at (1, 0x90, 60, 100); h.at (50, 0x80, 60, 0); h.run ((int) beat); check ("the pedal keeps the keys of the arpeggio and does not blur it", h.of (Kind::on).size() == 4 && h.of (Kind::sustain).empty()); h.at (0, 0xb0, 64, 0); h.run ((int) beat); h.forget(); h.run ((int) beat); check ("  and lets them go", h.of (Kind::on).empty() && h.held() == 0);
        h.at (0, 0x90, 60, 100); h.run (100); h.desk.perform (Command::arpeggio); h.run (500); check ("the arpeggio is switched off under the hand: the key itself sounds", h.held() == 1 && h.on[60] == 1); h.desk.perform (Command::arpeggio); h.run (100); h.at (0, 0x80, 60, 0); h.run (500); check ("  and on again, and nothing hangs", h.held() == 0 && h.clean());
    }
    {
        // Steps, started by foot without any key.
        Hand h; h.set ([] (Setup& s) { s.count = 4; s.rate = 5; s.root = 40; s.step[0] = { true, false, 0, 0.8f }; s.step[1] = { true, true, 12, 0.4f }; s.step[2] = { true, false, 7, 0.8f }; s.step[3] = { false, false, 0, 0.8f }; }); h.run (100); check ("steps rest until they are asked for", h.all.empty()); h.desk.perform (Command::steps); h.run ((int) (beat * 2)); const auto s = h.text(); check ("a pedal starts them; a tied one runs into the next, a rest is a rest", s.rfind ("40 -40 52 47 -52 -47 40 -40", 0) == 0, s); check ("  the softer step is softer", h.of (Kind::on)[1].e.value < 0.5f * h.of (Kind::on)[0].e.value + 0.01f);
        h.forget(); h.at (0, 0x90, 45, 102); h.at (200, 0x80, 45, 0); h.run ((int) (beat * 2)); check ("  a key moves them", h.text().find ("45 -45 57 52 -57 -52") != std::string::npos, h.text()); h.desk.perform (Command::steps); h.run (100); h.forget(); h.run ((int) beat); check ("  the pedal stops them, and the pattern is still chosen", h.held() == 0 && h.of (Kind::on).empty() && h.desk.setup().play == Play::steps && h.clean());
        Hand g; g.beat.heard = true; g.beat.ppq = 4.5; g.set ([] (Setup& x) { x.count = 16; for (int i = 0; i < 16; ++i) x.step[(size_t) i].note = i; x.root = 40; }); g.desk.perform (Command::steps); g.run ((int) (beat / 2)); check ("beside the drums the pattern stands on the bar: the third sixteenth of the bar plays step 3", g.of (Kind::on)[0].e.note == 42, g.text());
    }
    { Hand h; h.set ([] (Setup& s) { s.play = Play::steps; s.count = 2; s.step[0] = { true, true, 0, 0.8f }; s.step[1] = { true, true, 0, 0.8f }; }); h.at (0, 0x90, 60, 100); h.run ((int) beat); check ("tied to the same note it is one long note", h.of (Kind::on).size() == 1 && h.held() == 1, h.text()); h.at (0, 0x80, 60, 0); h.run (500); check ("  that ends", h.held() == 0); }
    { Hand h; h.beat.heard = true; h.beat.bpm = 300; h.set ([] (Setup& s) { s.play = Play::arpeggio; s.rate = 7; s.way = Way::random; s.octaves = 4; s.gate = 1.0f; }); uint32_t d = 7; for (int i = 0; i < 3000; ++i) { d = d * 1664525u + 1013904223u; const int n = 40 + (int) ((d >> 9) % 30); h.desk.play (n, (d >> 20) % 3 == 0 ? -1.0f : 0.8f, (d >> 24) % 2 ? From::screen : From::letters); if ((d >> 11) % 40 == 0) h.desk.perform ((Command) ((d >> 17) % 4)); if ((d >> 7) % 90 == 0) h.beat.ppq += 3.3; if ((d >> 5) % 70 == 0) h.beat.playing = ! h.beat.playing; h.run (97); } h.desk.silence(); h.run (2000); check ("wild playing: every note has one on and one off", h.held() == 0 && h.clean(), std::to_string (h.orphans) + " without a partner, " + std::to_string (h.all.size()) + " events"); }
    { const auto notes = [] (int block) { Hand h; h.block = block; h.beat.heard = true; h.set ([] (Setup& s) { s.play = Play::arpeggio; s.swing = 0.6f; s.gate = 0.7f; }); h.at (333, 0x90, 60, 100); h.at (4000, 0x90, 64, 100); h.at (30000, 0x80, 60, 0); h.run (48000); std::vector<std::pair<long long, int>> v; for (const auto& o : h.all) v.push_back ({ o.at, (int) o.e.note * 2 + (o.e.kind == Kind::on) }); return v; }; const auto a = notes (32), b = notes (480); bool same = a.size() == b.size(); for (size_t i = 0; same && i < a.size(); ++i) same = std::abs (a[i].first - b[i].first) <= 1 && a[i].second == b[i].second; check ("the same in small and large blocks", same, std::to_string (a.size()) + " " + std::to_string (b.size())); }
}

void settings()
{
    std::printf ("\nSettings\n");
    Setup s; s.channel = 4; s.transpose = -12; s.touch = Touch::heavy; s.pedalReversed = true; s.bend = 7.5f; s.zone = Zone::upper; s.members = 5; s.base = 48; s.strength = 77; s.byPlace = false; s.play = Play::steps; s.hold = true; s.rate = 2; s.gate = 0.35f; s.swing = 0.62f; s.way = Way::played; s.octaves = 3; s.count = 7; s.root = 33; s.takeKeys = true; s.string = true; s.stringRange = 1; s.stringShift = 12; s.stringBend = false; s.sure = 0.8f; for (int i = 0; i < kSteps; ++i) s.step[(size_t) i] = { i % 3 != 0, i % 4 == 0, i - 8, 0.05f + 0.05f * (float) i };
    check ("kept and read again", fromText (toText (s)) == s, toText (s).substr (0, 60)); auto r = s; r.run = true; check ("nothing starts by itself when a project is opened", ! fromText (toText (r)).run); check ("nothing at all is how it comes", fromText ("") == Setup {} && fromText ("nonsense =5 gate= x=y step=1,2") == Setup {}); const auto broken = fromText ("gate=nan rate=99 count=-3 bend=1e9 zone=77 step=1,0,900,9/x"); check ("broken numbers are put back into their range", broken.rate == kRates - 1 && broken.count == 1 && broken.bend == 48.0f && broken.zone == Zone::both && broken.step[0].note == 36 && broken.gate == 0.5f);
    Desk d; d.change ([] (Setup& x) { x.gate = 0.6f; }); d.change ([] (Setup& x) { x.gate = 0.7f; }, Desk::Step::join); d.change ([] (Setup& x) { x.gate = 0.8f; }, Desk::Step::join); d.change ([] (Setup& x) { x.octaves = 2; }); check ("undo takes back one step", d.undo() && d.setup().octaves == 1 && d.setup().gate == 0.8f); check ("  a slider that was moved is one step", d.undo() && d.setup().gate == 0.5f && ! d.undo()); check ("  and again", d.redo() && d.setup().gate == 0.8f && d.redo() && d.setup().octaves == 2 && ! d.redo());
}

void layers()
{
    std::printf ("\nWhich instrument plays which keys\n");
    mr::KeyFilter f; f.set ({ 48, 59, 12, 0 }); std::array<Event, 128> out; const auto ev = [] (Kind k, int n, float v = 0.8f, int c = 0) { Event e; e.kind = k; e.note = (unsigned char) n; e.value = v; e.channel = (unsigned char) c; return e; };
    { const Event in[] { ev (Kind::on, 47), ev (Kind::on, 48), ev (Kind::on, 60), ev (Kind::bend, 0, 1.0f), ev (Kind::keyBend, 48, 0.5f), ev (Kind::keyBend, 60, 0.5f) }; const int n = f.take (in, 6, 0, 64, out.data(), 128); check ("only the keys of its range, moved, and the wheels", n == 3 && out[0].note == 60 && out[1].kind == Kind::bend && out[2].kind == Kind::keyBend && out[2].note == 60, std::to_string (n)); }
    { f.set ({ 0, 40, 0, 0 }); const Event in[] { ev (Kind::off, 48), ev (Kind::off, 47), ev (Kind::on, 48) }; const int n = f.take (in, 3, 0, 64, out.data(), 128); check ("the range is moved while a key is down: it still ends, and where it began", n == 1 && out[0].kind == Kind::off && out[0].note == 60); }
    { f.set ({ 0, 127, 0, 5 }); const Event in[] { ev (Kind::on, 50, 0.8f, 0), ev (Kind::on, 51, 0.8f, 4) }; const int n = f.take (in, 2, 0, 64, out.data(), 128); check ("one channel", n == 1 && out[0].note == 51); const int left = f.letGo (out.data(), 128); check ("it can let go of all it holds", left == 2 && out[0].kind == Kind::sustain && out[1].kind == Kind::off && out[1].note == 51); }
    { f.set ({}); std::vector<Event> in; for (int i = 0; i < 300; ++i) in.push_back (ev (Kind::bend, 0, (float) i)); for (int i = 0; i < 100; ++i) in.push_back (ev (Kind::on, i)); for (int i = 0; i < 100; ++i) in.push_back (ev (Kind::off, i)); int n = f.take (in.data(), (int) in.size(), 0, 64, out.data(), 128), on = 0; const auto sum = [&] (int k) { for (int i = 0; i < k; ++i) on += out[(size_t) i].kind == Kind::on ? 1 : out[(size_t) i].kind == Kind::off ? -1 : 0; }; sum (n); for (int i = 0; i < 4; ++i) sum (f.take (nullptr, 0, 0, 64, out.data(), 128)); check ("too much at once: what was struck is let go of, if need be a moment later", on == 0, std::to_string (on)); }
}
}

int main() { owners(); fromMidi(); made(); settings(); layers(); std::printf ("\n%d checks, %d failed\n", total, bad); return bad ? 1 : 0; }
