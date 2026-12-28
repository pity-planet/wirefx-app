#pragma once
// The Tone control that the sustainers after one maker's panels share.
#include "DynamicsDsp.h"

namespace mr::dynamics
{
// Bends the top against the bottom around 900 Hz, -50 to +50 for -+8 dB at the ends.
class ToneTilt
{
public:
    void prepare (double fs) noexcept    { fs_ = fs; g_.prepare (fs / kEvery, 20.0); }
    void set (double x) noexcept         { g_.set (x); }
    void reset() noexcept                { g_.snap(); f_[0].reset(); f_[1].reset(); place(); n_ = 0; }
    void tick() noexcept                 { if (--n_ <= 0) { n_ = kEvery; if (g_.moving()) { g_.next(); place(); } } }
    void copy() noexcept                 { f_[1] = f_[0]; }
    double process (int c, double x) noexcept { return on_ ? down_ * f_[c].process (x) : x; }
private:
    static constexpr int kEvery = 8;            // samples between two sets of coefficients
    void place() noexcept { const double db = 0.16 * g_.value(); on_ = db != 0.0; down_ = fromDb (-0.5 * db); for (auto& f : f_) f.highShelf (fs_, 900.0, 0.5, db); }
    double fs_ = 48000.0, down_ = 1.0;
    bool on_ = false;
    int n_ = 0;
    Glide g_;
    dsp::Biquad f_[2];
};

inline ParamSpec toneKnob()                                                   { return linear ("tone", "Tone", Unit::none, -50.0f, 50.0f, 0.0f); }
inline ParamSpec percent (const char* id, const char* name, float def)        { return linear (id, name, Unit::percent, 0.0f, 100.0f, def); }
} // namespace mr::dynamics
