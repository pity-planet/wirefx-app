// Equalisers with fixed bands: a table of centres and widths, one slider for each.
// Centres and ranges are published; widths and shelf corners are our own.
#include "EqDsp.h"
#include "FilterBlock.h"

namespace mr::filter
{
namespace
{
struct Band { enum Kind { peak, low, high } kind; double hz, q; };

void aimBand (EqSection& s, const Band& b, double db, int samples) noexcept
{
    switch (b.kind)
    {
        case Band::peak: s.aimBell (b.hz, b.q, db, samples); break;
        case Band::low:  s.aimLowShelf (b.hz, b.q, db, samples); break;
        case Band::high: s.aimHighShelf (b.hz, b.q, db, samples); break;
    }
}

// Parameters: one gain per band, then the level.
class GraphicEq : public FilterBlock
{
public:
    GraphicEq (const EffectInfo& i, std::vector<Band> bands) : FilterBlock (i), bands_ (std::move (bands))
    {
        for (int k = 0; k <= count(); ++k) glide (k, 20.0);
    }
    double tailSeconds() const noexcept override
    {
        double longest = 0.0;
        for (int k = 0; k < count(); ++k) longest = std::max (longest, bellSeconds (bands_[(size_t) k].hz, bands_[(size_t) k].q, target (k)));
        return 0.03 + longest;
    }

protected:
    void start() override { for (auto& side : side_) { side.resize (bands_.size()); for (auto& s : side) s.prepare (rate()); } }
    void clear() noexcept override { for (auto& side : side_) for (auto& s : side) s.reset(); }
    void follow() noexcept override { for (size_t k = 0; k < bands_.size(); ++k) side_[1][k] = side_[0][k]; }
    Blend blend() const noexcept override { return { dsp::dbToGain (value (count())), 0.0 }; }
    void control() noexcept override
    {
        for (int k = 0; k < count(); ++k)
            if (moved (k)) for (auto& side : side_) aimBand (side[(size_t) k], bands_[(size_t) k], value (k), fresh() ? 0 : kTick);
    }
    void render (int side, const double* in, double* out, int n) noexcept override
    {
        std::copy (in, in + n, out);
        for (auto& s : side_[(size_t) side]) for (int i = 0; i < n; ++i) out[i] = s.process (out[i]);
    }

private:
    int count() const noexcept { return (int) bands_.size(); }
    const std::vector<Band> bands_;
    std::array<std::vector<EqSection>, 2> side_;
};

void addGraphic (Registry& r, EffectInfo info, std::vector<Band> bands, const std::vector<const char*>& names, float range, float levelRange)
{
    info.category = "EQ"; info.method = Method::behavioural;
    int k = 0;
    for (size_t b = 0; b < bands.size(); ++b)
    {
        const bool shelf = bands[b].kind != Band::peak;
        info.params.push_back (decibels (shelf ? (bands[b].kind == Band::low ? "low" : "high") : "b" + std::to_string (++k), names[b], -range, range, 0.0f));
    }
    info.params.push_back (decibels ("level", "Level", -levelRange, levelRange, 0.0f));
    [[maybe_unused]] const bool added = r.add ({ info, [info, bands] { return std::make_unique<GraphicEq> (info, bands); } });
    assert (added);
}

const char* const kNote = "Plain sections in series, corrected so that the top bands keep their shape near half the sampling rate. ";
} // namespace

void addBassGraphicSix (Registry& r)
{
    EffectInfo i;
    i.id = "filter.eq-bass6"; i.name = "Six Band Bass Graphic"; i.reference = "Darkglass six-band graphic EQ";
    i.note = std::string (kNote) + "Centres, 12 dB of range and the output level are published; the shelf corners (100 Hz, 5 kHz) and all widths are our own.";
    addGraphic (r, i, { { Band::low, 100.0, 0.6 }, { Band::peak, 250.0, 1.2 }, { Band::peak, 500.0, 1.2 }, { Band::peak, 1500.0, 1.2 }, { Band::peak, 3000.0, 1.2 }, { Band::high, 5000.0, 0.6 } },
                { "Low Shelf", "250 Hz", "500 Hz", "1.5 kHz", "3 kHz", "High Shelf" }, 12.0f, 12.0f);
}

void addOctaveSeven (Registry& r)
{
    EffectInfo i;
    i.id = "filter.eq-octave7"; i.name = "Octave Seven"; i.reference = "BOSS GT-1 seven-band graphic EQ";
    i.note = std::string (kNote) + "Centres, 20 dB of range and the output level are published; the width of one octave is our own.";
    addGraphic (r, i, { { Band::peak, 100.0, 1.41 }, { Band::peak, 200.0, 1.41 }, { Band::peak, 400.0, 1.41 }, { Band::peak, 800.0, 1.41 }, { Band::peak, 1600.0, 1.41 }, { Band::peak, 3200.0, 1.41 }, { Band::peak, 6400.0, 1.41 } },
                { "100 Hz", "200 Hz", "400 Hz", "800 Hz", "1.6 kHz", "3.2 kHz", "6.4 kHz" }, 20.0f, 20.0f);
}

void addBassGraphicSeven (Registry& r)
{
    EffectInfo i;
    i.id = "filter.eq-bass7"; i.name = "Seven Band Bass Graphic"; i.reference = "BOSS GT-1B seven-band graphic EQ";
    i.note = std::string (kNote) + "Centres, 20 dB of range and the output level are published; the widths are our own and follow the uneven spacing.";
    addGraphic (r, i, { { Band::peak, 40.0, 1.1 }, { Band::peak, 100.0, 1.1 }, { Band::peak, 250.0, 1.3 }, { Band::peak, 500.0, 1.4 }, { Band::peak, 1000.0, 1.2 }, { Band::peak, 2500.0, 0.9 }, { Band::peak, 8000.0, 0.8 } },
                { "40 Hz", "100 Hz", "250 Hz", "500 Hz", "1 kHz", "2.5 kHz", "8 kHz" }, 20.0f, 20.0f);
}

void addWideGraphicTen (Registry& r)
{
    EffectInfo i;
    i.id = "filter.eq-graphic10"; i.name = "Ten Band Wide Graphic"; i.reference = "BOSS GX-100 / GT-1000 Graphic Equalizer";
    i.note = std::string (kNote) + "Centres, 20 dB of range and the output level are published; the width of one octave is our own.";
    std::vector<Band> bands;
    for (double hz : { 31.5, 63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 }) bands.push_back ({ Band::peak, hz, 1.41 });
    addGraphic (r, i, bands, { "31.5 Hz", "63 Hz", "125 Hz", "250 Hz", "500 Hz", "1 kHz", "2 kHz", "4 kHz", "8 kHz", "16 kHz" }, 20.0f, 20.0f);
}
} // namespace mr::filter
