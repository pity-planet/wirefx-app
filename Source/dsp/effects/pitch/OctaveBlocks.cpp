// Blocks around the filter bank: the octave organ, the octave for chords with a
// register limit, the halo of octaves and detuned unisons, and the second strings of
// a twelve-string.
#include "BlockTools.h"
#include "OctaveBank.h"

namespace mr::pitch
{
constexpr double kBankTail = 0.2;       // the narrowest bands ring for a tenth of a second

// Voices nobody hears are not calculated, but a voice on its way out is still heard.
inline int heard (const Glide& level, int voice) noexcept { return level.target() > 0.0 || level.value() > 0.0 ? voice : 0; }

// ---------------------------------------------------------------------------------------
namespace choir
{
enum Param : int
{
    pDry, pOct1, pOct2, pUp1, pUp2, pCutoff, pAttack, pDetune, pQ, pDryRoute, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.choir-stack";
    i.name = "Choir Stack";
    i.category = "Pitch";
    i.reference = "Electro-Harmonix POG2";
    i.method = Method::behavioural;
    i.note = "Follows the controls, routing and voice ratios of the manual. The algorithm is our own filter bank; "
             "cutoff, swell and detune ranges are not published and were chosen by us.";
    i.params = {
        knob ("dry", "Dry", Unit::percent, 0.0f, 100.0f, 80.0f),
        knob ("oct1", "-1 Octave", Unit::percent, 0.0f, 100.0f, 60.0f),
        knob ("oct2", "-2 Octaves", Unit::percent, 0.0f, 100.0f, 0.0f),
        knob ("up1", "+1 Octave", Unit::percent, 0.0f, 100.0f, 70.0f),
        knob ("up2", "+2 Octaves", Unit::percent, 0.0f, 100.0f, 0.0f),
        knob ("cutoff", "Low-pass", Unit::hertz, 80.0f, 12000.0f, 12000.0f, 0.3f),
        knob ("attack", "Swell", Unit::milliseconds, 0.0f, 2000.0f, 0.0f, 0.3f),
        knob ("detune", "Detune", Unit::percent, 0.0f, 100.0f, 0.0f),
        pick ("q", "Resonance", { "1", "2", "3", "4" }, 0),
        pick ("dryRoute", "Dry Route", { "Direct", "Swell", "Swell + Filter", "Swell + Filter + Detune" }, 0),
    };
    return i;
}

class ChoirStack : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        bank_.reset(); picks_.reset(); filter_.reset(); upper_.reset(); dryLine_.reset();
        for (auto& g : gains_) g.snap();
        cutoff_.snap(); phase_ = 0.0; swell_ = value (pAttack) > 0.0 ? 0.0 : 1.0; drop_ = 0.0; count_ = 0;
        depth_.snap(); q_.snap(); for (auto& w : way_) w.snap();
        choose();
    }
    void process (Block& b) noexcept override
    {
        const double rate = 0.2 + share (pDetune);                       // 0.2 to 1.2 Hz
        // Without a swell the voices still open within a few milliseconds.
        const double attack = 0.001 * value (pAttack) * fs(), climb = 1.0 / std::max (attack, 0.006 * fs());
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            const auto v = bank_.process (x);

            // The swell falls quickly on a pick and rises again in its own time.
            if (picks_.push (x) && attack > 0.0) drop_ = 1.0;
            if (drop_ > 0.0) { swell_ = std::max (0.0, swell_ - 1.0 / (0.003 * fs())); if (swell_ <= 0.0) drop_ = 0.0; }
            else swell_ = std::min (1.0, swell_ + climb);
            const double open = swell_ * swell_;

            // Detune: a slow delay whose swing gives the wanted cents at its rate.
            phase_ += rate / fs(); if (phase_ >= 1.0) phase_ -= 1.0;
            const double swing = depth_.next() * std::sin (2.0 * kPi * phase_);
            upper_.push (gains_[2].next() * v[2] + gains_[3].next() * v[3]);
            const double high = upper_.read (centre_ + swing);

            const double low = gains_[0].next() * v[0] + gains_[1].next() * v[1], dry = gains_[4].next();
            // The four ways of the dry sound; a change of the route fades from one to the other.
            dryLine_.push (x);
            const double straight = way_[0].next(), swelled = way_[1].next(), filtered = way_[2].next(), detuned = way_[3].next();
            const double past = dry * (straight + open * swelled);
            const double wet = open * (low + high + dry * (filtered * x + detuned * dryLine_.read (centre_ + swing)));

            if (--count_ <= 0) { count_ = 16; choose(); }
            if (cutoff_.value() != cutoff_.target() || q_.value() != q_.target()) { cutoff_.next(); q_.next(); shape(); }
            const double y = filter_.process (wet).low;
            b.left[i] = (float) (past * b.left[i] + y); b.right[i] = (float) (past * b.right[i] + y);
        }
        showVoiceDelay (bank_.delayAt (110.0));
    }
    double tailSeconds() const noexcept override { return kBankTail; }

private:
    static constexpr double kQ[4] { 0.7071, 1.5, 3.0, 6.0 };
    void setUp (int) override
    {
        bank_.prepare (fs()); picks_.prepare (fs());
        centre_ = 0.0012 * fs();
        upper_.prepare ((int) (0.003 * fs())); dryLine_.prepare ((int) (0.003 * fs()));
        for (auto& g : gains_) g.prepare (fs(), 5.0);
        cutoff_.prepare (fs(), 10.0); depth_.prepare (fs(), 60.0); q_.prepare (fs(), 10.0);
        for (auto& w : way_) w.prepare (fs(), 6.0);
    }
    void shape() noexcept { filter_.set (fs(), std::exp2 (cutoff_.value()), std::exp2 (q_.value())); }
    void choose() noexcept
    {
        shape();
        bank_.setVoices (heard (gains_[0], OctaveBank::down1) | heard (gains_[1], OctaveBank::down2) | heard (gains_[2], OctaveBank::up1) | heard (gains_[3], OctaveBank::up2));
    }
    void changed (int) noexcept override
    {
        gains_[0].set (share (pOct1)); gains_[1].set (share (pOct2)); gains_[2].set (share (pUp1)); gains_[3].set (share (pUp2)); gains_[4].set (share (pDry));
        cutoff_.set (std::log2 (value (pCutoff))); q_.set (std::log2 (kQ[whole (pQ)]));
        for (int k = 0; k < 4; ++k) way_[(size_t) k].set (whole (pDryRoute) == k ? 1.0 : 0.0);
        // 12 cents are a slope of 0.00696 of the delay, reached by a sine of this size.
        const double d = share (pDetune);
        depth_.set ((std::exp2 (12.0 * d / 1200.0) - 1.0) / (2.0 * kPi * (0.2 + d)) * fs());
    }

    OctaveBank bank_;
    PickDetector picks_;
    dsp::Svf filter_;
    dsp::DelayLine upper_, dryLine_;
    std::array<Glide, 5> gains_;
    std::array<Glide, 4> way_;
    Glide cutoff_, depth_, q_;
    double phase_ = 0.0, swell_ = 1.0, drop_ = 0.0, centre_ = 60.0;
    int count_ = 0;
};
} // namespace choir

// ---------------------------------------------------------------------------------------
namespace lowchord
{
enum Param : int
{
    pOctave, pRange, pDirect, pOct2, pLevel, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.low-chord";
    i.name = "Low Chord";
    i.category = "Pitch";
    i.reference = "BOSS GX-100 POLY OCTAVE, GT-1000 OCTAVE (POLY) and GX-1 HEAVY OCT";
    i.method = Method::behavioural;
    i.note = "Follows the published controls. The meaning of the lowest Range setting is taken from the manual of "
             "a related pedal by the same maker; the filter bank is our own.";
    i.params = {
        knob ("octave", "Octave", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("range", "Range", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("direct", "Direct", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("oct2", "-2 Octaves", Unit::percent, 0.0f, 100.0f, 0.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -1.5f),
    };
    return i;
}

class LowChord : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        for (auto& g : gains_) g.snap();
        regulate(); bank_.snapGates();
        bank_.reset(); count_ = 0;
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--count_ <= 0) { count_ = interval_; regulate(); }
            const auto v = bank_.process (mono (b, i));
            const double y = gains_[0].next() * v[0] + gains_[1].next() * v[1], d = gains_[2].next(), g = gains_[3].next();
            b.left[i]  = (float) (g * (d * b.left[i]  + y));
            b.right[i] = (float) (g * (d * b.right[i] + y));
        }
        showVoiceDelay (bank_.delayAt (110.0));
    }
    double tailSeconds() const noexcept override { return kBankTail; }

private:
    // Which bands may speak: all below the limit, and always those of the lowest note.
    void regulate() noexcept
    {
        bank_.setVoices (heard (gains_[0], OctaveBank::down1) | heard (gains_[1], OctaveBank::down2));
        const double range = share (pRange);
        if (range >= 0.999) { for (int k = 0; k < bank_.bands(); ++k) bank_.setGate (k, 1.0); return; }
        // At the far left the limit no longer lets anything through by itself.
        const double limit = 90.0 * std::pow (5000.0 / 90.0, range), open = std::min (1.0, range / 0.05);
        for (int k = 0; k < bank_.bands(); ++k)
            bank_.setGate (k, open * smoothStep (0.5 - 3.0 * std::log2 (bank_.centre (k) / limit)));

        std::array<OctaveBank::Partial, 64> partials;
        const int count = bank_.partials (partials.data(), (int) partials.size(), -40.0);
        double loudest = 0.0;
        for (int k = 0; k < count; ++k) loudest = std::max (loudest, partials[(size_t) k].level);
        int first = 0;
        while (first < count && partials[(size_t) first].level < 0.06 * loudest) ++first;
        if (first >= count) return;
        const double root = partials[(size_t) first].hertz;
        for (int k = first; k < count; ++k)
        {
            const auto& p = partials[(size_t) k];
            const double times = std::round (p.hertz / root);
            if (std::abs (p.hertz - times * root) > std::max (3.0, 0.012 * p.hertz)) continue;
            for (int n = std::max (0, p.band - 1); n <= std::min (bank_.bands() - 1, p.band + 1); ++n) bank_.setGate (n, 1.0);
        }
    }
    void setUp (int) override
    {
        bank_.prepare (fs());
        interval_ = (int) (0.0025 * fs());
        for (auto& g : gains_) g.prepare (fs(), 5.0);
    }
    void changed (int) noexcept override
    {
        gains_[0].set (share (pOctave)); gains_[1].set (share (pOct2)); gains_[2].set (share (pDirect)); gains_[3].set (gain (pLevel));
        count_ = 0;
    }

    OctaveBank bank_;
    std::array<Glide, 4> gains_;
    int count_ = 0, interval_ = 120;
};
} // namespace lowchord

// ---------------------------------------------------------------------------------------
namespace halo
{
enum Param : int
{
    pLower, pUpper, pUnison, pDirect, pDetune, pOutput, pLow, pHigh, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.octave-halo";
    i.name = "Octave Halo";
    i.category = "Pitch";
    i.reference = "BOSS GT-1000 / GX-100 OVERTONE";
    i.method = Method::behavioural;
    i.note = "Layers, levels, detune, shelves and output mode follow the guides. How the maker's multi-dimensional "
             "processing works is not published; the voices are our own engines.";
    i.params = {
        knob ("lower", "Lower", Unit::percent, 0.0f, 100.0f, 40.0f),
        knob ("upper", "Upper", Unit::percent, 0.0f, 100.0f, 40.0f),
        knob ("unison", "Unison", Unit::percent, 0.0f, 100.0f, 50.0f),
        knob ("direct", "Direct", Unit::percent, 0.0f, 100.0f, 100.0f),
        knob ("detune", "Detune", Unit::percent, 0.0f, 100.0f, 40.0f),
        pick ("output", "Output", { "Mono", "Stereo" }, 1),
        knob ("low", "Low", Unit::decibel, -12.0f, 12.0f, 0.0f),
        knob ("high", "High", Unit::decibel, -12.0f, 12.0f, 0.0f),
    };
    return i;
}

class OctaveHalo : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        bank_.reset(); tracker_.reset(); sharp_.reset(); flat_.reset();
        low_.reset(); high_.reset();
        for (auto& g : gains_) g.snap();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            const auto v = bank_.process (x);
            tracker_.push (x);
            const double middle = gains_[0].next() * v[0] + gains_[1].next() * v[2], u = gains_[2].next(), d = gains_[3].next(), wide = gains_[4].next();
            const double a = u * sharp_.next (tracker_), c = u * flat_.next (tracker_);
            // Mono puts both unisons on both sides, at the power they have apart.
            const double cross = 0.7071 * (1.0 - wide), own = cross + wide;
            low_.next(); high_.next();
            const double l = high_.process (0, low_.process (0, middle + own * a + cross * c));
            const double r = high_.process (1, low_.process (1, middle + own * c + cross * a));
            b.left[i]  = (float) (d * b.left[i]  + l);
            b.right[i] = (float) (d * b.right[i] + r);
        }
        showVoiceDelay (bank_.delayAt (110.0));
    }
    double tailSeconds() const noexcept override { return kBankTail; }

private:
    void setUp (int) override
    {
        bank_.prepare (fs()); bank_.setVoices (OctaveBank::down1 | OctaveBank::up1);
        tracker_.prepare (fs()); tracker_.setRange (NoteRange::full());
        sharp_.prepare (fs()); flat_.prepare (fs());
        for (auto& g : gains_) g.prepare (fs(), 8.0);
        low_.prepare (fs(), Shelf::Side::low, 200.0, 0.7071); high_.prepare (fs(), Shelf::Side::high, 3000.0, 0.7071);
    }
    void changed (int) noexcept override
    {
        gains_[0].set (share (pLower)); gains_[1].set (share (pUpper)); gains_[2].set (share (pUnison)); gains_[3].set (share (pDirect));
        gains_[4].set (whole (pOutput) == 1 ? 1.0 : 0.0);
        // 20 cents between the two at the end of the knob.
        const double semitones = 0.1 * share (pDetune);
        sharp_.setSpeed (ratioOf (semitones)); flat_.setSpeed (ratioOf (-semitones));
        low_.set (value (pLow)); high_.set (value (pHigh));
    }

    OctaveBank bank_;
    Tracker tracker_;
    MonoVoice sharp_, flat_;
    Shelf low_, high_;
    std::array<Glide, 5> gains_;
};
} // namespace halo

// ---------------------------------------------------------------------------------------
namespace twelve
{
enum Param : int
{
    pBlend, pBass, pTreble, pPluck, pDetune, pSpread, pLevel, pWidth, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.twelve";
    i.name = "Double Course";
    i.category = "Pitch";
    i.reference = "Line 6 HX 12 String";
    i.method = Method::behavioural;
    i.note = "Course tuning is that of a standard twelve-string. A mono signal does not tell strings apart: "
             "partials are given to the lowest note they fit, so notes above open B on the G string sound in "
             "unison instead of in octaves, and a high note on a multiple of a low one gets an octave. Control "
             "names follow the original, their ranges are ours.";
    i.params = {
        knob ("blend", "Blend", Unit::percent, 0.0f, 100.0f, 90.0f),
        knob ("bass", "Bass", Unit::decibel, -12.0f, 12.0f, 0.0f),
        knob ("treble", "Treble", Unit::decibel, -12.0f, 12.0f, 2.0f),
        pick ("pluck", "Pluck Type", { "Together", "Down stroke", "Up stroke" }, 1),
        knob ("detune", "Detune", Unit::cents, 0.0f, 15.0f, 8.0f),
        knob ("spread", "Pick Spread", Unit::milliseconds, 0.0f, 30.0f, 10.0f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, 0.0f),
        knob ("width", "Width", Unit::percent, 0.0f, 100.0f, 80.0f),
    };
    return i;
}

class DoubleCourse : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        age_.fill (0);
        for (int k = 0; k < bank_.bands(); ++k) bank_.setGate (k, 0.0);
        bank_.snapGates(); bank_.reset();
        early_.reset(); tracker_.reset(); second_.reset(); unisonLate_.reset(); octaveLate_.reset(); octaveLine_.reset();
        wander_.reset(); sway_.reset();
        bass_.reset(); treble_.reset();
        blend_.snap(); level_.snap(); width_.snap(); swing_.snap(); count_ = 0;
    }
    void process (Block& b) noexcept override
    {
        const double cents = value (pDetune);
        for (int i = 0; i < b.numSamples; ++i)
        {
            if (--count_ <= 0)
            {
                count_ = interval_; assign();
                // Steady detune with a tenth of it as wander.
                const double w = wander_.next();
                second_.setSpeed (ratioOf (0.01 * cents * (1.0 + 0.1 * w)));
            }
            const double x = mono (b, i);
            const auto v = bank_.process (x);

            // High notes: the string itself without what the low notes hold in the bank.
            early_.push (x);
            tracker_.push (early_.tap (bank_.extraDelay()) - v[4]);
            const double unison = unisonLate_.process (second_.next (tracker_));

            // Low notes: their octave, unsteady by the same few cents.
            octaveLine_.push (v[2]);
            const double octave = octaveLate_.process (octaveLine_.read (swing_.next() * (1.0 + sway_.next()) + 2.0));

            const double w = width_.next(), g = blend_.next();
            const double l = octave * 1.0 + unison * (1.0 - w), r = octave * (1.0 - w) + unison * 1.0;
            const double level = level_.next();
            bass_.next(); treble_.next();
            b.left[i]  = (float) (level * (b.left[i]  + g * treble_.process (0, bass_.process (0, l))));
            b.right[i] = (float) (level * (b.right[i] + g * treble_.process (1, bass_.process (1, r))));
        }
        showVoiceDelay (bank_.delayAt (110.0));
    }
    double tailSeconds() const noexcept override { return kBankTail + 0.03; }

private:
    // The course a note belongs to: 1 below the open B string, 0 above, a third of an
    // octave to change.
    static double low (double hertz) noexcept { return smoothStep (0.5 - 3.0 * std::log2 (hertz / 246.94)); }

    // Partials above the border belong to a low note when they are a multiple of one.
    void assign() noexcept
    {
        std::array<OctaveBank::Partial, 64> partials;
        const int count = bank_.partials (partials.data(), (int) partials.size(), -45.0), bands = bank_.bands();
        // A pick makes every band ring for a moment. Only what stays for 10 ms is a note.
        std::array<int, 2 * OctaveBank::kTierSize> age {};
        const auto before = [&] (int band) { return band < 0 || band >= bands ? 0 : age_[(size_t) band]; };
        for (int k = 0; k < count; ++k)
        {
            const int b = partials[(size_t) k].band;
            age[(size_t) b] = std::min (1000, 1 + std::max ({ before (b - 1), before (b), before (b + 1) }));
        }
        age_ = age;
        for (int n = 0; n < bands; ++n) bank_.setGate (n, 0.0);
        for (int k = 0; k < count; ++k)
        {
            const auto& p = partials[(size_t) k];
            double share = age[(size_t) p.band] >= 4 ? low (p.hertz) : 0.0;
            for (int n = 0; n < k && share < 1.0; ++n)
            {
                const auto& q = partials[(size_t) n];
                const double root = low (q.hertz), times = std::round (p.hertz / q.hertz);
                if (root <= 0.0) break;
                if (times >= 2.0 && std::abs (p.hertz - times * q.hertz) < std::max (4.0, 0.012 * p.hertz)
                    && age[(size_t) q.band] >= 4 && q.level > 0.1 * p.level) share = std::max (share, root);
            }
            for (int n = std::max (0, p.band - 1); n <= std::min (bands - 1, p.band + 1); ++n) bank_.setGate (n, share);
        }
    }
    void setUp (int) override
    {
        bank_.prepare (fs()); bank_.setVoices (OctaveBank::up1 | OctaveBank::plain);
        early_.prepare (bank_.extraDelay() + 8);
        tracker_.prepare (fs()); second_.prepare (fs());
        unisonLate_.prepare (fs(), 40.0); octaveLate_.prepare (fs(), 40.0);
        octaveLine_.prepare ((int) (0.03 * fs()));
        interval_ = (int) (0.0025 * fs());
        wander_.prepare (fs() / interval_, 0.4); sway_.prepare (fs(), 0.5);
        blend_.prepare (fs(), 5.0); level_.prepare (fs(), 5.0); width_.prepare (fs(), 5.0); swing_.prepare (fs(), 60.0);
        bass_.prepare (fs(), Shelf::Side::low, 200.0, 0.7071); treble_.prepare (fs(), Shelf::Side::high, 2500.0, 0.7071);
    }
    void changed (int) noexcept override
    {
        const int stroke = whole (pPluck);
        // Down: the second string is reached later and has less of the pick. Up: it is
        // reached soon and speaks brighter.
        const double spread = 0.001 * fs() * value (pSpread) * (stroke == 0 ? 0.0 : (stroke == 1 ? 1.0 : 0.3));
        unisonLate_.setSamples (std::max (0.0, spread - second_.baseDelay() - bank_.extraDelay()));
        octaveLate_.setSamples (std::max (0.0, spread - bank_.delayAt (110.0)));
        blend_.set (share (pBlend) * (stroke == 1 ? 0.84 : 1.0)); level_.set (gain (pLevel)); width_.set (share (pWidth));
        bass_.set (value (pBass)); treble_.set (value (pTreble) + (stroke == 2 ? 3.0 : 0.0));
        // A cent is a slope of 0.000578; the steepest part of the sway has 1.5 per step
        // of a half second.
        swing_.set (0.000578 * value (pDetune) / (1.5 * 0.5) * fs());
    }

    OctaveBank bank_;
    Tracker tracker_;
    MonoVoice second_;
    dsp::DelayLine early_, octaveLine_;
    FadeDelay unisonLate_, octaveLate_;
    Shelf bass_, treble_;
    Drift wander_ { 0x7E57A11Cu }, sway_ { 0x0DDBA115u };
    Glide blend_, level_, width_, swing_;
    std::array<int, 2 * OctaveBank::kTierSize> age_ {};
    int count_ = 0, interval_ = 120;
};
} // namespace twelve

// ---------------------------------------------------------------------------------------
namespace deeprange
{
enum Param : int
{
    pOctave, pNormal, pRange, pTone, pLevel, numParams
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.deep-range";
    i.name = "Deep Range Octave";
    i.category = "Pitch";
    i.reference = "EBS OctaBass";
    i.method = Method::behavioural;
    i.note = "Follows the maker's specification: 10 to 110 Hz octave band, 18 dB per octave, +12 dB octave gain, "
             "-70 dBV threshold, lowest-note triggering. The circuit is not modelled: the lowest note is found by "
             "our own filter bank and cut out before it is turned over, so a second note leaves no trace in the "
             "octave. The sound of the Low and High positions is approximated from the maker's description.";
    i.params = {
        knob ("octave", "Octave", Unit::percent, 0.0f, 100.0f, 50.0f),
        knob ("normal", "Normal", Unit::percent, 0.0f, 100.0f, 100.0f),
        pick ("range", "Range", { "Low", "Mid", "High" }, 1),
        knob ("tone", "Tone", Unit::hertz, 60.0f, 600.0f, 110.0f, 0.3f),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -4.0f),
    };
    return i;
}

class DeepRange : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        bank_.reset(); one_.reset(); two_.reset(); third_.reset(); rest_.reset(); floor_.reset();
        root_.snap (std::log2 (80.0)); open_ = size_ = 0.0; sign_ = 1.0; armed_ = false; count_ = 0;
        for (auto* g : { &octave_, &normal_, &level_, &hard_ }) g->snap();
        cut_.snap(); tune();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            bank_.process (x);
            if (--count_ <= 0) { count_ = 16; follow(); cut_.next(); tune(); }

            // The lowest note alone, turned over at every second upward crossing of zero.
            const double s = two_.process (one_.process (x).low).low;
            // It has to have been well below zero before, so noise cannot turn it twice.
            if (s < -0.1 * size_) armed_ = true;
            else if (armed_ && s >= 0.0) { armed_ = false; sign_ = -sign_; }
            double y = sign_ * s * open_;
            const double hard = hard_.next();                                    // High: a harder wave
            if (hard > 0.0) y = dsp::lerp (y, 0.6 * size_ * std::tanh (2.6 * y / std::max (0.6 * size_, 1.0e-6)), hard);
            y = rest_.high (third_.low (floor_.process (y).low));

            const double o = octave_.next() * y, n = normal_.next(), g = level_.next();
            b.left[i]  = (float) (g * (n * b.left[i]  + o));
            b.right[i] = (float) (g * (n * b.right[i] + o));
        }
        showVoiceDelay (0.5 * fs() / std::exp2 (root_.value()));
    }
    double tailSeconds() const noexcept override { return kBankTail; }

private:
    // Lowest partial strong enough to be a note of its own.
    void follow() noexcept
    {
        std::array<OctaveBank::Partial, 32> partials;
        const int count = bank_.partials (partials.data(), (int) partials.size(), -60.0);
        double loudest = 0.0;
        for (int k = 0; k < count; ++k) loudest = std::max (loudest, partials[(size_t) k].level);
        // The published threshold, -70 dBV at the input, is 0.447 mV peak.
        const bool sounds = loudest > 0.447e-3 / 4.3629;
        open_ += (sounds ? 0.05 : 0.02) * ((sounds ? 1.0 : 0.0) - open_);
        if (open_ < 1.0e-5) open_ = 0.0;
        if (! sounds) return;
        for (int k = 0; k < count; ++k)
            if (partials[(size_t) k].level > 0.1 * loudest) { root_.set (std::log2 (partials[(size_t) k].hertz)); size_ = partials[(size_t) k].level; break; }
        root_.next();
    }
    void tune() noexcept
    {
        const double f = 1.45 * std::exp2 (root_.value());
        one_.set (fs(), f, 0.5412); two_.set (fs(), f, 1.3066);
        const double cut = std::exp2 (cut_.value());                       // 18 dB per octave: two poles and one
        floor_.set (fs(), cut, 1.0); third_.set (fs(), cut);
    }
    void setUp (int) override
    {
        bank_.prepare (fs(), 1000.0); bank_.setVoices (0);
        rest_.set (fs(), 10.0);
        root_.prepare (fs() / 16.0, 6.0); cut_.prepare (fs() / 16.0, 10.0);
        for (auto* g : { &octave_, &normal_, &level_, &hard_ }) g->prepare (fs(), 5.0);
    }
    void changed (int) noexcept override
    {
        hard_.set (whole (pRange) == 2 ? 1.0 : 0.0);
        constexpr double scale[3] { 0.6, 1.0, 4.0 }, lift[3] { 1.5, 1.0, 1.0 };
        const int range = whole (pRange);
        // The folded wave has 0.849 of the note's size at half its frequency. 100 % is
        // four times the note, the published 12 dB, with a little added for what the
        // three filters take away.
        octave_.set (1.12 * 4.0 / 0.849 * share (pOctave) * lift[range]);
        normal_.set (share (pNormal)); level_.set (gain (pLevel));
        cut_.set (std::log2 (value (pTone) * scale[range]));
    }

    OctaveBank bank_;
    dsp::Svf one_, two_, floor_;
    dsp::OnePole third_, rest_;
    Glide root_, cut_, octave_, normal_, level_, hard_;
    double open_ = 0.0, sign_ = 1.0, size_ = 0.0;
    bool armed_ = false;
    int count_ = 0;
};
} // namespace deeprange

void addOctaveBlocks (Registry& r)
{
    addBlock<choir::ChoirStack> (r, choir::info());
    addBlock<lowchord::LowChord> (r, lowchord::info());
    addBlock<halo::OctaveHalo> (r, halo::info());
    addBlock<twelve::DoubleCourse> (r, twelve::info());
    addBlock<deeprange::DeepRange> (r, deeprange::info());
}
} // namespace mr::pitch
