// The tube preamp VLD1, whole: both channels. The parts between two bends are matrices (Linear.h), the bends are solved with them.
#include "../../core/CircuitEffect.h"
#include "Desk.h"
#include "Linear.h"
#include "Valve.h"

namespace mr::drive
{
namespace
{
constexpr double kVolts = kFullScaleVolts;
double audio (double knob) noexcept   { return circuit::taperFraction (circuit::Taper::audio, 0.1 * knob); }
double reverse (double knob) noexcept { return circuit::taperFraction (circuit::Taper::reverseAudio, 0.1 * knob); }
double within (double v, double most) noexcept { return v > -most ? (v < most ? v : most) : (v <= -most ? -most : 0.0); }     // what is not a number is nothing

// --- drive.reliquary: Carvin VLD1 Legacy Drive -----------------------------------------------------------------
// A triode and what leads to its grid, solved together: the piece says how far the grid falls when it takes current.
struct TubeSide { Linear::State board; Curve::Memory current; double seen = 0.0, cathode = 0.0; };
// What hangs on a plate behind its capacitor belongs to its load: 100 k beside a plate resistor of 220 k bend the wave otherwise than the
// 220 k alone. So the table of a tube is made for both together, around the place where the plate really rests, and what it gives is then
// taken back to the voltage that the open plate would have, since the piece behind it draws its share by itself.
struct Loaded
{
    struct Parts { double supply, plate, cathode, bypass, load; };
    explicit Loaded (const Parts& p) : table (made (p))
    {
        const double inner = 1.0 / (1.0 / table.impedance - 1.0 / table.parts.plate); impedance = inner * p.plate / (inner + p.plate); open = table.parts.plate * (impedance + p.load) / p.load;
    }
    ValveTable table; double impedance = 1.0, open = 1.0;       // of the plate with its own resistor; volts of the open plate per ampere
private:
    static ValveTable::Parts made (const Parts& p)
    {
        const auto& t = *parts::find (parts::kTriodes, "12AX7"); double lo = 0.0, hi = p.supply / (p.plate + p.cathode);
        for (int i = 0; i < 60; ++i)
        {
            const double amps = 0.5 * (lo + hi), across = p.supply - amps * (p.plate + p.cathode), e = across / t.kp * std::log1p (std::exp (std::min (500.0, t.kp * (1.0 / t.mu - amps * p.cathode / std::sqrt (t.kvb + across * across)))));
            if (2.0 * std::pow (std::max (0.0, e), t.ex) / t.kg1 > amps) lo = amps; else hi = amps;
        }
        const double both = p.plate * p.load / (p.plate + p.load); return { p.supply - lo * (p.plate - both), both, p.cathode, p.bypass, 0.0 };
    }
};
class Tube
{
public:
    Linear board;
    void set (const Loaded& t) noexcept { table_ = &t.table; open_ = t.open; }
    void clear (TubeSide& s) const noexcept { s = {}; s.current = table_->plateCurrent.rest(); }
    double process (TubeSide& s, double volts, double step) const noexcept
    {
        const auto& t = *table_; auto b = board.open (s.board, volts); const double drive = board.sensed (b, 0) - s.cathode, falls = board.falls (0); double x = drive, extra = 0.0;
        if (x > t.gridFrom)
        {
            x = std::min (drive, s.seen);
            for (int i = 0; i < 12; ++i)
            {
                const double p = std::max (0.0, (x - t.gridFrom) / t.gridCell); const int n = std::min ((int) p, ValveTable::kGrid - 1); const double slope = t.grid[n + 1] - t.grid[n], now = t.grid[n] + (p - n) * slope;
                const double by = (x + falls * now - drive) / (1.0 + falls * slope / t.gridCell); x -= by; extra = now - slope / t.gridCell * by; if (std::abs (by) < 1.0e-5) break;
            }
        }
        s.seen = x; board.close (s.board, b, extra); const double i = t.plateCurrent.process (s.current, x);
        if (t.parts.bypass > 0.0) s.cathode += step / t.parts.bypass * (i + extra - s.cathode / t.parts.cathode);
        return -open_ * i;
    }
private:
    const ValveTable* table_ = nullptr; double open_ = 1.0;
};
struct ReliquarySide { dsp::Oversampler over; TubeSide tube[6]; Linear::State driven, plain; dsp::OnePole rest; dsp::Biquad box[5]; };
class Reliquary : public Desk<ReliquarySide>
{
    enum { channel, master, volume, drive, bass, mid, treble, presence, gain, cleanVolume, cleanBass, cleanMid, cleanTreble, cleanPresence, output };
public:
    Reliquary() : Desk (describe()) {}
    static EffectInfo describe()
    {
        return behaves ("drive.reliquary", "Reliquary Preamp", "Carvin VLD1 Legacy Drive",
            "The whole preamp: clean and drive channel, each with its own tone controls, Gain, Master and the cabinet voiced output. Its maker says that it holds the preamp of the Legacy amplifier with the same stages and tone networks on 260 V; so every part between the four triodes stands here with the value of the drawing of that amplifier (1999): "
            "220 k plates, the small capacitors that let only highs past each 470 k, both passive tone networks with their 1 M pots, the presence that is a resistor and 2.2 nF at the volume pot, and the bright capacitor of the clean channel. Grid current and moving bias are solved. "
            "Ours: which half of a tube the clean channel ends in, how much Gain adds (8 dB, at the third grid), the level at the jack, and the voicing of the cabinet output, which is only described.",
            { picker ("channel", "Channel", 0, { "Drive", "Clean" }), dial ("master", "Master", 0, 10, 5), dial ("volume", "Volume", 0, 10, 5), dial ("drive", "Drive", 0, 10, 2.5), dial ("bass", "Bass", 0, 10, 5), dial ("mid", "Mid", 0, 10, 6), dial ("treble", "Treble", 0, 10, 5), dial ("presence", "Presence", 0, 10, 5),
              picker ("gain", "Gain", 0, { "Normal", "More" }), dial ("clean-volume", "Clean Volume", 0, 10, 4), dial ("clean-bass", "Clean Bass", 0, 10, 5), dial ("clean-mid", "Clean Mid", 0, 10, 6), dial ("clean-treble", "Clean Treble", 0, 10, 5), toggle ("clean-presence", "Clean Presence", false),
              picker ("output", "Output", 0, { "Output", "Cab Voiced" }) });
    }
    double tailSeconds() const noexcept override { return 0.4; }

private:
    static constexpr double kGrid = 110.0e-12;       // what a grid holds with the gain of its stage, and the wire to it
    void setUp() override
    {
        // The last of each is what the parts behind it take in the middle of the band. The first tube stands here twice: it feeds two different networks.
        static const Loaded tables[6] { Loaded ({ 260.0, 220.0e3, 910.0, 1.0e-6, 450.0e3 }), Loaded ({ 260.0, 220.0e3, 1500.0, 1.0e-6, 350.0e3 }), Loaded ({ 260.0, 150.0e3, 3300.0, 0.0, 640.0e3 }), Loaded ({ 260.0, 220.0e3, 2200.0, 47.0e-6, 140.0e3 }), Loaded ({ 260.0, 220.0e3, 1500.0, 0.0, 200.0e3 }), Loaded ({ 260.0, 220.0e3, 910.0, 1.0e-6, 140.0e3 }) };
        for (int i = 0; i < 6; ++i) { tube_[i].set (tables[i]); tube_[i].board.start(); tube_[i].board.source (1); }
        const double plate[] { tables[0].impedance, tables[1].impedance, tables[2].impedance, tables[3].impedance, tables[4].impedance };
        const auto grid = [] (Linear& b, int at) { b.c (at, 0, kGrid); b.device (at, 0); b.sense (at); };
        { auto& b = tube_[0].board; b.r (1, 2, 1.0e3); b.r (2, 0, 220.0e3); grid (b, 2); tube_[5].board = b; }
        { auto& b = tube_[1].board; b.r (1, 2, plate[0]); b.c (2, 3, 47.0e-9); b.r (3, 0, 4.7e6); b.c (3, 4, 2.2e-9); drive_ = b.pot (0, 5, 4, 500.0e3); b.c (5, 0, 560.0e-12); grid (b, 5); }
        { auto& b = tube_[2].board; b.r (1, 2, plate[1]); b.c (2, 0, 560.0e-12); b.c (2, 3, 2.2e-9); b.r (3, 0, 1.0e6); b.r (3, 4, 470.0e3); b.c (3, 4, 560.0e-12); b.c (4, 5, 4.7e-9); more_ = b.r (5, 0, 68.0e3); grid (b, 5); }
        { auto& b = tube_[3].board; b.r (1, 2, plate[2]); b.c (2, 0, 1120.0e-12); b.r (2, 3, 470.0e3); b.c (2, 6, 560.0e-12); b.r (6, 3, 220.0e3); b.c (3, 5, 2.2e-9); b.r (5, 0, 470.0e3); grid (b, 5); }
        { auto& b = tube_[4].board; clean_ = network (b, plate[0], 47.0e-9, 4.7e-9, 22.0e-9, 0.0); b.c (7, 10, 10.0e-9); b.r (10, 11, 470.0e3); shine_ = b.c (10, 11, 1.0e-12); b.r (11, 0, 220.0e3); far_ = b.pot (0, 12, 11, 1.0e6); b.c (12, 0, 82.0e-12); grid (b, 12); }
        { auto& b = driven_; b.start(); b.source (1); lead_ = network (b, plate[3], 10.0e-9, 10.0e-9, 11.1e-9, 560.0e-12); b.c (7, 10, 33.0e-9); b.r (10, 11, 47.0e3); loud_ = b.pot (0, 12, 11, 1.0e6); edge_ = b.r (12, 13, 500.0e3); b.c (13, 0, 2.2e-9); b.r (12, 0, 213.0e3); b.sense (12); }
        { auto& b = plain_; b.start(); b.source (1); b.r (1, 2, plate[4]); b.c (2, 3, 47.0e-9); b.r (3, 0, 213.0e3); b.sense (3); }
        const double fast = kFactor * rate(); step_ = 1.0 / fast; for (auto& t : tube_) t.board.at (fast); driven_.at (fast); plain_.at (fast);
        both ([&] (ReliquarySide& s) { s.over.setFactor (kFactor); s.rest.set (rate(), 12.0); s.box[0].highpass (rate(), 85.0, 0.9); s.box[1].peak (rate(), 125.0, 1.0, 3.0); s.box[2].peak (rate(), 420.0, 0.9, -4.0); s.box[3].peak (rate(), 2700.0, 1.1, 5.0); s.box[4].lowpass (rate(), 4600.0, 0.75); });
    }
    // The passive tone network of both channels, from the plate at 1 to the wiper of Treble at 7: bass and mid pot in one leg, treble pot between two capacitors in the other.
    struct Tone { int bass = 0, mid = 0, treble = 0; };
    static Tone network (Linear& b, double plate, double couple, double upper, double lower, double atPlate)
    {
        Tone t; b.r (1, 2, plate); if (atPlate > 0.0) b.c (2, 0, atPlate); b.c (2, 3, couple); b.r (3, 4, 100.0e3); t.bass = b.pot (6, 5, 4, 1.0e6); b.c (4, 5, upper); b.c (5, 6, lower); t.mid = b.r (6, 0, 25.0e3); b.r (5, 7, 100.0e3);
        b.c (3, 8, 250.0e-12); t.treble = b.pot (9, 7, 8, 1.0e6); b.c (9, 0, 2.2e-9); return t;
    }
    static void turn (Linear& b, const Tone& t, double bass, double mid, double treble) noexcept { b.turn (t.bass, 1.0e6, 0.1 * bass); b.set (t.mid, 1.0 + 25.0e3 * audio (mid)); b.turn (t.treble, 1.0e6, 0.1 * treble); }
    void tune (bool now) noexcept override
    {
        tube_[1].board.turn (drive_, 500.0e3, audio (value (drive))); tube_[2].board.set (more_, picked (gain) == 1 ? 220.0e3 : 68.0e3); turn (driven_, lead_, value (bass), value (mid), value (treble)); driven_.turn (loud_, 1.0e6, 0.1 * value (volume)); driven_.set (edge_, 1.0 + 500.0e3 * audio (value (presence)));
        auto& c = tube_[4].board; turn (c, clean_, value (cleanBass), value (cleanMid), value (cleanTreble)); c.setCap (shine_, 1.0e-12 + 330.0e-12 * value (cleanPresence)); c.turn (far_, 1.0e6, 0.1 * value (cleanVolume));
        for (auto& t : tube_) t.board.work(); driven_.work(); plain_.work(); (void) now; out_ = kOut * audio (value (master)) / kVolts;
    }
    void clear (ReliquarySide& s) noexcept override { s.over.reset(); s.rest.reset(); for (auto& q : s.box) q.reset(); for (int i = 0; i < 6; ++i) tube_[i].clear (s.tube[i]); s.driven = s.plain = {}; }
    double run (ReliquarySide& s, double x) noexcept override
    {
        const bool clean = picked (channel) == 1;
        double y = s.over.process (kVolts * x, [&] (double v)
        {
            v = within (v, 20.0);
            if (clean) return 4.0 * plain_.run (s.plain, tube_[4].process (s.tube[4], tube_[5].process (s.tube[5], v, step_), step_));
            for (int i = 0; i < 4; ++i) v = tube_[i].process (s.tube[i], v, step_);
            return driven_.run (s.driven, v);
        });
        y = s.rest.high (y) * out_; if (picked (output) == 1) for (auto& q : s.box) y = q.process (y); return y;
    }
    static constexpr int kFactor = 4; static constexpr double kOut = 0.36;
    Tube tube_[6]; Linear driven_, plain_; Tone clean_, lead_; int drive_ = 0, more_ = 0, shine_ = 0, far_ = 0, loud_ = 0, edge_ = 0; double step_ = 1.0, out_ = 1.0;
};
} // namespace

void addReliquaryPreamp (Registry& r) { enter<Reliquary> (r); }
} // namespace mr::drive
