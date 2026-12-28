#pragma once
// A swell in front of a recorded sound: the reverb of its first hit, turned round, so that it grows up to that hit and stops
// there. It needs the future, so it is not an effect that runs along: it is rendered from a finished clip.
//
//   copy a piece from the hit on -> backwards -> hall and its tail -> backwards again -> end it on the hit
//
//   mr::reverb::BeforeSettings s;  s.seconds = 1.5;
//   mr::reverb::Before swell;  std::string why;
//   if (mr::reverb::renderBefore (left, right, frames, 48000.0, s, swell, why))
//       // put swell.left / swell.right so that its sample swell.lead lies on sample swell.hit of the clip
//
// The clip is only read. Any thread but the audio thread. For a clip of the studio see Source/plugin/StudioSwell.h, which
// does the reading, the placing and the step of undo as well.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace mr::reverb
{
struct BeforeSettings
{
    double seconds = 1.5;        // how long it grows in front of the hit, 0.1 .. 8
    double rise = 50.0;          // 0 even, 100 out of nothing: 20 to 60 dB over that time
    double levelDb = -4.0;       // its last tenth of a second against the first three tenths of the clip, -40 .. 12
    double feed = 0.6;           // how much of the clip makes it, seconds from the hit, 0.05 .. 10
    double under = 0.0;          // 0..100: how much of it goes on under the clip, as far as `feed`; 0: it ends on the hit
    double tone = 7000.0;        // high cut, Hz
    double lowCut = 120.0;       // Hz: a bass keeps its lows for the hit itself
    double width = 100.0;        // 0 mono .. 100
};
struct Before
{
    std::vector<float> left, right;
    int64_t lead = 0;            // samples of the swell in front of the hit
    int64_t hit = 0;             // where the hit is in the clip, samples
};
// Where the first sound begins: 0 when it begins at once, -1 when there is none.
int64_t firstHit (const float* left, const float* right, int64_t frames, double sampleRate);

// `right` may be nullptr. `goOn` is asked now and then, with 0..1; false ends it. On false `made` is empty and `error` says why.
bool renderBefore (const float* left, const float* right, int64_t frames, double sampleRate, const BeforeSettings&, Before& made, std::string& error, const std::function<bool (float)>& goOn = {});
} // namespace mr::reverb
