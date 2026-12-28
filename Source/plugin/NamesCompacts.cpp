// What players type for five compact pedals: modulation/registerCompacts.cpp, delay/ChalkLine.cpp and pitch/UmberOctave.cpp. The DM-2W leads to the
// DM-2: its Standard mode is, in the words of its manual, the tone of that one.
#include "SourceNames.h"

#include <unordered_map>

const char* searchNamesCompacts (const std::string& blockId) noexcept
{
    static const std::unordered_map<std::string, const char*> table {
        { "modulation.clearwater-chorus", "CH1|CH-1|BOSS CH1|Super Chorus|BOSS Super Chorus|Boss chorus|슈퍼 코러스|수퍼 코러스|보스 코러스|보스 슈퍼 코러스|씨에이치원" },
        { "modulation.lilac-flanger", "BF2|BF-2|BOSS BF2|BOSS Flanger|Boss purple flanger|플랜저|보스 플랜저|비에프투" },
        { "modulation.juniper-phaser", "PH3|PH-3|BOSS PH3|BOSS Phase Shifter|BOSS Phaser|barber pole phaser|step phaser|페이즈 시프터|보스 페이저|피에이치쓰리" },
        { "delay.chalk-line", "DD3|DD-3|DD-3T|DD3T|DD-3A|DD-2|DD2|BOSS DD3|BOSS DD-2|BOSS Digital Delay|보스 딜레이|보스 디지털 딜레이|디디쓰리|디디삼" },
        { "pitch.umber-octave", "OC5|OC-5|BOSS OC5|BOSS Octave|BOSS Octaver|poly octave|보스 옥타브|옥타버|폴리 옥타브|오씨파이브" },
        { "delay.dusk", "DM-2W|DM2W|DM-2 Waza|DM-2W Waza Craft|Waza Craft Delay|Waza Delay|DM-3|DM3|와자 딜레이|디엠투 와자" },
    };
    const auto i = table.find (blockId);
    return i == table.end() ? "" : i->second;
}
