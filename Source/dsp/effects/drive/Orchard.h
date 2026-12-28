#pragma once
// The engine of Arboretum Drive: one way through two curves that a table turns into nineteen drives and
// boosters. It is how such a box works that has many drives in one processor: not nineteen circuits, but one
// set of stages with other figures. Where the maker names the pedal a voice follows, the figures were
// laid through the small-signal response of the block that models that pedal here.
//
//   cut, front   high-pass and peak in front of the first curve
//   first        its curve; `least` to `most`: the gain in front of it over the way of Drive, which `bow` bends like the track of a pot
//   through      how much of the sound passes beside the first curve, as in an op-amp with diodes in its loop
//   between      high-pass and low-pass between the curves
//   second       gain into the second curve; 0: there is none
//   split        two bands below and above this, each with curves of its own
//   low, mid, top  shelf, peak and low-pass behind it all
//   hears        listens to the playing (Listening.h): chords are pushed less and split between their notes, low notes are cut higher, a note is held

#include "Listening.h"
#include "Shapes.h"
#include "Voice.h"

#include <array>

namespace mr::drive::orchard
{
enum Bend { soft, valve, diodes, unevenDiodes, germanium, transistor, hardUneven, hard, edge, numBends };

struct Tables
{
    std::array<Curve, numBends> curve;
    Tables()
    {
        const auto uneven = [] (double below, auto&& f) { return [below, f] (double x) { return shapes::lopsided (x, 1.0, below, f); }; };
        curve[soft].set ([] (double x) { return std::tanh (x); }, 12.0);
        curve[valve].set (uneven (0.6, [] (double v) { return std::tanh (v); }), 12.0);
        curve[diodes].set ([] (double x) { return shapes::rounded (x, 2.4); }, 24.0);
        curve[unevenDiodes].set (uneven (0.58, [] (double v) { return shapes::rounded (v, 2.4); }), 24.0);
        curve[germanium].set ([] (double x) { return shapes::rounded (x, 1.5); }, 80.0);
        curve[transistor].set (uneven (0.75, [] (double v) { return shapes::rounded (v, 4.0); }), 10.0);
        curve[hardUneven].set (uneven (0.7, [] (double v) { return shapes::hard (v, 0.3); }), 1.4);
        curve[hard].set ([] (double x) { return shapes::hard (x, 0.3); }, 1.4);
        curve[edge].set ([] (double x) { return shapes::hard (x, 0.12); }, 1.2);
    }
};
// Built by the first prepare(), never on the audio thread.
inline const Tables& tables() { static const Tables t; return t; }

struct Voicing
{
    const char* name;
    double cut, frontHz, frontQ, frontDb;
    double least, most, bow; Bend first; double through;
    double betweenLow, betweenHigh, second; Bend last;
    double split;
    double lowHz, lowDb, midHz, midQ, midDb, topHz, topQ;
    double out;
    bool hears;
};

// The curves at 1 stand for this much of full scale.
inline constexpr double kCeiling = 0.1;

class Strand
{
public:
    void prepare (double rate) noexcept { rate_ = rate; tables_ = &tables(); }
    // After set(): every curve has a rest of its own.
    void clear() noexcept
    {
        for (auto* f : { &cut_, &rest_[0], &rest_[1], &dull_[0], &dull_[1] }) f->reset();
        for (auto* f : { &front_, &low_, &mid_, &top_ }) f->reset();
        split_.reset();
        for (int b = 0; b < 2; ++b) { one_[b] = tables_->curve[v_->first].rest(); two_[b] = tables_->curve[v_->last].rest(); }
    }
    // `drive` 0..1. The ear may be left out.
    void set (const Voicing& v, double drive, const Listening* ear, int steps, bool now) noexcept
    {
        v_ = &v;
        const double chord = ear != nullptr && v.hears ? ear->chord() : 0.0, height = ear != nullptr && v.hears ? ear->height() : 0.0;
        cut_.set (rate_, v.cut * (v.hears ? 1.35 - 0.55 * height : 1.0));
        front_.peak (rate_, v.frontHz, v.frontQ, v.frontDb);
        rest_[0].set (rate_, v.betweenLow); rest_[1].set (rate_, v.betweenLow); dull_[0].set (rate_, v.betweenHigh); dull_[1].set (rate_, v.betweenHigh);
        if (v.split > 0.0) split_.set (rate_, v.split * (v.hears ? 0.8 + 0.7 * height : 1.0) * (1.0 - chord) + (chord > 0.0 ? chord * std::clamp (1.05 * ear->registerHz(), 120.0, 700.0) : 0.0));
        low_.lowShelf (rate_, v.lowHz, 0.7, v.lowDb); mid_.peak (rate_, v.midHz, v.midQ, v.midDb); top_.lowpass (rate_, v.topHz, v.topQ);
        double push = v.least + (v.most - v.least) * std::pow (drive, v.bow);
        if (ear != nullptr && v.hears)
        {
            const double over = std::max (-50.0, ear->levelDb()) - dsp::gainToDb (kCeiling);
            push += std::clamp (-20.0 - ear->levelDb(), 0.0, 24.0) * 0.25 * height * drive;
            push -= chord * std::max (0.0, push + over - 3.0 - 10.0 * drive + dsp::gainToDb (std::max (1.0, v.second)));
        }
        gain_.to (dsp::dbToGain (push) / kCeiling, steps, now);
        out_.to (kCeiling * dsp::dbToGain (v.out), steps, now);
    }
    void step() noexcept { gain_.next(); out_.next(); }
    // One sample of the raised rate.
    double run (double x) noexcept
    {
        const Voicing& v = *v_;
        const double in = front_.process (cut_.high (x));
        double y;
        if (v.split > 0.0) { const auto part = split_.process (in); y = band (0, part.low, x) + band (1, part.high, 0.0); }
        else y = band (0, in, x);
        return out_.value() * top_.process (mid_.process (low_.process (y)));
    }
private:
    double band (int b, double in, double beside) noexcept
    {
        const Voicing& v = *v_;
        double y = tables_->curve[v.first].process (one_[b], gain_.value() * in) + v.through * beside / kCeiling;
        y = dull_[b].low (rest_[b].high (y));
        return v.second > 0.0 ? tables_->curve[v.last].process (two_[b], v.second * y) : y;
    }
    double rate_ = 384000.0;
    const Tables* tables_ = nullptr;
    const Voicing* v_ = nullptr;
    dsp::OnePole cut_, rest_[2], dull_[2];
    dsp::Biquad front_, low_, mid_, top_;
    Split split_;
    Curve::Memory one_[2], two_[2];
    Ramp gain_, out_;
};

//    name             cut     front: Hz, Q, dB     least  most  bow   first          through  between          second, last       split   low           mid                   top              out   hears
inline constexpr Voicing kVoicings[] {
    { "Overdrive",     373.0,  865.0,  1.4,  13.8,  2.3, 30.5, 0.89, unevenDiodes, 0.46, 400.0, 14000.0,  0.0, soft,         0.0, 260.0, -5.5,  867.0, 0.96, -14.0,  2131.0,  0.4,   6.5, false },
    { "Blues",         839.0, 5000.0,  0.3,  -7.3, -3.6, 33.1, 1.24, transistor,   0.03,  59.0, 14000.0, 8.93, edge,         0.0, 234.0,  6.9,  250.0, 2.22,   0.3,  6851.0, 1.08, -11.1, false },
    { "Scream",        392.0,  277.0,  0.6,  -4.3, 22.7, 42.4, 1.35, diodes,       1.35,  22.0, 14000.0,  0.0, soft,         0.0, 165.0, -5.3, 2493.0,  0.3,  -4.7,  3212.0,  0.4,  -8.1, false },
    { "Center OD",     810.0, 5000.0, 0.67, -12.0,  8.3, 37.5, 1.41, diodes,       0.59,   8.0,  4484.0,  0.0, soft,         0.0, 101.0,  7.4,  250.0, 0.51,   3.5,  5686.0, 0.89,  -6.9, false },
    { "X-Drive",       160.0,  900.0,  0.6,   5.0,  4.0, 42.0,  0.9, unevenDiodes,  0.0,  40.0,  7000.0,  1.6, transistor, 480.0, 130.0,  1.5,  750.0,  0.7,   2.5,  5500.0, 0.65, -10.6, true },
    { "Distortion",     57.0,  644.0,  2.0,   4.3,  3.8, 30.1, 2.32, transistor,    0.0, 400.0, 14000.0, 13.5, hardUneven,   0.0, 132.0,  4.6,  646.0, 1.38,  -8.0,  7356.0, 0.92,  -8.3, false },
    { "X-Distortion",  120.0, 1300.0,  0.6,   4.0, 12.0, 54.0,  0.9, hard,          0.0,  60.0,  8000.0,  1.4, edge,       420.0, 120.0,  2.0,  550.0,  0.7,  -2.0,  6200.0, 0.65, -12.7, true },
    { "Stack Drive",   130.0,  800.0,  0.6,   5.0,  0.0, 44.0,  0.9, valve,         0.0,  70.0,  5500.0,  2.5, valve,        0.0, 110.0,  5.0,  650.0,  0.6,   3.0,  4300.0,  1.0, -11.3, false },
    { "Fat Dist",       70.0,  260.0,  0.6,   5.0, 14.0, 50.0,  0.9, transistor,    0.0,  35.0,  5000.0,  2.0, hard,         0.0, 150.0,  4.0,  320.0,  0.7,   3.0,  4200.0, 0.65, -16.4, false },
    { "Brown",         190.0, 1250.0,  0.7,   8.0, 14.0, 52.0,  0.9, valve,         0.0, 110.0,  6000.0,  3.5, hardUneven,   0.0, 120.0,  2.5, 1900.0,  0.8,   4.0,  5200.0,  0.8, -12.6, false },
    { "X-Metal",       170.0,  900.0,  0.6,   5.0, 26.0, 62.0,  0.9, hard,          0.0,  90.0,  7000.0,  2.0, edge,       520.0, 105.0,  5.0,  480.0,  0.7,  -7.0,  6500.0,  0.8, -11.4, true },
    { "Fuzz",          118.0,  371.0, 0.65,   4.2,  8.9, 47.1, 0.56, diodes,        0.0, 158.0,   603.0, 8.31, diodes,       0.0, 215.0,  3.3,  694.0,  0.3, -10.7,  1725.0, 0.66, -10.0, false },
    // boosters of their own
    { "Mid Boost",     120.0,  800.0,  0.7,   9.0,  2.0, 26.0,  0.9, soft,          0.0,  20.0,  9000.0,  0.0, soft,         0.0, 120.0,  0.0,  800.0,  0.7,   1.0,  7000.0,  0.7,  -4.0, false },
    { "Clean Boost",    20.0,  900.0,  0.7,   0.0, -4.0, 14.0,  0.9, soft,          0.0,  10.0, 18000.0,  0.0, soft,         0.0, 120.0,  0.0,  900.0,  0.7,   0.0, 16000.0,  0.7,   0.0, false },
    { "Treble Boost", 1500.0, 2500.0,  0.6,   3.0,  6.0, 30.0,  0.9, valve,         0.0,  20.0, 12000.0,  0.0, soft,         0.0, 120.0,  0.0,  900.0,  0.7,   0.0,  9000.0,  0.7,   2.8, false },
    { "Metal Zone",    168.0,  877.0, 1.11,  12.4, 13.5, 55.2, 0.69, hard,          0.0, 400.0, 14000.0,  0.8, diodes,       0.0, 192.0,  5.2, 4000.0, 1.87,   2.8,  1112.0,  0.4,  -4.0, false },
    { "Metal Core",    247.0,  200.0, 0.64,   2.6, 19.8, 54.4,  1.0, hard,          0.0,  87.0,  6481.0, 2.39, edge,         0.0,  89.0, -2.9, 1396.0,  0.3,  -0.1, 15000.0,  0.9, -12.6, false },
};
enum { kDrives = 12, kMid = 12, kClean, kTreble, kZone, kCore };
// The fifteen boosters in the maker's order, by their place above.
inline constexpr int kBoosters[15] { kMid, kClean, kTreble, 0, 1, 2, 3, 4, 5, 6, 7, 8, kZone, kCore, 11 };
} // namespace mr::drive::orchard
