// A sitar with its second set of strings: a lead that buzzes on a flat bridge, and
// fifteen thin strings below it, tuned to a scale, that nobody touches and that answer.
#include "Boutique.h"
#include "ChordFinder.h"
#include "KeyMap.h"
#include "SynthBlock.h"

namespace mr::pitch
{
namespace court
{
enum Param : int
{
    pLead, pSymp, pDry, pLeadTimbre, pSympTimbre, pDecay, pKey, pScale, pModulation, pFocus, pLeadRing, pBend, pFreeze,
    pLevel, numParams
};
constexpr int kStrings = 15;

constexpr Scale kTunings[10] {
    { 7, { 0, 2, 4, 5, 7, 9, 11 } }, { 7, { 0, 2, 3, 5, 7, 8, 10 } }, { 7, { 0, 1, 4, 5, 7, 8, 11 } }, { 7, { 0, 2, 4, 6, 7, 9, 11 } }, { 7, { 0, 2, 3, 5, 7, 9, 10 } },
    { 7, { 0, 2, 4, 5, 7, 9, 10 } }, { 7, { 0, 1, 3, 5, 7, 8, 10 } }, { 5, { 0, 2, 4, 7, 9 } }, { 5, { 0, 3, 5, 7, 10 } }, { 2, { 0, 7 } }
};

EffectInfo info()
{
    EffectInfo i;
    i.id = "pitch.court-strings";
    i.name = "Court Strings";
    i.category = "Pitch";
    i.reference = "Electro-Harmonix Ravish Sitar";
    i.method = Method::behavioural;
    i.note = "A buzzing lead voice for notes and chords over fifteen sympathetic strings, tuned to a key and scale, that are set ringing by "
             "what is played and can be frozen. Our own string models after the published controls.";
    i.params = {
        knob ("lead", "Lead", Unit::percent, 0.0f, 100.0f, 80.0f),
        knob ("symp", "Sympathetic", Unit::percent, 0.0f, 100.0f, 75.0f),
        knob ("dry", "Dry", Unit::percent, 0.0f, 100.0f, 20.0f),
        knob ("leadTimbre", "Lead Timbre", Unit::none, 0.0f, 10.0f, 6.0f),
        knob ("sympTimbre", "Symp Timbre", Unit::none, 0.0f, 10.0f, 6.0f),
        knob ("decay", "Decay", Unit::none, 0.0f, 9.0f, 5.0f),
        pick ("key", "Key", { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }, 9),
        pick ("scale", "Scale", { "Major", "Minor", "Double harmonic", "Lydian", "Dorian", "Mixolydian", "Phrygian", "Major pentatonic", "Minor pentatonic", "Root and fifth" }, 8),
        knob ("modulation", "Modulation", Unit::none, 0.0f, 9.0f, 3.0f),
        knob ("focus", "Q", Unit::none, 0.0f, 9.0f, 3.0f),
        knob ("leadRing", "Lead Ring", Unit::none, 0.0f, 9.0f, 3.0f),
        knob ("bend", "Pitch Bend", Unit::semitones, -12.0f, 12.0f, 0.0f),
        toggle ("freeze", "Freeze", false),
        knob ("level", "Level", Unit::decibel, -24.0f, 12.0f, -1.0f),
    };
    return i;
}

// The string only just clears the bridge: at one end of every swing it lies down on it and
// slaps. What comes out are those slaps, about as loud as the string.
class Contact
{
public:
    void prepare (double sampleRate, int over) noexcept { over_.setFactor (over); high_.set (sampleRate, 700.0); calm_ = 1.0 - std::exp (-1.0 / (0.008 * sampleRate)); reset(); }
    void reset() noexcept { over_.reset(); high_.reset(); power_ = 0.0; }
    double process (double x) noexcept
    {
        power_ += calm_ * (x * x - power_);
        const double level = std::sqrt (2.0 * power_), unit = 1.0 / std::max (level, 1.0e-4);
        const double y = over_.process (x * unit, [] (double v) noexcept
        {
            const double c = std::clamp (v - 0.30, 0.0, 1.6);
            return c * c * (2.6 - c);                                          // smooth at the touch, round on top
        });
        return level * high_.high (y);
    }
    double level() const noexcept { return std::sqrt (2.0 * power_); }
private:
    dsp::Oversampler over_;
    dsp::OnePole high_;
    double calm_ = 0.01, power_ = 0.0;
};

class CourtStrings : public PitchBlock
{
public:
    using PitchBlock::PitchBlock;

    void reset() noexcept override
    {
        for (auto* g : { &lead_, &symp_, &dry_, &buzz_, &hum_, &level_, &bend_, &open_ }) g->snap();
        tracker_.reset(); shifter_.reset(); shifter_.setSpeed (ratioOf (bend_.value()));
        contact_.reset(); thin_.reset(); sweep_.reset(); input_.reset();
        for (auto& c : slaps_) c.reset();
        noise_ = dsp::Noise (0x51A7u); bright_ = burst_ = held_ = strike_ = 0.0;
        key_ = whole (pKey); scale_ = whole (pScale); there_ = 1.0; turn_ = 0;
        for (int k = 0; k < kStrings; ++k) strings_[(size_t) k].wave.reset (k * 0.381966);
        restring();
    }
    void process (Block& b) noexcept override
    {
        for (int i = 0; i < b.numSamples; ++i)
        {
            const double x = mono (b, i);
            tracker_.push (x);
            if (bend_.value() != bend_.target()) shifter_.setSpeed (ratioOf (bend_.next()));
            const double s = shifter_.next (tracker_);
            if (tracker_.picked()) bright_ = burst_ = 1.0;
            if (tracker_.picks().strengthKnown()) strike_ = std::min (1.0, tracker_.picks().strength());

            // Another tuning: the old strings are damped first.
            const bool same = key_ == whole (pKey) && scale_ == whole (pScale);
            there_ = std::clamp (there_ + (same ? fade_ : -fade_), 0.0, 1.0);
            if (! same && there_ <= 0.0) { key_ = whole (pKey); scale_ = whole (pScale); restring(); }
            if (--turn_ <= 0) { turn_ = kTurn; tune(); }

            // Lead: a thin string, its slaps, and a peak in them that sinks while the note dies away.
            const double slap = contact_.process (s), loud = contact_.level();
            held_ = std::max (loud, held_ * ring_);
            const double longer = std::min (held_ / std::max (loud, 1.0e-5), 1.0 + 7.0 * std::min (1.0, loud / 0.004));
            bright_ *= sink_;
            if ((turn_ & 3) == 0) sweep_.set (fs(), 1150.0 * std::exp2 (2.2 * bright_), 4.5);
            const double buzz = buzz_.next();
            const double lead = longer * ((1.0 - 0.35 * buzz) * thin_.high (s) + buzz * (0.55 * slap + 0.4 * sweep_.process (slap).band));

            burst_ = burst_ > 1.0e-6 ? burst_ * short_ : 0.0;
            const double drive = open_.next() * (answer_ * input_.high (x) + shake_ * burst_ * strike_ * noise_.next());
            double l = 0.0, r = 0.0;
            for (auto& t : strings_)
            {
                const double y = t.damp.low (t.line.read (t.delay));
                t.line.push (std::clamp (t.back * y + t.drive * drive, -4.0, 4.0));
                l += t.left * y; r += t.right * y;
            }
            const double hum = hum_.next(), g = level_.next(), dry = dry_.next(), le = 1.05 * lead_.next() * lead;
            const double sy = 1.5 * symp_.next() * smoothStep (there_);
            b.left[i]  = (float) (g * (dry * b.left[i]  + roundOff (sy * (l + hum * slaps_[0].process (l)) + le)));
            b.right[i] = (float) (g * (dry * b.right[i] + roundOff (sy * (r + hum * slaps_[1].process (r)) + le)));
        }
        showVoiceDelay (shifter_.baseDelay());
    }
    double tailSeconds() const noexcept override { return isOn (pFreeze) ? 60.0 : 0.2 + 1.2 * seconds(); }

private:
    static constexpr int kTurn = 32;
    struct String { dsp::DelayLine line; dsp::OnePole damp; Sway wave; double period = 200.0, hertz = 220.0, delay = 199.0, back = 0.9, drive = 0.01, left = 0.5, right = 0.5; };

    double seconds() const noexcept { return 0.6 * std::pow (20.0, value (pDecay) / 9.0); }           // 0.6 to 12 s for 60 dB
    void restring() noexcept
    {
        const Scale& scale = kTunings[scale_];
        const int tonic = 48 + key_ - (key_ > 6 ? 12 : 0) + (scale.count < 3 ? -12 : 0);
        for (int k = 0; k < kStrings; ++k)
        {
            String& t = strings_[(size_t) k];
            const int note = tonic + 12 * ((k / scale.count) % 5) + scale.notes[k % scale.count];
            t.hertz = 440.0 * std::exp2 ((note - 69) / 12.0); t.period = fs() / t.hertz;
            const Pan p = Pan::at (0.85 * ((k & 1) ? 1.0 : -1.0) * (0.4 + 0.6 * k / (kStrings - 1)));
            t.left = 0.5 * p.left; t.right = 0.5 * p.right;
            t.line.reset(); t.damp.reset();
        }
        tune();
    }
    void tune() noexcept
    {
        const bool frozen = isOn (pFreeze);
        const double corner = frozen ? 0.40 * fs() : std::min (0.40 * fs(), 1800.0 * std::exp2 (0.32 * value (pSympTimbre))), depth = 0.0004 * value (pModulation);
        const double slope = std::tan (kPi * corner / fs()), time = seconds();
        for (auto& t : strings_)
        {
            t.wave.advance (0.23 * kTurn, fs());
            t.damp.set (fs(), corner);
            // The damping costs a little time as well, which the string has to be shorter by.
            const double late = std::atan (std::tan (kPi * t.hertz / fs()) / slope) / (2.0 * kPi * t.hertz) * fs();
            t.delay = std::max (2.0, t.period * (1.0 + depth * t.wave.sine()) - 1.0 - late);
            t.back = frozen ? 0.99999 : std::pow (10.0, -3.0 / (time * t.hertz));
            t.drive = std::sqrt (1.0 - std::min (t.back, 0.9995));
        }
    }
    void setUp (int) override
    {
        tracker_.prepare (fs()); tracker_.setRange (NoteRange::full()); shifter_.prepare (fs());
        contact_.prepare (fs(), fs() > 60000.0 ? 2 : 4);
        for (auto& c : slaps_) c.prepare (fs(), 2);
        thin_.set (fs(), 260.0); input_.set (fs(), 160.0);
        for (auto& t : strings_) t.line.prepare ((int) (fs() / 40.0));
        for (auto* g : { &lead_, &symp_, &dry_, &buzz_, &hum_, &level_, &bend_, &open_ }) g->prepare (fs(), 12.0);
        short_ = std::exp (-1.0 / (0.004 * fs())); fade_ = 1.0 / (0.01 * fs());
    }
    void changed (int) noexcept override
    {
        lead_.set (share (pLead)); symp_.set (share (pSymp)); dry_.set (share (pDry)); level_.set (gain (pLevel)); bend_.set (value (pBend));
        buzz_.set (0.1 * value (pLeadTimbre)); hum_.set (0.08 * value (pSympTimbre)); open_.set (isOn (pFreeze) ? 0.0 : 1.0);
        // With a low Q a pick shakes every string; with a high one only those that fit the note answer.
        const double focus = value (pFocus) / 9.0;
        answer_ = 0.26 + 0.16 * focus; shake_ = 7.0 * (1.0 - focus) * (1.0 - focus);
        ring_ = std::exp (-6.91 / (0.4 * std::pow (30.0, value (pLeadRing) / 9.0) * fs()));
        sink_ = std::exp (-1.0 / (0.12 * std::pow (8.0, value (pLeadRing) / 9.0) * fs()));
    }

    Tracker tracker_;
    MonoVoice shifter_;
    Contact contact_;
    std::array<Contact, 2> slaps_;
    dsp::OnePole thin_, input_;
    dsp::Svf sweep_;
    std::array<String, kStrings> strings_;
    dsp::Noise noise_;
    Glide lead_, symp_, dry_, buzz_, hum_, level_, bend_, open_;
    double bright_ = 0.0, burst_ = 0.0, held_ = 0.0, strike_ = 0.0, answer_ = 0.3, shake_ = 1.0, ring_ = 0.999, sink_ = 0.999, short_ = 0.99, fade_ = 0.01, there_ = 1.0;
    int key_ = 0, scale_ = 0, turn_ = 0;
};
} // namespace court

void addCourtStrings (Registry& r) { addBlock<court::CourtStrings> (r, court::info()); }
} // namespace mr::pitch
