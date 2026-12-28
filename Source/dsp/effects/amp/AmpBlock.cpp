// An amplifier as an effect: controls, oversampling, supply, switching without clicks, and
// a second channel only while left and right differ.
#include "Bound.h"
#include "Constants.h"
#include "Network.h"
#include "SecondSide.h"
#include "Supply.h"

#include "../../core/CircuitEffect.h"

#include <atomic>
#include <cstring>
#include <stdexcept>

namespace mr::amp
{
namespace
{
constexpr double kInternalRate = 192000.0;                  // four times 48 kHz; the same whatever the host runs at
// A guitar recorded at -18 dBFS then reaches the first tube at 0.22 V rms with peaks above 1 V, as
// strong pickups do. At the full 4.36 V of a pedal every first tube clips, and no amplifier cleans up.
constexpr double kInputVolts = 0.4 * kFullScaleVolts;
constexpr double kPreampVolts = 30.0;                       // preamp output that counts as full scale
constexpr double kHeaterVolts = 30.0e-6;                    // at the first grid with Hum at 5
constexpr int kControlInterval = 32;

class AmpBlock final : public Effect
{
public:
    explicit AmpBlock (const BlockData& data) : data_ (data), knobs_ ((size_t) data.numKnobs), wanted_ ((size_t) data.numKnobs, 0)
    {
        for (int i = 0; i < data.numKnobs; ++i)
        {
            const auto& k = data.knobs[i];
            auto& s = knobs_[(size_t) i];
            s.choice = k.choices != nullptr || k.unit == Unit::onOff;
            s.role = role (k);
            s.travel = travelOf (data, i);
            s.smooth.snap (s.travel.volume ? knobOfPot (s.travel, k.def) : k.def);
            wanted_[(size_t) i] = (int) k.def;
            if (s.role == Role::limiter) limiter_ = i;
        }
        for (int i = 0; i < data.numParts && limiter_ >= 0; ++i) if (const auto& p = data.parts[i]; p.control >= 0 && std::strcmp (data.knobs[(int) p.control].id, "master") == 0) { volume_ = p.control; volumeLaw_ = p.law; }
    }

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate;
        const double internal = kInternalRate * data_.oversampling / 4.0;
        factor_ = std::max (1, (int) std::lround (internal / 48000.0));
        while (factor_ > 1 && sampleRate * factor_ > 1.2 * internal) factor_ /= 2;
        for (auto& k : knobs_) k.smooth.prepare (sampleRate / kControlInterval, 12.0);
        fadeStep_ = 1.0 / std::max (1.0, 0.010 * sampleRate);
        glide_ = 1.0 - std::exp (-1.0 / (0.010 * sampleRate));
        blocker_ = 1.0 - std::exp (-2.0 * dsp::kPi * 5.0 / sampleRate);
        hold_ = std::exp (-1.0 / (0.030 * sampleRate)); press_ = 1.0 - std::exp (-kControlInterval / (0.005 * sampleRate)); let_ = 1.0 - std::exp (-kControlInterval / (0.150 * sampleRate));

        Network::Options options;
        options.watch = { data_.speaker, data_.preampOut };
        for (int i = 0; i < data_.numKnobs; ++i) if (knobs_[(size_t) i].role == Role::load) options.speakerParameter = i;
        double load = 8.0;
        hasTransformer_ = false;
        for (int i = 0; i < data_.numParts; ++i)
        {
            const auto& p = data_.parts[i];
            if (std::strcmp (p.ref, "RL") == 0) load = p.value;
            hasTransformer_ = hasTransformer_ || p.kind == Kind::transformer || p.kind == Kind::transformerSingle;
        }
        if (options.speakerParameter >= 0)
        {
            options.speakerOhm = load;
            options.fluxLimit = std::sqrt (2.0 * data_.ratedWatts * load) / (2.0 * dsp::kPi * (data_.bass ? 40.0 : 70.0));
        }
        auto& first = channels_[0].voices[0];
        first.network.prepare (data_, sampleRate * factor_, options);
        speaker_ = first.network.node (data_.speaker); preamp_ = first.network.node (data_.preampOut);
        reference_ = std::sqrt (2.0 * data_.ratedWatts * load);
        powerGain_ = dsp::dbToGain (data_.trimDb) / reference_;
        preampGain_ = dsp::dbToGain (data_.preampTrimDb) / kPreampVolts;

        // The supply, and the core of a single-ended transformer, which carries the idle current.
        std::vector<std::string> nodes;
        for (int i = 0; i < first.network.numSupplies(); ++i) nodes.push_back (first.network.supplyName (i));
        first.supply.prepare (data_, sampleRate, nodes);

        findOperatingPoints (first);
        fresh_ = first;
        for (auto& c : channels_) for (auto& v : c.voices) if (&v != &first) v = first;
        // Copies share the plan of the network, so that copying one side to the other later frees nothing.
        if (data_.second != nullptr) { sides_[0].prepare (*data_.second, sampleRate, factor_); sides_[1] = sides_[0]; }
        ready_ = true;
        reset();
    }

    void reset() noexcept override
    {
        if (! ready_) return;
        for (auto& k : knobs_) k.smooth.snap (k.smooth.target());
        for (auto& c : channels_)
        {
            c.live = 0; c.fade = 0.0; c.fading = false; c.over.setFactor (factor_); c.over.reset(); c.steady = 0.0;
            c.down.setFactor (factor_); c.down.reset(); c.tapped = 0.0;
            c.loud = c.pressed = c.turned = 0.0;
        }
        auto& c = channels_[0];
        auto& v = c.voices[0];
        v = fresh_;                                          // also forgets where the solver stood
        for (auto& k : knobs_) k.applied = -1.0;
        applySwitches (v);
        applyKnobs (v);
        begin (v);
        for (auto& k : knobs_) k.applied = k.smooth.value();
        channels_[1] = c;
        level_ = dsp::dbToGain (value (Role::level, 0.0));
        counter_ = 0; hum_ = 0.0; stereo_ = false; quiet_ = 0; loudest_ = 0.0f;
        if (data_.second == nullptr) return;
        steerSweep();
        for (size_t s = 0; s < 2; ++s) { sides_[s].reset(); wet_[s] = wetWanted_[s]; filling_[s] = wet_[s] > 0.0 ? 0 : -1; }
    }

    void setParameter (int index, float value) noexcept override
    {
        auto& k = knobs_[(size_t) index];
        if (k.choice) wanted_[(size_t) index] = (int) std::lround (value);
        k.smooth.set (value);
    }

    void process (Block& b) noexcept override
    {
        if (! ready_) return;
        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
        if (! same && ! stereo_) { channels_[1] = channels_[0]; sides_[0] = sides_[1]; } // same sizes: copies without allocating
        stereo_ = ! same;
        if (asleep (b)) return;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0) { counter_ = kControlInterval; control(); }
            hum_ += PowerSupply::kMainsHz / fs_; if (hum_ >= 1.0) hum_ -= 1.0;
            const double heater = humLevel_ > 0.0 ? humLevel_ * kHeaterVolts * (std::sin (2.0 * dsp::kPi * hum_) + 0.2 * std::sin (6.0 * dsp::kPi * hum_)) : 0.0;
            level_ += glide_ * (levelWanted_ - level_);
            float l = run (channels_[0], b.left[i], heater);
            float r = stereo_ ? run (channels_[1], b.right[i], heater) : l;
            if (data_.second != nullptr) spread (l, r);
            b.left[i] = boundedOutput (l); b.right[i] = boundedOutput (r);
            loudest_ = std::max (loudest_, std::max (std::abs (b.left[i]), std::abs (b.right[i])));
        }
    }

    double tailSeconds() const noexcept override { return 0.6; }

    // Voltage of the first supply node, which shows how far it sags, and what the limiter takes away.
    int numReadouts() const noexcept override              { return (data_.supply.node != nullptr ? 1 : 0) + (limiter_ >= 0 ? 1 : 0); }
    const char* readoutName (int i) const noexcept override { return isLimiter (i) ? "Gain reduction" : "Supply V"; }
    float readout (int i) const noexcept override          { return (isLimiter (i) ? shownPressed_ : shownVolts_).load (std::memory_order_relaxed); }

private:
    // Nothing comes in, nothing goes out and nobody turns a knob: then nothing has to be solved.
    // Everything stays where it is until the next note.
    bool asleep (Block& b) noexcept
    {
        float most = 0.0f;
        for (int i = 0; i < b.numSamples; ++i) most = std::max (most, std::max (std::abs (b.left[i]), std::abs (b.right[i])));
        bool still = most < 1.0e-7f && humLevel_ == 0.0 && loudest_ < 3.0e-6f && ! channels_[0].fading && ! channels_[1].fading;
        for (size_t i = 0; i < knobs_.size() && still; ++i) still = knobs_[i].choice || (! knobs_[i].smooth.moving() && knobs_[i].applied == knobs_[i].smooth.target());
        for (int c = 0; c < 2 && still; ++c) { const auto& ch = channels_[(size_t) c]; const auto& live = ch.voices[(size_t) ch.live]; still = live.powered == powerWanted() && ! switchesChanged (live); }
        quiet_ = still ? std::min (quiet_ + b.numSamples, 1 << 28) : 0;
        loudest_ = 0.0f;
        if (quiet_ < (int) (1.5 * fs_)) return false;
        std::fill_n (b.left, b.numSamples, 0.0f); std::fill_n (b.right, b.numSamples, 0.0f);
        return true;
    }

    bool isLimiter (int i) const noexcept { return limiter_ >= 0 && i == (data_.supply.node != nullptr ? 1 : 0); }

    enum class Role : unsigned char { circuit, limiter, master, powerAmp, sag, ripple, hum, bias, biasShift, level, load, chorus, speed, depth };
    struct KnobState { bool choice = false; Travel travel; Role role = Role::circuit; dsp::Smoother smooth; double applied = -1.0; };

    // One amplifier with its supply.
    struct Voice
    {
        Network network;
        PowerSupply supply;
        double volts[PowerSupply::kMaxNodes] {}, move[PowerSupply::kMaxNodes] {};
        int point = 0;                                       // operating point, see points_
        bool powered = true;                                 // false: ends at the preamp output
        double rest = 0.0;                                   // steady voltage there
    };
    // Two voices, because a switch moves the operating point: the new position starts from
    // its own steady state and is faded in while the old one plays on.
    struct Channel
    {
        std::array<Voice, 2> voices;
        int live = 0;
        bool fading = false;
        double fade = 0.0, steady = 0.0;                     // steady: slow part of the output
        dsp::Oversampler over;
        dsp::Oversampler down;                               // of the preamplifier's output, for the second loudspeaker
        double tapped = 0.0;
        double loud = 0.0, pressed = 0.0, turned = 0.0;      // the limiter: peak of the output in volts, its reduction in dB, and what the network has of it
        long long failures = 0;                              // of the live voice until the last look
    };

    static Role role (const Knob& k) noexcept
    {
        const auto is = [&k] (const char* s) { return std::strcmp (k.id, s) == 0; };
        if (is ("masterVolume")) return Role::master;
        if (is ("powerAmp")) return Role::powerAmp;
        if (is ("sag")) return Role::sag;
        if (is ("ripple")) return Role::ripple;
        if (is ("hum")) return Role::hum;
        if (is ("biasShift")) return Role::biasShift;
        if (is ("load")) return Role::load;
        if (is ("compression")) return Role::limiter;
        if (is ("chorus")) return Role::chorus;
        if (is ("chorusSpeed")) return Role::speed;
        if (is ("chorusDepth")) return Role::depth;
        // An amplifier may have a control of its own with one of these names.
        if (is ("biasTrim") || (is ("bias") && k.choices == nullptr)) return Role::bias;
        if (k.unit == Unit::decibel) return Role::level;
        return Role::circuit;
    }

    double value (Role r, double otherwise) const noexcept { for (const auto& k : knobs_) if (k.role == r) return k.smooth.value(); return otherwise; }
    bool onOff (Role r, bool otherwise) const noexcept { for (size_t i = 0; i < knobs_.size(); ++i) if (knobs_[i].role == r) return wanted_[i] != 0; return otherwise; }

    // --- operating points of all switch positions, solved in prepare()
    struct Point { std::vector<double> volts; PowerSupply::Point supply; };
    void findOperatingPoints (Voice& v)
    {
        auto& n = v.network;
        switches_.clear();
        for (int i = 0; i < data_.numKnobs; ++i)
        {
            if (! knobs_[(size_t) i].choice || ! n.movesOperatingPoint (i)) continue;
            int count = 2;
            if (data_.knobs[i].choices != nullptr) { count = 1; for (const char* s = data_.knobs[i].choices; *s != 0; ++s) if (*s == '|') ++count; }
            switches_.push_back ({ i, count });
        }
        int total = 1;
        for (const auto& s : switches_) total *= s.count;
        points_.assign ((size_t) total, {});
        std::vector<double> guess;
        for (int k = 0; k < total; ++k)
        {
            int rest = k;
            for (const auto& s : switches_) { n.setSwitch (s.param, rest % s.count); rest /= s.count; }
            n.refresh();
            auto& p = points_[(size_t) k];
            p.volts = guess;
            if (! n.solveDc (p.volts)) { p.volts.clear(); if (! n.solveDc (p.volts)) throw std::runtime_error (std::string (data_.id) + ": no operating point"); }
            guess = p.volts;
            n.start (p.volts);
            for (int i = 0; i < 4; ++i) n.step (0.0, true);
            n.supplyCurrents (p.supply.amps.data());
            for (int i = 0; i < n.numSupplies(); ++i) p.supply.volts[(size_t) i] = p.volts[(size_t) n.supplyNode (i)];
            const auto& s = data_.supply;
            p.supply.sourceOhm = s.switchParam >= 0 && n.switchOf (s.switchParam) == 0 ? s.sourceOhmOther : s.sourceOhm;
            v.supply.calibrate (p.supply);
        }
    }
    int pointOf (const Network& n) const noexcept
    {
        int p = 0, scale = 1;
        for (const auto& s : switches_) { p += scale * std::clamp (n.switchOf (s.param), 0, s.count - 1); scale *= s.count; }
        return p;
    }

    void applySwitches (Voice& v) noexcept
    {
        for (size_t i = 0; i < knobs_.size(); ++i)
            if (movesNetwork (knobs_[i])) v.network.setSwitch ((int) i, wanted_[i]);
        v.network.refresh();
    }
    bool switchesChanged (const Voice& v) const noexcept
    {
        for (size_t i = 0; i < knobs_.size(); ++i)
            if (movesNetwork (knobs_[i]) && v.network.switchOf ((int) i) != wanted_[i]) return true;
        return false;
    }
    static bool movesNetwork (const KnobState& k) noexcept { return k.choice && k.role != Role::powerAmp && k.role != Role::chorus; }

    // Starts a voice from the steady state of its switch positions.
    void begin (Voice& v) noexcept
    {
        v.point = pointOf (v.network);
        const auto& p = points_[(size_t) v.point];
        v.powered = powerWanted();
        v.network.playUpTo (v.powered ? -1 : preamp_);
        v.network.start (p.volts);
        v.supply.use (p.supply);
        v.supply.start();
        v.rest = p.volts[(size_t) preamp_];
        for (int i = 0; i < v.network.numSupplies(); ++i) { v.volts[i] = p.supply.volts[(size_t) i]; v.move[i] = 0.0; }
    }

    // The other voice takes the new switch positions, starting from the sound of this one.
    void change (Channel& c) noexcept
    {
        const auto& old = c.voices[(size_t) c.live];
        auto& v = c.voices[(size_t) (1 - c.live)];
        v = old;
        applySwitches (v);
        v.point = pointOf (v.network);
        const auto& from = points_[(size_t) old.point]; const auto& to = points_[(size_t) v.point];
        v.network.shift (old.network, from.volts, to.volts);
        v.supply.use (to.supply);
        v.supply.shift (old.supply);
        v.rest = to.volts[(size_t) preamp_];
        for (int i = 0; i < v.network.numSupplies(); ++i) v.volts[i] += to.supply.volts[(size_t) i] - from.supply.volts[(size_t) i];
        v.powered = powerWanted();
        v.network.playUpTo (v.powered ? -1 : preamp_);
        c.fading = true; c.fade = 0.0;
    }
    bool powerWanted() const noexcept { return onOff (Role::powerAmp, true); }

    void applyKnobs (Voice& v) noexcept
    {
        for (size_t i = 0; i < knobs_.size(); ++i)
        {
            auto& k = knobs_[i];
            if (k.choice || k.applied == k.smooth.value()) continue;
            const double x = k.smooth.value();
            switch (k.role)
            {
                case Role::circuit:   v.network.setPosition ((int) i, (k.travel.volume ? potOfKnob (k.travel, x) : x) / 10.0); break;
                case Role::master:    v.network.setMaster (lawFraction (Law::audio15, x / 10.0)); break;
                case Role::sag:       v.supply.setSag (x / 5.0); break;
                case Role::ripple:    v.supply.setRipple (x / 5.0); break;
                case Role::bias:      v.network.setIdleCurrent (0.5 + 0.1 * x); break;
                case Role::biasShift: v.network.setGridCharge (x / 5.0); break;
                default: break;
            }
        }
        v.network.refresh();
    }

    void control() noexcept
    {
        bool moved = false;
        for (auto& k : knobs_)
        {
            if (k.choice) continue;
            if (k.smooth.moving()) k.smooth.next(); else k.smooth.snap (k.smooth.target());
            moved = moved || k.applied != k.smooth.value();
        }
        if (moved)
        {
            for (int c = 0; c < (stereo_ ? 2 : 1); ++c)
            {
                auto& ch = channels_[(size_t) c];
                applyKnobs (ch.voices[(size_t) ch.live]);
                if (ch.fading) applyKnobs (ch.voices[(size_t) (1 - ch.live)]);
            }
            for (auto& k : knobs_) k.applied = k.smooth.value();
        }
        for (int c = 0; c < (stereo_ ? 2 : 1); ++c)
        {
            auto& ch = channels_[(size_t) c];
            const auto& live = ch.voices[(size_t) ch.live];
            // One step without a solution now and then is nothing. Many are a network that has lost its way, and slow.
            const long long failures = live.network.stats().failures, more = failures - ch.failures;
            ch.failures = failures;
            if (more > kControlInterval) { restart (ch); continue; }
            if (! ch.fading && (live.powered != powerWanted() || switchesChanged (live))) change (ch);
        }
        if (limiter_ >= 0 && volume_ >= 0) { for (int c = 0; c < (stereo_ ? 2 : 1); ++c) limit (channels_[(size_t) c], moved); shownPressed_.store ((float) (stereo_ ? std::max (channels_[0].pressed, channels_[1].pressed) : channels_[0].pressed), std::memory_order_relaxed); }
        levelWanted_ = dsp::dbToGain (value (Role::level, 0.0));
        if (data_.second != nullptr) steerSweep();
        // In proportion up to the normal amount at 5, then steeply up to a badly wired heater.
        const double hum = value (Role::hum, 0.0);
        humLevel_ = hum / 5.0 * std::pow (10.0, 0.34 * std::max (0.0, hum - 5.0));
        auto& live = channels_[0].voices[(size_t) channels_[0].live];
        shownVolts_.store ((float) live.volts[0], std::memory_order_relaxed);
    }

    // The limiter in front of the power section: it turns the master down as far as the loudness of the output asks for.
    // At 0 it is out of the way; every number brings its threshold 2.4 dB further below full power.
    void limit (Channel& c, bool moved) noexcept
    {
        const double knob = knobs_[(size_t) limiter_].smooth.value(), over = dsp::gainToDb (c.loud / reference_ + 1.0e-9) + c.pressed + 2.4 * knob;
        const double want = knob <= 0.0 || ! c.voices[(size_t) c.live].powered || over <= -3.0 ? 0.0 : over >= 3.0 ? kSlope * over : kSlope * (over + 3.0) * (over + 3.0) / 12.0;
        c.pressed += (want > c.pressed ? press_ : let_) * (want - c.pressed);
        if (want == 0.0 && c.pressed < 0.01) c.pressed = 0.0;
        if (! (moved && c.pressed > 0.0) && std::abs (c.pressed - c.turned) < (c.pressed == 0.0 ? 1.0e-9 : 0.02)) return;
        c.turned = c.pressed;
        const auto& k = knobs_[(size_t) volume_];
        const double at = (k.travel.volume ? potOfKnob (k.travel, k.smooth.value()) : k.smooth.value()) / 10.0, part = lawFraction (volumeLaw_, at) * dsp::dbToGain (-c.pressed);
        const double turned = volumeLaw_ == Law::audio15 ? (part < 0.15 ? part / 0.3 : 0.5 + (part - 0.15) / 1.7) : part;
        for (int v = 0; v < (c.fading ? 2 : 1); ++v) { auto& n = c.voices[(size_t) (v == 0 ? c.live : 1 - c.live)].network; n.setPosition (volume_, c.pressed == 0.0 ? at : turned); n.refresh(); }
    }

    double play (Voice& v, double volts, bool last) noexcept
    {
        const int count = v.network.numSupplies();
        for (int i = 0; i < count; ++i) { v.volts[i] += v.move[i]; v.network.moveSupply (i, v.volts[i]); }
        v.network.step (volts, last);
        return v.powered ? powerGain_ * v.network.voltage (speaker_) : preampGain_ * (v.network.voltage (preamp_) - v.rest);
    }
    // One host sample of supply: the network reaches the new voltages over its steps.
    void feed (Voice& v) noexcept
    {
        const int count = v.network.numSupplies();
        if (count == 0) return;
        double amps[PowerSupply::kMaxNodes], volts[PowerSupply::kMaxNodes];
        // A power section that is not played still draws its idle current.
        const double* drawn = amps;
        if (v.powered) v.network.supplyCurrents (amps); else drawn = points_[(size_t) v.point].supply.amps.data();
        v.supply.step (drawn, volts);
        for (int i = 0; i < count; ++i) v.move[i] = (volts[i] - v.volts[i]) / factor_;
    }

    // --- second loudspeaker: Vibrato, Off, Chorus. The knobs act on the vibrato, the
    // chorus of the original has one fixed speed and depth.
    void steerSweep() noexcept
    {
        int mode = 1;
        for (size_t i = 0; i < knobs_.size(); ++i) if (knobs_[i].role == Role::chorus) mode = wanted_[i];
        wetWanted_[0] = mode == 0 ? 1.0 : 0.0;               // the first side stays plain with the chorus
        wetWanted_[1] = mode == 1 ? 0.0 : 1.0;
        if (mode == 1) return;
        const double hz = mode == 0 ? SecondSide::vibratoHz (value (Role::speed, 5.0)) : SecondSide::kChorusHz;
        for (auto& s : sides_) s.setSweep (hz, mode == 0 ? value (Role::depth, 5.0) / 10.0 : 1.0);
        master_ = lawFraction (Law::audio15, value (Role::master, 10.0) / 10.0);
    }
    void spread (float& l, float& r) noexcept
    {
        for (size_t s = 0; s < 2; ++s)
        {
            // A line that was asleep fills up before anything of it is heard.
            if (wet_[s] == 0.0 && wetWanted_[s] == 0.0) { filling_[s] = -1; continue; }
            if (filling_[s] < 0) { if (s == 1 || stereo_) sides_[s].reset(); filling_[s] = (int) (0.012 * fs_); }
            if (filling_[s] > 0) { --filling_[s]; continue; }
            const double way = wetWanted_[s] - wet_[s];
            wet_[s] = std::abs (way) <= fadeStep_ ? wetWanted_[s] : wet_[s] + (way > 0.0 ? fadeStep_ : -fadeStep_);
        }
        if (filling_[1] < 0) return;
        const bool powered = channels_[0].voices[(size_t) channels_[0].live].powered;
        const auto play = [&] (SecondSide& side, const Channel& c, double plain, double share)
        {
            const double y = side.play (c.tapped, master_, powered) * (powered ? powerGain_ : preampGain_) * level_;
            if (! (std::abs (y) < kBroken)) { side.reset(); return 0.0; }
            return plain + share * (y - plain);
        };
        const double plainLeft = l, plainRight = r;
        const double right = play (sides_[1], channels_[stereo_ ? 1u : 0u], plainRight, wet_[1]);
        // With the same signal on both sides one line serves both.
        if (wet_[0] > 0.0) l = (float) (stereo_ ? play (sides_[0], channels_[0], plainLeft, wet_[0]) : plainLeft + wet_[0] * (right - plainRight) / wet_[1]);
        r = (float) right;
    }

    // Should a network ever lose its way: back to the steady state.
    void restart (Channel& c) noexcept
    {
        begin (c.voices[(size_t) c.live]);
        c.over.reset(); c.down.reset();
        c.fading = false; c.fade = 0.0; c.steady = 0.0;
    }

    float run (Channel& c, float x, double heater) noexcept
    {
        auto& live = c.voices[(size_t) c.live];
        auto& other = c.voices[(size_t) (1 - c.live)];
        feed (live);
        if (c.fading) feed (other);
        int step = 0;
        double taps[8] {};
        const double y = c.over.process (x * kInputVolts, [&] (double in)
        {
            double& tap = taps[step];
            const bool last = ++step == factor_;
            const double a = play (live, in + heater, last);
            tap = live.network.voltage (preamp_) - live.rest;
            if (! c.fading) return a;
            const double b = play (other, in + heater, last);
            tap += c.fade * (other.network.voltage (preamp_) - other.rest - tap);
            return a + c.fade * (b - a);
        });
        if (data_.second != nullptr) { step = 0; c.tapped = c.down.process (0.0, [&] (double) { return taps[step++]; }); }
        if (c.fading && (c.fade += fadeStep_) >= 1.0) { c.fading = false; c.fade = 0.0; c.live = 1 - c.live; }
        // Slow shifts stay behind: of a plate that serves as preamp output, and of transistor
        // outputs that clip one half of the wave sooner. A transformer passes none.
        c.steady += blocker_ * (y - c.steady);
        const double raw = c.voices[(size_t) c.live].powered && hasTransformer_ ? y : y - c.steady;
        if (limiter_ >= 0) c.loud = std::max (std::min (std::abs (raw) / powerGain_, 1.0e4), c.loud * hold_);
        if (! (std::abs (raw) < kBroken)) { restart (c); return 0.0f; } // also what is no number
        return boundedOutput (bounded (raw) * level_);
    }

    struct SwitchInfo { int param, count; };

    const BlockData& data_;
    double fs_ = 48000.0;
    int factor_ = 4, counter_ = 0;
    int speaker_ = 0, preamp_ = 0;
    double reference_ = 1.0, powerGain_ = 1.0, preampGain_ = 1.0;
    double fadeStep_ = 0.0, glide_ = 1.0, blocker_ = 0.0;
    double level_ = 1.0, levelWanted_ = 1.0, hum_ = 0.0, humLevel_ = 0.0;
    int quiet_ = 0;                                          // samples without a sound, see asleep()
    float loudest_ = 0.0f;                                   // of the last block
    bool ready_ = false, stereo_ = false, hasTransformer_ = true;
    std::vector<KnobState> knobs_;
    std::vector<int> wanted_;                                // positions of the switches
    std::vector<SwitchInfo> switches_;                       // those that move the operating point
    std::vector<Point> points_;
    std::array<Channel, 2> channels_;
    Voice fresh_;                                            // as prepare() left it
    std::array<SecondSide, 2> sides_;                        // of a stereo combo
    double wet_[2] { 0.0, 0.0 }, wetWanted_[2] { 0.0, 0.0 }, master_ = 1.0;
    int filling_[2] { -1, -1 };                              // samples until the delay line is full, -1: asleep
    static constexpr double kSlope = 1.0 - 1.0 / 6.0;        // of the limiter: 6:1
    int limiter_ = -1, volume_ = -1;                         // its knob, and the master control it works on
    Law volumeLaw_ = Law::audio15;
    double hold_ = 0.0, press_ = 0.0, let_ = 0.0;
    std::atomic<float> shownVolts_ { 0.0f }, shownPressed_ { 0.0f };
};
} // namespace

const BlockData* findBlock (const char* id)
{
    for (const Table t : { tableOne(), tableTwo(), tableThree() }) for (int i = 0; i < t.size; ++i) if (std::strcmp (t.blocks[i].id, id) == 0) return &t.blocks[i];
    return nullptr;
}

Travel travelOf (const BlockData& data, int knob) noexcept
{
    const char* id = data.knobs[knob].id; bool named = false; for (const char* n : { "volume", "gain", "drive", "lead" }) named = named || std::strncmp (id, n, std::strlen (n)) == 0;
    const bool slow = std::strstr (data.id, "top-boost") != nullptr || std::strstr (data.id, "amp.stadium") != nullptr;
    if (named) for (int i = 0; i < data.numParts; ++i) if (const auto& p = data.parts[i]; p.control == knob && ! p.inverse && (p.law == Law::audio15 || (slow && (p.law == Law::audio10 || p.law == Law::linear)))) return { true, p.law, slow && p.law != Law::linear ? 900.0 : 81.0 };
    return {};
}
double potOfKnob (const Travel& t, double knob) noexcept
{
    const double y = (std::pow (t.base, std::clamp (knob, 0.0, 10.0) / 10.0) - 1.0) / (t.base - 1.0);
    return 10.0 * (t.law == Law::linear ? y : t.law == Law::audio10 ? std::log (1.0 + 80.0 * y) / std::log (81.0) : y < 0.15 ? y / 0.3 : 0.5 + (y - 0.15) / 1.7);
}
double knobOfPot (const Travel& t, double pot) noexcept { return 10.0 * std::log (1.0 + (t.base - 1.0) * lawFraction (t.law, pot / 10.0)) / std::log (t.base); }
float knobFor (const std::string& effectId, const std::string& paramId, float pot)
{
    if (const auto* data = effectId.rfind ("amp.", 0) == 0 ? findBlock (effectId.c_str()) : nullptr) for (int k = 0; k < data->numKnobs; ++k) if (paramId == data->knobs[k].id) if (const auto t = travelOf (*data, k); t.volume) return (float) (std::round (10.0 * knobOfPot (t, pot)) / 10.0);
    return pot;
}

void addBlocks (Registry& registry, Table table)
{
    for (int i = 0; i < table.size; ++i)
    {
        const BlockData& data = table.blocks[i];
        EffectInfo info;
        info.id = data.id; info.name = data.name; info.category = "Amp"; info.reference = data.reference; info.note = data.note; info.method = data.method;
        for (int k = 0; k < data.numKnobs; ++k)
        {
            const Knob& knob = data.knobs[k];
            ParamSpec p;
            p.id = knob.id; p.name = knob.name; p.unit = knob.unit; const auto travel = travelOf (data, k); p.def = travel.volume ? (float) (std::round (10.0 * knobOfPot (travel, knob.def)) / 10.0) : knob.def;
            p.min = 0.0f; p.max = 10.0f;
            if (knob.unit == Unit::onOff) p.max = 1.0f;
            if (knob.unit == Unit::decibel) { p.min = -60.0f; p.max = 20.0f; }
            if (knob.choices != nullptr)
            {
                std::string word;
                for (const char* s = knob.choices;; ++s) if (*s == '|' || *s == 0) { p.choices.push_back (word); word.clear(); if (*s == 0) break; } else word += *s;
                p.max = (float) (p.choices.size() - 1);
            }
            info.params.push_back (std::move (p));
        }
        registry.add ({ std::move (info), [&data] { return std::make_unique<AmpBlock> (data); } });
    }
}
} // namespace mr::amp
