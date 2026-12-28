// What players type for the five whole pedals of dsp/effects/strymon.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesF02Strymon (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "modulation.tide-and-tank", "Flint|Flint V2|Strymon tremolo|Strymon tremolo reverb|Tremolo and reverb|Harmonic tremolo|Tremolo & Reverb|플린트|스트라이몬 플린트|스트라이몬 트레몰로" },
        { "modulation.twelve-winds", "Mobius|Möbius|Moebius|Strymon modulation|Strymon chorus|Strymon phaser|Strymon rotary|dBucket chorus|Destroyer|Quadrature|Pattern Trem|Barber pole|뫼비우스|모비우스|스트라이몬 모듈레이션" },
        { "drive.four-weirs", "Riverside|Strymon overdrive|Strymon drive|Strymon distortion|Multistage Drive|리버사이드|스트라이몬 드라이브" },
        { "drive.two-suns", "Sunset|Strymon dual overdrive|Strymon overdrive|Strymon drive|Texas|2stage|선셋|스트라이몬 오버드라이브" },
        { "amp.three-and-room", "Iridium|Strymon amp|Strymon amp sim|Amp & IR Cab|round chime punch|amp in a box|이리디움|스트라이몬 앰프" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
