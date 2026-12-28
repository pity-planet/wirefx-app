#include "SignalPath.h"
#include "Compare.h"

#include <cmath>

using namespace juce;

namespace path
{
namespace
{
String level (float v) { return v < 1.0e-6f ? String ("silent") : String (roundToInt (Decibels::gainToDecibels (v, -120.0f))) + " dB"; }
String named (const mr::Registry& r, const std::string& id) { const auto* d = r.find (id); return d == nullptr ? String ("an unknown effect") : String::fromUTF8 (d->info.reference.empty() ? d->info.name.c_str() : d->info.reference.c_str()).upToFirstOccurrenceOf (";", false, false); }
const char* kLetters = "123456";
String row (int r) { return "Row " + String::charToString ((juce_wchar) kLetters[jlimit (0, 5, r)]); }
}

const char* nameOf (Point p) { static const char* n[] { "Device", "Source", "Input", "Gate", "Rig", "Output" }; return n[(int) p]; }

Finding judge (const Seen& s, const mr::RigState& rig, const mr::Registry& registry, std::array<Step, kPoints>& steps)
{
    steps = {}; const auto at = [&] (Point p) -> Step& { return steps[(size_t) p]; }; const auto passes = [&] (Point p, const String& shown) { at (p) = { Is::passes, shown }; };
    const auto ends = [&] (Point p, const String& shown, const String& says, Act act = Act::none, const String& doing = {}, int value = 0, mr::BlockId block = 0) { at (p) = { Is::ends, shown }; Finding f; f.at = p; f.found = true; f.says = says; f.act = act; f.doing = doing; f.value = value; f.block = block; return f; };
    const auto listening = [&] (Point p, const String& says) { at (p).shown = "listening"; Finding f; f.at = p; f.says = says; return f; };

    // 1. A device that calls for sound, or a DAW that does.
    if (! s.runs) return s.app ? ends (Point::device, "stopped", "No sound device is running. It was unplugged, or another program holds it", Act::chooseDevice, "Choose a device") : ends (Point::device, "stopped", "Your DAW sends no audio to this track. Press Play there, or arm the track");
    passes (Point::device, "running");

    // 2. Something else plays where the instrument should.
    if (s.comparing) return ends (Point::file, "your phrase", "You hear the phrase of the comparison, not your instrument", Act::playLive, "Play live");
    if (s.file.isNotEmpty()) return ends (Point::file, "a file", "A file plays in place of your instrument: " + s.file, Act::backToInstrument, "Back to the instrument");
    if (s.song) return ends (Point::file, "the studio", "A track of the studio plays through the rig in place of your instrument", Act::stopSong, "Stop the song");
    passes (Point::file, "instrument");

    // 3. The input. Which one it has to be is what the rows of the rig listen to.
    bool wantsInstrument = false, wantsMic = false, keys = false; int used = 0;
    for (int r = 0; r < mr::kRows; ++r)
    {
        const auto from = rig.rows[(size_t) r].source; if (from == mr::RowSource::none) continue; ++used; bool own = false;
        for (const auto& b : rig.blocks) if (b.cell.row == r && b.enabled) if (const auto* d = registry.find (b.effectId)) own = own || d->info.instrument;
        keys = keys || own; if (from == mr::RowSource::mic) wantsMic = true; else if (! own) wantsInstrument = true;
    }
    if (used == 0) return ends (Point::rig, "no input", "No row of this rig listens to an input. Click the name of a row to choose one");
    float arrives = 0.0f; for (int r = 0; r < mr::kRows; ++r) if (rig.rows[(size_t) r].source != mr::RowSource::none) arrives = jmax (arrives, s.grid[(size_t) r][0]);
    bool sounded = false; for (const auto& l : s.grid) for (const float v : l) sounded = sounded || v > kHeard;
    if (! (keys && ! wantsInstrument && ! wantsMic))
    {
        if (s.inputOff) return ends (Point::input, "off", "The input is off, so that nothing howls", Act::inputOn, "Turn it on");
        const bool instrument = wantsInstrument && s.inputs.instrument >= 0, mic = wantsMic && s.inputs.mic >= 0;
        if (! instrument && ! mic) return ends (Point::input, "none", wantsInstrument ? "No input is chosen for the instrument" : "This preset listens to a microphone, and none is chosen", Act::chooseInput, "Choose one");
        const int socket = instrument ? s.inputs.instrument : s.inputs.mic; const auto socketName = [] (int i) { return "input " + String (i + 1); };
        const bool here = (instrument && isPositiveAndBelow (s.inputs.instrument, 2) && s.sockets[(size_t) s.inputs.instrument] > kHeard) || (instrument && s.inputs.stereo && isPositiveAndBelow (s.inputs.instrument + 1, 2) && s.sockets[(size_t) s.inputs.instrument + 1] > kHeard) || (mic && isPositiveAndBelow (s.inputs.mic, 2) && s.sockets[(size_t) s.inputs.mic] > kHeard);
        if (! here)
        {
            if (socket >= s.numSockets) return ends (Point::input, "not there", "Input " + String (socket + 1) + " is chosen, and this device has only " + String (s.numSockets), Act::chooseInput, "Choose another");
            if (s.seconds < kPatience) return listening (Point::input, keys ? "Play a few notes, on the instrument or the keys" : "Play a few notes");
            const int other = 1 - jlimit (0, 1, socket); if (other < s.numSockets && s.sockets[(size_t) other] > 4.0f * kHeard) return ends (Point::input, "silent", "Nothing arrives at " + socketName (socket) + ", but something does at " + socketName (other), Act::useSocket, "Use input " + String (other + 1), other);
            return ends (Point::input, "silent", s.app ? "Nothing arrives at " + socketName (socket) + ". Check the cable, the volume knob and the gain of the interface" : "The track sends nothing. Check its input and its monitoring in your DAW", s.app ? Act::chooseInput : Act::none, s.app ? "Choose another input" : "");
        }
        const float strong = instrument ? jmax (s.sockets[(size_t) jlimit (0, 1, s.inputs.instrument)], s.inputs.stereo ? s.sockets[1] : 0.0f) : s.sockets[(size_t) jlimit (0, 1, s.inputs.mic)]; if (strong < kPlayed && s.seconds < kPatience) return listening (Point::input, "Play a few notes");
        passes (Point::input, level (strong));

        // 4. The gate in front of the rig.
        const size_t g = instrument ? 0 : 1; const auto& gate = instrument ? s.inputs.instrumentGate : s.inputs.micGate; const bool through = s.input[instrument ? 0 : 2] > kHeard || s.input[1] > kHeard;
        if (! through && gate.on && s.gateOpen[g] < 0.5f) return ends (Point::gate, "closed", "The gate stays closed: you reach " + String (roundToInt (s.gateLevel[g])) + " dB, and it opens at " + String (roundToInt (gate.thresholdDb)) + " dB", Act::gateOpen, "Open the gate", (int) g);
        if (! through) return ends (Point::gate, "nothing", "The input gain is turned down so far that nothing is left", Act::chooseInput, "Look at the input"); passes (Point::gate, gate.on ? "open" : "off");
    }
    else
    {
        // Played with keys alone: neither a cable nor the gate is in the way.
        if (! sounded) { if (s.seconds < kPatience || ! s.key) { auto f = listening (Point::input, "This preset is played with keys. Press some on your MIDI keyboard"); if (s.seconds >= kPatience) f = ends (Point::input, "no keys", "This preset is played with keys, and none arrives. Check the MIDI keyboard", Act::chooseInput, "Choose the keyboard"); return f; } }
        passes (Point::input, "keys"); passes (Point::gate, "not used");
    }

    // 5. The rig: from every row that has a signal along its blocks and splits, as far as it is heard.
    const auto alive = [&] (int r, int c) { return s.grid[(size_t) r][(size_t) c] > kHeard; };
    std::array<std::array<bool, mr::kColumns + 1>, mr::kRows> been {}; std::vector<mr::Cell> open; int lastRow = -1, lastColumn = -1; bool out = false; const bool soloed = std::any_of (rig.rows.begin(), rig.rows.end(), [] (auto& r) { return r.solo; });
    const auto visit = [&] (int r, int c) { if (c <= mr::kColumns && ! been[(size_t) r][(size_t) c] && alive (r, c)) { been[(size_t) r][(size_t) c] = true; open.push_back ({ r, c }); } };
    const auto makes = [&] (int r, int c) { for (const auto& b : rig.blocks) if (b.enabled && b.cell == mr::Cell { r, c }) if (const auto* d = registry.find (b.effectId)) return d->info.instrument; return false; };
    for (int r = 0; r < mr::kRows; ++r) if (rig.rows[(size_t) r].source != mr::RowSource::none) { visit (r, 0); for (int c = 0; c < mr::kColumns; ++c) if (makes (r, c)) visit (r, c + 1); }
    int closed = -1; Act what = Act::none;
    while (! open.empty())
    {
        const auto c = open.back(); open.pop_back(); const auto& state = rig.rows[(size_t) c.row];
        if (c.column == mr::kColumns)
        {
            const bool leads = state.sink == mr::RowSink::main || state.sink == mr::RowSink::both; if (leads && ! state.mute && (! soloed || state.solo) && state.outputDb > -60.0f) { out = true; continue; }
            if (closed < 0) { closed = c.row; what = ! leads ? Act::rowOut : state.mute ? Act::rowHeard : soloed && ! state.solo ? Act::soloOff : Act::rowOut; } continue;
        }
        if (c.column > lastColumn || lastRow < 0) { lastRow = c.row; lastColumn = c.column; } visit (c.row, c.column + 1); for (const auto& l : rig.links) if (l.boundary == c.column + 1 && l.fromRow == c.row) visit (l.toRow, c.column + 1); for (const auto& l : rig.links) if (l.boundary == c.column && l.fromRow == c.row) visit (l.toRow, c.column);
    }
    if (! out && closed >= 0)
    {
        if (what == Act::rowHeard) return ends (Point::rig, "muted", row (closed) + " is muted", what, "Hear it", closed); if (what == Act::soloOff) return ends (Point::rig, "solo elsewhere", "Another row is on solo, so " + row (closed).toLowerCase() + " is not heard", what, "End the solo", closed);
        return ends (Point::rig, "no output", row (closed) + " leads nowhere, or its level is all the way down", what, "Lead it to the output", closed);
    }
    if (! out)
    {
        if (lastRow < 0 && keys) for (const auto& b : rig.blocks) if (const auto* d = registry.find (b.effectId); b.enabled && d != nullptr && d->info.instrument) return ends (Point::rig, "no tone", "The keys arrive, and " + named (registry, b.effectId) + " stays silent", Act::showBlock, "Show it", 0, b.id);
        if (lastRow < 0) { if (s.seconds < kPatience) return listening (Point::rig, "Play a few notes"); return ends (Point::rig, "nothing", "The signal does not reach a row of the rig. Look at what the rows listen to, at their left end"); }
        const bool cut = lastColumn < mr::kColumns && rig.cuts[(size_t) lastColumn + 1][(size_t) lastRow];
        for (const auto& b : rig.blocks) if (! cut && b.cell == mr::Cell { lastRow, lastColumn })
        {
            const auto n = named (registry, b.effectId); const String id (b.effectId);
            if (registry.find (b.effectId) == nullptr) return ends (Point::rig, "behind a block", "The signal ends at an effect that this version does not have", Act::showBlock, "Show it", 0, b.id);
            if (b.levelDb <= -60.0f && (b.mix >= 1.0f || ! b.dryStays)) return ends (Point::rig, "behind a block", "The signal ends at " + n + ": its level is all the way down", Act::showBlock, "Show it", 0, b.id);
            return ends (Point::rig, "behind a block", "The signal ends behind " + n + (b.enabled && (id.contains ("gate") || id.contains ("shutter") || id.contains ("expander")) ? ": it is a gate and stays closed" : ""), Act::showBlock, "Show it", 0, b.id);
        }
        return ends (Point::rig, "a dead end", row (lastRow) + " is cut in the middle, and nothing leads on from there. Undo brings back how it was");
    }
    int on = 0; for (const auto& b : rig.blocks) on += b.enabled; passes (Point::rig, on == 0 ? String ("no effects") : String (on) + (on == 1 ? " effect" : " effects"));

    // 6. The way out.
    if (s.output > kHeard)
    {
        passes (Point::output, level (s.output)); Finding f; f.at = Point::output; f.found = true; const bool faint = s.output < 0.004f;
        f.says = (faint ? "Sound leaves the app, but only at " + level (s.output) + ". Turn up the master or the input" : String ("Sound leaves the app.")) + (faint ? "" : s.app ? " Check the volume and the cable of your headphones or speakers" : " Check the track and the output in your DAW");
        if (faint && s.masterDb < -12.0f) { f.act = Act::masterUp; f.doing = "Master to -12 dB"; } else if (s.app) { f.act = Act::chooseOutput; f.doing = "Choose the output"; } return f;
    }
    if (s.tunerMutes) return ends (Point::output, "tuner", "The tuner is on and mutes the sound", Act::tunerHeard, "Hear it while tuning");
    if (s.masterDb < -36.0f) return ends (Point::output, "master down", "The master is all the way down", Act::masterUp, "Master to -12 dB");
    if (s.seconds < kPatience) return listening (Point::output, "Play a few notes"); return ends (Point::output, "silent", "The rig plays, but nothing reaches the output. This has no known cause: play again, or open the settings", Act::chooseOutput, "Open Settings");
}

// ===========================================================================================
Seen Watch::fresh() { Seen s; s.gateOpen = { 0.0f, 0.0f }; return s; }
void Watch::start()
{
    begun_ = window_ = keptAt_ = Time::getMillisecondCounterHiRes() * 0.001; now_ = kept_ = fresh(); finding_ = {}; steps_ = {}; blocks_ = rig_.blocksPlayed(); stood_ = 0;
}

float Watch::loudest (const Seen& s) { return s.key ? 1.0f : jmax (s.sockets[0], s.sockets[1], s.input[0], s.input[2]); }

void Watch::tick()
{
    const double t = Time::getMillisecondCounterHiRes() * 0.001; auto& s = now_; const auto up = [] (float& to, float v) { to = jmax (to, v); }; const auto& app = standaloneApp();
    const auto played = rig_.blocksPlayed(); stood_ = played == blocks_ ? stood_ + 1 : 0; blocks_ = played; const bool runs = stood_ < 20;
    if (runs)
    {
        // The meters keep their last value when nothing calls for sound.
        const auto& m = rig_.meters(); for (int c = 0; c < 2; ++c) up (s.sockets[(size_t) c], rig_.socket (c)); for (size_t k = 0; k < s.input.size(); ++k) up (s.input[k], m.input[k].load());
        for (size_t r = 0; r < s.grid.size(); ++r) for (size_t c = 0; c < s.grid[r].size(); ++c) up (s.grid[r][c], m.grid[r][c].load()); up (s.output, jmax (m.output[0].load(), m.output[1].load()));
        for (int k = 0; k < 2; ++k) { up (s.gateLevel[(size_t) k], rig_.gateLevel (k == 1)); up (s.gateOpen[(size_t) k], rig_.gateOpen (k == 1)); } for (int n = 0; n < 128; ++n) s.key = s.key || rig_.keyDown (n);
    }
    // Whoever reads what is said here does not play. So the last second of playing counts, and hum that is far below it
    // does not take its place, unless nothing else has come for a while.
    if (t - window_ > 0.25 && (loudest (s) >= 0.25f * loudest (kept_) || t - keptAt_ > 15.0)) { kept_ = s; keptAt_ = t; } if (t - window_ >= 1.0) { window_ = t; now_ = fresh(); }

    // What does not depend on playing is always that of now.
    auto k = kept_; k.runs = runs; k.app = app.devices != nullptr || RigProcessor::standalone(); k.inputOff = app.inputMuted && app.inputMuted(); k.inputs = rig_.inputs(); k.numSockets = rig_.sockets(); k.seconds = t - begun_;
    k.file = rig_.recorder.playing() && rig_.recorder.throughRig() ? rig_.recorder.fileName() : String(); if (auto* studio = rig_.studioIfAny(); studio != nullptr && studio->playing()) for (const auto& track : studio->state().tracks) k.song = k.song || (track.through && ! track.mute && ! track.clips.empty()); if (const auto* b = rig_.boothIfAny()) k.comparing = b->running() && b->heard() != compare::Ear::live && ! b->own();
    const auto rig = rig_.edit ([&] (mr::Engine& e) { k.masterDb = e.globals().outputGainDb; k.tunerMutes = e.tunerOn() && e.globals().tunerMutes; return e.state(); }); finding_ = judge (k, rig, rig_.registry(), steps_);
}
} // namespace path
