#include "LaneAmp.h"

#include "Bound.h"
#include "Constants.h"
#include "Network.h"
#include "Supply.h"

#include "../reverb/Springs.h"
#include "../../core/CircuitEffect.h"

#include <atomic>
#include <cstring>
#include <stdexcept>

namespace mr::amp::lane
{
namespace
{
constexpr double kInternalRate = 192000.0, kInputVolts = 0.4 * kFullScaleVolts, kPreampVolts = 30.0, kHeaterVolts = 30.0e-6; // as in AmpBlock.cpp
constexpr int kControlInterval = 32;

// A tube at its place on the load line: volts at the plate for volts at the grid, both against rest.
class Line
{
public:
    void set (const Stage& s)
    {
        const auto* t = findTube (s.tube); if (t == nullptr) throw std::runtime_error (std::string (s.tube) + " is not listed");
        const auto amps = [t] (double grid, double plate) { plate = std::max (plate, 1.0e-3); const double e = plate / t->kp * std::log1p (std::exp (std::min (60.0, t->kp * (1.0 / t->mu + grid / std::sqrt (t->kvb + plate * plate))))); return 2.0 * std::pow (e, t->ex) / t->kg1; };
        double lo = -40.0, hi = 0.0;                                        // the grid that draws the current which makes it
        for (int i = 0; i < 60; ++i) { const double g = 0.5 * (lo + hi), i0 = -g / s.cathode, p = s.supply - i0 * s.direct + g; (amps (g, p) > i0 ? hi : lo) = g; }
        const double rest = 0.5 * (lo + hi), i0 = -rest / s.cathode, plate = s.supply - i0 * s.direct + rest;
        for (int k = 0; k < kSize; ++k)
        {
            const double e = (k - kHalf) * kStep + rest, grid = e > -0.4 ? -0.4 + 0.5 * std::tanh ((e + 0.4) / 0.5) : e;        // it does not go far above the cathode
            double a = 0.0, b = 3.0 * s.supply;
            for (int i = 0; i < 50; ++i) { const double p = 0.5 * (a + b); (amps (grid, p) > i0 + (plate - p) / s.load ? b : a) = p; }
            y_[(size_t) k] = 0.5 * (a + b) - plate;
        }
    }
    double at (double x) const noexcept { const double p = std::clamp (x / kStep + kHalf, 0.0, kSize - 1.001); const int i = (int) p; return y_[(size_t) i] + (p - i) * (y_[(size_t) i + 1] - y_[(size_t) i]); }
private:
    static constexpr int kSize = 1025, kHalf = 512; static constexpr double kStep = 0.0625;
    std::array<double, kSize> y_ {};
};

// The two sides of the signal are copied when the second one is needed; a chamber takes the state of the other without allocating.
struct Room
{
    std::unique_ptr<Chamber> of;
    Room() = default; Room (const Room&) {}
    Room& operator= (const Room& o) { if (of != nullptr && o.of != nullptr && this != &o) of->take (*o.of); return *this; }
};

class Springs
{
public:
    void prepare (const Tank& t, double fs)
    {
        if (t.make != nullptr) { room_.of = t.make(); room_.of->prepare (fs); return; }
        tank_ = &t; driver_.set (t.driver); if (t.recovery.tube != nullptr) behind_.set (t.recovery);
        double longest = 0.0; reverb::Coil coils[3]; for (int i = 0; i < t.count; ++i) { coils[i] = { t.springs[i].seconds, t.springs[i].transition }; longest = std::max (longest, t.springs[i].seconds); }
        bank_.prepare (fs, longest + 0.002, t.count); bank_.set (coils, t.count); bank_.decay (t.seconds, t.bass, t.treble); bank_.settle();
        low_ = 1.0 - std::exp (-2.0 * dsp::kPi * t.low / fs); coil_ = 1.0 - std::exp (-2.0 * dsp::kPi * t.coil / fs); under_ = 1.0 - std::exp (-2.0 * dsp::kPi * 90.0 / fs);
        clear();
    }
    void dials (const float* front) noexcept { if (room_.of != nullptr) room_.of->dials (front); }
    bool wanted() const noexcept { return room_.of != nullptr && room_.of->wanted(); }
    void clear() noexcept { if (room_.of != nullptr) { room_.of->clear(); return; } bank_.clear(); steady_ = held_ = low2_ = 0.0; loud_ = 0.0; }
    // Volts in front of the driver, volts at the plate behind the springs, or at the grid in front of it.
    double process (double volts) noexcept
    {
        if (room_.of != nullptr) return room_.of->process (volts);
        steady_ += low_ * (volts - steady_);
        const double plate = driver_.at (tank_->pad * (volts - steady_));
        held_ += coil_ * (plate - held_);                                    // the pull on the spring follows the current of the coil
        float picked[4] {}; bank_.process ((float) (held_ * tank_->loss), picked);
        double sum = 0.0; for (int i = 0; i < tank_->count; ++i) sum += (i == 1 ? -0.9 : 1.0) * picked[i];
        low2_ += under_ * (sum - low2_); sum -= low2_;
        loud_ = std::max (std::abs (sum), 0.9998 * loud_);
        return tank_->recovery.tube != nullptr ? behind_.at (sum) : sum;
    }
    bool still() const noexcept { return room_.of != nullptr ? room_.of->still() : loud_ < 1.0e-7; }
private:
    Room room_;
    const Tank* tank_ = nullptr; Line driver_, behind_; reverb::SpringBank bank_;
    double low_ = 0.0, coil_ = 0.0, under_ = 0.0, steady_ = 0.0, held_ = 0.0, low2_ = 0.0, loud_ = 0.0;
};

class LaneAmp final : public Effect
{
public:
    explicit LaneAmp (const LaneData& lane) : lane_ (lane), data_ (lane.amp), knobs_ ((size_t) data_.numKnobs), wanted_ ((size_t) data_.numKnobs, 0), front_ ((size_t) lane.shown), inner_ ((size_t) (data_.numKnobs - lane.shown))
    {
        for (int i = 0; i < data_.numKnobs; ++i)
        {
            const auto& k = data_.knobs[i]; auto& s = knobs_[(size_t) i];
            s.choice = k.choices != nullptr || k.unit == Unit::onOff; s.role = i < lane.shown ? role (k) : Role::circuit; s.travel = travelOf (data_, i);
            s.wired = s.role == Role::load || i == data_.supply.switchParam;
            for (int p = 0; p < data_.numParts; ++p) for (const auto& w : data_.parts[p].when) s.wired = s.wired || w.param == i;
            s.smooth.snap (tenths (i, k.def)); wanted_[(size_t) i] = (int) k.def; if (i < lane.shown) front_[(size_t) i] = k.def;
        }
        work();
    }

    void prepare (double sampleRate, int) override
    {
        fs_ = sampleRate; factor_ = 4;
        while (factor_ > 1 && sampleRate * factor_ > 1.2 * kInternalRate) factor_ /= 2;
        for (auto& k : knobs_) k.smooth.prepare (sampleRate / kControlInterval, 12.0);
        fadeStep_ = 1.0 / std::max (1.0, 0.010 * sampleRate); glide_ = 1.0 - std::exp (-1.0 / (0.010 * sampleRate)); blocker_ = 1.0 - std::exp (-2.0 * dsp::kPi * 5.0 / sampleRate);

        const Tank* tank = lane_.tank;
        Network::Options options; options.watch = { data_.speaker, data_.preampOut }; if (tank != nullptr) options.watch.push_back (tank->from);
        const Shake* shake = lane_.shake; if (shake != nullptr && shake->at != nullptr) options.watch.push_back (shake->at);
        for (int i = 0; i < data_.numKnobs; ++i) if (knobs_[(size_t) i].role == Role::load) options.speakerParameter = i;
        double load = 8.0; for (int i = 0; i < data_.numParts; ++i) if (std::strcmp (data_.parts[i].ref, "RL") == 0) load = data_.parts[i].value;
        if (options.speakerParameter >= 0) { options.speakerOhm = load; options.fluxLimit = std::sqrt (2.0 * data_.ratedWatts * load) / (2.0 * dsp::kPi * (data_.bass ? 40.0 : 70.0)); }
        if (lane_.core > 0.0) options.fluxLimit = lane_.core;
        auto& first = channels_[0].voices[0];
        first.network.prepare (data_, sampleRate * factor_, options);
        speaker_ = first.network.node (data_.speaker); preamp_ = first.network.node (data_.preampOut); fed_ = tank != nullptr ? first.network.node (tank->from) : -1;
        powerGain_ = dsp::dbToGain (data_.trimDb) / std::sqrt (2.0 * data_.ratedWatts * load); preampGain_ = dsp::dbToGain (data_.preampTrimDb) / kPreampVolts;
        std::vector<std::string> nodes; behind_ = -1;
        for (int i = 0; i < first.network.numSupplies(); ++i) { nodes.push_back (first.network.supplyName (i)); if (tank != nullptr && nodes.back() == tank->into) behind_ = i; }
        if (shake != nullptr)
        {
            const auto find = [&nodes] (const char* name) { if (name == nullptr) return -1; for (size_t i = 0; i < nodes.size(); ++i) if (nodes[i] == name) return (int) i; throw std::runtime_error (std::string (name) + " is no supply"); };
            for (int k = 0; k < 2; ++k) into_[k] = find (shake->into[k]); foot_ = find (shake->foot); lit_ = shake->at != nullptr ? first.network.node (shake->at) : -1; grid_ = tank != nullptr && tank->recovery.tube == nullptr ? behind_ : -1;
            sweep_ = shake->make(); sweep_->dials (front_.data()); sweep_->prepare (sampleRate); wake_ = 1.0 / (0.06 * sampleRate);
        }
        if (tank != nullptr && (behind_ < 0 || fed_ < 0)) throw std::runtime_error (std::string (data_.id) + ": the springs hang on nothing");
        first.supply.prepare (data_, sampleRate, nodes);
        restPoints (first);
        fresh_ = first; if (foot_ >= 0) measure();
        for (auto& c : channels_) { for (auto& v : c.voices) if (&v != &first) v = first; if (tank != nullptr) c.springs.prepare (*tank, sampleRate); }
        ready_ = true; reset();
    }

    void reset() noexcept override
    {
        if (! ready_) return;
        work();
        for (auto& k : knobs_) k.smooth.snap (k.smooth.target());
        for (auto& c : channels_) { c.live = 0; c.fade = 0.0; c.fading = false; c.over.setFactor (factor_); c.over.reset(); c.down.setFactor (factor_); c.down.reset(); c.steady = c.tapped = c.wet = c.next = 0.0; if (lane_.tank != nullptr) c.springs.clear(); }
        auto& c = channels_[0]; auto& v = c.voices[0]; v = fresh_;
        for (auto& k : knobs_) k.applied = -1.0;
        applySwitches (v); applyKnobs (v); begin (v);
        for (auto& k : knobs_) k.applied = k.smooth.value();
        channels_[1].voices[0] = v;
        level_ = levelWanted_ = dsp::dbToGain (value (Role::level, 0.0)); springs_ = wetWanted();
        const double hum = value (Role::hum, 0.0); humLevel_ = hum / 5.0 * std::pow (10.0, 0.34 * std::max (0.0, hum - 5.0));
        if (sweep_ != nullptr) { sweep_->dials (front_.data()); sweep_->restart(); depth_ = 0.0; for (int k = 0; k < 2; ++k) swung_[k] = swing_[k] = 0.0; }
        counter_ = 0; hum_ = 0.0; stereo_ = false; quiet_ = 0; loudest_ = 0.0f;
    }

    void setParameter (int index, float value) noexcept override
    {
        if (index < 0 || index >= lane_.shown) return;
        front_[(size_t) index] = value; auto& k = knobs_[(size_t) index];
        if (k.choice) wanted_[(size_t) index] = (int) std::lround (value);
        k.smooth.set (tenths (index, value)); turned_ = true;
    }

    void process (Block& b) noexcept override
    {
        if (! ready_) return;
        const bool same = b.left == b.right || std::memcmp (b.left, b.right, sizeof (float) * (size_t) b.numSamples) == 0;
        if (! same && ! stereo_) channels_[1] = channels_[0];               // same sizes: copies without allocating
        stereo_ = ! same;
        if (asleep (b)) return;
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--counter_ <= 0) { counter_ = kControlInterval; control(); }
            hum_ += PowerSupply::kMainsHz / fs_; if (hum_ >= 1.0) hum_ -= 1.0;
            const double heater = humLevel_ > 0.0 ? humLevel_ * kHeaterVolts * (std::sin (2.0 * dsp::kPi * hum_) + 0.2 * std::sin (6.0 * dsp::kPi * hum_)) : 0.0;
            level_ += glide_ * (levelWanted_ - level_);
            if (sweep_ != nullptr) { sweep_->next(); depth_ = std::min (1.0, depth_ + wake_); for (int k = 0; k < 2; ++k) { swung_[k] += swing_[k] * factor_; swing_[k] = (depth_ * sweep_->volts[k] - swung_[k]) / factor_; } }
            const float l = run (channels_[0], b.left[i], heater), r = stereo_ ? run (channels_[1], b.right[i], heater) : l;
            b.left[i] = boundedOutput (l); b.right[i] = boundedOutput (r);
            loudest_ = std::max (loudest_, std::max (std::abs (b.left[i]), std::abs (b.right[i])));
        }
    }

    double tailSeconds() const noexcept override { return lane_.tank != nullptr ? 3.0 : 0.6; }
    int numReadouts() const noexcept override { return data_.supply.node != nullptr ? 1 : 0; }
    const char* readoutName (int) const noexcept override { return "Supply V"; }
    float readout (int) const noexcept override { return shownVolts_.load (std::memory_order_relaxed); }

private:
    enum class Role : unsigned char { circuit, master, powerAmp, sag, ripple, hum, bias, biasShift, level, load };
    struct KnobState { bool choice = false, wired = false; Travel travel; Role role = Role::circuit; dsp::Smoother smooth; double applied = -1.0; };
    struct Voice
    {
        Network network; PowerSupply supply;
        double volts[PowerSupply::kMaxNodes] {}, move[PowerSupply::kMaxNodes] {};
        int point = 0; bool powered = true; double rest = 0.0, restFed = 0.0;
        double held = 0.0, open1 = 0.0, open2 = 0.0;                        // of the photocell: volts behind its resistor; those that would be there without it, in the last two steps
    };
    // Two voices: a switch moves the voltages at rest, so its new place starts from rest and is faded in over the old one.
    struct Channel
    {
        std::array<Voice, 2> voices; int live = 0; bool fading = false; double fade = 0.0, steady = 0.0;
        dsp::Oversampler over, down; Springs springs; double tapped = 0.0, wet = 0.0, next = 0.0; long long failures = 0;
    };

    // A dial with a range of its own turns the circuit from 0 to 10 like every other one.
    float tenths (int dial, float value) const noexcept { if (lane_.ranges == nullptr || dial >= lane_.shown) return value; const auto& r = lane_.ranges[dial]; return r[1] > r[0] ? 10.0f * (std::clamp (value, r[0], r[1]) - r[0]) / (r[1] - r[0]) : value; }
    static Role role (const Knob& k) noexcept
    {
        const auto is = [&k] (const char* s) { return std::strcmp (k.id, s) == 0; };
        if (is ("masterVolume")) return Role::master;                        // an added one, see master() in Model.h
        return is ("powerAmp") ? Role::powerAmp : is ("sag") ? Role::sag : is ("ripple") ? Role::ripple : is ("hum") ? Role::hum : is ("biasShift") ? Role::biasShift : is ("load") ? Role::load : is ("bias") ? Role::bias : k.unit == Unit::decibel ? Role::level : Role::circuit;
    }
    double value (Role r, double otherwise) const noexcept { for (const auto& k : knobs_) if (k.role == r) return k.smooth.value(); return otherwise; }
    bool powerWanted() const noexcept { for (size_t i = 0; i < knobs_.size(); ++i) if (knobs_[i].role == Role::powerAmp) return wanted_[i] != 0; return true; }
    bool wetWanted() const noexcept { return lane_.tank != nullptr && (lane_.tank->make != nullptr ? channels_[0].springs.wanted() : front_[(size_t) lane_.tank->dial] > 0.0f); }

    // The inner switches from what stands on the front.
    void work() noexcept
    {
        turned_ = false; if (sweep_ != nullptr) sweep_->dials (front_.data());
        if (lane_.tank != nullptr) for (auto& c : channels_) c.springs.dials (front_.data());
        if (lane_.derive == nullptr) return;
        lane_.derive (front_.data(), inner_.data());
        for (size_t i = 0; i < inner_.size(); ++i) { const size_t k = (size_t) lane_.shown + i; if (knobs_[k].choice) wanted_[k] = (int) std::lround (inner_[i]); knobs_[k].smooth.set (inner_[i]); }
    }

    bool asleep (Block& b) noexcept
    {
        float most = 0.0f; for (int i = 0; i < b.numSamples; ++i) most = std::max (most, std::max (std::abs (b.left[i]), std::abs (b.right[i])));
        bool still = most < 1.0e-7f && humLevel_ == 0.0 && loudest_ < 3.0e-6f && ! turned_;
        for (size_t i = 0; i < knobs_.size() && still; ++i) still = knobs_[i].choice || (! knobs_[i].smooth.moving() && knobs_[i].applied == knobs_[i].smooth.target());
        for (auto& ch : channels_) { if (! still) break; const auto& live = ch.voices[(size_t) ch.live]; still = ! ch.fading && (! springs_ || ch.springs.still()) && live.powered == powerWanted() && ! switchesChanged (live); }
        quiet_ = still ? std::min (quiet_ + b.numSamples, 1 << 28) : 0; loudest_ = 0.0f;
        if (quiet_ < (int) (1.5 * fs_)) return false;
        std::fill_n (b.left, b.numSamples, 0.0f); std::fill_n (b.right, b.numSamples, 0.0f); return true;
    }

    // --- the voltages at rest for every place of the switches that move them
    struct Point { std::vector<double> volts; PowerSupply::Point supply; };
    void restPoints (Voice& v)
    {
        auto& n = v.network; switches_.clear(); int total = 1;
        for (const int k : lane_.moves) if (k > 0) { int count = 1; for (const char* s = data_.knobs[k].choices; *s != 0; ++s) if (*s == '|') ++count; switches_.push_back ({ k, count }); total *= count; }
        applySwitches (v);
        points_.assign ((size_t) total, {}); std::vector<double> guess;
        for (int k = 0; k < total; ++k)
        {
            int rest = k; for (const auto& s : switches_) { n.setSwitch (s.param, rest % s.count); rest /= s.count; }
            n.refresh(); auto& p = points_[(size_t) k]; const int row = switches_.empty() ? 0 : switches_[0].count;
            p.volts = k >= row ? points_[(size_t) (k - row)].volts : guess;                 // the same channel with another power section is near
            if (! n.solveDc (p.volts)) { p.volts.clear(); if (! n.solveDc (p.volts)) throw std::runtime_error (std::string (data_.id) + ": no operating point"); }
            guess = p.volts; n.start (p.volts); for (int i = 0; i < 4; ++i) n.step (0.0, true);
            n.supplyCurrents (p.supply.amps.data()); for (int i = 0; i < n.numSupplies(); ++i) p.supply.volts[(size_t) i] = p.volts[(size_t) n.supplyNode (i)];
            const auto& s = data_.supply; p.supply.sourceOhm = s.switchParam >= 0 && n.switchOf (s.switchParam) == 0 ? s.sourceOhmOther : s.sourceOhm; if (s.sourceOhms != nullptr) p.supply.sourceOhm = s.sourceOhms[n.switchOf (s.switchParam)];
            v.supply.choose (p.supply, data_, [&n] (int k) { return n.switchOf (k); });
            v.supply.calibrate (p.supply);
        }
    }
    int pointOf (const Network& n) const noexcept { int p = 0, scale = 1; for (const auto& s : switches_) { p += scale * std::clamp (n.switchOf (s.param), 0, s.count - 1); scale *= s.count; } return p; }

    void applySwitches (Voice& v) noexcept { for (size_t i = 0; i < knobs_.size(); ++i) if (knobs_[i].choice && knobs_[i].wired) v.network.setSwitch ((int) i, wanted_[i]); v.network.refresh(); }
    bool switchesChanged (const Voice& v) const noexcept { for (size_t i = 0; i < knobs_.size(); ++i) if (knobs_[i].choice && knobs_[i].wired && v.network.switchOf ((int) i) != wanted_[i]) return true; return false; }

    void rests (Voice& v, const Point& p) noexcept { v.rest = p.volts[(size_t) preamp_]; v.restFed = fed_ >= 0 ? p.volts[(size_t) fed_] : 0.0; }
    // What the circuit answers within one step where the photocell hangs, for every place of the dial there. It is less than its resistance for a
    // slow signal: the tube in front of it feeds its plate back to its grid.
    void measure()
    {
        Voice a = fresh_; auto& n = a.network; const int dial = lane_.shake->dial;
        for (size_t i = 0; i < knobs_.size(); ++i) if (knobs_[i].choice && knobs_[i].wired) n.setSwitch ((int) i, (int) data_.knobs[i].def);
        for (int k = 0; k <= kPlaces; ++k)
        {
            n.setPosition (dial, (double) k / kPlaces); n.refresh(); const auto& p = points_[(size_t) pointOf (n)]; n.start (p.volts);
            for (int i = 0; i < n.numSupplies(); ++i) n.moveSupply (i, p.supply.volts[(size_t) i]);
            for (int i = 0; i < 4; ++i) n.step (0.0);
            Voice b = a; b.network.moveSupply (foot_, p.supply.volts[(size_t) foot_] + 0.02); n.step (0.0); b.network.step (0.0);
            const double answer = std::clamp ((b.network.voltage (lit_) - n.voltage (lit_)) / 0.02, 0.0, 0.95); ohmsAt_[(size_t) k] = 0.85 * lane_.shake->ohms * answer / (1.0 - answer);     // rather too small: that only takes a step longer, too large would ring
        }
    }
    void begin (Voice& v) noexcept
    {
        v.point = pointOf (v.network); const auto& p = points_[(size_t) v.point]; v.powered = powerWanted();
        v.network.playUpTo (v.powered ? -1 : preamp_); v.network.start (p.volts); v.supply.use (p.supply); v.supply.start(); rests (v, p);
        v.held = v.open1 = v.open2 = 0.0;
        for (int i = 0; i < v.network.numSupplies(); ++i) { v.volts[i] = p.supply.volts[(size_t) i]; v.move[i] = 0.0; }
    }
    void change (Channel& c) noexcept
    {
        const auto& old = c.voices[(size_t) c.live]; auto& v = c.voices[(size_t) (1 - c.live)]; v = old; applySwitches (v); v.point = pointOf (v.network);
        const auto& from = points_[(size_t) old.point]; const auto& to = points_[(size_t) v.point];
        v.network.shift (old.network, from.volts, to.volts); v.supply.use (to.supply); v.supply.shift (old.supply); rests (v, to);
        for (int i = 0; i < v.network.numSupplies(); ++i) v.volts[i] += to.supply.volts[(size_t) i] - from.supply.volts[(size_t) i];
        v.powered = powerWanted(); v.network.playUpTo (v.powered ? -1 : preamp_); c.fading = true; c.fade = 0.0;
    }

    void applyKnobs (Voice& v) noexcept
    {
        for (size_t i = 0; i < knobs_.size(); ++i)
        {
            auto& k = knobs_[i]; if (k.choice || k.applied == k.smooth.value()) continue;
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
        if (foot_ >= 0) { const double x = std::clamp (knobs_[(size_t) lane_.shake->dial].smooth.value() * kPlaces / 10.0, 0.0, kPlaces - 1.0e-6); const auto i = (size_t) x; seen_ = ohmsAt_[i] + (x - (double) i) * (ohmsAt_[i + 1] - ohmsAt_[i]); }
    }

    void control() noexcept
    {
        if (turned_) work();
        bool moved = false;
        for (auto& k : knobs_) { if (k.choice) continue; if (k.smooth.moving()) k.smooth.next(); else k.smooth.snap (k.smooth.target()); moved = moved || k.applied != k.smooth.value(); }
        const int count = stereo_ ? 2 : 1;
        if (moved)
        {
            for (int c = 0; c < count; ++c) { auto& ch = channels_[(size_t) c]; applyKnobs (ch.voices[(size_t) ch.live]); if (ch.fading) applyKnobs (ch.voices[(size_t) (1 - ch.live)]); }
            for (auto& k : knobs_) k.applied = k.smooth.value();
        }
        for (int c = 0; c < count; ++c)
        {
            auto& ch = channels_[(size_t) c]; const auto& live = ch.voices[(size_t) ch.live];
            const long long failures = live.network.stats().failures, more = failures - ch.failures; ch.failures = failures;
            if (more > kControlInterval) { restart (ch); continue; }
            if (! ch.fading && (live.powered != powerWanted() || switchesChanged (live))) change (ch);
        }
        // The springs are turned on by their dial. Turned all the way down they swing out unheard, then they rest.
        if (lane_.tank != nullptr) { const bool want = wetWanted(); if (want && ! springs_) for (auto& ch : channels_) { ch.springs.clear(); ch.next = 0.0; } if (want) springs_ = true; else if (springs_ && (lane_.tank->make != nullptr || knobs_[(size_t) lane_.tank->dial].smooth.value() < 1.0e-4) && channels_[0].springs.still()) springs_ = false; }
        levelWanted_ = dsp::dbToGain (value (Role::level, 0.0));
        const double hum = value (Role::hum, 0.0); humLevel_ = hum / 5.0 * std::pow (10.0, 0.34 * std::max (0.0, hum - 5.0));
        shownVolts_.store ((float) channels_[0].voices[(size_t) channels_[0].live].volts[0], std::memory_order_relaxed);
    }

    double play (Voice& v, double volts, double wet, bool last, int step) noexcept
    {
        const int count = v.network.numSupplies();
        for (int i = 0; i < count; ++i) { v.volts[i] += v.move[i]; v.network.moveSupply (i, i == behind_ ? v.volts[i] + wet : v.volts[i]); }
        if (sweep_ != nullptr) reach (v, wet, step);
        v.network.step (volts, last);
        if (foot_ >= 0) { const double fixed = lane_.shake->ohms, open = (v.network.voltage (lit_) * (fixed + seen_) - v.held * seen_) / fixed; v.open2 = v.open1; v.open1 = std::abs (open) < 1.0e4 ? open : 0.0; }
        return v.powered ? powerGain_ * v.network.voltage (speaker_) : preampGain_ * (v.network.voltage (preamp_) - v.rest);
    }
    // What does not follow the supply: the grid behind the springs, the tube that drives a vibrato, and the photocell. The cell is a fixed
    // resistor to a node whose voltage makes its current that of the cell. The circuit behind it is taken as a voltage and a resistance; the
    // voltage follows from the last two steps, five millionths of a second apart. A resistance that is not quite right, as when the tube in
    // front is overdriven, only delays: what it settles to is the current of the cell all the same. A quarter of the last change is added for
    // the way of one step; all of it would be more exact and would whistle with the feedback of the tube in front, which takes three steps.
    void reach (Voice& v, double wet, int step) noexcept
    {
        const auto& rest = points_[(size_t) v.point].supply.volts;
        if (grid_ >= 0) v.network.moveSupply (grid_, rest[(size_t) grid_] + wet);
        for (int k = 0; k < 2; ++k) if (into_[k] >= 0) v.network.moveSupply (into_[k], rest[(size_t) into_[k]] + swung_[k] + swing_[k] * step);
        if (foot_ < 0) return;
        v.held = (1.25 * v.open1 - 0.25 * v.open2) * (sweep_->cell - lane_.shake->ohms) / (sweep_->cell + seen_); v.network.moveSupply (foot_, rest[(size_t) foot_] + v.held);
    }
    void feed (Voice& v) noexcept
    {
        const int count = v.network.numSupplies(); if (count == 0) return;
        double amps[PowerSupply::kMaxNodes], volts[PowerSupply::kMaxNodes]; const double* drawn = amps;
        if (v.powered) v.network.supplyCurrents (amps); else drawn = points_[(size_t) v.point].supply.amps.data();
        v.supply.step (drawn, volts); for (int i = 0; i < count; ++i) v.move[i] = (volts[i] - v.volts[i]) / factor_;
    }
    void restart (Channel& c) noexcept { begin (c.voices[(size_t) c.live]); c.over.reset(); c.down.reset(); c.fading = false; c.fade = c.steady = c.wet = c.next = 0.0; if (lane_.tank != nullptr) c.springs.clear(); }

    float run (Channel& c, float x, double heater) noexcept
    {
        auto& live = c.voices[(size_t) c.live]; auto& other = c.voices[(size_t) (1 - c.live)];
        feed (live); if (c.fading) feed (other);
        int step = 0; double taps[8] {}; const double from = c.wet, way = (c.next - from) / factor_;
        if (! (std::abs (x) < 1.0e3f)) x = 0.0f;                             // no number: the network would look for an answer for a long time
        const double y = c.over.process (x * kInputVolts, [&] (double in)
        {
            double& tap = taps[step]; const bool last = ++step == factor_; const double wet = from + way * step;
            const double a = play (live, in + heater, wet, last, step); if (fed_ >= 0) tap = live.network.voltage (fed_) - live.restFed;
            if (! c.fading) return a;
            const double b = play (other, in + heater, wet, last, step); if (fed_ >= 0) tap += c.fade * (other.network.voltage (fed_) - other.restFed - tap);
            return a + c.fade * (b - a);
        });
        c.wet = c.next;
        if (springs_) { step = 0; c.tapped = c.down.process (0.0, [&] (double) { return taps[step++]; }); c.next = std::abs (c.tapped) < 1.0e4 ? c.springs.process (c.tapped) : 0.0; } else c.next = 0.0;
        if (c.fading && (c.fade += fadeStep_) >= 1.0) { c.fading = false; c.fade = 0.0; c.live = 1 - c.live; }
        c.steady += blocker_ * (y - c.steady);
        const double raw = c.voices[(size_t) c.live].powered ? y : y - c.steady;
        if (! (std::abs (raw) < kBroken)) { restart (c); return 0.0f; }
        return boundedOutput (bounded (raw) * level_);
    }

    struct SwitchInfo { int param, count; };
    const LaneData& lane_; const BlockData& data_;
    double fs_ = 48000.0; int factor_ = 4, counter_ = 0, speaker_ = 0, preamp_ = 0, fed_ = -1, behind_ = -1;
    double powerGain_ = 1.0, preampGain_ = 1.0, fadeStep_ = 0.0, glide_ = 1.0, blocker_ = 0.0, level_ = 1.0, levelWanted_ = 1.0, hum_ = 0.0, humLevel_ = 0.0;
    int quiet_ = 0; float loudest_ = 0.0f; bool ready_ = false, stereo_ = false, springs_ = false, turned_ = true;
    std::vector<KnobState> knobs_; std::vector<int> wanted_; std::vector<float> front_, inner_;
    std::vector<SwitchInfo> switches_; std::vector<Point> points_; std::array<Channel, 2> channels_; Voice fresh_;
    std::unique_ptr<Sweep> sweep_; int into_[2] { -1, -1 }, foot_ = -1, lit_ = -1, grid_ = -1;
    static constexpr int kPlaces = 20; std::array<double, kPlaces + 1> ohmsAt_ {};
    double depth_ = 0.0, wake_ = 1.0, seen_ = 20.0e3, swung_[2] {}, swing_[2] {};
    std::atomic<float> shownVolts_ { 0.0f };
};
} // namespace

void addLanes (Registry& registry, const LaneData* const* list, int count)
{
    for (int i = 0; i < count; ++i)
    {
        const LaneData& lane = *list[i]; const BlockData& data = lane.amp;
        EffectInfo info; info.id = data.id; info.name = data.name; info.category = "Amp"; info.reference = data.reference; info.note = data.note; info.method = data.method;
        for (int k = 0; k < lane.shown; ++k)
        {
            const Knob& knob = data.knobs[k]; ParamSpec p; p.id = knob.id; p.name = knob.name; p.unit = knob.unit; p.def = knob.def; p.min = 0.0f; p.max = knob.unit == Unit::onOff ? 1.0f : 10.0f;
            if (knob.unit == Unit::decibel) { p.min = -60.0f; p.max = 20.0f; }
            if (lane.ranges != nullptr && lane.ranges[k][1] > lane.ranges[k][0]) { p.min = lane.ranges[k][0]; p.max = lane.ranges[k][1]; }
            if (knob.choices != nullptr) { std::string word; for (const char* s = knob.choices;; ++s) if (*s == '|' || *s == 0) { p.choices.push_back (word); word.clear(); if (*s == 0) break; } else word += *s; p.max = (float) (p.choices.size() - 1); }
            info.params.push_back (std::move (p));
        }
        registry.add ({ std::move (info), [&lane] { return std::make_unique<LaneAmp> (lane); } });
    }
}

void registerLanes (Registry& registry)
{
    const LaneData* const list[] { &ecstatic(), &british(), &cascades(), &three(),
        &striped(),
        &blackCombo(), &blackTwin(),
        &chapelThirty(), &chapelFifteen(),
        &twinLead(), &quadLead(), &nineties(),
        &londonLead(), &londonBreaker(), &londonEighteen(), &splitLead(),
        &tripleLead(), &rackFour(), &london200(), &hybrid(), &twoRange(),
        &stillHouse(), &twoBoosts(), &harvestBass(), &sixCurves(),
        &hotRod(), &blockTwo(), &coldSteel(),
        &showHead(),
    };
    addLanes (registry, list, (int) std::size (list));
}
} // namespace mr::amp::lane
