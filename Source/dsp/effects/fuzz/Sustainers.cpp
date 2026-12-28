// The four-transistor sustain fuzz. One netlist and four sets of values: triangle,
// violet, red and black, and green Russian. Resistors and capacitors are numbered as
// in the published comparison tables of the versions.
#include "Pedal.h"

namespace mr::fuzz
{
namespace
{
struct SustainValues
{
    BjtModel q;
    double r1, r2, r4, r5, c1, c2, c3;                   // input stage
    double r6;                                           // foot of the sustain pot
    double r7, r10, r11, c5, c6;                         // first clipping stage
    double r12, r15, r16, c8, c9;                        // second clipping stage
    double r17, c10, c11, r18;                           // tone stage
    double r20, r21, r22;                                // recovery stage
    bool undamped = true;                                // see Guitar::addTo
};

constexpr BjtModel kMediumGain { 1.0e-14, 220.0, 3.0 }, kHighGain { 1.0e-14, 400.0, 3.0 };

constexpr SustainValues kTriangle { kMediumGain,
    33.0e3, 100.0e3, 15.0e3, 100.0, 100.0e-9, 500.0e-12, 100.0e-9,   820.0,
    8.2e3, 10.0e3, 100.0, 500.0e-12, 100.0e-9,     8.2e3, 15.0e3, 100.0, 500.0e-12, 100.0e-9,
    33.0e3, 10.0e-9, 4.0e-9, 33.0e3,               390.0e3, 12.0e3, 2.7e3 };
constexpr SustainValues kViolet { kMediumGain,
    39.0e3, 100.0e3, 15.0e3, 100.0, 100.0e-9, 560.0e-12, 100.0e-9,   1.0e3,
    8.2e3, 10.0e3, 100.0, 560.0e-12, 100.0e-9,     8.2e3, 15.0e3, 100.0, 560.0e-12, 100.0e-9,
    39.0e3, 12.0e-9, 4.0e-9, 39.0e3,               390.0e3, 10.0e3, 2.7e3, false };
constexpr SustainValues kRedBlack { kHighGain,
    39.0e3, 47.0e3, 15.0e3, 100.0, 10.0e-6, 470.0e-12, 1.0e-6,       1.0e3,
    10.0e3, 15.0e3, 150.0, 470.0e-12, 1.0e-6,      10.0e3, 15.0e3, 150.0, 470.0e-12, 1.0e-6,
    39.0e3, 10.0e-9, 4.0e-9, 22.0e3,               430.0e3, 15.0e3, 3.3e3 };
constexpr SustainValues kRussian { kHighGain,
    39.0e3, 100.0e3, 12.0e3, 390.0, 100.0e-9, 470.0e-12, 100.0e-9,   1.0e3,
    10.0e3, 12.0e3, 390.0, 470.0e-12, 47.0e-9,     10.0e3, 12.0e3, 390.0, 470.0e-12, 47.0e-9,
    20.0e3, 10.0e-9, 3.9e-9, 22.0e3,               470.0e3, 10.0e3, 2.7e3 };

enum Role { sustain, tone, level, guitar, source, toneStage };

template <const SustainValues& V>
class SustainVoice
{
public:
    static constexpr int kOversampling = 8;
    static constexpr double kTail = 0.5;

    void prepare (double rate)
    {
        net_ = Net();
        Net& n = net_;
        guitar_.addTo (n, V.undamped);
        n.supply ("battery", "0", 9.0);

        // Common emitter with feedback from collector to base for bias and gain.
        // Only the first can be driven into saturation; the diodes hold the collectors of
        // the next two, and the tone stage loses too much for the last.
        const auto stage = [&n] (bool first, const char* b, const char* c, const char* e, double toGround, double load, double emitter, double treble)
        {
            n.R (b, "0", toGround); n.R (b, c, 470.0e3); n.C (b, c, treble);
            n.R ("battery", c, load); n.R (e, "0", emitter);
            if (first) n.bjt (c, b, e, V.q); else n.bjtForward (c, b, e, V.q);
        };
        n.R ("jack", "n1", V.r1); n.C ("n1", "b1", V.c1);
        stage (true, "b1", "c1", "e1", V.r2, V.r4, V.r5, V.c2);
        n.C ("c1", "s3", V.c3); n.R ("s1", "0", V.r6);
        sustain_ = n.pot ("s1", "s2", "s3", 100.0e3, Taper::linear, 0.7);

        n.C ("s2", "n2", 100.0e-9); n.R ("n2", "b2", V.r7);
        stage (false, "b2", "c2", "e2", 100.0e3, V.r10, V.r11, V.c5);
        n.C ("b2", "d2", V.c6); n.diodePair ("d2", "c2", {}, {});

        n.C ("c2", "n3", 100.0e-9); n.R ("n3", "b3", V.r12);
        stage (false, "b3", "c3", "e3", 100.0e3, V.r15, V.r16, V.c8);
        n.C ("b3", "d3", V.c9); n.diodePair ("d3", "c3", {}, {});

        // Low-pass against high-pass, the pot fades between them. The way around the
        // stage has a resistor that loses as much as the stage does in the middle.
        n.R ("c3", "lp", V.r17); n.C ("lp", "0", V.c10);
        n.C ("c3", "hp", V.c11); n.R ("hp", "0", V.r18);
        tone_ = n.pot ("lp", "tw", "hp", 100.0e3, Taper::linear, 0.5);
        shaped_ = n.variable ("tw", "mix", kClosed);
        around_ = n.variable ("c3", "mix", kOpen);

        n.C ("mix", "b4", 100.0e-9); n.R ("b4", "0", 100.0e3); n.R ("battery", "b4", V.r20);
        n.bjtForward ("c4", "b4", "e4", V.q); n.R ("battery", "c4", V.r21); n.R ("e4", "0", V.r22);
        n.C ("c4", "o", 100.0e-9);
        level_ = n.pot ("0", "out", "o", 100.0e3, Taper::linear, 1.0);
        n.output ("out");
        n.prepare (rate);
    }

    void control (int role, double value) noexcept
    {
        switch (role)
        {
            case sustain:   net_.setPot (sustain_, fraction (value)); break;
            case tone:      net_.setPot (tone_, fraction (value)); break;
            case level:     net_.setPot (level_, fraction (value)); break;
            case guitar:    volume_ = value; guitar_.set (net_, volume_, kind_); break;
            case source:    kind_ = (int) value; guitar_.set (net_, volume_, kind_); break;
            case toneStage: net_.setOhms (shaped_, value > 0.5 ? kClosed : kOpen); net_.setOhms (around_, value > 0.5 ? kOpen : 160.0e3); break;
        }
    }

    void   reset() noexcept              { net_.reset(); }
    double tick (double volts) noexcept  { return net_.process (volts * guitar_.share()); }
    int    numNets() const noexcept      { return 1; }
    Net&   net (int) noexcept            { return net_; }

private:
    static constexpr double kClosed = 1.0, kOpen = 1.0e9;
    Net net_;
    Guitar guitar_;
    int sustain_ = 0, tone_ = 0, level_ = 0, shaped_ = 0, around_ = 0, kind_ = 0;
    double volume_ = 10.0;
};

std::vector<Knob> sustainKnobs (float levelDefault, float trimDefault)
{
    return { dial (sustain, "sustain", "Sustain", 7.0f), dial (tone, "tone", "Tone", 5.0f), dial (level, "level", "Level", levelDefault),
             guitarVolume (guitar), pickup (source), lowBand(), midBand(), highBand(), direct(), trim (trimDefault) };
}
} // namespace

void addLoam (Registry& r)
{
    addPedal<SustainVoice<kTriangle>> (r, Method::circuit, "fuzz.loam", "Loam Sustainer", "Electro-Harmonix Big Muff Pi, version 1 (triangle knobs, about 1971)",
        "All four transistor stages, both diode clippers and the tone network are solved together from traced values. "
        "The transistors carry house numbers; typical data of their type are used. Pickup, equaliser and Direct are additions.",
        sustainKnobs (6.3f, 3.5f));
}
void addHeather (Registry& r)
{
    addPedal<SustainVoice<kViolet>> (r, Method::circuit, "fuzz.heather", "Heather Sustainer", "Electro-Harmonix Big Muff Pi, version 2 (Ram's Head, violet, 1973)",
        "Solved like the triangle version, with the values traced from eight identical units of 1973. Other value sets "
        "of that year exist. Pickup, equaliser and Direct are additions.",
        sustainKnobs (8.2f, 3.0f));
}
void addMarl (Registry& r)
{
    addPedal<SustainVoice<kRedBlack>> (r, Method::circuit, "fuzz.marl", "Marl Sustainer", "Electro-Harmonix Big Muff Pi, version 3 (red and black, 1976)",
        "Solved like the triangle version, with the values of the third version and high-gain transistors, whose exact "
        "gain is an estimate. The adaptor filter is left out. Pickup, equaliser and Direct are additions.",
        sustainKnobs (9.8f, 4.0f));
}
void addPeat (Registry& r)
{
    addPedal<SustainVoice<kRussian>> (r, Method::circuit, "fuzz.peat", "Peat Sustainer", "Sovtek (Electro-Harmonix) Big Muff Pi, version 7, green and black Russian",
        "Solved like the triangle version, with the values shared by the green and black Russian units. The gain of the "
        "transistors is an estimate. Tone Stage off, Blend, pickup and equaliser are additions.",
        { dial (sustain, "sustain", "Distortion", 7.0f), dial (tone, "tone", "Tone", 5.0f), dial (level, "level", "Level", 4.7f),
          guitarVolume (guitar), pickup (source), onOff (toneStage, "toneOn", "Tone Stage", 1.0f),
          percent (kBlend, "blend", "Blend", 100.0f), lowBand(), highBand(), trim (1.5f) });
}
} // namespace mr::fuzz
