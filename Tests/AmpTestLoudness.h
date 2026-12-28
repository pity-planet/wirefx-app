#pragma once
// Level of every amplifier at its default settings against bypass, with and without its
// power section, and whether it plays the same whatever the block size. The programs
// AmpTestLevels*.cpp do a part of the specification each.
//
//   AmpTestLevels            the checks
//   AmpTestLevels --trims    writes the lines of scripts/amp-trims.json for the present sound to the screen
//
// The trims bring the phrase to its level at the input. Distortion adds highs, to which the
// ear answers more: where the block would then be louder than bypass by more than 2.5 dB
// with the ear's weighting, that decides.
#include "AmpTestTools.h"
#include "bench/Measure.h"

#include "../Source/dsp/effects/amp/register.h"

namespace amptest
{
constexpr double kMostForTheEar = 2.5;
struct Loudness { double level = 0, ear = 0; double off() const { return std::max (level, ear - kMostForTheEar); } }; // dB against bypass

inline Loudness play (const mr::EffectDef& def, bool power, const std::vector<float>& phrase, int block, std::vector<float>* out = nullptr)
{
    auto fx = def.create();
    fx->prepare (48000.0, 512);
    for (size_t p = 0; p < def.info.params.size(); ++p) fx->setParameter ((int) p, def.info.params[p].id == "powerAmp" ? (power ? 1.0f : 0.0f) : def.info.params[p].def);
    fx->reset();
    mr::bench::Stereo dry; dry.l = dry.r = phrase;
    mr::bench::Stereo wet = dry;
    auto& l = wet.l; auto& r = wet.r;
    for (size_t i = 0; i < l.size(); i += (size_t) block)
    {
        mr::Block b; b.left = l.data() + i; b.right = r.data() + i; b.numSamples = (int) std::min ((size_t) block, l.size() - i);
        fx->process (b);
    }
    const auto end = (size_t) (mr::bench::kPhraseSounding * 48000.0);
    Loudness x;
    x.level = mr::bench::powerDb (mr::bench::power (l, 0, end)) - mr::bench::kPlayingLevelDb;
    x.ear = mr::bench::loudnessDb (wet) - mr::bench::loudnessDb (dry);
    if (out != nullptr) *out = l;
    return x;
}

inline int checkLoudness (mr::amp::Table table, int from, int to, int argc, char** argv)
{
    const bool trims = argc > 1 && std::strcmp (argv[1], "--trims") == 0;
    FlushDenormals quiet;
    mr::Registry registry;
    mr::registerAmp (registry);
    const auto phrase = mr::bench::guitarPhrase (48000.0);
    for (int i = from; i < std::min (to, table.size); ++i)
    {
        const auto& data = table.blocks[i];
        const auto* found = registry.find (data.id);
        if (found == nullptr) { between (std::string (data.id) + ": registered", 0, 1, 1); continue; }
        const auto& def = *found;
        std::vector<float> one;
        const Loudness on = play (def, true, phrase, 64, &one), off = play (def, false, phrase, 64);
        if (trims)
        {
            std::printf (" \"%s\": { \"power\": %.1f, \"preamp\": %.1f },\n", data.id, data.trimDb - on.off(), data.preampTrimDb - off.off());
            std::fflush (stdout);
            continue;
        }
        between (def.info.id + ": level against bypass, dB", on.level, -2.0, 1.0);
        between (def.info.id + ": the same with the ear's weighting, dB", on.ear, -3.0, 3.0);
        between (def.info.id + ": level without the power section, dB", off.level, -2.0, 1.0);
        between (def.info.id + ": the same with the ear's weighting, dB", off.ear, -3.0, 3.0);
        if (i % 7 != 0) continue;
        std::vector<float> other;
        play (def, true, phrase, 173, &other);
        double worst = 0.0;
        for (size_t k = 0; k < one.size(); ++k) worst = std::max (worst, (double) std::abs (one[k] - other[k]));
        between (def.info.id + ": difference between block sizes", worst, 0.0, 0.0);
    }
    return trims ? 0 : finish();
}
} // namespace amptest
