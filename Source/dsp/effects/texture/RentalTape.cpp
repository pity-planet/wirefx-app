// A video recorder and its relatives. A servo motor pulls the tape, loads disturb it, and it
// never quite wins: the lag is the integral of its speed error. The sound is copied from tape
// to tape before it gets there, every copy with its own magnetisation, band and hiss.
#include "Parts.h"

namespace mr::texture
{
namespace
{
struct Machine { const char* name; double low, high, peakHz, peakDb, hiss, wow, flutter, limit; };
constexpr std::array<Machine, 12> kMachines { {
    { "Clean Deck",      25, 18000, 1000, 0.0, 0.4, 0.8, 0.8, 0.0 }, { "Video Standard",   70, 5400, 2600, 5.0, 1.0, 1.0, 1.2, 0.5 },
    { "Video Long Play", 95,  3700, 1800, 6.0, 1.6, 1.4, 1.6, 0.7 }, { "Fourth Dub",      150, 2500, 1400, 8.0, 2.6, 1.7, 1.9, 0.8 },
    { "Four-Track",      45,  9500,   95, 4.0, 0.8, 0.7, 0.8, 0.2 }, { "Fast Four-Track",  35, 13500,  70, 4.0, 0.5, 0.4, 0.5, 0.1 },
    { "Camcorder",      240,  4700, 3000, 8.0, 1.4, 0.8, 1.6, 1.0 }, { "Dictation Slow",  340, 2300, 1250, 9.0, 2.4, 1.5, 2.0, 1.0 },
    { "Dictation Line", 170,  3300,  800, 6.0, 1.7, 1.4, 1.6, 0.8 }, { "Toy Recorder",    420, 3400, 1700, 11.0, 2.0, 1.9, 1.3, 0.6 },
    { "Pocket Player",   60,  7600,  120, 5.0, 1.0, 1.1, 1.7, 0.1 }, { "Car Cassette",    110, 6200,  180, 6.0, 1.2, 0.9, 1.8, 0.3 } } };

class RentalTape : public EchoBlock
{
public:
    enum Param { wow, flutter, saturate, failure, machine, level, copies, noise, hiss, dry, stop, fail };
    using EchoBlock::EchoBlock;
    double tailSeconds() const noexcept override { return 0.2; }

private:
    static constexpr size_t kCopies = 4;
    struct Copy
    {
        std::array<dsp::Oversampler, 2> over;
        std::array<double, 2> domain {};                 // the play operator: magnetisation trails the field
        std::array<std::array<dsp::Biquad, 4>, 2> band;
        Glide in;
    };

    void setup() override
    {
        const double fs = sampleRate();
        for (auto& l : line_) l.prepare ((int) (2.0 * fs));
        for (auto& c : copy_) { for (auto& o : c.over) o.setFactor (2); c.in.prepare (fs, 15.0); }
        for (auto& e : ear_) { e.prepare (fs); e.set (3.0, 350.0); }
        for (auto* g : { &drive_, &hiss_, &motor_, &dry_, &out_, &fails_ }) g->prepare (fs, 20.0);
        base_.prepare (fs, 150.0); swap_.prepare (fs); tear_.prepare (fs);
        for (auto& r : rumble_) r.lowpass (fs, 210.0, 2.0);
        for (auto& p : pop_) p.bandpass (fs, 1900.0, 0.7);
        load_ = pole (0.5, fs / 8); tooth_ = pole (14.0, fs / 8); edge_ = pole (45.0, fs);
        down_ = pole (0.75, fs); up_ = pole (1.6, fs);
    }
    void clear() noexcept override
    {
        for (auto& l : line_) l.reset();
        for (auto& c : copy_) { for (auto& o : c.over) o.reset(); c.domain = {}; for (auto& s : c.band) for (auto& b : s) b.reset(); }
        for (auto& e : ear_) e.reset();
        for (auto& r : rumble_) r.reset();
        for (auto& p : pop_) p.reset();
        tear_.clear(); noise_ = dsp::Noise (0x51ED270Bu);
        speed_ = 1.0; lag_ = -1.0; error_ = pull_ = drag_ = gear_ = gear2_ = skew_ = hole_ = holeTo_ = 0.0; reel_ = 0.2; wheel_ = 0.0; count_ = left_ = 0;
    }
    void design() noexcept
    {
        const auto& m = kMachines[(size_t) swap_.is()]; const double fs = sampleRate();
        for (auto& c : copy_) for (auto& b : c.band)
        {
            b[0].highpass (fs, m.low, 0.8); b[1].lowpass (fs, m.high, 0.5412); b[2].lowpass (fs, m.high, 1.3066); b[3].peak (fs, m.peakHz, 1.0, 0.55 * m.peakDb);
        }
    }
    void update (bool now) noexcept override
    {
        swap_.to (choice (machine), now);
        if (now) design();
        const double broken = on (fail) ? 1.0 : share (failure);
        drive_.to (dsp::dbToGain (2.0 + 26.0 * share (saturate)), now);
        fails_.to (broken, now);
        hiss_.to (choice (noise) == 2 ? 0.02 * share (hiss) * share (hiss) : 0.0, now);
        motor_.to (choice (noise) >= 1 ? 0.02 * share (hiss) * share (hiss) : 0.0, now);
        dry_.to (std::array<double, 3> { 0.0, 0.35, 1.0 }[(size_t) choice (dry)], now);
        out_.to (dsp::dbToGain (value (level)), now);
        for (size_t i = 0; i < kCopies; ++i) copy_[i].in.to ((int) i <= choice (copies) ? 1.0 : 0.0, now);
        wow_ = 0.05 * std::pow (share (wow), 1.3); flutter_ = 0.02 * std::pow (share (flutter), 1.3);
        base_.to ((0.003 + 0.55 * wow_ + 0.03 * flutter_) * sampleRate(), now);
        if (now) lag_ = base_.value();
    }
    void motor() noexcept // every 8 samples
    {
        const auto& m = kMachines[(size_t) swap_.is()]; const double dt = 8.0 / sampleRate();
        reel_ = wrap (reel_ + 0.72 * dt * speed_); wheel_ = wrap (wheel_ + 8.3 * dt * speed_);
        pull_ += load_ * (noise_.next() - pull_); drag_ += load_ * (pull_ - drag_);
        gear_ += tooth_ * (noise_.next() - gear_); gear2_ += tooth_ * (gear_ - gear2_);
        const double t = 2.0 * kPi, load = drag_ / std::sqrt (load_ * 0.085), grit = gear2_ / std::sqrt (tooth_ * 0.085);
        error_ = m.wow * wow_ * (0.65 * std::sin (t * reel_) + 0.25 * std::sin (t * (2.0 * reel_ + 0.13)) + 0.3 * std::clamp (load, -2.0, 2.0))
               + m.flutter * flutter_ * (0.6 * std::sin (t * wheel_) + 0.45 * std::clamp (grit, -2.0, 2.0));
        skew_ = 0.00035 * sampleRate() * load * std::min (1.0, 25.0 * wow_);
    }
    void run (float* l, float* r, int n) noexcept override
    {
        const double fs = sampleRate(), pullBack = 1.0 / (1.1 * fs), white = std::sqrt (fs / 48000.0), step = 0.0025;
        const bool halt = on (stop);
        for (int i = 0; i < n; ++i)
        {
            if (swap_.next()) design();
            for (auto* g : { &drive_, &hiss_, &motor_, &dry_, &out_, &fails_, &base_ }) g->next();
            if (--count_ < 0) { count_ = 7; motor(); }
            // The motor: coasts to a stop, starts again from the head, and the servo works off the lag.
            if (halt) { speed_ -= down_ * (speed_ + 0.15); if (speed_ < 0.02) { speed_ = 0.02; lag_ = base_.value(); } }
            else if (speed_ < 1.0) speed_ = std::min (1.0, speed_ + up_ * (1.1 - speed_));
            else lag_ += pullBack * (base_.value() - lag_);
            if (speed_ > 0.02) lag_ += 1.0 - speed_ * (1.0 + error_);
            lag_ = std::clamp (lag_, 1.0, 1.8 * fs);
            const double loud = std::min (1.0, 3.0 * (speed_ - 0.02));

            const double broken = fails_.value();
            if (left_ > 0) { if (--left_ == 0) holeTo_ = 0.0; }
            else if (tear_.next (3.5 * broken * broken))
            {
                const double size = tear_.unit();
                left_ = (int) (fs * (0.015 + 0.2 * size * size)); holeTo_ = std::min (1.0, (0.45 + 0.6 * tear_.unit()) * (0.5 + 0.6 * broken));
            }
            hole_ += edge_ * (holeTo_ - hole_);

            const auto& m = kMachines[(size_t) swap_.is()];
            const double drive = drive_.value(), back = 0.25 / soft (0.25 * drive);
            const std::array<float*, 2> io { l + i, r + i };
            const double rattle = motor_.value() * white * (wheel_ < 0.4 ? 9.0 : 3.0) * noise_.next();
            const double crack = broken > 0.0 && noise_.next() > 1.0 - 0.0009 * broken * 48000.0 / fs ? 1.3 * broken * noise_.next() * fs / 48000.0 : 0.0;
            for (size_t s = 0; s < 2; ++s)
            {
                const double x = *io[s];
                // Between two machines nothing goes onto the tape: their filters would meet on it, and come out later.
                double y = swap_.gain() * x * (1.0 + 1.5 * m.limit) / (1.0 + 6.0 * m.limit * ear_[s].process (std::abs (x)));
                for (auto& c : copy_)
                {
                    const double in = s == 0 ? c.in.next() : c.in.value();
                    if (in <= 0.0) continue;
                    double& d = c.domain[s];
                    double z = back * c.over[s].process (y, [&] (double v) noexcept
                    {
                        d = std::clamp (d, v - step, v + step);
                        return soft (drive * (0.55 * v + 0.45 * d) + 0.12) - 0.119429; // soft (0.12)
                    });
                    z += m.hiss * hiss_.value() * white * noise_.next();
                    for (auto& b : c.band[s]) z = b.process (z);
                    y += in * (z - y);
                }
                line_[s].push (y);
                double w = line_[s].read (lag_ + (s == 1 ? std::max (0.0, 0.0006 * fs + skew_) : 0.0));
                w = w * (1.0 - hole_) + hole_ * (0.012 + 0.5 * hiss_.value()) * noise_.next() + pop_[s].process (crack) + rumble_[s].process (rattle);
                *io[s] = (float) (out_.value() * (kMake * loud * swap_.gain() * w + dry_.value() * x));
            }
        }
    }

    static constexpr double kMake = 1.0;
    std::array<dsp::DelayLine, 2> line_;
    std::array<Copy, kCopies> copy_;
    std::array<dsp::Envelope, 2> ear_;
    std::array<dsp::Biquad, 2> rumble_, pop_;
    Glide drive_, hiss_, motor_, dry_, out_, fails_, base_;
    Swap swap_;
    Dice tear_ { 0x2545F491u };
    dsp::Noise noise_;
    double load_ = 0, tooth_ = 0, edge_ = 0, down_ = 0, up_ = 0, wow_ = 0, flutter_ = 0;
    double speed_ = 1, lag_ = 1, error_ = 0, pull_ = 0, drag_ = 0, gear_ = 0, gear2_ = 0, skew_ = 0, hole_ = 0, holeTo_ = 0, reel_ = 0, wheel_ = 0;
    int count_ = 0, left_ = 0;
};
} // namespace

void addRentalTape (Registry& r)
{
    EffectInfo i;
    i.id = "texture.rental-tape"; i.name = "Rental Tape"; i.reference = "Chase Bliss Generation Loss MkII";
    i.note = "A video or cassette recorder with a tired motor, copied up to four times, with holes in the tape. Our own design after the published controls; the twelve machines are our own voicings.";
    std::vector<std::string> names; for (const auto& m : kMachines) names.push_back (m.name);
    i.params = { percentParam ("wow", "Wow", 48.0), percentParam ("flutter", "Flutter", 40.0), percentParam ("saturate", "Saturate", 50.0), percentParam ("failure", "Failure", 45.0),
        choiceParam ("machine", "Machine", names, 1), decibelParam ("level", "Level", -24.0, 12.0, 0.0), choiceParam ("copies", "Copies", { "1", "2", "3", "4" }, 0),
        choiceParam ("noise", "Noise", { "Off", "Motor", "Motor and Hiss" }, 2), percentParam ("hiss", "Noise Level", 40.0), choiceParam ("dry", "Dry", { "None", "Low", "Full" }, 0),
        switchParam ("stop", "Tape Stop", false), switchParam ("fail", "Fail", false) };
    addBlock<RentalTape> (r, i);
}
} // namespace mr::texture
