#pragma once
#include <array>
// One block at run time: the effect plus everything around it that the effect
// must not be trusted with. Internal to the engine.
//
//   * parameters travel to their new value in small steps, so an effect without
//     smoothing of its own does not click. A choice cannot travel: the block is
//     faded out for a few milliseconds and switched in the gap.
//   * a scene that moves a block far does not turn it: a second effect with the new
//     values plays beside the old one, and when it has settled the sound goes over.
//   * mix and bypass blend with the input delayed by the block's own latency.
//   * output that is NaN, infinite or far beyond anything musical never leaves
//     the block: it is muted, counted, reset, and tried again later.
//   * a bypassed block is run until its tail is gone and then costs nothing. With
//     trails that tail is heard next to the dry signal, otherwise it is not.

#include "EngineDsp.h"
#include "Whole.h"
#include "KeyZone.h"

#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace mr::engine
{
constexpr float kRunaway = 100.0f;      // +40 dBFS

struct NodeBuffers { std::vector<float> dryL, dryR, wetL, wetR, thenL, thenR; };

class Node
{
public:
    Node (BlockId blockId, const EffectDef& d)
        : id (blockId), def (d), goals (d.info.params.size()), effect (d.create()), knobs_ (d.info.params.size()), given_ (d.info.params.size()) { whole = d.info.instrument || wants_whole (d.info.id); }

    // --- control thread ----------------------------------------------------
    const BlockId id;
    const EffectDef& def;
    std::string resource;               // the file the effect plays now
    std::filesystem::file_time_type resourceTime {};    // and how old it was then
    std::string resourceTried;          // the last one that failed, if none worked since
    std::string resourceError, resourceMissing;     // why, and which file is not there
    std::string data;                   // what was made inside it, as it plays now
    std::string dataTried;              // and the last text that failed
    int latency = 0;                    // what the graphs are compiled with
    std::shared_ptr<AlignDelay> delay;  // for the dry signal, once it is needed
    std::shared_ptr<AlignDelay> sideDelay;  // for the side chain, likewise

    // An amp finds its working point in the first moment, and with less in front of it and more behind that can be heard. It does so
    // before anybody listens.
    void warm()
    {
        if (def.info.id.rfind ("amp.", 0) != 0) return; std::vector<float> l ((size_t) maxBlock_, 0.0f), r (l); Block b; b.left = l.data(); b.right = r.data(); b.numSamples = maxBlock_;
        for (int left = (int) (0.12 * fs_); left > 0; left -= maxBlock_) { std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f); effect->process (b); }
    }

    // While the audio thread does not know this block, or stands still.
    void prepare (double sampleRate, int maxBlock)
    {
        fs_ = sampleRate; maxBlock_ = maxBlock;
        spare.reset(); refused_ = false; now_ = effect.get(); then_ = nullptr; coming_.store (nullptr, std::memory_order_relaxed); busy_.store (false, std::memory_order_relaxed);
        fade_ = std::max (1, (int) (0.010 * fs_));
        steps_ = std::max (1, (int) (0.030 * fs_ / kStep));
        decay_ = (float) std::exp (-1.0 / (0.0004 * fs_));
        line_ = nullptr;
        lineLatency_ = 0;
        sideLine_ = nullptr;
        sideRow_ = sideWanted_ = -1;
        delay.reset();
        sideDelay.reset();
        effect->prepare (sampleRate, maxBlock); begin_.snap (1.0f); rings_ = effect->tailSeconds();
        filter_ = {}; leaves_ = leaving_ = quieted_ = false; load_ = 0.0f;
        settle();
    }

    // Takes over all wanted values at once, without any fades.
    void settle()
    {
        seen_ = changes.load (std::memory_order_acquire);
        for (size_t i = 0; i < knobs_.size(); ++i)
        {
            Knob& k = knobs_[i];
            k.goal = k.sent = goals[i].load (std::memory_order_relaxed);
            k.at = travelOf (def.info.params[i], k.goal);
            k.left = 0;
            effect->setParameter ((int) i, k.goal);
        }
        moving_ = 0; switching_ = false;
        effect->reset();
        latency = std::max (0, effect->latencySamples());
        latencyNow.store (latency, std::memory_order_relaxed);
        on_ = enabled.load (std::memory_order_relaxed);
        blend_.snap (on_ ? 1.0f : 0.0f); dryStays_ = dryStays.load (std::memory_order_relaxed);
        input_.snap (on_ ? 1.0f : 0.0f);
        mix_.snap (mix.load (std::memory_order_relaxed));
        level_.snap (level.load (std::memory_order_relaxed)); drive_.snap (drive.load (std::memory_order_relaxed));
        duck_.snap (1.0f);
        asleep_ = ! on_;
        ringing_ = false;
        tail_.snap (1.0f);
        mutedFor_ = strikes_ = healthy_ = 0; stuck_ = false; health.store (Health::good, std::memory_order_relaxed);
        lastL_ = lastR_ = 0.0f;
    }

    void push (const BlockState& b)
    {
        for (size_t i = 0; i < goals.size() && i < b.values.size(); ++i) goals[i].store (b.values[i], std::memory_order_relaxed);
        enabled.store (b.enabled, std::memory_order_relaxed);
        trails.store (b.trails, std::memory_order_relaxed); zone.store (b.keys.packed(), std::memory_order_relaxed);
        mix.store (b.mix, std::memory_order_relaxed); dryStays.store (b.dryStays, std::memory_order_relaxed);
        level.store (faderGain (b.levelDb), std::memory_order_relaxed); drive.store (std::pow (10.0f, b.inputDb / 20.0f), std::memory_order_relaxed);
        changes.fetch_add (1, std::memory_order_release);
    }

    // A scene that moves this block far: its gain and its level would arrive one after the other, and a switch would leave a
    // hole. A second effect takes the new values, listens for a moment and takes over. What an effect remembers does not
    // come along, so echoes, rooms, whatever sways, held sounds, instruments and players of files turn their dials as ever.
    bool exchangeable() const noexcept
    {
        const auto& what = def.info.id; const auto is = [&] (std::initializer_list<const char*> kinds) { for (const char* k : kinds) if (what.starts_with (k)) return true; return false; };
        return ! def.info.instrument && resource.empty() && data.empty() && (is ({ "amp.", "cab.", "drive.", "fuzz.", "filter." }) || (is ({ "vocal." }) && rings_ < 0.45));
    }
    bool far (const std::vector<float>& a, float gainA, const std::vector<float>& b, float gainB) const noexcept
    {
        bool turned = false;
        for (size_t i = 0; i < def.info.params.size() && i < a.size() && i < b.size(); ++i)
        {
            const ParamSpec& s = def.info.params[i]; if (a[i] == b[i]) continue;
            turned = true; if (isDiscrete (s) || std::abs (travelOf (s, a[i]) - travelOf (s, b[i])) > kFar) return true;
        }
        return turned && std::max (gainA, gainB) > 1.19f * std::min (gainA, gainB);     // 1.5 dB
    }
    // Making the second effect takes up to a tenth of a second, so it is done ahead, when nobody waits for it.
    bool makeSpare()
    {
        if (spare != nullptr || refused_ || ! exchangeable()) return false;
        try { auto e = def.create(); e->prepare (fs_, maxBlock_); spare = std::move (e); } catch (...) { refused_ = true; }
        return true;
    }
    // False: nothing was done, the dials have to turn. `make`: somebody has thrown a switch by hand and can wait that long.
    bool exchange (const BlockState& b, bool make = false)
    {
        if ((spare == nullptr && ! make) || busy_.load (std::memory_order_acquire) || ! b.enabled || ! enabled.load (std::memory_order_relaxed) || ! exchangeable()) return false;
        std::vector<float> was; for (const auto& g : goals) was.push_back (g.load (std::memory_order_relaxed));
        if (! far (was, level.load (std::memory_order_relaxed), b.values, faderGain (b.levelDb))) return false;
        if (spare == nullptr) { makeSpare(); if (spare == nullptr) return false; }
        for (size_t i = 0; i < given_.size(); ++i) spare->setParameter ((int) i, given_[i] = i < b.values.size() ? b.values[i] : was[i]);
        spare->reset(); std::swap (effect, spare); busy_.store (true, std::memory_order_relaxed); coming_.store (effect.get(), std::memory_order_release); push (b); return true;
    }

    // One value by hand. A switch, or a dial that is thrown a third of its way at once, changes the effect the way a scene does.
    void turn (const BlockState& b, size_t i)
    {
        const ParamSpec& s = def.info.params[i]; const float was = goals[i].load (std::memory_order_relaxed), now = b.values[i];
        if ((isDiscrete (s) || std::abs (travelOf (s, now) - travelOf (s, was)) > kFar) && exchange (b, true)) return;
        goals[i].store (now, std::memory_order_relaxed); changes.fetch_add (1, std::memory_order_release);
    }

    // --- control -> audio, then audio -> control ---------------------------
    std::vector<std::atomic<float>> goals;
    std::atomic<bool>  enabled { true }, trails { false }, dryStays { false };
    std::atomic<float> mix { 1.0f }, level { 1.0f }, drive { 1.0f };
    std::atomic<uint32_t> changes { 0 };
    std::atomic<int>   latencyNow { 0 };
    // broken: it was muted a moment ago and is tried again by itself. givenUp: silent until something changes.
    enum class Health { good, broken, givenUp };
    std::atomic<Health> health { Health::good };
    std::atomic<uint32_t> zone { KeyZone {}.packed() };     // the keys of an instrument
    std::atomic<float> cost { 0.0f };   // and what it takes of the time there is, 1: all of it

    std::unique_ptr<Effect> effect;     // the one that has the values of the rig. The audio thread knows it as now_
    std::unique_ptr<Effect> spare;      // the one before it, or none yet: nobody else's while busy_ is false

    // --- audio thread ------------------------------------------------------
    int mark = -1;                      // scratch for comparing two graphs

    // running: part of the graph before this one as well. joining: new in a rig
    // that is already playing, so its input must not start with a jump.
    enum class Entry { running, joining, first };
    void connect (AlignDelay* line, int compiledLatency, Entry entry) noexcept
    {
        if (line != nullptr && line != line_) { if (line_ != nullptr) line->takeOver (*line_); line_ = line; }
        lineLatency_ = compiledLatency;
        if (line_ != nullptr) line_->setDelay (compiledLatency, entry != Entry::running);
        if (entry == Entry::joining && on_) { input_.snap (0.0f); input_.glide (1.0f, fade_); }
    }

    // The row to take the side chain from, -1 for none, and the line that delays it.
    void connectSide (int row, AlignDelay* line, int samples) noexcept
    {
        const bool fresh = sideRow_ < 0;
        if (line != nullptr && line != sideLine_) { if (sideLine_ != nullptr && ! fresh) line->takeOver (*sideLine_); sideLine_ = line; }
        if (sideLine_ != nullptr) sideLine_->setDelay (samples, fresh);
        sideWanted_ = row;
        if (fresh) { sideRow_ = row; sideGain_.snap (0.0f); }
        if (sideRow_ >= 0) sideGain_.glide (sideRow_ == sideWanted_ ? 1.0f : 0.0f, fade_);
    }
    int sideRow() const noexcept { return sideRow_; }

    // An instrument that comes in while a pedal is down or a wheel is turned gets to know it; one that leaves with its
    // rig lets go of its keys and is given no new ones.
    using Wheels = std::array<float, 12>;  static constexpr Wheels kWheels { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.5f, 0 };      // by NoteEvent::Kind
    static bool isWheel (NoteEvent::Kind k) noexcept { using K = NoteEvent::Kind; return k == K::bend || k == K::pressure || k == K::modulation || k == K::breath || k == K::sustain || k == K::timbre; }
    void remind (const Wheels& w) noexcept { wheels_ = &w; due_ = true; }
    void leave() noexcept { leaves_ = true; }
    // Nothing fades, comes or goes: then a block gives the same bits in one go and in pieces.
    bool rests() const noexcept { return whole ? false : then_ == nullptr && ! ringing_ && ! switching_ && ! stuck_ && mutedFor_ <= 0 && (on_ || asleep_) && ! blend_.moving() && ! mix_.moving() && ! level_.moving() && ! input_.moving() && ! begin_.moving() && ! drive_.moving() && ! duck_.moving() && ! tail_.moving(); }
    bool whole = false;

    // Mono of the row, delayed, into `out`. A change of rows fades one out and the
    // other in, so that a carrier or a detector does not jump. Null: nothing is routed.
    const float* side (const float* l, const float* r, float* out, int n) noexcept
    {
        if (sideRow_ < 0) return nullptr;
        if (sideGain_.restsAt (1.0f)) for (int i = 0; i < n; ++i) out[i] = 0.5f * (l[i] + r[i]);
        else                          for (int i = 0; i < n; ++i) out[i] = shape (sideGain_.next()) * 0.5f * (l[i] + r[i]);
        if (sideLine_ != nullptr) sideLine_->process (out, out, out, out, n);
        if (sideRow_ != sideWanted_ && sideGain_.restsAt (0.0f)) { sideRow_ = sideWanted_; sideGain_.glide (1.0f, fade_); }
        return out;
    }

    double tailSeconds() const noexcept
    {
        const double t = on_ || ringing_ ? now_->tailSeconds() : 0.0;
        return t >= 0.0 ? std::min (t, 60.0) : 0.0;    // also catches NaN
    }

    void process (float* l, float* r, int n, const Transport& transport, NodeBuffers& buffers, std::atomic<int>& faults, const float* sidechain = nullptr) noexcept
    {
        pull();
        float* const dryL = buffers.dryL.data(); float* const dryR = buffers.dryR.data();
        float* const wetL = buffers.wetL.data(); float* const wetR = buffers.wetR.data();

        if (line_ != nullptr) line_->process (l, r, dryL, dryR, n);
        else { copyTo (dryL, l, n); copyTo (dryR, r, n); }

        if (asleep_) { if (then_ != nullptr) gone(); copyTo (l, dryL, n); copyTo (r, dryR, n); return; }

        if (mutedFor_ > 0 && ! stuck_ && (mutedFor_ -= n) <= 0) { mutedFor_ = 0; if (on_) { input_.snap (0.0f); input_.glide (1.0f, fade_); } }

        if (then_ == nullptr) { sound (l, r, dryL, dryR, wetL, wetR, n, transport, faults, sidechain); return; }

        // Another scene: both effects hear the same, each with its own level around it, and the sound goes from one to the other.
        float* const thenL = buffers.thenL.data(); float* const thenR = buffers.thenR.data();
        before (l, r, dryL, dryR, thenL, thenR, n, transport, sidechain, faults);
        sound (l, r, dryL, dryR, wetL, wetR, n, transport, faults, sidechain);
        for (int i = 0; i < n; ++i) { const float g = shape (over_.next()); l[i] = thenL[i] + g * (l[i] - thenL[i]); r[i] = thenR[i] + g * (r[i] - thenR[i]); }
        if (over_.restsAt (1.0f)) gone();
    }

private:
    void sound (float* l, float* r, const float* dryL, const float* dryR, float* wetL, float* wetR, int n, const Transport& transport, std::atomic<int>& faults, const float* sidechain) noexcept
    {
        copyTo (wetL, l, n);
        copyTo (wetR, r, n);
        if (! input_.restsAt (1.0f))
            for (int i = 0; i < n; ++i) { const float g = shape (input_.next()); wetL[i] *= g; wetR[i] *= g; }
        if (! begin_.restsAt (1.0f))
            for (int i = 0; i < n; ++i) { const float g = shape (begin_.next()); wetL[i] *= g; wetR[i] *= g; }

        // The volts a pedal sees, and the same taken back behind it.
        const bool pads = ! drive_.restsAt (1.0f); if (pads) { auto ahead = drive_; for (int i = 0; i < n; ++i) { const float g = ahead.next(); wetL[i] *= g; wetR[i] *= g; } }
        run (wetL, wetR, n, transport, faults, sidechain);
        if (pads) for (int i = 0; i < n; ++i) { const float g = 1.0f / std::max (0.01f, drive_.next()); wetL[i] *= g; wetR[i] *= g; }
        if (! on_) drain (wetL, wetR, n);

        if (ringing_) { mixTrails (l, r, dryL, dryR, wetL, wetR, n); return; }

        if (! blend_.moving() && ! mix_.moving() && ! level_.moving())
        {
            const float g = level_.value(), m = mix_.value();
            if (blend_.value() == 0.0f)      { copyTo (l, dryL, n); copyTo (r, dryR, n); }
            else if (m == 1.0f) for (int i = 0; i < n; ++i) { l[i] = g * wetL[i]; r[i] = g * wetR[i]; }
            else if (dryStays_) for (int i = 0; i < n; ++i) { l[i] = dryL[i] + m * (g * wetL[i] - dryL[i]); r[i] = dryR[i] + m * (g * wetR[i] - dryR[i]); }
            else                for (int i = 0; i < n; ++i) { l[i] = g * (dryL[i] + m * (wetL[i] - dryL[i])); r[i] = g * (dryR[i] + m * (wetR[i] - dryR[i])); }
            return;
        }
        for (int i = 0; i < n; ++i)
        {
            const float b = shape (blend_.next()), m = mix_.next(), g = level_.next();
            const bool own = dryStays_ && m != 1.0f;        // without a dry part both are the same, and stay so to the last bit
            const float fxL = own ? dryL[i] + m * (g * wetL[i] - dryL[i]) : g * (dryL[i] + m * (wetL[i] - dryL[i]));
            const float fxR = own ? dryR[i] + m * (g * wetR[i] - dryR[i]) : g * (dryR[i] + m * (wetR[i] - dryR[i]));
            l[i] = dryL[i] + b * (fxL - dryL[i]);
            r[i] = dryR[i] + b * (fxR - dryR[i]);
        }
    }

    // --- one effect after another ------------------------------------------
    static constexpr double kFar = 1.0 / 3.0;                      // of a dial's travel
    static constexpr double kListens = 0.025, kOver = 0.025;       // seconds: how long the new one plays unheard, and the fade
    void take (Effect* next) noexcept
    {
        // Nobody hears a block that sleeps, rings out or is muted for a fault: there it changes at once.
        if (asleep_ || ringing_ || mutedFor_ > 0 || stuck_) { now_ = next; busy_.store (false, std::memory_order_release); }
        else
        {
            then_ = now_; now_ = next; thenMix_ = mix_; thenLevel_ = level_; thenDrive_ = drive_; thenDuck_ = duck_; thenDuck_.glide (1.0f, (int) (0.008 * fs_));
            begin_.snap (0.0f); begin_.glide (1.0f, (int) (0.005 * fs_)); over_.snap (0.0f); over_.glide (1.0f, (int) (kOver * fs_), (int) (kListens * fs_) + std::max (0, now_->latencySamples()));
        }
        for (size_t i = 0; i < knobs_.size(); ++i) { Knob& k = knobs_[i]; k.goal = k.sent = given_[i]; k.at = travelOf (def.info.params[i], k.goal); k.left = 0; }
        moving_ = 0; switching_ = false; duck_.snap (1.0f);
        mix_.snap (mix.load (std::memory_order_relaxed)); level_.snap (level.load (std::memory_order_relaxed)); drive_.snap (drive.load (std::memory_order_relaxed));
    }
    void gone() noexcept { then_ = nullptr; over_.snap (1.0f); busy_.store (false, std::memory_order_release); }
    // The effect that leaves, with the values it had.
    void before (const float* l, const float* r, const float* dryL, const float* dryR, float* a, float* b, int n, const Transport& transport, const float* sidechain, std::atomic<int>& faults) noexcept
    {
        auto in = input_, blend = blend_, ahead = thenDrive_;
        for (int i = 0; i < n; ++i) { const float g = shape (in.next()) * ahead.next(); a[i] = l[i] * g; b[i] = r[i] * g; }
        Block block; block.left = a; block.right = b; block.numSamples = n; block.sidechain = sidechain; block.transport = transport; block.transport.notes = nullptr; block.transport.numNotes = 0; then_->process (block);
        if (anyBeyond (a, n, kRunaway) || anyBeyond (b, n, kRunaway)) { faults.fetch_add (1, std::memory_order_relaxed); clear (a, n); clear (b, n); over_.snap (1.0f); return; }
        for (int i = 0; i < n; ++i)
        {
            const float g = shape (thenDuck_.next()) / std::max (0.01f, thenDrive_.next()), m = thenMix_.next(), v = thenLevel_.next(), on = shape (blend.next());
            const bool own = dryStays_ && m != 1.0f; const float fxL = own ? dryL[i] + m * (v * g * a[i] - dryL[i]) : v * (dryL[i] + m * (g * a[i] - dryL[i])), fxR = own ? dryR[i] + m * (v * g * b[i] - dryR[i]) : v * (dryR[i] + m * (g * b[i] - dryR[i])); a[i] = dryL[i] + on * (fxL - dryL[i]); b[i] = dryR[i] + on * (fxR - dryR[i]);
        }
    }

    static constexpr int kStep = 8;     // samples between two values of a moving parameter

    std::array<NoteEvent, 256> own_ {}; bool quieted_ = false;      // the keys of this stretch, for an instrument
    KeyFilter filter_; const Wheels* wheels_ = nullptr; bool due_ = false, leaves_ = false, leaving_ = false; float load_ = 0.0f;

    int keysFor (const Transport& t, int from, int n) noexcept
    {
        const int room = (int) own_.size(); filter_.set (KeyZone::from (zone.load (std::memory_order_relaxed)));
        if (leaves_) { leaves_ = false; leaving_ = true; return filter_.letGo (own_.data(), room); }
        if (leaving_) return filter_.take (nullptr, 0, 0, n, own_.data(), room);
        // Switched off, it is told once to let go of everything, so that no key is held when it comes back.
        if (! on_) { if (quieted_) return 0; quieted_ = due_ = true; filter_ = {}; own_[0] = {}; own_[0].kind = NoteEvent::Kind::allOff; return 1; }
        quieted_ = false; int count = 0; if (due_) { due_ = false; if (wheels_ != nullptr) for (size_t k = 0; k < kWheels.size(); ++k) if ((*wheels_)[k] != kWheels[k]) { auto& e = own_[(size_t) count++]; e = {}; e.kind = (NoteEvent::Kind) k; e.value = (*wheels_)[k]; } }
        return count + filter_.take (t.notes, t.numNotes, from, from + n, own_.data() + count, room - count);
    }

    struct Knob { float goal = 0.0f, sent = 0.0f; double at = 0.0, step = 0.0; int left = 0; };

    // The same blend as below, except that what comes out of the effect stays: its
    // input is muted instead, in step with the dry signal coming up.
    void mixTrails (float* l, float* r, const float* dryL, const float* dryR, const float* wetL, const float* wetR, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float b = shape (blend_.next()), m = mix_.next(), g = level_.next();
            const float dry = 1.0f - b + b * (dryStays_ ? 1.0f : g) * (1.0f - m), wet = shape (tail_.next()) * g * m;
            l[i] = dry * dryL[i] + wet * wetL[i];
            r[i] = dry * dryR[i] + wet * wetR[i];
        }
        if (on_ && blend_.restsAt (1.0f) && tail_.restsAt (1.0f)) ringing_ = false;     // an ordinary block again
    }

    void pull() noexcept
    {
        const uint32_t now = changes.load (std::memory_order_acquire);
        if (now == seen_) return;
        seen_ = now;
        if (Effect* const next = coming_.exchange (nullptr, std::memory_order_acquire)) take (next);
        if (stuck_) { stuck_ = false; strikes_ = 0; mutedFor_ = 1; health.store (Health::broken, std::memory_order_relaxed); } // something changed: worth another try

        for (size_t i = 0; i < knobs_.size(); ++i)
        {
            Knob& k = knobs_[i];
            const float goal = goals[i].load (std::memory_order_relaxed);
            if (goal == k.goal) continue;
            k.goal = goal;
            const ParamSpec& s = def.info.params[i];
            if (asleep_)
            {
                k.at = travelOf (s, goal);
                now_->setParameter ((int) i, k.sent = goal);
            }
            else if (isDiscrete (s)) { switching_ = true; duck_.glide (0.0f, (int) (0.004 * fs_)); }
            else
            {
                if (k.left == 0) ++moving_;
                k.left = steps_;
                k.step = (travelOf (s, goal) - k.at) / steps_;
            }
        }
        mix_.glide (mix.load (std::memory_order_relaxed), 2 * fade_); dryStays_ = dryStays.load (std::memory_order_relaxed);
        level_.glide (level.load (std::memory_order_relaxed), 2 * fade_); drive_.glide (drive.load (std::memory_order_relaxed), 2 * fade_);

        // Switched on, a block comes in step with the ones that a scene exchanges: it listens first, unheard, and then fades in. A drive or a compressor that was
        // asleep lets its first moment through 6 to 12 dB too loud. Switched off, it goes at once: a drive must have left before the amp behind it is turned up.
        const int listens = (int) (kListens * fs_), over = (int) (kOver * fs_);
        const bool on = enabled.load (std::memory_order_relaxed), trailing = trails.load (std::memory_order_relaxed);
        if (ringing_ && ! on) tail_.glide (trailing ? 1.0f : 0.0f, fade_);
        if (on == on_) return;
        on_ = on;
        if (on)
        {
            // The effect needs its own latency before it can be heard.
            asleep_ = false;
            // One that still rings is awake, and what comes out of it is heard as soon as something goes in: there the direct sound may not stay a moment longer.
            if (ringing_) { input_.glide (1.0f, fade_); blend_.glide (1.0f, fade_, lineLatency_); } else { input_.glide (1.0f, fade_ / 2); blend_.glide (1.0f, over, lineLatency_ + listens); }
            if (ringing_) tail_.glide (1.0f, fade_);
        }
        else
        {
            input_.glide (0.0f, fade_);
            if (trailing && ! ringing_)
            {
                ringing_ = true;
                tail_.snap (blend_.value());    // on the way in: carries on from there
                tail_.glide (1.0f, fade_);
            }
            // The dry signal comes up when the muted input arrives at the other end.
            blend_.glide (0.0f, fade_, ringing_ ? lineLatency_ : 0);
            quietFor_ = 0; ringsFor_ = 0;
            const double tail = now_->tailSeconds();
            tailLeft_ = fade_ + lineLatency_ + (tail > 0.0 ? (int) (std::min (tail, 60.0) * fs_) : 0);
        }
    }

    // A step of every moving parameter, and the switch of choices in the gap.
    void step() noexcept
    {
        if (moving_ > 0)
            for (size_t i = 0; i < knobs_.size(); ++i)
            {
                Knob& k = knobs_[i];
                if (k.left == 0) continue;
                const ParamSpec& s = def.info.params[i];
                if (--k.left == 0) { k.at = travelOf (s, k.goal); k.sent = k.goal; --moving_; }
                else { k.at += k.step; k.sent = (float) valueAt (s, k.at); }
                now_->setParameter ((int) i, k.sent);
            }
        if (switching_ && duck_.restsAt (0.0f))
        {
            for (size_t i = 0; i < knobs_.size(); ++i)
                if (isDiscrete (def.info.params[i]) && knobs_[i].sent != knobs_[i].goal)
                    now_->setParameter ((int) i, knobs_[i].sent = knobs_[i].goal);
            switching_ = false;
            duck_.glide (1.0f, (int) (0.008 * fs_), std::min (lineLatency_, 256));
        }
    }

    void run (float* l, float* r, int n, const Transport& transport, std::atomic<int>& faults, const float* sidechain) noexcept
    {
        const double beats = transport.playing ? transport.bpm / 60.0 / fs_ : 0.0;
        for (int done = 0; done < n;)
        {
            int m = n - done;
            if (moving_ > 0 || switching_)
            {
                if (untilStep_ <= 0) { step(); untilStep_ = kStep; }
                m = std::min (m, untilStep_);
                untilStep_ -= m;
            }
            else untilStep_ = 0;

            float* const a = l + done; float* const b = r + done;
            if (mutedFor_ > 0 || stuck_) ringDown (a, b, m);
            else
            {
                Block block;
                block.left = a; block.right = b; block.numSamples = m;
                block.sidechain = sidechain != nullptr ? sidechain + done : nullptr;
                block.transport = transport;
                block.transport.ppq += done * beats;
                if (def.info.instrument)
                {
                    block.numNotes = keysFor (transport, done, m); block.notes = own_.data();
                }
                block.transport.notes = nullptr; block.transport.numNotes = 0;
                if (! def.info.instrument) now_->process (block);
                else
                {
                    const auto began = std::chrono::steady_clock::now(); now_->process (block); const double budget = m / fs_, spent = std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count();
                    load_ += (float) ((1.0 - std::exp (-budget / 0.3)) * (spent / budget - load_)); cost.store (load_, std::memory_order_relaxed);
                }
                if (anyBeyond (a, m, kRunaway) || anyBeyond (b, m, kRunaway)) { fault (faults); ringDown (a, b, m); }
                else
                {
                    lastL_ = a[m - 1]; lastR_ = b[m - 1];
                    healthy_ = std::min (healthy_ + m, 1 << 30);
                    if (healthy_ > (int) (10.0 * fs_)) strikes_ = 0;
                    if (healthy_ > (int) (1.5 * fs_) && health.load (std::memory_order_relaxed) != Health::good) health.store (Health::good, std::memory_order_relaxed);
                }
            }
            if (! duck_.restsAt (1.0f))
                for (int i = 0; i < m; ++i) { const float g = shape (duck_.next()); a[i] *= g; b[i] *= g; }
            done += m;
        }
        const int late = now_->latencySamples();
        if (late != latencyNow.load (std::memory_order_relaxed)) latencyNow.store (std::max (0, late), std::memory_order_relaxed);
    }

    // Mutes for a quarter of a second, twice as long after every relapse. After
    // six in a row the block stays silent until somebody changes a setting.
    void fault (std::atomic<int>& faults) noexcept
    {
        faults.fetch_add (1, std::memory_order_relaxed);
        now_->reset();
        healthy_ = 0;
        mutedFor_ = (int) (0.25 * fs_) << std::min (strikes_, 5);
        stuck_ = ++strikes_ >= 6;
        health.store (stuck_ ? Health::givenUp : Health::broken, std::memory_order_relaxed);
    }

    // From the last good sample to silence in about two milliseconds.
    void ringDown (float* l, float* r, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            l[i] = lastL_ *= decay_;
            r[i] = lastR_ *= decay_;
        }
        if (std::abs (lastL_) < 1.0e-9f) lastL_ = 0.0f;
        if (std::abs (lastR_) < 1.0e-9f) lastR_ = 0.0f;
    }

    // Bypassed: goes on without input until the effect has nothing left to say.
    void drain (const float* l, const float* r, int n) noexcept
    {
        tailLeft_ = std::max (0, tailLeft_ - n);
        // An echo that feeds itself, or a sound that is held, never comes to an end: it is led out. What the effect holds stays in it for when it is switched on again.
        if (ringing_ && (ringsFor_ = std::min (ringsFor_ + n, 1 << 30)) > (int) (kRingsOn * fs_) && tail_.restsAt (1.0f)) tail_.glide (0.0f, (int) (kLedOut * fs_));
        // What is heard may not end before it is inaudible, nor between two slow repeats.
        const float quiet = ringing_ ? 1.0e-5f : 1.0e-4f;
        const double pause = ringing_ && ! tail_.restsAt (0.0f) ? 4.5 : 0.25;
        quietFor_ = peakOf (l, r, n) < quiet ? std::min (quietFor_ + n, 1 << 30) : 0;
        if (tailLeft_ == 0 && quietFor_ > (int) (pause * fs_) && ! blend_.moving() && ! input_.moving() && moving_ == 0 && ! switching_) { asleep_ = true; ringing_ = false; }
    }

    double fs_ = 48000.0;
    int fade_ = 480, steps_ = 180;
    float decay_ = 0.95f;

    int maxBlock_ = 512;
    std::vector<Knob> knobs_;

    // Written by the control thread while busy_ is false, read by the audio thread while it is true.
    std::vector<float> given_; std::atomic<Effect*> coming_ { nullptr }; std::atomic<bool> busy_ { false };
    bool refused_ = false; double rings_ = 0.0;     // control thread: it could not be made; and how long it sounds on
    Effect* now_ = nullptr; Effect* then_ = nullptr;
    Ramp begin_, over_, thenMix_, thenLevel_, thenDrive_, thenDuck_;
    uint32_t seen_ = 0;
    int moving_ = 0, untilStep_ = 0;
    bool switching_ = false;

    AlignDelay* line_ = nullptr;
    int lineLatency_ = 0;
    Ramp input_, blend_, mix_, level_, duck_, drive_;
    bool on_ = true, asleep_ = false, dryStays_ = false;
    int tailLeft_ = 0, quietFor_ = 0, ringsFor_ = 0;
    static constexpr double kRingsOn = 3.5, kLedOut = 2.5;     // seconds: a block that was switched off rings on, and is then faded
    bool ringing_ = false;              // switched off with trails, or on its way back
    Ramp tail_;                         // how much of the effect is heard meanwhile

    int sideRow_ = -1, sideWanted_ = -1;
    AlignDelay* sideLine_ = nullptr;
    Ramp sideGain_;

    int mutedFor_ = 0, strikes_ = 0, healthy_ = 0;
    bool stuck_ = false;
    float lastL_ = 0.0f, lastR_ = 0.0f;
};
} // namespace mr::engine
