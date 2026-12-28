// Twelve Winds: twelve machines of movement behind one panel, after the Strymon Mobius. Speed, Depth and Level belong to all of
// them; what stands behind a name in brackets belongs to that machine. Every machine is an engine of its own:
//
//   WindTimes.h   Chorus (buckets with a clock that changes its pace, three lines, two readers), Flanger (six sweeps), Autoswell
//   WindPhases.h  Vibe (four unequal turns under a lamp), Phaser (a row that is solved with its way back; a ladder of notches that
//                 climbs), Filter (four poles, a wah), Formant (five hollows)
//   WindTurns.h   Rotary (a place with a horn, a drum and two microphones), Vintage Trem, Pattern Trem, Destroyer, Quadrature
#include "WindPhases.h"
#include "WindTimes.h"
#include "WindTurns.h"

namespace mr::strymon
{
namespace
{
class TwelveWinds : public Frame
{
public:
    enum Param { type, speed, depth, level,
        chorusMode, chorusMix, chorusTone, flangerMode, flangerRegen, flangerManual, flangerMix, horn, preamp, slow, haste, pace, side,
        vibeShape, vibeLow, vibeRoom, vibeMode, phaserMode, phaserRegen, phaserShape, phaserRoom, phaserSpread, filterMode, filterShape, filterMid, filterSharp, filterDry, filterSpread,
        vowelOne, vowelTwo, vowelShape, vowelSpread, vowelPedal, tremType, tremPan, patternShape, beat1, patternPan = beat1 + 8, rise, swellShape, bits, rate, small, vinyl, destroyMix, quadMode, quadShift, quadShape, quadMix };
    static constexpr size_t kMachines = 12; using Frame::Frame;
    double tailSeconds() const noexcept override { return 0.35; }

private:
    void build() override { for (auto* m : all_) m->prepare (fs_); level_.prepare (fs_, 14.0); door_.prepare (fs_); }
    void clear() noexcept override { for (auto* m : all_) m->clear(); }
    // What is thrown over inside a machine goes through the door as well: the mode is part of the number that is asked for.
    int asked() const noexcept
    {
        const int t = choice (type); int inside = 0; switch (t) { case 0: inside = choice (chorusMode); break; case 1: inside = choice (flangerMode); break; case 3: inside = choice (vibeMode); break; case 4: inside = choice (phaserMode); break; case 5: inside = choice (filterMode); break; case 7: inside = choice (tremType); break; case 10: inside = choice (small); break; case 11: inside = choice (quadMode); break; default: break; } return t + 12 * inside;
    }
    void aim (bool now) noexcept override { door_.ask (asked(), now); level_.aim (dsp::dbToGain (value (level)), now); if (door_.program() == asked()) steer (now); }
    void steer (bool now) noexcept
    {
        Wind w; w.hz = value (speed); w.travel = std::log (w.hz / 0.1) / std::log (200.0); w.depth = part (depth);
        w.chorus = { choice (chorusMode), part (chorusMix), 2.0 * part (chorusTone) - 1.0 }; w.chorus.tone *= 10.0; w.flanger = { choice (flangerMode), part (flangerRegen), part (flangerManual), part (flangerMix) }; w.rotary = { part (horn), part (preamp), part (slow), part (haste), on (pace), on (side) };
        w.vibe = { part (vibeShape), part (vibeLow), part (vibeRoom), on (vibeMode) }; w.phaser = { choice (phaserMode), choice (phaserShape), choice (phaserSpread), part (phaserRegen), part (phaserRoom) }; w.filter = { choice (filterMode), choice (filterShape), choice (filterSpread), part (filterMid), part (filterSharp), part (filterDry) };
        w.formant = { choice (vowelOne), choice (vowelTwo), choice (vowelShape), choice (vowelSpread), part (vowelPedal) }; w.vintage = { choice (tremType), choice (tremPan) }; w.pattern.shape = choice (patternShape); w.pattern.pan = on (patternPan); for (int k = 0; k < 8; ++k) w.pattern.beat[k] = choice (beat1 + k);
        w.swell = { choice (rise), choice (swellShape) }; w.destroyer = { choice (bits), choice (rate), choice (small), part (vinyl), part (destroyMix) }; w.quadrature = { choice (quadMode), choice (quadShape), part (quadShift), part (quadMix) };
        all_[(size_t) door_.program() % kMachines]->aim (w, now);
    }
    void tick() noexcept override { if (door_.tick()) { all_[(size_t) door_.program() % kMachines]->clear(); steer (true); } level_.tick(); all_[(size_t) door_.program() % kMachines]->tick(); }
    void run (float* l, float* r, int n) noexcept override
    {
        const auto m = (size_t) door_.program() % kMachines; all_[m]->run (l, r, n, place());
        // Side by side with a plucked phrase at the dials each comes with.
        static constexpr double even[kMachines] { -0.5, 2.0, -3.8, 3.4, 2.8, 1.2, 2.9, 1.5, 0.7, 3.0, -0.2, 0.3 }; const float e = (float) dsp::dbToGain (even[m]);
        for (int i = 0; i < n; ++i) { const float g = e * level_.next() * (door_.open() ? 1.0f : door_.at (place() + i)); l[i] *= g; r[i] *= g; }
    }
    ChorusWind chorus_; FlangerWind flanger_; RotaryWind rotary_; VibeWind vibe_; PhaserWind phaser_; FilterWind filter_; FormantWind formant_; VintageWind vintage_; PatternWind pattern_; SwellWind swell_; DestroyerWind destroyer_; QuadratureWind quadrature_;
    std::array<Machine*, kMachines> all_ { &chorus_, &flanger_, &rotary_, &vibe_, &phaser_, &filter_, &formant_, &vintage_, &pattern_, &swell_, &destroyer_, &quadrature_ }; Glide level_; Door door_;
};
} // namespace

void addTwelveWinds (Registry& r)
{
    const std::vector<std::string> spread { "Off", "1/4", "1/2", "3/4", "Full" }; std::vector<std::string> first; for (int k = 1; k <= 16; ++k) first.push_back (std::to_string (k)); first.push_back ("Full"); first.push_back ("Zero"); auto later = first; later.push_back ("End");
    std::vector<std::string> rises; for (const char* s : { "0.08 s", "0.10 s", "0.12 s", "0.14 s", "0.17 s", "0.20 s", "0.25 s", "0.30 s", "0.35 s", "0.40 s", "0.50 s", "0.60 s", "0.70 s", "0.80 s", "0.90 s", "1.00 s", "1.20 s", "1.40 s", "1.70 s", "2.00 s", "2.50 s", "3.00 s", "4.00 s" }) rises.push_back (s);
    EffectInfo i;
    i.id = "modulation.twelve-winds"; i.name = "Twelve Winds"; i.reference = "Strymon Mobius"; i.category = "Modulation";
    i.note = "All twelve machines in one block, each with an engine of its own; a control with a machine's name behind it belongs to that machine. The names, the choices and their order, Level from -3 to +3 dB, the swell times from 0.08 to 4 s, the bit depths and sample rates of Destroyer, 33 1/3 to 78 turns a minute, plus and minus 25 cents of Detune, up to eight beats of 1 to 16 cuts, what Speed and Depth do on each machine: from the manual, pages 2 to 4, 7 to 19 and 24. "
             "Not printed there, and so our own: the reach of Speed in Hz, the corners and times of every machine, the course of the dials that only show a bar, what Cab Direction turns (here the microphones stand in front or behind) and what Full Spread is (here half a turn). For Vintage Trem the maker names the same three kinds as on the other pedal with a tremolo, and here they are the same as in Tide and Tank. Tap Division is the tempo of the app; Pre/Post is a matter of cables.";
    i.params = {
        pick ("machine", "Type", { "Chorus", "Flanger", "Rotary", "Vibe", "Phaser", "Filter", "Formant", "Vintage Trem", "Pattern Trem", "Autoswell", "Destroyer", "Quadrature" }, 0), evenly ("speed", "Speed", Unit::hertz, 0.1f, 20.0f, 0.75f, true), dial ("depth", "Depth", 5.0f), decibels ("level", "Level", -3.0f, 3.0f, 0.0f),
        pick ("chorusmode", "Mode (Chorus)", { "dBucket", "Multi", "Vibrato", "Detune", "Digital" }, 0), percent ("chorusmix", "Mix (Chorus)", 50.0f), dial ("chorustone", "Tone (Chorus)", 5.0f),
        pick ("flangermode", "Mode (Flanger)", { "Silver", "Grey", "Black +", "Black -", "Zero +", "Zero -" }, 0), dial ("regen", "Regen (Flanger)", 4.5f), dial ("manual", "Manual (Flanger)", 5.0f), percent ("flangermix", "Mix (Flanger)", 50.0f),
        dial ("horn", "Horn Level (Rotary)", 6.5f), dial ("preamp", "Preamp Drive (Rotary)", 3.0f), dial ("slow", "Slow Rotor Speed (Rotary)", 5.0f), dial ("haste", "Acceleration (Rotary)", 5.0f), pick ("pace", "Slow/Fast (Rotary)", { "Slow", "Fast" }, 1), pick ("cabside", "Cab Direction (Rotary)", { "Front", "Rear" }, 0),
        dial ("vibeshape", "Waveshape (Vibe)", 4.0f), dial ("vibelow", "Low End (Vibe)", 3.0f), dial ("viberoom", "Headroom (Vibe)", 7.0f), pick ("vibemode", "Mode (Vibe)", { "Chorus", "Vibrato" }, 0),
        pick ("phasermode", "Mode (Phaser)", { "2 Stage", "4 Stage", "6 Stage", "8 Stage", "12 Stage", "16 Stage", "Barber Pole" }, 1), dial ("phaserregen", "Regen (Phaser)", 4.0f), pick ("phasershape", "Waveshape (Phaser)", { "Sine", "Square", "Ramp", "Tri", "Saw" }, 0), dial ("phaserroom", "Headroom (Phaser)", 7.0f), pick ("phaserspread", "Spread (Phaser)", spread, 0),
        pick ("filtermode", "Mode (Filter)", { "Low Pass", "High Pass", "Wah" }, 0), pick ("filtershape", "Waveshape (Filter)", { "Sine", "Triangle", "Square", "Ramp", "Saw", "Random", "Envelope +", "Envelope -" }, 0), dial ("filtermid", "Frequency Mid (Filter)", 5.5f), dial ("resonance", "Resonance (Filter)", 5.0f), dial ("filterdry", "Dry Level (Filter)", 0.0f), pick ("filterspread", "Spread (Filter)", spread, 0),
        pick ("vowel1", "Vowel 1 (Formant)", { "AA", "A", "EE", "EYE", "OH", "OOH", "Random" }, 0), pick ("vowel2", "Vowel 2 (Formant)", { "AA", "A", "EE", "EYE", "OH", "OOH", "Random" }, 5), pick ("vowelshape", "Waveshape (Formant)", { "Sine", "Square", "Ramp", "Saw", "Random", "Envelope", "Expression" }, 0), pick ("vowelspread", "Spread (Formant)", spread, 0), percent ("pedal", "Expression (Formant)", 0.0f),
        pick ("tremtype", "Type (Vintage Trem)", { "Tube", "Harmonic", "Photoresistor" }, 0), pick ("trempan", "Pan (Vintage Trem)", { "Off", "Half", "Full" }, 0),
        pick ("patternshape", "Waveshape (Pattern Trem)", { "Sine", "Triangle", "Square", "Rectangle", "Pulse", "Ramp", "Saw" }, 2), pick ("beat1", "Beat 1 (Pattern Trem)", first, 1), pick ("beat2", "Beat 2 (Pattern Trem)", later, 3), pick ("beat3", "Beat 3 (Pattern Trem)", later, 1), pick ("beat4", "Beat 4 (Pattern Trem)", later, 2),
        pick ("beat5", "Beat 5 (Pattern Trem)", later, 18), pick ("beat6", "Beat 6 (Pattern Trem)", later, 18), pick ("beat7", "Beat 7 (Pattern Trem)", later, 18), pick ("beat8", "Beat 8 (Pattern Trem)", later, 18), pick ("patternpan", "Pan (Pattern Trem)", { "Off", "On" }, 0),
        pick ("rise", "Rise Time (Autoswell)", rises, 9), pick ("swellshape", "Shape (Autoswell)", { "Exponential", "Quadratic", "Ramp", "Logarithmic" }, 1),
        pick ("bits", "Bit Depth (Destroyer)", { "4", "4.5", "5", "5.5", "6", "6.5", "7", "7.5", "8", "9", "10", "11", "12", "13", "14", "15", "16", "18", "20", "24", "32" }, 6), pick ("rate", "Sample Rate (Destroyer)", { "750 Hz", "1 kHz", "1.5 kHz", "2 kHz", "3 kHz", "4 kHz", "5 kHz", "6 kHz", "7 kHz", "8 kHz", "9 kHz", "10 kHz", "11 kHz", "12 kHz", "14 kHz", "16 kHz", "19 kHz", "24 kHz", "32 kHz", "48 kHz", "96 kHz" }, 9),
        pick ("small", "Filter Shape (Destroyer)", { "Off", "Portable Amp", "Phonograph", "Clock Radio", "Bullhorn", "Plastic Megaphone", "Telephone", "Cell Phone", "Intercom" }, 1), dial ("vinyl", "Vinyl (Destroyer)", 0.0f), percent ("destroymix", "Mix (Destroyer)", 70.0f),
        pick ("quadmode", "Mode (Quadrature)", { "AM", "FM", "Freq Shifter +", "Freq Shifter -" }, 2), dial ("shift", "Shift (Quadrature)", 3.0f), pick ("quadshape", "Waveshape (Quadrature)", { "Sine", "Triangle", "Square", "Ramp", "Saw", "Random", "Envelope" }, 0), percent ("quadmix", "Mix (Quadrature)", 60.0f),
    };
    add<TwelveWinds> (r, i);
}
} // namespace mr::strymon
