// Swarm Engine: a composer that writes grains. Eleven rules decide on every onset or beat
// which piece of the recent past sounds next, how long, how fast and where; a pool of
// voices plays what they wrote. A room and a phrase recorder of one minute stand behind it.
#include "Parts.h"
#include "../delay/Space.h"

namespace mr::grain
{
namespace
{
// One minute of the finished sound: record, play, add, at six speeds.
class Phrase
{
public:
    void prepare (double fs) { tape_.prepare (fs, 60.1); longest_ = 60.0 * fs; seam_ = 0.006 * fs; gain_.prepare (fs, 5.0); add_.prepare (fs, 5.0); }
    void clear() noexcept    { tape_.reset(); length_ = place_ = 0.0; recording_ = false; asked_ = false; gain_.snap (0.0); add_.snap (0.0); }
    void set (bool record, bool play, double level, double speed) noexcept
    {
        speed_ = speed; add_.set (0.0);
        if (record && length_ > 0.0 && play) { add_.set (recording_ ? 0.0 : 1.0); }
        else if (record && ! asked_) { tape_.reset(); length_ = 0.0; recording_ = true; }
        if (! record && recording_) close();
        asked_ = record;
        gain_.set (play && ! recording_ && length_ > 0.0 ? level : 0.0);
        level_ = level; play_ = play;
    }
    bool running() const noexcept { return play_ && length_ > 0.0; }
    Pair next (Pair in) noexcept
    {
        if (recording_) { tape_.record (in, true); if (tape_.now() >= longest_) close(); }
        else tape_.record ({}, false);
        const double g = gain_.next(), a = add_.next();
        if (length_ <= 0.0 || g == 0.0) return {};
        Pair out = tape_.read (place_);
        if (place_ > length_ - seam_) out = blend (out, tape_.read (place_ - length_), rise ((place_ - length_ + seam_) / seam_));
        if (a > 0.0)
        {
            const double from = std::floor (place_), step = speed_ < 0.0 ? -1.0 : 1.0;
            for (double k = 0.0; k < std::abs (std::floor (place_ + speed_) - from); k += 1.0) tape_.overwrite (from + step * k, in * a, 1.0);
        }
        place_ += speed_;
        if (place_ >= length_) place_ -= length_;
        if (place_ < 0.0) place_ += length_;
        return out * g;
    }

private:
    void close() noexcept
    {
        recording_ = false; length_ = tape_.now(); place_ = 0.0;
        if (length_ < 4.0 * seam_) length_ = 0.0;
        gain_.set (play_ && length_ > 0.0 ? level_ : 0.0);
    }
    Memory<int16_t> tape_;
    Glide gain_, add_;
    double longest_ = 0.0, seam_ = 1.0, length_ = 0.0, place_ = 0.0, speed_ = 1.0, level_ = 1.0;
    bool recording_ = false, asked_ = false, play_ = true;
};

class Swarm : public EchoBlock
{
public:
    enum Param { algorithm, activity, repeats, shape, filter, space, mix, time, variation, hold, record, play, looplevel, loopspeed,
                 reverse, room, modrate, moddepth, resonance, level, note };
    enum Rule { speeds, sequence, slide, cloud, drone, onsets, shuffle, breakIn, arpeggio, taps, bentTaps };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return on (hold) || phrase_.running() ? kLongestTail : 4.0 + 16.0 * share (repeats); }

private:
    static constexpr int kVoices = 44, kChains = 16, kNotes = 16;
    // What a rule writes: a piece of the memory and how it is played.
    struct Cut
    {
        double place = 0.0, length = 4800.0, speed = 1.0, end = 0.0; // `end`: speed at the end, 0 = the same
        double gain = 1.0, pan = 0.0, cutoff = 0.0, q = 1.0;
        bool band = false, round = false; // round: an even window whatever the Shape
        int crush = 0;
    };
    struct Voice
    {
        Cut c; double age = -1.0, bend = 1.0, place = 0.0, speed = 1.0, attack = 0.5, release = 0.5;
        std::array<dsp::Svf, 2> svf; Pair kept; int left = 0;
    };
    struct Chain { Cut c; int left = 0; double due = 0.0, period = 0.0, fade = 1.0; };

    void setup() override
    {
        const double fs = sampleRate();
        memory_.prepare (fs, 14.0); onset_.prepare (fs); mixer_.prepare (fs); phrase_.prepare (fs); tank_.prepare (fs, 0.75);
        for (auto& d : sway_) d.prepare ((int) (0.02 * fs));
        for (auto* g : { &room_, &depth_, &dry_, &tone_ }) g->prepare (fs, 8.0);
        lfo_.prepare (fs);
    }
    void clear() noexcept override
    {
        memory_.reset(); onset_.reset(); phrase_.clear(); tank_.clear(); dice_.reset(); lfo_.reset();
        for (auto& v : voice_) v = {};
        for (auto& c : chain_) c = {};
        for (auto& d : sway_) d.reset();
        for (auto& f : low_) f.reset();
        notes_.fill (0.0); noteCount_ = step_ = bars_ = steps_ = 0; since_ = 1.0e9; pulse_.reset(); quiet_ = 0.0;
        last_ = {}; droneAt_ = -1.0; drone_ = droneDue_ = droneFrom_ = 0.0; cutLeft_ = 0; slow_ = 0.0; pattern_.fill (0);
    }
    void update (bool now) noexcept override
    {
        const double fs = sampleRate();
        const int rule = choice (algorithm);
        if (rule != rule_) { rule_ = rule; for (auto& c : chain_) c.left = 0; pulse_.reset(); steps_ = bars_ = 0; droneAt_ = -1.0; }
        beat_ = 0.001 * timeMs (time, note) * fs;
        act_ = share (activity); rep_ = share (repeats); kind_ = choice (variation);
        const double s = share (shape);
        attack_ = 0.03 + 0.92 * s; release_ = 0.98 - attack_;
        room_.to (share (space), now); depth_.to (0.5 * share (moddepth) * 0.012 * fs, now);
        lfo_.setRate (value (modrate));
        cutoff_ = value (filter); q_ = 0.7 * std::pow (16.0, share (resonance));
        for (auto& f : low_) f.set (fs, cutoff_, q_);
        tone_.to (atMax (filter) && atMin (resonance) ? 0.0 : 1.0, now);
        constexpr double seconds[] { 0.9, 1.8, 4.5, 9.0 }, damp[] { 9000.0, 3200.0, 6000.0, 4500.0 };
        const auto r = (size_t) choice (room);
        tank_.set (seconds[r], damp[r]);
        constexpr double trims[] { 1.25, 1.35, 1.25, 1.2, 1.2, 1.6, 1.6, 1.5, 1.6, 1.25, 1.5 };
        mixer_.set (share (mix), value (level), trims[rule_], now);
        constexpr double turns[] { 0.5, 1.0, 2.0, -0.5, -1.0, -2.0 };
        phrase_.set (on (record), on (play), value (looplevel) <= -59.9 ? 0.0 : dsp::dbToGain (value (looplevel)), turns[(size_t) choice (loopspeed)]);
        open_ = ! on (hold); back_ = on (reverse);
    }

    // --- playing ---------------------------------------------------------------------------
    static double travel (const Cut& c) noexcept
    {
        if (c.end <= 0.0 || std::abs (c.end - c.speed) < 1.0e-6) return c.speed * c.length;
        return c.length * (c.end - c.speed) / std::log (c.end / c.speed);
    }
    // The piece that ends `ago` samples before now.
    Cut past (double ago, double length, double speed = 1.0, double end = 0.0) const noexcept
    {
        Cut c; c.length = std::max (length, 0.004 * sampleRate()); c.speed = speed; c.end = end;
        c.place = memory_.now() - ago - travel (c) - memory_.margin();
        return c;
    }
    void launch (const Cut& c) noexcept
    {
        for (auto& v : voice_)
        {
            if (v.age >= 0.0) continue;
            v = {}; v.c = c; v.age = 0.0; v.place = c.place; v.speed = c.speed;
            v.bend = c.end > 0.0 ? std::pow (c.end / c.speed, 1.0 / c.length) : 1.0;
            if (back_) { v.place += travel (c); v.speed = -v.speed; }
            v.attack = c.round ? 0.5 : attack_; v.release = c.round ? 0.5 : release_;
            const double least = std::min (0.45, 0.002 * sampleRate() / c.length); // no window opens faster than 2 ms
            v.attack = std::max (v.attack, least); v.release = std::max (v.release, least);
            if (c.cutoff > 0.0) for (auto& f : v.svf) f.set (sampleRate(), c.cutoff, c.q);
            return;
        }
    }
    void repeat (const Cut& c, int times, double period, double fade) noexcept
    {
        for (auto& k : chain_) if (k.left <= 0) { k = { c, times, 0.0, period, fade }; return; }
    }
    Pair play1 (Voice& v) noexcept
    {
        const double x = v.age / v.c.length;
        if ((v.age += 1.0) >= v.c.length) v.age = -1.0;
        const double w = v.c.gain * rise (x / v.attack) * rise ((1.0 - x) / v.release);
        Pair s;
        if (v.c.crush > 0) { if (--v.left <= 0) { v.kept = memory_.exact ((int64_t) v.place); v.left = v.c.crush; } s = v.kept; }
        else if (std::abs (v.speed) > 1.3) s = blend (memory_.read (v.place), memory_.read (v.place - 0.5 * v.speed), 0.5);
        else s = memory_.read (v.place);
        v.place += v.speed; v.speed *= v.bend;
        if (v.c.cutoff > 0.0)
        {
            const auto a = v.svf[0].process (s.l), b = v.svf[1].process (s.r);
            s = v.c.band ? Pair { 1.6 * a.band, 1.6 * b.band } : Pair { a.low, b.low };
        }
        return panned (s * w, v.c.pan);
    }

    // --- the eleven rules -------------------------------------------------------------------
    double sweep() const noexcept { return 0.5 - 0.5 * std::cos (2.0 * kPi * slow_); }
    int crushed() noexcept { return std::max (2, (int) (sampleRate() / (2500.0 + 7000.0 * dice_.unit()))); }
    double noteAt (int back) const noexcept { return notes_[(size_t) ((noteCount_ - 1 - back + 16 * kNotes) % kNotes)]; }
    double glow() const noexcept { return open_ ? std::exp (-since_ / (sampleRate() * 0.5 * std::pow (24.0, rep_))) : 1.0; }

    void compose (bool hit) noexcept
    {
        const double T = beat_, fs = sampleRate();
        const double side = (step_ & 1) ? 0.7 : -0.7;
        const auto k4 = (size_t) (step_ & 3);
        switch (rule_)
        {
            case speeds:
            {
                if (! pulse_.step (0.5 * T)) return;
                constexpr double rate[4][4] { { 2, 1, 2, 1 }, { 0.5, 1, 0.5, 1 }, { 2, 2, 2, 2 }, { 0.5, 2, 1, 4 } }, size[] { 0.5, 0.25, 0.375, 0.1875 };
                Cut c = past (0.0, T * size[k4], rate[kind_][k4]);
                const int times = 2 + (int) std::lround (8.0 * act_ + 8.0 * rep_);
                c.pan = side; c.gain = 1.0 / std::sqrt (1.0 + 0.12 * times);
                repeat (c, times, 0.5 * c.length, 0.70 + 0.28 * rep_);
                break;
            }
            case sequence:
            {
                const double S = 0.25 * T;
                if (! pulse_.step (S)) return;
                if ((step_ & 7) == 0 && --bars_ < 0) { bars_ = (int) std::lround (7.0 * rep_); for (auto& p : pattern_) p = dice_.chance (0.12) ? -1 : dice_.pick (8); }
                const int slot = pattern_[(size_t) (step_ & 7)];
                if (kind_ >= 2 && act_ > 0.3 && k4 == 0) { Cut u = past (S, 4.0 * S, 0.5); u.round = true; u.gain = 0.6 * act_; if (kind_ == 3) u.crush = crushed(); launch (u); }
                if (slot < 0) break;
                Cut c = past (slot * S, S * (kind_ == 2 ? 2.2 : 1.05), kind_ == 1 && dice_.chance (0.2 + 0.7 * act_) ? 0.5 : 1.0);
                c.pan = 0.12 * (slot - 3.5) * 2.0;
                if (kind_ == 0 && dice_.chance (act_)) { c.cutoff = 300.0 * std::exp2 (4.0 * dice_.unit()); c.q = 2.5; }
                if (kind_ == 2) { c.cutoff = 250.0 * std::pow (24.0, sweep()); c.q = 3.0; }
                if (kind_ == 3 && dice_.chance (0.3 + 0.6 * act_)) c.crush = crushed();
                launch (c);
                break;
            }
            case slide:
            {
                const double len = T * (1.4 - act_);
                if (! pulse_.step (0.5 * len)) return;
                constexpr double from[] { 0.5, 2.0, 1.0, 0.5 }, to[] { 1.0, 0.5, 2.0, 2.0 };
                const bool other = kind_ == 3 && (step_ & 1);
                Cut c = other ? past (0.0, len, 2.0, 0.5) : past (0.0, len, from[kind_], to[kind_]);
                c.pan = side; c.gain = 0.75;
                repeat (c, 1 + (int) std::lround (5.0 * rep_), len, 0.75);
                break;
            }
            case cloud:
            {
                const double gap = dsp::lerp (0.045, 0.008, act_) * fs;
                if (! pulse_.step (gap * (0.6 + 0.8 * dice_.unit()))) return;
                const double len = (0.06 + 0.12 * dice_.unit()) * fs * (kind_ == 0 ? 1.5 : 1.0);
                const double rate = kind_ >= 2 && dice_.chance (0.5) ? (kind_ == 2 ? 2.0 : 0.5) : 1.0;
                Cut c = past (dice_.unit() * T * (kind_ == 0 ? 0.35 : 0.15 + 1.6 * act_), len, rate);
                c.pan = 0.95 * dice_.both(); c.gain = 1.5 / std::sqrt (1.0 + 0.13 * fs / gap);
                launch (c);
                break;
            }
            case drone:
            {
                const double base = 0.07 * fs;
                if (hit) { droneAt_ = memory_.now() + 0.02 * fs; droneDue_ = droneAt_ + 1.9 * base; }
                if (droneDue_ > 0.0 && memory_.now() >= droneDue_) { droneFrom_ = droneAt_; droneDue_ = 0.0; drone_ = 1.0; }
                if (drone_ < 1.0e-4) return;
                if (open_) drone_ *= std::exp (-1.0 / (fs * 0.4 * std::pow (40.0, rep_)));
                double u = base;
                if (kind_ == 0) u *= 1.0 - 0.75 * act_ * sweep();
                if (kind_ == 3) u *= 1.0 - 0.8 * act_ * std::min (1.0, 4.0 * onset_.level());
                if (! pulse_.step (0.5 * u)) return;
                Cut c; c.place = droneFrom_; c.length = u; c.round = true; c.gain = drone_; c.pan = 0.6 * side;
                if (kind_ == 1) { c.speed = 0.5; c.cutoff = 200.0 * std::pow (20.0, dsp::lerp (0.6, sweep(), act_)); c.q = 2.0; }
                if (kind_ == 2) { c.band = true; c.cutoff = 250.0 * std::exp2 (0.5 * dice_.pick (8)); c.q = 1.0 + 7.0 * act_; c.gain *= 1.4; }
                launch (c);
                break;
            }
            case onsets:
            {
                constexpr double part[] { 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
                const double S = T * part[(size_t) std::lround (4.0 * act_)];
                if (! pulse_.step (S)) return;
                Cut c; c.length = S * (kind_ == 1 ? 2.4 : 1.1);
                if (kind_ == 3 && step_ % 3 == 2) c.speed = 2.0;
                c.place = noteAt (kind_ >= 2 ? step_ % 4 : 0) + (kind_ == 1 ? 0.003 * fs * (step_ % 5) : 0.0);
                if (c.place + travel (c) > memory_.now() - memory_.margin()) c.place = noteAt (1);
                c.gain = glow(); c.pan = side;
                launch (c);
                break;
            }
            case shuffle:
            {
                const double S = 0.25 * T;
                if (hit && steps_ <= 0) { steps_ = 3 + (int) std::lround (13.0 * rep_); pulse_.reset (S); }
                if (! pulse_.step (S)) return;
                if (steps_ <= 0) return;
                --steps_;
                Cut c = past (dice_.pick (6) * S, S);
                c.pan = 0.8 * dice_.both();
                if (kind_ == 2) { c.length *= 1.8; c.round = true; c.cutoff = 400.0 * std::exp2 (3.0 * dice_.unit()); c.q = 2.0; }
                if (dice_.chance (0.25 + 0.7 * act_))
                {
                    if (kind_ == 1 || kind_ == 3) { constexpr double rate[] { 2.0, 0.5, 1.5, 4.0 }; const double s = rate[dice_.pick (4)]; const double p = c.pan; c = past (dice_.pick (3) * S, S, s); c.pan = p; }
                    if (kind_ == 3) c.crush = crushed();
                    if (kind_ == 0 || dice_.chance (0.4)) { c.length *= 0.25; repeat (c, 4, c.length, 0.92); break; }
                }
                launch (c);
                break;
            }
            case breakIn:
            {
                const double S = 0.5 * T;
                if (! pulse_.step (S)) return;
                if (! dice_.chance (0.2 + 0.8 * rep_)) break;
                cutLeft_ = (int) S;
                const int pieces = 2 << dice_.pick (act_ > 0.5 ? 3 : 2);
                constexpr double rate[] { 2.0, 0.5, 4.0, 1.5 };
                const double len = S / pieces, turn = kind_ == 0 || ! dice_.chance (0.4 + 0.6 * act_) ? 1.0 : rate[dice_.pick (4)];
                Cut c = past (dice_.pick (4) * len, len, turn);
                c.gain = 1.2;
                if (kind_ == 2) { c.cutoff = 300.0 * std::exp2 (4.0 * dice_.unit()); c.q = 4.0; }
                if (kind_ == 3) c.crush = crushed();
                repeat (c, pieces, len, kind_ == 2 ? 0.8 : 1.0);
                break;
            }
            case arpeggio:
            {
                const double S = 0.25 * T;
                if (! pulse_.step (S)) return;
                const int n = 2 + (int) std::lround (6.0 * act_);
                constexpr double rate[] { 1.0, 2.0, 1.5, 0.5 };
                Cut c; c.length = 1.25 * S; c.speed = kind_ == 1 ? rate[k4] : 1.0;
                c.place = noteAt (n - 1 - step_ % n);
                if (c.place + travel (c) > memory_.now() - memory_.margin()) c.place = noteAt (n);
                c.gain = glow(); c.pan = 0.8 * (2.0 * (step_ % n) / (n - 1.0) - 1.0);
                if (kind_ == 2) { c.cutoff = 300.0 * std::exp2 (4.5 * dice_.unit()); c.q = 3.0; }
                if (kind_ == 3) c.crush = crushed();
                launch (c);
                break;
            }
            default:
            {
                const double S = T / 6.0;
                if (! pulse_.step (S)) return;
                constexpr int grid[4][8] { { 4, 8, 12, 16, 2, 6, 10, 14 }, { 3, 4, 7, 8, 11, 12, 15, 16 }, { 2, 3, 5, 8, 10, 11, 13, 16 }, { 6, 7, 8, 12, 13, 14, 15, 16 } };
                const int n = tapCount();
                for (int t = 0; t < n; ++t)
                {
                    const int g = rule_ == taps ? grid[kind_][t] : grid[0][t];
                    const double ago = 0.125 * T * g, s = share (shape), far = g / 16.0;
                    Cut c; c.length = 2.0 * S; c.round = true; c.place = memory_.now() - ago;
                    c.gain = dsp::lerp (1.4 - 1.2 * far, 0.2 + 1.2 * far, s) / std::sqrt ((double) n);
                    c.pan = (t & 1) ? 0.8 : -0.8;
                    if (rule_ == bentTaps)
                    {
                        if (kind_ == 0) { c.cutoff = 250.0 + 9000.0 * std::min (1.0, 3.0 * onset_.level()); c.q = 3.0; }
                        if (kind_ == 1) { c.band = true; c.cutoff = 300.0 * std::exp2 (0.55 * t); c.q = 3.5; c.gain *= 1.5; }
                        if (kind_ == 2 || (kind_ == 3 && (t & 1)))
                        {
                            constexpr double rate[] { 2.0, 0.5, 1.5, 0.75 };
                            c.speed = kind_ == 3 ? 2.0 : rate[t & 3];
                            c.place -= std::max (0.0, c.speed - 1.0) * c.length;
                        }
                        if (kind_ == 3 && (t & 1)) c.gain *= 0.3 + 1.4 * sweep();
                    }
                    if (! open_) c.place = memory_.now() - ago - 2.0 * S + S * (step_ % 6);
                    launch (c);
                }
                break;
            }
        }
        ++step_;
    }
    int tapCount() const noexcept { return 1 + (int) std::lround (7.0 * act_); }

    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate();
        const double back = rule_ == cloud ? 0.6 * rep_ : (rule_ >= taps ? 0.9 * rep_ / std::sqrt ((double) tapCount()) : 0.0);
        for (int i = 0; i < n; ++i)
        {
            const Pair in { l[i], r[i] };
            bool hit = onset_.step (in);
            since_ += 1.0;
            // A sound that goes on without a new attack counts as a new note every two beats.
            quiet_ += 1.0;
            if (quiet_ > 2.0 * beat_ && onset_.sounding()) hit = true;
            if (hit) { notes_[(size_t) (noteCount_++ % kNotes)] = std::max (0.0, memory_.now() - 0.004 * fs); quiet_ = since_ = 0.0; }
            if (noteCount_ >= 1 << 20) noteCount_ -= 1 << 19;
            if (step_ >= 840 * 64) step_ -= 840 * 64;
            memory_.record (in + limit (last_ * back), open_);
            slow_ += 0.25 / beat_; slow_ -= std::floor (slow_);

            compose (hit && noteCount_ > 0);
            for (auto& c : chain_)
                if (c.left > 0 && (c.due -= 1.0) <= 0.0) { launch (c.c); c.c.gain *= c.fade; c.due += c.period; --c.left; }
            Pair wet;
            for (auto& v : voice_) if (v.age >= 0.0) wet += play1 (v);
            last_ = wet;

            if (const double t = tone_.next(); t > 0.0) wet = blend (wet, { low_[0].process (wet.l).low, low_[1].process (wet.r).low }, t);
            const double d = depth_.next(), m = lfo_.at(), m2 = lfo_.at (0.25);
            lfo_.advance();
            sway_[0].push (wet.l); sway_[1].push (wet.r);
            wet = { sway_[0].read (1.0 + d * (1.0 + m)), sway_[1].read (1.0 + d * (1.0 + m2)) };
            Pair hall; tank_.process (0.7 * wet.mid(), hall.l, hall.r);
            const double s = room_.next();
            wet = wet * std::min (1.0, 2.0 - 2.0 * s) + hall * std::min (1.0, 2.0 * s);

            dry_.set (cutLeft_ > 0 ? 0.0 : 1.0);
            if (cutLeft_ > 0) --cutLeft_;
            mixer_.mix (l[i], r[i], wet, dry_.next());
            const Pair again = phrase_.next ({ l[i], r[i] });
            l[i] += (float) again.l; r[i] += (float) again.r;
        }
    }

    Memory<int16_t> memory_;
    Onset onset_;
    Pulse pulse_;
    Mixer mixer_;
    Phrase phrase_;
    Dice dice_ { 0x71B2C39Du };
    delay::Tank<8> tank_;
    std::array<dsp::DelayLine, 2> sway_;
    std::array<dsp::Svf, 2> low_;
    dsp::Lfo lfo_;
    Glide room_, depth_, dry_, tone_;
    std::array<Voice, kVoices> voice_;
    std::array<Chain, kChains> chain_;
    std::array<double, kNotes> notes_ {};
    std::array<int, 8> pattern_ {};
    int rule_ = 0, kind_ = 0, noteCount_ = 0, step_ = 0, bars_ = 0, steps_ = 0, cutLeft_ = 0;
    double beat_ = 24000.0, act_ = 0.5, rep_ = 0.5, attack_ = 0.5, release_ = 0.5, cutoff_ = 20000.0, q_ = 0.7;
    double since_ = 0.0, quiet_ = 0.0, slow_ = 0.0, drone_ = 0.0, droneAt_ = 0.0, droneDue_ = 0.0, droneFrom_ = 0.0;
    bool open_ = true, back_ = false;
    Pair last_;
};
} // namespace

void addSwarm (Registry& r)
{
    EffectInfo i;
    i.id = "grain.swarm"; i.name = "Swarm Engine";
    i.reference = "Hologram Electronics Microcosm";
    i.note = "Eleven rules in four variations each write grains, micro loops, glitches and taps from the last seconds, with a room and a one-minute phrase recorder behind them. "
             "Our own design after the published controls and descriptions of the algorithms.";
    i.params = {
        choiceParam ("algorithm", "Algorithm", { "Loops: Speeds", "Loops: Sequence", "Loops: Slide", "Grains: Cloud", "Grains: Drone", "Grains: Note Echo",
                                                 "Glitch: Shuffle", "Glitch: Break In", "Glitch: Arpeggio", "Taps: Straight", "Taps: Bent" }, 0),
        percentParam ("activity", "Activity", 60.0), percentParam ("repeats", "Repeats", 50.0), percentParam ("shape", "Shape", 35.0),
        hertzParam ("filter", "Filter", 80.0, 20000.0, 20000.0, 0.35), percentParam ("space", "Space", 25.0), mixParam (50.0),
        timeParam ("time", "Time", 120.0, 2000.0, 500.0), choiceParam ("variation", "Variation", { "A", "B", "C", "D" }, 0),
        switchParam ("hold", "Hold", false), switchParam ("record", "Loop Record", false), switchParam ("play", "Loop Play", true),
        decibelParam ("looplevel", "Loop Level", -60.0, 6.0, 0.0),
        choiceParam ("loopspeed", "Loop Speed", { "Half", "Normal", "Double", "Half Reverse", "Reverse", "Double Reverse" }, 1),
        switchParam ("reverse", "Reverse", false), choiceParam ("room", "Room", { "Bright Room", "Dark Room", "Large Hall", "Ambient" }, 1),
        hertzParam ("modrate", "Mod Rate", 0.05, 10.0, 0.6, 0.35, true), percentParam ("moddepth", "Mod Depth", 10.0),
        percentParam ("resonance", "Resonance", 0.0), levelParam(), noteParam(),
    };
    addGrain<Swarm> (r, i);
}
} // namespace mr::grain
