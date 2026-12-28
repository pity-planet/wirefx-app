// Two germanium transistors in one, and a third whose supply is set by a control:
// Balance starves it, so that it moves from a full wave to a thin, spitting one.
#include "IconParts.h"

namespace mr::fuzz
{
namespace
{
using namespace icon;
enum Role { sustain, timbre, balance, level, heat };

class BrambleVoice : public Chain<1>
{
public:
    void prepare (double rate)
    {
        begin();
        Net& n = nets_[0];
        front_.addTo (n);
        n.supply ("va", "0", kBattery);
        n.C ("jack", "b1", 100.0e-9); n.R ("b1", "0", 100.0e3); n.R ("va", "b1", 470.0e3);
        q_[0] = n.bjt ("c", "b1", "e1", germanium (65.0)); n.R ("e1", "0", 10.0e3);
        q_[1] = n.bjt ("c", "e1", "e2", germanium (75.0)); n.R ("va", "c", 10.0e3); n.R ("e2", "0", 3.3e3); n.C ("e2", "0", 4.7e-6);
        n.C ("c", "s", 4.7e-6); sustain_ = n.pot ("0", "b3", "s", 100.0e3, Taper::linear, 0.8);
        n.diode ("0", "b3", kGeDiode);
        q_[2] = n.bjt ("c3", "b3", "0", germanium (90.0, 1.5e-6));
        n.R ("va", "top", 27.0e3); balance_ = n.pot ("0", "bw", "top", 10.0e3, Taper::linear, 0.7); n.R ("bw", "c3", 15.0e3);
        n.C ("c3", "full", 100.0e-9); n.C ("c3", "thin", 1.0e-9); n.R ("thin", "0", 10.0e3);
        timbre_ = n.pot ("thin", "tw", "full", 100.0e3, Taper::linear, 0.5);
        level_ = n.pot ("0", "out", "tw", 1.0e6, Taper::audio, 1.0);
        n.output ("out"); n.output ("c3");
        n.resolvePairs (0.01); n.watch (0, 0.003);
        n.prepare (0.5 * rate);
        block_.set (rate, 10.0);
    }
    void control (int role, double value) noexcept
    {
        if (front_.control (role, value)) return;
        Net& n = nets_[0];
        const double x = fraction (value);
        switch (role)
        {
            case sustain: n.setPot (sustain_, x); break;
            case timbre:  n.setPot (timbre_, x); break;
            case balance: n.setPot (balance_, x); break;
            case level:   n.setPot (level_, x); break;
            case heat:    for (const int q : q_) n.setLeakage (q, std::exp2 (0.4 * (value - 5.0))); break;
        }
    }
    void   reset() noexcept             { settle(); }
    double tick (double volts) noexcept { return -block_.high (solve (-volts * front_.share())); }

private:
    int sustain_ = 0, timbre_ = 0, balance_ = 0, level_ = 0, q_[3] {};
};
} // namespace

void addBramble (Registry& r)
{
    addPedal<BrambleVoice> (r, Method::circuit, "fuzz.bramble", "Bramble Fuzz", "Baldwin-Burns Buzzaround",
        "All three germanium transistors, the diode and the three controls are solved together from one build document. "
        "Balance is the voltage the last transistor lives on, so it turns the loudness as well; at 0 it is silent, like the original. "
        "Gain and leakage of the transistors are typical values for their kind. Level, Heat, pickup, equaliser and Direct are additions.",
        { dial (sustain, "sustain", "Sustain", 8.0f), dial (balance, "balance", "Balance", 7.0f), dial (timbre, "timbre", "Timbre", 5.0f), dial (level, "level", "Level", 5.5f),
          dial (heat, "heat", "Heat", 5.0f), icon::guitarKnob(), icon::pickupKnob(), lowBand(), midBand(), highBand(), direct(), trim (6.0f) });
}
} // namespace mr::fuzz
