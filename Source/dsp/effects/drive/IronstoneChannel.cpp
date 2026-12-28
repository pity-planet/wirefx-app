// A channel of a British console first built in 1970, from the maker's own drawings of 1970 to 1974: fifteen transistors that all run in class A, three transformers, and an
// equaliser with real coils. A microphone goes through one or two amplifiers of three transistors each, a line through one. Two more such
// amplifiers, wired the other way round, carry the equaliser in their feedback: highs and lows together on the first, the band in the middle on
// the second. A coil between two capacitors takes the depths away, and a power transistor with 47 ohms below it drives the transformer at the end.
#include "Desk.h"
#include "Net.h"
#include "../../core/CircuitEffect.h"

#include <cassert>

namespace mr::drive
{
namespace
{
// The three transistors in front, on two boards alike: the second inverts what the first has inverted, the third is a follower, and what it gives
// goes back to the emitter of the first. U is the input, P the output; a resistor between T and ground makes the gain larger.
const std::string kGainStage = R"(
R B1 u 0 120k;  C B2 u b1 10u;  R B3 b1 f1 68k;  Q T1 c1 b1 e1 BC184C;  C B4 c1 b1 100p;  C B5 b1 e1 1.5n;  R B6 c1 d1 47k;  R B7 d1 vn 33k;  C B8 d1 0 22u;  C B9 c1 0 680p;
Q T2 c2 c1 e2 BC184C;  R B10 vn c2 5.1k;  R B11 e2 f1 470;  R B12 f1 0 1.5k;  C B13 f1 0 125u;  C B14 e2 s2 22u;  R B15 s2 0 10k;  R B16 s2 u {back};
Q T3 vn c2 p1 BC184C;  R B17 p1 e1 2.2k;  R B18 e1 0 390;  C B19 e1 t 400u;  R B20 t 0 1.8k;  C B21 p1 0 1n;  C B22 p1 p 22u;  R B23 p 0 51k;
)";
// The amplifier of the equaliser: one transistor with gain, two followers behind it. The feedback for the resting point is inside, everything else outside.
std::string turner (const std::string& n, const std::string& in, const std::string& out)
{
    std::string text = R"(
C ?1 IN ?b 10u;  R ?2 IN 0 100k;  Q ?T1 ?c ?b ?e BC184C;  C ?3 ?c ?b 47p;  C ?4 ?b ?e 470p;  R ?5 vd ?c 27k;  R ?6 ?e 0 3.3k;  C ?7 ?e 0 100u;  C ?8 ?c 0 680p;
R ?9 ?c ?g 120k;  C ?10 ?c ?g 22u;  R ?11 vd ?g 180k;  Q ?T2 vd ?g ?h BC184C;  R ?12 ?h 0 180k;  Q ?T3 vd ?h ?o BC184C;  R ?13 ?o ?f 3.6k;  R ?14 ?f 0 820;  R ?15 ?b ?f 39k;
R ?16 ?o 0 3.9k;  C ?17 ?o 0 1n;  C ?18 ?o OUT 22u;  R ?19 OUT 0 10k;
)";
    const auto put = [&text] (const std::string& what, const std::string& by) { for (size_t at = 0; (at = text.find (what, at)) != std::string::npos; at += by.size()) text.replace (at, what.size(), by); };
    put ("OUT", out); put ("IN", in); put ("?", n);
    return text;
}
std::string with (std::string text, const std::string& back) { text.replace (text.find ("{back}"), 6, back); return text; }

// Supplies: 24 V less what 12, 270 and 120 ohms take from it.
const std::string kFirst = "V VN vn 0 21.6;  IN in;  [mic=low] R M1 in u 3.65k;  [mic=high] R M2 in u 1.25k;  C M3 u 0 180p;  R M4 t 0 91;  OUT p;\n" + with (kGainStage, "15k");
const std::string kSecond = R"(
V VN vn 0 21.6;  IN in;  OUT p;
# the first amplifier, a microphone or a line, each with what stands behind it
[from=amp] R F1 in s 5;  [from=low] R F2 in s 3.65k;  [from=high] R F3 in s 1.25k;  [from=line] R F4 in s 53;  [from=low|high] C F5 s 0 180p;  [from=line] C F6 s 0 2.2n;
[step=m80|m75|m70|m50|m45|m40|l20] R S1 s u 1;
# behind the first amplifier
[from=amp] R S2 s a1 3.9k;  [from=amp] R S3 a1 a2 3.3k;  [from=amp] R S4 a2 a3 2.7k;  R S5 a3 0 2.7k;  R S6 a1 0 100M;  R S7 a2 0 100M;
[step=m65] R S8 a1 u 1;  [step=m60] R S9 a2 u 1;  [step=m55] R S10 a3 u 1;
# a microphone without it
[step=m45] R S11 u 0 18k;  [step=m40] R S12 u 0 12k;  [step=m35] R S13 s u 2.2k;  [step=m35] R S14 u 0 3.9k;  [step=m30] R S15 s u 3.3k;  [step=m30] R S16 u 0 1.8k;
[step=m25] R S17 s u 3.9k;  [step=m25] R S18 u 0 1k;  [step=m20] R S19 s u 4.3k;  [step=m20] R S20 u 0 510;
# a line
[from=line] R S21 s 0 2.2k;  [from=line] R S22 s b1x 430;  [from=line] R S23 b1x b2x 270;  [from=line] R S24 b2x b3x 150;  [from=line] R S25 b3x b4x 82;  [from=line] R S26 b4x b5x 47;  [from=line] R S27 b5x b6x 27;
R S28 b6x 0 33;  R S29 b1x 0 10M;  R S30 b2x 0 10M;  R S31 b3x 0 10M;  R S32 b4x 0 10M;  R S33 b5x 0 10M;
[step=l15] R S34 b1x u 1;  [step=l10] R S35 b2x u 1;  [step=l5] R S36 b3x u 1;  [step=l0] R S37 b4x u 1;  [step=lp5] R S38 b5x u 1;  [step=lp10] R S39 b6x u 1;
# the switch raises the gain as well
[step=m80|m50] R S40 t 0 120;  [step=m75|m45] R S41 t 0 330;
# what hangs on it: both halves of the equaliser and the way past it
R S42 p 0 4k;
)" + with (kGainStage, "18k");
const std::string kEqualiser = R"(
V VD vd 0 23.2;  IN f;  OUT k;
# highs and lows
R H1 f 0 39k;  R H2 f p1 620;  C H3 p1 p2 22n;  P HIGH n2 j p2 10k B;  C H4 n2 n1 22n;  R H5 n1 h 620;  C H6 j m 15n;  R H7 j 0 100M;
R L1 f a 6.8k;  R L2 v h 6.8k;  [low=f35|f60|f110|f220] P LOW v w a 50k B;  R L3 w m 12k;  C L4 w m 10n;  R L5 kk 0 12k;  [low=off] R L6 a w 1;  [low=off] R L7 v w 1;
[low=f35] C L8 a kk 200n;  [low=f35] C L9 v kk 200n;  [low=f60] C L10 a kk 100n;  [low=f60] C L11 v kk 100n;  [low=f110] C L12 a kk 47n;  [low=f110] C L13 v kk 47n;  [low=f220] C L14 a kk 15n;  [low=f220] C L15 v kk 15n;
C L16 m h 470p;
# the band in the middle: two coils, one of them with taps
R> W1 h i 1;  R P1 i x 6.8k;  R P2 x o 6.8k;  R P3 x m2 8.2k;  R P4 m2 y 2.7k;  C P5 m2 o 180p;  P PRESENCE o q i 10k B;
[mid=f360] L P6 y z1 1.95;  [mid=f360] C P7 z1 q 100n;  [mid=f700] L P8 y z1 1.1;  [mid=f700] C P9 z1 q 47n;  [mid=f1600] L P10 y z1 0.45;  [mid=f1600] C P11 z1 q 22n;
[mid=f3200|f4800|f7200] L P12 y z1 0.2;  [mid=f3200] C P13 z1 q 12.2n;  [mid=f4800] C P14 z1 q 4.7n;  [mid=f7200] C P15 z1 q 2.42n;  R P16 z1 0 100M;
# the depths: capacitor, coil, capacitor
R> G1 o g1 1.2k;  [cut=off] C G2 g1 g2 22u;  [cut=f50] C G3 g1 g3 1u;  [cut=f50] L G4 g3 0 10;  [cut=f50] R G5 g3 0 375k;  [cut=f50] C G6 g3 g2 1u;
[cut=f80] C G7 g1 g3 470n;  [cut=f80] L G8 g3 0 7;  [cut=f80] R G9 g3 0 263k;  [cut=f80] C G10 g3 g2 470n;  [cut=f160] C G11 g1 g3 220n;  [cut=f160] L G12 g3 0 3;  [cut=f160] R G13 g3 0 113k;  [cut=f160] C G14 g3 g2 220n;
[cut=f300] C G15 g1 g3 122n;  [cut=f300] L G16 g3 0 1.3;  [cut=f300] R G17 g3 0 49k;  [cut=f300] C G18 g3 g2 122n;  R G19 g3 0 100M;  R G20 g2 0 39k;  R G21 g2 k 1;  R G22 k 0 5.1k;  R G23 k 0 40k;
)" + turner ("X", "m", "h") + turner ("Y", "m2", "o");
const std::string kPast = "IN f;  OUT k;  C E1 f e 22u;  R E2 e 0 39k;  R E3 e k 2.7k;  R E4 k 0 5.1k;  R E5 k 0 40k;\n";
const std::string kLast = R"(
V VM vm 0 23.2;  IN l;  OUT s1;  C O1 l a 10u;  R O2 a b 2.2k;  C O3 c b 220p;  C O4 b e 4.7n;  Q T1 c b e BC184C;  R O5 vm c 68k;  R O6 e 0 1.2k;  R O7 e f 3.3k;  C O8 e f 330p;  C O9 o f 80u;
R O10 e k 1.5k;  C O11 k 0 100u;  Q T2 o c e2 BC184C;  R O12 e2 0 18k;  Q T3 o e2 e3 BDY61;  R O13 e3 0 47;  R O14 e3 w 3.3k;  R O15 w 0 1.4k;  R O16 b w 56k;  C O17 vm e3 80u;
X LO o half vm s1 0 LO1166;  R O18 s1 r 1.5k;  C O19 r 0 10n;  R O20 s1 0 600;
)";

const std::vector<std::string> kSteps { "m80", "m75", "m70", "m65", "m60", "m55", "m50", "m45", "m40", "m35", "m30", "m25", "m20", "lp10", "lp5", "l0", "l5", "l10", "l15", "l20" };

struct IronSide { dsp::Oversampler over; Net::State first, second, equaliser, past, last; };

class IronstoneChannel : public Desk<IronSide>
{
    enum { sensitivity, high, presence, presenceHz, low, lowHz, cut, phase, equ, impedance, fader, level };
public:
    IronstoneChannel() : Desk (describe()) {}
    static EffectInfo describe()
    {
        EffectInfo i = behaves ("drive.ironstone", "Ironstone Channel", "Neve 1073",
            "The whole channel, solved from the maker's drawings of 1970 to 1974: microphone and line input, both gain boards, the equaliser with its coils, the output stage with its transformer into 600 ohms. Every resistor and capacitor in the way of the sound is theirs. "
            "The drawings do not give the coils and transformers: the coils follow from the printed frequencies, ratios and resistances of the transformers from the data of the parts sold for them today, 1 H at the last one is a guess, and their cores never saturate here. "
            "Sensitivity is the level the channel wants to hear. A guitar or a bass is at home at Line -10 to -20; Mic -20 and below drives the transistors into their limits. The two positions Off of that switch are left out. The supplies behind their filters stand still. "
            "Fader is what a console puts between the two pins that are linked on the module: down with it, and only the first stages are overdriven. Level is ours.",
            { picker ("sensitivity", "Sensitivity", 15, { "Mic -80", "Mic -75", "Mic -70", "Mic -65", "Mic -60", "Mic -55", "Mic -50", "Mic -45", "Mic -40", "Mic -35", "Mic -30", "Mic -25", "Mic -20",
                                                          "Line +10", "Line +5", "Line 0", "Line -5", "Line -10", "Line -15", "Line -20" }),
              dial ("high", "High Frequency", 0, 10, 5), dial ("presence", "Presence", 0, 10, 5), picker ("presence-hz", "Presence Frequency", 3, { "Off", "360 Hz", "700 Hz", "1.6 kHz", "3.2 kHz", "4.8 kHz", "7.2 kHz" }),
              dial ("low", "Low Frequency", 0, 10, 5), picker ("low-hz", "Low Frequency Turnover", 3, { "Off", "35 Hz", "60 Hz", "110 Hz", "220 Hz" }), picker ("cut", "HP Filter", 0, { "Off", "50 Hz", "80 Hz", "160 Hz", "300 Hz" }),
              picker ("phase", "Phase", 0, { "Normal", "Reversed" }), picker ("equ", "EQU", 1, { "Out", "In" }), picker ("impedance", "Mic Impedance", 0, { "Low, 300 ohm", "High, 1200 ohm" }),
              dial ("fader", "Fader", -40, 0, 0, mr::Unit::decibel), dial ("level", "Level", -36, 12, 0, mr::Unit::decibel) });
        i.method = Method::circuit;
        return i;
    }
    double tailSeconds() const noexcept override { return 1.0; }

    // For tests.
    bool solved() const noexcept { return ok_; }
    const std::string& error() const noexcept { return error_; }
    double volts (int board, const std::string& node) const { return nets_[(size_t) board].voltage (*at (const_cast<IronSide&> (rest_), board), node); }

private:
    static Net::State* at (IronSide& s, int board) noexcept { Net::State* const all[] { &s.first, &s.second, &s.equaliser, &s.past, &s.last }; return all[board]; }
    void setUp() override
    {
        const std::vector<Selector> none;
        const std::string* const texts[] { &kFirst, &kSecond, &kEqualiser, &kPast, &kLast };
        const std::vector<Selector> switches[] { { { "mic", { "low", "high" } } }, { { "from", { "amp", "low", "high", "line" } }, { "step", kSteps } },
            { { "low", { "off", "f35", "f60", "f110", "f220" } }, { "mid", { "off", "f360", "f700", "f1600", "f3200", "f4800", "f7200" } }, { "cut", { "off", "f50", "f80", "f160", "f300" } } }, none, none };
        ok_ = true;
        for (size_t b = 0; b < 5; ++b)
        {
            nets_[b] = Net();
            if (! nets_[b].compile (*texts[b], switches[b])) { ok_ = false; error_ = nets_[b].error(); return; }
        }
        pick (picked (sensitivity));
        for (int b = 0; b < 5; ++b) if (! nets_[(size_t) b].prepare (kOver * rate(), *at (rest_, b))) { ok_ = false; error_ = "no point of rest on board " + std::to_string (b + 1); return; }
        both ([this] (IronSide& s) { s = rest_; s.over.setFactor (kOver); });
        out_ = gain (level); link_ = gain (fader);
    }
    // Which way a sound takes: over how many amplifiers, and with what in front.
    void pick (int step) noexcept
    {
        step_ = step; line_ = step >= 13; two_ = step < 6; const bool highZ = picked (impedance) == 1;
        ratio_ = line_ ? 0.25 : highZ ? 2.0 : 4.0;
        nets_[0].setSelector (0, highZ ? 1 : 0); nets_[1].setSelector (0, line_ ? 3 : two_ ? 0 : highZ ? 2 : 1); nets_[1].setSelector (1, step);
        nets_[2].setSelector (0, picked (lowHz)); nets_[2].setSelector (1, picked (presenceHz)); nets_[2].setSelector (2, picked (cut));
    }
    double gain (int p) const noexcept { return dsp::dbToGain (value (p)); }
    void tune (bool now) noexcept override
    {
        if (! ok_) return;
        if (now) pick (picked (sensitivity));
        nets_[2].setPot (0, 0.1 * value (high)); nets_[2].setPot (1, 0.1 * value (low)); nets_[2].setPot (2, 0.1 * value (presence));
        turned_ = picked (phase) == 1 ? -1.0 : 1.0; in_ = picked (equ) == 1;
        const double o = gain (level), l = gain (fader);
        if (now) { out_ = o; link_ = l; outStep_ = linkStep_ = 0.0; } else { outStep_ = (o - out_) / kInterval; linkStep_ = (l - link_) / kInterval; }
    }
    void clear (IronSide& s) noexcept override
    {
        s.over.reset(); if (! ok_) return;
        for (int b = 0; b < 5; ++b) nets_[(size_t) b].settle (*at (s, b));
    }
    double run (IronSide& s, double x) noexcept override
    {
        if (! ok_) return x;
        if (&s == lead_ || lead_ == nullptr) { lead_ = &s; out_ += outStep_; link_ += linkStep_; }
        const double y = s.over.process (kFullScaleVolts * x, [&] (double v)
        {
            v = ratio_ * (v > -20.0 ? (v < 20.0 ? v : 20.0) : (v <= -20.0 ? -20.0 : 0.0));
            if (two_) v = nets_[0].process (s.first, v);
            v = nets_[1].process (s.second, v);
            v = in_ ? nets_[2].process (s.equaliser, v) : nets_[3].process (s.past, v);
            return nets_[4].process (s.last, link_ * v);
        });
        return turned_ * out_ * y / kFullScaleVolts;
    }

    static constexpr int kOver = 4;
    std::array<Net, 5> nets_;
    IronSide rest_;
    const IronSide* lead_ = nullptr;                                 // the side that is always played moves the two gains
    std::string error_;
    double ratio_ = 0.25, turned_ = 1.0, out_ = 1.0, link_ = 1.0, outStep_ = 0.0, linkStep_ = 0.0;
    int step_ = 15; bool line_ = true, two_ = false, in_ = true, ok_ = false;
};
} // namespace

void addIronstoneChannel (Registry& r) { enter<IronstoneChannel> (r); }
} // namespace mr::drive
