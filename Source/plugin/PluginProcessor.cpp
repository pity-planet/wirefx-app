#include "PluginProcessor.h"
#include "Compare.h"
#include "Loudness.h"
#include "Lost.h"
#include "Light.h"
#include "PluginEditor.h"
#include "Comfort.h"
#include "SafeFile.h"
#include "SetList.h"
#include "device/Views.h"
#include "../engine/EngineDsp.h"
#include "../dsp/effects/amp/Model.h"

using namespace juce;

StandaloneApp& standaloneApp() { static StandaloneApp app; return app; }

// Beside "Set list pedals.json". Not made and no folder made for it until there is a pedal.
static File pedalFile() { return (setlist::testFolder != File() ? setlist::testFolder : brand::documents()).getChildFile ("Pedals.json"); }
static std::atomic<int> pedalsWritten { 0 };          // by any window of this program: the others read them again
// A pedal can have many jobs, but it leads to one scene and to one side of the preset: the new one takes the place of the old one.
static void give (std::vector<mr::Binding>& all, const mr::Binding& b)
{
    using T = mr::Binding::Target; for (auto& o : all) if (mr::sameJob (o, b)) { o = b; return; }
    if (b.target == T::scene || b.target == T::preset) std::erase_if (all, [&] (const mr::Binding& o) { return o.target == b.target && o.source == b.source && o.sourceIndex == b.sourceIndex && o.midiChannel == b.midiChannel; });
    all.push_back (b);
}

RigProcessor::RigProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      engine_ (shared_->registry)
{
    if (standalone()) engine_.useCores (-1);        // in a DAW the host spreads its tracks over the cores: there it is the player's choice
    lost::listen();
    for (size_t i = 0; i < macros_.size(); ++i)
    {
        const auto n = String (i + 1);
        addParameter (macros_[i] = new AudioParameterFloat (ParameterID { "macro" + n, 1 }, "Macro " + n, NormalisableRange<float> (0.0f, 1.0f), 0.0f));   // without steps
    }
    engine_.onKeys ([this] (int c) { if (isPositiveAndBelow (c, (int) keys::Command::count)) keys.perform ((keys::Command) c); });
    engine_.onPreset ([this] (int way) { if (auto* songs = songsHeard_.load(); songs != nullptr && songs->takes (hearing_)) return; pressedSteps_ += way == 1 ? 1 : -1; });      // a pedal of the set list has been heard there already
    readPedals();
    if (standalone()) keyboards_ = std::make_unique<MidiDeviceListConnection> (MidiDeviceListConnection::make ([this, before = MidiInput::getAvailableDevices().size()]() mutable { const int now = MidiInput::getAvailableDevices().size(); if (now < before) keys.letGo (keys::From::midi); before = now; }));
    if (! standalone()) { choice_.stereo = true; choice_.kind = mr::SourceKind::line; }
    engine_.keepTempoWhile ([this] { const auto* t = heard_.load(); return t != nullptr && t->playing() && ! followsDaw_.load(); });
    { auto g = engine_.globals(); g.takeover = standalone(); engine_.setGlobals (g); }      // what a DAW has recorded of a knob has to be followed at once
    engine_.levelWith ([this] (const mr::RigState& s, std::array<float, mr::kNumScenes>& all, std::array<float, mr::kNumScenes>& keys) { all = wantedLevels (s); keys = wantedKeys (s); });      // before its first note is heard
    engine_.load (starter (standalone() ? 1 : 0)); // a DAW track starts clean
    startTimer (40);
}

RigProcessor::~RigProcessor() { stopTimer(); }

bool RigProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannels(), out = l.getMainOutputChannels();
    return (in == 1 || in == 2) && (out == 2 || (out == 1 && in == 1));
}

void RigProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const ScopedLock lock (control_);
    maxBlock_ = jmax (32, samplesPerBlock);
    spare_.assign ((size_t) maxBlock_, 0.0f);
    const bool drumming = engine_.drums().status().running; engine_.prepare (sampleRate, maxBlock_); if (drumming) engine_.drums().start();      // the audio device was away for a moment
    inputs_.prepare (sampleRate, maxBlock_); keys.router.prepare (sampleRate);
    recorder.prepare (sampleRate, maxBlock_); for (auto& r : taps_) r.assign ((size_t) jmax (1, maxBlock_), 0.0f); if (studio_ != nullptr) studio_->prepare (sampleRate);
    if (booth_ != nullptr) booth_->prepare (sampleRate);
    chime_.prepare (sampleRate);
    deviceInputs_ = getMainBusNumInputChannels();
    wiredFor_ = -1;
    applyInputs();
    setLatencySamples (engine_.latencySamples());
}

void RigProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    const ScopedNoDenormals noDenormals;
    // While a DAW writes a file nobody waits for the clock: what is automated is read with every block. Otherwise timerCallback() does it.
    if (isNonRealtime()) { const ScopedLock lock (control_); readMacros(); }
    if (auto* songs = songsHeard_.load()) for (const auto meta : midi) songs->midi (meta.data, meta.numBytes);

    for (const auto meta : midi)
        if (meta.numBytes == 3 && (meta.data[0] & 0xf0) == 0xb0)
        {
            const auto w = midiFifo_.write (1);
            if (w.blockSize1 > 0) midi_[(size_t) w.startIndex1] = { meta.data[0], meta.data[1], meta.data[2] };
        }
    keys.begin(); for (const auto meta : midi) keys.router.midi (meta.data, meta.numBytes, jlimit (0, jmax (0, buffer.getNumSamples() - 1), meta.samplePosition));
    midi.clear();

    mr::AudioIO io; io.unhurried = isNonRealtime();
    io.useHostTempo = followHost_ && ! standalone();
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
        {
            io.host.bpm = pos->getBpm().orFallback (120.0);
            io.host.ppq = pos->getPpqPosition().orFallback (0.0);
            io.host.playing = pos->getIsPlaying();
            if (! pos->getBpm().hasValue()) io.useHostTempo = false;
        }
        else io.useHostTempo = false;
    else io.useHostTempo = false;

    double tempoNow = io.useHostTempo && io.host.bpm >= 1.0 && io.host.bpm <= 1000.0 ? io.host.bpm : 0.0;   // outside of that the engine takes its own
    ++blocksPlayed_;

    const int total = buffer.getNumSamples();
    const int ins = jmin (getMainBusNumInputChannels(), buffer.getNumChannels());
    const int outs = jmin (getMainBusNumOutputChannels(), buffer.getNumChannels());
    if (outs < 1) { hostTempo_ = tempoNow; return; }
    const bool followsDaw = io.useHostTempo; followsDaw_ = followsDaw;
    for (int c = 0; c < jmin (ins, 2); ++c) { auto& s = sockets_[(size_t) c]; s.store (jmax (buffer.getMagnitude (c, 0, total), s.load() * (float) std::exp (-total / (0.2 * getSampleRate())))); }
    auto* const booth = isNonRealtime() ? nullptr : boothHeard_.load();      // a DAW that writes a file gets the rig, never a comparison
    recorder.processInput (buffer, ins, playerInputs_);   // a voice goes on while a guitar file plays
    const double ppqPerSample = io.host.bpm / 60.0 / getSampleRate();

    for (int at = 0; at < total;)
    {
        auto* studio = heard_.load(); int n = jmin (total - at, maxBlock_, inputs_.maxBlock(), Tracks::kMost); if (studio != nullptr) n = studio->begin (n, false);      // the song goes first: a block ends where its time jumps
        // One clock: while the song runs, the effects, the drums and the loops count with it.
        if (mr::Transport song; studio != nullptr && ! followsDaw && studio->clock (song)) { io.host = song; io.useHostTempo = true; tempoNow = song.bpm; } else if (! followsDaw) io.useHostTempo = false;
        const float* device[2] { ins > 0 ? buffer.getReadPointer (0, at) : nullptr, ins > 1 ? buffer.getReadPointer (1, at) : nullptr };
        io.inputs = inputs_.process (device, ins, n);
        io.numInputs = mr::kNumInputs;
        float* out[2] { buffer.getWritePointer (0, at), outs > 1 ? buffer.getWritePointer (1, at) : spare_.data() };
        io.outputs = out;
        io.numOutputs = 2;
        io.numSamples = n;
        // The studio: what it sends goes into the rig in place of the instrument, and each source can be recorded by itself.
        float* const only[3][2] { { taps_[0].data(), taps_[1].data() }, { taps_[2].data(), taps_[3].data() }, { taps_[4].data(), taps_[5].data() } }; const float* const* plain = io.inputs; std::array<const float*, mr::kNumInputs> sent {};
        recorder.processDry (plain, n); if (studio != nullptr) { io.rig = only[0]; io.drums = only[1]; io.loops = only[2]; io.heard = monitor.load() ? 1.0f : 0.0f; const auto* s = studio->send(); const auto* voice = studio->sendMic(); if (s != nullptr || voice != nullptr) { for (int k = 0; k < mr::kNumInputs; ++k) sent[(size_t) k] = k < 2 && s != nullptr ? s[k] : k == 2 && voice != nullptr ? voice : io.inputs[k]; io.inputs = sent.data(); } }
        keys.router.run (at, n, io.inputs, io.numInputs, beatFor (io)); io.notes = keys.router.out(); io.numNotes = keys.router.count();
        if (studio != nullptr) studio->notes (io.notes, io.numNotes, io.notes, io.numNotes, keys.router.keepsKeys() ? keys.router.taken() : nullptr, keys.router.takenCount());
        if (booth != nullptr) booth->before (io.inputs, io.notes, io.numNotes, n);
        engine_.process (io);
        if (booth != nullptr) booth->after (out, n);
        if (outs == 1) for (int i = 0; i < n; ++i) out[0][i] = 0.5f * (out[0][i] + out[1][i]);
        if (studio != nullptr) { if (outs == 1) out[1] = spare_.data(); const float* const mic[2] { plain[2], plain[2] }; const Tracks::Sides all[] { only[0], plain, only[1], only[2], mic }; studio->end (out, outs, all, n); }
        if (io.host.playing) io.host.ppq += n * ppqPerSample;
        at += n;
    }
    recorder.processOutput (buffer, outs); hostTempo_ = tempoNow;
    chime_.add (buffer, outs, total);
}

// As loud as the master lets everything be, and never more than it is by itself.
void RigProcessor::chime() { chime_.ring (Decibels::decibelsToGain (jmin (0.0f, edit ([] (mr::Engine& e) { return e.globals().outputGainDb; })))); }

// The one clock: the song or the DAW while it sets the time, else the rig's own beat, which drums and loops may follow.
keys::Beat RigProcessor::beatFor (const mr::AudioIO& io) const noexcept
{
    keys::Beat b; if (io.useHostTempo) { b.ppq = io.host.ppq; b.bpm = io.host.bpm; b.playing = b.heard = io.host.playing; return b; }
    const auto t = engine_.clock (b.heard); b.ppq = t.ppq; b.bpm = t.bpm; return b;
}

bool RigProcessor::keepSession (const File& folder, String& error)
{
    const auto fresh = folder.getSiblingFile (folder.getFileName() + " (new)"), old = folder.getSiblingFile (folder.getFileName() + " (old)"); fresh.deleteRecursively(); if (fresh.createDirectory().failed()) { error = "Cannot create the folder"; return false; }
    MemoryBlock state, back; getStateInformation (state); const auto dat = fresh.getChildFile ("rig and drums.dat"); bool ok = dat.replaceWithData (state.getData(), state.getSize()) && dat.loadFileAsData (back) && back == state; std::string why;
    for (int i = 0; ok && i < mr::Looper::kTracks; ++i) if (edit ([i] (mr::Engine& e) { return e.looper().status (i).length; }) > 0) ok = engine_.looper().saveTrack (i, fresh.getChildFile ("loop " + String (i + 1) + ".wav").getFullPathName().toStdString(), why);      // on its own thread's side of the looper: no lock while it writes
    if (! ok) { fresh.deleteRecursively(); error = why.empty() ? String ("The disk does not take the session") : String::fromUTF8 (why.c_str()); return false; }
    old.deleteRecursively(); if (folder.exists() && ! folder.moveFileTo (old)) { fresh.deleteRecursively(); error = "The old session is in use"; return false; } if (! fresh.moveFileTo (folder)) { old.moveFileTo (folder); error = "The session could not be put in place"; return false; } old.deleteRecursively(); return true;
}
bool RigProcessor::bringSession (const File& folder, String& error)
{
    MemoryBlock state; if (! folder.getChildFile ("rig and drums.dat").loadFileAsData (state) || state.isEmpty()) { error = "There is no session in this folder"; return false; } setStateInformation (state.getData(), (int) state.getSize()); std::string why; StringArray lost;
    for (int i = 0; i < mr::Looper::kTracks; ++i)
    {
        const auto f = folder.getChildFile ("loop " + String (i + 1) + ".wav"); if (f.existsAsFile()) { if (! engine_.looper().loadTrack (i, f.getFullPathName().toStdString(), why)) lost.add (String (i + 1)); } else edit ([i] (mr::Engine& e) { if (e.looper().status (i).length > 0) e.looper().perform (mr::Looper::Action::clear, i); });
    }
    if (! lost.isEmpty()) error = "Loop " + lost.joinIntoString (", ") + " could not be read"; return lost.isEmpty();
}

Tracks& RigProcessor::studio()
{
    if (studio_ == nullptr) { Tracks::makeInstrument = [reg = &registry()] (const String& id) -> std::unique_ptr<mr::Effect> { const auto* d = reg->find (id.toStdString()); return d != nullptr && d->info.instrument ? d->create() : nullptr; }; studio_ = std::make_unique<Tracks>(); if (getSampleRate() > 0.0) studio_->prepare (getSampleRate()); heard_.store (studio_.get()); }
    return *studio_;
}

void RigProcessor::readMacros()
{
    for (size_t i = 0; i < macros_.size(); ++i) if (const float v = macros_[i]->get(); v != macroSeen_[i]) { macroSeen_[i] = v; engine_.moveControl (mr::Binding::Source::macro, (int) i, v); }
}
void RigProcessor::levelPreset() { engine_.setKeysGains (wantedKeys (engine_.state())); engine_.setRigGains (wantedLevels (engine_.state())); }
std::array<float, mr::kNumScenes> RigProcessor::wantedKeys (const mr::RigState& s) const
{
    std::array<float, mr::kNumScenes> all {}; if (! sameLevel) return all; const char* name = s.name.c_str(); if (! loudness::knows (name)) return s.keysDb;
    for (size_t i = 0; i < all.size(); ++i) all[i] = loudness::gainFor (name, loudness::kUsual, (int) i) - loudness::gainFor (name, playedDb, (int) i); return all;
}
std::array<float, mr::kNumScenes> RigProcessor::wantedLevels (const mr::RigState& s) const
{
    std::array<float, mr::kNumScenes> all {}; if (! sameLevel) return all; if (! loudness::knows (s.name.c_str())) return s.levelsDb;
    for (size_t i = 0; i < all.size(); ++i) all[i] = loudness::gainFor (s.name.c_str(), playedDb, (int) i); return all;
}

// Every three seconds in which something is played: how high did it go? What is usual follows slowly, quickly at first.
void RigProcessor::listenToPlaying()
{
    const auto& in = engine_.meters().input; const float now = jmax (in[0].load(), in[1].load()); playedTop_ = jmax (playedTop_, now);
    if (++playedTicks_ < 75) return; const float top = Decibels::gainToDecibels (playedTop_, -100.0f); playedTicks_ = 0; playedTop_ = 0.0f;
    if (top > -50.0f) { const float part = jmax (0.10f, 1.0f / (float) (2 + playedTimes_)); playedTimes_ = jmin (100, playedTimes_ + 1); playedDb = playedDb + part * (jlimit (-40.0f, 0.0f, top) - playedDb); }
    // Only between two notes, where nobody hears a level move.
    else if (sameLevel && loudness::knows (engine_.state().name.c_str()) && std::abs (wantedLevels (engine_.state())[(size_t) jlimit (0, mr::kNumScenes - 1, engine_.state().activeScene)] - engine_.rigGain()) > 1.0f) levelPreset();
}

compare::Booth& RigProcessor::booth()
{
    if (booth_ == nullptr) { booth_ = std::make_unique<compare::Booth> (registry()); boothHeard_.store (booth_.get()); }
    return *booth_;
}

void RigProcessor::timerCallback()
{
    if (standalone()) { if (songs_ == nullptr) { songs_ = setlist::playerFor (*this); songsHeard_ = songs_.get(); } songs_->tick(); }
    if (studio_ != nullptr) { studio_->tick(); along.tick(); }
    if (booth_ != nullptr && ! booth_->running()) booth_->tick();      // what a comparison held is given back, also when the window is gone
    if (pedalsSeen_ != pedalsWritten.load()) readPedals();             // another window has changed them
    { const ScopedLock lock (control_); lookAfter(); hearMidi(); }
    if (! fresh_.empty()) { const auto fresh = std::exchange (fresh_, {}); changePedals ([&] (auto& all) { for (const auto& b : fresh) give (all, b); }); }
    stepPresets();
}

void RigProcessor::lookAfter()
{
    engine_.collectGarbage();
    listenToPlaying();
    // From the moment a loop is recorded the tempo belongs to it, also while it stands still.
    { bool any = false; for (int i = 0; i < mr::Looper::kTracks; ++i) any = any || engine_.looper().status (i).state != mr::Looper::State::empty; loopTempo = any; if (engine_.tempoHeld() != (any || keepTempo)) engine_.holdTempo (any || keepTempo); }
    if (const int latency = engine_.latencySamples(); latency != getLatencySamples()) setLatencySamples (latency);

    readMacros();

    if (learning_ && learn_.block != 0 && effectIn (learn_.block) != learnEffect_) learning_ = false;
}

void RigProcessor::hearMidi()
{
    while (midiFifo_.getNumReady() > 0)
    {
        std::array<uint8, 3> m;
        { const auto r = midiFifo_.read (1); m = midi_[(size_t) r.startIndex1]; }
        const int channel = (m[0] & 0x0f) + 1; hearing_ = m[1];
        const bool taught = std::exchange (learning_, false), another = taught && learn_.target == mr::Binding::Target::preset;
        const auto move = [&] { engine_.moveControl (mr::Binding::Source::midiCc, m[1], (float) m[2] / 127.0f, channel); };
        // Everything that is learned works at once, but whoever teaches a pedal the next preset wants to stay in this one.
        if (another) move();
        if (taught)
        {
            learn_.source = mr::Binding::Source::midiCc; learn_.sourceIndex = m[1]; learn_.midiChannel = channel; ++learned_;
            if (mr::ofStage (learn_)) { auto all = engine_.pedals(); give (all, learn_); engine_.setPedals (std::move (all)); fresh_.push_back (learn_); }
            else engine_.setBinding (learn_);
        }
        if (! another) move();
        // What a preset has put under the feet: CC 80 to 82 are its footswitches, CC 11 its expression pedal, unless the
        // player has given that controller something to do, in this rig or in all of them.
        const bool foot = m[1] >= 80 && m[1] < 80 + mr::kNumSwitches; const auto& bound = engine_.state().bindings; const auto& own = engine_.pedals();
        if ((foot || m[1] == 11) && std::none_of (bound.begin(), bound.end(), [&] (auto& b) { return b.source == mr::Binding::Source::midiCc && b.sourceIndex == m[1]; })
            && std::none_of (own.begin(), own.end(), [&] (auto& b) { return b.sourceIndex == m[1] && (b.midiChannel == 0 || b.midiChannel == channel); }))
            engine_.moveControl (foot ? mr::Binding::Source::footswitch : mr::Binding::Source::expression, foot ? m[1] - 80 : 0, (float) m[2] / 127.0f, channel);
    }
}

// With songs in the set list the next preset is the next song, as with Page Down. Two quick presses are two further.
void RigProcessor::stepPresets()
{
    const int by = std::exchange (pressedSteps_, 0); if (by == 0) return;
    if (songs_ == nullptr) songs_ = setlist::playerFor (*this);      // in a DAW nobody has asked for it yet. It has to stay, or it would forget which song plays
    if (! songs_->list().songs.empty()) { songs_->press (by); songs_->tick(); }
    else if (windows_ > 0) presetSteps_ += by;
}

// ---- the pedals of the player ---------------------------------------------------
std::vector<mr::Binding> RigProcessor::pedals() const { const ScopedLock lock (control_); return engine_.pedals(); }

std::vector<mr::Binding> RigProcessor::pedalsFor (mr::Binding::Target t, int param) const
{
    const ScopedLock lock (control_); std::vector<mr::Binding> r; const auto does = [&] (const mr::Binding& b) { return b.target == t && b.param == param && b.source == mr::Binding::Source::midiCc; };
    for (const auto& b : engine_.pedals()) if (does (b)) r.push_back (b);
    for (const auto& b : engine_.state().bindings) if (does (b) && std::none_of (r.begin(), r.end(), [&] (auto& o) { return mr::sameJob (o, b); })) r.push_back (b);
    return r;
}

std::vector<mr::Binding> RigProcessor::onlyHere() const
{
    const ScopedLock lock (control_); std::vector<mr::Binding> r; const auto& own = engine_.pedals();
    for (const auto& b : engine_.state().bindings) if (mr::ofStage (b) && b.source == mr::Binding::Source::midiCc && std::none_of (own.begin(), own.end(), [&] (auto& o) { return mr::sameJob (o, b); })) r.push_back (b);
    return r;
}

int RigProcessor::adoptPedals()
{
    const auto all = onlyHere(); if (all.empty() || ! changePedals ([&] (auto& own) { for (const auto& b : all) give (own, b); })) return 0;
    edit ([&] (mr::Engine& e) { for (const auto& b : all) e.removeBinding (b); e.joinSteps ((int) all.size()); }); return (int) all.size();
}

std::function<void()> RigProcessor::dropPedal (const mr::Binding& b)
{
    const auto in = [&b] (const std::vector<mr::Binding>& v) { return std::any_of (v.begin(), v.end(), [&] (auto& o) { return mr::sameJob (o, b); }); };
    const bool own = in (pedals()), here = edit ([&] (mr::Engine& e) { return in (e.state().bindings); });
    if (own) changePedals ([&] (auto& all) { std::erase_if (all, [&] (auto& o) { return mr::sameJob (o, b); }); });
    if (here) edit ([&] (mr::Engine& e) { e.removeBinding (b); });
    return [this, b, own, here] { if (own) changePedals ([&] (auto& all) { give (all, b); }); if (here) edit ([&] (mr::Engine& e) { e.setBinding (b); }); };
}

// The app and a DAW, or several windows, may have them at the same time: what is on the disk is read again before it is changed.
bool RigProcessor::changePedals (const std::function<void (std::vector<mr::Binding>&)>& fn)
{
    readPedals(); auto all = pedals(); fn (all); { const ScopedLock lock (control_); engine_.setPedals (all); }
    const auto reads = [] (const String& s) { std::string why; return mr::pedalsFromJson (s.toStdString(), why).has_value(); }; String error;
    if (! safefile::replace (pedalFile(), String::fromUTF8 (mr::pedalsToJson (all).c_str()), reads, error)) { pedalTrouble_ = error; return false; }
    pedalsSeen_ = ++pedalsWritten; return true;
}

void RigProcessor::readPedals()
{
    pedalsSeen_ = pedalsWritten.load(); const auto f = pedalFile(); MemoryBlock text; if (! f.existsAsFile() || ! f.loadFileAsData (text)) return;      // in use just now: what is known stays
    std::string why; if (auto all = mr::pedalsFromJson (text.toString().toStdString(), why)) { const ScopedLock lock (control_); engine_.setPedals (std::move (*all)); return; }
    f.moveFileTo (f.getSiblingFile ("Pedals (damaged).json")); pedalTrouble_ = "Your pedals could not be read. The damaged file is kept beside it";
}

std::string RigProcessor::effectIn (mr::BlockId id) const
{
    for (const auto& b : engine_.state().blocks) if (b.id == id) return b.effectId;
    return {};
}

void RigProcessor::learnMidi (const mr::Binding& b)
{
    const ScopedLock lock (control_);
    learn_ = b; learnEffect_ = effectIn (b.block); learning_ = b.block == 0 || ! learnEffect_.empty();
}
void RigProcessor::learnMidi (mr::BlockId block, int param)
{
    mr::Binding b; b.block = block; b.param = param; learnMidi (b);
    if (block == 0) learning_ = false;
}

void RigProcessor::assignMacro (int macro, mr::BlockId id, int param)
{
    if (! isPositiveAndBelow (macro, (int) macros_.size())) return;
    auto& knob = *macros_[(size_t) macro]; float at = knob.get(); bool first = true;
    {
        const ScopedLock lock (control_);
        for (const auto& b : engine_.state().bindings) first = first && ! (b.source == mr::Binding::Source::macro && b.sourceIndex == macro);
        if (first)
            for (const auto& b : engine_.state().blocks)
                if (const auto* def = shared_->registry.find (b.effectId); b.id == id && def != nullptr && param == mr::kOneMix) at = mr::OneMix::of (def->info).read (def->info, b.values, b.mix);
                else if (b.id == id && def != nullptr && isPositiveAndBelow (param, (int) jmin (b.values.size(), def->info.params.size())))
                    at = (float) mr::engine::travelOf (def->info.params[(size_t) param], b.values[(size_t) param]);
    }
    if (at != knob.get()) { knob.beginChangeGesture(); knob.setValueNotifyingHost (at); knob.endChangeGesture(); }

    const ScopedLock lock (control_);
    macroSeen_[(size_t) macro] = knob.get();     // the effect stands there already
    mr::Binding b; b.source = mr::Binding::Source::macro; b.sourceIndex = macro; b.block = id; b.param = param;
    engine_.setBinding (b);
    if (! first) engine_.moveControl (mr::Binding::Source::macro, macro, at);
}

void RigProcessor::setInputPreset (mr::InputPreset p)
{
    const ScopedLock lock (control_);
    InputChoice c; using P = mr::InputPreset;
    if (p == P::bass || p == P::bassAndMic) c.kind = mr::SourceKind::bass;
    if (p == P::guitarAndMic || p == P::bassAndMic) c.mic = 1;
    if (p == P::microphone) { c.instrument = -1; c.mic = 0; }
    if (p == P::stereo || p == P::workstation) { c.stereo = true; c.kind = mr::SourceKind::line; }
    choice_ = c; applyInputs();
}

void RigProcessor::setInputs (const InputChoice& c)
{
    const ScopedLock lock (control_);
    choice_ = c; applyInputs();
}

void RigProcessor::applyInputs()
{
    const auto channel = [this] (int c) { return c >= 0 && c < deviceInputs_ ? c : -1; };
    mr::InputSetup s; for (size_t i = 3; i < s.size(); ++i) s[i].kind = mr::SourceKind::line;
    for (int side = 0; side < 2; ++side)
    {
        auto& in = s[(size_t) side]; in.kind = choice_.kind; in.gainDb = choice_.instrumentDb; in.lowCutHz = choice_.instrumentCut ? 40.0f : 0.0f;
        in.device = channel (choice_.stereo && side == 1 && choice_.instrument + 1 < deviceInputs_ ? choice_.instrument + 1 : choice_.instrument);
    }
    const auto gate = [] (mr::InputChannel& in, const GateChoice& g) { in.gate = g.on; in.gateDb = g.thresholdDb; in.gateReleaseMs = g.releaseMs; };
    gate (s[0], choice_.instrumentGate); gate (s[2], choice_.micGate);
    s[2].kind = mr::SourceKind::microphone; s[2].device = channel (choice_.mic); s[2].gainDb = choice_.micDb; s[2].lowCutHz = choice_.micCut ? 80.0f : 0.0f;
    inputs_.set (s);

    // A file played instead of the instrument leaves the microphone alone.
    uint32 player = 0; for (const int c : { s[0].device, s[1].device }) if (c >= 0) player |= 1u << c;
    if (player == 0 && s[2].device >= 0) player = 1u << s[2].device;
    playerInputs_ = player != 0 ? player : ~0u;
}

void RigProcessor::Shared::run()
{
    const auto make = [this] (const std::string& id) { if (threadShouldExit()) return; if (const auto* d = registry.find (id)) try { d->create()->prepare (48000.0, 256); } catch (...) {} };
    for (const auto& d : registry.all()) if (d->info.instrument) make (d->info.id); for (const char* id : { "drive.foundry", "drive.cairn", "modulation.neon-tremolo", "modulation.ensemble-chorus", "filter.split-motion", "pitch.nine-tapes" }) make (id);
}

// ---- rigs ---------------------------------------------------------------------
File RigProcessor::presetFolder()
{
    auto f = brand::documents().getChildFile ("Rigs");
    f.createDirectory();
    return f;
}

File RigProcessor::builtInFolder() { return brand::documents().getChildFile ("Built-in presets"); }
File RigProcessor::builtInFile (const String& group, const String& name) { return builtInFolder().getChildFile (File::createLegalFileName (group + " - " + name).trim() + ".mrig"); }
void RigProcessor::useCores (bool on) { const ScopedLock lock (control_); engine_.useCores (on ? -1 : 0); }

bool RigProcessor::saveRig (const File& file, String& error, const String& name)
{
    std::string text; const auto called = (name.isEmpty() ? file.getFileNameWithoutExtension() : name).toStdString(); if (! file.getParentDirectory().createDirectory()) { error = "The folder cannot be written to"; return false; }
    {
        const ScopedLock lock (control_);
        auto rig = engine_.ownState();      // also while another one is only listened to
        const bool heard = &engine_.state() == &engine_.ownState(); rig.levelsDb = heard ? engine_.rigGains() : wantedLevels (rig); rig.keysDb = heard ? engine_.keysGains() : wantedKeys (rig);
        rig.name = called;
        rig.bpm = engine_.ownTempo();       // a loop that runs lends its tempo to the rig that plays, not to the file
        // A pin is the player's and belongs to no preset.
        for (auto& b : rig.blocks) b.pinned = false;
        text = mr::toJson (rig);
    }
    const auto reads = [this] (const String& s) { std::string why; return readRig (s, why).has_value(); };
    if (! safefile::replace (file, String::fromUTF8 (text.c_str()), reads, error)) return false;
    const ScopedLock lock (control_); engine_.setName (called);
    if (&engine_.state() == &engine_.ownState()) engine_.keepRigGains();
    return true;
}

std::optional<mr::RigState> RigProcessor::readRig (const String& json, std::string& why) const
{
    auto rig = mr::rigFromJson (json.toStdString(), why); if (rig && rig->bpm > 300.0) while (rig->bpm > 170.0) rig->bpm *= 0.5;     // up to test15c a double click on Tap made 384 of it
    if (rig && (int) JSON::parse (json).getProperty ("format", 1) < 2)
    {
        // The volume knobs of the amps got another travel: the same sound now stands at another number.
        const auto move = [this] (const std::string& id, std::vector<float>& values) { if (const auto* d = id.rfind ("amp.", 0) == 0 ? shared_->registry.find (id) : nullptr) for (size_t i = 0; i < jmin (values.size(), d->info.params.size()); ++i) values[i] = mr::amp::knobFor (id, d->info.params[i].id, values[i]); };
        for (auto& b : rig->blocks) { move (b.effectId, b.values); for (auto& s : rig->scenes) for (auto& e : s.entries) if (e.block == b.id) move (b.effectId, e.values); }
    }
    if (rig) mr::fillOldValues (*rig, shared_->registry);
    return rig;
}

bool RigProcessor::loadRig (const File& file, String& error)
{
    std::string why;
    auto rig = readRig (file.loadFileAsString(), why);
    if (! rig) { error = String::fromUTF8 ("Cannot read this preset. ") + String::fromUTF8 (why.c_str()); return false; }
    rig->name = file.getFileNameWithoutExtension().toStdString();
    const ScopedLock lock (control_);
    engine_.load (std::move (*rig), true); learning_ = false; levelPreset();
    return true;
}

mr::Beside RigProcessor::addRig (mr::RigState rig)
{
    const ScopedLock lock (control_); const auto at = (size_t) jlimit (0, mr::kNumScenes - 1, rig.activeScene); const float own = wantedLevels (rig)[at], keys = wantedKeys (rig)[at]; return engine_.addBeside (std::move (rig), own - engine_.rigGain(), keys);
}

StringArray RigProcessor::starterNames()
{
    return { String::fromUTF8 ("Empty"), String::fromUTF8 ("Guitar: Clean"), String::fromUTF8 ("Guitar: Drive"), String::fromUTF8 ("Bass"),
             String::fromUTF8 ("Vocal"), String::fromUTF8 ("Bass and Vocal") };
}

void RigProcessor::loadStarter (int index)
{
    auto rig = starter (index);
    const ScopedLock lock (control_);
    engine_.load (std::move (rig), true); learning_ = false; levelPreset();
}

mr::RigState RigProcessor::starter (int index) const
{
    mr::RigState rig;
    rig.name = starterNames()[index].toStdString();
    mr::BlockId next = 1;
    const auto add = [&] (int row, int column, const char* id, bool on = true)
    {
        const auto* def = shared_->registry.find (id);
        if (def == nullptr) return;
        mr::BlockState b;
        b.id = next++; b.effectId = id; b.cell = { row, column }; b.enabled = on; b.trails = mr::trailsByDefault (b.effectId);
        for (const auto& p : def->info.params) b.values.push_back (p.def);
        rig.blocks.push_back (std::move (b));
    };
    const auto row = [&] (int r, mr::RowSource source) { rig.rows[(size_t) r].source = source; rig.rows[(size_t) r].sink = mr::RowSink::main; };
    const auto voice = [&] (int r)
    {
        row (r, mr::RowSource::mic);
        add (r, 0, "vocal.pop-guard"); add (r, 1, "vocal.breath-gate"); add (r, 2, "vocal.de-esser"); add (r, 3, "vocal.leveller");
        add (r, 4, "vocal.voice-eq"); add (r, 6, "vocal.doubler", false); add (r, 8, "delay.dusk", false); add (r, 9, "reverb.warm-room");
    };

    switch (index)
    {
        case 1:
            row (0, mr::RowSource::guitarStereo);
            add (0, 0, "dynamics.ota-squash", false); add (0, 2, "drive.moss", false); add (0, 4, "amp.pocket-tweed"); add (0, 5, "cab.tweed-112");
            add (0, 7, "modulation.compact-chorus"); add (0, 8, "delay.dusk", false); add (0, 9, "reverb.combo-spring");
            break;
        case 2:
            row (0, mr::RowSource::guitarStereo);
            add (0, 0, "drive.moss"); add (0, 1, "drive.slate", false); add (0, 4, "amp.london-50-early"); add (0, 5, "cab.weave-412m");
            add (0, 8, "delay.clear"); add (0, 9, "reverb.warm-room");
            break;
        case 3: case 5:
        {
            row (0, mr::RowSource::guitarStereo);
            add (0, 0, "dynamics.opto-bass"); add (0, 7, "modulation.compact-chorus", false); add (0, 9, "reverb.near-air", false);
            // Drive only above 250 Hz, so that the low end stays firm.
            add (1, 1, "drive.moss"); add (1, 2, "drive.cedar", false);
            rig.links.push_back ({ 1, 0, 1, 0.0f, 0.0f, false, mr::Band::high, 250.0f });
            rig.links.push_back ({ 6, 1, 0, -3.0f });
            if (index == 5) voice (2);
            break;
        }
        case 4: voice (0); break;
        default: row (0, mr::RowSource::guitarStereo); break;
    }
    return rig;
}

// ---- state ----------------------------------------------------------------------
// A tree with a version number. Later versions add properties; unknown ones are
// ignored, so a project saved today opens in every later version.
void RigProcessor::getStateInformation (MemoryBlock& data)
{
    ValueTree t ("ModularRig");
    {
        const ScopedLock lock (control_);
        t.setProperty ("format", 1, nullptr);
        t.setProperty ("rig", String::fromUTF8 (mr::toJson (engine_.ownState()).c_str()), nullptr);
        const auto& c = choice_;
        const std::pair<const char*, var> in[] { { "inInstrument", c.instrument }, { "inStereo", c.stereo }, { "inKind", (int) c.kind }, { "inDb", c.instrumentDb }, { "inCut", c.instrumentCut }, { "inMic", c.mic }, { "inMicDb", c.micDb }, { "inMicCut", c.micCut },
            { "gateOn", c.instrumentGate.on }, { "gateDb", c.instrumentGate.thresholdDb }, { "gateMs", c.instrumentGate.releaseMs }, { "gateMicOn", c.micGate.on }, { "gateMicDb", c.micGate.thresholdDb }, { "gateMicMs", c.micGate.releaseMs } };
        for (const auto& [name, v] : in) t.setProperty (name, v, nullptr);
        t.setProperty ("followHost", followHost_.load(), nullptr); t.setProperty ("keys", String (keys::toText (keys.setup())), nullptr);

        const auto& g = engine_.globals();
        t.setProperty ("inputDb", g.inputGainDb, nullptr);
        t.setProperty ("outputDb", g.outputGainDb, nullptr);
        t.setProperty ("limiter", g.limiter, nullptr);
        t.setProperty ("spillover", g.spillover, nullptr); t.setProperty ("takeover", g.takeover, nullptr);
        t.setProperty ("tunerHz", g.tunerReferenceHz, nullptr);

        auto& d = engine_.drums();
        if (d.selectedPattern() >= 0) t.setProperty ("drumPattern", String (d.patternId (d.selectedPattern())), nullptr);
        t.setProperty ("drumKit", String (mr::DrumMachine::kitInfo (d.selectedKit()).id), nullptr);
        t.setProperty ("drumVariation", d.variation(), nullptr);
        t.setProperty ("drumLevel", d.get (mr::DrumParam::level), nullptr);

        t.setProperty ("drums", String::fromUTF8 (engine_.drumsToJson().c_str()), nullptr);  // everything, edited patterns included
        t.setProperty ("simpleViews", device::views::toText(), nullptr);      // the instruments whose page opens with the few controls and not with the panel
        t.setProperty ("library", library.load(), nullptr); t.setProperty ("librarySmall", librarySmall.load(), nullptr); t.setProperty ("helpLine", helpLine.load(), nullptr); t.setProperty ("editBuiltIns", editBuiltIns.load(), nullptr); t.setProperty ("cores", usesCores(), nullptr); t.setProperty ("showCpu", showCpu.load(), nullptr); t.setProperty ("zoom", zoom.load(), nullptr); t.setProperty ("calm", light::calm, nullptr); t.setProperty ("motion", (int) comfort::stillness, nullptr); t.setProperty ("motionChosen", true, nullptr); t.setProperty ("contrast", (int) comfort::contrast, nullptr); t.setProperty ("keepTempo", keepTempo.load(), nullptr); t.setProperty ("sameLevel", sameLevel.load(), nullptr); t.setProperty ("playedDb", playedDb.load(), nullptr); t.setProperty ("playedTimes", playedTimes_, nullptr);
        { const auto& c = g.mainPre; t.setProperty ("masterPre", StringArray { String ((int) c.on), String (c.type), String (c.drive), String (c.tone), String (c.levelDb) }.joinIntoString (" "), nullptr); }
        { const auto& c = g.mainComp; t.setProperty ("masterComp", StringArray { String ((int) c.on), String (c.thresholdDb), String (c.ratio), String (c.attackMs), String (c.releaseMs), String (c.makeupDb), String (c.mix) }.joinIntoString (" "), nullptr);
          StringArray bands; for (const auto& b : g.mainEq) bands.add (String ((int) b.on) + " " + String (b.hz) + " " + String (b.q) + " " + String (b.db)); t.setProperty ("masterEq", bands.joinIntoString (" "), nullptr); } t.setProperty ("withCab", withCab.load(), nullptr); t.setProperty ("recordHalf", recordHalf.load(), nullptr);
        t.setProperty ("looperCountIn", engine_.looper().settings().countInBeats, nullptr);
        for (int i = 0; i < mr::Looper::kTracks; ++i)
        {
            const auto& s = engine_.looper().track (i); const std::array<double, 7> v { s.levelDb, s.pan, (double) s.reverse, (double) s.oneShot, (double) (int) s.speed, s.decay, (double) s.shuffle.on };
            StringArray words; for (const double x : v) words.add (String (x)); t.setProperty ("looperTrack" + String (i + 1), words.joinIntoString (" "), nullptr);
        }
        { const auto& l = engine_.looper().settings(); String w; w << (int) l.turns << " " << (int) l.changeAt << " " << l.soloBeats; for (int i = 0; i < mr::Looper::kTracks; ++i) w << " " << (int) (engine_.looper().track (i).length == mr::Looper::Length::free); t.setProperty ("looperParts", w, nullptr); }
        t.setProperty ("looperQuantise", (int) engine_.looper().settings().quantise, nullptr);
        t.setProperty ("looperPosition", (int) engine_.looper().settings().position, nullptr);
        for (size_t i = 0; i < macros_.size(); ++i) t.setProperty ("macro" + String (i + 1), macros_[i]->get(), nullptr);
    }
    if (const auto xml = t.createXml()) copyXmlToBinary (*xml, data);
}

void RigProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    const auto t = ValueTree::fromXml (*xml);
    if (! t.hasType ("ModularRig")) return;

    std::string why;
    auto rig = readRig (t["rig"].toString(), why);

    const ScopedLock lock (control_);
    if (rig) engine_.load (std::move (*rig));
    learning_ = false;
    if (t.hasProperty ("inInstrument"))
    {
        auto& c = choice_; c.instrument = jlimit (-1, 63, (int) t["inInstrument"]); c.stereo = (bool) t["inStereo"]; c.kind = (mr::SourceKind) jlimit (0, 3, (int) t["inKind"]); c.instrumentDb = jlimit (-24.0f, 24.0f, (float) t["inDb"]);
        c.instrumentCut = (bool) t["inCut"]; c.mic = jlimit (-1, 63, (int) t["inMic"]); c.micDb = jlimit (-24.0f, 24.0f, (float) t["inMicDb"]); c.micCut = (bool) t["inMicCut"];
        for (const auto& [g, name] : { std::pair (&c.instrumentGate, String ("gate")), std::pair (&c.micGate, String ("gateMic")) }) if (t.hasProperty (name + "On")) { g->on = (bool) t[Identifier (name + "On")]; g->thresholdDb = jlimit (-90.0f, -20.0f, (float) t[Identifier (name + "Db")]); g->releaseMs = jlimit (10.0f, 2000.0f, (float) t[Identifier (name + "Ms")]); }
        applyInputs();
    }
    else if (t.hasProperty ("inputs")) setInputPreset ((mr::InputPreset) jlimit (0, (int) mr::InputPreset::workstation, (int) t["inputs"])); // saved by the first test versions
    followHost_ = (bool) t.getProperty ("followHost", true); keys.set (keys::fromText (t["keys"].toString().toStdString()), keys::Desk::Step::none);

    auto g = engine_.globals();
    g.inputGainDb = (float) t.getProperty ("inputDb", 0.0);
    g.outputGainDb = (float) t.getProperty ("outputDb", 0.0);
    g.limiter = (bool) t.getProperty ("limiter", true);
    g.spillover = (bool) t.getProperty ("spillover", true); g.takeover = (bool) t.getProperty ("takeover", standalone());
    g.tunerReferenceHz = (float) t.getProperty ("tunerHz", 440.0);
    if (const auto w = StringArray::fromTokens (t["masterPre"].toString(), " ", ""); w.size() >= 5) { auto& c = g.mainPre; c.on = w[0].getIntValue() != 0; c.type = w[1].getIntValue(); c.drive = w[2].getFloatValue(); c.tone = w[3].getFloatValue(); c.levelDb = w[4].getFloatValue(); }
    if (const auto w = StringArray::fromTokens (t["masterComp"].toString(), " ", ""); w.size() >= 7) { auto& c = g.mainComp; c.on = w[0].getIntValue() != 0; c.thresholdDb = w[1].getFloatValue(); c.ratio = w[2].getFloatValue(); c.attackMs = w[3].getFloatValue(); c.releaseMs = w[4].getFloatValue(); c.makeupDb = w[5].getFloatValue(); c.mix = w[6].getFloatValue(); }
    if (const auto w = StringArray::fromTokens (t["masterEq"].toString(), " ", ""); w.size() >= 20) for (int i = 0; i < 5; ++i) { auto& b = g.mainEq[(size_t) i]; b.on = w[4 * i].getIntValue() != 0; b.hz = w[4 * i + 1].getFloatValue(); b.q = w[4 * i + 2].getFloatValue(); b.db = w[4 * i + 3].getFloatValue(); }
    // Saved while the equaliser had no page: all its points on one spot. They take their places instead.
    if (std::all_of (g.mainEq.begin(), g.mainEq.end(), [] (const auto& b) { return ! b.on && b.db == 0.0f && b.hz == 1000.0f; })) g.mainEq = mr::GlobalSettings().mainEq;
    engine_.setGlobals (g);

    // The four single properties are what the first test versions saved.
    auto& d = engine_.drums(); std::string damaged;
    if (t.hasProperty ("drums") && engine_.drumsFromJson (t["drums"].toString().toStdString(), damaged)) {}
    else {
    if (const int i = d.findPattern (t["drumPattern"].toString().toStdString()); i >= 0) d.selectPattern (i);
    if (const int i = mr::DrumMachine::findKit (t["drumKit"].toString().toStdString()); i >= 0) d.selectKit (i);
    d.setVariation (jlimit (0, 3, (int) t.getProperty ("drumVariation", 0)));
    if (t.hasProperty ("drumLevel")) d.set (mr::DrumParam::level, (float) t["drumLevel"]);
    }

    auto s = engine_.looper().settings();
    s.quantise = (mr::Looper::Quantise) jlimit (0, 2, (int) t.getProperty ("looperQuantise", 0));
    s.position = (mr::Looper::Position) jlimit (0, 1, (int) t.getProperty ("looperPosition", 1));
    if (t.hasProperty ("simpleViews")) device::views::fromText (t.getProperty ("simpleViews").toString());
    library = (bool) t.getProperty ("library", library.load()); librarySmall = (bool) t.getProperty ("librarySmall", librarySmall.load()); helpLine = (bool) t.getProperty ("helpLine", helpLine.load()); editBuiltIns = (bool) t.getProperty ("editBuiltIns", editBuiltIns.load()); if (t.hasProperty ("cores")) engine_.useCores ((bool) t["cores"] ? -1 : 0); showCpu = (bool) t.getProperty ("showCpu", showCpu.load()); zoom = jlimit (0.8f, 1.6f, (float) t.getProperty ("zoom", zoom.load())); keepTempo = (bool) t.getProperty ("keepTempo", keepTempo.load()); sameLevel = (bool) t.getProperty ("sameLevel", sameLevel.load()); playedDb = jlimit (-40.0f, 0.0f, (float) t.getProperty ("playedDb", playedDb.load())); playedTimes_ = jlimit (0, 100, (int) t.getProperty ("playedTimes", playedTimes_)); levelPreset(); engine_.holdTempo (keepTempo || loopTempo); withCab = (bool) t.getProperty ("withCab", withCab.load()); recordHalf = jlimit (0, 2, (int) t.getProperty ("recordHalf", recordHalf.load()));
    // Until test14 there was only a switch for less motion. Whoever had it on keeps it on; everybody else gets what the system asks for.
    if (t.hasProperty ("motion")) { comfort::stillness = comfort::wish ((int) t["motion"]); if (comfort::stillness == comfort::Wish::system && ! t.hasProperty ("motionChosen")) comfort::stillness = comfort::Wish::on;      /* up to test15l "as system" was only what the app came with */ comfort::contrast = comfort::wish ((int) t["contrast"]); } else if ((bool) t["calm"]) comfort::stillness = comfort::Wish::on;
    comfort::apply();
    s.countInBeats = jlimit (0, 16, (int) t.getProperty ("looperCountIn", s.countInBeats));
    for (int i = 0; i < mr::Looper::kTracks; ++i)
        if (const auto words = StringArray::fromTokens (t["looperTrack" + String (i + 1)].toString(), " ", ""); words.size() >= 7)
        {
            auto k = engine_.looper().track (i); const auto v = [&] (int n) { return words[n].getFloatValue(); };
            k.levelDb = v (0); k.pan = v (1); k.reverse = v (2) > 0.5f; k.oneShot = v (3) > 0.5f; k.speed = (mr::Looper::Speed) jlimit (0, 1, words[4].getIntValue()); k.decay = v (5); k.shuffle.on = v (6) > 0.5f;
            engine_.looper().setTrack (i, k);
        }
    if (const auto w = StringArray::fromTokens (t["looperParts"].toString(), " ", ""); w.size() >= 3 + mr::Looper::kTracks) { s.turns = (mr::Looper::Turns) jlimit (0, 2, w[0].getIntValue()); s.changeAt = (mr::Looper::ChangeAt) jlimit (0, 1, w[1].getIntValue()); s.soloBeats = w[2].getDoubleValue(); for (int i = 0; i < mr::Looper::kTracks; ++i) { auto k = engine_.looper().track (i); k.length = w[3 + i].getIntValue() == 1 ? mr::Looper::Length::free : mr::Looper::Length::automatic; engine_.looper().setTrack (i, k); } } else { s.turns = {}; s.changeAt = {}; s.soloBeats = 1.0; }
    engine_.looper().setSettings (s);

    for (size_t i = 0; i < macros_.size(); ++i)
    {
        const float v = (float) t.getProperty ("macro" + String (i + 1), 0.0);
        macroSeen_[i] = v; // the rig already holds what the macro had set
        macros_[i]->setValueNotifyingHost (v);
    }
}

AudioProcessorEditor* RigProcessor::createEditor() { return new RigEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RigProcessor(); }
