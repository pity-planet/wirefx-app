#include "Phrases.h"
#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

using namespace juce;
namespace
{
// A plucked string: a burst of noise as long as the string, going round through a loss that takes the highs first. (Karplus and Strong, 1983, with
// the fraction of a sample from Jaffe and Smith.)
void pluck (std::vector<float>& out, double fs, double at, double until, double hz, float level, float soft, Random& dice)
{
    const double period = fs / hz; const double loss = 0.5; const int whole = (int) std::floor (period - loss - 0.1); if (whole < 8) return; const double rest = period - loss - whole; const float c = (float) ((1.0 - rest) / (1.0 + rest));
    std::vector<float> line ((size_t) whole); float low = 0.0f; for (auto& s : line) { low += (dice.nextFloat() * 2.0f - 1.0f - low) * soft; s = low; }
    // The pick stands a seventh of the string from its end: what has a knot there is missing.
    { const auto was = line; const auto shift = (size_t) jmax (1, whole / 7); for (size_t i = 0; i < line.size(); ++i) line[i] = was[i] - was[(i + line.size() - shift) % line.size()]; } float top = 1.0e-6f; for (const float s : line) top = jmax (top, std::abs (s)); for (auto& s : line) s *= level / top;
    const double rings = hz < 100.0 ? 9.0 : hz < 200.0 ? 7.0 : 5.0; const float keep = (float) std::pow (10.0, -3.0 * period / (fs * rings)), damped = keep * 0.90f; const auto from = (size_t) (at * fs), stop = (size_t) (until * fs); size_t k = 0; float before = 0.0f, in = 0.0f, passed = 0.0f;
    for (size_t i = from; i < out.size(); ++i)
    {
        const float x = line[k]; out[i] += x; const float mean = (i < stop ? keep : damped) * 0.5f * (x + before); before = x; const float y = c * (mean - passed) + in; in = mean; passed = y; line[k] = y; if (++k >= line.size()) k = 0;
    }
}
double pitch (int midi) { return 440.0 * std::pow (2.0, (midi - 69) / 12.0); }
}

compare::Phrase phrases::made (double rate, bool bass, float peakDb)
{
    compare::Phrase p; p.rate = rate; std::vector<float> x ((size_t) (8.0 * rate), 0.0f); Random dice (1984); const auto note = [&] (double beat, double beats, int midi, float level) { pluck (x, rate, beat * 0.5, (beat + beats) * 0.5, pitch (midi), level, bass ? 0.30f : 0.55f, dice); };
    const auto strum = [&] (double beat, double beats, std::initializer_list<int> all, float level, bool up = false) { int i = 0; const int n = (int) all.size(); for (const int m : all) { note (beat + 0.018 * (up ? n - 1 - i : i), beats, m, level * (up ? 0.8f : 1.0f)); ++i; } };
    if (bass) { const int roots[] { 28, 36, 31, 38 }; for (int bar = 0; bar < 4; ++bar) { const double b = 4.0 * bar; const int r = roots[bar]; note (b, 1.4, r, 1.0f); note (b + 1.5, 0.4, r, 0.75f); note (b + 2.0, 0.9, r + 12, 0.85f); note (b + 3.0, 0.45, r + 7, 0.8f); note (b + 3.5, 0.45, bar == 3 ? 35 : r + 10, 0.7f); } }
    else
    {
        strum (0.0, 1.9, { 40, 47, 52, 55, 59, 64 }, 0.55f); strum (2.0, 0.9, { 40, 47, 52, 55, 59, 64 }, 0.45f); strum (3.0, 0.45, { 52, 55, 59, 64 }, 0.38f, true); strum (3.5, 0.45, { 40, 47, 52, 55, 59, 64 }, 0.48f);
        const int c[] { 48, 52, 55, 60, 64, 60, 55, 52 }; for (int i = 0; i < 8; ++i) note (4.0 + 0.5 * i, 3.9 - 0.5 * i, c[i], i == 0 ? 0.8f : 0.6f);
        strum (8.0, 2.9, { 43, 47, 50, 55, 59, 67 }, 0.55f); strum (11.0, 0.9, { 50, 55, 59, 67 }, 0.42f, true);
        const std::tuple<double, double, int> line[] { { 12.0, 0.9, 62 }, { 13.0, 0.45, 64 }, { 13.5, 0.45, 67 }, { 14.0, 0.9, 69 }, { 15.0, 0.9, 71 } }; for (const auto& [b, l, m] : line) note (b, l, m, 1.0f);
    }
    float top = 1.0e-6f; for (const float s : x) top = jmax (top, std::abs (s)); const float gain = Decibels::decibelsToGain (peakDb) / top; const int fade = (int) (0.02 * rate); for (size_t i = 0; i < x.size(); ++i) { x[i] *= gain; if (const auto left = x.size() - 1 - i; left < (size_t) fade) x[i] *= (float) left / (float) fade; }
    p.in[2].assign (x.size(), 0.0f); p.in[1] = x; p.in[0] = std::move (x);
    const std::array<std::array<int, 3>, 4> chords { { { 52, 55, 59 }, { 48, 52, 55 }, { 50, 55, 59 }, { 50, 54, 57 } } };
    for (int bar = 0; bar < 4; ++bar) for (const bool on : { true, false }) for (const int m : chords[(size_t) bar]) { mr::NoteEvent e; e.kind = on ? mr::NoteEvent::Kind::on : mr::NoteEvent::Kind::off; e.note = (unsigned char) m; e.value = on ? 0.7f : 0.0f; e.offset = (int) ((2.0 * bar + (on ? 0.0 : 1.85)) * rate); p.notes.push_back (e); }
    std::stable_sort (p.notes.begin(), p.notes.end(), [] (auto& a, auto& b) { return a.offset < b.offset; }); return p;
}

File phrases::lastFile() { return RigProcessor::presetFolder().getParentDirectory().getChildFile ("Last phrase.wav"); }
bool phrases::keep (const compare::Phrase& p)
{
    if (! p.notes.empty() || p.length() == 0) return false; const auto f = lastFile(); if (! f.getParentDirectory().createDirectory()) return false; TemporaryFile t (f);
    {
        std::unique_ptr<OutputStream> out (t.getFile().createOutputStream()); if (out == nullptr) return false; WavAudioFormat wav; auto w = wav.createWriterFor (out, AudioFormatWriterOptions().withSampleRate (p.rate).withNumChannels (compare::kInputs).withBitsPerSample (24)); if (w == nullptr) return false;
        const float* sides[compare::kInputs]; for (int c = 0; c < compare::kInputs; ++c) sides[c] = p.in[(size_t) c].data(); if (! w->writeFromFloatArrays (sides, compare::kInputs, p.length())) return false;
    }
    return t.overwriteTargetFileWithTemporary();
}
bool phrases::last (double rate, bool voice, compare::Phrase& to)
{
    const auto f = lastFile(); if (! f.existsAsFile()) return false; WavAudioFormat wav; std::unique_ptr<AudioFormatReader> r (wav.createReaderFor (new FileInputStream (f), true)); if (r == nullptr || (int) r->numChannels != compare::kInputs || std::abs (r->sampleRate - rate) > 0.5) return false;
    AudioBuffer<float> b (compare::kInputs, (int) jmin ((int64) (compare::kLongest * rate), r->lengthInSamples)); if (b.getNumSamples() < (int) (compare::kShortest * rate) || ! r->read (b.getArrayOfWritePointers(), compare::kInputs, 0, b.getNumSamples())) return false;
    if (b.getMagnitude (voice ? 2 : 0, 0, b.getNumSamples()) < 0.003f && (voice || b.getMagnitude (1, 0, b.getNumSamples()) < 0.003f)) return false;       // it was played on something else
    to = {}; to.rate = rate; for (int c = 0; c < compare::kInputs; ++c) to.in[(size_t) c].assign (b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples()); return true;
}
