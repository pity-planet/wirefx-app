// Equalisers whose bands move, and the cut filters. Everything glides over 20 ms;
// whatever is chosen from a list crosses over in 10 ms.
#include "EqDsp.h"
#include "FilterBlock.h"
#include "MotionDsp.h"

namespace mr::filter
{
namespace
{
constexpr double kGlideMs = 20.0, kCrossMs = 10.0;

// --- Four Band Bass Tone ------------------------------------------------------------
class BassTone : public FilterBlock
{
public:
    enum Param { low, lowMid, lowMidFreq, highMid, highMidFreq, high };
    explicit BassTone (const EffectInfo& i) : FilterBlock (i) { for (int k : { low, lowMid, highMid, high }) glide (k, kGlideMs); }
    double tailSeconds() const noexcept override { return 0.05; }

protected:
    void start() override
    {
        for (auto& s : side_)
        {
            s.low.prepare (rate()); s.high.prepare (rate());
            for (auto* m : { &s.lowMid, &s.highMid }) m->prepare (rate(), kCrossMs, [this] (EqSection& e) { e.prepare (rate()); });
        }
    }
    void clear() noexcept override { for (auto& s : side_) { s.low.reset(); s.high.reset(); s.lowMid.reset(); s.highMid.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    void control() noexcept override
    {
        static constexpr double lowCentres[] { 250.0, 500.0, 1000.0 }, highCentres[] { 750.0, 1500.0, 3000.0 };
        constexpr double shelfQ = 0.6, midQ = 0.9;
        const int n = fresh() ? 0 : kTick;
        for (auto& s : side_)
        {
            if (moved (low))  s.low.aimLowShelf (100.0, shelfQ, value (low), n);
            if (moved (high)) s.high.aimHighShelf (5000.0, shelfQ, value (high), n);
            s.lowMid.choose (selected (lowMidFreq), n, [&] (EqSection& e, int k, int samples) { if (samples == 0 || moved (lowMid)) e.aimBell (lowCentres[k], midQ, value (lowMid), samples); });
            s.highMid.choose (selected (highMidFreq), n, [&] (EqSection& e, int k, int samples) { if (samples == 0 || moved (highMid)) e.aimBell (highCentres[k], midQ, value (highMid), samples); });
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.high.process (s.highMid.process (s.lowMid.process (s.low.process (in[i]))));
    }

private:
    struct Side { EqSection low, high; Relay<EqSection> lowMid, highMid; };
    std::array<Side, 2> side_;
};

// --- Six Stage Parametric ---------------------------------------------------------------
class SixStage : public FilterBlock
{
public:
    enum Param
    {
        gain,
        band1Gain, band1Freq, band1Width, band1On, band2Gain, band2Freq, band2Width, band2On,
        band3Gain, band3Freq, band3Width, band3On, band4Gain, band4Freq, band4Width, band4On,
        hpOn, hpFreq, hpQ, lpOn, lpFreq, lpQ,
        lsOn, lsFreq, lsWidth, lsGain, hsOn, hsFreq, hsWidth, hsGain, kParams
    };
    explicit SixStage (const EffectInfo& i) : FilterBlock (i) { for (int k = 0; k < kParams; ++k) glide (k, kGlideMs); }
    double tailSeconds() const noexcept override
    {
        double longest = 0.05;
        for (int k = band1Gain; k < hpOn; k += 4) if (isOn (k + 3)) longest = std::max (longest, bellSeconds (target (k + 1), bellQ (target (k + 2)), target (k)));
        if (isOn (lsOn)) longest = std::max (longest, bellSeconds (target (lsFreq), shelfQ (target (lsWidth)), target (lsGain)));
        if (isOn (hpOn)) longest = std::max (longest, ringSeconds (target (hpFreq), std::max (target (hpQ), 0.1)));
        return 0.03 + longest;
    }

    static double bellQ (double width) noexcept
    {
        const double ratio = std::pow (2.0, threePointLog (0.125, 0.7, 4.0, width));     // upper over lower edge
        return std::sqrt (ratio) / (ratio - 1.0);
    }
    static double shelfQ (double width) noexcept { return blendLog (1.2, 0.4, width); }

protected:
    void start() override
    {
        for (auto& s : side_)
        {
            for (auto& b : s.bells) b.prepare (rate());
            s.low.prepare (rate()); s.high.prepare (rate());
            s.highpass.prepare (rate(), kCrossMs, [this] (Cut& c) { c.prepare (rate(), true); });
            s.lowpass.prepare (rate(), kCrossMs, [this] (Cut& c) { c.prepare (rate(), false); });
        }
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { for (auto& b : s.bells) b.reset(); s.low.reset(); s.high.reset(); s.highpass.reset(); s.lowpass.reset(); }
    }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (gain)), 0.0 }; }
    void control() noexcept override
    {
        const int n = fresh() ? 0 : kTick;
        // A switch takes its stage to 0 dB and back.
        static constexpr int switches[kStages] { band1On, band2On, band3On, band4On, lsOn, hsOn };
        bool stepping[kStages];
        for (int k = 0; k < kStages; ++k)
        {
            const double before = share_[k].value;
            stepping[k] = share_[k].toward (isOn (switches[k]) ? 1.0 : 0.0, 5.0, tickRate(), fresh()) != before;
        }
        for (auto& s : side_)
        {
            for (int k = 0; k < 4; ++k)
            {
                const int at = band1Gain + 4 * k;
                if (stepping[k] || moved (at) || moved (at + 1) || moved (at + 2))
                    s.bells[(size_t) k].aimBell (value (at + 1), bellQ (value (at + 2)), value (at) * share_[k].value, n);
            }
            if (stepping[4] || moved (lsFreq) || moved (lsWidth) || moved (lsGain)) s.low.aimLowShelf (value (lsFreq), shelfQ (value (lsWidth)), value (lsGain) * share_[4].value, n);
            if (stepping[5] || moved (hsFreq) || moved (hsWidth) || moved (hsGain)) s.high.aimHighShelf (value (hsFreq), shelfQ (value (hsWidth)), value (hsGain) * share_[5].value, n);
            s.highpass.choose (isOn (hpOn) ? 1 : 0, n, [&] (Cut& c, int on, int samples) { if (samples == 0 || moved (hpFreq) || moved (hpQ)) c.aimPair (on == 1, value (hpFreq), std::max (value (hpQ), 0.1), samples); });
            s.lowpass.choose (isOn (lpOn) ? 1 : 0, n, [&] (Cut& c, int on, int samples) { if (samples == 0 || moved (lpFreq) || moved (lpQ)) c.aimPair (on == 1, value (lpFreq), std::max (value (lpQ), 0.1), samples); });
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i)
        {
            double x = s.low.process (s.lowpass.process (s.highpass.process (in[i])));
            for (auto& b : s.bells) x = b.process (x);
            out[i] = s.high.process (x);
        }
    }

private:
    static constexpr int kStages = 6;
    struct Side { std::array<EqSection, 4> bells; EqSection low, high; Relay<Cut> highpass, lowpass; };
    std::array<Side, 2> side_;
    Ease share_[kStages];
};

// --- Slope Cut -----------------------------------------------------------------------------
class SlopeCut : public FilterBlock
{
public:
    enum Param { hpFreq, lpFreq, hpSlope, lpSlope, level };
    explicit SlopeCut (const EffectInfo& i) : FilterBlock (i) { glide (hpFreq, kGlideMs); glide (lpFreq, kGlideMs); }
    double tailSeconds() const noexcept override
    {
        const auto one = [this] (int slope, int freq) { return selected (slope) == 0 ? 0.0 : ringSeconds (target (freq), selected (slope) == 4 ? 1.306563 : 1.0); };
        return 0.03 + one (hpSlope, hpFreq) + one (lpSlope, lpFreq);
    }

protected:
    void start() override
    {
        for (auto& s : side_)
        {
            s.highpass.prepare (rate(), kCrossMs, [this] (Cut& c) { c.prepare (rate(), true); });
            s.lowpass.prepare (rate(), kCrossMs, [this] (Cut& c) { c.prepare (rate(), false); });
        }
    }
    void clear() noexcept override { for (auto& s : side_) { s.highpass.reset(); s.lowpass.reset(); } }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (level)), 0.0 }; }
    void control() noexcept override
    {
        const int n = fresh() ? 0 : kTick;
        for (auto& s : side_)
        {
            s.highpass.choose (selected (hpSlope), n, [&] (Cut& c, int order, int samples) { if (samples == 0 || moved (hpFreq)) c.aim (order, value (hpFreq), samples); });
            s.lowpass.choose (selected (lpSlope), n, [&] (Cut& c, int order, int samples) { if (samples == 0 || moved (lpFreq)) c.aim (order, value (lpFreq), samples); });
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.lowpass.process (s.highpass.process (in[i]));
    }

private:
    struct Side { Relay<Cut> highpass, lowpass; };
    std::array<Side, 2> side_;
};

// --- Twin Mid Parametric ----------------------------------------------------------------------
class TwinMid : public FilterBlock
{
public:
    enum Param { low, lowMid, lowMidFreq, highMid, highMidFreq, high, lowMidQ, highMidQ, lowCut, highCut, level, kParams };
    explicit TwinMid (const EffectInfo& i) : FilterBlock (i) { for (int k = 0; k < kParams; ++k) glide (k, kGlideMs); }
    double tailSeconds() const noexcept override                    // up to five seconds: Q 16 with 20 dB at 20 Hz
    {
        double longest = std::max (bellSeconds (target (lowMidFreq), target (lowMidQ), target (lowMid)), bellSeconds (target (highMidFreq), target (highMidQ), target (highMid)));
        longest = std::max (longest, bellSeconds (125.0, 0.6, target (low)));
        if (target (lowCut) > 20.01) longest = std::max (longest, ringSeconds (target (lowCut), 1.0));
        if (target (highCut) < 19990.0) longest = std::max (longest, ringSeconds (target (highCut), 1.0));
        return 0.03 + longest;
    }

protected:
    void start() override
    {
        for (auto& s : side_)
        {
            for (auto* e : { &s.low, &s.lowMid, &s.highMid, &s.high }) e->prepare (rate());
            s.lowCut.prepare (rate(), kCrossMs, [this] (Cut& c) { c.prepare (rate(), true); });
            s.highCut.prepare (rate(), kCrossMs, [this] (Cut& c) { c.prepare (rate(), false); });
        }
    }
    void clear() noexcept override
    {
        for (auto& s : side_) { for (auto* e : { &s.low, &s.lowMid, &s.highMid, &s.high }) e->reset(); s.lowCut.reset(); s.highCut.reset(); }
    }
    void follow() noexcept override { side_[1] = side_[0]; }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (level)), 0.0 }; }
    void control() noexcept override
    {
        constexpr double shelfQ = 0.6;
        const int n = fresh() ? 0 : kTick;
        const auto pair = [&] (int freq) { return [this, freq] (Cut& c, int order, int samples) { if (samples == 0 || moved (freq)) c.aim (order, value (freq), samples); }; };
        for (auto& s : side_)
        {
            if (moved (low))  s.low.aimLowShelf (125.0, shelfQ, value (low), n);
            if (moved (high)) s.high.aimHighShelf (4000.0, shelfQ, value (high), n);
            if (moved (lowMid) || moved (lowMidFreq) || moved (lowMidQ))    s.lowMid.aimBell (value (lowMidFreq), value (lowMidQ), value (lowMid), n);
            if (moved (highMid) || moved (highMidFreq) || moved (highMidQ)) s.highMid.aimBell (value (highMidFreq), value (highMidQ), value (highMid), n);
            // The last position of each cut control takes the filter out.
            s.lowCut.choose (target (lowCut) > 20.01 ? 2 : 0, n, pair (lowCut));
            s.highCut.choose (target (highCut) < 19990.0 ? 2 : 0, n, pair (highCut));
        }
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        Side& s = side_[(size_t) side];
        for (int i = 0; i < n; ++i) out[i] = s.high.process (s.highMid.process (s.lowMid.process (s.low.process (s.highCut.process (s.lowCut.process (in[i]))))));
    }

private:
    struct Side { EqSection low, lowMid, highMid, high; Relay<Cut> lowCut, highCut; };
    std::array<Side, 2> side_;
};

ParamSpec plain (std::string id, std::string name, float min, float max, float def, float skew = 1.0f) { return { std::move (id), std::move (name), Unit::none, min, max, def, skew, {}, false }; }
ParamSpec hertz (std::string id, std::string name, float min, float max, float def)                   { return logDial (std::move (id), std::move (name), Unit::hertz, min, max, def); }
} // namespace

void addBassTone (Registry& r)
{
    EffectInfo i;
    i.id = "filter.eq-bass4"; i.name = "Four Band Bass Tone"; i.category = "EQ"; i.reference = "Darkglass B7K type EQ section";
    i.method = Method::behavioural;
    i.note = "Shelf corners, the six mid centres and 12 dB of range are published. The source only suspects this original. Widths and shelf slopes are our own; "
             "the original's circuit is not solved.";
    i.params = { decibels ("low", "Low", -12.0f, 12.0f, 0.0f), decibels ("lowMid", "Low Mid", -12.0f, 12.0f, 0.0f), choice ("lowMidFreq", "Low Mid Freq", { "250 Hz", "500 Hz", "1 kHz" }, 1),
                 decibels ("highMid", "High Mid", -12.0f, 12.0f, 0.0f), choice ("highMidFreq", "High Mid Freq", { "750 Hz", "1.5 kHz", "3 kHz" }, 1), decibels ("high", "High", -12.0f, 12.0f, 0.0f) };
    addBlock<BassTone> (r, i);
}

void addSixStage (Registry& r)
{
    EffectInfo i;
    i.id = "filter.eq-param6"; i.name = "Six Stage Parametric"; i.category = "EQ"; i.reference = "x42 fil4 parametric EQ";
    i.method = Method::behavioural;
    i.note = "Same stages, controls and ranges as the reference, written from scratch. What its width scale means is not documented: here 0, 0.5 and 1 "
             "are an eighth of an octave, 0.7 and 4 octaves, and for the shelves a slope from steep to gentle.";
    i.params.push_back (decibels ("gain", "Gain", -18.0f, 18.0f, 0.0f));
    static constexpr float ranges[4][3] { { 20.0f, 320.0f, 160.0f }, { 80.0f, 1250.0f, 397.0f }, { 320.0f, 5000.0f, 1250.0f }, { 1250.0f, 20000.0f, 2500.0f } };
    for (int k = 0; k < 4; ++k)
    {
        const std::string id = "band" + std::to_string (k + 1), name = "Band " + std::to_string (k + 1);
        i.params.push_back (decibels (id + "Gain", name, -18.0f, 18.0f, 0.0f));
        i.params.push_back (hertz (id + "Freq", name + " Freq", ranges[k][0], ranges[k][1], ranges[k][2]));
        i.params.push_back (plain (id + "Width", name + " Width", 0.0f, 1.0f, 0.5f));
        i.params.push_back (toggle (id + "On", name + " On", true));
    }
    for (const auto& p : { toggle ("hpOn", "High-Pass", false), hertz ("hpFreq", "High-Pass Freq", 5.0f, 1250.0f, 20.0f), plain ("hpQ", "High-Pass Q", 0.0f, 1.4f, 0.7f),
                           toggle ("lpOn", "Low-Pass", false), hertz ("lpFreq", "Low-Pass Freq", 500.0f, 20000.0f, 20000.0f), plain ("lpQ", "Low-Pass Q", 0.0f, 1.4f, 1.0f),
                           toggle ("lsOn", "Low Shelf", true), hertz ("lsFreq", "Low Shelf Freq", 25.0f, 300.0f, 80.0f), plain ("lsWidth", "Low Shelf Width", 0.0f, 1.0f, 0.33f), decibels ("lsGain", "Low Shelf Gain", -18.0f, 18.0f, 0.0f),
                           toggle ("hsOn", "High Shelf", true), hertz ("hsFreq", "High Shelf Freq", 1500.0f, 16000.0f, 8000.0f), plain ("hsWidth", "High Shelf Width", 0.0f, 1.0f, 0.33f), decibels ("hsGain", "High Shelf Gain", -18.0f, 18.0f, 0.0f) })
        i.params.push_back (p);
    addBlock<SixStage> (r, i);
}

void addSlopeCut (Registry& r)
{
    EffectInfo i;
    i.id = "filter.slope-cut"; i.name = "Slope Cut"; i.category = "EQ"; i.method = Method::utility;
    i.note = "Butterworth high-pass and low-pass of first to fourth order.";
    const std::vector<std::string> slopes { "Off", "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct" };
    i.params = { hertz ("hpFreq", "HP Freq", 20.0f, 20000.0f, 80.0f), hertz ("lpFreq", "LP Freq", 20.0f, 20000.0f, 8000.0f), choice ("hpSlope", "HP Slope", slopes, 2), choice ("lpSlope", "LP Slope", slopes, 2), decibels ("level", "Level", -24.0f, 12.0f, 0.0f) };
    addBlock<SlopeCut> (r, i);
}

void addTwinMid (Registry& r)
{
    EffectInfo i;
    i.id = "filter.eq-param2"; i.name = "Twin Mid Parametric"; i.category = "EQ"; i.reference = "BOSS GX-100 / GT-1000 Parametric Equalizer";
    i.method = Method::behavioural;
    i.note = "Controls, 20 dB of range, Q from 0.5 to 16 and the flat ends of both cuts are published. Shelf corners (125 Hz, 4 kHz) and cuts of 12 dB per octave are our own. "
             "Frequencies move without steps instead of in thirds of an octave.";
    i.params = { decibels ("low", "Low Gain", -20.0f, 20.0f, 0.0f), decibels ("lowMid", "Low-Mid Gain", -20.0f, 20.0f, 0.0f), hertz ("lowMidFreq", "Low-Mid Freq", 20.0f, 16000.0f, 400.0f),
                 decibels ("highMid", "High-Mid Gain", -20.0f, 20.0f, 0.0f), hertz ("highMidFreq", "High-Mid Freq", 20.0f, 16000.0f, 2000.0f), decibels ("high", "High Gain", -20.0f, 20.0f, 0.0f),
                 plain ("lowMidQ", "Low-Mid Q", 0.5f, 16.0f, 1.0f, logSkew (0.5, 16.0)), plain ("highMidQ", "High-Mid Q", 0.5f, 16.0f, 1.0f, logSkew (0.5, 16.0)),
                 hertz ("lowCut", "Low Cut", 20.0f, 20000.0f, 20.0f), hertz ("highCut", "High Cut", 20.0f, 20000.0f, 20000.0f), decibels ("level", "Level", -20.0f, 20.0f, 0.0f) };
    addBlock<TwinMid> (r, i);
}
} // namespace mr::filter
