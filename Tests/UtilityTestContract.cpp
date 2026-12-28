// What every block of the family owes the engine: the identity and controls of the
// specification, finite output at any setting, rate and block size, no allocation
// while it runs, no memory of earlier sound after reset().
#include "UtilityTestTools.h"
#include "bench/AllocationHooks.h"

using namespace utilitytest;
using mr::Method;

namespace
{
using mr::Unit;

// Written by a script from research/specs/utility.json, not by hand.
struct Param { const char* id; const char* name; Unit unit; double min, max, def, skew; bool sync; const char* choices; };
struct Block { const char* id; const char* name; const char* reference; Method method; std::vector<Param> params; };
const std::vector<Block> kSpecification {
    { "utility.gain", "Level Trim", "Darkglass Anagram Gain", Method::utility, {
        { "gain", "Gain", Unit::decibel, -40.1, 20, 0, 1, false, "" },
        { "polarity", "Polarity", Unit::choice, 0, 1, 0, 1, false, "Normal|Inverted" },
    } },
    { "utility.volume", "Treadle Level", "BOSS GX-100 / GT-1000 FOOT VOLUME", Method::behavioural, {
        { "position", "Position", Unit::percent, 0, 100, 100, 1, false, "" },
        { "min", "Heel", Unit::percent, 0, 100, 0, 1, false, "" },
        { "max", "Toe", Unit::percent, 0, 100, 100, 1, false, "" },
        { "curve", "Curve", Unit::choice, 0, 4, 2, 1, false, "Slow 1|Slow 2|Normal|Fast|Audio" },
    } },
    { "utility.pan", "Placement", "", Method::utility, {
        { "pan", "Pan", Unit::percent, -100, 100, 0, 1, false, "" },
        { "level", "Level", Unit::decibel, -60, 12, 0, 1, false, "" },
        { "mode", "Stereo In", Unit::choice, 0, 2, 0, 1, false, "Balance|Stereo|Mono" },
        { "law", "Law", Unit::choice, 0, 2, 0, 1, false, "-3 dB|-4.5 dB|-6 dB" },
    } },
    { "utility.width", "Stereo Desk", "Line 6 HX Stereo Width", Method::utility, {
        { "width", "Width", Unit::percent, 0, 100, 100, 1, false, "" },
        { "balance", "Balance", Unit::percent, -100, 100, 0, 1, false, "" },
        { "level", "Level", Unit::decibel, -60, 12, 0, 1, false, "" },
        { "swap", "Swap L/R", Unit::choice, 0, 1, 0, 1, false, "Off|On" },
        { "rightPolarity", "Right Polarity", Unit::choice, 0, 1, 0, 1, false, "Normal|Inverted" },
        { "lowMono", "Low Mono", Unit::hertz, 30, 400, 30, 0.5, false, "" },
        { "leftPolarity", "Left Polarity", Unit::choice, 0, 1, 0, 1, false, "Normal|Inverted" },
    } },
    { "utility.imager", "Field Widener", "Line 6 HX Stereo Imager", Method::behavioural, {
        { "width", "Width", Unit::percent, 0, 200, 130, 1, false, "" },
        { "mode", "Mode", Unit::choice, 0, 1, 0, 1, false, "Stereo In|Mono In" },
        { "pan", "Pan", Unit::percent, -100, 100, 0, 1, false, "" },
        { "level", "Level", Unit::decibel, -60, 12, 0, 1, false, "" },
        { "method", "Mono Method", Unit::choice, 0, 1, 1, 1, false, "Offset|Mono-safe" },
        { "time", "Time", Unit::milliseconds, 1, 30, 12, 0.6, false, "" },
    } },
    { "utility.align", "Path Align", "", Method::utility, {
        { "delay", "Delay", Unit::milliseconds, 0, 30, 0, 0.6, false, "" },
        { "phase", "Phase", Unit::degrees, 0, 180, 0, 1, false, "" },
        { "polarity", "Polarity", Unit::choice, 0, 1, 0, 1, false, "Normal|Inverted" },
        { "side", "Side", Unit::choice, 0, 2, 0, 1, false, "Both|Left|Right" },
    } },
    { "utility.touch-split", "Touch Lane", "Line 6 HX Split Dynamic; BOSS GX-100 / GT-1000 DIVIDER dynamic", Method::behavioural, {
        { "threshold", "Threshold", Unit::decibel, -60, 0, -30, 1, false, "" },
        { "attack", "Attack", Unit::milliseconds, 1, 1000, 50, 0.4, false, "" },
        { "decay", "Decay", Unit::milliseconds, 1, 2000, 200, 0.4, false, "" },
        { "pass", "Pass", Unit::choice, 0, 1, 0, 1, false, "Loud|Soft" },
    } },
    { "utility.freeze", "Held Frame", "BOSS ME-90 pedal effect FREEZE", Method::behavioural, {
        { "freeze", "Freeze", Unit::onOff, 0, 1, 0, 1, false, "" },
        { "level", "Level", Unit::decibel, -40, 6, 0, 1, false, "" },
        { "fadeIn", "Fade In", Unit::milliseconds, 0, 3000, 10, 0.35, true, "" },
        { "fadeOut", "Fade Out", Unit::milliseconds, 0, 10000, 300, 0.35, true, "" },
        { "dry", "Dry", Unit::decibel, -60, 0, 0, 1, false, "" },
        { "window", "Window", Unit::choice, 0, 2, 1, 1, false, "Short|Medium|Long" },
        { "tone", "Tone", Unit::hertz, 500, 20000, 20000, 0.3, false, "" },
    } },
    { "utility.laser", "Ray Dive", "BOSS GT-100 ACCEL FX LASER BEAM", Method::behavioural, {
        { "trigger", "Trigger", Unit::onOff, 0, 1, 0, 1, false, "" },
        { "rate", "Rate", Unit::hertz, 0.5, 20, 6, 0.5, true, "" },
        { "depth", "Depth", Unit::percent, 0, 100, 70, 1, false, "" },
        { "rise", "Rise Time", Unit::milliseconds, 0, 3000, 300, 0.5, true, "" },
        { "fall", "Fall Time", Unit::milliseconds, 0, 3000, 500, 0.5, true, "" },
        { "level", "Level", Unit::decibel, -20, 6, 0, 1, false, "" },
    } },
    { "utility.pedal-voice", "Vowel Treadle", "BOSS ME-90 pedal effect VOICE", Method::behavioural, {
        { "pedal", "Pedal", Unit::percent, 0, 100, 50, 1, false, "" },
        { "from", "Heel Vowel", Unit::choice, 0, 4, 4, 1, false, "A|E|I|O|U" },
        { "to", "Toe Vowel", Unit::choice, 0, 4, 0, 1, false, "A|E|I|O|U" },
        { "focus", "Focus", Unit::percent, 0, 100, 50, 1, false, "" },
        { "mix", "Mix", Unit::percent, 0, 100, 100, 1, false, "" },
        { "level", "Level", Unit::decibel, -20, 12, 0, 1, false, "" },
        { "voice", "Voice", Unit::choice, 0, 1, 1, 1, false, "Bass|Tenor" },
    } },
    { "utility.exit-eq", "Exit EQ", "BOSS GT-1 MASTER EQ", Method::behavioural, {
        { "low", "Low", Unit::decibel, -20, 20, 0, 1, false, "" },
        { "mid", "Mid", Unit::decibel, -20, 20, 0, 1, false, "" },
        { "high", "High", Unit::decibel, -20, 20, 0, 1, false, "" },
        { "midFreq", "Mid Freq", Unit::hertz, 20, 10000, 800, 0.25, false, "" },
        { "midQ", "Mid Q", Unit::none, 0.5, 16, 1, 0.4, false, "" },
    } },
    { "utility.shuffle-loop", "Slice Carousel", "Line 6 HX Shuffling Looper", Method::behavioural, {
        { "switch", "Switch", Unit::onOff, 0, 1, 0, 1, false, "" },
        { "slices", "Slices", Unit::none, 1, 32, 8, 1, false, "" },
        { "shuffle", "Shuffle", Unit::percent, 0, 100, 50, 1, false, "" },
        { "pitch", "Pitch", Unit::percent, 0, 100, 10, 1, false, "" },
        { "reverse", "Reverse", Unit::percent, 0, 100, 15, 1, false, "" },
        { "repeat", "Repeat", Unit::percent, 0, 100, 10, 1, false, "" },
        { "length", "Length", Unit::none, 1, 32, 8, 1, false, "" },
        { "interval1", "Interval 1", Unit::semitones, -12, 12, -12, 1, false, "" },
        { "interval2", "Interval 2", Unit::semitones, -12, 12, 12, 1, false, "" },
        { "smoothing", "Smoothing", Unit::percent, 0, 100, 10, 1, false, "" },
        { "drift", "Drift", Unit::percent, 0, 100, 0, 1, false, "" },
        { "playback", "Playback", Unit::decibel, -60, 6, 0, 1, false, "" },
        { "lowCut", "Low Cut", Unit::hertz, 20, 1000, 20, 0.4, false, "" },
        { "highCut", "High Cut", Unit::hertz, 1000, 20000, 20000, 0.4, false, "" },
    } },
};

std::string joined (const std::vector<std::string>& v) { std::string s; for (const auto& x : v) s += (s.empty() ? "" : "|") + x; return s; }

void identity (const mr::Registry& all)
{
    std::printf ("identity and controls\n");
    near ("blocks registered", (double) all.all().size(), (double) kSpecification.size(), 0);
    for (const auto& want : kSpecification)
    {
        const auto* def = all.find (want.id);
        if (def == nullptr) { yes (std::string (want.id) + " is registered", false); continue; }
        const auto& i = def->info;
        int wrong = 0;
        const auto check = [&] (bool ok, const std::string& what) { if (! ok) { ++wrong; std::printf ("      %s: %s\n", want.id, what.c_str()); } };
        check (i.name == want.name && i.reference == want.reference && i.method == want.method && ! i.category.empty(), "name, reference, method or category");
        check (i.method == Method::utility || ! i.note.empty(), "a modelled block needs a note");
        check (i.params.size() == want.params.size(), "number of parameters");
        for (size_t k = 0; k < std::min (i.params.size(), want.params.size()); ++k)
        {
            const auto& p = i.params[k]; const auto& w = want.params[k];
            const auto same = [] (float a, double b) { return a == (float) b; };
            check (p.id == w.id && p.name == w.name && p.unit == w.unit && p.tempoSync == w.sync, std::string (w.id) + ": id, name, unit or tempo");
            check (same (p.min, w.min) && same (p.max, w.max) && same (p.def, w.def) && same (p.skew, w.skew), std::string (w.id) + ": range, default or skew");
            check (joined (p.choices) == w.choices, std::string (w.id) + ": choices");
        }
        std::vector<mr::bench::Problem> problems;
        mr::bench::checkInfo (i, problems);
        for (const auto& p : problems) check (false, p.text);
        near (std::string (want.id) + ": differences from the specification", wrong, 0, 0);
    }
}

// Rates from 44.1 to 192 kHz, blocks of 1, 32 and 512, noise, sweeps, impulses, squares,
// knobs thrown about at random; and the block with everything it can do switched on.
void stability (const mr::EffectDef& def)
{
    const mr::bench::Setup setup { &def, {} };
    const auto s = mr::bench::measureStability (setup);
    std::printf ("%s\n", def.info.id.c_str());
    near ("  runs with samples that are not finite, subnormal or beyond +40 dBFS", (double) s.faults.size(), 0, 0);
    for (const auto& c : s.faults) std::printf ("      %s at %.0f Hz, block %d: %lld not finite, peak %.3g\n", c.signal.c_str(), c.fs, c.block, c.health.nonFinite, c.health.peak);
    near ("  allocations inside process() and setParameter()", (double) s.allocations, 0, 0);
    between ("  block sizes 1, 32 and 512 differ by, dB", s.blockSizeDb, -200, -120);
    between ("  two fresh instances differ by, dB", s.repeatDb, -200, -200);
    between ("  silence after reset(), dBFS", s.afterResetDb, -200, -200);
    yes ("  the output leaves the subnormal range", ! s.subnormalTail);
}

// The same with a foot on the switches: press, play, press again, release, at three rates.
void switches (const mr::EffectDef& def, const char* id, const std::vector<std::pair<int, float>>& settings)
{
    int index = -1;
    for (size_t i = 0; i < def.info.params.size(); ++i) if (def.info.params[i].id == id) index = (int) i;
    double worst = -200.0, peakOut = 0.0; long long allocations = 0, bad = 0;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        mr::bench::Stereo first;
        for (int block : { 1, 37, 512 })
        {
            auto fx = def.create();
            fx->prepare (fs, 512);
            for (const auto& [k, v] : settings) fx->setParameter (k, v);
            fx->reset();
            auto s = mr::bench::noiseSignal (fs, 3.0, 0.3, 77u);
            // Moments that are ends of blocks for every size: 18944 = 37 x 512.
            const int beat = 18944;
            for (int at = 0, k = 0; at < s.size(); ++k)
            {
                const mr::bench::AllocationWatch watch;
                fx->setParameter (index, (float) ((k + 1) % 2));
                const int end = std::min (s.size(), at + beat);
                while (at < end)
                {
                    mr::Block b;
                    b.left = s.l.data() + at; b.right = s.r.data() + at; b.numSamples = std::min (block, end - at);
                    fx->process (b);
                    at += b.numSamples;
                }
                allocations += watch.count();
            }
            for (const auto* side : { &s.l, &s.r }) for (float v : *side) { if (! std::isfinite (v)) ++bad; else peakOut = std::max (peakOut, (double) std::abs (v)); }
            if (block == 1) first = s; else worst = std::max (worst, mr::bench::residualDb (s, first));
        }
    }
    std::printf ("%s with its switch in use\n", def.info.id.c_str());
    near ("  samples that are not finite", (double) bad, 0, 0);
    between ("  loudest sample", peakOut, 0.3, 10);
    near ("  allocations", (double) allocations, 0, 0);
    between ("  block sizes 1, 37 and 512 differ by, dB", worst, -200, -120);
}

// A number that is none must not get into a block for good.
void nonsense (const mr::EffectDef& def)
{
    auto fx = def.create();
    fx->prepare (48000.0, 64);
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    for (int i = -1; i <= (int) def.info.params.size(); ++i) for (float v : { nan, inf, -inf, 1.0e30f }) fx->setParameter (i, v);
    for (size_t i = 0; i < def.info.params.size(); ++i) fx->setParameter ((int) i, def.info.params[i].def);
    fx->reset();
    auto s = mr::bench::noiseSignal (48000.0, 0.5, 0.3);
    for (int at = 0; at < s.size(); at += 64) { mr::Block b; b.left = s.l.data() + at; b.right = s.r.data() + at; b.numSamples = std::min (64, s.size() - at); fx->process (b); }
    double p = 0.0; bool ok = true;
    for (float v : s.l) { ok = ok && std::isfinite (v); p = std::max (p, (double) std::abs (v)); }
    yes (def.info.id + ": works again after NaN, infinity and wrong indices", ok && p < 10.0);
}
} // namespace

int main()
{
    mr::Registry all;
    mr::registerUtility (all);
    identity (all);
    std::printf ("\nstability\n");
    for (const auto& def : all.all()) stability (*def);
    std::printf ("\nswitches\n");
    switches (*all.find ("utility.freeze"), "freeze", {});
    switches (*all.find ("utility.freeze"), "freeze", { { 2, 0.0f }, { 3, 2000.0f }, { 5, 0.0f }, { 6, 3000.0f } });
    switches (*all.find ("utility.laser"), "trigger", {});
    switches (*all.find ("utility.shuffle-loop"), "switch", { { 2, 100.0f }, { 3, 60.0f }, { 4, 50.0f }, { 9, 80.0f }, { 10, 50.0f }, { 12, 200.0f }, { 13, 4000.0f } });
    std::printf ("\nnonsense\n");
    for (const auto& def : all.all()) nonsense (*def);
    return finish();
}
