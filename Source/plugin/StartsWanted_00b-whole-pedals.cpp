#include "SourceNames.h"
#include "Starts.h"

#include <unordered_map>

// Where to begin with the pedals that are whole now, and what players type to find them. The levels are fitted by StartsTest --fit.
const std::vector<Start>& startsWanted00b()
{
    static const std::vector<Start> list {
        { "drive.plumbline", "Tight in front of a loud amp", "Little drive, lows cut early, gate shuts the rests", "guitar", { { "volume", 6.0f }, { "drive", 0.5f }, { "attack", 3.0f }, { "bright", 5.5f }, { "gate", 4.0f } }, -0.7f, true, 0.0f },
        { "drive.plumbline", "Seven strings, fast stops", "Thinnest attack and a hard gate for chugs", "guitar", { { "volume", 6.0f }, { "drive", 2.0f }, { "attack", 5.0f }, { "bright", 6.0f }, { "gate", 7.0f } }, -1.7f, false, 0.0f },
        { "drive.plumbline", "On its own into a clean amp", "More drive, more body, gate barely there", "guitar", { { "volume", 6.0f }, { "drive", 5.0f }, { "attack", 0.0f }, { "bright", 4.5f }, { "gate", 1.5f } }, -5.2f, false, 0.0f },
        { "drive.cathedral", "Slow, loud chords", "Two silicon diodes, no octave, filter half open", "guitar", { { "octave", 0.0f }, { "distortion", 4.0f }, { "filter", 6.0f }, { "clipping", 2.0f }, { "booster", 0.0f } }, -3.0f, true, 0.0f },
        { "drive.cathedral", "Octave over the drone", "High single notes ring an octave up", "guitar", { { "octave", 7.0f }, { "distortion", 5.0f }, { "filter", 7.5f }, { "clipping", 1.0f }, { "booster", 0.0f } }, -10.8f, false, 0.0f },
        { "drive.cathedral", "Bare chip on a bass", "No diodes: the op-amp grinds and the lows stay", "bass", { { "octave", 0.0f }, { "distortion", 2.0f }, { "filter", 5.0f }, { "clipping", 0.0f }, { "booster", 0.0f } }, -8.3f, false, 0.0f },
        { "drive.escarpment", "Loud old amp", "Drive low: chords break up when you dig in", "guitar", { { "drive", 2.0f }, { "tone", 5.0f }, { "drive-on", 1.0f }, { "boost-on", 0.0f } }, -1.9f, true, 0.0f },
        { "drive.escarpment", "Lead, boost behind it", "Both sides on: the solo steps forward", "guitar", { { "drive", 6.0f }, { "tone", 5.5f }, { "boost", 1.5f }, { "drive-on", 1.0f }, { "boost-on", 1.0f } }, -5.0f, false, 2.0f },
        { "drive.escarpment", "Only the boost", "Clean, bright, always on", "guitar", { { "boost", 2.0f }, { "drive-on", 0.0f }, { "boost-on", 1.0f } }, 0.4f, false, 3.0f },
        { "drive.reliquary", "Singing lead", "Drive channel, mids up, presence in the middle", "guitar", { { "channel", 0.0f }, { "drive", 5.0f }, { "bass", 5.0f }, { "mid", 7.0f }, { "treble", 5.0f }, { "presence", 5.0f }, { "gain", 1.0f } }, -0.5f, true, 2.0f },
        { "drive.reliquary", "Rhythm with teeth", "Less drive, more presence, normal gain", "guitar", { { "channel", 0.0f }, { "drive", 2.5f }, { "bass", 4.5f }, { "mid", 5.5f }, { "treble", 6.0f }, { "presence", 7.0f }, { "gain", 0.0f } }, -2.0f, false, 0.0f },
        { "drive.reliquary", "Clear channel", "Clean with its bright switch on", "guitar", { { "channel", 1.0f }, { "clean-volume", 3.5f }, { "clean-bass", 4.5f }, { "clean-mid", 6.0f }, { "clean-treble", 5.0f }, { "clean-presence", 1.0f } }, -13.2f, false, 0.0f },
        { "filter.switchyard", "Slow sweep", "A low-pass that opens and closes over two seconds", "guitar", { { "frequency", 900.0f }, { "resonance", 5.0f }, { "waveform", 2.0f }, { "speed", 0.5f }, { "depth", 2.5f } }, -1.1f, true, 0.0f },
        { "filter.switchyard", "Follows the bass", "The envelope opens four poles, note by note", "bass", { { "frequency", 180.0f }, { "resonance", 5.5f }, { "four-poles", 1.0f }, { "waveform", 5.0f }, { "depth", 7.0f } }, -0.5f, false, 0.0f },
        { "filter.switchyard", "Buzz, chopped", "Distorted and gated by a square wave, band-pass", "guitar", { { "buzz", 6.0f }, { "trim", 4.0f }, { "buzz-on", 1.0f }, { "frequency", 1100.0f }, { "type", 2.0f }, { "resonance", 4.0f }, { "waveform", 3.0f }, { "speed", 6.0f }, { "depth", 3.5f } }, -2.0f, false, 0.0f },
        { "filter.treadle-trio", "Long, vocal wah", "Wah alone, wide sweep under the foot", "guitar", { { "position", 6.0f }, { "treadle", 0.0f }, { "fuzz", 0.0f } }, -8.3f, true, 0.0f },
        { "filter.treadle-trio", "Wah into fuzz", "The seventies in one box", "guitar", { { "position", 6.0f }, { "treadle", 0.0f }, { "fuzz", 1.0f }, { "fuzz-level", 7.0f } }, 2.6f, false, 0.0f },
        { "filter.treadle-trio", "Fuzz, volume underfoot", "Swell a fuzzy note in from nothing", "guitar", { { "position", 10.0f }, { "treadle", 1.0f }, { "fuzz", 1.0f }, { "fuzz-level", 7.0f }, { "order", 1.0f } }, 1.8f, false, 0.0f },
    };
    return list;
}

const char* searchNamesWhole (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "drive.plumbline", "PrecisionDrive|Horizon Precision Drive|Horizon Drive|Horizon Gate|HX Horizon Drive|HX Horizon Gate|Precision Drive gate|Misha Mansoor drive|프리시전 드라이브|프리시젼 드라이브|호라이즌" },
        { "drive.cathedral", "LifePedal|EQD Life Pedal|EQD Life|Sunn O))) Life Pedal|Life Pedal boost|HX Vital Dist|HX Vital Boost|라이프 페달|라이프페달" },
        { "drive.escarpment", "BoxOfRock|BoR|Zvex Box of Rock|ZVEX Box of Rock|Distortron|Zvex Distortron|HX Rock Box Dist|HX Rock Box Boost|박스 오브 락|박스오브락|디스토트론" },
        { "drive.cobalt", "B7K EQ|다크글라스 B7K|다크글래스 B7K" },
        { "drive.obelisk", "B7K2|B7K v2|B7K V2|B7Kv2|B7K version 2|Microtubes B7K v2|Microtubes B7K V2|Darkglass B7K V2|다크글라스 B7K V2|다크글래스 B7K V2" },
        { "drive.reliquary", "VLD1|VLD-1|Legacy Drive|Carvin Legacy|Carvin Legacy Drive|Steve Vai preamp|HX Legendary Drive|카빈 레거시|레거시 드라이브" },
        { "filter.switchyard", "FilterFactory|Electrix FilterFactory|Filter Factory|HX Throbber|필터 팩토리|필터팩토리" },
        { "filter.treadle-trio", "WahFuzzSwell|Wah Fuzz Swell|Colorsound Wah|Color Sound Wah Fuzz Swell|Sola Sound Wah Fuzz Swell|Fuzz Wah|HX Colorful|컬러사운드|컬러사운드 와우|퍼즈 와우" },
    };
    const auto i = table.find (blockId); return i == table.end() ? "" : i->second;
}
